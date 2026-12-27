#include <landstalker/items/ItemUseCode.h>
#include <landstalker/main/Rom.h>
#include <landstalker/misc/Utils.h>

#include "../behaviours/CodeTemplates.h"
#include "../main/CodeShape.h"

#include <yaml-cpp/yaml.h>

#include <algorithm>
#include <cctype>
#include <regex>
#include <set>
#include <sstream>
#include <stdexcept>

namespace Landstalker {
namespace ItemUse {

namespace {

using namespace CodeTemplates;

// ---------------------------------------------------------------------------------------------
// The templates, as tools/gen_item_use_templates.py writes them

const std::vector<RawTemplate>& RawFixed()
{
    static const std::vector<RawTemplate> templates = {
#define ITEM_USE_FIXED
#include "ItemUseTemplates.inc"
#undef ITEM_USE_FIXED
    };
    return templates;
}

const std::vector<RawTemplate>& RawHandlers()
{
    static const std::vector<RawTemplate> templates = {
#include "ItemUseTemplates.inc"
    };
    return templates;
}

struct Shape
{
    Template t;
    Context context = Context::PRE;
};

const std::vector<Shape>& Shapes()
{
    static const std::vector<Shape> shapes = []
    {
        std::vector<Shape> out;
        for (const auto& raw : RawHandlers())
        {
            Shape s;
            s.t = Build(raw);
            s.context = s.t.name.compare(0, 4, "Post") == 0 ? Context::POST : Context::PRE;
            out.push_back(s);
        }
        return out;
    }();
    return shapes;
}

const Shape& FindShape(const std::string& name)
{
    for (const auto& s : Shapes())
    {
        if (s.t.name == name)
        {
            return s;
        }
    }
    throw std::logic_error("no item-use template " + name);
}

const Template& Fixed(const std::string& name)
{
    static const std::vector<Template> fixed = []
    {
        std::vector<Template> out;
        for (const auto& raw : RawFixed())
        {
            out.push_back(Build(raw));
        }
        return out;
    }();
    for (const auto& t : fixed)
    {
        if (t.name == name)
        {
            return t;
        }
    }
    throw std::logic_error("no item-use routine template " + name);
}

// The module's routines that handlers branch to, by the name the templates give them: the fixed
// template that is their code, and where in it they start
struct ModuleRoutine
{
    const char* name;
    const char* fixed;
    uint32_t offset;
};
constexpr ModuleRoutine MODULE_ROUTINES[] = {
    { "ConsumeItem", "ConsumeItem", 0 },
    { "EkeEkeHealthRecover", "EkeEkeHealthRecover", 0 },
    { "CheckIfRoomIsLit", "CheckIfRoomIsLit", 0 },
    { "CheckForLifestock", "CheckForLifestock", 0 },
    { "PrintNothingHappenedString", "PrintNothingHappenedString", 0 },
    { "ReturnSuccessAndEnablePostUse", "ReturnSuccessAndEnablePostUse", 0 },
    { "ReturnSuccess", "ReturnSuccessAndEnablePostUse", 8 },   // after bset #7,(g_ItemBeingUsed).l
    { "ReturnFailure", "ReturnSuccessAndEnablePostUse", 14 },  // after ori #1,ccr; rts
};

const ModuleRoutine* FindModuleRoutine(const std::string& name)
{
    for (const auto& r : MODULE_ROUTINES)
    {
        if (name == r.name)
        {
            return &r;
        }
    }
    return nullptr;
}

// The holes' places in a template's first line's operands: the line index for each label
std::optional<std::size_t> LabelOffset(const Template& t, const std::string& label)
{
    std::size_t offset = 0;
    for (const auto& line : t.lines)
    {
        if (line.label == label)
        {
            return offset;
        }
        offset += line.size;
    }
    return std::nullopt;
}

std::string ItemName(int64_t id)
{
    return StrPrintf("Item%03d", static_cast<int>(id));
}

// ---------------------------------------------------------------------------------------------
// Passes from holes, and holes from passes

// The rooms as the patterns write them: Room<n>, decimal
const RoomNames& PlainRooms()
{
    static const RoomNames rooms = []
    {
        RoomNames r;
        r.name = [](int64_t n) -> std::optional<std::string> { return "Room" + std::to_string(n); };
        r.index = [](const std::string& s) -> std::optional<int64_t>
        {
            static const std::regex re(R"(^Room([0-9]+)$)");
            std::smatch m;
            if (!std::regex_match(s, m, re))
            {
                return std::nullopt;
            }
            return std::stoll(m[1].str());
        };
        return r;
    }();
    return rooms;
}

const Names& PlainNames()
{
    static const Names names = []
    {
        Names n;
        n.rooms = PlainRooms();
        return n;
    }();
    return names;
}

// A status set as the patterns write it: {status: [1, 2]} for {status: {confusion: false,
// paralysis: false}} (a pattern can't hold a key)
std::string StatusToList(const std::string& text)
{
    static const std::regex set(R"(status: \{((?:(?:poison|confusion|paralysis|curse|no_heal): false(?:, )?)+)\})");
    std::string out;
    std::size_t last = 0;
    for (auto it = std::sregex_iterator(text.begin(), text.end(), set); it != std::sregex_iterator(); ++it)
    {
        out += text.substr(last, static_cast<std::size_t>(it->position()) - last);
        last = static_cast<std::size_t>(it->position() + it->length());
        std::string list;
        static const std::regex name(R"(([a-z_]+): false)");
        const std::string inner = (*it)[1].str();
        for (auto n = std::sregex_iterator(inner.begin(), inner.end(), name); n != std::sregex_iterator(); ++n)
        {
            const auto bit = FindStatus((*n)[1].str());
            list += (list.empty() ? "" : ", ") + std::to_string(bit.value_or(-1));
        }
        out += "status: [" + list + "]";
    }
    return out + text.substr(last);
}

std::string ListToStatus(const std::string& text)
{
    static const std::regex set(R"(status: \[([0-9, ]*)\])");
    std::string out;
    std::size_t last = 0;
    for (auto it = std::sregex_iterator(text.begin(), text.end(), set); it != std::sregex_iterator(); ++it)
    {
        out += text.substr(last, static_cast<std::size_t>(it->position()) - last);
        last = static_cast<std::size_t>(it->position() + it->length());
        std::string names;
        std::stringstream list((*it)[1].str());
        std::string item;
        while (std::getline(list, item, ','))
        {
            const int bit = std::stoi(Trim(item));
            names += (names.empty() ? "" : ", ") + std::string(bit >= 0 && bit < 5 ? STATUS_NAMES[bit] : "unknown_status") + ": false";
        }
        out += "status: {" + names + "}";
    }
    return out + text.substr(last);
}

std::string Canonical(const Pass& p)
{
    return PassToYaml(NormalisePass(p), PlainNames());
}

YAML::Node CanonicalNode(const Pass& p)
{
    return YAML::Load(StatusToList(Canonical(p)));
}

// The pass a template gives for these holes, or nullopt with why set
std::optional<Pass> FromHoles(const Shape& s, const std::map<std::string, int64_t>& holes, std::string* why)
{
    const auto refuse = [&](const std::string& message) -> std::optional<Pass>
    {
        if (why) *why = message;
        return std::nullopt;
    };
    const Template& t = s.t;
    Env env;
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
        env[hole] = CodeTemplates::Value::Int(it->second);
    }
    for (const auto& [var, expr] : t.read)
    {
        env[var] = Eval(expr, env);
    }
    for (const auto& [hole, expr] : t.write)
    {
        const CodeTemplates::Value v = Eval(expr, env);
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
    try
    {
        return PassFromYaml(ListToStatus(Instantiate(t.pattern, env)), s.context, PlainRooms(), "the template " + t.name);
    }
    catch (const std::exception& e)
    {
        return refuse(e.what());
    }
}

// The holes that make shape s's code hold pass p (the foreign holes are the code's: kept), or
// nullopt with why set
std::optional<std::map<std::string, int64_t>> SolveHoles(const Shape& s, const Pass& p, const std::map<std::string, int64_t>& current,
    std::string* why)
{
    const Template& t = s.t;
    const auto refuse = [&](const std::string& message) -> std::optional<std::map<std::string, int64_t>>
    {
        if (why) *why = message;
        return std::nullopt;
    };
    if (p.lua)
    {
        return refuse("it is Lua, which only the engine runs (the code can't hold it)");
    }
    if (p.raw)
    {
        return refuse("it is Raw code, which can't be written over the code read by shape");
    }
    const YAML::Node pattern = YAML::Load(t.pattern);
    const YAML::Node have = CanonicalNode(p);
    Env vars;
    std::string bind_why;
    if (!Bind(pattern, have, vars, "", bind_why))
    {
        return refuse("its code (" + t.name + ") holds\n" + ListToStatus(t.pattern) + "while it is different: " + bind_why);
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
        CodeTemplates::Value v;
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
            return refuse("its code (" + t.name + ") holds\n" + ListToStatus(t.pattern) + "while it has no value for " + hole);
        }
        holes[hole] = v.n;
        env[hole] = v;
    }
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
    const auto back = FromHoles(s, holes, &fail);
    if (!back)
    {
        return refuse("its code (" + t.name + ") " + fail);
    }
    if (Canonical(*back) != Canonical(p))
    {
        return refuse("its code (" + t.name + ") would hold\n" + Canonical(*back) + "instead");
    }
    return holes;
}

// ---------------------------------------------------------------------------------------------
// What was read, from either source

struct Instance
{
    std::string shape;                     // A handler's template, or a fixed one's name
    bool handler = false;
    std::map<std::string, int64_t> holes;
    // ROM
    uint32_t address = 0;
    std::size_t size = 0;
    // Disassembly: the file and its code lines, one per template line
    std::string file;
    std::vector<AsmLine> code;
};

struct Model
{
    ItemUseData data;
    std::map<std::string, Instance> instances; // "Pre000", "Post032", or a fixed template's name
};

const Template& TemplateOf(const Instance& i)
{
    return i.handler ? FindShape(i.shape).t : Fixed(i.shape);
}

// The module's values from the fixed routines' holes (both sources)
void ModuleFromFixed(Model& m)
{
    const auto holes = [&](const std::string& name) -> const std::map<std::string, int64_t>&
    {
        return m.instances.at(name).holes;
    };
    Module& mod = m.data.module;
    mod.nothing_happened = holes("PrintNothingHappenedString").at("s1");
    // ekeeke_heal: lsr.w #1 is fixed code; the minimum is written twice
    {
        const auto& h = holes("EkeEkeHealthRecover");
        if (h.at("least1") != h.at("least2"))
        {
            throw std::runtime_error(StrPrintf("EkeEkeHealthRecover compares with $%04llX but writes $%04llX: the archive can't hold "
                "two minimums", static_cast<unsigned long long>(h.at("least1")), static_cast<unsigned long long>(h.at("least2"))));
        }
        Step s;
        s.kind = Step::Kind::HEALTH_ADD;
        s.operand.kind = Value::Kind::MAX_HEALTH;
        s.operand.number = 1;
        s.operand.at_least = h.at("least1");
        mod.helpers["ekeeke_heal"].steps = { s };
    }
    {
        const auto& h = holes("CheckForLifestock");
        if (h.at("item1") != h.at("item2"))
        {
            throw std::runtime_error("CheckForLifestock looks for two items (the item sprite's and the chest's): the archive can't hold that");
        }
        auto& t = mod.tests["life_stock_nearby"];
        t.values["Item"] = h.at("item1");
        t.values["Slots"] = h.at("slots1") + 1;
        t.values["Sound"] = h.at("snd1");
    }
    mod.tests["lantern"];
    {
        const auto& sel = holes("MenuSelect");
        const auto& txt = holes("MenuTexts");
        if (txt.at("cap1") != txt.at("n2"))
        {
            throw std::runtime_error("_printExploredPercent caps the percentage at one value and writes another: the archive can't hold that");
        }
        MenuText oracle;
        oracle.item = sel.at("item1");
        ExploredPercent e;
        e.string = txt.at("w2");
        e.flags = txt.at("w1") + 1;
        e.start = txt.at("n1");
        e.scale = txt.at("scale1");
        e.divisor = txt.at("div1");
        e.cap = txt.at("cap1");
        oracle.explored = e;
        MenuText ribbon;
        ribbon.item = sel.at("item2");
        ribbon.string = txt.at("w3");
        MenuText book;
        book.item = sel.at("item3");
        book.string = txt.at("w4");
        mod.menu_text = { oracle, ribbon, book };
    }
}

// The holes of the fixed routines for module mod, from the current ones (refusing a change of
// what the code can't change)
std::map<std::string, std::map<std::string, int64_t>> FixedHoles(const Model& m, const Module& mod)
{
    const Module& old = m.data.module;
    std::map<std::string, std::map<std::string, int64_t>> out;
    const auto refuse = [](const std::string& what) { throw std::runtime_error(std::string(MODULE_FILE) + ": " + what); };
    const auto range = [&](const std::string& what, int64_t v, int64_t lo, int64_t hi)
    {
        if (v < lo || v > hi)
        {
            refuse(StrPrintf("%s is %lld: the code holds %lld-%lld", what.c_str(), static_cast<long long>(v), static_cast<long long>(lo),
                static_cast<long long>(hi)));
        }
    };
    // The places: the code is read by shape, its layout kept
    if (mod.order_pre != old.order_pre || mod.order_post != old.order_post)
    {
        refuse("Order changed: the tables' order is the code's (write it in the disassembly)");
    }
    if (mod.unreachable != old.unreachable)
    {
        refuse("Unreachable changed: it is the code's, kept where it is");
    }
    if (mod.helpers.size() != old.helpers.size() || mod.tests.size() != old.tests.size())
    {
        refuse("Helpers and Tests must be the code's (ekeeke_heal; lantern, life_stock_nearby)");
    }
    for (const auto& [name, h] : mod.helpers)
    {
        const auto it = old.helpers.find(name);
        if (it == old.helpers.cend() || it->second.file != h.file || it->second.after != h.after)
        {
            refuse("Helpers." + name + " isn't the code's helper at its place (File, After)");
        }
    }
    for (const auto& [name, t] : mod.tests)
    {
        const auto it = old.tests.find(name);
        if (it == old.tests.cend() || it->second.file != t.file || it->second.after != t.after)
        {
            refuse("Tests." + name + " isn't the code's test at its place (File, After)");
        }
    }
    // The values
    range("NothingHappened", mod.nothing_happened, 0, 0xFFFF);
    out["PrintNothingHappenedString"] = m.instances.at("PrintNothingHappenedString").holes;
    out["PrintNothingHappenedString"]["s1"] = mod.nothing_happened;
    {
        const auto& steps = mod.helpers.at("ekeeke_heal").steps;
        if (steps.size() != 1 || steps[0].kind != Step::Kind::HEALTH_ADD || steps[0].operand.kind != Value::Kind::MAX_HEALTH ||
            steps[0].operand.number != 1)
        {
            refuse("Helpers.ekeeke_heal: its code holds health: {add: {max_health: {shift: 1}, at_least: n}}: only the minimum can change");
        }
        range("Helpers.ekeeke_heal's at_least", steps[0].operand.at_least, 0, 0xFFFF);
        auto h = m.instances.at("EkeEkeHealthRecover").holes;
        h["least1"] = h["least2"] = steps[0].operand.at_least;
        out["EkeEkeHealthRecover"] = h;
    }
    {
        const auto& v = mod.tests.at("life_stock_nearby").values;
        const auto get = [&](const char* key)
        {
            const auto it = v.find(key);
            if (it == v.cend())
            {
                refuse(std::string("Tests.life_stock_nearby has no ") + key);
            }
            return it->second;
        };
        range("Tests.life_stock_nearby.Item", get("Item"), 0, 0xFF);
        range("Tests.life_stock_nearby.Slots", get("Slots"), 1, 128);
        range("Tests.life_stock_nearby.Sound", get("Sound"), 0, 0xFFFF);
        auto h = m.instances.at("CheckForLifestock").holes;
        h["item1"] = h["item2"] = get("Item");
        h["slots1"] = get("Slots") - 1;
        h["snd1"] = get("Sound");
        out["CheckForLifestock"] = h;
    }
    {
        const auto& mt = mod.menu_text;
        if (mt.size() != 3 || !mt[0].explored || mt[1].explored || mt[2].explored)
        {
            refuse("MenuText: its code holds three texts, the first the explored percentage: only their values can change");
        }
        auto sel = m.instances.at("MenuSelect").holes;
        auto txt = m.instances.at("MenuTexts").holes;
        for (int i = 0; i < 3; ++i)
        {
            range(StrPrintf("MenuText[%d].Item", i), mt[i].item, 0, 0xFF);
            sel[StrPrintf("item%d", i + 1)] = mt[i].item;
        }
        const auto& e = *mt[0].explored;
        range("MenuText[0].ExploredPercent.String", e.string, 0, 0xFFFF);
        range("MenuText[0].ExploredPercent.Flags", e.flags, 1, 0x10000);
        range("MenuText[0].ExploredPercent.Start", e.start, 0, 127);
        range("MenuText[0].ExploredPercent.Scale", e.scale, 0, 0xFFFF);
        range("MenuText[0].ExploredPercent.Divisor", e.divisor, 1, 0xFFFF);
        range("MenuText[0].ExploredPercent.Cap (moveq)", e.cap, 0, 127);
        range("MenuText[1].String", mt[1].string, 0, 0xFFFF);
        range("MenuText[2].String", mt[2].string, 0, 0xFFFF);
        txt["w2"] = e.string;
        txt["w1"] = e.flags - 1;
        txt["n1"] = e.start;
        txt["scale1"] = e.scale;
        txt["div1"] = e.divisor;
        txt["cap1"] = txt["n2"] = e.cap;
        txt["w3"] = mt[1].string;
        txt["w4"] = mt[2].string;
        out["MenuSelect"] = sel;
        out["MenuTexts"] = txt;
    }
    return out;
}

// The new holes of every instance for data (only the changed ones), refusing what the code can't
// hold
std::map<std::string, std::map<std::string, int64_t>> Plan(const Model& m, const ItemUseData& data)
{
    std::map<std::string, std::map<std::string, int64_t>> plan;
    // The handlers: the same items, the same passes
    std::set<int64_t> ids, old_ids;
    for (const auto& [id, e] : data.entries) ids.insert(id);
    for (const auto& [id, e] : m.data.entries) old_ids.insert(id);
    for (const auto id : ids)
    {
        if (old_ids.count(id) == 0)
        {
            throw std::runtime_error(ItemName(id) + ": a new handler can't be written into the code read by shape (the tables and "
                "handlers are code: add it in the disassembly)");
        }
    }
    for (const auto id : old_ids)
    {
        if (ids.count(id) == 0)
        {
            throw std::runtime_error(ItemName(id) + ": its handler is gone, which the code read by shape can't do (remove it in the "
                "disassembly)");
        }
    }
    for (const auto& [id, e] : data.entries)
    {
        const Entry& old = m.data.entries.at(id);
        for (const bool post : { false, true })
        {
            const auto& now = post ? e.post : e.pre;
            const auto& was = post ? old.post : old.pre;
            const std::string key = StrPrintf("%s%03d", post ? "Post" : "Pre", static_cast<int>(id));
            if (now.has_value() != was.has_value())
            {
                throw std::runtime_error(ItemName(id) + StrPrintf(": %s %s, which the code read by shape can't do", post ? "Post" : "Pre",
                    now ? "was added" : "was removed"));
            }
            if (!now || *now == *was)
            {
                continue;
            }
            const Instance& inst = m.instances.at(key);
            std::string why;
            const auto holes = SolveHoles(FindShape(inst.shape), *now, inst.holes, &why);
            if (!holes)
            {
                throw std::runtime_error(ItemName(id) + StrPrintf(": %s: ", post ? "Post" : "Pre") + why);
            }
            if (*holes != inst.holes)
            {
                plan[key] = *holes;
            }
        }
    }
    for (const auto& [name, holes] : FixedHoles(m, data.module))
    {
        if (holes != m.instances.at(name).holes)
        {
            plan[name] = holes;
        }
    }
    return plan;
}

// ---------------------------------------------------------------------------------------------
// The ROM

// Whether the code at address is the routine name: a module routine's template, or the one
// address every caller gives an outside routine. A match records into a trial set, kept once the
// whole template matched.
class Routines
{
public:
    explicit Routines(const Rom& rom) : rom(rom) {}

