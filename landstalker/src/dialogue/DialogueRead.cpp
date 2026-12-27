#include "DialogueProgram.h"

#include <landstalker/misc/Utils.h>

#include <algorithm>
#include <deque>

namespace Landstalker {
namespace Dialogue {
namespace Detail {

// The RAM the modules' code addresses (ram.inc: the same in every release)
constexpr int64_t RAM_FLAGS = 0xFF1000;
constexpr int64_t RAM_CURRENT_TEXT_ITEM = 0xFF1196;
constexpr int64_t RAM_PRINT_NUMBER = 0xFF1878;
constexpr int64_t RAM_SHOP_ITEM = 0xFF1903;
constexpr int64_t RAM_YES_NO = 0xFF1904;
constexpr int64_t RAM_PENDING_CUTSCENE = 0xFF1926;

// ---------------------------------------------------------------------------------------------
// Streams and slots

std::optional<uint8_t> Stream::PeekByte() const
{
    if (AtEnd() || m_p.insns[m_insns[m_i]].kind != Insn::DATA)
    {
        return std::nullopt;
    }
    return m_p.insns[m_insns[m_i]].bytes[m_byte];
}

std::optional<int64_t> Stream::Take(int n, Slot& slot)
{
    int64_t v = 0;
    slot = Slot();
    slot.kind = n == 1 ? Slot::BYTE : n == 2 ? Slot::WORD : Slot::LONG;
    int part_insn = -1, part_field = -1;
    for (int k = 0; k < n; ++k)
    {
        if (AtEnd() || m_p.insns[m_insns[m_i]].kind != Insn::DATA)
        {
            return std::nullopt;
        }
        const int idx = m_insns[m_i];
        const Insn& d = m_p.insns[idx];
        if (k == 0)
        {
            slot.address = static_cast<uint32_t>(d.address + m_byte);
        }
        v = (v << 8) | d.bytes[m_byte];
        if (!d.byte_field.empty())
        {
            const int field = d.byte_field[m_byte];
            if (idx != part_insn || field != part_field)
            {
                int first = 0;
                for (std::size_t b = 0; b < m_byte; ++b)
                {
                    first += d.byte_field[b] == field;
                }
                slot.parts.push_back({ idx, field, d.field_size[field], first, 0 });
                part_insn = idx;
                part_field = field;
            }
            ++slot.parts.back().count;
        }
        if (++m_byte >= d.bytes.size())
        {
            m_byte = 0;
            ++m_i;
        }
    }
    if (!m_p.rom)
    {
        int total = 0;
        for (const auto& part : slot.parts)
        {
            total += part.count;
        }
        if (total != n)
        {
            slot.kind = Slot::NONE;
        }
    }
    return v;
}

int Stream::TakeAction()
{
    if (!AtAction())
    {
        return -1;
    }
    return m_insns[m_i++];
}

Slot OperandSlot(const Program& p, int insn, int op, int64_t value_offset)
{
    Slot slot;
    const Insn& i = p.insns[insn];
    const Opnd& o = i.ops[op];
    slot.value_offset = value_offset;
    if (p.rom)
    {
        slot.address = i.address + o.ext_offset;
        switch (o.ext_size)
        {
        case 1: slot.kind = i.mnemonic == "moveq" ? Slot::QUICK : Slot::BYTE; break;
        case 2: slot.kind = Slot::WORD; break;
        case 4: slot.kind = Slot::LONG; break;
        default: slot.kind = Slot::NONE; break;
        }
        slot.sign = i.mnemonic == "moveq" || o.kind == Opnd::DISP;
        return slot;
    }
    slot.parts.push_back({ insn, op, 0 });
    const std::string& t = o.text;
    switch (o.kind)
    {
    case Opnd::IMM:
        slot.kind = i.mnemonic == "moveq" ? Slot::QUICK : i.mnemonic.size() > 2 && i.mnemonic.back() == 'l' ? Slot::LONG :
            i.mnemonic.size() > 2 && i.mnemonic.back() == 'b' ? Slot::BYTE : Slot::WORD;
        slot.prefix = "#";
        break;
    case Opnd::DISP:
    {
        const auto open = t.rfind('(');
        slot.kind = Slot::WORD;
        slot.sign = true;
        slot.suffix = t.substr(open);
        break;
    }
    case Opnd::ABS:
    {
        const auto plus = t.find('+');
        const auto close = t.rfind(')');
        if (plus != std::string::npos && close != std::string::npos && close > plus)
        {
            slot.kind = Slot::LONG;
            slot.prefix = t.substr(0, plus + 1);
            slot.suffix = t.substr(close);
        }
        break;
    }
    default:
        break;
    }
    return slot;
}

Slot ActionSlot(const Program& p, int insn)
{
    Slot slot;
    slot.kind = Slot::ACTION;
    const Insn& i = p.insns[insn];
    if (p.rom)
    {
        slot.address = i.address;
        slot.base = i.base;
    }
    else
    {
        slot.parts.push_back({ insn, -1, 2 });
    }
    return slot;
}

namespace {

// ---------------------------------------------------------------------------------------------
// The statements' idioms

std::string LocRef(int loc)
{
    return StrPrintf("#%d", loc);
}

struct Match
{
    Statement st;
    int next = 0;
    std::vector<std::pair<std::string, Slot>> slots;
    std::string form;
    int table = -1;
};

class Matcher
{
public:
    Matcher(const Program& p, int begin, int end) : m_p(p), m_begin(begin), m_end(end) {}

