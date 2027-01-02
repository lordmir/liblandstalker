// The dialogue/ files' canonical text (Dialogue.h) and its strict reader

#include <landstalker/dialogue/Dialogue.h>

#include <landstalker/misc/Utils.h>

#include <yaml-cpp/yaml.h>

#include <algorithm>
#include <set>
#include <stdexcept>

namespace Landstalker {
namespace Dialogue {

namespace {

// ---------------------------------------------------------------------------------------------
// Writing

std::string Hex(int64_t v, int digits)
{
    if (v < 0)
    {
        return "-" + Hex(-v, digits);
    }
    return StrPrintf("0x%0*llX", digits, static_cast<unsigned long long>(v));
}

std::string Dec(int64_t v)
{
    return std::to_string(v);
}

std::string Comment(const std::string& line, const std::vector<std::string>& parts)
{
    std::string text;
    for (const auto& p : parts)
    {
        if (!p.empty())
        {
            text += (text.empty() ? "" : ", ") + p;
        }
    }
    if (text.empty())
    {
        return line;
    }
    for (auto& c : text)
    {
        if (c == '\n' || c == '\r')
        {
            c = ' ';
        }
    }
    return line + "  # " + text;
}

std::string Quote(const std::string& s)
{
    std::string out = "\"";
    for (const char c : s)
    {
        if (c == '"' || c == '\\')
        {
            out += '\\';
        }
        if (c == '\n')
        {
            out += "\\n";
            continue;
        }
        out += c;
    }
    return out + "\"";
}

std::string Opt(const std::function<std::optional<std::string>(int64_t)>& f, int64_t v)
{
    if (!f)
    {
        return "";
    }
    const auto n = f(v);
    return n ? *n : "";
}

std::string RoomText(const RoomNames& rooms, int64_t room)
{
    if (rooms.name)
    {
        if (const auto n = rooms.name(room))
        {
            return *n;
        }
    }
    return Dec(room);
}

std::string ActionText(const Action& a)
{
    if (a.kind == Action::Kind::SCRIPT)
    {
        return "{ScriptID: " + Hex(a.script, 3) + "}";
    }
    return "{Jump: " + a.function + "}";
}

std::string ActionsText(const std::vector<Action>& actions)
{
    std::string t = "[";
    for (std::size_t i = 0; i < actions.size(); ++i)
    {
        t += (i ? ", " : "") + ActionText(actions[i]);
    }
    return t + "]";
}

// A local's value, by the name's kind
std::string LocalValue(const std::string& name, int64_t v)
{
    if (name == "flag")
    {
        return Hex(v, 3);
    }
    if (name == "item" || name == "mask")
    {
        return Hex(v, 2);
    }
    return Dec(v);
}

std::string OperandText(const Operand& o, int digits)
{
    switch (o.kind)
    {
    case Operand::Kind::NUMBER: return digits > 0 ? Hex(o.value, digits) : Dec(o.value);
    case Operand::Kind::LOCAL: return "{local: " + o.local + "}";
    case Operand::Kind::TEXT_ITEM: return "{text_item: " + Dec(o.value) + "}";
    case Operand::Kind::RECORD: return "{record: " + Hex(o.value, 2) + "}";
    case Operand::Kind::PRICE: return "price";
    case Operand::Kind::NUMBER_VARIABLE: return "number";
    case Operand::Kind::ALL_GOLD: return "all";
    }
    return "?";
}

std::string TestText(const Test& t)
{
    switch (t.kind)
    {
    case Test::Kind::FLAG:
        return std::string("{flags: {") + (t.holds ? "set" : "clear") + ": [" + OperandText(t.operand, 3) + "]}}";
    case Test::Kind::ITEM:
        return "{item: {id: " + OperandText(t.operand, 2) + ", carried: " + (t.holds ? "true" : "false") + "}}";
    case Test::Kind::ROOM_FOR:
        return "{item: {id: " + OperandText(t.operand, 2) + ", room_for: " + (t.holds ? "true" : "false") + "}}";
    case Test::Kind::STATUS:
        return std::string("{player: {status: {") + (t.holds ? "any_bits" : "no_bits") + ": " + OperandText(t.operand, 2) + "}}}";
    case Test::Kind::FLAG_WORD:
        return "{flag_word: {word: " + Hex(t.word, 2) + ", " + (t.holds ? "min" : "below") + ": " + Dec(t.min) + "}}";
    }
    return "?";
}

std::string Registers(uint16_t mask)
{
    std::string t = "[";
    bool first = true;
    for (const auto& n : RegisterNames(mask))
    {
        t += (first ? "" : ", ") + n;
        first = false;
    }
    return t + "]";
}

class Writer
{
public:
    explicit Writer(const Names& names, const DialogueData& data) : m_names(names), m_data(data) {}

    std::string ScriptComment(const Action& a) const
    {
        if (a.kind != Action::Kind::SCRIPT || a.script >= m_data.script.size())
        {
            return "";
        }
        for (std::size_t i = a.script; i < m_data.script.size(); ++i)
        {
            const Word& w = m_data.script[i];
            if (w.kind == Word::Kind::STRING)
            {
                const auto s = Opt(m_names.string, w.value);
                return s.empty() ? "" : Quote(s.size() > 60 ? s.substr(0, 57) + "..." : s);
            }
            if (w.end)
            {
                break;
            }
        }
        return "";
    }

    void Statement(const Dialogue::Statement& s, std::vector<std::string>& out, const std::string& indent) const
    {
        using K = Dialogue::Statement::Kind;
        const std::string p = indent + "- ";
        switch (s.kind)
        {
        case K::ACTION:
            out.push_back(Comment(p + "Action: " + ActionText(s.actions.at(0)), { ScriptComment(s.actions.at(0)) }));
            break;
        case K::QUESTION:
            out.push_back(p + "Question: {Prompt: " + ActionText(s.actions.at(0)) + ", OnYes: " + ActionText(s.actions.at(1)) +
                ", OnNo: " + ActionText(s.actions.at(2)) + "}");
            break;
        case K::SET_FLAG_ONCE:
        case K::CHECK_FLAG:
            out.push_back(Comment(p + (s.kind == K::CHECK_FLAG ? "CheckFlag" : "SetFlag") + ": {Flag: " + Hex(s.operand.value, 3) +
                ", OnClear: " + ActionText(s.actions.at(0)) + ", OnSet: " + ActionText(s.actions.at(1)) + "}",
                { Opt(m_names.flag, s.operand.value) }));
            break;
        case K::PROGRESS:
            out.push_back(p + "ProgressDependent:");
            for (const auto& r : s.progress)
            {
                out.push_back(Comment(indent + "    - {Quest: " + Dec(r.quest) + ", Progress: " + Dec(r.progress) + ", Action: " +
                    ActionText(r.action) + "}", { ScriptComment(r.action) }));
            }
            break;
        case K::PLAY_SOUND:
            out.push_back(Comment(p + "PlaySound: " + Hex(s.operand.value, 2), { Opt(m_names.sound, s.operand.value) }));
            break;
        case K::RECORD_ACTION: out.push_back(p + "CustomItemAction: " + Hex(s.operand.value, 2)); break;
        case K::SLEEP: out.push_back(p + "Sleep: " + Dec(s.operand.value)); break;
        case K::PRICE_MESSAGE:
            out.push_back(p + "DisplayPriceMessage: " + (s.actions.size() == 1 ? ActionText(s.actions[0]) : ActionsText(s.actions)));
            break;
        case K::SHOP:
            out.push_back(p + "Shop: {OnSalePrompt: " + ActionText(s.actions.at(0)) + ", OnSaleConfirm: " + ActionText(s.actions.at(1)) +
                ", OnNoMoney: " + ActionText(s.actions.at(2)) + ", OnSaleDecline: " + ActionText(s.actions.at(3)) + "}");
            break;
        case K::CHURCH:
            out.push_back(p + "Church: {NormalPriest: " + ActionText(s.actions.at(0)) + ", SkeletonPriest: " + ActionText(s.actions.at(1)) + "}");
            break;
        case K::BRANCH: out.push_back(p + "Branch: " + s.label); break;
        case K::RETURN: out.push_back(p + "Return"); break;
        case K::IF: out.push_back(p + "If: {Test: " + TestText(s.test) + ", Goto: " + s.label + "}"); break;
        case K::ASK:
            out.push_back(p + (s.label.empty() ? std::string("Ask") : "Ask: {" + std::string(s.flag ? "IfYes" : "IfNo") + ": " + s.label + "}"));
            break;
        case K::ANSWER:
            out.push_back(p + "Answer: " + (s.operand.kind == Operand::Kind::LOCAL ? OperandText(s.operand, 0) : s.flag ? "yes" : "no"));
            break;
        case K::SET_FLAG:
            out.push_back(Comment(p + "Do: [{set_flag: " + OperandText(s.operand, 3) + "}]",
                { s.operand.kind == Operand::Kind::NUMBER ? Opt(m_names.flag, s.operand.value) : "" }));
            break;
        case K::QUEUE_CUTSCENE: out.push_back(p + "QueueCutscene: " + Dec(s.operand.value)); break;
        case K::LET:
            out.push_back(p + "Let: {" + s.name + ": " + (s.flag ? (s.operand.value ? "yes" : "no") : LocalValue(s.name, s.operand.value)) + "}");
            break;
        case K::CALL: out.push_back(p + "Call: {Function: " + s.label + ", IfFalse: " + s.label2 + "}"); break;
        case K::REMOVE_GOLD:
            out.push_back(p + "RemoveGold: {Amount: " + OperandText(s.operand, 0) +
                (s.label.empty() ? std::string() : std::string(s.flag ? ", IfPaid: " : ", IfShort: ") + s.label) + "}");
            break;
        case K::TAKE_ITEM: out.push_back(Comment(p + "TakeItem: " + Hex(s.operand.value, 2), { Opt(m_names.item, s.operand.value) })); break;
        case K::SET_NUMBER: out.push_back(p + "SetNumber: " + Dec(s.operand.value)); break;
        case K::RANDOM_ACTION: out.push_back(p + "RandomAction: " + ActionsText(s.actions)); break;
        case K::RESTORE_BGM: out.push_back(p + "RestoreBGM"); break;
        case K::RESTART_BGM: out.push_back(p + "RestartBGM"); break;
        case K::CLEAR_TEXTBOX: out.push_back(p + "ClearTextbox"); break;
        case K::PRICE: out.push_back(p + "Price"); break;
        case K::SHOP_ITEM_TEXT: out.push_back(p + "ShopItemText: " + Dec(s.operand.value)); break;
        case K::BY_ARTICLE: out.push_back(p + "ByArticle: " + ActionsText(s.actions)); break;
        case K::NO_MONEY: out.push_back(p + "NoMoney: " + (s.flag ? "on" : "off")); break;
        case K::REMOVE_STATUS: out.push_back(p + "RemoveStatus: " + OperandText(s.operand, 2)); break;
        case K::CONSUME_SHOP_ITEM: out.push_back(p + "ConsumeShopItem"); break;
        case K::FADE: out.push_back(p + "Fade: {" + (s.flag ? "in" : "out") + ": black}"); break;
        case K::CURE_PALETTE: out.push_back(p + "CurePalette"); break;
        case K::ISLAND_MAP: out.push_back(p + "IslandMap: " + Dec(s.operand.value)); break;
        case K::SPELLBOOK: out.push_back(p + "SpellbookEffect"); break;
        case K::SAVE_GAME: out.push_back(p + "SaveGame"); break;
        case K::END_GAME: out.push_back(p + "EndGame"); break;
        case K::SAVE: out.push_back(p + "Save: " + Registers(s.registers)); break;
        case K::RESTORE: out.push_back(p + "Restore: " + Registers(s.registers)); break;
        }
    }

