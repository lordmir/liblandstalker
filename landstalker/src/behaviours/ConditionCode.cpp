#include <landstalker/behaviours/ConditionCode.h>
#include <landstalker/main/Rom.h>
#include <landstalker/main/RomLabels.h>
#include <landstalker/misc/Utils.h>

#include "../main/CodeShape.h"
#include "CodeTemplates.h"

#include <yaml-cpp/yaml.h>

#include <algorithm>
#include <cctype>
#include <regex>
#include <set>
#include <stdexcept>

namespace Landstalker {
namespace Conditions {

namespace {

using namespace CodeTemplates;

// ---------------------------------------------------------------------------------------------
// The templates, as tools/gen_condition_templates.py writes them

const std::vector<RawTemplate>& RawTemplates()
{
    static const std::vector<RawTemplate> templates = {
#include "ConditionTemplates.inc"
    };
    return templates;
}

const std::vector<Template>& Templates()
{
    static const std::vector<Template> templates = []
    {
        std::vector<Template> out;
        for (const auto& raw : RawTemplates())
        {
            out.push_back(Build(raw));
        }
        return out;
    }();
    return templates;
}

const Template* FindTemplate(const std::string& name)
{
    for (const auto& t : Templates())
    {
        if (t.name == name)
        {
            return &t;
        }
    }
    return nullptr;
}

struct Exits
{
    uint32_t met = 0;
    uint32_t not_met = 0;
};

// The holes of handler bytes b (at address) for template t; or nullopt with the number of lines
// that matched
std::optional<std::map<std::string, int64_t>> MatchBytes(const Rom& rom, const Template& t, const std::vector<uint8_t>& b, uint32_t address,
    const Exits& exits, std::size_t* lines_matched)
{
    Externals externals;
    externals.labels = { { "_met", exits.met }, { "_notMet", exits.not_met } };
    externals.call = [&](const std::string& name) -> std::optional<uint32_t>
    {
        if (!rom.address_exists(name))
        {
            throw std::logic_error(t.name + " calls " + name + ", which RomOffsets has no address for");
        }
        return rom.get_address(name);
    };
    return CodeTemplates::MatchBytes(rom, t, b, address, externals, lines_matched);
}

std::optional<Condition> FromHoles(const Template& t, int id, const std::string& name, const std::map<std::string, int64_t>& holes,
    std::string* why)
{
    const auto refuse = [&](const std::string& message) -> std::optional<Condition>
    {
        if (why) *why = message;
        return std::nullopt;
    };
    Env env;
    for (const auto& [hole, kind] : t.holes)
    {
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
    // The code holds no value the pattern drops: writing the variables back gives the holes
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
    const std::string text = "Index: " + std::to_string(id) + "\nName: " + name + "\n" + Instantiate(t.pattern, env);
    try
    {
        return FromYaml(text, GetFileName(id) + " (" + t.name + ")");
    }
    catch (const std::exception& e)
    {
        return refuse(e.what());
    }
}

// The canonical form, without Index and Name: what write-back matches against a pattern
YAML::Node CanonicalNode(const Condition& c)
{
    Condition plain = Normalise(c);
    plain.name = "X";
    YAML::Node node = YAML::Load(ToYaml(plain, Names{}));
    node.remove("Index");
    node.remove("Name");
    return node;
}

// The holes that make template t's code hold condition c, given the handler's current holes
std::map<std::string, int64_t> SolveHoles(const Template& t, const Condition& c)
{
    const std::string what = "Condition " + std::to_string(c.index) + " (" + c.name + ") can't be written to the ROM: ";
    const YAML::Node pattern = YAML::Load(t.pattern);
    const YAML::Node have = CanonicalNode(c);
    Env vars;
    std::string why;
    if (!Bind(pattern, have, vars, "", why))
    {
        throw std::runtime_error(what + "a ROM's code can only take new values, and its code (" + t.name + ") tests\n" + t.pattern +
            "while it is different: " + why + ". Change it in a disassembly project or an assets archive.");
    }
    std::map<std::string, int64_t> holes;
    Env env = vars;
    for (const auto& [hole, kind] : t.holes)
    {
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
            throw std::logic_error(t.name + "'s hole " + hole + " is given a list");
        }
        const auto [lo, hi] = HoleRange(kind);
        if (v.n < lo || v.n > hi)
        {
            throw std::runtime_error(what + StrPrintf("its code (%s) holds %s in %s: %lld doesn't fit", t.name.c_str(), hole.c_str(),
                HoleWhat(kind), static_cast<long long>(v.n)));
        }
        holes[hole] = v.n;
        env[hole] = v;
    }
    for (const auto& [expr, reason] : t.where)
    {
        if (Eval(expr, env).n == 0)
        {
            throw std::runtime_error(what + "its code (" + t.name + ") " + reason);
        }
    }
    // What the code would then hold must read back as the condition
    std::string fail;
    const auto back = FromHoles(t, c.index, c.name, holes, &fail);
    if (!back)
    {
        throw std::runtime_error(what + "its code (" + t.name + ") " + fail);
    }
    if (ToYaml(Normalise(*back), Names{}) != ToYaml(Normalise(c), Names{}))
    {
        throw std::runtime_error(what + "its code (" + t.name + ") would hold\n" + ToYaml(*back, Names{}) + "instead");
    }
    return holes;
}

struct Layout
{
    uint32_t dispatch = 0;
    uint32_t table = 0;
    std::size_t entries = 0;
    Exits exits;
    uint32_t dead = 0;
    uint32_t section_begin = 0;
    uint32_t section_end = 0;
};

// The fixed code: the dispatcher, its table's extent, the exits and EB_WaitForCondition
Layout CheckFixedCode(const Rom& rom)
{
    namespace S = RomLabels::Script;
    Layout l;
    l.dispatch = rom.get_address(S::CONDITION_DISPATCH);
    l.exits.met = rom.get_address(S::CONDITION_MET);
    l.exits.not_met = rom.get_address(S::CONDITION_NOT_MET);
    l.dead = rom.get_address(S::CONDITION_DEAD);
    const auto section = rom.get_section(S::CONDITION_CODE_SECTION);
    l.section_begin = section.begin;
    l.section_end = section.end;
    // ProcessTriggerAction (triggeractionjumptable.asm): andi.w #$00FF,d0; lsl.w #2,d0;
    // jmp TriggerActionJumpTable(pc,d0.w): its table starts right after it
    CheckBytes(rom, l.dispatch, "0240 00ff e548 4efb 0002", S::CONDITION_DISPATCH);
    l.table = l.dispatch + 10;
    // _met: ori #$01,ccr; rts. _notMet: tst.b d0; rts (triggeractions.asm). The table runs up to them.
    CheckBytes(rom, l.exits.met, "003c 0001 4e75", "_met");
    CheckBytes(rom, l.exits.not_met, "4a00 4e75", "_notMet");
    if (l.exits.met <= l.table || (l.exits.met - l.table) % 4 != 0 || l.dispatch != l.section_begin)
    {
        throw std::runtime_error("the condition dispatch table isn't where this library expects it");
    }
    l.entries = (l.exits.met - l.table) / 4;
    if (l.entries > static_cast<std::size_t>(MAX_ID) + 1)
    {
        throw std::runtime_error("the condition dispatch table has more than 256 entries");
    }
    // EB_WaitForCondition (spritebehaviours.asm:1735-1742): move.b BehavParam(a5),d0;
    // jsr (ProcessTriggerAction).l; bcc.s _wfcRts; bra.w ProcessNextCmdImmediately_2; _wfcRts: rts.
    // Met: the next command in the same tick; not met: the tick ends.
    const uint32_t wait = rom.get_address(S::CONDITION_WAIT_COMMAND);
    const auto b = RomBytes(rom, wait, 16);
    if (Big(b, 0, 4) != 0x102D002A || Big(b, 4, 2) != 0x4EB9 || Big(b, 6, 4) != l.dispatch || Big(b, 10, 2) != 0x6404 ||
        Big(b, 12, 2) != 0x6000 || wait + 14 + static_cast<uint32_t>(static_cast<int16_t>(Big(b, 14, 2))) != rom.get_address(S::CONDITION_WAIT_NEXT) ||
        Big(RomBytes(rom, wait + 16, 2), 0, 2) != 0x4E75)
    {
        throw std::runtime_error(S::CONDITION_WAIT_COMMAND + " at " + Hex(wait) + " isn't the code this library knows");
    }
    return l;
}

// The handler at address: the one template it matches and its holes. Throws naming the id, the
// address and the first line that differs from the nearest template.
HandlerInfo MatchHandler(const Rom& rom, const Layout& l, int id, uint32_t address)
{
    if (address < l.exits.not_met + 4 || address >= l.section_end)
    {
        throw std::runtime_error(StrPrintf("Condition %d's handler at %s is outside the conditions' code", id, Hex(address).c_str()));
    }
    const auto b = RomBytes(rom, address, l.section_end - address);
    std::vector<HandlerInfo> found;
    const Template* nearest = nullptr;
    std::size_t nearest_lines = 0;
    std::string unread; // Templates whose bytes match, and why their patterns can't hold the values
    for (const auto& t : Templates())
    {
        if (t.size > b.size())
        {
            continue;
        }
        std::size_t lines = 0;
        const auto holes = MatchBytes(rom, t, b, address, l.exits, &lines);
        // The bytes match, and the values are ones its pattern holds (e.g. a sprite field's
        // address, not any address)
        std::string why;
        if (holes && FromHoles(t, id, GetFileName(id), *holes, &why))
        {
            found.push_back({ id, address, t.size, t.name, *holes });
        }
        else if (holes)
        {
            unread += (unread.empty() ? "" : "; ") + t.name + ": " + why;
        }
        else if (lines >= nearest_lines)
        {
            nearest = &t;
            nearest_lines = lines;
        }
    }
    if (found.size() == 1)
    {
        return found.front();
    }
    if (found.size() > 1)
    {
        std::string names;
        for (const auto& f : found)
        {
            names += (names.empty() ? "" : ", ") + f.shape;
        }
        throw std::runtime_error(StrPrintf("Condition %d's handler at %s matches more than one template (%s)", id, Hex(address).c_str(), names.c_str()));
    }
    std::string differs;
    if (nearest)
    {
        uint32_t at = address;
        for (std::size_t i = 0; i < nearest_lines && i < nearest->lines.size(); ++i)
        {
            at += static_cast<uint32_t>(nearest->lines[i].size);
        }
        differs = nearest_lines < nearest->lines.size()
            ? StrPrintf(": the nearest, %s, differs at %s (%s)", nearest->name.c_str(), Hex(at).c_str(), nearest->lines[nearest_lines].text.c_str())
            : "";
    }
    if (!unread.empty())
    {
        differs = " (its bytes match templates whose patterns can't hold its values: " + unread + ")";
    }
    throw std::runtime_error(StrPrintf("Condition %d's handler at %s is code this library doesn't know%s", id, Hex(address).c_str(), differs.c_str()));
}

} // namespace

using namespace CodeTemplates;

ConditionMap ReadAsm(const std::vector<std::string>& table_lines, const std::vector<std::string>& handler_lines,
    const std::map<std::string, std::string>& defines)
{
    namespace S = RomLabels::Script;
    // ProcessTriggerAction: andi.w #$00FF,d0; lsl.w #$02,d0; jmp TriggerActionJumpTable(pc,d0.w)
    const auto table_blocks = AsmBlocks(table_lines);
    const auto dispatch = table_blocks.find(S::CONDITION_DISPATCH);
    const auto table = table_blocks.find(S::TRIGGER_ACTION_DISPATCH_LABEL);
    if (dispatch == table_blocks.cend() || table == table_blocks.cend())
    {
        throw std::runtime_error("the disassembly has no " + S::CONDITION_DISPATCH + " and " + S::TRIGGER_ACTION_DISPATCH_LABEL);
    }
    const auto& d = dispatch->second;
    const auto operands = [](const AsmLine& line)
    {
        std::vector<std::string> out;
        for (const auto& o : line.operands)
        {
            out.push_back(CanonicalNumbers(o));
        }
        return out;
    };
    if (d.size() != 3 || d[0].mnemonic != "andi.w" || operands(d[0]) != std::vector<std::string>{ "#255", "d0" } ||
        d[1].mnemonic != "lsl.w" || operands(d[1]) != std::vector<std::string>{ "#2", "d0" } ||
        d[2].mnemonic != "jmp" || d[2].operands != std::vector<std::string>{ S::TRIGGER_ACTION_DISPATCH_LABEL + "(pc,d0.w)" })
    {
        throw std::runtime_error(S::CONDITION_DISPATCH + " isn't the code this library knows");
    }
    if (table->second.empty() || table->second.size() > static_cast<std::size_t>(MAX_ID) + 1)
    {
        throw std::runtime_error(S::TRIGGER_ACTION_DISPATCH_LABEL + " must have 1 to 256 entries");
    }
    const auto blocks = AsmBlocks(handler_lines);
    // The exits (triggeractions.asm): _met: ori #$01,ccr; rts. _notMet: tst.b d0; rts
    {
        const auto first = std::find_if(handler_lines.cbegin(), handler_lines.cend(), [](const std::string& l) { return l.compare(0, 5, "_met:") == 0; });
        const auto second = std::find_if(handler_lines.cbegin(), handler_lines.cend(), [](const std::string& l) { return l.compare(0, 8, "_notMet:") == 0; });
        if (first == handler_lines.cend() || second == handler_lines.cend())
        {
            throw std::runtime_error("the trigger actions have no _met and _notMet");
        }
        const auto code = [&](std::vector<std::string>::const_iterator it, int n)
        {
            std::vector<std::string> out;
            for (++it; it != handler_lines.cend() && static_cast<int>(out.size()) < n; ++it)
            {
                const std::string l = Trim(StripComment(*it));
                if (!l.empty())
                {
                    std::string norm;
                    for (const char c : l)
                    {
                        if (!std::isspace(static_cast<unsigned char>(c))) norm += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                    }
                    out.push_back(CanonicalNumbers(norm));
                }
            }
            return out;
        };
        if (code(first, 2) != std::vector<std::string>{ "ori#1,ccr", "rts" } || code(second, 2) != std::vector<std::string>{ "tst.bd0", "rts" })
        {
            throw std::runtime_error("the trigger actions' _met and _notMet aren't the code this library knows");
        }
    }
    ConditionMap out;
    std::set<std::string> names;
    for (std::size_t i = 0; i < table->second.size(); ++i)
    {
        const int id = static_cast<int>(i);
        const auto& entry = table->second[i];
        if (entry.mnemonic != "bra.w" || entry.operands.size() != 1)
        {
            throw std::runtime_error(StrPrintf("Condition %d's dispatch table entry (line %zu) isn't a bra.w", id, entry.line));
        }
        const std::string& label = entry.operands.front();
        if (label == S::CONDITION_DEAD)
        {
            continue;
        }
        const auto block = blocks.find(label);
        if (block == blocks.cend())
        {
            throw std::runtime_error(StrPrintf("Condition %d's handler, %s, isn't in the trigger actions", id, label.c_str()));
        }
        std::vector<std::pair<const Template*, std::map<std::string, int64_t>>> found;
        const Template* nearest = nullptr;
        std::size_t nearest_lines = 0;
        for (const auto& t : Templates())
        {
            std::size_t lines = 0;
            const auto holes = MatchAsm(t, block->second, defines, {}, &lines);
            if (holes && block->second.size() == t.lines.size() && FromHoles(t, id, GetFileName(id), *holes, nullptr))
            {
                found.emplace_back(&t, *holes);
            }
            else if (lines >= nearest_lines)
            {
                nearest = &t;
                nearest_lines = lines;
            }
        }
        if (found.size() != 1)
        {
            std::string differs;
            if (found.empty() && nearest && nearest_lines < block->second.size())
            {
                const auto& l = block->second[nearest_lines];
                differs = StrPrintf(": the nearest template, %s, differs at line %zu (%s)", nearest->name.c_str(), l.line, l.mnemonic.c_str());
            }
            throw std::runtime_error(StrPrintf("Condition %d's handler, %s, %s%s", id, label.c_str(),
                found.empty() ? "is code this library doesn't know" : "matches more than one template", differs.c_str()));
        }
        std::string why;
        std::string name = GetDefaultName(id);
        if (!names.insert(name).second)
        {
            name = GetFileName(id);
            names.insert(name);
        }
        const auto c = FromHoles(*found.front().first, id, name, found.front().second, &why);
        if (!c)
        {
            throw std::runtime_error(StrPrintf("Condition %d's handler, %s, can't be read: %s", id, label.c_str(), why.c_str()));
        }
        out.emplace(id, *c);
    }
    return out;
}

std::vector<std::string> GetTemplateNames()
{
    std::vector<std::string> names;
    for (const auto& t : Templates())
    {
        names.push_back(t.name);
    }
    return names;
}

std::optional<Condition> ConditionFromHoles(const std::string& shape, int id, const std::string& name,
    const std::map<std::string, int64_t>& holes, std::string* why)
{
    const Template* t = FindTemplate(shape);
    if (!t)
    {
        if (why) *why = "there is no template " + shape;
        return std::nullopt;
    }
    return FromHoles(*t, id, name, holes, why);
}

ConditionMap ReadRom(const Rom& rom, RomCode* code)
{
    const Layout l = CheckFixedCode(rom);
    ConditionMap out;
    RomCode found;
    const auto table = RomBytes(rom, l.table, l.entries * 4);
    for (std::size_t i = 0; i < l.entries; ++i)
    {
        const int id = static_cast<int>(i);
        if (Big(table, i * 4, 2) != 0x6000)
        {
            throw std::runtime_error(StrPrintf("Condition %d's dispatch table entry at %s isn't a bra.w", id, Hex(static_cast<uint32_t>(l.table + i * 4)).c_str()));
        }
        const uint32_t target = static_cast<uint32_t>(l.table + i * 4 + 2) + static_cast<uint32_t>(static_cast<int16_t>(Big(table, i * 4 + 2, 2)));
        if (target == l.dead)
        {
            found.dead.push_back(id);
            continue;
        }
        HandlerInfo h = MatchHandler(rom, l, id, target);
        std::string why;
        const auto c = FromHoles(*FindTemplate(h.shape), id, GetDefaultName(id), h.holes, &why);
        if (!c)
        {
            throw std::runtime_error(StrPrintf("Condition %d's handler at %s (%s) can't be read: %s", id, Hex(target).c_str(), h.shape.c_str(), why.c_str()));
        }
        out.emplace(id, *c);
        found.handlers.emplace(id, h);
    }
    // Names must differ (the labels may repeat one): a repeat keeps its file name
    std::set<std::string> names;
    for (auto& [id, c] : out)
    {
        if (!names.insert(c.name).second)
        {
            c.name = GetFileName(id);
            names.insert(c.name);
        }
    }
    if (code)
    {
        *code = found;
    }
    return out;
}

std::vector<uint8_t> EncodeRom(const Rom& rom, const ConditionMap& conditions)
{
    RomCode code;
    const ConditionMap current = ReadRom(rom, &code);
    const Layout l = CheckFixedCode(rom);
    auto bytes = RomBytes(rom, l.section_begin, l.section_end - l.section_begin);
    for (const auto& [id, c] : current)
    {
        if (conditions.count(id) == 0)
        {
            throw std::runtime_error("Condition " + std::to_string(id) + " (" + c.name + ") can't be removed from the ROM: its code stays, and " +
                "a ROM's code can only take new values. Leave it unused, or remove it in a disassembly project or an assets archive.");
        }
    }
    std::map<uint32_t, std::pair<int, std::map<std::string, int64_t>>> written; // handler address -> the id whose values it holds, and them
    for (const auto& [id, c] : conditions)
    {
        const auto handler = code.handlers.find(id);
        if (handler == code.handlers.cend())
        {
            throw std::runtime_error("Condition " + std::to_string(id) + " (" + c.name + ") can't be written to the ROM: it has no code for " +
                "that id, and a ROM's code can only take new values. Point the script at an existing condition, or add it in a " +
                "disassembly project or an assets archive.");
        }
        if (c.index != id)
        {
            throw std::runtime_error("Condition " + std::to_string(id) + " holds Index " + std::to_string(c.index));
        }
        if (c.lua)
        {
            throw std::runtime_error("Condition " + std::to_string(id) + " (" + c.name + ") can't be written to the ROM: it is written in " +
                "Lua, which only the engine runs. Keep it in an assets archive.");
        }
        Condition plain = c;
        plain.name = current.at(id).name;
        if (ToYaml(Normalise(plain), Names{}) == ToYaml(Normalise(current.at(id)), Names{}))
        {
            continue;
        }
        const HandlerInfo& h = handler->second;
        const Template& t = *FindTemplate(h.shape);
        const auto holes = SolveHoles(t, c);
        const auto [it, inserted] = written.emplace(h.address, std::make_pair(id, holes));
        if (!inserted)
        {
            if (it->second.second != holes)
            {
                throw std::runtime_error("Conditions " + std::to_string(it->second.first) + " and " + std::to_string(id) +
                    " share their code in the ROM: they can't take different values");
            }
            continue;
        }
        std::size_t offset = h.address - l.section_begin;
        for (const auto& line : t.lines)
        {
            for (const auto& token : line.tokens)
            {
                if (token.type == Token::Type::HOLE)
                {
                    EncodeHole(token.kind, holes.at(token.name), bytes, offset);
                }
                offset += token.Size();
            }
        }
    }
    // After the write, reading gives back what was written, each id (handlers shared by ids included)
    for (const auto& [id, c] : conditions)
    {
        const HandlerInfo& h = code.handlers.at(id);
        const std::vector<uint8_t> handler(bytes.begin() + (h.address - l.section_begin), bytes.end());
        std::size_t lines = 0;
        const auto holes = MatchBytes(rom, *FindTemplate(h.shape), handler, h.address, l.exits, &lines);
        const auto back = holes ? FromHoles(*FindTemplate(h.shape), id, c.name, *holes, nullptr) : std::nullopt;
        Condition plain = c;
        if (!back || ToYaml(Normalise(*back), Names{}) != ToYaml(Normalise(plain), Names{}))
        {
            throw std::runtime_error("Condition " + std::to_string(id) + " (" + c.name + ") can't be written to the ROM: its code is shared " +
                "with another condition's, which would change it");
        }
    }
    return bytes;
}

} // namespace Conditions
} // namespace Landstalker
