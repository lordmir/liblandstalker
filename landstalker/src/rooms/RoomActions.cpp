#include <landstalker/rooms/RoomActions.h>
#include <landstalker/misc/Labels.h>
#include <landstalker/misc/Utils.h>

#include "../behaviours/ConditionYaml.h"

#include <yaml-cpp/yaml.h>

#include <algorithm>
#include <cctype>
#include <sstream>
#include <stdexcept>

namespace Landstalker {
namespace RoomActions {

namespace {

namespace D = Conditions::Detail;
using Conditions::Action;
using Conditions::Context;

const std::vector<std::string> ENTRY_KEYS = { "room", "original_room", "tree_warp_clearing", "continue", "do", "if", "then", "else",
                                              "lua", "raw" };

bool Has(const std::vector<std::string>& keys, const std::string& key)
{
    return std::find(keys.cbegin(), keys.cend(), key) != keys.cend();
}

std::string Item(const std::string& path, std::size_t i)
{
    return path + "[" + std::to_string(i) + "]";
}

std::string Join(const std::string& path, const std::string& key)
{
    return path.empty() ? key : path + "." + key;
}

// A Lua body's text: trailing blanks removed, then one new line
std::string LuaText(std::string source)
{
    while (!source.empty() && (source.back() == '\n' || source.back() == ' ' || source.back() == '\t' || source.back() == '\r'))
    {
        source.pop_back();
    }
    return source.empty() ? source : source + "\n";
}

std::vector<uint8_t> ParseBytes(const YAML::Node& node, const std::string& where, const std::string& path)
{
    const std::string text = D::Scalar(node, where, path, "the code's bytes in hex");
    std::string digits;
    for (const char c : text)
    {
        if (std::isspace(static_cast<unsigned char>(c)))
        {
            continue;
        }
        if (!std::isxdigit(static_cast<unsigned char>(c)))
        {
            D::Fail(node, where, path, "must be the code's bytes in hex, not " + text);
        }
        digits += c;
    }
    if (digits.empty() || digits.size() % 2 != 0)
    {
        D::Fail(node, where, path, "must be whole bytes in hex");
    }
    std::vector<uint8_t> out;
    for (std::size_t i = 0; i < digits.size(); i += 2)
    {
        out.push_back(static_cast<uint8_t>(std::stoi(digits.substr(i, 2), nullptr, 16)));
    }
    return out;
}

std::string BytesText(const std::vector<uint8_t>& bytes)
{
    std::string text;
    for (std::size_t i = 0; i < bytes.size(); ++i)
    {
        text += StrPrintf(i == 0 ? "%02X" : (i % 2 == 0 ? " %02X" : "%02X"), bytes[i]);
    }
    return text;
}

std::string Quoted(const std::string& text)
{
    std::string out = "\"";
    for (const char c : text)
    {
        switch (c)
        {
        case '\\': out += "\\\\"; break;
        case '"': out += "\\\""; break;
        case '\n': out += "\\n"; break;
        case '\t': out += "\\t"; break;
        case '\r': out += "\\r"; break;
        default: out += c; break;
        }
    }
    return out + "\"";
}

// key: | and the text's lines, indented by indent + 2 (|2 when a line starts with a space, so that
// the indent can't be read from it)
void BlockScalar(std::vector<std::string>& out, const std::string& indent, const std::string& key, const std::string& text)
{
    const bool leading_space = !text.empty() && (text.front() == ' ');
    // Chomping: the text's own end (none: "-"; blank lines: "+")
    const bool ends = !text.empty() && text.back() == '\n';
    const bool blank_end = text.size() >= 2 && text.compare(text.size() - 2, 2, "\n\n") == 0;
    out.push_back(indent + key + (leading_space ? ": |2" : ": |") + (!ends ? "-" : blank_end ? "+" : ""));
    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line))
    {
        out.push_back(line.empty() ? std::string() : indent + "  " + line);
    }
}

std::string RoomName(const RoomNames& rooms, int64_t room)
{
    const auto name = rooms.name ? rooms.name(room) : std::nullopt;
    if (!name)
    {
        throw std::runtime_error(StrPrintf("room %lld has no name (rooms/rooms.yaml)", static_cast<long long>(room)));
    }
    return *name;
}

Entry ReadEntry(const YAML::Node& node, const RoomNames& rooms, const std::string& where, const std::string& path)
{
    const auto keys = D::Keys(node, where, path, ENTRY_KEYS, "a room action");
    Entry e;
    const int key_count = Has(keys, "room") + Has(keys, "original_room") + Has(keys, "tree_warp_clearing");
    if (key_count > 1)
    {
        D::Fail(node, where, path, "must have one of room, original_room and tree_warp_clearing");
    }
    if (key_count == 0 && !(keys.size() == 1 && Has(keys, "raw")))
    {
        D::Fail(node, where, path, "has no room, original_room or tree_warp_clearing (only a raw entry, the rest of a chain this "
                                   "library can't read, has none)");
    }
    const int bodies = Has(keys, "do") + Has(keys, "if") + Has(keys, "lua") + Has(keys, "raw");
    if (Has(keys, "tree_warp_clearing"))
    {
        e.key = Entry::Key::TREE_WARP_CLEARING;
        const YAML::Node tw = node["tree_warp_clearing"];
        const std::string at = Join(path, "tree_warp_clearing");
        const auto fields = D::Keys(tw, where, at, { "music", "flag", "scan" }, "tree_warp_clearing");
        for (const char* need : { "music", "flag", "scan" })
        {
            if (!Has(fields, need))
            {
                D::Fail(tw, where, at, std::string("has no ") + need);
            }
        }
        e.tree_warp.music = D::Int(tw["music"], where, Join(at, "music"), 0, 0xFF, "a music track (g_BGM, a byte)");
        e.tree_warp.flag = D::Int(tw["flag"], where, Join(at, "flag"), 0, Conditions::MAX_FLAG, "a flag");
        e.tree_warp.scan = D::Int(tw["scan"], where, Join(at, "scan"), 1, Conditions::MAX_SLOT + 1, "a number of slots");
        if (bodies != 0 || Has(keys, "continue"))
        {
            D::Fail(node, where, path, "a tree_warp_clearing entry has no body and no continue: what it does and where the chain goes "
                                       "on are fixed (docs/assets_format.md)");
        }
        return e;
    }
    if (Has(keys, "room") || Has(keys, "original_room"))
    {
        const std::string key = Has(keys, "room") ? "room" : "original_room";
        e.key = key == "room" ? Entry::Key::ROOM : Entry::Key::ORIGINAL_ROOM;
        const std::string name = D::Scalar(node[key], where, Join(path, key), "a room's name");
        const auto index = rooms.index ? rooms.index(name) : std::nullopt;
        if (!index)
        {
            D::Fail(node[key], where, Join(path, key), name + " isn't a room (rooms/rooms.yaml)");
        }
        e.room = *index;
    }
    else
    {
        e.key = Entry::Key::NONE;
    }
    if (bodies != 1)
    {
        D::Fail(node, where, path, "must have one of do, if, lua and raw");
    }
    if ((Has(keys, "then") || Has(keys, "else")) && !Has(keys, "if"))
    {
        D::Fail(node, where, path, "has then or else without if");
    }
    if (Has(keys, "continue"))
    {
        if (Has(keys, "raw"))
        {
            D::Fail(node["continue"], where, Join(path, "continue"), "a raw entry's code says where the chain goes on");
        }
        e.continues = D::Bool(node["continue"], where, Join(path, "continue"));
    }
    if (Has(keys, "do"))
    {
        e.body = D::ReadActions(node["do"], where, Join(path, "do"), Context::ROOM_ACTION);
    }
    else if (Has(keys, "if"))
    {
        if (!Has(keys, "then"))
        {
            D::Fail(node, where, path, "has if without then");
        }
        Action a;
        a.kind = Action::Kind::IF;
        a.test.push_back(D::ReadTest(node["if"], where, Join(path, "if"), Context::ROOM_ACTION));
        a.then = D::ReadActions(node["then"], where, Join(path, "then"), Context::ROOM_ACTION);
        if (Has(keys, "else"))
        {
            a.otherwise = D::ReadActions(node["else"], where, Join(path, "else"), Context::ROOM_ACTION);
        }
        e.body.push_back(a);
    }
    else if (Has(keys, "lua"))
    {
        const std::string source = LuaText(D::Scalar(node["lua"], where, Join(path, "lua"), "the Lua source text"));
        if (source.empty())
        {
            D::Fail(node["lua"], where, Join(path, "lua"), "is empty");
        }
        e.lua = source;
    }
    else
    {
        const YAML::Node raw = node["raw"];
        const std::string at = Join(path, "raw");
        const auto fields = D::Keys(raw, where, at, { "reason", "bytes", "asm" }, "raw");
        if (Has(fields, "bytes") == Has(fields, "asm"))
        {
            D::Fail(raw, where, at, "must have one of bytes (a ROM's) and asm (a disassembly's)");
        }
        Raw r;
        if (Has(fields, "reason"))
        {
            r.reason = D::Scalar(raw["reason"], where, Join(at, "reason"), "why the code isn't read");
        }
        if (Has(fields, "bytes"))
        {
            r.bytes = ParseBytes(raw["bytes"], where, Join(at, "bytes"));
        }
        else
        {
            r.text = D::Scalar(raw["asm"], where, Join(at, "asm"), "the code's text");
            if (r.text->empty())
            {
                D::Fail(raw["asm"], where, Join(at, "asm"), "is empty");
            }
        }
        e.raw = r;
    }
    return e;
}

std::vector<std::string> EntryLines(const Entry& e, const Names& names)
{
    std::vector<std::string> lines;
    const auto name = [](const std::function<std::optional<std::string>(int64_t)>& f, int64_t v) {
        const auto n = f ? f(v) : std::nullopt;
        return n ? *n : std::string();
    };
    switch (e.key)
    {
    case Entry::Key::ROOM:
    case Entry::Key::ORIGINAL_ROOM:
        lines.push_back(D::WithComment(std::string(e.key == Entry::Key::ROOM ? "room: " : "original_room: ") + RoomName(names.rooms, e.room),
            { name(names.rooms.display, e.room) }));
        break;
    case Entry::Key::TREE_WARP_CLEARING:
        lines.push_back(D::WithComment("tree_warp_clearing: {music: " + D::Hex(e.tree_warp.music, 2) + ", flag: " + D::Hex(e.tree_warp.flag, 3) +
            ", scan: " + std::to_string(e.tree_warp.scan) + "}", { name(names.music, e.tree_warp.music), name(names.conditions.flag, e.tree_warp.flag) }));
        return lines;
    case Entry::Key::NONE:
        break;
    }
    if (e.continues)
    {
        lines.push_back("continue: true");
    }
    if (e.lua)
    {
        BlockScalar(lines, "", "lua", *e.lua);
    }
    else if (e.raw)
    {
        lines.push_back("raw:");
        if (!e.raw->reason.empty())
        {
            lines.push_back("  reason: " + Quoted(e.raw->reason));
        }
        if (e.raw->bytes)
        {
            lines.push_back("  bytes: \"" + BytesText(*e.raw->bytes) + "\"");
        }
        else if (e.raw->text)
        {
            BlockScalar(lines, "  ", "asm", *e.raw->text);
        }
    }
    else if (e.body.size() == 1 && e.body.front().kind == Action::Kind::IF)
    {
        for (const auto& l : D::ActionLines(e.body.front(), names.conditions))
        {
            lines.push_back(l);
        }
    }
    else
    {
        lines.push_back("do:");
        for (const auto& l : D::ActionListLines(e.body, names.conditions))
        {
            lines.push_back("  " + l);
        }
        if (e.body.empty())
        {
            lines.back() = "do: []";
        }
    }
    return lines;
}

std::string Write(const RoomActionList& list, const Names& names)
{
    if (list.empty())
    {
        return "room_actions: []\n";
    }
    std::string text = "room_actions:\n";
    for (const auto& e : list)
    {
        const auto lines = EntryLines(e, names);
        for (std::size_t i = 0; i < lines.size(); ++i)
        {
            if (lines[i].empty())
            {
                text += "\n";
                continue;
            }
            text += (i == 0 ? "  - " : "    ") + lines[i] + "\n";
        }
    }
    return text;
}

} // namespace

