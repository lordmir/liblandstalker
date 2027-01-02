#ifndef _ROOM_DATA_H_
#define _ROOM_DATA_H_

#include <array>
#include <map>
#include <optional>
#include <string>
#include <vector>
#include <memory>

#include <landstalker/main/DataManager.h>
#include <landstalker/main/DataTypes.h>
#include <landstalker/rooms/Room.h>
#include <landstalker/rooms/WarpList.h>
#include <landstalker/rooms/Chests.h>
#include <landstalker/3d_maps/Doors.h>
#include <landstalker/3d_maps/TileSwaps.h>
#include <landstalker/rooms/Flags.h>
#include <landstalker/rooms/Room.h>

namespace Landstalker {

class GameData;

class RoomData : public DataManager
{
public:
    enum class MiscPaletteType
    {
        LAVA,
        WARP,
        LANTERN
    };

    RoomData(const std::filesystem::path& asm_file);
    RoomData(const Rom& rom);

    virtual ~RoomData() {}

    void UseAssemblyPaths(const std::filesystem::path& source);
    virtual bool Save(const std::filesystem::path& dir);
    virtual bool Save();

	virtual bool HasBeenModified() const;
    virtual void RefreshPendingWrites(const Rom& rom);

    std::wstring GetTilesetDisplayName(uint8_t index) const;
    std::wstring GetAnimatedTilesetDisplayName(uint8_t tileset, uint8_t index) const;
    std::wstring GetRoomPaletteDisplayName(uint8_t index) const;
    std::wstring GetBlocksetDisplayName(uint8_t tileset, uint8_t pri, uint8_t sec) const;
    std::wstring GetRoomDisplayName(uint16_t room) const;
    std::wstring GetMapDisplayName(const std::string& map) const;

    std::vector<std::shared_ptr<TilesetEntry>> GetTilesets() const;
    std::vector<std::shared_ptr<AnimatedTilesetEntry>> GetAnimatedTilesets(const std::string& tileset) const;
    bool HasAnimatedTilesets(const std::string& tileset) const;
    std::shared_ptr<TilesetEntry> GetTileset(uint8_t index) const;
    std::shared_ptr<TilesetEntry> GetTileset(const std::string& name) const;
    std::map<std::string, std::shared_ptr<TilesetEntry>> GetAllTilesets() const;
    // Both return nullptr when there is no such animation, so they double as existence checks.
    std::shared_ptr<AnimatedTilesetEntry> GetAnimatedTileset(uint8_t tileset, uint8_t idx) const;
    std::shared_ptr<AnimatedTilesetEntry> GetAnimatedTileset(const std::string& name) const;
    std::map<std::string, std::shared_ptr<AnimatedTilesetEntry>> GetAllAnimatedTilesets() const;
    std::shared_ptr<TilesetEntry> GetIntroFont() const;

    // The tileset index is five bits wide. It is packed into the blockset primary key as
    // (primary << 5 | tileset) - see GetBlockset - and both of the pointer tables the game
    // indexes directly are sized to match: 32 tileset slots and 64 blockset primaries.
    // Slots past the last real tileset are padded with a dummy pointer on save.
    static constexpr std::size_t MAX_TILESETS = 32;
    // A tileset's graphics are DMAd into VRAM, which holds 2048 four-bit tiles in total.
    static constexpr std::size_t MAX_TILESET_TILES = 2048;
    // LoadAnimTiles fills two animation slots per room, so a third entry for the same
    // tileset would never be read - see code/maps/animtilesets.asm in the disassembly.
    static constexpr std::size_t MAX_ANIMS_PER_TILESET = 2;

    // Tileset, animated tileset and blockset names all become asm labels in one global
    // namespace, so a name is only usable if no asset of any of those kinds has it.
    static bool IsValidTilesetName(const std::string& name);
    bool IsAssetNameInUse(const std::string& name) const;
    // Appends a tileset in the next free slot, sized to tile_count blank tiles, together
    // with the primary and secondary blockset a room needs to be able to use it (see
    // GetBlocksetsForRoom). Returns nullptr if the name is unusable, the tile count is out
    // of range, or all MAX_TILESETS slots are taken.
    std::shared_ptr<TilesetEntry> AddTileset(const std::string& name, std::size_t tile_count);
    bool RenameTileset(const std::string& old_name, const std::string& new_name);
    // Exchanges the whole ecosystem of two tileset slots - the tileset graphics, its animated
    // tilesets, its blocksets and every display label - while leaving room references untouched.
    // A room keeps its tileset/pri/sec fields, so the two tilesets (with their blocksets) simply
    // swap places in every room that used them. This "move by content" is deliberately unlike
    // ReorderTileset, which renumbers references so no room changes; the asset managers use it so
    // moving a tileset is a self-contained edit that never rewrites room data.
    bool SwapTilesets(uint8_t a, uint8_t b);
    // What a DeleteTileset would destroy or refuse over. Rooms are the blocking count -
    // a room cannot be left pointing at a slot that no longer exists - while the
    // blocksets and animated tilesets belonging to the tileset are removed with it.
    struct TilesetReferences
    {
        std::size_t rooms = 0;
        std::size_t blocksets = 0;
        std::size_t animated_tilesets = 0;
        std::size_t Total() const;
    };
    TilesetReferences CountTilesetReferences(uint8_t index) const;
    bool IsTilesetUsedByRooms(uint8_t index) const;
    // Removes a tileset along with its blocksets and animated tilesets, pulling every
    // higher slot down by one and renumbering their references. Refuses while any room
    // still uses it, and refuses to remove the last remaining tileset. Not undoable.
    bool DeleteTileset(uint8_t index);

    // Adds an animation to a tileset. base is the VRAM address the frame is DMAd to and
    // frame_size_bytes the length of one frame, both as the game stores them; speed is the
    // delay in frames between steps. Returns nullptr if the tileset already has
    // MAX_ANIMS_PER_TILESET animations, or the name is unusable.
    std::shared_ptr<AnimatedTilesetEntry> AddAnimatedTileset(uint8_t tileset, const std::string& name,
        uint16_t base, uint16_t frame_size_bytes, uint8_t speed, uint8_t frames);
    bool RenameAnimatedTileset(const std::string& old_name, const std::string& new_name);
    bool DeleteAnimatedTileset(uint8_t tileset, uint8_t index);

    std::shared_ptr<PaletteEntry> GetRoomPalette(const std::string& name) const;
    std::shared_ptr<PaletteEntry> GetRoomPalette(uint8_t index) const;
    const std::vector<std::shared_ptr<PaletteEntry>>& GetRoomPalettes() const;

    // Room palettes are a flat list the game indexes by a room's room_palette byte, so at most
    // 256 fit. These edit the list the way the string editor edits strings.
    static constexpr std::size_t MAX_ROOM_PALETTES = 256;
    // Rooms drawn with this palette, so a delete can refuse and name them.
    bool IsRoomPaletteUsed(uint8_t index) const;
    std::vector<uint16_t> GetRoomsUsingRoomPalette(uint8_t index) const;
    // Appends a new blank room palette at the end. Nothing references the new slot yet, so this
    // is always safe. Returns its index, or nullopt if the list is full.
    std::optional<uint8_t> AddRoomPalette();
    // Removes a room palette and pulls the higher slots down, renumbering the room_palette of
    // every room that pointed above it. Refuses while any room draws the palette itself.
    bool DeleteRoomPalette(uint8_t index);
    // Exchanges the colours (and display labels) of two palettes in place, leaving every room's
    // room_palette byte alone: the two palettes swap places in the rooms that use them, matching
    // the content-swap the asset managers use.
    bool SwapRoomPalettes(uint8_t a, uint8_t b);
    std::vector<std::shared_ptr<PaletteEntry>> GetMiscPalette(const MiscPaletteType& type) const;
    std::map<std::string, std::shared_ptr<PaletteEntry>> GetAllPalettes() const;
    std::shared_ptr<PaletteEntry> GetDefaultTilesetPalette(const std::string& name) const;
    std::shared_ptr<PaletteEntry> GetDefaultTilesetPalette(uint8_t index) const;
    std::list<std::shared_ptr<PaletteEntry>> GetTilesetRecommendedPalettes(const std::string& name) const;
    std::list<std::shared_ptr<PaletteEntry>> GetTilesetRecommendedPalettes(uint8_t index) const;

