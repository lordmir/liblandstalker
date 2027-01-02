// The combat values the game keeps in its code (entities/combat.yaml), the damage floors'
// (physics.yaml floors.damage) and the stock enemy AI routines (enemy_ai.yaml routines): read
// from the code by its shape in each release's ROM and in the disassembly, written back into the
// operands only (SpriteData::GetCombatRules, GetPhysicsRules, GetEnemyAiRoutines).
#include <landstalker/main/SpriteData.h>
#include <landstalker/main/RomLabels.h>
#include <landstalker/misc/Utils.h>

#include <landstalker/enemy_ai/EnemyAi.h>

#include "CodeShape.h"
#include "CombatCode.h"

#include <yaml-cpp/yaml.h>

#include <algorithm>
#include <cctype>
#include <map>
#include <set>

namespace Landstalker {

namespace {

namespace L = RomLabels::Combat;

// The code shapes: generated from the disassembly's six builds (each instruction's bytes, those
// that differ by release "??"), the operands marked by hand.

// GetEnemyStats (code/maps/loadroomsprites.asm)
const CodeShape::Shape& EnemyStatsShape()
{
	static const CodeShape::Shape shape{ "GetEnemyStats", "code/maps/loadroomsprites.asm", L::ENEMY_STATS_CODE, {
		{ "1029 003b",                          "move.b",  { "SpriteType(a1)", "d0" } },
		{ "41fa ????",                          "lea",     { "EnemyStats(pc)", "a0" } },
		{ "0c10 00ff",                          "cmpi.b",  { "#$FF", "(a0)" } },
		{ "6762",                               "beq.s",   { "_esDone" } },
		{ "b010",                               "cmp.b",   { "(a0)", "d0" } },
		{ "6660",                               "bne.s",   { "_esNext" } },
		{ "1368 0001 003e",                     "move.b",  { "1(a0)", "CurrentHealth(a1)" } },
		{ "0c29 {invincible_health:b} 003e",    "cmpi.b",  { "#{invincible_health}", "CurrentHealth(a1)" } },
		{ "6606",                               "bne.s",   { "_esStats" } },
		{ "08e9 0000 0038",                     "bset",    { "#CF_INVINCIBLE", "CombatFlags(a1)" } },
		{ "4229 003f",                          "clr.b",   { "CurrentSubHealth(a1)" } },
		{ "4240",                               "clr.w",   { "d0" } },
		{ "1028 0002",                          "move.b",  { "2(a0)", "d0" } },
		{ "{defence_shift:q=E148}",             "lsl.w",   { "#{defence_shift}", "d0" } },
		{ "3340 007c",                          "move.w",  { "d0", "Defence(a1)" } },
		{ "1368 0003 0036",                     "move.b",  { "3(a0)", "GoldOrChestContents(a1)" } },
		{ "1028 0004",                          "move.b",  { "4(a0)", "d0" } },
		{ "1200",                               "move.b",  { "d0", "d1" } },
		{ "0200 {attack_mask:b}",               "andi.b",  { "#{attack_mask}", "d0" } },
		{ "{attack_shift:q=E148}",              "lsl.w",   { "#{attack_shift}", "d0" } },
		{ "3340 003c",                          "move.w",  { "d0", "AttackStrength(a1)" } },
		{ "0201 0080",                          "andi.b",  { "#$80", "d1" } },
		{ "e809",                               "lsr.b",   { "#4", "d1" } },
		{ "1028 0005",                          "move.b",  { "5(a0)", "d0" } },
		{ "1400",                               "move.b",  { "d0", "d2" } },
		{ "0200 00c0",                          "andi.b",  { "#$C0", "d0" } },
		{ "ea08",                               "lsr.b",   { "#5", "d0" } },
		{ "8001",                               "or.b",    { "d1", "d0" } },
		{ "4880",                               "ext.w",   { "d0" } },
		{ "337b 0012 0078",                     "move.w",  { "ItemDropProbabilityLookup(pc,d0.w)", "ItemDropProbability(a1)" } },
		{ "0202 003f",                          "andi.b",  { "#$3F", "d2" } },
		{ "1342 0077",                          "move.b",  { "d2", "ItemDrop(a1)" } },
		{ "4e75",                               "rts",     {  } },
		{ "5c88",                               "addq.l",  { "#6", "a0" } },
		{ "6092",                               "bra.s",   { "_esScan" } },
	}, {  } };
	return shape;
}

// ParalysisClearChance (code/gamelogic/combat.asm)
const CodeShape::Shape& ParalysisChanceShape()
{
	static const CodeShape::Shape shape{ "ParalysisClearChance", "code/gamelogic/combat.asm", L::PARALYSIS_CHANCE_CODE, {
		{ "{paralysis_chance_0:w}",             "dc.w",    { "{paralysis_chance_0}" } },
		{ "{paralysis_chance_1:w}",             "dc.w",    { "{paralysis_chance_1}" } },
		{ "{paralysis_chance_2:w}",             "dc.w",    { "{paralysis_chance_2}" } },
	}, {  } };
	return shape;
}

// ProcessPlayerDamage's _dmgRecoil tail (code/gamelogic/combat.asm; under the global label ParalysisClearChance,
// which shape.routine names for the disassembly's lookup)
const CodeShape::Shape& PlayerHitShape()
{
	static const CodeShape::Shape shape{ "ParalysisClearChance", "code/gamelogic/combat.asm", L::PLAYER_HIT_CODE, {
		{ "13fc {hurt_timer_start:b} 00ff 1142","move.b",  { "#{hurt_timer_start}", "(g_PlayerHurtTimer).l" } },
		{ "08f9 0005 00ff 542c",                "bset",    { "#ACTBH_DAMAGE", "(Player_Action).l" } },
		{ "4e40",                               "trap",    { "#$00" } },
		{ "{hit_sound:w}",                      "dc.w",    { "{hit_sound}" } },
		{ "08f9 0001 00ff 540c",                "bset",    { "#IF_HURT", "(Player_InteractFlags).l" } },
		{ "4239 00ff 1143",                     "clr.b",   { "(g_PlayerPendingHit).l" } },
		{ "4e75",                               "rts",     {  } },
	}, { { "hit_sound", "SND_" } } };
	return shape;
}

// ProcessPlayerDamage's _UpdateHurtTimer (code/gamelogic/combat.asm; under the global label PlayerDeath, which
// shape.routine names for the disassembly's lookup)
const CodeShape::Shape& PlayerDeathShape()
{
	static const CodeShape::Shape shape{ "PlayerDeath", "code/gamelogic/combat.asm", L::PLAYER_DEATH_CODE, {
		{ "4239 00ff 1143",                     "clr.b",   { "(g_PlayerPendingHit).l" } },
		{ "5239 00ff 1142",                     "addq.b",  { "#1", "(g_PlayerHurtTimer).l" } },
		{ "0c39 {hurt_no_rotate:b} 00ff 1142",  "cmpi.b",  { "#{hurt_no_rotate}", "(g_PlayerHurtTimer).l" } },
		{ "660a",                               "bne.s",   { "_hurtChk10" } },
		{ "08f9 0000 00ff 540c",                "bset",    { "#IF_NO_ROTATE", "(Player_InteractFlags).l" } },
		{ "4e75",                               "rts",     {  } },
		{ "0c39 {hurt_recover:b} 00ff 1142",    "cmpi.b",  { "#{hurt_recover}", "(g_PlayerHurtTimer).l" } },
		{ "6540",                               "bcs.s",   { "_hurtDone" } },
		{ "6612",                               "bne.s",   { "_hurtChk40" } },
		{ "0239 00f8 00ff 5448",                "andi.b",  { "#($FF-RFBF_HIT_EFFECT)", "(Player_RenderFlags).l" } },
		{ "08b9 0000 00ff 540c",                "bclr",    { "#IF_NO_ROTATE", "(Player_InteractFlags).l" } },
		{ "4e75",                               "rts",     {  } },
		{ "0c39 {hurt_end:b} 00ff 1142",        "cmpi.b",  { "#{hurt_end}", "(g_PlayerHurtTimer).l" } },
		{ "660e",                               "bne.s",   { "_hurtFlicker" } },
		{ "4239 00ff 1142",                     "clr.b",   { "(g_PlayerHurtTimer).l" } },
		{ "08b9 0001 00ff 540c",                "bclr",    { "#IF_HURT", "(Player_InteractFlags).l" } },
		{ "1039 00ff 5448",                     "move.b",  { "(Player_RenderFlags).l", "d0" } },
		{ "0200 {hurt_flicker_mask:b}",         "andi.b",  { "#{hurt_flicker_mask}", "d0" } },
		{ "6608",                               "bne.s",   { "_hurtDone" } },
		{ "0879 0006 00ff 540c",                "bchg",    { "#IF_NO_DRAW", "(Player_InteractFlags).l" } },
		{ "4e75",                               "rts",     {  } },
	}, {  } };
	return shape;
}

// PlayerDeath (code/gamelogic/combat.asm)
const CodeShape::Shape& DeathSoundShape()
{
	static const CodeShape::Shape shape{ "PlayerDeath", "code/gamelogic/combat.asm", L::DEATH_SOUND_CODE, {
		{ "4e40",                               "trap",    { "#$00" } },
		{ "{death_sound:w}",                    "dc.w",    { "{death_sound}" } },
		{ "4239 00ff 1146",                     "clr.b",   { "(g_PlayerStatus).l" } },
		{ "4e75",                               "rts",     {  } },
	}, { { "death_sound", "SND_" } } };
	return shape;
}

// PlayerTakeDamage (code/gamelogic/playeranim.asm): the damage pose's AnimationIndex, facing away
// from the camera (NE, NW mirrored) and towards it (SW, SE mirrored), each at two sites
const CodeShape::Shape& DamagePoseShape()
{
	static const CodeShape::Shape shape{ "PlayerTakeDamage", "code/gamelogic/playeranim.asm", L::DAMAGE_POSE_CODE, {
		{ "6100 ????",                          "bsr.w",   { "_markFrameDirty" } },
		{ "4268 0026",                          "clr.w",   { "AnimationFrame(a0)" } },
		{ "1028 0004",                          "move.b",  { "RotationAndSize(a0)", "d0" } },
		{ "0200 00c0",                          "andi.b",  { "#DIR_MASK", "d0" } },
		{ "6716",                               "beq.s",   { "_dmgNE" } },
		{ "0c00 0080",                          "cmpi.b",  { "#DIR_SW", "d0" } },
		{ "672c",                               "beq.s",   { "_dmgSW" } },
		{ "651c",                               "bcs.s",   { "_dmgNW" } },
		{ "317c {pose_away:w} 0024",            "move.w",  { "#{pose_away}", "AnimationIndex(a0)" } },
		{ "08e8 0003 0006",                     "bset",    { "#TS_HFLIP", "TileSource(a0)" } },
		{ "4e75",                               "rts",     {  } },
		{ "317c {pose_away:w} 0024",            "move.w",  { "#{pose_away}", "AnimationIndex(a0)" } },
		{ "08a8 0003 0006",                     "bclr",    { "#TS_HFLIP", "TileSource(a0)" } },
		{ "4e75",                               "rts",     {  } },
		{ "317c {pose_towards:w} 0024",         "move.w",  { "#{pose_towards}", "AnimationIndex(a0)" } },
		{ "08e8 0003 0006",                     "bset",    { "#TS_HFLIP", "TileSource(a0)" } },
		{ "4e75",                               "rts",     {  } },
		{ "317c {pose_towards:w} 0024",         "move.w",  { "#{pose_towards}", "AnimationIndex(a0)" } },
		{ "08a8 0003 0006",                     "bclr",    { "#TS_HFLIP", "TileSource(a0)" } },
		{ "4e75",                               "rts",     {  } },
	}, {  } };
	return shape;
}

// CalculatePlayerDamageOutput (code/gamelogic/combat.asm)
const CodeShape::Shape& PlayerAttackShape()
{
	static const CodeShape::Shape shape{ "CalculatePlayerDamageOutput", "code/gamelogic/combat.asm", L::PLAYER_ATTACK_CODE, {
		{ "48a7 4300",                          "movem.w", { "d1/d6-d7", "-(sp)" } },
		{ "3200",                               "move.w",  { "d0", "d1" } },
		{ "3039 00ff 547e",                     "move.w",  { "(Player_MaxHealth).l", "d0" } },
		{ "{max_health_shift:q=E048}",          "lsr.w",   { "#{max_health_shift}", "d0" } },
		{ "9041",                               "sub.w",   { "d1", "d0" } },
		{ "6b06",                               "bmi.s",   { "_clampMin" } },
		{ "0c40 {minimum:w}",                   "cmpi.w",  { "#{minimum}", "d0" } },
		{ "6404",                               "bcc.s",   { "_rollDamage" } },
		{ "303c {minimum:w}",                   "move.w",  { "#{minimum}", "d0" } },
		{ "3200",                               "move.w",  { "d0", "d1" } },
		{ "e048",                               "lsr.w",   { "#8", "d0" } },
		{ "3c3c {spread:w}",                    "move.w",  { "#{spread}", "d6" } },
		{ "4eb9 0000 0362",                     "jsr",     { "(j_GenerateRandomNumber).l" } },
		{ "c0c7",                               "mulu.w",  { "d7", "d0" } },
		{ "d041",                               "add.w",   { "d1", "d0" } },
		{ "1239 00ff 12e5",                     "move.b",  { "(g_ChargedSword).l", "d1" } },
		{ "670e",                               "beq.s",   { "_pdmgDone" } },
		{ "4881",                               "ext.w",   { "d1" } },
		{ "d201",                               "add.b",   { "d1", "d1" } },
		{ "323b 100c",                          "move.w",  { "(ChargedSwordBoost-2)(pc,d1.w)", "d1" } },
		{ "c0c1",                               "mulu.w",  { "d1", "d0" } },
		{ "80fc 0100",                          "divu.w",  { "#$100", "d0" } },
		{ "4c9f 00c2",                          "movem.w", { "(sp)+", "d1/d6-d7" } },
	}, {  } };
	return shape;
}

// CalculateEnemyDamageOutput (code/gamelogic/combat.asm)
const CodeShape::Shape& EnemyAttackShape()
{
	static const CodeShape::Shape shape{ "CalculateEnemyDamageOutput", "code/gamelogic/combat.asm", L::ENEMY_ATTACK_CODE, {
		{ "48a7 4300",                          "movem.w", { "d1/d6-d7", "-(sp)" } },
		{ "7000",                               "moveq",   { "#0", "d0" } },
		{ "3039 00ff 543c",                     "move.w",  { "(Player_AttackStrength).l", "d0" } },
		{ "6700 001e",                          "beq.w",   { "_edmgDone" } },
		{ "3239 00ff 547c",                     "move.w",  { "(Player_Defence).l", "d1" } },
		{ "c0c1",                               "mulu.w",  { "d1", "d0" } },
		{ "e088",                               "lsr.l",   { "#8", "d0" } },
		{ "3200",                               "move.w",  { "d0", "d1" } },
		{ "e048",                               "lsr.w",   { "#8", "d0" } },
		{ "3c3c {spread:w}",                    "move.w",  { "#{spread}", "d6" } },
		{ "4eb9 0000 0362",                     "jsr",     { "(j_GenerateRandomNumber).l" } },
		{ "c0c7",                               "mulu.w",  { "d7", "d0" } },
		{ "d041",                               "add.w",   { "d1", "d0" } },
		{ "4c9f 00c2",                          "movem.w", { "(sp)+", "d1/d6-d7" } },
		{ "4e75",                               "rts",     {  } },
	}, {  } };
	return shape;
}

// UpdatePlayerStatusEffects (code/gamelogic/combat.asm)
const CodeShape::Shape& StatusUpdateShape()
{
	static const CodeShape::Shape shape{ "UpdatePlayerStatusEffects", "code/gamelogic/combat.asm", L::STATUS_UPDATE_CODE, {
		{ "0c39 {skip_anim_ctrl:b} 00ff 540a",  "cmpi.b",  { "#{skip_anim_ctrl}", "(Player_AnimCtrl).l" } },
		{ "6700 00d2",                          "beq.w",   { "_statusDone" } },
		{ "1039 00ff 1146",                     "move.b",  { "(g_PlayerStatus).l", "d0" } },
		{ "0200 0011",                          "andi.b",  { "#$11", "d0" } },
		{ "0c00 0001",                          "cmpi.b",  { "#$01", "d0" } },
		{ "665e",                               "bne.s",   { "_chkParalysis" } },
		{ "1039 00ff 542d",                     "move.b",  { "(Player_Action+1).l", "d0" } },
		{ "0200 000f",                          "andi.b",  { "#$0F", "d0" } },
		{ "6752",                               "beq.s",   { "_chkParalysis" } },
		{ "0c39 0001 00ff 1183",                "cmpi.b",  { "#$01", "(g_PlayerSpeed+1).l" } },
		{ "6748",                               "beq.s",   { "_chkParalysis" } },
		{ "1039 00ff 1148",                     "move.b",  { "(g_PoisonStepCounter).l", "d0" } },
		{ "5239 00ff 1148",                     "addq.b",  { "#1", "(g_PoisonStepCounter).l" } },
		{ "0200 {poison_step_mask:b}",          "andi.b",  { "#{poison_step_mask}", "d0" } },
		{ "6636",                               "bne.s",   { "_chkParalysis" } },
		{ "303c {poison_damage:w}",             "move.w",  { "#{poison_damage}", "d0" } },
		{ "4bf9 00ff 5400",                     "lea",     { "(Player_X).l", "a5" } },
		{ "6100 11de",                          "bsr.w",   { "RemoveHealth" } },
		{ "4a79 00ff 543e",                     "tst.w",   { "(Player_CurrentHealth).l" } },
		{ "6700 fe8e",                          "beq.w",   { "PlayerDeath" } },
		{ "41f9 00ff 0ed0",                     "lea",     { "(g_Pal0Active).l", "a0" } },
		{ "7e0f",                               "moveq",   { "#15", "d7" } },
		{ "30fc {poison_flash_colour:w}",       "move.w",  { "#{poison_flash_colour}", "(a0)+" } },
		{ "51cf fffa",                          "dbf",     { "d7", "_whiteFlashLoop" } },
		{ "4eb9 0000 0248",                     "jsr",     { "(j_QueueFullPaletteDMA).l" } },
		{ "5339 00ff 1149",                     "subq.b",  { "#1", "(g_PoisonHitsLeft).l" } },
		{ "6764",                               "beq.s",   { "_poisonWornOff" } },
		{ "0839 0002 00ff 1146",                "btst",    { "#STATUS_PARALYSIS", "(g_PlayerStatus).l" } },
		{ "6710",                               "beq.s",   { "_chkHealBoots" } },
		{ "5379 00ff 12e2",                     "subq.w",  { "#1", "(g_ParalysisTimer).l" } },
		{ "6608",                               "bne.s",   { "_chkHealBoots" } },
		{ "103c 0002",                          "move.b",  { "#STATUS_PARALYSIS", "d0" } },
		{ "6100 1130",                          "bsr.w",   { "ClearPlayerStatus" } },
		{ "0c39 {healing_boots_item:b} 00ff 1150","cmpi.b",  { "#{healing_boots_item}", "(g_EquippedBoots).l" } },
		{ "663e",                               "bne.s",   { "_statusDone" } },
		{ "1039 00ff 1146",                     "move.b",  { "(g_PlayerStatus).l", "d0" } },
		{ "0200 0010",                          "andi.b",  { "#$10", "d0" } },
		{ "6632",                               "bne.s",   { "_statusDone" } },
		{ "1039 00ff 542d",                     "move.b",  { "(Player_Action+1).l", "d0" } },
		{ "0200 000f",                          "andi.b",  { "#$0F", "d0" } },
		{ "6726",                               "beq.s",   { "_statusDone" } },
		{ "0c39 0001 00ff 1183",                "cmpi.b",  { "#$01", "(g_PlayerSpeed+1).l" } },
		{ "671c",                               "beq.s",   { "_statusDone" } },
		{ "1039 00ff 1158",                     "move.b",  { "(g_StepCounter).l", "d0" } },
		{ "5239 00ff 1158",                     "addq.b",  { "#1", "(g_StepCounter).l" } },
		{ "660e",                               "bne.s",   { "_statusDone" } },
		{ "303c {healing_boots_health:w}",      "move.w",  { "#{healing_boots_health}", "d0" } },
		{ "4bf9 00ff 5400",                     "lea",     { "(Player_X).l", "a5" } },
		{ "6100 1132",                          "bsr.w",   { "AddHealth" } },
		{ "4e75",                               "rts",     {  } },
		{ "4200",                               "clr.b",   { "d0" } },
		{ "6100 10e0",                          "bsr.w",   { "ClearPlayerStatus" } },
		{ "6094",                               "bra.s",   { "_chkParalysis" } },
	}, { { "healing_boots_item", "ITM_" } } };
	return shape;
}

// AddStatusEffect (code/gamelogic/playerstats.asm)
const CodeShape::Shape& StatusAddShape()
{
	static const CodeShape::Shape shape{ "AddStatusEffect", "code/gamelogic/playerstats.asm", L::STATUS_ADD_CODE, {
		{ "4a00",                               "tst.b",   { "d0" } },
		{ "6706",                               "beq.s",   { "_chkMarsStone" } },
		{ "0c00 0002",                          "cmpi.b",  { "#STATUS_PARALYSIS", "d0" } },
		{ "660c",                               "bne.s",   { "_chkMoonStone" } },
		{ "0c39 {paralysis_ward_item:b} 00ff 1151","cmpi.b",  { "#{paralysis_ward_item}", "(g_EquippedRing).l" } },
		{ "6722",                               "beq.s",   { "_blocked" } },
		{ "600a",                               "bra.s",   { "_applyStatus" } },
		{ "0c39 {ailment_ward_item:b} 00ff 1151","cmpi.b",  { "#{ailment_ward_item}", "(g_EquippedRing).l" } },
		{ "6716",                               "beq.s",   { "_blocked" } },
		{ "4e40",                               "trap",    { "#$00" } },
		{ "{sound:w}",                          "dc.w",    { "{sound}" } },
		{ "01f9 00ff 1146",                     "bset",    { "d0", "(g_PlayerStatus).l" } },
		{ "0c00 0001",                          "cmpi.b",  { "#$01", "d0" } },
		{ "6508",                               "bcs.s",   { "_initPoison" } },
		{ "0c00 0002",                          "cmpi.b",  { "#STATUS_PARALYSIS", "d0" } },
		{ "6712",                               "beq.s",   { "_initParalysis" } },
		{ "4e75",                               "rts",     {  } },
		{ "4239 00ff 1148",                     "clr.b",   { "(g_PoisonStepCounter).l" } },
		{ "13fc {poison_hits:b} 00ff 1149",     "move.b",  { "#{poison_hits}", "(g_PoisonHitsLeft).l" } },
		{ "4e75",                               "rts",     {  } },
		{ "33fc {paralysis_time:w} 00ff 12e2",  "move.w",  { "#{paralysis_time}", "(g_ParalysisTimer).l" } },
		{ "4239 00ff 114a",                     "clr.b",   { "(g_ParalysisCheckCount).l" } },
		{ "4e75",                               "rts",     {  } },
	}, { { "paralysis_ward_item", "ITM_" }, { "ailment_ward_item", "ITM_" }, { "sound", "SND_" } } };
	return shape;
}

// BuildVdpSpriteEntry's _chkStatusIcon: the player's status icon piece (code/gamelogic/spriterender.asm)
const CodeShape::Shape& StatusIconShape()
{
	static const CodeShape::Shape shape{ "BuildVdpSpriteEntry", "code/gamelogic/spriterender.asm", L::STATUS_ICON_CODE, {
		{ "b3fc 00ff 5400",                     "cmpa.l",  { "#Player_X", "a1" } },
		{ "6640",                               "bne.s",   { "_chkHitOverlay" } },
		{ "1239 00ff 1146",                     "move.b",  { "(g_PlayerStatus).l", "d1" } },
		{ "0201 000f",                          "andi.b",  { "#$0F", "d1" } },
		{ "6734",                               "beq.s",   { "_chkHitOverlay" } },
		{ "48e7 8070",                          "movem.l", { "d0/a1-a3", "-(sp)" } },
		{ "4eb9 0001 0354",                     "jsr",     { "(j_LoadStatusGfx).l" } },
		{ "4cdf 0e01",                          "movem.l", { "(sp)+", "d0/a1-a3" } },
		{ "3229 0010",                          "move.w",  { "ScreenY(a1)", "d1" } },
		{ "0441 {icon_up:w}",                   "subi.w",  { "#{icon_up}", "d1" } },
		{ "34c1",                               "move.w",  { "d1", "(a2)+" } },
		{ "323c 0f00",                          "move.w",  { "#$F00", "d1" } },
		{ "0252 00ff",                          "andi.w",  { "#$00FF", "(a2)" } },
		{ "835a",                               "or.w",    { "d1", "(a2)+" } },
		{ "323c 4514",                          "move.w",  { "#$4514", "d1" } },
		{ "8240",                               "or.w",    { "d0", "d1" } },
		{ "34c1",                               "move.w",  { "d1", "(a2)+" } },
		{ "3229 000e",                          "move.w",  { "ScreenX(a1)", "d1" } },
		{ "0441 {icon_left:w}",                 "subi.w",  { "#{icon_left}", "d1" } },
		{ "34c1",                               "move.w",  { "d1", "(a2)+" } },
	}, {  } };
	return shape;
}

// LoadStatusGfx (code/graphics/statusanim.asm)
const CodeShape::Shape& StatusGfxShape()
{
	static const CodeShape::Shape shape{ "LoadStatusGfx", "code/graphics/statusanim.asm", L::STATUS_GFX_CODE, {
		{ "1039 00ff 1147",                     "move.b",  { "(g_StatusAnimCounter).l", "d0" } },
		{ "5239 00ff 1147",                     "addq.b",  { "#1", "(g_StatusAnimCounter).l" } },
		{ "0200 {period_mask:b}",               "andi.b",  { "#{period_mask}", "d0" } },
		{ "665c",                               "bne.s",   { "_done" } },
		{ "103c {curse_frame_mask:b}",          "move.b",  { "#{curse_frame_mask}", "d0" } },
		{ "41fa 0088",                          "lea",     { "CurseAnim(pc)", "a0" } },
		{ "0801 0003",                          "btst",    { "#STATUS_CURSE", "d1" } },
		{ "661c",                               "bne.s",   { "_pickFrame" } },
		{ "103c {frame_mask:b}",                "move.b",  { "#{frame_mask}", "d0" } },
		{ "41fa 006a",                          "lea",     { "ParalysisAnim(pc)", "a0" } },
		{ "0801 0002",                          "btst",    { "#STATUS_PARALYSIS", "d1" } },
		{ "660e",                               "bne.s",   { "_pickFrame" } },
		{ "41fa 0050",                          "lea",     { "ConfusionAnim(pc)", "a0" } },
		{ "0801 0001",                          "btst",    { "#STATUS_CONFUSION", "d1" } },
		{ "6604",                               "bne.s",   { "_pickFrame" } },
		{ "41fa 0036",                          "lea",     { "PoisonAnim(pc)", "a0" } },
		{ "7200",                               "moveq",   { "#0", "d1" } },
		{ "1239 00ff 1147",                     "move.b",  { "(g_StatusAnimCounter).l", "d1" } },
		{ "c200",                               "and.b",   { "d0", "d1" } },
		{ "e209",                               "lsr.b",   { "#1", "d1" } },
		{ "d1c1",                               "adda.l",  { "d1", "a0" } },
		{ "2050",                               "movea.l", { "(a0)", "a0" } },
		{ "43f9 00ff 2c00",                     "lea",     { "(g_Buffer).l", "a1" } },
		{ "45f9 0000 a280",                     "lea",     { "($A280).l", "a2" } },
		{ "0c39 0018 00ff 0fc5",                "cmpi.b",  { "#$18", "(g_VDPReg10_HIntLine+1).l" } },
		{ "6706",                               "beq.s",   { "_loadNow" } },
		{ "4ef9 0000 02f6",                     "jmp",     { "(j_DecompressAndQueueGfxCopy).l" } },
		{ "4eb9 0000 02f0",                     "jsr",     { "(j_LoadCompressedGfx).l" } },
		{ "4e75",                               "rts",     {  } },
	}, {  } };
	return shape;
}

// HandleDirectionalControl, its 32 bra.w and _noMove's rts after them (code/gamelogic/playermovement.asm): the
// confused half's targets are read against the normal half's (ConfusionFromTargets)
const CodeShape::Shape& DirectionalControlShape()
{
	static const CodeShape::Shape shape{ "HandleDirectionalControl", "code/gamelogic/playermovement.asm", L::DIRECTIONAL_CONTROL_CODE, {
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "4e75",                               "rts",     {  } },
	}, {  } };
	return shape;
}

// FindFreeSpriteSlot (code/sprites/spritebehaviours.asm)
const CodeShape::Shape& FreeSlotShape()
{
	static const CodeShape::Shape shape{ "FindFreeSpriteSlot", "code/sprites/spritebehaviours.asm", L::FREE_SLOT_CODE, {
		{ "43f9 00ff 5480",                     "lea",     { "(Sprite1_X).l", "a1" } },
		{ "3e3c {last_slot:w}",                 "move.w",  { "#{last_slot}", "d7" } },
		{ "3011",                               "move.w",  { "(a1)", "d0" } },
		{ "6b1c",                               "bmi.s",   { "_ffsFound" } },
		{ "0c40 7f7f",                          "cmpi.w",  { "#$7F7F", "d0" } },
		{ "6608",                               "bne.s",   { "_ffsNext" } },
		{ "0829 0000 0008",                     "btst",    { "#SF_HIDDEN", "StateFlags(a1)" } },
		{ "660e",                               "bne.s",   { "_ffsFound" } },
		{ "43e9 0080",                          "lea",     { "SPRITE_SIZE(a1)", "a1" } },
		{ "51cf ffe8",                          "dbf",     { "d7", "_ffsLoop" } },
		{ "003c 0001",                          "ori",     { "#$01", "ccr" } },
		{ "4e75",                               "rts",     {  } },
		{ "4a00",                               "tst.b",   { "d0" } },
		{ "4e75",                               "rts",     {  } },
	}, {  } };
	return shape;
}

// SpawnSmallProjectile (code/gamelogic/ai/projectilespawn.asm), whole, with _projectileGraphics
// after it: a projectile one cell ahead of the caster, its Z the caster's plus projectile_z, its
// TileSource, behaviour script and Speed, and its type (the table's, by d0 - 1). The ahead steps,
// the slot search and InitSpawnedSprite are structure.
const CodeShape::Shape& ProjectileSpawnShape()
{
	static const CodeShape::Shape shape{ "SpawnSmallProjectile", "code/gamelogic/ai/projectilespawn.asm", L::PROJECTILE_SPAWN_CODE, {
		{ "48a7 c000",                          "movem.w", { "d0-d1", "-(sp)" } },
		{ "4eb9 0001 03b2",                     "jsr",     { "(j_FindFreeSpriteSlot).l" } },
		{ "6500 007c",                          "bcs.w",   { "_noFreeSlot" } },
		{ "3015",                               "move.w",  { "X(a5)", "d0" } },
		{ "122d 0004",                          "move.b",  { "RotationAndSize(a5)", "d1" } },
		{ "0201 00c0",                          "andi.b",  { "#DIR_MASK", "d1" } },
		{ "670e",                               "beq.s",   { "_aheadNE" } },
		{ "0c01 0080",                          "cmpi.b",  { "#DIR_SW", "d1" } },
		{ "650c",                               "bcs.s",   { "_aheadSE" } },
		{ "6710",                               "beq.s",   { "_aheadSW" } },
		{ "0440 0100",                          "subi.w",  { "#$100", "d0" } },
		{ "600c",                               "bra.s",   { "_setPos" } },
		{ "5300",                               "subq.b",  { "#1", "d0" } },
		{ "6008",                               "bra.s",   { "_setPos" } },
		{ "0640 0100",                          "addi.w",  { "#$100", "d0" } },
		{ "6002",                               "bra.s",   { "_setPos" } },
		{ "5200",                               "addq.b",  { "#1", "d0" } },
		{ "3280",                               "move.w",  { "d0", "(a1)" } },
		{ "1341 0004",                          "move.b",  { "d1", "RotationAndSize(a1)" } },
		{ "4c9f 0003",                          "movem.w", { "(sp)+", "d0-d1" } },
		{ "4880",                               "ext.w",   { "d0" } },
		{ "143b 004f",                          "move.b",  { "_projectileGraphics-1(pc,d0.w)", "d2" } },
		{ "3341 003c",                          "move.w",  { "d1", "AttackStrength(a1)" } },
		{ "362d 0012",                          "move.w",  { "Z(a5)", "d3" } },
		{ "0643 {projectile_z:w}",              "addi.w",  { "#{projectile_z}", "d3" } },
		{ "3343 0012",                          "move.w",  { "d3", "Z(a1)" } },
		{ "336d 0002 0002",                     "move.w",  { "SubX(a5)", "SubX(a1)" } },
		{ "337c {projectile_tiles:w} 0006",     "move.w",  { "#{projectile_tiles}", "TileSource(a1)" } },
		{ "337c {projectile_behaviour:w} 0034", "move.w",  { "#{projectile_behaviour}", "BehaviourLUTIndex(a1)" } },
		{ "137c {projectile_speed:b} 0009",     "move.b",  { "#{projectile_speed}", "Speed(a1)" } },
		{ "4eb9 0001 03b8",                     "jsr",     { "(j_InitSpawnedSprite).l" } },
		{ "08e9 0000 0038",                     "bset",    { "#CF_INVINCIBLE", "CombatFlags(a1)" } },
		{ "08e9 0007 000c",                     "bset",    { "#IF_HOSTILE", "InteractFlags(a1)" } },
		{ "08e9 0007 004c",                     "bset",    { "#IF_HOSTILE", "InitInteractFlags(a1)" } },
		{ "4a00",                               "tst.b",   { "d0" } },
		{ "4e75",                               "rts",     {  } },
		{ "4c9f 0003",                          "movem.w", { "(sp)+", "d0-d1" } },
		{ "003c 0001",                          "ori",     { "#$01", "ccr" } },
		{ "4e75",                               "rts",     {  } },
		{ "{projectile_type_1:c}",              "dc.b",    { "{projectile_type_1}" } },
		{ "{projectile_type_2:c}",              "dc.b",    { "{projectile_type_2}" } },
		{ "{projectile_type_3:c}",              "dc.b",    { "{projectile_type_3}" } },
		{ "ff",                                 "dc.b",    { "$FF" } },
	}, {  } };
	return shape;
}

// TeleportBesidePlayer (code/gamelogic/ai/enemyteleport.asm), whole: the cells to the player's side
// (random(spread) + near, then random(2)s for the side and the axis), and where a refused place
// leaves Z and HitBoxZEnd. The player's fields, the hitbox and the validation are structure.
const CodeShape::Shape& TeleportBesideShape()
{
	static const CodeShape::Shape shape{ "TeleportBesidePlayer", "code/gamelogic/ai/enemyteleport.asm", L::TELEPORT_BESIDE_CODE, {
		{ "48a7 4000",                          "movem.w", { "d1", "-(sp)" } },
		{ "3c3c {spread:w}",                    "move.w",  { "#{spread}", "d6" } },
		{ "4eb9 0000 0362",                     "jsr",     { "(j_GenerateRandomNumber).l" } },
		{ "0607 {near:b}",                      "addi.b",  { "#{near}", "d7" } },
		{ "3a07",                               "move.w",  { "d7", "d5" } },
		{ "3c3c {side_odds:w}",                 "move.w",  { "#{side_odds}", "d6" } },
		{ "4eb9 0000 0362",                     "jsr",     { "(j_GenerateRandomNumber).l" } },
		{ "4a07",                               "tst.b",   { "d7" } },
		{ "6702",                               "beq.s",   { "_offsetPicked" } },
		{ "4405",                               "neg.b",   { "d5" } },
		{ "3c3c {axis_odds:w}",                 "move.w",  { "#{axis_odds}", "d6" } },
		{ "4eb9 0000 0362",                     "jsr",     { "(j_GenerateRandomNumber).l" } },
		{ "4a07",                               "tst.b",   { "d7" } },
		{ "6712",                               "beq.s",   { "_alongY" } },
		{ "da39 00ff 5400",                     "add.b",   { "(Player_X).l", "d5" } },
		{ "1a85",                               "move.b",  { "d5", "X(a5)" } },
		{ "1b79 00ff 5401 0001",                "move.b",  { "(Player_Y).l", "Y(a5)" } },
		{ "6010",                               "bra.s",   { "_place" } },
		{ "da39 00ff 5401",                     "add.b",   { "(Player_Y).l", "d5" } },
		{ "1b45 0001",                          "move.b",  { "d5", "Y(a5)" } },
		{ "1ab9 00ff 5400",                     "move.b",  { "(Player_X).l", "X(a5)" } },
		{ "224d",                               "movea.l", { "a5", "a1" } },
		{ "4eb9 001a 8ae6",                     "jsr",     { "(j_j_CalcSpriteHitbox).l" } },
		{ "3039 00ff 5412",                     "move.w",  { "(Player_Z).l", "d0" } },
		{ "3b40 0012",                          "move.w",  { "d0", "Z(a5)" } },
		{ "4c9f 0002",                          "movem.w", { "(sp)+", "d1" } },
		{ "d041",                               "add.w",   { "d1", "d0" } },
		{ "3b40 0054",                          "move.w",  { "d0", "HitBoxZEnd(a5)" } },
		{ "224d",                               "movea.l", { "a5", "a1" } },
		{ "4eb9 0000 03bc",                     "jsr",     { "(j_ValidateSpritePosition).l" } },
		{ "6410",                               "bcc.s",   { "_teleportOk" } },
		{ "3b7c {fail_z:w} 0012",               "move.w",  { "#{fail_z}", "Z(a5)" } },
		{ "3b7c {fail_z_end:w} 0054",           "move.w",  { "#{fail_z_end}", "HitBoxZEnd(a5)" } },
		// (then the global label TeleportFail, which Nole's try branches to: its tst.b d0; rts and
		// _teleportOk's ori #$01,ccr; rts aren't TeleportBesidePlayer's lines in the disassembly)
	}, {  } };
	return shape;
}

// ApplyContactDamage (code/sprites/spritebehaviours.asm), whole: a hostile mover touching the
// player queues its hit, and one of the burn types also sets the player's RenderFlags bit
// burn_bit (the burn overlay); a pass type touching another passes through it. The pending hit's
// code, the hurt timer's test and the passive half are structure.
const CodeShape::Shape& ContactDamageShape()
{
	static const CodeShape::Shape shape{ "ApplyContactDamage", "code/sprites/spritebehaviours.asm", L::CONTACT_DAMAGE_CODE, {
		{ "4a2d 000c",                          "tst.b",   { "InteractFlags(a5)" } },
		{ "6a62",                               "bpl.s",   { "_cdPassive" } },
		{ "b1fc 00ff 5400",                     "cmpa.l",  { "#Player_X", "a0" } },
		{ "6648",                               "bne.s",   { "_cdOther" } },
		{ "4a39 00ff 1142",                     "tst.b",   { "(g_PlayerHurtTimer).l" } },
		{ "6638",                               "bne.s",   { "_cdSolid" } },
		{ "1e2d 0004",                          "move.b",  { "RotationAndSize(a5)", "d7" } },
		{ "ec0f",                               "lsr.b",   { "#6", "d7" } },
		{ "0007 0040",                          "ori.b",   { "#$40", "d7" } },
		{ "13c7 00ff 1143",                     "move.b",  { "d7", "(g_PlayerPendingHit).l" } },
		{ "33ed 003c 00ff 543c",                "move.w",  { "AttackStrength(a5)", "(Player_AttackStrength).l" } },
		{ "0c2d {burn_type_1:b} 003b",          "cmpi.b",  { "#{burn_type_1}", "SpriteType(a5)" } },
		{ "6710",                               "beq.s",   { "_cdFireball" } },
		{ "0c2d {burn_type_2:b} 003b",          "cmpi.b",  { "#{burn_type_2}", "SpriteType(a5)" } },
		{ "6708",                               "beq.s",   { "_cdFireball" } },
		{ "0c2d {burn_type_3:b} 003b",          "cmpi.b",  { "#{burn_type_3}", "SpriteType(a5)" } },
		{ "6608",                               "bne.s",   { "_cdSolid" } },
		{ "08f9 {burn_bit:b} 00ff 5448",        "bset",    { "#{burn_bit}", "(Player_RenderFlags).l" } },
		{ "1e3c 00ff",                          "move.b",  { "#$FF", "d7" } },
		{ "4a00",                               "tst.b",   { "d0" } },
		{ "4e75",                               "rts",     {  } },
		{ "0c2d {pass_type:b} 003b",            "cmpi.b",  { "#{pass_type}", "SpriteType(a5)" } },
		{ "66f0",                               "bne.s",   { "_cdSolid" } },
		{ "0c28 {pass_type:b} 003b",            "cmpi.b",  { "#{pass_type}", "SpriteType(a0)" } },
		{ "66e8",                               "bne.s",   { "_cdSolid" } },
		{ "6010",                               "bra.s",   { "_cdPass" } },
		{ "b1fc 00ff 5400",                     "cmpa.l",  { "#Player_X", "a0" } },
		{ "66de",                               "bne.s",   { "_cdSolid" } },
		{ "0c2d 005c 002b",                     "cmpi.b",  { "#BHV_MOVE_TO_TARGET_POSITION", "BehavCmd(a5)" } },
		{ "66d6",                               "bne.s",   { "_cdSolid" } },
		{ "003c 0001",                          "ori",     { "#$01", "ccr" } },
		{ "4e75",                               "rts",     {  } },
	}, {  } };
	return shape;
}

// (CB12B) CheckZMoveCollision (code/sprites/spritebehaviours.asm), whole: a sprite moving up or down
// that meets another is stopped (a hostile one on the player hits them from above, $80), but a
// sprite of the type meeting another of it passes (Gola's fireballs). The crush's code and the
// player's struct are structure.
const CodeShape::Shape& ZMoveCollisionShape()
{
	static const CodeShape::Shape shape{ "CheckZMoveCollision", "code/sprites/spritebehaviours.asm", L::Z_MOVE_COLLISION_CODE, {
		{ "200d",                               "move.l",  { "a5", "d0" } },
		{ "0480 00ff 5400",                     "subi.l",  { "#Player_X", "d0" } },
		{ "4eb9 ???? ????",                     "jsr",     { "(j_CollisionDetect).l" } },
		{ "6434",                               "bcc.s",   { "_zcClear" } },
		{ "4a2d 000c",                          "tst.b",   { "InteractFlags(a5)" } },
		{ "6a18",                               "bpl.s",   { "_zcBlocked" } },
		{ "b1fc 00ff 5400",                     "cmpa.l",  { "#Player_X", "a0" } },
		{ "6616",                               "bne.s",   { "_zcFireball" } },
		{ "13fc 0080 00ff 1143",                "move.b",  { "#$80", "(g_PlayerPendingHit).l" } },
		{ "33ed 003c 00ff 543c",                "move.w",  { "AttackStrength(a5)", "(Player_AttackStrength).l" } },
		{ "003c 0001",                          "ori",     { "#$01", "ccr" } },
		{ "4e75",                               "rts",     {  } },
		{ "0c2d {z_pass_type:b} 003b",          "cmpi.b",  { "#{z_pass_type}", "SpriteType(a5)" } },
		{ "66f2",                               "bne.s",   { "_zcBlocked" } },
		{ "0c28 {z_pass_type:b} 003b",          "cmpi.b",  { "#{z_pass_type}", "SpriteType(a0)" } },
		{ "66ea",                               "bne.s",   { "_zcBlocked" } },
		{ "4a00",                               "tst.b",   { "d0" } },
		{ "4e75",                               "rts",     {  } },
	}, {  } };
	return shape;
}

// LoadMagicSwordEffect (code/inventory/inventorymenu.asm), whole: the sword items whose hit
// effect tiles it loads (MagicSwordGfx, ThunderSwordGfx; any other item IceSwordGfx), into a2's
// VRAM: the swords' burn and the casters' flames ($9880). The graphics and the copy are structure.
const CodeShape::Shape& SwordEffectShape()
{
	static const CodeShape::Shape shape{ "LoadMagicSwordEffect", "code/inventory/inventorymenu.asm", L::SWORD_EFFECT_CODE, {
		{ "41fa ????",                          "lea",     { "MagicSwordGfx(pc)", "a0" } },
		{ "0c00 {magic_item:b}",                "cmpi.b",  { "#{magic_item}", "d0" } },
		{ "670e",                               "beq.s",   { "_lseLoad" } },
		{ "41fa ????",                          "lea",     { "ThunderSwordGfx(pc)", "a0" } },
		{ "0c00 {thunder_item:b}",              "cmpi.b",  { "#{thunder_item}", "d0" } },
		{ "6704",                               "beq.s",   { "_lseLoad" } },
		{ "41fa ????",                          "lea",     { "IceSwordGfx(pc)", "a0" } },
		{ "43f9 00ff 2c00",                     "lea",     { "(g_Buffer).l", "a1" } },
		{ "6000 ????",                          "bra.w",   { "DecompressAndQueueGfxCopy" } },
	}, {  } };
	return shape;
}

// UpdateControllerInputs, ReadControllerInput and ReadControllerReg (code/system/systemutil.asm),
// whole: checked, no operands. Each live controller read (ProcessControlScript's _liveInput) adds
// d6 into g_RNG three times (add.w), the reads writing only its low byte (move.b, lsl.b, andi.b,
// or.b, not.b, neg.b), with d6 saved and restored around them (movem.l): so each read adds the
// caller's d6 high byte three times over, $300 * H, besides the pads' raw bytes. Masks, port
// addresses and the RNG's are structure.
const CodeShape::Shape& ControllerUpdateShape()
{
	static const CodeShape::Shape shape{ "UpdateControllerInputs", "code/system/systemutil.asm", L::CONTROLLER_UPDATE_CODE, {
		{ "48e7 0706",                          "movem.l", { "d5-d7/a5-a6", "-(sp)" } },
		{ "40c5",                               "move",    { "sr", "d5" } },
		{ "6100 ????",                          "bsr.w",   { "DisableInterrupts" } },
		{ "33fc 0100 00a1 1100",                "move.w",  { "#$0100", "(Z80_BUSREQ_REG0).l" } },
		{ "0839 0000 00a1 1100",                "btst",    { "#0", "(Z80_BUSREQ_REG0).l" } },
		{ "66f6",                               "bne.s",   { "_ctrlBusLoop" } },
		{ "6110",                               "bsr.s",   { "ReadControllerInput" } },
		{ "33fc 0000 00a1 1100",                "move.w",  { "#$0000", "(Z80_BUSREQ_REG0).l" } },
		{ "46c5",                               "move",    { "d5", "sr" } },
		{ "4cdf 60e0",                          "movem.l", { "(sp)+", "d5-d7/a5-a6" } },
		{ "4e75",                               "rts",     {  } },
	}, {  } };
	return shape;
}

const CodeShape::Shape& ControllerReadShape()
{
	static const CodeShape::Shape shape{ "ReadControllerInput", "code/system/systemutil.asm", L::CONTROLLER_READ_CODE, {
		{ "4bf9 00ff 0f8e",                     "lea",     { "(g_Controller1State).l", "a5" } },
		{ "4df9 00a1 0003",                     "lea",     { "(SEGA_CTRL1_DATA_REG).l", "a6" } },
		{ "610a",                               "bsr.s",   { "ReadControllerReg" } },
		{ "4406",                               "neg.b",   { "d6" } },
		{ "dd79 00ff 0faa",                     "add.w",   { "d6", "(g_RNG).l" } },
		{ "544e",                               "addq.w",  { "#2", "a6" } },
	}, {  } };
	return shape;
}

const CodeShape::Shape& ControllerRegShape()
{
	static const CodeShape::Shape shape{ "ReadControllerReg", "code/system/systemutil.asm", L::CONTROLLER_REG_CODE, {
		{ "1cbc 0000",                          "move.b",  { "#$00", "(a6)" } },
		{ "4e71",                               "nop",     {  } },
		{ "4e71",                               "nop",     {  } },
		{ "1c16",                               "move.b",  { "(a6)", "d6" } },
		{ "e50e",                               "lsl.b",   { "#2", "d6" } },
		{ "0206 00c0",                          "andi.b",  { "#$C0", "d6" } },
		{ "1cbc 0040",                          "move.b",  { "#$40", "(a6)" } },
		{ "4e71",                               "nop",     {  } },
		{ "4e71",                               "nop",     {  } },
		{ "1e16",                               "move.b",  { "(a6)", "d7" } },
		{ "0207 003f",                          "andi.b",  { "#$3F", "d7" } },
		{ "8c07",                               "or.b",    { "d7", "d6" } },
		{ "dd79 00ff 0faa",                     "add.w",   { "d6", "(g_RNG).l" } },
		{ "4606",                               "not.b",   { "d6" } },
		{ "1ac6",                               "move.b",  { "d6", "(a5)+" } },
		{ "4e75",                               "rts",     {  } },
	}, {  } };
	return shape;
}

// The controller reads' shapes, checked as the rules are read
const std::vector<const CodeShape::Shape*>& ControllerCheckShapes()
{
	static const std::vector<const CodeShape::Shape*> shapes = { &ControllerUpdateShape(), &ControllerReadShape(), &ControllerRegShape() };
	return shapes;
}

// ProjectAllSprites (code/gamelogic/spriterender.asm), whose d6 the next frame's controller read
// adds into g_RNG (the routines between leave it alone): d6_start as slot 1 is projected, d6_step
// more for each slot projected; the slots up to the first whose X byte has bit 7 set (the table's
// end), last_slot + 1 at most (dbf)
const CodeShape::Shape& ProjectSpritesShape()
{
	static const CodeShape::Shape shape{ "ProjectAllSprites", "code/gamelogic/spriterender.asm", L::PROJECT_SPRITES_CODE, {
		{ "45f9 00ff 11de",                     "lea",     { "(g_SpriteDrawList).l", "a2" } },
		{ "4df9 00ff 5400",                     "lea",     { "(Player_X).l", "a6" } },
		{ "4246",                               "clr.w",   { "d6" } },
		{ "3a7c 0000",                          "movea.w", { "#$0", "a5" } },
		{ "383c 0100",                          "move.w",  { "#$100", "d4" } },
		{ "3a3c 0200",                          "move.w",  { "#$200", "d5" } },
		{ "6100 ????",                          "bsr.w",   { "ProjectSpriteToScreen" } },
		{ "3639 00ff 1180",                     "move.w",  { "(g_VScrollParity).l", "d3" } },
		{ "0a43 0001",                          "eori.w",  { "#$0001", "d3" } },
		{ "3a43",                               "movea.w", { "d3", "a5" } },
		{ "4df9 00ff 5480",                     "lea",     { "(Sprite1_X).l", "a6" } },
		{ "3c3c {d6_start:w}",                  "move.w",  { "#{d6_start}", "d6" } },
		{ "7e {last_slot:c}",                   "moveq",   { "#{last_slot}", "d7" } },
		{ "4a16",                               "tst.b",   { "(a6)" } },
		{ "6b16",                               "bmi.s",   { "_projDone" } },
		{ "2d6e 000e 004e",                     "move.l",  { "ScreenX(a6)", "PrevScreenX(a6)" } },
		{ "6100 ????",                          "bsr.w",   { "ProjectSpriteToScreen" } },
		{ "0646 {d6_step:w}",                   "addi.w",  { "#{d6_step}", "d6" } },
		{ "4dee 0080",                          "lea",     { "SPRITE_SIZE(a6)", "a6" } },
		{ "51cf ffe8",                          "dbf",     { "d7", "_projLoop" } },
		{ "4e75",                               "rts",     {  } },
	}, {  } };
	return shape;
}

// GameOver (code/system/startup.asm)
const CodeShape::Shape& GameOverShape()
{
	static const CodeShape::Shape shape{ "GameOver", "code/system/startup.asm", L::GAME_OVER_CODE, {
		{ "4ff8 0000",                          "lea",     { "(ResetSP).w", "sp" } },
		{ "4e40",                               "trap",    { "#$00" } },
		{ "{sound:w}",                          "dc.w",    { "{sound}" } },
		{ "6100 ????",                          "bsr.w",   { "FadeToBlack" } },
		{ "303c {wait:w}",                      "move.w",  { "#{wait}", "d0" } },
		{ "6100 ????",                          "bsr.w",   { "Sleep" } },
	}, { { "sound", "SND_" } } };
	return shape;
}

// HandleAttack (code/gamelogic/combat.asm)
const CodeShape::Shape& SweepShape()
{
	static const CodeShape::Shape shape{ "HandleAttack", "code/gamelogic/combat.asm", L::SWEEP_CODE, {
		{ "41f9 00ff 5400",                     "lea",     { "(Player_X).l", "a0" } },
		{ "303c 4000",                          "move.w",  { "#ACT_REFRESH", "d0" } },
		{ "c168 00ac",                          "and.w",   { "d0", "(SPRITE_SIZE+QueuedAction)(a0)" } },
		{ "c168 012c",                          "and.w",   { "d0", "(2*SPRITE_SIZE+QueuedAction)(a0)" } },
		{ "c168 01ac",                          "and.w",   { "d0", "(3*SPRITE_SIZE+QueuedAction)(a0)" } },
		{ "c168 022c",                          "and.w",   { "d0", "(4*SPRITE_SIZE+QueuedAction)(a0)" } },
		{ "c168 02ac",                          "and.w",   { "d0", "(5*SPRITE_SIZE+QueuedAction)(a0)" } },
		{ "c168 032c",                          "and.w",   { "d0", "(6*SPRITE_SIZE+QueuedAction)(a0)" } },
		{ "c168 03ac",                          "and.w",   { "d0", "(7*SPRITE_SIZE+QueuedAction)(a0)" } },
		{ "c168 042c",                          "and.w",   { "d0", "(8*SPRITE_SIZE+QueuedAction)(a0)" } },
		{ "c168 04ac",                          "and.w",   { "d0", "(9*SPRITE_SIZE+QueuedAction)(a0)" } },
		{ "c168 052c",                          "and.w",   { "d0", "(10*SPRITE_SIZE+QueuedAction)(a0)" } },
		{ "c168 05ac",                          "and.w",   { "d0", "(11*SPRITE_SIZE+QueuedAction)(a0)" } },
		{ "c168 062c",                          "and.w",   { "d0", "(12*SPRITE_SIZE+QueuedAction)(a0)" } },
		{ "c168 06ac",                          "and.w",   { "d0", "(13*SPRITE_SIZE+QueuedAction)(a0)" } },
		{ "c168 072c",                          "and.w",   { "d0", "(14*SPRITE_SIZE+QueuedAction)(a0)" } },
		{ "c168 07ac",                          "and.w",   { "d0", "(15*SPRITE_SIZE+QueuedAction)(a0)" } },
		{ "4be8 0080",                          "lea",     { "SPRITE_SIZE(a0)", "a5" } },
		{ "7e0e",                               "moveq",   { "#14", "d7" } },
		{ "08b9 0000 00ff 1157",                "bclr",    { "#0", "(g_GaiaAttackQueued).l" } },
		{ "6600 0042",                          "bne.w",   { "_GaiaStatueQuake" } },
		{ "3028 002c",                          "move.w",  { "QueuedAction(a0)", "d0" } },
		{ "0240 0700",                          "andi.w",  { "#ACT_ATTACK_MASK", "d0" } },
		{ "0c40 0200",                          "cmpi.w",  { "#ACT_ATTACK2", "d0" } },
		{ "6500 06f6",                          "bcs.w",   { "_exit" } },
		{ "43fa 0086",                          "lea",     { "_AttackBoxSideA(pc)", "a1" } },
		{ "0c40 0200",                          "cmpi.w",  { "#ACT_ATTACK2", "d0" } },
		{ "6732",                               "beq.s",   { "_CheckFullCharge" } },
		{ "43fa 008c",                          "lea",     { "_AttackBoxSideB(pc)", "a1" } },
		{ "0c40 0300",                          "cmpi.w",  { "#ACT_ATTACK3", "d0" } },
		{ "6628",                               "bne.s",   { "_CheckFullCharge" } },
		{ "43fa 007a",                          "lea",     { "_AttackBoxWide(pc)", "a1" } },
		{ "0c39 {projectile_sword:b} 00ff 12e5","cmpi.b",  { "#{projectile_sword}", "(g_ChargedSword).l" } },
		{ "661a",                               "bne.s",   { "_CheckFullCharge" } },
		{ "0c39 {release_frame:b} 00ff 113f",   "cmpi.b",  { "#{release_frame}", "(g_SwordSwingFrame).l" } },
		{ "6610",                               "bne.s",   { "_CheckFullCharge" } },
		{ "6000 04bc",                          "bra.w",   { "_SpawnChargeProjectile" } },
		{ "13fc {statue_sword:b} 00ff 12e5",    "move.b",  { "#{statue_sword}", "(g_ChargedSword).l" } },
		{ "6000 03f8",                          "bra.w",   { "_ScreenQuakeAttack" } },
		{ "43fa 0052",                          "lea",     { "_AttackBoxWide(pc)", "a1" } },
		{ "0c39 {quake_sword:b} 00ff 12e5",     "cmpi.b",  { "#{quake_sword}", "(g_ChargedSword).l" } },
		{ "660e",                               "bne.s",   { "_SweepAttackHitbox" } },
		{ "0c39 {release_frame:b} 00ff 113f",   "cmpi.b",  { "#{release_frame}", "(g_SwordSwingFrame).l" } },
		{ "6604",                               "bne.s",   { "_SweepAttackHitbox" } },
		{ "6000 03dc",                          "bra.w",   { "_ScreenQuakeAttack" } },
		{ "3228 0016",                          "move.w",  { "CentreY(a0)", "d1" } },
		{ "3401",                               "move.w",  { "d1", "d2" } },
		{ "3628 0014",                          "move.w",  { "CentreX(a0)", "d3" } },
		{ "3803",                               "move.w",  { "d3", "d4" } },
		{ "3c28 0012",                          "move.w",  { "Z(a0)", "d6" } },
		{ "4be8 0080",                          "lea",     { "SPRITE_SIZE(a0)", "a5" } },
		{ "7e0e",                               "moveq",   { "#14", "d7" } },
		{ "1a28 0004",                          "move.b",  { "RotationAndSize(a0)", "d5" } },
		{ "0205 00c0",                          "andi.b",  { "#DIR_MASK", "d5" } },
		{ "6700 00ea",                          "beq.w",   { "_SweepFacingNE" } },
		{ "0c05 0080",                          "cmpi.b",  { "#DIR_SW", "d5" } },
		{ "6700 01a4",                          "beq.w",   { "_SweepFacingSW" } },
		{ "6500 0262",                          "bcs.w",   { "_SweepFacingSE" } },
		{ "6018",                               "bra.s",   { "_SweepFacingNW" } },
		{ "{box_side_a_0:w} {box_side_a_1:w} {box_side_a_2:w} {box_side_a_3:w}","dc.w",    { "{box_side_a_0}", "{box_side_a_1}", "{box_side_a_2}", "{box_side_a_3}" } },
		{ "{box_wide_0:w} {box_wide_1:w} {box_wide_2:w} {box_wide_3:w}","dc.w",    { "{box_wide_0}", "{box_wide_1}", "{box_wide_2}", "{box_wide_3}" } },
		{ "{box_side_b_0:w} {box_side_b_1:w} {box_side_b_2:w} {box_side_b_3:w}","dc.w",    { "{box_side_b_0}", "{box_side_b_1}", "{box_side_b_2}", "{box_side_b_3}" } },
		{ "9269 0004",                          "sub.w",   { "_ATKBOX_SIDE2(a1)", "d1" } },
		{ "d469 0002",                          "add.w",   { "_ATKBOX_SIDE1(a1)", "d2" } },
		{ "d669 0006",                          "add.w",   { "_ATKBOX_NEAR(a1)", "d3" } },
		{ "9851",                               "sub.w",   { "(a1)", "d4" } },
		{ "1a15",                               "move.b",  { "(a5)", "d5" } },
		{ "6b00 00ae",                          "bmi.w",   { "_sweepDoneNW" } },
		{ "0c05 007f",                          "cmpi.b",  { "#$7F", "d5" } },
		{ "6700 009e",                          "beq.w",   { "_sweepNextNW" } },
		{ "102d 000c",                          "move.b",  { "InteractFlags(a5)", "d0" } },
		{ "0200 0082",                          "andi.b",  { "#$82", "d0" } },
		{ "0c00 0080",                          "cmpi.b",  { "#$80", "d0" } },
		{ "6600 008e",                          "bne.w",   { "_sweepNextNW" } },
		{ "b46d 001c",                          "cmp.w",   { "HitBoxYStart(a5)", "d2" } },
		{ "6500 0086",                          "bcs.w",   { "_sweepNextNW" } },
		{ "b26d 001e",                          "cmp.w",   { "HitBoxYEnd(a5)", "d1" } },
		{ "627e",                               "bhi.s",   { "_sweepNextNW" } },
		{ "b66d 0018",                          "cmp.w",   { "HitBoxXStart(a5)", "d3" } },
		{ "6578",                               "bcs.s",   { "_sweepNextNW" } },
		{ "b86d 001a",                          "cmp.w",   { "HitBoxXEnd(a5)", "d4" } },
		{ "6272",                               "bhi.s",   { "_sweepNextNW" } },
		{ "bc6d 0054",                          "cmp.w",   { "HitBoxZEnd(a5)", "d6" } },
		{ "646c",                               "bcc.s",   { "_sweepNextNW" } },
		{ "0646 {z_reach:w}",                   "addi.w",  { "#{z_reach}", "d6" } },
		{ "bc6d 0012",                          "cmp.w",   { "Z(a5)", "d6" } },
		{ "6406",                               "bcc.s",   { "_sweepHitNW" } },
		{ "0446 {z_reach:w}",                   "subi.w",  { "#{z_reach}", "d6" } },
		{ "605c",                               "bra.s",   { "_sweepNextNW" } },
		{ "082d 0000 0038",                     "btst",    { "#CF_INVINCIBLE", "CombatFlags(a5)" } },
		{ "670e",                               "beq.s",   { "_sweepDamageNW" } },
		{ "08f9 {clink_flag:f}",                "setflag", { "{clink_flag}" } },
		{ "4e40",                               "trap",    { "#$00" } },
		{ "{clink_sound:w}",                    "dc.w",    { "{clink_sound}" } },
		{ "60e4",                               "bra.s",   { "_sweepZRestoreNW" } },
		{ "302d 007c",                          "move.w",  { "Defence(a5)", "d0" } },
		{ "6100 07e2",                          "bsr.w",   { "CalculatePlayerDamageOutput" } },
		{ "916d 003e",                          "sub.w",   { "d0", "CurrentHealth(a5)" } },
		{ "6206",                               "bhi.s",   { "_sweepHitstunNW" } },
		{ "6100 038e",                          "bsr.w",   { "MarkEnemyDead" } },
		{ "6032",                               "bra.s",   { "_sweepNextNW" } },
		{ "6100 027e",                          "bsr.w",   { "StartEnemyHitstun" } },
		{ "3b7c {knockback_nw:w} 0034",         "move.w",  { "#{knockback_nw}", "BehaviourLUTIndex(a5)" } },
		{ "0c2d {ghost_graphic:b} 000b",        "cmpi.b",  { "#{ghost_graphic}", "SpriteGraphic(a5)" } },
		{ "6608",                               "bne.s",   { "_sweepChkGolaNW" } },
		{ "3b7c {ghost_behaviour:w} 0034",      "move.w",  { "#{ghost_behaviour}", "BehaviourLUTIndex(a5)" } },
		{ "600e",                               "bra.s",   { "_sweepBehavNW" } },
		{ "0c2d {gola_graphic:b} 000b",         "cmpi.b",  { "#{gola_graphic}", "SpriteGraphic(a5)" } },
		{ "6606",                               "bne.s",   { "_sweepBehavNW" } },
		{ "3b7c {gola_behaviour:w} 0034",       "move.w",  { "#{gola_behaviour}", "BehaviourLUTIndex(a5)" } },
		{ "4eb9 0009 b000",                     "jsr",     { "(j_LoadSpriteBehaviour).l" } },
		{ "4e40",                               "trap",    { "#$00" } },
		{ "{hit_sound:w}",                      "dc.w",    { "{hit_sound}" } },
		{ "4bed 0080",                          "lea",     { "SPRITE_SIZE(a5)", "a5" } },
		{ "51cf ff50",                          "dbf",     { "d7", "_sweepLoopNW" } },
		{ "4e75",                               "rts",     {  } },
		{ "d269 0006",                          "add.w",   { "_ATKBOX_NEAR(a1)", "d1" } },
		{ "9451",                               "sub.w",   { "(a1)", "d2" } },
		{ "9669 0004",                          "sub.w",   { "_ATKBOX_SIDE2(a1)", "d3" } },
		{ "d869 0002",                          "add.w",   { "_ATKBOX_SIDE1(a1)", "d4" } },
		{ "1a15",                               "move.b",  { "(a5)", "d5" } },
		{ "6b00 00ae",                          "bmi.w",   { "_sweepDoneNE" } },
		{ "0c05 007f",                          "cmpi.b",  { "#$7F", "d5" } },
		{ "6700 009e",                          "beq.w",   { "_sweepNextNE" } },
		{ "102d 000c",                          "move.b",  { "InteractFlags(a5)", "d0" } },
		{ "0200 0082",                          "andi.b",  { "#$82", "d0" } },
		{ "0c00 0080",                          "cmpi.b",  { "#$80", "d0" } },
		{ "6600 008e",                          "bne.w",   { "_sweepNextNE" } },
		{ "b46d 001e",                          "cmp.w",   { "HitBoxYEnd(a5)", "d2" } },
		{ "6200 0086",                          "bhi.w",   { "_sweepNextNE" } },
		{ "b26d 001c",                          "cmp.w",   { "HitBoxYStart(a5)", "d1" } },
		{ "657e",                               "bcs.s",   { "_sweepNextNE" } },
		{ "b66d 001a",                          "cmp.w",   { "HitBoxXEnd(a5)", "d3" } },
		{ "6278",                               "bhi.s",   { "_sweepNextNE" } },
		{ "b86d 0018",                          "cmp.w",   { "HitBoxXStart(a5)", "d4" } },
		{ "6572",                               "bcs.s",   { "_sweepNextNE" } },
		{ "bc6d 0054",                          "cmp.w",   { "HitBoxZEnd(a5)", "d6" } },
		{ "646c",                               "bcc.s",   { "_sweepNextNE" } },
		{ "0646 {z_reach:w}",                   "addi.w",  { "#{z_reach}", "d6" } },
		{ "bc6d 0012",                          "cmp.w",   { "Z(a5)", "d6" } },
		{ "6406",                               "bcc.s",   { "_sweepHitNE" } },
		{ "0446 {z_reach:w}",                   "subi.w",  { "#{z_reach}", "d6" } },
		{ "605c",                               "bra.s",   { "_sweepNextNE" } },
		{ "082d 0000 0038",                     "btst",    { "#CF_INVINCIBLE", "CombatFlags(a5)" } },
		{ "670e",                               "beq.s",   { "_sweepDamageNE" } },
		{ "08f9 {clink_flag:f}",                "setflag", { "{clink_flag}" } },
		{ "4e40",                               "trap",    { "#$00" } },
		{ "{clink_sound:w}",                    "dc.w",    { "{clink_sound}" } },
		{ "60e4",                               "bra.s",   { "_sweepZRestoreNE" } },
		{ "302d 007c",                          "move.w",  { "Defence(a5)", "d0" } },
		{ "6100 0720",                          "bsr.w",   { "CalculatePlayerDamageOutput" } },
		{ "916d 003e",                          "sub.w",   { "d0", "CurrentHealth(a5)" } },
		{ "6206",                               "bhi.s",   { "_sweepHitstunNE" } },
		{ "6100 02cc",                          "bsr.w",   { "MarkEnemyDead" } },
		{ "6032",                               "bra.s",   { "_sweepNextNE" } },
		{ "6100 01bc",                          "bsr.w",   { "StartEnemyHitstun" } },
		{ "3b7c {knockback_ne:w} 0034",         "move.w",  { "#{knockback_ne}", "BehaviourLUTIndex(a5)" } },
		{ "0c2d {ghost_graphic:b} 000b",        "cmpi.b",  { "#{ghost_graphic}", "SpriteGraphic(a5)" } },
		{ "6608",                               "bne.s",   { "_sweepChkGolaNE" } },
		{ "3b7c {ghost_behaviour:w} 0034",      "move.w",  { "#{ghost_behaviour}", "BehaviourLUTIndex(a5)" } },
		{ "600e",                               "bra.s",   { "_sweepBehavNE" } },
		{ "0c2d {gola_graphic:b} 000b",         "cmpi.b",  { "#{gola_graphic}", "SpriteGraphic(a5)" } },
		{ "6606",                               "bne.s",   { "_sweepBehavNE" } },
		{ "3b7c {gola_behaviour:w} 0034",       "move.w",  { "#{gola_behaviour}", "BehaviourLUTIndex(a5)" } },
		{ "4eb9 0009 b000",                     "jsr",     { "(j_LoadSpriteBehaviour).l" } },
		{ "4e40",                               "trap",    { "#$00" } },
		{ "{hit_sound:w}",                      "dc.w",    { "{hit_sound}" } },
		{ "4bed 0080",                          "lea",     { "SPRITE_SIZE(a5)", "a5" } },
		{ "51cf ff50",                          "dbf",     { "d7", "_sweepLoopNE" } },
		{ "4e75",                               "rts",     {  } },
		{ "9269 0006",                          "sub.w",   { "_ATKBOX_NEAR(a1)", "d1" } },
		{ "d451",                               "add.w",   { "(a1)", "d2" } },
		{ "9669 0004",                          "sub.w",   { "_ATKBOX_SIDE2(a1)", "d3" } },
		{ "d869 0002",                          "add.w",   { "_ATKBOX_SIDE1(a1)", "d4" } },
		{ "1a15",                               "move.b",  { "(a5)", "d5" } },
		{ "6b00 00ae",                          "bmi.w",   { "_sweepDoneSW" } },
		{ "0c05 007f",                          "cmpi.b",  { "#$7F", "d5" } },
		{ "6700 009e",                          "beq.w",   { "_sweepNextSW" } },
		{ "102d 000c",                          "move.b",  { "InteractFlags(a5)", "d0" } },
		{ "0200 0082",                          "andi.b",  { "#$82", "d0" } },
		{ "0c00 0080",                          "cmpi.b",  { "#$80", "d0" } },
		{ "6600 008e",                          "bne.w",   { "_sweepNextSW" } },
		{ "b46d 001c",                          "cmp.w",   { "HitBoxYStart(a5)", "d2" } },
		{ "6500 0086",                          "bcs.w",   { "_sweepNextSW" } },
		{ "b26d 001e",                          "cmp.w",   { "HitBoxYEnd(a5)", "d1" } },
		{ "627e",                               "bhi.s",   { "_sweepNextSW" } },
		{ "b66d 001a",                          "cmp.w",   { "HitBoxXEnd(a5)", "d3" } },
		{ "6278",                               "bhi.s",   { "_sweepNextSW" } },
		{ "b86d 0018",                          "cmp.w",   { "HitBoxXStart(a5)", "d4" } },
		{ "6572",                               "bcs.s",   { "_sweepNextSW" } },
		{ "bc6d 0054",                          "cmp.w",   { "HitBoxZEnd(a5)", "d6" } },
		{ "646c",                               "bcc.s",   { "_sweepNextSW" } },
		{ "0646 {z_reach:w}",                   "addi.w",  { "#{z_reach}", "d6" } },
		{ "bc6d 0012",                          "cmp.w",   { "Z(a5)", "d6" } },
		{ "6406",                               "bcc.s",   { "_sweepHitSW" } },
		{ "0446 {z_reach:w}",                   "subi.w",  { "#{z_reach}", "d6" } },
		{ "605c",                               "bra.s",   { "_sweepNextSW" } },
		{ "082d 0000 0038",                     "btst",    { "#CF_INVINCIBLE", "CombatFlags(a5)" } },
		{ "670e",                               "beq.s",   { "_sweepDamageSW" } },
		{ "08f9 {clink_flag:f}",                "setflag", { "{clink_flag}" } },
		{ "4e40",                               "trap",    { "#$00" } },
		{ "{clink_sound:w}",                    "dc.w",    { "{clink_sound}" } },
		{ "60e4",                               "bra.s",   { "_sweepZRestoreSW" } },
		{ "302d 007c",                          "move.w",  { "Defence(a5)", "d0" } },
		{ "6100 065e",                          "bsr.w",   { "CalculatePlayerDamageOutput" } },
		{ "916d 003e",                          "sub.w",   { "d0", "CurrentHealth(a5)" } },
		{ "6206",                               "bhi.s",   { "_sweepHitstunSW" } },
		{ "6100 020a",                          "bsr.w",   { "MarkEnemyDead" } },
		{ "6032",                               "bra.s",   { "_sweepNextSW" } },
		{ "6100 00fa",                          "bsr.w",   { "StartEnemyHitstun" } },
		{ "3b7c {knockback_sw:w} 0034",         "move.w",  { "#{knockback_sw}", "BehaviourLUTIndex(a5)" } },
		{ "0c2d {ghost_graphic:b} 000b",        "cmpi.b",  { "#{ghost_graphic}", "SpriteGraphic(a5)" } },
		{ "6608",                               "bne.s",   { "_sweepChkGolaSW" } },
		{ "3b7c {ghost_behaviour:w} 0034",      "move.w",  { "#{ghost_behaviour}", "BehaviourLUTIndex(a5)" } },
		{ "600e",                               "bra.s",   { "_sweepBehavSW" } },
		{ "0c2d {gola_graphic:b} 000b",         "cmpi.b",  { "#{gola_graphic}", "SpriteGraphic(a5)" } },
		{ "6606",                               "bne.s",   { "_sweepBehavSW" } },
		{ "3b7c {gola_behaviour:w} 0034",       "move.w",  { "#{gola_behaviour}", "BehaviourLUTIndex(a5)" } },
		{ "4eb9 0009 b000",                     "jsr",     { "(j_LoadSpriteBehaviour).l" } },
		{ "4e40",                               "trap",    { "#$00" } },
		{ "{hit_sound:w}",                      "dc.w",    { "{hit_sound}" } },
		{ "4bed 0080",                          "lea",     { "SPRITE_SIZE(a5)", "a5" } },
		{ "51cf ff50",                          "dbf",     { "d7", "_sweepLoopSW" } },
		{ "4e75",                               "rts",     {  } },
		{ "9269 0004",                          "sub.w",   { "_ATKBOX_SIDE2(a1)", "d1" } },
		{ "d469 0002",                          "add.w",   { "_ATKBOX_SIDE1(a1)", "d2" } },
		{ "9669 0006",                          "sub.w",   { "_ATKBOX_NEAR(a1)", "d3" } },
		{ "d851",                               "add.w",   { "(a1)", "d4" } },
		{ "1a15",                               "move.b",  { "(a5)", "d5" } },
		{ "6b00 00ac",                          "bmi.w",   { "_sweepDoneSE" } },
		{ "0c05 007f",                          "cmpi.b",  { "#$7F", "d5" } },
		{ "6700 009c",                          "beq.w",   { "_sweepNextSE" } },
		{ "102d 000c",                          "move.b",  { "InteractFlags(a5)", "d0" } },
		{ "0200 0082",                          "andi.b",  { "#$82", "d0" } },
		{ "0c00 0080",                          "cmpi.b",  { "#$80", "d0" } },
		{ "6600 008c",                          "bne.w",   { "_sweepNextSE" } },
		{ "b46d 001c",                          "cmp.w",   { "HitBoxYStart(a5)", "d2" } },
		{ "6500 0084",                          "bcs.w",   { "_sweepNextSE" } },
		{ "b26d 001e",                          "cmp.w",   { "HitBoxYEnd(a5)", "d1" } },
		{ "627c",                               "bhi.s",   { "_sweepNextSE" } },
		{ "b66d 001a",                          "cmp.w",   { "HitBoxXEnd(a5)", "d3" } },
		{ "6276",                               "bhi.s",   { "_sweepNextSE" } },
		{ "b86d 0018",                          "cmp.w",   { "HitBoxXStart(a5)", "d4" } },
		{ "6570",                               "bcs.s",   { "_sweepNextSE" } },
		{ "bc6d 0054",                          "cmp.w",   { "HitBoxZEnd(a5)", "d6" } },
		{ "646a",                               "bcc.s",   { "_sweepNextSE" } },
		{ "0646 {z_reach:w}",                   "addi.w",  { "#{z_reach}", "d6" } },
		{ "bc6d 0012",                          "cmp.w",   { "Z(a5)", "d6" } },
		{ "6406",                               "bcc.s",   { "_sweepHitSE" } },
		{ "0446 {z_reach:w}",                   "subi.w",  { "#{z_reach}", "d6" } },
		{ "605a",                               "bra.s",   { "_sweepNextSE" } },
		{ "082d 0000 0038",                     "btst",    { "#CF_INVINCIBLE", "CombatFlags(a5)" } },
		{ "670e",                               "beq.s",   { "_sweepDamageSE" } },
		{ "08f9 {clink_flag:f}",                "setflag", { "{clink_flag}" } },
		{ "4e40",                               "trap",    { "#$00" } },
		{ "{clink_sound:w}",                    "dc.w",    { "{clink_sound}" } },
		{ "60e4",                               "bra.s",   { "_sweepZRestoreSE" } },
		{ "302d 007c",                          "move.w",  { "Defence(a5)", "d0" } },
		{ "6100 059c",                          "bsr.w",   { "CalculatePlayerDamageOutput" } },
		{ "916d 003e",                          "sub.w",   { "d0", "CurrentHealth(a5)" } },
		{ "6206",                               "bhi.s",   { "_sweepHitstunSE" } },
		{ "6100 0148",                          "bsr.w",   { "MarkEnemyDead" } },
		{ "6030",                               "bra.s",   { "_sweepNextSE" } },
		{ "6138",                               "bsr.s",   { "StartEnemyHitstun" } },
		{ "3b7c {knockback_se:w} 0034",         "move.w",  { "#{knockback_se}", "BehaviourLUTIndex(a5)" } },
		{ "0c2d {ghost_graphic:b} 000b",        "cmpi.b",  { "#{ghost_graphic}", "SpriteGraphic(a5)" } },
		{ "6608",                               "bne.s",   { "_sweepChkGolaSE" } },
		{ "3b7c {ghost_behaviour:w} 0034",      "move.w",  { "#{ghost_behaviour}", "BehaviourLUTIndex(a5)" } },
		{ "600e",                               "bra.s",   { "_sweepBehavSE" } },
		{ "0c2d {gola_graphic:b} 000b",         "cmpi.b",  { "#{gola_graphic}", "SpriteGraphic(a5)" } },
		{ "6606",                               "bne.s",   { "_sweepBehavSE" } },
		{ "3b7c {gola_behaviour:w} 0034",       "move.w",  { "#{gola_behaviour}", "BehaviourLUTIndex(a5)" } },
		{ "4eb9 0009 b000",                     "jsr",     { "(j_LoadSpriteBehaviour).l" } },
		{ "4e40",                               "trap",    { "#$00" } },
		{ "{hit_sound:w}",                      "dc.w",    { "{hit_sound}" } },
		{ "4bed 0080",                          "lea",     { "SPRITE_SIZE(a5)", "a5" } },
		{ "51cf ff52",                          "dbf",     { "d7", "_sweepLoopSE" } },
		{ "4e75",                               "rts",     {  } },
	}, { { "projectile_sword", "ITM_" }, { "statue_sword", "ITM_" }, { "quake_sword", "ITM_" }, { "clink_flag", "FLAG_" }, { "clink_sound", "SND_" }, { "knockback_nw", "BHVS_" }, { "knockback_ne", "BHVS_" }, { "knockback_sw", "BHVS_" }, { "knockback_se", "BHVS_" }, { "ghost_graphic", "SpriteB_" }, { "ghost_behaviour", "BHVS_" }, { "gola_graphic", "SpriteB_" }, { "gola_behaviour", "BHVS_" }, { "hit_sound", "SND_" } } };
	return shape;
}

// StartEnemyHitstun (code/gamelogic/combat.asm)
const CodeShape::Shape& HitEffectShape()
{
	static const CodeShape::Shape shape{ "StartEnemyHitstun", "code/gamelogic/combat.asm", L::HIT_EFFECT_CODE, {
		{ "08ed 0005 002c",                     "bset",    { "#ACTBH_DAMAGE", "QueuedAction(a5)" } },
		{ "422d 0037",                          "clr.b",   { "AIState(a5)" } },
		{ "08ed 0001 000c",                     "bset",    { "#IF_HURT", "InteractFlags(a5)" } },
		{ "022d 00f8 0048",                     "andi.b",  { "#($FF-RFBF_HIT_EFFECT)", "RenderFlags(a5)" } },
		{ "1039 00ff 12e5",                     "move.b",  { "(g_ChargedSword).l", "d0" } },
		{ "672c",                               "beq.s",   { "_hitstunDone" } },
		{ "0c00 {effect_sword_0:b}",            "cmpi.b",  { "#{effect_sword_0}", "d0" } },
		{ "6608",                               "bne.s",   { "_notMagic" } },
		{ "08ed {effect_bit_0:b} 0048",         "bset",    { "#{effect_bit_0}", "RenderFlags(a5)" } },
		{ "601e",                               "bra.s",   { "_hitstunDone" } },
		{ "0c00 {effect_sword_1:b}",            "cmpi.b",  { "#{effect_sword_1}", "d0" } },
		{ "6608",                               "bne.s",   { "_notThunder" } },
		{ "08ed {effect_bit_1:b} 0048",         "bset",    { "#{effect_bit_1}", "RenderFlags(a5)" } },
		{ "6010",                               "bra.s",   { "_hitstunDone" } },
		{ "0c00 {effect_sword_2:b}",            "cmpi.b",  { "#{effect_sword_2}", "d0" } },
		{ "6608",                               "bne.s",   { "_notIce" } },
		{ "08ed {effect_bit_2:b} 0048",         "bset",    { "#{effect_bit_2}", "RenderFlags(a5)" } },
		{ "6002",                               "bra.s",   { "_hitstunDone" } },
		{ "4e71",                               "nop",     {  } },
		{ "4e75",                               "rts",     {  } },
	}, { { "effect_sword_0", "ITM_" }, { "effect_sword_1", "ITM_" }, { "effect_sword_2", "ITM_" } } };
	return shape;
}

// _ScreenQuakeAttack (code/gamelogic/combat.asm; under the global label AnyHostileEnemies, which shape.routine
// names for the disassembly's lookup)
const CodeShape::Shape& QuakeShape()
{
	static const CodeShape::Shape shape{ "AnyHostileEnemies", "code/gamelogic/combat.asm", L::QUAKE_CODE, {
		{ "4bf9 00ff 5480",                     "lea",     { "(Sprite1_X).l", "a5" } },
		{ "7e0e",                               "moveq",   { "#14", "d7" } },
		{ "1a15",                               "move.b",  { "(a5)", "d5" } },
		{ "6b2a",                               "bmi.s",   { "_anyNone" } },
		{ "0c05 007f",                          "cmpi.b",  { "#$7F", "d5" } },
		{ "671c",                               "beq.s",   { "_anyNext" } },
		{ "102d 000c",                          "move.b",  { "InteractFlags(a5)", "d0" } },
		{ "0200 0082",                          "andi.b",  { "#$82", "d0" } },
		{ "0c00 0080",                          "cmpi.b",  { "#$80", "d0" } },
		{ "660e",                               "bne.s",   { "_anyNext" } },
		{ "0c6d 0001 0078",                     "cmpi.w",  { "#1", "ItemDropProbability(a5)" } },
		{ "6612",                               "bne.s",   { "_anyFound" } },
		{ "4a2d 0036",                          "tst.b",   { "GoldOrChestContents(a5)" } },
		{ "660c",                               "bne.s",   { "_anyFound" } },
		{ "4bed 0080",                          "lea",     { "SPRITE_SIZE(a5)", "a5" } },
		{ "51cf ffd4",                          "dbf",     { "d7", "_anyLoop" } },
		{ "4a00",                               "tst.b",   { "d0" } },
		{ "4e75",                               "rts",     {  } },
		{ "003c 0001",                          "ori",     { "#$01", "ccr" } },
		{ "4e75",                               "rts",     {  } },
		{ "4206",                               "clr.b",   { "d6" } },
		{ "1a15",                               "move.b",  { "(a5)", "d5" } },
		{ "6b00 0062",                          "bmi.w",   { "_quakeCheckRoom" } },
		{ "0c05 007f",                          "cmpi.b",  { "#$7F", "d5" } },
		{ "6752",                               "beq.s",   { "_quakeNext" } },
		{ "102d 000c",                          "move.b",  { "InteractFlags(a5)", "d0" } },
		{ "0200 0082",                          "andi.b",  { "#$82", "d0" } },
		{ "0c00 0080",                          "cmpi.b",  { "#$80", "d0" } },
		{ "6644",                               "bne.s",   { "_quakeNext" } },
		{ "0c6d 0001 0078",                     "cmpi.w",  { "#1", "ItemDropProbability(a5)" } },
		{ "6606",                               "bne.s",   { "_quakeDamage" } },
		{ "4a2d 0036",                          "tst.b",   { "GoldOrChestContents(a5)" } },
		{ "6736",                               "beq.s",   { "_quakeNext" } },
		{ "4aad 000e",                          "tst.l",   { "ScreenX(a5)" } },
		{ "672c",                               "beq.s",   { "_quakeMark" } },
		{ "082d 0000 0038",                     "btst",    { "#CF_INVINCIBLE", "CombatFlags(a5)" } },
		{ "6624",                               "bne.s",   { "_quakeMark" } },
		{ "302d 007c",                          "move.w",  { "Defence(a5)", "d0" } },
		{ "6100 048a",                          "bsr.w",   { "CalculatePlayerDamageOutput" } },
		{ "916d 003e",                          "sub.w",   { "d0", "CurrentHealth(a5)" } },
		{ "6206",                               "bhi.s",   { "_quakeHitstun" } },
		{ "6100 0036",                          "bsr.w",   { "MarkEnemyDead" } },
		{ "6010",                               "bra.s",   { "_quakeMark" } },
		{ "6100 ff26",                          "bsr.w",   { "StartEnemyHitstun" } },
		{ "3b7c {knockback:w} 0034",            "move.w",  { "#{knockback}", "BehaviourLUTIndex(a5)" } },
		{ "4eb9 0009 b000",                     "jsr",     { "(j_LoadSpriteBehaviour).l" } },
		{ "1c3c 0001",                          "move.b",  { "#$01", "d6" } },
		{ "4bed 0080",                          "lea",     { "SPRITE_SIZE(a5)", "a5" } },
		{ "51cf ff9c",                          "dbf",     { "d7", "_quakeLoop" } },
		{ "0c79 {statue_room:w} 00ff 1204",     "cmpi.w",  { "#{statue_room}", "(g_CurrentRoom).l" } },
		{ "6704",                               "beq.s",   { "_quakeEffect" } },
		{ "4a06",                               "tst.b",   { "d6" } },
		{ "6706",                               "beq.s",   { "_quakeDone" } },
		{ "6100 05e4",                          "bsr.w",   { "GaiaEffect" } },
		{ "4e75",                               "rts",     {  } },
		{ "4e75",                               "rts",     {  } },
	}, { { "knockback", "BHVS_" }, { "statue_room", "ROOM_" } } };
	return shape;
}

// GaiaEffect (code/gamelogic/combat.asm), whole: the sword equipped for the quake (its effect tiles
// and colours) and its rumble. The VDP sprite table's links are structure.
const CodeShape::Shape& GaiaEffectShape()
{
	static const CodeShape::Shape shape{ "GaiaEffect", "code/gamelogic/combat.asm", L::GAIA_EFFECT_CODE, {
		{ "1039 00ff 114e",                     "move.b",  { "(g_EquippedSword).l", "d0" } },
		{ "48a7 8000",                          "movem.w", { "d0", "-(sp)" } },
		{ "13fc {gaia_item:b} 00ff 114e",       "move.b",  { "#{gaia_item}", "(g_EquippedSword).l" } },
		{ "4eb9 ???? ????",                     "jsr",     { "(j_LoadMagicSwordGfx).l" } },
		{ "4eb9 ???? ????",                     "jsr",     { "(j_UpdateEquipPal).l" } },
		{ "4eb9 ???? ????",                     "jsr",     { "(j_CopyBasePaletteToActivePalette).l" } },
		{ "3039 00ff 0500",                     "move.w",  { "(g_VSRAMData).l", "d0" } },
		{ "3239 00ff 0502",                     "move.w",  { "(g_VSRAMData+2).l", "d1" } },
		{ "48a7 c000",                          "movem.w", { "d0-d1", "-(sp)" } },
		{ "4e40",                               "trap",    { "#$00" } },
		{ "{rumble_sound:w}",                   "dc.w",    { "{rumble_sound}" } },
		{ "6148",                               "bsr.s",   { "RunQuakeEffect" } },
		{ "13fc 0010 00ff 05cb",                "move.b",  { "#$10", "(g_VDPSpr15_Link).l" } },
		{ "13fc 004f 00ff 07c3",                "move.b",  { "#$4F", "(g_VDPSpr78_Link).l" } },
		{ "4c9f 0003",                          "movem.w", { "(sp)+", "d0-d1" } },
		{ "33c0 00ff 0500",                     "move.w",  { "d0", "(g_VSRAMData).l" } },
		{ "33c1 00ff 0502",                     "move.w",  { "d1", "(g_VSRAMData+2).l" } },
		{ "4eb9 ???? ????",                     "jsr",     { "(j_QueueVSRAMUpdate).l" } },
		{ "4c9f 0001",                          "movem.w", { "(sp)+", "d0" } },
		{ "13c0 00ff 114e",                     "move.b",  { "d0", "(g_EquippedSword).l" } },
		{ "4eb9 ???? ????",                     "jsr",     { "(j_LoadMagicSwordGfx).l" } },
		{ "4eb9 ???? ????",                     "jsr",     { "(j_UpdateEquipPal).l" } },
		{ "4eb9 ???? ????",                     "jsr",     { "(j_CopyBasePaletteToActivePalette).l" } },
		{ "4ef9 ???? ????",                     "jmp",     { "(j_FlushDMACopyQueue).l" } },
	}, { { "gaia_item", "ITM_" }, { "rumble_sound", "SND_" }  } };
	return shape;
}

// RunQuakeEffect (code/gamelogic/combat.asm), whole: the sprite table entries searched for the
// first free one (from 16: dbf's count) and the debris it caps them at (dbf's count)
const CodeShape::Shape& RunQuakeShape()
{
	static const CodeShape::Shape shape{ "RunQuakeEffect", "code/gamelogic/combat.asm", L::RUN_QUAKE_CODE, {
		{ "41f9 00ff 05d0",                     "lea",     { "(g_VDPSpr16_Y).l", "a0" } },
		{ "163c 0010",                          "move.b",  { "#$10", "d3" } },
		{ "3e3c {debris_scan:w}",               "move.w",  { "#{debris_scan}", "d7" } },
		{ "4a50",                               "tst.w",   { "(a0)" } },
		{ "670a",                               "beq.s",   { "_clampDebrisCount" } },
		{ "5203",                               "addq.b",  { "#1", "d3" } },
		{ "5048",                               "addq.w",  { "#8", "a0" } },
		{ "51cf fff6",                          "dbf",     { "d7", "_findFreeSpr" } },
		{ "4e75",                               "rts",     {  } },
		{ "0c07 {debris_max:b}",                "cmpi.b",  { "#{debris_max}", "d7" } },
		{ "6504",                               "bcs.s",   { "_startQuake" } },
		{ "1e3c {debris_max:b}",                "move.b",  { "#{debris_max}", "d7" } },
		{ "13c3 00ff 05cb",                     "move.b",  { "d3", "(g_VDPSpr15_Link).l" } },
		{ "6114",                               "bsr.s",   { "InitQuakeDebris" } },
		{ "6100 0084",                          "bsr.w",   { "QuakeScreenShake" } },
		{ "6100 0096",                          "bsr.w",   { "UpdateQuakeDebris" } },
		{ "4eb9 ???? ????",                     "jsr",     { "(j_FlushDMACopyQueue).l" } },
		{ "6100 0122",                          "bsr.w",   { "CheckQuakeDone" } },
		{ "60ec",                               "bra.s",   { "_quakeMainLoop" } },
	}, {   } };
	return shape;
}

// InitQuakeDebris (code/gamelogic/combat.asm), whole: the first rock tile, the tile step and
// count of rocks and the step back after them, where each piece starts (Random(y_range) - y_above,
// Random(x_range) + x_left), the wave marker's start (the last piece's y) and the shake
const CodeShape::Shape& QuakeDebrisInitShape()
{
	static const CodeShape::Shape shape{ "InitQuakeDebris", "code/gamelogic/combat.asm", L::QUAKE_DEBRIS_INIT_CODE, {
		{ "2248",                               "movea.l", { "a0", "a1" } },
		{ "3c07",                               "move.w",  { "d7", "d6" } },
		{ "303c {rock_tile:w}",                 "move.w",  { "#{rock_tile}", "d0" } },
		{ "4201",                               "clr.b",   { "d1" } },
		{ "383c {shake:w}",                     "move.w",  { "#{shake}", "d4" } },
		{ "4205",                               "clr.b",   { "d5" } },
		{ "48a7 0300",                          "movem.w", { "d6-d7", "-(sp)" } },
		{ "48a7 0100",                          "movem.w", { "d7", "-(sp)" } },
		{ "3c3c {y_range:w}",                   "move.w",  { "#{y_range}", "d6" } },
		{ "4eb9 ???? ????",                     "jsr",     { "(j_GenerateRandomNumber).l" } },
		{ "0447 {y_above:w}",                   "subi.w",  { "#{y_above}", "d7" } },
		{ "3087",                               "move.w",  { "d7", "(a0)" } },
		{ "117c 000f 0002",                     "move.b",  { "#$0F", "$2(a0)" } },
		{ "3140 0004",                          "move.w",  { "d0", "$4(a0)" } },
		{ "3c3c {x_range:w}",                   "move.w",  { "#{x_range}", "d6" } },
		{ "4eb9 ???? ????",                     "jsr",     { "(j_GenerateRandomNumber).l" } },
		{ "0647 {x_left:w}",                    "addi.w",  { "#{x_left}", "d7" } },
		{ "3147 0006",                          "move.w",  { "d7", "$6(a0)" } },
		{ "0640 {rock_step:w}",                 "addi.w",  { "#{rock_step}", "d0" } },
		{ "5201",                               "addq.b",  { "#1", "d1" } },
		{ "0c01 {rock_count:b}",                "cmpi.b",  { "#{rock_count}", "d1" } },
		{ "6506",                               "bcs.s",   { "_debrisInitNext" } },
		{ "4201",                               "clr.b",   { "d1" } },
		{ "0440 {rock_back:w}",                 "subi.w",  { "#{rock_back}", "d0" } },
		{ "5048",                               "addq.w",  { "#8", "a0" } },
		{ "4c9f 0080",                          "movem.w", { "(sp)+", "d7" } },
		{ "51cf ffb6",                          "dbf",     { "d7", "_debrisInitLoop" } },
		{ "4c9f 00c0",                          "movem.w", { "(sp)+", "d6-d7" } },
		{ "317c {wave_start:w} fff8",           "move.w",  { "#{wave_start}", "-$8(a0)" } },
		{ "117c 0010 fffb",                     "move.b",  { "#$10", "-$5(a0)" } },
		{ "4e75",                               "rts",     {  } },
	}, {   } };
	return shape;
}

// UpdateQuakeDebris (code/gamelogic/combat.asm), whole: the falls by tile (fall_tiles' then any
// other's), the bottom, the waves, the recycled piece's y and x (Random(recycle_x_range) +
// recycle_x_left), the wave marker's end and its restart
const CodeShape::Shape& QuakeDebrisShape()
{
	static const CodeShape::Shape shape{ "UpdateQuakeDebris", "code/gamelogic/combat.asm", L::QUAKE_DEBRIS_CODE, {
		{ "2049",                               "movea.l", { "a1", "a0" } },
		{ "3e06",                               "move.w",  { "d6", "d7" } },
		{ "4200",                               "clr.b",   { "d0" } },
		{ "4aa8 0004",                          "tst.l",   { "$4(a0)" } },
		{ "675c",                               "beq.s",   { "_debrisNext" } },
		{ "323c {fall_0:w}",                    "move.w",  { "#{fall_0}", "d1" } },
		{ "0c68 {fall_tile_0:w} 0004",            "cmpi.w",  { "#{fall_tile_0}", "$4(a0)" } },
		{ "6710",                               "beq.s",   { "_debrisFall" } },
		{ "323c {fall_1:w}",                    "move.w",  { "#{fall_1}", "d1" } },
		{ "0c68 {fall_tile_1:w} 0004",          "cmpi.w",  { "#{fall_tile_1}", "$4(a0)" } },
		{ "6704",                               "beq.s",   { "_debrisFall" } },
		{ "323c {fall_2:w}",                    "move.w",  { "#{fall_2}", "d1" } },
		{ "d350",                               "add.w",   { "d1", "(a0)" } },
		{ "4a50",                               "tst.w",   { "(a0)" } },
		{ "6b3a",                               "bmi.s",   { "_debrisNext" } },
		{ "0c50 {bottom:w}",                    "cmpi.w",  { "#{bottom}", "(a0)" } },
		{ "6534",                               "bcs.s",   { "_debrisNext" } },
		{ "0c05 {waves:b}",                     "cmpi.b",  { "#{waves}", "d5" } },
		{ "6610",                               "bne.s",   { "_debrisRecycle" } },
		{ "4250",                               "clr.w",   { "(a0)" } },
		{ "4228 0002",                          "clr.b",   { "$2(a0)" } },
		{ "4268 0004",                          "clr.w",   { "$4(a0)" } },
		{ "4268 0006",                          "clr.w",   { "$6(a0)" } },
		{ "601e",                               "bra.s",   { "_debrisNext" } },
		{ "30bc {recycle_y:w}",                 "move.w",  { "#{recycle_y}", "(a0)" } },
		{ "48a7 0300",                          "movem.w", { "d6-d7", "-(sp)" } },
		{ "3c3c {recycle_x_range:w}",                   "move.w",  { "#{recycle_x_range}", "d6" } },
		{ "4eb9 ???? ????",                     "jsr",     { "(j_GenerateRandomNumber).l" } },
		{ "0647 {recycle_x_left:w}",                    "addi.w",  { "#{recycle_x_left}", "d7" } },
		{ "3147 0006",                          "move.w",  { "d7", "$6(a0)" } },
		{ "4c9f 00c0",                          "movem.w", { "(sp)+", "d6-d7" } },
		{ "5048",                               "addq.w",  { "#8", "a0" } },
		{ "51cf ff9a",                          "dbf",     { "d7", "_debrisLoop" } },
		{ "0c68 {wave_end:w} fff8",             "cmpi.w",  { "#{wave_end}", "-$8(a0)" } },
		{ "651e",                               "bcs.s",   { "_debrisDone" } },
		{ "317c {wave_restart:w} fff8",           "move.w",  { "#{wave_restart}", "-$8(a0)" } },
		{ "5205",                               "addq.b",  { "#1", "d5" } },
		{ "0c05 {waves:b}",                     "cmpi.b",  { "#{waves}", "d5" } },
		{ "6510",                               "bcs.s",   { "_debrisDone" } },
		{ "4268 fff8",                          "clr.w",   { "-$8(a0)" } },
		{ "4228 fffa",                          "clr.b",   { "-$6(a0)" } },
		{ "4268 fffc",                          "clr.w",   { "-$4(a0)" } },
		{ "4268 fffe",                          "clr.w",   { "-$2(a0)" } },
		{ "4e75",                               "rts",     {  } },
	}, {   } };
	return shape;
}

// EB_ProjectileHitEnemies (code/sprites/spritebehaviours.asm), whole: the struck enemy's script
// (the hitstun's) and the hit sound, as the charged Ice Sword's projectile hits
const CodeShape::Shape& ProjectileHitShape()
{
	static const CodeShape::Shape shape{ "EB_ProjectileHitEnemies", "code/sprites/spritebehaviours.asm", L::PROJECTILE_HIT_CODE, {
		{ "6100 ????",                          "bsr.w",   { "MoveSpriteForward" } },
		{ "650c",                               "bcs.s",   { "_phHit" } },
		{ "532d 002a",                          "subq.b",  { "#1", "BehavParam(a5)" } },
		{ "6604",                               "bne.s",   { "_phRts" } },
		{ "6000 ????",                          "bra.w",   { "ProcessNextCmdImmediately_2" } },
		{ "4e75",                               "rts",     {  } },
		{ "48e7 0180",                          "movem.l", { "d7-a0", "-(sp)" } },
		{ "6100 ????",                          "bsr.w",   { "EB_DespawnEntity" } },
		{ "4cdf 0180",                          "movem.l", { "(sp)+", "d7-a0" } },
		{ "4a07",                               "tst.b",   { "d7" } },
		{ "6a40",                               "bpl.s",   { "_phDone" } },
		{ "2a48",                               "movea.l", { "a0", "a5" } },
		{ "082d 0000 0038",                     "btst",    { "#CF_INVINCIBLE", "CombatFlags(a5)" } },
		{ "6636",                               "bne.s",   { "_phDone" } },
		{ "102d 000c",                          "move.b",  { "InteractFlags(a5)", "d0" } },
		{ "0200 0082",                          "andi.b",  { "#$82", "d0" } },
		{ "0c00 0080",                          "cmpi.b",  { "#$80", "d0" } },
		{ "6628",                               "bne.s",   { "_phDone" } },
		{ "302d 007c",                          "move.w",  { "Defence(a5)", "d0" } },
		{ "6100 ????",                          "bsr.w",   { "CalculatePlayerDamageOutput" } },
		{ "916d 003e",                          "sub.w",   { "d0", "CurrentHealth(a5)" } },
		{ "6206",                               "bhi.s",   { "_phHitstun" } },
		{ "6100 ????",                          "bsr.w",   { "MarkEnemyDead" } },
		{ "6014",                               "bra.s",   { "_phDone" } },
		{ "6100 ????",                          "bsr.w",   { "StartEnemyHitstun" } },
		{ "3b7c {hitstun:w} 0034",              "move.w",  { "#{hitstun}", "BehaviourLUTIndex(a5)" } },
		{ "4eb9 ???? ????",                     "jsr",     { "(j_LoadSpriteBehaviour).l" } },
		{ "4e40",                               "trap",    { "#$00" } },
		{ "{hit_sound:w}",                      "dc.w",    { "{hit_sound}" } },
		{ "4e75",                               "rts",     {  } },
	}, { { "hitstun", "BHVS_" }, { "hit_sound", "SND_" } } };
	return shape;
}

// LoadMagicSwordGfx (code/inventory/inventorymenu.asm), whole: the equipped sword's effect tiles
// into VRAM $F180 (the enemies' hit overlay, the quake's rocks), each sword item's graphics (any
// other item but none, CoinFallGfx). The graphics and the copy are structure.
const CodeShape::Shape& SwordGfxShape()
{
	static const CodeShape::Shape shape{ "LoadMagicSwordGfx", "code/inventory/inventorymenu.asm", L::SWORD_GFX_CODE, {
		{ "6100 ????",                          "bsr.w",   { "FlushDMACopyQueue" } },
		{ "1039 00ff 114e",                     "move.b",  { "(g_EquippedSword).l", "d0" } },
		{ "6740",                               "beq.s",   { "_lsgDone" } },
		{ "41fa ????",                          "lea",     { "MagicSwordGfx(pc)", "a0" } },
		{ "0c00 {gfx_magic:b}",                 "cmpi.b",  { "#{gfx_magic}", "d0" } },
		{ "6722",                               "beq.s",   { "_lsgLoad" } },
		{ "41fa ????",                          "lea",     { "ThunderSwordGfx(pc)", "a0" } },
		{ "0c00 {gfx_thunder:b}",               "cmpi.b",  { "#{gfx_thunder}", "d0" } },
		{ "6718",                               "beq.s",   { "_lsgLoad" } },
		{ "41fa ????",                          "lea",     { "GaiaSwordGfx(pc)", "a0" } },
		{ "0c00 {gfx_gaia:b}",                  "cmpi.b",  { "#{gfx_gaia}", "d0" } },
		{ "670e",                               "beq.s",   { "_lsgLoad" } },
		{ "41fa ????",                          "lea",     { "IceSwordGfx(pc)", "a0" } },
		{ "0c00 {gfx_ice:b}",                   "cmpi.b",  { "#{gfx_ice}", "d0" } },
		{ "6704",                               "beq.s",   { "_lsgLoad" } },
		{ "41fa ????",                          "lea",     { "CoinFallGfx(pc)", "a0" } },
		{ "43f9 00ff 2c00",                     "lea",     { "(g_Buffer).l", "a1" } },
		{ "45f9 0000 f180",                     "lea",     { "($F180).l", "a2" } },
		{ "6100 ????",                          "bsr.w",   { "DecompressAndQueueGfxCopy" } },
		{ "6100 ????",                          "bsr.w",   { "FlushDMACopyQueue" } },
		{ "4e75",                               "rts",     {  } },
	}, { { "gfx_magic", "ITM_" }, { "gfx_thunder", "ITM_" }, { "gfx_gaia", "ITM_" }, { "gfx_ice", "ITM_" } } };
	return shape;
}

// (CB12) ScreenShake (code/gamelogic/ai/screenshake.asm, which the Stone Warrior's code includes;
// Gola calls it too), whole: its passes (the dbf count, moveq), the first pass's nudge (VSRAM's
// both planes, up then back, a VBlank each), the nudges a pass (the dbf count) and the nudge's
// fall after each pass. The planes' words and the VBlank waits (FlushDMACopyQueue) are structure.
const CodeShape::Shape& ScreenShakeShape()
{
	static const CodeShape::Shape shape{ "ScreenShake", "code/gamelogic/ai/screenshake.asm", L::SCREEN_SHAKE_CODE, {
		{ "7e {passes:c}",                      "moveq",   { "#{passes}", "d7" } },
		{ "303c {amplitude:w}",                 "move.w",  { "#{amplitude}", "d0" } },
		{ "48a7 0100",                          "movem.w", { "d7", "-(sp)" } },
		{ "3c3c {steps:w}",                     "move.w",  { "#{steps}", "d6" } },
		{ "48a7 8200",                          "movem.w", { "d0/d6", "-(sp)" } },
		{ "48a7 8000",                          "movem.w", { "d0", "-(sp)" } },
		{ "d179 00ff 0500",                     "add.w",   { "d0", "(g_VSRAMData).l" } },
		{ "d179 00ff 0502",                     "add.w",   { "d0", "(g_VSRAMData+2).l" } },
		{ "4eb9 ???? ????",                     "jsr",     { "(j_QueueVSRAMUpdate).l" } },
		{ "4eb9 ???? ????",                     "jsr",     { "(j_FlushDMACopyQueue).l" } },
		{ "4c9f 0001",                          "movem.w", { "(sp)+", "d0" } },
		{ "9179 00ff 0500",                     "sub.w",   { "d0", "(g_VSRAMData).l" } },
		{ "9179 00ff 0502",                     "sub.w",   { "d0", "(g_VSRAMData+2).l" } },
		{ "4eb9 ???? ????",                     "jsr",     { "(j_QueueVSRAMUpdate).l" } },
		{ "4eb9 ???? ????",                     "jsr",     { "(j_FlushDMACopyQueue).l" } },
		{ "4c9f 0041",                          "movem.w", { "(sp)+", "d0/d6" } },
		{ "51ce ffbe",                          "dbf",     { "d6", "_shakeStep" } },
		{ "{decay:q=5140}",                     "subq.w",  { "#{decay}", "d0" } },
		{ "4c9f 0080",                          "movem.w", { "(sp)+", "d7" } },
		{ "51cf ffac",                          "dbf",     { "d7", "_shakePass" } },
		{ "4e75",                               "rts",     {  } },
	}, {  } };
	return shape;
}

// BuildVdpSpriteEntry's _chkHitOverlay (code/gamelogic/spriterender.asm), whole: a hurt sprite
// with a hit effect bit drawn as the sword effect's two pieces (4x4, then 4x2 below it) instead of
// its own: the player's tiles and the others', the odd VBlank's tile step, the pieces' places from
// the sprite's screen position (left, up; the lower piece's up). The pieces' sizes and the step to
// the lower piece's tiles are structure.
const CodeShape::Shape& HitOverlayShape()
{
	static const CodeShape::Shape shape{ "BuildVdpSpriteEntry", "code/gamelogic/spriterender.asm", L::HIT_OVERLAY_CODE, {
		{ "0829 0001 000c",                     "btst",    { "#IF_HURT", "InteractFlags(a1)" } },
		{ "6764",                               "beq.s",   { "_emitPieces" } },
		{ "1629 0048",                          "move.b",  { "RenderFlags(a1)", "d3" } },
		{ "0203 0007",                          "andi.b",  { "#$07", "d3" } },
		{ "675a",                               "beq.s",   { "_emitPieces" } },
		{ "363c {player_tiles:w}",              "move.w",  { "#{player_tiles}", "d3" } },
		{ "b3fc 00ff 5400",                     "cmpa.l",  { "#Player_X", "a1" } },
		{ "6704",                               "beq.s",   { "_overlayFlicker" } },
		{ "363c {enemy_tiles:w}",               "move.w",  { "#{enemy_tiles}", "d3" } },
		{ "0839 0000 00ff 0f9d",                "btst",    { "#0", "(g_VBlankCounterLow).l" } },
		{ "6704",                               "beq.s",   { "_emitOverlay" } },
		{ "0643 {flicker_step:w}",              "addi.w",  { "#{flicker_step}", "d3" } },
		{ "8640",                               "or.w",    { "d0", "d3" } },
		{ "3429 0010",                          "move.w",  { "ScreenY(a1)", "d2" } },
		{ "0442 {up:w}",                        "subi.w",  { "#{up}", "d2" } },
		{ "34c2",                               "move.w",  { "d2", "(a2)+" } },
		{ "14bc 000f",                          "move.b",  { "#$0F", "(a2)" } },
		{ "544a",                               "addq.w",  { "#2", "a2" } },
		{ "34c3",                               "move.w",  { "d3", "(a2)+" } },
		{ "3229 000e",                          "move.w",  { "ScreenX(a1)", "d1" } },
		{ "0441 {left:w}",                      "subi.w",  { "#{left}", "d1" } },
		{ "34c1",                               "move.w",  { "d1", "(a2)+" } },
		{ "3429 0010",                          "move.w",  { "ScreenY(a1)", "d2" } },
		{ "0442 {low_up:w}",                    "subi.w",  { "#{low_up}", "d2" } },
		{ "34c2",                               "move.w",  { "d2", "(a2)+" } },
		{ "14bc 000d",                          "move.b",  { "#$0D", "(a2)" } },
		{ "544a",                               "addq.w",  { "#2", "a2" } },
		{ "0643 0010",                          "addi.w",  { "#$10", "d3" } },
		{ "34c3",                               "move.w",  { "d3", "(a2)+" } },
		{ "34c1",                               "move.w",  { "d1", "(a2)+" } },
		{ "4cdf 7800",                          "movem.l", { "(sp)+", "a3-a6" } },
		{ "4e75",                               "rts",     {  } },
	}, {  } };
	return shape;
}

// MarkEnemyDead (code/gamelogic/combat.asm)
const CodeShape::Shape& MarkDeadShape()
{
	static const CodeShape::Shape shape{ "MarkEnemyDead", "code/gamelogic/combat.asm", L::MARK_DEAD_CODE, {
		{ "022d 007f 000c",                     "andi.b",  { "#($FF-(1<<IF_HOSTILE))", "InteractFlags(a5)" } },
		{ "426d 002a",                          "clr.w",   { "BehavParam(a5)" } },
		{ "08ed 0002 0038",                     "bset",    { "#CF_DIED", "CombatFlags(a5)" } },
		{ "422d 004d",                          "clr.b",   { "AICounter(a5)" } },
		{ "0c2d {revive_type:b} 003b",          "cmpi.b",  { "#{revive_type}", "SpriteType(a5)" } },
		{ "661c",                               "bne.s",   { "_markDeadDone" } },
		{ "3c3c {revive_range:w}",              "move.w",  { "#{revive_range}", "d6" } },
		{ "4eb9 0000 0362",                     "jsr",     { "(j_GenerateRandomNumber).l" } },
		{ "0c47 {revive_below:w}",              "cmpi.w",  { "#{revive_below}", "d7" } },
		{ "650c",                               "bcs.s",   { "_markDeadDone" } },
		{ "1b7c 0001 004d",                     "move.b",  { "#$01", "AICounter(a5)" } },
		{ "022d 007f 004c",                     "andi.b",  { "#($FF-(1<<IF_HOSTILE))", "InitInteractFlags(a5)" } },
		{ "4e75",                               "rts",     {  } },
		{ "6100 0078",                          "bsr.w",   { "HostileEnemiesPresent" } },
		{ "4a06",                               "tst.b",   { "d6" } },
		{ "6700 0070",                          "beq.w",   { "_projDone" } },
		{ "4eb9 0001 ????",                     "jsr",     { "(FindFreeSpriteSlot).l" } },
		{ "6500 0066",                          "bcs.w",   { "_projDone" } },
		{ "3039 00ff 5400",                     "move.w",  { "(Player_X).l", "d0" } },
		{ "1239 00ff 5404",                     "move.b",  { "(Player_RotationAndSize).l", "d1" } },
		{ "0201 00c0",                          "andi.b",  { "#DIR_MASK", "d1" } },
		{ "670e",                               "beq.s",   { "_projNE" } },
		{ "0c01 0080",                          "cmpi.b",  { "#DIR_SW", "d1" } },
		{ "650c",                               "bcs.s",   { "_projSE" } },
		{ "6710",                               "beq.s",   { "_projSW" } },
		{ "0440 {projectile_x:w}",              "subi.w",  { "#{projectile_x}", "d0" } },
		{ "600c",                               "bra.s",   { "_projSet" } },
		{ "{projectile_y:q=5100}",              "subq.b",  { "#{projectile_y}", "d0" } },
		{ "6008",                               "bra.s",   { "_projSet" } },
		{ "0640 {projectile_x:w}",              "addi.w",  { "#{projectile_x}", "d0" } },
		{ "6002",                               "bra.s",   { "_projSet" } },
		{ "{projectile_y:q=5000}",              "addq.b",  { "#{projectile_y}", "d0" } },
		{ "3280",                               "move.w",  { "d0", "(a1)" } },
		{ "1341 0004",                          "move.b",  { "d1", "RotationAndSize(a1)" } },
		{ "143c {projectile_d2:b}",             "move.b",  { "#{projectile_d2}", "d2" } },
		{ "3639 00ff 5412",                     "move.w",  { "(Player_Z).l", "d3" } },
		{ "0643 {projectile_z:w}",              "addi.w",  { "#{projectile_z}", "d3" } },
		{ "3343 0012",                          "move.w",  { "d3", "Z(a1)" } },
		{ "3379 00ff 5402 0002",                "move.w",  { "(Player_SubX).l", "SubX(a1)" } },
		{ "337c {projectile_tiles:w} 0006",     "move.w",  { "#{projectile_tiles}", "TileSource(a1)" } },
		{ "337c {projectile_behaviour:w} 0034", "move.w",  { "#{projectile_behaviour}", "BehaviourLUTIndex(a1)" } },
		{ "137c {projectile_speed:b} 0009",     "move.b",  { "#{projectile_speed}", "Speed(a1)" } },
		{ "4eb9 0001 ????",                     "jsr",     { "(InitSpawnedSprite).l" } },
		{ "4e75",                               "rts",     {  } },
	}, { { "revive_type", "SPR_" }, { "projectile_behaviour", "BHVS_" } } };
	return shape;
}

// ProcessDeadEnemies (code/gamelogic/combat.asm)
const CodeShape::Shape& EnemyDeathShape()
{
	static const CodeShape::Shape shape{ "ProcessDeadEnemies", "code/gamelogic/combat.asm", L::ENEMY_DEATH_CODE, {
		{ "4bf9 00ff 5480",                     "lea",     { "(Sprite1_X).l", "a5" } },
		{ "7e0e",                               "moveq",   { "#14", "d7" } },
		{ "4a55",                               "tst.w",   { "(a5)" } },
		{ "6b1a",                               "bmi.s",   { "_deadDone" } },
		{ "08ad 0002 0038",                     "bclr",    { "#CF_DIED", "CombatFlags(a5)" } },
		{ "670a",                               "beq.s",   { "_deadNext" } },
		{ "4a2d 004d",                          "tst.b",   { "AICounter(a5)" } },
		{ "6600 0154",                          "bne.w",   { "_MummyRevive" } },
		{ "610a",                               "bsr.s",   { "_HandleEnemyDeath" } },
		{ "4bed 0080",                          "lea",     { "SPRITE_SIZE(a5)", "a5" } },
		{ "51cf ffe4",                          "dbf",     { "d7", "_deadLoop" } },
		{ "4e75",                               "rts",     {  } },
		{ "4a39 {duel_flag_byte:a}",            "tst.b",   { "(g_Flags+{duel_flag_byte}).l" } },
		{ "6b00 012a",                          "bmi.w",   { "_deathScripted" } },
		{ "3c2d 0078",                          "move.w",  { "ItemDropProbability(a5)", "d6" } },
		{ "0c46 0001",                          "cmpi.w",  { "#1", "d6" } },
		{ "6628",                               "bne.s",   { "_deathNormal" } },
		{ "4a2d 0036",                          "tst.b",   { "GoldOrChestContents(a5)" } },
		{ "6622",                               "bne.s",   { "_deathNormal" } },
		{ "0839 {tree_flag:f}",                 "testflag", { "{tree_flag}" } },
		{ "670a",                               "beq.s",   { "_ghostRespawn" } },
		{ "6100 ????",                          "bsr.w",   { "SetSacredTreeCutFlag" } },
		{ "4ef9 001a 4400",                     "jmp",     { "(j_HideSprite).l" } },
		{ "08ed 0007 000c",                     "bset",    { "#IF_HOSTILE", "InteractFlags(a5)" } },
		{ "3b7c {respawn_health:w} 003e",       "move.w",  { "#{respawn_health}", "CurrentHealth(a5)" } },
		{ "4e75",                               "rts",     {  } },
		{ "4e40",                               "trap",    { "#$00" } },
		{ "{death_sound:w}",                    "dc.w",    { "{death_sound}" } },
		{ "4a46",                               "tst.w",   { "d6" } },
		{ "674c",                               "beq.s",   { "_dropMoney" } },
		{ "4eb9 0000 0362",                     "jsr",     { "(j_GenerateRandomNumber).l" } },
		{ "4a47",                               "tst.w",   { "d7" } },
		{ "6642",                               "bne.s",   { "_dropMoney" } },
		{ "41f9 00ff 5480",                     "lea",     { "(Sprite1_X).l", "a0" } },
		{ "7e0e",                               "moveq",   { "#14", "d7" } },
		{ "1010",                               "move.b",  { "(a0)", "d0" } },
		{ "6b16",                               "bmi.s",   { "_dropItemBox" } },
		{ "0c00 007f",                          "cmpi.b",  { "#$7F", "d0" } },
		{ "6708",                               "beq.s",   { "_boxScanNext" } },
		{ "0c28 {item_box_graphic:b} 000b",     "cmpi.b",  { "#{item_box_graphic}", "SpriteGraphic(a0)" } },
		{ "6728",                               "beq.s",   { "_dropMoney" } },
		{ "41e8 0080",                          "lea",     { "SPRITE_SIZE(a0)", "a0" } },
		{ "51cf ffe8",                          "dbf",     { "d7", "_boxScanLoop" } },
		{ "102d 0077",                          "move.b",  { "ItemDrop(a5)", "d0" } },
		{ "4eb9 0002 ????",                     "jsr",     { "(j_GetRemainingItemAllowedCount).l" } },
		{ "4a41",                               "tst.w",   { "d1" } },
		{ "6712",                               "beq.s",   { "_dropMoney" } },
		{ "3b7c {item_box_dialogue:w} 003a",    "move.w",  { "#{item_box_dialogue}", "Dialogue(a5)" } },
		{ "1b7c {item_box_graphic:b} 000b",     "move.b",  { "#{item_box_graphic}", "SpriteGraphic(a5)" } },
		{ "422d 0036",                          "clr.b",   { "GoldOrChestContents(a5)" } },
		{ "6014",                               "bra.s",   { "_dropCommon" } },
		{ "4a2d 0036",                          "tst.b",   { "GoldOrChestContents(a5)" } },
		{ "6700 ff92",                          "beq.w",   { "_deathHide" } },
		{ "3b7c {moneybag_dialogue:w} 003a",    "move.w",  { "#{moneybag_dialogue}", "Dialogue(a5)" } },
		{ "1b7c {moneybag_graphic:b} 000b",     "move.b",  { "#{moneybag_graphic}", "SpriteGraphic(a5)" } },
		{ "3b7c {loot_behaviour:w} 002a",       "move.w",  { "#{loot_behaviour}", "BehavParam(a5)" } },
		{ "0c2d {tall_height:b} 0005",          "cmpi.b",  { "#{tall_height}", "Height(a5)" } },
		{ "640e",                               "bcc.s",   { "_dropTall" } },
		{ "302d 0012",                          "move.w",  { "Z(a5)", "d0" } },
		{ "0640 {drop_z:w}",                    "addi.w",  { "#{drop_z}", "d0" } },
		{ "3b40 0054",                          "move.w",  { "d0", "HitBoxZEnd(a5)" } },
		{ "6012",                               "bra.s",   { "_dropFinish" } },
		{ "302d 0054",                          "move.w",  { "HitBoxZEnd(a5)", "d0" } },
		{ "0440 {drop_z:w}",                    "subi.w",  { "#{drop_z}", "d0" } },
		{ "b02d 0039",                          "cmp.b",   { "FloorHeight(a5)", "d0" } },
		{ "65e4",                               "bcs.s",   { "_dropShort" } },
		{ "3b40 0012",                          "move.w",  { "d0", "Z(a5)" } },
		{ "1b7c {drop_size:b} 0004",            "move.b",  { "#{drop_size}", "RotationAndSize(a5)" } },
		{ "1b7c {drop_height:b} 0005",          "move.b",  { "#{drop_height}", "Height(a5)" } },
		{ "42ad 0032",                          "clr.l",   { "BehaviourLUTPtr(a5)" } },
		{ "426d 003e",                          "clr.w",   { "CurrentHealth(a5)" } },
		{ "422d 0038",                          "clr.b",   { "CombatFlags(a5)" } },
		{ "426d 0020",                          "clr.w",   { "FallRate(a5)" } },
		{ "022d 007f 000c",                     "andi.b",  { "#($FF-(1<<IF_HOSTILE))", "InteractFlags(a5)" } },
		{ "022d 003f 0004",                     "andi.b",  { "#($FF-DIR_MASK)", "RotationAndSize(a5)" } },
		{ "08ed 0007 000a",                     "bset",    { "#AC_FRAME_DIRTY", "AnimCtrl(a5)" } },
		{ "08ed 0007 0048",                     "bset",    { "#RF_LAYOUT_DIRTY", "RenderFlags(a5)" } },
		{ "022d 009f 0006",                     "andi.b",  { "#($FF-TSBF_PALETTE)", "TileSource(a5)" } },
		{ "002d 0040 0006",                     "ori.b",   { "#(1<<TS_PAL_HI)", "TileSource(a5)" } },
		{ "426d 0024",                          "clr.w",   { "AnimationIndex(a5)" } },
		{ "426d 0026",                          "clr.w",   { "AnimationFrame(a5)" } },
		{ "08ed 0000 000c",                     "bset",    { "#IF_NO_ROTATE", "InteractFlags(a5)" } },
		{ "08ad 0006 000c",                     "bclr",    { "#IF_NO_DRAW", "InteractFlags(a5)" } },
		{ "224d",                               "movea.l", { "a5", "a1" } },
		{ "6100 ????",                          "bsr.w",   { "LookupSpriteAnimFlags" } },
		{ "6100 ????",                          "bsr.w",   { "CalcSpriteHitbox" } },
		{ "4e75",                               "rts",     {  } },
		{ "4e40",                               "trap",    { "#$00" } },
		{ "{death_sound:w}",                    "dc.w",    { "{death_sound}" } },
		{ "022d 007f 000c",                     "andi.b",  { "#($FF-(1<<IF_HOSTILE))", "InteractFlags(a5)" } },
		{ "08f9 {duel_flag:f}",                 "setflag", { "{duel_flag}" } },
		{ "4e75",                               "rts",     {  } },
		{ "3b7c 0300 002c",                     "move.w",  { "#ACT_ATTACK3", "QueuedAction(a5)" } },
		{ "522d 004d",                          "addq.b",  { "#1", "AICounter(a5)" } },
		{ "0c2d {revive_0:b} 004d",             "cmpi.b",  { "#{revive_0}", "AICounter(a5)" } },
		{ "6500 0076",                          "bcs.w",   { "_reviveStep" } },
		{ "3b7c 0400 002c",                     "move.w",  { "#ACT_ATTACK4", "QueuedAction(a5)" } },
		{ "0c2d {revive_1:b} 004d",             "cmpi.b",  { "#{revive_1}", "AICounter(a5)" } },
		{ "6500 0066",                          "bcs.w",   { "_reviveStep" } },
		{ "3b7c 0500 002c",                     "move.w",  { "#ACT_ATTACK5", "QueuedAction(a5)" } },
		{ "0c2d {revive_2:b} 004d",             "cmpi.b",  { "#{revive_2}", "AICounter(a5)" } },
		{ "6500 0056",                          "bcs.w",   { "_reviveStep" } },
		{ "3b7c 0400 002c",                     "move.w",  { "#ACT_ATTACK4", "QueuedAction(a5)" } },
		{ "0c2d {revive_3:b} 004d",             "cmpi.b",  { "#{revive_3}", "AICounter(a5)" } },
		{ "6500 0046",                          "bcs.w",   { "_reviveStep" } },
		{ "3b7c 0300 002c",                     "move.w",  { "#ACT_ATTACK3", "QueuedAction(a5)" } },
		{ "0c2d {revive_4:b} 004d",             "cmpi.b",  { "#{revive_4}", "AICounter(a5)" } },
		{ "6500 0036",                          "bcs.w",   { "_reviveStep" } },
		{ "3b7c 0200 002c",                     "move.w",  { "#ACT_ATTACK2", "QueuedAction(a5)" } },
		{ "0c2d {revive_5:b} 004d",             "cmpi.b",  { "#{revive_5}", "AICounter(a5)" } },
		{ "6500 0026",                          "bcs.w",   { "_reviveStep" } },
		{ "002d 0080 000c",                     "ori.b",   { "#(1<<IF_HOSTILE)", "InteractFlags(a5)" } },
		{ "002d 0080 004c",                     "ori.b",   { "#(1<<IF_HOSTILE)", "InitInteractFlags(a5)" } },
		{ "3b6d 007e 003e",                     "move.w",  { "MaxHealth(a5)", "CurrentHealth(a5)" } },
		{ "48a7 0100",                          "movem.w", { "d7", "-(sp)" } },
		{ "4eb9 001a 440c",                     "jsr",     { "(j_RunEnemyAI_B).l" } },
		{ "4c9f 0080",                          "movem.w", { "(sp)+", "d7" } },
		{ "6000 fe2a",                          "bra.w",   { "_deadNext" } },
		{ "08ed 0002 0038",                     "bset",    { "#CF_DIED", "CombatFlags(a5)" } },
		{ "6000 fe20",                          "bra.w",   { "_deadNext" } },
	}, { { "tree_flag", "FLAG_" }, { "death_sound", "SND_" }, { "item_box_graphic", "SpriteB_" }, { "moneybag_graphic", "SpriteB_" }, { "loot_behaviour", "BHV_" }, { "duel_flag", "FLAG_" } } };
	return shape;
}

// LoadPlayerSpecialAnimation (code/sprites/playerspecialanim.asm)
const CodeShape::Shape& CollapseShape()
{
	static const CodeShape::Shape shape{ "LoadPlayerSpecialAnimation", "code/sprites/playerspecialanim.asm", L::COLLAPSE_CODE, {
		{ "4a39 00ff 1145",                     "tst.b",   { "(g_PlayerAnimation).l" } },
		{ "6700 01ae",                          "beq.w",   { "_done" } },
		{ "08f9 0000 00ff 540c",                "bset",    { "#IF_NO_ROTATE", "(Player_InteractFlags).l" } },
		{ "0239 007f 00ff 540a",                "andi.b",  { "#($FF-(1<<AC_FRAME_DIRTY))", "(Player_AnimCtrl).l" } },
		{ "1039 00ff 5404",                     "move.b",  { "(Player_RotationAndSize).l", "d0" } },
		{ "0600 0040",                          "addi.b",  { "#$40", "d0" } },
		{ "0200 0080",                          "andi.b",  { "#$80", "d0" } },
		{ "ea08",                               "lsr.b",   { "#5", "d0" } },
		{ "4880",                               "ext.w",   { "d0" } },
		{ "0640 {animation:w}",                 "addi.w",  { "#{animation}", "d0" } },
		{ "5239 00ff 1145",                     "addq.b",  { "#1", "(g_PlayerAnimation).l" } },
		{ "0c39 {stage_0:b} 00ff 1145",         "cmpi.b",  { "#{stage_0}", "(g_PlayerAnimation).l" } },
		{ "6618",                               "bne.s",   { "_chkStage2" } },
		{ "33c0 00ff 5424",                     "move.w",  { "d0", "(Player_AnimationIndex).l" } },
		{ "33fc {frame_0:w} 00ff 5426",         "move.w",  { "#{frame_0}", "(Player_AnimationFrame).l" } },
		{ "0039 0080 00ff 540a",                "ori.b",   { "#(1<<AC_FRAME_DIRTY)", "(Player_AnimCtrl).l" } },
		{ "4e75",                               "rts",     {  } },
		{ "0c39 {stage_1:b} 00ff 1145",         "cmpi.b",  { "#{stage_1}", "(g_PlayerAnimation).l" } },
		{ "6618",                               "bne.s",   { "_chkStage3" } },
		{ "33c0 00ff 5424",                     "move.w",  { "d0", "(Player_AnimationIndex).l" } },
		{ "33fc {frame_1:w} 00ff 5426",         "move.w",  { "#{frame_1}", "(Player_AnimationFrame).l" } },
		{ "0039 0080 00ff 540a",                "ori.b",   { "#(1<<AC_FRAME_DIRTY)", "(Player_AnimCtrl).l" } },
		{ "4e75",                               "rts",     {  } },
		{ "0c39 {stage_2:b} 00ff 1145",         "cmpi.b",  { "#{stage_2}", "(g_PlayerAnimation).l" } },
		{ "6618",                               "bne.s",   { "_chkStage4" } },
		{ "33c0 00ff 5424",                     "move.w",  { "d0", "(Player_AnimationIndex).l" } },
		{ "33fc {frame_2:w} 00ff 5426",         "move.w",  { "#{frame_2}", "(Player_AnimationFrame).l" } },
		{ "0039 0080 00ff 540a",                "ori.b",   { "#(1<<AC_FRAME_DIRTY)", "(Player_AnimCtrl).l" } },
		{ "4e75",                               "rts",     {  } },
		{ "0c39 {stage_3:b} 00ff 1145",         "cmpi.b",  { "#{stage_3}", "(g_PlayerAnimation).l" } },
		{ "6632",                               "bne.s",   { "_chkFaintEnd" } },
		{ "33c0 00ff 5424",                     "move.w",  { "d0", "(Player_AnimationIndex).l" } },
		{ "33fc {frame_3:w} 00ff 5426",         "move.w",  { "#{frame_3}", "(Player_AnimationFrame).l" } },
		{ "0039 0080 00ff 540a",                "ori.b",   { "#(1<<AC_FRAME_DIRTY)", "(Player_AnimCtrl).l" } },
		{ "0839 {duel_flag:f}",                 "testflag", { "{duel_flag}" } },
		{ "6710",                               "beq.s",   { "_stage4Done" } },
		{ "103c {duel_collapse_action:b}",      "move.b",  { "#{duel_collapse_action}", "d0" } },
		{ "6100 155c",                          "bsr.w",   { "ProcessDialogueScriptAction" } },
		{ "13fc {duel_resume:b} 00ff 1145",     "move.b",  { "#{duel_resume}", "(g_PlayerAnimation).l" } },
		{ "4e75",                               "rts",     {  } },
		{ "0c39 {end:b} 00ff 1145",             "cmpi.b",  { "#{end}", "(g_PlayerAnimation).l" } },
		{ "6600 00d4",                          "bne.w",   { "_done" } },
		{ "0839 {duel_flag:f}",                 "testflag", { "{duel_flag}" } },
		{ "6708",                               "beq.s",   { "OnFaint" } },
		{ "103c {duel_end_action:b}",           "move.b",  { "#{duel_end_action}", "d0" } },
		{ "6000 1534",                          "bra.w",   { "ProcessDialogueScriptAction" } },
	}, { { "duel_flag", "FLAG_" } } };
	return shape;
}

// OnFaint (code/sprites/playerspecialanim.asm)
const CodeShape::Shape& RescueTestShape()
{
	static const CodeShape::Shape shape{ "OnFaint", "code/sprites/playerspecialanim.asm", L::RESCUE_TEST_CODE, {
		{ "08b9 0000 00ff 540c",                "bclr",    { "#IF_NO_ROTATE", "(Player_InteractFlags).l" } },
		{ "0c79 {room:w} 00ff 1204",            "cmpi.w",  { "#{room}", "(g_CurrentRoom).l" } },
		{ "660c",                               "bne.s",   { "EkeEkeRecover" } },
		{ "0839 {done_flag:f}",                 "testflag", { "{done_flag}" } },
		{ "6700 00ae",                          "beq.w",   { "_massanRescue" } },
	}, { { "room", "ROOM_" }, { "done_flag", "FLAG_" } } };
	return shape;
}

// EkeEkeRecover (code/sprites/playerspecialanim.asm)
const CodeShape::Shape& ReviveShape()
{
	static const CodeShape::Shape shape{ "EkeEkeRecover", "code/sprites/playerspecialanim.asm", L::REVIVE_CODE, {
		{ "0839 {stall_flag:f}",                "testflag", { "{stall_flag}" } },
		{ "6600 009a",                          "bne.w",   { "_stall" } },
		{ "103c {item:b}",                      "move.b",  { "#{item}", "d0" } },
		{ "4eb9 0002 ????",                     "jsr",     { "(j_GetItemQtyAndMaxQty).l" } },
		{ "4a01",                               "tst.b",   { "d1" } },
		{ "6700 0080",                          "beq.w",   { "_death" } },
		{ "6b00 007c",                          "bmi.w",   { "_death" } },
		{ "5301",                               "subq.b",  { "#1", "d1" } },
		{ "4eb9 0002 ????",                     "jsr",     { "(j_CheckAndConsumeItem).l" } },
		{ "13fc {friday_0:b} 00ff 114b",        "move.b",  { "#{friday_0}", "(g_FridayAnimation1).l" } },
		{ "13fc {friday_1:b} 00ff 114d",        "move.b",  { "#{friday_1}", "(g_FridayAnimation2).l" } },
		{ "303c {wait:w}",                      "move.w",  { "#{wait}", "d0" } },
		{ "4eb9 0000 0278",                     "jsr",     { "(j_Sleep).l" } },
		{ "13fc {friday_2:b} 00ff 114d",        "move.b",  { "#{friday_2}", "(g_FridayAnimation2).l" } },
		{ "4eb9 0000 0272",                     "jsr",     { "(j_WaitUntilVBlank).l" } },
		{ "0c39 {friday_3:b} 00ff 114b",        "cmpi.b",  { "#{friday_3}", "(g_FridayAnimation1).l" } },
		{ "66f0",                               "bne.s",   { "_waitFriday" } },
		{ "13fc {friday_4:b} 00ff 114d",        "move.b",  { "#{friday_4}", "(g_FridayAnimation2).l" } },
		{ "41f9 00ff 5400",                     "lea",     { "(Player_X).l", "a0" } },
		{ "08e8 0007 000a",                     "bset",    { "#AC_FRAME_DIRTY", "AnimCtrl(a0)" } },
		{ "08e8 0007 0048",                     "bset",    { "#RF_LAYOUT_DIRTY", "RenderFlags(a0)" } },
		{ "4eb9 0000 03fe",                     "jsr",     { "(j_SetPlayerIdlePose).l" } },
		{ "4eb9 0000 03f8",                     "jsr",     { "(j_LoadSprites).l" } },
		{ "6100 ????",                          "bsr.w",   { "UpdateEkeEkeHUD" } },
		{ "4eb9 0000 0482",                     "jsr",     { "(j_EkeEkeHealthRecover).l" } },
		{ "4239 00ff 1145",                     "clr.b",   { "(g_PlayerAnimation).l" } },
		{ "13fc {hurt_timer:b} 00ff 1142",      "move.b",  { "#{hurt_timer}", "(g_PlayerHurtTimer).l" } },
		{ "4e75",                               "rts",     {  } },
		{ "4cdf 0001",                          "movem.l", { "(sp)+", "d0" } },
		{ "003c 0001",                          "ori",     { "#$01", "ccr" } },
		{ "4e75",                               "rts",     {  } },
		{ "5339 00ff 1145",                     "subq.b",  { "#1", "(g_PlayerAnimation).l" } },
		{ "4e75",                               "rts",     {  } },
		{ "4eb9 0000 03e6",                     "jsr",     { "(j_FadeOutToDarkness).l" } },
		{ "4239 00ff 1145",                     "clr.b",   { "(g_PlayerAnimation).l" } },
		{ "33fc {rescue_room:w} 00ff 1204",     "move.w",  { "#{rescue_room}", "(g_CurrentRoom).l" } },
		{ "33fc {rescue_room:w} 00ff 1206",     "move.w",  { "#{rescue_room}", "(g_OriginalRoom).l" } },
		{ "13fc {rescue_x:b} 00ff 5400",        "move.b",  { "#{rescue_x}", "(Player_X).l" } },
		{ "13fc {rescue_y:b} 00ff 5401",        "move.b",  { "#{rescue_y}", "(Player_Y).l" } },
		{ "08f9 0006 00ff 540c",                "bset",    { "#IF_NO_DRAW", "(Player_InteractFlags).l" } },
		{ "0239 003f 00ff 5404",                "andi.b",  { "#($FF-DIR_MASK)", "(Player_RotationAndSize).l" } },
		{ "0039 {rescue_facing:b} 00ff 5404",   "ori.b",   { "#{rescue_facing}", "(Player_RotationAndSize).l" } },
		{ "4200",                               "clr.b",   { "d0" } },
		{ "4eb9 0000 03da",                     "jsr",     { "(j_LoadRoom_0).l" } },
		{ "4eb9 0000 0410",                     "jsr",     { "(j_InitRoomDisplay).l" } },
		{ "13fc {rescue_friday_0:b} 00ff 114b", "move.b",  { "#{rescue_friday_0}", "(g_FridayAnimation1).l" } },
		{ "13fc {rescue_friday_1:b} 00ff 114d", "move.b",  { "#{rescue_friday_1}", "(g_FridayAnimation2).l" } },
	}, { { "stall_flag", "FLAG_" }, { "item", "ITM_" }, { "rescue_room", "ROOM_" }, { "rescue_facing", "DIR_" }, { "friday_0", "FRIDAY_" }, { "friday_1", "FRIDAY_" }, { "friday_2", "FRIDAY_" }, { "friday_3", "FRIDAY_" }, { "friday_4", "FRIDAY_" }, { "rescue_friday_0", "FRIDAY_" }, { "rescue_friday_1", "FRIDAY_" } } };
	return shape;
}

// EB_Loot (code/sprites/spritebehaviours.asm)
const CodeShape::Shape& LootPickupShape()
{
	static const CodeShape::Shape shape{ "EB_Loot", "code/sprites/spritebehaviours.asm", L::LOOT_PICKUP_CODE, {
		{ "4a2d 000a",                          "tst.b",   { "AnimCtrl(a5)" } },
		{ "6b00 ????",                          "bmi.w",   { "_lootRts" } },
		{ "302d 0014",                          "move.w",  { "CentreX(a5)", "d0" } },
		{ "3400",                               "move.w",  { "d0", "d2" } },
		{ "0440 {reach:w}",                     "subi.w",  { "#{reach}", "d0" } },
		{ "0642 {reach:w}",                     "addi.w",  { "#{reach}", "d2" } },
		{ "322d 0016",                          "move.w",  { "CentreY(a5)", "d1" } },
		{ "3601",                               "move.w",  { "d1", "d3" } },
		{ "0441 {reach:w}",                     "subi.w",  { "#{reach}", "d1" } },
		{ "0643 {reach:w}",                     "addi.w",  { "#{reach}", "d3" } },
		{ "382d 0054",                          "move.w",  { "HitBoxZEnd(a5)", "d4" } },
		{ "5244",                               "addq.w",  { "#1", "d4" } },
		{ "3a2d 0012",                          "move.w",  { "Z(a5)", "d5" } },
		{ "41f9 00ff 5400",                     "lea",     { "(Player_X).l", "a0" } },
		{ "7e0f",                               "moveq",   { "#15", "d7" } },
		{ "b068 0014",                          "cmp.w",   { "CentreX(a0)", "d0" } },
		{ "6200 ????",                          "bhi.w",   { "_lootNext" } },
		{ "b468 0014",                          "cmp.w",   { "CentreX(a0)", "d2" } },
		{ "6500 ????",                          "bcs.w",   { "_lootNext" } },
		{ "b268 0016",                          "cmp.w",   { "CentreY(a0)", "d1" } },
		{ "6200 ????",                          "bhi.w",   { "_lootNext" } },
		{ "b668 0016",                          "cmp.w",   { "CentreY(a0)", "d3" } },
		{ "6500 ????",                          "bcs.w",   { "_lootNext" } },
		{ "b868 0012",                          "cmp.w",   { "Z(a0)", "d4" } },
		{ "6500 ????",                          "bcs.w",   { "_lootNext" } },
		{ "ba68 0054",                          "cmp.w",   { "HitBoxZEnd(a0)", "d5" } },
		{ "6200 ????",                          "bhi.w",   { "_lootNext" } },
		{ "bbc8",                               "cmpa.l",  { "a0", "a5" } },
		{ "6700 ????",                          "beq.w",   { "_lootNext" } },
		{ "4a28 000c",                          "tst.b",   { "InteractFlags(a0)" } },
		{ "6b0a",                               "bmi.s",   { "_lootGive" } },
		{ "b1fc 00ff 5400",                     "cmpa.l",  { "#Player_X", "a0" } },
		{ "6600 ????",                          "bne.w",   { "_lootNext" } },
		{ "4240",                               "clr.w",   { "d0" } },
		{ "102d 0036",                          "move.b",  { "GoldOrChestContents(a5)", "d0" } },
		{ "????",                               "bne.s",   { "_lootGold" } },
		{ "4e40",                               "trap",    { "#$00" } },
		{ "{item_sound:w}",                     "dc.w",    { "{item_sound}" } },
		{ "b1fc 00ff 5400",                     "cmpa.l",  { "#Player_X", "a0" } },
		{ "6600 ????",                          "bne.w",   { "_lootDespawn" } },
		{ "102d 0077",                          "move.b",  { "ItemDrop(a5)", "d0" } },
		{ "4eb9 0002 ????",                     "jsr",     { "(j_GetItemQtyAndMaxQty).l" } },
		{ "5201",                               "addq.b",  { "#1", "d1" } },
		{ "6602",                               "bne.s",   { "_lootItem" } },
		{ "5201",                               "addq.b",  { "#1", "d1" } },
		{ "4eb9 0002 ????",                     "jsr",     { "(j_GetItem).l" } },
		{ "4880",                               "ext.w",   { "d0" } },
		{ "33c0 00ff 1196",                     "move.w",  { "d0", "(g_CurrentTextItem).l" } },
		{ "660c",                               "bne.s",   { "_lootMsg" } },
		{ "6100 e414",                          "bsr.w",   { "UpdateEkeEkeHUD" } },
		{ "6100 e0f2",                          "bsr.w",   { "MarkHUDForUpdate" } },
		{ "6100 e10a",                          "bsr.w",   { "RefreshHUD" } },
		{ "4eb9 0000 02a8",                     "jsr",     { "(j_FlushDMACopyQueue).l" } },
		{ "4eb9 0002 ????",                     "jsr",     { "(j_SetUpTextbox).l" } },
	}, { { "item_sound", "SND_" } } };
	return shape;
}

// EB_Loot (code/sprites/spritebehaviours.asm)
// SetSacredTreeCutFlag (maps/roomspriteflags.asm): the cut tree's place among the room's trees,
// the sprites before it drawn with the tree's sprite
const CodeShape::Shape& TreeCutShape()
{
	static const CodeShape::Shape shape{ "SetSacredTreeCutFlag", "code/maps/roomspriteflags.asm", L::TREE_CUT_CODE, {
		{ "41f9 00ff 5480",                     "lea",     { "(Sprite1_X).l", "a0" } },
		{ "4247",                               "clr.w",   { "d7" } },
		{ "0c10 00ff",                          "cmpi.b",  { "#$FF", "X(a0)" } },
		{ "6714",                               "beq.s",   { "_tcFindEntry" } },
		{ "bbc8",                               "cmpa.l",  { "a0", "a5" } },
		{ "6710",                               "beq.s",   { "_tcFindEntry" } },
		{ "0c28 {tree_graphic:b} 000b",         "cmpi.b",  { "#{tree_graphic}", "SpriteGraphic(a0)" } },
		{ "6602",                               "bne.s",   { "_tcNext" } },
		{ "5207",                               "addq.b",  { "#1", "d7" } },
		{ "41e8 0080",                          "lea",     { "SPRITE_SIZE(a0)", "a0" } },
		{ "60e6",                               "bra.s",   { "_tcCount" } },
	}, { { "tree_graphic", "SpriteB_" } } };
	return shape;
}

// FindTree (maps/roomspriteflags.asm): as the room loads, the trees already cut are counted by the
// same sprite (CheckSacredTreeFlags)
const CodeShape::Shape& FindTreeShape()
{
	static const CodeShape::Shape shape{ "FindTree", "code/maps/roomspriteflags.asm", L::FIND_TREE_CODE, {
		{ "48a7 0100",                          "movem.w", { "d7", "-(sp)" } },
		{ "4bf9 00ff 5480",                     "lea",     { "(Sprite1_X).l", "a5" } },
		{ "0c2d {tree_graphic:b} 000b",         "cmpi.b",  { "#{tree_graphic}", "SpriteGraphic(a5)" } },
		{ "6706",                               "beq.s",   { "_ftMatch" } },
		{ "4bed 0080",                          "lea",     { "SPRITE_SIZE(a5)", "a5" } },
		{ "60f2",                               "bra.s",   { "_ftScan" } },
		{ "51cf fff8",                          "dbf",     { "d7", "_ftSkip" } },
		{ "4c9f 0080",                          "movem.w", { "(sp)+", "d7" } },
		{ "4e75",                               "rts",     {} },
	}, { { "tree_graphic", "SpriteB_" } } };
	return shape;
}

const CodeShape::Shape& LootTimeShape()
{
	static const CodeShape::Shape shape{ "EB_Loot", "code/sprites/spritebehaviours.asm", L::LOOT_TIME_CODE, {
		{ "4eb9 0002 ????",                     "jsr",     { "(j_PrintString).l" } },
		{ "4eb9 0002 ????",                     "jsr",     { "(j_SetUpTextDisplay).l" } },
		{ "606c",                               "bra.s",   { "_lootDespawn" } },
		{ "4e40",                               "trap",    { "#$00" } },
		{ "{gold_sound:w}",                     "dc.w",    { "{gold_sound}" } },
		{ "b1fc 00ff 5400",                     "cmpa.l",  { "#Player_X", "a0" } },
		{ "670e",                               "beq.s",   { "_lootPlayerGold" } },
		{ "d128 0036",                          "add.b",   { "d0", "GoldOrChestContents(a0)" } },
		{ "645a",                               "bcc.s",   { "_lootDespawn" } },
		{ "117c {gold_cap:b} 0036",             "move.b",  { "#{gold_cap}", "GoldOrChestContents(a0)" } },
		{ "6052",                               "bra.s",   { "_lootDespawn" } },
		{ "4eb9 0001 0328",                     "jsr",     { "(j_AddGold).l" } },
		{ "604a",                               "bra.s",   { "_lootDespawn" } },
		{ "41e8 0080",                          "lea",     { "SPRITE_SIZE(a0)", "a0" } },
		{ "4a10",                               "tst.b",   { "(a0)" } },
		{ "5bcf ????",                          "dbmi",    { "d7", "_lootLoop" } },
		{ "526d 003e",                          "addq.w",  { "#1", "CurrentHealth(a5)" } },
		{ "302d 003e",                          "move.w",  { "CurrentHealth(a5)", "d0" } },
		{ "0c40 {blink:w}",                     "cmpi.w",  { "#{blink}", "d0" } },
		{ "6538",                               "bcs.s",   { "_lootRts" } },
		{ "08ad 0006 000c",                     "bclr",    { "#IF_NO_DRAW", "InteractFlags(a5)" } },
		{ "3200",                               "move.w",  { "d0", "d1" } },
		{ "0201 {blink_mask:b}",                "andi.b",  { "#{blink_mask}", "d1" } },
		{ "6606",                               "bne.s",   { "_lootBlink2" } },
		{ "08ed 0006 000c",                     "bset",    { "#IF_NO_DRAW", "InteractFlags(a5)" } },
		{ "0c40 {fast_blink:w}",                "cmpi.w",  { "#{fast_blink}", "d0" } },
		{ "6512",                               "bcs.s",   { "_lootExpire" } },
		{ "3200",                               "move.w",  { "d0", "d1" } },
		{ "0201 0001",                          "andi.b",  { "#$01", "d1" } },
		{ "e419",                               "ror.b",   { "#2", "d1" } },
		{ "022d 00bf 000c",                     "andi.b",  { "#($FF-(1<<IF_NO_DRAW))", "InteractFlags(a5)" } },
		{ "832d 000c",                          "or.b",    { "d1", "InteractFlags(a5)" } },
		{ "0c40 {expire:w}",                    "cmpi.w",  { "#{expire}", "d0" } },
		{ "6506",                               "bcs.s",   { "_lootRts" } },
		{ "4eb9 001a 4408",                     "jsr",     { "(j_MoveSpriteOffscreen).l" } },
		{ "4e75",                               "rts",     {  } },
	}, { { "gold_sound", "SND_" } } };
	return shape;
}

// HandleLava (code/gamelogic/floortypes.asm)
const CodeShape::Shape& LavaDamageShape()
{
	static const CodeShape::Shape shape{ "HandleLava", "code/gamelogic/floortypes.asm", L::LAVA_DAMAGE_CODE, {
		{ "0c39 {blocked_by:b} 00ff 1150",      "cmpi.b",  { "#{blocked_by}", "(g_EquippedBoots).l" } },
		{ "6730",                               "beq.s",   { "_floorDmgDone" } },
		{ "323c {strength:w}",                  "move.w",  { "#{strength}", "d1" } },
		{ "600e",                               "bra.s",   { "_floorDamage" } },
	}, { { "blocked_by", "ITM_" } } };
	return shape;
}

// HandleFloorSpikes (code/gamelogic/floortypes.asm)
const CodeShape::Shape& SpikesDamageShape()
{
	static const CodeShape::Shape shape{ "HandleFloorSpikes", "code/gamelogic/floortypes.asm", L::SPIKES_DAMAGE_CODE, {
		{ "0c39 {blocked_by:b} 00ff 1150",      "cmpi.b",  { "#{blocked_by}", "(g_EquippedBoots).l" } },
		{ "6720",                               "beq.s",   { "_floorDmgDone" } },
	}, { { "blocked_by", "ITM_" } } };
	return shape;
}

// HandleFloorSwamp (code/gamelogic/floortypes.asm)
const CodeShape::Shape& SwampDamageShape()
{
	static const CodeShape::Shape shape{ "HandleFloorSwamp", "code/gamelogic/floortypes.asm", L::SWAMP_DAMAGE_CODE, {
		{ "323c {strength:w}",                  "move.w",  { "#{strength}", "d1" } },
		{ "6100 0216",                          "bsr.w",   { "_chkStandingOnFloor" } },
		{ "6416",                               "bcc.s",   { "_floorDmgDone" } },
		{ "4a39 00ff 1142",                     "tst.b",   { "(g_PlayerHurtTimer).l" } },
		{ "660e",                               "bne.s",   { "_floorDmgDone" } },
		{ "13fc 0080 00ff 1143",                "move.b",  { "#$80", "(g_PlayerPendingHit).l" } },
		{ "33c1 00ff 543c",                     "move.w",  { "d1", "(Player_AttackStrength).l" } },
		{ "4e75",                               "rts",     {  } },
	}, {  } };
	return shape;
}

// HandleIceNE..NW's boots test (code/gamelogic/floortypes.asm), way NE, SE, SW or NW: the beq.s
// skips to the handler's rts (_ice<way>Done). The rest of the handler (tst.w to rts) is the input
// playback's (SpriteData.cpp's IceShape: uses.ice), a region of its own.
CodeShape::Shape IceBootsShape(const std::string& way, const std::string& address)
{
	return CodeShape::Shape{ "HandleIce" + way, "code/gamelogic/floortypes.asm", address, {
		{ "0c39 {blocked_by:b} 00ff 1150",      "cmpi.b",  { "#{blocked_by}", "(g_EquippedBoots).l" } },
		{ "6712",                               "beq.s",   { "_ice" + way + "Done" } },
	}, { { "blocked_by", "ITM_" } } };
}

// NE, SE, SW and NW, as SpriteData::PhysicsRules::ice holds them
const std::array<CodeShape::Shape, 4>& IceBootsShapes()
{
	static const std::array<CodeShape::Shape, 4> shapes = { IceBootsShape("NE", L::ICE_NE_BOOTS_CODE),
		IceBootsShape("SE", L::ICE_SE_BOOTS_CODE), IceBootsShape("SW", L::ICE_SW_BOOTS_CODE), IceBootsShape("NW", L::ICE_NW_BOOTS_CODE) };
	return shapes;
}

// FloorTypeDispatch (code/gamelogic/floortypes.asm)
const CodeShape::Shape& FloorDispatchShape()
{
	static const CodeShape::Shape shape{ "FloorTypeDispatch", "code/gamelogic/floortypes.asm", L::FLOOR_DISPATCH_CODE, {
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
		{ "6000 ????",                          "bra.w",   { "*" } },
	}, {  } };
	return shape;
}

// A value of combat.yaml: section.key, the operands holding it (one, or a list's), and whether
// it may change (not the code's structure). A value is its operand's plus offset (a dbf's count,
// one less than the times it runs), and at most maximum, if one is given (what the RAM holds).
// same: a second routine whose operands of the same names hold the same values (the code reads as
// known only if they do, and a change is written to both).
struct CombatField
{
	const char* section;
	const char* key;
	const CodeShape::Shape& (*shape)();
	std::vector<const char*> operands;
	bool writable;
	int64_t offset = 0;
	std::optional<int64_t> maximum = std::nullopt;
	const CodeShape::Shape& (*same)() = nullptr;
};

// The sprite slots after the player's (Sprite1 to Sprite15, ram.inc): FindFreeSpriteSlot can search
// no more without running past the sprite table
constexpr int64_t SPRITE_SLOTS = 15;

// The sword boosts: ChargedSwordBoost's words, which the damage constants hold
// (SpriteData::GetDamageConstants), by g_ChargedSword - 1
const std::vector<const char*> BOOST_CONSTANTS = { "MAGIC_SWORD_BOOST", "ICE_SWORD_BOOST", "THUNDER_SWORD_BOOST", "GAIA_SWORD_BOOST" };
const char* const CHARGED_SECTION = "charged";
const char* const BOOST_KEY = "boost";
// status.confusion: by the pad's direction bits (UP 1, DOWN 2, LEFT 4, RIGHT 8), those whose
// handler HandleDirectionalControl's confused half branches to (0: _noMove's, none), read from
// the table's branches: the code's structure, read-only
const char* const CONFUSION_KEY = "confusion";
constexpr std::size_t CONTROL_DIRECTIONS = 16;

// The confusion from the table's 32 targets (each an address, or the asm's label): each confused
// entry's, the first normal entry that branches to the same place
template <class Target> std::vector<int64_t> ConfusionFromTargets(const std::vector<Target>& targets)
{
	if (targets.size() != CONTROL_DIRECTIONS * 2)
	{
		throw std::runtime_error("HandleDirectionalControl doesn't hold 32 branches");
	}
	std::vector<int64_t> confusion;
	for (std::size_t i = 0; i < CONTROL_DIRECTIONS; ++i)
	{
		const auto same = std::find(targets.cbegin(), targets.cbegin() + CONTROL_DIRECTIONS, targets[CONTROL_DIRECTIONS + i]);
		if (same == targets.cbegin() + CONTROL_DIRECTIONS)
		{
			throw std::runtime_error(StrPrintf("HandleDirectionalControl's confused entry %zu branches to no direction's handler", i));
		}
		confusion.push_back(same - targets.cbegin());
	}
	return confusion;
}

std::vector<int64_t> ReadConfusionRom(const Rom& rom)
{
	CodeShape::ReadRom(rom, DirectionalControlShape());
	const uint32_t table = CodeShape::Detail::Address(rom, DirectionalControlShape());
	std::vector<uint32_t> targets;
	for (std::size_t i = 0; i < CONTROL_DIRECTIONS * 2; ++i)
	{
		const uint32_t at = static_cast<uint32_t>(table + i * 4);
		targets.push_back(static_cast<uint32_t>(at + 2 + static_cast<int16_t>(rom.read<uint16_t>(at + 2))));
	}
	return ConfusionFromTargets(targets);
}

// The asm's: each branch's label; the last's "*+4" (the instruction after it) the label of the
// rts after the table (_noMove)
std::vector<int64_t> ReadConfusionAsm(const std::vector<std::string>& lines, const CodeShape::Defines& defines)
{
	const auto code = CodeShape::FindAsm(lines, DirectionalControlShape(), defines);
	std::string after;
	for (std::size_t i = code.back().line; i-- > code[code.size() - 2].line && after.empty();)
	{
		const std::size_t colon = lines[i].find(':');
		if (!lines[i].empty() && lines[i].front() != ';' && !std::isspace(static_cast<unsigned char>(lines[i].front())) &&
			colon != std::string::npos)
		{
			after = lines[i].substr(0, colon);
		}
	}
	std::vector<std::string> targets;
	for (std::size_t i = 0; i + 1 < code.size(); ++i)
	{
		const std::string& target = code[i].operands.front();
		if (target == "*+4" && i + 2 != code.size())
		{
			throw std::runtime_error("HandleDirectionalControl has a branch into itself");
		}
		targets.push_back(target == "*+4" ? (after.empty() ? std::string("*+4") : after) : target);
	}
	return ConfusionFromTargets(targets);
}

const std::vector<CombatField>& CombatFields()
{
	static const std::vector<CombatField> fields = {
		{ "enemy_stats", "invincible_health", EnemyStatsShape, { "invincible_health" }, true },
		{ "enemy_stats", "defence_shift", EnemyStatsShape, { "defence_shift" }, true },
		{ "enemy_stats", "attack_mask", EnemyStatsShape, { "attack_mask" }, false },
		{ "enemy_stats", "attack_shift", EnemyStatsShape, { "attack_shift" }, false },
		{ "player_damage", "spread", EnemyAttackShape, { "spread" }, true },
		{ "player_damage", "paralysis_clear_chance", ParalysisChanceShape, { "paralysis_chance_0", "paralysis_chance_1", "paralysis_chance_2" }, true },
		{ "player_damage", "hurt_timer_start", PlayerHitShape, { "hurt_timer_start" }, true },
		{ "player_damage", "hurt_no_rotate", PlayerDeathShape, { "hurt_no_rotate" }, true },
		{ "player_damage", "hurt_recover", PlayerDeathShape, { "hurt_recover" }, true },
		{ "player_damage", "hurt_end", PlayerDeathShape, { "hurt_end" }, true },
		{ "player_damage", "hurt_flicker_mask", PlayerDeathShape, { "hurt_flicker_mask" }, false },
		{ "player_damage", "hit_sound", PlayerHitShape, { "hit_sound" }, true },
		{ "player_damage", "pose_away", DamagePoseShape, { "pose_away" }, true },
		{ "player_damage", "pose_towards", DamagePoseShape, { "pose_towards" }, true },
		{ "death", "sound", DeathSoundShape, { "death_sound" }, true },
		{ "game_over", "sound", GameOverShape, { "sound" }, true },
		{ "game_over", "wait", GameOverShape, { "wait" }, true },
		{ "player_attack", "max_health_shift", PlayerAttackShape, { "max_health_shift" }, true },
		{ "player_attack", "minimum", PlayerAttackShape, { "minimum" }, true },
		{ "player_attack", "spread", PlayerAttackShape, { "spread" }, true },
		{ "sweep", "box_side_a", SweepShape, { "box_side_a_0", "box_side_a_1", "box_side_a_2", "box_side_a_3" }, true },
		{ "sweep", "box_wide", SweepShape, { "box_wide_0", "box_wide_1", "box_wide_2", "box_wide_3" }, true },
		{ "sweep", "box_side_b", SweepShape, { "box_side_b_0", "box_side_b_1", "box_side_b_2", "box_side_b_3" }, true },
		{ "sweep", "z_reach", SweepShape, { "z_reach" }, true },
		{ "sweep", "clink_flag", SweepShape, { "clink_flag" }, true },
		{ "sweep", "clink_sound", SweepShape, { "clink_sound" }, true },
		{ "sweep", "knockback", SweepShape, { "knockback_nw", "knockback_ne", "knockback_sw", "knockback_se" }, true },
		{ "sweep", "ghost_graphic", SweepShape, { "ghost_graphic" }, true },
		{ "sweep", "ghost_behaviour", SweepShape, { "ghost_behaviour" }, true },
		{ "sweep", "gola_graphic", SweepShape, { "gola_graphic" }, true },
		{ "sweep", "gola_behaviour", SweepShape, { "gola_behaviour" }, true },
		{ "sweep", "hit_sound", SweepShape, { "hit_sound" }, true },
		{ "charged", "release_frame", SweepShape, { "release_frame" }, true },
		{ "charged", "boost", nullptr, {}, true },
		{ "charged", "projectile_sword", SweepShape, { "projectile_sword" }, true },
		{ "charged", "quake_sword", SweepShape, { "quake_sword" }, true },
		{ "charged", "statue_sword", SweepShape, { "statue_sword" }, true },
		{ "charged", "hit_effect_swords", HitEffectShape, { "effect_sword_0", "effect_sword_1", "effect_sword_2" }, true },
		{ "charged", "hit_effect_bits", HitEffectShape, { "effect_bit_0", "effect_bit_1", "effect_bit_2" }, false },
		{ "charged", "projectile_x", MarkDeadShape, { "projectile_x" }, true },
		{ "charged", "projectile_y", MarkDeadShape, { "projectile_y" }, true },
		{ "charged", "projectile_z", MarkDeadShape, { "projectile_z" }, true },
		{ "charged", "projectile_d2", MarkDeadShape, { "projectile_d2" }, true },
		{ "charged", "projectile_tiles", MarkDeadShape, { "projectile_tiles" }, true },
		{ "charged", "projectile_behaviour", MarkDeadShape, { "projectile_behaviour" }, true },
		{ "charged", "projectile_speed", MarkDeadShape, { "projectile_speed" }, true },
		{ "charged", "quake_knockback", QuakeShape, { "knockback" }, true },
		{ "charged", "quake_room", QuakeShape, { "statue_room" }, true },
		{ "charged", "projectile_hitstun", ProjectileHitShape, { "hitstun" }, true },
		{ "charged", "projectile_hit_sound", ProjectileHitShape, { "hit_sound" }, true },
		{ "enemy_death", "duel_flag_byte", EnemyDeathShape, { "duel_flag_byte" }, true },
		{ "enemy_death", "scripted_flag", EnemyDeathShape, { "duel_flag" }, true },
		{ "enemy_death", "tree_flag", EnemyDeathShape, { "tree_flag" }, true },
		{ "enemy_death", "respawn_health", EnemyDeathShape, { "respawn_health" }, true },
		{ "enemy_death", "sound", EnemyDeathShape, { "death_sound" }, true },
		{ "enemy_death", "revive_type", MarkDeadShape, { "revive_type" }, true },
		{ "enemy_death", "revive_range", MarkDeadShape, { "revive_range" }, true },
		{ "enemy_death", "revive_below", MarkDeadShape, { "revive_below" }, true },
		{ "enemy_death", "tree_graphic", TreeCutShape, { "tree_graphic" }, true, 0, std::nullopt, FindTreeShape },
		{ "enemy_death", "revive_stages", EnemyDeathShape, { "revive_0", "revive_1", "revive_2", "revive_3", "revive_4", "revive_5" }, true },
		{ "loot", "item_box_graphic", EnemyDeathShape, { "item_box_graphic" }, true },
		{ "loot", "item_box_dialogue", EnemyDeathShape, { "item_box_dialogue" }, true },
		{ "loot", "moneybag_graphic", EnemyDeathShape, { "moneybag_graphic" }, true },
		{ "loot", "moneybag_dialogue", EnemyDeathShape, { "moneybag_dialogue" }, true },
		{ "loot", "behaviour", EnemyDeathShape, { "loot_behaviour" }, true },
		{ "loot", "tall_height", EnemyDeathShape, { "tall_height" }, true },
		{ "loot", "drop_z", EnemyDeathShape, { "drop_z" }, true },
		{ "loot", "drop_size", EnemyDeathShape, { "drop_size" }, true },
		{ "loot", "drop_height", EnemyDeathShape, { "drop_height" }, true },
		{ "loot", "reach", LootPickupShape, { "reach" }, true },
		{ "loot", "item_sound", LootPickupShape, { "item_sound" }, true },
		{ "loot", "gold_sound", LootTimeShape, { "gold_sound" }, true },
		{ "loot", "gold_cap", LootTimeShape, { "gold_cap" }, true },
		{ "loot", "blink", LootTimeShape, { "blink" }, true },
		{ "loot", "blink_mask", LootTimeShape, { "blink_mask" }, false },
		{ "loot", "fast_blink", LootTimeShape, { "fast_blink" }, true },
		{ "loot", "expire", LootTimeShape, { "expire" }, true },
		{ "faint", "animation", CollapseShape, { "animation" }, true },
		{ "faint", "stages", CollapseShape, { "stage_0", "stage_1", "stage_2", "stage_3" }, true },
		{ "faint", "frames", CollapseShape, { "frame_0", "frame_1", "frame_2", "frame_3" }, true },
		{ "faint", "end", CollapseShape, { "end" }, true },
		{ "faint", "duel_flag", CollapseShape, { "duel_flag" }, true },
		{ "faint", "duel_collapse_action", CollapseShape, { "duel_collapse_action" }, true },
		{ "faint", "duel_resume", CollapseShape, { "duel_resume" }, true },
		{ "faint", "duel_end_action", CollapseShape, { "duel_end_action" }, true },
		{ "faint", "rescue_test_room", RescueTestShape, { "room" }, true },
		{ "faint", "rescue_done_flag", RescueTestShape, { "done_flag" }, true },
		{ "faint", "stall_flag", ReviveShape, { "stall_flag" }, true },
		{ "faint", "revive_item", ReviveShape, { "item" }, true },
		{ "faint", "revive_wait", ReviveShape, { "wait" }, true },
		{ "faint", "revive_hurt_timer", ReviveShape, { "hurt_timer" }, true },
		{ "faint", "revive_friday", ReviveShape, { "friday_0", "friday_1", "friday_2", "friday_3", "friday_4" }, true },
		{ "faint", "rescue_room", ReviveShape, { "rescue_room" }, true },
		{ "faint", "rescue_x", ReviveShape, { "rescue_x" }, true },
		{ "faint", "rescue_y", ReviveShape, { "rescue_y" }, true },
		{ "faint", "rescue_facing", ReviveShape, { "rescue_facing" }, true },
		{ "faint", "rescue_friday", ReviveShape, { "rescue_friday_0", "rescue_friday_1" }, true },
		{ "spawn", "slots", FreeSlotShape, { "last_slot" }, true, 1, SPRITE_SLOTS },
		{ "spawn", "projectile_types", ProjectileSpawnShape, { "projectile_type_1", "projectile_type_2", "projectile_type_3" }, true },
		{ "spawn", "projectile_z", ProjectileSpawnShape, { "projectile_z" }, true },
		{ "spawn", "projectile_tiles", ProjectileSpawnShape, { "projectile_tiles" }, true },
		{ "spawn", "projectile_behaviour", ProjectileSpawnShape, { "projectile_behaviour" }, true },
		{ "spawn", "projectile_speed", ProjectileSpawnShape, { "projectile_speed" }, true },
		{ "teleport", "spread", TeleportBesideShape, { "spread" }, true },
		{ "teleport", "near", TeleportBesideShape, { "near" }, true },
		{ "teleport", "side_odds", TeleportBesideShape, { "side_odds" }, true },
		{ "teleport", "axis_odds", TeleportBesideShape, { "axis_odds" }, true },
		{ "teleport", "fail_z", TeleportBesideShape, { "fail_z" }, true },
		{ "teleport", "fail_z_end", TeleportBesideShape, { "fail_z_end" }, true },
		{ "contact", "burn_types", ContactDamageShape, { "burn_type_1", "burn_type_2", "burn_type_3" }, true },
		{ "contact", "burn_bit", ContactDamageShape, { "burn_bit" }, true, 0, 7 },
		{ "contact", "pass_type", ContactDamageShape, { "pass_type" }, true },
		{ "contact", "z_pass_type", ZMoveCollisionShape, { "z_pass_type" }, true }, // (CB12B)
		{ "sword_effect", "magic_item", SwordEffectShape, { "magic_item" }, true },
		{ "sword_effect", "thunder_item", SwordEffectShape, { "thunder_item" }, true },
		{ "sword_effect", "gfx_items", SwordGfxShape, { "gfx_magic", "gfx_thunder", "gfx_gaia", "gfx_ice" }, true },
		{ "sword_effect", "overlay_player_tiles", HitOverlayShape, { "player_tiles" }, true },
		{ "sword_effect", "overlay_enemy_tiles", HitOverlayShape, { "enemy_tiles" }, true },
		{ "sword_effect", "overlay_flicker_step", HitOverlayShape, { "flicker_step" }, true },
		{ "sword_effect", "overlay_left", HitOverlayShape, { "left" }, true },
		{ "sword_effect", "overlay_up", HitOverlayShape, { "up" }, true },
		{ "sword_effect", "overlay_low_up", HitOverlayShape, { "low_up" }, true },
		{ "screen_shake", "passes", ScreenShakeShape, { "passes" }, true, 1 },
		{ "screen_shake", "amplitude", ScreenShakeShape, { "amplitude" }, true },
		{ "screen_shake", "steps", ScreenShakeShape, { "steps" }, true, 1 },
		{ "screen_shake", "decay", ScreenShakeShape, { "decay" }, true },
		{ "quake", "sword", GaiaEffectShape, { "gaia_item" }, true },
		{ "quake", "rumble_sound", GaiaEffectShape, { "rumble_sound" }, true },
		{ "quake", "debris_entries", RunQuakeShape, { "debris_scan" }, false, 1 },
		{ "quake", "debris_max", RunQuakeShape, { "debris_max" }, true, 1 },
		{ "quake", "rock_tile", QuakeDebrisInitShape, { "rock_tile" }, true },
		{ "quake", "rock_step", QuakeDebrisInitShape, { "rock_step" }, true },
		{ "quake", "rock_count", QuakeDebrisInitShape, { "rock_count" }, true },
		{ "quake", "rock_back", QuakeDebrisInitShape, { "rock_back" }, true },
		{ "quake", "y_range", QuakeDebrisInitShape, { "y_range" }, true },
		{ "quake", "y_above", QuakeDebrisInitShape, { "y_above" }, true },
		{ "quake", "x_range", QuakeDebrisInitShape, { "x_range" }, true },
		{ "quake", "x_left", QuakeDebrisInitShape, { "x_left" }, true },
		{ "quake", "wave_start", QuakeDebrisInitShape, { "wave_start" }, true },
		{ "quake", "shake", QuakeDebrisInitShape, { "shake" }, true },
		{ "quake", "fall_tiles", QuakeDebrisShape, { "fall_tile_0", "fall_tile_1" }, true },
		{ "quake", "fall", QuakeDebrisShape, { "fall_0", "fall_1", "fall_2" }, true },
		{ "quake", "bottom", QuakeDebrisShape, { "bottom" }, true },
		{ "quake", "waves", QuakeDebrisShape, { "waves" }, true },
		{ "quake", "recycle_y", QuakeDebrisShape, { "recycle_y" }, true },
		{ "quake", "recycle_x_range", QuakeDebrisShape, { "recycle_x_range" }, true },
		{ "quake", "recycle_x_left", QuakeDebrisShape, { "recycle_x_left" }, true },
		{ "quake", "wave_end", QuakeDebrisShape, { "wave_end" }, true },
		{ "quake", "wave_restart", QuakeDebrisShape, { "wave_restart" }, true },
		{ "status", "sound", StatusAddShape, { "sound" }, true },
		{ "status", "poison_hits", StatusAddShape, { "poison_hits" }, true },
		{ "status", "paralysis_time", StatusAddShape, { "paralysis_time" }, true },
		{ "status", "poison_paralysis_ward_item", StatusAddShape, { "paralysis_ward_item" }, true },
		{ "status", "ailment_ward_item", StatusAddShape, { "ailment_ward_item" }, true },
		{ "status", "skip_anim_ctrl", StatusUpdateShape, { "skip_anim_ctrl" }, true },
		{ "status", "poison_step_mask", StatusUpdateShape, { "poison_step_mask" }, false },
		{ "status", "poison_damage", StatusUpdateShape, { "poison_damage" }, true },
		{ "status", "poison_flash_colour", StatusUpdateShape, { "poison_flash_colour" }, true },
		{ "status", "healing_boots_item", StatusUpdateShape, { "healing_boots_item" }, true },
		{ "status", "healing_boots_health", StatusUpdateShape, { "healing_boots_health" }, true },
		{ "status", "icon_left", StatusIconShape, { "icon_left" }, true },
		{ "status", "icon_up", StatusIconShape, { "icon_up" }, true },
		{ "status", "icon_period_mask", StatusGfxShape, { "period_mask" }, false },
		{ "status", "icon_frame_mask", StatusGfxShape, { "frame_mask" }, false },
		{ "status", "curse_icon_frame_mask", StatusGfxShape, { "curse_frame_mask" }, false },
		{ "status", "confusion", nullptr, {}, false },
		{ "controller_read", "d6_start", ProjectSpritesShape, { "d6_start" }, false },
		{ "controller_read", "d6_step", ProjectSpritesShape, { "d6_step" }, false },
		{ "controller_read", "slots", ProjectSpritesShape, { "last_slot" }, false, 1 },
	};
	return fields;
}

// The combat shapes, each once, with their RomOffsets labels
const std::vector<const CodeShape::Shape*>& CombatShapes()
{
	static const std::vector<const CodeShape::Shape*> shapes = [] {
		std::vector<const CodeShape::Shape*> list;
		for (const auto& field : CombatFields())
		{
			for (const auto get : { field.shape, field.same })
			{
				if (get && std::find(list.cbegin(), list.cend(), &get()) == list.cend())
				{
					list.push_back(&get());
				}
			}
		}
		// Every operand is some field's (a check of the table above)
		for (const auto* shape : list)
		{
			for (const auto& [name, kind] : CodeShape::Detail::Kinds(*shape))
			{
				const bool held = std::any_of(CombatFields().cbegin(), CombatFields().cend(), [&](const CombatField& f)
					{
						return ((f.shape && &f.shape() == shape) || (f.same && &f.same() == shape)) && std::find_if(f.operands.cbegin(), f.operands.cend(),
							[&](const char* o) { return name == o; }) != f.operands.cend();
					});
				if (!held)
				{
					throw std::logic_error("combat shape " + shape->routine + "'s operand " + name + " isn't a field's");
				}
			}
		}
		return list;
	}();
	return shapes;
}

using ShapeValues = std::map<std::string, CodeShape::Values>; // By the shape's address label

// The lines a shape is matched against: the routine's, with the labels of the data lines in it
// ("_AttackBoxWide: dc.w ...", which AsmSource::FindRoutine skips as labels) blanked, so that the
// data is matched as code and its operands keep their places. RestoreDataLabels puts them back.
std::vector<std::string> BlankDataLabels(const std::vector<std::string>& lines)
{
	std::vector<std::string> blanked = lines;
	for (auto& text : blanked)
	{
		const std::size_t colon = text.find(':');
		if (text.empty() || text.front() != '_' || colon == std::string::npos || text.find_first_of(" \t;") < colon)
		{
			continue;
		}
		const std::size_t mnemonic = text.find_first_not_of(" \t", colon + 1);
		if (mnemonic != std::string::npos && mnemonic > colon + 1 && text.compare(mnemonic, 3, "dc.") == 0)
		{
			text = std::string(colon + 1, ' ') + text.substr(colon + 1);
		}
	}
	return blanked;
}

void RestoreDataLabels(const std::vector<std::string>& original, std::vector<std::string>& blanked)
{
	for (std::size_t i = 0; i < original.size() && i < blanked.size(); ++i)
	{
		const std::size_t colon = original[i].find(':');
		if (original[i] != blanked[i] && !original[i].empty() && original[i].front() == '_' && colon != std::string::npos &&
			blanked[i].compare(0, colon + 1, std::string(colon + 1, ' ')) == 0)
		{
			blanked[i] = original[i].substr(0, colon + 1) + blanked[i].substr(colon + 1);
		}
	}
}

CodeShape::Values ReadAsmShape(const std::filesystem::path& base, const CodeShape::Shape& shape, const CodeShape::Defines& defines,
	std::map<std::string, std::vector<std::string>>& files)
{
	auto found = files.find(shape.file);
	if (found == files.end())
	{
		found = files.emplace(shape.file, BlankDataLabels(AsmSource::ReadLines(base / shape.file))).first;
	}
	return CodeShape::ReadAsm(found->second, shape, defines);
}

// Writes the shapes' changed operands into their files (each in dir if it is there already, or
// else the project's at base), a file at a time
bool WriteAsmShapes(const std::filesystem::path& dir, const std::filesystem::path& base, const std::vector<const CodeShape::Shape*>& shapes,
	const ShapeValues& values, const ShapeValues& orig, const CodeShape::Defines& defines)
{
	std::map<std::string, std::vector<const CodeShape::Shape*>> by_file;
	for (const auto* shape : shapes)
	{
		by_file[shape->file].push_back(shape);
	}
	bool ok = true;
	for (const auto& [file, list] : by_file)
	{
		const bool unchanged = std::all_of(list.cbegin(), list.cend(), [&](const CodeShape::Shape* s) { return values.at(s->address) == orig.at(s->address); });
		ok = CodeShape::PatchAsmFile(dir, base, file, unchanged, [&](std::vector<std::string>& lines)
			{
				auto blanked = BlankDataLabels(lines);
				bool changed = false;
				for (const auto* shape : list)
				{
					changed = CodeShape::WriteAsm(blanked, *shape, values.at(shape->address), defines) || changed;
				}
				RestoreDataLabels(lines, blanked);
				lines = blanked;
				return changed;
			}) && ok;
	}
	return ok;
}

// What an operand of this kind can hold
bool Holds(char kind, int64_t value)
{
	switch (kind)
	{
	case 'c': case 'b': return value >= 0 && value <= 0xFF;
	case 'w': return value >= 0 && value <= 0xFFFF;
	case 'l': return value >= 0 && value <= 0xFFFFFFFFLL;
	case 'q': return value >= 1 && value <= 8;
	case 'a': return value >= 0 && value < CodeShape::FLAG_BYTES_ADDRESSABLE;
	case 'f': return value >= 0 && value < CodeShape::FLAG_BYTES_ADDRESSABLE * 8;
	default: return false;
	}
}

SpriteData::CombatRules RulesFromValues(const ShapeValues& values, const std::map<std::string, uint16_t>& damage_constants,
	const std::vector<int64_t>& confusion)
{
	SpriteData::CombatRules rules;
	for (const auto& field : CombatFields())
	{
		SpriteData::CombatRules::Value v{ field.section, field.key, {}, field.writable };
		if (!field.shape && std::string(field.key) == CONFUSION_KEY)
		{
			v.values = confusion;
		}
		else if (!field.shape)
		{
			for (const char* name : BOOST_CONSTANTS)
			{
				const auto found = damage_constants.find(name);
				if (found == damage_constants.cend())
				{
					throw std::runtime_error(std::string("the damage constants lack ") + name);
				}
				v.values.push_back(found->second);
			}
		}
		else
		{
			const auto& shape_values = values.at(field.shape().address);
			for (const char* name : field.operands)
			{
				v.values.push_back(shape_values.at(name) + field.offset);
				if (field.same && values.at(field.same().address).at(name) != shape_values.at(name))
				{
					throw std::runtime_error(field.shape().routine + " and " + field.same().routine + " hold different values of " +
						field.section + '.' + field.key);
				}
			}
		}
		rules.values.push_back(v);
	}
	return rules;
}

// The shapes' operands as the rules give them
ShapeValues ValuesFromRules(const SpriteData::CombatRules& rules)
{
	ShapeValues values;
	for (const auto& field : CombatFields())
	{
		if (!field.shape)
		{
			continue;
		}
		const auto* v = rules.Find(field.section, field.key);
		for (std::size_t i = 0; v && i < field.operands.size() && i < v->size(); ++i)
		{
			values[field.shape().address][field.operands[i]] = (*v)[i] - field.offset;
			if (field.same)
			{
				values[field.same().address][field.operands[i]] = (*v)[i] - field.offset;
			}
		}
	}
	return values;
}

std::string HexText(int64_t value)
{
	return StrPrintf("0x%llX", static_cast<unsigned long long>(value));
}

} // namespace

