#include <gtest/gtest.h>

#include <landstalker/behaviours/Behaviours.h>
#include <landstalker/behaviours/BehaviourYamlConverter.h>
#include <landstalker/main/AsmUtils.h>
#include <landstalker/main/Rom.h>
#include <landstalker/main/RomLabels.h>
#include <landstalker/misc/Labels.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <filesystem>
#include <numeric>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

// Behaviour script tests. The ROM round trip runs on every ROM named on the command line
// (behaviours_tests us.bin eur.bin ...) or in LANDSTALKER_BEHAVIOUR_ROMS (paths separated
// by the OS path-list separator), else on LANDSTALKER_ROM_PATH; it is skipped without one.

using namespace Landstalker;
using Cmd = Behaviours::Command;
using CT = Behaviours::CommandType;
using PT = Behaviours::ParamType;

namespace {

std::vector<std::string> g_rom_paths;

// A complete set (the game has exactly 1024 scripts): script 0 is cmds, the rest are empty.
Behaviours::ScriptMap One(std::vector<Cmd> cmds)
{
    Behaviours::ScriptMap all;
    for (int i = 0; i < Behaviours::MAX_SCRIPTS; ++i)
    {
        all[i] = { Behaviours::GetScriptName(i), {} };
    }
    all[0].second = std::move(cmds);
    return all;
}

std::vector<uint8_t> PackOne(std::vector<Cmd> cmds)
{
    return Behaviours::Pack(One(std::move(cmds))).second;
}

// A full offsets table: the given lengths first, then empty scripts.
std::vector<uint8_t> Offsets(std::vector<uint8_t> first)
{
    first.resize(static_cast<std::size_t>(Behaviours::MAX_SCRIPTS), 0);
    return first;
}

std::vector<Cmd> UnpackOne(const std::vector<uint8_t>& bytes)
{
    return Behaviours::Unpack(Offsets({ static_cast<uint8_t>(bytes.size()) }), bytes).at(0).second;
}

std::string EmptyDoc(int id, const std::string& name)
{
    return "Index: " + std::to_string(id) + "\nName: " + name + "\nScript: []\n";
}

// One YAML document per script 0-1023, each empty, named N<id>.
std::vector<std::string> AllEmptyDocs()
{
    std::vector<std::string> docs;
    for (int i = 0; i < Behaviours::MAX_SCRIPTS; ++i)
    {
        docs.push_back(EmptyDoc(i, "N" + std::to_string(i)));
    }
    return docs;
}

std::vector<uint8_t> YamlToBytes(const std::string& yaml)
{
    return PackOne(BehaviourYamlConverter::FromYaml(yaml));
}

Cmd Make(CT type, std::vector<Behaviours::ParameterValue> values)
{
    const auto& def = Behaviours::GetCommand(type);
    Cmd cmd{ type, {} };
    for (std::size_t i = 0; i < def.params.size(); ++i)
    {
        cmd.params.emplace_back(def.params[i].first, values.at(i), def.params[i].second);
    }
    return cmd;
}

// The exception message of f(), or "" if it did not throw.
template <typename F>
std::string ErrorOf(F f)
{
    try
    {
        f();
    }
    catch (const std::exception& e)
    {
        return e.what();
    }
    return "";
}

#define EXPECT_REFUSED(expr, fragment)                                                     \
    do                                                                                     \
    {                                                                                      \
        const std::string msg_ = ErrorOf([&]() { (void)(expr); });                         \
        EXPECT_NE(msg_, "") << #expr << " was accepted";                                   \
        EXPECT_NE(msg_.find(fragment), std::string::npos) << "message: " << msg_;          \
    } while (0)

std::string Script(const std::string& body)
{
    return "Script:\n" + body;
}

} // namespace

// ---------------------------------------------------------------------------------------------
// Command table: names, layouts and units against the asm handlers.

TEST(BehaviourCommands, TableCoversTheDispatchTable)
{
    EXPECT_EQ(Behaviours::COMMAND_COUNT, 0x68);
    for (int i = 0; i < Behaviours::COMMAND_COUNT; ++i)
    {
        const auto& def = Behaviours::GetCommandById(i);
        EXPECT_EQ(static_cast<int>(def.id), i);
        EXPECT_EQ(&Behaviours::GetCommandByName(def.name), &def) << def.name;
    }
    EXPECT_REFUSED(Behaviours::GetCommandById(0x68), "Unknown behaviour command");
    EXPECT_REFUSED(Behaviours::GetCommandById(-1), "Unknown behaviour command");
}

TEST(BehaviourCommands, NamesFollowTheHandlers)
{
    // spritebehaviourjumptable.asm
    EXPECT_EQ(Behaviours::GetCommandById(0x12).name, "GoToInstruction");
    EXPECT_EQ(Behaviours::GetCommandById(0x1F).name, "SetSpeed1");
    EXPECT_EQ(Behaviours::GetCommandById(0x20).name, "SetSpeed2");
    EXPECT_EQ(Behaviours::GetCommandById(0x21).name, "SetSpeed4");
    EXPECT_EQ(Behaviours::GetCommandById(0x22).name, "SetSpeed8");
    EXPECT_EQ(Behaviours::GetCommandById(0x3F).name, "MoveUpUntilCollision");
    EXPECT_EQ(Behaviours::GetCommandById(0x53).name, "DisableWalkBackwards");
    EXPECT_EQ(Behaviours::GetCommandById(0x54).name, "EnableWalkBackwards");
    EXPECT_EQ(Behaviours::GetCommandById(0x2F).name, "ThrownShopItem");
    EXPECT_EQ(Behaviours::GetCommandById(0x32).name, "PutDownShopItem");
    EXPECT_EQ(Behaviours::GetCommandById(0x67).name, "ProjectileLevel");
}

TEST(BehaviourCommands, OldNamesAndAliasesAreRefused)
{
    for (const char* old : { "Null", "GotoInstruction", "GotoCommand", "TurnCWNoUpdate", "TurnCCWImmedate",
                             "MoveToXYPosImmedite", "SlowSpeed", "NormalSpeed", "FastSpeed", "XFastSpeed",
                             "NudgeUp", "RemoveSprite", "UnknownB10", "Unknown5A", "EnableBackwardsMovement",
                             "LoadSpecialAI", "SetObjectSpeed", "ResetToInitialPos", "StartCutscene" })
    {
        SCOPED_TRACE(old);
        EXPECT_REFUSED(Behaviours::GetCommandByName(old), "Unknown behaviour command");
    }
}

