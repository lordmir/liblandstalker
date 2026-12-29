// The input playback table (InputPlayback.h) and what the game's code plays from it
// (SpriteData::GetInputPlaybackUses): the table's bytes as PlaybackInput and ProcessControlScript
// read them and back, the strict YAML and its round trip, the refusals; and (given ROMs or
// disassemblies: on the command line, or in LANDSTALKER_BEHAVIOUR_ROMS, path-list separated, or
// LANDSTALKER_ROM_PATH; skipped otherwise; an argument ending in .asm is a disassembly's main file)
// each release's table and uses, read from its ROM's bytes and code (or its disassembly's), the
// same in all six; a ROM whose code is patched read as changed or refused, naming the routine; the
// table written back into a copy of the ROM and of the disassembly and read again the same; uses
// that differ from the code's refused by both writers, naming the key and both values.

#include <landstalker/behaviours/InputPlayback.h>
#include <landstalker/main/Rom.h>
#include <landstalker/main/RomLabels.h>
#include <landstalker/main/SpriteData.h>
#include <landstalker/misc/Labels.h>

#include <gtest/gtest.h>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <tuple>
#include <sstream>
#include <string>
#include <vector>

using namespace Landstalker;
namespace IP = Landstalker::InputPlayback;
namespace LS = Landstalker::RomLabels::Sprites;

namespace {

std::vector<std::string> g_paths;

// The message f throws ("" if it doesn't)
template <class F>
std::string Thrown(F f)
{
    try
    {
        f();
    }
    catch (const std::exception& e)
    {
        return e.what();
    }
    return {};
}

IP::Uses StockUses()
{
    IP::Uses u;
    u.doors = {2, 0, 3, 1};
    u.door_warp_timer = 2;
    u.ice = {0x36, 0x37, 0x38, 0x39};
    u.recoil = {7, 5, 6, 4};
    u.death = 8;
    u.enemy_stun = {8, 8};
    u.lock = 9;
    u.rescue_lock = 9;
    return u;
}

// A small table whose uses (all sequence 0, 1 or 2) are given
const std::string SMALL_USES = "uses:\n  doors: {ne: 0, se: 1, sw: 2, nw: 0}\n  door_warp_timer: 2\n  ice: {ne: 0, se: 0, sw: 0, nw: 0}\n"
                               "  recoil: {ne: 0, se: 0, sw: 0, nw: 0}\n  death: 0\n  enemy_stun: {gola: 0, stone_warrior: 0}\n"
                               "  lock: 1\n  rescue_lock: 1\n";

std::string Small(const std::string& sequences)
{
    return "sequences:\n" + sequences + SMALL_USES;
}

const std::string THREE = "  - name: Walk\n    steps: [{buttons: [down, right], frames: 18}, {buttons: [], frames: 3}]\n"
                          "  - steps: [{buttons: [], hold: true}]\n"
                          "  - steps: [{buttons: [up, a], frames: 253}, {buttons: [b, c, left], hold: true}]\n";

} // namespace

