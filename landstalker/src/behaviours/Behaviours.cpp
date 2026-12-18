#include <landstalker/behaviours/Behaviours.h>
#include <landstalker/misc/Labels.h>
#include <landstalker/misc/Utils.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numeric>
#include <sstream>
#include <stdexcept>
#include <unordered_map>

// Asm references below are to the disassembly's code/ directory: spritebehaviours.asm
// (the EB_* handlers) unless another file is named. Every handler reads its first
// argument from BehavParam (the byte after the command, loaded by LoadNextCmd :31-37 /
// LoadSpriteBehaviour) and further arguments at 2(a6), 3(a6)... from BehaviourLUTPtr;
// the record size is what it passes to LoadNextCmd (d0), or 1/2 through
// ProcessNextCmdImmediately_1/_2 (:17-27).

namespace Landstalker {

namespace {

using PT = Behaviours::ParamType;
using CT = Behaviours::CommandType;

const std::vector<Behaviours::CommandDefinition>& Commands()
{
    // Indexed by command id; checked on first use. Comments give each handler and, where a
    // unit or scale is decided, the instructions that decide it.
    static const std::vector<Behaviours::CommandDefinition> COMMANDS =
    {
        // EB_Pause :40-47 counts BehavParam down. Pause 0 makes the BehavParam:BehavCmd word
        // 0, which OnTick dispatches to EB_NULL (spritebehaviourjumptable.asm:12-13): stop for good.
        { CT::PAUSE,                     "Pause",                  {{"Ticks", PT::UINT8}} },
        // EB_MoveTimed :65-72: one step per tick, blocked ticks count too (0 = 256 ticks).
        { CT::MOVE_TIMED,                "MoveTimed",              {{"Ticks", PT::UINT8}} },
        // :488-510, :512-550: 1-byte records (LoadNextCmd d0 = 1).
        { CT::TURN_CW,                   "TurnCW",                 {} },
        { CT::TURN_CCW,                  "TurnCCW",                {} },
        { CT::TURN_NE,                   "TurnNE",                 {} },
        { CT::TURN_SE,                   "TurnSE",                 {} },
        { CT::TURN_SW,                   "TurnSW",                 {} },
        { CT::TURN_NW,                   "TurnNW",                 {} },
        { CT::SET_DIR_CW,                "SetDirCW",               {} },
        { CT::SET_DIR_CCW,               "SetDirCCW",              {} },
        { CT::SET_DIR_NE,                "SetDirNE",               {} },
        { CT::SET_DIR_SE,                "SetDirSE",               {} },
        { CT::SET_DIR_SW,                "SetDirSW",               {} },
        { CT::SET_DIR_NW,                "SetDirNW",               {} },
        { CT::MAKE_VISIBLE,              "MakeVisible",            {} },
        { CT::MAKE_INVISIBLE,            "MakeInvisible",          {} },
        // Engine state (EB_ThrownObject :603-741, shared with $2F): BehavParam is the throw
        // phase, an index into ThrowSpeedTable (:596) that advances every tick.
        { CT::THROWN_OBJECT,             "ThrownObject",           {{"ThrowPhase", PT::UINT8}} },
        // EB_MoveRelative :75-84: counts down only on unblocked steps (bcs skips the subq);
        // each step moves Speed pixels, so the byte is a step count, not a distance.
        { CT::MOVE_RELATIVE,             "MoveRelative",           {{"Steps", PT::UINT8}} },
        // EB_GoToInstruction :796-800: d0 = sign-extended BehavParam added to the pointer
        // at this command's byte, so the target is this command's offset + the signed byte.
        { CT::GOTO_INSTRUCTION,          "GoToInstruction",        {{"Command", PT::LABEL}} },
        { CT::MOVE_UNTIL_COLLISION,      "MoveUntilCollision",     {} },
        { CT::TURN_RANDOM,               "TurnRandom",             {} },
        { CT::SET_DIR_RANDOM,            "SetDirRandom",           {} },
        // Engine state (EB_PutDownObject :743-784, shared with $32): BehavParam is the
        // put-down phase (0 = first slide tick, $FF = PUTDOWNPHASE_DELAY), advanced every tick.
        { CT::PUT_DOWN_OBJECT,           "PutDownObject",          {{"PutDownPhase", PT::UINT8}} },
        { CT::TURN_RANDOM_IMM,           "TurnRandomImmediate",    {} },
        { CT::TURN_CW_IMM,               "TurnCWImmediate",        {} },
        { CT::TURN_CCW_IMM,              "TurnCCWImmediate",       {} },
        { CT::TURN_NE_IMM,               "TurnNEImmediate",        {} },
        { CT::TURN_SE_IMM,               "TurnSEImmediate",        {} },
        { CT::TURN_SW_IMM,               "TurnSWImmediate",        {} },
        { CT::TURN_NW_IMM,               "TurnNWImmediate",        {} },
        { CT::FREEZE,                    "Freeze",                 {} },
        // EB_SetSpeed1/2/4/8 :808-822 set Speed to 1, 2, 4 and 8.
        { CT::SET_SPEED_1,               "SetSpeed1",              {} },
        { CT::SET_SPEED_2,               "SetSpeed2",              {} },
        { CT::SET_SPEED_4,               "SetSpeed4",              {} },
        { CT::SET_SPEED_8,               "SetSpeed8",              {} },
        { CT::TURN_180,                  "Turn180",                {} },
        { CT::SET_DIR_180,               "SetDir180",              {} },
        { CT::TURN_180_IMM,              "Turn180Immediate",       {} },
        // EB_FollowPlayerWithJump :941-946: counts BehavParam down every tick.
        { CT::FOLLOW_PLAYER_JUMP,        "FollowPlayerWithJump",   {{"Ticks", PT::UINT8}} },
        { CT::JUMP,                      "Jump",                   {} },
        { CT::ENABLE_ROTATION,           "EnableRotation",         {} },
        { CT::DISABLE_ROTATION,          "DisableRotation",        {} },
        // EB_MoveRandomTime :51-62: ticks = BaseTicks + 1 - random(0 .. Range - 1), then the
        // pointer moves up a byte and it continues as EB_MoveTimed (3-byte record).
        { CT::MOVE_RANDOM_TIME,          "MoveRandomTime",         {{"Range", PT::UINT8}, {"BaseTicks", PT::UINT8}} },
        // EB_RunSpecialAI :1954: hands over to the sprite's EnemyAI_*_B; never advances.
        { CT::RUN_SPECIAL_AI,            "RunSpecialAI",           {} },
        { CT::FOLLOW_PLAYER_NO_JUMP,     "FollowPlayerNoJump",     {{"Ticks", PT::UINT8}} },
        // Engine state (EB_Loot :1318-1442): does not read BehavParam.
        { CT::LOOT,                      "Loot",                   {} },
        // EB_ShopItem :1444-1499: does not read BehavParam; never advances.
        { CT::SHOP_ITEM,                 "ShopItem",               {} },
        { CT::THROWN_SHOP_ITEM,          "ThrownShopItem",         {{"ThrowPhase", PT::UINT8}} },
        // EB_MoveUpRelative :1501-1516 / EB_MoveDownRelative :1553-1568: the countdown pauses
        // while blocked, so like $11 the byte counts steps of Speed pixels.
        { CT::MOVE_UP_RELATIVE,          "MoveUpRelative",         {{"Steps", PT::UINT8}} },
        { CT::MOVE_DOWN_RELATIVE,        "MoveDownRelative",       {{"Steps", PT::UINT8}} },
        { CT::PUT_DOWN_SHOP_ITEM,        "PutDownShopItem",        {{"PutDownPhase", PT::UINT8}} },
        // EB_FleePlayer :824-829: counts BehavParam down every tick.
        { CT::FLEE_PLAYER,               "FleePlayer",             {{"Ticks", PT::UINT8}} },
        // EB_PlaybackInput :1716-1719 -> PlaybackInput (gamelogic/playbackinput.asm:8) does
        // ext.w d0: bytes $80-$FF are negative and play sequence 0, so 0-127 are distinct.
        { CT::PLAYBACK_INPUT,            "PlaybackInput",          {{"InputScript", PT::INPUT_SCRIPT}} },
        { CT::RESET_PLAYBACK,            "ResetPlayback",          {} },
        // EB_WaitForCondition :1735-1739: trigger action index (ProcessTriggerAction).
        { CT::WAIT_FOR_CONDITION,        "WaitForCondition",       {{"Condition", PT::UINT8}} },
        { CT::PAUSE_4S,                  "Pause4s",                {} },
        { CT::ENABLE_GRAVITY,            "EnableGravity",          {} },
        { CT::DISABLE_GRAVITY,           "DisableGravity",         {} },
        // EB_MoveUpTimed :1546-1551 / EB_MoveDownTimed :1626-1631: blocked ticks count too.
        { CT::MOVE_UP_TIMED,             "MoveUpTimed",            {{"Ticks", PT::UINT8}} },
        { CT::MOVE_DOWN_TIMED,           "MoveDownTimed",          {{"Ticks", PT::UINT8}} },
        // EB_MoveUpAbsolute :1634-1645 / EB_MoveDownAbsolute :1648-1659 compare the Z word
        // (pixels) with BehavParam: the value is in levels (byte / 16).
        { CT::MOVE_UP_ABSOLUTE,          "MoveUpAbsolute",         {{"Z", PT::COORDINATE}} },
        { CT::MOVE_DOWN_ABSOLUTE,        "MoveDownAbsolute",       {{"Z", PT::COORDINATE}} },
        // EB_DespawnEntity :1950: terminal.
        { CT::DESPAWN_ENTITY,            "DespawnEntity",          {} },
        { CT::MOVE_UP_UNTIL_COLLISION,   "MoveUpUntilCollision",   {} },
        { CT::MOVE_DOWN_UNTIL_COLLISION, "MoveDownUntilCollision", {} },
        // LoadFlagCmdArgs :1764-1770: flag byte = BehavParam, bit = 2(a6); 3-byte records.
        { CT::SET_FLAG,                  "SetFlag",                {{"Flag", PT::FLAG}} },
        { CT::WAIT_FOR_FLAG_SET,         "WaitForFlagSet",         {{"Flag", PT::FLAG}} },
        { CT::CLEAR_FLAG,                "ClearFlag",              {{"Flag", PT::FLAG}} },
        { CT::HIDE,                      "Hide",                   {} },
        { CT::SHOW_WHEN_COLLISION_CLEAR, "ShowWhenCollisionClear", {} },
        { CT::WAIT_FOR_FLAG_CLEAR,       "WaitForFlagClear",       {{"Flag", PT::FLAG}} },
        // EB_WaitSpriteNotHostile :1810-1817 / EB_SetEntitySpeed :1823-1833: Sprite1_X +
        // (BehavParam << 7): slots 0-14 are Sprite1 .. Sprite15 in the game, whose table has 15
        // (SpriteData's write back refuses more); a script may name any of a room's entities.
        { CT::WAIT_SPRITE_NOT_HOSTILE,   "WaitSpriteNotHostile",   {{"Slot", PT::SPRITE_SLOT}} },
        { CT::SET_ENTITY_SPEED,          "SetEntitySpeed",         {{"Slot", PT::SPRITE_SLOT}, {"Speed", PT::UINT8}} },
        { CT::ACTIVATE_SWITCH,           "ActivateSwitch",         {} },
        { CT::RESET_SWITCH,              "ResetSwitch",            {} },
        // EB_MoveToXYPosImmediate :1850-1858 stores the bytes into the X and Y cell bytes:
        // whole cells.
        { CT::MOVE_TO_XY_POS_IMM,        "MoveToXYPosImmediate",   {{"X", PT::UINT8}, {"Y", PT::UINT8}} },
        // EB_MoveToZPosImmediate :1861-1867 stores the byte into the Z word (pixels): levels.
        { CT::MOVE_TO_Z_POS_IMM,         "MoveToZPosImmediate",    {{"Z", PT::COORDINATE}} },
        { CT::RESET_TO_INIT_PARAMS,      "ResetToInitParams",      {} },
        // EB_StartLoCutscene :1909-1917: action = BehavParam.
        { CT::START_LO_CUTSCENE,         "StartLoCutscene",        {{"Cutscene", PT::LOW_CUTSCENE}} },
        // EB_MoveNoClip :87-96: as EB_MoveRelative through walls: a step count.
        { CT::MOVE_NO_CLIP,              "MoveNoClip",             {{"Steps", PT::UINT8}} },
        // EB_RotatePlayer :1921-1932: lsl.b #6 keeps two bits: facing 0-3.
        { CT::ROTATE_PLAYER,             "RotatePlayer",           {{"Direction", PT::DIRECTION}} },
        { CT::MAKE_HOSTILE,              "MakeHostile",            {} },
        { CT::MAKE_NON_HOSTILE,          "MakeNonHostile",         {} },
        { CT::DISABLE_WALK_BACKWARDS,    "DisableWalkBackwards",   {} },
        { CT::ENABLE_WALK_BACKWARDS,     "EnableWalkBackwards",    {} },
        // EB_SpecialAnimation :1972-2010: BehavParam is a tick counter (start value);
        // never advances (ends in HideSprite).
        { CT::SPECIAL_ANIMATION,         "SpecialAnimation",       {{"Counter", PT::UINT8}} },
        { CT::MOVE_UP_TO_INIT_POS,       "MoveUpToInitPos",        {} },
        // EB_TriggerTileSwap :2035-2042 shifts the byte left 3 and LoadTileSwap
        // (maps/mapflagchanges.asm:131) subtracts 8: byte N fires the swap whose trigger is
        // N - 1 (TileSwaps: trigger = in[14] >> 3). Byte 0 and bytes above 32 alias others.
        { CT::TRIGGER_TILE_SWAP,         "TriggerTileSwap",        {{"Trigger", PT::TILE_SWAP}} },
        { CT::UPDATE_SPRITE_FACING,      "UpdateSpriteFacing",     {} },
        // EB_PrintText :2045-2054: string BehavParam << 8 | 2(a6).
        { CT::PRINT_TEXT,                "PrintText",              {{"String", PT::UINT16}} },
        { CT::PROJECTILE_HIT_ENEMIES,    "ProjectileHitEnemies",   {{"Ticks", PT::UINT8}} },
        // EB_SetTargetPosition :866-874 copies two words into TargetX/TargetY, which
        // EB_MoveToTargetPosition :879-890 compares with CentreX/CentreY (pixels): the values
        // are in cells (word / 16), 5-byte record.
        { CT::SET_TARGET_POSITION,       "SetTargetPosition",      {{"X", PT::LONG_COORDINATE}, {"Y", PT::LONG_COORDINATE}} },
        { CT::MOVE_TO_TARGET_POSITION,   "MoveToTargetPosition",   {} },
        // EB_RepeatBegin :2239-2248: iteration count, 0 keeps the current count.
        { CT::REPEAT_BEGIN,              "RepeatBegin",            {{"Repetitions", PT::UINT8}} },
        { CT::REPEAT_END,                "RepeatEnd",              {} },
        // EB_DecayFlash :2262-2280 (and $60/$61 :2287-2326, which continue into it):
        // BehavParam is a tick counter (start value) checked against DecayFlashFrames.
        { CT::DECAY_FLASH,               "DecayFlash",             {{"Counter", PT::UINT8}} },
        { CT::FLASH_SPIN_APPEAR,         "FlashSpinAppear",        {{"Counter", PT::UINT8}} },
        { CT::FLASH_SPIN_DISAPPEAR,      "FlashSpinDisappear",     {{"Counter", PT::UINT8}} },
        { CT::PLAY_SOUND,                "PlaySound",              {{"Sound", PT::SOUND}} },
        // EB_ProjectileMove :2102-2109 and the diagonal variants count BehavParam down per tick.
        { CT::PROJECTILE_MOVE,           "ProjectileMove",         {{"Ticks", PT::UINT8}} },
        // EB_StartHiCutscene :1903-1906: action = $100 + BehavParam.
        { CT::START_HI_CUTSCENE,         "StartHiCutscene",        {{"Cutscene", PT::HIGH_CUTSCENE}} },
        { CT::PROJECTILE_DIAG_RIGHT,     "ProjectileDiagRight",    {{"Ticks", PT::UINT8}} },
        { CT::PROJECTILE_DIAG_LEFT,      "ProjectileDiagLeft",     {{"Ticks", PT::UINT8}} },
        // EB_ProjectileLevel :2211-2235: does not read BehavParam; never advances.
        { CT::PROJECTILE_LEVEL,          "ProjectileLevel",        {} }
    };
    static const bool checked = []()
    {
        if (COMMANDS.size() != static_cast<std::size_t>(Behaviours::COMMAND_COUNT))
        {
            throw std::logic_error("Behaviour command table size mismatch");
        }
        for (std::size_t i = 0; i < COMMANDS.size(); ++i)
        {
            if (static_cast<std::size_t>(COMMANDS[i].id) != i)
            {
                throw std::logic_error("Behaviour command table out of order at " + COMMANDS[i].name);
            }
        }
        return true;
    }();
    (void)checked;
    return COMMANDS;
}

std::string Hex2(int v)
{
    char buf[8];
    std::snprintf(buf, sizeof(buf), "$%02X", v & 0xFF);
    return buf;
}

int ParamSize(PT type)
{
    switch (type)
    {
    case PT::UINT16:
    case PT::LONG_COORDINATE:
    case PT::FLAG:
        return 2;
    case PT::NONE:
        throw std::logic_error("Unexpected parameter type NONE");
    default:
        return 1;
    }
}

int RecordSize(const Behaviours::CommandDefinition& def)
{
    return std::accumulate(def.params.cbegin(), def.params.cend(), 1, [](int s, const auto& p)
        {
            return s + ParamSize(p.second);
        });
}

bool IsCoordinate(PT type)
{
    return type == PT::COORDINATE || type == PT::LONG_COORDINATE;
}

// Exact for every value a parameter can hold (integers and multiples of 1/16), so a
// message never shows a rounded bound such as 4095.94 for 4095.9375.
std::string FormatNumber(double v)
{
    std::ostringstream ss;
    ss.precision(17);
    ss << (v + 0.0);   // + 0.0: no "-0"
    return ss.str();
}

std::string FormatValue(const Behaviours::ParameterValue& v)
{
    if (std::holds_alternative<int>(v))
    {
        return std::to_string(std::get<int>(v));
    }
    return FormatNumber(std::get<double>(v));
}

std::string ParamList(const Behaviours::CommandDefinition& def)
{
    if (def.params.empty())
    {
        return "no parameters";
    }
    std::string list;
    for (const auto& p : def.params)
    {
        list += (list.empty() ? "" : ", ") + p.first;
    }
    return list;
}

} // namespace

int Behaviours::GetRecordSize(CommandType cmd)
{
    return RecordSize(GetCommand(cmd));
}

int Behaviours::GetParamSize(ParamType type)
{
    return ParamSize(type);
}

const Behaviours::CommandDefinition& Behaviours::GetCommand(CommandType cmd)
{
    return GetCommandById(static_cast<int>(cmd));
}

const Behaviours::CommandDefinition& Behaviours::GetCommandById(int id)
{
    if (id < 0 || id >= COMMAND_COUNT)
    {
        throw std::runtime_error("Unknown behaviour command " + std::to_string(id) + " (commands are 0-" +
            std::to_string(COMMAND_COUNT - 1) + ")");
    }
    return Commands()[static_cast<std::size_t>(id)];
}

const Behaviours::CommandDefinition& Behaviours::GetCommandByName(const std::string& name)
{
    static const std::unordered_map<std::string, int> BY_NAME = []()
    {
        std::unordered_map<std::string, int> m;
        for (const auto& c : Commands())
        {
            m.emplace(c.name, static_cast<int>(c.id));
        }
        return m;
    }();
    auto it = BY_NAME.find(name);
    if (it == BY_NAME.cend())
    {
        throw std::runtime_error("Unknown behaviour command \"" + name + "\"");
    }
    return GetCommandById(it->second);
}

std::pair<double, double> Behaviours::GetParamRange(ParamType type)
{
    switch (type)
    {
    case ParamType::UINT8:
    case ParamType::SOUND:
    case ParamType::LOW_CUTSCENE:
        return { 0, 255 };
    case ParamType::INT8:
        return { -128, 127 };
    case ParamType::UINT16:
        return { 0, 65535 };
    case ParamType::LABEL:
        return { 1, MAX_SCRIPT_BYTES };
    case ParamType::COORDINATE:
        return { 0, 255 / 16.0 };
    case ParamType::LONG_COORDINATE:
        return { 0, 65535 / 16.0 };
    case ParamType::FLAG:
        return { 0, 255 * 8 + 7 };
    case ParamType::HIGH_CUTSCENE:
        return { 256, 511 };
    case ParamType::DIRECTION:
        return { 0, 3 };
    case ParamType::SPRITE_SLOT:
        return { 0, 255 };
    case ParamType::TILE_SWAP:
        return { 0, 31 };
    case ParamType::INPUT_SCRIPT:
        return { 0, 127 };
    case ParamType::NONE:
        break;
    }
    throw std::logic_error("Unexpected parameter type NONE");
}

void Behaviours::Validate(const Command& cmd, int command_count)
{
    const auto& def = GetCommand(cmd.command);
    if (cmd.params.size() != def.params.size())
    {
        throw std::runtime_error(def.name + ": expected " + std::to_string(def.params.size()) + " parameter(s) (" +
            ParamList(def) + "), got " + std::to_string(cmd.params.size()));
    }
    for (std::size_t i = 0; i < def.params.size(); ++i)
    {
        const auto& [name, value, type] = cmd.params[i];
        const auto& [def_name, def_type] = def.params[i];
        if (name != def_name)
        {
            throw std::runtime_error(def.name + ": parameter " + std::to_string(i + 1) + " is named \"" + name +
                "\"; expected " + ParamList(def));
        }
        if (type != def_type)
        {
            throw std::runtime_error(def.name + ": parameter " + name + " has the wrong type");
        }
        if (IsCoordinate(type) != std::holds_alternative<double>(value))
        {
            throw std::runtime_error(def.name + ": " + name + " holds " +
                (std::holds_alternative<double>(value) ? "a fractional" : "an integer") + " value; expected " +
                (IsCoordinate(type) ? "a number of cells in 1/16ths" : "an integer"));
        }
        const auto [lo, hi] = GetParamRange(type);
        const double v = std::holds_alternative<int>(value) ? std::get<int>(value) : std::get<double>(value);
        const double max = (type == ParamType::LABEL && command_count >= 0) ? std::min<double>(command_count, hi) : hi;
        if (!std::isfinite(v) || v < lo || v > max)
        {
            const std::string range = FormatNumber(lo) + "-" + FormatNumber(max);
            throw std::runtime_error(def.name + ": " + name + " " + FormatValue(value) + " is out of range " +
                (type == ParamType::LABEL ? "(it must be the number of a command of this script, " + range + ")"
                                          : range));
        }
        if (IsCoordinate(type) && v * 16.0 != std::floor(v * 16.0))
        {
            throw std::runtime_error(def.name + ": " + name + " " + FormatValue(value) +
                " is not a whole number of 1/16ths (the game stores it in pixels)");
        }
    }
}

bool Behaviours::FallsThrough(const std::vector<Command>& cmds)
{
    // Commands whose handler never calls LoadNextCmd: the script never runs past them.
    auto stops = [](const Command& c)
    {
        switch (c.command)
        {
        case CommandType::THROWN_OBJECT:      // restore the saved behaviour or clear it
        case CommandType::PUT_DOWN_OBJECT:
        case CommandType::THROWN_SHOP_ITEM:
        case CommandType::PUT_DOWN_SHOP_ITEM:
        case CommandType::RUN_SPECIAL_AI:     // jmp j_RunEnemyAI_B
        case CommandType::LOOT:
        case CommandType::SHOP_ITEM:
        case CommandType::DESPAWN_ENTITY:     // jmp j_HideSprite
        case CommandType::SPECIAL_ANIMATION:  // ends in HideSprite
        case CommandType::PROJECTILE_LEVEL:   // despawns on impact
            return true;
        case CommandType::PAUSE:              // Pause 0: BehavParam:BehavCmd = 0 runs EB_NULL
            return c.params.size() == 1 && std::holds_alternative<int>(std::get<1>(c.params[0])) &&
                std::get<int>(std::get<1>(c.params[0])) == 0;
        default:
            return false;
        }
    };
    std::vector<bool> seen(cmds.size(), false);
    std::size_t i = 0;
    while (i < cmds.size() && !seen[i])
    {
        seen[i] = true;
        const auto& c = cmds[i];
        if (stops(c))
        {
            return false;
        }
        if (c.command == CommandType::GOTO_INSTRUCTION)
        {
            if (c.params.size() != 1 || !std::holds_alternative<int>(std::get<1>(c.params[0])))
            {
                return false;
            }
            const int target = std::get<int>(std::get<1>(c.params[0]));
            if (target < 1 || target > static_cast<int>(cmds.size()))
            {
                return false;
            }
            i = static_cast<std::size_t>(target - 1);
        }
        else
        {
            // RepeatEnd loops back but continues here once its count runs out.
            ++i;
        }
    }
    return i >= cmds.size();
}

void Behaviours::ValidateInputScripts(const ScriptMap& behaviours, int sequence_count)
{
    for (const auto& [id, script] : behaviours)
    {
        for (std::size_t c = 0; c < script.second.size(); ++c)
        {
            const auto& cmd = script.second[c];
            if (cmd.command != CommandType::PLAYBACK_INPUT || cmd.params.size() != 1 ||
                !std::holds_alternative<int>(std::get<1>(cmd.params[0])))
            {
                continue;
            }
            const int seq = std::get<int>(std::get<1>(cmd.params[0]));
            if (seq >= sequence_count)
            {
                throw std::runtime_error(GetScriptName(id) + " command #" + std::to_string(c + 1) +
                    ": PlaybackInput: InputScript " + std::to_string(seq) + " does not exist (the input playback table has " +
                    (sequence_count <= 0 ? std::string("no sequences)")
                                         : std::to_string(sequence_count) + " sequence(s), 0-" + std::to_string(sequence_count - 1) + ")"));
            }
        }
    }
}

std::string Behaviours::GetScriptName(int id)
{
    if (id < 0 || id >= MAX_SCRIPTS)
    {
        throw std::runtime_error("Behaviour script id " + std::to_string(id) + " is out of range 0-" +
            std::to_string(MAX_SCRIPTS - 1));
    }
    char buf[16];
    std::snprintf(buf, sizeof(buf), "Behaviour%03d", id);
    return buf;
}

std::wstring Behaviours::GetDisplayName(int id)
{
    return Labels::Get(Labels::C_BEHAVIOURS, id).value_or(utf8_to_wstr(GetScriptName(id)));
}

Behaviours::ScriptMap Behaviours::Unpack(const std::vector<uint8_t>& offsets, const std::vector<uint8_t>& behaviour_table)
{
    if (offsets.size() != static_cast<std::size_t>(MAX_SCRIPTS))
    {
        throw std::runtime_error("Behaviour offset table has " + std::to_string(offsets.size()) +
            " entries; the game has exactly " + std::to_string(MAX_SCRIPTS) + " scripts");
    }
    ScriptMap result;
    std::size_t file_pos = 0;
    for (std::size_t i = 0; i < offsets.size(); ++i)
    {
        const int id = static_cast<int>(i);
        const std::string name = GetScriptName(id);
        const std::size_t len = offsets[i];
        if (file_pos + len > behaviour_table.size())
        {
            throw std::runtime_error(name + " (bytes " + std::to_string(file_pos) + "-" + std::to_string(file_pos + len - 1) +
                ") runs past the end of the behaviour table (" + std::to_string(behaviour_table.size()) + " bytes)");
        }
        const uint8_t* bytes = behaviour_table.data() + file_pos;
        file_pos += len;

        std::vector<Command> cmds;
        std::vector<std::size_t> starts;
        struct PendingLabel { std::size_t cmd; std::size_t param; std::size_t at; long target; };
        std::vector<PendingLabel> labels;
        std::size_t j = 0;
        while (j < len)
        {
            const int cmd_id = bytes[j];
            const std::string where = name + " byte " + std::to_string(j);
            if (cmd_id >= COMMAND_COUNT)
            {
                throw std::runtime_error(where + ": unknown command " + Hex2(cmd_id) + " (commands are $00-" +
                    Hex2(COMMAND_COUNT - 1) + ")");
            }
            const auto& def = GetCommandById(cmd_id);
            const std::size_t size = static_cast<std::size_t>(RecordSize(def));
            if (j + size > len)
            {
                throw std::runtime_error(where + ": " + def.name + " needs " + std::to_string(size) +
                    " bytes but the script ends after " + std::to_string(len - j));
            }
            starts.push_back(j);
            Command cmd{ def.id, {} };
            std::size_t k = j + 1;
            for (const auto& [pname, ptype] : def.params)
            {
                const uint8_t b0 = bytes[k];
                const uint8_t b1 = (ParamSize(ptype) == 2) ? bytes[k + 1] : 0;
                auto refuse = [&](const std::string& why)
                {
                    return std::runtime_error(where + ": " + def.name + " " + pname + " byte " + Hex2(b0) + " " + why);
                };
                ParameterValue value = 0;
                switch (ptype)
                {
                case ParamType::UINT8:
                case ParamType::SOUND:
                case ParamType::LOW_CUTSCENE:
                    value = static_cast<int>(b0);
                    break;
                case ParamType::INT8:
                    value = static_cast<int>(static_cast<int8_t>(b0));
                    break;
                case ParamType::HIGH_CUTSCENE:
                    value = 256 + b0;
                    break;
                case ParamType::UINT16:
                    value = (b0 << 8) | b1;
                    break;
                case ParamType::COORDINATE:
                    value = b0 / 16.0;
                    break;
                case ParamType::LONG_COORDINATE:
                    value = ((b0 << 8) | b1) / 16.0;
                    break;
                case ParamType::FLAG:
                    if (b1 > 7)
                    {
                        throw refuse("has bit number " + std::to_string(b1) + "; a flag bit is 0-7");
                    }
                    value = (b0 << 3) | b1;
                    break;
                case ParamType::LABEL:
                    labels.push_back({ cmds.size(), cmd.params.size(), j, static_cast<long>(j) + static_cast<int8_t>(b0) });
                    value = 0;
                    break;
                case ParamType::DIRECTION:
                case ParamType::SPRITE_SLOT:
                case ParamType::INPUT_SCRIPT:
                {
                    const auto [lo, hi] = GetParamRange(ptype);
                    if (b0 > hi)
                    {
                        throw refuse("is out of range " + std::to_string(static_cast<int>(lo)) + "-" +
                            std::to_string(static_cast<int>(hi)));
                    }
                    value = static_cast<int>(b0);
                    break;
                }
                case ParamType::TILE_SWAP:
                    if (b0 < 1 || b0 > 32)
                    {
                        throw refuse("does not name a tile swap trigger (bytes 1-32 are triggers 0-31)");
                    }
                    value = b0 - 1;
                    break;
                case ParamType::NONE:
                    throw std::logic_error("Unexpected parameter type NONE");
                }
                cmd.params.emplace_back(pname, value, ptype);
                k += static_cast<std::size_t>(ParamSize(ptype));
            }
            cmds.push_back(std::move(cmd));
            j += size;
        }
        for (const auto& l : labels)
        {
            const auto it = (l.target < 0) ? starts.cend()
                : std::find(starts.cbegin(), starts.cend(), static_cast<std::size_t>(l.target));
            if (it == starts.cend())
            {
                throw std::runtime_error(name + " byte " + std::to_string(l.at) + ": " +
                    GetCommand(cmds[l.cmd].command).name + " target byte " + std::to_string(l.target) +
                    " is not the start of a command of this script");
            }
            std::get<1>(cmds[l.cmd].params[l.param]) = static_cast<int>(std::distance(starts.cbegin(), it)) + 1;
        }
        result.emplace(id, std::make_pair(name, std::move(cmds)));
    }
    return result;
}

std::pair<std::vector<uint8_t>, std::vector<uint8_t>> Behaviours::Pack(const ScriptMap& behaviours)
{
    // Map keys are unique and sorted, so this is exactly the ids 0 .. MAX_SCRIPTS - 1.
    if (behaviours.size() != static_cast<std::size_t>(MAX_SCRIPTS) || behaviours.cbegin()->first != 0 ||
        behaviours.crbegin()->first != MAX_SCRIPTS - 1)
    {
        int missing = 0;
        while (behaviours.count(missing) != 0)
        {
            ++missing;
        }
        throw std::runtime_error("Behaviour scripts must be exactly ids 0-" + std::to_string(MAX_SCRIPTS - 1) +
            " (the game reads any 10-bit id, and the engine fixed ones up to $384): " +
            (missing < MAX_SCRIPTS ? "id " + std::to_string(missing) + " is missing"
                                   : "id " + std::to_string(behaviours.crbegin()->first) + " is extra"));
    }
    std::vector<uint8_t> offset_bytes;
    std::vector<uint8_t> behaviour_bytes;
    for (const auto& [id, script] : behaviours)
    {
        const std::string name = GetScriptName(id);
        if (script.first != name)
        {
            throw std::runtime_error("Behaviour script " + std::to_string(id) + " is named \"" + script.first +
                "\"; its name must be " + name);
        }
        const auto& cmds = script.second;
        std::vector<std::size_t> starts;
        std::size_t len = 0;
        for (std::size_t c = 0; c < cmds.size(); ++c)
        {
            try
            {
                Validate(cmds[c], static_cast<int>(cmds.size()));
            }
            catch (const std::exception& e)
            {
                throw std::runtime_error(name + " command #" + std::to_string(c + 1) + ": " + e.what());
            }
            starts.push_back(len);
            len += static_cast<std::size_t>(RecordSize(GetCommand(cmds[c].command)));
        }
        if (len > static_cast<std::size_t>(MAX_SCRIPT_BYTES))
        {
            throw std::runtime_error(name + " is " + std::to_string(len) + " bytes; a script can be at most " +
                std::to_string(MAX_SCRIPT_BYTES) + " (its length is one byte of SpriteBehaviourOffsets)");
        }
        for (std::size_t c = 0; c < cmds.size(); ++c)
        {
            behaviour_bytes.push_back(static_cast<uint8_t>(cmds[c].command));
            for (const auto& [pname, value, type] : cmds[c].params)
            {
                const int iv = std::holds_alternative<int>(value) ? std::get<int>(value) : 0;
                switch (type)
                {
                case ParamType::UINT8:
                case ParamType::SOUND:
                case ParamType::LOW_CUTSCENE:
                case ParamType::DIRECTION:
                case ParamType::SPRITE_SLOT:
                case ParamType::INPUT_SCRIPT:
                case ParamType::INT8:
                    behaviour_bytes.push_back(static_cast<uint8_t>(iv & 0xFF));
                    break;
                case ParamType::HIGH_CUTSCENE:
                    behaviour_bytes.push_back(static_cast<uint8_t>(iv - 256));
                    break;
                case ParamType::TILE_SWAP:
                    behaviour_bytes.push_back(static_cast<uint8_t>(iv + 1));
                    break;
                case ParamType::UINT16:
                    behaviour_bytes.push_back(static_cast<uint8_t>(iv >> 8));
                    behaviour_bytes.push_back(static_cast<uint8_t>(iv & 0xFF));
                    break;
                case ParamType::FLAG:
                    behaviour_bytes.push_back(static_cast<uint8_t>(iv >> 3));
                    behaviour_bytes.push_back(static_cast<uint8_t>(iv & 0x07));
                    break;
                case ParamType::COORDINATE:
                    behaviour_bytes.push_back(static_cast<uint8_t>(std::lround(std::get<double>(value) * 16.0)));
                    break;
                case ParamType::LONG_COORDINATE:
                {
                    const long px = std::lround(std::get<double>(value) * 16.0);
                    behaviour_bytes.push_back(static_cast<uint8_t>(px >> 8));
                    behaviour_bytes.push_back(static_cast<uint8_t>(px & 0xFF));
                    break;
                }
                case ParamType::LABEL:
                {
                    // Relative to this command's byte (EB_GoToInstruction :796-800).
                    const long offset = static_cast<long>(starts[static_cast<std::size_t>(iv - 1)]) - static_cast<long>(starts[c]);
                    if (offset < -128 || offset > 127)
                    {
                        throw std::runtime_error(name + " command #" + std::to_string(c + 1) + ": " +
                            GetCommand(cmds[c].command).name + " to command #" + std::to_string(iv) + " is " +
                            std::to_string(offset) + " bytes away; a goto reaches -128 to +127 bytes");
                    }
                    behaviour_bytes.push_back(static_cast<uint8_t>(offset & 0xFF));
                    break;
                }
                case ParamType::NONE:
                    throw std::logic_error("Unexpected parameter type NONE");
                }
            }
        }
        offset_bytes.push_back(static_cast<uint8_t>(len));
    }
    return { offset_bytes, behaviour_bytes };
}

} // namespace Landstalker
