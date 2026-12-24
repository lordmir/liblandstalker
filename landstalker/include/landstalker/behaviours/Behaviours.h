#ifndef _BEHAVIOURS_H_
#define _BEHAVIOURS_H_

#include <cstdint>
#include <string>
#include <vector>
#include <map>
#include <variant>
#include <tuple>
#include <utility>

namespace Landstalker {

// Behaviour scripts: the per-entity byte-code run every tick by OnTick
// (code/sprites/spritebehaviourjumptable.asm), one EB_* handler per command
// (code/sprites/spritebehaviours.asm). A script is a byte stream of
// {command, arguments...} records; SpriteBehaviourOffsets holds one length byte
// per script and SpriteBehaviourTable the scripts back to back
// (code/sprites/loadspritebehaviour.asm). Command and parameter layouts below
// were checked against each handler; see the comments in Behaviours.cpp.
class Behaviours
{
public:
    // Enum names are the disassembly's BHV_* constants
    // (code/include/constants/behaviours.inc); command names (YAML, GetCommand().name)
    // are the EB_* handler names (spritebehaviourjumptable.asm), except for the two
    // codes that share another command's handler ($2F, $32), which take their BHV_*
    // name. Every id from $00 to $67 is a command: the dispatch table ends at $67.
    enum class CommandType : uint8_t
    {
        PAUSE                      = 0x00,
        MOVE_TIMED                 = 0x01,
        TURN_CW                    = 0x02,
        TURN_CCW                   = 0x03,
        TURN_NE                    = 0x04,
        TURN_SE                    = 0x05,
        TURN_SW                    = 0x06,
        TURN_NW                    = 0x07,
        SET_DIR_CW                 = 0x08,
        SET_DIR_CCW                = 0x09,
        SET_DIR_NE                 = 0x0A,
        SET_DIR_SE                 = 0x0B,
        SET_DIR_SW                 = 0x0C,
        SET_DIR_NW                 = 0x0D,
        MAKE_VISIBLE               = 0x0E,
        MAKE_INVISIBLE             = 0x0F,
        THROWN_OBJECT              = 0x10, // engine state: thrown/dropped carried object in flight
        MOVE_RELATIVE              = 0x11,
        GOTO_INSTRUCTION           = 0x12,
        MOVE_UNTIL_COLLISION       = 0x13,
        TURN_RANDOM                = 0x14,
        SET_DIR_RANDOM             = 0x15,
        PUT_DOWN_OBJECT            = 0x16, // engine state: put-down object sliding to rest
        TURN_RANDOM_IMM            = 0x17,
        TURN_CW_IMM                = 0x18,
        TURN_CCW_IMM               = 0x19,
        TURN_NE_IMM                = 0x1A,
        TURN_SE_IMM                = 0x1B,
        TURN_SW_IMM                = 0x1C,
        TURN_NW_IMM                = 0x1D,
        FREEZE                     = 0x1E,
        SET_SPEED_1                = 0x1F,
        SET_SPEED_2                = 0x20,
        SET_SPEED_4                = 0x21,
        SET_SPEED_8                = 0x22,
        TURN_180                   = 0x23,
        SET_DIR_180                = 0x24,
        TURN_180_IMM               = 0x25,
        FOLLOW_PLAYER_JUMP         = 0x26,
        JUMP                       = 0x27,
        ENABLE_ROTATION            = 0x28,
        DISABLE_ROTATION           = 0x29,
        MOVE_RANDOM_TIME           = 0x2A,
        RUN_SPECIAL_AI             = 0x2B,
        FOLLOW_PLAYER_NO_JUMP      = 0x2C,
        LOOT                       = 0x2D, // engine state: dropped money bag/item box
        ITEM                       = 0x2E,
        THROWN_ITEM                = 0x2F, // engine state: $10 for an item ($2E)
        MOVE_UP_RELATIVE           = 0x30,
        MOVE_DOWN_RELATIVE         = 0x31,
        PUT_DOWN_ITEM              = 0x32, // engine state: $16 for an item ($2E)
        FLEE_PLAYER                = 0x33,
        PLAYBACK_INPUT             = 0x34,
        RESET_PLAYBACK             = 0x35,
        WAIT_FOR_CONDITION         = 0x36,
        LOCK_PLAYER_INPUT          = 0x37,
        ENABLE_GRAVITY             = 0x38,
        DISABLE_GRAVITY            = 0x39,
        MOVE_UP_TIMED              = 0x3A,
        MOVE_DOWN_TIMED            = 0x3B,
        MOVE_UP_ABSOLUTE           = 0x3C,
        MOVE_DOWN_ABSOLUTE         = 0x3D,
        DESPAWN_ENTITY             = 0x3E,
        MOVE_UP_UNTIL_COLLISION    = 0x3F,
        MOVE_DOWN_UNTIL_COLLISION  = 0x40,
        SET_FLAG                   = 0x41,
        WAIT_FOR_FLAG_SET          = 0x42,
        CLEAR_FLAG                 = 0x43,
        HIDE                       = 0x44,
        SHOW_WHEN_COLLISION_CLEAR  = 0x45,
        WAIT_FOR_FLAG_CLEAR        = 0x46,
        WAIT_SPRITE_NOT_HOSTILE    = 0x47,
        SET_ENTITY_SPEED           = 0x48,
        ACTIVATE_SWITCH            = 0x49,
        RESET_SWITCH               = 0x4A,
        MOVE_TO_XY_POS_IMM         = 0x4B,
        MOVE_TO_Z_POS_IMM          = 0x4C,
        RESET_TO_INIT_PARAMS       = 0x4D,
        START_LO_CUTSCENE          = 0x4E,
        MOVE_NO_CLIP               = 0x4F,
        ROTATE_PLAYER              = 0x50,
        MAKE_HOSTILE               = 0x51,
        MAKE_NON_HOSTILE           = 0x52,
        DISABLE_WALK_BACKWARDS     = 0x53,
        ENABLE_WALK_BACKWARDS      = 0x54,
        SPECIAL_ANIMATION          = 0x55,
        MOVE_UP_TO_INIT_POS        = 0x56,
        TRIGGER_TILE_SWAP          = 0x57,
        UPDATE_SPRITE_FACING       = 0x58,
        PRINT_TEXT                 = 0x59,
        PROJECTILE_HIT_ENEMIES     = 0x5A,
        SET_TARGET_POSITION        = 0x5B,
        MOVE_TO_TARGET_POSITION    = 0x5C,
        REPEAT_BEGIN               = 0x5D,
        REPEAT_END                 = 0x5E,
        DECAY_FLASH                = 0x5F,
        FLASH_SPIN_APPEAR          = 0x60,
        FLASH_SPIN_DISAPPEAR       = 0x61,
        PLAY_SOUND                 = 0x62,
        PROJECTILE_MOVE            = 0x63,
        START_HI_CUTSCENE          = 0x64,
        PROJECTILE_DIAG_RIGHT      = 0x65,
        PROJECTILE_DIAG_LEFT       = 0x66,
        PROJECTILE_LEVEL           = 0x67
    };
    // Number of commands: ids 0 .. COMMAND_COUNT - 1 are all valid.
    static constexpr int COMMAND_COUNT = 0x68;

