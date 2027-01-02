// The dialogue scripts (Dialogue.h, DialogueCode.h; the archive's dialogue/ files): given ROMs and
// disassemblies (on the command line, or in LANDSTALKER_BEHAVIOUR_ROMS, path-list separated;
// skipped otherwise; an argument ending in .asm is a disassembly's main file, its ROM beside it):
// - each disassembly reads as its ROM (the blob, the four tables, the four modules, the progress
//   lists, the rules, the articles), with no Raw code, and passes Check;
// - the YAML's canonical round trip, and its refusals (keys, FallsInto, Jump, locals, Save, Call,
//   the $3FF argument, a record's column);
// - the ROM: an unchanged write is nothing; a value edit (through the YAML) written and read back;
//   structural edits and values the code can't hold refused;
// - the disassembly: unchanged files kept; a value edit spliced into its lines; a structural edit
//   written whole; everything re-emitted reads back the same;
// - with LANDSTALKER_DISASM_BUILD naming an empty scratch folder (and wine with the disassembly's
//   tools/build/asm68k.exe): the archive form re-emitted and assembled gives the original ROM, and a
//   value edit's disassembly assembles to the ROM write-back's bytes, in each release.

#include <landstalker/dialogue/Dialogue.h>
#include <landstalker/dialogue/DialogueCode.h>
#include <landstalker/items/ItemUseCode.h>
#include <landstalker/main/AsmFile.h>
#include <landstalker/main/Rom.h>
#include <landstalker/main/RomLabels.h>
#include <landstalker/main/ScriptData.h>
#include <landstalker/misc/Labels.h>
#include <landstalker/misc/Utils.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace Landstalker;
namespace D = Landstalker::Dialogue;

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