RoomNames RoomNames::Numbered(int64_t count)
{
    RoomNames r;
    r.name = [count](int64_t room) -> std::optional<std::string>
    {
        if (room < 0 || room >= count)
        {
            return std::nullopt;
        }
        return StrPrintf("Room%03lld", static_cast<long long>(room));
    };
    r.index = [count](const std::string& name) -> std::optional<int64_t>
    {
        if (name.size() < 7 || name.compare(0, 4, "Room") != 0 || !std::all_of(name.begin() + 4, name.end(), [](char c) { return std::isdigit(static_cast<unsigned char>(c)); }))
        {
            return std::nullopt;
        }
        if (name.size() > 9)
        {
            return std::nullopt;
        }
        const int64_t room = std::stoll(name.substr(4));
        if (room >= count || StrPrintf("Room%03lld", static_cast<long long>(room)) != name)
        {
            return std::nullopt;
        }
        return room;
    };
    return r;
}

Names Names::Default(const RoomNames& rooms)
{
    Names n;
    n.rooms = rooms;
    if (!n.rooms.display)
    {
        // The rooms' labels, as comments
        n.rooms.display = [](int64_t room) -> std::optional<std::string>
        {
            const auto label = room >= 0 && room <= 0xFFFF ? Labels::Get(Labels::C_ROOMS, static_cast<int>(room)) : std::nullopt;
            return label ? std::optional<std::string>(wstr_to_utf8(*label)) : std::nullopt;
        };
    }
    n.conditions = Conditions::Names::Default();
    n.music = [](int64_t id) -> std::optional<std::string>
    {
        const auto label = Labels::Get(Labels::C_SOUNDS, static_cast<int>(id));
        return label ? std::optional<std::string>(wstr_to_utf8(*label)) : std::nullopt;
    };
    return n;
}

