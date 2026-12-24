#include <landstalker/rooms/RoomActionCode.h>
#include <landstalker/main/Rom.h>
#include <landstalker/main/RomLabels.h>
#include <landstalker/misc/Utils.h>

#include "../behaviours/CodeTemplates.h"
#include "../main/CodeShape.h"

#include <yaml-cpp/yaml.h>

#include <algorithm>
#include <cctype>
#include <regex>
#include <set>
#include <stdexcept>

namespace Landstalker {
namespace RoomActions {

namespace {

using namespace CodeTemplates;

// ---------------------------------------------------------------------------------------------
// The templates, as tools/gen_room_action_templates.py writes them

const std::vector<RawTemplate>& RawHelpers()
{
    static const std::vector<RawTemplate> templates = {
#define ROOM_ACTION_HELPERS
#include "RoomActionTemplates.inc"
#undef ROOM_ACTION_HELPERS
    };
    return templates;
}

const std::vector<RawTemplate>& RawTemplates()
{
    static const std::vector<RawTemplate> templates = {
#include "RoomActionTemplates.inc"
    };
    return templates;
}

struct Shape
{
    Template t;
    bool preferred = false;    // Written for a new entry when another shape gives its YAML too
    bool tree_warp = false;    // A tree_warp_clearing's (its guard is g_BGM's)
};

const std::vector<Shape>& Shapes()
{
    static const std::vector<Shape> shapes = []
    {
        std::vector<Shape> out;
        for (const auto& raw : RawTemplates())
        {
            Shape s;
            s.t = Build(raw);
            if (!s.t.name.empty() && s.t.name.back() == '*')
            {
                s.t.name.pop_back();
                s.preferred = true;
            }
            s.tree_warp = s.t.pattern.compare(0, 19, "tree_warp_clearing:") == 0;
            out.push_back(s);
        }
        return out;
    }();
    return shapes;
}

const Shape* FindShape(const std::string& name)
{
    for (const auto& s : Shapes())
    {
        if (s.t.name == name)
        {
            return &s;
        }
    }
    return nullptr;
}

const Template* FindHelper(const std::string& name)
{
    static const std::vector<Template> helpers = []
    {
        std::vector<Template> out;
        for (const auto& raw : RawHelpers())
        {
            out.push_back(Build(raw));
        }
        return out;
    }();
    for (const auto& t : helpers)
    {
        if (t.name == name)
        {
            return &t;
        }
    }
    return nullptr;
}

// The RAM the guards test (ram.inc): fixed in every release, as g_Flags is
constexpr uint32_t CURRENT_ROOM = 0xFF1204;  // g_CurrentRoom
constexpr uint32_t ORIGINAL_ROOM = 0xFF1206; // g_OriginalRoom
constexpr uint32_t BGM = 0xFF1156;           // g_BGM
constexpr uint32_t SPRITE1 = 0xFF5480;       // Sprite1_X

// The names the chain's exit has in a disassembly
const AsmExits& Exits()
{
    static const AsmExits exits = { { "_done", { "_Done", "EndCustomRoomAction" } } };
    return exits;
}
const char* const DONE_LABEL = "_Done";

std::string Describe(const Entry& e, std::size_t index)
{
    return RoomActions::Describe({ e }, 0, RoomNames::Numbered()).replace(0, 7, "entry " + std::to_string(index));
}

// ---------------------------------------------------------------------------------------------
// Entries from holes, and holes from entries

// The entry a template gives for these holes and guard, or nullopt with why set
std::optional<Entry> FromHoles(const Shape& s, Entry::Key key, int64_t guard, const std::map<std::string, int64_t>& holes,
    std::string* why)
{
    const auto refuse = [&](const std::string& message) -> std::optional<Entry>
    {
        if (why) *why = message;
        return std::nullopt;
    };
    const Template& t = s.t;
    if (s.tree_warp != (key == Entry::Key::TREE_WARP_CLEARING))
    {
        return refuse(s.tree_warp ? "it is the tree-warp clearing's code, under a room's guard" : "it is a room's code, under g_BGM's guard");
    }
    Env env;
    env["guard"] = Value::Int(guard);
    for (const auto& [hole, kind] : t.holes)
    {
        if (IsForeign(hole))
        {
            continue;
        }
        const auto it = holes.find(hole);
        if (it == holes.cend())
        {
            return refuse("no value for " + hole);
        }
        env[hole] = Value::Int(it->second);
    }
    for (const auto& [var, expr] : t.read)
    {
        env[var] = Eval(expr, env);
    }
    for (const auto& [hole, expr] : t.write)
    {
        const Value v = Eval(expr, env);
        if (v.is_list || v.n != holes.at(hole))
        {
            return refuse(StrPrintf("its %s is 0x%llX, which its pattern can't hold (it would write %s)", hole.c_str(),
                static_cast<unsigned long long>(holes.at(hole)), ValueText(v).c_str()));
        }
    }
    for (const auto& [expr, reason] : t.where)
    {
        if (Eval(expr, env).n == 0)
        {
            return refuse(reason);
        }
    }
    std::string text = "room_actions:\n  - ";
    if (key == Entry::Key::ROOM || key == Entry::Key::ORIGINAL_ROOM)
    {
        text += StrPrintf("%s: Room%03lld\n    ", key == Entry::Key::ROOM ? "room" : "original_room", static_cast<long long>(guard));
    }
    const std::string body = Instantiate(t.pattern, env);
    for (std::size_t i = 0; i < body.size(); ++i)
    {
        text += body[i];
        if (body[i] == '\n' && i + 1 < body.size())
        {
            text += "    ";
        }
    }
    try
    {
        const auto list = FromYaml(text, RoomNames::Numbered(), "the template " + t.name);
        return list.front();
    }
    catch (const std::exception& e)
    {
        return refuse(e.what());
    }
}

// The entry as the templates' patterns are matched against: its normal form's YAML, without its
// room
YAML::Node CanonicalNode(const Entry& e)
{
    Names plain;
    plain.rooms = RoomNames::Numbered();
    const std::string text = ToYaml(Normalise({ e }), plain);
    YAML::Node node = YAML::Load(text)["room_actions"][0];
    node.remove("room");
    node.remove("original_room");
    return node;
}

std::string Canonical(const Entry& e)
{
    Names plain;
    plain.rooms = RoomNames::Numbered();
    return ToYaml(Normalise({ e }), plain);
}

// The holes that make shape s's code hold entry e (the foreign holes are the code's: kept), or
// nullopt with why set
std::optional<std::map<std::string, int64_t>> SolveHoles(const Shape& s, const Entry& e, const std::map<std::string, int64_t>& current,
    std::string* why)
{
    const Template& t = s.t;
    const auto refuse = [&](const std::string& message) -> std::optional<std::map<std::string, int64_t>>
    {
        if (why) *why = message;
        return std::nullopt;
    };
    if (s.tree_warp != (e.key == Entry::Key::TREE_WARP_CLEARING))
    {
        return refuse("its code (" + t.name + ") is " + (s.tree_warp ? "the tree-warp clearing's" : "a room's"));
    }
    const YAML::Node pattern = YAML::Load(t.pattern);
    const YAML::Node have = CanonicalNode(e);
    Env vars;
    if (e.key == Entry::Key::ROOM || e.key == Entry::Key::ORIGINAL_ROOM)
    {
        vars["guard"] = Value::Int(e.room);
    }
    std::string bind_why;
    if (!Bind(pattern, have, vars, "", bind_why))
    {
        return refuse("its code (" + t.name + ") holds\n" + t.pattern + "while it is different: " + bind_why);
    }
    std::map<std::string, int64_t> holes;
    Env env = vars;
    for (const auto& [hole, kind] : t.holes)
    {
        if (IsForeign(hole))
        {
            const auto it = current.find(hole);
            if (it != current.cend())
            {
                holes[hole] = it->second;
            }
            continue;
        }
        Value v;
        const auto write = std::find_if(t.write.cbegin(), t.write.cend(), [&](const auto& w) { return w.first == hole; });
        if (write != t.write.cend())
        {
            v = Eval(write->second, vars);
        }
        else if (vars.count(hole) > 0)
        {
            v = vars.at(hole);
        }
        else
        {
            throw std::logic_error(t.name + "'s pattern gives no value for its hole " + hole);
        }
        if (v.is_list)
        {
            // A key the pattern has left out (Bind takes it as an empty list): not this shape
            return refuse("its code (" + t.name + ") holds\n" + t.pattern + "while it has no value for " + hole);
        }
        holes[hole] = v.n;
        env[hole] = v;
    }
    // The code's ties first: they say why better than a value that doesn't fit
    for (const auto& [expr, reason] : t.where)
    {
        if (Eval(expr, env).n == 0)
        {
            return refuse("its code (" + t.name + ") " + reason);
        }
    }
    for (const auto& [hole, kind] : t.holes)
    {
        const auto [lo, hi] = HoleRange(kind);
        if (!IsForeign(hole) && (holes.at(hole) < lo || holes.at(hole) > hi))
        {
            return refuse(StrPrintf("its code (%s) holds %s in %s: %lld doesn't fit", t.name.c_str(), hole.c_str(), HoleWhat(kind),
                static_cast<long long>(holes.at(hole))));
        }
    }
    std::string fail;
    const auto back = FromHoles(s, e.key, e.key == Entry::Key::TREE_WARP_CLEARING ? e.tree_warp.music : e.room, holes, &fail);
    if (!back)
    {
        return refuse("its code (" + t.name + ") " + fail);
    }
    if (Canonical(*back) != Canonical(e))
    {
        return refuse("its code (" + t.name + ") would hold\n" + Canonical(*back) + "instead");
    }
    return holes;
}

// ---------------------------------------------------------------------------------------------
// The ROM's chain

// Whether the code at address is the routine name (its template's bytes, its calls' too)
class Routines
{
public:
    explicit Routines(const Rom& rom) : rom(rom) {}

