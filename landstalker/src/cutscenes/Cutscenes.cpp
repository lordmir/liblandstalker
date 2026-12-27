#include <landstalker/cutscenes/Cutscenes.h>

#include <yaml-cpp/yaml.h>

#include <algorithm>
#include <cctype>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>

namespace Landstalker {
namespace Cutscenes {

// ---------------------------------------------------------------------------------------------
// Value

const Value* Value::Find(const std::string& key) const
{
    for (const auto& f : fields)
    {
        if (f.first == key) return &f.second;
    }
    return nullptr;
}

Value* Value::Find(const std::string& key)
{
    for (auto& f : fields)
    {
        if (f.first == key) return &f.second;
    }
    return nullptr;
}

std::string Value::Op() const
{
    if (type == Type::STRING) return text;
    if (type == Type::MAP && !fields.empty()) return fields.front().first;
    return {};
}

bool Value::operator==(const Value& o) const
{
    if (type != o.type) return false;
    switch (type)
    {
    case Type::NONE: return true;
    case Type::INT:
    case Type::BOOL: return number == o.number;
    case Type::STRING: return text == o.text;
    case Type::LIST: return items == o.items;
    case Type::MAP: return fields == o.fields;
    }
    return false;
}

const Helper* CutsceneSet::FindHelper(const std::string& name) const
{
    for (const auto& h : helpers)
    {
        if (h.name == name) return &h;
    }
    return nullptr;
}

std::string CutsceneName(int index)
{
    char buf[32];
    snprintf(buf, sizeof(buf), "Cutscene%03d", index);
    return buf;
}

std::string FileName(int index)
{
    return std::string(ARCHIVE_DIR) + "/" + CutsceneName(index) + ".yaml";
}

std::optional<int> CutsceneIndex(const std::string& name)
{
    if (name.size() > 8 && name.compare(0, 8, "Cutscene") == 0 &&
        std::all_of(name.begin() + 8, name.end(), [](char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; }))
    {
        return std::stoi(name.substr(8));
    }
    return std::nullopt;
}

// ---------------------------------------------------------------------------------------------
// YAML in

namespace {

std::optional<Value> Number(const std::string& s)
{
    if (s.empty()) return std::nullopt;
    std::size_t i = 0;
    bool neg = false;
    if (s[0] == '-' || s[0] == '+')
    {
        neg = s[0] == '-';
        i = 1;
    }
    if (i >= s.size()) return std::nullopt;
    Value v;
    v.type = Value::Type::INT;
    if (s.size() > i + 2 && s[i] == '0' && (s[i + 1] == 'x' || s[i + 1] == 'X'))
    {
        const std::string digits = s.substr(i + 2);
        if (digits.empty() || !std::all_of(digits.begin(), digits.end(), [](char c) { return std::isxdigit(static_cast<unsigned char>(c)) != 0; }))
        {
            return std::nullopt;
        }
        v.number = static_cast<int64_t>(std::stoull(digits, nullptr, 16));
        v.base = 16;
        v.digits = static_cast<uint8_t>(digits.size());
    }
    else
    {
        const std::string digits = s.substr(i);
        if (!std::all_of(digits.begin(), digits.end(), [](char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; }))
        {
            return std::nullopt;
        }
        v.number = static_cast<int64_t>(std::stoull(digits));
        v.base = 10;
    }
    if (neg) v.number = -v.number;
    return v;
}

Value FromNode(const YAML::Node& n)
{
    if (!n || n.IsNull()) return Value();
    if (n.IsScalar())
    {
        const std::string s = n.Scalar();
        if (n.Tag() != "!")
        {
            if (const auto v = Number(s)) return *v;
            if (s == "true") return Value::Bool(true);
            if (s == "false") return Value::Bool(false);
        }
        return Value::Str(s);
    }
    if (n.IsSequence())
    {
        Value l = Value::List();
        for (const auto& i : n) l.items.push_back(FromNode(i));
        return l;
    }
    Value m = Value::Map();
    for (const auto& kv : n) m.fields.push_back({ kv.first.as<std::string>(), FromNode(kv.second) });
    return m;
}

[[noreturn]] void Fail(const std::string& where, const std::string& what)
{
    throw std::runtime_error(where + ": " + what);
}

std::vector<uint8_t> FromHex(const std::string& text, const std::string& where)
{
    std::vector<uint8_t> out;
    std::string digits;
    for (char c : text)
    {
        if (std::isxdigit(static_cast<unsigned char>(c))) digits += c;
        else if (!std::isspace(static_cast<unsigned char>(c))) Fail(where, "Raw bytes hold something other than hex digits");
    }
    if (digits.size() % 2) Fail(where, "Raw bytes have an odd number of digits");
    for (std::size_t i = 0; i < digits.size(); i += 2) out.push_back(static_cast<uint8_t>(std::stoi(digits.substr(i, 2), nullptr, 16)));
    return out;
}

std::optional<Raw> ReadRaw(const YAML::Node& n, const std::string& where)
{
    if (!n) return std::nullopt;
    if (!n.IsMap()) Fail(where, "Raw is a map: {bytes: ...} or {asm: ...}");
    Raw r;
    if (n["bytes"]) r.bytes = FromHex(n["bytes"].as<std::string>(), where);
    if (n["asm"]) r.text = n["asm"].as<std::string>();
    if (n["reason"]) r.reason = n["reason"].as<std::string>();
    if (r.bytes.empty() && r.text.empty()) Fail(where, "Raw has neither bytes nor asm");
    return r;
}

} // namespace

Value ParseValue(const std::string& yaml)
{
    return FromNode(YAML::Load(yaml));
}

Cutscene FromYaml(const std::string& text, const std::string& where)
{
    YAML::Node root;
    try
    {
        root = YAML::Load(text);
    }
    catch (const YAML::Exception& e)
    {
        Fail(where, e.what());
    }
    if (!root.IsMap()) Fail(where, "a cutscene is a map with Index and Do, Lua or Raw");
    for (const auto& kv : root)
    {
        const std::string k = kv.first.as<std::string>();
        if (k != "Index" && k != "Name" && k != "Do" && k != "Lua" && k != "Raw") Fail(where, "unknown key " + k);
    }
    Cutscene c;
    if (!root["Index"]) Fail(where, "no Index");
    const auto index = Number(root["Index"].Scalar());
    if (!index || index->number < 0 || index->number > 0xFFFF) Fail(where, "Index is a number");
    c.index = static_cast<int>(index->number);
    if (root["Name"]) c.name = root["Name"].as<std::string>();
    const int bodies = (root["Do"] ? 1 : 0) + (root["Lua"] ? 1 : 0) + (root["Raw"] ? 1 : 0);
    if (bodies != 1) Fail(where, "exactly one of Do, Lua and Raw");
    if (root["Do"])
    {
        c.body = FromNode(root["Do"]);
        if (root["Do"].IsNull()) c.body = Value::List();
        if (!c.body.IsList()) Fail(where, "Do is a list of steps");
    }
    if (root["Lua"])
    {
        c.lua = root["Lua"].as<std::string>();
        if (c.lua.empty()) Fail(where, "Lua is empty");
    }
    c.raw = ReadRaw(root["Raw"], where);
    return c;
}

std::vector<Helper> HelpersFromYaml(const std::string& text, const std::string& where)
{
    YAML::Node root;
    try
    {
        root = YAML::Load(text);
    }
    catch (const YAML::Exception& e)
    {
        Fail(where, e.what());
    }
    std::vector<Helper> out;
    if (!root || root.IsNull()) return out;
    if (!root.IsMap() || !root["Helpers"]) Fail(where, "the helpers file is a map with Helpers");
    const YAML::Node helpers = root["Helpers"];
    if (helpers.IsNull()) return out;
    if (!helpers.IsMap()) Fail(where, "Helpers is a map of name: {File, After, Do}");
    for (const auto& kv : helpers)
    {
        Helper h;
        h.name = kv.first.as<std::string>();
        const std::string at = where + ": " + h.name;
        const YAML::Node n = kv.second;
        if (!n.IsMap()) Fail(at, "a helper is a map with File, After and Do or Raw");
        for (const auto& f : n)
        {
            const std::string k = f.first.as<std::string>();
            if (k != "File" && k != "After" && k != "Do" && k != "Raw") Fail(at, "unknown key " + k);
        }
        if (!n["File"]) Fail(at, "no File (DA or DAH)");
        h.file = n["File"].as<std::string>();
        if (h.file != "DA" && h.file != "DAH") Fail(at, "File is DA or DAH");
        if (n["After"]) h.after = n["After"].as<std::string>();
        if ((n["Do"] ? 1 : 0) + (n["Raw"] ? 1 : 0) != 1) Fail(at, "exactly one of Do and Raw");
        if (n["Do"])
        {
            h.body = n["Do"].IsNull() ? Value::List() : FromNode(n["Do"]);
            if (!h.body.IsList()) Fail(at, "Do is a list of steps");
        }
        h.raw = ReadRaw(n["Raw"], at);
        out.push_back(h);
    }
    return out;
}

// ---------------------------------------------------------------------------------------------
// YAML out

namespace {

bool PlainSafe(const std::string& s)
{
    if (s.empty()) return false;
    if (Number(s) || s == "true" || s == "false" || s == "null" || s == "~" || s == "yes" || s == "no") return false;
    for (char c : s)
    {
        if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '.' || c == '-' || c == '/' || c == ' ')) return false;
    }
    return s.front() != ' ' && s.back() != ' ' && s.front() != '-';
}

std::string Quote(const std::string& s)
{
    std::string out = "\"";
    for (char c : s)
    {
        if (c == '"' || c == '\\') out += '\\';
        out += c;
    }
    return out + "\"";
}

std::string Scalar(const Value& v)
{
    switch (v.type)
    {
    case Value::Type::INT:
    {
        if (v.base == 10)
        {
            return std::to_string(static_cast<long long>(v.number));
        }
        // Hex with at least the value's digits (at most 16: an int64's)
        static const char* const hex = "0123456789ABCDEF";
        uint64_t n = static_cast<uint64_t>(v.number < 0 ? -v.number : v.number);
        std::string digits;
        do
        {
            digits.insert(digits.begin(), hex[n & 0xF]);
            n >>= 4;
        } while (n != 0);
        const std::size_t width = static_cast<std::size_t>(std::clamp(static_cast<int>(v.digits), 1, 16));
        if (digits.size() < width) digits.insert(digits.begin(), width - digits.size(), '0');
        return (v.number < 0 ? "-0x" : "0x") + digits;
    }
    case Value::Type::BOOL: return v.number ? "true" : "false";
    case Value::Type::STRING: return PlainSafe(v.text) ? v.text : Quote(v.text);
    case Value::Type::NONE: return "~";
    default: return {};
    }
}

void Comments(const Value& v, std::vector<std::string>& out)
{
    if (!v.comment.empty()) out.push_back(v.comment);
    for (const auto& i : v.items) Comments(i, out);
    for (const auto& f : v.fields) Comments(f.second, out);
}

std::string CommentText(const Value& v)
{
    std::vector<std::string> c;
    Comments(v, c);
    std::string out;
    for (const auto& s : c)
    {
        if (!out.empty()) out += ", ";
        out += s;
    }
    return out;
}

std::string Flow(const Value& v)
{
    if (v.IsList())
    {
        std::string out = "[";
        for (std::size_t k = 0; k < v.items.size(); ++k)
        {
            if (k) out += ", ";
            out += Flow(v.items[k]);
        }
        return out + "]";
    }
    if (v.IsMap())
    {
        std::string out = "{";
        for (std::size_t k = 0; k < v.fields.size(); ++k)
        {
            if (k) out += ", ";
            out += (PlainSafe(v.fields[k].first) ? v.fields[k].first : Quote(v.fields[k].first)) + ": " + Flow(v.fields[k].second);
        }
        return out + "}";
    }
    return Scalar(v);
}

void Line(std::ostringstream& out, int indent, const std::string& text, const std::string& comment)
{
    out << std::string(static_cast<std::size_t>(indent), ' ') << text;
    if (!comment.empty()) out << "  # " << comment;
    out << "\n";
}

struct Emitter
{
    const Names& names;
    std::ostringstream out;

