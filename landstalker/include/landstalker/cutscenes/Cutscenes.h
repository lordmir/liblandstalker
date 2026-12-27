#ifndef _CUTSCENES_H_
#define _CUTSCENES_H_

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// The cutscene actions as data: the game's CSA_xxxx handlers ($000-$15A, dispatched by
// ProcessDialogueScriptAction; behaviours start them with StartLoCutscene / StartHiCutscene, and
// talk scripts and game code call them), each a list of steps, and the module's shared
// subroutines (helpers), each a list of steps too.
//
// An archive holds them as cutscenes/Cutscene<NNN>.yaml (one per id, NNN decimal) and
// cutscenes/helpers.yaml:
//
//   Index: 22
//   Name: ThievesHideoutRaftAsk        # optional
//   Do:
//     - call: Cutscene346
//     - dialogue: 0x01B
//     - if: {yes_no: true}
//       then: [...]
//       else: [...]
//
// Exactly one of Do, Lua (engine-only) and Raw (code no template reads: kept, refused by the
// engine). A step is a YAML value: a word (`abandon`, `redraw`, `restart_bgm`), or a map whose
// first key names it (`dialogue: 0x01B`, `if: test` with `then`/`else`, `repeat: {count | until,
// do}`). CutsceneCode.h reads them from a ROM's or a disassembly's code and writes them back.
namespace Landstalker {
namespace Cutscenes {

// A YAML value as the cutscene files hold it: numbers keep their written form (hex digits or
// decimal), so a file reads back as written; equality ignores the form, the comments and the
// binding.
struct Binding;

struct Value
{
    enum class Type : uint8_t { NONE, INT, STRING, BOOL, LIST, MAP };
    Type type = Type::NONE;
    int64_t number = 0;           // INT, BOOL (0/1)
    uint8_t base = 16;            // INT: 16 (0x...) or 10
    uint8_t digits = 0;           // INT, hex: at least this many digits
    std::string text;             // STRING
    std::vector<Value> items;     // LIST
    std::vector<std::pair<std::string, Value>> fields; // MAP, in order
    std::string comment;          // Written after the value's line (never read)
    // Where the code holds this value (set by the readers in CutsceneCode.cpp; never in YAML)
    std::shared_ptr<const Binding> binding;

    static Value Int(int64_t v, uint8_t digits = 2) { Value x; x.type = Type::INT; x.number = v; x.digits = digits; return x; }
    static Value Dec(int64_t v) { Value x; x.type = Type::INT; x.number = v; x.base = 10; return x; }
    static Value Str(const std::string& s) { Value x; x.type = Type::STRING; x.text = s; return x; }
    static Value Bool(bool b) { Value x; x.type = Type::BOOL; x.number = b ? 1 : 0; return x; }
    static Value List(std::vector<Value> items = {}) { Value x; x.type = Type::LIST; x.items = std::move(items); return x; }
    static Value Map(std::vector<std::pair<std::string, Value>> f = {}) { Value x; x.type = Type::MAP; x.fields = std::move(f); return x; }

    bool IsInt() const { return type == Type::INT; }
    bool IsStr() const { return type == Type::STRING; }
    bool IsMap() const { return type == Type::MAP; }
    bool IsList() const { return type == Type::LIST; }
    // MAP: the field's value, or nullptr
    const Value* Find(const std::string& key) const;
    Value* Find(const std::string& key);
    // MAP: the first key ("" otherwise); STRING: the word
    std::string Op() const;

    bool operator==(const Value& o) const;
    bool operator!=(const Value& o) const { return !(*this == o); }
};

// Kept code no template reads: a ROM's bytes (from its first byte) or a disassembly's text
struct Raw
{
    std::vector<uint8_t> bytes;
    std::string text;
    std::string reason;          // What didn't match, for the engine's refusal
    bool operator==(const Raw& o) const { return bytes == o.bytes && text == o.text; }
};

struct Cutscene
{
    int index = 0;
    std::string name;            // Optional (the `cutscene` labels)
    std::string label;           // The disassembly's label (CSA_0016), for comments
    Value body = Value::List();  // Do: the steps
    std::string lua;             // Lua: engine-only
    std::optional<Raw> raw;
    bool operator==(const Cutscene& o) const { return index == o.index && name == o.name && body == o.body && lua == o.lua && raw == o.raw; }
};

struct Helper
{
    std::string name;            // snake_case of the label: friday_wait
    std::string label;           // FridayWait
    std::string file;            // DA (dialogueactions.asm) or DAH (dialogueactionshelpers.asm)
    std::string after;           // The handler (CutsceneNNN) or helper it is placed right after
    Value body = Value::List();
    std::optional<Raw> raw;
    bool operator==(const Helper& o) const { return name == o.name && file == o.file && after == o.after && body == o.body && raw == o.raw; }
};

struct CutsceneSet
{
    std::vector<Cutscene> cutscenes; // By index, 0 .. N-1
    std::vector<Helper> helpers;     // In the module's order
    const Helper* FindHelper(const std::string& name) const;
    bool operator==(const CutsceneSet& o) const { return cutscenes == o.cutscenes && helpers == o.helpers; }
};

// Names for the comments the YAML carries (never read): each may be empty
struct Names
{
    std::function<std::optional<std::string>(int64_t)> dialogue; // A cutscene dialogue id's label
    std::function<std::optional<std::string>(int64_t)> room;     // RoomNNN (default: Room%03d)
    std::function<std::optional<int64_t>(const std::string&)> room_index;
};

constexpr const char* ARCHIVE_DIR = "cutscenes";
constexpr const char* HELPERS_FILE = "cutscenes/helpers.yaml";
std::string FileName(int index);    // cutscenes/Cutscene022.yaml
std::string CutsceneName(int index); // Cutscene022
std::optional<int> CutsceneIndex(const std::string& name);

// One cutscene file / the helpers file. Throws std::runtime_error naming the file and the
// problem.
Cutscene FromYaml(const std::string& text, const std::string& where);
std::string ToYaml(const Cutscene& cutscene, const Names& names = {});
std::vector<Helper> HelpersFromYaml(const std::string& text, const std::string& where = HELPERS_FILE);
std::string HelpersToYaml(const std::vector<Helper>& helpers, const Names& names = {});

// A value as a YAML flow text (for messages and tests)
std::string FlowText(const Value& v);
// A YAML text as a value (numbers keep their form)
Value ParseValue(const std::string& yaml);

// The rules the steps follow, refused by throwing std::runtime_error naming the cutscene (or
// helper), the step's path and the rule:
// - every step is one of the vocabulary's, with its operands;
// - a {local: name} is read only after a `let` of it on every path to it;
// - a label is unique in its cutscene; goto {cutscene, at} names an existing label;
// - call/goto name an existing cutscene or helper;
// - after a `load_room`, every path reaches `abandon` or the ending (`ending`/`end_game`)
//   before the body returns, and no `self` step follows it (the caller's entity is gone);
// - no `self` step follows a call of drain_to_near_death (a5 is the player afterwards);
// - Lua bodies and Raw are not checked further.
// count: the number of cutscenes (call/goto targets must be below it).
void Check(const CutsceneSet& set);
void CheckCutscene(const Cutscene& cutscene, const CutsceneSet& set);

// The vocabulary's step names (for tests and tools)
std::vector<std::string> StepNames();

// Visits every step of a body (nested ones too), with its path ("Do[3].then[0]")
void ForEachStep(const Value& body, const std::string& path, const std::function<void(const Value&, const std::string&)>& fn);

} // namespace Cutscenes
} // namespace Landstalker

#endif // _CUTSCENES_H_
