#include <landstalker/dialogue/DialogueCode.h>

#include "DialogueProgram.h"
#include "DialogueRules.h"

#include <landstalker/main/Rom.h>
#include <landstalker/misc/Utils.h>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <set>

namespace Landstalker {
namespace Dialogue {

using namespace Detail;

namespace {

struct Full
{
    DialogueData data;
    ReadInput input;
    ReadOutput out;
    std::map<std::string, std::pair<uint32_t, int>> helpers; // ROM
    uint32_t articles_address = 0;                            // ROM
    uint32_t found_offsets_address = 0, use_offsets_address = 0; // ROM
    AsmContext context;                                       // asm
};

std::vector<Word> DecodeBlob(const std::vector<uint8_t>& bytes, uint16_t strings_begin, const std::string& where)
{
    if (bytes.size() % 2)
    {
        Fail(where + ": the Script blob has an odd size");
    }
    std::vector<Word> words;
    for (std::size_t i = 0; i < bytes.size(); i += 2)
    {
        const uint16_t bits = static_cast<uint16_t>((bytes[i] << 8) | bytes[i + 1]);
        std::string why;
        const auto w = DecodeWord(bits, strings_begin, &why);
        if (!w)
        {
            Fail(where + StrPrintf(": Script word $%04X: ", static_cast<unsigned>(i / 2)) + why);
        }
        words.push_back(*w);
    }
    return words;
}

Full ReadRomFull(const Rom& rom)
{
    Full f;
    DecodeRom(rom, f.input, f.helpers);
    ReadFunctions(f.input, f.data, f.out);
    ReadRulesRom(rom, f.helpers, f.input.program, f.data.rules, f.out.slots);
    const auto& p = f.input.program;
    const std::vector<uint8_t> blob(rom.get_vec().begin() + p.script_start, rom.get_vec().begin() + p.script_start + 2 * p.blob_words);
    f.data.script = DecodeBlob(blob, static_cast<uint16_t>(f.data.rules.strings_begin), "the ROM");
    ReadProgressRom(rom, f.data.progress, f.out.slots);
    f.data.item_articles = ReadArticlesRom(rom, f.helpers, &f.articles_address);
    f.data.item_found_offsets = ReadArticleOffsetsRom(rom, f.helpers, true, &f.found_offsets_address);
    f.data.item_use_offsets = ReadArticleOffsetsRom(rom, f.helpers, false, &f.use_offsets_address);
    return f;
}

Full ReadAsmFull(const AsmFiles& files, const AsmPaths& paths, const std::map<std::string, std::string>& defines, const BuildOptions& options)
{
    Full f;
    f.context.files = &files;
    f.context.defines = defines;
    f.context.options = options;
    for (const auto& include : paths.includes)
    {
        const auto it = files.find(include);
        if (it != files.cend())
        {
            ReadEquates(it->second, f.context.defines);
        }
    }
    DecodeAsm(f.context, { paths.char_funcs, paths.cutscene_funcs, paths.shop_funcs, paths.item_funcs }, paths.char_table,
        paths.cutscene_table, paths.shop_table, paths.item_table, f.input);
    ReadFunctions(f.input, f.data, f.out);
    ReadRulesAsm(f.context, paths, f.data.rules);
    const auto script = files.find(paths.script);
    if (script == files.cend())
    {
        Fail("the disassembly has no " + paths.script);
    }
    f.data.script = DecodeBlob(std::vector<uint8_t>(script->second.begin(), script->second.end()),
        static_cast<uint16_t>(f.data.rules.strings_begin), paths.script);
    ReadProgressAsm(f.context, paths.progress, f.input.program, f.data.progress, f.out.slots);
    if (!paths.articles.empty())
    {
        const auto articles = files.find(paths.articles);
        if (articles == files.cend())
        {
            Fail("the disassembly has no " + paths.articles);
        }
        f.data.item_articles = UnpackArticles(articles->second);
    }
    const auto words = [&](const std::string& path, std::vector<uint16_t>& out) {
        if (path.empty())
        {
            return;
        }
        const auto it = files.find(path);
        if (it == files.cend())
        {
            Fail("the disassembly has no " + path);
        }
        out = UnpackWords(it->second, path);
    };
    words(paths.found_offsets, f.data.item_found_offsets);
    words(paths.use_offsets, f.data.item_use_offsets);
    return f;
}

// ---- Enumerate ----

std::string ShapeOf(const Operand& o)
{
    switch (o.kind)
    {
    case Operand::Kind::NUMBER: return "n";
    case Operand::Kind::LOCAL: return "l:" + o.local;
    case Operand::Kind::TEXT_ITEM: return StrPrintf("t%lld", static_cast<long long>(o.value));
    case Operand::Kind::RECORD: return "r";
    case Operand::Kind::PRICE: return "p";
    case Operand::Kind::NUMBER_VARIABLE: return "v";
    case Operand::Kind::ALL_GOLD: return "g";
    }
    return "?";
}

// Whether the statement's operand value is one the code holds as a value (an immediate or a
// displacement)
bool OperandIsValue(const Statement& s)
{
    switch (s.kind)
    {
    case Statement::Kind::PLAY_SOUND:
    case Statement::Kind::RECORD_ACTION:
    case Statement::Kind::SLEEP:
    case Statement::Kind::SET_FLAG_ONCE:
    case Statement::Kind::CHECK_FLAG:
    case Statement::Kind::QUEUE_CUTSCENE:
    case Statement::Kind::SET_NUMBER:
    case Statement::Kind::ISLAND_MAP:
        return true;
    case Statement::Kind::SET_FLAG:
    case Statement::Kind::REMOVE_GOLD:
    case Statement::Kind::REMOVE_STATUS:
        return s.operand.kind == Operand::Kind::NUMBER || s.operand.kind == Operand::Kind::RECORD;
    case Statement::Kind::LET:
        return !s.flag;
    default:
        return false;
    }
}

std::string StatementShape(const Statement& s)
{
    std::string t = StrPrintf("%d|%s|%s|%d|%s|%04X|%d|%d", static_cast<int>(s.kind), s.label.c_str(), s.label2.c_str(),
        s.flag ? 1 : 0, s.name.c_str(), s.registers, static_cast<int>(s.actions.size()), static_cast<int>(s.progress.size()));
    if (s.kind == Statement::Kind::IF)
    {
        t += StrPrintf("|t%d%d", static_cast<int>(s.test.kind), s.test.holds ? 1 : 0);
        if (s.test.kind != Test::Kind::FLAG_WORD)
        {
            t += "|" + ShapeOf(s.test.operand);
        }
    }
    else if (s.kind == Statement::Kind::LET || s.kind == Statement::Kind::ANSWER)
    {
        t += "|" + ShapeOf(s.operand) + (s.flag ? StrPrintf("%lld", static_cast<long long>(s.operand.value)) : "");
    }
    else if (s.kind == Statement::Kind::TAKE_ITEM || s.kind == Statement::Kind::SHOP_ITEM_TEXT)
    {
        t += StrPrintf("|%lld", static_cast<long long>(s.operand.value));
    }
    else
    {
        t += "|" + ShapeOf(s.operand);
    }
    return t;
}

void Add(Values& v, const std::string& path, int64_t n)
{
    Val val;
    val.number = n;
    v.push_back({ path, val });
}
void AddAction(Values& v, const std::string& path, const Action& a)
{
    Val val;
    val.kind = Val::ACTION;
    val.action = a;
    v.push_back({ path, val });
}
void AddShape(Values& v, const std::string& path, const std::string& shape)
{
    Val val;
    val.kind = Val::SHAPE;
    val.shape = shape;
    v.push_back({ path, val });
}

} // namespace

namespace Detail {

Values Enumerate(const DialogueData& d)
{
    Values v;
    AddShape(v, "w/count", StrPrintf("%d", static_cast<int>(d.script.size())));
    for (std::size_t i = 0; i < d.script.size(); ++i)
    {
        std::string why;
        const auto bits = EncodeWord(d.script[i], static_cast<uint16_t>(d.rules.strings_begin), &why);
        if (bits)
        {
            Add(v, StrPrintf("w/%d", static_cast<int>(i)), *bits);
        }
        else
        {
            AddShape(v, StrPrintf("w/%d", static_cast<int>(i)), "invalid: " + why);
        }
    }
    AddShape(v, "t/characters/count", StrPrintf("%d", static_cast<int>(d.characters.size())));
    for (std::size_t i = 0; i < d.characters.size(); ++i)
    {
        AddAction(v, StrPrintf("t/characters/%d", static_cast<int>(i)), d.characters[i]);
    }
    AddShape(v, "t/cutscenes/count", StrPrintf("%d", static_cast<int>(d.cutscenes.size())));
    for (std::size_t i = 0; i < d.cutscenes.size(); ++i)
    {
        AddAction(v, StrPrintf("t/cutscenes/%d", static_cast<int>(i)), d.cutscenes[i]);
    }
    const std::vector<Function>* lists[4] = { &d.character_functions, &d.cutscene_functions, &d.shop_functions,
        &d.special_item_functions };
    for (int l = 0; l < 4; ++l)
    {
        std::string names;
        for (const auto& f : *lists[l])
        {
            names += f.name + ",";
        }
        AddShape(v, StrPrintf("fl/%d", l), names);
        for (const auto& f : *lists[l])
        {
            const std::string key = "f/" + f.name;
            std::string shape = "->" + f.falls_into;
            if (f.raw)
            {
                shape += "|raw:" + (f.raw->bytes ? std::string(f.raw->bytes->begin(), f.raw->bytes->end()) : std::string()) +
                    f.raw->text.value_or("");
            }
            for (const auto& s : f.statements)
            {
                shape += "\n" + StatementShape(s);
            }
            AddShape(v, key + "/shape", shape);
            for (std::size_t i = 0; i < f.statements.size(); ++i)
            {
                const auto& s = f.statements[i];
                const std::string sk = key + StrPrintf("/%d/", static_cast<int>(i));
                if (OperandIsValue(s))
                {
                    Add(v, sk + "op", s.operand.value);
                }
                if (s.kind == Statement::Kind::IF)
                {
                    if (s.test.kind == Test::Kind::FLAG_WORD)
                    {
                        Add(v, sk + "min", s.test.min);
                        Add(v, sk + "w", s.test.word);
                    }
                    else if (s.test.operand.kind == Operand::Kind::NUMBER || s.test.operand.kind == Operand::Kind::RECORD)
                    {
                        Add(v, sk + "op", s.test.operand.value);
                    }
                }
                for (std::size_t a = 0; a < s.actions.size(); ++a)
                {
                    AddAction(v, sk + StrPrintf("a%d", static_cast<int>(a)), s.actions[a]);
                }
                for (std::size_t r = 0; r < s.progress.size(); ++r)
                {
                    Add(v, sk + StrPrintf("p%d.q", static_cast<int>(r)), s.progress[r].quest);
                    Add(v, sk + StrPrintf("p%d.t", static_cast<int>(r)), s.progress[r].progress);
                    AddAction(v, sk + StrPrintf("p%d.a", static_cast<int>(r)), s.progress[r].action);
                }
            }
        }
    }
    AddShape(v, "s/count", StrPrintf("%d", static_cast<int>(d.shops.size())));
    for (std::size_t i = 0; i < d.shops.size(); ++i)
    {
        const auto& s = d.shops[i];
        const std::string key = StrPrintf("s/%d/", static_cast<int>(i));
        Add(v, key + "room", s.room);
        Add(v, key + "item_markup", s.item_markup);
        Add(v, key + "lifestock_markup", s.lifestock_markup);
        const Action* columns[5] = { &s.on_enter, &s.on_leave, &s.on_pick_up, &s.on_put_down, &s.on_steal };
        for (int c = 0; c < 5; ++c)
        {
            AddAction(v, key + StrPrintf("c%d", c), *columns[c]);
        }
    }
    AddShape(v, "x/count", StrPrintf("%d", static_cast<int>(d.special_items.size())));
    for (std::size_t i = 0; i < d.special_items.size(); ++i)
    {
        const auto& s = d.special_items[i];
        const std::string key = StrPrintf("x/%d/", static_cast<int>(i));
        std::string shape;
        for (const auto& c : s.columns)
        {
            shape += StrPrintf("%02X%c,", static_cast<int>(c.first), c.second.action ? 'a' : 'd');
        }
        AddShape(v, key + "shape", shape);
        Add(v, key + "item", s.item);
        Add(v, key + "room", s.room.value_or(0xFFFF));
        for (const auto& c : s.columns)
        {
            const std::string ck = key + StrPrintf("c%02X", static_cast<int>(c.first));
            if (c.second.action)
            {
                AddAction(v, ck, *c.second.action);
            }
            else
            {
                Add(v, ck, c.second.data);
            }
        }
    }
    {
        std::string shape;
        for (const auto& q : d.progress)
        {
            shape += StrPrintf("%lld:%d,", static_cast<long long>(q.quest), static_cast<int>(q.flags.size()));
        }
        AddShape(v, "q/shape", shape);
        for (std::size_t k = 0; k < d.progress.size(); ++k)
        {
            for (std::size_t i = 0; i < d.progress[k].flags.size(); ++i)
            {
                const std::string key = StrPrintf("q/%d/%d/", static_cast<int>(k), static_cast<int>(i));
                Add(v, key + "flag", d.progress[k].flags[i].flag);
                Add(v, key + "progress", d.progress[k].flags[i].progress);
            }
        }
    }
    {
        const Rules& r = d.rules;
        Add(v, "r/strings_begin", r.strings_begin);
        std::string shape;
        for (const auto& a : r.special_actions)
        {
            shape += StrPrintf("%d%c,", static_cast<int>(a.kind), a.found_string ? 'f' : 's');
        }
        AddShape(v, "r/special/shape", shape);
        for (std::size_t i = 0; i < r.special_actions.size(); ++i)
        {
            const auto& a = r.special_actions[i];
            const std::string key = StrPrintf("r/special/%d/", static_cast<int>(i));
            Add(v, key + "sound", a.sound);
            if (a.kind != SpecialAction::Kind::PLAY_MUSIC)
            {
                if (a.found_string)
                {
                    Add(v, key + "found_string", *a.found_string);
                }
                else
                {
                    Add(v, key + "string", a.string);
                }
            }
        }
        const YesNo& y = r.yes_no;
        Add(v, "r/yes_no/yes_string", y.yes_string);
        Add(v, "r/yes_no/no_string", y.no_string);
        Add(v, "r/yes_no/yes_x", y.yes_x);
        Add(v, "r/yes_no/no_x", y.no_x);
        Add(v, "r/yes_no/cursor_yes_x", y.cursor_yes_x);
        Add(v, "r/yes_no/cursor_no_x", y.cursor_no_x);
        Add(v, "r/yes_no/cursor_y", y.cursor_y);
        Add(v, "r/yes_no/cursor_size", y.cursor_size);
        Add(v, "r/yes_no/cursor_tile", y.cursor_tile);
        Add(v, "r/yes_no/blink_step", y.blink_step);
        Add(v, "r/yes_no/confirm_sound", y.confirm_sound);
        AddShape(v, "r/speaker", StrPrintf("%d%d%d", r.speaker_name.newline, r.speaker_name.talk_mode, r.speaker_name.reset_items));
        Add(v, "r/skeleton_priest_sprite", r.skeleton_priest_sprite);
        AddAction(v, "r/error/room", Action::Script(r.error_scripts.room));
        AddAction(v, "r/error/slot", Action::Script(r.error_scripts.slot));
        AddAction(v, "r/error/speaker", Action::Script(r.error_scripts.speaker));
        AddAction(v, "r/error/progress", Action::Script(r.error_scripts.progress));
        AddAction(v, "r/error/shop", Action::Script(r.error_scripts.shop));
        AddShape(v, "r/textbox", r.textbox_waits_for_block_copies ? "wait" : "");
        Add(v, "r/no_money/stop_sound", r.no_money.stop_sound);
        Add(v, "r/no_money/restore_sound", r.no_money.restore_sound);
        const SpellBook& b = r.spell_book;
        Add(v, "r/spell_book/clear", b.clear);
        Add(v, "r/spell_book/wave", b.wave);
        const std::pair<const char*, int64_t> table[] = { { "phase", b.first.phase }, { "step", b.first.step },
            { "step_growth", b.first.step_growth }, { "amplitude", b.first.amplitude }, { "amplitude_step", b.first.amplitude_step },
            { "amplitude_growth", b.first.amplitude_growth }, { "count", b.first.count },
            { "second_amplitude_step", b.second_amplitude_step }, { "second_count", b.second_count } };
        for (const auto& [name, value] : table)
        {
            Add(v, std::string("r/spell_book/table/") + name, value);
        }
        for (const auto& [key, ramp] : { std::pair{ "r/spell_book/pulse/", &b.pulse }, std::pair{ "r/spell_book/settle/", &b.settle } })
        {
            const std::string k = key;
            Add(v, k + "red", ramp->red);
            Add(v, k + "green", ramp->green);
            Add(v, k + "blue", ramp->blue);
            Add(v, k + "lines", ramp->lines);
            Add(v, k + "sleep", ramp->sleep);
            Add(v, k + "steps", ramp->steps);
        }
        Add(v, "r/spell_book/frames", b.frames);
        Add(v, "r/spell_book/first_row", b.first_row);
        Add(v, "r/spell_book/rows", b.rows);
        Add(v, "r/spell_book/shift", b.shift);
        const CurePalette& c = r.cure_palette;
        Add(v, "r/cure_palette/lines", c.lines);
        Add(v, "r/cure_palette/sleep", c.sleep);
        Add(v, "r/cure_palette/steps", c.steps);
        for (const auto& [key, step] : { std::pair{ "r/cure_palette/first/", &c.first }, std::pair{ "r/cure_palette/second/", &c.second },
                 std::pair{ "r/cure_palette/settle/", &c.settle } })
        {
            const std::string k = key;
            Add(v, k + "red", step->red);
            Add(v, k + "green", step->green);
            Add(v, k + "blue", step->blue);
        }
    }
    AddShape(v, "art/count", StrPrintf("%d", static_cast<int>(d.item_articles.size())));
    for (std::size_t i = 0; i < d.item_articles.size(); ++i)
    {
        Add(v, StrPrintf("art/%d", static_cast<int>(i)), d.item_articles[i]);
    }
    AddShape(v, "fso/count", StrPrintf("%d", static_cast<int>(d.item_found_offsets.size())));
    for (std::size_t i = 0; i < d.item_found_offsets.size(); ++i)
    {
        Add(v, StrPrintf("fso/%d", static_cast<int>(i)), d.item_found_offsets[i]);
    }
    AddShape(v, "uso/count", StrPrintf("%d", static_cast<int>(d.item_use_offsets.size())));
    for (std::size_t i = 0; i < d.item_use_offsets.size(); ++i)
    {
        Add(v, StrPrintf("uso/%d", static_cast<int>(i)), d.item_use_offsets[i]);
    }
    return v;
}

} // namespace Detail

namespace {

[[noreturn]] void Structural(const std::string& path, const std::string& how)
{
    Fail("the dialogue data changes in structure at " + path + " (" + how + ")");
}

// The first path whose structure differs (a path missing or added, or a shape changed); empty if none
std::string StructureDiffers(const Values& a, const Values& b, const std::string& prefix = "")
{
    std::vector<const std::pair<std::string, Val>*> x, y;
    for (const auto& e : a)
    {
        if (e.first.compare(0, prefix.size(), prefix) == 0)
        {
            x.push_back(&e);
        }
    }
    for (const auto& e : b)
    {
        if (e.first.compare(0, prefix.size(), prefix) == 0)
        {
            y.push_back(&e);
        }
    }
    for (std::size_t i = 0; i < std::max(x.size(), y.size()); ++i)
    {
        if (i >= x.size() || i >= y.size())
        {
            return i < x.size() ? x[i]->first : y[i]->first;
        }
        if (x[i]->first != y[i]->first || x[i]->second.kind != y[i]->second.kind ||
            (x[i]->second.kind == Val::SHAPE && x[i]->second.shape != y[i]->second.shape))
        {
            return x[i]->first;
        }
    }
    return "";
}

std::vector<const Slot*> SlotsOf(const std::map<std::string, Slot>& slots, const std::string& path)
{
    std::vector<const Slot*> found;
    const auto it = slots.find(path);
    if (it != slots.cend())
    {
        found.push_back(&it->second);
    }
    for (int n = 2;; ++n)
    {
        const auto more = slots.find(path + StrPrintf("#%d", n));
        if (more == slots.cend())
        {
            break;
        }
        found.push_back(&more->second);
    }
    return found;
}

int64_t ActionWordValue(const Action& a, uint32_t base, const Full& f, const std::string& path)
{
    const auto& p = f.input.program;
    int64_t target = 0;
    if (a.kind == Action::Kind::SCRIPT)
    {
        if (a.script >= p.blob_words)
        {
            Fail(path + StrPrintf(": ScriptID $%X is past the Script blob", a.script));
        }
        return static_cast<int64_t>(p.script_start) + 2 * a.script + 1 - base;
    }
    const auto fn = f.out.function_at.find(a.function);
    if (fn != f.out.function_at.cend())
    {
        target = p.insns[fn->second].address;
    }
    else
    {
        const auto r = p.routines.find(a.function);
        if (r == p.routines.cend() || (a.function != CLEAR_TEXTBOX && a.function != GAIN_ITEM))
        {
            Fail(path + ": " + a.function + " is none of the ROM's functions");
        }
        target = r->second;
    }
    return target - base;
}

std::vector<uint8_t> Bytes(int64_t value, int size)
{
    std::vector<uint8_t> b(size);
    for (int i = size - 1; i >= 0; --i)
    {
        b[i] = static_cast<uint8_t>(value & 0xFF);
        value >>= 8;
    }
    return b;
}

void CheckRange(int64_t v, int64_t lo, int64_t hi, const std::string& path)
{
    if (v < lo || v > hi)
    {
        Fail(path + StrPrintf(": %lld doesn't fit the code's operand (%lld to %lld)", static_cast<long long>(v),
            static_cast<long long>(lo), static_cast<long long>(hi)));
    }
}

} // namespace

std::vector<std::string> AsmPaths::All() const
{
    std::vector<std::string> all{ script, char_table, char_funcs, cutscene_table, cutscene_funcs, shop_table, shop_funcs, item_table,
        item_funcs, progress, interpreter, speaker, church, prompts, string_print, textbox, shop_pricing, visual_fx };
    for (const std::string* path : { &articles, &found_offsets, &use_offsets })
    {
        if (!path->empty())
        {
            all.push_back(*path);
        }
    }
    all.insert(all.end(), includes.cbegin(), includes.cend());
    return all;
}

AsmPaths AsmPaths::FromMain(const std::string& main_asm)
{
    std::map<std::string, std::string> by_label;
    for (const auto& text : SplitLines(main_asm))
    {
        const auto line = ParseLine(text);
        if (!line || line->label.empty() || line->operands.empty())
        {
            continue;
        }
        const std::string m = Lower(line->mnemonic);
        if (m != "include" && m != "incbin")
        {
            continue;
        }
        std::string path = Trim(line->operands[0].text);
        if (path.size() >= 2 && (path.front() == '"' || path.front() == '\''))
        {
            path = path.substr(1, path.size() - 2);
        }
        by_label[line->label] = path;
    }
    AsmPaths p;
    const auto need = [&](const char* label, std::string& path) {
        const auto it = by_label.find(label);
        if (it == by_label.cend())
        {
            Fail(std::string("the entry point has no ") + label + " include");
        }
        path = it->second;
    };
    need("Script", p.script);
    need("CharacterScriptTable", p.char_table);
    need("CharacterScriptFuncs", p.char_funcs);
    need("CutsceneScriptTable", p.cutscene_table);
    need("CutsceneScriptFuncs", p.cutscene_funcs);
    need("ShopScript", p.shop_table);
    need("ShopScriptFuncs", p.shop_funcs);
    need("ShopSpecialItemsScript", p.item_table);
    need("ShopSpecialItemsFuncs", p.item_funcs);
    need("ScriptProgressFlags", p.progress);
    const auto articles = by_label.find("ItemArticles");
    p.articles = articles != by_label.cend() ? articles->second : std::string();
    const auto found_offsets = by_label.find("ItemFoundStringOffsets");
    p.found_offsets = found_offsets != by_label.cend() ? found_offsets->second : std::string();
    const auto use_offsets = by_label.find("ItemUseStringOffsets");
    p.use_offsets = use_offsets != by_label.cend() ? use_offsets->second : std::string();
    return p;
}

DialogueData ReadRom(const Rom& rom)
{
    return ReadRomFull(rom).data;
}

std::map<std::string, uint32_t> FindRoutines(const Rom& rom)
{
    std::map<std::string, uint32_t> r;
    for (const auto& h : FindHelpers(rom))
    {
        r[h.first] = h.second.first;
    }
    return r;
}

std::vector<std::pair<uint32_t, std::vector<uint8_t>>> EncodeRom(const Rom& rom, const DialogueData& data)
{
    for (const auto& problem : { SpellBookProblem(data.rules.spell_book), CurePaletteProblem(data.rules.cure_palette) })
    {
        if (problem)
        {
            Fail("dialogue/rules.yaml " + *problem);
        }
    }
    const Full f = ReadRomFull(rom);
    const Values a = Enumerate(f.data);
    const Values b = Enumerate(data);
    if (const auto at = StructureDiffers(a, b); !at.empty())
    {
        Structural(at, "the ROM holds values only: use the disassembly");
    }
    std::vector<std::pair<uint32_t, std::vector<uint8_t>>> writes;
    const auto& rom_bytes = rom.get_vec();
    for (std::size_t i = 0; i < a.size(); ++i)
    {
        const auto& path = a[i].first;
        const Val& now = b[i].second;
        if (a[i].second == now)
        {
            continue;
        }
        if (path == "r/error/shop")
        {
            Fail("ErrorScripts.Shop is how a ROM's Script blob is found (FindShopOrError's inline ScriptID): a ROM keeps it; "
                "change it in the disassembly");
        }
        if (path.compare(0, 2, "w/") == 0)
        {
            const int index = std::stoi(path.substr(2));
            writes.push_back({ f.input.program.script_start + 2 * index, Bytes(now.number, 2) });
            continue;
        }
        if (path.compare(0, 4, "art/") == 0)
        {
            const int index = std::stoi(path.substr(4));
            const auto packed = PackArticles(data.item_articles);
            writes.push_back({ f.articles_address + index / 2, { packed[index / 2] } });
            continue;
        }
        if (path.compare(0, 4, "fso/") == 0 || path.compare(0, 4, "uso/") == 0)
        {
            const int index = std::stoi(path.substr(4));
            CheckRange(now.number, 0, 0xFFFF, path);
            writes.push_back({ (path[0] == 'f' ? f.found_offsets_address : f.use_offsets_address) + 2 * index, Bytes(now.number, 2) });
            continue;
        }
        const auto slots = SlotsOf(f.out.slots, path);
        if (slots.empty())
        {
            Structural(path, "the code holds no value there");
        }
        for (const Slot* s : slots)
        {
            if (s->kind == Slot::ACTION)
            {
                const int64_t w = ActionWordValue(now.action, s->base, f, path);
                CheckRange(w, -32768, 32767, path);
                writes.push_back({ s->address, Bytes(w, 2) });
                continue;
            }
            int64_t v = now.number + s->value_offset;
            if (s->shift == -1)
            {
                CheckRange(v, 1, 8, path);
                const uint16_t op = static_cast<uint16_t>((rom_bytes[s->address] << 8) | rom_bytes[s->address + 1]);
                writes.push_back({ s->address, Bytes((op & 0xF1FF) | ((v & 7) << 9), 2) });
                continue;
            }
            v <<= s->shift;
            switch (s->kind)
            {
            case Slot::BYTE:
                CheckRange(v, s->sign ? -128 : 0, s->sign ? 127 : 255, path);
                writes.push_back({ s->address, Bytes(v, 1) });
                break;
            case Slot::QUICK:
                CheckRange(v, -128, 127, path);
                writes.push_back({ s->address, Bytes(v, 1) });
                break;
            case Slot::WORD:
                CheckRange(v, s->sign ? -32768 : 0, s->sign ? 32767 : 65535, path);
                writes.push_back({ s->address, Bytes(v, 2) });
                break;
            case Slot::LONG:
                CheckRange(v, 0, 0xFFFFFFFFLL, path);
                writes.push_back({ s->address, Bytes(v, 4) });
                break;
            default:
                Structural(path, "the code holds no value there");
            }
        }
    }
    return writes;
}

DialogueData ReadAsm(const AsmFiles& files, const AsmPaths& paths, const std::map<std::string, std::string>& defines,
    const BuildOptions& options)
{
    return ReadAsmFull(files, paths, defines, options).data;
}

// ---------------------------------------------------------------------------------------------
// Writing the disassembly

namespace {

std::string FormatLike(const std::string& old_text, int64_t value, const Defines& defines)
{
    const std::string t = Trim(old_text);
    if (!t.empty() && (std::isalpha(static_cast<unsigned char>(t[0])) || t[0] == '_'))
    {
        if (Eval(t, defines) == value)
        {
            return t;
        }
        const auto us = t.find('_');
        if (us != std::string::npos)
        {
            const std::string prefix = t.substr(0, us + 1);
            for (const auto& d : defines)
            {
                if (d.first.compare(0, prefix.size(), prefix) == 0 && Eval(d.first, defines) == value)
                {
                    return d.first;
                }
            }
        }
    }
    if (!t.empty() && std::isdigit(static_cast<unsigned char>(t[0])) && value >= 0)
    {
        return StrPrintf("%0*lld", static_cast<int>(t.size()), static_cast<long long>(value));
    }
    const int digits = !t.empty() && t[0] == '$' ? static_cast<int>(t.size()) - 1 : 0;
    if (value < 0)
    {
        return StrPrintf("-$%0*llX", digits, static_cast<unsigned long long>(-value));
    }
    return StrPrintf("$%0*llX", digits, static_cast<unsigned long long>(value));
}

struct Edit
{
    std::size_t line, begin, end;
    std::string text;
};

class Writer
{
public:
    Writer(const Full& f, const DialogueData& now) : m_f(f), m_now(now) {}

