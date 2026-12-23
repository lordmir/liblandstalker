#ifndef _SCRIPT_SEGMENT_H_
#define _SCRIPT_SEGMENT_H_

#include <landstalker/script/ScriptTableEntry.h>

namespace Landstalker {

inline bool IsSegmentTerminator(const ScriptTableEntry& entry)
{
	return entry.GetEnd() || entry.GetType() == ScriptTableEntryType::PLAY_CUTSCENE;
}

} // namespace Landstalker

#endif // _SCRIPT_SEGMENT_H_