    bool Is(const std::string& name, uint32_t address)
    {
        if (const auto* r = FindModuleRoutine(name))
        {
            if (address < r->offset)
            {
                return false;
            }
            const uint32_t start = address - r->offset;
            if (!MatchFixed(r->fixed, start))
            {
                return false;
            }
        }
        const auto known = committed.find(name);
        if (known != committed.cend())
        {
            return known->second == address;
        }
        const auto [it, inserted] = trial.emplace(name, address);
        return inserted || it->second == address;
    }

    // The fixed routine's holes at address, if its code is there (cached)
    std::optional<std::map<std::string, int64_t>> MatchFixed(const std::string& name, uint32_t address)
    {
        const auto key = std::make_pair(name, address);
        const auto known = fixed.find(key);
        if (known != fixed.cend())
        {
            return known->second;
        }
        fixed[key] = std::nullopt; // A routine that branches to itself
        const Template& t = Fixed(name);
        std::optional<std::map<std::string, int64_t>> holes;
        if (address + t.size <= rom.size())
        {
            const auto b = RomBytes(rom, address, t.size);
            std::size_t lines = 0;
            Routines inner(rom);
            inner.committed = committed;
            holes = MatchBytes(rom, t, b, address, inner.Make(), &lines);
            if (holes && lines == t.lines.size())
            {
                inner.Commit();
                for (const auto& [n, a] : inner.committed)
                {
                    committed.emplace(n, a);
                }
                for (const auto& [n, at] : inner.fixed_at)
                {
                    fixed_at[n].insert(at.cbegin(), at.cend());
                }
            }
            else
            {
                holes.reset();
            }
        }
        fixed[key] = holes;
        if (holes)
        {
            fixed_at[name].insert(address);
        }
        return holes;
    }

