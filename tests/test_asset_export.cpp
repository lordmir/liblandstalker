#include <gtest/gtest.h>
#include <landstalker/main/AssetImport.h>
#include <landstalker/main/AssetExport.h>
#include <landstalker/main/ArchiveRules.h>
#include <landstalker/main/GameData.h>
#include <landstalker/main/Rom.h>
#include <landstalker/main/RomLabels.h>
#include <landstalker/main/RoomData.h>
#include <landstalker/misc/Labels.h>
#include <yaml-cpp/yaml.h>
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace Landstalker;

TEST(AssetExportTest, RejectsUnloadedProjects)
{
    EXPECT_THROW(AssetExport(nullptr, nullptr), std::runtime_error);
    EXPECT_THROW(AssetExport(std::make_shared<GameData>(), nullptr), std::runtime_error);
}

TEST(AssetExportTest, EmptyLuaManifest)
{
    const auto manifest = YAML::Load(ArchiveRules::DefaultManifest());
    EXPECT_EQ(manifest["api"].as<int>(), ArchiveRules::LUA_API);
    EXPECT_EQ(manifest["limits"]["instructions"].as<uint64_t>(), ArchiveRules::DEFAULT_INSTRUCTIONS);
    EXPECT_EQ(manifest["limits"]["memory"].as<uint64_t>(), ArchiveRules::DEFAULT_MEMORY);
    EXPECT_TRUE(manifest["modules"].IsSequence());
    EXPECT_EQ(manifest["modules"].size(), 0u);
    EXPECT_TRUE(manifest["variables"].IsMap());
}

TEST(AssetExportTest, FullAndLazyReadsIncludePendingEdits)
{
    const auto path = std::getenv("LANDSTALKER_ROM_PATH");
    if (!path || !*path) GTEST_SKIP();
    Labels::InitDefaults();
    Rom rom(path);
    auto game = std::make_shared<GameData>(rom);
    const AssetExport assets(game, &rom);
    game->GetStringData()->SetString(StringData::Type::MAIN, 0, L"Edited");
    ASSERT_TRUE(game->HasBeenModified());

    std::map<std::string, std::vector<uint8_t>> lazy;
    auto collect = [&](const auto& name, const auto& bytes) { lazy[name] = bytes; };
    EXPECT_FALSE(assets.Produce("unknown", collect));
    for (const auto* name : {"strings/main.txt", "manifest.yaml", "lua/lua.yaml", "graphics/fonts/MainFont.png"})
    {
        ASSERT_TRUE(assets.Produce(name, collect));
        EXPECT_TRUE(lazy.count(name));
    }
    const auto& text = lazy.at("strings/main.txt");
    EXPECT_EQ(std::string(text.begin(), text.end()).find("Edited\n"), 0u);
    std::set<std::string> seen;
    const auto warnings = assets.Export([&](const auto& name, const auto& bytes) {
        EXPECT_TRUE(seen.insert(name).second) << name;
        if (lazy.count(name))
        {
            EXPECT_EQ(bytes, lazy.at(name)) << name;
            lazy.erase(name);
        }
    });
    EXPECT_TRUE(lazy.empty());
    EXPECT_TRUE(warnings.empty());
    EXPECT_TRUE(seen.count("rooms/rooms.yaml"));
    EXPECT_TRUE(seen.count("sound/instruments.yaml"));
    EXPECT_TRUE(game->HasBeenModified());
}

TEST(AssetExportTest, UnknownScreenIsLeftOutWithAWarning)
{
    const auto path = std::getenv("LANDSTALKER_ROM_PATH");
    if (!path || !*path) GTEST_SKIP();
    Labels::InitDefaults();
    Rom rom(path);
    rom.write<uint8_t>(0xFF, rom.get_section(RomLabels::Lithograph::CODE).begin);
    const AssetExport assets(std::make_shared<GameData>(rom), &rom);
    const auto left_out = assets.GetLeftOutScreens();
    ASSERT_EQ(left_out.size(), 1u);
    EXPECT_EQ(left_out[0].screen, "lithograph");

    std::map<std::string, std::string> files;
    const auto collect = [&](const auto& name, const auto& bytes) { files[name] = std::string(bytes.begin(), bytes.end()); };
    const auto warnings = assets.Export(collect);
    ASSERT_EQ(warnings.size(), 1u);
    EXPECT_EQ(warnings[0], ArchiveRules::LeftOutWarning(left_out[0]));
    EXPECT_NE(warnings[0].find("the lithograph"), std::string::npos);
    EXPECT_NE(warnings[0].find("DisplayLithograph"), std::string::npos);
    EXPECT_FALSE(files.count("screens/lithograph.yaml"));
    EXPECT_FALSE(files.count("graphics/pictures/Lithograph.png"));
    EXPECT_TRUE(files.count("screens/islandmap.yaml"));
    EXPECT_TRUE(files.count("graphics/pictures/Title3.png"));
    const std::string manifest = files.at("manifest.yaml");
    const auto listed = YAML::Load(manifest)["left_out"];
    ASSERT_EQ(listed.size(), 1u);
    EXPECT_EQ(listed[0]["screen"].as<std::string>(), "lithograph");
    EXPECT_EQ(listed[0]["reason"].as<std::string>(), left_out[0].reason);
    // The same read on its own
    files.clear();
    ASSERT_TRUE(assets.Produce("manifest.yaml", collect));
    EXPECT_EQ(files.at("manifest.yaml"), manifest);
}

