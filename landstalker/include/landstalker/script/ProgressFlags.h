#ifndef _PROGRESS_FLAGS_H_
#define _PROGRESS_FLAGS_H_

#include <landstalker/script/ScriptFunction.h>
#include <landstalker/script/ScriptFunctionTable.h>

namespace Landstalker {

class ProgressFlags
{
public:
	// HandleProgressDependentDialogue merges eight bytes starting at g_GameFlagProgress1.
	static constexpr int QUEST_COUNT = 8;
	static constexpr int MAX_PROGRESS = 255;
	static constexpr int FLAG_COUNT = 2048;
	static constexpr uint16_t NONE = 0xFFFF;

	using Flags = std::map<uint8_t, std::vector<uint16_t>>;

	static Flags GetFlags(ScriptFunctionTable& table);
	static ScriptFunctionTable MakeAsm(const Flags& flags);

	static std::string ToYaml(ScriptFunctionTable& table);
	static ScriptFunctionTable FromYaml(const std::string& flags);
};

} // namespace Landstalker

#endif // _PROGRESS_FLAGS_H_