    void Functions(const char* key, const std::vector<Function>& list, std::vector<std::string>& out) const
    {
        out.push_back(std::string(key) + (list.empty() ? ": []" : ":"));
        for (const auto& f : list)
        {
            out.push_back("  - Function: " + f.name);
            if (f.raw)
            {
                out.push_back("    Raw:");
                out.push_back("      Reason: " + Quote(f.raw->reason));
                if (f.raw->bytes)
                {
                    std::string hex;
                    for (const auto b : *f.raw->bytes)
                    {
                        hex += StrPrintf("%02X", b);
                    }
                    out.push_back("      Bytes: " + Quote(hex));
                }
                if (f.raw->text)
                {
                    out.push_back("      Asm: |");
                    for (const auto& l : Split(*f.raw->text))
                    {
                        out.push_back(l.empty() ? std::string() : "        " + l);
                    }
                }
            }
            else
            {
                out.push_back(f.statements.empty() ? "    Statements: []" : "    Statements:");
                for (const auto& s : f.statements)
                {
                    Statement(s, out, "      ");
                }
            }
            if (!f.falls_into.empty())
            {
                out.push_back("    FallsInto: " + f.falls_into);
            }
        }
    }

    static std::vector<std::string> Split(const std::string& text)
    {
        std::vector<std::string> lines;
        std::string cur;
        for (const char c : text)
        {
            if (c == '\n')
            {
                lines.push_back(cur);
                cur.clear();
            }
            else if (c != '\r')
            {
                cur += c;
            }
        }
        if (!cur.empty())
        {
            lines.push_back(cur);
        }
        return lines;
    }

    void Table(const std::vector<Action>& table, bool hex_ids, std::vector<std::string>& out) const
    {
        out.push_back(table.empty() ? "Table: []" : "Table:");
        for (std::size_t i = 0; i < table.size(); ++i)
        {
            const int64_t id = static_cast<int64_t>(i);
            out.push_back(Comment("  - " + ActionText(table[i]).substr(1, ActionText(table[i]).size() - 2),
                { hex_ids ? Hex(id, 3) : Dec(id), hex_ids ? "" : Opt(m_names.character, id), ScriptComment(table[i]) }));
        }
    }

private:
    const Names& m_names;
    const DialogueData& m_data;
};

std::string Join(const std::vector<std::string>& lines)
{
    std::string t;
    for (const auto& l : lines)
    {
        t += l + "\n";
    }
    return t;
}

std::string WordLine(const Word& w, const Names& names, std::size_t index)
{
    std::string key, value, extra;
    std::string comment;
    switch (w.kind)
    {
    case Word::Kind::STRING:
        key = "String";
        value = Dec(w.value);
        comment = Opt(names.string, w.value);
        if (!comment.empty())
        {
            comment = Quote(comment);
        }
        break;
    case Word::Kind::LOAD_ITEM:
        key = "LoadItem";
        value = Dec(w.value);
        extra = "Slot: " + Dec(w.slot);
        comment = Opt(names.item, w.value);
        break;
    case Word::Kind::LOAD_SPECIAL:
        key = "LoadGlobalChar";
        value = Dec(w.value);
        extra = "Slot: " + Dec(w.slot);
        comment = Opt(names.special_character, w.value);
        break;
    case Word::Kind::NUMBER: key = "LoadNumber"; value = Dec(w.value); break;
    case Word::Kind::SET_FLAG:
        key = "SetFlag";
        value = Hex(w.value, 3);
        comment = Opt(names.flag, w.value);
        break;
    case Word::Kind::SPECIAL:
        if (w.value == SPECIAL_BASE)
        {
            key = "GiveItem";
            value = "~";
        }
        else if (w.value == SPECIAL_BASE + 1)
        {
            key = "GiveMoney";
            value = "~";
        }
        else
        {
            key = "Special";
            value = Dec(w.value);
        }
        break;
    case Word::Kind::SPEAKER:
        key = "SetSpeaker";
        value = Dec(w.value);
        comment = Opt(names.character, w.value);
        break;
    case Word::Kind::SPECIAL_SPEAKER:
        key = "SetGlobalSpeaker";
        value = Dec(w.value);
        comment = Opt(names.special_character, w.value);
        break;
    case Word::Kind::CUTSCENE: key = "Cutscene"; value = Dec(w.value); break;
    }
    std::string line = "  - {" + key + ": " + value;
    if (!extra.empty())
    {
        line += ", " + extra;
    }
    if (w.clear)
    {
        line += ", Clear: true";
    }
    if (w.end)
    {
        line += ", End: true";
    }
    line += "}";
    return Comment(line, { Hex(static_cast<int64_t>(index), 4), comment });
}

// ---------------------------------------------------------------------------------------------
// Reading

class Reader
{
public:
    explicit Reader(std::string file) : m_file(std::move(file)) {}

    [[noreturn]] void Fail(const YAML::Node& node, const std::string& path, const std::string& message) const
    {
        std::string at = m_file;
        if (node.IsDefined() && node.Mark().line >= 0)
        {
            at += " line " + std::to_string(node.Mark().line + 1);
        }
        throw std::runtime_error(at + (path.empty() ? "" : " (" + path + ")") + ": " + message);
    }

    YAML::Node Load(const std::string& text) const
    {
        try
        {
            return YAML::Load(text);
        }
        catch (const YAML::Exception& e)
        {
            throw std::runtime_error(m_file + ": " + e.what());
        }
    }

    std::vector<std::string> Keys(const YAML::Node& node, const std::string& path, const std::vector<std::string>& allowed,
        const std::vector<std::string>& required = {}) const
    {
        if (!node.IsMap())
        {
            Fail(node, path, "must be a map");
        }
        std::vector<std::string> keys;
        for (const auto& kv : node)
        {
            const auto key = kv.first.Scalar();
            if (std::find(keys.cbegin(), keys.cend(), key) != keys.cend())
            {
                Fail(kv.first, path, "repeats " + key);
            }
            if (!allowed.empty() && std::find(allowed.cbegin(), allowed.cend(), key) == allowed.cend())
            {
                std::string list;
                for (const auto& a : allowed)
                {
                    list += (list.empty() ? "" : ", ") + a;
                }
                Fail(kv.first, path, "has an unknown key " + key + " (allowed: " + list + ")");
            }
            keys.push_back(key);
        }
        for (const auto& r : required)
        {
            if (std::find(keys.cbegin(), keys.cend(), r) == keys.cend())
            {
                Fail(node, path, "has no " + r);
            }
        }
        return keys;
    }

    static bool Has(const std::vector<std::string>& keys, const std::string& key)
    {
        return std::find(keys.cbegin(), keys.cend(), key) != keys.cend();
    }

    std::string Str(const YAML::Node& node, const std::string& path) const
    {
        if (!node.IsScalar())
        {
            Fail(node, path, "must be a scalar");
        }
        return node.Scalar();
    }

    int64_t Int(const YAML::Node& node, const std::string& path, int64_t lo, int64_t hi) const
    {
        const std::string s = Str(node, path);
        std::size_t used = 0;
        int64_t v = 0;
        try
        {
            const bool neg = !s.empty() && s[0] == '-';
            const std::string body = neg ? s.substr(1) : s;
            if (body.size() > 2 && body[0] == '0' && (body[1] == 'x' || body[1] == 'X'))
            {
                v = static_cast<int64_t>(std::stoull(body.substr(2), &used, 16));
                used += 2;
            }
            else
            {
                v = static_cast<int64_t>(std::stoull(body, &used, 10));
            }
            if (used != body.size() || body.empty() || !std::isxdigit(static_cast<unsigned char>(body.back())))
            {
                throw std::invalid_argument(s);
            }
            v = neg ? -v : v;
        }
        catch (const std::exception&)
        {
            Fail(node, path, "must be a number, not " + s);
        }
        if (v < lo || v > hi)
        {
            Fail(node, path, StrPrintf("%lld is outside %lld to %lld", static_cast<long long>(v), static_cast<long long>(lo),
                static_cast<long long>(hi)));
        }
        return v;
    }

