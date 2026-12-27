#include "DialogueProgram.h"

#include <landstalker/misc/Utils.h>

#include <cctype>

namespace Landstalker {
namespace Dialogue {
namespace Detail {

namespace {

std::optional<int> Register(const std::string& raw)
{
    const std::string t = Lower(Trim(raw));
    if (t == "sp")
    {
        return 15;
    }
    if (t.size() == 2 && (t[0] == 'd' || t[0] == 'a') && t[1] >= '0' && t[1] <= '7')
    {
        return (t[0] == 'a' ? 8 : 0) + (t[1] - '0');
    }
    return std::nullopt;
}

std::optional<uint16_t> RegisterList(const std::string& text)
{
    uint16_t mask = 0;
    std::size_t pos = 0;
    while (pos <= text.size())
    {
        const std::size_t end = std::min(text.find('/', pos), text.size());
        const std::string item = text.substr(pos, end - pos);
        const std::size_t dash = item.find('-');
        if (dash == std::string::npos)
        {
            const auto r = Register(item);
            if (!r)
            {
                return std::nullopt;
            }
            mask |= static_cast<uint16_t>(1 << *r);
        }
        else
        {
            const auto a = Register(item.substr(0, dash));
            const auto b = Register(item.substr(dash + 1));
            if (!a || !b || *b < *a)
            {
                return std::nullopt;
            }
            for (int r = *a; r <= *b; ++r)
            {
                mask |= static_cast<uint16_t>(1 << r);
            }
        }
        pos = end + 1;
    }
    return mask;
}

int64_t Value(const std::string& text, const Defines& defines, const std::string& where)
{
    const auto v = Eval(text, defines);
    if (!v)
    {
        Fail(where + ": can't evaluate \"" + text + "\"");
    }
    return *v;
}

// The symbol of a call or branch operand: "(j_X).l" -> "j_X"
std::string TargetText(std::string t)
{
    t = Trim(t);
    if (t.size() > 3 && t.front() == '(' && (Lower(t.substr(t.size() - 3)) == ").l" || Lower(t.substr(t.size() - 3)) == ").w"))
    {
        t = t.substr(1, t.size() - 4);
    }
    return Trim(t);
}

Opnd ParseEa(const Field& field, const Defines& defines, const std::string& where)
{
    Opnd o;
    o.begin = field.begin;
    o.end = field.end;
    o.text = field.text;
    const std::string t = Trim(field.text);
    const std::string l = Lower(t);
    if (t.empty())
    {
        Fail(where + ": an empty operand");
    }
    if (t[0] == '#')
    {
        o.kind = Opnd::IMM;
        o.value = Value(t.substr(1), defines, where);
        return o;
    }
    if (const auto r = Register(t))
    {
        o.kind = *r >= 8 ? Opnd::AREG : Opnd::DREG;
        o.reg = *r & 7;
        return o;
    }
    if ((t.find('/') != std::string::npos || (t.find('-') != std::string::npos && t.find('(') == std::string::npos)) && RegisterList(l))
    {
        o.kind = Opnd::REGLIST;
        o.value = *RegisterList(l);
        return o;
    }
    if (l.size() >= 4 && l[0] == '-' && l[1] == '(' && l.back() == ')')
    {
        const auto r = Register(l.substr(2, l.size() - 3));
        if (r && *r >= 8)
        {
            o.kind = Opnd::PREDEC;
            o.reg = *r & 7;
            return o;
        }
    }
    if (l.size() >= 4 && l[0] == '(' && l.back() == '+' && l[l.size() - 2] == ')')
    {
        const auto r = Register(l.substr(1, l.size() - 3));
        if (r && *r >= 8)
        {
            o.kind = Opnd::POSTINC;
            o.reg = *r & 7;
            return o;
        }
    }
    if (l.size() > 4 && l.compare(l.size() - 4, 4, "(pc)") == 0)
    {
        o.kind = Opnd::PCREL;
        o.symbol = Trim(t.substr(0, t.size() - 4));
        return o;
    }
    if (l.back() == ')')
    {
        const std::size_t open = l.rfind('(');
        if (open != std::string::npos)
        {
            const std::string inner = l.substr(open + 1, l.size() - open - 2);
            const std::string disp = Trim(t.substr(0, open));
            const std::size_t comma = inner.find(',');
            if (comma == std::string::npos)
            {
                const auto r = Register(inner);
                if (r && *r >= 8)
                {
                    o.reg = *r & 7;
                    if (disp.empty())
                    {
                        o.kind = Opnd::IND;
                    }
                    else
                    {
                        o.kind = Opnd::DISP;
                        o.value = Value(disp, defines, where);
                    }
                    return o;
                }
            }
            else
            {
                const auto base = Register(inner.substr(0, comma));
                std::string index = Trim(inner.substr(comma + 1));
                if (index.size() > 2 && index[index.size() - 2] == '.')
                {
                    if (index.back() != 'w')
                    {
                        Fail(where + ": a long index isn't one this library reads");
                    }
                    index = index.substr(0, index.size() - 2);
                }
                const auto x = Register(index);
                if (base && *base >= 8 && x && *x < 8)
                {
                    o.kind = Opnd::INDEX;
                    o.reg = *base & 7;
                    o.index = *x;
                    o.value = disp.empty() ? 0 : Value(disp, defines, where);
                    return o;
                }
            }
        }
    }
    // An absolute address: (expr).l, (expr).w or expr
    o.kind = Opnd::ABS;
    const std::string inner = TargetText(t);
    o.symbol = inner;
    const auto v = Eval(inner, defines);
    o.value = v ? (*v & 0xFFFFFF) : -1;
    return o;
}

bool IsBranch(const std::string& base)
{
    static const char* const names[] = { "bra", "bsr", "bhi", "bls", "bcc", "bhs", "bcs", "blo", "bne", "beq", "bvc", "bvs", "bpl", "bmi",
        "bge", "blt", "bgt", "ble" };
    for (const char* n : names)
    {
        if (base == n)
        {
            return true;
        }
    }
    return false;
}

} // namespace

std::vector<int> ReadAsmFile(const AsmContext& context, const std::string& path, Program& p, bool module)
{
    const auto it = context.files->find(path);
    if (it == context.files->cend())
    {
        Fail("the disassembly has no " + path);
    }
    const int file = static_cast<int>(p.files.size());
    p.files.push_back(path);
    const auto lines = SplitLines(it->second);
    p.lines.push_back(lines);
    const auto active = ActiveLines(lines, context.defines, context.options, path);
    std::vector<int> indices;
    std::vector<std::string> pending;
    for (std::size_t i = 0; i < active.size(); ++i)
    {
        if (active[i].empty())
        {
            continue;
        }
        const auto line = ParseLine(active[i]);
        if (!line)
        {
            continue;
        }
        const std::string where = path + StrPrintf(" line %d", static_cast<int>(i + 1));
        if (!line->label.empty())
        {
            pending.push_back(line->label);
        }
        if (line->mnemonic.empty())
        {
            continue;
        }
        const std::string m = Lower(line->mnemonic);
        Insn insn;
        insn.file = file;
        insn.line = i;
        insn.mnemonic_begin = line->mnemonic_begin;
        insn.mnemonic_end = line->mnemonic_end;
        if (m == "scriptid" || m == "scriptjump")
        {
            if (line->operands.size() != 2)
            {
                Fail(where + ": " + line->mnemonic + " takes two operands");
            }
            insn.kind = Insn::ACTION;
            for (const auto& f : line->operands)
            {
                Opnd o;
                o.begin = f.begin;
                o.end = f.end;
                o.text = f.text;
                o.value = Value(m == "scriptjump" && &f == &line->operands[0] ? "0" : f.text, context.defines, where);
                insn.ops.push_back(o);
            }
            if (m == "scriptid")
            {
                insn.script = true;
                insn.script_id = insn.ops[0].value;
            }
            else
            {
                insn.script = false;
                insn.target_text = Trim(line->operands[0].text);
            }
        }
        else if (m == "dc.b" || m == "dc.w")
        {
            insn.kind = Insn::DATA;
            const int size = m == "dc.b" ? 1 : 2;
            for (std::size_t k = 0; k < line->operands.size(); ++k)
            {
                const auto& f = line->operands[k];
                const int64_t v = Value(f.text, context.defines, where);
                Opnd o;
                o.begin = f.begin;
                o.end = f.end;
                o.text = f.text;
                o.value = v;
                insn.ops.push_back(o);
                insn.field_size.push_back(size);
                if (size == 2)
                {
                    insn.bytes.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
                    insn.byte_field.push_back(static_cast<int>(k));
                }
                insn.bytes.push_back(static_cast<uint8_t>(v & 0xFF));
                insn.byte_field.push_back(static_cast<int>(k));
            }
        }
        else if (m == "even" || m == "module" || m == "modend" || m == "align" || m == "cnop")
        {
            if (m == "even" || m == "align" || m == "cnop")
            {
                Fail(where + ": " + line->mnemonic + " isn't a directive this library reads in the dialogue modules");
            }
            continue;
        }
        else
        {
            insn.kind = Insn::CODE;
            const std::size_t dot = m.find('.');
            const std::string base = m.substr(0, dot);
            const std::string size = dot == std::string::npos ? "" : m.substr(dot + 1);
            if (IsBranch(base) || base == "jsr" || base == "jmp")
            {
                if (line->operands.size() != 1)
                {
                    Fail(where + ": a branch takes one operand");
                }
                insn.mnemonic = base == "bhs" ? "bcc" : base == "blo" ? "bcs" : base;
                if (IsBranch(base))
                {
                    insn.branch = size.empty() ? 0 : size[0];
                }
                Opnd o;
                o.kind = Opnd::TARGET;
                o.begin = line->operands[0].begin;
                o.end = line->operands[0].end;
                o.symbol = TargetText(line->operands[0].text);
                o.text = line->operands[0].text;
                insn.ops.push_back(o);
            }
            else
            {
                insn.mnemonic = m;
                for (const auto& f : line->operands)
                {
                    insn.ops.push_back(ParseEa(f, context.defines, where));
                }
            }
        }
        insn.labels = pending;
        if (module)
        {
            for (const auto& label : pending)
            {
                p.labels[label] = static_cast<int>(p.insns.size());
            }
        }
        pending.clear();
        indices.push_back(static_cast<int>(p.insns.size()));
        p.insns.push_back(insn);
    }
    if (module)
    {
        // Labels at the module's end point past it
        for (const auto& label : pending)
        {
            p.labels[label] = static_cast<int>(p.insns.size());
        }
    }
    return indices;
}

namespace {

TableEntry Entry(const Program& p, int idx)
{
    const Insn& a = p.insns[idx];
    TableEntry e;
    e.action = a.script ? Action::Script(static_cast<uint16_t>(a.script_id)) : Action::Jump(a.routine);
    e.loc = a.script ? -1 : a.loc;
    e.slot = ActionSlot(p, idx);
    return e;
}

} // namespace

void DecodeAsm(const AsmContext& context, const std::vector<std::string>& module_files, const std::string& char_table,
    const std::string& cutscene_table, const std::string& shop_table, const std::string& item_table, ReadInput& input)
{
    Program& p = input.program;
    p.rom = false;
    const char* names[4] = { "Characters", "Cutscenes", "Shops", "SpecialItems" };
    for (int m = 0; m < 4; ++m)
    {
        Module& mod = p.modules[m];
        mod.name = names[m];
        mod.begin = static_cast<int>(p.insns.size());
        mod.file = static_cast<int>(p.files.size());
        ReadAsmFile(context, module_files[m], p, true);
        mod.end = static_cast<int>(p.insns.size());
        if (mod.begin == mod.end)
        {
            Fail(module_files[m] + " holds no code");
        }
    }
    const int modules_end = static_cast<int>(p.insns.size());
    const auto char_insns = ReadAsmFile(context, char_table, p, false);
    const auto cut_insns = ReadAsmFile(context, cutscene_table, p, false);
    const auto shop_insns = ReadAsmFile(context, shop_table, p, false);
    const auto item_insns = ReadAsmFile(context, item_table, p, false);

    // Resolve the labels
    const auto resolve_label = [&](const std::string& text) -> int {
        const auto it = p.labels.find(text);
        if (it == p.labels.cend() || it->second >= modules_end)
        {
            return -1;
        }
        return it->second;
    };
    for (std::size_t i = 0; i < p.insns.size(); ++i)
    {
        auto& insn = p.insns[i];
        if (insn.kind == Insn::CODE)
        {
            for (auto& o : insn.ops)
            {
                if (o.kind == Opnd::TARGET || o.kind == Opnd::PCREL)
                {
                    o.loc = resolve_label(o.symbol);
                    if (o.loc < 0)
                    {
                        if (o.kind == Opnd::PCREL)
                        {
                            Fail(p.files[insn.file] + StrPrintf(" line %d: ", static_cast<int>(insn.line + 1)) + o.symbol +
                                " isn't in the dialogue modules");
                        }
                        o.symbol = o.symbol.compare(0, 2, "j_") == 0 ? o.symbol.substr(2) : o.symbol;
                    }
                    else
                    {
                        o.symbol.clear();
                    }
                }
            }
        }
        else if (insn.kind == Insn::ACTION && !insn.script)
        {
            insn.loc = resolve_label(insn.target_text);
            if (insn.loc < 0)
            {
                std::string routine = insn.target_text.compare(0, 2, "j_") == 0 ? insn.target_text.substr(2) : insn.target_text;
                if (routine != CLEAR_TEXTBOX && routine != GAIN_ITEM)
                {
                    Fail(p.files[insn.file] + StrPrintf(" line %d: ", static_cast<int>(insn.line + 1)) + insn.target_text +
                        " is none of the modules' functions nor a builtin");
                }
                insn.routine = routine;
            }
        }
    }
    // The local tables (lea X(pc))
    for (int i = 0; i < modules_end; ++i)
    {
        const auto& insn = p.insns[i];
        if (insn.kind == Insn::CODE && insn.mnemonic == "lea" && !insn.ops.empty() && insn.ops[0].kind == Opnd::PCREL)
        {
            const int at = insn.ops[0].loc;
            int count = 0;
            while (at + count < modules_end && p.insns[at + count].kind == Insn::ACTION &&
                (count == 0 || p.insns[at + count].labels.empty()))
            {
                ++count;
            }
            if (count == 0)
            {
                Fail(p.files[insn.file] + StrPrintf(" line %d: the local table isn't one this library reads", static_cast<int>(insn.line + 1)));
            }
            p.tables[at] = count;
        }
    }

    // The tables
    for (const int idx : char_insns)
    {
        if (p.insns[idx].kind != Insn::ACTION)
        {
            Fail(char_table + StrPrintf(" line %d: not a ScriptID or ScriptJump", static_cast<int>(p.insns[idx].line + 1)));
        }
        input.characters.push_back(Entry(p, idx));
    }
    for (const int idx : cut_insns)
    {
        if (p.insns[idx].kind != Insn::ACTION)
        {
            Fail(cutscene_table + StrPrintf(" line %d: not a ScriptID or ScriptJump", static_cast<int>(p.insns[idx].line + 1)));
        }
        input.cutscenes.push_back(Entry(p, idx));
    }
    {
        Stream s(p, shop_insns, shop_table);
        const auto take = [&](int n, Slot& slot) {
            const auto v = s.Take(n, slot);
            if (!v)
            {
                Fail(shop_table + ": ShopScript isn't the layout this library knows");
            }
            return *v;
        };
        for (;;)
        {
            const auto first = s.PeekByte();
            if (!first)
            {
                Fail(shop_table + ": ShopScript has no end");
            }
            if (*first & 0x80)
            {
                Slot end;
                take(2, end);
                break;
            }
            ShopRow row;
            row.shop.room = take(2, row.room);
            row.shop.item_markup = take(1, row.item_markup);
            row.shop.lifestock_markup = take(1, row.lifestock_markup);
            for (int c = 0; c < 5; ++c)
            {
                const int a = s.TakeAction();
                if (a < 0)
                {
                    Fail(shop_table + ": ShopScript isn't the layout this library knows (an action expected)");
                }
                row.columns.push_back(Entry(p, a));
            }
            input.shops.push_back(row);
        }
        if (!s.AtEnd())
        {
            Fail(shop_table + ": data after ShopScript's end");
        }
    }
    {
        Stream s(p, item_insns, item_table);
        const auto take = [&](int n, Slot& slot) {
            const auto v = s.Take(n, slot);
            if (!v)
            {
                Fail(item_table + ": ShopSpecialItemsScript isn't the layout this library knows");
            }
            return *v;
        };
        for (;;)
        {
            const auto first = s.PeekByte();
            if (!first)
            {
                Fail(item_table + ": ShopSpecialItemsScript has no end");
            }
            if (*first & 0x80)
            {
                Slot end;
                take(2, end);
                break;
            }
            SpecialRow row;
            row.item.item = take(1, row.item_slot);
            row.length = static_cast<uint8_t>(take(1, row.length_slot));
            const int64_t room = take(2, row.room_slot);
            if (room != 0xFFFF)
            {
                row.item.room = room;
            }
            if (row.length < 6 || row.length % 2)
            {
                Fail(item_table + StrPrintf(": a record of length %d", row.length));
            }
            for (int64_t off = SPECIAL_HEAD_SIZE; off < row.length; off += 2)
            {
                if (s.AtAction())
                {
                    row.columns[off] = Entry(p, s.TakeAction());
                }
                else
                {
                    if (off <= STEAL_COLUMN)
                    {
                        Fail(item_table + StrPrintf(": column %d isn't an action", static_cast<int>(off)));
                    }
                    Slot slot;
                    row.item.columns[off].data = static_cast<uint16_t>(take(2, slot));
                    row.data[off] = slot;
                }
            }
            input.specials.push_back(row);
        }
        if (!s.AtEnd())
        {
            Fail(item_table + ": data after ShopSpecialItemsScript's end");
        }
    }
}

} // namespace Detail
} // namespace Dialogue
} // namespace Landstalker