    std::string DialogueComment(const Value& step) const
    {
        if (!names.dialogue) return {};
        const Value* d = step.Find("dialogue");
        if (!d) return {};
        const Value* id = d->IsInt() ? d : d->Find("id");
        if (!id || !id->IsInt()) return {};
        return names.dialogue(id->number).value_or("");
    }

    void Steps(const Value& list, int indent)
    {
        for (const auto& s : list.items) Step(s, indent);
    }

    void Block(const std::string& key, const Value& list, int indent)
    {
        if (!list.IsList() || list.items.empty())
        {
            Line(out, indent, key + ": " + Flow(list), "");
            return;
        }
        Line(out, indent, key + ":", "");
        Steps(list, indent + 2);
    }

    void Step(const Value& s, int indent)
    {
        const std::string pad = "- ";
        const std::string op = s.Op();
        if (s.IsMap() && op == "if")
        {
            Line(out, indent, pad + "if: " + Flow(s.fields[0].second), CommentText(s.fields[0].second));
            for (std::size_t k = 1; k < s.fields.size(); ++k) Block(s.fields[k].first, s.fields[k].second, indent + 2);
            return;
        }
        if (s.IsMap() && s.fields.size() == 1 && op == "repeat" && s.fields[0].second.IsMap())
        {
            const Value& r = s.fields[0].second;
            Line(out, indent, pad + "repeat:", "");
            for (const auto& [k, v] : r.fields)
            {
                if (k == "do") Block("do", v, indent + 4);
                else Line(out, indent + 4, k + ": " + Flow(v), CommentText(v));
            }
            return;
        }
        if (s.IsMap() && s.fields.size() == 1 && (op == "for_each_entity") && s.fields[0].second.IsMap())
        {
            const Value& r = s.fields[0].second;
            Line(out, indent, pad + op + ":", "");
            for (const auto& [k, v] : r.fields)
            {
                if (k == "do") Block("do", v, indent + 4);
                else Line(out, indent + 4, k + ": " + Flow(v), CommentText(v));
            }
            return;
        }
        std::string comment = CommentText(s);
        const std::string d = DialogueComment(s);
        if (!d.empty()) comment = comment.empty() ? d : d + ", " + comment;
        if (s.IsMap() && s.fields.size() == 1)
        {
            Line(out, indent, pad + s.fields[0].first + ": " + Flow(s.fields[0].second), comment);
            return;
        }
        Line(out, indent, pad + Flow(s), comment);
    }
};

std::string Hex(const std::vector<uint8_t>& bytes)
{
    std::string out;
    char buf[4];
    for (std::size_t i = 0; i < bytes.size(); ++i)
    {
        snprintf(buf, sizeof(buf), "%02X", bytes[i]);
        out += buf;
    }
    return out;
}

void WriteRaw(std::ostringstream& out, const Raw& raw, int indent)
{
    const std::string pad(static_cast<std::size_t>(indent), ' ');
    out << pad << "Raw:\n";
    if (!raw.reason.empty()) out << pad << "  reason: " << Quote(raw.reason) << "\n";
    if (!raw.bytes.empty()) out << pad << "  bytes: " << Hex(raw.bytes) << "\n";
    if (!raw.text.empty())
    {
        out << pad << "  asm: |\n";
        std::istringstream in(raw.text);
        std::string line;
        while (std::getline(in, line)) out << pad << "    " << line << "\n";
    }
}

} // namespace

