#ifndef _CUTSCENE_M68K_H_
#define _CUTSCENE_M68K_H_

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

// The 68000 instructions the cutscene module's code uses, as one form whether they come from a
// ROM's bytes (Decode) or a disassembly's text (Parse): the mnemonic, its size, and each operand's
// mode and value. Both readers give the same Insn for the same code, so the cutscene reader
// (CutsceneCode.cpp) matches its statement templates against either. Each value records where it
// is (its bytes in the ROM, or its line and operand in the text), so that write-back can change it
// in place. Private to liblandstalker.
namespace Landstalker {
namespace Cutscenes {
namespace M68k {

enum class Mode : uint8_t
{
    NONE,
    DN,       // d0-d7
    AN,       // a0-a7 (sp = a7)
    IND,      // (an)
    POSTINC,  // (an)+
    PREDEC,   // -(an)
    DISP,     // d16(an)
    INDEX,    // d8(an,xn.s)
    ABSW,     // (addr).w
    ABSL,     // (addr).l
    PCDISP,   // d16(pc): value = the address it names
    PCINDEX,  // d8(pc,xn.s): value = the address it names (pc + d8)
    IMM,      // #value
    REGLIST,  // movem's list: value = the mask, bit 0 d0 .. bit 15 a7
    TARGET    // a branch or call's target: value = its address (ROM), name = its label (text)
};

// Where a value is kept, for writing it back
struct Place
{
    uint32_t at = 0;      // ROM: the first byte of the value's field
    uint8_t bytes = 0;    // ROM: the field's size (1, 2 or 4); 0: the value can't be written in place
    char kind = 0;        // ROM: 'q' an addq/subq count (bits 9-11 of the word at at, 0 for 8), 'm' a moveq byte (the
                          // low byte of the word at at), 'b' a byte (the low byte of a word at at), 's' a short branch's
                          // byte, 0 plain
    int line = -1;        // Text: the line (0-based in its file)
    int operand = -1;     // Text: the operand's index; -2 a macro's argument list
    int file = -1;        // Text: the file
};

struct Operand
{
    Mode mode = Mode::NONE;
    int reg = 0;              // DN AN IND POSTINC PREDEC DISP INDEX: the register (0-7)
    int64_t value = 0;        // DISP INDEX: the displacement; ABS*: the address; IMM: the value; REGLIST: the mask;
                              // PC*/TARGET: the address (ROM)
    int xreg = 0;             // INDEX PCINDEX: the index register (0-7 d, 8-15 a)
    bool xlong = false;       // INDEX PCINDEX: the index register's size
    std::string name;         // TARGET: the label (text), or the routine/target name a resolver gives
    std::string hole;         // A template's hole in place of the value
    Place place;

    bool SameShape(const Operand& o) const;
};

struct Insn
{
    std::string op;           // Lower case, without its size: "move", "bsr", "beq", "dbf", "setflag" ...
    char size = 0;            // 'b' 'w' 'l', 's' a short branch, 0 none
    std::vector<Operand> ops;
    uint32_t address = 0;     // ROM: its first byte
    uint32_t length = 0;      // ROM: its bytes
    int line = -1;            // Text: its line
    int file = -1;            // Text: its file
    std::vector<std::string> labels; // Labels just before it (text), or "L<address>" (ROM, branch targets)
    std::string macro;        // Text: the macro it was written as (SetFlag, ClearFlag, TestFlag, SetHeightmap)
    // A data line (dc.b / dc.w): its values, each with its place
    bool data = false;
    std::vector<Operand> words;

    std::string Text() const; // For messages
};

// The value of each name a text uses: the disassembly's defines, or the templates' table
using Symbols = std::function<std::optional<int64_t>(const std::string&)>;

// Decodes the instruction at address. trap #n is followed by its inline word (dc.w), read as its
// second operand. bset/bclr/btst #n of a long address in g_Flags .. g_Flags + $3FF become setflag/
// clrflag/tstflag with the flag id as their operand (IMM). Nullopt for an instruction this doesn't
// know.
std::optional<Insn> Decode(const std::vector<uint8_t>& rom, uint32_t address);

// One line of a disassembly's text (comment stripped), as the instruction it assembles to, with
// the macros SetFlag, ClearFlag, TestFlag and SetHeightmap expanded as macros.inc writes them and
// the flag macros as Decode gives them. A branch's or call's target is TARGET with its name. A hole
// "{name}" may stand for a value (templates). Throws std::runtime_error for text it can't read.
Insn Parse(const std::string& mnemonic, const std::vector<std::string>& operands, const Symbols& symbols, bool holes = false);

// An expression's value: numbers ($hex, %binary, decimal), names, + - * / << >> & | ^ ~ and
// parentheses. Nullopt if a name has no value.
std::optional<int64_t> Evaluate(const std::string& text, const Symbols& symbols);

constexpr uint32_t FLAGS_RAM = 0xFF1000;
constexpr uint32_t FLAG_BYTES = 0x124; // g_Flags to g_PlayerXFlattened: flags, inventory, chests, rooms visited

} // namespace M68k
} // namespace Cutscenes
} // namespace Landstalker

#endif // _CUTSCENE_M68K_H_
