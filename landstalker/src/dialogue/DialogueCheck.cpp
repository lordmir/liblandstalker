// Check, Reach and the other whole-data queries of Dialogue.h

#include <landstalker/dialogue/Dialogue.h>

#include <landstalker/misc/Utils.h>

#include <deque>
#include <set>
#include <stdexcept>
#include <tuple>

namespace Landstalker {
namespace Dialogue {

namespace {

[[noreturn]] void Refuse(const std::string& where, const std::string& why)
{
    throw std::runtime_error(where + ": " + why);
}

bool IsBuiltin(const std::string& name)
{
    return name == CLEAR_TEXTBOX || name == GAIN_ITEM;
}

// The statement's actions run through RunTextCmd: each Jump starts a run of its own
std::vector<const Action*> RunActions(const Statement& s)
{
    std::vector<const Action*> a;
    for (const auto& x : s.actions)
    {
        a.push_back(&x);
    }
    for (const auto& r : s.progress)
    {
        a.push_back(&r.action);
    }
    return a;
}

// The labels control goes to besides the next statement
std::vector<std::string> Targets(const Statement& s)
{
    switch (s.kind)
    {
    case Statement::Kind::BRANCH:
    case Statement::Kind::IF:
    case Statement::Kind::ASK:
    case Statement::Kind::REMOVE_GOLD:
        return s.label.empty() ? std::vector<std::string>{} : std::vector<std::string>{ s.label };
    case Statement::Kind::CALL: return { s.label2 };
    default: return {};
    }
}

const Operand* ReadsLocal(const Statement& s)
{
    const Operand* o = nullptr;
    switch (s.kind)
    {
    case Statement::Kind::IF: o = s.test.kind == Test::Kind::FLAG_WORD ? nullptr : &s.test.operand; break;
    case Statement::Kind::SET_FLAG:
    case Statement::Kind::REMOVE_GOLD:
    case Statement::Kind::ANSWER:
    case Statement::Kind::REMOVE_STATUS: o = &s.operand; break;
    default: return nullptr;
    }
    return o && o->kind == Operand::Kind::LOCAL ? o : nullptr;
}

bool WritesD0(const Statement& s)
{
    switch (s.kind)
    {
    case Statement::Kind::LET: return true;
    case Statement::Kind::IF: return s.test.kind != Test::Kind::FLAG_WORD && s.test.operand.kind != Operand::Kind::LOCAL;
    case Statement::Kind::SET_FLAG:
    case Statement::Kind::REMOVE_STATUS:
    case Statement::Kind::REMOVE_GOLD: return s.operand.kind != Operand::Kind::LOCAL;
    case Statement::Kind::ISLAND_MAP:
    case Statement::Kind::SHOP_ITEM_TEXT: return true;
    default: return false;
    }
}

// The file each function list is written to (AllToYaml)
const char* const LIST_FILES[4] = { CHARACTERS_FILE, CUTSCENES_FILE, SHOPS_FILE, SHOPS_FILE };

struct Where
{
    const Function* f;
    int list;
    std::size_t index; // in the list
};

class Index
{
public:
    explicit Index(const DialogueData& d) : data(d)
    {
        const std::vector<Function>* lists[4] = { &d.character_functions, &d.cutscene_functions, &d.shop_functions,
            &d.special_item_functions };
        for (int l = 0; l < 4; ++l)
        {
            for (std::size_t i = 0; i < lists[l]->size(); ++i)
            {
                const Function& f = (*lists[l])[i];
                if (!by_name.insert({ f.name, { &f, l, i } }).second)
                {
                    Refuse(std::string(LIST_FILES[l]) + " " + f.name, "two functions have this name");
                }
                if (IsBuiltin(f.name))
                {
                    Refuse(std::string(LIST_FILES[l]) + " " + f.name, "is a builtin routine's name");
                }
            }
            this->lists[l] = lists[l];
        }
    }

    // The function as messages name it: its file and name
    std::string Name(const std::string& name) const
    {
        const auto it = by_name.find(name);
        return it == by_name.cend() ? name : std::string(LIST_FILES[it->second.list]) + " " + name;
    }

    const Function* Find(const std::string& name) const
    {
        const auto it = by_name.find(name);
        return it == by_name.cend() ? nullptr : it->second.f;
    }