    std::string Label(const std::string& function) const
    {
        const auto it = m_f.out.labels.find(function);
        return it != m_f.out.labels.cend() ? it->second : function;
    }

    // Records the edits that write path's new value into the disassembly's text
    void Value(const std::string& path, const Val& now, const Slot& s)
    {
        const auto& p = m_f.input.program;
        if (s.kind == Slot::ACTION)
        {
            const Insn& insn = p.insns[s.parts.at(0).insn];
            const auto& line = p.lines[insn.file][insn.line];
            std::string mnemonic, operand;
            if (now.action.kind == Action::Kind::SCRIPT)
            {
                mnemonic = "ScriptID";
                operand = insn.script ? FormatLike(insn.ops[0].text, now.action.script, {}) : StrPrintf("$%X", now.action.script);
            }
            else
            {
                mnemonic = "ScriptJump";
                operand = now.action.function == CLEAR_TEXTBOX || now.action.function == GAIN_ITEM ? now.action.function :
                    Label(now.action.function);
            }
            (void)line;
            m_edits[insn.file].push_back({ insn.line, insn.mnemonic_begin, insn.mnemonic_end, mnemonic });
            m_edits[insn.file].push_back({ insn.line, insn.ops[0].begin, insn.ops[0].end, operand });
            return;
        }
        int64_t v = now.number + s.value_offset;
        if (s.shift > 0)
        {
            v <<= s.shift;
        }
        if (s.kind == Slot::NONE || s.parts.empty())
        {
            Structural(path, "the disassembly holds no value there");
        }
        if (s.parts.front().size > 0)
        {
            // Data: the value's bytes, in their fields (a field may hold other values' bytes too)
            int remaining = 0;
            for (const auto& part : s.parts)
            {
                remaining += part.count;
            }
            for (const auto& part : s.parts)
            {
                remaining -= part.count;
                const int64_t bytes = (v >> (8 * remaining)) & ((1LL << (8 * part.count)) - 1);
                auto key = std::make_pair(part.insn, part.op);
                auto it = m_fields.find(key);
                if (it == m_fields.end())
                {
                    const Insn& insn = p.insns[part.insn];
                    int64_t field = 0;
                    for (std::size_t b = 0; b < insn.bytes.size(); ++b)
                    {
                        if (insn.byte_field[b] == part.op)
                        {
                            field = (field << 8) | insn.bytes[b];
                        }
                    }
                    it = m_fields.insert({ key, { field, part.size } }).first;
                }
                const int shift = 8 * (part.size - part.first - part.count);
                const int64_t mask = ((1LL << (8 * part.count)) - 1) << shift;
                it->second.first = (it->second.first & ~mask) | ((bytes << shift) & mask);
            }
            return;
        }
        for (const auto& part : s.parts)
        {
            const Insn& insn = p.insns[part.insn];
            const Opnd& o = insn.ops[part.op];
            std::string inner = o.text;
            if (!s.prefix.empty() && inner.compare(0, s.prefix.size(), s.prefix) == 0)
            {
                inner = inner.substr(s.prefix.size());
            }
            if (!s.suffix.empty() && inner.size() >= s.suffix.size() && inner.compare(inner.size() - s.suffix.size(), s.suffix.size(), s.suffix) == 0)
            {
                inner = inner.substr(0, inner.size() - s.suffix.size());
            }
            m_edits[insn.file].push_back({ insn.line, o.begin, o.end, s.prefix + FormatLike(inner, v, m_f.context.defines) + s.suffix });
        }
    }