bool Contains(const std::string& text, const std::string& part)
{
    return text.find(part) != std::string::npos;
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

D::Names Names()
{
    return D::Names::Default(D::RoomNames::Numbered());
}

std::map<std::string, std::string> Yaml(const D::DialogueData& d)
{
    return D::AllToYaml(d, Names());
}

// The first file that differs and its first differing line (a readable failure)
std::string FirstDifference(const D::DialogueData& a, const D::DialogueData& b)
{
    const auto x = Yaml(a);
    const auto y = Yaml(b);
    for (const auto& [path, text] : x)
    {
        const auto it = y.find(path);
        if (it == y.cend())
        {
            return path + " missing";
        }
        std::istringstream sa(text), sb(it->second);
        std::string la, lb;
        int line = 0;
        while (true)
        {
            const bool ga = static_cast<bool>(std::getline(sa, la));
            const bool gb = static_cast<bool>(std::getline(sb, lb));
            ++line;
            if (!ga && !gb)
            {
                break;
            }
            if (la != lb || ga != gb)
            {
                return path + " line " + std::to_string(line) + ": " + la + " | " + lb;
            }
        }
    }
    return "";
}

// "" if equal, else the first differing offset
std::string ByteDifference(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b)
{
    if (a.size() != b.size())
    {
        return "sizes " + std::to_string(a.size()) + " and " + std::to_string(b.size());
    }
    for (std::size_t i = 0; i < a.size(); ++i)
    {
        if (a[i] != b[i])
        {
            char text[64];
            std::snprintf(text, sizeof(text), "$%06X: %02X, %02X", static_cast<unsigned>(i), a[i], b[i]);
            return text;
        }
    }
    return "";
}

Rom Patched(const Rom& rom, const std::vector<std::pair<uint32_t, std::vector<uint8_t>>>& writes)
{
    Rom out(rom);
    for (const auto& [address, bytes] : writes)
    {
        for (std::size_t i = 0; i < bytes.size(); ++i)
        {
            out.write<uint8_t>(bytes[i], static_cast<uint32_t>(address + i));
        }
    }
    return out;
}

struct Disassembly
{
    std::filesystem::path main;
    D::AsmFiles files;
    D::AsmPaths paths;
    std::map<std::string, std::string> defines;
    D::BuildOptions options;
};

Disassembly Load(const std::string& path)
{
    Disassembly d;
    d.main = path;
    const auto dir = d.main.parent_path();
    d.paths = D::AsmPaths::FromMain(ReadText(d.main));
    for (const auto& p : d.paths.All())
    {
        d.files[p] = ReadText(dir / p);
    }
    d.defines = AsmFile::LoadDefines(d.main, dir, RomLabels::DEFINES_SECTION);
    d.options = ItemUse::ReadBuildOptions(ReadText(d.main), std::filesystem::exists(dir / "build.yaml") ? ReadText(dir / "build.yaml") : "",
        d.main.filename().string());
    return d;
}

D::DialogueData ReadAsm(const Disassembly& d, const D::AsmFiles& files)
{
    return D::ReadAsm(files, d.paths, d.defines, d.options);
}

// ---- Edits ----

// Values only, in every part of the data
D::DialogueData ValueEdit(D::DialogueData d)
{
    using K = D::Statement::Kind;
    for (auto& a : d.cutscenes)
    {
        if (a.kind == D::Action::Kind::SCRIPT)
        {
            a.script = static_cast<uint16_t>(a.script + 1);
            break;
        }
    }
    // A ScriptID entry pointed at an earlier entry's function (no function changes owner, so the
    // generated names stay)
    bool retargeted = false;
    for (std::size_t i = 1; i < d.characters.size() && !retargeted; ++i)
    {
        if (d.characters[i].kind != D::Action::Kind::SCRIPT)
        {
            continue;
        }
        for (std::size_t j = 0; j < i; ++j)
        {
            if (d.characters[j].kind == D::Action::Kind::JUMP)
            {
                d.characters[i] = d.characters[j];
                retargeted = true;
                break;
            }
        }
    }
    bool did_if = false, did_let = false, did_sound = false, did_progress = false, did_queue = false;
    for (auto* list : { &d.character_functions, &d.cutscene_functions, &d.shop_functions, &d.special_item_functions })
    {
        for (auto& f : *list)
        {
            for (auto& s : f.statements)
            {
                if (!did_if && s.kind == K::IF && s.test.kind == D::Test::Kind::FLAG && s.test.operand.kind == D::Operand::Kind::NUMBER)
                {
                    s.test.operand.value ^= 1;
                    did_if = true;
                }
                if (!did_let && s.kind == K::LET && !s.flag)
                {
                    s.operand.value += 3;
                    did_let = true;
                }
                if (!did_sound && s.kind == K::PLAY_SOUND)
                {
                    s.operand.value = 0x33;
                    did_sound = true;
                }
                if (!did_progress && s.kind == K::PROGRESS && s.progress[0].action.kind == D::Action::Kind::SCRIPT)
                {
                    s.progress[0].progress = static_cast<uint8_t>(s.progress[0].progress + 1);
                    s.progress[0].action.script = static_cast<uint16_t>(s.progress[0].action.script + 1);
                    did_progress = true;
                }
                if (!did_queue && s.kind == K::QUEUE_CUTSCENE)
                {
                    s.operand.value += 1;
                    did_queue = true;
                }
            }
        }
    }
    EXPECT_TRUE(retargeted && did_if && did_let && did_sound && did_progress && did_queue)
        << retargeted << did_if << did_let << did_sound << did_progress << did_queue;
    d.shops[0].item_markup = 12;
    d.shops[1].room += 1;
    bool data_column = false;
    for (auto& x : d.special_items)
    {
        for (auto& [offset, c] : x.columns)
        {
            if (!c.action && !data_column)
            {
                c.data ^= 0x0101;
                data_column = true;
            }
        }
    }
    EXPECT_TRUE(data_column);
    d.special_items[0].room = 0x123;
    d.progress[0].flags[0].progress += 1;
    d.progress[1].flags[0].flag = 0x155;
    d.script[0].clear = !d.script[0].clear;
    d.rules.yes_no.no_x += 8;
    d.rules.yes_no.blink_step = 4;
    d.rules.error_scripts.room = 1;
    d.rules.special_actions[0].sound = 0x07;
    if (!d.item_articles.empty())
    {
        d.item_articles[3] ^= 2;
    }
    d.rules.no_money.stop_sound = 0xFD;
    d.rules.no_money.restore_sound = 0x07;
    // SpellBook: a word, a long, a channel byte, an asr count, a table word, a moveq
    d.rules.spell_book.frames = 900;
    d.rules.spell_book.first_row = 20;
    d.rules.spell_book.pulse.red = 2;
    d.rules.spell_book.shift = 7;
    d.rules.spell_book.first.amplitude = 0x120;
    d.rules.spell_book.settle.steps = 6;
    // CurePalette: a moveq, a channel byte of each move.l
    d.rules.cure_palette.steps = 6;
    d.rules.cure_palette.first.red = 1;
    d.rules.cure_palette.second.green = 3;
    d.rules.cure_palette.settle.blue = 1;
    if (!d.item_found_offsets.empty())
    {
        d.item_found_offsets[1] += 2;
        d.item_use_offsets[2] += 4;
    }
    return d;
}

// A statement added, a function added (named as the reader names it) with a table entry pointing at
// it, a shop record and a progress record removed and added
D::DialogueData StructuralEdit(D::DialogueData d)
{
    for (auto& f : d.character_functions)
    {
        if (!f.raw && f.statements.size() > 1)
        {
            D::Statement s;
            s.kind = D::Statement::Kind::PLAY_SOUND;
            s.operand.value = 0x21;
            f.statements.insert(f.statements.begin(), s);
            break;
        }
    }
    D::Function nf;
    nf.name = "Dialogue011";
    D::Statement a;
    a.kind = D::Statement::Kind::ACTION;
    a.actions = { D::Action::Script(5) };
    D::Statement r;
    r.kind = D::Statement::Kind::RETURN;
    nf.statements = { a, r };
    d.cutscene_functions.push_back(nf);
    d.cutscenes[0x11] = D::Action::Jump("Dialogue011");
    d.shops.pop_back();
    d.progress[2].flags.push_back({ 0x100, 4 });
    return d;
}

// An expanded build's main file (landstalker_us_expanded.asm): its binary is the expanded one,
// which a ROM read refuses (extract_assets: "an expanded build")
bool IsExpanded(const std::filesystem::path& main)
{
    const std::string stem = main.stem().string();
    const std::string tail = "_expanded";
    return stem.size() > tail.size() && stem.compare(stem.size() - tail.size(), tail.size(), tail) == 0;
}

// build.sh's arguments for a main file: the region (landstalker_us: "US"), and -e for an expanded
// build (landstalker_us_expanded: "US -e")
std::string RegionOf(const std::filesystem::path& main)
{
    std::string stem = main.stem().string();
    const bool expanded = IsExpanded(main);
    if (expanded)
    {
        stem.resize(stem.size() - std::string("_expanded").size());
    }
    const auto us = stem.rfind('_');
    std::string r = stem.substr(us + 1);
    std::transform(r.begin(), r.end(), r.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return expanded ? r + " -e" : r;
}

class DialogueRom : public ::testing::Test
{
protected:
    void SetUp() override
    {
        if (g_rom_paths.empty() && g_asm_paths.empty())
        {
            GTEST_SKIP() << "No ROM: pass ROMs or disassembly main files on the command line, or set LANDSTALKER_BEHAVIOUR_ROMS";
        }
    }
    std::vector<std::string> Roms() const
    {
        std::vector<std::string> roms = g_rom_paths;
        for (const auto& a : g_asm_paths)
        {
            const auto bin = std::filesystem::path(a).replace_extension(".bin");
            if (std::filesystem::exists(bin) && std::find(roms.cbegin(), roms.cend(), bin.string()) == roms.cend())
            {
                roms.push_back(bin.string());
            }
        }
        return roms;
    }
};

class DialogueDisassembly : public ::testing::Test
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

const char* const SAMPLE = R"(  - Function: Test000
    Statements:
      - Action: {ScriptID: 0x000}
      - Return
)";

// rules.yaml's SpellBook, the stock values
const std::string SPELL_BOOK = "SpellBook:\n  Buffer: {Clear: 1120, Wave: 160}\n  Wave:\n"
    "    - {Phase: 0x0000, Step: 0x0008, StepGrowth: 0x0002, Amplitude: 0x0100, AmplitudeStep: 0x0004, AmplitudeGrowth: 0x0000, Count: 0x027F}\n"
    "    - {AmplitudeStep: 0xFFF0, Count: 0x009F}\n  Pulse: {Step: {Red: 1, Green: 0, Blue: 1}, Lines: 0x1, Sleep: 1, Steps: 8}\n"
    "  Frames: 960\n  Rows: {First: 24, Count: 161, Shift: 8}\n  Settle: {Step: {Red: 1, Green: 0, Blue: 1}, Lines: 0x1, Sleep: 1, Steps: 8}\n";

// rules.yaml's CurePalette, likewise
const std::string CURE_PALETTE = "CurePalette:\n  Lines: 0x5\n  Sleep: 1\n  Steps: 8\n  Rise:\n    - {Red: 0, Green: 1, Blue: 2}\n"
    "    - {Red: 2, Green: 1, Blue: 1}\n  Settle: {Red: 2, Green: 2, Blue: 2}\n";

// The rules file with one change (from there once)
std::map<std::string, std::string> RulesChanged(std::map<std::string, std::string> files, const std::string& from, const std::string& to)
{
    auto& text = files[D::RULES_FILE];
    const auto at = text.find(from);
    EXPECT_NE(at, std::string::npos) << from;
    if (at != std::string::npos)
    {
        text.replace(at, from.size(), to);
    }
    return files;
}

// A minimal archive (one character, its function) for the refusals
std::map<std::string, std::string> Minimal(const std::string& functions, const std::string& table = "  - Jump: Test000\n",
    const std::string& specials = "")
{
    std::map<std::string, std::string> files;
    files[D::SCRIPT_FILE] = "Words:\n  - {String: 77, Clear: true, End: true}\n  - {LoadNumber: 5, End: true}\n";
    files[D::CHARACTERS_FILE] = "Table:\n" + table + "Functions:\n" + functions;
    files[D::CUTSCENES_FILE] = "Table: []\nFunctions: []\n";
    files[D::SHOPS_FILE] = "Shops: []\nShopFunctions: []\nSpecialItems:" + (specials.empty() ? std::string(" []\n") : "\n" + specials) +
        "SpecialItemFunctions: []\n";
    files[D::PROGRESS_FILE] = "Quests:\n  - Quest: 0\n    Flags: [{Flag: 0x010, Progress: 1}]\n";
    files[D::RULES_FILE] = "StringsBegin: 0x4D\nSpecialActions:\n  1000: {ReceiveItem: {Sound: 0x05, String: 0x13}}\n"
        "YesNo: {Strings: [0, 1], TextX: [0x50, 0xA0], CursorX: [0xD0, 0x120], CursorY: 0x124, CursorSize: 5, CursorTile: 0xE524, "
        "BlinkStep: 8, ConfirmSound: 0x68}\nSpeakerName: {Newline: true, TalkMode: true, ResetItems: false}\n"
        "SkeletonPriestSprite: 0x7B\nErrorScripts: {Room: 0, Slot: 0, Speaker: 0, Progress: 0, Shop: 0}\n"
        "TextboxWaitsForBlockCopies: true\nNoMoney: {StopSound: 0xFE, RestoreSound: 0x05}\n" + SPELL_BOOK + CURE_PALETTE;
    return files;
}

std::string Refused(const std::map<std::string, std::string>& files)
{
    return Refusal([&] { D::AllFromYaml(files, D::RoomNames::Numbered()); });
}

} // namespace

