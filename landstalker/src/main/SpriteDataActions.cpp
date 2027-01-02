// The values the player's action button routines keep in their code (entities/player_actions.yaml):
// ProcessActionButton's probes (_interactScanInit, CheckPickUpEntity, CheckOpenChest, CheckTalk and
// its wall signs, playeractions.asm), the sword (ProcessActionButton's cost, SwordSwing,
// _swingAdvance, _swordWallCheck; IncrementSwordCharge, playerstats.asm; PlayerAttack's poses,
// playeranim.asm), OpenChest (openchest.asm), the chest refill as a room loads
// (LookupSpriteGfxIndex, loadroomsprites.asm) and the textbox's wait for the block copies
// (ClearTextboxTiles, textbox.asm). Read from the code by its shape in each release's ROM and in
// the disassembly (its if/else blocks as the build's defines choose them), written back into the
// operands only (SpriteData::GetPlayerActionRules).
#include <landstalker/main/SpriteData.h>
#include <landstalker/main/RomLabels.h>
#include <landstalker/misc/Utils.h>

#include "CodeShape.h"

#include <yaml-cpp/yaml.h>

#include <algorithm>
#include <cctype>
#include <functional>
#include <map>
#include <set>

namespace Landstalker {

namespace {

namespace L = RomLabels::Actions;

// The code shapes: generated from the disassembly's six builds (each instruction's bytes, those
// that differ by release "??"), the operands marked by hand. A shape some releases lack has
// sections only for those that have it.

// _interactScanInit (code/gamelogic/playeractions.asm)
const CodeShape::Shape& InteractScanShape()
{
	static const CodeShape::Shape shape{ "_interactScanInit", "code/gamelogic/playeractions.asm", L::INTERACT_SCAN_CODE, {
		{ "41f9 00ff 5400",                     "lea",     { "(Player_X).l", "a0" } },
		{ "1028 0004",                          "move.b",  { "RotationAndSize(a0)", "d0" } },
		{ "0240 00c0",                          "andi.w",  { "#DIR_MASK", "d0" } },
		{ "e608",                               "lsr.b",   { "#3", "d0" } },
		{ "323b 0042",                          "move.w",  { "_InteractOffsets(pc,d0.w)", "d1" } },
		{ "3430 1000",                          "move.w",  { "(a0,d1.w)", "d2" } },
		{ "d47b 003c",                          "add.w",   { "_InteractOffsets+2(pc,d0.w)", "d2" } },
		{ "363b 0038",                          "move.w",  { "_InteractOffsets+2(pc,d0.w)", "d3" } },
		{ "323b 0036",                          "move.w",  { "_InteractOffsets+4(pc,d0.w)", "d1" } },
		{ "303b 0034",                          "move.w",  { "_InteractOffsets+6(pc,d0.w)", "d0" } },
		{ "3470 0000",                          "movea.w", { "(a0,d0.w)", "a2" } },
		{ "3670 0002",                          "movea.w", { "SubX(a0,d0.w)", "a3" } },
		{ "{inset:q=504A}",                     "addq.w",  { "#{inset}", "a2" } },
		{ "{inset:q=514B}",                     "subq.w",  { "#{inset}", "a3" } },
		{ "3828 0012",                          "move.w",  { "Z(a0)", "d4" } },
		{ "3a28 0054",                          "move.w",  { "HitBoxZEnd(a0)", "d5" } },
		{ "2c3c 00ff 0000",                     "move.l",  { "#RAM_Start", "d6" } },
		{ "3c28 0028",                          "move.w",  { "HeightmapOffset(a0)", "d6" } },
		{ "2c46",                               "movea.l", { "d6", "a6" } },
		{ "7cff",                               "moveq",   { "#$FFFFFFFF", "d6" } },
		{ "3e3c 000e",                          "move.w",  { "#$E", "d7" } },
		{ "41e8 0080",                          "lea",     { "SPRITE_SIZE(a0)", "a0" } },
		{ "4e75",                               "rts",     {  } },
		{ "001c {step_0:w} 001e 0018",          "dc.w",    { "$001C", "{step_0}", "$001E", "$0018" } },
		{ "001a {step_1:w} 0018 001c",          "dc.w",    { "$001A", "{step_1}", "$0018", "$001C" } },
		{ "001e {step_2:w} 001c 0018",          "dc.w",    { "$001E", "{step_2}", "$001C", "$0018" } },
		{ "0018 {step_3:w} 001a 001c",          "dc.w",    { "$0018", "{step_3}", "$001A", "$001C" } },
	}, {  } };
	return shape;
}

// CheckPickUpEntity (code/gamelogic/playeractions.asm)
const CodeShape::Shape& PickUpShape()
{
	static const CodeShape::Shape shape{ "CheckPickUpEntity", "code/gamelogic/playeractions.asm", L::PICK_UP_CODE, {
		{ "4bf9 00ff 5400",                     "lea",     { "(Player_X).l", "a5" } },
		{ "6100 ????",                          "bsr.w",   { "ValidateSpritePosition" } },
		{ "640a",                               "bcc.s",   { "_puChkUnder" } },
		{ "0829 0005 000c",                     "btst",    { "#IF_LIFTABLE", "InteractFlags(a1)" } },
		{ "6600 0106",                          "bne.w",   { "_puFromValidate" } },
		{ "49f9 00ff 5480",                     "lea",     { "(Sprite1_X).l", "a4" } },
		{ "7e0e",                               "moveq",   { "#14", "d7" } },
		{ "4a54",                               "tst.w",   { "(a4)" } },
		{ "6b42",                               "bmi.s",   { "_puScan" } },
		{ "082c 0000 0008",                     "btst",    { "#SF_HIDDEN", "StateFlags(a4)" } },
		{ "6632",                               "bne.s",   { "_puUnderNext" } },
		{ "4a6c 0030",                          "tst.w",   { "SpriteUnderneath(a4)" } },
		{ "662c",                               "bne.s",   { "_puUnderNext" } },
		{ "082c 0005 000c",                     "btst",    { "#IF_LIFTABLE", "InteractFlags(a4)" } },
		{ "6724",                               "beq.s",   { "_puUnderNext" } },
		{ "0c2c 0010 002b",                     "cmpi.b",  { "#BHV_THROWN_OBJECT", "BehavCmd(a4)" } },
		{ "671c",                               "beq.s",   { "_puUnderNext" } },
		{ "0c2c 0016 002b",                     "cmpi.b",  { "#BHV_PUT_DOWN_OBJECT", "BehavCmd(a4)" } },
		{ "6714",                               "beq.s",   { "_puUnderNext" } },
		{ "4240",                               "clr.w",   { "d0" } },
		{ "102c 0005",                          "move.b",  { "Height(a4)", "d0" } },
		{ "4bf9 00ff 5400",                     "lea",     { "(Player_X).l", "a5" } },
		{ "d16d 0054",                          "add.w",   { "d0", "Player_HitBoxZEnd-Player_X(a5)" } },
		{ "6000 00d2",                          "bra.w",   { "_puGrab" } },
		{ "49ec 0080",                          "lea",     { "SPRITE_SIZE(a4)", "a4" } },
		{ "51cf ffbc",                          "dbf",     { "d7", "_puUnderLoop" } },
		{ "6100 ff26",                          "bsr.w",   { "_interactScanInit" } },
		{ "d642",                               "add.w",   { "d2", "d3" } },
		{ "4a50",                               "tst.w",   { "(a0)" } },
		{ "6b7a",                               "bmi.s",   { "_puResolve" } },
		{ "0828 0005 000c",                     "btst",    { "#IF_LIFTABLE", "InteractFlags(a0)" } },
		{ "676a",                               "beq.s",   { "_puNext" } },
		{ "0c28 0010 002b",                     "cmpi.b",  { "#BHV_THROWN_OBJECT", "BehavCmd(a0)" } },
		{ "6762",                               "beq.s",   { "_puNext" } },
		{ "0c28 0016 002b",                     "cmpi.b",  { "#BHV_PUT_DOWN_OBJECT", "BehavCmd(a0)" } },
		{ "675a",                               "beq.s",   { "_puNext" } },
		{ "b470 1000",                          "cmp.w",   { "(a0,d1.w)", "d2" } },
		{ "6706",                               "beq.s",   { "_puFacing" } },
		{ "b670 1000",                          "cmp.w",   { "(a0,d1.w)", "d3" } },
		{ "664e",                               "bne.s",   { "_puNext" } },
		{ "0828 0004 000c",                     "btst",    { "#IF_TALKABLE", "InteractFlags(a0)" } },
		{ "6722",                               "beq.s",   { "_puBox" } },
		{ "48a7 c000",                          "movem.w", { "d0-d1", "-(sp)" } },
		{ "1028 0004",                          "move.b",  { "RotationAndSize(a0)", "d0" } },
		{ "0200 00c0",                          "andi.b",  { "#DIR_MASK", "d0" } },
		{ "0a00 0080",                          "eori.b",  { "#DIR_FLIP", "d0" } },
		{ "1239 00ff 5404",                     "move.b",  { "(Player_RotationAndSize).l", "d1" } },
		{ "0201 00c0",                          "andi.b",  { "#$C0", "d1" } },
		{ "b200",                               "cmp.b",   { "d0", "d1" } },
		{ "4c9f 0003",                          "movem.w", { "(sp)+", "d0-d1" } },
		{ "6624",                               "bne.s",   { "_puNext" } },
		{ "b4f0 0002",                          "cmpa.w",  { "SubX(a0,d0.w)", "a2" } },
		{ "621e",                               "bhi.s",   { "_puNext" } },
		{ "b6f0 0000",                          "cmpa.w",  { "(a0,d0.w)", "a3" } },
		{ "6518",                               "bcs.s",   { "_puNext" } },
		{ "b868 0054",                          "cmp.w",   { "HitBoxZEnd(a0)", "d4" } },
		{ "6412",                               "bcc.s",   { "_puNext" } },
		{ "ba68 0012",                          "cmp.w",   { "Z(a0)", "d5" } },
		{ "630c",                               "bls.s",   { "_puNext" } },
		{ "bc68 0012",                          "cmp.w",   { "Z(a0)", "d6" } },
		{ "6506",                               "bcs.s",   { "_puNext" } },
		{ "3c28 0012",                          "move.w",  { "Z(a0)", "d6" } },
		{ "2848",                               "movea.l", { "a0", "a4" } },
		{ "41e8 0080",                          "lea",     { "SPRITE_SIZE(a0)", "a0" } },
		{ "51cf ff84",                          "dbf",     { "d7", "_puLoop" } },
		{ "0c06 00ff",                          "cmpi.b",  { "#$FF", "d6" } },
		{ "6728",                               "beq.s",   { "_puNone" } },
		{ "4240",                               "clr.w",   { "d0" } },
		{ "102c 0005",                          "move.b",  { "Height(a4)", "d0" } },
		{ "4bf9 00ff 5400",                     "lea",     { "(Player_X).l", "a5" } },
		{ "d16d 0054",                          "add.w",   { "d0", "Player_HitBoxZEnd-Player_X(a5)" } },
		{ "6100 ????",                          "bsr.w",   { "ValidateSpritePosition" } },
		{ "6428",                               "bcc.s",   { "_puGrab" } },
		{ "4240",                               "clr.w",   { "d0" } },
		{ "102c 0005",                          "move.b",  { "Height(a4)", "d0" } },
		{ "916d 0054",                          "sub.w",   { "d0", "HitBoxZEnd(a5)" } },
		{ "0829 0005 000c",                     "btst",    { "#IF_LIFTABLE", "InteractFlags(a1)" } },
		{ "6604",                               "bne.s",   { "_puFromValidate" } },
		{ "4a00",                               "tst.b",   { "d0" } },
		{ "4e75",                               "rts",     {  } },
		{ "2849",                               "movea.l", { "a1", "a4" } },
		{ "4240",                               "clr.w",   { "d0" } },
		{ "102c 0005",                          "move.b",  { "Height(a4)", "d0" } },
		{ "4bf9 00ff 5400",                     "lea",     { "(Player_X).l", "a5" } },
		{ "d16d 0054",                          "add.w",   { "d0", "Player_HitBoxZEnd-Player_X(a5)" } },
		{ "13fc {start:b} 00ff 1133",           "move.b",  { "#{start}", "(g_CarryPhase).l" } },
		{ "296c 0032 005e",                     "move.l",  { "BehaviourLUTPtr(a4)", "SavedBehaviourLUTPtr(a4)" } },
		{ "196c 002a 0067",                     "move.b",  { "BehavParam(a4)", "SavedBehavParam(a4)" } },
		{ "196c 002b 0069",                     "move.b",  { "BehavCmd(a4)", "SavedBehavCmd(a4)" } },
		{ "196c 0009 0049",                     "move.b",  { "Speed(a4)", "SavedSpeed(a4)" } },
		{ "99fc 00ff 5400",                     "suba.l",  { "#Player_X", "a4" } },
		{ "33cc 00ff 120c",                     "move.w",  { "a4", "(g_CarriedEntity).l" } },
		{ "4239 00ff 0f8e",                     "clr.b",   { "(g_Controller1State).l" } },
		{ "13fc 0060 00ff 113d",                "move.b",  { "#CTRLBF_AC", "(g_SwordButtonMask).l" } },
		{ "4e40",                               "trap",    { "#$00" } },
		{ "{grab_sound:w}",                     "dc.w",    { "{grab_sound}" } },
		{ "003c 0001",                          "ori",     { "#$01", "ccr" } },
		{ "4e75",                               "rts",     {  } },
	}, { { "grab_sound", "SND_" } } };
	return shape;
}

// CheckTalk (code/gamelogic/playeractions.asm)
const CodeShape::Shape& TalkShape()
{
	static const CodeShape::Shape shape{ "CheckTalk", "code/gamelogic/playeractions.asm", L::TALK_CODE, {
		{ "3039 00ff 542c",                     "move.w",  { "(Player_Action).l", "d0" } },
		{ "0200 0030",                          "andi.b",  { "#$30", "d0" } },
		{ "6600 00be",                          "bne.w",   { "_talkNone" } },
		{ "1039 00ff 5423",                     "move.b",  { "(Player_GroundType).l", "d0" } },
		{ "0200 003f",                          "andi.b",  { "#$3F", "d0" } },
		{ "0c00 {sign_a_first:b}",              "cmpi.b",  { "#{sign_a_first}", "d0" } },
		{ "6508",                               "bcs.s",   { "_talkChkSigns2" } },
		{ "0c00 {sign_a_last:b}",               "cmpi.b",  { "#{sign_a_last}", "d0" } },
		{ "6300 0174",                          "bls.w",   { "_signBankA" } },
		{ "0c00 {sign_b_first:b}",              "cmpi.b",  { "#{sign_b_first}", "d0" } },
		{ "6508",                               "bcs.s",   { "_talkScan" } },
		{ "0c00 {sign_b_last:b}",               "cmpi.b",  { "#{sign_b_last}", "d0" } },
		{ "6300 011e",                          "bls.w",   { "_signBankB" } },
		{ "6100 fde6",                          "bsr.w",   { "_interactScanInit" } },
		{ "4a50",                               "tst.w",   { "(a0)" } },
		{ "6b54",                               "bmi.s",   { "_talkResolve" } },
		{ "0828 0004 000c",                     "btst",    { "#IF_TALKABLE", "InteractFlags(a0)" } },
		{ "6744",                               "beq.s",   { "_talkNext" } },
		{ "0828 0000 0008",                     "btst",    { "#SF_HIDDEN", "StateFlags(a0)" } },
		{ "663c",                               "bne.s",   { "_talkNext" } },
		{ "3a42",                               "movea.w", { "d2", "a5" } },
		{ "baf0 1000",                          "cmpa.w",  { "(a0,d1.w)", "a5" } },
		{ "6718",                               "beq.s",   { "_talkBox" } },
		{ "dac3",                               "adda.w",  { "d3", "a5" } },
		{ "baf0 1000",                          "cmpa.w",  { "(a0,d1.w)", "a5" } },
		{ "6710",                               "beq.s",   { "_talkBox" } },
		{ "dac3",                               "adda.w",  { "d3", "a5" } },
		{ "baf0 1000",                          "cmpa.w",  { "(a0,d1.w)", "a5" } },
		{ "6708",                               "beq.s",   { "_talkBox" } },
		{ "dac3",                               "adda.w",  { "d3", "a5" } },
		{ "baf0 1000",                          "cmpa.w",  { "(a0,d1.w)", "a5" } },
		{ "661c",                               "bne.s",   { "_talkNext" } },
		{ "b4f0 0002",                          "cmpa.w",  { "SubX(a0,d0.w)", "a2" } },
		{ "6216",                               "bhi.s",   { "_talkNext" } },
		{ "b6f0 0000",                          "cmpa.w",  { "(a0,d0.w)", "a3" } },
		{ "6510",                               "bcs.s",   { "_talkNext" } },
		{ "b868 0054",                          "cmp.w",   { "HitBoxZEnd(a0)", "d4" } },
		{ "640a",                               "bcc.s",   { "_talkNext" } },
		{ "ba68 0012",                          "cmp.w",   { "Z(a0)", "d5" } },
		{ "6304",                               "bls.s",   { "_talkNext" } },
		{ "2848",                               "movea.l", { "a0", "a4" } },
		{ "4246",                               "clr.w",   { "d6" } },
		{ "41e8 0080",                          "lea",     { "SPRITE_SIZE(a0)", "a0" } },
		{ "51cf ffaa",                          "dbf",     { "d7", "_talkLoop" } },
		{ "4a46",                               "tst.w",   { "d6" } },
		{ "6a00 0042",                          "bpl.w",   { "_talkStart" } },
		{ "48a7 5800",                          "movem.w", { "d1/d3-d4", "-(sp)" } },
		{ "0441 0018",                          "subi.w",  { "#$18", "d1" } },
		{ "dcfb 102e",                          "adda.w",  { "_CounterOffsets(pc,d1.w)", "a6" } },
		{ "182e 0001",                          "move.b",  { "$1(a6)", "d4" } },
		{ "0204 003f",                          "andi.b",  { "#$3F", "d4" } },
		{ "0c04 {counter_floor:b}",             "cmpi.b",  { "#{counter_floor}", "d4" } },
		{ "6616",                               "bne.s",   { "_talkRestore" } },
		{ "e94b",                               "lsl.w",   { "#4", "d3" } },
		{ "d443",                               "add.w",   { "d3", "d2" } },
		{ "4c9f 001a",                          "movem.w", { "(sp)+", "d1/d3-d4" } },
		{ "41f9 00ff 5480",                     "lea",     { "(Sprite1_X).l", "a0" } },
		{ "3e3c 000e",                          "move.w",  { "#$E", "d7" } },
		{ "6000 ff74",                          "bra.w",   { "_talkLoop" } },
		{ "4c9f 001a",                          "movem.w", { "(sp)+", "d1/d3-d4" } },
		{ "4a00",                               "tst.b",   { "d0" } },
		{ "4e75",                               "rts",     {  } },
		{ "0002",                               "dc.w",    { "$0002" } },
		{ "fffe",                               "dc.w",    { "-$0002" } },
		{ "0094",                               "dc.w",    { "$0094" } },
		{ "ff6c",                               "dc.w",    { "-$0094" } },
		{ "204c",                               "movea.l", { "a4", "a0" } },
		{ "23c8 00ff 187c",                     "move.l",  { "a0", "(g_TalkingSprite).l" } },
		{ "1028 0004",                          "move.b",  { "RotationAndSize(a0)", "d0" } },
		{ "48e7 8080",                          "movem.l", { "d0/a0", "-(sp)" } },
		{ "1028 003a",                          "move.b",  { "Dialogue(a0)", "d0" } },
		{ "e408",                               "lsr.b",   { "#2", "d0" } },
		{ "13c0 00ff 1141",                     "move.b",  { "d0", "(g_currentSpeakerScriptID).l" } },
		{ "0828 0000 000c",                     "btst",    { "#IF_NO_ROTATE", "InteractFlags(a0)" } },
		{ "6600 00e0",                          "bne.w",   { "_talkNoFace" } },
		{ "0228 003f 0004",                     "andi.b",  { "#($FF-DIR_MASK)", "RotationAndSize(a0)" } },
		{ "1039 00ff 5404",                     "move.b",  { "(Player_RotationAndSize).l", "d0" } },
		{ "0200 00c0",                          "andi.b",  { "#$C0", "d0" } },
		{ "0a00 0080",                          "eori.b",  { "#DIR_FLIP", "d0" } },
		{ "8128 0004",                          "or.b",    { "d0", "RotationAndSize(a0)" } },
		{ "6100 00e4",                          "bsr.w",   { "_setNpcTalkPose" } },
		{ "6100 ????",                          "bsr.w",   { "LoadSprites" } },
		{ "6100 ????",                          "bsr.w",   { "FlushDMACopyQueue" } },
		{ "4eb9 0002 ????",                     "jsr",     { "(j_PlayerTalk).l" } },
		{ "6100 00c2",                          "bsr.w",   { "_processPendingDialogue" } },
		{ "4cdf 0101",                          "movem.l", { "(sp)+", "d0/a0" } },
		{ "1140 0004",                          "move.b",  { "d0", "RotationAndSize(a0)" } },
		{ "6100 00c6",                          "bsr.w",   { "_setNpcTalkPose" } },
		{ "6100 ????",                          "bsr.w",   { "LoadSprites" } },
		{ "0239 0060 00ff 0f8e",                "andi.b",  { "#CTRLBF_AC", "(g_Controller1State).l" } },
		{ "13fc 0060 00ff 113d",                "move.b",  { "#CTRLBF_AC", "(g_SwordButtonMask).l" } },
		{ "003c 0001",                          "ori",     { "#$01", "ccr" } },
		{ "4e75",                               "rts",     {  } },
		{ "0c00 {sign_b_split:b}",              "cmpi.b",  { "#{sign_b_split}", "d0" } },
		{ "6410",                               "bcc.s",   { "_signBankBFace" } },
		{ "1239 00ff 5404",                     "move.b",  { "(Player_RotationAndSize).l", "d1" } },
		{ "0201 00c0",                          "andi.b",  { "#$C0", "d1" } },
		{ "6600 fed2",                          "bne.w",   { "_talkScan" } },
		{ "6026",                               "bra.s",   { "_signTalkB" } },
		{ "1239 00ff 5404",                     "move.b",  { "(Player_RotationAndSize).l", "d1" } },
		{ "0201 00c0",                          "andi.b",  { "#$C0", "d1" } },
		{ "0c01 {sign_facing:b}",               "cmpi.b",  { "#{sign_facing}", "d1" } },
		{ "6600 febe",                          "bne.w",   { "_talkScan" } },
		{ "6012",                               "bra.s",   { "_signTalkB" } },
		{ "1239 00ff 5404",                     "move.b",  { "(Player_RotationAndSize).l", "d1" } },
		{ "0201 00c0",                          "andi.b",  { "#$C0", "d1" } },
		{ "0c01 00c0",                          "cmpi.b",  { "#$C0", "d1" } },
		{ "6600 fe9c",                          "bne.w",   { "_talkChkSigns2" } },
		{ "0400 {sign_b_base:b}",               "subi.b",  { "#{sign_b_base}", "d0" } },
		{ "0200 {sign_slot_mask:b}",            "andi.b",  { "#{sign_slot_mask}", "d0" } },
		{ "{sign_b_slot:q=5000}",               "addq.b",  { "#{sign_b_slot}", "d0" } },
		{ "602e",                               "bra.s",   { "_signTalk" } },
		{ "0c00 {sign_a_split:b}",              "cmpi.b",  { "#{sign_a_split}", "d0" } },
		{ "6410",                               "bcc.s",   { "_signBankAFace" } },
		{ "1239 00ff 5404",                     "move.b",  { "(Player_RotationAndSize).l", "d1" } },
		{ "0201 00c0",                          "andi.b",  { "#$C0", "d1" } },
		{ "6600 fe7c",                          "bne.w",   { "_talkChkSigns2" } },
		{ "6012",                               "bra.s",   { "_signTalkA" } },
		{ "1239 00ff 5404",                     "move.b",  { "(Player_RotationAndSize).l", "d1" } },
		{ "0201 00c0",                          "andi.b",  { "#$C0", "d1" } },
		{ "0c01 {sign_facing:b}",               "cmpi.b",  { "#{sign_facing}", "d1" } },
		{ "6600 fe68",                          "bne.w",   { "_talkChkSigns2" } },
		{ "{sign_a_base:q=5100}",               "subq.b",  { "#{sign_a_base}", "d0" } },
		{ "0200 {sign_slot_mask:b}",            "andi.b",  { "#{sign_slot_mask}", "d0" } },
		{ "13c0 00ff 1141",                     "move.b",  { "d0", "(g_currentSpeakerScriptID).l" } },
		{ "4eb9 0002 ????",                     "jsr",     { "(j_PlayerTalk).l" } },
		{ "6100 0016",                          "bsr.w",   { "_processPendingDialogue" } },
		{ "6000 ff62",                          "bra.w",   { "_talkFinish" } },
		{ "4eb9 0002 ????",                     "jsr",     { "(j_PlayerTalk).l" } },
		{ "6108",                               "bsr.s",   { "_processPendingDialogue" } },
		{ "4cdf 0101",                          "movem.l", { "(sp)+", "d0/a0" } },
		{ "6000 ff52",                          "bra.w",   { "_talkFinish" } },
		{ "3039 00ff 1926",                     "move.w",  { "(g_PendingCutsceneAction).l", "d0" } },
		{ "6b06",                               "bmi.s",   { "_ppdDone" } },
		{ "4eb9 0001 0320",                     "jsr",     { "(j_ProcessDialogueScriptAction).l" } },
		{ "4e75",                               "rts",     {  } },
		{ "1028 0004",                          "move.b",  { "RotationAndSize(a0)", "d0" } },
		{ "0600 0040",                          "addi.b",  { "#$40", "d0" } },
		{ "0200 0080",                          "andi.b",  { "#$80", "d0" } },
		{ "6704",                               "beq.s",   { "_ntpSet" } },
		{ "103c {pose_se_sw:b}",                "move.b",  { "#{pose_se_sw}", "d0" } },
		{ "4880",                               "ext.w",   { "d0" } },
		{ "3140 0024",                          "move.w",  { "d0", "AnimationIndex(a0)" } },
		{ "4268 0026",                          "clr.w",   { "AnimationFrame(a0)" } },
		{ "0228 00f7 0006",                     "andi.b",  { "#($FF-(1<<TS_HFLIP))", "TileSource(a0)" } },
		{ "1028 0004",                          "move.b",  { "RotationAndSize(a0)", "d0" } },
		{ "0200 0040",                          "andi.b",  { "#$40", "d0" } },
		{ "e608",                               "lsr.b",   { "#3", "d0" } },
		{ "8128 0006",                          "or.b",    { "d0", "TileSource(a0)" } },
		{ "0028 0080 000a",                     "ori.b",   { "#(1<<AC_FRAME_DIRTY)", "AnimCtrl(a0)" } },
		{ "4e75",                               "rts",     {  } },
	}, { { "counter_floor", "FLOOR_" }, { "sign_a_first", "FLOOR_" }, { "sign_a_last", "FLOOR_" }, { "sign_b_first", "FLOOR_" }, { "sign_b_last", "FLOOR_" }, { "sign_a_split", "FLOOR_" }, { "sign_b_split", "FLOOR_" }, { "sign_b_base", "FLOOR_" } } };
	return shape;
}

// CheckOpenChest (code/gamelogic/playeractions.asm)
const CodeShape::Shape& ChestShape()
{
	static const CodeShape::Shape shape{ "CheckOpenChest", "code/gamelogic/playeractions.asm", L::CHEST_CODE, {
		{ "6100 fbe8",                          "bsr.w",   { "_interactScanInit" } },
		{ "d642",                               "add.w",   { "d2", "d3" } },
		{ "4a50",                               "tst.w",   { "(a0)" } },
		{ "6b48",                               "bmi.s",   { "_chResolve" } },
		{ "0c28 {graphic:b} 000b",              "cmpi.b",  { "#{graphic}", "SpriteGraphic(a0)" } },
		{ "6638",                               "bne.s",   { "_chNext" } },
		{ "0828 0000 0008",                     "btst",    { "#SF_HIDDEN", "StateFlags(a0)" } },
		{ "6630",                               "bne.s",   { "_chNext" } },
		{ "b470 1000",                          "cmp.w",   { "(a0,d1.w)", "d2" } },
		{ "6706",                               "beq.s",   { "_chBox" } },
		{ "b670 1000",                          "cmp.w",   { "(a0,d1.w)", "d3" } },
		{ "6624",                               "bne.s",   { "_chNext" } },
		{ "b4f0 0002",                          "cmpa.w",  { "SubX(a0,d0.w)", "a2" } },
		{ "621e",                               "bhi.s",   { "_chNext" } },
		{ "b6f0 0000",                          "cmpa.w",  { "(a0,d0.w)", "a3" } },
		{ "6518",                               "bcs.s",   { "_chNext" } },
		{ "b868 0054",                          "cmp.w",   { "HitBoxZEnd(a0)", "d4" } },
		{ "6412",                               "bcc.s",   { "_chNext" } },
		{ "ba68 0012",                          "cmp.w",   { "Z(a0)", "d5" } },
		{ "630c",                               "bls.s",   { "_chNext" } },
		{ "bc68 0012",                          "cmp.w",   { "Z(a0)", "d6" } },
		{ "6506",                               "bcs.s",   { "_chNext" } },
		{ "3c28 0012",                          "move.w",  { "Z(a0)", "d6" } },
		{ "2848",                               "movea.l", { "a0", "a4" } },
		{ "41e8 0080",                          "lea",     { "SPRITE_SIZE(a0)", "a0" } },
		{ "51cf ffb6",                          "dbf",     { "d7", "_chLoop" } },
		{ "0c06 00ff",                          "cmpi.b",  { "#$FF", "d6" } },
		{ "6700 ????",                          "beq.w",   { "_chNone" } },
		{ "102c 0036",                          "move.b",  { "GoldOrChestContents(a4)", "d0" } },
		{ "6b00 ????",                          "bmi.w",   { "_chNone" } },
		{ "0c00 {empty:b}",                     "cmpi.b",  { "#{empty}", "d0" } },
		{ "6700 ????",                          "beq.w",   { "_chEmpty" } },
		{ "4880",                               "ext.w",   { "d0" } },
		{ "33c0 00ff 1196",                     "move.w",  { "d0", "(g_CurrentTextItem).l" } },
		{ "48a7 8000",                          "movem.w", { "d0", "-(sp)" } },
		{ "6100 ????",                          "bsr.w",   { "_chestOpenAnim" } },
		{ "4eb9 0002 ????",                     "jsr",     { "(j_SetUpTextbox).l" } },
		{ "4c9f 0001",                          "movem.w", { "(sp)+", "d0" } },
		{ "0c00 {life_stock:b}",                "cmpi.b",  { "#{life_stock}", "d0" } },
		{ "6756",                               "beq.s",   { "_chGive" } },
		{ "0c00 {gold_first:b}",                "cmpi.b",  { "#{gold_first}", "d0" } },
		{ "653c",                               "bcs.s",   { "_chItem" } },
		{ "0400 {gold_first:b}",                "subi.b",  { "#{gold_first}", "d0" } },
		{ "4880",                               "ext.w",   { "d0" } },
		{ "d000",                               "add.b",   { "d0", "d0" } },
		{ "303b 002a",                          "move.w",  { "GoldAmounts(pc,d0.w)", "d0" } },
		{ "48c0",                               "ext.l",   { "d0" } },
		{ "23c0 00ff 1878",                     "move.l",  { "d0", "(g_PrintNumericDwordValue).l" } },
		{ "4eb9 0001 0328",                     "jsr",     { "(j_AddGold).l" } },
		{ "4eb9 0009 b00c",                     "jsr",     { "(j_OpenChest).l" } },
		{ "4e40",                               "trap",    { "#$00" } },
		{ "{jingle:w}",                         "dc.w",    { "{jingle}" } },
		{ "303c {gold_string:w}",               "move.w",  { "#{gold_string}", "d0" } },
		{ "4eb9 0002 ????",                     "jsr",     { "(j_PrintString).l" } },
		{ "6100 ????",                          "bsr.w",   { "RestoreBGM" } },
		{ "????",                               "bra.s",   { "_chHUD" } },
	}, { { "graphic", "SpriteB_" }, { "life_stock", "ITM_" }, { "gold_first", "ITM_" }, { "jingle", "SND_" } } };
	return shape;
}

// GoldAmounts (code/gamelogic/playeractions.asm)
const CodeShape::Shape& ChestGiveShape()
{
	static const CodeShape::Shape shape{ "GoldAmounts", "code/gamelogic/playeractions.asm", L::CHEST_GIVE_CODE, {
		{ "{gold_0:w}",                         "dc.w",    { "{gold_0}" } },
		{ "{gold_1:w}",                         "dc.w",    { "{gold_1}" } },
		{ "{gold_2:w}",                         "dc.w",    { "{gold_2}" } },
		{ "{gold_3:w}",                         "dc.w",    { "{gold_3}" } },
		{ "4eb9 0002 ????",                     "jsr",     { "(j_GetItemQtyAndMaxQty).l" } },
		{ "0c01 {full_count:b}",                "cmpi.b",  { "#{full_count}", "d1" } },
		{ "6700 ????",                          "beq.w",   { "_chFull" } },
		{ "5201",                               "addq.b",  { "#1", "d1" } },
		{ "6602",                               "bne.s",   { "_chGive" } },
		{ "5201",                               "addq.b",  { "#1", "d1" } },
		{ "48a7 c000",                          "movem.w", { "d0-d1", "-(sp)" } },
		{ "4eb9 0009 b00c",                     "jsr",     { "(j_OpenChest).l" } },
		{ "4e40",                               "trap",    { "#$00" } },
		{ "{jingle:w}",                         "dc.w",    { "{jingle}" } },
	}, { { "jingle", "SND_" } } };
	return shape;
}

// GoldAmounts (code/gamelogic/playeractions.asm)
const CodeShape::Shape& ChestTailShape()
{
	static const CodeShape::Shape shape{ "GoldAmounts", "code/gamelogic/playeractions.asm", L::CHEST_TAIL_CODE, {
		{ "303c {found_string:w}",              "move.w",  { "#{found_string}", "d0" } },
		{ "4eb9 0002 ????",                     "jsr",     { "(j_PrintString).l" } },
		{ "6100 ????",                          "bsr.w",   { "RestoreBGM" } },
		{ "4c9f 0003",                          "movem.w", { "(sp)+", "d0-d1" } },
		{ "0c00 {life_stock:b}",                "cmpi.b",  { "#{life_stock}", "d0" } },
		{ "671e",                               "beq.s",   { "_chLifestock" } },
		{ "4eb9 0002 ????",                     "jsr",     { "(j_GetItem).l" } },
		{ "4a00",                               "tst.b",   { "d0" } },
		{ "663a",                               "bne.s",   { "_chOpenAnim" } },
		{ "4eb9 0001 0368",                     "jsr",     { "(j_UpdateEkeEkeHUD).l" } },
		{ "4eb9 0001 036c",                     "jsr",     { "(j_MarkHUDForUpdate).l" } },
		{ "4eb9 0001 0340",                     "jsr",     { "(j_RefreshHUD).l" } },
		{ "6026",                               "bra.s",   { "_chOpenAnim" } },
		{ "303c {max_health_gain:w}",           "move.w",  { "#{max_health_gain}", "d0" } },
		{ "4bf9 00ff 5400",                     "lea",     { "(Player_X).l", "a5" } },
		{ "4eb9 0001 0370",                     "jsr",     { "(j_AddToMaxHealth).l" } },
		{ "303c {health_gain:w}",               "move.w",  { "#{health_gain}", "d0" } },
		{ "4eb9 0001 0338",                     "jsr",     { "(j_AddHealth).l" } },
		{ "4eb9 0001 036c",                     "jsr",     { "(j_MarkHUDForUpdate).l" } },
		{ "4eb9 0001 0340",                     "jsr",     { "(j_RefreshHUD).l" } },
		{ "397c {opened_frame:w} 0026",         "move.w",  { "#{opened_frame}", "AnimationFrame(a4)" } },
		{ "002c 0080 000a",                     "ori.b",   { "#(1<<AC_FRAME_DIRTY)", "AnimCtrl(a4)" } },
		{ "6100 ????",                          "bsr.w",   { "LoadSprites" } },
		{ "6100 ????",                          "bsr.w",   { "UpdateAnimTiles" } },
		{ "6100 ????",                          "bsr.w",   { "FlushDMACopyQueue" } },
		{ "4eb9 0002 ????",                     "jsr",     { "(j_SetUpTextDisplay).l" } },
		{ "6012",                               "bra.s",   { "_chDone" } },
		{ "303c {full_string:w}",               "move.w",  { "#{full_string}", "d0" } },
		{ "4eb9 0002 ????",                     "jsr",     { "(j_PrintString).l" } },
		{ "4eb9 0002 ????",                     "jsr",     { "(j_SetUpTextDisplay).l" } },
		{ "6166",                               "bsr.s",   { "_chestCloseAnim" } },
		{ "4239 00ff 0f8e",                     "clr.b",   { "(g_Controller1State).l" } },
		{ "13fc 0060 00ff 113d",                "move.b",  { "#CTRLBF_AC", "(g_SwordButtonMask).l" } },
		{ "003c 0001",                          "ori",     { "#$01", "ccr" } },
		{ "4e75",                               "rts",     {  } },
		{ "4a00",                               "tst.b",   { "d0" } },
		{ "4e75",                               "rts",     {  } },
		{ "397c {empty_frame_0:w} 0026",        "move.w",  { "#{empty_frame_0}", "AnimationFrame(a4)" } },
		{ "6162",                               "bsr.s",   { "_chestAnimStep" } },
		{ "397c {empty_frame_1:w} 0026",        "move.w",  { "#{empty_frame_1}", "AnimationFrame(a4)" } },
		{ "615a",                               "bsr.s",   { "_chestAnimStep" } },
		{ "197c {empty_height:b} 0005",         "move.b",  { "#{empty_height}", "Height(a4)" } },
		{ "{empty_raise:q=506C} 0054",          "addq.w",  { "#{empty_raise}", "HitBoxZEnd(a4)" } },
		{ "4eb9 0002 ????",                     "jsr",     { "(j_SetUpTextbox).l" } },
		{ "4eb9 0009 b00c",                     "jsr",     { "(j_OpenChest).l" } },
		{ "303c {empty_string:w}",              "move.w",  { "#{empty_string}", "d0" } },
		{ "4eb9 0002 ????",                     "jsr",     { "(j_PrintString).l" } },
		{ "609c",                               "bra.s",   { "_chText" } },
		{ "397c {open_frame_0:w} 0026",         "move.w",  { "#{open_frame_0}", "AnimationFrame(a4)" } },
		{ "6130",                               "bsr.s",   { "_chestAnimStep" } },
		{ "397c {open_frame_1:w} 0026",         "move.w",  { "#{open_frame_1}", "AnimationFrame(a4)" } },
		{ "6128",                               "bsr.s",   { "_chestAnimStep" } },
		{ "197c {open_height:b} 0005",          "move.b",  { "#{open_height}", "Height(a4)" } },
		{ "{open_raise:q=506C} 0054",           "addq.w",  { "#{open_raise}", "HitBoxZEnd(a4)" } },
		{ "4e75",                               "rts",     {  } },
		{ "397c {close_frame_0:w} 0026",        "move.w",  { "#{close_frame_0}", "AnimationFrame(a4)" } },
		{ "6114",                               "bsr.s",   { "_chestAnimStep" } },
		{ "397c {close_frame_1:w} 0026",        "move.w",  { "#{close_frame_1}", "AnimationFrame(a4)" } },
		{ "610c",                               "bsr.s",   { "_chestAnimStep" } },
		{ "197c {close_height:b} 0005",         "move.b",  { "#{close_height}", "Height(a4)" } },
		{ "{close_lower:q=516C} 0054",          "subq.w",  { "#{close_lower}", "HitBoxZEnd(a4)" } },
		{ "4e75",                               "rts",     {  } },
		{ "002c 0080 000a",                     "ori.b",   { "#(1<<AC_FRAME_DIRTY)", "AnimCtrl(a4)" } },
		{ "48e7 0008",                          "movem.l", { "a4", "-(sp)" } },
		{ "6100 ????",                          "bsr.w",   { "LoadSprites" } },
		{ "6100 ????",                          "bsr.w",   { "UpdateAnimTiles" } },
		{ "6100 ????",                          "bsr.w",   { "EnableDMAQueueProcessing" } },
		{ "303c {step_wait:w}",                 "move.w",  { "#{step_wait}", "d0" } },
		{ "6100 ????",                          "bsr.w",   { "Sleep" } },
		{ "4cdf 1000",                          "movem.l", { "(sp)+", "a4" } },
		{ "4e75",                               "rts",     {  } },
	}, { { "life_stock", "ITM_" } } };
	return shape;
}

// GoldAmounts (code/gamelogic/playeractions.asm)
const CodeShape::Shape& ChestTailDeShape()
{
	static const CodeShape::Shape shape{ "GoldAmounts", "code/gamelogic/playeractions.asm", L::CHEST_TAIL_DE_CODE, {
		{ "4240",                               "clr.w",   { "d0" } },
		{ "4eb9 0002 2f1c",                     "jsr",     { "(j_GetItemFoundString).l" } },
		{ "4eb9 0002 2e90",                     "jsr",     { "(j_PrintString).l" } },
		{ "6100 9702",                          "bsr.w",   { "RestoreBGM" } },
		{ "4c9f 0003",                          "movem.w", { "(sp)+", "d0-d1" } },
		{ "0c00 {life_stock:b}",                "cmpi.b",  { "#{life_stock}", "d0" } },
		{ "671e",                               "beq.s",   { "_chLifestock" } },
		{ "4eb9 0002 2f08",                     "jsr",     { "(j_GetItem).l" } },
		{ "4a00",                               "tst.b",   { "d0" } },
		{ "663a",                               "bne.s",   { "_chOpenAnim" } },
		{ "4eb9 0001 0368",                     "jsr",     { "(j_UpdateEkeEkeHUD).l" } },
		{ "4eb9 0001 036c",                     "jsr",     { "(j_MarkHUDForUpdate).l" } },
		{ "4eb9 0001 0340",                     "jsr",     { "(j_RefreshHUD).l" } },
		{ "6026",                               "bra.s",   { "_chOpenAnim" } },
		{ "303c {max_health_gain:w}",           "move.w",  { "#{max_health_gain}", "d0" } },
		{ "4bf9 00ff 5400",                     "lea",     { "(Player_X).l", "a5" } },
		{ "4eb9 0001 0370",                     "jsr",     { "(j_AddToMaxHealth).l" } },
		{ "303c {health_gain:w}",               "move.w",  { "#{health_gain}", "d0" } },
		{ "4eb9 0001 0338",                     "jsr",     { "(j_AddHealth).l" } },
		{ "4eb9 0001 036c",                     "jsr",     { "(j_MarkHUDForUpdate).l" } },
		{ "4eb9 0001 0340",                     "jsr",     { "(j_RefreshHUD).l" } },
		{ "397c {opened_frame:w} 0026",         "move.w",  { "#{opened_frame}", "AnimationFrame(a4)" } },
		{ "002c 0080 000a",                     "ori.b",   { "#(1<<AC_FRAME_DIRTY)", "AnimCtrl(a4)" } },
		{ "6100 ce6e",                          "bsr.w",   { "LoadSprites" } },
		{ "6100 2bfa",                          "bsr.w",   { "UpdateAnimTiles" } },
		{ "6100 99ee",                          "bsr.w",   { "FlushDMACopyQueue" } },
		{ "4eb9 0002 2ea0",                     "jsr",     { "(j_SetUpTextDisplay).l" } },
		{ "6018",                               "bra.s",   { "_chDone" } },
		{ "303c {full_article:w}",              "move.w",  { "#{full_article}", "d0" } },
		{ "4eb9 0002 2f1c",                     "jsr",     { "(j_GetItemFoundString).l" } },
		{ "4eb9 0002 2e90",                     "jsr",     { "(j_PrintString).l" } },
		{ "4eb9 0002 2ea0",                     "jsr",     { "(j_SetUpTextDisplay).l" } },
		{ "6166",                               "bsr.s",   { "_chestCloseAnim" } },
		{ "4239 00ff 0f8e",                     "clr.b",   { "(g_Controller1State).l" } },
		{ "13fc 0060 00ff 113d",                "move.b",  { "#CTRLBF_AC", "(g_SwordButtonMask).l" } },
		{ "003c 0001",                          "ori",     { "#$01", "ccr" } },
		{ "4e75",                               "rts",     {  } },
		{ "4a00",                               "tst.b",   { "d0" } },
		{ "4e75",                               "rts",     {  } },
		{ "397c {empty_frame_0:w} 0026",        "move.w",  { "#{empty_frame_0}", "AnimationFrame(a4)" } },
		{ "6162",                               "bsr.s",   { "_chestAnimStep" } },
		{ "397c {empty_frame_1:w} 0026",        "move.w",  { "#{empty_frame_1}", "AnimationFrame(a4)" } },
		{ "615a",                               "bsr.s",   { "_chestAnimStep" } },
		{ "197c {empty_height:b} 0005",         "move.b",  { "#{empty_height}", "Height(a4)" } },
		{ "{empty_raise:q=506C} 0054",          "addq.w",  { "#{empty_raise}", "HitBoxZEnd(a4)" } },
		{ "4eb9 0002 2ee8",                     "jsr",     { "(j_SetUpTextbox).l" } },
		{ "4eb9 0009 b00c",                     "jsr",     { "(j_OpenChest).l" } },
		{ "303c {empty_string:w}",              "move.w",  { "#{empty_string}", "d0" } },
		{ "4eb9 0002 2e90",                     "jsr",     { "(j_PrintString).l" } },
		{ "6096",                               "bra.s",   { "_chText" } },
		{ "397c {open_frame_0:w} 0026",         "move.w",  { "#{open_frame_0}", "AnimationFrame(a4)" } },
		{ "6130",                               "bsr.s",   { "_chestAnimStep" } },
		{ "397c {open_frame_1:w} 0026",         "move.w",  { "#{open_frame_1}", "AnimationFrame(a4)" } },
		{ "6128",                               "bsr.s",   { "_chestAnimStep" } },
		{ "197c {open_height:b} 0005",          "move.b",  { "#{open_height}", "Height(a4)" } },
		{ "{open_raise:q=506C} 0054",           "addq.w",  { "#{open_raise}", "HitBoxZEnd(a4)" } },
		{ "4e75",                               "rts",     {  } },
		{ "397c {close_frame_0:w} 0026",        "move.w",  { "#{close_frame_0}", "AnimationFrame(a4)" } },
		{ "6114",                               "bsr.s",   { "_chestAnimStep" } },
		{ "397c {close_frame_1:w} 0026",        "move.w",  { "#{close_frame_1}", "AnimationFrame(a4)" } },
		{ "610c",                               "bsr.s",   { "_chestAnimStep" } },
		{ "197c {close_height:b} 0005",         "move.b",  { "#{close_height}", "Height(a4)" } },
		{ "{close_lower:q=516C} 0054",          "subq.w",  { "#{close_lower}", "HitBoxZEnd(a4)" } },
		{ "4e75",                               "rts",     {  } },
		{ "002c 0080 000a",                     "ori.b",   { "#(1<<AC_FRAME_DIRTY)", "AnimCtrl(a4)" } },
		{ "48e7 0008",                          "movem.l", { "a4", "-(sp)" } },
		{ "6100 cdb6",                          "bsr.w",   { "LoadSprites" } },
		{ "6100 2b42",                          "bsr.w",   { "UpdateAnimTiles" } },
		{ "6100 992c",                          "bsr.w",   { "EnableDMAQueueProcessing" } },
		{ "303c {step_wait:w}",                 "move.w",  { "#{step_wait}", "d0" } },
		{ "6100 9904",                          "bsr.w",   { "Sleep" } },
		{ "4cdf 1000",                          "movem.l", { "(sp)+", "a4" } },
		{ "4e75",                               "rts",     {  } },
	}, { { "life_stock", "ITM_" } } };
	return shape;
}

// ClearTextboxTiles (code/text/textbox.asm)
const CodeShape::Shape& TextWaitShape()
{
	static const CodeShape::Shape shape{ "ClearTextboxTiles", "code/text/textbox.asm", L::TEXT_WAIT_CODE, {
		{ "4a39 00ff 1128",                     "tst.b",   { "(g_PendingBlockCopies).l" } },
		{ "6700 000c",                          "beq.w",   { "_cttStart" } },
		{ "4e71",                               "nop",     {  } },
		{ "4e71",                               "nop",     {  } },
		{ "4eb9 0000 0272",                     "jsr",     { "(j_WaitUntilVBlank).l" } },
	}, {  } };
	return shape;
}

// ClearTextboxTiles (code/text/textbox.asm)
const CodeShape::Shape& TextNoWaitShape()
{
	static const CodeShape::Shape shape{ "ClearTextboxTiles", "code/text/textbox.asm", L::TEXT_NO_WAIT_CODE, {
		{ "41f9 00ff 3900",                     "lea",     { "(g_ScreenBuffer).l", "a0" } },
		{ "6100 ff70",                          "bsr.w",   { "TestIfInventoryIsOpen" } },
	}, {  } };
	return shape;
}

// OpenChest (code/maps/openchest.asm)
const CodeShape::Shape& OpenChestShape()
{
	static const CodeShape::Shape shape{ "OpenChest", "code/maps/openchest.asm", L::OPEN_CHEST_CODE, {
		{ "0c79 {never_marked_room:w} 00ff 1204","cmpi.w",  { "#{never_marked_room}", "(g_CurrentRoom).l" } },
		{ "671e",                               "beq.s",   { "_ocDone" } },
		{ "197c {opened:b} 0036",               "move.b",  { "#{opened}", "GoldOrChestContents(a4)" } },
		{ "4240",                               "clr.w",   { "d0" } },
		{ "102c 0037",                          "move.b",  { "ChestIndex(a4)", "d0" } },
		{ "1200",                               "move.b",  { "d0", "d1" } },
		{ "0201 0007",                          "andi.b",  { "#$07", "d1" } },
		{ "e608",                               "lsr.b",   { "#3", "d0" } },
		{ "41f9 00ff 1080",                     "lea",     { "(g_ChestOpenFlags).l", "a0" } },
		{ "03f0 0000",                          "bset",    { "d1", "(a0,d0.w)" } },
		{ "4e75",                               "rts",     {  } },
	}, { { "never_marked_room", "ROOM_" } } };
	return shape;
}

// LookupSpriteGfxIndex (code/maps/loadroomsprites.asm)
const CodeShape::Shape& ChestRefillShape()
{
	static const CodeShape::Shape shape{ "LookupSpriteGfxIndex", "code/maps/loadroomsprites.asm", L::CHEST_REFILL_CODE, {
		{ "4eb9 0009 b010",                     "jsr",     { "(j_CheckIfChestOpened).l" } },
		{ "6700 00dc",                          "beq.w",   { "_popD0" } },
		{ "0c79 {refill_room:w} 00ff 1204",     "cmpi.w",  { "#{refill_room}", "(g_CurrentRoom).l" } },
		{ "6600 000a",                          "bne.w",   { "_initChest" } },
		{ "03b0 0000",                          "bclr",    { "d1", "(a0,d0.w)" } },
		{ "6000 00c8",                          "bra.w",   { "_popD0" } },
		{ "137c {opened:b} 0036",               "move.b",  { "#{opened}", "GoldOrChestContents(a1)" } },
	}, { { "refill_room", "ROOM_" } } };
	return shape;
}

// ProcessActionButton (code/gamelogic/playeractions.asm)
const CodeShape::Shape& ActionHeadShape()
{
	static const CodeShape::Shape shape{ "ProcessActionButton", "code/gamelogic/playeractions.asm", L::ACTION_HEAD_CODE, {
		{ "0839 0004 00ff 542c",                "btst",    { "#4", "(Player_Action).l" } },
		{ "6600 0088",                          "bne.w",   { "UpdateSwordCharge" } },
		{ "1239 00ff 0f8e",                     "move.b",  { "(g_Controller1State).l", "d1" } },
		{ "c339 00ff 113d",                     "and.b",   { "d1", "(g_SwordButtonMask).l" } },
		{ "1039 00ff 1133",                     "move.b",  { "(g_CarryPhase).l", "d0" } },
		{ "6600 0082",                          "bne.w",   { "_carryUpdate" } },
		{ "1039 00ff 113f",                     "move.b",  { "(g_SwordSwingFrame).l", "d0" } },
		{ "6600 ????",                          "bne.w",   { "_swingAdvance" } },
		{ "4a39 00ff 113d",                     "tst.b",   { "(g_SwordButtonMask).l" } },
		{ "6600 005e",                          "bne.w",   { "UpdateSwordCharge" } },
		{ "1039 00ff 0f8e",                     "move.b",  { "(g_Controller1State).l", "d0" } },
		{ "0200 0060",                          "andi.b",  { "#CTRLBF_AC", "d0" } },
		{ "6750",                               "beq.s",   { "UpdateSwordCharge" } },
		{ "0839 0000 00ff 1153",                "btst",    { "#LPA_NO_PICKUP", "(g_LockPlayerActions).l" } },
		{ "6606",                               "bne.s",   { "_chkChest" } },
		{ "6100 ????",                          "bsr.w",   { "CheckPickUpEntity" } },
		{ "6540",                               "bcs.s",   { "UpdateSwordCharge" } },
		{ "6100 ????",                          "bsr.w",   { "CheckOpenChest" } },
		{ "653a",                               "bcs.s",   { "UpdateSwordCharge" } },
		{ "6100 ????",                          "bsr.w",   { "CheckTalk" } },
		{ "6534",                               "bcs.s",   { "UpdateSwordCharge" } },
		{ "0839 0003 00ff 1146",                "btst",    { "#STATUS_CURSE", "(g_PlayerStatus).l" } },
		{ "662a",                               "bne.s",   { "UpdateSwordCharge" } },
		{ "0839 0001 00ff 1153",                "btst",    { "#LPA_NO_ATTACK", "(g_LockPlayerActions).l" } },
		{ "6620",                               "bne.s",   { "UpdateSwordCharge" } },
		{ "6100 ????",                          "bsr.w",   { "SwordSwing" } },
		{ "4a79 00ff 12ec",                     "tst.w",   { "(g_GoldenStatueTimer).l" } },
		{ "6612",                               "bne.s",   { "_pabRet" } },
		{ "4a39 00ff 114e",                     "tst.b",   { "(g_EquippedSword).l" } },
		{ "671a",                               "beq.s",   { "_uscDone" } },
		{ "303c {cost:w}",                      "move.w",  { "#{cost}", "d0" } },
		{ "4eb9 0001 0334",                     "jsr",     { "(j_DecreaseSwordCharge).l" } },
		{ "4e75",                               "rts",     {  } },
	}, {  } };
	return shape;
}

// SwordSwing (code/gamelogic/playeractions.asm)
const CodeShape::Shape& SwordSwingShape()
{
	static const CodeShape::Shape shape{ "SwordSwing", "code/gamelogic/playeractions.asm", L::SWORD_SWING_CODE, {
		{ "13fc {start:b} 00ff 113f",           "move.b",  { "#{start}", "(g_SwordSwingFrame).l" } },
		{ "0279 f8ff 00ff 542c",                "andi.w",  { "#$F8FF", "(Player_Action).l" } },
		{ "0079 0100 00ff 542c",                "ori.w",   { "#ACT_ATTACK1", "(Player_Action).l" } },
		{ "4a79 00ff 12de",                     "tst.w",   { "(g_ControllerPlayback).l" } },
		{ "6608",                               "bne.s",   { "_swingSnd" } },
		{ "0239 0060 00ff 0f8e",                "andi.b",  { "#CTRLBF_AC", "(g_Controller1State).l" } },
		{ "13fc 0060 00ff 113d",                "move.b",  { "#CTRLBF_AC", "(g_SwordButtonMask).l" } },
		{ "4e40",                               "trap",    { "#$00" } },
		{ "{swing_sound:w}",                    "dc.w",    { "{swing_sound}" } },
		{ "4242",                               "clr.w",   { "d2" } },
		{ "0c79 {prime_at:w} 00ff 120a",        "cmpi.w",  { "#{prime_at}", "(g_SwordChargeMeter).l" } },
		{ "652e",                               "bcs.s",   { "_primeSword" } },
		{ "1239 00ff 114e",                     "move.b",  { "(g_EquippedSword).l", "d1" } },
		{ "0c01 {prime_0:b}",                   "cmpi.b",  { "#{prime_0}", "d1" } },
		{ "6606",                               "bne.s",   { "_chkGaia" } },
		{ "143c {prime_0:b}",                   "move.b",  { "#{prime_0}", "d2" } },
		{ "601c",                               "bra.s",   { "_primeSword" } },
		{ "0c01 {prime_1:b}",                   "cmpi.b",  { "#{prime_1}", "d1" } },
		{ "6606",                               "bne.s",   { "_chkThunder2" } },
		{ "143c {prime_1:b}",                   "move.b",  { "#{prime_1}", "d2" } },
		{ "6010",                               "bra.s",   { "_primeSword" } },
		{ "0c01 {prime_2:b}",                   "cmpi.b",  { "#{prime_2}", "d1" } },
		{ "6606",                               "bne.s",   { "_primeIce" } },
		{ "143c {prime_2:b}",                   "move.b",  { "#{prime_2}", "d2" } },
		{ "6004",                               "bra.s",   { "_primeSword" } },
		{ "143c {prime_default:b}",             "move.b",  { "#{prime_default}", "d2" } },
		{ "33c2 00ff 12e4",                     "move.w",  { "d2", "(g_ChargedSwordW).l" } },
		{ "4e75",                               "rts",     {  } },
	}, { { "swing_sound", "SND_" }, { "prime_0", "ITM_" }, { "prime_1", "ITM_" }, { "prime_2", "ITM_" }, { "prime_default", "ITM_" } } };
	return shape;
}

// SwordSwing (code/gamelogic/playeractions.asm)
const CodeShape::Shape& SwingShape()
{
	static const CodeShape::Shape shape{ "SwordSwing", "code/gamelogic/playeractions.asm", L::SWING_CODE, {
		{ "5200",                               "addq.b",  { "#1", "d0" } },
		{ "13c0 00ff 113f",                     "move.b",  { "d0", "(g_SwordSwingFrame).l" } },
		{ "0279 f8ff 00ff 542c",                "andi.w",  { "#$F8FF", "(Player_Action).l" } },
		{ "0079 0100 00ff 542c",                "ori.w",   { "#ACT_ATTACK1", "(Player_Action).l" } },
		{ "0c00 {attack2:b}",                   "cmpi.b",  { "#{attack2}", "d0" } },
		{ "6554",                               "bcs.s",   { "_swingTail" } },
		{ "6170",                               "bsr.s",   { "_swordWallCheck" } },
		{ "6542",                               "bcs.s",   { "_swingEnd" } },
		{ "0279 f8ff 00ff 542c",                "andi.w",  { "#$F8FF", "(Player_Action).l" } },
		{ "0079 0200 00ff 542c",                "ori.w",   { "#ACT_ATTACK2", "(Player_Action).l" } },
		{ "0c00 {attack3:b}",                   "cmpi.b",  { "#{attack3}", "d0" } },
		{ "653a",                               "bcs.s",   { "_swingTail" } },
		{ "0279 f8ff 00ff 542c",                "andi.w",  { "#$F8FF", "(Player_Action).l" } },
		{ "0079 0300 00ff 542c",                "ori.w",   { "#ACT_ATTACK3", "(Player_Action).l" } },
		{ "0c00 {attack4:b}",                   "cmpi.b",  { "#{attack4}", "d0" } },
		{ "6524",                               "bcs.s",   { "_swingTail" } },
		{ "0279 f8ff 00ff 542c",                "andi.w",  { "#$F8FF", "(Player_Action).l" } },
		{ "0079 0400 00ff 542c",                "ori.w",   { "#ACT_ATTACK4", "(Player_Action).l" } },
		{ "0c00 {end:b}",                       "cmpi.b",  { "#{end}", "d0" } },
		{ "650e",                               "bcs.s",   { "_swingTail" } },
		{ "0279 f8ff 00ff 542c",                "andi.w",  { "#$F8FF", "(Player_Action).l" } },
		{ "4239 00ff 113f",                     "clr.b",   { "(g_SwordSwingFrame).l" } },
		{ "1039 00ff 542d",                     "move.b",  { "(Player_Action+1).l", "d0" } },
		{ "0200 0030",                          "andi.b",  { "#$30", "d0" } },
		{ "6610",                               "bne.s",   { "_swingDone" } },
		{ "4a79 00ff 12de",                     "tst.w",   { "(g_ControllerPlayback).l" } },
		{ "6608",                               "bne.s",   { "_swingDone" } },
		{ "0239 0060 00ff 0f8e",                "andi.b",  { "#CTRLBF_AC", "(g_Controller1State).l" } },
		{ "4e75",                               "rts",     {  } },
		{ "48a7 8000",                          "movem.w", { "d0", "-(sp)" } },
		{ "41f9 00ff 5400",                     "lea",     { "(Player_X).l", "a0" } },
		{ "2028 0018",                          "move.l",  { "Player_HitBoxXStart-Player_X(a0)", "d0" } },
		{ "2228 001c",                          "move.l",  { "HitBoxYStart(a0)", "d1" } },
		{ "48e7 c000",                          "movem.l", { "d0-d1", "-(sp)" } },
		{ "1028 0004",                          "move.b",  { "RotationAndSize(a0)", "d0" } },
		{ "0200 00c0",                          "andi.b",  { "#DIR_MASK", "d0" } },
		{ "6714",                               "beq.s",   { "_swcNE" } },
		{ "0c00 0080",                          "cmpi.b",  { "#DIR_SW", "d0" } },
		{ "631c",                               "bls.s",   { "_swcSESW" } },
		{ "0468 {wall_reach:w} 0018",           "subi.w",  { "#{wall_reach}", "HitBoxXStart(a0)" } },
		{ "0668 {wall_reach:w} 001e",           "addi.w",  { "#{wall_reach}", "HitBoxYEnd(a0)" } },
		{ "601a",                               "bra.s",   { "_swcProbe" } },
		{ "0468 {wall_reach:w} 001c",           "subi.w",  { "#{wall_reach}", "HitBoxYStart(a0)" } },
		{ "0668 {wall_reach:w} 001a",           "addi.w",  { "#{wall_reach}", "HitBoxXEnd(a0)" } },
		{ "600c",                               "bra.s",   { "_swcProbe" } },
		{ "0668 {wall_reach:w} 001a",           "addi.w",  { "#{wall_reach}", "HitBoxXEnd(a0)" } },
		{ "0668 {wall_reach:w} 001e",           "addi.w",  { "#{wall_reach}", "HitBoxYEnd(a0)" } },
		{ "1e3c 00ff",                          "move.b",  { "#$FF", "d7" } },
		{ "6100 ????",                          "bsr.w",   { "GetHighestFloorUnder" } },
		{ "4cdf 0003",                          "movem.l", { "(sp)+", "d0-d1" } },
		{ "2140 0018",                          "move.l",  { "d0", "HitBoxXStart(a0)" } },
		{ "2141 001c",                          "move.l",  { "d1", "HitBoxYStart(a0)" } },
		{ "4c9f 0001",                          "movem.w", { "(sp)+", "d0" } },
		{ "3e28 0012",                          "move.w",  { "Z(a0)", "d7" } },
		{ "b847",                               "cmp.w",   { "d7", "d4" } },
		{ "6204",                               "bhi.s",   { "_swcClink" } },
		{ "4a00",                               "tst.b",   { "d0" } },
		{ "4e75",                               "rts",     {  } },
		{ "4e40",                               "trap",    { "#$00" } },
		{ "{clink_sound:w}",                    "dc.w",    { "{clink_sound}" } },
		{ "003c 0001",                          "ori",     { "#$01", "ccr" } },
		{ "4e75",                               "rts",     {  } },
	}, { { "clink_sound", "SND_" } } };
	return shape;
}

// IncrementSwordCharge (code/gamelogic/playerstats.asm)
const CodeShape::Shape& ChargeShape()
{
	static const CodeShape::Shape shape{ "IncrementSwordCharge", "code/gamelogic/playerstats.asm", L::CHARGE_CODE, {
		{ "3039 00ff 12ec",                     "move.w",  { "(g_GoldenStatueTimer).l", "d0" } },
		{ "670c",                               "beq.s",   { "_ringRate" } },
		{ "5379 00ff 12ec",                     "subq.w",  { "#1", "(g_GoldenStatueTimer).l" } },
		{ "303c {statue_rate:w}",               "move.w",  { "#{statue_rate}", "d0" } },
		{ "6020",                               "bra.s",   { "_applyRate" } },
		{ "303c {ring_rate_0:w}",               "move.w",  { "#{ring_rate_0}", "d0" } },
		{ "0c39 {ring_0:b} 00ff 1151",          "cmpi.b",  { "#{ring_0}", "(g_EquippedRing).l" } },
		{ "6712",                               "beq.s",   { "_applyRate" } },
		{ "303c {ring_rate_1:w}",               "move.w",  { "#{ring_rate_1}", "d0" } },
		{ "0c39 {ring_1:b} 00ff 1151",          "cmpi.b",  { "#{ring_1}", "(g_EquippedRing).l" } },
		{ "6704",                               "beq.s",   { "_applyRate" } },
		{ "303c {base_rate:w}",                 "move.w",  { "#{base_rate}", "d0" } },
	}, { { "ring_0", "ITM_" }, { "ring_1", "ITM_" } } };
	return shape;
}

// PlayerAttack (code/gamelogic/playeranim.asm)
const CodeShape::Shape& AttackPoseShape()
{
	static const CodeShape::Shape shape{ "PlayerAttack", "code/gamelogic/playeranim.asm", L::ATTACK_POSE_CODE, {
		{ "6100 fe88",                          "bsr.w",   { "_markFrameDirty" } },
		{ "4268 0026",                          "clr.w",   { "AnimationFrame(a0)" } },
		{ "0c41 0100",                          "cmpi.w",  { "#$100", "d1" } },
		{ "671e",                               "beq.s",   { "_atkFace" } },
		{ "317c {frame_1:w} 0026",              "move.w",  { "#{frame_1}", "AnimationFrame(a0)" } },
		{ "0c41 0200",                          "cmpi.w",  { "#$200", "d1" } },
		{ "6712",                               "beq.s",   { "_atkFace" } },
		{ "317c {frame_2:w} 0026",              "move.w",  { "#{frame_2}", "AnimationFrame(a0)" } },
		{ "0c41 0300",                          "cmpi.w",  { "#$300", "d1" } },
		{ "6706",                               "beq.s",   { "_atkFace" } },
		{ "317c {frame_3:w} 0026",              "move.w",  { "#{frame_3}", "AnimationFrame(a0)" } },
		{ "1028 0004",                          "move.b",  { "RotationAndSize(a0)", "d0" } },
		{ "0200 00c0",                          "andi.b",  { "#DIR_MASK", "d0" } },
		{ "6716",                               "beq.s",   { "_atkNE" } },
		{ "0c00 0080",                          "cmpi.b",  { "#DIR_SW", "d0" } },
		{ "672c",                               "beq.s",   { "_atkSW" } },
		{ "621c",                               "bhi.s",   { "_atkNW" } },
		{ "317c {towards:w} 0024",              "move.w",  { "#{towards}", "AnimationIndex(a0)" } },
		{ "08e8 0003 0006",                     "bset",    { "#TS_HFLIP", "TileSource(a0)" } },
		{ "4e75",                               "rts",     {  } },
		{ "317c {away:w} 0024",                 "move.w",  { "#{away}", "AnimationIndex(a0)" } },
		{ "08a8 0003 0006",                     "bclr",    { "#TS_HFLIP", "TileSource(a0)" } },
		{ "4e75",                               "rts",     {  } },
		{ "317c {away:w} 0024",                 "move.w",  { "#{away}", "AnimationIndex(a0)" } },
		{ "08e8 0003 0006",                     "bset",    { "#TS_HFLIP", "TileSource(a0)" } },
		{ "4e75",                               "rts",     {  } },
		{ "317c {towards:w} 0024",              "move.w",  { "#{towards}", "AnimationIndex(a0)" } },
		{ "08a8 0003 0006",                     "bclr",    { "#TS_HFLIP", "TileSource(a0)" } },
		{ "4e75",                               "rts",     {  } },
	}, {  } };
	return shape;
}

// UpdateSwordCharge (code/gamelogic/playeractions.asm)
const CodeShape::Shape& CarryShape()
{
	static const CodeShape::Shape shape{ "UpdateSwordCharge", "code/gamelogic/playeractions.asm", L::CARRY_CODE, {
		{ "48a7 8000",                          "movem.w", { "d0", "-(sp)" } },
		{ "61ea",                               "bsr.s",   { "UpdateSwordCharge" } },
		{ "4c9f 0001",                          "movem.w", { "(sp)+", "d0" } },
		{ "43f9 00ff 5400",                     "lea",     { "(Player_X).l", "a1" } },
		{ "3239 00ff 120c",                     "move.w",  { "(g_CarriedEntity).l", "d1" } },
		{ "0c31 007f 1000",                     "cmpi.b",  { "#$7F", "(a1,d1.w)" } },
		{ "6700 0282",                          "beq.w",   { "_carryEnd" } },
		{ "5200",                               "addq.b",  { "#1", "d0" } },
		{ "13c0 00ff 1133",                     "move.b",  { "d0", "(g_CarryPhase).l" } },
		{ "0c00 {grab:b}",                      "cmpi.b",  { "#{grab}", "d0" } },
		{ "6606",                               "bne.s",   { "_carryPhase1" } },
		{ "08f1 0005 1008",                     "bset",    { "#SF_GRABBED", "StateFlags(a1,d1.w)" } },
		{ "0279 ff3f 00ff 542c",                "andi.w",  { "#$FF3F", "(Player_Action).l" } },
		{ "0079 0040 00ff 542c",                "ori.w",   { "#$0040", "(Player_Action).l" } },
		{ "0c00 {lift:b}",                      "cmpi.b",  { "#{lift}", "d0" } },
		{ "6500 0262",                          "bcs.w",   { "_eatAC" } },
		{ "6614",                               "bne.s",   { "_carryLift" } },
		{ "3439 00ff 5412",                     "move.w",  { "(Player_Z).l", "d2" } },
		{ "0642 {lift_height:w}",               "addi.w",  { "#{lift_height}", "d2" } },
		{ "3382 1012",                          "move.w",  { "d2", "Z(a1,d1.w)" } },
		{ "0031 0080 1020",                     "ori.b",   { "#$80", "FallRate(a1,d1.w)" } },
		{ "0279 ff3f 00ff 542c",                "andi.w",  { "#$FF3F", "(Player_Action).l" } },
		{ "0079 0080 00ff 542c",                "ori.w",   { "#$0080", "(Player_Action).l" } },
		{ "0c00 {carried:b}",                   "cmpi.b",  { "#{carried}", "d0" } },
		{ "6500 0234",                          "bcs.w",   { "_eatAC" } },
		{ "660c",                               "bne.s",   { "_carryHold" } },
		{ "08f1 0006 1008",                     "bset",    { "#SF_CARRIED", "StateFlags(a1,d1.w)" } },
		{ "08b1 0005 1008",                     "bclr",    { "#SF_GRABBED", "StateFlags(a1,d1.w)" } },
		{ "0279 ff3f 00ff 542c",                "andi.w",  { "#$FF3F", "(Player_Action).l" } },
		{ "0079 00c0 00ff 542c",                "ori.w",   { "#$00C0", "(Player_Action).l" } },
		{ "0c00 {hold:b}",                      "cmpi.b",  { "#{hold}", "d0" } },
		{ "6500 020e",                          "bcs.w",   { "_eatAC" } },
		{ "6200 0172",                          "bhi.w",   { "_throwPhase" } },
		{ "5339 00ff 1133",                     "subq.b",  { "#1", "(g_CarryPhase).l" } },
		{ "4a39 00ff 113d",                     "tst.b",   { "(g_SwordButtonMask).l" } },
		{ "6600 020a",                          "bne.w",   { "_pabDone" } },
		{ "1039 00ff 0f8e",                     "move.b",  { "(g_Controller1State).l", "d0" } },
		{ "0200 0060",                          "andi.b",  { "#CTRLBF_AC", "d0" } },
		{ "6700 01fc",                          "beq.w",   { "_pabDone" } },
		{ "13fc 0060 00ff 113d",                "move.b",  { "#CTRLBF_AC", "(g_SwordButtonMask).l" } },
		{ "3039 00ff 542c",                     "move.w",  { "(Player_Action).l", "d0" } },
		{ "0200 0030",                          "andi.b",  { "#$30", "d0" } },
		{ "675c",                               "beq.s",   { "_putDown" } },
		{ "d2c1",                               "adda.w",  { "d1", "a1" } },
		{ "2a49",                               "movea.l", { "a1", "a5" } },
		{ "066d {throw_raise:w} 0012",          "addi.w",  { "#{throw_raise}", "Z(a5)" } },
		{ "066d {throw_raise:w} 0054",          "addi.w",  { "#{throw_raise}", "HitBoxZEnd(a5)" } },
		{ "48e7 8000",                          "movem.l", { "d0", "-(sp)" } },
		{ "6100 cc1c",                          "bsr.w",   { "ValidateSpritePosition" } },
		{ "4cdf 0001",                          "movem.l", { "(sp)+", "d0" } },
		{ "640e",                               "bcc.s",   { "_armThrow" } },
		{ "046d {throw_raise:w} 0012",          "subi.w",  { "#{throw_raise}", "Z(a5)" } },
		{ "046d {throw_raise:w} 0054",          "subi.w",  { "#{throw_raise}", "HitBoxZEnd(a5)" } },
		{ "4e75",                               "rts",     {  } },
		{ "0200 0020",                          "andi.b",  { "#CTRLBF_C", "d0" } },
		{ "33fc {thrown:w} 00ff 12e0",          "move.w",  { "#{thrown}", "(g_ThrowBehaviour).l" } },
		{ "5239 00ff 1133",                     "addq.b",  { "#1", "(g_CarryPhase).l" } },
		{ "1039 00ff 0f8e",                     "move.b",  { "(g_Controller1State).l", "d0" } },
		{ "0200 000f",                          "andi.b",  { "#$0F", "d0" } },
		{ "6708",                               "beq.s",   { "_armDone" } },
		{ "13fc {aimed:b} 00ff 12e0",           "move.b",  { "#{aimed}", "(g_ThrowBehaviour).l" } },
		{ "4e75",                               "rts",     {  } },
	}, { { "thrown", "BHV_" }, { "aimed", "THROWPHASE_" } } };
	return shape;
}

// UpdateSwordCharge (code/gamelogic/playeractions.asm)
const CodeShape::Shape& CarryNoCheckShape()
{
	static const CodeShape::Shape shape{ "UpdateSwordCharge", "code/gamelogic/playeractions.asm", L::CARRY_NO_CHECK_CODE, {
		{ "48a7 8000",                          "movem.w", { "d0", "-(sp)" } },
		{ "61ea",                               "bsr.s",   { "UpdateSwordCharge" } },
		{ "4c9f 0001",                          "movem.w", { "(sp)+", "d0" } },
		{ "43f9 00ff 5400",                     "lea",     { "(Player_X).l", "a1" } },
		{ "3239 00ff 120c",                     "move.w",  { "(g_CarriedEntity).l", "d1" } },
		{ "0c31 007f 1000",                     "cmpi.b",  { "#$7F", "(a1,d1.w)" } },
		{ "6700 0256",                          "beq.w",   { "_carryEnd" } },
		{ "5200",                               "addq.b",  { "#1", "d0" } },
		{ "13c0 00ff 1133",                     "move.b",  { "d0", "(g_CarryPhase).l" } },
		{ "0c00 {grab:b}",                      "cmpi.b",  { "#{grab}", "d0" } },
		{ "6606",                               "bne.s",   { "_carryPhase1" } },
		{ "08f1 0005 1008",                     "bset",    { "#SF_GRABBED", "StateFlags(a1,d1.w)" } },
		{ "0279 ff3f 00ff 542c",                "andi.w",  { "#$FF3F", "(Player_Action).l" } },
		{ "0079 0040 00ff 542c",                "ori.w",   { "#$0040", "(Player_Action).l" } },
		{ "0c00 {lift:b}",                      "cmpi.b",  { "#{lift}", "d0" } },
		{ "6500 0236",                          "bcs.w",   { "_eatAC" } },
		{ "6614",                               "bne.s",   { "_carryLift" } },
		{ "3439 00ff 5412",                     "move.w",  { "(Player_Z).l", "d2" } },
		{ "0642 {lift_height:w}",               "addi.w",  { "#{lift_height}", "d2" } },
		{ "3382 1012",                          "move.w",  { "d2", "Z(a1,d1.w)" } },
		{ "0031 0080 1020",                     "ori.b",   { "#$80", "FallRate(a1,d1.w)" } },
		{ "0279 ff3f 00ff 542c",                "andi.w",  { "#$FF3F", "(Player_Action).l" } },
		{ "0079 0080 00ff 542c",                "ori.w",   { "#$0080", "(Player_Action).l" } },
		{ "0c00 {carried:b}",                   "cmpi.b",  { "#{carried}", "d0" } },
		{ "6500 0208",                          "bcs.w",   { "_eatAC" } },
		{ "660c",                               "bne.s",   { "_carryHold" } },
		{ "08f1 0006 1008",                     "bset",    { "#SF_CARRIED", "StateFlags(a1,d1.w)" } },
		{ "08b1 0005 1008",                     "bclr",    { "#SF_GRABBED", "StateFlags(a1,d1.w)" } },
		{ "0279 ff3f 00ff 542c",                "andi.w",  { "#$FF3F", "(Player_Action).l" } },
		{ "0079 00c0 00ff 542c",                "ori.w",   { "#$00C0", "(Player_Action).l" } },
		{ "0c00 {hold:b}",                      "cmpi.b",  { "#{hold}", "d0" } },
		{ "6500 01e2",                          "bcs.w",   { "_eatAC" } },
		{ "6200 0146",                          "bhi.w",   { "_throwPhase" } },
		{ "5339 00ff 1133",                     "subq.b",  { "#1", "(g_CarryPhase).l" } },
		{ "4a39 00ff 113d",                     "tst.b",   { "(g_SwordButtonMask).l" } },
		{ "6600 01de",                          "bne.w",   { "_pabDone" } },
		{ "1039 00ff 0f8e",                     "move.b",  { "(g_Controller1State).l", "d0" } },
		{ "0200 0060",                          "andi.b",  { "#CTRLBF_AC", "d0" } },
		{ "6700 01d0",                          "beq.w",   { "_pabDone" } },
		{ "13fc 0060 00ff 113d",                "move.b",  { "#CTRLBF_AC", "(g_SwordButtonMask).l" } },
		{ "3039 00ff 542c",                     "move.w",  { "(Player_Action).l", "d0" } },
		{ "0200 0030",                          "andi.b",  { "#$30", "d0" } },
		{ "6730",                               "beq.s",   { "_putDown" } },
		{ "0200 0020",                          "andi.b",  { "#CTRLBF_C", "d0" } },
		{ "33fc {thrown:w} 00ff 12e0",          "move.w",  { "#{thrown}", "(g_ThrowBehaviour).l" } },
		{ "5239 00ff 1133",                     "addq.b",  { "#1", "(g_CarryPhase).l" } },
		{ "1039 00ff 0f8e",                     "move.b",  { "(g_Controller1State).l", "d0" } },
		{ "0200 000f",                          "andi.b",  { "#$0F", "d0" } },
		{ "6708",                               "beq.s",   { "_armDone" } },
		{ "13fc {aimed:b} 00ff 12e0",           "move.b",  { "#{aimed}", "(g_ThrowBehaviour).l" } },
		{ "4e75",                               "rts",     {  } },
	}, { { "thrown", "BHV_" }, { "aimed", "THROWPHASE_" } } };
	return shape;
}

// OffsetTbl (code/gamelogic/playeractions.asm)
const CodeShape::Shape& CarryTailShape()
{
	static const CodeShape::Shape shape{ "OffsetTbl", "code/gamelogic/playeractions.asm", L::CARRY_TAIL_CODE, {
		{ "6100 018a",                          "bsr.w",   { "_placeCarriedFwd" } },
		{ "3039 00ff 5454",                     "move.w",  { "(Player_HitBoxZEnd).l", "d0" } },
		{ "4242",                               "clr.w",   { "d2" } },
		{ "1431 1005",                          "move.b",  { "Height(a1,d1.w)", "d2" } },
		{ "9042",                               "sub.w",   { "d2", "d0" } },
		{ "33c0 00ff 5454",                     "move.w",  { "d0", "(Player_HitBoxZEnd).l" } },
		{ "08b1 0006 1008",                     "bclr",    { "#SF_CARRIED", "StateFlags(a1,d1.w)" } },
		{ "08b1 0007 1020",                     "bclr",    { "#FALLR_NO_GRAVITY", "FallRate(a1,d1.w)" } },
		{ "08f1 0006 102c",                     "bset",    { "#ACTBH_REFRESH", "QueuedAction(a1,d1.w)" } },
		{ "1039 00ff 5404",                     "move.b",  { "(Player_RotationAndSize).l", "d0" } },
		{ "0200 00c0",                          "andi.b",  { "#$C0", "d0" } },
		{ "ea08",                               "lsr.b",   { "#5", "d0" } },
		{ "0240 0006",                          "andi.w",  { "#$0006", "d0" } },
		{ "303b 00bc",                          "move.w",  { "OffsetTbl(pc,d0.w)", "d0" } },
		{ "d171 1028",                          "add.w",   { "d0", "HeightmapOffset(a1,d1.w)" } },
		{ "203c 00ff 0000",                     "move.l",  { "#RAM_Start", "d0" } },
		{ "3031 1028",                          "move.w",  { "HeightmapOffset(a1,d1.w)", "d0" } },
		{ "2040",                               "movea.l", { "d0", "a0" } },
		{ "3390 1022",                          "move.w",  { "(a0)", "GroundHeight(a1,d1.w)" } },
		{ "1010",                               "move.b",  { "(a0)", "d0" } },
		{ "e908",                               "lsl.b",   { "#4", "d0" } },
		{ "1380 1039",                          "move.b",  { "d0", "FloorHeight(a1,d1.w)" } },
		{ "0839 {silent_flag:f}",               "testflag", { "{silent_flag}" } },
		{ "6604",                               "bne.s",   { "_dropDone" } },
		{ "4e40",                               "trap",    { "#$00" } },
		{ "{drop_sound:w}",                     "dc.w",    { "{drop_sound}" } },
		{ "5239 00ff 1133",                     "addq.b",  { "#1", "(g_CarryPhase).l" } },
		{ "0239 0060 00ff 0f8e",                "andi.b",  { "#CTRLBF_AC", "(g_Controller1State).l" } },
		{ "4279 00ff 12e0",                     "clr.w",   { "(g_ThrowBehaviour).l" } },
		{ "3039 00ff 5430",                     "move.w",  { "(Player_SpriteUnderneath).l", "d0" } },
		{ "6b5c",                               "bmi.s",   { "_putDone" } },
		{ "41f9 00ff 5400",                     "lea",     { "(Player_X).l", "a0" } },
		{ "d0c0",                               "adda.w",  { "d0", "a0" } },
		{ "1028 002d",                          "move.b",  { "Action1(a0)", "d0" } },
		{ "0200 000f",                          "andi.b",  { "#$0F", "d0" } },
		{ "674a",                               "beq.s",   { "_putDone" } },
		{ "1028 0009",                          "move.b",  { "Speed(a0)", "d0" } },
		{ "0240 000f",                          "andi.w",  { "#$000F", "d0" } },
		{ "1380 1009",                          "move.b",  { "d0", "Speed(a1,d1.w)" } },
		{ "1028 0004",                          "move.b",  { "RotationAndSize(a0)", "d0" } },
		{ "0200 00c0",                          "andi.b",  { "#DIR_MASK", "d0" } },
		{ "0231 003f 1004",                     "andi.b",  { "#($FF-DIR_MASK)", "RotationAndSize(a1,d1.w)" } },
		{ "8131 1004",                          "or.b",    { "d0", "RotationAndSize(a1,d1.w)" } },
		{ "343c {put_down:w}",                  "move.w",  { "#{put_down}", "d2" } },
		{ "0c31 {item:b} 102b",                 "cmpi.b",  { "#{item}", "BehavCmd(a1,d1.w)" } },
		{ "6604",                               "bne.s",   { "_dropParam" } },
		{ "343c {put_down_item:w}",             "move.w",  { "#{put_down_item}", "d2" } },
		{ "3382 102a",                          "move.w",  { "d2", "BehavParam(a1,d1.w)" } },
		{ "1439 00ff 5404",                     "move.b",  { "(Player_RotationAndSize).l", "d2" } },
		{ "0202 00c0",                          "andi.b",  { "#$C0", "d2" } },
		{ "0a02 0080",                          "eori.b",  { "#DIR_FLIP", "d2" } },
		{ "b400",                               "cmp.b",   { "d0", "d2" } },
		{ "6606",                               "bne.s",   { "_putDone" } },
		{ "13bc {delay:b} 102a",                "move.b",  { "#{delay}", "BehavParam(a1,d1.w)" } },
		{ "4e75",                               "rts",     {  } },
		{ "0279 ff3f 00ff 542c",                "andi.w",  { "#$FF3F", "(Player_Action).l" } },
		{ "0079 0080 00ff 542c",                "ori.w",   { "#$0080", "(Player_Action).l" } },
		{ "0c00 {release:b}",                   "cmpi.b",  { "#{release}", "d0" } },
		{ "6500 0082",                          "bcs.w",   { "_eatAC" } },
		{ "665c",                               "bne.s",   { "_throwTail" } },
		{ "3039 00ff 12e0",                     "move.w",  { "(g_ThrowBehaviour).l", "d0" } },
		{ "6776",                               "beq.s",   { "_eatAC" } },
		{ "0c31 {item:b} 102b",                 "cmpi.b",  { "#{item}", "BehavCmd(a1,d1.w)" } },
		{ "660a",                               "bne.s",   { "_throwSet" } },
		{ "0c00 {thrown:b}",                    "cmpi.b",  { "#{thrown}", "d0" } },
		{ "6604",                               "bne.s",   { "_throwSet" } },
		{ "103c {thrown_item:b}",               "move.b",  { "#{thrown_item}", "d0" } },
		{ "3380 102a",                          "move.w",  { "d0", "BehavParam(a1,d1.w)" } },
		{ "1039 00ff 5404",                     "move.b",  { "(Player_RotationAndSize).l", "d0" } },
		{ "0200 00c0",                          "andi.b",  { "#$C0", "d0" } },
		{ "0231 003f 1004",                     "andi.b",  { "#($FF-DIR_MASK)", "RotationAndSize(a1,d1.w)" } },
		{ "8131 1004",                          "or.b",    { "d0", "RotationAndSize(a1,d1.w)" } },
		{ "3039 00ff 5454",                     "move.w",  { "(Player_HitBoxZEnd).l", "d0" } },
		{ "4242",                               "clr.w",   { "d2" } },
		{ "1431 1005",                          "move.b",  { "Height(a1,d1.w)", "d2" } },
		{ "9002",                               "sub.b",   { "d2", "d0" } },
		{ "33c0 00ff 5454",                     "move.w",  { "d0", "(Player_HitBoxZEnd).l" } },
		{ "08b1 0006 1008",                     "bclr",    { "#SF_CARRIED", "StateFlags(a1,d1.w)" } },
		{ "08b1 0007 1020",                     "bclr",    { "#FALLR_NO_GRAVITY", "FallRate(a1,d1.w)" } },
		{ "103c {throw_sound:b}",               "move.b",  { "#{throw_sound}", "d0" } },
		{ "4e40",                               "trap",    { "#$00" } },
		{ "ffff",                               "dc.w",    { "SND_LoadFromD0" } },
		{ "6022",                               "bra.s",   { "_eatAC" } },
		{ "0279 ff3f 00ff 542c",                "andi.w",  { "#$FF3F", "(Player_Action).l" } },
		{ "0079 0040 00ff 542c",                "ori.w",   { "#$0040", "(Player_Action).l" } },
		{ "0c00 {end:b}",                       "cmpi.b",  { "#{end}", "d0" } },
		{ "650c",                               "bcs.s",   { "_eatAC" } },
		{ "4239 00ff 1133",                     "clr.b",   { "(g_CarryPhase).l" } },
		{ "4279 00ff 120c",                     "clr.w",   { "(g_CarriedEntity).l" } },
		{ "4a79 00ff 12de",                     "tst.w",   { "(g_ControllerPlayback).l" } },
		{ "6608",                               "bne.s",   { "_pabDone" } },
		{ "0239 0060 00ff 0f8e",                "andi.b",  { "#CTRLBF_AC", "(g_Controller1State).l" } },
		{ "4e75",                               "rts",     {  } },
		{ "303c {put_down_step:w}",             "move.w",  { "#{put_down_step}", "d0" } },
		{ "48e7 4040",                          "movem.l", { "d1/a1", "-(sp)" } },
		{ "d2c1",                               "adda.w",  { "d1", "a1" } },
		{ "2a49",                               "movea.l", { "a1", "a5" } },
		{ "{put_down_raise:q=506D} 0012",       "addq.w",  { "#{put_down_raise}", "Z(a5)" } },
		{ "{put_down_raise:q=506D} 0054",       "addq.w",  { "#{put_down_raise}", "HitBoxZEnd(a5)" } },
		{ "48e7 0004",                          "movem.l", { "a5", "-(sp)" } },
		{ "611c",                               "bsr.s",   { "_moveEntityFwd" } },
		{ "6100 ????",                          "bsr.w",   { "ValidateSpritePosition" } },
		{ "4cdf 2000",                          "movem.l", { "(sp)+", "a5" } },
		{ "4cdf 0202",                          "movem.l", { "(sp)+", "d1/a1" } },
		{ "640c",                               "bcc.s",   { "_pcfDone" } },
		{ "4cdf 0001",                          "movem.l", { "(sp)+", "d0" } },
		{ "{put_down_raise:q=516D} 0012",       "subq.w",  { "#{put_down_raise}", "Z(a5)" } },
		{ "{put_down_raise:q=516D} 0054",       "subq.w",  { "#{put_down_raise}", "HitBoxZEnd(a5)" } },
		{ "4e75",                               "rts",     {  } },
		{ "1239 00ff 5404",                     "move.b",  { "(Player_RotationAndSize).l", "d1" } },
		{ "0201 00c0",                          "andi.b",  { "#$C0", "d1" } },
		{ "6724",                               "beq.s",   { "_mefNE" } },
		{ "0c01 0080",                          "cmpi.b",  { "#$80", "d1" } },
		{ "672c",                               "beq.s",   { "_mefSW" } },
		{ "620e",                               "bhi.s",   { "_mefNW" } },
		{ "d16d 0014",                          "add.w",   { "d0", "CentreX(a5)" } },
		{ "d16d 0018",                          "add.w",   { "d0", "HitBoxXStart(a5)" } },
		{ "d16d 001a",                          "add.w",   { "d0", "HitBoxXEnd(a5)" } },
		{ "6040",                               "bra.s",   { "_mefSetX" } },
		{ "916d 0014",                          "sub.w",   { "d0", "CentreX(a5)" } },
		{ "916d 0018",                          "sub.w",   { "d0", "HitBoxXStart(a5)" } },
		{ "916d 001a",                          "sub.w",   { "d0", "HitBoxXEnd(a5)" } },
		{ "6032",                               "bra.s",   { "_mefSetX" } },
		{ "916d 0016",                          "sub.w",   { "d0", "CentreY(a5)" } },
		{ "916d 001c",                          "sub.w",   { "d0", "HitBoxYStart(a5)" } },
		{ "916d 001e",                          "sub.w",   { "d0", "HitBoxYEnd(a5)" } },
		{ "600c",                               "bra.s",   { "_mefSetY" } },
		{ "d16d 0016",                          "add.w",   { "d0", "CentreY(a5)" } },
		{ "d16d 001c",                          "add.w",   { "d0", "HitBoxYStart(a5)" } },
		{ "d16d 001e",                          "add.w",   { "d0", "HitBoxYEnd(a5)" } },
		{ "322d 0016",                          "move.w",  { "CentreY(a5)", "d1" } },
		{ "0201 000f",                          "andi.b",  { "#$0F", "d1" } },
		{ "1b41 0003",                          "move.b",  { "d1", "SubY(a5)" } },
		{ "322d 0016",                          "move.w",  { "CentreY(a5)", "d1" } },
		{ "e849",                               "lsr.w",   { "#4", "d1" } },
		{ "1b41 0001",                          "move.b",  { "d1", "Y(a5)" } },
		{ "4e75",                               "rts",     {  } },
		{ "322d 0014",                          "move.w",  { "CentreX(a5)", "d1" } },
		{ "0201 000f",                          "andi.b",  { "#$0F", "d1" } },
		{ "1b41 0002",                          "move.b",  { "d1", "SubX(a5)" } },
		{ "322d 0014",                          "move.w",  { "CentreX(a5)", "d1" } },
		{ "e849",                               "lsr.w",   { "#4", "d1" } },
		{ "1a81",                               "move.b",  { "d1", "(a5)" } },
		{ "4e75",                               "rts",     {  } },
	}, { { "drop_sound", "SND_" }, { "put_down", "BHV_" }, { "item", "BHV_" }, { "put_down_item", "BHV_" }, { "delay", "PUTDOWNPHASE_" }, { "thrown", "BHV_" }, { "thrown_item", "BHV_" }, { "throw_sound", "SND_" } } };
	return shape;
}

// HandleJump (code/gamelogic/playerjump.asm)
const CodeShape::Shape& JumpCarryShape()
{
	static const CodeShape::Shape shape{ "HandleJump", "code/gamelogic/playerjump.asm", L::JUMP_CARRY_CODE, {
		{ "1439 00ff 1133",                     "move.b",  { "(g_CarryPhase).l", "d2" } },
		{ "6706",                               "beq.s",   { "_tryJump" } },
		{ "0c02 {held:b}",                      "cmpi.b",  { "#{held}", "d2" } },
		{ "655e",                               "bcs.s",   { "_jumpDone" } },
	}, {  } };
	return shape;
}

// CheckForMenuOpen (code/inventory/inventorymenu.asm)
const CodeShape::Shape& MenuCarryShape()
{
	static const CodeShape::Shape shape{ "CheckForMenuOpen", "code/inventory/inventorymenu.asm", L::MENU_CARRY_CODE, {
		{ "1039 00ff 1133",                     "move.b",  { "(g_CarryPhase).l", "d0" } },
		{ "6708",                               "beq.s",   { "_openMenu" } },
		{ "0c00 {held:b}",                      "cmpi.b",  { "#{held}", "d0" } },
		{ "6600 0152",                          "bne.w",   { "_cmDone" } },
	}, {  } };
	return shape;
}

// UpdateCarriedSpritePos (code/sprites/spritebehaviours.asm)
const CodeShape::Shape& CarriedPosShape()
{
	static const CodeShape::Shape shape{ "UpdateCarriedSpritePos", "code/sprites/spritebehaviours.asm", L::CARRIED_POS_CODE, {
		{ "082d 0006 0008",                     "btst",    { "#SF_CARRIED", "StateFlags(a5)" } },
		{ "6768",                               "beq.s",   { "_grabbed" } },
		{ "3039 00ff 5454",                     "move.w",  { "(Player_HitBoxZEnd).l", "d0" } },
		{ "3b40 0054",                          "move.w",  { "d0", "HitBoxZEnd(a5)" } },
		{ "4241",                               "clr.w",   { "d1" } },
		{ "122d 0005",                          "move.b",  { "Height(a5)", "d1" } },
		{ "9041",                               "sub.w",   { "d1", "d0" } },
		{ "5240",                               "addq.w",  { "#1", "d0" } },
		{ "3b40 0012",                          "move.w",  { "d0", "Z(a5)" } },
		{ "0c2d {keeps_facing_graphic:b} 000b", "cmpi.b",  { "#{keeps_facing_graphic}", "SpriteGraphic(a5)" } },
		{ "6714",                               "beq.s",   { "_carriedPos" } },
		{ "1039 00ff 5404",                     "move.b",  { "(Player_RotationAndSize).l", "d0" } },
		{ "0200 00c0",                          "andi.b",  { "#$C0", "d0" } },
		{ "022d 003f 0004",                     "andi.b",  { "#($FF-DIR_MASK)", "RotationAndSize(a5)" } },
		{ "812d 0004",                          "or.b",    { "d0", "RotationAndSize(a5)" } },
		{ "2ab9 00ff 5400",                     "move.l",  { "(Player_X).l", "(a5)" } },
		{ "2b79 00ff 5414 0014",                "move.l",  { "(Player_CentreX).l", "CentreX(a5)" } },
		{ "2b79 00ff 5418 0018",                "move.l",  { "(Player_HitBoxXStart).l", "HitBoxXStart(a5)" } },
		{ "2b79 00ff 541c 001c",                "move.l",  { "(Player_HitBoxYStart).l", "HitBoxYStart(a5)" } },
		{ "3b79 00ff 5422 0022",                "move.w",  { "(Player_GroundHeight).l", "GroundHeight(a5)" } },
		{ "3b79 00ff 5428 0028",                "move.w",  { "(Player_HeightmapOffset).l", "HeightmapOffset(a5)" } },
		{ "426d 0030",                          "clr.w",   { "SpriteUnderneath(a5)" } },
		{ "4e75",                               "rts",     {  } },
		{ "082d 0005 0008",                     "btst",    { "#SF_GRABBED", "StateFlags(a5)" } },
		{ "6708",                               "beq.s",   { "_ucsRts" } },
		{ "3b79 00ff 5430 0030",                "move.w",  { "(Player_SpriteUnderneath).l", "SpriteUnderneath(a5)" } },
		{ "4e75",                               "rts",     {  } },
	}, { { "keeps_facing_graphic", "SpriteB_" } } };
	return shape;
}

// ThrowSpeedTable (code/sprites/spritebehaviours.asm)
const CodeShape::Shape& ThrowSpeedShape()
{
	static const CodeShape::Shape shape{ "ThrowSpeedTable", "code/sprites/spritebehaviours.asm", L::THROW_SPEED_CODE, {
		{ "{speed_0:c} {speed_1:c} {speed_2:c} {speed_3:c} {speed_4:c} {speed_5:c} {speed_6:c} {speed_7:c} {speed_8:c} {speed_9:c}","dc.b",    { "{speed_0}", "{speed_1}", "{speed_2}", "{speed_3}", "{speed_4}", "{speed_5}", "{speed_6}", "{speed_7}", "{speed_8}", "{speed_9}" } },
		{ "{speed_10:c} {speed_11:c} {speed_12:c} {speed_13:c} {speed_14:c} {speed_15:c} {speed_16:c} {speed_17:c} {speed_18:c} {speed_19:c}","dc.b",    { "{speed_10}", "{speed_11}", "{speed_12}", "{speed_13}", "{speed_14}", "{speed_15}", "{speed_16}", "{speed_17}", "{speed_18}", "{speed_19}" } },
		{ "{speed_20:c} {speed_21:c} {speed_22:c} {speed_23:c} {speed_24:c} {speed_25:c} {speed_26:c} {speed_27:c} {speed_28:c} {speed_29:c}","dc.b",    { "{speed_20}", "{speed_21}", "{speed_22}", "{speed_23}", "{speed_24}", "{speed_25}", "{speed_26}", "{speed_27}", "{speed_28}", "{speed_29}" } },
		{ "{speed_30:c} {speed_31:c} {speed_32:c} {speed_33:c} {speed_34:c} {speed_35:c} {speed_36:c} {speed_37:c} {speed_38:c} {speed_39:c}","dc.b",    { "{speed_30}", "{speed_31}", "{speed_32}", "{speed_33}", "{speed_34}", "{speed_35}", "{speed_36}", "{speed_37}", "{speed_38}", "{speed_39}" } },
		{ "{speed_40:c} {speed_41:c} {speed_42:c} {speed_43:c} {speed_44:c} {speed_45:c} {speed_46:c} {speed_47:c} {speed_48:c} {speed_49:c}","dc.b",    { "{speed_40}", "{speed_41}", "{speed_42}", "{speed_43}", "{speed_44}", "{speed_45}", "{speed_46}", "{speed_47}", "{speed_48}", "{speed_49}" } },
		{ "{speed_50:c} {speed_51:c} {speed_52:c} {speed_53:c} {speed_54:c} {speed_55:c} {speed_56:c} ff","dc.b",    { "{speed_50}", "{speed_51}", "{speed_52}", "{speed_53}", "{speed_54}", "{speed_55}", "{speed_56}", "$FF" } },
	}, {  } };
	return shape;
}

// EB_ThrownObject (code/sprites/spritebehaviours.asm)
const CodeShape::Shape& ThrownShape()
{
	static const CodeShape::Shape shape{ "EB_ThrownObject", "code/sprites/spritebehaviours.asm", L::THROWN_CODE, {
		{ "102d 002a",                          "move.b",  { "BehavParam(a5)", "d0" } },
		{ "522d 002a",                          "addq.b",  { "#1", "BehavParam(a5)" } },
		{ "0c00 {ride:b}",                      "cmpi.b",  { "#{ride}", "d0" } },
		{ "650c",                               "bcs.s",   { "_toLift" } },
		{ "0c00 {aimed:b}",                     "cmpi.b",  { "#{aimed}", "d0" } },
		{ "652a",                               "bcs.s",   { "_toMove" } },
		{ "0c00 {aimed_ride_end:b}",            "cmpi.b",  { "#{aimed_ride_end}", "d0" } },
		{ "6424",                               "bcc.s",   { "_toMove" } },
		{ "0839 0005 00ff 542d",                "btst",    { "#ACTB_JUMP", "(Player_Action+1).l" } },
		{ "671a",                               "beq.s",   { "_toMove" } },
		{ "3239 00ff 5454",                     "move.w",  { "(Player_HitBoxZEnd).l", "d1" } },
		{ "5241",                               "addq.w",  { "#1", "d1" } },
		{ "3b41 0012",                          "move.w",  { "d1", "Z(a5)" } },
		{ "4247",                               "clr.w",   { "d7" } },
		{ "1e2d 0005",                          "move.b",  { "Height(a5)", "d7" } },
		{ "d247",                               "add.w",   { "d7", "d1" } },
		{ "5341",                               "subq.w",  { "#1", "d1" } },
		{ "3b41 0054",                          "move.w",  { "d1", "HitBoxZEnd(a5)" } },
		{ "4880",                               "ext.w",   { "d0" } },
		{ "103b 0084",                          "move.b",  { "ThrowSpeedTable(pc,d0.w)", "d0" } },
		{ "1b40 0009",                          "move.b",  { "d0", "Speed(a5)" } },
		{ "6100 fac2",                          "bsr.w",   { "MoveSpriteForward" } },
		{ "6400 0096",                          "bcc.w",   { "_toPhase" } },
		{ "4e40",                               "trap",    { "#$00" } },
		{ "{block_sound:w}",                    "dc.w",    { "{block_sound}" } },
		{ "4a07",                               "tst.b",   { "d7" } },
		{ "676c",                               "beq.s",   { "_toVase" } },
		{ "1028 000c",                          "move.b",  { "InteractFlags(a0)", "d0" } },
		{ "0200 0082",                          "andi.b",  { "#$82", "d0" } },
		{ "0c00 0080",                          "cmpi.b",  { "#$80", "d0" } },
		{ "665e",                               "bne.s",   { "_toVase" } },
		{ "0828 0000 0038",                     "btst",    { "#CF_INVINCIBLE", "CombatFlags(a0)" } },
		{ "6656",                               "bne.s",   { "_toVase" } },
		{ "0c68 0001 0078",                     "cmpi.w",  { "#1", "ItemDropProbability(a0)" } },
		{ "6606",                               "bne.s",   { "_toHitEnemy" } },
		{ "4a28 0036",                          "tst.b",   { "GoldOrChestContents(a0)" } },
		{ "6748",                               "beq.s",   { "_toVase" } },
		{ "48e7 0004",                          "movem.l", { "a5", "-(sp)" } },
		{ "102d 0004",                          "move.b",  { "RotationAndSize(a5)", "d0" } },
		{ "0240 00c0",                          "andi.w",  { "#DIR_MASK", "d0" } },
		{ "e518",                               "rol.b",   { "#2", "d0" } },
		{ "0600 {hit_knockback:b}",             "addi.b",  { "#{hit_knockback}", "d0" } },
		{ "bbc8",                               "cmpa.l",  { "a0", "a5" } },
		{ "6506",                               "bcs.s",   { "_toApplyHit" } },
		{ "0868 0006 000c",                     "bchg",    { "#IF_NO_DRAW", "InteractFlags(a0)" } },
		{ "2a48",                               "movea.l", { "a0", "a5" } },
		{ "3b40 0034",                          "move.w",  { "d0", "BehaviourLUTIndex(a5)" } },
		{ "4eb9 0009 b000",                     "jsr",     { "(j_LoadSpriteBehaviour).l" } },
		{ "302d 007c",                          "move.w",  { "Defence(a5)", "d0" } },
		{ "6100 e490",                          "bsr.w",   { "CalculatePlayerDamageOutput" } },
		{ "916d 003e",                          "sub.w",   { "d0", "CurrentHealth(a5)" } },
		{ "6206",                               "bhi.s",   { "_toHitstun" } },
		{ "6100 e03c",                          "bsr.w",   { "MarkEnemyDead" } },
		{ "6008",                               "bra.s",   { "_toHitDone" } },
		{ "6100 df2c",                          "bsr.w",   { "StartEnemyHitstun" } },
		{ "4e40",                               "trap",    { "#$00" } },
		{ "{hit_sound:w}",                      "dc.w",    { "{hit_sound}" } },
		{ "4cdf 2000",                          "movem.l", { "(sp)+", "a5" } },
		{ "0c2d {break_graphic:b} 000b",        "cmpi.b",  { "#{break_graphic}", "SpriteGraphic(a5)" } },
		{ "6612",                               "bne.s",   { "_toBounce" } },
		{ "08ad 0005 000c",                     "bclr",    { "#IF_LIFTABLE", "InteractFlags(a5)" } },
		{ "3b7c {special_animation:w} 002a",    "move.w",  { "#{special_animation}", "BehavParam(a5)" } },
		{ "422d 0009",                          "clr.b",   { "Speed(a5)" } },
		{ "4e75",                               "rts",     {  } },
		{ "0a2d 0080 0004",                     "eori.b",  { "#DIR_FLIP", "RotationAndSize(a5)" } },
		{ "0c2d {aimed_settle:b} 002a",         "cmpi.b",  { "#{aimed_settle}", "BehavParam(a5)" } },
		{ "646c",                               "bcc.s",   { "_toAirChk" } },
		{ "0c2d {aimed:b} 002a",                "cmpi.b",  { "#{aimed}", "BehavParam(a5)" } },
		{ "6408",                               "bcc.s",   { "_toChkStop" } },
		{ "0c2d {drop_settle:b} 002a",          "cmpi.b",  { "#{drop_settle}", "BehavParam(a5)" } },
		{ "645c",                               "bcc.s",   { "_toAirChk" } },
		{ "0c2d {aimed_end:b} 002a",            "cmpi.b",  { "#{aimed_end}", "BehavParam(a5)" } },
		{ "6408",                               "bcc.s",   { "_toRestore" } },
		{ "0c2d {drop_end:b} 002a",             "cmpi.b",  { "#{drop_end}", "BehavParam(a5)" } },
		{ "664a",                               "bne.s",   { "_toRts" } },
		{ "0c2d {thrown:b} 0069",               "cmpi.b",  { "#{thrown}", "SavedBehavCmd(a5)" } },
		{ "6732",                               "beq.s",   { "_toClear" } },
		{ "0c2d {put_down:b} 0069",             "cmpi.b",  { "#{put_down}", "SavedBehavCmd(a5)" } },
		{ "672a",                               "beq.s",   { "_toClear" } },
		{ "0c2d {thrown_item:b} 0069",          "cmpi.b",  { "#{thrown_item}", "SavedBehavCmd(a5)" } },
		{ "6728",                               "beq.s",   { "_toShopIdle" } },
		{ "0c2d {put_down_item:b} 0069",        "cmpi.b",  { "#{put_down_item}", "SavedBehavCmd(a5)" } },
		{ "671a",                               "beq.s",   { "_toClear" } },
		{ "2b6d 005e 0032",                     "move.l",  { "SavedBehaviourLUTPtr(a5)", "BehaviourLUTPtr(a5)" } },
		{ "1b6d 0067 002a",                     "move.b",  { "SavedBehavParam(a5)", "BehavParam(a5)" } },
		{ "1b6d 0069 002b",                     "move.b",  { "SavedBehavCmd(a5)", "BehavCmd(a5)" } },
		{ "1b6d 0049 0009",                     "move.b",  { "SavedSpeed(a5)", "Speed(a5)" } },
		{ "4e75",                               "rts",     {  } },
		{ "426d 002a",                          "clr.w",   { "BehavParam(a5)" } },
		{ "6006",                               "bra.s",   { "_toHalt" } },
		{ "3b7c {item:w} 002a",                 "move.w",  { "#{item}", "BehavParam(a5)" } },
		{ "422d 0009",                          "clr.b",   { "Speed(a5)" } },
		{ "4e75",                               "rts",     {  } },
		{ "102d 002f",                          "move.b",  { "AnimAction1(a5)", "d0" } },
		{ "0200 0030",                          "andi.b",  { "#ACT_AIR_MASK", "d0" } },
		{ "67aa",                               "beq.s",   { "_toRestore" } },
		{ "6098",                               "bra.s",   { "_toChkStop" } },
	}, { { "ride", "THROWPHASE_" }, { "aimed", "THROWPHASE_" }, { "block_sound", "SND_" }, { "hit_sound", "SND_" }, { "break_graphic", "SpriteB_" }, { "special_animation", "BHV_" }, { "aimed_settle", "THROWPHASE_" }, { "drop_settle", "THROWPHASE_" }, { "aimed_end", "THROWPHASE_" }, { "drop_end", "THROWPHASE_" }, { "thrown", "BHV_" }, { "put_down", "BHV_" }, { "thrown_item", "BHV_" }, { "put_down_item", "BHV_" }, { "item", "BHV_" } } };
	return shape;
}

// EB_PutDownObject (code/sprites/spritebehaviours.asm)
const CodeShape::Shape& PutDownObjectShape()
{
	static const CodeShape::Shape shape{ "EB_PutDownObject", "code/sprites/spritebehaviours.asm", L::PUT_DOWN_OBJECT_CODE, {
		{ "102d 002a",                          "move.b",  { "BehavParam(a5)", "d0" } },
		{ "522d 002a",                          "addq.b",  { "#1", "BehavParam(a5)" } },
		{ "4a00",                               "tst.b",   { "d0" } },
		{ "670c",                               "beq.s",   { "_pdMove" } },
		{ "6b56",                               "bmi.s",   { "_pdRts" } },
		{ "102d 002f",                          "move.b",  { "AnimAction1(a5)", "d0" } },
		{ "0200 0030",                          "andi.b",  { "#ACT_AIR_MASK", "d0" } },
		{ "6706",                               "beq.s",   { "_pdRestore" } },
		{ "6100 f98e",                          "bsr.w",   { "MoveSpriteForward" } },
		{ "6446",                               "bcc.s",   { "_pdRts" } },
		{ "0c2d {thrown:b} 0069",               "cmpi.b",  { "#{thrown}", "SavedBehavCmd(a5)" } },
		{ "673a",                               "beq.s",   { "_pdClear" } },
		{ "0c2d {put_down:b} 0069",             "cmpi.b",  { "#{put_down}", "SavedBehavCmd(a5)" } },
		{ "6732",                               "beq.s",   { "_pdClear" } },
		{ "0c2d {thrown_item:b} 0069",          "cmpi.b",  { "#{thrown_item}", "SavedBehavCmd(a5)" } },
		{ "672a",                               "beq.s",   { "_pdClear" } },
		{ "0c2d {put_down_item:b} 0069",        "cmpi.b",  { "#{put_down_item}", "SavedBehavCmd(a5)" } },
		{ "671a",                               "beq.s",   { "_pdShopIdle" } },
		{ "2b6d 005e 0032",                     "move.l",  { "SavedBehaviourLUTPtr(a5)", "BehaviourLUTPtr(a5)" } },
		{ "1b6d 0067 002a",                     "move.b",  { "SavedBehavParam(a5)", "BehavParam(a5)" } },
		{ "1b6d 0069 002b",                     "move.b",  { "SavedBehavCmd(a5)", "BehavCmd(a5)" } },
		{ "1b6d 0049 0009",                     "move.b",  { "SavedSpeed(a5)", "Speed(a5)" } },
		{ "4e75",                               "rts",     {  } },
		{ "3b7c {item:w} 002a",                 "move.w",  { "#{item}", "BehavParam(a5)" } },
		{ "4e75",                               "rts",     {  } },
		{ "426d 002a",                          "clr.w",   { "BehavParam(a5)" } },
		{ "4e75",                               "rts",     {  } },
	}, { { "thrown", "BHV_" }, { "put_down", "BHV_" }, { "thrown_item", "BHV_" }, { "put_down_item", "BHV_" }, { "item", "BHV_" } } };
	return shape;
}

// EB_Item (code/sprites/spritebehaviours.asm)
const CodeShape::Shape& ItemShape()
{
	static const CodeShape::Shape shape{ "EB_Item", "code/sprites/spritebehaviours.asm", L::ITEM_CODE, {
		{ "082d 0006 0008",                     "btst",    { "#SF_CARRIED", "StateFlags(a5)" } },
		{ "6752",                               "beq.s",   { "_shopPutDown" } },
		{ "1039 00ff 542f",                     "move.b",  { "(Player_AnimAction1).l", "d0" } },
		{ "0200 {pose:b}",                      "andi.b",  { "#{pose}", "d0" } },
		{ "0c00 {pose:b}",                      "cmpi.b",  { "#{pose}", "d0" } },
		{ "6640",                               "bne.s",   { "_shopRts" } },
		{ "08ed 0003 0008",                     "bset",    { "#SF_SHOP_LIFTED", "StateFlags(a5)" } },
		{ "6638",                               "bne.s",   { "_shopRts" } },
		{ "13ed 0036 00ff 1903",                "move.b",  { "GoldOrChestContents(a5)", "(g_ShopItemId).l" } },
		{ "4eb9 0002 ????",                     "jsr",     { "(j_RunShopItemPickUp).l" } },
		{ "4a39 00ff 1903",                     "tst.b",   { "(g_ShopItemId).l" } },
		{ "6a1a",                               "bpl.s",   { "_shopMaskAC" } },
		{ "4eb9 001a 4408",                     "jsr",     { "(j_MoveSpriteOffscreen).l" } },
		{ "0479 {consumed_head:w} 00ff 5454",   "subi.w",  { "#{consumed_head}", "(Player_HitBoxZEnd).l" } },
		{ "4239 00ff 1133",                     "clr.b",   { "(g_CarryPhase).l" } },
		{ "4279 00ff 120c",                     "clr.w",   { "(g_CarriedEntity).l" } },
		{ "13fc 0060 00ff 113d",                "move.b",  { "#$60", "(g_SwordButtonMask).l" } },
		{ "4e75",                               "rts",     {  } },
		{ "08ad 0003 0008",                     "bclr",    { "#SF_SHOP_LIFTED", "StateFlags(a5)" } },
		{ "102d 0023",                          "move.b",  { "GroundType(a5)", "d0" } },
		{ "0200 003f",                          "andi.b",  { "#$3F", "d0" } },
		{ "0c00 {counter_floor:b}",             "cmpi.b",  { "#{counter_floor}", "d0" } },
		{ "663c",                               "bne.s",   { "_shopReset" } },
		{ "082d 0004 002d",                     "btst",    { "#ACTB_FALL", "Action1(a5)" } },
		{ "6634",                               "bne.s",   { "_shopReset" } },
		{ "4240",                               "clr.w",   { "d0" } },
		{ "102d 0022",                          "move.b",  { "GroundHeight(a5)", "d0" } },
		{ "e908",                               "lsl.b",   { "#4", "d0" } },
		{ "b06d 0012",                          "cmp.w",   { "Z(a5)", "d0" } },
		{ "6626",                               "bne.s",   { "_shopReset" } },
		{ "08ed 0007 0038",                     "bset",    { "#CF_SHOP_PUTDOWN", "CombatFlags(a5)" } },
		{ "66cc",                               "bne.s",   { "_shopRts" } },
		{ "13ed 0036 00ff 1903",                "move.b",  { "GoldOrChestContents(a5)", "(g_ShopItemId).l" } },
		{ "4eb9 0002 ????",                     "jsr",     { "(j_RunShopItemPutDown).l" } },
		{ "4a39 00ff 1903",                     "tst.b",   { "(g_ShopItemId).l" } },
		{ "6a06",                               "bpl.s",   { "_shopRts2" } },
		{ "4eb9 001a 4408",                     "jsr",     { "(j_MoveSpriteOffscreen).l" } },
		{ "4e75",                               "rts",     {  } },
		{ "08ad 0007 0038",                     "bclr",    { "#CF_SHOP_PUTDOWN", "CombatFlags(a5)" } },
		{ "4e75",                               "rts",     {  } },
	}, { { "counter_floor", "FLOOR_" } } };
	return shape;
}

// EB_SpecialAnimation (code/sprites/spritebehaviours.asm)
const CodeShape::Shape& SpecialAnimationShape()
{
	static const CodeShape::Shape shape{ "EB_SpecialAnimation", "code/sprites/spritebehaviours.asm", L::SPECIAL_ANIMATION_CODE, {
		{ "102d 002a",                          "move.b",  { "BehavParam(a5)", "d0" } },
		{ "522d 002a",                          "addq.b",  { "#1", "BehavParam(a5)" } },
		{ "4a00",                               "tst.b",   { "d0" } },
		{ "6616",                               "bne.s",   { "_saMid" } },
		{ "4e40",                               "trap",    { "#$00" } },
		{ "{sound:w}",                          "dc.w",    { "{sound}" } },
		{ "3b7c {animation:w} 0024",            "move.w",  { "#{animation}", "AnimationIndex(a5)" } },
		{ "426d 0026",                          "clr.w",   { "AnimationFrame(a5)" } },
		{ "08ed 0007 0048",                     "bset",    { "#RF_LAYOUT_DIRTY", "RenderFlags(a5)" } },
		{ "4e75",                               "rts",     {  } },
		{ "0c00 {frame_1_at:b}",                "cmpi.b",  { "#{frame_1_at}", "d0" } },
		{ "6614",                               "bne.s",   { "_saLate" } },
		{ "3b7c {animation:w} 0024",            "move.w",  { "#{animation}", "AnimationIndex(a5)" } },
		{ "3b7c {frame_1:w} 0026",              "move.w",  { "#{frame_1}", "AnimationFrame(a5)" } },
		{ "08ed 0007 0048",                     "bset",    { "#RF_LAYOUT_DIRTY", "RenderFlags(a5)" } },
		{ "4e75",                               "rts",     {  } },
		{ "0c00 {frame_2_at:b}",                "cmpi.b",  { "#{frame_2_at}", "d0" } },
		{ "6534",                               "bcs.s",   { "_saRts" } },
		{ "6620",                               "bne.s",   { "_saFlicker" } },
		{ "3b7c {animation:w} 0024",            "move.w",  { "#{animation}", "AnimationIndex(a5)" } },
		{ "3b7c {frame_2:w} 0026",              "move.w",  { "#{frame_2}", "AnimationFrame(a5)" } },
		{ "08ed 0007 0048",                     "bset",    { "#RF_LAYOUT_DIRTY", "RenderFlags(a5)" } },
		{ "046d {shrink:w} 0054",               "subi.w",  { "#{shrink}", "HitBoxZEnd(a5)" } },
		{ "042d {shrink_height:b} 0005",        "subi.b",  { "#{shrink_height}", "Height(a5)" } },
		{ "4e75",                               "rts",     {  } },
		{ "086d 0006 000c",                     "bchg",    { "#IF_NO_DRAW", "InteractFlags(a5)" } },
		{ "0c00 {hide_at:b}",                   "cmpi.b",  { "#{hide_at}", "d0" } },
		{ "6506",                               "bcs.s",   { "_saRts" } },
		{ "4ef9 001a 4400",                     "jmp",     { "(j_HideSprite).l" } },
		{ "4e75",                               "rts",     {  } },
	}, { { "sound", "SND_" } } };
	return shape;
}

// GainItem (code/scripthandling/shops/shopactions.asm)
const CodeShape::Shape& GainItemShape()
{
	static const CodeShape::Shape shape{ "GainItem", "code/scripthandling/shops/shopactions.asm", L::GAIN_ITEM_CODE, {
		{ "48e7 e040",                          "movem.l", { "d0-d2/a1", "-(sp)" } },
		{ "4242",                               "clr.w",   { "d2" } },
		{ "1439 00ff 1903",                     "move.b",  { "(g_ShopItemId).l", "d2" } },
		{ "33c2 00ff 1196",                     "move.w",  { "d2", "(g_CurrentTextItem).l" } },
		{ "3002",                               "move.w",  { "d2", "d0" } },
		{ "6100 ????",                          "bsr.w",   { "GetRemainingItemAllowedCount" } },
		{ "660a",                               "bne.s",   { "_giNotFull" } },
		{ "303c {full:w}",                      "move.w",  { "#{full}", "d0" } },
		{ "6100 ????",                          "bsr.w",   { "DisplayText" } },
		{ "604a",                               "bra.s",   { "_giDone" } },
		{ "303c {intro_flag:w}",                "move.w",  { "#{intro_flag}", "d0" } },
		{ "6100 ????",                          "bsr.w",   { "TestFlagBit" } },
		{ "6718",                               "beq.s",   { "_giGrant" } },
		{ "303c {intro_0:w}",                   "move.w",  { "#{intro_0}", "d0" } },
		{ "6100 ????",                          "bsr.w",   { "DisplayText" } },
		{ "303c {intro_1:w}",                   "move.w",  { "#{intro_1}", "d0" } },
		{ "6100 ????",                          "bsr.w",   { "DisplayText" } },
		{ "6100 ????",                          "bsr.w",   { "ScriptSleep" } },
		{ "{intro_sleep:w}",                    "dc.w",    { "{intro_sleep}" } },
		{ "6020",                               "bra.s",   { "_giConsume" } },
		{ "4e40",                               "trap",    { "#$00" } },
		{ "{jingle:w}",                         "dc.w",    { "{jingle}" } },
		{ "3002",                               "move.w",  { "d2", "d0" } },
		{ "6100 ????",                          "bsr.w",   { "GetItem" } },
		{ "303c {found:w}",                     "move.w",  { "#{found}", "d0" } },
		{ "6100 ????",                          "bsr.w",   { "DisplayText" } },
		{ "303c {got:w}",                       "move.w",  { "#{got}", "d0" } },
		{ "6100 ????",                          "bsr.w",   { "DisplayText" } },
		{ "4eb9 0000 0446",                     "jsr",     { "(j_RestoreBGM).l" } },
		{ "13fc 00ff 00ff 1903",                "move.b",  { "#$FF", "(g_ShopItemId).l" } },
		{ "6100 ????",                          "bsr.w",   { "ClearTextbox" } },
		{ "4cdf 0207",                          "movem.l", { "(sp)+", "d0-d2/a1" } },
		{ "4e75",                               "rts",     {  } },
	}, { { "jingle", "SND_" } } };
	return shape;
}

// GainItem (code/scripthandling/shops/shopactions.asm)
const CodeShape::Shape& GainItemArticleShape()
{
	static const CodeShape::Shape shape{ "GainItem", "code/scripthandling/shops/shopactions.asm", L::GAIN_ITEM_ARTICLE_CODE, {
		{ "48e7 e040",                          "movem.l", { "d0-d2/a1", "-(sp)" } },
		{ "4242",                               "clr.w",   { "d2" } },
		{ "1439 00ff 1903",                     "move.b",  { "(g_ShopItemId).l", "d2" } },
		{ "33c2 00ff 1196",                     "move.w",  { "d2", "(g_CurrentTextItem).l" } },
		{ "3002",                               "move.w",  { "d2", "d0" } },
		{ "6100 ????",                          "bsr.w",   { "GetRemainingItemAllowedCount" } },
		{ "660c",                               "bne.s",   { "_giNotFull" } },
		{ "70 {full:c}",                        "moveq",   { "#{full}", "d0" } },
		{ "6100 ????",                          "bsr.w",   { "GetItemFoundString" } },
		{ "6100 ????",                          "bsr.w",   { "DisplayText" } },
		{ "6052",                               "bra.s",   { "_giDone" } },
		{ "303c {intro_flag:w}",                "move.w",  { "#{intro_flag}", "d0" } },
		{ "6100 ????",                          "bsr.w",   { "TestFlagBit" } },
		{ "671c",                               "beq.s",   { "_giGrant" } },
		{ "70 {intro_0:c}",                     "moveq",   { "#{intro_0}", "d0" } },
		{ "6100 ????",                          "bsr.w",   { "GetItemFoundString" } },
		{ "6100 ????",                          "bsr.w",   { "DisplayText" } },
		{ "70 {intro_1:c}",                     "moveq",   { "#{intro_1}", "d0" } },
		{ "6100 ????",                          "bsr.w",   { "GetItemFoundString" } },
		{ "6100 ????",                          "bsr.w",   { "DisplayText" } },
		{ "6100 ????",                          "bsr.w",   { "ScriptSleep" } },
		{ "{intro_sleep:w}",                    "dc.w",    { "{intro_sleep}" } },
		{ "6024",                               "bra.s",   { "_giConsume" } },
		{ "4e40",                               "trap",    { "#$00" } },
		{ "{jingle:w}",                         "dc.w",    { "{jingle}" } },
		{ "3002",                               "move.w",  { "d2", "d0" } },
		{ "6100 ????",                          "bsr.w",   { "GetItem" } },
		{ "4240",                               "clr.w",   { "d0" } },
		{ "6100 ????",                          "bsr.w",   { "GetItemFoundString" } },
		{ "6100 ????",                          "bsr.w",   { "DisplayText" } },
		{ "70 {got:c}",                         "moveq",   { "#{got}", "d0" } },
		{ "6100 ????",                          "bsr.w",   { "GetItemFoundString" } },
		{ "6100 ????",                          "bsr.w",   { "DisplayText" } },
		{ "4eb9 0000 0446",                     "jsr",     { "(j_RestoreBGM).l" } },
		{ "13fc 00ff 00ff 1903",                "move.b",  { "#$FF", "(g_ShopItemId).l" } },
		{ "6100 ????",                          "bsr.w",   { "ClearTextbox" } },
		{ "4cdf 0207",                          "movem.l", { "(sp)+", "d0-d2/a1" } },
		{ "4e75",                               "rts",     {  } },
	}, { { "jingle", "SND_" } } };
	return shape;
}

// EB_Loot (spritebehaviours.asm): the string the player's item pick-up prints, by id
const CodeShape::Shape& LootTextShape()
{
	static const CodeShape::Shape shape{ "EB_Loot", "code/sprites/spritebehaviours.asm", L::LOOT_TEXT_CODE, {
		{ "303c {found:w}",                     "move.w",  { "#{found}", "d0" } },
		{ "4eb9 0002 ????",                     "jsr",     { "(j_PrintString).l" } },
	}, {  } };
	return shape;
}

// ... or (DE) GetItemFoundString's index, by the item's article
const CodeShape::Shape& LootTextArticleShape()
{
	static const CodeShape::Shape shape{ "EB_Loot", "code/sprites/spritebehaviours.asm", L::LOOT_TEXT_ARTICLE_CODE, {
		{ "303c {found:w}",                     "move.w",  { "#{found}", "d0" } },
		{ "4eb9 0002 ????",                     "jsr",     { "(j_GetItemFoundString).l" } },
	}, {  } };
	return shape;
}

// The shops: CheckShopEnter and CheckShopExit (a shop door's events, by the facing and the carry;
// the code's structure only), the Mercator Wholesaler's stairs farewell (HandleFloorStairs), the
// sell price (GetItemShopSellPrice: Life Stock's modifier, the shift) and the item id's mask
// (GetItemProperties, as the price lookup reads an item's properties)
// CheckShopEnter (code/gamelogic/shops/shopentry.asm)
const CodeShape::Shape& ShopEnterShape()
{
	static const CodeShape::Shape shape{ "CheckShopEnter", "code/gamelogic/shops/shopentry.asm", L::SHOP_ENTER_CODE, {
		{ "1039 00ff 5404",                      "move.b",  { "(Player_RotationAndSize).l", "d0" } },
		{ "0600 0040",                           "addi.b",  { "#$40", "d0" } },
		{ "0200 00c0",                           "andi.b",  { "#DIR_MASK", "d0" } },
		{ "0c00 0080",                           "cmpi.b",  { "#DIR_SW", "d0" } },
		{ "6418",                                "bcc.s",   { "_enterDone" } },
		{ "41fa 005c",                           "lea",     { "Shops(pc)", "a0" } },
		{ "3018",                                "move.w",  { "(a0)+", "d0" } },
		{ "6b10",                                "bmi.s",   { "_enterDone" } },
		{ "b079 00ff 1204",                      "cmp.w",   { "(g_CurrentRoom).l", "d0" } },
		{ "66f4",                                "bne.s",   { "_enterScan" } },
		{ "4eb9 0002 2e??",                      "jsr",     { "(j_RunShopWelcome).l" } },
		{ "4e71",                                "nop",     {  } },
		{ "4e75",                                "rts",     {  } },
	}, {  } };
	return shape;
}

// CheckShopExit (code/gamelogic/shops/shopentry.asm)
const CodeShape::Shape& ShopExitShape()
{
	static const CodeShape::Shape shape{ "CheckShopExit", "code/gamelogic/shops/shopentry.asm", L::SHOP_EXIT_CODE, {
		{ "1039 00ff 5404",                      "move.b",  { "(Player_RotationAndSize).l", "d0" } },
		{ "0600 0040",                           "addi.b",  { "#$40", "d0" } },
		{ "0200 00c0",                           "andi.b",  { "#DIR_MASK", "d0" } },
		{ "0c00 0080",                           "cmpi.b",  { "#DIR_SW", "d0" } },
		{ "652e",                                "bcs.s",   { "_exitDone" } },
		{ "41fa 002e",                           "lea",     { "Shops(pc)", "a0" } },
		{ "3018",                                "move.w",  { "(a0)+", "d0" } },
		{ "6b26",                                "bmi.s",   { "_exitDone" } },
		{ "b079 00ff 1204",                      "cmp.w",   { "(g_CurrentRoom).l", "d0" } },
		{ "66f4",                                "bne.s",   { "_exitScan" } },
		{ "1039 00ff 542d",                      "move.b",  { "(Player_Action+1).l", "d0" } },
		{ "0200 {steal_pose:b}",                 "andi.b",  { "#{steal_pose}", "d0" } },
		{ "0c00 {steal_pose:b}",                 "cmpi.b",  { "#{steal_pose}", "d0" } },
		{ "6608",                                "bne.s",   { "_exitFarewell" } },
		{ "4eb9 0002 2e??",                      "jsr",     { "(j_RunShopSteal).l" } },
		{ "4e75",                                "rts",     {  } },
		{ "4eb9 0002 2e??",                      "jsr",     { "(j_RunShopFarewell).l" } },
	}, { { "steal_pose", "ACT_PICKUP_MASK" } } };
	return shape;
}

// HandleFloorStairs (code/gamelogic/floortypes.asm)
const CodeShape::Shape& ShopStairsShape()
{
	static const CodeShape::Shape shape{ "HandleFloorStairs", "code/gamelogic/floortypes.asm", L::SHOP_STAIRS_CODE, {
		{ "6100 0434",                           "bsr.w",   { "_chkStandingOnFloor" } },
		{ "64bc",                                "bcc.s",   { "_doorDone" } },
		{ "0c79 {stairs_room:w} 00ff 1204",      "cmpi.w",  { "#{stairs_room}", "(g_CurrentRoom).l" } },
		{ "66b4",                                "bne.s",   { "DoorWarp" } },
		{ "4eb9 0002 2e??",                      "jsr",     { "(j_RunShopFarewell).l" } },
		{ "60ac",                                "bra.s",   { "DoorWarp" } },
	}, { { "stairs_room", "ROOM_" } } };
	return shape;
}

// CheckBell (code/gamelogic/floortypes.asm)
const CodeShape::Shape& BellShape()
{
	static const CodeShape::Shape shape{ "CheckBell", "code/gamelogic/floortypes.asm", L::BELL_CODE, {
		{ "103c {bell_item:b}",                  "move.b",  { "#{bell_item}", "d0" } },
		{ "4eb9 0002 2e??",                      "jsr",     { "(j_GetItemQtyAndMaxQty).l" } },
		{ "4a41",                                "tst.w",   { "d1" } },
		{ "6b04",                                "bmi.s",   { "_bellDone" } },
		{ "6100 ????",                           "bsr.w",   { "CheckForLifestock" } },
		{ "4e75",                                "rts",     {  } },
	}, { { "bell_item", "ITM_" } } };
	return shape;
}

// GetItemShopSellPrice (code/scripthandling/shops/shoppricing.asm)
const CodeShape::Shape& SellPriceShape()
{
	static const CodeShape::Shape shape{ "GetItemShopSellPrice", "code/scripthandling/shops/shoppricing.asm", L::SELL_PRICE_CODE, {
		{ "2f02",                                "move.l",  { "d2", "-(sp)" } },
		{ "4240",                                "clr.w",   { "d0" } },
		{ "1039 00ff 1903",                      "move.b",  { "(g_ShopItemId).l", "d0" } },
		{ "33c0 00ff 1198",                      "move.w",  { "d0", "(g_TextItemSlot1).l" } },
		{ "6100 ????",                           "bsr.w",   { "GetItemBuyPrice" } },
		{ "4242",                                "clr.w",   { "d2" } },
		{ "0c40 {lifestock:w}",                  "cmpi.w",  { "#{lifestock}", "d0" } },
		{ "6606",                                "bne.s",   { "_gspItemMod" } },
		{ "1429 0003",                           "move.b",  { "$3(a1)", "d2" } },
		{ "6004",                                "bra.s",   { "_gspApply" } },
		{ "1429 0002",                           "move.b",  { "$2(a1)", "d2" } },
		{ "c3c2",                                "muls.w",  { "d2", "d1" } },
		{ "{price_shift:q=e081}",                "asr.l",   { "#{price_shift}", "d1" } },
		{ "23c1 00ff 1878",                      "move.l",  { "d1", "(g_PrintNumericDwordValue).l" } },
		{ "241f",                                "move.l",  { "(sp)+", "d2" } },
		{ "4e75",                                "rts",     {  } },
	}, { { "lifestock", "ITM_" } } };
	return shape;
}

// GetItemProperties (code/scripthandling/scriptfuncs_items.asm)
const CodeShape::Shape& ItemPropertiesShape()
{
	static const CodeShape::Shape shape{ "GetItemProperties", "code/scripthandling/scriptfuncs_items.asm", L::ITEM_PROPERTIES_CODE, {
		{ "2f00",                                "move.l",  { "d0", "-(sp)" } },
		{ "0240 {item_mask:w}",                  "andi.w",  { "#{item_mask}", "d0" } },
		{ "e540",                                "asl.w",   { "#2", "d0" } },
		{ "41fb 0006",                           "lea",     { "ItemProperties(pc,d0.w)", "a0" } },
		{ "201f",                                "move.l",  { "(sp)+", "d0" } },
		{ "4e75",                                "rts",     {  } },
	}, {  } };
	return shape;
}

// UpdatePlayerSprite (code/gamelogic/playeranim.asm): the player whose graphic is own_graphic runs
// its own animator (UpdatePlayerSpriteFrame), any other the sprites' (UpdateSpriteFrame)
const CodeShape::Shape& PlayerSpriteShape()
{
	static const CodeShape::Shape shape{ "UpdatePlayerSprite", "code/gamelogic/playeranim.asm", L::PLAYER_SPRITE_CODE, {
		{ "41f9 00ff 5400",                      "lea",     { "(Player_X).l", "a0" } },
		{ "0c28 {own_graphic:b} 000b",           "cmpi.b",  { "#{own_graphic}", "Player_SpriteGraphic-Player_X(a0)" } },
		{ "6708",                                "beq.s",   { "UpdatePlayerSpriteFrame" } },
		{ "4eb9 ???? ????",                      "jsr",     { "(j_UpdateSpriteFrame).l" } },
		{ "4e75",                                "rts",     {  } },
	}, { { "own_graphic", "SpriteB_" } } };
	return shape;
}

// UpdateSpriteFrame's head (code/sprites/spriteanimation.asm): a sprite with IF_HURT toggles
// IF_NO_DRAW each frame unless its RenderFlags & hurt_flicker_mask (a charged hit's effect) is set
const CodeShape::Shape& SpriteFrameShape()
{
	static const CodeShape::Shape shape{ "UpdateSpriteFrame", "code/sprites/spriteanimation.asm", L::SPRITE_FRAME_CODE, {
		{ "3428 002e",                           "move.w",  { "PrevAction(a0)", "d2" } },
		{ "3028 002c",                           "move.w",  { "QueuedAction(a0)", "d0" } },
		{ "3140 002e",                           "move.w",  { "d0", "PrevAction(a0)" } },
		{ "0828 0001 000c",                      "btst",    { "#IF_HURT", "InteractFlags(a0)" } },
		{ "6710",                                "beq.s",   { "_chkAnim" } },
		{ "1228 0048",                           "move.b",  { "RenderFlags(a0)", "d1" } },
		{ "0201 {hurt_flicker_mask:b}",          "andi.b",  { "#{hurt_flicker_mask}", "d1" } },
		{ "6606",                                "bne.s",   { "_chkAnim" } },
		{ "0868 0006 000c",                      "bchg",    { "#IF_NO_DRAW", "InteractFlags(a0)" } },
	}, {  } };
	return shape;
}

// The debug menu's code (misc/debugmenu.asm), by global label: not player action rules (its lists'
// lengths differ by release), but read the same way (SpriteData::GetDebugMenu)
// DebugMenu (code/misc/debugmenu.asm)
const CodeShape::Shape& DebugMenuShape()
{
	static const CodeShape::Shape shape{ "DebugMenu", "code/misc/debugmenu.asm", L::DEBUG_MENU_CODE, {
		{ "48e7 fffe",                           "movem.l", { "d0-a6", "-(sp)" } },
		{ "41fa 0012",                           "lea",     { "DebugMenuActionTable(pc)", "a0" } },
		{ "4241",                                "clr.w",   { "d1" } },
		{ "343c {last:w}",                       "move.w",  { "#{last}", "d2" } },
		{ "6100 03??",                           "bsr.w",   { "JmpToDebugActionTableEntry" } },
		{ "4cdf 7fff",                           "movem.l", { "(sp)+", "d0-a6" } },
		{ "4e75",                                "rts",     {  } },
	}, {  } };
	return shape;
}

// DebugMenuOpen (code/misc/debugmenu.asm)
const CodeShape::Shape& DebugMenuOpenShape()
{
	static const CodeShape::Shape shape{ "DebugMenuOpen", "code/misc/debugmenu.asm", L::DEBUG_MENU_OPEN_CODE, {
		{ "6100 ????",                           "bsr.w",   { "OpenTextbox" } },
		{ "303c {title:w}",                      "move.w",  { "#{title}", "d0" } },
		{ "6100 ????",                           "bsr.w",   { "DisplayText" } },
		{ "3001",                                "move.w",  { "d1", "d0" } },
		{ "e540",                                "asl.w",   { "#2", "d0" } },
		{ "303b 0024",                           "move.w",  { "DebugMenuStringTable(pc,d0.w)", "d0" } },
		{ "6100 ????",                           "bsr.w",   { "DisplayText" } },
		{ "4e75",                                "rts",     {  } },
	}, {  } };
	return shape;
}

// DebugMenuStringTable (code/misc/debugmenu.asm)
const CodeShape::Shape& DebugMenuNamesShape()
{
	static const CodeShape::Shape shape{ "DebugMenuStringTable", "code/misc/debugmenu.asm", L::DEBUG_MENU_NAMES_CODE, {
		{ "{map:w}",                             "dc.w",    { "{map}" } },
	}, {  } };
	return shape;
}

// DebugMenuJmpTable (code/misc/debugmenu.asm)
const CodeShape::Shape& DebugMenuJumpsShape()
{
	static const CodeShape::Shape shape{ "DebugMenuJmpTable", "code/misc/debugmenu.asm", L::DEBUG_MENU_JUMPS_CODE, {
		{ "012e",                                "dc.w",    { "MapMenu-DebugMenuStringTable" } },
		{ "{flag:w}",                            "dc.w",    { "{flag}" } },
		{ "022a",                                "dc.w",    { "FlagMenu-DebugMenuStringTable" } },
		{ "{sound:w}",                           "dc.w",    { "{sound}" } },
		{ "0010",                                "dc.w",    { "SoundMenu-DebugMenuStringTable" } },
		{ "{music:w}",                           "dc.w",    { "{music}" } },
		{ "00a2",                                "dc.w",    { "MusicMenu-DebugMenuStringTable" } },
	}, {  } };
	return shape;
}

// SoundMenu (code/misc/debugmenu.asm)
const CodeShape::Shape& DebugSoundShape()
{
	static const CodeShape::Shape shape{ "SoundMenu", "code/misc/debugmenu.asm", L::DEBUG_SOUND_CODE, {
		{ "48e7 fffe",                           "movem.l", { "d0-a6", "-(sp)" } },
		{ "4e40",                                "trap",    { "#$00" } },
		{ "{fade_out:w}",                        "dc.w",    { "{fade_out}" } },
		{ "41fa 0012",                           "lea",     { "SoundMenuActionJmptable(pc)", "a0" } },
		{ "4241",                                "clr.w",   { "d1" } },
		{ "343c {last:w}",                       "move.w",  { "#{last}", "d2" } },
		{ "6100 03??",                           "bsr.w",   { "JmpToDebugActionTableEntry" } },
		{ "4cdf 7fff",                           "movem.l", { "(sp)+", "d0-a6" } },
		{ "4e75",                                "rts",     {  } },
	}, { { "fade_out", "SND_FadeOut" } } };
	return shape;
}

// SoundMenuOpen (code/misc/debugmenu.asm)
const CodeShape::Shape& DebugSoundOpenShape()
{
	static const CodeShape::Shape shape{ "SoundMenuOpen", "code/misc/debugmenu.asm", L::DEBUG_SOUND_OPEN_CODE, {
		{ "6100 ????",                           "bsr.w",   { "OpenTextbox" } },
		{ "303c {title:w}",                      "move.w",  { "#{title}", "d0" } },
		{ "6100 ????",                           "bsr.w",   { "DisplayText" } },
		{ "42b9 00ff 1878",                      "clr.l",   { "(g_PrintNumericDwordValue).l" } },
		{ "13fb 1028 00ff 187b",                 "move.b",  { "SfxList(pc,d1.w)", "(g_PrintNumericByteValue).l" } },
		{ "{step:q=5040}",                       "addq.w",  { "#{step}", "d0" } },
		{ "6100 ????",                           "bsr.w",   { "DisplayText" } },
		{ "4e75",                                "rts",     {  } },
	}, {  } };
	return shape;
}

// SfxList (code/misc/debugmenu.asm)
const CodeShape::Shape& DebugSoundListShape()
{
	static const CodeShape::Shape shape{ "SfxList", "code/misc/debugmenu.asm", L::DEBUG_SOUND_LIST_CODE, {
		{ "{sound_0:c}",                         "dc.b",    { "{sound_0}" } },
		{ "{sound_1:c}",                         "dc.b",    { "{sound_1}" } },
		{ "{sound_2:c}",                         "dc.b",    { "{sound_2}" } },
		{ "{sound_3:c}",                         "dc.b",    { "{sound_3}" } },
		{ "{sound_4:c}",                         "dc.b",    { "{sound_4}" } },
		{ "{sound_5:c}",                         "dc.b",    { "{sound_5}" } },
		{ "{sound_6:c}",                         "dc.b",    { "{sound_6}" } },
		{ "{sound_7:c}",                         "dc.b",    { "{sound_7}" } },
		{ "{sound_8:c}",                         "dc.b",    { "{sound_8}" } },
		{ "{sound_9:c}",                         "dc.b",    { "{sound_9}" } },
		{ "{sound_10:c}",                        "dc.b",    { "{sound_10}" } },
		{ "{sound_11:c}",                        "dc.b",    { "{sound_11}" } },
		{ "{sound_12:c}",                        "dc.b",    { "{sound_12}" } },
		{ "{sound_13:c}",                        "dc.b",    { "{sound_13}" } },
		{ "{sound_14:c}",                        "dc.b",    { "{sound_14}" } },
		{ "{sound_15:c}",                        "dc.b",    { "{sound_15}" } },
		{ "{sound_16:c}",                        "dc.b",    { "{sound_16}" } },
		{ "{sound_17:c}",                        "dc.b",    { "{sound_17}" } },
		{ "{sound_18:c}",                        "dc.b",    { "{sound_18}" } },
		{ "{sound_19:c}",                        "dc.b",    { "{sound_19}" } },
		{ "{sound_20:c}",                        "dc.b",    { "{sound_20}" } },
		{ "{sound_21:c}",                        "dc.b",    { "{sound_21}" } },
		{ "{sound_22:c}",                        "dc.b",    { "{sound_22}" } },
		{ "{sound_23:c}",                        "dc.b",    { "{sound_23}" } },
		{ "{sound_24:c}",                        "dc.b",    { "{sound_24}" } },
		{ "{sound_25:c}",                        "dc.b",    { "{sound_25}" } },
		{ "{sound_26:c}",                        "dc.b",    { "{sound_26}" } },
		{ "{sound_27:c}",                        "dc.b",    { "{sound_27}" } },
		{ "{sound_28:c}",                        "dc.b",    { "{sound_28}" } },
		{ "{sound_29:c}",                        "dc.b",    { "{sound_29}" } },
		{ "{sound_30:c}",                        "dc.b",    { "{sound_30}" } },
		{ "{sound_31:c}",                        "dc.b",    { "{sound_31}" } },
		{ "{sound_32:c}",                        "dc.b",    { "{sound_32}" } },
		{ "{sound_33:c}",                        "dc.b",    { "{sound_33}" } },
		{ "{sound_34:c}",                        "dc.b",    { "{sound_34}" } },
		{ "{sound_35:c}",                        "dc.b",    { "{sound_35}" } },
		{ "{sound_36:c}",                        "dc.b",    { "{sound_36}" } },
		{ "{sound_37:c}",                        "dc.b",    { "{sound_37}" } },
		{ "{sound_38:c}",                        "dc.b",    { "{sound_38}" } },
		{ "{sound_39:c}",                        "dc.b",    { "{sound_39}" } },
		{ "{sound_40:c}",                        "dc.b",    { "{sound_40}" } },
		{ "{sound_41:c}",                        "dc.b",    { "{sound_41}" } },
		{ "{sound_42:c}",                        "dc.b",    { "{sound_42}" } },
		{ "{sound_43:c}",                        "dc.b",    { "{sound_43}" } },
		{ "{sound_44:c}",                        "dc.b",    { "{sound_44}" } },
		{ "{sound_45:c}",                        "dc.b",    { "{sound_45}" } },
		{ "{sound_46:c}",                        "dc.b",    { "{sound_46}" } },
		{ "ff",                                  "dc.b",    { "$FF" } },
	}, { { "sound_0", "SND_" }, { "sound_1", "SND_" }, { "sound_2", "SND_" }, { "sound_3", "SND_" }, { "sound_4", "SND_" }, { "sound_5", "SND_" }, { "sound_6", "SND_" }, { "sound_7", "SND_" }, { "sound_8", "SND_" }, { "sound_9", "SND_" }, { "sound_10", "SND_" }, { "sound_11", "SND_" }, { "sound_12", "SND_" }, { "sound_13", "SND_" }, { "sound_14", "SND_" }, { "sound_15", "SND_" }, { "sound_16", "SND_" }, { "sound_17", "SND_" }, { "sound_18", "SND_" }, { "sound_19", "SND_" }, { "sound_20", "SND_" }, { "sound_21", "SND_" }, { "sound_22", "SND_" }, { "sound_23", "SND_" }, { "sound_24", "SND_" }, { "sound_25", "SND_" }, { "sound_26", "SND_" }, { "sound_27", "SND_" }, { "sound_28", "SND_" }, { "sound_29", "SND_" }, { "sound_30", "SND_" }, { "sound_31", "SND_" }, { "sound_32", "SND_" }, { "sound_33", "SND_" }, { "sound_34", "SND_" }, { "sound_35", "SND_" }, { "sound_36", "SND_" }, { "sound_37", "SND_" }, { "sound_38", "SND_" }, { "sound_39", "SND_" }, { "sound_40", "SND_" }, { "sound_41", "SND_" }, { "sound_42", "SND_" }, { "sound_43", "SND_" }, { "sound_44", "SND_" }, { "sound_45", "SND_" }, { "sound_46", "SND_" } } };
	return shape;
}

// MusicMenu (code/misc/debugmenu.asm)
const CodeShape::Shape& DebugMusicShape()
{
	static const CodeShape::Shape shape{ "MusicMenu", "code/misc/debugmenu.asm", L::DEBUG_MUSIC_CODE, {
		{ "48e7 fffe",                           "movem.l", { "d0-a6", "-(sp)" } },
		{ "4e40",                                "trap",    { "#$00" } },
		{ "{fade_out:w}",                        "dc.w",    { "{fade_out}" } },
		{ "41fa 0012",                           "lea",     { "MusicMenuActionJmptable(pc)", "a0" } },
		{ "4241",                                "clr.w",   { "d1" } },
		{ "343c {last:w}",                       "move.w",  { "#{last}", "d2" } },
		{ "6100 02??",                           "bsr.w",   { "JmpToDebugActionTableEntry" } },
		{ "4cdf 7fff",                           "movem.l", { "(sp)+", "d0-a6" } },
		{ "4e75",                                "rts",     {  } },
	}, { { "fade_out", "SND_FadeOut" } } };
	return shape;
}

// MusicMenuLoad (code/misc/debugmenu.asm)
const CodeShape::Shape& DebugMusicOpenShape()
{
	static const CodeShape::Shape shape{ "MusicMenuLoad", "code/misc/debugmenu.asm", L::DEBUG_MUSIC_OPEN_CODE, {
		{ "6100 ????",                           "bsr.w",   { "OpenTextbox" } },
		{ "303c {title:w}",                      "move.w",  { "#{title}", "d0" } },
		{ "6100 ????",                           "bsr.w",   { "DisplayText" } },
		{ "42b9 00ff 1878",                      "clr.l",   { "(g_PrintNumericDwordValue).l" } },
		{ "13fb 102a 00ff 187b",                 "move.b",  { "MusicList(pc,d1.w)", "(g_PrintNumericByteValue).l" } },
		{ "303c {number:w}",                     "move.w",  { "#{number}", "d0" } },
		{ "6100 ????",                           "bsr.w",   { "DisplayText" } },
		{ "4e75",                                "rts",     {  } },
	}, {  } };
	return shape;
}

// MusicList (code/misc/debugmenu.asm)
const CodeShape::Shape& DebugMusicListShape()
{
	static const CodeShape::Shape shape{ "MusicList", "code/misc/debugmenu.asm", L::DEBUG_MUSIC_LIST_CODE, {
		{ "{music_0:c}",                         "dc.b",    { "{music_0}" } },
		{ "{music_1:c}",                         "dc.b",    { "{music_1}" } },
		{ "{music_2:c}",                         "dc.b",    { "{music_2}" } },
		{ "{music_3:c}",                         "dc.b",    { "{music_3}" } },
		{ "{music_4:c}",                         "dc.b",    { "{music_4}" } },
		{ "{music_5:c}",                         "dc.b",    { "{music_5}" } },
		{ "{music_6:c}",                         "dc.b",    { "{music_6}" } },
		{ "{music_7:c}",                         "dc.b",    { "{music_7}" } },
		{ "{music_8:c}",                         "dc.b",    { "{music_8}" } },
		{ "{music_9:c}",                         "dc.b",    { "{music_9}" } },
		{ "{music_10:c}",                        "dc.b",    { "{music_10}" } },
		{ "{music_11:c}",                        "dc.b",    { "{music_11}" } },
		{ "{music_12:c}",                        "dc.b",    { "{music_12}" } },
		{ "{music_13:c}",                        "dc.b",    { "{music_13}" } },
		{ "{music_14:c}",                        "dc.b",    { "{music_14}" } },
		{ "{music_15:c}",                        "dc.b",    { "{music_15}" } },
		{ "{music_16:c}",                        "dc.b",    { "{music_16}" } },
		{ "{music_17:c}",                        "dc.b",    { "{music_17}" } },
		{ "{music_18:c}",                        "dc.b",    { "{music_18}" } },
		{ "{music_19:c}",                        "dc.b",    { "{music_19}" } },
		{ "{music_20:c}",                        "dc.b",    { "{music_20}" } },
		{ "{music_21:c}",                        "dc.b",    { "{music_21}" } },
		{ "{music_22:c}",                        "dc.b",    { "{music_22}" } },
		{ "{music_23:c}",                        "dc.b",    { "{music_23}" } },
		{ "{music_24:c}",                        "dc.b",    { "{music_24}" } },
		{ "{music_25:c}",                        "dc.b",    { "{music_25}" } },
		{ "{music_26:c}",                        "dc.b",    { "{music_26}" } },
		{ "{music_27:c}",                        "dc.b",    { "{music_27}" } },
		{ "{music_28:c}",                        "dc.b",    { "{music_28}" } },
		{ "{music_29:c}",                        "dc.b",    { "{music_29}" } },
		{ "{music_30:c}",                        "dc.b",    { "{music_30}" } },
		{ "{music_31:c}",                        "dc.b",    { "{music_31}" } },
		{ "{music_32:c}",                        "dc.b",    { "{music_32}" } },
		{ "{music_33:c}",                        "dc.b",    { "{music_33}" } },
		{ "{music_34:c}",                        "dc.b",    { "{music_34}" } },
		{ "{music_35:c}",                        "dc.b",    { "{music_35}" } },
		{ "{music_36:c}",                        "dc.b",    { "{music_36}" } },
		{ "{music_37:c}",                        "dc.b",    { "{music_37}" } },
		{ "{music_38:c}",                        "dc.b",    { "{music_38}" } },
		{ "{music_39:c}",                        "dc.b",    { "{music_39}" } },
	}, { { "music_0", "SND_" }, { "music_1", "SND_" }, { "music_2", "SND_" }, { "music_3", "SND_" }, { "music_4", "SND_" }, { "music_5", "SND_" }, { "music_6", "SND_" }, { "music_7", "SND_" }, { "music_8", "SND_" }, { "music_9", "SND_" }, { "music_10", "SND_" }, { "music_11", "SND_" }, { "music_12", "SND_" }, { "music_13", "SND_" }, { "music_14", "SND_" }, { "music_15", "SND_" }, { "music_16", "SND_" }, { "music_17", "SND_" }, { "music_18", "SND_" }, { "music_19", "SND_" }, { "music_20", "SND_" }, { "music_21", "SND_" }, { "music_22", "SND_" }, { "music_23", "SND_" }, { "music_24", "SND_" }, { "music_25", "SND_" }, { "music_26", "SND_" }, { "music_27", "SND_" }, { "music_28", "SND_" }, { "music_29", "SND_" }, { "music_30", "SND_" }, { "music_31", "SND_" }, { "music_32", "SND_" }, { "music_33", "SND_" }, { "music_34", "SND_" }, { "music_35", "SND_" }, { "music_36", "SND_" }, { "music_37", "SND_" }, { "music_38", "SND_" }, { "music_39", "SND_" } } };
	return shape;
}

// MapMenu (code/misc/debugmenu.asm)
const CodeShape::Shape& DebugMapShape()
{
	static const CodeShape::Shape shape{ "MapMenu", "code/misc/debugmenu.asm", L::DEBUG_MAP_CODE, {
		{ "48e7 fffe",                           "movem.l", { "d0-a6", "-(sp)" } },
		{ "41fa 0012",                           "lea",     { "MapMenuActionJmpTable(pc)", "a0" } },
		{ "4241",                                "clr.w",   { "d1" } },
		{ "343c {last:w}",                       "move.w",  { "#{last}", "d2" } },
		{ "6100 02??",                           "bsr.w",   { "JmpToDebugActionTableEntry" } },
		{ "4cdf 7fff",                           "movem.l", { "(sp)+", "d0-a6" } },
		{ "4e75",                                "rts",     {  } },
	}, {  } };
	return shape;
}

// MapMenuOpen (code/misc/debugmenu.asm)
const CodeShape::Shape& DebugMapOpenShape()
{
	static const CodeShape::Shape shape{ "MapMenuOpen", "code/misc/debugmenu.asm", L::DEBUG_MAP_OPEN_CODE, {
		{ "2f01",                                "move.l",  { "d1", "-(sp)" } },
		{ "6100 ????",                           "bsr.w",   { "OpenTextbox" } },
		{ "303c {title:w}",                      "move.w",  { "#{title}", "d0" } },
		{ "6100 ????",                           "bsr.w",   { "DisplayText" } },
		{ "d041",                                "add.w",   { "d1", "d0" } },
		{ "{step:q=5040}",                       "addq.w",  { "#{step}", "d0" } },
		{ "6100 ????",                           "bsr.w",   { "DisplayText" } },
		{ "221f",                                "move.l",  { "(sp)+", "d1" } },
		{ "4e75",                                "rts",     {  } },
	}, {  } };
	return shape;
}

// MapList (code/misc/debugmenu.asm)
const CodeShape::Shape& DebugMapListShape()
{
	static const CodeShape::Shape shape{ "MapList", "code/misc/debugmenu.asm", L::DEBUG_MAP_LIST_CODE, {
		{ "{map_room_0:w} {map_xy_0:w}",         "dc.w",    { "{map_room_0}", "{map_xy_0}" } },
		{ "{map_room_1:w} {map_xy_1:w}",         "dc.w",    { "{map_room_1}", "{map_xy_1}" } },
		{ "{map_room_2:w} {map_xy_2:w}",         "dc.w",    { "{map_room_2}", "{map_xy_2}" } },
		{ "{map_room_3:w} {map_xy_3:w}",         "dc.w",    { "{map_room_3}", "{map_xy_3}" } },
		{ "{map_room_4:w} {map_xy_4:w}",         "dc.w",    { "{map_room_4}", "{map_xy_4}" } },
		{ "{map_room_5:w} {map_xy_5:w}",         "dc.w",    { "{map_room_5}", "{map_xy_5}" } },
		{ "{map_room_6:w} {map_xy_6:w}",         "dc.w",    { "{map_room_6}", "{map_xy_6}" } },
		{ "{map_room_7:w} {map_xy_7:w}",         "dc.w",    { "{map_room_7}", "{map_xy_7}" } },
		{ "{map_room_8:w} {map_xy_8:w}",         "dc.w",    { "{map_room_8}", "{map_xy_8}" } },
		{ "{map_room_9:w} {map_xy_9:w}",         "dc.w",    { "{map_room_9}", "{map_xy_9}" } },
		{ "{map_room_10:w} {map_xy_10:w}",       "dc.w",    { "{map_room_10}", "{map_xy_10}" } },
		{ "{map_room_11:w} {map_xy_11:w}",       "dc.w",    { "{map_room_11}", "{map_xy_11}" } },
		{ "{map_room_12:w} {map_xy_12:w}",       "dc.w",    { "{map_room_12}", "{map_xy_12}" } },
		{ "{map_room_13:w} {map_xy_13:w}",       "dc.w",    { "{map_room_13}", "{map_xy_13}" } },
		{ "{map_room_14:w} {map_xy_14:w}",       "dc.w",    { "{map_room_14}", "{map_xy_14}" } },
		{ "{map_room_15:w} {map_xy_15:w}",       "dc.w",    { "{map_room_15}", "{map_xy_15}" } },
		{ "{map_room_16:w} {map_xy_16:w}",       "dc.w",    { "{map_room_16}", "{map_xy_16}" } },
		{ "{map_room_17:w} {map_xy_17:w}",       "dc.w",    { "{map_room_17}", "{map_xy_17}" } },
		{ "{map_room_18:w} {map_xy_18:w}",       "dc.w",    { "{map_room_18}", "{map_xy_18}" } },
		{ "{map_room_19:w} {map_xy_19:w}",       "dc.w",    { "{map_room_19}", "{map_xy_19}" } },
		{ "{map_room_20:w} {map_xy_20:w}",       "dc.w",    { "{map_room_20}", "{map_xy_20}" } },
		{ "{map_room_21:w} {map_xy_21:w}",       "dc.w",    { "{map_room_21}", "{map_xy_21}" } },
		{ "{map_room_22:w} {map_xy_22:w}",       "dc.w",    { "{map_room_22}", "{map_xy_22}" } },
		{ "{map_room_23:w} {map_xy_23:w}",       "dc.w",    { "{map_room_23}", "{map_xy_23}" } },
		{ "{map_room_24:w} {map_xy_24:w}",       "dc.w",    { "{map_room_24}", "{map_xy_24}" } },
		{ "{map_room_25:w} {map_xy_25:w}",       "dc.w",    { "{map_room_25}", "{map_xy_25}" } },
	}, {  } };
	return shape;
}

// FlagMenu (code/misc/debugmenu.asm)
const CodeShape::Shape& DebugFlagShape()
{
	static const CodeShape::Shape shape{ "FlagMenu", "code/misc/debugmenu.asm", L::DEBUG_FLAG_CODE, {
		{ "48e7 fffe",                           "movem.l", { "d0-a6", "-(sp)" } },
		{ "41fa 0012",                           "lea",     { "FlagMenuActionJmpTable(pc)", "a0" } },
		{ "4241",                                "clr.w",   { "d1" } },
		{ "343c {last:w}",                       "move.w",  { "#{last}", "d2" } },
		{ "6100 01??",                           "bsr.w",   { "JmpToDebugActionTableEntry" } },
		{ "4cdf 7fff",                           "movem.l", { "(sp)+", "d0-a6" } },
		{ "4e75",                                "rts",     {  } },
	}, {  } };
	return shape;
}

// FlagMenuOpen (code/misc/debugmenu.asm)
const CodeShape::Shape& DebugFlagOpenShape()
{
	static const CodeShape::Shape shape{ "FlagMenuOpen", "code/misc/debugmenu.asm", L::DEBUG_FLAG_OPEN_CODE, {
		{ "2f01",                                "move.l",  { "d1", "-(sp)" } },
		{ "6100 ????",                           "bsr.w",   { "OpenTextbox" } },
		{ "303c {title:w}",                      "move.w",  { "#{title}", "d0" } },
		{ "6100 ????",                           "bsr.w",   { "DisplayText" } },
		{ "d041",                                "add.w",   { "d1", "d0" } },
		{ "{step:q=5040}",                       "addq.w",  { "#{step}", "d0" } },
		{ "6100 ????",                           "bsr.w",   { "DisplayText" } },
		{ "221f",                                "move.l",  { "(sp)+", "d1" } },
		{ "4e75",                                "rts",     {  } },
	}, {  } };
	return shape;
}

// FlagMenuEnter (code/misc/debugmenu.asm)
const CodeShape::Shape& DebugFlagEnterShape()
{
	static const CodeShape::Shape shape{ "FlagMenuEnter", "code/misc/debugmenu.asm", L::DEBUG_FLAG_ENTER_CODE, {
		{ "48e7 fffe",                           "movem.l", { "d0-a6", "-(sp)" } },
		{ "6100 ????",                           "bsr.w",   { "ClearTextbox" } },
		{ "08f9 0001 00ff 1917",                 "bset",    { "#DBGF_CLOSE", "(g_DebugMenuFlags).l" } },
		{ "41f9 00ff 1000",                      "lea",     { "(g_Flags).l", "a0" } },
		{ "70 {longs:c}",                        "moveq",   { "#{longs}", "d0" } },
		{ "4298",                                "clr.l",   { "(a0)+" } },
		{ "51c8 fffc",                           "dbf",     { "d0", "_fmClear" } },
		{ "41fa 00??",                           "lea",     { "FlagsToSet(pc)", "a0" } },
		{ "d241",                                "add.w",   { "d1", "d1" } },
		{ "323b 103c",                           "move.w",  { "FlagMenuOpts(pc,d1.w)", "d1" } },
		{ "6d0a",                                "blt.s",   { "_fmWarp" } },
		{ "3018",                                "move.w",  { "(a0)+", "d0" } },
		{ "6100 ????",                           "bsr.w",   { "SetFlagBit" } },
		{ "b041",                                "cmp.w",   { "d1", "d0" } },
		{ "66f6",                                "bne.s",   { "_fmSetFlags" } },
		{ "4eb9 0000 03f2",                      "jsr",     { "(j_CheckForRoomTransition).l" } },
		{ "4eb9 0000 03e6",                      "jsr",     { "(j_FadeOutToDarkness).l" } },
		{ "4200",                                "clr.b",   { "d0" } },
		{ "4eb9 0000 03da",                      "jsr",     { "(j_LoadRoom_0).l" } },
		{ "4eb9 0000 03e0",                      "jsr",     { "(j_InitRoomDisplayAndFadeIn).l" } },
		{ "4cdf 7fff",                           "movem.l", { "(sp)+", "d0-a6" } },
		{ "4e75",                                "rts",     {  } },
	}, {  } };
	return shape;
}

// FlagMenuOpts (code/misc/debugmenu.asm)
const CodeShape::Shape& DebugFlagOptionsShape()
{
	static const CodeShape::Shape shape{ "FlagMenuOpts", "code/misc/debugmenu.asm", L::DEBUG_FLAG_OPTIONS_CODE, {
		{ "{option_0:w}",                        "dc.w",    { "{option_0}" } },
		{ "{option_1:w}",                        "dc.w",    { "{option_1}" } },
		{ "{option_2:w}",                        "dc.w",    { "{option_2}" } },
		{ "{option_3:w}",                        "dc.w",    { "{option_3}" } },
		{ "{option_4:w}",                        "dc.w",    { "{option_4}" } },
		{ "{option_5:w}",                        "dc.w",    { "{option_5}" } },
		{ "{option_6:w}",                        "dc.w",    { "{option_6}" } },
		{ "{option_7:w}",                        "dc.w",    { "{option_7}" } },
		{ "{option_8:w}",                        "dc.w",    { "{option_8}" } },
		{ "{option_9:w}",                        "dc.w",    { "{option_9}" } },
		{ "{option_10:w}",                       "dc.w",    { "{option_10}" } },
		{ "{option_11:w}",                       "dc.w",    { "{option_11}" } },
		{ "{option_12:w}",                       "dc.w",    { "{option_12}" } },
		{ "{option_13:w}",                       "dc.w",    { "{option_13}" } },
		{ "{option_14:w}",                       "dc.w",    { "{option_14}" } },
		{ "{option_15:w}",                       "dc.w",    { "{option_15}" } },
	}, {  } };
	return shape;
}

// FlagMenuOpts (code/misc/debugmenu.asm)
const CodeShape::Shape& DebugFlagOptionsDeFrShape()
{
	static const CodeShape::Shape shape{ "FlagMenuOpts", "code/misc/debugmenu.asm", L::DEBUG_FLAG_OPTIONS_DEFR_CODE, {
		{ "{option_0:w}",                        "dc.w",    { "{option_0}" } },
		{ "{option_1:w}",                        "dc.w",    { "{option_1}" } },
		{ "{option_2:w}",                        "dc.w",    { "{option_2}" } },
		{ "{option_3:w}",                        "dc.w",    { "{option_3}" } },
		{ "{option_4:w}",                        "dc.w",    { "{option_4}" } },
		{ "{option_5:w}",                        "dc.w",    { "{option_5}" } },
		{ "{option_6:w}",                        "dc.w",    { "{option_6}" } },
		{ "{option_7:w}",                        "dc.w",    { "{option_7}" } },
		{ "{option_8:w}",                        "dc.w",    { "{option_8}" } },
		{ "{option_9:w}",                        "dc.w",    { "{option_9}" } },
		{ "{option_10:w}",                       "dc.w",    { "{option_10}" } },
		{ "{option_11:w}",                       "dc.w",    { "{option_11}" } },
		{ "{option_12:w}",                       "dc.w",    { "{option_12}" } },
		{ "{option_13:w}",                       "dc.w",    { "{option_13}" } },
		{ "{option_14:w}",                       "dc.w",    { "{option_14}" } },
		{ "{option_15:w}",                       "dc.w",    { "{option_15}" } },
		{ "{option_16:w}",                       "dc.w",    { "{option_16}" } },
	}, {  } };
	return shape;
}

// FlagsToSet (code/misc/debugmenu.asm)
const CodeShape::Shape& DebugFlagListShape()
{
	static const CodeShape::Shape shape{ "FlagsToSet", "code/misc/debugmenu.asm", L::DEBUG_FLAG_LIST_CODE, {
		{ "{flag_0:w} {flag_1:w} {flag_2:w} {flag_3:w}", "dc.w",    { "{flag_0}", "{flag_1}", "{flag_2}", "{flag_3}" } },
		{ "{flag_4:w} {flag_5:w} {flag_6:w} {flag_7:w}", "dc.w",    { "{flag_4}", "{flag_5}", "{flag_6}", "{flag_7}" } },
		{ "{flag_8:w} {flag_9:w} {flag_10:w} {flag_11:w}", "dc.w",    { "{flag_8}", "{flag_9}", "{flag_10}", "{flag_11}" } },
		{ "{flag_12:w} {flag_13:w} {flag_14:w} {flag_15:w}", "dc.w",    { "{flag_12}", "{flag_13}", "{flag_14}", "{flag_15}" } },
		{ "{flag_16:w} {flag_17:w} {flag_18:w} {flag_19:w}", "dc.w",    { "{flag_16}", "{flag_17}", "{flag_18}", "{flag_19}" } },
		{ "{flag_20:w} {flag_21:w} {flag_22:w} {flag_23:w}", "dc.w",    { "{flag_20}", "{flag_21}", "{flag_22}", "{flag_23}" } },
		{ "{flag_24:w} {flag_25:w} {flag_26:w} {flag_27:w}", "dc.w",    { "{flag_24}", "{flag_25}", "{flag_26}", "{flag_27}" } },
		{ "{flag_28:w} {flag_29:w} {flag_30:w} {flag_31:w}", "dc.w",    { "{flag_28}", "{flag_29}", "{flag_30}", "{flag_31}" } },
		{ "{flag_32:w} {flag_33:w} {flag_34:w} {flag_35:w}", "dc.w",    { "{flag_32}", "{flag_33}", "{flag_34}", "{flag_35}" } },
		{ "{flag_36:w} {flag_37:w} {flag_38:w} {flag_39:w}", "dc.w",    { "{flag_36}", "{flag_37}", "{flag_38}", "{flag_39}" } },
		{ "{flag_40:w} {flag_41:w} {flag_42:w} {flag_43:w}", "dc.w",    { "{flag_40}", "{flag_41}", "{flag_42}", "{flag_43}" } },
	}, {  } };
	return shape;
}

// IncrementVar (code/misc/debugmenu.asm)
const CodeShape::Shape& DebugPollShape()
{
	static const CodeShape::Shape shape{ "IncrementVar", "code/misc/debugmenu.asm", L::DEBUG_POLL_CODE, {
		{ "5241",                                "addq.w",  { "#1", "d1" } },
		{ "b242",                                "cmp.w",   { "d2", "d1" } },
		{ "6f02",                                "ble.s",   { "_incMark" } },
		{ "4241",                                "clr.w",   { "d1" } },
		{ "08f9 0000 00ff 1917",                 "bset",    { "#DBGF_REDRAW", "(g_DebugMenuFlags).l" } },
		{ "4e75",                                "rts",     {  } },
		{ "48e7 7ffe",                           "movem.l", { "d1-a6", "-(sp)" } },
		{ "4eb9 0000 0272",                      "jsr",     { "(j_WaitUntilVBlank).l" } },
		{ "4eb9 0000 033e",                      "jsr",     { "(j_UpdateControllerInputs).l" } },
		{ "1239 00ff 0f8e",                      "move.b",  { "(g_Controller1State).l", "d1" } },
		{ "1439 00ff 1916",                      "move.b",  { "(g_DebugMenuButtons).l", "d2" } },
		{ "13c1 00ff 1916",                      "move.b",  { "d1", "(g_DebugMenuButtons).l" } },
		{ "1601",                                "move.b",  { "d1", "d3" } },
		{ "b501",                                "eor.b",   { "d2", "d1" } },
		{ "c203",                                "and.b",   { "d3", "d1" } },
		{ "670c",                                "beq.s",   { "_pollDone" } },
		{ "7007",                                "moveq",   { "#7", "d0" } },
		{ "0101",                                "btst",    { "d0", "d1" } },
		{ "56c8 fffc",                           "dbne",    { "d0", "_findBit" } },
		{ "103b 0008",                           "move.b",  { "_buttonActions(pc,d0.w)", "d0" } },
		{ "4cdf 7ffe",                           "movem.l", { "(sp)+", "d1-a6" } },
		{ "4e75",                                "rts",     {  } },
		{ "{button_0:c} {button_1:c} {button_2:c} {button_3:c} {button_4:c} {button_5:c} {button_6:c} {button_7:c}", "dc.b",    { "{button_0}", "{button_1}", "{button_2}", "{button_3}", "{button_4}", "{button_5}", "{button_6}", "{button_7}" } },
	}, {  } };
	return shape;
}

// One element of a value: the operand holding it in each shape that can (a release has only one
// of CHEST_TAIL_CODE and CHEST_TAIL_DE_CODE), or a number the shape's code fixes (operand null)
struct Site
{
	const CodeShape::Shape& (*shape)();
	const char* operand = nullptr;
	int64_t fixed = 0;
};

// A value of player_actions.yaml: section.key, its elements (one, or a list's), whether it may
// change, and how the operand holds it: the value << shift (AnimationFrame holds a frame times 4)
struct ActionField
{
	const char* section;
	const char* key;
	std::vector<std::vector<Site>> elements;
	bool writable = true;
	bool list = false;
	int shift = 0;
	bool boolean = false;
};

using S = Site;

std::vector<std::vector<Site>> One(std::vector<Site> sites)
{
	return { std::move(sites) };
}

// The chest's tail, in either form
std::vector<Site> Tail(const char* operand)
{
	return { S{ ChestTailShape, operand }, S{ ChestTailDeShape, operand } };
}

const std::vector<ActionField>& ActionFields()
{
	static const std::vector<ActionField> fields = {
		{ "probe", "steps", { { S{ InteractScanShape, "step_0" } }, { S{ InteractScanShape, "step_1" } }, { S{ InteractScanShape, "step_2" } },
			{ S{ InteractScanShape, "step_3" } } }, true, true },
		{ "probe", "inset", One({ S{ InteractScanShape, "inset" } }) },
		// CheckPickUpEntity and CheckOpenChest compare the target's side with the probe's twice, a
		// step apart (cmp.w (a0,d1.w),d2 / beq / cmp.w (a0,d1.w),d3); CheckTalk four times
		{ "probe", "reach", One({ S{ PickUpShape, nullptr, 2 } }), false },
		{ "probe", "talk_reach", One({ S{ TalkShape, nullptr, 4 } }), false },
		{ "talk", "counter_floor", One({ S{ TalkShape, "counter_floor" } }) },
		// _setNpcTalkPose: andi.b #$80 leaves 0 for a facing NE or NW (beq), else move.b #$04
		{ "talk", "pose_ne_nw", One({ S{ TalkShape, nullptr, 0 } }), false },
		{ "talk", "pose_se_sw", One({ S{ TalkShape, "pose_se_sw" } }) },
		{ "chest", "graphic", One({ S{ ChestShape, "graphic" } }) },
		{ "chest", "opened", One({ S{ OpenChestShape, "opened" }, S{ ChestRefillShape, "opened" } }) },
		{ "chest", "empty", One({ S{ ChestShape, "empty" } }) },
		{ "chest", "life_stock", One({ S{ ChestShape, "life_stock" }, S{ ChestTailShape, "life_stock" }, S{ ChestTailDeShape, "life_stock" } }) },
		{ "chest", "max_health_gain", One(Tail("max_health_gain")) },
		{ "chest", "health_gain", One(Tail("health_gain")) },
		{ "chest", "gold_first", One({ S{ ChestShape, "gold_first" } }) },
		{ "chest", "gold_amounts", { { S{ ChestGiveShape, "gold_0" } }, { S{ ChestGiveShape, "gold_1" } }, { S{ ChestGiveShape, "gold_2" } },
			{ S{ ChestGiveShape, "gold_3" } } }, true, true },
		{ "chest", "full_count", One({ S{ ChestGiveShape, "full_count" } }) },
		{ "chest", "jingle", One({ S{ ChestShape, "jingle" }, S{ ChestGiveShape, "jingle" } }) },
		{ "chest", "never_marked_room", One({ S{ OpenChestShape, "never_marked_room" } }) },
		{ "chest", "refill_room", One({ S{ ChestRefillShape, "refill_room" } }) },
		{ "chest_strings", "found", One({ S{ ChestTailShape, "found_string" } }) },
		{ "chest_strings", "found_article", One({ S{ ChestTailDeShape, nullptr, 0 } }), false },
		{ "chest_strings", "full", One({ S{ ChestTailShape, "full_string" } }) },
		{ "chest_strings", "full_article", One({ S{ ChestTailDeShape, "full_article" } }) },
		{ "chest_strings", "empty", One(Tail("empty_string")) },
		{ "chest_strings", "gold", One({ S{ ChestShape, "gold_string" } }) },
		{ "chest_lid", "open", { Tail("open_frame_0"), Tail("open_frame_1") }, true, true, 2 },
		{ "chest_lid", "opened", One(Tail("opened_frame")), true, false, 2 },
		{ "chest_lid", "empty", { Tail("empty_frame_0"), Tail("empty_frame_1") }, true, true, 2 },
		{ "chest_lid", "close", { Tail("close_frame_0"), Tail("close_frame_1") }, true, true, 2 },
		{ "chest_lid", "step_wait", One(Tail("step_wait")) },
		{ "chest_lid", "open_height", One(Tail("open_height")) },
		{ "chest_lid", "open_raise", One(Tail("open_raise")) },
		{ "chest_lid", "empty_height", One(Tail("empty_height")) },
		{ "chest_lid", "empty_raise", One(Tail("empty_raise")) },
		{ "chest_lid", "close_height", One(Tail("close_height")) },
		{ "chest_lid", "close_lower", One(Tail("close_lower")) },
		// ClearTextboxTiles waits a frame first while block copies are queued (but in JP and
		// US_BETA): which of its two forms the code has
		{ "text", "waits_for_block_copies", One({ S{ TextWaitShape, nullptr, 1 }, S{ TextNoWaitShape, nullptr, 0 } }), false, false, 0, true },
		// CheckTalk's wall signs (_signBankA, _signBankB): the floor type of the player's cell in one
		// of two ranges [first, last], each split in two: the types before split need the player
		// facing NE (0: tst after andi.b #$C0), those from split on facing; the slot is ((type -
		// base) & slot_mask), the second range's offset by offset (addq.b; the first's has none)
		{ "signs", "first", { { S{ TalkShape, "sign_a_first" } }, { S{ TalkShape, "sign_b_first" } } }, true, true },
		{ "signs", "split", { { S{ TalkShape, "sign_a_split" } }, { S{ TalkShape, "sign_b_split" } } }, true, true },
		{ "signs", "last", { { S{ TalkShape, "sign_a_last" } }, { S{ TalkShape, "sign_b_last" } } }, true, true },
		{ "signs", "base", { { S{ TalkShape, "sign_a_base" } }, { S{ TalkShape, "sign_b_base" } } }, true, true },
		{ "signs", "slot_mask", One({ S{ TalkShape, "sign_slot_mask" } }) },
		{ "signs", "offset", One({ S{ TalkShape, "sign_b_slot" } }) },
		{ "signs", "facing", One({ S{ TalkShape, "sign_facing" } }) },
		// SwordSwing, _swingAdvance and _swordWallCheck: the swing's first frame, the frames ACT_ATTACK2,
		// 3 and 4 start on (the wall check from attack2's on) and its end, the wall check's reach,
		// the sounds, ProcessActionButton's cost, and the charge's priming: a meter of prime_at or
		// more primes the equipped sword if it is one of primes, else prime_default
		{ "sword", "start", One({ S{ SwordSwingShape, "start" } }) },
		{ "sword", "attack2", One({ S{ SwingShape, "attack2" } }) },
		{ "sword", "attack3", One({ S{ SwingShape, "attack3" } }) },
		{ "sword", "attack4", One({ S{ SwingShape, "attack4" } }) },
		{ "sword", "end", One({ S{ SwingShape, "end" } }) },
		{ "sword", "wall_reach", One({ S{ SwingShape, "wall_reach" } }) },
		{ "sword", "swing_sound", One({ S{ SwordSwingShape, "swing_sound" } }) },
		{ "sword", "clink_sound", One({ S{ SwingShape, "clink_sound" } }) },
		{ "sword", "cost", One({ S{ ActionHeadShape, "cost" } }) },
		{ "sword", "prime_at", One({ S{ SwordSwingShape, "prime_at" } }) },
		{ "sword", "primes", { { S{ SwordSwingShape, "prime_0" } }, { S{ SwordSwingShape, "prime_1" } }, { S{ SwordSwingShape, "prime_2" } } },
			true, true },
		{ "sword", "prime_default", One({ S{ SwordSwingShape, "prime_default" } }) },
		// IncrementSwordCharge's rates: while the Golden Statue's timer runs, else by the ring worn
		// (the first of rings that matches), else the base
		{ "sword_charge", "statue_rate", One({ S{ ChargeShape, "statue_rate" } }) },
		{ "sword_charge", "rings", { { S{ ChargeShape, "ring_0" } }, { S{ ChargeShape, "ring_1" } } }, true, true },
		{ "sword_charge", "ring_rates", { { S{ ChargeShape, "ring_rate_0" } }, { S{ ChargeShape, "ring_rate_1" } } }, true, true },
		{ "sword_charge", "base_rate", One({ S{ ChargeShape, "base_rate" } }) },
		// PlayerAttack (playeranim.asm): the attack poses' animations (AnimationIndex / 4) facing away
		// from the camera (NE, NW flipped) and towards it (SW, SE flipped), and ACT_ATTACK2-4's frames
		// (AnimationFrame / 4; ACT_ATTACK1's is 0: clr.w)
		{ "sword_pose", "away", One({ S{ AttackPoseShape, "away" } }), true, false, 2 },
		{ "sword_pose", "towards", One({ S{ AttackPoseShape, "towards" } }), true, false, 2 },
		{ "sword_pose", "frames", { { S{ AttackPoseShape, "frame_1" } }, { S{ AttackPoseShape, "frame_2" } }, { S{ AttackPoseShape, "frame_3" } } },
			true, true, 2 },
		// CheckPickUpEntity's grab (_puGrab) and _carryUpdate (playeractions.asm), the carry's phase
		// machine: g_CarryPhase starts at start; the object is grabbed at grab, lifted lift_height
		// above the player's feet at lift, carried from carried on, and the phase rests at hold - 1
		// (subq) while held; release is the throw's release phase, end the carry's last. HandleJump
		// refuses a jump and CheckForMenuOpen the menu at 0 < phase < held (and phase != held). A
		// put-down moves the object put_down_step forward, raised by put_down_raise while it's
		// validated, with drop_sound unless silent_flag is set, and hands an object on a moving
		// platform delay as its phase if the platform comes at the player. A throw (US, EUR, DE, FR:
		// FIX_COLL_2) first validates the object throw_raise higher: checks_headroom says which form
		// the code has. UpdateCarriedSpritePos keeps a carried object's own facing if its sprite is
		// keeps_facing_graphic
		{ "carry", "start", One({ S{ PickUpShape, "start" } }) },
		{ "carry", "grab", One({ S{ CarryShape, "grab" }, S{ CarryNoCheckShape, "grab" } }) },
		{ "carry", "lift", One({ S{ CarryShape, "lift" }, S{ CarryNoCheckShape, "lift" } }) },
		{ "carry", "lift_height", One({ S{ CarryShape, "lift_height" }, S{ CarryNoCheckShape, "lift_height" } }) },
		{ "carry", "carried", One({ S{ CarryShape, "carried" }, S{ CarryNoCheckShape, "carried" } }) },
		{ "carry", "hold", One({ S{ CarryShape, "hold" }, S{ CarryNoCheckShape, "hold" } }) },
		{ "carry", "held", One({ S{ JumpCarryShape, "held" }, S{ MenuCarryShape, "held" } }) },
		{ "carry", "release", One({ S{ CarryTailShape, "release" } }) },
		{ "carry", "end", One({ S{ CarryTailShape, "end" } }) },
		{ "carry", "grab_sound", One({ S{ PickUpShape, "grab_sound" } }) },
		{ "carry", "drop_sound", One({ S{ CarryTailShape, "drop_sound" } }) },
		{ "carry", "throw_sound", One({ S{ CarryTailShape, "throw_sound" } }) },
		{ "carry", "silent_flag", One({ S{ CarryTailShape, "silent_flag" } }) },
		{ "carry", "put_down_step", One({ S{ CarryTailShape, "put_down_step" } }) },
		{ "carry", "put_down_raise", One({ S{ CarryTailShape, "put_down_raise" } }) },
		{ "carry", "delay", One({ S{ CarryTailShape, "delay" } }) },
		{ "carry", "checks_headroom", One({ S{ CarryShape, nullptr, 1 }, S{ CarryNoCheckShape, nullptr, 0 } }), false, false, 0, true },
		{ "carry", "throw_raise", One({ S{ CarryShape, "throw_raise" } }) },
		{ "carry", "keeps_facing_graphic", One({ S{ CarriedPosShape, "keeps_facing_graphic" } }) },
		// The behaviour commands the carry's code puts objects on (their command bytes, which the
		// behaviour table's handlers are at: read-only)
		{ "carry_commands", "thrown", One({ S{ CarryShape, "thrown" }, S{ CarryNoCheckShape, "thrown" }, S{ CarryTailShape, "thrown" },
			S{ ThrownShape, "thrown" }, S{ PutDownObjectShape, "thrown" } }), false },
		{ "carry_commands", "put_down", One({ S{ CarryTailShape, "put_down" }, S{ ThrownShape, "put_down" }, S{ PutDownObjectShape, "put_down" } }), false },
		{ "carry_commands", "item", One({ S{ CarryTailShape, "item" }, S{ ThrownShape, "item" }, S{ PutDownObjectShape, "item" } }), false },
		{ "carry_commands", "thrown_item", One({ S{ CarryTailShape, "thrown_item" }, S{ ThrownShape, "thrown_item" },
			S{ PutDownObjectShape, "thrown_item" } }), false },
		{ "carry_commands", "put_down_item", One({ S{ CarryTailShape, "put_down_item" }, S{ ThrownShape, "put_down_item" },
			S{ PutDownObjectShape, "put_down_item" } }), false },
		{ "carry_commands", "special_animation", One({ S{ ThrownShape, "special_animation" } }), false },
		// EB_ThrownObject (spritebehaviours.asm): its speed by phase (ThrowSpeedTable); a throw with
		// a direction starts at aimed, a drop at 0; it rides the player's jump while its phase is
		// below ride or from aimed to aimed_ride_end; the drop settles from drop_settle and ends at
		// drop_end, the aimed throw from aimed_settle and at aimed_end; a blocked object whose sprite
		// is break_graphic breaks (SpecialAnimation), with block_sound
		{ "thrown", "speeds", { { S{ ThrowSpeedShape, "speed_0" } }, { S{ ThrowSpeedShape, "speed_1" } }, { S{ ThrowSpeedShape, "speed_2" } }, { S{ ThrowSpeedShape, "speed_3" } }, { S{ ThrowSpeedShape, "speed_4" } }, { S{ ThrowSpeedShape, "speed_5" } }, { S{ ThrowSpeedShape, "speed_6" } }, { S{ ThrowSpeedShape, "speed_7" } }, { S{ ThrowSpeedShape, "speed_8" } }, { S{ ThrowSpeedShape, "speed_9" } }, { S{ ThrowSpeedShape, "speed_10" } }, { S{ ThrowSpeedShape, "speed_11" } }, { S{ ThrowSpeedShape, "speed_12" } }, { S{ ThrowSpeedShape, "speed_13" } }, { S{ ThrowSpeedShape, "speed_14" } }, { S{ ThrowSpeedShape, "speed_15" } }, { S{ ThrowSpeedShape, "speed_16" } }, { S{ ThrowSpeedShape, "speed_17" } }, { S{ ThrowSpeedShape, "speed_18" } }, { S{ ThrowSpeedShape, "speed_19" } }, { S{ ThrowSpeedShape, "speed_20" } }, { S{ ThrowSpeedShape, "speed_21" } }, { S{ ThrowSpeedShape, "speed_22" } }, { S{ ThrowSpeedShape, "speed_23" } }, { S{ ThrowSpeedShape, "speed_24" } }, { S{ ThrowSpeedShape, "speed_25" } }, { S{ ThrowSpeedShape, "speed_26" } }, { S{ ThrowSpeedShape, "speed_27" } }, { S{ ThrowSpeedShape, "speed_28" } }, { S{ ThrowSpeedShape, "speed_29" } }, { S{ ThrowSpeedShape, "speed_30" } }, { S{ ThrowSpeedShape, "speed_31" } }, { S{ ThrowSpeedShape, "speed_32" } }, { S{ ThrowSpeedShape, "speed_33" } }, { S{ ThrowSpeedShape, "speed_34" } }, { S{ ThrowSpeedShape, "speed_35" } }, { S{ ThrowSpeedShape, "speed_36" } }, { S{ ThrowSpeedShape, "speed_37" } }, { S{ ThrowSpeedShape, "speed_38" } }, { S{ ThrowSpeedShape, "speed_39" } }, { S{ ThrowSpeedShape, "speed_40" } }, { S{ ThrowSpeedShape, "speed_41" } }, { S{ ThrowSpeedShape, "speed_42" } }, { S{ ThrowSpeedShape, "speed_43" } }, { S{ ThrowSpeedShape, "speed_44" } }, { S{ ThrowSpeedShape, "speed_45" } }, { S{ ThrowSpeedShape, "speed_46" } }, { S{ ThrowSpeedShape, "speed_47" } }, { S{ ThrowSpeedShape, "speed_48" } }, { S{ ThrowSpeedShape, "speed_49" } }, { S{ ThrowSpeedShape, "speed_50" } }, { S{ ThrowSpeedShape, "speed_51" } }, { S{ ThrowSpeedShape, "speed_52" } }, { S{ ThrowSpeedShape, "speed_53" } }, { S{ ThrowSpeedShape, "speed_54" } }, { S{ ThrowSpeedShape, "speed_55" } }, { S{ ThrowSpeedShape, "speed_56" } } }, true, true },
		{ "thrown", "aimed", One({ S{ CarryShape, "aimed" }, S{ CarryNoCheckShape, "aimed" }, S{ ThrownShape, "aimed" } }) },
		{ "thrown", "ride", One({ S{ ThrownShape, "ride" } }) },
		{ "thrown", "aimed_ride_end", One({ S{ ThrownShape, "aimed_ride_end" } }) },
		{ "thrown", "drop_settle", One({ S{ ThrownShape, "drop_settle" } }) },
		{ "thrown", "drop_end", One({ S{ ThrownShape, "drop_end" } }) },
		{ "thrown", "aimed_settle", One({ S{ ThrownShape, "aimed_settle" } }) },
		{ "thrown", "aimed_end", One({ S{ ThrownShape, "aimed_end" } }) },
		{ "thrown", "block_sound", One({ S{ ThrownShape, "block_sound" } }) },
		{ "thrown", "break_graphic", One({ S{ ThrownShape, "break_graphic" } }) },
		// The struck enemy's knockback: BehaviourLUTIndex = the object's facing (0-3, rol #2) +
		// hit_knockback; hit_sound if it lives (StartEnemyHitstun)
		{ "thrown", "hit_knockback", One({ S{ ThrownShape, "hit_knockback" } }) },
		{ "thrown", "hit_sound", One({ S{ ThrownShape, "hit_sound" } }) },
		// EB_Item: a carried item fires as the player's previous action has all of pose; a consumed
		// one lowers the player's head by consumed_head; one put down on counter_floor fires
		{ "item", "pose", One({ S{ ItemShape, "pose" } }) },
		{ "item", "consumed_head", One({ S{ ItemShape, "consumed_head" } }) },
		{ "item", "counter_floor", One({ S{ ItemShape, "counter_floor" } }) },
		// EB_SpecialAnimation (the vase breaking): sound and animation at once, frame_1 at
		// frame_1_at, frame_2 and the shrink at frame_2_at, then flickering until hide_at
		{ "special_animation", "sound", One({ S{ SpecialAnimationShape, "sound" } }) },
		{ "special_animation", "animation", One({ S{ SpecialAnimationShape, "animation" } }), true, false, 2 },
		{ "special_animation", "frame_1_at", One({ S{ SpecialAnimationShape, "frame_1_at" } }) },
		{ "special_animation", "frame_1", One({ S{ SpecialAnimationShape, "frame_1" } }), true, false, 2 },
		{ "special_animation", "frame_2_at", One({ S{ SpecialAnimationShape, "frame_2_at" } }) },
		{ "special_animation", "frame_2", One({ S{ SpecialAnimationShape, "frame_2" } }), true, false, 2 },
		{ "special_animation", "shrink", One({ S{ SpecialAnimationShape, "shrink" }, S{ SpecialAnimationShape, "shrink_height" } }) },
		{ "special_animation", "hide_at", One({ S{ SpecialAnimationShape, "hide_at" } }) },
		// GainItem (shopactions.asm): a lifted item outside a shop. Strings by id, or (FR, DE)
		// GetItemFoundString's index: full (no room), intro and a sleep of intro_sleep while
		// intro_flag is set (not given), else jingle, then found and got
		{ "gain_item", "full", One({ S{ GainItemShape, "full" } }) },
		{ "gain_item", "full_article", One({ S{ GainItemArticleShape, "full" } }) },
		{ "gain_item", "intro", { { S{ GainItemShape, "intro_0" } }, { S{ GainItemShape, "intro_1" } } }, true, true },
		{ "gain_item", "intro_article", { { S{ GainItemArticleShape, "intro_0" } }, { S{ GainItemArticleShape, "intro_1" } } }, true, true },
		{ "gain_item", "found", One({ S{ GainItemShape, "found" } }) },
		{ "gain_item", "found_article", One({ S{ GainItemArticleShape, nullptr, 0 } }), false },
		{ "gain_item", "got", One({ S{ GainItemShape, "got" } }) },
		{ "gain_item", "got_article", One({ S{ GainItemArticleShape, "got" } }) },
		{ "gain_item", "intro_flag", One({ S{ GainItemShape, "intro_flag" }, S{ GainItemArticleShape, "intro_flag" } }) },
		{ "gain_item", "intro_sleep", One({ S{ GainItemShape, "intro_sleep" }, S{ GainItemArticleShape, "intro_sleep" } }) },
		{ "gain_item", "jingle", One({ S{ GainItemShape, "jingle" }, S{ GainItemArticleShape, "jingle" } }) },
		// EB_Loot: the string a dropped item's pick-up prints (g_CurrentTextItem the item), by id
		// or (DE) GetItemFoundString's index
		{ "loot", "found", One({ S{ LootTextShape, "found" } }) },
		{ "loot", "found_article", One({ S{ LootTextArticleShape, "found" } }) },
		// CheckShopEnter and CheckShopExit (shopentry.asm): a shop's door events, run as a door's
		// warp leaves a shop room facing SE or SW (the steal if carrying) or enters one facing NE
		// or NW (the code's structure)
		{ "shop", "door_events", One({ S{ ShopEnterShape, nullptr, 1 }, S{ ShopExitShape, nullptr, 1 } }), false, false, 0, true },
		// CheckShopExit: the player's action bits (Player_Action's low byte) all of which make the
		// leaving a steal
		{ "shop", "steal_pose", One({ S{ ShopExitShape, "steal_pose" } }) },
		// HandleFloorStairs (floortypes.asm): the room whose stairs say the shop's farewell
		{ "shop", "stairs_farewell_room", One({ S{ ShopStairsShape, "stairs_room" } }) },
		// GetItemShopSellPrice (shoppricing.asm): the item priced by the record's Life Stock
		// modifier (the others by its item modifier), and the shift of price * modifier
		{ "shop", "lifestock", One({ S{ SellPriceShape, "lifestock" } }) },
		{ "shop", "price_shift", One({ S{ SellPriceShape, "price_shift" } }), false },
		// GetItemProperties (scriptfuncs_items.asm): the mask of the item id whose properties
		// (the price) are read
		{ "shop", "item_mask", One({ S{ ItemPropertiesShape, "item_mask" } }), false },
		// CheckBell (floortypes.asm), the end of every room change but the warp pads' and Nole's: the
		// item that, once carried (if none are left too), has CheckForLifestock's scan (the item use's
		// life_stock_nearby) chime for a Life Stock in the room
		{ "room_change", "bell_item", One({ S{ BellShape, "bell_item" } }) },
		// UpdatePlayerSprite: the player with this graphic runs its own animator
		// (UpdatePlayerSpriteFrame), with any other the sprites' (UpdateSpriteFrame). UpdateSpriteFrame
		// toggles a hurt sprite's IF_NO_DRAW unless RenderFlags & hurt_flicker_mask (the code's mask)
		{ "sprite", "own_graphic", One({ S{ PlayerSpriteShape, "own_graphic" } }) },
		{ "sprite", "hurt_flicker_mask", One({ S{ SpriteFrameShape, "hurt_flicker_mask" } }), false },
	};
	return fields;
}

// The shapes, each once; and the pairs of which a release has exactly one
const std::vector<const CodeShape::Shape*>& ActionShapes()
{
	static const std::vector<const CodeShape::Shape*> shapes = [] {
		std::vector<const CodeShape::Shape*> list;
		for (const auto& field : ActionFields())
		{
			for (const auto& element : field.elements)
			{
				for (const auto& site : element)
				{
					if (std::find(list.cbegin(), list.cend(), &site.shape()) == list.cend())
					{
						list.push_back(&site.shape());
					}
				}
			}
		}
		// Every operand is some field's (a check of the table above)
		for (const auto* shape : list)
		{
			for (const auto& [name, kind] : CodeShape::Detail::Kinds(*shape))
			{
				bool held = false;
				for (const auto& field : ActionFields())
				{
					for (const auto& element : field.elements)
					{
						for (const auto& site : element)
						{
							held = held || (&site.shape() == shape && site.operand && name == site.operand);
						}
					}
				}
				if (!held)
				{
					throw std::logic_error("player action shape " + shape->routine + "'s operand " + name + " isn't a field's");
				}
			}
		}
		return list;
	}();
	return shapes;
}

const std::vector<std::pair<const CodeShape::Shape*, const CodeShape::Shape*>>& Alternatives()
{
	static const std::vector<std::pair<const CodeShape::Shape*, const CodeShape::Shape*>> pairs = {
		{ &ChestTailShape(), &ChestTailDeShape() },
		{ &TextWaitShape(), &TextNoWaitShape() },
		{ &CarryShape(), &CarryNoCheckShape() },
		{ &GainItemShape(), &GainItemArticleShape() },
		{ &LootTextShape(), &LootTextArticleShape() },
	};
	return pairs;
}

bool IsAlternative(const CodeShape::Shape* shape)
{
	return std::any_of(Alternatives().cbegin(), Alternatives().cend(), [&](const auto& p) { return p.first == shape || p.second == shape; });
}

using ShapeValues = std::map<std::string, CodeShape::Values>; // By the shape's address label, the shapes present only

// In the disassembly a pair's shorter form can be found inside the longer one's lines too (the
// textbox's start, after the wait): of a pair both found, the one that starts its routine is the
// code's
void ResolvePairs(ShapeValues& values, const std::map<std::string, std::vector<std::string>>& files, const CodeShape::Defines& defines)
{
	for (const auto& [a, b] : Alternatives())
	{
		if (values.count(a->address) == 0 || values.count(b->address) == 0)
		{
			continue;
		}
		const auto starts = [&](const CodeShape::Shape* shape)
		{
			const auto& lines = files.at(shape->file);
			const auto routine = AsmSource::FindRoutine(lines, shape->routine);
			const auto found = CodeShape::FindAsm(lines, *shape, defines);
			return !routine.empty() && !found.empty() && routine.front().line == found.front().line;
		};
		const bool a_starts = starts(a);
		const bool b_starts = starts(b);
		if (a_starts != b_starts)
		{
			values.erase(a_starts ? b->address : a->address);
		}
	}
}

// Throws unless the release has every shape but one of each pair
void CheckPresent(const ShapeValues& values)
{
	for (const auto* shape : ActionShapes())
	{
		if (!IsAlternative(shape) && values.count(shape->address) == 0)
		{
			throw std::runtime_error(shape->routine + " (" + shape->file + ") isn't the code this library knows");
		}
	}
	for (const auto& [a, b] : Alternatives())
	{
		const int found = static_cast<int>(values.count(a->address) + values.count(b->address));
		if (found != 1)
		{
			throw std::runtime_error(a->routine + " (" + a->file + ") isn't either form of the code this library knows" +
				(found > 1 ? " (it holds both)" : ""));
		}
	}
}

// The value of an if's condition in the disassembly: names (the build's defines, then the
// project's constants), numbers, = <> ~ (not) & (and) ! (or) and brackets
class Condition
{
public:
	Condition(const std::string& text, const std::function<int64_t(const std::string&)>& value) : text(text), value(value) {}
	int64_t Evaluate()
	{
		const int64_t result = Or();
		Space();
		if (at != text.size())
		{
			throw std::runtime_error("can't read the condition \"" + text + "\"");
		}
		return result;
	}

private:
	void Space()
	{
		while (at < text.size() && std::isspace(static_cast<unsigned char>(text[at])))
		{
			++at;
		}
	}
	bool Take(const std::string& op)
	{
		Space();
		if (text.compare(at, op.size(), op) == 0)
		{
			at += op.size();
			return true;
		}
		return false;
	}
	int64_t Or()
	{
		int64_t left = And();
		while (Take("!"))
		{
			const int64_t right = And();
			left = (left != 0 || right != 0) ? 1 : 0;
		}
		return left;
	}
	int64_t And()
	{
		int64_t left = Compare();
		while (Take("&"))
		{
			const int64_t right = Compare();
			left = (left != 0 && right != 0) ? 1 : 0;
		}
		return left;
	}
	int64_t Compare()
	{
		const int64_t left = Unary();
		if (Take("<>"))
		{
			return left != Unary() ? 1 : 0;
		}
		if (Take("="))
		{
			return left == Unary() ? 1 : 0;
		}
		return left;
	}
	int64_t Unary()
	{
		if (Take("~"))
		{
			return Unary() == 0 ? 1 : 0;
		}
		if (Take("("))
		{
			const int64_t inner = Or();
			if (!Take(")"))
			{
				throw std::runtime_error("can't read the condition \"" + text + "\"");
			}
			return inner;
		}
		Space();
		const std::size_t start = at;
		while (at < text.size() && (std::isalnum(static_cast<unsigned char>(text[at])) || text[at] == '_' || text[at] == '$'))
		{
			++at;
		}
		if (start == at)
		{
			throw std::runtime_error("can't read the condition \"" + text + "\"");
		}
		return value(text.substr(start, at - start));
	}