    // The data fields' edits (after every Value)
    void Fields()
    {
        const auto& p = m_f.input.program;
        for (const auto& [key, field] : m_fields)
        {
            const Insn& insn = p.insns[key.first];
            const Opnd& o = insn.ops[key.second];
            int64_t value = field.first;
            if (Trim(o.text).rfind('-', 0) == 0 && value >= (1LL << (8 * field.second - 1)))
            {
                value -= 1LL << (8 * field.second);
            }
            m_edits[insn.file].push_back({ insn.line, o.begin, o.end, FormatLike(o.text, value, m_f.context.defines) });
        }
        m_fields.clear();
    }

    void Apply(AsmFiles& files) const
    {
        const auto& p = m_f.input.program;
        for (const auto& e : m_edits)
        {
            const std::string& path = p.files[e.first];
            auto lines = SplitLines(files.at(path));
            auto edits = e.second;
            std::sort(edits.begin(), edits.end(), [](const Edit& a, const Edit& b) {
                return a.line != b.line ? a.line < b.line : a.begin > b.begin;
            });
            for (const auto& edit : edits)
            {
                auto& line = lines[edit.line];
                line = line.substr(0, edit.begin) + edit.text + line.substr(edit.end);
            }
            files[path] = JoinLines(lines, files.at(path));
        }
    }