// Known code whose plane isn't where a picture can be drawn: that screen's reason, not the archive's
TEST(AssetExportTest, LithographPlaneThatIsntVramIsLeftOut)
{
    const auto path = std::getenv("LANDSTALKER_ROM_PATH");
    if (!path || !*path) GTEST_SKIP();
    Labels::InitDefaults();
    Rom rom(path);
    ScreenRules rules;
    rules.RomLoad(rom);
    const auto plane = rules.GetOperandBytes(rom).at(RomLabels::Lithograph::CODE + ".plane");
    ASSERT_EQ(plane.size(), 1u);
    rom.write<uint8_t>(0x02, plane[0].first);
    const AssetExport assets(std::make_shared<GameData>(rom), &rom);
    std::vector<ArchiveRules::LeftOutScreen> left_out;
    ASSERT_NO_THROW(left_out = assets.GetLeftOutScreens());
    ASSERT_EQ(left_out.size(), 1u);
    EXPECT_EQ(left_out[0].screen, "lithograph");
    EXPECT_NE(left_out[0].reason.find("VRAM"), std::string::npos) << left_out[0].reason;
    EXPECT_TRUE(assets.Produce("manifest.yaml", [](const auto&, const auto&) {}));
}

TEST(AssetExportTest, AssemblyEffectLayoutsFollowLabels)
{
    const auto path = std::getenv("LANDSTALKER_DISASM_PATH");
    if (!path || !*path) GTEST_SKIP();
    const std::filesystem::path project(path);
    if (std::filesystem::exists(project / "metadata/rom_assets.csv") &&
        !std::filesystem::exists(project / "assets_packed"))
        GTEST_SKIP() << "Disassembly assets have not been extracted";
    Labels::InitDefaults();
    auto game = std::make_shared<GameData>(project / "landstalker_us.asm");
    const AssetExport assets(game, nullptr);
    std::map<std::string, int> heights;
    ASSERT_TRUE(assets.Produce("graphics/effects/sword/GaiaSwordGfx.yaml",
        [&](const std::string& name, const auto& bytes) {
            if (name.find("graphics/effects/sword/") == 0 && name.find(".yaml") != std::string::npos)
                heights[name] = YAML::Load(std::string(bytes.begin(), bytes.end()))["tile_height"].as<int>();
        }));
    for (const auto* name : {"MagicSwordGfx", "ThunderSwordGfx", "IceSwordGfx"})
        EXPECT_EQ(heights.at(std::string("graphics/effects/sword/") + name + ".yaml"), 48) << name;
    for (const auto* name : {"GaiaSwordGfx", "CoinFallGfx"})
        EXPECT_EQ(heights.at(std::string("graphics/effects/sword/") + name + ".yaml"), 32) << name;
}