const std::vector<int64_t>* SpriteData::CombatRules::Find(const std::string& section, const std::string& key) const
{
	for (const auto& v : values)
	{
		if (v.section == section && v.key == key)
		{
			return &v.values;
		}
	}
	return nullptr;
}

const std::optional<SpriteData::CombatRules>& SpriteData::GetCombatRules() const
{
	return m_combat_rules;
}

const std::string& SpriteData::GetCombatRulesError() const
{
	return m_combat_rules_error;
}

std::optional<std::string> SpriteData::CheckCombatRules(const std::optional<CombatRules>& rules) const
{
	if (!m_combat_rules_orig)
	{
		return rules ? std::optional<std::string>("There is no combat code to write rules into.") : std::nullopt;
	}
	if (!rules)
	{
		return std::string("The combat code always holds its values: they can't be removed.");
	}
	const auto& orig = *m_combat_rules_orig;
	if (rules->values.size() != orig.values.size())
	{
		return std::string("The combat rules must hold every value, once.");
	}
	for (std::size_t i = 0; i < orig.values.size(); ++i)
	{
		const auto& want = orig.values[i];
		const auto& have = rules->values[i];
		const std::string name = want.section + '.' + want.key;
		if (have.section != want.section || have.key != want.key || have.values.size() != want.values.size())
		{
			return name + " must hold " + std::to_string(want.values.size()) + (want.values.size() == 1 ? " value." : " values.");
		}
		if (have.writable != want.writable)
		{
			return name + " can't change whether it is read-only.";
		}
		if (!want.writable && have.values != want.values)
		{
			return name + " is read-only: it is the code's structure.";
		}
		const auto& field = CombatFields()[i];
		for (std::size_t k = 0; k < have.values.size(); ++k)
		{
			const char kind = field.shape ? CodeShape::Detail::Kinds(field.shape()).at(field.operands[k]) : 'w';
			if (!Holds(kind, have.values[k] - field.offset))
			{
				return name + " holds " + HexText(have.values[k]) + ", which its operand can't" +
					(kind == 'q' ? " (it is a quick count, 1 to 8)." : ".");
			}
			if (field.maximum && have.values[k] > *field.maximum)
			{
				return name + " holds " + HexText(have.values[k]) + StrPrintf(": at most %lld (what the RAM holds).",
					static_cast<long long>(*field.maximum));
			}
		}
	}
	return std::nullopt;
}

