#ifndef _DIALOGUE_RULES_H_
#define _DIALOGUE_RULES_H_

// The interpreter's values (rules.yaml), GetFlagProgress's lists and the item articles, read from a
// ROM's code or a disassembly's text. Private to liblandstalker's dialogue sources.

#include "DialogueProgram.h"

#include <landstalker/dialogue/DialogueCode.h>

namespace Landstalker {
namespace Dialogue {
namespace Detail {

// The items GetItemArticle's nibble table holds (two per byte)
constexpr int ARTICLE_ITEMS = 0x40;

void ReadRulesRom(const Rom& rom, const std::map<std::string, std::pair<uint32_t, int>>& helpers, const Program& p, Rules& rules,
    std::map<std::string, Slot>& slots);
void ReadRulesAsm(const AsmContext& context, const AsmPaths& paths, Rules& rules);
// Rewrites the changed values in files (values only: throws for a change of the code's shape)
void WriteRulesAsm(std::map<std::string, std::string>& files, const AsmContext& context, const AsmPaths& paths, const Rules& orig,
    const Rules& now);

void ReadProgressRom(const Rom& rom, std::vector<Quest>& quests, std::map<std::string, Slot>& slots);
void ReadProgressAsm(const AsmContext& context, const std::string& path, Program& p, std::vector<Quest>& quests,
    std::map<std::string, Slot>& slots);

// By item; empty if the release has no articles. address: the table's
// GetItemFoundString's and GetItemUseString's offset tables (none without the routines): each from
// its lea's target to the next routine (GetItemFoundString's, SetFlagBit's)
std::vector<uint16_t> ReadArticleOffsetsRom(const Rom& rom, const std::map<std::string, std::pair<uint32_t, int>>& helpers, bool found,
    uint32_t* address);
std::vector<uint16_t> UnpackWords(const std::string& bytes, const std::string& where);
std::string PackWords(const std::vector<uint16_t>& words);
std::vector<uint8_t> ReadArticlesRom(const Rom& rom, const std::map<std::string, std::pair<uint32_t, int>>& helpers, uint32_t* address);
std::vector<uint8_t> PackArticles(const std::vector<uint8_t>& articles);
std::vector<uint8_t> UnpackArticles(const std::string& bytes);

} // namespace Detail
} // namespace Dialogue
} // namespace Landstalker

#endif // _DIALOGUE_RULES_H_