// The disassembly's SetRoomPal (D's code/maps/mapload.asm): the same rules, and colour 1 written as
// its move.w's operand, only that line changing
TEST(AssetExportTest, AssemblyRoomPaletteRules)
{
    const auto path = std::getenv("LANDSTALKER_DISASM_PATH");
    if (!path || !*path) GTEST_SKIP();
    const std::filesystem::path project(path);
    if (std::filesystem::exists(project / "metadata/rom_assets.csv") &&
        !std::filesystem::exists(project / "assets_packed"))
        GTEST_SKIP() << "Disassembly assets have not been extracted";
    Labels::InitDefaults();
    RoomData rd(project / "landstalker_us.asm");
    ASSERT_TRUE(rd.GetRoomPaletteRules().has_value()) << rd.GetRoomPaletteRulesError();
    EXPECT_EQ(rd.GetRoomPaletteRules()->colour1, 0xCCC);
    std::string error;
    ASSERT_TRUE(rd.ApplyRoomPaletteRulesYaml("lit_palette: LabrynthLitPal\nfixed_colours: {0: 0, 1: 0xAAA, 15: 0}\n", &error)) << error;
    const auto out = std::filesystem::temp_directory_path() / "landstalker_room_palette_rules";
    std::filesystem::remove_all(out);
    ASSERT_TRUE(rd.Save(out));
    const auto read = [](const std::filesystem::path& file) {
        std::ifstream in(file, std::ios::binary);
        std::vector<std::string> lines;
        for (std::string line; std::getline(in, line);) lines.push_back(line);
        return lines;
    };
    const auto before = read(project / RomLabels::Rooms::ROOM_MUSIC_CODE_FILE);
    const auto after = read(out / RomLabels::Rooms::ROOM_MUSIC_CODE_FILE);
    ASSERT_EQ(before.size(), after.size());
    std::vector<std::string> changed;
    for (std::size_t i = 0; i < before.size(); ++i)
        if (before[i] != after[i]) changed.push_back(after[i]);
    ASSERT_EQ(changed.size(), 1u);
    EXPECT_NE(changed[0].find("move.w\t#$0AAA,(g_Pal0Base+2).l"), std::string::npos) << changed[0];
    // The flag tables, unedited, are written as they were read: in the game's order, not by room
    for (const auto& file : { RomLabels::Rooms::LANTERN_ROOM_FILE, RomLabels::Rooms::LIFESTOCK_SOLD_FLAGS_FILE })
    {
        const auto table = [](const std::filesystem::path& at) {
            std::ifstream in(at, std::ios::binary);
            return std::vector<char>(std::istreambuf_iterator<char>(in), {});
        };
        const auto written = table(out / file);
        EXPECT_GT(written.size(), 8u) << file;
        EXPECT_TRUE(written == table(project / file)) << file;
    }
    std::filesystem::remove_all(out);
}

TEST(AssetImportTest, RequiresManifest)
{
    EXPECT_THROW(AssetImport(AssetImport::Files{}), std::runtime_error);
}

TEST(AssetImportTest, ImportsEditsAndPreservesUnknownFiles)
{
    const auto path = std::getenv("LANDSTALKER_ROM_PATH");
    if (!path || !*path) GTEST_SKIP();
    Labels::InitDefaults();
    Rom rom(path);
    auto game = std::make_shared<GameData>(rom);
    const AssetExport current(game, &rom);
    AssetImport::Files files;
    auto collect = [&](const auto& name, const auto& bytes) { files[name] = bytes; };
    static_cast<void>(current.Export(collect));
    auto& text = files.at("strings/main.txt");
    text.erase(text.begin(), std::find(text.begin(), text.end(), '\n'));
    const std::string edit = "Imported";
    text.insert(text.begin(), edit.begin(), edit.end());
    files["extra.bin"] = {0, 255};
    AssetImport project(files);
    project.Apply(game, &rom);
    const auto strings = game->GetStringData();
    EXPECT_EQ(strings->GetString(StringData::Type::MAIN, 0), L"Imported");
    EXPECT_EQ(project.Preserved(), std::set<std::string>{"extra.bin"});
    auto snapshot = project.Capture(current);
    const auto original = std::move(files);
    files.clear();
    project.Write(snapshot, collect);
    EXPECT_TRUE(files == original);
    strings->SetString(StringData::Type::MAIN, 1, L"Edited");
    EXPECT_TRUE(project.Modified(current));
    snapshot = project.Capture(current);
    project.Write(snapshot, collect);
    EXPECT_NE(files.at("strings/main.txt"), original.at("strings/main.txt"));
    EXPECT_EQ(files.at("extra.bin"), original.at("extra.bin"));
    project.Saved(std::move(snapshot));
    EXPECT_FALSE(project.Modified(current));
}