    std::optional<Match> At(int k) const
    {
        using F = std::optional<Match> (Matcher::*)(int) const;
        static const F matchers[] = { &Matcher::Trap, &Matcher::InlineCall, &Matcher::IslandMap, &Matcher::RandomAction,
            &Matcher::If, &Matcher::FlagWord, &Matcher::Ask, &Matcher::Answer, &Matcher::SetFlag, &Matcher::Queue,
            &Matcher::Call, &Matcher::RemoveGold, &Matcher::TakeItem, &Matcher::SetNumber, &Matcher::ShopItemText,
            &Matcher::ByArticle, &Matcher::RemoveStatus, &Matcher::Consume, &Matcher::Simple, &Matcher::SaveRestore,
            &Matcher::Let, &Matcher::BranchReturn };
        for (const F f : matchers)
        {
            if (auto m = (this->*f)(k))
            {
                return m;
            }
        }
        return std::nullopt;
    }

private:
    const Insn* I(int j) const { return j >= m_begin && j < m_end ? &m_p.insns[j] : nullptr; }
    bool Code(int j, const char* mnemonic = nullptr) const
    {
        const Insn* i = I(j);
        return i && i->kind == Insn::CODE && (!mnemonic || i->mnemonic == mnemonic);
    }
    bool Call(int j, const char* routine) const
    {
        const Insn* i = I(j);
        return Code(j) && (i->mnemonic == "bsr" || i->mnemonic == "jsr") && i->ops.size() == 1 && i->ops[0].kind == Opnd::TARGET &&
            i->ops[0].loc < 0 && i->ops[0].symbol == routine;
    }
    bool Jump(int j, const char* routine) const
    {
        const Insn* i = I(j);
        return Code(j, "jmp") && i->ops.size() == 1 && i->ops[0].kind == Opnd::TARGET && i->ops[0].loc < 0 && i->ops[0].symbol == routine;
    }
    char CallForm(int j) const
    {
        const Insn& i = m_p.insns[j];
        if (i.mnemonic == "bsr" || (i.mnemonic.size() == 3 && i.mnemonic[0] == 'b'))
        {
            return i.branch ? i.branch : '-';
        }
        if (!m_p.rom && i.ops[0].text.find('(') == std::string::npos)
        {
            return 'J';
        }
        return 'j';
    }
    // A branch to a function: its instruction
    int Branch(int j, const char* mnemonic) const
    {
        const Insn* i = I(j);
        if (Code(j, mnemonic) && i->ops.size() == 1 && i->ops[0].kind == Opnd::TARGET && i->ops[0].loc >= 0)
        {
            return i->ops[0].loc;
        }
        return -1;
    }
    bool IsD0(const Opnd& o) const { return o.kind == Opnd::DREG && o.reg == 0; }
    bool IsAbs(const Opnd& o, int64_t address) const { return o.kind == Opnd::ABS && o.value == address; }
    std::optional<int64_t> LoadD0(int j) const
    {
        const Insn* i = I(j);
        if ((Code(j, "move.w") || Code(j, "moveq")) && i->ops.size() == 2 && i->ops[0].kind == Opnd::IMM && IsD0(i->ops[1]))
        {
            return i->ops[0].value;
        }
        return std::nullopt;
    }
    char LoadForm(int j) const { return m_p.insns[j].mnemonic == "moveq" ? 'q' : 'w'; }
    Action ActionOf(int j) const
    {
        const Insn& a = m_p.insns[j];
        if (a.script)
        {
            return Action::Script(static_cast<uint16_t>(a.script_id));
        }
        return Action::Jump(a.loc >= 0 ? LocRef(a.loc) : a.routine);
    }
    std::vector<int> Rest(int j) const
    {
        std::vector<int> v;
        for (int i = j; i < m_end; ++i)
        {
            v.push_back(i);
        }
        return v;
    }
    Match Make(Statement::Kind kind, int next) const
    {
        Match m;
        m.st.kind = kind;
        m.next = next;
        return m;
    }
    void AddAction(Match& m, int j, int field) const
    {
        m.st.actions.push_back(ActionOf(j));
        m.slots.push_back({ StrPrintf("a%d", field), ActionSlot(m_p, j) });
    }

    std::optional<Match> Trap(int k) const
    {
        if (!Code(k, "trap"))
        {
            return std::nullopt;
        }
        const int64_t n = m_p.insns[k].ops[0].value;
        if (n == 1)
        {
            const Insn* a = I(k + 1);
            if (!a || a->kind != Insn::ACTION)
            {
                return std::nullopt;
            }
            Match m = Make(Statement::Kind::ACTION, k + 2);
            AddAction(m, k + 1, 0);
            return m;
        }
        if (n == 0 || n == 2)
        {
            Stream s(m_p, Rest(k + 1), "");
            Slot slot;
            const auto v = s.Take(2, slot);
            if (!v || !s.Whole())
            {
                return std::nullopt;
            }
            Match m = Make(n == 0 ? Statement::Kind::PLAY_SOUND : Statement::Kind::RECORD_ACTION, k + 1 + static_cast<int>(s.Used()));
            m.st.operand = Operand::Number(*v);
            m.slots.push_back({ "op", slot });
            return m;
        }
        return std::nullopt;
    }

    std::optional<Match> InlineCall(int k) const
    {
        struct Kind
        {
            const char* routine;
            Statement::Kind kind;
            int words;     // inline data words before the actions
            int actions;   // -1: all that follow (DisplayItemPriceMessage), -2: progress records
        };
        static const Kind kinds[] = {
            { "ScriptSleep", Statement::Kind::SLEEP, 1, 0 },
            { "HandleYesNoPrompt", Statement::Kind::QUESTION, 0, 3 },
            { "SetFlagBitOnTalking", Statement::Kind::SET_FLAG_ONCE, 1, 2 },
            { "CheckFlagAndDisplayMessage", Statement::Kind::CHECK_FLAG, 1, 2 },
            { "HandleProgressDependentDialogue", Statement::Kind::PROGRESS, 0, -2 },
            { "DisplayItemPriceMessage", Statement::Kind::PRICE_MESSAGE, 0, -1 },
            { "HandleShopInteraction", Statement::Kind::SHOP, 0, 4 },
            { "HandleChurchInteraction", Statement::Kind::CHURCH, 0, 2 },
        };
        for (const auto& kind : kinds)
        {
            if (!Call(k, kind.routine))
            {
                continue;
            }
            Match m = Make(kind.kind, k + 1);
            m.form += CallForm(k);
            Stream s(m_p, Rest(k + 1), "");
            if (kind.words == 1)
            {
                Slot slot;
                const auto v = s.Take(2, slot);
                if (!v)
                {
                    return std::nullopt;
                }
                m.st.operand = Operand::Number(*v);
                m.slots.push_back({ "op", slot });
            }
            if (kind.actions == -2)
            {
                for (int r = 0;; ++r)
                {
                    const auto first = s.PeekByte();
                    if (!first)
                    {
                        return std::nullopt;
                    }
                    Slot q, t;
                    if (*first & 0x80)
                    {
                        const auto end = s.Take(2, q);
                        if (!end || *end != 0xFFFF)
                        {
                            return std::nullopt;
                        }
                        break;
                    }
                    const auto quest = s.Take(1, q);
                    const auto progress = s.Take(1, t);
                    const int a = s.TakeAction();
                    if (!quest || !progress || a < 0)
                    {
                        return std::nullopt;
                    }
                    ProgressRecord rec;
                    rec.quest = static_cast<uint8_t>(*quest);
                    rec.progress = static_cast<uint8_t>(*progress);
                    rec.action = ActionOf(a);
                    m.st.progress.push_back(rec);
                    m.slots.push_back({ StrPrintf("p%d.q", r), q });
                    m.slots.push_back({ StrPrintf("p%d.t", r), t });
                    m.slots.push_back({ StrPrintf("p%d.a", r), ActionSlot(m_p, a) });
                }
            }
            else
            {
                std::vector<int> actions;
                for (int a = 0; kind.actions < 0 || a < kind.actions; ++a)
                {
                    const int j = s.TakeAction();
                    if (j < 0)
                    {
                        if (kind.actions < 0)
                        {
                            break;
                        }
                        return std::nullopt;
                    }
                    actions.push_back(j);
                }
                if (kind.actions == -1 && actions.size() != 1 && actions.size() != static_cast<std::size_t>(ARTICLE_FORMS))
                {
                    return std::nullopt;
                }
                if (kind.kind == Statement::Kind::CHECK_FLAG)
                {
                    // The block holds OnSet, then OnClear; the statement OnClear, OnSet
                    std::swap(actions[0], actions[1]);
                }
                for (std::size_t a = 0; a < actions.size(); ++a)
                {
                    AddAction(m, actions[a], static_cast<int>(a));
                }
            }
            if (!s.Whole())
            {
                return std::nullopt;
            }
            m.next = k + 1 + static_cast<int>(s.Used());
            return m;
        }
        return std::nullopt;
    }