    bool Empty() const { return m_edits.empty(); }
    void Drop(int file) { m_edits.erase(file); }

private:
    const Full& m_f;
    const DialogueData& m_now;
    std::map<int, std::vector<Edit>> m_edits;
    std::map<std::pair<int, int>, std::pair<int64_t, int>> m_fields; // data operand -> (its new value, its size)
};

// ---- Emission (a whole file, for structural changes) ----

std::string Hex(int64_t v, int digits = 0)
{
    if (v < 0)
    {
        return StrPrintf("-$%0*llX", digits, static_cast<unsigned long long>(-v));
    }
    return StrPrintf("$%0*llX", digits, static_cast<unsigned long long>(v));
}

std::string Named(int64_t v, const char* prefix, const Defines& defines, int digits = 0)
{
    for (const auto& d : defines)
    {
        if (d.first.compare(0, std::strlen(prefix), prefix) == 0 && Eval(d.first, defines) == v)
        {
            return d.first;
        }
    }
    return Hex(v, digits);
}

const char* const JSR_ROUTINES[] = { "RemoveGold", "RestoreBGM", "GenerateRandomNumber", "GetGold", "SaveGame", "DisplayIslandMap",
    "LoadRoom", "InitRoomDisplayAndFadeIn" };

class Emitter
{
public:
    Emitter(const std::function<std::string(const std::string&)>& label, const Defines& defines) : m_label(label), m_defines(defines) {}

