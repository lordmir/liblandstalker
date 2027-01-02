#ifndef _SPRITE_DATA_H_
#define _SPRITE_DATA_H_

#include <set>
#include <array>
#include <map>
#include <optional>
#include <string>
#include <vector>
#include <cstdint>
#include <landstalker/main/DataManager.h>
#include <landstalker/main/DataTypes.h>
#include <landstalker/rooms/Entity.h>
#include <landstalker/rooms/Flags.h>
#include <landstalker/behaviours/Behaviours.h>
#include <landstalker/behaviours/InputPlayback.h>
#include <landstalker/misc/Point.h>
#include <landstalker/main/StringData.h>
#include <landstalker/main/ImageBuffer.h>

namespace Landstalker {

class SpriteData : public DataManager
{
public:
	enum class FlagType
	{
		SPRITE_VISIBILITY
	};

	struct AnimationFlags
	{
		AnimationFlags();
		AnimationFlags(uint8_t packed);
		uint8_t Pack() const;
		bool IsDefault() const;
		bool operator==(const AnimationFlags& rhs) const;
		bool operator!=(const AnimationFlags& rhs) const;

		enum class IdleAnimationFrameCount
		{
			TWO_FRAMES = 0,
			ONE_FRAME = 1
		} idle_animation_frames;
		enum class IdleAnimationSource
		{
			USE_WALK_FRAMES = 0,
			DEDICATED = 1,
		} idle_animation_source;
		enum class JumpAnimationSource
		{
			USE_IDLE_FRAMES = 0,
			DEDICATED = 1,
		} jump_animation_source;
		enum class WalkAnimationFrameCount
		{
			FOUR_FRAMES = 0,
			TWO_FRAMES = 1,
		} walk_animation_frame_count;
		bool do_not_rotate;
		enum class TakeDamageAnimationSource
		{
			USE_IDLE_FRAMES = 0,
			DEDICATED = 1,
		} take_damage_animation_source;
		bool has_full_animations;
	};

	struct ItemProperties
	{
		uint8_t max_quantity;
		uint8_t verb;
		uint8_t equipment_index;
		uint16_t price;
		ItemProperties() : max_quantity(0), verb(12), equipment_index(0), price(0) {}
		ItemProperties(const std::array<uint8_t, 4>& elems);
		std::array<uint8_t, 4> Pack() const;
	};

	struct EnemyStats
	{
		uint8_t health;
		uint8_t defence;
		uint8_t attack;
		uint8_t gold_drop;
		uint8_t item_drop;
		enum class DropProbability : uint8_t
		{
			ONE_IN_64,
			ONE_IN_128,
			ONE_IN_256,
			ONE_IN_512,
			ONE_IN_1024,
			ONE_IN_2048,
			NO_DROP,
			GUARANTEED_DROP
		} drop_probability;
		static const std::unordered_map<DropProbability, std::string> DropProbabilityNames;
		EnemyStats() : health(0), defence(0), attack(0), gold_drop(0), item_drop(0), drop_probability(DropProbability::NO_DROP) {}
		EnemyStats(const std::array<uint8_t, 5>& elems);
		std::array<uint8_t, 5> Pack() const;
	};

	struct Hitbox
	{
		uint8_t base;
		uint8_t height;
		Hitbox() : base(0), height(0) {}
		Hitbox(uint8_t b, uint8_t h) : base(b), height(h) {}
	};

	// A Friday overlay-animation table (fridayanimNN.bin): the sprite starts at (start_x, start_y)
	// and is moved along a list of waypoints, one straight-line segment at a time. Encoding is a
	// [Y][X] header word pair, then per waypoint a [steps][X][Y] triple (the engine interpolates to
	// (x, y) over steps+1 = `frames` frames), terminated by a word with bit 15 set. All values are
	// big-endian words; note the header is Y-then-X while a waypoint is X-then-Y.
	struct FridayAnimation
	{
		struct Waypoint
		{
			uint16_t x = 0;       // target VDP sprite X
			uint16_t y = 0;       // target VDP sprite Y
			uint16_t frames = 1;  // frames spent moving to (x, y); stored on disk as frames-1
		};
		uint16_t start_x = 0;
		uint16_t start_y = 0;
		std::vector<Waypoint> waypoints;

		FridayAnimation() = default;
		// Decodes a raw table; a truncated/empty blob yields an empty path.
		explicit FridayAnimation(const ByteVector& bytes);
		// Re-encodes to the on-disk form, always terminated by 0xFFFF.
		ByteVector Serialise() const;
	};

	// A room has 3 shared sprite-palette VDP slots: palette 1's low (colours 2-7) and high
	// (colours 8-14) halves, and palette 3's low half (its high half belongs to the HUD).
	// An entity's Entity::GetPalette() (0=Room, 1=Sprite Lo/Hi, 2=Player, 3=Sprite Lo+HUD)
	// selects which of these it draws into (gamelogic\spritefuncs3.asm GetSpritePalette).
	enum class SpritePaletteSlot
	{
		Palette1Low,
		Palette1High,
		Palette3Low
	};

	// Two entities in one room whose GetPalette() targets the same physical slot but with
	// different palette data: whichever loads second overwrites the other's colours in-game
	// (spritefuncs3.asm _conflict beeps a debug alarm, then overwrites anyway).
	struct PaletteSlotClash
	{
		SpritePaletteSlot slot;
		std::size_t first;   // index into the entities vector passed to FindPaletteClashes
		std::size_t second;
	};

	struct SpriteMetadata
	{
		unsigned int frame_width = 0;
		unsigned int frame_height = 0;
		unsigned int frame_count = 0;
		Point origin;
		AnimationFlags animation_flags;
		Hitbox hitbox;
		unsigned int max_tile_count = 0;
		std::vector<int> compressed_frames;
		// Each frame's VDP pieces (SpriteFrame::GetSubSpriteCount), in frame order: derived from
		// the frames, so written but never read back (the game's BuildSpritePieces emits at most 8)
		std::vector<int> frame_pieces;
		std::map<std::string, std::vector<int>> animations;
	};

	struct EntityMetadata
	{
		// The sprite graphics the entity's SpriteGfxIdxLookup entry names (GetSpriteName).
		std::string sprite;
		std::optional<std::string> low_palette = std::nullopt;
		std::optional<std::string> high_palette = std::nullopt;
		std::optional<uint8_t> talk_sfx = std::nullopt;
		std::optional<ItemProperties> item_properties = std::nullopt;
		std::optional<EnemyStats> enemy_stats = std::nullopt;
	};

	SpriteData(const std::filesystem::path& asm_file);
	SpriteData(const Rom& rom);

	virtual ~SpriteData();

	void UseAssemblyPaths(const std::filesystem::path& source);
	virtual bool Save(const std::filesystem::path& dir);
	virtual bool Save();

	virtual bool HasBeenModified() const;
	virtual void RefreshPendingWrites(const Rom& rom);

	static std::wstring GetEntityDisplayName(uint8_t id);
	static std::wstring GetSpriteDisplayName(uint8_t id);
	std::wstring GetSpriteAnimationDisplayName(uint8_t id, const std::string& name) const;
	std::wstring GetSpriteFrameDisplayName(uint8_t id, const std::string& name) const;
	// As GetSpriteFrameDisplayName, but annotated with the frame's role within a specific
	// animation, e.g. "<name> [Walk NE 2]". Frames past the animation's expected length, or
	// in an animation slot with no recognised role, are tagged "[Unused N]".
	std::wstring GetSpriteAnimationFrameDisplayName(uint8_t id, uint8_t anim_id, int frame_pos, const std::string& name) const;
	static std::wstring GetSpriteLowPaletteDisplayName(uint8_t id);
	static std::wstring GetSpriteHighPaletteDisplayName(uint8_t id);
	static std::wstring GetBehaviourDisplayName(int behav_id);
	SpriteMetadata GetSpriteMetadata(uint8_t id) const;
	std::string GetSpriteMetadataYaml(uint8_t id) const;

	// A single image holding every unique frame the sprite's animations reference, laid out in a
	// uniform grid. Every cell is the same size (the union bounding box of all frames) and each
	// frame is aligned so its origin lands on the shared origin, so cells line up when flipped
	// through animations. Cells follow the same frame order GetSpriteMetadataYaml() indexes, so the
	// YAML's per-animation frame indices map to sheet cells row-major.
	struct SpriteSheet
	{
		ImageBuffer image;    // palette index 0; supply the sprite palette when writing to PNG
		int columns = 0;
		int rows = 0;
		int cell_width = 0;
		int cell_height = 0;
		Point origin;         // position of the shared origin within every cell
		unsigned int frame_count = 0;
	};
	// columns <= 0 chooses a square-ish grid.
	SpriteSheet MakeSpriteSheet(uint8_t id, int columns = 0) const;

	// The palette the editor shows this sprite with: the first entity that uses it supplies the
	// palette, otherwise the default sprite palette. Matches the sprite/entity preview panes.
	std::shared_ptr<Palette> GetSpriteDisplayPalette(uint8_t id) const;

	enum class SpriteSheetResult { Written, NoFrames, ImageWriteFailed, MetadataWriteFailed };
	// Writes sprite `id`'s uniform-cell sheet (MakeSpriteSheet, `columns` per row) to png_path using
	// `palettes`, and a sibling .yaml holding `prefix_yaml` (e.g. entity metadata; may be empty), the
	// sprite metadata, and the sheet's grid layout so a frame index maps to a cell row-major.
	SpriteSheetResult WriteSpriteSheet(uint8_t id, const std::filesystem::path& png_path,
		const std::vector<std::shared_ptr<Palette>>& palettes, int columns = 8,
		const std::string& prefix_yaml = std::string()) const;

	EntityMetadata GetEntityMetadata(uint8_t id, std::shared_ptr<StringData> sd) const;
	// One entity's metadata as a block keyed by its display name (display names need not be
	// unique), e.g.
	//   Orc 1:
	//     entity_id: 4  # Orc 1
	//     sprite: SpriteGfx019        # the SpriteGfxIdxLookup entry (for an item, see below)
	//     low_palette: LowSpritePal003  # a GetLoPalette name; omitted if the entity has none
	//     high_palette: HiSpritePal001  # a GetHiPalette name; omitted if the entity has none
	//     talk_sfx: 70  # a sound id; omitted when 0 (none)
	//     item_properties: {use_verb, equipment_index, max_quantity, price}  # items only
	//     enemy_stats: {health, attack, defence, gold_drop, item_drop, item_drop_probability}  # enemies only
	// Numbers are written in decimal, with a comment naming what they refer to. sd is required.
	// An item's sprite is its SpriteGfxIdxLookup entry, which the game uses only through
	// LookupSpriteGfxIndex (InitSpawnedSprite and the script actions that change a sprite's
	// type). An item placed in a room is drawn with GetEntitySpawnRules()->item_sprite instead
	// (InitialiseSprites never looks it up), so changing an item's sprite does not change how
	// room-placed items look. In the retail releases the two agree for every item.
	std::string GetEntityMetadataYaml(uint8_t id, std::shared_ptr<StringData> sd) const;
	// Applies a GetEntityMetadataYaml() block to existing entity `id` (whatever its entity_id
	// says, so a block can be copied onto another entity). The YAML may hold several top-level
	// blocks (as the sprite-sheet export writes) - the one carrying "entity_id" is used.
	// It merges: a key that is absent keeps the entity's value, so a partial block changes only
	// what it gives, and within item_properties and enemy_stats an absent field keeps its value.
	// To remove something give it as null or "none": low_palette/high_palette (the entity then has
	// no such palette), talk_sfx (0 does the same) and enemy_stats (the entity is then not an enemy;
	// giving enemy_stats makes it one). Applying the block GetEntityMetadataYaml emitted therefore
	// changes nothing.
	// Each value may be given as emitted or as a number: sprite as a sprite name or id, palettes
	// as a name or an index into GetLoPalette/GetHiPalette (-1 meaning none),
	// item_drop_probability as a number or its DropProbabilityNames name. Numbers may be hex.
	// Refuses (returns false, changing nothing, with the reason in error if given) a block that
	// does not parse, has an unknown key or a key given twice in one map, a value out of range or
	// of the wrong kind, names an unknown sprite or palette, gives item_properties to a non-item,
	// or gives talk_sfx without sd.
	bool ApplyEntityMetadataYaml(uint8_t id, const std::string& yaml_data, std::shared_ptr<StringData> sd,
		std::string* error = nullptr);
	// Every entity (GetEntityIds order) as one document. Display names are not unique (e.g. the
	// several "Large Grey Spiked Ball" entities), so the blocks cannot be the keys of one map;
	// instead "entities" is a sequence whose every element is exactly the GetEntityMetadataYaml
	// block of one entity:
	//   entities:
	//     - Nigel:
	//         entity_id: 0  # Nigel
	//         sprite: SpriteGfx000
	//         ...
	//     - Old Man:
	//         entity_id: 1  # Old Man
	//         ...
	std::string GetEntitiesMetadataYaml(std::shared_ptr<StringData> sd) const;
	// Applies a GetEntitiesMetadataYaml() document, all or nothing. Each element must be a block
	// whose entity_id names an existing entity, at most once; entities it does not list are left
	// alone. Unlike ApplyEntityMetadataYaml, each block is the entity's complete description: a key
	// it omits means what GetEntityMetadataYaml's omitting it means (no palette, talk_sfx 0, not an
	// enemy), and sprite, item_properties (for an item) and every item_properties/enemy_stats field
	// are required. So the document means the same to any reader, whatever the project held
	// before. Refuses (returns false, changing nothing, with the reason in error if given) anything
	// ApplyEntityMetadataYaml refuses, a missing required key, an unknown or repeated entity_id, or
	// a document that is not a map holding just "entities".
	bool ApplyEntitiesMetadataYaml(const std::string& yaml_data, std::shared_ptr<StringData> sd,
		std::string* error = nullptr);