// An archive made without a static screen (manifest.yaml's left_out) is a project like any other: over
// the game it was made from, and over one that has the screen, it is saved as it was, without the screen
// and with its list
TEST(AssetImportTest, ArchiveWithAScreenLeftOutStaysAsItIs)
{
    const auto path = std::getenv("LANDSTALKER_ROM_PATH");
    if (!path || !*path) GTEST_SKIP();
    Labels::InitDefaults();
    Rom whole_rom(path);
    Rom changed_rom(path);
    changed_rom.write<uint8_t>(0xFF, changed_rom.get_section(RomLabels::Lithograph::CODE).begin);
    AssetImport::Files original;
    const auto warnings = AssetExport(std::make_shared<GameData>(changed_rom), &changed_rom)
        .Export([&](const auto& name, const auto& bytes) { original[name] = bytes; });
    ASSERT_EQ(warnings.size(), 1u);
    const auto& manifest = original.at("manifest.yaml");
    ASSERT_EQ(YAML::Load(std::string(manifest.begin(), manifest.end()))["left_out"].size(), 1u);
    ASSERT_FALSE(original.count("screens/lithograph.yaml"));
    ASSERT_TRUE(original.count("screens/layout.yaml"));
    for (Rom* rom : {&changed_rom, &whole_rom})
    {
        const bool whole = rom == &whole_rom;
        auto game = std::make_shared<GameData>(*rom);
        const AssetExport current(game, rom);
        AssetImport project(original);
        ASSERT_NO_THROW(project.Apply(game, rom)) << whole;
        // (Over the whole game, the layout without the lithograph's entry is the archive's own)
        EXPECT_EQ(project.Preserved(), whole ? std::set<std::string>{"screens/layout.yaml"} : std::set<std::string>{}) << whole;
        EXPECT_FALSE(project.Modified(current)) << whole;
        AssetImport::Files saved;
        project.Write(project.Capture(current), [&](const auto& name, const auto& bytes) { saved[name] = bytes; });
        EXPECT_TRUE(saved == original) << whole;
        EXPECT_FALSE(saved.count("screens/lithograph.yaml")) << whole;
    }
}

namespace {

// The ROMs: LANDSTALKER_BEHAVIOUR_ROMS' (path-list separated; .asm entries left out), else
// LANDSTALKER_ROM_PATH
std::vector<std::string> RomPaths()
{
    std::vector<std::string> paths;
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
            if (!item.empty() && std::filesystem::path(item).extension() != ".asm")
            {
                paths.push_back(item);
            }
        }
    }
    else if (const char* rom = std::getenv("LANDSTALKER_ROM_PATH"); rom && *rom)
    {
        paths.emplace_back(rom);
    }
    return paths;
}

std::string AsText(const std::vector<uint8_t>& bytes)
{
    return std::string(bytes.cbegin(), bytes.cend());
}

std::vector<uint8_t> AsBytes(const std::string& text)
{
    return std::vector<uint8_t>(text.cbegin(), text.cend());
}

// The text with one change (from there once)
std::string Changed(std::string text, const std::string& from, const std::string& to)
{
    const auto at = text.find(from);
    EXPECT_NE(at, std::string::npos) << from << " in " << text;
    if (at != std::string::npos)
    {
        text.replace(at, from.size(), to);
    }
    return text;
}

// The addresses in section whose bytes differ
std::vector<uint32_t> Differ(const Rom& a, const Rom& b, const std::string& section)
{
    std::vector<uint32_t> differ;
    const auto s = a.get_section(section);
    for (uint32_t at = s.begin; at < s.end; ++at)
    {
        if (a.read<uint8_t>(at) != b.read<uint8_t>(at))
        {
            differ.push_back(at);
        }
    }
    return differ;
}

} // namespace

