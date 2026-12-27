// The enemy AI's ported modules (EnemyAi.h, entities/enemy_ai/<Module>.yaml and .lua): their
// schemas and params files (strict: every value once, in its operand's range); the canonical
// bodies and the check that tells an edited body from one; given ROMs and disassemblies (on the
// command line, or in LANDSTALKER_BEHAVIOUR_ROMS, path-list separated; skipped otherwise; an
// argument ending in .asm is a disassembly's main file), each release's values read through the
// templates, the same stock values in all six (and the stock routines' names still read with the
// ported code's values changed); value edits written into a copy of the ROM and read back, only
// the changed operands written; patched code refused, naming the routine, the address and the
// line; the disassembly read as its ROM, an unchanged save leaving the code files as they were, an
// edit spliced into its lines and read back, and a patched line refused naming the file's line.

#include <landstalker/enemy_ai/EnemyAi.h>
#include <landstalker/main/Rom.h>
#include <landstalker/main/SpriteData.h>
#include <landstalker/misc/Labels.h>

#include <gtest/gtest.h>

#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

using namespace Landstalker;

namespace {

std::vector<std::string> g_rom_paths;
std::vector<std::string> g_asm_paths;

bool Contains(const std::string& text, const std::string& part)
{
    return text.find(part) != std::string::npos;
}

std::string ReadText(const std::filesystem::path& path)
{
    std::ifstream in(path, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

int64_t Get(const EnemyAi::Params& params, const std::string& name)
{
    for (const auto& [key, value] : params)
    {
        if (key == name)
        {
            return value;
        }
    }
    ADD_FAILURE() << name;
    return -1;
}

void Put(EnemyAi::Params& params, const std::string& name, int64_t value)
{
    for (auto& [key, v] : params)
    {
        if (key == name)
        {
            v = value;
            return;
        }
    }
    FAIL() << name;
}

// The stock values (the same in all six releases: the AI bank is the same bytes)
void CheckStock(const SpriteData::EnemyAiParams& p)
{
    ASSERT_EQ(p.size(), EnemyAi::Modules().size());
    for (const auto& module : EnemyAi::Modules())
    {
        EXPECT_EQ(p.at(module), EnemyAi::StockParams(module)) << module;
    }
    const auto& common = p.at("ai_common");
    EXPECT_EQ(common, (EnemyAi::Params{ { "run_chase.behaviour", 6 }, { "start_chase.behaviour", 6 } }));
    const auto& orc = p.at("Orc1");
    ASSERT_EQ(orc.size(), 45u);
    EXPECT_EQ(Get(orc, "detect.ahead"), 0x60);
    EXPECT_EQ(Get(orc, "detect.behind"), 0x20);
    EXPECT_EQ(Get(orc, "detect.side"), 0x30);
    EXPECT_EQ(Get(orc, "pounce.outer.side"), 0x50);
    EXPECT_EQ(Get(orc, "pounce.inner.ahead"), 0x38);
    EXPECT_EQ(Get(orc, "pounce.odds"), 1000);
    EXPECT_EQ(Get(orc, "pounce.max_roll"), 12);
    EXPECT_EQ(Get(orc, "pounce.behaviour"), 0x0E);
    EXPECT_EQ(Get(orc, "standoff.outer.side"), 0x10);
    EXPECT_EQ(Get(orc, "standoff.max_roll"), 18);
    EXPECT_EQ(Get(orc, "standoff.behaviour"), 7);
    EXPECT_EQ(Get(orc, "retreat.outer.ahead"), 0x30);
    EXPECT_EQ(Get(orc, "retreat.behaviour"), 8);
    EXPECT_EQ(Get(orc, "swing.box.ahead"), 0x20);
    EXPECT_EQ(Get(orc, "swing.box.behind"), 0);
    EXPECT_EQ(Get(orc, "swing.box.side"), 8);
    EXPECT_EQ(Get(orc, "swing.odds"), 100);
    EXPECT_EQ(Get(orc, "swing.split"), 50);
    EXPECT_EQ(Get(orc, "swing.stand_behaviour"), 0);
    EXPECT_EQ(Get(orc, "swing.hop_behaviour"), 9);
    EXPECT_EQ(Get(orc, "club.windup_action"), 0x100);
    EXPECT_EQ(Get(orc, "club.step"), 1);
    EXPECT_EQ(Get(orc, "club.windup_end"), 0x0F);
    EXPECT_EQ(Get(orc, "club.hit_box.reach"), 0x19);
    EXPECT_EQ(Get(orc, "club.hit_box.behind"), 9);
    EXPECT_EQ(Get(orc, "club.hit_box.side"), 9);
    EXPECT_EQ(Get(orc, "club.strike_action"), 0x200);
    EXPECT_EQ(Get(orc, "club.swing_end"), 0x1E);
}

class EnemyAiRoms : public ::testing::Test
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

class EnemyAiDisassembly : public ::testing::Test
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

TEST(EnemyAi, Modules)
{
    // ai_common first, then the ported routines, each once
    const auto& modules = EnemyAi::Modules();
    ASSERT_FALSE(modules.empty());
    EXPECT_EQ(modules.front(), "ai_common");
    EXPECT_EQ(std::set<std::string>(modules.begin(), modules.end()).size(), modules.size());
    for (const char* routine : { "Orc1", "Giant1", "Giant2", "Giant3", "Knight1", "Knight2", "Knight3", "Golem1", "Golem2",
                                "Orc2", "Orc3", "Lizard1", "Lizard2", "Lizard3", "Skeleton1", "Skeleton2", "Skeleton3" })
    {
        EXPECT_TRUE(EnemyAi::IsModule(routine)) << routine;
    }
    EXPECT_EQ(EnemyAi::File("Orc1"), "code/gamelogic/ai/enemies/orc1.asm");
    EXPECT_EQ(EnemyAi::File("ai_common"), "code/gamelogic/ai/enemyaicommon.asm");
    EXPECT_FALSE(EnemyAi::IsModule("Golem3")); // type 148 runs Golem2
    EXPECT_THROW(EnemyAi::Schema("Golem3"), std::out_of_range);
    // Each value's range is its operand's: a word, a byte, an addq's count
    const auto& schema = EnemyAi::Schema("Orc1");
    ASSERT_EQ(schema.size(), 45u);
    for (const auto& v : schema)
    {
        const int64_t max = v.name == "club.step" ? 8 : (v.name == "club.windup_end" || v.name == "club.swing_end") ? 0xFF : 0xFFFF;
        EXPECT_EQ(v.max, max) << v.name;
        EXPECT_EQ(v.min, v.name == "club.step" ? 1 : 0) << v.name;
    }
    // No structure among the values: the state codes, bit numbers and masks stay the code's
    for (const auto& v : schema)
    {
        EXPECT_FALSE(Contains(v.name, "state") || Contains(v.name, "mask") || Contains(v.name, "bit")) << v.name;
    }
}

TEST(EnemyAi, Bodies)
{
    for (const auto& module : EnemyAi::Modules())
    {
        const std::string& body = EnemyAi::CanonicalBody(module);
        // "-- ai_api: N", N the level its kit came at: 10 to EnemyAi::AI_API
        bool header = false;
        for (int level = 10; level <= EnemyAi::AI_API; ++level)
        {
            header = header || body.rfind("-- ai_api: " + std::to_string(level) + "\n", 0) == 0;
        }
        EXPECT_TRUE(header) << module;
        EXPECT_FALSE(EnemyAi::CheckBody(module, body)) << module;
        // Line endings aside
        std::string crlf;
        for (const char c : body)
        {
            crlf += c == '\n' ? std::string("\r\n") : std::string(1, c);
        }
        EXPECT_FALSE(EnemyAi::CheckBody(module, crlf)) << module;
    }
    std::string edited = EnemyAi::CanonicalBody("Orc1");
    const auto at = edited.find("e.ai_state = 0x23");
    ASSERT_NE(at, std::string::npos);
    edited.replace(at, 17, "e.ai_state = 0x24");
    const auto why = EnemyAi::CheckBody("Orc1", edited);
    ASSERT_TRUE(why);
    EXPECT_TRUE(Contains(*why, "line ") && Contains(*why, "e.ai_state = 0x23")) << *why;
    EXPECT_TRUE(EnemyAi::CheckBody("Orc1", EnemyAi::CanonicalBody("Orc1") + "-- more\n"));
    EXPECT_TRUE(EnemyAi::CheckBody("Orc1", EnemyAi::CanonicalBody("Orc1").substr(0, 40)));
    // The routines reach ai_common through the kit, and define themselves under their names
    EXPECT_TRUE(Contains(EnemyAi::CanonicalBody("Orc1"), "local common = ai.common"));
    EXPECT_TRUE(Contains(EnemyAi::CanonicalBody("Orc1"), "return ai.define(\"Orc1\""));
}

TEST(EnemyAi, YamlRoundTripAndRefusals)
{
    EnemyAi::Params stock;
    for (const auto& v : EnemyAi::Schema("Orc1"))
    {
        stock.emplace_back(v.name, v.name == "club.step" ? 1 : 0x10);
    }
    const std::string text = EnemyAi::ToYaml("Orc1", stock);
    EXPECT_TRUE(Contains(text, "detect: {ahead: 0x10, behind: 0x10, side: 0x10}")) << text;
    EXPECT_TRUE(Contains(text, "pounce:\n  outer: {ahead: 0x10, behind: 0x10, side: 0x10}\n")) << text;
    EXPECT_TRUE(Contains(text, "  odds: 16\n")) << text; // decimal, as the disassembly writes #1000
    EXPECT_EQ(EnemyAi::FromYaml("Orc1", text), stock);
    const auto refused = [&](const std::string& from, const std::string& to, const std::string& reason) {
        std::string t = text;
        const auto at = t.find(from);
        ASSERT_NE(at, std::string::npos) << from;
        t.replace(at, from.size(), to);
        try
        {
            EnemyAi::FromYaml("Orc1", t);
            ADD_FAILURE() << "accepted: " << reason;
        }
        catch (const std::runtime_error& e)
        {
            EXPECT_TRUE(Contains(e.what(), reason)) << e.what();
        }
    };
    refused("detect: {ahead: 0x10, ", "detect: {", "detect has no ahead");
    refused("detect: {ahead: 0x10,", "detect: {ahead: 0x10, far: 1,", "unknown key detect.far");
    refused("  odds: 16\n", "  odds: 0x10000\n", "pounce.odds is 0x10000: it must be 0 to 65535");
    refused("  step: 1\n", "  step: 9\n", "club.step is 9: it must be 1 to 8");
    refused("  step: 1\n", "  step: 0\n", "club.step is 0");
    refused("  swing_end: 0x10\n", "  swing_end: 0x100\n", "club.swing_end is 0x100: it must be 0 to 255");
    refused("  odds: 16\n", "  odds: -1\n", "pounce.odds is -1");
    refused("  odds: 16\n", "  odds: 1.5\n", "pounce.odds is 1.5");
    refused("  odds: 16\n", "  odds: [1]\n", "pounce.odds is not a number");
    refused("detect: {", "state: 1\ndetect: {", "unknown key state");
    refused("  odds: 16\n", "  odds: {a: 1}\n", "pounce.odds is not a number");
    // A key given twice, at the top or nested, is refused (the YAML reader would keep one of them)
    refused("detect: {", "detect: {ahead: 0x10, behind: 0x10, side: 0x10}\ndetect: {", "repeated key detect");
    refused("detect: {ahead: 0x10,", "detect: {ahead: 0x10, ahead: 0x20,", "repeated key detect.ahead");
    refused("  odds: 16\n", "  odds: 16\n  odds: 17\n", "repeated key pounce.odds");
}

// The lookups a tool may make from threads (their caches are filled under a lock): every thread
// sees the same schemas, files and bodies
TEST(EnemyAi, CachesAcrossThreads)
{
    std::vector<std::thread> threads;
    std::vector<std::string> seen(16);
    for (std::size_t k = 0; k < seen.size(); ++k)
    {
        threads.emplace_back([&seen, k] {
            std::string all;
            for (int round = 0; round < 20; ++round)
            {
                all.clear();
                for (const auto& module : EnemyAi::Modules())
                {
                    all += EnemyAi::File(module) + ":" + std::to_string(EnemyAi::Schema(module).size()) + ":" +
                           std::to_string(EnemyAi::CanonicalBody(module).size()) + ";";
                }
            }
            seen[k] = all;
        });
    }
    for (auto& thread : threads)
    {
        thread.join();
    }
    for (const auto& one : seen)
    {
        EXPECT_EQ(one, seen.front());
    }
}

// The canonical bodies are the game's integer code, run once per call with nothing kept: no float
// arithmetic ("/", "^"), at most one random draw a statement (Lua leaves the order of a
// statement's operands open), no to-be-closed variables, finalizers or coroutines, and no global
// but ai and player (what the engine's stock environment holds besides Lua's own functions)
TEST(EnemyAi, BodyLint)
{
    for (const auto& module : EnemyAi::Modules())
    {
        std::istringstream in(EnemyAi::CanonicalBody(module));
        std::string line;
        int number = 0;
        while (std::getline(in, line))
        {
            ++number;
            const std::string where = module + ".lua line " + std::to_string(number) + ": " + line;
            const std::string code = line.substr(0, line.find("--"));
            for (std::size_t at = code.find('/'); at != std::string::npos; at = code.find('/', at + 2))
            {
                EXPECT_TRUE(at + 1 < code.size() && code[at + 1] == '/') << "float division: " << where;
            }
            EXPECT_EQ(code.find('^'), std::string::npos) << "float power: " << where;
            for (const char* banned : { "<close>", "__gc", "coroutine", "setmetatable", "rawset", "load(", "require", "_G", "_ENV" })
            {
                EXPECT_FALSE(Contains(code, banned)) << banned << ": " << where;
            }
            std::size_t draws = 0;
            for (std::size_t at = code.find("ai.random("); at != std::string::npos; at = code.find("ai.random(", at + 1))
            {
                ++draws;
            }
            EXPECT_LE(draws, 1u) << "two draws in a statement: " << where;
            // Globals: a name followed by '.', ':', '(' or '[' that no local or field gives
            for (const char* global : { "math.", "string.", "table.", "utf8.", "os.", "debug.", "random(", "entity(", "flag(", "game.", "vars." })
            {
                const auto at = code.find(global);
                EXPECT_TRUE(at == std::string::npos || (at > 0 && (code[at - 1] == '.' || code[at - 1] == '_' || std::isalnum(static_cast<unsigned char>(code[at - 1])))))
                    << "a global the stock environment hasn't (" << global << "): " << where;
            }
        }
    }
}

TEST_F(EnemyAiRoms, EachRelease)
{
    std::map<std::string, std::string> yaml;
    for (const auto& path : g_rom_paths)
    {
        SCOPED_TRACE(path);
        const SpriteData sd(Rom{ std::filesystem::path(path) });
        ASSERT_TRUE(sd.GetEnemyAiParams()) << sd.GetEnemyAiParamsError();
        CheckStock(*sd.GetEnemyAiParams());
        // The routines' names: the bank's other code still the stock routines'
        ASSERT_TRUE(sd.GetEnemyAiRoutines()) << sd.GetEnemyAiRoutinesError();
        EXPECT_EQ(sd.GetEnemyAiRoutines()->front(), "Orc1");
        for (const auto& module : EnemyAi::Modules())
        {
            yaml[path] += sd.GetEnemyAiParamsYaml(module);
        }
    }
    for (const auto& [path, text] : yaml)
    {
        EXPECT_EQ(text, yaml.begin()->second) << path;
    }
}

TEST_F(EnemyAiRoms, WritesIntoTheRom)
{
    for (const auto& path : g_rom_paths)
    {
        SCOPED_TRACE(path);
        const Rom rom{ std::filesystem::path(path) };
        SpriteData sd(rom);
        auto params = *sd.GetEnemyAiParams();
        sd.RefreshPendingWrites(rom);
        for (const auto& [name, bytes] : sd.GetPendingWrites())
        {
            EXPECT_NE(name.rfind("EnemyAi", 0), 0u) << name;
        }
        // A word, a byte, an addq's count, a behaviour, and ai_common's
        Put(params["Orc1"], "pounce.odds", 2000);
        Put(params["Orc1"], "club.swing_end", 0x40);
        Put(params["Orc1"], "club.step", 8);
        Put(params["Orc1"], "retreat.behaviour", 0x11);
        Put(params["ai_common"], "start_chase.behaviour", 5);
        ASSERT_TRUE(sd.SetEnemyAiParams(params));
        EXPECT_TRUE(sd.HasBeenModified());
        sd.RefreshPendingWrites(rom);
        std::size_t writes = 0;
        for (const auto& [name, bytes] : sd.GetPendingWrites())
        {
            writes += name.rfind("EnemyAi", 0) == 0;
        }
        EXPECT_EQ(writes, 5u);
        Rom out(rom);
        sd.InjectIntoRom(out);
        // Only the operands changed: in the modules' code, the bytes that differ are theirs
        std::size_t differ = 0;
        for (const auto& [begin, end] : EnemyAi::CodeRanges())
        {
            for (uint32_t a = begin; a < end; ++a)
            {
                differ += out.read<uint8_t>(a) != rom.read<uint8_t>(a);
            }
        }
        EXPECT_EQ(differ, 6u); // $3E8 -> $7D0 both bytes; $1E -> $40; addq #1 -> #8; $08 -> $11 and $06 -> $05 (their high bytes stay)
        const SpriteData back(out);
        ASSERT_TRUE(back.GetEnemyAiParams()) << back.GetEnemyAiParamsError();
        EXPECT_EQ(*back.GetEnemyAiParams(), params);
        // The rest of the bank is still the stock routines'
        ASSERT_TRUE(back.GetEnemyAiRoutines()) << back.GetEnemyAiRoutinesError();
        // A value its operand can't hold is refused
        auto wide = params;
        Put(wide["Orc1"], "club.windup_end", 0x100);
        EXPECT_FALSE(sd.SetEnemyAiParams(wide));
        EXPECT_TRUE(sd.CheckEnemyAiParams(wide));
        // As is a value missing, or another module's
        auto missing = params;
        missing["Orc1"].pop_back();
        EXPECT_TRUE(sd.CheckEnemyAiParams(missing));
        auto renamed = params;
        renamed["Golem3"] = renamed["Orc1"];
        EXPECT_TRUE(sd.CheckEnemyAiParams(renamed));
        EXPECT_TRUE(sd.CheckEnemyAiParams(std::nullopt));
    }
}

TEST_F(EnemyAiRoms, ApplyYaml)
{
    const Rom rom{ std::filesystem::path(g_rom_paths.front()) };
    SpriteData sd(rom);
    const auto before = *sd.GetEnemyAiParams();
    std::string text = sd.GetEnemyAiParamsYaml("Orc1");
    EXPECT_TRUE(Contains(text, "detect: {ahead: 0x60, behind: 0x20, side: 0x30}")) << text;
    std::string error;
    ASSERT_TRUE(sd.ApplyEnemyAiParamsYaml("Orc1", text, &error)) << error;
    EXPECT_FALSE(sd.HasBeenModified());
    text.replace(text.find("odds: 1000"), 10, "odds: 1001");
    ASSERT_TRUE(sd.ApplyEnemyAiParamsYaml("Orc1", text, &error)) << error;
    EXPECT_EQ(Get(sd.GetEnemyAiParams()->at("Orc1"), "pounce.odds"), 1001);
    EXPECT_TRUE(sd.HasBeenModified());
    const auto now = *sd.GetEnemyAiParams();
    EXPECT_FALSE(sd.ApplyEnemyAiParamsYaml("Golem3", text, &error));
    EXPECT_TRUE(Contains(error, "no enemy AI module Golem3")) << error;
    EXPECT_FALSE(sd.ApplyEnemyAiParamsYaml("Orc1", text + "extra: 1\n", &error));
    EXPECT_TRUE(Contains(error, "unknown key extra")) << error;
    EXPECT_EQ(*sd.GetEnemyAiParams(), now);
    EXPECT_NE(*sd.GetEnemyAiParams(), before);
    // The archive's pair written back: the canonical body (line endings aside) with the values; an
    // edited body is refused, naming the routine and the line, and nothing changes
    const std::string body = EnemyAi::CanonicalBody("Orc1");
    std::string crlf;
    for (const char c : body)
    {
        crlf += c == '\n' ? std::string("\r\n") : std::string(1, c);
    }
    text.replace(text.find("odds: 1001"), 10, "odds: 1002");
    ASSERT_TRUE(sd.ApplyEnemyAiFiles("Orc1", text, crlf, &error)) << error;
    EXPECT_EQ(Get(sd.GetEnemyAiParams()->at("Orc1"), "pounce.odds"), 1002);
    const auto applied = *sd.GetEnemyAiParams();
    std::string edited = body;
    edited.replace(edited.find("e.ai_state = 0x23"), 17, "e.ai_state = 0x24");
    text.replace(text.find("odds: 1002"), 10, "odds: 1003");
    EXPECT_FALSE(sd.ApplyEnemyAiFiles("Orc1", text, edited, &error));
    EXPECT_TRUE(Contains(error, "entities/enemy_ai/Orc1.lua isn't liblandstalker's canonical body of Orc1") &&
                Contains(error, "e.ai_state = 0x23") && Contains(error, "a mod's Lua")) << error;
    EXPECT_FALSE(sd.ApplyEnemyAiFiles("Orc1", text, body + "-- tuned\n", &error));
    EXPECT_TRUE(Contains(error, "past the canonical body's end")) << error;
    EXPECT_EQ(*sd.GetEnemyAiParams(), applied);
    // ai_common's too: an edited one makes every routine a mod's, and is refused the same way
    EXPECT_FALSE(sd.ApplyEnemyAiFiles("ai_common", sd.GetEnemyAiParamsYaml("ai_common"), "return {}\n", &error));
    EXPECT_TRUE(Contains(error, "ai_common.lua isn't")) << error;
    EXPECT_TRUE(sd.ApplyEnemyAiFiles("ai_common", sd.GetEnemyAiParamsYaml("ai_common"), EnemyAi::CanonicalBody("ai_common"), &error))
        << error;
}

TEST_F(EnemyAiRoms, PatchedCodeIsRefused)
{
    const Rom rom{ std::filesystem::path(g_rom_paths.front()) };
    // Orc1's chase state: cmpi.b #$10,d0 at $1A4C9E becomes #$11 (structure, not a value)
    {
        Rom patched(rom);
        ASSERT_EQ(rom.read<uint8_t>(0x1A4CA1), 0x10);
        patched.write<uint8_t>(0x11, 0x1A4CA1);
        const SpriteData sd(patched);
        EXPECT_FALSE(sd.GetEnemyAiParams());
        const std::string& why = sd.GetEnemyAiParamsError();
        EXPECT_TRUE(Contains(why, "Orc1") && Contains(why, "$1A4C9E") && Contains(why, "cmpi.b #$10,d0") && Contains(why, "0c000011")) << why;
        EXPECT_TRUE(sd.CheckEnemyAiParams(SpriteData(rom).GetEnemyAiParams()));
        try
        {
            EnemyAi::ReadRom(patched, "Orc1");
            ADD_FAILURE();
        }
        catch (const std::runtime_error& e)
        {
            EXPECT_EQ(std::string(e.what()), why);
        }
    }
    // StartEnemyChase's hurt bit (bclr #IF_HURT): a bit number is structure
    {
        Rom patched(rom);
        ASSERT_EQ(rom.read<uint8_t>(0x1A8AC9), 0x01);
        patched.write<uint8_t>(0x02, 0x1A8AC9);
        const SpriteData sd(patched);
        EXPECT_FALSE(sd.GetEnemyAiParams());
        EXPECT_TRUE(Contains(sd.GetEnemyAiParamsError(), "ai_common") && Contains(sd.GetEnemyAiParamsError(), "$1A8AC6") &&
                    Contains(sd.GetEnemyAiParamsError(), "bclr #IF_HURT,InteractFlags(a5)"))
            << sd.GetEnemyAiParamsError();
    }
    // A byte hole whose high byte isn't 0 can't be a value either
    {
        Rom patched(rom);
        patched.write<uint8_t>(0x01, 0x1A4EA6 + 2);
        const SpriteData sd(patched);
        EXPECT_FALSE(sd.GetEnemyAiParams());
        EXPECT_TRUE(Contains(sd.GetEnemyAiParamsError(), "$1A4EA6")) << sd.GetEnemyAiParamsError();
    }
}

// The Giants', Knights' and Golems' routines (CB8): their stock values, Golem2's template shared
// with Golem1 (the same code but for its names and values), a box whose behind reaches in front
// (a word past $7FFF), value edits written back (the bank's hash taking the stock values back, so
// the other routines still read), and patched code refused naming the routine
TEST(EnemyAi, GiantKnightGolem)
{
    const auto giant = EnemyAi::StockParams("Giant1");
    EXPECT_EQ(Get(giant, "detect.behind"), 0x30);
    EXPECT_EQ(Get(giant, "threaten.box.behind"), 0xFFB8);
    EXPECT_EQ(Get(giant, "threaten.max_roll"), 25);
    EXPECT_EQ(Get(giant, "threaten.pose"), 0x100);
    EXPECT_EQ(Get(giant, "swing.split"), 70);
    EXPECT_EQ(Get(giant, "heavy_club.swing_end"), 0x2D);
    EXPECT_EQ(Get(EnemyAi::StockParams("Giant2"), "flurry.swing_end"), 0x60);
    EXPECT_EQ(Get(EnemyAi::StockParams("Giant3"), "pounce.strike_action"), 0x200);
    EXPECT_EQ(Get(EnemyAi::StockParams("Knight1"), "guard.max_roll"), 150);
    EXPECT_EQ(Get(EnemyAi::StockParams("Knight1"), "guard.hold_end"), 0x17);
    EXPECT_EQ(Get(EnemyAi::StockParams("Knight3"), "counter.max_roll"), 18);
    EXPECT_EQ(Get(EnemyAi::StockParams("Knight3"), "spear.hit_box.reach"), 0x29);
    // Golem2 is Golem1's code: the same schema and body, its own values
    ASSERT_EQ(EnemyAi::Schema("Golem1").size(), EnemyAi::Schema("Golem2").size());
    for (std::size_t i = 0; i < EnemyAi::Schema("Golem1").size(); ++i)
    {
        EXPECT_EQ(EnemyAi::Schema("Golem1")[i].name, EnemyAi::Schema("Golem2")[i].name);
    }
    EXPECT_EQ(Get(EnemyAi::StockParams("Golem1"), "approach.box.behind"), 0xFFD8);
    EXPECT_EQ(Get(EnemyAi::StockParams("Golem2"), "approach.box.behind"), 0xFFC0);
    EXPECT_EQ(Get(EnemyAi::StockParams("Golem2"), "approach.below"), 50);
    // The shared text, its name (the template's $ROUTINE) each routine's own
    std::string body = EnemyAi::CanonicalBody("Golem1");
    for (const std::string name : { "-- Golem1:", "Golem1.yaml", "EnemyAI_Golem1_", "\"Golem1\"" })
    {
        std::string renamed = name;
        renamed.replace(renamed.find("Golem1"), 6, "Golem2");
        for (std::size_t at = body.find(name); at != std::string::npos; at = body.find(name, at))
        {
            body.replace(at, name.size(), renamed);
        }
    }
    EXPECT_EQ(body, EnemyAi::CanonicalBody("Golem2"));
    EXPECT_TRUE(Contains(EnemyAi::CanonicalBody("Golem2"), "return ai.define(\"Golem2\""));
    EXPECT_FALSE(Contains(EnemyAi::CanonicalBody("Golem2"), "$ROUTINE"));
    const std::string yaml = EnemyAi::ToYaml("Giant1", giant);
    EXPECT_TRUE(Contains(yaml, "box: {ahead: 0x50, behind: 0xffb8, side: 0x20}")) << yaml;
    EXPECT_EQ(EnemyAi::FromYaml("Giant1", yaml), giant);
}

TEST_F(EnemyAiRoms, GiantKnightGolem)
{
    const Rom rom{ std::filesystem::path(g_rom_paths.front()) };
    SpriteData sd(rom);
    auto params = *sd.GetEnemyAiParams();
    Put(params["Giant1"], "threaten.box.behind", 0xFF00);
    Put(params["Knight3"], "counter.max_roll", 900);
    Put(params["Golem2"], "smash.step", 2);
    ASSERT_TRUE(sd.SetEnemyAiParams(params));
    sd.RefreshPendingWrites(rom);
    Rom out(rom);
    sd.InjectIntoRom(out);
    EXPECT_EQ(out.read<uint16_t>(0x1AB2E8), 0xFF00);
    EXPECT_EQ(out.read<uint16_t>(0x1A73CE), 900);
    EXPECT_EQ(out.read<uint16_t>(0x1AD2CE), 0x542D); // addq.b #2,AnimPhase(a5)
    const SpriteData back(out);
    ASSERT_TRUE(back.GetEnemyAiParams()) << back.GetEnemyAiParamsError();
    EXPECT_EQ(*back.GetEnemyAiParams(), params);
    ASSERT_TRUE(back.GetEnemyAiRoutines()) << back.GetEnemyAiRoutinesError();
    // Golem2's smash state: cmpi.b #$03,d0 becomes #$04 (structure)
    {
        Rom patched(rom);
        ASSERT_EQ(rom.read<uint16_t>(0x1AD2C2), 0x0C00);
        ASSERT_EQ(rom.read<uint8_t>(0x1AD2C5), 0x03);
        patched.write<uint8_t>(0x04, 0x1AD2C5);
        const SpriteData bad(patched);
        EXPECT_FALSE(bad.GetEnemyAiParams());
        EXPECT_TRUE(Contains(bad.GetEnemyAiParamsError(), "Golem2") && Contains(bad.GetEnemyAiParamsError(), "$1AD2C2") &&
                    Contains(bad.GetEnemyAiParamsError(), "cmpi.b #$03,d0"))
            << bad.GetEnemyAiParamsError();
        EXPECT_FALSE(bad.GetEnemyAiRoutines());
        EXPECT_TRUE(Contains(bad.GetEnemyAiRoutinesError(), "Golem2")) << bad.GetEnemyAiRoutinesError();
    }
    // A Knight's block: bset #CF_INVINCIBLE's bit number is structure
    {
        Rom patched(rom);
        ASSERT_EQ(rom.read<uint16_t>(0x1A7086), 0x08ED);
        ASSERT_EQ(rom.read<uint16_t>(0x1A7088), 0x0000);
        patched.write<uint8_t>(0x01, 0x1A7089);
        const SpriteData bad(patched);
        EXPECT_FALSE(bad.GetEnemyAiParams());
        EXPECT_TRUE(Contains(bad.GetEnemyAiParamsError(), "Knight1") && Contains(bad.GetEnemyAiParamsError(), "$1A7086"))
            << bad.GetEnemyAiParamsError();
    }
}

TEST(EnemyAi, OrcLizardSkeleton)
{
    // Each routine its own code: its own schema (the bands' behind a word, negative: the band's near
    // edge), the values the US binary's operands
    const std::map<std::string, std::size_t> sizes = { { "Orc2", 53 }, { "Orc3", 53 }, { "Lizard1", 52 }, { "Lizard2", 44 },
        { "Lizard3", 55 }, { "Skeleton1", 44 }, { "Skeleton2", 52 }, { "Skeleton3", 52 } };
    for (const auto& [module, size] : sizes)
    {
        EXPECT_EQ(EnemyAi::Schema(module).size(), size) << module;
        EXPECT_TRUE(Contains(EnemyAi::CanonicalBody(module), "return ai.define(\"" + module + "\"")) << module;
        for (const auto& v : EnemyAi::Schema(module))
        {
            EXPECT_FALSE(Contains(v.name, "state") || Contains(v.name, "mask") || Contains(v.name, "bit")) << module << " " << v.name;
        }
    }
    const auto orc2 = EnemyAi::StockParams("Orc2");
    EXPECT_EQ(Get(orc2, "detect.behind"), 0x30);
    EXPECT_EQ(Get(orc2, "pounce.max_roll"), 8);
    EXPECT_EQ(Get(orc2, "advance.behaviour"), 0x11);
    EXPECT_EQ(Get(orc2, "swing.split"), 60);
    EXPECT_EQ(Get(orc2, "moving_club.swing_end"), 0x1E);
    const auto orc3 = EnemyAi::StockParams("Orc3");
    EXPECT_EQ(Get(orc3, "detect.behind"), 0x40);
    EXPECT_EQ(Get(orc3, "leap.inner.side"), 0x20);
    EXPECT_EQ(Get(orc3, "swing.odds"), 100);
    EXPECT_EQ(Get(orc3, "swing.split"), 50);
    const auto lizard1 = EnemyAi::StockParams("Lizard1");
    EXPECT_EQ(Get(lizard1, "pause.box.behind"), 0xFFC0);
    EXPECT_EQ(Get(lizard1, "pounce.max_roll"), 25);
    EXPECT_EQ(Get(lizard1, "advance_slash.hit_box.reach"), 0x29);
    EXPECT_EQ(Get(lizard1, "slash2.strike_action"), 0x400);
    EXPECT_EQ(Get(EnemyAi::StockParams("Lizard2"), "pause.max_roll"), 6);
    const auto lizard3 = EnemyAi::StockParams("Lizard3");
    EXPECT_EQ(Get(lizard3, "rush.box.side"), 0x28);
    EXPECT_EQ(Get(lizard3, "rush_slash.below"), 8);
    EXPECT_EQ(Get(lizard3, "lunge_slash.lunge_end"), 0x19);
    const auto skeleton1 = EnemyAi::StockParams("Skeleton1");
    EXPECT_EQ(Get(skeleton1, "start_chase.behaviour"), 6);
    EXPECT_EQ(Get(skeleton1, "run_chase.behaviour"), 6);
    EXPECT_EQ(Get(skeleton1, "rush.box.behind"), 0xFFA0);
    EXPECT_EQ(Get(skeleton1, "lunge_thrust.action"), 0x300);
    EXPECT_EQ(Get(skeleton1, "lunge_thrust.thrust_end"), 0x0F);
    EXPECT_EQ(Get(EnemyAi::StockParams("Skeleton2"), "block.max_roll"), 60);
    EXPECT_EQ(Get(EnemyAi::StockParams("Skeleton2"), "block_hold.hold_end"), 0x28);
    EXPECT_EQ(Get(EnemyAi::StockParams("Skeleton3"), "block.max_roll"), 125);
    EXPECT_EQ(Get(EnemyAi::StockParams("Skeleton3"), "rush_thrust.below"), 0x18);
    // An addq's count 1 to 8, a byte compare's a byte
    for (const auto& v : EnemyAi::Schema("Skeleton1"))
    {
        if (v.name == "blade.step" || v.name == "lunge_thrust.step")
        {
            EXPECT_EQ(v.min, 1) << v.name;
            EXPECT_EQ(v.max, 8) << v.name;
        }
        if (v.name == "blade.swing_end" || v.name == "lunge_thrust.thrust_end")
        {
            EXPECT_EQ(v.max, 0xFF) << v.name;
        }
    }
    // Skeleton1's bone throw can't be reached: its operands are the code's, not values
    for (const auto& v : EnemyAi::Schema("Skeleton1"))
    {
        EXPECT_FALSE(Contains(v.name, "bone") || Contains(v.name, "projectile")) << v.name;
    }
    EXPECT_EQ(EnemyAi::Schema("Skeleton1").back().name, "lunge_thrust.thrust_end");
    const std::string yaml = EnemyAi::ToYaml("Lizard1", lizard1);
    EXPECT_TRUE(Contains(yaml, "box: {ahead: 0x48, behind: 0xffc0, side: 0x10}")) << yaml;
    EXPECT_EQ(EnemyAi::FromYaml("Lizard1", yaml), lizard1);
    // The bodies of the fields that came at level 11 say so
    EXPECT_EQ(EnemyAi::CanonicalBody("Lizard3").rfind("-- ai_api: 11\n", 0), 0u);
    EXPECT_EQ(EnemyAi::CanonicalBody("Skeleton2").rfind("-- ai_api: 11\n", 0), 0u);
    EXPECT_EQ(EnemyAi::CanonicalBody("Orc2").rfind("-- ai_api: 10\n", 0), 0u);
}

TEST_F(EnemyAiRoms, OrcLizardSkeleton)
{
    const Rom rom{ std::filesystem::path(g_rom_paths.front()) };
    SpriteData sd(rom);
    auto params = *sd.GetEnemyAiParams();
    Put(params["Orc2"], "moving_club.swing_end", 0x40);
    Put(params["Lizard1"], "pause.box.behind", 0xFF00);
    Put(params["Lizard3"], "rush_slash.below", 0x20);
    Put(params["Skeleton2"], "block.max_roll", 999);
    ASSERT_TRUE(sd.SetEnemyAiParams(params));
    sd.RefreshPendingWrites(rom);
    Rom out(rom);
    sd.InjectIntoRom(out);
    EXPECT_EQ(out.read<uint16_t>(0x1A510A), 0x0040);  // cmpi.b #$40,AnimPhase(a5)
    EXPECT_EQ(out.read<uint16_t>(0x1A682A), 0xFF00);  // move.w #$FF00,d6
    EXPECT_EQ(out.read<uint16_t>(0x1A6DE0), 0x0020);  // cmpi.b #$20,BehavParam(a5)
    EXPECT_EQ(out.read<uint16_t>(0x1A96F8), 999);     // cmpi.w #999,d7
    const SpriteData back(out);
    ASSERT_TRUE(back.GetEnemyAiParams()) << back.GetEnemyAiParamsError();
    EXPECT_EQ(*back.GetEnemyAiParams(), params);
    ASSERT_TRUE(back.GetEnemyAiRoutines()) << back.GetEnemyAiRoutinesError();
    // Skeleton2's head-on test: eori.b #DIR_FLIP's operand is structure
    {
        Rom patched(rom);
        ASSERT_EQ(rom.read<uint16_t>(0x1A96DA), 0x0A00);
        ASSERT_EQ(rom.read<uint16_t>(0x1A96DC), 0x0080);
        patched.write<uint8_t>(0x40, 0x1A96DD);
        const SpriteData bad(patched);
        EXPECT_FALSE(bad.GetEnemyAiParams());
        EXPECT_TRUE(Contains(bad.GetEnemyAiParamsError(), "Skeleton2") && Contains(bad.GetEnemyAiParamsError(), "$1A96DA") &&
                    Contains(bad.GetEnemyAiParamsError(), "eori.b #DIR_FLIP,d0"))
            << bad.GetEnemyAiParamsError();
        EXPECT_FALSE(bad.GetEnemyAiRoutines());
        EXPECT_TRUE(Contains(bad.GetEnemyAiRoutinesError(), "Skeleton2")) << bad.GetEnemyAiRoutinesError();
    }
    // Skeleton1's unreachable bone throw: its graphic ($78) is the code's too
    {
        Rom patched(rom);
        ASSERT_EQ(rom.read<uint16_t>(0x1A95A6), 0x143C);
        ASSERT_EQ(rom.read<uint16_t>(0x1A95A8), 0x0078);
        patched.write<uint8_t>(0x79, 0x1A95A9);
        const SpriteData bad(patched);
        EXPECT_FALSE(bad.GetEnemyAiParams());
        EXPECT_TRUE(Contains(bad.GetEnemyAiParamsError(), "Skeleton1") && Contains(bad.GetEnemyAiParamsError(), "$1A95A6"))
            << bad.GetEnemyAiParamsError();
    }
}

TEST(EnemyAi, UnicornNinjaBubbleHarpy)
{
    // CB8C's routines: a shared body where the code is shared (Unicorn1-3, Harpy1-3: one text under
    // each name), each routine its own values; the state codes, masks and shifts are structure
    const std::map<std::string, std::size_t> sizes = { { "Unicorn1", 42 }, { "Unicorn2", 42 }, { "Unicorn3", 42 }, { "Ninja1", 47 },
        { "Bubble1", 9 }, { "Bubble2", 14 }, { "Bubble3", 17 }, { "Harpy1", 46 }, { "Harpy2", 46 }, { "Harpy3", 46 } };
    for (const auto& [module, size] : sizes)
    {
        EXPECT_EQ(EnemyAi::Schema(module).size(), size) << module;
        const std::string body = EnemyAi::CanonicalBody(module);
        EXPECT_TRUE(Contains(body, "return ai.define(\"" + module + "\"")) << module;
        EXPECT_FALSE(Contains(body, "$ROUTINE")) << module;
        for (const auto& v : EnemyAi::Schema(module))
        {
            EXPECT_FALSE(Contains(v.name, "state") || Contains(v.name, "mask") || Contains(v.name, "bit")) << module << " " << v.name;
        }
    }
    const auto names = [](const std::string& module)
    {
        std::vector<std::string> out;
        for (const auto& v : EnemyAi::Schema(module))
        {
            out.push_back(v.name);
        }
        return out;
    };
    EXPECT_EQ(names("Unicorn2"), names("Unicorn1"));
    EXPECT_EQ(names("Unicorn3"), names("Unicorn1"));
    EXPECT_EQ(names("Harpy3"), names("Harpy1"));
    const auto u1 = EnemyAi::StockParams("Unicorn1");
    EXPECT_EQ(Get(u1, "confront.charge_max"), 80);
    EXPECT_EQ(Get(u1, "dodge.max_roll"), 30);
    EXPECT_EQ(Get(u1, "stare.pose"), 0x300);
    EXPECT_EQ(Get(u1, "thrust.stop_at"), 0x10);
    EXPECT_EQ(Get(EnemyAi::StockParams("Unicorn2"), "confront.charge_max"), 50);
    const auto u3 = EnemyAi::StockParams("Unicorn3");
    EXPECT_EQ(Get(u3, "confront.charge_max"), 30);
    EXPECT_EQ(Get(u3, "dodge.max_roll"), 0x50);
    EXPECT_EQ(Get(u3, "stare.pose"), 0x200);
    const auto ninja = EnemyAi::StockParams("Ninja1");
    EXPECT_EQ(Get(ninja, "stance.box.behind"), 0xFFC8);
    EXPECT_EQ(Get(ninja, "stance.max_roll"), 37);
    EXPECT_EQ(Get(ninja, "hold.flip_at"), 1);
    EXPECT_EQ(Get(ninja, "hold.action"), 0xFF);
    EXPECT_EQ(Get(ninja, "hold.pose"), 0x10);
    const auto bubble1 = EnemyAi::StockParams("Bubble1");
    EXPECT_EQ(Get(bubble1, "idle.move_behaviour"), 32);
    EXPECT_EQ(Get(bubble1, "wobble.previous_action"), 0xFFFF);
    const auto bubble3 = EnemyAi::StockParams("Bubble3");
    EXPECT_EQ(Get(bubble3, "hop.behaviour"), 34);
    EXPECT_EQ(Get(bubble3, "hop.brief_behaviour"), 33);
    EXPECT_EQ(Get(bubble3, "air.fall_action"), 0x200);
    EXPECT_EQ(Get(EnemyAi::StockParams("Harpy1"), "pounce.max_roll"), 12);
    EXPECT_EQ(Get(EnemyAi::StockParams("Harpy2"), "claw.split"), 50);
    // The bodies of the fields that came at level 11 say so
    EXPECT_EQ(EnemyAi::CanonicalBody("Unicorn2").rfind("-- ai_api: 11\n", 0), 0u);
    EXPECT_EQ(EnemyAi::CanonicalBody("Ninja1").rfind("-- ai_api: 11\n", 0), 0u);
    EXPECT_EQ(EnemyAi::CanonicalBody("Bubble3").rfind("-- ai_api: 11\n", 0), 0u);
    EXPECT_EQ(EnemyAi::CanonicalBody("Harpy3").rfind("-- ai_api: 10\n", 0), 0u);
}

TEST_F(EnemyAiRoms, UnicornNinjaBubbleHarpy)
{
    const Rom rom{ std::filesystem::path(g_rom_paths.front()) };
    SpriteData sd(rom);
    auto params = *sd.GetEnemyAiParams();
    Put(params["Unicorn3"], "stare.pose", 0x100);
    Put(params["Ninja1"], "hold.give_up", 0x40);
    Put(params["Bubble2"], "idle.hop_below", 0x10);
    Put(params["Harpy2"], "claw.split", 70);
    ASSERT_TRUE(sd.SetEnemyAiParams(params));
    sd.RefreshPendingWrites(rom);
    Rom out(rom);
    sd.InjectIntoRom(out);
    EXPECT_EQ(out.read<uint16_t>(0x1A92EC), 0x0100); // addi.w #ACT_ATTACK1,d0
    EXPECT_EQ(out.read<uint16_t>(0x1A6128), 0x0040); // cmpi.b #$40,d0
    EXPECT_EQ(out.read<uint16_t>(0x1ABA82), 0x0010); // cmpi.b #$10,d7
    EXPECT_EQ(out.read<uint16_t>(0x1ADE68), 70);     // cmpi.w #70,d7
    EXPECT_EQ(out.read<uint16_t>(0x1A8D6C), 0x0300); // Unicorn1's own stare pose untouched
    const SpriteData back(out);
    ASSERT_TRUE(back.GetEnemyAiParams()) << back.GetEnemyAiParamsError();
    EXPECT_EQ(*back.GetEnemyAiParams(), params);
    // Unicorn3's head-on test: eori.b #DIR_FLIP's operand is structure
    {
        Rom patched(rom);
        ASSERT_EQ(rom.read<uint16_t>(0x1A9146), 0x0A00);
        ASSERT_EQ(rom.read<uint16_t>(0x1A9148), 0x0080);
        patched.write<uint8_t>(0x40, 0x1A9149);
        const SpriteData bad(patched);
        EXPECT_FALSE(bad.GetEnemyAiParams());
        EXPECT_TRUE(Contains(bad.GetEnemyAiParamsError(), "Unicorn3") && Contains(bad.GetEnemyAiParamsError(), "$1A9146"))
            << bad.GetEnemyAiParamsError();
    }
}

TEST(EnemyAi, CastersAndTeleporters)
{
    // CB10's routines: the spectres and the reapers one body each (Reaper2's code saves its position
    // with move.l X(a5),d0 where the others' have move.l (a5),d0, the same bytes but another text: its
    // own values, the same names),
    // Ninja2, Ninja3 and the fireball (no values); the kit of level 13
    const std::map<std::string, std::size_t> sizes = { { "Spectre1", 51 }, { "Spectre2", 51 }, { "Spectre3", 51 }, { "Reaper1", 39 },
        { "Reaper2", 39 }, { "Reaper3", 39 }, { "Ninja2", 51 }, { "Ninja3", 48 }, { "SmallFireball", 0 } };
    for (const auto& [module, size] : sizes)
    {
        EXPECT_EQ(EnemyAi::Schema(module).size(), size) << module;
        const std::string body = EnemyAi::CanonicalBody(module);
        EXPECT_TRUE(Contains(body, "return ai.define(\"" + module + "\"")) << module;
        EXPECT_FALSE(Contains(body, "$ROUTINE")) << module;
        EXPECT_EQ(body.rfind("-- ai_api: 13\n", 0), 0u) << module;
    }
    const auto names = [](const std::string& module)
    {
        std::vector<std::string> out;
        for (const auto& v : EnemyAi::Schema(module))
        {
            out.push_back(v.name);
        }
        return out;
    };
    EXPECT_EQ(names("Spectre3"), names("Spectre1"));
    EXPECT_EQ(names("Reaper2"), names("Reaper1"));
    const auto s1 = EnemyAi::StockParams("Spectre1");
    EXPECT_EQ(Get(s1, "vanish.max_roll"), 8);
    EXPECT_EQ(Get(s1, "fireball.max_roll"), 12);
    EXPECT_EQ(Get(s1, "cast.strength"), 0x300);
    EXPECT_EQ(Get(s1, "materialise.height"), 0xF);
    EXPECT_EQ(Get(s1, "cast.throw_at"), 0x2D);
    EXPECT_EQ(Get(EnemyAi::StockParams("Spectre2"), "cast.strength"), 0x500);
    EXPECT_EQ(Get(EnemyAi::StockParams("Spectre3"), "vanish.max_roll"), 32);
    EXPECT_EQ(Get(EnemyAi::StockParams("Spectre3"), "cast.strength"), 0x700);
    const auto r2 = EnemyAi::StockParams("Reaper2");
    EXPECT_EQ(Get(r2, "hide.wait"), 0x2D);
    EXPECT_EQ(Get(r2, "behind.max_roll"), 300);
    EXPECT_EQ(Get(r2, "spot.ne"), 0x68);
    EXPECT_EQ(Get(EnemyAi::StockParams("Reaper3"), "cast.strength"), 0x800);
    EXPECT_EQ(Get(EnemyAi::StockParams("Ninja2"), "spot.se"), 0x18);
    EXPECT_EQ(Get(EnemyAi::StockParams("Ninja3"), "melee.split"), 70);
    // A cast's palette and projectile index LoadProjectilePalette's and SpawnSmallProjectile's
    // tables (1-based, three entries): the templates' min/max, not the moveq's range
    for (const std::string module : { "Spectre1", "Spectre2", "Spectre3", "Reaper1", "Reaper2", "Reaper3" })
    {
        for (const auto& v : EnemyAi::Schema(module))
        {
            if (v.name == "cast.palette" || v.name == "cast.projectile")
            {
                EXPECT_EQ(v.min, 1) << module << " " << v.name;
                EXPECT_EQ(v.max, 3) << module << " " << v.name;
            }
        }
        const std::string text = EnemyAi::ToYaml(module, EnemyAi::StockParams(module));
        for (const std::string key : { "palette: 0x1", "projectile: 0x1" })
        {
            ASSERT_TRUE(Contains(text, key)) << module << " " << text;
            for (const std::string to : { "0x0", "0x4" })
            {
                std::string t = text;
                t.replace(t.find(key), key.size(), key.substr(0, key.find(' ') + 1) + to);
                EXPECT_THROW(EnemyAi::FromYaml(module, t), std::runtime_error) << module << " " << key << " " << to;
            }
            std::string t = text;
            t.replace(t.find(key), key.size(), key.substr(0, key.find(' ') + 1) + "0x3");
            EXPECT_NO_THROW(EnemyAi::FromYaml(module, t)) << module << " " << key;
        }
    }
}

TEST_F(EnemyAiRoms, CastersAndTeleporters)
{
    const Rom rom{ std::filesystem::path(g_rom_paths.front()) };
    SpriteData sd(rom);
    auto params = *sd.GetEnemyAiParams();
    Put(params["Reaper2"], "cast.strength", 0x600);
    Put(params["Spectre2"], "vanish.max_roll", 20);
    Put(params["Ninja3"], "spot.nw", 0x20);
    ASSERT_TRUE(sd.SetEnemyAiParams(params));
    sd.RefreshPendingWrites(rom);
    Rom out(rom);
    sd.InjectIntoRom(out);
    EXPECT_EQ(out.read<uint16_t>(0x1AC7B8), 0x0600); // move.w #$600,d1
    EXPECT_EQ(out.read<uint16_t>(0x1AD64A), 20);     // cmpi.w #20,d7 (Spectre2's vanish)
    EXPECT_EQ(out.read<uint16_t>(0x1A66F8), 0x0020); // subi.w #$20,d1
    EXPECT_EQ(out.read<uint16_t>(0x1AC3CE), 0x0300); // Reaper1's own strength untouched
    const SpriteData back(out);
    ASSERT_TRUE(back.GetEnemyAiParams()) << back.GetEnemyAiParamsError();
    EXPECT_EQ(*back.GetEnemyAiParams(), params);
    // Reaper2's saved position (move.l X(a5),d0, assembled as move.l (a5),d0) is its code: a patch
    // to d1 is refused
    {
        Rom patched(rom);
        ASSERT_EQ(rom.read<uint16_t>(0x1AC668), 0x2015);
        patched.write<uint16_t>(0x2215, 0x1AC668);
        const SpriteData bad(patched);
        EXPECT_FALSE(bad.GetEnemyAiParams());
        EXPECT_TRUE(Contains(bad.GetEnemyAiParamsError(), "Reaper2")) << bad.GetEnemyAiParamsError();
    }
}

TEST(EnemyAi, AmbushersAndDrainers)
{
    // CB9's routines: the mushrooms and the worms (the status sources), the mimics, the ghosts (Ghost2
    // and Ghost3 one body, Ghost3 Ghost2's values' names), the ghost generator (CheckRespawnGhost's
    // graphics: the engine's respawn reads them) and the mummies (Mummy1 and Mummy2 one body); the kit
    // of level 13
    const std::map<std::string, std::size_t> sizes = { { "Mushroom1", 70 }, { "Mushroom2", 68 }, { "Mushroom3", 68 }, { "Worm1", 67 },
        { "Worm2", 80 }, { "Worm3", 81 }, { "Mimic1", 64 }, { "Mimic2", 68 }, { "Mimic3", 68 }, { "Ghost1", 24 }, { "Ghost2", 33 },
        { "Ghost3", 33 }, { "GhostGen", 3 }, { "Mummy1", 63 }, { "Mummy2", 63 }, { "Mummy3", 40 } };
    for (const auto& [module, size] : sizes)
    {
        EXPECT_EQ(EnemyAi::Schema(module).size(), size) << module;
        const std::string body = EnemyAi::CanonicalBody(module);
        EXPECT_TRUE(Contains(body, "return ai.define(\"" + module + "\"")) << module;
        EXPECT_FALSE(Contains(body, "$ROUTINE")) << module;
        EXPECT_EQ(body.rfind("-- ai_api: 13\n", 0), 0u) << module;
    }
    const auto names = [](const std::string& module)
    {
        std::vector<std::string> out;
        for (const auto& v : EnemyAi::Schema(module))
        {
            out.push_back(v.name);
        }
        return out;
    };
    EXPECT_EQ(names("Ghost3"), names("Ghost2"));
    EXPECT_EQ(names("Mummy2"), names("Mummy1"));
    const auto gen = EnemyAi::StockParams("GhostGen");
    EXPECT_EQ(Get(gen, "respawn.ghost_graphic"), 0x18);     // SpriteB_Ghost
    EXPECT_EQ(Get(gen, "respawn.generator_graphic"), 0x11); // SpriteB_GhostGen
    EXPECT_EQ(Get(EnemyAi::StockParams("Ghost1"), "draining.amount"), 0x80);
    EXPECT_EQ(Get(EnemyAi::StockParams("Ghost1"), "draining.wait"), 0x3C);
    EXPECT_EQ(Get(EnemyAi::StockParams("Ghost2"), "draining.amount"), 0x100);
    EXPECT_EQ(Get(EnemyAi::StockParams("Ghost2"), "grab.grab_below"), 90);
    EXPECT_EQ(Get(EnemyAi::StockParams("Mummy1"), "draining.amount"), 0x40);
    EXPECT_EQ(Get(EnemyAi::StockParams("Mummy1"), "draining.wait"), 0x28);
    EXPECT_EQ(Get(EnemyAi::StockParams("Mummy3"), "wait_rush.max_roll"), 31);
    EXPECT_EQ(Get(EnemyAi::StockParams("Mimic2"), "draining.amount"), 0x200);
    EXPECT_EQ(Get(EnemyAi::StockParams("Mimic3"), "drain.max_roll"), 5);
    EXPECT_EQ(Get(EnemyAi::StockParams("Mushroom2"), "spore_attack.poison_below"), 40);
    EXPECT_EQ(Get(EnemyAi::StockParams("Mushroom3"), "spore_attack.curse_below"), 70);
    EXPECT_EQ(Get(EnemyAi::StockParams("Worm3"), "breathing.paralysis_below"), 10);
}

TEST_F(EnemyAiRoms, AmbushersAndDrainers)
{
    const Rom rom{ std::filesystem::path(g_rom_paths.front()) };
    SpriteData sd(rom);
    auto params = *sd.GetEnemyAiParams();
    Put(params["Ghost1"], "draining.amount", 0x40);
    Put(params["Mummy3"], "draining.wait", 0x30);
    Put(params["GhostGen"], "respawn.generator_graphic", 0x12);
    Put(params["Mushroom3"], "spore_attack.curse_below", 80);
    ASSERT_TRUE(sd.SetEnemyAiParams(params));
    sd.RefreshPendingWrites(rom);
    Rom out(rom);
    sd.InjectIntoRom(out);
    EXPECT_EQ(out.read<uint16_t>(0x1A7698), 0x0040); // move.w #$40,d0 (Ghost1's drain)
    EXPECT_EQ(out.read<uint8_t>(0x1A839F), 0x30);    // cmpi.b #$30,d0 (Mummy3's wait)
    EXPECT_EQ(out.read<uint8_t>(0x1A8725), 0x12);    // cmpi.b #$12,SpriteGraphic(a0)
    EXPECT_EQ(out.read<uint8_t>(0x1AB21F), 80);      // cmpi.b #80,d7 (Mushroom3's curse)
    EXPECT_EQ(out.read<uint16_t>(0x1A7862), 0x0100); // Ghost2's own amount untouched
    const SpriteData back(out);
    ASSERT_TRUE(back.GetEnemyAiParams()) << back.GetEnemyAiParamsError();
    EXPECT_EQ(*back.GetEnemyAiParams(), params);
    // A drain's sound (trap #0; dc.w SND_GhostAbsorbHP) is the code's: another is refused
    {
        Rom patched(rom);
        ASSERT_EQ(rom.read<uint16_t>(0x1A768E), 0x005C);
        patched.write<uint16_t>(0x005D, 0x1A768E);
        const SpriteData bad(patched);
        EXPECT_FALSE(bad.GetEnemyAiParams());
        EXPECT_TRUE(Contains(bad.GetEnemyAiParamsError(), "Ghost1")) << bad.GetEnemyAiParamsError();
    }
}

TEST(EnemyAi, Bosses)
{
    // (CB12B) The bosses: Ifrit (its pits a dc.w table), Nole (TeleportBesidePlayer included: one line,
    // combat.yaml's), the stone and gold warrior (ScreenShake included) and Gola; the kit of level 14
    const std::map<std::string, std::size_t> sizes = { { "Ifrit", 97 }, { "Nole", 66 }, { "StoneWarrior", 35 }, { "Gola", 90 } };
    for (const auto& [module, size] : sizes)
    {
        EXPECT_EQ(EnemyAi::Schema(module).size(), size) << module;
        const std::string body = EnemyAi::CanonicalBody(module);
        EXPECT_TRUE(Contains(body, "return ai.define(\"" + module + "\"")) << module;
        EXPECT_EQ(body.rfind("-- ai_api: 14\n", 0), 0u) << module;
    }
    const auto ifrit = EnemyAi::StockParams("Ifrit");
    EXPECT_EQ(Get(ifrit, "teleport.pit_0"), 0x1B1D);
    EXPECT_EQ(Get(ifrit, "teleport.pit_3"), 0x2224);
    EXPECT_TRUE(std::none_of(ifrit.begin(), ifrit.end(), [](const auto& v) { return v.first == "teleport.sub"; })); // code: a nibble each
    EXPECT_EQ(Get(ifrit, "spawn.ne.ahead"), 1); // subq.b #1,d0
    EXPECT_EQ(Get(ifrit, "spawn.sw.left"), 0x200);
    const auto pits = std::find_if(EnemyAi::Schema("Ifrit").begin(), EnemyAi::Schema("Ifrit").end(),
                                   [](const auto& v) { return v.name == "teleport.pits"; });
    ASSERT_NE(pits, EnemyAi::Schema("Ifrit").end());
    EXPECT_EQ(pits->max, 4); // the table's entries
    const auto nole = EnemyAi::StockParams("Nole");
    EXPECT_EQ(Get(nole, "projectile.tiles"), 0x24C0);
    EXPECT_EQ(Get(nole, "projectile.kind"), 2);
    EXPECT_EQ(Get(nole, "reappear.height"), 0x1F);
    const auto warrior = EnemyAi::StockParams("StoneWarrior");
    EXPECT_EQ(Get(warrior, "quake.stun"), 8);
    EXPECT_EQ(Get(warrior, "quake.end_at"), 0x2D); // after the include
    EXPECT_EQ(Get(warrior, "far_quake.max_roll"), 6);
    const auto gola = EnemyAi::StockParams("Gola");
    EXPECT_EQ(Get(gola, "breath.flash_backdrop"), 0x000E);
    EXPECT_EQ(Get(gola, "quake.shake_swap"), 0x10);
    EXPECT_EQ(Get(gola, "dive.back_x"), 0x38);
    EXPECT_EQ(Get(gola, "rise.reach"), 0x18);
}

TEST_F(EnemyAiRoms, Bosses)
{
    // (CB12B) A pit's dc.w, a value after an include, a CRAM colour and a byte operand written back
    const Rom rom{ std::filesystem::path(g_rom_paths.front()) };
    SpriteData sd(rom);
    auto params = *sd.GetEnemyAiParams();
    Put(params["Ifrit"], "teleport.pit_2", 0x1B25);
    Put(params["StoneWarrior"], "quake.end_at", 0x30);
    Put(params["Gola"], "breath.flash_backdrop", 0x0E0E);
    Put(params["Gola"], "swoop.y", 0x17);
    Put(params["Nole"], "projectile.speed", 6);
    ASSERT_TRUE(sd.SetEnemyAiParams(params));
    sd.RefreshPendingWrites(rom);
    Rom out(rom);
    sd.InjectIntoRom(out);
    EXPECT_EQ(out.read<uint16_t>(0x1AE676), 0x1B25); // dc.w $1B25
    EXPECT_EQ(out.read<uint8_t>(0x1AEEC7), 0x30);    // cmpi.b #$30,AICounter(a5)
    EXPECT_EQ(out.read<uint16_t>(0x1AF2D8), 0x0E0E); // move.w #$0E0E,(VDP_DATA_REG).l
    EXPECT_EQ(out.read<uint8_t>(0x1AEFCB), 0x17);    // move.b #$17,Y(a5)
    EXPECT_EQ(out.read<uint8_t>(0x1AEBDD), 6);       // move.b #$06,Speed(a1)
    // ScreenShake's and TeleportBesidePlayer's bytes are combat.yaml's: no module writes them
    for (uint32_t a = 0x1AEE66; a < 0x1AEEC4; ++a)
    {
        ASSERT_EQ(out.read<uint8_t>(a), rom.read<uint8_t>(a));
    }
    const SpriteData back(out);
    ASSERT_TRUE(back.GetEnemyAiParams()) << back.GetEnemyAiParamsError();
    EXPECT_EQ(*back.GetEnemyAiParams(), params);
    // A pit past the table (teleport.pits' max) is refused
    auto wide = params;
    Put(wide["Ifrit"], "teleport.pits", 5);
    EXPECT_FALSE(sd.SetEnemyAiParams(wide));
}

TEST(EnemyAi, DuelBosses)
{
    // (CB12A) The bosses Miro (Nigel's too), Mir, Duke, Zak and Spinner (Spinner 1's and 2's): their
    // values, and the headers of their kit's levels (Miro's ai_common chase of 11; Mir's and Zak's pose,
    // direction and fall fields of 14)
    const std::map<std::string, std::pair<std::size_t, int>> sizes = { { "Spinner", { 44, 13 } }, { "Duke", { 44, 13 } },
        { "Miro", { 51, 11 } }, { "Mir", { 25, 14 } }, { "Zak", { 74, 14 } } };
    for (const auto& [module, size] : sizes)
    {
        EXPECT_EQ(EnemyAi::Schema(module).size(), size.first) << module;
        const std::string body = EnemyAi::CanonicalBody(module);
        EXPECT_TRUE(Contains(body, "return ai.define(\"" + module + "\"")) << module;
        EXPECT_EQ(body.rfind("-- ai_api: " + std::to_string(size.second) + "\n", 0), 0u) << module;
    }
    const auto spinner = EnemyAi::StockParams("Spinner");
    EXPECT_EQ(Get(spinner, "claw.end_at"), 0x14);
    EXPECT_EQ(Get(spinner, "claw.sound_at"), 0x05);
    const auto duke = EnemyAi::StockParams("Duke");
    EXPECT_EQ(Get(duke, "jab.odds"), 1000);
    const auto miro = EnemyAi::StockParams("Miro");
    EXPECT_EQ(Get(miro, "slash.hit_box.reach"), 0x21);
    const auto mir = EnemyAi::StockParams("Mir");
    EXPECT_EQ(Get(mir, "cast.strength"), 0x300);
    EXPECT_EQ(Get(mir, "cast.animation"), 8);
    EXPECT_EQ(Get(mir, "far.x_span"), 0xE0);
    EXPECT_EQ(Get(mir, "near.y"), 0x60);
    EXPECT_EQ(Get(mir, "cast.recover_frame"), 4);
    const auto zak = EnemyAi::StockParams("Zak");
    EXPECT_EQ(Get(zak, "dive.low"), 0x40);
    EXPECT_EQ(Get(zak, "dive.high"), 0x58);
    EXPECT_EQ(Get(zak, "throw.tiles"), 0x44C0);
    EXPECT_EQ(Get(zak, "throw.strength"), 0x1400);
    EXPECT_EQ(Get(zak, "throw.projectile"), 3);
    EXPECT_EQ(Get(zak, "fly.rise_end"), 0x1F);
    EXPECT_EQ(Get(zak, "fly.step"), 1); // addq.b #1
    EXPECT_EQ(Get(zak, "boomerang.box.behind"), 0xFFC0);
}

TEST_F(EnemyAiRoms, DuelBosses)
{
    // (CB12A) A cmpi.b byte, move.w and addi.w words, an addq's step and a TileSource word written back;
    // a step past addq's 8 and a palette past the table's three refused
    const Rom rom{ std::filesystem::path(g_rom_paths.front()) };
    SpriteData sd(rom);
    ASSERT_TRUE(sd.GetEnemyAiParams()) << sd.GetEnemyAiParamsError();
    auto params = *sd.GetEnemyAiParams();
    Put(params["Spinner"], "claw.end_at", 0x18);
    Put(params["Duke"], "jab.odds", 900);
    Put(params["Miro"], "slash.hit_box.reach", 0x28);
    Put(params["Mir"], "cast.strength", 0x500);
    Put(params["Mir"], "cast.animation", 0x10);
    Put(params["Zak"], "dive.high", 0x60);
    Put(params["Zak"], "throw.tiles", 0x44D0);
    Put(params["Zak"], "fly.step", 2);
    ASSERT_TRUE(sd.SetEnemyAiParams(params));
    sd.RefreshPendingWrites(rom);
    Rom out(rom);
    sd.InjectIntoRom(out);
    EXPECT_EQ(out.read<uint8_t>(0x1AE38F), 0x18);    // cmpi.b #$18,AICounter(a5)
    EXPECT_EQ(out.read<uint16_t>(0x1ACBF4), 900);    // move.w #900,d6
    EXPECT_EQ(out.read<uint16_t>(0x1ABE7A), 0x28);   // move.w #$28,d1
    EXPECT_EQ(out.read<uint16_t>(0x1AC0EA), 0x500);  // move.w #$500,d1
    EXPECT_EQ(out.read<uint16_t>(0x1AC076), 0x10);   // addi.w #$10,AnimationIndex(a5)
    EXPECT_EQ(out.read<uint16_t>(0x1ACF90), 0x60);   // move.w #$60,d0
    EXPECT_EQ(out.read<uint16_t>(0x1AD07E), 0x44D0); // move.w #$44D0,TileSource(a1)
    EXPECT_EQ(out.read<uint16_t>(0x1ACF26), 0x542D); // addq.b #2,AICounter(a5)
    const SpriteData back(out);
    ASSERT_TRUE(back.GetEnemyAiParams()) << back.GetEnemyAiParamsError();
    EXPECT_EQ(*back.GetEnemyAiParams(), params);
    auto wide = params;
    Put(wide["Zak"], "fly.step", 9);
    EXPECT_FALSE(sd.SetEnemyAiParams(wide));
    wide = params;
    Put(wide["Mir"], "cast.palette", 4);
    EXPECT_FALSE(sd.SetEnemyAiParams(wide));
}

// A release's ROM: 2 MiB
constexpr std::uintmax_t STOCK_ROM_SIZE = 0x200000;

TEST_F(EnemyAiDisassembly, ReadsAsTheRom)
{
    for (const auto& path : g_asm_paths)
    {
        SCOPED_TRACE(path);
        const SpriteData sd{ std::filesystem::path(path) };
        ASSERT_TRUE(sd.GetEnemyAiParams()) << sd.GetEnemyAiParamsError();
        CheckStock(*sd.GetEnemyAiParams());
        const auto bin = std::filesystem::path(path).replace_extension(".bin");
        if (std::filesystem::exists(bin) && std::filesystem::file_size(bin) == STOCK_ROM_SIZE)
        {
            const SpriteData rom{ Rom{ bin } };
            for (const auto& module : EnemyAi::Modules())
            {
                EXPECT_EQ(sd.GetEnemyAiParamsYaml(module), rom.GetEnemyAiParamsYaml(module)) << module;
            }
        }
    }
}

TEST_F(EnemyAiDisassembly, SavesInPlace)
{
    const std::filesystem::path main = g_asm_paths.front();
    const std::string orc = EnemyAi::File("Orc1");
    const std::string common = EnemyAi::File("ai_common");
    const auto original = ReadText(main.parent_path() / orc);
    const auto original_common = ReadText(main.parent_path() / common);
    const auto temp = std::filesystem::temp_directory_path() / "enemy_ai_tests_disasm";
    std::filesystem::remove_all(temp);
    std::filesystem::create_directories(temp);
    {
        SpriteData sd{ main };
        ASSERT_TRUE(sd.Save(temp));
        EXPECT_FALSE(std::filesystem::exists(temp / orc) && ReadText(temp / orc) != original);
    }
    auto params = *SpriteData{ main }.GetEnemyAiParams();
    Put(params["Orc1"], "pounce.behaviour", 6);      // a BHVS_ constant's value: written as its name
    Put(params["Orc1"], "club.strike_action", 0x300); // ACT_ATTACK3
    Put(params["Orc1"], "detect.ahead", 0x70);
    Put(params["Orc1"], "club.step", 2);
    {
        SpriteData sd{ main };
        ASSERT_TRUE(sd.SetEnemyAiParams(params));
        ASSERT_TRUE(sd.Save(temp));
    }
    const auto written = ReadText(temp / orc);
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
    ASSERT_EQ(changed.size(), 4u) << written;
    EXPECT_TRUE(Contains(changed[0], "#$0070,d5")) << changed[0];
    EXPECT_TRUE(Contains(changed[1], "#BHVS_CHASE,BehaviourLUTIndex(a5)")) << changed[1];
    EXPECT_TRUE(Contains(changed[2], "addq.b") && Contains(changed[2], "#$02,AnimPhase(a5)")) << changed[2];
    EXPECT_TRUE(Contains(changed[3], "#ACT_ATTACK3,QueuedAction(a5)")) << changed[3];
    // ai_common untouched
    EXPECT_FALSE(std::filesystem::exists(temp / common) && ReadText(temp / common) != original_common);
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
    {
        const SpriteData back{ temp / main.filename() };
        ASSERT_TRUE(back.GetEnemyAiParams()) << back.GetEnemyAiParamsError();
        EXPECT_EQ(*back.GetEnemyAiParams(), params);
    }
    // A patched line is refused, naming the file's line
    {
        std::string text = ReadText(temp / orc);
        const auto at = text.find("cmpi.b\t#$10,d0");
        ASSERT_NE(at, std::string::npos);
        text.replace(at, 14, "cmpi.b\t#$11,d0");
        const auto line = std::count(text.begin(), text.begin() + static_cast<std::ptrdiff_t>(at), '\n') + 1;
        std::ofstream(temp / orc, std::ios::binary) << text;
        const SpriteData back{ temp / main.filename() };
        EXPECT_FALSE(back.GetEnemyAiParams());
        EXPECT_TRUE(Contains(back.GetEnemyAiParamsError(), "Orc1 (" + orc + ") line " + std::to_string(line) + " isn't the code") &&
                    Contains(back.GetEnemyAiParamsError(), "cmpi.b\t#$11,d0") && Contains(back.GetEnemyAiParamsError(), "\"cmpi.b #$10,d0\""))
            << back.GetEnemyAiParamsError();
    }
    std::filesystem::remove_all(temp);
}

TEST_F(EnemyAiDisassembly, BossesSaveInPlace)
{
    // (CB12B) The dc.w after its label on one line (IfritCoordinates:dc.w $1B1D) and a value after an
    // include line (the Stone Warrior's _quakeEnd) written in place, read back
    const std::filesystem::path main = g_asm_paths.front();
    const std::string ifrit = EnemyAi::File("Ifrit");
    const std::string warrior = EnemyAi::File("StoneWarrior");
    const auto temp = std::filesystem::temp_directory_path() / "enemy_ai_tests_bosses";
    std::filesystem::remove_all(temp);
    std::filesystem::create_directories(temp);
    auto params = *SpriteData{ main }.GetEnemyAiParams();
    Put(params["Ifrit"], "teleport.pit_0", 0x1C1D);
    Put(params["StoneWarrior"], "quake.end_at", 0x30);
    {
        SpriteData sd{ main };
        ASSERT_TRUE(sd.SetEnemyAiParams(params));
        ASSERT_TRUE(sd.Save(temp));
    }
    const auto text = ReadText(temp / ifrit);
    EXPECT_TRUE(Contains(text, "IfritCoordinates:dc.w $1C1D")) << text;
    EXPECT_TRUE(Contains(ReadText(temp / warrior), "#$30,AICounter(a5)"));
    EXPECT_TRUE(Contains(ReadText(temp / warrior), "include         \"code/gamelogic/ai/screenshake.asm\""));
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
    {
        const SpriteData back{ temp / main.filename() };
        ASSERT_TRUE(back.GetEnemyAiParams()) << back.GetEnemyAiParamsError();
        EXPECT_EQ(*back.GetEnemyAiParams(), params);
    }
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
