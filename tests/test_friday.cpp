// Friday's overlay animation rules (SpriteData::GetFridayRules, entities/friday.yaml): given ROMs
// and disassemblies (on the command line, or in LANDSTALKER_BEHAVIOUR_ROMS, path-list separated;
// skipped otherwise; an argument ending in .asm is a disassembly's main file), each release's
// values read from its code by shape, the same in all six, the stock values and paths; the YAML's
// round trip and its refusals by name (a read-only value, a quick count past 8, a path's steps past
// $7FFF, an unknown key); value, table and path edits written into a copy of the ROM and read back,
// only the changed operands written; patched code read as no rules, naming the routine; the
// disassembly read as its ROM, an unchanged save leaving the code file as it was, an edit spliced
// into its lines and read back.

#include <landstalker/main/Rom.h>
#include <landstalker/main/RomLabels.h>
#include <landstalker/main/SpriteData.h>
#include <landstalker/misc/Labels.h>

#include <gtest/gtest.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

using namespace Landstalker;

namespace {

std::vector<std::string> g_rom_paths;
std::vector<std::string> g_asm_paths;

bool Contains(const std::string& text, const std::string& part)
{
    return text.find(part) != std::string::npos;
}

std::vector<int64_t> Get(const SpriteData::FridayRules& rules, const std::string& section, const std::string& key)
{
    const auto* v = rules.Find(section, key);
    return v ? *v : std::vector<int64_t>{};
}

void Put(SpriteData::FridayRules& rules, const std::string& section, const std::string& key, std::vector<int64_t> values)
{
    for (auto& v : rules.values)
    {
        if (v.section == section && v.key == key)
        {
            v.values = std::move(values);
            return;
        }
    }
    FAIL() << section << '.' << key;
}

std::string ReadText(const std::filesystem::path& path)
{
    std::ifstream in(path, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

// The stock values (the same in all six releases)
void CheckStock(const SpriteData::FridayRules& r)
{
    using V = std::vector<int64_t>;
    EXPECT_EQ(Get(r, "sprite", "size"), V{ 0x0A08 });
    EXPECT_EQ(Get(r, "sprite", "tile"), V{ 0xC7F0 });
    EXPECT_EQ(Get(r, "sprite", "graphic"), V{ 0x63 });
    EXPECT_EQ(Get(r, "sprite", "vram"), V{ 0x7F0 });
    EXPECT_EQ(Get(r, "sprite", "frame_tiles"), V{ 4 });
    EXPECT_EQ(Get(r, "fly_up", "y"), V{ 0xC8 });
    EXPECT_EQ(Get(r, "fly_up", "x"), V{ 0x118 });
    EXPECT_EQ(Get(r, "fly_up", "speed"), V{ 2 });
    EXPECT_EQ(Get(r, "sway", "step"), V{ 4 });
    EXPECT_EQ(Get(r, "sway", "centre"), V{ 0x118 });
    EXPECT_EQ(Get(r, "sway", "end"), V{ 0x40 });
    EXPECT_EQ(Get(r, "sway", "table"), (V{ -3, -7, -10, -12, -13, -14, -15, -16 }));
    const V past_end = Get(r, "sway", "past_end");
    ASSERT_EQ(past_end.size(), 56u);
    EXPECT_EQ(past_end[0x1F - 8], -1); // the 17th fly-up tick's index, $1F: X = $117
    EXPECT_EQ(Get(r, "hover", "speed"), V{ 1 }); // Y per tick (its framecount step, 4, is in past_end)
    EXPECT_EQ(Get(r, "hover", "x"), V{ 0x118 });
    EXPECT_EQ(Get(r, "shake", "step"), V{ 1 });
    EXPECT_EQ(Get(r, "perch", "y"), V{ 0xA6 });
    EXPECT_EQ(Get(r, "perch", "x"), V{ 0x115 });
    EXPECT_EQ(Get(r, "fly_down", "speed"), V{ 2 });
    EXPECT_EQ(Get(r, "spell", "tiles"), V{ 8 });
    EXPECT_EQ(Get(r, "spell", "second_at"), V{ 0x0A });
    EXPECT_EQ(Get(r, "spell", "third_at"), V{ 0x1E });
    EXPECT_EQ(Get(r, "spell", "end"), V{ 0x3C });
    EXPECT_EQ(Get(r, "spell", "flash_colour"), V{ 0x0EEE });
    EXPECT_EQ(Get(r, "spell", "flash_cram"), (V{ 0xC0000000, 0xC01E0000 }));
    EXPECT_EQ(Get(r, "path", "flap_step"), V{ 4 });
    // The paths: 15, each with its file's moves
    const std::vector<std::size_t> moves = { 16, 25, 39, 2, 5, 2, 1, 1, 1, 7, 1, 2, 104, 9, 7 };
    ASSERT_EQ(r.paths.size(), moves.size());
    for (std::size_t i = 0; i < moves.size(); ++i)
    {
        EXPECT_EQ(r.paths[i].moves.size(), moves[i]) << "PATH_" << i + 1;
    }
}

class FridayRoms : public ::testing::Test
{
protected:
    void SetUp() override
    {
        if (g_rom_paths.empty())
        {
            GTEST_SKIP() << "No ROMs: pass them on the command line, or set LANDSTALKER_BEHAVIOUR_ROMS";
        }
    }
};

class FridayDisassembly : public ::testing::Test
{
protected:
    void SetUp() override
    {
        if (g_asm_paths.empty())
        {
            GTEST_SKIP() << "No disassembly: pass its main .asm file on the command line";
        }
    }
};

} // namespace

TEST_F(FridayRoms, EachRelease)
{
    std::map<std::string, std::string> yaml;
    for (const auto& path : g_rom_paths)
    {
        SCOPED_TRACE(path);
        const SpriteData sd(Rom{ std::filesystem::path(path) });
        const auto rules = sd.GetFridayRules();
        ASSERT_TRUE(rules) << sd.GetFridayRulesError();
        EXPECT_TRUE(sd.GetFridayRulesError().empty());
        CheckStock(*rules);
        yaml[path] = sd.GetFridayRulesYaml();
    }
    for (const auto& [path, text] : yaml)
    {
        EXPECT_EQ(text, yaml.begin()->second) << path;
    }
}

TEST_F(FridayRoms, YamlRoundTripAndRefusals)
{
    const Rom rom{ std::filesystem::path(g_rom_paths.front()) };
    SpriteData sd(rom);
    const auto rules = *sd.GetFridayRules();
    const auto text = sd.GetFridayRulesYaml();
    std::string error;
    ASSERT_TRUE(sd.ApplyFridayRulesYaml(text, &error)) << error;
    EXPECT_EQ(*sd.GetFridayRules(), rules);
    EXPECT_FALSE(sd.HasBeenModified());
    EXPECT_TRUE(Contains(text, "past_end: [")) << text;
    EXPECT_TRUE(Contains(text, "table: [-3, -7, -10, -12, -13, -14, -15, -16]")) << text;
    EXPECT_TRUE(Contains(text, "  - start: {y: 168, x: 448}\n    moves:\n      - {steps: 5, x: 416, y: 176}\n")) << text;

    const auto refused = [&](const std::string& yaml, const std::string& reason)
    {
        std::string why;
        EXPECT_FALSE(sd.ApplyFridayRulesYaml(yaml, &why)) << reason;
        EXPECT_TRUE(Contains(why, reason)) << why;
        EXPECT_EQ(*sd.GetFridayRules(), rules);
    };
    auto edit = [&](const std::string& from, const std::string& to)
    {
        auto t = text;
        const auto at = t.find(from);
        EXPECT_NE(at, std::string::npos) << from;
        return at == std::string::npos ? t : t.replace(at, from.size(), to);
    };
    // A read-only value: the code's bytes past the table
    refused(edit("past_end: [12,", "past_end: [13,"), "sway.past_end is read-only");
    // A quick count past 8
    refused(edit("fly_down:\n  speed: 0x2", "fly_down:\n  speed: 0x9"), "fly_down.speed");
    // A path's steps past $7FFF (a negative word ends the path)
    refused(edit("{steps: 5,", "{steps: 32768, x: 0, y: 0}\n      - {steps: 5,"), "at most 0x7FFF");
    // An unknown key, a missing section
    refused(edit("shake:\n  step: 0x1", "shake:\n  step: 0x1\n  speed: 1"), "unknown key 'speed'");
    refused(edit("shake:\n  step: 0x1\n", ""), "lack 'shake'");
    // A signed byte past its range
    refused(edit("table: [-3,", "table: [-300,"), "sway.table");
    // Not a word
    refused(edit("start: {y: 168,", "start: {y: 65536,"), "a word is 0 to 0xFFFF");
    // A path too few (the last one cut), or one too many (the last one twice): the game has 15
    const auto last = text.rfind("\n  - start:");
    ASSERT_NE(last, std::string::npos);
    refused(text.substr(0, last + 1), "can't be added or removed");
    refused(text + text.substr(last + 1), "can't be added or removed");
}

TEST_F(FridayRoms, WritesIntoTheRom)
{
    for (const auto& path : g_rom_paths)
    {
        SCOPED_TRACE(path);
        const Rom rom{ std::filesystem::path(path) };
        SpriteData sd(rom);
        auto rules = *sd.GetFridayRules();
        // Unchanged: no Friday writes
        sd.RefreshPendingWrites(rom);
        for (const auto& [name, bytes] : sd.GetPendingWrites())
        {
            EXPECT_FALSE(Contains(name, "Code@") && Contains(name, "Friday")) << name;
            EXPECT_NE(name, RomLabels::Friday::SWAY_TABLE_SECTION);
        }
        // Values (one used in three places), the table, a path's words and its number of moves
        Put(rules, "fly_up", "y", { 0xC0 });
        Put(rules, "sprite", "tile", { 0xC7E0 });
        Put(rules, "spell", "sound", { 0x21 });
        Put(rules, "spell", "flash_cram", { 0xC0000000, 0xC0020000 });
        Put(rules, "sway", "table", { -2, -7, -10, -12, -13, -14, -15, 5 });
        rules.paths[0].y = 0x77;
        rules.paths[0].moves[3] = { 0x10, 0x150, 0x90 };
        rules.paths[12].moves.pop_back();
        ASSERT_TRUE(sd.SetFridayRules(rules)) << *sd.CheckFridayRules(rules);
        EXPECT_EQ(*sd.GetFridayRules(), rules);
        EXPECT_TRUE(sd.HasBeenModified());
        sd.RefreshPendingWrites(rom);
        std::size_t operand_writes = 0;
        for (const auto& [name, bytes] : sd.GetPendingWrites())
        {
            operand_writes += Contains(name, "Friday") && Contains(name, "Code@");
        }
        EXPECT_EQ(operand_writes, 6u); // fly_up.y; the tile three times; the sound; flash_cram's second long
        Rom out(rom);
        sd.InjectIntoRom(out);
        const SpriteData back(out);
        ASSERT_TRUE(back.GetFridayRules()) << back.GetFridayRulesError();
        EXPECT_EQ(*back.GetFridayRules(), rules);
    }
}

TEST_F(FridayRoms, PatchedCodeHasNoRules)
{
    const Rom rom{ std::filesystem::path(g_rom_paths.front()) };
    Rom patched(rom);
    // UpdateFridayAnimation's dispatch: cmpi.b #$10 becomes #$11
    const uint32_t at = rom.get_section(RomLabels::Friday::UPDATE_CODE).begin + 4 + 6 + 4 + 8 + 4 + 8 + 4 + 3;
    ASSERT_EQ(rom.read<uint8_t>(at), 0x10);
    patched.write<uint8_t>(0x11, at);
    const SpriteData sd(patched);
    EXPECT_FALSE(sd.GetFridayRules());
    EXPECT_TRUE(Contains(sd.GetFridayRulesError(), "UpdateFridayAnimation")) << sd.GetFridayRulesError();
    // And no rules can be set into it
    EXPECT_TRUE(SpriteData(patched).CheckFridayRules(SpriteData(rom).GetFridayRules()));
}

// A release's ROM: 2 MiB
constexpr std::uintmax_t STOCK_ROM_SIZE = 0x200000;

TEST_F(FridayDisassembly, ReadsAsTheRom)
{
    for (const auto& path : g_asm_paths)
    {
        SCOPED_TRACE(path);
        const SpriteData sd{ std::filesystem::path(path) };
        ASSERT_TRUE(sd.GetFridayRules()) << sd.GetFridayRulesError();
        CheckStock(*sd.GetFridayRules());
        // The built ROM beside it, when it is the stock layout the ROM reader's sections name (an
        // expanded build's 4 MiB .bin isn't: its data moved, SpriteData can't read it as a ROM)
        const auto bin = std::filesystem::path(path).replace_extension(".bin");
        if (std::filesystem::exists(bin) && std::filesystem::file_size(bin) == STOCK_ROM_SIZE)
        {
            const SpriteData rom{ Rom{ bin } };
            EXPECT_EQ(sd.GetFridayRulesYaml(), rom.GetFridayRulesYaml());
        }
    }
}

TEST_F(FridayDisassembly, SavesInPlace)
{
    const std::filesystem::path main = g_asm_paths.front();
    const auto code = std::string("code/misc/fridayanimation.asm");
    const auto original = ReadText(main.parent_path() / code);
    const auto temp = std::filesystem::temp_directory_path() / "friday_tests_disasm";
    std::filesystem::remove_all(temp);
    std::filesystem::create_directories(temp);
    {
        // Unchanged: the code file as it was
        SpriteData sd{ main };
        ASSERT_TRUE(sd.Save(temp));
        EXPECT_EQ(ReadText(temp / code), original);
    }
    auto rules = *SpriteData{ main }.GetFridayRules();
    Put(rules, "perch", "x", { 0x116 });
    Put(rules, "spell", "sound", { 0x21 });
    Put(rules, "sway", "table", { -3, -7, -10, -12, -13, -14, -15, -17 });
    rules.paths[3].moves[1].steps = 0x0C;
    {
        SpriteData sd{ main };
        ASSERT_TRUE(sd.SetFridayRules(rules));
        ASSERT_TRUE(sd.Save(temp));
    }
    // Only the changed lines differ
    const auto written = ReadText(temp / code);
    std::istringstream a(written), b(original);
    std::string la, lb;
    std::vector<std::string> changed;
    while (std::getline(a, la) && std::getline(b, lb))
    {
        if (la != lb)
        {
            changed.push_back(la);
        }
    }
    ASSERT_EQ(changed.size(), 3u) << written;
    EXPECT_TRUE(Contains(changed[0], "-$11")) << changed[0];
    EXPECT_TRUE(Contains(changed[1], "#$0116")) << changed[1];
    EXPECT_TRUE(Contains(changed[2], "dc.w SND_") && !Contains(changed[2], "SND_FridayMagic")) << changed[2]; // $21's name
    // Read back from the saved copy over the disassembly
    for (const auto& entry : std::filesystem::directory_iterator(main.parent_path()))
    {
        const auto name = entry.path().filename().string();
        if (entry.is_directory() && name != "code" && name != "assets_packed")
        {
            continue;
        }
        if (entry.is_regular_file() && entry.path().extension() != ".asm" && name != "build.yaml")
        {
            continue;
        }
        std::filesystem::copy(entry.path(), temp / name, std::filesystem::copy_options::recursive | std::filesystem::copy_options::skip_existing);
    }
    const SpriteData back{ temp / main.filename() };
    ASSERT_TRUE(back.GetFridayRules()) << back.GetFridayRulesError();
    EXPECT_EQ(*back.GetFridayRules(), rules);
    std::filesystem::remove_all(temp);
}

int main(int argc, char** argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    Labels::InitDefaults();
    std::vector<std::string> paths(argv + 1, argv + argc);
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
    }
    for (const auto& p : paths)
    {
        (std::filesystem::path(p).extension() == ".asm" ? g_asm_paths : g_rom_paths).push_back(p);
    }
    return RUN_ALL_TESTS();
}