    std::vector<std::shared_ptr<BlocksetEntry>> GetBlocksetList(const std::string& tileset) const;
    std::map<std::string, std::shared_ptr<BlocksetEntry>> GetAllBlocksets() const;
    std::shared_ptr<BlocksetEntry> GetBlockset(const std::string& name) const;
    std::shared_ptr<BlocksetEntry> GetBlockset(uint8_t pri, uint8_t sec) const;
    std::shared_ptr<BlocksetEntry> GetBlockset(uint8_t tileset, uint8_t pri, uint8_t sec) const;
    std::shared_ptr<BlocksetEntry> GetBlockset(const std::string& tileset, uint8_t pri, uint8_t sec) const;

    // Blocksets are grouped by (tileset, primary set). Within a group, entry 0 is the base
    // that every room in the group draws, and entries 1 upwards are the alternates a room
    // chooses between with its sec_blockset field - see GetBlocksetsForRoom, which
    // concatenates the base with the chosen alternate.
    //
    // Room::sec_blockset is three bits, so a group holds one base plus eight alternates.
    static constexpr std::size_t MAX_BLOCKSETS_PER_GROUP = 9;
    // Room::pri_blockset is a single bit, so a tileset has at most two groups.
    static constexpr std::size_t MAX_PRIMARY_SETS = 2;
    // Tilemap3D masks its block values to ten bits, so a room can address no more than this
    // many blocks in total across its base and alternate.
    static constexpr std::size_t MAX_COMBINED_BLOCKS = 0x400;

    bool HasBlocksetGroup(uint8_t tileset, uint8_t primary) const;
    // The group's entries in slot order, base first. Empty when the group does not exist.
    std::vector<std::shared_ptr<BlocksetEntry>> GetBlocksetGroup(uint8_t tileset, uint8_t primary) const;
    // Creates a group by adding its base blockset. A tileset needs a group before any room
    // can draw with it, and a second group is what lets rooms pick a different base through
    // pri_blockset. Returns nullptr if the group already exists or the name is unusable.
    std::shared_ptr<BlocksetEntry> AddBlocksetGroup(uint8_t tileset, uint8_t primary,
        const std::string& name, std::size_t block_count);
    // Removes a group and every blockset in it. Refuses while any room selects that group.
    bool DeleteBlocksetGroup(uint8_t tileset, uint8_t primary);
    // Appends an alternate to an existing group. Returns nullptr if the group is full, does
    // not exist, or the name is unusable.
    std::shared_ptr<BlocksetEntry> AddBlockset(uint8_t tileset, uint8_t primary,
        const std::string& name, std::size_t block_count);
    bool RenameBlockset(const std::string& old_name, const std::string& new_name);
    // Exchanges the content of two alternates within a group while leaving room references
    // untouched: a room keeps its sec_blockset, so the two alternates swap places in the rooms
    // that select them. The base (sec 0) is not one of the choices and cannot be swapped. This
    // "move by content" is deliberately unlike a reference-renumbering reorder.
    bool SwapBlockset(uint8_t tileset, uint8_t primary, uint8_t sec_a, uint8_t sec_b);
    // Removes an alternate and pulls the higher slots down, renumbering the rooms that
    // select them. Refuses while any room selects this slot, and refuses on the base -
    // use DeleteBlocksetGroup for that. Not undoable.
    bool DeleteBlockset(uint8_t tileset, uint8_t primary, uint8_t sec);
    // Rooms that would be affected by removing this blockset. For the base that is every
    // room in the group; for an alternate, the rooms whose sec_blockset selects it.
    std::vector<uint16_t> GetRoomsUsingBlockset(uint8_t tileset, uint8_t primary, uint8_t sec) const;

    // The warp table packs the room number into 10 bits (WarpList::Warp::GetRaw masks
    // the high byte with 0x03), so 1024 is the hard ceiling regardless of how much
    // space the other tables have. The room dialogue table allows 11 bits, but a room
    // that no warp can reference is not much use.
    static constexpr std::size_t MAX_ROOMS = 0x400;
    // CheckPocketsTransform's rooms (RoomsPocketsXformReversed): as many as its table holds and
    // its moveq #2,d7 counts
    static constexpr std::size_t POCKETS_REVERT_ROOMS = 3;

    const std::vector<std::shared_ptr<Room>>& GetRoomlist() const;
    std::size_t GetRoomCount() const;
    std::shared_ptr<Room> GetRoom(uint16_t index) const;
    // nullptr if no room carries that internal name.
    std::shared_ptr<Room> GetRoom(const std::string& name) const;
    static bool IsValidRoomName(const std::string& name);
    bool RenameRoom(uint16_t index, const std::string& name);
    // Appends a room to the end of the room list. Rooms can only be added at the end,
    // and existing rooms must never be moved or removed: every other room-indexed table
    // in the game (chests, doors, tile swaps, entities, visit flags, script and warp
    // references) keys off the room number, and the disassembly hardcodes ~60 room
    // indices as equ constants in code/include/constants/rooms.inc, which the editor
    // does not parse. Inserting or reordering would silently repoint all of those.
    // Prefer GameData::AddRoom, which also extends the tables owned by the other data
    // managers. Returns nullptr if any argument is out of range or the name is taken.
    std::shared_ptr<Room> AddRoom(const std::string& map, const std::string& name,
        const std::wstring& display_name, uint8_t tileset, uint8_t room_palette,
        uint8_t pri_blockset, uint8_t sec_blockset, uint8_t room_z_begin,
        uint8_t room_z_end, uint8_t bgm);
    // Renumbers every room reference this manager owns. Only rewrites what RoomData
    // stores - the entity, flag, visit-flag and shop tables live in the other managers,
    // so a reorder has to go through GameData::MoveRoom to stay consistent.
    void RemapRooms(const RoomIndexMap& mapping);
    // Room numbers are dense by contract: slots 0..N-1 are all occupied, and each room's
    // stored index equals its position. The game indexes the room table directly, so a
    // gap would be read as a real room. Rooms can therefore only be appended or moved,
    // never inserted at a number that does not exist yet or left unnumbered.
    bool IsRoomListSequential() const;
    // Room index constants from the disassembly's rooms.inc (ROOM_MERCATOR_CENTRE and
    // friends), which game code references by name. They are plain `equ` defines, so
    // they are not renumbered when the room list changes - appending is safe, but
    // inserting or reordering rooms would leave every one of these pointing at the
    // wrong room. Empty for ROM-loaded projects, which have no include file.
    const std::map<std::string, uint16_t>& GetRoomConstants() const;
    std::optional<uint16_t> GetRoomConstant(const std::string& name) const;
    std::vector<std::string> GetRoomConstantsForRoom(uint16_t room) const;
    static bool IsValidRoomConstantName(const std::string& name);
    // Adds the constant, or repoints it if the name is already in use.
    bool SetRoomConstant(const std::string& name, uint16_t room);
    bool RenameRoomConstant(const std::string& old_name, const std::string& new_name);
    bool DeleteRoomConstant(const std::string& name);