TEST(BehaviourCommands, IdenticalMeaningsHaveIdenticalParameters)
{
    const std::vector<std::pair<std::string, PT>> steps{ { "Steps", PT::UINT8 } };
    const std::vector<std::pair<std::string, PT>> ticks{ { "Ticks", PT::UINT8 } };
    for (CT c : { CT::MOVE_RELATIVE, CT::MOVE_NO_CLIP, CT::MOVE_UP_RELATIVE, CT::MOVE_DOWN_RELATIVE })
    {
        EXPECT_EQ(Behaviours::GetCommand(c).params, steps) << Behaviours::GetCommand(c).name;
    }
    for (CT c : { CT::PAUSE, CT::MOVE_TIMED, CT::MOVE_UP_TIMED, CT::MOVE_DOWN_TIMED, CT::FOLLOW_PLAYER_JUMP,
                  CT::FOLLOW_PLAYER_NO_JUMP, CT::FLEE_PLAYER, CT::PROJECTILE_HIT_ENEMIES, CT::PROJECTILE_MOVE,
                  CT::PROJECTILE_DIAG_LEFT, CT::PROJECTILE_DIAG_RIGHT })
    {
        EXPECT_EQ(Behaviours::GetCommand(c).params, ticks) << Behaviours::GetCommand(c).name;
    }
    // $2F/$32 share $10/$16's handlers (spritebehaviourjumptable.asm).
    EXPECT_EQ(Behaviours::GetCommand(CT::THROWN_OBJECT).params, Behaviours::GetCommand(CT::THROWN_SHOP_ITEM).params);
    EXPECT_EQ(Behaviours::GetCommand(CT::PUT_DOWN_OBJECT).params, Behaviours::GetCommand(CT::PUT_DOWN_SHOP_ITEM).params);
    EXPECT_TRUE(Behaviours::GetCommand(CT::LOOT).params.empty());
    for (CT c : { CT::MOVE_UP_ABSOLUTE, CT::MOVE_DOWN_ABSOLUTE, CT::MOVE_TO_Z_POS_IMM })
    {
        EXPECT_EQ(Behaviours::GetCommand(c).params, (std::vector<std::pair<std::string, PT>>{ { "Z", PT::COORDINATE } }));
    }
}

// Record sizes from each handler's LoadNextCmd / ProcessNextCmdImmediately_N.
TEST(BehaviourCommands, RecordSizes)
{
    const std::map<int, int> sizes{ { 0x00, 2 }, { 0x01, 2 }, { 0x02, 1 }, { 0x08, 1 }, { 0x10, 2 }, { 0x11, 2 },
        { 0x12, 2 }, { 0x16, 2 }, { 0x2A, 3 }, { 0x2D, 1 }, { 0x2E, 1 }, { 0x2F, 2 }, { 0x30, 2 }, { 0x32, 2 },
        { 0x41, 3 }, { 0x47, 2 }, { 0x48, 3 }, { 0x4B, 3 }, { 0x4C, 2 }, { 0x4F, 2 }, { 0x50, 2 }, { 0x57, 2 },
        { 0x59, 3 }, { 0x5B, 5 }, { 0x5C, 1 }, { 0x5D, 2 }, { 0x5E, 1 }, { 0x64, 2 }, { 0x67, 1 } };
    for (const auto& [id, size] : sizes)
    {
        std::vector<uint8_t> bytes(static_cast<std::size_t>(size), 0);
        bytes[0] = static_cast<uint8_t>(id);
        if (id == 0x12) bytes[1] = 0;      // goto itself
        if (id == 0x57) bytes[1] = 1;      // tile swap trigger 0
        const auto cmds = UnpackOne(bytes);
        ASSERT_EQ(cmds.size(), 1u) << std::hex << id;
        EXPECT_EQ(PackOne(cmds), bytes) << std::hex << id;
    }
}

// ---------------------------------------------------------------------------------------------
// Units and scales.

TEST(BehaviourUnits, SetTargetPositionIsInCells)
{
    // Script 216 (all releases): 5B 01 30 01 50 = CentreX/CentreY $130,$150 (EB_MoveToTargetPosition).
    const auto cmds = UnpackOne({ 0x5B, 0x01, 0x30, 0x01, 0x50 });
    ASSERT_EQ(cmds.size(), 1u);
    EXPECT_EQ(std::get<double>(std::get<1>(cmds[0].params[0])), 19.0);
    EXPECT_EQ(std::get<double>(std::get<1>(cmds[0].params[1])), 21.0);
    EXPECT_EQ(BehaviourYamlConverter::ToYaml(cmds),
        "Script:\n- SetTargetPosition:            # <Command #1>\n    X:              19\n    Y:              21\n");
    // Exact sixteenths, in and out of YAML.
    for (int px = 0; px <= 0xFFFF; px += 7)
    {
        const std::vector<uint8_t> bytes{ 0x5B, static_cast<uint8_t>(px >> 8), static_cast<uint8_t>(px), 0x00, 0x01 };
        const auto yaml = BehaviourYamlConverter::ToYaml(UnpackOne(bytes));
        ASSERT_EQ(YamlToBytes(yaml), bytes) << yaml;
    }
    EXPECT_EQ(YamlToBytes(Script("- SetTargetPosition:\n    X: 16.0625\n    Y: 4095.9375\n")),
        (std::vector<uint8_t>{ 0x5B, 0x01, 0x01, 0xFF, 0xFF }));
}

TEST(BehaviourUnits, MoveToXYPosImmediateIsInWholeCells)
{
    // EB_MoveToXYPosImmediate stores the bytes into the X/Y cell bytes (script 163: 4B 20 24).
    const auto cmds = UnpackOne({ 0x4B, 0x20, 0x24 });
    EXPECT_EQ(std::get<int>(std::get<1>(cmds[0].params[0])), 32);
    EXPECT_EQ(std::get<int>(std::get<1>(cmds[0].params[1])), 36);
    EXPECT_EQ(YamlToBytes(Script("- MoveToXYPosImmediate:\n    X: 32\n    Y: 36\n")), (std::vector<uint8_t>{ 0x4B, 0x20, 0x24 }));
    EXPECT_REFUSED(YamlToBytes(Script("- MoveToXYPosImmediate:\n    X: 2\n    Y: 2.25\n")), "not an integer");
}

