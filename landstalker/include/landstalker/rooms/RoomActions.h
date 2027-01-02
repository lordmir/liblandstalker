#ifndef _ROOM_ACTIONS_H_
#define _ROOM_ACTIONS_H_

#include <landstalker/behaviours/Conditions.h>

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace Landstalker {

// The room actions, as data: DoCustomRoomActions (code/maps/customroomactions1.asm and
// customroomactions2.asm), the chain of guarded branches CheckFlags (loadroomsprites.asm) runs as
// each room's entities spawn, after InitialiseSprites and before the flag tables. One ordered file,
// rooms/room_actions.yaml (docs/assets_format.md):
//
//   room_actions:
//     - original_room: Room630  # Mercator/Center/630 ...
//       continue: true
//       do:
//         - clear_flag: 0x14B  # MERCATOR_CASINO_ADMITTED
//     - room: Room601  # Gumi/601 ...
//       if: {flags: {clear: [0x012]}}  # MASSAN_FARA_KIDNAPPED
//       then:
//         - end_list: 2
//     - tree_warp_clearing: {music: 0x1D, flag: 0x127, scan: 15}
//
// The entries run in order. An entry whose key doesn't match goes on to the next; one whose key
// matches runs its body and ends the chain, whether or not its tests held, unless it continues.
// The tests and actions are the WaitForCondition conditions' vocabulary (Conditions.h), in
// Conditions::Context::ROOM_ACTION. RoomActionCode.h reads them from a ROM's or a disassembly's code
// and writes them back.
namespace RoomActions {

// The tree-warp clearing (customroomactions1.asm _Next23, customroomactions2.asm
// ContinueTreeWarpCheck): if g_BGM (the previous room's track, as the room loads) is music, the
// room isn't a big-tree room (has_warp_tree) and flag is set, every hostile, not invincible entity
// of slots 0 to scan - 1, up to the end of the list, is hidden; the chain goes on only after a
// full walk
struct TreeWarp
{
    int64_t music = 0;
    int64_t flag = 0;
    int64_t scan = 0;

    bool operator==(const TreeWarp&) const = default;
};

// Code that a ROM or a disassembly holds where an entry's is, which this library can't read as one:
// kept as it is, so that it is written back unchanged. The engine refuses an archive holding one.
struct Raw
{
    std::optional<std::vector<uint8_t>> bytes; // A ROM's: the body's bytes (branches into the chain:
                                               // only for the place it was read from)
    std::optional<std::string> text;           // A disassembly's: the body's lines, verbatim
    std::string reason;                        // Why it isn't read: the nearest shape's first
                                               // differing instruction

    bool operator==(const Raw&) const = default;
};

struct Entry
{
    enum class Key : uint8_t
    {
        ROOM,               // room: g_CurrentRoom, the room loaded (its story variant)
        ORIGINAL_ROOM,      // original_room: g_OriginalRoom, the room asked for
        TREE_WARP_CLEARING, // tree_warp_clearing: {music, flag, scan}
        NONE                // a raw entry alone: the rest of a chain whose guard isn't known
    };
    Key key = Key::ROOM;
    int64_t room = 0;                          // ROOM, ORIGINAL_ROOM
    bool continues = false;                    // continue: true (ROOM, ORIGINAL_ROOM)
    std::vector<Conditions::Action> body;      // do (if / then / else at the entry's top level is one IF)
    TreeWarp tree_warp;                        // TREE_WARP_CLEARING
    // An engine-only body written in Lua (lua: |): the source text (ending in one new line). The
    // game's code can't hold one: ROM and disassembly write-back refuse it.
    std::optional<std::string> lua;
    std::optional<Raw> raw;                    // raw: in place of a body

    bool operator==(const Entry&) const = default;
};

using RoomActionList = std::vector<Entry>;

// The rooms by name (the archive's RoomNNN names: rooms/rooms.yaml), and each one's display name
// for the comments the YAML carries (never read)
struct RoomNames
{
    std::function<std::optional<std::string>(int64_t)> name;
    std::function<std::optional<int64_t>(const std::string&)> index;
    std::function<std::optional<std::string>(int64_t)> display;
    // Room%03d, for rooms 0 to count - 1
    static RoomNames Numbered(int64_t count = 0x10000);
};

struct Names
{
    RoomNames rooms;
    Conditions::Names conditions;                                   // flags, sprites
    std::function<std::optional<std::string>(int64_t)> music;       // the tree-warp's track
    // conditions: Conditions::Names::Default(); music: the sounds' labels; rooms.display, if not set: the rooms' labels
    static Names Default(const RoomNames& rooms);
};

// The file in an archive
constexpr const char* ARCHIVE_FILE = "rooms/room_actions.yaml";
// The most entries a file may hold
constexpr std::size_t MAX_ENTRIES = 0x400;

// Reads the file strictly: refuses, naming where, the line and the key path, unknown, repeated or
// missing keys, an entry with no key or more than one, a room rooms doesn't name, an entry with
// more than one body (do, if, lua, raw) or none, continue on a tree-warp or raw entry, and every
// test and action the condition vocabulary refuses in a room action (Conditions::Context::
// ROOM_ACTION). Throws std::runtime_error.
RoomActionList FromYaml(const std::string& yaml, const RoomNames& rooms, const std::string& where = ARCHIVE_FILE);
// The canonical text, with comments (room display names, flag names). Throws std::runtime_error if
// the list is invalid (Check).
std::string ToYaml(const RoomActionList& list, const Names& names);
// Refuses (throws) what FromYaml refuses, for a list made in code
void Check(const RoomActionList& list, const RoomNames& rooms, const std::string& where = ARCHIVE_FILE);
// The normal form: each if's test as Conditions::Normalise has it, each set's fields in the Field
// order (the order they apply in). An entry whose body is do: [one if] and if/then/else at the top
// level are one form already. Changes no meaning.
RoomActionList Normalise(const RoomActionList& list);

struct Limits
{
    int64_t flag_count = Conditions::MAX_FLAG + 1;
    int64_t room_count = 0x10000;
};
// Refuses flags and rooms past limits
void Validate(const RoomActionList& list, const Limits& limits, const std::string& where = ARCHIVE_FILE);

// The rooms each entry keys, renumbered: mapping gives a room's new index, or nullopt for a room
// deleted (its entries are removed)
RoomActionList RemapRooms(const RoomActionList& list, const std::function<std::optional<int64_t>(int64_t)>& mapping);

// An entry, for messages: "entry 3 (room Room183)", "entry 24 (tree_warp_clearing)"
std::string Describe(const RoomActionList& list, std::size_t index, const RoomNames& rooms);

} // namespace RoomActions
} // namespace Landstalker

#endif // _ROOM_ACTIONS_H_