    CodeTemplates::Externals Make()
    {
        CodeTemplates::Externals e;
        e.routine = [this](const std::string& name, uint32_t address) { return Is(name, address); };
        return e;
    }

    void Begin() { trial.clear(); }
    void Commit()
    {
        for (const auto& [n, a] : trial)
        {
            committed.emplace(n, a);
        }
        trial.clear();
    }

    std::map<std::string, uint32_t> committed;
    std::map<std::string, std::set<uint32_t>> fixed_at;

private:
    const Rom& rom;
    std::map<std::string, uint32_t> trial;
    std::map<std::pair<std::string, uint32_t>, std::optional<std::map<std::string, int64_t>>> fixed;
};

std::vector<uint32_t> FindBytes(const std::vector<uint8_t>& all, const std::vector<uint8_t>& want)
{
    std::vector<uint32_t> found;
    for (std::size_t i = 0; i + want.size() <= all.size(); i += 2)
    {
        if (std::equal(want.cbegin(), want.cend(), all.cbegin() + static_cast<std::ptrdiff_t>(i)))
        {
            found.push_back(static_cast<uint32_t>(i));
        }
    }
    return found;
}

uint32_t PcRelative(uint32_t extension, int64_t disp)
{
    return static_cast<uint32_t>(static_cast<int64_t>(extension) + static_cast<int16_t>(static_cast<uint16_t>(disp)));
}

// The one place a fixed routine's bytes (an anchor) are
uint32_t FindFixed(const Rom& rom, Routines& routines, const std::vector<uint8_t>& all, const std::vector<uint8_t>& anchor,
    int32_t back, const std::string& name)
{
    std::vector<uint32_t> found;
    for (const auto at : FindBytes(all, anchor))
    {
        if (static_cast<int64_t>(at) - back < 0)
        {
            continue;
        }
        const uint32_t start = at - static_cast<uint32_t>(back);
        if (routines.MatchFixed(name, start))
        {
            found.push_back(start);
        }
    }
    (void)rom;
    if (found.size() != 1)
    {
        throw std::runtime_error(StrPrintf("%s's code is in the ROM %zu times, not once: this isn't a ROM this library knows", name.c_str(),
            found.size()));
    }
    return found.front();
}

Model ReadRomModel(const Rom& rom, RomCode* code)
{
    Model m;
    Routines routines(rom);
    const auto all = RomBytes(rom, 0, rom.size());
    const auto fixed_instance = [&](const std::string& name, uint32_t address)
    {
        const auto holes = routines.MatchFixed(name, address);
        if (!holes)
        {
            throw std::runtime_error(name + " at " + Hex(address) + " isn't the code this library knows");
        }
        Instance i;
        i.shape = name;
        i.address = address;
        i.size = Fixed(name).size;
        i.holes = *holes;
        m.instances[name] = i;
        return *holes;
    };
    const uint32_t use_item = FindFixed(rom, routines, all, { 0x13, 0xC0, 0x00, 0xFF, 0x11, 0x52, 0x41, 0xFA }, 0, "UseItem");
    const uint32_t run_post = FindFixed(rom, routines, all, { 0x10, 0x39, 0x00, 0xFF, 0x11, 0x52, 0x41, 0xFA }, 0, "RunItemPostUse");
    const uint32_t pre_table = PcRelative(use_item + 8, fixed_instance("UseItem", use_item).at("_pre"));
    const uint32_t post_table = PcRelative(run_post + 8, fixed_instance("RunItemPostUse", run_post).at("_post"));
    // The tables
    const auto walk = [&](uint32_t table, bool post)
    {
        std::vector<std::pair<int64_t, uint32_t>> out;
        std::set<int64_t> seen;
        for (uint32_t at = table;; at += 6)
        {
            const auto b = RomBytes(rom, at, 6);
            if (b[4] == 0xFF)
            {
                break;
            }
            if (Big(b, 0, 2) != 0x6000 || b[5] != 0xFF || (post && (b[4] & 0x80) == 0) || (!post && (b[4] & 0x80) != 0))
            {
                throw std::runtime_error(StrPrintf("%s's entry at %s isn't {bra.w handler; dc.b %sid, $FF}", post ? "PostUseItemTable" :
                    "PreUseItemTable", Hex(at).c_str(), post ? "$80|" : ""));
            }
            const int64_t id = b[4] & 0x7F;
            if (!seen.insert(id).second)
            {
                throw std::runtime_error(StrPrintf("%s has item %lld twice", post ? "PostUseItemTable" : "PreUseItemTable",
                    static_cast<long long>(id)));
            }
            out.emplace_back(id, PcRelative(at + 2, Big(b, 2, 2)));
        }
        return out;
    };
    const auto pre = walk(pre_table, false);
    const auto post = walk(post_table, true);
    // The handlers
    std::map<int64_t, uint32_t> pre_at, post_at;
    for (const bool is_post : { false, true })
    {
        for (const auto& [id, address] : is_post ? post : pre)
        {
            const std::string key = StrPrintf("%s%03d", is_post ? "Post" : "Pre", static_cast<int>(id));
            std::vector<const Shape*> found;
            std::map<std::string, int64_t> holes;
            std::string nearest;
            std::size_t nearest_lines = 0;
            for (const auto& s : Shapes())
            {
                if ((s.context == Context::POST) != is_post || address + s.t.size > rom.size())
                {
                    continue;
                }
                const auto b = RomBytes(rom, address, s.t.size);
                std::size_t lines = 0;
                routines.Begin();
                const auto h = MatchBytes(rom, s.t, b, address, routines.Make(), &lines);
                if (h && lines == s.t.lines.size())
                {
                    routines.Commit();
                    found.push_back(&s);
                    holes = *h;
                }
                else if (lines >= nearest_lines)
                {
                    nearest_lines = lines;
                    nearest = s.t.name + ": its " + std::to_string(lines + 1) + "th line, " +
                              (lines < s.t.lines.size() ? s.t.lines[lines].text : std::string("?"));
                }
            }
            if (found.size() != 1)
            {
                throw std::runtime_error(StrPrintf("%s's %s handler at %s %s", ItemName(id).c_str(), is_post ? "post-use" : "pre-use",
                    Hex(address).c_str(), found.empty() ? ("is code no template has (nearest " + nearest + ")").c_str()
                                                        : "matches more than one template"));
            }
            std::string why;
            const auto pass = FromHoles(*found.front(), holes, &why);
            if (!pass)
            {
                throw std::runtime_error(StrPrintf("%s's %s handler at %s (%s): %s", ItemName(id).c_str(), is_post ? "post-use" : "pre-use",
                    Hex(address).c_str(), found.front()->t.name.c_str(), why.c_str()));
            }
            Entry& e = m.data.entries[id];
            e.index = id;
            (is_post ? e.post : e.pre) = *pass;
            Instance i;
            i.shape = found.front()->t.name;
            i.handler = true;
            i.address = address;
            i.size = found.front()->t.size;
            i.holes = holes;
            m.instances[key] = i;
            (is_post ? post_at : pre_at)[id] = address;
        }
    }
    for (const auto& [id, e] : m.data.entries)
    {
        if (!e.pre)
        {
            throw std::runtime_error(ItemName(id) + " has a post-use handler and no pre-use one, which never runs");
        }
        Check(e, ItemName(id));
    }
    // The module's routines, where the handlers found them
    const auto routine_at = [&](const std::string& name)
    {
        const auto it = routines.fixed_at.find(name);
        if (it == routines.fixed_at.cend() || it->second.size() != 1)
        {
            throw std::runtime_error(name + " is " + (it == routines.fixed_at.cend() ? "nowhere" : "in more than one place") +
                                     " the handlers reach");
        }
        return *it->second.begin();
    };
    for (const char* name : { "PrintNothingHappenedString", "EkeEkeHealthRecover", "CheckIfRoomIsLit", "CheckForLifestock", "ConsumeItem",
             "ReturnSuccessAndEnablePostUse" })
    {
        fixed_instance(name, routine_at(name));
    }
    const uint32_t lit = m.instances.at("CheckIfRoomIsLit").address;
    const uint32_t lightable = PcRelative(lit + 2, m.instances.at("CheckIfRoomIsLit").holes.at("_lit"));
    // The menu's texts: ItemMenuSelect's tests after the use string, and their printers
    {
        std::vector<uint32_t> found;
        Routines menu(rom);
        for (const auto at : FindBytes(all, { 0x4C, 0x9F, 0x00, 0x01, 0x2F, 0x00, 0x0C, 0x00 }))
        {
            if (at >= 18 && menu.MatchFixed("MenuSelect", at - 18))
            {
                found.push_back(at - 18);
            }
        }
        if (found.size() != 1)
        {
            throw std::runtime_error(StrPrintf("ItemMenuSelect's item texts are in the ROM %zu times, not once", found.size()));
        }
        const uint32_t select = found.front();
        fixed_instance("MenuSelect", select);
        // Its bsr targets: the explored percentage, the ribbon's and the book's text
        const uint32_t explored = menu.committed.at("L2");
        const auto& texts = Fixed("MenuTexts");
        fixed_instance("MenuTexts", explored);
        if (menu.committed.at("L5") != explored + *LabelOffset(texts, "L6") || menu.committed.at("L6") != explored + *LabelOffset(texts, "L7"))
        {
            throw std::runtime_error("ItemMenuSelect's Blue Ribbon and Spell Book texts aren't the printers after _printExploredPercent");
        }
    }
    // The unreachable code after a handler
    for (const auto& [id, address] : pre_at)
    {
        const uint32_t end = address + static_cast<uint32_t>(m.instances.at(StrPrintf("Pre%03d", static_cast<int>(id))).size);
        if (routines.MatchFixed("Unreachable", end))
        {
            Unreachable u;
            u.after = ItemName(id);
            u.size = static_cast<int64_t>(Fixed("Unreachable").size);
            u.file = end < lightable ? "itemuse1" : "itemuse2";
            m.data.module.unreachable.push_back(u);
            Instance i;
            i.shape = "Unreachable";
            i.address = end;
            i.size = Fixed("Unreachable").size;
            m.instances["Unreachable"] = i;
        }
    }
    ModuleFromFixed(m);
    // Places: the handler each routine follows
    const auto after = [&](uint32_t address, bool post_file) -> std::string
    {
        int64_t best = -1;
        uint32_t best_at = 0;
        for (const auto& [id, at] : post_file ? post_at : pre_at)
        {
            if (at < address && at >= best_at)
            {
                best = id;
                best_at = at;
            }
        }
        if (best < 0)
        {
            throw std::runtime_error(StrPrintf("the routine at %s follows no handler", Hex(address).c_str()));
        }
        return ItemName(best);
    };
    const auto place = [&](const std::string& routine, std::string& file, std::string& after_name)
    {
        const uint32_t at = m.instances.at(routine).address;
        const bool post_file = at > run_post;
        file = post_file ? "itempostuse" : (at < lightable ? "itemuse1" : "itemuse2");
        after_name = after(at, post_file);
    };
    place("EkeEkeHealthRecover", m.data.module.helpers["ekeeke_heal"].file, m.data.module.helpers["ekeeke_heal"].after);
    place("CheckIfRoomIsLit", m.data.module.tests["lantern"].file, m.data.module.tests["lantern"].after);
    place("CheckForLifestock", m.data.module.tests["life_stock_nearby"].file, m.data.module.tests["life_stock_nearby"].after);
    // The tables' order, when it isn't ascending
    const auto order = [](const std::vector<std::pair<int64_t, uint32_t>>& table)
    {
        std::vector<int64_t> ids;
        for (const auto& [id, a] : table) ids.push_back(id);
        return std::is_sorted(ids.cbegin(), ids.cend()) ? std::vector<int64_t>{} : ids;
    };
    m.data.module.order_pre = order(pre);
    m.data.module.order_post = order(post);
    if (code)
    {
        *code = RomCode{};
        code->use_item = use_item;
        code->run_post_use = run_post;
        code->pre_table = pre_table;
        code->post_table = post_table;
        code->lightable_rooms = lightable;
        for (const auto& [key, i] : m.instances)
        {
            HandlerCode h{ i.address, i.size, i.shape, i.holes };
            if (i.handler)
            {
                const int64_t id = std::stoll(key.substr(key.size() - 3));
                (key.compare(0, 4, "Post") == 0 ? code->post : code->pre)[id] = h;
            }
            else
            {
                code->fixed[key] = h;
            }
        }
        code->routines = routines.committed;
    }
    return m;
}

// ---------------------------------------------------------------------------------------------
// The disassembly's text

struct SourceFile
{
    std::vector<std::string> lines;      // As in the file (without their line ends)
    std::vector<std::string> read;       // As read: inactive "if" code blanked, "Label:op" lines' labels dropped
    std::vector<bool> crlf;
    bool final_newline = true;
};

SourceFile Split(const std::string& text, const BuildOptions& options, const std::map<std::string, std::string>& defines,
    const std::string& path)
{
    SourceFile f;
    std::size_t pos = 0;
    while (pos < text.size())
    {
        const std::size_t end = text.find('\n', pos);
        std::string line = text.substr(pos, end == std::string::npos ? std::string::npos : end - pos);
        const bool cr = !line.empty() && line.back() == '\r';
        if (cr) line.pop_back();
        f.lines.push_back(line);
        f.crlf.push_back(cr);
        if (end == std::string::npos)
        {
            f.final_newline = false;
            break;
        }
        pos = end + 1;
    }
    // Conditional code: "if c" / "elseif c" / "else" / "endif", by the build's options and the
    // defines (asm68k's = and ! as == and |)
    struct Cond
    {
        bool parent = true, taken = false, now = true;
    };
    std::vector<Cond> stack;
    const auto active = [&] { return stack.empty() || stack.back().now; };
    const auto eval = [&](const std::string& text, std::size_t n)
    {
        std::string expr;
        for (std::size_t i = 0; i < text.size(); ++i)
        {
            const char c = text[i];
            if (c == '=' && (i == 0 || (text[i - 1] != '<' && text[i - 1] != '>' && text[i - 1] != '=' && text[i - 1] != '!')) &&
                (i + 1 >= text.size() || text[i + 1] != '='))
            {
                expr += "==";
            }
            else if (c == '<' && i + 1 < text.size() && text[i + 1] == '>')
            {
                expr += "!=";
                ++i;
            }
            else if (c == '!' && (i + 1 >= text.size() || text[i + 1] != '='))
            {
                expr += "|";
            }
            else
            {
                expr += c;
            }
        }
        CodeTemplates::Env env;
        static const std::regex name(R"([A-Za-z_][A-Za-z0-9_]*)");
        for (auto it = std::sregex_iterator(expr.begin(), expr.end(), name); it != std::sregex_iterator(); ++it)
        {
            const std::string id = it->str();
            const auto o = options.find(id);
            std::optional<int64_t> v = o != options.cend() ? std::optional<int64_t>(o->second) : AsmValue(id, defines);
            if (!v)
            {
                throw std::runtime_error(StrPrintf("%s:%zu: if %s: neither the build's options nor the defines give %s", path.c_str(), n + 1,
                    text.c_str(), id.c_str()));
            }
            env[id] = CodeTemplates::Value::Int(*v);
        }
        return CodeTemplates::Eval(expr, env).n != 0;
    };
    static const std::regex label_op(R"(^([A-Za-z_][A-Za-z0-9_]*):(\S.*)$)");
    for (std::size_t n = 0; n < f.lines.size(); ++n)
    {
        const std::string code = Trim(StripComment(f.lines[n]));
        std::string word = code.substr(0, code.find_first_of(" \t"));
        std::transform(word.begin(), word.end(), word.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        const bool indented = !f.lines[n].empty() && std::isspace(static_cast<unsigned char>(f.lines[n][0]));
        const std::string rest = word.size() < code.size() ? Trim(code.substr(word.size())) : std::string();
        if (indented && word == "if")
        {
            Cond c;
            c.parent = active();
            c.now = c.parent && eval(rest, n);
            c.taken = c.now;
            stack.push_back(c);
            f.read.push_back("");
            continue;
        }
        if (indented && word == "elseif" && !stack.empty())
        {
            Cond& c = stack.back();
            c.now = c.parent && !c.taken && eval(rest, n);
            c.taken = c.taken || c.now;
            f.read.push_back("");
            continue;
        }
        if (indented && word == "else" && !stack.empty())
        {
            Cond& c = stack.back();
            c.now = c.parent && !c.taken;
            c.taken = true;
            f.read.push_back("");
            continue;
        }
        if (indented && word == "endif" && !stack.empty())
        {
            stack.pop_back();
            f.read.push_back("");
            continue;
        }
        if (!active())
        {
            f.read.push_back("");
            continue;
        }
        std::smatch m;
        if (std::regex_match(f.lines[n], m, label_op))
        {
            f.read.push_back("\t" + m[2].str());
            continue;
        }
        f.read.push_back(f.lines[n]);
    }
    return f;
}

std::string Join(const SourceFile& f)
{
    std::string out;
    for (std::size_t n = 0; n < f.lines.size(); ++n)
    {
        out += f.lines[n];
        if (n + 1 < f.lines.size() || f.final_newline)
        {
            out += f.crlf[n] ? "\r\n" : "\n";
        }
    }
    return out;
}

// The global labels' blocks with each block's first line, in file order
struct Blocks
{
    std::map<std::string, std::vector<AsmLine>> code;
    std::vector<std::pair<std::size_t, std::string>> order; // (first source line, label)
};

Blocks ReadBlocks(const SourceFile& f)
{
    Blocks b;
    b.code = AsmBlocks(f.read);
    static const std::regex label(R"(^([A-Za-z_][A-Za-z0-9_]*):?(\s.*)?$)");
    for (std::size_t n = 0; n < f.read.size(); ++n)
    {
        std::smatch m;
        const std::string text = StripComment(f.read[n]);
        if (!text.empty() && !std::isspace(static_cast<unsigned char>(text[0])) && std::regex_match(text, m, label) &&
            m[1].str().front() != '_' && b.code.count(m[1].str()) > 0)
        {
            b.order.emplace_back(n + 1, m[1].str());
        }
    }
    return b;
}

// A block's code and the blocks after it (a handler's data under its own label: DeathStatueItemBonus)
std::vector<AsmLine> BlockFrom(const Blocks& b, const std::string& name, std::size_t min_lines)
{
    std::vector<AsmLine> out = b.code.at(name);
    auto it = std::find_if(b.order.cbegin(), b.order.cend(), [&](const auto& o) { return o.second == name; });
    while (out.size() < min_lines && it != b.order.cend() && ++it != b.order.cend())
    {
        const auto& more = b.code.at(it->second);
        out.insert(out.end(), more.cbegin(), more.cend());
    }
    return out;
}

std::string Where(const std::string& path, const std::vector<AsmLine>& code)
{
    return path + (code.empty() ? std::string() : ":" + std::to_string(code.front().line));
}

std::optional<int64_t> TableId(const std::string& text, const std::map<std::string, std::string>& defines)
{
    std::string t = Trim(text);
    while (t.size() >= 2 && t.front() == '(' && t.back() == ')')
    {
        t = Trim(t.substr(1, t.size() - 2));
    }
    int64_t v = 0;
    std::stringstream parts(t);
    std::string part;
    while (std::getline(parts, part, '|'))
    {
        const auto p = AsmValue(part, defines);
        if (!p)
        {
            return std::nullopt;
        }
        v |= *p;
    }
    return v;
}

struct AsmModel
{
    Model m;
    std::map<std::string, SourceFile> files; // By path
};

AsmModel ReadAsmModel(const AsmFiles& files, const AsmPaths& paths, const std::map<std::string, std::string>& defines,
    const BuildOptions& options)
{
    AsmModel am;
    Model& m = am.m;
    std::map<std::string, Blocks> blocks;
    for (const auto& path : { paths.dispatch, paths.pre_table, paths.post_table, paths.use1, paths.use2, paths.post_use, paths.menu })
    {
        const auto it = files.find(path);
        if (it == files.cend())
        {
            throw std::runtime_error("the item-use module's file " + path + " is missing");
        }
        am.files[path] = Split(it->second, options, defines, path);
        blocks[path] = ReadBlocks(am.files[path]);
    }
    const auto block = [&](const std::string& path, const std::string& name) -> const std::vector<AsmLine>&
    {
        const auto it = blocks.at(path).code.find(name);
        if (it == blocks.at(path).code.cend())
        {
            throw std::runtime_error(path + " has no " + name);
        }
        return it->second;
    };
    const auto match_fixed = [&](const std::string& name, const std::string& path, const std::vector<AsmLine>& code,
                                 const AsmExits& exits = {})
    {
        const Template& t = Fixed(name);
        std::size_t lines = 0;
        const auto holes = MatchAsm(t, code, defines, exits, &lines);
        if (!holes)
        {
            throw std::runtime_error(StrPrintf("%s (%s) isn't the code this library knows: its %zuth line, %s", name.c_str(),
                Where(path, code).c_str(), lines + 1, lines < t.lines.size() ? t.lines[lines].text.c_str() : "?"));
        }
        Instance i;
        i.shape = name;
        i.holes = *holes;
        i.file = path;
        i.code.assign(code.cbegin(), code.cbegin() + static_cast<std::ptrdiff_t>(t.lines.size()));
        m.instances[name] = i;
    };
    // The fixed routines
    match_fixed("UseItem", paths.dispatch, block(paths.dispatch, "UseItem"));
    match_fixed("PrintNothingHappenedString", paths.dispatch, block(paths.dispatch, "PrintNothingHappenedString"));
    match_fixed("RunItemPostUse", paths.post_use, block(paths.post_use, "RunItemPostUse"));
    const auto find_routine = [&](const std::string& name) -> std::pair<std::string, const std::vector<AsmLine>*>
    {
        for (const auto& path : { paths.use1, paths.use2, paths.post_use })
        {
            const auto it = blocks.at(path).code.find(name);
            if (it != blocks.at(path).code.cend())
            {
                return { path, &it->second };
            }
        }
        throw std::runtime_error("the item-use module has no " + name);
    };
    for (const char* name : { "EkeEkeHealthRecover", "CheckIfRoomIsLit", "CheckForLifestock", "ConsumeItem" })
    {
        const auto [path, code] = find_routine(name);
        match_fixed(name, path, *code);
    }
    {
        // The exits: three labels, one template
        const auto [path, code] = find_routine("ReturnSuccessAndEnablePostUse");
        std::vector<AsmLine> all = *code;
        for (const char* more : { "ReturnSuccess", "ReturnFailure" })
        {
            const auto& c = blocks.at(path).code.at(more);
            all.insert(all.end(), c.cbegin(), c.cend());
        }
        match_fixed("ReturnSuccessAndEnablePostUse", path, all);
    }
    // The menu's texts
    {
        const auto& code = block(paths.menu, "ItemMenuSelect");
        const auto start = std::find_if(code.cbegin(), code.cend(), [](const AsmLine& l)
            { return l.mnemonic == "jsr" && l.operands.size() == 1 && l.operands[0] == "(j_GetItemUseStringIdx).l"; });
        if (start == code.cend())
        {
            throw std::runtime_error("ItemMenuSelect (" + paths.menu + ") doesn't print the item's use string (jsr (j_GetItemUseStringIdx).l)");
        }
        const std::vector<AsmLine> select(start, code.cend());
        // The printers it calls are named by the code (_printExploredPercent ...)
        const Template& t = Fixed("MenuSelect");
        AsmExits exits;
        std::set<std::string> own;
        for (const auto& l : t.lines) own.insert(l.label);
        for (std::size_t i = 0; i < t.lines.size() && i < select.size(); ++i)
        {
            for (std::size_t k = 0; k < t.lines[i].operands.size() && k < select[i].operands.size(); ++k)
            {
                const std::string& p = t.lines[i].operands[k];
                if (p.compare(0, 3, "{->") == 0)
                {
                    const std::string name = p.substr(3, p.size() - 4);
                    if (own.count(name) == 0)
                    {
                        exits[name] = { select[i].operands[k] };
                    }
                }
            }
        }
        match_fixed("MenuSelect", paths.menu, select, exits);
        const std::string explored = exits.count("L2") ? exits.at("L2").front() : "";
        const auto from = std::find_if(code.cbegin(), code.cend(), [&](const AsmLine& l) { return l.label == explored; });
        if (from == code.cend())
        {
            throw std::runtime_error("ItemMenuSelect (" + paths.menu + ") has no " + explored);
        }
        const std::vector<AsmLine> texts(from, code.cend());
        match_fixed("MenuTexts", paths.menu, texts);
        const auto& ti = m.instances.at("MenuTexts");
        const Template& tt = Fixed("MenuTexts");
        for (std::size_t i = 0; i < tt.lines.size(); ++i)
        {
            if ((tt.lines[i].label == "L6" && ti.code[i].label != exits.at("L5").front()) ||
                (tt.lines[i].label == "L7" && ti.code[i].label != exits.at("L6").front()))
            {
                throw std::runtime_error("ItemMenuSelect's Blue Ribbon and Spell Book texts (" + paths.menu +
                                         ") aren't the printers after " + explored);
            }
        }
    }
    // The tables and their handlers
    std::map<std::string, int64_t> pre_labels, post_labels; // handler label -> id
    std::vector<int64_t> pre_order, post_order;
    for (const bool post : { false, true })
    {
        const std::string& path = post ? paths.post_table : paths.pre_table;
        const auto& code = block(path, post ? "PostUseItemTable" : "PreUseItemTable");
        std::set<int64_t> seen;
        for (std::size_t i = 0; i < code.size(); i += 2)
        {
            if (code[i].mnemonic != "bra.w")
            {
                break;
            }
            const std::optional<int64_t> id = i + 1 < code.size() && code[i + 1].mnemonic == "dc.b" && code[i + 1].operands.size() == 2 &&
                AsmValue(code[i + 1].operands[1], defines) == 0xFF ? TableId(code[i + 1].operands[0], defines) : std::nullopt;
            if (!id || code[i].operands.size() != 1 || *id == 0xFF || ((*id & 0x80) != 0) != post)
            {
                throw std::runtime_error(StrPrintf("%s:%zu: the table's entry isn't {bra.w handler; dc.b %sid, $FF}", path.c_str(), code[i].line,
                    post ? "$80|" : ""));
            }
            if (!seen.insert(*id & 0x7F).second)
            {
                throw std::runtime_error(StrPrintf("%s:%zu: item %lld twice", path.c_str(), code[i].line, static_cast<long long>(*id & 0x7F)));
            }
            (post ? post_labels : pre_labels)[code[i].operands[0]] = *id & 0x7F;
            (post ? post_order : pre_order).push_back(*id & 0x7F);
        }
    }
    const auto order = [](const std::vector<int64_t>& ids) { return std::is_sorted(ids.cbegin(), ids.cend()) ? std::vector<int64_t>{} : ids; };
    m.data.module.order_pre = order(pre_order);
    m.data.module.order_post = order(post_order);
    // Each handler block, where it is
    struct Placed
    {
        std::string path;
        std::size_t line;
        std::string name;
    };
    std::vector<Placed> placed;
    for (const bool post : { false, true })
    {
        for (const auto& [label, id] : post ? post_labels : pre_labels)
        {
            const auto [path, code] = find_routine(label);
            const std::string key = StrPrintf("%s%03d", post ? "Post" : "Pre", static_cast<int>(id));
            std::vector<const Shape*> found;
            std::map<std::string, int64_t> holes;
            std::vector<AsmLine> lines;
            std::string nearest;
            std::size_t nearest_lines = 0;
            for (const auto& s : Shapes())
            {
                if ((s.context == Context::POST) != post)
                {
                    continue;
                }
                const auto all = BlockFrom(blocks.at(path), label, s.t.lines.size());
                std::size_t n = 0;
                const auto h = MatchAsm(s.t, all, defines, {}, &n);
                if (h)
                {
                    found.push_back(&s);
                    holes = *h;
                    lines = all;
                }
                else if (n >= nearest_lines)
                {
                    nearest_lines = n;
                    nearest = s.t.name + ": its " + std::to_string(n + 1) + "th line, " + (n < s.t.lines.size() ? s.t.lines[n].text : "?");
                }
            }
            if (found.size() != 1)
            {
                throw std::runtime_error(StrPrintf("%s (%s, %s) %s", label.c_str(), ItemName(id).c_str(), Where(path, *code).c_str(),
                    found.empty() ? ("is code no template has (nearest " + nearest + ")").c_str() : "matches more than one template"));
            }
            const Template& t = found.front()->t;
            // What follows the handler in its block: nothing, or unreachable code
            if (lines.size() > t.lines.size() && block(path, label).size() > t.lines.size())
            {
                const std::vector<AsmLine> rest(lines.cbegin() + static_cast<std::ptrdiff_t>(t.lines.size()), lines.cend());
                std::size_t n = 0;
                const Template& u = Fixed("Unreachable");
                if (post || rest.size() != u.lines.size() || !MatchAsm(u, rest, defines, {}, &n) || m.instances.count("Unreachable"))
                {
                    throw std::runtime_error(StrPrintf("%s (%s, %s:%zu): code after the handler that this library doesn't know", label.c_str(),
                        ItemName(id).c_str(), path.c_str(), rest.front().line));
                }
                Instance i;
                i.shape = "Unreachable";
                i.file = path;
                i.code = rest;
                m.instances["Unreachable"] = i;
                Unreachable un;
                un.file = path == paths.use1 ? "itemuse1" : "itemuse2";
                un.after = ItemName(id);
                un.size = static_cast<int64_t>(u.size);
                m.data.module.unreachable.push_back(un);
            }
            std::string why;
            const auto pass = FromHoles(*found.front(), holes, &why);
            if (!pass)
            {
                throw std::runtime_error(StrPrintf("%s (%s, %s): %s", label.c_str(), ItemName(id).c_str(), Where(path, *code).c_str(), why.c_str()));
            }
            Entry& e = m.data.entries[id];
            e.index = id;
            (post ? e.post : e.pre) = *pass;
            Instance i;
            i.shape = t.name;
            i.handler = true;
            i.holes = holes;
            i.file = path;
            i.code.assign(lines.cbegin(), lines.cbegin() + static_cast<std::ptrdiff_t>(t.lines.size()));
            m.instances[key] = i;
            placed.push_back({ path, code->empty() ? 0 : code->front().line, ItemName(id) });
        }
    }
    for (const auto& [id, e] : m.data.entries)
    {
        if (!e.pre)
        {
            throw std::runtime_error(ItemName(id) + " has a post-use handler and no pre-use one, which never runs");
        }
        Check(e, ItemName(id));
    }
    ModuleFromFixed(m);
    const auto place = [&](const std::string& routine, std::string& file, std::string& after)
    {
        const Instance& i = m.instances.at(routine);
        file = i.file == paths.use1 ? "itemuse1" : i.file == paths.use2 ? "itemuse2" : "itempostuse";
        std::size_t best = 0;
        after.clear();
        for (const auto& p : placed)
        {
            if (p.path == i.file && p.line < i.code.front().line && p.line >= best)
            {
                best = p.line;
                after = p.name;
            }
        }
        if (after.empty())
        {
            throw std::runtime_error(routine + " (" + Where(i.file, i.code) + ") follows no handler");
        }
    };
    place("EkeEkeHealthRecover", m.data.module.helpers["ekeeke_heal"].file, m.data.module.helpers["ekeeke_heal"].after);
    place("CheckIfRoomIsLit", m.data.module.tests["lantern"].file, m.data.module.tests["lantern"].after);
    place("CheckForLifestock", m.data.module.tests["life_stock_nearby"].file, m.data.module.tests["life_stock_nearby"].after);
    return am;
}

// Operand text for a hole's value: a define's name where the value has one with the hole's prefix,
// otherwise hex (decimal where the text had decimal)
class AsmNames
{
public:
    explicit AsmNames(const std::map<std::string, std::string>& defines) : defines(defines) {}

    std::string Text(const std::string& hole, char kind, int64_t v, const std::string& had)
    {
        const std::string base = hole.substr(0, hole.find_first_of("0123456789"));
        const char* prefix = kind == 'f' ? "FLAG_" : base == "r" ? "ROOM_" : base == "snd" ? "SND_" : (base == "t" || base == "item") ? "ITM_" : nullptr;
        if (prefix)
        {
            if (const auto name = Named(prefix, v))
            {
                return *name;
            }
        }
        if (!had.empty() && had.find_first_not_of("0123456789") == std::string::npos)
        {
            return std::to_string(v);
        }
        // Hex as wide as the text had it
        if (had.size() >= 2 && had[0] == '$' && had.find_first_not_of("0123456789ABCDEFabcdef", 1) == std::string::npos)
        {
            return StrPrintf("$%0*X", static_cast<int>(had.size() - 1), static_cast<unsigned>(v));
        }
        return kind == 'w' || kind == 'l' || kind == 'f' ? StrPrintf("$%04X", static_cast<unsigned>(v)) : StrPrintf("$%02X", static_cast<unsigned>(v));
    }

private:
    const std::map<std::string, std::string>& defines;
    std::map<std::string, std::map<int64_t, std::string>> by_prefix;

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
                    const auto value = AsmValue(name, defines);
                    if (value && *value >= 0)
                    {
                        values.emplace(*value, name);
                    }
                }
            }
            found = by_prefix.emplace(prefix, values).first;
        }
        const auto it = found->second.find(v);
        return it == found->second.cend() ? std::nullopt : std::optional<std::string>(it->second);
    }
};