    const DialogueData& data;
    std::map<std::string, Where> by_name;
    const std::vector<Function>* lists[4];
};

// The entries: every action the tables, records and statements run
std::vector<std::pair<std::string, Action>> Entries(const DialogueData& d)
{
    std::vector<std::pair<std::string, Action>> e;
    for (std::size_t i = 0; i < d.characters.size(); ++i)
    {
        e.push_back({ StrPrintf("%s Table[%d]", CHARACTERS_FILE, static_cast<int>(i)), d.characters[i] });
    }
    for (std::size_t i = 0; i < d.cutscenes.size(); ++i)
    {
        e.push_back({ StrPrintf("%s Table[0x%03X]", CUTSCENES_FILE, static_cast<int>(i)), d.cutscenes[i] });
    }
    for (std::size_t i = 0; i < d.shops.size(); ++i)
    {
        const auto& s = d.shops[i];
        for (const Action* a : { &s.on_enter, &s.on_leave, &s.on_pick_up, &s.on_put_down, &s.on_steal })
        {
            e.push_back({ StrPrintf("%s Shops[%d]", SHOPS_FILE, static_cast<int>(i)), *a });
        }
    }
    for (std::size_t i = 0; i < d.special_items.size(); ++i)
    {
        for (const auto& [offset, c] : d.special_items[i].columns)
        {
            if (c.action)
            {
                e.push_back({ StrPrintf("%s SpecialItems[%d] column 0x%02X", SHOPS_FILE, static_cast<int>(i), static_cast<int>(offset)), *c.action });
            }
        }
    }
    const auto& es = d.rules.error_scripts;
    for (const uint16_t id : { es.room, es.slot, es.speaker, es.progress, es.shop })
    {
        e.push_back({ std::string(RULES_FILE) + " ErrorScripts", Action::Script(id) });
    }
    return e;
}

// ---- The paths' state: the local d0 holds, its value, the registers saved ----

struct State
{
    std::string local;
    std::optional<int64_t> d0;
    std::vector<uint16_t> saved;
    bool called = false;
    bool result = false;

    bool operator<(const State& o) const
    {
        return std::tie(local, d0, saved, called, result) < std::tie(o.local, o.d0, o.saved, o.called, o.result);
    }
};

class Flow
{
public:
    explicit Flow(const Index& index) : m_index(index) {}

