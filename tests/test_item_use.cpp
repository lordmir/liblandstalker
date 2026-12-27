// Item use (ItemUse.h, ItemUseCode.h): the strict YAML of items/use/ItemNNN.yaml and
// items/item_use.yaml, and reading and writing them in each release's code.
//
// The ROM cases run on the ROMs given on the command line (item_use_tests us.bin eur.bin ...), or
// in LANDSTALKER_BEHAVIOUR_ROMS (paths separated by ':', ';' on Windows), or LANDSTALKER_ROM_PATH;
// skipped otherwise. An argument ending in .asm is a disassembly's main file (landstalker_us.asm):
// its item-use files are read with the same templates and must give what the ROM of the same name
// (landstalker_us.bin, beside it) gives.

#include <landstalker/items/ItemUse.h>
#include <landstalker/items/ItemUseCode.h>
#include <landstalker/main/AsmFile.h>
#include <landstalker/main/Rom.h>
#include <landstalker/main/RomLabels.h>
#include <landstalker/main/ScriptData.h>
#include <landstalker/main/SpriteData.h>
#include <landstalker/misc/Labels.h>

#include <gtest/gtest.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>

using namespace Landstalker;
namespace I = Landstalker::ItemUse;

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

const I::RoomNames& Rooms()
{
    static const I::RoomNames rooms = I::RoomNames::Numbered();
    return rooms;
}

I::Names Plain()
{
    I::Names n;
    n.rooms = Rooms();
    return n;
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

// An item file with this Pre (and Post) body
std::string Item(int id, const std::string& pre, const std::string& post = "")
{
    std::string s = "Index: " + std::to_string(id) + "\nPre:\n" + pre;
    if (!post.empty())
    {
        s += "Post:\n" + post;
    }
    return s;
}

// The whole set as text, by file
std::map<std::string, std::string> Files(const I::ItemUseData& data)
{
    return I::AllToYaml(data, Plain());
}

std::string Text(const I::ItemUseData& data)
{
    std::string out;
    for (const auto& [path, text] : Files(data))
    {
        out += "# " + path + "\n" + text;
    }
    return out;
}

} // namespace

// ---------------------------------------------------------------------------------------------
// The YAML

TEST(ItemUseYaml, ReadsAndWritesEveryStep)
{
    const std::string text = Item(44,
        "  Do:\n"
        "    - message: 0x1C\n"
        "    - let: {roll: {random: 20}}\n"
        "    - if: {local: roll, max: 7}\n"
        "      then:\n"
        "        - inflict: {local: roll, mask: 3}\n"
        "      else:\n"
        "        - if: {local: roll, max: 11}\n"
        "          then:\n"
        "            - health: {add: 0xFFFF}\n"
        "          else:\n"
        "            - set_item: {item: {table: bonus, index: {local: roll, plus: -12}}, count: 9}\n"
        "    - consume\n"
        "    - succeed\n"
        "  Data:\n"
        "    bonus: [0x00, 0x14, 0x13, 0x2D, 0x12, 0x15, 0x2E, 0x16, 0x00, 0x00]\n");
    const auto e = I::FromYaml(text, Rooms(), "Item044.yaml");
    EXPECT_EQ(I::FromYaml(I::ToYaml(e, Plain()), Rooms()), e);
    ASSERT_TRUE(e.pre);
    EXPECT_EQ(e.pre->steps.size(), 5u);
    EXPECT_EQ(e.pre->data.at("bonus").size(), 10u);
    // As the archive writes it: a flag in three hex digits, the format's other values as given
    const auto idol = I::FromYaml(Item(49, "  Do:\n    - require: {flags: {clear: [6]}}\n    - succeed: post\n",
                                       "  Do:\n    - sound: 0x59\n    - tile_swap: 0\n    - wait: 31\n    - set_flag: 6\n"),
                                  Rooms(), "Item049.yaml");
    const std::string written = I::ToYaml(idol, Plain());
    EXPECT_TRUE(Contains(written, "    - require: {flags: {clear: [0x006]}}\n")) << written;
    EXPECT_TRUE(Contains(written, "    - set_flag: 0x006")) << written;
    EXPECT_TRUE(Contains(written, "    - wait: 31\n")) << written;
}