// The line with its operands replaced, keeping its indentation, label, mnemonic and comment
std::string ReplaceOperands(const std::string& line, const std::vector<std::string>& operands)
{
    const std::string code = StripComment(line);
    std::size_t i = 0;
    if (!code.empty() && !std::isspace(static_cast<unsigned char>(code[0])))
    {
        // A label: up to its colon ("Label:dc.b") or the first space
        while (i < code.size() && !std::isspace(static_cast<unsigned char>(code[i])) && code[i] != ':') ++i;
        if (i < code.size() && code[i] == ':') ++i;
    }
    while (i < code.size() && std::isspace(static_cast<unsigned char>(code[i]))) ++i;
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
    // The operands' separator as the line had it (", " or ",")
    if (code.substr(start, end - start).find(", ") != std::string::npos)
    {
        joined.clear();
        for (std::size_t k = 0; k < operands.size(); ++k)
        {
            joined += (k ? ", " : "") + operands[k];
        }
    }
    return line.substr(0, start) + joined + line.substr(end);
}

} // namespace

// ---------------------------------------------------------------------------------------------

ItemUseData ReadRom(const Rom& rom, RomCode* code)
{
    return ReadRomModel(rom, code).data;
}

std::vector<std::pair<uint32_t, std::vector<uint8_t>>> EncodeRom(const Rom& rom, const ItemUseData& data)
{
    const Model m = ReadRomModel(rom, nullptr);
    std::vector<std::pair<uint32_t, std::vector<uint8_t>>> out;
    for (const auto& [key, holes] : Plan(m, data))
    {
        const Instance& i = m.instances.at(key);
        const Template& t = TemplateOf(i);
        auto bytes = RomBytes(rom, i.address, i.size);
        Routines routines(rom);
        std::size_t lines = 0;
        std::vector<HolePlace> places;
        if (!MatchBytes(rom, t, bytes, i.address, routines.Make(), &lines, nullptr, &places))
        {
            throw std::logic_error(key + " no longer matches its template");
        }
        for (const auto& p : places)
        {
            if (!IsForeign(p.name))
            {
                EncodeHole(p.kind, holes.at(p.name), bytes, p.offset);
            }
        }
        out.emplace_back(i.address, bytes);
    }
    return out;
}

