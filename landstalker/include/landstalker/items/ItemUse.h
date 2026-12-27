#ifndef _ITEM_USE_H_
#define _ITEM_USE_H_

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace Landstalker {

// Item use, as data: what each item does when the player uses it from the inventory menu (the
// game's UseItem and RunItemPostUse, code/items/itemdispatch.asm, itemuse1.asm, itemuse2.asm,
// itempostuse.asm, and the two jump tables in code/pointertables/items). One file per item with a
// handler, items/use/Item<NNN>.yaml, and one module file, items/item_use.yaml
// (docs/assets_format.md):
//
//   # items/use/Item018.yaml
//   Index: 18
//   Name: DetoxGrass
//   Pre:
//     Do:
//       - require: {player: {status: {any_bits: 0x01}}}
//       - consume
//       - set: {status: {poison: false}}
//       - sound: 0x5A
//       - succeed
//
// Pre is the pre-use handler (PreUseItemTable's entry), run with the menu still shown; Post the
// post-use handler (PostUseItemTable's $80|id entry), run after the menu has closed and the room
// reloaded, only if Pre left through "succeed: post". Each is Do (steps), Lua (engine-only), or Raw
// (code this library can't read, kept to be written back; the engine refuses it). ItemUseCode.h
// reads the files from a release's code and writes them back.
namespace ItemUse {

constexpr const char* FOLDER = "items/use";
constexpr const char* MODULE_FILE = "items/item_use.yaml";
// The highest item id a handler may have: the tables' bytes keep bit 7 for the post-use pass
// ($80|id), and $FF ends them
constexpr int64_t MAX_INDEX = 0x7E;
constexpr int64_t MAX_FLAG = 0x1FFF;
constexpr int64_t MAX_SOUND = 0xFF;
constexpr int64_t MAX_STRING = 0xFFFF;
constexpr int64_t MAX_ROOM = 0xFFFF;

// Where a step is: a Pre (the menu shown: no room loads, fades or dialogue) or a Post (the room
// reloaded: no exits, consume or menu messages)
enum class Context : uint8_t { PRE, POST };

// The player's values a test reads: Player_X and Player_Y (cells), Player_FloorHeight,
// g_PlayerStatus and Player_GroundType & $3F
enum class PlayerField : uint8_t { X, Y, FLOOR, STATUS, GROUND_TYPE };

// The ailments of g_PlayerStatus, by bit (status.inc): poison 0, confusion 1, paralysis 2, curse 3,
// no_heal 4
constexpr const char* STATUS_NAMES[5] = { "poison", "confusion", "paralysis", "curse", "no_heal" };
std::optional<int> FindStatus(const std::string& name);

// How a value is compared. YAML: v (EQ), [lo, hi] (RANGE, inclusive), {min: n}, {max: n},
// {one_of: [...]}, {any_bits: m}, {mask: m, eq: v} (MASK_EQ)
struct Comparison
{
    enum class Op : uint8_t { EQ, RANGE, MIN, MAX, ONE_OF, ANY_BITS, MASK_EQ };
    Op op = Op::EQ;
    std::vector<int64_t> values; // EQ MIN MAX ANY_BITS: 1; RANGE: lo, hi; ONE_OF: 1 or more; MASK_EQ: mask, value

    bool operator==(const Comparison&) const = default;
    bool Holds(int64_t v) const;
};

struct Test
{
    enum class Kind : uint8_t
    {
        ALL,                 // a list: all hold, tested in order
        ANY,                 // any: [...]
        NOT,                 // not: test
        FLAGS,               // flags: {set: [...], clear: [...]}
        PLAYER,              // player: {x, y, floor, status, ground_type: comparison}
        ROOM,                // room: RoomNNN (g_CurrentRoom)
        LOCAL,               // {local: name, <comparison>}: a let's value
        ANY_HOSTILE_ENEMIES, // any_hostile_enemies (AnyHostileEnemies)
        LOCKED_DOOR,         // locked_door: unlockable (CheckUnlockDoor)
        LANTERN_UNLIT,       // lantern: unlit (CheckIfRoomIsLit: the room has a lantern flag, clear)
        LIFE_STOCK_NEARBY,   // life_stock_nearby (CheckForLifestock: chimes when it finds one)
    };
    Kind kind = Kind::ALL;
    std::vector<Test> children;                                // ALL ANY (1 or more), NOT (1)
    std::vector<int64_t> set, clear;                           // FLAGS
    std::vector<std::pair<PlayerField, Comparison>> player;    // PLAYER, in the YAML's order
    int64_t room = 0;                                          // ROOM
    std::string local;                                         // LOCAL
    Comparison comparison;                                     // LOCAL

    bool operator==(const Test&) const = default;
};

// A value a step reads
struct Value
{
    enum class Kind : uint8_t
    {
        NUMBER,          // n
        RANDOM,          // {random: n}: GenerateRandomNumber(n), 0 to n - 1
        PLAYER_POSITION, // {player: position}: X, Y, SubX, SubY as one long
        LOCAL,           // {local: name}
        TABLE,           // {table: name, index: {local: name, plus: k}}: the pass's Data byte
        MAX_HEALTH,      // {max_health: {shift: k}, at_least: m}: MaxHealth >> k, at least m
    };
    Kind kind = Kind::NUMBER;
    int64_t number = 0;   // NUMBER; RANDOM: n; MAX_HEALTH: the shift
    int64_t plus = 0;     // TABLE
    int64_t at_least = 0; // MAX_HEALTH
    std::string name;     // LOCAL; TABLE: the table
    std::string index;    // TABLE: the local indexing it

    bool operator==(const Value&) const = default;
    static Value Number(int64_t n) { Value v; v.number = n; return v; }
};

// One write of a set: step
struct Assignment
{
    enum class Target : uint8_t
    {
        GOLDEN_STATUE_TIMER,   // golden_statue_timer: n (g_GoldenStatueTimer)
        STATUS,                // status: {ailment: false} (ClearPlayerStatus); value: the bit
        ROOM,                  // room: RoomNNN (g_CurrentRoom only)
        PLAYER_CELL,           // player: {cell: [x, y]} (the X:Y word)
        PLAYER_POSITION,       // player: {position: {local: name}} (the X:Y:SubX:SubY long)
        PLAYER_NO_DRAW,        // player: {no_draw: bool} (IF_NO_DRAW)
        PLAYER_HEALTH,         // player: {health: n} (a direct write)
        PLAYER_GROUND_HEIGHT,  // player: {ground_height: from_heightmap}
    };
    Target target = Target::GOLDEN_STATUE_TIMER;
    int64_t bit = 0;           // STATUS
    Value value;               // the number (a cell: x in number, y in plus), or the local
    int64_t y = 0;             // PLAYER_CELL

    bool operator==(const Assignment&) const = default;
};

// The Pawn Ticket's drain (_ptDrain): while the health is at least step, take step (leaving floor
// if that reaches 0), add gold, sound, wait frames
struct Drain
{
    int64_t step = 0x100;
    int64_t gold = 10;
    int64_t floor = 0xFF;
    int64_t sound = 0x69;
    int64_t wait = 11;

    bool operator==(const Drain&) const = default;
};

struct Step
{
    enum class Kind : uint8_t
    {
        SUCCEED,            // succeed (ReturnSuccess)
        SUCCEED_POST,       // succeed: post (ReturnSuccessAndEnablePostUse)
        FAIL,               // fail (ReturnFailure: NothingHappened, then the pass ends)
        REQUIRE,            // require: test (if it doesn't hold: fail)
        IF,                 // if: test, then: [...], else: [...]
        LET,                // let: {name: value}
        CALL,               // call: {helper: name}
        WAIT,               // wait: n (frames)
        SOUND,              // sound: n
        SET_FLAG,           // set_flag: id
        CLEAR_FLAG,         // clear_flag: id
        CONSUME,            // consume (ConsumeItem)
        MESSAGE,            // message: string (PrintString into the menu's textbox)
        SET_ITEM,           // set_item: {item: value, count: n} (SetItemQuantity)
        INFLICT,            // inflict: ailment | {local: name, mask: m} (AddStatusEffect)
        LIGHT_ROOM,         // light_room (sets the flag lantern: unlit found)
        QUEUE_GAIA_ATTACK,  // queue_gaia_attack
        SET,                // set: {...}
        HEALTH_ADD,         // health: {add: value} (AddHealth)
        UNLOCK_DOOR,        // unlock_door: sprite | {tileswap: player.ground_type-N}
        DRAIN,              // drain_health_for_gold: {...}
        TILE_SWAP,          // tile_swap: n
        FADE_OUT,           // fade: {out: dark}
        LOAD_ROOM,          // load_room: {display: fade_in, bell: bool}
        RESTART_BGM,        // restart_bgm
        DIALOGUE,           // dialogue: id
    };
    Kind kind = Kind::SUCCEED;
    int64_t value = 0;                  // WAIT SOUND SET_FLAG CLEAR_FLAG MESSAGE TILE_SWAP DIALOGUE; SET_ITEM: the count;
                                        // INFLICT: the mask (with a local) or the ailment's bit; UNLOCK_DOOR: 0 sprite,
                                        // else the tile swap's base; LOAD_ROOM: bell (0/1)
    std::vector<Test> test;             // REQUIRE IF: one
    std::vector<Step> then, otherwise;  // IF
    std::string name;                   // LET CALL; INFLICT: the local (empty: value is the ailment's bit)
    Value operand;                      // LET HEALTH_ADD; SET_ITEM: the item
    std::vector<Assignment> set;        // SET, in the YAML's order
    Drain drain;                        // DRAIN

    bool operator==(const Step&) const = default;
};

// Code the library can't read as steps: a ROM's bytes or a disassembly's text, kept to be written
// back where it was read. The engine refuses it.
struct Raw
{
    std::optional<std::vector<uint8_t>> bytes;
    std::optional<std::string> text;
    std::string reason;

    bool operator==(const Raw&) const = default;
};

struct Pass
{
    std::vector<Step> steps;                         // Do
    std::map<std::string, std::vector<uint8_t>> data; // Data: bytes the steps index (TABLE)
    std::optional<std::string> lua;                  // Lua: engine-only
    std::optional<Raw> raw;                          // Raw

    bool operator==(const Pass&) const = default;
};

struct Entry
{
    int64_t index = 0;
    std::string name;
    std::optional<Pass> pre;
    std::optional<Pass> post;

    bool operator==(const Entry&) const = default;
};

using EntryMap = std::map<int64_t, Entry>;

// The module's extra texts of ItemMenuSelect: after an item's use string, for these items, this
// string, or (with ExploredPercent) the explored percentage's
struct ExploredPercent
{
    int64_t string = 0x19;
    int64_t flags = 643;   // the room-visited bits counted
    int64_t start = 3;     // the count starts at
    int64_t scale = 100;
    int64_t divisor = 642;
    int64_t cap = 100;

    bool operator==(const ExploredPercent&) const = default;
    // The percentage for count bits set
    int64_t Percent(int64_t count) const;
};

struct MenuText
{
    int64_t item = 0;
    int64_t string = 0;                    // without ExploredPercent
    std::optional<ExploredPercent> explored;

    bool operator==(const MenuText&) const = default;
};

// A shared routine of the module, by name: where it sits (File, After) and its steps
struct Helper
{
    std::string file;   // itemuse1 / itemuse2 / itempostuse
    std::string after;  // the handler block it follows (ItemNNN)
    std::vector<Step> steps;

    bool operator==(const Helper&) const = default;
};

// A shared test whose code lives in the module (lantern, life_stock_nearby)
struct SharedTest
{
    std::string file;
    std::string after;
    std::map<std::string, int64_t> values; // life_stock_nearby: Item, Slots, Sound

    bool operator==(const SharedTest&) const = default;
};

// Code no table reaches (_orphanDogForm): never run, kept where it is by both write-backs; the
// archive holds its place and its size in bytes
struct Unreachable
{
    std::string file;
    std::string after;
    int64_t size = 0;

    bool operator==(const Unreachable&) const = default;
};

struct Module
{
    int64_t nothing_happened = 0x16;
    std::vector<MenuText> menu_text;
    std::map<std::string, Helper> helpers;
    std::map<std::string, SharedTest> tests;
    std::vector<Unreachable> unreachable;
    // The tables' order when a source's isn't ascending (pre, post: item ids); empty: ascending
    std::vector<int64_t> order_pre, order_post;

    bool operator==(const Module&) const = default;
};

struct ItemUseData
{
    Module module;
    EntryMap entries;

    bool operator==(const ItemUseData&) const = default;
};

// The rooms by name (the archive's RoomNNN names)
struct RoomNames
{
    std::function<std::optional<std::string>(int64_t)> name;
    std::function<std::optional<int64_t>(const std::string&)> index;
    // Room%03d for rooms 0 to count - 1
    static RoomNames Numbered(int64_t count = 0x10000);
};

// Names for the comments the YAML carries (never read)
struct Names
{
    RoomNames rooms;
    std::function<std::optional<std::string>(int64_t)> flag;
    std::function<std::optional<std::string>(int64_t)> sound;
    std::function<std::optional<std::string>(int64_t)> item;
    static Names Default(const RoomNames& rooms);
};

// An item file's name (without the folder): "Item%03d.yaml"
std::string GetFileName(int64_t index);

// Reads an item file strictly: unknown, repeated or missing keys, wrong types, values out of range,
// an Index outside 0-$7E, a pass with no body or more than one, steps the pass's context refuses
// (Check), and a Post no "succeed: post" of the Pre reaches. Throws std::runtime_error naming
// where, the line and the key path.
Entry FromYaml(const std::string& yaml, const RoomNames& rooms, const std::string& where = "");
// The canonical text. Throws if the entry is invalid (Check).
std::string ToYaml(const Entry& entry, const Names& names);
// One pass alone, as ItemUseCode's templates hold it: the keys under Pre or Post (Do and Data, Lua
// or Raw). PassFromYaml checks it in context (a Pre must end in an exit on every path).
Pass PassFromYaml(const std::string& yaml, Context context, const RoomNames& rooms, const std::string& where = "");
std::string PassToYaml(const Pass& pass, const Names& names);
// The normal form of one pass (Normalise's)
Pass NormalisePass(const Pass& pass);

Module ModuleFromYaml(const std::string& yaml, const RoomNames& rooms, const std::string& where = MODULE_FILE);
std::string ModuleToYaml(const Module& module, const Names& names);

// Refuses (throws) what FromYaml refuses, for an entry made in code: steps outside their context
// (Pre: load_room, fade, dialogue, restart_bgm, unlock_door's tile swap ...; Post: the exits,
// consume, message), a Pre path that doesn't end in an exit, a local used before its let, a
// "consume" after "succeed: post" on its path, light_room not straight after lantern: unlit's
// require, a call of a helper module doesn't have (when module is given), a Post with no Pre
// reaching "succeed: post"
void Check(const Entry& entry, const std::string& where = "", const Module* module = nullptr);
// The steps of a pass in context (for helpers: the Pre's rules but no exit needed)
void CheckSteps(const std::vector<Step>& steps, Context context, bool needs_exit, const std::string& where,
    const std::map<std::string, std::vector<uint8_t>>& data = {});

// The normal form: test lists flattened, ranges of one value as the value. Never reorders a test
// list (each test keeps its place: life_stock_nearby chimes, lantern: unlit sets up light_room)
Entry Normalise(const Entry& entry);

struct Limits
{
    int64_t flag_count = MAX_FLAG + 1;
    int64_t item_count = 0x40;
    int64_t room_count = 0x10000;
};
void Validate(const Entry& entry, const Limits& limits, const std::string& where = "");

// The rooms the steps name, renumbered (nullopt: the room is gone, refused)
Entry RemapRooms(const Entry& entry, const std::function<std::optional<int64_t>(int64_t)>& mapping);

// Whether a pass's steps can reach "succeed: post"
bool ArmsPost(const std::vector<Step>& steps);
// Whether some path of the steps (helpers not followed) runs consume
bool Consumes(const std::vector<Step>& steps);

// The whole set as files, by archive path (items/use/ItemNNN.yaml, items/item_use.yaml), and back
std::map<std::string, std::string> AllToYaml(const ItemUseData& data, const Names& names);
// files: archive path -> text, every file under items/ (others are refused); the module file is
// required
ItemUseData AllFromYaml(const std::map<std::string, std::string>& files, const RoomNames& rooms, const std::string& where_prefix = "");

} // namespace ItemUse
} // namespace Landstalker

#endif // _ITEM_USE_H_
