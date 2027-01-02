// Cutscenes (Cutscenes.h, CutsceneCode.h): the strict YAML of cutscenes/CutsceneNNN.yaml and
// cutscenes/helpers.yaml and its checks, and reading and writing them in each release's cutscene
// module (dialogueactionjumptable.asm, dialogueactions.asm, dialogueactionshelpers.asm).
//
// The ROM cases run on the ROMs given on the command line (cutscene_tests us.bin eur.bin ...), or
// in LANDSTALKER_BEHAVIOUR_ROMS (paths separated by ':', ';' on Windows), or LANDSTALKER_ROM_PATH;
// skipped otherwise. An argument ending in .asm is a disassembly's main file (landstalker_us.asm):
// its three cutscene files are read with the same templates and must give what the ROM of the same
// name (landstalker_us.bin, beside it) gives.

#include <landstalker/cutscenes/CutsceneCode.h>
#include <landstalker/cutscenes/Cutscenes.h>
#include <landstalker/items/ItemUseCode.h>
#include <landstalker/main/AsmFile.h>
#include <landstalker/main/Rom.h>
#include <landstalker/main/RomLabels.h>
#include <landstalker/main/RoomData.h>
#include <landstalker/main/ScriptData.h>
#include <landstalker/main/SpriteData.h>
#include <landstalker/misc/Labels.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <optional>
#include <sstream>

using namespace Landstalker;
namespace C = Landstalker::Cutscenes;