std::string FlowText(const Value& v)
{
    return Flow(v);
}

std::string ToYaml(const Cutscene& c, const Names& names)
{
    Emitter e{ names, {} };
    e.out << "# " << FileName(c.index);
    if (!c.label.empty()) e.out << " (" << c.label << ")";
    e.out << "\nIndex: " << c.index << "\n";
    if (!c.name.empty()) e.out << "Name: " << Scalar(Value::Str(c.name)) << "\n";
    if (c.raw)
    {
        WriteRaw(e.out, *c.raw, 0);
    }
    else if (!c.lua.empty())
    {
        e.out << "Lua: |\n";
        std::istringstream in(c.lua);
        std::string line;
        while (std::getline(in, line)) e.out << "  " << line << "\n";
    }
    else if (c.body.items.empty())
    {
        e.out << "Do: []\n";
    }
    else
    {
        e.out << "Do:\n";
        e.Steps(c.body, 2);
    }
    return e.out.str();
}

std::string HelpersToYaml(const std::vector<Helper>& helpers, const Names& names)
{
    Emitter e{ names, {} };
    e.out << "# " << HELPERS_FILE << ": the cutscene module's shared subroutines (dialogueactions.asm: DA,\n"
          << "# dialogueactionshelpers.asm: DAH), called with call: {helper: name}. File and After place each one in\n"
          << "# the module (right after that handler or helper): a step list falling into the next routine is a\n"
          << "# goto {helper} to the helper placed after it.\n";
    if (helpers.empty())
    {
        e.out << "Helpers: {}\n";
        return e.out.str();
    }
    e.out << "Helpers:\n";
    for (const auto& h : helpers)
    {
        e.out << "  " << h.name << ":";
        if (!h.label.empty()) e.out << "  # " << h.label;
        e.out << "\n    File: " << h.file << "\n";
        if (!h.after.empty()) e.out << "    After: " << h.after << "\n";
        if (h.raw)
        {
            WriteRaw(e.out, *h.raw, 4);
        }
        else if (h.body.items.empty())
        {
            e.out << "    Do: []\n";
        }
        else
        {
            e.out << "    Do:\n";
            e.Steps(h.body, 6);
        }
    }
    return e.out.str();
}