    bool Bool(const YAML::Node& node, const std::string& path) const
    {
        const std::string s = Str(node, path);
        if (s == "true")
        {
            return true;
        }
        if (s == "false")
        {
            return false;
        }
        Fail(node, path, "must be true or false");
    }

    std::string Name(const YAML::Node& node, const std::string& path) const
    {
        const std::string s = Str(node, path);
        if (s.empty() || !(std::isalpha(static_cast<unsigned char>(s[0])) || s[0] == '_'))
        {
            Fail(node, path, "must be a name");
        }
        for (const char c : s)
        {
            if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '_'))
            {
                Fail(node, path, "must be a name");
            }
        }
        return s;
    }

    YAML::Node List(const YAML::Node& node, const std::string& path) const
    {
        if (!node.IsSequence())
        {
            Fail(node, path, "must be a list");
        }
        return node;
    }

    // The map's single key and its value
    std::pair<std::string, YAML::Node> One(const YAML::Node& node, const std::string& path) const
    {
        if (!node.IsMap() || node.size() != 1)
        {
            Fail(node, path, "must be a map of one key");
        }
        return { node.begin()->first.Scalar(), node.begin()->second };
    }

    Action ReadAction(const YAML::Node& node, const std::string& path) const
    {
        const auto [key, value] = One(node, path);
        if (key == "ScriptID")
        {
            return Action::Script(static_cast<uint16_t>(Int(value, path + ".ScriptID", 0, 0x7FFF)));
        }
        if (key == "Jump")
        {
            return Action::Jump(Name(value, path + ".Jump"));
        }
        Fail(node, path, "must be {ScriptID: n} or {Jump: function}");
    }

    std::vector<Action> ReadActions(const YAML::Node& node, const std::string& path) const
    {
        std::vector<Action> actions;
        const auto list = List(node, path);
        for (std::size_t i = 0; i < list.size(); ++i)
        {
            actions.push_back(ReadAction(list[i], path + StrPrintf("[%d]", static_cast<int>(i))));
        }
        return actions;
    }

    // allowed: the operand kinds besides a number
    Operand ReadOperand(const YAML::Node& node, const std::string& path, int64_t max, const std::set<Operand::Kind>& allowed) const
    {
        Operand o;
        if (node.IsScalar())
        {
            const std::string s = node.Scalar();
            const std::pair<const char*, Operand::Kind> words[] = { { "price", Operand::Kind::PRICE },
                { "number", Operand::Kind::NUMBER_VARIABLE }, { "all", Operand::Kind::ALL_GOLD } };
            for (const auto& w : words)
            {
                if (s == w.first)
                {
                    if (!allowed.count(w.second))
                    {
                        Fail(node, path, s + " isn't a value here");
                    }
                    o.kind = w.second;
                    return o;
                }
            }
            o.value = Int(node, path, 0, max);
            return o;
        }
        const auto [key, value] = One(node, path);
        if (key == "local" && allowed.count(Operand::Kind::LOCAL))
        {
            return Operand::Local(Name(value, path + ".local"));
        }
        if (key == "text_item" && allowed.count(Operand::Kind::TEXT_ITEM))
        {
            o.kind = Operand::Kind::TEXT_ITEM;
            o.value = Int(value, path + ".text_item", 0, 3);
            return o;
        }
        if (key == "record" && allowed.count(Operand::Kind::RECORD))
        {
            o.kind = Operand::Kind::RECORD;
            o.value = Int(value, path + ".record", 0, 0x7FFF);
            return o;
        }
        Fail(node, path, "isn't a value here (" + key + ")");
    }

    Test ReadTest(const YAML::Node& node, const std::string& path) const
    {
        const auto [key, value] = One(node, path);
        Test t;
        const std::string at = path + "." + key;
        const std::set<Operand::Kind> vars{ Operand::Kind::LOCAL, Operand::Kind::TEXT_ITEM, Operand::Kind::RECORD };
        if (key == "flags")
        {
            const auto [which, list] = One(value, at);
            if (which != "set" && which != "clear")
            {
                Fail(value, at, "must be {set: [flag]} or {clear: [flag]}");
            }
            if (!list.IsSequence() || list.size() != 1)
            {
                Fail(list, at + "." + which, "must be a list of one flag");
            }
            t.kind = Test::Kind::FLAG;
            t.holds = which == "set";
            t.operand = ReadOperand(list[0], at + "." + which + "[0]", 0x7FF, { Operand::Kind::LOCAL });
            return t;
        }
        if (key == "item")
        {
            const auto keys = Keys(value, at, { "id", "carried", "room_for" }, { "id" });
            if (keys.size() != 2)
            {
                Fail(value, at, "must be {id: i, carried: bool} or {id: i, room_for: bool}");
            }
            t.kind = Has(keys, "carried") ? Test::Kind::ITEM : Test::Kind::ROOM_FOR;
            t.holds = Bool(value[Has(keys, "carried") ? "carried" : "room_for"], at);
            t.operand = ReadOperand(value["id"], at + ".id", 0xFF, vars);
            return t;
        }
        if (key == "player")
        {
            Keys(value, at, { "status" }, { "status" });
            const auto [which, mask] = One(value["status"], at + ".status");
            if (which != "any_bits" && which != "no_bits")
            {
                Fail(value, at, "must be {status: {any_bits: m}} or {status: {no_bits: m}}");
            }
            t.kind = Test::Kind::STATUS;
            t.holds = which == "any_bits";
            t.operand = ReadOperand(mask, at + ".status." + which, 0xFFFF, vars);
            return t;
        }
        if (key == "flag_word")
        {
            const auto keys = Keys(value, at, { "word", "min", "below" }, { "word" });
            if (keys.size() != 2)
            {
                Fail(value, at, "must be {word: w, min: n} or {word: w, below: n}");
            }
            t.kind = Test::Kind::FLAG_WORD;
            t.holds = Has(keys, "min");
            t.word = Int(value["word"], at + ".word", 0, 0xFE);
            t.min = Int(value[t.holds ? "min" : "below"], at, -32768, 32767);
            return t;
        }
        Fail(node, path, "isn't a test (flags, item, player, flag_word)");
    }

    uint16_t ReadRegisters(const YAML::Node& node, const std::string& path) const
    {
        std::vector<std::string> names;
        const auto list = List(node, path);
        for (std::size_t i = 0; i < list.size(); ++i)
        {
            names.push_back(Str(list[i], path));
        }
        const auto mask = RegisterMask(names);
        if (!mask || *mask == 0)
        {
            Fail(node, path, "must list registers (d0-d7, a0-a7), each once");
        }
        return *mask;
    }