bool SpriteData::SetCombatRules(const std::optional<CombatRules>& rules)
{
	if (CheckCombatRules(rules))
	{
		return false;
	}
	m_combat_rules = rules;
	if (rules)
	{
		const auto* boost = rules->Find(CHARGED_SECTION, BOOST_KEY);
		for (std::size_t i = 0; boost && i < BOOST_CONSTANTS.size(); ++i)
		{
			m_damage_constants[BOOST_CONSTANTS[i]] = static_cast<uint16_t>((*boost)[i]);
		}
	}
	return true;
}

std::string SpriteData::GetCombatRulesYaml() const
{
	YAML::Emitter out;
	out << YAML::BeginMap;
	if (m_combat_rules)
	{
		std::string section;
		for (const auto& v : m_combat_rules->values)
		{
			if (v.section != section)
			{
				if (!section.empty())
				{
					out << YAML::EndMap;
				}
				section = v.section;
				out << YAML::Key << section << YAML::Value << YAML::BeginMap;
			}
			out << YAML::Key << v.key << YAML::Value << YAML::Hex;
			if (v.values.size() == 1)
			{
				out << v.values.front();
			}
			else
			{
				out << YAML::Flow << YAML::BeginSeq;
				for (const auto value : v.values)
				{
					out << value;
				}
				out << YAML::EndSeq;
			}
			out << YAML::Dec;
			if (!v.writable)
			{
				out << YAML::Comment("read-only");
			}
		}
		if (!section.empty())
		{
			out << YAML::EndMap;
		}
	}
	out << YAML::EndMap;
	return std::string(out.c_str()) + "\n";
}