    std::vector<std::string> Function(const Function& f, const std::map<std::string, std::string>& forms,
        const std::map<std::string, std::string>& table_labels)
    {
        std::vector<std::string> out;
        out.push_back(m_label(f.name) + ":");
        if (f.raw)
        {
            if (!f.raw->text)
            {
                Fail(f.name + ": Raw code from a ROM can't be written to the disassembly");
            }
            for (const auto& l : SplitLines(*f.raw->text))
            {
                const auto parsed = ParseLine(l);
                if (parsed && !parsed->label.empty())
                {
                    continue;
                }
                out.push_back(l);
            }
            return out;
        }
        std::vector<std::pair<std::string, const Dialogue::Statement*>> tables;
        for (std::size_t i = 0; i < f.statements.size(); ++i)
        {
            const auto key = "f/" + f.name + StrPrintf("/%d", static_cast<int>(i));
            const auto form = forms.find(key);
            m_form = form != forms.cend() ? form->second : "";
            m_at = 0;
            const auto& s = f.statements[i];
            std::string table;
            if (s.kind == Statement::Kind::RANDOM_ACTION || s.kind == Statement::Kind::BY_ARTICLE)
            {
                const auto tl = table_labels.find(key);
                table = tl != table_labels.cend() ? tl->second : m_label(f.name) + StrPrintf("_Table%d", static_cast<int>(i));
                tables.push_back({ table, &s });
            }
            Statement(s, out, table);
        }
        for (const auto& t : tables)
        {
            for (std::size_t a = 0; a < t.second->actions.size(); ++a)
            {
                out.push_back((a == 0 ? t.first + ":" : std::string()) + "\t\t" + ActionLine(t.second->actions[a], static_cast<int>(a)));
            }
        }
        return out;
    }