TEST(ItemUseYaml, ContextsRefuseTheirSteps)
{
    // A Pre must end in an exit on every path
    EXPECT_TRUE(Contains(Refusal([] { I::FromYaml(Item(0, "  Do:\n    - consume\n"), Rooms()); }), "exit"));
    // No room loads in a Pre (the menu is shown)
    EXPECT_FALSE(Refusal([] { I::FromYaml(Item(0, "  Do:\n    - load_room: {display: fade_in, bell: false}\n    - succeed\n"), Rooms()); })
                     .empty());
    // No exits in a Post
    EXPECT_FALSE(Refusal([] { I::FromYaml(Item(0, "  Do:\n    - succeed: post\n", "  Do:\n    - succeed\n"), Rooms()); }).empty());
    // A Post that no Pre arms never runs
    EXPECT_FALSE(Refusal([] { I::FromYaml(Item(0, "  Do:\n    - succeed\n", "  Do:\n    - set_flag: 0x10\n"), Rooms()); }).empty());
    // light_room only straight after lantern: unlit's require
    EXPECT_FALSE(Refusal([] { I::FromYaml(Item(26, "  Do:\n    - light_room\n    - succeed\n"), Rooms()); }).empty());
    // A local before its let
    EXPECT_FALSE(Refusal([] { I::FromYaml(Item(1, "  Do:\n    - if: {local: roll, max: 3}\n      then: [fail]\n    - succeed\n"), Rooms()); })
                     .empty());
    // Unknown keys, an id past $7E
    EXPECT_FALSE(Refusal([] { I::FromYaml(Item(0, "  Do:\n    - succeed\n") + "Extra: 1\n", Rooms()); }).empty());
    EXPECT_FALSE(Refusal([] { I::FromYaml(Item(0x7F, "  Do:\n    - succeed\n"), Rooms()); }).empty());
    // Two bodies
    EXPECT_FALSE(Refusal([] { I::FromYaml(Item(0, "  Do:\n    - succeed\n  Lua: |\n    item.succeed()\n"), Rooms()); }).empty());
}

// ---------------------------------------------------------------------------------------------
// The ROMs

namespace {

class ItemUseRoms : public ::testing::Test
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

Rom Patched(const Rom& rom, const std::vector<std::pair<uint32_t, std::vector<uint8_t>>>& patches)
{
    Rom out(rom);
    for (const auto& [address, bytes] : patches)
    {
        out.write_array(bytes, address);
    }
    return out;
}

// Whether the release's whistle tests FLAG_EINSTEIN_WHISTLE_USED (FIX_WHISTLE_CHECK): US, EUR, DE, FR
bool HasWhistleFix(const std::string& path)
{
    const auto name = std::filesystem::path(path).stem().string();
    return !Contains(name, "_jp") && !Contains(name, "_beta");
}

const std::vector<int64_t> PRE_IDS = { 0x00, 0x12, 0x13, 0x14, 0x15, 0x18, 0x1A, 0x1B, 0x1C, 0x20, 0x24, 0x27, 0x29, 0x2B, 0x2C, 0x2D, 0x2E,
    0x2F, 0x30, 0x31, 0x32, 0x35, 0x36 };
const std::vector<int64_t> POST_IDS = { 0x1B, 0x20, 0x2B, 0x31, 0x32, 0x36 };

} // namespace