bool SpriteData::ApplyCombatRulesYaml(const std::string& yaml, std::string* error)
{
	const auto fail = [&](const std::string& reason)
	{
		if (error)
		{
			*error = reason;
		}
		Debug("Combat rules not applied: " + reason);
		return false;
	};
	std::optional<CombatRules> rules;
	try
	{
		const YAML::Node root = YAML::Load(yaml);
		if (!root.IsNull() && !root.IsMap())
		{
			return fail("The combat rules must be a map.");
		}
		if (root.size() > 0)
		{
			if (!m_combat_rules_orig)
			{
				return fail("There is no combat code to write rules into.");
			}
			// Every section and key the code has, once, and nothing else
			std::map<std::string, std::set<std::string>> keys;
			for (const auto& v : m_combat_rules_orig->values)
			{
				keys[v.section].insert(v.key);
			}
			std::set<std::string> sections;
			for (const auto& entry : root)
			{
				const auto section = entry.first.as<std::string>();
				if (keys.count(section) == 0)
				{
					return fail("The combat rules have an unknown section '" + section + "'.");
				}
				if (!sections.insert(section).second)
				{
					return fail("The combat rules have '" + section + "' twice.");
				}
				if (!entry.second.IsMap())
				{
					return fail(section + " must be a map.");
				}
				std::set<std::string> seen;
				for (const auto& item : entry.second)
				{
					const auto key = item.first.as<std::string>();
					if (keys[section].count(key) == 0)
					{
						return fail(section + " has an unknown key '" + key + "'.");
					}
					if (!seen.insert(key).second)
					{
						return fail(section + " has '" + key + "' twice.");
					}
				}
				if (seen.size() != keys[section].size())
				{
					for (const auto& key : keys[section])
					{
						if (seen.count(key) == 0)
						{
							return fail(section + " lacks '" + key + "'.");
						}
					}
				}
			}
			for (const auto& [section, _] : keys)
			{
				if (sections.count(section) == 0)
				{
					return fail("The combat rules lack '" + section + "'.");
				}
			}
			CombatRules r = *m_combat_rules_orig;
			for (auto& v : r.values)
			{
				const YAML::Node node = root[v.section][v.key];
				const std::string name = v.section + '.' + v.key;
				const auto number = [&](const YAML::Node& n)
				{
					long long value = 0;
					if (!n.IsScalar() || !YAML::convert<long long>::decode(n, value))
					{
						throw std::runtime_error(name + " must hold numbers.");
					}
					return static_cast<int64_t>(value);
				};
				if (v.values.size() == 1)
				{
					v.values.front() = number(node);
				}
				else
				{
					if (!node.IsSequence() || node.size() != v.values.size())
					{
						return fail(name + StrPrintf(" must be a list of %d numbers.", static_cast<int>(v.values.size())));
					}
					for (std::size_t i = 0; i < v.values.size(); ++i)
					{
						v.values[i] = number(node[i]);
					}
				}
			}
			rules = r;
		}
	}
	catch (const std::exception& e)
	{
		return fail(e.what());
	}
	if (const auto reason = CheckCombatRules(rules))
	{
		return fail(*reason);
	}
	SetCombatRules(rules);
	return true;
}