TEST(InputPlayback, Bytes)
{
    // Sequence k after the k-th $80; a hold ends one; the round trip is byte for byte
    const std::vector<uint8_t> bytes = {0x0A, 0x12, 0x00, 0x03, 0x80, 0x00, 0xFE, 0x80, 0x41, 0xFD, 0x34, 0xFE, 0x80};
    const auto table = IP::FromBytes(bytes);
    ASSERT_EQ(table.sequences.size(), 3u);
    EXPECT_EQ(table.sequences[0].steps, (std::vector<IP::Step>{{0x0A, 0x12}, {0x00, 0x03}}));
    EXPECT_TRUE(table.sequences[1].steps.at(0).IsHold());
    EXPECT_EQ(table.sequences[2].steps.at(1), (IP::Step{0x34, 0xFE}));
    EXPECT_EQ(IP::ToBytes(table), bytes);
    EXPECT_FALSE(IP::Validate(table, true));
    EXPECT_TRUE(IP::FromBytes({}).sequences.empty());

    // What the game would read otherwise: refused, saying why
    const std::vector<std::pair<std::vector<uint8_t>, std::string>> refused{
        {{0x80}, "is empty"},
        {{0x0A, 0x12, 0x80, 0x80}, "sequence 1 (byte 3) is empty"},
        {{0x0A, 0x80}, "half a step"},
        {{0x0A, 0x12, 0x01}, "after its last $80"},
        {{0x81, 0x12, 0x80}, "hold START"},
        {{0x0A, 0x12, 0x90, 0x05, 0x80}, "would end the sequence before its $80"},
        {{0x0A, 0x00, 0x80}, "timer is $00"},
        {{0x0A, 0xFF, 0x80}, "timer is $FF"},
        {{0x00, 0xFE, 0x0A, 0x12, 0x80}, "steps after its hold"},
    };
    for (const auto& [data, why] : refused)
    {
        const std::string message = Thrown([&] { IP::FromBytes(data); });
        EXPECT_NE(message.find(why), std::string::npos) << message;
    }
    // A timer of $80 is where PlaybackInput's seek stops: the bytes split there
    EXPECT_NE(Thrown([] { IP::FromBytes({0x0A, 0x80, 0x01, 0x80}); }).find("half a step"), std::string::npos);
}

TEST(InputPlayback, Validate)
{
    IP::Table table;
    EXPECT_NE(IP::Validate(table, false).value_or("").find("no sequences"), std::string::npos);
    table.sequences.push_back({"", {}});
    EXPECT_NE(IP::Validate(table, false).value_or("").find("no steps"), std::string::npos);
    table.sequences[0].steps = {{0x01, 0xFE}, {0x02, 0x05}};
    EXPECT_NE(IP::Validate(table, false).value_or("").find("steps follow it"), std::string::npos);
    table.sequences[0].steps = {{0x81, 0x05}};
    EXPECT_NE(IP::Validate(table, false).value_or("").find("START"), std::string::npos);
    table.sequences[0].steps = {{0x01, 0x00}};
    EXPECT_NE(IP::Validate(table, false).value_or("").find("1-253"), std::string::npos);
    table.sequences[0].steps = {{0x01, 0xFF}};
    EXPECT_NE(IP::Validate(table, false).value_or("").find("1-253"), std::string::npos);
    // 128 in the archive, but not in the ROM's bytes
    table.sequences[0].steps = {{0x01, 0x80}};
    EXPECT_FALSE(IP::Validate(table, false));
    EXPECT_NE(IP::Validate(table, true).value_or("").find("seek"), std::string::npos);
    // Uses past the table
    EXPECT_FALSE(IP::ValidateUses(StockUses(), 61));
    const std::string past = IP::ValidateUses(StockUses(), 57).value_or("");
    EXPECT_NE(past.find("uses.ice.nw is sequence 57"), std::string::npos) << past;
}