    const std::map<std::string, std::shared_ptr<Tilemap3DEntry>>& GetMaps() const;
    const std::vector<std::string>& GetMapOrder() const;
    std::shared_ptr<Tilemap3DEntry> GetMap(const std::string& name) const;
    static bool IsValidMapName(const std::string& name);
    bool RenameMap(const std::string& old_name, const std::string& new_name);
    bool ReorderMap(const std::string& name, std::size_t new_index);
    std::shared_ptr<Tilemap3DEntry> CreateMap(const std::string& name,
        uint8_t width, uint8_t height, uint8_t heightmap_width, uint8_t heightmap_height,
        uint8_t heightmap_left, uint8_t heightmap_top);
    bool IsMapReferenced(const std::string& name) const;
    bool DeleteMap(const std::string& name);
    std::shared_ptr<PaletteEntry> GetPaletteForRoom(const std::string& name) const;
    std::shared_ptr<PaletteEntry> GetPaletteForRoom(uint16_t roomnum) const;
    std::shared_ptr<TilesetEntry> GetTilesetForRoom(const std::string& name) const;
    std::shared_ptr<TilesetEntry> GetTilesetForRoom(uint16_t roomnum) const;
    std::list<std::shared_ptr<BlocksetEntry>> GetBlocksetsForRoom(const std::string& name) const;
    std::list<std::shared_ptr<BlocksetEntry>> GetBlocksetsForRoom(uint16_t roomnum) const;
    std::shared_ptr<Blockset> GetCombinedBlocksetForRoom(const std::string& name) const;
    std::shared_ptr<Blockset> GetCombinedBlocksetForRoom(uint16_t roomnum) const;
    std::shared_ptr<Tilemap3DEntry> GetMapForRoom(const std::string& name) const;
    std::shared_ptr<Tilemap3DEntry> GetMapForRoom(uint16_t roomnum) const;
    std::vector<uint8_t> GetChestsForRoom(uint16_t roomnum) const;
    void SetChestsForRoom(uint16_t roomnum, const std::vector<uint8_t>& chests);
    uint8_t GetChestContentsFromFlag(int flag);
    int GetChestFlagBaseForRoom(uint16_t roomnum) const;
    // The game's tables as written: RoomChestOffsets (a byte a room, 0 for a room with the no
    // chests flag) and ChestContents (chestlookup.asm's LookupChestContents reads them)
    std::pair<std::vector<uint8_t>, std::vector<uint8_t>> GetChestTable() const;
    bool GetNoChestFlagForRoom(uint16_t roomnum) const;
    void SetNoChestFlagForRoom(uint16_t roomnum, bool flag);
    bool CleanupChests(const GameData& g);

    std::vector<WarpList::Warp> GetWarpsForRoom(uint16_t roomnum);
    void SetWarpsForRoom(uint16_t roomnum, const std::vector<WarpList::Warp>& warps);
    // The whole warp table, in ROM order (e.g. for GetWarpBytes()).
    const WarpList& GetWarpList() const { return m_warps; }
    bool HasFallDestination(uint16_t room) const;
    uint16_t GetFallDestination(uint16_t room) const;
    void SetHasFallDestination(uint16_t room, bool enabled);
    void SetFallDestination(uint16_t room, uint16_t dest);
    bool HasClimbDestination(uint16_t room) const;
    uint16_t GetClimbDestination(uint16_t room) const;
    void SetHasClimbDestination(uint16_t room, bool enabled);
    void SetClimbDestination(uint16_t room, uint16_t dest);
    std::vector<WarpList::Transition> GetTransitions(uint16_t room) const;
    std::vector<WarpList::Transition> GetSrcTransitions(uint16_t room) const;
    void SetTransitions(uint16_t room, const std::vector<WarpList::Transition>& data);
    void SetSrcTransitions(uint16_t room, const std::vector<WarpList::Transition>& data);
    // Where each of GetTransitions(room)'s entries stands in RoomTransitionLookup (0 first), in
    // the same order: the table's order, which CheckForRoomTransition depends on
    std::vector<std::size_t> GetTransitionPositions(uint16_t room) const;
    // Where SetTransitions(room, data) would put each of data's count entries, in data's order
    std::vector<std::size_t> GetTransitionPositionsAfterSet(uint16_t room, std::size_t count) const;
    // Empty if CheckForRoomTransition and GetOriginalRoomNum (roomwarps.asm), which give
    // RoomTransitionLookup its meaning, were the stock code when the project loaded (from a ROM:
    // the bytes, but for the table's two lea displacements; from the disassembly: the
    // instructions), and every entry's flag bit was 0-7; else why not.
    const std::string& GetRoomTransitionsError() const;

    bool IsShop(uint16_t room) const;
    void SetShop(uint16_t room, bool is_shop);
    bool IsTree(uint16_t room) const;
    void SetTree(uint16_t room, bool is_tree);
    // The big-tree rooms (has_warp_tree): BigTreeLocations, which the tree-warp clearing room
    // action scans with its own count (RoomActions::RomBigTreeCount). A ROM's code keeps that
    // count: RefreshPendingWrites throws for another number of rooms. A disassembly's is written
    // with the list (GameData::Save passes it to ScriptData).
    std::size_t GetTreeCount() const;
    bool HasLifestockSaleFlag(uint16_t room) const;
    uint16_t GetLifestockSaleFlag(uint16_t room) const;
    void SetLifestockSaleFlag(uint16_t room, uint16_t flag);
    void ClearLifestockSaleFlag(uint16_t room);
    bool HasLanternFlag(uint16_t room) const;
    uint16_t GetLanternFlag(uint16_t room) const;
    void SetLanternFlag(uint16_t room, uint16_t flag);
    void ClearLanternFlag(uint16_t room);
    bool HasTreeWarpFlag(uint16_t room) const;
    TreeWarpFlag GetTreeWarp(uint16_t room) const;
    void SetTreeWarp(const TreeWarpFlag& flag);
    void ClearTreeWarp(uint16_t room);

    bool HasNormalTileSwaps(uint16_t room) const;
    std::vector<TileSwapFlag> GetNormalTileSwaps(uint16_t room) const;
    void SetNormalTileSwaps(uint16_t room, const std::vector<TileSwapFlag>& swaps);
    bool HasLockedDoorTileSwaps(uint16_t room) const;
    std::vector<TileSwapFlag> GetLockedDoorTileSwaps(uint16_t room) const;
    void SetLockedDoorTileSwaps(uint16_t room, const std::vector<TileSwapFlag>& swaps);
    bool HasTileSwaps(uint16_t room) const;
    std::vector<TileSwap> GetTileSwaps(uint16_t room) const;
    void SetTileSwaps(uint16_t room, const std::vector<TileSwap>& swaps);
    bool HasDoors(uint16_t room) const;
    std::vector<Door> GetDoors(uint16_t room) const;
    void SetDoors(uint16_t room, const std::vector<Door>& swaps);