    bool Is(const std::string& name, uint32_t address)
    {
        const auto key = std::make_pair(name, address);
        const auto known = cache.find(key);
        if (known != cache.cend())
        {
            return known->second;
        }
        const Template* t = FindHelper(name);
        bool ok = false;
        if (t && address + t->size <= rom.size())
        {
            const auto b = RomBytes(rom, address, t->size);
            std::size_t lines = 0;
            ok = MatchBytes(rom, *t, b, address, Make(), &lines).has_value() && lines == t->lines.size();
        }
        cache[key] = ok;
        return ok;
    }

    CodeTemplates::Externals Make()
    {
        CodeTemplates::Externals e;
        e.routine = [this](const std::string& name, uint32_t address) { return Is(name, address); };
        return e;
    }

private:
    const Rom& rom;
    std::map<std::pair<std::string, uint32_t>, bool> cache;
};

// CheckFlags: lea (Sprite1_X).l,a5; bsr.s DoCustomRoomActions; bsr.w CheckRoomFlagsToHideSprites
uint32_t FindChain(const Rom& rom)
{
    const auto all = RomBytes(rom, 0, rom.size());
    const uint8_t want[] = { 0x4B, 0xF9, 0x00, 0xFF, 0x54, 0x80, 0x61 };
    std::vector<uint32_t> found;
    for (std::size_t i = 0; i + 10 <= all.size(); i += 2)
    {
        if (std::equal(std::begin(want), std::end(want), all.begin() + static_cast<std::ptrdiff_t>(i)) && all[i + 7] != 0 &&
            all[i + 8] == 0x61 && all[i + 9] == 0x00)
        {
            found.push_back(static_cast<uint32_t>(i));
        }
    }
    if (found.size() != 1)
    {
        throw std::runtime_error(StrPrintf("the room actions are called from CheckFlags (lea (Sprite1_X).l,a5; bsr.s; bsr.w), "
            "whose code the ROM holds %zu times", found.size()));
    }
    return found.front() + 8 + static_cast<uint32_t>(static_cast<int8_t>(all[found.front() + 7]));
}

struct Guard
{
    Entry::Key key = Entry::Key::ROOM;
    int64_t value = 0;
    uint32_t address = 0;
    uint32_t body = 0;   // After the bne
    uint32_t next = 0;   // The bne's target
};

// The guard at address, or nullopt if it isn't one this library knows
std::optional<Guard> ReadGuard(const std::vector<uint8_t>& b, uint32_t base, uint32_t address)
{
    const std::size_t at = address - base;
    if (at + 10 > b.size())
    {
        return std::nullopt;
    }
    Guard g;
    g.address = address;
    const uint32_t ram = Big(b, at + 4, 4);
    if (Big(b, at, 2) == 0x0C79 && (ram == CURRENT_ROOM || ram == ORIGINAL_ROOM))
    {
        g.key = ram == CURRENT_ROOM ? Entry::Key::ROOM : Entry::Key::ORIGINAL_ROOM;
        g.value = Big(b, at + 2, 2);
    }
    else if (Big(b, at, 2) == 0x0C39 && b[at + 2] == 0 && ram == BGM)
    {
        g.key = Entry::Key::TREE_WARP_CLEARING;
        g.value = b[at + 3];
    }
    else
    {
        return std::nullopt;
    }
    if (b[at + 8] != 0x66)
    {
        return std::nullopt;
    }
    if (b[at + 9] != 0)
    {
        g.body = address + 10;
        g.next = address + 10 + static_cast<uint32_t>(static_cast<int8_t>(b[at + 9]));
    }
    else
    {
        if (at + 12 > b.size())
        {
            return std::nullopt;
        }
        g.body = address + 12;
        g.next = address + 10 + static_cast<uint32_t>(static_cast<int16_t>(Big(b, at + 10, 2)));
    }
    if (g.next <= g.body)
    {
        return std::nullopt;
    }
    return g;
}

struct Chain
{
    uint32_t start = 0;
    uint32_t done = 0;
    std::vector<Guard> guards;
    std::optional<std::pair<uint32_t, uint32_t>> rest; // An unknown guard's rest of the chain: [begin, end)
    std::vector<uint8_t> bytes;                         // From start
};

Chain WalkChain(const Rom& rom, Routines& routines)
{
    Chain c;
    c.start = FindChain(rom);
    // The chain is followed by HideSpriteAtD0 (roomspriteflags.asm): it bounds the walk
    const std::size_t limit = std::min<std::size_t>(rom.size() - c.start, 0x4000);
    c.bytes = RomBytes(rom, c.start, limit);
    uint32_t p = c.start;
    for (;;)
    {
        const std::size_t at = p - c.start;
        if (at + 4 <= c.bytes.size() && Big(c.bytes, at, 4) == 0x4E714E75)
        {
            c.done = p + 2;
            break;
        }
        const auto g = ReadGuard(c.bytes, c.start, p);
        if (!g || g->next - c.start > c.bytes.size())
        {
            // The rest of the chain: up to HideSpriteAtD0, after the chain's rts
            for (std::size_t i = at; i + 2 <= c.bytes.size(); i += 2)
            {
                const uint32_t a = c.start + static_cast<uint32_t>(i);
                if (Big(c.bytes, i, 2) == 0x4E75 && routines.Is("HideSpriteAtD0", a + 2))
                {
                    c.done = a;
                    c.rest = std::make_pair(p, a);
                    break;
                }
            }
            if (!c.rest)
            {
                throw std::runtime_error(StrPrintf("the room actions' guard at %s isn't one this library knows, and HideSpriteAtD0 "
                    "doesn't follow the chain", Hex(p).c_str()));
            }
            break;
        }
        c.guards.push_back(*g);
        p = g->next;
    }
    c.bytes.resize(std::min<std::size_t>(c.bytes.size(), c.done + 2 - c.start));
    return c;
}

struct Matched
{
    Entry entry;
    EntryCode code;
};

Matched MatchBody(const Rom& rom, const Chain& c, Routines& routines, const Guard& g, std::size_t index)
{
    Matched m;
    m.code.guard = g.address;
    m.code.body = g.body;
    m.code.size = g.next - g.body;
    const std::vector<uint8_t> b(c.bytes.begin() + (g.body - c.start), c.bytes.begin() + (g.next - c.start));
    Externals externals = routines.Make();
    externals.labels = { { "_done", c.done } };
    std::vector<std::pair<const Shape*, std::map<std::string, int64_t>>> found;
    const Shape* nearest = nullptr;
    std::size_t nearest_lines = 0;
    std::string unread;
    for (const auto& s : Shapes())
    {
        if (s.tree_warp != (g.key == Entry::Key::TREE_WARP_CLEARING))
        {
            continue;
        }
        std::size_t lines = 0;
        std::size_t size = 0;
        const auto holes = MatchBytes(rom, s.t, b, g.body, externals, &lines, &size);
        std::string why;
        if (holes && size == b.size() && FromHoles(s, g.key, g.value, *holes, &why))
        {
            found.emplace_back(&s, *holes);
        }
        else if (holes && size == b.size())
        {
            unread += (unread.empty() ? "" : "; ") + s.t.name + ": " + why;
        }
        else if (lines >= nearest_lines)
        {
            nearest = &s;
            nearest_lines = lines;
        }
    }
    if (found.size() > 1)
    {
        throw std::runtime_error(StrPrintf("The room actions' entry %zu at %s matches more than one template", index, Hex(g.address).c_str()));
    }
    if (found.size() == 1)
    {
        m.entry = *FromHoles(*found.front().first, g.key, g.value, found.front().second, nullptr);
        m.code.shape = found.front().first->t.name;
        m.code.holes = found.front().second;
        return m;
    }
    // Raw: the body's bytes, kept
    std::string reason = "its code is no template's";
    if (!unread.empty())
    {
        reason = "its code matches templates whose patterns can't hold its values: " + unread;
    }
    else if (nearest && nearest_lines < nearest->t.lines.size())
    {
        reason = "the nearest template, " + nearest->t.name + ", differs at its line " + std::to_string(nearest_lines + 1) + " (" +
                 nearest->t.lines[nearest_lines].text + ")";
    }
    m.entry.key = g.key;
    if (g.key == Entry::Key::TREE_WARP_CLEARING)
    {
        // A tree-warp guard's raw body: the key stays a room's form, NONE, as the code isn't the clearing's
        m.entry.key = Entry::Key::NONE;
    }
    m.entry.room = g.value;
    Raw raw;
    raw.reason = reason;
    raw.bytes = b;
    m.entry.raw = raw;
    return m;
}

RoomActionList Read(const Rom& rom, RomCode* code)
{
    Routines routines(rom);
    const Chain c = WalkChain(rom, routines);
    RoomActionList out;
    RomCode rc;
    rc.chain = c.start;
    rc.done = c.done;
    for (std::size_t i = 0; i < c.guards.size(); ++i)
    {
        const auto m = MatchBody(rom, c, routines, c.guards[i], i);
        if (m.entry.key == Entry::Key::NONE && m.entry.raw)
        {
            // A guard whose body is raw keeps the guard's bytes in the raw too: the YAML has no
            // key for a g_BGM guard that isn't the clearing
            Entry raw = m.entry;
            raw.raw->bytes = RomBytes(rom, c.guards[i].address, c.guards[i].next - c.guards[i].address);
            raw.room = 0;
            out.push_back(raw);
        }
        else
        {
            out.push_back(m.entry);
        }
        rc.entries.push_back(m.code);
        const auto count = m.code.holes.find("_count1");
        const auto list = m.code.holes.find("_list1");
        if (m.entry.key == Entry::Key::TREE_WARP_CLEARING && count != m.code.holes.cend() && list != m.code.holes.cend())
        {
            if (rc.big_tree_count)
            {
                throw std::runtime_error("the room actions have two tree-warp clearings");
            }
            rc.big_tree_count = count->second + 1;
            // lea BigTreeLocations(pc),a5 is the body's first line
            // (RoomData's BIG_TREE_LOCATIONS in the six releases; a ROM built from a changed
            // disassembly has its own address, read here from the code)
            rc.big_tree_list = m.code.body + 2 + static_cast<uint32_t>(static_cast<int16_t>(list->second));
        }
    }
    if (c.rest)
    {
        Entry rest;
        rest.key = Entry::Key::NONE;
        Raw raw;
        raw.reason = StrPrintf("its guard at %s isn't one this library knows (cmpi.w #room,(g_CurrentRoom).l or (g_OriginalRoom).l, "
            "or cmpi.b #track,(g_BGM).l, then bne)", Hex(c.rest->first).c_str());
        raw.bytes = RomBytes(rom, c.rest->first, c.rest->second - c.rest->first);
        rest.raw = raw;
        out.push_back(rest);
        EntryCode ec;
        ec.guard = c.rest->first;
        ec.body = c.rest->first;
        ec.size = c.rest->second - c.rest->first;
        rc.entries.push_back(ec);
    }
    if (code)
    {
        *code = rc;
    }
    return out;
}

// ---------------------------------------------------------------------------------------------
// The disassembly's text

struct SourceLine
{
    int file = 0;             // 0, 1; -1: the gap between the files
    std::string text;         // Without its line end
};

struct CodeLine
{
    std::size_t source = 0;           // Index in the source lines
    std::vector<std::string> labels;  // The labels just before it
    std::size_t labels_from = 0;      // The source line of its first label (or its own)
    AsmLine asm_line;
};

struct ParsedFiles
{
    std::vector<SourceLine> source;
    std::vector<CodeLine> code;
    std::string ends[2] = { "\n", "\n" };   // Each file's line end
    bool final_end[2] = { true, true };     // Whether the file ends with one
};

void SplitLines(const std::string& text, int file, ParsedFiles& p)
{
    std::size_t pos = 0;
    if (text.find("\r\n") != std::string::npos)
    {
        p.ends[file] = "\r\n";
    }
    p.final_end[file] = text.empty() || text.back() == '\n';
    while (pos < text.size())
    {
        std::size_t end = text.find('\n', pos);
        std::string line = text.substr(pos, end == std::string::npos ? std::string::npos : end - pos);
        if (!line.empty() && line.back() == '\r')
        {
            line.pop_back();
        }
        p.source.push_back({ file, line });
        if (end == std::string::npos)
        {
            break;
        }
        pos = end + 1;
    }
}

ParsedFiles Parse(const AsmFiles& files)
{
    static const std::regex label(R"(^([A-Za-z_][A-Za-z0-9_]*):?(\s.*)?$)");
    ParsedFiles p;
    SplitLines(files.first, 0, p);
    p.source.push_back({ -1, "" });
    SplitLines(files.second, 1, p);
    std::vector<std::string> pending;
    std::optional<std::size_t> pending_from;
    for (std::size_t n = 0; n < p.source.size(); ++n)
    {
        if (p.source[n].file < 0)
        {
            CodeLine c;
            c.source = n;
            c.labels = pending;
            c.labels_from = pending_from.value_or(n);
            c.asm_line.mnemonic = "{gap}";
            p.code.push_back(c);
            pending.clear();
            pending_from.reset();
            continue;
        }
        std::string text = StripComment(p.source[n].text);
        while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back())))
        {
            text.pop_back();
        }
        if (Trim(text).empty())
        {
            continue;
        }
        std::string body;
        if (!std::isspace(static_cast<unsigned char>(text.front())))
        {
            std::smatch m;
            if (!std::regex_match(text, m, label))
            {
                continue;
            }
            const std::string rest = m[2].matched ? Trim(m[2].str()) : std::string();
            if (rest == "module" || rest.compare(0, 7, "include") == 0 || rest.compare(0, 6, "incbin") == 0 || rest.compare(0, 3, "equ") == 0)
            {
                continue;
            }
            if (!pending_from)
            {
                pending_from = n;
            }
            pending.push_back(m[1].str());
            if (rest.empty())
            {
                continue;
            }
            body = rest;
        }
        else
        {
            body = Trim(text);
        }
        std::size_t split = 0;
        while (split < body.size() && !std::isspace(static_cast<unsigned char>(body[split])))
        {
            ++split;
        }
        CodeLine c;
        c.source = n;
        c.labels = pending;
        c.labels_from = pending_from.value_or(n);
        c.asm_line.mnemonic = body.substr(0, split);
        std::transform(c.asm_line.mnemonic.begin(), c.asm_line.mnemonic.end(), c.asm_line.mnemonic.begin(),
            [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
        if (c.asm_line.mnemonic == "modend")
        {
            pending.clear();
            pending_from.reset();
            continue;
        }
        c.asm_line.operands = SplitOperands(body.substr(split));
        c.asm_line.label = pending.empty() ? std::string() : pending.back();
        c.asm_line.line = n + 1;
        p.code.push_back(c);
        pending.clear();
        pending_from.reset();
    }
    return p;
}

std::string Where(const ParsedFiles& p, std::size_t source)
{
    // The file's own line number
    std::size_t line = 0;
    for (std::size_t i = 0; i <= source && i < p.source.size(); ++i)
    {
        if (p.source[i].file == p.source[source].file)
        {
            ++line;
        }
    }
    return StrPrintf("%s:%zu", p.source[source].file == 1 ? "customroomactions2.asm" : "customroomactions1.asm", line);
}

struct AsmEntry
{
    Entry entry;
    std::size_t guard = 0;        // Code line of the guard
    std::size_t bne = 0;          // ... its bne
    std::size_t body_begin = 0;   // Code lines of the body: [body_begin, body_end)
    std::size_t body_end = 0;
    const Shape* shape = nullptr; // nullptr: raw
    std::map<std::string, int64_t> holes;
};

struct AsmChain
{
    ParsedFiles p;
    std::size_t head = 0;         // Code line of the first guard
    std::vector<AsmEntry> entries;
    std::size_t sentinel = 0;     // Code line of the nop
    std::optional<int64_t> big_tree_count;
};

std::optional<std::pair<Entry::Key, int64_t>> AsmGuard(const AsmLine& l, const std::map<std::string, std::string>& defines)
{
    if (l.operands.size() != 2 || l.operands[0].empty() || l.operands[0].front() != '#')
    {
        return std::nullopt;
    }
    Entry::Key key;
    if (l.mnemonic == "cmpi.w" && l.operands[1] == "(g_CurrentRoom).l")
    {
        key = Entry::Key::ROOM;
    }
    else if (l.mnemonic == "cmpi.w" && l.operands[1] == "(g_OriginalRoom).l")
    {
        key = Entry::Key::ORIGINAL_ROOM;
    }
    else if (l.mnemonic == "cmpi.b" && l.operands[1] == "(g_BGM).l")
    {
        key = Entry::Key::TREE_WARP_CLEARING;
    }
    else
    {
        return std::nullopt;
    }
    const auto v = AsmValue(l.operands[0].substr(1), defines);
    if (!v)
    {
        return std::nullopt;
    }
    return std::make_pair(key, *v);
}

std::string RawText(const ParsedFiles& p, std::size_t from, std::size_t to)
{
    std::string text;
    for (std::size_t i = from; i < to; ++i)
    {
        if (p.source[i].file < 0)
        {
            text += "{gap}\n";
            continue;
        }
        text += p.source[i].text + "\n";
    }
    return text;
}

AsmChain ReadChain(const AsmFiles& files, const std::map<std::string, std::string>& defines)
{
    AsmChain c;
    c.p = Parse(files);
    const auto& code = c.p.code;
    const auto head = std::find_if(code.cbegin(), code.cend(), [](const CodeLine& l)
        { return std::find(l.labels.cbegin(), l.labels.cend(), "DoCustomRoomActions") != l.labels.cend(); });
    if (head == code.cend())
    {
        throw std::runtime_error("customroomactions1.asm has no DoCustomRoomActions");
    }
    c.head = static_cast<std::size_t>(head - code.cbegin());
    std::size_t i = c.head;
    for (;;)
    {
        if (i >= code.size())
        {
            throw std::runtime_error("the room actions have no nop sentinel");
        }
        const AsmLine& l = code[i].asm_line;
        if (l.mnemonic == "nop")
        {
            c.sentinel = i;
            break;
        }
        const auto guard = AsmGuard(l, defines);
        const bool bne = i + 1 < code.size() && (code[i + 1].asm_line.mnemonic == "bne.s" || code[i + 1].asm_line.mnemonic == "bne.w") &&
                         code[i + 1].asm_line.operands.size() == 1;
        if (!guard || !bne)
        {
            throw std::runtime_error("the room actions' guard at " + Where(c.p, code[i].source) + " isn't one this library knows "
                "(cmpi.w #room,(g_CurrentRoom).l or (g_OriginalRoom).l, or cmpi.b #track,(g_BGM).l, then bne)");
        }
        const std::string next = code[i + 1].asm_line.operands.front();
        std::size_t j = i + 2;
        while (j < code.size() && std::find(code[j].labels.cbegin(), code[j].labels.cend(), next) == code[j].labels.cend())
        {
            ++j;
        }
        if (j >= code.size())
        {
            throw std::runtime_error("the room actions' guard at " + Where(c.p, code[i].source) + " branches to " + next + ", which isn't after it");
        }
        AsmEntry e;
        e.guard = i;
        e.bne = i + 1;
        e.body_begin = i + 2;
        e.body_end = j;
        std::vector<AsmLine> body;
        for (std::size_t k = e.body_begin; k < e.body_end; ++k)
        {
            body.push_back(code[k].asm_line);
        }
        std::vector<std::pair<const Shape*, std::map<std::string, int64_t>>> found;
        const Shape* nearest = nullptr;
        std::size_t nearest_lines = 0;
        std::string unread;
        for (const auto& s : Shapes())
        {
            if (s.tree_warp != (guard->first == Entry::Key::TREE_WARP_CLEARING))
            {
                continue;
            }
            std::size_t lines = 0;
            const auto holes = MatchAsm(s.t, body, defines, Exits(), &lines);
            std::string why;
            if (holes && body.size() == s.t.lines.size() && FromHoles(s, guard->first, guard->second, *holes, &why))
            {
                found.emplace_back(&s, *holes);
            }
            else if (holes && body.size() == s.t.lines.size())
            {
                unread += (unread.empty() ? "" : "; ") + s.t.name + ": " + why;
            }
            else if (lines >= nearest_lines)
            {
                nearest = &s;
                nearest_lines = lines;
            }
        }
        if (found.size() > 1)
        {
            throw std::runtime_error("the room actions' entry at " + Where(c.p, code[i].source) + " matches more than one template");
        }
        if (found.size() == 1)
        {
            e.shape = found.front().first;
            e.holes = found.front().second;
            e.entry = *FromHoles(*e.shape, guard->first, guard->second, e.holes, nullptr);
            const auto count = e.holes.find("_count1");
            if (e.entry.key == Entry::Key::TREE_WARP_CLEARING && count != e.holes.cend())
            {
                c.big_tree_count = count->second + 1;
            }
        }
        else
        {
            std::string reason = "its code is no template's";
            if (!unread.empty())
            {
                reason = "its code matches templates whose patterns can't hold its values: " + unread;
            }
            else if (nearest && nearest_lines < body.size())
            {
                reason = "the nearest template, " + nearest->t.name + ", differs at " + Where(c.p, code[e.body_begin + nearest_lines].source) +
                         " (" + code[e.body_begin + nearest_lines].asm_line.mnemonic + ")";
            }
            e.entry.key = guard->first == Entry::Key::TREE_WARP_CLEARING ? Entry::Key::NONE : guard->first;
            e.entry.room = guard->first == Entry::Key::TREE_WARP_CLEARING ? 0 : guard->second;
            Raw raw;
            raw.reason = reason;
            // The body's text: from the line after the bne to the next guard's first label
            const std::size_t from = e.entry.key == Entry::Key::NONE ? code[i].source : code[i + 1].source + 1;
            raw.text = RawText(c.p, from, code[j].labels_from);
            e.entry.raw = raw;
        }
        c.entries.push_back(e);
        i = j;
    }
    return c;
}

// ---------------------------------------------------------------------------------------------
// Writing the text

// Operand text for a hole's value: a define's name where the value has one (the kinds' prefixes),
// otherwise hex
class AsmNames
{
public:
    explicit AsmNames(const std::map<std::string, std::string>& defines) : defines(defines) {}