TEST(BehaviourUnits, StepsAndTicksAreCounts)
{
    for (uint8_t cmd : std::initializer_list<uint8_t>{ 0x11, 0x4F, 0x30, 0x31, 0x01, 0x3A, 0x3B })
    {
        const auto cmds = UnpackOne({ cmd, 0x10 });
        EXPECT_EQ(std::get<int>(std::get<1>(cmds[0].params[0])), 16) << +cmd;
    }
    EXPECT_EQ(YamlToBytes(Script("- MoveRelative:\n    Steps: 20\n")), (std::vector<uint8_t>{ 0x11, 20 }));
    EXPECT_REFUSED(YamlToBytes(Script("- MoveRelative:\n    Steps: 0.1\n")), "not an integer");
    EXPECT_REFUSED(YamlToBytes(Script("- MoveRelative:\n    Steps: 256\n")), "out of range");
}

TEST(BehaviourUnits, ZIsInLevels)
{
    EXPECT_EQ(std::get<double>(std::get<1>(UnpackOne({ 0x3C, 0x28 })[0].params[0])), 2.5);
    EXPECT_EQ(YamlToBytes(Script("- MoveToZPosImmediate:\n    Z: 15.9375\n")), (std::vector<uint8_t>{ 0x4C, 0xFF }));
    EXPECT_REFUSED(YamlToBytes(Script("- MoveToZPosImmediate:\n    Z: 16\n")), "out of range");
    EXPECT_REFUSED(YamlToBytes(Script("- MoveToZPosImmediate:\n    Z: 0.1\n")), "1/16ths");
}

TEST(BehaviourUnits, GotoTargetsAreCommandNumbers)
{
    // Offsets are relative to the goto's own byte (EB_GoToInstruction).
    const auto back = UnpackOne({ 0x00, 0x01, 0x13, 0x12, 0xFD });
    EXPECT_EQ(std::get<int>(std::get<1>(back[2].params[0])), 1);
    EXPECT_EQ(PackOne(back), (std::vector<uint8_t>{ 0x00, 0x01, 0x13, 0x12, 0xFD }));
    // Forward gotos are packed too.
    EXPECT_EQ(YamlToBytes(Script("- GoToInstruction:\n    Command: 3\n- Pause:\n    Ticks: 1\n- Pause:\n    Ticks: 2\n")),
        (std::vector<uint8_t>{ 0x12, 0x04, 0x00, 0x01, 0x00, 0x02 }));
    // A goto to itself.
    EXPECT_EQ(std::get<int>(std::get<1>(UnpackOne({ 0x12, 0x00 })[0].params[0])), 1);
}

TEST(BehaviourUnits, LookupsMatchTheirTables)
{
    EXPECT_EQ(std::get<int>(std::get<1>(UnpackOne({ 0x64, 0x05 })[0].params[0])), 261);
    EXPECT_EQ(std::get<int>(std::get<1>(UnpackOne({ 0x41, 0x05, 0x03 })[0].params[0])), 43);
    // TriggerTileSwap byte N fires the room tile swap whose trigger is N - 1.
    EXPECT_EQ(std::get<int>(std::get<1>(UnpackOne({ 0x57, 0x01 })[0].params[0])), 0);
    EXPECT_EQ(YamlToBytes(Script("- TriggerTileSwap:\n    Trigger: 31\n")), (std::vector<uint8_t>{ 0x57, 0x20 }));
    EXPECT_EQ(YamlToBytes(Script("- PrintText:\n    String: 4660\n")), (std::vector<uint8_t>{ 0x59, 0x12, 0x34 }));
    EXPECT_EQ(YamlToBytes(Script("- SetFlag:\n    Flag: 2047\n")), (std::vector<uint8_t>{ 0x41, 0xFF, 0x07 }));
}

// ---------------------------------------------------------------------------------------------
// Unpack: bad data is refused.

TEST(BehaviourUnpack, GotoIntoARecordOrOutOfTheScriptIsRefused)
{
    EXPECT_REFUSED(UnpackOne({ 0x00, 0x05, 0x12, 0xFF }), "not the start of a command");
    EXPECT_REFUSED(UnpackOne({ 0x00, 0x05, 0x12, 0x10 }), "not the start of a command");
    EXPECT_REFUSED(UnpackOne({ 0x12, 0xFE }), "not the start of a command");
    EXPECT_REFUSED(UnpackOne({ 0x00, 0x05, 0x12, 0x02 }), "not the start of a command");   // the script's end
}

TEST(BehaviourUnpack, TruncatedRecordIsRefused)
{
    EXPECT_REFUSED(Behaviours::Unpack(Offsets({ 2, 1 }), { 0x00, 0x05, 0x01 }), "Behaviour001 byte 0: MoveTimed needs 2 bytes");
    EXPECT_REFUSED(UnpackOne({ 0x59, 0x01 }), "PrintText needs 3 bytes");
    EXPECT_REFUSED(UnpackOne({ 0x5B, 0x01, 0x30, 0x01 }), "SetTargetPosition needs 5 bytes");
}

TEST(BehaviourUnpack, UnknownCommandIsRefused)
{
    EXPECT_REFUSED(UnpackOne({ 0x68 }), "unknown command $68");
    EXPECT_REFUSED(UnpackOne({ 0x00, 0x00, 0xFF }), "Behaviour000 byte 2: unknown command $FF");
}

TEST(BehaviourUnpack, TableBoundsAreChecked)
{
    EXPECT_REFUSED(Behaviours::Unpack(Offsets({ 4 }), { 0x00, 0x01 }), "runs past the end");
    // The game has exactly 1024 scripts (LoadSpriteBehaviour sums lengths without a bound).
    EXPECT_REFUSED(Behaviours::Unpack(std::vector<uint8_t>(1025, 0), {}), "has 1025 entries; the game has exactly 1024");
    EXPECT_REFUSED(Behaviours::Unpack(std::vector<uint8_t>(1023, 0), {}), "has 1023 entries");
    EXPECT_REFUSED(Behaviours::Unpack({}, {}), "has 0 entries");
    // Bytes after the last script are unused section space.
    EXPECT_EQ(Behaviours::Unpack(Offsets({ 2 }), { 0x00, 0x05, 0xAA }).size(), 1024u);
}

TEST(BehaviourUnpack, ValuesOutsideTheirEncodingAreRefused)
{
    EXPECT_REFUSED(UnpackOne({ 0x41, 0x05, 0x08 }), "a flag bit is 0-7");
    EXPECT_REFUSED(UnpackOne({ 0x50, 0x04 }), "out of range 0-3");
    // A sprite slot is any byte: an entity by its place in the room's list (only SpriteData's write
    // back into the game takes 0-14 alone)
    EXPECT_EQ(std::get<int>(std::get<1>(UnpackOne({ 0x47, 0xFF }).at(0).params.at(0))), 255);
    EXPECT_REFUSED(UnpackOne({ 0x34, 0x80 }), "out of range 0-127");
    EXPECT_REFUSED(UnpackOne({ 0x57, 0x00 }), "tile swap trigger");
    EXPECT_REFUSED(UnpackOne({ 0x57, 0x21 }), "tile swap trigger");
}