// ---------------------------------------------------------------------------------------------
// The YAML

TEST(DialogueYaml, MinimalArchiveReads)
{
    const auto files = Minimal(SAMPLE);
    const auto d = D::AllFromYaml(files, D::RoomNames::Numbered());
    ASSERT_EQ(d.script.size(), 2u);
    EXPECT_EQ(d.script[0].kind, D::Word::Kind::STRING);
    EXPECT_EQ(d.script[0].value, 77);
    EXPECT_EQ(d.characters.size(), 1u);
    EXPECT_EQ(D::AllFromYaml(Yaml(d), D::RoomNames::Numbered()), d);
    // The game's textbox masking sprites aren't the archive's (the textbox is drawn over the room's sprites): an archive
    // made before says where they were, and is refused
    EXPECT_FALSE(Contains(Yaml(d).at(D::RULES_FILE), "SpriteMask"));
    EXPECT_TRUE(Contains(Refused(RulesChanged(files, "NoMoney:", "TextboxSpriteMaskY: 0x121\nNoMoney:")), "has an unknown key TextboxSpriteMaskY"));
    // SpellBook: read as written (the stock values), required, and the code's limits refused by name
    EXPECT_EQ(d.rules.spell_book, D::SpellBook{});
    const auto edited = D::AllFromYaml(RulesChanged(files, "Frames: 960", "Frames: 900"), D::RoomNames::Numbered());
    EXPECT_EQ(edited.rules.spell_book.frames, 900);
    EXPECT_EQ(D::AllFromYaml(Yaml(edited), D::RoomNames::Numbered()), edited);
    EXPECT_TRUE(Contains(Refused(RulesChanged(files, SPELL_BOOK, "")), "SpellBook"));
    EXPECT_TRUE(Contains(Refused(RulesChanged(files, "Frames: 960", "Frames: 961")), "SpellBook's ripple reads to word 1121, past the 1120"));
    EXPECT_TRUE(Contains(Refused(RulesChanged(files, "Count: 0x009F", "Count: 0x0200")), "SpellBook.Wave's runs end at word 1313"));
    EXPECT_TRUE(Contains(Refused(RulesChanged(files, "First: 24", "First: 96")), "past the H-scroll table's 256 lines"));
    EXPECT_TRUE(Contains(Refused(RulesChanged(files, "Shift: 8", "Shift: 9")), "SpellBook.Rows.Shift"));
    EXPECT_TRUE(Contains(Refused(RulesChanged(files, "Blue: 1}, Lines: 0x1, Sleep: 1, Steps: 8}\n  Frames", "Blue: 128}, Lines: 0x1, Sleep: 1, Steps: 8}\n  Frames")),
        "SpellBook.Pulse.Step.Blue"));
    EXPECT_TRUE(Contains(Refused(RulesChanged(files, "  Frames: 960\n", "")), "(SpellBook): has no Frames"));
    // CurePalette, likewise
    EXPECT_EQ(d.rules.cure_palette, D::CurePalette{});
    const auto cure = D::AllFromYaml(RulesChanged(files, "    - {Red: 2, Green: 1, Blue: 1}", "    - {Red: 2, Green: -3, Blue: 1}"), D::RoomNames::Numbered());
    EXPECT_EQ(cure.rules.cure_palette.second.green, -3);
    EXPECT_EQ(D::AllFromYaml(Yaml(cure), D::RoomNames::Numbered()), cure);
    EXPECT_TRUE(Contains(Refused(RulesChanged(files, CURE_PALETTE, "")), "CurePalette"));
    EXPECT_TRUE(Contains(Refused(RulesChanged(files, "    - {Red: 2, Green: 1, Blue: 1}\n", "")), "CurePalette.Rise"));
    EXPECT_TRUE(Contains(Refused(RulesChanged(files, "Lines: 0x5", "Lines: 0x10")), "CurePalette.Lines"));
    EXPECT_TRUE(Contains(Refused(RulesChanged(files, "Settle: {Red: 2, Green: 2, Blue: 2}", "Settle: {Red: 2, Green: 200, Blue: 2}")),
        "CurePalette.Settle.Green"));
}