// ---------------------------------------------------------------------------------------------
// Check

namespace {

// The vocabulary: each step's name and the keys its operand map may hold (empty: any value)
const std::map<std::string, std::vector<std::string>>& Vocabulary()
{
    static const std::map<std::string, std::vector<std::string>> v = {
        { "dialogue", {} }, { "wait", {} }, { "wait_until", {} }, { "repeat", { "count", "until", "do" } }, { "if", {} }, { "let", {} },
        { "call", {} }, { "goto", {} }, { "label", {} }, { "abandon", {} }, { "redraw", {} }, { "textbox", {} }, { "sound", {} },
        { "restart_bgm", {} }, { "restore_bgm", {} }, { "set", {} }, { "add", {} }, { "set_flag", {} }, { "clear_flag", {} },
        { "take_item", {} }, { "gold", { "add", "remove" } }, { "health", { "add", "remove" } }, { "friday", {} }, { "playback", { "start" } },
        { "load_room", { "display", "bell", "reload_graphics", "lookup_warp" } }, { "fade", { "out", "in" } }, { "darken", { "steps" } },
        { "visual_effect", {} }, { "palette", {} }, { "hide", {} }, { "tile_swap", {} }, { "open_door", { "cell" } }, { "intro_text", {} },
        { "island_map", {} }, { "shop_event", {} }, { "ending", {} }, { "end_game", {} }, { "pose", {} }, { "wing_flap", {} },
        { "handover", {} }, { "skip_records", {} }, { "set_behaviour", {} }, { "end_list", {} }, { "for_each_entity", {} },
        { "heightmap", {} }, { "collapse", {} }, { "transform", {} }, { "retype_enemy", {} }, { "swap_appearance", {} },
        { "sword_effect_tiles", {} }, { "lithograph", {} }, { "motion_program", {} }, { "set_piece", {} }, { "return", {} },
        { "credits", {} }, { "number", {} }, { "hud", {} }, { "refresh", {} }, { "rotate", {} }, { "spawn", {} }, { "respawn", {} }, { "jump", {} }, { "stash", {} } };
    return v;
}

struct Path
{
    std::set<std::string> locals;
    bool loaded = false;      // A load_room ran
    bool done = false;        // abandon or the ending ran after it
    bool drained = false;     // drain_to_near_death ran: a5 is the player
    bool ended = false;       // A goto (or a return): the path left the body
};

struct Checker
{
    const CutsceneSet& set;
    std::string where;
    std::set<std::string> labels;
    std::map<std::string, bool> helper_loads;
    // (CB13) The locals a label of the body is reached with by its gotos ({cutscene: <this one>,
    // at: label}): those let on every goto's path (a first walk finds them, the second uses them)
    std::string self_name;
    std::map<std::string, std::set<std::string>> label_in;
    std::map<std::string, std::set<std::string>> label_seen;
    bool collecting = false; // The first walk: nothing refused, the gotos' locals noted

