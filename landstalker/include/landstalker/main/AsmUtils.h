#ifndef _ASM_UTILS_H_
#define _ASM_UTILS_H_

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>
#include <landstalker/main/Rom.h>
#include <landstalker/main/DataManager.h>

namespace Landstalker {

namespace Asm
{
	uint16_t PCRel16(uint32_t pc, uint32_t loc);
	uint8_t PCRel8(uint32_t pc, uint32_t loc);
	std::pair<std::string, ByteVectorPtr> WriteAddress32(const std::string& pc, uint32_t addr);
	std::pair<std::string, ByteVectorPtr> WriteOffset16(const Rom& rom, const std::string& pc, uint32_t addr);
	std::pair<std::string, ByteVectorPtr> WriteOffset8(const Rom& rom, const std::string& pc, uint32_t addr);
}

namespace Disasm
{
	uint32_t PCRel16(uint32_t ins, uint32_t pc);
	uint32_t PCRel8(uint32_t ins, uint32_t pc);
	uint32_t ReadOffset16(const Rom& rom, const std::string& pc);
	uint32_t ReadOffset8(const Rom& rom, const std::string& pc);
}

// Reading and patching instruction operands in assembler source, for values the game keeps
// in its code rather than in a data table. A line is split just enough to read an operand and
// rewrite it in place, so everything else on the line - formatting, comments, constant names
// in other operands - is left as it was.
namespace AsmSource
{
	// One instruction (or indented directive, such as dc.b) line of a routine.
	struct CodeLine
	{
		std::size_t line = 0;
		std::string mnemonic;
		std::vector<std::string> operands;
		// Where the first operand's text starts and ends within the line.
		std::size_t operand_begin = 0;
		std::size_t operand_end = 0;
		// Where the last operand's text ends: the whole operand field is
		// [operand_begin, operands_end).
		std::size_t operands_end = 0;
	};

	std::optional<CodeLine> ParseCodeLine(const std::string& text, std::size_t line);
	// The instruction lines of a routine: from its label to the next label that is not a
	// local (underscore) label, or to the end of the module.
	std::vector<CodeLine> FindRoutine(const std::vector<std::string>& lines, const std::string& routine);
	bool IsImmediate(const CodeLine& line);
	// Throws if the file cannot be read.
	std::vector<std::string> ReadLines(const std::filesystem::path& path);
	// Replaces the line's first operand (or, with whole_field, all of its operands) with text.
	void ReplaceOperand(std::vector<std::string>& lines, const CodeLine& code, const std::string& text, bool whole_field = false);
	// Replaces the trailing comment of a line with "; comment", or, if comment is empty,
	// removes it with the whitespace before it. For a line whose operand has been rewritten,
	// since its comment may describe the old value.
	void SetComment(std::vector<std::string>& lines, std::size_t line, const std::string& comment);
}

} // namespace Landstalker

#endif // _ASM_UTILS_H_
