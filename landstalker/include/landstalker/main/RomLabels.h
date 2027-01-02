#ifndef _ROM_LABELS_H_
#define _ROM_LABELS_H_

#include <landstalker/Export.h>
#include <string>

namespace Landstalker {
namespace RomLabels
{
	extern LANDSTALKER_DATA const std::string DEFINES_SECTION;
	extern LANDSTALKER_DATA const std::string DEFINES_FILE;

	namespace Script
	{
		extern LANDSTALKER_DATA const std::string SCRIPT_SECTION;
		extern LANDSTALKER_DATA const std::string SCRIPT_END;
		extern LANDSTALKER_DATA const std::string SCRIPT_STRINGS_BEGIN;

		extern LANDSTALKER_DATA const std::string CUTSCENE_TABLE_SECTION;
		extern LANDSTALKER_DATA const std::string CHAR_TABLE_SECTION;
		extern LANDSTALKER_DATA const std::string SHOP_TABLE_SECTION;
		extern LANDSTALKER_DATA const std::string ITEM_TABLE_SECTION;

		extern LANDSTALKER_DATA const std::string CHAR_FUNCS_SECTION;
		extern LANDSTALKER_DATA const std::string CUTSCENE_FUNCS_SECTION;
		extern LANDSTALKER_DATA const std::string SHOP_FUNCS_SECTION;
		extern LANDSTALKER_DATA const std::string ITEM_FUNCS_SECTION;
		extern LANDSTALKER_DATA const std::string FLAG_PROGRESS_SECTION;

		extern LANDSTALKER_DATA const std::string ITEM_ARTICLES_SECTION;
		extern LANDSTALKER_DATA const std::string ITEM_FOUND_ARTICLE_TABLE_SECTION;
		extern LANDSTALKER_DATA const std::string ITEM_USE_ARTICLE_TABLE_SECTION;

		extern LANDSTALKER_DATA const std::string CUTSCENE_ACTIONS_SECTION;
		extern LANDSTALKER_DATA const std::string CUTSCENE_JUMPTABLE_SECTION;
		extern LANDSTALKER_DATA const std::string CUTSCENE_ACTION_DISPATCH_LABEL;

		extern LANDSTALKER_DATA const std::string TRIGGER_ACTIONS_SECTION;
		extern LANDSTALKER_DATA const std::string TRIGGER_JUMPTABLE_SECTION;
		extern LANDSTALKER_DATA const std::string TRIGGER_ACTION_DISPATCH_LABEL;
		// The WaitForCondition conditions' code (Conditions::ReadRom, ConditionCode.h): the
		// dispatcher (ProcessTriggerAction, whose table of bra.w entries runs to the two exits),
		// the two exits _met and _notMet, the dead entries' target, the handlers' region, the
		// behaviour command that calls the dispatcher and where it goes on, and the routines the
		// handlers call through their jump stubs.
		extern LANDSTALKER_DATA const std::string CONDITION_DISPATCH;
		extern LANDSTALKER_DATA const std::string CONDITION_MET;
		extern LANDSTALKER_DATA const std::string CONDITION_NOT_MET;
		extern LANDSTALKER_DATA const std::string CONDITION_DEAD;
		extern LANDSTALKER_DATA const std::string CONDITION_CODE_SECTION;
		extern LANDSTALKER_DATA const std::string CONDITION_WAIT_COMMAND;
		extern LANDSTALKER_DATA const std::string CONDITION_WAIT_NEXT;
		extern LANDSTALKER_DATA const std::string CONDITION_GET_ITEM_QTY;
		extern LANDSTALKER_DATA const std::string CONDITION_CHEST_OPENED;
		extern LANDSTALKER_DATA const std::string CONDITION_HIDE_SPRITE;

		extern LANDSTALKER_DATA const std::string ROOM_ACTIONS1_SECTION;
		extern LANDSTALKER_DATA const std::string ROOM_ACTIONS2_SECTION;
		extern LANDSTALKER_DATA const std::string ROOM_ACTION_CHAIN_LABEL;

		extern LANDSTALKER_DATA const std::string ITEM_PREUSE_TABLE_SECTION;
		extern LANDSTALKER_DATA const std::string ITEM_POSTUSE_TABLE_SECTION;
		extern LANDSTALKER_DATA const std::string ITEM_USE1_SECTION;
		extern LANDSTALKER_DATA const std::string ITEM_USE2_SECTION;

		extern LANDSTALKER_DATA const std::string SCRIPT_FILE;
		extern LANDSTALKER_DATA const std::string CUTSCENE_TABLE_FILE;
		extern LANDSTALKER_DATA const std::string CHAR_TABLE_FILE;
		extern LANDSTALKER_DATA const std::string SHOP_TABLE_FILE;
		extern LANDSTALKER_DATA const std::string ITEM_TABLE_FILE;

		extern LANDSTALKER_DATA const std::string CHAR_FUNCS_FILE;
		extern LANDSTALKER_DATA const std::string CUTSCENE_FUNCS_FILE;
		extern LANDSTALKER_DATA const std::string SHOP_FUNCS_FILE;
		extern LANDSTALKER_DATA const std::string ITEM_FUNCS_FILE;
		extern LANDSTALKER_DATA const std::string FLAG_PROGRESS_FILE;

		extern LANDSTALKER_DATA const std::string ITEM_ARTICLES_FILE;
		extern LANDSTALKER_DATA const std::string ITEM_FOUND_ARTICLE_TABLE_FILE;
		extern LANDSTALKER_DATA const std::string ITEM_USE_ARTICLE_TABLE_FILE;

		extern LANDSTALKER_DATA const std::string CUTSCENE_ACTIONS_FILE;
		extern LANDSTALKER_DATA const std::string CUTSCENE_JUMPTABLE_FILE;

		extern LANDSTALKER_DATA const std::string TRIGGER_ACTIONS_FILE;
		extern LANDSTALKER_DATA const std::string TRIGGER_JUMPTABLE_FILE;

		extern LANDSTALKER_DATA const std::string ROOM_ACTIONS1_FILE;
		extern LANDSTALKER_DATA const std::string ROOM_ACTIONS2_FILE;

		extern LANDSTALKER_DATA const std::string ITEM_PREUSE_TABLE_FILE;
		extern LANDSTALKER_DATA const std::string ITEM_POSTUSE_TABLE_FILE;
		extern LANDSTALKER_DATA const std::string ITEM_USE1_FILE;
		extern LANDSTALKER_DATA const std::string ITEM_USE2_FILE;
		extern LANDSTALKER_DATA const std::string ITEM_POSTUSE_FILE;
	}

	namespace Audio
	{
		extern LANDSTALKER_DATA const std::string PCM_BANK_0_SECTION;
		extern LANDSTALKER_DATA const std::string PCM_BANK_1_SECTION;

		extern LANDSTALKER_DATA const std::string PCM_BANK_0_FILE;
		extern LANDSTALKER_DATA const std::string PCM_BANK_1_FILE;

		// PCM sample directory: 8-byte entries (rate, reserved, bank, reserved, length, start
		// offset) read from either the Z80 label below (ASM) or a fixed offset within the sound
		// driver binary (ROM) - see AudioData.
		extern LANDSTALKER_DATA const std::string PCM_TABLE_LABEL;
		extern LANDSTALKER_DATA const std::string PCM_TABLE_FILE;
		extern LANDSTALKER_DATA const std::string PCM_TABLE_SECTION;

		// Music: two swappable Z80 sound banks, each a `dw` pointer table (32 entries) followed
		// by the music track headers/data it indexes - see MusicData. Bank 3 covers music ids
		// 20h-3Fh, bank 4 covers 00h-1Fh. In ASM, the table is the anonymous `dw` list right after
		// each file's `org` (bank 3: file offset 0; bank 4: file offset 910h, after a mid-file
		// `org 8910h` following the included YM instrument data) - there is no label to Goto(), so
		// the fixed file offset below is used with Z80AsmFile::ReadBytesAt instead.
		extern LANDSTALKER_DATA const std::string MUSIC_BANK_3_FILE;
		extern LANDSTALKER_DATA const std::string MUSIC_BANK_4_FILE;
		extern LANDSTALKER_DATA const std::string MUSIC_BANK_3_SECTION;
		extern LANDSTALKER_DATA const std::string MUSIC_BANK_4_SECTION;
		extern LANDSTALKER_DATA const std::string MUSIC_BANK_3_TABLE_SECTION;
		extern LANDSTALKER_DATA const std::string MUSIC_BANK_4_TABLE_SECTION;
		constexpr std::size_t MUSIC_BANK_4_TABLE_ASM_OFFSET = 0x910;
		constexpr std::size_t MUSIC_TABLE_ENTRY_COUNT = 32;

		// SFX: a `pt_SFX` pointer table (58 entries) within the resident sound driver, followed by
		// the SFX headers/data it indexes - see MusicData. In ROM, pointers here (and within an SFX
		// header) are driver-relative, unlike the 8000h-based bank pointers above.
		extern LANDSTALKER_DATA const std::string SFX_FILE;
		extern LANDSTALKER_DATA const std::string SFX_TABLE_LABEL;
		extern LANDSTALKER_DATA const std::string SFX_TABLE_SECTION;
		// Read-only reference region for resolving SFX pointers in ROM - the driver binary itself
		// (cube.bin) is built from source and is not owned/injected by MusicData.
		extern LANDSTALKER_DATA const std::string SOUND_DRIVER_SECTION;
		constexpr std::size_t SFX_TABLE_ENTRY_COUNT = 58;

		// The instrument/frequency/pitch-effect parameter tables within the resident driver
		// (instrument_params.asm) - see MusicData::InstrumentParams. Fixed-position and
		// contiguous inside the driver, so (unlike the rest of the driver) directly injectable.
		extern LANDSTALKER_DATA const std::string INSTRUMENT_PARAMS_FILE;
		extern LANDSTALKER_DATA const std::string INSTRUMENT_PARAMS_SECTION;
	}

	namespace Sprites
	{
		extern LANDSTALKER_DATA const std::string POINTER;
		extern LANDSTALKER_DATA const std::string SPRITE_SECTION;
		extern LANDSTALKER_DATA const std::string SPRITE_LUT;
		extern LANDSTALKER_DATA const std::string SPRITE_ANIM_PTR_DATA;
		extern LANDSTALKER_DATA const std::string SPRITE_FRAME_PTR_DATA;
		extern LANDSTALKER_DATA const std::string SPRITE_FRAMES_DATA;
		extern LANDSTALKER_DATA const std::string SPRITE_GFX;
		extern LANDSTALKER_DATA const std::string SPRITE_ANIM;
		extern LANDSTALKER_DATA const std::string SPRITE_FRAME;

		extern LANDSTALKER_DATA const std::string PALETTE_DATA;
		extern LANDSTALKER_DATA const std::string PALETTE_LUT;
		extern LANDSTALKER_DATA const std::string PALETTE_LO_DATA;
		extern LANDSTALKER_DATA const std::string PALETTE_LO_LEA;
		extern LANDSTALKER_DATA const std::string PALETTE_LO;
		extern LANDSTALKER_DATA const std::string PALETTE_HI_DATA;
		extern LANDSTALKER_DATA const std::string PALETTE_HI;
		extern LANDSTALKER_DATA const std::string PALETTE_PROJECTILE_1;
		extern LANDSTALKER_DATA const std::string PALETTE_PROJECTILE_2;
		extern LANDSTALKER_DATA const std::string PALETTE_PROJECTILE_1_MOVEW1;
		extern LANDSTALKER_DATA const std::string PALETTE_PROJECTILE_1_MOVEW2;
		extern LANDSTALKER_DATA const std::string PALETTE_PROJECTILE_1_MOVEW3;
		extern LANDSTALKER_DATA const std::string PALETTE_PROJECTILE_1_MOVEW4;
		extern LANDSTALKER_DATA const std::string PALETTE_PROJECTILE_2_MOVEW1;
		extern LANDSTALKER_DATA const std::string PALETTE_PROJECTILE_2_MOVEW2;
		extern LANDSTALKER_DATA const std::string PALETTE_PROJECTILE_2_MOVEW3;
		extern LANDSTALKER_DATA const std::string PALETTE_PROJECTILE_2_MOVEW4;

