#ifndef _CODE_TEMPLATES_H_
#define _CODE_TEMPLATES_H_

#include <yaml-cpp/yaml.h>

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// Code read and written by shape: the machinery the WaitForCondition conditions (ConditionCode.cpp)
// and the room actions (RoomActionCode.cpp) share. A template is one code shape: its lines' bytes
// with holes where the values are, their mnemonics and operands as the disassembly writes them,
// and a YAML pattern with the binders (read, write, where) between the holes and the pattern's
// variables. The generators (tools/gen_condition_templates.py, tools/gen_room_action_templates.py)
// write the templates from the disassembly. Private to liblandstalker.
namespace Landstalker {

class Rom;

namespace CodeTemplates {

// ---------------------------------------------------------------------------------------------
// The templates, as the generators write them

struct RawLine
{
    const char* label;
    const char* rom;
    const char* mnemonic;
    std::vector<const char*> operands;
};

struct RawTemplate
{
    const char* name;
    std::vector<RawLine> lines;
    std::vector<std::pair<const char*, const char*>> read;
    std::vector<std::pair<const char*, const char*>> write;
    std::vector<std::pair<const char*, const char*>> where;
    const char* pattern;
};

// A run of a line's ROM bytes
struct Token
{
    enum class Type { BYTES, HOLE, BRANCH, CALL };
    Type type = Type::BYTES;
    std::vector<int> bytes;  // BYTES
    std::string name;        // HOLE: its name; BRANCH: the label or exit; CALL: the routine
    char kind = 0;           // HOLE: b (a byte as an immediate word), B (a byte), w, l, f (a flag: bit word and
                             // g_Flags address long), a (a flag byte: g_Flags address long)
    bool short_branch = false; // BRANCH: a byte displacement (in the opcode word) rather than a word

    std::size_t Size() const;
};

// A hole whose name starts with _ is foreign: a value of other data the code holds (e.g. RoomData's
// list address and count), read but never part of the pattern and never written
inline bool IsForeign(const std::string& hole)
{
    return !hole.empty() && hole.front() == '_';
}

struct Line
{
    std::string label;
    std::vector<Token> tokens;
    std::string mnemonic;
    std::vector<std::string> operands;
    std::string text; // mnemonic and operands, for messages
    std::size_t size = 0;
    // Other data between two lines of the code ("{gap}"; a disassembly's incbin): any length, which
    // a branch before it to the next line's label gives
    bool gap = false;
};

struct Template
{
    std::string name;
    std::vector<Line> lines;
    std::size_t size = 0; // Without gaps
    std::vector<std::pair<std::string, std::string>> read, write, where;
    std::string pattern;
    std::map<std::string, char> holes; // name -> kind
};

constexpr uint32_t FLAGS_RAM = 0xFF1000; // g_Flags (ram.inc)
constexpr uint32_t FLAG_BYTES = 0x400;   // The bytes a flag id's 13 bits address

std::vector<Token> Tokens(const std::string& rom, const std::string& where);
Template Build(const RawTemplate& raw);

// ---------------------------------------------------------------------------------------------
// The binders' expressions: integers and lists of them, with C's operators and precedence, and
// the functions flags(byte, mask), fbyte(list), fmask(list), seq(a, b), len(list) and log2(n)

struct Value
{
    bool is_list = false;
    int64_t n = 0;
    std::vector<int64_t> list;