    std::string ActionLine(const Action& a, int pos) const
    {
        if (a.kind == Action::Kind::SCRIPT)
        {
            return StrPrintf("ScriptID    $%X,$%X", a.script, pos);
        }
        const std::string target = a.function == CLEAR_TEXTBOX || a.function == GAIN_ITEM ? a.function : m_label(a.function);
        return StrPrintf("ScriptJump  %s,$%X", target.c_str(), pos);
    }

private:
    char Form(char fallback)
    {
        if (m_at < m_form.size())
        {
            return m_form[m_at++];
        }
        ++m_at;
        return fallback;
    }
    std::string Call(const std::string& routine)
    {
        bool jsr = false;
        for (const char* r : JSR_ROUTINES)
        {
            jsr = jsr || routine == r;
        }
        const char f = Form(jsr ? 'j' : 'w');
        switch (f)
        {
        case 'j': return "\t\tjsr\t(j_" + routine + ").l";
        case 'J': return "\t\tjsr\tj_" + routine;
        case 's': return "\t\tbsr.s\t" + routine;
        case '-': return "\t\tbsr\t" + routine;
        default: return "\t\tbsr.w\t" + routine;
        }
    }
    std::string Branch(const char* mnemonic, const std::string& function)
    {
        const char f = Form('-');
        return std::string("\t\t") + mnemonic + (f == 's' ? ".s" : f == 'w' ? ".w" : "") + "\t" + m_label(function);
    }
    std::string Load(int64_t v, const char* prefix = nullptr)
    {
        const char f = Form(v >= -128 && v <= 127 ? 'q' : 'w');
        const std::string text = prefix ? Named(v, prefix, m_defines) : Hex(v);
        return std::string("\t\t") + (f == 'q' ? "moveq" : "move.w") + "\t#" + text + ",d0";
    }
    std::string Data(int64_t v, int digits = 4)
    {
        return "\t\tdc.w\t" + Hex(v, digits);
    }
    void Actions(const std::vector<Action>& actions, int first, std::vector<std::string>& out)
    {
        for (std::size_t a = 0; a < actions.size(); ++a)
        {
            out.push_back("\t\t" + ActionLine(actions[a], first + static_cast<int>(a)));
        }
    }
    std::string Registers(uint16_t mask)
    {
        std::string out;
        int i = 0;
        while (i < 16)
        {
            if (!(mask & (1 << i)))
            {
                ++i;
                continue;
            }
            int j = i;
            while (j + 1 < 16 && (mask & (1 << (j + 1))))
            {
                ++j;
            }
            const auto name = [](int r) { return StrPrintf("%c%d", r < 8 ? 'd' : 'a', r & 7); };
            out += (out.empty() ? "" : "/") + name(i) + (j > i ? "-" + name(j) : "");
            i = j + 1;
        }
        return out;
    }
    void OperandLoad(const Operand& o, const char* prefix, std::vector<std::string>& out)
    {
        switch (o.kind)
        {
        case Operand::Kind::NUMBER: out.push_back(Load(o.value, prefix)); break;
        case Operand::Kind::TEXT_ITEM:
            out.push_back(o.value == 0 ? "\t\tmove.w\t(g_CurrentTextItem).l,d0" : StrPrintf("\t\tmove.w\t(g_TextItemSlot%d).l,d0", static_cast<int>(o.value)));
            break;
        case Operand::Kind::RECORD: out.push_back("\t\tmove.b\t" + Hex(o.value) + "(a0),d0"); break;
        case Operand::Kind::PRICE: out.push_back("\t\tmove.w\td1,d0"); break;
        case Operand::Kind::NUMBER_VARIABLE: out.push_back("\t\tmove.l\t(g_PrintNumericDwordValue).l,d0"); break;
        case Operand::Kind::ALL_GOLD: out.push_back(Call("GetGold")); break;
        case Operand::Kind::LOCAL: break;
        }
    }

    void Statement(const Dialogue::Statement& s, std::vector<std::string>& out, const std::string& table)
    {
        using K = Dialogue::Statement::Kind;
        switch (s.kind)
        {
        case K::ACTION:
            out.push_back("\t\ttrap\t#1");
            Actions(s.actions, 0, out);
            break;
        case K::QUESTION:
            out.push_back(Call("HandleYesNoPrompt"));
            Actions(s.actions, 0, out);
            break;
        case K::SET_FLAG_ONCE:
            out.push_back(Call("SetFlagBitOnTalking"));
            out.push_back(Data(s.operand.value));
            Actions(s.actions, 1, out);
            break;
        case K::CHECK_FLAG:
            out.push_back(Call("CheckFlagAndDisplayMessage"));
            out.push_back(Data(s.operand.value));
            Actions({ s.actions.at(1), s.actions.at(0) }, 1, out);
            break;
        case K::PROGRESS:
            out.push_back(Call("HandleProgressDependentDialogue"));
            for (std::size_t r = 0; r < s.progress.size(); ++r)
            {
                out.push_back("\t\tdc.b\t" + Hex(s.progress[r].quest, 2) + ", " + Hex(s.progress[r].progress, 2));
                out.push_back("\t\t" + ActionLine(s.progress[r].action, 1 + 2 * static_cast<int>(r)));
            }
            out.push_back("\t\tdc.w\t$FFFF");
            break;
        case K::PLAY_SOUND:
            out.push_back("\t\ttrap\t#0");
            out.push_back("\t\tdc.w\t" + Named(s.operand.value, "SND_", m_defines, 4));
            break;
        case K::RECORD_ACTION:
            out.push_back("\t\ttrap\t#2");
            out.push_back(Data(s.operand.value));
            break;
        case K::SLEEP:
            out.push_back(Call("ScriptSleep"));
            out.push_back(StrPrintf("\t\tdc.w\t%05d", static_cast<int>(s.operand.value)));
            break;
        case K::PRICE_MESSAGE:
            out.push_back(Call("DisplayItemPriceMessage"));
            Actions(s.actions, 0, out);
            break;
        case K::SHOP:
            out.push_back(Call("HandleShopInteraction"));
            Actions(s.actions, 0, out);
            break;
        case K::CHURCH:
            out.push_back(Call("HandleChurchInteraction"));
            Actions(s.actions, 0, out);
            break;
        case K::BRANCH: out.push_back(Branch("bra", s.label)); break;
        case K::RETURN: out.push_back("\t\trts"); break;
        case K::IF:
            if (s.test.kind == Test::Kind::FLAG_WORD)
            {
                out.push_back("\t\tcmpi.w\t#" + StrPrintf("%lld", static_cast<long long>(s.test.min)) + ",(g_Flags+" +
                    Named(s.test.word, "FLAGWORD_", m_defines) + ").l");
                out.push_back(Branch("blt", s.label));
                break;
            }
            {
                const char* routine = s.test.kind == Test::Kind::FLAG ? "TestFlagBit" : s.test.kind == Test::Kind::ITEM ? "CheckIfItemIsOwned" :
                    s.test.kind == Test::Kind::ROOM_FOR ? "GetRemainingItemAllowedCount" : "TestPlayerStatus";
                OperandLoad(s.test.operand, s.test.kind == Test::Kind::ITEM || s.test.kind == Test::Kind::ROOM_FOR ? "ITM_" : nullptr, out);
                out.push_back(Call(routine));
                out.push_back(Branch(s.test.holds ? "bne" : "beq", s.label));
            }
            break;
        case K::ASK:
            out.push_back(Call("GetYesNoAnswer"));
            if (!s.label.empty())
            {
                out.push_back(Branch(s.flag ? "bcs" : "bcc", s.label));
            }
            break;
        case K::ANSWER:
            if (s.operand.kind == Operand::Kind::LOCAL)
            {
                out.push_back("\t\tmove.b\td0,(g_YesNoPromptResult).l");
            }
            else
            {
                out.push_back(s.flag ? "\t\tst\t(g_YesNoPromptResult).l" : "\t\tclr.b\t(g_YesNoPromptResult).l");
            }
            break;
        case K::SET_FLAG:
            OperandLoad(s.operand, nullptr, out);
            out.push_back(Call("SetFlagBit"));
            break;
        case K::QUEUE_CUTSCENE:
            out.push_back("\t\tmove.w\t#" + Hex(s.operand.value) + ",(g_PendingCutsceneAction).l");
            break;
        case K::LET:
            if (s.flag)
            {
                out.push_back(s.operand.value ? "\t\tst\td0" : "\t\tclr.b\td0");
            }
            else
            {
                out.push_back(Load(s.operand.value));
            }
            break;
        case K::CALL:
        {
            const char f = Form('s');
            out.push_back(std::string("\t\tbsr") + (f == 's' ? ".s" : f == 'w' ? ".w" : "") + "\t" + m_label(s.label));
            out.push_back(Branch("beq", s.label2));
            break;
        }
        case K::REMOVE_GOLD:
            OperandLoad(s.operand, nullptr, out);
            out.push_back(Call("RemoveGold"));
            if (!s.label.empty())
            {
                out.push_back(Branch(s.flag ? "bcc" : "bcs", s.label));
            }
            break;
        case K::TAKE_ITEM: out.push_back(Call("CheckAndConsumeItem")); break;
        case K::SET_NUMBER:
            out.push_back("\t\tmove.l\t#" + StrPrintf("%lld", static_cast<long long>(s.operand.value)) + ",(g_PrintNumericDwordValue).l");
            break;
        case K::RANDOM_ACTION:
            out.push_back("\t\tmovem.l\td0/d6-a0,-(sp)");
            out.push_back("\t\tlea\t" + table + "(pc),a0");
            out.push_back(StrPrintf("\t\tmoveq\t#%d,d6", static_cast<int>(s.actions.size())));
            out.push_back(Call("GenerateRandomNumber"));
            out.push_back("\t\tadd.w\td7,d7");
            out.push_back("\t\tmove.w\t(a0,d7.w),d0");
            out.push_back(Call("RunTextCmd"));
            out.push_back("\t\tmovem.l\t(sp)+,d0/d6-a0");
            break;
        case K::RESTORE_BGM: out.push_back(Call("RestoreBGM")); break;
        case K::RESTART_BGM: out.push_back(Call("RestartBGM")); break;
        case K::CLEAR_TEXTBOX: out.push_back(Call("ClearTextbox")); break;
        case K::PRICE: out.push_back(Call("GetItemShopSellPrice")); break;
        case K::SHOP_ITEM_TEXT:
            out.push_back("\t\tclr.w\td0");
            out.push_back("\t\tmove.b\t(g_ShopItemId).l,d0");
            out.push_back(s.operand.value == 0 ? "\t\tmove.w\td0,(g_CurrentTextItem).l" :
                StrPrintf("\t\tmove.w\td0,(g_TextItemSlot%d).l", static_cast<int>(s.operand.value)));
            break;
        case K::BY_ARTICLE:
            out.push_back(Call("GetItemArticle"));
            out.push_back("\t\tlea\t" + table + "(pc),a0");
            out.push_back("\t\tnop");
            out.push_back("\t\tmove.w\t(a0,d0.w),d0");
            out.push_back(Call("RunTextCmd"));
            break;
        case K::NO_MONEY: out.push_back(Call(s.flag ? "NoMoneyEffect" : "RestoreFromNoMoneyEffect")); break;
        case K::REMOVE_STATUS:
            OperandLoad(s.operand, nullptr, out);
            out.push_back(Call("RemoveStatus"));
            out.push_back(Call("UpdateEkeEke"));
            break;
        case K::CONSUME_SHOP_ITEM: out.push_back("\t\tmove.b\t#$FF,(g_ShopItemId).l"); break;
        case K::FADE: out.push_back(Call(s.flag ? "ScriptFadeFromBlack" : "ScriptFadeToBlack")); break;
        case K::CURE_PALETTE: out.push_back(Call("CurePaletteEffect")); break;
        case K::ISLAND_MAP:
            out.push_back("\t\tmovem.l\td0-a6,-(sp)");
            out.push_back(Load(s.operand.value));
            out.push_back(Call("DisplayIslandMap"));
            out.push_back(Call("LoadRoom"));
            out.push_back(Call("InitRoomDisplayAndFadeIn"));
            out.push_back("\t\tmovem.l\t(sp)+,d0-a6");
            break;
        case K::SPELLBOOK: out.push_back(Call("SpellBook")); break;
        case K::SAVE_GAME: out.push_back(Call("SaveGame")); break;
        case K::END_GAME: Form('j'); out.push_back("\t\tjmp\t(j_EndGame).l"); break;
        case K::SAVE:
        case K::RESTORE:
        {
            const char f = Form((s.registers & 0xFF00) == 0 && (s.registers & (s.registers - 1)) == 0 ? 'l' : 'm');
            const std::string regs = Registers(s.registers);
            if (f == 'l')
            {
                out.push_back(s.kind == K::SAVE ? "\t\tmove.l\t" + regs + ",-(sp)" : "\t\tmove.l\t(sp)+," + regs);
            }
            else
            {
                out.push_back(s.kind == K::SAVE ? "\t\tmovem.l\t" + regs + ",-(sp)" : "\t\tmovem.l\t(sp)+," + regs);
            }
            break;
        }
        }
    }