	// The sprite graphics id is a byte, and the animation offset table the game indexes is
	// dense from 0, so sprites can be appended, moved or removed but never left with a gap.
	static constexpr std::size_t MAX_SPRITES = 256;

	// Sprite, animation and frame names all become assembly labels, so a name is only usable
	// if nothing of any of those kinds already carries it.
	static bool IsValidSpriteName(const std::string& name);
	bool IsSpriteNameInUse(const std::string& name) const;
	// Appends a sprite in the next free id, complete with the one animation, one frame and
	// one 1x1 subsprite a sprite needs to be drawable. Returns the new id, or nullopt if the
	// name is unusable or the id space is full.
	std::optional<uint8_t> AddSprite(const std::string& name);
	bool RenameSprite(uint8_t id, const std::string& new_name);
	// Exchanges the content of two sprite ids - each sprite's animations, frames, max tile count,
	// dimensions, flags and labels - while leaving the entity-to-sprite lookup untouched, so
	// the two sprites swap places in every entity that draws them. This "move by content" is
	// deliberately unlike a reference-renumbering reorder. Note that the disassembly's SpriteB_
	// constants name graphics ids by value; like any reorder, this changes which sprite an id
	// (and therefore such a constant) resolves to, and neither approach rewrites sprites.inc.
	bool SwapSprites(uint8_t a, uint8_t b);
	// A DeleteSprite refuses while any entity points at the sprite; GetEntitiesFromSprite
	// names them so a caller can warn first.
	bool IsSpriteUsedByEntities(uint8_t id) const;
	// Removes a sprite together with its animations and frames, pulling every higher id down
	// by one and renumbering their references. Refuses while an entity still points at it,
	// and refuses to remove the last remaining sprite. Not undoable.
	bool DeleteSprite(uint8_t id);
	// Recreates a sprite from the YAML produced by GetSpriteMetadataYaml plus the frame
	// binaries it names, appending it under new_name. frame_dir is where the .frm files sit.
	// Returns the new id, or nullopt on any failure (bad name, unreadable frames, full).
	std::optional<uint8_t> ImportSprite(const std::string& new_name, const std::string& yaml_data,
		const std::filesystem::path& frame_dir);

	enum class SpriteSheetImportResult
	{
		Success,
		BadName,        // new_name is invalid or already taken
		YamlMissing,    // the metadata YAML does not exist
		YamlInvalid,    // the YAML could not be parsed, or lacks a "spritesheet" block
		PngMissing,     // the image the YAML names does not exist
		PngUnreadable,  // libpng could not decode the file
		PngNotIndexed,  // the PNG is not a colour-indexed (palette) image
		PngWrongSize,   // the PNG is not columns*cell_width x rows*cell_height
		PngBadColour,   // a pixel index exceeds 15 (sprites are 4bpp)
		FrameTooComplex,// a cell needs more than the 8 hardware subsprites to represent
		NoFrames,       // frame_count resolved to zero
		IdSpaceFull     // no free sprite id
	};
	// Appends a new sprite built from an already-decoded indexed image plus explicit grid geometry
	// (rather than a YAML): `pixels` is row-major one index per pixel, `img_width` x `img_height`;
	// the first `frame_count` cells of a cell_width x cell_height grid (row-major) each become a
	// frame, with pixels placed relative to `origin`. The sprite gets one animation walking every
	// frame. Used by the interactive import dialog. Returns the new id or nullopt with `result` set.
	// Everything an import dialog and the pixel import need from a sprite-sheet YAML: grid geometry
	// to seed the controls plus the animations and metadata to restore. yaml-free so the editor
	// need not link it.
	struct SpriteSheetInfo
	{
		bool found = false;                        // a "spritesheet" block was present
		int cell_width = 0;
		int cell_height = 0;
		int frame_count = 0;                       // -1 (or 0) when the YAML did not pin it
		int origin_x = 0;
		int origin_y = 0;
		std::vector<std::string> animation_names;  // for display; parallel to `animations`
		std::vector<std::vector<int>> animations;  // frame index lists, empty => one all-frames anim
		uint16_t max_tile_count = 0;               // 0 => derive from the frames
		bool has_hitbox = false;
		uint8_t hitbox_base = 0;
		uint8_t hitbox_height = 0;
		bool has_flags = false;
		AnimationFlags flags;
	};
	// Reads the geometry, animations and metadata from a sprite-sheet YAML. Returns false (leaving
	// `out.found` false) when the file is missing or has no spritesheet block.
	static bool ReadSpriteSheetInfoText(const std::string& yaml, SpriteSheetInfo& out);
	static bool ReadSpriteSheetInfo(const std::filesystem::path& yaml_path, SpriteSheetInfo& out);

	std::optional<uint8_t> ImportSpriteSheetPixels(const std::string& new_name,
		const std::vector<uint8_t>& pixels, int img_width, int img_height,
		int cell_width, int cell_height, int frame_count, const Point& origin,
		const SpriteSheetInfo& info, SpriteSheetImportResult& result);
	// As ImportSpriteSheetPixels, but replaces an existing sprite in place from a decoded image and
	// explicit geometry: its frames, animations and metadata are rebuilt while its id, name, display
	// label and entity links are kept. Returns false with `result` set on failure.
	bool ImportSpriteSheetIntoExistingPixels(uint8_t id, const std::vector<uint8_t>& pixels,
		int img_width, int img_height, int cell_width, int cell_height, int frame_count,
		const Point& origin, const SpriteSheetInfo& info, SpriteSheetImportResult& result);

	// Applies the metadata (max tile count, hitbox, animation flags) from a GetSpriteMetadataYaml() block to
	// an existing sprite, leaving its frames and animations untouched. The YAML may hold several
	// top-level blocks (as the sprite-sheet export writes) - the one carrying "sprite_id" is used.
	// The other keys GetSpriteMetadataYaml writes (sprite_id, frame_*, origin, compressed_frames, frame_pieces,
	// animations) describe the frames and are not applied. An absent key, or an absent field within
	// hitbox or animation_flags, keeps the sprite's value. hitbox is scaled as emitted
	// (base = Hitbox::base / 8, height = Hitbox::height / 16), so base must be a multiple of 1/8
	// and height of 1/16.
	// Refuses (returns false, changing nothing, with the reason in error if given) a block that
	// does not parse, has an unknown key or a key given twice in one map, or a value out of
	// range or of the wrong kind (idle_frame_count 1 or 2, walk_frame_count 2 or 4).
	// ImportSprite and ReadSpriteSheetInfo read max_tile_count, hitbox and animation_flags the
	// same way and fail on the same values; having no sprite to keep values from, they give an
	// absent max_tile_count or hitbox dimension 0 and an absent animation_flags field its
	// AnimationFlags() default, which is the game's default, $01.
	bool ApplySpriteMetadataYaml(uint8_t id, const std::string& yaml_data, std::string* error = nullptr);

	// --- Entity management ---
	// An entity is a {type -> sprite graphics} entry the game resolves by a linear search, so
	// entity ids need be neither dense nor contiguous. Items occupy the fixed range 0xC0..0xFE
	// (GetSpriteFromEntity maps them all to the item-box sprite) and cannot be added, moved or
	// deleted here - the 0xC0 boundary is the only thing that makes an entity an item.
	static constexpr uint8_t FIRST_ITEM_ENTITY = 0xC0;
	// An entity's speed index is three bits.
	static constexpr std::size_t SPEED_INDICES = 8;
	// The number of EnemyStats::DropProbability values (a 3-bit index).
	static constexpr std::size_t DROP_PROBABILITY_COUNT = 8;
	// The length of the fall step table (FallAcceleration), which a 5-bit fall count clamped to
	// 16 indexes (ProcessGravity).
	static constexpr std::size_t FALL_STEP_COUNT = 17;
	// Item ids (an item entity's type - FIRST_ITEM_ENTITY) are six bits.
	static constexpr std::size_t ITEM_ID_COUNT = 0x100 - FIRST_ITEM_ENTITY;
	// The entries in ArmourDefence (a fixed run of words in the code): entry 0 for any armour
	// but the breastplates, then one per breastplate.
	static constexpr std::size_t ARMOUR_DEFENCE_COUNT = 5;
	// The length of each item list UpdateEquipPal scans (SwordPalSwapIdx and ArmourPalSwapIdx,
	// each a fixed run of bytes in the code).
	static constexpr std::size_t EQUIP_PALETTE_ITEMS = 6;
	std::size_t GetEntityCount() const;
	// The entity ids in use, in ascending order.
	std::vector<uint8_t> GetEntityIds() const;
	// Lowest free non-item id, or nullopt when 0x00..0xBF are all taken.
	std::optional<uint8_t> GetFreeEntityId() const;
	// Appends a non-item entity at the lowest free id, pointing at sprite_id with the given
	// palette indices (-1 for none). Returns the new id, or nullopt if sprite_id is not a
	// sprite or no free id remains.
	std::optional<uint8_t> AddEntity(uint8_t sprite_id, int lo_palette, int hi_palette);
	// True while some room places an entity of this type; GetRoomsUsingEntity names them so a
	// delete can refuse and explain.
	bool IsEntityUsedInRooms(uint8_t id) const;
	std::vector<uint16_t> GetRoomsUsingEntity(uint8_t id) const;
	// Removes a non-item entity together with everything keyed to its id: the sprite lookup,
	// palette lookups, enemy stats, talk sfx (which lives in StringData) and display label.
	// Refuses for items and for any entity a room still uses.
	bool DeleteEntity(uint8_t id, const std::shared_ptr<StringData>& strings);
	// Exchanges everything keyed to two non-item entity ids while leaving room references
	// untouched: the rooms keep their type bytes, but the two entities swap sprite, palettes,
	// enemy stats, talk sfx and label. Refuses if either id is an item. This "move by content"
	// is deliberately unlike the sprite/tileset reorder, which renumbers references instead.
	bool SwapEntities(uint8_t a, uint8_t b, const std::shared_ptr<StringData>& strings);

	bool IsEntity(uint8_t id) const;
	bool IsSprite(uint8_t id) const;
	bool IsItem(uint8_t sprite_id) const;
	bool IsEntityItem(uint8_t entity_id) const;
	bool IsEntityEnemy(uint8_t entity_id) const;
	bool HasFrontAndBack(uint8_t id) const;
	bool CanRotate(uint8_t id) const;
	std::string GetSpriteName(uint8_t id) const;
	uint8_t GetSpriteId(const std::string& name) const;
	uint8_t GetSpriteFromEntity(uint8_t id) const;
	void SetEntitySprite(uint8_t entity, uint8_t sprite);
	bool EntityHasSprite(uint8_t id) const;
	std::vector<uint8_t> GetEntitiesFromSprite(uint8_t id) const;

	Hitbox GetSpriteHitbox(uint8_t id) const;
	Hitbox GetEntityHitbox(uint8_t id) const;
	void SetSpriteHitbox(uint8_t id, const Hitbox& hitbox);

