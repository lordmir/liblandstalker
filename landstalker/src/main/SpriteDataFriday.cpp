// Friday's overlay animation (entities/friday.yaml): the values UpdateFridayAnimation keeps in its
// code (fridayanimation.asm) and its sway table, read from the code by its shape in each release's
// ROM and in the disassembly and written back into the operands and the table's bytes only; and its
// waypoint paths, the animation tables' (FridayAnimation1-15, SpriteData::GetFridayAnimationPath),
// together SpriteData::GetFridayRules.
#include <landstalker/main/SpriteData.h>
#include <landstalker/main/RomLabels.h>
#include <landstalker/misc/Utils.h>

#include "CodeShape.h"

#include <yaml-cpp/yaml.h>

#include <algorithm>
#include <cctype>
#include <map>
#include <set>

namespace Landstalker {

namespace {

namespace L = RomLabels::Friday;

// The code shapes: generated from the disassembly's six builds (each instruction's bytes, those
// that differ by release "??"), the operands marked by hand. path_1 to path_15 are the ROM's lea
// displacements to the paths, which the disassembly names (FridayAnimation1(pc)...): the animation
// tables' own, read only to match the code.

// UpdateFridayAnimation (code/misc/fridayanimation.asm)
const CodeShape::Shape& UpdateShape()
{
	static const CodeShape::Shape shape{ "UpdateFridayAnimation", "code/misc/fridayanimation.asm", L::UPDATE_CODE, {
		{ "48e7 fffe",                          "movem.l", { "d0-a6", "-(sp)" } },
		{ "1039 00ff 114b",                     "move.b",  { "(g_FridayAnimation1).l", "d0" } },
		{ "6700 00d8",                          "beq.w",   { "_done" } },
		{ "0c79 8a18 00ff 0fc4",                "cmpi.w",  { "#$8A18", "(g_VDPReg10_HIntLine).l" } },
		{ "6700 00cc",                          "beq.w",   { "_done" } },
		{ "0c79 921c 00ff 0fd4",                "cmpi.w",  { "#$921C", "(g_VDPReg18_WindowVPos).l" } },
		{ "6700 00c0",                          "beq.w",   { "_done" } },
		{ "0c00 0010",                          "cmpi.b",  { "#$10", "d0" } },
		{ "6300 00be",                          "bls.w",   { "_flyUp" } },
		{ "0c00 0020",                          "cmpi.b",  { "#$20", "d0" } },
		{ "6300 0140",                          "bls.w",   { "_hover" } },
		{ "0c00 0021",                          "cmpi.b",  { "#$21", "d0" } },
		{ "6300 01ec",                          "bls.w",   { "_perch" } },
		{ "0c00 0022",                          "cmpi.b",  { "#$22", "d0" } },
		{ "6300 020a",                          "bls.w",   { "_flapWings" } },
		{ "0c00 0024",                          "cmpi.b",  { "#$24", "d0" } },
		{ "6300 0098",                          "bls.w",   { "_done" } },
		{ "0c00 0030",                          "cmpi.b",  { "#$30", "d0" } },
		{ "6300 01a4",                          "bls.w",   { "_shake" } },
		{ "0c00 0040",                          "cmpi.b",  { "#$40", "d0" } },
		{ "6300 0204",                          "bls.w",   { "_flyDown" } },
		{ "0c00 0050",                          "cmpi.b",  { "#$50", "d0" } },
		{ "6300 023c",                          "bls.w",   { "_spell" } },
		{ "0c00 0052",                          "cmpi.b",  { "#$52", "d0" } },
		{ "6300 02e8",                          "bls.w",   { "_path1" } },
		{ "0c00 0054",                          "cmpi.b",  { "#$54", "d0" } },
		{ "6300 02ec",                          "bls.w",   { "_path2" } },
		{ "0c00 0056",                          "cmpi.b",  { "#$56", "d0" } },
		{ "6300 02f0",                          "bls.w",   { "_path3" } },
		{ "0c00 0058",                          "cmpi.b",  { "#$58", "d0" } },
		{ "6300 02f2",                          "bls.w",   { "_path4" } },
		{ "0c00 005a",                          "cmpi.b",  { "#$5A", "d0" } },
		{ "6300 02f4",                          "bls.w",   { "_path5" } },
		{ "0c00 005c",                          "cmpi.b",  { "#$5C", "d0" } },
		{ "6300 02f6",                          "bls.w",   { "_path6" } },
		{ "0c00 005e",                          "cmpi.b",  { "#$5E", "d0" } },
		{ "6300 02f8",                          "bls.w",   { "_path7" } },
		{ "0c00 0060",                          "cmpi.b",  { "#$60", "d0" } },
		{ "6300 02fa",                          "bls.w",   { "_path8" } },
		{ "0c00 0062",                          "cmpi.b",  { "#$62", "d0" } },
		{ "6300 02fc",                          "bls.w",   { "_path9" } },
		{ "0c00 0064",                          "cmpi.b",  { "#$64", "d0" } },
		{ "6300 02fe",                          "bls.w",   { "_path10" } },
		{ "0c00 0066",                          "cmpi.b",  { "#$66", "d0" } },
		{ "6300 0300",                          "bls.w",   { "_path11" } },
		{ "0c00 0068",                          "cmpi.b",  { "#$68", "d0" } },
		{ "6300 0302",                          "bls.w",   { "_path12" } },
		{ "0c00 006a",                          "cmpi.b",  { "#$6A", "d0" } },
		{ "6300 0304",                          "bls.w",   { "_path13" } },
		{ "0c00 006c",                          "cmpi.b",  { "#$6C", "d0" } },
		{ "6300 0306",                          "bls.w",   { "_path14" } },
		{ "0c00 006e",                          "cmpi.b",  { "#$6E", "d0" } },
		{ "6300 0308",                          "bls.w",   { "_path15" } },
		{ "4239 00ff 114b",                     "clr.b",   { "(g_FridayAnimation1).l" } },
		{ "4cdf 7fff",                          "movem.l", { "(sp)+", "d0-a6" } },
		{ "4e75",                               "rts",     {  } },
		{ "0c00 0001",                          "cmpi.b",  { "#$01", "d0" } },
		{ "6226",                               "bhi.s",   { "_flyUpStep" } },
		{ "4239 00ff 114c",                     "clr.b",   { "(g_FridayAnimFramecount).l" } },
		{ "13fc 0002 00ff 114b",                "move.b",  { "#$02", "(g_FridayAnimation1).l" } },
		{ "41f9 00ff 0588",                     "lea",     { "(gVDPSprFriday_Y).l", "a0" } },
		{ "30fc {fly_up_y:w}",                  "move.w",  { "#{fly_up_y}", "(a0)+" } },
		{ "30fc {size:w}",                      "move.w",  { "#{size}", "(a0)+" } },
		{ "30fc {tile:w}",                      "move.w",  { "#{tile}", "(a0)+" } },
		{ "30fc {fly_up_x:w}",                  "move.w",  { "#{fly_up_x}", "(a0)+" } },
		{ "60ce",                               "bra.s",   { "_done" } },
		{ "{fly_up_speed:q=5179} 00ff 0588",    "subq.w",  { "#{fly_up_speed}", "(gVDPSprFriday_Y).l" } },
		{ "6106",                               "bsr.s",   { "CalcFridaySway" } },
		{ "6124",                               "bsr.s",   { "ApplyFridaySwayX" } },
		{ "6000 012c",                          "bra.w",   { "_flapWings" } },
	}, {  } };
	return shape;
}

// CalcFridaySway (code/misc/fridayanimation.asm)
const CodeShape::Shape& SwayShape()
{
	static const CodeShape::Shape shape{ "CalcFridaySway", "code/misc/fridayanimation.asm", L::SWAY_CODE, {
		{ "4240",                               "clr.w",   { "d0" } },
		{ "1039 00ff 114c",                     "move.b",  { "(g_FridayAnimFramecount).l", "d0" } },
		{ "{sway_step:q=5039} 00ff 114c",       "addq.b",  { "#{sway_step}", "(g_FridayAnimFramecount).l" } },
		{ "e408",                               "lsr.b",   { "#2", "d0" } },
		{ "0c00 0008",                          "cmpi.b",  { "#$08", "d0" } },
		{ "6504",                               "bcs.s",   { "_swayLookup" } },
		{ "0a00 000f",                          "eori.b",  { "#$0F", "d0" } },
		{ "103b 002c",                          "move.b",  { "FridaySwayTable(pc,d0.w)", "d0" } },
		{ "4e75",                               "rts",     {  } },
	}, {  } };
	return shape;
}

// ApplyFridaySwayX (code/misc/fridayanimation.asm)
const CodeShape::Shape& ApplySwayShape()
{
	static const CodeShape::Shape shape{ "ApplyFridaySwayX", "code/misc/fridayanimation.asm", L::APPLY_SWAY_CODE, {
		{ "4880",                               "ext.w",   { "d0" } },
		{ "0640 {sway_centre:w}",               "addi.w",  { "#{sway_centre}", "d0" } },
		{ "33c0 00ff 058e",                     "move.w",  { "d0", "(gVDPSprFriday_X).l" } },
		{ "0c39 {sway_end:b} 00ff 114c",        "cmpi.b",  { "#{sway_end}", "(g_FridayAnimFramecount).l" } },
		{ "6310",                               "bls.s",   { "_swayRts" } },
		{ "4239 00ff 114b",                     "clr.b",   { "(g_FridayAnimation1).l" } },
		{ "13f9 00ff 114d 00ff 114b",           "move.b",  { "(g_FridayAnimation2).l", "(g_FridayAnimation1).l" } },
		{ "4e75",                               "rts",     {  } },
	}, {  } };
	return shape;
}

// FridaySwayTable (code/misc/fridayanimation.asm)
const CodeShape::Shape& MovesShape()
{
	static const CodeShape::Shape shape{ "FridaySwayTable", "code/misc/fridayanimation.asm", L::MOVES_CODE, {
		{ "0c00 0011",                          "cmpi.b",  { "#$11", "d0" } },
		{ "620e",                               "bhi.s",   { "_hoverStep" } },
		{ "4239 00ff 114c",                     "clr.b",   { "(g_FridayAnimFramecount).l" } },
		{ "13fc 0012 00ff 114b",                "move.b",  { "#$12", "(g_FridayAnimation1).l" } },
		{ "1039 00ff 114c",                     "move.b",  { "(g_FridayAnimFramecount).l", "d0" } },
		{ "5839 00ff 114c",                     "addq.b",  { "#4", "(g_FridayAnimFramecount).l" } },
		{ "e408",                               "lsr.b",   { "#2", "d0" } },
		{ "0c00 0020",                          "cmpi.b",  { "#$20", "d0" } },
		{ "644e",                               "bcc.s",   { "_hoverEnd" } },
		{ "0240 001f",                          "andi.w",  { "#$001F", "d0" } },
		{ "0c00 0008",                          "cmpi.b",  { "#$08", "d0" } },
		{ "6516",                               "bcs.s",   { "_hoverDescend" } },
		{ "0c00 0010",                          "cmpi.b",  { "#$10", "d0" } },
		{ "6508",                               "bcs.s",   { "_hoverMirror1" } },
		{ "0c00 0018",                          "cmpi.b",  { "#$18", "d0" } },
		{ "651c",                               "bcs.s",   { "_hoverAscend" } },
		{ "6016",                               "bra.s",   { "_hoverMirror2" } },
		{ "0200 0007",                          "andi.b",  { "#$07", "d0" } },
		{ "0a00 0007",                          "eori.b",  { "#$07", "d0" } },
		{ "{hover_speed:q=5079} 00ff 0588",     "addq.w",  { "#{hover_speed}", "(gVDPSprFriday_Y).l" } },
		{ "103b 00a8",                          "move.b",  { "FridaySwayTable(pc,d0.w)", "d0" } },
		{ "4400",                               "neg.b",   { "d0" } },
		{ "6012",                               "bra.s",   { "_hoverSetX" } },
		{ "0a00 000f",                          "eori.b",  { "#$0F", "d0" } },
		{ "0200 0007",                          "andi.b",  { "#$07", "d0" } },
		{ "{hover_speed:q=5179} 00ff 0588",     "subq.w",  { "#{hover_speed}", "(gVDPSprFriday_Y).l" } },
		{ "103b 0092",                          "move.b",  { "FridaySwayTable(pc,d0.w)", "d0" } },
		{ "4880",                               "ext.w",   { "d0" } },
		{ "0640 {hover_x:w}",                   "addi.w",  { "#{hover_x}", "d0" } },
		{ "33c0 00ff 058e",                     "move.w",  { "d0", "(gVDPSprFriday_X).l" } },
		{ "6064",                               "bra.s",   { "_flapWings" } },
		{ "13f9 00ff 114d 00ff 114b",           "move.b",  { "(g_FridayAnimation2).l", "(g_FridayAnimation1).l" } },
		{ "6000 feee",                          "bra.w",   { "_done" } },
		{ "13f9 00ff 114d 00ff 114b",           "move.b",  { "(g_FridayAnimation2).l", "(g_FridayAnimation1).l" } },
		{ "5239 00ff 114c",                     "addq.b",  { "#1", "(g_FridayAnimFramecount).l" } },
		{ "41f9 00ff 0588",                     "lea",     { "(gVDPSprFriday_Y).l", "a0" } },
		{ "0839 0000 00ff 114c",                "btst",    { "#0", "(g_FridayAnimFramecount).l" } },
		{ "6708",                               "beq.s",   { "_shakeBack" } },
		{ "{shake:q=5050}",                     "addq.w",  { "#{shake}", "(a0)" } },
		{ "{shake:q=5068} 0006",                "addq.w",  { "#{shake}", "6(a0)" } },
		{ "602e",                               "bra.s",   { "_flapWings" } },
		{ "{shake:q=5150}",                     "subq.w",  { "#{shake}", "(a0)" } },
		{ "{shake:q=5168} 0006",                "subq.w",  { "#{shake}", "6(a0)" } },
		{ "6026",                               "bra.s",   { "_flapWings" } },
		{ "41f9 00ff 0588",                     "lea",     { "(gVDPSprFriday_Y).l", "a0" } },
		{ "30fc {perch_y:w}",                   "move.w",  { "#{perch_y}", "(a0)+" } },
		{ "30fc {size:w}",                      "move.w",  { "#{size}", "(a0)+" } },
		{ "30fc {tile:w}",                      "move.w",  { "#{tile}", "(a0)+" } },
		{ "30fc {perch_x:w}",                   "move.w",  { "#{perch_x}", "(a0)+" } },
		{ "13f9 00ff 114d 00ff 114b",           "move.b",  { "(g_FridayAnimation2).l", "(g_FridayAnimation1).l" } },
		{ "5239 00ff 114c",                     "addq.b",  { "#1", "(g_FridayAnimFramecount).l" } },
		{ "1639 00ff 114c",                     "move.b",  { "(g_FridayAnimFramecount).l", "d3" } },
		{ "0243 000c",                          "andi.w",  { "#$000C", "d3" } },
		{ "6100 00e4",                          "bsr.w",   { "LoadFridayFrame" } },
		{ "6000 fe86",                          "bra.w",   { "_done" } },
		{ "0c00 0031",                          "cmpi.b",  { "#$31", "d0" } },
		{ "6200 0016",                          "bhi.w",   { "_flyDownStep" } },
		{ "4239 00ff 114c",                     "clr.b",   { "(g_FridayAnimFramecount).l" } },
		{ "13fc 0032 00ff 114b",                "move.b",  { "#$32", "(g_FridayAnimation1).l" } },
		{ "4239 00ff 114d",                     "clr.b",   { "(g_FridayAnimation2).l" } },
		{ "{fly_down_speed:q=5079} 00ff 0588",  "addq.w",  { "#{fly_down_speed}", "(gVDPSprFriday_Y).l" } },
		{ "6100 fea0",                          "bsr.w",   { "CalcFridaySway" } },
		{ "4400",                               "neg.b",   { "d0" } },
		{ "6100 feba",                          "bsr.w",   { "ApplyFridaySwayX" } },
		{ "4a39 00ff 114b",                     "tst.b",   { "(g_FridayAnimation1).l" } },
		{ "660a",                               "bne.s",   { "_flyDownFlap" } },
		{ "4279 00ff 0588",                     "clr.w",   { "(gVDPSprFriday_Y).l" } },
		{ "6000 fe48",                          "bra.w",   { "_done" } },
		{ "60ae",                               "bra.s",   { "_flapWings" } },
		{ "0c00 0041",                          "cmpi.b",  { "#$41", "d0" } },
		{ "6200 0010",                          "bhi.w",   { "_spellStep" } },
		{ "4239 00ff 114c",                     "clr.b",   { "(g_FridayAnimFramecount).l" } },
		{ "13fc 0042 00ff 114b",                "move.b",  { "#$42", "(g_FridayAnimation1).l" } },
		{ "1039 00ff 114c",                     "move.b",  { "(g_FridayAnimFramecount).l", "d0" } },
		{ "5239 00ff 114c",                     "addq.b",  { "#1", "(g_FridayAnimFramecount).l" } },
		{ "343c {spell_tiles:w}",               "move.w",  { "#{spell_tiles}", "d2" } },
		{ "4a00",                               "tst.b",   { "d0" } },
		{ "6604",                               "bne.s",   { "_spellMid" } },
		{ "4243",                               "clr.w",   { "d3" } },
		{ "606a",                               "bra.s",   { "_spellFrame" } },
		{ "0c00 {spell_second_at:b}",           "cmpi.b",  { "#{spell_second_at}", "d0" } },
		{ "6606",                               "bne.s",   { "_spellChk" } },
		{ "363c {spell_second_frame:w}",        "move.w",  { "#{spell_second_frame}", "d3" } },
		{ "605e",                               "bra.s",   { "_spellFrame" } },
		{ "0c00 {spell_third_at:b}",            "cmpi.b",  { "#{spell_third_at}", "d0" } },
		{ "6500 fe04",                          "bcs.w",   { "_done" } },
		{ "660a",                               "bne.s",   { "_spellFlash" } },
		{ "4e40",                               "trap",    { "#$00" } },
		{ "{spell_sound:w}",                    "dc.w",    { "{spell_sound}" } },
		{ "363c {spell_third_frame:w}",         "move.w",  { "#{spell_third_frame}", "d3" } },
		{ "604a",                               "bra.s",   { "_spellFrame" } },
		{ "0c00 {spell_end:b}",                 "cmpi.b",  { "#{spell_end}", "d0" } },
		{ "6430",                               "bcc.s",   { "_spellEnd" } },
		{ "4241",                               "clr.w",   { "d1" } },
		{ "0800 0000",                          "btst",    { "#0", "d0" } },
		{ "6604",                               "bne.s",   { "_flashWrite" } },
		{ "323c {flash_colour:w}",              "move.w",  { "#{flash_colour}", "d1" } },
		{ "23fc {flash_0:l} 00c0 0004",         "move.l",  { "#{flash_0}", "(VDP_CTRL_REG).l" } },
		{ "33c1 00c0 0000",                     "move.w",  { "d1", "(VDP_DATA_REG).l" } },
		{ "23fc {flash_1:l} 00c0 0004",         "move.l",  { "#{flash_1}", "(VDP_CTRL_REG).l" } },
		{ "33c1 00c0 0000",                     "move.w",  { "d1", "(VDP_DATA_REG).l" } },
		{ "6000 fdc2",                          "bra.w",   { "_done" } },
		{ "13fc 0021 00ff 114b",                "move.b",  { "#FRIDAY_PERCH", "(g_FridayAnimation1).l" } },
		{ "13fc 0021 00ff 114d",                "move.b",  { "#FRIDAY_PERCH", "(g_FridayAnimation2).l" } },
		{ "6000 fdae",                          "bra.w",   { "_done" } },
		{ "6108",                               "bsr.s",   { "LoadFridayTiles" } },
		{ "6000 fda8",                          "bra.w",   { "_done" } },
	}, { { "spell_sound", "SND_" } } };
	return shape;
}

// LoadFridayFrame (code/misc/fridayanimation.asm)
const CodeShape::Shape& FrameShape()
{
	static const CodeShape::Shape shape{ "LoadFridayFrame", "code/misc/fridayanimation.asm", L::FRAME_CODE, {
		{ "343c {frame_tiles:w}",               "move.w",  { "#{frame_tiles}", "d2" } },
	}, {  } };
	return shape;
}

// LoadFridayTiles (code/misc/fridayanimation.asm)
const CodeShape::Shape& TilesShape()
{
	static const CodeShape::Shape shape{ "LoadFridayTiles", "code/misc/fridayanimation.asm", L::TILES_CODE, {
		{ "203c {graphic:l}",                   "move.l",  { "#{graphic}", "d0" } },
		{ "323c {vram:w}",                      "move.w",  { "#{vram}", "d1" } },
		{ "6100 0e40",                          "bsr.w",   { "LoadSpriteTilesQueued" } },
		{ "6000 ????",                          "bra.w",   { "EnableDMAQueueProcessing" } },
		{ "43fa {path_1:w}",                   "lea",     { "FridayAnimation1(pc)", "a1" } },
		{ "123c 0051",                          "move.b",  { "#$51", "d1" } },
		{ "6000 008e",                          "bra.w",   { "_pathInit" } },
		{ "43fa {path_2:w}",                   "lea",     { "FridayAnimation2(pc)", "a1" } },
		{ "123c 0053",                          "move.b",  { "#$53", "d1" } },
		{ "6000 0082",                          "bra.w",   { "_pathInit" } },
		{ "43fa {path_3:w}",                   "lea",     { "FridayAnimation3(pc)", "a1" } },
		{ "123c 0055",                          "move.b",  { "#$55", "d1" } },
		{ "6076",                               "bra.s",   { "_pathInit" } },
		{ "43fa {path_4:w}",                   "lea",     { "FridayAnimation4(pc)", "a1" } },
		{ "123c 0057",                          "move.b",  { "#$57", "d1" } },
		{ "606c",                               "bra.s",   { "_pathInit" } },
		{ "43fa {path_5:w}",                   "lea",     { "FridayAnimation5(pc)", "a1" } },
		{ "123c 0059",                          "move.b",  { "#$59", "d1" } },
		{ "6062",                               "bra.s",   { "_pathInit" } },
		{ "43fa {path_6:w}",                   "lea",     { "FridayAnimation6(pc)", "a1" } },
		{ "123c 005b",                          "move.b",  { "#$5B", "d1" } },
		{ "6058",                               "bra.s",   { "_pathInit" } },
		{ "43fa {path_7:w}",                   "lea",     { "FridayAnimation7(pc)", "a1" } },
		{ "123c 005d",                          "move.b",  { "#$5D", "d1" } },
		{ "604e",                               "bra.s",   { "_pathInit" } },
		{ "43fa {path_8:w}",                   "lea",     { "FridayAnimation8(pc)", "a1" } },
		{ "123c 005f",                          "move.b",  { "#$5F", "d1" } },
		{ "6044",                               "bra.s",   { "_pathInit" } },
		{ "43fa {path_9:w}",                   "lea",     { "FridayAnimation9(pc)", "a1" } },
		{ "123c 0061",                          "move.b",  { "#$61", "d1" } },
		{ "603a",                               "bra.s",   { "_pathInit" } },
		{ "43fa {path_10:w}",                   "lea",     { "FridayAnimation10(pc)", "a1" } },
		{ "123c 0063",                          "move.b",  { "#$63", "d1" } },
		{ "6030",                               "bra.s",   { "_pathInit" } },
		{ "43fa {path_11:w}",                   "lea",     { "FridayAnimation11(pc)", "a1" } },
		{ "123c 0065",                          "move.b",  { "#$65", "d1" } },
		{ "6026",                               "bra.s",   { "_pathInit" } },
		{ "43fa {path_12:w}",                   "lea",     { "FridayAnimation12(pc)", "a1" } },
		{ "123c 0067",                          "move.b",  { "#$67", "d1" } },
		{ "601c",                               "bra.s",   { "_pathInit" } },
		{ "43fa {path_13:w}",                   "lea",     { "FridayAnimation13(pc)", "a1" } },
		{ "123c 0069",                          "move.b",  { "#$69", "d1" } },
		{ "6012",                               "bra.s",   { "_pathInit" } },
		{ "43fa {path_14:w}",                   "lea",     { "FridayAnimation14(pc)", "a1" } },
		{ "123c 006b",                          "move.b",  { "#$6B", "d1" } },
		{ "6008",                               "bra.s",   { "_pathInit" } },
		{ "43fa {path_15:w}",                   "lea",     { "FridayAnimation15(pc)", "a1" } },
		{ "123c 006d",                          "move.b",  { "#$6D", "d1" } },
		{ "b001",                               "cmp.b",   { "d1", "d0" } },
		{ "622a",                               "bhi.s",   { "_pathRun" } },
		{ "4239 00ff 114c",                     "clr.b",   { "(g_FridayAnimFramecount).l" } },
		{ "5239 00ff 114b",                     "addq.b",  { "#1", "(g_FridayAnimation1).l" } },
		{ "41f9 00ff 0588",                     "lea",     { "(gVDPSprFriday_Y).l", "a0" } },
		{ "30d9",                               "move.w",  { "(a1)+", "(a0)+" } },
		{ "30fc {size:w}",                      "move.w",  { "#{size}", "(a0)+" } },
		{ "30fc {tile:w}",                      "move.w",  { "#{tile}", "(a0)+" } },
		{ "30d9",                               "move.w",  { "(a1)+", "(a0)+" } },
		{ "23c9 00ff 1880",                     "move.l",  { "a1", "(g_FridayAnimPtr).l" } },
		{ "4279 00ff 12e6",                     "clr.w",   { "(g_FridayPathSteps).l" } },
		{ "2279 00ff 1880",                     "movea.l", { "(g_FridayAnimPtr).l", "a1" } },
		{ "4a79 00ff 12e6",                     "tst.w",   { "(g_FridayPathSteps).l" } },
		{ "6618",                               "bne.s",   { "_pathStep" } },
		{ "3019",                               "move.w",  { "(a1)+", "d0" } },
		{ "6b7c",                               "bmi.s",   { "_pathEnd" } },
		{ "33c0 00ff 12e6",                     "move.w",  { "d0", "(g_FridayPathSteps).l" } },
		{ "5279 00ff 12e6",                     "addq.w",  { "#1", "(g_FridayPathSteps).l" } },
		{ "5849",                               "addq.w",  { "#4", "a1" } },
		{ "23c9 00ff 1880",                     "move.l",  { "a1", "(g_FridayAnimPtr).l" } },
		{ "612e",                               "bsr.s",   { "CalcFridayPathDeltas" } },
		{ "5379 00ff 12e6",                     "subq.w",  { "#1", "(g_FridayPathSteps).l" } },
		{ "3039 00ff 12e8",                     "move.w",  { "(g_FridayPathDX).l", "d0" } },
		{ "d179 00ff 058e",                     "add.w",   { "d0", "(gVDPSprFriday_X).l" } },
		{ "3039 00ff 12ea",                     "move.w",  { "(g_FridayPathDY).l", "d0" } },
		{ "d179 00ff 0588",                     "add.w",   { "d0", "(gVDPSprFriday_Y).l" } },
		{ "1039 00ff 114c",                     "move.b",  { "(g_FridayAnimFramecount).l", "d0" } },
		{ "{path_flap_step:q=5039} 00ff 114c",  "addq.b",  { "#{path_flap_step}", "(g_FridayAnimFramecount).l" } },
		{ "6000 fde0",                          "bra.w",   { "_flapWings" } },
	}, {  } };
	return shape;
}

// CalcFridayPathDeltas (code/misc/fridayanimation.asm)
const CodeShape::Shape& DeltasShape()
{
	static const CodeShape::Shape shape{ "CalcFridayPathDeltas", "code/misc/fridayanimation.asm", L::DELTAS_CODE, {
		{ "3039 00ff 12e6",                     "move.w",  { "(g_FridayPathSteps).l", "d0" } },
		{ "3429 fffc",                          "move.w",  { "-4(a1)", "d2" } },
		{ "3239 00ff 058e",                     "move.w",  { "(gVDPSprFriday_X).l", "d1" } },
		{ "9242",                               "sub.w",   { "d2", "d1" } },
		{ "48c1",                               "ext.l",   { "d1" } },
		{ "83c0",                               "divs.w",  { "d0", "d1" } },
		{ "4441",                               "neg.w",   { "d1" } },
		{ "33c1 00ff 12e8",                     "move.w",  { "d1", "(g_FridayPathDX).l" } },
		{ "3429 fffe",                          "move.w",  { "-2(a1)", "d2" } },
		{ "3239 00ff 0588",                     "move.w",  { "(gVDPSprFriday_Y).l", "d1" } },
		{ "9242",                               "sub.w",   { "d2", "d1" } },
		{ "48c1",                               "ext.l",   { "d1" } },
		{ "83c0",                               "divs.w",  { "d0", "d1" } },
		{ "4441",                               "neg.w",   { "d1" } },
		{ "33c1 00ff 12ea",                     "move.w",  { "d1", "(g_FridayPathDY).l" } },
		{ "4e75",                               "rts",     {  } },
		{ "13f9 00ff 114d 00ff 114b",           "move.b",  { "(g_FridayAnimation2).l", "(g_FridayAnimation1).l" } },
		{ "6000 fd9a",                          "bra.w",   { "_flapWings" } },
	}, {  } };
	return shape;
}

// Where a value of friday.yaml is held: an operand of a shape
struct Site
{
	const CodeShape::Shape& (*shape)();
	const char* operand;
};

// A value of friday.yaml: section.key, each of its elements held by one or more operands (which
// must hold one value), and whether it may change (not the code's structure). The sway table and
// the code bytes after it are the table's (TABLE, PAST_END).
struct FridayField
{
	enum class Kind { OPERANDS, TABLE, PAST_END };
	const char* section;
	const char* key;
	std::vector<std::vector<Site>> elements;
	bool writable = true;
	Kind kind = Kind::OPERANDS;
};

// FridaySwayTable's bytes, and how many bytes from its start a sway index can reach: CalcFridaySway's
// index is the framecount byte >> 2 (0-$3F), eori'd with $0F from 8 up, so 0-$3F, of which the
// table holds the first 8 and the code after it (MovesShape's first lines) the rest
constexpr std::size_t SWAY_TABLE_SIZE = 8;
constexpr std::size_t SWAY_REACH = 0x40;
constexpr int64_t STEPS_MAX = 0x7FFF; // a negative steps word ends the path

const std::vector<FridayField>& FridayFields()
{
	using K = FridayField::Kind;
	static const std::vector<FridayField> fields = {
		{ "sprite", "size", { { { UpdateShape, "size" }, { MovesShape, "size" }, { TilesShape, "size" } } } },
		{ "sprite", "tile", { { { UpdateShape, "tile" }, { MovesShape, "tile" }, { TilesShape, "tile" } } } },
		{ "sprite", "graphic", { { { TilesShape, "graphic" } } } },
		{ "sprite", "vram", { { { TilesShape, "vram" } } } },
		{ "sprite", "frame_tiles", { { { FrameShape, "frame_tiles" } } } },
		{ "fly_up", "y", { { { UpdateShape, "fly_up_y" } } } },
		{ "fly_up", "x", { { { UpdateShape, "fly_up_x" } } } },
		{ "fly_up", "speed", { { { UpdateShape, "fly_up_speed" } } } },
		{ "sway", "step", { { { SwayShape, "sway_step" } } } },
		{ "sway", "centre", { { { ApplySwayShape, "sway_centre" } } } },
		{ "sway", "end", { { { ApplySwayShape, "sway_end" } } } },
		{ "sway", "table", {}, true, K::TABLE },
		{ "sway", "past_end", {}, false, K::PAST_END },
		{ "hover", "speed", { { { MovesShape, "hover_speed" } } } },
		{ "hover", "x", { { { MovesShape, "hover_x" } } } },
		{ "shake", "step", { { { MovesShape, "shake" } } } },
		{ "perch", "y", { { { MovesShape, "perch_y" } } } },
		{ "perch", "x", { { { MovesShape, "perch_x" } } } },
		{ "fly_down", "speed", { { { MovesShape, "fly_down_speed" } } } },
		{ "spell", "tiles", { { { MovesShape, "spell_tiles" } } } },
		{ "spell", "second_at", { { { MovesShape, "spell_second_at" } } } },
		{ "spell", "second_frame", { { { MovesShape, "spell_second_frame" } } } },
		{ "spell", "third_at", { { { MovesShape, "spell_third_at" } } } },
		{ "spell", "third_frame", { { { MovesShape, "spell_third_frame" } } } },
		{ "spell", "sound", { { { MovesShape, "spell_sound" } } } },
		{ "spell", "end", { { { MovesShape, "spell_end" } } } },
		{ "spell", "flash_colour", { { { MovesShape, "flash_colour" } } } },
		{ "spell", "flash_cram", { { { MovesShape, "flash_0" } }, { { MovesShape, "flash_1" } } } },
		{ "path", "flap_step", { { { TilesShape, "path_flap_step" } } } },
	};
	return fields;
}

const std::vector<const CodeShape::Shape*>& FridayShapes()
{
	static const std::vector<const CodeShape::Shape*> shapes = {
		&UpdateShape(), &SwayShape(), &ApplySwayShape(), &MovesShape(), &FrameShape(), &TilesShape(), &DeltasShape() };
	return shapes;
}

using ShapeValues = std::map<std::string, CodeShape::Values>; // By the shape's address label

// The code bytes a sway index past the table reads: MovesShape's first bytes, which must be the
// shape's own (no operand, no byte that differs by release)
const std::vector<int64_t>& PastEnd()
{
	static const std::vector<int64_t> bytes = []
	{
		std::vector<int64_t> out;
		for (const auto& line : MovesShape().lines)
		{
			for (const auto& token : CodeShape::Detail::Tokens(line.rom))
			{
				for (const int byte : token.bytes)
				{
					if (out.size() < SWAY_REACH - SWAY_TABLE_SIZE)
					{
						if (!token.name.empty() || byte < 0)
						{
							throw std::logic_error("Friday's sway reaches an operand of its code");
						}
						out.push_back(static_cast<int8_t>(byte));
					}
				}
				if (!token.name.empty() && out.size() < SWAY_REACH - SWAY_TABLE_SIZE)
				{
					throw std::logic_error("Friday's sway reaches an operand of its code");
				}
			}
		}
		return out;
	}();
	return bytes;
}

// The byte offset of an operand in its shape
std::size_t OperandAt(const CodeShape::Shape& shape, const std::string& name)
{
	std::size_t at = 0;
	for (const auto& line : shape.lines)
	{
		for (const auto& token : CodeShape::Detail::Tokens(line.rom))
		{
			if (token.name == name)
			{
				return at;
			}
			at += token.name.empty() ? token.bytes.size() : CodeShape::Detail::FieldSize(token.kind);
		}
	}
	throw std::logic_error("Friday's code has no operand " + name);
}

std::string HexText(int64_t value)
{
	return StrPrintf("0x%llX", static_cast<unsigned long long>(value));
}

// The rules' values from the shapes' operands and the table's bytes. Throws, naming the value,
// if two operands of one value differ.
SpriteData::FridayRules RulesFromValues(const ShapeValues& values, const std::vector<int64_t>& table)
{
	SpriteData::FridayRules rules;
	for (const auto& field : FridayFields())
	{
		SpriteData::FridayRules::Value v{ field.section, field.key, {}, field.writable };
		switch (field.kind)
		{
		case FridayField::Kind::TABLE:
			v.values = table;
			v.list = true;
			v.signed_bytes = true;
			break;
		case FridayField::Kind::PAST_END:
			v.values = PastEnd();
			v.list = true;
			v.signed_bytes = true;
			break;
		case FridayField::Kind::OPERANDS:
			v.list = field.elements.size() > 1;
			for (const auto& sites : field.elements)
			{
				std::optional<int64_t> value;
				for (const auto& site : sites)
				{
					const int64_t here = values.at(site.shape().address).at(site.operand);
					if (value && *value != here)
					{
						throw std::runtime_error(std::string(field.section) + '.' + field.key + " differs where the code uses it (" +
							HexText(*value) + ", " + HexText(here) + "): Friday's code isn't the code this library knows");
					}
					value = here;
				}
				v.values.push_back(*value);
			}
			break;
		}
		rules.values.push_back(v);
	}
	return rules;
}

// The shapes' operands as the rules give them, over base (the operands as read: the ROM's lea
// displacements, which no value holds)
ShapeValues ValuesFromRules(const SpriteData::FridayRules& rules, ShapeValues base)
{
	for (const auto& field : FridayFields())
	{
		const auto* v = rules.Find(field.section, field.key);
		for (std::size_t i = 0; v && field.kind == FridayField::Kind::OPERANDS && i < field.elements.size() && i < v->size(); ++i)
		{
			for (const auto& site : field.elements[i])
			{
				base[site.shape().address][site.operand] = (*v)[i];
			}
		}
	}
	return base;
}

// What an operand of this kind can hold
bool Holds(char kind, int64_t value)
{
	switch (kind)
	{
	case 'b': return value >= 0 && value <= 0xFF;
	case 'w': return value >= 0 && value <= 0xFFFF;
	case 'l': return value >= 0 && value <= 0xFFFFFFFFLL;
	case 'q': return value >= 1 && value <= 8;
	default: return false;
	}
}

// A dc.b operand's value: -$03, $FD, -3, 253
std::optional<int64_t> ByteValue(std::string text)
{
	text.erase(std::remove_if(text.begin(), text.end(), [](unsigned char c) { return std::isspace(c); }), text.end());
	bool negative = false;
	if (!text.empty() && text.front() == '-')
	{
		negative = true;
		text.erase(0, 1);
	}
	if (text.empty())
	{
		return std::nullopt;
	}
	int base = 10;
	if (text.front() == '$')
	{
		base = 16;
		text.erase(0, 1);
	}
	if (text.empty() || text.find_first_not_of(base == 16 ? "0123456789abcdefABCDEF" : "0123456789") != std::string::npos)
	{
		return std::nullopt;
	}
	const int64_t value = std::stoll(text, nullptr, base) * (negative ? -1 : 1);
	if (value < -0x80 || value > 0xFF)
	{
		return std::nullopt;
	}
	return static_cast<int8_t>(static_cast<uint8_t>(value & 0xFF));
}

// The line of the code file that is FridaySwayTable's ("FridaySwayTable:<tab>dc.b ..."): its index,
// and where its operands start
std::pair<std::size_t, std::size_t> FindSwayTableLine(const std::vector<std::string>& lines)
{
	const std::string label = "FridaySwayTable:";
	std::optional<std::pair<std::size_t, std::size_t>> found;
	for (std::size_t i = 0; i < lines.size(); ++i)
	{
		if (lines[i].compare(0, label.size(), label) != 0)
		{
			continue;
		}
		const std::size_t mnemonic = lines[i].find_first_not_of(" \t", label.size());
		if (found || mnemonic == std::string::npos || (lines[i].compare(mnemonic, 5, "dc.b ") != 0 && lines[i].compare(mnemonic, 5, "dc.b\t") != 0))
		{
			throw std::runtime_error("FridaySwayTable (" + std::string(MovesShape().file) + ") isn't the table this library knows");
		}
		found = std::make_pair(i, mnemonic + 4);
	}
	if (!found)
	{
		throw std::runtime_error("FridaySwayTable (" + std::string(MovesShape().file) + ") isn't there");
	}
	return *found;
}

std::vector<int64_t> ReadSwayTableAsm(const std::vector<std::string>& lines)
{
	const auto [index, from] = FindSwayTableLine(lines);
	std::string text = lines[index].substr(from);
	text = text.substr(0, text.find(';'));
	std::vector<int64_t> table;
	std::size_t pos = 0;
	while (pos <= text.size())
	{
		const std::size_t end = std::min(text.find(',', pos), text.size());
		const auto value = ByteValue(text.substr(pos, end - pos));
		if (!value)
		{
			throw std::runtime_error("FridaySwayTable (" + std::string(MovesShape().file) + ") isn't the table this library knows");
		}
		table.push_back(*value);
		pos = end + 1;
	}
	if (table.size() != SWAY_TABLE_SIZE)
	{
		throw std::runtime_error("FridaySwayTable (" + std::string(MovesShape().file) + StrPrintf(") doesn't hold %d bytes",
			static_cast<int>(SWAY_TABLE_SIZE)));
	}
	return table;
}

// Rewrites the table's line with values (as the disassembly writes them: -$03), its comment kept
bool WriteSwayTableAsm(std::vector<std::string>& lines, const std::vector<int64_t>& values)
{
	if (ReadSwayTableAsm(lines) == values)
	{
		return false;
	}
	const auto [index, from] = FindSwayTableLine(lines);
	std::string& line = lines[index];
	const std::size_t start = line.find_first_not_of(" \t", from);
	const std::size_t comment = line.find(';', start);
	std::string text;
	for (const int64_t v : values)
	{
		text += (text.empty() ? "" : ",") + (v < 0 ? StrPrintf("-$%02X", static_cast<int>(-v)) : StrPrintf("$%02X", static_cast<int>(v)));
	}
	std::string tail;
	if (comment != std::string::npos)
	{
		tail = "\t" + line.substr(comment);
	}
	else if (!line.empty() && line.back() == '\r')
	{
		tail = "\r";
	}
	line = line.substr(0, start) + text + tail;
	return true;
}

// The ROM's: the shapes' operands, the table's address and bytes
struct RomFriday
{
	ShapeValues values;
	uint32_t table = 0;
	std::vector<int64_t> table_bytes;
};

RomFriday ReadRomFriday(const Rom& rom)
{
	RomFriday r;
	for (const auto* shape : FridayShapes())
	{
		r.values[shape->address] = CodeShape::ReadRom(rom, *shape);
	}
	if (!rom.section_exists(L::SWAY_TABLE_SECTION))
	{
		throw std::runtime_error("this library has no address for FridaySwayTable");
	}
	const auto table = rom.get_section(L::SWAY_TABLE_SECTION);
	if (table.size() != SWAY_TABLE_SIZE || table.end != CodeShape::Detail::Address(rom, MovesShape()))
	{
		throw std::runtime_error("FridaySwayTable isn't where this library knows it");
	}
	r.table = table.begin;
	for (std::size_t i = 0; i < SWAY_TABLE_SIZE; ++i)
	{
		r.table_bytes.push_back(static_cast<int8_t>(rom.read<uint8_t>(table.begin + static_cast<uint32_t>(i))));
	}
	// The code after it, as a sway index past it reads it, is the shape's (ReadRom checked it).
	// The paths' lea displacements (path_1...) are the paths' own (the animation tables'
	// SpriteData::GetFridayAnimation, which a write lays out anew).
	return r;
}

} // namespace

const std::vector<int64_t>* SpriteData::FridayRules::Find(const std::string& section, const std::string& key) const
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

std::optional<SpriteData::FridayRules> SpriteData::GetFridayRules() const
{
	if (!m_friday_rules)
	{
		return std::nullopt;
	}
	FridayRules rules = *m_friday_rules;
	for (std::size_t i = 0; i < GetFridayAnimationCount(); ++i)
	{
		const auto table = GetFridayAnimationPath(i);
		FridayRules::Path path{ table.start_y, table.start_x, {} };
		for (const auto& w : table.waypoints)
		{
			path.moves.push_back({ static_cast<uint16_t>(w.frames - 1), w.x, w.y });
		}
		rules.paths.push_back(path);
	}
	return rules;
}

const std::string& SpriteData::GetFridayRulesError() const
{
	return m_friday_rules_error;
}

std::optional<std::string> SpriteData::CheckFridayRules(const std::optional<FridayRules>& rules) const
{
	if (!m_friday_rules_orig)
	{
		return rules ? std::optional<std::string>("There is no Friday code to write rules into.") : std::nullopt;
	}
	if (!rules)
	{
		return std::string("Friday's code always holds its values: they can't be removed.");
	}
	const auto& orig = *m_friday_rules_orig;
	if (rules->values.size() != orig.values.size())
	{
		return std::string("Friday's rules must hold every value, once.");
	}
	for (std::size_t i = 0; i < orig.values.size(); ++i)
	{
		const auto& want = orig.values[i];
		const auto& have = rules->values[i];
		const std::string name = want.section + '.' + want.key;
		if (have.section != want.section || have.key != want.key || have.values.size() != want.values.size() ||
			have.list != want.list || have.signed_bytes != want.signed_bytes)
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
		const auto& field = FridayFields()[i];
		for (std::size_t k = 0; k < have.values.size(); ++k)
		{
			if (field.kind != FridayField::Kind::OPERANDS)
			{
				if (have.values[k] < -0x80 || have.values[k] > 0x7F)
				{
					return name + " holds " + std::to_string(have.values[k]) + ": a signed byte is -128 to 127.";
				}
				continue;
			}
			const auto& site = field.elements[k].front();
			const char kind = CodeShape::Detail::Kinds(site.shape()).at(site.operand);
			if (!Holds(kind, have.values[k]))
			{
				return name + " holds " + HexText(have.values[k]) + ", which its operand can't" +
					(kind == 'q' ? " (it is a quick count, 1 to 8)." : ".");
			}
		}
	}
	if (rules->paths.size() != NUM_FRIDAY_ANIMATIONS)
	{
		return StrPrintf("Friday has %d paths: they can't be added or removed.", static_cast<int>(NUM_FRIDAY_ANIMATIONS));
	}
	for (std::size_t i = 0; i < rules->paths.size(); ++i)
	{
		for (std::size_t k = 0; k < rules->paths[i].moves.size(); ++k)
		{
			if (rules->paths[i].moves[k].steps > STEPS_MAX)
			{
				return StrPrintf("paths[%d] (PATH_%d) move %d has steps %s: at most 0x7FFF (a negative word ends the path).",
					static_cast<int>(i), static_cast<int>(i + 1), static_cast<int>(k), HexText(rules->paths[i].moves[k].steps).c_str());
			}
		}
	}
	return std::nullopt;
}

bool SpriteData::SetFridayRules(const std::optional<FridayRules>& rules)
{
	if (CheckFridayRules(rules))
	{
		return false;
	}
	if (!rules)
	{
		return true; // (no Friday code: nullopt, as it was)
	}
	FridayRules values = *rules;
	values.paths.clear();
	m_friday_rules = values;
	// The paths are the animation tables': each one that changes is written anew (an unchanged
	// table keeps its bytes as read, past its end word included)
	const auto current = GetFridayRules();
	for (std::size_t i = 0; i < rules->paths.size(); ++i)
	{
		if (current->paths[i] == rules->paths[i])
		{
			continue;
		}
		FridayAnimation table;
		table.start_y = rules->paths[i].y;
		table.start_x = rules->paths[i].x;
		for (const auto& m : rules->paths[i].moves)
		{
			table.waypoints.push_back({ m.x, m.y, static_cast<uint16_t>(m.steps + 1) });
		}
		SetFridayAnimationPath(i, table);
	}
	return true;
}

std::string SpriteData::GetFridayRulesYaml() const
{
	YAML::Emitter out;
	out << YAML::BeginMap;
	if (const auto rules = GetFridayRules())
	{
		std::string section;
		for (const auto& v : rules->values)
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
			out << YAML::Key << v.key << YAML::Value << (v.signed_bytes ? YAML::Dec : YAML::Hex);
			if (!v.list)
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
		out << YAML::Key << "paths" << YAML::Value << YAML::BeginSeq;
		for (const auto& path : rules->paths)
		{
			out << YAML::BeginMap; // (screen positions and step counts: decimal)
			out << YAML::Key << "start" << YAML::Value << YAML::Flow << YAML::BeginMap << YAML::Key << "y" << YAML::Value << path.y
				<< YAML::Key << "x" << YAML::Value << path.x << YAML::EndMap;
			out << YAML::Key << "moves" << YAML::Value << YAML::BeginSeq;
			for (const auto& m : path.moves)
			{
				out << YAML::Flow << YAML::BeginMap << YAML::Key << "steps" << YAML::Value << m.steps << YAML::Key << "x" << YAML::Value
					<< m.x << YAML::Key << "y" << YAML::Value << m.y << YAML::EndMap;
			}
			out << YAML::EndSeq << YAML::EndMap;
		}
		out << YAML::EndSeq;
	}
	out << YAML::EndMap;
	return std::string(out.c_str()) + "\n";
}

bool SpriteData::ApplyFridayRulesYaml(const std::string& yaml, std::string* error)
{
	const auto fail = [&](const std::string& reason)
	{
		if (error)
		{
			*error = reason;
		}
		Debug("Friday rules not applied: " + reason);
		return false;
	};
	std::optional<FridayRules> rules;
	try
	{
		const YAML::Node root = YAML::Load(yaml);
		if (!root.IsNull() && !root.IsMap())
		{
			return fail("Friday's rules must be a map.");
		}
		if (root.size() > 0)
		{
			const auto current = GetFridayRules();
			if (!current)
			{
				return fail("There is no Friday code to write rules into.");
			}
			// Every section and key the code has, once, the paths, and nothing else
			std::map<std::string, std::set<std::string>> keys;
			for (const auto& v : current->values)
			{
				keys[v.section].insert(v.key);
			}
			std::set<std::string> sections;
			for (const auto& entry : root)
			{
				const auto section = entry.first.as<std::string>();
				if (section != "paths" && keys.count(section) == 0)
				{
					return fail("Friday's rules have an unknown section '" + section + "'.");
				}
				if (!sections.insert(section).second)
				{
					return fail("Friday's rules have '" + section + "' twice.");
				}
				if (section == "paths")
				{
					continue;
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
					return fail("Friday's rules lack '" + section + "'.");
				}
			}
			if (sections.count("paths") == 0)
			{
				return fail("Friday's rules lack 'paths'.");
			}
			const auto number = [](const YAML::Node& n, const std::string& name)
			{
				long long value = 0;
				if (!n.IsScalar() || !YAML::convert<long long>::decode(n, value))
				{
					throw std::runtime_error(name + " must hold numbers.");
				}
				return static_cast<int64_t>(value);
			};
			FridayRules r = *current;
			for (auto& v : r.values)
			{
				const YAML::Node node = root[v.section][v.key];
				const std::string name = v.section + '.' + v.key;
				if (!v.list)
				{
					v.values.front() = number(node, name);
				}
				else
				{
					if (!node.IsSequence() || node.size() != v.values.size())
					{
						return fail(name + StrPrintf(" must be a list of %d numbers.", static_cast<int>(v.values.size())));
					}
					for (std::size_t i = 0; i < v.values.size(); ++i)
					{
						v.values[i] = number(node[i], name);
					}
				}
			}
			const YAML::Node paths = root["paths"];
			if (!paths.IsSequence())
			{
				return fail("paths must be a list.");
			}
			r.paths.clear();
			const auto word = [&](const YAML::Node& n, const std::string& name)
			{
				const int64_t value = number(n, name);
				if (value < 0 || value > 0xFFFF)
				{
					throw std::runtime_error(name + " holds " + std::to_string(value) + ": a word is 0 to 0xFFFF.");
				}
				return static_cast<uint16_t>(value);
			};
			const auto check_keys = [](const YAML::Node& n, const std::set<std::string>& want, const std::string& name)
			{
				if (!n.IsMap() || n.size() != want.size())
				{
					throw std::runtime_error(name + " must be a map of " + std::to_string(want.size()) + " keys.");
				}
				for (const auto& item : n)
				{
					if (want.count(item.first.as<std::string>()) == 0)
					{
						throw std::runtime_error(name + " has an unknown key '" + item.first.as<std::string>() + "'.");
					}
				}
			};
			for (std::size_t i = 0; i < paths.size(); ++i)
			{
				const std::string name = StrPrintf("paths[%d]", static_cast<int>(i));
				check_keys(paths[i], { "start", "moves" }, name);
				check_keys(paths[i]["start"], { "y", "x" }, name + ".start");
				FridayRules::Path path;
				path.y = word(paths[i]["start"]["y"], name + ".start.y");
				path.x = word(paths[i]["start"]["x"], name + ".start.x");
				const YAML::Node moves = paths[i]["moves"];
				if (!moves.IsSequence())
				{
					return fail(name + ".moves must be a list.");
				}
				for (std::size_t k = 0; k < moves.size(); ++k)
				{
					const std::string move = name + StrPrintf(".moves[%d]", static_cast<int>(k));
					check_keys(moves[k], { "steps", "x", "y" }, move);
					path.moves.push_back({ word(moves[k]["steps"], move + ".steps"), word(moves[k]["x"], move + ".x"),
						word(moves[k]["y"], move + ".y") });
				}
				r.paths.push_back(path);
			}
			rules = r;
		}
	}
	catch (const std::exception& e)
	{
		return fail(e.what());
	}
	if (const auto reason = CheckFridayRules(rules))
	{
		return fail(*reason);
	}
	SetFridayRules(rules);
	return true;
}

bool SpriteData::RomLoadFridayRules(const Rom& rom)
{
	// Code that differs from the stock routine (a modified ROM) simply has no rules: nothing here
	// fails the load. (The paths are the animation tables', read with the sprite data.)
	m_friday_rules.reset();
	m_friday_rules_error.clear();
	try
	{
		const auto r = ReadRomFriday(rom);
		m_friday_rules = RulesFromValues(r.values, r.table_bytes);
	}
	catch (const std::exception& e)
	{
		m_friday_rules.reset();
		m_friday_rules_error = e.what();
	}
	m_friday_rules_orig = m_friday_rules;
	return true;
}

bool SpriteData::RomPrepareInjectFridayRules(const Rom& rom)
{
	if (!m_friday_rules_orig || !m_friday_rules)
	{
		return !m_friday_rules;
	}
	if (CheckFridayRules(GetFridayRules()))
	{
		return false;
	}
	// Only what changes: each operand at its own address and the table's bytes (the paths are
	// the animation tables', which RomPrepareInjectSpriteData lays out)
	try
	{
		const auto r = ReadRomFriday(rom);
		const auto values = ValuesFromRules(*m_friday_rules, r.values);
		const auto orig = ValuesFromRules(*m_friday_rules_orig, r.values);
		for (const auto* shape : FridayShapes())
		{
			for (const auto& [address, bytes] : CodeShape::EncodeRomOperands(rom, *shape, values.at(shape->address), &orig.at(shape->address)))
			{
				m_pending_writes.push_back({ StrPrintf("%s@%06X", shape->address.c_str(), address), std::make_shared<ByteVector>(bytes) });
			}
		}
		const auto* table = m_friday_rules->Find("sway", "table");
		if (*table != *m_friday_rules_orig->Find("sway", "table"))
		{
			ByteVector bytes;
			for (const int64_t v : *table)
			{
				bytes.push_back(static_cast<uint8_t>(v & 0xFF));
			}
			m_pending_writes.push_back({ L::SWAY_TABLE_SECTION, std::make_shared<ByteVector>(bytes) });
		}
	}
	catch (const std::exception&)
	{
		return false;
	}
	return true;
}

bool SpriteData::AsmLoadFridayRules()
{
	m_friday_rules.reset();
	m_friday_rules_error.clear();
	try
	{
		ShapeValues values;
		const auto lines = AsmSource::ReadLines(GetBasePath() / MovesShape().file);
		for (const auto* shape : FridayShapes())
		{
			values[shape->address] = CodeShape::ReadAsm(lines, *shape, m_sprite_constants);
		}
		m_friday_rules = RulesFromValues(values, ReadSwayTableAsm(lines));
	}
	catch (const std::exception& e)
	{
		m_friday_rules.reset();
		m_friday_rules_error = e.what();
	}
	m_friday_rules_orig = m_friday_rules;
	return true;
}

bool SpriteData::AsmSaveFridayRules(const std::filesystem::path& dir)
{
	if (!m_friday_rules_orig || !m_friday_rules)
	{
		return !m_friday_rules;
	}
	if (CheckFridayRules(GetFridayRules()))
	{
		return false;
	}
	// Rewrites only the operands (and the table's line) whose values change, so unchanged code is
	// left exactly as it was (the paths are the animation tables', AsmSaveFridayAnimations')
	try
	{
		const auto values = ValuesFromRules(*m_friday_rules, {});
		const auto orig = ValuesFromRules(*m_friday_rules_orig, {});
		const auto* table = m_friday_rules->Find("sway", "table");
		const bool unchanged = values == orig && *table == *m_friday_rules_orig->Find("sway", "table");
		return CodeShape::PatchAsmFile(dir, GetBasePath(), MovesShape().file, unchanged, [&](std::vector<std::string>& lines)
			{
				bool changed = false;
				for (const auto* shape : FridayShapes())
				{
					auto all = CodeShape::ReadAsm(lines, *shape, m_sprite_constants);
					if (const auto found = values.find(shape->address); found != values.cend())
					{
						for (const auto& [name, value] : found->second)
						{
							all[name] = value;
						}
					}
					changed = CodeShape::WriteAsm(lines, *shape, all, m_sprite_constants) || changed;
				}
				return WriteSwayTableAsm(lines, *table) || changed;
			});
	}
	catch (const std::exception&)
	{
	}
	return false;
}

bool SpriteData::FridayRulesModified() const
{
	return m_friday_rules != m_friday_rules_orig;
}

} // namespace Landstalker