    // How a parameter's byte(s) encode its value. GetParamRange() gives each type's valid
    // values; Pack() and the YAML reader refuse anything outside it.
    enum class ParamType
    {
        NONE,
        UINT8,           // 1 byte, 0-255 (counts: ticks, steps, ...)
        INT8,            // 1 byte, -128-127
        UINT16,          // 2 bytes big-endian, 0-65535
        LABEL,           // 1 byte signed offset to a command of the same script; the value is
                         // that command's 1-based number in the script
        COORDINATE,      // 1 byte in pixels; the value is in cells/levels (byte / 16), exact 1/16ths
        LONG_COORDINATE, // 2 bytes big-endian in pixels; the value is in cells (word / 16), exact 1/16ths
        FLAG,            // 2 bytes {flag byte, bit}; the value is byte * 8 + bit, 0-2047
        SOUND,           // 1 byte sound id
        LOW_CUTSCENE,    // 1 byte cutscene action 0-255
        HIGH_CUTSCENE,   // 1 byte; the value is cutscene action 256 + byte, 256-511
        DIRECTION,       // 1 byte facing 0-3 (NE, SE, SW, NW)
        SPRITE_SLOT,     // 1 byte: a room entity by its place in the room's list, 0-255 (the game's
                         // Sprite1 + slot * $80: its table has 15, so the ROM and the disassembly
                         // take 0-14, which SpriteData's write back checks; an engine needn't cap it)
        TILE_SWAP,       // 1 byte; the value is the room tile swap's trigger number 0-31 (byte - 1)
        INPUT_SCRIPT     // 1 byte input playback sequence 0-127
    };

    using ParameterValue = std::variant<int, double>;
    // {name, value, type}: value holds a double for COORDINATE/LONG_COORDINATE, else an int.
    using Parameter = std::tuple<std::string, ParameterValue, ParamType>;

