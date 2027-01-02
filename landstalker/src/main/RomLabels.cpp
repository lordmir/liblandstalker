#include <landstalker/main/RomLabels.h>

namespace Landstalker {

namespace RomLabels
{
	const std::string DEFINES_SECTION("Defines");
	const std::string DEFINES_FILE("code/landstalker.inc");

	namespace Script
	{
		const std::string SCRIPT_SECTION("Script");
		const std::string SCRIPT_END("ScriptEnd");
		const std::string SCRIPT_STRINGS_BEGIN("SCRIPT_STRINGS_BEGIN");

		const std::string CUTSCENE_TABLE_SECTION("CutsceneScriptTable");
		const std::string CHAR_TABLE_SECTION("CharacterScriptTable");
		const std::string SHOP_TABLE_SECTION("ShopScript");
		const std::string ITEM_TABLE_SECTION("ShopSpecialItemsScript");

		const std::string CHAR_FUNCS_SECTION("CharacterScriptFuncs");
		const std::string CUTSCENE_FUNCS_SECTION("CutsceneScriptFuncs");
		const std::string SHOP_FUNCS_SECTION("ShopScriptFuncs");
		const std::string ITEM_FUNCS_SECTION("ShopSpecialItemsFuncs");
		const std::string FLAG_PROGRESS_SECTION("ScriptProgressFlags");

		const std::string ITEM_ARTICLES_SECTION("ItemArticles");
		const std::string ITEM_FOUND_ARTICLE_TABLE_SECTION("ItemFoundStringOffsets");
		const std::string ITEM_USE_ARTICLE_TABLE_SECTION("ItemUseStringOffsets");

		// Cutscene action code ("Cutscenes"): the CSA_xxxx handlers and their bra.w dispatch
		// table - distinct from the CutsceneScriptFuncs script-VM layer above.
		const std::string CUTSCENE_ACTIONS_SECTION("CutsceneFuncs");
		const std::string CUTSCENE_JUMPTABLE_SECTION("CutsceneJumpTable");
		const std::string CUTSCENE_ACTION_DISPATCH_LABEL("CustomScriptActionTable");

		const std::string TRIGGER_ACTIONS_SECTION("BehaviourTriggerFuncs");
		const std::string TRIGGER_JUMPTABLE_SECTION("BehaviourTriggerJumpTable");
		const std::string TRIGGER_ACTION_DISPATCH_LABEL("TriggerActionJumpTable");
		const std::string CONDITION_DISPATCH("ProcessTriggerAction");
		const std::string CONDITION_MET("TriggerActionMet");
		const std::string CONDITION_NOT_MET("TriggerActionNotMet");
		const std::string CONDITION_DEAD("ProcessDialogueScriptAction");
		const std::string CONDITION_CODE_SECTION("TriggerActionCode");
		const std::string CONDITION_WAIT_COMMAND("EB_WaitForCondition");
		const std::string CONDITION_WAIT_NEXT("ProcessNextCmdImmediately_2");
		const std::string CONDITION_GET_ITEM_QTY("j_GetItemQtyAndMaxQty");
		const std::string CONDITION_CHEST_OPENED("j_CheckIfChestOpened");
		const std::string CONDITION_HIDE_SPRITE("j_HideSprite");

		const std::string ROOM_ACTIONS1_SECTION("CustomRoomActions1");
		const std::string ROOM_ACTIONS2_SECTION("CustomRoomActions2");
		const std::string ROOM_ACTION_CHAIN_LABEL("DoCustomRoomActions");

		const std::string ITEM_PREUSE_TABLE_SECTION("ItemPreUseTable");
		const std::string ITEM_POSTUSE_TABLE_SECTION("ItemPostUseTable");
		const std::string ITEM_USE1_SECTION("ItemFuncs1");
		const std::string ITEM_USE2_SECTION("ItemFuncs2");

		const std::string SCRIPT_FILE("assets_packed/script/script.bin");
		const std::string CUTSCENE_TABLE_FILE("code/script/cutscenes/script_cutscenetable.asm");
		const std::string CHAR_TABLE_FILE("code/script/characters/script_charactertable.asm");
		const std::string SHOP_TABLE_FILE("code/script/shops/shoptable.asm");
		const std::string ITEM_TABLE_FILE("code/script/shops/shoptable_specialitems.asm");

		const std::string CHAR_FUNCS_FILE("code/script/characters/script_characters.asm");
		const std::string CUTSCENE_FUNCS_FILE("code/script/cutscenes/script_cutscenes.asm");
		const std::string SHOP_FUNCS_FILE("code/script/shops/script_shops.asm");
		const std::string ITEM_FUNCS_FILE("code/script/shops/script_shopspecialitems.asm");
		const std::string FLAG_PROGRESS_FILE("code/script/scriptflagcheck.asm");
		const std::string ITEM_ARTICLES_FILE("assets_packed/script/itemarticles/itemarticles.bin");
		const std::string ITEM_FOUND_ARTICLE_TABLE_FILE("assets_packed/script/itemarticles/itemfound_offsets.bin");
		const std::string ITEM_USE_ARTICLE_TABLE_FILE("assets_packed/script/itemarticles/itemuse_offsets.bin");

		const std::string CUTSCENE_ACTIONS_FILE("code/scripthandling/dialogueactions.asm");
		const std::string CUTSCENE_JUMPTABLE_FILE("code/scripthandling/dialogueactionjumptable.asm");

		const std::string TRIGGER_ACTIONS_FILE("code/scripthandling/triggeractions.asm");
		const std::string TRIGGER_JUMPTABLE_FILE("code/scripthandling/triggeractionjumptable.asm");

		const std::string ROOM_ACTIONS1_FILE("code/maps/customroomactions1.asm");
		const std::string ROOM_ACTIONS2_FILE("code/maps/customroomactions2.asm");

		const std::string ITEM_PREUSE_TABLE_FILE("code/pointertables/items/items_preusejmptable.asm");
		const std::string ITEM_POSTUSE_TABLE_FILE("code/pointertables/items/items_postusejmptable.asm");
		const std::string ITEM_USE1_FILE("code/items/itemuse1.asm");
		const std::string ITEM_USE2_FILE("code/items/itemuse2.asm");
		const std::string ITEM_POSTUSE_FILE("code/items/itempostuse.asm");
	}

	namespace Audio
	{
		const std::string PCM_BANK_0_SECTION("pcmbank0");
		const std::string PCM_BANK_1_SECTION("pcmbank1");

		const std::string PCM_BANK_0_FILE("assets_packed/sound/pcmbank0.bin");
		const std::string PCM_BANK_1_FILE("assets_packed/sound/pcmbank1.bin");

		const std::string PCM_TABLE_LABEL("t_SAMPLE_LOAD_DATA");
		const std::string PCM_TABLE_FILE("code/audio/samples.asm");
		const std::string PCM_TABLE_SECTION("PcmSampleTable");

		const std::string MUSIC_BANK_3_FILE("code/audio/soundbank3.asm");
		const std::string MUSIC_BANK_4_FILE("code/audio/soundbank4.asm");
		const std::string MUSIC_BANK_3_SECTION("soundbank3");
		const std::string MUSIC_BANK_4_SECTION("soundbank4");
		const std::string MUSIC_BANK_3_TABLE_SECTION("MusicBank3Table");
		const std::string MUSIC_BANK_4_TABLE_SECTION("MusicBank4Table");

		const std::string SFX_FILE("code/audio/sfx.asm");
		const std::string SFX_TABLE_LABEL("pt_SFX");
		const std::string SFX_TABLE_SECTION("SfxTable");
		const std::string SOUND_DRIVER_SECTION("sounddriver");
		const std::string INSTRUMENT_PARAMS_FILE("code/audio/instrument_params.asm");
		const std::string INSTRUMENT_PARAMS_SECTION("InstrumentParams");
	}

	namespace Sprites
	{
		const std::string POINTER("SpriteGfxPtrPtr");
		const std::string SPRITE_SECTION("SpriteGfxPtr");
		const std::string SPRITE_LUT("SpriteGfxOffsetTable");
		const std::string SPRITE_ANIM_PTR_DATA("SpriteAnimationPtrs");
		const std::string SPRITE_FRAME_PTR_DATA("SpriteFramePtrs");
		const std::string SPRITE_FRAMES_DATA("SpriteFrames");
		const std::string SPRITE_GFX("SpriteGfx%03d");
		const std::string SPRITE_ANIM("SpriteGfx%03dAnim%02d");
		const std::string SPRITE_FRAME("SpriteGfx%03dFrame%02d");

		const std::string PALETTE_DATA("SpritePalettes");
		const std::string PALETTE_LUT("SpritePaletteLUT");
		const std::string PALETTE_LO_DATA("SpritePaletteLo");
		const std::string PALETTE_LO_LEA("SpritePaletteLoLea");
		const std::string PALETTE_LO("LowSpritePal%03d");
		const std::string PALETTE_HI_DATA("SpritePaletteHi");
		const std::string PALETTE_HI("HiSpritePal%03d");
		const std::string PALETTE_PROJECTILE_1("ProjectilePalette1");
		const std::string PALETTE_PROJECTILE_2("ProjectilePalette2");
		const std::string PALETTE_PROJECTILE_1_MOVEW1("ProjectilePalette1Movew1");
		const std::string PALETTE_PROJECTILE_1_MOVEW2("ProjectilePalette1Movew2");
		const std::string PALETTE_PROJECTILE_1_MOVEW3("ProjectilePalette1Movew3");
		const std::string PALETTE_PROJECTILE_1_MOVEW4("ProjectilePalette1Movew4");
		const std::string PALETTE_PROJECTILE_2_MOVEW1("ProjectilePalette2Movew1");
		const std::string PALETTE_PROJECTILE_2_MOVEW2("ProjectilePalette2Movew2");
		const std::string PALETTE_PROJECTILE_2_MOVEW3("ProjectilePalette2Movew3");
		const std::string PALETTE_PROJECTILE_2_MOVEW4("ProjectilePalette2Movew4");