	// Room-editor validation helpers mirroring engine limits that only manifest as debug-build
	// alarms (or, for the piece budget, not even that - see GetRoomSpritePieceUsage) in
	// gamelogic\spriterender.asm. The player is always sprite 0 and isn't part of a room's
	// entity list, but still shares both budgets below with every placed entity: the piece
	// budget looks up sprite 0's own default frame directly, while the VRAM budget instead
	// adds a flat reservation for it (the engine always reserves that regardless of room; the
	// same "look up sprite 0's real frame" approach would work there too, but the flat figure
	// is the one actually cited in the disassembly).
	std::vector<PaletteSlotClash> FindPaletteClashes(const std::vector<Entity>& entities) const;
	// Sprite tiles stream into a fixed VRAM window from $03A8; the player always reserves a
	// flat 44 ($2C) tiles there, entities with Entity::IsTileCopySet() reuse another sprite's
	// already-loaded tiles instead of consuming new VRAM, everyone else adds their default
	// frame's tile count (spriterender.asm _roomLoadSprite/_newVram/_bumpVram). Overflowing
	// $04F4 (332 tiles from the base) beeps 11 times in a debug build (_chkOverflow).
	static constexpr int SPRITE_VRAM_BUDGET_TILES = 0x04F4 - 0x03A8;
	static constexpr int PLAYER_FIXED_VRAM_TILES = 0x2C;
	int GetRoomSpriteVramTileUsage(const std::vector<Entity>& entities) const;
	// Each entity's current frame emits up to 8 VDP hardware-sprite "pieces" (SpriteFrame::
	// MAX_SUBSPRITES) into a fixed 64-slot table shared by every active entity (VDP sprites
	// 16-79; spriterender.asm ResetVdpSprites/BuildVdpSpriteEntry). Unlike the VRAM budget,
	// there is no debug alarm for this at all - it's an unbounded write that silently
	// corrupts adjacent VDP sprites/DMA queue data past the limit.
	static constexpr int SPRITE_PIECE_BUDGET = 64;
	int GetRoomSpritePieceUsage(const std::vector<Entity>& entities) const;

	bool SpriteFrameExists(const std::string& name) const;
	void DeleteSpriteFrame(const std::string& name);
	void AddSpriteFrame(uint8_t sprite_id, const std::string& name);

	bool SpriteAnimationExists(const std::string& name) const;
	void DeleteSpriteAnimation(const std::string& name);
	void AddSpriteAnimation(uint8_t sprite_id, const std::string& name);
	void MoveSpriteAnimation(uint8_t sprite_id, const std::string& name, int pos);

	void DeleteSpriteAnimationFrame(const std::string& animation_name, int frame_id);
	void InsertSpriteAnimationFrame(const std::string& animation_name, int frame_id, const std::string& name);
	void ChangeSpriteAnimationFrame(const std::string& animation_name, int frame_id, const std::string& name);
	void MoveSpriteAnimationFrame(const std::string& animation_name, int old_pos, int new_pos);

	uint32_t GetSpriteAnimationCount(uint8_t id) const;
	std::vector<std::string> GetSpriteAnimations(uint8_t id) const;
	std::vector<std::string> GetSpriteAnimations(const std::string& name) const;
	uint32_t GetSpriteFrameCount(uint8_t id) const;
	std::vector<std::string> GetSpriteFrames(uint8_t id) const;
	std::vector<std::string> GetSpriteFrames(const std::string& name) const;
	int GetSpriteFrameId(uint8_t sprite_id, const std::string& name) const;
	int GetDefaultEntityAnimationId(uint8_t id) const;
	int GetDefaultEntityFrameId(uint8_t id) const;
	int GetDefaultAbsFrameId(uint8_t sprite_id) const;
	std::shared_ptr<SpriteFrameEntry> GetDefaultEntityFrame(uint8_t id) const;
	std::shared_ptr<SpriteFrameEntry> GetSpriteFrame(const std::string& name) const;
	std::shared_ptr<SpriteFrameEntry> GetSpriteFrame(uint8_t id, uint8_t frame) const;
	std::shared_ptr<SpriteFrameEntry> GetSpriteFrame(uint8_t id, uint8_t anim, uint8_t frame) const;
	std::shared_ptr<SpriteFrameEntry> GetSpriteFrame(const std::string& anim_name, uint8_t frame) const;
	// Computes the minimum-waste subsprite layout for the named frame (the same cover the sheet
	// import uses, capped at 6 subsprites) from its current pixels. Returns nullopt if the frame does
	// not exist, is empty, or cannot be covered within the cap. The frame itself is left untouched -
	// the caller applies the layout (e.g. through the editor, so the change is undoable).
	std::optional<std::vector<SpriteFrame::SubSprite>> ComputeOptimalSubsprites(const std::string& frame_name);
	uint32_t GetSpriteAnimationFrameCount(uint8_t id, uint8_t anim_id) const;
	uint32_t GetSpriteAnimationFrameCount(const std::string& name) const;
	std::vector<std::string> GetSpriteAnimationFrames(uint8_t id, uint8_t anim_id) const;
	std::vector<std::string> GetSpriteAnimationFrames(const std::string& anim) const;
	std::vector<std::string> GetSpriteAnimationFrames(const std::string& name, uint8_t anim_id) const;
	AnimationFlags GetSpriteAnimationFlags(uint8_t id) const;
	void SetSpriteAnimationFlags(uint8_t id, const AnimationFlags& flags);
	// The number of VRAM tiles reserved for the sprite: it must be at least the tile count of the
	// sprite's largest frame. Stored raw (not a fractional unit).
	uint16_t GetSpriteMaxTileCount(uint8_t id) const;
	void SetSpriteMaxTileCount(uint8_t id, uint16_t val);

	std::vector<Entity> GetRoomEntities(uint16_t room) const;
	void SetRoomEntities(uint16_t room, const std::vector<Entity>& entities);
	// The game indexes the room entity offset table by room number with no bounds check,
	// so the table has to cover every room even when the trailing ones have no entities.
	std::size_t GetRoomEntityTableSize() const;
	void SetRoomEntityTableSize(std::size_t rooms);
	// Renumbers the room-keyed entity and flag tables this manager owns. Go through
	// GameData::MoveRoom rather than calling this directly.
	void RemapRooms(const RoomIndexMap& mapping);
	std::vector<EntityFlag> GetEntityVisibilityFlagsForRoom(uint16_t room);
	void SetEntityVisibilityFlagsForRoom(uint16_t room, const std::vector<EntityFlag>& data);
	std::vector<OneTimeEventFlag> GetOneTimeEventFlagsForRoom(uint16_t room);
	void SetOneTimeEventFlagsForRoom(uint16_t room, const std::vector<OneTimeEventFlag>& data);
	std::vector<RoomClearFlag> GetMultipleEntityHideFlagsForRoom(uint16_t room);
	void SetMultipleEntityHideFlagsForRoom(uint16_t room, const std::vector<RoomClearFlag>& data);
	std::vector<RoomClearFlag> GetLockedDoorFlagsForRoom(uint16_t room);
	void SetLockedDoorFlagsForRoom(uint16_t room, const std::vector<RoomClearFlag>& data);
	std::vector<RoomClearFlag> GetPermanentSwitchFlagsForRoom(uint16_t room);
	void SetPermanentSwitchFlagsForRoom(uint16_t room, const std::vector<RoomClearFlag>& data);
	std::vector<SacredTreeFlag> GetSacredTreeFlagsForRoom(uint16_t room);
	void SetSacredTreeFlagsForRoom(uint16_t room, const std::vector<SacredTreeFlag>& data);

	const std::map<std::string, std::shared_ptr<PaletteEntry>>& GetAllPalettes() const;
	std::shared_ptr<PaletteEntry> GetPalette(const std::string& name) const;
	std::shared_ptr<Palette> GetSpritePalette(int lo, int hi = -1) const;
	std::shared_ptr<Palette> GetEntityPalette(uint8_t idx) const;
	void SetEntityPalette(uint8_t entity, int lo, int hi);
	std::pair<int, int> GetEntityPaletteIdxs(uint8_t idx) const;
	uint8_t GetLoPaletteCount() const;
	std::shared_ptr<PaletteEntry> GetLoPalette(uint8_t idx) const;
	uint8_t GetHiPaletteCount() const;
	std::shared_ptr<PaletteEntry> GetHiPalette(uint8_t idx) const;

	// Sprite low/high palettes are flat lists the entity palette LUT indexes. The LUT keeps the
	// low/high distinction in bit 7, so each list holds at most 128. Add/remove/swap edit these
	// lists the way the string editor edits strings; a swap exchanges colours in place, leaving
	// the entity references pointing where they point.
	static constexpr std::size_t MAX_SPRITE_PALETTES = 128;
	bool IsLoPaletteUsed(uint8_t index) const;
	bool IsHiPaletteUsed(uint8_t index) const;
	std::vector<uint8_t> GetEntitiesUsingLoPalette(uint8_t index) const;
	std::vector<uint8_t> GetEntitiesUsingHiPalette(uint8_t index) const;
	std::optional<uint8_t> AddLoPalette();
	std::optional<uint8_t> AddHiPalette();
	bool DeleteLoPalette(uint8_t index);
	bool DeleteHiPalette(uint8_t index);
	bool SwapLoPalettes(uint8_t a, uint8_t b);
	bool SwapHiPalettes(uint8_t a, uint8_t b);

	uint8_t GetProjectile1PaletteCount() const;
	std::shared_ptr<PaletteEntry> GetProjectile1Palette(uint8_t idx) const;
	uint8_t GetProjectile2PaletteCount() const;
	std::shared_ptr<PaletteEntry> GetProjectile2Palette(uint8_t idx) const;

	ItemProperties GetItemProperties(uint8_t entity_index) const;
	void SetItemProperties(uint8_t entity_index, const ItemProperties& props);
	EnemyStats GetEnemyStats(uint8_t entity_index) const;
	void SetEnemyStats(uint8_t entity_index, const EnemyStats& stats);
	void ClearEnemyStats(uint8_t entity_index);

	// The raw item-menu inventory layout (InventoryItems) and equip-menu layout
	// (EquipInventoryLayout) tables. Both are still stored and edited as opaque byte
	// blobs; no structured accessors exist yet.
	const ByteVector& GetInventoryItems() const;
	void SetInventoryItems(const ByteVector& data);
	const ByteVector& GetEquipInventoryLayout() const;
	void SetEquipInventoryLayout(const ByteVector& data);

	// The input playback table (InputPlayback, playbackinput.asm), as its bytes: each sequence's
	// buttons+timer byte pairs, then $80 (a timer $FE holds); without the $FF that pads the table.
	// The ROM and the disassembly are written from these bytes.
	const ByteVector& GetInputPlayback() const;
	void SetInputPlayback(const ByteVector& data);
	// The same table as sequences of steps (InputPlayback.h), each named as SetInputPlaybackTable or
	// ApplyInputPlaybackYaml last named it, else by its C_INPUT_SCRIPT label (DoorSE, Lock...), else
	// not. Throws, saying why, if the bytes aren't such a table (InputPlayback::FromBytes).
	InputPlayback::Table GetInputPlaybackTable() const;
	// Replaces the table (its bytes, and the sequences' names). Refuses (false, changing nothing,
	// with the reason in error if given) what InputPlayback::Validate(table, true) rejects (the
	// bytes are what the ROM and the disassembly hold, so a timer of 128 is refused too) and a
	// table shorter than GetInputPlaybackUses' sequences need.
	bool SetInputPlaybackTable(const InputPlayback::Table& table, std::string* error = nullptr);
	// What the game's code plays and tests (InputPlayback::Uses), read from it: nullopt if the code
	// (PlaybackInput, ProcessControlScript, the door, ice, recoil, death, rescue, lock and stun code;
	// RomLabels::Sprites::PLAYBACK_INPUT_CODE) isn't the code this library knows, when the project
	// was loaded (a modified ROM or disassembly); GetInputPlaybackUsesError says which. Read only:
	// ApplyInputPlaybackYaml takes the YAML's, but the ROM and the disassembly can't be written
	// while they differ from the code's (the code can't be written, and the change would be lost).
	const std::optional<InputPlayback::Uses>& GetInputPlaybackUses() const;
	const std::string& GetInputPlaybackUsesError() const;
	// The table and the uses as YAML (InputPlayback::ToYaml), each sequence's comment naming what
	// plays it: the uses, and the behaviour scripts (B<id>) with a PlaybackInput of it (a parameter
	// of $80 or more plays sequence 0, PlaybackInput's ext.w) or a LockPlayerInput (uses.lock).
	// Without uses (GetInputPlaybackUses nullopt), no "uses" key. Throws as GetInputPlaybackTable.
	std::string GetInputPlaybackYaml() const;
	// Replaces the table and the uses with the YAML's. Refuses (false, changing nothing, with the
	// reason in error if given) what InputPlayback::FromYaml or SetInputPlaybackTable refuse.
	bool ApplyInputPlaybackYaml(const std::string& yaml, std::string* error = nullptr);
	// Why the ROM or the disassembly can't be written with the table and the uses (the table's
	// bytes aren't a table, or the uses differ from the code's, naming the key and both values),
	// or nullopt.
	std::optional<std::string> CheckInputPlaybackWrite() const;

	// The 15 Friday overlay-animation waypoint tables (FridayAnimation1..15). Each is stored as
	// an opaque byte blob; no structured accessors exist yet. The count is fixed by the engine.
	static constexpr std::size_t NUM_FRIDAY_ANIMATIONS = 15;
	std::size_t GetFridayAnimationCount() const;
	const ByteVector& GetFridayAnimation(std::size_t index) const;
	void SetFridayAnimation(std::size_t index, const ByteVector& data);
	// The same tables decoded to / from their waypoint-path structure.
	FridayAnimation GetFridayAnimationPath(std::size_t index) const;
	void SetFridayAnimationPath(std::size_t index, const FridayAnimation& path);