TEST(BehaviourUnpack, FullLengthScriptIsExact)
{
    // 250 bytes of pauses then a 5-byte record ending at byte 254 (the old reader wrapped its
    // index at 256 and read past the record).
    std::vector<uint8_t> bytes;
    for (int i = 0; i < 125; ++i)
    {
        bytes.push_back(0x00);
        bytes.push_back(static_cast<uint8_t>(i + 1));
    }
    bytes.insert(bytes.end(), { 0x5B, 0xFF, 0xFF, 0x12, 0x34 });
    ASSERT_EQ(bytes.size(), 255u);
    const auto cmds = UnpackOne(bytes);
    ASSERT_EQ(cmds.size(), 126u);
    EXPECT_EQ(std::get<double>(std::get<1>(cmds.back().params[0])), 0xFFFF / 16.0);
    EXPECT_EQ(std::get<double>(std::get<1>(cmds.back().params[1])), 0x1234 / 16.0);
    EXPECT_EQ(PackOne(cmds), bytes);
}

// ---------------------------------------------------------------------------------------------
// Pack and the YAML reader: bad input is refused, edge values are exact.

TEST(BehaviourPack, RangesAreChecked)
{
    EXPECT_EQ(YamlToBytes(Script("- Pause:\n    Ticks: 255\n")), (std::vector<uint8_t>{ 0x00, 0xFF }));
    EXPECT_REFUSED(YamlToBytes(Script("- Pause:\n    Ticks: 300\n")), "Pause: Ticks 300 is out of range 0-255");
    EXPECT_REFUSED(YamlToBytes(Script("- Pause:\n    Ticks: -1\n")), "out of range");
    EXPECT_REFUSED(YamlToBytes(Script("- SetFlag:\n    Flag: 99999\n")), "out of range 0-2047");
    EXPECT_REFUSED(YamlToBytes(Script("- StartHiCutscene:\n    Cutscene: 255\n")), "out of range 256-511");
    EXPECT_REFUSED(YamlToBytes(Script("- RotatePlayer:\n    Direction: 4\n")), "out of range 0-3");
    EXPECT_EQ(YamlToBytes(Script("- SetEntitySpeed:\n    Slot: 15\n    Speed: 1\n")), (std::vector<uint8_t>{ 0x48, 0x0F, 0x01 }));
    EXPECT_REFUSED(YamlToBytes(Script("- SetEntitySpeed:\n    Slot: 256\n    Speed: 1\n")), "out of range 0-255");
    EXPECT_REFUSED(YamlToBytes(Script("- TriggerTileSwap:\n    Trigger: 32\n")), "out of range 0-31");
    EXPECT_REFUSED(YamlToBytes(Script("- PlaybackInput:\n    InputScript: 128\n")), "out of range 0-127");
    // Bounds are shown exactly (not 4095.94).
    EXPECT_REFUSED(YamlToBytes(Script("- SetTargetPosition:\n    X: 4096\n    Y: 0\n")), "X 4096 is out of range 0-4095.9375");
    EXPECT_REFUSED(YamlToBytes(Script("- MoveUpAbsolute:\n    Z: 16\n")), "Z 16 is out of range 0-15.9375");
    EXPECT_REFUSED(YamlToBytes(Script("- SetTargetPosition:\n    X: -0.0625\n    Y: 0\n")), "out of range");
    EXPECT_REFUSED(YamlToBytes(Script("- SetTargetPosition:\n    X: 19.03\n    Y: 0\n")), "1/16ths");
    EXPECT_REFUSED(YamlToBytes(Script("- SetTargetPosition:\n    X: .nan\n    Y: 0\n")), "is not a number");
    EXPECT_REFUSED(YamlToBytes(Script("- Pause:\n    Ticks: 99999999999\n")), "99999999999 is out of range");
}

TEST(BehaviourPack, DirectlyBuiltCommandsAreValidated)
{
    // Values the editor or engine might build without going through YAML.
    EXPECT_REFUSED(PackOne({ Make(CT::PAUSE, { 300 }) }), "Behaviour000 command #1: Pause: Ticks 300 is out of range");
    EXPECT_REFUSED(PackOne({ Make(CT::MOVE_RELATIVE, { 1.0 }) }), "expected an integer");
    EXPECT_REFUSED(PackOne({ Make(CT::MOVE_TO_Z_POS_IMM, { 1 }) }), "expected a number of cells");
    EXPECT_REFUSED(PackOne({ Cmd{ CT::PAUSE, {} } }), "Pause: expected 1 parameter(s) (Ticks), got 0");
    Cmd renamed = Make(CT::PAUSE, { 3 });
    std::get<0>(renamed.params[0]) = "Unknown";
    EXPECT_REFUSED(PackOne({ renamed }), "is named \"Unknown\"");
    EXPECT_REFUSED(PackOne({ Cmd{ static_cast<CT>(0x68), {} } }), "Unknown behaviour command");
}

TEST(BehaviourPack, GotoTargetsAreChecked)
{
    int id = 0;
    std::string name;
    EXPECT_REFUSED(BehaviourYamlConverter::FromYaml("Index: 3\nName: x\n" + Script("- Pause:\n    Ticks: 1\n- GoToInstruction:\n    Command: 9\n"), id, name),
        "Behaviour003 #2: GoToInstruction: Command 9 is out of range");
    EXPECT_REFUSED(BehaviourYamlConverter::ToYaml(3, "x", { Make(CT::GOTO_INSTRUCTION, { 2 }) }), "Behaviour003 #1: GoToInstruction: Command 2 is out of range");
    // A fragment (one command of a longer script, as the editor moves them) keeps its target.
    const std::vector<Cmd> fragment{ Make(CT::GOTO_INSTRUCTION, { 5 }) };
    EXPECT_EQ(BehaviourYamlConverter::FromYaml(BehaviourYamlConverter::ToYaml(fragment)), fragment);
    EXPECT_REFUSED(BehaviourYamlConverter::FromYaml(Script("- GoToInstruction:\n    Command: 0\n")), "out of range");
    EXPECT_REFUSED(PackOne(fragment), "out of range");
    EXPECT_REFUSED(PackOne({ Make(CT::GOTO_INSTRUCTION, { 0 }) }), "out of range");
    EXPECT_REFUSED(PackOne({ Make(CT::PAUSE, { 1 }), Make(CT::GOTO_INSTRUCTION, { 3 }) }), "out of range");
    // A goto reaches -128 to +127 bytes.
    std::vector<Cmd> far{ Make(CT::GOTO_INSTRUCTION, { 44 }) };
    for (int i = 0; i < 50; ++i)
    {
        far.push_back(Make(CT::MOVE_RANDOM_TIME, { 1, 1 }));
    }
    std::get<1>(far[0].params[0]) = 43;   // byte 2 + 3 * 41 = 125
    EXPECT_EQ(PackOne(far)[1], 125);
    std::get<1>(far[0].params[0]) = 44;   // byte 128
    EXPECT_REFUSED(PackOne(far), "a goto reaches -128 to +127 bytes");
}