		const std::string ITEM_PROPERTIES("ItemProperties");
		const std::string ITEM_PROPERTIES_SECTION("ItemPropertiesSection");
		const std::string SPRITE_BEHAVIOUR_OFFSETS("SpriteBehaviourOffsets");
		const std::string SPRITE_BEHAVIOUR_TABLE("SpriteBehaviourTable");
		const std::string SPRITE_BEHAVIOUR_SECTION("SpriteBehaviourSection");

		const std::string SPRITE_DATA_SECTION("SpriteDataSection");
		const std::string SPRITE_VISIBILITY_FLAGS("SpriteVisibilityFlags");
		const std::string ONE_TIME_EVENT_FLAGS("OneTimeEventFlags");
		const std::string ROOM_CLEAR_FLAGS("RoomClearFlags");
		const std::string LOCKED_DOOR_SPRITE_FLAGS("LockedDoorSpriteFlags");
		const std::string LOCKED_DOOR_SPRITE_FLAGS_LEA2("LockedDoorSpriteFlagsLea2");
		const std::string LOCKED_DOOR_SPRITE_FLAGS_LEA3("LockedDoorSpriteFlagsLea3");
		const std::string PERMANENT_SWITCH_FLAGS("PermanentSwitchFlags");
		const std::string SACRED_TREE_FLAGS("SacredTreeFlags");
		const std::string SACRED_TREE_FLAGS_LEA2("SacredTreeFlagsLea2");
		const std::string SPRITE_GFX_IDX_LOOKUP("SpriteGfxIdxLookup");
		const std::string SPRITE_DIMENSIONS_LOOKUP("SpriteDimensionsLookup");
		const std::string ROOM_SPRITE_TABLE_OFFSETS("RoomSpriteTableOffset");
		const std::string ENEMY_STATS("EnemyStats");
		const std::string ROOM_SPRITE_TABLE("RoomSpriteTable");

		const std::string INVENTORY_ITEMS("InventoryItems");
		const std::string INVENTORY_ITEMS_SECTION("InventoryItemsSection");
		const std::string EQUIP_INVENTORY_LAYOUT("EquipInventoryLayout");
		const std::string EQUIP_INVENTORY_LAYOUT_SECTION("EquipInventoryLayoutSection");
		const std::string INPUT_PLAYBACK("InputPlayback");
		const std::string INPUT_PLAYBACK_SECTION("InputPlaybackSection");
		const std::string FRIDAY_ANIMATION_DATA("FridayAnimationData");
		const std::string FRIDAY_ANIMATION("FridayAnimation%d");
		const std::string FRIDAY_ANIMATION_SECTION("FridayAnimationDataSection");
		const std::string CHARGED_SWORD_BOOST("ChargedSwordBoost");
		const std::string CHARGED_SWORD_BOOST_SECTION("ChargedSwordBoostSection");
		const std::string ARMOUR_DEFENCE("ArmourDefence");
		const std::string ARMOUR_DEFENCE_SECTION("ArmourDefenceSection");

		const std::string SPRITE_ANIM_FLAGS_LOOKUP("SpriteAnimFlags");
		const std::string SPRITE_ANIM_FLAGS_LOOKUP_SECTION("SpriteAnimFlagsSection");

		const std::string SPAWN_SPEED_TABLE("SpeedLUT");
		const std::string SPAWN_SPEED_TABLE_SECTION("SpeedLUTSection");
		const std::string SPAWN_FIRST_ITEM_CHECK("SpawnFirstItemCheck");
		const std::string SPAWN_FIRST_ITEM_SUBTRACT("SpawnFirstItemSubtract");
		const std::string SPAWN_ITEM_FRAME_MASK("SpawnItemFrameMask");
		const std::string SPAWN_ITEM_ANIM_MASK("SpawnItemAnimMask");
		const std::string SPAWN_ITEM_ANIM_SHIFT("SpawnItemAnimShift");
		const std::string SPAWN_ITEM_SPRITE("SpawnItemSprite");
		const std::string SPAWN_CHEST_SPRITE("SpawnChestSprite");
		const std::string SPAWN_CHEST_OPENED_FRAME("SpawnChestOpenedFrame");
		const std::string SPAWN_CHEST_OPENED_SIZE("SpawnChestOpenedSize");
		const std::string SPAWN_CHEST_OPENED_HEIGHT("SpawnChestOpenedHeight");
		const std::string SPAWN_ANIM_FLAGS_CHECK("SpawnAnimFlagsCheck");
		const std::string SPAWN_ANIM_FLAGS_OFFSET("SpawnAnimFlagsOffset");
		const std::string SPAWN_MIMIC_SPRITE("SpawnMimicSprite");
		const std::string SPAWN_AMBUSH_ANIM("SpawnAmbushAnim");
		const std::string SPAWN_MUSHROOM_SPRITE("SpawnMushroomSprite");
		const std::string SPAWN_MUSHROOM_FRAME("SpawnMushroomFrame");
		const std::string SPAWN_WIDE_MIN_SIZE("SpawnWideMinSize");
		const std::string SPAWN_WIDE_OFFSET_X("SpawnWideOffsetX");
		const std::string SPAWN_WIDE_OFFSET_Y("SpawnWideOffsetY");
		const std::string SPAWN_GHOST_SPRITE("SpawnGhostSprite");
		const std::string SPAWN_GHOST_ANIM("SpawnGhostAnim");
		const std::string SPAWN_ITEM_BEHAVIOUR("SpawnItemBehaviour");
		const std::string SPAWN_STAGGER_BEHAVIOUR("SpawnStaggerBehaviour");
		const std::string SPAWN_STAGGER_STEP("SpawnStaggerStep");
		const std::string SPAWN_STAGGER_MASK("SpawnStaggerMask");
		const std::string SPAWN_ITEM_LIMIT_CODE("SpawnItemLimitCode");
		const std::string SPAWN_OVERLAP_CODE("SpawnOverlapCode");
		const std::string SWITCH_SOUND_CODE("ActivateSwitchCode");
		const std::string PLAYBACK_INPUT_CODE("PlaybackInputCode");
		const std::string PLAYBACK_CONTROL_CODE("ProcessControlScriptCode");
		const std::string PLAYBACK_DOOR_NE_CODE("HandleFloorDoorNECode");
		const std::string PLAYBACK_DOOR_SE_CODE("HandleFloorDoorSECode");
		const std::string PLAYBACK_DOOR_SW_CODE("HandleFloorDoorSWCode");
		const std::string PLAYBACK_DOOR_NW_CODE("HandleFloorDoorNWCode");
		const std::string PLAYBACK_FLOOR_DOOR_CODE("HandleFloorDoorCode");
		const std::string PLAYBACK_ICE_NE_CODE("HandleIceNECode");
		const std::string PLAYBACK_ICE_SE_CODE("HandleIceSECode");
		const std::string PLAYBACK_ICE_SW_CODE("HandleIceSWCode");
		const std::string PLAYBACK_ICE_NW_CODE("HandleIceNWCode");
		const std::string PLAYBACK_RECOIL_CODE("DamageRecoilCode");
		const std::string PLAYBACK_DEATH_CODE("PlayerDeathCode");
		const std::string PLAYBACK_RESCUE_CODE("MassanRescuePlaybackCode");
		const std::string PLAYBACK_LOCK_CODE("LockPlayerInputCode");
		const std::string PLAYBACK_STUN_STONE_WARRIOR_CODE("StoneWarriorStunCode");
		const std::string PLAYBACK_STUN_GOLA_CODE("GolaStunCode");
		const std::string DAMAGE_RECOIL_CMD("DamageRecoilCmd");
		const std::string SPAWN_SPEED_ROUTINE("SpeedLUT");
		const std::string SPAWN_CHEST_ROUTINE("LookupSpriteGfxIndex");
		const std::string SPAWN_POSE_ROUTINE("SetSpriteRotationAnimFlags");
		const std::string SPAWN_DIMENSIONS_ROUTINE("GetSpriteDims");
		const std::string SPAWN_ITEM_DROP_CHANCES("ItemDropProbabilityLookup");
		const std::string SPAWN_ITEM_DROP_CHANCES_SECTION("ItemDropProbabilityLookupSection");
		const std::string SPAWN_ITEM_DROP_ROUTINE("GetEnemyStats");
		const std::string ENEMY_AI_TABLE("EnemyTable");
		const std::string ENEMY_AI_TABLE_SECTION("EnemyTableSection");
		const std::string ENEMY_AI_DISPATCH_ROUTINE("DispatchEnemyAI");
		const std::string ENEMY_AI_HANDLERS("EnemyAIHandlers");