		extern LANDSTALKER_DATA const std::string ITEM_PROPERTIES;
		extern LANDSTALKER_DATA const std::string ITEM_PROPERTIES_SECTION;
		extern LANDSTALKER_DATA const std::string SPRITE_BEHAVIOUR_OFFSETS;
		extern LANDSTALKER_DATA const std::string SPRITE_BEHAVIOUR_TABLE;
		extern LANDSTALKER_DATA const std::string SPRITE_BEHAVIOUR_SECTION;

		extern LANDSTALKER_DATA const std::string SPRITE_DATA_SECTION;
		extern LANDSTALKER_DATA const std::string SPRITE_VISIBILITY_FLAGS;
		extern LANDSTALKER_DATA const std::string ONE_TIME_EVENT_FLAGS;
		extern LANDSTALKER_DATA const std::string ROOM_CLEAR_FLAGS;
		extern LANDSTALKER_DATA const std::string LOCKED_DOOR_SPRITE_FLAGS;
		extern LANDSTALKER_DATA const std::string LOCKED_DOOR_SPRITE_FLAGS_LEA2;
		extern LANDSTALKER_DATA const std::string LOCKED_DOOR_SPRITE_FLAGS_LEA3;
		extern LANDSTALKER_DATA const std::string PERMANENT_SWITCH_FLAGS;
		extern LANDSTALKER_DATA const std::string SACRED_TREE_FLAGS;
		extern LANDSTALKER_DATA const std::string SACRED_TREE_FLAGS_LEA2;
		extern LANDSTALKER_DATA const std::string SPRITE_GFX_IDX_LOOKUP;
		extern LANDSTALKER_DATA const std::string SPRITE_DIMENSIONS_LOOKUP;
		extern LANDSTALKER_DATA const std::string ROOM_SPRITE_TABLE_OFFSETS;
		extern LANDSTALKER_DATA const std::string ENEMY_STATS;
		extern LANDSTALKER_DATA const std::string ROOM_SPRITE_TABLE;

		extern LANDSTALKER_DATA const std::string INVENTORY_ITEMS;
		extern LANDSTALKER_DATA const std::string INVENTORY_ITEMS_SECTION;
		extern LANDSTALKER_DATA const std::string EQUIP_INVENTORY_LAYOUT;
		extern LANDSTALKER_DATA const std::string EQUIP_INVENTORY_LAYOUT_SECTION;
		extern LANDSTALKER_DATA const std::string INPUT_PLAYBACK;
		extern LANDSTALKER_DATA const std::string INPUT_PLAYBACK_SECTION;
		extern LANDSTALKER_DATA const std::string FRIDAY_ANIMATION_DATA;   // include label in the top-level ASM
		extern LANDSTALKER_DATA const std::string FRIDAY_ANIMATION;        // per-table label pattern, e.g. FridayAnimation%d
		extern LANDSTALKER_DATA const std::string FRIDAY_ANIMATION_SECTION;
		extern LANDSTALKER_DATA const std::string CHARGED_SWORD_BOOST;         // charged-hit sword damage multipliers (4 words)
		extern LANDSTALKER_DATA const std::string CHARGED_SWORD_BOOST_SECTION;
		extern LANDSTALKER_DATA const std::string ARMOUR_DEFENCE;              // armour defence modifiers (5 words)
		extern LANDSTALKER_DATA const std::string ARMOUR_DEFENCE_SECTION;

		extern LANDSTALKER_DATA const std::string SPRITE_ANIM_FLAGS_LOOKUP;
		extern LANDSTALKER_DATA const std::string SPRITE_ANIM_FLAGS_LOOKUP_SECTION;

		// Entity spawn rules held as instruction operands and a small code table in
		// InitialiseSprites (see SpriteData::GetEntitySpawnRules). Each address label names an
		// immediate operand, which follows its opcode word - except the addq and lsr counts,
		// which sit inside the opcode word the label names, and the speed table, which is the
		// table itself.
		extern LANDSTALKER_DATA const std::string SPAWN_SPEED_TABLE;
		// The speed table's six bytes as a section, which the table is written back to (a
		// label's write holds no more than a long word).
		extern LANDSTALKER_DATA const std::string SPAWN_SPEED_TABLE_SECTION;
		extern LANDSTALKER_DATA const std::string SPAWN_FIRST_ITEM_CHECK;
		extern LANDSTALKER_DATA const std::string SPAWN_FIRST_ITEM_SUBTRACT;
		extern LANDSTALKER_DATA const std::string SPAWN_ITEM_FRAME_MASK;
		extern LANDSTALKER_DATA const std::string SPAWN_ITEM_ANIM_MASK;
		extern LANDSTALKER_DATA const std::string SPAWN_ITEM_ANIM_SHIFT;
		extern LANDSTALKER_DATA const std::string SPAWN_ITEM_SPRITE;
		extern LANDSTALKER_DATA const std::string SPAWN_CHEST_SPRITE;
		extern LANDSTALKER_DATA const std::string SPAWN_CHEST_OPENED_FRAME;
		extern LANDSTALKER_DATA const std::string SPAWN_CHEST_OPENED_SIZE;
		extern LANDSTALKER_DATA const std::string SPAWN_CHEST_OPENED_HEIGHT;
		extern LANDSTALKER_DATA const std::string SPAWN_ANIM_FLAGS_CHECK;
		extern LANDSTALKER_DATA const std::string SPAWN_ANIM_FLAGS_OFFSET;
		extern LANDSTALKER_DATA const std::string SPAWN_MIMIC_SPRITE;
		extern LANDSTALKER_DATA const std::string SPAWN_AMBUSH_ANIM;
		extern LANDSTALKER_DATA const std::string SPAWN_MUSHROOM_SPRITE;
		extern LANDSTALKER_DATA const std::string SPAWN_MUSHROOM_FRAME;
		extern LANDSTALKER_DATA const std::string SPAWN_WIDE_MIN_SIZE;
		extern LANDSTALKER_DATA const std::string SPAWN_WIDE_OFFSET_X;
		extern LANDSTALKER_DATA const std::string SPAWN_WIDE_OFFSET_Y;
		extern LANDSTALKER_DATA const std::string SPAWN_GHOST_SPRITE;
		extern LANDSTALKER_DATA const std::string SPAWN_GHOST_ANIM;
		// The behaviour the room's items load (move.w #BHVS_ITEM,d2), and the phase stagger
		// of the behaviour that is staggered (cmpi.w #behaviour,d0; addq.b #step and andi.b #mask
		// on g_BehavPhaseStagger).
		extern LANDSTALKER_DATA const std::string SPAWN_ITEM_BEHAVIOUR;
		extern LANDSTALKER_DATA const std::string SPAWN_STAGGER_BEHAVIOUR;
		extern LANDSTALKER_DATA const std::string SPAWN_STAGGER_STEP;
		extern LANDSTALKER_DATA const std::string SPAWN_STAGGER_MASK;
		// InitialiseSprites' Life Stock and item limit tests, cmpi.b #ITM_LIFESTOCK,d0 to
		// _itemCounted (a code shape, from this address).
		extern LANDSTALKER_DATA const std::string SPAWN_ITEM_LIMIT_CODE;
		// InitSpritePositions' test of a sprite it places, movea.l a1,a5 to the jsr
		// (j_MoveSpriteOffscreen).l of _chkGhost (a code shape, from this address).
		extern LANDSTALKER_DATA const std::string SPAWN_OVERLAP_CODE;
		// EB_ActivateSwitch, whole: the sound its trap #0 plays (see
		// SpriteData::GetBehaviourCodeRules; a code shape, from this address).
		extern LANDSTALKER_DATA const std::string SWITCH_SOUND_CODE;
		// The input playback's code (see SpriteData::GetInputPlaybackUses; code shapes, each from
		// its address): PlaybackInput, whole; ProcessControlScript, whole; HandleFloorDoorNE, SE and
		// SW, whole, and NW to its PlaybackInput call; HandleFloorDoor's first five instructions;
		// HandleIceNE..NW from their tst.w (the boots test before it is
		// Combat::ICE_*_BOOTS_CODE); _dmgFromFacing to _dmgRecoil's PlaybackInput call; PlayerDeath,
		// whole; _massanRescue's last three instructions; EB_LockPlayerInput, whole; the Stone
		// Warrior's and Gola's quake stun (tst.b (g_PlayerHurtTimer).l to their PlaybackInput call).
		extern LANDSTALKER_DATA const std::string PLAYBACK_INPUT_CODE;
		extern LANDSTALKER_DATA const std::string PLAYBACK_CONTROL_CODE;
		extern LANDSTALKER_DATA const std::string PLAYBACK_DOOR_NE_CODE;
		extern LANDSTALKER_DATA const std::string PLAYBACK_DOOR_SE_CODE;
		extern LANDSTALKER_DATA const std::string PLAYBACK_DOOR_SW_CODE;
		extern LANDSTALKER_DATA const std::string PLAYBACK_DOOR_NW_CODE;
		extern LANDSTALKER_DATA const std::string PLAYBACK_FLOOR_DOOR_CODE;
		extern LANDSTALKER_DATA const std::string PLAYBACK_ICE_NE_CODE;
		extern LANDSTALKER_DATA const std::string PLAYBACK_ICE_SE_CODE;
		extern LANDSTALKER_DATA const std::string PLAYBACK_ICE_SW_CODE;
		extern LANDSTALKER_DATA const std::string PLAYBACK_ICE_NW_CODE;
		extern LANDSTALKER_DATA const std::string PLAYBACK_RECOIL_CODE;
		extern LANDSTALKER_DATA const std::string PLAYBACK_DEATH_CODE;
		extern LANDSTALKER_DATA const std::string PLAYBACK_RESCUE_CODE;
		extern LANDSTALKER_DATA const std::string PLAYBACK_LOCK_CODE;
		extern LANDSTALKER_DATA const std::string PLAYBACK_STUN_STONE_WARRIOR_CODE;
		extern LANDSTALKER_DATA const std::string PLAYBACK_STUN_GOLA_CODE;
		// DamageRecoilCmd (combat.asm): the four recoil sequences, by facing (dc.b)
		extern LANDSTALKER_DATA const std::string DAMAGE_RECOIL_CMD;
		// The routines of loadroomsprites.asm holding those operands. A local (underscore)
		// label belongs to the routine before it, so these are the global labels the
		// operands fall under, not necessarily the routines that run them.
		extern LANDSTALKER_DATA const std::string SPAWN_SPEED_ROUTINE;
		extern LANDSTALKER_DATA const std::string SPAWN_CHEST_ROUTINE;
		extern LANDSTALKER_DATA const std::string SPAWN_POSE_ROUTINE;
		extern LANDSTALKER_DATA const std::string SPAWN_DIMENSIONS_ROUTINE;
		// The enemies' item drop chances: a table of words in GetEnemyStats (in the same code
		// file), which is its own (global) label, and the routine that reads it.
		extern LANDSTALKER_DATA const std::string SPAWN_ITEM_DROP_CHANCES;
		// Its eight words as a section, which they are written back to.
		extern LANDSTALKER_DATA const std::string SPAWN_ITEM_DROP_CHANCES_SECTION;
		extern LANDSTALKER_DATA const std::string SPAWN_ITEM_DROP_ROUTINE;