TEST(DialogueYaml, Refusals)
{
    // Strict keys
    EXPECT_TRUE(Contains(Refused(Minimal("  - Function: Test000\n    Statements: [Return]\n    Fallsinto: X\n")), "unknown key Fallsinto"));
    // FallsInto names the next function
    EXPECT_TRUE(Contains(Refused(Minimal("  - Function: Test000\n    Statements: [{Action: {ScriptID: 0}}]\n    FallsInto: Test002\n"
                                         "  - Function: Test001\n    Statements: [Return]\n  - Function: Test002\n    Statements: [Return]\n")),
        "dialogue/characters.yaml Test000: FallsInto Test002 isn't the next function"));
    // A function that doesn't end needs FallsInto
    EXPECT_TRUE(Contains(Refused(Minimal("  - Function: Test000\n    Statements: [{Action: {ScriptID: 0}}]\n")), "has no FallsInto"));
    // An unknown Jump
    EXPECT_TRUE(Contains(Refused(Minimal(SAMPLE, "  - Jump: Nobody\n")), "dialogue/characters.yaml Table[0]: Jump Nobody names no function"));
    // A local read before its Let
    EXPECT_TRUE(Contains(Refused(Minimal("  - Function: Test000\n    Statements:\n      - Do: [{set_flag: {local: flag}}]\n      - Return\n")),
        "reads the local flag on a path with no Let"));
    // ... and with it, across FallsInto
    EXPECT_EQ(Refused(Minimal("  - Function: Test000\n    Statements:\n      - Let: {flag: 0x010}\n    FallsInto: Test001\n"
                              "  - Function: Test001\n    Statements:\n      - Do: [{set_flag: {local: flag}}]\n      - Return\n")),
        "");
    // The $3FF argument
    {
        auto files = Minimal(SAMPLE);
        files[D::SCRIPT_FILE] = "Words:\n  - {String: 77, Clear: true, End: true}\n  - {LoadNumber: 1023, End: true}\n";
        EXPECT_TRUE(Contains(Refused(files), "1023 is outside 0 to 1022"));
        std::string why;
        EXPECT_FALSE(D::DecodeWord(0x13FF, 0x4D, &why).has_value());
        EXPECT_TRUE(Contains(why, "$3FF"));
    }
    // A ScriptID past the blob, and a run with no End
    EXPECT_TRUE(Contains(Refused(Minimal(SAMPLE, "  - ScriptID: 0x002\n")), "past the Script blob"));
    // An unbalanced Save
    EXPECT_TRUE(Contains(Refused(Minimal("  - Function: Test000\n    Statements:\n      - Save: [d0, a0]\n      - Return\n")),
        "registers saved and not restored"));
    EXPECT_TRUE(Contains(Refused(Minimal("  - Function: Test000\n    Statements:\n      - Save: [d0]\n      - Restore: [d1]\n      - Return\n")),
        "restores registers no Save"));
    // A Called function without a result on a path
    EXPECT_TRUE(Contains(Refused(Minimal("  - Function: Test000\n    Statements:\n      - Call: {Function: Test002, IfFalse: Test001}\n"
                                         "    FallsInto: Test001\n  - Function: Test001\n    Statements: [Return]\n"
                                         "  - Function: Test002\n    Statements: [{Action: {ScriptID: 0}}, Return]\n")),
        "without a result"));
    // A CustomItemAction column the record lacks, and a record byte past its end
    {
        const std::string fn = "  - Function: Test000\n    Statements: [Return]\n  - Function: Test001\n    Statements: [{CustomItemAction: 0x0C}, Return]\n";
        const std::string rec = "  - Item: 0x25\n    OnPickUp: {ScriptID: 0x000}\n    OnPutDown: {Jump: Test001}\n    OnSteal: {ScriptID: 0x000}\n"
                                "    Record:\n      0x0A: {ScriptID: 0x000}\n";
        EXPECT_TRUE(Contains(Refused(Minimal(fn, "  - Jump: Test000\n", rec)), "CustomItemAction 0x0C names no action column"));
        const std::string rec2 = rec + "      0x0C: {ScriptID: 0x001}\n";
        EXPECT_EQ(Refused(Minimal(fn, "  - Jump: Test000\n", rec2)), "");
        // A gap in the columns
        const std::string gap = "  - Item: 0x25\n    OnPickUp: {ScriptID: 0x000}\n    Record:\n      0x0A: {ScriptID: 0x000}\n";
        EXPECT_TRUE(Contains(Refused(Minimal(fn, "  - Jump: Test000\n", gap)), "has no column 0x06"));
    }
    // A statement after an ending one
    EXPECT_TRUE(Contains(Refused(Minimal("  - Function: Test000\n    Statements: [Return, {Action: {ScriptID: 0}}]\n")),
        "statements follow it"));
    // TakeItem's item is the d0 the code before it loaded
    EXPECT_TRUE(Contains(Refused(Minimal("  - Function: Test000\n    Statements:\n      - If: {Test: {item: {id: 0x1F, carried: false}}, Goto: Test001}\n"
                                         "      - TakeItem: 0x20\n    FallsInto: Test001\n  - Function: Test001\n    Statements: [Return]\n")),
        "TakeItem 0x20"));
    EXPECT_EQ(Refused(Minimal("  - Function: Test000\n    Statements:\n      - If: {Test: {item: {id: 0x1F, carried: false}}, Goto: Test001}\n"
                              "      - Action: {ScriptID: 0}\n      - TakeItem: 0x1F\n    FallsInto: Test001\n  - Function: Test001\n    Statements: [Return]\n")),
        "");
}