		const std::string PHYS_PLAYER_SIZE("PhysPlayerSize");
		const std::string PHYS_PLAYER_HEIGHT("PhysPlayerHeight");
		const std::string PHYS_FALL_ACCEL_LOAD("PhysFallAccelLoad");
		const std::string PHYS_FALL_ACCEL_SECTION("FallAccelerationSection");
		const std::string PHYS_FLAT_TOP_CMP("PhysFlatTopCmp");
		const std::string PHYS_NON_HOSTILE_HOSTILE("PhysNonHostileHostile");
		const std::string PHYS_COLLIDE_NE("PhysCollideNE");
		const std::string PHYS_COLLIDE_SE("PhysCollideSE");
		const std::string PHYS_COLLIDE_SW("PhysCollideSW");
		const std::string PHYS_COLLIDE_NW("PhysCollideNW");
		const std::string PHYS_PLAYER_ROUTINE("InitPlayerForRoom");
		const std::string PHYS_GRAVITY_ROUTINE("ProcessGravity");
		const std::string PHYS_FALL_ACCEL_TABLE("FallAcceleration");
		const std::string PHYS_HITBOX_ROUTINE("CalcSpriteHitbox");
		const std::string PHYS_NON_HOSTILE_LABEL("_cnHostile");
		const std::string PHYS_COLLIDE_LABEL("_%sCollide");
		const std::string PHYS_HURT_PUSH_LABEL("_%sHurtPush");
		const std::string PHYS_COMMIT_LABEL("_%sCommit");
		const std::string PHYS_FIX_COLL_1("FIX_COLL_1");
		const std::string PHYS_FIX_COLL_2("FIX_COLL_2");
		const std::string SPRITE_HIDE_CODE_FILE("code/maps/roomspriteflags.asm");
		const std::string SPRITE_HIDE_ROOM_CLEAR_ROUTINE("CheckFlagsToHideMultipleSprites");
		const std::string SPRITE_HIDE_LOCKED_DOOR_ROUTINE("CheckLockedDoorSpriteFlags");
		const std::string SPRITE_HIDE_FIX("FIX_SPRITE_HIDE");
		const std::string PHYS_NOLE_STAIRCASE_CODE("PhysNoleStaircaseCode");
		const std::string PHYS_GODDESS_STATUE_CODE("PhysGoddessStatueCode");
		const std::string PHYS_NOLE_STAIRCASE_ROUTINE("HandleNoleStaircase");
		const std::string PHYS_GODDESS_STATUE_ROUTINE("HandleGoddessStatue");
		const std::string PHYS_ARRIVAL_CODE("PhysArrivalCode");
		const std::string PHYS_ARRIVAL_ROUTINE("SetPlayerArrivalZ");
		const std::string EQUIP_FIRST_BREASTPLATE("EquipFirstBreastplate");
		const std::string EQUIP_SWORD_PAL_ITEMS_SECTION("SwordPalSwapIdxSection");
		const std::string EQUIP_ARMOUR_PAL_ITEMS_SECTION("ArmourPalSwapIdxSection");
		const std::string EQUIP_DEFENCE_ROUTINE("UpdatePlayerDefence");
		const std::string EQUIP_PAL_ROUTINE("UpdateEquipPal");
		const std::string EQUIP_PAL_SCAN_ROUTINE("UpdateEquipPalEntries");
		const std::string EQUIP_SWORD_PAL_ITEMS("SwordPalSwapIdx");
		const std::string EQUIP_ARMOUR_PAL_ITEMS("ArmourPalSwapIdx");

		const std::string PALETTE_DATA_FILE("code/sprites/spritepalettes.asm");
		const std::string PALETTE_LUT_FILE("assets_packed/spritedata/spritepallookup.bin");
		const std::string PALETTE_LO_FILE("assets_packed/graphics/spritepalettes/lo%03d.pal");
		const std::string PALETTE_HI_FILE("assets_packed/graphics/spritepalettes/hi%03d.pal");
		const std::string PALETTE_PROJECTILE_1_FILE("assets_packed/graphics/spritepalettes/projectile1.pal");
		const std::string PALETTE_PROJECTILE_2_FILE("assets_packed/graphics/spritepalettes/projectile2.pal");
		const std::string SPRITE_LUT_FILE("assets_packed/spritedata/spritegfxoffsettable.bin");
		const std::string SPRITE_ANIMS_FILE("code/pointertables/sprites/spriteanimations.asm");
		const std::string SPRITE_ANIM_FRAMES_FILE("code/pointertables/sprites/spriteanimationframes.asm");
		const std::string SPRITE_FRAME_DATA_FILE("code/sprites/spriteframes.asm");
		const std::string SPRITE_FRAME_FILE("assets_packed/graphics/sprites/spr%03d_frm%02d.frm");
		const std::string ITEM_PROPERTIES_FILE("assets_packed/script/items.bin");
		const std::string SPRITE_BEHAVIOUR_OFFSET_FILE("assets_packed/spritedata/behaviouroffsets.bin");
		const std::string SPRITE_BEHAVIOUR_TABLE_FILE("assets_packed/spritedata/behaviourtable.bin");
		const std::string SPRITE_ANIM_FLAGS_LOOKUP_FILE("assets_packed/spritedata/spriteanimflags.bin");
		const std::string SPRITE_VISIBILITY_FLAGS_FILE("assets_packed/roomdata/flagactions/spritevisibility.bin");
		const std::string ONE_TIME_EVENT_FLAGS_FILE("assets_packed/roomdata/flagactions/onetime.bin");
		const std::string ROOM_CLEAR_FLAGS_FILE("assets_packed/roomdata/flagactions/roomcleared.bin");
		const std::string LOCKED_DOOR_SPRITE_FLAGS_FILE("assets_packed/roomdata/flagactions/lockeddoorsprites.bin");
		const std::string PERMANENT_SWITCH_FLAGS_FILE("assets_packed/roomdata/flagactions/permanentswitches.bin");
		const std::string SACRED_TREE_FLAGS_FILE("assets_packed/roomdata/flagactions/sacredtrees.bin");
		const std::string SPRITE_GFX_IDX_LOOKUP_FILE("assets_packed/spritedata/spritegfx.bin");
		const std::string SPRITE_DIMENSIONS_LOOKUP_FILE("assets_packed/spritedata/spritedimensions.bin");
		const std::string ROOM_SPRITE_TABLE_OFFSETS_FILE("assets_packed/spritedata/roomtableoffsets.bin");
		const std::string ENEMY_STATS_FILE("assets_packed/spritedata/enemystats.bin");
		const std::string ROOM_SPRITE_TABLE_FILE("assets_packed/spritedata/roomspritetable.bin");
		const std::string INVENTORY_ITEMS_FILE("assets_packed/misc/inventory/inventoryitems.bin");
		const std::string EQUIP_INVENTORY_LAYOUT_FILE("assets_packed/misc/inventory/inventoryequip.bin");
		const std::string INPUT_PLAYBACK_FILE("assets_packed/misc/playbackinputtable.bin");
		const std::string FRIDAY_ANIMATION_DATA_FILE("code/misc/fridayanimationdata.asm");
		const std::string FRIDAY_ANIMATION_FILE("assets_packed/misc/fridayanim/fridayanim%02d.bin");
		const std::string DAMAGE_CONSTANTS_FILE("code/include/constants/damage.inc");
		const std::string SPAWN_CODE_FILE("code/maps/loadroomsprites.asm");
		const std::string SPRITE_CONSTANTS_FILE("code/include/constants/sprites.inc");
		const std::string BEHAVIOUR_CODE_FILE("code/sprites/spritebehaviours.asm");
		const std::string PLAYBACK_INPUT_CODE_FILE("code/gamelogic/playbackinput.asm");
		const std::string PLAYBACK_CONTROL_CODE_FILE("code/gamelogic/gameloop.asm");
		const std::string PLAYBACK_FLOOR_CODE_FILE("code/gamelogic/floortypes.asm");
		const std::string PLAYBACK_COMBAT_CODE_FILE("code/gamelogic/combat.asm");
		const std::string PLAYBACK_RESCUE_CODE_FILE("code/sprites/playerspecialanim.asm");
		const std::string PLAYBACK_GOLA_CODE_FILE("code/gamelogic/ai/enemies/gola.asm");
		const std::string PLAYBACK_STONE_WARRIOR_CODE_FILE("code/gamelogic/ai/enemies/stonewarrior.asm");
		const std::string ENEMY_AI_FILE("code/gamelogic/ai/enemyaidispatch.asm");
		const std::string PHYS_PLAYER_FILE("code/maps/mapload.asm");
		const std::string PHYS_GRAVITY_FILE("code/gamelogic/gravity.asm");
		const std::string PHYS_HITBOX_FILE("code/maps/loadroomsprites.asm");
		const std::string PHYS_COLLISION_FILE("code/gamelogic/collision.asm");
		const std::string PHYS_MOVEMENT_FILE("code/gamelogic/playermovement.asm");
		const std::string PHYS_FLOOR_FILE("code/gamelogic/floortypes.asm");
		const std::string BUILD_LIST_FILE("build.yaml");
		const std::string EQUIP_DEFENCE_FILE("code/inventory/inventorymenu.asm");
		const std::string EQUIP_PAL_FILE("code/misc/equipmentpaletteswap.asm");
	}

	namespace Strings
	{
		const std::string REGION_CHECK("RegionCheck");
		const std::string REGION_CHECK_ROUTINE("RegionCheckRoutine");
		const std::string REGION_CHECK_STRINGS("RegionCheckStrings");
		const std::string REGION_CHECK_DATA_SECTION("RegionCheckDataSection");
		const std::string REGION_ERROR_LINE1("RegionErrorLine1");
		const std::string REGION_ERROR_NTSC("RegionErrorNTSC");
		const std::string REGION_ERROR_PAL("RegionErrorPAL");
		const std::string REGION_ERROR_LINE3("RegionErrorLine3");
		const std::string STRING_SECTION("StringData");
		const std::string STRING_BANK("StringBank%01d");
		const std::string STRING_BANK_PTR("StringBankPtr");
		const std::string STRING_BANK_PTR_DATA("StringBankPtrs");
		const std::string STRING_BANK_PTR_PTR("StringPtr");
		const std::string STRING_PTRS("StringPtrs");
		const std::string HUFFMAN_SECTION("HuffmanSection");
		const std::string HUFFMAN_OFFSETS("HuffTableOffsets");
		const std::string HUFFMAN_TABLES("HuffTables");

		const std::string STRING_TABLE_DATA("StringTables");
		const std::string SAVE_GAME_LOCATIONS("SaveGameLocations");
		const std::string SAVE_GAME_LOCATIONS_LEA("SaveGameLocationsLea");
		const std::string ISLAND_MAP_LOCATIONS("IslandMapLocations");
		const std::string CHAR_NAME_TABLE("CharacterNameTable");
		const std::string SPECIAL_CHAR_NAME_TABLE("SpecialCharacterNameTable");
		const std::string DEFAULT_NAME("DefaultName");
		const std::string ITEM_NAME_TABLE("ItemNameTable");
		const std::string MENU_STRING_TABLE("MenuStringTable");

