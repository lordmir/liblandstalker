// The view masks (rooms/view_masks.yaml, ViewMasks.h): the strict YAML and its round trip, the
// game's list, and (given ROMs or disassemblies: on the command line, or in
// LANDSTALKER_BEHAVIOUR_ROMS, path-list separated, or LANDSTALKER_ROM_PATH; skipped otherwise; an
// argument ending in .asm is a disassembly's main file) the list each release's rooms get.
#include <landstalker/3d_maps/Tilemap3D.h>
#include <landstalker/main/Rom.h>
#include <landstalker/main/RoomData.h>
#include <landstalker/rooms/ViewMasks.h>

#include <gtest/gtest.h>

#include <cstdlib>
#include <filesystem>
#include <sstream>
#include <string>
#include <vector>

using namespace Landstalker;
namespace V = Landstalker::ViewMasks;

namespace {

std::vector<std::string> g_paths;

const RoomActions::RoomNames& Rooms()
{
    static const RoomActions::RoomNames rooms = RoomActions::RoomNames::Numbered(816);
    return rooms;
}

V::ViewMaskList Read(const std::string& yaml)
{
    return V::FromYaml(yaml, Rooms(), "test.yaml");
}

// The message FromYaml refuses yaml with ("" if it doesn't)
std::string Refusal(const std::string& yaml)
{
    try
    {
        Read(yaml);
    }
    catch (const std::runtime_error& e)
    {
        return e.what();
    }
    return {};
}

std::string Repeat(const std::string& text, int count)
{
    std::string out;
    for (int i = 0; i < count; ++i)
    {
        out += text;
    }
    return out;
}

} // namespace

TEST(ViewMasks, ReadsRooms)
{
    const auto list = Read("Room001:\n  - {x: 50, y: 11, width: 7, height: 6, layer: both}\n"
                           "Room143:  # a comment\n  - {x: 47, y: 16, width: 12, height: 13, layer: foreground}\n"
                           "  - {x: 0x19, y: 29, width: 36, height: 28, layer: background}\n");
    ASSERT_EQ(list.size(), 2u);
    EXPECT_EQ(list.at(1), (std::vector<V::Rect>{{50, 11, 7, 6, V::Layer::BOTH}}));
    EXPECT_EQ(list.at(143), (std::vector<V::Rect>{{47, 16, 12, 13, V::Layer::FOREGROUND}, {25, 29, 36, 28, V::Layer::BACKGROUND}}));
    EXPECT_TRUE(Read("").empty());
    EXPECT_TRUE(Read("# nothing\n{}\n").empty());
}