TEST(BehaviourPack, ScriptAndTableSizesAreChecked)
{
    std::vector<Cmd> cmds(85, Make(CT::MOVE_RANDOM_TIME, { 1, 2 }));
    EXPECT_EQ(PackOne(cmds).size(), 255u);
    cmds.push_back(Make(CT::JUMP, {}));
    EXPECT_REFUSED(PackOne(cmds), "Behaviour000 is 256 bytes; a script can be at most 255");

    // Exactly 1024 scripts: fewer would send room entity and engine (BHVS_*) ids past the
    // offsets table.
    Behaviours::ScriptMap many = One({});
    EXPECT_EQ(Behaviours::Pack(many).first.size(), 1024u);
    many[1024] = { "Behaviour1024", {} };
    EXPECT_REFUSED(Behaviours::Pack(many), "id 1024 is extra");
    many.erase(1024);
    many.erase(1023);
    EXPECT_REFUSED(Behaviours::Pack(many), "must be exactly ids 0-1023");
    EXPECT_REFUSED(Behaviours::Pack(many), "id 1023 is missing");
    EXPECT_REFUSED(Behaviours::Pack({}), "id 0 is missing");
    many = One({});
    many.erase(318);   // BHVS_ENEMY_HITSTUN
    many[-1] = { "x", {} };
    EXPECT_REFUSED(Behaviours::Pack(many), "id 318 is missing");
}

TEST(BehaviourPack, IdsAndNamesAreChecked)
{
    Behaviours::ScriptMap gap = One({});
    gap.erase(1);
    EXPECT_REFUSED(Behaviours::Pack(gap), "id 1 is missing");
    Behaviours::ScriptMap misnamed = One({});
    misnamed[0].first = "behaviour0";
    EXPECT_REFUSED(Behaviours::Pack(misnamed), "its name must be Behaviour000");
}

TEST(BehaviourPack, InputScriptsMustExist)
{
    // PlaybackInput skips InputScript $80 terminators with no bound.
    const auto scripts = One({ Make(CT::PAUSE, { 1 }), Make(CT::PLAYBACK_INPUT, { 2 }) });
    EXPECT_NO_THROW(Behaviours::ValidateInputScripts(scripts, 3));
    EXPECT_REFUSED(Behaviours::ValidateInputScripts(scripts, 2),
        "Behaviour000 command #2: PlaybackInput: InputScript 2 does not exist (the input playback table has 2 sequence(s), 0-1)");
    EXPECT_REFUSED(Behaviours::ValidateInputScripts(scripts, 0), "has no sequences");
}

TEST(BehaviourYaml, StrictStructure)
{
    EXPECT_REFUSED(BehaviourYamlConverter::FromYaml(Script("- Pause:\n    Foo: 3\n")), "Pause has no parameter \"Foo\"");
    EXPECT_REFUSED(BehaviourYamlConverter::FromYaml(Script("- Pause:\n    Ticks: 3\n    Ticks2: 4\n")), "no parameter \"Ticks2\"");
    EXPECT_REFUSED(BehaviourYamlConverter::FromYaml(Script("- SetEntitySpeed:\n    Slot: 3\n")), "missing parameter Speed");
    EXPECT_REFUSED(BehaviourYamlConverter::FromYaml(Script("- Pause:\n    Ticks: 3\n  Junk: 1\n")), "#1: a command must be");
    EXPECT_REFUSED(BehaviourYamlConverter::FromYaml(Script("- Pause\n")), "Pause needs parameters: Ticks");
    EXPECT_REFUSED(BehaviourYamlConverter::FromYaml(Script("- TurnCW: {}\n")), "takes no parameters");
    EXPECT_REFUSED(BehaviourYamlConverter::FromYaml(Script("- TurnCW:\n")), "takes no parameters");
    EXPECT_REFUSED(BehaviourYamlConverter::FromYaml(Script("- Null\n")), "a command must be");
    EXPECT_REFUSED(BehaviourYamlConverter::FromYaml(Script("- TurnCWNoUpdate\n")), "Unknown behaviour command");
    EXPECT_REFUSED(BehaviourYamlConverter::FromYaml("- Pause:\n    Ticks: 1\n"), "must be a map");
    EXPECT_REFUSED(BehaviourYamlConverter::FromYaml("Script:\n"), "Script must be a list");
    EXPECT_REFUSED(BehaviourYamlConverter::FromYaml("Script: []\nExtra: 1\n"), "unknown key \"Extra\"");
    EXPECT_REFUSED(BehaviourYamlConverter::FromYaml("Script: [\n"), "does not parse");
    int id = 0;
    std::string name;
    EXPECT_REFUSED(BehaviourYamlConverter::FromYaml("Index: 1024\nName: \"x\"\nScript: []\n", id, name), "Index 1024 must be an integer 0-1023");
    EXPECT_REFUSED(BehaviourYamlConverter::FromYaml("Index: x\nName: \"x\"\nScript: []\n", id, name), "is not an integer");
    EXPECT_REFUSED(BehaviourYamlConverter::FromYaml("Index: 1\nScript: []\n", id, name), "missing key \"Name\"");
    EXPECT_REFUSED(BehaviourYamlConverter::FromYaml("Index: 1\nName:\nScript: []\n", id, name), "Name must be a string");
    EXPECT_REFUSED(BehaviourYamlConverter::FromYaml("Index: 1\nName: x\nScript: [Pause]\n", id, name), "Behaviour001 #1: Pause needs parameters");
}