    [[noreturn]] void Refuse(const std::string& path, const std::string& what) const
    {
        throw std::runtime_error(where + ": " + path + ": " + what);
    }

    static bool MentionsSelf(const Value& v, bool key_only = false)
    {
        if (v.IsStr() && v.text == "self" && !key_only) return true;
        for (const auto& i : v.items)
        {
            if (MentionsSelf(i)) return true;
        }
        for (const auto& [k, f] : v.fields)
        {
            if (k == "self") return true;
            if (k == "do" || k == "then" || k == "else") continue;
            if (MentionsSelf(f)) return true;
        }
        return false;
    }

    void Reads(const Value& v, const Path& p, const std::string& path) const
    {
        if (v.IsMap())
        {
            const Value* l = v.Find("local");
            if (l && l->IsStr() && !p.locals.count(l->text) && !collecting) Refuse(path, "reads the local " + l->text + " before a let of it on every path");
            for (const auto& [k, f] : v.fields)
            {
                if (k == "do" || k == "then" || k == "else") continue;
                Reads(f, p, path);
            }
        }
        for (const auto& i : v.items) Reads(i, p, path);
    }

    bool HelperLoads(const std::string& name)
    {
        const auto it = helper_loads.find(name);
        if (it != helper_loads.cend()) return it->second;
        helper_loads[name] = false;
        const Helper* h = set.FindHelper(name);
        bool loads = false;
        if (h)
        {
            ForEachStep(h->body, "", [&](const Value& s, const std::string&)
            {
                if (s.Op() == "load_room") loads = true;
                if ((s.Op() == "call" || s.Op() == "goto") && s.fields[0].second.IsMap())
                {
                    const Value* hn = s.fields[0].second.Find("helper");
                    if (hn && hn->IsStr() && HelperLoads(hn->text)) loads = true;
                }
            });
        }
        helper_loads[name] = loads;
        return loads;
    }