    // Room effects the game keeps as instruction operands rather than in a table.
    // CheckAndDoLavaPaletteFx steps two colours of one room's palette through the
    // LavaPaletteRotation table (GetMiscPalette(MiscPaletteType::LAVA)), LoadAnimTiles
    // overrides the frame count of every tile animation in one room, and HandleFloorWarpPad
    // gives one room's warp pads the Nole warp. Each routine tests a single room number, so
    // each effect applies to one room at most, and only values the routine's instructions
    // can encode are accepted.
    struct PaletteAnimationEffect
    {
        uint16_t room = 0;
        // The CRAM colours written each step, as palette line * 16 + colour. Step n
        // writes entry n of the palette table: its first colour to slots[0] and its
        // second to slots[1].
        std::array<uint8_t, 2> slots = {};
        // Frames between steps. The routine tests the low bits of the frame counter and
        // takes the step from the three bits above them, so only 8, 16 and 32 encode.
        uint16_t frame_delay = 0;

        bool operator==(const PaletteAnimationEffect& rhs) const
        {
            return room == rhs.room && slots == rhs.slots && frame_delay == rhs.frame_delay;
        }
        bool operator!=(const PaletteAnimationEffect& rhs) const { return !(*this == rhs); }
    };
    struct TileAnimationFrameCountEffect
    {
        uint16_t room = 0;
        // Replaces each animation's own frame count in this room, whatever it was.
        uint8_t frame_count = 0;

        bool operator==(const TileAnimationFrameCountEffect& rhs) const
        {
            return room == rhs.room && frame_count == rhs.frame_count;
        }
        bool operator!=(const TileAnimationFrameCountEffect& rhs) const { return !(*this == rhs); }
    };
    // HandleFloorWarpPad (floortypes.asm): a warp pad in this room plays the Nole warp
    // (VFX_NOLE_WARP_OUT, then VFX_NOLE_WARP_IN after the room change) in place of the
    // warp pad or tree warp transition. The routine tests the room before the music (see
    // RoomMusic::tree_warp_track).
    struct NoleWarpPadEffect
    {
        uint16_t room = 0;

        bool operator==(const NoleWarpPadEffect& rhs) const { return room == rhs.room; }
        bool operator!=(const NoleWarpPadEffect& rhs) const { return !(*this == rhs); }
    };
    struct RoomEffects
    {
        // nullopt when the effect is switched off: the routine is left testing a room
        // number that never occurs.
        std::optional<PaletteAnimationEffect> palette_animation;
        std::optional<TileAnimationFrameCountEffect> tile_animation_frame_count;
        std::optional<NoleWarpPadEffect> nole_warp_pad;

        bool operator==(const RoomEffects& rhs) const
        {
            return palette_animation == rhs.palette_animation &&
                tile_animation_frame_count == rhs.tile_animation_frame_count &&
                nole_warp_pad == rhs.nole_warp_pad;
        }
        bool operator!=(const RoomEffects& rhs) const { return !(*this == rhs); }
    };
    // The steps in the palette animation, one per LavaPaletteRotation entry.
    static constexpr std::size_t PALETTE_ANIMATION_STEPS = 8;
    // CRAM holds four lines of sixteen colours.
    static constexpr std::size_t CRAM_COLOURS = 64;
    // The entries in LoadRoomMusic's table (RoomMusicLUT), a fixed run of bytes in the code.
    static constexpr std::size_t ROOM_MUSIC_TRACKS = 20;
    // The track swaps LoadRoomMusic makes as the story goes on: two tests in its code.
    static constexpr std::size_t ROOM_MUSIC_SWAPS = 2;

    const RoomEffects& GetRoomEffects() const;
    // False if the routines did not have the expected instructions when the project was
    // loaded (a modified ROM or disassembly). The effects are then empty, and nothing
    // but empty effects is accepted, since there is nowhere to write them.
    bool HasRoomEffectsCode() const;
    // The routines whose instructions were not the expected ones (empty if HasRoomEffectsCode).
    std::vector<std::string> GetUnrecognisedRoomEffectsRoutines() const;
    // Why the effects could not be encoded into the routines, or nullopt if they can.
    std::optional<std::string> CheckRoomEffects(const RoomEffects& effects) const;
    // Refuses (returns false, changing nothing) anything CheckRoomEffects rejects.
    bool SetRoomEffects(const RoomEffects& effects);
    bool HasRoomEffects(uint16_t room) const;
    // The effects as YAML, keyed by room name, e.g.
    //   Room524:
    //     palette_animation:
    //       palette: LavaPaletteRotation
    //       slots: [8, 9]
    //       frame_delay: 16
    //   Room493:
    //     tile_animation_frame_count: 2
    //   Room170:
    //     warp_pad: nole_warp
    // An effect that is switched off is left out.
    std::string GetRoomEffectsYaml() const;
    // Replaces the effects with those in the YAML; an effect it leaves out is switched
    // off. Refuses (returns false, changing nothing, with the reason in error if given)
    // YAML that does not parse, names an unknown room, palette or key, or holds values
    // the routines cannot encode.
    bool ApplyRoomEffectsYaml(const std::string& yaml, std::string* error = nullptr);

    // The room music the game keeps in its code: LoadRoomMusic's table (RoomMusicLUT,
    // mapload.asm) and the track HandleFloorWarpPad (floortypes.asm) tests.
    struct RoomMusic
    {
        // The sound command LoadRoomMusic plays for each room music index (Room::bgm): a
        // track, or a driver command (SND_FadeOut, $FF). The index is not bounds-checked:
        // a room whose index is past the table plays the code bytes after it.
        std::array<uint8_t, ROOM_MUSIC_TRACKS> tracks = {};
        // While this track plays (g_BGM, the command LoadRoomMusic last played), a warp pad
        // plays the tree warp (VFX_TREE_WARP_OUT, then VFX_TREE_WARP_IN) in place of the warp
        // pad transition, unless the room has the Nole warp (RoomEffects::nole_warp_pad).
        uint8_t tree_warp_track = 0;
        // While this story flag is set (TestFlag FLAG_INTRO_IN_PROGRESS), LoadRoomMusic plays
        // nothing and leaves g_BGM as it was.
        uint16_t silent_while_flag = 0;
        // Then, in order, each swap applies to the track the one before it left: a track equal
        // to `track` plays `plays` instead once `flag` is set (cmpi.b #track,d0 / bne.s /
        // TestFlag flag / beq.s / move.b #plays,d0). The code has these two, the village and
        // overworld themes, in fixed places.
        struct Swap
        {
            uint8_t track = 0;
            uint16_t flag = 0;
            uint8_t plays = 0;

            bool operator==(const Swap& rhs) const = default;
        };
        std::array<Swap, ROOM_MUSIC_SWAPS> swaps = {};

        bool operator==(const RoomMusic& rhs) const = default;
    };

