#include <landstalker/rooms/ViewMasks.h>

#include <landstalker/3d_maps/Tilemap3D.h>
#include <landstalker/main/RoomData.h>

#include <yaml-cpp/yaml.h>

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdlib>
#include <set>
#include <stdexcept>

namespace Landstalker {
namespace ViewMasks {

namespace {

const char* LayerName(Layer layer)
{
    switch (layer)
    {
    case Layer::FOREGROUND: return "foreground";
    case Layer::BACKGROUND: return "background";
    case Layer::BOTH: return "both";
    }
    return "?";
}

std::string Prefix(const std::string& where)
{
    return where.empty() ? std::string() : where + ": ";
}

[[noreturn]] void Fail(const YAML::Node& node, const std::string& where, const std::string& path, const std::string& message)
{
    std::string at;
    if (node.IsDefined() && node.Mark().line >= 0)
    {
        at = " (line " + std::to_string(node.Mark().line + 1) + ")";
    }
    throw std::runtime_error(Prefix(where) + (path.empty() ? std::string() : path + " ") + message + at);
}

// A whole number in [low, high], written in decimal or hex (0x...)
int64_t ReadInt(const YAML::Node& node, const std::string& where, const std::string& path, int64_t low, int64_t high)
{
    if (!node.IsScalar())
    {
        Fail(node, where, path, "must be a whole number");
    }
    const std::string& text = node.Scalar();
    errno = 0;
    char* end = nullptr;
    const bool hex = text.size() > 2 && text[0] == '0' && (text[1] == 'x' || text[1] == 'X');
    const long long value = text.empty() || !(std::isdigit(static_cast<unsigned char>(text[0])) || text[0] == '-') ? 0 :
        std::strtoll(text.c_str() + (hex ? 2 : 0), &end, hex ? 16 : 10);
    if (text.empty() || end == nullptr || *end != '\0' || errno != 0 || (hex && text.size() == 2))
    {
        Fail(node, where, path, "must be a whole number, not \"" + text + "\"");
    }
    if (value < low || value > high)
    {
        Fail(node, where, path, "must be " + std::to_string(low) + " to " + std::to_string(high) + ", not " + text);
    }
    return value;
}

Rect ReadRect(const YAML::Node& node, const std::string& where, const std::string& path)
{
    if (!node.IsMap())
    {
        Fail(node, where, path, "must be a map: {x, y, width, height, layer}");
    }
    static const std::set<std::string> KEYS{"x", "y", "width", "height", "layer"};
    std::set<std::string> seen;
    for (const auto& field : node)
    {
        const std::string key = field.first.IsScalar() ? field.first.Scalar() : std::string();
        if (!KEYS.count(key))
        {
            Fail(field.first, where, path, "has a key that isn't known: \"" + key + "\" (x, y, width, height, layer)");
        }
        if (!seen.insert(key).second)
        {
            Fail(field.first, where, path, "has " + key + " twice");
        }
    }
    for (const std::string& key : KEYS)
    {
        if (!seen.count(key))
        {
            Fail(node, where, path, "has no " + key);
        }
    }
    Rect r;
    r.x = ReadInt(node["x"], where, path + ".x", 0, MAX_CELL);
    r.y = ReadInt(node["y"], where, path + ".y", 0, MAX_CELL);
    r.width = ReadInt(node["width"], where, path + ".width", 1, MAX_CELL + 1 - r.x);
    r.height = ReadInt(node["height"], where, path + ".height", 1, MAX_CELL + 1 - r.y);
    const YAML::Node layer = node["layer"];
    const std::string name = layer.IsScalar() ? layer.Scalar() : std::string();
    if (name == "foreground")
    {
        r.layer = Layer::FOREGROUND;
    }
    else if (name == "background")
    {
        r.layer = Layer::BACKGROUND;
    }
    else if (name == "both")
    {
        r.layer = Layer::BOTH;
    }
    else
    {
        Fail(layer, where, path + ".layer", "must be foreground, background or both, not \"" + name + "\"");
    }
    return r;
}

std::string Write(const ViewMaskList& list, const RoomActions::RoomNames& rooms)
{
    std::string out =
        "# The blocks of each room's map that an engine drawing more than the game's 320x224 screen\n"
        "# doesn't draw: the sources of the room's tile swaps, and the rest of their stashes, where the\n"
        "# game's camera never shows them (docs/assets_format.md). Drawing only: nothing else reads it.\n"
        "# Per room, rectangles of map cells (the room map's cell space, as its tile swaps' map\n"
        "# rectangles: the map's left and top included), over the foreground, the background or both.\n";
    if (list.empty())
    {
        return out + "{}\n";
    }
    for (const auto& [room, rects] : list)
    {
        out += *rooms.name(room) + ":";
        if (rooms.display)
        {
            if (const auto display = rooms.display(room); display && !display->empty())
            {
                std::string line = *display;
                std::replace(line.begin(), line.end(), '\n', ' ');
                out += "  # " + line;
            }
        }
        out += "\n";
        for (const Rect& r : rects)
        {
            out += "  - {x: " + std::to_string(r.x) + ", y: " + std::to_string(r.y) + ", width: " + std::to_string(r.width) +
                   ", height: " + std::to_string(r.height) + ", layer: " + LayerName(r.layer) + "}\n";
        }
    }
    return out;
}

} // namespace

ViewMaskList FromYaml(const std::string& yaml, const RoomActions::RoomNames& rooms, const std::string& where)
{
    std::vector<YAML::Node> documents;
    try
    {
        documents = YAML::LoadAll(yaml);
    }
    catch (const YAML::Exception& e)
    {
        throw std::runtime_error(Prefix(where) + "isn't YAML: " + e.what());
    }
    if (documents.size() > 1)
    {
        throw std::runtime_error(Prefix(where) + "must hold one YAML document, not " + std::to_string(documents.size()));
    }
    ViewMaskList out;
    if (documents.empty() || documents.front().IsNull())
    {
        return out;
    }
    const YAML::Node root = documents.front();
    if (!root.IsMap())
    {
        Fail(root, where, "", "must be a map of room names to lists of rectangles");
    }
    for (const auto& entry : root)
    {
        const std::string name = entry.first.IsScalar() ? entry.first.Scalar() : std::string();
        const auto room = rooms.index(name);
        if (!room)
        {
            Fail(entry.first, where, "", "names \"" + name + "\", which isn't a room");
        }
        if (out.count(*room))
        {
            Fail(entry.first, where, "", "names " + name + " twice");
        }
        const YAML::Node list = entry.second;
        if (!list.IsSequence() || list.size() == 0)
        {
            Fail(list, where, name, "must be a list of rectangles (at least one)");
        }
        if (list.size() > MAX_RECTS)
        {
            Fail(list, where, name, "has more than " + std::to_string(MAX_RECTS) + " rectangles");
        }
        std::vector<Rect>& rects = out[*room];
        for (std::size_t i = 0; i < list.size(); ++i)
        {
            rects.push_back(ReadRect(list[i], where, name + "[" + std::to_string(i) + "]"));
        }
    }
    return out;
}

void Check(const ViewMaskList& list, const RoomActions::RoomNames& rooms, const std::string& where)
{
    for (const auto& [room, rects] : list)
    {
        const auto name = rooms.name(room);
        if (!name)
        {
            throw std::runtime_error(Prefix(where) + "room " + std::to_string(room) + " isn't a room");
        }
        if (rects.empty() || rects.size() > MAX_RECTS)
        {
            throw std::runtime_error(Prefix(where) + *name + " must have 1 to " + std::to_string(MAX_RECTS) + " rectangles");
        }
        for (std::size_t i = 0; i < rects.size(); ++i)
        {
            const Rect& r = rects[i];
            const bool layer = r.layer == Layer::FOREGROUND || r.layer == Layer::BACKGROUND || r.layer == Layer::BOTH;
            if (r.x < 0 || r.y < 0 || r.x > MAX_CELL || r.y > MAX_CELL || r.width < 1 || r.height < 1 ||
                r.x + r.width - 1 > MAX_CELL || r.y + r.height - 1 > MAX_CELL || !layer)
            {
                throw std::runtime_error(Prefix(where) + *name + "[" + std::to_string(i) + "] is out of range");
            }
        }
    }
}

std::string ToYaml(const ViewMaskList& list, const RoomActions::RoomNames& rooms)
{
    Check(list, rooms);
    return Write(list, rooms);
}

const ViewMaskList& GameList()
{
    static const ViewMaskList list = []
    {
        struct Row
        {
            int room, x, y, width, height;
            Layer layer;
        };
        constexpr Layer F = Layer::FOREGROUND;
        constexpr Layer B = Layer::BACKGROUND;
        constexpr Layer X = Layer::BOTH;
        static const Row ROWS[] = {
#include "ViewMaskData.inc"
        };
        ViewMaskList out;
        for (const Row& row : ROWS)
        {
            out[row.room].push_back(Rect{row.x, row.y, row.width, row.height, row.layer});
        }
        return out;
    }();
    return list;
}

ViewMaskList ForGame(const RoomData& rd)
{
    return ForGame(rd, GameList());
}

ViewMaskList ForGame(const RoomData& rd, const ViewMaskList& list)
{
    ViewMaskList out;
    const auto& rooms = rd.GetRoomlist();
    for (const auto& [room, rects] : list)
    {
        if (room < 0 || room >= static_cast<int64_t>(rooms.size()) || !rd.HasTileSwaps(static_cast<uint16_t>(room)))
        {
            continue;
        }
        const auto entry = rd.GetMapForRoom(static_cast<uint16_t>(room));
        const auto map = entry ? entry->GetData() : nullptr;
        if (!map)
        {
            continue;
        }
        const int64_t left = map->GetLeft();
        const int64_t top = map->GetTop();
        const int64_t right = left + map->GetWidth();
        const int64_t bottom = top + map->GetHeight();
        const bool fits = std::all_of(rects.begin(), rects.end(), [&](const Rect& r)
        {
            return r.x >= left && r.y >= top && r.x + r.width <= right && r.y + r.height <= bottom;
        });
        if (fits)
        {
            out.emplace(room, rects);
        }
    }
    return out;
}

} // namespace ViewMasks
} // namespace Landstalker