bool SpriteData::RomLoadCombatRules(const Rom& rom)
{
	// Code that differs from the stock routines (a modified ROM) simply has no rules: nothing
	// here fails the load.
	m_combat_rules.reset();
	m_combat_rules_error.clear();
	try
	{
		ShapeValues values;
		for (const auto* shape : CombatShapes())
		{
			values[shape->address] = CodeShape::ReadRom(rom, *shape);
		}
		for (const auto* shape : ControllerCheckShapes())
		{
			CodeShape::ReadRom(rom, *shape);
		}
		m_combat_rules = RulesFromValues(values, m_damage_constants, ReadConfusionRom(rom));
	}
	catch (const std::exception& e)
	{
		m_combat_rules.reset();
		m_combat_rules_error = e.what();
	}
	m_combat_rules_orig = m_combat_rules;
	return true;
}

bool SpriteData::RomPrepareInjectCombatRules(const Rom& rom)
{
	if (!m_combat_rules_orig || !m_combat_rules)
	{
		return !m_combat_rules;
	}
	if (CheckCombatRules(m_combat_rules))
	{
		return false;
	}
	// Only the operands whose values change, each at its own address: the code's other bytes are
	// left as the other writers leave them (GetEnemyStats' lea displacement, which the enemy stats
	// table's write moves). (The death sound's word is inside the input playback's PlayerDeath
	// shape too, which writes it as it was: these writes come after, so the change holds.)
	try
	{
		const auto values = ValuesFromRules(*m_combat_rules);
		const auto orig = ValuesFromRules(*m_combat_rules_orig);
		for (const auto* shape : CombatShapes())
		{
			for (const auto& [address, bytes] : CodeShape::EncodeRomOperands(rom, *shape, values.at(shape->address), &orig.at(shape->address)))
			{
				m_pending_writes.push_back({ StrPrintf("%s@%06X", shape->address.c_str(), address), std::make_shared<ByteVector>(bytes) });
			}
		}
	}
	catch (const std::exception&)
	{
		return false;
	}
	return true;
}