		// The entity types with enemy AI (see SpriteData::GetEnemyAiTypes): EnemyTable, a table
		// of words in DispatchEnemyAI's code ending with $FFFF, as an address and as a section
		// (its entries and the terminator, which they are written back to), and the routines
		// around it in the disassembly.
		extern LANDSTALKER_DATA const std::string ENEMY_AI_TABLE;
		extern LANDSTALKER_DATA const std::string ENEMY_AI_TABLE_SECTION;
		extern LANDSTALKER_DATA const std::string ENEMY_AI_DISPATCH_ROUTINE;
		extern LANDSTALKER_DATA const std::string ENEMY_AI_HANDLERS;

		// The physics rules the collision and gravity code keeps as operands, a table inside
		// the code and build-time code variants (see SpriteData::GetPhysicsRules).
		// InitPlayerForRoom: the immediate operands of ori.b #size,(a1)+ and move.b #height,(a1)+.
		extern LANDSTALKER_DATA const std::string PHYS_PLAYER_SIZE;
		extern LANDSTALKER_DATA const std::string PHYS_PLAYER_HEIGHT;
		// ProcessGravity: move.b FallAcceleration(pc,d0.w),d2 (the instruction), and the table
		// it reads (a section: the fall steps, without the $FF pad byte after them).
		extern LANDSTALKER_DATA const std::string PHYS_FALL_ACCEL_LOAD;
		extern LANDSTALKER_DATA const std::string PHYS_FALL_ACCEL_SECTION;
		// CalcSpriteHitbox: the immediate operand of cmpi.b #sprite,(SpriteGraphic-CentreX)(a1).
		extern LANDSTALKER_DATA const std::string PHYS_FLAT_TOP_CMP;
		// CollisionDetectNonHostile's _cnHostile (FIX_COLL_1), and the player's four
		// _xxCollide (FIX_COLL_2), NE, SE, SW and NW: the code itself.
		extern LANDSTALKER_DATA const std::string PHYS_NON_HOSTILE_HOSTILE;
		extern LANDSTALKER_DATA const std::string PHYS_COLLIDE_NE;
		extern LANDSTALKER_DATA const std::string PHYS_COLLIDE_SE;
		extern LANDSTALKER_DATA const std::string PHYS_COLLIDE_SW;
		extern LANDSTALKER_DATA const std::string PHYS_COLLIDE_NW;
		// The same in the disassembly: the routines and local labels they fall under.
		extern LANDSTALKER_DATA const std::string PHYS_PLAYER_ROUTINE;
		extern LANDSTALKER_DATA const std::string PHYS_GRAVITY_ROUTINE;
		extern LANDSTALKER_DATA const std::string PHYS_FALL_ACCEL_TABLE;
		extern LANDSTALKER_DATA const std::string PHYS_HITBOX_ROUTINE;
		extern LANDSTALKER_DATA const std::string PHYS_NON_HOSTILE_LABEL;
		// _<dir>Collide, _<dir>HurtPush and _<dir>Commit, with <dir> ne, se, sw or nw.
		extern LANDSTALKER_DATA const std::string PHYS_COLLIDE_LABEL;
		extern LANDSTALKER_DATA const std::string PHYS_HURT_PUSH_LABEL;
		extern LANDSTALKER_DATA const std::string PHYS_COMMIT_LABEL;
		// The build options deciding the code variants, and where a build gives them: the
		// disassembly's build.yaml (Builds: <name>: Source, Defines), or the
		// ";; BUILDOPTS = ... /e NAME=value;..." comment heading its entry point.
		extern LANDSTALKER_DATA const std::string PHYS_FIX_COLL_1;
		extern LANDSTALKER_DATA const std::string PHYS_FIX_COLL_2;
		// _checkAndHide (SPRITE_HIDE_CODE_FILE), which CheckFlagsToHideMultipleSprites
		// (SPRITE_HIDE_ROOM_CLEAR_ROUTINE, at ROOM_CLEAR_FLAGS: its lea) falls into and
		// CheckLockedDoorSpriteFlags (SPRITE_HIDE_LOCKED_DOOR_ROUTINE, at LOCKED_DOOR_SPRITE_FLAGS)
		// branches to: whether its hide writes $FFFF over every later slot's X:Y too, as the
		// SPRITE_HIDE_FIX build option builds it (see
		// SpriteData::EntitySpawnRules::flag_hides_clear_later_slots).
		extern LANDSTALKER_DATA const std::string SPRITE_HIDE_CODE_FILE;
		extern LANDSTALKER_DATA const std::string SPRITE_HIDE_ROOM_CLEAR_ROUTINE;
		extern LANDSTALKER_DATA const std::string SPRITE_HIDE_LOCKED_DOOR_ROUTINE;
		extern LANDSTALKER_DATA const std::string SPRITE_HIDE_FIX;
		// The floor handlers ProcessFloorType runs for the player (FloorTypeDispatch): the code of
		// HandleNoleStaircase, and of HandleGoddessStatue to its trap #0 sound (sections, read and
		// written through their shape), and the routines' names in the disassembly.
		extern LANDSTALKER_DATA const std::string PHYS_NOLE_STAIRCASE_CODE;
		extern LANDSTALKER_DATA const std::string PHYS_GODDESS_STATUE_CODE;
		extern LANDSTALKER_DATA const std::string PHYS_NOLE_STAIRCASE_ROUTINE;
		extern LANDSTALKER_DATA const std::string PHYS_GODDESS_STATUE_ROUTINE;
		// How LoadRoom_0 places the player in the room it loads: the code of SetPlayerArrivalZ
		// (in PHYS_PLAYER_FILE, a section read and written through its shape), and its name.
		extern LANDSTALKER_DATA const std::string PHYS_ARRIVAL_CODE;
		extern LANDSTALKER_DATA const std::string PHYS_ARRIVAL_ROUTINE;

		// The equipment rules the code keeps as an operand and two small tables inside the code
		// (see SpriteData::GetEquipmentRules). UpdatePlayerDefence: the immediate operand of
		// subi.b #ITM_STEELBREAST,d0 (the first breastplate). UpdateEquipPal: the item lists it
		// scans (sections of six bytes each), read with Graphics::SWORD_PAL_SWAPS and
		// ARMOUR_PAL_SWAPS, the lea instructions of the colour pairs they select.
		extern LANDSTALKER_DATA const std::string EQUIP_FIRST_BREASTPLATE;
		extern LANDSTALKER_DATA const std::string EQUIP_SWORD_PAL_ITEMS_SECTION;
		extern LANDSTALKER_DATA const std::string EQUIP_ARMOUR_PAL_ITEMS_SECTION;
		// The same in the disassembly: the routines and tables, and their code files.
		extern LANDSTALKER_DATA const std::string EQUIP_DEFENCE_ROUTINE;
		extern LANDSTALKER_DATA const std::string EQUIP_PAL_ROUTINE;
		extern LANDSTALKER_DATA const std::string EQUIP_PAL_SCAN_ROUTINE;
		extern LANDSTALKER_DATA const std::string EQUIP_SWORD_PAL_ITEMS;
		extern LANDSTALKER_DATA const std::string EQUIP_ARMOUR_PAL_ITEMS;
		extern LANDSTALKER_DATA const std::string EQUIP_DEFENCE_FILE;
		extern LANDSTALKER_DATA const std::string EQUIP_PAL_FILE;

		extern LANDSTALKER_DATA const std::string PALETTE_DATA_FILE;
		extern LANDSTALKER_DATA const std::string PALETTE_LUT_FILE;
		extern LANDSTALKER_DATA const std::string PALETTE_LO_FILE;
		extern LANDSTALKER_DATA const std::string PALETTE_HI_FILE;
		extern LANDSTALKER_DATA const std::string PALETTE_PROJECTILE_1_FILE;
		extern LANDSTALKER_DATA const std::string PALETTE_PROJECTILE_2_FILE;
		extern LANDSTALKER_DATA const std::string SPRITE_LUT_FILE;
		extern LANDSTALKER_DATA const std::string SPRITE_ANIMS_FILE;
		extern LANDSTALKER_DATA const std::string SPRITE_ANIM_FRAMES_FILE;
		extern LANDSTALKER_DATA const std::string SPRITE_FRAME_DATA_FILE;
		extern LANDSTALKER_DATA const std::string SPRITE_FRAME_FILE;
		extern LANDSTALKER_DATA const std::string ITEM_PROPERTIES_FILE;
		extern LANDSTALKER_DATA const std::string SPRITE_BEHAVIOUR_OFFSET_FILE;
		extern LANDSTALKER_DATA const std::string SPRITE_BEHAVIOUR_TABLE_FILE;
		extern LANDSTALKER_DATA const std::string SPRITE_ANIM_FLAGS_LOOKUP_FILE;
		extern LANDSTALKER_DATA const std::string SPRITE_VISIBILITY_FLAGS_FILE;
		extern LANDSTALKER_DATA const std::string ONE_TIME_EVENT_FLAGS_FILE;
		extern LANDSTALKER_DATA const std::string ROOM_CLEAR_FLAGS_FILE;
		extern LANDSTALKER_DATA const std::string LOCKED_DOOR_SPRITE_FLAGS_FILE;
		extern LANDSTALKER_DATA const std::string PERMANENT_SWITCH_FLAGS_FILE;
		extern LANDSTALKER_DATA const std::string SACRED_TREE_FLAGS_FILE;
		extern LANDSTALKER_DATA const std::string SPRITE_GFX_IDX_LOOKUP_FILE;
		extern LANDSTALKER_DATA const std::string SPRITE_DIMENSIONS_LOOKUP_FILE;
		extern LANDSTALKER_DATA const std::string ROOM_SPRITE_TABLE_OFFSETS_FILE;
		extern LANDSTALKER_DATA const std::string ENEMY_STATS_FILE;
		extern LANDSTALKER_DATA const std::string ROOM_SPRITE_TABLE_FILE;
		extern LANDSTALKER_DATA const std::string INVENTORY_ITEMS_FILE;
		extern LANDSTALKER_DATA const std::string EQUIP_INVENTORY_LAYOUT_FILE;
		extern LANDSTALKER_DATA const std::string INPUT_PLAYBACK_FILE;
		extern LANDSTALKER_DATA const std::string FRIDAY_ANIMATION_DATA_FILE; // the fridayanimationdata.asm include
		extern LANDSTALKER_DATA const std::string FRIDAY_ANIMATION_FILE;      // per-table binary pattern, e.g. fridayanim%02d.bin
		extern LANDSTALKER_DATA const std::string DAMAGE_CONSTANTS_FILE;      // damage.inc (sword/armour damage modifiers)
		// The code file holding the entity spawn rules, included unlabelled, and the sprite
		// constants (SpriteB_*) its operands name.
		extern LANDSTALKER_DATA const std::string SPAWN_CODE_FILE;
		extern LANDSTALKER_DATA const std::string SPRITE_CONSTANTS_FILE;
		// The code file holding the behaviour commands' handlers (EB_ActivateSwitch)
		extern LANDSTALKER_DATA const std::string BEHAVIOUR_CODE_FILE;
		// The code files holding the rest of the input playback's code (see PLAYBACK_INPUT_CODE)
		extern LANDSTALKER_DATA const std::string PLAYBACK_INPUT_CODE_FILE;
		extern LANDSTALKER_DATA const std::string PLAYBACK_CONTROL_CODE_FILE;
		extern LANDSTALKER_DATA const std::string PLAYBACK_FLOOR_CODE_FILE;
		extern LANDSTALKER_DATA const std::string PLAYBACK_COMBAT_CODE_FILE;
		extern LANDSTALKER_DATA const std::string PLAYBACK_RESCUE_CODE_FILE;
		extern LANDSTALKER_DATA const std::string PLAYBACK_GOLA_CODE_FILE;
		extern LANDSTALKER_DATA const std::string PLAYBACK_STONE_WARRIOR_CODE_FILE;
		// The code file holding EnemyTable (an unlabelled include)
		extern LANDSTALKER_DATA const std::string ENEMY_AI_FILE;
		// The code files holding the physics rules (unlabelled includes, as the spawn code is),
		// and the disassembly's build list, next to its entry points.
		extern LANDSTALKER_DATA const std::string PHYS_PLAYER_FILE;
		extern LANDSTALKER_DATA const std::string PHYS_GRAVITY_FILE;
		extern LANDSTALKER_DATA const std::string PHYS_HITBOX_FILE;
		extern LANDSTALKER_DATA const std::string PHYS_COLLISION_FILE;
		extern LANDSTALKER_DATA const std::string PHYS_MOVEMENT_FILE;
		extern LANDSTALKER_DATA const std::string PHYS_FLOOR_FILE;
		extern LANDSTALKER_DATA const std::string BUILD_LIST_FILE;
	}