TEST(InputPlayback, Yaml)
{
    const auto [table, uses] = IP::FromYaml(Small(THREE));
    ASSERT_EQ(table.sequences.size(), 3u);
    EXPECT_EQ(table.sequences[0].name, "Walk");
    EXPECT_EQ(table.sequences[0].steps, (std::vector<IP::Step>{{IP::BUTTON_DOWN | IP::BUTTON_RIGHT, 18}, {0, 3}}));
    EXPECT_EQ(table.sequences[1].steps, (std::vector<IP::Step>{{0, IP::HOLD}}));
    EXPECT_EQ(table.sequences[2].steps,
              (std::vector<IP::Step>{{IP::BUTTON_UP | IP::BUTTON_A, 253}, {IP::BUTTON_B | IP::BUTTON_C | IP::BUTTON_LEFT, IP::HOLD}}));
    EXPECT_EQ(uses.doors, (IP::Uses::Ways{0, 1, 2, 0}));
    EXPECT_EQ(uses.lock, 1);
    // Written and read again: the same; written again: the same text
    const std::string text = IP::ToYaml(table, uses, [](std::size_t k) { return "note " + std::to_string(k); });
    EXPECT_NE(text.find("  # 0 Walk: note 0\n  - name: Walk\n"), std::string::npos) << text;
    const auto again = IP::FromYaml(text);
    EXPECT_EQ(again.first, table);
    EXPECT_EQ(again.second, uses);
    EXPECT_EQ(IP::ToYaml(again.first, again.second, [](std::size_t k) { return "note " + std::to_string(k); }), text);
    // A long sequence, a step a line
    IP::Table long_table = table;
    long_table.sequences[0].steps.assign(9, IP::Step{IP::BUTTON_UP, 5});
    const std::string long_text = IP::ToYaml(long_table, uses, nullptr);
    EXPECT_NE(long_text.find("    steps:\n      - {buttons: [up], frames: 5}\n"), std::string::npos) << long_text;
    EXPECT_EQ(IP::FromYaml(long_text).first, long_table);
    // 128 frames: the archive's to hold
    EXPECT_EQ(IP::FromYaml(Small("  - steps: [{buttons: [], frames: 128}]\n  - steps: [{buttons: [], frames: 1}]\n"
                                 "  - steps: [{buttons: [], frames: 1}]\n")).first.sequences[0].steps[0].timer, 128);

    // Numbers: decimal (a leading 0 too: no octal), or hex after 0x
    const auto frames = [](const std::string& value)
    {
        return IP::FromYaml(Small("  - steps: [{buttons: [], frames: " + value + "}]\n  - steps: [{buttons: [], frames: 1}]\n"
                                  "  - steps: [{buttons: [], frames: 1}]\n")).first.sequences[0].steps[0].timer;
    };
    EXPECT_EQ(frames("010"), 10);
    EXPECT_EQ(frames("0x10"), 16);
    EXPECT_EQ(frames("0X1f"), 31);

    const std::vector<std::pair<std::string, std::string>> refused{
        {Small("  - steps: []\n" + THREE), "at least one step"},
        {Small("  - steps: [{buttons: [], frames: 1, hold: true}]\n" + THREE), "not both"},
        {Small("  - steps: [{buttons: []}]\n" + THREE), "must give frames"},
        {Small("  - steps: [{frames: 3}]\n" + THREE), "lacks 'buttons'"},
        {Small("  - steps: [{buttons: [start], frames: 3}]\n" + THREE), "START ends a sequence"},
        {Small("  - steps: [{buttons: [jump], frames: 3}]\n" + THREE), "the button 'jump'"},
        {Small("  - steps: [{buttons: [up, up], frames: 3}]\n" + THREE), "twice"},
        {Small("  - steps: [{buttons: [], frames: 0}]\n" + THREE), "1-253"},
        {Small("  - steps: [{buttons: [], frames: 254}]\n" + THREE), "1-253"},
        {Small("  - steps: [{buttons: [], frames: 255}]\n" + THREE), "1-253"},
        {Small("  - steps: [{buttons: [], frames: 3.5}]\n" + THREE), "must be a number"},
        {Small("  - steps: [{buttons: [], frames: +5}]\n" + THREE), "must be a number"},
        {Small("  - steps: [{buttons: [], frames: -5}]\n" + THREE), "must be a number"},
        {Small("  - steps: [{buttons: [], frames: 0x}]\n" + THREE), "must be a number"},
        {Small("  - steps: [{buttons: [], frames: 1e2}]\n" + THREE), "must be a number"},
        {Small("  - steps: [{buttons: [], frames: 0b11}]\n" + THREE), "must be a number"},
        {Small("  - steps: [{buttons: [], hold: false}]\n" + THREE), "hold must be true"},
        {Small("  - steps: [{buttons: [], hold: true}, {buttons: [], frames: 3}]\n" + THREE), "follows a hold"},
        {Small("  - steps: [{buttons: [], frames: 3, speed: 2}]\n" + THREE), "unknown key 'speed'"},
        {Small("  - steps: [{buttons: [], frames: 3}]\n    colour: red\n" + THREE), "unknown key 'colour'"},
        {Small("  - name: [a]\n    steps: [{buttons: [], frames: 3}]\n" + THREE), "name must be text"},
        {"sequences:\n" + THREE, "lacks 'uses'"},
        {Small(THREE) + "extra: 1\n", "unknown key 'extra'"},
        {Small("  - steps: [{buttons: [], frames: 3}]\n"), "which the input playback table (1 sequences) lacks"},
        {"sequences:\n" + THREE + "uses:\n  doors: {ne: 0, se: 1, sw: 2}\n  door_warp_timer: 2\n  ice: {ne: 0, se: 0, sw: 0, nw: 0}\n"
         "  recoil: {ne: 0, se: 0, sw: 0, nw: 0}\n  death: 0\n  enemy_stun: {gola: 0, stone_warrior: 0}\n  lock: 1\n  rescue_lock: 1\n",
         "uses.doors lacks 'nw'"},
        {Small(THREE).replace(Small(THREE).find("death: 0"), 8, "death: 256"), "uses.death must be a number from 0 to 255"},
        {Small(THREE).replace(Small(THREE).find("lock: 1\n"), 8, "lock: 1\n  lock: 1\n"), "'lock' twice"},
    };
    for (const auto& [yaml, why] : refused)
    {
        SCOPED_TRACE(yaml);
        const std::string message = Thrown([&] { IP::FromYaml(yaml); });
        EXPECT_NE(message.find(why), std::string::npos) << message;
    }
    // Where: the line of what's wrong
    EXPECT_NE(Thrown([&] { IP::FromYaml(Small("  - steps: [{buttons: [jump], frames: 3}]\n" + THREE)); }).find("line 2"), std::string::npos);
    EXPECT_EQ(IP::ButtonNames(0x7F), (std::vector<std::string>{"up", "down", "left", "right", "a", "b", "c"}));
}

