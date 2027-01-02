// The room actions (RoomActions.h, RoomActionCode.h): the strict YAML reader and writer, and reading
// and writing them in each release's code.
//
// The ROM cases run on the ROMs given on the command line (room_actions_tests us.bin eur.bin ...),
// or in LANDSTALKER_BEHAVIOUR_ROMS (paths separated by ':', ';' on Windows), or
// LANDSTALKER_ROM_PATH; skipped otherwise. An argument ending in .asm is a disassembly's main file
// (landstalker_us.asm): its customroomactions1.asm and customroomactions2.asm are read with the
// same templates. The golden file (tests/data/room_actions/room_actions.yaml, reviewed against the
// game's code) is what every release exports.

#include <landstalker/behaviours/Conditions.h>
#include <landstalker/main/AsmFile.h>
#include <landstalker/main/RoomData.h>
#include <landstalker/main/Rom.h>
#include <landstalker/main/RomLabels.h>
#include <landstalker/main/ScriptData.h>
#include <landstalker/misc/Labels.h>
#include <landstalker/rooms/RoomActionCode.h>
#include <landstalker/rooms/RoomActions.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <optional>
#include <sstream>

using namespace Landstalker;
namespace R = Landstalker::RoomActions;
namespace C = Landstalker::Conditions;

