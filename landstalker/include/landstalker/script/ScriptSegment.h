#pragma once

#include <landstalker/script/ScriptTableEntry.h>

namespace Landstalker {

inline bool IsSegmentTerminator(const ScriptTableEntry& entry)
{
	return entry.GetEnd() || entry.GetType() == ScriptTableEntryType::PLAY_CUTSCENE;
}

} // namespace Landstalker