    // nullopt if LoadRoomMusic or HandleFloorWarpPad did not have the expected instructions
    // when the project was loaded (a modified ROM or disassembly); GetRoomMusicError says why.
    // Then nothing but nullopt is accepted, since there is nowhere to write the music.
    // Otherwise nullopt is refused: the code always plays it.
    const std::optional<RoomMusic>& GetRoomMusic() const;
    // Why GetRoomMusic() is nullopt (empty if it isn't).
    const std::string& GetRoomMusicError() const;
    // Why the music could not be encoded into the code, or nullopt if it can. Every track can
    // be; a flag must be one the flag operand can name, and one of the game's flags
    // (GameStateRules::flags) when those are known. A missing or removed table is refused.
    std::optional<std::string> CheckRoomMusic(const std::optional<RoomMusic>& music) const;
    // Refuses (returns false, changing nothing) anything CheckRoomMusic rejects.
    bool SetRoomMusic(const std::optional<RoomMusic>& music);
    // The music as YAML, e.g. for the US release:
    //   tracks: [0x25, 0x03, 0x13, 0x01, 0x02, 0x21, 0x23, 0x1D, 0x13, 0x26, 0x27, 0x0A, 0x14, 0x2B, 0x2A, 0x22, 0x15, 0x29, 0xFD, 0xFF]
    //   tree_warp_track: 0x1D
    //   silent_while_flag: 0x13B
    //   swaps:
    //     - {track: 0x23, flag: 0x015, plays: 0x24}
    //     - {track: 0x13, flag: 0x144, plays: 0x12}
    // (each with a comment saying what it is). An empty map if there is no music.
    std::string GetRoomMusicYaml() const;
    // Replaces the music with that in the YAML, which must give every key (or be empty, if
    // there is no music), and exactly ROOM_MUSIC_SWAPS swaps. Refuses (returns false, changing
    // nothing, with the reason in error if given) YAML that does not parse, misses or adds a
    // key, gives one twice, or holds values CheckRoomMusic rejects.
    bool ApplyRoomMusicYaml(const std::string& yaml, std::string* error = nullptr);

    // What the code that applies the rooms' tile swaps keeps as its operands (CheckTreeWarpFlags,
    // mapflagchanges.asm): as a room loads, an entry of the tree warp table for it applies the tree
    // warp's swap (move.b #$08,d0: a swap id, the TileSwaps entry's trigger + 1, shifted left 3) if
    // the gate flag (TestFlag FLAG_TREE_WARPS_OPEN) is set, and the entry's flag and the next.
    // And whether DoTileSwap (spriterender.asm) zeroes g_PendingBlockCopies while it queues a
    // swap's blocks (the FIX_TS_GLITCH build option: the US, European, German and French releases),
    // so that an HBlank in the middle of it sends nothing; the Japanese release and the beta don't,
    // so such an HBlank sends the copies queued before and empties the queue, and the count put
    // back after has the next HBlank send, past the swap's later blocks, entries no longer queued
    // (stray blocks on screen). Read only.
    struct TileSwapRules
    {
        uint16_t tree_warp_gate_flag = 0;
        uint8_t tree_warp_trigger = 0; // A TileSwap::trigger, 0-31
        bool clears_pending_block_copies = true;
        bool operator==(const TileSwapRules&) const = default;
    };
    // nullopt if CheckTreeWarpFlags or DoTileSwap's start did not have the expected instructions
    // when the project was loaded (a modified ROM or disassembly; a disassembly whose build options
    // don't say FIX_TS_GLITCH), or CheckTreeWarpFlags' swap id isn't one a TileSwaps entry can
    // have (8 to $100, a multiple of 8); GetTileSwapRulesError says why.
    const std::optional<TileSwapRules>& GetTileSwapRules() const;
    const std::string& GetTileSwapRulesError() const;
    // The rules as YAML, e.g. for the US release:
    //   tree_warp:
    //     gate_flag: 0x127
    //     trigger: 0
    //   clears_pending_block_copies: true
    // (with comments saying what each is). An empty map if there are no rules.
    std::string GetTileSwapRulesYaml() const;

    // SetRoomPal (mapload.asm), run on every room load: a room whose lantern flag is set
    // (CheckIfRoomIsLit) loads the lit palette (LabrynthLitPal, the lea's: read-only, its colours
    // edited as graphics/palettes/LabrynthLitPal.yaml) in place of its room palette, and every
    // room palette's colours 0 and 15 are cleared (read-only) and colour 1 is the move.w's operand.
    struct RoomPaletteRules
    {
        uint16_t colour1 = 0x0CCC; // a Mega Drive colour (0BGR, even nibbles)
        bool operator==(const RoomPaletteRules&) const = default;
    };
    // nullopt if SetRoomPal did not have the expected instructions, or its lea doesn't address
    // the lit palette (LabrynthLitPal), when the project was loaded; GetRoomPaletteRulesError
    // says why.
    const std::optional<RoomPaletteRules>& GetRoomPaletteRules() const;
    const std::string& GetRoomPaletteRulesError() const;
    // rooms/room_palettes.yaml, e.g.
    //   lit_palette: LabrynthLitPal
    //   fixed_colours: {0: 0x000, 1: 0xCCC, 15: 0x000}
    // (with comments saying what each is). An empty map if there are no rules.
    std::string GetRoomPaletteRulesYaml() const;
    // Replaces colour 1 with the YAML's. Refuses (false, changing nothing, the reason in error if
    // given) YAML that doesn't parse, misses or adds a key, names another lit palette, changes
    // colour 0 or 15, or gives colour 1 as other than a Mega Drive colour; or any rules when
    // there were none (the code wasn't recognised). An empty map is accepted only then.
    bool ApplyRoomPaletteRulesYaml(const std::string& yaml, std::string* error = nullptr);

    // The game's saved state as its code lays it out and keeps values for, the code's operands
    // and the save's RAM blocks (SaveGameRamPtrs, savegame.asm). Flags are ids, bit id & 7 of
    // byte id >> 3 of the flag RAM (g_Flags); items are item ids (an item entity's type -
    // FIRST_ITEM_ENTITY).
    struct GameStateRules
    {
        // The RAM layout, read only: the story flags (g_Flags and g_AdditionalFlags, saved as
        // two blocks one after the other), the inventory's items (one nibble each:
        // GetItemInventoryQty and UpdateItemQtyInInventory mask the id with andi.w #$003F), the
        // chests (g_ChestOpenFlags, cleared by ClearGameData) and the rooms visited
        // (g_RoomVisitedFlags, set by SetRoomVisited), in bits. Each block is saved
        // (SaveGameRamPtrs) at the address the code uses.
        uint16_t flags = 0;
        uint16_t inventory_items = 0;
        uint16_t chests = 0;
        uint16_t rooms_visited = 0;
        // LoadRoom_0 clears this flag byte at every room load (clr.b (g_Flags+FLAGBYTE_SCRATCH).l:
        // an absolute address, so any byte of the flags).
        uint16_t scratch_flag_byte = 0;
        // CheckTempHealthRestore, at every room load: if this flag is set (ClearFlag
        // FLAG_FAHL_DUEL_ACTIVE / beq.s), it is cleared, STATUS_NOHEAL and LPA_NO_MENU are
        // cleared, and the health is restored from Player_TempHealth.
        uint16_t duel_flag = 0;
        // CheckPocketsTransform, InitPlayerForRoom's first call, at every room load (LoadRoom_0),
        // does nothing unless flag is set (TestFlag FLAG_PLAYER_IS_POCKETS). In a room other than
        // revert_rooms (RoomsPocketsXformReversed, which its lea reads and its moveq counts) it
        // writes form to the player's AnimCtrl:SpriteGraphic word and sprite_type to its
        // SpriteType (which InitPlayerForRoom's reset clears straight after). In one of
        // revert_rooms it writes revert_form to that word and revert_anim_flags to AnimFlags,
        // clears flag (ClearFlag: the same flag), ands g_LockPlayerActions with
        // revert_locks_and and reloads the player's palette (LoadPlayerPalette).
        struct PocketsRule
        {
            uint16_t flag = 0;
            uint16_t form = 0;
            uint8_t sprite_type = 0;
            std::array<uint16_t, POCKETS_REVERT_ROOMS> revert_rooms = {};
            uint16_t revert_form = 0;
            uint8_t revert_anim_flags = 0;
            uint8_t revert_locks_and = 0;