    std::optional<Match> IslandMap(int k) const
    {
        const Insn* push = I(k);
        if (!Code(k, "movem.l") || push->ops.size() != 2 || push->ops[0].kind != Opnd::REGLIST || push->ops[0].value != 0x7FFF ||
            push->ops[1].kind != Opnd::PREDEC || push->ops[1].reg != 7)
        {
            return std::nullopt;
        }
        const auto map = LoadD0(k + 1);
        if (!map || !Call(k + 2, "DisplayIslandMap") || !Call(k + 3, "LoadRoom") || !Call(k + 4, "InitRoomDisplayAndFadeIn"))
        {
            return std::nullopt;
        }
        const Insn* pop = I(k + 5);
        if (!Code(k + 5, "movem.l") || pop->ops[0].kind != Opnd::POSTINC || pop->ops[0].reg != 7 || pop->ops[1].value != 0x7FFF)
        {
            return std::nullopt;
        }
        Match m = Make(Statement::Kind::ISLAND_MAP, k + 6);
        m.st.operand = Operand::Number(*map);
        m.slots.push_back({ "op", OperandSlot(m_p, k + 1, 0) });
        m.form = std::string(1, LoadForm(k + 1)) + CallForm(k + 2) + CallForm(k + 3) + CallForm(k + 4);
        return m;
    }

    std::optional<Match> RandomAction(int k) const
    {
        const uint16_t mask = 0x01C1; // d0/d6-a0
        const Insn* push = I(k);
        if (!Code(k, "movem.l") || push->ops.size() != 2 || push->ops[0].kind != Opnd::REGLIST || push->ops[0].value != mask ||
            push->ops[1].kind != Opnd::PREDEC)
        {
            return std::nullopt;
        }
        const Insn* lea = I(k + 1);
        if (!Code(k + 1, "lea") || lea->ops[0].kind != Opnd::PCREL || lea->ops[0].loc < 0 || lea->ops[1].kind != Opnd::AREG ||
            lea->ops[1].reg != 0)
        {
            return std::nullopt;
        }
        const Insn* count = I(k + 2);
        if (!Code(k + 2, "moveq") || count->ops[1].kind != Opnd::DREG || count->ops[1].reg != 6)
        {
            return std::nullopt;
        }
        const Insn* add = I(k + 4);
        const Insn* load = I(k + 5);
        const Insn* pop = I(k + 7);
        if (!Call(k + 3, "GenerateRandomNumber") || !Code(k + 4, "add.w") || add->ops[0].kind != Opnd::DREG || add->ops[0].reg != 7 ||
            add->ops[1].reg != 7 || !Code(k + 5, "move.w") || load->ops[0].kind != Opnd::INDEX || load->ops[0].index != 7 ||
            !IsD0(load->ops[1]) || !Call(k + 6, "RunTextCmd") || !Code(k + 7, "movem.l") || pop->ops[0].kind != Opnd::POSTINC ||
            pop->ops[1].value != mask)
        {
            return std::nullopt;
        }
        const int table = lea->ops[0].loc;
        const auto entries = m_p.tables.find(table);
        if (entries == m_p.tables.cend() || entries->second != count->ops[0].value)
        {
            return std::nullopt;
        }
        Match m = Make(Statement::Kind::RANDOM_ACTION, k + 8);
        for (int a = 0; a < entries->second; ++a)
        {
            if (m_p.insns[table + a].kind != Insn::ACTION)
            {
                return std::nullopt;
            }
            AddAction(m, table + a, a);
        }
        m.table = table;
        m.form = std::string(1, CallForm(k + 3)) + CallForm(k + 6);
        return m;
    }

    std::optional<Match> If(int k) const
    {
        int j = k;
        Match m = Make(Statement::Kind::IF, k);
        Operand operand = Operand::Local("");
        Slot slot;
        std::string form;
        if (const auto v = LoadD0(j))
        {
            operand = Operand::Number(*v);
            slot = OperandSlot(m_p, j, 0);
            form += LoadForm(j);
            ++j;
        }
        else if (Code(j, "move.w") && I(j)->ops[0].kind == Opnd::ABS && IsD0(I(j)->ops[1]) && I(j)->ops[0].value >= RAM_CURRENT_TEXT_ITEM &&
            I(j)->ops[0].value <= RAM_CURRENT_TEXT_ITEM + 6 && (I(j)->ops[0].value - RAM_CURRENT_TEXT_ITEM) % 2 == 0)
        {
            operand.kind = Operand::Kind::TEXT_ITEM;
            operand.value = (I(j)->ops[0].value - RAM_CURRENT_TEXT_ITEM) / 2;
            ++j;
        }
        else if (Code(j, "move.b") && I(j)->ops[0].kind == Opnd::DISP && I(j)->ops[0].reg == 0 && IsD0(I(j)->ops[1]))
        {
            operand.kind = Operand::Kind::RECORD;
            operand.value = I(j)->ops[0].value;
            slot = OperandSlot(m_p, j, 0);
            ++j;
        }
        struct Kind
        {
            const char* routine;
            Test::Kind kind;
            const char* local;
        };
        static const Kind kinds[] = { { "TestFlagBit", Test::Kind::FLAG, "flag" }, { "CheckIfItemIsOwned", Test::Kind::ITEM, "item" },
            { "GetRemainingItemAllowedCount", Test::Kind::ROOM_FOR, "item" }, { "TestPlayerStatus", Test::Kind::STATUS, "mask" } };
        for (const auto& kind : kinds)
        {
            if (!Call(j, kind.routine))
            {
                continue;
            }
            const bool allowed = operand.kind == Operand::Kind::NUMBER || operand.kind == Operand::Kind::LOCAL ||
                (operand.kind == Operand::Kind::TEXT_ITEM && kind.kind == Test::Kind::ITEM) ||
                (operand.kind == Operand::Kind::RECORD && kind.kind == Test::Kind::STATUS);
            if (!allowed)
            {
                return std::nullopt;
            }
            form += CallForm(j);
            int target = Branch(j + 1, "beq");
            bool holds = false;
            if (target < 0)
            {
                target = Branch(j + 1, "bne");
                holds = true;
            }
            if (target < 0)
            {
                return std::nullopt;
            }
            form += m_p.insns[j + 1].branch ? m_p.insns[j + 1].branch : '-';
            if (operand.kind == Operand::Kind::LOCAL)
            {
                operand.local = kind.local;
            }
            m.st.test.kind = kind.kind;
            m.st.test.holds = holds;
            m.st.test.operand = operand;
            m.st.label = LocRef(target);
            m.next = j + 2;
            m.form = form;
            if (slot.kind != Slot::NONE)
            {
                m.slots.push_back({ "op", slot });
            }
            return m;
        }
        return std::nullopt;
    }

