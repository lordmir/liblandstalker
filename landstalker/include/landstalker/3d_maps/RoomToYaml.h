#ifndef _ROOM_TO_YAML_H_
#define _ROOM_TO_YAML_H_

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <variant>

namespace YAML {
class Emitter;
}

namespace Landstalker {

class GameData;
class Room;

// The room YAML's entity flags each mean what they say about the bit they hold:
//   hostile       byte 2 bit 7 (IF_HOSTILE)
//   no_rotate     byte 2 bit 4 (IF_NO_ROTATE)
//   no_pickup     byte 2 bit 6 clear (IF_LIFTABLE clear)
//   has_dialogue  byte 2 bit 5 (IF_TALKABLE)
//   no_friction   byte 2 bit 3 (IF_FRICTIONLESS: not carried along by a platform)
//   invisible     byte 6 bit 5 (StateFlags SF_HIDDEN)
//   not_solid     byte 6 bit 4 (StateFlags bit 4)
//   no_gravity    byte 6 bit 7 (FallRate bit 7, gravity disabled)
// Two of them are not the whole story; a reader wanting the game's behaviour must derive it:
//   - The game also sets IF_NO_ROTATE when the entity is liftable (no_pickup false) and its
//     speed is 0 (InitialiseSprites, loadroomsprites.asm _readType: the IF_LIFTABLE bit is
//     or'ed into bit 0 when data[2] & 7 is 0). So the entity keeps one orientation if no_rotate
//     is true OR (no_pickup is false AND speed is 0).
//   - CollisionDetect (collision.asm) skips any entity whose StateFlags are nonzero, and
//     SF_HIDDEN is one of them: an entity collides only if neither not_solid nor invisible.
// flags.entity_visibility[].hide_on_flag_set says when CheckSpriteVisibleFlags hides the
// entity: when the flag is set if true, when it is clear if false (bit 7 of the flag byte,
// which EntityFlag::set holds, is its opposite).
class RoomToYaml
{
public:
	using RoomKey = std::variant<std::nullopt_t, uint16_t, std::string>;

	static bool ExportToYaml(const std::string& filename, uint16_t roomnum,
		const std::shared_ptr<GameData>& game_data);
	static bool ImportFromYaml(const std::string& filename, const RoomKey& key,
		const std::shared_ptr<GameData>& game_data);
	static bool ImportFromYamlText(const std::string& yaml, const RoomKey& key,
		const std::shared_ptr<GameData>& game_data);
	// Throws if game_data lacks the room or string data (see CanEmitYaml).
	static void EmitYaml(YAML::Emitter& out, const Room& room,
		const std::shared_ptr<GameData>& game_data);
	// Room metadata spans the room, string and sprite data, any of which can be missing
	// after GameData::OpenPartial.
	//
	// Export (ExportToYaml, EmitYaml) needs only the room and string data. Without the
	// sprite data it still writes the room, but leaves out everything that comes from
	// the sprite data: the entities list and the entity_visibility, one_time_events,
	// multiple_entity_hides, locked_doors, sacred_trees and permanent_switches flags. A
	// room's YAML from a partially loaded project can therefore lack those sections.
	// With all three loaded the output is unchanged.
	static bool CanEmitYaml(const std::shared_ptr<GameData>& game_data);
	// Import (ImportFromYaml, ImportFromYamlText, and RoomToTmx) needs all three, and
	// fails without them.
	static bool HasRequiredData(const std::shared_ptr<GameData>& game_data);
};

} // namespace Landstalker

#endif // _ROOM_TO_YAML_H_