            bool operator==(const PocketsRule&) const = default;
        };
        PocketsRule pockets;
        // AddGold saturates the gold here (add.w / bcc.s / move.w #$FFFF): read only, the
        // carry is the 16-bit word's.
        uint16_t gold_limit = 0;
        // IncrementSwordCharge fills the sword's charge to this (cmpi.w and move.w #$3200,
        // three operands holding one value).
        uint16_t sword_charge_full = 0;
        // GetItem: this item is a Life Stock, which adds life_stock_max_health_gain to the
        // maximum health (AddToMaxHealth) and life_stock_health_gain to the health (AddHealth),
        // marks the room's shop sold out of it (SetLifestockSoldFlag), and is not stored.
        uint8_t life_stock_item = 0;
        uint16_t life_stock_max_health_gain = 0;
        uint16_t life_stock_health_gain = 0;
        // UpdateEkeEkeHUD: the HUD shows this item's count (move.b #ITM_EKEEKE,d0). Read only:
        // GetItem and the item routines refresh the HUD for their own items.
        uint8_t hud_item = 0;
        // The ROM header's DebugModeEnable word ($FFFF in every release): not code, but the
        // word the code's debug paths test (tst.w (DebugModeEnable).w), each in its own way:
        // e.g. InitialiseSprites beeps for a Life Stock with no sold flag unless it is negative
        // (bmi.s), and PlayerTalk opens the debug menu only while it is clear. Read from the
        // header's two bytes in a ROM, and from the dc.w that defines its label in the
        // disassembly (in whichever file the release's entry point includes that defines it);
        // written back to both.
        uint16_t debug_mode_enable = 0;

        bool operator==(const GameStateRules&) const = default;
    };
    // What a new game starts with: LoadGame (mapload.asm) for a blank save (Player_X 0) sets
    // the intro's flag (SetFlag FLAG_INTRO_IN_PROGRESS, unless built with DISABLE_INTRO, which
    // this library doesn't read) and a flag byte (move.b #$03,(g_Flags+
    // FLAGBYTE_CHICKEN_TOSS_BEST).l), then ClearGameData sets the health and the location. The
    // location's sub-position is InitLoadGameState's, which every load sets before the slot's
    // values are read (move.b #$08,(Player_SubX).l and SubY: a save holds only the cell), and its
    // facing the blank slot's (Player_RotationAndSize 0: NE). Everything else saved starts at 0
    // (an empty save slot). The intro's end is where the game proper starts: its cutscenes (CSA_0112
    // consumes an item, the Statue of Jypta; CSA_0113 puts the player in the cave, facing a
    // direction, clears the intro's flag and sets the height) are read as cutscenes, and named here.
    struct NewGameRules
    {
        // Where the player is put: the room (g_CurrentRoom), the cell (Player_X, Player_Y), the
        // position in it (Player_SubX, Player_SubY), the height (Player_Z), the floor's height
        // (Player_FloorHeight) and the facing (RotationAndSize bits 6-7: DIR_* >> 6, 0 NE, 1 SE,
        // 2 SW, 3 NW). A value the code doesn't set is 0.
        struct Location
        {
            uint16_t room = 0;
            uint8_t x = 0;
            uint8_t y = 0;
            uint8_t sub_x = 0;
            uint8_t sub_y = 0;
            uint16_t z = 0;
            uint8_t floor = 0;
            uint8_t facing = 0;

            bool operator==(const Location&) const = default;
        };
        Location location;
        uint16_t health = 0;
        uint16_t max_health = 0;
        // Whether ClearGameData starts the controller playback locked (move.w #$00FE,
        // (g_ControllerPlayback).l; else it writes 0): the player's input is the input playback's
        // hold with no buttons until something releases it (the intro's cutscenes, CSA_011C)
        bool controls_locked = false;
        // The SetFlag operands: one
        std::vector<uint16_t> flags_set;
        // Flag byte -> value, the move.b operands: one
        std::map<uint16_t, uint8_t> flag_bytes;
        // The intro's end: the cutscenes whose steps say what it changes (cutscenes/CutsceneNNN.yaml,
        // Cutscenes.h: the item CSA_0112 takes, the room, place and facing CSA_0113 sets, the flag
        // it clears), in order. The game's code runs 274 and 275 (CSA_0112, CSA_0113): no other
        // list can be written to it.
        struct IntroEnd
        {
            std::vector<uint16_t> cutscenes;

            bool operator==(const IntroEnd&) const = default;
        } intro_end;

        bool operator==(const NewGameRules&) const = default;
    };

    // nullopt if the code the rules are read from did not have the expected instructions (or the
    // save's blocks the expected layout) when the project was loaded (a modified ROM or
    // disassembly); GetGameStateRulesError says why. Then nothing but nullopt is accepted, since
    // there is nowhere to write rules. Otherwise nullopt is refused: the code always applies them.
    const std::optional<GameStateRules>& GetGameStateRules() const;
    // Why GetGameStateRules() is nullopt (empty if it isn't).
    const std::string& GetGameStateRulesError() const;
    // Why the rules could not be encoded into the code, or nullopt if they can. The RAM layout
    // (flags, inventory_items, chests, rooms_visited), gold_limit and hud_item are read only; the
    // flag byte and the flag must be within flags, the items within inventory_items, and each
    // value within its operand.
    std::optional<std::string> CheckGameStateRules(const std::optional<GameStateRules>& rules) const;
    // Refuses (returns false, changing nothing) anything CheckGameStateRules rejects.
    bool SetGameStateRules(const std::optional<GameStateRules>& rules);
    // The rules as YAML, e.g. for the US release:
    //   flags: 512
    //   inventory_items: 64
    //   chests: 512
    //   rooms_visited: 800
    //   room_load:
    //     scratch_flags: 0x01
    //     duel_flag: 0x02F
    //   gold_limit: 0xFFFF
    //   sword_charge_full: 0x3200
    //   life_stock:
    //     item: 62
    //     max_health_gain: 0x100
    //     health_gain: 0x100
    //   hud_item: 0
    //   debug_mode_enable: 0xFFFF
    // (with comments saying what each is). An empty map if there are no rules.
    std::string GetGameStateRulesYaml() const;
    // Replaces the rules with those in the YAML, which must give every key once (or be empty, if
    // there are no rules). Refuses (returns false, changing nothing, with the reason in error if
    // given) YAML that does not parse, misses or adds a key, or holds values
    // CheckGameStateRules rejects.
    bool ApplyGameStateRulesYaml(const std::string& yaml, std::string* error = nullptr);

    // As GetGameStateRules, for the new game's code.
    const std::optional<NewGameRules>& GetNewGameRules() const;
    const std::string& GetNewGameRulesError() const;
    // Why the rules could not be encoded into the code, or nullopt if they can: exactly one flag
    // set, one flag byte and one flag cleared; rooms that exist; flags within
    // GameStateRules::flags and items within its inventory_items, when those are known; the
    // values the code doesn't set 0 (the new game's facing NE, the blank slot's); each value
    // within its operand.
    std::optional<std::string> CheckNewGameRules(const std::optional<NewGameRules>& rules) const;
    bool SetNewGameRules(const std::optional<NewGameRules>& rules);
    // The rules as YAML, e.g. for the US release:
    //   location: {room: Room139, x: 0x3E, y: 0x18, sub_x: 0x08, sub_y: 0x08, z: 0x90, floor: 0x90, facing: NE}
    //   health: 0x3FF
    //   max_health: 0x3FF
    //   controls_locked: true
    //   flags_set: [0x13B]
    //   flag_bytes: {0x3B: 0x03}
    //   intro_end: {cutscenes: [Cutscene274, Cutscene275]}
    // (with comments saying what each is): the location gives the values its code sets, and its
    // facing too (always NE). An empty map if there are no rules.
    std::string GetNewGameRulesYaml() const;
    bool ApplyNewGameRulesYaml(const std::string& yaml, std::string* error = nullptr);


protected:
    virtual void CommitAllChanges();
private:
    bool LoadAsmFilenames();
    void SetDefaultFilenames();
    bool CreateDirectoryStructure(const std::filesystem::path& dir);