TEST(BehaviourYaml, EngineStateCommandsMatchTheirHandlers)
{
    EXPECT_EQ(YamlToBytes(Script("- ThrownObject:\n    ThrowPhase: 23\n- ThrownShopItem:\n    ThrowPhase: 0\n"
                                 "- PutDownObject:\n    PutDownPhase: 255\n- PutDownShopItem:\n    PutDownPhase: 0\n- Loot\n")),
        (std::vector<uint8_t>{ 0x10, 23, 0x2F, 0, 0x16, 0xFF, 0x32, 0, 0x2D }));
}

TEST(BehaviourYaml, NamesAndEmptyScriptsRoundTrip)
{
    for (const std::string& name : { std::string("a: b # c"), std::string("null"), std::string(""), std::string("\"quoted\" \\ 'x'"),
                                     std::string("- [x]"), std::string("caf\xC3\xA9"), std::string("Behaviour007"), std::string("a\n---\nb") })
    {
        const auto yaml = BehaviourYamlConverter::ToYaml(7, name, {});
        int id = -1;
        std::string back;
        EXPECT_TRUE(BehaviourYamlConverter::FromYaml(yaml, id, back).empty());
        EXPECT_EQ(id, 7);
        EXPECT_EQ(back, name) << yaml;
        EXPECT_NE(yaml.find("Script: []\n"), std::string::npos);
    }
}

TEST(BehaviourYaml, AllFromYamlRefusesRepeatedAndMissingIndexes)
{
    std::map<int, std::string> names;
    auto docs = AllEmptyDocs();
    docs.push_back(EmptyDoc(0, "B"));
    EXPECT_REFUSED(BehaviourYamlConverter::AllFromYaml(docs, names), "Index 0 appears in more than one document (\"N0\" and \"B\")");
    docs = AllEmptyDocs();
    docs.erase(docs.begin() + 1);
    EXPECT_REFUSED(BehaviourYamlConverter::AllFromYaml(docs, names), "Index 1 is missing (the game has exactly 1024 scripts");
    EXPECT_REFUSED(BehaviourYamlConverter::AllFromYaml({}, names), "Index 0 is missing");
    docs = AllEmptyDocs();
    std::swap(docs[0], docs[1]);
    const auto ok = BehaviourYamlConverter::AllFromYaml(docs, names);
    EXPECT_EQ(ok.size(), 1024u);
    EXPECT_EQ(ok.at(1).first, "Behaviour001");
    EXPECT_EQ(names.at(1), "N1");
    EXPECT_NO_THROW(Behaviours::Pack(ok));
}

TEST(BehaviourNames, CanonicalAndDisplayNames)
{
    EXPECT_EQ(Behaviours::GetScriptName(0), "Behaviour000");
    EXPECT_EQ(Behaviours::GetScriptName(216), "Behaviour216");
    EXPECT_EQ(Behaviours::GetScriptName(1023), "Behaviour1023");
    EXPECT_REFUSED(Behaviours::GetScriptName(1024), "out of range");
    Labels::InitDefaults();
    EXPECT_EQ(Behaviours::GetDisplayName(5), L"Behaviour005");
    ASSERT_TRUE(Labels::Update(Labels::C_BEHAVIOURS, 5, L"Chase"));
    EXPECT_EQ(Behaviours::GetDisplayName(5), L"Chase");
    EXPECT_EQ(BehaviourYamlConverter::AllToYaml(One({ Make(CT::DESPAWN_ENTITY, {}) }))[0],
        "Index: 0\nName: \"Behaviour000\"\nScript:\n- DespawnEntity                 # <Command #1>\n");
    Labels::InitDefaults();
    EXPECT_EQ(Behaviours::Unpack(Offsets({}), {}).at(1).first, "Behaviour001");
}

TEST(BehaviourYaml, NoTrailingWhitespace)
{
    const auto yaml = BehaviourYamlConverter::ToYaml(1, "x", { Make(CT::PAUSE, { 3 }), Make(CT::PLAY_SOUND, { 1 }), Make(CT::TURN_CW, {}) });
    std::istringstream ss(yaml);
    std::string line;
    while (std::getline(ss, line))
    {
        EXPECT_TRUE(line.empty() || line.back() != ' ') << "'" << line << "'";
    }
}

TEST(BehaviourYaml, NumbersArePlainDecimals)
{
    // yaml-cpp's as<int> reads "010" as octal 8 and accepts hex and quoted strings.
    EXPECT_REFUSED(BehaviourYamlConverter::FromYaml(Script("- Pause:\n    Ticks: 010\n")), "\"010\" is not an integer");
    EXPECT_REFUSED(BehaviourYamlConverter::FromYaml(Script("- Pause:\n    Ticks: 0x10\n")), "is not an integer");
    EXPECT_REFUSED(BehaviourYamlConverter::FromYaml(Script("- Pause:\n    Ticks: 1e1\n")), "is not an integer");
    EXPECT_REFUSED(BehaviourYamlConverter::FromYaml(Script("- Pause:\n    Ticks: \"5\"\n")), "must be a plain number, not quoted or tagged");
    EXPECT_REFUSED(BehaviourYamlConverter::FromYaml(Script("- Pause:\n    Ticks: !!str 3\n")), "not quoted or tagged");
    EXPECT_REFUSED(BehaviourYamlConverter::FromYaml(Script("- Pause:\n    Ticks: [3]\n")), "must be a number");
    EXPECT_REFUSED(BehaviourYamlConverter::FromYaml(Script("- SetTargetPosition:\n    X: 010\n    Y: 0\n")), "\"010\" is not a number");
    EXPECT_REFUSED(BehaviourYamlConverter::FromYaml(Script("- SetTargetPosition:\n    X: 0x10\n    Y: 0\n")), "is not a number");
    EXPECT_REFUSED(BehaviourYamlConverter::FromYaml(Script("- SetTargetPosition:\n    X: 1.\n    Y: 0\n")), "is not a number");
    EXPECT_REFUSED(BehaviourYamlConverter::FromYaml(Script("- SetTargetPosition:\n    X: '1'\n    Y: 0\n")), "not quoted");
    int id = 0;
    std::string name;
    EXPECT_REFUSED(BehaviourYamlConverter::FromYaml("Index: 010\nName: a\nScript: []\n", id, name), "\"010\" is not an integer");
    EXPECT_REFUSED(BehaviourYamlConverter::FromYaml("Index: \"3\"\nName: a\nScript: []\n", id, name), "not quoted");
    // Plain decimals, including 0, negatives (refused by range) and fractions.
    EXPECT_EQ(YamlToBytes(Script("- Pause:\n    Ticks: 0\n- SetTargetPosition:\n    X: 0.0625\n    Y: 10\n")),
        (std::vector<uint8_t>{ 0x00, 0x00, 0x5B, 0x00, 0x01, 0x00, 0xA0 }));
    EXPECT_REFUSED(BehaviourYamlConverter::FromYaml(Script("- Pause:\n    Ticks: -3\n")), "Ticks -3 is out of range 0-255");
    // Flow style reads the same.
    EXPECT_EQ(YamlToBytes("Script: [{SetTargetPosition: {X: 19, Y: 21}}, MoveToTargetPosition]\n"),
        (std::vector<uint8_t>{ 0x5B, 0x01, 0x30, 0x01, 0x50, 0x5C }));
}

