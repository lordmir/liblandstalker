// WaitForCondition's conditions (Conditions.h, ConditionCode.h): the strict YAML reader and writer,
// and reading and writing them in each release's code.
//
// The ROM cases run on the ROMs given on the command line (conditions_tests us.bin eur.bin ...), or
// in LANDSTALKER_BEHAVIOUR_ROMS (paths separated by ':', ';' on Windows), or LANDSTALKER_ROM_PATH;
// skipped otherwise. An argument ending in .asm is a disassembly's main file (landstalker_us.asm):
// its triggeractions.asm is read with the same templates. The golden files (tests/data/conditions,
// reviewed against the game's code) are what every release exports.

#include <landstalker/behaviours/ConditionCode.h>
#include <landstalker/behaviours/Conditions.h>
#include <landstalker/main/Rom.h>
#include <landstalker/main/RomLabels.h>
#include <landstalker/main/ScriptData.h>
#include <landstalker/misc/Labels.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <sstream>

using namespace Landstalker;
namespace C = Landstalker::Conditions;

namespace {

std::vector<std::string> g_rom_paths;
std::vector<std::string> g_asm_paths;

std::optional<std::string> ReadText(const std::filesystem::path& path)
{
    std::ifstream f(path, std::ios::binary);
    if (!f)
    {
        return std::nullopt;
    }
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

std::map<std::string, std::string> Golden()
{
    std::map<std::string, std::string> out;
    for (const auto& entry : std::filesystem::directory_iterator(CONDITIONS_GOLDEN_DIR))
    {
        out.emplace(entry.path().filename().string(), *ReadText(entry.path()));
    }
    return out;
}

C::ConditionMap GoldenConditions()
{
    const auto files = Golden();
    return C::AllFromYaml(files.at(C::INDEX_FILE), [&](const std::string& f) -> std::optional<std::string>
    {
        const auto it = files.find(f);
        return it == files.cend() ? std::nullopt : std::optional<std::string>(it->second);
    }, "golden/");
}

// The message FromYaml throws for text, or "" if it reads it
std::string Refusal(const std::string& text)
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

std::string EncodeRefusal(const Rom& rom, const C::ConditionMap& conditions)
{
    try
    {
        C::EncodeRom(rom, conditions);
    }
    catch (const std::exception& e)
    {
        return e.what();
    }
    return "";
}

std::string ReadRefusal(const Rom& rom)
{
    try
    {
        C::ReadRom(rom);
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

Rom Patched(const Rom& rom, uint32_t address, const std::vector<uint8_t>& bytes)
{
    Rom out(rom);
    out.write_array(bytes, address);
    return out;
}

} // namespace

// ---------------------------------------------------------------------------------------------
// The YAML

TEST(Conditions, GoldenFilesAreCanonical)
{
    Labels::InitDefaults();
    const auto files = Golden();
    const auto conditions = GoldenConditions();
    ASSERT_EQ(conditions.size(), 140u);
    EXPECT_EQ(files.size(), 141u);
    // Ids 0-139: $8C-$90 are the game's dead entries
    EXPECT_EQ(conditions.cbegin()->first, 0);
    EXPECT_EQ(conditions.crbegin()->first, 139);
    // Written back exactly as read, and each in its own normal form's meaning
    EXPECT_EQ(C::AllToYaml(conditions), files);
    std::set<std::string> names;
    int cases = 0;
    int with_memory = 0;
    for (const auto& [id, c] : conditions)
    {
        EXPECT_EQ(C::ToYaml(c), files.at(C::GetFileName(id) + ".yaml"));
        EXPECT_EQ(C::Normalise(C::Normalise(c)), C::Normalise(c)) << id;
        EXPECT_NO_THROW(C::Check(C::Normalise(c))) << id;
        EXPECT_EQ(c.name, C::GetDefaultName(id));
        EXPECT_TRUE(names.insert(c.name).second) << c.name;
        cases += files.at(C::GetFileName(id) + ".yaml").find("\nCases:") != std::string::npos;
        with_memory += !c.memory.empty();
    }
    // Test (+ Then) for all but $21, $36, $74 and $76; only $74 keeps memory
    EXPECT_EQ(cases, 3);
    EXPECT_EQ(with_memory, 1);
    EXPECT_EQ(conditions.at(0x74).memory.at(0).scope, C::MemoryDeclaration::Scope::SESSION);
}

TEST(Conditions, ReaderAcceptsEveryForm)
{
    Labels::InitDefaults();
    const std::string text =
        "Index: 200\n"
        "Name: MyCondition\n"
        "Memory:\n"
        "  seen: {type: bool, initial: false, scope: room}\n"
        "  count: {type: u8, initial: 0, scope: session}\n"
        "Cases:\n"
        "  - when:\n"
        "      all:\n"
        "        - player: {cell: [0x12, 0x1B], z: {min: 8, max: 0x20}, facing: NW}\n"
        "        - flags: {set: [0x10], clear: [0x11]}\n"
        "        - item: {id: 0x1C, count: {min: 2}}\n"
        "    do:\n"
        "      - sound: 0x59\n"
        "      - set: {memory: {seen: true}}\n"
        "  - when:\n"
        "      any:\n"
        "        - entities: {slots: [0, 2], none: {parked: xy}}\n"
        "        - not: {memory: {seen: true}}\n"
        "        - playback: {input: {any_bits: 0x80}}\n"
        "        - bodies: {any: {standing_on: self}}\n"
        "    result: not_met\n"
        "Otherwise: met\n";
    C::Condition c;
    ASSERT_NO_THROW(c = C::FromYaml(text, "Test.yaml")) << Refusal(text);
    EXPECT_EQ(c.index, 200);
    EXPECT_EQ(c.cases.size(), 2u);
    EXPECT_TRUE(c.otherwise_met);
    EXPECT_FALSE(c.cases[1].met);
    EXPECT_EQ(C::FromYaml(C::ToYaml(c)), c);
    const std::string lua = "Index: 201\nName: FromLua\nLua: |\n  return player.x > 10\n";
    ASSERT_NO_THROW(c = C::FromYaml(lua)) << Refusal(lua);
    EXPECT_EQ(*c.lua, "return player.x > 10\n");
    EXPECT_EQ(C::ToYaml(c), lua);
}

TEST(Conditions, ReaderRefuses)
{
    Labels::InitDefaults();
    const std::string head = "Index: 7\nName: Seven\n";
    const std::vector<std::pair<std::string, std::string>> refused = {
        { head + "Test:\n  player: {x: 1}\nColour: red\n", "Colour" },                       // unknown key
        { head + "Test:\n  player: {x: 1, colour: 2}\n", "colour" },                         // unknown field
        { head + "Test:\n  player: {x: 1, x: 2}\n", "x" },                                  // duplicate key
        { head + "Test:\n  player: {sub_x: 16}\n", "sub_x" },                                // out of range
        { head + "Test:\n  player: {x: [9, 3]}\n", "x" },                                    // lo > hi
        { head + "Test:\n  entity: {slot: 70000, x: 1}\n", "slot" },                         // slot past 65535
        { head + "Test:\n  flags: {set: [0x2000]}\n", "set" },                               // flag past 8191
        { head + "Test:\n  player: {hostile: true}\n", "hostile" },                          // not the player's
        { head + "Test:\n  memory: {last: 1}\n", "last" },                                   // undeclared memory
        { head + "Test:\n  player: {x: 1}\nThen:\n  - set: {player: {x: 3}}\n", "x" },        // read-only field
        { head + "Test:\n  flags: {set: []}\n", "set" },                                     // empty list
        { "Index: 300\nName: Big\nTest:\n  player: {x: 1}\n", "Index" },                    // Index past 255
        { "Index: 7\nName: 7Seven\nTest:\n  player: {x: 1}\n", "Name" },                     // bad name
        { "Name: Seven\nTest:\n  player: {x: 1}\n", "Index" },                               // no Index
        { head, "Test" },                                                                    // no test
        { head + "Test:\n  player: {x: 1}\nCases: []\n", "Cases" },                          // both
        { head + "Cases:\n  - when: {player: {x: 1}}\nThen:\n  - sound: 1\n", "Then" },      // Then with Cases
        { head + "Test:\n  player: {x: 1}\nOtherwise: met\n", "Otherwise" },                 // Otherwise with Test
        { head + "Test:\n  player: {x: 1}\n---\n" + head, "document" },                      // two documents
        { head + "Test:\n  player: {cell: {ne: memory.nowhere}}\n", "nowhere" },             // bad reference
        { head + "Test:\n  player: {x: {ne: self.colour}}\n", "colour" },                    // bad reference field
        { head + "Memory:\n  m: {type: u8, initial: 0}\nTest:\n  memory: {m: 1}\n", "scope" }, // incomplete memory
        { head + "Lua: return true\nMemory:\n  m: {type: u8, initial: 0, scope: room}\n", "Memory" }, // Lua + Memory
        { head + "Test:\n  player: {x: 1}\nThen:\n  - sound: 0x100\n", "sound" },            // sound past 255
        { head + "Test:\n  player: {facing: nw}\n", "facing" },                           // facing is NE SE SW NW
        { head + "Test:\n  player: {x: player.y+0x0000000000001}\n", "too long" },        // an offset too long to read
        { head + "Test:\n  player: {x: player.y-0x7FFFFFFFFFFFFFFF}\n", "too long" },     // an offset too long to read
        { head + "Test:\n  player: {x: entity(0x0000000000001).x}\n", "too long" },      // a slot too long to read
        { head + "Test:\n  player: {x: player.y+65536}\n", "past 65535" },                // an offset out of range
        { head + "Test:\n  player: {x: player.y-0x10000}\n", "past 65535" },              // an offset out of range
    };
    int n = 0;
    for (const auto& [text, key] : refused)
    {
        const std::string why = Refusal(text);
        EXPECT_FALSE(why.empty()) << "read:\n" << text;
        EXPECT_TRUE(Contains(why, key)) << why << "\nfor:\n" << text;
        EXPECT_TRUE(Contains(why, "Test.yaml")) << why;
        n += !why.empty();
    }
    std::cout << "[          ] " << n << " malformed conditions refused, e.g. " << Refusal(refused[3].first) << "\n";

    // The longest offsets read, and write back as they were read
    for (const std::string offset : { "+65535", "-65535", "+0xFFFF", "-0x00001" })
    {
        const std::string text = head + "Test:\n  player: {x: player.y" + offset + "}\n";
        C::Condition r;
        ASSERT_NO_THROW(r = C::FromYaml(text)) << Refusal(text);
        EXPECT_EQ(C::FromYaml(C::ToYaml(r)), r) << text;
    }
    // A condition made in code is held to the same range
    {
        auto r = C::FromYaml(head + "Test:\n  player: {x: player.y+1}\n");
        ASSERT_EQ(r.cases.size(), 1u);
        auto& fields = r.cases[0].when.fields;
        ASSERT_EQ(fields.size(), 1u);
        ASSERT_EQ(fields[0].comparison.operands.size(), 1u);
        fields[0].comparison.operands[0].reference.offset = int64_t(1) << 40;
        EXPECT_THROW(C::Check(r), std::runtime_error);
        fields[0].comparison.operands[0].reference.offset = -C::MAX_OFFSET;
        EXPECT_NO_THROW(C::Check(r));
    }

    // The state's limits
    const auto c = C::FromYaml(head + "Test:\n  - flags: {set: [0x200]}\n  - item: {id: 0x40, carried: true}\n");
    EXPECT_THROW(C::Validate(c, C::Limits{ 0x200, 0x100 }), std::runtime_error);
    EXPECT_THROW(C::Validate(c, C::Limits{ 0x400, 0x40 }), std::runtime_error);
    EXPECT_NO_THROW(C::Validate(c, C::Limits{ 0x400, 0x41 }));

    // The index
    EXPECT_THROW(C::IndexFromYaml("conditions: [Condition001, Condition000]\n"), std::runtime_error);
    EXPECT_THROW(C::IndexFromYaml("conditions: [Condition001, Condition001]\n"), std::runtime_error);
    EXPECT_THROW(C::IndexFromYaml("conditions: [Cond1]\n"), std::runtime_error);
    EXPECT_THROW(C::IndexFromYaml("conditions: [Condition000]\nmore: 1\n"), std::runtime_error);
    // A file missing, a file's Index not its own, a Name twice
    const auto files = [](std::map<std::string, std::string> f) {
        return [f](const std::string& file) -> std::optional<std::string> {
            const auto it = f.find(file);
            return it == f.cend() ? std::nullopt : std::optional<std::string>(it->second);
        };
    };
    const std::string one = "Index: 1\nName: One\nTest:\n  player: {x: 1}\n";
    EXPECT_THROW(C::AllFromYaml("conditions: [Condition001]\n", files({})), std::runtime_error);
    EXPECT_THROW(C::AllFromYaml("conditions: [Condition002]\n", files({ { "Condition002.yaml", one } })), std::runtime_error);
    EXPECT_THROW(C::AllFromYaml("conditions: [Condition001, Condition002]\n",
        files({ { "Condition001.yaml", one }, { "Condition002.yaml", "Index: 2\nName: One\nTest:\n  player: {x: 1}\n" } })), std::runtime_error);
}

TEST(Conditions, NormaliseMergesAndFlattens)
{
    Labels::InitDefaults();
    const auto a = C::FromYaml("Index: 1\nName: A\nTest:\n  - all: [{player: {x: 1}}, {player: {y: {min: 2, max: 2}}}]\n"
                               "  - flags: {set: [3, 1]}\n");
    const auto b = C::FromYaml("Index: 1\nName: A\nTest:\n  - player: {x: 1, y: 2}\n  - flags: {set: [1, 3]}\n");
    EXPECT_EQ(C::Normalise(a), C::Normalise(b));
    EXPECT_EQ(C::ToYaml(C::Normalise(a)), C::ToYaml(C::Normalise(b)));
}

// ---------------------------------------------------------------------------------------------
// The releases

class ConditionRoms : public ::testing::Test
{
protected:
    void SetUp() override
    {
        Labels::InitDefaults();
        if (g_rom_paths.empty())
        {
            GTEST_SKIP() << "No ROMs: pass ROM paths on the command line, or set LANDSTALKER_BEHAVIOUR_ROMS or LANDSTALKER_ROM_PATH";
        }
    }
};

TEST_F(ConditionRoms, EveryReleaseReadsTheGoldenSet)
{
    const auto golden = Golden();
    for (const auto& path : g_rom_paths)
    {
        SCOPED_TRACE(path);
        const Rom rom{ std::filesystem::path(path) };
        C::RomCode code;
        C::ConditionMap conditions;
        ASSERT_NO_THROW(conditions = C::ReadRom(rom, &code)) << ReadRefusal(rom);
        // 145 table entries: 140 handlers, each exactly one of the 90 templates, and 5 dead ($8C-$90)
        EXPECT_EQ(conditions.size(), 140u);
        EXPECT_EQ(code.handlers.size(), 140u);
        EXPECT_EQ(code.dead, (std::vector<int>{ 0x8C, 0x8D, 0x8E, 0x8F, 0x90 }));
        std::set<std::string> shapes;
        std::set<uint32_t> addresses;
        std::size_t holes = 0;
        for (const auto& [id, h] : code.handlers)
        {
            shapes.insert(h.shape);
            addresses.insert(h.address);
            holes += h.holes.size();
            // Each is the template's code with its values
            std::string why;
            const auto again = C::ConditionFromHoles(h.shape, id, conditions.at(id).name, h.holes, &why);
            ASSERT_TRUE(again) << why;
            EXPECT_EQ(*again, conditions.at(id));
        }
        EXPECT_EQ(shapes.size(), 90u);
        EXPECT_EQ(C::GetTemplateNames().size(), 90u);
        EXPECT_EQ(addresses.size(), 140u); // No two ids share a handler
        // The files, byte for byte
        EXPECT_EQ(C::AllToYaml(conditions), golden);
        // Unchanged, the code is written back as it is
        const auto section = rom.get_section(RomLabels::Script::CONDITION_CODE_SECTION);
        EXPECT_EQ(C::EncodeRom(rom, conditions), rom.read_array<uint8_t>(section.begin, section.size()));
        std::cout << "[          ] " << path << ": " << conditions.size() << " conditions, " << code.dead.size() << " dead, " << shapes.size()
                  << " templates, " << holes << " values\n";
    }
}

TEST_F(ConditionRoms, EachValueEditChangesOnlyItsOwnBytes)
{
    for (const auto& path : g_rom_paths)
    {
        SCOPED_TRACE(path);
        const Rom rom{ std::filesystem::path(path) };
        C::RomCode code;
        const auto conditions = C::ReadRom(rom, &code);
        const auto section = rom.get_section(RomLabels::Script::CONDITION_CODE_SECTION);
        const auto original = rom.read_array<uint8_t>(section.begin, section.size());
        int edited = 0;
        int fixed = 0;
        std::map<std::string, int> fixed_holes;
        for (const auto& [id, h] : code.handlers)
        {
            for (const auto& [hole, value] : h.holes)
            {
                // Another value the hole can take on its own: the first of these the template's
                // binders and constraints accept, and the code's width holds. A hole the template
                // ties to others (a mask, a loop count, two consecutive rows, one sprite field
                // named twice) takes none of them alone.
                bool done = false;
                for (const int64_t candidate : { value + 1, value - 1, value ^ 1, value ^ 0x10, value + 2, value - 2, value ^ 0x100, int64_t{ 0 },
                         value + 0x80, value - 0x80, value + 0x10, value - 0x10, value + 8, value - 8, value + 0x100, int64_t{ 1 },
                         value * 2, value / 2, value + 4, value - 4 })
                {
                    if (candidate < 0 || candidate == value)
                    {
                        continue;
                    }
                    auto holes = h.holes;
                    holes[hole] = candidate;
                    const auto changed = C::ConditionFromHoles(h.shape, id, conditions.at(id).name, holes);
                    if (!changed || *changed == conditions.at(id))
                    {
                        continue;
                    }
                    auto edit = conditions;
                    edit[id] = *changed;
                    std::vector<uint8_t> bytes;
                    try
                    {
                        bytes = C::EncodeRom(rom, edit);
                    }
                    catch (const std::exception&)
                    {
                        continue; // Past the code's width: the refusals are tested below
                    }
                    // Only bytes of this handler change
                    ASSERT_EQ(bytes.size(), original.size());
                    for (std::size_t i = 0; i < bytes.size(); ++i)
                    {
                        if (bytes[i] != original[i])
                        {
                            const uint32_t address = static_cast<uint32_t>(section.begin + i);
                            EXPECT_TRUE(address >= h.address && address < h.address + h.size)
                                << "condition " << id << " hole " << hole << ": byte at " << std::hex << address;
                        }
                    }
                    // And it reads back as written, the same template with this one value changed
                    const Rom patched = Patched(rom, section.begin, bytes);
                    C::RomCode code2;
                    const auto back = C::ReadRom(patched, &code2);
                    EXPECT_EQ(back.at(id), *changed) << id << " " << hole;
                    EXPECT_EQ(code2.handlers.at(id).shape, h.shape);
                    EXPECT_EQ(code2.handlers.at(id).holes, holes) << id << " " << hole;
                    for (const auto& [other, c] : conditions)
                    {
                        if (other != id)
                        {
                            EXPECT_EQ(back.at(other), c);
                        }
                    }
                    done = true;
                    break;
                }
                edited += done;
                if (!done)
                {
                    ++fixed;
                    ++fixed_holes[h.shape + "." + hole];
                }
            }
        }
        std::cout << "[          ] " << path << ": " << edited << " values edited one at a time, " << fixed
                  << " that can't change alone (tied to another by the template):";
        for (const auto& [h, n] : fixed_holes)
        {
            std::cout << " " << h;
        }
        std::cout << "\n";
        EXPECT_GE(edited, 300);
    }
}

TEST_F(ConditionRoms, WriteBackRefusesWhatTheCodeCantHold)
{
    const Rom rom{ std::filesystem::path(g_rom_paths.front()) };
    const auto conditions = C::ReadRom(rom);
    const auto refuse = [&](C::ConditionMap edit, const std::string& part)
    {
        const std::string why = EncodeRefusal(rom, edit);
        EXPECT_TRUE(Contains(why, part)) << "'" << why << "' doesn't say '" << part << "'";
        return why;
    };
    // A new id, a removed one, a Lua one, a mismatched Index
    {
        auto edit = conditions;
        edit[200] = C::FromYaml("Index: 200\nName: New\nTest:\n  player: {x: 1}\n");
        refuse(edit, "has no code for that id");
    }
    {
        auto edit = conditions;
        edit.erase(5);
        refuse(edit, "can't be removed from the ROM");
    }
    {
        auto edit = conditions;
        edit[5] = C::FromYaml("Index: 5\nName: Lua5\nLua: return true\n");
        refuse(edit, "Lua");
    }
    {
        auto edit = conditions;
        edit[5].index = 6;
        refuse(edit, "holds Index 6");
    }
    // Another structure: $01 tests what stands on self; this tests the player's cell
    {
        auto edit = conditions;
        edit[1] = C::FromYaml("Index: 1\nName: X\nTest:\n  player: {cell: [1, 2]}\n");
        refuse(edit, "can only take new values");
    }
    // $24 (Condition036) holds its cell in bytes: 300 doesn't fit
    {
        auto edit = conditions;
        edit[0x24] = C::FromYaml("Index: 36\nName: X\nTest:\n  player: {cell: [300, 0x1B], sub_x: 8, sub_y: 8}\n");
        refuse(edit, "doesn't fit");
    }
    // A slot past the 15 sprites the code addresses
    {
        auto edit = conditions;
        auto text = C::ToYaml(conditions.at(0x74));
        const auto at = text.find("slot: 1");
        ASSERT_NE(at, std::string::npos);
        text.replace(at, 7, "slot: 15");
        const auto pos = text.find("entity(1)");
        ASSERT_NE(pos, std::string::npos);
        text.replace(pos, 9, "entity(15)");
        edit[0x74] = C::FromYaml(text);
        std::cout << "[          ] slot 15: " << refuse(edit, "its code") << "\n";
    }
    // Names aren't code: a new name is accepted and changes nothing
    {
        auto edit = conditions;
        edit[3].name = "Renamed";
        const auto section = rom.get_section(RomLabels::Script::CONDITION_CODE_SECTION);
        EXPECT_EQ(C::EncodeRom(rom, edit), rom.read_array<uint8_t>(section.begin, section.size()));
    }
    // A reference: the code holds numbers
    {
        auto edit = conditions;
        edit[0x46] = C::FromYaml("Index: 70\nName: X\nTest:\n  player: {x: [self.x, 0x33], y: [0x1B, 0x1D]}\n");
        std::cout << "[          ] reference: " << refuse(edit, "can only take new values") << "\n";
    }
    // Other memory: $74's last position is session memory, at g_TriggerSprite2LastPos
    {
        auto edit = conditions;
        auto text = C::ToYaml(conditions.at(0x74));
        const auto at = text.find("scope: session");
        ASSERT_NE(at, std::string::npos);
        text.replace(at, 14, "scope: room");
        edit[0x74] = C::FromYaml(text);
        refuse(edit, "can only take new values");
    }
    // Two ids sharing a handler (a table entry retargeted) can't take different values: entry $13
    // branches to $46's handler (a box of cells, whose values are editable), and $46 alone changes
    {
        C::RomCode code;
        C::ReadRom(rom, &code);
        const auto table = rom.get_address(RomLabels::Script::CONDITION_DISPATCH) + 10;
        const uint32_t entry = table + 0x13 * 4;
        const int32_t disp = static_cast<int32_t>(code.handlers.at(0x46).address) - static_cast<int32_t>(entry + 2);
        const Rom shared = Patched(rom, entry, { 0x60, 0x00, static_cast<uint8_t>((disp >> 8) & 0xFF), static_cast<uint8_t>(disp & 0xFF) });
        auto read = C::ReadRom(shared);
        EXPECT_EQ(C::Normalise(read.at(0x13)).cases, C::Normalise(read.at(0x46)).cases);
        read[0x46] = C::FromYaml("Index: 70\nName: PlayerInJewelBox\nTest:\n  player: {x: [0x30, 0x32], y: [0x1B, 0x1D]}\n");
        const std::string why = EncodeRefusal(shared, read);
        EXPECT_TRUE(Contains(why, "shared")) << why;
        std::cout << "[          ] shared: " << why << "\n";
        // Both given the new values, it is written
        read[0x13] = read[0x46];
        read[0x13].index = 0x13;
        read[0x13].name = C::GetDefaultName(0x13);
        EXPECT_EQ(EncodeRefusal(shared, read), "");
    }
}

TEST_F(ConditionRoms, ReadingRefusesCodeItDoesntKnow)
{
    const Rom rom{ std::filesystem::path(g_rom_paths.front()) };
    C::RomCode code;
    C::ReadRom(rom, &code);
    const uint32_t dispatch = rom.get_address(RomLabels::Script::CONDITION_DISPATCH);
    const uint32_t wait = rom.get_address(RomLabels::Script::CONDITION_WAIT_COMMAND);
    const auto& h = code.handlers.at(0x24);
    const auto byte = [&](uint32_t address) { return rom.read<uint8_t>(address); };
    // The dispatcher's andi.w mask
    EXPECT_TRUE(Contains(ReadRefusal(Patched(rom, dispatch + 3, { 0x7F })), RomLabels::Script::CONDITION_DISPATCH));
    // EB_WaitForCondition's bcc
    EXPECT_TRUE(Contains(ReadRefusal(Patched(rom, wait + 10, { 0x65 })), RomLabels::Script::CONDITION_WAIT_COMMAND));
    // _met
    EXPECT_FALSE(ReadRefusal(Patched(rom, rom.get_address(RomLabels::Script::CONDITION_MET) + 1, { 0x3D })).empty());
    // A handler's opcode (its first instruction's first byte)
    const std::string opcode = ReadRefusal(Patched(rom, h.address, { static_cast<uint8_t>(byte(h.address) ^ 0x01) }));
    EXPECT_TRUE(Contains(opcode, "Condition 36's handler")) << opcode;
    std::cout << "[          ] opcode: " << opcode << "\n";
    // A handler's jsr retargeted: $70-$73 (item) call j_GetItemQtyAndMaxQty
    bool retargeted = false;
    for (const auto& [id, hi] : code.handlers)
    {
        for (uint32_t a = hi.address; a + 6 <= hi.address + hi.size; a += 2)
        {
            if (byte(a) == 0x4E && byte(a + 1) == 0xB9)
            {
                const std::string why = ReadRefusal(Patched(rom, a + 5, { static_cast<uint8_t>(byte(a + 5) + 2) }));
                EXPECT_TRUE(Contains(why, "Condition " + std::to_string(id) + "'s handler")) << why;
                retargeted = true;
                break;
            }
        }
        if (retargeted)
        {
            break;
        }
    }
    EXPECT_TRUE(retargeted);
    // A branch to the wrong exit: the last bra (to _met or _notMet) of $24 moved by 6 bytes
    {
        const uint32_t end = h.address + static_cast<uint32_t>(h.size);
        uint32_t at = 0;
        for (uint32_t a = h.address; a + 4 <= end; a += 2)
        {
            if (byte(a) == 0x60 && byte(a + 1) == 0x00)
            {
                at = a;
            }
        }
        ASSERT_NE(at, 0u);
        const uint16_t disp = static_cast<uint16_t>((byte(at + 2) << 8) | byte(at + 3));
        const uint16_t moved = static_cast<uint16_t>(disp + 6);
        const std::string why = ReadRefusal(Patched(rom, at + 2, { static_cast<uint8_t>(moved >> 8), static_cast<uint8_t>(moved & 0xFF) }));
        EXPECT_TRUE(Contains(why, "Condition 36's handler")) << why;
    }
}

TEST_F(ConditionRoms, ScriptDataWritesValueEdits)
{
    const Rom rom{ std::filesystem::path(g_rom_paths.front()) };
    ScriptData sd(rom);
    ASSERT_TRUE(sd.GetConditions()) << sd.GetConditionsError();
    EXPECT_EQ(*sd.GetConditions(), C::ReadRom(rom));
    EXPECT_EQ(sd.GetConditionsYaml(), Golden());
    EXPECT_FALSE(sd.HasBeenModified());
    // A new cell for $24, through the archive's files
    auto files = sd.GetConditionsYaml();
    auto& text = files.at("Condition036.yaml");
    const auto at = text.find("[0x12, 0x1B]");
    ASSERT_NE(at, std::string::npos);
    text.replace(at, 12, "[0x13, 0x1C]");
    std::string error;
    ASSERT_TRUE(sd.ApplyConditionsYaml(files, &error)) << error;
    EXPECT_TRUE(sd.HasBeenModified());
    sd.RefreshPendingWrites(rom);
    Rom out(rom);
    for (const auto& [name, bytes] : sd.GetPendingWrites())
    {
        if (name == RomLabels::Script::CONDITION_CODE_SECTION)
        {
            out.write_array(*bytes, rom.get_section(name).begin);
        }
    }
    EXPECT_EQ(C::ReadRom(out).at(0x24), sd.GetConditions()->at(0x24));
    EXPECT_NE(C::ReadRom(out).at(0x24), C::ReadRom(rom).at(0x24));
    // Refused edits stay out
    files.at("Condition036.yaml") = "Index: 36\nName: X\nTest:\n  player: {cell: [1, 2], colour: 3}\n";
    EXPECT_FALSE(sd.ApplyConditionsYaml(files, &error));
    EXPECT_TRUE(Contains(error, "colour")) << error;
    // A structural edit: written back, refused
    auto structural = *sd.GetConditions();
    structural[1] = C::FromYaml("Index: 1\nName: X\nTest:\n  player: {cell: [1, 2]}\n");
    ASSERT_TRUE(sd.SetConditions(structural));
    EXPECT_THROW(sd.RefreshPendingWrites(rom), std::runtime_error);
}

// Names aren't code: a rename is the condition's trigger_action label, and writes no code
TEST_F(ConditionRoms, ScriptDataRenameIsALabel)
{
    const Rom rom{ std::filesystem::path(g_rom_paths.front()) };
    ScriptData sd(rom);
    ASSERT_TRUE(sd.GetConditions()) << sd.GetConditionsError();
    const auto named = [&](const std::string& name) {
        auto files = sd.GetConditionsYaml();
        auto& text = files.at("Condition030.yaml");
        const std::string old = "Name: NothingStandsOnMe_2\n";
        const auto at = text.find(old);
        EXPECT_NE(at, std::string::npos) << text;
        if (at != std::string::npos)
        {
            text.replace(at, old.size(), "Name: " + name + "\n");
        }
        return files;
    };
    std::string error;
    // A name another label holds is refused, changing nothing
    EXPECT_FALSE(sd.ApplyConditionsYaml(named("PlayerAt1C14"), &error));
    EXPECT_TRUE(Contains(error, "PlayerAt1C14")) << error;
    EXPECT_EQ(C::GetDefaultName(30), "NothingStandsOnMe_2");
    EXPECT_EQ(sd.GetConditions()->at(30).name, "NothingStandsOnMe_2");
    // The rename
    ASSERT_TRUE(sd.ApplyConditionsYaml(named("SwitchReleased"), &error)) << error;
    EXPECT_EQ(sd.GetConditions()->at(30).name, "SwitchReleased");
    EXPECT_EQ(C::GetDefaultName(30), "SwitchReleased");
    EXPECT_EQ(C::ReadRom(rom).at(30).name, "SwitchReleased");
    EXPECT_FALSE(sd.HasBeenModified());
    sd.RefreshPendingWrites(rom);
    for (const auto& [name, bytes] : sd.GetPendingWrites())
    {
        EXPECT_NE(name, RomLabels::Script::CONDITION_CODE_SECTION);
    }
    Labels::InitDefaults();
}

TEST(ConditionDisassembly, ReadsAsTheRom)
{
    Labels::InitDefaults();
    if (g_asm_paths.empty())
    {
        GTEST_SKIP() << "No disassembly: pass its main .asm file on the command line";
    }
    for (const auto& path : g_asm_paths)
    {
        SCOPED_TRACE(path);
        ScriptData sd{ std::filesystem::path(path) };
        ASSERT_TRUE(sd.GetConditions()) << sd.GetConditionsError();
        EXPECT_EQ(sd.GetConditions()->size(), 140u);
        EXPECT_EQ(sd.GetConditionsYaml(), Golden());
        std::cout << "[          ] " << path << ": " << sd.GetConditions()->size() << " conditions read from the disassembly's text\n";
    }
}

// Saving into empty folders (the disassembly itself is only read): a rename saves, as a label; a
// code change is refused before any file is written
TEST(ConditionDisassembly, SaveRefusesCodeChangesBeforeWriting)
{
    Labels::InitDefaults();
    if (g_asm_paths.empty())
    {
        GTEST_SKIP() << "No disassembly: pass its main .asm file on the command line";
    }
    const auto temp = std::filesystem::temp_directory_path() /
        ("conditions_save_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    for (const auto& path : g_asm_paths)
    {
        SCOPED_TRACE(path);
        ScriptData sd{ std::filesystem::path(path) };
        ASSERT_TRUE(sd.GetConditions()) << sd.GetConditionsError();
        auto renamed = *sd.GetConditions();
        ASSERT_EQ(renamed.at(30).name, "NothingStandsOnMe_2");
        renamed.at(30).name = "SwitchReleased";
        std::string error;
        ASSERT_TRUE(sd.SetConditions(renamed, &error)) << error;
        EXPECT_FALSE(sd.HasBeenModified());
        EXPECT_NO_THROW(sd.Save(temp / "renamed"));
        EXPECT_TRUE(std::filesystem::exists(temp / "renamed") && !std::filesystem::is_empty(temp / "renamed"));
        EXPECT_EQ(C::GetDefaultName(30), "SwitchReleased");
        // A new value
        auto files = sd.GetConditionsYaml();
        auto& text = files.at("Condition036.yaml");
        const auto at = text.find("[0x12, 0x1B]");
        ASSERT_NE(at, std::string::npos);
        text.replace(at, 12, "[0x13, 0x1C]");
        ASSERT_TRUE(sd.ApplyConditionsYaml(files, &error)) << error;
        EXPECT_TRUE(sd.HasBeenModified());
        EXPECT_THROW(sd.Save(temp / "edited"), std::runtime_error);
        EXPECT_FALSE(std::filesystem::exists(temp / "edited"));
        Labels::InitDefaults();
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
            std::string p;
            while (std::getline(ss, p, sep))
            {
                if (!p.empty())
                {
                    paths.push_back(p);
                }
            }
        }
        else if (const char* one = std::getenv("LANDSTALKER_ROM_PATH"))
        {
            paths.emplace_back(one);
        }
    }
    for (const auto& p : paths)
    {
        (std::filesystem::path(p).extension() == ".asm" ? g_asm_paths : g_rom_paths).push_back(p);
    }
    return RUN_ALL_TESTS();
}