ItemUseData ReadAsm(const AsmFiles& files, const AsmPaths& paths, const std::map<std::string, std::string>& defines,
    const BuildOptions& options)
{
    return ReadAsmModel(files, paths, defines, options).m.data;
}

AsmFiles WriteAsm(const AsmFiles& files, const AsmPaths& paths, const ItemUseData& data,
    const std::map<std::string, std::string>& defines, const BuildOptions& options)
{
    AsmModel am = ReadAsmModel(files, paths, defines, options);
    const auto plan = Plan(am.m, data);
    if (plan.empty())
    {
        return files;
    }
    AsmNames names(defines);
    std::set<std::string> changed;
    for (const auto& [key, holes] : plan)
    {
        const Instance& i = am.m.instances.at(key);
        const Template& t = TemplateOf(i);
        SourceFile& f = am.files.at(i.file);
        for (std::size_t n = 0; n < t.lines.size(); ++n)
        {
            const Line& want = t.lines[n];
            const AsmLine& line = i.code[n];
            std::vector<std::string> ops = line.operands;
            bool line_changed = false;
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
                if (IsForeign(hole))
                {
                    continue;
                }
                const auto now = holes.find(hole);
                const auto was = i.holes.find(hole);
                if (now == holes.cend() || (was != i.holes.cend() && was->second == now->second))
                {
                    continue;
                }
                const std::string& had = ops[o];
                const std::size_t suffix = pattern.size() - close - 1;
                const std::string inner = had.size() >= open + suffix ? had.substr(open, had.size() - open - suffix) : had;
                ops[o] = pattern.substr(0, open) + names.Text(hole, t.holes.at(hole), now->second, inner) + pattern.substr(close + 1);
                line_changed = true;
            }
            if (line_changed)
            {
                f.lines[line.line - 1] = ReplaceOperands(f.lines[line.line - 1], ops);
                changed.insert(i.file);
            }
        }
    }
    AsmFiles out = files;
    for (const auto& path : changed)
    {
        out[path] = Join(am.files.at(path));
    }
    // What was written must read back as data
    const ItemUseData back = ReadAsm(out, paths, defines, options);
    if (back.module != data.module)
    {
        throw std::logic_error("the item-use module written to the disassembly doesn't read back the same");
    }
    for (const auto& [id, e] : data.entries)
    {
        const Entry& b = back.entries.at(id);
        if (Canonical(*b.pre) != Canonical(*e.pre) || b.post.has_value() != e.post.has_value() ||
            (e.post && Canonical(*b.post) != Canonical(*e.post)))
        {
            throw std::logic_error(ItemName(id) + " written to the disassembly doesn't read back the same");
        }
    }
    return out;
}