// ---------------------------------------------------------------------------------------------
// The ROM

// The interpreter's values each release's code holds (DialogueRules.cpp): the strings' base, the
// Yes/No layout, the speaker-name form, the debug error scripts, ClearTextboxTiles' wait, the
// item-found string's form and the articles
TEST_F(DialogueRom, ReadsEachReleasesRules)
{
    using R = Landstalker::RomOffsets::Region;
    for (const auto& path : Roms())
    {
        SCOPED_TRACE(path);
        const Rom rom{ path };
        const R region = rom.get_region();
        const bool fr_de = region == R::FR || region == R::DE;
        const bool jp_beta = region == R::JP || region == R::US_BETA;
        const auto d = D::ReadRom(rom);
        const auto& r = d.rules;
        EXPECT_EQ(r.strings_begin, fr_de ? 0x4E : 0x4D);
        EXPECT_EQ(r.yes_no.no_x, region == R::DE ? 0xA8 : 0xA0);
        EXPECT_EQ(r.yes_no.cursor_y, region == R::JP ? 0x128 : 0x124);
        EXPECT_EQ(r.yes_no.blink_step, 8);
        EXPECT_EQ(r.speaker_name.newline, !jp_beta);
        EXPECT_EQ(r.speaker_name.talk_mode, !jp_beta);
        EXPECT_EQ(r.speaker_name.reset_items, fr_de);
        EXPECT_EQ(r.skeleton_priest_sprite, 0x7B);
        EXPECT_EQ(r.textbox_waits_for_block_copies, !jp_beta);
        const D::ErrorScripts errors = jp_beta ? D::ErrorScripts{ 2, 4, 3, 5, 0 } : D::ErrorScripts{};
        EXPECT_EQ(r.error_scripts, errors);
        ASSERT_FALSE(r.special_actions.empty());
        EXPECT_EQ(r.special_actions[0].found_string.has_value(), fr_de);
        EXPECT_EQ(d.item_articles.size(), fr_de ? 0x40u : 0u);
        // GetItemFoundString's and GetItemUseString's tables (FR, DE), NoMoneyEffect's sounds
        EXPECT_EQ(d.item_found_offsets, fr_de ? std::vector<uint16_t>(5, 0x11) : std::vector<uint16_t>{});
        EXPECT_EQ(d.item_use_offsets, fr_de ? std::vector<uint16_t>(5, 0x0C) : std::vector<uint16_t>{});
        EXPECT_EQ(r.no_money.stop_sound, 0xFE);
        EXPECT_EQ(r.no_money.restore_sound, 0x05);
        // SpellBook: the same in every release (the struct's defaults are the stock values)
        EXPECT_EQ(r.spell_book, D::SpellBook{});
        EXPECT_EQ(r.spell_book.frames, 960);
        EXPECT_EQ(r.spell_book.second_amplitude_step, 0xFFF0);
        EXPECT_EQ(r.spell_book.pulse.blue, 1);
        // CurePalette, likewise: lines 0 and 2, +(0,1,2) then +(2,1,1) then -(2,2,2), 8 steps each
        EXPECT_EQ(r.cure_palette, D::CurePalette{});
        EXPECT_EQ(r.cure_palette.lines, 5);
        EXPECT_EQ(r.cure_palette.first, (D::CurePalette::Step{ 0, 1, 2 }));
        EXPECT_EQ(r.cure_palette.settle, (D::CurePalette::Step{ 2, 2, 2 }));
    }
}

TEST_F(DialogueRom, ReadsTheStockData)
{
    for (const auto& path : Roms())
    {
        SCOPED_TRACE(path);
        const Rom rom{ path };
        const auto d = D::ReadRom(rom);
        EXPECT_EQ(d.characters.size(), 324u);
        EXPECT_EQ(d.cutscenes.size(), 340u);
        EXPECT_EQ(d.shops.size(), 28u);
        EXPECT_EQ(d.special_items.size(), 19u);
        EXPECT_EQ(d.progress.size(), 3u);
        EXPECT_EQ(d.rules.special_actions.size(), 4u);
        // No Raw code: every function reads as statements
        EXPECT_EQ(D::FirstRaw(d).value_or(""), "");
        EXPECT_TRUE(D::Unreachable(d).empty());
        EXPECT_NO_THROW(D::Check(d));
        // The markups as bytes (sixteenths), 8, 11 and 12 among them
        std::set<int64_t> markups;
        for (const auto& s : d.shops)
        {
            markups.insert(s.item_markup);
            markups.insert(s.lifestock_markup);
        }
        for (const int64_t m : { 8, 11, 12, 16 })
        {
            EXPECT_TRUE(markups.count(m)) << m;
        }
        // The YAML's round trip and canonical text
        const auto files = Yaml(d);
        const auto back = D::AllFromYaml(files, D::RoomNames::Numbered());
        EXPECT_EQ(back, d) << FirstDifference(back, d);
        EXPECT_EQ(Yaml(back), files);
        // Unchanged: nothing to write
        EXPECT_TRUE(D::EncodeRom(rom, d).empty());
    }
}