		const std::string INTRO_STRING_DATA("IntroStrings");
		const std::string INTRO_STRING_PTRS("IntroStringPointers");
		const std::string INTRO_STRING("IntroString%d");
		const std::string END_CREDIT_STRING_SECTION("EndCreditTextSection");
		const std::string END_CREDIT_STRINGS("EndCreditText");

		const std::string SPRITE_TALK_SFX("SpriteIdToTalkSfx");
		const std::string SPRITE_TALK_SFX_SECTION("SpriteIdToTalkSfxSection");
		const std::string CHARACTER_TALK_SFX("SpecialCharacterSfxList");
		const std::string CHARACTER_TALK_SFX_SECTION("SpecialCharacterSfxListSection");

		const std::string CUTSCENE_SCRIPT_TABLE("CutsceneScriptTable");
		const std::string ROOM_CHARACTER_TABLE("RoomDialogueTable");
		const std::string CHARACTER_SCRIPT_TABLE("CharacterScriptTable");
		const std::string MAIN_SCRIPT_TABLE("Script");
		const std::string MISC_SCRIPT_SECTION("MiscScriptSection");
		const std::string MAIN_SCRIPT_SECTION("MainScriptSection");
		const std::string ROOM_CHARACTER_TABLE_SECTION("RoomCharacterTableSection");

		const std::string STRINGS_FILE("code/text/strings.asm");
		const std::string STRING_PTR_FILE("code/pointertables/stringbankptr.asm");
		const std::string STRING_BANK_PTR_FILE("code/pointertables/strings/stringptrs.asm");
		const std::string STRING_BANK_FILE("assets_packed/strings/main/strings%02d.huf");
		const std::string STRING_BANK_FILE_PATTERN("strings%02d.huf");
		const std::string REGION_CHECK_FILE("code/system/regioncheck.asm");
		const std::string REGION_CHECK_STRINGS_FILE("code/system/regioncheck_strings.asm");
		const std::string REGION_CHECK_ROUTINE_FILE("code/system/regioncheck_routine.asm");
		const std::string HUFFMAN_OFFSETS_FILE("assets_packed/strings/main/huffmancharoffsets.bin");
		const std::string HUFFMAN_TABLE_FILE("assets_packed/strings/main/huffmantables.bin");
		const std::string STRING_TABLE_DATA_FILE("code/text/stringtables.asm");
		const std::string SAVE_GAME_LOCATIONS_FILE("assets_packed/script/savegamelocations.bin");
		const std::string ISLAND_MAP_LOCATIONS_FILE("assets_packed/script/islandmaplocations.bin");
		const std::string CHAR_NAME_TABLE_FILE("assets_packed/strings/names/characternames.bin");
		const std::string SPECIAL_CHAR_NAME_TABLE_FILE("assets_packed/strings/names/specialcharacternames.bin");
		const std::string DEFAULT_NAME_FILE("assets_packed/strings/names/defaultname.bin");
		const std::string ITEM_NAME_TABLE_FILE("assets_packed/strings/names/itemnames.bin");
		const std::string MENU_STRING_TABLE_FILE("assets_packed/strings/names/system.bin");
		const std::string INTRO_STRING_DATA_FILE("code/text/introstrings.asm");
		const std::string INTRO_STRING_PTRS_FILE("code/pointertables/strings/introstringptrs.asm");
		const std::string INTRO_STRING_FILE("assets_packed/strings/intro/string%02d.bin");
		const std::string END_CREDIT_STRINGS_FILE("assets_packed/strings/ending/credits.bin");
		const std::string CHARSET_DATA_FILE("metadata/charset_%s.yaml");
		const std::string CHARSET_CONSTANTS_FILE("code/include/constants/charset/charset_%s.inc");
		const std::string SPRITE_TALK_SFX_FILE("assets_packed/script/spritetalksfx.bin");
		const std::string CHARACTER_TALK_SFX_FILE("assets_packed/script/charactertalksfx.bin");
		const std::string CUTSCENE_SCRIPT_FILE("code/script/cutscenes/script_cutscenetable.asm");
		const std::string ROOM_DIALOGUE_TABLE_FILE("assets_packed/roomdata/roomcharatertable.bin");
		const std::string CHARACTER_SCRIPT_FILE("code/script/characters/script_charactertable.asm");
		const std::string MAIN_SCRIPT_FILE("assets_packed/script/script.bin");
	}

	namespace Graphics
	{
		const std::string SYS_FONT("SystemFont");
		const std::string SYS_FONT_SIZE("SystemFontSize");
		const std::string MAIN_FONT("MainFont");
		const std::string MAIN_FONT_PTR("MainFontPtr");

		const std::string INV_SECTION("InventoryGraphics");
		const std::string INV_FONT("MenuFont");
		const std::string INV_FONT_SIZE("MenuFontSize");
		const std::string INV_CURSOR("MenuCursor2BPP");
		const std::string INV_CURSOR_SIZE("MenuCursor2BPPSize");
		const std::string INV_ARROW("ArrowGraphic2BPP");
		const std::string INV_ARROW_SIZE("ArrowGraphic2BPPSize");
		const std::string INV_UNUSED1("Unused1_2BPP");
		const std::string INV_UNUSED1_PLUS6("Unused1_2BPP+6");
		const std::string INV_UNUSED1_SIZE("Unused1_2BPPSize");
		const std::string INV_UNUSED2("Unused2_2BPP");
		const std::string INV_UNUSED2_PLUS4("Unused2_2BPP+4");
		const std::string INV_UNUSED2_SIZE("Unused2_2BPPSize");
		const std::string INV_PAL1("InvPalette1");
		const std::string INV_PAL2("InvPalette2_GreyedOut");
		const std::string INV_ITEM_PAL("InvItemPal");
		const std::string INV_ITEM_PAL_SECTION("InvItemPalData");

		const std::string DOWN_ARROW("DownArrowGfx");
		const std::string DOWN_ARROW_SECTION("DownArrowGfxSection");
		const std::string RIGHT_ARROW("RightArrowGfx");
		const std::string RIGHT_ARROW_SECTION("RightArrowGfxSection");
		const std::string TEXTBOX_2LINE_MAP("InventoryTextBoxTilemap");
		const std::string TEXTBOX_3LINE_MAP("TextBoxTilemap");

		const std::string PLAYER_PAL("DefaultPlayerPal");
		const std::string HUD_PAL("StatusBarPal");
		const std::string HUD_PAL_LEA2("StatusBarPal_Lea2");
		const std::string MISC_PAL_SECTION("MiscPalSection");
		const std::string EQUIP_PAL_SECTION("EquipPalSection");
		const std::string SWORD_PAL_SWAPS("SwordPalSwaps");
		const std::string ARMOUR_PAL_SWAPS("ArmourPalSwaps");

		const std::string STATUS_FX_POINTERS("StatusAnimPtrs");
		const std::string STATUS_FX_DATA("StatusAnimData");
		const std::string STATUS_FX_POISON("PoisonAnim");
		const std::string STATUS_FX_POISON_FRAME("PoisonAnimFrame%d");
		const std::string STATUS_FX_CONFUSION("ConfusionAnim");
		const std::string STATUS_FX_CONFUSION_FRAME("ConfusionAnimFrame%d");
		const std::string STATUS_FX_PARALYSIS("ParalysisAnim");
		const std::string STATUS_FX_PARALYSIS_FRAME("ParalysisAnimFrame%d");
		const std::string STATUS_FX_CURSE("CurseAnim");
		const std::string STATUS_FX_CURSE_FRAME("CurseAnimFrame%d");
		const std::string STATUS_FX_SECTION("StatusFxSection");

		const std::string SWORD_FX_DATA("SwordGfxData");
		const std::string INV_TILEMAP("InvScreenTilemap");
		const std::string SWORD_MAGIC("MagicSwordGfx");
		const std::string SWORD_MAGIC_LEA("MagicSwordGfxLea");
		const std::string SWORD_THUNDER("ThunderSwordGfx");
		const std::string SWORD_THUNDER_LEA("ThunderSwordGfxLea");
		const std::string SWORD_GAIA("GaiaSwordGfx");
		const std::string SWORD_ICE("IceSwordGfx");
		const std::string SWORD_ICE_LEA("IceSwordGfxLea");
		const std::string COINFALL("CoinFallGfx");
		const std::string SWORD_FX_SECTION("SwordGfxSection");

		const std::string HUD_SECTION("HudSection");
		const std::string HUD_TILEMAP("StatusBarTilemap");
		const std::string HUD_TILESET("StatusBarGfx");

		const std::string ISLAND_MAP_DATA("IslandMap");
		const std::string ISLAND_MAP_FG_TILES("IslandMapFg");
		const std::string ISLAND_MAP_FG_MAP("IslandMapFgMap");
		const std::string ISLAND_MAP_FG_PAL("IslandMapFgPal");
		const std::string ISLAND_MAP_BG_TILES("IslandMapBg");
		const std::string ISLAND_MAP_BG_MAP("IslandMapBgMap");
		const std::string ISLAND_MAP_BG_PAL("IslandMapBgPal");
		const std::string ISLAND_MAP_DOTS("MapDots");
		const std::string ISLAND_MAP_FRIDAY("MapFriday");

		const std::string LITHOGRAPH_DATA("LithographData");
		const std::string LITHOGRAPH_PAL("LithographPalette");
		const std::string LITHOGRAPH_TILES("Lithograph");
		const std::string LITHOGRAPH_MAP("LithographTilemap");