bool SpriteData::AsmLoadCombatRules()
{
	m_combat_rules.reset();
	m_combat_rules_error.clear();
	try
	{
		std::map<std::string, std::vector<std::string>> files;
		ShapeValues values;
		for (const auto* shape : CombatShapes())
		{
			values[shape->address] = ReadAsmShape(GetBasePath(), *shape, m_sprite_constants, files);
		}
		ReadAsmShape(GetBasePath(), DirectionalControlShape(), m_sprite_constants, files);
		for (const auto* shape : ControllerCheckShapes())
		{
			ReadAsmShape(GetBasePath(), *shape, m_sprite_constants, files);
		}
		m_combat_rules = RulesFromValues(values, m_damage_constants,
			ReadConfusionAsm(files.at(DirectionalControlShape().file), m_sprite_constants));
	}
	catch (const std::exception& e)
	{
		m_combat_rules.reset();
		m_combat_rules_error = e.what();
	}
	m_combat_rules_orig = m_combat_rules;
	return true;
}

bool SpriteData::AsmSaveCombatRules(const std::filesystem::path& dir)
{
	if (!m_combat_rules_orig || !m_combat_rules)
	{
		return !m_combat_rules;
	}
	if (CheckCombatRules(m_combat_rules))
	{
		return false;
	}
	// Rewrites only the operands whose value changes, so unchanged code is left exactly as it
	// was. A rewritten line loses its comment, which may describe the old value. (The boosts are
	// the damage constants', which damage.inc holds.)
	try
	{
		return WriteAsmShapes(dir, GetBasePath(), CombatShapes(), ValuesFromRules(*m_combat_rules), ValuesFromRules(*m_combat_rules_orig),
			m_sprite_constants);
	}
	catch (const std::exception&)
	{
	}
	return false;
}

