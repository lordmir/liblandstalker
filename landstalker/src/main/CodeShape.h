#ifndef _CODE_SHAPE_H_
#define _CODE_SHAPE_H_

// Values the game keeps as the operands of a run of its code, read and written through the code's
// shape: each instruction as the ROM holds it (its bytes, some of them operands) and as the
// disassembly writes it (its mnemonic and operands, some of them the same operands). Reading checks
// every byte but the operands (or every line but the operands' values), so that only the code this
// library knows is read; writing changes only the operands. Internal to the library's sources.

#include <landstalker/main/AsmFile.h>
#include <landstalker/main/AsmUtils.h>
#include <landstalker/main/Rom.h>
#include <landstalker/misc/Utils.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace Landstalker {
namespace CodeShape {

// g_Flags (ram.inc), where the story flags start in RAM: flag id n is bit n & 7 of byte
// g_Flags + (n >> 3), as the SetFlag, ClearFlag and TestFlag macros (macros.inc) address it. The
// operands of those macros are read and written against it; GameStateRules checks that it is the
// save's first block (SaveGameRamPtrs).
constexpr uint32_t FLAGS_RAM = 0xFF1000;
// The highest flag a bit operand can name: (g_Flags + $3FF) bit 7, the ids' 13 bits
constexpr uint32_t FLAG_BYTES_ADDRESSABLE = 0x400;

// One instruction (or a line the assembler emits nothing for, such as if and endif). rom: its
// bytes as hex words, "??" for a byte that may hold anything (a call whose address differs by
// release), "{name:k}" for an operand: k is b (an immediate byte, the low byte of a word), w (a
// word), l (a long), f (a flag: the bit number word and g_Flags address long of bset, bclr, btst
// and bchg), a (a flag byte: the g_Flags address long, as (g_Flags+n).l) or q (the 1-8 of an addq
// or subq, in bits 9-11 of its opcode word, 0 for 8: written "{name:q=XXXX}", XXXX the opcode with
// those bits clear, which the rest of the word must be); empty for an assembler-only line. mnemonic is lower case, as AsmSource reads it. Each operand as the
// disassembly writes it, "{name}" standing for an operand's value (e.g. "#{health}",
// "(g_Flags+{byte}).l"), or "*" for any text.
struct Line
{
	std::string rom;
	std::string mnemonic;
	std::vector<std::string> operands;
};

struct Shape
{
	std::string routine; // The disassembly's label the lines fall under (a global label)
	std::string file;    // The code file holding it
	std::string address; // RomOffsets label: the address of the first line's bytes
	std::vector<Line> lines;
	// How a changed operand is written in the disassembly, by name: the prefix of the constants
	// naming its value (e.g. "ROOM_"), or a comma-separated list of the names to choose from. An
	// operand with no constant of its value, or without an entry, is written in hex.
	std::map<std::string, std::string> constants;
};

using Values = std::map<std::string, int64_t>;
using Defines = std::map<std::string, std::string>;

namespace Detail {

struct Token
{
	// A run of bytes: each 0-255, or -1 for any
	std::vector<int> bytes;
	// Or an operand
	std::string name;
	char kind = 0;
	// A q operand's opcode, its count bits clear
	uint16_t opcode = 0;
};

// The bits of an addq or subq opcode that hold its count (1-8, 0 for 8)
constexpr uint16_t QUICK_COUNT_BITS = 0x0E00;
constexpr int QUICK_COUNT_SHIFT = 9;

inline int FieldSize(char kind)
{
	switch (kind)
	{
	case 'c': return 1;
	case 'b': case 'w': case 'q': return 2;
	case 'l': case 'a': return 4;
	case 'f': return 6;
	default: throw std::logic_error(std::string("unknown code shape operand kind ") + kind);
	}
}

inline std::vector<Token> Tokens(const std::string& rom)
{
	std::vector<Token> tokens;
	std::size_t pos = 0;
	while ((pos = rom.find_first_not_of(' ', pos)) != std::string::npos)
	{
		const std::size_t end = std::min(rom.find(' ', pos), rom.size());
		const std::string text = rom.substr(pos, end - pos);
		Token token;
		if (text.front() == '{')
		{
			const std::size_t colon = text.find(':');
			if (colon == std::string::npos || text.back() != '}' || colon + 3 > text.size())
			{
				throw std::logic_error("bad code shape operand " + text);
			}
			token.name = text.substr(1, colon - 1);
			token.kind = text[colon + 1];
			FieldSize(token.kind);
			if (token.kind == 'q')
			{
				// "=XXXX": the opcode, its count bits clear
				const std::string opcode = text.substr(colon + 2, text.size() - colon - 3);
				if (opcode.size() != 5 || opcode.front() != '=' || opcode.find_first_not_of("0123456789abcdefABCDEF", 1) != std::string::npos)
				{
					throw std::logic_error("bad code shape operand " + text);
				}
				token.opcode = static_cast<uint16_t>(std::stoi(opcode.substr(1), nullptr, 16));
				if ((token.opcode & QUICK_COUNT_BITS) != 0)
				{
					throw std::logic_error("bad code shape operand " + text);
				}
			}
			else if (colon + 3 != text.size())
			{
				throw std::logic_error("bad code shape operand " + text);
			}
		}
		else
		{
			if (text.size() % 2 != 0)
			{
				throw std::logic_error("bad code shape bytes " + text);
			}
			for (std::size_t i = 0; i < text.size(); i += 2)
			{
				const std::string byte = text.substr(i, 2);
				token.bytes.push_back(byte == "??" ? -1 : std::stoi(byte, nullptr, 16));
			}
		}
		tokens.push_back(token);
		pos = end;
	}
	return tokens;
}

// The operands' kinds, by name (each name one kind)
inline std::map<std::string, char> Kinds(const Shape& shape)
{
	std::map<std::string, char> kinds;
	for (const auto& line : shape.lines)
	{
		for (const auto& token : Tokens(line.rom))
		{
			if (!token.name.empty() && !kinds.emplace(token.name, token.kind).second && kinds[token.name] != token.kind)
			{
				throw std::logic_error("code shape operand " + token.name + " has two kinds");
			}
		}
	}
	return kinds;
}

inline uint32_t Big(const std::vector<uint8_t>& bytes, std::size_t at, int size)
{
	uint32_t value = 0;
	for (int i = 0; i < size; ++i)
	{
		value = (value << 8) | bytes.at(at + i);
	}
	return value;
}

inline void PutBig(std::vector<uint8_t>& bytes, std::size_t at, uint32_t value, int size)
{
	for (int i = size - 1; i >= 0; --i)
	{
		bytes.at(at + i) = static_cast<uint8_t>(value & 0xFF);
		value >>= 8;
	}
}

// The operand's value from its bytes, or nullopt if they can't hold one of its kind
inline std::optional<int64_t> Decode(const Token& token, const std::vector<uint8_t>& bytes, std::size_t at)
{
	switch (token.kind)
	{
	case 'q':
	{
		const uint32_t word = Big(bytes, at, 2);
		if ((word & ~static_cast<uint32_t>(QUICK_COUNT_BITS)) != token.opcode)
		{
			return std::nullopt;
		}
		const int64_t count = (word & QUICK_COUNT_BITS) >> QUICK_COUNT_SHIFT;
		return count == 0 ? 8 : count;
	}
	case 'c':
		return bytes.at(at);
	case 'b':
		return bytes.at(at) == 0 ? std::optional<int64_t>(bytes.at(at + 1)) : std::nullopt;
	case 'w':
		return Big(bytes, at, 2);
	case 'l':
		return Big(bytes, at, 4);
	case 'f':
	{
		const uint32_t bit = Big(bytes, at, 2);
		const uint32_t address = Big(bytes, at + 2, 4);
		if (bit > 7 || address < FLAGS_RAM || address >= FLAGS_RAM + FLAG_BYTES_ADDRESSABLE)
		{
			return std::nullopt;
		}
		return static_cast<int64_t>((address - FLAGS_RAM) * 8 + bit);
	}
	case 'a':
	{
		const uint32_t address = Big(bytes, at, 4);
		if (address < FLAGS_RAM || address >= FLAGS_RAM + FLAG_BYTES_ADDRESSABLE)
		{
			return std::nullopt;
		}
		return static_cast<int64_t>(address - FLAGS_RAM);
	}
	default:
		return std::nullopt;
	}
}

// Writes the value; false if the operand can't hold it
inline bool Encode(const Token& token, int64_t value, std::vector<uint8_t>& bytes, std::size_t at)
{
	switch (token.kind)
	{
	case 'q':
		if (value < 1 || value > 8) return false;
		PutBig(bytes, at, token.opcode | ((static_cast<uint32_t>(value) & 7) << QUICK_COUNT_SHIFT), 2);
		return true;
	case 'c':
		if (value < 0 || value > 0xFF) return false;
		PutBig(bytes, at, static_cast<uint32_t>(value), 1);
		return true;
	case 'b':
		if (value < 0 || value > 0xFF) return false;
		PutBig(bytes, at, static_cast<uint32_t>(value), 2);
		return true;
	case 'w':
		if (value < 0 || value > 0xFFFF) return false;
		PutBig(bytes, at, static_cast<uint32_t>(value), 2);
		return true;
	case 'l':
		if (value < 0 || value > 0xFFFFFFFFLL) return false;
		PutBig(bytes, at, static_cast<uint32_t>(value), 4);
		return true;
	case 'f':
		if (value < 0 || value >= FLAG_BYTES_ADDRESSABLE * 8) return false;
		PutBig(bytes, at, static_cast<uint32_t>(value & 7), 2);
		PutBig(bytes, at + 2, FLAGS_RAM + static_cast<uint32_t>(value >> 3), 4);
		return true;
	case 'a':
		if (value < 0 || value >= FLAG_BYTES_ADDRESSABLE) return false;
		PutBig(bytes, at, FLAGS_RAM + static_cast<uint32_t>(value), 4);
		return true;
	default:
		return false;
	}
}

inline std::size_t Size(const Shape& shape)
{
	std::size_t size = 0;
	for (const auto& line : shape.lines)
	{
		for (const auto& token : Tokens(line.rom))
		{
			size += token.name.empty() ? token.bytes.size() : FieldSize(token.kind);
		}
	}
	return size;
}

inline std::string Hex(uint32_t address)
{
	return StrPrintf("$%06X", address);
}

// The code's start: its label is a section of RomOffsets, whose size is the shape's (so that
// DataManager::WillFitInRom and InjectIntoRom take the code's bytes as one write)
inline uint32_t Address(const Rom& rom, const Shape& shape)
{
	if (!rom.section_exists(shape.address))
	{
		throw std::runtime_error("this library has no address for " + shape.routine + "'s code");
	}
	const auto section = rom.get_section(shape.address);
	if (section.size() != Size(shape))
	{
		throw std::logic_error("this library's section for " + shape.routine + "'s code isn't the code's size");
	}
	return section.begin;
}

inline std::runtime_error NotKnown(const Shape& shape, uint32_t address)
{
	return std::runtime_error(shape.routine + " (" + shape.file + ") at " + Hex(address) + " isn't the code this library knows");
}

inline std::vector<uint8_t> RomBytes(const Rom& rom, const Shape& shape, uint32_t address)
{
	const std::size_t size = Size(shape);
	std::vector<uint8_t> bytes(size);
	for (std::size_t i = 0; i < size; ++i)
	{
		bytes[i] = rom.read<uint8_t>(static_cast<uint32_t>(address + i));
	}
	return bytes;
}

// Splits an operand pattern around its "{name}": nullopt if it has none
struct Pattern
{
	std::string prefix;
	std::string name;
	std::string suffix;
};

inline std::optional<Pattern> Split(const std::string& operand)
{
	const std::size_t open = operand.find('{');
	if (open == std::string::npos)
	{
		return std::nullopt;
	}
	const std::size_t close = operand.find('}', open);
	if (close == std::string::npos)
	{
		throw std::logic_error("bad code shape operand pattern " + operand);
	}
	return Pattern{ operand.substr(0, open), operand.substr(open + 1, close - open - 1), operand.substr(close + 1) };
}

} // namespace Detail

// The value of an operand's text in the disassembly (a number, or its constants, as far as
// AsmFile::ParseValue goes, and a << b, as directions.inc writes the DIR_ constants), or -1 if it
// isn't one this reads.
inline int64_t Evaluate(std::string text, const Defines& defines)
{
	text = Trim(text);
	try
	{
		const int64_t value = AsmFile::ParseValue(text, defines);
		if (value >= 0)
		{
			return value;
		}
	}
	catch (const std::exception&)
	{
	}
	std::set<std::string> seen;
	while (defines.count(text) > 0 && seen.insert(text).second)
	{
		text = Trim(defines.at(text));
	}
	const std::size_t shift = text.find("<<");
	if (shift != std::string::npos)
	{
		const int64_t value = Evaluate(text.substr(0, shift), defines);
		const int64_t by = Evaluate(text.substr(shift + 2), defines);
		if (value >= 0 && by >= 0 && by < 32)
		{
			return value << by;
		}
	}
	// a+b, as the disassembly writes a phase past another (THROWPHASE_THROW+THROWPHASE_RIDE)
	const std::size_t plus = text.find('+');
	if (plus != std::string::npos && plus > 0 && text.find('(') == std::string::npos)
	{
		const int64_t a = Evaluate(text.substr(0, plus), defines);
		const int64_t b = Evaluate(text.substr(plus + 1), defines);
		if (a >= 0 && b >= 0)
		{
			return a + b;
		}
	}
	return -1;
}

// Whether two immediate operands ("#...") hold the same value, however each is written ("#$00FE",
// "#$FE" and "#254" alike, as the disassembly may write them with or without leading zeros)
inline bool SameImmediate(const std::string& text, const std::string& pattern, const Defines& defines)
{
	if (text.empty() || pattern.empty() || text.front() != '#' || pattern.front() != '#')
	{
		return false;
	}
	const int64_t have = Evaluate(text.substr(1), defines);
	return have >= 0 && have == Evaluate(pattern.substr(1), defines);
}

// The operands' values in the ROM's code. Throws, saying where, unless every byte but the operands
// is the shape's (and an operand given twice holds one value).
inline Values ReadRom(const Rom& rom, const Shape& shape)
{
	const uint32_t address = Detail::Address(rom, shape);
	const auto bytes = Detail::RomBytes(rom, shape, address);
	Values values;
	std::size_t at = 0;
	for (const auto& line : shape.lines)
	{
		for (const auto& token : Detail::Tokens(line.rom))
		{
			if (token.name.empty())
			{
				for (const int byte : token.bytes)
				{
					if (byte >= 0 && bytes[at] != byte)
					{
						throw Detail::NotKnown(shape, address);
					}
					++at;
				}
				continue;
			}
			const auto value = Detail::Decode(token, bytes, at);
			if (!value || (values.count(token.name) > 0 && values[token.name] != *value))
			{
				throw Detail::NotKnown(shape, address);
			}
			values[token.name] = *value;
			at += Detail::FieldSize(token.kind);
		}
	}
	return values;
}

// The ROM's code with the operands holding values (each operand of the shape given): the bytes to
// write at the shape's address. Throws unless the code is the shape's, or if an operand can't hold
// its value.
inline ByteVectorPtr EncodeRom(const Rom& rom, const Shape& shape, const Values& values)
{
	ReadRom(rom, shape);
	const uint32_t address = Detail::Address(rom, shape);
	auto bytes = Detail::RomBytes(rom, shape, address);
	std::size_t at = 0;
	for (const auto& line : shape.lines)
	{
		for (const auto& token : Detail::Tokens(line.rom))
		{
			if (token.name.empty())
			{
				at += token.bytes.size();
				continue;
			}
			if (!Detail::Encode(token, values.at(token.name), bytes, at))
			{
				throw std::runtime_error(shape.routine + "'s " + token.name + StrPrintf(" can't hold %lld",
					static_cast<long long>(values.at(token.name))));
			}
			at += Detail::FieldSize(token.kind);
		}
	}
	return std::make_shared<ByteVector>(bytes.cbegin(), bytes.cend());
}

// The operands only, each as its own write: (address, bytes) for every operand whose value differs
// from orig's (every operand, without orig). No other byte of the code is written, so one that
// another writer changes in the same inject (a "????" displacement to a table that writer moves)
// keeps that writer's value. Throws as EncodeRom.
inline std::vector<std::pair<uint32_t, std::vector<uint8_t>>> EncodeRomOperands(const Rom& rom, const Shape& shape,
	const Values& values, const Values* orig = nullptr)
{
	ReadRom(rom, shape);
	const uint32_t address = Detail::Address(rom, shape);
	auto bytes = Detail::RomBytes(rom, shape, address);
	std::vector<std::pair<uint32_t, std::vector<uint8_t>>> writes;
	std::size_t at = 0;
	for (const auto& line : shape.lines)
	{
		for (const auto& token : Detail::Tokens(line.rom))
		{
			if (token.name.empty())
			{
				at += token.bytes.size();
				continue;
			}
			const int64_t value = values.at(token.name);
			const std::size_t size = Detail::FieldSize(token.kind);
			if (!Detail::Encode(token, value, bytes, at))
			{
				throw std::runtime_error(shape.routine + "'s " + token.name + StrPrintf(" can't hold %lld", static_cast<long long>(value)));
			}
			if (!orig || orig->at(token.name) != value)
			{
				writes.push_back({ static_cast<uint32_t>(address + at), std::vector<uint8_t>(bytes.cbegin() + at, bytes.cbegin() + at + size) });
			}
			at += size;
		}
	}
	return writes;
}

// The lines of the routine holding the shape, and the operands' values. Throws, saying which,
// unless the routine holds the shape's lines once, one after another.
inline std::vector<AsmSource::CodeLine> FindAsm(const std::vector<std::string>& lines, const Shape& shape,
	const Defines& defines, Values* values = nullptr)
{
	auto code = AsmSource::FindRoutine(lines, shape.routine);
	// A table's label may share its line with the table's first data ("ThrowSpeedTable: dc.b
	// ..."), which FindRoutine leaves out: that line is the routine's first
	for (std::size_t i = 0; i < lines.size(); ++i)
	{
		const auto& text = lines[i];
		if (text.size() > shape.routine.size() && text.compare(0, shape.routine.size(), shape.routine) == 0 && text[shape.routine.size()] == ':')
		{
			const std::size_t colon = shape.routine.size();
			if (auto first = AsmSource::ParseCodeLine(std::string(colon + 1, ' ') + text.substr(colon + 1), i))
			{
				code.insert(code.begin(), *first);
			}
			break;
		}
	}
	const auto match = [&](std::size_t start, Values& found)
	{
		for (std::size_t i = 0; i < shape.lines.size(); ++i)
		{
			const auto& want = shape.lines[i];
			const auto& have = code[start + i];
			if (have.mnemonic != want.mnemonic || have.operands.size() != want.operands.size())
			{
				return false;
			}
			for (std::size_t k = 0; k < want.operands.size(); ++k)
			{
				const auto& pattern = want.operands[k];
				const auto& text = have.operands[k];
				if (pattern == "*")
				{
					continue;
				}
				const auto split = Detail::Split(pattern);
				if (!split)
				{
					if (text != pattern && !SameImmediate(text, pattern, defines))
					{
						return false;
					}
					continue;
				}
				if (text.size() < split->prefix.size() + split->suffix.size() || text.compare(0, split->prefix.size(), split->prefix) != 0 ||
					text.compare(text.size() - split->suffix.size(), split->suffix.size(), split->suffix) != 0)
				{
					return false;
				}
				const int64_t value = Evaluate(text.substr(split->prefix.size(), text.size() - split->prefix.size() - split->suffix.size()), defines);
				if (value < 0 || (found.count(split->name) > 0 && found[split->name] != value))
				{
					return false;
				}
				found[split->name] = value;
			}
		}
		return true;
	};
	std::optional<std::size_t> at;
	Values found;
	int matches = 0;
	for (std::size_t start = 0; start + shape.lines.size() <= code.size(); ++start)
	{
		Values candidate;
		if (match(start, candidate))
		{
			at = start;
			found = candidate;
			++matches;
		}
	}
	if (matches != 1)
	{
		throw std::runtime_error(shape.routine + " (" + shape.file + ") isn't the code this library knows" +
			(matches > 1 ? " (it holds it more than once)" : ""));
	}
	if (values)
	{
		*values = found;
	}
	return std::vector<AsmSource::CodeLine>(code.cbegin() + *at, code.cbegin() + *at + shape.lines.size());
}

inline Values ReadAsm(const std::vector<std::string>& lines, const Shape& shape, const Defines& defines)
{
	Values values;
	FindAsm(lines, shape, defines, &values);
	return values;
}

// How value is written for the operand name: as the shape's constant for it, if the disassembly
// has one of the value, or in hex.
inline std::string AsmText(const Shape& shape, const std::string& name, int64_t value, const Defines& defines)
{
	const auto constant = shape.constants.find(name);
	if (constant != shape.constants.cend())
	{
		const std::string& spec = constant->second;
		if (spec.find(',') != std::string::npos)
		{
			std::size_t pos = 0;
			while (pos <= spec.size())
			{
				const std::size_t end = std::min(spec.find(',', pos), spec.size());
				const std::string candidate = spec.substr(pos, end - pos);
				if (defines.count(candidate) > 0 && Evaluate(candidate, defines) == value)
				{
					return candidate;
				}
				pos = end + 1;
			}
		}
		else
		{
			for (const auto& define : defines)
			{
				if (define.first.compare(0, spec.size(), spec) == 0 && Evaluate(define.first, defines) == value)
				{
					return define.first;
				}
			}
		}
	}
	int digits = 2;
	switch (Detail::Kinds(shape).at(name))
	{
	case 'w': digits = 4; break;
	case 'l': digits = 8; break;
	case 'f': digits = 3; break;
	default: break;
	}
	return StrPrintf("$%0*llX", digits, static_cast<unsigned long long>(value));
}

// Rewrites the operands whose values change (each operand of the shape given), as AsmText writes
// them, clearing the comments of the lines rewritten (which may describe the old values). True if
// a line changed. Throws as FindAsm does.
inline bool WriteAsm(std::vector<std::string>& lines, const Shape& shape, const Values& values, const Defines& defines)
{
	Values current;
	const auto code = FindAsm(lines, shape, defines, &current);
	bool changed = false;
	for (std::size_t i = 0; i < shape.lines.size(); ++i)
	{
		auto operands = code[i].operands;
		bool line_changed = false;
		for (std::size_t k = 0; k < operands.size(); ++k)
		{
			const auto split = shape.lines[i].operands[k] == "*" ? std::nullopt : Detail::Split(shape.lines[i].operands[k]);
			if (!split || values.at(split->name) == current.at(split->name))
			{
				continue;
			}
			operands[k] = split->prefix + AsmText(shape, split->name, values.at(split->name), defines) + split->suffix;
			line_changed = true;
		}
		if (line_changed)
		{
			std::string field;
			for (const auto& operand : operands)
			{
				field += (field.empty() ? "" : ",") + operand;
			}
			AsmSource::ReplaceOperand(lines, code[i], field, true);
			AsmSource::SetComment(lines, code[i].line, "");
			changed = true;
		}
	}
	return changed;
}

// Two forms of one run of code, of which a release holds one (or, read from the disassembly, whose
// build assembles one): each its own shape, its RomOffsets section defined only for the releases
// that hold it
using Alternatives = std::vector<std::pair<const Shape*, const Shape*>>;
// The operands' values of the shapes a release holds, by each shape's address label
using ShapeValues = std::map<std::string, Values>;

// Whether shape is one of a pair's forms
inline bool IsAlternative(const Shape* shape, const Alternatives& pairs)
{
	return std::any_of(pairs.cbegin(), pairs.cend(), [&](const auto& p) { return p.first == shape || p.second == shape; });
}

// In the disassembly a pair's shorter form can be found inside the longer one's lines too (the
// textbox's start, after the wait): of a pair both found, the one that starts its routine is the
// code's. files: the build's lines (ActiveLines) of each shape's file, by file name.
inline void ResolvePairs(ShapeValues& values, const Alternatives& pairs, const std::map<std::string, std::vector<std::string>>& files,
	const Defines& defines)
{
	for (const auto& [a, b] : pairs)
	{
		if (values.count(a->address) == 0 || values.count(b->address) == 0)
		{
			continue;
		}
		const auto starts = [&](const Shape* shape)
		{
			const auto& lines = files.at(shape->file);
			const auto routine = AsmSource::FindRoutine(lines, shape->routine);
			const auto found = FindAsm(lines, *shape, defines);
			return !routine.empty() && !found.empty() && routine.front().line == found.front().line;
		};
		const bool a_starts = starts(a);
		const bool b_starts = starts(b);
		if (a_starts != b_starts)
		{
			values.erase(a_starts ? b->address : a->address);
		}
	}
}

namespace Detail {

// The value of an if's condition in the disassembly: names (the build's defines, then the
// project's constants), def(NAME), numbers, = <> ~ (not) & (and) ! (or) and brackets
class Condition
{
public:
	Condition(const std::string& text, const std::function<int64_t(const std::string&)>& value) : text(text), value(value) {}
	int64_t Evaluate()
	{
		const int64_t result = Or();
		Space();
		if (at != text.size())
		{
			throw std::runtime_error("can't read the condition \"" + text + "\"");
		}
		return result;
	}

private:
	void Space()
	{
		while (at < text.size() && std::isspace(static_cast<unsigned char>(text[at])))
		{
			++at;
		}
	}
	bool Take(const std::string& op)
	{
		Space();
		if (text.compare(at, op.size(), op) == 0)
		{
			at += op.size();
			return true;
		}
		return false;
	}
	int64_t Or()
	{
		int64_t left = And();
		while (Take("!"))
		{
			const int64_t right = And();
			left = (left != 0 || right != 0) ? 1 : 0;
		}
		return left;
	}
	int64_t And()
	{
		int64_t left = Compare();
		while (Take("&"))
		{
			const int64_t right = Compare();
			left = (left != 0 && right != 0) ? 1 : 0;
		}
		return left;
	}
	int64_t Compare()
	{
		const int64_t left = Unary();
		if (Take("<>"))
		{
			return left != Unary() ? 1 : 0;
		}
		if (Take("="))
		{
			return left == Unary() ? 1 : 0;
		}
		return left;
	}
	int64_t Unary()
	{
		if (Take("~"))
		{
			return Unary() == 0 ? 1 : 0;
		}
		if (Take("("))
		{
			const int64_t inner = Or();
			if (!Take(")"))
			{
				throw std::runtime_error("can't read the condition \"" + text + "\"");
			}
			return inner;
		}
		Space();
		const std::size_t start = at;
		while (at < text.size() && (std::isalnum(static_cast<unsigned char>(text[at])) || text[at] == '_' || text[at] == '$'))
		{
			++at;
		}
		if (start == at)
		{
			throw std::runtime_error("can't read the condition \"" + text + "\"");
		}
		const std::string name = text.substr(start, at - start);
		if (name == "def" && Take("("))
		{
			// def(NAME), whether NAME is defined: asked of value by that whole text
			const std::size_t close = text.find(')', at);
			if (close == std::string::npos)
			{
				throw std::runtime_error("can't read the condition \"" + text + "\"");
			}
			const std::string defined = Trim(text.substr(at, close - at));
			at = close + 1;
			return value("def(" + defined + ")");
		}
		return value(name);
	}