		const std::string SEGA_LOGO_DATA("SegaLogo");
		const std::string SEGA_LOGO_ROUTINES1("SegaLogoRoutines1");
		const std::string SEGA_LOGO_PAL("SegaLogoPalette");
		const std::string SEGA_LOGO_PAL_LEA("SegaLogoPaletteLea");
		const std::string SEGA_LOGO_ROUTINES2("SegaLogoRoutines2");
		const std::string SEGA_LOGO_TILES("SegaLogoTiles");

		const std::string CLIMAX_LOGO_DATA("ClimaxLogoData");
		const std::string CLIMAX_LOGO_PAL("ClimaxLogoPalette");
		const std::string CLIMAX_LOGO_TILES("ClimaxLogo");
		const std::string CLIMAX_LOGO_MAP("ClimaxLogoMap");

		const std::string TITLE_DATA("TitleScreen");
		const std::string TITLE_PALETTE_BLUE("TitlePaletteBlueFade");
		const std::string TITLE_PALETTE_BLUE_LEA("TitlePaletteBlueFadeLea");
		const std::string TITLE_PALETTE_YELLOW("TitlePaletteYellowFade");
		const std::string TITLE_PALETTE_YELLOW_LEA("TitlePaletteYellowFadeLea");
		const std::string TITLE_1_TILES("Title1");
		const std::string TITLE_1_MAP("Title1Map");
		const std::string TITLE_2_TILES("Title2");
		const std::string TITLE_2_MAP("Title2Map");
		const std::string TITLE_3_TILES("Title3");
		const std::string TITLE_3_MAP("Title3Map");
		const std::string TITLE_3_PAL("Title3Palette");
		const std::string TITLE_3_PAL_LEA2("Title3Palette_Lea2");
		const std::string TITLE_3_PAL_LEA3("Title3Palette_Lea3");
		const std::string TITLE_3_PAL_LEA4("Title3Palette_Lea4");
		const std::string TITLE_3_PAL_HIGHLIGHT("Title3PaletteHighlight");
		const std::string TITLE_ROUTINES_1("TitleRoutines1");
		const std::string TITLE_ROUTINES_2("TitleRoutines2");
		const std::string TITLE_ROUTINES_3("TitleRoutines3");

		const std::string GAME_LOAD_DATA("GameLoadScreen");
		const std::string GAME_LOAD_ROUTINES_1("GameLoadScreenRoutines1");
		const std::string GAME_LOAD_ROUTINES_2("GameLoadScreenRoutines2");
		const std::string GAME_LOAD_ROUTINES_3("GameLoadScreenRoutines3");
		const std::string GAME_LOAD_ROUTINES_4("GameLoadScreenRoutines4");
		const std::string GAME_LOAD_PALETTE("GameStartPalette");
		const std::string GAME_LOAD_PALETTE_LEA("GameLoadScreen");
		const std::string GAME_LOAD_PLAYER_PALETTE("InitialPlayerPal");
		const std::string GAME_LOAD_CHARS("LoadGameScreenCharsCmp");
		const std::string GAME_LOAD_TILES("LoadGameScreenGfxCmp");
		const std::string GAME_LOAD_MAP("LoadGameScreenTilemapCmp");

		const std::string END_CREDITS_DATA("EndCreditsData");
		const std::string END_CREDITS_PAL("EndCreditPal");
		const std::string END_CREDITS_FONT("EndCreditFont");
		const std::string END_CREDITS_LOGOS("EndCreditLogos");
		const std::string END_CREDITS_MAP("EndCreditLogoMap");

		const std::string INV_GRAPHICS_FILE("code/inventory/graphics.asm");
		const std::string SYS_FONT_FILE("assets_packed/graphics/fonts/system.bin");
		const std::string INV_FONT_FILE("assets_packed/graphics/fonts/menufont.1bpp");
		const std::string INV_FONT_LARGE_FILE("assets_packed/graphics/fonts/menufont.lz77");
		const std::string MAIN_FONT_FILE("assets_packed/graphics/fonts/mainfont.1bpp");
		const std::string INV_CURSOR_FILE("assets_packed/graphics/static/inventory/cursor.2bpp");
		const std::string INV_ARROW_FILE("assets_packed/graphics/static/inventory/arrow.2bpp");
		const std::string INV_UNUSED1_FILE("assets_packed/graphics/static/inventory/unused1.2bpp");
		const std::string INV_UNUSED2_FILE("assets_packed/graphics/static/inventory/unused2.2bpp");
		const std::string INV_PAL1_FILE("assets_packed/graphics/static/inventory/inv1.pal");
		const std::string INV_PAL2_FILE("assets_packed/graphics/static/inventory/invitemgreyedout.pal");
		const std::string PLAYER_PAL_FILE("assets_packed/graphics/miscpalettes/defaultplayer.pal");
		const std::string HUD_PAL_FILE("assets_packed/graphics/static/hud/hud.pal");
		const std::string INV_ITEM_PAL_FILE("assets_packed/graphics/static/inventory/invitempal.pal");
		const std::string SWORD_PAL_FILE("assets_packed/graphics/miscpalettes/swordpalswaps.pal");
		const std::string ARMOUR_PAL_FILE("assets_packed/graphics/miscpalettes/armourpalswaps.pal");
		const std::string DOWN_ARROW_FILE("assets_packed/graphics/static/textbox/downarrow.bin");
		const std::string RIGHT_ARROW_FILE("assets_packed/graphics/static/textbox/rightarrow.bin");
		const std::string STATUS_FX_POINTER_FILE("code/pointertables/graphics/statusanimptrs.asm");
		const std::string STATUS_FX_DATA_FILE("code/graphics/staticimages/statusfx.asm");
		const std::string STATUS_FX_POISON_FILE("assets_packed/graphics/static/statuseffects/poison%d.lz77");
		const std::string STATUS_FX_CONFUSION_FILE("assets_packed/graphics/static/statuseffects/confusion%d.lz77");
		const std::string STATUS_FX_PARALYSIS_FILE("assets_packed/graphics/static/statuseffects/paralysis%d.lz77");
		const std::string STATUS_FX_CURSE_FILE("assets_packed/graphics/static/statuseffects/curse%d.lz77");
		const std::string SWORD_FX_DATA_FILE("code/graphics/staticimages/swordfx.asm");
		const std::string INV_TILEMAP_FILE("assets_packed/graphics/static/inventory/invtilemap.lz77");
		const std::string SWORD_MAGIC_FILE("assets_packed/graphics/static/swordeffects/magic.lz77");
		const std::string SWORD_THUNDER_FILE("assets_packed/graphics/static/swordeffects/thunder.lz77");
		const std::string SWORD_GAIA_FILE("assets_packed/graphics/static/swordeffects/gaia.lz77");
		const std::string SWORD_ICE_FILE("assets_packed/graphics/static/swordeffects/ice.lz77");
		const std::string COINFALL_FILE("assets_packed/graphics/static/swordeffects/coinfall.lz77");
		const std::string TEXTBOX_2LINE_MAP_FILE("assets_packed/graphics/static/textbox/twolinetextbox.map");
		const std::string TEXTBOX_3LINE_MAP_FILE("assets_packed/graphics/static/textbox/threelinetextbox.map");
		const std::string HUD_TILEMAP_FILE("assets_packed/graphics/static/hud/hudtilemap.map");
		const std::string HUD_TILESET_FILE("assets_packed/graphics/static/hud/hud.lz77");
		const std::string END_CREDITS_DATA_FILE("code/ending/endcreditsdata.asm");
		const std::string END_CREDITS_PAL_FILE("assets_packed/graphics/static/ending/credits.pal");
		const std::string END_CREDITS_FONT_FILE("assets_packed/graphics/fonts/credits.lz77");
		const std::string END_CREDITS_LOGOS_FILE("assets_packed/graphics/static/ending/logos.lz77");
		const std::string END_CREDITS_MAP_FILE("assets_packed/graphics/static/ending/logos.rle");
		const std::string ISLAND_MAP_DATA_FILE("code/graphics/staticimages/islandmap.asm");
		const std::string ISLAND_MAP_FG_TILES_FILE("assets_packed/graphics/static/islandmap/foreground.lz77");
		const std::string ISLAND_MAP_FG_MAP_FILE("assets_packed/graphics/static/islandmap/foreground.rle");
		const std::string ISLAND_MAP_BG_TILES_FILE("assets_packed/graphics/static/islandmap/background.lz77");
		const std::string ISLAND_MAP_BG_MAP_FILE("assets_packed/graphics/static/islandmap/background.rle");
		const std::string ISLAND_MAP_DOTS_FILE("assets_packed/graphics/static/islandmap/dots.lz77");
		const std::string ISLAND_MAP_FRIDAY_FILE("assets_packed/graphics/static/islandmap/friday.lz77");
		const std::string ISLAND_MAP_FG_PAL_FILE("assets_packed/graphics/static/islandmap/foreground.pal");
		const std::string ISLAND_MAP_BG_PAL_FILE("assets_packed/graphics/static/islandmap/background.pal");
		const std::string TITLE_DATA_FILE("code/title/titlescreen.asm");
		const std::string TITLE_PALETTE_BLUE_FILE("assets_packed/graphics/static/titlescreen/blues.pal");
		const std::string TITLE_PALETTE_YELLOW_FILE("assets_packed/graphics/static/titlescreen/yellows.pal");
		const std::string TITLE_1_TILES_FILE("assets_packed/graphics/static/titlescreen/title1.lz77");
		const std::string TITLE_1_MAP_FILE("assets_packed/graphics/static/titlescreen/title1.rle");
		const std::string TITLE_2_TILES_FILE("assets_packed/graphics/static/titlescreen/title2.lz77");
		const std::string TITLE_2_MAP_FILE("assets_packed/graphics/static/titlescreen/title2.rle");
		const std::string TITLE_3_TILES_FILE("assets_packed/graphics/static/titlescreen/title3.lz77");
		const std::string TITLE_3_MAP_FILE("assets_packed/graphics/static/titlescreen/title3.rle");
		const std::string TITLE_3_PAL_FILE("assets_packed/graphics/static/titlescreen/title3.pal");
		const std::string TITLE_3_PAL_HIGHLIGHT_FILE("assets_packed/graphics/static/titlescreen/title3_highlight.pal");
		const std::string TITLE_ROUTINES_1_FILE("code/title/titlescreen1.asm");
		const std::string TITLE_ROUTINES_2_FILE("code/title/titlescreen2.asm");
		const std::string TITLE_ROUTINES_3_FILE("code/title/titlescreen3.asm");
		const std::string LITHOGRAPH_DATA_FILE("code/graphics/staticimages/lithographdata.asm");
		const std::string LITHOGRAPH_PAL_FILE("assets_packed/graphics/static/lithograph/lithograph.pal");
		const std::string LITHOGRAPH_TILES_FILE("assets_packed/graphics/static/lithograph/lithograph.lz77");
		const std::string LITHOGRAPH_MAP_FILE("assets_packed/graphics/static/lithograph/lithograph.rle");
		const std::string SEGA_LOGO_DATA_FILE("code/graphics/staticimages/segalogo.asm");
		const std::string SEGA_LOGO_ROUTINES1_FILE("code/graphics/staticimages/segalogo1.asm");
		const std::string SEGA_LOGO_PAL_FILE("assets_packed/graphics/static/logos/sega.pal");
		const std::string SEGA_LOGO_ROUTINES2_FILE("code/graphics/staticimages/segalogo2.asm");
		const std::string SEGA_LOGO_TILES_FILE("assets_packed/graphics/static/logos/sega.lz77");
		const std::string CLIMAX_LOGO_DATA_FILE("code/graphics/staticimages/climaxlogodata.asm");
		const std::string CLIMAX_LOGO_PAL_FILE("assets_packed/graphics/static/logos/climax.pal");
		const std::string CLIMAX_LOGO_TILES_FILE("assets_packed/graphics/static/logos/climax.lz77");
		const std::string CLIMAX_LOGO_MAP_FILE("assets_packed/graphics/static/logos/climax.rle");
		const std::string GAME_LOAD_DATA_FILE("code/title/gameloadscreen.asm");
		const std::string GAME_LOAD_ROUTINES_1_FILE("code/title/gameloadscreen1.asm");
		const std::string GAME_LOAD_ROUTINES_2_FILE("code/title/gameloadscreen2.asm");
		const std::string GAME_LOAD_ROUTINES_3_FILE("code/title/gameloadscreen3.asm");
		const std::string GAME_LOAD_ROUTINES_4_FILE("code/title/gameloadscreen4.asm");
		const std::string GAME_LOAD_PALETTE_FILE("assets_packed/graphics/static/loadgame/loadgame.pal");
		const std::string GAME_LOAD_PLAYER_PALETTE_FILE("assets_packed/graphics/static/loadgame/nigel.pal");
		const std::string GAME_LOAD_CHARS_FILE("assets_packed/graphics/static/loadgame/chars.lz77");
		const std::string GAME_LOAD_TILES_FILE("assets_packed/graphics/static/loadgame/tiles.lz77");
		const std::string GAME_LOAD_MAP_FILE("assets_packed/graphics/static/loadgame/tilemap.rle");
	}