	std::string text;
	std::function<int64_t(const std::string&)> value;
	std::size_t at = 0;
};

std::string Directive(const std::string& line, std::string* operand)
{
	const auto code = AsmSource::ParseCodeLine(line, 0);
	if (!code || (code->mnemonic != "if" && code->mnemonic != "else" && code->mnemonic != "endif" && code->mnemonic != "elseif"))
	{
		return {};
	}
	if (operand)
	{
		const std::size_t semicolon = line.find(';');
		const std::string text = Trim(line.substr(0, semicolon));
		const std::size_t space = text.find_first_of(" \t");
		*operand = space == std::string::npos ? std::string() : Trim(text.substr(space));
	}
	return code->mnemonic;
}

// The lines as the build assembles them: the if, else and endif lines, and the lines the build
// leaves out, blank (their places kept, for writing back)
std::vector<std::string> ActiveLines(const std::vector<std::string>& lines, const std::function<int64_t(const std::string&)>& value)
{
	std::vector<std::string> active = lines;
	std::vector<bool> stack;
	for (auto& line : active)
	{
		std::string operand;
		const std::string directive = Directive(line, &operand);
		if (directive == "if")
		{
			stack.push_back(Condition(operand, value).Evaluate() != 0);
		}
		else if (directive == "else")
		{
			if (stack.empty())
			{
				throw std::runtime_error("an else outside an if");
			}
			stack.back() = !stack.back();
		}
		else if (directive == "endif")
		{
			if (stack.empty())
			{
				throw std::runtime_error("an endif outside an if");
			}
			stack.pop_back();
		}
		else if (directive == "elseif")
		{
			throw std::runtime_error("elseif isn't read");
		}
		if (!directive.empty() || !std::all_of(stack.cbegin(), stack.cend(), [](bool b) { return b; }))
		{
			line.clear();
		}
	}
	return active;
}

// The data lines' labels in a routine ("_InteractOffsets: dc.w ..."), which AsmSource::FindRoutine
// skips as labels, blanked so that the data is matched as code (as SpriteDataCombat.cpp's)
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

// A line of the view the code was written into, put back into the file: with its data label, if
// BlankDataLabels took it off
std::string Restored(const std::string& original, const std::string& written)
{
	const std::size_t colon = original.find(':');
	if (!original.empty() && original.front() == '_' && colon != std::string::npos && written.compare(0, colon + 1, std::string(colon + 1, ' ')) == 0)
	{
		return original.substr(0, colon + 1) + written.substr(colon + 1);
	}
	return written;
}

// How the disassembly's lines read for the build
struct AsmView
{
	std::filesystem::path asm_file;
	std::filesystem::path base;
	const CodeShape::Defines& defines;
	std::map<std::string, int64_t> options;