TEST_F(DialogueRom, ValueEditsRoundTrip)
{
    for (const auto& path : Roms())
    {
        SCOPED_TRACE(path);
        const Rom rom{ path };
        const auto d = D::ReadRom(rom);
        // ROM -> YAML -> edit -> ROM
        const auto edited = D::AllFromYaml(Yaml(ValueEdit(D::AllFromYaml(Yaml(d), D::RoomNames::Numbered()))), D::RoomNames::Numbered());
        const auto writes = D::EncodeRom(rom, edited);
        EXPECT_GE(writes.size(), 24u);
        const Rom patched = Patched(rom, writes);
        const auto back = D::ReadRom(patched);
        EXPECT_EQ(back, edited) << FirstDifference(back, edited);
        // And back again: the original bytes
        const Rom restored = Patched(patched, D::EncodeRom(patched, d));
        EXPECT_EQ(restored.get_vec(), rom.get_vec());
    }
}

// SpellBook's values each written into their own operand: the words, the leas' longs, the channel
// bytes, the asr count in its opcode, the moveqs and the table's words; only those bytes
TEST_F(DialogueRom, SpellBookWritesItsOperands)
{
    for (const auto& path : Roms())
    {
        SCOPED_TRACE(path);
        const Rom rom{ path };
        const auto d = D::ReadRom(rom);
        const uint32_t a = D::FindRoutines(rom).at("SpellBook");
        const uint32_t table = a + 0x1E + static_cast<int16_t>(rom.read<uint16_t>(a + 0x1E));
        EXPECT_EQ(table, a + 0x98);
        auto e = d;
        auto& b = e.rules.spell_book;
        b.clear = 1100;
        b.wave = 150;
        b.first.amplitude = 0x120;
        b.second_count = 0x90;
        b.pulse.red = -2;
        b.pulse.green = 3;
        b.pulse.lines = 5;
        b.frames = 900;
        b.first_row = 20;
        b.rows = 150;
        b.shift = 7;
        b.settle.steps = 6;
        b.settle.sleep = 2;
        const Rom patched = Patched(rom, D::EncodeRom(rom, e));
        const std::map<uint32_t, uint8_t> expected{
            { a + 0x0E, 0x04 }, { a + 0x0F, 0x4B },               // move.w #1099,d1
            { a + 0x1A, 0x2D }, { a + 0x1B, 0x2C },               // lea (g_Buffer+$12C).l
            { table + 6, 0x01 }, { table + 7, 0x20 },             // Amplitude
            { table + 17, 0x90 },                                 // the second Count
            { a + 0x3C, 0x03 }, { a + 0x3D, 0xFE },               // Pulse: $0001 03 FE
            { a + 0x3F, 0x05 },                                   // moveq #5,d2
            { a + 0x50, 0x03 }, { a + 0x51, 0x83 },               // move.w #899,d1
            { a + 0x59, 0x50 },                                   // lea (g_HorizontalScrollData+$50).l
            { a + 0x5D, 0x95 },                                   // move.w #149,d2
            { a + 0x60, 0xEE },                                   // asr.w #7,d0
            { a + 0x87, 0x02 }, { a + 0x89, 0x05 },               // moveq #2,d3; moveq #5,d4
        };
        for (uint32_t at = a; at < a + 0xA2; ++at)
        {
            const auto it = expected.find(at);
            EXPECT_EQ(patched.read<uint8_t>(at), it == expected.cend() ? rom.read<uint8_t>(at) : it->second) << StrPrintf("$%06X", at);
        }
        const auto back = D::ReadRom(patched);
        EXPECT_EQ(back.rules.spell_book, b);
        EXPECT_TRUE(D::EncodeRom(patched, back).empty());
        EXPECT_EQ(Patched(patched, D::EncodeRom(patched, d)).get_vec(), rom.get_vec());
        // Patched code: SpellBook's or _buildWaveTable's call elsewhere refused, naming it
        Rom moved(rom);
        moved.write<uint8_t>(0x04, a + 0x47);
        EXPECT_TRUE(Contains(Refusal([&] { D::ReadRom(moved); }), "SpellBook at"));
        // So are _palSubToSaved's call and _restoreVDPState's after it, and its two RAM addresses: below
        // g_Buffer or g_HorizontalScrollData, or not on a word's or a line's start
        for (const uint32_t call : { a + 0x8C, a + 0x90 })
        {
            Rom other(rom);
            other.write<uint16_t>(static_cast<uint16_t>(rom.read<uint16_t>(call) + 2), call);
            EXPECT_TRUE(Contains(Refusal([&] { D::ReadRom(other); }), "SpellBook at")) << StrPrintf("the call at $%06X", call);
        }
        for (const auto& [address, value] : { std::pair{ a + 0x18, 0x00FEFFFEu }, std::pair{ a + 0x18, rom.read<uint32_t>(a + 0x18) + 1 },
                                              std::pair{ a + 0x56, 0x00FF00FCu }, std::pair{ a + 0x56, rom.read<uint32_t>(a + 0x56) + 2 } })
        {
            Rom other(rom);
            other.write<uint32_t>(value, address);
            EXPECT_TRUE(Contains(Refusal([&] { D::ReadRom(other); }), "doesn't address g_Buffer")) << StrPrintf("$%08X at $%06X", value, address);
        }
    }
}