    void Target(const Value& t, const std::string& path, bool go)
    {
        if (t.IsStr())
        {
            const auto i = CutsceneIndex(t.text);
            if (!i || *i < 0 || *i >= static_cast<int>(set.cutscenes.size())) Refuse(path, "no cutscene " + t.text);
            return;
        }
        if (t.IsMap())
        {
            if (const Value* h = t.Find("helper"))
            {
                if (!h->IsStr() || !set.FindHelper(h->text)) Refuse(path, "no helper " + FlowText(*h));
                return;
            }
            if (go && t.Find("cutscene") && t.Find("at"))
            {
                const Value* c = t.Find("cutscene");
                const Value* at = t.Find("at");
                const auto i = c->IsStr() ? CutsceneIndex(c->text) : std::nullopt;
                if (!i || *i < 0 || *i >= static_cast<int>(set.cutscenes.size())) Refuse(path, "no cutscene " + FlowText(*c));
                bool found = false;
                ForEachStep(set.cutscenes[static_cast<std::size_t>(*i)].body, "", [&](const Value& s, const std::string&)
                {
                    if (s.Op() == "label" && s.fields[0].second == *at) found = true;
                });
                if (!found) Refuse(path, CutsceneName(*i) + " has no label " + FlowText(*at));
                return;
            }
        }
        Refuse(path, "a target is CutsceneNNN, {helper: name} or (goto) {cutscene: CutsceneNNN, at: label}");
    }