	namespace Strings
	{
		extern LANDSTALKER_DATA const std::string REGION_CHECK;
		extern LANDSTALKER_DATA const std::string REGION_CHECK_ROUTINE;
		extern LANDSTALKER_DATA const std::string REGION_CHECK_STRINGS;
		extern LANDSTALKER_DATA const std::string REGION_CHECK_DATA_SECTION;
		extern LANDSTALKER_DATA const std::string REGION_ERROR_LINE1;
		extern LANDSTALKER_DATA const std::string REGION_ERROR_NTSC;
		extern LANDSTALKER_DATA const std::string REGION_ERROR_PAL;
		extern LANDSTALKER_DATA const std::string REGION_ERROR_LINE3;
		extern LANDSTALKER_DATA const std::string STRING_SECTION;
		extern LANDSTALKER_DATA const std::string STRING_BANK;
		extern LANDSTALKER_DATA const std::string STRING_BANK_PTR;
		extern LANDSTALKER_DATA const std::string STRING_BANK_PTR_DATA;
		extern LANDSTALKER_DATA const std::string STRING_BANK_PTR_PTR;
		extern LANDSTALKER_DATA const std::string STRING_PTRS;
		extern LANDSTALKER_DATA const std::string HUFFMAN_SECTION;
		extern LANDSTALKER_DATA const std::string HUFFMAN_OFFSETS;
		extern LANDSTALKER_DATA const std::string HUFFMAN_TABLES;

		extern LANDSTALKER_DATA const std::string STRING_TABLE_DATA;
		extern LANDSTALKER_DATA const std::string SAVE_GAME_LOCATIONS;
		extern LANDSTALKER_DATA const std::string SAVE_GAME_LOCATIONS_LEA;
		extern LANDSTALKER_DATA const std::string ISLAND_MAP_LOCATIONS;
		extern LANDSTALKER_DATA const std::string CHAR_NAME_TABLE;
		extern LANDSTALKER_DATA const std::string SPECIAL_CHAR_NAME_TABLE;
		extern LANDSTALKER_DATA const std::string DEFAULT_NAME;
		extern LANDSTALKER_DATA const std::string ITEM_NAME_TABLE;
		extern LANDSTALKER_DATA const std::string MENU_STRING_TABLE;

		extern LANDSTALKER_DATA const std::string INTRO_STRING_DATA;
		extern LANDSTALKER_DATA const std::string INTRO_STRING_PTRS;
		extern LANDSTALKER_DATA const std::string INTRO_STRING;
		extern LANDSTALKER_DATA const std::string END_CREDIT_STRING_SECTION;
		extern LANDSTALKER_DATA const std::string END_CREDIT_STRINGS;

		extern LANDSTALKER_DATA const std::string SPRITE_TALK_SFX;
		extern LANDSTALKER_DATA const std::string SPRITE_TALK_SFX_SECTION;
		extern LANDSTALKER_DATA const std::string CHARACTER_TALK_SFX;
		extern LANDSTALKER_DATA const std::string CHARACTER_TALK_SFX_SECTION;

		extern LANDSTALKER_DATA const std::string CUTSCENE_SCRIPT_TABLE;
		extern LANDSTALKER_DATA const std::string ROOM_CHARACTER_TABLE;
		extern LANDSTALKER_DATA const std::string CHARACTER_SCRIPT_TABLE;
		extern LANDSTALKER_DATA const std::string MAIN_SCRIPT_TABLE;
		extern LANDSTALKER_DATA const std::string MISC_SCRIPT_SECTION;
		extern LANDSTALKER_DATA const std::string MAIN_SCRIPT_SECTION;
		extern LANDSTALKER_DATA const std::string ROOM_CHARACTER_TABLE_SECTION;

		extern LANDSTALKER_DATA const std::string STRINGS_FILE;
		extern LANDSTALKER_DATA const std::string STRING_PTR_FILE;
		extern LANDSTALKER_DATA const std::string STRING_BANK_PTR_FILE;
		extern LANDSTALKER_DATA const std::string STRING_BANK_FILE;
		extern LANDSTALKER_DATA const std::string STRING_BANK_FILE_PATTERN;
		extern LANDSTALKER_DATA const std::string REGION_CHECK_FILE;
		extern LANDSTALKER_DATA const std::string REGION_CHECK_STRINGS_FILE;
		extern LANDSTALKER_DATA const std::string REGION_CHECK_ROUTINE_FILE;
		extern LANDSTALKER_DATA const std::string HUFFMAN_OFFSETS_FILE;
		extern LANDSTALKER_DATA const std::string HUFFMAN_TABLE_FILE;
		extern LANDSTALKER_DATA const std::string STRING_TABLE_DATA_FILE;
		extern LANDSTALKER_DATA const std::string SAVE_GAME_LOCATIONS_FILE;
		extern LANDSTALKER_DATA const std::string ISLAND_MAP_LOCATIONS_FILE;
		extern LANDSTALKER_DATA const std::string CHAR_NAME_TABLE_FILE;
		extern LANDSTALKER_DATA const std::string SPECIAL_CHAR_NAME_TABLE_FILE;
		extern LANDSTALKER_DATA const std::string DEFAULT_NAME_FILE;
		extern LANDSTALKER_DATA const std::string ITEM_NAME_TABLE_FILE;
		extern LANDSTALKER_DATA const std::string MENU_STRING_TABLE_FILE;
		extern LANDSTALKER_DATA const std::string INTRO_STRING_DATA_FILE;
		extern LANDSTALKER_DATA const std::string INTRO_STRING_PTRS_FILE;
		extern LANDSTALKER_DATA const std::string INTRO_STRING_FILE;
		extern LANDSTALKER_DATA const std::string END_CREDIT_STRINGS_FILE;
		extern LANDSTALKER_DATA const std::string CHARSET_DATA_FILE;
		extern LANDSTALKER_DATA const std::string CHARSET_CONSTANTS_FILE;
		extern LANDSTALKER_DATA const std::string SPRITE_TALK_SFX_FILE;
		extern LANDSTALKER_DATA const std::string CHARACTER_TALK_SFX_FILE;
		extern LANDSTALKER_DATA const std::string CUTSCENE_SCRIPT_FILE;
		extern LANDSTALKER_DATA const std::string ROOM_DIALOGUE_TABLE_FILE;
		extern LANDSTALKER_DATA const std::string CHARACTER_SCRIPT_FILE;
		extern LANDSTALKER_DATA const std::string MAIN_SCRIPT_FILE;
	}

	namespace Graphics
	{
		extern LANDSTALKER_DATA const std::string SYS_FONT;
		extern LANDSTALKER_DATA const std::string SYS_FONT_SIZE;
		extern LANDSTALKER_DATA const std::string MAIN_FONT;
		extern LANDSTALKER_DATA const std::string MAIN_FONT_PTR;

		extern LANDSTALKER_DATA const std::string INV_SECTION;
		extern LANDSTALKER_DATA const std::string INV_FONT;
		extern LANDSTALKER_DATA const std::string INV_FONT_SIZE;
		extern LANDSTALKER_DATA const std::string INV_CURSOR;
		extern LANDSTALKER_DATA const std::string INV_CURSOR_SIZE;
		extern LANDSTALKER_DATA const std::string INV_ARROW;
		extern LANDSTALKER_DATA const std::string INV_ARROW_SIZE;
		extern LANDSTALKER_DATA const std::string INV_UNUSED1;
		extern LANDSTALKER_DATA const std::string INV_UNUSED1_PLUS6;
		extern LANDSTALKER_DATA const std::string INV_UNUSED1_SIZE;
		extern LANDSTALKER_DATA const std::string INV_UNUSED2;
		extern LANDSTALKER_DATA const std::string INV_UNUSED2_PLUS4;
		extern LANDSTALKER_DATA const std::string INV_UNUSED2_SIZE;
		extern LANDSTALKER_DATA const std::string INV_PAL1;
		extern LANDSTALKER_DATA const std::string INV_PAL2;
		extern LANDSTALKER_DATA const std::string INV_ITEM_PAL;
		extern LANDSTALKER_DATA const std::string INV_ITEM_PAL_SECTION;

		extern LANDSTALKER_DATA const std::string DOWN_ARROW;
		extern LANDSTALKER_DATA const std::string DOWN_ARROW_SECTION;
		extern LANDSTALKER_DATA const std::string RIGHT_ARROW;
		extern LANDSTALKER_DATA const std::string RIGHT_ARROW_SECTION;
		extern LANDSTALKER_DATA const std::string TEXTBOX_2LINE_MAP;
		extern LANDSTALKER_DATA const std::string TEXTBOX_3LINE_MAP;

		extern LANDSTALKER_DATA const std::string PLAYER_PAL;
		extern LANDSTALKER_DATA const std::string HUD_PAL;
		extern LANDSTALKER_DATA const std::string HUD_PAL_LEA2;
		extern LANDSTALKER_DATA const std::string MISC_PAL_SECTION;
		extern LANDSTALKER_DATA const std::string EQUIP_PAL_SECTION;
		extern LANDSTALKER_DATA const std::string SWORD_PAL_SWAPS;
		extern LANDSTALKER_DATA const std::string ARMOUR_PAL_SWAPS;

		extern LANDSTALKER_DATA const std::string STATUS_FX_POINTERS;
		extern LANDSTALKER_DATA const std::string STATUS_FX_DATA;
		extern LANDSTALKER_DATA const std::string STATUS_FX_POISON;
		extern LANDSTALKER_DATA const std::string STATUS_FX_POISON_FRAME;
		extern LANDSTALKER_DATA const std::string STATUS_FX_CONFUSION;
		extern LANDSTALKER_DATA const std::string STATUS_FX_CONFUSION_FRAME;
		extern LANDSTALKER_DATA const std::string STATUS_FX_PARALYSIS;
		extern LANDSTALKER_DATA const std::string STATUS_FX_PARALYSIS_FRAME;
		extern LANDSTALKER_DATA const std::string STATUS_FX_CURSE;
		extern LANDSTALKER_DATA const std::string STATUS_FX_CURSE_FRAME;
		extern LANDSTALKER_DATA const std::string STATUS_FX_SECTION;

		extern LANDSTALKER_DATA const std::string SWORD_FX_DATA;
		extern LANDSTALKER_DATA const std::string INV_TILEMAP;
		extern LANDSTALKER_DATA const std::string SWORD_MAGIC;
		extern LANDSTALKER_DATA const std::string SWORD_MAGIC_LEA;
		extern LANDSTALKER_DATA const std::string SWORD_THUNDER;
		extern LANDSTALKER_DATA const std::string SWORD_THUNDER_LEA;
		extern LANDSTALKER_DATA const std::string SWORD_GAIA;
		extern LANDSTALKER_DATA const std::string SWORD_ICE;
		extern LANDSTALKER_DATA const std::string SWORD_ICE_LEA;
		extern LANDSTALKER_DATA const std::string COINFALL;
		extern LANDSTALKER_DATA const std::string SWORD_FX_SECTION;

		extern LANDSTALKER_DATA const std::string HUD_SECTION;
		extern LANDSTALKER_DATA const std::string HUD_TILEMAP;
		extern LANDSTALKER_DATA const std::string HUD_TILESET;