// SetRoomPal's data: the lit palette (graphics/palettes/LabrynthLitPal.yaml) and rooms/
// room_palettes.yaml exported, imported and written back byte-exact; the lantern and Life Stock
// flag tables keep the game's order through an edit; the rules' read-only parts refused
TEST(AssetImportTest, LanternPaletteRoundTrips)
{
    const auto paths = RomPaths();
    if (paths.empty()) GTEST_SKIP();
    Labels::InitDefaults();
    namespace L = RomLabels::Rooms;
    for (const auto& path : paths)
    {
        SCOPED_TRACE(path);
        const Rom rom(path);
        auto game = std::make_shared<GameData>(rom);
        const AssetExport current(game, &rom);
        AssetImport::Files files;
        static_cast<void>(current.Export([&](const auto& name, const auto& bytes) { files[name] = bytes; }));
        const std::string pal_file = "graphics/palettes/" + L::PALETTE_LANTERN + ".yaml";
        ASSERT_TRUE(files.count(pal_file));
        ASSERT_TRUE(files.count("rooms/room_palettes.yaml"));
        const auto pal = YAML::Load(AsText(files.at(pal_file)));
        EXPECT_EQ(pal["slots"].as<std::vector<int>>(), (std::vector<int>{ 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14 }));
        ASSERT_EQ(pal["colours"].size(), 13u);
        const std::string rules = AsText(files.at("rooms/room_palettes.yaml"));
        const auto node = YAML::Load(rules);
        EXPECT_EQ(node["lit_palette"].as<std::string>(), L::PALETTE_LANTERN);
        EXPECT_EQ(node["fixed_colours"][0].as<int>(), 0);
        EXPECT_EQ(node["fixed_colours"][1].as<int>(), 0xCCC);
        EXPECT_EQ(node["fixed_colours"][15].as<int>(), 0);
        EXPECT_NE(rules.find("fixed_colours: {0: 0x000, 1: 0xCCC, 15: 0x000}"), std::string::npos) << rules;
        // The lazy path gives the same files
        for (const auto& name : { pal_file, std::string("rooms/room_palettes.yaml") })
        {
            AssetImport::Files lazy;
            ASSERT_TRUE(current.Produce(name, [&](const auto& n, const auto& bytes) { lazy[n] = bytes; })) << name;
            ASSERT_TRUE(lazy.count(name)) << name;
            EXPECT_EQ(lazy.at(name), files.at(name)) << name;
        }

        // Unchanged: nothing applied, nothing to write
        {
            auto same = std::make_shared<GameData>(rom);
            AssetImport project(files);
            project.Apply(same, &rom);
            EXPECT_FALSE(same->GetRoomData()->HasBeenModified());
        }

        // Edited: the lit palette's first colour, colour 1, a lantern flag and a Life Stock flag
        // (each table's fourth entry, whose room isn't the table's fourth by number)
        const uint32_t lantern_table = rom.get_section(L::LANTERN_ROOM_FLAGS_SECTION).begin;
        const uint32_t lifestock_table = rom.get_section(L::LIFESTOCK_SOLD_FLAGS_SECTION).begin;
        const uint16_t lantern_room = rom.read<uint16_t>(lantern_table + 12);
        const uint16_t lifestock_room = rom.read<uint16_t>(lifestock_table + 12);
        auto edited = files;
        auto colours = pal["colours"].as<std::vector<std::string>>();
        const std::string first = colours.front();
        const std::string other = first == "#000000" ? "#242424" : "#000000";
        edited[pal_file] = AsBytes(Changed(AsText(files.at(pal_file)), "\"" + first + "\"", "\"" + other + "\""));
        edited["rooms/room_palettes.yaml"] = AsBytes(Changed(rules, "1: 0xCCC", "1: 0xAAA"));
        auto changed = std::make_shared<GameData>(rom);
        AssetImport project(edited);
        project.Apply(changed, &rom);
        const auto rd = changed->GetRoomData();
        ASSERT_TRUE(rd->GetRoomPaletteRules().has_value());
        EXPECT_EQ(rd->GetRoomPaletteRules()->colour1, 0xAAA);
        ASSERT_TRUE(rd->HasLanternFlag(lantern_room));
        ASSERT_TRUE(rd->HasLifestockSaleFlag(lifestock_room));
        rd->SetLanternFlag(lantern_room, static_cast<uint16_t>(rd->GetLanternFlag(lantern_room) + 0x10));
        rd->SetLifestockSaleFlag(lifestock_room, static_cast<uint16_t>(rd->GetLifestockSaleFlag(lifestock_room) + 0x10));
        Rom copy(rom);
        rd->RefreshPendingWrites(copy);
        ASSERT_TRUE(rd->WillFitInRom(copy));
        rd->InjectIntoRom(copy);
        const uint32_t lit = rom.get_section(L::PALETTE_LANTERN).begin;
        const uint32_t code = rom.get_section(L::SET_ROOM_PAL_CODE).begin;
        EXPECT_EQ(Differ(rom, copy, L::PALETTE_LANTERN), (std::vector<uint32_t>{ lit, lit + 1 }));
        EXPECT_EQ(Differ(rom, copy, L::SET_ROOM_PAL_CODE), (std::vector<uint32_t>{ code + 0x42, code + 0x43 }));
        EXPECT_EQ(copy.read<uint16_t>(code + 0x42), 0x0AAA);
        // Only the flag's high byte (flag >> 3) of each entry; the other entries where they were
        EXPECT_EQ(Differ(rom, copy, L::LANTERN_ROOM_FLAGS_SECTION), (std::vector<uint32_t>{ lantern_table + 14 }));
        EXPECT_EQ(Differ(rom, copy, L::LIFESTOCK_SOLD_FLAGS_SECTION), (std::vector<uint32_t>{ lifestock_table + 14 }));
        // Read back
        const RoomData again(copy);
        ASSERT_TRUE(again.GetRoomPaletteRules().has_value());
        EXPECT_EQ(again.GetRoomPaletteRules()->colour1, 0xAAA);
        EXPECT_EQ(again.GetRoomPaletteRules(), rd->GetRoomPaletteRules());

        // Colour 1 alone is an edit, until it is saved
        {
            auto lone = files;
            lone["rooms/room_palettes.yaml"] = AsBytes(Changed(rules, "1: 0xCCC", "1: 0xAAA"));
            auto target = std::make_shared<GameData>(rom);
            AssetImport(lone).Apply(target, &rom);
            EXPECT_TRUE(target->GetRoomData()->HasBeenModified());
            Rom saved(rom);
            target->GetRoomData()->RefreshPendingWrites(saved);
            ASSERT_TRUE(target->GetRoomData()->InjectIntoRom(saved));
            EXPECT_FALSE(target->GetRoomData()->HasBeenModified());
            EXPECT_EQ(saved.read<uint16_t>(code + 0x42), 0x0AAA);
            EXPECT_EQ(target->GetRoomData()->GetRoomPaletteRules()->colour1, 0xAAA);
        }
        // A flag taken from one room and given to one new to its table: the others stay in their order,
        // the new one after them
        const auto entries = [](const Rom& from, const std::string& section) {
            std::vector<std::pair<uint16_t, uint16_t>> table;
            for (uint32_t at = from.get_section(section).begin; from.read<uint16_t>(at) != 0xFFFF; at += 4)
            {
                table.emplace_back(from.read<uint16_t>(at), from.read<uint16_t>(at + 2));
            }
            return table;
        };
        {
            constexpr uint16_t NEW_ROOM = 5, LANTERN_FLAG = 0x1A3, LIFESTOCK_FLAG = 0x1A4;
            RoomData given(rom);
            ASSERT_FALSE(given.HasLanternFlag(NEW_ROOM) || given.HasLifestockSaleFlag(NEW_ROOM));
            given.ClearLanternFlag(lantern_room);
            given.SetLanternFlag(NEW_ROOM, LANTERN_FLAG);
            given.SetLifestockSaleFlag(lifestock_room, 0xFFFF);
            given.SetLifestockSaleFlag(NEW_ROOM, LIFESTOCK_FLAG);
            Rom written(rom);
            given.RefreshPendingWrites(written);
            ASSERT_TRUE(given.WillFitInRom(written));
            given.InjectIntoRom(written);
            for (const auto& [section, room, flag] : { std::tuple{ L::LANTERN_ROOM_FLAGS_SECTION, lantern_room, LANTERN_FLAG },
                                                       std::tuple{ L::LIFESTOCK_SOLD_FLAGS_SECTION, lifestock_room, LIFESTOCK_FLAG } })
            {
                auto expected = entries(rom, section);
                ASSERT_EQ(expected.at(3).first, room) << section;
                expected.erase(expected.begin() + 3);
                expected.emplace_back(NEW_ROOM, static_cast<uint16_t>((flag >> 3) << 8 | (flag & 7)));
                EXPECT_EQ(entries(written, section), expected) << section;
            }
            const RoomData back(written);
            EXPECT_EQ(back.GetLanternFlag(NEW_ROOM), LANTERN_FLAG);
            EXPECT_EQ(back.GetLifestockSaleFlag(NEW_ROOM), LIFESTOCK_FLAG);
            EXPECT_FALSE(back.HasLanternFlag(lantern_room) || back.HasLifestockSaleFlag(lifestock_room));
        }
        // A flag only taken: the others still in their order
        {
            RoomData taken(rom);
            taken.ClearLanternFlag(lantern_room);
            Rom written(rom);
            taken.RefreshPendingWrites(written);
            ASSERT_TRUE(taken.WillFitInRom(written));
            taken.InjectIntoRom(written);
            auto expected = entries(rom, L::LANTERN_ROOM_FLAGS_SECTION);
            expected.erase(expected.begin() + 3);
            EXPECT_EQ(entries(written, L::LANTERN_ROOM_FLAGS_SECTION), expected);
        }
        // Rooms moved and deleted (the table's fourth): each entry goes with its room, in the same order
        {
            const auto count = static_cast<std::size_t>(game->GetRoomData()->GetRoomCount());
            for (const auto& [mapping, gone] : { std::pair{ MakeRoomMoveMap(count, 5, 700), false },
                                                 std::pair{ MakeRoomDeleteMap(count, lantern_room), true } })
            {
                RoomData moved_rooms(rom);
                moved_rooms.RemapRooms(mapping);
                Rom written(rom);
                moved_rooms.RefreshPendingWrites(written);
                moved_rooms.InjectIntoRom(written);
                for (const auto& section : { L::LANTERN_ROOM_FLAGS_SECTION, L::LIFESTOCK_SOLD_FLAGS_SECTION })
                {
                    std::vector<std::pair<uint16_t, uint16_t>> expected;
                    for (const auto& [room, flag] : entries(rom, section))
                    {
                        if (!IsRoomDeleted(mapping, room))
                        {
                            expected.emplace_back(RemapRoom(mapping, room), flag);
                        }
                    }
                    EXPECT_EQ(entries(written, section), expected) << section << (gone ? ", a room deleted" : ", a room moved");
                }
            }
        }

        // Refused, naming why: another lit palette, a read-only colour, an unknown key, colour 1
        // that isn't a Mega Drive colour
        const auto refused = [&](const std::string& text) -> std::string {
            auto bad = files;
            bad["rooms/room_palettes.yaml"] = AsBytes(text);
            auto target = std::make_shared<GameData>(rom);
            try
            {
                AssetImport(bad).Apply(target, &rom);
            }
            catch (const std::exception& e)
            {
                return e.what();
            }
            return "";
        };
        EXPECT_NE(refused(Changed(rules, "lit_palette: LabrynthLitPal", "lit_palette: RoomPal01")).find("lit_palette is read-only"),
            std::string::npos);
        EXPECT_NE(refused(Changed(rules, "0: 0x000", "0: 0x222")).find("colours 0 and 15 are read-only"), std::string::npos);
        EXPECT_NE(refused(rules + "dark: 1\n").find("unknown key 'dark'"), std::string::npos);
        EXPECT_NE(refused(Changed(rules, "1: 0xCCC", "1: 0xCCD")).find("isn't a Mega Drive colour"), std::string::npos);
        EXPECT_NE(refused("lit_palette: LabrynthLitPal\n").find("lack 'fixed_colours'"), std::string::npos);

        // SetRoomPal's lea elsewhere: no rules, saying why
        Rom moved(rom);
        moved.write<uint16_t>(static_cast<uint16_t>(rom.read<uint16_t>(code + 6) + 2), code + 6);
        const RoomData elsewhere(moved);
        EXPECT_FALSE(elsewhere.GetRoomPaletteRules().has_value());
        EXPECT_NE(elsewhere.GetRoomPaletteRulesError().find("lea addresses"), std::string::npos) << elsewhere.GetRoomPaletteRulesError();
    }
}