    std::optional<Match> FlagWord(int k) const
    {
        const Insn* c = I(k);
        if (!Code(k, "cmpi.w") || c->ops[0].kind != Opnd::IMM || c->ops[1].kind != Opnd::ABS || c->ops[1].value < RAM_FLAGS ||
            c->ops[1].value >= RAM_FLAGS + 0x400)
        {
            return std::nullopt;
        }
        const int target = Branch(k + 1, "blt");
        if (target < 0)
        {
            return std::nullopt;
        }
        Match m = Make(Statement::Kind::IF, k + 2);
        m.st.test.kind = Test::Kind::FLAG_WORD;
        m.st.test.holds = false;
        m.st.test.word = c->ops[1].value - RAM_FLAGS;
        m.st.test.min = static_cast<int16_t>(c->ops[0].value);
        m.st.label = LocRef(target);
        m.slots.push_back({ "min", OperandSlot(m_p, k, 0) });
        m.slots.back().second.sign = true;
        m.slots.push_back({ "w", OperandSlot(m_p, k, 1, RAM_FLAGS) });
        m.form = std::string(1, m_p.insns[k + 1].branch ? m_p.insns[k + 1].branch : '-');
        return m;
    }

    std::optional<Match> Ask(int k) const
    {
        if (!Call(k, "GetYesNoAnswer"))
        {
            return std::nullopt;
        }
        Match m = Make(Statement::Kind::ASK, k + 1);
        m.form += CallForm(k);
        int target = Branch(k + 1, "bcc");
        bool yes = false;
        if (target < 0)
        {
            target = Branch(k + 1, "bcs");
            yes = true;
        }
        if (target >= 0)
        {
            m.st.label = LocRef(target);
            m.st.flag = yes;
            m.next = k + 2;
            m.form += m_p.insns[k + 1].branch ? m_p.insns[k + 1].branch : '-';
        }
        return m;
    }

    std::optional<Match> Answer(int k) const
    {
        const Insn* i = I(k);
        if (!i || i->kind != Insn::CODE)
        {
            return std::nullopt;
        }
        Match m = Make(Statement::Kind::ANSWER, k + 1);
        if (i->mnemonic == "st" && IsAbs(i->ops[0], RAM_YES_NO))
        {
            m.st.flag = true;
            return m;
        }
        if (i->mnemonic == "clr.b" && IsAbs(i->ops[0], RAM_YES_NO))
        {
            m.st.flag = false;
            return m;
        }
        if (i->mnemonic == "move.b" && i->ops.size() == 2 && IsD0(i->ops[0]) && IsAbs(i->ops[1], RAM_YES_NO))
        {
            m.st.operand = Operand::Local("answer");
            return m;
        }
        return std::nullopt;
    }

    std::optional<Match> SetFlag(int k) const
    {
        int j = k;
        Match m = Make(Statement::Kind::SET_FLAG, k);
        Operand operand = Operand::Local("flag");
        if (const auto v = LoadD0(j))
        {
            operand = Operand::Number(*v);
            m.slots.push_back({ "op", OperandSlot(m_p, j, 0) });
            m.form += LoadForm(j);
            ++j;
        }
        if (!Call(j, "SetFlagBit"))
        {
            return std::nullopt;
        }
        m.form += CallForm(j);
        m.st.operand = operand;
        m.next = j + 1;
        return m;
    }

    std::optional<Match> Queue(int k) const
    {
        const Insn* i = I(k);
        if (!Code(k, "move.w") || i->ops[0].kind != Opnd::IMM || !IsAbs(i->ops[1], RAM_PENDING_CUTSCENE))
        {
            return std::nullopt;
        }
        Match m = Make(Statement::Kind::QUEUE_CUTSCENE, k + 1);
        m.st.operand = Operand::Number(i->ops[0].value);
        m.slots.push_back({ "op", OperandSlot(m_p, k, 0) });
        return m;
    }

    std::optional<Match> Call(int k) const
    {
        const Insn* i = I(k);
        if (!Code(k, "bsr") || i->ops[0].loc < 0)
        {
            return std::nullopt;
        }
        const int target = Branch(k + 1, "beq");
        if (target < 0)
        {
            return std::nullopt;
        }
        Match m = Make(Statement::Kind::CALL, k + 2);
        m.st.label = LocRef(i->ops[0].loc);
        m.st.label2 = LocRef(target);
        m.form = std::string(1, i->branch ? i->branch : '-') + (m_p.insns[k + 1].branch ? m_p.insns[k + 1].branch : '-');
        return m;
    }

