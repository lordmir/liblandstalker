#ifndef _SOUND_EVENT_FORMAT_H_
#define _SOUND_EVENT_FORMAT_H_

#include <cstddef>

#include <landstalker/main/MusicData.h>

namespace Landstalker {

// The meaning of a MusicData::SoundEvent, per docs/sound_driver_format.md section 5 in
// landstalker_disasm. A command byte's meaning (and whether a channel understands it at all)
// depends on the channel's type, hence SoundEventChannelKind - see the format doc's per-channel
// command table.
enum class SoundEventChannelKind
{
    FM,
    DAC,
    PSG_TONE,
    PSG_NOISE
};

// The twelve semitone names, C first - a pitch byte is octave * 12 + semitone (see
// docs/sound_driver_format.md section 5.1). Shared by every place a pitch is shown or parsed.
extern const char* const MUSIC_NOTE_NAMES[12];

// The channel kind for one of MusicData's ten fixed music-track channel slots (FM1-5, DAC, PSG1-3,
// PSG noise, in that order) or a full-type (10-channel) SFX entry, which uses the same order.
SoundEventChannelKind MusicChannelKind(std::size_t channel_index);
// The channel kind for one of an overlay-type (3-channel) SFX entry's channels - FM4, FM5, FM6.
SoundEventChannelKind SfxOverlayChannelKind(std::size_t channel_index);

// The "shape" of an event - what parameters it has, independent of channel kind (channel kind
// only affects how those parameters are interpreted). Loop and end/jump each cover several
// F8h/FFh control-byte sub-ranges - see docs/sound_driver_format.md sections 5.3/5.4.
enum class SoundEventInsertKind
{
    Note,
    Rest,
    Instrument,       // FEh
    Volume,           // FDh
    KeyOff,           // FCh
    Vibrato,          // FBh
    Pan,              // FAh
    Transpose,        // F9h
    LoopSetMarkerA,   // F8h 00h-1Fh
    LoopSetMarkerB,   // F8h 20h-3Fh
    LoopPlayOnceA,    // F8h 40h-5Fh
    LoopPlayOnceB,    // F8h 60h-7Fh
    LoopMarker,       // F8h 80h-9Fh
    LoopJumpToMarkerB,// F8h A0h
    LoopJumpToMarkerA,// F8h A1h
    LoopBegin,        // F8h C0h-DFh
    LoopEnd,          // F8h E0h-FFh
    End,              // FFh 00 00
    Chain,            // FFh 00 LL
    JumpAddress,      // FFh lo hi (hi != 0)
};

// A sensible default event of this kind - e.g. Rest with no explicit duration, or "Begin Loop"
// repeating once (count 1).
MusicData::SoundEvent MakeDefaultSoundEvent(SoundEventInsertKind kind);

// Which kind an existing event is - the inverse of MakeDefaultSoundEvent.
SoundEventInsertKind ClassifySoundEvent(const MusicData::SoundEvent& event);

} // namespace Landstalker

#endif // _SOUND_EVENT_FORMAT_H_