		extern LANDSTALKER_DATA const std::string ISLAND_MAP_DATA;
		extern LANDSTALKER_DATA const std::string ISLAND_MAP_FG_TILES;
		extern LANDSTALKER_DATA const std::string ISLAND_MAP_FG_MAP;
		extern LANDSTALKER_DATA const std::string ISLAND_MAP_FG_PAL;
		extern LANDSTALKER_DATA const std::string ISLAND_MAP_BG_TILES;
		extern LANDSTALKER_DATA const std::string ISLAND_MAP_BG_MAP;
		extern LANDSTALKER_DATA const std::string ISLAND_MAP_BG_PAL;
		extern LANDSTALKER_DATA const std::string ISLAND_MAP_DOTS;
		extern LANDSTALKER_DATA const std::string ISLAND_MAP_FRIDAY;

		extern LANDSTALKER_DATA const std::string LITHOGRAPH_DATA;
		extern LANDSTALKER_DATA const std::string LITHOGRAPH_PAL;
		extern LANDSTALKER_DATA const std::string LITHOGRAPH_TILES;
		extern LANDSTALKER_DATA const std::string LITHOGRAPH_MAP;

		extern LANDSTALKER_DATA const std::string SEGA_LOGO_DATA;
		extern LANDSTALKER_DATA const std::string SEGA_LOGO_ROUTINES1;
		extern LANDSTALKER_DATA const std::string SEGA_LOGO_PAL;
		extern LANDSTALKER_DATA const std::string SEGA_LOGO_PAL_LEA;
		extern LANDSTALKER_DATA const std::string SEGA_LOGO_ROUTINES2;
		extern LANDSTALKER_DATA const std::string SEGA_LOGO_TILES;

		extern LANDSTALKER_DATA const std::string CLIMAX_LOGO_DATA;
		extern LANDSTALKER_DATA const std::string CLIMAX_LOGO_PAL;
		extern LANDSTALKER_DATA const std::string CLIMAX_LOGO_TILES;
		extern LANDSTALKER_DATA const std::string CLIMAX_LOGO_MAP;

		extern LANDSTALKER_DATA const std::string TITLE_DATA;
		extern LANDSTALKER_DATA const std::string TITLE_PALETTE_BLUE;
		extern LANDSTALKER_DATA const std::string TITLE_PALETTE_BLUE_LEA;
		extern LANDSTALKER_DATA const std::string TITLE_PALETTE_YELLOW;
		extern LANDSTALKER_DATA const std::string TITLE_PALETTE_YELLOW_LEA;
		extern LANDSTALKER_DATA const std::string TITLE_1_TILES;
		extern LANDSTALKER_DATA const std::string TITLE_1_MAP;
		extern LANDSTALKER_DATA const std::string TITLE_2_TILES;
		extern LANDSTALKER_DATA const std::string TITLE_2_MAP;
		extern LANDSTALKER_DATA const std::string TITLE_3_TILES;
		extern LANDSTALKER_DATA const std::string TITLE_3_MAP;
		extern LANDSTALKER_DATA const std::string TITLE_3_PAL;
		extern LANDSTALKER_DATA const std::string TITLE_3_PAL_LEA2;
		extern LANDSTALKER_DATA const std::string TITLE_3_PAL_LEA3;
		extern LANDSTALKER_DATA const std::string TITLE_3_PAL_LEA4;
		extern LANDSTALKER_DATA const std::string TITLE_3_PAL_HIGHLIGHT;
		extern LANDSTALKER_DATA const std::string TITLE_ROUTINES_1;
		extern LANDSTALKER_DATA const std::string TITLE_ROUTINES_2;
		extern LANDSTALKER_DATA const std::string TITLE_ROUTINES_3;

		extern LANDSTALKER_DATA const std::string GAME_LOAD_DATA;
		extern LANDSTALKER_DATA const std::string GAME_LOAD_ROUTINES_1;
		extern LANDSTALKER_DATA const std::string GAME_LOAD_ROUTINES_2;
		extern LANDSTALKER_DATA const std::string GAME_LOAD_ROUTINES_3;
		extern LANDSTALKER_DATA const std::string GAME_LOAD_ROUTINES_4;
		extern LANDSTALKER_DATA const std::string GAME_LOAD_PALETTE;
		extern LANDSTALKER_DATA const std::string GAME_LOAD_PALETTE_LEA;
		extern LANDSTALKER_DATA const std::string GAME_LOAD_PLAYER_PALETTE;
		extern LANDSTALKER_DATA const std::string GAME_LOAD_CHARS;
		extern LANDSTALKER_DATA const std::string GAME_LOAD_TILES;
		extern LANDSTALKER_DATA const std::string GAME_LOAD_MAP;

		extern LANDSTALKER_DATA const std::string END_CREDITS_DATA;
		extern LANDSTALKER_DATA const std::string END_CREDITS_PAL;
		extern LANDSTALKER_DATA const std::string END_CREDITS_FONT;
		extern LANDSTALKER_DATA const std::string END_CREDITS_LOGOS;
		extern LANDSTALKER_DATA const std::string END_CREDITS_MAP;

		extern LANDSTALKER_DATA const std::string INV_GRAPHICS_FILE;
		extern LANDSTALKER_DATA const std::string SYS_FONT_FILE;
		extern LANDSTALKER_DATA const std::string INV_FONT_FILE;
		extern LANDSTALKER_DATA const std::string INV_FONT_LARGE_FILE;
		extern LANDSTALKER_DATA const std::string MAIN_FONT_FILE;
		extern LANDSTALKER_DATA const std::string INV_CURSOR_FILE;
		extern LANDSTALKER_DATA const std::string INV_ARROW_FILE;
		extern LANDSTALKER_DATA const std::string INV_UNUSED1_FILE;
		extern LANDSTALKER_DATA const std::string INV_UNUSED2_FILE;
		extern LANDSTALKER_DATA const std::string INV_PAL1_FILE;
		extern LANDSTALKER_DATA const std::string INV_PAL2_FILE;
		extern LANDSTALKER_DATA const std::string PLAYER_PAL_FILE;
		extern LANDSTALKER_DATA const std::string HUD_PAL_FILE;
		extern LANDSTALKER_DATA const std::string INV_ITEM_PAL_FILE;
		extern LANDSTALKER_DATA const std::string SWORD_PAL_FILE;
		extern LANDSTALKER_DATA const std::string ARMOUR_PAL_FILE;
		extern LANDSTALKER_DATA const std::string DOWN_ARROW_FILE;
		extern LANDSTALKER_DATA const std::string RIGHT_ARROW_FILE;
		extern LANDSTALKER_DATA const std::string STATUS_FX_POINTER_FILE;
		extern LANDSTALKER_DATA const std::string STATUS_FX_DATA_FILE;
		extern LANDSTALKER_DATA const std::string STATUS_FX_POISON_FILE;
		extern LANDSTALKER_DATA const std::string STATUS_FX_CONFUSION_FILE;
		extern LANDSTALKER_DATA const std::string STATUS_FX_PARALYSIS_FILE;
		extern LANDSTALKER_DATA const std::string STATUS_FX_CURSE_FILE;
		extern LANDSTALKER_DATA const std::string SWORD_FX_DATA_FILE;
		extern LANDSTALKER_DATA const std::string INV_TILEMAP_FILE;
		extern LANDSTALKER_DATA const std::string SWORD_MAGIC_FILE;
		extern LANDSTALKER_DATA const std::string SWORD_THUNDER_FILE;
		extern LANDSTALKER_DATA const std::string SWORD_GAIA_FILE;
		extern LANDSTALKER_DATA const std::string SWORD_ICE_FILE;
		extern LANDSTALKER_DATA const std::string COINFALL_FILE;
		extern LANDSTALKER_DATA const std::string TEXTBOX_2LINE_MAP_FILE;
		extern LANDSTALKER_DATA const std::string TEXTBOX_3LINE_MAP_FILE;
		extern LANDSTALKER_DATA const std::string HUD_TILEMAP_FILE;
		extern LANDSTALKER_DATA const std::string HUD_TILESET_FILE;
		extern LANDSTALKER_DATA const std::string END_CREDITS_DATA_FILE;
		extern LANDSTALKER_DATA const std::string END_CREDITS_PAL_FILE;
		extern LANDSTALKER_DATA const std::string END_CREDITS_FONT_FILE;
		extern LANDSTALKER_DATA const std::string END_CREDITS_LOGOS_FILE;
		extern LANDSTALKER_DATA const std::string END_CREDITS_MAP_FILE;
		extern LANDSTALKER_DATA const std::string ISLAND_MAP_DATA_FILE;
		extern LANDSTALKER_DATA const std::string ISLAND_MAP_FG_TILES_FILE;
		extern LANDSTALKER_DATA const std::string ISLAND_MAP_FG_MAP_FILE;
		extern LANDSTALKER_DATA const std::string ISLAND_MAP_BG_TILES_FILE;
		extern LANDSTALKER_DATA const std::string ISLAND_MAP_BG_MAP_FILE;
		extern LANDSTALKER_DATA const std::string ISLAND_MAP_DOTS_FILE;
		extern LANDSTALKER_DATA const std::string ISLAND_MAP_FRIDAY_FILE;
		extern LANDSTALKER_DATA const std::string ISLAND_MAP_FG_PAL_FILE;
		extern LANDSTALKER_DATA const std::string ISLAND_MAP_BG_PAL_FILE;
		extern LANDSTALKER_DATA const std::string TITLE_DATA_FILE;
		extern LANDSTALKER_DATA const std::string TITLE_PALETTE_BLUE_FILE;
		extern LANDSTALKER_DATA const std::string TITLE_PALETTE_YELLOW_FILE;
		extern LANDSTALKER_DATA const std::string TITLE_1_TILES_FILE;
		extern LANDSTALKER_DATA const std::string TITLE_1_MAP_FILE;
		extern LANDSTALKER_DATA const std::string TITLE_2_TILES_FILE;
		extern LANDSTALKER_DATA const std::string TITLE_2_MAP_FILE;
		extern LANDSTALKER_DATA const std::string TITLE_3_TILES_FILE;
		extern LANDSTALKER_DATA const std::string TITLE_3_MAP_FILE;
		extern LANDSTALKER_DATA const std::string TITLE_3_PAL_FILE;
		extern LANDSTALKER_DATA const std::string TITLE_3_PAL_HIGHLIGHT_FILE;
		extern LANDSTALKER_DATA const std::string TITLE_ROUTINES_1_FILE;
		extern LANDSTALKER_DATA const std::string TITLE_ROUTINES_2_FILE;
		extern LANDSTALKER_DATA const std::string TITLE_ROUTINES_3_FILE;
		extern LANDSTALKER_DATA const std::string LITHOGRAPH_DATA_FILE;
		extern LANDSTALKER_DATA const std::string LITHOGRAPH_PAL_FILE;
		extern LANDSTALKER_DATA const std::string LITHOGRAPH_TILES_FILE;
		extern LANDSTALKER_DATA const std::string LITHOGRAPH_MAP_FILE;
		extern LANDSTALKER_DATA const std::string SEGA_LOGO_DATA_FILE;
		extern LANDSTALKER_DATA const std::string SEGA_LOGO_ROUTINES1_FILE;
		extern LANDSTALKER_DATA const std::string SEGA_LOGO_PAL_FILE;
		extern LANDSTALKER_DATA const std::string SEGA_LOGO_ROUTINES2_FILE;
		extern LANDSTALKER_DATA const std::string SEGA_LOGO_TILES_FILE;
		extern LANDSTALKER_DATA const std::string CLIMAX_LOGO_DATA_FILE;
		extern LANDSTALKER_DATA const std::string CLIMAX_LOGO_PAL_FILE;
		extern LANDSTALKER_DATA const std::string CLIMAX_LOGO_TILES_FILE;
		extern LANDSTALKER_DATA const std::string CLIMAX_LOGO_MAP_FILE;
		extern LANDSTALKER_DATA const std::string GAME_LOAD_DATA_FILE;
		extern LANDSTALKER_DATA const std::string GAME_LOAD_ROUTINES_1_FILE;
		extern LANDSTALKER_DATA const std::string GAME_LOAD_ROUTINES_2_FILE;
		extern LANDSTALKER_DATA const std::string GAME_LOAD_ROUTINES_3_FILE;
		extern LANDSTALKER_DATA const std::string GAME_LOAD_ROUTINES_4_FILE;
		extern LANDSTALKER_DATA const std::string GAME_LOAD_PALETTE_FILE;
		extern LANDSTALKER_DATA const std::string GAME_LOAD_PLAYER_PALETTE_FILE;
		extern LANDSTALKER_DATA const std::string GAME_LOAD_CHARS_FILE;
		extern LANDSTALKER_DATA const std::string GAME_LOAD_TILES_FILE;
		extern LANDSTALKER_DATA const std::string GAME_LOAD_MAP_FILE;
	}