    Statement ReadStatement(const YAML::Node& node, const std::string& path) const
    {
        using K = Statement::Kind;
        Statement s;
        if (node.IsScalar())
        {
            const std::pair<const char*, K> words[] = { { "Return", K::RETURN }, { "Ask", K::ASK }, { "RestoreBGM", K::RESTORE_BGM },
                { "RestartBGM", K::RESTART_BGM }, { "ClearTextbox", K::CLEAR_TEXTBOX }, { "Price", K::PRICE },
                { "ConsumeShopItem", K::CONSUME_SHOP_ITEM }, { "CurePalette", K::CURE_PALETTE }, { "SpellbookEffect", K::SPELLBOOK },
                { "SaveGame", K::SAVE_GAME }, { "EndGame", K::END_GAME } };
            for (const auto& w : words)
            {
                if (node.Scalar() == w.first)
                {
                    s.kind = w.second;
                    return s;
                }
            }
            Fail(node, path, "isn't a statement (" + node.Scalar() + ")");
        }
        const auto [key, v] = One(node, path);
        const std::string at = path + "." + key;
        const auto actions = [&](const std::vector<const char*>& names) {
            std::vector<std::string> keys(names.begin(), names.end());
            Keys(v, at, keys, keys);
            for (const char* n : names)
            {
                s.actions.push_back(ReadAction(v[n], at + "." + n));
            }
        };
        if (key == "Action")
        {
            s.kind = K::ACTION;
            s.actions.push_back(ReadAction(v, at));
        }
        else if (key == "Question")
        {
            s.kind = K::QUESTION;
            actions({ "Prompt", "OnYes", "OnNo" });
        }
        else if (key == "SetFlag" || key == "CheckFlag")
        {
            s.kind = key == "SetFlag" ? K::SET_FLAG_ONCE : K::CHECK_FLAG;
            Keys(v, at, { "Flag", "OnClear", "OnSet" }, { "Flag", "OnClear", "OnSet" });
            s.operand.value = Int(v["Flag"], at + ".Flag", 0, 0x7FF);
            s.actions.push_back(ReadAction(v["OnClear"], at + ".OnClear"));
            s.actions.push_back(ReadAction(v["OnSet"], at + ".OnSet"));
        }
        else if (key == "ProgressDependent")
        {
            s.kind = K::PROGRESS;
            const auto list = List(v, at);
            if (list.size() == 0)
            {
                Fail(v, at, "has no record");
            }
            for (std::size_t i = 0; i < list.size(); ++i)
            {
                const std::string rp = at + StrPrintf("[%d]", static_cast<int>(i));
                Keys(list[i], rp, { "Quest", "Progress", "Action" }, { "Quest", "Progress", "Action" });
                ProgressRecord r;
                r.quest = static_cast<uint8_t>(Int(list[i]["Quest"], rp + ".Quest", 0, 7));
                r.progress = static_cast<uint8_t>(Int(list[i]["Progress"], rp + ".Progress", 0, 0xFF));
                r.action = ReadAction(list[i]["Action"], rp + ".Action");
                s.progress.push_back(r);
            }
        }
        else if (key == "PlaySound" || key == "CustomItemAction" || key == "Sleep" || key == "QueueCutscene" || key == "SetNumber" ||
            key == "IslandMap" || key == "ShopItemText" || key == "TakeItem")
        {
            const std::map<std::string, std::pair<K, int64_t>> kinds{ { "PlaySound", { K::PLAY_SOUND, 0xFFFF } },
                { "CustomItemAction", { K::RECORD_ACTION, 0x7FFF } }, { "Sleep", { K::SLEEP, 0xFFFF } },
                { "QueueCutscene", { K::QUEUE_CUTSCENE, 0xFFFF } }, { "SetNumber", { K::SET_NUMBER, 0x7FFFFFFF } },
                { "IslandMap", { K::ISLAND_MAP, 127 } }, { "ShopItemText", { K::SHOP_ITEM_TEXT, 3 } }, { "TakeItem", { K::TAKE_ITEM, 0xFF } } };
            s.kind = kinds.at(key).first;
            s.operand.value = Int(v, at, 0, kinds.at(key).second);
        }
        else if (key == "DisplayPriceMessage")
        {
            s.kind = K::PRICE_MESSAGE;
            if (v.IsSequence())
            {
                s.actions = ReadActions(v, at);
                if (s.actions.size() != ARTICLE_FORMS)
                {
                    Fail(v, at, StrPrintf("must be one action or %d (by article)", ARTICLE_FORMS));
                }
            }
            else
            {
                s.actions.push_back(ReadAction(v, at));
            }
        }
        else if (key == "Shop")
        {
            s.kind = K::SHOP;
            actions({ "OnSalePrompt", "OnSaleConfirm", "OnNoMoney", "OnSaleDecline" });
        }
        else if (key == "Church")
        {
            s.kind = K::CHURCH;
            actions({ "NormalPriest", "SkeletonPriest" });
        }
        else if (key == "Branch")
        {
            s.kind = K::BRANCH;
            s.label = Name(v, at);
        }
        else if (key == "If")
        {
            s.kind = K::IF;
            Keys(v, at, { "Test", "Goto" }, { "Test", "Goto" });
            s.test = ReadTest(v["Test"], at + ".Test");
            s.label = Name(v["Goto"], at + ".Goto");
        }
        else if (key == "Ask")
        {
            s.kind = K::ASK;
            const auto [which, label] = One(v, at);
            if (which != "IfNo" && which != "IfYes")
            {
                Fail(v, at, "must be {IfNo: L} or {IfYes: L}");
            }
            s.flag = which == "IfYes";
            s.label = Name(label, at + "." + which);
        }
        else if (key == "Answer")
        {
            s.kind = K::ANSWER;
            if (v.IsScalar() && (v.Scalar() == "yes" || v.Scalar() == "no"))
            {
                s.flag = v.Scalar() == "yes";
            }
            else
            {
                s.operand = ReadOperand(v, at, 0, { Operand::Kind::LOCAL });
                if (s.operand.kind != Operand::Kind::LOCAL)
                {
                    Fail(v, at, "must be yes, no or {local: x}");
                }
            }
        }
        else if (key == "Do")
        {
            s.kind = K::SET_FLAG;
            const auto list = List(v, at);
            if (list.size() != 1)
            {
                Fail(v, at, "must be [{set_flag: f}]");
            }
            Keys(list[0], at + "[0]", { "set_flag" }, { "set_flag" });
            s.operand = ReadOperand(list[0]["set_flag"], at + "[0].set_flag", 0x7FF, { Operand::Kind::LOCAL, Operand::Kind::RECORD });
        }
        else if (key == "Let")
        {
            s.kind = K::LET;
            const auto [name, value] = One(v, at);
            s.name = Name(v.begin()->first, at);
            if (value.IsScalar() && (value.Scalar() == "yes" || value.Scalar() == "no"))
            {
                s.flag = true;
                s.operand.value = value.Scalar() == "yes" ? 1 : 0;
            }
            else
            {
                s.operand.value = Int(value, at + "." + name, -32768, 0xFFFF);
            }
        }
        else if (key == "Call")
        {
            s.kind = K::CALL;
            Keys(v, at, { "Function", "IfFalse" }, { "Function", "IfFalse" });
            s.label = Name(v["Function"], at + ".Function");
            s.label2 = Name(v["IfFalse"], at + ".IfFalse");
        }
        else if (key == "RemoveGold")
        {
            s.kind = K::REMOVE_GOLD;
            const auto keys = Keys(v, at, { "Amount", "IfShort", "IfPaid" }, { "Amount" });
            if (keys.size() > 2)
            {
                Fail(v, at, "has IfShort and IfPaid");
            }
            s.operand = ReadOperand(v["Amount"], at + ".Amount", 0xFFFF,
                { Operand::Kind::LOCAL, Operand::Kind::PRICE, Operand::Kind::NUMBER_VARIABLE, Operand::Kind::ALL_GOLD });
            if (keys.size() == 2)
            {
                s.flag = Has(keys, "IfPaid");
                s.label = Name(v[s.flag ? "IfPaid" : "IfShort"], at);
            }
        }
        else if (key == "RandomAction")
        {
            s.kind = K::RANDOM_ACTION;
            s.actions = ReadActions(v, at);
            if (s.actions.empty() || s.actions.size() > 127)
            {
                Fail(v, at, "must hold 1 to 127 actions");
            }
        }
        else if (key == "ByArticle")
        {
            s.kind = K::BY_ARTICLE;
            s.actions = ReadActions(v, at);
            if (s.actions.size() != ARTICLE_FORMS)
            {
                Fail(v, at, StrPrintf("must hold %d actions", ARTICLE_FORMS));
            }
        }
        else if (key == "NoMoney")
        {
            s.kind = K::NO_MONEY;
            const std::string t = Str(v, at);
            if (t != "on" && t != "off")
            {
                Fail(v, at, "must be on or off");
            }
            s.flag = t == "on";
        }
        else if (key == "RemoveStatus")
        {
            s.kind = K::REMOVE_STATUS;
            s.operand = ReadOperand(v, at, 0xFFFF, { Operand::Kind::LOCAL, Operand::Kind::RECORD });
        }
        else if (key == "Fade")
        {
            s.kind = K::FADE;
            const auto [which, colour] = One(v, at);
            if ((which != "in" && which != "out") || Str(colour, at) != "black")
            {
                Fail(v, at, "must be {in: black} or {out: black}");
            }
            s.flag = which == "in";
        }
        else if (key == "Save" || key == "Restore")
        {
            s.kind = key == "Save" ? K::SAVE : K::RESTORE;
            s.registers = ReadRegisters(v, at);
        }
        else
        {
            Fail(node, path, "isn't a statement (" + key + ")");
        }
        return s;
    }

    std::vector<Function> ReadFunctions(const YAML::Node& node, const std::string& path) const
    {
        std::vector<Function> list;
        const auto items = List(node, path);
        for (std::size_t i = 0; i < items.size(); ++i)
        {
            const std::string fp = path + StrPrintf("[%d]", static_cast<int>(i));
            const auto keys = Keys(items[i], fp, { "Function", "Statements", "Raw", "FallsInto" }, { "Function" });
            Function f;
            f.name = Name(items[i]["Function"], fp + ".Function");
            const std::string at = path + "." + f.name;
            if (Has(keys, "Statements") == Has(keys, "Raw"))
            {
                Fail(items[i], at, "must have Statements or Raw");
            }
            if (Has(keys, "Statements"))
            {
                const auto st = List(items[i]["Statements"], at + ".Statements");
                for (std::size_t k = 0; k < st.size(); ++k)
                {
                    f.statements.push_back(ReadStatement(st[k], at + StrPrintf(".Statements[%d]", static_cast<int>(k))));
                }
            }
            else
            {
                const auto& r = items[i]["Raw"];
                const auto rk = Keys(r, at + ".Raw", { "Reason", "Bytes", "Asm" }, { "Reason" });
                Raw raw;
                raw.reason = Str(r["Reason"], at + ".Raw.Reason");
                if (Has(rk, "Bytes"))
                {
                    const std::string hex = Str(r["Bytes"], at + ".Raw.Bytes");
                    if (hex.size() % 2)
                    {
                        Fail(r["Bytes"], at + ".Raw.Bytes", "must be hex byte pairs");
                    }
                    std::vector<uint8_t> bytes;
                    for (std::size_t b = 0; b < hex.size(); b += 2)
                    {
                        if (!std::isxdigit(static_cast<unsigned char>(hex[b])) || !std::isxdigit(static_cast<unsigned char>(hex[b + 1])))
                        {
                            Fail(r["Bytes"], at + ".Raw.Bytes", "must be hex byte pairs");
                        }
                        bytes.push_back(static_cast<uint8_t>(std::stoi(hex.substr(b, 2), nullptr, 16)));
                    }
                    raw.bytes = bytes;
                }
                if (Has(rk, "Asm"))
                {
                    raw.text = Str(r["Asm"], at + ".Raw.Asm");
                    if (!raw.text->empty() && raw.text->back() == '\n')
                    {
                        raw.text->pop_back();
                    }
                }
                if (!raw.bytes && !raw.text)
                {
                    Fail(r, at + ".Raw", "has neither Bytes nor Asm");
                }
                f.raw = raw;
            }
            if (Has(keys, "FallsInto"))
            {
                f.falls_into = Name(items[i]["FallsInto"], at + ".FallsInto");
            }
            list.push_back(std::move(f));
        }
        return list;
    }

    std::vector<Action> ReadTable(const YAML::Node& node, const std::string& path) const
    {
        return ReadActions(node, path);
    }