namespace {

std::vector<std::string> g_rom_paths;
std::vector<std::string> g_asm_paths;

std::string ReadText(const std::filesystem::path& path)
{
    std::ifstream f(path, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

std::string Golden()
{
    return ReadText(std::filesystem::path(ROOM_ACTIONS_GOLDEN_DIR) / "room_actions.yaml");
}

const R::RoomNames& Rooms()
{
    static const R::RoomNames rooms = R::RoomNames::Numbered(840);
    return rooms;
}

R::Names Plain()
{
    R::Names n;
    n.rooms = Rooms();
    return n;
}

// The message FromYaml throws for text, or "" if it reads it
std::string Refusal(const std::string& text)
{
    try
    {
        R::FromYaml(text, Rooms(), "Test.yaml");
    }
    catch (const std::exception& e)
    {
        return e.what();
    }
    return "";
}

std::string ConditionRefusal(const std::string& text)
{
    try
    {
        C::FromYaml(text, "Test.yaml");
    }
    catch (const std::exception& e)
    {
        return e.what();
    }
    return "";
}

bool Contains(const std::string& s, const std::string& part)
{
    return s.find(part) != std::string::npos;
}

// One entry for room 1 with this body (indented as an entry's keys)
std::string One(const std::string& body)
{
    return "room_actions:\n  - room: Room001\n" + body;
}

} // namespace

// ---------------------------------------------------------------------------------------------
// The YAML

TEST(RoomActionTableTest, RoomGuardsSurviveEditingAndReparsing)
{
    using Key = RoomActionTable::KeyType;
    RoomActionTable table;
    const std::map<std::string, std::string> defines{{"ROOM_BASE", "$A"}};
    ASSERT_TRUE(table.Parse(
        "DoCustomRoomActions:\n\tcmpi.w #ROOM_BASE,(g_OriginalRoom).l\n\tbne.s _Next0\n\tnop\n",
        "_Next0:\n\tcmpi.w #ROOM_BASE,(g_CurrentRoom).l\n\tbne.w _Next1\n\tnop\n_Next1:\n\tnop\n", defines));
    ASSERT_EQ(table.GetBranches().size(), 3u);
    EXPECT_EQ(table.GetBranches()[0].key, Key::ORIGINAL_ROOM);
    EXPECT_EQ(table.GetBranches()[1].key, Key::ROOM);
    EXPECT_EQ(table.FindByRoom(10), (std::vector<std::size_t>{0, 1}));
    EXPECT_TRUE(table.FindByRoom(11).empty());
    EXPECT_FALSE(table.IsRemovable("DoCustomRoomActions"));

    ASSERT_TRUE(table.AddRoomBranch(11));
    const auto shared = table.AddOriginalRoomBranch(10, "\t\tnop");
    ASSERT_TRUE(shared);
    ASSERT_TRUE(table.AddBgmBranch(10));
    EXPECT_EQ(table.FindByRoom(11, {11, 10}), (std::vector<std::size_t>{0, 2, 3}));
    EXPECT_EQ(table.FindByBgm(10), (std::vector<std::size_t>{4}));
    EXPECT_NE(table.EmitFile2().find("#ROOM_BASE,(g_OriginalRoom).l"), std::string::npos);
    RoomActionTable parsed;
    ASSERT_TRUE(parsed.Parse(table.EmitFile1(), table.EmitFile2(), defines));
    EXPECT_EQ(parsed.FindByRoom(11, {11, 10}), (std::vector<std::size_t>{0, 2, 3}));
    EXPECT_EQ(parsed.FindByRoom(10), (std::vector<std::size_t>{0, 1, 3}));
    EXPECT_TRUE(table.RemoveBranch(*shared));
    EXPECT_EQ(table.FindByRoom(11, {11, 10}), (std::vector<std::size_t>{0, 2}));
}

TEST(RoomActionTableTest, OriginalRoomsFollowTransitionOrder)
{
    WarpList warps;
    warps.UpdateTransitionsForRoom(2, {{2, 5, 1}, {1, 2, 2}, {2, 3, 3}, {2, 3, 4}});
    warps.UpdateTransitionsForRoom(4, {{4, 3, 5}});
    EXPECT_EQ(warps.GetPossibleOriginalRooms(3), (std::vector<uint16_t>{3, 4, 2, 1}));
    EXPECT_EQ(warps.GetPossibleOriginalRooms(5), (std::vector<uint16_t>{5, 2}));
    EXPECT_EQ(warps.GetPossibleOriginalRooms(1), (std::vector<uint16_t>{1}));
}

TEST(RoomActionsYaml, GoldenFileIsCanonical)
{
    const std::string golden = Golden();
    const auto list = R::FromYaml(golden, Rooms());
    EXPECT_EQ(list.size(), 36u);
    // Read back from its own text: the same entries, and the same text again
    const std::string text = R::ToYaml(list, Plain());
    EXPECT_EQ(R::FromYaml(text, Rooms()), list);
    EXPECT_EQ(R::ToYaml(R::FromYaml(text, Rooms()), Plain()), text);
    // The golden file is that text with its comments
    std::string stripped;
    std::istringstream lines(golden);
    std::string line;
    while (std::getline(lines, line))
    {
        if (!line.empty() && line.front() == '#')
        {
            continue;
        }
        const auto hash = line.find("  # ");
        stripped += (hash == std::string::npos ? line : line.substr(0, hash)) + "\n";
    }
    EXPECT_EQ(stripped, text);
    // Its normal form is itself
    EXPECT_EQ(R::Normalise(list), list);
}

TEST(RoomActionsYaml, ReaderAcceptsEveryForm)
{
    const auto list = R::FromYaml(
        "room_actions:\n"
        "  - original_room: Room630\n"
        "    continue: true\n"
        "    do:\n"
        "      - clear_flag: 0x14B\n"
        "      - set_flag: 3\n"
        "  - room: Room002\n"
        "    if: [{flags: {set: [1], clear: [2]}}, {player: {x: {max: 0x24}, facing: NE}}]\n"
        "    then:\n"
        "      - set: {entity: {slot: 0, z: 0x10, cell: [0x10, 0x12], facing: SW, behaviour_word: 0, hidden: false}}\n"
        "      - set: {entities: {slots: [8, 0], parked: x, gravity: false, not_solid: true}}\n"
        "      - set: {playback: {word: 0}}\n"
        "      - end_list: 2\n"
        "      - hide: [3, 4]\n"
        "      - retype: {slots: [1, 2], type: 0x0F, graphic: 0x4F, palette: 3, height: 0x0B, rotation_and_size: 0xC8}\n"
        "    else:\n"
        "      - if: {any: [{flag_number: {low: 0x09D, bits: 3, value: {min: 3}}}, {not: {pad: {port: 2, state: 0xE0}}}]}\n"
        "        then: [{hide: [0]}]\n"
        "  - tree_warp_clearing: {music: 0x1D, flag: 0x127, scan: 15}\n"
        "  - room: Room003\n"
        "    lua: |\n"
        "      entity(0):hide()\n"
        "  - room: Room004\n"
        "    if:\n"
        "      entity: {slot: 2, hidden: true, behaviour_word: {ne: 0}, x: 3}\n"
        "    then: [{set: {entity: {slot: 2, hidden: false}}}]\n"
        "  - room: Room005\n"
        "    raw:\n"
        "      reason: \"the nearest, A, differs\"\n"
        "      bytes: \"4E75 6000\"\n"
        "  - raw:\n"
        "      asm: |\n"
        "        \\t\\tnop\n",
        Rooms());
    ASSERT_EQ(list.size(), 7u);
    EXPECT_EQ(list[0].key, R::Entry::Key::ORIGINAL_ROOM);
    EXPECT_EQ(list[0].room, 630);
    EXPECT_TRUE(list[0].continues);
    EXPECT_EQ(list[1].body.size(), 1u);
    const auto& then = list[1].body[0].then;
    ASSERT_EQ(then.size(), 6u);
    // The fields in the YAML's order; Normalise puts them in the Field order
    EXPECT_EQ(then[0].fields.front().first, C::Field::Z);
    EXPECT_EQ(R::Normalise(list)[1].body[0].then[0].fields.front().first, C::Field::CELL);
    EXPECT_EQ(then[0].fields[1].second, C::Operand::Cell(0x10, 0x12));
    EXPECT_EQ(then[1].target, C::Action::Target::ENTITIES);
    EXPECT_EQ(then[1].fields[0].second.number, C::PARKED_X);
    EXPECT_EQ(then[2].target, C::Action::Target::PLAYBACK);
    EXPECT_EQ(then[3].kind, C::Action::Kind::END_LIST);
    EXPECT_EQ(then[3].value, 2);
    EXPECT_EQ(then[5].kind, C::Action::Kind::RETYPE);
    EXPECT_EQ(then[5].retype.palette, 3);
    const auto& inner = list[1].body[0].otherwise.at(0).test.at(0);
    EXPECT_EQ(inner.kind, C::Test::Kind::ANY);
    EXPECT_EQ(inner.children.at(0).kind, C::Test::Kind::FLAG_NUMBER);
    EXPECT_EQ(inner.children.at(0).low, 0x9D);
    EXPECT_EQ(inner.children.at(0).bits, 3);
    EXPECT_EQ(inner.children.at(1).children.at(0).kind, C::Test::Kind::PAD);
    EXPECT_EQ(list[2].key, R::Entry::Key::TREE_WARP_CLEARING);
    EXPECT_EQ(list[2].tree_warp, (R::TreeWarp{ 0x1D, 0x127, 15 }));
    EXPECT_EQ(*list[3].lua, "entity(0):hide()\n");
    EXPECT_EQ(list[5].raw->bytes, (std::vector<uint8_t>{ 0x4E, 0x75, 0x60, 0x00 }));
    EXPECT_EQ(list[5].raw->reason, "the nearest, A, differs");
    EXPECT_EQ(list[6].key, R::Entry::Key::NONE);
    // Each round-trips through its canonical text
    const std::string text = R::ToYaml(list, Plain());
    EXPECT_EQ(R::FromYaml(text, Rooms()), list) << text;
    // An empty list
    EXPECT_TRUE(R::FromYaml("room_actions: []\n", Rooms()).empty());
    EXPECT_EQ(R::ToYaml({}, Plain()), "room_actions: []\n");
}

TEST(RoomActionsYaml, ReaderRefuses)
{
    const std::vector<std::pair<std::string, std::string>> cases = {
        { "room_actions:\n  - room: Room001\n    colour: 3\n    do: [{hide: [0]}]\n", "unknown key colour" },
        { "room_actions:\n  - room: Room001\n    original_room: Room002\n    do: [{hide: [0]}]\n", "one of room, original_room" },
        { "room_actions:\n  - do: [{hide: [0]}]\n", "has no room" },
        { "room_actions:\n  - room: Room9999\n    do: [{hide: [0]}]\n", "isn't a room" },
        { "room_actions:\n  - room: Room001\n", "one of do, if, lua and raw" },
        { "room_actions:\n  - room: Room001\n    do: [{hide: [0]}]\n    lua: x\n", "one of do, if, lua and raw" },
        { "room_actions:\n  - room: Room001\n    then: [{hide: [0]}]\n    do: [{hide: [0]}]\n", "then or else without if" },
        { "room_actions:\n  - tree_warp_clearing: {music: 0x1D, flag: 0x127, scan: 15}\n    continue: true\n", "no body and no continue" },
        { "room_actions:\n  - tree_warp_clearing: {music: 0x1D, flag: 0x127}\n", "has no scan" },
        { "room_actions:\n  - tree_warp_clearing: {music: 0x100, flag: 0x127, scan: 15}\n", "outside a music track" },
        { One("    continue: true\n    raw: {bytes: \"4E75\"}\n"), "where the chain goes on" },
        { One("    raw: {bytes: \"4E7\"}\n"), "whole bytes" },
        { One("    raw: {reason: x}\n"), "one of bytes" },
        { One("    do: [{hide: [0x10000]}]\n"), "outside a slot" },
        { One("    do: [{end_list: 0x10000}]\n"), "outside a slot" },
        { One("    do: [{set: {entity: {slot: 1, cell: [0x80, 3]}}}]\n"), "end of the list" },
        { One("    do: [{set: {entity: {slot: 1, cell: [0x7F, 3]}}}]\n"), "parked" },
        { One("    do: [{set: {entity: {slot: 1, cell: [3, 0x100]}}}]\n"), "a byte" },
        { One("    do: [{set: {entity: {slot: 1, parked: xy}}}]\n"), "parks X alone" },
        { One("    do: [{set: {entity: {slot: 1, z: player.z}}}]\n"), "not a reference" },
        { One("    do: [{set: {entity: {slot: 1, health: 3}}}]\n"), "can't be written" },
        { One("    do: [{set: {player: {walk_backwards: true}}}]\n"), "not player" },
        { One("    do: [{set: {self: {gravity: true}}}]\n"), "not self" },
        { One("    do: [{sound: 3}]\n"), "no sound" },
        { One("    if: {self: {x: 3}}\n    then: [{hide: [0]}]\n"), "no self" },
        { One("    if: {memory: {a: 3}}\n    then: [{hide: [0]}]\n"), "no memory" },
        { One("    if: {entity: {slot: 0, floor: 3}}\n    then: [{hide: [0]}]\n"), "isn't set until the room's entities are placed" },
        { One("    if: {entity: {slot: 0, hitbox_z_end_low: 3}}\n    then: [{hide: [0]}]\n"), "placed" },
        { One("    if: {entities: {any: {ground_type: 3}}}\n    then: [{hide: [0]}]\n"), "placed" },
        { One("    if: {player: {x: entity(1).on_floor}}\n    then: [{hide: [0]}]\n"), "placed" },
        { One("    if: {flag_number: {low: 0x1FFF, bits: 2, value: 1}}\n    then: [{hide: [0]}]\n"), "past" },
        { One("    if: {flag_number: {low: 3, bits: 3, value: 8}}\n    then: [{hide: [0]}]\n"), "outside" },
        { One("    if: {pad: {port: 3, state: 0}}\n    then: [{hide: [0]}]\n"), "controller port" },
        { One("    if: {pad: {port: 1, state: 0xE0}}\n    then: [{hide: [0]}]\n"), "must be 2" },
        { One("    do: [{retype: {slots: [1], type: 1, graphic: 2, palette: 4, height: 1, rotation_and_size: 0}}]\n"), "palette" },
        { One("    do: [{retype: {slots: [1], type: 1, graphic: 2, height: 1, rotation_and_size: 0}}]\n"), "has no palette" },
        { One("    lua: \"  \"\n"), "is empty" },
        { "room_actions: 3\n", "must be a list" },
        { "rooms: []\n", "unknown key rooms" },
    };
    for (const auto& [text, part] : cases)
    {
        const std::string why = Refusal(text);
        EXPECT_TRUE(Contains(why, part)) << text << "\n-> " << why;
        EXPECT_TRUE(why.empty() || Contains(why, "Test.yaml")) << why;
    }
}

// A condition refuses what is a room action's alone
TEST(RoomActionsYaml, ConditionsRefuseTheRoomActionsVocabulary)
{
    const std::vector<std::pair<std::string, std::string>> cases = {
        { "Index: 1\nName: X\nTest:\n  flag_number: {low: 3, bits: 2, value: 1}\n", "room action's test" },
        { "Index: 1\nName: X\nTest:\n  pad: {port: 2, state: 0}\n", "room action's test" },
        { "Index: 1\nName: X\nTest:\n  entity: {slot: 1, hidden: true}\n", "read only in room actions" },
        { "Index: 1\nName: X\nTest:\n  player: {x: entity(1).behaviour_word}\n", "read only in room actions" },
        { "Index: 1\nName: X\nTest:\n  player: {x: 3}\nThen:\n  - end_list: 2\n", "room action's" },
        { "Index: 1\nName: X\nTest:\n  player: {x: 3}\nThen:\n  - retype: {slots: [1], type: 1, graphic: 2, palette: 3, height: 1, rotation_and_size: 0}\n", "room action's" },
        { "Index: 1\nName: X\nTest:\n  player: {x: 3}\nThen:\n  - set: {playback: {word: 0}}\n", "only by a room action" },
        { "Index: 1\nName: X\nTest:\n  player: {x: 3}\nThen:\n  - set: {entity: {slot: 1, z: 3}}\n", "only by a room action" },
        { "Index: 1\nName: X\nTest:\n  player: {x: 3}\nThen:\n  - set: {self: {hidden: false}}\n", "only by a room action" },
    };
    for (const auto& [text, part] : cases)
    {
        const std::string why = ConditionRefusal(text);
        EXPECT_TRUE(Contains(why, part)) << text << "\n-> " << why;
    }
    // A condition's own writes are still true / false
    const auto c = C::FromYaml("Index: 1\nName: X\nTest:\n  player: {x: 3}\nThen:\n  - set: {self: {gravity: false, not_solid: true}}\n");
    ASSERT_EQ(c.cases.at(0).actions.at(0).fields.size(), 2u);
    EXPECT_EQ(c.cases.at(0).actions.at(0).fields[1].second, C::Operand::Number(1));
}

TEST(RoomActionsYaml, ValidateRemapAndDescribe)
{
    const auto list = R::FromYaml(One("    do: [{set_flag: 0x200}]\n") +
                                  "  - tree_warp_clearing: {music: 0x1D, flag: 0x127, scan: 15}\n"
                                  "  - original_room: Room002\n    do: [{hide: [0]}]\n", Rooms());
    R::Limits limits;
    limits.flag_count = 0x200;
    limits.room_count = 840;
    try
    {
        R::Validate(list, limits);
        ADD_FAILURE() << "flag 0x200 passed";
    }
    catch (const std::exception& e)
    {
        EXPECT_TRUE(Contains(e.what(), "entry 0 (room Room001)")) << e.what();
        EXPECT_TRUE(Contains(e.what(), "0x200")) << e.what();
    }
    limits.flag_count = 0x201;
    EXPECT_NO_THROW(R::Validate(list, limits));
    limits.room_count = 2;
    EXPECT_THROW(R::Validate(list, limits), std::runtime_error);
    // Room 1 moves to 5 and room 2 is deleted: its entry goes
    const auto moved = R::RemapRooms(list, [](int64_t room) -> std::optional<int64_t> {
        if (room == 2) return std::nullopt;
        return room == 1 ? 5 : room;
    });
    ASSERT_EQ(moved.size(), 2u);
    EXPECT_EQ(moved[0].room, 5);
    EXPECT_EQ(moved[1].key, R::Entry::Key::TREE_WARP_CLEARING);
    EXPECT_EQ(R::Describe(list, 2, Rooms()), "entry 2 (original_room Room002)");
}

// ---------------------------------------------------------------------------------------------
// The six releases' code

namespace {

class RoomActionRoms : public ::testing::Test
{
protected:
    void SetUp() override
    {
        Labels::InitDefaults();
        if (g_rom_paths.empty())
        {
            GTEST_SKIP() << "No ROMs: pass them on the command line, or set LANDSTALKER_BEHAVIOUR_ROMS";
        }
    }
};

// Without comments: the text liblandstalker writes with plain names
std::string Plain(const R::RoomActionList& list)
{
    return R::ToYaml(list, Plain());
}

std::string GoldenPlain()
{
    return Plain(R::FromYaml(Golden(), Rooms()));
}

Rom Patched(const Rom& rom, const std::vector<std::pair<uint32_t, std::vector<uint8_t>>>& patches)
{
    Rom out(rom);
    for (const auto& [address, bytes] : patches)
    {
        out.write_array(bytes, address);
    }
    return out;
}

std::string EncodeRefusal(const Rom& rom, const R::RoomActionList& list)
{
    try
    {
        R::EncodeRom(rom, list);
    }
    catch (const std::exception& e)
    {
        return e.what();
    }
    return "";
}

// The entry for room (the first)
R::Entry& For(R::RoomActionList& list, int64_t room)
{
    for (auto& e : list)
    {
        if ((e.key == R::Entry::Key::ROOM || e.key == R::Entry::Key::ORIGINAL_ROOM) && e.room == room)
        {
            return e;
        }
    }
    throw std::runtime_error("no entry for room " + std::to_string(room));
}

} // namespace

TEST_F(RoomActionRoms, EachReleaseReadsTheGoldenFile)
{
    for (const auto& path : g_rom_paths)
    {
        SCOPED_TRACE(path);
        const Rom rom{ path };
        R::RomCode code;
        const auto list = R::ReadRom(rom, &code);
        EXPECT_EQ(Plain(list), GoldenPlain());
        ASSERT_EQ(code.entries.size(), 36u);
        for (const auto& e : code.entries)
        {
            EXPECT_FALSE(e.shape.empty());
        }
        // The tree-warp clearing's scan of RoomData's list
        ASSERT_TRUE(code.big_tree_count);
        EXPECT_EQ(*code.big_tree_count, 10);
        EXPECT_EQ(R::RomBigTreeCount(rom), 10);
        ASSERT_TRUE(code.big_tree_list);
        EXPECT_EQ(*code.big_tree_list, rom.get_section(RomLabels::Rooms::BIG_TREE_LOCATIONS_SECTION).begin);
        // Unchanged: nothing to write
        EXPECT_TRUE(R::EncodeRom(rom, list).empty());
        if (const char* out = std::getenv("ROOM_ACTIONS_WRITE_GOLDEN"))
        {
            // Rewrites the golden file (to review): the canonical text with the default names
            std::ofstream(out, std::ios::binary) << "# The room actions every release's code holds (DoCustomRoomActions), as\n"
                "# rooms/room_actions.yaml holds them: reviewed against customroomactions1.asm and 2\n"
                << R::ToYaml(list, R::Names::Default(Rooms()));
        }
        std::cout << "[          ] " << path << ": " << list.size() << " room actions, chain at " << std::hex << code.chain << std::dec << "\n";
    }
}

TEST_F(RoomActionRoms, ValueEditsRoundTrip)
{
    const Rom rom{ g_rom_paths.front() };
    auto list = R::ReadRom(rom);
    // Values in several shapes: a guard's room, flags, slots, cells, a facing, the playback word,
    // the tree-warp clearing's music and flag
    For(list, 28).body[0].test[0].set = { 0x20 };
    For(list, 28).room = 29;
    for (auto& e : list)
    {
        if (e.key == R::Entry::Key::TREE_WARP_CLEARING)
        {
            e.tree_warp.flag = 0x128;
            e.tree_warp.music = 0x1E;
        }
    }
    For(list, 751).body[0].test[0].playback[0].comparison.operands = { C::Operand::Number(0xFD) };
    For(list, 709).body[0].then[0].fields[0].second = C::Operand::Cell(0x20, 0x21);
    For(list, 593).body[0].then[2].otherwise[1].fields[1].second = C::Operand::Number(0); // SW: NE
    // A guard's key: room: to original_room: (g_CurrentRoom to g_OriginalRoom), and back
    For(list, 709).key = R::Entry::Key::ORIGINAL_ROOM;
    For(list, 630).key = R::Entry::Key::ROOM;
    const auto patches = R::EncodeRom(rom, list);
    EXPECT_FALSE(patches.empty());
    const Rom out = Patched(rom, patches);
    EXPECT_EQ(Plain(R::ReadRom(out)), Plain(list));
    // Only the values' bytes change: never RoomData's big-tree list, its address or count
    const auto section = rom.get_section(RomLabels::Rooms::BIG_TREE_LOCATIONS_SECTION);
    const uint32_t lea = rom.get_address(RomLabels::Rooms::BIG_TREE_LOCATIONS);
    for (const auto& [address, bytes] : patches)
    {
        const uint32_t end = address + static_cast<uint32_t>(bytes.size());
        EXPECT_TRUE(end <= section.begin || address >= section.end) << std::hex << address;
        EXPECT_TRUE(end <= lea || address >= lea + 8) << std::hex << address;
        EXPECT_LE(bytes.size(), 6u);
    }
    // And back
    EXPECT_TRUE(R::EncodeRom(out, list).empty());
    EXPECT_EQ(Plain(R::ReadRom(Patched(out, R::EncodeRom(out, R::ReadRom(rom))))), Plain(R::ReadRom(rom)));
}

TEST_F(RoomActionRoms, StructuralEditsAndBrokenTiesAreRefused)
{
    const Rom rom{ g_rom_paths.front() };
    const auto stock = R::ReadRom(rom);
    const std::vector<std::pair<std::function<void(R::RoomActionList&)>, std::string>> cases = {
        { [](R::RoomActionList& l) { l.pop_back(); }, "entries" },
        { [](R::RoomActionList& l) { std::swap(l[1], l[2]); }, "entry 1" },
        { [](R::RoomActionList& l) { l[1].lua = "x()\n"; l[1].body.clear(); }, "Lua" },
        { [](R::RoomActionList& l) { For(l, 426).body[0].then[0].slots.push_back(3); }, "entry 1 (room Room426)" },
        { [](R::RoomActionList& l) { For(l, 426).body[0].then[0].slots[0] = 15; }, "past the game's 15" },
        // #8: the flag is bit 7 of its byte (tst.b; bpl); the first path's NW is ORed
        { [](R::RoomActionList& l) { For(l, 593).body[0].test[0].set = { 6 }; }, "8n + 7" },
        { [](R::RoomActionList& l) { For(l, 593).body[0].then[2].then[1].fields[1].second = C::Operand::Number(1); }, "must be NW" },
        // #13: all eight flags of one byte; its two end_lists are one block
        { [](R::RoomActionList& l) { For(l, 647).body[0].test[0].set.pop_back(); }, "eight flags" },
        { [](R::RoomActionList& l) { For(l, 647).body[0].otherwise[0].value = 2; }, "must stay equal" },
        // #16: the hide's slot is the move's
        { [](R::RoomActionList& l) { For(l, 44).body[0].then[0].slots[0] = 1; }, "must stay equal" },
        // #17: behaviour_word is cleared (clr.w); the player's facing is NE (andi.b #$C0; bne)
        { [](R::RoomActionList& l) { For(l, 644).body[0].then[0].fields[1].second = C::Operand::Number(1); }, "Room644" },
        { [](R::RoomActionList& l) { For(l, 644).body[0].test[0].children[1].fields[1].comparison.operands = { C::Operand::Number(1) }; }, "Room644" },
        // #20: {min: n} in one byte
        { [](R::RoomActionList& l) { For(l, 694).body[0].test[0].low = 0x9F; }, "one byte" },
        // #21: the front list's first slot is 0 ((a0), no displacement)
        { [](R::RoomActionList& l) { For(l, 661).body[0].otherwise[0].then[0].slots[0] = 4; }, "Room661" },
        // #27: palette 3 (ori.b #$60)
        { [](R::RoomActionList& l) { For(l, 665).body[0].then[0].retype.palette = 2; }, "must be 3" },
        // #34: the word is cleared
        { [](R::RoomActionList& l) { For(l, 751).body[0].then[0].playback[0].second = 1; }, "must be 0" },
        // The tree-warp clearing scans 15 slots at most
        { [](R::RoomActionList& l) { for (auto& e : l) if (e.key == R::Entry::Key::TREE_WARP_CLEARING) e.tree_warp.scan = 16; }, "15 slots" },
    };
    for (const auto& [edit, part] : cases)
    {
        auto list = stock;
        edit(list);
        const std::string why = EncodeRefusal(rom, list);
        EXPECT_TRUE(Contains(why, part)) << part << "\n-> " << why;
    }
}

// The chain is found by CheckFlags' call of it, which must be the ROM's only such code: a ROM that
// holds it twice is refused, saying so
TEST_F(RoomActionRoms, TheChainsCallMustBeUnique)
{
    const Rom rom{ g_rom_paths.front() };
    const uint8_t want[] = { 0x4B, 0xF9, 0x00, 0xFF, 0x54, 0x80, 0x61 };
    const auto all = rom.read_array<uint8_t>(0, static_cast<uint32_t>(rom.size()));
    std::optional<uint32_t> call;
    for (uint32_t i = 0; i + 10 <= all.size(); i += 2)
    {
        if (std::equal(std::begin(want), std::end(want), all.begin() + i) && all[i + 8] == 0x61 && all[i + 9] == 0x00)
        {
            ASSERT_FALSE(call) << "CheckFlags' call twice in a stock ROM";
            call = i;
        }
    }
    ASSERT_TRUE(call);
    EXPECT_NO_THROW(R::ReadRom(rom));
    // The same ten bytes again near the ROM's end
    const std::vector<uint8_t> copy(all.begin() + *call, all.begin() + *call + 10);
    const Rom twice = Patched(rom, { { static_cast<uint32_t>(rom.size() - 0x20), copy } });
    try
    {
        R::ReadRom(twice);
        ADD_FAILURE() << "a ROM holding CheckFlags' call twice was read";
    }
    catch (const std::exception& e)
    {
        EXPECT_TRUE(Contains(e.what(), "2 times")) << e.what();
    }
}

// The archive's file through ScriptData, and the ROM injection with RoomData's
TEST_F(RoomActionRoms, ScriptDataWritesValueEdits)
{
    const Rom rom{ g_rom_paths.front() };
    ScriptData sd(rom);
    ASSERT_TRUE(sd.GetRoomActionList()) << sd.GetRoomActionListError();
    EXPECT_EQ(sd.GetBigTreeCount(), 10);
    EXPECT_EQ(Plain(*sd.GetRoomActionList()), GoldenPlain());
    EXPECT_FALSE(sd.HasBeenModified());
    std::string text = sd.GetRoomActionsYaml(Plain());
    const auto at = text.find("[0x1F, 0x23]");
    ASSERT_NE(at, std::string::npos);
    text.replace(at, 12, "[0x1E, 0x22]");
    std::string error;
    ASSERT_TRUE(sd.ApplyRoomActionsYaml(text, Rooms(), &error)) << error;
    EXPECT_TRUE(sd.HasBeenModified());
    sd.RefreshPendingWrites(rom);
    Rom out(rom);
    std::size_t writes = 0;
    for (const auto& [name, bytes] : sd.GetPendingWrites())
    {
        if (name.compare(0, 12, "RoomActions@") == 0)
        {
            ++writes;
        }
    }
    EXPECT_EQ(writes, 1u);
    sd.InjectIntoRom(out);
    EXPECT_EQ(Plain(R::ReadRom(out)), Plain(R::FromYaml(text, Rooms())));
    // A refused edit stays out
    EXPECT_FALSE(sd.ApplyRoomActionsYaml("room_actions:\n  - room: Room001\n    colour: 3\n", Rooms(), &error));
    EXPECT_TRUE(Contains(error, "colour")) << error;
    // A structural edit: refused as the ROM's code is written
    auto structural = *sd.GetRoomActionList();
    structural.pop_back();
    ASSERT_TRUE(sd.SetRoomActionList(structural));
    EXPECT_THROW(sd.RefreshPendingWrites(rom), std::runtime_error);
}

// The tree-warp clearing scans the big-tree list with its own count, which a ROM's code keeps:
// RoomData refuses another number of big-tree rooms as it writes the ROM
TEST_F(RoomActionRoms, RomInjectionRefusesAnotherBigTreeCount)
{
    for (const auto& path : g_rom_paths)
    {
        SCOPED_TRACE(path);
        const Rom rom{ path };
        RoomData rd(rom);
        ASSERT_EQ(rd.GetTreeCount(), 10u);
        // Another room, same count: written
        uint16_t tree = 0;
        while (!rd.IsTree(tree)) ++tree;
        rd.SetTree(tree, false);
        rd.SetTree(1, true);
        EXPECT_NO_THROW(rd.RefreshPendingWrites(rom));
        // One more: refused, naming has_warp_tree
        rd.SetTree(2, true);
        try
        {
            rd.RefreshPendingWrites(rom);
            ADD_FAILURE() << "11 big-tree rooms were written";
        }
        catch (const std::exception& e)
        {
            EXPECT_TRUE(Contains(e.what(), "has_warp_tree")) << e.what();
            EXPECT_TRUE(Contains(e.what(), "scans 10")) << e.what();
        }
    }
}

// ---------------------------------------------------------------------------------------------
// The disassembly's text

namespace {

struct Disassembly
{
    std::filesystem::path main;
    R::AsmFiles files;
    std::map<std::string, std::string> defines;
};

std::string ReadFile(const std::filesystem::path& path)
{
    return ReadText(path);
}

// The disassembly's room action files and defines (through ScriptData, which reads them)
Disassembly Load(const std::string& path)
{
    Disassembly d;
    d.main = path;
    const auto dir = std::filesystem::path(path).parent_path();
    d.files.first = ReadFile(dir / RomLabels::Script::ROOM_ACTIONS1_FILE);
    d.files.second = ReadFile(dir / RomLabels::Script::ROOM_ACTIONS2_FILE);
    d.defines = AsmFile::LoadDefines(path, dir, RomLabels::DEFINES_SECTION);
    return d;
}

std::vector<std::string> Lines(const std::string& text)
{
    std::vector<std::string> out;
    std::istringstream ss(text);
    std::string line;
    while (std::getline(ss, line))
    {
        out.push_back(line);
    }
    return out;
}

// The lines of each entry's text: from its guard's labels (or the chain's head) to its body's
// end, keyed by the entry's guard line
std::map<std::string, std::vector<std::string>> EntryTexts(const R::AsmFiles& files)
{
    std::map<std::string, std::vector<std::string>> out;
    std::vector<std::string> all = Lines(files.first);
    all.push_back("{gap}");
    for (const auto& l : Lines(files.second))
    {
        all.push_back(l);
    }
    std::string key;
    std::vector<std::string> current;
    for (const auto& l : all)
    {
        const bool guard = l.find("cmpi.w\t#ROOM_") != std::string::npos || l.find("(g_BGM).l") != std::string::npos;
        if (guard)
        {
            // The labels just before the guard are its entry's
            std::vector<std::string> labels;
            while (!current.empty() && !current.back().empty() && current.back().back() == ':' &&
                   current.back().find_first_of(" \t") == std::string::npos)
            {
                labels.insert(labels.begin(), current.back());
                current.pop_back();
            }
            if (!key.empty())
            {
                out[key] = current;
            }
            key = l;
            current = labels;
        }
        current.push_back(l);
    }
    out[key] = current;
    return out;
}

} // namespace

class RoomActionDisassembly : public ::testing::Test
{
protected:
    void SetUp() override
    {
        Labels::InitDefaults();
        if (g_asm_paths.empty())
        {
            GTEST_SKIP() << "No disassembly: pass its main .asm file on the command line";
        }
    }
};

TEST_F(RoomActionDisassembly, ReadsAsTheRom)
{
    for (const auto& path : g_asm_paths)
    {
        SCOPED_TRACE(path);
        ScriptData sd{ std::filesystem::path(path) };
        ASSERT_TRUE(sd.GetRoomActionList()) << sd.GetRoomActionListError();
        EXPECT_EQ(Plain(*sd.GetRoomActionList()), GoldenPlain());
        EXPECT_EQ(sd.GetBigTreeCount(), 10);
        const auto d = Load(path);
        const auto actions = sd.GetRoomActions();
        ASSERT_TRUE(actions && actions->IsValid());
        ASSERT_FALSE(actions->GetBranches().empty());
        EXPECT_EQ(actions->GetBranches().front().key, RoomActionTable::KeyType::ORIGINAL_ROOM);
        EXPECT_EQ(actions->GetBranches().front().value, 630);
        RoomActionTable round_trip;
        ASSERT_TRUE(round_trip.Parse(actions->EmitFile1(), actions->EmitFile2(), d.defines));
        ASSERT_EQ(round_trip.GetBranches().size(), actions->GetBranches().size());
        for (std::size_t i = 0; i < actions->GetBranches().size(); ++i)
        {
            EXPECT_EQ(round_trip.GetBranches()[i].key, actions->GetBranches()[i].key);
            EXPECT_EQ(round_trip.GetBranches()[i].value, actions->GetBranches()[i].value);
            EXPECT_EQ(round_trip.GetBranches()[i].cond_reg, actions->GetBranches()[i].cond_reg);
        }
        std::optional<int64_t> count;
        EXPECT_EQ(R::ReadAsm(d.files, d.defines, &count), *sd.GetRoomActionList());
        EXPECT_EQ(count, 10);
        // Unchanged: the same text
        EXPECT_EQ(R::WriteAsm(d.files, *sd.GetRoomActionList(), d.defines), d.files);
        EXPECT_EQ(R::WriteAsm(d.files, *sd.GetRoomActionList(), d.defines, 10), d.files);
    }
}

TEST_F(RoomActionDisassembly, ValueEditsAreWrittenInPlace)
{
    const auto d = Load(g_asm_paths.front());
    auto list = R::ReadAsm(d.files, d.defines);
    For(list, 709).body[0].then[0].fields[0].second = C::Operand::Cell(0x20, 0x21);
    For(list, 709).body[0].test[0].set = { 0x15 };
    For(list, 28).room = 29;
    const auto written = R::WriteAsm(d.files, list, d.defines, 11);
    EXPECT_EQ(R::ReadAsm(written, d.defines), list);
    std::optional<int64_t> count;
    R::ReadAsm(written, d.defines, &count);
    EXPECT_EQ(count, 11);
    // The changed lines alone: the cell, the flag, the room, the count
    const auto before = Lines(d.files.first + d.files.second);
    const auto after = Lines(written.first + written.second);
    ASSERT_EQ(before.size(), after.size());
    std::vector<std::string> changed;
    for (std::size_t i = 0; i < before.size(); ++i)
    {
        if (before[i] != after[i])
        {
            changed.push_back(after[i]);
        }
    }
    ASSERT_EQ(changed.size(), 4u);
    EXPECT_TRUE(Contains(changed[0], "#ROOM_SWAMP_SHRINE_BOSS_ENTRANCE") || Contains(changed[0], "#$1D")) << changed[0];
    EXPECT_TRUE(Contains(changed[1], "TestFlag\tFLAG_SWAMP_SHRINE_FARA_RESCUED")) << changed[1];
    EXPECT_TRUE(Contains(changed[2], "move.w\t#$2021,d1")) << changed[2];
    EXPECT_TRUE(Contains(changed[3], "move.w\t#10,d7")) << changed[3];
}

// An entry moved: every other entry keeps its text (its bne retargeted only where the entry after it
// changed); the moved entry keeps its body
TEST_F(RoomActionDisassembly, MovedEntryKeepsTheOthersText)
{
    const auto d = Load(g_asm_paths.front());
    auto list = R::ReadAsm(d.files, d.defines);
    // Room183 (5) goes after Room60 (15)
    const R::Entry moved = list[5];
    list.erase(list.begin() + 5);
    list.insert(list.begin() + 15, moved);
    const auto written = R::WriteAsm(d.files, list, d.defines);
    EXPECT_EQ(R::ReadAsm(written, d.defines), list);
    const auto before = EntryTexts(d.files);
    const auto after = EntryTexts(written);
    ASSERT_EQ(before.size(), after.size());
    std::size_t same = 0;
    std::size_t retargeted = 0;
    for (const auto& [guard, lines] : before)
    {
        ASSERT_EQ(after.count(guard), 1u) << guard;
        const auto& now = after.at(guard);
        if (now == lines)
        {
            ++same;
            continue;
        }
        // Only the bne (the guard's next line) may differ
        ASSERT_EQ(now.size(), lines.size()) << guard;
        const std::size_t bne = static_cast<std::size_t>(std::find(lines.cbegin(), lines.cend(), guard) - lines.cbegin()) + 1;
        for (std::size_t i = 0; i < lines.size(); ++i)
        {
            if (i != bne)
            {
                EXPECT_EQ(now[i], lines[i]) << guard;
            }
        }
        ++retargeted;
    }
    // Room183's own bne, and the guards before its old and new places
    EXPECT_EQ(retargeted, 3u);
    EXPECT_EQ(same + retargeted, before.size());
}

TEST_F(RoomActionDisassembly, NewEntriesAndRefusals)
{
    const auto d = Load(g_asm_paths.front());
    const auto stock = R::ReadAsm(d.files, d.defines);
    // A new entry of a known shape: written with the preferred template (the absolute writes)
    auto list = stock;
    list.insert(list.begin() + 3, R::FromYaml("room_actions:\n  - room: Room100\n    if: {flags: {set: [0x20]}}\n    then:\n"
        "      - set: {entity: {slot: 3, hidden: false}}\n", Rooms()).front());
    list.push_back(R::FromYaml("room_actions:\n  - original_room: Room101\n    if: {flags: {set: [0x21]}}\n    then:\n"
        "      - set: {entity: {slot: 2, cell: [0x10, 0x11], z: 0}}\n", Rooms()).front());
    const auto written = R::WriteAsm(d.files, list, d.defines);
    EXPECT_EQ(R::ReadAsm(written, d.defines), list);
    EXPECT_TRUE(Contains(written.first, "\tbra.w\tEndCustomRoomAction\n\n_Next_2:\n\t\tcmpi.w\t#$64,(g_CurrentRoom).l\n\t\tbne.w\t_Next2\n"
        "\t\tTestFlag\tFLAG_THIEVES_JOB_ACCEPTED\n\t\tbeq.w\t_Done\n\t\tbclr\t#SF_HIDDEN,(Sprite4_StateFlags).l\n\t\tbra.w\t_Done\n\n_Next2:\n"))
        << written.first;
    EXPECT_TRUE(Contains(written.second, "(g_OriginalRoom).l")) << written.second;
    // Refused, naming the entry
    const std::vector<std::pair<std::function<void(R::RoomActionList&)>, std::string>> cases = {
        { [](R::RoomActionList& l) { l[1].lua = "x()\n"; l[1].body.clear(); }, "entry 1 (room Room426) is written in Lua" },
        { [](R::RoomActionList& l) { l[2].raw = R::Raw{ std::vector<uint8_t>{ 0x4E, 0x75 }, std::nullopt, "" }; l[2].body.clear(); },
          "disassemble it first" },
        { [](R::RoomActionList& l) { l[2].body[0].then.push_back(l[2].body[0].then[0]); }, "no template gives" },
        { [](R::RoomActionList& l) { l.erase(std::find_if(l.begin(), l.end(), [](const R::Entry& e) {
              return e.key == R::Entry::Key::TREE_WARP_CLEARING; })); }, "one tree_warp_clearing" },
    };
    for (const auto& [edit, part] : cases)
    {
        auto edited = stock;
        edit(edited);
        std::string why;
        try
        {
            R::WriteAsm(d.files, edited, d.defines);
        }
        catch (const std::exception& e)
        {
            why = e.what();
        }
        EXPECT_TRUE(Contains(why, part)) << part << "\n-> " << why;
    }
}

// ScriptData saves into a copy's folder: the files unchanged when the list is, spliced when it changes,
// and the text table follows
TEST_F(RoomActionDisassembly, ScriptDataSaves)
{
    const auto temp = std::filesystem::temp_directory_path() /
        ("room_actions_save_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const auto d = Load(g_asm_paths.front());
    ScriptData sd{ std::filesystem::path(g_asm_paths.front()) };
    ASSERT_TRUE(sd.GetRoomActionList()) << sd.GetRoomActionListError();
    EXPECT_NO_THROW(sd.Save(temp / "same"));
    EXPECT_EQ(ReadFile(temp / "same" / RomLabels::Script::ROOM_ACTIONS1_FILE), d.files.first);
    EXPECT_EQ(ReadFile(temp / "same" / RomLabels::Script::ROOM_ACTIONS2_FILE), d.files.second);
    auto list = *sd.GetRoomActionList();
    For(list, 709).body[0].then[0].fields[0].second = C::Operand::Cell(0x20, 0x21);
    ASSERT_TRUE(sd.SetRoomActionList(list));
    EXPECT_TRUE(sd.HasBeenModified());
    EXPECT_NO_THROW(sd.Save(temp / "edited"));
    const R::AsmFiles saved{ ReadFile(temp / "edited" / RomLabels::Script::ROOM_ACTIONS1_FILE),
                             ReadFile(temp / "edited" / RomLabels::Script::ROOM_ACTIONS2_FILE) };
    EXPECT_EQ(R::ReadAsm(saved, d.defines), list);
    EXPECT_TRUE(Contains(saved.first, "#$2021,d1"));
    EXPECT_FALSE(sd.HasBeenModified());
    // A list no template writes: refused before the files are written
    const auto written = list;
    list.front().lua = "x()\n";
    list.front().body.clear();
    ASSERT_TRUE(sd.SetRoomActionList(list));
    EXPECT_THROW(sd.Save(temp / "lua"), std::runtime_error);
    EXPECT_FALSE(std::filesystem::exists(temp / "lua"));
    // Changed both as data and as text (the text table, RoomActionTable): refused, naming both,
    // before any file is written
    list = written;
    For(list, 709).body[0].then[0].fields[0].second = C::Operand::Cell(0x21, 0x22);
    ASSERT_TRUE(sd.SetRoomActionList(list));
    ASSERT_TRUE(sd.GetRoomActions());
    ASSERT_TRUE(sd.GetRoomActions()->AddRoomBranch(100));
    try
    {
        sd.Save(temp / "both");
        ADD_FAILURE() << "a list and a text table both changed were saved";
    }
    catch (const std::exception& e)
    {
        EXPECT_TRUE(Contains(e.what(), "both as data")) << e.what();
    }
    EXPECT_FALSE(std::filesystem::exists(temp / "both"));
    std::filesystem::remove_all(temp);
}

int main(int argc, char** argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    std::vector<std::string> paths;
    for (int i = 1; i < argc; ++i)
    {
        paths.emplace_back(argv[i]);
    }
    if (paths.empty())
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
                    paths.push_back(item);
                }
            }
        }
        else if (const char* rom = std::getenv("LANDSTALKER_ROM_PATH"))
        {
            paths.emplace_back(rom);
        }
    }
    for (const auto& p : paths)
    {
        (std::filesystem::path(p).extension() == ".asm" ? g_asm_paths : g_rom_paths).push_back(p);
    }
    return RUN_ALL_TESTS();
}
