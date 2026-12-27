#ifndef _DIALOGUE_PROGRAM_H_
#define _DIALOGUE_PROGRAM_H_

// The dialogue modules' code as instructions, the same whether read from a ROM or from a
// disassembly's text, and the reading of it into DialogueData. Private to liblandstalker's
// dialogue sources (DialogueCode.cpp's ReadRom, ReadAsm, EncodeRom and WriteAsm).

#include <landstalker/dialogue/Dialogue.h>

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace Landstalker {
class Rom;
namespace Dialogue {
namespace Detail {

using Defines = std::map<std::string, std::string>;
using Options = std::map<std::string, int64_t>;

[[noreturn]] void Fail(const std::string& message);

// ---- Expressions and the assembler's conditionals ----

// Evaluates an assembler expression (numbers $hex %bin decimal, names from options then defines,
// + - * / << >> & | ! ~ = <> < > <= >=, parentheses; comparisons give -1 or 0 as asm68k does).
// nullopt if a name is unknown or the text isn't an expression.
std::optional<int64_t> Eval(const std::string& text, const Defines& defines, const Options& options = {});
// The lines with the ones an inactive "if" branch holds, and the if/else/endif lines themselves,
// blanked (same count, so line numbers stay)
std::vector<std::string> ActiveLines(const std::vector<std::string>& lines, const Defines& defines, const Options& options,
    const std::string& where);
std::vector<std::string> SplitLines(const std::string& text);
std::string JoinLines(const std::vector<std::string>& lines, const std::string& original);
// "NAME: equ value" (or "NAME equ value", "NAME = value") lines of an include file
void ReadEquates(const std::string& text, Defines& defines);

// ---- One line of assembler text ----
struct Field
{
    std::string text;
    std::size_t begin = 0, end = 0; // within the line
};
struct AsmLine
{
    std::string label;          // defined at the line (empty: none)
    std::string mnemonic;       // as written
    std::size_t mnemonic_begin = 0, mnemonic_end = 0;
    std::vector<Field> operands;
    std::size_t comment = std::string::npos; // where ';' starts
};
std::optional<AsmLine> ParseLine(const std::string& text);
std::string Lower(std::string text);
std::string Trim(const std::string& text);

// ---- Instructions ----
struct Opnd
{
    enum Kind : uint8_t { IMM, DREG, AREG, IND, POSTINC, PREDEC, DISP, INDEX, ABS, PCREL, REGLIST, TARGET };
    Kind kind = IMM;
    int64_t value = 0;      // IMM; ABS: the address; DISP INDEX: the displacement; REGLIST: the mask (bit 0 d0 .. bit 15 a7);
                            // PCREL TARGET: the ROM address (ROM only)
    int reg = 0;            // DREG AREG IND POSTINC PREDEC DISP INDEX: the (base) register
    int index = 0;          // INDEX: the index data register
    std::string symbol;     // TARGET: a routine's name (a helper's, j_ stripped) once resolved; the label's text (asm)
                            // PCREL: the label's text (asm)
    int loc = -1;           // TARGET PCREL: the instruction there (an index into Program::insns), -1 outside the modules
    std::size_t begin = 0, end = 0; // asm: the operand's text in the line
    std::string text;       // asm: the operand's text
    uint8_t ext_offset = 0, ext_size = 0; // ROM: where its value is in the instruction's bytes
    bool operator==(const Opnd& o) const;
};

struct Insn
{
    enum Kind : uint8_t { CODE, DATA, ACTION };
    Kind kind = CODE;
    std::string mnemonic;   // CODE: lower case, with its size ("move.w", "moveq", "movem.l", "st", "bsr", "beq", "trap")
    char branch = 0;        // CODE branches: 's' or 'w' (0: unsized, asm)
    std::vector<Opnd> ops;
    std::vector<uint8_t> bytes;   // DATA
    std::vector<int> byte_field;  // DATA (asm): the operand each byte is in
    std::vector<int> field_size;  // DATA (asm): each operand's size in bytes
    // ACTION: a ScriptID (script) or a jump (loc, or routine for a builtin)
    bool script = true;
    int64_t script_id = 0;
    int loc = -1;
    std::string routine;
    std::string target_text;      // asm: ScriptJump's label text
    uint32_t base = 0;            // ROM: the site's base
    // where
    uint32_t address = 0, size = 0; // ROM
    int file = -1;                  // asm: the module's file (index into Program::files)
    std::size_t line = 0;           // asm
    std::size_t mnemonic_begin = 0, mnemonic_end = 0; // asm: the mnemonic's text in the line
    std::vector<std::string> labels; // asm: the labels defined at it
};

struct Module
{
    std::string name;   // Characters, Cutscenes, Shops, SpecialItems
    int begin = 0, end = 0; // instruction indices
    int file = -1;          // asm
};

// The four function modules, in DialogueData's list order
enum ModuleId { MODULE_CHARACTERS = 0, MODULE_CUTSCENES = 1, MODULE_SHOPS = 2, MODULE_SPECIAL = 3 };

// A place a value lives, for writing it back
struct Slot
{
    enum Kind : uint8_t { BYTE, WORD, LONG, QUICK, ACTION, NONE };
    Kind kind = NONE;
    uint32_t address = 0;   // ROM
    uint32_t base = 0;      // ACTION: the site's base (ROM)
    bool sign = false;      // signed rather than unsigned
    struct Part
    {
        int insn = -1;      // asm: the instruction (ACTION: the ScriptID/ScriptJump line)
        int op = -1;        // its operand
        int size = 0;       // the operand's size in bytes (data)
        int first = 0;      // data: the value's first byte in the operand
        int count = 0;      // data: the value's bytes in the operand (size: the whole)
    };
    std::vector<Part> parts;  // asm
    int64_t value_offset = 0; // the code holds value + offset (g_Flags + a flag word)
    int shift = 0;            // the code holds value << shift (-1: an addq's 3-bit count in its opcode)
    std::string prefix, suffix; // asm: the operand's text around the value ("#", "(a0)")
};

// A value of the data, by path: a number, an action, or structure (text that must not change)
struct Val
{
    enum Kind : uint8_t { NUMBER, ACTION, SHAPE };
    Kind kind = NUMBER;
    int64_t number = 0;
    Action action;
    std::string shape;
    bool operator==(const Val&) const = default;
};
using Values = std::vector<std::pair<std::string, Val>>;
// Every value of the data with its path, in a fixed order
Values Enumerate(const DialogueData& data);

struct Program
{
    std::vector<Insn> insns;
    Module modules[4];
    std::vector<std::string> files;          // asm: the modules' file paths (by Insn::file)
    std::map<std::string, int> labels;       // asm: label -> instruction
    std::map<uint32_t, int> by_address;      // ROM
    bool rom = false;
    uint32_t script_start = 0;               // ROM: the blob's address
    uint16_t blob_words = 0;
    std::map<std::string, uint32_t> routines; // ROM: the helpers' addresses
    std::map<int, int> tables;               // a local table (lea's) instruction -> its entry count
    std::vector<uint8_t> image;              // ROM: its bytes
    std::vector<std::vector<std::string>> lines; // asm: each file's lines
};

// What the reader of the modules needs besides them: the table entries (their actions, with slots)
struct TableEntry
{
    Action action;
    int loc = -1;      // a jump's instruction (-1: a script, or a builtin)
    Slot slot;
};

struct ShopRow
{
    Shop shop;
    std::vector<TableEntry> columns; // OnEnter .. OnSteal
    Slot room, item_markup, lifestock_markup;
};
struct SpecialRow
{
    SpecialItem item;
    std::map<int64_t, TableEntry> columns; // the actions
    std::map<int64_t, Slot> data;          // data columns' words
    Slot item_slot, room_slot;
    uint8_t length = 0;
    Slot length_slot;
};

struct ReadInput
{
    Program program;
    std::vector<TableEntry> characters, cutscenes;
    std::vector<ShopRow> shops;
    std::vector<SpecialRow> specials;
};

// A byte stream over data and action instructions (inline blocks, tables)
class Stream
{
public:
    Stream(const Program& p, std::vector<int> insns, std::string where) : m_p(p), m_insns(std::move(insns)), m_where(std::move(where)) {}
    bool AtEnd() const { return m_i >= m_insns.size(); }
    bool AtAction() const { return !AtEnd() && m_byte == 0 && m_p.insns[m_insns[m_i]].kind == Insn::ACTION; }
    bool AtData() const { return !AtEnd() && m_p.insns[m_insns[m_i]].kind == Insn::DATA; }
    // The next instruction (after whole instructions only)
    std::size_t Used() const { return m_i; }
    bool Whole() const { return m_byte == 0; }
    std::optional<uint8_t> PeekByte() const;
    // n bytes, big-endian, and where they are; nullopt if the data isn't there
    std::optional<int64_t> Take(int n, Slot& slot);
    // The next action's instruction, -1 if it isn't one
    int TakeAction();

private:
    const Program& m_p;
    std::vector<int> m_insns;
    std::string m_where;
    std::size_t m_i = 0;
    std::size_t m_byte = 0;
};

struct ReadOutput
{
    std::map<std::string, Slot> slots;
    std::map<std::string, std::string> forms;     // "f/<function>/<i>": the statement's instruction forms
    std::map<std::string, int> function_at;       // function -> its first instruction
    std::map<std::string, std::string> labels;    // asm: function -> its label
    std::map<std::string, std::string> table_labels; // asm: "f/<function>/<i>" -> its local table's label
};

// Builds the functions, names them, and fills data (functions, tables, shops) and out
void ReadFunctions(const ReadInput& input, DialogueData& data, ReadOutput& out);

// The slot of an instruction's operand value
Slot OperandSlot(const Program& p, int insn, int op, int64_t value_offset = 0);
// The slot of an action instruction
Slot ActionSlot(const Program& p, int insn);

// The site-relative action word: decode (ROM)
std::optional<Action> DecodeActionWord(int16_t word, uint32_t base, const Program& program, int* loc, std::string* why);

// ---- ROM ----
// The helpers' addresses in a ROM (throws unless each is found once); variant: which signature
std::map<std::string, std::pair<uint32_t, int>> FindHelpers(const Rom& rom);
// The address a call reaches after j_ stubs (jmp X(pc), jmp (X).l)
uint32_t FollowStubs(const Rom& rom, uint32_t address);
// A masked byte pattern ("41fa ???? d040"), found once (throws otherwise) / every even match
uint32_t FindOnce(const Rom& rom, const std::string& pattern, const std::string& what);
std::vector<uint32_t> FindAll(const Rom& rom, const std::string& pattern, uint32_t begin = 0, uint32_t end = 0);
bool MatchAt(const Rom& rom, uint32_t address, const std::string& pattern);

// Decodes the modules' code from the ROM
void DecodeRom(const Rom& rom, ReadInput& input, std::map<std::string, std::pair<uint32_t, int>>& helpers);

// ---- asm ----
struct AsmContext
{
    const std::map<std::string, std::string>* files = nullptr;
    Defines defines;
    Options options;
};
void DecodeAsm(const AsmContext& context, const std::vector<std::string>& module_files, const std::string& char_table,
    const std::string& cutscene_table, const std::string& shop_table, const std::string& item_table, ReadInput& input);

// Reads a file's lines (with the build's "if" code) as instructions into the program; its labels
// are kept only for the modules (module = true). Returns the instructions' indices.
std::vector<int> ReadAsmFile(const AsmContext& context, const std::string& path, Program& p, bool module = false);

// The text of one statement as asm lines (for emission), labels by function name
std::vector<std::string> EmitStatement(const Statement& statement, const std::function<std::string(const std::string&)>& label,
    const std::function<std::string(const Action&, int)>& action, const Defines& defines, const std::string& table_label);

} // namespace Detail
} // namespace Dialogue
} // namespace Landstalker

#endif // _DIALOGUE_PROGRAM_H_