RoomActionList FromYaml(const std::string& yaml, const RoomNames& rooms, const std::string& where)
{
    std::vector<YAML::Node> documents;
    try
    {
        documents = YAML::LoadAll(yaml);
    }
    catch (const YAML::Exception& e)
    {
        throw std::runtime_error((where.empty() ? std::string() : where + ": ") + "isn't YAML: " + e.what());
    }
    if (documents.size() != 1)
    {
        throw std::runtime_error((where.empty() ? std::string() : where + ": ") + "must hold one YAML document, not " +
            std::to_string(documents.size()));
    }
    const YAML::Node root = documents.front();
    const auto keys = D::Keys(root, where, "", { "room_actions" }, "the room actions");
    if (!Has(keys, "room_actions"))
    {
        D::Fail(root, where, "", "has no room_actions");
    }
    const YAML::Node list = root["room_actions"];
    if (!list.IsSequence())
    {
        D::Fail(list, where, "room_actions", "must be a list of entries (an empty one: [])");
    }
    if (list.size() > MAX_ENTRIES)
    {
        D::Fail(list, where, "room_actions", "has more than " + std::to_string(MAX_ENTRIES) + " entries");
    }
    RoomActionList out;
    for (std::size_t i = 0; i < list.size(); ++i)
    {
        out.push_back(ReadEntry(list[i], rooms, where, Item("room_actions", i)));
    }
    return out;
}

