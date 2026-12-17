#include <landstalker/main/AsmUtils.h>
#include <memory>
#include <algorithm>
#include <cctype>
#include <fstream>
#include <stdexcept>

namespace Landstalker {

uint16_t Asm::PCRel16(uint32_t pc, uint32_t loc)
{
	uint16_t offset;
	pc += 2;
	if (loc > pc)
	{
		offset = static_cast<uint16_t>(loc - pc);
	}
	else
	{
		offset = static_cast<uint16_t>(~(pc - loc) + 1);
	}
	return offset;
}

uint8_t Asm::PCRel8(uint32_t pc, uint32_t loc)
{
	uint8_t offset;
	pc += 2;
	if (loc > pc)
	{
		offset = static_cast<uint8_t>(loc - pc);
	}
	else
	{
		offset = static_cast<uint8_t>(~(pc - loc) + 1);
	}
	return offset;
}

std::pair<std::string, ByteVectorPtr> Asm::WriteAddress32(const std::string& pc, uint32_t addr)
{
	return { pc, std::make_shared<ByteVector>(Split<uint8_t>(addr)) };
}

std::pair<std::string, ByteVectorPtr> Asm::WriteOffset16(const Rom& rom, const std::string& pc, uint32_t addr)
{
	uint32_t ins = rom.read<uint32_t>(pc);
	uint16_t offset = PCRel16(rom.get_address(pc), addr);
	ins &= 0xFFFF0000;
	ins |= offset;
	return { pc, std::make_shared<ByteVector>(Split<uint8_t>(ins)) };
}

std::pair<std::string, ByteVectorPtr> Asm::WriteOffset8(const Rom& rom, const std::string& pc, uint32_t addr)
{
	uint32_t ins = rom.read<uint32_t>(pc);
	uint8_t offset = PCRel8(rom.get_address(pc), addr);
	ins &= 0xFFFFFF00;
	ins |= offset;
	return { pc, std::make_shared<ByteVector>(Split<uint8_t>(ins)) };
}

uint32_t Disasm::PCRel16(uint32_t ins, uint32_t pc)
{
	int16_t offset = ins & 0xFFFF;
	return pc + offset + 2;
}

uint32_t Disasm::PCRel8(uint32_t ins, uint32_t pc)
{
	int8_t offset = ins & 0xFF;
	return pc + offset + 2;
}

uint32_t Disasm::ReadOffset16(const Rom& rom, const std::string& pc)
{
	return Disasm::PCRel16(rom.read<uint32_t>(pc), rom.get_address(pc));
}

uint32_t Disasm::ReadOffset8(const Rom& rom, const std::string& pc)
{
	return Disasm::PCRel8(rom.read<uint32_t>(pc), rom.get_address(pc));
}

std::optional<AsmSource::CodeLine> AsmSource::ParseCodeLine(const std::string& text, std::size_t line)
{
	if (text.empty() || !std::isspace(static_cast<unsigned char>(text.front())))
	{
		// Labels and directives start in the first column; instructions are indented.
		return std::nullopt;
	}
	const std::size_t end = std::min(text.find(';'), text.size());
	std::size_t pos = text.find_first_not_of(" \t\r", 0);
	if (pos == std::string::npos || pos >= end)
	{
		return std::nullopt;
	}
	CodeLine code;
	code.line = line;
	std::size_t mnemonic_end = text.find_first_of(" \t\r", pos);
	mnemonic_end = std::min(mnemonic_end == std::string::npos ? end : mnemonic_end, end);
	code.mnemonic = text.substr(pos, mnemonic_end - pos);
	std::transform(code.mnemonic.begin(), code.mnemonic.end(), code.mnemonic.begin(),
		[](unsigned char c) { return static_cast<char>(std::tolower(c)); });
	pos = text.find_first_not_of(" \t\r", mnemonic_end);
	if (pos == std::string::npos || pos >= end)
	{
		return code;
	}
	// Operands split on the commas outside brackets, e.g. "#$02,(a4)+" or "X(pc,d0.w),d1".
	// Whitespace after such a comma is skipped (e.g. "dc.b $01, $02"); other whitespace outside
	// brackets ends the operand field.
	int depth = 0;
	std::size_t begin = pos;
	for (std::size_t i = pos; i <= end; ++i)
	{
		const char c = i < end ? text[i] : ',';
		const bool space = i < end && std::isspace(static_cast<unsigned char>(c));
		if (c == '(')
		{
			++depth;
		}
		else if (c == ')')
		{
			--depth;
		}
		else if (depth == 0 && (c == ',' || space))
		{
			if (code.operands.empty())
			{
				code.operand_begin = begin;
				code.operand_end = i;
			}
			code.operands_end = i;
			code.operands.push_back(text.substr(begin, i - begin));
			if (space)
			{
				break;
			}
			begin = i + 1;
			while (begin < end && (text[begin] == ' ' || text[begin] == '\t'))
			{
				++begin;
			}
			i = begin - 1;
		}
	}
	return code;
}

std::vector<AsmSource::CodeLine> AsmSource::FindRoutine(const std::vector<std::string>& lines, const std::string& routine)
{
	std::vector<CodeLine> code;
	bool in_routine = false;
	for (std::size_t i = 0; i < lines.size(); ++i)
	{
		const auto& text = lines[i];
		const std::size_t colon = text.find(':');
		const bool is_label = !text.empty() && !std::isspace(static_cast<unsigned char>(text.front())) &&
			text.front() != ';' && colon != std::string::npos && colon > 0 &&
			text.find_first_of(" \t;") > colon;
		if (is_label)
		{
			const std::string label = text.substr(0, colon);
			if (label == routine)
			{
				in_routine = true;
			}
			else if (in_routine && label.front() != '_')
			{
				break;
			}
			continue;
		}
		if (!in_routine)
		{
			continue;
		}
		if (auto line = ParseCodeLine(text, i))
		{
			if (line->mnemonic == "modend")
			{
				break;
			}
			code.push_back(*line);
		}
	}
	return code;
}

bool AsmSource::IsImmediate(const CodeLine& line)
{
	return !line.operands.empty() && !line.operands.front().empty() && line.operands.front().front() == '#';
}

std::vector<std::string> AsmSource::ReadLines(const std::filesystem::path& path)
{
	std::ifstream ifs(path, std::ios::binary);
	if (!ifs.good())
	{
		throw std::runtime_error("Unable to read \'" + path.string() + '\'');
	}
	std::vector<std::string> lines;
	std::string line;
	while (std::getline(ifs, line))
	{
		lines.push_back(line);
	}
	return lines;
}

void AsmSource::ReplaceOperand(std::vector<std::string>& lines, const CodeLine& code, const std::string& text, bool whole_field)
{
	auto& line = lines.at(code.line);
	const std::size_t end = whole_field ? code.operands_end : code.operand_end;
	line = line.substr(0, code.operand_begin) + text + line.substr(end);
}

void AsmSource::SetComment(std::vector<std::string>& lines, std::size_t line, const std::string& comment)
{
	auto& text = lines.at(line);
	// Keep a CR line ending as it was.
	const bool cr = !text.empty() && text.back() == '\r';
	std::string body = cr ? text.substr(0, text.size() - 1) : text;
	const std::size_t semicolon = body.find(';');
	if (semicolon != std::string::npos)
	{
		if (comment.empty())
		{
			body = body.substr(0, semicolon);
			body.erase(body.find_last_not_of(" \t") + 1);
		}
		else
		{
			body = body.substr(0, semicolon) + "; " + comment;
		}
	}
	else if (!comment.empty())
	{
		body += "\t; " + comment;
	}
	text = cr ? body + '\r' : body;
}

} // namespace Landstalker
