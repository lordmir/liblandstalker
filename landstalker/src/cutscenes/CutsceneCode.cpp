#include <landstalker/cutscenes/CutsceneCode.h>
#include <landstalker/main/Rom.h>

#include "M68k.h"

#include <yaml-cpp/yaml.h>

#include <algorithm>
#include <cctype>
#include <memory>
#include <set>
#include <sstream>
#include <stdexcept>
#include <unordered_map>

namespace Landstalker {
namespace Cutscenes {

#include "CutsceneTemplates.inc"

// Where the code holds a value the readers give (Value::binding)
struct Binding
{
    std::vector<M68k::Place> places; // Each place holds the same raw value
    std::string conv;                // How the value is written (the templates' hole kinds)
    int64_t raw = 0;                 // The code's value
    char size = 0;                   // The operand's size ('b' 'w' 'l'), for the range
    std::string prefix;              // The defines' prefix for the asm writer (FLAG_ ROOM_ ...)
    bool decimal = false;            // Asm: written in decimal
};

namespace {

using M68k::Insn;
using M68k::Mode;
using M68k::Operand;
using M68k::Place;

// ---------------------------------------------------------------------------------------------
// The tables

const std::unordered_map<std::string, int64_t>& SymbolTable()
{
    static const std::unordered_map<std::string, int64_t> table = []
    {
        std::unordered_map<std::string, int64_t> t;
        for (const auto& s : SYMBOLS)
        {
            t.emplace(s.name, static_cast<int64_t>(static_cast<uint32_t>(s.value)));
        }
        return t;
    }();
    return table;
}

std::optional<int64_t> BakedSymbol(const std::string& name)
{
    const auto& t = SymbolTable();
    const auto it = t.find(name);
    if (it == t.cend())
    {
        return std::nullopt;
    }
    return it->second;
}

int64_t Sym(const std::string& name)
{
    const auto v = BakedSymbol(name);
    if (!v)
    {
        throw std::logic_error("no symbol " + name);
    }
    return *v;
}

// The name with this prefix that has this value (the first in the includes' order)
std::optional<std::string> NameOf(const std::string& prefix, int64_t value)
{
    for (const auto& s : SYMBOLS)
    {
        if (static_cast<int64_t>(static_cast<uint32_t>(s.value)) == value && std::string(s.name).compare(0, prefix.size(), prefix) == 0)
        {
            return std::string(s.name);
        }
    }
    return std::nullopt;
}

std::string Hex(int64_t v, int digits = 2)
{
    char buf[32];
    if (v < 0)
    {
        snprintf(buf, sizeof(buf), "-0x%0*llX", digits, static_cast<long long>(-v));
    }
    else
    {
        snprintf(buf, sizeof(buf), "0x%0*llX", digits, static_cast<long long>(v));
    }
    return buf;
}

std::string AsmHex(int64_t v)
{
    char buf[32];
    if (v < 0)
    {
        snprintf(buf, sizeof(buf), "-$%llX", static_cast<long long>(-v));
    }
    else
    {
        snprintf(buf, sizeof(buf), "$%llX", static_cast<long long>(v));
    }
    return buf;
}

std::string Snake(const std::string& name)
{
    std::string out;
    for (std::size_t i = 0; i < name.size(); ++i)
    {
        const char c = name[i];
        if (std::isupper(static_cast<unsigned char>(c)) && i > 0 &&
            (std::islower(static_cast<unsigned char>(name[i - 1])) || std::isdigit(static_cast<unsigned char>(name[i - 1])) ||
             (i + 1 < name.size() && std::islower(static_cast<unsigned char>(name[i + 1])) && std::isupper(static_cast<unsigned char>(name[i - 1])))))
        {
            out += '_';
        }
        out += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    std::string clean;
    for (char c : out)
    {
        if (c == '_' && (clean.empty() || clean.back() == '_'))
        {
            continue;
        }
        clean += c;
    }
    return clean;
}

int RegionIndex(const Rom& rom)
{
    const int r = static_cast<int>(rom.get_region());
    if (r < 0 || r >= 6)
    {
        throw std::runtime_error("The cutscene module's tables don't know this ROM's release");
    }
    return r;
}

// A handler's own local labels: _c<id>...
bool IsLocalLabel(const std::string& name, std::string* id = nullptr)
{
    if (name.size() >= 6 && name.compare(0, 2, "_c") == 0 && std::all_of(name.begin() + 2, name.begin() + 6, [](char c)
        { return std::isxdigit(static_cast<unsigned char>(c)) != 0; }))
    {
        if (id)
        {
            *id = name.substr(2, 4);
        }
        return true;
    }
    return false;
}

bool IsHandlerLabel(const std::string& name)
{
    return name.size() == 8 && name.compare(0, 4, "CSA_") == 0;
}

// The module's own routines the steps stand for: their code is the steps' meaning, not data
const std::set<std::string>& Primitives()
{
    static const std::set<std::string> p = { "_restartBGM", "LoadCutsceneDialogue", "ShowCutsceneDialogueAndWait", "SetRoomNumber",
        "SwapSpriteAppearance", "EndingSequence", "_fadeSteps" };
    return p;
}

// ---------------------------------------------------------------------------------------------
// Converters: a hole's code value as YAML and back

struct Conv
{
    Value value;
    std::string prefix;
};

std::string RoomName(int64_t room)
{
    char buf[16];
    snprintf(buf, sizeof(buf), "Room%03lld", static_cast<long long>(room));
    return buf;
}

std::optional<int64_t> RoomIndex(const std::string& name)
{
    if (name.size() > 4 && name.compare(0, 4, "Room") == 0 && std::all_of(name.begin() + 4, name.end(), [](char c)
        { return std::isdigit(static_cast<unsigned char>(c)) != 0; }))
    {
        return std::stoll(name.substr(4));
    }
    return std::nullopt;
}

const char* const FACINGS[4] = { "NE", "SE", "SW", "NW" };

Value Commented(Value v, const std::optional<std::string>& comment, const std::string& strip = "")
{
    if (comment)
    {
        v.comment = comment->substr(std::min(strip.size(), comment->size()));
    }
    return v;
}

// The YAML a hole of this kind gives for the code's value (size: the operand's)
Conv ToYamlValue(const std::string& kind, int64_t raw, char size)
{
    const auto sign = [&](int64_t v)
    {
        if (size == 'b') return static_cast<int64_t>(static_cast<int8_t>(v & 0xFF));
        if (size == 'w') return static_cast<int64_t>(static_cast<int16_t>(v & 0xFFFF));
        if (size == 'l') return static_cast<int64_t>(static_cast<int32_t>(v & 0xFFFFFFFF));
        return v;
    };
    if (kind == "hex2" || kind.empty()) return { Value::Int(raw, 2), "" };
    if (kind == "hex3") return { Value::Int(raw, 3), "" };
    if (kind == "flag_byte") return { Value::Int((raw - M68k::FLAGS_RAM) * 8, 3), "" };
    if (kind == "hex4") return { Value::Int(raw, 4), "" };
    if (kind == "dec") return { Value::Dec(sign(raw)), "" };
    if (kind == "udec") return { Value::Dec(raw), "" };
    if (kind == "plus1") return { Value::Dec(raw + 1), "" };
    if (kind == "neg") return { Value::Dec(-sign(raw)), "" };
    if (kind == "room") return { Value::Str(RoomName(raw)), "ROOM_" };
    if (kind == "facing")
    {
        if ((raw & 0x3F) != 0)
        {
            throw std::runtime_error("not a facing");
        }
        return { Value::Str(FACINGS[(raw >> 6) & 3]), "DIR_" };
    }
    if (kind == "friday")
    {
        const auto name = NameOf("FRIDAY_", raw);
        if (name)
        {
            return { Value::Str(name->substr(7)), "FRIDAY_" };
        }
        return { Value::Int(raw, 2), "FRIDAY_" };
    }
    if (kind == "sound") return { Commented(Value::Int(raw, 2), NameOf("SND_", raw), "SND_"), "SND_" };
    if (kind == "flag") return { Commented(Value::Int(raw, 3), NameOf("FLAG_", raw), "FLAG_"), "FLAG_" };
    if (kind == "item") return { Commented(Value::Int(raw, 2), NameOf("ITM_", raw), "ITM_"), "ITM_" };
    if (kind == "dialogue") return { Value::Int(raw, 3), "" };
    if (kind == "vfx") return { Commented(Value::Dec(raw), NameOf("VFX_", raw), "VFX_"), "VFX_" };
    if (kind == "slot")
    {
        const int64_t base = Sym("Sprite1_X");
        if (raw < base || (raw - base) % 0x80 != 0 || (raw - base) / 0x80 > 14)
        {
            throw std::runtime_error("not an entity slot");
        }
        return { Value::Dec((raw - base) / 0x80), "" };
    }
    if (kind == "tile_swap")
    {
        if (raw < 8 || raw % 8 != 0)
        {
            throw std::runtime_error("not a tile swap");
        }
        return { Value::Dec(raw / 8 - 1), "" };
    }
    if (kind == "cell") return { Value::List({ Value::Int((raw >> 8) & 0xFF), Value::Int(raw & 0xFF) }), "" };
    if (kind == "door_cell")
    {
        const int64_t r = (raw - (Sym("g_HeightMap") & 0xFFFF)) & 0xFFFF;
        if (r % 2 != 0)
        {
            throw std::runtime_error("not a heightmap cell");
        }
        return { Value::List({ Value::Dec((r / 2) % 0x4A), Value::Dec((r / 2) / 0x4A) }), "" };
    }
    if (kind == "heightmap_cell")
    {
        // (CB12B) A long address within g_HeightMap's 74x74 words, as its cell
        const int64_t r = raw - Sym("g_HeightMap");
        if (r < 0 || r % 2 != 0 || r / 2 >= 0x4A * 0x4A)
        {
            throw std::runtime_error("not a heightmap cell");
        }
        return { Value::List({ Value::Dec((r / 2) % 0x4A), Value::Dec((r / 2) / 0x4A) }), "" };
    }
    throw std::logic_error("no hole kind " + kind);
}

// The code's value for a hole's YAML, or nullopt if the kind can't hold it
std::optional<int64_t> FromYamlValue(const std::string& kind, const Value& v)
{
    const auto num = [&]() -> std::optional<int64_t>
    {
        if (v.type == Value::Type::INT) return v.number;
        return std::nullopt;
    };
    if (kind == "hex2" || kind == "hex3" || kind == "hex4" || kind == "dec" || kind == "udec" || kind.empty() || kind == "sound" ||
        kind == "flag" || kind == "item" || kind == "dialogue" || kind == "vfx")
    {
        return num();
    }
    if (kind == "plus1")
    {
        const auto n = num();
        return n ? std::optional<int64_t>(*n - 1) : std::nullopt;
    }
    if (kind == "neg")
    {
        const auto n = num();
        return n ? std::optional<int64_t>(-*n) : std::nullopt;
    }
    if (kind == "room")
    {
        if (v.type == Value::Type::STRING) return RoomIndex(v.text);
        return num();
    }
    if (kind == "facing")
    {
        if (v.type != Value::Type::STRING) return std::nullopt;
        for (int k = 0; k < 4; ++k)
        {
            if (v.text == FACINGS[k]) return k << 6;
        }
        return std::nullopt;
    }
    if (kind == "friday")
    {
        if (v.type == Value::Type::STRING) return BakedSymbol("FRIDAY_" + v.text);
        return num();
    }
    if (kind == "slot")
    {
        const auto n = num();
        if (!n || *n < 0 || *n > 14) return std::nullopt;
        return Sym("Sprite1_X") + *n * 0x80;
    }
    if (kind == "tile_swap")
    {
        const auto n = num();
        if (!n || *n < 0) return std::nullopt;
        return (*n + 1) * 8;
    }
    if (kind == "cell" || kind == "door_cell")
    {
        if (v.type != Value::Type::LIST || v.items.size() != 2 || !v.items[0].IsInt() || !v.items[1].IsInt()) return std::nullopt;
        const int64_t a = v.items[0].number, b = v.items[1].number;
        if (a < 0 || a > 0xFF || b < 0 || b > 0xFF) return std::nullopt;
        if (kind == "cell") return (a << 8) | b;
        return ((Sym("g_HeightMap") & 0xFFFF) + b * 0x94 + a * 2) & 0xFFFF;
    }
    if (kind == "heightmap_cell")
    {
        // (CB12B) g_HeightMap's cell [x, y]: its address (a long)
        if (v.type != Value::Type::LIST || v.items.size() != 2 || !v.items[0].IsInt() || !v.items[1].IsInt()) return std::nullopt;
        const int64_t a = v.items[0].number, b = v.items[1].number;
        if (a < 0 || a >= 0x4A || b < 0 || b >= 0x4A) return std::nullopt;
        return Sym("g_HeightMap") + b * 0x94 + a * 2;
    }
    if (kind == "flag_byte")
    {
        const auto n = num();
        if (!n || *n < 0 || *n % 8 != 0 || *n / 8 >= M68k::FLAG_BYTES) return std::nullopt;
        return M68k::FLAGS_RAM + *n / 8;
    }
    if (kind.compare(0, 5, "slot+") == 0)
    {
        const auto n = num();
        if (!n || *n < 0 || *n > 14) return std::nullopt;
        return Sym("Sprite1_X") + *n * 0x80 + std::stoll(kind.substr(5));
    }
    if (kind == "minus1")
    {
        const auto n = num();
        return n ? std::optional<int64_t>(*n + 1) : std::nullopt;
    }
    if (kind == "plus1cmp")
    {
        const auto n = num();
        return n ? std::optional<int64_t>(*n - 1) : std::nullopt;
    }
    return std::nullopt;
}

Value Bound(Value v, const std::string& conv, int64_t raw, const Place& place, char size, const std::string& prefix, bool decimal = false)
{
    auto b = std::make_shared<Binding>();
    b->places.push_back(place);
    b->conv = conv;
    b->raw = raw;
    b->size = size;
    b->prefix = prefix;
    b->decimal = decimal;
    v.binding = b;
    return v;
}

// ---------------------------------------------------------------------------------------------
// The code: a ROM's or a disassembly's lines in the module's order

struct SrcLine
{
    int file = 0;
    int number = 0;                                 // 0-based in its file
    std::vector<std::pair<std::size_t, std::size_t>> spans; // Each operand's [begin, end) in the file's line
};

struct Code
{
    bool rom = false;
    std::vector<Insn> lines;
    std::map<std::string, int> at;                  // A label's line
    std::vector<std::string> slots;                 // Each CSA id's handler label
    std::vector<SrcLine> src;                       // Asm: Insn::line indexes these
    std::vector<std::string> label_order;           // The module's labels in order
    std::map<std::string, std::string> label_file;  // DA / DAH
    std::vector<uint32_t> rom_handlers;             // ROM: each slot's target
    uint32_t dispatch = 0, table = 0, module_end = 0;

    const Insn& operator[](int i) const { return lines.at(static_cast<std::size_t>(i)); }
    int size() const { return static_cast<int>(lines.size()); }
    std::optional<int> Find(const std::string& label) const
    {
        const auto it = at.find(label);
        if (it == at.cend()) return std::nullopt;
        return it->second;
    }
};

bool IsBranchOp(const std::string& op)
{
    return op == "bra" || op == "bsr" || op == "jmp" || op == "jsr" || (op.size() == 3 && op[0] == 'b') ||
        (op.size() >= 3 && op[0] == 'd' && op[1] == 'b');
}

bool IsCondBranch(const Insn& in)
{
    return in.op.size() == 3 && in.op[0] == 'b' && in.op != "bra" && in.op != "bsr" && in.op != "bit";
}

std::string TargetName(const Insn& in)
{
    for (const auto& o : in.ops)
    {
        if (o.mode == Mode::TARGET) return o.name;
    }
    return {};
}

// A ROM's module, decoded with the release's labels
Code LoadRom(const Rom& rom)
{
    Code code;
    code.rom = true;
    const int r = RegionIndex(rom);
    const auto& bytes = rom.get_vec();
    std::map<uint32_t, std::vector<std::string>> labels;
    std::map<uint32_t, bool> data_at;
    std::map<uint32_t, std::string> names; // For targets
    bool helpers = false;
    for (const auto& l : MODULE_LABELS)
    {
        const std::string name = l.name;
        if (name == "_ModuleEnd")
        {
            code.module_end = l.address[r];
            continue;
        }
        if (name == "FridayCastSpell") helpers = true;
        code.label_order.push_back(name);
        code.label_file[name] = helpers ? "DAH" : "DA";
        if (l.address[r] == 0) continue;
        labels[l.address[r]].push_back(name);
        if (l.data) data_at[l.address[r]] = true;
        names.emplace(l.address[r], name);
    }
    for (const auto& e : EXTERNALS)
    {
        names.emplace(e.address[r], e.name);
    }
    code.dispatch = labels.empty() ? 0 : labels.begin()->first;
    for (const auto& [a, ls] : labels)
    {
        if (std::find(ls.begin(), ls.end(), "CustomScriptActionTable") != ls.end()) code.table = a;
    }
    if (!code.dispatch || !code.table || !code.module_end || code.module_end > bytes.size())
    {
        throw std::runtime_error("The cutscene module's labels aren't in this ROM");
    }
    const auto name_of = [&](int64_t address) -> std::string
    {
        const auto it = names.find(static_cast<uint32_t>(address));
        if (it != names.cend()) return it->second;
        char buf[16];
        snprintf(buf, sizeof(buf), "$%06llX", static_cast<long long>(address));
        return buf;
    };
    uint32_t a = code.dispatch;
    while (a < code.module_end)
    {
        const auto lit = labels.find(a);
        if (data_at.count(a))
        {
            auto next = labels.upper_bound(a);
            const uint32_t end = next == labels.end() ? code.module_end : next->first;
            Insn d;
            d.data = true;
            d.address = a;
            d.length = end - a;
            d.op = "dc";
            d.size = 'b';
            for (uint32_t k = a; k < end; ++k)
            {
                Operand o;
                o.mode = Mode::IMM;
                o.value = bytes[k];
                o.place = { k, 1, 0 };
                d.words.push_back(o);
            }
            d.labels = lit->second;
            code.lines.push_back(d);
            a = end;
            continue;
        }
        auto in = M68k::Decode(bytes, a);
        if (!in)
        {
            char buf[64];
            snprintf(buf, sizeof(buf), "an instruction the reader doesn't know at $%06X", a);
            throw std::runtime_error(buf);
        }
        for (auto& o : in->ops)
        {
            if (o.mode == Mode::TARGET || o.mode == Mode::PCDISP || o.mode == Mode::PCINDEX)
            {
                o.name = name_of(o.value);
            }
            else if (o.mode == Mode::ABSL && names.count(static_cast<uint32_t>(o.value)) && (in->op == "lea" || in->op == "pea"))
            {
                o.name = name_of(o.value);
            }
        }
        if (lit != labels.end())
        {
            in->labels = lit->second;
        }
        code.lines.push_back(*in);
        a += in->length;
    }
    if (a != code.module_end)
    {
        throw std::runtime_error("The cutscene module's code runs past its end");
    }
    for (int i = 0; i < code.size(); ++i)
    {
        for (const auto& l : code.lines[static_cast<std::size_t>(i)].labels)
        {
            code.at.emplace(l, i);
        }
    }
    // The slots: bra.w from CustomScriptActionTable up to the first code label after it
    const auto t = code.Find("CustomScriptActionTable");
    for (int i = *t; i < code.size(); ++i)
    {
        const Insn& in = code[i];
        if (i != *t && !in.labels.empty()) break;
        if (in.op != "bra" || in.size != 'w')
        {
            throw std::runtime_error("The cutscene dispatch table holds something other than bra.w");
        }
        code.slots.push_back(TargetName(in));
        code.rom_handlers.push_back(static_cast<uint32_t>(in.ops[0].value));
    }
    return code;
}

// ---------------------------------------------------------------------------------------------
// The disassembly's text

std::vector<std::string> SplitLines(const std::string& text)
{
    std::vector<std::string> lines;
    std::string cur;
    for (char c : text)
    {
        if (c == '\n')
        {
            lines.push_back(cur);
            cur.clear();
        }
        else
        {
            cur += c;
        }
    }
    if (!cur.empty()) lines.push_back(cur);
    return lines;
}

// A line's parts, with each operand's span
struct Parsed
{
    std::string label;
    std::string mnemonic;
    std::vector<std::string> operands;
    std::vector<std::pair<std::size_t, std::size_t>> spans;
};

Parsed ParseLine(const std::string& raw)
{
    Parsed p;
    // The comment: a ';' outside quotes
    std::size_t end = raw.size();
    bool quote = false;
    for (std::size_t i = 0; i < raw.size(); ++i)
    {
        if (raw[i] == '\'' || raw[i] == '"') quote = !quote;
        if (raw[i] == ';' && !quote)
        {
            end = i;
            break;
        }
    }
    std::size_t i = 0;
    if (end > 0 && (std::isalpha(static_cast<unsigned char>(raw[0])) || raw[0] == '_'))
    {
        std::size_t k = 0;
        while (k < end && (std::isalnum(static_cast<unsigned char>(raw[k])) || raw[k] == '_')) ++k;
        p.label = raw.substr(0, k);
        i = k;
        if (i < end && raw[i] == ':') ++i;
    }
    while (i < end && std::isspace(static_cast<unsigned char>(raw[i]))) ++i;
    std::size_t m = i;
    while (m < end && !std::isspace(static_cast<unsigned char>(raw[m]))) ++m;
    p.mnemonic = raw.substr(i, m - i);
    i = m;
    while (i < end && std::isspace(static_cast<unsigned char>(raw[i]))) ++i;
    // Operands: split at commas outside parentheses
    std::size_t e = end;
    while (e > i && std::isspace(static_cast<unsigned char>(raw[e - 1]))) --e;
    if (i < e)
    {
        int depth = 0;
        std::size_t start = i;
        for (std::size_t k = i; k <= e; ++k)
        {
            if (k == e || (raw[k] == ',' && depth == 0))
            {
                std::size_t a = start, b = k;
                while (a < b && std::isspace(static_cast<unsigned char>(raw[a]))) ++a;
                while (b > a && std::isspace(static_cast<unsigned char>(raw[b - 1]))) --b;
                p.operands.push_back(raw.substr(a, b - a));
                p.spans.push_back({ a, b });
                start = k + 1;
                continue;
            }
            if (raw[k] == '(') ++depth;
            if (raw[k] == ')') --depth;
        }
    }
    return p;
}

M68k::Symbols DefineSymbols(const std::map<std::string, std::string>& defines, const std::set<std::string>& module_labels,
    std::shared_ptr<std::map<std::string, std::optional<int64_t>>> memo)
{
    auto self = std::make_shared<M68k::Symbols>();
    *self = [&defines, &module_labels, memo, self](const std::string& name) -> std::optional<int64_t>
    {
        const auto m = memo->find(name);
        if (m != memo->end()) return m->second;
        if (module_labels.count(name))
        {
            return std::nullopt;
        }
        const auto it = defines.find(name);
        if (it == defines.cend())
        {
            return std::nullopt;
        }
        (*memo)[name] = std::nullopt; // No cycles
        const auto v = M68k::Evaluate(it->second, *self);
        (*memo)[name] = v;
        return v;
    };
    // The function captures itself through the shared pointer (kept alive by the returned copy's capture)
    return [self](const std::string& name) { return (*self)(name); };
}

Code LoadAsm(const AsmFiles& files, const std::map<std::string, std::string>& defines, const BuildOptions& options)
{
    Code code;
    const std::vector<std::pair<std::string, const std::string*>> texts = { { "JT", &files.jumptable }, { "DA", &files.actions },
        { "DAH", &files.helpers } };
    // The module's labels, for operands naming them
    std::set<std::string> module_labels;
    for (const auto& [tag, text] : texts)
    {
        for (const auto& line : SplitLines(*text))
        {
            const Parsed p = ParseLine(line);
            if (!p.label.empty()) module_labels.insert(p.label);
        }
    }
    auto memo = std::make_shared<std::map<std::string, std::optional<int64_t>>>();
    const M68k::Symbols symbols = DefineSymbols(defines, module_labels, memo);
    std::vector<std::string> pending;
    bool data_label = false;
    for (std::size_t f = 0; f < texts.size(); ++f)
    {
        const auto lines = SplitLines(*texts[f].second);
        // if / else / endif: a stack of (active, taken)
        std::vector<std::pair<bool, bool>> conds;
        const auto active = [&]()
        {
            return std::all_of(conds.begin(), conds.end(), [](const auto& c) { return c.first; });
        };
        for (std::size_t n = 0; n < lines.size(); ++n)
        {
            const Parsed p = ParseLine(lines[n]);
            const std::string where = texts[f].first + ":" + std::to_string(n + 1);
            const std::string mn = p.mnemonic;
            std::string lower = mn;
            for (auto& c : lower) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if (lower == "if")
            {
                bool on = false;
                if (!p.operands.empty())
                {
                    const auto it = options.find(p.operands[0]);
                    on = it != options.cend() ? it->second != 0 : M68k::Evaluate(p.operands[0], symbols).value_or(0) != 0;
                }
                conds.push_back({ on, on });
                continue;
            }
            if (lower == "else")
            {
                if (conds.empty()) throw std::runtime_error(where + ": else without if");
                conds.back().first = !conds.back().second;
                continue;
            }
            if (lower == "endif")
            {
                if (conds.empty()) throw std::runtime_error(where + ": endif without if");
                conds.pop_back();
                continue;
            }
            if (!active()) continue;
            if (!p.label.empty())
            {
                if (p.label != "CutsceneDispatch" && p.label != "DialogueActions" && p.label != "DialogueActionsHelpers")
                {
                    pending.push_back(p.label);
                    code.label_order.push_back(p.label);
                    code.label_file[p.label] = f == 2 ? "DAH" : "DA";
                    data_label = lower == "dc.b" || lower == "dc.w";
                }
            }
            if (mn.empty() || lower == "module" || lower == "modend" || lower == "even" || lower == "align")
            {
                continue;
            }
            SrcLine s;
            s.file = static_cast<int>(f);
            s.number = static_cast<int>(n);
            s.spans = p.spans;
            const int src_index = static_cast<int>(code.src.size());
            code.src.push_back(s);
            Insn in;
            try
            {
                in = M68k::Parse(mn, p.operands, symbols);
            }
            catch (const std::exception& e)
            {
                throw std::runtime_error(where + ": " + e.what());
            }
            in.line = src_index;
            in.file = static_cast<int>(f);
            for (std::size_t k = 0; k < in.ops.size(); ++k)
            {
                in.ops[k].place.line = src_index;
                in.ops[k].place.file = static_cast<int>(f);
            }
            for (auto& w : in.words)
            {
                w.place.line = src_index;
                w.place.file = static_cast<int>(f);
            }
            // trap #n; dc.w id: the word is the trap's operand
            if (in.data && !code.lines.empty() && code.lines.back().op == "trap" && code.lines.back().ops.size() == 1 && pending.empty() &&
                in.words.size() == 1 && in.size == 'w')
            {
                code.lines.back().ops.push_back(in.words[0]);
                continue;
            }
            // Runs of dc.b after a data label: one data line
            if (in.data && pending.empty() && !code.lines.empty() && code.lines.back().data && data_label && in.size == code.lines.back().size)
            {
                for (const auto& w : in.words) code.lines.back().words.push_back(w);
                continue;
            }
            // lea (Label).l / Label(pc): the module's labels by name
            for (auto& o : in.ops)
            {
                if ((o.mode == Mode::PCDISP || o.mode == Mode::PCINDEX) && module_labels.count(o.name) == 0 && !o.name.empty())
                {
                    // A pc-relative name outside the module: fine, kept by name
                }
            }
            in.labels = pending;
            pending.clear();
            code.lines.push_back(in);
        }
        if (!conds.empty()) throw std::runtime_error(texts[f].first + ": if without endif");
    }
    // Data lines' sizes: dc.w words as bytes
    for (auto& in : code.lines)
    {
        if (in.data && in.size == 'w')
        {
            // Kept as words: the readers compare them as such
        }
    }
    for (int i = 0; i < code.size(); ++i)
    {
        for (const auto& l : code.lines[static_cast<std::size_t>(i)].labels)
        {
            code.at.emplace(l, i);
        }
    }
    const auto t = code.Find("CustomScriptActionTable");
    if (!t) throw std::runtime_error("JT: no CustomScriptActionTable");
    for (int i = *t; i < code.size(); ++i)
    {
        const Insn& in = code[i];
        if (i != *t && !in.labels.empty()) break;
        if (in.op != "bra") throw std::runtime_error("JT: the dispatch table holds something other than bra.w");
        code.slots.push_back(TargetName(in));
    }
    return code;
}

// ---------------------------------------------------------------------------------------------
// The templates

struct Template
{
    std::string text;
    std::vector<Insn> insns;
    std::map<std::string, int> labels;        // @L -> index
    std::vector<Value> steps;
    std::map<std::string, std::string> holes; // name -> kind
    bool ends = false;
    bool prefer = false;
    std::string a5;                           // A hole: a5 is that slot's entity afterwards
    bool piece = false;                       // A whole routine (Pieces)
    std::string label;                        // Pieces: the routine's label
    bool structural = false;                  // Has its own labels: tried before the loops
    struct Data { std::string label, key, kind, step; int group = 1; };
    std::vector<Data> data;                   // Data blocks the step holds (Pieces)
    struct Fixed { std::string label; std::shared_ptr<const Template> shape; };
    std::vector<Fixed> fixed;                 // Code the step stands for, by label (Pieces): its shape
    std::string coin;                         // Ending: the coin_gold value's YAML
};

M68k::Symbols TemplateSymbols()
{
    return [](const std::string& name) -> std::optional<int64_t> { return BakedSymbol(name); };
}

std::vector<std::string> SplitAsm(const std::string& text)
{
    std::vector<std::string> out;
    std::string cur;
    for (char c : text)
    {
        if (c == ';')
        {
            out.push_back(cur);
            cur.clear();
        }
        else
        {
            cur += c;
        }
    }
    out.push_back(cur);
    for (auto& s : out)
    {
        const auto a = s.find_first_not_of(" \t");
        const auto b = s.find_last_not_of(" \t");
        s = a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
    }
    out.erase(std::remove(out.begin(), out.end(), std::string()), out.end());
    return out;
}

Template BuildTemplate(const std::string& asm_text)
{
    Template t;
    t.text = asm_text;
    for (std::string line : SplitAsm(asm_text))
    {
        std::string label;
        if (line[0] == '@')
        {
            const auto colon = line.find(':');
            label = line.substr(1, colon - 1);
            line = line.substr(colon + 1);
            const auto a = line.find_first_not_of(" \t");
            line = line.substr(a);
        }
        Parsed p = ParseLine("\t" + line);
        // The mnemonic's "?" size: any
        std::string mn = p.mnemonic;
        char any = 0;
        if (mn.size() > 2 && mn.compare(mn.size() - 2, 2, ".?") == 0)
        {
            mn = mn.substr(0, mn.size() - 2);
            any = '?';
        }
        Insn in;
        if (mn == "SetHeightmap" && p.operands.size() == 1)
        {
            // SetHeightmap {c}: the macro's word as one hole
            in.op = "move";
            in.size = 'w';
            in.macro = "SetHeightmap";
            Operand imm;
            imm.mode = Mode::IMM;
            imm.hole = p.operands[0].substr(1, p.operands[0].size() - 2);
            Operand dst;
            dst.mode = Mode::ABSL;
            dst.value = Sym("Player_HeightmapOffset");
            in.ops = { imm, dst };
        }
        else
        {
            in = M68k::Parse(mn, p.operands, TemplateSymbols(), true);
        }
        if (any) in.size = '?';
        if (!label.empty()) t.labels[label] = static_cast<int>(t.insns.size());
        // trap #0; dc.w x
        if (in.data && !t.insns.empty() && t.insns.back().op == "trap" && t.insns.back().ops.size() == 1)
        {
            t.insns.back().ops.push_back(in.words[0]);
            continue;
        }
        t.insns.push_back(in);
    }
    return t;
}

std::string TemplatesText()
{
    std::string text;
    for (const char* chunk : TEMPLATES_YAML) text += chunk;
    return text;
}

const std::vector<Template>& Templates()
{
    static const std::vector<Template> templates = []
    {
        std::vector<Template> out;
        const YAML::Node root = YAML::Load(TemplatesText());
        std::vector<std::pair<YAML::Node, int>> nodes;
        for (const auto& node : root["Steps"]) nodes.push_back({ node, 0 });
        for (const auto& node : root["Pieces"]) nodes.push_back({ node, 1 });
        for (const auto& node : root["Ending"]) nodes.push_back({ node, 2 });
        for (const auto& [node, section] : nodes)
        {
            Template t = BuildTemplate(node["asm"].as<std::string>());
            t.piece = section == 1;
            t.structural = !t.labels.empty();
            if (node["label"]) t.label = node["label"].as<std::string>();
            if (section == 2)
            {
                YAML::Emitter e;
                e << YAML::Flow << node["coin_gold"];
                t.coin = e.c_str();
                t.label = "_endLoop";
                t.piece = true;
            }
            if (node["data"])
            {
                for (const auto& d : node["data"])
                {
                    Template::Data x;
                    x.label = d["label"].as<std::string>();
                    x.key = d["key"].as<std::string>();
                    x.kind = d["kind"] ? d["kind"].as<std::string>() : "hex2";
                    x.group = d["group"] ? d["group"].as<int>() : 1;
                    if (d["step"]) x.step = d["step"].as<std::string>();
                    t.data.push_back(x);
                }
            }
            if (node["fixed"])
            {
                for (const auto& f : node["fixed"])
                {
                    auto shape = std::make_shared<Template>(BuildTemplate(f["asm"].as<std::string>()));
                    shape->piece = true;
                    shape->label = f["label"].as<std::string>();
                    t.fixed.push_back({ shape->label, std::move(shape) });
                }
            }
            if (node["step"])
            {
                YAML::Emitter e;
                e << YAML::Flow << node["step"];
                t.steps.push_back(ParseValue(e.c_str()));
            }
            if (node["steps"])
            {
                for (const auto& s : node["steps"])
                {
                    YAML::Emitter e;
                    e << YAML::Flow << s;
                    t.steps.push_back(ParseValue(e.c_str()));
                }
            }
            if (node["holes"])
            {
                for (const auto& h : node["holes"]) t.holes[h.first.as<std::string>()] = h.second.as<std::string>();
            }
            t.ends = t.piece || (node["ends"] && node["ends"].as<bool>());
            t.prefer = node["prefer"] && node["prefer"].as<bool>();
            if (node["a5"]) t.a5 = node["a5"].as<std::string>();
            out.push_back(std::move(t));
        }
        // Longest first; the table's order within a length
        std::stable_sort(out.begin(), out.end(), [](const Template& a, const Template& b) { return a.insns.size() > b.insns.size(); });
        return out;
    }();
    return templates;
}

// ---------------------------------------------------------------------------------------------
// Matching

struct HoleValue
{
    int64_t raw = 0;
    std::string name;   // A target's label, a register's name
    Place place;
    char size = 0;
    bool decimal = false;
    bool is_name = false;
};

using Holes = std::map<std::string, HoleValue>;

bool SameValue(const Operand& t, const Operand& c)
{
    if (!t.name.empty() || !c.name.empty())
    {
        return t.name == c.name;
    }
    return t.value == c.value;
}

bool MatchOperand(const Operand& t, const Operand& c, char size, const Code& code, int base, const Template& tpl,
    const std::vector<int>& matched, Holes& holes)
{
    if (t.mode == Mode::TARGET)
    {
        if (c.mode != Mode::TARGET) return false;
        if (!t.hole.empty())
        {
            HoleValue h;
            h.name = c.name;
            h.is_name = true;
            h.place = c.place;
            holes[t.hole] = h;
            return true;
        }
        if (!t.name.empty() && t.name[0] == '@')
        {
            const auto it = tpl.labels.find(t.name.substr(1));
            if (it == tpl.labels.cend()) return false;
            const auto target = code.Find(c.name);
            if (!target) return false;
            const int want = base + it->second;
            (void)matched;
            return *target == want;
        }
        return t.name == c.name;
    }
    if (!t.hole.empty() && t.mode == Mode::DN && t.reg == 0 && c.mode == Mode::DN)
    {
        HoleValue h;
        h.name = "d" + std::to_string(c.reg);
        h.is_name = true;
        holes[t.hole] = h;
        return true;
    }
    if (t.mode != c.mode) return false;
    if (!t.SameShape(c) && !(t.mode == Mode::IMM || t.mode == Mode::ABSL || t.mode == Mode::ABSW)) return false;
    if (t.mode == Mode::IMM || t.mode == Mode::ABSL || t.mode == Mode::ABSW || t.mode == Mode::DISP || t.mode == Mode::INDEX ||
        t.mode == Mode::PCDISP || t.mode == Mode::PCINDEX || t.mode == Mode::REGLIST)
    {
        if (!t.hole.empty())
        {
            HoleValue h;
            h.raw = c.value;
            h.name = c.name;
            h.place = c.place;
            h.size = size;
            holes[t.hole] = h;
            return true;
        }
        return SameValue(t, c);
    }
    return true;
}

bool MatchInsn(const Insn& t, const Insn& c, const Code& code, int base, const Template& tpl, const std::vector<int>& matched, Holes& holes)
{
    if (t.data != c.data) return false;
    if (t.data)
    {
        if (t.words.size() != c.words.size()) return false;
        for (std::size_t k = 0; k < t.words.size(); ++k)
        {
            if (!MatchOperand(t.words[k], c.words[k], t.size, code, base, tpl, matched, holes)) return false;
        }
        return true;
    }
    if (t.op != c.op) return false;
    if (t.size == '?')
    {
        if (c.size != 's' && c.size != 'w') return false;
    }
    else if (t.size != c.size)
    {
        return false;
    }
    if (t.ops.size() != c.ops.size()) return false;
    for (std::size_t k = 0; k < t.ops.size(); ++k)
    {
        if (!MatchOperand(t.ops[k], c.ops[k], c.size, code, base, tpl, matched, holes)) return false;
    }
    return true;
}

// The template's match at line i: its holes, or nullopt. A label in the code inside the run
// (other than at its first line) breaks it, unless the template has a label there.
std::optional<Holes> MatchTemplate(const Template& tpl, const Code& code, int i, const std::set<int>& entries)
{
    if (i + static_cast<int>(tpl.insns.size()) > code.size()) return std::nullopt;
    Holes holes;
    std::vector<int> matched;
    for (std::size_t k = 0; k < tpl.insns.size(); ++k)
    {
        const int at = i + static_cast<int>(k);
        if (k > 0 && entries.count(at) && !tpl.piece) return std::nullopt;
        // A labelled line is where a branch can come in: a step can't start before it and go on
        // through it (CSA_010A: move.w #$0F8,d0 falling into _c010AMsg's bra LoadCutsceneDialogue,
        // which the other paths reach with their own d0)
        if (k > 0 && !code[at].labels.empty() && !tpl.piece &&
            std::none_of(tpl.labels.begin(), tpl.labels.end(), [&](const auto& l) { return l.second == static_cast<int>(k); }))
        {
            return std::nullopt;
        }
        if (!MatchInsn(tpl.insns[k], code[at], code, i, tpl, matched, holes)) return std::nullopt;
        matched.push_back(at);
    }
    return holes;
}

// ---------------------------------------------------------------------------------------------
// The reader

struct Fail : std::runtime_error
{
    int line;
    Fail(const std::string& what, int line) : std::runtime_error(what), line(line) {}
};

const std::map<std::string, int64_t>& EntityFields()
{
    static const std::map<std::string, int64_t> f = []
    {
        std::map<std::string, int64_t> out;
        static const char* const names[] = { "X", "Y", "SubX", "SubY", "RotationAndSize", "Height", "TileSource", "StateFlags", "Speed",
            "AnimCtrl", "SpriteGraphic", "InteractFlags", "AnimPhase", "ScreenX", "ScreenY", "Z", "CentreX", "CentreY", "HitBoxXStart",
            "HitBoxXEnd", "HitBoxYStart", "HitBoxYEnd", "FallRate", "JumpRate", "GroundHeight", "GroundType", "AnimationIndex",
            "AnimationIndex1", "AnimationFrame", "AnimationFrame1", "HeightmapOffset", "BehavParam", "BehavCmd", "QueuedAction", "Action1",
            "PrevAction", "AnimAction1", "SpriteUnderneath", "BehaviourLUTPtr", "BehaviourLUTIndex", "GoldOrChestContents", "CombatFlags",
            "FloorHeight", "Dialogue", "SpriteType", "AttackStrength", "CurrentHealth", "CurrentSubHealth", "InitX", "InitY", "InitSubX",
            "InitSubY", "InitRotAndSize", "InitHeight", "InitTileSource", "RenderFlags", "SavedSpeed", "InitAnimCtrl", "InitSpriteGraphic",
            "InitInteractFlags", "AICounter", "PrevScreenX", "PrevScreenY", "InitZ", "HitBoxZEnd", "HitBoxSubZEnd", "DrawOrder",
            "TempHealth", "TargetX", "TargetY", "SavedBehaviourLUTPtr", "RepeatPtr", "RepeatCount", "SavedBehavParam", "InitCombatFlags",
            "SavedBehavCmd", "InitBehavParam", "InitBehavCmd", "MovedDirFlags", "Pad6E", "AnimFlags", "TileCopySource", "InitBehaviourLUTPtr",
            "InitGoldOrChestCont", "ItemDrop", "ItemDropProbability", "InitDialogue", "InitSpriteType", "Defence", "MaxHealth" };
        for (const char* n : names)
        {
            const auto v = BakedSymbol(n);
            if (v) out.emplace(n, *v);
        }
        return out;
    }();
    return f;
}

std::optional<std::string> FieldName(int64_t offset)
{
    for (const auto& [name, off] : EntityFields())
    {
        if (off == offset) return name;
    }
    return std::nullopt;
}

// A field's YAML key, by its struct name and the access size
std::string FieldKey(const std::string& name, char size, std::string* conv)
{
    if (conv) *conv = size == 'b' ? "hex2" : "hex4";
    if (name == "X" && size == 'w') { if (conv) *conv = "cell"; return "cell"; }
    if (name == "SubX" && size == 'w') { if (conv) *conv = "cell"; return "sub"; }
    if (name == "BehavParam" && size == 'w') return "behaviour_word";
    if (name == "CurrentHealth") return "health";
    if (name == "RotationAndSize") return "rotation";
    if (name == "AnimationIndex") return "anim";
    if (name == "AnimationFrame") return "frame";
    return Snake(name);
}

// Bit names per field: (prefix, key prefix)
std::optional<std::pair<std::string, std::string>> BitPrefix(const std::string& field)
{
    if (field == "InteractFlags") return std::make_pair(std::string("IF_"), std::string());
    if (field == "InitInteractFlags") return std::make_pair(std::string("IF_"), std::string("init_"));
    if (field == "RenderFlags") return std::make_pair(std::string("RF_"), std::string());
    if (field == "CombatFlags") return std::make_pair(std::string("CF_"), std::string());
    if (field == "StateFlags") return std::make_pair(std::string("SF_"), std::string());
    if (field == "AnimCtrl") return std::make_pair(std::string("AC_"), std::string());
    if (field == "FallRate") return std::make_pair(std::string("FALLR_"), std::string());
    if (field == "AnimFlags") return std::make_pair(std::string("AF_"), std::string());
    if (field == "MovedDirFlags") return std::make_pair(std::string("MDF_"), std::string());
    // The action words (actions.inc), each two bytes a bit operation on memory reaches one at a
    // time: the high byte's bits (QueuedAction, PrevAction) are the ACTBH_ ones (bit 5 is
    // ACTBH_DAMAGE, word bit 13, whatever the code's operand is named), the low byte's (Action1,
    // AnimAction1) the ACTB_ ones. PrevAction's keys have previous_ before them.
    if (field == "QueuedAction") return std::make_pair(std::string("ACTBH_"), std::string());
    if (field == "PrevAction") return std::make_pair(std::string("ACTBH_"), std::string("previous_"));
    if (field == "Action1") return std::make_pair(std::string("ACTB_"), std::string());
    if (field == "AnimAction1") return std::make_pair(std::string("ACTB_"), std::string("previous_"));
    return std::nullopt;
}

std::string BitKey(const std::string& field, int64_t bit)
{
    const auto p = BitPrefix(field);
    if (p)
    {
        for (const auto& s : SYMBOLS)
        {
            const std::string n = s.name;
            if (n.compare(0, p->first.size(), p->first) == 0 && s.value == bit && n.find("BF_") == std::string::npos)
            {
                std::string k = n.substr(p->first.size());
                for (auto& c : k) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                return p->second + k;
            }
        }
    }
    return Snake(field) + "_bit" + std::to_string(bit);
}

// An entity location: self (a5), the player, or an entity slot, and the field's offset
struct Loc
{
    std::string target;   // self, player, entity
    int64_t slot = 0;
    int64_t offset = 0;
};

std::optional<Loc> EntityLoc(const Operand& o)
{
    if (o.mode == Mode::DISP && o.reg == 5)
    {
        return Loc{ "self", 0, o.value };
    }
    if (o.mode == Mode::IND && o.reg == 5)
    {
        return Loc{ "self", 0, 0 };
    }
    if (o.mode == Mode::ABSL && o.name.empty())
    {
        const int64_t player = Sym("Player_X");
        const int64_t s1 = Sym("Sprite1_X");
        if (o.value >= player && o.value < player + 0x80)
        {
            return Loc{ "player", 0, o.value - player };
        }
        if (o.value >= s1 && o.value < s1 + 15 * 0x80)
        {
            return Loc{ "entity", (o.value - s1) / 0x80, (o.value - s1) % 0x80 };
        }
    }
    return std::nullopt;
}

Value TargetMap(const Loc& loc, std::vector<std::pair<std::string, Value>> fields, const Value& slot = Value())
{
    if (loc.target == "entity")
    {
        fields.insert(fields.begin(), { "slot", slot.type == Value::Type::NONE ? Value::Dec(loc.slot) : slot });
        return Value::Map({ { "entity", Value::Map(fields) } });
    }
    return Value::Map({ { loc.target, Value::Map(fields) } });
}

// A comparison's value for "subject op k"
enum class Rel { EQ, NE, LT, GE, GT, LE, SET, CLEAR };

Rel Negate(Rel r)
{
    switch (r)
    {
    case Rel::EQ: return Rel::NE;
    case Rel::NE: return Rel::EQ;
    case Rel::LT: return Rel::GE;
    case Rel::GE: return Rel::LT;
    case Rel::GT: return Rel::LE;
    case Rel::LE: return Rel::GT;
    case Rel::SET: return Rel::CLEAR;
    case Rel::CLEAR: return Rel::SET;
    }
    return r;
}

// A test's subject: what it compares, and with what
struct Subject
{
    enum class Kind { FLAG, YES_NO, CMP, BIT } kind = Kind::CMP;
    std::vector<std::string> path;  // CMP / BIT: player x / entity:N x / friday current / local d7 / self ...
    Loc loc;
    bool entity = false;
    Value k;                        // CMP: the compared value (bound); FLAG: the flag
    Value slot;                     // entity: the slot
    Value prefix;                   // CMP outside entities: the map the comparison goes in (ram / flag_number)
    std::string bit;                // BIT: the bit's key
    std::string conv = "hex2";
    bool is_tst = false;
    int let_line = -1;              // The let whose value is tested (its step comes first)
};

struct Test
{
    Subject subject;
    Rel rel = Rel::EQ;              // When the branch is taken
};

Value Shifted(const Value& k, int64_t by, const std::string& conv)
{
    Value v = k;
    v.number += by;
    if (k.binding)
    {
        auto b = std::make_shared<Binding>(*k.binding);
        b->conv = conv;
        v.binding = b;
    }
    return v;
}

// The comparison YAML for subject rel k
Value Comparison(const Subject& s, Rel rel)
{
    switch (rel)
    {
    case Rel::EQ: return s.k;
    case Rel::NE: return Value::Map({ { "ne", s.k } });
    // Strict against a value read (it can't be shifted by one): below / above
    case Rel::LT: return s.k.IsInt() ? Value::Map({ { "max", Shifted(s.k, -1, "minus1") } }) : Value::Map({ { "below", s.k } });
    case Rel::GE: return Value::Map({ { "min", s.k } });
    case Rel::GT: return s.k.IsInt() ? Value::Map({ { "min", Shifted(s.k, 1, "plus1cmp") } }) : Value::Map({ { "above", s.k } });
    case Rel::LE: return Value::Map({ { "max", s.k } });
    default: return s.k;
    }
}

Value TestValue(const Test& t)
{
    const Subject& s = t.subject;
    switch (s.kind)
    {
    case Subject::Kind::FLAG:
        return Value::Map({ { "flags", Value::Map({ { t.rel == Rel::SET ? "set" : "clear", Value::List({ s.k }) } }) } });
    case Subject::Kind::YES_NO:
        return Value::Map({ { "yes_no", Value::Bool(t.rel == Rel::SET) } });
    case Subject::Kind::BIT:
        if (s.prefix.IsMap())
        {
            Value m = s.prefix;
            m.fields.back().second.fields.push_back({ s.bit, Value::Bool(t.rel == Rel::SET) });
            return m;
        }
        return TargetMap(s.loc, { { s.bit, Value::Bool(t.rel == Rel::SET) } }, s.slot);
    case Subject::Kind::CMP:
        break;
    }
    if (s.path.size() == 2 && s.path[0] == "local")
    {
        Value m = Value::Map({ { "local", Value::Str(s.path[1]) } });
        const Value c = Comparison(s, t.rel);
        if (c.IsMap())
        {
            for (const auto& f : c.fields) m.fields.push_back(f);
        }
        else
        {
            m.fields.push_back({ "eq", c });
        }
        return m;
    }
    if (s.entity)
    {
        return TargetMap(s.loc, { { s.path.back(), Comparison(s, t.rel) } }, s.slot);
    }
    if (s.prefix.IsMap())
    {
        Value m = s.prefix;
        m.fields.back().second.fields.push_back({ s.path.back(), Comparison(s, t.rel) });
        return m;
    }
    if (s.path.size() == 2)
    {
        return Value::Map({ { s.path[0], Value::Map({ { s.path[1], Comparison(s, t.rel) } }) } });
    }
    return Value::Map({ { s.path[0], Comparison(s, t.rel) } });
}

Rel CcRel(const std::string& cc, bool tst)
{
    if (cc == "eq") return Rel::EQ;
    if (cc == "ne") return Rel::NE;
    if (cc == "cs" || cc == "lo") return Rel::LT;
    if (cc == "cc" || cc == "hs") return Rel::GE;
    if (cc == "hi") return Rel::GT;
    if (cc == "ls") return Rel::LE;
    (void)tst;
    throw std::runtime_error("a branch on " + cc);
}

struct Reader
{
    const Code& code;
    std::set<int> entries;                       // Lines that start a routine
    std::map<std::string, int> handler_of;       // Handler label -> id
    std::set<std::string> cross_labels;          // _c labels entered from another handler
    std::map<int, std::vector<int>> back;        // Loop heads: line -> branch lines (later)
    std::vector<std::string> helper_queue;
    std::set<std::string> helpers_seen;
    // The routine being read
    std::string routine;
    int entry = 0;
    std::set<std::string> locals;                // Data registers a let wrote

    explicit Reader(const Code& c) : code(c)
    {
        for (std::size_t i = 0; i < code.slots.size(); ++i)
        {
            handler_of.emplace(code.slots[i], static_cast<int>(i));
        }
        for (const auto& s : code.slots)
        {
            const auto at = code.Find(s);
            if (!at) throw std::runtime_error("No handler " + s);
            entries.insert(*at);
        }
        for (const auto& p : Primitives())
        {
            const auto at = code.Find(p);
            if (at) entries.insert(*at);
        }
        const auto fixed_from = code.Find("EndingSequence");
        std::string current;
        for (int i = 0; i < code.size(); ++i)
        {
            const Insn& in = code[i];
            for (const auto& l : in.labels)
            {
                if (IsHandlerLabel(l)) current = l.substr(4);
            }
            if (fixed_from && i >= *fixed_from) break;
            if (in.op == "bsr" || in.op == "jsr" || in.op == "bra" || in.op == "jmp")
            {
                const std::string t = TargetName(in);
                const auto at = code.Find(t);
                if (!at) continue;
                std::string id;
                if (IsLocalLabel(t, &id))
                {
                    if (in.op == "bra" || in.op == "jmp")
                    {
                        if (id != current) cross_labels.insert(t);
                    }
                    continue;
                }
                if (t == "CustomScriptActionTable") continue;
                entries.insert(*at);
            }
            if (in.op.size() >= 2 && in.op[0] == 'd' && in.op[1] == 'b')
            {
                const auto at = code.Find(TargetName(in));
                if (at && *at <= i) back[*at].push_back(i);
            }
            else if (IsCondBranch(in))
            {
                const auto at = code.Find(TargetName(in));
                if (at && *at <= i) back[*at].push_back(i);
            }
        }
    }

    [[noreturn]] void Throw(const std::string& what, int line) const { throw Fail(what, line); }

    std::string EntryName(int line) const
    {
        for (const auto& l : code[line].labels)
        {
            if (!IsLocalLabel(l)) return l;
        }
        return code[line].labels.empty() ? std::string() : code[line].labels.front();
    }

    // A call or goto's target, as YAML: CutsceneNNN or {helper: name}
    Value TargetValue(const std::string& label, bool go, int line)
    {
        const auto h = handler_of.find(label);
        if (h != handler_of.cend())
        {
            return Value::Str(CutsceneName(h->second));
        }
        std::string id;
        if (IsLocalLabel(label, &id))
        {
            if (!go) Throw("a call into another handler's code (" + label + ")", line);
            const auto owner = handler_of.find("CSA_" + id);
            if (owner == handler_of.cend()) Throw("a jump to " + label + ", whose handler isn't in the table", line);
            return Value::Map({ { "cutscene", Value::Str(CutsceneName(owner->second)) }, { "at", Value::Str(Snake(label.substr(6))) } });
        }
        if (Primitives().count(label))
        {
            Throw("a call of " + label + " no template reads", line);
        }
        if (!code.Find(label)) Throw("a call of " + label + " outside the module no template reads", line);
        if (!helpers_seen.count(label))
        {
            helpers_seen.insert(label);
            helper_queue.push_back(label);
        }
        return Value::Map({ { "helper", Value::Str(Snake(label)) } });
    }

    // Reads the steps from line i up to stop (or the body's end). Returns true if the run ended
    // the body (rts, a tail call, a jump out), false if it reached stop.
    bool Seq(int i, int stop, Value& out, int* end_line = nullptr, bool loop_body = false)
    {
        bool first = true;
        bool in_loop_head = loop_body;
        while (true)
        {
            if (i == stop)
            {
                if (end_line) *end_line = i;
                return false;
            }
            if (i >= code.size()) Throw("the code runs past the module's end", i - 1);
            const Insn& in = code[i];
            if (!(first && i == entry) && entries.count(i) && i != entry)
            {
                // Falls into another routine
                out.items.push_back(Value::Map({ { "goto", TargetValue(EntryName(i), true, i) } }));
                return true;
            }
            if (!(i == entry && first))
            {
                for (const auto& l : in.labels)
                {
                    if (cross_labels.count(l)) out.items.push_back(Value::Map({ { "label", Value::Str(Snake(l.substr(6))) } }));
                }
            }
            const bool at_entry = first && i == entry;
            first = false;
            if (!in.labels.empty())
            {
                for (int r = 0; r < 5; ++r) areg.erase(r);
            }
            {
                int len = 0;
                bool ends = false;
                if ((at_entry && Statement(i, out, len, ends, false, true)) || Statement(i, out, len, ends, true))
                {
                    i += len;
                    if (ends) return true;
                    continue;
                }
            }
            // A loop starting here: do-while (a test that branches back), repeat (dbf)
            const auto lb = in_loop_head ? back.cend() : back.find(i);
            in_loop_head = false;
            if (lb != back.cend() && std::all_of(lb->second.begin(), lb->second.end(), [&](int j) { return code[j].op != "dbf"; }))
            {
                const int j = *std::max_element(lb->second.begin(), lb->second.end());
                if (stop >= 0 && j >= stop) Throw("a loop crossing a branch's end", i);
                const Insn& b = code[j];
                if (b.op.size() >= 2 && b.op[0] == 'd' && b.op[1] == 'b')
                {
                    Throw("a dbf loop without its count", j);
                }
                // do-while: find the test chain that ends at j
                int t = -1;
                std::optional<std::pair<Value, int>> cond;
                for (int k = j; k >= i; --k)
                {
                    auto c = TestChain(k, i);
                    if (c && c->second == j)
                    {
                        t = k;
                        cond = std::make_pair(c->first, c->second);
                    }
                }
                if (t < 0) Throw("a loop no template reads", j);
                Value body = Value::List();
                if (Seq(i, t, body, nullptr, true)) Throw("a loop whose body returns", i);
                if (body.items.size() == 1 && body.items[0] == Value::Map({ { "wait", Value::Dec(1) } }))
                {
                    out.items.push_back(Value::Map({ { "wait_until", cond->first } }));
                    KeepShape(out.items.back(), body.items[0]);
                }
                else
                {
                    out.items.push_back(Value::Map({ { "repeat", Value::Map({ { "until", cond->first }, { "do", body } }) } }));
                }
                i = j + 1;
                continue;
            }
            // repeat count: moveq/move.w #n,dK; L: ... dbf dK,L
            if ((in.op == "moveq" || (in.op == "move" && in.size == 'w')) && in.ops.size() == 2 && in.ops[0].mode == Mode::IMM &&
                in.ops[1].mode == Mode::DN && back.count(i + 1))
            {
                const auto& loops = back.at(i + 1);
                const int j = *std::max_element(loops.begin(), loops.end());
                const Insn& b = code[j];
                if (b.op == "dbf" && b.ops[0].reg == in.ops[1].reg)
                {
                    Value body = Value::List();
                    if (Seq(i + 1, j, body, nullptr, true)) Throw("a loop whose body returns", i);
                    Value count = Bound(Value::Dec(in.ops[0].value + 1), "plus1", in.ops[0].value, in.ops[0].place, in.op == "moveq" ? 'b' : 'w', "");
                    out.items.push_back(Value::Map({ { "repeat", Value::Map({ { "count", count }, { "do", body } }) } }));
                    i = j + 1;
                    continue;
                }
            }
            if (in.op == "rts")
            {
                return true;
            }
            if (in.data)
            {
                Throw("data in the code's path", i);
            }
            // A test: if
            if (auto chain = TestChain(i, -1))
            {
                const int last = chain->second;
                const int target = *code.Find(TargetName(code[last]));
                if (target <= last) Throw("a backward branch no loop reads", last);
                for (int k = i; k < last; ++k)
                {
                    int blen = 0;
                    const auto t = OneTest(k, blen);
                    if (t && t->subject.let_line == k)
                    {
                        int l = 0;
                        if (!FieldStep(k, out, l)) Throw("a let no step reads", k);
                    }
                }
                if (stop >= 0 && target > stop && code[target].op == "rts" && !entries.count(target))
                {
                    // An early return: the branch is taken when the chain's after-condition fails
                    out.items.push_back(Value::Map({ { "if", Not(chain->first) }, { "then", Value::List({ Value::Str("return") }) } }));
                    i = last + 1;
                    continue;
                }
                const int then_start = last + 1;
                Value then = Value::List();
                int then_end = 0;
                // then: up to the target, less a bra over the else
                int then_stop = target;
                int merge = -1;
                if (target - 1 > then_start - 1)
                {
                    const Insn& j = code[target - 1];
                    if ((j.op == "bra") && !TargetName(j).empty())
                    {
                        const auto m = code.Find(TargetName(j));
                        if (m && *m > target && !entries.count(*m) && !IsHandlerLabel(TargetName(j)) && (stop < 0 || *m <= stop))
                        {
                            then_stop = target - 1;
                            merge = *m;
                        }
                    }
                }
                if (stop >= 0 && target > stop)
                {
                    Throw("a branch past its block's end", last);
                }
                const bool then_returns = Seq(then_start, then_stop, then, &then_end);
                Value step = Value::Map({ { "if", chain->first }, { "then", then } });
                if (merge >= 0)
                {
                    Value other = Value::List();
                    if (then_returns) Throw("a branch over an else after a return", then_stop);
                    const bool else_returns = Seq(target, merge, other);
                    (void)else_returns;
                    step.fields.push_back({ "else", other });
                    out.items.push_back(step);
                    i = merge;
                    continue;
                }
                if (then_returns)
                {
                    Value other = Value::List();
                    const bool r = Seq(target, stop, other, end_line);
                    if (!other.items.empty()) step.fields.push_back({ "else", other });
                    out.items.push_back(step);
                    return r;
                }
                out.items.push_back(step);
                i = target;
                continue;
            }
            // Calls and jumps of the module's routines
            if ((in.op == "bsr" || in.op == "bra" || in.op == "jsr" || in.op == "jmp") && !TargetName(in).empty())
            {
                const std::string t = TargetName(in);
                const auto at = code.Find(t);
                const bool module = at.has_value() && !Primitives().count(t);
                if (module)
                {
                    const bool go = in.op == "bra" || in.op == "jmp";
                    if (go && *at > i && stop >= 0 && *at == stop)
                    {
                        Throw("a jump to its block's end", i);
                    }
                    if (go && code[*at].op == "rts" && !entries.count(*at))
                    {
                        // A jump to a return
                        return true;
                    }
                    if (go && !entries.count(*at) && !IsLocalLabel(t) && !handler_of.count(t))
                    {
                        Throw("a jump inside the module no step reads (" + t + ")", i);
                    }
                    if (go && IsLocalLabel(t) && !cross_labels.count(t))
                    {
                        Throw("a jump inside the handler no step reads (" + t + ")", i);
                    }
                    Value v = TargetValue(t, go, i);
                    out.items.push_back(Value::Map({ { go ? "goto" : "call", v } }));
                    if (go) return true;
                    ++i;
                    continue;
                }
            }
            // The templates
            int len = 0;
            bool ends = false;
            if (Statement(i, out, len, ends))
            {
                i += len;
                if (ends) return true;
                continue;
            }
            // Entity fields
            if (FieldStep(i, out, len))
            {
                i += len;
                continue;
            }
            // A value held in a data register: let
            if ((in.op == "moveq" || in.op == "move") && in.ops.size() == 2 && in.ops[0].mode == Mode::IMM && in.ops[1].mode == Mode::DN)
            {
                const std::string reg = "d" + std::to_string(in.ops[1].reg);
                const char size = in.op == "moveq" ? 'b' : in.size;
                Value v = Bound(Value::Int(in.ops[0].value & (size == 'b' ? 0xFF : size == 'w' ? 0xFFFF : 0xFFFFFFFF), 2), "hex2",
                    in.ops[0].value, in.ops[0].place, size, "");
                if (in.op == "moveq") v.number = in.ops[0].value;
                out.items.push_back(Value::Map({ { "let", Value::Map({ { reg, v } }) } }));
                ++i;
                continue;
            }
            Throw("no template reads " + in.Text(), i);
        }
    }

    void KeepShape(Value&, const Value&) {}

    // A test's negation: the comparison's, or {not: test}
    static Value Not(const Value& t)
    {
        if (t.IsMap() && t.fields.size() == 1 && t.fields[0].first == "yes_no" && t.fields[0].second.type == Value::Type::BOOL)
        {
            return Value::Map({ { "yes_no", Value::Bool(!t.fields[0].second.number) } });
        }
        if (t.IsMap() && t.fields.size() == 1 && t.fields[0].first == "flags" && t.fields[0].second.IsMap() && t.fields[0].second.fields.size() == 1)
        {
            const auto& f = t.fields[0].second.fields[0];
            return Value::Map({ { "flags", Value::Map({ { f.first == "set" ? "clear" : "set", f.second } }) } });
        }
        return Value::Map({ { "not", t } });
    }

    // The coin_gold EndingSequence's loop holds (the Ending shapes, at _endLoop)
    Value CoinGold(int line)
    {
        const auto at = code.Find("_endLoop");
        if (!at) Throw("no EndingSequence loop", line);
        for (const auto& t : Templates())
        {
            if (t.coin.empty()) continue;
            const auto holes = MatchTemplate(t, code, *at, entries);
            if (!holes) continue;
            Template copy = t;
            return Instantiate(ParseValue(t.coin), copy, *holes);
        }
        Throw("EndingSequence's loop matches none of its shapes", *at);
    }

    bool Statement(int i, Value& out, int& len, bool& ends, bool structural_only = false, bool pieces = false)
    {
        for (const auto& t : Templates())
        {
            if (!t.coin.empty()) continue;
            if (t.piece != pieces) continue;
            if (pieces && !t.label.empty() && std::find(code[i].labels.begin(), code[i].labels.end(), t.label) == code[i].labels.end()) continue;
            if (structural_only && !t.structural) continue;
            const auto holes = MatchTemplate(t, code, i, entries);
            if (!holes) continue;
            std::vector<Value> steps;
            try
            {
                for (const auto& s : t.steps) steps.push_back(Instantiate(s, t, *holes));
            }
            catch (const std::exception&)
            {
                continue; // A value the hole's kind can't read: not this template
            }
            if (areg.count(5))
            {
                for (const auto& s : steps)
                {
                    if (FlowText(s).find("self") != std::string::npos) Throw("a self step while a5 is another entity", i);
                }
            }
            for (const auto& f : t.fixed)
            {
                // The code the step stands for (CSA_00B2's routines: motion_program's own), as the
                // engine runs it: any other shape is code the step doesn't hold
                const auto at = code.Find(f.label);
                if (!at || !MatchTemplate(*f.shape, code, *at, entries))
                {
                    Throw(f.label + "'s code isn't the shape " + (t.label.empty() ? std::string("the step") : t.label) + "'s step stands for", i);
                }
            }
            for (const auto& d : t.data)
            {
                const auto at = code.Find(d.label);
                if (!at || !code[*at].data) Throw("no data " + d.label, i);
                const Insn& block = code[*at];
                Value list = Value::List();
                for (std::size_t k = 0; k < block.words.size(); k += static_cast<std::size_t>(d.group))
                {
                    Value item = d.group == 1 ? Value() : Value::List();
                    for (int g = 0; g < d.group && k + static_cast<std::size_t>(g) < block.words.size(); ++g)
                    {
                        const Operand& w = block.words[k + static_cast<std::size_t>(g)];
                        const Conv c = ToYamlValue(d.kind, w.value, 'b');
                        Value v = Bound(c.value, d.kind, w.value, w.place, 'b', c.prefix);
                        if (d.group == 1) item = v;
                        else item.items.push_back(v);
                    }
                    list.items.push_back(item);
                }
                bool placed = false;
                for (auto& st : steps)
                {
                    if (st.IsMap() && st.fields.size() == 1 && st.fields[0].second.IsMap() && (d.step.empty() || st.fields[0].first == d.step))
                    {
                        st.fields[0].second.fields.push_back({ d.key, list });
                        placed = true;
                        break;
                    }
                }
                if (!placed) Throw("no step holds " + d.key, i);
            }
            for (auto& s : steps)
            {
                // ForceIdleFrame works on a0: the entity the code last pointed it at, which the
                // step names (refresh: {idle_frame: self | player | slot})
                if (s.IsMap() && s.Op() == "refresh" && s.fields[0].second.IsStr() && s.fields[0].second.text == "idle_frame")
                {
                    const auto a0 = areg.find(0);
                    if (a0 == areg.cend()) Throw("ForceIdleFrame with a0 not set", i);
                    Value who = a0->second.target == "entity" ? areg_slot[0] : Value::Str(a0->second.target);
                    s.fields[0].second = Value::Map({ { "idle_frame", who } });
                }
                // ori.b #(1<<AC_FRAME_DIRTY),AnimCtrl(a0): with a0 pointed at an entity (lea), it is
                // that entity's frame_dirty bit; only where the code leaves a0 unknown (the ending's
                // EndingSequence) is it the ending's pose target
                else if (s.IsMap() && s.Op() == "refresh" && s.fields[0].second.IsStr() && s.fields[0].second.text == "pose_target")
                {
                    const auto a0 = areg.find(0);
                    if (a0 != areg.cend() && a0->second.offset == 0)
                    {
                        s = Value::Map({ { "set", TargetMap(a0->second, { { "frame_dirty", Value::Bool(true) } }, areg_slot[0]) } });
                    }
                }
                out.items.push_back(s);
            }
            for (std::size_t k = 0; k < t.insns.size(); ++k)
            {
                const Insn& ti = t.insns[k];
                const Insn& ci = code[i + static_cast<int>(k)];
                if (ti.op == "lea" && ci.ops.size() == 2 && ci.ops[1].mode == Mode::AN && ci.ops[1].reg < 5 && ci.ops[0].mode == Mode::ABSL)
                {
                    const auto loc = EntityLoc(ci.ops[0]);
                    if (loc && loc->offset == 0)
                    {
                        areg[ci.ops[1].reg] = *loc;
                        if (loc->target == "entity")
                        {
                            const Conv c = ToYamlValue("slot", ci.ops[0].value, 'l');
                            areg_slot[ci.ops[1].reg] = Bound(c.value, "slot", ci.ops[0].value, ci.ops[0].place, 'l', "");
                        }
                    }
                }
            }
            if (t.a5 == "player")
            {
                areg[5] = Loc{ "player", 0, 0 };
            }
            else if (!t.a5.empty())
            {
                const HoleValue& h = holes->at(t.a5);
                const Conv c = ToYamlValue("slot", h.raw, 'l');
                areg[5] = Loc{ "entity", c.value.number, 0 };
                areg_slot[5] = Bound(c.value, "slot", h.raw, h.place, 'l', "");
            }
            len = static_cast<int>(t.insns.size());
            ends = t.ends;
            return true;
        }
        return false;
    }

    Value Instantiate(const Value& pattern, const Template& t, const Holes& holes)
    {
        if (pattern.IsStr() && !pattern.text.empty() && pattern.text[0] == '=')
        {
            const std::string name = pattern.text.substr(1);
            if (name == "coin_gold" && !holes.count(name)) return CoinGold(entry);
            const auto h = holes.find(name);
            if (h == holes.cend()) throw std::logic_error("template hole " + name + " unbound: " + t.text);
            const auto k = t.holes.find(name);
            const std::string kind = k == t.holes.cend() ? "hex2" : k->second;
            if (h->second.is_name)
            {
                if (kind == "local") return Value::Map({ { "local", Value::Str(h->second.name) } });
                return Value::Str(h->second.name);
            }
            const Conv c = ToYamlValue(kind, h->second.raw, h->second.size);
            return Bound(c.value, kind, h->second.raw, h->second.place, h->second.size, c.prefix);
        }
        if (pattern.IsMap())
        {
            Value m = Value::Map();
            for (const auto& [key, v] : pattern.fields)
            {
                m.fields.push_back({ key, Instantiate(v, t, holes) });
            }
            return m;
        }
        if (pattern.IsList())
        {
            Value l = Value::List();
            for (const auto& v : pattern.items) l.items.push_back(Instantiate(v, t, holes));
            return l;
        }
        return pattern;
    }

    // ---- Locations: entity fields (self, the player, a slot, or through a0-a4), flag bytes, RAM

    struct Ref
    {
        enum class Kind { ENTITY, FLAGS, RAM, TOP } kind = Kind::RAM;
        Loc loc;
        Value slot;              // ENTITY entity: the slot (bound where the code holds it)
        std::string field;       // ENTITY: the struct field
        int64_t address = 0;     // FLAGS / RAM
        std::string key;         // RAM / TOP / player RAM: the key
        std::string bits;        // The bits' prefix (STATUS_ LPA_)
        bool player_key = false; // A player value kept outside the entity (hurt_timer)
    };

    std::map<int, Loc> areg;                     // a0-a4: the entity they point to
    std::map<int, Value> areg_slot;              // Its slot value (bound to the lea)
    struct Push { int64_t mask; int line; Value* list; std::size_t index; };
    std::vector<Push> pushes;                    // movem saves: their mask, and where the steps were

    std::optional<Ref> RefOf(const Operand& o, char size)
    {
        (void)size;
        Ref r;
        // Through an address register a lea or a movea set
        if ((o.mode == Mode::DISP || o.mode == Mode::IND) && o.reg != 7 && (o.reg != 5 || areg.count(5)))
        {
            const auto it = areg.find(o.reg);
            if (it == areg.cend()) return std::nullopt;
            r.kind = Ref::Kind::ENTITY;
            r.loc = it->second;
            r.loc.offset = o.mode == Mode::DISP ? o.value : 0;
            r.slot = areg_slot[o.reg];
        }
        else if (const auto loc = EntityLoc(o))
        {
            r.kind = Ref::Kind::ENTITY;
            r.loc = *loc;
            if (loc->target == "entity")
            {
                const Conv c = ToYamlValue("slot", Sym("Sprite1_X") + loc->slot * 0x80, 'l');
                r.slot = Bound(c.value, "slot+" + std::to_string(loc->offset), o.value, o.place, 'l', "");
            }
        }
        else if (o.mode == Mode::ABSL && o.name.empty())
        {
            const int64_t a = o.value;
            if (a >= M68k::FLAGS_RAM && a < M68k::FLAGS_RAM + M68k::FLAG_BYTES)
            {
                r.kind = Ref::Kind::FLAGS;
                r.address = a;
                return r;
            }
            struct Ram { const char* name; const char* key; const char* bits; bool player; bool top; };
            static const Ram table[] = {
                { "g_PlayerStatus", "status", "STATUS_", false, true }, { "g_LockPlayerActions", "locks", "LPA_", false, true },
                { "g_PlayerHurtTimer", "hurt_timer", "", true, false }, { "g_PlayerPendingHit", "pending_hit", "", true, false },
                { "g_PlayerAnimation", "special_animation", "", true, false }, { "g_PrintNumericDwordValue", "number", "", false, true },
                { "g_BGM", "music", "", false, true }, { "g_CurrentRoom", "room", "", false, true }, { "g_OriginalRoom", "original_room", "", false, true } };
            for (const auto& t : table)
            {
                if (Sym(t.name) == a)
                {
                    r.kind = t.player ? Ref::Kind::ENTITY : Ref::Kind::TOP;
                    r.key = t.key;
                    r.bits = t.bits;
                    r.player_key = t.player;
                    r.loc = Loc{ "player", 0, -1 };
                    return r;
                }
            }
            r.kind = Ref::Kind::RAM;
            r.address = a;
            std::optional<std::string> name;
            for (const auto& s : SYMBOLS)
            {
                const std::string n = s.name;
                if (static_cast<int64_t>(static_cast<uint32_t>(s.value)) == a && (n.compare(0, 2, "g_") == 0 || n.compare(0, 3, "gVD") == 0))
                {
                    name = n;
                    break;
                }
            }
            if (!name) return std::nullopt;
            r.key = Snake(name->compare(0, 2, "g_") == 0 ? name->substr(2) : *name);
            return r;
        }
        else
        {
            return std::nullopt;
        }
        if (r.loc.offset < 0) return r;
        const auto field = FieldName(r.loc.offset);
        if (!field) return std::nullopt;
        r.field = *field;
        return r;
    }

    Value TargetOf(const Ref& r, std::vector<std::pair<std::string, Value>> fields)
    {
        if (r.loc.target == "entity")
        {
            fields.insert(fields.begin(), { "slot", r.slot });
            return Value::Map({ { "entity", Value::Map(fields) } });
        }
        return Value::Map({ { r.loc.target, Value::Map(fields) } });
    }

    std::string KeyOf(const Ref& r, char size, std::string* conv)
    {
        if (r.player_key)
        {
            if (conv) *conv = size == 'b' ? "hex2" : "hex4";
            return r.key;
        }
        return FieldKey(r.field, size, conv);
    }

    // ref = v, as a set step's operand (verb "set"), or ref += v (verb "add": by)
    Value Assign(const Ref& r, char size, Value v)
    {
        switch (r.kind)
        {
        case Ref::Kind::ENTITY:
            return TargetOf(r, { { KeyOf(r, size, nullptr), v } });
        case Ref::Kind::FLAGS:
        {
            const int bits = size == 'b' ? 8 : size == 'w' ? 16 : 32;
            return Value::Map({ { "flag_number", Value::Map({ { "low", Value::Int((r.address - M68k::FLAGS_RAM) * 8, 3) },
                { "bits", Value::Dec(bits) }, { "value", v } }) } });
        }
        case Ref::Kind::TOP:
            return Value::Map({ { r.key, v } });
        case Ref::Kind::RAM:
            return Value::Map({ { "ram", Value::Map({ { r.key, v } }) } });
        }
        return v;
    }

    // ref as a value read: {from: ...}
    Value ReadOf(const Ref& r, char size)
    {
        switch (r.kind)
        {
        case Ref::Kind::ENTITY:
            if (r.loc.target == "entity") return Value::Map({ { "entity", r.slot }, { "field", Value::Str(KeyOf(r, size, nullptr)) } });
            return Value::Map({ { r.loc.target, Value::Str(KeyOf(r, size, nullptr)) } });
        case Ref::Kind::FLAGS:
        {
            const int bits = size == 'b' ? 8 : size == 'w' ? 16 : 32;
            return Value::Map({ { "flag_number", Value::Map({ { "low", Value::Int((r.address - M68k::FLAGS_RAM) * 8, 3) }, { "bits", Value::Dec(bits) } }) } });
        }
        case Ref::Kind::TOP:
            return Value::Str(r.key);
        case Ref::Kind::RAM:
            return Value::Map({ { "ram", Value::Str(r.key) } });
        }
        return Value();
    }

    std::string BitName(const Ref& r, int64_t bit)
    {
        if (r.kind == Ref::Kind::ENTITY && !r.player_key) return BitKey(r.field, bit);
        if (!r.bits.empty())
        {
            const auto n = NameOf(r.bits, bit);
            if (n)
            {
                std::string k = n->substr(r.bits.size());
                for (auto& c : k) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                return k;
            }
        }
        return "bit" + std::to_string(bit);
    }

    Value BitAssign(const Ref& r, int64_t bit, bool on)
    {
        const std::string name = BitName(r, bit);
        switch (r.kind)
        {
        case Ref::Kind::ENTITY:
            return TargetOf(r, { { r.player_key ? r.key + "_" + name : name, Value::Bool(on) } });
        case Ref::Kind::TOP:
            return Value::Map({ { r.key, Value::Map({ { name, Value::Bool(on) } }) } });
        case Ref::Kind::RAM:
            return Value::Map({ { "ram", Value::Map({ { r.key + "_" + name, Value::Bool(on) } }) } });
        case Ref::Kind::FLAGS:
            break;
        }
        return Value();
    }

    Value Imm(const Operand& o, char size, const std::string& conv = "")
    {
        const std::string c = conv.empty() ? (size == 'b' ? "hex2" : size == 'w' ? "hex4" : "hex4") : conv;
        const Conv v = ToYamlValue(c, o.value, size);
        return Bound(v.value, c, o.value, o.place, size, v.prefix);
    }

    Value Local(int reg) { return Value::Map({ { "local", Value::Str("d" + std::to_string(reg)) } }); }

    // The register and store steps no template reads: let, set, add and the silent ones
    // (movem saves, lea / movea of an address register)
    bool FieldStep(int i, Value& out, int& len)
    {
        const Insn& in = code[i];
        len = 1;
        const char size = in.size;
        const std::string& op = in.op;
        // movem saves and restores: silent when they pair up
        if (op == "movem" && in.ops.size() == 2)
        {
            if (in.ops[0].mode == Mode::REGLIST && in.ops[1].mode == Mode::PREDEC && in.ops[1].reg == 7)
            {
                pushes.push_back({ in.ops[0].value, i, &out, out.items.size() });
                return true;
            }
            if (in.ops[1].mode == Mode::REGLIST && in.ops[0].mode == Mode::POSTINC && in.ops[0].reg == 7)
            {
                if (pushes.empty())
                {
                    // A helper restoring what its caller saved before jumping to it
                    if (handler_of.count(routine)) Throw("a register restore with no save", i);
                    if (in.ops[1].value & (1 << 13)) areg.erase(5);
                    return true;
                }
                if (pushes.back().mask != in.ops[1].value)
                {
                    // A data register's value restored into another: a let of the saved value
                    const auto single = [](int64_t m) { return m != 0 && (m & (m - 1)) == 0 && m < 0x100; };
                    const Push p = pushes.back();
                    if (!single(p.mask) || !single(in.ops[1].value) || p.list != &out)
                    {
                        Throw("a register restore that doesn't pair with its save", i);
                    }
                    int from = 0, to = 0;
                    while ((int64_t(1) << from) != p.mask) ++from;
                    while ((int64_t(1) << to) != in.ops[1].value) ++to;
                    const std::string saved = "saved_d" + std::to_string(from);
                    out.items.insert(out.items.begin() + static_cast<std::ptrdiff_t>(p.index),
                        Value::Map({ { "let", Value::Map({ { saved, Local(from) } }) } }));
                    out.items.push_back(Value::Map({ { "let", Value::Map({ { "d" + std::to_string(to), Value::Map({ { "local", Value::Str(saved) } }) } }) } }));
                    pushes.pop_back();
                    return true;
                }
                pushes.pop_back();
                if (in.ops[1].value & (1 << 13)) areg.erase(5);
                return true;
            }
        }
        // Address registers: lea / movea a5
        if (op == "lea" && in.ops.size() == 2 && in.ops[1].mode == Mode::AN && in.ops[1].reg <= 5 && in.ops[0].mode == Mode::ABSL)
        {
            const auto loc = EntityLoc(in.ops[0]);
            if (loc && loc->offset == 0)
            {
                areg[in.ops[1].reg] = *loc;
                if (loc->target == "entity")
                {
                    const Conv c = ToYamlValue("slot", in.ops[0].value, 'l');
                    areg_slot[in.ops[1].reg] = Bound(c.value, "slot", in.ops[0].value, in.ops[0].place, 'l', "");
                }
                return true;
            }
        }
        if (op == "movea" && size == 'l' && in.ops.size() == 2 && in.ops[0].mode == Mode::AN && in.ops[0].reg == 5 && in.ops[1].mode == Mode::AN &&
            in.ops[1].reg < 5)
        {
            areg[in.ops[1].reg] = Loc{ "self", 0, 0 };
            return true;
        }
        if (in.ops.empty()) return false;
        const Operand& dst = in.ops.back();
        // Data registers: let
        if (dst.mode == Mode::DN && in.ops.size() <= 2)
        {
            const std::string reg = "d" + std::to_string(dst.reg);
            const auto let = [&](Value v)
            {
                out.items.push_back(Value::Map({ { "let", Value::Map({ { reg, v } }) } }));
                return true;
            };
            // clr's size: the bits it clears (clr.w leaves the high word)
            if (op == "clr" && in.ops.size() == 1) return let(Value::Int(0, size == 'b' ? 2 : size == 'w' ? 4 : 8));
            if (in.ops.size() == 1)
            {
                if (op == "ext") return let(Value::Map({ { "local", Value::Str(reg) }, { "extend", Value::Str(std::string(1, size)) } }));
                if (op == "neg") return let(Value::Map({ { "local", Value::Str(reg) }, { "negate", Value::Bool(true) } }));
                return false;
            }
            const Operand& src = in.ops[0];
            if ((op == "move" || op == "moveq") && src.mode == Mode::IMM)
            {
                if (op == "moveq") return let(Bound(Value::Dec(src.value), "dec", src.value, src.place, 'm', ""));
                return let(Imm(src, size));
            }
            if (op == "move" && src.mode == Mode::DN) return let(Local(src.reg));
            if (op == "move")
            {
                const auto r = RefOf(src, size);
                if (!r) return false;
                return let(Value::Map({ { "from", ReadOf(*r, size) } }));
            }
            static const std::map<std::string, std::string> ops = { { "andi", "and" }, { "ori", "or" }, { "eori", "xor" }, { "addi", "add" },
                { "subi", "sub" }, { "addq", "add" }, { "subq", "sub" }, { "lsl", "shl" }, { "lsr", "shr" }, { "mulu", "times" },
                { "add", "add" }, { "sub", "sub" }, { "and", "and" }, { "or", "or" } };
            const auto it = ops.find(op);
            if (it != ops.cend())
            {
                Value v;
                if (src.mode == Mode::IMM)
                {
                    const bool q = op == "addq" || op == "subq" || op == "lsl" || op == "lsr";
                    v = Bound(Value::Dec(src.value), "udec", src.value, src.place, q ? 'q' : size, "");
                    if (op == "andi" || op == "ori" || op == "eori") v = Imm(src, size);
                }
                else if (src.mode == Mode::DN)
                {
                    v = Local(src.reg);
                }
                else
                {
                    const auto r = RefOf(src, size);
                    if (!r) return false;
                    v = Value::Map({ { "from", ReadOf(*r, size) } });
                }
                return let(Value::Map({ { "local", Value::Str(reg) }, { it->second, v } }));
            }
            return false;
        }
        const auto ref = RefOf(dst, size);
        if (!ref) return false;
        if (ref->kind == Ref::Kind::ENTITY && !ref->player_key && ref->field.empty()) return false;
        // Facing: andi.b #$3F,rot ; ori.b #dir,rot
        if (ref->kind == Ref::Kind::ENTITY && ref->field == "RotationAndSize" && size == 'b' && (op == "andi" || op == "ori") &&
            in.ops[0].mode == Mode::IMM)
        {
            if (op == "andi" && in.ops[0].value == 0x3F && i + 1 < code.size() && !entries.count(i + 1) && code[i + 1].labels.empty())
            {
                const Insn& n = code[i + 1];
                if (n.op == "ori" && n.size == 'b' && n.ops.size() == 2 && n.ops[0].mode == Mode::IMM && n.ops[1].mode == dst.mode &&
                    n.ops[1].reg == dst.reg && n.ops[1].value == dst.value && (n.ops[0].value & 0x3F) == 0)
                {
                    out.items.push_back(Value::Map({ { "set", TargetOf(*ref, { { "facing", Imm(n.ops[0], 'b', "facing") } }) } }));
                    len = 2;
                    return true;
                }
            }
            if (op == "ori" && (in.ops[0].value & 0x3F) == 0)
            {
                out.items.push_back(Value::Map({ { "set", TargetOf(*ref, { { "facing", Value::Map({ { "or", Imm(in.ops[0], 'b', "facing") } }) } }) } }));
                return true;
            }
            if (op == "andi" && in.ops[0].value == 0x3F)
            {
                out.items.push_back(Value::Map({ { "set", TargetOf(*ref, { { "facing", Value::Map({ { "keep_size", Value::Bool(true) } }) } }) } }));
                return true;
            }
        }
        // Bits
        if ((op == "bset" || op == "bclr") && in.ops.size() == 2 && in.ops[0].mode == Mode::IMM && ref->kind != Ref::Kind::FLAGS)
        {
            out.items.push_back(Value::Map({ { "set", BitAssign(*ref, in.ops[0].value, op == "bset") } }));
            return true;
        }
        if ((op == "ori" || op == "andi") && size == 'b' && in.ops[0].mode == Mode::IMM && ref->kind != Ref::Kind::FLAGS)
        {
            const int64_t m = op == "ori" ? in.ops[0].value : (~in.ops[0].value & 0xFF);
            if (m != 0 && (m & (m - 1)) == 0)
            {
                int bit = 0;
                while ((int64_t(1) << bit) != m) ++bit;
                out.items.push_back(Value::Map({ { "set", BitAssign(*ref, bit, op == "ori") } }));
                return true;
            }
        }
        // Stores
        std::string conv;
        if (ref->kind == Ref::Kind::ENTITY) KeyOf(*ref, size, &conv);
        else conv = size == 'b' ? "hex2" : "hex4";
        const auto value_of = [&](const Operand& src) -> std::optional<Value>
        {
            if (src.mode == Mode::IMM) return Imm(src, size, conv);
            if (src.mode == Mode::DN) return Local(src.reg);
            const auto r = RefOf(src, size);
            if (!r) return std::nullopt;
            return Value::Map({ { "from", ReadOf(*r, size) } });
        };
        if (op == "clr" && in.ops.size() == 1)
        {
            out.items.push_back(Value::Map({ { "set", Assign(*ref, size, conv == "cell" ? Value::List({ Value::Int(0), Value::Int(0) }) :
                Value::Int(0, conv == "hex4" ? 4 : 2)) } }));
            return true;
        }
        if (op == "move" && in.ops.size() == 2)
        {
            const auto v = value_of(in.ops[0]);
            if (!v) return false;
            out.items.push_back(Value::Map({ { "set", Assign(*ref, size, *v) } }));
            return true;
        }
        static const std::map<std::string, std::string> ops = { { "addi", "add" }, { "subi", "sub" }, { "addq", "add" }, { "subq", "sub" },
            { "add", "add" }, { "sub", "sub" }, { "andi", "and" }, { "ori", "or" }, { "eori", "xor" }, { "and", "and" }, { "or", "or" },
            { "eor", "xor" } };
        const auto it = ops.find(op);
        if (it != ops.cend() && in.ops.size() == 2)
        {
            const Operand& src = in.ops[0];
            if (it->second == "add" || it->second == "sub")
            {
                Value v;
                if (src.mode == Mode::IMM)
                {
                    const bool sub = it->second == "sub";
                    const bool q = op == "addq" || op == "subq";
                    v = Bound(ToYamlValue(sub ? "neg" : "dec", src.value, q ? 'l' : size).value, sub ? "neg" : "dec", src.value, src.place,
                        q ? 'q' : size, "");
                }
                else
                {
                    const auto x = value_of(src);
                    if (!x) return false;
                    v = it->second == "sub" ? Value::Map({ { "minus", *x } }) : *x;
                }
                out.items.push_back(Value::Map({ { "add", Assign(*ref, size, v) } }));
                return true;
            }
            Value v;
            if (src.mode == Mode::IMM) v = Imm(src, size);
            else
            {
                const auto x = value_of(src);
                if (!x) return false;
                v = *x;
            }
            out.items.push_back(Value::Map({ { "set", Assign(*ref, size, Value::Map({ { it->second, v } })) } }));
            return true;
        }
        return false;
    }

    // A test at line i: tst / cmpi / btst / tstflag and a conditional branch; or a chain of them
    // whose branches but the last go to the line after the last. Returns the condition under
    // which the code reaches the line after the chain, and the last branch's line. loop_head:
    // in a do-while, the last branch may go back there.
    std::optional<std::pair<Value, int>> TestChain(int i, int loop_head)
    {
        std::vector<std::pair<Test, int>> tests; // test, its branch line
        int k = i;
        while (true)
        {
            int blen = 0;
            const auto t = OneTest(k, blen);
            if (!t) break;
            const int b = k + blen;
            if (b >= code.size() || !IsCondBranch(code[b])) break;
            if (b > i && entries.count(k) && k != i) break;
            tests.push_back({ *t, b });
            k = b + 1;
            if (k < code.size() && !code[k].labels.empty()) break;
        }
        if (tests.empty()) return std::nullopt;
        // The longest prefix that forms a chain: tests 0..n-2 branch to the line after test n-1
        for (std::size_t n = tests.size(); n >= 1; --n)
        {
            const int after = tests[n - 1].second + 1;
            bool ok = true;
            for (std::size_t m = 0; m + 1 < n; ++m)
            {
                const auto target = code.Find(TargetName(code[tests[m].second]));
                if (!target || *target != after) { ok = false; break; }
            }
            if (!ok) continue;
            // Labels inside the chain other than at its first line or the after line: not a chain
            for (std::size_t m = 1; m < n && ok; ++m)
            {
                const int first_line = tests[m - 1].second + 1;
                if (!code[first_line].labels.empty()) ok = false;
            }
            if (!ok) continue;
            if (n == 1 && loop_head < 0)
            {
                const auto target = code.Find(TargetName(code[tests[0].second]));
                if (target && *target <= tests[0].second) return std::nullopt;
            }
            // The condition to reach after: any of tests 0..n-2 taken, or test n-1 not taken
            std::vector<Test> parts;
            for (std::size_t m = 0; m + 1 < n; ++m)
            {
                Test t = tests[m].first;
                t.rel = CcRelFor(t, code[tests[m].second].op.substr(1), true);
                parts.push_back(t);
            }
            Test last = tests[n - 1].first;
            last.rel = Negate(CcRelFor(last, code[tests[n - 1].second].op.substr(1), true));
            parts.push_back(last);
            return std::make_pair(Combine(parts), tests[n - 1].second);
        }
        return std::nullopt;
    }

    Rel CcRelFor(const Test& t, const std::string& cc, bool)
    {
        switch (t.subject.kind)
        {
        case Subject::Kind::FLAG:
        case Subject::Kind::BIT:
            // btst: Z = !bit. beq: taken when clear
            if (cc == "eq") return Rel::CLEAR;
            if (cc == "ne") return Rel::SET;
            throw std::runtime_error("a bit test with " + cc);
        case Subject::Kind::YES_NO:
            if (cc == "eq") return Rel::CLEAR;
            if (cc == "ne") return Rel::SET;
            throw std::runtime_error("a yes/no test with " + cc);
        default:
            return CcRel(cc, t.subject.is_tst);
        }
    }

    Value Combine(const std::vector<Test>& parts)
    {
        if (parts.size() == 1) return TestValue(parts[0]);
        // one_of: the same subject, all EQ
        bool same = true;
        for (const auto& p : parts)
        {
            if (p.subject.kind != Subject::Kind::CMP || p.rel != Rel::EQ || p.subject.path != parts[0].subject.path ||
                p.subject.entity != parts[0].subject.entity || p.subject.loc.slot != parts[0].subject.loc.slot ||
                p.subject.loc.target != parts[0].subject.loc.target)
            {
                same = false;
            }
        }
        if (same)
        {
            Value list = Value::List();
            for (const auto& p : parts) list.items.push_back(p.subject.k);
            Test t = parts[0];
            if (t.subject.path.size() == 2 && t.subject.path[0] == "friday")
            {
                t.subject.k = list;
                return TestValue(t);
            }
            t.subject.k = Value::Map({ { "one_of", list } });
            return TestValue(t);
        }
        Value any = Value::List();
        for (const auto& p : parts) any.items.push_back(TestValue(p));
        return Value::Map({ { "any", any } });
    }

    // One test instruction run at line i (without its branch): its subject; blen its length
    std::optional<Test> OneTest(int i, int& blen)
    {
        const Insn& in = code[i];
        Test t;
        blen = 1;
        if (in.op == "tstflag")
        {
            t.subject.kind = Subject::Kind::FLAG;
            const Conv c = ToYamlValue("flag", in.ops[0].value, 0);
            t.subject.k = Bound(c.value, "flag", in.ops[0].value, in.ops[0].place, 'f', "FLAG_");
            return t;
        }
        if (in.op == "tst" && in.ops.size() == 1)
        {
            const Operand& o = in.ops[0];
            if (o.mode == Mode::ABSL && o.value == Sym("g_YesNoPromptResult") && in.size == 'b')
            {
                t.subject.kind = Subject::Kind::YES_NO;
                return t;
            }
            if (!ReadSubject(o, in.size, t.subject)) return std::nullopt;
            t.subject.k = Value::Int(0, in.size == 'b' ? 2 : 4);
            t.subject.is_tst = true;
            return t;
        }
        if (in.op == "cmp" && in.ops.size() == 2 && in.ops[1].mode == Mode::DN)
        {
            t.subject.path = { "local", "d" + std::to_string(in.ops[1].reg) };
            if (in.ops[0].mode == Mode::DN)
            {
                t.subject.k = Value::Map({ { "local", Value::Str("d" + std::to_string(in.ops[0].reg)) } });
                return t;
            }
            const auto r = RefOf(in.ops[0], in.size);
            if (!r) return std::nullopt;
            t.subject.k = Value::Map({ { "from", ReadOf(*r, in.size) } });
            return t;
        }
        // A data register's let that sets the flags a branch tests: the let, then the test of its value
        if (in.ops.size() == 2 && in.ops[1].mode == Mode::DN && in.ops[0].mode == Mode::IMM && i + 1 < code.size() && IsCondBranch(code[i + 1]) &&
            (in.op == "andi" || in.op == "ori" || in.op == "eori" || in.op == "move" || in.op == "moveq" || in.op == "addi" || in.op == "subi"))
        {
            t.subject.path = { "local", "d" + std::to_string(in.ops[1].reg) };
            t.subject.k = Value::Int(0, in.size == 'b' ? 2 : 4);
            t.subject.is_tst = true;
            t.subject.let_line = i;
            return t;
        }
        if (in.op == "cmpi" && in.ops.size() == 2 && in.ops[0].mode == Mode::IMM)
        {
            if (!ReadSubject(in.ops[1], in.size, t.subject)) return std::nullopt;
            const Conv c = ToYamlValue(t.subject.conv, in.ops[0].value, in.size);
            t.subject.k = Bound(c.value, t.subject.conv, in.ops[0].value, in.ops[0].place, in.size, c.prefix);
            return t;
        }
        if (in.op == "btst" && in.ops.size() == 2 && in.ops[0].mode == Mode::IMM)
        {
            const auto r = RefOf(in.ops[1], 'b');
            if (!r || r->kind == Ref::Kind::FLAGS) return std::nullopt;
            t.subject.kind = Subject::Kind::BIT;
            t.subject.loc = r->loc;
            t.subject.slot = r->slot;
            t.subject.bit = BitName(*r, in.ops[0].value);
            if (r->kind == Ref::Kind::TOP) t.subject.prefix = Value::Map({ { r->key, Value::Map() } });
            if (r->kind == Ref::Kind::RAM) t.subject.prefix = Value::Map({ { "ram", Value::Map() } }), t.subject.bit = r->key + "_" + t.subject.bit;
            if (r->player_key) t.subject.bit = r->key + "_" + t.subject.bit;
            return t;
        }
        return std::nullopt;
    }

    bool ReadSubject(const Operand& o, char size, Subject& s)
    {
        s.kind = Subject::Kind::CMP;
        s.conv = size == 'b' ? "hex2" : "hex4";
        if (o.mode == Mode::DN)
        {
            s.path = { "local", "d" + std::to_string(o.reg) };
            return true;
        }
        if (o.mode == Mode::ABSL && o.name.empty())
        {
            if (o.value == Sym("g_FridayAnimation1") && size == 'b')
            {
                s.path = { "friday", "current" };
                s.conv = "friday";
                return true;
            }
            if (o.value == Sym("g_PlayerAnimation") && size == 'b')
            {
                s.path = { "player", "special_animation" };
                return true;
            }
        }
        const auto r = RefOf(o, size);
        if (!r) return false;
        switch (r->kind)
        {
        case Ref::Kind::ENTITY:
        {
            s.entity = true;
            s.loc = r->loc;
            s.slot = r->slot;
            std::string conv;
            s.path = { KeyOf(*r, size, &conv) };
            if (conv != "cell") s.conv = conv;
            return true;
        }
        case Ref::Kind::FLAGS:
        {
            const int bits = size == 'b' ? 8 : size == 'w' ? 16 : 32;
            s.prefix = Value::Map({ { "flag_number", Value::Map({ { "low", Value::Int((r->address - M68k::FLAGS_RAM) * 8, 3) },
                { "bits", Value::Dec(bits) } }) } });
            s.path = { "value" };
            return true;
        }
        case Ref::Kind::TOP:
            s.path = { r->key };
            return true;
        case Ref::Kind::RAM:
            s.prefix = Value::Map({ { "ram", Value::Map() } });
            s.path = { r->key };
            return true;
        }
        return false;
    }

    Value ReadRoutine(int line, std::optional<Raw>& raw)
    {
        entry = line;
        routine = EntryName(line);
        areg.clear();
        areg_slot.clear();
        pushes.clear();
        Value body = Value::List();
        try
        {
            Seq(line, -1, body);
        }
        catch (const Fail& f)
        {
            Raw r;
            r.reason = f.what();
            raw = r;
            fail_line = f.line;
            return Value::List();
        }
        return body;
    }
    int fail_line = -1;
};

// The routine's code as Raw: its bytes or text from its first line to the next routine's
Raw RawOf(const Code& code, const Reader& reader, int line, const std::string& reason, const std::vector<std::string>& texts)
{
    Raw r;
    r.reason = reason;
    int end = line + 1;
    while (end < code.size() && !reader.entries.count(end)) ++end;
    if (code.rom)
    {
        // Filled by the caller (it has the ROM)
        r.text.clear();
        (void)texts;
    }
    return r;
}

CutsceneSet Read(const Code& code, const std::function<void(Raw&, int, int)>& fill_raw)
{
    Reader reader(code);
    CutsceneSet set;
    for (std::size_t id = 0; id < code.slots.size(); ++id)
    {
        Cutscene c;
        c.index = static_cast<int>(id);
        c.label = code.slots[id];
        const auto at = code.Find(code.slots[id]);
        std::optional<Raw> raw;
        c.body = reader.ReadRoutine(*at, raw);
        if (raw)
        {
            int end = *at + 1;
            while (end < code.size() && !reader.entries.count(end)) ++end;
            fill_raw(*raw, *at, end);
            raw->reason = code.slots[id] + ": " + raw->reason;
            c.raw = raw;
        }
        set.cutscenes.push_back(c);
    }
    // The helpers, as the bodies call them (and they each other)
    std::set<std::string> done;
    while (!reader.helper_queue.empty())
    {
        const std::string label = reader.helper_queue.front();
        reader.helper_queue.erase(reader.helper_queue.begin());
        if (done.count(label)) continue;
        done.insert(label);
        Helper h;
        h.label = label;
        h.name = Snake(label);
        const auto it = code.label_file.find(label);
        h.file = it == code.label_file.cend() ? "DA" : it->second;
        const auto at = code.Find(label);
        std::optional<Raw> raw;
        h.body = reader.ReadRoutine(*at, raw);
        if (raw)
        {
            int end = *at + 1;
            while (end < code.size() && !reader.entries.count(end)) ++end;
            fill_raw(*raw, *at, end);
            raw->reason = label + ": " + raw->reason;
            h.raw = raw;
        }
        set.helpers.push_back(h);
    }
    // Placement: the module's order; After: the handler or helper before it in that order
    std::map<std::string, std::size_t> order;
    for (std::size_t k = 0; k < code.label_order.size(); ++k) order.emplace(code.label_order[k], k);
    std::stable_sort(set.helpers.begin(), set.helpers.end(), [&](const Helper& a, const Helper& b) { return order[a.label] < order[b.label]; });
    std::map<std::string, std::string> routine_names;
    for (std::size_t id = 0; id < code.slots.size(); ++id) routine_names[code.slots[id]] = CutsceneName(static_cast<int>(id));
    for (const auto& h : set.helpers) routine_names[h.label] = h.name;
    for (auto& h : set.helpers)
    {
        const std::size_t pos = order[h.label];
        h.after.clear();
        for (std::size_t k = pos; k-- > 0;)
        {
            const auto r = routine_names.find(code.label_order[k]);
            if (r != routine_names.cend())
            {
                // Only a routine of the same file
                if (code.label_file.at(code.label_order[k]) == h.file) h.after = r->second;
                break;
            }
        }
    }
    return set;
}

} // namespace

std::optional<int64_t> Symbol(const std::string& name)
{
    return BakedSymbol(name);
}

std::vector<std::string> GetTemplateNames()
{
    std::vector<std::string> out;
    for (const auto& t : Templates()) out.push_back(t.text);
    return out;
}

CutsceneSet ReadRom(const Rom& rom, RomInfo* info)
{
    const Code code = LoadRom(rom);
    if (info)
    {
        info->dispatch = code.dispatch;
        info->table = code.table;
        info->module_end = code.module_end;
        const int r = RegionIndex(rom);
        info->routines.clear();
        for (const auto& l : MODULE_LABELS)
        {
            if (l.address[r] != 0) info->routines[l.name] = l.address[r];
        }
        for (const auto& e : EXTERNALS)
        {
            if (e.address[r] != 0) info->routines[e.name] = e.address[r];
        }
        info->handlers = code.rom_handlers;
    }
    const auto& bytes = rom.get_vec();
    return Read(code, [&](Raw& raw, int from, int to)
    {
        const uint32_t a = code[from].address;
        const uint32_t b = to < code.size() ? code[to].address : code.module_end;
        raw.bytes.assign(bytes.begin() + a, bytes.begin() + b);
    });
}

CutsceneSet ReadAsm(const AsmFiles& files, const std::map<std::string, std::string>& defines, const BuildOptions& options)
{
    const Code code = LoadAsm(files, defines, options);
    const std::vector<std::vector<std::string>> lines = { SplitLines(files.jumptable), SplitLines(files.actions), SplitLines(files.helpers) };
    return Read(code, [&](Raw& raw, int from, int to)
    {
        const int a = code[from].line;
        const int b = to < code.size() ? code[to].line : -1;
        const SrcLine& s = code.src[static_cast<std::size_t>(a)];
        int end_line = static_cast<int>(lines[static_cast<std::size_t>(s.file)].size());
        if (b >= 0 && code.src[static_cast<std::size_t>(b)].file == s.file) end_line = code.src[static_cast<std::size_t>(b)].number;
        for (int n = s.number; n < end_line; ++n) raw.text += lines[static_cast<std::size_t>(s.file)][static_cast<std::size_t>(n)] + "\n";
    });
}

// ---------------------------------------------------------------------------------------------
// Writing

namespace {

struct Patch
{
    Place place;
    int64_t raw;
    std::shared_ptr<const Binding> binding;
    std::string path;    // The value's place in the files (Cutscene340[2].ending...)
};

// The values of `want` that differ from `have` (the code's), as patches; throws for a change
// the code can't hold
void Diff(const Value& have, const Value& want, const std::string& path, std::vector<Patch>& patches)
{
    if (have == want) return;
    if (have.binding)
    {
        const Binding& b = *have.binding;
        const auto raw = FromYamlValue(b.conv, want);
        if (!raw) throw std::runtime_error(path + ": " + FlowText(want) + " can't be held there");
        for (const auto& p : b.places) patches.push_back({ p, *raw, have.binding, path });
        return;
    }
    if (have.type != want.type) throw std::runtime_error(path + ": a change of shape (" + FlowText(have) + " to " + FlowText(want) + ")");
    if (have.IsList())
    {
        if (have.items.size() != want.items.size()) throw std::runtime_error(path + ": a change in the number of steps or values");
        for (std::size_t k = 0; k < have.items.size(); ++k) Diff(have.items[k], want.items[k], path + "[" + std::to_string(k) + "]", patches);
        return;
    }
    if (have.IsMap())
    {
        if (have.fields.size() != want.fields.size()) throw std::runtime_error(path + ": a change of shape (" + FlowText(have) + " to " + FlowText(want) + ")");
        for (std::size_t k = 0; k < have.fields.size(); ++k)
        {
            if (have.fields[k].first != want.fields[k].first) throw std::runtime_error(path + ": a change of shape (" + have.fields[k].first + " to " + want.fields[k].first + ")");
            Diff(have.fields[k].second, want.fields[k].second, path + "." + have.fields[k].first, patches);
        }
        return;
    }
    throw std::runtime_error(path + ": " + FlowText(have) + " to " + FlowText(want) + " is a change the code can't hold");
}

std::vector<Patch> Changes(const CutsceneSet& code, const CutsceneSet& set)
{
    std::vector<Patch> patches;
    if (set.cutscenes.size() != code.cutscenes.size())
    {
        throw std::runtime_error("The cutscenes' count changed (" + std::to_string(code.cutscenes.size()) + " to " +
            std::to_string(set.cutscenes.size()) + "): the code's table can't grow; edit the disassembly");
    }
    for (std::size_t k = 0; k < set.cutscenes.size(); ++k)
    {
        const Cutscene& have = code.cutscenes[k];
        const Cutscene& want = set.cutscenes[k];
        const std::string name = CutsceneName(static_cast<int>(k));
        if (!want.lua.empty()) throw std::runtime_error(name + ": a Lua body can't be written to the game's code");
        if (want.raw || have.raw)
        {
            if (!(want.raw && have.raw && *want.raw == *have.raw)) throw std::runtime_error(name + ": Raw code can't be written back unless unchanged");
            continue;
        }
        Diff(have.body, want.body, name, patches);
    }
    for (const auto& w : set.helpers)
    {
        const Helper* h = code.FindHelper(w.name);
        if (!h) throw std::runtime_error("helper " + w.name + ": a new helper can't be written to the game's code");
        if (w.raw || h->raw)
        {
            if (!(w.raw && h->raw && *w.raw == *h->raw)) throw std::runtime_error("helper " + w.name + ": Raw code can't be written back unless unchanged");
            continue;
        }
        Diff(h->body, w.body, "helper " + w.name, patches);
    }
    if (set.helpers.size() != code.helpers.size()) throw std::runtime_error("The helpers changed: the game's code has " + std::to_string(code.helpers.size()));
    return patches;
}

void CheckRange(const Patch& p, const std::string& what)
{
    const int64_t v = p.raw;
    const auto bad = [&]() { throw std::runtime_error(what + ": " + std::to_string(v) + " doesn't fit its operand"); };
    switch (p.place.kind)
    {
    case 'q': if (v < 1 || v > 8) bad(); return;
    case 'm': if (v < -128 || v > 127) bad(); return;
    case 'b': if (v < -128 || v > 255) bad(); return;
    case 'f': if (v < 0 || v >= M68k::FLAG_BYTES * 8) bad(); return;
    case 's': bad(); return;
    default: break;
    }
    switch (p.place.bytes)
    {
    case 1: if (v < -128 || v > 255) bad(); return;
    case 2: if (v < -32768 || v > 65535) bad(); return;
    case 4: if (v < -2147483648LL || v > 4294967295LL) bad(); return;
    default: break;
    }
}

} // namespace

std::vector<std::pair<uint32_t, std::vector<uint8_t>>> EncodeRom(const Rom& rom, const CutsceneSet& set)
{
    const CutsceneSet code = ReadRom(rom);
    const auto patches = Changes(code, set);
    std::map<uint32_t, uint8_t> bytes;
    std::map<uint32_t, int64_t> written; // place.at -> raw, for places two values share
    const auto& orig = rom.get_vec();
    const auto put = [&](uint32_t at, uint8_t b) { bytes[at] = b; };
    for (const auto& p : patches)
    {
        CheckRange(p, p.path);
        const auto prev = written.find(p.place.at);
        if (prev != written.cend() && prev->second != p.raw)
        {
            throw std::runtime_error("Two values the code holds in one place differ");
        }
        written[p.place.at] = p.raw;
        const uint32_t at = p.place.at;
        const uint64_t v = static_cast<uint64_t>(p.raw);
        switch (p.place.kind)
        {
        case 'q':
        {
            const uint8_t hi = orig[at];
            put(at, static_cast<uint8_t>((hi & 0xF1) | (((v == 8 ? 0 : v) & 7) << 1)));
            break;
        }
        case 'm':
            put(at + 1, static_cast<uint8_t>(v & 0xFF));
            break;
        case 'b':
            put(at + 1, static_cast<uint8_t>(v & 0xFF));
            break;
        case 'f':
        {
            put(at + 1, static_cast<uint8_t>(v & 7));
            const uint32_t address = M68k::FLAGS_RAM + static_cast<uint32_t>(v >> 3);
            for (int k = 0; k < 4; ++k) put(at + 2 + k, static_cast<uint8_t>(address >> (24 - 8 * k)));
            break;
        }
        default:
            for (int k = 0; k < p.place.bytes; ++k) put(at + k, static_cast<uint8_t>(v >> (8 * (p.place.bytes - 1 - k))));
            break;
        }
    }
    // Runs of changed bytes
    std::vector<std::pair<uint32_t, std::vector<uint8_t>>> out;
    for (const auto& [at, b] : bytes)
    {
        if (orig[at] == b) continue;
        if (!out.empty() && out.back().first + out.back().second.size() == at)
        {
            out.back().second.push_back(b);
        }
        else
        {
            out.push_back({ at, { b } });
        }
    }
    return out;
}

AsmFiles WriteAsm(const AsmFiles& files, const CutsceneSet& set, const std::map<std::string, std::string>& defines, const BuildOptions& options)
{
    const Code code = LoadAsm(files, defines, options);
    const CutsceneSet have = ReadAsm(files, defines, options);
    const auto patches = Changes(have, set);
    if (patches.empty()) return files;
    std::vector<std::vector<std::string>> lines = { SplitLines(files.jumptable), SplitLines(files.actions), SplitLines(files.helpers) };
    // Each line's edits, right to left so the spans stay right
    std::map<std::pair<int, int>, std::vector<std::pair<std::pair<std::size_t, std::size_t>, std::string>>> edits;
    std::map<std::pair<int, int>, int64_t> written;
    for (const auto& p : patches)
    {
        CheckRange(p, p.path);
        const auto key = std::make_pair(p.place.line, p.place.operand);
        const auto prev = written.find(key);
        if (prev != written.cend())
        {
            if (prev->second != p.raw) throw std::runtime_error("Two values the code holds in one place differ");
            continue;
        }
        written[key] = p.raw;
        const SrcLine& s = code.src.at(static_cast<std::size_t>(p.place.line));
        const std::string& text = lines[static_cast<std::size_t>(s.file)][static_cast<std::size_t>(s.number)];
        // The text for the value: a define with the prefix, else hex (decimal where the text was)
        const auto symbol = [&](int64_t v) -> std::string
        {
            const std::string& prefix = p.binding->prefix;
            if (!prefix.empty())
            {
                for (const auto& [name, value] : defines)
                {
                    if (name.compare(0, prefix.size(), prefix) == 0 && M68k::Evaluate(value, {}).value_or(-1) == v) return name;
                }
            }
            return AsmHex(v);
        };
        if (p.place.operand == -2)
        {
            // SetHeightmap x,y
            const int64_t r = (p.raw - (Sym("g_HeightMap") & 0xFFFF)) & 0xFFFF;
            const std::string args = std::to_string((r / 2) % 0x4A) + "," + std::to_string((r / 2) / 0x4A);
            const auto a = s.spans.front().first, b = s.spans.back().second;
            edits[{ s.file, s.number }].push_back({ { a, b }, args });
            continue;
        }
        if (p.place.operand == -3)
        {
            const auto& s0 = s.spans.at(0);
            const auto& s1 = s.spans.at(1);
            edits[{ s.file, s.number }].push_back({ { s0.first, s0.second }, "#" + std::to_string(p.raw & 7) });
            edits[{ s.file, s.number }].push_back({ { s1.first, s1.second }, "(g_Flags+" + AsmHex(p.raw >> 3) + ").l" });
            continue;
        }
        const auto span = s.spans.at(static_cast<std::size_t>(std::max(0, p.place.operand)));
        const std::string old = text.substr(span.first, span.second - span.first);
        std::string repl;
        const std::string value = symbol(p.raw);
        if (!old.empty() && old[0] == '#')
        {
            repl = "#" + value;
        }
        else if (old.size() > 3 && old.front() == '(' && (old.compare(old.size() - 3, 3, ").l") == 0 || old.compare(old.size() - 3, 3, ").w") == 0))
        {
            repl = "(" + value + old.substr(old.size() - 3);
        }
        else if (old.find('(') != std::string::npos)
        {
            repl = value + old.substr(old.find('('));
        }
        else
        {
            repl = value;
        }
        edits[{ s.file, s.number }].push_back({ span, repl });
    }
    for (auto& [key, list] : edits)
    {
        std::sort(list.begin(), list.end(), [](const auto& a, const auto& b) { return a.first.first > b.first.first; });
        std::string& text = lines[static_cast<std::size_t>(key.first)][static_cast<std::size_t>(key.second)];
        for (const auto& [span, repl] : list) text.replace(span.first, span.second - span.first, repl);
    }
    const auto join = [](const std::vector<std::string>& ls, const std::string& orig)
    {
        std::string out;
        for (std::size_t k = 0; k < ls.size(); ++k)
        {
            out += ls[k];
            if (k + 1 < ls.size() || (!orig.empty() && orig.back() == '\n')) out += "\n";
        }
        return out;
    };
    AsmFiles out;
    out.jumptable = join(lines[0], files.jumptable);
    out.actions = join(lines[1], files.actions);
    out.helpers = join(lines[2], files.helpers);
    return out;
}

} // namespace Cutscenes
} // namespace Landstalker