void Check(const RoomActionList& list, const RoomNames& rooms, const std::string& where)
{
    Names plain;
    plain.rooms = rooms;
    plain.rooms.display = nullptr;
    const std::string text = Write(list, plain);
    RoomActionList back;
    try
    {
        back = FromYaml(text, rooms, where);
    }
    catch (const std::exception& e)
    {
        throw std::runtime_error(std::string(e.what()) + "\n" + text);
    }
    if (back != list)
    {
        for (std::size_t i = 0; i < list.size() && i < back.size(); ++i)
        {
            if (!(back[i] == list[i]))
            {
                throw std::runtime_error((where.empty() ? std::string() : where + ": ") + Describe(list, i, rooms) +
                    " has parts its YAML can't hold (e.g. a comparison with the wrong number of values, or empty if / then)");
            }
        }
        throw std::runtime_error((where.empty() ? std::string() : where + ": ") + "has parts its YAML can't hold");
    }
}

std::string ToYaml(const RoomActionList& list, const Names& names)
{
    Check(list, names.rooms);
    return Write(list, names);
}

RoomActionList Normalise(const RoomActionList& list)
{
    RoomActionList out = list;
    for (auto& e : out)
    {
        e.body = D::Normalise(e.body);
    }
    return out;
}

void Validate(const RoomActionList& list, const Limits& limits, const std::string& where)
{
    const std::string prefix = where.empty() ? std::string() : where + ": ";
    for (std::size_t i = 0; i < list.size(); ++i)
    {
        const Entry& e = list[i];
        const std::string what = Describe(list, i, RoomNames::Numbered());
        if ((e.key == Entry::Key::ROOM || e.key == Entry::Key::ORIGINAL_ROOM) && (e.room < 0 || e.room >= limits.room_count))
        {
            throw std::runtime_error(prefix + what + StrPrintf(" names room %lld: there are %lld", static_cast<long long>(e.room),
                static_cast<long long>(limits.room_count)));
        }
        if (e.key == Entry::Key::TREE_WARP_CLEARING && e.tree_warp.flag >= limits.flag_count)
        {
            throw std::runtime_error(prefix + what + StrPrintf(" tests flag 0x%03llX: the game has %lld flags",
                static_cast<long long>(e.tree_warp.flag), static_cast<long long>(limits.flag_count)));
        }
        Conditions::Limits flags;
        flags.flag_count = limits.flag_count;
        D::Validate(e.body, flags, where, what);
    }
}