    bool AsmLoadRoomTable();
    bool AsmLoadRoomConstants();
    bool AsmLoadMaps();
    bool AsmLoadRoomPalettes();
    bool AsmLoadWarpData();
    bool AsmLoadMiscPaletteData();
    bool AsmLoadBlocksetData();
    bool AsmLoadBlocksetPtrData();
    bool AsmLoadAnimatedTilesetData();
    bool AsmLoadTilesetData();
    bool AsmLoadChestData();
    bool AsmLoadDoorData();
    bool AsmLoadGfxSwapData();
    bool AsmLoadMiscData();
    bool AsmLoadRoomEffects();
    bool AsmLoadRoomMusic();
    void AsmLoadTileSwapRules();
    void AsmLoadRoomPaletteRules();
    bool AsmLoadGameState();

    bool RomLoadRoomData(const Rom& rom);
    bool RomLoadRoomPalettes(const Rom& rom);
    bool RomLoadWarpData(const Rom& rom);
    bool RomLoadMiscPaletteData(const Rom& rom);
    bool RomLoadBlocksetData(const Rom& rom);
    bool RomLoadBlockset(const Rom& rom, uint8_t pri, uint8_t sec, uint32_t begin, uint32_t end);
    bool RomLoadAllTilesetData(const Rom& rom);
    bool RomLoadChestData(const Rom& rom);
    bool RomLoadDoorData(const Rom& rom);
    bool RomLoadGfxSwapData(const Rom& rom);
    bool RomLoadMiscData(const Rom& rom);
    bool RomLoadRoomEffects(const Rom& rom);
    bool RomLoadRoomMusic(const Rom& rom);
    void RomLoadTileSwapRules(const Rom& rom);
    void RomLoadRoomPaletteRules(const Rom& rom);
    void RomCheckRoomTransitionCode(const Rom& rom);
    void AsmCheckRoomTransitionCode();
    bool RomLoadGameState(const Rom& rom);

    bool AsmSaveMaps(const std::filesystem::path& dir);
    bool AsmSaveRoomData(const std::filesystem::path& dir);
    bool AsmSaveRoomConstants(const std::filesystem::path& dir);
    bool AsmSaveWarpData(const std::filesystem::path& dir);
    bool AsmSaveRoomPalettes(const std::filesystem::path& dir);
    bool AsmSaveMiscPaletteData(const std::filesystem::path& dir);
    bool AsmSaveBlocksetPointerData(const std::filesystem::path& dir);
    bool AsmSaveBlocksetData(const std::filesystem::path& dir);
    bool AsmSaveTilesetData(const std::filesystem::path& dir);
    bool AsmSaveTilesetPointerData(const std::filesystem::path& dir);
    bool AsmSaveAnimatedTilesetData(const std::filesystem::path& dir);
    bool AsmSaveChestData(const std::filesystem::path& dir);
    bool AsmSaveDoorData(const std::filesystem::path& dir);
    bool AsmSaveGfxSwapData(const std::filesystem::path& dir);
    bool AsmSaveMiscData(const std::filesystem::path& dir);
    bool AsmSaveRoomEffects(const std::filesystem::path& dir);
    bool AsmSaveRoomMusic(const std::filesystem::path& dir);
    bool AsmSaveRoomPaletteRules(const std::filesystem::path& dir);
    bool AsmSaveGameState(const std::filesystem::path& dir);

    bool RomPrepareInjectMiscWarp(const Rom& rom);
    bool RomPrepareInjectRoomData(const Rom& rom);
    bool RomPrepareInjectMiscPaletteData(const Rom& rom);
    bool RomPrepareInjectBlocksetData(const Rom& rom);
    bool RomPrepareInjectTilesetData(const Rom& rom);
    bool RomPrepareInjectAnimatedTilesetData(const Rom& rom);
    bool RomPrepareInjectChestData(const Rom& rom);
    bool RomPrepareInjectDoorData(const Rom& rom);
    bool RomPrepareInjectGfxSwapData(const Rom& rom);
    bool RomPrepareInjectMiscData(const Rom& rom);
    bool RomPrepareInjectRoomEffects(const Rom& rom);
    bool RomPrepareInjectRoomMusic(const Rom& rom);
    bool RomPrepareInjectRoomPaletteRules(const Rom& rom);
    bool RomPrepareInjectGameState(const Rom& rom);
    // The flag count values are checked against: the game's, if the state rules are known
    std::optional<uint16_t> GetFlagCount() const;
    // An immediate operand of one of the room effect routines: a rooms.inc constant, or a
    // value the disassembly's defines give (a number, or a constant of its own). -1 (or an
    // exception) if it is neither.
    int64_t ParseRoomEffectOperand(const std::string& operand, const std::map<std::string, std::string>& defines) const;
    // The disassembly's defines, for ParseRoomEffectOperand (none if they cannot be read).
    std::map<std::string, std::string> LoadRoomEffectDefines() const;

    // Throws if a room names a room palette that does not exist.
    void CheckRoomPalettes() const;
    void UpdateTilesetRecommendedPalettes();
    void ResetTilesetDefaultPalettes();

    // Rewrites every tileset slot number in the project to follow the given old -> new
    // mapping, which must cover each affected slot exactly once. A slot mapped to -1 is
    // being deleted and its dependants must already have been removed. Shared by
    // SwapTilesets and DeleteTileset, which differ only in the mapping they build.
    // remap_room_tilesets false leaves each room's tileset field alone, so the content moves
    // between slots but the references do not follow it - the content-swap SwapTilesets relies
    // on this, where preserving room references is the whole point.
    void RemapTilesets(const std::map<uint8_t, int>& mapping, bool remap_room_tilesets = true);
    // Rewrites the slot numbers within one blockset group to follow the given old -> new
    // mapping, and renumbers the sec_blockset of every room selecting an affected slot. A
    // slot mapped to -1 is being deleted. Shared by SwapBlockset and DeleteBlockset.
    // remap_room_blocksets false leaves each room's sec_blockset alone, so the content moves
    // between slots but the references do not follow it - SwapBlockset relies on this.
    void RemapBlocksets(uint8_t tileset, uint8_t primary, const std::map<uint8_t, int>& mapping,
        bool remap_room_blocksets = true);
    // Blank blockset bytes in the stored (compressed) form, or empty if they will not encode.
    ByteVector MakeBlankBlockset(std::size_t block_count) const;
    // Picks an unused file path for a new asset, starting from the directory and
    // extension its siblings use and falling back to the stock layout when there are none.
    std::filesystem::path AllocateAssetFilename(const std::string& stem,
        const std::filesystem::path& sibling, const std::string& fallback_format) const;