	// The sword/armour damage-modifier constants (damage.inc / ChargedSwordBoost + ArmourDefence).
	// Each is a 16-bit fixed-point value; divide by 256.0 for the fractional multiplier. Keyed by
	// the disassembly's equ names (e.g. MAGIC_SWORD_BOOST). In ASM mode these come from damage.inc;
	// in ROM mode from the two data tables (four sword boosts, then five armour defences).
	const std::map<std::string, uint16_t>& GetDamageConstants() const;
	void SetDamageConstants(const std::map<std::string, uint16_t>& constants);
	uint16_t GetDamageConstant(const std::string& name) const;
	void SetDamageConstant(const std::string& name, uint16_t value);

	// The rules InitialiseSprites (loadroomsprites.asm) applies as it spawns a room's
	// entities, which the game keeps as instruction operands and a small table inside the
	// code rather than as data. Sprites are graphics ids, as GetSpriteName names them.
	// Animations and frames are counted as GetSpriteFrame(sprite, animation, frame) counts
	// them; the game stores them times four (AnimationIndex and AnimationFrame are offsets
	// into tables of longs), which is why some values below can only be multiples.
	struct EntitySpawnRules
	{
		// A pose given to every entity drawn with one sprite, in place of the animation its
		// facing and the animation flags offset select.
		struct SpawnPose
		{
			uint8_t animation = 0;
			uint8_t frame = 0;
			// Whether the sprite is still mirrored by its facing, as other sprites are
			// (unless their animation flags forbid it). If not, it is never mirrored.
			bool flip_with_facing = true;

			bool operator==(const SpawnPose& rhs) const
			{
				return animation == rhs.animation && frame == rhs.frame && flip_with_facing == rhs.flip_with_facing;
			}
			bool operator!=(const SpawnPose& rhs) const { return !(*this == rhs); }
		};

		// The speed for each speed index (bits 0-2 of an entity's byte 2). The game reads a
		// six-byte table (SpeedLUT); indices 6 and 7 read past its end into the opcode word of
		// the instruction after it, tst.b (a2) = $4A12, so they are 74 and 18 in every
		// release. Only indices 0-5 can be changed.
		std::array<uint8_t, SPEED_INDICES> speeds = {};
		// Entity types from this one up are items: item id = type - first_item_type (the cmpi.b
		// and subi.b that open the item branch). Read-only: see CheckEntitySpawnRules.
		uint8_t first_item_type = 0;
		// Every item entity is drawn with this sprite (SpriteGfxIdxLookup is not consulted),
		// in the pose its item id (type - FIRST_ITEM_ENTITY) selects:
		//   animation = (id & item_animation_mask) >> item_animation_shift
		//   frame     = id & item_frame_mask
		// It is mirrored by bit 6 of the entity's byte 0 (its facing), whatever its
		// animation flags say.
		uint8_t item_sprite = 0;
		uint8_t item_animation_mask = 0;
		uint8_t item_animation_shift = 0;
		uint8_t item_frame_mask = 0;
		// A chest whose flag says it is open shows frame chest_opened_frame of the animation
		// its facing selects, and takes chest_opened_size and chest_opened_height in place of
		// its SpriteDimensionsLookup entry. Wide-sprite centring then follows from that size,
		// as for any sprite.
		uint8_t chest_sprite = 0;
		uint8_t chest_opened_frame = 0;
		uint8_t chest_opened_size = 0;
		uint8_t chest_opened_height = 0;
		// A sprite whose size (from SpriteDimensionsLookup) is at least wide_min_size is moved
		// wide_offset pixels along +X and +Y (SubX and SubY), to centre it on its cells.
		uint8_t wide_min_size = 0;
		uint8_t wide_offset = 0;
		// animation_offset is added to the animation the facing selects for a sprite whose
		// packed animation flags (AnimationFlags::Pack) equal animation_offset_flags exactly.
		uint8_t animation_offset_flags = 0;
		uint8_t animation_offset = 0;
		// Keyed by sprite. These take the place of the facing animation and of
		// animation_offset.
		std::map<uint8_t, SpawnPose> spawn_poses;
		// The item drop chance for each EnemyStats::DropProbability index (an enemy's
		// item_drop_probability), from the word table ItemDropProbabilityLookup that
		// GetEnemyStats (loadroomsprites.asm) copies into the enemy's ItemDropProbability.
		// On death the enemy drops its item with chance 1 in N (a random number scaled into
		// [0, N) must be 0), so 1 always drops and 0 never does; otherwise it drops its gold.
		// The value 1 together with zero gold also marks a permanent hostile (trees, spiked
		// balls, the respawning ghosts): combat.asm, collision.asm and spritebehaviours.asm
		// compare ItemDropProbability against 1 for that, so an index whose chance is 1 means
		// that to every enemy with no gold.
		std::array<uint16_t, DROP_PROBABILITY_COUNT> item_drop_chances = {};
		// The behaviour scripts the entities load (_setBehaviour and _loadBehaviour). An item
		// whose behaviour's low byte (byte 7 of its room entry) is 0 loads item_behaviour
		// instead (move.b 1(a2),d2 / bne.s / move.w #BHVS_ITEM,d2): the test ignores the
		// index's two high bits. Each entity that loads stagger_behaviour (cmpi.w #1,d0) has the
		// phase stagger subtracted from its BehavParam, the byte after its script's first
		// command byte; the stagger, cleared as the room loads, then becomes
		// (stagger + stagger_step) & stagger_mask (addq.b #3 and andi.b #$0F on
		// g_BehavPhaseStagger). Entities count in room order. The scripts are ids
		// 0 .. Behaviours::MAX_SCRIPTS - 1; stagger_step is an addq count, 1-8.
		uint16_t item_behaviour = 0;
		uint16_t stagger_behaviour = 0;
		uint8_t stagger_step = 0;
		uint8_t stagger_mask = 0;
		// An item entity of item id life_stock_item is moved off screen (X = $7F) while the
		// player's maximum health is at least life_stock_max_health, or once its room's
		// Life Stock is sold (cmpi.b #ITM_LIFESTOCK,d0 / cmpi.w #$62FF,(Player_MaxHealth).l /
		// bcc.s _hideLifestock). Any other item entity is moved off screen when the room
		// already places as many of the same item as GetRemainingItemAllowedCount allows, except
		// in room item_limit_exempt_room (cmpi.w #ROOM_PALACE_STAIRCASE,(g_CurrentRoom).l).
		uint8_t life_stock_item = 0;
		uint16_t life_stock_max_health = 0;
		uint16_t item_limit_exempt_room = 0;
		// As the room loads, a sprite placed where another already stands whose graphic as it
		// spawned is overlap_parking_sprite is moved off screen (InitSpritePositions, after the
		// failed ValidateSpritePosition: cmpi.b #SpriteB_Ghost,InitSpriteGraphic(a1) on the
		// sprite in the way, then jsr (j_MoveSpriteOffscreen).l on the one being placed).
		uint8_t overlap_parking_sprite = 0;
		// A Life Stock kept for want of a sold flag (CheckIfLifestockSold's carry) sounds an alarm
		// in the game's debug mode (tst.w (DebugModeEnable).w; bmi.s _setBehaviour): sound
		// life_stock_alarm_sound (trap #0), then a frame's wait (WaitUntilVBlank),
		// life_stock_alarm_beeps times (move.w #beeps - 1,d7; dbf: 1-65536).
		uint32_t life_stock_alarm_beeps = 0;
		uint16_t life_stock_alarm_sound = 0;
		// As the room loads, a flag pass that ends the list (CheckFlagsToHideMultipleSprites, the
		// cleared room's entities, and CheckLockedDoorSpriteFlags, an opened sprite door: both
		// _checkAndHide in roomspriteflags.asm) writes $FFFF over the X:Y of the slot its entry
		// names, and with this every later slot's too up to the table's 16th (the FIX_SPRITE_HIDE
		// build option: the US, European, German and French releases). Without it (the Japanese
		// release and the beta) the later slots keep their sprites behind the end, which a spawn
		// into the end slot (FindFreeSpriteSlot, InitSpawnedSprite) brings back. Read-only: it is
		// the code's shape.
		bool flag_hides_clear_later_slots = true;

		bool operator==(const EntitySpawnRules& rhs) const
		{
			return item_behaviour == rhs.item_behaviour && stagger_behaviour == rhs.stagger_behaviour &&
				flag_hides_clear_later_slots == rhs.flag_hides_clear_later_slots &&
				life_stock_alarm_beeps == rhs.life_stock_alarm_beeps && life_stock_alarm_sound == rhs.life_stock_alarm_sound &&
				life_stock_item == rhs.life_stock_item && life_stock_max_health == rhs.life_stock_max_health &&
				item_limit_exempt_room == rhs.item_limit_exempt_room && overlap_parking_sprite == rhs.overlap_parking_sprite &&
				stagger_step == rhs.stagger_step && stagger_mask == rhs.stagger_mask &&
				speeds == rhs.speeds && first_item_type == rhs.first_item_type && item_sprite == rhs.item_sprite &&
				item_animation_mask == rhs.item_animation_mask && item_animation_shift == rhs.item_animation_shift &&
				item_frame_mask == rhs.item_frame_mask && chest_sprite == rhs.chest_sprite &&
				chest_opened_frame == rhs.chest_opened_frame && chest_opened_size == rhs.chest_opened_size &&
				chest_opened_height == rhs.chest_opened_height && wide_min_size == rhs.wide_min_size &&
				wide_offset == rhs.wide_offset && animation_offset_flags == rhs.animation_offset_flags &&
				animation_offset == rhs.animation_offset && spawn_poses == rhs.spawn_poses &&
				item_drop_chances == rhs.item_drop_chances;
		}
		bool operator!=(const EntitySpawnRules& rhs) const { return !(*this == rhs); }
	};

	// nullopt if InitialiseSprites, or _checkAndHide (roomspriteflags.asm, in either build's
	// shape), did not have the expected instructions when the project was loaded (a modified ROM
	// or disassembly; a disassembly whose build doesn't say FIX_SPRITE_HIDE); then nothing but
	// nullopt is accepted,
	// since there is nowhere to write rules. Otherwise nullopt is refused: the code always
	// applies its rules.
	const std::optional<EntitySpawnRules>& GetEntitySpawnRules() const;
	// Why the rules could not be encoded into the code, or nullopt if they can. Besides
	// what each instruction can hold:
	// - The sprites (item, chest and those with spawn poses) cannot be changed: other
	//   routines compare the same sprite ids, so changing them here alone would break the
	//   game.
	// - flag_hides_clear_later_slots cannot be changed: it is the code's shape (a build option).
	// - first_item_type cannot be changed: the item tables (ItemProperties, item names, the 6-bit
	//   item ids of chests, shops and enemy drops) hold exactly the 64 items 0xC0-0xFF give, and
	//   this library (FIRST_ITEM_ENTITY, IsEntityItem), the room entity data and the
	//   SpriteGfxIdxLookup/palette entries of items all assume it.
	// - Speeds 6 and 7 are code, and cannot be changed.
	// - The spawn poses that do not flip with facing (the mimic and mushroom ambush poses)
	//   share one animation; the first of them (the mimic) can only use frame 0, and the
	//   pose that flips (the ghost) only sets its animation, so its frame is 0.
	std::optional<std::string> CheckEntitySpawnRules(const std::optional<EntitySpawnRules>& rules) const;
	// Refuses (returns false, changing nothing) anything CheckEntitySpawnRules rejects.
	bool SetEntitySpawnRules(const std::optional<EntitySpawnRules>& rules);
	// The rules as YAML, e.g. for the US release:
	//   speeds: [0, 1, 2, 4, 8, 0, 74, 18]
	//   first_item_type: 192
	//   item:
	//     sprite: SpriteGfx035
	//     animation_mask: 0x38
	//     animation_shift: 3
	//     frame_mask: 0x7
	//   chest:
	//     sprite: SpriteGfx036
	//     opened_frame: 3
	//     opened_size: 8
	//     opened_height: 24
	//   wide_sprite_centring: {min_size: 12, offset: 8}
	//   animation_flags_offset: {animation_flags: 3, offset: 2}
	//   spawn_poses:
	//     SpriteGfx024: {animation: 2, frame: 0, flip_with_facing: true}
	//     SpriteGfx027: {animation: 6, frame: 0, flip_with_facing: false}
	//     SpriteGfx028: {animation: 6, frame: 3, flip_with_facing: false}
	//   item_drop_chances: [64, 128, 256, 512, 1024, 2048, 0, 1]
	//   behaviours:
	//     item: 2
	//     stagger: {behaviour: 1, step: 3, mask: 0xF}
	//   life_stock_item: 62
	//   life_stock_max_health: 0x62FF
	//   item_limit_exempt_room: Room421
	//   overlap_parking_sprite: SpriteGfx024
	//   life_stock_alarm: {beeps: 30, sound: 0x52}
	//   flag_hides_clear_later_slots: true
	// An empty map if there are no rules. Rooms are named by room_names, indexed by room (as
	// RoomData::GetRoomlist names them); SpriteData doesn't hold the rooms.
	std::string GetEntitySpawnRulesYaml(const std::vector<std::string>& room_names) const;
	// Replaces the rules with those in the YAML, which must give every key (or be empty, if
	// there are no rules). Refuses (returns false, changing nothing, with the reason in error
	// if given) YAML that does not parse, misses or adds a key, names an unknown sprite or a
	// room not in room_names, or holds values CheckEntitySpawnRules rejects.
	bool ApplyEntitySpawnRulesYaml(const std::string& yaml, const std::vector<std::string>& room_names,
		std::string* error = nullptr);