    std::optional<Match> RemoveGold(int k) const
    {
        int j = k;
        Match m = Make(Statement::Kind::REMOVE_GOLD, k);
        Operand amount = Operand::Local("amount");
        if (const auto v = LoadD0(j))
        {
            amount = Operand::Number(*v);
            m.slots.push_back({ "op", OperandSlot(m_p, j, 0) });
            m.form += LoadForm(j);
            ++j;
        }
        else if (Code(j, "move.w") && I(j)->ops[0].kind == Opnd::DREG && I(j)->ops[0].reg == 1 && IsD0(I(j)->ops[1]))
        {
            amount.kind = Operand::Kind::PRICE;
            amount.local.clear();
            ++j;
        }
        else if (Code(j, "move.l") && IsAbs(I(j)->ops[0], RAM_PRINT_NUMBER) && IsD0(I(j)->ops[1]))
        {
            amount.kind = Operand::Kind::NUMBER_VARIABLE;
            amount.local.clear();
            ++j;
        }
        else if (Call(j, "GetGold"))
        {
            amount.kind = Operand::Kind::ALL_GOLD;
            amount.local.clear();
            m.form += CallForm(j);
            ++j;
        }
        if (!Call(j, "RemoveGold"))
        {
            return std::nullopt;
        }
        m.form += CallForm(j);
        ++j;
        int target = Branch(j, "bcs");
        bool paid = false;
        if (target < 0)
        {
            target = Branch(j, "bcc");
            paid = true;
        }
        if (target >= 0)
        {
            m.st.label = LocRef(target);
            m.st.flag = paid;
            m.form += m_p.insns[j].branch ? m_p.insns[j].branch : '-';
            ++j;
        }
        m.st.operand = amount;
        m.next = j;
        return m;
    }

    std::optional<Match> TakeItem(int k) const
    {
        if (!Call(k, "CheckAndConsumeItem"))
        {
            return std::nullopt;
        }
        // The item is the d0 the code before it loaded (the calls between keep d0)
        for (int j = k - 1; j >= m_begin; --j)
        {
            const Insn& i = m_p.insns[j];
            if (i.kind != Insn::CODE)
            {
                continue;
            }
            if (const auto v = LoadD0(j))
            {
                Match m = Make(Statement::Kind::TAKE_ITEM, k + 1);
                m.st.operand = Operand::Number(*v);
                m.form += CallForm(k);
                return m;
            }
            if (i.ops.size() == 2 && IsD0(i.ops[1]))
            {
                return std::nullopt;
            }
            if ((i.mnemonic == "st" || i.mnemonic.compare(0, 3, "clr") == 0) && !i.ops.empty() && IsD0(i.ops[0]))
            {
                return std::nullopt;
            }
        }
        return std::nullopt;
    }

    std::optional<Match> SetNumber(int k) const
    {
        const Insn* i = I(k);
        if (!Code(k, "move.l") || i->ops[0].kind != Opnd::IMM || !IsAbs(i->ops[1], RAM_PRINT_NUMBER))
        {
            return std::nullopt;
        }
        Match m = Make(Statement::Kind::SET_NUMBER, k + 1);
        m.st.operand = Operand::Number(i->ops[0].value);
        m.slots.push_back({ "op", OperandSlot(m_p, k, 0) });
        return m;
    }

    std::optional<Match> ShopItemText(int k) const
    {
        const Insn* a = I(k);
        const Insn* b = I(k + 1);
        const Insn* c = I(k + 2);
        if (!Code(k, "clr.w") || !IsD0(a->ops[0]) || !Code(k + 1, "move.b") || !IsAbs(b->ops[0], RAM_SHOP_ITEM) || !IsD0(b->ops[1]) ||
            !Code(k + 2, "move.w") || !IsD0(c->ops[0]) || c->ops[1].kind != Opnd::ABS)
        {
            return std::nullopt;
        }
        const int64_t slot = c->ops[1].value - RAM_CURRENT_TEXT_ITEM;
        if (slot < 0 || slot > 6 || slot % 2)
        {
            return std::nullopt;
        }
        Match m = Make(Statement::Kind::SHOP_ITEM_TEXT, k + 3);
        m.st.operand = Operand::Number(slot / 2);
        return m;
    }

    std::optional<Match> ByArticle(int k) const
    {
        if (!Call(k, "GetItemArticle"))
        {
            return std::nullopt;
        }
        const Insn* lea = I(k + 1);
        const Insn* load = I(k + 3);
        if (!Code(k + 1, "lea") || lea->ops[0].kind != Opnd::PCREL || lea->ops[0].loc < 0 || !Code(k + 2, "nop") ||
            !Code(k + 3, "move.w") || load->ops[0].kind != Opnd::INDEX || load->ops[0].index != 0 || !IsD0(load->ops[1]) ||
            !Call(k + 4, "RunTextCmd"))
        {
            return std::nullopt;
        }
        const int table = lea->ops[0].loc;
        const auto entries = m_p.tables.find(table);
        if (entries == m_p.tables.cend() || entries->second != ARTICLE_FORMS)
        {
            return std::nullopt;
        }
        Match m = Make(Statement::Kind::BY_ARTICLE, k + 5);
        for (int a = 0; a < ARTICLE_FORMS; ++a)
        {
            AddAction(m, table + a, a);
        }
        m.table = table;
        m.form = std::string(1, CallForm(k)) + CallForm(k + 4);
        return m;
    }

    std::optional<Match> RemoveStatus(int k) const
    {
        int j = k;
        Match m = Make(Statement::Kind::REMOVE_STATUS, k);
        Operand mask = Operand::Local("mask");
        if (const auto v = LoadD0(j))
        {
            mask = Operand::Number(*v);
            m.slots.push_back({ "op", OperandSlot(m_p, j, 0) });
            m.form += LoadForm(j);
            ++j;
        }
        else if (Code(j, "move.b") && I(j)->ops[0].kind == Opnd::DISP && I(j)->ops[0].reg == 0 && IsD0(I(j)->ops[1]))
        {
            mask.kind = Operand::Kind::RECORD;
            mask.local.clear();
            mask.value = I(j)->ops[0].value;
            m.slots.push_back({ "op", OperandSlot(m_p, j, 0) });
            ++j;
        }
        if (!Call(j, "RemoveStatus") || !Call(j + 1, "UpdateEkeEke"))
        {
            return std::nullopt;
        }
        m.form += CallForm(j);
        m.form += CallForm(j + 1);
        m.st.operand = mask;
        m.next = j + 2;
        return m;
    }

    std::optional<Match> Consume(int k) const
    {
        const Insn* i = I(k);
        if (!Code(k, "move.b") || i->ops[0].kind != Opnd::IMM || i->ops[0].value != 0xFF || !IsAbs(i->ops[1], RAM_SHOP_ITEM))
        {
            return std::nullopt;
        }
        return Make(Statement::Kind::CONSUME_SHOP_ITEM, k + 1);
    }