    std::string Flag(int64_t v) { return Named("FLAG_", v).value_or(StrPrintf("$%X", static_cast<unsigned>(v))); }
    std::string Room(int64_t v) { return Named("ROOM_", v).value_or(StrPrintf("$%X", static_cast<unsigned>(v))); }
    std::string FlagByte(int64_t v)
    {
        const auto name = Named("FLAGBYTE_", v);
        return "g_Flags+" + name.value_or(StrPrintf("$%X", static_cast<unsigned>(v)));
    }
    // A sprite field's address: SpriteN_Field, keeping the field the text had
    std::string Sprite(int64_t v, const std::string& had)
    {
        const int64_t base = Value("Sprite1_X").value_or(SPRITE1);
        const auto slot = (v - base) / 0x80 + 1;
        const auto field = had.find('_');
        if (had.compare(0, 6, "Sprite") == 0 && field != std::string::npos)
        {
            const std::string name = "Sprite" + std::to_string(slot) + had.substr(field);
            if (Value(name) == v)
            {
                return name;
            }
        }
        // New text: the first slot's field at that offset, in this slot
        if (v >= base)
        {
            for (const auto& [name, text] : defines)
            {
                if (name.compare(0, 8, "Sprite1_") == 0 && Value(name) == base + (v - base) % 0x80)
                {
                    const std::string named = "Sprite" + std::to_string(slot) + name.substr(7);
                    if (Value(named) == v)
                    {
                        return named;
                    }
                }
            }
        }
        return StrPrintf("$%06X", static_cast<unsigned>(v));
    }
    static std::string Hex(int64_t v, char kind)
    {
        return kind == 'w' || kind == 'l' ? StrPrintf("$%04X", static_cast<unsigned>(v)) : StrPrintf("$%02X", static_cast<unsigned>(v));
    }

private:
    const std::map<std::string, std::string>& defines;
    std::map<std::string, std::map<int64_t, std::string>> by_prefix;