BuildOptions ReadBuildOptions(const std::string& main_asm_text, const std::string& build_yaml_text, const std::string& source_name)
{
    BuildOptions out;
    if (!build_yaml_text.empty())
    {
        try
        {
            const YAML::Node builds = YAML::Load(build_yaml_text)["Builds"];
            if (builds && builds.IsMap())
            {
                for (const auto& build : builds)
                {
                    const auto& entry = build.second;
                    if (!entry.IsMap() || !entry["Source"] || entry["Source"].as<std::string>() != source_name)
                    {
                        continue;
                    }
                    if (entry["Defines"] && entry["Defines"].IsMap())
                    {
                        for (const auto& define : entry["Defines"])
                        {
                            out[define.first.as<std::string>()] = define.second.IsScalar() ? std::stoll(define.second.as<std::string>(), nullptr, 0) : 1;
                        }
                    }
                    return out;
                }
            }
        }
        catch (const std::exception&)
        {
        }
    }
    std::istringstream lines(main_asm_text);
    std::string line;
    while (std::getline(lines, line))
    {
        const std::string text = Trim(line);
        if (text.empty())
        {
            continue;
        }
        if (text.front() != ';')
        {
            break;
        }
        const std::size_t key = text.find("BUILDOPTS");
        const std::size_t options = key == std::string::npos ? key : text.find("/e", key);
        if (options == std::string::npos)
        {
            continue;
        }
        const std::size_t begin = text.find_first_not_of(" \t", options + 2);
        const std::string defines = begin == std::string::npos ? std::string() : text.substr(begin, text.find_first_of(" \t", begin) - begin);
        std::size_t pos = 0;
        while (pos < defines.size())
        {
            const std::size_t end = std::min(defines.find(';', pos), defines.size());
            const std::string define = defines.substr(pos, end - pos);
            const std::size_t eq = define.find('=');
            if (!define.empty())
            {
                try
                {
                    out[define.substr(0, eq)] = eq == std::string::npos ? 1 : std::stoll(define.substr(eq + 1), nullptr, 0);
                }
                catch (const std::exception&)
                {
                    out[define.substr(0, eq)] = 1;
                }
            }
            pos = end + 1;
        }
        return out;
    }
    return out;
}

std::vector<std::string> GetTemplateNames()
{
    std::vector<std::string> out;
    for (const auto& s : Shapes())
    {
        out.push_back(s.t.name);
    }
    for (const auto& raw : RawFixed())
    {
        out.push_back(raw.name);
    }
    return out;
}

} // namespace ItemUse
} // namespace Landstalker