    std::optional<Match> Simple(int k) const
    {
        struct Kind
        {
            const char* routine;
            Statement::Kind kind;
            bool flag;
        };
        static const Kind kinds[] = {
            { "RestoreBGM", Statement::Kind::RESTORE_BGM, false },
            { "RestartBGM", Statement::Kind::RESTART_BGM, false },
            { "ClearTextbox", Statement::Kind::CLEAR_TEXTBOX, false },
            { "GetItemShopSellPrice", Statement::Kind::PRICE, false },
            { "NoMoneyEffect", Statement::Kind::NO_MONEY, true },
            { "RestoreFromNoMoneyEffect", Statement::Kind::NO_MONEY, false },
            { "ScriptFadeToBlack", Statement::Kind::FADE, false },
            { "ScriptFadeFromBlack", Statement::Kind::FADE, true },
            { "CurePaletteEffect", Statement::Kind::CURE_PALETTE, false },
            { "SpellBook", Statement::Kind::SPELLBOOK, false },
            { "SaveGame", Statement::Kind::SAVE_GAME, false },
        };
        for (const auto& kind : kinds)
        {
            if (Call(k, kind.routine))
            {
                Match m = Make(kind.kind, k + 1);
                m.st.flag = kind.flag;
                m.form += CallForm(k);
                return m;
            }
        }
        if (Jump(k, "EndGame"))
        {
            Match m = Make(Statement::Kind::END_GAME, k + 1);
            m.form += CallForm(k);
            return m;
        }
        return std::nullopt;
    }

    std::optional<Match> SaveRestore(int k) const
    {
        const Insn* i = I(k);
        if (Code(k, "move.l") && i->ops.size() == 2)
        {
            if (i->ops[0].kind == Opnd::DREG && i->ops[1].kind == Opnd::PREDEC && i->ops[1].reg == 7)
            {
                Match m = Make(Statement::Kind::SAVE, k + 1);
                m.st.registers = static_cast<uint16_t>(1 << i->ops[0].reg);
                m.form = "l";
                return m;
            }
            if (i->ops[0].kind == Opnd::POSTINC && i->ops[0].reg == 7 && i->ops[1].kind == Opnd::DREG)
            {
                Match m = Make(Statement::Kind::RESTORE, k + 1);
                m.st.registers = static_cast<uint16_t>(1 << i->ops[1].reg);
                m.form = "l";
                return m;
            }
        }
        if (Code(k, "movem.l") && i->ops.size() == 2)
        {
            if (i->ops[0].kind == Opnd::REGLIST && i->ops[1].kind == Opnd::PREDEC && i->ops[1].reg == 7)
            {
                Match m = Make(Statement::Kind::SAVE, k + 1);
                m.st.registers = static_cast<uint16_t>(i->ops[0].value);
                m.form = "m";
                return m;
            }
            if (i->ops[0].kind == Opnd::POSTINC && i->ops[0].reg == 7 && i->ops[1].kind == Opnd::REGLIST)
            {
                Match m = Make(Statement::Kind::RESTORE, k + 1);
                m.st.registers = static_cast<uint16_t>(i->ops[1].value);
                m.form = "m";
                return m;
            }
        }
        return std::nullopt;
    }

    std::optional<Match> Let(int k) const
    {
        if (const auto v = LoadD0(k))
        {
            Match m = Make(Statement::Kind::LET, k + 1);
            m.st.operand = Operand::Number(*v);
            m.slots.push_back({ "op", OperandSlot(m_p, k, 0) });
            m.form += LoadForm(k);
            return m;
        }
        const Insn* i = I(k);
        if ((Code(k, "st") || Code(k, "clr.b")) && IsD0(i->ops[0]))
        {
            Match m = Make(Statement::Kind::LET, k + 1);
            m.st.flag = true;
            m.st.operand = Operand::Number(i->mnemonic == "st" ? 1 : 0);
            return m;
        }
        return std::nullopt;
    }

    std::optional<Match> BranchReturn(int k) const
    {
        if (Code(k, "rts"))
        {
            return Make(Statement::Kind::RETURN, k + 1);
        }
        const int target = Branch(k, "bra");
        if (target >= 0)
        {
            Match m = Make(Statement::Kind::BRANCH, k + 1);
            m.st.label = LocRef(target);
            m.form = std::string(1, m_p.insns[k].branch ? m_p.insns[k].branch : '-');
            return m;
        }
        return std::nullopt;
    }