bool SpriteData::CombatRulesModified() const
{
	return m_combat_rules != m_combat_rules_orig;
}

// The damage floors (physics.yaml floors.damage)

namespace CombatCode {

namespace {

// The floor type whose FloorTypeDispatch entry branches to the handler: the entry's index, read-only
int FloorOf(const std::vector<uint32_t>& targets, uint32_t handler, const std::string& name)
{
	int found = -1;
	for (std::size_t i = 0; i < targets.size(); ++i)
	{
		if (targets[i] == handler)
		{
			if (found >= 0)
			{
				throw std::runtime_error("FloorTypeDispatch branches to " + name + " for more than one floor type");
			}
			found = static_cast<int>(i);
		}
	}
	if (found < 0)
	{
		throw std::runtime_error("FloorTypeDispatch doesn't branch to " + name);
	}
	return found;
}

const std::vector<const CodeShape::Shape*>& FloorShapes()
{
	static const std::vector<const CodeShape::Shape*> shapes = { &LavaDamageShape(), &SpikesDamageShape(), &SwampDamageShape(),
		&IceBootsShapes()[0], &IceBootsShapes()[1], &IceBootsShapes()[2], &IceBootsShapes()[3] };
	return shapes;
}

void ReadFloorValues(const CodeShape::Values& lava, const CodeShape::Values& spikes, const CodeShape::Values& swamp,
	const std::array<CodeShape::Values, 4>& ice, SpriteData::PhysicsRules& r)
{
	r.lava_damage.blocked_by = static_cast<uint8_t>(lava.at("blocked_by"));
	r.lava_damage.strength = static_cast<uint16_t>(lava.at("strength"));
	r.spikes_damage.blocked_by = static_cast<uint8_t>(spikes.at("blocked_by"));
	r.spikes_damage.strength = static_cast<uint16_t>(swamp.at("strength"));
	r.swamp_damage.strength = static_cast<uint16_t>(swamp.at("strength"));
	// HandleFloorSwamp has no compare
	r.swamp_damage.blocked_by.reset();
	for (std::size_t way = 0; way < ice.size(); ++way)
	{
		r.ice[way].blocked_by = static_cast<uint8_t>(ice[way].at("blocked_by"));
	}
}

// The shapes' values (a compare left out, which FloorDamageProblem refuses, as 0)
ShapeValues FloorValues(const SpriteData::PhysicsRules& r)
{
	ShapeValues values{
		{ LavaDamageShape().address, { { "blocked_by", r.lava_damage.blocked_by.value_or(0) }, { "strength", r.lava_damage.strength } } },
		{ SpikesDamageShape().address, { { "blocked_by", r.spikes_damage.blocked_by.value_or(0) } } },
		{ SwampDamageShape().address, { { "strength", r.swamp_damage.strength } } } };
	for (std::size_t way = 0; way < r.ice.size(); ++way)
	{
		values[IceBootsShapes()[way].address] = { { "blocked_by", r.ice[way].blocked_by.value_or(0) } };
	}
	return values;
}

const char* const DAMAGE_KEY = "damage";
const char* const SPIKES_KEY = "spikes";
const char* const SWAMP_KEY = "swamp";
const char* const LAVA_KEY = "lava";
const char* const FLOOR_KEY = "floor";
const char* const STRENGTH_KEY = "strength";
const char* const BLOCKED_BY_KEY = "blocked_by";
const char* const ICE_KEY = "ice";
const std::array<const char*, 4> ICE_WAY_KEYS = { "ne", "se", "sw", "nw" };

} // namespace

const char* FloorDamageKey()
{
	return DAMAGE_KEY;
}

const char* FloorIceKey()
{
	return ICE_KEY;
}

void ReadFloorDamageRom(const Rom& rom, SpriteData::PhysicsRules& r)
{
	CodeShape::ReadRom(rom, FloorDispatchShape());
	const uint32_t table = CodeShape::Detail::Address(rom, FloorDispatchShape());
	std::vector<uint32_t> targets;
	for (std::size_t i = 0; i < FloorDispatchShape().lines.size(); ++i)
	{
		const uint32_t at = static_cast<uint32_t>(table + i * 4);
		targets.push_back(static_cast<uint32_t>(at + 2 + static_cast<int16_t>(rom.read<uint16_t>(at + 2))));
	}
	r.lava_damage.floor = static_cast<uint8_t>(FloorOf(targets, CodeShape::Detail::Address(rom, LavaDamageShape()), LavaDamageShape().routine));
	r.spikes_damage.floor = static_cast<uint8_t>(FloorOf(targets, CodeShape::Detail::Address(rom, SpikesDamageShape()), SpikesDamageShape().routine));
	r.swamp_damage.floor = static_cast<uint8_t>(FloorOf(targets, CodeShape::Detail::Address(rom, SwampDamageShape()), SwampDamageShape().routine));
	std::array<CodeShape::Values, 4> ice;
	for (std::size_t way = 0; way < ice.size(); ++way)
	{
		const auto& shape = IceBootsShapes()[way];
		r.ice[way].floor = static_cast<uint8_t>(FloorOf(targets, CodeShape::Detail::Address(rom, shape), shape.routine));
		ice[way] = CodeShape::ReadRom(rom, shape);
	}
	ReadFloorValues(CodeShape::ReadRom(rom, LavaDamageShape()), CodeShape::ReadRom(rom, SpikesDamageShape()),
		CodeShape::ReadRom(rom, SwampDamageShape()), ice, r);
}

void ReadFloorDamageAsm(const std::filesystem::path& base, const CodeShape::Defines& defines, SpriteData::PhysicsRules& r)
{
	std::map<std::string, std::vector<std::string>> files;
	ReadAsmShape(base, FloorDispatchShape(), defines, files);
	const auto code = CodeShape::FindAsm(files.at(FloorDispatchShape().file), FloorDispatchShape(), defines);
	std::vector<std::string> targets;
	for (const auto& line : code)
	{
		targets.push_back(line.operands.front());
	}
	const auto floor_of = [&](const CodeShape::Shape& shape)
	{
		std::vector<uint32_t> ids;
		for (const auto& target : targets)
		{
			ids.push_back(target == shape.routine ? 1 : 0);
		}
		return static_cast<uint8_t>(FloorOf(ids, 1, shape.routine));
	};
	r.lava_damage.floor = floor_of(LavaDamageShape());
	r.spikes_damage.floor = floor_of(SpikesDamageShape());
	r.swamp_damage.floor = floor_of(SwampDamageShape());
	std::array<CodeShape::Values, 4> ice;
	for (std::size_t way = 0; way < ice.size(); ++way)
	{
		const auto& shape = IceBootsShapes()[way];
		r.ice[way].floor = floor_of(shape);
		ice[way] = ReadAsmShape(base, shape, defines, files);
	}
	ReadFloorValues(ReadAsmShape(base, LavaDamageShape(), defines, files), ReadAsmShape(base, SpikesDamageShape(), defines, files),
		ReadAsmShape(base, SwampDamageShape(), defines, files), ice, r);
}

std::optional<std::string> FloorDamageProblem(const SpriteData::PhysicsRules& r, const SpriteData::PhysicsRules* orig)
{
	if (r.spikes_damage.strength != r.swamp_damage.strength)
	{
		return std::string("The spikes' and the swamp's damage strengths must be the same: the spikes' code runs on into the swamp's.");
	}
	if (r.swamp_damage.blocked_by)
	{
		return std::string("Nothing blocks the swamp's damage: its code tests no boots.");
	}
	if (!r.spikes_damage.blocked_by || !r.lava_damage.blocked_by)
	{
		return std::string("The spikes' and the lava's code compare the boots: their blocked_by can't be left out.");
	}
	for (std::size_t way = 0; way < r.ice.size(); ++way)
	{
		if (!r.ice[way].blocked_by)
		{
			return IceBootsShapes()[way].routine + " compares the boots: floors.ice." +
				ICE_WAY_KEYS[way] + "'s blocked_by can't be left out.";
		}
	}
	if (orig && (r.spikes_damage.floor != orig->spikes_damage.floor || r.swamp_damage.floor != orig->swamp_damage.floor ||
		r.lava_damage.floor != orig->lava_damage.floor))
	{
		return std::string("The damage floors' types are read-only: they are FloorTypeDispatch's structure.");
	}
	for (std::size_t way = 0; way < r.ice.size(); ++way)
	{
		if (orig && r.ice[way].floor != orig->ice[way].floor)
		{
			return std::string("The ice floors' types are read-only: they are FloorTypeDispatch's structure.");
		}
		for (std::size_t other = 0; other < way; ++other)
		{
			if (r.ice[way].floor == r.ice[other].floor)
			{
				return std::string("Two ice floors (floors.ice.") + ICE_WAY_KEYS[other] + " and " + ICE_WAY_KEYS[way] + ") share one floor type.";
			}
		}
	}
	return std::nullopt;
}

void EncodeFloorDamageRom(const Rom& rom, const SpriteData::PhysicsRules& r, PendingWrites& writes)
{
	const auto values = FloorValues(r);
	for (const auto* shape : FloorShapes())
	{
		writes.push_back({ shape->address, CodeShape::EncodeRom(rom, *shape, values.at(shape->address)) });
	}
}

bool WriteFloorDamageAsm(const std::filesystem::path& dir, const std::filesystem::path& base, const SpriteData::PhysicsRules& r,
	const SpriteData::PhysicsRules& orig, const CodeShape::Defines& defines)
{
	return WriteAsmShapes(dir, base, FloorShapes(), FloorValues(r), FloorValues(orig), defines);
}

void EmitFloorDamageYaml(YAML::Emitter& out, const SpriteData::PhysicsRules& r)
{
	out << YAML::Key << DAMAGE_KEY << YAML::Value << YAML::BeginMap;
	for (const auto& [key, floor] : { std::pair{ SPIKES_KEY, &r.spikes_damage }, std::pair{ SWAMP_KEY, &r.swamp_damage },
		std::pair{ LAVA_KEY, &r.lava_damage } })
	{
		out << YAML::Key << key << YAML::Value << YAML::Flow << YAML::BeginMap;
		out << YAML::Key << FLOOR_KEY << YAML::Value << YAML::Hex << static_cast<int>(floor->floor);
		out << YAML::Key << STRENGTH_KEY << YAML::Value << YAML::Hex << static_cast<int>(floor->strength);
		if (floor->blocked_by)
		{
			out << YAML::Key << BLOCKED_BY_KEY << YAML::Value << YAML::Dec << static_cast<int>(*floor->blocked_by);
		}
		out << YAML::Dec << YAML::EndMap;
	}
	out << YAML::EndMap;
	out << YAML::Comment("floor types read-only; spikes and swamp share one strength");
}

void EmitFloorIceYaml(YAML::Emitter& out, const SpriteData::PhysicsRules& r)
{
	out << YAML::Key << ICE_KEY << YAML::Value << YAML::BeginMap;
	for (std::size_t way = 0; way < r.ice.size(); ++way)
	{
		out << YAML::Key << ICE_WAY_KEYS[way] << YAML::Value << YAML::Flow << YAML::BeginMap;
		out << YAML::Key << FLOOR_KEY << YAML::Value << YAML::Hex << static_cast<int>(r.ice[way].floor);
		if (r.ice[way].blocked_by)
		{
			out << YAML::Key << BLOCKED_BY_KEY << YAML::Value << YAML::Dec << static_cast<int>(*r.ice[way].blocked_by);
		}
		out << YAML::Dec << YAML::EndMap;
	}
	out << YAML::EndMap;
	out << YAML::Comment("HandleIceNE/SE/SW/NW: the slide input_playback.yaml's uses.ice names, unless the boots worn are "
		"blocked_by (a byte compare); floor types read-only");
}

void ReadFloorDamageYaml(const YAML::Node& node, SpriteData::PhysicsRules& r,
	const std::function<void(const YAML::Node&, const std::string&, const std::vector<std::string>&)>& check_keys,
	const std::function<uint8_t(const YAML::Node&, const std::string&)>& byte,
	const std::function<uint16_t(const YAML::Node&, const std::string&)>& word)
{
	const std::string at = std::string("floors.") + DAMAGE_KEY;
	check_keys(node, at, { SPIKES_KEY, SWAMP_KEY, LAVA_KEY });
	for (const auto& [key, floor] : { std::pair{ SPIKES_KEY, &r.spikes_damage }, std::pair{ SWAMP_KEY, &r.swamp_damage },
		std::pair{ LAVA_KEY, &r.lava_damage } })
	{
		const std::string where = at + '.' + key;
		const auto& entry = node[key];
		// blocked_by is optional (absent: the code has no compare; FloorDamageProblem says which must have one)
		if (entry.IsMap() && entry[BLOCKED_BY_KEY])
		{
			check_keys(entry, where, { FLOOR_KEY, STRENGTH_KEY, BLOCKED_BY_KEY });
			floor->blocked_by = byte(entry[BLOCKED_BY_KEY], where + '.' + BLOCKED_BY_KEY);
		}
		else
		{
			check_keys(entry, where, { FLOOR_KEY, STRENGTH_KEY });
			floor->blocked_by.reset();
		}
		floor->floor = byte(entry[FLOOR_KEY], where + '.' + FLOOR_KEY);
		floor->strength = word(entry[STRENGTH_KEY], where + '.' + STRENGTH_KEY);
	}
}

void ReadFloorIceYaml(const YAML::Node& node, SpriteData::PhysicsRules& r,
	const std::function<void(const YAML::Node&, const std::string&, const std::vector<std::string>&)>& check_keys,
	const std::function<uint8_t(const YAML::Node&, const std::string&)>& byte)
{
	const std::string at = std::string("floors.") + ICE_KEY;
	check_keys(node, at, std::vector<std::string>(ICE_WAY_KEYS.cbegin(), ICE_WAY_KEYS.cend()));
	for (std::size_t way = 0; way < r.ice.size(); ++way)
	{
		const std::string where = at + '.' + ICE_WAY_KEYS[way];
		const auto& entry = node[ICE_WAY_KEYS[way]];
		if (entry.IsMap() && entry[BLOCKED_BY_KEY])
		{
			check_keys(entry, where, { FLOOR_KEY, BLOCKED_BY_KEY });
			r.ice[way].blocked_by = byte(entry[BLOCKED_BY_KEY], where + '.' + BLOCKED_BY_KEY);
		}
		else
		{
			check_keys(entry, where, { FLOOR_KEY });
			r.ice[way].blocked_by.reset();
		}
		r.ice[way].floor = byte(entry[FLOOR_KEY], where + '.' + FLOOR_KEY);
	}
}

} // namespace CombatCode