	// The values the game's collision and gravity code keeps as instruction operands, a table
	// inside the code, and build-time code variants (the disassembly's FIX_COLL_1 and FIX_COLL_2
	// build options). Sprites are graphics ids, as GetSpriteName names them.
	struct PhysicsRules
	{
		// How the player's moves are tested while it already overlaps a sprite (STATUS_COLLIDED):
		// with CollisionDetectNonHostile, which ignores hostile sprites (FIX_COLL_2), or not at
		// all, every move being committed untested.
		enum class OverlappingMoves : uint8_t
		{
			TEST_NON_HOSTILE,
			UNTESTED
		};

		// InitPlayerForRoom (mapload.asm) gives the player this size (andi.b #$C1 then
		// ori.b #size into RotationAndSize, so bits 1-5 only: even, 2-62) and height.
		uint8_t player_size = 0;
		uint8_t player_height = 0;
		// InitPlayerForRoom then writes this word to the player's TileSource (move.w #$439E,(a1)+:
		// the VRAM tile base, palette line, priority and, in bit 11, no horizontal flip), at every
		// room load. Read-only: other routines (the sprite loaders) build the same word.
		uint16_t player_tile_source = 0;
		// ProcessGravity's FallAcceleration (gravity.asm): how far a falling sprite drops on each
		// frame of its fall, indexed by the frames fallen so far, the last repeating. Each 1-255.
		std::array<uint8_t, FALL_STEP_COUNT> fall_steps = {};
		// CalcSpriteHitbox (loadroomsprites.asm): a sprite drawn with this graphic has a flat top
		// at its base (HitBoxZEnd = Z), for standing on. Read-only: other routines compare the
		// same sprite.
		uint8_t flat_top_sprite = 0;
		// CollisionDetectNonHostile (collision.asm): whether a permanent hostile (one whose item
		// drop chance is 1 and whose gold is 0: trees, spiked balls) still blocks, where other
		// hostiles are ignored (FIX_COLL_1). Read-only: it is the code's shape.
		bool non_hostile_test_blocks_permanent = false;
		// The player's _neCollide, _seCollide, _swCollide and _nwCollide (playermovement.asm)
		// (FIX_COLL_2). Read-only: it is the code's shape.
		OverlappingMoves overlapping_player_moves = OverlappingMoves::TEST_NON_HOSTILE;

		// A move of HandleNoleStaircase (floortypes.asm), the spiral staircase that takes the
		// player half a room up or down. Up: facing south-west with SubY (its low bit ignored:
		// andi.b #$FE) at sub_y, X + x, Y - y and Z + z; down: facing north-east, X - x, Y + y and
		// Z - z (X and Y as bytes, Z as a word). Then GroundHeight's high byte is level and
		// FloorHeight floor (its type byte is left as it was). The code also moves what follows
		// from x, y and z by as much (the hitbox, HeightmapOffset, the camera and the flattened
		// position), so z must be a multiple of 16 no more than 16 x, y + z / 16 at most 255, and
		// $94 y at least 2 x: those operands are written from these values.
		struct StaircaseMove
		{
			uint8_t sub_y = 0;
			uint8_t x = 0;
			uint8_t y = 0;
			uint16_t z = 0;
			uint8_t level = 0;
			uint8_t floor = 0;
			bool operator==(const StaircaseMove& rhs) const = default;
		};
		StaircaseMove staircase_up;
		StaircaseMove staircase_down;
		// HandleGoddessStatue (floortypes.asm): stepping onto the statue's floor (standing on it,
		// from a cell of another type: g_PrevGroundHeight) with health below the maximum shows
		// visual effect statue_effect (DoVisualEffect's index), gives statue_health (AddHealth) and
		// plays statue_sound (trap #0).
		uint16_t statue_effect = 0;
		uint16_t statue_health = 0;
		uint16_t statue_sound = 0;

		// SetPlayerArrivalZ (mapload.asm): how high the player arrives in the room LoadRoom_0
		// loads, by how they came. Down a pit (mode 1), pit_drop under the room's top
		// (g_RoomMaxHeight - pit_drop, subi.b: in a byte), falling at pit_fall_rate
		// (move.w #pit_fall_rate,d2; its low byte goes into FallRate). Up a ladder (any mode
		// but 0-2), climb_lift above the highest floor under them (addq.b: 1-8, in a byte), not
		// falling. Carried up by a platform (mode 2), elevator_lift more than their height above
		// the last room's top, over the floor of their cell (addi.b: in a byte).
		struct Arrival
		{
			uint8_t pit_drop = 0;
			uint8_t pit_fall_rate = 0;
			uint8_t climb_lift = 0;
			uint8_t elevator_lift = 0;
			bool operator==(const Arrival& rhs) const = default;
		};
		Arrival arrival;

		// The damage floors (floortypes.asm): standing on the floor of type floor (the
		// FloorTypeDispatch entry that branches to its handler; read-only), with no hurt timer
		// running, queues a hit of strength (_floorDamage: g_PlayerPendingHit $80,
		// Player_AttackStrength), unless the boots equipped are item blocked_by (its handler's
		// cmpi.b #blocked_by,(g_EquippedBoots).l: a byte compare, 0 included). HandleFloorSpikes
		// runs on into HandleFloorSwamp, so the spikes' strength is the swamp's operand (the two
		// must be equal), and the swamp's code has no compare: its blocked_by is nullopt (and
		// the spikes' and the lava's can't be).
		struct FloorDamage
		{
			uint8_t floor = 0;
			uint16_t strength = 0;
			std::optional<uint8_t> blocked_by;
			bool operator==(const FloorDamage& rhs) const = default;
		};
		FloorDamage spikes_damage;
		FloorDamage swamp_damage;
		FloorDamage lava_damage;

		// The ice floors (HandleIceNE, SE, SW and NW, floortypes.asm), in that order: on a cell
		// of the floor type floor (FloorTypeDispatch's entry; read-only), unless the boots
		// equipped are item blocked_by (cmpi.b #blocked_by,(g_EquippedBoots).l, as the damage
		// floors': each handler has one, so it can't be nullopt), the slide the input playback's
		// uses.ice names for the way starts (when no playback runs; see GetInputPlaybackUses).
		struct IceFloor
		{
			uint8_t floor = 0;
			std::optional<uint8_t> blocked_by;
			bool operator==(const IceFloor& rhs) const = default;
		};
		std::array<IceFloor, 4> ice;

		bool operator==(const PhysicsRules& rhs) const = default;
	};

	// nullopt if the collision and gravity code did not have the expected instructions when the
	// project was loaded (a modified ROM or disassembly), or if a disassembly does not say which
	// build it is (neither its build.yaml nor its ";; BUILDOPTS" header gives FIX_COLL_1 and
	// FIX_COLL_2); GetPhysicsRulesError says which. Then nothing but nullopt is accepted, since
	// there is nowhere to write rules. Otherwise nullopt is refused: the code always applies them.
	const std::optional<PhysicsRules>& GetPhysicsRules() const;
	// Why GetPhysicsRules() is nullopt (empty if it isn't).
	const std::string& GetPhysicsRulesError() const;
	// Why the rules could not be encoded into the code, or nullopt if they can. Besides what each
	// operand can hold (a size of bits 1-5 that isn't 0, a height and fall steps of 1-255), the
	// flat-top sprite and both build variants cannot be changed.
	std::optional<std::string> CheckPhysicsRules(const std::optional<PhysicsRules>& rules) const;
	// Refuses (returns false, changing nothing) anything CheckPhysicsRules rejects.
	bool SetPhysicsRules(const std::optional<PhysicsRules>& rules);
	// The rules as YAML, e.g. for the US release:
	//   player:
	//     size: 8
	//     height: 31
	//   gravity:
	//     fall_steps: [1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 4, 4, 4, 5, 6, 7, 8]
	//   hitbox:
	//     flat_top_sprite: SpriteGfx028
	//   collision:
	//     non_hostile_test_blocks_permanent: true
	//     overlapping_player_moves: test_non_hostile
	//   floors:
	//     nole_staircase:
	//       up: {sub_y: 8, x: 17, y: 28, z: 112, level: 9, floor: 144}
	//       down: {sub_y: 6, x: 17, y: 28, z: 112, level: 2, floor: 32}
	//     goddess_statue: {effect: 5, health: 0xFFFF, sound: 0x5A}
	//   arrival: {pit_drop: 8, pit_fall_rate: 0x10, climb_lift: 1, elevator_lift: 7}
	// overlapping_player_moves is test_non_hostile or untested. An empty map if there are no rules.
	std::string GetPhysicsRulesYaml() const;
	// Replaces the rules with those in the YAML, which must give every key (or be empty, if there
	// are no rules). Refuses (returns false, changing nothing, with the reason in error if given)
	// YAML that does not parse, misses or adds a key, names an unknown sprite, or holds values
	// CheckPhysicsRules rejects.
	bool ApplyPhysicsRulesYaml(const std::string& yaml, std::string* error = nullptr);

	// The equipment rules the game keeps as an instruction operand and small tables inside the
	// code. Items are item ids (an item entity's type - FIRST_ITEM_ENTITY).
	struct EquipmentRules
	{
		// UpdatePlayerDefence (inventorymenu.asm): equipped armour first_breastplate + n, for n
		// below ARMOUR_DEFENCE_COUNT - 1, takes ArmourDefence entry n + 1; any other armour (none
		// included) takes entry 0.
		uint8_t first_breastplate = 0;
		// ArmourDefence: the player's Player_Defence, which scales the damage the player takes
		// (damage * value / 256). These are the damage constants LEATHER_BREAST_DEFENCE to
		// HYPER_BREAST_DEFENCE (GetDamageConstants), which hold them.
		std::array<uint16_t, ARMOUR_DEFENCE_COUNT> armour_defence = {};
		// UpdateEquipPal (equipmentpaletteswap.asm) recolours the player's palette for the
		// equipped armour (colours 11 and 12 of the player's palette line) and then sword
		// (colours 13 and 14). The equipped item is looked up in its list: the first entry n
		// holding it selects colour pair n of ArmourPalSwaps or SwordPalSwaps. The lookup has no
		// bound: an item the list lacks reads past it. The empty slot holds item 0 (EkeEke),
		// so entry 0, which holds it, gives the default colours.
		std::array<uint8_t, EQUIP_PALETTE_ITEMS> sword_palette_items = {};
		std::array<uint8_t, EQUIP_PALETTE_ITEMS> armour_palette_items = {};

		bool operator==(const EquipmentRules& rhs) const = default;
	};

	// nullopt if UpdatePlayerDefence and UpdateEquipPal did not have the expected instructions
	// when the project was loaded (a modified ROM or disassembly), or if a disassembly's
	// ArmourDefence doesn't take its values from damage.inc's constants; GetEquipmentRulesError
	// says which. Then nothing but nullopt is accepted, since there is nowhere to write rules.
	// Otherwise nullopt is refused: the code always applies them.
	std::optional<EquipmentRules> GetEquipmentRules() const;
	// Why GetEquipmentRules() is nullopt (empty if it isn't).
	const std::string& GetEquipmentRulesError() const;
	// Why the rules could not be encoded into the code, or nullopt if they can: the
	// breastplates must all be items, the lists must hold items, and an entry of a list past
	// the colour pairs its palette has (the last entry of ArmourPalSwapIdx, whose palette has
	// one pair fewer) must repeat an item listed before it, so that it is never selected.
	std::optional<std::string> CheckEquipmentRules(const std::optional<EquipmentRules>& rules) const;
	// Refuses (returns false, changing nothing) anything CheckEquipmentRules rejects. The
	// armour defences are set as the damage constants that hold them.
	bool SetEquipmentRules(const std::optional<EquipmentRules>& rules);
	// The rules as YAML, e.g. for the US release:
	//   armour_defence:
	//     default: 0x100
	//     items: {9: 0xE6, 10: 0xCC, 11: 0xB3, 12: 0x80}
	//   sword_palette_items: [0, 1, 3, 2, 4, 5]
	//   armour_palette_items: [0, 9, 10, 11, 12, 0]
	// (with comments saying what each is). armour_defence.items is keyed by item, from
	// first_breastplate on. An empty map if there are no rules.
	std::string GetEquipmentRulesYaml() const;
	// Replaces the rules with those in the YAML, which must give every key once (or be empty,
	// if there are no rules), and items for consecutive item ids. Refuses (returns false,
	// changing nothing, with the reason in error if given) YAML that does not, that does not
	// parse, or that holds values CheckEquipmentRules rejects.
	bool ApplyEquipmentRulesYaml(const std::string& yaml, std::string* error = nullptr);