	namespace Tilesets
	{
		const std::string INTRO_FONT("IntroFont");
		const std::string INTRO_FONT_PTR("IntroFontPtr");
		const std::string DATA_LOC("TilesetData");
		const std::string PTRTAB_LOC("TilesetPtrTable");
		const std::string ANIM_DATA_LOC("AnimatedTilesetTable");
		const std::string ANIM_LIST_LOC("AnimatedTilesetData");
		const std::string ANIM_IDX_LOC("AnimatedTilesetIdxs");
		const std::string PTRTAB_BEGIN_LOC("Tilesets");
		const std::string PTR_LOC("TilesetPointers");
		const std::string LABEL_FORMAT_STRING("Tileset%02d");
		const std::string ANIM_LABEL_FORMAT_STRING("Tileset%02dAnim%02d");
		const std::string ANIM_PTR_LABEL_FORMAT_STRING("Tileset%02dAnim%02dPtr");
		const std::string SECTION("TilesetSection");

		const std::string ANIM_FILENAME_FORMAT_STRING("assets_packed/graphics/tilesets/animated/tileset%02dAnim%02d.bin");
		const std::string FILENAME_FORMAT_STRING("assets_packed/graphics/tilesets/tileset%02d.lz77");
		const std::string INTRO_FONT_FILENAME("assets_packed/graphics/fonts/introfont.bin");
		const std::string INCLUDE_FILE("code/graphics/tileset_data.asm");
		const std::string PTRTAB_FILE("code/pointertables/graphics/tilesetpointers.asm");
		const std::string ANIM_FILE("code/maps/animtilesettbl.asm");
	}

	namespace Blocksets
	{
		const std::string PRI_PTRS("BlocksetPrimaryPointers");
		const std::string SEC_PTRS("BlocksetSecondaryPointers");
		const std::string DATA("Blocksets");
		const std::string POINTER("BigTilesListPtr");
		const std::string PRI_LABEL("BigTilesList");
		const std::string SECTION("BlocksetSection");
		const std::string SEC_LABEL("BTPtr%02d");
		const std::string BLOCKSET_LABEL("BT%02d_%02d");

		const std::string PRI_PTR_FILE("code/pointertables/blocks/primaryblocksetpointers.asm");
		const std::string SEC_PTR_FILE("code/pointertables/blocks/secondaryblocksetpointers.asm");
		const std::string DATA_FILE("code/blocks/blocksets.asm");
		const std::string BLOCKSET_FILE("assets_packed/graphics/blocksets/blockset%02d_%02d.cbs");
	}

	namespace Rooms
	{
		const std::string ROOM_DATA_PTR("RoomDataPtr");
		const std::string ROOM_DATA("RoomData_0");
		const std::string MAP_DATA("RoomMaps");
		const std::string ROOM_EXITS_PTR("RoomExitsPtr");
		const std::string ROOM_EXITS("RoomExits");
		const std::string ROOM_PALS_PTR("RoomPalPtr");
		const std::string ROOM_PALS("RoomPals");
		const std::string ROOM_PAL_NAME("RoomPal%02d");
		const std::string PALETTE_FORMAT_STRING("pal%03d");
		const std::string MAP_FORMAT_STRING("Map%03d");
		const std::string ROOM_FALL_DEST("RoomFallDestination");
		const std::string ROOM_CLIMB_DEST("RoomClimbDestination");
		const std::string ROOM_TRANSITIONS("RoomTransitionLookup");
		const std::string PALETTE_LAVA("LavaPaletteRotation");
		const std::string PALETTE_WARP("KazaltWarpPalette");
		const std::string PALETTE_LANTERN("LabrynthLitPal");
		const std::string CHEST_CONTENTS("ChestContents");
		const std::string CHEST_OFFSETS("RoomChestOffsets");

		const std::string MISC_WARP_SECTION("MiscWarpSection");
		const std::string FALL_TABLE_LEA_LOC("FallTableLeaLoc");
		const std::string CLIMB_TABLE_LEA_LOC("ClimbTableLeaLoc");
		const std::string TRANSITION_TABLE_LEA_LOC1("TransitionTableLeaLoc1");
		const std::string TRANSITION_TABLE_LEA_LOC2("TransitionTableLeaLoc2");
		const std::string CHECK_ROOM_TRANSITION_ROUTINE("CheckForRoomTransition");
		const std::string GET_ORIGINAL_ROOM_ROUTINE("GetOriginalRoomNum");
		const std::string ROOM_DATA_SECTION("RoomDataSection");
		const std::string CHEST_SECTION("ChestSection");

		const std::string ROOM_VISIT_FLAGS("RoomVisitedFlagLookup");

		const std::string DOOR_OFFSET_TABLE("DoorLookup");
		const std::string DOOR_TABLE("DoorTable");
		const std::string DOOR_TABLE_SECTION("DoorTableSection");
		const std::string GFX_SWAP_FLAGS("RoomGfxSwapFlags");
		const std::string GFX_SWAP_LOCKED_DOOR_FLAGS_LEA1("LockedDoorGfxSwapFlags");
		const std::string GFX_SWAP_LOCKED_DOOR_FLAGS_LEA2("LockedDoorGfxSwapFlagsLEA");
		const std::string GFX_SWAP_TREE_FLAGS("TreeWarpGfxSwapFlags");
		const std::string GFX_SWAP_TABLE("TileSwaps");
		const std::string GFX_SWAP_SECTION("GfxSwapSection");
		const std::string LIFESTOCK_SOLD_FLAGS("LifestockSoldFlags");
		const std::string LIFESTOCK_SOLD_FLAGS_SECTION("LifestockSoldFlagsSection");
		const std::string BIG_TREE_LOCATIONS("BigTreeLocations");
		const std::string BIG_TREE_LOCATIONS_SECTION("BigTreeLocationsSection");
		const std::string SHOP_LIST_LEA1("Shops");
		const std::string SHOP_LIST_LEA2("ShopsLea");
		const std::string SHOP_LIST_SECTION("ShopsSection");
		const std::string LANTERN_ROOM_FLAGS("LightableRooms");
		const std::string LANTERN_ROOM_FLAGS_SECTION("LightableRoomsSection");