    std::filesystem::path m_room_data_filename;
    std::filesystem::path m_room_constants_filename;
    std::filesystem::path m_map_data_filename;
    std::filesystem::path m_warp_data_filename;
    std::filesystem::path m_fall_data_filename;
    std::filesystem::path m_climb_data_filename;
    std::filesystem::path m_transition_data_filename;
    std::filesystem::path m_palette_data_filename;
    std::filesystem::path m_lava_pal_data_filename;
    std::filesystem::path m_warp_pal_data_filename;
    std::filesystem::path m_lantern_pal_data_filename;
    std::filesystem::path m_tileset_data_filename;
    std::filesystem::path m_tileset_ptrtab_filename;
    std::filesystem::path m_tileset_anim_filename;
    std::filesystem::path m_blockset_pri_ptr_filename;
    std::filesystem::path m_blockset_sec_ptr_filename;
    std::filesystem::path m_blockset_data_filename;
    std::filesystem::path m_chest_offset_data_filename;
    std::filesystem::path m_chest_data_filename;
    std::filesystem::path m_door_offset_data_filename;
    std::filesystem::path m_door_table_data_filename;
    std::filesystem::path m_gfxswap_flag_data_filename;
    std::filesystem::path m_gfxswap_locked_door_flag_data_filename;
    std::filesystem::path m_gfxswap_big_tree_flag_data_filename;
    std::filesystem::path m_gfxswap_table_data_filename;
    std::filesystem::path m_shop_table_data_filename;
    std::filesystem::path m_lifestock_sold_flag_data_filename;
    std::filesystem::path m_bigtree_data_filename;
    std::filesystem::path m_lantern_flag_data_filename;
    std::filesystem::path m_palette_anim_code_filename;
    std::filesystem::path m_tile_anim_code_filename;

    std::map<std::string, std::shared_ptr<TilesetEntry>> m_tilesets_by_name;
    std::map<std::string, std::shared_ptr<TilesetEntry>> m_tilesets_by_name_orig;
    std::map<uint8_t, std::shared_ptr<TilesetEntry>> m_tilesets;
    std::map<uint8_t, std::shared_ptr<TilesetEntry>> m_tilesets_orig;

    std::map<std::string, std::shared_ptr<AnimatedTilesetEntry>> m_animated_ts_by_name;
    std::map<std::string, std::shared_ptr<AnimatedTilesetEntry>> m_animated_ts_by_name_orig;
    std::map<std::string, std::shared_ptr<AnimatedTilesetEntry>> m_animated_ts_by_ptr;
    std::map<std::string, std::shared_ptr<AnimatedTilesetEntry>> m_animated_ts_by_ptr_orig;
    std::map<std::pair<uint8_t, uint8_t>, std::shared_ptr<AnimatedTilesetEntry>> m_animated_ts;
    std::map<std::pair<uint8_t, uint8_t>, std::shared_ptr<AnimatedTilesetEntry>> m_animated_ts_orig;

    std::unordered_map<std::string, std::shared_ptr<PaletteEntry>> m_tileset_defaultpal;
    std::unordered_map<std::string, std::list<std::shared_ptr<PaletteEntry>>> m_tileset_pals;

    std::shared_ptr<TilesetEntry> m_intro_font;

    std::map<std::string, std::shared_ptr<BlocksetEntry>> m_blocksets_by_name;
    std::map<std::string, std::shared_ptr<BlocksetEntry>> m_blocksets_by_name_orig;
    std::map<std::pair<uint8_t, uint8_t>, std::shared_ptr<BlocksetEntry>> m_blocksets;
    std::map<std::pair<uint8_t, uint8_t>, std::shared_ptr<BlocksetEntry>> m_blocksets_orig;

    std::vector<std::shared_ptr<Room>> m_roomlist;
    std::vector<std::shared_ptr<Room>> m_roomlist_orig;
    std::map<std::string, std::shared_ptr<Room>> m_roomlist_by_name;

    std::map<std::string, uint16_t> m_room_constants;
    std::map<std::string, uint16_t> m_room_constants_orig;

    std::map<std::string, std::shared_ptr<Tilemap3DEntry>> m_maps;
    std::map<std::string, std::shared_ptr<Tilemap3DEntry>> m_maps_orig;
    std::vector<std::string> m_map_order;
    std::vector<std::string> m_map_order_orig;

    WarpList m_warps;
    WarpList m_warps_orig;

    std::map<std::string, std::shared_ptr<PaletteEntry>> m_room_pals_by_name;
    std::vector<std::shared_ptr<PaletteEntry>> m_room_pals;
    std::vector<std::shared_ptr<PaletteEntry>> m_room_pals_orig;
    std::vector<std::shared_ptr<PaletteEntry>> m_lava_palette;
    std::vector<std::shared_ptr<PaletteEntry>> m_lava_palette_orig;
    std::vector<std::shared_ptr<PaletteEntry>> m_warp_palette;
    std::vector<std::shared_ptr<PaletteEntry>> m_warp_palette_orig;
    std::shared_ptr<PaletteEntry> m_labrynth_lit_palette;

    RoomEffects m_room_effects;
    RoomEffects m_room_effects_orig;
    // Whether each routine holding a room effect was recognised when the project loaded.
    bool m_palette_anim_code = false;
    bool m_tile_anim_code = false;
    bool m_warp_pad_code = false;
    std::optional<RoomMusic> m_room_music;
    std::optional<RoomMusic> m_room_music_orig;
    std::string m_room_music_error;
    std::optional<TileSwapRules> m_tile_swap_rules;
    std::string m_tile_swap_rules_error;
    std::optional<RoomPaletteRules> m_room_palette_rules;
    std::optional<RoomPaletteRules> m_room_palette_rules_orig;
    std::string m_room_palette_rules_error;
    std::string m_room_transitions_error;
    std::optional<GameStateRules> m_game_state_rules;
    std::optional<GameStateRules> m_game_state_rules_orig;
    std::string m_game_state_rules_error;
    std::optional<NewGameRules> m_new_game_rules;
    std::optional<NewGameRules> m_new_game_rules_orig;
    std::string m_new_game_rules_error;

    Chests m_chests;
    Chests m_chests_orig;
    Doors m_doors;
    Doors m_doors_orig;
    TileSwaps m_gfxswaps;
    TileSwaps m_gfxswaps_orig;

    std::map<uint16_t, std::vector<TileSwapFlag>> m_gfxswap_flags;
    std::map<uint16_t, std::vector<TileSwapFlag>> m_gfxswap_flags_orig;
    std::map<uint16_t, std::vector<TileSwapFlag>> m_gfxswap_locked_door_flags;
    std::map<uint16_t, std::vector<TileSwapFlag>> m_gfxswap_locked_door_flags_orig;
    std::vector<TreeWarpFlag> m_gfxswap_big_tree_flags;
    std::vector<TreeWarpFlag> m_gfxswap_big_tree_flags_orig;
    std::set<uint16_t> m_shop_list;
    std::set<uint16_t> m_shop_list_orig;
    std::map<uint16_t, uint16_t> m_lifestock_sold_flags;
    std::map<uint16_t, uint16_t> m_lifestock_sold_flags_orig;
    std::set<uint16_t> m_big_tree_list;
    std::set<uint16_t> m_big_tree_list_orig;
    std::map<uint16_t, uint16_t> m_lantern_flag_list;
    std::map<uint16_t, uint16_t> m_lantern_flag_list_orig;
    // The rooms of the Life Stock and lantern flag tables in the order the game has them, so that a
    // write keeps it (an entry added since goes after them, by room)
    std::vector<uint16_t> m_lifestock_sold_flag_order;
    std::vector<uint16_t> m_lantern_flag_order;
};

} // namespace Landstalker

#endif // _ROOM_DATA_H_