TEST(BehaviourYaml, NegativeZeroIsZero)
{
    const auto cmds = BehaviourYamlConverter::FromYaml(Script("- SetTargetPosition:\n    X: -0\n    Y: -0.0\n"));
    EXPECT_FALSE(std::signbit(std::get<double>(std::get<1>(cmds[0].params[0]))));
    EXPECT_FALSE(std::signbit(std::get<double>(std::get<1>(cmds[0].params[1]))));
    EXPECT_EQ(BehaviourYamlConverter::ToYaml(cmds), BehaviourYamlConverter::ToYaml(UnpackOne({ 0x5B, 0, 0, 0, 0 })));
    // Built directly, -0.0 is still written as 0.
    const auto yaml = BehaviourYamlConverter::ToYaml({ Make(CT::MOVE_TO_Z_POS_IMM, { -0.0 }) });
    EXPECT_EQ(yaml.find("-0"), std::string::npos) << yaml;
}

TEST(BehaviourYaml, OneDocumentPerScript)
{
    EXPECT_REFUSED(BehaviourYamlConverter::FromYaml("Script: []\n---\nfoo: 1\n"), "exactly one document (one script); it holds 2");
    int id = 0;
    std::string name;
    EXPECT_REFUSED(BehaviourYamlConverter::FromYaml("Index: 0\nName: a\nScript: []\n---\nIndex: 1\nName: b\nScript: []\n", id, name),
        "it holds 2");
    EXPECT_REFUSED(BehaviourYamlConverter::FromYaml(""), "it holds 0");
}

TEST(BehaviourYaml, ErrorsSayWhere)
{
    EXPECT_REFUSED(BehaviourYamlConverter::FromYaml(Script("- Pause:\n    Ticks: 1\n- Foo\n")), "#2: Unknown behaviour command \"Foo\"");
    EXPECT_REFUSED(BehaviourYamlConverter::FromYaml(Script("- Pause:\n    Ticks: 1\n- Foo:\n    X: 1\n")), "#2: Unknown behaviour command \"Foo\"");
    auto docs = AllEmptyDocs();
    docs[1] = "garbage: 1\n";
    std::map<int, std::string> names;
    EXPECT_REFUSED(BehaviourYamlConverter::AllFromYaml(docs, names), "Behaviour YAML document 2 of 1024: Behaviour YAML: unknown key \"garbage\"");
}

TEST(BehaviourYaml, WriterRefusesBadIds)
{
    EXPECT_REFUSED(BehaviourYamlConverter::ToYaml(5000, "x", {}), "Behaviour script id 5000 is out of range 0-1023");
    EXPECT_REFUSED(BehaviourYamlConverter::ToYaml(-1, "x", {}), "Behaviour script id -1 is out of range 0-1023");
}

TEST(BehaviourFallThrough, ScriptsTheGameRunsPastAreFound)
{
    using V = std::vector<Cmd>;
    EXPECT_TRUE(Behaviours::FallsThrough({}));
    // Behaviour142 (US): WaitForFlagSet 8, MoveNoClip 240, MoveNoClip 240.
    EXPECT_TRUE(Behaviours::FallsThrough(V{ Make(CT::WAIT_FOR_FLAG_SET, { 8 }), Make(CT::MOVE_NO_CLIP, { 240 }), Make(CT::MOVE_NO_CLIP, { 240 }) }));
    EXPECT_TRUE(Behaviours::FallsThrough(V{ Make(CT::PAUSE, { 1 }) }));
    EXPECT_TRUE(Behaviours::FallsThrough(V{ Make(CT::REPEAT_BEGIN, { 3 }), Make(CT::JUMP, {}), Make(CT::REPEAT_END, {}) }));
    // Commands whose handler never advances.
    for (CT stop : { CT::RUN_SPECIAL_AI, CT::LOOT, CT::SHOP_ITEM, CT::DESPAWN_ENTITY, CT::PROJECTILE_LEVEL })
    {
        EXPECT_FALSE(Behaviours::FallsThrough(V{ Make(CT::JUMP, {}), Make(stop, {}) })) << Behaviours::GetCommand(stop).name;
    }
    for (CT stop : { CT::THROWN_OBJECT, CT::PUT_DOWN_OBJECT, CT::THROWN_SHOP_ITEM, CT::PUT_DOWN_SHOP_ITEM, CT::SPECIAL_ANIMATION })
    {
        EXPECT_FALSE(Behaviours::FallsThrough(V{ Make(stop, { 0 }) })) << Behaviours::GetCommand(stop).name;
    }
    EXPECT_FALSE(Behaviours::FallsThrough(V{ Make(CT::JUMP, {}), Make(CT::PAUSE, { 0 }) }));
    // Gotos are followed: a loop never reaches the end, a jump past a stop does.
    EXPECT_FALSE(Behaviours::FallsThrough(V{ Make(CT::JUMP, {}), Make(CT::GOTO_INSTRUCTION, { 1 }) }));
    EXPECT_FALSE(Behaviours::FallsThrough(V{ Make(CT::GOTO_INSTRUCTION, { 1 }), Make(CT::JUMP, {}) }));
    EXPECT_TRUE(Behaviours::FallsThrough(V{ Make(CT::GOTO_INSTRUCTION, { 3 }), Make(CT::DESPAWN_ENTITY, {}), Make(CT::JUMP, {}) }));
    // Invalid gotos (mid-edit) don't crash.
    EXPECT_FALSE(Behaviours::FallsThrough(V{ Make(CT::GOTO_INSTRUCTION, { 9 }) }));
    EXPECT_FALSE(Behaviours::FallsThrough(V{ Cmd{ CT::GOTO_INSTRUCTION, {} } }));

    // The YAML marks them; the comment is not read back.
    const auto yaml = BehaviourYamlConverter::ToYaml(142, "x", { Make(CT::MOVE_NO_CLIP, { 240 }) });
    EXPECT_EQ(yaml, "Index: 142\nName: \"x\"\n# No terminating command: after the last one the game runs on into Behaviour143.\n"
                    "Script:\n- MoveNoClip:                   # <Command #1>\n    Steps:          240\n");
    EXPECT_EQ(BehaviourYamlConverter::ToYaml(5, "x", {}), "Index: 5\nName: \"x\"\n# Empty: the game runs Behaviour006 in its place.\nScript: []\n");
    EXPECT_NE(BehaviourYamlConverter::ToYaml(1023, "x", {}).find("runs the bytes after the behaviour table"), std::string::npos);
    int id = 0;
    std::string name;
    EXPECT_EQ(BehaviourYamlConverter::FromYaml(yaml, id, name), (V{ Make(CT::MOVE_NO_CLIP, { 240 }) }));
    // Fragments (no Index) carry no such comment.
    EXPECT_EQ(BehaviourYamlConverter::ToYaml(V{}), "Script: []\n");
}