    bool operator==(const Value&) const = default;
    static Value Int(int64_t v) { Value x; x.n = v; return x; }
    static Value List(std::vector<int64_t> v) { Value x; x.is_list = true; x.list = std::move(v); return x; }
};

using Env = std::map<std::string, Value>;

Value Eval(const std::string& text, const Env& env);
std::string ValueText(const Value& v);

// Patterns: "=name" (a value or list), "=name:facing" (NE / SE / SW / NW), "${name}" (a number
// in a reference)
extern const char* const FACING_NAMES[4];
std::string Instantiate(const std::string& pattern, const Env& env);
std::optional<int64_t> ScalarInt(const YAML::Node& node);
// Binds the pattern's holes to what node holds; false (why set) unless node is the pattern with
// some values
bool Bind(const YAML::Node& pattern, const YAML::Node& node, Env& vars, const std::string& path, std::string& why);

// ---------------------------------------------------------------------------------------------
// Bytes

uint32_t Big(const std::vector<uint8_t>& b, std::size_t at, int n);
void PutBig(std::vector<uint8_t>& b, std::size_t at, uint32_t v, int n);
std::optional<int64_t> DecodeHole(char kind, const std::vector<uint8_t>& b, std::size_t at);
// The range a hole of this kind holds
std::pair<int64_t, int64_t> HoleRange(char kind);
const char* HoleWhat(char kind);
void EncodeHole(char kind, int64_t v, std::vector<uint8_t>& b, std::size_t at);
std::string Hex(uint32_t v);
std::vector<uint8_t> RomBytes(const Rom& rom, uint32_t address, std::size_t size);
// Throws (what at address isn't the code this library knows) unless the ROM holds expected (hex)
void CheckBytes(const Rom& rom, uint32_t address, const std::string& expected, const std::string& what);

// What the code a template branches to or calls outside itself is
struct Externals
{
    // Exits and other known places, by the name the template gives them
    std::map<std::string, uint32_t> labels;
    // A call's address ({call:Name}); nullopt: any address routine accepts
    std::function<std::optional<uint32_t>(const std::string& name)> call;
    // Whether the code at address is the routine name (a branch or call to a name neither the
    // template nor labels holds); unset: no such name is allowed
    std::function<bool(const std::string& name, uint32_t address)> routine;
};

// Where each hole's bytes are, from the code's first byte
struct HolePlace
{
    std::string name;
    char kind = 0;
    std::size_t offset = 0;
};

// The holes of code bytes b (at address) for template t; or nullopt with the number of lines that
// matched. size: the bytes the template's code spans (gaps included); places: where its holes are.
std::optional<std::map<std::string, int64_t>> MatchBytes(const Rom& rom, const Template& t, const std::vector<uint8_t>& b, uint32_t address,
    const Externals& externals, std::size_t* lines_matched, std::size_t* size = nullptr, std::vector<HolePlace>* places = nullptr);

// ---------------------------------------------------------------------------------------------
// The disassembly's text

struct AsmLine
{
    std::string label;       // A local label just before it (or empty)
    std::string mnemonic;    // Lower case
    std::vector<std::string> operands;
    std::size_t line = 0;    // 1-based
};

std::vector<std::string> SplitOperands(const std::string& text);
std::string StripComment(const std::string& line);
// An operand's text with each number literal ($hex, %binary, decimal) written in decimal, so that
// two spellings of one value ($02, $2, 2) compare equal. A digit inside a name (a0, Sprite1_X) is
// part of the name.
std::string CanonicalNumbers(const std::string& text);
// The global labels' blocks of code: each label (not starting with _) to the next, local labels
// marking the line after them
std::map<std::string, std::vector<AsmLine>> AsmBlocks(const std::vector<std::string>& lines);
// An operand's value: numbers, defines and a + b - c of them; nullopt if this can't read it
std::optional<int64_t> AsmValue(const std::string& text, const std::map<std::string, std::string>& defines);

// The names a template's exits and routines may have in a disassembly: name -> the source's labels
// for it (e.g. _done -> _Done, EndCustomRoomAction). A name that isn't here is written as itself.
using AsmExits = std::map<std::string, std::vector<std::string>>;

// The holes of asm code for template t, or nullopt with the lines matched. A foreign hole's value
// is read if the text has one. A gap line matches a line whose mnemonic is "{gap}".
std::optional<std::map<std::string, int64_t>> MatchAsm(const Template& t, const std::vector<AsmLine>& code,
    const std::map<std::string, std::string>& defines, const AsmExits& exits, std::size_t* lines_matched);

} // namespace CodeTemplates
} // namespace Landstalker

#endif // _CODE_TEMPLATES_H_