RoomActionList RemapRooms(const RoomActionList& list, const std::function<std::optional<int64_t>(int64_t)>& mapping)
{
    RoomActionList out;
    for (const auto& e : list)
    {
        if (e.key == Entry::Key::ROOM || e.key == Entry::Key::ORIGINAL_ROOM)
        {
            const auto room = mapping(e.room);
            if (!room)
            {
                continue;
            }
            Entry moved = e;
            moved.room = *room;
            out.push_back(moved);
            continue;
        }
        out.push_back(e);
    }
    return out;
}

std::string Describe(const RoomActionList& list, std::size_t index, const RoomNames& rooms)
{
    std::string text = "entry " + std::to_string(index);
    if (index >= list.size())
    {
        return text;
    }
    const Entry& e = list[index];
    const auto room = [&] {
        const auto n = rooms.name ? rooms.name(e.room) : std::nullopt;
        return n ? *n : std::to_string(e.room);
    };
    switch (e.key)
    {
    case Entry::Key::ROOM: return text + " (room " + room() + ")";
    case Entry::Key::ORIGINAL_ROOM: return text + " (original_room " + room() + ")";
    case Entry::Key::TREE_WARP_CLEARING: return text + " (tree_warp_clearing)";
    case Entry::Key::NONE: return text + " (raw)";
    }
    return text;
}

} // namespace RoomActions
} // namespace Landstalker