TEST(ViewMasks, Refuses)
{
    const std::string rect = "{x: 1, y: 2, width: 3, height: 4, layer: both}";
    // Each refused, saying why (and where: the file, and the line)
    const std::vector<std::pair<std::string, std::string>> cases{
        {"Room900:\n  - " + rect + "\n", "isn't a room"},
        {"Massan:\n  - " + rect + "\n", "isn't a room"},
        {"Room001:\n  - " + rect + "\nRoom001:\n  - " + rect + "\n", "twice"},
        {"Room001: []\n", "at least one"},
        {"Room001: " + rect + "\n", "must be a list"},
        {"- Room001\n", "must be a map of room names"},
        {"Room001:\n  - [1, 2, 3, 4]\n", "must be a map"},
        {"Room001:\n  - {x: 1, y: 2, width: 3, height: 4, layer: both, colour: 5}\n", "isn't known: \"colour\""},
        {"Room001:\n  - {x: 1, y: 2, width: 3, layer: both}\n", "has no height"},
        {"Room001:\n  - {x: 1, y: 2, width: 3, height: 4}\n", "has no layer"},
        {"Room001:\n  - {x: 1, y: 2, width: 3, height: 4, layer: sprites}\n", "must be foreground, background or both"},
        {"Room001:\n  - {x: 1, y: 2, width: 0, height: 4, layer: both}\n", "width must be 1 to"},
        {"Room001:\n  - {x: -1, y: 2, width: 3, height: 4, layer: both}\n", "x must be 0 to"},
        {"Room001:\n  - {x: 1, y: 2, width: 3, height: 600, layer: both}\n", "height must be 1 to"},
        // Ending by 511: 510 and 511 at most
        {"Room001:\n  - {x: 510, y: 2, width: 3, height: 4, layer: both}\n", "width must be 1 to 2, not 3"},
        {"Room001:\n  - {x: 1, y: 511, width: 3, height: 2, layer: both}\n", "height must be 1 to 1, not 2"},
        {"Room001:\n  - {x: 512, y: 2, width: 1, height: 4, layer: both}\n", "x must be 0 to 511"},
        {"Room001:\n  - {x: 1, x: 1, y: 2, width: 3, height: 4, layer: both}\n", "has x twice"},
        {"Room001:\n" + Repeat("  - " + rect + "\n", 257), "more than 256 rectangles"},
        {"Room001:\n  - {x: 1.5, y: 2, width: 3, height: 4, layer: both}\n", "whole number"},
        {"Room001:\n  - {x: [1], y: 2, width: 3, height: 4, layer: both}\n", "whole number"},
        {"Room001:\n  - " + rect + "\n---\nRoom002:\n  - " + rect + "\n", "one YAML document"},
        {"Room001: [\n", "isn't YAML"},
    };
    for (const auto& [yaml, why] : cases)
    {
        SCOPED_TRACE(yaml);
        const std::string message = Refusal(yaml);
        EXPECT_NE(message.find(why), std::string::npos) << message;
        EXPECT_EQ(message.rfind("test.yaml", 0), 0u) << message;
    }
    // The last cell, and 256 rectangles: allowed
    EXPECT_EQ(Read("Room001:\n  - {x: 511, y: 511, width: 1, height: 1, layer: both}\n").at(1),
              (std::vector<V::Rect>{{511, 511, 1, 1, V::Layer::BOTH}}));
    EXPECT_EQ(Read("Room001:\n" + Repeat("  - " + rect + "\n", 256)).at(1).size(), 256u);
    // The line of what's wrong
    EXPECT_NE(Refusal("Room001:\n  - " + rect + "\n  - {x: 1, y: 2, width: 3, height: 4, layer: up}\n").find("(line 3)"), std::string::npos);
}

TEST(ViewMasks, RoundTrip)
{
    const auto& game = V::GameList();
    const std::string text = V::ToYaml(game, Rooms());
    EXPECT_EQ(Read(text), game);
    // The text written again from what was read: the same
    EXPECT_EQ(V::ToYaml(Read(text), Rooms()), text);
    // Comments with the rooms' display names, which reading ignores
    RoomActions::RoomNames named = Rooms();
    named.display = [](int64_t room) -> std::optional<std::string> { return "Somewhere/" + std::to_string(room); };
    const std::string commented = V::ToYaml(game, named);
    EXPECT_NE(commented.find("Room143:  # Somewhere/143\n"), std::string::npos);
    EXPECT_EQ(Read(commented), game);
    // Empty: a map still
    EXPECT_TRUE(Read(V::ToYaml({}, Rooms())).empty());
    // A list made in code that the file can't hold is refused
    EXPECT_THROW(V::ToYaml({{1, {}}}, Rooms()), std::runtime_error);
    EXPECT_THROW(V::ToYaml({{1, {{0, 0, 0, 1, V::Layer::BOTH}}}}, Rooms()), std::runtime_error);
    EXPECT_THROW(V::ToYaml({{900, {{0, 0, 1, 1, V::Layer::BOTH}}}}, Rooms()), std::runtime_error);
    EXPECT_THROW(V::ToYaml({{1, {{0, 0, 1, 1, static_cast<V::Layer>(7)}}}}, Rooms()), std::runtime_error);
}

TEST(ViewMasks, GameList)
{
    const auto& game = V::GameList();
    std::size_t rects = 0;
    for (const auto& [room, list] : game)
    {
        rects += list.size();
    }
    EXPECT_EQ(game.size(), 98u);
    EXPECT_EQ(rects, 357u);
    // The intro's giant bird: its foreground alone, the sea (its background) kept whole
    ASSERT_TRUE(game.count(143));
    for (const auto& r : game.at(143))
    {
        EXPECT_EQ(r.layer, V::Layer::FOREGROUND);
    }
    EXPECT_TRUE(game.count(698));
}

