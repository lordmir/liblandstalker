#include <landstalker/audio/SoundEventFormat.h>

namespace Landstalker {

const char* const MUSIC_NOTE_NAMES[12] = {
	"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
};

SoundEventChannelKind MusicChannelKind(std::size_t channel_index)
{
	if (channel_index <= 4) return SoundEventChannelKind::FM;
	if (channel_index == 5) return SoundEventChannelKind::DAC;
	if (channel_index <= 8) return SoundEventChannelKind::PSG_TONE;
	return SoundEventChannelKind::PSG_NOISE;
}

SoundEventChannelKind SfxOverlayChannelKind(std::size_t /*channel_index*/)
{
	return SoundEventChannelKind::FM; // overlay SFX channels are always FM4/FM5/FM6
}

MusicData::SoundEvent MakeDefaultSoundEvent(SoundEventInsertKind kind)
{
	using SoundEvent = MusicData::SoundEvent;
	SoundEvent ev;
	switch (kind)
	{
	case SoundEventInsertKind::Note:
		ev.is_command = false;
		ev.value = 0;
		return ev;
	case SoundEventInsertKind::Rest:
		ev.is_command = false;
		ev.value = 0x70;
		return ev;
	case SoundEventInsertKind::Instrument: ev.is_command = true; ev.value = 0xFE; ev.operand = { 0 }; return ev;
	case SoundEventInsertKind::Volume:     ev.is_command = true; ev.value = 0xFD; ev.operand = { 0 }; return ev;
	case SoundEventInsertKind::KeyOff:     ev.is_command = true; ev.value = 0xFC; ev.operand = { 0 }; return ev;
	case SoundEventInsertKind::Vibrato:    ev.is_command = true; ev.value = 0xFB; ev.operand = { 0 }; return ev;
	case SoundEventInsertKind::Pan:        ev.is_command = true; ev.value = 0xFA; ev.operand = { 0 }; return ev;
	case SoundEventInsertKind::Transpose:  ev.is_command = true; ev.value = 0xF9; ev.operand = { 0 }; return ev;
	case SoundEventInsertKind::LoopSetMarkerA:    ev.is_command = true; ev.value = 0xF8; ev.operand = { 0x00 }; return ev;
	case SoundEventInsertKind::LoopSetMarkerB:    ev.is_command = true; ev.value = 0xF8; ev.operand = { 0x20 }; return ev;
	case SoundEventInsertKind::LoopPlayOnceA:     ev.is_command = true; ev.value = 0xF8; ev.operand = { 0x40 }; return ev;
	case SoundEventInsertKind::LoopPlayOnceB:     ev.is_command = true; ev.value = 0xF8; ev.operand = { 0x60 }; return ev;
	case SoundEventInsertKind::LoopMarker:        ev.is_command = true; ev.value = 0xF8; ev.operand = { 0x80 }; return ev;
	case SoundEventInsertKind::LoopJumpToMarkerB: ev.is_command = true; ev.value = 0xF8; ev.operand = { 0xA0 }; return ev;
	case SoundEventInsertKind::LoopJumpToMarkerA: ev.is_command = true; ev.value = 0xF8; ev.operand = { 0xA1 }; return ev;
	case SoundEventInsertKind::LoopBegin:         ev.is_command = true; ev.value = 0xF8; ev.operand = { 0xC0 }; return ev;
	case SoundEventInsertKind::LoopEnd:           ev.is_command = true; ev.value = 0xF8; ev.operand = { 0xE0 }; return ev;
	case SoundEventInsertKind::End:         ev.is_command = true; ev.value = 0xFF; ev.operand = { 0x00, 0x00 }; return ev;
	case SoundEventInsertKind::Chain:       ev.is_command = true; ev.value = 0xFF; ev.operand = { 0x01, 0x00 }; return ev;
	case SoundEventInsertKind::JumpAddress: ev.is_command = true; ev.value = 0xFF; ev.operand = { 0x00, 0x01 }; return ev;
	}
	return ev;
}

SoundEventInsertKind ClassifySoundEvent(const MusicData::SoundEvent& event)
{
	if (!event.is_command)
	{
		return (event.value == 0x70) ? SoundEventInsertKind::Rest : SoundEventInsertKind::Note;
	}
	const uint8_t op = event.operand.empty() ? 0 : event.operand[0];
	switch (event.value)
	{
	case 0xFE: return SoundEventInsertKind::Instrument;
	case 0xFD: return SoundEventInsertKind::Volume;
	case 0xFC: return SoundEventInsertKind::KeyOff;
	case 0xFB: return SoundEventInsertKind::Vibrato;
	case 0xFA: return SoundEventInsertKind::Pan;
	case 0xF9: return SoundEventInsertKind::Transpose;
	case 0xF8:
		switch (op & 0xE0)
		{
		case 0x00: return SoundEventInsertKind::LoopSetMarkerA;
		case 0x20: return SoundEventInsertKind::LoopSetMarkerB;
		case 0x40: return SoundEventInsertKind::LoopPlayOnceA;
		case 0x60: return SoundEventInsertKind::LoopPlayOnceB;
		case 0x80: return SoundEventInsertKind::LoopMarker;
		case 0xA0: return (op & 1) ? SoundEventInsertKind::LoopJumpToMarkerA : SoundEventInsertKind::LoopJumpToMarkerB;
		case 0xC0: return SoundEventInsertKind::LoopBegin;
		case 0xE0: default: return SoundEventInsertKind::LoopEnd;
		}
	case 0xFF:
	default:
	{
		const uint8_t lo = op;
		const uint8_t hi = (event.operand.size() >= 2) ? event.operand[1] : 0;
		if (hi != 0) return SoundEventInsertKind::JumpAddress;
		if (lo != 0) return SoundEventInsertKind::Chain;
		return SoundEventInsertKind::End;
	}
	}
}

} // namespace Landstalker