    struct CommandDefinition
    {
        CommandType id;
        std::string name;
        std::vector<std::pair<std::string, ParamType>> params;
    };

    struct Command
    {
        CommandType command = CommandType::PAUSE;
        std::vector<Parameter> params;

        bool operator==(const Command& rhs) const
        {
            return (this->command == rhs.command && this->params == rhs.params);
        }
        bool operator!=(const Command& rhs) const
        {
            return !(*this == rhs);
        }
    };

    // Script id -> {canonical name (GetScriptName(id)), commands}. A complete set holds every
    // id 0 .. MAX_SCRIPTS - 1.
    using ScriptMap = std::map<int, std::pair<std::string, std::vector<Command>>>;

    // BehaviourLUTIndex is 10 bits (Entity behaviour, LoadSpriteBehaviour), and each script's
    // length is one byte of SpriteBehaviourOffsets. The game has exactly MAX_SCRIPTS scripts:
    // LoadSpriteBehaviour finds script N by summing the first N lengths without a bound, room
    // entities hold any 10-bit id and the engine loads fixed ids (BHVS_*, up to $384), so a
    // shorter offsets table would send those ids into unrelated bytes.
    static constexpr int MAX_SCRIPTS = 1024;
    static constexpr int MAX_SCRIPT_BYTES = 255;

    // All throw std::runtime_error for an unknown command.
    static const CommandDefinition& GetCommand(CommandType cmd);
    static const CommandDefinition& GetCommandById(int id);
    static const CommandDefinition& GetCommandByName(const std::string& name);

    // Bytes of one record of cmd in a script: the command byte, then each parameter's bytes in
    // order (UINT16, LONG_COORDINATE and FLAG take 2, the others 1). Throws std::runtime_error
    // for an unknown command.
    static int GetRecordSize(CommandType cmd);
    // Bytes a parameter of type takes in a record (1 or 2); throws std::logic_error for NONE.
    static int GetParamSize(ParamType type);

    // Inclusive range of a parameter type's values, in value units (the LABEL range is
    // 1-255 here; a script's own command count bounds it further). COORDINATE and
    // LONG_COORDINATE values must also be exact multiples of 1/16.
    static std::pair<double, double> GetParamRange(ParamType type);

    // Throws std::runtime_error, naming the command, if cmd's parameters don't match its
    // definition (count, names, types, value alternatives) or a value is out of range or
    // inexact. LABEL targets are checked against command_count (the script's length in
    // commands) when it is given.
    static void Validate(const Command& cmd, int command_count = -1);

    // True if the game can run past the script's last command: no handler stops it there (the
    // commands that never advance are GoToInstruction, RunSpecialAI, Loot, Item,
    // DespawnEntity, SpecialAnimation, ProjectileLevel, the four engine-state object commands
    // and Pause 0), so LoadNextCmd moves on into the next script's bytes and runs them. An
    // empty script falls through at once. Follows gotos; tolerates invalid ones (an editor may
    // ask mid-edit), treating a goto to a command that does not exist as stopping there.
    static bool FallsThrough(const std::vector<Command>& cmds);

    // Throws std::runtime_error, naming the script and command, if a PlaybackInput command
    // names a sequence the InputPlayback table lacks: PlaybackInput (playbackinput.asm) skips
    // InputScript $80 terminators with no bound. sequence_count is the table's number of $80
    // bytes.
    static void ValidateInputScripts(const ScriptMap& behaviours, int sequence_count);

    // Canonical internal name of script id: "Behaviour%03d" (Behaviour000 .. Behaviour1023).
    static std::string GetScriptName(int id);
    // Display name: the C_BEHAVIOURS label, else the canonical name.
    static std::wstring GetDisplayName(int id);

    // Throw std::runtime_error, naming the script and byte, on bad data (unknown command,
    // record cut short by its script's end, goto target not a command of the same script,
    // flag bit > 7, scripts overrunning the table, an offsets table without exactly
    // MAX_SCRIPTS entries). Bytes after the last script are unused section space and are
    // ignored.
    static ScriptMap Unpack(const std::vector<uint8_t>& offsets, const std::vector<uint8_t>& behaviour_table);
    // Throws std::runtime_error unless behaviours holds exactly the ids 0 .. MAX_SCRIPTS - 1,
    // and on a non-canonical name, a script longer than MAX_SCRIPT_BYTES bytes, an invalid
    // command (Validate) or a goto whose byte offset doesn't fit in a signed byte.
    static std::pair<std::vector<uint8_t>, std::vector<uint8_t>> Pack(const ScriptMap& behaviours);
};

} // namespace Landstalker

#endif // _BEHAVIOURS_H_
