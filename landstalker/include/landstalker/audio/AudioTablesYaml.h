#ifndef _AUDIO_TABLES_YAML_H_
#define _AUDIO_TABLES_YAML_H_

#include <string>
#include <vector>

#include <landstalker/main/AudioData.h>
#include <landstalker/main/MusicData.h>

namespace YAML {
class Emitter;
class Node;
}

namespace Landstalker {

// YAML (de)serialisation for the PCM sample directory and the music/SFX bank slot mappings.
//
// The sample table uses landstalker_tools_python's samples.yaml schema (audio.py --out-samples),
// so that file imports directly:
//
//   samples:
//   - id: 1            # 1-based position, informational
//     delay: 1         # raw playback-rate byte (AudioData::PcmSample::rate)
//     bank: 0x00
//     length: 2386
//     start_addr: 0x00
//
// plus optional `reserved`/`reserved2` fields (the table's unused +1/+3 bytes), emitted only when
// non-zero so vanilla exports stay schema-identical to the Python tool's output. Import replaces
// the whole table with the file's list.
void EmitPcmSampleTableYaml(YAML::Emitter& out, const std::vector<AudioData::PcmSample>& table);
std::vector<AudioData::PcmSample> PcmSampleTableFromYaml(const YAML::Node& root);

// The bank mapping is slot id -> the track/SFX it plays, by its fixed file name
// (MusicData::GetMusicTrackFileName / GetSfxFileName):
//
//   music_slots:
//     0x00: music00
//     0x01: music00   # several slots can play the same track
//   sfx_slots:
//     0x41: sfx01
//
// Import applies only the slots present (either section may be omitted) and resolves each name
// against the current pools - an unknown name is an error naming the slot. A track's or effect's
// display name is also accepted, for mapping files written before fixed file names existed. The
// file names are resolved against the mapping in force before the import, as when it was exported.
void EmitBankMappingYaml(YAML::Emitter& out, const MusicData& md);
void ApplyBankMappingFromYaml(const YAML::Node& root, const MusicData& md,
    std::vector<std::size_t>& music_slot_map, std::vector<std::size_t>& sfx_slot_map);

// As above, but to and from YAML text rather than yaml-cpp's types.
std::string PcmSampleTableToYamlText(const std::vector<AudioData::PcmSample>& table);
std::vector<AudioData::PcmSample> PcmSampleTableFromYamlText(const std::string& yaml);
std::string BankMappingToYamlText(const MusicData& md);
void ApplyBankMappingFromYamlText(const std::string& yaml, const MusicData& md,
    std::vector<std::size_t>& music_slot_map, std::vector<std::size_t>& sfx_slot_map);

} // namespace Landstalker

#endif // _AUDIO_TABLES_YAML_H_
