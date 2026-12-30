#include <gtest/gtest.h>
#include <landstalker/main/AssetExport.h>
#include <landstalker/main/ArchiveRules.h>
#include <landstalker/main/GameData.h>
#include <landstalker/misc/Labels.h>
#include <yaml-cpp/yaml.h>
#include <cstdlib>
#include <set>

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
    assets.Export([&](const auto& name, const auto& bytes) {
        EXPECT_TRUE(seen.insert(name).second) << name;
        if (lazy.count(name))
        {
            EXPECT_EQ(bytes, lazy.at(name)) << name;
            lazy.erase(name);
        }
    });
    EXPECT_TRUE(lazy.empty());
    EXPECT_TRUE(seen.count("rooms/rooms.yaml"));
    EXPECT_TRUE(seen.count("sound/instruments.yaml"));
    EXPECT_TRUE(game->HasBeenModified());
}

TEST(AssetExportTest, AssemblyEffectLayoutsFollowLabels)
{
    const auto path = std::getenv("LANDSTALKER_DISASM_PATH");
    if (!path || !*path) GTEST_SKIP();
    Labels::InitDefaults();
    auto game = std::make_shared<GameData>(std::filesystem::path(path) / "landstalker_us.asm");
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