// ---------------------------------------------------------------------------------------------
// Every release: ROM -> commands -> Pack gives the ROM bytes; commands -> YAML -> commands are
// identical; YAML -> commands -> YAML is identical text.

TEST(BehaviourRom, RoundTripAllReleases)
{
    if (g_rom_paths.empty())
    {
        GTEST_SKIP() << "No ROMs: pass ROM paths on the command line, or set LANDSTALKER_BEHAVIOUR_ROMS or LANDSTALKER_ROM_PATH";
    }
    for (const auto& path : g_rom_paths)
    {
        SCOPED_TRACE(path);
        ASSERT_TRUE(std::filesystem::exists(path)) << path << " does not exist";
        const Rom rom(path);
        const uint32_t ob = Disasm::ReadOffset16(rom, RomLabels::Sprites::SPRITE_BEHAVIOUR_OFFSETS);
        const uint32_t tb = Disasm::ReadOffset16(rom, RomLabels::Sprites::SPRITE_BEHAVIOUR_TABLE);
        const uint32_t te = rom.get_section(RomLabels::Sprites::SPRITE_BEHAVIOUR_SECTION).end;
        const auto offsets = rom.read_array<uint8_t>(ob, tb - ob);
        const auto table = rom.read_array<uint8_t>(tb, te - tb);
        const std::size_t used = std::accumulate(offsets.cbegin(), offsets.cend(), std::size_t{ 0 });

        Behaviours::ScriptMap scripts;
        ASSERT_NO_THROW(scripts = Behaviours::Unpack(offsets, table));
        ASSERT_EQ(scripts.size(), offsets.size());
        EXPECT_EQ(scripts.at(216).first, "Behaviour216");

        const auto packed = Behaviours::Pack(scripts);
        EXPECT_EQ(packed.first, offsets);
        EXPECT_EQ(packed.second, std::vector<uint8_t>(table.cbegin(), table.cbegin() + static_cast<long>(used)));

        Labels::InitDefaults();
        const auto yamls = BehaviourYamlConverter::AllToYaml(scripts);
        std::map<int, std::string> names;
        const auto back = BehaviourYamlConverter::AllFromYaml(yamls, names);
        EXPECT_TRUE(back == scripts);
        for (const auto& [id, name] : names)
        {
            EXPECT_EQ(name, Behaviours::GetScriptName(id));
        }
        EXPECT_EQ(BehaviourYamlConverter::AllToYaml(back), yamls);
        for (const auto& y : yamls)
        {
            int id = -1;
            std::string name;
            // Two statements: the order in which function arguments are evaluated is unspecified.
            const auto cmds = BehaviourYamlConverter::FromYaml(y, id, name);
            ASSERT_EQ(BehaviourYamlConverter::ToYaml(id, name, cmds), y);
        }

        // Scripts the game runs past are marked: 109 empty scripts (110 in JP) and, in every
        // release, 17 without a terminating command, among them 142 -> 143 (used in room 183).
        // Behaviour328 ends in MoveDownUntilCollision, but after Pause 0, so it never gets there.
        int empty = 0;
        int runs_on = 0;
        for (const auto& [id, script] : scripts)
        {
            const auto& y = yamls.at(static_cast<std::size_t>(id));
            const std::string next = id + 1 < 1024 ? Behaviours::GetScriptName(id + 1) : "the bytes after the behaviour table";
            const bool marked_empty = y.find("# Empty: the game runs " + next + " in its place.\n") != std::string::npos;
            const bool marked_runs_on = y.find("# No terminating command: after the last one the game runs on into " + next + ".\n") != std::string::npos;
            EXPECT_EQ(marked_empty, script.second.empty()) << y;
            EXPECT_EQ(marked_runs_on, !script.second.empty() && Behaviours::FallsThrough(script.second)) << y;
            empty += marked_empty;
            runs_on += marked_runs_on;
        }
        EXPECT_EQ(empty, static_cast<int>(std::count(offsets.cbegin(), offsets.cend(), 0)));
        EXPECT_EQ(runs_on, 17);
        EXPECT_FALSE(Behaviours::FallsThrough(scripts.at(328).second));
        EXPECT_TRUE(Behaviours::FallsThrough(scripts.at(142).second));
        EXPECT_NE(yamls.at(142).find("runs on into Behaviour143"), std::string::npos);
        std::cout << "[          ] " << path << ": " << empty << " empty scripts, " << runs_on << " without a terminating command\n";

        // Script 216 walks to its Room676 entity's cell (19, 21).
        const auto& s216 = scripts.at(216).second;
        const auto target = std::find_if(s216.cbegin(), s216.cend(), [](const Cmd& c) { return c.command == CT::SET_TARGET_POSITION; });
        ASSERT_NE(target, s216.cend());
        EXPECT_EQ(std::get<double>(std::get<1>(target->params[0])), 19.0);
        EXPECT_EQ(std::get<double>(std::get<1>(target->params[1])), 21.0);
    }
}

int main(int argc, char** argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    for (int i = 1; i < argc; ++i)
    {
        g_rom_paths.emplace_back(argv[i]);
    }
    if (g_rom_paths.empty())
    {
        if (const char* list = std::getenv("LANDSTALKER_BEHAVIOUR_ROMS"))
        {
#ifdef _WIN32
            const char sep = ';';
#else
            const char sep = ':';
#endif
            std::stringstream ss(list);
            std::string p;
            while (std::getline(ss, p, sep))
            {
                if (!p.empty())
                {
                    g_rom_paths.push_back(p);
                }
            }
        }
        else if (const char* one = std::getenv("LANDSTALKER_ROM_PATH"))
        {
            g_rom_paths.emplace_back(one);
        }
    }
    return RUN_ALL_TESTS();
}
