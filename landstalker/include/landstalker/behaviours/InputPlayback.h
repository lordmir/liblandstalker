#ifndef _INPUT_PLAYBACK_H_
#define _INPUT_PLAYBACK_H_

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace Landstalker {

// The input playback table (InputPlayback, code/gamelogic/playbackinput.asm): scripted pad input
// that replaces the whole pad while it runs. PlaybackInput(k) (playbackinput.asm:7-22) seeks byte
// by byte past k $80 bytes, loads the pair there (buttons, timer) without an end check, and keeps
// the address of the next pair; ProcessControlScript (gameloop.asm:69-106) then plays the buttons
// once a game frame. A timer of $FE holds the buttons until something stops the playback; any
// other timer counts down, and at 0 the next pair is fetched: a buttons byte with bit 7 set ends
// the sequence, and that frame reads the real pad again. So a step holds its buttons for its timer
// frames, and a sequence's last step for its timer - 1 (its last frame is live).
//
// As the archive gives it (entities/input_playback.yaml, docs/assets_format.md):
//
//   sequences:
//     # 0 DoorSE: uses.doors.se; PlaybackInput in B743
//     - name: DoorSE
//       steps: [{buttons: [down, right], frames: 18}]
//     ...
//     # 9 Lock: uses.lock, uses.rescue_lock; LockPlayerInput in 126 commands of 124 behaviours
//     - name: Lock
//       steps: [{buttons: [], hold: true}]
//   uses:
//     doors: {ne: 2, se: 0, sw: 3, nw: 1}
//     door_warp_timer: 2
//     ice: {ne: 54, se: 55, sw: 56, nw: 57}
//     recoil: {ne: 7, se: 5, sw: 6, nw: 4}
//     death: 8
//     enemy_stun: {gola: 8, stone_warrior: 8}
//     lock: 9
//     rescue_lock: 9
//
// "frames" is the raw timer (1-253); "hold: true" is the timer $FE, and ends the sequence.
// "uses" is read only: the sequences and the timer the game's code plays and tests, read from the
// code (SpriteData::GetInputPlaybackUses).
namespace InputPlayback {

// A sequence's end, after its last pair (the byte PlaybackInput seeks)
constexpr uint8_t END = 0x80;
// The timer that holds a step's buttons for ever
constexpr uint8_t HOLD = 0xFE;
// The pad's bits (g_Controller1State, controls.inc's CTRLBF_*). START is the end bit of a buttons
// byte, so no step holds it.
constexpr uint8_t BUTTON_UP = 0x01;
constexpr uint8_t BUTTON_DOWN = 0x02;
constexpr uint8_t BUTTON_LEFT = 0x04;
constexpr uint8_t BUTTON_RIGHT = 0x08;
constexpr uint8_t BUTTON_B = 0x10;
constexpr uint8_t BUTTON_C = 0x20;
constexpr uint8_t BUTTON_A = 0x40;
constexpr uint8_t BUTTON_START = 0x80;
// The highest timer a counted step can have: $FE holds, and $FF (which counts one frame and then
// holds, ProcessControlScript's subq.b from $FF to $FE) isn't one the archive writes
constexpr uint8_t MAX_FRAMES = 0xFD;

struct Step
{
    uint8_t buttons = 0;
    uint8_t timer = 0;

    bool IsHold() const { return timer == HOLD; }
    bool operator==(const Step&) const = default;
};

struct Sequence
{
    // Optional: nothing in the game's data holds it (the C_INPUT_SCRIPT label is the default)
    std::string name;
    std::vector<Step> steps;

    bool operator==(const Sequence&) const = default;
};

struct Table
{
    std::vector<Sequence> sequences;

    bool operator==(const Table&) const = default;
};

// The sequences of the table's bytes (without the $FF that pads the table, which SpriteData keeps
// apart), as PlaybackInput and ProcessControlScript read them: sequence k starts after the k-th
// $80; its first pair is always taken; after that, a buttons byte with bit 7 set ends it; a $FE
// timer is a hold, after which nothing is read. Throws, naming the sequence and the byte, for bytes
// the game would read otherwise than as such a table: an empty sequence (PlaybackInput would load
// its $80 as buttons), a pair cut short, a first pair whose buttons have bit 7 set, a sequence
// ended by a byte other than $80 (the seek wouldn't stop there), pairs after a hold, a timer 0 or
// $FF, or bytes after the last $80.
Table FromBytes(const std::vector<uint8_t>& bytes);
// The table's bytes: each sequence's pairs, then $80. Names aren't kept.
std::vector<uint8_t> ToBytes(const Table& table);
// Why the table can't be the game's, or nullopt: no sequences, an empty sequence, a step after a
// hold, a timer 0, $FF (or $FE outside a hold), buttons START or more. With rom (what the ROM and
// the disassembly hold, which PlaybackInput seeks byte by byte): a timer $80 too, which the seek
// would take for a sequence's end.
std::optional<std::string> Validate(const Table& table, bool rom);

// The buttons' names, in the scenario schema's words (up down left right a b c), and back
std::vector<std::string> ButtonNames(uint8_t buttons);
std::optional<uint8_t> ButtonBit(const std::string& name);

// What the game's code plays and tests, read from the code (read only): each a sequence index but
// door_warp_timer
struct Uses
{
    // By the player's facing (or the door's way)
    struct Ways
    {
        uint8_t ne = 0;
        uint8_t se = 0;
        uint8_t sw = 0;
        uint8_t nw = 0;

        bool operator==(const Ways&) const = default;
    };
    struct Stun
    {
        uint8_t gola = 0;
        uint8_t stone_warrior = 0;

        bool operator==(const Stun&) const = default;
    };
    Ways doors;                  // HandleFloorDoorNE/SE/SW/NW (floortypes.asm)
    uint8_t door_warp_timer = 0; // HandleFloorDoor: a FLOOR_DOOR warps the player at this timer byte
    Ways ice;                    // HandleIceNE..NW, only while no playback runs
    Ways recoil;                 // DamageRecoilCmd (combat.asm), by the facing after the hit
    uint8_t death = 0;           // PlayerDeath
    Stun enemy_stun;             // EnemyAI_Gola, EnemyAI_StoneWarrior (their quake's stun)
    uint8_t lock = 0;            // EB_LockPlayerInput (spritebehaviours.asm)
    uint8_t rescue_lock = 0;     // _massanRescue (playerspecialanim.asm)

    bool operator==(const Uses&) const = default;
};

// The uses as (key, value) pairs, keys as the YAML names them ("doors.ne", "door_warp_timer", ...),
// in the YAML's order; sequences says which are sequence indices (all but door_warp_timer)
std::vector<std::pair<std::string, int>> UseList(const Uses& uses, bool sequences_only = false);
// Why the uses can't go with a table of count sequences (an index past it), or nullopt
std::optional<std::string> ValidateUses(const Uses& uses, std::size_t count);

// The table and the uses as YAML (above), with comment(k) for sequence k's comment line (after its
// index and name). Without uses, no "uses" key.
std::string ToYaml(const Table& table, const std::optional<Uses>& uses, const std::function<std::string(std::size_t)>& comment);
// The table and the uses of the YAML. Throws, saying where, for what isn't the format: a key
// missing, unknown or given twice; a step without frames or hold, or with both; frames outside
// 1-253; hold not true; an unknown button or start; a uses index or the timer outside a byte.
// Validate(table, false) and ValidateUses are applied too.
std::pair<Table, Uses> FromYaml(const std::string& yaml);

} // namespace InputPlayback
} // namespace Landstalker

#endif // _INPUT_PLAYBACK_H_
