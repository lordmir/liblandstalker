#ifndef _SOUND_EVENT_YAML_H_
#define _SOUND_EVENT_YAML_H_

#include <string>
#include <vector>

#include <landstalker/main/MusicData.h>

namespace YAML {
class Emitter;
class Node;
}

namespace Landstalker {

// YAML (de)serialisation for a single music track pool entry or SFX pool entry - used by the
// editor's track/SFX "Export YAML.../Import YAML..." actions, and for engine asset archives. This
// is an interchange format, independent of MusicData's own ASM save/load. A file holds one entry;
// name it with MusicData::GetMusicTrackFileName()/GetSfxFileName().
//
// The event dict shapes (note/rest/sample/noise, cmd: <name> + fields) are deliberately close to
// the ones landstalker_tools_python/scripts/audio.py's decode_sequence/encode_sequence produce,
// though that script works at a whole sound-bank granularity (header + pointer table + every
// track's blocks in one file) while this works one track/SFX at a time - full interop with files
// it produces isn't expected, but the vocabulary should be easy to eyeball against either.

void EmitMusicTrackYaml(YAML::Emitter& out, const MusicData::MusicTrackEntry& entry);
// Throws std::runtime_error (with a field-path message) on any malformed input.
MusicData::MusicTrackEntry MusicTrackEntryFromYaml(const YAML::Node& root);

void EmitSfxEntryYaml(YAML::Emitter& out, const MusicData::SfxPoolEntry& entry);
MusicData::SfxPoolEntry SfxPoolEntryFromYaml(const YAML::Node& root);

// As above, but to and from YAML text rather than yaml-cpp's types, so callers needn't use yaml-cpp.
std::string MusicTrackToYamlText(const MusicData::MusicTrackEntry& entry);
MusicData::MusicTrackEntry MusicTrackEntryFromYamlText(const std::string& yaml);
std::string SfxEntryToYamlText(const MusicData::SfxPoolEntry& entry);
MusicData::SfxPoolEntry SfxPoolEntryFromYamlText(const std::string& yaml);

} // namespace Landstalker

#endif // _SOUND_EVENT_YAML_H_
