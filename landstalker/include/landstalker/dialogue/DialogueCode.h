#ifndef _DIALOGUE_CODE_H_
#define _DIALOGUE_CODE_H_

#include <landstalker/dialogue/Dialogue.h>

#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace Landstalker {

class Rom;

// The dialogue scripts as a release's code holds them, read and written by shape.
//
// From a ROM: the tables are found by the code that reads them (PlayerTalk's lea
// CharacterScriptTable(pc), which CheckFlagAndDisplayMessage's code follows; PlayCutsceneScript's
// lea CutsceneScriptTable(pc), which RoomDialogueTable (GetDialogueForRoom's lea) follows;
// FindShopForRoom's lea ShopScript(pc); RunShopSpecialItemScript's lea ShopSpecialItemsScript(pc)),
// the blob by FindShopOrError's inline ScriptID 0 (the trap #1 word's address plus its offset) up to
// ProcessScriptWord, StringsBegin by DisplayTextFromScriptWord's addi.w, the progress lists by
// GetFlagProgress's code, the rules by their routines' code. Every word is relative to its site
// (a table's start, a special record's start, an inline block's start, the trap #1 word itself, a
// local table's start). The functions are walked from every table word, inline jump and branch,
// following fall-through; each instruction run is matched against the statements' idioms; the
// routines they call are found by their own code (DialogueHelpers.inc). The modules are the runs of
// functions the code holds one after another, in address order.
//
// From a disassembly: the same, from the files' text (the tables' ScriptID/ScriptJump lines, the
// functions' instructions, the routines' code with the build's REGION), by mnemonic and operand
// text. ReadAsm equals ReadRom for the same release.
namespace Dialogue {

// Reads the whole. Throws std::runtime_error, saying what and where, unless every table, routine
// and anchor is one this library knows. A function no idiom reads becomes Raw (its bytes up to the
// next function).
DialogueData ReadRom(const Rom& rom);

// The ROM's bytes that change to hold data: (address, bytes) runs, each a changed value's. Values
// only: throws std::runtime_error, naming the entry and saying why, for a structural change (a
// function, statement or table entry added, removed or of another kind; a blob or record of another
// length; a Raw or a jump to another function where the code can't reach), or a value the code
// can't hold (a ScriptID offset past a signed word, a moveq past a byte).
std::vector<std::pair<uint32_t, std::vector<uint8_t>>> EncodeRom(const Rom& rom, const DialogueData& data);

// A disassembly's files, as text, by their path under the disassembly
using AsmFiles = std::map<std::string, std::string>;
// The files ReadAsm reads and WriteAsm writes, by role (the build's: ScriptData's file names)
struct AsmPaths
{
    std::string script = "assets_packed/script/script.bin";   // binary (its bytes as a string)
    std::string char_table = "code/script/en/characters/script_charactertable.asm";
    std::string char_funcs = "code/script/en/characters/script_characters.asm";
    std::string cutscene_table = "code/script/en/cutscenes/script_cutscenetable.asm";
    std::string cutscene_funcs = "code/script/en/cutscenes/script_cutscenes.asm";
    std::string shop_table = "code/script/en/shops/shoptable.asm";
    std::string shop_funcs = "code/script/en/shops/script_shops.asm";
    std::string item_table = "code/script/en/shops/shoptable_specialitems.asm";
    std::string item_funcs = "code/script/en/shops/script_shopspecialitems.asm";
    std::string progress = "code/script/en/scriptflagcheck.asm";
    std::string interpreter = "code/scripthandling/scriptfuncs_interpreter.asm";
    std::string speaker = "code/scripthandling/scriptfuncs_speaker.asm";
    std::string church = "code/scripthandling/scriptfuncs_church.asm";
    std::string prompts = "code/text/textprompts.asm";
    std::string string_print = "code/text/stringprint.asm";
    std::string textbox = "code/text/textbox.asm";
    std::string shop_pricing = "code/scripthandling/shops/shoppricing.asm";
    std::string visual_fx = "code/scripthandling/script_visualfx.asm"; // SpellBook, CurePaletteEffect (Rules::spell_book, cure_palette)
    std::string articles;                                     // binary; FR and DE only (empty: none)
    std::string found_offsets;                                // binary words; FR and DE only
    std::string use_offsets;                                  // binary words; FR and DE only
    // Include files whose equates the code's text names (RAM addresses, the regions), read besides
    // the defines given
    std::vector<std::string> includes = { "code/include/ram.inc", "code/include/macros.inc" };

    // Every path above (the includes too; not empty ones)
    std::vector<std::string> All() const;
    // The release's paths from its entry point's text (landstalker_us.asm): the files its labelled
    // include/incbin lines name (Script, CharacterScriptTable, CharacterScriptFuncs, CutsceneScriptTable,
    // CutsceneScriptFuncs, ShopScript, ShopScriptFuncs, ShopSpecialItemsScript, ShopSpecialItemsFuncs,
    // ScriptProgressFlags, ItemArticles, ItemFoundStringOffsets, ItemUseStringOffsets); the shared files keep their defaults. Throws for a missing one.
    static AsmPaths FromMain(const std::string& main_asm);
};

// The build options of a disassembly entry point (REGION and the FIX_ flags): ItemUse's reader
using BuildOptions = std::map<std::string, int64_t>;

// Reads the files' text with the build's defines (constants: ITM_, SND_, FLAG...) and REGION (its
// "if" code). Throws as ReadRom does, naming the file's line.
DialogueData ReadAsm(const AsmFiles& files, const AsmPaths& paths, const std::map<std::string, std::string>& defines,
    const BuildOptions& options);

// The files holding data. Unchanged data: files, unchanged. Value changes are written in place in
// their operands (a define's name if the value has one with the operand's prefix, otherwise hex),
// every other byte of the text kept. A module whose functions changed in structure is written
// whole, from its statements' idioms (labels named after the functions); a table, record list or
// progress list of another size likewise; the blob and the articles as bytes. Rules hold values only:
// throws std::runtime_error for a value their code can't hold.
AsmFiles WriteAsm(const AsmFiles& files, const AsmPaths& paths, const DialogueData& data,
    const std::map<std::string, std::string>& defines, const BuildOptions& options);

// As WriteAsm, but every module, table and progress list written whole from the data (labels named
// after the functions; the instruction forms the files had kept: bsr.s/.w, moveq/move.w, jsr forms)
AsmFiles EmitAsm(const AsmFiles& files, const AsmPaths& paths, const DialogueData& data,
    const std::map<std::string, std::string>& defines, const BuildOptions& options);

// For tests and tools: the routines found by their code in a ROM (name -> address)
std::map<std::string, uint32_t> FindRoutines(const Rom& rom);

} // namespace Dialogue
} // namespace Landstalker

#endif // _DIALOGUE_CODE_H_