// CurePalette's values each written into their own operand of CurePaletteEffect, and only those bytes
TEST_F(DialogueRom, CurePaletteWritesItsOperands)
{
    for (const auto& path : Roms())
    {
        SCOPED_TRACE(path);
        const Rom rom{ path };
        const auto d = D::ReadRom(rom);
        const uint32_t a = D::FindRoutines(rom).at("CurePaletteEffect");
        auto e = d;
        auto& c = e.rules.cure_palette;
        c.lines = 1;
        c.sleep = 3;
        c.steps = 6;
        c.first = { -1, 2, 3 };
        c.second = { 4, 5, 6 };
        c.settle = { 7, 8, -2 };
        const Rom patched = Patched(rom, D::EncodeRom(rom, e));
        const std::map<uint32_t, uint8_t> expected{
            { a + 0x0D, 0x01 }, { a + 0x0F, 0x03 }, { a + 0x11, 0x05 },     // moveq d2, d3, d4
            { a + 0x15, 0x03 }, { a + 0x16, 0x02 }, { a + 0x17, 0xFF },     // $00BBGGRR: _palAdd
            { a + 0x1F, 0x06 }, { a + 0x20, 0x05 }, { a + 0x21, 0x04 },     // _palAdd
            { a + 0x29, 0xFE }, { a + 0x2A, 0x08 }, { a + 0x2B, 0x07 },     // _palSubToSaved
        };
        for (uint32_t at = a; at < a + 0x3A; ++at)
        {
            const auto it = expected.find(at);
            EXPECT_EQ(patched.read<uint8_t>(at), it == expected.cend() ? rom.read<uint8_t>(at) : it->second) << StrPrintf("$%06X", at);
        }
        const auto back = D::ReadRom(patched);
        EXPECT_EQ(back.rules.cure_palette, c);
        EXPECT_TRUE(D::EncodeRom(patched, back).empty());
        EXPECT_EQ(Patched(patched, D::EncodeRom(patched, d)).get_vec(), rom.get_vec());
        // Its second _palAdd call moved: refused
        Rom moved(rom);
        moved.write<uint16_t>(static_cast<uint16_t>(rom.read<uint16_t>(a + 0x24) + 2), a + 0x24);
        EXPECT_FALSE(Refusal([&] { D::ReadRom(moved); }).empty());
        // Values its code can't run
        e.rules.cure_palette.steps = 129;
        EXPECT_TRUE(Contains(Refusal([&] { D::EncodeRom(rom, e); }), "CurePalette.Steps"));
    }
}

TEST_F(DialogueRom, RefusesWhatTheCodeCantHold)
{
    const Rom rom{ Roms().front() };
    const auto d = D::ReadRom(rom);
    // Structure
    EXPECT_TRUE(Contains(Refusal([&] { D::EncodeRom(rom, StructuralEdit(d)); }), "use the disassembly"));
    {
        auto e = d;
        e.script.push_back(e.script.back());
        EXPECT_TRUE(Contains(Refusal([&] { D::EncodeRom(rom, e); }), "w/count"));
    }
    // SpellBook values its code can't run
    {
        auto e = d;
        e.rules.spell_book.frames = 961;
        EXPECT_TRUE(Contains(Refusal([&] { D::EncodeRom(rom, e); }), "past the 1120 Buffer.Clear clears"));
    }
    // The blob's anchor
    {
        auto e = d;
        e.rules.error_scripts.shop = 1;
        EXPECT_TRUE(Contains(Refusal([&] { D::EncodeRom(rom, e); }), "ErrorScripts.Shop"));
    }
    // A moveq past a byte
    {
        auto e = d;
        bool found = false;
        for (auto& f : e.cutscene_functions)
        {
            for (auto& s : f.statements)
            {
                if (!found && s.kind == D::Statement::Kind::LET && !s.flag && s.operand.value < 0x80)
                {
                    s.operand.value = 200;
                    found = true;
                }
            }
        }
        ASSERT_TRUE(found);
        EXPECT_TRUE(Contains(Refusal([&] { D::EncodeRom(rom, e); }), "doesn't fit the code's operand"));
    }
    // A Jump to a function's name that the ROM doesn't have
    {
        auto e = d;
        e.characters[0] = D::Action::Jump("Nobody");
        EXPECT_FALSE(Refusal([&] { D::EncodeRom(rom, e); }).empty());
    }
}

// ---------------------------------------------------------------------------------------------
// The disassembly

TEST_F(DialogueDisassembly, ReadsAsTheRom)
{
    for (const auto& path : g_asm_paths)
    {
        SCOPED_TRACE(path);
        const auto d = Load(path);
        const auto data = ReadAsm(d, d.files);
        EXPECT_EQ(D::FirstRaw(data).value_or(""), "");
        const auto bin = std::filesystem::path(path).replace_extension(".bin");
        if (std::filesystem::exists(bin))
        {
            const Rom rom{ bin.string() };
            const auto from_rom = D::ReadRom(rom);
            EXPECT_EQ(data, from_rom) << FirstDifference(data, from_rom);
        }
        // Unchanged: the same text
        EXPECT_EQ(D::WriteAsm(d.files, d.paths, data, d.defines, d.options), d.files);
        // Everything re-emitted reads back the same
        const auto all = D::EmitAsm(d.files, d.paths, data, d.defines, d.options);
        EXPECT_NE(all, d.files);
        const auto again = ReadAsm(d, all);
        EXPECT_EQ(again, data) << FirstDifference(again, data);
    }
}