TEST_F(ItemUseRoms, EachReleaseReadsTheGame)
{
    std::optional<std::string> first_fixed, first_unfixed;
    for (const auto& path : g_rom_paths)
    {
        SCOPED_TRACE(path);
        const Rom rom{ std::filesystem::path(path) };
        I::RomCode code;
        const auto data = I::ReadRom(rom, &code);
        std::vector<int64_t> pre, post;
        for (const auto& [id, e] : data.entries)
        {
            pre.push_back(id);
            if (e.post) post.push_back(id);
        }
        EXPECT_EQ(pre, PRE_IDS);
        EXPECT_EQ(post, POST_IDS);
        // The whistle's flag test is the release's
        const auto& whistle = data.entries.at(0x20);
        EXPECT_EQ(code.pre.at(0x20).shape, HasWhistleFix(path) ? "Pre032" : "Pre032-FIX_WHISTLE_CHECK");
        EXPECT_EQ(Contains(I::ToYaml(whistle, Plain()), "flags: {clear: [0x130]}"), HasWhistleFix(path));
        // The module
        EXPECT_EQ(data.module.nothing_happened, 0x16);
        ASSERT_EQ(data.module.menu_text.size(), 3u);
        EXPECT_EQ(data.module.menu_text[0].item, 0x30);
        ASSERT_TRUE(data.module.menu_text[0].explored);
        EXPECT_EQ(data.module.menu_text[0].explored->flags, 643);
        EXPECT_EQ(data.module.menu_text[0].explored->divisor, 642);
        EXPECT_EQ(data.module.helpers.at("ekeeke_heal").after, "Item000");
        EXPECT_EQ(data.module.tests.at("lantern").after, "Item026");
        EXPECT_EQ(data.module.tests.at("life_stock_nearby").values.at("Slots"), 15);
        ASSERT_EQ(data.module.unreachable.size(), 1u);
        EXPECT_EQ(data.module.unreachable[0].after, "Item028");
        EXPECT_EQ(data.module.unreachable[0].size, 20);
        // Unchanged: nothing to write
        EXPECT_TRUE(I::EncodeRom(rom, data).empty());
        // The files read back the same
        EXPECT_EQ(I::AllFromYaml(Files(data), Rooms()), data);
        // Every release but the whistle's test is the same
        auto same = data;
        same.entries.erase(0x20);
        auto& ref = HasWhistleFix(path) ? first_fixed : first_unfixed;
        if (!ref)
        {
            ref = Text(same);
        }
        EXPECT_EQ(Text(same), *ref);
        if (const char* out = std::getenv("ITEM_USE_DUMP"))
        {
            std::ofstream(std::string(out) + "/" + std::filesystem::path(path).stem().string() + ".yaml") << Text(data);
        }
    }
    if (first_fixed && first_unfixed)
    {
        EXPECT_EQ(*first_fixed, *first_unfixed);
    }
}

TEST_F(ItemUseRoms, ValueEditsRoundTrip)
{
    for (const auto& path : g_rom_paths)
    {
        SCOPED_TRACE(path);
        const Rom rom{ std::filesystem::path(path) };
        auto data = I::ReadRom(rom);
        // EkeEke's sound, Detox's cure (confusion instead), the Logs' square, the bonus table,
        // the Shortcake's dialogue, the module's values
        data.entries.at(0x00).pre = I::PassFromYaml("Do:\n  - call: {helper: ekeeke_heal}\n  - consume\n  - sound: 0x33\n  - succeed\n",
            I::Context::PRE, Rooms());
        data.entries.at(0x12).pre = I::PassFromYaml("Do:\n  - require: {player: {status: {any_bits: 0x08}}}\n  - consume\n"
                                                    "  - set: {status: {poison: false}}\n  - sound: 0x5A\n  - succeed\n", I::Context::PRE, Rooms());
        auto logs = I::ToYaml(data.entries.at(0x2F), Plain());
        logs.replace(logs.find("x: [0x2C, 0x2D]"), 15, "x: [0x30, 0x31]");
        data.entries.at(0x2F) = I::FromYaml(logs, Rooms());
        data.entries.at(0x2C).pre->data.at("bonus")[3] = 0x21;
        data.module.nothing_happened = 0x17;
        data.module.helpers.at("ekeeke_heal").steps[0].operand.at_least = 0x0500;
        data.module.tests.at("life_stock_nearby").values.at("Slots") = 10;
        data.module.menu_text[0].explored->cap = 99;
        data.module.menu_text[2].string = 0x30;
        const auto patches = I::EncodeRom(rom, data);
        EXPECT_FALSE(patches.empty());
        const Rom edited = Patched(rom, patches);
        const auto back = I::ReadRom(edited);
        EXPECT_EQ(Text(back), Text(data));
        // And back again: the original bytes
        const Rom restored = Patched(edited, I::EncodeRom(edited, I::ReadRom(rom)));
        EXPECT_EQ(restored.read_array<uint8_t>(0, static_cast<uint32_t>(rom.size())), rom.read_array<uint8_t>(0, static_cast<uint32_t>(rom.size())));
    }
}

