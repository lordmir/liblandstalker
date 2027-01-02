#ifndef _CONDITIONS_H_
#define _CONDITIONS_H_

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace Landstalker {

// The conditions a behaviour script's WaitForCondition ($36, {Condition: n}) waits on, as data:
// the game's trigger actions (TA_xx, code/scripthandling/triggeractions.asm, dispatched by
// ProcessTriggerAction, code/scripthandling/triggeractionjumptable.asm) read as tests over the
// player, the entities, the flags, the inventory and the controller playback, with the actions
// some of them take when met. One YAML file a condition
// (entities/behaviours/conditions/Condition<NNN>.yaml, docs/assets_format.md):
//
//   Index: 10
//   Name: GumiHillPathHint
//   Test:
//     - player: {y: 0x15, sub_y: {max: 6}, facing: NE}
//     - flags:
//         set: [0x012]          # MASSAN_FARA_KIDNAPPED
//         clear: [0x013, 0x014] # GUMI_HILL_PATH_HINT, GUMI_FARA_TAKEN
//
// A condition is a list of cases tried in order: the first whose test holds runs its actions and
// gives its result; if none does, the condition gives Otherwise. "Test" (+ "Then") is the
// shorthand for one case that is met, with Otherwise not met. Each part's meaning is documented
// once, in docs/assets_format.md, as the game's code reads it. ConditionCode.h reads the
// conditions from a ROM's code and writes them back.
namespace Conditions {

// A condition's id: the byte of the script record {$36, id}
constexpr int MAX_ID = 0xFF;
// Room entities are counted from 0 (the archive's Slot: the game's sprite k + 1). The engine has
// no cap on them; this bounds the YAML's numbers. The game's code names slots 0-14.
constexpr int64_t MAX_SLOT = 0xFFFF;
// A reference's +n / -n: within -MAX_OFFSET to MAX_OFFSET (so the sum can't overflow)
constexpr int64_t MAX_OFFSET = 0xFFFF;
// Flag ids (the game's 13 bits; the state's flag count bounds them further: Validate)
constexpr int64_t MAX_FLAG = 0x1FFF;
constexpr int64_t MAX_ITEM = 0xFF;
// A sound command (trap #0's dc.w: the sound queue takes a byte)
constexpr int64_t MAX_SOUND = 0xFF;

// What a test reads of a body (the player or an entity). Each field's game meaning is in
// docs/assets_format.md; GetFieldInfo gives its name, range and the bodies it is on.
enum class Field : uint8_t
{
    X, Y, CELL, SUB_X, SUB_Y, FINE_X, FINE_Y, Z, Z_LOW, FLOOR, ON_FLOOR, FACING, ACTION,
    PREVIOUS_ACTION, FALL_JUMP_RATE, HURT_TIMER, SPECIAL_ANIMATION, STANDING_ON, HOSTILE,
    INVINCIBLE, HEALTH, PARKED, GRAVITY, GROUND_TYPE, HITBOX_Z_END_LOW, CHEST_OPENED, NOT_SOLID,
    WALK_BACKWARDS,
    // A room action's alone (FieldInfo::room_action_only): StateFlags bit 0 (SF_HIDDEN), and the word at $2A
    // (BehavParam and BehavCmd), as the room's entities spawn
    HIDDEN, BEHAVIOUR_WORD,
    COUNT
};

// Where a test or an action is: a WaitForCondition condition (Condition<NNN>.yaml), or a room
// action (rooms/room_actions.yaml, RoomActions.h), which runs as the room's entities spawn. Each
// refuses what isn't its own: a condition the room actions' tests (flag_number, pad), fields
// (hidden, behaviour_word) and writes (an entity's place, Z, facing, park, end_list, retype, the
// playback word); a room action self, memory, the player's writes and sound, and the entity fields
// the game computes only after the room actions (floor, on_floor, ground_type, hitbox_z_end_low).
enum class Context : uint8_t { CONDITION, ROOM_ACTION };

// What a value is
enum class ValueType : uint8_t
{
    NUMBER,      // an integer in [minimum, maximum]
    BOOL,        // true / false (1 / 0)
    FACING,      // NE / SE / SW / NW (0-3: RotationAndSize >> 6)
    CELL,        // a cell pair [x, y], each in [minimum, maximum]
    STANDING_ON, // a slot, or self / player / none / any (the STANDING_ON_ values)
    PARKED       // false / x / xy / true: the PARKED_ values
};

// The bodies a field is on: the player (player, and each body of bodies), an entity (entity,
// entities, self, and each body of bodies)
constexpr uint8_t ON_PLAYER = 1;
constexpr uint8_t ON_ENTITY = 2;

struct FieldInfo
{
    Field field;
    const char* name;
    ValueType type;
    int64_t minimum;
    int64_t maximum;
    uint8_t on;      // ON_PLAYER | ON_ENTITY
    bool writable;   // a condition's "set" action may write it (all such fields are BOOL)
    int hex;         // written in hex with at least this many digits; 0: in decimal
    bool spawn_writable;   // a room action's "set" writes it to an entity as the room's entities
                           // spawn: cell, z, facing, parked (x), hidden, behaviour_word
    bool room_action_only; // read and written only in room actions: hidden, behaviour_word
};
const FieldInfo& GetFieldInfo(Field field);
std::optional<Field> FindField(const std::string& name);

// The values of STANDING_ON besides a slot (SpriteUnderneath: the supporting body)
constexpr int64_t STANDING_ON_NONE = -1;   // nothing ($FFFF)
constexpr int64_t STANDING_ON_PLAYER = -2; // the player (offset 0)
constexpr int64_t STANDING_ON_SELF = -3;   // the waiting entity
constexpr int64_t STANDING_ON_ANY = -4;    // anything (not none)
// The values of PARKED (an entity moved off the map: X byte $7F, or X/Y word $7F7F)
constexpr int64_t PARKED_NO = 0;           // false: X byte not $7F
constexpr int64_t PARKED_X = 1;            // x: X byte $7F, Y byte not $7F
constexpr int64_t PARKED_XY = 2;           // xy: X/Y word $7F7F
constexpr int64_t PARKED_ANY = 3;          // true: X byte $7F (x or xy)

// The controller playback (g_ControllerPlayback): its word, its high byte (the buttons fed to the
// pad) and its low byte (g_ControllerPlaybackTimer)
enum class PlaybackField : uint8_t { WORD, INPUT, TIMER };

// A reference to another value as the test runs: "self.x+1", "player.z", "entity(1).cell",
// "memory.last_pos"
struct Reference
{
    enum class Base : uint8_t { SELF, PLAYER, ENTITY, MEMORY };
    Base base = Base::SELF;
    int64_t slot = 0;          // ENTITY
    Field field = Field::X;    // SELF, PLAYER, ENTITY
    std::string memory;        // MEMORY: the declared name
    int64_t offset = 0;        // +n / -n (NUMBER values only)

    bool operator==(const Reference&) const = default;
};

// A value: a number (a BOOL 0/1, a FACING 0-3, a STANDING_ON or PARKED value), a cell pair, or a
// reference
struct Operand
{
    enum class Kind : uint8_t { NUMBER, CELL, REFERENCE };
    Kind kind = Kind::NUMBER;
    int64_t number = 0;        // NUMBER; CELL: x
    int64_t y = 0;             // CELL
    Reference reference;       // REFERENCE

    static Operand Number(int64_t n) { Operand o; o.number = n; return o; }
    static Operand Cell(int64_t x, int64_t y) { Operand o; o.kind = Kind::CELL; o.number = x; o.y = y; return o; }
    static Operand Ref(const Reference& r) { Operand o; o.kind = Kind::REFERENCE; o.reference = r; return o; }
    bool operator==(const Operand&) const = default;
};

// How a value is compared. YAML: v (EQ), [lo, hi] (RANGE, inclusive), {min: n}, {max: n},
// {min: a, max: b} (RANGE), {ne: v}, {one_of: [...]}, {any_bits: m}, {no_bits: m},
// {mask: m, eq: v} (MASK_EQ). A BOOL takes EQ only; a FACING, CELL, STANDING_ON or PARKED EQ, NE
// and ONE_OF; a NUMBER all of them. A STANDING_ON's [a, b, ...] is ONE_OF; a CELL's [x, y] is EQ.
struct Comparison
{
    enum class Op : uint8_t { EQ, NE, MIN, MAX, RANGE, ONE_OF, ANY_BITS, NO_BITS, MASK_EQ };
    Op op = Op::EQ;
    // EQ NE MIN MAX ANY_BITS NO_BITS: 1; RANGE: lo, hi; ONE_OF: 1 or more; MASK_EQ: mask, value
    std::vector<Operand> operands;

    bool operator==(const Comparison&) const = default;
};

struct FieldTest
{
    Field field = Field::X;
    Comparison comparison;
    bool operator==(const FieldTest&) const = default;
};

struct PlaybackTest
{
    PlaybackField field = PlaybackField::WORD;
    Comparison comparison;
    bool operator==(const PlaybackTest&) const = default;
};

struct MemoryTest
{
    std::string name;
    Comparison comparison;
    bool operator==(const MemoryTest&) const = default;
};

enum class Quantifier : uint8_t { ALL, ANY, NONE };

// A test. ALL (a YAML list, or all: [...]), ANY and NOT combine others; the rest test one
// subject. A body test (the test of each body of ENTITIES / BODIES) is FIELDS, or ALL / ANY /
// NOT of body tests.
struct Test
{
    enum class Kind : uint8_t
    {
        ALL, ANY, NOT,
        PLAYER,   // player: {field: comparison, ...} (all hold)
        SELF,     // self: the waiting entity's fields
        ENTITY,   // entity: {slot: k, field: comparison, ...}
        ENTITIES, // entities: {[slots: [k...]], all / any / none: body test}: without slots, every
                  // room entity in room order
        BODIES,   // bodies: {all / any / none: body test}: the player, then every entity
        FIELDS,   // a body test's field map
        FLAGS,    // flags: {set: [ids], clear: [ids]}
        ITEM,     // item: {id: n, carried: bool} or {id: n, count: comparison}
        PLAYBACK, // playback: {word / input / timer: comparison}
        MEMORY,   // memory: {name: comparison}
        // A room action's alone (Context::ROOM_ACTION):
        FLAG_NUMBER, // flag_number: {low: id, bits: n, value: comparison}: the number the flags low ..
                     // low + n - 1 make, low the least significant bit
        PAD          // pad: {port: n, state: s}: the controller's state byte (g_Controller2State for
                     // port 2) is s
    };
    Kind kind = Kind::ALL;
    std::vector<Test> children;                   // ALL ANY (1 or more), NOT (1); ENTITIES BODIES: the body test (1)
    std::vector<FieldTest> fields;                // PLAYER SELF ENTITY FIELDS
    int64_t slot = 0;                             // ENTITY
    std::optional<std::vector<int64_t>> slots;    // ENTITIES
    Quantifier quantifier = Quantifier::ALL;      // ENTITIES BODIES
    std::vector<int64_t> set;                     // FLAGS
    std::vector<int64_t> clear;                   // FLAGS
    int64_t item = 0;                             // ITEM
    std::optional<bool> carried;                  // ITEM: one of carried and count
    std::optional<Comparison> count;              // ITEM (an item never carried counts 0)
    std::vector<PlaybackTest> playback;           // PLAYBACK
    std::vector<MemoryTest> memory;               // MEMORY
    int64_t low = 0;                              // FLAG_NUMBER: the least significant flag
    int64_t bits = 0;                             // FLAG_NUMBER: how many flags (1-16)
    std::optional<Comparison> value;              // FLAG_NUMBER
    int64_t port = 0;                             // PAD: the controller (2: the reader refuses 1)
    int64_t state = 0;                            // PAD: its state byte (the buttons held)

    bool operator==(const Test&) const = default;
};

// A room action's retype (retype: {slots, type, graphic, palette, height, rotation_and_size}): each
// slot's SpriteType (Dialogue's low byte), SpriteGraphic, palette select (TileSource bits 5-6),
// Height and RotationAndSize, as the code writes them raw
struct Retype
{
    int64_t type = 0;              // 0-255
    int64_t graphic = 0;           // 0-255
    int64_t palette = 0;           // 0-3
    int64_t height = 0;            // 0-255
    int64_t rotation_and_size = 0; // 0-255

    bool operator==(const Retype&) const = default;
};

// What a met case does, in order (each sees the writes before it)
struct Action
{
    enum class Kind : uint8_t
    {
        SOUND,      // sound: n (trap #0: a sound effect or music)
        SET_FLAG,   // set_flag: id
        CLEAR_FLAG, // clear_flag: id
        SET,        // set: {self / player / entity / entities / memory / playback: {field: value}}
        HIDE,       // hide: [slots] (HideSprite)
        IF,         // if: test, then: [...], else: [...]
        // A room action's alone (Context::ROOM_ACTION):
        END_LIST,   // end_list: slot (its X:Y word $FFFF: every sprite walk stops there)
        RETYPE      // retype: {slots: [...], type, graphic, palette, height, rotation_and_size}
    };
    enum class Target : uint8_t { SELF, PLAYER, ENTITY, ENTITIES, MEMORY, PLAYBACK };
    Kind kind = Kind::SOUND;
    int64_t value = 0;                            // SOUND, SET_FLAG, CLEAR_FLAG; END_LIST: the slot
    Target target = Target::SELF;                 // SET
    int64_t slot = 0;                             // SET ENTITY
    std::vector<int64_t> slots;                   // SET ENTITIES (in order), HIDE, RETYPE
    // SET SELF / PLAYER / ENTITY / ENTITIES: the fields written, in the YAML's order (a room action
    // applies them in the Field order), and their values: a BOOL 0/1, a FACING 0-3, a PARKED value
    // (PARKED_X), a CELL, a number
    std::vector<std::pair<Field, Operand>> fields;
    std::vector<std::pair<std::string, Operand>> memory; // SET MEMORY: name, value (number, cell or reference)
    std::vector<std::pair<PlaybackField, int64_t>> playback; // SET PLAYBACK (a room action's)
    Retype retype;                                // RETYPE
    std::vector<Test> test;                       // IF: one
    std::vector<Action> then;                     // IF
    std::vector<Action> otherwise;                // IF (else)

    bool operator==(const Action&) const = default;
};

// A value a condition keeps between its tests
struct MemoryDeclaration
{
    enum class Type : uint8_t { CELL, U8, U16, BOOL };
    // SESSION: kept from the game's start (or a load) to its end, through room changes, not saved;
    // ROOM: back to initial on each room load
    enum class Scope : uint8_t { SESSION, ROOM };
    std::string name;
    Type type = Type::U16;
    Operand initial;            // a number, or a cell for CELL
    Scope scope = Scope::SESSION;

    bool operator==(const MemoryDeclaration&) const = default;
};

struct Case
{
    Test when;
    std::vector<Action> actions; // do
    bool met = true;             // result: met / not_met

    bool operator==(const Case&) const = default;
};

struct Condition
{
    int index = 0;
    std::string name;
    std::vector<MemoryDeclaration> memory;
    std::vector<Case> cases;
    bool otherwise_met = false;
    // An engine-only condition written in Lua (Lua: | ...): the source text (ending in one new
    // line). Such a condition has no cases and no memory. Reserved: the engine runs none yet, and
    // the game's code can't hold one, so ROM write-back refuses it.
    std::optional<std::string> lua;

    bool operator==(const Condition&) const = default;
};

using ConditionMap = std::map<int, Condition>;

// Names for the comments the YAML carries (never read): a flag's, an item's and a sound's. Each
// may be empty; Default() takes flags and sounds from Labels (C_FLAGS, C_SOUNDS).
struct Names
{
    std::function<std::optional<std::string>(int64_t)> flag;
    std::function<std::optional<std::string>(int64_t)> item;
    std::function<std::optional<std::string>(int64_t)> sound;
    std::function<std::optional<std::string>(int64_t)> sprite; // a retype's graphic (room actions)
    static Names Default();
};

// A condition's file name, without .yaml: "Condition%03d" (Condition000 .. Condition255)
std::string GetFileName(int id);
// A valid Name: [A-Za-z_][A-Za-z0-9_]{0,63}
bool IsValidName(const std::string& name);
// The default Name of condition id: its trigger_action label (Labels::C_TRIGGER) if that is a
// valid name, else GetFileName(id)
std::string GetDefaultName(int id);

// Reads one condition file strictly: refuses, naming where (e.g. the file), the line and the key
// path, unknown, repeated or missing keys, wrong types, empty lists, values outside their field's
// range, lo > hi, references to undeclared memory or to fields their subject lacks, writes to
// fields that can't be written, an Index outside 0-255, an invalid Name, and more or fewer than
// one YAML document. Throws std::runtime_error.
Condition FromYaml(const std::string& yaml, const std::string& where = "");
// The canonical text (field order, hex style and name comments as docs/assets_format.md gives).
// Writes the Test (+ Then) shorthand when the condition is one met case with Otherwise not met.
// Throws std::runtime_error if the condition is invalid (Check).
std::string ToYaml(const Condition& condition, const Names& names = Names::Default());
// Refuses (throws std::runtime_error) what FromYaml refuses, for a condition made in code
void Check(const Condition& condition, const std::string& where = "");

// The normal form, which ROM write-back matches against the code's templates: nested ALLs
// flattened, single-item ALL / ANY replaced by the item, each ALL's player, self, flags and
// playback tests merged into its first of each (and entity tests of one slot), a field's {min}
// and {max} merged into a range, ranges of one value as that value, one_of of one value as that
// value, fields in their canonical order (the Field order), flag lists sorted without repeats.
// Changes no meaning.
Condition Normalise(const Condition& condition);

// What the game state bounds: Validate refuses a condition naming a flag or item past them
struct Limits
{
    int64_t flag_count = MAX_FLAG + 1;
    int64_t item_count = MAX_ITEM + 1;
};
void Validate(const Condition& condition, const Limits& limits, const std::string& where = "");

// The index (conditions.yaml): { conditions: [Condition000, Condition001, ...] }, by id
std::string IndexToYaml(const ConditionMap& conditions);
// The ids the index lists, refusing names that aren't GetFileName(id), repeats and an id order
// that isn't ascending
std::vector<int> IndexFromYaml(const std::string& yaml, const std::string& where = "");

// The index's file name and the folder of the files in an archive
constexpr const char* INDEX_FILE = "conditions.yaml";
// The whole set as files: conditions.yaml and Condition<NNN>.yaml, by file name
std::map<std::string, std::string> AllToYaml(const ConditionMap& conditions, const Names& names = Names::Default());
// Reads the index and each file it lists (read gives a file's text, or nullopt if there is none);
// where_prefix names their folder in messages. Throws as FromYaml, and if a file is missing, its
// Index isn't its file's, or two Names repeat.
ConditionMap AllFromYaml(const std::string& index_yaml,
    const std::function<std::optional<std::string>(const std::string& file)>& read,
    const std::string& where_prefix = "");

} // namespace Conditions
} // namespace Landstalker

#endif // _CONDITIONS_H_