	namespace Tilesets
	{
		extern LANDSTALKER_DATA const std::string INTRO_FONT;
		extern LANDSTALKER_DATA const std::string INTRO_FONT_PTR;
		extern LANDSTALKER_DATA const std::string DATA_LOC;
		extern LANDSTALKER_DATA const std::string PTRTAB_LOC;
		extern LANDSTALKER_DATA const std::string ANIM_DATA_LOC;
		extern LANDSTALKER_DATA const std::string ANIM_LIST_LOC;
		extern LANDSTALKER_DATA const std::string ANIM_IDX_LOC;
		extern LANDSTALKER_DATA const std::string PTRTAB_BEGIN_LOC;
		extern LANDSTALKER_DATA const std::string PTR_LOC;
		extern LANDSTALKER_DATA const std::string LABEL_FORMAT_STRING;
		extern LANDSTALKER_DATA const std::string ANIM_LABEL_FORMAT_STRING;
		extern LANDSTALKER_DATA const std::string ANIM_PTR_LABEL_FORMAT_STRING;
		extern LANDSTALKER_DATA const std::string SECTION;

		extern LANDSTALKER_DATA const std::string ANIM_FILENAME_FORMAT_STRING;
		extern LANDSTALKER_DATA const std::string FILENAME_FORMAT_STRING;
		extern LANDSTALKER_DATA const std::string INTRO_FONT_FILENAME;
		extern LANDSTALKER_DATA const std::string INCLUDE_FILE;
		extern LANDSTALKER_DATA const std::string PTRTAB_FILE;
		extern LANDSTALKER_DATA const std::string ANIM_FILE;
	}

	namespace Blocksets
	{
		extern LANDSTALKER_DATA const std::string PRI_PTRS;
		extern LANDSTALKER_DATA const std::string SEC_PTRS;
		extern LANDSTALKER_DATA const std::string DATA;
		extern LANDSTALKER_DATA const std::string POINTER;
		extern LANDSTALKER_DATA const std::string PRI_LABEL;
		extern LANDSTALKER_DATA const std::string SECTION;
		extern LANDSTALKER_DATA const std::string SEC_LABEL;
		extern LANDSTALKER_DATA const std::string BLOCKSET_LABEL;

		extern LANDSTALKER_DATA const std::string PRI_PTR_FILE;
		extern LANDSTALKER_DATA const std::string SEC_PTR_FILE;
		extern LANDSTALKER_DATA const std::string DATA_FILE;
		extern LANDSTALKER_DATA const std::string BLOCKSET_FILE;
	}

	namespace Rooms
	{
		extern LANDSTALKER_DATA const std::string ROOM_DATA_PTR;
		extern LANDSTALKER_DATA const std::string ROOM_DATA;
		extern LANDSTALKER_DATA const std::string MAP_DATA;
		extern LANDSTALKER_DATA const std::string ROOM_EXITS_PTR;
		extern LANDSTALKER_DATA const std::string ROOM_EXITS;
		extern LANDSTALKER_DATA const std::string ROOM_PALS_PTR;
		extern LANDSTALKER_DATA const std::string ROOM_PALS;
		extern LANDSTALKER_DATA const std::string ROOM_PAL_NAME;
		extern LANDSTALKER_DATA const std::string PALETTE_FORMAT_STRING;
		extern LANDSTALKER_DATA const std::string MAP_FORMAT_STRING;
		extern LANDSTALKER_DATA const std::string ROOM_FALL_DEST;
		extern LANDSTALKER_DATA const std::string ROOM_CLIMB_DEST;
		extern LANDSTALKER_DATA const std::string ROOM_TRANSITIONS;
		extern LANDSTALKER_DATA const std::string PALETTE_LAVA;
		extern LANDSTALKER_DATA const std::string PALETTE_WARP;
		extern LANDSTALKER_DATA const std::string PALETTE_LANTERN;
		extern LANDSTALKER_DATA const std::string CHEST_CONTENTS;
		extern LANDSTALKER_DATA const std::string CHEST_OFFSETS;

		extern LANDSTALKER_DATA const std::string MISC_WARP_SECTION;
		extern LANDSTALKER_DATA const std::string FALL_TABLE_LEA_LOC;
		extern LANDSTALKER_DATA const std::string CLIMB_TABLE_LEA_LOC;
		extern LANDSTALKER_DATA const std::string TRANSITION_TABLE_LEA_LOC1;
		extern LANDSTALKER_DATA const std::string TRANSITION_TABLE_LEA_LOC2;
		// CheckForRoomTransition and GetOriginalRoomNum, which read RoomTransitionLookup (the
		// first starts 4 bytes before TRANSITION_TABLE_LEA_LOC1; see
		// RoomData::GetRoomTransitionsError)
		extern LANDSTALKER_DATA const std::string CHECK_ROOM_TRANSITION_ROUTINE;
		extern LANDSTALKER_DATA const std::string GET_ORIGINAL_ROOM_ROUTINE;
		extern LANDSTALKER_DATA const std::string ROOM_DATA_SECTION;
		extern LANDSTALKER_DATA const std::string CHEST_SECTION;

		extern LANDSTALKER_DATA const std::string ROOM_VISIT_FLAGS;

		extern LANDSTALKER_DATA const std::string DOOR_OFFSET_TABLE;
		extern LANDSTALKER_DATA const std::string DOOR_TABLE;
		extern LANDSTALKER_DATA const std::string DOOR_TABLE_SECTION;
		extern LANDSTALKER_DATA const std::string GFX_SWAP_FLAGS;
		extern LANDSTALKER_DATA const std::string GFX_SWAP_LOCKED_DOOR_FLAGS_LEA1;
		extern LANDSTALKER_DATA const std::string GFX_SWAP_LOCKED_DOOR_FLAGS_LEA2;
		extern LANDSTALKER_DATA const std::string GFX_SWAP_TREE_FLAGS;
		extern LANDSTALKER_DATA const std::string GFX_SWAP_TABLE;
		extern LANDSTALKER_DATA const std::string GFX_SWAP_SECTION;
		extern LANDSTALKER_DATA const std::string LIFESTOCK_SOLD_FLAGS;
		extern LANDSTALKER_DATA const std::string LIFESTOCK_SOLD_FLAGS_SECTION;
		extern LANDSTALKER_DATA const std::string BIG_TREE_LOCATIONS;
		extern LANDSTALKER_DATA const std::string BIG_TREE_LOCATIONS_SECTION;
		extern LANDSTALKER_DATA const std::string SHOP_LIST_LEA1;
		extern LANDSTALKER_DATA const std::string SHOP_LIST_LEA2;
		extern LANDSTALKER_DATA const std::string SHOP_LIST_SECTION;
		extern LANDSTALKER_DATA const std::string LANTERN_ROOM_FLAGS;
		extern LANDSTALKER_DATA const std::string LANTERN_ROOM_FLAGS_SECTION;

		// Room effects held as instruction operands (see RoomData::GetRoomEffects). Each
		// address label names the immediate operand, which follows its opcode word -
		// except the phase shift, an lsr whose count is in the opcode word it names.
		extern LANDSTALKER_DATA const std::string PALETTE_ANIM_ROUTINE;
		extern LANDSTALKER_DATA const std::string PALETTE_ANIM_ROOM_CHECK;
		extern LANDSTALKER_DATA const std::string PALETTE_ANIM_STEP_MASK;
		extern LANDSTALKER_DATA const std::string PALETTE_ANIM_PHASE_MASK;
		extern LANDSTALKER_DATA const std::string PALETTE_ANIM_PHASE_SHIFT;
		extern LANDSTALKER_DATA const std::string PALETTE_ANIM_CRAM_WRITE1;
		extern LANDSTALKER_DATA const std::string PALETTE_ANIM_CRAM_WRITE2;
		extern LANDSTALKER_DATA const std::string TILE_ANIM_ROUTINE;
		extern LANDSTALKER_DATA const std::string TILE_ANIM_FRAME_COUNT_ROOM_CHECK;
		extern LANDSTALKER_DATA const std::string TILE_ANIM_FRAME_COUNT;
		// HandleFloorWarpPad's room and track tests (see RoomData::GetRoomEffects and
		// GetRoomMusic): the immediate operands of cmpi.w #ROOM_NOLE_WARP,(g_CurrentRoom).l and
		// cmpi.b #SND_MusicTreeWarp,(g_BGM).l.
		extern LANDSTALKER_DATA const std::string WARP_PAD_ROUTINE;
		extern LANDSTALKER_DATA const std::string NOLE_WARP_ROOM_CHECK;
		extern LANDSTALKER_DATA const std::string TREE_WARP_TRACK_CHECK;
		// LoadRoomMusic: move.b RoomMusicLUT(pc,d0.w),d0 (the instruction), and the table it
		// reads (a section).
		extern LANDSTALKER_DATA const std::string ROOM_MUSIC_ROUTINE;
		extern LANDSTALKER_DATA const std::string ROOM_MUSIC_TABLE;
		extern LANDSTALKER_DATA const std::string ROOM_MUSIC_TABLE_LOAD;
		extern LANDSTALKER_DATA const std::string ROOM_MUSIC_TABLE_SECTION;
		// LoadRoomMusic from its entry to move.b d0,(g_BGM).l: the silence and the track swaps
		// (a code shape, from this address).
		extern LANDSTALKER_DATA const std::string ROOM_MUSIC_CODE;
		// CheckTreeWarpFlags from its entry to move.b #$08,d0: the gate flag and the tree warp's
		// swap (see RoomData::GetTileSwapRules; a code shape, from this address).
		extern LANDSTALKER_DATA const std::string TREE_WARP_SWAP_CODE;
		// SetRoomPal (SET_ROOM_PAL_ROUTINE, in ROOM_MUSIC_CODE_FILE): the lit palette's lea and the
		// fixed colours every room palette gets (see RoomData::GetRoomPaletteRules; a code shape,
		// its whole routine from this address)
		extern LANDSTALKER_DATA const std::string SET_ROOM_PAL_CODE;
		extern LANDSTALKER_DATA const std::string SET_ROOM_PAL_ROUTINE;
		// DoTileSwap's first instructions (DO_TILE_SWAP_ROUTINE, in DO_TILE_SWAP_CODE_FILE): whether
		// it clears g_PendingBlockCopies as a swap starts, as the TS_GLITCH_FIX build option builds it
		// (see RoomData::TileSwapRules::clears_pending_block_copies; from this address).
		extern LANDSTALKER_DATA const std::string DO_TILE_SWAP_CODE;
		extern LANDSTALKER_DATA const std::string DO_TILE_SWAP_ROUTINE;
		extern LANDSTALKER_DATA const std::string DO_TILE_SWAP_CODE_FILE;
		extern LANDSTALKER_DATA const std::string TS_GLITCH_FIX;
		// CheckForRoomTransition and GetOriginalRoomNum (sections: each routine's code)
		extern LANDSTALKER_DATA const std::string ROOM_TRANSITION_CHECK_CODE;
		extern LANDSTALKER_DATA const std::string ROOM_TRANSITION_ORIGINAL_CODE;
		// The game state's code (see RoomData::GetGameStateRules and GetNewGameRules), each the
		// address of a code shape's first instruction: the save's RAM blocks (the table
		// SaveGameRamPtrs); LoadGame's new game (tst.w (Player_X).l to bra.w LoadRoom_0);
		// ClearGameData; LoadRoom_0's first five instructions; SetRoomVisited;
		// CheckTempHealthRestore; GetItemInventoryQty and UpdateItemQtyInInventory; AddGold;
		// IncrementSwordCharge's _applyRate; GetItem's Life Stock branch (from its entry); the
		// end of CSA_0112 (move.w #$00FE,(g_ControllerPlayback).l, the item consumed); CSA_0113;
		// the end of InitLoadGameState (the sub-position, from move.b #$08,(Player_SubX).l);
		// UpdateEkeEkeHUD's first four instructions (the item the HUD counts).
		extern LANDSTALKER_DATA const std::string STATE_SAVE_RAM_PTRS;
		extern LANDSTALKER_DATA const std::string STATE_LOAD_GAME_NEW;
		extern LANDSTALKER_DATA const std::string STATE_CLEAR_GAME_DATA;
		extern LANDSTALKER_DATA const std::string STATE_LOAD_ROOM;
		extern LANDSTALKER_DATA const std::string STATE_SET_ROOM_VISITED;
		extern LANDSTALKER_DATA const std::string STATE_TEMP_HEALTH_RESTORE;
		extern LANDSTALKER_DATA const std::string STATE_GET_ITEM_QTY;
		extern LANDSTALKER_DATA const std::string STATE_SET_ITEM_QTY;
		extern LANDSTALKER_DATA const std::string STATE_ADD_GOLD;
		extern LANDSTALKER_DATA const std::string STATE_SWORD_CHARGE;
		extern LANDSTALKER_DATA const std::string STATE_GET_ITEM;
		extern LANDSTALKER_DATA const std::string STATE_INIT_LOAD_GAME;
		extern LANDSTALKER_DATA const std::string STATE_HUD_ITEM;
		// CheckPocketsTransform, whole (InitPlayerForRoom's first call: the Pockets form while
		// its flag is set, or the revert in its rooms), and RoomsPocketsXformReversed, the
		// three room words straight after it that its lea reads; and InitPlayerForRoom's
		// address, whose first instruction calls it (bsr.w)
		extern LANDSTALKER_DATA const std::string STATE_POCKETS_TRANSFORM;
		extern LANDSTALKER_DATA const std::string STATE_POCKETS_ROOMS;
		extern LANDSTALKER_DATA const std::string STATE_INIT_PLAYER_FOR_ROOM;
		// The ROM header's DebugModeEnable word (header_<release>.asm, which the release's entry
		// point includes): the section of its two bytes, and the label the disassembly defines it
		// with (dc.w).
		extern LANDSTALKER_DATA const std::string STATE_DEBUG_MODE_ENABLE;