    Path Walk(const Value& list, Path p, const std::string& path)
    {
        if (!list.IsList()) Refuse(path, "a list of steps");
        for (std::size_t k = 0; k < list.items.size(); ++k)
        {
            const Value& s = list.items[k];
            const std::string at = path + "[" + std::to_string(k) + "]";
            if (s.Op() == "label" && s.fields.size() == 1 && s.fields[0].second.IsStr())
            {
                // A label reached by gotos: the locals every one of them, and the fall-through (if
                // the path before it goes on), has
                const auto in = label_in.find(s.fields[0].second.text);
                if (in != label_in.cend())
                {
                    std::set<std::string> locals = in->second;
                    if (!p.ended)
                    {
                        std::set<std::string> both;
                        for (const auto& l : locals)
                        {
                            if (p.locals.count(l)) both.insert(l);
                        }
                        locals = both;
                    }
                    p.locals = locals;
                    p.ended = false;
                }
            }
            if (p.ended && collecting) p.ended = false;
            if (p.ended) Refuse(at, "a step after a goto never runs");
            const std::string op = s.Op();
            const auto voc = Vocabulary().find(op);
            if (op.empty() || voc == Vocabulary().cend()) Refuse(at, "not a step: " + FlowText(s));
            if (s.IsMap() && op != "if" && s.fields.size() != 1) Refuse(at, "a step is one key: " + FlowText(s));
            if (s.IsMap() && !voc->second.empty() && s.fields[0].second.IsMap())
            {
                for (const auto& f : s.fields[0].second.fields)
                {
                    if (std::find(voc->second.begin(), voc->second.end(), f.first) == voc->second.end()) Refuse(at, op + " has no " + f.first);
                }
            }
            if ((p.loaded || p.drained) && op != "let" && MentionsSelf(s))
            {
                Refuse(at, p.loaded ? "a self step after load_room: the caller's entity is gone" : "a self step after drain_to_near_death: a5 is the player");
            }
            if (op == "let")
            {
                if (!s.fields[0].second.IsMap()) Refuse(at, "let: {name: value}");
                Reads(s.fields[0].second, p, at);
                for (const auto& f : s.fields[0].second.fields) p.locals.insert(f.first);
                continue;
            }
            if (op == "if")
            {
                Reads(s.fields[0].second, p, at);
                const Value* then = s.Find("then");
                if (!then) Refuse(at, "if has no then");
                for (const auto& f : s.fields)
                {
                    if (f.first != "if" && f.first != "then" && f.first != "else") Refuse(at, "if has no " + f.first);
                }
                Path a = Walk(*then, p, at + ".then");
                Path b = p;
                if (const Value* other = s.Find("else")) b = Walk(*other, p, at + ".else");
                if (a.ended && b.ended)
                {
                    p = a;
                }
                else if (a.ended)
                {
                    p = b;
                }
                else if (b.ended)
                {
                    p = a;
                }
                else
                {
                    Path m;
                    for (const auto& l : a.locals)
                    {
                        if (b.locals.count(l)) m.locals.insert(l);
                    }
                    m.loaded = a.loaded || b.loaded;
                    m.done = (a.done || !a.loaded) && (b.done || !b.loaded);
                    m.drained = a.drained || b.drained;
                    p = m;
                }
                continue;
            }
            if (op == "repeat" || op == "for_each_entity")
            {
                const Value& r = s.fields[0].second;
                if (!r.IsMap() || !r.Find("do")) Refuse(at, op + ": {..., do: [steps]}");
                if (op == "repeat" && (r.Find("count") != nullptr) == (r.Find("until") != nullptr)) Refuse(at, "repeat has count or until");
                Path inner = Walk(*r.Find("do"), p, at + ".do");
                if (const Value* u = r.Find("until")) Reads(*u, inner, at + ".until");
                if (inner.ended) Refuse(at, "a loop's body leaves it");
                p = inner;
                continue;
            }
            Reads(s, p, at);
            if (op == "label")
            {
                const Value& l = s.fields[0].second;
                if (!l.IsStr()) Refuse(at, "label: name");
                if (!labels.insert(l.text).second) Refuse(at, "a second label " + l.text);
                continue;
            }
            if (op == "call" || op == "goto")
            {
                Target(s.fields[0].second, at, op == "goto");
                if (const Value* h = s.fields[0].second.Find("helper"))
                {
                    if (h->IsStr() && h->text == "drain_to_near_death") p.drained = true;
                    if (h->IsStr() && HelperLoads(h->text))
                    {
                        p.loaded = true;
                        p.done = false;
                    }
                }
                if (op == "goto")
                {
                    // A goto to a label of this cutscene: the locals it brings there
                    const Value& t = s.fields[0].second;
                    const Value* c = t.IsMap() ? t.Find("cutscene") : nullptr;
                    const Value* l = t.IsMap() ? t.Find("at") : nullptr;
                    if (c && l && c->IsStr() && l->IsStr() && c->text == self_name)
                    {
                        auto [it, fresh] = label_seen.emplace(l->text, p.locals);
                        if (!fresh)
                        {
                            std::set<std::string> both;
                            for (const auto& x : it->second)
                            {
                                if (p.locals.count(x)) both.insert(x);
                            }
                            it->second = both;
                        }
                    }
                    p.ended = true;
                }
                continue;
            }
            if (op == "load_room")
            {
                p.loaded = true;
                p.done = false;
            }
            if (op == "abandon" || op == "ending" || op == "end_game" || op == "credits") p.done = true;
            // (CB13) A return ends the path (what follows runs only from a label)
            if (op == "return") p.ended = true;
        }
        return p;
    }
};

} // namespace