	// The entity types with enemy AI, in the order of EnemyTable (enemyaidispatch.asm), which
	// DispatchEnemyAI searches for an initially hostile entity's type (UpdateEntities): the
	// entity of the type at position n runs the nth pair of AI routines (EnemyAIHandlers) in
	// place of its behaviour script, and that of a type the table lacks runs its script. The
	// table is a list of words ending with $FFFF; a type is one byte (the word compared,
	// Dialogue & $3FF, holds the entity's type alone). nullopt if DispatchEnemyAI, the table
	// or its routine pairs did not have the expected shape when the project was loaded (a
	// modified ROM or disassembly), and GetEnemyAiTypesError says why; then nothing but
	// nullopt is accepted. Otherwise nullopt is refused: the code always searches the table.
	const std::optional<std::vector<uint8_t>>& GetEnemyAiTypes() const;
	const std::string& GetEnemyAiTypesError() const;
	// Why the types could not be written into the table, or nullopt if they can: there must be
	// as many as the table had (each pairs with a pair of routines in the code), each at most
	// once (a later entry for a type is never reached).
	std::optional<std::string> CheckEnemyAiTypes(const std::optional<std::vector<uint8_t>>& types) const;
	// Refuses (returns false, changing nothing) anything CheckEnemyAiTypes rejects.
	bool SetEnemyAiTypes(const std::optional<std::vector<uint8_t>>& types);
	// The types as YAML, e.g. for the US release:
	//   types: [4, 5, 6, 7, ...]
	// with a comment naming each type. An empty map if there are none.
	std::string GetEnemyAiTypesYaml() const;
	// Replaces the types with those in the YAML, which must give the key (or be empty, if there
	// are none). Refuses (returns false, changing nothing, with the reason in error if given)
	// YAML that does not parse, adds a key, or holds types CheckEnemyAiTypes rejects.
	bool ApplyEnemyAiTypesYaml(const std::string& yaml, std::string* error = nullptr);

	// The pair of stock AI routines each type of GetEnemyAiTypes runs (EnemyAIHandlers' bra.w to
	// EnemyAI_<name>_A and EnemyAI_<name>_B), by name, in the same order. nullopt if there are no
	// types, if a pair isn't a stock routine's, or if the ROM's AI code isn't the stock routines
	// (a ported one's by its template, values aside: EnemyAi::ReadRom; the disassembly's labels
	// are checked, not its code); GetEnemyAiRoutinesError says why.
	// Written into the bra.w pairs (their displacements, or labels).
	const std::optional<std::vector<std::string>>& GetEnemyAiRoutines() const;
	const std::string& GetEnemyAiRoutinesError() const;
	// The stock routines' names, in the order the AI code holds them
	static const std::vector<std::string>& GetStockEnemyAiRoutines();
	// Why the routines could not be written, or nullopt if they can: one stock routine per type.
	std::optional<std::string> CheckEnemyAiRoutines(const std::optional<std::vector<std::string>>& routines) const;
	bool SetEnemyAiRoutines(const std::optional<std::vector<std::string>>& routines);
	// GetEnemyAiTypesYaml's key for them: routines: [Orc1, Orc2, ...]
	static const char* EnemyAiRoutinesKey();

	// The values of the enemy AI's modules ported to Lua (EnemyAi.h: ai_common and the ported
	// routines, entities/enemy_ai/<Module>.yaml), by module, each read from its code through its
	// template. nullopt if a module's code isn't its template's when the project was loaded (a
	// modified ROM or disassembly): GetEnemyAiParamsError then names the routine, its address or
	// line, and the first line that differs, and nothing but nullopt is accepted. Written back into
	// the operands only.
	using EnemyAiParams = std::map<std::string, std::vector<std::pair<std::string, int64_t>>>;
	const std::optional<EnemyAiParams>& GetEnemyAiParams() const;
	const std::string& GetEnemyAiParamsError() const;
	// Why the values could not be written into the code, or nullopt if they can: every module's,
	// every value of its schema once, each in its operand's range.
	std::optional<std::string> CheckEnemyAiParams(const std::optional<EnemyAiParams>& params) const;
	bool SetEnemyAiParams(const std::optional<EnemyAiParams>& params);
	// A module's values as its params file (EnemyAi::ToYaml); "" if there are none
	std::string GetEnemyAiParamsYaml(const std::string& module) const;
	// Replaces a module's values with the params file's (EnemyAi::FromYaml). Refuses (false,
	// changing nothing, with the reason in error if given) what that refuses, an unknown module, or
	// a project without values.
	bool ApplyEnemyAiParamsYaml(const std::string& module, const std::string& yaml, std::string* error = nullptr);
	// The archive's pair of files for a module written back (entities/enemy_ai/<Module>.yaml and
	// .lua): the values as ApplyEnemyAiParamsYaml, the body only checked. A body that isn't the
	// canonical one (EnemyAi::CheckBody, line endings aside) is a mod's Lua, which a ROM or the
	// disassembly can't hold: refused (false, changing nothing), the error naming the routine and
	// its first line that differs.
	bool ApplyEnemyAiFiles(const std::string& module, const std::string& yaml, const std::string& body,
		std::string* error = nullptr);

	// The combat values the game keeps in its code (entities/combat.yaml): operands of the
	// combat routines (combat.asm, playerspecialanim.asm, GetEnemyStats, AddStatusEffect,
	// FindFreeSpriteSlot, EB_Loot and GameOver), read by code shape in the ROM or the
	// disassembly, by section and key, in the file's order. A value is one operand or a list of
	// them; an operand used more than once holds one value. Read-only values are the code's
	// structure. charged.boost is ChargedSwordBoost's, which the damage constants hold
	// (MAGIC_SWORD_BOOST ... GAIA_SWORD_BOOST, by g_ChargedSword - 1): SetCombatRules sets them.
	struct CombatRules
	{
		struct Value
		{
			std::string section;
			std::string key;
			std::vector<int64_t> values;
			bool writable = true;
			bool operator==(const Value& rhs) const = default;
		};
		std::vector<Value> values;
		bool operator==(const CombatRules& rhs) const = default;
		// The values of section.key, or nullptr
		const std::vector<int64_t>* Find(const std::string& section, const std::string& key) const;
	};
	// nullopt if a combat routine did not have the expected instructions when the project was
	// loaded (a modified ROM or disassembly); GetCombatRulesError says which. Then nothing but
	// nullopt is accepted. Otherwise nullopt is refused: the code always holds its values.
	const std::optional<CombatRules>& GetCombatRules() const;
	const std::string& GetCombatRulesError() const;
	// Why the rules could not be written into the code, or nullopt if they can: every value, as
	// read, read-only ones unchanged, each one its operand can hold.
	std::optional<std::string> CheckCombatRules(const std::optional<CombatRules>& rules) const;
	bool SetCombatRules(const std::optional<CombatRules>& rules);
	// The rules as YAML, a map per section, e.g. for the US release:
	//   enemy_stats:
	//     invincible_health: 0xff
	//     defence_shift: 0x7
	//     attack_mask: 0x7f  # read-only
	//   ...
	//   charged:
	//     boost: [0x1c0, 0x180, 0x200, 0x140]
	// An empty map if there are no rules.
	std::string GetCombatRulesYaml() const;
	// Replaces the rules with those in the YAML, which must give every section and key once (or
	// be empty, if there are no rules). Refuses (returns false, changing nothing, with the reason
	// in error if given) YAML that does not, that does not parse, or that CheckCombatRules rejects.
	bool ApplyCombatRulesYaml(const std::string& yaml, std::string* error = nullptr);

	// What the player's action button routines keep in their code (entities/player_actions.yaml):
	// operands of ProcessActionButton's probes (_interactScanInit, CheckPickUpEntity,
	// CheckOpenChest, CheckTalk, playeractions.asm) and of the textbox's set-up
	// (ClearTextboxTiles, textbox.asm), read by code shape in the ROM or the disassembly, by
	// section and key, in the file's order. A value is one operand or a list of them; an operand
	// used in more than one place holds one value. Read-only values are the code's structure
	// (a count of unrolled compares, which of a release's two forms its code has). Some keys are
	// a release's own: the DE chest prints its found and full strings through
	// GetItemFoundString (found_article, full_article), the others theirs (found, full);
	// JP and US_BETA don't wait for the block copies before a textbox opens.
	struct PlayerActionRules
	{
		struct Value
		{
			std::string section;
			std::string key;
			std::vector<int64_t> values;
			bool writable = true;
			bool list = false;    // A list (else values holds one)
			bool boolean = false; // true or false (0 or 1)
			bool operator==(const Value& rhs) const = default;
		};
		std::vector<Value> values;
		bool operator==(const PlayerActionRules& rhs) const = default;
		// The values of section.key, or nullptr
		const std::vector<int64_t>* Find(const std::string& section, const std::string& key) const;
	};
	// nullopt if a routine did not have the expected instructions when the project was loaded
	// (a modified ROM or disassembly); GetPlayerActionRulesError says which. Then nothing but
	// nullopt is accepted. Otherwise nullopt is refused: the code always holds its values.
	const std::optional<PlayerActionRules>& GetPlayerActionRules() const;
	const std::string& GetPlayerActionRulesError() const;
	// Why the rules could not be written into the code, or nullopt if they can: every value, as
	// read, read-only ones unchanged, each one its operand can hold.
	std::optional<std::string> CheckPlayerActionRules(const std::optional<PlayerActionRules>& rules) const;
	bool SetPlayerActionRules(const std::optional<PlayerActionRules>& rules);
	// The rules as YAML, a map per section, e.g. for the US release:
	//   probe:
	//     steps: [0xffff, 0x1, 0x1, 0xffff]
	//     inset: 0x3
	//     reach: 0x2  # read-only
	//   ...
	//   text:
	//     waits_for_block_copies: true  # read-only
	// An empty map if there are no rules.
	std::string GetPlayerActionRulesYaml() const;
	// Replaces the rules with those in the YAML, which must give every section and key once (or
	// be empty, if there are no rules). Refuses (returns false, changing nothing, with the reason
	// in error if given) YAML that does not, that does not parse, or that CheckPlayerActionRules
	// rejects.
	bool ApplyPlayerActionRulesYaml(const std::string& yaml, std::string* error = nullptr);

	// The debug menu (misc/debugmenu.asm, state/debug_menu.yaml), read-only: what its routines and
	// lists keep, read by code shape in the ROM or the disassembly. The top menu shows title, then
	// a submenu's name by the cursor; each submenu shows its title, then its option's string (the
	// map and flag menus: names + the cursor) or a number (the sound and music menus: the string
	// number with the option's id). The cursor of each menu wraps within its options (the code's
	// last index, checked to be the list's). buttons is _buttonActions: by the pad's bit (Up,
	// Down, Left, Right, B, C, A, Start), the action table offset the highest newly pressed bit
	// runs (0 none, 2 enter, 4 exit, 6 next, 8 previous). The flag menu clears clear_bytes of
	// g_Flags, then sets to_set's flags up to and including the option's (none for a negative
	// option); the map menu's options are rooms with the player's X and Y.
	struct DebugMenu
	{
		struct Map
		{
			uint16_t room = 0;
			uint8_t x = 0;
			uint8_t y = 0;
			bool operator==(const Map& rhs) const = default;
		};
		uint16_t title = 0;
		std::array<uint16_t, 4> names{}; // map, flag, sound, music: the jump table's order
		uint16_t map_title = 0;
		uint16_t map_names = 0;
		std::vector<Map> maps;
		uint16_t flag_title = 0;
		uint16_t flag_names = 0;
		std::vector<uint16_t> flag_options;
		std::vector<uint16_t> flags_to_set;
		uint16_t clear_bytes = 0;
		uint16_t sound_title = 0;
		uint16_t sound_number = 0;
		uint8_t sound_fade_out = 0; // The sound command sent as the menu opens (SND_FadeOut)
		std::vector<uint8_t> sounds;
		uint16_t music_title = 0;
		uint16_t music_number = 0;
		uint8_t music_fade_out = 0;
		std::vector<uint8_t> music;
		std::array<uint8_t, 8> buttons{};
		bool operator==(const DebugMenu& rhs) const = default;
	};
	// nullopt if the routines aren't the code this library knows (GetDebugMenuError says which)
	const std::optional<DebugMenu>& GetDebugMenu() const;
	const std::string& GetDebugMenuError() const;
	// The menu as YAML (an empty map if there is none), e.g. for the US release:
	//   title: 0x1d
	//   buttons: [none, none, previous, next, exit, enter, enter, enter]
	//   menus:
	//     - kind: map
	//       name: 0x21
	//       title: 0x21
	//       option_names: 0x22
	//       options: [{room: 0x250, x: 0x21, y: 0x30}, ...]
	//     - kind: flag ... clear_bytes: 0x20, options: [0xffff, 0x14, ...], to_set: [...]
	//     - kind: sound ... number: 0x20, fade_out: 0xfd, options: [0x41, ...]
	//     - kind: music ...
	std::string GetDebugMenuYaml() const;
	// The menu is read-only: accepts (returns true) only YAML that is GetDebugMenuYaml's
	bool ApplyDebugMenuYaml(const std::string& yaml, std::string* error = nullptr);