		const std::string PALETTE_ANIM_ROUTINE("CheckAndDoLavaPaletteFx");
		const std::string PALETTE_ANIM_ROOM_CHECK("LavaPaletteFxRoomCheck");
		const std::string PALETTE_ANIM_STEP_MASK("LavaPaletteFxStepMask");
		const std::string PALETTE_ANIM_PHASE_MASK("LavaPaletteFxPhaseMask");
		const std::string PALETTE_ANIM_PHASE_SHIFT("LavaPaletteFxPhaseShift");
		const std::string PALETTE_ANIM_CRAM_WRITE1("LavaPaletteFxCramWrite1");
		const std::string PALETTE_ANIM_CRAM_WRITE2("LavaPaletteFxCramWrite2");
		const std::string TILE_ANIM_ROUTINE("LoadAnimTiles");
		const std::string TILE_ANIM_FRAME_COUNT_ROOM_CHECK("AnimTilesFrameCountRoomCheck");
		const std::string TILE_ANIM_FRAME_COUNT("AnimTilesFrameCount");
		const std::string WARP_PAD_ROUTINE("HandleFloorWarpPad");
		const std::string NOLE_WARP_ROOM_CHECK("NoleWarpRoomCheck");
		const std::string TREE_WARP_TRACK_CHECK("TreeWarpTrackCheck");
		const std::string ROOM_MUSIC_ROUTINE("LoadRoomMusic");
		const std::string ROOM_MUSIC_TABLE("RoomMusicLUT");
		const std::string ROOM_MUSIC_TABLE_LOAD("RoomMusicLUTLoad");
		const std::string ROOM_MUSIC_TABLE_SECTION("RoomMusicLUTSection");
		const std::string ROOM_MUSIC_CODE("LoadRoomMusicCode");
		const std::string TREE_WARP_SWAP_CODE("CheckTreeWarpFlagsCode");
		const std::string SET_ROOM_PAL_CODE("SetRoomPalCode");
		const std::string SET_ROOM_PAL_ROUTINE("SetRoomPal");
		const std::string DO_TILE_SWAP_CODE("DoTileSwapCode");
		const std::string DO_TILE_SWAP_ROUTINE("DoTileSwap");
		const std::string DO_TILE_SWAP_CODE_FILE("code/gamelogic/spriterender.asm");
		const std::string TS_GLITCH_FIX("FIX_TS_GLITCH");
		const std::string ROOM_TRANSITION_CHECK_CODE("CheckForRoomTransitionCode");
		const std::string ROOM_TRANSITION_ORIGINAL_CODE("GetOriginalRoomNumCode");
		const std::string STATE_SAVE_RAM_PTRS("SaveGameRamPtrsTable");
		const std::string STATE_LOAD_GAME_NEW("LoadGameNewCode");
		const std::string STATE_CLEAR_GAME_DATA("ClearGameDataCode");
		const std::string STATE_LOAD_ROOM("LoadRoom0Code");
		const std::string STATE_SET_ROOM_VISITED("SetRoomVisitedCode");
		const std::string STATE_TEMP_HEALTH_RESTORE("CheckTempHealthRestoreCode");
		const std::string STATE_GET_ITEM_QTY("GetItemInventoryQtyCode");
		const std::string STATE_SET_ITEM_QTY("UpdateItemQtyInInventoryCode");
		const std::string STATE_ADD_GOLD("AddGoldCode");
		const std::string STATE_SWORD_CHARGE("IncrementSwordChargeCode");
		const std::string STATE_GET_ITEM("GetItemCode");
		const std::string STATE_INIT_LOAD_GAME("InitLoadGameStateSubCode");
		const std::string STATE_HUD_ITEM("UpdateEkeEkeHUDCode");
		const std::string STATE_POCKETS_TRANSFORM("CheckPocketsTransformCode");
		const std::string STATE_POCKETS_ROOMS("RoomsPocketsXformReversedTable");
		const std::string STATE_INIT_PLAYER_FOR_ROOM("InitPlayerForRoomCall");
		const std::string STATE_DEBUG_MODE_ENABLE("DebugModeEnable");

		const std::string DOOR_OFFSET_TABLE_FILE("assets_packed/roomdata/misc/doorlookup.bin");
		const std::string DOOR_TABLE_FILE("assets_packed/roomdata/misc/doortable.bin");
		const std::string GFX_SWAP_FLAGS_FILE("assets_packed/roomdata/flagactions/roomgfxswapflags.bin");
		const std::string GFX_SWAP_LOCKED_DOOR_FLAGS_FILE("assets_packed/roomdata/flagactions/lockeddoorgfxswapflags.bin");
		const std::string GFX_SWAP_TREE_FLAGS_FILE("assets_packed/roomdata/flagactions/treewarpgfxswapflags.bin");
		const std::string GFX_SWAP_TABLE_FILE("assets_packed/roomdata/flagactions/tileswaps.bin");
		const std::string LIFESTOCK_SOLD_FLAGS_FILE("assets_packed/roomdata/flagactions/lifestocksoldflags.bin");
		const std::string BIG_TREE_LOCATIONS_FILE("assets_packed/roomdata/misc/bigtreelocs.bin");
		const std::string SHOP_LIST_FILE("assets_packed/roomdata/misc/shops.bin");
		const std::string LANTERN_ROOM_FILE("assets_packed/roomdata/flagactions/lanternflags.bin");