std::vector<std::string> StepNames()
{
    std::vector<std::string> out;
    for (const auto& [k, v] : Vocabulary()) out.push_back(k);
    return out;
}

void ForEachStep(const Value& body, const std::string& path, const std::function<void(const Value&, const std::string&)>& fn)
{
    for (std::size_t k = 0; k < body.items.size(); ++k)
    {
        const Value& s = body.items[k];
        const std::string at = path + "[" + std::to_string(k) + "]";
        fn(s, at);
        if (!s.IsMap()) continue;
        for (const auto& [key, v] : s.fields)
        {
            if ((key == "then" || key == "else") && v.IsList()) ForEachStep(v, at + "." + key, fn);
        }
        if (s.fields.size() == 1 && s.fields[0].second.IsMap())
        {
            if (const Value* d = s.fields[0].second.Find("do"))
            {
                if (d->IsList()) ForEachStep(*d, at + ".do", fn);
            }
        }
    }
}

void CheckCutscene(const Cutscene& c, const CutsceneSet& set)
{
    if (c.raw || !c.lua.empty()) return;
    Checker k{ set, CutsceneName(c.index), {}, {} };
    k.self_name = CutsceneName(c.index);
    // (CB13) A first walk for the gotos' locals at the labels (a label they don't reach yet: none
    // known), the second with them
    Checker first = k;
    first.collecting = true;
    for (int pass = 0; pass < 2; ++pass)
    {
        first.labels.clear();
        first.label_seen.clear();
        try
        {
            first.Walk(c.body, Path(), "Do");
        }
        catch (const std::exception&)
        {
            break; // The checking walk says why
        }
        first.label_in = first.label_seen;
    }
    k.label_in = first.label_in;
    const Path p = k.Walk(c.body, Path(), "Do");
    if (p.loaded && !p.done && !p.ended) k.Refuse("Do", "a load_room not followed by abandon or the ending: the caller's entity is gone");
}

void Check(const CutsceneSet& set)
{
    for (std::size_t i = 0; i < set.cutscenes.size(); ++i)
    {
        if (set.cutscenes[i].index != static_cast<int>(i)) throw std::runtime_error(CutsceneName(static_cast<int>(i)) + ": the files' indexes have a gap");
        CheckCutscene(set.cutscenes[i], set);
    }
    std::set<std::string> names;
    for (const auto& h : set.helpers)
    {
        if (!names.insert(h.name).second) throw std::runtime_error("helper " + h.name + ": a second helper of that name");
        if (!h.after.empty() && !CutsceneIndex(h.after) && !set.FindHelper(h.after))
        {
            throw std::runtime_error("helper " + h.name + ": After names no cutscene or helper (" + h.after + ")");
        }
        if (h.raw) continue;
        Checker k{ set, "helper " + h.name, {}, {} };
        k.Walk(h.body, Path(), "Do");
    }
}

} // namespace Cutscenes
} // namespace Landstalker