	// Friday's overlay animation (entities/friday.yaml): what UpdateFridayAnimation
	// (fridayanimation.asm) keeps in its code, read by code shape in the ROM or the disassembly, by
	// section and key in the file's order (a value one operand, or a list of them; an operand used
	// in more than one place holds one value); the sway table's eight signed bytes (sway.table) and
	// the code bytes after it that a sway index past the table reads (sway.past_end, read-only);
	// and its 15 waypoint paths (FridayAnimation1-15, fridayanimationdata.asm: the start's Y and
	// X words, then records of steps, X and Y words up to a negative steps word), PATH_1 first:
	// the animation tables' (GetFridayAnimationPath), which SetFridayRules sets where they change.
	struct FridayRules
	{
		struct Value
		{
			std::string section;
			std::string key;
			std::vector<int64_t> values;
			bool writable = true;
			bool list = false;   // A list (else values holds one)
			bool signed_bytes = false; // Signed bytes, written in decimal (else hex)
			bool operator==(const Value& rhs) const = default;
		};
		struct Move
		{
			uint16_t steps = 0; // 0-$7FFF: the path moves steps + 1 frames to (x, y)
			uint16_t x = 0;
			uint16_t y = 0;
			bool operator==(const Move& rhs) const = default;
		};
		struct Path
		{
			uint16_t y = 0; // Where it starts (gVDPSprFriday_Y, then _X)
			uint16_t x = 0;
			std::vector<Move> moves;
			bool operator==(const Path& rhs) const = default;
		};
		std::vector<Value> values;
		std::vector<Path> paths;
		bool operator==(const FridayRules& rhs) const = default;
		// The values of section.key, or nullptr
		const std::vector<int64_t>* Find(const std::string& section, const std::string& key) const;
	};
	// nullopt if Friday's code did not have the expected instructions when the project was loaded
	// (a modified ROM or disassembly); GetFridayRulesError says which. Then nothing but nullopt is
	// accepted. Otherwise nullopt is refused: the code always holds its values.
	std::optional<FridayRules> GetFridayRules() const;
	const std::string& GetFridayRulesError() const;
	// Why the rules could not be written into the code and the paths, or nullopt if they can:
	// every value, as read, read-only ones unchanged, each one its operand can hold; 15 paths, each
	// move's steps at most $7FFF.
	std::optional<std::string> CheckFridayRules(const std::optional<FridayRules>& rules) const;
	bool SetFridayRules(const std::optional<FridayRules>& rules);
	// The rules as YAML, a map per section, then paths, e.g. for the US release:
	//   sprite:
	//     size: 0xa08
	//   ...
	//   sway:
	//     table: [-3, -7, -10, -12, -13, -14, -15, -16]
	//   ...
	//   paths:
	//     - start: {y: 0xa8, x: 0x1c0}
	//       moves:
	//         - {steps: 0x5, x: 0x1a0, y: 0xb0}
	// An empty map if there are no rules.
	std::string GetFridayRulesYaml() const;
	// Replaces the rules with those in the YAML, which must give every section, key and path once
	// (or be empty, if there are no rules). Refuses (returns false, changing nothing, with the
	// reason in error if given) YAML that does not, that does not parse, or that CheckFridayRules
	// rejects.
	bool ApplyFridayRulesYaml(const std::string& yaml, std::string* error = nullptr);

	// What the behaviour commands' handlers keep in their code (spritebehaviours.asm): the sound
	// EB_ActivateSwitch plays (trap #0; dc.w SND_Switch), a sound command word. Read only: the
	// same in every release.
	struct BehaviourCodeRules
	{
		uint16_t switch_sound = 0;
		bool operator==(const BehaviourCodeRules&) const = default;
	};
	// nullopt if EB_ActivateSwitch did not have the expected instructions when the project was
	// loaded (a modified ROM or disassembly); GetBehaviourCodeRulesError says why.
	const std::optional<BehaviourCodeRules>& GetBehaviourCodeRules() const;
	const std::string& GetBehaviourCodeRulesError() const;
	// The rules as YAML, e.g. for the US release:
	//   switch_sound: 0x6C
	// (with a comment saying what it is). An empty map if there are no rules.
	std::string GetBehaviourCodeRulesYaml() const;

	// Behaviour scripts by id, each under its canonical name (Behaviours::GetScriptName); the
	// display name is GetBehaviourDisplayName. None if they couldn't be read when the project was
	// loaded (Behaviours::Unpack refused the tables: GetScriptsError says why); the rest of the
	// sprite data still loads, but saving or injecting it is refused, as the scripts can't be
	// written back.
	std::map<int, std::string> GetScriptNames() const;
	// Why the scripts couldn't be read, or empty if they were
	const std::string& GetScriptsError() const;
	// Throws std::out_of_range for an id with no script.
	std::pair<std::string, std::vector<Behaviours::Command>> GetScript(int id) const;
	// Replaces script id (every id 0 .. Behaviours::MAX_SCRIPTS - 1 exists once loaded); throws
	// std::out_of_range for any other id. Commands are validated when packed (Behaviours::Pack
	// refuses invalid ones, and a PlaybackInput of a sequence the input playback table lacks),
	// so an editor may hold a script mid-edit (e.g. a goto whose target was just deleted);
	// Behaviours::Validate checks one beforehand.
	void SetScript(int id, const std::vector<Behaviours::Command>& cmds);

protected:
	virtual void CommitAllChanges();
private:
	bool LoadAsmFilenames();
	// Unpacks the scripts, or leaves none with the reason (GetScriptsError)
	void LoadBehaviours(const ByteVector& offsets, const ByteVector& table);
	void SetDefaultFilenames();
	bool CreateDirectoryStructure(const std::filesystem::path& dir);
	void InitCache();

	// The parsed, engine-ready contents of a sprite-sheet PNG+YAML pair. Free of yaml/png types so
	// the read step and the (re)build step can be separate functions sharing it.
	struct SpriteSheetContent
	{
		std::vector<std::vector<uint8_t>> frame_bytes; // one .frm byte stream per frame, grid order
		std::vector<std::vector<int>> animations;      // frame indices per animation (may be empty)
		uint16_t max_tile_count = 0;                   // 0 => derive from the frames
		bool has_hitbox = false;
		uint8_t hitbox_base = 0;
		uint8_t hitbox_height = 0;
		bool has_flags = false;
		AnimationFlags flags;
	};
	// Builds frames (<prefix>Frame%02u), animations (<prefix>Anim%02u) and metadata onto sprite
	// `id`, whose frame and animation lists must already be empty.
	void PopulateSpriteFromSheet(uint8_t id, const std::string& prefix, const SpriteSheetContent& content);
	// Slices `frame_count` cells from a decoded indexed image into frame byte streams and folds in
	// the info's animations/metadata, filling `out`. Sets `result` and returns false on any problem.
	bool BuildSheetContentFromPixels(const std::vector<uint8_t>& pixels, int img_width, int img_height,
		int cell_width, int cell_height, int frame_count, const Point& origin,
		const SpriteSheetInfo& info, SpriteSheetContent& out, SpriteSheetImportResult& result) const;

	// Semantic role of one animation slot (ordinal) of a sprite, derived from its AnimationFlags.
	// The game reaches each slot as AnimationIndex/4 in UpdateSpriteFrame (spritefuncs1.asm); a
	// logical action occupies two consecutive ordinals - the NE bank (even) and SW bank (odd) -
	// with NW/SE produced at runtime by h-flip. Some flag combinations overload one slot with
	// several actions (e.g. a shared idle/walk bank), so label can list more than one role.
	struct AnimationRole
	{
		std::string label;    // bracket text, e.g. "Idle/Walk NE" or "Unused 1"
		bool unused;          // true when no game action maps to this slot
		int expected_frames;  // frame count this action plays; extra frames are flagged unused; 0 = variable
		int min_ok_frames;    // at/below this count the slot is a valid shorter role (idle), so no missing warning
	};
	// One entry per animation ordinal of the sprite, in list order.
	std::vector<AnimationRole> ComputeSpriteAnimationRoles(uint8_t id) const;
	// Rewrites every sprite id in the project to follow the given old -> new mapping, which
	// must cover each affected id exactly once. An id mapped to -1 is being deleted and its
	// animations and frames must already have been removed. Shared by SwapSprites and
	// DeleteSprite, which differ only in the mapping they build.
	// remap_entity_references false leaves the entity -> sprite lookup alone, so the content
	// moves between ids but the references do not follow it - SwapSprites relies on this.
	void RemapSprites(const std::map<uint8_t, int>& mapping, bool remap_entity_references = true);
	// Shared low/high sprite-palette list edits (the lo and hi variants differ only in the list,
	// palette type, name format and display-label category they pass). The entity palette LUT
	// resolves references through each entry's stored index, so a delete re-indexes the entries
	// above the hole and the pointer-based lookups follow automatically.
	std::optional<uint8_t> AddSpritePalette(std::vector<std::shared_ptr<PaletteEntry>>& pals,
		Palette::Type type, const std::string& name_format);
	bool DeleteSpritePalette(std::vector<std::shared_ptr<PaletteEntry>>& pals,
		const std::wstring& label_category, uint8_t index, bool used);
	bool SwapSpritePalettes(std::vector<std::shared_ptr<PaletteEntry>>& pals,
		const std::wstring& label_category, uint8_t a, uint8_t b);

	ByteVector SerialisePaletteLUT() const;
	void DeserialisePaletteLUT(const ByteVector& bytes);
	ByteVector SerialisePalArray(const std::vector<std::shared_ptr<PaletteEntry>>& pals) const;
	std::vector<std::shared_ptr<PaletteEntry>> DeserialisePalArray(const ByteVector& bytes, const std::string& name,
		const std::filesystem::path& path, Palette::Type type, bool unique_path = false);
	void DeserialiseRoomEntityTable(const ByteVector& offsets, const ByteVector& bytes);
	std::pair<ByteVector, ByteVector> SerialiseRoomEntityTable() const;

	bool AsmLoadSpriteFrames();
	bool AsmLoadSpritePointers();
	bool AsmLoadSpritePalettes();
	bool AsmLoadSpriteData();

	bool RomLoadSpriteFrames(const Rom& rom);
	bool RomLoadSpritePalettes(const Rom& rom);
	bool RomLoadSpriteData(const Rom& rom);

	// Writes fridayanimationdata.asm (15 labelled incbins + Align) and its .bin files.
	bool AsmSaveFridayAnimations(const std::filesystem::path& dir);

	// Reads / writes the damage-modifier constants from / to their include file (damage.inc).
	bool AsmLoadDamageConstants();
	bool AsmSaveDamageConstants(const std::filesystem::path& dir);
	// Seeds m_damage_constants with the engine defaults for every constant not already present.
	void SetDefaultDamageConstants();

	// Reads / writes the entity spawn rules from / to the operands of InitialiseSprites.
	bool RomLoadEntitySpawnRules(const Rom& rom);
	bool AsmLoadEntitySpawnRules();
	bool AsmSaveEntitySpawnRules(const std::filesystem::path& dir);
	bool RomPrepareInjectEntitySpawnRules(const Rom& rom);
	// An item entity's {animation, frame}, by the spawn rules' item pose.
	std::pair<int, int> GetItemPose(uint8_t id) const;
	// An operand of InitialiseSprites: a sprites.inc constant or a number. -1 if neither.
	int64_t ParseSpawnRuleOperand(const std::string& operand) const;