	int64_t Value(const std::string& name)
	{
		const auto found = options.find(name);
		if (found != options.end())
		{
			return found->second;
		}
		if (defines.count(name) == 0 && !name.empty() && (std::isalpha(static_cast<unsigned char>(name.front())) || name.front() == '_'))
		{
			// A build option (REGION, the FIX_ flags): the build's own
			const int64_t value = CodeShape::BuildOption(asm_file, base, name);
			options[name] = value;
			return value;
		}
		const int64_t value = CodeShape::Evaluate(name, defines);
		if (value < 0)
		{
			throw std::runtime_error("the condition's " + name + " has no value");
		}
		return value;
	}
	std::vector<std::string> Lines(const std::vector<std::string>& file)
	{
		return ActiveLines(BlankDataLabels(file), [this](const std::string& name) { return Value(name); });
	}
};

// What the elements are, from the shapes present: each element's first site present (the others
// present must hold the same); a field none of whose sites are present isn't the release's
SpriteData::PlayerActionRules RulesFromValues(const ShapeValues& values)
{
	SpriteData::PlayerActionRules rules;
	for (const auto& field : ActionFields())
	{
		SpriteData::PlayerActionRules::Value v{ field.section, field.key, {}, field.writable, field.list, field.boolean };
		bool present = true;
		for (const auto& element : field.elements)
		{
			std::optional<int64_t> value;
			for (const auto& site : element)
			{
				const auto found = values.find(site.shape().address);
				if (found == values.cend())
				{
					continue;
				}
				const int64_t here = site.operand ? found->second.at(site.operand) >> field.shift : site.fixed;
				if (value && *value != here)
				{
					throw std::runtime_error(std::string(field.section) + '.' + field.key + " differs between its places in the code");
				}
				value = here;
			}
			if (!value)
			{
				present = false;
				break;
			}
			v.values.push_back(*value);
		}
		if (present)
		{
			rules.values.push_back(v);
		}
	}
	return rules;
}

// The shapes' operands as the rules give them (those of the shapes in present)
ShapeValues ValuesFromRules(const SpriteData::PlayerActionRules& rules, const ShapeValues& present)
{
	ShapeValues values = present;
	for (const auto& field : ActionFields())
	{
		const auto* v = rules.Find(field.section, field.key);
		if (!v)
		{
			continue;
		}
		for (std::size_t i = 0; i < field.elements.size() && i < v->size(); ++i)
		{
			for (const auto& site : field.elements[i])
			{
				if (site.operand && values.count(site.shape().address) > 0)
				{
					values[site.shape().address][site.operand] = (*v)[i] << field.shift;
				}
			}
		}
	}
	return values;
}

const ActionField* FindField(const std::string& section, const std::string& key)
{
	for (const auto& field : ActionFields())
	{
		if (section == field.section && key == field.key)
		{
			return &field;
		}
	}
	return nullptr;
}

// What an operand of this kind can hold
bool Holds(char kind, int64_t value)
{
	switch (kind)
	{
	case 'c': case 'b': return value >= 0 && value <= 0xFF;
	case 'w': return value >= 0 && value <= 0xFFFF;
	case 'f': return value >= 0 && value < CodeShape::FLAG_BYTES_ADDRESSABLE * 8;
	case 'l': return value >= 0 && value <= 0xFFFFFFFFLL;
	case 'q': return value >= 1 && value <= 8;
	default: return false;
	}
}

std::string HexText(int64_t value)
{
	return StrPrintf("0x%llX", static_cast<unsigned long long>(value));
}

} // namespace

const std::vector<int64_t>* SpriteData::PlayerActionRules::Find(const std::string& section, const std::string& key) const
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

const std::optional<SpriteData::PlayerActionRules>& SpriteData::GetPlayerActionRules() const
{
	return m_player_action_rules;
}

const std::string& SpriteData::GetPlayerActionRulesError() const
{
	return m_player_action_rules_error;
}

std::optional<std::string> SpriteData::CheckPlayerActionRules(const std::optional<PlayerActionRules>& rules) const
{
	if (!m_player_action_rules_orig)
	{
		return rules ? std::optional<std::string>("There is no player action code to write rules into.") : std::nullopt;
	}
	if (!rules)
	{
		return std::string("The player action code always holds its values: they can't be removed.");
	}
	const auto& orig = *m_player_action_rules_orig;
	if (rules->values.size() != orig.values.size())
	{
		return std::string("The player action rules must hold every value, once.");
	}
	for (std::size_t i = 0; i < orig.values.size(); ++i)
	{
		const auto& want = orig.values[i];
		const auto& have = rules->values[i];
		const std::string name = want.section + '.' + want.key;
		if (have.section != want.section || have.key != want.key || have.values.size() != want.values.size() || have.list != want.list ||
			have.boolean != want.boolean)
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
		const auto* field = FindField(want.section, want.key);
		for (std::size_t k = 0; field && k < have.values.size(); ++k)
		{
			for (const auto& site : field->elements[k])
			{
				if (!site.operand)
				{
					continue;
				}
				const char kind = CodeShape::Detail::Kinds(site.shape()).at(site.operand);
				const int64_t operand = have.values[k] << field->shift;
				if (have.values[k] < 0 || !Holds(kind, operand) || (operand >> field->shift) != have.values[k])
				{
					return name + " holds " + HexText(have.values[k]) + ", which its operand can't" +
						(kind == 'q' ? " (it is a quick count, 1 to 8)." : ".");
				}
			}
		}
	}
	return std::nullopt;
}

bool SpriteData::SetPlayerActionRules(const std::optional<PlayerActionRules>& rules)
{
	if (CheckPlayerActionRules(rules))
	{
		return false;
	}
	m_player_action_rules = rules;
	return true;
}

std::string SpriteData::GetPlayerActionRulesYaml() const
{
	YAML::Emitter out;
	out << YAML::BeginMap;
	if (m_player_action_rules)
	{
		std::string section;
		for (const auto& v : m_player_action_rules->values)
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
			out << YAML::Key << v.key << YAML::Value;
			if (v.boolean)
			{
				out << (v.values.front() != 0);
			}
			else if (!v.list)
			{
				out << YAML::Hex << v.values.front() << YAML::Dec;
			}
			else
			{
				out << YAML::Hex << YAML::Flow << YAML::BeginSeq;
				for (const auto value : v.values)
				{
					out << value;
				}
				out << YAML::EndSeq << YAML::Dec;
			}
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

bool SpriteData::ApplyPlayerActionRulesYaml(const std::string& yaml, std::string* error)
{
	const auto fail = [&](const std::string& reason)
	{
		if (error)
		{
			*error = reason;
		}
		Debug("Player action rules not applied: " + reason);
		return false;
	};
	std::optional<PlayerActionRules> rules;
	try
	{
		const YAML::Node root = YAML::Load(yaml);
		if (!root.IsNull() && !root.IsMap())
		{
			return fail("The player action rules must be a map.");
		}
		if (root.size() > 0)
		{
			if (!m_player_action_rules_orig)
			{
				return fail("There is no player action code to write rules into.");
			}
			// Every section and key the release's code has, once, and nothing else
			std::map<std::string, std::set<std::string>> keys;
			for (const auto& v : m_player_action_rules_orig->values)
			{
				keys[v.section].insert(v.key);
			}
			std::set<std::string> sections;
			for (const auto& entry : root)
			{
				const auto section = entry.first.as<std::string>();
				if (keys.count(section) == 0)
				{
					return fail("The player action rules have an unknown section '" + section + "'.");
				}
				if (!sections.insert(section).second)
				{
					return fail("The player action rules have '" + section + "' twice.");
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
				for (const auto& key : keys[section])
				{
					if (seen.count(key) == 0)
					{
						return fail(section + " lacks '" + key + "'.");
					}
				}
			}
			for (const auto& [section, _] : keys)
			{
				if (sections.count(section) == 0)
				{
					return fail("The player action rules lack '" + section + "'.");
				}
			}
			PlayerActionRules r = *m_player_action_rules_orig;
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
				if (v.boolean)
				{
					bool value = false;
					if (!node.IsScalar() || !YAML::convert<bool>::decode(node, value))
					{
						return fail(name + " must be true or false.");
					}
					v.values.front() = value ? 1 : 0;
				}
				else if (!v.list)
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
	if (const auto reason = CheckPlayerActionRules(rules))
	{
		return fail(*reason);
	}
	SetPlayerActionRules(rules);
	return true;
}

bool SpriteData::RomLoadPlayerActionRules(const Rom& rom)
{
	// Code that differs from the stock routines (a modified ROM) simply has no rules: nothing
	// here fails the load. A shape the release has no section for isn't its code (see
	// Alternatives).
	m_player_action_rules.reset();
	m_player_action_rules_error.clear();
	try
	{
		ShapeValues values;
		for (const auto* shape : ActionShapes())
		{
			try
			{
				rom.get_section(shape->address);
			}
			catch (const std::exception&)
			{
				continue;
			}
			values[shape->address] = CodeShape::ReadRom(rom, *shape);
		}
		CheckPresent(values);
		m_player_action_rules = RulesFromValues(values);
	}
	catch (const std::exception& e)
	{
		m_player_action_rules.reset();
		m_player_action_rules_error = e.what();
	}
	m_player_action_rules_orig = m_player_action_rules;
	return true;
}

bool SpriteData::RomPrepareInjectPlayerActionRules(const Rom& rom)
{
	if (!m_player_action_rules_orig || !m_player_action_rules)
	{
		return !m_player_action_rules;
	}
	if (CheckPlayerActionRules(m_player_action_rules))
	{
		return false;
	}
	// Only the operands whose values change, each at its own address
	try
	{
		ShapeValues present;
		for (const auto* shape : ActionShapes())
		{
			try
			{
				rom.get_section(shape->address);
			}
			catch (const std::exception&)
			{
				continue;
			}
			present[shape->address] = CodeShape::ReadRom(rom, *shape);
		}
		const auto values = ValuesFromRules(*m_player_action_rules, present);
		const auto orig = ValuesFromRules(*m_player_action_rules_orig, present);
		for (const auto& [address, _] : present)
		{
			const auto* shape = *std::find_if(ActionShapes().cbegin(), ActionShapes().cend(), [&](const auto* s) { return s->address == address; });
			for (const auto& [at, bytes] : CodeShape::EncodeRomOperands(rom, *shape, values.at(address), &orig.at(address)))
			{
				m_pending_writes.push_back({ StrPrintf("%s@%06X", address.c_str(), at), std::make_shared<ByteVector>(bytes) });
			}
		}
	}
	catch (const std::exception&)
	{
		return false;
	}
	return true;
}

bool SpriteData::AsmLoadPlayerActionRules()
{
	m_player_action_rules.reset();
	m_player_action_rules_error.clear();
	try
	{
		AsmView view{ GetAsmFilename(), GetBasePath(), m_sprite_constants, {} };
		std::map<std::string, std::vector<std::string>> files;
		ShapeValues values;
		for (const auto* shape : ActionShapes())
		{
			auto found = files.find(shape->file);
			if (found == files.end())
			{
				found = files.emplace(shape->file, view.Lines(AsmSource::ReadLines(GetBasePath() / shape->file))).first;
			}
			try
			{
				values[shape->address] = CodeShape::ReadAsm(found->second, *shape, m_sprite_constants);
			}
			catch (const std::exception&)
			{
				if (!IsAlternative(shape))
				{
					throw;
				}
			}
		}
		ResolvePairs(values, files, m_sprite_constants);
		CheckPresent(values);
		m_player_action_rules = RulesFromValues(values);
	}
	catch (const std::exception& e)
	{
		m_player_action_rules.reset();
		m_player_action_rules_error = e.what();
	}
	m_player_action_rules_orig = m_player_action_rules;
	return true;
}

bool SpriteData::AsmSavePlayerActionRules(const std::filesystem::path& dir)
{
	if (!m_player_action_rules_orig || !m_player_action_rules)
	{
		return !m_player_action_rules;
	}
	if (CheckPlayerActionRules(m_player_action_rules))
	{
		return false;
	}
	// Rewrites only the operands whose value changes, in the build's lines, so unchanged code is
	// left exactly as it was. A rewritten line loses its comment.
	try
	{
		AsmView view{ GetAsmFilename(), GetBasePath(), m_sprite_constants, {} };
		std::map<std::string, std::vector<const CodeShape::Shape*>> by_file;
		for (const auto* shape : ActionShapes())
		{
			by_file[shape->file].push_back(shape);
		}
		bool ok = true;
		for (const auto& [file, list] : by_file)
		{
			ok = CodeShape::PatchAsmFile(dir, GetBasePath(), file, *m_player_action_rules == *m_player_action_rules_orig,
				[&](std::vector<std::string>& lines)
				{
					auto active = view.Lines(lines);
					ShapeValues present;
					for (const auto* shape : list)
					{
						try
						{
							present[shape->address] = CodeShape::ReadAsm(active, *shape, m_sprite_constants);
						}
						catch (const std::exception&)
						{
							if (!IsAlternative(shape))
							{
								throw;
							}
						}
					}
					ResolvePairs(present, { { file, active } }, m_sprite_constants);
					const auto values = ValuesFromRules(*m_player_action_rules, present);
					const auto before = active;
					bool changed = false;
					for (const auto* shape : list)
					{
						if (present.count(shape->address) > 0)
						{
							changed = CodeShape::WriteAsm(active, *shape, values.at(shape->address), m_sprite_constants) || changed;
						}
					}
					for (std::size_t i = 0; i < lines.size(); ++i)
					{
						if (active[i] != before[i])
						{
							lines[i] = Restored(lines[i], active[i]);
						}
					}
					return changed;
				}) && ok;
		}
		return ok;
	}
	catch (const std::exception&)
	{
	}
	return false;
}

bool SpriteData::PlayerActionRulesModified() const
{
	return m_player_action_rules != m_player_action_rules_orig;
}

namespace {

// The debug menu's shapes, each once; of the flag options' two forms a release has one
const std::vector<const CodeShape::Shape*>& DebugMenuShapes()
{
	static const std::vector<const CodeShape::Shape*> shapes = {
		&DebugMenuShape(), &DebugMenuOpenShape(), &DebugMenuNamesShape(), &DebugMenuJumpsShape(),
		&DebugSoundShape(), &DebugSoundOpenShape(), &DebugSoundListShape(),
		&DebugMusicShape(), &DebugMusicOpenShape(), &DebugMusicListShape(),
		&DebugMapShape(), &DebugMapOpenShape(), &DebugMapListShape(),
		&DebugFlagShape(), &DebugFlagOpenShape(), &DebugFlagEnterShape(), &DebugFlagOptionsShape(),
		&DebugFlagOptionsDeFrShape(), &DebugFlagListShape(), &DebugPollShape(),
	};
	return shapes;
}

bool IsDebugAlternative(const CodeShape::Shape* shape)
{
	return shape == &DebugFlagOptionsShape() || shape == &DebugFlagOptionsDeFrShape();
}

// The menu from its shapes' operands. Throws unless every shape (one flag options form) is
// present and each menu's last cursor index is its list's.
SpriteData::DebugMenu DebugMenuFromValues(const ShapeValues& values)
{
	const auto of = [&](const CodeShape::Shape& shape) -> const CodeShape::Values&
	{
		const auto found = values.find(shape.address);
		if (found == values.cend())
		{
			throw std::runtime_error(shape.routine + " (" + shape.file + ") isn't the code this library knows");
		}
		return found->second;
	};
	const auto list = [&](const CodeShape::Values& v, const std::string& prefix)
	{
		std::vector<int64_t> out;
		for (std::size_t i = 0; v.count(prefix + std::to_string(i)) > 0; ++i)
		{
			out.push_back(v.at(prefix + std::to_string(i)));
		}
		return out;
	};
	const auto check = [](const CodeShape::Shape& shape, int64_t last, std::size_t size)
	{
		if (size == 0 || last != static_cast<int64_t>(size) - 1)
		{
			throw std::runtime_error(shape.routine + "'s last option isn't its list's");
		}
	};
	const int forms = static_cast<int>(values.count(DebugFlagOptionsShape().address) + values.count(DebugFlagOptionsDeFrShape().address));
	if (forms != 1)
	{
		throw std::runtime_error("FlagMenuOpts (code/misc/debugmenu.asm) isn't either form of the code this library knows");
	}
	const auto& options = values.count(DebugFlagOptionsShape().address) > 0 ? of(DebugFlagOptionsShape()) : of(DebugFlagOptionsDeFrShape());
	SpriteData::DebugMenu menu;
	menu.title = static_cast<uint16_t>(of(DebugMenuOpenShape()).at("title"));
	menu.names = { static_cast<uint16_t>(of(DebugMenuNamesShape()).at("map")), static_cast<uint16_t>(of(DebugMenuJumpsShape()).at("flag")),
		static_cast<uint16_t>(of(DebugMenuJumpsShape()).at("sound")), static_cast<uint16_t>(of(DebugMenuJumpsShape()).at("music")) };
	check(DebugMenuShape(), of(DebugMenuShape()).at("last"), menu.names.size());
	menu.map_title = static_cast<uint16_t>(of(DebugMapOpenShape()).at("title"));
	menu.map_names = static_cast<uint16_t>(menu.map_title + of(DebugMapOpenShape()).at("step"));
	const auto rooms = list(of(DebugMapListShape()), "map_room_");
	const auto xys = list(of(DebugMapListShape()), "map_xy_");
	for (std::size_t i = 0; i < rooms.size() && i < xys.size(); ++i)
	{
		menu.maps.push_back({ static_cast<uint16_t>(rooms[i]), static_cast<uint8_t>(xys[i] >> 8), static_cast<uint8_t>(xys[i] & 0xFF) });
	}
	check(DebugMapShape(), of(DebugMapShape()).at("last"), menu.maps.size());
	menu.flag_title = static_cast<uint16_t>(of(DebugFlagOpenShape()).at("title"));
	menu.flag_names = static_cast<uint16_t>(menu.flag_title + of(DebugFlagOpenShape()).at("step"));
	for (const auto option : list(options, "option_"))
	{
		menu.flag_options.push_back(static_cast<uint16_t>(option));
	}
	check(DebugFlagShape(), of(DebugFlagShape()).at("last"), menu.flag_options.size());
	for (const auto flag : list(of(DebugFlagListShape()), "flag_"))
	{
		menu.flags_to_set.push_back(static_cast<uint16_t>(flag));
	}
	// FlagMenuEnter's moveq #n,d0 / clr.l (a0)+ / dbf: n + 1 longs
	menu.clear_bytes = static_cast<uint16_t>((of(DebugFlagEnterShape()).at("longs") + 1) * 4);
	menu.sound_title = static_cast<uint16_t>(of(DebugSoundOpenShape()).at("title"));
	menu.sound_number = static_cast<uint16_t>(menu.sound_title + of(DebugSoundOpenShape()).at("step"));
	for (const auto id : list(of(DebugSoundListShape()), "sound_"))
	{
		menu.sounds.push_back(static_cast<uint8_t>(id));
	}
	check(DebugSoundShape(), of(DebugSoundShape()).at("last"), menu.sounds.size());
	menu.sound_fade_out = static_cast<uint8_t>(of(DebugSoundShape()).at("fade_out"));
	menu.music_title = static_cast<uint16_t>(of(DebugMusicOpenShape()).at("title"));
	menu.music_number = static_cast<uint16_t>(of(DebugMusicOpenShape()).at("number"));
	for (const auto id : list(of(DebugMusicListShape()), "music_"))
	{
		menu.music.push_back(static_cast<uint8_t>(id));
	}
	check(DebugMusicShape(), of(DebugMusicShape()).at("last"), menu.music.size());
	menu.music_fade_out = static_cast<uint8_t>(of(DebugMusicShape()).at("fade_out"));
	for (std::size_t i = 0; i < menu.buttons.size(); ++i)
	{
		menu.buttons[i] = static_cast<uint8_t>(of(DebugPollShape()).at("button_" + std::to_string(i)));
	}
	return menu;
}

// _buttonActions' offsets into a menu's action table, by name
const char* ButtonActionName(uint8_t offset)
{
	switch (offset)
	{
	case 0: return "none";
	case 2: return "enter";
	case 4: return "exit";
	case 6: return "next";
	case 8: return "previous";
	default: return nullptr;
	}
}

} // namespace

const std::optional<SpriteData::DebugMenu>& SpriteData::GetDebugMenu() const
{
	return m_debug_menu;
}

const std::string& SpriteData::GetDebugMenuError() const
{
	return m_debug_menu_error;
}

std::string SpriteData::GetDebugMenuYaml() const
{
	YAML::Emitter out;
	out << YAML::BeginMap;
	if (m_debug_menu)
	{
		const auto& m = *m_debug_menu;
		out << YAML::Key << "title" << YAML::Value << YAML::Hex << m.title << YAML::Dec;
		out << YAML::Key << "buttons" << YAML::Value << YAML::Flow << YAML::BeginSeq;
		for (const auto offset : m.buttons)
		{
			const char* name = ButtonActionName(offset);
			if (name)
			{
				out << name;
			}
			else
			{
				out << YAML::Hex << static_cast<int>(offset) << YAML::Dec;
			}
		}
		out << YAML::EndSeq << YAML::Comment("by the pad's bit: Up, Down, Left, Right, B, C, A, Start");
		out << YAML::Key << "menus" << YAML::Value << YAML::BeginSeq;
		const auto head = [&](const char* kind, uint16_t name, uint16_t title)
		{
			out << YAML::BeginMap;
			out << YAML::Key << "kind" << YAML::Value << kind;
			out << YAML::Key << "name" << YAML::Value << YAML::Hex << name << YAML::Dec;
			out << YAML::Key << "title" << YAML::Value << YAML::Hex << title << YAML::Dec;
		};
		const auto ids = [&](const auto& values)
		{
			out << YAML::Hex << YAML::Flow << YAML::BeginSeq;
			for (const auto value : values)
			{
				out << static_cast<int>(value);
			}
			out << YAML::EndSeq << YAML::Dec;
		};
		head("map", m.names[0], m.map_title);
		out << YAML::Key << "option_names" << YAML::Value << YAML::Hex << m.map_names << YAML::Dec;
		out << YAML::Key << "options" << YAML::Value << YAML::BeginSeq;
		for (const auto& map : m.maps)
		{
			out << YAML::Flow << YAML::BeginMap << YAML::Hex;
			out << YAML::Key << "room" << YAML::Value << map.room;
			out << YAML::Key << "x" << YAML::Value << static_cast<int>(map.x);
			out << YAML::Key << "y" << YAML::Value << static_cast<int>(map.y);
			out << YAML::Dec << YAML::EndMap;
		}
		out << YAML::EndSeq << YAML::EndMap;
		head("flag", m.names[1], m.flag_title);
		out << YAML::Key << "option_names" << YAML::Value << YAML::Hex << m.flag_names << YAML::Dec;
		out << YAML::Key << "clear_bytes" << YAML::Value << YAML::Hex << m.clear_bytes << YAML::Dec;
		out << YAML::Key << "options" << YAML::Value;
		ids(m.flag_options);
		out << YAML::Key << "to_set" << YAML::Value;
		ids(m.flags_to_set);
		out << YAML::EndMap;
		head("sound", m.names[2], m.sound_title);
		out << YAML::Key << "number" << YAML::Value << YAML::Hex << m.sound_number << YAML::Dec;
		out << YAML::Key << "fade_out" << YAML::Value << YAML::Hex << static_cast<int>(m.sound_fade_out) << YAML::Dec;
		out << YAML::Key << "options" << YAML::Value;
		ids(m.sounds);
		out << YAML::EndMap;
		head("music", m.names[3], m.music_title);
		out << YAML::Key << "number" << YAML::Value << YAML::Hex << m.music_number << YAML::Dec;
		out << YAML::Key << "fade_out" << YAML::Value << YAML::Hex << static_cast<int>(m.music_fade_out) << YAML::Dec;
		out << YAML::Key << "options" << YAML::Value;
		ids(m.music);
		out << YAML::EndMap;
		out << YAML::EndSeq;
	}
	out << YAML::EndMap;
	return std::string(out.c_str()) + "\n";
}

bool SpriteData::ApplyDebugMenuYaml(const std::string& yaml, std::string* error)
{
	// Read-only: the same menu as the code's, compared as parsed YAML
	const auto fail = [&](const std::string& reason)
	{
		if (error)
		{
			*error = reason;
		}
		Debug("Debug menu not applied: " + reason);
		return false;
	};
	try
	{
		const auto same = [](const auto& self, const YAML::Node& a, const YAML::Node& b) -> bool
		{
			if (a.Type() != b.Type())
			{
				return false;
			}
			if (a.IsScalar())
			{
				long long x = 0, y = 0;
				if (YAML::convert<long long>::decode(a, x) && YAML::convert<long long>::decode(b, y))
				{
					return x == y;
				}
				return a.Scalar() == b.Scalar();
			}
			if (a.IsSequence())
			{
				if (a.size() != b.size())
				{
					return false;
				}
				for (std::size_t i = 0; i < a.size(); ++i)
				{
					if (!self(self, a[i], b[i]))
					{
						return false;
					}
				}
				return true;
			}
			if (a.IsMap())
			{
				if (a.size() != b.size())
				{
					return false;
				}
				for (const auto& entry : a)
				{
					const auto key = entry.first.as<std::string>();
					if (!b[key] || !self(self, entry.second, b[key]))
					{
						return false;
					}
				}
				return true;
			}
			return true;
		};
		if (!same(same, YAML::Load(yaml), YAML::Load(GetDebugMenuYaml())))
		{
			return fail("The debug menu is read-only: it is the code's.");
		}
	}
	catch (const std::exception& e)
	{
		return fail(e.what());
	}
	return true;
}

bool SpriteData::RomLoadDebugMenu(const Rom& rom)
{
	// Code that differs from the stock routines (a modified ROM) simply has no menu
	m_debug_menu.reset();
	m_debug_menu_error.clear();
	try
	{
		ShapeValues values;
		for (const auto* shape : DebugMenuShapes())
		{
			try
			{
				rom.get_section(shape->address);
			}
			catch (const std::exception&)
			{
				if (IsDebugAlternative(shape))
				{
					continue;
				}
				throw std::runtime_error(shape->routine + " (" + shape->file + ") has no section for the release");
			}
			values[shape->address] = CodeShape::ReadRom(rom, *shape);
		}
		m_debug_menu = DebugMenuFromValues(values);
	}
	catch (const std::exception& e)
	{
		m_debug_menu.reset();
		m_debug_menu_error = e.what();
	}
	return true;
}

bool SpriteData::AsmLoadDebugMenu()
{
	m_debug_menu.reset();
	m_debug_menu_error.clear();
	try
	{
		AsmView view{ GetAsmFilename(), GetBasePath(), m_sprite_constants, {} };
		std::map<std::string, std::vector<std::string>> files;
		ShapeValues values;
		for (const auto* shape : DebugMenuShapes())
		{
			auto found = files.find(shape->file);
			if (found == files.end())
			{
				found = files.emplace(shape->file, view.Lines(AsmSource::ReadLines(GetBasePath() / shape->file))).first;
			}
			try
			{
				values[shape->address] = CodeShape::ReadAsm(found->second, *shape, m_sprite_constants);
			}
			catch (const std::exception&)
			{
				if (!IsDebugAlternative(shape))
				{
					throw;
				}
			}
		}
		m_debug_menu = DebugMenuFromValues(values);
	}
	catch (const std::exception& e)
	{
		m_debug_menu.reset();
		m_debug_menu_error = e.what();
	}
	return true;
}

} // namespace Landstalker