    void Run(const std::string& function, const State& start)
    {
        std::deque<std::tuple<const Function*, std::size_t, State>> queue;
        const Function* f = m_index.Find(function);
        if (!f)
        {
            return;
        }
        queue.push_back({ f, 0, start });
        while (!queue.empty())
        {
            auto [fn, i, st] = queue.front();
            queue.pop_front();
            if (!m_seen.insert({ fn->name, i, st }).second)
            {
                continue;
            }
            if (m_seen.size() > 200000)
            {
                Refuse(m_index.Name(fn->name), "the paths through the functions are too many to check");
            }
            if (fn->raw)
            {
                continue;
            }
            if (i >= fn->statements.size())
            {
                const Function* next = m_index.Find(fn->falls_into);
                if (next)
                {
                    queue.push_back({ next, 0, st });
                }
                continue;
            }
            const Statement& s = fn->statements[i];
            const std::string at = m_index.Name(fn->name) + StrPrintf(" statement %d", static_cast<int>(i));
            if (const Operand* local = ReadsLocal(s))
            {
                if (st.local != local->local)
                {
                    Refuse(at, "reads the local " + local->local + " on a path with no Let for it" +
                        (st.local.empty() ? std::string() : " (d0 holds " + st.local + ")"));
                }
            }
            if (s.kind == Statement::Kind::TAKE_ITEM && st.d0 != s.operand.value)
            {
                Refuse(at, StrPrintf("TakeItem 0x%02X: the item is the d0 the code before it loaded, ", static_cast<int>(s.operand.value)) +
                    (st.d0 ? StrPrintf("0x%02X", static_cast<int>(*st.d0)) : std::string("none")) + " on a path");
            }
            State next = st;
            if (s.kind == Statement::Kind::LET)
            {
                next.local = s.name;
                next.d0 = s.flag ? (s.operand.value ? 0xFF : 0) : s.operand.value;
            }
            else if (WritesD0(s))
            {
                next.local.clear();
                next.d0.reset();
                if (s.kind == Statement::Kind::IF && s.test.operand.kind == Operand::Kind::NUMBER)
                {
                    next.d0 = s.test.operand.value;
                }
                else if (s.operand.kind == Operand::Kind::NUMBER && s.kind != Statement::Kind::SHOP_ITEM_TEXT)
                {
                    next.d0 = s.operand.value;
                }
            }
            if (s.kind == Statement::Kind::IF || s.kind == Statement::Kind::ANSWER)
            {
                next.result = true;
            }
            if (s.kind == Statement::Kind::SAVE)
            {
                next.saved.push_back(s.registers);
            }
            if (s.kind == Statement::Kind::RESTORE)
            {
                if (next.saved.empty() || next.saved.back() != s.registers)
                {
                    Refuse(at, "restores registers no Save on its path pushed");
                }
                next.saved.pop_back();
            }
            if (s.kind == Statement::Kind::END_GAME)
            {
                continue;
            }
            if (s.kind == Statement::Kind::RETURN || s.kind == Statement::Kind::PROGRESS || s.kind == Statement::Kind::PRICE_MESSAGE ||
                s.kind == Statement::Kind::SHOP)
            {
                if (!next.saved.empty())
                {
                    Refuse(at, "returns with registers saved and not restored");
                }
                if (next.called && !next.result && s.kind == Statement::Kind::RETURN)
                {
                    Refuse(at, "returns to a Call without a result (an If or an Answer on its path)");
                }
                continue;
            }
            for (const auto& t : Targets(s))
            {
                const Function* to = m_index.Find(t);
                if (to)
                {
                    queue.push_back({ to, 0, next });
                }
            }
            if (s.kind != Statement::Kind::BRANCH)
            {
                queue.push_back({ fn, i + 1, next });
            }
        }
    }

private:
    const Index& m_index;
    std::set<std::tuple<std::string, std::size_t, State>> m_seen;
};

void CheckRun(const DialogueData& d, uint16_t id, const std::string& where)
{
    if (id >= d.script.size())
    {
        Refuse(where, StrPrintf("ScriptID 0x%03X is past the Script blob (%d words)", id, static_cast<int>(d.script.size())));
    }
    for (std::size_t i = id; i < d.script.size(); ++i)
    {
        if (d.script[i].end)
        {
            return;
        }
    }
    Refuse(where, StrPrintf("ScriptID 0x%03X runs past the Script blob's end (no End)", id));
}

void CheckAction(const DialogueData& d, const Index& index, const Action& a, const std::string& where)
{
    if (a.kind == Action::Kind::SCRIPT)
    {
        CheckRun(d, a.script, where);
    }
    else if (!IsBuiltin(a.function) && !index.Find(a.function))
    {
        Refuse(where, "Jump " + a.function + " names no function");
    }
}

std::vector<std::string> Successors(const Function& f)
{
    std::vector<std::string> next;
    for (const auto& s : f.statements)
    {
        for (const Action* a : RunActions(s))
        {
            if (a->kind == Action::Kind::JUMP && !IsBuiltin(a->function))
            {
                next.push_back(a->function);
            }
        }
        for (const auto& t : Targets(s))
        {
            next.push_back(t);
        }
        if (s.kind == Statement::Kind::CALL)
        {
            next.push_back(s.label);
        }
    }
    if (!f.falls_into.empty())
    {
        next.push_back(f.falls_into);
    }
    return next;
}

} // namespace

std::vector<std::string> Reach(const DialogueData& data, const Action& entry)
{
    std::vector<std::string> order;
    if (entry.kind != Action::Kind::JUMP || IsBuiltin(entry.function))
    {
        return order;
    }
    const auto by_name = data.FunctionsByName();
    std::set<std::string> seen;
    std::deque<std::string> queue{ entry.function };
    while (!queue.empty())
    {
        const auto name = queue.front();
        queue.pop_front();
        const auto it = by_name.find(name);
        if (it == by_name.cend() || !seen.insert(name).second)
        {
            continue;
        }
        order.push_back(name);
        for (const auto& n : Successors(*it->second))
        {
            queue.push_back(n);
        }
    }
    return order;
}

std::vector<std::string> Unreachable(const DialogueData& data)
{
    std::set<std::string> reached;
    for (const auto& [where, a] : Entries(data))
    {
        for (const auto& n : Reach(data, a))
        {
            reached.insert(n);
        }
    }
    std::vector<std::string> out;
    for (const auto* list : { &data.character_functions, &data.cutscene_functions, &data.shop_functions, &data.special_item_functions })
    {
        for (const auto& f : *list)
        {
            if (!reached.count(f.name))
            {
                out.push_back("function " + f.name + ": no table entry, shop or special record reaches it");
            }
        }
    }
    return out;
}

std::optional<std::string> FirstRaw(const DialogueData& data)
{
    const std::vector<Function>* lists[4] = { &data.character_functions, &data.cutscene_functions, &data.shop_functions,
        &data.special_item_functions };
    for (int l = 0; l < 4; ++l)
    {
        for (const auto& f : *lists[l])
        {
            if (f.raw)
            {
                return std::string(LIST_FILES[l]) + " " + f.name;
            }
        }
    }
    return std::nullopt;
}

void Check(const DialogueData& data)
{
    for (const auto& problem : { SpellBookProblem(data.rules.spell_book), CurePaletteProblem(data.rules.cure_palette) })
    {
        if (problem)
        {
            Refuse("dialogue/rules.yaml", *problem);
        }
    }
    const Index index(data);
    // The blob
    for (std::size_t i = 0; i < data.script.size(); ++i)
    {
        std::string why;
        if (!EncodeWord(data.script[i], static_cast<uint16_t>(data.rules.strings_begin), &why))
        {
            Refuse(StrPrintf("dialogue/script.yaml word 0x%04X", static_cast<int>(i)), why);
        }
    }
    if (data.script.size() > 0x7FFF)
    {
        Refuse("dialogue/script.yaml", "holds more words than a ScriptID can name");
    }
    // The entries
    for (const auto& [where, a] : Entries(data))
    {
        CheckAction(data, index, a, where);
    }
    // The functions
    for (int l = 0; l < 4; ++l)
    {
        const auto& list = *index.lists[l];
        for (std::size_t i = 0; i < list.size(); ++i)
        {
            const Function& f = list[i];
            const std::string next = i + 1 < list.size() ? list[i + 1].name : std::string();
            if (!f.raw)
            {
                for (std::size_t k = 0; k < f.statements.size(); ++k)
                {
                    const Statement& s = f.statements[k];
                    const std::string at = index.Name(f.name) + StrPrintf(" statement %d", static_cast<int>(k));
                    if (k + 1 < f.statements.size() && (s.Ends() || s.kind == Statement::Kind::BRANCH))
                    {
                        Refuse(at, "ends the function, but statements follow it (start a function for them)");
                    }
                    std::size_t want = 0;
                    switch (s.kind)
                    {
                    case Statement::Kind::ACTION: want = 1; break;
                    case Statement::Kind::QUESTION: want = 3; break;
                    case Statement::Kind::SET_FLAG_ONCE:
                    case Statement::Kind::CHECK_FLAG:
                    case Statement::Kind::CHURCH: want = 2; break;
                    case Statement::Kind::SHOP: want = 4; break;
                    case Statement::Kind::BY_ARTICLE: want = ARTICLE_FORMS; break;
                    case Statement::Kind::PRICE_MESSAGE: want = s.actions.size() == ARTICLE_FORMS ? ARTICLE_FORMS : 1; break;
                    case Statement::Kind::RANDOM_ACTION: want = s.actions.empty() ? 1 : s.actions.size(); break;
                    default: break;
                    }
                    if (s.actions.size() != want)
                    {
                        Refuse(at, StrPrintf("holds %d actions, not %d", static_cast<int>(s.actions.size()), static_cast<int>(want)));
                    }
                    if (s.kind == Statement::Kind::PROGRESS && s.progress.empty())
                    {
                        Refuse(at, "has no record");
                    }
                    for (const Action* a : RunActions(s))
                    {
                        CheckAction(data, index, *a, at);
                    }
                    for (const auto& t : Targets(s))
                    {
                        if (!index.Find(t))
                        {
                            Refuse(at, t + " names no function");
                        }
                    }
                    if (s.kind == Statement::Kind::CALL && !index.Find(s.label))
                    {
                        Refuse(at, "Call " + s.label + " names no function");
                    }
                    for (const auto& r : s.progress)
                    {
                        if (r.quest > 7)
                        {
                            Refuse(at, "a quest past the eight progress bytes");
                        }
                    }
                }
            }
            const bool ends = f.raw || (!f.statements.empty() && (f.statements.back().Ends() || f.statements.back().kind == Statement::Kind::BRANCH));
            if (!f.falls_into.empty())
            {
                if (f.falls_into != next)
                {
                    Refuse(index.Name(f.name), "FallsInto " + f.falls_into + " isn't the next function (" + (next.empty() ? "none" : next) + ")");
                }
                if (!f.raw && ends)
                {
                    Refuse(index.Name(f.name), "ends, but has FallsInto");
                }
            }
            else if (!ends)
            {
                Refuse(index.Name(f.name), "doesn't end (Return, Branch, ...) and has no FallsInto");
            }
        }
    }
    // The paths: locals, saves, results
    {
        Flow flow(index);
        std::set<std::string> started;
        for (const auto& [where, a] : Entries(data))
        {
            if (a.kind == Action::Kind::JUMP && !IsBuiltin(a.function) && started.insert(a.function).second)
            {
                flow.Run(a.function, State{});
            }
        }
        for (int l = 0; l < 4; ++l)
        {
            for (const auto& f : *index.lists[l])
            {
                for (const auto& s : f.statements)
                {
                    for (const Action* a : RunActions(s))
                    {
                        if (a->kind == Action::Kind::JUMP && !IsBuiltin(a->function))
                        {
                            flow.Run(a->function, State{});
                        }
                    }
                    if (s.kind == Statement::Kind::CALL)
                    {
                        State st;
                        st.called = true;
                        flow.Run(s.label, st);
                    }
                }
            }
        }
    }
    // The special records: the columns trap #2 names and the bytes their functions read
    for (std::size_t i = 0; i < data.special_items.size(); ++i)
    {
        const auto& item = data.special_items[i];
        const std::string where = StrPrintf("%s SpecialItems[%d]", SHOPS_FILE, static_cast<int>(i));
        if (item.columns.empty())
        {
            Refuse(where, "has no column");
        }
        const int64_t length = item.columns.rbegin()->first + 2;
        for (int64_t off = SPECIAL_HEAD_SIZE; off < length; off += 2)
        {
            if (!item.columns.count(off))
            {
                Refuse(where, StrPrintf("has no column 0x%02X: a record's columns are contiguous", static_cast<int>(off)));
            }
        }
        if (item.item < 0 || item.item > 0x7F)
        {
            Refuse(where, "Item must be 0 to 0x7F");
        }
        std::set<std::string> reached;
        for (const auto& [offset, c] : item.columns)
        {
            if (c.action)
            {
                for (const auto& n : Reach(data, *c.action))
                {
                    reached.insert(n);
                }
            }
        }
        const auto functions = data.FunctionsByName();
        for (const auto& name : reached)
        {
            for (const auto& s : functions.at(name)->statements)
            {
                if (s.kind == Statement::Kind::RECORD_ACTION)
                {
                    const auto c = item.columns.find(s.operand.value);
                    if (c == item.columns.cend() || !c->second.action)
                    {
                        Refuse(where, StrPrintf("%s's CustomItemAction 0x%02X names no action column of the record", name.c_str(),
                            static_cast<int>(s.operand.value)));
                    }
                }
                const Operand* operands[] = { &s.operand, &s.test.operand };
                for (const Operand* o : operands)
                {
                    if (o->kind == Operand::Kind::RECORD && o->value >= length)
                    {
                        Refuse(where, StrPrintf("%s reads the record's byte 0x%02X, past its end", name.c_str(), static_cast<int>(o->value)));
                    }
                }
            }
        }
    }
    // The shops
    for (std::size_t i = 0; i < data.shops.size(); ++i)
    {
        const auto& s = data.shops[i];
        if (s.room < 0 || s.room > 0x7FFF || s.item_markup < 0 || s.item_markup > 0xFF || s.lifestock_markup < 0 || s.lifestock_markup > 0xFF)
        {
            Refuse(StrPrintf("%s Shops[%d]", SHOPS_FILE, static_cast<int>(i)), "a room or markup out of range");
        }
    }
    // The progress lists
    int64_t quest = -1;
    for (const auto& q : data.progress)
    {
        if (q.quest <= quest || q.quest > 7)
        {
            Refuse("dialogue/progress.yaml", "the quests must ascend, from 0 to 7");
        }
        quest = q.quest;
        for (const auto& f : q.flags)
        {
            if (f.flag < 0 || f.flag > 0x7FFF || f.progress < 0 || f.progress > 0xFF)
            {
                Refuse("dialogue/progress.yaml", StrPrintf("quest %d: a flag or progress out of range", static_cast<int>(q.quest)));
            }
        }
    }
    if (data.rules.special_actions.size() > INDIRECT_ARGUMENT - SPECIAL_BASE)
    {
        Refuse("dialogue/rules.yaml", "too many special actions");
    }
    // The article forms index the offset tables' words (GetItemStringCommon's move.w (a0,d0.w): an
    // odd form is an address error, one past a table reads the code after it)
    if (data.item_articles.empty() != data.item_found_offsets.empty() || data.item_articles.empty() != data.item_use_offsets.empty())
    {
        Refuse("strings/item_articles.yaml", "the articles and the two offset tables come together");
    }
    for (std::size_t i = 0; i < data.item_articles.size(); ++i)
    {
        const uint8_t form = data.item_articles[i];
        if (form % 2 || form / 2u >= data.item_found_offsets.size() || form / 2u >= data.item_use_offsets.size())
        {
            Refuse(StrPrintf("strings/item_articles.yaml Articles[%d]", static_cast<int>(i)),
                "must be even and name a word of FoundStringOffsets and UseStringOffsets");
        }
    }
}

} // namespace Dialogue
} // namespace Landstalker
