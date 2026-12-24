#ifndef _VIEW_MASKS_H_
#define _VIEW_MASKS_H_

#include <landstalker/rooms/RoomActions.h>

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace Landstalker {

class RoomData;

// The view masks: per room, rectangles of its map's blocks that an engine drawing more of the room
// than the game's 320x224 screen doesn't draw. Rooms keep the sources of their tile swaps
// ("stashes": a door's other state, a broken wall, a bridge) in parts of the map the game's camera,
// which follows the player, never shows; a wider view would show them. Not the game's data: the
// game has no such list, as it never needs one. One file, rooms/view_masks.yaml
// (docs/assets_format.md):
//
//   Room001:  # Massan/001 ...
//     - {x: 50, y: 11, width: 7, height: 6, layer: both}
//   Room143:
//     - {x: 47, y: 16, width: 12, height: 13, layer: foreground}
//
// A rectangle is of map cells, in the room map's cell space (the space its tile swaps' map
// rectangles use: the map's left and top included), over the foreground layer's blocks, the
// background layer's or both. Drawing only: nothing else reads it.
namespace ViewMasks {

enum class Layer : uint8_t
{
    FOREGROUND,
    BACKGROUND,
    BOTH
};

struct Rect
{
    int64_t x = 0;
    int64_t y = 0;
    int64_t width = 1;
    int64_t height = 1;
    Layer layer = Layer::BOTH;

    bool operator==(const Rect&) const = default;
};

// By room index; each room's rectangles in order (they may overlap)
using ViewMaskList = std::map<int64_t, std::vector<Rect>>;

// The file in an archive
constexpr const char* ARCHIVE_FILE = "rooms/view_masks.yaml";
// A rectangle's cells: x and y 0 to MAX_CELL, the last cell (x + width - 1) too; width and height 1
// up (a map's cells are bytes: Tilemap3D's left and top plus its width and height)
constexpr int64_t MAX_CELL = 0x1FF;
// The most rectangles a room may have
constexpr std::size_t MAX_RECTS = 0x100;

// Reads the file strictly: a map of room names (rooms' names: rooms/rooms.yaml) to non-empty lists
// of {x, y, width, height, layer}, every key required, and refuses, naming where and the line, a
// room rooms doesn't name or named twice, unknown or missing keys, a value out of range, a layer
// other than foreground, background or both. An empty file, or {}, is an empty list. Throws
// std::runtime_error.
ViewMaskList FromYaml(const std::string& yaml, const RoomActions::RoomNames& rooms, const std::string& where = ARCHIVE_FILE);
// The canonical text, with a header saying what it is and each room's display name as a comment
// (rooms.display, if set). Throws std::runtime_error if the list is invalid (Check).
std::string ToYaml(const ViewMaskList& list, const RoomActions::RoomNames& rooms);
// Refuses (throws) what FromYaml refuses, for a list made in code
void Check(const ViewMaskList& list, const RoomActions::RoomNames& rooms, const std::string& where = ARCHIVE_FILE);

// The list for the game's own rooms, which this library keeps (the game holds none): the same for
// every release, the rooms numbered as the game numbers them. Made, for the game's tile swaps, from
// what each release's camera can show, and checked against it (the engine's view_masks_check).
const ViewMaskList& GameList();
// GameList for this game: each room of it that rd holds, that has tile swaps and whose map holds all
// of its rectangles (Room698's stash is only in the releases whose Map001 has it: the Japanese
// release and the beta have neither the swap nor the rows). Rooms that differ from the game's
// (a hack's) can have rectangles that hide the wrong blocks: its archive's file is the one to edit.
ViewMaskList ForGame(const RoomData& rd);
// The same for any list: its rooms that rd holds, that have tile swaps and whose map holds all of
// their rectangles
ViewMaskList ForGame(const RoomData& rd, const ViewMaskList& list);

} // namespace ViewMasks
} // namespace Landstalker

#endif // _VIEW_MASKS_H_
