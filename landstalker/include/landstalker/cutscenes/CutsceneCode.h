#ifndef _CUTSCENE_CODE_H_
#define _CUTSCENE_CODE_H_

#include <landstalker/cutscenes/Cutscenes.h>

#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

// The cutscene module's code (dialogueactionjumptable.asm, dialogueactions.asm (DA),
// dialogueactionshelpers.asm (DAH)) read as Cutscenes and written back.
//
// Reading follows each handler's control flow from its slot: the statement templates
// (tools/cutscene_templates.yaml) read the calls and stores, the entity struct's names the field
// writes, the branches become if / repeat / wait_until, a bsr or a tail bra to another handler or
// to one of the module's other routines a call or goto (those routines become helpers), and a
// value held in a data register across steps a let. A handler or helper no template reads is
// kept whole as Raw. The module's own primitives (LoadCutsceneDialogue, ShowCutsceneDialogueAndWait,
// SetRoomNumber, _restartBGM, _fadeSteps, SwapSpriteAppearance, ZakFlapWings, EndingSequence and
// the routines under them) are steps, not helpers: their code is checked against the templates'.
//
// Writing back changes values only: each value a reader gives remembers where the code holds it
// (Value::binding). A structural change (a step added, removed or of another kind, a branch's
// shape), a value the code can't hold, Lua or Raw from another source, or a new id is refused,
// naming the cutscene.
namespace Landstalker {
class Rom;
namespace Cutscenes {

struct RomInfo
{
    uint32_t dispatch = 0;       // ProcessDialogueScriptAction
    uint32_t table = 0;          // CustomScriptActionTable (the bra.w slots)
    uint32_t module_end = 0;     // The end of DAH
    std::vector<uint32_t> handlers; // Each slot's target
    // This release's addresses of the module's labels and of the routines outside it the module
    // calls (j_Sleep, j_HideSprite, AddGold...), by name: for the tests that run the code
    std::map<std::string, uint32_t> routines;
};

// Throws std::runtime_error if the module isn't where this release's code has it
CutsceneSet ReadRom(const Rom& rom, RomInfo* info = nullptr);

// The bytes to write: each changed value's bytes
std::vector<std::pair<uint32_t, std::vector<uint8_t>>> EncodeRom(const Rom& rom, const CutsceneSet& set);

struct AsmFiles
{
    std::string jumptable;       // dialogueactionjumptable.asm
    std::string actions;         // dialogueactions.asm (DA)
    std::string helpers;         // dialogueactionshelpers.asm (DAH)
};

using BuildOptions = std::map<std::string, int64_t>;

// The same as ReadRom gives for the ROM the text builds: names resolved with defines, code under
// "if NAME" read when options give NAME a value other than 0
CutsceneSet ReadAsm(const AsmFiles& files, const std::map<std::string, std::string>& defines, const BuildOptions& options);

// The files with each changed value written in place in its operand (a define's name where one
// with the operand's prefix has the value: FLAG_ ROOM_ SND_ ITM_ FRIDAY_; else hex, or decimal
// where the text was decimal); every other byte kept. Refuses what EncodeRom refuses.
AsmFiles WriteAsm(const AsmFiles& files, const CutsceneSet& set, const std::map<std::string, std::string>& defines,
    const BuildOptions& options);

// For tests and tools: the statement templates' text (asm), in table order
std::vector<std::string> GetTemplateNames();

// The baked value of one of code/include's names (the templates' symbol table)
std::optional<int64_t> Symbol(const std::string& name);

// The entity struct's field (code/include/structs/entity.inc's name) that starts at this offset,
// if one does: a byte past a field's start is that field's (the steps' writes, by the bytes they
// cover)
std::optional<std::string> EntityFieldAt(int64_t offset);

} // namespace Cutscenes
} // namespace Landstalker

#endif // _CUTSCENE_CODE_H_