namespace {

// A PNG's palette (PLTE), 0xRRGGBB
std::vector<uint32_t> PngPalette(const std::vector<uint8_t>& png)
{
    const auto u32 = [&](std::size_t at) {
        return static_cast<uint32_t>(png.at(at)) << 24 | png.at(at + 1) << 16 | png.at(at + 2) << 8 | png.at(at + 3);
    };
    std::vector<uint32_t> palette;
    for (std::size_t at = 8; at + 12 <= png.size(); at += 12 + u32(at))
    {
        if (std::string(png.cbegin() + at + 4, png.cbegin() + at + 8) == "PLTE")
        {
            for (std::size_t i = 0; i < u32(at); i += 3)
            {
                palette.push_back(u32(at + 8 + i) >> 8);
            }
        }
    }
    return palette;
}

// A colour's three steps (0-7) as the engine shows them: 30 each
uint32_t Shown(uint32_t r, uint32_t g, uint32_t b)
{
    return (r * 30) << 16 | (g * 30) << 8 | b * 30;
}

uint32_t Shown(const Palette::Colour& c)
{
    return Shown(c.GetR() / 36, c.GetG() / 36, c.GetB() / 36);
}

} // namespace

// The palettes written into the sheets' and bitmaps' PNGs (previews): the asset's usual palette as
// the engine shows it, 30 a step (white is 210), not liblandstalker's 36; those of no palette are
// black to white, as ever. A static screen's picture has its screen's 64 slots, 30 a step too (which
// colours they are is the engine's screen_pictures_test's)
TEST(AssetExportTest, PngPalettesAreTheEnginesColours)
{
    const auto paths = RomPaths();
    if (paths.empty()) GTEST_SKIP();
    Labels::InitDefaults();
    for (const auto& path : paths)
    {
        SCOPED_TRACE(path);
        const Rom rom(path);
        auto game = std::make_shared<GameData>(rom);
        const AssetExport current(game, &rom);
        AssetImport::Files files;
        static_cast<void>(current.Export([&](const auto& name, const auto& bytes) { files[name] = bytes; }));
        std::size_t sheets = 0, coloured = 0, grey = 0, whites = 0, pictures = 0;
        for (const auto& [name, bytes] : files)
        {
            if (name.size() < 4 || name.compare(name.size() - 4, 4, ".png") != 0)
            {
                continue;
            }
            SCOPED_TRACE(name);
            const auto info = YAML::Load(AsText(files.at(name.substr(0, name.size() - 4) + ".yaml")));
            const auto shown = PngPalette(bytes);
            if (name.rfind("graphics/sprites/", 0) == 0)
            {
                int id = -1;
                for (const auto& block : info)
                {
                    if (block.second["sprite_id"])
                    {
                        id = block.second["sprite_id"].as<int>();
                    }
                }
                ASSERT_GE(id, 0);
                ASSERT_EQ(shown.size(), 16u);
                const auto gd = game->GetGraphicsData();
                const auto palette = id == 0 ? gd->GetPlayerPalette()->GetData() : game->GetSpriteData()->GetSpriteDisplayPalette(static_cast<uint8_t>(id));
                for (uint8_t slot = 0; slot < 16; ++slot)
                {
                    // (The player's armour and sword have slots 11-14)
                    if (id != 0 || slot < 11 || slot > 14)
                    {
                        EXPECT_EQ(shown[slot], Shown(palette->GetColour(slot))) << "slot " << int(slot);
                    }
                    EXPECT_EQ((shown[slot] & 0xFF) % 30 + (shown[slot] >> 8 & 0xFF) % 30 + (shown[slot] >> 16) % 30, 0u) << "slot " << int(slot);
                    whites += shown[slot] == 0xD2D2D2;
                }
                ++sheets;
                continue;
            }
            if (name.rfind("graphics/pictures/", 0) == 0)
            {
                ASSERT_EQ(shown.size(), 64u);
                for (std::size_t i = 0; i < shown.size(); ++i)
                {
                    EXPECT_EQ((shown[i] & 0xFF) % 30 + (shown[i] >> 8 & 0xFF) % 30 + (shown[i] >> 16) % 30, 0u) << "slot " << i;
                }
                ++pictures;
                continue;
            }
            if (!info["preview_palette"])
            {
                for (std::size_t i = 0; i < shown.size(); ++i)
                {
                    EXPECT_EQ(shown[i], static_cast<uint32_t>(255 * i / (shown.size() - 1)) * 0x010101u) << i;
                }
                ++grey;
                continue;
            }
            // The slots its palette file lists, in their steps
            const auto palette = YAML::Load(AsText(files.at("graphics/palettes/" + info["preview_palette"].as<std::string>() + ".yaml")));
            std::map<int, uint32_t> slots;
            for (std::size_t i = 0; i < palette["slots"].size(); ++i)
            {
                const uint32_t rgb = static_cast<uint32_t>(std::stoul(palette["colours"][i].as<std::string>().substr(1), nullptr, 16));
                slots[palette["slots"][i].as<int>()] = Shown((rgb >> 16) / 36, (rgb >> 8 & 0xFF) / 36, (rgb & 0xFF) / 36);
            }
            std::size_t checked = 0;
            for (std::size_t i = 0; i < shown.size(); ++i)
            {
                const int slot = info["colour_indices"] ? info["colour_indices"][i].as<int>() : static_cast<int>(i);
                if (slots.count(slot))
                {
                    EXPECT_EQ(shown[i], slots.at(slot)) << "value " << i;
                    ++checked;
                }
                EXPECT_EQ((shown[i] & 0xFF) % 30 + (shown[i] >> 8 & 0xFF) % 30 + (shown[i] >> 16) % 30, 0u) << "value " << i;
            }
            EXPECT_GT(checked, 0u);
            ++coloured;
        }
        EXPECT_GT(sheets, 100u);
        EXPECT_GT(coloured, 30u);
        EXPECT_GT(grey, 0u);
        EXPECT_GT(whites, 0u);
        EXPECT_EQ(pictures, 8u);
    }
}
