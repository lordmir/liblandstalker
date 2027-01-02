// The special floors' rules in SpriteData::PhysicsRules that the floors' handlers keep as code
// operands (floortypes.asm; physics.yaml floors.damage and floors.ice): the strict YAML, blocked_by
// optional for every floor (left out: the code has no compare, as the swamp's; 0: cmpi.b #0), the
// refusals; and (given ROMs or disassemblies: on the command line, or in LANDSTALKER_BEHAVIOUR_ROMS,
// path-list separated, or LANDSTALKER_ROM_PATH; skipped otherwise; an argument ending in .asm is a
// disassembly's main file) each release's floors read from its ROM's code and its disassembly's,
// the same in all; the ice's boots edited and written back into a copy of the ROM and of the
// disassembly and read again, the input playback's uses.ice (the rest of each ice handler) still
// read after it; patched code refused.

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
#include <sstream>
#include <string>
#include <vector>

using namespace Landstalker;
namespace LC = Landstalker::RomLabels::Combat;
using Physics = SpriteData::PhysicsRules;

namespace {

std::vector<std::string> g_paths;

// The stock floors, the same in every release
const Physics::FloorDamage SPIKES{0x10, 0x100, 6};
const Physics::FloorDamage SWAMP{0x19, 0x100, std::nullopt};
const Physics::FloorDamage LAVA{0x29, 0x500, 5};
const std::array<Physics::IceFloor, 4> ICE{{{0x2A, 8}, {0x2B, 8}, {0x2C, 8}, {0x2D, 8}}};

const std::string DAMAGE_YAML = "  damage:\n"
                                "    spikes: {floor: 0x10, strength: 0x100, blocked_by: 6}\n"
                                "    swamp: {floor: 0x19, strength: 0x100}\n"
                                "    lava: {floor: 0x29, strength: 0x500, blocked_by: 5}"; // a comment follows
const std::string ICE_YAML = "  ice:\n"
                             "    ne: {floor: 0x2a, blocked_by: 8}\n"
                             "    se: {floor: 0x2b, blocked_by: 8}\n"
                             "    sw: {floor: 0x2c, blocked_by: 8}\n"
                             "    nw: {floor: 0x2d, blocked_by: 8}"; // a comment follows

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

// The text with one change (from must be there once)
std::string Changed(std::string text, const std::string& from, const std::string& to)
{
    const auto at = text.find(from);
    EXPECT_NE(at, std::string::npos) << from;
    EXPECT_EQ(text.find(from, at + 1), std::string::npos) << from;
    return at == std::string::npos ? text : text.replace(at, from.size(), to);
}

// The disassembly's sources (code and assets_packed) and its main file, in a temporary directory
// removed when done
class Copy
{
public:
    explicit Copy(const std::filesystem::path& main_asm)
        : root(std::filesystem::temp_directory_path() / ("floors_tests_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())))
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

void ExpectStock(const SpriteData& data)
{
    ASSERT_TRUE(data.GetPhysicsRules()) << data.GetPhysicsRulesError();
    const auto& r = *data.GetPhysicsRules();
    EXPECT_EQ(r.spikes_damage, SPIKES);
    EXPECT_EQ(r.swamp_damage, SWAMP);
    EXPECT_EQ(r.lava_damage, LAVA);
    EXPECT_EQ(r.ice, ICE);
    const std::string yaml = data.GetPhysicsRulesYaml();
    EXPECT_NE(yaml.find(DAMAGE_YAML), std::string::npos) << yaml;
    EXPECT_NE(yaml.find(ICE_YAML), std::string::npos) << yaml;
    ASSERT_TRUE(data.GetInputPlaybackUses()) << data.GetInputPlaybackUsesError();
    EXPECT_EQ(data.GetInputPlaybackUses()->ice, (InputPlayback::Uses::Ways{0x36, 0x37, 0x38, 0x39}));
}

// The YAML's refusals and round trip, on the ROM's rules
void CheckYaml(const Rom& rom)
{
    const SpriteData data(rom);
    const std::string yaml = data.GetPhysicsRulesYaml();
    SpriteData edited(rom);
    std::string error;
    ASSERT_TRUE(edited.ApplyPhysicsRulesYaml(yaml, &error)) << error;
    EXPECT_EQ(edited.GetPhysicsRulesYaml(), yaml);
    // blocked_by 0 is a compare of 0 (no boots), not "nothing blocks"; any byte is taken
    ASSERT_TRUE(edited.ApplyPhysicsRulesYaml(Changed(yaml, "ne: {floor: 0x2a, blocked_by: 8}", "ne: {floor: 0x2a, blocked_by: 0}"), &error))
        << error;
    EXPECT_EQ(edited.GetPhysicsRules()->ice[0].blocked_by, std::optional<uint8_t>(0));
    ASSERT_TRUE(edited.ApplyPhysicsRulesYaml(Changed(yaml, "blocked_by: 6}", "blocked_by: 0}"), &error)) << error;
    EXPECT_EQ(edited.GetPhysicsRules()->spikes_damage.blocked_by, std::optional<uint8_t>(0));
    const std::vector<std::pair<std::pair<std::string, std::string>, std::string>> refused{
        // A compare the code doesn't have, or one it has left out
        {{"swamp: {floor: 0x19, strength: 0x100}", "swamp: {floor: 0x19, strength: 0x100, blocked_by: 0}"}, "Nothing blocks the swamp"},
        {{"lava: {floor: 0x29, strength: 0x500, blocked_by: 5}", "lava: {floor: 0x29, strength: 0x500}"}, "can't be left out"},
        {{"sw: {floor: 0x2c, blocked_by: 8}", "sw: {floor: 0x2c}"}, "HandleIceSW compares the boots: floors.ice.sw"},
        // The floor types are FloorTypeDispatch's
        {{"nw: {floor: 0x2d,", "nw: {floor: 0x2e,"}, "ice floors' types are read-only"},
        // Keys
        {{"    nw: {floor: 0x2d, blocked_by: 8}", ""}, "floors.ice lacks 'nw'"},
        {{"ne: {floor: 0x2a, blocked_by: 8}", "ne: {floor: 0x2a, blocked_by: 8, strength: 1}"}, "floors.ice.ne has an unknown key"},
        {{"blocked_by: 8}\n    se:", "blocked_by: 256}\n    se:"}, "floors.ice.ne.blocked_by"},
        {{"  ice:\n", "  snow:\n"}, "floors has an unknown key 'snow'"},
    };
    for (const auto& [change, why] : refused)
    {
        SCOPED_TRACE(change.first + " -> " + change.second);
        SpriteData refuse(rom);
        EXPECT_FALSE(refuse.ApplyPhysicsRulesYaml(Changed(yaml, change.first, change.second), &error));
        EXPECT_NE(error.find(why), std::string::npos) << error;
        EXPECT_EQ(refuse.GetPhysicsRulesYaml(), yaml);
    }
    // Two ways on one floor (with no original to compare the types to)
    Physics two = *data.GetPhysicsRules();
    two.ice[3].floor = two.ice[0].floor;
    EXPECT_TRUE(data.CheckPhysicsRules(two).has_value());
}

void CheckRom(const std::string& path)
{
    const Rom rom{path};
    const SpriteData data(rom);
    ExpectStock(data);
    CheckYaml(rom);

    // Written back: the ice's boots NE 8 -> 6 (Iron Boots), SW 8 -> 0, the spikes' 6 -> 0; only
    // the operands' low bytes change, the rest of each handler (uses.ice) still read the same
    SpriteData changed(rom);
    std::string error;
    std::string yaml = changed.GetPhysicsRulesYaml();
    yaml = Changed(yaml, "strength: 0x100, blocked_by: 6}", "strength: 0x100, blocked_by: 0}");
    yaml = Changed(yaml, "ne: {floor: 0x2a, blocked_by: 8}", "ne: {floor: 0x2a, blocked_by: 6}");
    yaml = Changed(yaml, "sw: {floor: 0x2c, blocked_by: 8}", "sw: {floor: 0x2c, blocked_by: 0}");
    ASSERT_TRUE(changed.ApplyPhysicsRulesYaml(yaml, &error)) << error;
    Rom copy(rom);
    changed.RefreshPendingWrites(copy);
    ASSERT_TRUE(changed.WillFitInRom(copy));
    changed.InjectIntoRom(copy);
    std::vector<uint32_t> differ;
    for (const auto* section : {&LC::ICE_NE_BOOTS_CODE, &LC::ICE_SE_BOOTS_CODE, &LC::ICE_SW_BOOTS_CODE, &LC::ICE_NW_BOOTS_CODE,
                                &LC::SPIKES_DAMAGE_CODE, &RomLabels::Sprites::PLAYBACK_ICE_NE_CODE})
    {
        const auto s = rom.get_section(*section);
        for (uint32_t a = s.begin; a < s.end; ++a)
        {
            if (rom.read<uint8_t>(a) != copy.read<uint8_t>(a))
            {
                differ.push_back(a);
            }
        }
    }
    EXPECT_EQ(differ, (std::vector<uint32_t>{rom.get_section(LC::ICE_NE_BOOTS_CODE).begin + 3, rom.get_section(LC::ICE_SW_BOOTS_CODE).begin + 3,
                                             rom.get_section(LC::SPIKES_DAMAGE_CODE).begin + 3}));
    EXPECT_EQ(copy.read<uint8_t>(rom.get_section(LC::ICE_NE_BOOTS_CODE).begin + 3), 6);
    const SpriteData again(copy);
    ASSERT_TRUE(again.GetPhysicsRules()) << again.GetPhysicsRulesError();
    EXPECT_EQ(again.GetPhysicsRulesYaml(), yaml);
    EXPECT_EQ(again.GetPhysicsRules()->ice[0].blocked_by, std::optional<uint8_t>(6));
    EXPECT_EQ(again.GetPhysicsRules()->ice[2].blocked_by, std::optional<uint8_t>(0));
    EXPECT_EQ(again.GetInputPlaybackUses(), data.GetInputPlaybackUses()) << again.GetInputPlaybackUsesError();
    // Unchanged: nothing differs
    {
        SpriteData same(rom);
        Rom unchanged(rom);
        same.RefreshPendingWrites(unchanged);
        same.InjectIntoRom(unchanged);
        const auto s = rom.get_section(LC::ICE_NE_BOOTS_CODE);
        EXPECT_EQ(unchanged.read_array<uint8_t>(s.begin, 0x78), rom.read_array<uint8_t>(s.begin, 0x78));
    }

    // Patched code: the beq.s elsewhere (not to the handler's rts), or another compare, refused
    // naming the handler; the input playback still reads its part
    for (const auto& [offset, value] : std::vector<std::pair<uint32_t, uint8_t>>{{9, 0x10}, {1, 0x79}})
    {
        Rom patched(rom);
        patched.write<uint8_t>(value, rom.get_section(LC::ICE_SE_BOOTS_CODE).begin + offset);
        const SpriteData p(patched);
        EXPECT_FALSE(p.GetPhysicsRules());
        EXPECT_NE(p.GetPhysicsRulesError().find("HandleIceSE"), std::string::npos) << p.GetPhysicsRulesError();
        EXPECT_TRUE(p.GetInputPlaybackUses()) << p.GetInputPlaybackUsesError();
    }
}

void CheckAsm(const std::string& path, const std::string& rom_yaml)
{
    const SpriteData data{std::filesystem::path(path)};
    ExpectStock(data);
    if (!rom_yaml.empty())
    {
        EXPECT_EQ(data.GetPhysicsRulesYaml(), rom_yaml);
    }
    if (std::filesystem::path(path).filename() != "landstalker_us.asm")
    {
        return;
    }
    // Written back into a copy: unchanged, the file as it was; NE's boots 8 -> 6 written as
    // ITM_IRONBOOTS, only that line, read back, uses.ice still read
    const Copy copy{std::filesystem::path(path)};
    const auto file = copy.root / RomLabels::Sprites::PLAYBACK_FLOOR_CODE_FILE;
    const std::string before = ReadText(file);
    {
        SpriteData same(copy.main);
        EXPECT_TRUE(same.Save(copy.root));
        EXPECT_EQ(ReadText(file), before);
    }
    SpriteData changed(copy.main);
    std::string error;
    const std::string yaml = Changed(data.GetPhysicsRulesYaml(), "ne: {floor: 0x2a, blocked_by: 8}", "ne: {floor: 0x2a, blocked_by: 6}");
    ASSERT_TRUE(changed.ApplyPhysicsRulesYaml(yaml, &error)) << error;
    EXPECT_TRUE(changed.Save(copy.root));
    const std::string after = ReadText(file);
    const auto ne = after.find("HandleIceNE:");
    ASSERT_NE(ne, std::string::npos);
    EXPECT_EQ(after.find("cmpi.b\t#ITM_IRONBOOTS,(g_EquippedBoots).l", ne), after.find("cmpi.b", ne)) << after.substr(ne, 200);
    EXPECT_NE(after.find("HandleIceSE:\n\t\tcmpi.b\t#ITM_SNOWSPIKES,(g_EquippedBoots).l"), std::string::npos);
    const SpriteData again(copy.main);
    ASSERT_TRUE(again.GetPhysicsRules()) << again.GetPhysicsRulesError();
    EXPECT_EQ(again.GetPhysicsRulesYaml(), yaml);
    EXPECT_EQ(again.GetInputPlaybackUses(), data.GetInputPlaybackUses()) << again.GetInputPlaybackUsesError();
    // A handler without its boots test is refused, naming it
    WriteText(file, Changed(before, "HandleIceNW:\n\t\tcmpi.b\t#ITM_SNOWSPIKES,(g_EquippedBoots).l\n\t\tbeq.s\t_iceNWDone\n", "HandleIceNW:\n"));
    const SpriteData without(copy.main);
    EXPECT_FALSE(without.GetPhysicsRules());
    EXPECT_NE(without.GetPhysicsRulesError().find("HandleIceNW"), std::string::npos) << without.GetPhysicsRulesError();
}

} // namespace

TEST(Floors, EachRelease)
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
            yaml[std::filesystem::path(path).stem().string()] = SpriteData(Rom{path}).GetPhysicsRulesYaml();
        }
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
