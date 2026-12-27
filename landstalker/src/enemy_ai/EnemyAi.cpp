// The enemy AI's ported modules (EnemyAi.h): their templates (EnemyAiTemplates.inc, generated from
// the disassembly), values read from and written into the code through them, the params files and
// the canonical bodies.
#include <landstalker/enemy_ai/EnemyAi.h>
#include <landstalker/main/AsmUtils.h>
#include <landstalker/misc/Utils.h>

#include "../main/CodeShape.h"

#include <yaml-cpp/yaml.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <initializer_list>
#include <mutex>
#include <set>
#include <sstream>
#include <stdexcept>

namespace Landstalker {
namespace EnemyAi {

namespace {

// A line of a template: a label (label set, nothing else), or an instruction (its address, its
// bytes as CodeShape writes them, holes "{name:k}" for its values, and its mnemonic and operands as
// the disassembly writes them, "{name}" for a value). The operands are pointers (at most two, a
// 68000 instruction's; unused ones null), so the templates are constant data: with strings, their
// table's initialisation is one function of megabytes, which the web build's optimiser (wasm-opt)
// can't take
struct Operands
{
	std::array<const char*, 2> texts;
	std::size_t size() const
	{
		return texts[0] == nullptr ? 0 : texts[1] == nullptr ? 1 : 2;
	}
	std::string operator[](std::size_t i) const
	{
		return texts.at(i);
	}
	std::vector<std::string> Strings() const
	{
		std::vector<std::string> out;
		for (std::size_t i = 0; i < size(); ++i)
		{
			out.emplace_back(texts[i]);
		}
		return out;
	}
};
struct Line
{
	const char* label;
	uint32_t address;
	const char* rom;
	const char* mnemonic;
	Operands operands;
};
// A value: its name, the disassembly's constants it is written as (by prefix: "BHVS_"), how the
// params file writes it ('x' hex, 'd' decimal: as the disassembly does), and the stock code's value
struct ValueNote
{
	const char* name;
	const char* constant;
	char format;
	int64_t stock;
	// The values the code takes as a table's index (enemy_ai_templates.yaml's min and max: a
	// projectile's kind, a palette's entry), where a value past them would read other bytes as the
	// table's; -1: the operand's own range
	int64_t min = -1;
	int64_t max = -1;
};
struct Template
{
	const char* module;
	const char* file;
	uint32_t begin;
	uint32_t end;
	std::vector<Line> lines;
	std::vector<ValueNote> values;
	const char* body;
};

// The generated table as constant data (its lists the arrays of initializer lists, constant
// initialised: no code), and as Templates' vectors made from it at first use
struct TemplateData
{
	const char* module;
	const char* file;
	uint32_t begin;
	uint32_t end;
	std::initializer_list<Line> lines;
	std::initializer_list<ValueNote> values;
	const char* body;
};
constexpr TemplateData TEMPLATE_DATA[] = {
#include "EnemyAiTemplates.inc"
};

const std::vector<Template>& Templates()
{
	static const std::vector<Template> templates = []
	{
		std::vector<Template> out;
		for (const TemplateData& d : TEMPLATE_DATA)
		{
			out.push_back({ d.module, d.file, d.begin, d.end, std::vector<Line>(d.lines), std::vector<ValueNote>(d.values), d.body });
		}
		return out;
	}();
	return templates;
}

const Template& Find(const std::string& module)
{
	for (const auto& t : Templates())
	{
		if (module == t.module)
		{
			return t;
		}
	}
	throw std::out_of_range("no enemy AI module " + module);
}

// The caches' lock (ShapeOf, File, Schema, CanonicalBody: a tool may read in threads). Recursive:
// Schema reads ShapeOf. The maps' elements never move, so what they return outlives the lock.
std::recursive_mutex& CacheLock()
{
	static std::recursive_mutex lock;
	return lock;
}

// The template's instructions as a CodeShape (its holes' kinds, AsmText's constants)
const CodeShape::Shape& ShapeOf(const Template& t)
{
	const std::lock_guard<std::recursive_mutex> guard(CacheLock());
	static std::map<std::string, CodeShape::Shape> shapes;
	auto found = shapes.find(t.module);
	if (found != shapes.end())
	{
		return found->second;
	}
	CodeShape::Shape shape;
	shape.routine = t.module;
	shape.file = t.file;
	for (const auto& line : t.lines)
	{
		if (*line.label)
		{
			continue;
		}
		shape.lines.push_back({ line.rom, line.mnemonic, line.operands.Strings() });
	}
	for (const auto& v : t.values)
	{
		if (*v.constant)
		{
			shape.constants[v.name] = v.constant;
		}
	}
	return shapes.emplace(t.module, std::move(shape)).first->second;
}

std::string Shown(const Line& line)
{
	std::string text = line.mnemonic;
	for (std::size_t i = 0; i < line.operands.size(); ++i)
	{
		text += (i == 0 ? " " : ",") + line.operands[i];
	}
	return text;
}

std::string HexBytes(const std::vector<uint8_t>& bytes)
{
	std::string text;
	for (const uint8_t b : bytes)
	{
		text += StrPrintf("%02x", b);
	}
	return text;
}

Params Ordered(const Template& t, const CodeShape::Values& values)
{
	Params params;
	for (const auto& v : t.values)
	{
		params.emplace_back(v.name, values.at(v.name));
	}
	return params;
}

CodeShape::Values ByName(const Template& t, const Params& params)
{
	CodeShape::Values values;
	for (const auto& [name, value] : params)
	{
		values[name] = value;
	}
	for (const auto& v : t.values)
	{
		if (!values.count(v.name))
		{
			throw std::runtime_error(std::string(t.module) + " has no value " + v.name);
		}
	}
	return values;
}

int64_t MaxOf(char kind)
{
	switch (kind)
	{
	case 'q': return 8;
	case 'b': case 'c': return 0xFF;
	case 'w': return 0xFFFF;
	default: return 0xFFFFFFFFLL;
	}
}

// A label line ("Name:" at the line's start), or nullopt
std::optional<std::string> LabelOf(const std::string& text)
{
	const std::size_t colon = text.find(':');
	if (text.empty() || std::isspace(static_cast<unsigned char>(text.front())) || text.front() == ';' || colon == std::string::npos ||
		colon == 0 || text.find_first_of(" \t;") < colon)
	{
		return std::nullopt;
	}
	return text.substr(0, colon);
}

bool Blank(const std::string& text)
{
	const std::size_t first = text.find_first_not_of(" \t\r");
	return first == std::string::npos || text[first] == ';';
}

// The code lines of the module in the file, one for each of the template's instructions, and its
// values. Throws naming the first line that differs.
std::vector<AsmSource::CodeLine> MatchAsm(const std::vector<std::string>& lines, const Template& t,
	const std::map<std::string, std::string>& defines, CodeShape::Values& values)
{
	const std::string where = std::string(t.module) + " (" + t.file + ")";
	std::size_t i = 0;
	while (i < lines.size() && LabelOf(lines[i]) != std::optional<std::string>(t.lines.front().label))
	{
		++i;
	}
	if (i == lines.size())
	{
		throw std::runtime_error(where + " has no label " + t.lines.front().label);
	}
	std::vector<AsmSource::CodeLine> code;
	// (CB12) A label sharing its line with an instruction ("IfritCoordinates:dc.w $1B1D"): the
	// line's rest, the label blanked, which the next instruction is matched against
	std::optional<std::string> inline_rest;
	for (const auto& want : t.lines)
	{
		while (!inline_rest && i < lines.size() && Blank(lines[i]))
		{
			++i;
		}
		const auto differs = [&](const std::string& found) {
			return std::runtime_error(where + " line " + std::to_string(i + 1) + " isn't the code this library knows: " +
				(found.empty() ? std::string("the file ends") : "\"" + found + "\"") + " where the stock code has \"" +
				(*want.label ? std::string(want.label) + ":" : Shown(want)) + "\"");
		};
		if (i == lines.size())
		{
			throw differs("");
		}
		const std::string& text = inline_rest ? *inline_rest : lines[i];
		if (*want.label)
		{
			if (inline_rest || LabelOf(text) != std::optional<std::string>(want.label))
			{
				throw differs(Trim(text));
			}
			const std::size_t colon = text.find(':');
			const std::size_t after = text.find_first_not_of(" \t\r", colon + 1);
			if (after != std::string::npos && text[after] != ';')
			{
				inline_rest = std::string(colon + 1, ' ') + text.substr(colon + 1);
				continue;
			}
			++i;
			continue;
		}
		const auto line = AsmSource::ParseCodeLine(text, i);
		if (!line || LabelOf(text) || line->mnemonic != want.mnemonic || line->operands.size() != want.operands.size())
		{
			throw differs(Trim(text));
		}
		for (std::size_t k = 0; k < want.operands.size(); ++k)
		{
			const std::string& pattern = want.operands[k];
			const std::string& have = line->operands[k];
			const auto split = CodeShape::Detail::Split(pattern);
			if (!split)
			{
				if (have != pattern && !CodeShape::SameImmediate(have, pattern, defines))
				{
					throw differs(Trim(text));
				}
				continue;
			}
			if (have.size() < split->prefix.size() + split->suffix.size() || have.compare(0, split->prefix.size(), split->prefix) != 0 ||
				have.compare(have.size() - split->suffix.size(), split->suffix.size(), split->suffix) != 0)
			{
				throw differs(Trim(text));
			}
			const int64_t value = CodeShape::Evaluate(have.substr(split->prefix.size(), have.size() - split->prefix.size() - split->suffix.size()), defines);
			if (value < 0 || (values.count(split->name) && values[split->name] != value))
			{
				throw std::runtime_error(where + " line " + std::to_string(i + 1) + ": " + split->name + "'s operand \"" + have +
					"\" isn't a value this library reads");
			}
			values[split->name] = value;
		}
		code.push_back(*line);
		inline_rest.reset();
		++i;
	}
	return code;
}

// The bytes at the template's instructions, and its values. Throws naming the first line that differs.
CodeShape::Values MatchRom(const Rom& rom, const Template& t, std::vector<std::vector<uint8_t>>* bytes_out = nullptr)
{
	CodeShape::Values values;
	for (const auto& line : t.lines)
	{
		if (*line.label)
		{
			continue;
		}
		const auto tokens = CodeShape::Detail::Tokens(line.rom);
		std::size_t size = 0;
		for (const auto& token : tokens)
		{
			size += token.name.empty() ? token.bytes.size() : CodeShape::Detail::FieldSize(token.kind);
		}
		std::vector<uint8_t> bytes(size);
		for (std::size_t k = 0; k < size; ++k)
		{
			bytes[k] = rom.read<uint8_t>(static_cast<uint32_t>(line.address + k));
		}
		const auto differs = [&]() {
			return std::runtime_error(std::string(t.module) + " (" + t.file + ") at " + CodeShape::Detail::Hex(line.address) +
				" isn't the code this library knows: \"" + Shown(line) + "\" reads " + HexBytes(bytes));
		};
		std::size_t at = 0;
		for (const auto& token : tokens)
		{
			if (token.name.empty())
			{
				for (const int byte : token.bytes)
				{
					if (byte >= 0 && bytes[at] != byte)
					{
						throw differs();
					}
					++at;
				}
				continue;
			}
			const auto value = CodeShape::Detail::Decode(token, bytes, at);
			if (!value || (values.count(token.name) && values[token.name] != *value))
			{
				throw differs();
			}
			values[token.name] = *value;
			at += CodeShape::Detail::FieldSize(token.kind);
		}
		if (bytes_out)
		{
			bytes_out->push_back(bytes);
		}
	}
	return values;
}

int64_t ParseInt(const std::string& text)
{
	const bool hex = text.size() > 2 && text[0] == '0' && (text[1] == 'x' || text[1] == 'X');
	const std::string digits = hex ? text.substr(2) : text;
	if (digits.empty() || digits.size() > 10 ||
		digits.find_first_not_of(hex ? "0123456789abcdefABCDEF" : "0123456789") != std::string::npos)
	{
		return -1;
	}
	return std::stoll(digits, nullptr, hex ? 16 : 10);
}

// The schema as a tree of names (nested maps), in order
struct Node
{
	std::vector<std::pair<std::string, Node>> children;
	int value = -1; // a leaf: its index in the schema
	Node& Child(const std::string& name)
	{
		for (auto& [key, node] : children)
		{
			if (key == name)
			{
				return node;
			}
		}
		children.emplace_back(name, Node{});
		return children.back().second;
	}
};

Node Tree(const Template& t)
{
	Node root;
	for (std::size_t i = 0; i < t.values.size(); ++i)
	{
		Node* node = &root;
		std::string name = t.values[i].name;
		std::size_t pos = 0;
		while ((pos = name.find('.')) != std::string::npos)
		{
			node = &node->Child(name.substr(0, pos));
			name = name.substr(pos + 1);
		}
		node->Child(name).value = static_cast<int>(i);
	}
	return root;
}

bool AllLeaves(const Node& node)
{
	return std::all_of(node.children.cbegin(), node.children.cend(), [](const auto& c) { return c.second.value >= 0; });
}

void Emit(YAML::Emitter& out, const Node& node, const Template& t, const Params& params)
{
	out << YAML::BeginMap;
	for (const auto& [key, child] : node.children)
	{
		out << YAML::Key << key << YAML::Value;
		if (child.value >= 0)
		{
			const int64_t v = params.at(static_cast<std::size_t>(child.value)).second;
			out << (t.values[static_cast<std::size_t>(child.value)].format == 'x' ? StrPrintf("0x%llx", static_cast<long long>(v))
				: std::to_string(v));
			continue;
		}
		if (AllLeaves(child))
		{
			out << YAML::Flow;
		}
		Emit(out, child, t, params);
	}
	out << YAML::EndMap;
}

void Read(const YAML::Node& yaml, const Node& node, const std::string& path, const Template& t, Params& params)
{
	const std::string where = path.empty() ? std::string(t.module) + ".yaml" : path;
	if (!yaml.IsMap())
	{
		throw std::runtime_error(where + " must be a map of " + std::to_string(node.children.size()) + " keys");
	}
	std::set<std::string> seen;
	for (const auto& entry : yaml)
	{
		const std::string key = entry.first.IsScalar() ? entry.first.Scalar() : std::string();
		const bool known = std::any_of(node.children.cbegin(), node.children.cend(), [&](const auto& c) { return c.first == key; });
		if (!known)
		{
			throw std::runtime_error((path.empty() ? "" : path + ": ") + "unknown key " + (path.empty() ? "" : path + ".") + key);
		}
		// A key given twice: the YAML reader would keep one of them, silently
		if (!seen.insert(key).second)
		{
			throw std::runtime_error((path.empty() ? "" : path + ": ") + "repeated key " + (path.empty() ? "" : path + ".") + key);
		}
	}
	for (const auto& [key, child] : node.children)
	{
		const std::string name = path.empty() ? key : path + "." + key;
		const YAML::Node value = yaml[key];
		if (!value)
		{
			throw std::runtime_error((path.empty() ? std::string(t.module) + ".yaml" : path) + " has no " + key);
		}
		if (child.value < 0)
		{
			Read(value, child, name, t, params);
			continue;
		}
		const auto& v = Schema(t.module).at(static_cast<std::size_t>(child.value));
		const int64_t n = value.IsScalar() ? ParseInt(value.Scalar()) : -1;
		if (n < v.min || n > v.max)
		{
			throw std::runtime_error(name + " is " + (value.IsScalar() ? value.Scalar() : std::string("not a number")) + ": it must be " +
				std::to_string(v.min) + " to " + std::to_string(v.max));
		}
		params.at(static_cast<std::size_t>(child.value)) = { v.name, n };
	}
}

std::vector<std::string> SplitLines(const std::string& text)
{
	std::vector<std::string> lines;
	std::string line;
	std::istringstream in(text);
	while (std::getline(in, line))
	{
		if (!line.empty() && line.back() == '\r')
		{
			line.pop_back();
		}
		lines.push_back(line);
	}
	return lines;
}

} // namespace

const std::vector<std::string>& Modules()
{
	static const std::vector<std::string> modules = [] {
		std::vector<std::string> list;
		for (const auto& t : Templates())
		{
			list.push_back(t.module);
		}
		return list;
	}();
	return modules;
}

bool IsModule(const std::string& module)
{
	const auto& m = Modules();
	return std::find(m.cbegin(), m.cend(), module) != m.cend();
}

const std::string& File(const std::string& module)
{
	const std::lock_guard<std::recursive_mutex> guard(CacheLock());
	static std::map<std::string, std::string> files;
	auto found = files.find(module);
	if (found == files.end())
	{
		found = files.emplace(module, Find(module).file).first;
	}
	return found->second;
}

const std::vector<Value>& Schema(const std::string& module)
{
	const std::lock_guard<std::recursive_mutex> guard(CacheLock());
	static std::map<std::string, std::vector<Value>> schemas;
	const auto found = schemas.find(module);
	if (found != schemas.end())
	{
		return found->second;
	}
	const Template& t = Find(module);
	const auto kinds = CodeShape::Detail::Kinds(ShapeOf(t));
	std::vector<Value> values;
	for (const auto& v : t.values)
	{
		const char kind = kinds.at(v.name);
		values.push_back({ v.name, v.min >= 0 ? v.min : (kind == 'q' ? 1 : 0), v.max >= 0 ? v.max : MaxOf(kind) });
	}
	return schemas.emplace(module, std::move(values)).first->second;
}

std::string ToYaml(const std::string& module, const Params& params)
{
	const Template& t = Find(module);
	ByName(t, params);
	YAML::Emitter out;
	Emit(out, Tree(t), t, params);
	return std::string("# ") + t.module + "'s values (" + t.file + "), which entities/enemy_ai/" + t.module +
		".lua reads as P\n" + out.c_str() + "\n";
}

Params FromYaml(const std::string& module, const std::string& yaml)
{
	const Template& t = Find(module);
	YAML::Node root;
	try
	{
		root = YAML::Load(yaml);
	}
	catch (const YAML::Exception& e)
	{
		throw std::runtime_error(std::string("isn't YAML: ") + e.msg);
	}
	Params params(t.values.size());
	Read(root, Tree(t), "", t, params);
	return params;
}

const std::string& CanonicalBody(const std::string& module)
{
	const std::lock_guard<std::recursive_mutex> guard(CacheLock());
	static std::map<std::string, std::string> bodies;
	auto found = bodies.find(module);
	if (found == bodies.end())
	{
		found = bodies.emplace(module, Find(module).body).first;
	}
	return found->second;
}

std::optional<std::string> CheckBody(const std::string& module, const std::string& text)
{
	const auto want = SplitLines(CanonicalBody(module));
	const auto have = SplitLines(text);
	for (std::size_t i = 0; i < std::max(want.size(), have.size()); ++i)
	{
		if (i >= have.size())
		{
			return "it ends at line " + std::to_string(i + 1) + ", before the canonical body does";
		}
		if (i >= want.size())
		{
			return "line " + std::to_string(i + 1) + " is past the canonical body's end";
		}
		if (have[i] != want[i])
		{
			return "line " + std::to_string(i + 1) + " isn't the canonical body's (\"" + want[i] + "\")";
		}
	}
	return std::nullopt;
}

Params StockParams(const std::string& module)
{
	Params params;
	for (const auto& v : Find(module).values)
	{
		params.emplace_back(v.name, v.stock);
	}
	return params;
}

Params ReadRom(const Rom& rom, const std::string& module)
{
	const Template& t = Find(module);
	return Ordered(t, MatchRom(rom, t));
}

std::vector<std::pair<uint32_t, std::vector<uint8_t>>> EncodeRom(const Rom& rom, const std::string& module, const Params& values,
	const Params* orig)
{
	const Template& t = Find(module);
	std::vector<std::vector<uint8_t>> bytes;
	MatchRom(rom, t, &bytes);
	const auto want = ByName(t, values);
	const auto before = orig ? ByName(t, *orig) : CodeShape::Values{};
	std::vector<std::pair<uint32_t, std::vector<uint8_t>>> writes;
	std::size_t n = 0;
	for (const auto& line : t.lines)
	{
		if (*line.label)
		{
			continue;
		}
		auto& code = bytes.at(n++);
		std::size_t at = 0;
		for (const auto& token : CodeShape::Detail::Tokens(line.rom))
		{
			if (token.name.empty())
			{
				at += token.bytes.size();
				continue;
			}
			const std::size_t size = CodeShape::Detail::FieldSize(token.kind);
			const int64_t value = want.at(token.name);
			if (!CodeShape::Detail::Encode(token, value, code, at))
			{
				throw std::runtime_error(std::string(t.module) + "'s " + token.name + " can't hold " + std::to_string(value));
			}
			if (!orig || before.at(token.name) != value)
			{
				writes.push_back({ static_cast<uint32_t>(line.address + at), std::vector<uint8_t>(code.cbegin() + static_cast<std::ptrdiff_t>(at),
					code.cbegin() + static_cast<std::ptrdiff_t>(at + size)) });
			}
			at += size;
		}
	}
	return writes;
}

Params ReadAsm(const std::vector<std::string>& lines, const std::string& module, const std::map<std::string, std::string>& defines)
{
	const Template& t = Find(module);
	CodeShape::Values values;
	MatchAsm(lines, t, defines, values);
	return Ordered(t, values);
}

bool WriteAsm(std::vector<std::string>& lines, const std::string& module, const Params& values,
	const std::map<std::string, std::string>& defines)
{
	const Template& t = Find(module);
	const auto want = ByName(t, values);
	for (const auto& v : Schema(module))
	{
		if (want.at(v.name) < v.min || want.at(v.name) > v.max)
		{
			throw std::runtime_error(std::string(t.module) + "'s " + v.name + " can't hold " + std::to_string(want.at(v.name)));
		}
	}
	CodeShape::Values current;
	const auto code = MatchAsm(lines, t, defines, current);
	bool changed = false;
	std::size_t n = 0;
	for (const auto& line : t.lines)
	{
		if (*line.label)
		{
			continue;
		}
		const auto& have = code.at(n++);
		auto operands = have.operands;
		bool line_changed = false;
		for (std::size_t k = 0; k < operands.size(); ++k)
		{
			const auto split = CodeShape::Detail::Split(line.operands[k]);
			if (!split || want.at(split->name) == current.at(split->name))
			{
				continue;
			}
			operands[k] = split->prefix + CodeShape::AsmText(ShapeOf(t), split->name, want.at(split->name), defines) + split->suffix;
			line_changed = true;
		}
		if (!line_changed)
		{
			continue;
		}
		std::string field;
		for (const auto& operand : operands)
		{
			field += (field.empty() ? "" : ",") + operand;
		}
		AsmSource::ReplaceOperand(lines, have, field, true);
		AsmSource::SetComment(lines, have.line, "");
		changed = true;
	}
	return changed;
}

std::vector<std::pair<uint32_t, uint32_t>> CodeRanges()
{
	std::vector<std::pair<uint32_t, uint32_t>> ranges;
	for (const auto& t : Templates())
	{
		ranges.emplace_back(t.begin, t.end);
	}
	return ranges;
}

} // namespace EnemyAi
} // namespace Landstalker