		const std::string ROOM_DATA_FILE("code/pointertables/maps/roomlist.asm");
		const std::string MAP_DATA_FILE("code/graphics/roommaps.asm");
		const std::string MAP_FILENAME_FORMAT_STRING("assets_packed/maps/%s.cmp");
		const std::string PALETTE_DATA_FILE("code/palettes/roompals.asm");
		const std::string PALETTE_FILENAME_FORMAT_STRING("assets_packed/graphics/roompalettes/%s.pal");
		const std::string WARP_FILENAME("assets_packed/roomdata/warps/exits.bin");
		const std::string FALL_DEST_FILENAME("assets_packed/roomdata/warps/roomfalldests.bin");
		const std::string CLIMB_DEST_FILENAME("assets_packed/roomdata/warps/roomclimbdests.bin");
		const std::string TRANSITION_FILENAME("assets_packed/roomdata/flagactions/roomtransitions.bin");
		const std::string PALETTE_LAVA_FILENAME("assets_packed/graphics/miscpalettes/lavapalette.pal");
		const std::string PALETTE_WARP_FILENAME("assets_packed/graphics/miscpalettes/kazaltwarp.pal");
		const std::string PALETTE_LANTERN_FILENAME("assets_packed/graphics/miscpalettes/labrynthlit.pal");
		const std::string ROOM_VISIT_FLAGS_FILE("assets_packed/roomdata/flagactions/roomvisitflags.bin");
		const std::string CHEST_CONTENTS_FILENAME("assets_packed/roomdata/chests/chestcontents.bin");
		const std::string CHEST_OFFSETS_FILENAME("assets_packed/roomdata/chests/chestoffsets.bin");
		const std::string ROOM_CONSTANTS_FILE("code/include/constants/rooms.inc");
		const std::string ROOM_CONSTANTS_PREFIX("ROOM_");
		const std::string PALETTE_ANIM_CODE_FILE("code/maps/lavapalette.asm");
		const std::string TILE_ANIM_CODE_FILE("code/maps/animtilesets.asm");
		const std::string WARP_PAD_CODE_FILE("code/gamelogic/floortypes.asm");
		const std::string ROOM_MUSIC_CODE_FILE("code/maps/mapload.asm");
		const std::string TILE_SWAP_CODE_FILE("code/maps/mapflagchanges.asm");
		const std::string ROOM_TRANSITION_CODE_FILE("code/maps/roomwarps.asm");
		const std::string STATE_SAVE_CODE_FILE("code/system/savegame.asm");
		const std::string STATE_STATS_CODE_FILE("code/gamelogic/playerstats.asm");
		const std::string STATE_ITEMS_CODE_FILE("code/scripthandling/scriptfuncs_items.asm");
		const std::string STATE_HUD_CODE_FILE("code/graphics/hud.asm");
	}
	namespace Combat
	{
		const std::string ENEMY_STATS_CODE("CombatEnemyStatsCode");
		const std::string PARALYSIS_CHANCE_CODE("CombatParalysisChanceCode");
		const std::string PLAYER_HIT_CODE("CombatPlayerHitCode");
		const std::string PLAYER_DEATH_CODE("CombatPlayerDeathCode");
		const std::string DEATH_SOUND_CODE("CombatDeathSoundCode");
		const std::string DAMAGE_POSE_CODE("CombatDamagePoseCode");
		const std::string PLAYER_ATTACK_CODE("CombatPlayerAttackCode");
		const std::string ENEMY_ATTACK_CODE("CombatEnemyAttackCode");
		const std::string STATUS_UPDATE_CODE("CombatStatusUpdateCode");
		const std::string STATUS_ADD_CODE("CombatStatusAddCode");
		const std::string STATUS_ICON_CODE("CombatStatusIconCode");
		const std::string STATUS_GFX_CODE("CombatStatusGfxCode");
		const std::string DIRECTIONAL_CONTROL_CODE("CombatDirectionalControlCode");
		const std::string FREE_SLOT_CODE("CombatFreeSlotCode");
		const std::string PROJECTILE_SPAWN_CODE("CombatProjectileSpawnCode");
		const std::string TELEPORT_BESIDE_CODE("CombatTeleportBesideCode");
		const std::string CONTACT_DAMAGE_CODE("CombatContactDamageCode");
		const std::string SWORD_EFFECT_CODE("CombatSwordEffectCode");
		const std::string GAME_OVER_CODE("CombatGameOverCode");
		const std::string SWEEP_CODE("CombatSweepCode");
		const std::string HIT_EFFECT_CODE("CombatHitEffectCode");
		const std::string QUAKE_CODE("CombatQuakeCode");
		const std::string GAIA_EFFECT_CODE("CombatGaiaEffectCode");
		const std::string RUN_QUAKE_CODE("CombatRunQuakeCode");
		const std::string QUAKE_DEBRIS_INIT_CODE("CombatQuakeDebrisInitCode");
		const std::string QUAKE_DEBRIS_CODE("CombatQuakeDebrisCode");
		const std::string PROJECTILE_HIT_CODE("CombatProjectileHitCode");
		const std::string SWORD_GFX_CODE("CombatSwordGfxCode");
		const std::string HIT_OVERLAY_CODE("CombatHitOverlayCode");
		const std::string SCREEN_SHAKE_CODE("CombatScreenShakeCode");
		const std::string Z_MOVE_COLLISION_CODE("CombatZMoveCollisionCode");
		const std::string MARK_DEAD_CODE("CombatMarkDeadCode");
		const std::string ENEMY_DEATH_CODE("CombatEnemyDeathCode");
		const std::string COLLAPSE_CODE("CombatCollapseCode");
		const std::string RESCUE_TEST_CODE("CombatRescueTestCode");
		const std::string REVIVE_CODE("CombatReviveCode");
		const std::string LOOT_PICKUP_CODE("CombatLootPickupCode");
		const std::string LOOT_TIME_CODE("CombatLootTimeCode");
		const std::string TREE_CUT_CODE("CombatTreeCutCode");
		const std::string FIND_TREE_CODE("CombatFindTreeCode");
		const std::string LAVA_DAMAGE_CODE("CombatLavaDamageCode");
		const std::string SPIKES_DAMAGE_CODE("CombatSpikesDamageCode");
		const std::string SWAMP_DAMAGE_CODE("CombatSwampDamageCode");
		const std::string FLOOR_DISPATCH_CODE("CombatFloorDispatchCode");
		const std::string ICE_NE_BOOTS_CODE("CombatIceNEBootsCode");
		const std::string ICE_SE_BOOTS_CODE("CombatIceSEBootsCode");
		const std::string ICE_SW_BOOTS_CODE("CombatIceSWBootsCode");
		const std::string ICE_NW_BOOTS_CODE("CombatIceNWBootsCode");
		const std::string CONTROLLER_UPDATE_CODE("CombatControllerUpdateCode");
		const std::string CONTROLLER_READ_CODE("CombatControllerReadCode");
		const std::string CONTROLLER_REG_CODE("CombatControllerRegCode");
		const std::string PROJECT_SPRITES_CODE("CombatProjectSpritesCode");
		const std::string ENEMY_AI_CODE("CombatEnemyAiCode");
		const std::string ENEMY_AI_HANDLERS_SECTION("CombatEnemyAiHandlers");
	}
	namespace Friday
	{
		const std::string UPDATE_CODE("FridayUpdateCode");
		const std::string SWAY_CODE("FridaySwayCode");
		const std::string APPLY_SWAY_CODE("FridayApplySwayCode");
		const std::string MOVES_CODE("FridayMovesCode");
		const std::string FRAME_CODE("FridayFrameCode");
		const std::string TILES_CODE("FridayTilesCode");
		const std::string DELTAS_CODE("FridayDeltasCode");
		const std::string SWAY_TABLE_SECTION("FridaySwayTable");
	}
	namespace Actions
	{
		const std::string INTERACT_SCAN_CODE("ActionsInteractScanCode");
		const std::string PICK_UP_CODE("ActionsPickUpCode");
		const std::string TALK_CODE("ActionsTalkCode");
		const std::string CHEST_CODE("ActionsChestCode");
		const std::string CHEST_GIVE_CODE("ActionsChestGiveCode");
		const std::string CHEST_TAIL_CODE("ActionsChestTailCode");
		const std::string CHEST_TAIL_DE_CODE("ActionsChestTailDeCode");
		const std::string TEXT_WAIT_CODE("ActionsTextWaitCode");
		const std::string TEXT_NO_WAIT_CODE("ActionsTextNoWaitCode");
		const std::string OPEN_CHEST_CODE("ActionsOpenChestCode");
		const std::string CHEST_REFILL_CODE("ActionsChestRefillCode");
		const std::string ACTION_HEAD_CODE("ActionsHeadCode");
		const std::string SWORD_SWING_CODE("ActionsSwordSwingCode");
		const std::string SWING_CODE("ActionsSwingCode");
		const std::string CHARGE_CODE("ActionsChargeCode");
		const std::string ATTACK_POSE_CODE("ActionsAttackPoseCode");
		const std::string CARRY_CODE("ActionsCarryCode");
		const std::string CARRY_NO_CHECK_CODE("ActionsCarryNoCheckCode");
		const std::string CARRY_TAIL_CODE("ActionsCarryTailCode");
		const std::string JUMP_CARRY_CODE("ActionsJumpCarryCode");
		const std::string MENU_CARRY_CODE("ActionsMenuCarryCode");
		const std::string CARRIED_POS_CODE("ActionsCarriedPosCode");
		const std::string THROW_SPEED_CODE("ActionsThrowSpeedCode");
		const std::string THROWN_CODE("ActionsThrownCode");
		const std::string PUT_DOWN_OBJECT_CODE("ActionsPutDownObjectCode");
		const std::string ITEM_CODE("ActionsItemCode");
		const std::string SPECIAL_ANIMATION_CODE("ActionsSpecialAnimationCode");
		const std::string GAIN_ITEM_CODE("ActionsGainItemCode");
		const std::string GAIN_ITEM_ARTICLE_CODE("ActionsGainItemArticleCode");
		const std::string LOOT_TEXT_CODE("ActionsLootTextCode");
		const std::string LOOT_TEXT_ARTICLE_CODE("ActionsLootTextArticleCode");
		const std::string FIND_SHOP_CODE("ActionsFindShopCode");
		const std::string SPECIAL_ITEMS_CODE("ActionsSpecialItemsCode");
		const std::string SHOP_CODE_PREFIX("ShopCode:");
		const std::string SHOP_ENTER_CODE("ActionsShopEnterCode");
		const std::string SHOP_EXIT_CODE("ActionsShopExitCode");
		const std::string SHOP_STAIRS_CODE("ActionsShopStairsCode");
		const std::string BELL_CODE("ActionsBellCode");
		const std::string SELL_PRICE_CODE("ActionsSellPriceCode");
		const std::string ITEM_PROPERTIES_CODE("ActionsItemPropertiesCode");
		const std::string PLAYER_SPRITE_CODE("ActionsPlayerSpriteCode");
		const std::string SPRITE_FRAME_CODE("ActionsSpriteFrameCode");
		const std::string DEBUG_MENU_CODE("ActionsDebugMenuCode");
		const std::string DEBUG_MENU_OPEN_CODE("ActionsDebugMenuOpenCode");
		const std::string DEBUG_MENU_NAMES_CODE("ActionsDebugMenuNamesCode");
		const std::string DEBUG_MENU_JUMPS_CODE("ActionsDebugMenuJumpsCode");
		const std::string DEBUG_SOUND_CODE("ActionsDebugSoundCode");
		const std::string DEBUG_SOUND_OPEN_CODE("ActionsDebugSoundOpenCode");
		const std::string DEBUG_SOUND_LIST_CODE("ActionsDebugSoundListCode");
		const std::string DEBUG_MUSIC_CODE("ActionsDebugMusicCode");
		const std::string DEBUG_MUSIC_OPEN_CODE("ActionsDebugMusicOpenCode");
		const std::string DEBUG_MUSIC_LIST_CODE("ActionsDebugMusicListCode");
		const std::string DEBUG_MAP_CODE("ActionsDebugMapCode");
		const std::string DEBUG_MAP_OPEN_CODE("ActionsDebugMapOpenCode");
		const std::string DEBUG_MAP_LIST_CODE("ActionsDebugMapListCode");
		const std::string DEBUG_FLAG_CODE("ActionsDebugFlagCode");
		const std::string DEBUG_FLAG_OPEN_CODE("ActionsDebugFlagOpenCode");
		const std::string DEBUG_FLAG_ENTER_CODE("ActionsDebugFlagEnterCode");
		const std::string DEBUG_FLAG_OPTIONS_CODE("ActionsDebugFlagOptionsCode");
		const std::string DEBUG_FLAG_OPTIONS_DEFR_CODE("ActionsDebugFlagOptionsDefrCode");
		const std::string DEBUG_FLAG_LIST_CODE("ActionsDebugFlagListCode");
		const std::string DEBUG_POLL_CODE("ActionsDebugPollCode");
	}
	namespace IslandMap
	{
		const std::string DISPLAY_CODE("IslandMapDisplayCode");
		const std::string DISPLAY_CODE_DE("IslandMapDisplayCodeDe");
		const std::string COORDS("IslandMapCoords");
		const std::string LABEL_CODE("IslandMapLabelCode");
		const std::string ROUTE("IslandMapRoute");
		const std::string REINDEX_CODE("IslandMapReindexCode");
		const std::string LOCATION_CODE("IslandMapLocationCode");
		const std::string SINE_CODE("IslandMapSineCode");
		const std::string SINE_TABLE("SineTable");
		const std::string SINE_TABLE_FILE("assets_packed/misc/data/sinetable.bin");
	}
	namespace Lithograph
	{
		const std::string CODE("LithographCode");
	}
	namespace Startup
	{
		const std::string SEGA_CODE("StartupSegaCode");
		const std::string SEGA_TILES_CODE("StartupSegaTilesCode");
		const std::string CLIMAX_CODE("StartupClimaxCode");
		const std::string CLIMAX_WAIT("StartupClimaxWait");
		const std::string TITLE_CODE_1("StartupTitleCode1");
		const std::string TITLE_CODE_1_JP("StartupTitleCode1Jp");
		const std::string TITLE_CODE_1_BETA("StartupTitleCode1Beta");
		const std::string TITLE_CODE_2("StartupTitleCode2");
		const std::string TITLE_CODE_3("StartupTitleCode3");
		const std::string TITLE_CODE_3_NARROW("StartupTitleCode3Narrow");
		const std::string GAME_SELECT_STOP("StartupGameSelectStop");
		const std::string VDP_REGS("StartupVdpRegs");
	}
	namespace Fades
	{
		const std::string BLACK_CODE("FadesBlackCode");
		const std::string DARKNESS_CODE("FadesDarknessCode");
	}

} // namespace RomOffsets
} // namespace Landstalker