TEST_F(ItemUseRoms, StructuralEditsAreRefused)
{
    const Rom rom{ std::filesystem::path(g_rom_paths.front()) };
    const auto data = I::ReadRom(rom);
    const auto refused = [&](const std::function<void(I::ItemUseData&)>& edit, const std::string& says)
    {
        auto d = data;
        edit(d);
        const auto why = Refusal([&] { I::EncodeRom(rom, d); });
        EXPECT_TRUE(Contains(why, says)) << why;
    };
    // A new handler, a removed one, a Post added
    refused([](I::ItemUseData& d) { d.entries[0x34] = d.entries.at(0x24); d.entries[0x34].index = 0x34; }, "new handler");
    refused([](I::ItemUseData& d) { d.entries.erase(0x24); }, "is gone");
    // A Lua body
    refused([](I::ItemUseData& d) { d.entries.at(0x24).pre->steps.clear(); d.entries.at(0x24).pre->lua = "item.succeed()\n"; }, "Lua");
    // Another shape: the Spell Book not consumed
    refused([](I::ItemUseData& d) { d.entries.at(0x24 + 0).pre->steps.insert(d.entries.at(0x24).pre->steps.begin(), d.entries.at(0x24).pre->steps.front()); },
        "Item036");
    // A tie the code holds: the Logs' square must start on an even cell
    refused([](I::ItemUseData& d)
        {
            auto t = I::ToYaml(d.entries.at(0x2F), Plain());
            t.replace(t.find("x: [0x2C, 0x2D]"), 15, "x: [0x2D, 0x2E]");
            d.entries.at(0x2F) = I::FromYaml(t, Rooms());
        }, "2x2");
    // The module's places
    refused([](I::ItemUseData& d) { d.module.unreachable.clear(); }, "Unreachable");
    refused([](I::ItemUseData& d) { d.module.helpers.at("ekeeke_heal").steps[0].operand.number = 2; }, "shift");
    refused([](I::ItemUseData& d) { d.module.menu_text[0].explored->cap = 200; }, "moveq");
}

// ItemProperties[63] ($00 $3F $00 $01) has no entity type: an edit of another item's properties
// writes the 64-record table back whole, record 63 as the ROM has it
TEST_F(ItemUseRoms, ItemProperties63SurvivesWriteBack)
{
    for (const auto& path : g_rom_paths)
    {
        SCOPED_TRACE(path);
        const Rom rom(path);
        SpriteData spd(rom);
        const auto section = rom.get_section(RomLabels::Sprites::ITEM_PROPERTIES_SECTION);
        ASSERT_EQ(section.size(), 64u * 4u);
        const auto original = rom.read_array<uint8_t>(section.begin, section.size());
        EXPECT_EQ(std::vector<uint8_t>(original.begin() + 63 * 4, original.end()), (std::vector<uint8_t>{ 0x00, 0x3F, 0x00, 0x01 }));
        auto props = spd.GetItemProperties(0xC0);
        props.price = static_cast<uint16_t>(props.price + 10);
        spd.SetItemProperties(0xC0, props);
        spd.RefreshPendingWrites(rom);
        bool found = false;
        for (const auto& [name, bytes] : spd.GetPendingWrites())
        {
            if (name == RomLabels::Sprites::ITEM_PROPERTIES_SECTION)
            {
                found = true;
                ASSERT_EQ(bytes->size(), original.size());
                EXPECT_EQ(std::vector<uint8_t>(bytes->begin() + 63 * 4, bytes->end()), std::vector<uint8_t>(original.begin() + 63 * 4, original.end()));
                EXPECT_NE(std::vector<uint8_t>(bytes->begin(), bytes->begin() + 4), std::vector<uint8_t>(original.begin(), original.begin() + 4));
            }
        }
        EXPECT_TRUE(found);
    }
}