    std::optional<int64_t> Value(const std::string& name) const
    {
        if (defines.count(name) == 0)
        {
            return std::nullopt;
        }
        const int64_t v = CodeShape::Evaluate(name, defines);
        return v < 0 ? std::nullopt : std::optional<int64_t>(v);
    }

    std::optional<std::string> Named(const std::string& prefix, int64_t v)
    {
        auto found = by_prefix.find(prefix);
        if (found == by_prefix.end())
        {
            std::map<int64_t, std::string> values;
            for (const auto& [name, text] : defines)
            {
                if (name.compare(0, prefix.size(), prefix) == 0)
                {
                    const int64_t value = CodeShape::Evaluate(name, defines);
                    if (value >= 0)
                    {
                        values.emplace(value, name); // The first name in order: the map's
                    }
                }
            }
            found = by_prefix.emplace(prefix, values).first;
        }
        const auto it = found->second.find(v);
        return it == found->second.cend() ? std::nullopt : std::optional<std::string>(it->second);
    }
};

// A hole's value as operand text in a pattern ("#{k1}", "({e1}).l", "{d1}(a0)")
std::string HoleText(AsmNames& names, const std::string& hole, char kind, int64_t v, const std::string& had)
{
    switch (kind)
    {
    case 'f': return names.Flag(v);
    case 'a': return names.FlagByte(v);
    case 'l': return names.Sprite(v, had);
    }
    // In decimal where the text had it so (moveq #14,d7), and for other data's
    if (IsForeign(hole) || (!had.empty() && had.find_first_not_of("0123456789") == std::string::npos))
    {
        return std::to_string(v);
    }
    return AsmNames::Hex(v, kind);
}

// The operand pattern filled: holes by values, branches by labels
std::string Fill(const std::string& pattern, const std::map<std::string, std::string>& texts)
{
    std::string out;
    std::size_t pos = 0;
    while (pos < pattern.size())
    {
        const std::size_t open = pattern.find('{', pos);
        if (open == std::string::npos)
        {
            out += pattern.substr(pos);
            break;
        }
        const std::size_t close = pattern.find('}', open);
        out += pattern.substr(pos, open - pos);
        std::string name = pattern.substr(open + 1, close - open - 1);
        if (name.size() > 2 && name.compare(name.size() - 2, 2, ":s") == 0)
        {
            name.resize(name.size() - 2);
        }
        const auto it = texts.find(name);
        if (it == texts.cend())
        {
            throw std::logic_error("no text for " + name);
        }
        out += it->second;
        pos = close + 1;
    }
    return out;
}

// The line with its operands replaced, keeping its indentation, mnemonic and comment
std::string ReplaceOperands(const std::string& line, const std::vector<std::string>& operands)
{
    const std::string code = StripComment(line);
    std::size_t i = 0;
    while (i < code.size() && std::isspace(static_cast<unsigned char>(code[i]))) ++i;
    // A label on the line
    if (i == 0)
    {
        while (i < code.size() && !std::isspace(static_cast<unsigned char>(code[i]))) ++i;
        while (i < code.size() && std::isspace(static_cast<unsigned char>(code[i]))) ++i;
    }
    while (i < code.size() && !std::isspace(static_cast<unsigned char>(code[i]))) ++i; // the mnemonic
    std::size_t start = i;
    while (start < code.size() && std::isspace(static_cast<unsigned char>(code[start]))) ++start;
    std::size_t end = code.size();
    while (end > start && std::isspace(static_cast<unsigned char>(code[end - 1]))) --end;
    std::string joined;
    for (std::size_t k = 0; k < operands.size(); ++k)
    {
        joined += (k ? "," : "") + operands[k];
    }
    return line.substr(0, start) + joined + line.substr(end);
}

std::string Mnemonic(const std::string& m)
{
    if (m == "testflag") return "TestFlag";
    if (m == "setflag") return "SetFlag";
    if (m == "clearflag") return "ClearFlag";
    return m;
}

// One entry's lines in the new files
struct Piece
{
    std::vector<SourceLine> lines;
    std::size_t guard_line = 0;               // Index in lines of the guard
    std::size_t bne_line = 0;                 // ... and its bne
    std::vector<std::string> guard_labels;    // The labels the guard has
    std::string bne_target;                   // Where its bne goes now (empty: {next}, to be written)
};

// The source lines of entry k of the chain: from the line after the previous entry's last code
// (the head's label for the first) to its own last code line
std::pair<std::size_t, std::size_t> Span(const AsmChain& c, std::size_t k)
{
    const auto& code = c.p.code;
    const std::size_t from = k == 0 ? code[c.head].labels_from + 1 : code[c.entries[k - 1].body_end - 1].source + 1;
    const std::size_t to = code[c.entries[k].body_end - 1].source + 1;
    // The first entry's: from the guard's first label, or from after the head's label
    if (k == 0)
    {
        std::size_t head_label = code[c.head].labels_from;
        // DoCustomRoomActions is a label line of its own, or the guard's line
        return { std::min(head_label + 1, code[c.head].source), to };
    }
    return { from, to };
}

Piece Existing(const AsmChain& c, std::size_t k)
{
    Piece piece;
    const auto [from, to] = Span(c, k);
    for (std::size_t i = from; i < to; ++i)
    {
        piece.lines.push_back(c.p.source[i]);
    }
    const auto& e = c.entries[k];
    piece.guard_line = c.p.code[e.guard].source - from;
    piece.bne_line = c.p.code[e.bne].source - from;
    piece.guard_labels = c.p.code[e.guard].labels;
    piece.bne_target = c.p.code[e.bne].asm_line.operands.front();
    if (k == 0)
    {
        piece.guard_labels.erase(std::remove(piece.guard_labels.begin(), piece.guard_labels.end(), "DoCustomRoomActions"),
            piece.guard_labels.end());
    }
    return piece;
}

std::string GuardText(const Entry& e, AsmNames& names)
{
    if (e.key == Entry::Key::TREE_WARP_CLEARING)
    {
        return StrPrintf("\t\tcmpi.b\t#$%02X,(g_BGM).l", static_cast<unsigned>(e.tree_warp.music));
    }
    return "\t\tcmpi.w\t#" + names.Room(e.room) + (e.key == Entry::Key::ROOM ? ",(g_CurrentRoom).l" : ",(g_OriginalRoom).l");
}

// A fresh entry's text with shape s's lines
Piece Fresh(const Shape& s, const Entry& e, const std::map<std::string, int64_t>& holes, AsmNames& names, const std::string& prefix, int file)
{
    // As the disassembly's: a blank line, the guard's label (added as the chain is joined), the guard
    Piece piece;
    piece.lines.push_back({ file, "" });
    piece.lines.push_back({ file, GuardText(e, names) });
    piece.lines.push_back({ file, "\t\tbne.w\t{next}" });
    piece.guard_line = 1;
    piece.bne_line = 2;
    std::map<std::string, std::string> texts;
    for (const auto& [hole, kind] : s.t.holes)
    {
        texts[hole] = HoleText(names, hole, kind, holes.at(hole), "");
    }
    for (const auto& line : s.t.lines)
    {
        if (!line.label.empty())
        {
            texts["->" + line.label] = prefix + "_" + line.label;
        }
    }
    texts["->_done"] = DONE_LABEL;
    for (const auto& line : s.t.lines)
    {
        if (!line.label.empty())
        {
            piece.lines.push_back({ file, "" });
            piece.lines.push_back({ file, prefix + "_" + line.label + ":" });
        }
        std::vector<std::string> ops;
        for (const auto& o : line.operands)
        {
            // Routines and calls are written by their names
            std::string op = o;
            for (const auto& token : line.tokens)
            {
                if ((token.type == Token::Type::BRANCH || token.type == Token::Type::CALL) && texts.count("->" + token.name) == 0)
                {
                    texts["->" + token.name] = token.name;
                    texts["call:" + token.name] = token.name;
                }
            }
            ops.push_back(Fill(op, texts));
        }
        std::string text = "\t\t" + Mnemonic(line.mnemonic);
        for (std::size_t k = 0; k < ops.size(); ++k)
        {
            text += (k ? "," : "\t") + ops[k];
        }
        piece.lines.push_back({ file, text });
    }
    return piece;
}

// Entry k's text with new values, in place
Piece Patched(const AsmChain& c, std::size_t k, const Entry& e, const std::map<std::string, int64_t>& holes, AsmNames& names)
{
    Piece piece = Existing(c, k);
    const auto [from, to] = Span(c, k);
    (void)to;
    const AsmEntry& old = c.entries[k];
    const auto& code = c.p.code;
    // The guard
    const bool guard_changed = old.entry.key != e.key || (e.key == Entry::Key::TREE_WARP_CLEARING ? old.entry.tree_warp.music != e.tree_warp.music
                                                                                                     : old.entry.room != e.room);
    if (guard_changed)
    {
        const std::string text = GuardText(e, names);
        const SourceLine& had = piece.lines[piece.guard_line];
        std::vector<std::string> ops = SplitOperands(text.substr(text.rfind('\t') + 1));
        piece.lines[piece.guard_line].text = ReplaceOperands(had.text, ops);
    }
    // The holes
    for (std::size_t i = 0; i < old.shape->t.lines.size(); ++i)
    {
        const Line& want = old.shape->t.lines[i];
        const CodeLine& line = code[old.body_begin + i];
        if (want.gap)
        {
            continue;
        }
        bool changed = false;
        std::vector<std::string> ops = line.asm_line.operands;
        for (std::size_t o = 0; o < want.operands.size(); ++o)
        {
            const std::string& pattern = want.operands[o];
            const std::size_t open = pattern.find('{');
            if (open == std::string::npos || pattern.compare(open + 1, 2, "->") == 0 || pattern.compare(open + 1, 5, "call:") == 0)
            {
                continue;
            }
            const std::size_t close = pattern.find('}', open);
            const std::string hole = pattern.substr(open + 1, close - open - 1);
            const auto now = holes.find(hole);
            const auto was = old.holes.find(hole);
            if (now == holes.cend() || (was != old.holes.cend() && was->second == now->second))
            {
                continue;
            }
            // The text the operand had inside the pattern's prefix and suffix
            const std::string& had = ops[o];
            const std::string inner = had.size() >= open + (pattern.size() - close - 1)
                ? had.substr(open, had.size() - open - (pattern.size() - close - 1)) : had;
            ops[o] = pattern.substr(0, open) + HoleText(names, hole, old.shape->t.holes.at(hole), now->second, inner) + pattern.substr(close + 1);
            changed = true;
        }
        if (changed)
        {
            piece.lines[line.source - from].text = ReplaceOperands(c.p.source[line.source].text, ops);
        }
    }
    return piece;
}

AsmFiles Join(const std::vector<SourceLine>& lines, const ParsedFiles& p)
{
    AsmFiles out;
    std::string* text[2] = { &out.first, &out.second };
    int gaps = 0;
    for (const auto& l : lines)
    {
        if (l.file < 0)
        {
            ++gaps;
            continue;
        }
        const int file = gaps == 0 ? 0 : 1;
        *text[file] += l.text + p.ends[file];
    }
    if (gaps != 1)
    {
        throw std::logic_error("the room actions' text has " + std::to_string(gaps) + " gaps");
    }
    for (int f = 0; f < 2; ++f)
    {
        if (!p.final_end[f] && text[f]->size() >= p.ends[f].size())
        {
            text[f]->resize(text[f]->size() - p.ends[f].size());
        }
    }
    return out;
}

} // namespace

// ---------------------------------------------------------------------------------------------

RoomActionList ReadRom(const Rom& rom, RomCode* code)
{
    return Read(rom, code);
}

std::optional<int64_t> RomBigTreeCount(const Rom& rom)
{
    try
    {
        RomCode code;
        Read(rom, &code);
        return code.big_tree_count;
    }
    catch (const std::exception&)
    {
        return std::nullopt;
    }
}

std::vector<std::pair<uint32_t, std::vector<uint8_t>>> EncodeRom(const Rom& rom, const RoomActionList& list)
{
    RomCode code;
    const RoomActionList current = Read(rom, &code);
    const std::string what = "The room actions can't be written to the ROM: ";
    const std::string instead = " A ROM's code can only take new values: change the chain in a disassembly project or an assets archive "
                                "(a ROM has no room for a larger chain: it is packed between loadroomsprites.asm and roomspriteflags.asm).";
    if (list.size() != current.size())
    {
        throw std::runtime_error(what + StrPrintf("the ROM's chain has %zu entries, and these are %zu.", current.size(), list.size()) + instead);
    }
    std::vector<std::pair<uint32_t, std::vector<uint8_t>>> out;
    for (std::size_t i = 0; i < list.size(); ++i)
    {
        const Entry& e = list[i];
        const Entry& had = current[i];
        const std::string name = Describe(e, i);
        if (e.lua)
        {
            throw std::runtime_error(what + name + " is written in Lua, which only the engine runs. Keep it in an assets archive.");
        }
        if (Canonical(e) == Canonical(had))
        {
            continue;
        }
        const EntryCode& ec = code.entries[i];
        if (e.raw || had.raw || ec.shape.empty())
        {
            throw std::runtime_error(what + name + (had.raw ? " is code this library can't read (raw): it can't take other values."
                                                            : " is raw code, where the ROM has " + Describe(had, i) + ".") + instead);
        }
        const bool tree = e.key == Entry::Key::TREE_WARP_CLEARING;
        if (tree != (had.key == Entry::Key::TREE_WARP_CLEARING))
        {
            throw std::runtime_error(what + name + " is where the ROM has " + Describe(had, i) + "." + instead);
        }
        const Shape& s = *FindShape(ec.shape);
        std::string why;
        const auto holes = SolveHoles(s, e, ec.holes, &why);
        if (!holes)
        {
            throw std::runtime_error(what + name + ": " + why + "." + instead);
        }
        // The guard: its room (and what it tests: g_CurrentRoom or g_OriginalRoom) or music
        if (tree)
        {
            if (e.tree_warp.music != had.tree_warp.music)
            {
                out.push_back({ ec.guard + 3, { static_cast<uint8_t>(e.tree_warp.music) } });
            }
        }
        else
        {
            if (e.room < 0 || e.room > 0xFFFF)
            {
                throw std::runtime_error(what + name + " names a room past 0xFFFF");
            }
            if (e.room != had.room)
            {
                out.push_back({ ec.guard + 2, { static_cast<uint8_t>(e.room >> 8), static_cast<uint8_t>(e.room & 0xFF) } });
            }
            if (e.key != had.key)
            {
                std::vector<uint8_t> ram(4);
                PutBig(ram, 0, e.key == Entry::Key::ROOM ? CURRENT_ROOM : ORIGINAL_ROOM, 4);
                out.push_back({ ec.guard + 4, ram });
            }
        }
        // The holes that change: each hole's bytes (never a foreign hole's: RoomData's)
        Routines routines(rom);
        Externals externals = routines.Make();
        externals.labels = { { "_done", code.done } };
        auto body = RomBytes(rom, ec.body, ec.size);
        std::size_t lines = 0;
        std::vector<HolePlace> places;
        MatchBytes(rom, s.t, body, ec.body, externals, &lines, nullptr, &places);
        std::set<std::string> done;
        for (const auto& place : places)
        {
            if (IsForeign(place.name) || !done.insert(place.name + "@" + std::to_string(place.offset)).second)
            {
                continue;
            }
            const int64_t v = holes->at(place.name);
            if (ec.holes.at(place.name) == v)
            {
                continue;
            }
            Token token;
            token.type = Token::Type::HOLE;
            token.kind = place.kind;
            std::vector<uint8_t> bytes(body.begin() + static_cast<std::ptrdiff_t>(place.offset),
                body.begin() + static_cast<std::ptrdiff_t>(place.offset + token.Size()));
            EncodeHole(place.kind, v, bytes, 0);
            out.push_back({ ec.body + static_cast<uint32_t>(place.offset), bytes });
        }
    }
    // Reading the ROM with the patches gives the list back
    Rom patched(rom);
    for (const auto& [address, bytes] : out)
    {
        patched.write_array(bytes, address);
    }
    const RoomActionList back = Read(patched, nullptr);
    for (std::size_t i = 0; i < list.size(); ++i)
    {
        if (Canonical(back[i]) != Canonical(list[i]))
        {
            throw std::runtime_error(what + Describe(list[i], i) + " would read back as\n" + Canonical(back[i]));
        }
    }
    return out;
}

RoomActionList ReadAsm(const AsmFiles& files, const std::map<std::string, std::string>& defines, std::optional<int64_t>* big_tree_count)
{
    const AsmChain c = ReadChain(files, defines);
    RoomActionList out;
    for (const auto& e : c.entries)
    {
        out.push_back(e.entry);
    }
    if (big_tree_count)
    {
        *big_tree_count = c.big_tree_count;
    }
    return out;
}

AsmFiles WriteAsm(const AsmFiles& files, const RoomActionList& list, const std::map<std::string, std::string>& defines,
    std::optional<int64_t> big_tree_count)
{
    const AsmChain c = ReadChain(files, defines);
    const std::string what = "The room actions can't be written to the disassembly: ";
    bool same = list.size() == c.entries.size() && (!big_tree_count || !c.big_tree_count || *big_tree_count == *c.big_tree_count);
    for (std::size_t i = 0; same && i < list.size(); ++i)
    {
        same = list[i] == c.entries[i].entry;
    }
    if (same)
    {
        return files;
    }
    AsmNames names(defines);
    // The tree-warp clearing holds the gap: one, kept
    const auto trees = std::count_if(list.cbegin(), list.cend(), [](const Entry& e) { return e.key == Entry::Key::TREE_WARP_CLEARING; });
    const auto had_trees = std::count_if(c.entries.cbegin(), c.entries.cend(), [](const AsmEntry& e) { return e.entry.key == Entry::Key::TREE_WARP_CLEARING; });
    if (trees != 1 || had_trees != 1)
    {
        throw std::runtime_error(what + "it must hold one tree_warp_clearing entry, as the disassembly does: the big-tree list "
            "(BigTreeLocations) sits in its code, between customroomactions1.asm and customroomactions2.asm");
    }
    // Pair each entry with the text it keeps: the same entry's (unchanged), or a changed one's of
    // the same key and room, or else the nearest other changed one's, whose template gives it (new
    // values: a room changed, or values and place); otherwise its template's text
    std::vector<std::optional<std::size_t>> pair(list.size());
    std::vector<bool> used(c.entries.size(), false);
    for (std::size_t i = 0; i < list.size(); ++i)
    {
        for (std::size_t k = 0; k < c.entries.size(); ++k)
        {
            if (!used[k] && c.entries[k].entry == list[i])
            {
                pair[i] = k;
                used[k] = true;
                break;
            }
        }
    }
    std::vector<std::optional<std::map<std::string, int64_t>>> solved(list.size());
    const auto try_pair = [&](std::size_t i, std::size_t k)
    {
        const AsmEntry& old = c.entries[k];
        if (used[k] || !old.shape || list[i].raw || list[i].lua)
        {
            return false;
        }
        const auto holes = SolveHoles(*old.shape, list[i], old.holes, nullptr);
        if (!holes)
        {
            return false;
        }
        pair[i] = k;
        used[k] = true;
        solved[i] = holes;
        return true;
    };
    for (std::size_t i = 0; i < list.size(); ++i)
    {
        if (pair[i])
        {
            continue;
        }
        for (std::size_t k = 0; k < c.entries.size() && !pair[i]; ++k)
        {
            const Entry& old = c.entries[k].entry;
            if (old.key == list[i].key && (old.key == Entry::Key::TREE_WARP_CLEARING || old.room == list[i].room))
            {
                try_pair(i, k);
            }
        }
    }
    for (std::size_t i = 0; i < list.size(); ++i)
    {
        std::vector<std::size_t> nearest;
        for (std::size_t k = 0; k < c.entries.size(); ++k)
        {
            nearest.push_back(k);
        }
        const auto distance = [i](std::size_t k) { return k > i ? k - i : i - k; };
        std::stable_sort(nearest.begin(), nearest.end(), [&](std::size_t a, std::size_t b) { return distance(a) < distance(b); });
        for (const std::size_t k : nearest)
        {
            if (pair[i] || try_pair(i, k))
            {
                break;
            }
        }
    }
    // The pieces, in the new order
    std::vector<Piece> pieces;
    std::set<std::string> labels;
    for (const auto& line : c.p.code)
    {
        labels.insert(line.labels.begin(), line.labels.end());
    }
    int fresh = 0;
    const auto unique = [&](const std::string& base)
    {
        std::string name;
        do
        {
            name = base + std::to_string(fresh++);
        } while (labels.count(name) > 0);
        labels.insert(name);
        return name;
    };
    for (std::size_t i = 0; i < list.size(); ++i)
    {
        const Entry& e = list[i];
        const std::string name = Describe(e, i);
        if (e.lua)
        {
            throw std::runtime_error(what + name + " is written in Lua, which only the engine runs. Keep it in an assets archive.");
        }
        if (pair[i] && !solved[i])
        {
            pieces.push_back(Existing(c, *pair[i]));
            // A tree-warp clearing's count of big-tree rooms: RoomData's
            const AsmEntry& old = c.entries[*pair[i]];
            if (big_tree_count && old.shape && old.holes.count("_count1") > 0 && old.holes.at("_count1") != *big_tree_count - 1)
            {
                auto holes = old.holes;
                holes["_count1"] = *big_tree_count - 1;
                Piece patched = Patched(c, *pair[i], e, holes, names);
                // The count isn't a value Patched compares: write it
                const auto [from, to] = Span(c, *pair[i]);
                (void)to;
                for (std::size_t l = 0; l < old.shape->t.lines.size(); ++l)
                {
                    const Line& want = old.shape->t.lines[l];
                    if (!want.operands.empty() && want.operands[0] == "#{_count1}")
                    {
                        const CodeLine& line = c.p.code[old.body_begin + l];
                        auto ops = line.asm_line.operands;
                        ops[0] = "#" + std::to_string(*big_tree_count - 1);
                        patched.lines[line.source - from].text = ReplaceOperands(c.p.source[line.source].text, ops);
                    }
                }
                pieces.back() = patched;
            }
            continue;
        }
        if (pair[i])
        {
            auto holes = *solved[i];
            if (big_tree_count && holes.count("_count1") > 0)
            {
                holes["_count1"] = *big_tree_count - 1;
            }
            pieces.push_back(Patched(c, *pair[i], e, holes, names));
            continue;
        }
        if (e.raw)
        {
            if (!e.raw->text)
            {
                throw std::runtime_error(what + name + " is a ROM's raw code (its bytes): disassemble it first");
            }
            if (e.key == Entry::Key::NONE || e.key == Entry::Key::TREE_WARP_CLEARING)
            {
                throw std::runtime_error(what + name + " is raw code whose guard this library can't write");
            }
            Piece piece;
            piece.lines.push_back({ 0, "" });
            piece.lines.push_back({ 0, GuardText(e, names) });
            piece.lines.push_back({ 0, "\t\tbne.w\t{next}" });
            piece.guard_line = 1;
            piece.bne_line = 2;
            std::string text = *e.raw->text;
            std::size_t pos = 0;
            while (pos < text.size())
            {
                const std::size_t end = text.find('\n', pos);
                piece.lines.push_back({ 0, text.substr(pos, end == std::string::npos ? std::string::npos : end - pos) });
                if (end == std::string::npos) break;
                pos = end + 1;
            }
            pieces.push_back(piece);
            continue;
        }
        if (e.key == Entry::Key::TREE_WARP_CLEARING)
        {
            throw std::runtime_error(what + name + " is a new tree_warp_clearing: the disassembly's is kept, with new values only");
        }
        // A new entry: the template that gives it (the preferred one if more than one does)
        const Shape* chosen = nullptr;
        std::map<std::string, int64_t> holes;
        std::string why;
        for (const auto& s : Shapes())
        {
            std::string fail;
            const auto h = SolveHoles(s, e, {}, &fail);
            if (!h)
            {
                continue;
            }
            if (!chosen || (s.preferred && !chosen->preferred))
            {
                chosen = &s;
                holes = *h;
            }
        }
        if (!chosen)
        {
            throw std::runtime_error(what + name + " is code no template gives: it can only be kept in an assets archive, which "
                "the engine runs");
        }
        pieces.push_back(Fresh(*chosen, e, holes, names, unique("_RoomAction"), 0));
    }
    // The labels: each guard is the previous bne's target
    std::vector<std::string> targets(pieces.size());
    for (std::size_t i = 1; i < pieces.size(); ++i)
    {
        auto& piece = pieces[i];
        if (!piece.guard_labels.empty())
        {
            targets[i] = piece.guard_labels.back();
            continue;
        }
        const std::string label = unique("_Next_");
        piece.lines.insert(piece.lines.begin() + static_cast<std::ptrdiff_t>(piece.guard_line), { piece.lines[piece.guard_line].file, label + ":" });
        ++piece.guard_line;
        ++piece.bne_line;
        piece.guard_labels.push_back(label);
        targets[i] = label;
    }
    // The sentinel's label
    const auto& sentinel = c.p.code[c.sentinel];
    if (sentinel.labels.empty())
    {
        throw std::runtime_error(what + "the nop sentinel has no label");
    }
    const std::string tail_label = sentinel.labels.back();
    for (std::size_t i = 0; i < pieces.size(); ++i)
    {
        auto& piece = pieces[i];
        const std::string next = i + 1 < pieces.size() ? targets[i + 1] : tail_label;
        std::string& bne = piece.lines[piece.bne_line].text;
        if (bne.find("{next}") != std::string::npos)
        {
            bne.replace(bne.find("{next}"), 6, next);
            continue;
        }
        if (piece.bne_target != next)
        {
            bne = ReplaceOperands(bne, { next });
        }
    }
    // The first entry's guard needs no label; a piece that moved there keeps its own
    // Assemble: the header, the pieces, the tail
    std::vector<SourceLine> lines;
    const auto [first_from, first_to] = Span(c, 0);
    (void)first_to;
    for (std::size_t i = 0; i < first_from; ++i)
    {
        lines.push_back(c.p.source[i]);
    }
    int file = 0;
    for (auto& piece : pieces)
    {
        for (auto& l : piece.lines)
        {
            if (l.file >= 0)
            {
                // A piece written after the gap is in the second file
                l.file = file;
            }
            else
            {
                file = 1;
            }
            lines.push_back(l);
        }
    }
    const std::size_t tail_from = c.p.code[c.entries.back().body_end - 1].source + 1;
    for (std::size_t i = tail_from; i < c.p.source.size(); ++i)
    {
        lines.push_back(c.p.source[i]);
    }
    AsmFiles out = Join(lines, c.p);
    // What was written reads back as the list
    const RoomActionList back = ReadAsm(out, defines);
    if (back.size() != list.size())
    {
        throw std::logic_error("the room actions' written text reads back as another number of entries");
    }
    for (std::size_t i = 0; i < list.size(); ++i)
    {
        if (!(back[i] == list[i]) && Canonical(back[i]) != Canonical(list[i]))
        {
            throw std::runtime_error(what + Describe(list[i], i) + " would read back as\n" + Canonical(back[i]));
        }
    }
    return out;
}

std::vector<std::string> GetTemplateNames()
{
    std::vector<std::string> names;
    for (const auto& s : Shapes())
    {
        names.push_back(s.t.name);
    }
    return names;
}

} // namespace RoomActions
} // namespace Landstalker