TEST_F(DialogueDisassembly, ValueEditsAreWrittenInPlace)
{
    for (const auto& path : g_asm_paths)
    {
        SCOPED_TRACE(path);
        const auto d = Load(path);
        const auto data = ReadAsm(d, d.files);
        const auto edited = ValueEdit(data);
        const auto files = D::WriteAsm(d.files, d.paths, edited, d.defines, d.options);
        const auto back = ReadAsm(d, files);
        EXPECT_EQ(back, edited) << FirstDifference(back, edited);
        // Only the edited values' lines differ (binary files: the blob, the articles and the string
        // offsets; the two NoMoney sounds' lines among the values')
        std::size_t changed = 0;
        for (const auto& [p, text] : files)
        {
            if (p == d.paths.script || p == d.paths.articles || p == d.paths.found_offsets || p == d.paths.use_offsets)
            {
                continue;
            }
            std::istringstream a(text), b(d.files.at(p));
            std::string la, lb;
            while (std::getline(a, la) && std::getline(b, lb))
            {
                changed += la != lb;
            }
        }
        EXPECT_GE(changed, 27u);
        EXPECT_LE(changed, 31u);
        // And back: the original data, and the original text but for the table entry whose ScriptID
        // became a ScriptJump and back (its operand's spelling)
        const auto restored = D::WriteAsm(files, d.paths, data, d.defines, d.options);
        EXPECT_EQ(ReadAsm(d, restored), data);
        std::size_t differ = 0;
        for (const auto& [p, text] : restored)
        {
            std::istringstream a(text), b(d.files.at(p));
            std::string la, lb;
            while (std::getline(a, la) && std::getline(b, lb))
            {
                differ += la != lb;
            }
        }
        EXPECT_LE(differ, 1u);
    }
}

TEST_F(DialogueDisassembly, StructuralEditsAreWrittenWhole)
{
    for (const auto& path : g_asm_paths)
    {
        SCOPED_TRACE(path);
        const auto d = Load(path);
        const auto data = ReadAsm(d, d.files);
        const auto edited = StructuralEdit(data);
        const auto files = D::WriteAsm(d.files, d.paths, edited, d.defines, d.options);
        const auto back = ReadAsm(d, files);
        EXPECT_EQ(back, edited) << FirstDifference(back, edited);
        // The rules hold values only
        auto rules = data;
        rules.rules.speaker_name.reset_items = !rules.rules.speaker_name.reset_items;
        EXPECT_FALSE(Refusal([&] { D::WriteAsm(d.files, d.paths, rules, d.defines, d.options); }).empty());
    }
}

// ScriptData reads the same, from the ROM and from the disassembly
TEST_F(DialogueDisassembly, ScriptDataReadsIt)
{
    Labels::InitDefaults();
    for (const auto& path : g_asm_paths)
    {
        SCOPED_TRACE(path);
        const auto d = Load(path);
        const auto data = ReadAsm(d, d.files);
        const ScriptData from_asm{ std::filesystem::path(path) };
        ASSERT_TRUE(from_asm.GetDialogueData().has_value()) << from_asm.GetDialogueDataError();
        EXPECT_EQ(*from_asm.GetDialogueData(), data);
        EXPECT_EQ(from_asm.GetDialogueYaml(Names()), Yaml(data));
        const auto bin = std::filesystem::path(path).replace_extension(".bin");
        if (std::filesystem::exists(bin) && !IsExpanded(d.main))
        {
            const Rom rom{ bin.string() };
            const ScriptData from_rom{ rom };
            ASSERT_TRUE(from_rom.GetDialogueData().has_value()) << from_rom.GetDialogueDataError();
            EXPECT_EQ(*from_rom.GetDialogueData(), data);
        }
    }
}

// The archive form assembled: needs LANDSTALKER_DISASM_BUILD (an empty scratch folder) and wine
TEST_F(DialogueDisassembly, AssemblesToTheRom)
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
        const auto bin = std::filesystem::path(path).replace_extension(".bin");
        ASSERT_TRUE(std::filesystem::exists(bin));
        const Rom rom{ bin.string() };
        const std::filesystem::path work = std::filesystem::path(scratch) / d.main.stem();
        const auto assemble = [&](const D::AsmFiles& files) -> std::vector<uint8_t> {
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
            for (const auto& [p, text] : files)
            {
                std::ofstream(work / p, std::ios::binary) << text;
            }
            const std::string command = "cd '" + work.string() + "' && bash build.sh -r " + RegionOf(d.main) + " > build.log 2>&1";
            EXPECT_EQ(std::system(command.c_str()), 0) << command;
            std::ifstream in(work / bin.filename(), std::ios::binary);
            return std::vector<uint8_t>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        };
        // The archive form (through the YAML), every module, table and list written whole
        const auto data = D::AllFromYaml(Yaml(ReadAsm(d, d.files)), D::RoomNames::Numbered());
        EXPECT_EQ(ByteDifference(assemble(D::EmitAsm(d.files, d.paths, data, d.defines, d.options)), rom.get_vec()), "");
        // A value edit: the disassembly's write-back assembles to the ROM write-back's bytes
        const auto edited = ValueEdit(data);
        const auto edited_build = assemble(D::WriteAsm(d.files, d.paths, edited, d.defines, d.options));
        // (the header's checksum is the build's: an expanded build's isn't Rom::calc_checksum's, so
        // there it is taken from the build)
        Rom patched = Patched(rom, D::EncodeRom(rom, edited));
        if (IsExpanded(d.main) && edited_build.size() > 0x18F)
        {
            patched.write<uint16_t>(static_cast<uint16_t>((edited_build[0x18E] << 8) | edited_build[0x18F]), 0x18E);
        }
        else
        {
            patched.write<uint16_t>(patched.calc_checksum(), 0x18E);
        }
        EXPECT_EQ(ByteDifference(edited_build, patched.get_vec()), "");
        // A structural edit assembles and reads back from the ROM
        const auto structural = StructuralEdit(data);
        const auto built = assemble(D::WriteAsm(d.files, d.paths, structural, d.defines, d.options));
        Rom out(rom);
        ASSERT_EQ(built.size(), rom.get_vec().size());
        for (std::size_t i = 0; i < built.size(); ++i)
        {
            out.write<uint8_t>(built[i], static_cast<uint32_t>(i));
        }
        const auto read = D::ReadRom(out);
        EXPECT_EQ(read, structural) << FirstDifference(read, structural);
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