	std::string text;
	std::function<int64_t(const std::string&)> value;
	std::size_t at = 0;
};

// The line's conditional assembly directive (if, elseif, else or endif), with its condition in
// operand; empty if it is none
inline std::string Directive(const std::string& line, std::string* operand)
{
	const auto code = AsmSource::ParseCodeLine(line, 0);
	if (!code || (code->mnemonic != "if" && code->mnemonic != "else" && code->mnemonic != "endif" && code->mnemonic != "elseif"))
	{
		return {};
	}
	if (operand)
	{
		const std::size_t semicolon = line.find(';');
		const std::string text = Trim(line.substr(0, semicolon));
		const std::size_t space = text.find_first_of(" \t");
		*operand = space == std::string::npos ? std::string() : Trim(text.substr(space));
	}
	return code->mnemonic;
}

} // namespace Detail

// The lines as the build assembles them: the if, elseif, else and endif lines, and the lines the
// build leaves out, blank (their places kept, for writing back). value gives a condition's name its
// value ("def(NAME)", whole, for a def). An elseif's condition is only evaluated if no branch before it was taken.
inline std::vector<std::string> ActiveLines(const std::vector<std::string>& lines, const std::function<int64_t(const std::string&)>& value)
{
	struct Level
	{
		bool active = false; // This branch is assembled (within the levels around it)
		bool taken = false;  // A branch of this if has been
	};
	std::vector<std::string> active = lines;
	std::vector<Level> stack;
	for (auto& line : active)
	{
		std::string operand;
		const std::string directive = Detail::Directive(line, &operand);
		if (directive == "if")
		{
			const bool yes = Detail::Condition(operand, value).Evaluate() != 0;
			stack.push_back({ yes, yes });
		}
		else if (directive == "elseif")
		{
			if (stack.empty())
			{
				throw std::runtime_error("an elseif outside an if");
			}
			auto& level = stack.back();
			level.active = !level.taken && Detail::Condition(operand, value).Evaluate() != 0;
			level.taken = level.taken || level.active;
		}
		else if (directive == "else")
		{
			if (stack.empty())
			{
				throw std::runtime_error("an else outside an if");
			}
			auto& level = stack.back();
			level.active = !level.taken;
			level.taken = true;
		}
		else if (directive == "endif")
		{
			if (stack.empty())
			{
				throw std::runtime_error("an endif outside an if");
			}
			stack.pop_back();
		}
		if (!directive.empty() || !std::all_of(stack.cbegin(), stack.cend(), [](const Level& l) { return l.active; }))
		{
			line.clear();
		}
	}
	return active;
}

// Applies change to the code file (in dir, if it is there already, or else the project's, at
// base), writing it to dir if anything changed. A project without the file (one loaded from a ROM)
// has nowhere to write: true only if nothing needed writing (unchanged).
inline bool PatchAsmFile(const std::filesystem::path& dir, const std::filesystem::path& base, const std::string& file,
	bool unchanged, const std::function<bool(std::vector<std::string>&)>& change)
{
	const auto target = dir / file;
	const bool in_place = std::filesystem::exists(target);
	const auto source = in_place ? target : base / file;
	if (!std::filesystem::exists(source))
	{
		return unchanged;
	}
	auto lines = AsmSource::ReadLines(source);
	if (!change(lines) && in_place)
	{
		return true;
	}
	if (!CreateDirectoryTree(target))
	{
		return false;
	}
	std::ofstream ofs(target, std::ios::binary);
	for (const auto& line : lines)
	{
		ofs << line << '\n';
	}
	return ofs.good();
}

// The names the build defines (its -e / Defines list): from the disassembly's build list
// (build.yaml: Builds: <name>: { Source: <entry point>, Defines: { NAME: value } }) for the build
// whose Source is the entry point, or the entry point's header (";; BUILDOPTS = ... /e
// NAME=value;..."). nullopt if neither says.
std::optional<std::set<std::string>> ReadBuildDefines(const std::filesystem::path& main_asm, const std::filesystem::path& base);
// The value the build gives a define (as ReadBuildDefines finds the build), e.g. REGION's; throws,
// saying why, if neither the build list nor the header gives it
int64_t BuildOption(const std::filesystem::path& main_asm, const std::filesystem::path& base, const std::string& name);

// The release the disassembly's REGION build option stands for (code/include/macros.inc; 5 is the US beta)
inline std::optional<RomOffsets::Region> RegionOf(int64_t option)
{
	switch (option)
	{
	case 0: return RomOffsets::Region::US;
	case 1: return RomOffsets::Region::JP;
	case 2: return RomOffsets::Region::UK;
	case 3: return RomOffsets::Region::FR;
	case 4: return RomOffsets::Region::DE;
	case 5: return RomOffsets::Region::US_BETA;
	default: return std::nullopt;
	}
}

} // namespace CodeShape
} // namespace Landstalker

#endif // _CODE_SHAPE_H_