    std::string m_file;
};

int64_t ReadRoom(const Reader& r, const YAML::Node& node, const std::string& path, const RoomNames& rooms)
{
    const std::string s = r.Str(node, path);
    if (rooms.index)
    {
        if (const auto i = rooms.index(s))
        {
            return *i;
        }
    }
    if (!s.empty() && std::isdigit(static_cast<unsigned char>(s[0])))
    {
        return r.Int(node, path, 0, 0xFFFE);
    }
    r.Fail(node, path, "names no room (" + s + ")");
}

const std::string& FileOf(const std::map<std::string, std::string>& files, const char* name)
{
    const auto it = files.find(name);
    if (it == files.cend())
    {
        throw std::runtime_error(std::string("the archive has no ") + name);
    }
    return it->second;
}

} // namespace

// ---------------------------------------------------------------------------------------------

RoomNames RoomNames::Numbered(int64_t count)
{
    RoomNames r;
    r.name = [count](int64_t room) -> std::optional<std::string> {
        if (room < 0 || room >= count)
        {
            return std::nullopt;
        }
        return StrPrintf("Room%03d", static_cast<int>(room));
    };
    r.index = [count](const std::string& name) -> std::optional<int64_t> {
        if (name.size() < 5 || name.compare(0, 4, "Room") != 0)
        {
            return std::nullopt;
        }
        for (std::size_t i = 4; i < name.size(); ++i)
        {
            if (!std::isdigit(static_cast<unsigned char>(name[i])))
            {
                return std::nullopt;
            }
        }
        const int64_t v = std::stoll(name.substr(4));
        if (v >= count || name != StrPrintf("Room%03d", static_cast<int>(v)))
        {
            return std::nullopt;
        }
        return v;
    };
    return r;
}

Names Names::Default(const RoomNames& rooms)
{
    Names n;
    n.rooms = rooms;
    return n;
}

std::map<std::string, std::string> AllToYaml(const DialogueData& data, const Names& names)
{
    std::map<std::string, std::string> files;
    const Writer w(names, data);
    {
        std::vector<std::string> out{ StrPrintf("# dialogue/script.yaml: the Script word blob (%d words). A ScriptID is a word index; a script runs",
                                         static_cast<int>(data.script.size())),
            "# to the word with End and may be entered mid-run. String ids are absolute main-string ids (the word's 13",
            "# bits + rules.yaml StringsBegin); text-item slots are 0-based (0 = g_CurrentTextItem).",
            data.script.empty() ? "Words: []" : "Words:" };
        for (std::size_t i = 0; i < data.script.size(); ++i)
        {
            out.push_back(WordLine(data.script[i], names, i));
        }
        files[SCRIPT_FILE] = Join(out);
    }
    {
        std::vector<std::string> out{ "# dialogue/characters.yaml: CharacterScriptTable (entry n = character n of the rooms' characters lists)",
            "# and the character functions, flat, in code order (FallsInto: the next function).", };
        w.Table(data.characters, false, out);
        w.Functions("Functions", data.character_functions, out);
        files[CHARACTERS_FILE] = Join(out);
    }
    {
        std::vector<std::string> out{ "# dialogue/cutscene_dialogue.yaml: CutsceneScriptTable (by cutscene-dialogue id) and its functions, flat,",
            "# in code order.", };
        w.Table(data.cutscenes, true, out);
        w.Functions("Functions", data.cutscene_functions, out);
        files[CUTSCENES_FILE] = Join(out);
    }
    {
        std::vector<std::string> out{ "# dialogue/shops.yaml: ShopScript (by g_OriginalRoom; markups in sixteenths: price * markup >> 4), the",
            "# shop functions, ShopSpecialItemsScript (table order = the first match; Record: the columns by byte offset)",
            "# and the special-item functions.", data.shops.empty() ? "Shops: []" : "Shops:" };
        for (const auto& s : data.shops)
        {
            out.push_back(Comment("  - Room: " + RoomText(names.rooms, s.room), { Hex(s.room, 3) }));
            out.push_back("    ItemMarkup: " + Dec(s.item_markup));
            out.push_back("    LifestockMarkup: " + Dec(s.lifestock_markup));
            out.push_back(Comment("    OnEnter: " + ActionText(s.on_enter), { w.ScriptComment(s.on_enter) }));
            out.push_back(Comment("    OnLeave: " + ActionText(s.on_leave), { w.ScriptComment(s.on_leave) }));
            out.push_back(Comment("    OnPickUp: " + ActionText(s.on_pick_up), { w.ScriptComment(s.on_pick_up) }));
            out.push_back(Comment("    OnPutDown: " + ActionText(s.on_put_down), { w.ScriptComment(s.on_put_down) }));
            out.push_back(Comment("    OnSteal: " + ActionText(s.on_steal), { w.ScriptComment(s.on_steal) }));
        }
        w.Functions("ShopFunctions", data.shop_functions, out);
        out.push_back(data.special_items.empty() ? "SpecialItems: []" : "SpecialItems:");
        for (const auto& s : data.special_items)
        {
            out.push_back(Comment("  - Item: " + Hex(s.item, 2), { Opt(names.item, s.item) }));
            if (s.room)
            {
                out.push_back(Comment("    Room: " + RoomText(names.rooms, *s.room), { Hex(*s.room, 3) }));
            }
            const std::pair<int64_t, const char*> heads[] = { { PICK_UP_COLUMN, "OnPickUp" }, { PUT_DOWN_COLUMN, "OnPutDown" },
                { STEAL_COLUMN, "OnSteal" } };
            for (const auto& h : heads)
            {
                const auto c = s.columns.find(h.first);
                if (c != s.columns.cend() && c->second.action)
                {
                    out.push_back(Comment(std::string("    ") + h.second + ": " + ActionText(*c->second.action),
                        { w.ScriptComment(*c->second.action) }));
                }
            }
            bool record = false;
            for (const auto& [offset, column] : s.columns)
            {
                if (offset <= STEAL_COLUMN && column.action)
                {
                    continue;
                }
                if (!record)
                {
                    out.push_back("    Record:");
                    record = true;
                }
                out.push_back(column.action ? Comment("      " + Hex(offset, 2) + ": " + ActionText(*column.action), { w.ScriptComment(*column.action) }) :
                    "      " + Hex(offset, 2) + ": {Data: " + Hex(column.data, 4) + "}");
            }
        }
        w.Functions("SpecialItemFunctions", data.special_item_functions, out);
        files[SHOPS_FILE] = Join(out);
    }
    {
        std::vector<std::string> out{ "# dialogue/progress.yaml: GetFlagProgress, recomputed at every ProgressDependent statement: per quest",
            "# (its g_GameFlagProgress byte), the flags in code order; the first set flag gives the byte (none: 0).",
            data.progress.empty() ? "Quests: []" : "Quests:" };
        for (const auto& q : data.progress)
        {
            out.push_back("  - Quest: " + Dec(q.quest));
            out.push_back(q.flags.empty() ? "    Flags: []" : "    Flags:");
            for (const auto& f : q.flags)
            {
                out.push_back(Comment("      - {Flag: " + Hex(f.flag, 3) + ", Progress: " + Dec(f.progress) + "}", { Opt(names.flag, f.flag) }));
            }
        }
        files[PROGRESS_FILE] = Join(out);
    }
    {
        const Rules& r = data.rules;
        std::vector<std::string> out{ "# dialogue/rules.yaml: the interpreter's values, read from the release's code", "StringsBegin: " + Hex(r.strings_begin, 2),
            "SpecialActions:                  # ActionPointerList (script action 5, arguments 1000+)" };
        for (std::size_t i = 0; i < r.special_actions.size(); ++i)
        {
            const auto& a = r.special_actions[i];
            std::string v;
            switch (a.kind)
            {
            case SpecialAction::Kind::RECEIVE_ITEM:
                v = "{ReceiveItem: {Sound: " + Hex(a.sound, 2) + (a.found_string ? ", FoundString: " + Dec(*a.found_string) : ", String: " + Hex(a.string, 2)) + "}}";
                break;
            case SpecialAction::Kind::RECEIVE_GOLD: v = "{ReceiveGold: {Sound: " + Hex(a.sound, 2) + ", String: " + Hex(a.string, 2) + "}}"; break;
            case SpecialAction::Kind::PLAY_MUSIC: v = "{PlayMusic: " + Hex(a.sound, 2) + "}"; break;
            }
            out.push_back(Comment("  " + Dec(SPECIAL_BASE + static_cast<int64_t>(i)) + ": " + v, { Opt(names.sound, a.sound) }));
        }
        const YesNo& y = r.yes_no;
        out.push_back("YesNo:                           # YesNoPrompt");
        out.push_back("  Strings: [" + Dec(y.yes_string) + ", " + Dec(y.no_string) + "]");
        out.push_back("  TextX: [" + Hex(y.yes_x, 2) + ", " + Hex(y.no_x, 2) + "]");
        out.push_back("  CursorX: [" + Hex(y.cursor_yes_x, 2) + ", " + Hex(y.cursor_no_x, 2) + "]");
        out.push_back("  CursorY: " + Hex(y.cursor_y, 3) + "                # added to the text line's Y");
        out.push_back("  CursorSize: " + Hex(y.cursor_size, 2));
        out.push_back("  CursorTile: " + Hex(y.cursor_tile, 4));
        out.push_back("  BlinkStep: " + Dec(y.blink_step));
        out.push_back(Comment("  ConfirmSound: " + Hex(y.confirm_sound, 2), { Opt(names.sound, y.confirm_sound) }));
        out.push_back(std::string("SpeakerName: {Newline: ") + (r.speaker_name.newline ? "true" : "false") + ", TalkMode: " +
            (r.speaker_name.talk_mode ? "true" : "false") + ", ResetItems: " + (r.speaker_name.reset_items ? "true" : "false") + "}");
        out.push_back("SkeletonPriestSprite: " + Hex(r.skeleton_priest_sprite, 2));
        const ErrorScripts& e = r.error_scripts;
        out.push_back("ErrorScripts: {Room: " + Hex(e.room, 3) + ", Slot: " + Hex(e.slot, 3) + ", Speaker: " + Hex(e.speaker, 3) +
            ", Progress: " + Hex(e.progress, 3) + ", Shop: " + Hex(e.shop, 3) + "}   # ScriptIDs, shown only in debug mode");
        out.push_back(std::string("TextboxWaitsForBlockCopies: ") + (r.textbox_waits_for_block_copies ? "true" : "false"));
        out.push_back("NoMoney:                         # NoMoneyEffect's sound before the darkening, RestoreFromNoMoneyEffect's after");
        out.push_back(Comment("  StopSound: " + Hex(r.no_money.stop_sound, 2), { Opt(names.sound, r.no_money.stop_sound) }));
        out.push_back(Comment("  RestoreSound: " + Hex(r.no_money.restore_sound, 2), { Opt(names.sound, r.no_money.restore_sound) }));
        const SpellBook& b = r.spell_book;
        const auto ramp = [&](const SpellBook::Ramp& m) {
            return "{Step: {Red: " + Dec(m.red) + ", Green: " + Dec(m.green) + ", Blue: " + Dec(m.blue) + "}, Lines: " + Hex(m.lines, 1) +
                ", Sleep: " + Dec(m.sleep) + ", Steps: " + Dec(m.steps) + "}";
        };
        out.push_back("SpellBook:                       # SpellBook (script_visualfx.asm): the Destel church's set piece");
        out.push_back("  Buffer: {Clear: " + Dec(b.clear) + ", Wave: " + Dec(b.wave) +
            "}   # g_Buffer's words cleared (dbf); the wave's first word");
        out.push_back("  Wave:                           # _buildWaveTable's runs (its table); the second sets these two, the rest carry on");
        out.push_back("    - {Phase: " + Hex(b.first.phase, 4) + ", Step: " + Hex(b.first.step, 4) + ", StepGrowth: " + Hex(b.first.step_growth, 4) +
            ", Amplitude: " + Hex(b.first.amplitude, 4) + ", AmplitudeStep: " + Hex(b.first.amplitude_step, 4) + ", AmplitudeGrowth: " +
            Hex(b.first.amplitude_growth, 4) + ", Count: " + Hex(b.first.count, 4) + "}");
        out.push_back("    - {AmplitudeStep: " + Hex(b.second_amplitude_step, 4) + ", Count: " + Hex(b.second_count, 4) + "}");
        out.push_back("  Pulse: " + ramp(b.pulse) + "   # _palAdd: d1 ($00BBGGRR), d2, d3, d4 + 1");
        out.push_back("  Frames: " + Dec(b.frames) + "                     # the ripple's (dbf)");
        out.push_back("  Rows: {First: " + Dec(b.first_row) + ", Count: " + Dec(b.rows) + ", Shift: " + Dec(b.shift) +
            "}   # the H-scroll lines rippled; each takes a word asr.w #Shift");
        out.push_back("  Settle: " + ramp(b.settle) + "  # _palSubToSaved");
        const CurePalette& c = r.cure_palette;
        const auto step = [&](const CurePalette::Step& s) {
            return "{Red: " + Dec(s.red) + ", Green: " + Dec(s.green) + ", Blue: " + Dec(s.blue) + "}";
        };
        out.push_back("CurePalette:                     # CurePaletteEffect (script_visualfx.asm): the church cure's flash");
        out.push_back("  Lines: " + Hex(c.lines, 1) + "                      # d2: the palette lines, a bit each");
        out.push_back("  Sleep: " + Dec(c.sleep));
        out.push_back("  Steps: " + Dec(c.steps) + "                        # of each run (d4 + 1)");
        out.push_back("  Rise:                           # _palAdd's two runs");
        out.push_back("    - " + step(c.first));
        out.push_back("    - " + step(c.second));
        out.push_back("  Settle: " + step(c.settle) + "   # _palSubToSaved");
        files[RULES_FILE] = Join(out);
    }
    if (!data.item_articles.empty())
    {
        std::vector<std::string> out{ "# strings/item_articles.yaml: GetItemArticle's form per item (0 vowel, 2 feminine, 4 masculine, 6 plural,",
            "# 8 none), by item id", "Articles:" };
        for (std::size_t i = 0; i < data.item_articles.size(); ++i)
        {
            out.push_back(Comment("  - " + Dec(data.item_articles[i]), { Hex(static_cast<int64_t>(i), 2), Opt(names.item, static_cast<int64_t>(i)) }));
        }
        const auto offsets = [&](const char* key, const char* comment, const std::vector<uint16_t>& words) {
            std::string line = std::string(key) + ": [";
            for (std::size_t i = 0; i < words.size(); ++i)
            {
                line += (i ? ", " : "") + Hex(words[i], 2);
            }
            out.push_back(line + "]   # " + comment);
        };
        offsets("FoundStringOffsets", "GetItemFoundString: added to the string index, by form / 2 (ItemFoundStringOffsets)",
            data.item_found_offsets);
        offsets("UseStringOffsets", "GetItemUseString: likewise (ItemUseStringOffsets)", data.item_use_offsets);
        files[ARTICLES_FILE] = Join(out);
    }
    return files;
}