// The stock enemy AI routines (enemy_ai.yaml routines)

namespace {

// The stock AI routines, by the names of their labels (EnemyAI_<name>_A and _B, the enemies'
// code files): where each pair starts in the AI bank, which every release holds byte for byte at
// the same address.
struct StockAiRoutine
{
	const char* name;
	uint32_t a;
	uint32_t b;
};
const std::vector<StockAiRoutine>& StockAiRoutines()
{
	static const std::vector<StockAiRoutine> routines = {
	{ "Orc1", 0x1A4C90, 0x1A4C8E },
	{ "Orc2", 0x1A4EB6, 0x1A4EB4 },
	{ "Orc3", 0x1A511C, 0x1A511A },
	{ "Worm1", 0x1A537C, 0x1A537A },
	{ "Worm2", 0x1A5710, 0x1A570E },
	{ "Worm3", 0x1A5B1E, 0x1A5B1C },
	{ "Ninja1", 0x1A5F3A, 0x1A5F38 },
	{ "Ninja2", 0x1A6194, 0x1A6192 },
	{ "Ninja3", 0x1A6498, 0x1A6496 },
	{ "Lizard1", 0x1A67A6, 0x1A67A4 },
	{ "Lizard2", 0x1A6A0E, 0x1A6A0C },
	{ "Lizard3", 0x1A6C34, 0x1A6C32 },
	{ "Knight1", 0x1A6E9E, 0x1A6E9C },
	{ "Knight2", 0x1A70CA, 0x1A70C8 },
	{ "Knight3", 0x1A72F6, 0x1A72F4 },
	{ "Ghost1", 0x1A751E, 0x1A751C },
	{ "Ghost2", 0x1A76BA, 0x1A76B8 },
	{ "Ghost3", 0x1A78BE, 0x1A78BC },
	{ "Mummy1", 0x1A7AC2, 0x1A7AC0 },
	{ "Mummy2", 0x1A7DFC, 0x1A7DFA },
	{ "Mummy3", 0x1A8136, 0x1A8134 },
	{ "SmallFireball", 0x1A86E4, 0x1A86E2 },
	{ "GhostGen", 0x1A86F2, 0x1A86F0 },
	{ "Unicorn1", 0x1A8AF4, 0x1A8AF2 },
	{ "Unicorn2", 0x1A8DB4, 0x1A8DB2 },
	{ "Unicorn3", 0x1A9074, 0x1A9072 },
	{ "Skeleton1", 0x1A9334, 0x1A9332 },
	{ "Skeleton2", 0x1A95DA, 0x1A95D8 },
	{ "Skeleton3", 0x1A9886, 0x1A9884 },
	{ "Mimic1", 0x1A9B08, 0x1A9B06 },
	{ "Mimic2", 0x1A9F10, 0x1A9F0E },
	{ "Mimic3", 0x1AA346, 0x1AA344 },
	{ "Mushroom1", 0x1AA77C, 0x1AA77A },
	{ "Mushroom2", 0x1AAB1A, 0x1AAB18 },
	{ "Mushroom3", 0x1AAEBA, 0x1AAEB8 },
	{ "Giant1", 0x1AB264, 0x1AB262 },
	{ "Giant2", 0x1AB49C, 0x1AB49A },
	{ "Giant3", 0x1AB706, 0x1AB704 },
	{ "Bubble1", 0x1AB9A0, 0x1AB99E },
	{ "Bubble2", 0x1ABA3C, 0x1ABA3A },
	{ "Bubble3", 0x1ABB18, 0x1ABB16 },
	{ "Miro", 0x1ABC16, 0x1ABC14 },
	{ "Mir", 0x1ABF36, 0x1ABF34 },
	{ "Reaper1", 0x1AC122, 0x1AC120 },
	{ "Reaper2", 0x1AC50C, 0x1AC50A },
	{ "Reaper3", 0x1AC7E0, 0x1AC7DE },
	{ "Duke", 0x1ACAB4, 0x1ACAB2 },
	{ "Zak", 0x1ACD08, 0x1ACD06 },
	{ "Golem1", 0x1AD0B2, 0x1AD0B0 },
	{ "Golem2", 0x1AD1DC, 0x1AD1DA },
	{ "Spectre1", 0x1AD306, 0x1AD304 },
	{ "Spectre2", 0x1AD58C, 0x1AD58A },
	{ "Spectre3", 0x1AD812, 0x1AD810 },
	{ "Harpy1", 0x1ADA98, 0x1ADA96 },
	{ "Harpy2", 0x1ADCD0, 0x1ADCCE },
	{ "Harpy3", 0x1ADF08, 0x1ADF06 },
	{ "Spinner", 0x1AE140, 0x1AE13E },
	{ "Ifrit", 0x1AE3A0, 0x1AE39E },
	{ "Nole", 0x1AE87E, 0x1AE87C },
	{ "StoneWarrior", 0x1AEC5A, 0x1AEC58 },
	{ "Gola", 0x1AEEDA, 0x1AEED8 }
	};
	return routines;
}
// The AI bank's code (L::ENEMY_AI_CODE) as the stock routines have it: FNV-1a 32 of its bytes but
// those the code holds as data others read or write, which change without the routines
// changing: EnemyTable and EnemyAIHandlers (the enemy AI types and these routines),
// ProjectilePalette1 (a palette) and the input playback's operands in the Stone Warrior's and
// Gola's quake stun (SpriteData::GetInputPlaybackUses). The routines ported to Lua (EnemyAi's
// modules), whose values change through their templates, are hashed with their stock values put
// back (EnemyAi::StockParams), so the hash is the stock bank's whichever routines are ported: porting
// one changes nothing here.
constexpr uint32_t STOCK_AI_CODE_HASH = 0xB40C7104;
const std::vector<std::pair<uint32_t, uint32_t>>& AiCodeHoles()
{
	static const std::vector<std::pair<uint32_t, uint32_t>> holes = {
		{ 0x1A8418, 0x1A86D6 }, { 0x1AC468, 0x1AC474 }, { 0x1AEE50, 0x1AEE62 }, { 0x1AF25C, 0x1AF26E } };
	return holes;
}
constexpr uint16_t OP_BRA_W = 0x6000;
const char* const AI_LABEL_PREFIX = "EnemyAI_";
const char* const AI_LABEL_A = "_A";
const char* const AI_LABEL_B = "_B";
const char* const ENEMY_AI_ROUTINES_KEY = "routines";

const StockAiRoutine* FindStockAi(const std::string& name)
{
	for (const auto& r : StockAiRoutines())
	{
		if (name == r.name)
		{
			return &r;
		}
	}
	return nullptr;
}

const StockAiRoutine* FindStockAiAt(uint32_t a, uint32_t b)
{
	for (const auto& r : StockAiRoutines())
	{
		if (r.a == a && r.b == b)
		{
			return &r;
		}
	}
	return nullptr;
}

// Throws unless the ROM's AI code is the stock routines'
void CheckRomAiCode(const Rom& rom)
{
	if (!rom.section_exists(L::ENEMY_AI_CODE))
	{
		throw std::runtime_error("this library has no address for the enemy AI code");
	}
	const auto section = rom.get_section(L::ENEMY_AI_CODE);
	std::vector<uint8_t> bank(section.size());
	for (uint32_t at = section.begin; at < section.end; ++at)
	{
		bank[at - section.begin] = rom.read<uint8_t>(at);
	}
	// The ported modules' code, by their templates: one changed but in its values throws, naming
	// the routine, the address and the first line that differs; their values put back to the stock
	// ones for the hash
	for (const auto& module : EnemyAi::Modules())
	{
		for (const auto& [address, bytes] : EnemyAi::EncodeRom(rom, module, EnemyAi::StockParams(module)))
		{
			for (std::size_t k = 0; k < bytes.size(); ++k)
			{
				bank.at(address + k - section.begin) = bytes[k];
			}
		}
	}
	uint32_t hash = 0x811C9DC5;
	for (uint32_t at = section.begin; at < section.end; ++at)
	{
		if (std::any_of(AiCodeHoles().cbegin(), AiCodeHoles().cend(), [at](const auto& h) { return at >= h.first && at < h.second; }))
		{
			continue;
		}
		hash = (hash ^ bank[at - section.begin]) * 0x01000193;
	}
	if (hash != STOCK_AI_CODE_HASH)
	{
		throw std::runtime_error("the enemy AI code (" + RomLabels::Sprites::ENEMY_AI_FILE + "'s bank, " + CodeShape::Detail::Hex(section.begin) + " to " +
			CodeShape::Detail::Hex(section.end) + ") isn't the stock routines this library knows");
	}
}

// The handlers' address in the ROM, for count types
uint32_t RomAiHandlers(const Rom& rom, std::size_t count)
{
	if (!rom.section_exists(L::ENEMY_AI_HANDLERS_SECTION))
	{
		throw std::runtime_error("this library has no address for " + RomLabels::Sprites::ENEMY_AI_HANDLERS);
	}
	const auto section = rom.get_section(L::ENEMY_AI_HANDLERS_SECTION);
	if (section.size() != count * 8)
	{
		throw std::runtime_error(RomLabels::Sprites::ENEMY_AI_HANDLERS + " isn't a pair of bra.w for each of the enemy AI types");
	}
	return section.begin;
}

std::vector<std::string> ReadRomAiRoutines(const Rom& rom, std::size_t count)
{
	CheckRomAiCode(rom);
	const uint32_t handlers = RomAiHandlers(rom, count);
	std::vector<std::string> names;
	for (std::size_t i = 0; i < count; ++i)
	{
		uint32_t targets[2] = {};
		for (int k = 0; k < 2; ++k)
		{
			const uint32_t at = static_cast<uint32_t>(handlers + i * 8 + k * 4);
			if (rom.read<uint16_t>(at) != OP_BRA_W)
			{
				throw std::runtime_error(RomLabels::Sprites::ENEMY_AI_HANDLERS + " at " + CodeShape::Detail::Hex(at) + " isn't a bra.w");
			}
			targets[k] = static_cast<uint32_t>(at + 2 + static_cast<int16_t>(rom.read<uint16_t>(at + 2)));
		}
		const auto* stock = FindStockAiAt(targets[0], targets[1]);
		if (!stock)
		{
			throw std::runtime_error(StrPrintf("enemy AI type %d's routines (", static_cast<int>(i)) + CodeShape::Detail::Hex(targets[0]) + ", " +
				CodeShape::Detail::Hex(targets[1]) + ") aren't a stock pair");
		}
		names.push_back(stock->name);
	}
	return names;
}

// The handlers' lines (two bra.w per type) in the disassembly, and the routine each pair names
std::vector<std::string> ReadAsmAiRoutines(const std::vector<std::string>& lines, std::size_t count,
	std::vector<AsmSource::CodeLine>* code = nullptr)
{
	const auto handlers = AsmSource::FindRoutine(lines, RomLabels::Sprites::ENEMY_AI_HANDLERS);
	if (handlers.size() < count * 2)
	{
		throw std::runtime_error(RomLabels::Sprites::ENEMY_AI_HANDLERS + " doesn't have a pair of bra.w for each of the enemy AI types");
	}
	std::vector<std::string> names;
	for (std::size_t i = 0; i < count; ++i)
	{
		std::string name;
		for (int k = 0; k < 2; ++k)
		{
			const auto& line = handlers[i * 2 + k];
			const std::string suffix = k == 0 ? AI_LABEL_A : AI_LABEL_B;
			const std::string prefix = AI_LABEL_PREFIX;
			const std::string target = line.operands.empty() ? std::string() : line.operands.front();
			if (line.mnemonic != "bra.w" || line.operands.size() != 1 || target.size() <= prefix.size() + suffix.size() ||
				target.compare(0, prefix.size(), prefix) != 0 || target.compare(target.size() - suffix.size(), suffix.size(), suffix) != 0)
			{
				throw std::runtime_error(RomLabels::Sprites::ENEMY_AI_HANDLERS + "'s bra.w " + target + " isn't a stock AI routine's");
			}
			const std::string this_name = target.substr(prefix.size(), target.size() - prefix.size() - suffix.size());
			if (k == 1 && this_name != name)
			{
				throw std::runtime_error(RomLabels::Sprites::ENEMY_AI_HANDLERS + "'s pair " + name + ", " + this_name + " isn't one routine's");
			}
			name = this_name;
			if (code)
			{
				code->push_back(line);
			}
		}
		if (!FindStockAi(name))
		{
			throw std::runtime_error("enemy AI routine " + name + " isn't a stock routine this library knows");
		}
		names.push_back(name);
	}
	return names;
}

} // namespace

const std::vector<std::string>& SpriteData::GetStockEnemyAiRoutines()
{
	static const std::vector<std::string> names = [] {
		std::vector<std::string> list;
		for (const auto& r : StockAiRoutines())
		{
			list.push_back(r.name);
		}
		return list;
	}();
	return names;
}

const std::optional<std::vector<std::string>>& SpriteData::GetEnemyAiRoutines() const
{
	return m_enemy_ai_routines;
}

const std::string& SpriteData::GetEnemyAiRoutinesError() const
{
	return m_enemy_ai_routines_error;
}

std::optional<std::string> SpriteData::CheckEnemyAiRoutines(const std::optional<std::vector<std::string>>& routines) const
{
	if (!m_enemy_ai_routines_orig)
	{
		return routines ? std::optional<std::string>("There are no stock enemy AI routines to choose from.") : std::nullopt;
	}
	if (!routines)
	{
		return std::string("Each enemy AI type always runs a pair of routines: they can't be removed.");
	}
	if (routines->size() != m_enemy_ai_routines_orig->size())
	{
		return StrPrintf("There must be a routine for each of the %d enemy AI types.", static_cast<int>(m_enemy_ai_routines_orig->size()));
	}
	for (const auto& name : *routines)
	{
		if (!FindStockAi(name))
		{
			return "'" + name + "' isn't a stock enemy AI routine.";
		}
	}
	return std::nullopt;
}

bool SpriteData::SetEnemyAiRoutines(const std::optional<std::vector<std::string>>& routines)
{
	if (CheckEnemyAiRoutines(routines))
	{
		return false;
	}
	m_enemy_ai_routines = routines;
	return true;
}

void SpriteData::RomLoadEnemyAiRoutines(const Rom& rom)
{
	m_enemy_ai_routines.reset();
	m_enemy_ai_routines_error.clear();
	try
	{
		if (!m_enemy_ai_types)
		{
			throw std::runtime_error("there are no enemy AI types: " + m_enemy_ai_types_error);
		}
		m_enemy_ai_routines = ReadRomAiRoutines(rom, m_enemy_ai_types->size());
	}
	catch (const std::exception& e)
	{
		m_enemy_ai_routines.reset();
		m_enemy_ai_routines_error = e.what();
	}
	m_enemy_ai_routines_orig = m_enemy_ai_routines;
}

bool SpriteData::RomPrepareInjectEnemyAiRoutines(const Rom& rom)
{
	if (!m_enemy_ai_routines_orig || !m_enemy_ai_routines)
	{
		return !m_enemy_ai_routines;
	}
	if (CheckEnemyAiRoutines(m_enemy_ai_routines))
	{
		return false;
	}
	try
	{
		ReadRomAiRoutines(rom, m_enemy_ai_routines->size());
		const uint32_t handlers = RomAiHandlers(rom, m_enemy_ai_routines->size());
		auto bytes = std::make_shared<ByteVector>();
		for (std::size_t i = 0; i < m_enemy_ai_routines->size(); ++i)
		{
			const auto* stock = FindStockAi((*m_enemy_ai_routines)[i]);
			for (int k = 0; k < 2; ++k)
			{
				const uint32_t at = static_cast<uint32_t>(handlers + i * 8 + k * 4);
				const int64_t disp = static_cast<int64_t>(k == 0 ? stock->a : stock->b) - (at + 2);
				if (disp < INT16_MIN || disp > INT16_MAX)
				{
					return false;
				}
				const auto word = static_cast<uint16_t>(disp);
				bytes->insert(bytes->end(), { static_cast<uint8_t>(OP_BRA_W >> 8), static_cast<uint8_t>(OP_BRA_W & 0xFF),
					static_cast<uint8_t>(word >> 8), static_cast<uint8_t>(word & 0xFF) });
			}
		}
		m_pending_writes.push_back({ L::ENEMY_AI_HANDLERS_SECTION, bytes });
	}
	catch (const std::exception&)
	{
		return false;
	}
	return true;
}

void SpriteData::AsmLoadEnemyAiRoutines()
{
	m_enemy_ai_routines.reset();
	m_enemy_ai_routines_error.clear();
	try
	{
		if (!m_enemy_ai_types)
		{
			throw std::runtime_error("there are no enemy AI types: " + m_enemy_ai_types_error);
		}
		m_enemy_ai_routines = ReadAsmAiRoutines(AsmSource::ReadLines(GetBasePath() / RomLabels::Sprites::ENEMY_AI_FILE), m_enemy_ai_types->size());
	}
	catch (const std::exception& e)
	{
		m_enemy_ai_routines.reset();
		m_enemy_ai_routines_error = e.what();
	}
	m_enemy_ai_routines_orig = m_enemy_ai_routines;
}

bool SpriteData::AsmSaveEnemyAiRoutines(const std::filesystem::path& dir)
{
	if (!m_enemy_ai_routines_orig || !m_enemy_ai_routines)
	{
		return !m_enemy_ai_routines;
	}
	if (CheckEnemyAiRoutines(m_enemy_ai_routines))
	{
		return false;
	}
	try
	{
		const auto& routines = *m_enemy_ai_routines;
		return CodeShape::PatchAsmFile(dir, GetBasePath(), RomLabels::Sprites::ENEMY_AI_FILE, routines == *m_enemy_ai_routines_orig,
			[&](std::vector<std::string>& lines)
			{
				std::vector<AsmSource::CodeLine> code;
				const auto names = ReadAsmAiRoutines(lines, routines.size(), &code);
				bool changed = false;
				for (std::size_t i = 0; i < routines.size(); ++i)
				{
					if (names[i] == routines[i])
					{
						continue;
					}
					for (int k = 0; k < 2; ++k)
					{
						AsmSource::ReplaceOperand(lines, code[i * 2 + k], AI_LABEL_PREFIX + routines[i] + (k == 0 ? AI_LABEL_A : AI_LABEL_B));
						AsmSource::SetComment(lines, code[i * 2 + k].line, "");
					}
					changed = true;
				}
				return changed;
			});
	}
	catch (const std::exception&)
	{
	}
	return false;
}

const char* SpriteData::EnemyAiRoutinesKey()
{
	return ENEMY_AI_ROUTINES_KEY;
}

// The enemy AI's ported modules' values (entities/enemy_ai/<Module>.yaml): EnemyAi.h reads and
// writes them through each module's template

const std::optional<SpriteData::EnemyAiParams>& SpriteData::GetEnemyAiParams() const
{
	return m_enemy_ai_params;
}

const std::string& SpriteData::GetEnemyAiParamsError() const
{
	return m_enemy_ai_params_error;
}

std::optional<std::string> SpriteData::CheckEnemyAiParams(const std::optional<EnemyAiParams>& params) const
{
	if (!m_enemy_ai_params_orig)
	{
		return params ? std::optional<std::string>("The enemy AI's code isn't the stock code this library knows.") : std::nullopt;
	}
	if (!params)
	{
		return "The enemy AI's code always holds its values.";
	}
	if (params->size() != EnemyAi::Modules().size())
	{
		return StrPrintf("There must be values for each of the %d enemy AI modules.", static_cast<int>(EnemyAi::Modules().size()));
	}
	for (const auto& module : EnemyAi::Modules())
	{
		const auto found = params->find(module);
		const auto& schema = EnemyAi::Schema(module);
		if (found == params->cend() || found->second.size() != schema.size())
		{
			return "The enemy AI module " + module + " must have each of its " + std::to_string(schema.size()) + " values.";
		}
		for (std::size_t i = 0; i < schema.size(); ++i)
		{
			const auto& [name, value] = found->second[i];
			if (name != schema[i].name)
			{
				return "The enemy AI module " + module + "'s value " + std::to_string(i) + " must be " + schema[i].name + ", not " + name + ".";
			}
			if (value < schema[i].min || value > schema[i].max)
			{
				return module + "'s " + name + " must be " + std::to_string(schema[i].min) + " to " + std::to_string(schema[i].max) + ".";
			}
		}
	}
	return std::nullopt;
}

bool SpriteData::SetEnemyAiParams(const std::optional<EnemyAiParams>& params)
{
	if (CheckEnemyAiParams(params))
	{
		return false;
	}
	m_enemy_ai_params = params;
	return true;
}

bool SpriteData::ApplyEnemyAiFiles(const std::string& module, const std::string& yaml, const std::string& body, std::string* error)
{
	if (EnemyAi::IsModule(module))
	{
		if (const auto edited = EnemyAi::CheckBody(module, body))
		{
			if (error)
			{
				*error = "entities/enemy_ai/" + module + ".lua isn't liblandstalker's canonical body of " + module + " (" + *edited +
					"): an edited body is a mod's Lua, which a ROM or the disassembly can't hold";
			}
			return false;
		}
	}
	return ApplyEnemyAiParamsYaml(module, yaml, error);
}

std::string SpriteData::GetEnemyAiParamsYaml(const std::string& module) const
{
	if (!m_enemy_ai_params || !m_enemy_ai_params->count(module))
	{
		return {};
	}
	return EnemyAi::ToYaml(module, m_enemy_ai_params->at(module));
}

bool SpriteData::ApplyEnemyAiParamsYaml(const std::string& module, const std::string& yaml, std::string* error)
{
	const auto fail = [error](const std::string& why) {
		if (error)
		{
			*error = why;
		}
		return false;
	};
	if (!EnemyAi::IsModule(module))
	{
		return fail("there is no enemy AI module " + module);
	}
	if (!m_enemy_ai_params)
	{
		return fail("there are no enemy AI values: " + m_enemy_ai_params_error);
	}
	try
	{
		auto params = *m_enemy_ai_params;
		params[module] = EnemyAi::FromYaml(module, yaml);
		if (const auto problem = CheckEnemyAiParams(params))
		{
			return fail(*problem);
		}
		m_enemy_ai_params = std::move(params);
	}
	catch (const std::exception& e)
	{
		return fail(module + ".yaml: " + e.what());
	}
	return true;
}

void SpriteData::RomLoadEnemyAiParams(const Rom& rom)
{
	// Code that isn't the templates' (a modified ROM) has no values: the load goes on, and the
	// error names where
	m_enemy_ai_params.reset();
	m_enemy_ai_params_error.clear();
	try
	{
		EnemyAiParams params;
		for (const auto& module : EnemyAi::Modules())
		{
			params[module] = EnemyAi::ReadRom(rom, module);
		}
		m_enemy_ai_params = std::move(params);
	}
	catch (const std::exception& e)
	{
		m_enemy_ai_params_error = e.what();
	}
	m_enemy_ai_params_orig = m_enemy_ai_params;
}

bool SpriteData::RomPrepareInjectEnemyAiParams(const Rom& rom)
{
	if (!m_enemy_ai_params_orig || !m_enemy_ai_params)
	{
		return !m_enemy_ai_params;
	}
	if (CheckEnemyAiParams(m_enemy_ai_params))
	{
		return false;
	}
	// The values only, each operand that changes at its own address
	try
	{
		for (const auto& module : EnemyAi::Modules())
		{
			for (const auto& [address, bytes] : EnemyAi::EncodeRom(rom, module, m_enemy_ai_params->at(module), &m_enemy_ai_params_orig->at(module)))
			{
				m_pending_writes.push_back({ StrPrintf("EnemyAi%s@%06X", module.c_str(), address), std::make_shared<ByteVector>(bytes) });
			}
		}
	}
	catch (const std::exception&)
	{
		return false;
	}
	return true;
}

void SpriteData::AsmLoadEnemyAiParams()
{
	m_enemy_ai_params.reset();
	m_enemy_ai_params_error.clear();
	try
	{
		EnemyAiParams params;
		for (const auto& module : EnemyAi::Modules())
		{
			params[module] = EnemyAi::ReadAsm(AsmSource::ReadLines(GetBasePath() / EnemyAi::File(module)), module, m_sprite_constants);
		}
		m_enemy_ai_params = std::move(params);
	}
	catch (const std::exception& e)
	{
		m_enemy_ai_params_error = e.what();
	}
	m_enemy_ai_params_orig = m_enemy_ai_params;
}

bool SpriteData::AsmSaveEnemyAiParams(const std::filesystem::path& dir)
{
	if (!m_enemy_ai_params_orig || !m_enemy_ai_params)
	{
		return !m_enemy_ai_params;
	}
	if (CheckEnemyAiParams(m_enemy_ai_params))
	{
		return false;
	}
	try
	{
		bool ok = true;
		for (const auto& module : EnemyAi::Modules())
		{
			const auto& values = m_enemy_ai_params->at(module);
			ok = CodeShape::PatchAsmFile(dir, GetBasePath(), EnemyAi::File(module), values == m_enemy_ai_params_orig->at(module),
				[&](std::vector<std::string>& lines) { return EnemyAi::WriteAsm(lines, module, values, m_sprite_constants); }) && ok;
		}
		return ok;
	}
	catch (const std::exception&)
	{
	}
	return false;
}

} // namespace Landstalker