namespace {

class Copy
{
public:
    // The disassembly's sources (code and assets_packed) and its main file, in a temporary
    // directory removed when done
    explicit Copy(const std::filesystem::path& main_asm)
        : root(std::filesystem::temp_directory_path() / ("input_playback_tests_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())))
    {
        namespace fs = std::filesystem;
        const auto dir = main_asm.parent_path();
        fs::create_directories(root);
        for (const char* folder : {"code", "assets_packed"})
        {
            fs::copy(dir / folder, root / folder, fs::copy_options::recursive);
        }
        fs::copy_file(main_asm, root / main_asm.filename());
        if (fs::exists(dir / "build.yaml"))
        {
            fs::copy_file(dir / "build.yaml", root / "build.yaml");
        }
        main = root / main_asm.filename();
    }
    ~Copy()
    {
        std::error_code ignored;
        std::filesystem::remove_all(root, ignored);
    }
    Copy(const Copy&) = delete;
    Copy& operator=(const Copy&) = delete;

    std::filesystem::path root;
    std::filesystem::path main;
};

std::string ReadText(const std::filesystem::path& path)
{
    std::ifstream in(path, std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}

void WriteText(const std::filesystem::path& path, const std::string& text)
{
    std::ofstream(path, std::ios::binary) << text;
}

// The YAML with one change (from must be there once)
std::string Changed(std::string yaml, const std::string& from, const std::string& to)
{
    const auto at = yaml.find(from);
    EXPECT_NE(at, std::string::npos) << from;
    EXPECT_EQ(yaml.find(from, at + 1), std::string::npos) << from;
    return at == std::string::npos ? yaml : yaml.replace(at, from.size(), to);
}

// The byte of the operand that holds the sequence (move.b #k,d0: 103C 00kk) in the section
uint32_t SequenceByte(const Rom& rom, const std::string& section)
{
    const auto s = rom.get_section(section);
    for (uint32_t a = s.begin; a + 4 <= s.end; a += 2)
    {
        if (rom.read<uint8_t>(a) == 0x10 && rom.read<uint8_t>(a + 1) == 0x3C && rom.read<uint8_t>(a + 2) == 0x00)
        {
            return a + 3;
        }
    }
    ADD_FAILURE() << "no move.b #k,d0 in " << section;
    return s.begin;
}

void CheckRom(const std::string& path)
{
    const Rom rom{path};
    const SpriteData data(rom);
    // The bytes: the table's 612, all of them read (and the $FF pad)
    const auto section = rom.get_section(LS::INPUT_PLAYBACK_SECTION);
    const auto rom_bytes = rom.read_array<uint8_t>(section.begin, section.size());
    const auto table = data.GetInputPlaybackTable();
    ASSERT_EQ(table.sequences.size(), 61u);
    auto bytes = IP::ToBytes(table);
    EXPECT_EQ(bytes, data.GetInputPlayback());
    bytes.push_back(0xFF);
    EXPECT_EQ(bytes, rom_bytes);
    EXPECT_FALSE(IP::Validate(table, true));
    EXPECT_EQ(table.sequences[9].name, "Lock");
    EXPECT_EQ(table.sequences[0].name, "DoorSE");
    EXPECT_EQ(table.sequences[55].name, "IceSE");
    EXPECT_TRUE(table.sequences[10].name.empty());
    ASSERT_TRUE(data.GetInputPlaybackUses()) << data.GetInputPlaybackUsesError();
    EXPECT_EQ(*data.GetInputPlaybackUses(), StockUses());
    EXPECT_FALSE(data.CheckInputPlaybackWrite());

    // The YAML: round trip; comments name the users
    const std::string yaml = data.GetInputPlaybackYaml();
    EXPECT_NE(yaml.find("# 9 Lock: uses.lock, uses.rescue_lock; LockPlayerInput in 126 commands of"), std::string::npos) << yaml;
    EXPECT_NE(yaml.find("# 0 DoorSE: uses.doors.se; PlaybackInput in "), std::string::npos);
    EXPECT_NE(yaml.find("  doors: {ne: 2, se: 0, sw: 3, nw: 1}"), std::string::npos);
    SpriteData edited(rom);
    std::string error;
    ASSERT_TRUE(edited.ApplyInputPlaybackYaml(yaml, &error)) << error;
    EXPECT_EQ(edited.GetInputPlaybackYaml(), yaml);
    EXPECT_EQ(edited.GetInputPlayback(), data.GetInputPlayback());
    EXPECT_FALSE(edited.CheckInputPlaybackWrite());

    // Patched code: an operand read as changed; other bytes refused, naming the routine
    const auto patched = [&](uint32_t address, uint8_t value)
    {
        Rom copy(rom);
        copy.write<uint8_t>(value, address);
        return std::make_unique<SpriteData>(copy);
    };
    {
        const auto ne = patched(SequenceByte(rom, LS::PLAYBACK_DOOR_NE_CODE), 0x0A);
        ASSERT_TRUE(ne->GetInputPlaybackUses()) << ne->GetInputPlaybackUsesError();
        EXPECT_EQ(ne->GetInputPlaybackUses()->doors.ne, 0x0A);
        const auto recoil = patched(rom.get_section(LS::DAMAGE_RECOIL_CMD).begin + 2, 0x0B);
        ASSERT_TRUE(recoil->GetInputPlaybackUses());
        EXPECT_EQ(recoil->GetInputPlaybackUses()->recoil.sw, 0x0B);
        const auto timer = patched(rom.get_section(LS::PLAYBACK_FLOOR_DOOR_CODE).begin + 13, 0x03);
        ASSERT_TRUE(timer->GetInputPlaybackUses());
        EXPECT_EQ(timer->GetInputPlaybackUses()->door_warp_timer, 3);
        const auto lock = patched(SequenceByte(rom, LS::PLAYBACK_LOCK_CODE), 0x21);
        ASSERT_TRUE(lock->GetInputPlaybackUses());
        EXPECT_EQ(lock->GetInputPlaybackUses()->lock, 0x21);
        // Each of the uses that share a sequence in the stock code, read from its own operand:
        // patched to distinct values at once, each read back where it belongs
        Rom distinct(rom);
        distinct.write<uint8_t>(0x22, SequenceByte(rom, LS::PLAYBACK_DEATH_CODE));
        distinct.write<uint8_t>(0x23, SequenceByte(rom, LS::PLAYBACK_RESCUE_CODE));
        distinct.write<uint8_t>(0x24, SequenceByte(rom, LS::PLAYBACK_STUN_GOLA_CODE));
        distinct.write<uint8_t>(0x25, SequenceByte(rom, LS::PLAYBACK_STUN_STONE_WARRIOR_CODE));
        const SpriteData shared(distinct);
        ASSERT_TRUE(shared.GetInputPlaybackUses()) << shared.GetInputPlaybackUsesError();
        IP::Uses expected = StockUses();
        expected.death = 0x22;
        expected.rescue_lock = 0x23;
        expected.enemy_stun.gola = 0x24;
        expected.enemy_stun.stone_warrior = 0x25;
        EXPECT_EQ(*shared.GetInputPlaybackUses(), expected);
    }
    const std::vector<std::tuple<std::string, uint32_t, uint8_t, std::string>> refusals{
        // NE's lock test made a cmpi.w of another word
        {LS::PLAYBACK_DOOR_NE_CODE, 29, 0xFC, "HandleFloorDoorNE"},
        // NW given a lock test's first word where its move.b is
        {LS::PLAYBACK_DOOR_NW_CODE, 24, 0x0C, "HandleFloorDoorNW"},
        // move.b DamageRecoilCmd(pc,d1.w)'s displacement
        {LS::PLAYBACK_RECOIL_CODE, 13, 0x2C, "ParalysisClearChance"},
        // PlaybackInput's lea displacement, then its seek
        {LS::PLAYBACK_INPUT_CODE, 5, 0x26, "doesn't read the table"},
        {LS::PLAYBACK_INPUT_CODE, 13, 0x81, "PlaybackInput"},
        // ProcessControlScript's hold test
        {LS::PLAYBACK_CONTROL_CODE, 21, 0xFD, "ProcessControlScript"},
        // EB_LockPlayerInput's jsr elsewhere
        {LS::PLAYBACK_LOCK_CODE, 7, 0x44, "EB_LockPlayerInput (code/sprites/spritebehaviours.asm) calls"},
        // PlayerDeath's bsr.w elsewhere
        {LS::PLAYBACK_DEATH_CODE, 27, 0x40, "PlayerDeath (code/gamelogic/combat.asm) calls"},
    };
    for (const auto& [where, offset, value, why] : refusals)
    {
        SCOPED_TRACE(where);
        const auto data_patched = patched(rom.get_section(where).begin + offset, value);
        EXPECT_FALSE(data_patched->GetInputPlaybackUses());
        EXPECT_NE(data_patched->GetInputPlaybackUsesError().find(why), std::string::npos) << data_patched->GetInputPlaybackUsesError();
        // The table is still the table
        EXPECT_EQ(data_patched->GetInputPlaybackTable().sequences.size(), 61u);
    }

    // Written back into a copy of the ROM: a changed table (sequence 0 a frame longer) reads back
    // the same
    {
        SpriteData changed(rom);
        const std::string text = Changed(yaml, "    steps: [{buttons: [down, right], frames: 18}]\n", "    steps: [{buttons: [down, right], frames: 19}]\n");
        ASSERT_TRUE(changed.ApplyInputPlaybackYaml(text, &error)) << error;
        Rom copy(rom);
        changed.RefreshPendingWrites(copy);
        ASSERT_TRUE(changed.WillFitInRom(copy));
        changed.InjectIntoRom(copy);
        const SpriteData again(copy);
        EXPECT_EQ(again.GetInputPlayback(), changed.GetInputPlayback());
        EXPECT_NE(again.GetInputPlayback(), data.GetInputPlayback());
        EXPECT_EQ(again.GetInputPlaybackYaml(), text);
        EXPECT_EQ(again.GetInputPlaybackUses(), data.GetInputPlaybackUses());
    }
    // Uses that differ from the code's: refused by the writer, naming the key and both values;
    // and a timer of 128 refused on reading, as the ROM can't hold it
    {
        SpriteData changed(rom);
        ASSERT_TRUE(changed.ApplyInputPlaybackYaml(Changed(yaml, "doors: {ne: 2,", "doors: {ne: 5,"), &error)) << error;
        Rom copy(rom);
        const std::string message = Thrown([&] { changed.RefreshPendingWrites(copy); });
        EXPECT_NE(message.find("uses.doors.ne is 5, but the game's code has 2"), std::string::npos) << message;
        EXPECT_FALSE(changed.ApplyInputPlaybackYaml(Changed(yaml, "    steps: [{buttons: [down, right], frames: 18}]\n",
            "    steps: [{buttons: [down, right], frames: 128}]\n"), &error));
        EXPECT_NE(error.find("seek"), std::string::npos) << error;
        EXPECT_FALSE(changed.ApplyInputPlaybackYaml(Changed(yaml, "  lock: 9", "  lock: 61"), &error));
        EXPECT_NE(error.find("uses.lock is sequence 61"), std::string::npos) << error;
    }
}

void CheckAsm(const std::string& path, const std::string& rom_yaml)
{
    const SpriteData data{std::filesystem::path(path)};
    ASSERT_TRUE(data.GetInputPlaybackUses()) << data.GetInputPlaybackUsesError();
    EXPECT_EQ(*data.GetInputPlaybackUses(), StockUses());
    // The same YAML as the release's ROM (when given)
    if (!rom_yaml.empty())
    {
        EXPECT_EQ(data.GetInputPlaybackYaml(), rom_yaml);
    }
    if (std::filesystem::path(path).filename() != "landstalker_us.asm")
    {
        return;
    }
    // Written back into a copy of the disassembly: unchanged, its table file as it was; changed,
    // read back the same
    const Copy copy{std::filesystem::path(path)};
    const auto table_file = copy.root / LS::INPUT_PLAYBACK_FILE;
    const std::string before = ReadText(table_file);
    const std::string yaml = data.GetInputPlaybackYaml();
    {
        SpriteData same(copy.main);
        EXPECT_TRUE(same.Save(copy.root));
        EXPECT_EQ(ReadText(table_file), before);
        SpriteData changed(copy.main);
        std::string error;
        const std::string text = Changed(yaml, "    steps: [{buttons: [down, right], frames: 18}]\n", "    steps: [{buttons: [down, right], frames: 19}]\n");
        ASSERT_TRUE(changed.ApplyInputPlaybackYaml(text, &error)) << error;
        EXPECT_TRUE(changed.Save(copy.root));
        const SpriteData again(copy.main);
        EXPECT_EQ(again.GetInputPlaybackYaml(), text);
        EXPECT_NE(ReadText(table_file), before);
        // Uses that differ from the code's: refused, saying which
        SpriteData uses(copy.main);
        ASSERT_TRUE(uses.ApplyInputPlaybackYaml(Changed(text, "recoil: {ne: 7,", "recoil: {ne: 6,"), &error)) << error;
        const std::string message = Thrown([&] { uses.Save(copy.root); });
        EXPECT_NE(message.find("uses.recoil.ne is 6, but the game's code has 7"), std::string::npos) << message;
    }
    // The code read as the disassembly writes it: an operand changed (a constant where it has one)
    // is read; a lock test given to NW, or taken from NE, is refused
    const auto floors = copy.root / LS::PLAYBACK_FLOOR_CODE_FILE;
    const std::string code = ReadText(floors);
    {
        WriteText(floors, Changed(code, "\t\tmove.b\t#$02,d0\n\t\tjsr\t(j_PlaybackInput).l\n\t\tbra.w\t_doorEnter",
                                  "\t\tmove.b\t#$05,d0\n\t\tjsr\t(j_PlaybackInput).l\n\t\tbra.w\t_doorEnter"));
        const SpriteData ne(copy.main);
        ASSERT_TRUE(ne.GetInputPlaybackUses()) << ne.GetInputPlaybackUsesError();
        EXPECT_EQ(ne.GetInputPlaybackUses()->doors.ne, 5);
        // Older disassemblies used a button constant for the same timer value.
        const std::string numeric = "cmpi.b\t#2,(g_ControllerPlaybackTimer).l";
        const std::string symbolic = "cmpi.b\t#CTRLBF_DOWN,(g_ControllerPlaybackTimer).l";
        WriteText(floors, Changed(code, code.find(numeric) != std::string::npos ? numeric : symbolic,
                                  "cmpi.b\t#1,(g_ControllerPlaybackTimer).l"));
        const SpriteData timer(copy.main);
        ASSERT_TRUE(timer.GetInputPlaybackUses()) << timer.GetInputPlaybackUsesError();
        EXPECT_EQ(timer.GetInputPlaybackUses()->door_warp_timer, 1);
    }
    {
        WriteText(floors, Changed(code, "_doorNWGo:\n", "_doorNWGo:\n\t\tcmpi.w\t#$FE,(g_ControllerPlayback).l\n\t\tbeq.s\t_doorEnter\n"));
        const SpriteData nw(copy.main);
        EXPECT_FALSE(nw.GetInputPlaybackUses());
        EXPECT_NE(nw.GetInputPlaybackUsesError().find("HandleFloorDoorNW"), std::string::npos) << nw.GetInputPlaybackUsesError();
        WriteText(floors, Changed(code, "_doorNEGo:\n\t\tcmpi.w\t#$FE,(g_ControllerPlayback).l\n\t\tbeq.w\t_doorEnter\n", "_doorNEGo:\n"));
        const SpriteData ne(copy.main);
        EXPECT_FALSE(ne.GetInputPlaybackUses());
        EXPECT_NE(ne.GetInputPlaybackUsesError().find("HandleFloorDoorNE"), std::string::npos) << ne.GetInputPlaybackUsesError();
    }
    WriteText(floors, code);
    const auto combat = copy.root / LS::PLAYBACK_COMBAT_CODE_FILE;
    WriteText(combat, Changed(ReadText(combat), "DamageRecoilCmd:dc.b $07, $05, $06, $04", "DamageRecoilCmd:dc.b $07, $05, $06, $0C"));
    const SpriteData recoil(copy.main);
    ASSERT_TRUE(recoil.GetInputPlaybackUses()) << recoil.GetInputPlaybackUsesError();
    EXPECT_EQ(recoil.GetInputPlaybackUses()->recoil.nw, 0x0C);
}

} // namespace

TEST(InputPlayback, EachRelease)
{
    if (g_paths.empty())
    {
        GTEST_SKIP() << "No ROMs: pass them on the command line, or set LANDSTALKER_BEHAVIOUR_ROMS";
    }
    std::map<std::string, std::string> yaml; // By release (the file's stem)
    for (const auto& path : g_paths)
    {
        if (std::filesystem::path(path).extension() != ".asm")
        {
            SCOPED_TRACE(path);
            CheckRom(path);
            yaml[std::filesystem::path(path).stem().string()] = SpriteData(Rom{path}).GetInputPlaybackYaml();
        }
    }
    // The same in each release
    for (const auto& [release, text] : yaml)
    {
        EXPECT_EQ(text, yaml.begin()->second) << release;
    }
    for (const auto& path : g_paths)
    {
        if (std::filesystem::path(path).extension() == ".asm")
        {
            SCOPED_TRACE(path);
            const auto found = yaml.find(std::filesystem::path(path).stem().string());
            CheckAsm(path, found == yaml.end() ? std::string() : found->second);
        }
    }
}

int main(int argc, char** argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    // The C_INPUT_SCRIPT labels' defaults name the sequences the code plays
    Labels::InitDefaults();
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