DialogueData AllFromYaml(const std::map<std::string, std::string>& files, const RoomNames& rooms)
{
    DialogueData d;
    for (const auto& kv : files)
    {
        const std::string& n = kv.first;
        if (n != SCRIPT_FILE && n != CHARACTERS_FILE && n != CUTSCENES_FILE && n != SHOPS_FILE && n != PROGRESS_FILE && n != RULES_FILE &&
            n != ARTICLES_FILE)
        {
            throw std::runtime_error("the dialogue files have an unknown file " + n);
        }
    }
    // rules first: StringsBegin
    {
        const Reader r(RULES_FILE);
        const auto root = r.Load(FileOf(files, RULES_FILE));
        r.Keys(root, "", { "StringsBegin", "SpecialActions", "YesNo", "SpeakerName", "SkeletonPriestSprite", "ErrorScripts",
            "TextboxWaitsForBlockCopies", "NoMoney", "SpellBook", "CurePalette" }, { "StringsBegin", "SpecialActions", "YesNo",
            "SpeakerName", "SkeletonPriestSprite", "ErrorScripts", "TextboxWaitsForBlockCopies", "NoMoney",
            "SpellBook", "CurePalette" });
        Rules& rules = d.rules;
        rules.strings_begin = r.Int(root["StringsBegin"], "StringsBegin", 0, 0xFFFF);
        const auto& sa = root["SpecialActions"];
        r.Keys(sa, "SpecialActions", {});
        int64_t next = SPECIAL_BASE;
        for (const auto& kv : sa)
        {
            const std::string at = "SpecialActions." + kv.first.Scalar();
            if (r.Int(kv.first, at, SPECIAL_BASE, SPECIAL_BASE + 22) != next++)
            {
                r.Fail(kv.first, at, "must number the actions from 1000 in order");
            }
            const auto [kind, v] = r.One(kv.second, at);
            SpecialAction a;
            if (kind == "ReceiveItem")
            {
                a.kind = SpecialAction::Kind::RECEIVE_ITEM;
                const auto keys = r.Keys(v, at + ".ReceiveItem", { "Sound", "String", "FoundString" }, { "Sound" });
                if (keys.size() != 2)
                {
                    r.Fail(v, at, "must have Sound and String or FoundString");
                }
                a.sound = r.Int(v["Sound"], at + ".Sound", 0, 0xFFFF);
                if (Reader::Has(keys, "String"))
                {
                    a.string = r.Int(v["String"], at + ".String", 0, 0xFFFF);
                }
                else
                {
                    a.found_string = r.Int(v["FoundString"], at + ".FoundString", -128, 127);
                }
            }
            else if (kind == "ReceiveGold")
            {
                a.kind = SpecialAction::Kind::RECEIVE_GOLD;
                r.Keys(v, at + ".ReceiveGold", { "Sound", "String" }, { "Sound", "String" });
                a.sound = r.Int(v["Sound"], at + ".Sound", 0, 0xFFFF);
                a.string = r.Int(v["String"], at + ".String", 0, 0xFFFF);
            }
            else if (kind == "PlayMusic")
            {
                a.kind = SpecialAction::Kind::PLAY_MUSIC;
                a.sound = r.Int(v, at + ".PlayMusic", 0, 0xFFFF);
            }
            else
            {
                r.Fail(kv.second, at, "must be ReceiveItem, ReceiveGold or PlayMusic");
            }
            rules.special_actions.push_back(a);
        }
        const auto& yn = root["YesNo"];
        const std::vector<std::string> ynk{ "Strings", "TextX", "CursorX", "CursorY", "CursorSize", "CursorTile", "BlinkStep", "ConfirmSound" };
        r.Keys(yn, "YesNo", ynk, ynk);
        const auto pair = [&](const char* key, int64_t& a, int64_t& b) {
            const auto list = r.List(yn[key], std::string("YesNo.") + key);
            if (list.size() != 2)
            {
                r.Fail(list, std::string("YesNo.") + key, "must be [yes, no]");
            }
            a = r.Int(list[0], std::string("YesNo.") + key, 0, 0xFFFF);
            b = r.Int(list[1], std::string("YesNo.") + key, 0, 0xFFFF);
        };
        pair("Strings", rules.yes_no.yes_string, rules.yes_no.no_string);
        pair("TextX", rules.yes_no.yes_x, rules.yes_no.no_x);
        pair("CursorX", rules.yes_no.cursor_yes_x, rules.yes_no.cursor_no_x);
        rules.yes_no.cursor_y = r.Int(yn["CursorY"], "YesNo.CursorY", 0, 0xFFFF);
        rules.yes_no.cursor_size = r.Int(yn["CursorSize"], "YesNo.CursorSize", 0, 0xFF);
        rules.yes_no.cursor_tile = r.Int(yn["CursorTile"], "YesNo.CursorTile", 0, 0xFFFF);
        rules.yes_no.blink_step = r.Int(yn["BlinkStep"], "YesNo.BlinkStep", 1, 8);
        rules.yes_no.confirm_sound = r.Int(yn["ConfirmSound"], "YesNo.ConfirmSound", 0, 0xFFFF);
        const auto& sp = root["SpeakerName"];
        r.Keys(sp, "SpeakerName", { "Newline", "TalkMode", "ResetItems" }, { "Newline", "TalkMode", "ResetItems" });
        rules.speaker_name.newline = r.Bool(sp["Newline"], "SpeakerName.Newline");
        rules.speaker_name.talk_mode = r.Bool(sp["TalkMode"], "SpeakerName.TalkMode");
        rules.speaker_name.reset_items = r.Bool(sp["ResetItems"], "SpeakerName.ResetItems");
        rules.skeleton_priest_sprite = r.Int(root["SkeletonPriestSprite"], "SkeletonPriestSprite", 0, 0xFF);
        const auto& es = root["ErrorScripts"];
        r.Keys(es, "ErrorScripts", { "Room", "Slot", "Speaker", "Progress", "Shop" }, { "Room", "Slot", "Speaker", "Progress", "Shop" });
        rules.error_scripts.room = static_cast<uint16_t>(r.Int(es["Room"], "ErrorScripts.Room", 0, 0x7FFF));
        rules.error_scripts.slot = static_cast<uint16_t>(r.Int(es["Slot"], "ErrorScripts.Slot", 0, 0x7FFF));
        rules.error_scripts.speaker = static_cast<uint16_t>(r.Int(es["Speaker"], "ErrorScripts.Speaker", 0, 0x7FFF));
        rules.error_scripts.progress = static_cast<uint16_t>(r.Int(es["Progress"], "ErrorScripts.Progress", 0, 0x7FFF));
        rules.error_scripts.shop = static_cast<uint16_t>(r.Int(es["Shop"], "ErrorScripts.Shop", 0, 0x7FFF));
        rules.textbox_waits_for_block_copies = r.Bool(root["TextboxWaitsForBlockCopies"], "TextboxWaitsForBlockCopies");
        const auto& nm = root["NoMoney"];
        r.Keys(nm, "NoMoney", { "StopSound", "RestoreSound" }, { "StopSound", "RestoreSound" });
        rules.no_money.stop_sound = r.Int(nm["StopSound"], "NoMoney.StopSound", 0, 0xFFFF);
        rules.no_money.restore_sound = r.Int(nm["RestoreSound"], "NoMoney.RestoreSound", 0, 0xFFFF);
        const auto& sb = root["SpellBook"];
        SpellBook& b = rules.spell_book;
        r.Keys(sb, "SpellBook", { "Buffer", "Wave", "Pulse", "Frames", "Rows", "Settle" }, { "Buffer", "Wave", "Pulse", "Frames", "Rows",
            "Settle" });
        const auto& buffer = sb["Buffer"];
        r.Keys(buffer, "SpellBook.Buffer", { "Clear", "Wave" }, { "Clear", "Wave" });
        b.clear = r.Int(buffer["Clear"], "SpellBook.Buffer.Clear", 1, 0x10000);
        b.wave = r.Int(buffer["Wave"], "SpellBook.Buffer.Wave", 0, 0x7FFF);
        const auto runs = r.List(sb["Wave"], "SpellBook.Wave");
        if (runs.size() != 2)
        {
            r.Fail(sb["Wave"], "SpellBook.Wave", "must list two runs (the table's)");
        }
        const std::vector<std::string> first{ "Phase", "Step", "StepGrowth", "Amplitude", "AmplitudeStep", "AmplitudeGrowth", "Count" };
        r.Keys(runs[0], "SpellBook.Wave[0]", first, first);
        const auto word = [&](const YAML::Node& n, const std::string& key, const std::string& at) {
            return r.Int(n[key], at + "." + key, 0, 0xFFFF);
        };
        b.first = { word(runs[0], "Phase", "SpellBook.Wave[0]"), word(runs[0], "Step", "SpellBook.Wave[0]"),
            word(runs[0], "StepGrowth", "SpellBook.Wave[0]"), word(runs[0], "Amplitude", "SpellBook.Wave[0]"),
            word(runs[0], "AmplitudeStep", "SpellBook.Wave[0]"), word(runs[0], "AmplitudeGrowth", "SpellBook.Wave[0]"),
            word(runs[0], "Count", "SpellBook.Wave[0]") };
        r.Keys(runs[1], "SpellBook.Wave[1]", { "AmplitudeStep", "Count" }, { "AmplitudeStep", "Count" });
        b.second_amplitude_step = word(runs[1], "AmplitudeStep", "SpellBook.Wave[1]");
        b.second_count = word(runs[1], "Count", "SpellBook.Wave[1]");
        const auto ramp = [&](const char* key, SpellBook::Ramp& m) {
            const std::string at = std::string("SpellBook.") + key;
            const auto& n = sb[key];
            r.Keys(n, at, { "Step", "Lines", "Sleep", "Steps" }, { "Step", "Lines", "Sleep", "Steps" });
            const auto& step = n["Step"];
            r.Keys(step, at + ".Step", { "Red", "Green", "Blue" }, { "Red", "Green", "Blue" });
            m.red = r.Int(step["Red"], at + ".Step.Red", -128, 127);
            m.green = r.Int(step["Green"], at + ".Step.Green", -128, 127);
            m.blue = r.Int(step["Blue"], at + ".Step.Blue", -128, 127);
            m.lines = r.Int(n["Lines"], at + ".Lines", 0, 15);
            m.sleep = r.Int(n["Sleep"], at + ".Sleep", 0, 127);
            m.steps = r.Int(n["Steps"], at + ".Steps", 1, 128);
        };
        ramp("Pulse", b.pulse);
        b.frames = r.Int(sb["Frames"], "SpellBook.Frames", 1, 0x10000);
        const auto& rows = sb["Rows"];
        r.Keys(rows, "SpellBook.Rows", { "First", "Count", "Shift" }, { "First", "Count", "Shift" });
        b.first_row = r.Int(rows["First"], "SpellBook.Rows.First", 0, 255);
        b.rows = r.Int(rows["Count"], "SpellBook.Rows.Count", 1, 256);
        b.shift = r.Int(rows["Shift"], "SpellBook.Rows.Shift", 1, 8);
        ramp("Settle", b.settle);
        const auto& cp = root["CurePalette"];
        CurePalette& c = rules.cure_palette;
        r.Keys(cp, "CurePalette", { "Lines", "Sleep", "Steps", "Rise", "Settle" }, { "Lines", "Sleep", "Steps", "Rise", "Settle" });
        c.lines = r.Int(cp["Lines"], "CurePalette.Lines", 0, 15);
        c.sleep = r.Int(cp["Sleep"], "CurePalette.Sleep", 0, 127);
        c.steps = r.Int(cp["Steps"], "CurePalette.Steps", 1, 128);
        const auto step = [&](const YAML::Node& n, const std::string& at, CurePalette::Step& s) {
            r.Keys(n, at, { "Red", "Green", "Blue" }, { "Red", "Green", "Blue" });
            s.red = r.Int(n["Red"], at + ".Red", -128, 127);
            s.green = r.Int(n["Green"], at + ".Green", -128, 127);
            s.blue = r.Int(n["Blue"], at + ".Blue", -128, 127);
        };
        const auto rise = r.List(cp["Rise"], "CurePalette.Rise");
        if (rise.size() != 2)
        {
            r.Fail(cp["Rise"], "CurePalette.Rise", "must list two runs (the code's)");
        }
        step(rise[0], "CurePalette.Rise[0]", c.first);
        step(rise[1], "CurePalette.Rise[1]", c.second);
        step(cp["Settle"], "CurePalette.Settle", c.settle);
    }
    {
        const Reader r(SCRIPT_FILE);
        const auto root = r.Load(FileOf(files, SCRIPT_FILE));
        r.Keys(root, "", { "Words" }, { "Words" });
        const auto list = r.List(root["Words"], "Words");
        for (std::size_t i = 0; i < list.size(); ++i)
        {
            const std::string at = StrPrintf("Words[%d]", static_cast<int>(i));
            const auto keys = r.Keys(list[i], at, { "String", "LoadItem", "LoadGlobalChar", "LoadNumber", "SetFlag", "GiveItem", "GiveMoney",
                "Special", "SetSpeaker", "SetGlobalSpeaker", "Cutscene", "Slot", "Clear", "End" });
            Word w;
            int kinds = 0;
            for (const auto& k : keys)
            {
                if (k == "Slot" || k == "Clear" || k == "End")
                {
                    continue;
                }
                ++kinds;
                const auto& v = list[i][k];
                const std::string kp = at + "." + k;
                if (k == "String")
                {
                    w.kind = Word::Kind::STRING;
                    w.value = static_cast<uint16_t>(r.Int(v, kp, d.rules.strings_begin, d.rules.strings_begin + 0x1FFF));
                }
                else if (k == "LoadItem" || k == "LoadGlobalChar")
                {
                    w.kind = k == "LoadItem" ? Word::Kind::LOAD_ITEM : Word::Kind::LOAD_SPECIAL;
                    w.value = static_cast<uint16_t>(r.Int(v, kp, 0, k == "LoadItem" ? SPECIAL_BASE - 1 : INDIRECT_ARGUMENT - SPECIAL_BASE - 1));
                    if (!Reader::Has(keys, "Slot"))
                    {
                        r.Fail(list[i], at, "has no Slot");
                    }
                    w.slot = static_cast<uint8_t>(r.Int(list[i]["Slot"], at + ".Slot", 0, 3));
                }
                else if (k == "LoadNumber" || k == "Cutscene")
                {
                    w.kind = k == "LoadNumber" ? Word::Kind::NUMBER : Word::Kind::CUTSCENE;
                    w.value = static_cast<uint16_t>(r.Int(v, kp, 0, INDIRECT_ARGUMENT - 1));
                }
                else if (k == "SetFlag")
                {
                    w.kind = Word::Kind::SET_FLAG;
                    w.value = static_cast<uint16_t>(r.Int(v, kp, 0, SPECIAL_BASE - 1));
                }
                else if (k == "GiveItem" || k == "GiveMoney")
                {
                    if (!v.IsNull())
                    {
                        r.Fail(v, kp, "must be ~");
                    }
                    w.kind = Word::Kind::SPECIAL;
                    w.value = k == "GiveItem" ? SPECIAL_BASE : SPECIAL_BASE + 1;
                }
                else if (k == "Special")
                {
                    w.kind = Word::Kind::SPECIAL;
                    w.value = static_cast<uint16_t>(r.Int(v, kp, SPECIAL_BASE + 2, INDIRECT_ARGUMENT - 1));
                }
                else if (k == "SetSpeaker" || k == "SetGlobalSpeaker")
                {
                    w.kind = k == "SetSpeaker" ? Word::Kind::SPEAKER : Word::Kind::SPECIAL_SPEAKER;
                    w.value = static_cast<uint16_t>(r.Int(v, kp, 0, k == "SetSpeaker" ? SPECIAL_BASE - 1 : INDIRECT_ARGUMENT - SPECIAL_BASE - 1));
                }
            }
            if (kinds != 1)
            {
                r.Fail(list[i], at, "must be one word (String, LoadItem, ...)");
            }
            if (Reader::Has(keys, "Slot") && w.kind != Word::Kind::LOAD_ITEM && w.kind != Word::Kind::LOAD_SPECIAL)
            {
                r.Fail(list[i], at, "has a Slot but loads no item");
            }
            w.clear = Reader::Has(keys, "Clear") && r.Bool(list[i]["Clear"], at + ".Clear");
            w.end = Reader::Has(keys, "End") && r.Bool(list[i]["End"], at + ".End");
            d.script.push_back(w);
        }
    }
    for (const char* file : { CHARACTERS_FILE, CUTSCENES_FILE })
    {
        const Reader r(file);
        const auto root = r.Load(FileOf(files, file));
        r.Keys(root, "", { "Table", "Functions" }, { "Table", "Functions" });
        const bool chars = std::string(file) == CHARACTERS_FILE;
        (chars ? d.characters : d.cutscenes) = r.ReadTable(root["Table"], "Table");
        (chars ? d.character_functions : d.cutscene_functions) = r.ReadFunctions(root["Functions"], "Functions");
    }
    {
        const Reader r(SHOPS_FILE);
        const auto root = r.Load(FileOf(files, SHOPS_FILE));
        r.Keys(root, "", { "Shops", "ShopFunctions", "SpecialItems", "SpecialItemFunctions" },
            { "Shops", "ShopFunctions", "SpecialItems", "SpecialItemFunctions" });
        const auto shops = r.List(root["Shops"], "Shops");
        for (std::size_t i = 0; i < shops.size(); ++i)
        {
            const std::string at = StrPrintf("Shops[%d]", static_cast<int>(i));
            const std::vector<std::string> keys{ "Room", "ItemMarkup", "LifestockMarkup", "OnEnter", "OnLeave", "OnPickUp", "OnPutDown", "OnSteal" };
            r.Keys(shops[i], at, keys, keys);
            Shop s;
            s.room = ReadRoom(r, shops[i]["Room"], at + ".Room", rooms);
            s.item_markup = r.Int(shops[i]["ItemMarkup"], at + ".ItemMarkup", 0, 0xFF);
            s.lifestock_markup = r.Int(shops[i]["LifestockMarkup"], at + ".LifestockMarkup", 0, 0xFF);
            s.on_enter = r.ReadAction(shops[i]["OnEnter"], at + ".OnEnter");
            s.on_leave = r.ReadAction(shops[i]["OnLeave"], at + ".OnLeave");
            s.on_pick_up = r.ReadAction(shops[i]["OnPickUp"], at + ".OnPickUp");
            s.on_put_down = r.ReadAction(shops[i]["OnPutDown"], at + ".OnPutDown");
            s.on_steal = r.ReadAction(shops[i]["OnSteal"], at + ".OnSteal");
            d.shops.push_back(s);
        }
        d.shop_functions = r.ReadFunctions(root["ShopFunctions"], "ShopFunctions");
        const auto specials = r.List(root["SpecialItems"], "SpecialItems");
        for (std::size_t i = 0; i < specials.size(); ++i)
        {
            const std::string at = StrPrintf("SpecialItems[%d]", static_cast<int>(i));
            const auto keys = r.Keys(specials[i], at, { "Item", "Room", "OnPickUp", "OnPutDown", "OnSteal", "Record" }, { "Item" });
            SpecialItem s;
            s.item = r.Int(specials[i]["Item"], at + ".Item", 0, 0x7F);
            if (Reader::Has(keys, "Room"))
            {
                s.room = ReadRoom(r, specials[i]["Room"], at + ".Room", rooms);
            }
            const std::pair<int64_t, const char*> heads[] = { { PICK_UP_COLUMN, "OnPickUp" }, { PUT_DOWN_COLUMN, "OnPutDown" },
                { STEAL_COLUMN, "OnSteal" } };
            for (const auto& h : heads)
            {
                if (Reader::Has(keys, h.second))
                {
                    s.columns[h.first].action = r.ReadAction(specials[i][h.second], at + "." + h.second);
                }
            }
            if (Reader::Has(keys, "Record"))
            {
                const auto& rec = specials[i]["Record"];
                r.Keys(rec, at + ".Record", {});
                for (const auto& kv : rec)
                {
                    const std::string cp = at + ".Record." + kv.first.Scalar();
                    const int64_t offset = r.Int(kv.first, cp, SPECIAL_HEAD_SIZE, 0xFE);
                    if (offset % 2)
                    {
                        r.Fail(kv.first, cp, "must be even (a column is a word)");
                    }
                    if (s.columns.count(offset))
                    {
                        r.Fail(kv.first, cp, "repeats a column (OnPickUp 0x04, OnPutDown 0x06, OnSteal 0x08)");
                    }
                    const auto [kind, v] = r.One(kv.second, cp);
                    if (kind == "Data")
                    {
                        s.columns[offset].data = static_cast<uint16_t>(r.Int(v, cp + ".Data", 0, 0xFFFF));
                    }
                    else
                    {
                        s.columns[offset].action = r.ReadAction(kv.second, cp);
                    }
                }
            }
            if (s.columns.empty())
            {
                r.Fail(specials[i], at, "has no column");
            }
            for (int64_t off = SPECIAL_HEAD_SIZE; off <= s.columns.rbegin()->first; off += 2)
            {
                if (!s.columns.count(off))
                {
                    r.Fail(specials[i], at, StrPrintf("has no column 0x%02X: a record's columns are contiguous", static_cast<int>(off)));
                }
            }
            d.special_items.push_back(s);
        }
        d.special_item_functions = r.ReadFunctions(root["SpecialItemFunctions"], "SpecialItemFunctions");
    }
    {
        const Reader r(PROGRESS_FILE);
        const auto root = r.Load(FileOf(files, PROGRESS_FILE));
        r.Keys(root, "", { "Quests" }, { "Quests" });
        const auto list = r.List(root["Quests"], "Quests");
        for (std::size_t i = 0; i < list.size(); ++i)
        {
            const std::string at = StrPrintf("Quests[%d]", static_cast<int>(i));
            r.Keys(list[i], at, { "Quest", "Flags" }, { "Quest", "Flags" });
            Quest q;
            q.quest = r.Int(list[i]["Quest"], at + ".Quest", 0, 7);
            const auto flags = r.List(list[i]["Flags"], at + ".Flags");
            for (std::size_t k = 0; k < flags.size(); ++k)
            {
                const std::string fp = at + StrPrintf(".Flags[%d]", static_cast<int>(k));
                r.Keys(flags[k], fp, { "Flag", "Progress" }, { "Flag", "Progress" });
                q.flags.push_back({ r.Int(flags[k]["Flag"], fp + ".Flag", 0, 0x7FFF), r.Int(flags[k]["Progress"], fp + ".Progress", 0, 0xFF) });
            }
            d.progress.push_back(q);
        }
    }
    if (files.count(ARTICLES_FILE))
    {
        const Reader r(ARTICLES_FILE);
        const auto root = r.Load(FileOf(files, ARTICLES_FILE));
        r.Keys(root, "", { "Articles", "FoundStringOffsets", "UseStringOffsets" }, { "Articles", "FoundStringOffsets", "UseStringOffsets" });
        const auto list = r.List(root["Articles"], "Articles");
        for (std::size_t i = 0; i < list.size(); ++i)
        {
            d.item_articles.push_back(static_cast<uint8_t>(r.Int(list[i], StrPrintf("Articles[%d]", static_cast<int>(i)), 0, 15)));
        }
        const auto offsets = [&](const char* key, std::vector<uint16_t>& out) {
            const auto words = r.List(root[key], key);
            for (std::size_t i = 0; i < words.size(); ++i)
            {
                out.push_back(static_cast<uint16_t>(r.Int(words[i], StrPrintf("%s[%d]", key, static_cast<int>(i)), 0, 0xFFFF)));
            }
        };
        offsets("FoundStringOffsets", d.item_found_offsets);
        offsets("UseStringOffsets", d.item_use_offsets);
    }
    Check(d);
    return d;
}

} // namespace Dialogue
} // namespace Landstalker