    std::function<std::string(const std::string&)> m_label;
    const Defines& m_defines;
    std::string m_form;
    std::size_t m_at = 0;
};

// The file's leading comment lines (kept when it is written whole)
std::vector<std::string> Header(const AsmFiles& files, const std::string& path)
{
    std::vector<std::string> head;
    const auto it = files.find(path);
    if (it == files.cend())
    {
        return head;
    }
    for (const auto& l : SplitLines(it->second))
    {
        const auto parsed = ParseLine(l);
        if (parsed && (!parsed->label.empty() || !parsed->mnemonic.empty()))
        {
            break;
        }
        head.push_back(l);
    }
    return head;
}

std::string JoinText(const std::vector<std::string>& lines)
{
    std::string t;
    for (const auto& l : lines)
    {
        t += l + "\n";
    }
    return t;
}

} // namespace

namespace {

AsmFiles Write(const AsmFiles& files, const AsmPaths& paths, const DialogueData& data,
    const std::map<std::string, std::string>& defines, const BuildOptions& options, bool all)
{
    const Full f = ReadAsmFull(files, paths, defines, options);
    AsmFiles result = files;
    if (f.data == data && !all)
    {
        return result;
    }
    const Values a = Enumerate(f.data);
    const Values b = Enumerate(data);
    Writer writer(f, data);
    Emitter emitter([&](const std::string& n) { return writer.Label(n); }, f.context.defines);
    const auto& p = f.input.program;

    // The areas that change in structure are written whole
    std::set<std::string> whole; // path prefixes
    const char* areas[] = { "t/characters/", "t/cutscenes/", "s/", "x/", "q/" };
    for (const char* area : areas)
    {
        if (all || !StructureDiffers(a, b, area).empty())
        {
            whole.insert(area);
        }
    }
    const std::vector<Function>* now_lists[4] = { &data.character_functions, &data.cutscene_functions, &data.shop_functions,
        &data.special_item_functions };
    const std::vector<Function>* old_lists[4] = { &f.data.character_functions, &f.data.cutscene_functions, &f.data.shop_functions,
        &f.data.special_item_functions };
    bool module_whole[4] = { false, false, false, false };
    for (int l = 0; l < 4; ++l)
    {
        if (all || !StructureDiffers(a, b, StrPrintf("fl/%d", l)).empty())
        {
            module_whole[l] = true;
            continue;
        }
        for (const auto& fn : *old_lists[l])
        {
            if (!StructureDiffers(a, b, "f/" + fn.name + "/").empty())
            {
                module_whole[l] = true;
                break;
            }
        }
    }
    if (const auto at = StructureDiffers(a, b, "r/"); !at.empty())
    {
        Structural(at, "the rules hold values only");
    }
    // Values
    std::map<std::string, Val> old_values(a.begin(), a.end());
    std::set<int> whole_files;
    const auto module_of_function = [&](const std::string& name) -> int {
        for (int l = 0; l < 4; ++l)
        {
            for (const auto* list : { old_lists[l], now_lists[l] })
            {
                for (const auto& fn : *list)
                {
                    if (fn.name == name)
                    {
                        return l;
                    }
                }
            }
        }
        return -1;
    };
    for (const auto& e : b)
    {
        const auto old = old_values.find(e.first);
        if (old == old_values.cend() || old->second == e.second || e.second.kind == Val::SHAPE)
        {
            continue;
        }
        const std::string& path = e.first;
        // (The blob, the articles' and the string offsets' incbins and the rules: written below)
        if (path.compare(0, 2, "w/") == 0 || path.compare(0, 4, "art/") == 0 || path.compare(0, 2, "r/") == 0 ||
            path.compare(0, 4, "fso/") == 0 || path.compare(0, 4, "uso/") == 0)
        {
            continue;
        }
        bool skip = false;
        for (const auto& w : whole)
        {
            skip = skip || path.compare(0, w.size(), w) == 0;
        }
        if (path.compare(0, 2, "f/") == 0)
        {
            const auto name = path.substr(2, path.find('/', 2) - 2);
            const int l = module_of_function(name);
            skip = skip || (l >= 0 && module_whole[l]);
        }
        if (skip)
        {
            continue;
        }
        const auto slots = SlotsOf(f.out.slots, path);
        if (slots.empty())
        {
            Structural(path, "the disassembly holds no value there");
        }
        for (const Slot* s : slots)
        {
            writer.Value(path, e.second, *s);
        }
    }
    writer.Fields();
    writer.Apply(result);

    // Whole files
    for (int l = 0; l < 4; ++l)
    {
        if (!module_whole[l])
        {
            continue;
        }
        const std::string& module_path = p.files[p.modules[l].file];
        std::vector<std::string> lines = Header(files, module_path);
        for (const auto& fn : *now_lists[l])
        {
            for (const auto& line : emitter.Function(fn, f.out.forms, f.out.table_labels))
            {
                lines.push_back(line);
            }
        }
        const std::string& path = p.files[p.modules[l].file];
        result[path] = JoinText(lines);
    }
    if (whole.count("t/characters/") || whole.count("t/cutscenes/"))
    {
        for (const auto* t : { &data.characters, &data.cutscenes })
        {
            const bool chars = t == &data.characters;
            if (!whole.count(chars ? "t/characters/" : "t/cutscenes/"))
            {
                continue;
            }
            std::vector<std::string> lines = Header(files, chars ? paths.char_table : paths.cutscene_table);
            for (std::size_t i = 0; i < t->size(); ++i)
            {
                lines.push_back("\t\t" + emitter.ActionLine((*t)[i], static_cast<int>(i)));
            }
            result[chars ? paths.char_table : paths.cutscene_table] = JoinText(lines);
        }
    }
    if (whole.count("s/"))
    {
        std::vector<std::string> lines = Header(files, paths.shop_table);
        int pos = 0;
        for (const auto& s : data.shops)
        {
            lines.push_back("\t\tdc.w\t" + Hex(s.room, 4));
            lines.push_back("\t\tdc.b\t" + Hex(s.item_markup, 2));
            lines.push_back("\t\tdc.b\t" + Hex(s.lifestock_markup, 2));
            pos += 2;
            for (const Action* c : { &s.on_enter, &s.on_leave, &s.on_pick_up, &s.on_put_down, &s.on_steal })
            {
                lines.push_back("\t\t" + emitter.ActionLine(*c, pos++));
            }
        }
        lines.push_back("\t\tdc.w\t$FFFF");
        result[paths.shop_table] = JoinText(lines);
    }
    if (whole.count("x/"))
    {
        std::vector<std::string> lines = Header(files, paths.item_table);
        for (const auto& s : data.special_items)
        {
            const int64_t length = s.columns.empty() ? SPECIAL_HEAD_SIZE : s.columns.rbegin()->first + 2;
            lines.push_back("\t\tdc.b\t" + Named(s.item, "ITM_", f.context.defines));
            lines.push_back("\t\tdc.b\t" + Hex(length, 2));
            lines.push_back("\t\tdc.w\t" + Hex(s.room.value_or(0xFFFF), 4));
            for (int64_t off = SPECIAL_HEAD_SIZE; off < length; off += 2)
            {
                const auto c = s.columns.find(off);
                if (c == s.columns.cend())
                {
                    Fail(StrPrintf("a special record has no column %d", static_cast<int>(off)));
                }
                if (c->second.action)
                {
                    lines.push_back("\t\t" + emitter.ActionLine(*c->second.action, static_cast<int>(off / 2)));
                }
                else
                {
                    lines.push_back("\t\tdc.b\t" + Hex(c->second.data >> 8, 2));
                    lines.push_back("\t\tdc.b\t" + Hex(c->second.data & 0xFF, 2));
                }
            }
        }
        lines.push_back("\t\tdc.w\t$FFFF");
        result[paths.item_table] = JoinText(lines);
    }
    if (whole.count("q/"))
    {
        std::vector<std::string> lines = Header(files, paths.progress);
        for (const char* l : { "GetFlagProgress:", "\t\tmove.l\ta0,-(sp)", "\t\tlea\t(g_GameFlagProgress1).l,a0" })
        {
            lines.push_back(l);
        }
        int64_t quest = data.progress.empty() ? 0 : data.progress.front().quest;
        if (quest != 0)
        {
            Fail("GetFlagProgress's first list is quest 0's");
        }
        for (std::size_t k = 0; k < data.progress.size(); ++k)
        {
            const auto& q = data.progress[k];
            if (k > 0)
            {
                const int64_t step = q.quest - quest;
                if (step < 1 || step > 8)
                {
                    Fail("GetFlagProgress's quests must ascend by 1 to 8");
                }
                lines.push_back(StrPrintf("\t\taddq.l\t#%d,a0", static_cast<int>(step)));
                quest = q.quest;
            }
            lines.push_back("\t\tbsr.w\tPickValueBasedOnFlags");
            for (const auto& r : q.flags)
            {
                lines.push_back("\t\tdc.w\t" + Hex(r.flag, 4) + "," + Hex(r.progress << 8, 4));
            }
            lines.push_back("\t\tdc.w\t$FFFF");
        }
        lines.push_back("\t\tmovea.l\t(sp)+,a0");
        lines.push_back("\t\trts");
        result[paths.progress] = JoinText(lines);
    }
    // The blob and the articles, as bytes
    if (!(f.data.script == data.script) || f.data.rules.strings_begin != data.rules.strings_begin)
    {
        std::string bytes;
        for (std::size_t i = 0; i < data.script.size(); ++i)
        {
            std::string why;
            const auto bits = EncodeWord(data.script[i], static_cast<uint16_t>(data.rules.strings_begin), &why);
            if (!bits)
            {
                Fail(StrPrintf("Script word $%04X: ", static_cast<unsigned>(i)) + why);
            }
            bytes += static_cast<char>(*bits >> 8);
            bytes += static_cast<char>(*bits & 0xFF);
        }
        result[paths.script] = bytes;
    }
    if (!(f.data.item_articles == data.item_articles))
    {
        if (paths.articles.empty())
        {
            Fail("this release has no item articles");
        }
        const auto packed = PackArticles(data.item_articles);
        result[paths.articles] = std::string(packed.begin(), packed.end());
    }
    const auto words = [&](const std::vector<uint16_t>& was, const std::vector<uint16_t>& now, const std::string& path, const char* what) {
        if (was == now)
        {
            return;
        }
        if (path.empty())
        {
            Fail(std::string("this release has no ") + what);
        }
        result[path] = PackWords(now);
    };
    words(f.data.item_found_offsets, data.item_found_offsets, paths.found_offsets, "ItemFoundStringOffsets");
    words(f.data.item_use_offsets, data.item_use_offsets, paths.use_offsets, "ItemUseStringOffsets");
    WriteRulesAsm(result, f.context, paths, f.data.rules, data.rules);
    return result;
}

} // namespace

AsmFiles WriteAsm(const AsmFiles& files, const AsmPaths& paths, const DialogueData& data,
    const std::map<std::string, std::string>& defines, const BuildOptions& options)
{
    return Write(files, paths, data, defines, options, false);
}

AsmFiles EmitAsm(const AsmFiles& files, const AsmPaths& paths, const DialogueData& data,
    const std::map<std::string, std::string>& defines, const BuildOptions& options)
{
    return Write(files, paths, data, defines, options, true);
}

} // namespace Dialogue
} // namespace Landstalker