// Each release's rooms get the game's list, but for Room698 where its map hasn't the stash
TEST(ViewMasks, ForEachRelease)
{
    if (g_paths.empty())
    {
        GTEST_SKIP() << "No ROMs: pass them on the command line, or set LANDSTALKER_BEHAVIOUR_ROMS";
    }
    for (const auto& path : g_paths)
    {
        SCOPED_TRACE(path);
        const bool disassembly = std::filesystem::path(path).extension() == ".asm";
        const auto rd = disassembly ? std::make_unique<RoomData>(std::filesystem::path(path)) :
            std::make_unique<RoomData>(Rom(std::filesystem::path(path)));
        const auto list = V::ForGame(*rd);
        V::ViewMaskList expected = V::GameList();
        if (!rd->HasTileSwaps(698))
        {
            expected.erase(698);
        }
        EXPECT_EQ(list, expected);
        EXPECT_GE(list.size(), 97u);

        // Each test on its own, on a made-up list: a room kept needs tile swaps, and a map that
        // holds each of its rectangles (to its last cell, each side)
        const auto map_of = [&rd](int64_t room) { return rd->GetMapForRoom(static_cast<uint16_t>(room))->GetData(); };
        int64_t plain = -1;
        for (int64_t room = 0; room < static_cast<int64_t>(rd->GetRoomlist().size()) && plain < 0; ++room)
        {
            if (!rd->HasTileSwaps(static_cast<uint16_t>(room)) && rd->GetMapForRoom(static_cast<uint16_t>(room)))
            {
                plain = room;
            }
        }
        ASSERT_GE(plain, 0);
        ASSERT_TRUE(rd->HasTileSwaps(1));
        const auto plain_map = map_of(plain);
        const auto map = map_of(1);
        const int64_t left = map->GetLeft(), top = map->GetTop();
        const int64_t right = left + map->GetWidth() - 1, bottom = top + map->GetHeight() - 1;
        const auto one = [](int64_t x, int64_t y, int64_t w, int64_t h) { return std::vector<V::Rect>{{x, y, w, h, V::Layer::BOTH}}; };
        const auto kept = [&rd](int64_t room, const std::vector<V::Rect>& rects)
        {
            return V::ForGame(*rd, V::ViewMaskList{{room, rects}}).count(room) == 1;
        };
        EXPECT_FALSE(kept(plain, one(plain_map->GetLeft(), plain_map->GetTop(), 1, 1))) << "Room " << plain << " has no tile swaps";
        EXPECT_TRUE(kept(1, one(left, top, map->GetWidth(), map->GetHeight())));
        EXPECT_TRUE(kept(1, one(right, bottom, 1, 1)));
        EXPECT_FALSE(kept(1, one(right, top, 2, 1)));
        EXPECT_FALSE(kept(1, one(left, bottom, 1, 2)));
        if (left > 0)
        {
            EXPECT_FALSE(kept(1, one(left - 1, top, 1, 1)));
        }
        if (top > 0)
        {
            EXPECT_FALSE(kept(1, one(left, top - 1, 1, 1)));
        }
        // One rectangle outside: the room is dropped
        auto two = one(left, top, 1, 1);
        two.push_back({right + 1, top, 1, 1, V::Layer::FOREGROUND});
        EXPECT_FALSE(kept(1, two));
        // A room past the roomlist
        EXPECT_TRUE(V::ForGame(*rd, V::ViewMaskList{{static_cast<int64_t>(rd->GetRoomlist().size()), one(0, 0, 1, 1)}}).empty());
    }
}

int main(int argc, char** argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    for (int i = 1; i < argc; ++i)
    {
        g_paths.emplace_back(argv[i]);
    }
    if (g_paths.empty())
    {
        if (const char* list = std::getenv("LANDSTALKER_BEHAVIOUR_ROMS"))
        {
#ifdef _WIN32
            const char sep = ';';
#else
            const char sep = ':';
#endif
            std::stringstream ss(list);
            std::string item;
            while (std::getline(ss, item, sep))
            {
                if (!item.empty())
                {
                    g_paths.push_back(item);
                }
            }
        }
        else if (const char* rom = std::getenv("LANDSTALKER_ROM_PATH"))
        {
            g_paths.emplace_back(rom);
        }
    }
    return RUN_ALL_TESTS();
}
