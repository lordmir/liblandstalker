#ifndef _COMBAT_CODE_H_
#define _COMBAT_CODE_H_

// The damage floors' code (HandleLava, HandleFloorSpikes, HandleFloorSwamp and FloorTypeDispatch,
// floortypes.asm) and the ice floors' boots tests (HandleIceNE..NW), which physics.yaml's
// floors.damage and floors.ice hold: read and written by code shape
// (SpriteDataCombat.cpp) for SpriteData's physics rules. Internal to the library's sources.

#include <landstalker/main/DataManager.h>
#include <landstalker/main/SpriteData.h>

#include "CodeShape.h"

#include <yaml-cpp/yaml.h>

#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace Landstalker {
namespace CombatCode {

// floors' keys for the damage floors and the ice floors (HandleIceNE..NW's boots tests, read and
// written with the damage floors' code)
const char* FloorDamageKey();
const char* FloorIceKey();
// Throw, saying where, unless the code is the stock code
void ReadFloorDamageRom(const Rom& rom, SpriteData::PhysicsRules& r);
void ReadFloorDamageAsm(const std::filesystem::path& base, const CodeShape::Defines& defines, SpriteData::PhysicsRules& r);
// Why the code can't hold them (orig: as read, whose floor types can't change), or nullopt
std::optional<std::string> FloorDamageProblem(const SpriteData::PhysicsRules& r, const SpriteData::PhysicsRules* orig);
// Throws as ReadFloorDamageRom
void EncodeFloorDamageRom(const Rom& rom, const SpriteData::PhysicsRules& r, PendingWrites& writes);
bool WriteFloorDamageAsm(const std::filesystem::path& dir, const std::filesystem::path& base, const SpriteData::PhysicsRules& r,
	const SpriteData::PhysicsRules& orig, const CodeShape::Defines& defines);
// damage: { spikes: {floor: 0x10, strength: 0x100, blocked_by: 6}, swamp: {floor: 0x19, strength: 0x100},
//           lava: {floor: 0x29, strength: 0x500, blocked_by: 5} }
// blocked_by is left out where the code has no compare (the swamp)
void EmitFloorDamageYaml(YAML::Emitter& out, const SpriteData::PhysicsRules& r);
// ice: { ne: {floor: 0x2A, blocked_by: 8}, se: {floor: 0x2B, blocked_by: 8}, sw: ..., nw: ... }
void EmitFloorIceYaml(YAML::Emitter& out, const SpriteData::PhysicsRules& r);
// Throws (through the physics rules' own key and number checks) unless node holds them
void ReadFloorDamageYaml(const YAML::Node& node, SpriteData::PhysicsRules& r,
	const std::function<void(const YAML::Node&, const std::string&, const std::vector<std::string>&)>& check_keys,
	const std::function<uint8_t(const YAML::Node&, const std::string&)>& byte,
	const std::function<uint16_t(const YAML::Node&, const std::string&)>& word);
void ReadFloorIceYaml(const YAML::Node& node, SpriteData::PhysicsRules& r,
	const std::function<void(const YAML::Node&, const std::string&, const std::vector<std::string>&)>& check_keys,
	const std::function<uint8_t(const YAML::Node&, const std::string&)>& byte);

} // namespace CombatCode
} // namespace Landstalker

#endif // _COMBAT_CODE_H_