TEST_F(ItemUseRoms, ScriptDataWritesValueEdits)
{
    const Rom rom{ std::filesystem::path(g_rom_paths.front()) };
    ScriptData sd(rom);
    ASSERT_TRUE(sd.GetItemUseData()) << sd.GetItemUseDataError();
    EXPECT_EQ(*sd.GetItemUseData(), I::ReadRom(rom));
    EXPECT_FALSE(sd.HasBeenModified());
    auto files = sd.GetItemUseYaml(Plain());
    auto& dahl = files.at("items/use/Item045.yaml");
    const auto at = dahl.find("sound: 0x5A");
    ASSERT_NE(at, std::string::npos);
    dahl.replace(at, 11, "sound: 0x5B");
    std::string error;
    ASSERT_TRUE(sd.ApplyItemUseYaml(files, Rooms(), &error)) << error;
    EXPECT_TRUE(sd.HasBeenModified());
    sd.RefreshPendingWrites(rom);
    std::size_t writes = 0;
    for (const auto& [name, bytes] : sd.GetPendingWrites())
    {
        writes += name.compare(0, 8, "ItemUse@") == 0;
    }
    EXPECT_EQ(writes, 1u);
    Rom out(rom);
    sd.InjectIntoRom(out);
    EXPECT_EQ(I::ReadRom(out), I::AllFromYaml(files, Rooms()));
    // A refused file stays out
    files.at("items/use/Item045.yaml") += "Colour: 3\n";
    EXPECT_FALSE(sd.ApplyItemUseYaml(files, Rooms(), &error));
    EXPECT_TRUE(Contains(error, "Colour")) << error;
    // A structural edit: refused as the ROM's code is written
    auto structural = *sd.GetItemUseData();
    structural.entries.erase(0x2D);
    ASSERT_TRUE(sd.SetItemUseData(structural));
    EXPECT_THROW(sd.RefreshPendingWrites(rom), std::runtime_error);
}

// ---------------------------------------------------------------------------------------------
// The disassembly