    const Program& m_p;
    int m_begin, m_end;
};

struct Region
{
    int module = 0;
    int begin = 0, end = 0;
    std::vector<Statement> statements;
    std::vector<Match> matches;
    std::optional<Raw> raw;
    bool falls = false;
    std::string name;
    std::string owner;
    bool entry = false;
};

std::string Hex3(int64_t v)
{
    return StrPrintf("%03X", static_cast<unsigned>(v));
}

// The local name a statement reads, if it reads one
const Operand* ReadsLocal(const Statement& s)
{
    const Operand* o = nullptr;
    switch (s.kind)
    {
    case Statement::Kind::IF: o = &s.test.operand; break;
    case Statement::Kind::SET_FLAG:
    case Statement::Kind::REMOVE_GOLD:
    case Statement::Kind::ANSWER:
    case Statement::Kind::REMOVE_STATUS: o = &s.operand; break;
    default: return nullptr;
    }
    return o->kind == Operand::Kind::LOCAL ? o : nullptr;
}

// Whether it loads d0 itself (ending a local's life)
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

} // namespace

void ReadFunctions(const ReadInput& input, DialogueData& data, ReadOutput& out)
{
    const Program& p = input.program;
    // The split points: the modules' starts and every reference to code
    std::set<int> splits;
    for (const auto& m : p.modules)
    {
        splits.insert(m.begin);
    }
    std::set<int> table_starts;
    for (const auto& t : p.tables)
    {
        table_starts.insert(t.first);
    }
    const auto add = [&](int loc) {
        if (loc >= 0)
        {
            splits.insert(loc);
        }
    };
    for (const auto& m : p.modules)
    {
        for (int i = m.begin; i < m.end; ++i)
        {
            const auto& insn = p.insns[i];
            if (insn.kind == Insn::CODE && insn.mnemonic != "lea")
            {
                for (const auto& o : insn.ops)
                {
                    if (o.kind == Opnd::TARGET)
                    {
                        add(o.loc);
                    }
                }
            }
            else if (insn.kind == Insn::ACTION && !insn.script)
            {
                add(insn.loc);
            }
        }
    }
    for (const auto& e : input.characters)
    {
        add(e.loc);
    }
    for (const auto& e : input.cutscenes)
    {
        add(e.loc);
    }
    for (const auto& r : input.shops)
    {
        for (const auto& e : r.columns)
        {
            add(e.loc);
        }
    }
    for (const auto& r : input.specials)
    {
        for (const auto& e : r.columns)
        {
            add(e.second.loc);
        }
    }

    // The regions, in each module's code order
    std::vector<Region> regions;
    std::map<int, int> region_at;
    for (int m = 0; m < 4; ++m)
    {
        const auto& mod = p.modules[m];
        std::vector<int> points;
        for (auto it = splits.lower_bound(mod.begin); it != splits.cend() && *it < mod.end; ++it)
        {
            points.push_back(*it);
        }
        for (std::size_t i = 0; i < points.size(); ++i)
        {
            Region r;
            r.module = m;
            r.begin = points[i];
            r.end = i + 1 < points.size() ? points[i + 1] : mod.end;
            region_at[r.begin] = static_cast<int>(regions.size());
            regions.push_back(r);
        }
    }
    for (const auto loc : splits)
    {
        if (region_at.count(loc) == 0)
        {
            Fail(StrPrintf("a reference to code outside the dialogue modules (instruction %d)", loc));
        }
    }

    // The statements
    for (std::size_t ri = 0; ri < regions.size(); ++ri)
    {
        Region& r = regions[ri];
        Matcher matcher(p, r.begin, r.end);
        int k = r.begin;
        bool ended = false;
        std::string why;
        while (k < r.end)
        {
            if (ended && table_starts.count(k))
            {
                k += p.tables.at(k);
                continue;
            }
            if (ended)
            {
                why = "code after the function's end";
                break;
            }
            auto m = matcher.At(k);
            if (!m)
            {
                const auto& insn = p.insns[k];
                why = insn.kind == Insn::CODE ? "\"" + insn.mnemonic + "\" isn't part of a statement this library reads" :
                    "data outside a statement";
                break;
            }
            ended = m->st.Ends();
            k = m->next;
            r.statements.push_back(m->st);
            r.matches.push_back(*m);
        }
        if (k < r.end || !why.empty())
        {
            Raw raw;
            raw.reason = why;
            if (p.rom)
            {
                const uint32_t a = p.insns[r.begin].address;
                const auto& last = p.insns[r.end - 1];
                const uint32_t b = last.address + last.size;
                raw.bytes = std::vector<uint8_t>(p.image.begin() + a, p.image.begin() + b);
            }
            else
            {
                const auto& lines = p.lines[p.insns[r.begin].file];
                std::string text;
                for (std::size_t l = p.insns[r.begin].line; l <= p.insns[r.end - 1].line; ++l)
                {
                    text += lines[l] + "\n";
                }
                raw.text = text;
            }
            r.raw = raw;
            r.statements.clear();
            r.matches.clear();
            continue;
        }
        r.falls = r.statements.empty() || !r.statements.back().Ends();
        if (r.falls && (ri + 1 >= regions.size() || regions[ri + 1].module != r.module))
        {
            Fail(p.modules[r.module].name + " module: its last function runs past its end");
        }
    }

    // The names: table entries first, then the blocks each entry reaches
    struct Entry
    {
        std::string name;
        int loc;
    };
    std::vector<Entry> entries;
    for (std::size_t i = 0; i < input.characters.size(); ++i)
    {
        entries.push_back({ StrPrintf("Character%03d", static_cast<int>(i)), input.characters[i].loc });
    }
    for (std::size_t i = 0; i < input.cutscenes.size(); ++i)
    {
        entries.push_back({ "Dialogue" + Hex3(static_cast<int64_t>(i)), input.cutscenes[i].loc });
    }
    static const char* const shop_events[5] = { "Enter", "Leave", "PickUp", "PutDown", "Steal" };
    for (const auto& row : input.shops)
    {
        for (int c = 0; c < 5; ++c)
        {
            entries.push_back({ StrPrintf("Shop%d_%s", static_cast<int>(row.shop.room), shop_events[c]), row.columns[c].loc });
        }
    }
    for (std::size_t i = 0; i < input.specials.size(); ++i)
    {
        for (const auto& c : input.specials[i].columns)
        {
            std::string event = c.first == PICK_UP_COLUMN ? "PickUp" : c.first == PUT_DOWN_COLUMN ? "PutDown" : c.first == STEAL_COLUMN ?
                "Steal" : StrPrintf("Column%02X", static_cast<int>(c.first));
            entries.push_back({ StrPrintf("ShopItem%02d_", static_cast<int>(i)) + event, c.second.loc });
        }
    }
    for (const auto& e : entries)
    {
        if (e.loc < 0)
        {
            continue;
        }
        Region& r = regions[region_at.at(e.loc)];
        if (r.name.empty())
        {
            r.name = e.name;
            r.owner = e.name;
            r.entry = true;
        }
    }
    const auto successors = [&](const Region& r) {
        std::vector<int> next;
        const auto ref = [&](const std::string& label) {
            if (!label.empty() && label[0] == '#')
            {
                next.push_back(region_at.at(std::stoi(label.substr(1))));
            }
        };
        for (const auto& s : r.statements)
        {
            ref(s.label);
            ref(s.label2);
            for (const auto& a : s.actions)
            {
                if (a.kind == Action::Kind::JUMP)
                {
                    ref(a.function);
                }
            }
            for (const auto& rec : s.progress)
            {
                if (rec.action.kind == Action::Kind::JUMP)
                {
                    ref(rec.action.function);
                }
            }
        }
        if (r.falls)
        {
            next.push_back(region_at.at(r.end));
        }
        return next;
    };
    std::map<std::string, int> counters;
    for (const auto& e : entries)
    {
        if (e.loc < 0)
        {
            continue;
        }
        const int start = region_at.at(e.loc);
        if (regions[start].owner != e.name)
        {
            continue;
        }
        std::vector<int> owned;
        std::deque<int> queue{ start };
        std::set<int> seen{ start };
        while (!queue.empty())
        {
            const int at = queue.front();
            queue.pop_front();
            for (const int n : successors(regions[at]))
            {
                if (seen.insert(n).second && regions[n].name.empty())
                {
                    regions[n].owner = e.name;
                    regions[n].name = "?";
                    owned.push_back(n);
                    queue.push_back(n);
                }
            }
        }
        std::sort(owned.begin(), owned.end());
        for (const int n : owned)
        {
            regions[n].name = e.name + StrPrintf("_%d", ++counters[e.name]);
        }
    }
    // Code no entry reaches: named after the function before it
    for (std::size_t i = 0; i < regions.size(); ++i)
    {
        if (!regions[i].name.empty())
        {
            continue;
        }
        const std::string owner = i > 0 && regions[i - 1].module == regions[i].module ? regions[i - 1].owner :
            p.modules[regions[i].module].name;
        regions[i].owner = owner;
        regions[i].name = owner + StrPrintf("_%d", ++counters[owner]);
    }

    // References to names
    const auto name_of = [&](std::string& label) {
        if (!label.empty() && label[0] == '#')
        {
            label = regions[region_at.at(std::stoi(label.substr(1)))].name;
        }
    };
    for (auto& r : regions)
    {
        for (auto& s : r.statements)
        {
            name_of(s.label);
            name_of(s.label2);
            for (auto& a : s.actions)
            {
                if (a.kind == Action::Kind::JUMP)
                {
                    name_of(a.function);
                }
            }
            for (auto& rec : s.progress)
            {
                if (rec.action.kind == Action::Kind::JUMP)
                {
                    name_of(rec.action.function);
                }
            }
        }
    }

    // The locals' names: the first statement reading d0 after the Let names it
    std::map<std::string, int> by_name;
    for (std::size_t i = 0; i < regions.size(); ++i)
    {
        by_name[regions[i].name] = static_cast<int>(i);
    }
    for (std::size_t ri = 0; ri < regions.size(); ++ri)
    {
        for (std::size_t si = 0; si < regions[ri].statements.size(); ++si)
        {
            Statement& let = regions[ri].statements[si];
            if (let.kind != Statement::Kind::LET)
            {
                continue;
            }
            std::string name;
            std::deque<std::pair<int, std::size_t>> queue{ { static_cast<int>(ri), si + 1 } };
            std::set<std::pair<int, std::size_t>> seen;
            while (!queue.empty() && name.empty())
            {
                auto [r, s] = queue.front();
                queue.pop_front();
                if (!seen.insert({ r, s }).second)
                {
                    continue;
                }
                const Region& region = regions[r];
                bool stop = false;
                for (; s < region.statements.size() && !stop; ++s)
                {
                    const Statement& st = region.statements[s];
                    if (const Operand* local = ReadsLocal(st))
                    {
                        name = local->local;
                        break;
                    }
                    if (WritesD0(st))
                    {
                        stop = true;
                        break;
                    }
                    if (!st.label.empty() && st.kind != Statement::Kind::CALL)
                    {
                        queue.push_back({ by_name.at(st.label), 0 });
                    }
                    if (st.Ends())
                    {
                        stop = true;
                    }
                }
                if (!name.empty() || stop)
                {
                    continue;
                }
                if (s >= region.statements.size() && region.falls)
                {
                    queue.push_back({ r + 1, 0 });
                }
            }
            let.name = name.empty() ? (let.flag ? "answer" : "value") : name;
        }
    }

    // The data
    std::vector<Function>* lists[4] = { &data.character_functions, &data.cutscene_functions, &data.shop_functions,
        &data.special_item_functions };
    for (std::size_t ri = 0; ri < regions.size(); ++ri)
    {
        Region& r = regions[ri];
        Function f;
        f.name = r.name;
        f.statements = r.statements;
        f.raw = r.raw;
        if (!r.raw && r.falls)
        {
            f.falls_into = regions[ri + 1].name;
        }
        out.function_at[f.name] = r.begin;
        if (!p.rom && !p.insns[r.begin].labels.empty())
        {
            out.labels[f.name] = p.insns[r.begin].labels.front();
        }
        for (std::size_t si = 0; si < r.matches.size(); ++si)
        {
            const std::string key = "f/" + f.name + StrPrintf("/%d", static_cast<int>(si));
            for (const auto& s : r.matches[si].slots)
            {
                out.slots[key + "/" + s.first] = s.second;
            }
            out.forms[key] = r.matches[si].form;
            if (r.matches[si].table >= 0 && !p.rom && !p.insns[r.matches[si].table].labels.empty())
            {
                out.table_labels[key] = p.insns[r.matches[si].table].labels.front();
            }
        }
        lists[r.module]->push_back(f);
    }
    const auto table_action = [&](const TableEntry& e) {
        Action a = e.action;
        if (e.loc >= 0)
        {
            a.function = regions[region_at.at(e.loc)].name;
        }
        return a;
    };
    for (std::size_t i = 0; i < input.characters.size(); ++i)
    {
        data.characters.push_back(table_action(input.characters[i]));
        out.slots[StrPrintf("t/characters/%d", static_cast<int>(i))] = input.characters[i].slot;
    }
    for (std::size_t i = 0; i < input.cutscenes.size(); ++i)
    {
        data.cutscenes.push_back(table_action(input.cutscenes[i]));
        out.slots[StrPrintf("t/cutscenes/%d", static_cast<int>(i))] = input.cutscenes[i].slot;
    }
    for (std::size_t i = 0; i < input.shops.size(); ++i)
    {
        const auto& row = input.shops[i];
        Shop shop = row.shop;
        Action* columns[5] = { &shop.on_enter, &shop.on_leave, &shop.on_pick_up, &shop.on_put_down, &shop.on_steal };
        const std::string key = StrPrintf("s/%d/", static_cast<int>(i));
        for (int c = 0; c < 5; ++c)
        {
            *columns[c] = table_action(row.columns[c]);
            out.slots[key + StrPrintf("c%d", c)] = row.columns[c].slot;
        }
        out.slots[key + "room"] = row.room;
        out.slots[key + "item_markup"] = row.item_markup;
        out.slots[key + "lifestock_markup"] = row.lifestock_markup;
        data.shops.push_back(shop);
    }
    for (std::size_t i = 0; i < input.specials.size(); ++i)
    {
        const auto& row = input.specials[i];
        SpecialItem item = row.item;
        const std::string key = StrPrintf("x/%d/", static_cast<int>(i));
        for (const auto& c : row.columns)
        {
            item.columns[c.first].action = table_action(c.second);
            out.slots[key + StrPrintf("c%02X", static_cast<int>(c.first))] = c.second.slot;
        }
        for (const auto& d : row.data)
        {
            out.slots[key + StrPrintf("c%02X", static_cast<int>(d.first))] = d.second;
        }
        out.slots[key + "item"] = row.item_slot;
        out.slots[key + "room"] = row.room_slot;
        // A record's length is its last column's end: one that holds more is kept as data
        const int64_t last = item.columns.empty() ? SPECIAL_HEAD_SIZE : item.columns.rbegin()->first + 2;
        if (last != row.length)
        {
            Fail(StrPrintf("ShopSpecialItemsScript record %d: its length %d isn't its columns' end", static_cast<int>(i), row.length));
        }
        data.special_items.push_back(item);
    }
}

} // namespace Detail
} // namespace Dialogue
} // namespace Landstalker