		extern LANDSTALKER_DATA const std::string DOOR_OFFSET_TABLE_FILE;
		extern LANDSTALKER_DATA const std::string DOOR_TABLE_FILE;
		extern LANDSTALKER_DATA const std::string GFX_SWAP_FLAGS_FILE;
		extern LANDSTALKER_DATA const std::string GFX_SWAP_LOCKED_DOOR_FLAGS_FILE;
		extern LANDSTALKER_DATA const std::string GFX_SWAP_TREE_FLAGS_FILE;
		extern LANDSTALKER_DATA const std::string GFX_SWAP_TABLE_FILE;
		extern LANDSTALKER_DATA const std::string LIFESTOCK_SOLD_FLAGS_FILE;
		extern LANDSTALKER_DATA const std::string BIG_TREE_LOCATIONS_FILE;
		extern LANDSTALKER_DATA const std::string SHOP_LIST_FILE;
		extern LANDSTALKER_DATA const std::string LANTERN_ROOM_FILE;

		extern LANDSTALKER_DATA const std::string ROOM_DATA_FILE;
		extern LANDSTALKER_DATA const std::string MAP_DATA_FILE;
		extern LANDSTALKER_DATA const std::string MAP_FILENAME_FORMAT_STRING;
		extern LANDSTALKER_DATA const std::string PALETTE_DATA_FILE;
		extern LANDSTALKER_DATA const std::string PALETTE_FILENAME_FORMAT_STRING;
		extern LANDSTALKER_DATA const std::string WARP_FILENAME;
		extern LANDSTALKER_DATA const std::string FALL_DEST_FILENAME;
		extern LANDSTALKER_DATA const std::string CLIMB_DEST_FILENAME;
		extern LANDSTALKER_DATA const std::string TRANSITION_FILENAME;
		extern LANDSTALKER_DATA const std::string PALETTE_LAVA_FILENAME;
		extern LANDSTALKER_DATA const std::string PALETTE_WARP_FILENAME;
		extern LANDSTALKER_DATA const std::string PALETTE_LANTERN_FILENAME;
		extern LANDSTALKER_DATA const std::string ROOM_VISIT_FLAGS_FILE;
		extern LANDSTALKER_DATA const std::string CHEST_CONTENTS_FILENAME;
		extern LANDSTALKER_DATA const std::string CHEST_OFFSETS_FILENAME;
		// Room index equ constants, included indirectly via landstalker.inc rather than
		// listed under the Defines label, so the path is resolved by filename.
		extern LANDSTALKER_DATA const std::string ROOM_CONSTANTS_FILE;
		extern LANDSTALKER_DATA const std::string ROOM_CONSTANTS_PREFIX;
		// The code files holding the routines above. They are included unlabelled, so
		// there is no label in the main asm to look them up by.
		extern LANDSTALKER_DATA const std::string PALETTE_ANIM_CODE_FILE;
		extern LANDSTALKER_DATA const std::string TILE_ANIM_CODE_FILE;
		extern LANDSTALKER_DATA const std::string WARP_PAD_CODE_FILE;
		extern LANDSTALKER_DATA const std::string ROOM_MUSIC_CODE_FILE;
		extern LANDSTALKER_DATA const std::string TILE_SWAP_CODE_FILE;
		extern LANDSTALKER_DATA const std::string ROOM_TRANSITION_CODE_FILE;
		// The code files holding the game state's code (mapload.asm is ROOM_MUSIC_CODE_FILE)
		extern LANDSTALKER_DATA const std::string STATE_SAVE_CODE_FILE;
		extern LANDSTALKER_DATA const std::string STATE_STATS_CODE_FILE;
		extern LANDSTALKER_DATA const std::string STATE_ITEMS_CODE_FILE;
		extern LANDSTALKER_DATA const std::string STATE_HUD_CODE_FILE;
	}
	namespace Combat
	{
		// The combat code (SpriteData::GetCombatRules), the damage floors' (GetPhysicsRules) and
		// the AI bank's (GetEnemyAiRoutines): code shapes, each from its address; ENEMY_AI_CODE the
		// AI routines' code, ENEMY_AI_HANDLERS_SECTION EnemyAIHandlers' bra.w pairs.
		extern LANDSTALKER_DATA const std::string ENEMY_STATS_CODE;
		extern LANDSTALKER_DATA const std::string PARALYSIS_CHANCE_CODE;
		extern LANDSTALKER_DATA const std::string PLAYER_HIT_CODE;
		extern LANDSTALKER_DATA const std::string PLAYER_DEATH_CODE;
		extern LANDSTALKER_DATA const std::string DEATH_SOUND_CODE;
		extern LANDSTALKER_DATA const std::string DAMAGE_POSE_CODE;
		extern LANDSTALKER_DATA const std::string PLAYER_ATTACK_CODE;
		extern LANDSTALKER_DATA const std::string ENEMY_ATTACK_CODE;
		extern LANDSTALKER_DATA const std::string STATUS_UPDATE_CODE;
		extern LANDSTALKER_DATA const std::string STATUS_ADD_CODE;
		extern LANDSTALKER_DATA const std::string STATUS_ICON_CODE;
		extern LANDSTALKER_DATA const std::string STATUS_GFX_CODE;
		extern LANDSTALKER_DATA const std::string DIRECTIONAL_CONTROL_CODE;
		extern LANDSTALKER_DATA const std::string FREE_SLOT_CODE;
		extern LANDSTALKER_DATA const std::string PROJECTILE_SPAWN_CODE;
		extern LANDSTALKER_DATA const std::string TELEPORT_BESIDE_CODE;
		extern LANDSTALKER_DATA const std::string CONTACT_DAMAGE_CODE;
		extern LANDSTALKER_DATA const std::string SWORD_EFFECT_CODE;
		extern LANDSTALKER_DATA const std::string GAME_OVER_CODE;
		extern LANDSTALKER_DATA const std::string SWEEP_CODE;
		extern LANDSTALKER_DATA const std::string HIT_EFFECT_CODE;
		extern LANDSTALKER_DATA const std::string QUAKE_CODE;
		// (CB11) GaiaEffect, RunQuakeEffect, InitQuakeDebris, UpdateQuakeDebris (combat.asm), EB_ProjectileHitEnemies (spritebehaviours.asm),
		// LoadMagicSwordGfx (inventorymenu.asm), BuildVdpSpriteEntry's _chkHitOverlay (spriterender.asm)
		extern LANDSTALKER_DATA const std::string GAIA_EFFECT_CODE;
		extern LANDSTALKER_DATA const std::string RUN_QUAKE_CODE;
		extern LANDSTALKER_DATA const std::string QUAKE_DEBRIS_INIT_CODE;
		extern LANDSTALKER_DATA const std::string QUAKE_DEBRIS_CODE;
		extern LANDSTALKER_DATA const std::string PROJECTILE_HIT_CODE;
		extern LANDSTALKER_DATA const std::string SWORD_GFX_CODE;
		extern LANDSTALKER_DATA const std::string HIT_OVERLAY_CODE;
		extern LANDSTALKER_DATA const std::string SCREEN_SHAKE_CODE; // (CB12) ScreenShake (screenshake.asm, in the Stone Warrior's code)
		extern LANDSTALKER_DATA const std::string Z_MOVE_COLLISION_CODE; // (CB12B) CheckZMoveCollision (spritebehaviours.asm)
		extern LANDSTALKER_DATA const std::string MARK_DEAD_CODE;
		extern LANDSTALKER_DATA const std::string ENEMY_DEATH_CODE;
		extern LANDSTALKER_DATA const std::string COLLAPSE_CODE;
		extern LANDSTALKER_DATA const std::string RESCUE_TEST_CODE;
		extern LANDSTALKER_DATA const std::string REVIVE_CODE;
		extern LANDSTALKER_DATA const std::string LOOT_PICKUP_CODE;
		extern LANDSTALKER_DATA const std::string LOOT_TIME_CODE;
		// SetSacredTreeCutFlag's count of the trees before the cut one (roomspriteflags.asm)
		extern LANDSTALKER_DATA const std::string TREE_CUT_CODE;
		// FindTree's scan for the trees already cut, as the room loads (roomspriteflags.asm)
		extern LANDSTALKER_DATA const std::string FIND_TREE_CODE;
		extern LANDSTALKER_DATA const std::string LAVA_DAMAGE_CODE;
		extern LANDSTALKER_DATA const std::string SPIKES_DAMAGE_CODE;
		extern LANDSTALKER_DATA const std::string SWAMP_DAMAGE_CODE;
		extern LANDSTALKER_DATA const std::string FLOOR_DISPATCH_CODE;
		// HandleIceNE..NW's boots test (floortypes.asm): cmpi.b #ITM_SNOWSPIKES,(g_EquippedBoots).l and its
		// beq.s (a code shape each, from this address); the rest of each handler is PLAYBACK_ICE_*_CODE
		extern LANDSTALKER_DATA const std::string ICE_NE_BOOTS_CODE;
		extern LANDSTALKER_DATA const std::string ICE_SE_BOOTS_CODE;
		extern LANDSTALKER_DATA const std::string ICE_SW_BOOTS_CODE;
		extern LANDSTALKER_DATA const std::string ICE_NW_BOOTS_CODE;
		// The controller reads' entropy (combat.yaml controller_read): UpdateControllerInputs,
		// ReadControllerInput and ReadControllerReg (systemutil.asm), checked; ProjectAllSprites
		// (spriterender.asm), whose d6 the reads add into g_RNG
		extern LANDSTALKER_DATA const std::string CONTROLLER_UPDATE_CODE;
		extern LANDSTALKER_DATA const std::string CONTROLLER_READ_CODE;
		extern LANDSTALKER_DATA const std::string CONTROLLER_REG_CODE;
		extern LANDSTALKER_DATA const std::string PROJECT_SPRITES_CODE;
		extern LANDSTALKER_DATA const std::string ENEMY_AI_CODE;
		extern LANDSTALKER_DATA const std::string ENEMY_AI_HANDLERS_SECTION;
	}
	namespace Friday
	{
		// Friday's overlay animation (SpriteData::GetFridayRules): UpdateFridayAnimation's code
		// shapes, each from its address (fridayanimation.asm), and SWAY_TABLE_SECTION the
		// FridaySwayTable bytes before MOVES_CODE.
		extern LANDSTALKER_DATA const std::string UPDATE_CODE;
		extern LANDSTALKER_DATA const std::string SWAY_CODE;
		extern LANDSTALKER_DATA const std::string APPLY_SWAY_CODE;
		extern LANDSTALKER_DATA const std::string MOVES_CODE;
		extern LANDSTALKER_DATA const std::string FRAME_CODE;
		extern LANDSTALKER_DATA const std::string TILES_CODE;
		extern LANDSTALKER_DATA const std::string DELTAS_CODE;
		extern LANDSTALKER_DATA const std::string SWAY_TABLE_SECTION;
	}
	namespace Actions
	{
		// The player's action button code (SpriteData::GetPlayerActionRules): code shapes, each
		// from its address. A release has one of CHEST_TAIL_CODE (the found and full strings by
		// id) and CHEST_TAIL_DE_CODE (by GetItemFoundString), and one of TEXT_WAIT_CODE (the
		// textbox waits for the block copies) and TEXT_NO_WAIT_CODE (JP, US_BETA).
		extern LANDSTALKER_DATA const std::string INTERACT_SCAN_CODE;
		extern LANDSTALKER_DATA const std::string PICK_UP_CODE;
		extern LANDSTALKER_DATA const std::string TALK_CODE;
		extern LANDSTALKER_DATA const std::string CHEST_CODE;
		extern LANDSTALKER_DATA const std::string CHEST_GIVE_CODE;
		extern LANDSTALKER_DATA const std::string CHEST_TAIL_CODE;
		extern LANDSTALKER_DATA const std::string CHEST_TAIL_DE_CODE;
		extern LANDSTALKER_DATA const std::string TEXT_WAIT_CODE;
		extern LANDSTALKER_DATA const std::string TEXT_NO_WAIT_CODE;
		extern LANDSTALKER_DATA const std::string OPEN_CHEST_CODE;
		extern LANDSTALKER_DATA const std::string CHEST_REFILL_CODE;
		extern LANDSTALKER_DATA const std::string ACTION_HEAD_CODE;
		extern LANDSTALKER_DATA const std::string SWORD_SWING_CODE;
		extern LANDSTALKER_DATA const std::string SWING_CODE;
		extern LANDSTALKER_DATA const std::string CHARGE_CODE;
		extern LANDSTALKER_DATA const std::string ATTACK_POSE_CODE;
		extern LANDSTALKER_DATA const std::string CARRY_CODE;
		extern LANDSTALKER_DATA const std::string CARRY_NO_CHECK_CODE;
		extern LANDSTALKER_DATA const std::string CARRY_TAIL_CODE;
		extern LANDSTALKER_DATA const std::string JUMP_CARRY_CODE;
		extern LANDSTALKER_DATA const std::string MENU_CARRY_CODE;
		extern LANDSTALKER_DATA const std::string CARRIED_POS_CODE;
		extern LANDSTALKER_DATA const std::string THROW_SPEED_CODE;
		extern LANDSTALKER_DATA const std::string THROWN_CODE;
		extern LANDSTALKER_DATA const std::string PUT_DOWN_OBJECT_CODE;
		extern LANDSTALKER_DATA const std::string ITEM_CODE;
		extern LANDSTALKER_DATA const std::string SPECIAL_ANIMATION_CODE;
		extern LANDSTALKER_DATA const std::string GAIN_ITEM_CODE;
		extern LANDSTALKER_DATA const std::string GAIN_ITEM_ARTICLE_CODE;
		// EB_Loot's found string: by id, or (DE) GetItemFoundString's index
		extern LANDSTALKER_DATA const std::string LOOT_TEXT_CODE;
		extern LANDSTALKER_DATA const std::string LOOT_TEXT_ARTICLE_CODE;
		extern LANDSTALKER_DATA const std::string FIND_SHOP_CODE;
		// The shop doors' events (CheckShopEnter, CheckShopExit), the Wholesaler's stairs
		// (HandleFloorStairs), the sell price (GetItemShopSellPrice), the item id's mask
		// (GetItemProperties) and the special items' table (RunShopSpecialItemScript)
		extern LANDSTALKER_DATA const std::string SHOP_ENTER_CODE;
		extern LANDSTALKER_DATA const std::string SHOP_EXIT_CODE;
		extern LANDSTALKER_DATA const std::string SHOP_STAIRS_CODE;
		// CheckBell: the item that chimes for a Life Stock as a room change ends
		extern LANDSTALKER_DATA const std::string BELL_CODE;
		extern LANDSTALKER_DATA const std::string SELL_PRICE_CODE;
		extern LANDSTALKER_DATA const std::string ITEM_PROPERTIES_CODE;
		// UpdatePlayerSprite (the graphic whose player runs its own animator) and the head of
		// UpdateSpriteFrame (the hurt toggle's RenderFlags mask)
		extern LANDSTALKER_DATA const std::string PLAYER_SPRITE_CODE;
		extern LANDSTALKER_DATA const std::string SPRITE_FRAME_CODE;
		extern LANDSTALKER_DATA const std::string SPECIAL_ITEMS_CODE;
		// The routines the shop tables' even words jump to (RunTextCmd), as RomOffsets addresses:
		// SHOP_CODE_PREFIX + the disassembly's label
		extern LANDSTALKER_DATA const std::string SHOP_CODE_PREFIX;
		// The debug menu (misc/debugmenu.asm), by its global labels: the top menu, its four submenus
		// and their lists (the flag menu's options in one of two forms, FR and DE's with a 17th) and
		// the button table (IncrementVar's _buttonActions)
		extern LANDSTALKER_DATA const std::string DEBUG_MENU_CODE;
		extern LANDSTALKER_DATA const std::string DEBUG_MENU_OPEN_CODE;
		extern LANDSTALKER_DATA const std::string DEBUG_MENU_NAMES_CODE;
		extern LANDSTALKER_DATA const std::string DEBUG_MENU_JUMPS_CODE;
		extern LANDSTALKER_DATA const std::string DEBUG_SOUND_CODE;
		extern LANDSTALKER_DATA const std::string DEBUG_SOUND_OPEN_CODE;
		extern LANDSTALKER_DATA const std::string DEBUG_SOUND_LIST_CODE;
		extern LANDSTALKER_DATA const std::string DEBUG_MUSIC_CODE;
		extern LANDSTALKER_DATA const std::string DEBUG_MUSIC_OPEN_CODE;
		extern LANDSTALKER_DATA const std::string DEBUG_MUSIC_LIST_CODE;
		extern LANDSTALKER_DATA const std::string DEBUG_MAP_CODE;
		extern LANDSTALKER_DATA const std::string DEBUG_MAP_OPEN_CODE;
		extern LANDSTALKER_DATA const std::string DEBUG_MAP_LIST_CODE;
		extern LANDSTALKER_DATA const std::string DEBUG_FLAG_CODE;
		extern LANDSTALKER_DATA const std::string DEBUG_FLAG_OPEN_CODE;
		extern LANDSTALKER_DATA const std::string DEBUG_FLAG_ENTER_CODE;
		extern LANDSTALKER_DATA const std::string DEBUG_FLAG_OPTIONS_CODE;
		extern LANDSTALKER_DATA const std::string DEBUG_FLAG_OPTIONS_DEFR_CODE;
		extern LANDSTALKER_DATA const std::string DEBUG_FLAG_LIST_CODE;
		extern LANDSTALKER_DATA const std::string DEBUG_POLL_CODE;
	}
	namespace IslandMap
	{
		// The island map (ScreenRules: screens/islandmap.yaml): DisplayIslandMap and its helpers
		// (islandmaproutines.asm), GetIslandMapLocation and the sine routine's cosine offset; code
		// shapes, each from its address. A release has one of DISPLAY_CODE and DISPLAY_CODE_DE (its
		// third label sprite).
		extern LANDSTALKER_DATA const std::string DISPLAY_CODE;
		extern LANDSTALKER_DATA const std::string DISPLAY_CODE_DE;
		extern LANDSTALKER_DATA const std::string COORDS;
		extern LANDSTALKER_DATA const std::string LABEL_CODE;
		extern LANDSTALKER_DATA const std::string ROUTE;
		extern LANDSTALKER_DATA const std::string REINDEX_CODE;
		extern LANDSTALKER_DATA const std::string LOCATION_CODE;
		extern LANDSTALKER_DATA const std::string SINE_CODE;
		// The sine table (graphics/effects/SineTable.yaml): 256 words
		extern LANDSTALKER_DATA const std::string SINE_TABLE;
		extern LANDSTALKER_DATA const std::string SINE_TABLE_FILE;
	}
	namespace Lithograph
	{
		// The lithograph (screens/lithograph.yaml): DisplayLithograph (lithograph.asm)
		extern LANDSTALKER_DATA const std::string CODE;
	}
	namespace Startup
	{
		// The start-up screens (screens/startup.yaml): the Sega and Climax logos, the title (a release
		// has one of TITLE_CODE_1, _JP and _BETA, and one of TITLE_CODE_3 and _NARROW), the game select
		// screen's first sound and the VDP's initial registers (the planes the screens draw to)
		extern LANDSTALKER_DATA const std::string SEGA_CODE;
		extern LANDSTALKER_DATA const std::string SEGA_TILES_CODE;
		extern LANDSTALKER_DATA const std::string CLIMAX_CODE;
		extern LANDSTALKER_DATA const std::string CLIMAX_WAIT;
		extern LANDSTALKER_DATA const std::string TITLE_CODE_1;
		extern LANDSTALKER_DATA const std::string TITLE_CODE_1_JP;
		extern LANDSTALKER_DATA const std::string TITLE_CODE_1_BETA;
		extern LANDSTALKER_DATA const std::string TITLE_CODE_2;
		extern LANDSTALKER_DATA const std::string TITLE_CODE_3;
		extern LANDSTALKER_DATA const std::string TITLE_CODE_3_NARROW;
		extern LANDSTALKER_DATA const std::string GAME_SELECT_STOP;
		extern LANDSTALKER_DATA const std::string VDP_REGS;
	}
	namespace Fades
	{
		// The palette fades the static screens run (screens/fades.yaml): FadeFromBlack, FadeToBlack
		// and their set-up (palette.asm), FadeInFromDarkness and FadeOutToDarkness (screeninit.asm)
		extern LANDSTALKER_DATA const std::string BLACK_CODE;
		extern LANDSTALKER_DATA const std::string DARKNESS_CODE;
	}
}

} // namespace Landstalker

#endif // _ROM_LABELS_H_