namespace {

struct Disassembly
{
    std::filesystem::path main;
    I::AsmFiles files;
    I::AsmPaths paths;
    std::map<std::string, std::string> defines;
    I::BuildOptions options;
};

Disassembly Load(const std::string& path)
{
    Disassembly d;
    d.main = path;
    const auto dir = d.main.parent_path();
    for (const auto& p : { d.paths.dispatch, d.paths.pre_table, d.paths.post_table, d.paths.use1, d.paths.use2, d.paths.post_use, d.paths.menu })
    {
        d.files[p] = ReadText(dir / p);
    }
    d.defines = AsmFile::LoadDefines(path, dir, RomLabels::DEFINES_SECTION);
    d.options = I::ReadBuildOptions(ReadText(d.main), std::filesystem::exists(dir / "build.yaml") ? ReadText(dir / "build.yaml") : "",
        d.main.filename().string());
    return d;
}

class ItemUseDisassembly : public ::testing::Test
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

TEST_F(ItemUseDisassembly, ReadsAsTheRom)
{
    for (const auto& path : g_asm_paths)
    {
        SCOPED_TRACE(path);
        const auto d = Load(path);
        const auto data = I::ReadAsm(d.files, d.paths, d.defines, d.options);
        const auto bin = std::filesystem::path(path).replace_extension(".bin");
        if (std::filesystem::exists(bin))
        {
            const Rom rom{ bin };
            EXPECT_EQ(Text(data), Text(I::ReadRom(rom)));
            EXPECT_EQ(data, I::ReadRom(rom));
        }
        // Unchanged: the same text
        EXPECT_EQ(I::WriteAsm(d.files, d.paths, data, d.defines, d.options), d.files);
    }
}

TEST_F(ItemUseDisassembly, ValueEditsAreWrittenInPlace)
{
    const auto d = Load(g_asm_paths.front());
    const auto data = I::ReadAsm(d.files, d.paths, d.defines, d.options);
    auto edited = data;
    edited.entries.at(0x00).pre = I::PassFromYaml("Do:\n  - call: {helper: ekeeke_heal}\n  - consume\n  - sound: 0x33\n  - succeed\n",
        I::Context::PRE, Rooms());
    edited.entries.at(0x2C).pre->data.at("bonus")[3] = 0x21;
    edited.module.nothing_happened = 0x17;
    edited.module.menu_text[0].explored->cap = 99;
    const auto files = I::WriteAsm(d.files, d.paths, edited, d.defines, d.options);
    EXPECT_EQ(I::ReadAsm(files, d.paths, d.defines, d.options), edited);
    // Only the changed lines differ
    std::size_t changed = 0;
    for (const auto& [path, text] : files)
    {
        std::istringstream a(text), b(d.files.at(path));
        std::string la, lb;
        while (std::getline(a, la) && std::getline(b, lb))
        {
            changed += la != lb;
        }
    }
    EXPECT_EQ(changed, 5u); // the sound, the table byte, NothingHappened's move, the cap's cmpi and moveq
    // And back: the original text
    const auto back = I::WriteAsm(files, d.paths, data, d.defines, d.options);
    for (const auto& [path, text] : back)
    {
        std::istringstream a(text), b(d.files.at(path));
        std::string la, lb;
        while (std::getline(a, la) && std::getline(b, lb))
        {
            EXPECT_EQ(la, lb) << path;
        }
    }
}

// ScriptData over a copy of the disassembly's item-use files: an unchanged save keeps every file
// (the text table no longer rewrites them), a value edit is spliced into its line, and an edit
// of both the data and the text table is refused before anything is written
// The disassembly's write-back of the same edit: items.bin's record 63 as it was
TEST_F(ItemUseDisassembly, ItemProperties63SurvivesWriteBack)
{
    const std::filesystem::path main = g_asm_paths.front();
    const auto file = main.parent_path() / RomLabels::Sprites::ITEM_PROPERTIES_FILE;
    std::ifstream in(file, std::ios::binary);
    const std::vector<uint8_t> original((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    ASSERT_EQ(original.size(), 64u * 4u);
    EXPECT_EQ(std::vector<uint8_t>(original.begin() + 63 * 4, original.end()), (std::vector<uint8_t>{ 0x00, 0x3F, 0x00, 0x01 }));
    const auto temp = std::filesystem::temp_directory_path() / "item_use_tests_items_bin";
    std::filesystem::remove_all(temp);
    std::filesystem::create_directories(temp);
    {
        SpriteData spd(main);
        auto props = spd.GetItemProperties(0xC0);
        props.price = static_cast<uint16_t>(props.price + 10);
        spd.SetItemProperties(0xC0, props);
        ASSERT_TRUE(spd.Save(temp));
    }
    std::ifstream back(temp / RomLabels::Sprites::ITEM_PROPERTIES_FILE, std::ios::binary);
    const std::vector<uint8_t> written((std::istreambuf_iterator<char>(back)), std::istreambuf_iterator<char>());
    ASSERT_EQ(written.size(), original.size());
    EXPECT_EQ(std::vector<uint8_t>(written.begin() + 63 * 4, written.end()), std::vector<uint8_t>(original.begin() + 63 * 4, original.end()));
    EXPECT_NE(std::vector<uint8_t>(written.begin(), written.begin() + 4), std::vector<uint8_t>(original.begin(), original.begin() + 4));
    std::filesystem::remove_all(temp);
}

TEST_F(ItemUseDisassembly, ScriptDataSaves)
{
    const std::filesystem::path main = g_asm_paths.front();
    const auto src = main.parent_path();
    const auto temp = std::filesystem::temp_directory_path() / "item_use_tests_disasm";
    std::filesystem::remove_all(temp);
    std::filesystem::create_directories(temp);
    for (const auto& entry : std::filesystem::directory_iterator(src))
    {
        const auto name = entry.path().filename().string();
        if (entry.is_directory() && (name == "code" || name == "assets_packed"))
        {
            std::filesystem::copy(entry.path(), temp / name, std::filesystem::copy_options::recursive);
        }
        else if (entry.is_regular_file() && entry.path().extension() == ".asm")
        {
            std::filesystem::copy(entry.path(), temp / name);
        }
        else if (entry.is_regular_file() && name == "build.yaml")
        {
            std::filesystem::copy(entry.path(), temp / name);
        }
    }
    const auto copy_main = temp / main.filename();
    const auto d = Load(copy_main.string());
    {
        ScriptData sd{ copy_main };
        ASSERT_TRUE(sd.GetItemUseData()) << sd.GetItemUseDataError();
        EXPECT_FALSE(sd.HasBeenModified());
        // An unchanged save writes none of the item files
        const auto stamp = std::filesystem::last_write_time(temp / d.paths.use1);
        sd.Save();
        EXPECT_EQ(std::filesystem::last_write_time(temp / d.paths.use1), stamp);
        for (const auto& [path, text] : d.files)
        {
            EXPECT_EQ(ReadText(temp / path), text) << path;
        }
        // A value edit
        auto data = *sd.GetItemUseData();
        data.entries.at(0x2D).pre->steps[2].value = 0x5B;
        ASSERT_TRUE(sd.SetItemUseData(data));
        sd.Save();
        EXPECT_EQ(I::ReadAsm(Load(copy_main.string()).files, d.paths, d.defines, d.options), data);
    }
    {
        // Both changed: refused before writing
        ScriptData sd{ copy_main };
        auto data = *sd.GetItemUseData();
        data.module.nothing_happened = 0x18;
        ASSERT_TRUE(sd.SetItemUseData(data));
        ASSERT_TRUE(sd.GetItemUse() && sd.GetItemUse()->IsValid());
        ItemUseTable table;
        auto use1 = d.files.at(d.paths.use1);
        use1.replace(use1.find("SND_HealthRecover2"), 18, "SND_HealthRecover1");
        ASSERT_TRUE(table.Parse(d.files.at(d.paths.pre_table), d.files.at(d.paths.post_table), use1, d.files.at(d.paths.use2),
            d.files.at(d.paths.post_use), d.defines));
        ASSERT_NE(table, *sd.GetItemUse());
        sd.SetItemUse(table);
        const auto before = Load(copy_main.string()).files;
        EXPECT_THROW(sd.Save(), std::runtime_error);
        EXPECT_EQ(Load(copy_main.string()).files, before);
    }
    {
        // The text table alone changed: written as text, the data's writer leaving it be
        ScriptData sd{ copy_main };
        ItemUseTable table;
        auto use1 = d.files.at(d.paths.use1);
        use1.replace(use1.find("SND_HealthRecover2"), 18, "SND_HealthRecover1");
        ASSERT_TRUE(table.Parse(d.files.at(d.paths.pre_table), d.files.at(d.paths.post_table), use1, d.files.at(d.paths.use2),
            d.files.at(d.paths.post_use), d.defines));
        sd.SetItemUse(table);
        sd.Save();
        // (the table's writer heads the file with its banner)
        const auto edited = use1.substr(0, use1.find("EkeEkeHealthRecover:"));
        ASSERT_NE(edited.find("SND_HealthRecover1"), std::string::npos);
        EXPECT_NE(ReadText(temp / d.paths.use1).find(edited), std::string::npos);
    }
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
