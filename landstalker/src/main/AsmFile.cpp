#include <landstalker/main/AsmFile.h>
#include <landstalker/misc/Utils.h>

#include <algorithm>
#include <cctype>
#include <regex>
#include <set>
#include <unordered_map>
#include <unordered_set>
#include <iostream>
#include <iomanip>
#include <fstream>
#include <cstdio>

namespace Landstalker {

const std::unordered_map<std::string, AsmFile::Inst> AsmFile::INSTRUCTIONS
{
	{"dc", Inst::DC}, {"dcb", Inst::DCB}, {"include", Inst::INCLUDE}, {"incbin", Inst::INCBIN},
	{"Align", Inst::ALIGN}, {"ScriptID", Inst::SCRIPTID}, {"ScriptJump", Inst::SCRIPTJUMP},
	{"equ", Inst::EQU}
};
const std::unordered_map<std::string, AsmFile::Width> AsmFile::WIDTHS{ {"", Width::NONE}, {"b", Width::B}, {"w", Width::W}, {"l", Width::L}, {"s", Width::S} };

namespace {

std::size_t FindUnquoted(const std::string& text, char needle)
{
	char quote = '\0';
	for (std::size_t i = 0; i < text.size(); ++i)
	{
		const char c = text[i];
		if (quote != '\0')
		{
			if (c == quote)
			{
				if (i + 1 < text.size() && text[i + 1] == quote)
				{
					++i;
				}
				else
				{
					quote = '\0';
				}
			}
		}
		else if (c == '"' || c == '\'')
		{
			quote = c;
		}
		else if (c == needle)
		{
			return i;
		}
	}
	return std::string::npos;
}

std::vector<std::string> SplitOperands(const std::string& operands)
{
	std::vector<std::string> result;
	std::string operand;
	char quote = '\0';
	for (std::size_t i = 0; i < operands.size(); ++i)
	{
		const char c = operands[i];
		if (quote != '\0')
		{
			operand += c;
			if (c == quote)
			{
				if (i + 1 < operands.size() && operands[i + 1] == quote)
				{
					operand += operands[++i];
				}
				else
				{
					quote = '\0';
				}
			}
		}
		else if (c == '"' || c == '\'')
		{
			quote = c;
			operand += c;
		}
		else if (c == ',')
		{
			result.push_back(Trim(operand));
			operand.clear();
		}
		else
		{
			operand += c;
		}
	}
	result.push_back(Trim(operand));
	return result;
}

bool ParseStringLiteral(const std::string& operand, std::string& value)
{
	const std::string literal = Trim(operand);
	if (literal.size() < 2 || (literal.front() != '"' && literal.front() != '\'') ||
		literal.back() != literal.front())
	{
		return false;
	}

	value.clear();
	const char quote = literal.front();
	for (std::size_t i = 1; i + 1 < literal.size(); ++i)
	{
		if (literal[i] != quote)
		{
			value += literal[i];
		}
		else if (i + 2 < literal.size() && literal[i + 1] == quote)
		{
			value += quote;
			++i;
		}
		else
		{
			return false;
		}
	}
	return true;
}

std::string FormatStringLiteral(const std::string& value)
{
	std::string result;
	std::string printable;
	auto append_operand = [&result](const std::string& operand)
	{
		if (!result.empty())
		{
			result += ',';
		}
		result += operand;
	};
	auto flush_printable = [&]()
	{
		if (!printable.empty())
		{
			append_operand('"' + printable + '"');
			printable.clear();
		}
	};

	for (const unsigned char c : value)
	{
		if (c >= 0x20 && c <= 0x7E && c != '"')
		{
			printable += static_cast<char>(c);
		}
		else
		{
			flush_printable();
			std::ostringstream hex;
			hex << '$' << std::uppercase << std::hex << std::setw(2) << std::setfill('0')
				<< static_cast<unsigned int>(c);
			append_operand(hex.str());
		}
	}
	flush_printable();
	return result.empty() ? "\"\"" : result;
}

bool IsCpuMnemonic(const std::string& mnemonic)
{
	static const std::unordered_set<std::string> mnemonics = {
		"move", "movea", "moveq", "movem", "movep", "lea", "pea", "clr",
		"add", "adda", "addi", "addq", "addx", "sub", "suba", "subi", "subq", "subx",
		"muls", "mulu", "divs", "divu", "neg", "negx", "ext",
		"and", "andi", "or", "ori", "eor", "eori", "not", "cmp", "cmpa", "cmpi", "cmpm",
		"tst", "tas", "lsl", "lsr", "asl", "asr", "rol", "ror", "roxl", "roxr", "swap",
		"bchg", "bclr", "bset", "btst", "bra", "bsr", "beq", "bne", "bcc", "bcs",
		"bpl", "bmi", "bge", "bgt", "ble", "blt", "bhi", "bls", "bvc", "bvs",
		"jmp", "jsr", "rts", "rtr", "rte", "dbra", "dbf", "dbeq", "dbne", "dbcc",
		"dbcs", "dbpl", "dbmi", "scc", "trap", "nop", "link", "unlk", "stop", "reset"
	};
	return mnemonics.count(str_to_lower(mnemonic)) != 0;
}

} // namespace

std::string AsmFile::Instruction::ToLine(const std::string& label, const std::string& comment) const
{
	return AsmFile::ToAsmLine(ToAsmLine(label, comment));
}
AsmFile::AsmLine AsmFile::Instruction::ToAsmLine(const std::string& label, const std::string& comment) const
{
	std::string line;
	AsmFile::AsmLine asmline{};
	asmline.comment = comment;
	asmline.label = label;
	asmline.instruction = mnemonic;
	auto width_chr = FindMapKey(WIDTHS, width);
	if (width_chr != WIDTHS.cend())
	{
		asmline.width = width_chr->first;
	}
	for (const auto& operand : operands)
	{
		if (!asmline.operand.empty())
		{
			asmline.operand += ",";
		}
		asmline.operand += std::visit([this](const auto& arg) {return AsmFile::ToAsmValue(arg); }, operand);
	}
	return asmline;
}

bool AsmFile::Instruction::operator==(const Instruction& rhs) const
{
	return this->mnemonic == rhs.mnemonic && this->operands == rhs.operands && this->width == rhs.width;
}

bool AsmFile::Instruction::operator!=(const Instruction& rhs) const
{
	return !(*this == rhs);
}

AsmFile::Instruction AsmFile::Instruction::FromLine(const std::string& line, const std::map<std::string, std::string>& defines)
{
	AsmFile::AsmLine asm_line;
	ParseLine(asm_line, line);
	return FromAsmLine(asm_line, defines);
}

AsmFile::Instruction AsmFile::Instruction::FromAsmLine(const AsmFile::AsmLine& line, const std::map<std::string, std::string>& defines)
{
	Width width = GetWidth(line);
	if (line.instruction.empty())
	{
		return Instruction();
	}

	Instruction ins(line.instruction, width);
	for (const std::string& param : SplitOperands(line.operand))
	{
		auto result = ParseValue(param, defines);
		if (result != -1)
		{
			ins.operands.push_back(result);
		}
		else if (param.size() > 0 && param[0] == '#')
		{
			result = ParseValue(Trim(param.substr(1)), defines);
			if (result != -1)
			{
				ins.operands.push_back(Immediate(result));
			}
			else
			{
				ins.operands.push_back(param);
			}
		}
		else
		{
			ins.operands.push_back(param);
		}
	}
	return ins;
}

AsmFile::AsmFile(const std::filesystem::path& filename, FileType type)
	: m_type(type),
	m_filename(filename)
{
	if (!ReadFile(m_filename, m_type))
	{
		throw std::runtime_error(std::string("File \'") + m_filename.string() + ("\' cannot be read!"));
	}
}

AsmFile::AsmFile(const std::filesystem::path& filename, const std::vector<std::string>& inc_files)
	: m_type(FileType::ASSEMBLER),
	m_filename(filename)
{
	for (const auto& file : inc_files)
	{
		SetDefines(file);
	}
	if (!ReadFile(m_filename, m_type))
	{
		throw std::runtime_error(std::string("File \'") + m_filename.string() + ("\' cannot be read!"));
	}
}

AsmFile::AsmFile(const std::filesystem::path& filename, const std::map<std::string, std::string>& defines)
	: m_type(FileType::ASSEMBLER),
	m_filename(filename)
{
	SetDefines(defines);
	if (!ReadFile(m_filename, m_type))
	{
		throw std::runtime_error(std::string("File \'") + m_filename.string() + ("\' cannot be read!"));
	}
}

AsmFile::AsmFile(const std::filesystem::path& filename, const std::filesystem::path& defines_file)
	: m_type(FileType::ASSEMBLER),
	  m_filename(filename)
{
	SetDefines(defines_file.string());
	if (!ReadFile(m_filename, m_type))
	{
		throw std::runtime_error(std::string("File \'") + m_filename.string() + ("\' cannot be read!"));
	}
}

AsmFile::AsmFile(FileType type)
	: m_type(type)
{
	Clear();
}

void AsmFile::SetDefines(const std::map<std::string, std::string>& defines)
{
	m_defines.insert(defines.cbegin(), defines.cend());
}

void AsmFile::SetDefines(const std::string& file)
{
	auto defines = ParseDefines(file);
	m_defines.insert(defines.cbegin(), defines.cend());
}

const std::map<std::string, std::string>& AsmFile::GetDefines() const
{
	return m_defines;
}

namespace {

void ParseDefinesInto(const std::string& inc_file, const std::filesystem::path& base_path,
	std::map<std::string, std::string>& defines, std::set<std::filesystem::path>& visited)
{
	std::error_code ec;
	auto canonical = std::filesystem::weakly_canonical(inc_file, ec);
	if (ec)
	{
		canonical = inc_file;
	}
	if (!visited.insert(canonical).second)
	{
		return; // Already parsed - guard against include cycles.
	}
	std::ifstream ifs(inc_file);
	std::string line;
	// A label in the first column, with or without its colon (damage.inc has none), as the
	// assembler takes it.
	static const std::regex def_re("^(\\w+):?\\s+equ\\s+(\\S+)", std::regex_constants::ECMAScript | std::regex_constants::icase);
	static const std::regex inc_re("^\\s*include\\s+\"([^\"]+)\"", std::regex_constants::ECMAScript | std::regex_constants::icase);
	std::smatch matches;
	while (ifs.good() && std::getline(ifs, line))
	{
		if (std::regex_search(line, matches, def_re))
		{
			defines[matches[1].str()] = matches[2].str();
		}
		else if (std::regex_search(line, matches, inc_re))
		{
			std::filesystem::path rel = ReformatPath(matches[1].str());
			std::filesystem::path child = base_path.empty()
				? std::filesystem::path(inc_file).parent_path() / rel
				: base_path / rel;
			ParseDefinesInto(child.string(), base_path, defines, visited);
		}
	}
}

// Collects every include reachable from inc_file, depth first, as paths relative to
// base_path. Mirrors ParseDefinesInto's resolution rules and cycle guard.
void CollectIncludesInto(const std::filesystem::path& rel_file, const std::filesystem::path& base_path,
	std::vector<std::filesystem::path>& includes, std::set<std::filesystem::path>& visited)
{
	const auto full = base_path.empty() ? rel_file : base_path / rel_file;
	std::error_code ec;
	auto canonical = std::filesystem::weakly_canonical(full, ec);
	if (ec)
	{
		canonical = full;
	}
	if (!visited.insert(canonical).second)
	{
		return;
	}
	std::ifstream ifs(full);
	std::string line;
	static const std::regex inc_re("^\\s*include\\s+\"([^\"]+)\"", std::regex_constants::ECMAScript | std::regex_constants::icase);
	std::smatch matches;
	while (ifs.good() && std::getline(ifs, line))
	{
		if (std::regex_search(line, matches, inc_re))
		{
			std::filesystem::path rel = ReformatPath(matches[1].str());
			std::filesystem::path child = base_path.empty()
				? full.parent_path() / rel
				: rel;
			includes.push_back(child);
			CollectIncludesInto(child, base_path, includes, visited);
		}
	}
}

} // namespace

std::filesystem::path AsmFile::FindDefineInclude(const std::filesystem::path& main_asm,
	const std::filesystem::path& base_path, const std::string& defines_label,
	const std::string& filename)
{
	auto lower = [](std::string s)
	{
		std::transform(s.begin(), s.end(), s.begin(), [](const unsigned char c)
		{
			return static_cast<char>(std::tolower(c));
		});
		return s;
	};
	const auto target = lower(std::filesystem::path(ReformatPath(filename)).filename().string());

	std::vector<std::filesystem::path> includes;
	std::set<std::filesystem::path> visited;
	for (const auto& inc : CollectDefineIncludes(main_asm, defines_label))
	{
		includes.push_back(inc);
		CollectIncludesInto(inc, base_path, includes, visited);
	}
	for (const auto& inc : includes)
	{
		if (lower(inc.filename().string()) == target)
		{
			return inc;
		}
	}
	return {};
}

std::map<std::string, std::string> AsmFile::ParseDefines(const std::string& inc_file)
{
	return ParseDefines(inc_file, std::filesystem::path());
}

std::map<std::string, std::string> AsmFile::ParseDefines(const std::string& inc_file, const std::filesystem::path& base_path)
{
	std::map<std::string, std::string> defines;
	std::set<std::filesystem::path> visited;
	ParseDefinesInto(inc_file, base_path, defines, visited);
	return defines;
}

std::vector<std::filesystem::path> AsmFile::CollectDefineIncludes(const std::filesystem::path& main_asm, const std::string& defines_label)
{
	std::vector<std::filesystem::path> result;
	std::ifstream ifs(main_asm);
	std::string line;
	static const std::regex label_re("^(\\w+):");
	static const std::regex inc_re("include\\s+\"([^\"]+)\"", std::regex_constants::ECMAScript | std::regex_constants::icase);
	std::smatch matches;
	bool in_defines = false;
	while (std::getline(ifs, line))
	{
		if (!in_defines)
		{
			if (std::regex_search(line, matches, label_re) && matches[1].str() == defines_label)
			{
				in_defines = true;
				if (std::regex_search(line, matches, inc_re))
				{
					result.push_back(ReformatPath(matches[1].str()));
				}
			}
		}
		else if (std::regex_search(line, matches, inc_re))
		{
			result.push_back(ReformatPath(matches[1].str()));
		}
		else if (line.find_first_not_of(" \t\r\n") != std::string::npos)
		{
			// First non-blank, non-include line (e.g. "org") ends the Defines block.
			break;
		}
	}
	return result;
}

std::map<std::string, std::string> AsmFile::LoadDefines(const std::filesystem::path& main_asm, const std::filesystem::path& base_path, const std::string& defines_label)
{
	std::map<std::string, std::string> defines;
	for (const auto& inc : CollectDefineIncludes(main_asm, defines_label))
	{
		auto parsed = ParseDefines((base_path / inc).string(), base_path);
		defines.insert(parsed.cbegin(), parsed.cend());
	}
	return defines;
}

std::vector<uint8_t> AsmFile::ToBinary()
{
	std::vector<uint8_t> data;
	for (const auto& elem : m_data)
	{
		if (std::holds_alternative<uint8_t>(elem))
		{
			data.push_back(std::get<uint8_t>(elem));
		}
		else if (std::holds_alternative<std::string>(elem))
		{

		}
	}
	return data;
}

std::string AsmFile::ToAssembly()
{
	std::string ass;
	if (!m_nextline.instruction.empty())
	{
		PushNextLine();
	}
	for (const auto& line : m_asm)
	{
		ass += ToAsmLine(line) + "\n";
	}
	return ass;
}

void AsmFile::Clear()
{
	m_asm.clear();
	m_data.clear();
	m_labels.clear();
	m_labelpos.clear();
	m_nextline.Clear();
	m_readptr = m_data.begin();
	m_good = true;
}

void AsmFile::Reset()
{
	m_readptr = m_data.begin();
	m_good = true;
}

std::string AsmFile::ReadLabel()
{
	std::size_t pos = m_readptr - m_data.begin();
	if (m_labelpos.find(pos) == m_labelpos.end())
	{
		return std::string();
	}
	return m_labelpos[pos];
}

bool AsmFile::IsLabel()
{
	std::size_t pos = m_readptr - m_data.begin();
	return m_labelpos.find(pos) != m_labelpos.end();
}

bool AsmFile::IsLabel(const std::string& label)
{
	return ReadLabel() == label;
}

bool AsmFile::LabelExists(const std::string& label)
{
	return m_labels.find(label) != m_labels.cend();
}

bool AsmFile::Goto(const std::string& label)
{
	return Goto(GotoLabel(label));
}

bool AsmFile::Goto(const GotoLabel& label)
{
	return Read(label);
}

bool AsmFile::Goto(const Label& label)
{
	return Goto(GotoLabel(label.label));
}

bool AsmFile::IsGood() const
{
	return m_good && (m_readptr != m_data.end());
}

bool AsmFile::ReadFile(const std::filesystem::path& filename, FileType type)
{
	m_filename = filename;
	m_type = type;
	Clear();
	try
	{
		if (m_type == FileType::ASSEMBLER)
		{
			std::ifstream ifs(m_filename.string());
			std::string line;
			AsmLine asml;
			while (std::getline(ifs, line))
			{
				if (ParseLine(asml, line))
				{
					if (!asml.label.empty())
					{
						if (m_labels.find(asml.label) != m_labels.end())
						{
							std::cerr << "Duplicate label [" << asml.label << "] in " << m_filename << std::endl;
							std::cerr << "  First defined on byte " << (m_labels[asml.label] + 1) << std::endl;
							std::cerr << "  Now encountered on byte " << (m_data.size() + 1);
						}
						else
						{
							m_labels.insert({ asml.label, m_data.size() });
						}
						m_labelpos.insert({ m_data.size(), asml.label });
					}
					m_asm.push_back(asml);
					ProcessLine(asml);
				}
			}
		}
		else
		{
			std::ifstream ifs(m_filename.string(), std::ios::binary);
			ifs.unsetf(std::ios::skipws);
			m_data.insert(m_data.begin(),
				std::istream_iterator<uint8_t>(ifs),
				std::istream_iterator<uint8_t>());
		}
	}
	catch (std::exception& e)
	{
		std::cout << "Unhandled exception: " << e.what() << std::endl;
		m_readptr = m_data.begin();
		return false;
	}
	m_readptr = m_data.begin();
	return true;
}

bool AsmFile::WriteFile(const std::filesystem::path& filename, FileType type)
{
	try
	{
		if (!m_nextline.instruction.empty())
		{
			PushNextLine();
		}
		if (type == FileType::BINARY)
		{
			WriteBytes(ToBinary(), filename.string());
			return true;
		}
		else
		{
			std::ofstream ofs(filename.string());
			ofs << ToAssembly();
		}
	}
	catch (const std::exception& e)
	{
		Debug(e.what());
		return false;
	}
	return true;
}

bool AsmFile::WriteFile(const std::filesystem::path& filename)
{
	return WriteFile(filename, m_type);
}

std::ostream& AsmFile::PrintFile(std::ostream& stream)
{
	if (!m_nextline.Empty())
	{
		PushNextLine();
	}
	if (m_type == FileType::ASSEMBLER)
	{
		for (const auto& line : m_asm)
		{
			stream << ToAsmLine(line) << std::endl;
		}
	}
	else
	{
		auto bin = ToBinary();
		stream << HexArray(bin.begin(), bin.end());
	}
	return stream;
}

std::size_t AsmFile::GetLineCount() const
{
	return m_asm.size();
}

std::size_t AsmFile::GetByteCount() const
{
	return m_data.size();
}

std::string AsmFile::GetFilename() const
{
	return m_filename.string();
}

AsmFile::FileType AsmFile::GetFileType() const
{
	return m_type;
}

std::string AsmFile::PrintCentered(const std::string& str)
{
	std::size_t width = 72;
	std::string start = ";; ";
	std::string end = " ;;";
	if (str.length() >= width)
	{
		return start + str + end;
	}
	std::size_t spacing = (width - str.length()) / 2;
	std::string result(spacing, ' ');
	result += str;
	result += std::string(width - result.length(), ' ');
	return start + result + end;
}

void AsmFile::WriteFileHeader(const std::filesystem::path& p, const std::string& short_description)
{
	*this << AsmFile::Comment(std::string(78, ';'));
	*this << AsmFile::Comment(PrintCentered(short_description));
	*this << AsmFile::Comment(PrintCentered(p.string()));
	*this << AsmFile::Comment(PrintCentered(""));
	*this << AsmFile::Comment(PrintCentered("Generated using the Landstalker Editor v1.0.0:"));
	*this << AsmFile::Comment(PrintCentered("https://github.com/lordmir/landstalker_editor"));
	*this << AsmFile::Comment(PrintCentered("For use with the Landstalker disassembly:"));
	*this << AsmFile::Comment(PrintCentered("https://github.com/lordmir/landstalker_disasm"));
	*this << AsmFile::Comment(std::string(78, ';'));
	*this << AsmFile::NewLine() << AsmFile::NewLine();
}

const AsmFile::AsmData& AsmFile::Peek() const
{
	return *m_readptr;
}

bool AsmFile::Read(const GotoLabel& label)
{
	if (m_labels.find(label.label) == m_labels.end())
	{
		return false;
	}
	m_readptr = m_data.begin() + m_labels[label.label];
	m_good = true;
	return true;
}

bool AsmFile::Read(std::filesystem::path& path)
{
	bool ret = false;
	AsmFile::IncludeFile file;
	if (m_readptr != m_data.end())
	{
		try
		{
			file = std::get<IncludeFile>(*m_readptr++);
			ret = true;
		}
		catch (const std::bad_variant_access&)
		{
			return false;
		}
	}
	path = file.path;
	return ret;
}

bool AsmFile::Read(std::string& value)
{
	bool ret = true;
	if (m_readptr != m_data.end())
	{
		try
		{
			if (std::holds_alternative<std::string>(*m_readptr))
			{
				value = std::get<std::string>(*m_readptr++);
			}
			else
			{
				uint32_t addr = 0;
				ret = Read(addr);
				if (ret == true)
				{
					std::ostringstream ss;
					ss << Hex(addr);
					value = ss.str();
				}
			}
		}
		catch (const std::bad_variant_access&)
		{
			return false;
		}
	}
	return ret;
}

bool AsmFile::Read(IncludeFile& value)
{
	bool ret = false;
	if (m_readptr != m_data.end())
	{
		try
		{
			value = std::get<IncludeFile>(*m_readptr++);
			ret = true;
		}
		catch (const std::bad_variant_access&)
		{
			return false;
		}
	}
	return ret;
}

bool AsmFile::Read(Define& value)
{
	bool ret = false;
	if (m_readptr != m_data.end())
	{
		try
		{
			value = std::get<Define>(*m_readptr++);
			ret = true;
		}
		catch (const std::bad_variant_access&)
		{
			return false;
		}
	}
	return ret;
}

bool AsmFile::Read(Label& value)
{
	std::size_t pos = m_readptr - m_data.begin();
	if (m_labelpos.find(pos) == m_labelpos.end())
	{
		return false;
	}
	value = m_labelpos[pos];
	return true;
}

bool AsmFile::Read(ScriptAction& value)
{
	bool ret = false;
	if (m_readptr != m_data.end())
	{
		if (std::holds_alternative<ScriptId>(*m_readptr))
		{
			value = std::get<ScriptId>(*m_readptr++);
			ret = true;
		}
		else if (std::holds_alternative<ScriptJump>(*m_readptr))
		{
			value = std::get<ScriptJump>(*m_readptr++);
			ret = true;
		}
		else
		{
			return false;
		}
	}
	return ret;
}

bool AsmFile::Read(Instruction& value)
{
	bool ret = false;
	if (m_readptr != m_data.end())
	{
		if (std::holds_alternative<Instruction>(*m_readptr))
		{
			value = std::get<Instruction>(*m_readptr++);
			ret = true;
		}
	}
	return ret;
}

bool AsmFile::Write(const std::string& data)
{
	if (!m_nextline.instruction.empty())
	{
		PushNextLine();
	}
	m_nextline.instruction = FindMapKey(INSTRUCTIONS, Inst::DC)->first;
	m_nextline.width = FindMapKey(WIDTHS, Width::L)->first;
	m_nextline.operand = data;
	return true;
}

bool AsmFile::Write(const String& data)
{
	if (!m_nextline.instruction.empty())
	{
		PushNextLine();
	}
	m_nextline.instruction = FindMapKey(INSTRUCTIONS, Inst::DC)->first;
	m_nextline.width = FindMapKey(WIDTHS, Width::B)->first;
	m_nextline.operand = FormatStringLiteral(data.value);
	return true;
}

bool AsmFile::Write(const Label& label)
{
	PushNextLine();
	m_nextline.label = label.label;
	return true;
}

bool AsmFile::Write(const Comment& comment)
{
	if (!m_nextline.comment.empty())
	{
		PushNextLine();
	}
	if (comment.comment[0] != ';')
	{
		m_nextline.comment += "; ";
	}
	m_nextline.comment += comment.comment;
	return true;
}

bool AsmFile::Write(const IncludeFile& file)
{
	if (!m_nextline.instruction.empty())
	{
		PushNextLine();
	}
	m_nextline.instruction = FindMapKey(INSTRUCTIONS, file.type == FileType::ASSEMBLER ? Inst::INCLUDE : Inst::INCBIN)->first;
	m_nextline.operand = "\"";
	m_nextline.operand += file.path.string();
	m_nextline.operand += "\"";
	return true;
}

bool AsmFile::Write(const Define& define)
{
	// The name is emitted as the line's label, so this always starts a fresh line.
	PushNextLine();
	m_nextline.label = define.name;
	m_nextline.instruction = FindMapKey(INSTRUCTIONS, Inst::EQU)->first;
	switch (define.width)
	{
	case Width::B:
		m_nextline.operand = ToAsmValue(static_cast<uint8_t>(define.value), AsmFile::Base::HEX);
		break;
	case Width::W:
		m_nextline.operand = ToAsmValue(static_cast<uint16_t>(define.value), AsmFile::Base::HEX);
		break;
	default:
		m_nextline.operand = ToAsmValue(static_cast<uint32_t>(define.value), AsmFile::Base::HEX);
		break;
	}
	return true;
}

bool AsmFile::Write(const NewLine&)
{
	PushNextLine();
	return true;
}

bool AsmFile::Write(const Align& align)
{
	if (!m_nextline.instruction.empty())
	{
		PushNextLine();
	}
	m_nextline.instruction = FindMapKey(INSTRUCTIONS, Inst::ALIGN)->first;
	m_nextline.operand = ToAsmValue(align.amount, AsmFile::Base::HEX);
	return true;
}

bool AsmFile::Write(const ScriptId& script_id)
{
	if (!m_nextline.instruction.empty())
	{
		PushNextLine();
	}
	m_nextline.instruction = FindMapKey(INSTRUCTIONS, Inst::SCRIPTID)->first;
	m_nextline.operand = ToAsmValue(static_cast<uint16_t>(script_id.script_id)) + "," + ToAsmValue(static_cast<uint16_t>(script_id.offset));
	return true;
}

bool AsmFile::Write(const ScriptJump& jump)
{
	if (!m_nextline.instruction.empty())
	{
		PushNextLine();
	}
	m_nextline.instruction = FindMapKey(INSTRUCTIONS, Inst::SCRIPTJUMP)->first;
	m_nextline.operand = ToAsmValue(jump.func) + "," + ToAsmValue(static_cast<uint16_t>(jump.offset));
	return true;
}

bool AsmFile::Write(const ScriptAction& action)
{
	if (!action)
	{
		return false;
	}
	return std::visit([this](const auto& arg) {return Write(arg); }, *action);
}

bool AsmFile::Write(const Instruction& ins)
{
	AsmLine newline = ins.ToAsmLine();
	if (!m_nextline.instruction.empty())
	{
		PushNextLine();
	}
	newline.comment = m_nextline.comment;
	newline.label = m_nextline.label;
	m_nextline = newline;

	return true;
}

bool AsmFile::ParseLine(AsmFile::AsmLine& line, const std::string& str)
{
	std::string s(str);
	size_t end = 0;
	end = FindUnquoted(s, ';');
	if (end != std::string::npos)
	{
		line.comment = Trim(s.substr(end));
		s = s.substr(0, end);
	}
	else
	{
		line.comment = "";
	}
	if (!std::isspace(s[0]))
	{
		end = s.find(":");
		if (end == std::string::npos) return false;
		line.label = Trim(s.substr(0, end));
		s = s.substr(end + 1);
	}
	else
	{
		line.label = "";
	}
	s = Trim(s);
	end = s.find_first_of(" \t");
	if (end != std::string::npos)
	{
		line.instruction = Trim(s.substr(0, end));
		s = s.substr(end + 1);
	}
	else
	{
		line.instruction = s;
		s = std::string();
	}
	// CPU opcodes are normalized for parser comparisons, but assembler macros are
	// case-sensitive source identifiers and must round-trip exactly as written.
	// Previously every unknown token was lowercased here, turning e.g. SetFlag
	// into setflag whenever an edited file was written during an in-editor build.
	const std::size_t width_separator = line.instruction.find('.');
	const std::string base_instruction = line.instruction.substr(0, width_separator);
	const std::string width_suffix = width_separator == std::string::npos
		? std::string() : line.instruction.substr(width_separator + 1);
	const std::string lower_base = str_to_lower(base_instruction);
	const auto directive = std::find_if(INSTRUCTIONS.cbegin(), INSTRUCTIONS.cend(),
		[&lower_base](const auto& entry) { return str_to_lower(entry.first) == lower_base; });
	if (directive != INSTRUCTIONS.cend())
	{
		line.instruction = directive->first;
		if (width_separator != std::string::npos)
		{
			line.instruction += "." + str_to_lower(width_suffix);
		}
	}
	else if (IsCpuMnemonic(base_instruction))
	{
		line.instruction = str_to_lower(line.instruction);
	}
	line.operand = Trim(s);
	end = line.instruction.find_first_of(".");
	line.width = "";
	if (end != std::string::npos)
	{
		line.width = line.instruction[end + 1];
		line.instruction = line.instruction.substr(0, end);
	}

	return true;
}

int64_t AsmFile::ParseValue(std::string val)
{
	return ParseValue(val, m_defines);
}

int64_t AsmFile::ParseValue(std::string val, const std::map<std::string, std::string>& defines)
{
	const std::unordered_map<char, int> bases{ {'$', 16}, {'@', 8}, {'%', 2}, {'^', 32}, {'"', 256}, {'\'', 256} };

	val.erase(std::remove_if(val.begin(), val.end(), ::isspace), val.end());
	int64_t num = -1;
	bool neg = false;

	// Chase chained symbol definitions (e.g. "A: equ B", "B: equ C") to their final value,
	// guarding against cycles.
	std::set<std::string> visited;
	while (defines.count(val) > 0 && visited.insert(val).second)
	{
		val = defines.at(val);
	}

	// A simple parenthesised binary expression, as produced by equ definitions that compute one
	// symbol relative to another (e.g. "ITM_EKEEKE: equ (SPR_EKEEKE-ITEMS_BEGIN)"). Only a single
	// top-level +/- is supported - enough for the offset-from-base pattern used in practice.
	if (val.size() > 2 && val.front() == '(' && val.back() == ')')
	{
		const std::string inner = val.substr(1, val.size() - 2);
		int depth = 0;
		for (std::size_t i = 0; i < inner.size(); ++i)
		{
			const char c = inner[i];
			if (c == '(')
			{
				++depth;
			}
			else if (c == ')')
			{
				--depth;
			}
			else if (depth == 0 && i > 0 && (c == '+' || c == '-'))
			{
				const int64_t lhs = ParseValue(inner.substr(0, i), defines);
				const int64_t rhs = ParseValue(inner.substr(i + 1), defines);
				if (lhs == -1 || rhs == -1)
				{
					return -1;
				}
				return (c == '+') ? (lhs + rhs) : (lhs - rhs);
			}
		}
	}

	if (val.length() == 0)
	{
		return num;
	}
	if (val[0] == '-')
	{
		neg = true;
		val.erase(0, 1);
	}
	if (bases.find(val[0]) != bases.end())
	{
		char basesym = val[0];
		int base = bases.find(basesym)->second;
		val.erase(0, 1);
		if (base < 32)
		{
			// Numeric, not base 10
			std::size_t len = 0;
			num = std::stoul(val, &len, base);
			if (len != val.size())
			{
				return -1;
			}
		}
		else if (base == 256)
		{
			// String literal
			if (val.back() != basesym)
			{
				return -1;
			}
			for (std::size_t i = 0; i < val.size() - 1; ++i)
			{
				if (val[i] == basesym)
				{
					if (i == val.size() - 2)
					{
						// bad string
						return -1;
					}
					else if (val[i + 1] == basesym)
					{
						// Double quoted
						++i;
						num <<= 8;
						num |= val[i];
					}
					else
					{
						// EOS
						break;
					}
				}
				num <<= 8;
				num |= val[i];
			}
		}
		else
		{
			// Control character
			num = static_cast<int64_t>(val[0] - '@');
		}
	}
	else if (std::isdigit(val[0]))
	{
		std::size_t len = 0;
		num = std::stoull(val, &len);
		if (len != val.size())
		{
			return -1;
		}
	}
	else
	{
		return -1;
	}
	if (neg)
	{
		num = (~num + 1) & 0xFFFFFFFF;
	}
	return num;
}

AsmFile::Width AsmFile::GetWidth(const AsmLine& line)
{
	auto it = WIDTHS.find(line.width);
	if (it == WIDTHS.end())
	{
		return Width::NONE;
	}
	return it->second;
}

template<>
bool AsmFile::ProcessInst<AsmFile::Inst::DC>(const AsmFile::AsmLine& line)
{
	Width width = GetWidth(line);
	if (width == Width::NONE)
	{
		return false;
	}
	for (const std::string& word : SplitOperands(line.operand))
	{
		std::string literal;
		if (width == Width::B && ParseStringLiteral(word, literal))
		{
			for (const unsigned char c : literal)
			{
				m_data.emplace_back(static_cast<uint8_t>(c));
			}
			continue;
		}
		auto result = ParseValue(word);
		if (result != -1)
		{
			for (std::size_t i = 0; i < static_cast<std::size_t>(width); ++i)
			{
				uint8_t byte = (result >> ((static_cast<std::size_t>(width) - i - 1) * 8)) & 0xFF;
				m_data.emplace_back(byte);
			}
		}
		else
		{
			m_data.emplace_back(word);
		}
	}
	return true;
}

template<>
bool AsmFile::ProcessInst<AsmFile::Inst::DCB>(const AsmFile::AsmLine& line)
{
	Width width = GetWidth(line);
	if (width == Width::NONE)
	{
		return false;
	}

	std::string word;

	std::stringstream ss(line.operand);
	std::getline(ss, word, ',');
	auto repeats = ParseValue(word);
	if (repeats < 1)
	{
		return false;
	}
	std::getline(ss, word, ',');
	auto val = ParseValue(word);
	for (int i = 0; i < repeats; ++i)
	{
		if (val != -1)
		{
			for (std::size_t j = 0; j < static_cast<std::size_t>(width); ++j)
			{
				uint8_t byte = (val >> ((static_cast<std::size_t>(width) - j - 1) * 8)) & 0xFF;
				m_data.push_back(byte);
			}
		}
		else
		{
			m_data.push_back(word);
		}
	}

	return true;
}

template<>
bool AsmFile::ProcessInst<AsmFile::Inst::INCLUDE>(const AsmFile::AsmLine& line)
{
	m_data.push_back(IncludeFile(line.operand, FileType::ASSEMBLER));
	return true;
}

template<>
bool AsmFile::ProcessInst<AsmFile::Inst::INCBIN>(const AsmFile::AsmLine& line)
{
	m_data.push_back(IncludeFile(line.operand, FileType::BINARY));
	return true;
}

template<>
bool AsmFile::ProcessInst<AsmFile::Inst::ALIGN>(const AsmFile::AsmLine& /*line*/)
{
	return true;
}

template<>
bool AsmFile::ProcessInst<AsmFile::Inst::SCRIPTID>(const AsmFile::AsmLine& line)
{
	Width width = GetWidth(line);
	if (width != Width::NONE)
	{
		return false;
	}

	std::string word;
	std::stringstream ss(line.operand);
	std::getline(ss, word, ',');
	int64_t val = ParseValue(word);
	if (val < 0)
	{
		return false;
	}
	uint16_t id = static_cast<uint16_t>(val);
	std::getline(ss, word, ',');
	val = ParseValue(word);
	if (val < 0)
	{
		return false;
	}
	uint16_t pos = static_cast<uint16_t>(val);

	m_data.push_back(ScriptId(id, pos));
	
	return true;
}

template<>
bool AsmFile::ProcessInst<AsmFile::Inst::SCRIPTJUMP>(const AsmFile::AsmLine& line)
{
	Width width = GetWidth(line);
	if (width != Width::NONE)
	{
		return false;
	}

	std::string word;
	std::stringstream ss(line.operand);
	std::getline(ss, word, ',');
	std::string func = word;
	std::getline(ss, word, ',');
	int64_t val = ParseValue(word);
	if (val < 0)
	{
		return false;
	}
	uint16_t pos = static_cast<uint16_t>(val);

	if (func.empty() == false)
	{
		m_data.push_back(ScriptJump(func, pos));
	}
	return true;
}

template<>
bool AsmFile::ProcessInst<AsmFile::Inst::EQU>(const AsmFile::AsmLine& line)
{
	// The symbol being defined is this line's label. A bodyless `equ` is malformed, and
	// a value that will not resolve (a forward reference, an expression referring to a
	// symbol from another file) is left out rather than stored as a bogus number.
	if (line.label.empty())
	{
		return false;
	}
	const int64_t value = ParseValue(line.operand);
	if (value < 0)
	{
		return false;
	}
	m_data.push_back(Define(line.label, value));
	return true;
}

template<>
bool AsmFile::ProcessInst<AsmFile::Inst::GENERIC>(const AsmFile::AsmLine& line)
{
	auto ins = Instruction::FromAsmLine(line);
	if (ins.mnemonic != "invalid")
	{
		m_data.push_back(ins);
		return true;
	}
	return false;
}


bool AsmFile::ProcessLine(const AsmFile::AsmLine& line)
{
	auto it = INSTRUCTIONS.find(line.instruction);
	if (it == INSTRUCTIONS.end())
	{
		return ProcessInst<Inst::GENERIC>(line);
	}
	switch (it->second)
	{
	case Inst::DC:         return ProcessInst<Inst::DC>(line);
	case Inst::DCB:        return ProcessInst<Inst::DCB>(line);
	case Inst::INCLUDE:    return ProcessInst<Inst::INCLUDE>(line);
	case Inst::INCBIN:     return ProcessInst<Inst::INCBIN>(line);
	case Inst::ALIGN:      return ProcessInst<Inst::ALIGN>(line);
	case Inst::SCRIPTID:   return ProcessInst<Inst::SCRIPTID>(line);
	case Inst::SCRIPTJUMP: return ProcessInst<Inst::SCRIPTJUMP>(line);
	case Inst::EQU:        return ProcessInst<Inst::EQU>(line);
	default:			   return false;
	}
}

std::string AsmFile::ToAsmLine(const AsmFile::AsmLine& line)
{
	std::ostringstream ss;
	if (!line.label.empty())
	{
		ss << std::setw(20) << std::left;
		ss << (line.label + ":");
	}
	else if (!line.instruction.empty())
	{
		ss << std::string(20, ' ');
	}
	if (!line.instruction.empty())
	{
		ss << std::setw(0) << ' ';
		if (line.width.empty())
		{
			ss << std::setw(8) << std::left << line.instruction;
		}
		else
		{
			ss << std::setw(8) << std::left << (line.instruction + "." + line.width);
		}
		if (!line.args.empty())
		{
			ss << line.instruction + "(" + line.args + ")";
		}
		if (!line.operand.empty())
		{
			ss << ' ';
			if (!line.comment.empty())
			{
				ss << std::setw(10) << std::left;
			}
			ss << line.operand;
		}
	}
	if (!line.comment.empty())
	{
		ss << std::setw(0);
		if (!line.instruction.empty())
		{
			ss << "    ";
		}
		ss << line.comment;
	}
	return ss.str();
}

std::string AsmFile::ToAsmValue(const std::string& value)
{
	return value;
}

std::string AsmFile::ToAsmValue(const Immediate& value)
{
	return "#" + ToAsmValue(value.val, Base::HEX);
}

std::string AsmFile::ToAsmValue(uint64_t value)
{
	return 	ToAsmValue(value, Base::HEX);
}

std::string AsmFile::ToAsmValue(int64_t value)
{
	return 	ToAsmValue(value, Base::HEX);
}

std::string AsmFile::ToAsmValue(uint32_t value)
{
	return 	ToAsmValue(value, Base::HEX);
}

std::string AsmFile::ToAsmValue(int32_t value)
{
	return 	ToAsmValue(value, Base::HEX);
}

std::string AsmFile::ToAsmValue(uint16_t value)
{
	return 	ToAsmValue(value, Base::HEX);
}

std::string AsmFile::ToAsmValue(int16_t value)
{
	return 	ToAsmValue(value, Base::HEX);
}

std::string AsmFile::ToAsmValue(uint8_t value)
{
	return 	ToAsmValue(value, Base::HEX);
}

std::string AsmFile::ToAsmValue(int8_t value)
{
	return 	ToAsmValue(value, Base::HEX);
}

void AsmFile::PushNextLine()
{
	m_asm.push_back(m_nextline);
	ProcessLine(m_nextline);
	m_nextline.Clear();
}

bool AsmFile::AsmLine::Empty() const
{
	return (label.empty() &&
		instruction.empty() &&
		width.empty() &&
		operand.empty() &&
		comment.empty() &&
		args.empty());
}

void AsmFile::AsmLine::Clear()
{
	label = "";
	instruction = "";
	width = "";
	args = "";
	operand = "";
	comment = "";
}

std::ostream& operator<<(std::ostream& stream, AsmFile& file)
{
	return file.PrintFile(stream);
}

bool AsmFile::Define::operator==(const Define& rhs) const
{
	// Width is a formatting hint rather than part of the symbol, and reading always
	// yields Width::L, so comparing it would make a written Define differ from the same
	// Define read back.
	return this->name == rhs.name && this->value == rhs.value;
}

bool AsmFile::Define::operator!=(const Define& rhs) const
{
	return !(*this == rhs);
}

bool AsmFile::ScriptId::operator==(const ScriptId& rhs) const
{
	return this->script_id == rhs.script_id;
}

bool AsmFile::ScriptId::operator!=(const ScriptId& rhs) const
{
	return !(*this == rhs);
}

bool AsmFile::ScriptJump::operator==(const ScriptJump& rhs) const
{
	return this->func == rhs.func;
}

bool AsmFile::ScriptJump::operator!=(const ScriptJump& rhs) const
{
	return !(*this == rhs);
}

} // namespace Landstalker