namespace {

std::vector<std::string> g_rom_paths;
std::vector<std::string> g_asm_paths;

std::string ReadText(const std::filesystem::path& path)
{
    std::ifstream in(path, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

std::string Refusal(const std::function<void()>& f)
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

bool Contains(const std::string& s, const std::string& part)
{
    return s.find(part) != std::string::npos;
}

std::string Release(const std::string& path)
{
    const auto stem = std::filesystem::path(path).stem().string();
    return stem.substr(stem.rfind('_') + 1);
}

// The files' text without the header comment (the routine's label is the code's, not the YAML's)
std::string Body(const std::string& yaml)
{
    return yaml.substr(yaml.find('\n'));
}

C::Cutscene& At(C::CutsceneSet& set, int index)
{
    return set.cutscenes.at(static_cast<std::size_t>(index));
}

// A cutscene's YAML with one piece of text replaced, read back
C::Cutscene Edited(const C::Cutscene& c, const std::string& from, const std::string& to)
{
    std::string y = C::ToYaml(c);
    const auto at = y.find(from);
    EXPECT_NE(at, std::string::npos) << from << " in\n" << y;
    if (at != std::string::npos) y.replace(at, from.size(), to);
    return C::FromYaml(y, C::FileName(c.index));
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

const std::string SAMPLE = "Index: 7\n"
                           "Do:\n"
                           "  - dialogue: 0x012\n"
                           "  - if: {yes_no: true}\n"
                           "    then:\n"
                           "      - let: {d0: {from: {player: rotation}}}\n"
                           "      - set: {self: {facing: {local: d0}}}\n"
                           "    else:\n"
                           "      - call: {helper: friday_wait}\n"
                           "  - repeat:\n"
                           "      count: 4\n"
                           "      do:\n"
                           "        - sound: 0x76\n"
                           "        - wait: 53\n"
                           "  - wait_until: {friday: {current: FLAP}}\n"
                           "  - set: {room: Room143}\n"
                           "  - load_room: {display: fade_in, bell: true}\n"
                           "  - abandon\n";

C::CutsceneSet SampleSet()
{
    C::CutsceneSet set;
    for (int i = 0; i < 8; ++i)
    {
        C::Cutscene c;
        c.index = i;
        c.body = C::Value::List({ C::Value::Map({ { "dialogue", C::Value::Int(i, 3) } }) });
        set.cutscenes.push_back(c);
    }
    set.cutscenes[7] = C::FromYaml(SAMPLE, "Cutscene007.yaml");
    C::Helper h;
    h.name = "friday_wait";
    h.file = "DA";
    h.after = "Cutscene005";
    h.body = C::Value::List({ C::Value::Map({ { "wait", C::Value::Dec(1) } }) });
    set.helpers.push_back(h);
    return set;
}

class CutsceneRoms : public ::testing::Test
{
protected:
    void SetUp() override
    {
        Labels::InitDefaults();
        if (g_rom_paths.empty())
        {
            GTEST_SKIP() << "No ROM: pass ROM paths on the command line or set LANDSTALKER_BEHAVIOUR_ROMS";
        }
    }
};

struct Disassembly
{
    std::filesystem::path main;
    C::AsmFiles files;
    std::map<std::string, std::string> defines;
    C::BuildOptions options;
};

Disassembly Load(const std::string& path)
{
    Disassembly d;
    d.main = path;
    const auto dir = d.main.parent_path() / "code" / "scripthandling";
    d.files.jumptable = ReadText(dir / "dialogueactionjumptable.asm");
    d.files.actions = ReadText(dir / "dialogueactions.asm");
    d.files.helpers = ReadText(dir / "dialogueactionshelpers.asm");
    d.defines = AsmFile::LoadDefines(path, d.main.parent_path(), RomLabels::DEFINES_SECTION);
    const auto build = d.main.parent_path() / "build.yaml";
    d.options = ItemUse::ReadBuildOptions(ReadText(d.main), std::filesystem::exists(build) ? ReadText(build) : "", d.main.filename().string());
    return d;
}

class CutsceneDisassembly : public ::testing::Test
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

} // namespace

TEST(CutsceneYaml, ReadsAndWritesTheSample)
{
    const auto c = C::FromYaml(SAMPLE, "Cutscene007.yaml");
    EXPECT_EQ(c.index, 7);
    ASSERT_EQ(c.body.items.size(), 7u);
    EXPECT_EQ(Body(C::ToYaml(c)), Body("# x\n" + SAMPLE));
    // The helpers' file
    const auto set = SampleSet();
    const auto text = C::HelpersToYaml(set.helpers);
    EXPECT_TRUE(Contains(text, "friday_wait:")) << text;
    EXPECT_TRUE(Contains(text, "After: Cutscene005")) << text;
    EXPECT_EQ(C::HelpersFromYaml(text), set.helpers);
    EXPECT_NO_THROW(C::Check(set));
}

// The entity struct's fields by the offset they start at (EntityFieldAt): the bytes a step's write
// covers, which the engine's capability check asks for one by one
TEST(CutsceneCode, EntityFieldsByOffset)
{
    EXPECT_EQ(C::EntityFieldAt(0x0A), std::optional<std::string>("AnimCtrl"));
    EXPECT_EQ(C::EntityFieldAt(0x0B), std::optional<std::string>("SpriteGraphic"));
    EXPECT_EQ(C::EntityFieldAt(0x3B), std::optional<std::string>("SpriteType"));
    EXPECT_EQ(C::EntityFieldAt(0x3F), std::optional<std::string>("CurrentSubHealth"));
    EXPECT_EQ(C::EntityFieldAt(0x6F), std::optional<std::string>("AnimFlags"));
    EXPECT_EQ(C::EntityFieldAt(0x7E), std::optional<std::string>("MaxHealth"));
    // Within a word (CentreX's low byte, MaxHealth's) and past the struct: no field starts there
    EXPECT_EQ(C::EntityFieldAt(0x15), std::nullopt);
    EXPECT_EQ(C::EntityFieldAt(0x7F), std::nullopt);
    EXPECT_EQ(C::EntityFieldAt(0x80), std::nullopt);
    // Each is the symbol's own offset
    for (const char* name : {"X", "Y", "AnimCtrl", "SpriteGraphic", "AnimFlags", "HitBoxSubZEnd"})
    {
        const auto at = C::Symbol(name);
        ASSERT_TRUE(at.has_value()) << name;
        EXPECT_EQ(C::EntityFieldAt(*at), std::optional<std::string>(name));
    }
}

TEST(CutsceneYaml, ChecksRefuseWhatTheGameCantRun)
{
    const auto set = SampleSet();
    const auto refused = [&](const std::string& yaml, const std::string& says)
    {
        auto s = set;
        const auto why = Refusal([&]
            {
                s.cutscenes[7] = C::FromYaml(yaml, "Cutscene007.yaml");
                C::Check(s);
            });
        EXPECT_TRUE(Contains(why, says)) << yaml << "\n=> " << why;
    };
    // A step the vocabulary doesn't have; a local read before its let
    refused("Index: 7\nDo:\n  - dance: 1\n", "dance");
    refused("Index: 7\nDo:\n  - set: {self: {facing: {local: d0}}}\n", "d0");
    // A call of a helper or cutscene that isn't there; a goto to a label that isn't
    refused("Index: 7\nDo:\n  - call: {helper: nobody}\n", "nobody");
    refused("Index: 7\nDo:\n  - call: Cutscene400\n", "Cutscene400");
    refused("Index: 7\nDo:\n  - goto: {cutscene: Cutscene006, at: nowhere}\n", "nowhere");
    // A room loaded and the script not abandoned
    refused("Index: 7\nDo:\n  - load_room: {display: plain}\n  - dialogue: 0x001\n", "load_room");
    // A step after a goto; a repeat with both a count and an until
    refused("Index: 7\nDo:\n  - goto: Cutscene006\n  - dialogue: 0x001\n", "goto");
    refused("Index: 7\nDo:\n  - repeat: {count: 2, until: {yes_no: true}, do: [wait: 1]}\n", "count or until");
    // Two bodies
    EXPECT_TRUE(Contains(Refusal([] { C::FromYaml("Index: 7\nDo:\n  - wait: 1\nLua: |\n  x = 1\n", "Cutscene007.yaml"); }), "Do"));
    // (CB13) A label of the body its gotos reach: the locals every goto there has (CSA_0032's ask:
    // each goto lets d0 first), and nothing after a return but from a label
    refused("Index: 7\nDo:\n  - if: {yes_no: true}\n    then: [{let: {d0: 0x001}}, {goto: {cutscene: Cutscene007, at: ask}}]\n"
            "  - if: {yes_no: true}\n    then: [{goto: {cutscene: Cutscene007, at: ask}}]\n  - return\n  - label: ask\n"
            "  - dialogue: {local: d0}\n", "d0");
    refused("Index: 7\nDo:\n  - return\n  - dialogue: 0x001\n", "never runs");
    // (a label the steps before it also fall through to: what they let too)
    refused("Index: 7\nDo:\n  - if: {yes_no: true}\n    then: [{let: {d0: 0x001}}, {goto: {cutscene: Cutscene007, at: ask}}]\n"
            "  - label: ask\n  - dialogue: {local: d0}\n", "d0");
    auto s = set;
    s.cutscenes[7] = C::FromYaml("Index: 7\nDo:\n  - if: {yes_no: true}\n    then: [{let: {d0: 0x001}}, {goto: {cutscene: Cutscene007, at: ask}}]\n"
                                 "  - if: {yes_no: true}\n    then: [{let: {d0: 0x002}}, {goto: {cutscene: Cutscene007, at: ask}}]\n"
                                 "  - return\n  - label: ask\n  - dialogue: {local: d0}\n",
                                 "Cutscene007.yaml");
    EXPECT_NO_THROW(C::Check(s));
}

TEST_F(CutsceneRoms, EachReleaseReadsTheGame)
{
    std::optional<std::string> us;
    for (const auto& path : g_rom_paths)
    {
        SCOPED_TRACE(path);
        const Rom rom{ path };
        C::RomInfo info;
        const auto set = C::ReadRom(rom, &info);
        ASSERT_EQ(set.cutscenes.size(), 347u);
        EXPECT_EQ(set.helpers.size(), 18u);
        EXPECT_EQ(info.dispatch, 0x0120F6u);
        // Every handler and helper reads as steps: no Raw
        for (const auto& c : set.cutscenes) EXPECT_FALSE(c.raw) << C::CutsceneName(c.index) << ": " << c.raw->reason;
        for (const auto& h : set.helpers) EXPECT_FALSE(h.raw) << h.name << ": " << h.raw->reason;
        EXPECT_NO_THROW(C::Check(set));
        // The files read back the same
        for (const auto& c : set.cutscenes)
        {
            const auto back = C::FromYaml(C::ToYaml(c), C::FileName(c.index));
            EXPECT_EQ(back.body, c.body) << C::CutsceneName(c.index);
        }
        EXPECT_EQ(C::HelpersFromYaml(C::HelpersToYaml(set.helpers)), set.helpers);
        // Unchanged: nothing to write
        EXPECT_TRUE(C::EncodeRom(rom, set).empty());
        // The releases' differences: the ending's coins (ENABLE_GOLD_COUNT, REFRESH_GOLD_CTR) and
        // its pose target (FIX_GOLA_BUG), the Armlet's hidden entities (FIX_ARMLET_SKIP)
        const std::string r = Release(path);
        const std::string ending = C::ToYaml(set.cutscenes.at(340));
        const std::string armlet = C::ToYaml(set.cutscenes.at(135));
        if (r == "jp" || r == "beta")
        {
            EXPECT_TRUE(Contains(ending, "ending: {coin_gold: none, pose_target: rom_address}")) << ending;
            EXPECT_TRUE(Contains(armlet, "hide: [9]\n")) << armlet;
        }
        else
        {
            const std::string add = (r == "fr" || r == "de") ? "false" : "true";
            EXPECT_TRUE(Contains(ending, "ending: {coin_gold: {amount: 13, add: " + add + "}, pose_target: caller_a0}")) << ending;
            EXPECT_TRUE(Contains(armlet, "hide: [9, 11]")) << armlet;
        }
        // CSA_001D loads its room without the warp lookup
        EXPECT_TRUE(Contains(C::ToYaml(set.cutscenes.at(29)), "load_room: {display: fade_in, lookup_warp: false}"));
        // The intro's end: the cutscenes the new game's start comes from
        EXPECT_TRUE(Contains(C::ToYaml(set.cutscenes.at(275)), "load_room: {display: start_game}"));
        // The flags end where the save's flag RAM does (g_Flags + $124): Friday's animation byte
        // past it ($FF114B) is RAM, not a flag
        EXPECT_TRUE(Contains(C::ToYaml(set.cutscenes.at(104)), "set: {ram: {friday_animation1: 0x00}}")) << C::ToYaml(set.cutscenes.at(104));
        // CSA_0158: clr.l d0 is a long's 0; cmp.b with bls is strictly above a value read; the
        // labelled dialogue the two branches join isn't taken into a template above it
        const std::string roulette = C::ToYaml(set.cutscenes.at(344));
        EXPECT_TRUE(Contains(roulette, "let: {d0: 0x00000000}")) << roulette;
        EXPECT_TRUE(Contains(roulette, "if: {local: d0, above: {from: {flag_number: {low: 0x1D8, bits: 8}}}}")) << roulette;
        EXPECT_TRUE(Contains(roulette, "\n  - dialogue: {local: d0}")) << roulette;
        // CSA_0057: bset #5 on Player_Action is QueuedAction's ACTBH_ bit (damage), bclr on
        // Player_PrevAction its PrevAction one
        const std::string hurt = C::ToYaml(set.cutscenes.at(87));
        EXPECT_TRUE(Contains(hurt, "set: {player: {damage: true}}")) << hurt;
        EXPECT_TRUE(Contains(hurt, "set: {player: {previous_damage: false}}")) << hurt;
        // ForceIdleFrame on the entity a0 points at: a5 in CSA_0009, slot 0 in CSA_0010
        EXPECT_TRUE(Contains(C::ToYaml(set.cutscenes.at(9)), "refresh: {idle_frame: self}")) << C::ToYaml(set.cutscenes.at(9));
        EXPECT_TRUE(Contains(C::ToYaml(set.cutscenes.at(16)), "refresh: {idle_frame: 0}")) << C::ToYaml(set.cutscenes.at(16));
        // ori.b #(1<<AC_FRAME_DIRTY),AnimCtrl(a0) with a0 lea'd at the player: its frame_dirty bit
        // (CSA_002F, CSA_0043, CSA_00C2, CSA_00C6); after EndingSequence (a0 the ending's) the
        // ending's pose target still
        for (const int index : { 47, 67, 194, 198 })
        {
            const std::string yaml = C::ToYaml(set.cutscenes.at(index));
            EXPECT_TRUE(Contains(yaml, "set: {player: {frame_dirty: true}}")) << yaml;
            EXPECT_FALSE(Contains(yaml, "pose_target")) << yaml;
        }
        EXPECT_TRUE(Contains(C::ToYaml(set.cutscenes.at(340)), "refresh: pose_target")) << C::ToYaml(set.cutscenes.at(340));
        // (CB12B) CSA_014E's lea addresses within g_HeightMap read as the map's cells (74 words a
        // row): Nole's corridor, column 29 from row 34
        const std::string corridor = C::ToYaml(set.cutscenes.at(334));
        EXPECT_TRUE(Contains(corridor, "heightmap: {or: 0x4000, columns: [[29, 34], [29, 35], [29, 36]], rows: 17}")) << corridor;
        // (CB13) The dojo: CSA_0031's retype by the wins byte (g_Flags + $3A) of FahlEnemyList's 50,
        // RunEnemyAI_B after; CSA_0032 whole, its count's dialogues by the local a goto brings
        const std::string duel = C::ToYaml(set.cutscenes.at(49));
        EXPECT_TRUE(Contains(duel, "retype_enemy: {slot: 0, speed: 0x01, hostile: true, by_wins: 0x1D0, sound: 0x67, run_ai: true, enemies: [0x04, 0x04, 0x05,")) << duel;
        EXPECT_TRUE(Contains(duel, "0x2B, 0x2B, 0x2B]}")) << duel;
        EXPECT_EQ(set.cutscenes.at(49).body.items.at(0).fields.at(0).second.Find("enemies")->items.size(), 50u);
        const std::string back_to_fahl = C::ToYaml(set.cutscenes.at(50));
        for (const char* step : { "retype_enemy: {slot: 0, to: 0x01, hostile: false}", "if: {flag_number: {low: 0x1D0, bits: 8, eq: 50}}",
                 "let: {d0: 0x03C}", "dialogue: {local: d0}", "label: end", "clear_flag: 0x066", "set: {entity: {slot: 1, behaviour_word: 0x0000}}" })
        {
            EXPECT_TRUE(Contains(back_to_fahl, step)) << step << "\n" << back_to_fahl;
        }
        // Every release but those reads as the US one
        auto same = set;
        same.cutscenes.at(340).body = C::Value::List();
        same.cutscenes.at(135).body = C::Value::List();
        std::string all;
        for (const auto& c : same.cutscenes) all += Body(C::ToYaml(c));
        all += C::HelpersToYaml(same.helpers);
        if (!us) us = all;
        EXPECT_EQ(all, *us);
    }
}

TEST_F(CutsceneRoms, ValueEditsRoundTrip)
{
    for (const auto& path : g_rom_paths)
    {
        SCOPED_TRACE(path);
        const Rom rom{ path };
        const auto original = C::ReadRom(rom);
        auto set = original;
        // A dialogue, a timed dialogue's hold, a room, a Friday path, a hidden entity, a wait, a
        // helper's value
        At(set, 2) = Edited(At(set, 2), "dialogue: 0x00A", "dialogue: 0x00B");
        At(set, 274) = Edited(At(set, 274), "dialogue: {id: 0x10E, hold: 91}", "dialogue: {id: 0x10D, hold: 31}");
        At(set, 275) = Edited(At(set, 275), "set: {room: Room148}", "set: {room: Room149}");
        At(set, 274) = Edited(At(set, 274), "friday: {current: PATH_12, next: FLAP}", "friday: {current: PATH_11, next: FLAP}");
        At(set, 135) = Edited(At(set, 135), "hide: [9", "hide: [8");
        At(set, 340) = Edited(At(set, 340), "wait: 121\n  - ending", "wait: 100\n  - ending");
        // (CB12B) heightmap cells: another column and row each written as its g_HeightMap address
        At(set, 334) = Edited(At(set, 334), "columns: [[29, 34], [29, 35], [29, 36]]", "columns: [[28, 34], [29, 35], [29, 37]]");
        // (CB13) The dojo's: the retype's speed, sound and wins byte, a list entry; CSA_0032's
        // type, a count, its dialogue and a flag
        At(set, 49) = Edited(At(set, 49), "speed: 0x01, hostile: true, by_wins: 0x1D0, sound: 0x67, run_ai: true, enemies: [0x04, 0x04",
                             "speed: 0x02, hostile: true, by_wins: 0x1D8, sound: 0x68, run_ai: true, enemies: [0x05, 0x04");
        At(set, 50) = Edited(At(set, 50), "to: 0x01", "to: 0x02");
        At(set, 50) = Edited(At(set, 50), "eq: 5}", "eq: 6}");
        At(set, 50) = Edited(At(set, 50), "let: {d0: 0x038}", "let: {d0: 0x037}");
        At(set, 50) = Edited(At(set, 50), "clear_flag: 0x066", "clear_flag: 0x067");
        const auto patches = C::EncodeRom(rom, set);
        EXPECT_FALSE(patches.empty());
        const Rom edited = Patched(rom, patches);
        const auto back = C::ReadRom(edited);
        // (the comments are the code's names: the YAML read back has none, so the bodies are compared)
        for (std::size_t i = 0; i < set.cutscenes.size(); ++i)
        {
            EXPECT_EQ(back.cutscenes[i].body, set.cutscenes[i].body) << C::ToYaml(back.cutscenes[i]) << C::ToYaml(set.cutscenes[i]);
        }
        EXPECT_EQ(back.helpers, set.helpers);
        // And back again: the original bytes
        const Rom restored = Patched(edited, C::EncodeRom(edited, original));
        EXPECT_EQ(restored.read_array<uint8_t>(0, static_cast<uint32_t>(rom.size())), rom.read_array<uint8_t>(0, static_cast<uint32_t>(rom.size())));
    }
}

TEST_F(CutsceneRoms, StructuralEditsAreRefused)
{
    const Rom rom{ g_rom_paths.front() };
    const auto set = C::ReadRom(rom);
    const auto refused = [&](const std::function<void(C::CutsceneSet&)>& edit, const std::string& says)
    {
        auto s = set;
        edit(s);
        const auto why = Refusal([&] { C::EncodeRom(rom, s); });
        EXPECT_TRUE(Contains(why, says)) << why;
    };
    // A step more; a Lua body; a helper more; a value the code's operand can't hold
    refused([](C::CutsceneSet& s) { At(s, 2).body.items.push_back(At(s, 2).body.items.front()); }, "Cutscene002");
    refused([](C::CutsceneSet& s) { At(s, 2).body = C::Value::List(); At(s, 2).lua = "cutscene.dialogue(1)\n"; }, "Lua");
    refused([](C::CutsceneSet& s)
        {
            auto h = s.helpers.front();
            h.name = "another";
            s.helpers.push_back(h);
        }, "another");
    refused([](C::CutsceneSet& s) { At(s, 340) = Edited(At(s, 340), "wait: 121\n  - ending", "wait: 70000\n  - ending"); }, "Cutscene340");
    // Raw code where the code has steps (a cutscene's, a helper's): nothing to write it back over
    refused([](C::CutsceneSet& s) { At(s, 2).body = C::Value::List(); At(s, 2).raw = C::Raw{ { 0x4E, 0x75 }, "", "test" }; },
        "Cutscene002: Raw code can't be written back unless unchanged");
    refused([](C::CutsceneSet& s) { s.helpers.front().body = C::Value::List(); s.helpers.front().raw = C::Raw{ { 0x4E, 0x75 }, "", "test" }; },
        "Raw code can't be written back unless unchanged");
    // A map's key renamed: not a value, a change of shape
    refused([](C::CutsceneSet& s) { At(s, 274) = Edited(At(s, 274), "dialogue: {id: 0x10E, hold: 91}", "dialogue: {id: 0x10E, holds: 91}"); },
        "a change of shape (hold to holds)");
}

// (EB fix-up) CSA_00B2's motion_program stands for the program's routines (its jsr's table and what
// it reaches), which the step doesn't hold: a ROM whose routines are another shape reads CSA_00B2
// (cutscene 178) raw, its reason naming them, and the rest as before
TEST_F(CutsceneRoms, MotionProgramRoutinesAreChecked)
{
    for (const auto& path : g_rom_paths)
    {
        SCOPED_TRACE(path);
        const Rom rom{ path };
        C::RomInfo info;
        const auto original = C::ReadRom(rom, &info);
        ASSERT_FALSE(original.cutscenes.at(178).raw);
        ASSERT_TRUE(info.routines.count("CSA_00B2_MoveUp"));
        // CSA_00B2_MoveUp's addq.w #1,Z+SPRITE_SIZE(a5) ($526D) made addq.w #2 ($546D)
        const uint32_t move_up = info.routines.at("CSA_00B2_MoveUp");
        ASSERT_EQ(rom.read<uint16_t>(move_up), 0x526Du);
        const Rom edited = Patched(rom, { { move_up, { 0x54, 0x6D } } });
        const auto set = C::ReadRom(edited);
        ASSERT_TRUE(set.cutscenes.at(178).raw.has_value());
        EXPECT_TRUE(Contains(set.cutscenes.at(178).raw->reason, "j_CSA_00B2_ZakOnlyFlyUp")) << set.cutscenes.at(178).raw->reason;
        for (std::size_t i = 0; i < set.cutscenes.size(); ++i)
        {
            if (i != 178)
            {
                EXPECT_EQ(set.cutscenes[i].body, original.cutscenes[i].body) << C::CutsceneName(static_cast<int>(i));
            }
        }
        // A table entry branching elsewhere (routine 1 to routine 0's ZakOnlyFlyUp): the same
        const uint32_t table = info.routines.at("j_CSA_00B2_ZakOnlyFlyUp");
        const uint16_t first = rom.read<uint16_t>(table);
        const Rom retargeted = Patched(rom, { { table + 2, { 0x60, static_cast<uint8_t>((first & 0xFF) - 2) } } });
        EXPECT_TRUE(C::ReadRom(retargeted).cutscenes.at(178).raw.has_value());
    }
}

TEST_F(CutsceneRoms, ScriptDataReadsAndWritesThem)
{
    const Rom rom{ g_rom_paths.front() };
    ScriptData data(rom);
    ASSERT_TRUE(data.GetCutsceneData()) << data.GetCutsceneDataError();
    EXPECT_EQ(*data.GetCutsceneData(), C::ReadRom(rom));
    auto set = *data.GetCutsceneData();
    At(set, 2) = Edited(At(set, 2), "dialogue: 0x00A", "dialogue: 0x00B");
    ASSERT_TRUE(data.SetCutsceneData(set));
    EXPECT_TRUE(data.HasBeenModified());
    // A set Check refuses is refused whole
    auto bad = set;
    At(bad, 3) = C::FromYaml("Index: 3\nDo:\n  - call: {helper: nobody}\n", "Cutscene003.yaml");
    std::string error;
    EXPECT_FALSE(data.SetCutsceneData(bad, &error));
    EXPECT_TRUE(Contains(error, "nobody")) << error;
}

TEST_F(CutsceneDisassembly, ReadsAsTheRom)
{
    for (const auto& path : g_asm_paths)
    {
        SCOPED_TRACE(path);
        const auto d = Load(path);
        const auto set = C::ReadAsm(d.files, d.defines, d.options);
        for (const auto& c : set.cutscenes) EXPECT_FALSE(c.raw) << C::CutsceneName(c.index);
        const auto bin = std::filesystem::path(path).replace_extension(".bin");
        if (std::filesystem::exists(bin))
        {
            const Rom rom{ bin.string() };
            EXPECT_EQ(set, C::ReadRom(rom));
        }
        // Unchanged: the same text
        const auto written = C::WriteAsm(d.files, set, d.defines, d.options);
        EXPECT_EQ(written.jumptable, d.files.jumptable);
        EXPECT_EQ(written.actions, d.files.actions);
        EXPECT_EQ(written.helpers, d.files.helpers);
    }
}

TEST_F(CutsceneDisassembly, ValueEditsAreWrittenInPlace)
{
    for (const auto& path : g_asm_paths)
    {
        SCOPED_TRACE(path);
        const auto d = Load(path);
        const auto original = C::ReadAsm(d.files, d.defines, d.options);
        auto set = original;
        At(set, 2) = Edited(At(set, 2), "dialogue: 0x00A", "dialogue: 0x00B");
        At(set, 275) = Edited(At(set, 275), "set: {room: Room148}", "set: {room: Room149}");
        At(set, 274) = Edited(At(set, 274), "friday: {current: PATH_12, next: FLAP}", "friday: {current: PATH_11, next: FLAP}");
        const auto files = C::WriteAsm(d.files, set, d.defines, d.options);
        const auto back = C::ReadAsm(files, d.defines, d.options);
        // (the comments are the code's names: the YAML read back has none, so the bodies are compared)
        for (std::size_t i = 0; i < set.cutscenes.size(); ++i)
        {
            EXPECT_EQ(back.cutscenes[i].body, set.cutscenes[i].body) << C::ToYaml(back.cutscenes[i]) << C::ToYaml(set.cutscenes[i]);
        }
        // Only the changed lines differ: the dialogue's move, the room's move, the path's move
        std::size_t changed = 0;
        const std::pair<const std::string*, const std::string*> pairs[] = { { &files.jumptable, &d.files.jumptable },
            { &files.actions, &d.files.actions }, { &files.helpers, &d.files.helpers } };
        for (const auto& [a_text, b_text] : pairs)
        {
            std::istringstream a(*a_text), b(*b_text);
            std::string la, lb;
            while (std::getline(a, la) && std::getline(b, lb))
            {
                changed += la != lb;
            }
        }
        EXPECT_EQ(changed, 3u);
        // And back: the original values (a spliced operand is written as $hex with the YAML value's digits)
        const auto restored = C::WriteAsm(files, original, d.defines, d.options);
        EXPECT_EQ(C::ReadAsm(restored, d.defines, d.options), original);
        EXPECT_EQ(restored.helpers, d.files.helpers);
    }
}

// The changes from one ROM image to another, by address, the header's checksum apart
static std::map<std::size_t, uint8_t> Changes(const std::vector<uint8_t>& from, const std::vector<uint8_t>& to)
{
    std::map<std::size_t, uint8_t> changes;
    for (std::size_t i = 0; i < std::min(from.size(), to.size()); ++i)
    {
        if (from[i] != to[i] && i != 0x18E && i != 0x18F)
        {
            changes[i] = to[i];
        }
    }
    return changes;
}

// The player's appearance in the rules: CheckPocketsTransform (state.yaml pockets), the form whose
// frames are its own (player_actions.yaml own_graphic) and the one not hurt on spikes (combat.yaml
// skip_anim_ctrl), each given another value
static void EditAppearance(RoomData& rooms, SpriteData& sprites)
{
    const auto replaced = [](std::string text, const std::string& from, const std::string& to) {
        const auto at = text.find(from);
        EXPECT_NE(at, std::string::npos) << from;
        return at == std::string::npos ? text : text.replace(at, from.size(), to);
    };
    ASSERT_TRUE(rooms.GetGameStateRules().has_value()) << rooms.GetGameStateRulesError();
    auto state = *rooms.GetGameStateRules();
    state.pockets.flag = 0x1FC;
    state.pockets.form = 0x8142;
    state.pockets.sprite_type = 0x7B;
    state.pockets.revert_rooms = { 631, 1, 455 };
    state.pockets.revert_form = 0x0100;
    state.pockets.revert_anim_flags = 3;
    state.pockets.revert_locks_and = 0xFC;
    EXPECT_TRUE(rooms.SetGameStateRules(state));
    std::string error;
    EXPECT_TRUE(sprites.ApplyCombatRulesYaml(replaced(sprites.GetCombatRulesYaml(), "  skip_anim_ctrl: 0x1", "  skip_anim_ctrl: 0x2"), &error)) << error;
    EXPECT_TRUE(sprites.ApplyPlayerActionRulesYaml(replaced(sprites.GetPlayerActionRulesYaml(), "  own_graphic: 0x0", "  own_graphic: 0x5"), &error)) << error;
}

// A value edit written into the disassembly assembles to the ROM write-back's bytes, and the archive
// form unchanged to the ROM itself; the appearance's rules (EditAppearance) too, as the same changes
// to the game (with LANDSTALKER_DISASM_BUILD, a scratch folder, and the
// disassembly's build.sh: wine, as DialogueDisassembly.AssemblesToTheRom)
TEST_F(CutsceneDisassembly, ValueEditsAssembleToTheRomWriteBack)
{
    const char* scratch = std::getenv("LANDSTALKER_DISASM_BUILD");
    if (scratch == nullptr)
    {
        GTEST_SKIP() << "LANDSTALKER_DISASM_BUILD not set";
    }
    for (const auto& path : g_asm_paths)
    {
        SCOPED_TRACE(path);
        const auto d = Load(path);
        const auto dir = d.main.parent_path();
        const std::string stem = d.main.stem().string();
        auto bin = d.main;
        bin.replace_extension(".bin");
        ASSERT_TRUE(std::filesystem::exists(bin)) << bin;
        const Rom rom{ bin.string() };
        const std::filesystem::path work = std::filesystem::path(scratch) / ("cutscenes_" + d.main.stem().string());
        const auto copy = [&] {
            std::filesystem::remove_all(work);
            std::filesystem::create_directories(work);
            for (const char* part : { "code", "assets_packed", "tools", "metadata" })
            {
                std::filesystem::copy(dir / part, work / part, std::filesystem::copy_options::recursive);
            }
            for (const char* file : { "build.sh", "build.yaml" })
            {
                std::filesystem::copy(dir / file, work / file);
            }
            std::filesystem::copy(d.main, work / d.main.filename());
        };
        const auto build = [&]() -> std::vector<uint8_t> {
            std::string region = stem.substr(stem.rfind('_') + 1);
            for (char& ch : region) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
            const std::string command = "cd '" + work.string() + "' && bash build.sh -r " + region + " > build.log 2>&1";
            EXPECT_EQ(std::system(command.c_str()), 0) << command;
            std::ifstream in(work / bin.filename(), std::ios::binary);
            return std::vector<uint8_t>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        };
        const auto assemble = [&](const C::AsmFiles& files) {
            copy();
            const auto sh = work / "code" / "scripthandling";
            std::ofstream(sh / "dialogueactionjumptable.asm", std::ios::binary) << files.jumptable;
            std::ofstream(sh / "dialogueactions.asm", std::ios::binary) << files.actions;
            std::ofstream(sh / "dialogueactionshelpers.asm", std::ios::binary) << files.helpers;
            return build();
        };
        const auto whole = [](const Rom& r) { return r.read_array<uint8_t>(0, static_cast<uint32_t>(r.size())); };
        // Unchanged, through the YAML: the ROM
        auto set = C::ReadAsm(d.files, d.defines, d.options);
        {
            C::CutsceneSet through = set;
            for (auto& c : through.cutscenes) c = C::FromYaml(C::ToYaml(c), C::FileName(c.index));
            EXPECT_TRUE(assemble(C::WriteAsm(d.files, through, d.defines, d.options)) == whole(rom)) << "unchanged";
        }
        // Value edits, a dialogue, a hold, a room, Friday's state, a slot, a wait and a count
        At(set, 2) = Edited(At(set, 2), "dialogue: 0x00A", "dialogue: 0x00B");
        At(set, 274) = Edited(At(set, 274), "dialogue: {id: 0x10E, hold: 91}", "dialogue: {id: 0x10D, hold: 31}");
        At(set, 275) = Edited(At(set, 275), "set: {room: Room148}", "set: {room: Room149}");
        At(set, 274) = Edited(At(set, 274), "friday: {current: PATH_12, next: FLAP}", "friday: {current: PATH_11, next: FLAP}");
        At(set, 135) = Edited(At(set, 135), "hide: [9", "hide: [8");
        At(set, 340) = Edited(At(set, 340), "wait: 121\n  - ending", "wait: 100\n  - ending");
        At(set, 16) = Edited(At(set, 16), "count: 40", "count: 41");
        Rom patched = Patched(rom, C::EncodeRom(rom, set));
        // (the header's checksum is the build's)
        patched.write<uint16_t>(patched.calc_checksum(), 0x18E);
        const auto built = assemble(C::WriteAsm(d.files, set, d.defines, d.options));
        const auto want = whole(patched);
        ASSERT_EQ(built.size(), want.size());
        std::size_t diffs = 0, first = 0;
        for (std::size_t i = 0; i < built.size(); ++i)
        {
            if (built[i] != want[i])
            {
                if (diffs == 0) first = i;
                ++diffs;
            }
        }
        EXPECT_EQ(diffs, 0u) << "first at $" << std::hex << first;

        // The appearance's rules. The ROM write-back packs the rooms and sprites anew wherever they then
        // lie, so it is set against one without the edits; the disassembly takes the files with their code
        const auto written = [&](bool edited) {
            RoomData rooms(rom);
            SpriteData sprites(rom);
            if (edited) EditAppearance(rooms, sprites);
            Rom out(rom);
            rooms.RefreshPendingWrites(out);
            sprites.RefreshPendingWrites(out);
            EXPECT_TRUE(rooms.WillFitInRom(out) && sprites.WillFitInRom(out));
            rooms.InjectIntoRom(out);
            sprites.InjectIntoRom(out);
            return whole(out);
        };
        copy();
        const std::vector<std::string> sources = { "code/maps/mapload.asm", "code/gamelogic/playeranim.asm", "code/gamelogic/combat.asm" };
        std::vector<std::string> texts;
        {
            RoomData rooms(work / d.main.filename());
            SpriteData sprites(work / d.main.filename());
            EditAppearance(rooms, sprites);
            EXPECT_TRUE(rooms.Save(work) && sprites.Save(work));
            for (const auto& source : sources)
            {
                std::ifstream in(work / source, std::ios::binary);
                texts.emplace_back((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            }
        }
        copy();
        for (std::size_t i = 0; i < sources.size(); ++i)
        {
            std::ofstream(work / sources[i], std::ios::binary) << texts[i];
        }
        const auto changes = Changes(whole(rom), build());
        EXPECT_EQ(changes, Changes(written(false), written(true)));
        EXPECT_EQ(changes.size(), 14u);
        std::filesystem::remove_all(work);
    }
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