	// Reads / writes the physics rules from / to the collision and gravity code. Each load sets
	// m_physics_rules_error when it finds no rules.
	bool RomLoadPhysicsRules(const Rom& rom);
	bool AsmLoadPhysicsRules();
	bool AsmSavePhysicsRules(const std::filesystem::path& dir);
	bool RomPrepareInjectPhysicsRules(const Rom& rom);
	// The disassembly's FIX_COLL_1 and FIX_COLL_2 for the build its entry point makes: from the
	// build list (build.yaml) entry whose Source is the entry point, else from the entry point's
	// ";; BUILDOPTS = ... /e NAME=value;..." header. Throws, saying what was looked at, if
	// neither gives both.
	std::pair<bool, bool> AsmReadCollisionBuildOptions() const;
	// Reads / writes the equipment rules from / to UpdatePlayerDefence and UpdateEquipPal
	// (the armour defences are the damage constants, read and written with them). Each load
	// sets m_equipment_rules_error when it finds no rules.
	bool RomLoadEquipmentRules(const Rom& rom);
	bool AsmLoadEquipmentRules();
	bool AsmSaveEquipmentRules(const std::filesystem::path& dir);
	bool RomPrepareInjectEquipmentRules(const Rom& rom);
	bool RomLoadEnemyAiTypes(const Rom& rom);
	bool AsmLoadEnemyAiTypes();
	void RomLoadBehaviourCodeRules(const Rom& rom);
	void AsmLoadBehaviourCodeRules();
	void RomLoadInputPlaybackUses(const Rom& rom);
	void AsmLoadInputPlaybackUses();
	bool AsmSaveEnemyAiTypes(const std::filesystem::path& dir);
	bool RomPrepareInjectEnemyAiTypes(const Rom& rom);
	void RomLoadEnemyAiRoutines(const Rom& rom);
	void AsmLoadEnemyAiRoutines();
	bool AsmSaveEnemyAiRoutines(const std::filesystem::path& dir);
	bool RomPrepareInjectEnemyAiRoutines(const Rom& rom);
	void RomLoadEnemyAiParams(const Rom& rom);
	void AsmLoadEnemyAiParams();
	bool AsmSaveEnemyAiParams(const std::filesystem::path& dir);
	bool RomPrepareInjectEnemyAiParams(const Rom& rom);
	bool RomLoadCombatRules(const Rom& rom);
	bool AsmLoadCombatRules();
	bool AsmSaveCombatRules(const std::filesystem::path& dir);
	bool RomPrepareInjectCombatRules(const Rom& rom);
	bool CombatRulesModified() const;
	bool RomLoadPlayerActionRules(const Rom& rom);
	bool AsmLoadPlayerActionRules();
	bool RomLoadDebugMenu(const Rom& rom);
	bool AsmLoadDebugMenu();
	bool AsmSavePlayerActionRules(const std::filesystem::path& dir);
	bool RomPrepareInjectPlayerActionRules(const Rom& rom);
	bool PlayerActionRulesModified() const;
	bool RomLoadFridayRules(const Rom& rom);
	bool AsmLoadFridayRules();
	bool AsmSaveFridayRules(const std::filesystem::path& dir);
	bool RomPrepareInjectFridayRules(const Rom& rom);
	bool FridayRulesModified() const;

	bool AsmSaveSpriteFrames(const std::filesystem::path& dir);
	bool AsmSaveSpritePointers(const std::filesystem::path& dir);
	bool AsmSaveSpritePalettes(const std::filesystem::path& dir);
	bool AsmSaveSpriteData(const std::filesystem::path& dir);

	bool RomPrepareInjectSpriteFrames(const Rom& rom);
	bool RomPrepareInjectSpritePalettes(const Rom& rom);
	bool RomPrepareInjectSpriteData(const Rom& rom);

	std::filesystem::path m_palette_data_file;
	std::filesystem::path m_palette_lut_file;
	std::filesystem::path m_proj1_pal_file;
	std::filesystem::path m_proj2_pal_file;
	std::filesystem::path m_sprite_lut_file;
	std::filesystem::path m_sprite_anims_file;
	std::filesystem::path m_sprite_anim_frames_file;
	std::filesystem::path m_sprite_frames_data_file;
	std::filesystem::path m_item_properties_file;
	std::filesystem::path m_sprite_behaviour_offset_file;
	std::filesystem::path m_sprite_behaviour_table_file;
	std::filesystem::path m_sprite_anim_flags_lookup_file;
	std::filesystem::path m_sprite_visibility_flags_file;
	std::filesystem::path m_one_time_event_flags_file;
	std::filesystem::path m_room_clear_flags_file;
	std::filesystem::path m_locked_door_sprite_flags_file;
	std::filesystem::path m_permanent_switch_flags_file;
	std::filesystem::path m_sacred_tree_flags_file;
	std::filesystem::path m_sprite_gfx_idx_lookup_file;
	std::filesystem::path m_sprite_dimensions_lookup_file;
	std::filesystem::path m_room_sprite_table_offsets_file;
	std::filesystem::path m_enemy_stats_file;
	std::filesystem::path m_room_sprite_table_file;
	std::filesystem::path m_inventory_items_file;
	std::filesystem::path m_equip_inventory_layout_file;
	std::filesystem::path m_input_playback_file;
	std::filesystem::path m_friday_animation_data_file;              // fridayanimationdata.asm
	std::vector<std::filesystem::path> m_friday_animation_files;     // one .bin per animation
	std::filesystem::path m_damage_constants_file;                  // damage.inc (empty for ROM projects)
	std::filesystem::path m_spawn_code_file;                        // loadroomsprites.asm
	std::filesystem::path m_sprite_constants_file;                  // sprites.inc
	std::map<std::string, std::string> m_sprite_constants;

	std::map<uint8_t, std::string> m_names;
	std::map<std::string, uint8_t> m_ids;
	std::map<uint8_t, std::set<std::string>> m_sprite_frames;

	std::map<uint8_t, uint16_t> m_sprite_max_tile_count;
	std::map<uint8_t, uint16_t> m_sprite_max_tile_count_orig;
	std::map<uint8_t, std::vector<std::string>> m_animations;
	std::map<uint8_t, std::vector<std::string>> m_animations_orig;
	std::map<std::string, std::vector<std::string>> m_animation_frames;
	std::map<std::string, std::vector<std::string>> m_animation_frames_orig;
	std::map<std::string, std::shared_ptr<SpriteFrameEntry>> m_frames;
	std::map<std::string, std::shared_ptr<SpriteFrameEntry>> m_frames_orig;

	std::vector<std::shared_ptr<PaletteEntry>> m_lo_palettes;
	std::vector<std::shared_ptr<PaletteEntry>> m_lo_palettes_orig;
	std::vector<std::shared_ptr<PaletteEntry>> m_hi_palettes;
	std::vector<std::shared_ptr<PaletteEntry>> m_hi_palettes_orig;
	std::vector<std::shared_ptr<PaletteEntry>> m_projectile1_palettes;
	std::vector<std::shared_ptr<PaletteEntry>> m_projectile1_palettes_orig;
	std::vector<std::shared_ptr<PaletteEntry>> m_projectile2_palettes;
	std::vector<std::shared_ptr<PaletteEntry>> m_projectile2_palettes_orig;
	std::map<std::string, std::shared_ptr<PaletteEntry>> m_palettes_by_name;

	std::map<uint8_t, std::shared_ptr<PaletteEntry>> m_lo_palette_lookup;
	std::map<uint8_t, std::shared_ptr<PaletteEntry>> m_lo_palette_lookup_orig;
	std::map<uint8_t, std::shared_ptr<PaletteEntry>> m_hi_palette_lookup;
	std::map<uint8_t, std::shared_ptr<PaletteEntry>> m_hi_palette_lookup_orig;

	std::vector<EntityFlag> m_sprite_visibility_flags;
	std::vector<EntityFlag> m_sprite_visibility_flags_orig;
	std::vector<OneTimeEventFlag> m_one_time_event_flags;
	std::vector<OneTimeEventFlag> m_one_time_event_flags_orig;
	std::vector<RoomClearFlag> m_room_clear_flags;
	std::vector<RoomClearFlag> m_room_clear_flags_orig;
	std::vector<RoomClearFlag> m_locked_door_flags;
	std::vector<RoomClearFlag> m_locked_door_flags_orig;
	std::vector<RoomClearFlag> m_permanent_switch_flags;
	std::vector<RoomClearFlag> m_permanent_switch_flags_orig;
	std::vector<SacredTreeFlag> m_sacred_tree_flags;
	std::vector<SacredTreeFlag> m_sacred_tree_flags_orig;

	std::map<uint8_t, uint8_t> m_sprite_to_entity_lookup;
	std::map<uint8_t, uint8_t> m_sprite_to_entity_lookup_orig;
	std::map<uint8_t, std::array<uint8_t, 2>> m_sprite_dimensions;
	std::map<uint8_t, std::array<uint8_t, 2>> m_sprite_dimensions_orig;
	std::map<uint8_t, std::array<uint8_t, 5>> m_enemy_stats;
	std::map<uint8_t, std::array<uint8_t, 5>> m_enemy_stats_orig;
	std::vector<std::array<uint8_t, 4>> m_item_properties;
	std::vector<std::array<uint8_t, 4>> m_item_properties_orig;
	ByteVector m_inventory_items;
	ByteVector m_inventory_items_orig;
	ByteVector m_equip_inventory_layout;
	ByteVector m_equip_inventory_layout_orig;
	ByteVector m_input_playback;
	ByteVector m_input_playback_orig;
	std::vector<ByteVector> m_friday_animations;
	std::vector<ByteVector> m_friday_animations_orig;
	std::map<std::string, uint16_t> m_damage_constants;
	std::map<std::string, uint16_t> m_damage_constants_orig;
	std::optional<EntitySpawnRules> m_spawn_rules;
	std::optional<EntitySpawnRules> m_spawn_rules_orig;
	// The sprites InitialiseSprites gives spawn poses: the mimic, the mushroom (both ambush
	// poses) and the ghost, in the order the code tests them. Fixed once loaded.
	std::array<uint8_t, 3> m_spawn_pose_sprites = {};
	std::optional<PhysicsRules> m_physics_rules;
	std::optional<PhysicsRules> m_physics_rules_orig;
	std::string m_physics_rules_error;
	// The equipment rules but for armour_defence (all 0), which m_damage_constants holds.
	std::optional<EquipmentRules> m_equipment_rules;
	std::optional<EquipmentRules> m_equipment_rules_orig;
	std::string m_equipment_rules_error;
	std::optional<std::vector<uint8_t>> m_enemy_ai_types;
	std::optional<std::vector<uint8_t>> m_enemy_ai_types_orig;
	std::string m_enemy_ai_types_error;
	std::optional<std::vector<std::string>> m_enemy_ai_routines;
	std::optional<std::vector<std::string>> m_enemy_ai_routines_orig;
	std::string m_enemy_ai_routines_error;
	std::optional<EnemyAiParams> m_enemy_ai_params;
	std::optional<EnemyAiParams> m_enemy_ai_params_orig;
	std::string m_enemy_ai_params_error;
	std::optional<CombatRules> m_combat_rules;
	std::optional<CombatRules> m_combat_rules_orig;
	std::string m_combat_rules_error;
	std::optional<PlayerActionRules> m_player_action_rules;
	std::optional<PlayerActionRules> m_player_action_rules_orig;
	std::string m_player_action_rules_error;
	std::optional<DebugMenu> m_debug_menu;
	std::string m_debug_menu_error;
	std::optional<FridayRules> m_friday_rules;
	std::optional<FridayRules> m_friday_rules_orig;
	std::string m_friday_rules_error;
	std::optional<BehaviourCodeRules> m_behaviour_code_rules;
	std::string m_behaviour_code_rules_error;
	std::optional<InputPlayback::Uses> m_input_playback_uses;
	std::optional<InputPlayback::Uses> m_input_playback_uses_orig;
	std::string m_input_playback_uses_error;
	// The input playback sequences' names (index -> name), as last set; the bytes hold none
	std::vector<std::string> m_input_playback_names;
	// The colour pairs of SwordPalSwaps and ArmourPalSwaps when the rules were read.
	std::size_t m_sword_palette_pairs = 0;
	std::size_t m_armour_palette_pairs = 0;
	std::map<uint8_t, AnimationFlags> m_sprite_animation_flags;
	std::map<uint8_t, AnimationFlags> m_sprite_animation_flags_orig;

	std::map<uint16_t, std::vector<Entity>> m_room_entities;
	std::map<uint16_t, std::vector<Entity>> m_room_entities_orig;
	std::size_t m_room_entity_table_size = 0;
	std::size_t m_room_entity_table_size_orig = 0;

	std::map<int, std::pair<std::string, std::vector<Behaviours::Command>>> m_sprite_behaviours;
	std::map<int, std::pair<std::string, std::vector<Behaviours::Command>>> m_sprite_behaviours_orig;
	std::string m_sprite_behaviours_error;
};

} // namespace Landstalker

#endif // _SPRITE_DATA_H_
