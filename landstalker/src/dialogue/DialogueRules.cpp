#include "DialogueRules.h"

#include "../main/CodeShape.h"

#include <landstalker/main/Rom.h>
#include <landstalker/misc/Utils.h>

namespace Landstalker {
namespace Dialogue {
namespace Detail {

namespace {

int16_t S16(const Rom& rom, uint32_t a)
{
    return static_cast<int16_t>(rom.read<uint16_t>(a));
}

void AddSlot(std::map<std::string, Slot>& slots, const std::string& key, Slot::Kind kind, uint32_t address, int64_t offset = 0)
{
    std::string k = key;
    for (int n = 2; slots.count(k); ++n)
    {
        k = key + StrPrintf("#%d", n);
    }
    Slot s;
    s.kind = kind;
    s.address = address;
    s.value_offset = offset;
    slots[k] = s;
}

// ---- The rules' code, as the disassembly writes it (CodeShape lines: only the asm side is used) ----

using CodeShape::Line;
using CodeShape::Shape;

Line L(const char* mnemonic, std::vector<std::string> operands)
{
    return Line{ "", mnemonic, std::move(operands) };
}

Shape YesNoShape()
{
    Shape s;
    s.routine = "YesNoPrompt";
    s.lines = {
        L("bsr.w", { "*" }),
        L("move.w", { "#{yes_x}", "(g_TextCursorX).l" }),
        L("move.w", { "#{yes_string}", "d0" }),
        L("jsr", { "*" }),
        L("move.w", { "#{no_x}", "(g_TextCursorX).l" }),
        L("move.w", { "#{no_string}", "d0" }),
        L("jsr", { "*" }),
        L("move.b", { "*", "d1" }),
        L("ext.w", { "d1" }),
        L("addi.w", { "#{cursor_y}", "d1" }),
        L("move.b", { "#{cursor_size}", "*" }),
        L("move.w", { "#{cursor_tile}", "*" }),
        L("move.w", { "#{cursor_yes_x}", "(g_VDPSpr02_X).l" }),
        L("clr.b", { "*" }),
        L("clr.b", { "d2" }),
        L("move.w", { "d1", "*" }),
        L("tst.b", { "*" }),
        L("bpl.s", { "*" }),
        L("clr.w", { "*" }),
        L("jsr", { "*" }),
        L("jsr", { "*" }),
        L("move.b", { "*", "d0" }),
        L("and.b", { "d2", "d0" }),
        L("andi.b", { "*", "d0" }),
        L("beq.s", { "*" }),
        L("btst", { "*", "d0" }),
        L("bne.s", { "*" }),
        L("bra.s", { "*" }),
        L("move.b", { "*", "d2" }),
        L("eori.b", { "*", "d2" }),
        L("btst", { "*", "*" }),
        L("bne.s", { "*" }),
        L("btst", { "*", "*" }),
        L("bne.s", { "*" }),
        L("addq.b", { "#{blink_step}", "*" }),
        L("bra.s", { "*" }),
        L("trap", { "#0" }),
        L("dc.w", { "{confirm_sound}" }),
        L("clr.w", { "*" }),
        L("cmpi.w", { "#{yes_below}", "(g_VDPSpr02_X).l" }),
        L("rts", {}),
        L("cmpi.w", { "#{cursor_no_x}", "(g_VDPSpr02_X).l" }),
        L("beq.s", { "*" }),
        L("move.w", { "#{cursor_no_x}", "(g_VDPSpr02_X).l" }),
        L("clr.b", { "*" }),
        L("bra.w", { "*" }),
        L("cmpi.w", { "#{cursor_yes_x}", "(g_VDPSpr02_X).l" }),
        L("beq.w", { "*" }),
        L("move.w", { "#{cursor_yes_x}", "(g_VDPSpr02_X).l" }),
        L("clr.b", { "*" }),
        L("bra.w", { "*" }),
        L("clr.w", { "*" }),
        L("tst.b", { "d0" }),
        L("rts", {}),
    };
    return s;
}

// The YesNoPrompt values' places in the ROM (offsets from the routine; the same in every release)
struct RomField
{
    const char* name;
    uint32_t offset;
    Slot::Kind kind;
    int64_t value_offset;
};
const RomField YES_NO_FIELDS[] = {
    { "yes_x", 0x06, Slot::WORD, 0 },
    { "yes_string", 0x0E, Slot::WORD, 0 },
    { "no_x", 0x18, Slot::WORD, 0 },
    { "no_string", 0x20, Slot::WORD, 0 },
    { "cursor_y", 0x32, Slot::WORD, 0 },
    { "cursor_size", 0x37, Slot::BYTE, 0 },
    { "cursor_tile", 0x3E, Slot::WORD, 0 },
    { "cursor_yes_x", 0x46, Slot::WORD, 0 },
    { "confirm_sound", 0xB2, Slot::WORD, 0 },
    { "cursor_yes_x", 0xBC, Slot::WORD, 1 },
    { "cursor_no_x", 0xC6, Slot::WORD, 0 },
    { "cursor_no_x", 0xD0, Slot::WORD, 0 },
    { "cursor_yes_x", 0xE2, Slot::WORD, 0 },
    { "cursor_yes_x", 0xEE, Slot::WORD, 0 },
};
// The routine's bytes with its values masked (the US code: every release's)
const char* const YES_NO_PATTERN =
    "6100???? 33FC???? 00FF1194 303C???? 4EB9???????? 33FC???? 00FF1194 303C???? 4EB9???????? 123900FF1129 4881 0641???? "
    "13FC???? 00FF0562 33FC???? 00FF0564 33FC???? 00FF0566 423900FF1800 4202 33C100FF0560 4A3900FF1800 6A?? 427900FF0560 "
    "4EB9???????? 4EB9???????? 103900FF0F8E C002 02000070 67?? 08000004 66?? 60?? 143900FF0F8E 0A020070 0839000300FF0F8E 66?? "
    "0839000200FF0F8E 66?? ??3900FF1800 60?? 4E40 ???? 427900FF0560 0C79????00FF0566 4E75 0C79????00FF0566 67?? 33FC????00FF0566 "
    "423900FF1800 6000???? 0C79????00FF0566 6700???? 33FC????00FF0566 423900FF1800 6000???? 427900FF0560 4A00 4E75";

Shape ReceiveItemShape(bool found)
{
    Shape s;
    s.lines = { L("move.l", { "d0", "-(sp)" }), L("bsr.w", { "*" }), L("trap", { "#0" }), L("dc.w", { "{sound}" }),
        L("move.w", { "(g_CurrentTextItem).l", "d0" }), L("bsr.w", { "*" }) };
    if (found)
    {
        s.lines.push_back(L("moveq", { "#{found_string}", "d0" }));
        s.lines.push_back(L("bsr.w", { "*" }));
    }
    else
    {
        s.lines.push_back(L("move.w", { "#{string}", "d0" }));
    }
    s.lines.push_back(L("bsr.w", { "*" }));
    s.lines.push_back(L("jsr", { "*" }));
    s.lines.push_back(L("move.l", { "(sp)+", "d0" }));
    s.lines.push_back(L("rts", {}));
    return s;
}

Shape ReceiveGoldShape()
{
    Shape s;
    s.lines = { L("move.l", { "d0", "-(sp)" }), L("bsr.w", { "*" }), L("trap", { "#0" }), L("dc.w", { "{sound}" }),
        L("move.l", { "(g_PrintNumericDwordValue).l", "d0" }), L("jsr", { "*" }), L("move.w", { "#{string}", "d0" }),
        L("bsr.w", { "*" }), L("jsr", { "*" }), L("move.l", { "(sp)+", "d0" }), L("rts", {}) };
    return s;
}

Shape PlayMusicShape()
{
    Shape s;
    s.lines = { L("trap", { "#0" }), L("dc.w", { "{sound}" }), L("rts", {}) };
    return s;
}

Shape StringsBeginShape()
{
    Shape s;
    s.routine = "DisplayTextFromScriptWord";
    s.lines = { L("move.l", { "d0", "-(sp)" }), L("andi.w", { "*", "d0" }), L("addi.w", { "#{strings_begin}", "d0" }), L("bsr.w", { "*" }) };
    return s;
}

// NoMoneyEffect's and RestoreFromNoMoneyEffect's sounds: past the latch's test (and the
// brightening's call), trap #0's word
Shape NoMoneyShape(bool restore)
{
    Shape s;
    s.routine = restore ? "RestoreFromNoMoneyEffect" : "NoMoneyEffect";
    s.lines = { L("btst", { "*", "*" }), L(restore ? "beq.s" : "bne.s", { "*" }) };
    if (restore)
    {
        s.lines.push_back(L("bsr.w", { "*" }));
    }
    s.lines.push_back(L("trap", { "#0" }));
    s.lines.push_back(L("dc.w", { "{sound}" }));
    return s;
}

Shape ChurchShape()
{
    Shape s;
    s.routine = "HandleChurchInteraction";
    s.lines = { L("movem.l", { "*", "-(sp)" }), L("clr.b", { "d0" }), L("jsr", { "*" }), L("movea.l", { "*", "a0" }),
        L("cmpi.b", { "#{skeleton}", "d1" }) };
    return s;
}

Shape SpeakerShape(int variant)
{
    Shape s;
    s.routine = "HandleSpeakerName";
    if (variant == 0)
    {
        s.lines = { L("bsr.w", { "PopItem" }), L("bsr.w", { "GetChrName" }), L("bra.w", { "CopyStringToBuffer" }) };
        return s;
    }
    s.lines = { L("bsr.w", { "InsertNewline" }) };
    if (variant == 2)
    {
        s.lines.push_back(L("clr.w", { "(g_TextCursorX).l" }));
        s.lines.push_back(L("move.l", { "#g_CurrentTextItem", "(g_TextItemPtr).l" }));
    }
    for (const char* r : { "PopItem", "GetChrName", "CopyStringToBuffer" })
    {
        s.lines.push_back(L("bsr.w", { r }));
    }
    s.lines.push_back(L("move.w", { "*", "(a1)+" }));
    s.lines.push_back(L("clr.w", { "(a1)+" }));
    s.lines.push_back(L("move.w", { "*", "(a1)+" }));
    s.lines.push_back(L("rts", {}));
    return s;
}
const char* const SPEAKER_PATTERNS[3] = {
    "6100???? 6100???? 6000???? 4E75 4E75",
    "6100???? 6100???? 6100???? 6100???? 32FC???? 4259 32FCFFFF 4E75 4E75 4E75",
    "6100???? 427900FF1194 23FC00FF119600FF184C 6100???? 6100???? 6100???? 32FC???? 4259 32FCFFFF 4E75 4E75 4E75",
};

Shape TextboxShape(bool wait)
{
    Shape s;
    s.routine = "ClearTextboxTiles";
    if (wait)
    {
        s.lines = { L("tst.b", { "(g_PendingBlockCopies).l" }), L("beq.w", { "*" }), L("nop", {}), L("nop", {}), L("jsr", { "*" }) };
    }
    s.lines.push_back(L("lea", { "(g_ScreenBuffer).l", "a0" }));
    return s;
}

// TextBoxSprites (glyphrender.asm): the four masking sprites (3-6), sprite 4's Y
Shape TextboxSpritesShape()
{
    Shape s;
    s.routine = "TextBoxSprites";
    s.lines = { L("dc.w", { "*", "$0304", "*", "*" }), L("dc.w", { "{mask_y}", "$0305", "*", "*" }),
        L("dc.w", { "*", "$0306", "*", "*" }), L("dc.w", { "*", "$0307", "*", "*" }) };
    return s;
}

Shape ErrorShape(const std::string& routine, bool wide)
{
    Shape s;
    s.routine = routine;
    s.lines = { L("tst.w", { "(DebugModeEnable).w" }), L(wide ? "bne.w" : "bne.s", { "*" }), L("trap", { "#1" }),
        L("scriptid", { "{id}", "*" }) };
    return s;
}

// The disassembly's lines of a file with its inactive "if" code blanked, and those of a shape
struct ShapeAt
{
    std::vector<AsmSource::CodeLine> code;
    CodeShape::Values values;
};

std::optional<ShapeAt> FindShape(const std::vector<std::string>& active, const Shape& shape, const Defines& defines)
{
    try
    {
        ShapeAt at;
        at.code = CodeShape::FindAsm(active, shape, defines, &at.values);
        return at;
    }
    catch (const std::exception&)
    {
        return std::nullopt;
    }
}

const std::string& FileText(const AsmContext& context, const std::string& path)
{
    const auto it = context.files->find(path);
    if (it == context.files->cend())
    {
        Fail("the disassembly has no " + path);
    }
    return it->second;
}

std::vector<std::string> Active(const AsmContext& context, const std::string& path)
{
    return ActiveLines(SplitLines(FileText(context, path)), context.defines, context.options, path);
}

ShapeAt Need(const AsmContext& context, const std::string& path, const Shape& shape)
{
    const auto at = FindShape(Active(context, path), shape, context.defines);
    if (!at)
    {
        Fail(shape.routine + " (" + path + ") isn't the code this library knows");
    }
    return *at;
}

// The ActionPointerList entries' routines, in order
std::vector<std::string> ActionPointerRoutines(const std::vector<std::string>& active)
{
    std::vector<std::string> routines;
    bool in = false;
    for (const auto& text : active)
    {
        const auto line = ParseLine(text);
        if (!line)
        {
            continue;
        }
        if (line->label == "ActionPointerList")
        {
            in = true;
        }
        else if (in && !line->label.empty())
        {
            break;
        }
        if (!in || line->mnemonic.empty())
        {
            continue;
        }
        if (Lower(line->mnemonic) != "dc.w")
        {
            break;
        }
        for (const auto& op : line->operands)
        {
            const auto minus = op.text.find('-');
            if (minus == std::string::npos)
            {
                Fail("ActionPointerList's entry " + op.text + " isn't one this library reads");
            }
            routines.push_back(Trim(op.text.substr(0, minus)));
        }
    }
    if (routines.empty())
    {
        Fail("the disassembly has no ActionPointerList");
    }
    return routines;
}

std::string FormatLike(const std::string& old_text, int64_t value, const Defines& defines)
{
    const std::string t = Trim(old_text);
    if (!t.empty() && (std::isalpha(static_cast<unsigned char>(t[0])) || t[0] == '_'))
    {
        const auto us = t.find('_');
        const std::string prefix = us == std::string::npos ? t : t.substr(0, us + 1);
        for (const auto& d : defines)
        {
            if (d.first.compare(0, prefix.size(), prefix) == 0 && Eval(d.first, defines) == value)
            {
                return d.first;
            }
        }
    }
    if (!t.empty() && std::isdigit(static_cast<unsigned char>(t[0])) && value >= 0)
    {
        return StrPrintf("%lld", static_cast<long long>(value));
    }
    int digits = 0;
    if (!t.empty() && t[0] == '$')
    {
        digits = static_cast<int>(t.size()) - 1;
    }
    if (value < 0)
    {
        return StrPrintf("-$%0*llX", digits, static_cast<unsigned long long>(-value));
    }
    return StrPrintf("$%0*llX", digits, static_cast<unsigned long long>(value));
}

// Rewrites the shape's operands whose values change, in lines (the file's own text)
bool PatchShape(std::vector<std::string>& lines, const ShapeAt& at, const Shape& shape, const CodeShape::Values& values,
    const Defines& defines)
{
    bool changed = false;
    for (std::size_t i = 0; i < shape.lines.size(); ++i)
    {
        auto operands = at.code[i].operands;
        bool line_changed = false;
        for (std::size_t k = 0; k < operands.size(); ++k)
        {
            const auto& pattern = shape.lines[i].operands[k];
            if (pattern == "*")
            {
                continue;
            }
            const auto split = CodeShape::Detail::Split(pattern);
            if (!split || values.count(split->name) == 0 || values.at(split->name) == at.values.at(split->name))
            {
                continue;
            }
            const std::string& text = operands[k];
            const std::string inner = text.substr(split->prefix.size(), text.size() - split->prefix.size() - split->suffix.size());
            operands[k] = split->prefix + FormatLike(inner, values.at(split->name), defines) + split->suffix;
            line_changed = true;
        }
        if (line_changed)
        {
            std::string field;
            for (const auto& operand : operands)
            {
                field += (field.empty() ? "" : ",") + operand;
            }
            AsmSource::ReplaceOperand(lines, at.code[i], field, true);
            changed = true;
        }
    }
    return changed;
}

CodeShape::Values YesNoValues(const YesNo& y)
{
    return { { "yes_x", y.yes_x }, { "yes_string", y.yes_string }, { "no_x", y.no_x }, { "no_string", y.no_string },
        { "cursor_y", y.cursor_y }, { "cursor_size", y.cursor_size }, { "cursor_tile", y.cursor_tile },
        { "cursor_yes_x", y.cursor_yes_x }, { "cursor_no_x", y.cursor_no_x }, { "blink_step", y.blink_step },
        { "confirm_sound", y.confirm_sound }, { "yes_below", y.cursor_yes_x + 1 } };
}

} // namespace

void ReadRulesRom(const Rom& rom, const std::map<std::string, std::pair<uint32_t, int>>& helpers, const Program& p, Rules& rules,
    std::map<std::string, Slot>& slots)
{
    // StringsBegin: DisplayTextFromScriptWord's addi.w
    {
        const uint32_t a = FindOnce(rom, "2F00 0240 1FFF 0640 ???? 6100", "DisplayTextFromScriptWord");
        rules.strings_begin = rom.read<uint16_t>(a + 8);
        AddSlot(slots, "r/strings_begin", Slot::WORD, a + 8);
    }
    // ActionPointerList
    {
        const uint32_t a = FindOnce(rom, "43FA ???? 0440 03E8 D040 3031 0000 4EB1 0000", "DoSpecialAction");
        const uint32_t list = a + 2 + S16(rom, a + 2);
        uint32_t first = 0xFFFFFFFF;
        for (uint32_t at = list; at < first; at += 2)
        {
            const uint32_t target = list + S16(rom, at);
            first = std::min(first, target);
            SpecialAction action;
            const std::string key = StrPrintf("r/special/%d/", static_cast<int>(rules.special_actions.size()));
            if (MatchAt(rom, target, "2F00 6100???? 4E40 ???? 303900FF1196 6100???? 303C ???? 6100???? 4EB9???????? 201F 4E75"))
            {
                action.kind = SpecialAction::Kind::RECEIVE_ITEM;
                action.sound = rom.read<uint16_t>(target + 8);
                action.string = rom.read<uint16_t>(target + 0x16);
                AddSlot(slots, key + "sound", Slot::WORD, target + 8);
                AddSlot(slots, key + "string", Slot::WORD, target + 0x16);
            }
            else if (MatchAt(rom, target, "2F00 6100???? 4E40 ???? 303900FF1196 6100???? 70?? 6100???? 6100???? 4EB9???????? 201F 4E75"))
            {
                action.kind = SpecialAction::Kind::RECEIVE_ITEM;
                action.sound = rom.read<uint16_t>(target + 8);
                action.found_string = static_cast<int8_t>(rom.read<uint8_t>(target + 0x15));
                AddSlot(slots, key + "sound", Slot::WORD, target + 8);
                AddSlot(slots, key + "found_string", Slot::QUICK, target + 0x15);
            }
            else if (MatchAt(rom, target, "2F00 6100???? 4E40 ???? 203900FF1878 4EB9???????? 303C ???? 6100???? 4EB9???????? 201F 4E75"))
            {
                action.kind = SpecialAction::Kind::RECEIVE_GOLD;
                action.sound = rom.read<uint16_t>(target + 8);
                action.string = rom.read<uint16_t>(target + 0x18);
                AddSlot(slots, key + "sound", Slot::WORD, target + 8);
                AddSlot(slots, key + "string", Slot::WORD, target + 0x18);
            }
            else if (MatchAt(rom, target, "4E40 ???? 4E75"))
            {
                action.kind = SpecialAction::Kind::PLAY_MUSIC;
                action.sound = rom.read<uint16_t>(target + 2);
                AddSlot(slots, key + "sound", Slot::WORD, target + 2);
            }
            else
            {
                Fail(StrPrintf("ActionPointerList's routine at $%06X isn't one this library knows", target));
            }
            rules.special_actions.push_back(action);
            if (rules.special_actions.size() > 64)
            {
                Fail("ActionPointerList has no end");
            }
        }
    }
    // YesNoPrompt: GetYesNoAnswer's call
    {
        const uint32_t answer = helpers.at("GetYesNoAnswer").first;
        if (rom.read<uint16_t>(answer + 10) != 0x6100)
        {
            Fail("GetYesNoAnswer isn't the code this library knows");
        }
        const uint32_t y = FollowStubs(rom, answer + 12 + S16(rom, answer + 12));
        if (!MatchAt(rom, y, YES_NO_PATTERN) || (rom.read<uint16_t>(y + 0xA8) & 0xF1FF) != 0x5039)
        {
            Fail(StrPrintf("YesNoPrompt at $%06X isn't the code this library knows", y));
        }
        YesNo& yn = rules.yes_no;
        std::map<std::string, int64_t> v;
        for (const auto& f : YES_NO_FIELDS)
        {
            const int64_t value = (f.kind == Slot::BYTE ? rom.read<uint8_t>(y + f.offset) : rom.read<uint16_t>(y + f.offset)) - f.value_offset;
            if (v.count(f.name) && v[f.name] != value)
            {
                Fail(StrPrintf("YesNoPrompt's %s differs between its uses", f.name));
            }
            v[f.name] = value;
            AddSlot(slots, std::string("r/yes_no/") + f.name, f.kind, y + f.offset, f.value_offset);
        }
        const int quick = (rom.read<uint16_t>(y + 0xA8) >> 9) & 7;
        yn.blink_step = quick == 0 ? 8 : quick;
        Slot blink;
        blink.kind = Slot::QUICK;
        blink.address = y + 0xA8;
        blink.shift = -1; // the 3-bit count of an addq opcode
        slots["r/yes_no/blink_step"] = blink;
        yn.yes_x = v["yes_x"];
        yn.yes_string = v["yes_string"];
        yn.no_x = v["no_x"];
        yn.no_string = v["no_string"];
        yn.cursor_y = v["cursor_y"];
        yn.cursor_size = v["cursor_size"];
        yn.cursor_tile = v["cursor_tile"];
        yn.cursor_yes_x = v["cursor_yes_x"];
        yn.cursor_no_x = v["cursor_no_x"];
        yn.confirm_sound = v["confirm_sound"];
    }
    // HandleSpeakerName
    {
        int found = -1;
        for (int i = 0; i < 3; ++i)
        {
            const auto at = FindAll(rom, SPEAKER_PATTERNS[i]);
            if (at.size() == 1)
            {
                if (found >= 0)
                {
                    Fail("HandleSpeakerName isn't the code this library knows (two forms)");
                }
                found = i;
            }
        }
        if (found < 0)
        {
            Fail("HandleSpeakerName isn't the code this library knows");
        }
        rules.speaker_name.newline = found != 0;
        rules.speaker_name.talk_mode = found != 0;
        rules.speaker_name.reset_items = found == 2;
    }
    // HandleChurchInteraction's skeleton priest
    {
        const uint32_t church = helpers.at("HandleChurchInteraction").first;
        if (!MatchAt(rom, church, "48E7FFFE 4200 4EB9???????? 206F003C 0C0100??"))
        {
            Fail("HandleChurchInteraction isn't the code this library knows");
        }
        rules.skeleton_priest_sprite = rom.read<uint8_t>(church + 0x13);
        AddSlot(slots, "r/skeleton_priest_sprite", Slot::BYTE, church + 0x13);
    }
    // The no-money set piece's sounds
    {
        const uint32_t effect = helpers.at("NoMoneyEffect").first;
        const uint32_t restore = helpers.at("RestoreFromNoMoneyEffect").first;
        if (!MatchAt(rom, effect, "0839 ???? 00FF1902 66?? 4E40 ????") || !MatchAt(rom, restore, "0839 ???? 00FF1902 67?? 6100???? 4E40 ????"))
        {
            Fail("NoMoneyEffect or RestoreFromNoMoneyEffect isn't the code this library knows");
        }
        rules.no_money.stop_sound = rom.read<uint16_t>(effect + 0xC);
        rules.no_money.restore_sound = rom.read<uint16_t>(restore + 0x10);
        AddSlot(slots, "r/no_money/stop_sound", Slot::WORD, effect + 0xC);
        AddSlot(slots, "r/no_money/restore_sound", Slot::WORD, restore + 0x10);
    }
    // The debug error scripts
    {
        const auto script_of = [&](uint32_t word_at, const char* key) -> uint16_t {
            int loc = -1;
            std::string why;
            const auto a = DecodeActionWord(S16(rom, word_at), word_at, p, &loc, &why);
            if (!a || a->kind != Action::Kind::SCRIPT)
            {
                Fail(std::string("the ") + key + " error script: " + why);
            }
            Slot s;
            s.kind = Slot::ACTION;
            s.address = word_at;
            s.base = word_at;
            slots[std::string("r/error/") + key] = s;
            return a->script;
        };
        const uint32_t talk = FindOnce(rom, "48E7FFFE 33FCFFFF00FF1926", "PlayerTalk");
        const uint32_t progress = FindOnce(rom, "2F08 41F9 00FF 1906 6100", "GetFlagProgress");
        const auto traps = FindAll(rom, "4A78 0210 66?? 4E41", talk, progress);
        if (traps.size() != 4)
        {
            Fail("the speaker routines' error scripts aren't the code this library knows");
        }
        rules.error_scripts.speaker = script_of(traps[0] + 8, "speaker");
        rules.error_scripts.slot = script_of(traps[1] + 8, "slot");
        rules.error_scripts.room = script_of(traps[2] + 8, "room");
        rules.error_scripts.progress = script_of(traps[3] + 8, "progress");
        const uint32_t shop = FindOnce(rom, "40E7 64?? 4A78 0210 6600 ???? 4E41 ????", "FindShopOrError");
        rules.error_scripts.shop = script_of(shop + 14, "shop");
    }
    // ClearTextboxTiles' wait
    {
        const uint32_t a = FindOnce(rom, "41F900FF3900 6100???? 65?? 3E3C08FF", "ClearTextboxTiles");
        rules.textbox_waits_for_block_copies = a >= 20 && MatchAt(rom, a - 20, "4A3900FF1128 6700???? 4E71 4E71 4EB9????????");
    }
    // TextBoxSprites (ReloadTextboxSprites' lea, its 16 words to g_VDPSpr03_Y): sprite 4's Y
    {
        const uint32_t a = FindOnce(rom, "41FA???? 43F900FF???? 303C000F 32D8 51C8FFFC", "ReloadTextboxSprites");
        const uint32_t table = a + 2 + S16(rom, a + 2);
        if (!MatchAt(rom, table, "???? 0304 ???? ???? ???? 0305 ???? ???? ???? 0306 ???? ???? ???? 0307"))
        {
            Fail("TextBoxSprites isn't the table this library knows");
        }
        rules.textbox_sprite_mask_y = rom.read<uint16_t>(table + 8);
    }
}

void ReadRulesAsm(const AsmContext& context, const AsmPaths& paths, Rules& rules)
{
    rules.strings_begin = Need(context, paths.interpreter, StringsBeginShape()).values.at("strings_begin");
    {
        const auto active = Active(context, paths.interpreter);
        for (const auto& routine : ActionPointerRoutines(active))
        {
            SpecialAction action;
            Shape gold = ReceiveGoldShape(), item = ReceiveItemShape(false), found = ReceiveItemShape(true), music = PlayMusicShape();
            for (auto* s : { &gold, &item, &found, &music })
            {
                s->routine = routine;
            }
            if (const auto at = FindShape(active, item, context.defines))
            {
                action.kind = SpecialAction::Kind::RECEIVE_ITEM;
                action.sound = at->values.at("sound");
                action.string = at->values.at("string");
            }
            else if (const auto at2 = FindShape(active, found, context.defines))
            {
                action.kind = SpecialAction::Kind::RECEIVE_ITEM;
                action.sound = at2->values.at("sound");
                action.found_string = at2->values.at("found_string");
            }
            else if (const auto at3 = FindShape(active, gold, context.defines))
            {
                action.kind = SpecialAction::Kind::RECEIVE_GOLD;
                action.sound = at3->values.at("sound");
                action.string = at3->values.at("string");
            }
            else if (const auto at4 = FindShape(active, music, context.defines))
            {
                action.kind = SpecialAction::Kind::PLAY_MUSIC;
                action.sound = at4->values.at("sound");
            }
            else
            {
                Fail(routine + " (" + paths.interpreter + ") isn't the code this library knows");
            }
            rules.special_actions.push_back(action);
        }
    }
    {
        const auto at = Need(context, paths.prompts, YesNoShape());
        const auto& v = at.values;
        if (v.at("yes_below") != v.at("cursor_yes_x") + 1)
        {
            Fail("YesNoPrompt's confirm test isn't its Yes position + 1");
        }
        YesNo& y = rules.yes_no;
        y.yes_x = v.at("yes_x");
        y.yes_string = v.at("yes_string");
        y.no_x = v.at("no_x");
        y.no_string = v.at("no_string");
        y.cursor_y = v.at("cursor_y");
        y.cursor_size = v.at("cursor_size");
        y.cursor_tile = v.at("cursor_tile");
        y.cursor_yes_x = v.at("cursor_yes_x");
        y.cursor_no_x = v.at("cursor_no_x");
        y.blink_step = v.at("blink_step");
        y.confirm_sound = v.at("confirm_sound");
    }
    {
        const auto active = Active(context, paths.string_print);
        int found = -1;
        for (int i = 0; i < 3 && found < 0; ++i)
        {
            if (FindShape(active, SpeakerShape(i), context.defines))
            {
                found = i;
            }
        }
        if (found < 0)
        {
            Fail("HandleSpeakerName (" + paths.string_print + ") isn't the code this library knows");
        }
        rules.speaker_name.newline = found != 0;
        rules.speaker_name.talk_mode = found != 0;
        rules.speaker_name.reset_items = found == 2;
    }
    rules.skeleton_priest_sprite = Need(context, paths.church, ChurchShape()).values.at("skeleton");
    rules.no_money.stop_sound = Need(context, paths.interpreter, NoMoneyShape(false)).values.at("sound");
    rules.no_money.restore_sound = Need(context, paths.interpreter, NoMoneyShape(true)).values.at("sound");
    {
        const auto active = Active(context, paths.speaker);
        const auto id = [&](const char* routine, bool wide, const std::string& path, const std::vector<std::string>& lines) {
            const auto at = FindShape(lines, ErrorShape(routine, wide), context.defines);
            if (!at)
            {
                Fail(std::string(routine) + "'s error script (" + path + ") isn't the code this library knows");
            }
            return static_cast<uint16_t>(at->values.at("id"));
        };
        rules.error_scripts.speaker = id("GetSpeakerCharacter", false, paths.speaker, active);
        rules.error_scripts.slot = id("LoadNextCharacterFromRoomTbl", false, paths.speaker, active);
        rules.error_scripts.room = id("GetDialogueForRoom", false, paths.speaker, active);
        rules.error_scripts.progress = id("HandleProgressDependentDialogue", false, paths.speaker, active);
        rules.error_scripts.shop = id("FindShopOrError", true, paths.shop_pricing, Active(context, paths.shop_pricing));
    }
    {
        const auto active = Active(context, paths.textbox);
        if (FindShape(active, TextboxShape(true), context.defines))
        {
            rules.textbox_waits_for_block_copies = true;
        }
        else if (FindShape(active, TextboxShape(false), context.defines))
        {
            rules.textbox_waits_for_block_copies = false;
        }
        else
        {
            Fail("ClearTextboxTiles (" + paths.textbox + ") isn't the code this library knows");
        }
    }
    rules.textbox_sprite_mask_y = Need(context, paths.glyph_render, TextboxSpritesShape()).values.at("mask_y");
}

void WriteRulesAsm(std::map<std::string, std::string>& files, const AsmContext& context, const AsmPaths& paths, const Rules& orig,
    const Rules& now)
{
    if (orig == now)
    {
        return;
    }
    if (now.special_actions.size() != orig.special_actions.size() || !(now.speaker_name == orig.speaker_name) ||
        now.textbox_waits_for_block_copies != orig.textbox_waits_for_block_copies ||
        now.textbox_sprite_mask_y != orig.textbox_sprite_mask_y)
    {
        Fail("the rules' code changes shape (ActionPointerList's routines, the speaker name's form, the textbox's wait, "
            "its sprite mask): edit the disassembly's code");
    }
    for (std::size_t i = 0; i < now.special_actions.size(); ++i)
    {
        const auto& a = now.special_actions[i];
        const auto& b = orig.special_actions[i];
        if (a.kind != b.kind || a.found_string.has_value() != b.found_string.has_value())
        {
            Fail("ActionPointerList's routines change shape: edit the disassembly's code");
        }
    }
    const auto patch = [&](const std::string& path, const Shape& shape, const CodeShape::Values& values) {
        const auto at = Need(context, path, shape);
        auto lines = SplitLines(files.at(path));
        if (PatchShape(lines, at, shape, values, context.defines))
        {
            files[path] = JoinLines(lines, files.at(path));
        }
    };
    if (now.strings_begin != orig.strings_begin)
    {
        patch(paths.interpreter, StringsBeginShape(), { { "strings_begin", now.strings_begin } });
    }
    {
        const auto routines = ActionPointerRoutines(Active(context, paths.interpreter));
        for (std::size_t i = 0; i < now.special_actions.size() && i < routines.size(); ++i)
        {
            const auto& a = now.special_actions[i];
            if (a == orig.special_actions[i])
            {
                continue;
            }
            Shape s = a.kind == SpecialAction::Kind::RECEIVE_GOLD ? ReceiveGoldShape() : a.kind == SpecialAction::Kind::PLAY_MUSIC ?
                PlayMusicShape() : ReceiveItemShape(a.found_string.has_value());
            s.routine = routines[i];
            CodeShape::Values v{ { "sound", a.sound } };
            if (a.kind != SpecialAction::Kind::PLAY_MUSIC)
            {
                if (a.found_string)
                {
                    v["found_string"] = *a.found_string;
                }
                else
                {
                    v["string"] = a.string;
                }
            }
            patch(paths.interpreter, s, v);
        }
    }
    if (!(now.yes_no == orig.yes_no))
    {
        patch(paths.prompts, YesNoShape(), YesNoValues(now.yes_no));
    }
    if (now.skeleton_priest_sprite != orig.skeleton_priest_sprite)
    {
        patch(paths.church, ChurchShape(), { { "skeleton", now.skeleton_priest_sprite } });
    }
    if (now.no_money.stop_sound != orig.no_money.stop_sound)
    {
        patch(paths.interpreter, NoMoneyShape(false), { { "sound", now.no_money.stop_sound } });
    }
    if (now.no_money.restore_sound != orig.no_money.restore_sound)
    {
        patch(paths.interpreter, NoMoneyShape(true), { { "sound", now.no_money.restore_sound } });
    }
    const auto error = [&](const char* routine, bool wide, const std::string& path, uint16_t a, uint16_t b) {
        if (a != b)
        {
            patch(path, ErrorShape(routine, wide), { { "id", a } });
        }
    };
    error("GetSpeakerCharacter", false, paths.speaker, now.error_scripts.speaker, orig.error_scripts.speaker);
    error("LoadNextCharacterFromRoomTbl", false, paths.speaker, now.error_scripts.slot, orig.error_scripts.slot);
    error("GetDialogueForRoom", false, paths.speaker, now.error_scripts.room, orig.error_scripts.room);
    error("HandleProgressDependentDialogue", false, paths.speaker, now.error_scripts.progress, orig.error_scripts.progress);
    error("FindShopOrError", true, paths.shop_pricing, now.error_scripts.shop, orig.error_scripts.shop);
}

void ReadProgressRom(const Rom& rom, std::vector<Quest>& quests, std::map<std::string, Slot>& slots)
{
    const uint32_t g = FindOnce(rom, "2F08 41F9 00FF 1906 6100", "GetFlagProgress");
    uint32_t a = g + 12;
    int64_t quest = 0;
    for (int guard = 0; guard < 64; ++guard)
    {
        Quest q;
        q.quest = quest;
        for (;;)
        {
            const uint16_t flag = rom.read<uint16_t>(a);
            if (flag & 0x8000)
            {
                a += 2;
                break;
            }
            const uint16_t value = rom.read<uint16_t>(a + 2);
            if (value & 0xFF)
            {
                Fail(StrPrintf("GetFlagProgress's record at $%06X has a low byte", a));
            }
            const std::string key = StrPrintf("q/%d/%d/", static_cast<int>(quests.size()), static_cast<int>(q.flags.size()));
            AddSlot(slots, key + "flag", Slot::WORD, a);
            AddSlot(slots, key + "progress", Slot::BYTE, a + 2);
            q.flags.push_back({ flag, value >> 8 });
            a += 4;
        }
        quests.push_back(q);
        const uint16_t next = rom.read<uint16_t>(a);
        if ((next & 0xF1FF) == 0x5088 && rom.read<uint16_t>(a + 2) == 0x6100)
        {
            const int n = (next >> 9) & 7;
            quest += n == 0 ? 8 : n;
            a += 6;
            continue;
        }
        if (next == 0x205F && rom.read<uint16_t>(a + 2) == 0x4E75)
        {
            return;
        }
        Fail(StrPrintf("GetFlagProgress at $%06X isn't the code this library knows", a));
    }
    Fail("GetFlagProgress has no end");
}

void ReadProgressAsm(const AsmContext& context, const std::string& path, Program& p, std::vector<Quest>& quests,
    std::map<std::string, Slot>& slots)
{
    const auto insns = ReadAsmFile(context, path, p);
    std::size_t i = 0;
    int64_t quest = 0;
    const auto code = [&](std::size_t at, const char* mnemonic) {
        return at < insns.size() && p.insns[insns[at]].kind == Insn::CODE && p.insns[insns[at]].mnemonic == mnemonic;
    };
    if (!code(0, "move.l") || !code(1, "lea") || !code(2, "bsr"))
    {
        Fail(path + ": GetFlagProgress isn't the code this library knows");
    }
    i = 2;
    for (;;)
    {
        const auto& call = p.insns[insns[i]];
        if (call.ops.empty() || call.ops[0].symbol != "PickValueBasedOnFlags")
        {
            Fail(path + ": GetFlagProgress isn't the code this library knows");
        }
        ++i;
        std::vector<int> data;
        while (i < insns.size() && p.insns[insns[i]].kind == Insn::DATA)
        {
            data.push_back(insns[i++]);
        }
        Stream s(p, data, path);
        Quest q;
        q.quest = quest;
        for (;;)
        {
            Slot fs, vs;
            const auto flag = s.Take(2, fs);
            if (!flag)
            {
                Fail(path + ": a flag list has no end");
            }
            if (*flag & 0x8000)
            {
                break;
            }
            const auto value = s.Take(2, vs);
            if (!value || (*value & 0xFF))
            {
                Fail(path + ": a flag record isn't {flag, progress << 8}");
            }
            const std::string key = StrPrintf("q/%d/%d/", static_cast<int>(quests.size()), static_cast<int>(q.flags.size()));
            vs.shift = 8;
            slots[key + "flag"] = fs;
            slots[key + "progress"] = vs;
            q.flags.push_back({ *flag, *value >> 8 });
        }
        if (!s.AtEnd())
        {
            Fail(path + ": data after a flag list's end");
        }
        quests.push_back(q);
        if (code(i, "addq.l") && code(i + 1, "bsr"))
        {
            quest += p.insns[insns[i]].ops[0].value;
            i += 1;
            continue;
        }
        if (code(i, "movea.l") && code(i + 1, "rts"))
        {
            return;
        }
        Fail(path + ": GetFlagProgress isn't the code this library knows");
    }
}

std::vector<uint8_t> ReadArticlesRom(const Rom& rom, const std::map<std::string, std::pair<uint32_t, int>>& helpers, uint32_t* address)
{
    const auto it = helpers.find("GetItemArticle");
    if (it == helpers.cend())
    {
        return {};
    }
    const uint32_t lea = it->second.first + 2;
    const uint32_t table = lea + 2 + S16(rom, lea + 2);
    if (address)
    {
        *address = table;
    }
    std::vector<uint8_t> articles;
    for (int i = 0; i < ARTICLE_ITEMS; ++i)
    {
        const uint8_t b = rom.read<uint8_t>(table + i / 2);
        articles.push_back(static_cast<uint8_t>((i & 1) ? (b & 0xF) : (b >> 4)));
    }
    return articles;
}

std::vector<uint16_t> ReadArticleOffsetsRom(const Rom& rom, const std::map<std::string, std::pair<uint32_t, int>>& helpers, bool found,
    uint32_t* address)
{
    const auto routine = helpers.find(found ? "GetItemFoundString" : "GetItemUseString");
    if (routine == helpers.cend())
    {
        if (helpers.count("GetItemArticle"))
        {
            Fail(std::string("GetItemArticle without ") + (found ? "GetItemFoundString" : "GetItemUseString"));
        }
        return {};
    }
    const char* const next_name = found ? "SetFlagBit" : "GetItemFoundString";
    const auto next = helpers.find(next_name);
    const uint32_t lea = routine->second.first + 4;
    const uint32_t table = lea + 2 + S16(rom, lea + 2);
    if (next == helpers.cend() || next->second.first <= table || next->second.first - table > 0x20 || (next->second.first - table) % 2)
    {
        Fail(StrPrintf("%s's table at $%06X doesn't end at %s", routine->first.c_str(), table, next_name));
    }
    if (address)
    {
        *address = table;
    }
    std::vector<uint16_t> words;
    for (uint32_t a = table; a < next->second.first; a += 2)
    {
        words.push_back(rom.read<uint16_t>(a));
    }
    return words;
}

std::vector<uint16_t> UnpackWords(const std::string& bytes, const std::string& where)
{
    if (bytes.size() % 2)
    {
        Fail(where + " has an odd size");
    }
    std::vector<uint16_t> words;
    for (std::size_t i = 0; i < bytes.size(); i += 2)
    {
        words.push_back(static_cast<uint16_t>((static_cast<uint8_t>(bytes[i]) << 8) | static_cast<uint8_t>(bytes[i + 1])));
    }
    return words;
}

std::string PackWords(const std::vector<uint16_t>& words)
{
    std::string bytes;
    for (const uint16_t w : words)
    {
        bytes += static_cast<char>(w >> 8);
        bytes += static_cast<char>(w & 0xFF);
    }
    return bytes;
}

std::vector<uint8_t> PackArticles(const std::vector<uint8_t>& articles)
{
    std::vector<uint8_t> bytes((articles.size() + 1) / 2, 0);
    for (std::size_t i = 0; i < articles.size(); ++i)
    {
        bytes[i / 2] |= static_cast<uint8_t>((i & 1) ? (articles[i] & 0xF) : (articles[i] << 4));
    }
    return bytes;
}

std::vector<uint8_t> UnpackArticles(const std::string& bytes)
{
    std::vector<uint8_t> articles;
    for (std::size_t i = 0; i < bytes.size() * 2; ++i)
    {
        const uint8_t b = static_cast<uint8_t>(bytes[i / 2]);
        articles.push_back(static_cast<uint8_t>((i & 1) ? (b & 0xF) : (b >> 4)));
    }
    return articles;
}

} // namespace Detail
} // namespace Dialogue
} // namespace Landstalker
