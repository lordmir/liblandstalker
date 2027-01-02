#include <landstalker/main/SpriteData.h>

#include <set>
#include <numeric>
#include <queue>
#include <cmath>
#include <fstream>
#include <functional>
#include <landstalker/main/AsmUtils.h>
#include <landstalker/main/RomLabels.h>
#include <landstalker/misc/Literals.h>
#include <landstalker/sprites/SpriteFrame.h>
#include <yaml-cpp/yaml.h>
#include <landstalker/src/main/CodeShape.h>
#include "CombatCode.h"

namespace Landstalker {

const std::unordered_map<SpriteData::EnemyStats::DropProbability, std::string> SpriteData::EnemyStats::DropProbabilityNames =
{
	{ DropProbability::ONE_IN_64, "ONE_IN_64" },
	{ DropProbability::ONE_IN_128, "ONE_IN_128" },
	{ DropProbability::ONE_IN_256, "ONE_IN_256" },
	{ DropProbability::ONE_IN_512, "ONE_IN_512" },
	{ DropProbability::ONE_IN_1024, "ONE_IN_1024" },
	{ DropProbability::ONE_IN_2048, "ONE_IN_2048" },
	{ DropProbability::NO_DROP, "NO_DROP" },
	{ DropProbability::GUARANTEED_DROP, "GUARANTEED_DROP" }
};

template <std::size_t N>
std::vector<std::array<uint8_t, N>> DeserialiseFixedWidth(const std::vector<uint8_t>& bytes)
{
	std::vector<std::array<uint8_t, N>> result;
	std::size_t i = 0, j = 0;
	result.push_back(std::array<uint8_t, N>());
	while (i < bytes.size())
	{
		if (j >= N)
		{
			if (bytes[i] == 0xFF)
			{
				break;
			}
			j = 0;
			result.push_back(std::array<uint8_t, N>());
		}
		result.back()[j++] = bytes[i++];
	}
	if (j != N)
	{
		result.pop_back();
	}
	return result;
}

template <std::size_t N>
std::vector<uint8_t> SerialiseFixedWidth(const std::vector<std::array<uint8_t, N>>& data, bool terminate_data = true)
{
	std::vector<uint8_t> result;
	result.reserve(data.size() * N);

	for (const auto& d : data)
	{
		for (const auto& e : d)
		{
			result.push_back(e);
		}
	}

	if (terminate_data)
	{
		result.push_back(0xFF);
		if ((result.size() & 1) == 1)
		{
			result.push_back(0xFF);
		}
	}
	return result;
}

// The input-playback table is a raw byte blob framed by a 0xFF end-of-table marker and padded
// with 0xFF to an even length (the table body itself always ends on a 0x80 end-of-sequence byte,
// so trailing 0xFFs are never part of it). These keep the in-memory copy holding just the body:
// strip the framing on load, re-apply it on save.
static ByteVector StripInputPlaybackFraming(ByteVector bytes)
{
	while (!bytes.empty() && bytes.back() == 0xFF)
	{
		bytes.pop_back();
	}
	return bytes;
}

// Packs the behaviour scripts, first refusing a PlaybackInput of a sequence the input
// playback table lacks: PlaybackInput (playbackinput.asm) skips that many $80 terminators
// with no bound.
static std::pair<ByteVector, ByteVector> PackBehaviours(const Behaviours::ScriptMap& scripts, const ByteVector& input_playback,
	const std::string& unread)
{
	if (!unread.empty())
	{
		throw std::runtime_error("The behaviour scripts can't be written: they couldn't be read (" + unread + ")");
	}
	// The game's sprite table has 15 slots after the player's (Sprite1 .. Sprite15): a script's
	// slot past them would address what follows the table (Sprite1_X + slot * $80)
	constexpr int GAME_SPRITE_SLOTS = 15;
	for (const auto& [id, script] : scripts)
	{
		for (std::size_t c = 0; c < script.second.size(); ++c)
		{
			for (const auto& [name, value, type] : script.second[c].params)
			{
				const int* slot = std::get_if<int>(&value);
				if (type == Behaviours::ParamType::SPRITE_SLOT && slot && *slot >= GAME_SPRITE_SLOTS)
				{
					throw std::runtime_error(script.first + " #" + std::to_string(c + 1) + ": " +
						Behaviours::GetCommand(script.second[c].command).name + ": " + name + " " + std::to_string(*slot) +
						" names no sprite of the game's " + std::to_string(GAME_SPRITE_SLOTS) + " (0-" +
						std::to_string(GAME_SPRITE_SLOTS - 1) + ")");
				}
			}
		}
	}
	// The sequences PlaybackInput can reach: the table's (an unreadable table refuses, saying why)
	Behaviours::ValidateInputScripts(scripts, static_cast<int>(InputPlayback::FromBytes(input_playback).sequences.size()));
	return Behaviours::Pack(scripts);
}

static ByteVector FrameInputPlayback(ByteVector bytes)
{
	bytes.push_back(0xFF);
	if ((bytes.size() & 1) == 1)
	{
		bytes.push_back(0xFF);
	}
	return bytes;
}

namespace
{
	// The damage.inc modifier constants, in ROM order: the four charged-sword attack boosts
	// (ChargedSwordBoost table) followed by the five armour defences (ArmourDefence table). The
	// names match the disassembly's equ labels; the values are the engine defaults, used to seed
	// ROM-only projects and to backfill any constant a project's damage.inc omits.
	struct DamageConstantDef { const char* name; uint16_t value; };
	constexpr std::size_t NUM_SWORD_BOOSTS = 4;   // first four -> ChargedSwordBoost
	constexpr std::size_t NUM_ARMOUR_DEFENCES = 5; // remaining -> ArmourDefence
	const std::array<DamageConstantDef, NUM_SWORD_BOOSTS + NUM_ARMOUR_DEFENCES> DAMAGE_CONSTANTS = {{
		{ "MAGIC_SWORD_BOOST",      0x01C0 },
		{ "ICE_SWORD_BOOST",        0x0180 },
		{ "THUNDER_SWORD_BOOST",    0x0200 },
		{ "GAIA_SWORD_BOOST",       0x0140 },
		{ "LEATHER_BREAST_DEFENCE", 0x0100 },
		{ "STEEL_BREAST_DEFENCE",   0x00E6 },
		{ "CHROME_BREAST_DEFENCE",  0x00CC },
		{ "SHELL_BREAST_DEFENCE",   0x00B3 },
		{ "HYPER_BREAST_DEFENCE",   0x0080 },
	}};
}

template <std::size_t N>
std::map<uint8_t, std::array<uint8_t, N>> DeserialiseMap(const std::vector<uint8_t>& bytes)
{
	std::map<uint8_t, std::array<uint8_t, N>> result;
	std::size_t i = 0, j = 0;
	uint8_t key = bytes[i++];
	std::array<uint8_t, N> buf;
	while (i < bytes.size())
	{
		if (j >= N)
		{
			j = 0;
			result.insert({key, buf});
			key = bytes[i++];
			if (key == 0xFF)
			{
				break;
			}
		}
		buf[j++] = bytes[i++];
	}
	return result;
}

template <std::size_t N>
std::vector<uint8_t> SerialiseMap(const std::map<uint8_t, std::array<uint8_t, N>>& data, bool terminate_data = true)
{
	std::vector<uint8_t> result;
	result.reserve(data.size() * (N + sizeof(uint8_t)));

	for (const auto& d : data)
	{
		result.push_back(d.first);
		for (const auto& e : d.second)
		{
			result.push_back(e);
		}
	}

	if (terminate_data)
	{
		result.push_back(0xFF);
		if ((result.size() & 1) == 1)
		{
			result.push_back(0xFF);
		}
	}
	return result;
}

std::map<uint8_t, uint8_t> DeserialiseMap(const std::vector<uint8_t>& bytes, bool reverse_key_value = false)
{
	std::map<uint8_t, uint8_t> result;
	std::size_t i = 0;
	while (i < bytes.size())
	{
		uint8_t key = bytes[i++];
		uint8_t val = bytes[i++];
		if (reverse_key_value)
		{
			std::swap(key, val);
		}
		if (val == 0xFF || key == 0xFF)
		{
			break;
		}
		result.insert({ key, val });
	}
	return result;
}

std::vector<uint8_t> SerialiseMap(const std::map<uint8_t, uint8_t>& data, bool reverse_key_value = false, bool terminate_data = true)
{
	std::vector<uint8_t> result;
	result.reserve(data.size() * 2);

	for (const auto& d : data)
	{
		if (reverse_key_value)
		{
			result.push_back(d.second);
			result.push_back(d.first);
		}
		else
		{
			result.push_back(d.first);
			result.push_back(d.second);
		}
	}

	if (terminate_data)
	{
		result.push_back(0xFF);
		result.push_back(0xFF);
	}
	return result;
}

template <typename T>
std::vector<std::array<uint8_t, T::SIZE>> EncodeFlags(const std::vector<T>& data_in)
{
	std::vector<std::array<uint8_t, T::SIZE>> data_out;
	for (auto& d : data_in)
	{
		data_out.push_back(d.GetData());
	}
	return data_out;
}

template <typename T>
std::vector<T> DecodeFlags(const std::vector<std::array<uint8_t, T::SIZE>>& data_in)
{
	std::vector<T> data_out;
	for (auto& d : data_in)
	{
		data_out.emplace_back(d);
	}
	return data_out;
};

template <typename T>
std::vector<T> GetFlagsForRoom(uint16_t room, const std::vector<T>& flags)
{
	std::vector<T> data;
	for (const auto& f : flags)
	{
		if (f.room == room)
		{
			data.push_back(f);
		}
	}
	return data;
}

template <typename T>
void SetFlagsForRoom(uint16_t room, const std::vector<T>& src, std::vector<T>& dst)
{
	std::queue<typename std::vector<T>::iterator> iterators;
	std::size_t count = 0;
	// Delete excess
	for (auto it = dst.begin(); it != dst.end(); )
	{
		if (it->room == room)
		{
			if (count < src.size())
			{
				count++;
				it++;
			}
			else
			{
				it = dst.erase(it);
			}
		}
		else
		{
			++it;
		}
	}
	// Save list of iterators to existing entries
	for (auto it = dst.begin(); it != dst.end(); ++it)
	{
		if (it->room == room)
		{
			iterators.push(it);
		}
	}
	// For each new entry, either change next iterator or, if none left, push on a new entry.
	for (const auto& f : src)
	{
		if (iterators.empty())
		{
			dst.push_back(f);
		}
		else
		{
			auto& it = iterators.front();
			*it = f;
			iterators.pop();
		}
	}
}

SpriteData::SpriteData(const std::filesystem::path& asm_file)
	: DataManager("Sprite Data", asm_file)
{
	if (!LoadAsmFilenames())
	{
		throw std::runtime_error(std::string("Unable to load file data from \'") + asm_file.string() + '\'');
	}
	if (!AsmLoadSpriteFrames())
	{
		throw std::runtime_error(std::string("Unable to load sprite frame data from \'") + m_sprite_frames_data_file.string() + '\'');
	}
	if (!AsmLoadSpritePointers())
	{
		throw std::runtime_error(std::string("Unable to load sprite pointer data from \'") + m_sprite_anim_frames_file.string() + '\'');
	}
	if (!AsmLoadSpritePalettes())
	{
		throw std::runtime_error(std::string("Unable to load sprite palette data from \'") + m_palette_data_file.string() + '\'');
	}
	if (!AsmLoadSpriteData())
	{
		throw std::runtime_error(std::string("Unable to load sprite data from \'") + asm_file.string() + '\'');
	}
	AsmLoadEntitySpawnRules();
	AsmLoadPhysicsRules();
	AsmLoadEquipmentRules();
	AsmLoadEnemyAiTypes();
	AsmLoadEnemyAiRoutines();
	AsmLoadEnemyAiParams();
	AsmLoadCombatRules();
	AsmLoadPlayerActionRules();
	AsmLoadDebugMenu();
	AsmLoadFridayRules();
	AsmLoadBehaviourCodeRules();
	AsmLoadInputPlaybackUses();
	InitCache();
}

SpriteData::SpriteData(const Rom& rom)
	: DataManager("Sprite Data", rom)
{
	SetDefaultFilenames();
	if (!RomLoadSpriteFrames(rom))
	{
		throw std::runtime_error("Unable to load sprite frame data from ROM");
	}
	if (!RomLoadSpritePalettes(rom))
	{
		throw std::runtime_error("Unable to load sprite palette data from ROM");
	}
	if (!RomLoadSpriteData(rom))
	{
		throw std::runtime_error("Unable to load sprite data from ROM");
	}
	RomLoadEntitySpawnRules(rom);
	RomLoadPhysicsRules(rom);
	RomLoadEquipmentRules(rom);
	RomLoadEnemyAiTypes(rom);
	RomLoadEnemyAiRoutines(rom);
	RomLoadEnemyAiParams(rom);
	RomLoadCombatRules(rom);
	RomLoadPlayerActionRules(rom);
	RomLoadDebugMenu(rom);
	RomLoadFridayRules(rom);
	RomLoadBehaviourCodeRules(rom);
	RomLoadInputPlaybackUses(rom);

	InitCache();
}

SpriteData::~SpriteData()
{
}

void SpriteData::UseAssemblyPaths(const std::filesystem::path& source)
{
	DataManager::Open(source);
	if (!LoadAsmFilenames())
		throw std::runtime_error("Cannot resolve SpriteData paths in " + source.string());

	// A ROM has no frame labels. Match the original animation slots to the
	// pointers in the source, then follow each pointer to its INCBIN.
	AsmFile pointers(GetBasePath() / m_sprite_anim_frames_file);
	AsmFile frames(GetBasePath() / m_sprite_frames_data_file);
	std::set<std::string> resolved;
	for (const auto& [animation, names] : m_animation_frames_orig)
	{
		if (!pointers.Goto(animation))
			continue;
		for (const auto& name : names)
		{
			if (!pointers.IsGood())
				break;
			std::string label;
			pointers >> label;
			auto frame = m_frames.find(name);
			if (frame != m_frames.end() && resolved.insert(name).second)
			{
				std::filesystem::path path;
				if (GetFilenameFromAsm(frames, label, path))
					frame->second->SetFilename(path);
			}
			if (pointers.IsLabel())
				break;
		}
	}
}

bool SpriteData::Save(const std::filesystem::path& dir)
{
	std::filesystem::path directory = dir;
	if (std::filesystem::exists(directory) && std::filesystem::is_regular_file(directory))
	{
		directory = directory.parent_path();
	}
	if (!CreateDirectoryStructure(directory))
	{
		throw std::runtime_error(std::string("Unable to create directory structure at \'") + directory.string() + '\'');
	}
	if (!AsmSaveSpriteFrames(directory))
	{
		throw std::runtime_error(std::string("Unable to save sprite frame data to \'") + directory.string() + '\'');
	}
	if (!AsmSaveSpritePointers(directory))
	{
		throw std::runtime_error(std::string("Unable to save sprite frame data to \'") + m_sprite_frames_data_file.string() + '\'');
	}
	if (!AsmSaveSpritePalettes(directory))
	{
		throw std::runtime_error(std::string("Unable to save sprite palette data to \'") + m_palette_data_file.string() + '\'');
	}
	if (const auto problem = CheckInputPlaybackWrite())
	{
		throw std::runtime_error("Unable to save sprite data to '" + directory.string() + "': " + *problem);
	}
	if (!AsmSaveSpriteData(directory))
	{
		throw std::runtime_error(std::string("Unable to save sprite data to \'") + directory.string() + '\'');
	}
	if (!AsmSaveEntitySpawnRules(directory))
	{
		throw std::runtime_error(std::string("Unable to save entity spawn rules to \'") + m_spawn_code_file.string() + '\'');
	}
	if (!AsmSavePhysicsRules(directory))
	{
		throw std::runtime_error(std::string("Unable to save physics rules to \'") + RomLabels::Sprites::PHYS_PLAYER_FILE +
			"\' and \'" + RomLabels::Sprites::PHYS_GRAVITY_FILE + '\'');
	}
	if (!AsmSaveEquipmentRules(directory))
	{
		throw std::runtime_error(std::string("Unable to save equipment rules to \'") + RomLabels::Sprites::EQUIP_DEFENCE_FILE +
			"\' and \'" + RomLabels::Sprites::EQUIP_PAL_FILE + '\'');
	}
	if (!AsmSaveEnemyAiTypes(directory))
	{
		throw std::runtime_error(std::string("Unable to save the enemy AI types to \'") + RomLabels::Sprites::ENEMY_AI_FILE + '\'');
	}
	if (!AsmSaveEnemyAiRoutines(directory))
	{
		throw std::runtime_error(std::string("Unable to save the enemy AI routines to \'") + RomLabels::Sprites::ENEMY_AI_FILE + '\'');
	}
	if (!AsmSaveEnemyAiParams(directory))
	{
		throw std::runtime_error(std::string("Unable to save the enemy AI's values"));
	}
	if (!AsmSaveCombatRules(directory))
	{
		throw std::runtime_error(std::string("Unable to save the combat rules"));
	}
	if (!AsmSavePlayerActionRules(directory))
	{
		throw std::runtime_error(std::string("Unable to save the player action rules"));
	}
	if (!AsmSaveFridayRules(directory))
	{
		throw std::runtime_error(std::string("Unable to save Friday's rules"));
	}
	CommitAllChanges();
	return true;
}

bool SpriteData::Save()
{
	return Save(GetBasePath());
}

bool SpriteData::HasBeenModified() const
{
	auto pair_pred = [](const auto& e) {return e.second != nullptr && e.second->HasSavedDataChanged(); };
	if (std::any_of(m_frames.begin(), m_frames.end(), pair_pred))
	{
		return true;
	}
	if (std::any_of(m_palettes_by_name.begin(), m_palettes_by_name.end(), pair_pred))
	{
		return true;
	}
	if (m_sprite_max_tile_count_orig != m_sprite_max_tile_count)
	{
		return true;
	}
	if (m_animations_orig != m_animations)
	{
		return true;
	}
	if (m_animation_frames_orig != m_animation_frames)
	{
		return true;
	}
	if (m_frames_orig != m_frames)
	{
		return true;
	}
	if (m_lo_palettes_orig != m_lo_palettes)
	{
		return true;
	}
	if (m_hi_palettes_orig != m_hi_palettes)
	{
		return true;
	}
	if (m_projectile1_palettes_orig != m_projectile1_palettes)
	{
		return true;
	}
	if (m_projectile2_palettes_orig != m_projectile2_palettes)
	{
		return true;
	}
	if (m_lo_palette_lookup_orig != m_lo_palette_lookup)
	{
		return true;
	}
	if (m_hi_palette_lookup_orig != m_hi_palette_lookup)
	{
		return true;
	}
	if (m_sprite_visibility_flags_orig != m_sprite_visibility_flags)
	{
		return true;
	}
	if (m_one_time_event_flags_orig != m_one_time_event_flags)
	{
		return true;
	}
	if (m_room_clear_flags_orig != m_room_clear_flags)
	{
		return true;
	}
	if (m_locked_door_flags_orig != m_locked_door_flags)
	{
		return true;
	}
	if (m_permanent_switch_flags_orig != m_permanent_switch_flags)
	{
		return true;
	}
	if (m_sacred_tree_flags_orig != m_sacred_tree_flags)
	{
		return true;
	}
	if (m_sprite_dimensions_orig != m_sprite_dimensions)
	{
		return true;
	}
	if (m_enemy_stats_orig != m_enemy_stats)
	{
		return true;
	}
	if (m_sprite_to_entity_lookup_orig != m_sprite_to_entity_lookup)
	{
		return true;
	}
	if (m_room_entities_orig != m_room_entities ||
		m_room_entity_table_size_orig != m_room_entity_table_size)
	{
		return true;
	}
	if (m_item_properties_orig != m_item_properties)
	{
		return true;
	}
	if (m_inventory_items_orig != m_inventory_items)
	{
		return true;
	}
	if (m_equip_inventory_layout_orig != m_equip_inventory_layout)
	{
		return true;
	}
	if (m_input_playback_orig != m_input_playback || m_input_playback_uses_orig != m_input_playback_uses)
	{
		return true;
	}
	if (m_friday_animations_orig != m_friday_animations)
	{
		return true;
	}
	if (m_damage_constants_orig != m_damage_constants)
	{
		return true;
	}
	if (m_sprite_behaviours_orig != m_sprite_behaviours)
	{
		return true;
	}
	if (m_sprite_animation_flags_orig != m_sprite_animation_flags)
	{
		return true;
	}
	if (m_spawn_rules_orig != m_spawn_rules)
	{
		return true;
	}
	if (m_physics_rules_orig != m_physics_rules)
	{
		return true;
	}
	if (m_equipment_rules_orig != m_equipment_rules)
	{
		return true;
	}
	if (m_enemy_ai_types_orig != m_enemy_ai_types)
	{
		return true;
	}
	if (m_enemy_ai_routines_orig != m_enemy_ai_routines || m_enemy_ai_params_orig != m_enemy_ai_params || CombatRulesModified() || PlayerActionRulesModified() || FridayRulesModified())
	{
		return true;
	}
	return false;
}

void SpriteData::RefreshPendingWrites(const Rom& rom)
{
	DataManager::RefreshPendingWrites(rom);
	if (!RomPrepareInjectSpriteFrames(rom))
	{
		throw std::runtime_error(std::string("Unable to prepare sprite frame data for ROM injection"));
	}
	if (!RomPrepareInjectSpritePalettes(rom))
	{
		throw std::runtime_error(std::string("Unable to prepare sprite palette data for ROM injection"));
	}
	if (const auto problem = CheckInputPlaybackWrite())
	{
		throw std::runtime_error("Unable to prepare sprite data for ROM injection: " + *problem);
	}
	if (!RomPrepareInjectSpriteData(rom))
	{
		throw std::runtime_error(std::string("Unable to prepare sprite data for ROM injection"));
	}
	if (!RomPrepareInjectEntitySpawnRules(rom))
	{
		throw std::runtime_error(std::string("Unable to prepare entity spawn rules for ROM injection"));
	}
	if (!RomPrepareInjectPhysicsRules(rom))
	{
		throw std::runtime_error(std::string("Unable to prepare physics rules for ROM injection"));
	}
	if (!RomPrepareInjectEquipmentRules(rom))
	{
		throw std::runtime_error(std::string("Unable to prepare equipment rules for ROM injection"));
	}
	if (!RomPrepareInjectEnemyAiTypes(rom))
	{
		throw std::runtime_error(std::string("Unable to prepare the enemy AI types for ROM injection"));
	}
	if (!RomPrepareInjectEnemyAiRoutines(rom))
	{
		throw std::runtime_error(std::string("Unable to prepare the enemy AI routines for ROM injection"));
	}
	if (!RomPrepareInjectEnemyAiParams(rom))
	{
		throw std::runtime_error(std::string("Unable to prepare the enemy AI's values for ROM injection"));
	}
	if (!RomPrepareInjectCombatRules(rom))
	{
		throw std::runtime_error(std::string("Unable to prepare the combat rules for ROM injection"));
	}
	if (!RomPrepareInjectPlayerActionRules(rom))
	{
		throw std::runtime_error(std::string("Unable to prepare the player action rules for ROM injection"));
	}
	if (!RomPrepareInjectFridayRules(rom))
	{
		throw std::runtime_error(std::string("Unable to prepare Friday's rules for ROM injection"));
	}
}

std::wstring SpriteData::GetEntityDisplayName(uint8_t id)
{
	return Labels::Get(Labels::C_ENTITIES, id).value_or(L"Entity" + std::to_wstring(id));
}

std::wstring SpriteData::GetSpriteDisplayName(uint8_t id)
{
	return Labels::Get(Labels::C_SPRITES, id).value_or(StrWPrintf(RomLabels::Sprites::SPRITE_GFX, id));
}

std::vector<SpriteData::AnimationRole> SpriteData::ComputeSpriteAnimationRoles(uint8_t id) const
{
	std::vector<AnimationRole> roles;
	auto it = m_animations.find(id);
	if (it == m_animations.cend())
	{
		return roles;
	}
	const int count = static_cast<int>(it->second.size());

	const AnimationFlags af = GetSpriteAnimationFlags(id);
	const bool ext = af.has_full_animations;
	const bool dedicated_idle = af.idle_animation_source == AnimationFlags::IdleAnimationSource::DEDICATED;
	const bool has_jump = af.jump_animation_source == AnimationFlags::JumpAnimationSource::DEDICATED;
	const bool has_damage = af.take_damage_animation_source == AnimationFlags::TakeDamageAnimationSource::DEDICATED;

	// Base ordinals (AnimationIndex / 4) each action loads in UpdateSpriteFrame. The extended
	// set (bit 6) relocates walk/attack/jump; dedicated idle (bit 1) shifts idle by one bank;
	// the alternate damage frame (used when a jump animation exists) shares the jump bank.
	const int walk_base = ext ? 2 : 0;
	const int idle_base = dedicated_idle ? 2 : 0;
	const int attack_base = ext ? 14 : 2;
	const int jump_base = ext ? 8 : 4;
	const int dmg_base = has_jump ? 8 : 6;

	const int walk_frames = ext ? 8
		: (af.walk_animation_frame_count == AnimationFlags::WalkAnimationFrameCount::TWO_FRAMES ? 2 : 4);
	const int idle_frames = af.idle_animation_frames == AnimationFlags::IdleAnimationFrameCount::ONE_FRAME ? 1 : 2;

	struct Slot
	{
		std::vector<std::string> names;
		int expected = 0;      // max fixed frame expectation among roles here; 0 = variable/none
		bool has_idle = false;
		bool has_attack = false;
	};
	std::vector<Slot> slots(count);

	// Every base ordinal here is even, so a slot's parity alone fixes its facing bank.
	auto add_role = [&](int base, const char* name, int expected_frames, bool variable, bool is_idle, bool is_attack)
	{
		for (int d = 0; d < 2; ++d)
		{
			const int o = base + d;
			if (o < 0 || o >= count)
			{
				continue;
			}
			slots[o].names.emplace_back(name);
			if (!variable)
			{
				slots[o].expected = std::max(slots[o].expected, expected_frames);
			}
			slots[o].has_idle = slots[o].has_idle || is_idle;
			slots[o].has_attack = slots[o].has_attack || is_attack;
		}
	};

	// Idle and walk always exist; the action-specific banks only when their flag is set.
	add_role(idle_base, "Idle", idle_frames, false, true, false);
	add_role(walk_base, "Walk", walk_frames, false, false, false);
	add_role(attack_base, "Attack", 0, true, false, true);
	if (has_jump)
	{
		add_role(jump_base, "Jump", 1, false, false, false);
	}
	if (has_damage)
	{
		add_role(dmg_base, "Damage", 1, false, false, false);
	}

	// "Full animation" (extended set) sprites drive several extra banks directly from the player
	// code (gamelogic4.asm) rather than through UpdateSpriteFrame, so they never show up in the
	// flag-derived roles above. They sit, in order, after the auto-detected banks. Climb is a
	// single slot with no SW bank, which offsets the NE/SW pairing, so each name carries its own
	// facing rather than relying on ordinal parity.
	static const char* const kFullAnimExtraRoles[] = {
		"Pick up NE", "Pick up SW",
		"Carry NE", "Carry SW",
		"Jump+Carry NE", "Jump+Carry SW",
		"Throw NE", "Throw SW",
		"Climb NE",
		"Damage+Faint NE", "Damage+Faint SW",
	};
	constexpr int kFullAnimExtraCount = static_cast<int>(sizeof(kFullAnimExtraRoles) / sizeof(kFullAnimExtraRoles[0]));

	roles.resize(count);
	int no_role_seq = 0;   // running index over slots with no flag-derived role
	int extra_num = 0;     // running number for genuinely-uncategorised "Extra" slots
	for (int o = 0; o < count; ++o)
	{
		Slot& s = slots[o];
		// A slot holding a dedicated idle belongs to a non-combat sprite that never reaches the
		// attack handler, so idle wins the shared idle/attack bank rather than mislabelling it.
		if (s.has_idle && s.has_attack)
		{
			s.names.erase(std::remove(s.names.begin(), s.names.end(), std::string("Attack")), s.names.end());
		}
		AnimationRole& role = roles[o];
		if (!s.names.empty())
		{
			role.unused = false;
			role.expected_frames = s.expected;
			// A shared idle/walk bank legitimately holds just the idle frames, so treat any count
			// down to the idle length as fine and only warn on a genuinely short walk/action.
			role.min_ok_frames = s.has_idle ? idle_frames : 0;
			std::string joined;
			for (std::size_t i = 0; i < s.names.size(); ++i)
			{
				joined += (i ? "/" : "") + s.names[i];
			}
			role.label = joined + ((o % 2 == 0) ? " NE" : " SW");
			continue;
		}

		const int k = no_role_seq++;
		role.expected_frames = 0;
		role.min_ok_frames = 0;
		if (ext && k < kFullAnimExtraCount)
		{
			// Named extra bank - these are called directly from code, so treat them as known.
			role.unused = false;
			role.label = kFullAnimExtraRoles[k];
		}
		else
		{
			// Genuinely uncategorised bank, also reached only by direct calls from code.
			role.unused = true;
			role.label = "Extra " + std::to_string(++extra_num);
		}
	}
	return roles;
}

std::wstring SpriteData::GetSpriteAnimationDisplayName(uint8_t id, const std::string& name) const
{
	const auto& anims = m_animations.at(id);
	int anim_id = static_cast<int>(std::distance(anims.cbegin(), std::find(anims.cbegin(), anims.cend(), name)));
	std::wstring base = Labels::Get(Labels::C_SPRITE_ANIMATIONS, (id << 8) | anim_id).value_or(std::wstring(name.cbegin(), name.cend()));

	const auto roles = ComputeSpriteAnimationRoles(id);
	if (anim_id >= 0 && anim_id < static_cast<int>(roles.size()))
	{
		const AnimationRole& role = roles[anim_id];
		base += L" [" + std::wstring(role.label.cbegin(), role.label.cend()) + L"]";
		if (!role.unused && role.expected_frames > 0)
		{
			const int actual = static_cast<int>(GetSpriteAnimationFrameCount(id, static_cast<uint8_t>(anim_id)));
			if (actual < role.expected_frames && actual > role.min_ok_frames)
			{
				base += L" (missing: expects " + std::to_wstring(role.expected_frames) + L", has "
					+ std::to_wstring(actual) + L")";
			}
		}
	}
	return base;
}

std::wstring SpriteData::GetSpriteAnimationFrameDisplayName(uint8_t id, uint8_t anim_id, int frame_pos, const std::string& name) const
{
	std::wstring base = GetSpriteFrameDisplayName(id, name);

	const auto roles = ComputeSpriteAnimationRoles(id);
	if (anim_id >= roles.size())
	{
		return base;
	}
	const AnimationRole& role = roles[anim_id];

	std::wstring tag;
	if (role.unused)
	{
		// Whole slot is an uncategorised extra animation - number its frames from 1.
		tag = L"Extra " + std::to_wstring(frame_pos + 1);
	}
	else if (role.expected_frames > 0 && frame_pos >= role.expected_frames)
	{
		// Extra frame beyond what a known action plays.
		tag = L"Unused " + std::to_wstring(frame_pos - role.expected_frames + 1);
	}
	else
	{
		tag = std::wstring(role.label.cbegin(), role.label.cend()) + L" " + std::to_wstring(frame_pos + 1);
	}
	return base + L" [" + tag + L"]";
}

std::wstring SpriteData::GetSpriteFrameDisplayName(uint8_t id, const std::string& name) const
{
	const auto& frames = m_sprite_frames.at(id);
	int frame_id = static_cast<int>(std::distance(frames.cbegin(), std::find(frames.cbegin(), frames.cend(), name)));
	return Labels::Get(Labels::C_SPRITE_FRAMES, (id << 8) | frame_id).value_or(std::wstring(name.cbegin(), name.cend()));
}

std::wstring SpriteData::GetSpriteLowPaletteDisplayName(uint8_t id)
{
	return Labels::Get(Labels::C_LOW_PALETTES, id).value_or(StrWPrintf(RomLabels::Sprites::PALETTE_LO, id));
}

std::wstring SpriteData::GetSpriteHighPaletteDisplayName(uint8_t id)
{
	return Labels::Get(Labels::C_HIGH_PALETTES, id).value_or(StrWPrintf(RomLabels::Sprites::PALETTE_HI, id));
}

std::wstring SpriteData::GetBehaviourDisplayName(int behav_id)
{
	return Behaviours::GetDisplayName(behav_id);
}

SpriteData::SpriteMetadata SpriteData::GetSpriteMetadata(uint8_t id) const
{
	SpriteMetadata metadata;
	if(!IsSprite(id))
	{
		throw std::runtime_error("Sprite ID does not exist");
	}
	std::set<std::string> included_frames;
	std::vector<std::string> frame_names;
	for (const auto& anim_name : m_animations.at(id))
	{
		for (const auto& frame_name : m_animation_frames.at(anim_name))
		{
			if(included_frames.count(frame_name) > 0)
			{
				continue;
			}
			included_frames.insert(frame_name);
			frame_names.push_back(frame_name);
		}
	}
	if(!frame_names.empty())
	{
		Rect bounding_box;
		for(const auto& frame_name : frame_names)
		{
			const auto& frame = m_frames.at(frame_name);
			bounding_box = bounding_box.GetUnion(frame->GetData()->GetBoundingBox());
		}
		metadata.frame_height = bounding_box.GetHeight();
		metadata.frame_width = bounding_box.GetWidth();
		metadata.origin = Point(-bounding_box.GetLeft(), -bounding_box.GetTop());
		metadata.frame_count = static_cast<unsigned int>(frame_names.size());
		for(unsigned int i = 0; i < frame_names.size(); ++i)
		{
			if(m_frames.at(frame_names.at(i))->GetData()->GetCompressed())
			{
				metadata.compressed_frames.push_back(i);
			}
			metadata.frame_pieces.push_back(static_cast<int>(m_frames.at(frame_names.at(i))->GetData()->GetSubSpriteCount()));
		}
		for(const auto& anim_name : m_animations.at(id))
		{
			metadata.animations[anim_name] = {};
			for(const auto& frame_name : m_animation_frames.at(anim_name))
			{
				int frame_index = static_cast<int>(std::distance(frame_names.cbegin(), std::find(frame_names.cbegin(), frame_names.cend(), frame_name)));
				metadata.animations[anim_name].push_back(frame_index);
			}
		}
	}
	// These belong to the sprite, not its frames, so a sprite without frames has them too.
	metadata.hitbox = GetSpriteHitbox(id);
	metadata.animation_flags = GetSpriteAnimationFlags(id);
	metadata.max_tile_count = GetSpriteMaxTileCount(id);

	return metadata;
}

std::string SpriteData::GetSpriteMetadataYaml(uint8_t id) const
{
	auto metadata = GetSpriteMetadata(id);
	YAML::Emitter out;
	out << YAML::BeginMap << YAML::Key << GetSpriteName(id) << YAML::Value << YAML::BeginMap;
	out << YAML::Key << "sprite_id" << YAML::Value << static_cast<int>(id);
	out << YAML::Key << "frame_width" << YAML::Value << metadata.frame_width;
	out << YAML::Key << "frame_height" << YAML::Value << metadata.frame_height;
	out << YAML::Key << "frame_count" << YAML::Value << metadata.frame_count;
	out << YAML::Key << "origin" << YAML::Value << YAML::Flow << YAML::BeginSeq << metadata.origin.x << YAML::Value << metadata.origin.y << YAML::EndSeq;
	out << YAML::Key << "hitbox" << YAML::Value << YAML::Flow << YAML::BeginMap
	                 << YAML::Key << "base" << YAML::Value << (static_cast<double>(metadata.hitbox.base) / 8.0)
					 << YAML::Key << "height" << YAML::Value << (static_cast<double>(metadata.hitbox.height) / 16.0) << YAML::EndMap;
	out << YAML::Key << "max_tile_count" << YAML::Value << static_cast<int>(metadata.max_tile_count);
	out << YAML::Key << "compressed_frames" << YAML::Value << YAML::Flow << YAML::BeginSeq;
	for (const auto& frame_index : metadata.compressed_frames)
	{
		out << frame_index;
	}
	out << YAML::EndSeq;
	// Read only (derived from the frames): each frame's VDP pieces, for the engine's count of the
	// sprite table's entries (RunQuakeEffect's free sprites)
	out << YAML::Key << "frame_pieces" << YAML::Value << YAML::Flow << YAML::BeginSeq;
	for (const auto pieces : metadata.frame_pieces)
	{
		out << pieces;
	}
	out << YAML::EndSeq;
	out << YAML::Key << "animation_flags" << YAML::Value << YAML::BeginMap;
	out << YAML::Key << "idle_frame_count" << YAML::Value << (metadata.animation_flags.idle_animation_frames == AnimationFlags::IdleAnimationFrameCount::ONE_FRAME ? 1 : 2);
	out << YAML::Key << "dedicated_idle_frames" << YAML::Value << (metadata.animation_flags.idle_animation_source == AnimationFlags::IdleAnimationSource::DEDICATED);
	out << YAML::Key << "dedicated_jump_frames" << YAML::Value << (metadata.animation_flags.jump_animation_source == AnimationFlags::JumpAnimationSource::DEDICATED);
	out << YAML::Key << "walk_frame_count" << YAML::Value << (metadata.animation_flags.walk_animation_frame_count == AnimationFlags::WalkAnimationFrameCount::TWO_FRAMES ? 2 : 4);
	out << YAML::Key << "dedicated_damage_frames" << YAML::Value << (metadata.animation_flags.take_damage_animation_source == AnimationFlags::TakeDamageAnimationSource::DEDICATED);
	out << YAML::Key << "no_rotate" << YAML::Value << metadata.animation_flags.do_not_rotate;
	out << YAML::Key << "full_animations" << YAML::Value << metadata.animation_flags.has_full_animations;
	out << YAML::EndMap;
	out << YAML::Key << "animations" << YAML::Value << YAML::BeginMap;
	for (const auto& [anim_name, frame_indices] : metadata.animations)
	{
		out << YAML::Key << anim_name << YAML::Value << YAML::Flow << YAML::BeginSeq;
		for (const auto& frame_index : frame_indices)
		{
			out << frame_index;
		}
		out << YAML::EndSeq;
	}
	out << YAML::EndMap << YAML::EndMap;
	return std::string(out.c_str());
}

SpriteData::SpriteSheet SpriteData::MakeSpriteSheet(uint8_t id, int columns) const
{
	SpriteSheet sheet;
	if (!IsSprite(id))
	{
		throw std::runtime_error("Sprite ID does not exist");
	}

	// The same deduplicated frame ordering GetSpriteMetadata() indexes, so the sheet cells line up
	// with the frame indices its YAML records for each animation.
	std::set<std::string> included_frames;
	std::vector<std::string> frame_names;
	for (const auto& anim_name : m_animations.at(id))
	{
		for (const auto& frame_name : m_animation_frames.at(anim_name))
		{
			if (included_frames.count(frame_name) > 0)
			{
				continue;
			}
			included_frames.insert(frame_name);
			frame_names.push_back(frame_name);
		}
	}
	if (frame_names.empty())
	{
		return sheet;
	}

	Rect bounding_box;
	for (const auto& frame_name : frame_names)
	{
		bounding_box = bounding_box.GetUnion(m_frames.at(frame_name)->GetData()->GetBoundingBox());
	}
	sheet.cell_width = bounding_box.GetWidth();
	sheet.cell_height = bounding_box.GetHeight();
	sheet.origin = Point(-bounding_box.GetLeft(), -bounding_box.GetTop());
	sheet.frame_count = static_cast<unsigned int>(frame_names.size());

	const int count = static_cast<int>(frame_names.size());
	int cols = columns;
	if (cols <= 0)
	{
		// Smallest square that holds every frame: ceil(sqrt(count)).
		cols = 1;
		while (cols * cols < count)
		{
			++cols;
		}
	}
	// Never wider than the frames we have, so a small sprite is not padded with blank columns.
	cols = std::min(cols, count);
	const int rows = (count + cols - 1) / cols;
	sheet.columns = cols;
	sheet.rows = rows;

	sheet.image = ImageBuffer(static_cast<std::size_t>(cols) * sheet.cell_width,
		static_cast<std::size_t>(rows) * sheet.cell_height);
	for (int i = 0; i < count; ++i)
	{
		const int col = i % cols;
		const int row = i / cols;
		const auto frame = m_frames.at(frame_names[i])->GetData();
		// Drawing each frame at the shared origin (rather than its own top-left) is what aligns the
		// cells, since the origin sits at the same spot in every cell.
		sheet.image.InsertSprite(col * sheet.cell_width + sheet.origin.x,
			row * sheet.cell_height + sheet.origin.y, 0, *frame);
	}
	return sheet;
}

std::shared_ptr<Palette> SpriteData::GetSpriteDisplayPalette(uint8_t id) const
{
	const auto entities = GetEntitiesFromSprite(id);
	if (!entities.empty())
	{
		if (auto palette = GetEntityPalette(entities.front()))
		{
			return palette;
		}
	}
	// A sprite no entity uses still renders, on the first sprite palette.
	return GetSpritePalette(0);
}

SpriteData::SpriteSheetResult SpriteData::WriteSpriteSheet(uint8_t id, const std::filesystem::path& png_path,
	const std::vector<std::shared_ptr<Palette>>& palettes, int columns, const std::string& prefix_yaml) const
{
	SpriteSheet sheet = MakeSpriteSheet(id, columns);
	if (sheet.frame_count == 0 || sheet.image.GetWidth() == 0 || sheet.image.GetHeight() == 0)
	{
		return SpriteSheetResult::NoFrames;
	}
	if (!sheet.image.WritePNG(png_path.string(), palettes, true))
	{
		return SpriteSheetResult::ImageWriteFailed;
	}

	const std::filesystem::path yaml_path = std::filesystem::path(png_path).replace_extension(".yaml");
	std::ofstream yaml(yaml_path.string(), std::ios::binary);
	// An optional caller-supplied block (e.g. entity metadata) precedes the sprite's own metadata.
	if (!prefix_yaml.empty())
	{
		yaml << prefix_yaml << "\n";
	}
	yaml << GetSpriteMetadataYaml(id);
	// Grid layout so a frame index (as the animations reference) maps to a cell, row-major.
	yaml << "\nspritesheet:\n";
	yaml << "  image: " << png_path.filename().string() << "\n";
	yaml << "  columns: " << sheet.columns << "\n";
	yaml << "  rows: " << sheet.rows << "\n";
	yaml << "  cell_width: " << sheet.cell_width << "\n";
	yaml << "  cell_height: " << sheet.cell_height << "\n";
	yaml << "  origin: [" << sheet.origin.x << ", " << sheet.origin.y << "]\n";
	return yaml ? SpriteSheetResult::Written : SpriteSheetResult::MetadataWriteFailed;
}

namespace
{
	// The keys of an entity metadata block (GetEntityMetadataYaml).
	const char* const ENTITY_ID_KEY = "entity_id";
	const char* const ENTITY_SPRITE_KEY = "sprite";
	const char* const LOW_PALETTE_KEY = "low_palette";
	const char* const HIGH_PALETTE_KEY = "high_palette";
	const char* const TALK_SFX_KEY = "talk_sfx";
	const char* const ITEM_PROPERTIES_KEY = "item_properties";
	const char* const USE_VERB_KEY = "use_verb";
	const char* const EQUIPMENT_INDEX_KEY = "equipment_index";
	const char* const MAX_QUANTITY_KEY = "max_quantity";
	const char* const PRICE_KEY = "price";
	const char* const ENEMY_STATS_KEY = "enemy_stats";
	const char* const HEALTH_KEY = "health";
	const char* const ATTACK_KEY = "attack";
	const char* const DEFENCE_KEY = "defence";
	const char* const GOLD_DROP_KEY = "gold_drop";
	const char* const ITEM_DROP_KEY = "item_drop";
	const char* const ITEM_DROP_PROBABILITY_KEY = "item_drop_probability";
	// The document GetEntitiesMetadataYaml writes holds the blocks in a sequence under this key.
	const char* const ENTITIES_KEY = "entities";
	// The word that, like a YAML null, removes something an entity can lack.
	const char* const NONE_VALUE = "none";

	// ItemProperties keeps the verb as a main string index; the packed table holds verb - 12 in
	// four bits. Likewise the other fields' widths in ItemProperties::Pack/EnemyStats::Pack.
	constexpr int MIN_USE_VERB = 12;
	constexpr int MAX_USE_VERB = MIN_USE_VERB + 0x0F;
	constexpr int MAX_ITEM_QUANTITY = 0x0F;
	constexpr int MAX_ENEMY_ATTACK = 0x7F;
	constexpr int MAX_ITEM_DROP = 0x3F;
	constexpr int MAX_DROP_PROBABILITY = 7;

	bool IsNoneValue(const YAML::Node& node)
	{
		return node.IsNull() || (node.IsScalar() && node.Scalar() == NONE_VALUE);
	}

	// A number (decimal or 0x hex) between min and max, or a runtime_error naming `what`.
	int ReadMetadataInt(const YAML::Node& node, const std::string& what, int min, int max)
	{
		int value = 0;
		if (!node.IsScalar() || !YAML::convert<int>::decode(node, value))
		{
			throw std::runtime_error(what + " must be a number.");
		}
		if (value < min || value > max)
		{
			throw std::runtime_error(what + " must be between " + std::to_string(min) + " and " + std::to_string(max) + '.');
		}
		return value;
	}

	bool ReadMetadataBool(const YAML::Node& node, const std::string& what)
	{
		bool value = false;
		if (!node.IsScalar() || !YAML::convert<bool>::decode(node, value))
		{
			throw std::runtime_error(what + " must be true or false.");
		}
		return value;
	}

	// Refuses a map with a key not in `keys`, naming them, or with a key given more than once
	// (yaml-cpp keeps both entries and node[key] would silently use the first).
	void CheckMetadataKeys(const YAML::Node& node, const std::string& what, std::initializer_list<const char*> keys)
	{
		if (!node.IsMap())
		{
			throw std::runtime_error(what + " must be a map.");
		}
		std::set<std::string> seen;
		for (const auto& entry : node)
		{
			const std::string key = entry.first.IsScalar() ? entry.first.Scalar() : std::string();
			if (!seen.insert(key).second)
			{
				throw std::runtime_error(what + " gives '" + key + "' more than once.");
			}
			if (std::none_of(keys.begin(), keys.end(), [&](const char* k) { return key == k; }))
			{
				std::string known;
				for (const char* k : keys)
				{
					known += (known.empty() ? "" : ", ") + std::string(k);
				}
				throw std::runtime_error(what + " has an unknown key '" + key + "' (it may have " + known + ").");
			}
		}
	}

	// A sprite id, from a name (GetSpriteName) or an id.
	uint8_t ReadSpriteReference(const SpriteData& spd, const YAML::Node& node, const std::string& what)
	{
		int id = 0;
		if (node.IsScalar() && YAML::convert<int>::decode(node, id))
		{
			if (id < 0 || id > 0xFF || !spd.IsSprite(static_cast<uint8_t>(id)))
			{
				throw std::runtime_error(what + " " + std::to_string(id) + " is not a sprite.");
			}
			return static_cast<uint8_t>(id);
		}
		if (node.IsScalar())
		{
			for (int i = 0; i <= 0xFF; ++i)
			{
				if (spd.IsSprite(static_cast<uint8_t>(i)) && spd.GetSpriteName(static_cast<uint8_t>(i)) == node.Scalar())
				{
					return static_cast<uint8_t>(i);
				}
			}
			throw std::runtime_error(what + " '" + node.Scalar() + "' names no sprite.");
		}
		throw std::runtime_error(what + " must be a sprite name or id.");
	}

	// A palette index (-1 for none), from a name (GetLoPalette/GetHiPalette(i)->GetName()), an
	// index, or null/"none".
	int ReadPaletteReference(const SpriteData& spd, const YAML::Node& node, bool high, const std::string& what)
	{
		if (IsNoneValue(node))
		{
			return -1;
		}
		const int count = high ? spd.GetHiPaletteCount() : spd.GetLoPaletteCount();
		int index = 0;
		if (node.IsScalar() && YAML::convert<int>::decode(node, index))
		{
			return ReadMetadataInt(node, what, -1, count - 1);
		}
		if (!node.IsScalar())
		{
			throw std::runtime_error(what + " must be a palette name or index, or none.");
		}
		int found = -1;
		for (int i = 0; i < count; ++i)
		{
			const auto palette = high ? spd.GetHiPalette(static_cast<uint8_t>(i)) : spd.GetLoPalette(static_cast<uint8_t>(i));
			if (palette && palette->GetName() == node.Scalar())
			{
				if (found >= 0)
				{
					throw std::runtime_error(what + " '" + node.Scalar() + "' names more than one palette; give its index.");
				}
				found = i;
			}
		}
		if (found < 0)
		{
			throw std::runtime_error(what + " '" + node.Scalar() + "' names no " + (high ? "high" : "low") + " sprite palette.");
		}
		return found;
	}

	// What applying one entity block changes. An empty optional leaves that part alone.
	struct EntityMetadataChange
	{
		uint8_t id = 0;
		std::optional<uint8_t> sprite;
		std::optional<int> low_palette;  // -1: none
		std::optional<int> high_palette; // -1: none
		std::optional<uint8_t> talk_sfx; // 0: none
		std::optional<SpriteData::ItemProperties> item_properties;
		// An empty inner optional makes the entity not an enemy.
		std::optional<std::optional<SpriteData::EnemyStats>> enemy_stats;
	};

	// Reads and checks one block (GetEntityMetadataYaml's body) for entity `id`, changing
	// nothing. `complete` reads it as the whole description of the entity (see
	// ApplyEntitiesMetadataYaml), otherwise as a merge (ApplyEntityMetadataYaml).
	EntityMetadataChange ReadEntityMetadata(const SpriteData& spd, uint8_t id, const YAML::Node& body,
		bool complete, bool have_strings, const std::string& where)
	{
		CheckMetadataKeys(body, where, { ENTITY_ID_KEY, ENTITY_SPRITE_KEY, LOW_PALETTE_KEY, HIGH_PALETTE_KEY,
			TALK_SFX_KEY, ITEM_PROPERTIES_KEY, ENEMY_STATS_KEY });
		const auto field = [&](const char* key) { return where + '.' + key; };
		const auto required = [&](const char* key)
		{
			throw std::runtime_error(where + " lacks '" + key + "'.");
		};
		if (!body[ENTITY_ID_KEY])
		{
			required(ENTITY_ID_KEY);
		}
		ReadMetadataInt(body[ENTITY_ID_KEY], field(ENTITY_ID_KEY), 0, 0xFF);

		EntityMetadataChange change;
		change.id = id;
		if (body[ENTITY_SPRITE_KEY])
		{
			change.sprite = ReadSpriteReference(spd, body[ENTITY_SPRITE_KEY], field(ENTITY_SPRITE_KEY));
		}
		else if (complete)
		{
			required(ENTITY_SPRITE_KEY);
		}
		const auto palette = [&](const char* key, bool high, std::optional<int>& out)
		{
			if (body[key])
			{
				out = ReadPaletteReference(spd, body[key], high, field(key));
			}
			else if (complete)
			{
				out = -1;
			}
		};
		palette(LOW_PALETTE_KEY, false, change.low_palette);
		palette(HIGH_PALETTE_KEY, true, change.high_palette);
		if (body[TALK_SFX_KEY])
		{
			const auto& node = body[TALK_SFX_KEY];
			change.talk_sfx = static_cast<uint8_t>(IsNoneValue(node) ? 0 : ReadMetadataInt(node, field(TALK_SFX_KEY), 0, 0xFF));
		}
		else if (complete)
		{
			change.talk_sfx = 0;
		}
		if (change.talk_sfx && !have_strings)
		{
			throw std::runtime_error(field(TALK_SFX_KEY) + " needs the string data, which holds the talk sounds.");
		}

		// Reads the sub-map's fields present, requiring them all for a complete block.
		const auto sub_map = [&](const YAML::Node& node, const std::string& what, std::initializer_list<const char*> keys)
		{
			CheckMetadataKeys(node, what, keys);
			if (complete)
			{
				for (const char* key : keys)
				{
					if (!node[key])
					{
						throw std::runtime_error(what + " lacks '" + key + "'.");
					}
				}
			}
		};
		const bool is_item = spd.IsEntityItem(id);
		if (body[ITEM_PROPERTIES_KEY])
		{
			const auto& node = body[ITEM_PROPERTIES_KEY];
			const std::string what = field(ITEM_PROPERTIES_KEY);
			if (!is_item)
			{
				throw std::runtime_error(what + ": entity " + std::to_string(id) + " is not an item, so it has no item properties.");
			}
			if (IsNoneValue(node))
			{
				throw std::runtime_error(what + ": an item always has item properties.");
			}
			sub_map(node, what, { USE_VERB_KEY, EQUIPMENT_INDEX_KEY, MAX_QUANTITY_KEY, PRICE_KEY });
			auto props = complete ? SpriteData::ItemProperties() : spd.GetItemProperties(id);
			const auto sub = [&](const char* key) { return what + '.' + key; };
			if (node[USE_VERB_KEY])
			{
				props.verb = static_cast<uint8_t>(ReadMetadataInt(node[USE_VERB_KEY], sub(USE_VERB_KEY), MIN_USE_VERB, MAX_USE_VERB));
			}
			if (node[EQUIPMENT_INDEX_KEY])
			{
				props.equipment_index = static_cast<uint8_t>(ReadMetadataInt(node[EQUIPMENT_INDEX_KEY], sub(EQUIPMENT_INDEX_KEY), 0, 0xFF));
			}
			if (node[MAX_QUANTITY_KEY])
			{
				props.max_quantity = static_cast<uint8_t>(ReadMetadataInt(node[MAX_QUANTITY_KEY], sub(MAX_QUANTITY_KEY), 0, MAX_ITEM_QUANTITY));
			}
			if (node[PRICE_KEY])
			{
				props.price = static_cast<uint16_t>(ReadMetadataInt(node[PRICE_KEY], sub(PRICE_KEY), 0, 0xFFFF));
			}
			change.item_properties = props;
		}
		else if (complete && is_item)
		{
			required(ITEM_PROPERTIES_KEY);
		}

		if (body[ENEMY_STATS_KEY])
		{
			const auto& node = body[ENEMY_STATS_KEY];
			const std::string what = field(ENEMY_STATS_KEY);
			if (IsNoneValue(node))
			{
				change.enemy_stats.emplace(std::nullopt);
			}
			else
			{
				sub_map(node, what, { HEALTH_KEY, ATTACK_KEY, DEFENCE_KEY, GOLD_DROP_KEY, ITEM_DROP_KEY, ITEM_DROP_PROBABILITY_KEY });
				auto stats = complete ? SpriteData::EnemyStats() : spd.GetEnemyStats(id);
				const auto sub = [&](const char* key) { return what + '.' + key; };
				const auto byte = [&](const char* key, uint8_t& out, int max)
				{
					if (node[key])
					{
						out = static_cast<uint8_t>(ReadMetadataInt(node[key], sub(key), 0, max));
					}
				};
				byte(HEALTH_KEY, stats.health, 0xFF);
				byte(ATTACK_KEY, stats.attack, MAX_ENEMY_ATTACK);
				byte(DEFENCE_KEY, stats.defence, 0xFF);
				byte(GOLD_DROP_KEY, stats.gold_drop, 0xFF);
				byte(ITEM_DROP_KEY, stats.item_drop, MAX_ITEM_DROP);
				if (node[ITEM_DROP_PROBABILITY_KEY])
				{
					const auto& p = node[ITEM_DROP_PROBABILITY_KEY];
					int value = 0;
					if (p.IsScalar() && !YAML::convert<int>::decode(p, value))
					{
						// The name the emitted comment gives.
						const auto& names = SpriteData::EnemyStats::DropProbabilityNames;
						const auto it = std::find_if(names.cbegin(), names.cend(), [&](const auto& n) { return n.second == p.Scalar(); });
						if (it == names.cend())
						{
							throw std::runtime_error(sub(ITEM_DROP_PROBABILITY_KEY) + " '" + p.Scalar() + "' is not a drop probability.");
						}
						stats.drop_probability = it->first;
					}
					else
					{
						stats.drop_probability = static_cast<SpriteData::EnemyStats::DropProbability>(
							ReadMetadataInt(p, sub(ITEM_DROP_PROBABILITY_KEY), 0, MAX_DROP_PROBABILITY));
					}
				}
				change.enemy_stats.emplace(stats);
			}
		}
		else if (complete)
		{
			change.enemy_stats.emplace(std::nullopt);
		}
		return change;
	}

	// Makes the change, touching only what differs so that applying an entity's own metadata
	// leaves the project unmodified.
	void ApplyEntityMetadataChange(SpriteData& spd, const EntityMetadataChange& change, StringData* sd)
	{
		const auto id = change.id;
		if (change.sprite && *change.sprite != spd.GetSpriteFromEntity(id))
		{
			spd.SetEntitySprite(id, *change.sprite);
		}
		const auto current = spd.GetEntityPaletteIdxs(id);
		const int lo = change.low_palette.value_or(current.first);
		const int hi = change.high_palette.value_or(current.second);
		if (lo != current.first || hi != current.second)
		{
			spd.SetEntityPalette(id, lo, hi);
		}
		if (change.talk_sfx && sd && sd->GetEntityTalkSound(id) != *change.talk_sfx)
		{
			sd->SetEntityTalkSound(id, *change.talk_sfx);
		}
		if (change.item_properties && spd.GetItemProperties(id).Pack() != change.item_properties->Pack())
		{
			spd.SetItemProperties(id, *change.item_properties);
		}
		if (change.enemy_stats)
		{
			if (!*change.enemy_stats)
			{
				if (spd.IsEntityEnemy(id))
				{
					spd.ClearEnemyStats(id);
				}
			}
			else if (!spd.IsEntityEnemy(id) || spd.GetEnemyStats(id).Pack() != (*change.enemy_stats)->Pack())
			{
				spd.SetEnemyStats(id, **change.enemy_stats);
			}
		}
	}

	void EmitComment(YAML::Emitter& out, const std::string& comment)
	{
		if (!comment.empty())
		{
			out << YAML::Comment(comment);
		}
	}
}

SpriteData::EntityMetadata SpriteData::GetEntityMetadata(uint8_t id, std::shared_ptr<StringData> sd) const
{
	EntityMetadata metadata;
	if(!IsEntity(id))
	{
		throw std::runtime_error("Entity ID does not exist");
	}
	if (!sd)
	{
		throw std::runtime_error("Entity metadata needs the string data");
	}
	metadata.sprite = GetSpriteName(GetSpriteFromEntity(id));
	auto palettes = GetEntityPaletteIdxs(id);
	if(palettes.first >= 0)
	{
		metadata.low_palette = GetLoPalette(static_cast<uint8_t>(palettes.first))->GetName();
	}
	if(palettes.second >= 0)
	{
		metadata.high_palette = GetHiPalette(static_cast<uint8_t>(palettes.second))->GetName();
	}
	auto sfx = sd->GetEntityTalkSound(id);
	if(sfx > 0)
	{
		metadata.talk_sfx = sfx;
	}
	if(IsEntityItem(id))
	{
		metadata.item_properties = GetItemProperties(id);
	}
	if(IsEntityEnemy(id))
	{
		metadata.enemy_stats = GetEnemyStats(id);
	}
	return metadata;
}

namespace
{
// GetEntityMetadataYaml's block, written into `out` so that GetEntitiesMetadataYaml's elements
// are exactly these blocks.
void EmitEntityMetadata(YAML::Emitter& out, const SpriteData& spd, uint8_t id, const std::shared_ptr<StringData>& sd)
{
	auto metadata = spd.GetEntityMetadata(id, sd);
	out << YAML::BeginMap << YAML::Key << wstr_to_utf8(SpriteData::GetEntityDisplayName(id)) << YAML::Value << YAML::BeginMap;
	out << YAML::Key << ENTITY_ID_KEY << YAML::Value << static_cast<int>(id);
	EmitComment(out, wstr_to_utf8(Labels::Get(Labels::C_ENTITIES, id).value_or(L"")));
	out << YAML::Key << ENTITY_SPRITE_KEY << YAML::Value << metadata.sprite;
	if(metadata.low_palette.has_value())
	{
		out << YAML::Key << LOW_PALETTE_KEY << YAML::Value << metadata.low_palette.value();
	}
	if(metadata.high_palette.has_value())
	{
		out << YAML::Key << HIGH_PALETTE_KEY << YAML::Value << metadata.high_palette.value();
	}
	if(metadata.talk_sfx.has_value())
	{
		out << YAML::Key << TALK_SFX_KEY << YAML::Value << static_cast<int>(metadata.talk_sfx.value());
		EmitComment(out, wstr_to_utf8(Landstalker::Labels::Get(Landstalker::Labels::C_SOUNDS, metadata.talk_sfx.value()).value_or(L"")));
	}
	if(metadata.item_properties.has_value())
	{
		out << YAML::Key << ITEM_PROPERTIES_KEY << YAML::Value << YAML::BeginMap;
		const auto& item_props = metadata.item_properties.value();
		out << YAML::Key << USE_VERB_KEY << YAML::Value << static_cast<int>(item_props.verb);
		EmitComment(out, wstr_to_utf8(sd->GetMainString(item_props.verb)));
		out << YAML::Key << EQUIPMENT_INDEX_KEY << YAML::Value << static_cast<int>(item_props.equipment_index);
		out << YAML::Key << MAX_QUANTITY_KEY << YAML::Value << static_cast<int>(item_props.max_quantity);
		out << YAML::Key << PRICE_KEY << YAML::Value << static_cast<int>(item_props.price);
		out << YAML::EndMap;
	}
	if(metadata.enemy_stats.has_value())
	{
		out << YAML::Key << ENEMY_STATS_KEY << YAML::Value << YAML::BeginMap;
		const auto& enemy_stats = metadata.enemy_stats.value();
		out << YAML::Key << HEALTH_KEY << YAML::Value << static_cast<int>(enemy_stats.health);
		out << YAML::Key << ATTACK_KEY << YAML::Value << static_cast<int>(enemy_stats.attack);
		out << YAML::Key << DEFENCE_KEY << YAML::Value << static_cast<int>(enemy_stats.defence);
		out << YAML::Key << GOLD_DROP_KEY << YAML::Value << static_cast<int>(enemy_stats.gold_drop);
		out << YAML::Key << ITEM_DROP_KEY << YAML::Value << static_cast<int>(enemy_stats.item_drop);
		EmitComment(out, wstr_to_utf8(sd->GetItemDisplayName(enemy_stats.item_drop)));
		out << YAML::Key << ITEM_DROP_PROBABILITY_KEY << YAML::Value << static_cast<int>(enemy_stats.drop_probability);
		EmitComment(out, SpriteData::EnemyStats::DropProbabilityNames.at(enemy_stats.drop_probability));
		out << YAML::EndMap;
	}
	out << YAML::EndMap << YAML::EndMap;
}
}

std::string SpriteData::GetEntityMetadataYaml(uint8_t id, std::shared_ptr<StringData> sd) const
{
	YAML::Emitter out;
	EmitEntityMetadata(out, *this, id, sd);
	return std::string(out.c_str());
}

std::string SpriteData::GetEntitiesMetadataYaml(std::shared_ptr<StringData> sd) const
{
	YAML::Emitter out;
	out << YAML::BeginMap << YAML::Key << ENTITIES_KEY << YAML::Value << YAML::BeginSeq;
	for (const auto id : GetEntityIds())
	{
		EmitEntityMetadata(out, *this, id, sd);
	}
	out << YAML::EndSeq << YAML::EndMap;
	return std::string(out.c_str()) + "\n";
}

uint8_t SpriteData::GetSpriteFromEntity(uint8_t id) const
{
	assert(m_sprite_to_entity_lookup.find(id) != m_sprite_to_entity_lookup.cend());
	return m_sprite_to_entity_lookup.find(id)->second;
}

void SpriteData::SetEntitySprite(uint8_t entity, uint8_t sprite)
{
	assert(m_sprite_to_entity_lookup.find(entity) != m_sprite_to_entity_lookup.cend());
	m_sprite_to_entity_lookup[entity] = sprite;
}

bool SpriteData::EntityHasSprite(uint8_t id) const
{
	return (m_sprite_to_entity_lookup.find(id) != m_sprite_to_entity_lookup.cend());
}

std::vector<uint8_t> SpriteData::GetEntitiesFromSprite(uint8_t id) const
{
	std::vector<uint8_t> results;
	for (const auto& lookup : m_sprite_to_entity_lookup)
	{
		if (lookup.second == id)
		{
			results.push_back(lookup.first);
		}
	}
	return results;
}

std::size_t SpriteData::GetEntityCount() const
{
	return m_sprite_to_entity_lookup.size();
}

std::vector<uint8_t> SpriteData::GetEntityIds() const
{
	std::vector<uint8_t> result;
	result.reserve(m_sprite_to_entity_lookup.size());
	// m_sprite_to_entity_lookup is keyed by entity id, so it iterates in ascending id order.
	for (const auto& e : m_sprite_to_entity_lookup)
	{
		result.push_back(e.first);
	}
	return result;
}

std::optional<uint8_t> SpriteData::GetFreeEntityId() const
{
	for (int id = 0; id < FIRST_ITEM_ENTITY; ++id)
	{
		if (m_sprite_to_entity_lookup.find(static_cast<uint8_t>(id)) == m_sprite_to_entity_lookup.cend())
		{
			return static_cast<uint8_t>(id);
		}
	}
	return std::nullopt;
}

std::optional<uint8_t> SpriteData::AddEntity(uint8_t sprite_id, int lo_palette, int hi_palette)
{
	if (!IsSprite(sprite_id))
	{
		return std::nullopt;
	}
	const auto id = GetFreeEntityId();
	if (!id)
	{
		return std::nullopt;
	}
	m_sprite_to_entity_lookup[*id] = sprite_id;
	SetEntityPalette(*id, lo_palette, hi_palette);
	return id;
}

bool SpriteData::IsEntityUsedInRooms(uint8_t id) const
{
	return std::any_of(m_room_entities.cbegin(), m_room_entities.cend(),
		[id](const auto& room)
		{
			return std::any_of(room.second.cbegin(), room.second.cend(),
				[id](const Entity& e) { return e.GetType() == id; });
		});
}

std::vector<uint16_t> SpriteData::GetRoomsUsingEntity(uint8_t id) const
{
	std::vector<uint16_t> result;
	for (const auto& room : m_room_entities)
	{
		if (std::any_of(room.second.cbegin(), room.second.cend(),
			[id](const Entity& e) { return e.GetType() == id; }))
		{
			result.push_back(room.first);
		}
	}
	return result;
}

bool SpriteData::DeleteEntity(uint8_t id, const std::shared_ptr<StringData>& strings)
{
	if (IsEntityItem(id) || !IsEntity(id) || IsEntityUsedInRooms(id))
	{
		return false;
	}
	m_sprite_to_entity_lookup.erase(id);
	m_lo_palette_lookup.erase(id);
	m_hi_palette_lookup.erase(id);
	m_enemy_stats.erase(id);
	if (strings)
	{
		// Zero clears the entry rather than storing a real sound.
		strings->SetEntityTalkSound(id, 0);
	}
	Labels::Remap(Labels::C_ENTITIES, { { id, -1 } });
	return true;
}

bool SpriteData::SwapEntities(uint8_t a, uint8_t b, const std::shared_ptr<StringData>& strings)
{
	if (a == b || IsEntityItem(a) || IsEntityItem(b) || !IsEntity(a) || !IsEntity(b))
	{
		return false;
	}
	// Presence-aware swap for an id-keyed map: afterwards a holds what b held and vice versa,
	// "absent" included, so an entity with no palette/stats override stays without one.
	const auto swap_in = [a, b](auto& table)
	{
		const auto ia = table.find(a);
		const auto ib = table.find(b);
		const bool has_a = ia != table.end();
		const bool has_b = ib != table.end();
		typename std::decay_t<decltype(table)>::mapped_type va{}, vb{};
		if (has_a) va = ia->second;
		if (has_b) vb = ib->second;
		table.erase(a);
		table.erase(b);
		if (has_b) table[a] = vb;
		if (has_a) table[b] = va;
	};
	swap_in(m_sprite_to_entity_lookup);
	swap_in(m_lo_palette_lookup);
	swap_in(m_hi_palette_lookup);
	swap_in(m_enemy_stats);
	if (strings)
	{
		const uint8_t sa = strings->GetEntityTalkSound(a);
		const uint8_t sb = strings->GetEntityTalkSound(b);
		strings->SetEntityTalkSound(a, sb);
		strings->SetEntityTalkSound(b, sa);
	}
	// Remap reads all sources before writing, so the two labels cross over in one call.
	Labels::Remap(Labels::C_ENTITIES, { { a, b }, { b, a } });
	return true;
}

SpriteData::Hitbox SpriteData::GetSpriteHitbox(uint8_t id) const
{
	assert(m_sprite_dimensions.find(id) != m_sprite_dimensions.cend());
	const auto& result = m_sprite_dimensions.find(id)->second;
	return { result[0], result[1] };
}

SpriteData::Hitbox SpriteData::GetEntityHitbox(uint8_t id) const
{
	if (!EntityHasSprite(id))
	{
		return { 8_u8, 16_u8 };
	}
	uint8_t sprite_id = GetSpriteFromEntity(id);
	return GetSpriteHitbox(sprite_id);
}

std::vector<SpriteData::PaletteSlotClash> SpriteData::FindPaletteClashes(const std::vector<Entity>& entities) const
{
	struct SlotOwner
	{
		bool set = false;
		int palette_idx = -1;
		std::size_t entity_index = 0;
	};
	SlotOwner pal1_low, pal1_high, pal3_low;
	std::vector<PaletteSlotClash> result;

	auto claim = [&result](SlotOwner& owner, int palette_idx, SpritePaletteSlot slot, std::size_t index)
	{
		if (palette_idx < 0)
		{
			return;
		}
		if (!owner.set)
		{
			owner.set = true;
			owner.palette_idx = palette_idx;
			owner.entity_index = index;
			return;
		}
		if (owner.palette_idx != palette_idx)
		{
			result.push_back({ slot, owner.entity_index, index });
		}
	};

	for (std::size_t i = 0; i < entities.size(); ++i)
	{
		uint8_t palette_mode = entities[i].GetPalette();
		if ((palette_mode != 1 && palette_mode != 3) || !IsEntity(entities[i].GetType()))
		{
			continue;
		}
		auto [lo, hi] = GetEntityPaletteIdxs(entities[i].GetType());
		if (palette_mode == 1)
		{
			claim(pal1_low, lo, SpritePaletteSlot::Palette1Low, i);
			claim(pal1_high, hi, SpritePaletteSlot::Palette1High, i);
		}
		else
		{
			claim(pal3_low, lo, SpritePaletteSlot::Palette3Low, i);
		}
	}
	return result;
}

int SpriteData::GetRoomSpriteVramTileUsage(const std::vector<Entity>& entities) const
{
	int total = PLAYER_FIXED_VRAM_TILES;
	for (const auto& entity : entities)
	{
		if (!IsEntity(entity.GetType()) || entity.IsTileCopySet())
		{
			continue;
		}
		auto frame = GetDefaultEntityFrame(entity.GetType());
		if (frame && frame->GetData())
		{
			total += static_cast<int>(frame->GetData()->GetTileCount());
		}
	}
	return total;
}

int SpriteData::GetRoomSpritePieceUsage(const std::vector<Entity>& entities) const
{
	int total = 0;
	auto add_frame_pieces = [&total](const std::shared_ptr<SpriteFrameEntry>& frame)
	{
		if (frame && frame->GetData())
		{
			total += static_cast<int>(frame->GetData()->GetSubSpriteCount());
		}
	};

	// The player is always sprite 0 (not a room entity), so its default frame is looked up
	// the same way GetDefaultEntityFrame picks one for a non-item sprite: animation 1 if it
	// has a walk/idle split, otherwise animation 0.
	constexpr uint8_t kPlayerSpriteId = 0;
	add_frame_pieces(GetSpriteAnimationCount(kPlayerSpriteId) > 1
		? GetSpriteFrame(kPlayerSpriteId, 1, 0)
		: GetSpriteFrame(kPlayerSpriteId, 0, 0));

	for (const auto& entity : entities)
	{
		if (!IsEntity(entity.GetType()))
		{
			continue;
		}
		add_frame_pieces(GetDefaultEntityFrame(entity.GetType()));
	}
	return total;
}

void SpriteData::SetSpriteHitbox(uint8_t id, const Hitbox& hitbox)
{
	assert(m_sprite_dimensions.find(id) != m_sprite_dimensions.cend());
	auto& result = m_sprite_dimensions.find(id)->second;
	result[0] = hitbox.base;
	result[1] = hitbox.height;
}

bool SpriteData::SpriteFrameExists(const std::string& name) const
{
	return m_frames.count(name) > 0;
}

void SpriteData::DeleteSpriteFrame(const std::string& name)
{
	if (SpriteFrameExists(name))
	{
		std::shared_ptr<SpriteFrameEntry> entry = m_frames.at(name);
		m_frames.erase(name);
		m_sprite_frames.at(entry->GetSprite()).erase(name);
		for (auto& a : m_animation_frames)
		{
			auto it = a.second.begin();
			while (it != a.second.end())
			{
				if (*it == name)
				{
					it = a.second.erase(it);
				}
				else
				{
					++it;
				}
			}
		}
	}
}

void SpriteData::AddSpriteFrame(uint8_t sprite_id, const std::string& name)
{
	if (!SpriteFrameExists(name))
	{
		std::shared_ptr<SpriteFrameEntry> entry = SpriteFrameEntry::Create(this, name, std::filesystem::path(RomLabels::Sprites::SPRITE_FRAME_FILE).parent_path() / (name + ".frm"));
		entry->SetSprite(sprite_id);
		auto& subsprite = entry->GetData()->AddSubSpriteBefore(0);
		// The default subsprite sits with its top-left on the origin, so it hangs down and to
		// the right of it. Lift it up by its own height so its bottom-left rests on the origin
		// instead - the origin is a sprite's ground anchor, and a sprite should stand on it
		// rather than dangle below.
		subsprite.y = -static_cast<int>(subsprite.h * entry->GetData()->GetTileHeight());
		entry->GetData()->PrepareSubSprites();

		m_frames[name] = entry;
		m_sprite_frames.at(sprite_id).insert(name);
	}
}

bool SpriteData::SpriteAnimationExists(const std::string& name) const
{
	return m_animation_frames.count(name) > 0;
}

void SpriteData::DeleteSpriteAnimation(const std::string& name)
{
	if (SpriteAnimationExists(name))
	{
		for (const auto& a : m_animations)
		{
			if (std::count(a.second.cbegin(), a.second.cend(), name) == static_cast<ptrdiff_t>(a.second.size()))
			{
				return;
			}
		}
		for (auto& a : m_animations)
		{
			for (auto it = a.second.begin(); it != a.second.end();)
			{
				if (*it == name)
				{
					it = a.second.erase(it);
				}
				else
				{
					++it;
				}
			}
		}
		m_animation_frames.erase(name);
	}
}

void SpriteData::AddSpriteAnimation(uint8_t sprite_id, const std::string& name)
{
	m_animation_frames.insert({name, {*m_sprite_frames.at(sprite_id).cbegin()}});
	m_animations.at(sprite_id).push_back(name);
}

void SpriteData::MoveSpriteAnimation(uint8_t sprite_id, const std::string& name, int pos)
{
	auto it = std::find(m_animations.at(sprite_id).begin(), m_animations.at(sprite_id).end(), name);
	if(it != m_animations.at(sprite_id).end())
	{
		if (pos < static_cast<int>(m_animations.at(sprite_id).size()))
		{
			std::iter_swap(it, m_animations.at(sprite_id).begin() + pos);
		}
	}
}

void SpriteData::DeleteSpriteAnimationFrame(const std::string& animation_name, int frame_id)
{
	if (SpriteAnimationExists(animation_name) && frame_id >= 0 &&
		frame_id < static_cast<int>(m_animation_frames.at(animation_name).size()))
	{
		m_animation_frames.at(animation_name).erase(m_animation_frames.at(animation_name).begin() + frame_id);
	}
}

void SpriteData::InsertSpriteAnimationFrame(const std::string& animation_name, int frame_id, const std::string& name)
{
	if (SpriteAnimationExists(animation_name) && frame_id >= 0 &&
		frame_id <= static_cast<int>(m_animation_frames.at(animation_name).size()))
	{
		m_animation_frames.at(animation_name).insert(m_animation_frames.at(animation_name).begin() + frame_id, name);
	}
}

void SpriteData::ChangeSpriteAnimationFrame(const std::string& animation_name, int frame_id, const std::string& name)
{
	if (SpriteAnimationExists(animation_name) && frame_id >= 0 &&
		frame_id < static_cast<int>(m_animation_frames.at(animation_name).size()))
	{
		m_animation_frames.at(animation_name)[frame_id] = name;
	}
}

void SpriteData::MoveSpriteAnimationFrame(const std::string& animation_name, int old_pos, int new_pos)
{
	if (SpriteAnimationExists(animation_name) && old_pos >= 0 && new_pos >= 0 &&
		old_pos < static_cast<int>(m_animation_frames.at(animation_name).size()) &&
		new_pos < static_cast<int>(m_animation_frames.at(animation_name).size()))
	{
		std::iter_swap(m_animation_frames.at(animation_name).begin() + old_pos, m_animation_frames.at(animation_name).begin() + new_pos);
	}
}

bool SpriteData::IsValidSpriteName(const std::string& name)
{
	// The sprite name becomes an assembly label: at most 30 characters, starting with a
	// letter, then letters, digits and underscores. The same rule the map and tileset names
	// use, inlined rather than reaching into RoomData for one predicate.
	if (name.empty() || name.size() > 30 ||
		!((name.front() >= 'A' && name.front() <= 'Z') ||
		  (name.front() >= 'a' && name.front() <= 'z')))
	{
		return false;
	}
	return std::all_of(std::next(name.cbegin()), name.cend(), [](const char c)
	{
		return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
			(c >= '0' && c <= '9') || c == '_';
	});
}

bool SpriteData::IsSpriteNameInUse(const std::string& name) const
{
	// Sprites, animations and frames all share one label namespace.
	return m_ids.count(name) != 0 || SpriteAnimationExists(name) || SpriteFrameExists(name);
}

std::optional<uint8_t> SpriteData::AddSprite(const std::string& name)
{
	if (!IsValidSpriteName(name) || IsSpriteNameInUse(name) || m_animations.size() >= MAX_SPRITES)
	{
		return std::nullopt;
	}
	// Ids are dense by contract - the game indexes the animation offset table directly - so
	// the next free id is one past the last, and a new sprite is appended there.
	const auto id = static_cast<uint8_t>(m_animations.size());

	// Seed every id-keyed table the sprite needs to exist. AddSpriteFrame and
	// AddSpriteAnimation assume these are already present, and GetSpriteHitbox asserts on the
	// dimensions entry, so a sprite that skipped it would trip the metadata export.
	m_names[id] = name;
	m_ids[name] = id;
	m_animations[id] = {};
	m_sprite_frames[id] = {};
	m_sprite_dimensions[id] = { 0, 0 };
	m_sprite_max_tile_count[id] = 0;

	// One empty frame with a single 1x1 subsprite - AddSpriteFrame's default subsprite is
	// exactly that. The names are derived from the sprite name, which is unique, rather than
	// the id, which a later delete or move could hand to a different sprite.
	std::string frame_name = name + "Frame00";
	for (unsigned int suffix = 1; SpriteFrameExists(frame_name); ++suffix)
	{
		frame_name = StrPrintf("%sFrame00_%u", name.c_str(), suffix);
	}
	AddSpriteFrame(id, frame_name);

	std::string anim_name = name + "Anim00";
	for (unsigned int suffix = 1; SpriteAnimationExists(anim_name); ++suffix)
	{
		anim_name = StrPrintf("%sAnim00_%u", name.c_str(), suffix);
	}
	AddSpriteAnimation(id, anim_name);

	// Reserve enough VRAM for what the frame actually holds - a single tile - rather than
	// leaving the max tile count at zero, which would allocate nothing.
	const auto frame = m_frames.find(frame_name);
	const auto tiles = frame != m_frames.cend() && frame->second->GetData()
		? frame->second->GetData()->GetTileCount() : 1;
	m_sprite_max_tile_count[id] = static_cast<uint16_t>(std::max<std::size_t>(1, tiles));
	return id;
}

bool SpriteData::RenameSprite(uint8_t id, const std::string& new_name)
{
	if (!IsSprite(id) || !IsValidSpriteName(new_name))
	{
		return false;
	}
	const auto old_name = m_names.at(id);
	if (old_name == new_name)
	{
		return true;
	}
	if (IsSpriteNameInUse(new_name))
	{
		return false;
	}
	// Only the sprite's own label moves; its frames and animations keep their names, which
	// are independent labels the pointer tables reference directly.
	m_ids.erase(old_name);
	m_names[id] = new_name;
	m_ids[new_name] = id;
	return true;
}

bool SpriteData::IsSpriteUsedByEntities(uint8_t id) const
{
	return std::any_of(m_sprite_to_entity_lookup.cbegin(), m_sprite_to_entity_lookup.cend(),
		[&](const auto& lookup) { return lookup.second == id; });
}

void SpriteData::RemapSprites(const std::map<uint8_t, int>& mapping, bool remap_entity_references)
{
	const auto remapped = [&](uint8_t id)
	{
		const auto entry = mapping.find(id);
		return entry == mapping.cend() ? static_cast<int>(id) : entry->second;
	};

	// The animation and frame counts are needed to renumber the composite label ids, and
	// they have to be read before the tables are rebuilt - including for an id being deleted,
	// whose entries are dropped below.
	std::map<uint8_t, std::size_t> anim_counts;
	std::map<uint8_t, std::size_t> frame_counts;
	for (const auto& entry : mapping)
	{
		anim_counts[entry.first] = m_animations.count(entry.first) ? m_animations.at(entry.first).size() : 0;
		frame_counts[entry.first] = m_sprite_frames.count(entry.first) ? m_sprite_frames.at(entry.first).size() : 0;
	}

	// Drop the animations and frames of every sprite being deleted before the id-keyed
	// tables are rebuilt, so nothing is left pointing at graphics that have gone.
	for (const auto& entry : mapping)
	{
		if (entry.second >= 0)
		{
			continue;
		}
		if (m_animations.count(entry.first))
		{
			for (const auto& anim : m_animations.at(entry.first))
			{
				m_animation_frames.erase(anim);
			}
		}
		if (m_sprite_frames.count(entry.first))
		{
			for (const auto& frame : m_sprite_frames.at(entry.first))
			{
				m_frames.erase(frame);
			}
		}
	}

	// Every id-keyed table is rebuilt wholesale rather than edited in place: the mapping is a
	// permutation, so an in-place pass would collide with keys it has not visited yet.
	const auto remap_map = [&](auto& table)
	{
		std::remove_reference_t<decltype(table)> rebuilt;
		for (auto& item : table)
		{
			const auto updated = remapped(item.first);
			if (updated >= 0)
			{
				rebuilt.emplace(static_cast<uint8_t>(updated), std::move(item.second));
			}
		}
		table = std::move(rebuilt);
	};
	remap_map(m_names);
	remap_map(m_animations);
	remap_map(m_animations_orig);
	remap_map(m_sprite_frames);
	remap_map(m_sprite_max_tile_count);
	remap_map(m_sprite_max_tile_count_orig);
	remap_map(m_sprite_dimensions);
	remap_map(m_sprite_dimensions_orig);
	remap_map(m_sprite_animation_flags);
	remap_map(m_sprite_animation_flags_orig);

	// m_ids is just the inverse of m_names, so rebuild it rather than remap it.
	m_ids.clear();
	for (const auto& name : m_names)
	{
		m_ids.emplace(name.second, name.first);
	}

	// Each frame entry carries the id of the sprite that owns it; refresh from the rebuilt
	// ownership rather than tracking every frame through the permutation.
	for (const auto& sprite : m_sprite_frames)
	{
		for (const auto& frame_name : sprite.second)
		{
			const auto frame = m_frames.find(frame_name);
			if (frame != m_frames.cend())
			{
				frame->second->SetSprite(sprite.first);
			}
		}
	}

	// Entities reference sprites by id, so the values of the entity -> sprite lookup follow
	// the move. A sprite being deleted has no entities (DeleteSprite refuses otherwise), so
	// a -1 here would only arise from misuse; drop the entry rather than store a bad id.
	// A content swap skips this: leaving the references put is what makes the two sprites
	// change places in the entities that draw them.
	if (remap_entity_references)
	{
		for (auto it = m_sprite_to_entity_lookup.begin(); it != m_sprite_to_entity_lookup.end();)
		{
			const auto updated = remapped(it->second);
			if (updated < 0)
			{
				it = m_sprite_to_entity_lookup.erase(it);
			}
			else
			{
				it->second = static_cast<uint8_t>(updated);
				++it;
			}
		}
	}

	// The display-name categories key off the same ids, animations and frames through
	// composite ids that embed the sprite in their high byte.
	std::map<int, int> sprite_labels;
	std::map<int, int> anim_labels;
	std::map<int, int> frame_labels;
	for (const auto& entry : mapping)
	{
		sprite_labels.emplace(entry.first, entry.second);
		for (std::size_t anim = 0; anim < anim_counts[entry.first]; ++anim)
		{
			anim_labels.emplace((entry.first << 8) | static_cast<int>(anim),
				entry.second < 0 ? -1 : ((entry.second << 8) | static_cast<int>(anim)));
		}
		for (std::size_t frame = 0; frame < frame_counts[entry.first]; ++frame)
		{
			frame_labels.emplace((entry.first << 8) | static_cast<int>(frame),
				entry.second < 0 ? -1 : ((entry.second << 8) | static_cast<int>(frame)));
		}
	}
	Labels::Remap(Labels::C_SPRITES, sprite_labels);
	Labels::Remap(Labels::C_SPRITE_ANIMATIONS, anim_labels);
	Labels::Remap(Labels::C_SPRITE_FRAMES, frame_labels);
}

bool SpriteData::SwapSprites(uint8_t a, uint8_t b)
{
	if (!IsSprite(a) || !IsSprite(b))
	{
		return false;
	}
	if (a == b)
	{
		return true;
	}
	// A two-way mapping swaps the two sprites' content; with entity references left alone the
	// entities keep the ids they point at, so the two sprites change places in the entities that
	// draw them.
	std::map<uint8_t, int> mapping;
	mapping.emplace(a, static_cast<int>(b));
	mapping.emplace(b, static_cast<int>(a));
	RemapSprites(mapping, false);
	return true;
}

bool SpriteData::DeleteSprite(uint8_t id)
{
	if (!IsSprite(id) || m_animations.size() <= 1 || IsSpriteUsedByEntities(id))
	{
		return false;
	}
	// Pull every higher id down so the numbering stays dense: the game reads the animation
	// offset table by id, so a hole would be loaded as a real sprite. RemapSprites drops the
	// deleted sprite's own frames and animations.
	const auto count = static_cast<int>(m_animations.size());
	std::map<uint8_t, int> mapping;
	mapping.emplace(id, -1);
	for (int slot = id + 1; slot < count; ++slot)
	{
		mapping.emplace(static_cast<uint8_t>(slot), slot - 1);
	}
	RemapSprites(mapping);
	return true;
}

namespace
{
	// The keys of a sprite metadata block (GetSpriteMetadataYaml).
	const char* const SPRITE_ID_KEY = "sprite_id";
	const char* const FRAME_WIDTH_KEY = "frame_width";
	const char* const FRAME_HEIGHT_KEY = "frame_height";
	const char* const FRAME_COUNT_KEY = "frame_count";
	const char* const ORIGIN_KEY = "origin";
	const char* const HITBOX_KEY = "hitbox";
	const char* const HITBOX_BASE_KEY = "base";
	const char* const HITBOX_HEIGHT_KEY = "height";
	const char* const MAX_TILE_COUNT_KEY = "max_tile_count";
	const char* const COMPRESSED_FRAMES_KEY = "compressed_frames";
	const char* const FRAME_PIECES_KEY = "frame_pieces";
	const char* const ANIMATION_FLAGS_BLOCK_KEY = "animation_flags";
	const char* const ANIMATIONS_KEY = "animations";
	const char* const IDLE_FRAME_COUNT_KEY = "idle_frame_count";
	const char* const DEDICATED_IDLE_FRAMES_KEY = "dedicated_idle_frames";
	const char* const DEDICATED_JUMP_FRAMES_KEY = "dedicated_jump_frames";
	const char* const WALK_FRAME_COUNT_KEY = "walk_frame_count";
	const char* const DEDICATED_DAMAGE_FRAMES_KEY = "dedicated_damage_frames";
	const char* const NO_ROTATE_KEY = "no_rotate";
	const char* const FULL_ANIMATIONS_KEY = "full_animations";
	// GetSpriteMetadataYaml writes the hitbox base in eighths and its height in sixteenths.
	constexpr double HITBOX_BASE_SCALE = 8.0;
	constexpr double HITBOX_HEIGHT_SCALE = 16.0;

	// Decodes an "animation_flags" YAML block (as GetSpriteMetadataYaml emits) into AnimationFlags.
	// A field the block omits keeps its value in `flags`. Throws on an unknown field or a value
	// GetSpriteMetadataYaml cannot have written.
	SpriteData::AnimationFlags ParseAnimationFlags(const YAML::Node& node, SpriteData::AnimationFlags flags = {})
	{
		using AF = SpriteData::AnimationFlags;
		const std::string what = ANIMATION_FLAGS_BLOCK_KEY;
		CheckMetadataKeys(node, what, { IDLE_FRAME_COUNT_KEY, DEDICATED_IDLE_FRAMES_KEY, DEDICATED_JUMP_FRAMES_KEY,
			WALK_FRAME_COUNT_KEY, DEDICATED_DAMAGE_FRAMES_KEY, NO_ROTATE_KEY, FULL_ANIMATIONS_KEY });
		const auto field = [&](const char* key) { return what + '.' + key; };
		const auto flag = [&](const char* key, auto& out, auto if_true, auto if_false)
		{
			if (node[key])
			{
				out = ReadMetadataBool(node[key], field(key)) ? if_true : if_false;
			}
		};
		if (node[IDLE_FRAME_COUNT_KEY])
		{
			const int count = ReadMetadataInt(node[IDLE_FRAME_COUNT_KEY], field(IDLE_FRAME_COUNT_KEY), 1, 2);
			flags.idle_animation_frames = count == 1 ? AF::IdleAnimationFrameCount::ONE_FRAME : AF::IdleAnimationFrameCount::TWO_FRAMES;
		}
		if (node[WALK_FRAME_COUNT_KEY])
		{
			const int count = ReadMetadataInt(node[WALK_FRAME_COUNT_KEY], field(WALK_FRAME_COUNT_KEY), 2, 4);
			if (count == 3)
			{
				throw std::runtime_error(field(WALK_FRAME_COUNT_KEY) + " must be 2 or 4.");
			}
			flags.walk_animation_frame_count = count == 2 ? AF::WalkAnimationFrameCount::TWO_FRAMES : AF::WalkAnimationFrameCount::FOUR_FRAMES;
		}
		flag(DEDICATED_IDLE_FRAMES_KEY, flags.idle_animation_source, AF::IdleAnimationSource::DEDICATED, AF::IdleAnimationSource::USE_WALK_FRAMES);
		flag(DEDICATED_JUMP_FRAMES_KEY, flags.jump_animation_source, AF::JumpAnimationSource::DEDICATED, AF::JumpAnimationSource::USE_IDLE_FRAMES);
		flag(DEDICATED_DAMAGE_FRAMES_KEY, flags.take_damage_animation_source, AF::TakeDamageAnimationSource::DEDICATED, AF::TakeDamageAnimationSource::USE_IDLE_FRAMES);
		flag(NO_ROTATE_KEY, flags.do_not_rotate, true, false);
		flag(FULL_ANIMATIONS_KEY, flags.has_full_animations, true, false);
		return flags;
	}

	// A hitbox dimension as GetSpriteMetadataYaml scales it, back in the units Hitbox holds.
	uint8_t ReadHitboxDimension(const YAML::Node& node, const std::string& what, double scale)
	{
		double value = 0.0;
		if (!node.IsScalar() || !YAML::convert<double>::decode(node, value))
		{
			throw std::runtime_error(what + " must be a number.");
		}
		const double scaled = value * scale;
		const long rounded = std::lround(scaled);
		if (std::abs(scaled - static_cast<double>(rounded)) > 1e-6 || rounded < 0 || rounded > 0xFF)
		{
			throw std::runtime_error(what + " must be a multiple of 1/" + std::to_string(static_cast<int>(scale)) +
				" between 0 and " + StrPrintf("%g", 0xFF / scale) + '.');
		}
		return static_cast<uint8_t>(rounded);
	}

	// A sprite metadata block's max_tile_count, or `fallback` if the block omits it. Throws as
	// ReadMetadataInt does. `where` names the block in the message.
	uint16_t ReadSpriteMaxTileCount(const YAML::Node& body, const std::string& where, uint16_t fallback)
	{
		if (!body[MAX_TILE_COUNT_KEY])
		{
			return fallback;
		}
		return static_cast<uint16_t>(ReadMetadataInt(body[MAX_TILE_COUNT_KEY], where + '.' + MAX_TILE_COUNT_KEY, 0, 0xFFFF));
	}

	// A sprite metadata block's hitbox; a dimension the block omits keeps its value in `hitbox`.
	// Throws on an unknown or repeated key, or a value GetSpriteMetadataYaml cannot have written.
	SpriteData::Hitbox ReadSpriteHitbox(const YAML::Node& body, const std::string& where, SpriteData::Hitbox hitbox)
	{
		if (!body[HITBOX_KEY])
		{
			return hitbox;
		}
		const auto& hb = body[HITBOX_KEY];
		const std::string what = where + '.' + HITBOX_KEY;
		CheckMetadataKeys(hb, what, { HITBOX_BASE_KEY, HITBOX_HEIGHT_KEY });
		if (hb[HITBOX_BASE_KEY])
		{
			hitbox.base = ReadHitboxDimension(hb[HITBOX_BASE_KEY], what + '.' + HITBOX_BASE_KEY, HITBOX_BASE_SCALE);
		}
		if (hb[HITBOX_HEIGHT_KEY])
		{
			hitbox.height = ReadHitboxDimension(hb[HITBOX_HEIGHT_KEY], what + '.' + HITBOX_HEIGHT_KEY, HITBOX_HEIGHT_SCALE);
		}
		return hitbox;
	}

	// Finds the first top-level block whose map contains `id_key`, so a combined sprite-sheet YAML
	// (entity + sprite + spritesheet blocks) yields the right one. Returns a null node if none.
	YAML::Node FindMetadataBlock(const YAML::Node& root, const char* id_key)
	{
		if (root.IsMap())
		{
			for (const auto& entry : root)
			{
				const auto& value = entry.second;
				if (value.IsMap() && value[id_key])
				{
					return value;
				}
			}
		}
		return YAML::Node(YAML::NodeType::Undefined);
	}

	// The subsprite budget the packer aims for. The hardware allows 8 (SpriteFrame::MAX_SUBSPRITES),
	// but a sprite has a shared subsprite pool as well as a tile pool, so imports and the optimiser
	// leave headroom by targeting 6 per frame.
	constexpr std::size_t IMPORT_MAX_SUBSPRITES = 6;

	// A rectangle of tiles in a frame's tile grid: top-left (r0, c0) and size (h, w), all in tiles.
	struct CellRect { int r0; int c0; int h; int w; };

	// Exact branch-and-bound cover of the filled tiles: at most MAX_SUBSPRITES non-overlapping
	// rectangles, each at most 4x4 tiles, that together cover every filled tile while minimising
	// (total area, rectangle count) lexicographically. Because the rectangles never overlap, total
	// area == filled + empty-covered, so minimising area is exactly "waste as few blank tiles as
	// possible" - the subsprite packing the hardware wants. Fills `out` and returns true on success;
	// returns false when no cover fits the caps, or when the search is abandoned after a node budget
	// (the caller then falls back to a plain 4x4 tiling). Mirrors the reference segmentiser.
	bool SegmentizeFilledCells(const std::vector<std::vector<uint8_t>>& cells, std::vector<CellRect>& out)
	{
		const int n_rows = static_cast<int>(cells.size());
		const int n_cols = n_rows ? static_cast<int>(cells[0].size()) : 0;
		constexpr int MAX_DIM = 4;
		const int max_seg = static_cast<int>(IMPORT_MAX_SUBSPRITES);

		std::vector<std::pair<int, int>> filled;
		for (int r = 0; r < n_rows; ++r)
		{
			for (int c = 0; c < n_cols; ++c)
			{
				if (cells[r][c])
				{
					filled.emplace_back(r, c);
				}
			}
		}
		if (filled.empty())
		{
			out = { CellRect{ 0, 0, 1, 1 } };
			return true;
		}

		std::vector<std::vector<char>> covered(n_rows, std::vector<char>(n_cols, 0));
		std::vector<CellRect> placed;
		bool have_best = false;
		int best_area = 0;
		int best_count = 0;
		std::vector<CellRect> best;
		long nodes = 0;
		const long node_budget = 500000;
		bool aborted = false;

		std::function<void(int)> search = [&](int area)
		{
			if (aborted)
			{
				return;
			}
			if (++nodes > node_budget)
			{
				aborted = true;
				return;
			}
			// The first uncovered filled tile in row-major order fixes the next rectangle's top edge.
			int pr = -1, pc = -1;
			for (int r = 0; r < n_rows && pr < 0; ++r)
			{
				for (int c = 0; c < n_cols; ++c)
				{
					if (cells[r][c] && !covered[r][c])
					{
						pr = r;
						pc = c;
						break;
					}
				}
			}
			if (pr < 0)
			{
				const int count = static_cast<int>(placed.size());
				if (!have_best || area < best_area || (area == best_area && count < best_count))
				{
					have_best = true;
					best_area = area;
					best_count = count;
					best = placed;
				}
				return;
			}
			if (static_cast<int>(placed.size()) >= max_seg)
			{
				return;
			}
			// Admissible lower bounds: every uncovered tile needs at least one more covered cell, and
			// at least ceil(uncovered / 16) more rectangles. Prune when even that cannot beat the best.
			int uncovered = 0;
			for (const auto& f : filled)
			{
				if (!covered[f.first][f.second])
				{
					++uncovered;
				}
			}
			const int area_lb = area + uncovered;
			const int count_lb = static_cast<int>(placed.size()) +
				(uncovered + MAX_DIM * MAX_DIM - 1) / (MAX_DIM * MAX_DIM);
			if (have_best && (area_lb > best_area || (area_lb == best_area && count_lb >= best_count)))
			{
				return;
			}

			for (int h = 1; h <= MAX_DIM; ++h)
			{
				if (pr + h > n_rows)
				{
					break;
				}
				for (int w = 1; w <= MAX_DIM; ++w)
				{
					// The top edge is pinned to the pivot's row, but columns may start left of it to
					// catch filled tiles in the rectangle's lower rows.
					for (int c0 = std::max(0, pc - w + 1); c0 <= pc; ++c0)
					{
						if (c0 + w > n_cols)
						{
							continue;
						}
						bool overlap = false;
						int fill = 0;
						for (int dr = 0; dr < h && !overlap; ++dr)
						{
							for (int dc = 0; dc < w; ++dc)
							{
								if (covered[pr + dr][c0 + dc])
								{
									overlap = true;
									break;
								}
								fill += cells[pr + dr][c0 + dc];
							}
						}
						if (overlap)
						{
							continue;
						}
						// A rectangle covering a single filled tile is dominated by the 1x1 at the
						// pivot, so only try 1x1 or rectangles that cover two or more filled tiles.
						if ((h != 1 || w != 1) && fill < 2)
						{
							continue;
						}
						for (int dr = 0; dr < h; ++dr)
						{
							for (int dc = 0; dc < w; ++dc)
							{
								covered[pr + dr][c0 + dc] = 1;
							}
						}
						placed.push_back(CellRect{ pr, c0, h, w });
						search(area + h * w);
						placed.pop_back();
						for (int dr = 0; dr < h; ++dr)
						{
							for (int dc = 0; dc < w; ++dc)
							{
								covered[pr + dr][c0 + dc] = 0;
							}
						}
						if (aborted)
						{
							return;
						}
					}
				}
			}
		};

		search(0);
		if (have_best)
		{
			out = best;
			return true;
		}
		return false;
	}

	// Reconstructs one frame's .frm byte stream from a single cell of the sheet. Cell pixels are read
	// relative to `origin` (the shared origin the YAML records), so cell-local (origin.x+fx, origin.y+fy)
	// becomes frame coordinate (fx, fy). The non-transparent content is snapped outward to the 8px tile
	// grid, then covered by <=4x4-tile subsprites arranged to waste as few blank tiles as possible
	// (SegmentizeFilledCells), falling back to a plain 4x4 tiling. Tiles run column-major within a
	// subsprite, matching InsertSprite. Returns nullopt if the content needs more than MAX_SUBSPRITES.
	std::optional<std::vector<uint8_t>> BuildFrameBitsFromCell(const std::vector<uint8_t>& sheet,
		std::size_t sheet_w, std::size_t sheet_h, int cell_x0, int cell_y0, int cell_w, int cell_h,
		const Point& origin)
	{
		const auto sample = [&](int cx, int cy) -> uint8_t {
			const int sx = cell_x0 + cx;
			const int sy = cell_y0 + cy;
			if (sx < 0 || sy < 0 || sx >= static_cast<int>(sheet_w) || sy >= static_cast<int>(sheet_h))
			{
				return 0;
			}
			return sheet[static_cast<std::size_t>(sy) * sheet_w + sx];
		};

		// Non-transparent (index != 0) content bounding box, in cell-local pixels.
		int minx = cell_w, miny = cell_h, maxx = -1, maxy = -1;
		for (int cy = 0; cy < cell_h; ++cy)
		{
			for (int cx = 0; cx < cell_w; ++cx)
			{
				if (sample(cx, cy) != 0)
				{
					minx = std::min(minx, cx);
					maxx = std::max(maxx, cx);
					miny = std::min(miny, cy);
					maxy = std::max(maxy, cy);
				}
			}
		}

		SpriteFrame frame;
		std::vector<SpriteFrame::SubSprite> subs;
		if (maxx < 0)
		{
			// A wholly transparent cell still needs one subsprite to be a valid, drawable frame.
			subs.emplace_back(0, 0, 1, 1);
			frame.SetSubSprites(subs);
			return frame.GetBits(false);
		}

		// Round the content box down/up to whole 8px tiles, in origin-relative frame coordinates.
		const auto floordiv8 = [](int a) {
			return (a >= 0) ? (a / 8) : -((-a + 7) / 8);
		};
		const int tx0 = floordiv8(minx - origin.x);
		const int ty0 = floordiv8(miny - origin.y);
		const int tx1 = floordiv8(maxx - origin.x);
		const int ty1 = floordiv8(maxy - origin.y);
		const int wt = tx1 - tx0 + 1;
		const int ht = ty1 - ty0 + 1;

		// Which whole tiles actually hold pixels, so blank interior tiles can be left out of the cover.
		std::vector<std::vector<uint8_t>> filled(ht, std::vector<uint8_t>(wt, 0));
		for (int r = 0; r < ht; ++r)
		{
			for (int c = 0; c < wt; ++c)
			{
				const int base_x = origin.x + (tx0 + c) * 8;
				const int base_y = origin.y + (ty0 + r) * 8;
				bool any = false;
				for (int py = 0; py < 8 && !any; ++py)
				{
					for (int pxl = 0; pxl < 8; ++pxl)
					{
						if (sample(base_x + pxl, base_y + py) != 0)
						{
							any = true;
							break;
						}
					}
				}
				filled[r][c] = any ? 1 : 0;
			}
		}

		// Prefer the minimum-waste subsprite cover; fall back to a plain 4x4 tiling if the search
		// cannot fit the caps or is abandoned. Either way, more than 8 subsprites cannot be drawn.
		std::vector<CellRect> rects;
		if (!SegmentizeFilledCells(filled, rects))
		{
			const int cols = (wt + 3) / 4;
			const int rows = (ht + 3) / 4;
			if (static_cast<std::size_t>(cols * rows) > IMPORT_MAX_SUBSPRITES)
			{
				return std::nullopt;
			}
			rects.clear();
			for (int by = 0; by < ht; by += 4)
			{
				for (int bx = 0; bx < wt; bx += 4)
				{
					rects.push_back(CellRect{ by, bx, std::min(4, ht - by), std::min(4, wt - bx) });
				}
			}
		}
		if (rects.size() > IMPORT_MAX_SUBSPRITES)
		{
			return std::nullopt;
		}

		for (const auto& rc : rects)
		{
			subs.emplace_back((tx0 + rc.c0) * 8, (ty0 + rc.r0) * 8, rc.w, rc.h);
		}
		frame.SetSubSprites(subs); // assigns tile_idx per subsprite and sizes the (zeroed) tileset

		// Fill each tile from the sheet. Within a subsprite the tiles run column-major, so tile
		// (xi, yi) is at index tile_idx + xi*h + yi - the same order InsertSprite consumes them.
		for (const auto& s : frame.GetSubSprites())
		{
			std::size_t idx = s.tile_idx;
			for (std::size_t xi = 0; xi < s.w; ++xi)
			{
				for (std::size_t yi = 0; yi < s.h; ++yi)
				{
					auto& px = frame.GetTilePixels(static_cast<int>(idx));
					for (int py = 0; py < 8; ++py)
					{
						for (int pxl = 0; pxl < 8; ++pxl)
						{
							const int fx = s.x + static_cast<int>(xi) * 8 + pxl;
							const int fy = s.y + static_cast<int>(yi) * 8 + py;
							px[static_cast<std::size_t>(py) * 8 + pxl] = sample(fx + origin.x, fy + origin.y);
						}
					}
					++idx;
				}
			}
		}
		return frame.GetBits(false);
	}
}

std::optional<std::vector<SpriteFrame::SubSprite>> SpriteData::ComputeOptimalSubsprites(
	const std::string& frame_name)
{
	const auto it = m_frames.find(frame_name);
	if (it == m_frames.end())
	{
		return std::nullopt;
	}
	const auto frame = it->second->GetData();
	const int left = frame->GetLeft();
	const int top = frame->GetTop();
	const int w = frame->GetWidth();
	const int h = frame->GetHeight();
	if (w <= 0 || h <= 0)
	{
		return std::nullopt;
	}

	// Flatten the frame's current tiles into a raw index buffer (origin at -left,-top), then hand it
	// to the same reconstruction the sheet import uses so the subsprites are re-packed optimally.
	std::vector<uint8_t> buf(static_cast<std::size_t>(w) * h, 0);
	for (const auto& s : frame->GetSubSprites())
	{
		std::size_t idx = s.tile_idx;
		for (std::size_t xi = 0; xi < s.w; ++xi)
		{
			for (std::size_t yi = 0; yi < s.h; ++yi)
			{
				if (idx < frame->GetTileCount())
				{
					const auto& px = frame->GetTilePixels(static_cast<int>(idx));
					for (int py = 0; py < 8; ++py)
					{
						for (int pxl = 0; pxl < 8; ++pxl)
						{
							const int bx = s.x + static_cast<int>(xi) * 8 + pxl - left;
							const int by = s.y + static_cast<int>(yi) * 8 + py - top;
							if (bx >= 0 && by >= 0 && bx < w && by < h && px[static_cast<std::size_t>(py) * 8 + pxl] != 0)
							{
								buf[static_cast<std::size_t>(by) * w + bx] = px[static_cast<std::size_t>(py) * 8 + pxl];
							}
						}
					}
				}
				++idx;
			}
		}
	}

	const Point origin{ -left, -top };
	auto bits = BuildFrameBitsFromCell(buf, static_cast<std::size_t>(w), static_cast<std::size_t>(h),
		0, 0, w, h, origin);
	if (!bits)
	{
		return std::nullopt;
	}
	// Parse the packed layout back into subsprites without disturbing the real frame; the caller
	// applies them through the editor so the canvas re-derives the tiles and undo can capture it.
	SpriteFrame packed;
	packed.SetBits(*bits);
	return packed.GetSubSprites();
}

std::optional<uint8_t> SpriteData::ImportSprite(const std::string& new_name, const std::string& yaml_data,
	const std::filesystem::path& frame_dir)
{
	if (!IsValidSpriteName(new_name) || IsSpriteNameInUse(new_name))
	{
		return std::nullopt;
	}
	try
	{
		const auto root = YAML::Load(yaml_data);
		if (!root.IsMap() || root.size() != 1)
		{
			return std::nullopt;
		}
		// The single top-level key is the sprite's original name, which is also the stem the
		// matching export uses for its frame files.
		const auto entry = *root.begin();
		const auto stem = entry.first.as<std::string>();
		const auto body = entry.second;
		const auto frame_count = body["frame_count"].as<unsigned int>(0u);
		if (frame_count == 0)
		{
			return std::nullopt;
		}

		// Read every frame binary up front, so a missing file aborts before anything is
		// added rather than leaving a half-built sprite behind.
		std::vector<ByteVector> frame_bytes;
		for (unsigned int i = 0; i < frame_count; ++i)
		{
			const auto path = frame_dir / StrPrintf("%s_frm%02u.frm", stem.c_str(), i);
			if (!std::filesystem::exists(path))
			{
				return std::nullopt;
			}
			frame_bytes.push_back(ReadBytes(path));
		}
		// Likewise the metadata (animation flags, max tile count, hitbox), which throws on a value
		// the export cannot have written. A field the YAML omits takes the default below.
		const auto flags = body[ANIMATION_FLAGS_BLOCK_KEY];
		const std::optional<AnimationFlags> parsed_flags = flags
			? std::optional<AnimationFlags>(ParseAnimationFlags(flags)) : std::nullopt;
		const uint16_t parsed_max_tiles = ReadSpriteMaxTileCount(body, stem, 0);
		const Hitbox parsed_hitbox = ReadSpriteHitbox(body, stem, Hitbox());

		const auto new_sprite = static_cast<uint8_t>(m_animations.size());
		if (m_animations.size() >= MAX_SPRITES)
		{
			return std::nullopt;
		}
		m_names[new_sprite] = new_name;
		m_ids[new_name] = new_sprite;
		m_animations[new_sprite] = {};
		m_sprite_frames[new_sprite] = {};

		// Frames first, in the order the export listed them, so the animation frame indices
		// below line up. Named after the new sprite to keep the label namespace clean.
		std::vector<std::string> frame_names;
		for (unsigned int i = 0; i < frame_count; ++i)
		{
			std::string frame_name = StrPrintf("%sFrame%02u", new_name.c_str(), i);
			for (unsigned int suffix = 1; SpriteFrameExists(frame_name); ++suffix)
			{
				frame_name = StrPrintf("%sFrame%02u_%u", new_name.c_str(), i, suffix);
			}
			auto frame = SpriteFrameEntry::Create(this, frame_bytes[i], frame_name,
				std::filesystem::path(RomLabels::Sprites::SPRITE_FRAME_FILE).parent_path() / (frame_name + ".frm"));
			frame->SetSprite(new_sprite);
			m_frames[frame_name] = frame;
			m_sprite_frames[new_sprite].insert(frame_name);
			frame_names.push_back(frame_name);
		}

		// Then the animations, each a list of frame indices into the frames just created.
		unsigned int anim_index = 0;
		for (const auto& anim : body["animations"])
		{
			std::string anim_name = StrPrintf("%sAnim%02u", new_name.c_str(), anim_index++);
			for (unsigned int suffix = 1; SpriteAnimationExists(anim_name); ++suffix)
			{
				anim_name = StrPrintf("%sAnim%02u_%u", new_name.c_str(), anim_index - 1, suffix);
			}
			std::vector<std::string> frames;
			for (const auto& idx : anim.second)
			{
				const auto frame_index = idx.as<unsigned int>();
				if (frame_index < frame_names.size())
				{
					frames.push_back(frame_names[frame_index]);
				}
			}
			if (frames.empty())
			{
				frames.push_back(frame_names.front());
			}
			m_animation_frames[anim_name] = frames;
			m_animations[new_sprite].push_back(anim_name);
		}
		if (m_animations[new_sprite].empty())
		{
			// A sprite has to have at least one animation to be drawable.
			const auto anim_name = new_name + "Anim00";
			m_animation_frames[anim_name] = { frame_names.front() };
			m_animations[new_sprite].push_back(anim_name);
		}

		// Metadata: max tile count, hitbox and animation flags. Defaults keep a sprite valid when
		// the YAML omits them; the tile reservation is never allowed below the largest frame.
		std::size_t largest_frame_tiles = 1;
		for (const auto& frame_name : frame_names)
		{
			largest_frame_tiles = std::max(largest_frame_tiles, m_frames[frame_name]->GetData()->GetTileCount());
		}
		m_sprite_max_tile_count[new_sprite] = static_cast<uint16_t>(
			std::max<std::size_t>(parsed_max_tiles, largest_frame_tiles));
		m_sprite_dimensions[new_sprite] = { parsed_hitbox.base, parsed_hitbox.height };

		if (parsed_flags && !parsed_flags->IsDefault())
		{
			m_sprite_animation_flags[new_sprite] = *parsed_flags;
		}

		// Restore which frames were stored compressed.
		for (const auto& idx : body["compressed_frames"])
		{
			const auto frame_index = idx.as<unsigned int>();
			if (frame_index < frame_names.size())
			{
				m_frames[frame_names[frame_index]]->GetData()->SetCompressed(true);
			}
		}
		return new_sprite;
	}
	catch (const std::exception&)
	{
	}
	return std::nullopt;
}

void SpriteData::PopulateSpriteFromSheet(uint8_t id, const std::string& prefix,
	const SpriteSheetContent& content)
{
	// Frames first, in grid order, so the animation frame indices below line up. Named after the
	// sprite to keep the label namespace tidy.
	std::vector<std::string> frame_names;
	for (std::size_t i = 0; i < content.frame_bytes.size(); ++i)
	{
		std::string frame_name = StrPrintf("%sFrame%02u", prefix.c_str(), static_cast<unsigned int>(i));
		for (unsigned int suffix = 1; SpriteFrameExists(frame_name); ++suffix)
		{
			frame_name = StrPrintf("%sFrame%02u_%u", prefix.c_str(), static_cast<unsigned int>(i), suffix);
		}
		auto frame = SpriteFrameEntry::Create(this, content.frame_bytes[i], frame_name,
			std::filesystem::path(RomLabels::Sprites::SPRITE_FRAME_FILE).parent_path() / (frame_name + ".frm"));
		frame->SetSprite(id);
		m_frames[frame_name] = frame;
		m_sprite_frames[id].insert(frame_name);
		frame_names.push_back(frame_name);
	}

	// Animations from the metadata block if present; otherwise a single animation that walks every
	// frame, so the sprite is drawable and each frame is reachable.
	unsigned int anim_index = 0;
	for (const auto& indices : content.animations)
	{
		std::string anim_name = StrPrintf("%sAnim%02u", prefix.c_str(), anim_index++);
		for (unsigned int suffix = 1; SpriteAnimationExists(anim_name); ++suffix)
		{
			anim_name = StrPrintf("%sAnim%02u_%u", prefix.c_str(), anim_index - 1, suffix);
		}
		std::vector<std::string> frames;
		for (const int idx : indices)
		{
			if (idx >= 0 && idx < static_cast<int>(frame_names.size()))
			{
				frames.push_back(frame_names[idx]);
			}
		}
		if (frames.empty())
		{
			frames.push_back(frame_names.front());
		}
		m_animation_frames[anim_name] = frames;
		m_animations[id].push_back(anim_name);
	}
	if (m_animations[id].empty())
	{
		const auto anim_name = prefix + "Anim00";
		m_animation_frames[anim_name] = frame_names;
		m_animations[id].push_back(anim_name);
	}

	// Metadata: keep the reservation at least as large as the biggest frame, then let the YAML raise
	// it, and restore hitbox / animation flags when the block carried them.
	std::size_t largest_frame_tiles = 1;
	for (const auto& frame_name : frame_names)
	{
		largest_frame_tiles = std::max(largest_frame_tiles, m_frames[frame_name]->GetData()->GetTileCount());
	}
	m_sprite_max_tile_count[id] = static_cast<uint16_t>(
		std::max<std::size_t>(content.max_tile_count, largest_frame_tiles));
	// A sprite must always have a dimensions entry: GetSpriteHitbox indexes the map directly, so a
	// missing entry is undefined behaviour. Default to a zero hitbox (as AddSprite does) when the
	// source carried none.
	m_sprite_dimensions[id] = content.has_hitbox
		? std::array<uint8_t, 2>{ content.hitbox_base, content.hitbox_height }
		: std::array<uint8_t, 2>{ 0, 0 };
	if (content.has_flags)
	{
		m_sprite_animation_flags[id] = content.flags;
	}
}

bool SpriteData::ReadSpriteSheetInfo(const std::filesystem::path& yaml_path, SpriteSheetInfo& out)
{
	if (!std::filesystem::exists(yaml_path))
	{
		return false;
	}
	try
	{
		const auto bytes = ReadBytes(yaml_path);
		return ReadSpriteSheetInfoText(std::string(bytes.begin(), bytes.end()), out);
	}
	catch (const std::exception&)
	{
		return false;
	}
}

bool SpriteData::ReadSpriteSheetInfoText(const std::string& yaml, SpriteSheetInfo& out)
{
	try
	{
		const auto root = YAML::Load(yaml);
		const auto sheet = root["spritesheet"];
		if (!sheet || !sheet.IsMap())
		{
			return false;
		}
		const int columns = sheet["columns"].as<int>(0);
		const int rows = sheet["rows"].as<int>(0);
		out.cell_width = sheet["cell_width"].as<int>(0);
		out.cell_height = sheet["cell_height"].as<int>(0);
		if (sheet["origin"] && sheet["origin"].IsSequence() && sheet["origin"].size() == 2)
		{
			out.origin_x = sheet["origin"][0].as<int>(0);
			out.origin_y = sheet["origin"][1].as<int>(0);
		}
		const auto body = FindMetadataBlock(root, "sprite_id");
		// Prefer the metadata block's frame count; fall back to a full grid.
		int frame_count = (body && body.IsMap()) ? body["frame_count"].as<int>(0) : 0;
		if (frame_count <= 0)
		{
			if (columns <= 0 || rows <= 0 || columns > 65535 / rows) return false;
			frame_count = columns * rows;
		}
		out.frame_count = frame_count;

		if (body && body.IsMap())
		{
			if (body["animations"])
			{
				for (const auto& anim : body["animations"])
				{
					out.animation_names.push_back(anim.first.as<std::string>(""));
					std::vector<int> indices;
					for (const auto& idx : anim.second)
					{
						indices.push_back(idx.as<int>(-1));
					}
					out.animations.push_back(std::move(indices));
				}
			}
			// Read as ApplySpriteMetadataYaml reads them, so a value it refuses fails here too.
			const std::string where = "sprite";
			out.max_tile_count = ReadSpriteMaxTileCount(body, where, 0);
			if (body[HITBOX_KEY])
			{
				const auto hitbox = ReadSpriteHitbox(body, where, Hitbox());
				out.has_hitbox = true;
				out.hitbox_base = hitbox.base;
				out.hitbox_height = hitbox.height;
			}
			if (body[ANIMATION_FLAGS_BLOCK_KEY])
			{
				const auto af = ParseAnimationFlags(body[ANIMATION_FLAGS_BLOCK_KEY]);
				if (!af.IsDefault())
				{
					out.has_flags = true;
					out.flags = af;
				}
			}
		}
		out.found = out.cell_width > 0 && out.cell_height > 0;
		return out.found;
	}
	catch (const std::exception&)
	{
	}
	return false;
}

bool SpriteData::BuildSheetContentFromPixels(const std::vector<uint8_t>& pixels, int img_width,
	int img_height, int cell_width, int cell_height, int frame_count, const Point& origin,
	const SpriteSheetInfo& info, SpriteSheetContent& out, SpriteSheetImportResult& result) const
{
	if (cell_width <= 0 || cell_height <= 0 || img_width <= 0 || img_height <= 0)
	{
		result = SpriteSheetImportResult::PngWrongSize;
		return false;
	}
	const int columns = img_width / cell_width;
	if (columns <= 0 || frame_count <= 0)
	{
		result = SpriteSheetImportResult::NoFrames;
		return false;
	}

	// Cut every requested cell to a frame up front, so a too-complex cell aborts before anything is
	// touched. Row-major, matching the export and the dialog's preview grid.
	out.frame_bytes.clear();
	out.frame_bytes.reserve(frame_count);
	for (int i = 0; i < frame_count; ++i)
	{
		const int col = i % columns;
		const int row = i / columns;
		auto bits = BuildFrameBitsFromCell(pixels, static_cast<std::size_t>(img_width),
			static_cast<std::size_t>(img_height), col * cell_width, row * cell_height,
			cell_width, cell_height, origin);
		if (!bits)
		{
			result = SpriteSheetImportResult::FrameTooComplex;
			return false;
		}
		out.frame_bytes.push_back(std::move(*bits));
	}

	// Restore the animations and metadata from the YAML when one was read; otherwise the sprite gets
	// a single all-frames animation and a zero hitbox (PopulateSpriteFromSheet's defaults).
	if (info.found)
	{
		out.animations = info.animations;
		out.max_tile_count = info.max_tile_count;
		out.has_hitbox = info.has_hitbox;
		out.hitbox_base = info.hitbox_base;
		out.hitbox_height = info.hitbox_height;
		out.has_flags = info.has_flags;
		out.flags = info.flags;
	}
	return true;
}

std::optional<uint8_t> SpriteData::ImportSpriteSheetPixels(const std::string& new_name,
	const std::vector<uint8_t>& pixels, int img_width, int img_height,
	int cell_width, int cell_height, int frame_count, const Point& origin,
	const SpriteSheetInfo& info, SpriteSheetImportResult& result)
{
	result = SpriteSheetImportResult::YamlInvalid;
	if (!IsValidSpriteName(new_name) || IsSpriteNameInUse(new_name))
	{
		result = SpriteSheetImportResult::BadName;
		return std::nullopt;
	}
	SpriteSheetContent content;
	if (!BuildSheetContentFromPixels(pixels, img_width, img_height, cell_width, cell_height,
		frame_count, origin, info, content, result))
	{
		return std::nullopt;
	}
	if (m_animations.size() >= MAX_SPRITES)
	{
		result = SpriteSheetImportResult::IdSpaceFull;
		return std::nullopt;
	}
	const auto new_sprite = static_cast<uint8_t>(m_animations.size());
	m_names[new_sprite] = new_name;
	m_ids[new_name] = new_sprite;
	m_animations[new_sprite] = {};
	m_sprite_frames[new_sprite] = {};
	PopulateSpriteFromSheet(new_sprite, new_name, content);
	result = SpriteSheetImportResult::Success;
	return new_sprite;
}

bool SpriteData::ImportSpriteSheetIntoExistingPixels(uint8_t id, const std::vector<uint8_t>& pixels,
	int img_width, int img_height, int cell_width, int cell_height, int frame_count,
	const Point& origin, const SpriteSheetInfo& info, SpriteSheetImportResult& result)
{
	result = SpriteSheetImportResult::YamlInvalid;
	if (!IsSprite(id))
	{
		result = SpriteSheetImportResult::BadName;
		return false;
	}
	SpriteSheetContent content;
	if (!BuildSheetContentFromPixels(pixels, img_width, img_height, cell_width, cell_height,
		frame_count, origin, info, content, result))
	{
		return false;
	}
	// Tear the sprite's current frames and animations down, then rebuild - keeping its id, name,
	// display label and entity links (all keyed elsewhere).
	for (const auto& frame_name : m_sprite_frames[id])
	{
		m_frames.erase(frame_name);
	}
	m_sprite_frames[id].clear();
	for (const auto& anim_name : m_animations[id])
	{
		m_animation_frames.erase(anim_name);
	}
	m_animations[id].clear();
	PopulateSpriteFromSheet(id, GetSpriteName(id), content);
	result = SpriteSheetImportResult::Success;
	return true;
}

bool SpriteData::ApplySpriteMetadataYaml(uint8_t id, const std::string& yaml_data, std::string* error)
{
	const auto fail = [&](const std::string& reason)
	{
		if (error)
		{
			*error = reason;
		}
		return false;
	};
	if (!IsSprite(id))
	{
		return fail("There is no sprite " + std::to_string(id) + '.');
	}
	try
	{
		const auto body = FindMetadataBlock(YAML::Load(yaml_data), SPRITE_ID_KEY);
		if (!body || !body.IsMap())
		{
			return fail(std::string("No block holds a ") + SPRITE_ID_KEY + '.');
		}
		const std::string where = GetSpriteName(id);
		CheckMetadataKeys(body, where, { SPRITE_ID_KEY, FRAME_WIDTH_KEY, FRAME_HEIGHT_KEY, FRAME_COUNT_KEY,
			ORIGIN_KEY, HITBOX_KEY, MAX_TILE_COUNT_KEY, COMPRESSED_FRAMES_KEY, FRAME_PIECES_KEY, ANIMATION_FLAGS_BLOCK_KEY, ANIMATIONS_KEY });
		const auto field = [&](const char* key) { return where + '.' + key; };
		ReadMetadataInt(body[SPRITE_ID_KEY], field(SPRITE_ID_KEY), 0, 0xFF);
		// Read everything before changing anything.
		const auto max_tiles = ReadSpriteMaxTileCount(body, where, GetSpriteMaxTileCount(id));
		const auto hitbox = ReadSpriteHitbox(body, where, GetSpriteHitbox(id));
		auto flags = GetSpriteAnimationFlags(id);
		if (body[ANIMATION_FLAGS_BLOCK_KEY])
		{
			flags = ParseAnimationFlags(body[ANIMATION_FLAGS_BLOCK_KEY], flags);
		}
		// Only what differs is set, so applying a sprite's own metadata leaves it unmodified.
		if (max_tiles != GetSpriteMaxTileCount(id))
		{
			SetSpriteMaxTileCount(id, max_tiles);
		}
		const auto current_hitbox = GetSpriteHitbox(id);
		if (hitbox.base != current_hitbox.base || hitbox.height != current_hitbox.height)
		{
			SetSpriteHitbox(id, hitbox);
		}
		if (flags != GetSpriteAnimationFlags(id))
		{
			SetSpriteAnimationFlags(id, flags);
		}
		return true;
	}
	catch (const std::exception& e)
	{
		return fail(e.what());
	}
}

bool SpriteData::ApplyEntityMetadataYaml(uint8_t id, const std::string& yaml_data, std::shared_ptr<StringData> sd,
	std::string* error)
{
	const auto fail = [&](const std::string& reason)
	{
		if (error)
		{
			*error = reason;
		}
		return false;
	};
	if (!IsEntity(id))
	{
		return fail("There is no entity " + std::to_string(id) + '.');
	}
	try
	{
		const auto root = YAML::Load(yaml_data);
		const auto body = FindMetadataBlock(root, ENTITY_ID_KEY);
		if (!body || !body.IsMap())
		{
			return fail(std::string("No block holds an ") + ENTITY_ID_KEY + '.');
		}
		std::string where = wstr_to_utf8(GetEntityDisplayName(id));
		for (const auto& entry : root)
		{
			if (entry.second.IsMap() && entry.second[ENTITY_ID_KEY] && entry.first.IsScalar())
			{
				where = entry.first.Scalar();
				break;
			}
		}
		const auto change = ReadEntityMetadata(*this, id, body, false, sd != nullptr, where);
		ApplyEntityMetadataChange(*this, change, sd.get());
		return true;
	}
	catch (const std::exception& e)
	{
		return fail(e.what());
	}
}

bool SpriteData::ApplyEntitiesMetadataYaml(const std::string& yaml_data, std::shared_ptr<StringData> sd, std::string* error)
{
	const auto fail = [&](const std::string& reason)
	{
		if (error)
		{
			*error = reason;
		}
		return false;
	};
	if (!sd)
	{
		return fail("The entity metadata needs the string data, which holds the talk sounds.");
	}
	std::vector<EntityMetadataChange> changes;
	try
	{
		const auto root = YAML::Load(yaml_data);
		CheckMetadataKeys(root, "The entity metadata", { ENTITIES_KEY });
		const auto entities = root[ENTITIES_KEY];
		if (!entities || !entities.IsSequence())
		{
			return fail(std::string("The entity metadata's '") + ENTITIES_KEY + "' must be a sequence of entity blocks.");
		}
		std::map<uint8_t, std::size_t> seen;
		for (std::size_t i = 0; i < entities.size(); ++i)
		{
			const auto element = entities[i];
			std::string where = std::string(ENTITIES_KEY) + '[' + std::to_string(i) + ']';
			if (!element.IsMap() || element.size() != 1 || !element.begin()->first.IsScalar())
			{
				return fail(where + " must be one entity block: a map with one key, the entity's name.");
			}
			where += " (" + element.begin()->first.Scalar() + ')';
			const auto body = element.begin()->second;
			if (!body.IsMap() || !body[ENTITY_ID_KEY])
			{
				return fail(where + " lacks '" + ENTITY_ID_KEY + "'.");
			}
			const auto id = static_cast<uint8_t>(ReadMetadataInt(body[ENTITY_ID_KEY], where + '.' + ENTITY_ID_KEY, 0, 0xFF));
			if (!IsEntity(id))
			{
				return fail(where + ": there is no entity " + std::to_string(id) + " (only existing entities can be given).");
			}
			const auto [it, added] = seen.emplace(id, i);
			if (!added)
			{
				return fail(where + ": entity " + std::to_string(id) + " is already given by " + ENTITIES_KEY + '[' +
					std::to_string(it->second) + "].");
			}
			changes.push_back(ReadEntityMetadata(*this, id, body, true, true, where));
		}
	}
	catch (const std::exception& e)
	{
		return fail(e.what());
	}
	for (const auto& change : changes)
	{
		ApplyEntityMetadataChange(*this, change, sd.get());
	}
	return true;
}

bool SpriteData::IsEntity(uint8_t id) const
{
	return (m_sprite_to_entity_lookup.find(id) != m_sprite_to_entity_lookup.cend());
}

bool SpriteData::IsSprite(uint8_t id) const
{
	return (m_names.find(id) != m_names.cend());;
}

bool SpriteData::IsItem(uint8_t sprite_id) const
{
	auto entities = GetEntitiesFromSprite(sprite_id);
	// A sprite is an item only when every entity that draws it is an item - and only if some entity
	// does. Without the emptiness guard std::all_of is vacuously true, so a sprite no entity uses
	// (e.g. a freshly imported one) would be mistaken for an item and treated as a single, static
	// frame - which stops its animation preview from ever advancing.
	return !entities.empty() &&
		std::all_of(entities.cbegin(), entities.cend(), [this](const auto& e) { return IsEntityItem(e); });
}

bool SpriteData::IsEntityItem(uint8_t entity_id) const
{
	return entity_id >= 0xC0;
}

bool SpriteData::IsEntityEnemy(uint8_t entity_id) const
{
	return m_enemy_stats.count(entity_id) > 0;
}

bool SpriteData::HasFrontAndBack(uint8_t entity_id) const
{
	auto sprite_id = GetSpriteFromEntity(entity_id);
	return !IsItem(sprite_id) && GetSpriteAnimationCount(sprite_id) > 1;
}

bool SpriteData::CanRotate(uint8_t id) const
{
	if (m_sprite_animation_flags.count(id) > 0)
	{
		return !m_sprite_animation_flags.at(id).do_not_rotate;
	}
	else
	{
		return true;
	}
}

std::string SpriteData::GetSpriteName(uint8_t id) const
{
	assert(m_names.find(id) != m_names.cend());
	return m_names.find(id)->second;
}

uint8_t SpriteData::GetSpriteId(const std::string& name) const
{
	assert(m_ids.find(name) != m_ids.cend());
	return m_ids.find(name)->second;
}

uint32_t SpriteData::GetSpriteAnimationCount(uint8_t id) const
{
	assert(m_animations.find(id) != m_animations.cend());
	return static_cast<uint32_t>(m_animations.find(id)->second.size());
}

std::vector<std::string> SpriteData::GetSpriteAnimations(uint8_t id) const
{
	assert(m_animations.find(id) != m_animations.cend());
	return m_animations.find(id)->second;
}

std::vector<std::string> SpriteData::GetSpriteAnimations(const std::string& name) const
{
	auto id = GetSpriteId(name);
	assert(m_animations.find(id) != m_animations.cend());
	return m_animations.find(id)->second;
}

uint32_t SpriteData::GetSpriteFrameCount(uint8_t id) const
{
	assert(m_sprite_frames.find(id) != m_sprite_frames.cend());
	return static_cast<uint32_t>(m_sprite_frames.find(id)->second.size());
}

std::vector<std::string> SpriteData::GetSpriteFrames(uint8_t id) const
{
	assert(m_sprite_frames.find(id) != m_sprite_frames.cend());
	const auto& result = m_sprite_frames.find(id)->second;
	return std::vector<std::string> (result.cbegin(), result.cend());
}

std::vector<std::string> SpriteData::GetSpriteFrames(const std::string& name) const
{
	return GetSpriteFrames(GetSpriteId(name));
}

int SpriteData::GetSpriteFrameId(uint8_t sprite_id, const std::string& name) const
{
	auto frames = GetSpriteFrames(sprite_id);
	for (int i = 0; i < static_cast<int>(frames.size()); ++i)
	{
		if (frames[i] == name)
		{
			return i;
		}
	}
	return -1;
}

std::pair<int, int> SpriteData::GetItemPose(uint8_t id) const
{
	const int item = id - FIRST_ITEM_ENTITY;
	if (m_spawn_rules)
	{
		// The rule InitialiseSprites applies, read from its code.
		const auto& r = *m_spawn_rules;
		return { (item & r.item_animation_mask) >> r.item_animation_shift, item & r.item_frame_mask };
	}
	// The stock rule, for code that was not recognised.
	return { (item >> 3) & 7, item & 7 };
}

int SpriteData::GetDefaultEntityAnimationId(uint8_t id) const
{
	if (IsEntityItem(id))
	{
		// Item
		return GetItemPose(id).first;
	}
	else
	{
		uint8_t spr_id = GetSpriteFromEntity(id);
		return GetSpriteAnimationCount(spr_id) > 1 ? 1 : 0;
	}
}

int SpriteData::GetDefaultEntityFrameId(uint8_t id) const
{
	if (IsEntityItem(id))
	{
		// Item
		return GetItemPose(id).second;
	}
	else
	{
		return 0;
	}
}

int SpriteData::GetDefaultAbsFrameId(uint8_t ent_id) const
{
	if (IsEntityItem(ent_id))
	{
		// Item: the frame its pose selects, counted as the sprite's frames are.
		const uint8_t spr_id = GetSpriteFromEntity(ent_id);
		const auto pose = GetItemPose(ent_id);
		const auto anims = m_animations.find(spr_id);
		const auto frames = m_sprite_frames.find(spr_id);
		if (anims == m_animations.cend() || frames == m_sprite_frames.cend() || pose.first >= static_cast<int>(anims->second.size()))
		{
			return -1;
		}
		const auto anim_frames = m_animation_frames.find(anims->second[pose.first]);
		if (anim_frames == m_animation_frames.cend() || pose.second >= static_cast<int>(anim_frames->second.size()))
		{
			return -1;
		}
		const auto frame = frames->second.find(anim_frames->second[pose.second]);
		return frame == frames->second.cend() ? -1 : static_cast<int>(std::distance(frames->second.cbegin(), frame));
	}
	else
	{
		uint8_t spr_id = GetSpriteFromEntity(ent_id);
		const auto& anim_ids = m_animations.at(spr_id);
		const std::string& frame_name = (anim_ids.size() > 1UL) ? m_animation_frames.at(anim_ids[1])[0] : m_animation_frames.at(anim_ids[0])[0];
		const auto& frames = m_sprite_frames.at(spr_id);
		return static_cast<int>(std::distance(frames.cbegin(), frames.find(frame_name)));
	}
}

std::shared_ptr<SpriteFrameEntry> SpriteData::GetDefaultEntityFrame(uint8_t id) const
{
	uint8_t spr_id = GetSpriteFromEntity(id);
	if (IsEntityItem(id))
	{
		// Item
		const auto pose = GetItemPose(id);
		return GetSpriteFrame(spr_id, static_cast<uint8_t>(pose.first), static_cast<uint8_t>(pose.second));
	}
	else
	{
		if (GetSpriteAnimationCount(spr_id) > 1)
		{
			return GetSpriteFrame(spr_id, 1, 0);
		}
		else
		{
			return GetSpriteFrame(spr_id, 0, 0);
		}
	}
	
}

std::shared_ptr<SpriteFrameEntry> SpriteData::GetSpriteFrame(const std::string& name) const
{
	assert(m_frames.find(name) != m_frames.cend());
	return m_frames.find(name)->second;
}

std::shared_ptr<SpriteFrameEntry> SpriteData::GetSpriteFrame(uint8_t id, uint8_t frame) const
{
	assert(m_sprite_frames.find(id) != m_sprite_frames.cend());
	assert(m_sprite_frames.find(id)->second.size() > frame);
	auto it = m_sprite_frames.find(id)->second.cbegin();
	std::advance(it, frame);
	assert(m_frames.find(*it) != m_frames.cend());
	return m_frames.find(*it)->second;
}

std::shared_ptr<SpriteFrameEntry> SpriteData::GetSpriteFrame(uint8_t id, uint8_t anim, uint8_t frame) const
{
	if (m_animations.find(id) == m_animations.cend())
	{
		return nullptr;
	}
	if (anim >= m_animations.find(id)->second.size())
	{
		return nullptr;
	}
	const auto& name = m_animations.find(id)->second[anim];
	return GetSpriteFrame(name, frame);
}

std::shared_ptr<SpriteFrameEntry> SpriteData::GetSpriteFrame(const std::string& anim_name, uint8_t frame) const
{
	if (m_animation_frames.find(anim_name) == m_animation_frames.cend())
	{
		return nullptr;
	}
	if (frame >= m_animation_frames.find(anim_name)->second.size())
	{
		return nullptr;
	}
	const auto& name = m_animation_frames.find(anim_name)->second[frame];
	if (m_frames.find(name) == m_frames.cend())
	{
		return nullptr;
	}
	return m_frames.find(name)->second;
}

uint32_t SpriteData::GetSpriteAnimationFrameCount(uint8_t id, uint8_t anim_id) const
{
	if (IsItem(id))
	{
		return 1;
	}
	else
	{
		return static_cast<uint32_t>(GetSpriteAnimationFrames(id, anim_id).size());
	}
}

uint32_t SpriteData::GetSpriteAnimationFrameCount(const std::string& name) const
{
	assert(m_animation_frames.find(name) != m_animation_frames.cend());
	return static_cast<uint32_t>(m_animation_frames.find(name)->second.size());
}

std::vector<std::string> SpriteData::GetSpriteAnimationFrames(uint8_t id, uint8_t anim_id) const
{
	assert(m_animations.find(id) != m_animations.cend());
	assert(m_animations.find(id)->second.size() > anim_id);
	const auto& name = m_animations.find(id)->second[anim_id];
	return GetSpriteAnimationFrames(name);
}

std::vector<std::string> SpriteData::GetSpriteAnimationFrames(const std::string& anim) const
{
	assert(m_animation_frames.find(anim) != m_animation_frames.cend());
	return m_animation_frames.find(anim)->second;
}

std::vector<std::string> SpriteData::GetSpriteAnimationFrames(const std::string& name, uint8_t anim_id) const
{
	auto id = GetSpriteId(name);
	return GetSpriteAnimationFrames(id, anim_id);
}

SpriteData::AnimationFlags SpriteData::GetSpriteAnimationFlags(uint8_t id) const
{
	if (m_sprite_animation_flags.count(id) > 0)
	{
		return m_sprite_animation_flags.at(id);
	}
	return AnimationFlags();
}

void SpriteData::SetSpriteAnimationFlags(uint8_t id, const AnimationFlags& flags)
{
	if (flags.IsDefault())
	{
		if (m_sprite_animation_flags.count(id) > 0)
		{
			m_sprite_animation_flags.erase(id);
		}
	}
	else
	{
		m_sprite_animation_flags[id] = flags;
	}
}

uint16_t SpriteData::GetSpriteMaxTileCount(uint8_t id) const
{
	if (m_sprite_max_tile_count.count(id) > 0)
	{
		return m_sprite_max_tile_count.at(id);
	}
	else
	{
		return 0;
	}
}

void SpriteData::SetSpriteMaxTileCount(uint8_t id, uint16_t val)
{
	m_sprite_max_tile_count[id] = val;
}

std::vector<Entity> SpriteData::GetRoomEntities(uint16_t room) const
{
	auto it = m_room_entities.find(room);
	if (it == m_room_entities.cend())
	{
		return std::vector<Entity>();
	}
	else
	{
		return it->second;
	}
}

void SpriteData::SetRoomEntities(uint16_t room, const std::vector<Entity>& entities)
{
	// Writing back an unchanged list has to be a no-op. Rooms with no entities have no
	// entry at all, so storing an empty vector for one would insert a new element and
	// leave the project looking modified without anything having been edited.
	const auto existing = m_room_entities.find(room);
	if (existing == m_room_entities.cend() ? entities.empty() : existing->second == entities)
	{
		return;
	}
	m_room_entities[room] = entities;
}

std::size_t SpriteData::GetRoomEntityTableSize() const
{
	return m_room_entity_table_size;
}

void SpriteData::SetRoomEntityTableSize(std::size_t rooms)
{
	m_room_entity_table_size = rooms;
}

void SpriteData::RemapRooms(const RoomIndexMap& mapping)
{
	if (!IsValidRoomRenumbering(mapping))
	{
		return;
	}
	RemapRoomKeys(mapping, m_room_entities);
	RemapRoomRecords(mapping, m_sprite_visibility_flags, { &EntityFlag::room });
	RemapRoomRecords(mapping, m_one_time_event_flags, { &OneTimeEventFlag::room });
	RemapRoomRecords(mapping, m_room_clear_flags, { &RoomClearFlag::room });
	RemapRoomRecords(mapping, m_locked_door_flags, { &RoomClearFlag::room });
	RemapRoomRecords(mapping, m_permanent_switch_flags, { &RoomClearFlag::room });
	RemapRoomRecords(mapping, m_sacred_tree_flags, { &SacredTreeFlag::room });
	// The item limit's room is an operand: like a room constant naming a deleted room, it is
	// reset to room 0 rather than removed.
	if (m_spawn_rules && m_spawn_rules->item_limit_exempt_room < mapping.size())
	{
		const auto room = m_spawn_rules->item_limit_exempt_room;
		m_spawn_rules->item_limit_exempt_room = IsRoomDeleted(mapping, room) ? 0 : RemapRoom(mapping, room);
	}
	// The entity offset table is sized by room count, so it shrinks with the room list.
	const auto deleted = CountDeletedRooms(mapping);
	if (deleted > 0 && m_room_entity_table_size >= deleted)
	{
		m_room_entity_table_size -= deleted;
	}
}

std::vector<EntityFlag> SpriteData::GetEntityVisibilityFlagsForRoom(uint16_t room)
{
	return GetFlagsForRoom(room, m_sprite_visibility_flags);
}

void SpriteData::SetEntityVisibilityFlagsForRoom(uint16_t room, const std::vector<EntityFlag>& data)
{
	SetFlagsForRoom(room, data, m_sprite_visibility_flags);
}

std::vector<OneTimeEventFlag> SpriteData::GetOneTimeEventFlagsForRoom(uint16_t room)
{
	return GetFlagsForRoom(room, m_one_time_event_flags);
}

void SpriteData::SetOneTimeEventFlagsForRoom(uint16_t room, const std::vector<OneTimeEventFlag>& data)
{
	SetFlagsForRoom(room, data, m_one_time_event_flags);
}

std::vector<RoomClearFlag> SpriteData::GetMultipleEntityHideFlagsForRoom(uint16_t room)
{
	return GetFlagsForRoom(room, m_room_clear_flags);
}

void SpriteData::SetMultipleEntityHideFlagsForRoom(uint16_t room, const std::vector<RoomClearFlag>& data)
{
	SetFlagsForRoom(room, data, m_room_clear_flags);
}

std::vector<RoomClearFlag> SpriteData::GetLockedDoorFlagsForRoom(uint16_t room)
{
	return GetFlagsForRoom(room, m_locked_door_flags);
}

void SpriteData::SetLockedDoorFlagsForRoom(uint16_t room, const std::vector<RoomClearFlag>& data)
{
	SetFlagsForRoom(room, data, m_locked_door_flags);
}

std::vector<RoomClearFlag> SpriteData::GetPermanentSwitchFlagsForRoom(uint16_t room)
{
	return GetFlagsForRoom(room, m_permanent_switch_flags);
}

void SpriteData::SetPermanentSwitchFlagsForRoom(uint16_t room, const std::vector<RoomClearFlag>& data)
{
	SetFlagsForRoom(room, data, m_permanent_switch_flags);
}

std::vector<SacredTreeFlag> SpriteData::GetSacredTreeFlagsForRoom(uint16_t room)
{
	return GetFlagsForRoom(room, m_sacred_tree_flags);
}

void SpriteData::SetSacredTreeFlagsForRoom(uint16_t room, const std::vector<SacredTreeFlag>& data)
{
	SetFlagsForRoom(room, data, m_sacred_tree_flags);
}

const std::map<std::string, std::shared_ptr<PaletteEntry>>& SpriteData::GetAllPalettes() const
{
	return m_palettes_by_name;
}

std::shared_ptr<PaletteEntry> SpriteData::GetPalette(const std::string& name) const
{
	assert(m_palettes_by_name.find(name) != m_palettes_by_name.end());
	return m_palettes_by_name.find(name)->second;
}

std::shared_ptr<Palette> SpriteData::GetSpritePalette(int lo, int hi) const
{
	std::vector<std::shared_ptr<Palette>> pals;

	if (lo >= 0)
	{
		pals.push_back(m_lo_palettes.at(lo)->GetData());
	}
	if (hi >= 0)
	{
		pals.push_back(m_hi_palettes.at(hi)->GetData());
	}

	return std::make_shared<Palette>(pals);
}

std::shared_ptr<Palette> SpriteData::GetEntityPalette(uint8_t idx) const
{
	int lo = -1;
	int hi = -1;

	if (m_lo_palette_lookup.find(idx) != m_lo_palette_lookup.cend())
	{
		lo = m_lo_palette_lookup.find(idx)->second->GetIndex();
	}
	if (m_hi_palette_lookup.find(idx) != m_hi_palette_lookup.cend())
	{
		hi = m_hi_palette_lookup.find(idx)->second->GetIndex();
	}

	return GetSpritePalette(lo, hi);
}

void SpriteData::SetEntityPalette(uint8_t entity, int lo, int hi)
{
	if (lo == -1)
	{
		m_lo_palette_lookup.erase(entity);
	}
	else if (lo < static_cast<int>(m_lo_palettes.size()))
	{
		m_lo_palette_lookup[entity] = m_lo_palettes[lo];
	}
	if (hi == -1)
	{
		m_hi_palette_lookup.erase(entity);
	}
	else if (hi < static_cast<int>(m_hi_palettes.size()))
	{
		m_hi_palette_lookup[entity] = m_hi_palettes[hi];
	}
}

std::pair<int, int> SpriteData::GetEntityPaletteIdxs(uint8_t idx) const
{
	int lo = -1;
	int hi = -1;

	if (m_lo_palette_lookup.find(idx) != m_lo_palette_lookup.cend())
	{
		lo = m_lo_palette_lookup.find(idx)->second->GetIndex();
	}
	if (m_hi_palette_lookup.find(idx) != m_hi_palette_lookup.cend())
	{
		hi = m_hi_palette_lookup.find(idx)->second->GetIndex();
	}

	return { lo, hi };
}

uint8_t SpriteData::GetLoPaletteCount() const
{
	return static_cast<uint8_t>(m_lo_palettes.size());
}

std::shared_ptr<PaletteEntry> SpriteData::GetLoPalette(uint8_t idx) const
{
	assert(idx < m_lo_palettes.size());
	return m_lo_palettes[idx];
}

uint8_t SpriteData::GetHiPaletteCount() const
{
	return static_cast<uint8_t>(m_hi_palettes.size());
}

std::shared_ptr<PaletteEntry> SpriteData::GetHiPalette(uint8_t idx) const
{
	assert(idx < m_hi_palettes.size());
	return m_hi_palettes[idx];
}

bool SpriteData::IsLoPaletteUsed(uint8_t index) const
{
	return std::any_of(m_lo_palette_lookup.cbegin(), m_lo_palette_lookup.cend(),
		[index](const auto& e) { return e.second && e.second->GetIndex() == index; });
}

bool SpriteData::IsHiPaletteUsed(uint8_t index) const
{
	return std::any_of(m_hi_palette_lookup.cbegin(), m_hi_palette_lookup.cend(),
		[index](const auto& e) { return e.second && e.second->GetIndex() == index; });
}

std::vector<uint8_t> SpriteData::GetEntitiesUsingLoPalette(uint8_t index) const
{
	std::vector<uint8_t> result;
	for (const auto& e : m_lo_palette_lookup)
	{
		if (e.second && e.second->GetIndex() == index)
		{
			result.push_back(e.first);
		}
	}
	return result;
}

std::vector<uint8_t> SpriteData::GetEntitiesUsingHiPalette(uint8_t index) const
{
	std::vector<uint8_t> result;
	for (const auto& e : m_hi_palette_lookup)
	{
		if (e.second && e.second->GetIndex() == index)
		{
			result.push_back(e.first);
		}
	}
	return result;
}

std::optional<uint8_t> SpriteData::AddSpritePalette(std::vector<std::shared_ptr<PaletteEntry>>& pals,
	Palette::Type type, const std::string& name_format)
{
	if (pals.size() >= MAX_SPRITE_PALETTES)
	{
		return std::nullopt;
	}
	std::string name = StrPrintf(name_format, pals.size() + 1);
	for (unsigned int suffix = 1; m_palettes_by_name.count(name) != 0; ++suffix)
	{
		name = StrPrintf(name_format, pals.size() + 1) + "_" + std::to_string(suffix);
	}
	// Put the new file beside an existing sprite palette so it follows the project's layout.
	std::filesystem::path fpath;
	if (!pals.empty())
	{
		const std::filesystem::path sibling(pals.front()->GetFilename());
		fpath = (sibling.parent_path() / (name + sibling.extension().string()));
		fpath = std::filesystem::path(fpath.generic_string());
	}
	else
	{
		fpath = "assets_packed/sprites/palettes/" + name + ".bin";
	}
	const auto bytes = Palette(name, type).GetBytes();
	const auto entry = PaletteEntry::Create(this, bytes, name, fpath, type);
	const auto index = static_cast<uint8_t>(pals.size());
	entry->SetIndex(index);
	pals.push_back(entry);
	m_palettes_by_name.insert({ name, entry });
	return index;
}

bool SpriteData::DeleteSpritePalette(std::vector<std::shared_ptr<PaletteEntry>>& pals,
	const std::wstring& label_category, uint8_t index, bool used)
{
	if (index >= pals.size() || pals.size() <= 1 || used)
	{
		return false;
	}
	m_palettes_by_name.erase(pals[index]->GetName());
	pals.erase(pals.begin() + index);
	// Re-index the entries above the hole; the entity lookups hold pointers to these entries and
	// read their index through GetIndex(), so they follow the shift without being touched here.
	std::map<int, int> label_map;
	label_map.emplace(index, -1);
	for (std::size_t slot = index; slot < pals.size(); ++slot)
	{
		pals[slot]->SetIndex(static_cast<int>(slot));
		label_map.emplace(static_cast<int>(slot) + 1, static_cast<int>(slot));
	}
	Labels::Remap(label_category, label_map);
	return true;
}

bool SpriteData::SwapSpritePalettes(std::vector<std::shared_ptr<PaletteEntry>>& pals,
	const std::wstring& label_category, uint8_t a, uint8_t b)
{
	if (a >= pals.size() || b >= pals.size())
	{
		return false;
	}
	if (a == b)
	{
		return true;
	}
	// Swap the colours in place so both entries keep their index - every entity lookup still
	// resolves to the same slot - then swap the display labels so the moved palette's name
	// follows it.
	std::swap(*pals[a]->GetData(), *pals[b]->GetData());
	Labels::Remap(label_category, { { a, b }, { b, a } });
	return true;
}

std::optional<uint8_t> SpriteData::AddLoPalette()
{
	return AddSpritePalette(m_lo_palettes, Palette::Type::SPRITE_LOW, RomLabels::Sprites::PALETTE_LO);
}

std::optional<uint8_t> SpriteData::AddHiPalette()
{
	return AddSpritePalette(m_hi_palettes, Palette::Type::SPRITE_HIGH, RomLabels::Sprites::PALETTE_HI);
}

bool SpriteData::DeleteLoPalette(uint8_t index)
{
	return DeleteSpritePalette(m_lo_palettes, Labels::C_LOW_PALETTES, index, IsLoPaletteUsed(index));
}

bool SpriteData::DeleteHiPalette(uint8_t index)
{
	return DeleteSpritePalette(m_hi_palettes, Labels::C_HIGH_PALETTES, index, IsHiPaletteUsed(index));
}

bool SpriteData::SwapLoPalettes(uint8_t a, uint8_t b)
{
	return SwapSpritePalettes(m_lo_palettes, Labels::C_LOW_PALETTES, a, b);
}

bool SpriteData::SwapHiPalettes(uint8_t a, uint8_t b)
{
	return SwapSpritePalettes(m_hi_palettes, Labels::C_HIGH_PALETTES, a, b);
}

uint8_t SpriteData::GetProjectile1PaletteCount() const
{
	return static_cast<uint8_t>(m_projectile1_palettes.size());
}

std::shared_ptr<PaletteEntry> SpriteData::GetProjectile1Palette(uint8_t idx) const
{
	assert(idx < m_projectile1_palettes.size());
	return m_projectile1_palettes[idx];
}

uint8_t SpriteData::GetProjectile2PaletteCount() const
{
	return static_cast<uint8_t>(m_projectile2_palettes.size());
}

std::shared_ptr<PaletteEntry> SpriteData::GetProjectile2Palette(uint8_t idx) const
{
	assert(idx < m_projectile2_palettes.size());
	return m_projectile2_palettes[idx];
}

SpriteData::ItemProperties SpriteData::GetItemProperties(uint8_t entity_index) const
{
	if (IsEntityItem(entity_index))
	{
		return ItemProperties(m_item_properties[entity_index & 0x3F]);
	}
	return ItemProperties();
}

void SpriteData::SetItemProperties(uint8_t entity_index, const SpriteData::ItemProperties& props)
{
	if (IsEntityItem(entity_index))
	{
		m_item_properties[entity_index & 0x3F] = props.Pack();
	}
}

SpriteData::EnemyStats SpriteData::GetEnemyStats(uint8_t entity_index) const
{
	if (IsEntityEnemy(entity_index))
	{
		return EnemyStats(m_enemy_stats.at(entity_index));
	}
	return EnemyStats();
}

void SpriteData::SetEnemyStats(uint8_t entity_index, const EnemyStats& stats)
{
	m_enemy_stats[entity_index] = stats.Pack();
}

void SpriteData::ClearEnemyStats(uint8_t entity_index)
{
	m_enemy_stats.erase(entity_index);
}

const ByteVector& SpriteData::GetInventoryItems() const
{
	return m_inventory_items;
}

void SpriteData::SetInventoryItems(const ByteVector& data)
{
	m_inventory_items = data;
}

const ByteVector& SpriteData::GetEquipInventoryLayout() const
{
	return m_equip_inventory_layout;
}

void SpriteData::SetEquipInventoryLayout(const ByteVector& data)
{
	m_equip_inventory_layout = data;
}

const ByteVector& SpriteData::GetInputPlayback() const
{
	return m_input_playback;
}

void SpriteData::SetInputPlayback(const ByteVector& data)
{
	m_input_playback = data;
}

SpriteData::FridayAnimation::FridayAnimation(const ByteVector& bytes)
{
	auto read16 = [&bytes](std::size_t offset) -> uint16_t
	{
		return static_cast<uint16_t>((bytes[offset] << 8) | bytes[offset + 1]);
	};
	if (bytes.size() < 4)
	{
		return; // no header - treat as an empty path
	}
	start_y = read16(0);
	start_x = read16(2);
	std::size_t i = 4;
	while (i + 2 <= bytes.size())
	{
		const uint16_t steps = read16(i);
		if ((steps & 0x8000) != 0)
		{
			break; // negative word terminates the path
		}
		i += 2;
		Waypoint wp;
		wp.frames = static_cast<uint16_t>(steps + 1);
		if (i + 4 <= bytes.size())
		{
			wp.x = read16(i);
			wp.y = read16(i + 2);
		}
		i += 4;
		waypoints.push_back(wp);
	}
}

ByteVector SpriteData::FridayAnimation::Serialise() const
{
	ByteVector bytes;
	bytes.reserve(4 + waypoints.size() * 6 + 2);
	auto write16 = [&bytes](uint16_t value)
	{
		bytes.push_back(static_cast<uint8_t>((value >> 8) & 0xFF));
		bytes.push_back(static_cast<uint8_t>(value & 0xFF));
	};
	write16(start_y);
	write16(start_x);
	for (const auto& wp : waypoints)
	{
		// frames-1 is the stored step count; clamp it below 0x8000 so it never reads as the
		// negative end-of-path marker.
		const uint16_t steps = (wp.frames > 0) ? static_cast<uint16_t>((wp.frames - 1) & 0x7FFF) : 0;
		write16(steps);
		write16(wp.x);
		write16(wp.y);
	}
	write16(0xFFFF);
	return bytes;
}

std::size_t SpriteData::GetFridayAnimationCount() const
{
	return m_friday_animations.size();
}

const ByteVector& SpriteData::GetFridayAnimation(std::size_t index) const
{
	return m_friday_animations.at(index);
}

void SpriteData::SetFridayAnimation(std::size_t index, const ByteVector& data)
{
	m_friday_animations.at(index) = data;
}

SpriteData::FridayAnimation SpriteData::GetFridayAnimationPath(std::size_t index) const
{
	return FridayAnimation(m_friday_animations.at(index));
}

void SpriteData::SetFridayAnimationPath(std::size_t index, const FridayAnimation& path)
{
	m_friday_animations.at(index) = path.Serialise();
}

const std::map<std::string, uint16_t>& SpriteData::GetDamageConstants() const
{
	return m_damage_constants;
}

void SpriteData::SetDamageConstants(const std::map<std::string, uint16_t>& constants)
{
	m_damage_constants = constants;
}

uint16_t SpriteData::GetDamageConstant(const std::string& name) const
{
	auto it = m_damage_constants.find(name);
	return it == m_damage_constants.cend() ? 0 : it->second;
}

void SpriteData::SetDamageConstant(const std::string& name, uint16_t value)
{
	m_damage_constants[name] = value;
}

void SpriteData::SetDefaultDamageConstants()
{
	for (const auto& c : DAMAGE_CONSTANTS)
	{
		m_damage_constants.emplace(c.name, c.value);
	}
}

bool SpriteData::AsmLoadDamageConstants()
{
	// Start from the engine defaults so a missing file or an incomplete damage.inc still yields a
	// complete, ROM-consistent set of nine constants.
	m_damage_constants.clear();
	SetDefaultDamageConstants();
	if (!m_damage_constants_file.empty())
	{
		const auto path = GetBasePath() / m_damage_constants_file;
		if (std::filesystem::exists(path))
		{
			const auto defines = AsmFile::ParseDefines(path.string(), GetBasePath());
			for (const auto& c : DAMAGE_CONSTANTS)
			{
				auto it = defines.find(c.name);
				if (it != defines.cend())
				{
					m_damage_constants[c.name] = static_cast<uint16_t>(AsmFile::ParseValue(it->second, defines));
				}
			}
		}
	}
	m_damage_constants_orig = m_damage_constants;
	return true;
}

namespace {

// Rewrites, in the damage.inc at path, the value of each constant that differs between now and orig
// on the line defining it (NAME equ VALUE or NAME: equ VALUE, then anything), as $XXXX, keeping
// everything else byte for byte. False, writing nothing, if the file can't be read or written or a
// changed constant isn't defined on exactly one such line.
bool PatchDamageConstantsFile(const std::filesystem::path& path, const std::map<std::string, uint16_t>& now,
	const std::map<std::string, uint16_t>& orig)
{
	std::ifstream in(path, std::ios::binary);
	if (!in)
	{
		return false;
	}
	std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
	in.close();
	for (const auto& [name, value] : now)
	{
		const auto old = orig.find(name);
		if (old != orig.cend() && old->second == value)
		{
			continue;
		}
		// The line: the name at its start, an optional colon, blanks, equ, blanks, the value's token
		std::size_t found = std::string::npos;
		int count = 0;
		std::size_t value_begin = 0, value_end = 0;
		for (std::size_t line = 0; line < text.size();)
		{
			const std::size_t end = std::min(text.find('\n', line), text.size());
			std::size_t at = line;
			if (text.compare(at, name.size(), name) == 0)
			{
				at += name.size();
				if (at < end && text[at] == ':')
				{
					++at;
				}
				const std::size_t blanks = at;
				while (at < end && (text[at] == ' ' || text[at] == '\t'))
				{
					++at;
				}
				if (at > blanks && text.compare(at, 3, "equ") == 0 && at + 3 < end && (text[at + 3] == ' ' || text[at + 3] == '\t'))
				{
					at += 3;
					while (at < end && (text[at] == ' ' || text[at] == '\t'))
					{
						++at;
					}
					std::size_t token = at;
					while (token < end && text[token] != ' ' && text[token] != '\t' && text[token] != ';' && text[token] != '\r')
					{
						++token;
					}
					if (token > at)
					{
						++count;
						found = line;
						value_begin = at;
						value_end = token;
					}
				}
			}
			line = end + 1;
		}
		if (count != 1 || found == std::string::npos)
		{
			return false;
		}
		char hex[8];
		std::snprintf(hex, sizeof(hex), "$%04X", value);
		text.replace(value_begin, value_end - value_begin, hex);
	}
	std::ofstream out(path, std::ios::binary | std::ios::trunc);
	out << text;
	return static_cast<bool>(out);
}

} // namespace

bool SpriteData::AsmSaveDamageConstants(const std::filesystem::path& dir)
{
	// ROM-loaded projects never had an include file; do not fabricate one - the ROM tables are the
	// authority in that case (they are patched directly by RomPrepareInjectSpriteData).
	if (m_damage_constants_file.empty())
	{
		return true;
	}
	// Unchanged, the file is left as it is; changed, only the changed constants' values are
	// rewritten, in place, when the file defines each of them on a line of its own (NAME equ VALUE,
	// with or without a colon): the rest of the file is kept byte for byte
	if (m_damage_constants == m_damage_constants_orig && std::filesystem::exists(dir / m_damage_constants_file))
	{
		return true;
	}
	if (PatchDamageConstantsFile(dir / m_damage_constants_file, m_damage_constants, m_damage_constants_orig))
	{
		return true;
	}
	try
	{
		AsmFile file;
		file.WriteFileHeader(m_damage_constants_file, "Damage Modifiers");
		file << AsmFile::Comment(" Magic Sword Attacks");
		for (std::size_t i = 0; i < DAMAGE_CONSTANTS.size(); ++i)
		{
			if (i == NUM_SWORD_BOOSTS)
			{
				file << AsmFile::NewLine() << AsmFile::Comment(" Armour");
			}
			const auto& name = DAMAGE_CONSTANTS[i].name;
			auto it = m_damage_constants.find(name);
			const uint16_t value = (it != m_damage_constants.cend()) ? it->second : DAMAGE_CONSTANTS[i].value;
			file << AsmFile::Define(name, value, AsmFile::Width::W);
		}
		return file.WriteFile(dir / m_damage_constants_file);
	}
	catch (const std::exception&)
	{
	}
	return false;
}

namespace {

// The operands of InitialiseSprites holding the entity spawn rules, in the order they
// appear in the code. The speed table is read separately.
enum SpawnOperand : std::size_t
{
	OPERAND_FIRST_ITEM_CHECK,
	OPERAND_FIRST_ITEM_SUBTRACT,
	OPERAND_ITEM_BEHAVIOUR,
	OPERAND_ITEM_FRAME_MASK,
	OPERAND_ITEM_ANIM_MASK,
	OPERAND_ITEM_ANIM_SHIFT,
	OPERAND_ITEM_SPRITE,
	OPERAND_CHEST_SPRITE,
	OPERAND_CHEST_OPENED_FRAME,
	OPERAND_CHEST_OPENED_SIZE,
	OPERAND_CHEST_OPENED_HEIGHT,
	OPERAND_ANIM_FLAGS_CHECK,
	OPERAND_ANIM_FLAGS_OFFSET,
	OPERAND_MIMIC_SPRITE,
	OPERAND_AMBUSH_ANIM,
	OPERAND_MUSHROOM_SPRITE,
	OPERAND_MUSHROOM_FRAME,
	OPERAND_WIDE_MIN_SIZE,
	OPERAND_WIDE_OFFSET_X,
	OPERAND_WIDE_OFFSET_Y,
	OPERAND_GHOST_SPRITE,
	OPERAND_GHOST_ANIM,
	OPERAND_STAGGER_BEHAVIOUR,
	OPERAND_STAGGER_STEP,
	OPERAND_STAGGER_MASK,
	OPERAND_COUNT
};

enum class SpawnOperandKind
{
	BYTE,  // an immediate byte, in the low byte of the word after the opcode
	WORD,  // an immediate word, after the opcode
	COUNT  // an addq or lsr count, 1-8, in bits 9-11 of the opcode word itself (0 meaning 8)
};

struct SpawnOperandCode
{
	const std::string& label;      // the ROM label naming the operand (or, for a count, the opcode)
	const std::string& routine;    // the global label the instruction falls under in the asm
	const char* mnemonic;
	const char* destination;       // the instruction's second operand, as the asm writes it
	SpawnOperandKind kind;
	uint16_t opcode;               // with the count bits clear, for a count
	// The displacement word of a d16(a1) destination - which sprite field it is - or -1.
	int displacement;
};

constexpr uint16_t OP_COUNT_MASK = 0x0E00;
// The instruction before the speed table branches over it (bra.s *+8), and the one after
// it, which indices 6 and 7 read, is tst.b (a2).
constexpr uint16_t OP_BRA_S_OVER_SPEED_TABLE = 0x6006;
constexpr uint16_t OP_TST_B_A2 = 0x4A12;
// The item frame is scaled to a long offset by lsl.b #2,d0 right after its mask.
constexpr uint16_t OP_LSL_B_2_D0 = 0xE508;
// The mimic's frame is cleared by clr.w AnimationFrame(a1), after its compare's bne.s.
constexpr uint16_t OP_CLR_W_D16_A1 = 0x4269;
constexpr std::size_t MIMIC_CLR_OFFSET = 6;
// Sprite fields the operands address (offsets into the sprite structure).
constexpr int SPRITE_SUBX = 0x02;
constexpr int SPRITE_SUBY = 0x03;
constexpr int SPRITE_GRAPHIC = 0x0B;
constexpr int SPRITE_ANIMATION_INDEX = 0x24;
constexpr int SPRITE_ANIMATION_FRAME = 0x26;
constexpr int SPRITE_ANIM_FLAGS = 0x6F;
// AnimationIndex and AnimationFrame hold an animation or frame times four.
constexpr unsigned SPRITE_ANIM_UNIT = 4;
// The speed table's length in the code: indices past it read the next instruction.
constexpr std::size_t SPEED_TABLE_SIZE = 6;
// RotationAndSize keeps the facing in its top two bits; the size below them.
constexpr uint8_t SPRITE_SIZE_MASK = 0x3F;
// GetEnemyStats reads the item drop chance table with
//   move.w ItemDropProbabilityLookup(pc,d0.w),ItemDropProbability(a1)
// (opcode, index word d0.w with the 8-bit displacement, field displacement), which sits
// ITEM_DROP_READER_DISTANCE bytes before the table.
constexpr uint16_t OP_MOVE_W_PC_INDEX_TO_D16_A1 = 0x337B;
constexpr uint32_t ITEM_DROP_READER_DISTANCE = 0x14;
constexpr int SPRITE_ITEM_DROP_PROBABILITY = 0x78;
const char* const ITEM_DROP_READER_SOURCE = "ItemDropProbabilityLookup(pc,d0.w)";
// The behaviour set-up's code around its operands (_setBehaviour, _chkStatic, _loadBehaviour):
// the item test move.b 1(a2),d2 / bne.s *+6 before the item behaviour's move.w, and
// move.w d2,BehaviourLUTIndex(a1) after it; then the static sprite test, which reads BehavParam
// before the script is loaded, the load, and the stagger: cmpi.w #behaviour,d0 / bne.s /
// move.b (g_BehavPhaseStagger).l,d0 / sub.b d0,BehavParam(a1) / addq.b #step / andi.b #mask, the
// stagger cleared by InitialiseSprites' clr.b (g_BehavPhaseStagger).l. Offsets are from the
// operand's label; None marks a branch's displacement byte or the jsr's address, which vary.
const char* const STAGGER_OPERAND = "(g_BehavPhaseStagger).l";
// The routine of loadroomsprites.asm that clears it (the spawn code's entry point)
const std::string SPAWN_INIT_ROUTINE = "InitialiseSprites";
constexpr uint16_t OP_MOVE_B_D16_A2_TO_D2 = 0x142A;
constexpr uint16_t ITEM_BEHAVIOUR_TEST_DISPLACEMENT = 0x0001;
constexpr uint16_t OP_BNE_S_OVER_ITEM_BEHAVIOUR = 0x6604;
constexpr uint16_t OP_MOVE_W_D2_TO_D16_A1 = 0x3342;
constexpr int SPRITE_BEHAVIOUR_LUT_INDEX = 0x34;
constexpr uint16_t BRANCH_ANY = 0xFFFF;
constexpr uint16_t OP_SPAWN_BNE_S = 0x6600;
struct CodeWord
{
	int offset;     // from the stagger behaviour's label
	uint16_t value; // BRANCH_ANY: a bne.s, any displacement
};
constexpr std::array<CodeWord, 22> STAGGER_CODE = { {
	{ -0x36, 0x4A29 }, { -0x34, 0x0009 }, { -0x32, BRANCH_ANY },          // tst.b Speed(a1) / bne.s
	{ -0x30, 0x4A69 }, { -0x2E, 0x002A }, { -0x2C, BRANCH_ANY },          // tst.w BehavParam(a1) / bne.s
	{ -0x2A, 0x0829 }, { -0x28, 0x0005 }, { -0x26, 0x000C }, { -0x24, BRANCH_ANY }, // btst #IF_LIFTABLE,InteractFlags(a1)
	{ -0x22, 0x08E9 }, { -0x20, 0x0007 }, { -0x1E, 0x0020 },              // bset #FALLR_NO_GRAVITY,FallRate(a1)
	{ -0x14, 0x3029 }, { -0x12, 0x0034 },                                // move.w BehaviourLUTIndex(a1),d0
	{ -0x0C, 0x4EB9 }, { -0x06, 0x4CDF }, { -0x04, 0x0201 },              // jsr (j_LoadSpriteBehaviour).l / movem.l (sp)+,d0/a1
	{ 0x02, BRANCH_ANY }, { 0x04, 0x1039 }, { 0x0A, 0x9129 }, { 0x0C, 0x002A }, // bne.s / move.b (stagger).l,d0 / sub.b d0,BehavParam(a1)
} };
// The stagger's addq and andi (their labels), its read, and the clear, which sits this far
// before the speed table
constexpr int STAGGER_STEP_FROM_BEHAVIOUR = 0x0E;
constexpr int STAGGER_MASK_FROM_BEHAVIOUR = 0x16;
constexpr int STAGGER_READ_FROM_BEHAVIOUR = 0x06;
constexpr uint32_t STAGGER_CLEAR_BEFORE_SPEED_TABLE = 0xAA;
constexpr uint16_t OP_CLR_B_ABS_L = 0x4239;
const char* const ITEM_DROP_READER_DESTINATION = "ItemDropProbability(a1)";

const std::array<SpawnOperandCode, OPERAND_COUNT>& SpawnOperandCodes()
{
	using namespace RomLabels::Sprites;
	static const std::array<SpawnOperandCode, OPERAND_COUNT> codes = { {
		{ SPAWN_FIRST_ITEM_CHECK,    SPAWN_SPEED_ROUTINE,      "cmpi.b", "d0",                 SpawnOperandKind::BYTE,  0x0C00, -1 },
		{ SPAWN_FIRST_ITEM_SUBTRACT, SPAWN_SPEED_ROUTINE,      "subi.b", "d0",                 SpawnOperandKind::BYTE,  0x0400, -1 },
		{ SPAWN_ITEM_BEHAVIOUR,      SPAWN_SPEED_ROUTINE,      "move.w", "d2",                 SpawnOperandKind::WORD,  0x343C, -1 },
		{ SPAWN_ITEM_FRAME_MASK,     SPAWN_SPEED_ROUTINE,      "andi.b", "d0",                 SpawnOperandKind::BYTE,  0x0200, -1 },
		{ SPAWN_ITEM_ANIM_MASK,      SPAWN_SPEED_ROUTINE,      "andi.b", "d2",                 SpawnOperandKind::BYTE,  0x0202, -1 },
		{ SPAWN_ITEM_ANIM_SHIFT,     SPAWN_SPEED_ROUTINE,      "lsr.b",  "d2",                 SpawnOperandKind::COUNT, 0xE00A, -1 },
		{ SPAWN_ITEM_SPRITE,         SPAWN_SPEED_ROUTINE,      "move.b", "SpriteGraphic(a1)",  SpawnOperandKind::BYTE,  0x137C, SPRITE_GRAPHIC },
		{ SPAWN_CHEST_SPRITE,        SPAWN_CHEST_ROUTINE,      "cmpi.b", "d0",                 SpawnOperandKind::BYTE,  0x0C00, -1 },
		{ SPAWN_CHEST_OPENED_FRAME,  SPAWN_CHEST_ROUTINE,      "move.w", "AnimationFrame(a1)", SpawnOperandKind::WORD,  0x337C, SPRITE_ANIMATION_FRAME },
		{ SPAWN_CHEST_OPENED_SIZE,   SPAWN_CHEST_ROUTINE,      "move.b", "d2",                 SpawnOperandKind::BYTE,  0x143C, -1 },
		{ SPAWN_CHEST_OPENED_HEIGHT, SPAWN_CHEST_ROUTINE,      "move.b", "d3",                 SpawnOperandKind::BYTE,  0x163C, -1 },
		{ SPAWN_ANIM_FLAGS_CHECK,    SPAWN_POSE_ROUTINE,       "cmpi.b", "AnimFlags(a1)",      SpawnOperandKind::BYTE,  0x0C29, SPRITE_ANIM_FLAGS },
		{ SPAWN_ANIM_FLAGS_OFFSET,   SPAWN_POSE_ROUTINE,       "addq.b", "d2",                 SpawnOperandKind::COUNT, 0x5002, -1 },
		{ SPAWN_MIMIC_SPRITE,        SPAWN_POSE_ROUTINE,       "cmpi.b", "SpriteGraphic(a1)",  SpawnOperandKind::BYTE,  0x0C29, SPRITE_GRAPHIC },
		{ SPAWN_AMBUSH_ANIM,         SPAWN_POSE_ROUTINE,       "move.w", "AnimationIndex(a1)", SpawnOperandKind::WORD,  0x337C, SPRITE_ANIMATION_INDEX },
		{ SPAWN_MUSHROOM_SPRITE,     SPAWN_POSE_ROUTINE,       "cmpi.b", "SpriteGraphic(a1)",  SpawnOperandKind::BYTE,  0x0C29, SPRITE_GRAPHIC },
		{ SPAWN_MUSHROOM_FRAME,      SPAWN_POSE_ROUTINE,       "move.w", "AnimationFrame(a1)", SpawnOperandKind::WORD,  0x337C, SPRITE_ANIMATION_FRAME },
		{ SPAWN_WIDE_MIN_SIZE,       SPAWN_DIMENSIONS_ROUTINE, "cmpi.b", "d2",                 SpawnOperandKind::BYTE,  0x0C02, -1 },
		{ SPAWN_WIDE_OFFSET_X,       SPAWN_DIMENSIONS_ROUTINE, "addq.b", "SubX(a1)",           SpawnOperandKind::COUNT, 0x5029, SPRITE_SUBX },
		{ SPAWN_WIDE_OFFSET_Y,       SPAWN_DIMENSIONS_ROUTINE, "addq.b", "SubY(a1)",           SpawnOperandKind::COUNT, 0x5029, SPRITE_SUBY },
		{ SPAWN_GHOST_SPRITE,        SPAWN_DIMENSIONS_ROUTINE, "cmpi.b", "SpriteGraphic(a1)",  SpawnOperandKind::BYTE,  0x0C29, SPRITE_GRAPHIC },
		{ SPAWN_GHOST_ANIM,          SPAWN_DIMENSIONS_ROUTINE, "move.w", "AnimationIndex(a1)", SpawnOperandKind::WORD,  0x337C, SPRITE_ANIMATION_INDEX },
		{ SPAWN_STAGGER_BEHAVIOUR,   SPAWN_DIMENSIONS_ROUTINE, "cmpi.w", "d0",                 SpawnOperandKind::WORD,  0x0C40, -1 },
		{ SPAWN_STAGGER_STEP,        SPAWN_DIMENSIONS_ROUTINE, "addq.b", STAGGER_OPERAND,      SpawnOperandKind::COUNT, 0x5039, -1 },
		{ SPAWN_STAGGER_MASK,        SPAWN_DIMENSIONS_ROUTINE, "andi.b", STAGGER_OPERAND,      SpawnOperandKind::BYTE,  0x0239, -1 },
	} };
	return codes;
}

// The values the operands hold, as the code holds them: counts as 1-8, and animations and
// frames times four.
struct SpawnRuleOperands
{
	std::array<uint8_t, SpriteData::SPEED_INDICES> speeds = {};
	std::array<uint16_t, OPERAND_COUNT> values = {};
	std::array<uint16_t, SpriteData::DROP_PROBABILITY_COUNT> item_drop_chances = {};
};

bool InRange(int64_t value, int64_t min, int64_t max)
{
	return value >= min && value <= max;
}

std::optional<uint8_t> DecodeAnimUnits(uint16_t value)
{
	if (value % SPRITE_ANIM_UNIT != 0 || value / SPRITE_ANIM_UNIT > 0xFF)
	{
		return std::nullopt;
	}
	return static_cast<uint8_t>(value / SPRITE_ANIM_UNIT);
}

// The rules the operands encode, or nullopt if they do not have the shape the stock code
// gives them (two compares naming one sprite, a count that is not a whole animation...).
std::optional<SpriteData::EntitySpawnRules> DecodeSpawnRules(const SpawnRuleOperands& ops)
{
	const auto& v = ops.values;
	const auto anim_flags_offset = v[OPERAND_ANIM_FLAGS_OFFSET];
	const auto chest_frame = DecodeAnimUnits(v[OPERAND_CHEST_OPENED_FRAME]);
	const auto ambush_anim = DecodeAnimUnits(v[OPERAND_AMBUSH_ANIM]);
	const auto mushroom_frame = DecodeAnimUnits(v[OPERAND_MUSHROOM_FRAME]);
	const auto ghost_anim = DecodeAnimUnits(v[OPERAND_GHOST_ANIM]);
	const std::set<uint16_t> pose_sprites = { v[OPERAND_MIMIC_SPRITE], v[OPERAND_MUSHROOM_SPRITE], v[OPERAND_GHOST_SPRITE] };
	if (!chest_frame || !ambush_anim || !mushroom_frame || !ghost_anim || anim_flags_offset % SPRITE_ANIM_UNIT != 0 ||
		v[OPERAND_WIDE_OFFSET_X] != v[OPERAND_WIDE_OFFSET_Y] || pose_sprites.size() != 3 ||
		v[OPERAND_FIRST_ITEM_CHECK] != v[OPERAND_FIRST_ITEM_SUBTRACT] ||
		v[OPERAND_ITEM_FRAME_MASK] > 0x1F || (v[OPERAND_CHEST_OPENED_SIZE] & ~SPRITE_SIZE_MASK) != 0 ||
		v[OPERAND_ITEM_BEHAVIOUR] >= Behaviours::MAX_SCRIPTS || v[OPERAND_STAGGER_BEHAVIOUR] >= Behaviours::MAX_SCRIPTS)
	{
		return std::nullopt;
	}
	SpriteData::EntitySpawnRules rules;
	rules.item_behaviour = v[OPERAND_ITEM_BEHAVIOUR];
	rules.stagger_behaviour = v[OPERAND_STAGGER_BEHAVIOUR];
	rules.stagger_step = static_cast<uint8_t>(v[OPERAND_STAGGER_STEP]);
	rules.stagger_mask = static_cast<uint8_t>(v[OPERAND_STAGGER_MASK]);
	rules.speeds = ops.speeds;
	rules.item_drop_chances = ops.item_drop_chances;
	rules.first_item_type = static_cast<uint8_t>(v[OPERAND_FIRST_ITEM_CHECK]);
	rules.item_sprite = static_cast<uint8_t>(v[OPERAND_ITEM_SPRITE]);
	rules.item_animation_mask = static_cast<uint8_t>(v[OPERAND_ITEM_ANIM_MASK]);
	// lsr by n of a value held times four is a shift by n + 2 of the animation.
	rules.item_animation_shift = static_cast<uint8_t>(v[OPERAND_ITEM_ANIM_SHIFT] + 2);
	rules.item_frame_mask = static_cast<uint8_t>(v[OPERAND_ITEM_FRAME_MASK]);
	if ((rules.item_animation_mask & ((1u << rules.item_animation_shift) - 1)) != 0)
	{
		return std::nullopt;
	}
	rules.chest_sprite = static_cast<uint8_t>(v[OPERAND_CHEST_SPRITE]);
	rules.chest_opened_frame = *chest_frame;
	rules.chest_opened_size = static_cast<uint8_t>(v[OPERAND_CHEST_OPENED_SIZE]);
	rules.chest_opened_height = static_cast<uint8_t>(v[OPERAND_CHEST_OPENED_HEIGHT]);
	rules.wide_min_size = static_cast<uint8_t>(v[OPERAND_WIDE_MIN_SIZE]);
	rules.wide_offset = static_cast<uint8_t>(v[OPERAND_WIDE_OFFSET_X]);
	rules.animation_offset_flags = static_cast<uint8_t>(v[OPERAND_ANIM_FLAGS_CHECK]);
	rules.animation_offset = static_cast<uint8_t>(anim_flags_offset / SPRITE_ANIM_UNIT);
	// The mimic's frame is cleared, and its pose shares the mushroom's animation; both
	// return before the facing flip. The ghost's pose is set after the flip, and only its
	// animation: the frame stays the 0 the facing pose gave it.
	rules.spawn_poses[static_cast<uint8_t>(v[OPERAND_MIMIC_SPRITE])] = { *ambush_anim, 0, false };
	rules.spawn_poses[static_cast<uint8_t>(v[OPERAND_MUSHROOM_SPRITE])] = { *ambush_anim, *mushroom_frame, false };
	rules.spawn_poses[static_cast<uint8_t>(v[OPERAND_GHOST_SPRITE])] = { *ghost_anim, 0, true };
	return rules;
}

// The inverse of DecodeSpawnRules, for rules CheckEntitySpawnRules accepts.
SpawnRuleOperands EncodeSpawnRules(const SpriteData::EntitySpawnRules& rules, const std::array<uint8_t, 3>& pose_sprites)
{
	SpawnRuleOperands ops;
	auto& v = ops.values;
	ops.speeds = rules.speeds;
	ops.item_drop_chances = rules.item_drop_chances;
	v[OPERAND_FIRST_ITEM_CHECK] = rules.first_item_type;
	v[OPERAND_FIRST_ITEM_SUBTRACT] = rules.first_item_type;
	v[OPERAND_ITEM_FRAME_MASK] = rules.item_frame_mask;
	v[OPERAND_ITEM_ANIM_MASK] = rules.item_animation_mask;
	v[OPERAND_ITEM_ANIM_SHIFT] = static_cast<uint16_t>(rules.item_animation_shift - 2);
	v[OPERAND_ITEM_SPRITE] = rules.item_sprite;
	v[OPERAND_CHEST_SPRITE] = rules.chest_sprite;
	v[OPERAND_CHEST_OPENED_FRAME] = static_cast<uint16_t>(rules.chest_opened_frame * SPRITE_ANIM_UNIT);
	v[OPERAND_CHEST_OPENED_SIZE] = rules.chest_opened_size;
	v[OPERAND_CHEST_OPENED_HEIGHT] = rules.chest_opened_height;
	v[OPERAND_ANIM_FLAGS_CHECK] = rules.animation_offset_flags;
	v[OPERAND_ANIM_FLAGS_OFFSET] = static_cast<uint16_t>(rules.animation_offset * SPRITE_ANIM_UNIT);
	const auto& mimic = rules.spawn_poses.at(pose_sprites[0]);
	const auto& mushroom = rules.spawn_poses.at(pose_sprites[1]);
	const auto& ghost = rules.spawn_poses.at(pose_sprites[2]);
	v[OPERAND_MIMIC_SPRITE] = pose_sprites[0];
	v[OPERAND_AMBUSH_ANIM] = static_cast<uint16_t>(mimic.animation * SPRITE_ANIM_UNIT);
	v[OPERAND_MUSHROOM_SPRITE] = pose_sprites[1];
	v[OPERAND_MUSHROOM_FRAME] = static_cast<uint16_t>(mushroom.frame * SPRITE_ANIM_UNIT);
	v[OPERAND_WIDE_MIN_SIZE] = rules.wide_min_size;
	v[OPERAND_WIDE_OFFSET_X] = rules.wide_offset;
	v[OPERAND_WIDE_OFFSET_Y] = rules.wide_offset;
	v[OPERAND_GHOST_SPRITE] = pose_sprites[2];
	v[OPERAND_GHOST_ANIM] = static_cast<uint16_t>(ghost.animation * SPRITE_ANIM_UNIT);
	v[OPERAND_ITEM_BEHAVIOUR] = rules.item_behaviour;
	v[OPERAND_STAGGER_BEHAVIOUR] = rules.stagger_behaviour;
	v[OPERAND_STAGGER_STEP] = rules.stagger_step;
	v[OPERAND_STAGGER_MASK] = rules.stagger_mask;
	return ops;
}

uint16_t EncodeCount(uint16_t opcode, uint16_t count)
{
	return static_cast<uint16_t>((opcode & ~OP_COUNT_MASK) | ((count & 7) << 9));
}

uint16_t DecodeCount(uint16_t opcode)
{
	const uint16_t count = (opcode & OP_COUNT_MASK) >> 9;
	return count == 0 ? 8 : count;
}

ByteVectorPtr WordBytes(uint16_t value)
{
	return std::make_shared<ByteVector>(ByteVector{ static_cast<uint8_t>(value >> 8), static_cast<uint8_t>(value & 0xFF) });
}

std::string SpawnOperandText(const SpawnOperandCode& code, uint16_t value)
{
	switch (code.kind)
	{
	case SpawnOperandKind::BYTE:
		return StrPrintf("#$%02X", value);
	case SpawnOperandKind::WORD:
		return StrPrintf("#$%04X", value);
	default:
		return StrPrintf("#$%02X", value);
	}
}

const char* const SPEEDS_KEY = "speeds";
const char* const FIRST_ITEM_TYPE_KEY = "first_item_type";
const char* const ITEM_KEY = "item";
const char* const CHEST_KEY = "chest";
const char* const SPRITE_KEY = "sprite";
const char* const ANIMATION_MASK_KEY = "animation_mask";
const char* const ANIMATION_SHIFT_KEY = "animation_shift";
const char* const FRAME_MASK_KEY = "frame_mask";
const char* const OPENED_FRAME_KEY = "opened_frame";
const char* const OPENED_SIZE_KEY = "opened_size";
const char* const OPENED_HEIGHT_KEY = "opened_height";
const char* const WIDE_CENTRING_KEY = "wide_sprite_centring";
const char* const MIN_SIZE_KEY = "min_size";
const char* const OFFSET_KEY = "offset";
const char* const ANIMATION_FLAGS_OFFSET_KEY = "animation_flags_offset";
const char* const ANIMATION_FLAGS_KEY = "animation_flags";
const char* const SPAWN_POSES_KEY = "spawn_poses";
const char* const ANIMATION_KEY = "animation";
const char* const FRAME_KEY = "frame";
const char* const FLIP_WITH_FACING_KEY = "flip_with_facing";
const char* const ITEM_DROP_CHANCES_KEY = "item_drop_chances";
const char* const BEHAVIOURS_KEY = "behaviours";
const char* const STAGGER_KEY = "stagger";
const char* const BEHAVIOUR_KEY = "behaviour";
const char* const STEP_KEY = "step";
const char* const MASK_KEY = "mask";
const char* const LIFE_STOCK_ITEM_KEY = "life_stock_item";
const char* const LIFE_STOCK_MAX_HEALTH_KEY = "life_stock_max_health";
const char* const ITEM_LIMIT_EXEMPT_ROOM_KEY = "item_limit_exempt_room";
const char* const OVERLAP_PARKING_SPRITE_KEY = "overlap_parking_sprite";
const char* const LIFE_STOCK_ALARM_KEY = "life_stock_alarm";
const char* const BEEPS_KEY = "beeps";
const char* const SOUND_KEY = "sound";

// InitialiseSprites from the Life Stock test to _itemCounted: the Life Stock hidden at the
// maximum health or once sold (with no sold flag, in the debug mode, its alarm: a dbf loop of
// sounds, its count one less than the beeps), then any other item hidden past
// GetRemainingItemAllowedCount's allowance, outside one room. Its item sprite test is the rules' item_sprite. The call marked
// ???? is to a routine whose address differs by release.
const CodeShape::Shape& ItemLimitShape()
{
	namespace L = RomLabels::Sprites;
	static const CodeShape::Shape shape{ "SpeedLUT", L::SPAWN_CODE_FILE, L::SPAWN_ITEM_LIMIT_CODE, {
		{ "0c00 {life_stock_item:b}",             "cmpi.b",  { "#{life_stock_item}", "d0" } },
		{ "6634",                                 "bne.s",   { "_chkItemLimit" } },
		{ "0c79 {life_stock_max_health:w} 00ff 547e", "cmpi.w", { "#{life_stock_max_health}", "(Player_MaxHealth).l" } },
		{ "6424",                                 "bcc.s",   { "_hideLifestock" } },
		{ "4eb9 0000 04a0",                       "jsr",     { "(j_CheckIfLifestockSold).l" } },
		{ "641a",                                 "bcc.s",   { "_lsSoldChk" } },
		{ "4a78 0210",                            "tst.w",   { "(DebugModeEnable).w" } },
		{ "6b5e",                                 "bmi.s",   { "_setBehaviour" } },
		{ "3e3c {life_stock_alarm_count:w}",      "move.w",  { "#{life_stock_alarm_count}", "d7" } },
		{ "4e40",                                 "trap",    { "#$00" } },
		{ "{life_stock_alarm_sound:w}",           "dc.w",    { "{life_stock_alarm_sound}" } },
		{ "4eb9 0000 0272",                       "jsr",     { "(j_WaitUntilVBlank).l" } },
		{ "51cf fff4",                            "dbf",     { "d7", "_lsBeepLoop" } },
		{ "604a",                                 "bra.s",   { "_setBehaviour" } },
		{ "6748",                                 "beq.s",   { "_setBehaviour" } },
		{ "12bc 007f",                            "move.b",  { "#$7F", "X(a1)" } },
		{ "6042",                                 "bra.s",   { "_setBehaviour" } },
		{ "4eb9 ???? ????",                       "jsr",     { "(j_GetRemainingItemAllowedCount).l" } },
		{ "48e7 2080",                            "movem.l", { "d2/a0", "-(sp)" } },
		{ "41f9 00ff 5480",                       "lea",     { "(Sprite1_X).l", "a0" } },
		{ "4202",                                 "clr.b",   { "d2" } },
		{ "0c79 {item_limit_exempt_room:w} 00ff 1204", "cmpi.w", { "#{item_limit_exempt_room}", "(g_CurrentRoom).l" } },
		{ "6722",                                 "beq.s",   { "_itemCounted" } },
		{ "b3c8",                                 "cmpa.l",  { "a0", "a1" } },
		{ "6716",                                 "beq.s",   { "_chkOverflow" } },
		{ "b028 0036",                            "cmp.b",   { "GoldOrChestContents(a0)", "d0" } },
		{ "660a",                                 "bne.s",   { "_nextItem" } },
		{ "0c28 {item_sprite:b} 000b",            "cmpi.b",  { "#{item_sprite}", "SpriteGraphic(a0)" } },
		{ "6602",                                 "bne.s",   { "_nextItem" } },
		{ "5202",                                 "addq.b",  { "#$01", "d2" } },
		{ "41e8 0080",                            "lea",     { "SPRITE_SIZE(a0)", "a0" } },
		{ "60e6",                                 "bra.s",   { "_countItems" } },
		{ "b202",                                 "cmp.b",   { "d2", "d1" } },
		{ "6204",                                 "bhi.s",   { "_itemCounted" } },
		{ "12bc 007f",                            "move.b",  { "#$7F", "(a1)" } },
		{ "4cdf 0104",                            "movem.l", { "(sp)+", "d2/a0" } },
	}, { { "life_stock_item", "ITM_" }, { "item_sprite", "SpriteB_" }, { "life_stock_alarm_sound", "SND_" } } };
	return shape;
}

// InitSpritePositions from the validation of the sprite it places (a5) to _chkGhost's parking:
// the player in the way is lifted onto it; any other sprite in the way (a1, as CheckForCollision
// leaves it, or 0 for a floor in the way) whose InitSpriteGraphic is the rules'
// overlap_parking_sprite has the placed sprite moved off screen.
const CodeShape::Shape& OverlapShape()
{
	namespace L = RomLabels::Sprites;
	static const CodeShape::Shape shape{ "InitSpritePositions", L::SPAWN_CODE_FILE, L::SPAWN_OVERLAP_CODE, {
		{ "2a49",                                 "movea.l", { "a1", "a5" } },
		{ "4eb9 0000 03bc",                       "jsr",     { "(j_ValidateSpritePosition).l" } },
		{ "6436",                                 "bcc.s",   { "_ispPop" } },
		{ "b3fc 00ff 5400",                       "cmpa.l",  { "#Player_X", "a1" } },
		{ "6620",                                 "bne.s",   { "_chkGhost" } },
		{ "4cdf 0200",                            "movem.l", { "(sp)+", "a1" } },
		{ "3229 0054",                            "move.w",  { "HitBoxZEnd(a1)", "d1" } },
		{ "5241",                                 "addq.w",  { "#1", "d1" } },
		{ "33c1 00ff 5412",                       "move.w",  { "d1", "(Player_Z).l" } },
		{ "d239 00ff 5405",                       "add.b",   { "(Player_Height).l", "d1" } },
		{ "5301",                                 "subq.b",  { "#1", "d1" } },
		{ "33c1 00ff 5454",                       "move.w",  { "d1", "(Player_HitBoxZEnd).l" } },
		{ "6012",                                 "bra.s",   { "_ispNext" } },
		{ "0c29 {overlap_parking_sprite:b} 004b", "cmpi.b",  { "#{overlap_parking_sprite}", "InitSpriteGraphic(a1)" } },
		{ "6606",                                 "bne.s",   { "_ispPop" } },
		{ "4eb9 001a 4408",                       "jsr",     { "(j_MoveSpriteOffscreen).l" } },
	}, { { "overlap_parking_sprite", "SpriteB_" } } };
	return shape;
}

CodeShape::Values OverlapValues(const SpriteData::EntitySpawnRules& rules)
{
	return { { "overlap_parking_sprite", rules.overlap_parking_sprite } };
}

CodeShape::Values ItemLimitValues(const SpriteData::EntitySpawnRules& rules)
{
	return { { "life_stock_item", rules.life_stock_item }, { "life_stock_max_health", rules.life_stock_max_health },
		{ "item_limit_exempt_room", rules.item_limit_exempt_room }, { "item_sprite", rules.item_sprite },
		{ "life_stock_alarm_count", static_cast<int64_t>(rules.life_stock_alarm_beeps) - 1 },
		{ "life_stock_alarm_sound", rules.life_stock_alarm_sound } };
}

// Puts the item limit code's values into rules; false if its item sprite test isn't the rules'.
bool ReadItemLimit(const CodeShape::Values& values, SpriteData::EntitySpawnRules& rules)
{
	rules.life_stock_item = static_cast<uint8_t>(values.at("life_stock_item"));
	rules.life_stock_max_health = static_cast<uint16_t>(values.at("life_stock_max_health"));
	rules.item_limit_exempt_room = static_cast<uint16_t>(values.at("item_limit_exempt_room"));
	rules.life_stock_alarm_beeps = static_cast<uint32_t>(values.at("life_stock_alarm_count")) + 1;
	rules.life_stock_alarm_sound = static_cast<uint16_t>(values.at("life_stock_alarm_sound"));
	return values.at("item_sprite") == rules.item_sprite;
}

const char* const FLAG_HIDES_CLEAR_LATER_SLOTS_KEY = "flag_hides_clear_later_slots";

// _checkAndHide (roomspriteflags.asm), which CheckFlagsToHideMultipleSprites falls into after its
// lea RoomClearFlags(pc),a0 and CheckLockedDoorSpriteFlags branches to after its lea
// LockedDoorSpriteFlags(pc),a0 (bra.s _checkAndHide): bsr.s FindNextRoomFlagMatch; bcc.s _hideDone;
// btst d0,(a1,d1.w); beq.s _hideDone; then _hideLoop: move.w #$FFFF,(a0,d2.w), with FIX_SPRITE_HIDE
// addi.w #SPRITE_SIZE,d2; cmpi.w #ALL_SPRITES_SIZE,d2; bne.s _hideLoop (SPRITE_SIZE $80,
// ALL_SPRITES_SIZE $800: up to the 16th slot); then _hideDone: rts
constexpr uint16_t OP_LEA_D16_PC_A0 = 0x41FA;
constexpr uint16_t HIDE_OP_BRA_S = 0x6000;
constexpr uint16_t HIDE_OP_BSR_S = 0x6100;
constexpr uint16_t HIDE_OP_BCC_S = 0x6400;
constexpr uint16_t HIDE_OP_BEQ_S = 0x6700;
constexpr std::array<uint16_t, 2> HIDE_FLAG_TEST = { 0x0131, 0x1000 };
constexpr std::array<uint16_t, 3> HIDE_WRITE = { 0x31BC, 0xFFFF, 0x2000 };
constexpr std::array<uint16_t, 5> HIDE_LATER_SLOTS = { 0x0642, 0x0080, 0x0C42, 0x0800, 0x66F0 };
constexpr uint16_t OP_HIDE_RTS = 0x4E75;

// Whether the ROM's _checkAndHide writes $FFFF over every later slot too (the FIX_SPRITE_HIDE
// build). Throws unless the two routines are one of the two builds' code.
bool RomFlagHidesClearLaterSlots(const Rom& rom)
{
	namespace L = RomLabels::Sprites;
	const auto word = [&](uint32_t address) { return rom.read<uint16_t>(address); };
	const auto words_at = [&](uint32_t address, const auto& words)
	{
		for (std::size_t i = 0; i < words.size(); ++i)
		{
			if (word(static_cast<uint32_t>(address + 2 * i)) != words[i])
			{
				return false;
			}
		}
		return true;
	};
	// A short branch at address with opcode op, and its target
	const auto branch = [&](uint32_t address, uint16_t op) -> std::optional<uint32_t>
	{
		const uint16_t w = word(address);
		if ((w & 0xFF00) != op || (w & 0xFF) == 0 || (w & 0xFF) == 0xFF)
		{
			return std::nullopt;
		}
		return static_cast<uint32_t>(address + 2 + static_cast<int8_t>(w & 0xFF));
	};
	const uint32_t clear = rom.get_address(L::ROOM_CLEAR_FLAGS);
	const uint32_t door = rom.get_address(L::LOCKED_DOOR_SPRITE_FLAGS);
	const uint32_t check = clear + 4;
	const uint32_t loop = check + 10;
	const uint32_t after = loop + 2 * HIDE_WRITE.size();
	std::optional<bool> later;
	uint32_t done = 0;
	if (words_at(after, HIDE_LATER_SLOTS) && word(after + 2 * HIDE_LATER_SLOTS.size()) == OP_HIDE_RTS)
	{
		later = true;
		done = after + 2 * HIDE_LATER_SLOTS.size();
	}
	else if (word(after) == OP_HIDE_RTS)
	{
		later = false;
		done = after;
	}
	if (!later || word(clear) != OP_LEA_D16_PC_A0 || word(door) != OP_LEA_D16_PC_A0 || branch(door + 4, HIDE_OP_BRA_S) != check ||
		!branch(check, HIDE_OP_BSR_S) || branch(check + 2, HIDE_OP_BCC_S) != done || !words_at(check + 4, HIDE_FLAG_TEST) ||
		branch(check + 8, HIDE_OP_BEQ_S) != done || !words_at(loop, HIDE_WRITE))
	{
		throw std::runtime_error(StrPrintf("%s and %s (%s) at $%06X and $%06X aren't the code this library knows (_checkAndHide's "
			"$FFFF over the named slot's X:Y, and over every later slot's under %s)", L::SPRITE_HIDE_ROOM_CLEAR_ROUTINE.c_str(),
			L::SPRITE_HIDE_LOCKED_DOOR_ROUTINE.c_str(), L::SPRITE_HIDE_CODE_FILE.c_str(), clear, door, L::SPRITE_HIDE_FIX.c_str()));
	}
	return *later;
}

// Whether the disassembly's _checkAndHide writes $FFFF over every later slot too: its code (the
// loop under if FIX_SPRITE_HIDE, in CheckFlagsToHideMultipleSprites, which CheckLockedDoorSpriteFlags
// branches into), and the build's FIX_SPRITE_HIDE. Throws unless the code is the stock code and the
// build says.
bool AsmFlagHidesClearLaterSlots(const std::filesystem::path& asm_file, const std::filesystem::path& base)
{
	namespace L = RomLabels::Sprites;
	const auto lines = AsmSource::ReadLines(base / L::SPRITE_HIDE_CODE_FILE);
	const auto clear = AsmSource::FindRoutine(lines, L::SPRITE_HIDE_ROOM_CLEAR_ROUTINE);
	const auto door = AsmSource::FindRoutine(lines, L::SPRITE_HIDE_LOCKED_DOOR_ROUTINE);
	const auto is = [](const std::vector<AsmSource::CodeLine>& code, std::size_t i, const std::string& mnemonic,
		const std::vector<std::string>& operands)
	{
		return i < code.size() && code[i].mnemonic == mnemonic && code[i].operands == operands;
	};
	// A local label (label:) on a line of its own between code lines before and at
	const auto labelled = [&](const std::vector<AsmSource::CodeLine>& code, std::size_t at, const std::string& label)
	{
		if (at == 0 || at >= code.size())
		{
			return false;
		}
		for (std::size_t line = code[at - 1].line + 1; line < code[at].line; ++line)
		{
			if (Trim(lines[line]) == label + ":")
			{
				return true;
			}
		}
		return false;
	};
	if (door.size() != 2 || !is(door, 0, "lea", { L::LOCKED_DOOR_SPRITE_FLAGS + "(pc)", "a0" }) ||
		!is(door, 1, "bra.s", { "_checkAndHide" }) || clear.size() != 12 ||
		!is(clear, 0, "lea", { L::ROOM_CLEAR_FLAGS + "(pc)", "a0" }) || !labelled(clear, 1, "_checkAndHide") ||
		!is(clear, 1, "bsr.s", { "FindNextRoomFlagMatch" }) || !is(clear, 2, "bcc.s", { "_hideDone" }) ||
		!is(clear, 3, "btst", { "d0", "(a1,d1.w)" }) || !is(clear, 4, "beq.s", { "_hideDone" }) || !labelled(clear, 5, "_hideLoop") ||
		!is(clear, 5, "move.w", { "#$FFFF", "(a0,d2.w)" }) || !is(clear, 6, "if", { L::SPRITE_HIDE_FIX }) ||
		!is(clear, 7, "addi.w", { "#SPRITE_SIZE", "d2" }) || !is(clear, 8, "cmpi.w", { "#ALL_SPRITES_SIZE", "d2" }) ||
		!is(clear, 9, "bne.s", { "_hideLoop" }) || !is(clear, 10, "endif", {}) || !labelled(clear, 11, "_hideDone") ||
		!is(clear, 11, "rts", {}))
	{
		throw std::runtime_error(L::SPRITE_HIDE_ROOM_CLEAR_ROUTINE + " and " + L::SPRITE_HIDE_LOCKED_DOOR_ROUTINE + " (" +
			L::SPRITE_HIDE_CODE_FILE + ") aren't the code this library knows (_checkAndHide's $FFFF over the named slot's X:Y, "
			"and over every later slot's under if " + L::SPRITE_HIDE_FIX + ")");
	}
	return CodeShape::BuildOption(asm_file, base, L::SPRITE_HIDE_FIX) != 0;
}

} // namespace

const std::optional<SpriteData::EntitySpawnRules>& SpriteData::GetEntitySpawnRules() const
{
	return m_spawn_rules;
}

std::optional<std::string> SpriteData::CheckEntitySpawnRules(const std::optional<EntitySpawnRules>& rules) const
{
	if (!rules)
	{
		if (m_spawn_rules_orig)
		{
			// The code always applies its rules; they cannot be switched off.
			return "The entity spawn rules cannot be removed: the code always applies them.";
		}
		return std::nullopt;
	}
	if (!m_spawn_rules_orig)
	{
		return "The entity spawn code (" + RomLabels::Sprites::SPAWN_CODE_FILE + ") was not recognised, so its rules cannot be set.";
	}
	const auto& r = *rules;
	const auto& orig = *m_spawn_rules_orig;
	for (std::size_t i = SPEED_TABLE_SIZE; i < SPEED_INDICES; ++i)
	{
		if (r.speeds[i] != orig.speeds[i])
		{
			return StrPrintf("Speed %d is read from the instruction after the speed table, so it must stay %d.",
				static_cast<int>(i), orig.speeds[i]);
		}
	}
	if (r.flag_hides_clear_later_slots != orig.flag_hides_clear_later_slots)
	{
		return std::string(FLAG_HIDES_CLEAR_LATER_SLOTS_KEY) + " must stay " + (orig.flag_hides_clear_later_slots ? "true" : "false") +
			": it is the code's shape (" + RomLabels::Sprites::SPRITE_HIDE_FIX + "), not a value it holds.";
	}
	if (r.first_item_type != orig.first_item_type)
	{
		return StrPrintf("The first item type must stay %d: the item tables hold exactly the items from it to 255, "
			"and the room entity data, the item sprite and palette entries and this library's item handling all assume it.",
			orig.first_item_type);
	}
	const auto fixed_sprite = [&](uint8_t sprite, uint8_t expected, const std::string& what) -> std::optional<std::string>
	{
		if (sprite != expected)
		{
			return "The " + what + " sprite must stay " + GetSpriteName(expected) +
				": other routines compare the same sprite, so it cannot be changed here.";
		}
		return std::nullopt;
	};
	if (auto e = fixed_sprite(r.item_sprite, orig.item_sprite, "item"))
	{
		return e;
	}
	if (auto e = fixed_sprite(r.chest_sprite, orig.chest_sprite, "chest"))
	{
		return e;
	}
	if (!IsSprite(r.overlap_parking_sprite))
	{
		return "The overlap parking sprite must be a sprite.";
	}
	if (!InRange(r.life_stock_alarm_beeps, 1, 0x10000))
	{
		return "The Life Stock alarm's beeps must be from 1 to 65536: its dbf loop counts one less, in a word.";
	}
	if (r.spawn_poses.size() != m_spawn_pose_sprites.size() || !std::all_of(m_spawn_pose_sprites.cbegin(),
		m_spawn_pose_sprites.cend(), [&](uint8_t s) { return r.spawn_poses.count(s) > 0; }))
	{
		std::string names;
		for (const auto s : m_spawn_pose_sprites)
		{
			names += (names.empty() ? "" : ", ") + GetSpriteName(s);
		}
		return "Spawn poses must be given for exactly " + names +
			": other routines compare the same sprites, so they cannot be changed here.";
	}
	// The item frame is shifted left by two in a byte and sign-extended.
	if (r.item_frame_mask > 0x1F)
	{
		return std::string("The item frame mask must be at most 0x1F: the frame is held times four in a signed byte.");
	}
	// lsr.b shifts by 1-8, and the animation is held times four.
	if (!InRange(r.item_animation_shift, 3, 10))
	{
		return std::string("The item animation shift must be between 3 and 10.");
	}
	if ((r.item_animation_mask & ((1u << r.item_animation_shift) - 1)) != 0)
	{
		return std::string("The item animation mask must have no bits below the animation shift.");
	}
	if ((r.chest_opened_size & ~SPRITE_SIZE_MASK) != 0)
	{
		return StrPrintf("The opened chest size must be at most %d: the bits above it hold the facing.", SPRITE_SIZE_MASK);
	}
	if (!InRange(r.wide_offset, 1, 8))
	{
		return std::string("The wide sprite centring offset must be between 1 and 8 (an addq count).");
	}
	// addq adds 1-8 to an animation held times four.
	if (!InRange(r.animation_offset, 1, 2))
	{
		return std::string("The animation flags offset must be 1 or 2 (an addq of 4 or 8).");
	}
	const auto& mimic = r.spawn_poses.at(m_spawn_pose_sprites[0]);
	const auto& mushroom = r.spawn_poses.at(m_spawn_pose_sprites[1]);
	const auto& ghost = r.spawn_poses.at(m_spawn_pose_sprites[2]);
	if (mimic.flip_with_facing || mushroom.flip_with_facing || !ghost.flip_with_facing)
	{
		return GetSpriteName(m_spawn_pose_sprites[0]) + " and " + GetSpriteName(m_spawn_pose_sprites[1]) +
			" are never flipped, and " + GetSpriteName(m_spawn_pose_sprites[2]) + " always flips with facing: the code cannot change that.";
	}
	if (mimic.frame != 0)
	{
		return GetSpriteName(m_spawn_pose_sprites[0]) + "'s spawn frame must be 0: the code clears it.";
	}
	if (mimic.animation != mushroom.animation)
	{
		return GetSpriteName(m_spawn_pose_sprites[0]) + " and " + GetSpriteName(m_spawn_pose_sprites[1]) +
			" must have the same spawn animation: the code sets it in one place for both.";
	}
	if (ghost.frame != 0)
	{
		return GetSpriteName(m_spawn_pose_sprites[2]) + "'s spawn frame must be 0: the code sets only its animation.";
	}
	// LoadSpriteBehaviour finds a script by summing the lengths before it, with no bound.
	if (r.item_behaviour >= Behaviours::MAX_SCRIPTS || r.stagger_behaviour >= Behaviours::MAX_SCRIPTS)
	{
		return StrPrintf("The item and staggered behaviours must be scripts 0 to %d.", Behaviours::MAX_SCRIPTS - 1);
	}
	if (!InRange(r.stagger_step, 1, 8))
	{
		return std::string("The behaviour stagger step must be between 1 and 8 (an addq count).");
	}
	return std::nullopt;
}

bool SpriteData::SetEntitySpawnRules(const std::optional<EntitySpawnRules>& rules)
{
	if (CheckEntitySpawnRules(rules))
	{
		return false;
	}
	m_spawn_rules = rules;
	return true;
}

std::string SpriteData::GetEntitySpawnRulesYaml(const std::vector<std::string>& room_names) const
{
	YAML::Emitter out;
	out << YAML::BeginMap;
	if (m_spawn_rules)
	{
		const auto& r = *m_spawn_rules;
		out << YAML::Key << SPEEDS_KEY << YAML::Value << YAML::Flow << YAML::BeginSeq;
		for (const auto speed : r.speeds)
		{
			out << static_cast<int>(speed);
		}
		out << YAML::EndSeq;
		out << YAML::Comment(StrPrintf("%d and above read the next instruction", static_cast<int>(SPEED_TABLE_SIZE)));
		out << YAML::Key << FIRST_ITEM_TYPE_KEY << YAML::Value << static_cast<int>(r.first_item_type);
		out << YAML::Comment("entity types from here up are items");
		out << YAML::Key << ITEM_KEY << YAML::Value << YAML::BeginMap;
		out << YAML::Key << SPRITE_KEY << YAML::Value << GetSpriteName(r.item_sprite);
		out << YAML::Key << ANIMATION_MASK_KEY << YAML::Value << YAML::Hex << static_cast<int>(r.item_animation_mask) << YAML::Dec;
		out << YAML::Key << ANIMATION_SHIFT_KEY << YAML::Value << static_cast<int>(r.item_animation_shift);
		out << YAML::Key << FRAME_MASK_KEY << YAML::Value << YAML::Hex << static_cast<int>(r.item_frame_mask) << YAML::Dec;
		out << YAML::EndMap;
		out << YAML::Key << CHEST_KEY << YAML::Value << YAML::BeginMap;
		out << YAML::Key << SPRITE_KEY << YAML::Value << GetSpriteName(r.chest_sprite);
		out << YAML::Key << OPENED_FRAME_KEY << YAML::Value << static_cast<int>(r.chest_opened_frame);
		out << YAML::Key << OPENED_SIZE_KEY << YAML::Value << static_cast<int>(r.chest_opened_size);
		out << YAML::Key << OPENED_HEIGHT_KEY << YAML::Value << static_cast<int>(r.chest_opened_height);
		out << YAML::EndMap;
		out << YAML::Key << WIDE_CENTRING_KEY << YAML::Value << YAML::Flow << YAML::BeginMap;
		out << YAML::Key << MIN_SIZE_KEY << YAML::Value << static_cast<int>(r.wide_min_size);
		out << YAML::Key << OFFSET_KEY << YAML::Value << static_cast<int>(r.wide_offset);
		out << YAML::EndMap;
		out << YAML::Key << ANIMATION_FLAGS_OFFSET_KEY << YAML::Value << YAML::Flow << YAML::BeginMap;
		out << YAML::Key << ANIMATION_FLAGS_KEY << YAML::Value << static_cast<int>(r.animation_offset_flags);
		out << YAML::Key << OFFSET_KEY << YAML::Value << static_cast<int>(r.animation_offset);
		out << YAML::EndMap;
		out << YAML::Key << SPAWN_POSES_KEY << YAML::Value << YAML::BeginMap;
		for (const auto& pose : r.spawn_poses)
		{
			out << YAML::Key << GetSpriteName(pose.first) << YAML::Value << YAML::Flow << YAML::BeginMap;
			out << YAML::Key << ANIMATION_KEY << YAML::Value << static_cast<int>(pose.second.animation);
			out << YAML::Key << FRAME_KEY << YAML::Value << static_cast<int>(pose.second.frame);
			out << YAML::Key << FLIP_WITH_FACING_KEY << YAML::Value << pose.second.flip_with_facing;
			out << YAML::EndMap;
		}
		out << YAML::EndMap;
		out << YAML::Key << ITEM_DROP_CHANCES_KEY << YAML::Value << YAML::Flow << YAML::BeginSeq;
		for (const auto chance : r.item_drop_chances)
		{
			out << static_cast<int>(chance);
		}
		out << YAML::EndSeq;
		out << YAML::Comment("1 in N per item_drop_probability; 0 never");
		out << YAML::Key << BEHAVIOURS_KEY << YAML::Value << YAML::BeginMap;
		out << YAML::Key << ITEM_KEY << YAML::Value << static_cast<int>(r.item_behaviour);
		out << YAML::Comment("loaded by an item whose behaviour's low byte is 0");
		out << YAML::Key << STAGGER_KEY << YAML::Value << YAML::Flow << YAML::BeginMap;
		out << YAML::Key << BEHAVIOUR_KEY << YAML::Value << static_cast<int>(r.stagger_behaviour);
		out << YAML::Key << STEP_KEY << YAML::Value << static_cast<int>(r.stagger_step);
		out << YAML::Key << MASK_KEY << YAML::Value << YAML::Hex << static_cast<int>(r.stagger_mask) << YAML::Dec;
		out << YAML::EndMap;
		out << YAML::Comment("taken off its first argument, room order");
		out << YAML::EndMap;
		out << YAML::Key << LIFE_STOCK_ITEM_KEY << YAML::Value << static_cast<int>(r.life_stock_item);
		out << YAML::Comment("this item is hidden at life_stock_max_health or once sold");
		out << YAML::Key << LIFE_STOCK_MAX_HEALTH_KEY << YAML::Value << StrPrintf("0x%X", r.life_stock_max_health);
		out << YAML::Key << ITEM_LIMIT_EXEMPT_ROOM_KEY << YAML::Value
			<< (r.item_limit_exempt_room < room_names.size() ? room_names[r.item_limit_exempt_room] : std::to_string(r.item_limit_exempt_room));
		out << YAML::Comment("other items past GetRemainingItemAllowedCount's allowance are hidden, but here");
		out << YAML::Key << OVERLAP_PARKING_SPRITE_KEY << YAML::Value << GetSpriteName(r.overlap_parking_sprite);
		out << YAML::Comment("as the room loads, a sprite placed where one spawned with it stands is moved off screen");
		out << YAML::Key << LIFE_STOCK_ALARM_KEY << YAML::Value << YAML::Flow << YAML::BeginMap;
		out << YAML::Key << BEEPS_KEY << YAML::Value << r.life_stock_alarm_beeps;
		out << YAML::Key << SOUND_KEY << YAML::Value << StrPrintf("0x%X", r.life_stock_alarm_sound);
		out << YAML::EndMap;
		out << YAML::Comment("a Life Stock with no sold flag, in the debug mode: a sound a frame as the room loads");
		out << YAML::Key << FLAG_HIDES_CLEAR_LATER_SLOTS_KEY << YAML::Value << r.flag_hides_clear_later_slots;
		out << YAML::Comment("read-only: " + RomLabels::Sprites::SPRITE_HIDE_FIX + " (a cleared room's or opened sprite door's end of "
			"the list, as the room loads, is written over every later slot too; without it those keep their sprites behind the end, "
			"which a spawn into the end slot brings back)");
	}
	out << YAML::EndMap;
	return std::string(out.c_str()) + "\n";
}

bool SpriteData::ApplyEntitySpawnRulesYaml(const std::string& yaml, const std::vector<std::string>& room_names, std::string* error)
{
	const auto fail = [&](const std::string& reason)
	{
		if (error)
		{
			*error = reason;
		}
		Debug("Entity spawn rules not applied: " + reason);
		return false;
	};
	// Every key must be present, and no other.
	const auto check_keys = [](const YAML::Node& node, const std::string& where, const std::vector<std::string>& keys)
	{
		if (!node || !node.IsMap())
		{
			throw std::runtime_error(where + " must be a map.");
		}
		// (yaml-cpp keeps a key given twice, and node[key] would quietly give the first)
		std::set<std::string> seen;
		for (const auto& entry : node)
		{
			const auto key = entry.first.as<std::string>();
			if (std::find(keys.cbegin(), keys.cend(), key) == keys.cend())
			{
				throw std::runtime_error(where + " has an unknown key '" + key + "'.");
			}
			if (!seen.insert(key).second)
			{
				throw std::runtime_error(where + " has '" + key + "' twice.");
			}
		}
		for (const auto& key : keys)
		{
			if (!node[key])
			{
				throw std::runtime_error(where + " lacks '" + key + "'.");
			}
		}
	};
	const auto read_int = [](const YAML::Node& node, const std::string& what, int min, int max)
	{
		if (!node || !node.IsScalar())
		{
			throw std::runtime_error(what + " must be a number.");
		}
		const int value = node.as<int>();
		if (value < min || value > max)
		{
			throw std::runtime_error(what + " must be between " + std::to_string(min) + " and " + std::to_string(max) + '.');
		}
		return static_cast<uint8_t>(value);
	};
	const auto read_sprite = [&](const YAML::Node& node, const std::string& what)
	{
		if (!node || !node.IsScalar() || m_ids.count(node.as<std::string>()) == 0)
		{
			throw std::runtime_error(what + " must name a sprite.");
		}
		return m_ids.at(node.as<std::string>());
	};
	std::optional<EntitySpawnRules> rules;
	try
	{
		const YAML::Node root = YAML::Load(yaml);
		if (!root.IsNull() && !root.IsMap())
		{
			return fail("The entity spawn rules must be a map.");
		}
		if (root.size() > 0)
		{
			check_keys(root, "The entity spawn rules", { SPEEDS_KEY, FIRST_ITEM_TYPE_KEY, ITEM_KEY, CHEST_KEY, WIDE_CENTRING_KEY,
				ANIMATION_FLAGS_OFFSET_KEY, SPAWN_POSES_KEY, ITEM_DROP_CHANCES_KEY, BEHAVIOURS_KEY, LIFE_STOCK_ITEM_KEY,
				LIFE_STOCK_MAX_HEALTH_KEY, ITEM_LIMIT_EXEMPT_ROOM_KEY, OVERLAP_PARKING_SPRITE_KEY, LIFE_STOCK_ALARM_KEY,
				FLAG_HIDES_CLEAR_LATER_SLOTS_KEY });
			EntitySpawnRules r;
			const auto& speeds = root[SPEEDS_KEY];
			if (!speeds.IsSequence() || speeds.size() != r.speeds.size())
			{
				return fail(StrPrintf("%s must list %d speeds.", SPEEDS_KEY, static_cast<int>(r.speeds.size())));
			}
			for (std::size_t i = 0; i < r.speeds.size(); ++i)
			{
				r.speeds[i] = read_int(speeds[i], SPEEDS_KEY, 0, 0xFF);
			}
			r.first_item_type = read_int(root[FIRST_ITEM_TYPE_KEY], FIRST_ITEM_TYPE_KEY, 0, 0xFF);
			const auto& item = root[ITEM_KEY];
			check_keys(item, ITEM_KEY, { SPRITE_KEY, ANIMATION_MASK_KEY, ANIMATION_SHIFT_KEY, FRAME_MASK_KEY });
			r.item_sprite = read_sprite(item[SPRITE_KEY], std::string(ITEM_KEY) + '.' + SPRITE_KEY);
			r.item_animation_mask = read_int(item[ANIMATION_MASK_KEY], std::string(ITEM_KEY) + '.' + ANIMATION_MASK_KEY, 0, 0xFF);
			r.item_animation_shift = read_int(item[ANIMATION_SHIFT_KEY], std::string(ITEM_KEY) + '.' + ANIMATION_SHIFT_KEY, 0, 0xFF);
			r.item_frame_mask = read_int(item[FRAME_MASK_KEY], std::string(ITEM_KEY) + '.' + FRAME_MASK_KEY, 0, 0xFF);
			const auto& chest = root[CHEST_KEY];
			check_keys(chest, CHEST_KEY, { SPRITE_KEY, OPENED_FRAME_KEY, OPENED_SIZE_KEY, OPENED_HEIGHT_KEY });
			r.chest_sprite = read_sprite(chest[SPRITE_KEY], std::string(CHEST_KEY) + '.' + SPRITE_KEY);
			r.chest_opened_frame = read_int(chest[OPENED_FRAME_KEY], std::string(CHEST_KEY) + '.' + OPENED_FRAME_KEY, 0, 0xFF);
			r.chest_opened_size = read_int(chest[OPENED_SIZE_KEY], std::string(CHEST_KEY) + '.' + OPENED_SIZE_KEY, 0, 0xFF);
			r.chest_opened_height = read_int(chest[OPENED_HEIGHT_KEY], std::string(CHEST_KEY) + '.' + OPENED_HEIGHT_KEY, 0, 0xFF);
			const auto& wide = root[WIDE_CENTRING_KEY];
			check_keys(wide, WIDE_CENTRING_KEY, { MIN_SIZE_KEY, OFFSET_KEY });
			r.wide_min_size = read_int(wide[MIN_SIZE_KEY], std::string(WIDE_CENTRING_KEY) + '.' + MIN_SIZE_KEY, 0, 0xFF);
			r.wide_offset = read_int(wide[OFFSET_KEY], std::string(WIDE_CENTRING_KEY) + '.' + OFFSET_KEY, 0, 0xFF);
			const auto& flags = root[ANIMATION_FLAGS_OFFSET_KEY];
			check_keys(flags, ANIMATION_FLAGS_OFFSET_KEY, { ANIMATION_FLAGS_KEY, OFFSET_KEY });
			r.animation_offset_flags = read_int(flags[ANIMATION_FLAGS_KEY], std::string(ANIMATION_FLAGS_OFFSET_KEY) + '.' + ANIMATION_FLAGS_KEY, 0, 0xFF);
			r.animation_offset = read_int(flags[OFFSET_KEY], std::string(ANIMATION_FLAGS_OFFSET_KEY) + '.' + OFFSET_KEY, 0, 0xFF);
			const auto& poses = root[SPAWN_POSES_KEY];
			if (!poses.IsMap())
			{
				return fail(std::string(SPAWN_POSES_KEY) + " must be a map keyed by sprite name.");
			}
			for (const auto& entry : poses)
			{
				const std::string where = std::string(SPAWN_POSES_KEY) + '.' + entry.first.as<std::string>();
				const auto sprite = read_sprite(entry.first, where);
				check_keys(entry.second, where, { ANIMATION_KEY, FRAME_KEY, FLIP_WITH_FACING_KEY });
				EntitySpawnRules::SpawnPose pose;
				pose.animation = read_int(entry.second[ANIMATION_KEY], where + '.' + ANIMATION_KEY, 0, 0xFF);
				pose.frame = read_int(entry.second[FRAME_KEY], where + '.' + FRAME_KEY, 0, 0xFF);
				pose.flip_with_facing = entry.second[FLIP_WITH_FACING_KEY].as<bool>();
				if (!r.spawn_poses.emplace(sprite, pose).second)
				{
					return fail(where + " is given twice.");
				}
			}
			const auto& chances = root[ITEM_DROP_CHANCES_KEY];
			if (!chances.IsSequence() || chances.size() != r.item_drop_chances.size())
			{
				return fail(StrPrintf("%s must list %d chances.", ITEM_DROP_CHANCES_KEY, static_cast<int>(r.item_drop_chances.size())));
			}
			for (std::size_t i = 0; i < r.item_drop_chances.size(); ++i)
			{
				int value = 0;
				if (!chances[i].IsScalar() || !YAML::convert<int>::decode(chances[i], value) || !InRange(value, 0, 0xFFFF))
				{
					return fail(std::string(ITEM_DROP_CHANCES_KEY) + " must hold numbers between 0 and 65535.");
				}
				r.item_drop_chances[i] = static_cast<uint16_t>(value);
			}
			const auto& behaviours = root[BEHAVIOURS_KEY];
			check_keys(behaviours, BEHAVIOURS_KEY, { ITEM_KEY, STAGGER_KEY });
			const auto script = [&](const YAML::Node& node, const std::string& what)
			{
				int value = 0;
				if (!node || !node.IsScalar() || !YAML::convert<int>::decode(node, value) || !InRange(value, 0, Behaviours::MAX_SCRIPTS - 1))
				{
					throw std::runtime_error(what + StrPrintf(" must be a behaviour script, 0 to %d.", Behaviours::MAX_SCRIPTS - 1));
				}
				return static_cast<uint16_t>(value);
			};
			r.item_behaviour = script(behaviours[ITEM_KEY], std::string(BEHAVIOURS_KEY) + '.' + ITEM_KEY);
			const auto& stagger = behaviours[STAGGER_KEY];
			const std::string stagger_name = std::string(BEHAVIOURS_KEY) + '.' + STAGGER_KEY;
			check_keys(stagger, stagger_name, { BEHAVIOUR_KEY, STEP_KEY, MASK_KEY });
			r.stagger_behaviour = script(stagger[BEHAVIOUR_KEY], stagger_name + '.' + BEHAVIOUR_KEY);
			r.stagger_step = read_int(stagger[STEP_KEY], stagger_name + '.' + STEP_KEY, 0, 0xFF);
			r.stagger_mask = read_int(stagger[MASK_KEY], stagger_name + '.' + MASK_KEY, 0, 0xFF);
			r.life_stock_item = read_int(root[LIFE_STOCK_ITEM_KEY], LIFE_STOCK_ITEM_KEY, 0, 0xFF);
			int max_health = 0;
			const auto& max_health_node = root[LIFE_STOCK_MAX_HEALTH_KEY];
			if (!max_health_node.IsScalar() || !YAML::convert<int>::decode(max_health_node, max_health) || !InRange(max_health, 0, 0xFFFF))
			{
				return fail(std::string(LIFE_STOCK_MAX_HEALTH_KEY) + " must be a number between 0 and 65535.");
			}
			r.life_stock_max_health = static_cast<uint16_t>(max_health);
			const auto& room = root[ITEM_LIMIT_EXEMPT_ROOM_KEY];
			const auto room_it = room.IsScalar() ? std::find(room_names.cbegin(), room_names.cend(), room.as<std::string>()) : room_names.cend();
			if (room_it == room_names.cend())
			{
				return fail(std::string(ITEM_LIMIT_EXEMPT_ROOM_KEY) + " must name a room.");
			}
			r.item_limit_exempt_room = static_cast<uint16_t>(room_it - room_names.cbegin());
			r.overlap_parking_sprite = read_sprite(root[OVERLAP_PARKING_SPRITE_KEY], OVERLAP_PARKING_SPRITE_KEY);
			const auto& alarm = root[LIFE_STOCK_ALARM_KEY];
			check_keys(alarm, LIFE_STOCK_ALARM_KEY, { BEEPS_KEY, SOUND_KEY });
			const auto read_number = [&](const YAML::Node& node, const char* key, int min, int max)
			{
				int value = 0;
				if (!node.IsScalar() || !YAML::convert<int>::decode(node, value) || !InRange(value, min, max))
				{
					throw std::runtime_error(std::string(LIFE_STOCK_ALARM_KEY) + '.' + key + " must be a number between " +
						std::to_string(min) + " and " + std::to_string(max) + '.');
				}
				return value;
			};
			r.life_stock_alarm_beeps = static_cast<uint32_t>(read_number(alarm[BEEPS_KEY], BEEPS_KEY, 1, 0x10000));
			r.life_stock_alarm_sound = static_cast<uint16_t>(read_number(alarm[SOUND_KEY], SOUND_KEY, 0, 0xFFFF));
			const auto& later = root[FLAG_HIDES_CLEAR_LATER_SLOTS_KEY];
			if (!later.IsScalar() || !YAML::convert<bool>::decode(later, r.flag_hides_clear_later_slots))
			{
				return fail(std::string(FLAG_HIDES_CLEAR_LATER_SLOTS_KEY) + " must be true or false.");
			}
			rules = r;
		}
	}
	catch (const std::exception& e)
	{
		return fail(e.what());
	}
	if (const auto reason = CheckEntitySpawnRules(rules))
	{
		return fail(*reason);
	}
	m_spawn_rules = rules;
	return true;
}

bool SpriteData::RomLoadEntitySpawnRules(const Rom& rom)
{
	using namespace RomLabels::Sprites;
	m_spawn_rules.reset();
	// Code that differs from the stock routine (a modified ROM) simply has no rules: nothing
	// here fails the load.
	const auto load = [&]() -> std::optional<EntitySpawnRules>
	{
		const auto word = [&](uint32_t address) { return rom.read<uint16_t>(address); };
		if (!rom.address_exists(SPAWN_SPEED_TABLE))
		{
			return std::nullopt;
		}
		SpawnRuleOperands ops;
		const uint32_t table = rom.get_address(SPAWN_SPEED_TABLE);
		if (word(table - 2) != OP_BRA_S_OVER_SPEED_TABLE || word(table + SPEED_TABLE_SIZE) != OP_TST_B_A2)
		{
			return std::nullopt;
		}
		for (std::size_t i = 0; i < ops.speeds.size(); ++i)
		{
			ops.speeds[i] = rom.read<uint8_t>(static_cast<uint32_t>(table + i));
		}
		// The item drop chances, checked to be the table GetEnemyStats reads.
		if (!rom.address_exists(SPAWN_ITEM_DROP_CHANCES))
		{
			return std::nullopt;
		}
		const uint32_t chances = rom.get_address(SPAWN_ITEM_DROP_CHANCES);
		const uint32_t reader = chances - ITEM_DROP_READER_DISTANCE;
		if (word(reader) != OP_MOVE_W_PC_INDEX_TO_D16_A1 || word(reader + 2) != chances - (reader + 2) ||
			word(reader + 4) != SPRITE_ITEM_DROP_PROBABILITY)
		{
			return std::nullopt;
		}
		for (std::size_t i = 0; i < ops.item_drop_chances.size(); ++i)
		{
			ops.item_drop_chances[i] = word(static_cast<uint32_t>(chances + 2 * i));
		}
		const auto& codes = SpawnOperandCodes();
		for (std::size_t i = 0; i < codes.size(); ++i)
		{
			const auto& code = codes[i];
			if (!rom.address_exists(code.label))
			{
				return std::nullopt;
			}
			const uint32_t address = rom.get_address(code.label);
			if (code.displacement >= 0 && word(address + 2) != code.displacement)
			{
				return std::nullopt;
			}
			switch (code.kind)
			{
			case SpawnOperandKind::BYTE:
				if (word(address - 2) != code.opcode || word(address) > 0xFF)
				{
					return std::nullopt;
				}
				ops.values[i] = word(address);
				break;
			case SpawnOperandKind::WORD:
				if (word(address - 2) != code.opcode)
				{
					return std::nullopt;
				}
				ops.values[i] = word(address);
				break;
			case SpawnOperandKind::COUNT:
				if ((word(address) & ~OP_COUNT_MASK) != code.opcode)
				{
					return std::nullopt;
				}
				ops.values[i] = DecodeCount(word(address));
				break;
			}
		}
		const uint32_t frame_mask = rom.get_address(RomLabels::Sprites::SPAWN_ITEM_FRAME_MASK);
		const uint32_t mimic = rom.get_address(RomLabels::Sprites::SPAWN_MIMIC_SPRITE);
		if (word(frame_mask + 2) != OP_LSL_B_2_D0 || word(mimic + MIMIC_CLR_OFFSET) != OP_CLR_W_D16_A1 ||
			word(mimic + MIMIC_CLR_OFFSET + 2) != SPRITE_ANIMATION_FRAME)
		{
			return std::nullopt;
		}
		// The behaviour set-up around its operands: the item test, the static sprite test before
		// the script is loaded, and the stagger, on one RAM byte cleared as the room loads.
		const uint32_t item = rom.get_address(SPAWN_ITEM_BEHAVIOUR);
		if (word(item - 8) != OP_MOVE_B_D16_A2_TO_D2 || word(item - 6) != ITEM_BEHAVIOUR_TEST_DISPLACEMENT ||
			word(item - 4) != OP_BNE_S_OVER_ITEM_BEHAVIOUR || word(item + 2) != OP_MOVE_W_D2_TO_D16_A1 ||
			word(item + 4) != SPRITE_BEHAVIOUR_LUT_INDEX)
		{
			return std::nullopt;
		}
		const uint32_t stagger = rom.get_address(SPAWN_STAGGER_BEHAVIOUR);
		for (const auto& code : STAGGER_CODE)
		{
			const uint16_t value = word(static_cast<uint32_t>(stagger + code.offset));
			if (code.value == BRANCH_ANY ? (value & 0xFF00) != OP_SPAWN_BNE_S : value != code.value)
			{
				return std::nullopt;
			}
		}
		const uint32_t stagger_ram = rom.read<uint32_t>(stagger + STAGGER_READ_FROM_BEHAVIOUR);
		const uint32_t clear = table - STAGGER_CLEAR_BEFORE_SPEED_TABLE;
		if (rom.get_address(SPAWN_STAGGER_STEP) != stagger + STAGGER_STEP_FROM_BEHAVIOUR ||
			rom.get_address(SPAWN_STAGGER_MASK) != stagger + STAGGER_MASK_FROM_BEHAVIOUR ||
			rom.read<uint32_t>(stagger + STAGGER_STEP_FROM_BEHAVIOUR + 2) != stagger_ram ||
			rom.read<uint32_t>(stagger + STAGGER_MASK_FROM_BEHAVIOUR + 2) != stagger_ram ||
			word(clear) != OP_CLR_B_ABS_L || rom.read<uint32_t>(clear + 2) != stagger_ram)
		{
			return std::nullopt;
		}
		auto rules = DecodeSpawnRules(ops);
		if (rules)
		{
			if (!ReadItemLimit(CodeShape::ReadRom(rom, ItemLimitShape()), *rules))
			{
				return std::nullopt;
			}
			rules->overlap_parking_sprite = static_cast<uint8_t>(CodeShape::ReadRom(rom, OverlapShape()).at("overlap_parking_sprite"));
			// (throws, giving no rules, unless _checkAndHide is one of the two builds' code)
			rules->flag_hides_clear_later_slots = RomFlagHidesClearLaterSlots(rom);
			m_spawn_pose_sprites = { static_cast<uint8_t>(ops.values[OPERAND_MIMIC_SPRITE]),
				static_cast<uint8_t>(ops.values[OPERAND_MUSHROOM_SPRITE]), static_cast<uint8_t>(ops.values[OPERAND_GHOST_SPRITE]) };
		}
		return rules;
	};
	try
	{
		m_spawn_rules = load();
	}
	catch (const std::exception&)
	{
		m_spawn_rules.reset();
	}
	// Only sprites that exist can be named.
	if (m_spawn_rules && (!IsSprite(m_spawn_rules->item_sprite) || !IsSprite(m_spawn_rules->chest_sprite) ||
		!IsSprite(m_spawn_rules->overlap_parking_sprite) ||
		!std::all_of(m_spawn_pose_sprites.cbegin(), m_spawn_pose_sprites.cend(), [this](uint8_t s) { return IsSprite(s); })))
	{
		m_spawn_rules.reset();
	}
	m_spawn_rules_orig = m_spawn_rules;
	return true;
}

bool SpriteData::RomPrepareInjectEntitySpawnRules(const Rom& rom)
{
	using namespace RomLabels::Sprites;
	// Nothing is written unless the code was recognised; its opcodes were checked then.
	if (!m_spawn_rules_orig || !m_spawn_rules)
	{
		return !m_spawn_rules;
	}
	if (CheckEntitySpawnRules(m_spawn_rules))
	{
		return false;
	}
	try
	{
		m_pending_writes.push_back({ SPAWN_ITEM_LIMIT_CODE, CodeShape::EncodeRom(rom, ItemLimitShape(), ItemLimitValues(*m_spawn_rules)) });
		m_pending_writes.push_back({ SPAWN_OVERLAP_CODE, CodeShape::EncodeRom(rom, OverlapShape(), OverlapValues(*m_spawn_rules)) });
	}
	catch (const std::exception&)
	{
		return false;
	}
	const auto ops = EncodeSpawnRules(*m_spawn_rules, m_spawn_pose_sprites);
	m_pending_writes.push_back({ SPAWN_SPEED_TABLE_SECTION, std::make_shared<ByteVector>(ops.speeds.cbegin(),
		ops.speeds.cbegin() + SPEED_TABLE_SIZE) });
	{
		auto chances = std::make_shared<ByteVector>();
		for (const auto chance : ops.item_drop_chances)
		{
			chances->push_back(static_cast<uint8_t>(chance >> 8));
			chances->push_back(static_cast<uint8_t>(chance & 0xFF));
		}
		m_pending_writes.push_back({ SPAWN_ITEM_DROP_CHANCES_SECTION, chances });
	}
	const auto& codes = SpawnOperandCodes();
	for (std::size_t i = 0; i < codes.size(); ++i)
	{
		const auto& code = codes[i];
		if (code.kind == SpawnOperandKind::COUNT)
		{
			// The count shares its word with the opcode, which is otherwise left as it was.
			m_pending_writes.push_back({ code.label, WordBytes(EncodeCount(code.opcode, ops.values[i])) });
		}
		else
		{
			m_pending_writes.push_back({ code.label, WordBytes(ops.values[i]) });
		}
	}
	return true;
}

int64_t SpriteData::ParseSpawnRuleOperand(const std::string& operand) const
{
	const std::string text = Trim(operand.substr(!operand.empty() && operand.front() == '#' ? 1 : 0));
	return AsmFile::ParseValue(text, m_sprite_constants);
}

namespace {

// The lines of InitialiseSprites holding the spawn rules: the speed table's dc.b, then one
// line per SpawnOperand. Empty unless all are found, with the shape the stock code has.
struct SpawnCodeLines
{
	AsmSource::CodeLine speed_table;
	std::vector<AsmSource::CodeLine> operands;
	// The item drop chance table's dc.w lines, one word each.
	std::vector<AsmSource::CodeLine> item_drop_chances;
};

std::optional<SpawnCodeLines> FindSpawnCode(const std::vector<std::string>& lines)
{
	using AsmSource::CodeLine;
	const auto& codes = SpawnOperandCodes();
	SpawnCodeLines found;
	std::map<std::string, std::vector<CodeLine>> routines;
	const auto routine = [&](const std::string& label) -> const std::vector<CodeLine>&
	{
		auto it = routines.find(label);
		if (it == routines.end())
		{
			it = routines.emplace(label, AsmSource::FindRoutine(lines, label)).first;
		}
		return it->second;
	};
	const auto is = [](const CodeLine& line, const std::string& mnemonic, const std::string& destination)
	{
		return line.mnemonic == mnemonic && line.operands.size() == 2 && AsmSource::IsImmediate(line) &&
			line.operands[1] == destination;
	};
	// The table is the first line of its routine, and the instruction after it is tst.b (a2).
	const auto& speed = routine(RomLabels::Sprites::SPAWN_SPEED_ROUTINE);
	if (speed.size() < 2 || speed[0].mnemonic != "dc.b" || speed[0].operands.size() != SPEED_TABLE_SIZE ||
		speed[1].mnemonic != "tst.b" || speed[1].operands != std::vector<std::string>{ "(a2)" })
	{
		return std::nullopt;
	}
	found.speed_table = speed[0];
	// The behaviour stagger is cleared as the room's entities start to load
	const auto& init = routine(SPAWN_INIT_ROUTINE);
	if (std::none_of(init.cbegin(), init.cend(), [](const CodeLine& line)
		{
			return line.mnemonic == "clr.b" && line.operands == std::vector<std::string>{ STAGGER_OPERAND };
		}))
	{
		return std::nullopt;
	}
	// The drop chance table is the first DROP_PROBABILITY_COUNT lines of its label, one dc.w
	// each, and GetEnemyStats reads it.
	const auto& chances = routine(RomLabels::Sprites::SPAWN_ITEM_DROP_CHANCES);
	if (chances.size() < SpriteData::DROP_PROBABILITY_COUNT)
	{
		return std::nullopt;
	}
	for (std::size_t i = 0; i < SpriteData::DROP_PROBABILITY_COUNT; ++i)
	{
		if (chances[i].mnemonic != "dc.w" || chances[i].operands.size() != 1)
		{
			return std::nullopt;
		}
		found.item_drop_chances.push_back(chances[i]);
	}
	const auto& reader = routine(RomLabels::Sprites::SPAWN_ITEM_DROP_ROUTINE);
	if (std::none_of(reader.cbegin(), reader.cend(), [](const CodeLine& line)
		{
			return line.mnemonic == "move.w" &&
				line.operands == std::vector<std::string>{ ITEM_DROP_READER_SOURCE, ITEM_DROP_READER_DESTINATION };
		}))
	{
		return std::nullopt;
	}
	// Each operand's instruction is the first that matches after the one before it, within
	// its routine.
	std::string current;
	std::size_t pos = 0;
	const auto line_is = [](const std::vector<CodeLine>& r, std::size_t at, const char* mnemonic,
		std::initializer_list<const char*> operands)
	{
		if (at >= r.size() || r[at].mnemonic != mnemonic || r[at].operands.size() != operands.size())
		{
			return false;
		}
		std::size_t i = 0;
		for (const auto* operand : operands)
		{
			// An empty operand matches any
			if (*operand != '\0' && r[at].operands[i] != operand)
			{
				return false;
			}
			++i;
		}
		return true;
	};
	for (const auto& code : codes)
	{
		if (code.routine != current)
		{
			current = code.routine;
			pos = 0;
		}
		const auto& r = routine(current);
		while (pos < r.size() && !is(r[pos], code.mnemonic, code.destination))
		{
			++pos;
		}
		if (pos >= r.size())
		{
			return std::nullopt;
		}
		const auto& line = r[pos++];
		found.operands.push_back(line);
		// The item frame mask is followed by lsl.b #2,d0, and the mimic's compare by a branch
		// and clr.w AnimationFrame(a1).
		if (&code == &codes[OPERAND_ITEM_FRAME_MASK] && (pos >= r.size() || r[pos].mnemonic != "lsl.b" ||
			r[pos].operands.size() != 2 || r[pos].operands[1] != "d0"))
		{
			return std::nullopt;
		}
		if (&code == &codes[OPERAND_MIMIC_SPRITE] && (pos + 1 >= r.size() || r[pos + 1].mnemonic != "clr.w" ||
			r[pos + 1].operands != std::vector<std::string>{ "AnimationFrame(a1)" }))
		{
			return std::nullopt;
		}
		// The item behaviour is loaded when the entry's low byte is 0, into BehaviourLUTIndex
		if (&code == &codes[OPERAND_ITEM_BEHAVIOUR] && (pos < 3 || !line_is(r, pos - 3, "move.b", { "1(a2)", "d2" }) ||
			!line_is(r, pos - 2, "bne.s", { "" }) || !line_is(r, pos, "move.w", { "d2", "BehaviourLUTIndex(a1)" })))
		{
			return std::nullopt;
		}
		// The static sprite test reads BehavParam before the script is loaded; the stagger is
		// for the index loaded, and is taken off BehavParam, then stepped (the step and mask
		// operands next, in that order)
		if (&code == &codes[OPERAND_STAGGER_BEHAVIOUR])
		{
			const std::size_t at = pos - 1;
			if (at < 13 || !line_is(r, at - 13, "tst.b", { "Speed(a1)" }) || !line_is(r, at - 12, "bne.s", { "" }) ||
				!line_is(r, at - 11, "tst.w", { "BehavParam(a1)" }) || !line_is(r, at - 10, "bne.s", { "" }) ||
				!line_is(r, at - 9, "btst", { "", "InteractFlags(a1)" }) || !line_is(r, at - 8, "bne.s", { "" }) ||
				!line_is(r, at - 7, "bset", { "", "FallRate(a1)" }) || !line_is(r, at - 6, "move.w", { "", "SpriteUnderneath(a1)" }) ||
				!line_is(r, at - 5, "movea.l", { "a1", "a5" }) || !line_is(r, at - 4, "move.w", { "BehaviourLUTIndex(a1)", "d0" }) ||
				!line_is(r, at - 3, "movem.l", { "d0/a1", "-(sp)" }) || !line_is(r, at - 2, "jsr", { "(j_LoadSpriteBehaviour).l" }) ||
				!line_is(r, at - 1, "movem.l", { "(sp)+", "d0/a1" }) || !line_is(r, at + 1, "bne.s", { "" }) ||
				!line_is(r, at + 2, "move.b", { STAGGER_OPERAND, "d0" }) || !line_is(r, at + 3, "sub.b", { "d0", "BehavParam(a1)" }) ||
				!line_is(r, at + 4, "addq.b", { "", STAGGER_OPERAND }) || !line_is(r, at + 5, "andi.b", { "", STAGGER_OPERAND }))
			{
				return std::nullopt;
			}
		}
	}
	return found;
}

} // namespace

bool SpriteData::AsmLoadEntitySpawnRules()
{
	m_spawn_rules.reset();
	if (m_spawn_code_file.empty())
	{
		m_spawn_code_file = RomLabels::Sprites::SPAWN_CODE_FILE;
	}
	m_sprite_constants.clear();
	// A project whose code differs from the stock routine simply has no rules: nothing here
	// fails the load.
	try
	{
		if (!m_sprite_constants_file.empty() && std::filesystem::exists(GetBasePath() / m_sprite_constants_file))
		{
			m_sprite_constants = AsmFile::ParseDefines((GetBasePath() / m_sprite_constants_file).string(), GetBasePath());
		}
		// The item behaviour is a BHVS_* constant (behaviourscripts.inc), among the disassembly's
		// other defines. Without them, that operand doesn't parse and there are no rules.
		try
		{
			for (const auto& define : AsmFile::LoadDefines(GetAsmFilename(), GetBasePath(), RomLabels::DEFINES_SECTION))
			{
				m_sprite_constants.insert(define);
			}
		}
		catch (const std::exception&)
		{
		}
		const auto spawn_lines = AsmSource::ReadLines(GetBasePath() / m_spawn_code_file);
		const auto code = FindSpawnCode(spawn_lines);
		if (code)
		{
			SpawnRuleOperands ops;
			bool valid = true;
			for (std::size_t i = 0; i < ops.speeds.size(); ++i)
			{
				const int64_t value = i < SPEED_TABLE_SIZE ? ParseSpawnRuleOperand(code->speed_table.operands[i])
					: (i == SPEED_TABLE_SIZE ? (OP_TST_B_A2 >> 8) : (OP_TST_B_A2 & 0xFF));
				valid = valid && InRange(value, 0, 0xFF);
				ops.speeds[i] = static_cast<uint8_t>(value);
			}
			for (std::size_t i = 0; i < ops.item_drop_chances.size(); ++i)
			{
				const int64_t value = ParseSpawnRuleOperand(code->item_drop_chances[i].operands[0]);
				valid = valid && InRange(value, 0, 0xFFFF);
				ops.item_drop_chances[i] = static_cast<uint16_t>(value);
			}
			const auto& codes = SpawnOperandCodes();
			for (std::size_t i = 0; i < codes.size(); ++i)
			{
				const int64_t value = ParseSpawnRuleOperand(code->operands[i].operands[0]);
				switch (codes[i].kind)
				{
				case SpawnOperandKind::BYTE:
					valid = valid && InRange(value, 0, 0xFF);
					break;
				case SpawnOperandKind::WORD:
					valid = valid && InRange(value, 0, 0xFFFF);
					break;
				case SpawnOperandKind::COUNT:
					valid = valid && InRange(value, 1, 8);
					break;
				}
				ops.values[i] = static_cast<uint16_t>(value);
			}
			if (valid)
			{
				m_spawn_rules = DecodeSpawnRules(ops);
				if (m_spawn_rules && !ReadItemLimit(CodeShape::ReadAsm(spawn_lines, ItemLimitShape(), m_sprite_constants), *m_spawn_rules))
				{
					m_spawn_rules.reset();
				}
				if (m_spawn_rules)
				{
					m_spawn_rules->overlap_parking_sprite = static_cast<uint8_t>(
						CodeShape::ReadAsm(spawn_lines, OverlapShape(), m_sprite_constants).at("overlap_parking_sprite"));
					// (throws, giving no rules, unless _checkAndHide is the stock code and the build
					// gives FIX_SPRITE_HIDE)
					m_spawn_rules->flag_hides_clear_later_slots = AsmFlagHidesClearLaterSlots(GetAsmFilename(), GetBasePath());
				}
				m_spawn_pose_sprites = { static_cast<uint8_t>(ops.values[OPERAND_MIMIC_SPRITE]),
					static_cast<uint8_t>(ops.values[OPERAND_MUSHROOM_SPRITE]), static_cast<uint8_t>(ops.values[OPERAND_GHOST_SPRITE]) };
			}
		}
	}
	catch (const std::exception&)
	{
		m_spawn_rules.reset();
	}
	if (m_spawn_rules && (!IsSprite(m_spawn_rules->item_sprite) || !IsSprite(m_spawn_rules->chest_sprite) ||
		!IsSprite(m_spawn_rules->overlap_parking_sprite) ||
		!std::all_of(m_spawn_pose_sprites.cbegin(), m_spawn_pose_sprites.cend(), [this](uint8_t s) { return IsSprite(s); })))
	{
		m_spawn_rules.reset();
	}
	m_spawn_rules_orig = m_spawn_rules;
	return true;
}

bool SpriteData::AsmSaveEntitySpawnRules(const std::filesystem::path& dir)
{
	if (!m_spawn_rules_orig || !m_spawn_rules)
	{
		return !m_spawn_rules;
	}
	if (CheckEntitySpawnRules(m_spawn_rules))
	{
		return false;
	}
	// Rewrites only the operands whose value changes, so an unchanged routine is left exactly
	// as it was - formatting, comments and constant names included. A rewritten line loses
	// its comment, which may describe the old value.
	try
	{
		const auto target = dir / m_spawn_code_file;
		const bool in_place = std::filesystem::exists(target);
		const auto source = in_place ? target : GetBasePath() / m_spawn_code_file;
		if (!std::filesystem::exists(source))
		{
			// A project without the code (one loaded from a ROM) has nowhere to write rules,
			// which is only a problem if they changed.
			return m_spawn_rules == m_spawn_rules_orig;
		}
		auto lines = AsmSource::ReadLines(source);
		const auto code = FindSpawnCode(lines);
		if (!code)
		{
			return false;
		}
		const auto ops = EncodeSpawnRules(*m_spawn_rules, m_spawn_pose_sprites);
		bool changed = false;
		bool speeds_changed = false;
		for (std::size_t i = 0; i < SPEED_TABLE_SIZE; ++i)
		{
			speeds_changed = speeds_changed || ParseSpawnRuleOperand(code->speed_table.operands[i]) != ops.speeds[i];
		}
		if (speeds_changed)
		{
			std::string text;
			for (std::size_t i = 0; i < SPEED_TABLE_SIZE; ++i)
			{
				text += StrPrintf(i == 0 ? "$%02X" : ",$%02X", ops.speeds[i]);
			}
			AsmSource::ReplaceOperand(lines, code->speed_table, text, true);
			AsmSource::SetComment(lines, code->speed_table.line, "");
			changed = true;
		}
		for (std::size_t i = 0; i < ops.item_drop_chances.size(); ++i)
		{
			if (ParseSpawnRuleOperand(code->item_drop_chances[i].operands[0]) != ops.item_drop_chances[i])
			{
				AsmSource::ReplaceOperand(lines, code->item_drop_chances[i], StrPrintf("$%04X", ops.item_drop_chances[i]));
				// The line's comment (e.g. "1/64") describes the old value.
				AsmSource::SetComment(lines, code->item_drop_chances[i].line, "");
				changed = true;
			}
		}
		const auto& codes = SpawnOperandCodes();
		for (std::size_t i = 0; i < codes.size(); ++i)
		{
			if (ParseSpawnRuleOperand(code->operands[i].operands[0]) != ops.values[i])
			{
				AsmSource::ReplaceOperand(lines, code->operands[i], SpawnOperandText(codes[i], ops.values[i]));
				// The line's comment may describe the old value.
				AsmSource::SetComment(lines, code->operands[i].line, "");
				changed = true;
			}
		}
		// After the operands above, whose lines it doesn't share: it finds its lines again.
		changed = CodeShape::WriteAsm(lines, ItemLimitShape(), ItemLimitValues(*m_spawn_rules), m_sprite_constants) || changed;
		changed = CodeShape::WriteAsm(lines, OverlapShape(), OverlapValues(*m_spawn_rules), m_sprite_constants) || changed;
		if (!changed && in_place)
		{
			return true;
		}
		if (!CreateDirectoryTree(target))
		{
			return false;
		}
		std::ofstream ofs(target, std::ios::binary);
		for (const auto& line : lines)
		{
			ofs << line << '\n';
		}
		return ofs.good();
	}
	catch (const std::exception&)
	{
	}
	return false;
}

namespace {

// The code the physics rules are read from, as the stock routines have it.
// InitPlayerForRoom: andi.b #$C1,(a1) / ori.b #size,(a1)+ / move.b #height,(a1)+, writing the
// player's RotationAndSize (keeping its facing and bit 0) and then its Height.
constexpr uint16_t OP_ANDI_B_TO_A1 = 0x0211;
constexpr uint16_t OP_ORI_B_TO_A1_POSTINC = 0x0019;
constexpr uint16_t OP_MOVE_B_TO_A1_POSTINC = 0x12FC;
constexpr uint8_t PLAYER_KEPT_ROTATION_BITS = 0xC1;
constexpr uint8_t PLAYER_SIZE_BITS = 0x3E;
// Then andi.w #mask,(a1) / move.w #tile_source,(a1)+, writing its TileSource.
constexpr uint16_t OP_ANDI_W_TO_A1 = 0x0251;
constexpr uint16_t OP_MOVE_W_TO_A1_POSTINC = 0x32FC;
constexpr uint32_t HEIGHT_TO_TILE_SOURCE = 8;
// ProcessGravity: move.b FallAcceleration(pc,d0.w),d2, whose brief extension word indexes by
// d0.w (high byte 0) and holds the table's 8-bit displacement. The table ends with a pad byte.
constexpr uint16_t OP_MOVE_B_PC_INDEX_TO_D2 = 0x143B;
constexpr uint16_t EXT_INDEX_D0_W = 0x0000;
constexpr uint8_t FALL_STEPS_PAD = 0xFF;
// CalcSpriteHitbox: cmpi.b #sprite,(SpriteGraphic-CentreX)(a1) / bne.s _setZEnd /
// move.w (Z-CentreX)(a1),d3.
constexpr uint16_t OP_CMPI_B_TO_D16_A1 = 0x0C29;
constexpr uint16_t DISP_GRAPHIC_FROM_CENTRE_X = 0xFFF7;
constexpr uint16_t OP_MOVE_W_D16_A1_TO_D3 = 0x3629;
// The high byte of the short branches the shapes below use.
constexpr uint16_t OP_BRA_S = 0x6000;
constexpr uint16_t OP_BNE_S = 0x6600;
constexpr uint16_t OP_BCC_S = 0x6400;
constexpr uint16_t OP_BSR_W = 0x6100;
constexpr uint16_t BRANCH_OPCODE_MASK = 0xFF00;
// _cnHostile with FIX_COLL_1: cmpi.w #$0001,ItemDropProbability(a0) / bne.s _cnNext /
// tst.b GoldOrChestContents(a0) / beq.s _cnBox, then _cnNext. Without it, straight to _cnNext:
// lea SPRITE_SIZE(a0),a0 / addi.w #SPRITE_SIZE,d7.
constexpr std::array<uint16_t, 7> CN_HOSTILE_FIX_COLL_1 = { 0x0C68, 0x0001, 0x0078, 0x6606, 0x4A28, 0x0036, 0x67C0 };
constexpr std::array<uint16_t, 4> CN_NEXT = { 0x41E8, 0x0080, 0x0647, 0x0080 };
// CollisionDetectNonHostile starts this far before _cnHostile (the same code in every build).
constexpr uint32_t NON_HOSTILE_ENTRY_TO_HOSTILE = 0x64;
// _xxCollide: btst #STATUS_COLLIDED,(g_PlayerStatus).l / bne.s _xxHurtPush (FIX_COLL_2) or
// _xxCommit / bsr.w CollisionDetect, then _xxCollRes: bcc.s _xxCommit. Just before it,
// _xxHurtPush: bsr.w CollisionDetectNonHostile / bra.s _xxCollRes.
constexpr std::array<uint16_t, 4> COLLIDE_STATUS_TEST = { 0x0839, 0x0006, 0x00FF, 0x1146 };
constexpr uint32_t COLLIDE_BNE = 8;
constexpr uint32_t COLLIDE_BSR = 10;
constexpr uint32_t COLLIDE_RES = 14;
constexpr uint32_t HURT_PUSH_SIZE = 6;
const char* const COLLISION_DIRECTIONS[] = { "ne", "se", "sw", "nw" };

const char* const PHYSICS_PLAYER_KEY = "player";
const char* const PHYSICS_SIZE_KEY = "size";
const char* const PHYSICS_HEIGHT_KEY = "height";
const char* const PHYSICS_TILE_SOURCE_KEY = "tile_source";
const char* const PHYSICS_GRAVITY_KEY = "gravity";
const char* const PHYSICS_FALL_STEPS_KEY = "fall_steps";
const char* const PHYSICS_HITBOX_KEY = "hitbox";
const char* const PHYSICS_FLAT_TOP_SPRITE_KEY = "flat_top_sprite";
const char* const PHYSICS_COLLISION_KEY = "collision";
const char* const PHYSICS_BLOCKS_PERMANENT_KEY = "non_hostile_test_blocks_permanent";
const char* const PHYSICS_OVERLAPPING_MOVES_KEY = "overlapping_player_moves";
const char* const PHYSICS_TEST_NON_HOSTILE = "test_non_hostile";
const char* const PHYSICS_FLOORS_KEY = "floors";
const char* const PHYSICS_NOLE_STAIRCASE_KEY = "nole_staircase";
const char* const PHYSICS_UP_KEY = "up";
const char* const PHYSICS_DOWN_KEY = "down";
const char* const PHYSICS_SUB_Y_KEY = "sub_y";
const char* const PHYSICS_X_KEY = "x";
const char* const PHYSICS_Y_KEY = "y";
const char* const PHYSICS_Z_KEY = "z";
const char* const PHYSICS_LEVEL_KEY = "level";
const char* const PHYSICS_FLOOR_KEY = "floor";
const char* const PHYSICS_GODDESS_STATUE_KEY = "goddess_statue";
const char* const PHYSICS_EFFECT_KEY = "effect";
const char* const PHYSICS_HEALTH_KEY = "health";
const char* const PHYSICS_SOUND_KEY = "sound";
const char* const PHYSICS_UNTESTED = "untested";
const char* const PHYSICS_ARRIVAL_KEY = "arrival";
const char* const PHYSICS_PIT_DROP_KEY = "pit_drop";
const char* const PHYSICS_PIT_FALL_RATE_KEY = "pit_fall_rate";
const char* const PHYSICS_CLIMB_LIFT_KEY = "climb_lift";
const char* const PHYSICS_ELEVATOR_LIFT_KEY = "elevator_lift";

std::string RomAddressText(uint32_t address)
{
	return StrPrintf("$%06X", address);
}

// The physics rules in the ROM's code, but for the flat-top sprite's existence. Throws, saying
// which code is not as expected, if it is not the stock code.
SpriteData::PhysicsRules ReadRomPhysicsRules(const Rom& rom)
{
	namespace L = RomLabels::Sprites;
	const auto word = [&](uint32_t address) { return rom.read<uint16_t>(address); };
	const auto address = [&](const std::string& label)
	{
		if (!rom.address_exists(label))
		{
			throw std::runtime_error("this library has no address for " + label);
		}
		return rom.get_address(label);
	};
	const auto expect = [](bool ok, const std::string& what, uint32_t at)
	{
		if (!ok)
		{
			throw std::runtime_error(what + " at " + RomAddressText(at) + " isn't the code this library knows");
		}
	};
	const auto words_at = [&](uint32_t at, const auto& words)
	{
		for (std::size_t i = 0; i < words.size(); ++i)
		{
			if (word(static_cast<uint32_t>(at + 2 * i)) != words[i])
			{
				return false;
			}
		}
		return true;
	};
	SpriteData::PhysicsRules rules;

	const uint32_t size = address(L::PHYS_PLAYER_SIZE);
	const uint32_t height = address(L::PHYS_PLAYER_HEIGHT);
	expect(word(size - 6) == OP_ANDI_B_TO_A1 && word(size - 4) == PLAYER_KEPT_ROTATION_BITS &&
		word(size - 2) == OP_ORI_B_TO_A1_POSTINC && word(size) <= 0xFF && height == size + 4 &&
		word(height - 2) == OP_MOVE_B_TO_A1_POSTINC && word(height) <= 0xFF,
		"InitPlayerForRoom's player size and height (" + L::PHYS_PLAYER_FILE + ")", size);
	rules.player_size = static_cast<uint8_t>(word(size));
	rules.player_height = static_cast<uint8_t>(word(height));
	expect(word(height + 2) == OP_ANDI_W_TO_A1 && word(height + HEIGHT_TO_TILE_SOURCE - 2) == OP_MOVE_W_TO_A1_POSTINC,
		"InitPlayerForRoom's player TileSource (" + L::PHYS_PLAYER_FILE + ")", height + HEIGHT_TO_TILE_SOURCE);
	rules.player_tile_source = word(height + HEIGHT_TO_TILE_SOURCE);

	const uint32_t load = address(L::PHYS_FALL_ACCEL_LOAD);
	const auto section = rom.get_section(L::PHYS_FALL_ACCEL_SECTION);
	const uint16_t extension = word(load + 2);
	const uint32_t table = static_cast<uint32_t>(load + 2 + static_cast<int8_t>(extension & 0xFF));
	expect(word(load) == OP_MOVE_B_PC_INDEX_TO_D2 && (extension & 0xFF00) == EXT_INDEX_D0_W && table == section.begin &&
		section.size() == SpriteData::FALL_STEP_COUNT &&
		rom.read<uint8_t>(static_cast<uint32_t>(table + SpriteData::FALL_STEP_COUNT)) == FALL_STEPS_PAD,
		"ProcessGravity's FallAcceleration (" + L::PHYS_GRAVITY_FILE + ")", load);
	for (std::size_t i = 0; i < rules.fall_steps.size(); ++i)
	{
		rules.fall_steps[i] = rom.read<uint8_t>(static_cast<uint32_t>(table + i));
	}

	const uint32_t flat = address(L::PHYS_FLAT_TOP_CMP);
	expect(word(flat - 2) == OP_CMPI_B_TO_D16_A1 && word(flat) <= 0xFF && word(flat + 2) == DISP_GRAPHIC_FROM_CENTRE_X &&
		(word(flat + 4) & BRANCH_OPCODE_MASK) == OP_BNE_S && word(flat + 6) == OP_MOVE_W_D16_A1_TO_D3,
		"CalcSpriteHitbox's flat-top sprite compare (" + L::PHYS_HITBOX_FILE + ")", flat);
	rules.flat_top_sprite = static_cast<uint8_t>(word(flat));

	const uint32_t hostile = address(L::PHYS_NON_HOSTILE_HOSTILE);
	if (words_at(hostile, CN_NEXT))
	{
		rules.non_hostile_test_blocks_permanent = false;
	}
	else
	{
		expect(words_at(hostile, CN_HOSTILE_FIX_COLL_1) && words_at(hostile + 2 * CN_HOSTILE_FIX_COLL_1.size(), CN_NEXT),
			"CollisionDetectNonHostile's " + L::PHYS_NON_HOSTILE_LABEL + " (" + L::PHYS_COLLISION_FILE + ")", hostile);
		rules.non_hostile_test_blocks_permanent = true;
	}

	const uint32_t non_hostile_entry = hostile - NON_HOSTILE_ENTRY_TO_HOSTILE;
	const std::array<std::string, 4> collides = { L::PHYS_COLLIDE_NE, L::PHYS_COLLIDE_SE, L::PHYS_COLLIDE_SW, L::PHYS_COLLIDE_NW };
	std::optional<SpriteData::PhysicsRules::OverlappingMoves> moves;
	for (std::size_t i = 0; i < collides.size(); ++i)
	{
		const uint32_t at = address(collides[i]);
		const std::string what = StrPrintf(L::PHYS_COLLIDE_LABEL.c_str(), COLLISION_DIRECTIONS[i]) + " (" + L::PHYS_MOVEMENT_FILE + ")";
		const uint32_t hurt_push = at - HURT_PUSH_SIZE;
		const uint16_t bne = word(at + COLLIDE_BNE);
		const uint16_t bcc = word(at + COLLIDE_RES);
		const uint32_t bne_target = static_cast<uint32_t>(at + COLLIDE_BNE + 2 + static_cast<int8_t>(bne & 0xFF));
		const uint32_t commit = static_cast<uint32_t>(at + COLLIDE_RES + 2 + static_cast<int8_t>(bcc & 0xFF));
		const uint32_t hurt_push_call = static_cast<uint32_t>(hurt_push + 2 + static_cast<int16_t>(word(hurt_push + 2)));
		const uint16_t hurt_push_bra = word(hurt_push + 4);
		expect(words_at(at, COLLIDE_STATUS_TEST) && (bne & BRANCH_OPCODE_MASK) == OP_BNE_S && word(at + COLLIDE_BSR) == OP_BSR_W &&
			(bcc & BRANCH_OPCODE_MASK) == OP_BCC_S && word(hurt_push) == OP_BSR_W && hurt_push_call == non_hostile_entry &&
			(hurt_push_bra & BRANCH_OPCODE_MASK) == OP_BRA_S &&
			hurt_push + 4 + 2 + static_cast<int8_t>(hurt_push_bra & 0xFF) == at + COLLIDE_RES, what, at);
		SpriteData::PhysicsRules::OverlappingMoves found;
		if (bne_target == hurt_push)
		{
			found = SpriteData::PhysicsRules::OverlappingMoves::TEST_NON_HOSTILE;
		}
		else
		{
			expect(bne_target == commit, what, at);
			found = SpriteData::PhysicsRules::OverlappingMoves::UNTESTED;
		}
		if (moves && *moves != found)
		{
			throw std::runtime_error("the player's four " + StrPrintf(L::PHYS_COLLIDE_LABEL.c_str(), "xx") +
				" (" + L::PHYS_MOVEMENT_FILE + ") don't all test an overlapping player's moves the same way");
		}
		moves = found;
	}
	rules.overlapping_player_moves = *moves;
	return rules;
}

// The code lines under a label, up to the next label (local or not). Throws if there is no
// such label.
std::vector<AsmSource::CodeLine> AsmLabelBody(const std::vector<std::string>& lines, const std::string& label,
	const std::string& file)
{
	const auto label_of = [](const std::string& text) -> std::optional<std::string>
	{
		const std::size_t colon = text.find(':');
		if (!text.empty() && !std::isspace(static_cast<unsigned char>(text.front())) && text.front() != ';' &&
			colon != std::string::npos && colon > 0 && text.find_first_of(" \t;") > colon)
		{
			return text.substr(0, colon);
		}
		return std::nullopt;
	};
	std::vector<AsmSource::CodeLine> code;
	bool found = false;
	for (std::size_t i = 0; i < lines.size(); ++i)
	{
		const auto name = label_of(lines[i]);
		if (name)
		{
			if (found)
			{
				break;
			}
			found = *name == label;
			continue;
		}
		if (found)
		{
			if (auto line = AsmSource::ParseCodeLine(lines[i], i))
			{
				code.push_back(*line);
			}
		}
	}
	if (!found)
	{
		throw std::runtime_error(file + " has no " + label + " label");
	}
	return code;
}

bool IsCodeLine(const AsmSource::CodeLine& line, const std::string& mnemonic, const std::vector<std::string>& operands)
{
	return line.mnemonic == mnemonic && line.operands == operands;
}

// The lines of InitPlayerForRoom and FallAcceleration holding the writable physics rules.
struct PhysicsCodeLines
{
	AsmSource::CodeLine size;
	AsmSource::CodeLine height;
	// The move.w #tile_source,(a1)+ after them (read-only)
	AsmSource::CodeLine tile_source;
	// FallAcceleration's dc.b lines: the fall steps, then the pad byte.
	std::vector<AsmSource::CodeLine> fall_steps;
};

// Throws, saying what is not as expected, unless the code has the stock shape. value parses an
// operand (without its '#'): -1 if it can't.
PhysicsCodeLines FindPhysicsCode(const std::vector<std::string>& player_lines, const std::vector<std::string>& gravity_lines,
	const std::function<int64_t(const std::string&)>& value)
{
	namespace L = RomLabels::Sprites;
	PhysicsCodeLines found;
	const auto immediate = [&](const AsmSource::CodeLine& line) -> int64_t
	{
		return AsmSource::IsImmediate(line) ? value(line.operands.front().substr(1)) : -1;
	};
	// andi.b #$C1,(a1) / ori.b #size,(a1)+ / move.b #height,(a1)+ / andi.w #mask,(a1) /
	// move.w #tile_source,(a1)+, once
	const auto player = AsmSource::FindRoutine(player_lines, L::PHYS_PLAYER_ROUTINE);
	int matches = 0;
	for (std::size_t i = 0; i + 4 < player.size(); ++i)
	{
		const auto& andi = player[i];
		if (andi.mnemonic == "andi.b" && andi.operands.size() == 2 && andi.operands[1] == "(a1)" &&
			immediate(andi) == PLAYER_KEPT_ROTATION_BITS &&
			player[i + 1].mnemonic == "ori.b" && player[i + 1].operands.size() == 2 && player[i + 1].operands[1] == "(a1)+" &&
			AsmSource::IsImmediate(player[i + 1]) &&
			player[i + 2].mnemonic == "move.b" && player[i + 2].operands.size() == 2 && player[i + 2].operands[1] == "(a1)+" &&
			AsmSource::IsImmediate(player[i + 2]) &&
			player[i + 3].mnemonic == "andi.w" && player[i + 3].operands.size() == 2 && player[i + 3].operands[1] == "(a1)" &&
			AsmSource::IsImmediate(player[i + 3]) &&
			player[i + 4].mnemonic == "move.w" && player[i + 4].operands.size() == 2 && player[i + 4].operands[1] == "(a1)+" &&
			AsmSource::IsImmediate(player[i + 4]))
		{
			found.size = player[i + 1];
			found.height = player[i + 2];
			found.tile_source = player[i + 4];
			++matches;
		}
	}
	if (matches != 1)
	{
		throw std::runtime_error(L::PHYS_PLAYER_ROUTINE + " (" + L::PHYS_PLAYER_FILE + ") doesn't set the player's size, height "
			"and TileSource with andi.b #$C1,(a1) / ori.b #size,(a1)+ / move.b #height,(a1)+ / andi.w #mask,(a1) / "
			"move.w #tile_source,(a1)+, once");
	}
	// ProcessGravity reads FallAcceleration, whose dc.b lines give the steps and then the pad.
	const auto gravity = AsmSource::FindRoutine(gravity_lines, L::PHYS_GRAVITY_ROUTINE);
	const std::string load = L::PHYS_FALL_ACCEL_TABLE + "(pc,d0.w)";
	if (std::none_of(gravity.cbegin(), gravity.cend(), [&](const AsmSource::CodeLine& line) { return IsCodeLine(line, "move.b", { load, "d2" }); }))
	{
		throw std::runtime_error(L::PHYS_GRAVITY_ROUTINE + " (" + L::PHYS_GRAVITY_FILE + ") doesn't read move.b " + load + ",d2");
	}
	const auto table = AsmSource::FindRoutine(gravity_lines, L::PHYS_FALL_ACCEL_TABLE);
	std::size_t bytes = 0;
	for (const auto& line : table)
	{
		if (bytes > SpriteData::FALL_STEP_COUNT || line.mnemonic != "dc.b" || line.operands.empty())
		{
			break;
		}
		found.fall_steps.push_back(line);
		bytes += line.operands.size();
	}
	if (bytes != SpriteData::FALL_STEP_COUNT + 1 || value(found.fall_steps.back().operands.back()) != FALL_STEPS_PAD)
	{
		throw std::runtime_error(L::PHYS_FALL_ACCEL_TABLE + " (" + L::PHYS_GRAVITY_FILE + StrPrintf(") isn't %d dc.b steps and a $%02X pad byte",
			static_cast<int>(SpriteData::FALL_STEP_COUNT), FALL_STEPS_PAD));
	}
	return found;
}

// The flat-top sprite operand of CalcSpriteHitbox: cmpi.b #sprite,(SpriteGraphic-CentreX)(a1) /
// bne.s / move.w (Z-CentreX)(a1),d3, once. Throws unless it has that shape.
AsmSource::CodeLine FindFlatTopCode(const std::vector<std::string>& lines)
{
	namespace L = RomLabels::Sprites;
	const auto code = AsmSource::FindRoutine(lines, L::PHYS_HITBOX_ROUTINE);
	std::optional<AsmSource::CodeLine> found;
	int matches = 0;
	for (std::size_t i = 0; i + 2 < code.size(); ++i)
	{
		if (code[i].mnemonic == "cmpi.b" && code[i].operands.size() == 2 && AsmSource::IsImmediate(code[i]) &&
			code[i].operands[1] == "(SpriteGraphic-CentreX)(a1)" && code[i + 1].mnemonic == "bne.s" &&
			IsCodeLine(code[i + 2], "move.w", { "(Z-CentreX)(a1)", "d3" }))
		{
			found = code[i];
			++matches;
		}
	}
	if (matches != 1)
	{
		throw std::runtime_error(L::PHYS_HITBOX_ROUTINE + " (" + L::PHYS_HITBOX_FILE + ") doesn't compare the flat-top sprite with "
			"cmpi.b #sprite,(SpriteGraphic-CentreX)(a1) / bne.s / move.w (Z-CentreX)(a1),d3, once");
	}
	return *found;
}

// Throws unless _cnHostile and the four _xxCollide are the stock code, whose shape the build
// options FIX_COLL_1 and FIX_COLL_2 choose.
void CheckAsmCollisionVariants(const std::vector<std::string>& collision_lines, const std::vector<std::string>& movement_lines,
	const std::function<int64_t(const std::string&)>& value)
{
	namespace L = RomLabels::Sprites;
	const auto hostile = AsmLabelBody(collision_lines, L::PHYS_NON_HOSTILE_LABEL, L::PHYS_COLLISION_FILE);
	if (hostile.size() != 6 || !IsCodeLine(hostile[0], "if", { L::PHYS_FIX_COLL_1 }) ||
		hostile[1].mnemonic != "cmpi.w" || hostile[1].operands.size() != 2 || !AsmSource::IsImmediate(hostile[1]) ||
		value(hostile[1].operands[0].substr(1)) != 1 || hostile[1].operands[1] != "ItemDropProbability(a0)" ||
		!IsCodeLine(hostile[2], "bne.s", { "_cnNext" }) || !IsCodeLine(hostile[3], "tst.b", { "GoldOrChestContents(a0)" }) ||
		!IsCodeLine(hostile[4], "beq.s", { "_cnBox" }) || !IsCodeLine(hostile[5], "endif", {}))
	{
		throw std::runtime_error(L::PHYS_NON_HOSTILE_LABEL + " (" + L::PHYS_COLLISION_FILE + ") isn't the code this library knows "
			"(the permanent hostile test, under if " + L::PHYS_FIX_COLL_1 + ")");
	}
	for (const char* dir : COLLISION_DIRECTIONS)
	{
		const std::string collide = StrPrintf(L::PHYS_COLLIDE_LABEL.c_str(), dir);
		const std::string hurt_push = StrPrintf(L::PHYS_HURT_PUSH_LABEL.c_str(), dir);
		const std::string commit = StrPrintf(L::PHYS_COMMIT_LABEL.c_str(), dir);
		const auto code = AsmLabelBody(movement_lines, collide, L::PHYS_MOVEMENT_FILE);
		const auto push = AsmLabelBody(movement_lines, hurt_push, L::PHYS_MOVEMENT_FILE);
		if (code.size() != 7 || code[0].mnemonic != "btst" || code[0].operands.size() != 2 ||
			code[0].operands[1] != "(g_PlayerStatus).l" || !IsCodeLine(code[1], "if", { L::PHYS_FIX_COLL_2 }) ||
			!IsCodeLine(code[2], "bne.s", { hurt_push }) || !IsCodeLine(code[3], "else", {}) ||
			!IsCodeLine(code[4], "bne.s", { commit }) || !IsCodeLine(code[5], "endif", {}) ||
			!IsCodeLine(code[6], "bsr.w", { "CollisionDetect" }) ||
			push.size() != 2 || !IsCodeLine(push[0], "bsr.w", { "CollisionDetectNonHostile" }) || push[1].mnemonic != "bra.s")
		{
			throw std::runtime_error(collide + " (" + L::PHYS_MOVEMENT_FILE + ") isn't the code this library knows "
				"(the overlapping player's move test, under if " + L::PHYS_FIX_COLL_2 + ")");
		}
	}
}

// node, which must be a map with exactly these keys, each once (yaml-cpp keeps a repeated key, and
// node[key] would quietly give its first value)
void CheckPhysicsYamlKeys(const YAML::Node& node, const std::string& where, const std::vector<std::string>& keys)
{
	if (!node || !node.IsMap())
	{
		throw std::runtime_error(where + " must be a map.");
	}
	std::set<std::string> seen;
	for (const auto& entry : node)
	{
		const auto key = entry.first.as<std::string>();
		if (std::find(keys.cbegin(), keys.cend(), key) == keys.cend())
		{
			throw std::runtime_error(where + " has an unknown key '" + key + "'.");
		}
		if (!seen.insert(key).second)
		{
			throw std::runtime_error(where + " has '" + key + "' twice.");
		}
	}
	for (const auto& key : keys)
	{
		if (!node[key])
		{
			throw std::runtime_error(where + " lacks '" + key + "'.");
		}
	}
}

uint8_t ReadPhysicsYamlByte(const YAML::Node& node, const std::string& what)
{
	int value = 0;
	if (!node || !node.IsScalar() || !YAML::convert<int>::decode(node, value) || !InRange(value, 0, 0xFF))
	{
		throw std::runtime_error(what + " must be a number between 0 and 255.");
	}
	return static_cast<uint8_t>(value);
}

uint16_t ReadPhysicsYamlWord(const YAML::Node& node, const std::string& what)
{
	int value = 0;
	if (!node || !node.IsScalar() || !YAML::convert<int>::decode(node, value) || !InRange(value, 0, 0xFFFF))
	{
		throw std::runtime_error(what + " must be a number between 0 and 65535.");
	}
	return static_cast<uint16_t>(value);
}

bool ReadPhysicsYamlBool(const YAML::Node& node, const std::string& what)
{
	bool value = false;
	if (!node || !node.IsScalar() || !YAML::convert<bool>::decode(node, value))
	{
		throw std::runtime_error(what + " must be true or false.");
	}
	return value;
}

// HandleNoleStaircase (floortypes.asm), whole: up (facing south-west), then down (_noleDown,
// facing north-east). Each way the move's operands (x, y, z, level, floor) and those the code
// works out from them, which StaircaseValues writes and ReadStaircase checks: the flattened
// position's (x - z / 16, y + z / 16), HeightmapOffset's ($94 y - 2 x), the centre's and hitbox's
// (16 x, 16 y) and the camera's (16 x - z, 16 y + z).
const CodeShape::Shape& NoleStaircaseShape()
{
	namespace L = RomLabels::Sprites;
	static const CodeShape::Shape shape{ L::PHYS_NOLE_STAIRCASE_ROUTINE, L::PHYS_FLOOR_FILE, L::PHYS_NOLE_STAIRCASE_CODE, {
		{ "41f9 00ff 5400",                   "lea",    { "(Player_X).l", "a0" } },
		{ "1028 0004",                        "move.b", { "Player_RotationAndSize-Player_X(a0)", "d0" } },
		{ "0200 00c0",                        "andi.b", { "#$C0", "d0" } },
		{ "6700 0088",                        "beq.w",  { "_noleDown" } },
		{ "0c00 0080",                        "cmpi.b", { "#$80", "d0" } },
		{ "6600 007e",                        "bne.w",  { "_noleDone" } },
		{ "1028 0003",                        "move.b", { "SubY(a0)", "d0" } },
		{ "0200 00fe",                        "andi.b", { "#$FE", "d0" } },
		{ "0c00 {up_sub_y:b}",                "cmpi.b", { "#{up_sub_y}", "d0" } },
		{ "6600 006e",                        "bne.w",  { "_noleDone" } },
		{ "0610 {up_x:b}",                    "addi.b", { "#{up_x}", "(a0)" } },
		{ "0639 {up_x_flat:b} 00ff 1124",     "addi.b", { "#{up_x_flat}", "(g_PlayerXFlattened).l" } },
		{ "0428 {up_y:b} 0001",               "subi.b", { "#{up_y}", "Y(a0)" } },
		{ "0439 {up_y_flat:b} 00ff 1125",     "subi.b", { "#{up_y_flat}", "(g_PlayerYFlattened).l" } },
		{ "0668 {up_z:w} 0012",               "addi.w", { "#{up_z}", "Z(a0)" } },
		{ "0668 {up_z:w} 0054",               "addi.w", { "#{up_z}", "HitBoxZEnd(a0)" } },
		{ "117c {up_level:b} 0022",           "move.b", { "#{up_level}", "GroundHeight(a0)" } },
		{ "117c {up_floor:b} 0039",           "move.b", { "#{up_floor}", "FloorHeight(a0)" } },
		{ "0468 {up_hm:w} 0028",              "subi.w", { "#{up_hm}", "HeightmapOffset(a0)" } },
		{ "0668 {up_cx:w} 0014",              "addi.w", { "#{up_cx}", "CentreX(a0)" } },
		{ "0668 {up_cx:w} 0018",              "addi.w", { "#{up_cx}", "HitBoxXStart(a0)" } },
		{ "0668 {up_cx:w} 001a",              "addi.w", { "#{up_cx}", "HitBoxXEnd(a0)" } },
		{ "0679 {up_cam_x:w} 00ff 1200",      "addi.w", { "#{up_cam_x}", "(g_CameraFineX).l" } },
		{ "0468 {up_cy:w} 0016",              "subi.w", { "#{up_cy}", "CentreY(a0)" } },
		{ "0468 {up_cy:w} 001c",              "subi.w", { "#{up_cy}", "HitBoxYStart(a0)" } },
		{ "0468 {up_cy:w} 001e",              "subi.w", { "#{up_cy}", "HitBoxYEnd(a0)" } },
		{ "0479 {up_cam_y:w} 00ff 1202",      "subi.w", { "#{up_cam_y}", "(g_CameraFineY).l" } },
		{ "4e75",                             "rts",    {} },
		{ "1039 00ff 5403",                   "move.b", { "(Player_SubY).l", "d0" } },
		{ "0200 00fe",                        "andi.b", { "#$FE", "d0" } },
		{ "0c00 {down_sub_y:b}",              "cmpi.b", { "#{down_sub_y}", "d0" } },
		{ "66ee",                             "bne.s",  { "_noleDone" } },
		{ "0410 {down_x:b}",                  "subi.b", { "#{down_x}", "(a0)" } },
		{ "0439 {down_x_flat:b} 00ff 1124",   "subi.b", { "#{down_x_flat}", "(g_PlayerXFlattened).l" } },
		{ "0628 {down_y:b} 0001",             "addi.b", { "#{down_y}", "Y(a0)" } },
		{ "0639 {down_y_flat:b} 00ff 1125",   "addi.b", { "#{down_y_flat}", "(g_PlayerYFlattened).l" } },
		{ "0468 {down_z:w} 0012",             "subi.w", { "#{down_z}", "Z(a0)" } },
		{ "0468 {down_z:w} 0054",             "subi.w", { "#{down_z}", "HitBoxZEnd(a0)" } },
		{ "117c {down_level:b} 0022",         "move.b", { "#{down_level}", "GroundHeight(a0)" } },
		{ "117c {down_floor:b} 0039",         "move.b", { "#{down_floor}", "FloorHeight(a0)" } },
		{ "0668 {down_hm:w} 0028",            "addi.w", { "#{down_hm}", "HeightmapOffset(a0)" } },
		{ "0468 {down_cx:w} 0014",            "subi.w", { "#{down_cx}", "CentreX(a0)" } },
		{ "0468 {down_cx:w} 0018",            "subi.w", { "#{down_cx}", "HitBoxXStart(a0)" } },
		{ "0468 {down_cx:w} 001a",            "subi.w", { "#{down_cx}", "HitBoxXEnd(a0)" } },
		{ "0479 {down_cam_x:w} 00ff 1200",    "subi.w", { "#{down_cam_x}", "(g_CameraFineX).l" } },
		{ "0668 {down_cy:w} 0016",            "addi.w", { "#{down_cy}", "CentreY(a0)" } },
		{ "0668 {down_cy:w} 001c",            "addi.w", { "#{down_cy}", "HitBoxYStart(a0)" } },
		{ "0668 {down_cy:w} 001e",            "addi.w", { "#{down_cy}", "HitBoxYEnd(a0)" } },
		{ "0679 {down_cam_y:w} 00ff 1202",    "addi.w", { "#{down_cam_y}", "(g_CameraFineY).l" } },
		{ "4e75",                             "rts",    {} },
	}, {} };
	return shape;
}

// HandleGoddessStatue (floortypes.asm) to its sound: the latch (g_PrevGroundHeight's type), the
// standing test, the health test, then the effect, the health and the sound.
const CodeShape::Shape& GoddessStatueShape()
{
	namespace L = RomLabels::Sprites;
	static const CodeShape::Shape shape{ L::PHYS_GODDESS_STATUE_ROUTINE, L::PHYS_FLOOR_FILE, L::PHYS_GODDESS_STATUE_CODE, {
		{ "1239 00ff 1209",                   "move.b", { "(g_PrevGroundHeight+1).l", "d1" } },
		{ "0201 003f",                        "andi.b", { "#$3F", "d1" } },
		{ "0c01 002e",                        "cmpi.b", { "#FLOOR_GODDESS_STATUE", "d1" } },
		{ "675a",                             "beq.s",  { "_goddessDone" } },
		{ "6100 005a",                        "bsr.w",  { "_chkStandingOnFloor" } },
		{ "6454",                             "bcc.s",  { "_goddessDone" } },
		{ "33f9 00ff 5422 00ff 1208",         "move.w", { "(Player_GroundHeight).l", "(g_PrevGroundHeight).l" } },
		{ "3039 00ff 543e",                   "move.w", { "(Player_CurrentHealth).l", "d0" } },
		{ "b079 00ff 547e",                   "cmp.w",  { "(Player_MaxHealth).l", "d0" } },
		{ "673c",                             "beq.s",  { "_goddessDone" } },
		{ "303c {effect:w}",                  "move.w", { "#{effect}", "d0" } },
		{ "4eb9 0000 045e",                   "jsr",    { "(j_DoVisualEffect).l" } },
		{ "4eb9 0000 02a8",                   "jsr",    { "(j_FlushDMACopyQueue).l" } },
		{ "4eb9 0000 0242",                   "jsr",    { "(j_CopyBasePaletteToActivePalette).l" } },
		{ "4eb9 0000 02a8",                   "jsr",    { "(j_FlushDMACopyQueue).l" } },
		{ "303c {health:w}",                  "move.w", { "#{health}", "d0" } },
		{ "4bf9 00ff 5400",                   "lea",    { "(Player_X).l", "a5" } },
		{ "4eb9 0001 0338",                   "jsr",    { "(j_AddHealth).l" } },
		{ "4eb9 0001 036c",                   "jsr",    { "(j_MarkHUDForUpdate).l" } },
		{ "4eb9 0001 0340",                   "jsr",    { "(j_RefreshHUD).l" } },
		{ "4e40",                             "trap",   { "#$00" } },
		{ "{sound:w}",                        "dc.w",   { "{sound}" } },
	}, { { "effect", "VFX_" }, { "sound", "SND_" } } };
	return shape;
}

// SetPlayerArrivalZ (mapload.asm), whole: the pit's drop under the room's top and fall rate (mode
// 1), the platform's lift (mode 2) and the ladder's (the other modes). The call to
// GetHighestFloorUnder differs by release; the rest is the same code in every release.
const CodeShape::Shape& ArrivalShape()
{
	namespace L = RomLabels::Sprites;
	static const CodeShape::Shape shape{ L::PHYS_ARRIVAL_ROUTINE, L::PHYS_PLAYER_FILE, L::PHYS_ARRIVAL_CODE, {
		{ "4241",                             "clr.w",   { "d1" } },
		{ "1239 00ff 1131",                   "move.b",  { "(g_RoomMaxHeight).l", "d1" } },
		{ "343c {pit_fall_rate:b}",           "move.w",  { "#{pit_fall_rate}", "d2" } },
		{ "0401 {pit_drop:b}",                "subi.b",  { "#{pit_drop}", "d1" } },
		{ "0c00 0001",                        "cmpi.b",  { "#$01", "d0" } },
		{ "6700 0074",                        "beq.w",   { "_zApply" } },
		{ "48a7 9000",                        "movem.w", { "d0/d3", "-(sp)" } },
		{ "41f9 00ff 5400",                   "lea",     { "(Player_X).l", "a0" } },
		{ "3e3c ffff",                        "move.w",  { "#$FFFF", "d7" } },
		{ "6100 ????",                        "bsr.w",   { "GetHighestFloorUnder" } },
		{ "4c9f 0009",                        "movem.w", { "(sp)+", "d0/d3" } },
		{ "3204",                             "move.w",  { "d4", "d1" } },
		{ "4a00",                             "tst.b",   { "d0" } },
		{ "6738",                             "beq.s",   { "_zKeepDelta" } },
		{ "0c00 0002",                        "cmpi.b",  { "#$02", "d0" } },
		{ "662c",                             "bne.s",   { "_zSnapAbove" } },
		{ "3439 00ff 5412",                   "move.w",  { "(Player_Z).l", "d2" } },
		{ "9443",                             "sub.w",   { "d3", "d2" } },
		{ "4241",                             "clr.w",   { "d1" } },
		{ "1239 00ff 5422",                   "move.b",  { "(Player_GroundHeight).l", "d1" } },
		{ "e909",                             "lsl.b",   { "#4", "d1" } },
		{ "13c1 00ff 5439",                   "move.b",  { "d1", "(Player_FloorHeight).l" } },
		{ "d202",                             "add.b",   { "d2", "d1" } },
		{ "33c1 00ff 5412",                   "move.w",  { "d1", "(Player_Z).l" } },
		{ "1439 00ff 5420",                   "move.b",  { "(Player_FallRate).l", "d2" } },
		{ "0601 {elevator_lift:b}",           "addi.b",  { "#{elevator_lift}", "d1" } },
		{ "6024",                             "bra.s",   { "_zApply" } },
		{ "{climb_lift:q=5001}",              "addq.b",  { "#{climb_lift}", "d1" } },
		{ "4242",                             "clr.w",   { "d2" } },
		{ "601e",                             "bra.s",   { "_zApply" } },
		{ "3439 00ff 5412",                   "move.w",  { "(Player_Z).l", "d2" } },
		{ "4244",                             "clr.w",   { "d4" } },
		{ "1839 00ff 5439",                   "move.b",  { "(Player_FloorHeight).l", "d4" } },
		{ "9444",                             "sub.w",   { "d4", "d2" } },
		{ "13c1 00ff 5439",                   "move.b",  { "d1", "(Player_FloorHeight).l" } },
		{ "d242",                             "add.w",   { "d2", "d1" } },
		{ "1439 00ff 5420",                   "move.b",  { "(Player_FallRate).l", "d2" } },
		{ "33c1 00ff 5412",                   "move.w",  { "d1", "(Player_Z).l" } },
		{ "d239 00ff 5405",                   "add.b",   { "(Player_Height).l", "d1" } },
		{ "5301",                             "subq.b",  { "#1", "d1" } },
		{ "33c1 00ff 5454",                   "move.w",  { "d1", "(Player_HitBoxZEnd).l" } },
		{ "13c2 00ff 5420",                   "move.b",  { "d2", "(Player_FallRate).l" } },
		{ "4e75",                             "rts",     {} },
	}, {} };
	return shape;
}

CodeShape::Values ArrivalValues(const SpriteData::PhysicsRules& r)
{
	return { { "pit_drop", r.arrival.pit_drop }, { "pit_fall_rate", r.arrival.pit_fall_rate },
		{ "climb_lift", r.arrival.climb_lift }, { "elevator_lift", r.arrival.elevator_lift } };
}

void ReadArrivalRules(const CodeShape::Values& values, SpriteData::PhysicsRules& r)
{
	r.arrival.pit_drop = static_cast<uint8_t>(values.at("pit_drop"));
	r.arrival.pit_fall_rate = static_cast<uint8_t>(values.at("pit_fall_rate"));
	r.arrival.climb_lift = static_cast<uint8_t>(values.at("climb_lift"));
	r.arrival.elevator_lift = static_cast<uint8_t>(values.at("elevator_lift"));
}

// The operands of one way of the staircase, given its prefix ("up_" or "down_")
void StaircaseValues(const SpriteData::PhysicsRules::StaircaseMove& m, const std::string& way, CodeShape::Values& values)
{
	const int64_t x = m.x;
	const int64_t y = m.y;
	const int64_t z = m.z;
	values[way + "sub_y"] = m.sub_y;
	values[way + "x"] = x;
	values[way + "x_flat"] = x - z / 16;
	values[way + "y"] = y;
	values[way + "y_flat"] = y + z / 16;
	values[way + "z"] = z;
	values[way + "level"] = m.level;
	values[way + "floor"] = m.floor;
	values[way + "hm"] = 0x94 * y - 2 * x;
	values[way + "cx"] = 16 * x;
	values[way + "cam_x"] = 16 * x - z;
	values[way + "cy"] = 16 * y;
	values[way + "cam_y"] = 16 * y + z;
}

CodeShape::Values NoleStaircaseValues(const SpriteData::PhysicsRules& r)
{
	CodeShape::Values values;
	StaircaseValues(r.staircase_up, "up_", values);
	StaircaseValues(r.staircase_down, "down_", values);
	return values;
}

CodeShape::Values GoddessStatueValues(const SpriteData::PhysicsRules& r)
{
	return { { "effect", r.statue_effect }, { "health", r.statue_health }, { "sound", r.statue_sound } };
}

// One way of the staircase from the code's operands: throws unless the operands that follow from
// x, y and z are as StaircaseValues works them out
SpriteData::PhysicsRules::StaircaseMove ReadStaircase(const CodeShape::Values& values, const std::string& way)
{
	SpriteData::PhysicsRules::StaircaseMove m;
	m.sub_y = static_cast<uint8_t>(values.at(way + "sub_y"));
	m.x = static_cast<uint8_t>(values.at(way + "x"));
	m.y = static_cast<uint8_t>(values.at(way + "y"));
	m.z = static_cast<uint16_t>(values.at(way + "z"));
	m.level = static_cast<uint8_t>(values.at(way + "level"));
	m.floor = static_cast<uint8_t>(values.at(way + "floor"));
	CodeShape::Values derived;
	StaircaseValues(m, way, derived);
	for (const auto& [name, value] : derived)
	{
		if (values.at(name) != value)
		{
			throw std::runtime_error(RomLabels::Sprites::PHYS_NOLE_STAIRCASE_ROUTINE + " (" + RomLabels::Sprites::PHYS_FLOOR_FILE +
				") isn't the code this library knows: its " + name + " operand doesn't follow from the move's x, y and z");
		}
	}
	return m;
}

void ReadFloorRules(const CodeShape::Values& staircase, const CodeShape::Values& statue, SpriteData::PhysicsRules& r)
{
	r.staircase_up = ReadStaircase(staircase, "up_");
	r.staircase_down = ReadStaircase(staircase, "down_");
	r.statue_effect = static_cast<uint16_t>(statue.at("effect"));
	r.statue_health = static_cast<uint16_t>(statue.at("health"));
	r.statue_sound = static_cast<uint16_t>(statue.at("sound"));
}

// Why a staircase move can't be held by the code's operands, or nullopt if it can
std::optional<std::string> StaircaseProblem(const SpriteData::PhysicsRules::StaircaseMove& m, const std::string& way)
{
	const std::string what = "The Nole staircase's " + way + " move";
	if (m.z % 16 != 0)
	{
		return what + "'s z must be a multiple of 16: the flattened position moves by z / 16.";
	}
	if (m.z / 16 > m.x)
	{
		return what + "'s z must be at most 16 x: the camera's x moves by 16 x - z.";
	}
	if (m.y + m.z / 16 > 0xFF)
	{
		return what + "'s y + z / 16 must be at most 255: the flattened y moves by that much, in a byte.";
	}
	if (0x94 * m.y < 2 * m.x)
	{
		return what + "'s y must be at least x / 74: HeightmapOffset moves by $94 y - 2 x.";
	}
	return std::nullopt;
}

// Why the writable rules can't be held by the code's operands, or nullopt if they can.
std::optional<std::string> PhysicsValuesProblem(const SpriteData::PhysicsRules& r)
{
	if (r.player_size == 0 || (r.player_size & ~PLAYER_SIZE_BITS) != 0)
	{
		return StrPrintf("The player size must be an even number from 2 to %d: the other bits of its byte hold the facing.",
			PLAYER_SIZE_BITS);
	}
	if (r.player_height == 0)
	{
		return std::string("The player height must be at least 1.");
	}
	if (std::any_of(r.fall_steps.cbegin(), r.fall_steps.cend(), [](uint8_t step) { return step == 0; }))
	{
		return std::string("Every fall step must be at least 1: a step of 0 would stall a fall forever.");
	}
	if (auto problem = StaircaseProblem(r.staircase_up, "up"))
	{
		return problem;
	}
	if (auto problem = StaircaseProblem(r.staircase_down, "down"))
	{
		return problem;
	}
	if (r.arrival.climb_lift < 1 || r.arrival.climb_lift > 8)
	{
		return std::string("The ladder's arrival lift must be from 1 to 8: it is an addq's count.");
	}
	return std::nullopt;
}

// Throws unless the rules read from the code are ones the code can hold, so that they can be
// written back as they are.
void CheckLoadedPhysicsValues(const SpriteData::PhysicsRules& r)
{
	if (const auto problem = PhysicsValuesProblem(r))
	{
		throw std::runtime_error("the code holds values these rules can't: " + *problem);
	}
}

} // namespace

const std::optional<SpriteData::PhysicsRules>& SpriteData::GetPhysicsRules() const
{
	return m_physics_rules;
}

const std::string& SpriteData::GetPhysicsRulesError() const
{
	return m_physics_rules_error;
}

std::optional<std::string> SpriteData::CheckPhysicsRules(const std::optional<PhysicsRules>& rules) const
{
	if (!rules)
	{
		if (m_physics_rules_orig)
		{
			return "The physics rules cannot be removed: the code always applies them.";
		}
		return std::nullopt;
	}
	if (!m_physics_rules_orig)
	{
		return "The physics code was not recognised (" + m_physics_rules_error + "), so its rules cannot be set.";
	}
	const auto& r = *rules;
	const auto& orig = *m_physics_rules_orig;
	if (auto problem = PhysicsValuesProblem(r))
	{
		return problem;
	}
	if (r.player_tile_source != orig.player_tile_source)
	{
		return StrPrintf("The player's TileSource must stay $%04X: the sprite loaders build the same word, so it cannot be changed here.",
			orig.player_tile_source);
	}
	if (r.flat_top_sprite != orig.flat_top_sprite)
	{
		return "The flat-top sprite must stay " + GetSpriteName(orig.flat_top_sprite) +
			": other routines compare the same sprite, so it cannot be changed here.";
	}
	if (r.non_hostile_test_blocks_permanent != orig.non_hostile_test_blocks_permanent ||
		r.overlapping_player_moves != orig.overlapping_player_moves)
	{
		return "The collision rules (" + RomLabels::Sprites::PHYS_FIX_COLL_1 + " and " + RomLabels::Sprites::PHYS_FIX_COLL_2 +
			") are the build's code, so they cannot be changed here.";
	}
	if (auto problem = CombatCode::FloorDamageProblem(r, &orig))
	{
		return problem;
	}
	return std::nullopt;
}

bool SpriteData::SetPhysicsRules(const std::optional<PhysicsRules>& rules)
{
	if (CheckPhysicsRules(rules))
	{
		return false;
	}
	m_physics_rules = rules;
	return true;
}

std::string SpriteData::GetPhysicsRulesYaml() const
{
	YAML::Emitter out;
	out << YAML::BeginMap;
	if (m_physics_rules)
	{
		const auto& r = *m_physics_rules;
		out << YAML::Key << PHYSICS_PLAYER_KEY << YAML::Value << YAML::BeginMap;
		out << YAML::Key << PHYSICS_SIZE_KEY << YAML::Value << static_cast<int>(r.player_size);
		out << YAML::Key << PHYSICS_HEIGHT_KEY << YAML::Value << static_cast<int>(r.player_height);
		out << YAML::Key << PHYSICS_TILE_SOURCE_KEY << YAML::Value << StrPrintf("0x%04X", r.player_tile_source);
		out << YAML::Comment("read-only: written at every room load (bit 11 clear: unflipped)");
		out << YAML::EndMap;
		out << YAML::Key << PHYSICS_GRAVITY_KEY << YAML::Value << YAML::BeginMap;
		out << YAML::Key << PHYSICS_FALL_STEPS_KEY << YAML::Value << YAML::Flow << YAML::BeginSeq;
		for (const auto step : r.fall_steps)
		{
			out << static_cast<int>(step);
		}
		out << YAML::EndSeq;
		out << YAML::Comment("per frame of a fall, the last repeating");
		out << YAML::EndMap;
		out << YAML::Key << PHYSICS_HITBOX_KEY << YAML::Value << YAML::BeginMap;
		out << YAML::Key << PHYSICS_FLAT_TOP_SPRITE_KEY << YAML::Value << GetSpriteName(r.flat_top_sprite);
		out << YAML::Comment("read-only");
		out << YAML::EndMap;
		out << YAML::Key << PHYSICS_COLLISION_KEY << YAML::Value << YAML::BeginMap;
		out << YAML::Key << PHYSICS_BLOCKS_PERMANENT_KEY << YAML::Value << r.non_hostile_test_blocks_permanent;
		out << YAML::Comment("read-only: " + RomLabels::Sprites::PHYS_FIX_COLL_1);
		out << YAML::Key << PHYSICS_OVERLAPPING_MOVES_KEY << YAML::Value
			<< (r.overlapping_player_moves == PhysicsRules::OverlappingMoves::TEST_NON_HOSTILE ? PHYSICS_TEST_NON_HOSTILE : PHYSICS_UNTESTED);
		out << YAML::Comment("read-only: " + RomLabels::Sprites::PHYS_FIX_COLL_2 + " (" + PHYSICS_TEST_NON_HOSTILE + " or " + PHYSICS_UNTESTED + ")");
		out << YAML::EndMap;
		out << YAML::Key << PHYSICS_FLOORS_KEY << YAML::Value << YAML::BeginMap;
		out << YAML::Key << PHYSICS_NOLE_STAIRCASE_KEY << YAML::Value << YAML::BeginMap;
		for (const auto& [key, move] : { std::pair{ PHYSICS_UP_KEY, &r.staircase_up }, std::pair{ PHYSICS_DOWN_KEY, &r.staircase_down } })
		{
			out << YAML::Key << key << YAML::Value << YAML::Flow << YAML::BeginMap;
			out << YAML::Key << PHYSICS_SUB_Y_KEY << YAML::Value << static_cast<int>(move->sub_y);
			out << YAML::Key << PHYSICS_X_KEY << YAML::Value << static_cast<int>(move->x);
			out << YAML::Key << PHYSICS_Y_KEY << YAML::Value << static_cast<int>(move->y);
			out << YAML::Key << PHYSICS_Z_KEY << YAML::Value << static_cast<int>(move->z);
			out << YAML::Key << PHYSICS_LEVEL_KEY << YAML::Value << static_cast<int>(move->level);
			out << YAML::Key << PHYSICS_FLOOR_KEY << YAML::Value << static_cast<int>(move->floor);
			out << YAML::EndMap;
		}
		out << YAML::EndMap;
		out << YAML::Key << PHYSICS_GODDESS_STATUE_KEY << YAML::Value << YAML::Flow << YAML::BeginMap;
		out << YAML::Key << PHYSICS_EFFECT_KEY << YAML::Value << static_cast<int>(r.statue_effect);
		out << YAML::Key << PHYSICS_HEALTH_KEY << YAML::Value << YAML::Hex << static_cast<int>(r.statue_health);
		out << YAML::Key << PHYSICS_SOUND_KEY << YAML::Value << YAML::Hex << static_cast<int>(r.statue_sound);
		out << YAML::EndMap;
		CombatCode::EmitFloorDamageYaml(out, r);
		CombatCode::EmitFloorIceYaml(out, r);
		out << YAML::EndMap;
		out << YAML::Key << PHYSICS_ARRIVAL_KEY << YAML::Value << YAML::Flow << YAML::BeginMap;
		out << YAML::Key << PHYSICS_PIT_DROP_KEY << YAML::Value << static_cast<int>(r.arrival.pit_drop);
		out << YAML::Key << PHYSICS_PIT_FALL_RATE_KEY << YAML::Value << YAML::Hex << static_cast<int>(r.arrival.pit_fall_rate) << YAML::Dec;
		out << YAML::Key << PHYSICS_CLIMB_LIFT_KEY << YAML::Value << static_cast<int>(r.arrival.climb_lift);
		out << YAML::Key << PHYSICS_ELEVATOR_LIFT_KEY << YAML::Value << static_cast<int>(r.arrival.elevator_lift);
		out << YAML::EndMap;
		out << YAML::Comment("SetPlayerArrivalZ: down a pit, up a ladder, carried up");
	}
	out << YAML::EndMap;
	return std::string(out.c_str()) + "\n";
}

bool SpriteData::ApplyPhysicsRulesYaml(const std::string& yaml, std::string* error)
{
	const auto fail = [&](const std::string& reason)
	{
		if (error)
		{
			*error = reason;
		}
		Debug("Physics rules not applied: " + reason);
		return false;
	};
	const auto in = [](const char* section, const char* key) { return std::string(section) + '.' + key; };
	std::optional<PhysicsRules> rules;
	try
	{
		const YAML::Node root = YAML::Load(yaml);
		if (!root.IsNull() && !root.IsMap())
		{
			return fail("The physics rules must be a map.");
		}
		if (root.size() > 0)
		{
			CheckPhysicsYamlKeys(root, "The physics rules", { PHYSICS_PLAYER_KEY, PHYSICS_GRAVITY_KEY, PHYSICS_HITBOX_KEY, PHYSICS_COLLISION_KEY,
				PHYSICS_FLOORS_KEY, PHYSICS_ARRIVAL_KEY });
			PhysicsRules r;
			const auto& player = root[PHYSICS_PLAYER_KEY];
			CheckPhysicsYamlKeys(player, PHYSICS_PLAYER_KEY, { PHYSICS_SIZE_KEY, PHYSICS_HEIGHT_KEY, PHYSICS_TILE_SOURCE_KEY });
			r.player_size = ReadPhysicsYamlByte(player[PHYSICS_SIZE_KEY], in(PHYSICS_PLAYER_KEY, PHYSICS_SIZE_KEY));
			r.player_height = ReadPhysicsYamlByte(player[PHYSICS_HEIGHT_KEY], in(PHYSICS_PLAYER_KEY, PHYSICS_HEIGHT_KEY));
			r.player_tile_source = ReadPhysicsYamlWord(player[PHYSICS_TILE_SOURCE_KEY], in(PHYSICS_PLAYER_KEY, PHYSICS_TILE_SOURCE_KEY));
			const auto& gravity = root[PHYSICS_GRAVITY_KEY];
			CheckPhysicsYamlKeys(gravity, PHYSICS_GRAVITY_KEY, { PHYSICS_FALL_STEPS_KEY });
			const auto& steps = gravity[PHYSICS_FALL_STEPS_KEY];
			if (!steps.IsSequence() || steps.size() != r.fall_steps.size())
			{
				return fail(StrPrintf("%s must list %d steps.", in(PHYSICS_GRAVITY_KEY, PHYSICS_FALL_STEPS_KEY).c_str(),
					static_cast<int>(r.fall_steps.size())));
			}
			for (std::size_t i = 0; i < r.fall_steps.size(); ++i)
			{
				r.fall_steps[i] = ReadPhysicsYamlByte(steps[i], in(PHYSICS_GRAVITY_KEY, PHYSICS_FALL_STEPS_KEY));
			}
			const auto& hitbox = root[PHYSICS_HITBOX_KEY];
			CheckPhysicsYamlKeys(hitbox, PHYSICS_HITBOX_KEY, { PHYSICS_FLAT_TOP_SPRITE_KEY });
			const auto& sprite = hitbox[PHYSICS_FLAT_TOP_SPRITE_KEY];
			if (!sprite.IsScalar() || m_ids.count(sprite.as<std::string>()) == 0)
			{
				return fail(in(PHYSICS_HITBOX_KEY, PHYSICS_FLAT_TOP_SPRITE_KEY) + " must name a sprite.");
			}
			r.flat_top_sprite = m_ids.at(sprite.as<std::string>());
			const auto& collision = root[PHYSICS_COLLISION_KEY];
			CheckPhysicsYamlKeys(collision, PHYSICS_COLLISION_KEY, { PHYSICS_BLOCKS_PERMANENT_KEY, PHYSICS_OVERLAPPING_MOVES_KEY });
			r.non_hostile_test_blocks_permanent = ReadPhysicsYamlBool(collision[PHYSICS_BLOCKS_PERMANENT_KEY],
				in(PHYSICS_COLLISION_KEY, PHYSICS_BLOCKS_PERMANENT_KEY));
			const auto& moves = collision[PHYSICS_OVERLAPPING_MOVES_KEY];
			const std::string moves_name = moves.IsScalar() ? moves.as<std::string>() : std::string();
			if (moves_name == PHYSICS_TEST_NON_HOSTILE)
			{
				r.overlapping_player_moves = PhysicsRules::OverlappingMoves::TEST_NON_HOSTILE;
			}
			else if (moves_name == PHYSICS_UNTESTED)
			{
				r.overlapping_player_moves = PhysicsRules::OverlappingMoves::UNTESTED;
			}
			else
			{
				return fail(in(PHYSICS_COLLISION_KEY, PHYSICS_OVERLAPPING_MOVES_KEY) + " must be " + PHYSICS_TEST_NON_HOSTILE +
					" or " + PHYSICS_UNTESTED + '.');
			}
			const auto& floors = root[PHYSICS_FLOORS_KEY];
			CheckPhysicsYamlKeys(floors, PHYSICS_FLOORS_KEY, { PHYSICS_NOLE_STAIRCASE_KEY, PHYSICS_GODDESS_STATUE_KEY,
				CombatCode::FloorDamageKey(), CombatCode::FloorIceKey() });
			CombatCode::ReadFloorDamageYaml(floors[CombatCode::FloorDamageKey()], r, CheckPhysicsYamlKeys, ReadPhysicsYamlByte,
				ReadPhysicsYamlWord);
			CombatCode::ReadFloorIceYaml(floors[CombatCode::FloorIceKey()], r, CheckPhysicsYamlKeys, ReadPhysicsYamlByte);
			const auto& staircase = floors[PHYSICS_NOLE_STAIRCASE_KEY];
			const std::string staircase_at = in(PHYSICS_FLOORS_KEY, PHYSICS_NOLE_STAIRCASE_KEY);
			CheckPhysicsYamlKeys(staircase, staircase_at, { PHYSICS_UP_KEY, PHYSICS_DOWN_KEY });
			for (const auto& [key, move] : { std::pair{ PHYSICS_UP_KEY, &r.staircase_up }, std::pair{ PHYSICS_DOWN_KEY, &r.staircase_down } })
			{
				const auto& node = staircase[key];
				const std::string at = staircase_at + '.' + key;
				CheckPhysicsYamlKeys(node, at, { PHYSICS_SUB_Y_KEY, PHYSICS_X_KEY, PHYSICS_Y_KEY, PHYSICS_Z_KEY, PHYSICS_LEVEL_KEY,
					PHYSICS_FLOOR_KEY });
				move->sub_y = ReadPhysicsYamlByte(node[PHYSICS_SUB_Y_KEY], at + '.' + PHYSICS_SUB_Y_KEY);
				move->x = ReadPhysicsYamlByte(node[PHYSICS_X_KEY], at + '.' + PHYSICS_X_KEY);
				move->y = ReadPhysicsYamlByte(node[PHYSICS_Y_KEY], at + '.' + PHYSICS_Y_KEY);
				move->z = ReadPhysicsYamlWord(node[PHYSICS_Z_KEY], at + '.' + PHYSICS_Z_KEY);
				move->level = ReadPhysicsYamlByte(node[PHYSICS_LEVEL_KEY], at + '.' + PHYSICS_LEVEL_KEY);
				move->floor = ReadPhysicsYamlByte(node[PHYSICS_FLOOR_KEY], at + '.' + PHYSICS_FLOOR_KEY);
			}
			const auto& statue = floors[PHYSICS_GODDESS_STATUE_KEY];
			const std::string statue_at = in(PHYSICS_FLOORS_KEY, PHYSICS_GODDESS_STATUE_KEY);
			CheckPhysicsYamlKeys(statue, statue_at, { PHYSICS_EFFECT_KEY, PHYSICS_HEALTH_KEY, PHYSICS_SOUND_KEY });
			r.statue_effect = ReadPhysicsYamlWord(statue[PHYSICS_EFFECT_KEY], statue_at + '.' + PHYSICS_EFFECT_KEY);
			r.statue_health = ReadPhysicsYamlWord(statue[PHYSICS_HEALTH_KEY], statue_at + '.' + PHYSICS_HEALTH_KEY);
			r.statue_sound = ReadPhysicsYamlWord(statue[PHYSICS_SOUND_KEY], statue_at + '.' + PHYSICS_SOUND_KEY);
			const auto& arrival = root[PHYSICS_ARRIVAL_KEY];
			CheckPhysicsYamlKeys(arrival, PHYSICS_ARRIVAL_KEY, { PHYSICS_PIT_DROP_KEY, PHYSICS_PIT_FALL_RATE_KEY, PHYSICS_CLIMB_LIFT_KEY,
				PHYSICS_ELEVATOR_LIFT_KEY });
			r.arrival.pit_drop = ReadPhysicsYamlByte(arrival[PHYSICS_PIT_DROP_KEY], in(PHYSICS_ARRIVAL_KEY, PHYSICS_PIT_DROP_KEY));
			r.arrival.pit_fall_rate = ReadPhysicsYamlByte(arrival[PHYSICS_PIT_FALL_RATE_KEY], in(PHYSICS_ARRIVAL_KEY, PHYSICS_PIT_FALL_RATE_KEY));
			r.arrival.climb_lift = ReadPhysicsYamlByte(arrival[PHYSICS_CLIMB_LIFT_KEY], in(PHYSICS_ARRIVAL_KEY, PHYSICS_CLIMB_LIFT_KEY));
			r.arrival.elevator_lift = ReadPhysicsYamlByte(arrival[PHYSICS_ELEVATOR_LIFT_KEY], in(PHYSICS_ARRIVAL_KEY, PHYSICS_ELEVATOR_LIFT_KEY));
			rules = r;
		}
	}
	catch (const std::exception& e)
	{
		return fail(e.what());
	}
	if (const auto reason = CheckPhysicsRules(rules))
	{
		return fail(*reason);
	}
	m_physics_rules = rules;
	return true;
}

bool SpriteData::RomLoadPhysicsRules(const Rom& rom)
{
	// Code that differs from the stock routines (a modified ROM) simply has no rules: nothing
	// here fails the load.
	m_physics_rules.reset();
	m_physics_rules_error.clear();
	try
	{
		auto rules = ReadRomPhysicsRules(rom);
		ReadFloorRules(CodeShape::ReadRom(rom, NoleStaircaseShape()), CodeShape::ReadRom(rom, GoddessStatueShape()), rules);
		ReadArrivalRules(CodeShape::ReadRom(rom, ArrivalShape()), rules);
		CombatCode::ReadFloorDamageRom(rom, rules);
		CheckLoadedPhysicsValues(rules);
		if (!IsSprite(rules.flat_top_sprite))
		{
			throw std::runtime_error(StrPrintf("the flat-top sprite (%d) isn't a sprite", rules.flat_top_sprite));
		}
		m_physics_rules = rules;
	}
	catch (const std::exception& e)
	{
		m_physics_rules.reset();
		m_physics_rules_error = e.what();
	}
	m_physics_rules_orig = m_physics_rules;
	return true;
}

bool SpriteData::RomPrepareInjectPhysicsRules(const Rom& rom)
{
	namespace L = RomLabels::Sprites;
	if (!m_physics_rules_orig || !m_physics_rules)
	{
		return !m_physics_rules;
	}
	if (CheckPhysicsRules(m_physics_rules))
	{
		return false;
	}
	// Only into the code the rules were read from.
	try
	{
		ReadRomPhysicsRules(rom);
	}
	catch (const std::exception&)
	{
		return false;
	}
	const auto& r = *m_physics_rules;
	m_pending_writes.push_back({ L::PHYS_PLAYER_SIZE, WordBytes(r.player_size) });
	m_pending_writes.push_back({ L::PHYS_PLAYER_HEIGHT, WordBytes(r.player_height) });
	m_pending_writes.push_back({ L::PHYS_FALL_ACCEL_SECTION, std::make_shared<ByteVector>(r.fall_steps.cbegin(), r.fall_steps.cend()) });
	try
	{
		m_pending_writes.push_back({ L::PHYS_NOLE_STAIRCASE_CODE, CodeShape::EncodeRom(rom, NoleStaircaseShape(), NoleStaircaseValues(r)) });
		m_pending_writes.push_back({ L::PHYS_GODDESS_STATUE_CODE, CodeShape::EncodeRom(rom, GoddessStatueShape(), GoddessStatueValues(r)) });
		m_pending_writes.push_back({ L::PHYS_ARRIVAL_CODE, CodeShape::EncodeRom(rom, ArrivalShape(), ArrivalValues(r)) });
		CombatCode::EncodeFloorDamageRom(rom, r, m_pending_writes);
	}
	catch (const std::exception&)
	{
		return false;
	}
	return true;
}

std::pair<bool, bool> SpriteData::AsmReadCollisionBuildOptions() const
{
	namespace L = RomLabels::Sprites;
	const std::string source = GetAsmFilename().filename().string();
	const auto flag = [&](const std::map<std::string, std::string>& defines, const std::string& name) -> std::optional<bool>
	{
		const auto it = defines.find(name);
		if (it == defines.cend())
		{
			return std::nullopt;
		}
		const int64_t value = AsmFile::ParseValue(it->second, {});
		if (value < 0)
		{
			return std::nullopt;
		}
		return value != 0;
	};
	const auto both = [&](const std::map<std::string, std::string>& defines) -> std::optional<std::pair<bool, bool>>
	{
		const auto coll1 = flag(defines, L::PHYS_FIX_COLL_1);
		const auto coll2 = flag(defines, L::PHYS_FIX_COLL_2);
		if (coll1 && coll2)
		{
			return std::make_pair(*coll1, *coll2);
		}
		return std::nullopt;
	};
	std::string tried;
	// The build list: Builds: <name>: { Source: <entry point>, Defines: { NAME: value, ... } }
	const auto list = GetBasePath() / L::BUILD_LIST_FILE;
	if (std::filesystem::exists(list))
	{
		try
		{
			const YAML::Node builds = YAML::LoadFile(list.string())["Builds"];
			bool listed = false;
			if (builds && builds.IsMap())
			{
				for (const auto& build : builds)
				{
					const auto& entry = build.second;
					if (!entry.IsMap() || !entry["Source"] || entry["Source"].as<std::string>() != source)
					{
						continue;
					}
					listed = true;
					std::map<std::string, std::string> defines;
					if (entry["Defines"] && entry["Defines"].IsMap())
					{
						for (const auto& define : entry["Defines"])
						{
							defines[define.first.as<std::string>()] = define.second.as<std::string>();
						}
					}
					if (const auto found = both(defines))
					{
						return *found;
					}
					tried = L::BUILD_LIST_FILE + "'s " + build.first.as<std::string>() + " build doesn't define both " +
						L::PHYS_FIX_COLL_1 + " and " + L::PHYS_FIX_COLL_2;
					break;
				}
			}
			if (!listed)
			{
				tried = L::BUILD_LIST_FILE + " has no build whose Source is " + source;
			}
		}
		catch (const std::exception& e)
		{
			tried = L::BUILD_LIST_FILE + " can't be read (" + e.what() + ")";
		}
	}
	else
	{
		tried = "there is no " + L::BUILD_LIST_FILE;
	}
	// The entry point's header: ";; BUILDOPTS = <options> /e NAME=value;NAME=value;..."
	std::map<std::string, std::string> defines;
	for (const auto& line : AsmSource::ReadLines(GetAsmFilename()))
	{
		const auto text = Trim(line);
		if (text.empty())
		{
			continue;
		}
		if (text.front() != ';')
		{
			break;
		}
		const std::size_t key = text.find("BUILDOPTS");
		const std::size_t options = key == std::string::npos ? key : text.find("/e", key);
		if (options == std::string::npos)
		{
			continue;
		}
		const std::size_t begin = text.find_first_not_of(" \t", options + 2);
		const std::string list_text = begin == std::string::npos ? std::string() : text.substr(begin, text.find_first_of(" \t", begin) - begin);
		std::size_t pos = 0;
		while (pos < list_text.size())
		{
			const std::size_t end = std::min(list_text.find(';', pos), list_text.size());
			const std::string define = list_text.substr(pos, end - pos);
			const std::size_t equals = define.find('=');
			if (equals != std::string::npos)
			{
				defines[define.substr(0, equals)] = define.substr(equals + 1);
			}
			pos = end + 1;
		}
		break;
	}
	if (const auto found = both(defines))
	{
		return *found;
	}
	throw std::runtime_error(source + " doesn't say which build it is, so whether its collision code is built with " +
		L::PHYS_FIX_COLL_1 + " and " + L::PHYS_FIX_COLL_2 + " is unknown: " + tried + ", and its header has no \";; BUILDOPTS = ... /e " + L::PHYS_FIX_COLL_1 + "=n;" + L::PHYS_FIX_COLL_2 +
		"=n\" line giving both");
}

bool SpriteData::AsmLoadPhysicsRules()
{
	namespace L = RomLabels::Sprites;
	// A project whose code differs from the stock routines, or that doesn't say which build it
	// is, simply has no rules: nothing here fails the load.
	m_physics_rules.reset();
	m_physics_rules_error.clear();
	try
	{
		const auto value = [this](const std::string& operand) { return ParseSpawnRuleOperand(operand); };
		const auto read = [this](const std::string& file) { return AsmSource::ReadLines(GetBasePath() / file); };
		PhysicsRules r;
		const auto player_lines = read(L::PHYS_PLAYER_FILE);
		const auto gravity_lines = read(L::PHYS_GRAVITY_FILE);
		const auto code = FindPhysicsCode(player_lines, gravity_lines, value);
		const auto byte = [&](const std::string& operand, const std::string& what, int min)
		{
			const int64_t v = value(operand);
			if (!InRange(v, min, 0xFF))
			{
				throw std::runtime_error(what + " (" + operand + ") isn't a number from " + std::to_string(min) + " to 255");
			}
			return static_cast<uint8_t>(v);
		};
		r.player_size = byte(code.size.operands.front().substr(1), L::PHYS_PLAYER_ROUTINE + "'s player size", 0);
		r.player_height = byte(code.height.operands.front().substr(1), L::PHYS_PLAYER_ROUTINE + "'s player height", 0);
		const int64_t tile_source = value(code.tile_source.operands.front().substr(1));
		if (!InRange(tile_source, 0, 0xFFFF))
		{
			throw std::runtime_error(L::PHYS_PLAYER_ROUTINE + "'s player TileSource (" + code.tile_source.operands.front() + ") isn't a word");
		}
		r.player_tile_source = static_cast<uint16_t>(tile_source);
		ReadArrivalRules(CodeShape::ReadAsm(player_lines, ArrivalShape(), m_sprite_constants), r);
		std::size_t i = 0;
		for (const auto& line : code.fall_steps)
		{
			for (const auto& operand : line.operands)
			{
				if (i < r.fall_steps.size())
				{
					r.fall_steps[i] = byte(operand, L::PHYS_FALL_ACCEL_TABLE + "'s steps", 0);
				}
				++i;
			}
		}
		CheckLoadedPhysicsValues(r);
		const auto flat = FindFlatTopCode(read(L::PHYS_HITBOX_FILE));
		r.flat_top_sprite = byte(flat.operands.front().substr(1), L::PHYS_HITBOX_ROUTINE + "'s flat-top sprite", 0);
		if (!IsSprite(r.flat_top_sprite))
		{
			throw std::runtime_error(StrPrintf("the flat-top sprite (%d) isn't a sprite", r.flat_top_sprite));
		}
		CheckAsmCollisionVariants(read(L::PHYS_COLLISION_FILE), read(L::PHYS_MOVEMENT_FILE), value);
		const auto floor_lines = read(L::PHYS_FLOOR_FILE);
		ReadFloorRules(CodeShape::ReadAsm(floor_lines, NoleStaircaseShape(), m_sprite_constants),
			CodeShape::ReadAsm(floor_lines, GoddessStatueShape(), m_sprite_constants), r);
		CombatCode::ReadFloorDamageAsm(GetBasePath(), m_sprite_constants, r);
		CheckLoadedPhysicsValues(r);
		const auto [coll1, coll2] = AsmReadCollisionBuildOptions();
		r.non_hostile_test_blocks_permanent = coll1;
		r.overlapping_player_moves = coll2 ? PhysicsRules::OverlappingMoves::TEST_NON_HOSTILE : PhysicsRules::OverlappingMoves::UNTESTED;
		m_physics_rules = r;
	}
	catch (const std::exception& e)
	{
		m_physics_rules.reset();
		m_physics_rules_error = e.what();
	}
	m_physics_rules_orig = m_physics_rules;
	return true;
}

bool SpriteData::AsmSavePhysicsRules(const std::filesystem::path& dir)
{
	namespace L = RomLabels::Sprites;
	if (!m_physics_rules_orig || !m_physics_rules)
	{
		return !m_physics_rules;
	}
	if (CheckPhysicsRules(m_physics_rules))
	{
		return false;
	}
	// Rewrites only the operands whose value changes, so unchanged code is left exactly as it
	// was. A rewritten line loses its comment, which may describe the old value.
	try
	{
		const auto value = [this](const std::string& operand) { return ParseSpawnRuleOperand(operand); };
		const auto& r = *m_physics_rules;
		const auto target_player = dir / L::PHYS_PLAYER_FILE;
		const auto target_gravity = dir / L::PHYS_GRAVITY_FILE;
		const bool player_in_place = std::filesystem::exists(target_player);
		const bool gravity_in_place = std::filesystem::exists(target_gravity);
		const auto source_player = player_in_place ? target_player : GetBasePath() / L::PHYS_PLAYER_FILE;
		const auto source_gravity = gravity_in_place ? target_gravity : GetBasePath() / L::PHYS_GRAVITY_FILE;
		if (!std::filesystem::exists(source_player) || !std::filesystem::exists(source_gravity))
		{
			// A project without the code (one loaded from a ROM) has nowhere to write rules,
			// which is only a problem if they changed.
			return m_physics_rules == m_physics_rules_orig;
		}
		auto player_lines = AsmSource::ReadLines(source_player);
		auto gravity_lines = AsmSource::ReadLines(source_gravity);
		const auto code = FindPhysicsCode(player_lines, gravity_lines, value);
		bool player_changed = false;
		bool gravity_changed = false;
		for (const auto& [line, byte] : { std::pair{ &code.size, r.player_size }, std::pair{ &code.height, r.player_height } })
		{
			if (value(line->operands.front().substr(1)) != byte)
			{
				AsmSource::ReplaceOperand(player_lines, *line, StrPrintf("#$%02X", byte));
				AsmSource::SetComment(player_lines, line->line, "");
				player_changed = true;
			}
		}
		player_changed = CodeShape::WriteAsm(player_lines, ArrivalShape(), ArrivalValues(r), m_sprite_constants) || player_changed;
		std::size_t i = 0;
		for (const auto& line : code.fall_steps)
		{
			std::string text;
			bool changed = false;
			for (const auto& operand : line.operands)
			{
				const uint8_t byte = i < r.fall_steps.size() ? r.fall_steps[i] : FALL_STEPS_PAD;
				changed = changed || value(operand) != byte;
				text += StrPrintf(text.empty() ? "$%02X" : ", $%02X", byte);
				++i;
			}
			if (changed)
			{
				AsmSource::ReplaceOperand(gravity_lines, line, text, true);
				AsmSource::SetComment(gravity_lines, line.line, "");
				gravity_changed = true;
			}
		}
		const auto write = [](const std::filesystem::path& target, const std::vector<std::string>& lines)
		{
			if (!CreateDirectoryTree(target))
			{
				return false;
			}
			std::ofstream ofs(target, std::ios::binary);
			for (const auto& line : lines)
			{
				ofs << line << '\n';
			}
			return ofs.good();
		};
		if ((player_changed || !player_in_place) && !write(target_player, player_lines))
		{
			return false;
		}
		if ((gravity_changed || !gravity_in_place) && !write(target_gravity, gravity_lines))
		{
			return false;
		}
		const bool floors_unchanged = r.staircase_up == m_physics_rules_orig->staircase_up &&
			r.staircase_down == m_physics_rules_orig->staircase_down && r.statue_effect == m_physics_rules_orig->statue_effect &&
			r.statue_health == m_physics_rules_orig->statue_health && r.statue_sound == m_physics_rules_orig->statue_sound;
		if (!CodeShape::PatchAsmFile(dir, GetBasePath(), L::PHYS_FLOOR_FILE, floors_unchanged, [&](std::vector<std::string>& lines)
		{
			const bool staircase = CodeShape::WriteAsm(lines, NoleStaircaseShape(), NoleStaircaseValues(r), m_sprite_constants);
			const bool statue = CodeShape::WriteAsm(lines, GoddessStatueShape(), GoddessStatueValues(r), m_sprite_constants);
			return staircase || statue;
		}))
		{
			return false;
		}
		return CombatCode::WriteFloorDamageAsm(dir, GetBasePath(), r, *m_physics_rules_orig, m_sprite_constants);
	}
	catch (const std::exception&)
	{
	}
	return false;
}

void SpriteData::LoadBehaviours(const ByteVector& offsets, const ByteVector& table)
{
	// Unreadable scripts leave the rest of the sprite data readable: there are none, and why
	m_sprite_behaviours.clear();
	m_sprite_behaviours_error.clear();
	try
	{
		m_sprite_behaviours = Behaviours::Unpack(offsets, table);
	}
	catch (const std::exception& e)
	{
		m_sprite_behaviours.clear();
		m_sprite_behaviours_error = e.what();
	}
}

const std::string& SpriteData::GetScriptsError() const
{
	return m_sprite_behaviours_error;
}

std::map<int, std::string> SpriteData::GetScriptNames() const
{
	std::map<int, std::string> names;
	for (const auto& s : m_sprite_behaviours)
	{
		names.insert({ s.first, s.second.first });
	}
	return names;
}

std::pair<std::string, std::vector<Behaviours::Command>> SpriteData::GetScript(int id) const
{
	auto it = m_sprite_behaviours.find(id);
	if (it == m_sprite_behaviours.cend())
	{
		throw std::out_of_range("No behaviour script " + std::to_string(id));
	}
	return it->second;
}

void SpriteData::SetScript(int id, const std::vector<Behaviours::Command>& cmds)
{
	auto it = m_sprite_behaviours.find(id);
	if (it == m_sprite_behaviours.end())
	{
		throw std::out_of_range("No behaviour script " + std::to_string(id) + " (the game has exactly " +
			std::to_string(Behaviours::MAX_SCRIPTS) + ", ids 0-" + std::to_string(Behaviours::MAX_SCRIPTS - 1) + ")");
	}
	it->second = std::make_pair(Behaviours::GetScriptName(id), cmds);
}

void SpriteData::CommitAllChanges()
{
	auto pair_commit = [](const auto& e) {return e.second->Commit(); };
	std::for_each(m_frames.begin(), m_frames.end(), pair_commit);
	std::for_each(m_palettes_by_name.begin(), m_palettes_by_name.end(), pair_commit);
	m_frames_orig = m_frames;
	m_animations_orig = m_animations;
	m_animation_frames_orig = m_animation_frames;
	m_sprite_max_tile_count_orig = m_sprite_max_tile_count;
	m_lo_palettes_orig = m_lo_palettes;
	m_hi_palettes_orig = m_hi_palettes;
	m_projectile1_palettes_orig = m_projectile1_palettes;
	m_projectile2_palettes_orig = m_projectile2_palettes;
	m_hi_palette_lookup_orig = m_hi_palette_lookup;
	m_lo_palette_lookup_orig = m_lo_palette_lookup;
	m_sprite_visibility_flags_orig = m_sprite_visibility_flags;
	m_one_time_event_flags_orig = m_one_time_event_flags;
	m_room_clear_flags_orig = m_room_clear_flags;
	m_locked_door_flags_orig = m_locked_door_flags;
	m_permanent_switch_flags_orig = m_permanent_switch_flags;
	m_sacred_tree_flags_orig = m_sacred_tree_flags;
	m_sprite_dimensions_orig = m_sprite_dimensions;
	m_enemy_stats_orig = m_enemy_stats;
	m_sprite_to_entity_lookup_orig = m_sprite_to_entity_lookup;
	m_room_entities_orig = m_room_entities;
	m_room_entity_table_size_orig = m_room_entity_table_size;
	m_item_properties_orig = m_item_properties;
	m_inventory_items_orig = m_inventory_items;
	m_equip_inventory_layout_orig = m_equip_inventory_layout;
	m_input_playback_orig = m_input_playback;
	m_friday_animations_orig = m_friday_animations;
	m_damage_constants_orig = m_damage_constants;
	m_sprite_behaviours_orig = m_sprite_behaviours;
	m_sprite_animation_flags_orig = m_sprite_animation_flags;
	m_spawn_rules_orig = m_spawn_rules;
	m_physics_rules_orig = m_physics_rules;
	m_equipment_rules_orig = m_equipment_rules;
	m_enemy_ai_types_orig = m_enemy_ai_types;
	m_enemy_ai_routines_orig = m_enemy_ai_routines;
	m_combat_rules_orig = m_combat_rules;
	m_player_action_rules_orig = m_player_action_rules;
	m_pending_writes.clear();
}

bool SpriteData::LoadAsmFilenames()
{
	try
	{
		bool retval = true;
		AsmFile f(GetAsmFilename().string());
		retval = retval && GetFilenameFromAsm(f, RomLabels::Sprites::SPRITE_ANIM_FLAGS_LOOKUP, m_sprite_anim_flags_lookup_file);
		retval = retval && GetFilenameFromAsm(f, RomLabels::Sprites::SPRITE_VISIBILITY_FLAGS, m_sprite_visibility_flags_file);
		retval = retval && GetFilenameFromAsm(f, RomLabels::Sprites::ONE_TIME_EVENT_FLAGS, m_one_time_event_flags_file);
		retval = retval && GetFilenameFromAsm(f, RomLabels::Sprites::ROOM_CLEAR_FLAGS, m_room_clear_flags_file);
		retval = retval && GetFilenameFromAsm(f, RomLabels::Sprites::LOCKED_DOOR_SPRITE_FLAGS, m_locked_door_sprite_flags_file);
		retval = retval && GetFilenameFromAsm(f, RomLabels::Sprites::PERMANENT_SWITCH_FLAGS, m_permanent_switch_flags_file);
		retval = retval && GetFilenameFromAsm(f, RomLabels::Sprites::SACRED_TREE_FLAGS, m_sacred_tree_flags_file);
		retval = retval && GetFilenameFromAsm(f, RomLabels::Sprites::SPRITE_GFX_IDX_LOOKUP, m_sprite_gfx_idx_lookup_file);
		retval = retval && GetFilenameFromAsm(f, RomLabels::Sprites::SPRITE_DIMENSIONS_LOOKUP, m_sprite_dimensions_lookup_file);
		retval = retval && GetFilenameFromAsm(f, RomLabels::Sprites::ROOM_SPRITE_TABLE_OFFSETS, m_room_sprite_table_offsets_file);
		retval = retval && GetFilenameFromAsm(f, RomLabels::Sprites::ENEMY_STATS, m_enemy_stats_file);
		retval = retval && GetFilenameFromAsm(f, RomLabels::Sprites::ROOM_SPRITE_TABLE, m_room_sprite_table_file);
		retval = retval && GetFilenameFromAsm(f, RomLabels::Sprites::ITEM_PROPERTIES, m_item_properties_file);
		retval = retval && GetFilenameFromAsm(f, RomLabels::Sprites::INVENTORY_ITEMS, m_inventory_items_file);
		retval = retval && GetFilenameFromAsm(f, RomLabels::Sprites::EQUIP_INVENTORY_LAYOUT, m_equip_inventory_layout_file);
		retval = retval && GetFilenameFromAsm(f, RomLabels::Sprites::INPUT_PLAYBACK, m_input_playback_file);
		retval = retval && GetFilenameFromAsm(f, RomLabels::Sprites::FRIDAY_ANIMATION_DATA, m_friday_animation_data_file);
		// The Friday table filenames live one level down, in the fridayanimationdata.asm include.
		AsmFile fa(GetBasePath() / m_friday_animation_data_file);
		m_friday_animation_files.clear();
		for (std::size_t i = 1; i <= NUM_FRIDAY_ANIMATIONS; ++i)
		{
			std::filesystem::path path;
			retval = retval && GetFilenameFromAsm(fa, StrPrintf(RomLabels::Sprites::FRIDAY_ANIMATION, i), path);
			if (path.empty())
			{
				path = StrPrintf(RomLabels::Sprites::FRIDAY_ANIMATION_FILE, i);
			}
			m_friday_animation_files.push_back(path);
		}
		// damage.inc is a nested constants include, not a labelled data block, so it has no entry in
		// the main asm to look up - resolve it by walking the Defines include tree, and do not fail
		// the load if the project does not ship one.
		m_damage_constants_file = AsmFile::FindDefineInclude(GetAsmFilename(), GetBasePath(),
			RomLabels::DEFINES_SECTION, RomLabels::Sprites::DAMAGE_CONSTANTS_FILE);
		// Likewise sprites.inc, whose SpriteB_* constants the spawn code names. The spawn code
		// itself is included unlabelled, so it is found by its usual path.
		m_sprite_constants_file = AsmFile::FindDefineInclude(GetAsmFilename(), GetBasePath(),
			RomLabels::DEFINES_SECTION, RomLabels::Sprites::SPRITE_CONSTANTS_FILE);
		if (m_sprite_constants_file.empty())
		{
			m_sprite_constants_file = RomLabels::Sprites::SPRITE_CONSTANTS_FILE;
		}
		m_spawn_code_file = RomLabels::Sprites::SPAWN_CODE_FILE;
		retval = retval && GetFilenameFromAsm(f, RomLabels::Sprites::SPRITE_BEHAVIOUR_OFFSETS, m_sprite_behaviour_offset_file);
		retval = retval && GetFilenameFromAsm(f, RomLabels::Sprites::SPRITE_BEHAVIOUR_TABLE, m_sprite_behaviour_table_file);
		retval = retval && GetFilenameFromAsm(f, RomLabels::Sprites::SPRITE_FRAMES_DATA, m_sprite_frames_data_file);
		retval = retval && GetFilenameFromAsm(f, RomLabels::Sprites::SPRITE_LUT, m_sprite_lut_file);
		retval = retval && GetFilenameFromAsm(f, RomLabels::Sprites::SPRITE_ANIM_PTR_DATA, m_sprite_anims_file);
		retval = retval && GetFilenameFromAsm(f, RomLabels::Sprites::SPRITE_FRAME_PTR_DATA, m_sprite_anim_frames_file);
		retval = retval && GetFilenameFromAsm(f, RomLabels::Sprites::PALETTE_DATA, m_palette_data_file);
		retval = retval && GetFilenameFromAsm(f, RomLabels::Sprites::PALETTE_PROJECTILE_1, m_proj1_pal_file);
		retval = retval && GetFilenameFromAsm(f, RomLabels::Sprites::PALETTE_PROJECTILE_2, m_proj2_pal_file);
		return retval;
	}
	catch (std::exception&)
	{
		throw;
	}
}

void SpriteData::SetDefaultFilenames()
{
	if (m_sprite_anim_flags_lookup_file.empty())     m_sprite_anim_flags_lookup_file  = RomLabels::Sprites::SPRITE_ANIM_FLAGS_LOOKUP_FILE;
	if (m_sprite_visibility_flags_file.empty())      m_sprite_visibility_flags_file   = RomLabels::Sprites::SPRITE_VISIBILITY_FLAGS_FILE;
	if (m_one_time_event_flags_file.empty())         m_one_time_event_flags_file      = RomLabels::Sprites::ONE_TIME_EVENT_FLAGS_FILE;
	if (m_room_clear_flags_file.empty())             m_room_clear_flags_file          = RomLabels::Sprites::ROOM_CLEAR_FLAGS_FILE;
	if (m_locked_door_sprite_flags_file.empty())     m_locked_door_sprite_flags_file  = RomLabels::Sprites::LOCKED_DOOR_SPRITE_FLAGS_FILE;
	if (m_permanent_switch_flags_file.empty())       m_permanent_switch_flags_file    = RomLabels::Sprites::PERMANENT_SWITCH_FLAGS_FILE;
	if (m_sacred_tree_flags_file.empty())            m_sacred_tree_flags_file         = RomLabels::Sprites::SACRED_TREE_FLAGS_FILE;
	if (m_sprite_gfx_idx_lookup_file.empty())        m_sprite_gfx_idx_lookup_file     = RomLabels::Sprites::SPRITE_GFX_IDX_LOOKUP_FILE;
	if (m_sprite_dimensions_lookup_file.empty())     m_sprite_dimensions_lookup_file  = RomLabels::Sprites::SPRITE_DIMENSIONS_LOOKUP_FILE;
	if (m_room_sprite_table_offsets_file.empty())    m_room_sprite_table_offsets_file = RomLabels::Sprites::ROOM_SPRITE_TABLE_OFFSETS_FILE;
	if (m_enemy_stats_file.empty())                  m_enemy_stats_file               = RomLabels::Sprites::ENEMY_STATS_FILE;
	if (m_room_sprite_table_file.empty())            m_room_sprite_table_file         = RomLabels::Sprites::ROOM_SPRITE_TABLE_FILE;
	if (m_item_properties_file.empty())              m_item_properties_file           = RomLabels::Sprites::ITEM_PROPERTIES_FILE;
	if (m_inventory_items_file.empty())              m_inventory_items_file           = RomLabels::Sprites::INVENTORY_ITEMS_FILE;
	if (m_equip_inventory_layout_file.empty())       m_equip_inventory_layout_file    = RomLabels::Sprites::EQUIP_INVENTORY_LAYOUT_FILE;
	if (m_input_playback_file.empty())               m_input_playback_file            = RomLabels::Sprites::INPUT_PLAYBACK_FILE;
	if (m_friday_animation_data_file.empty())        m_friday_animation_data_file     = RomLabels::Sprites::FRIDAY_ANIMATION_DATA_FILE;
	if (m_friday_animation_files.empty())
	{
		for (std::size_t i = 1; i <= NUM_FRIDAY_ANIMATIONS; ++i)
		{
			m_friday_animation_files.push_back(StrPrintf(RomLabels::Sprites::FRIDAY_ANIMATION_FILE, i));
		}
	}
	if (m_sprite_behaviour_offset_file.empty())      m_sprite_behaviour_offset_file   = RomLabels::Sprites::SPRITE_BEHAVIOUR_OFFSET_FILE;
	if (m_sprite_behaviour_table_file.empty())       m_sprite_behaviour_table_file    = RomLabels::Sprites::SPRITE_BEHAVIOUR_TABLE_FILE;
	if (m_palette_data_file.empty())                 m_palette_data_file              = RomLabels::Sprites::PALETTE_DATA_FILE;
	if (m_spawn_code_file.empty())                   m_spawn_code_file                = RomLabels::Sprites::SPAWN_CODE_FILE;
	if (m_palette_lut_file.empty())                  m_palette_lut_file               = RomLabels::Sprites::PALETTE_LUT_FILE;
	if (m_sprite_lut_file.empty())                   m_sprite_lut_file                = RomLabels::Sprites::SPRITE_LUT_FILE;
	if (m_sprite_anims_file.empty())                 m_sprite_anims_file              = RomLabels::Sprites::SPRITE_ANIMS_FILE;
	if (m_sprite_anim_frames_file.empty())           m_sprite_anim_frames_file        = RomLabels::Sprites::SPRITE_ANIM_FRAMES_FILE;
	if (m_sprite_frames_data_file.empty())           m_sprite_frames_data_file        = RomLabels::Sprites::SPRITE_FRAME_DATA_FILE;
	if (m_proj1_pal_file.empty())                    m_proj1_pal_file                 = RomLabels::Sprites::PALETTE_PROJECTILE_1_FILE;
	if (m_proj2_pal_file.empty())                    m_proj2_pal_file                 = RomLabels::Sprites::PALETTE_PROJECTILE_2_FILE;
}

bool SpriteData::CreateDirectoryStructure(const std::filesystem::path& dir)
{
	bool retval = true;
	retval = retval && CreateDirectoryTree(dir / m_sprite_anim_flags_lookup_file);
	retval = retval && CreateDirectoryTree(dir / m_sprite_visibility_flags_file);
	retval = retval && CreateDirectoryTree(dir / m_one_time_event_flags_file);
	retval = retval && CreateDirectoryTree(dir / m_room_clear_flags_file);
	retval = retval && CreateDirectoryTree(dir / m_locked_door_sprite_flags_file);
	retval = retval && CreateDirectoryTree(dir / m_permanent_switch_flags_file);
	retval = retval && CreateDirectoryTree(dir / m_sacred_tree_flags_file);
	retval = retval && CreateDirectoryTree(dir / m_sprite_gfx_idx_lookup_file);
	retval = retval && CreateDirectoryTree(dir / m_sprite_dimensions_lookup_file);
	retval = retval && CreateDirectoryTree(dir / m_room_sprite_table_offsets_file);
	retval = retval && CreateDirectoryTree(dir / m_enemy_stats_file);
	retval = retval && CreateDirectoryTree(dir / m_room_sprite_table_file);
	retval = retval && CreateDirectoryTree(dir / m_item_properties_file);
	retval = retval && CreateDirectoryTree(dir / m_inventory_items_file);
	retval = retval && CreateDirectoryTree(dir / m_equip_inventory_layout_file);
	retval = retval && CreateDirectoryTree(dir / m_input_playback_file);
	retval = retval && CreateDirectoryTree(dir / m_friday_animation_data_file);
	for (const auto& p : m_friday_animation_files)
	{
		retval = retval && CreateDirectoryTree(dir / p);
	}
	if (!m_damage_constants_file.empty())
	{
		retval = retval && CreateDirectoryTree(dir / m_damage_constants_file);
	}
	retval = retval && CreateDirectoryTree(dir / m_sprite_behaviour_offset_file);
	retval = retval && CreateDirectoryTree(dir / m_sprite_behaviour_table_file);
	retval = retval && CreateDirectoryTree(dir / m_palette_data_file);
	retval = retval && CreateDirectoryTree(dir / m_palette_lut_file);
	retval = retval && CreateDirectoryTree(dir / m_sprite_lut_file);
	retval = retval && CreateDirectoryTree(dir / m_sprite_anims_file);
	retval = retval && CreateDirectoryTree(dir / m_sprite_anim_frames_file);
	retval = retval && CreateDirectoryTree(dir / m_sprite_frames_data_file);
	retval = retval && CreateDirectoryTree(dir / m_proj1_pal_file);
	retval = retval && CreateDirectoryTree(dir / m_proj2_pal_file);
	for (const auto& m : m_frames)
	{
		retval = retval && CreateDirectoryTree(dir / m.second->GetFilename());
	}
	for (const auto& m : m_palettes_by_name)
	{
		retval = retval && CreateDirectoryTree(dir / m.second->GetFilename());
	}
	return retval;
}

void SpriteData::InitCache()
{
	m_animations_orig = m_animations;
	m_animation_frames_orig = m_animation_frames;
	m_frames_orig = m_frames;
	m_sprite_max_tile_count_orig = m_sprite_max_tile_count;
	m_lo_palettes_orig = m_lo_palettes;
	m_hi_palettes_orig = m_hi_palettes;
	m_projectile1_palettes_orig = m_projectile1_palettes;
	m_projectile2_palettes_orig = m_projectile2_palettes;
	m_hi_palette_lookup_orig = m_hi_palette_lookup;
	m_lo_palette_lookup_orig = m_lo_palette_lookup;
	m_sprite_visibility_flags_orig = m_sprite_visibility_flags;
	m_one_time_event_flags_orig = m_one_time_event_flags;
	m_room_clear_flags_orig = m_room_clear_flags;
	m_locked_door_flags_orig = m_locked_door_flags;
	m_permanent_switch_flags_orig = m_permanent_switch_flags;
	m_sacred_tree_flags_orig = m_sacred_tree_flags;
	m_sprite_dimensions_orig = m_sprite_dimensions;
	m_enemy_stats_orig = m_enemy_stats;
	m_sprite_to_entity_lookup_orig = m_sprite_to_entity_lookup;
	m_room_entities_orig = m_room_entities;
	m_room_entity_table_size_orig = m_room_entity_table_size;
	m_item_properties_orig = m_item_properties;
	m_inventory_items_orig = m_inventory_items;
	m_equip_inventory_layout_orig = m_equip_inventory_layout;
	m_input_playback_orig = m_input_playback;
	m_friday_animations_orig = m_friday_animations;
	m_damage_constants_orig = m_damage_constants;
	m_sprite_behaviours_orig = m_sprite_behaviours;
	m_sprite_animation_flags_orig = m_sprite_animation_flags;
}

ByteVector SpriteData::SerialisePaletteLUT() const
{
	ByteVector result;
	for (uint8_t i = 0; i < 0xFF; ++i)
	{
		if (m_lo_palette_lookup.find(i) != m_lo_palette_lookup.cend())
		{
			result.push_back(i);
			result.push_back(static_cast<uint8_t>(m_lo_palette_lookup.at(i)->GetIndex()));
		}
		if (m_hi_palette_lookup.find(i) != m_hi_palette_lookup.cend())
		{
			result.push_back(i);
			result.push_back(static_cast<uint8_t>(0x80 | m_hi_palette_lookup.at(i)->GetIndex()));
		}
	}
	result.push_back(0xFF);
	result.push_back(0xFF);
	return result;
}

void SpriteData::DeserialisePaletteLUT(const ByteVector& bytes)
{
	for (std::size_t i = 0; i < bytes.size(); i += 2)
	{
		uint8_t sprite = bytes[i];
		uint8_t pal = bytes[i + 1];
		if (sprite == 0xFF || pal == 0xFF)
		{
			break;
		}
		if ((pal & 0x80) == 0)
		{
			assert(pal < m_lo_palettes.size());
			m_lo_palette_lookup.insert({ sprite, m_lo_palettes[pal]});
		}
		else
		{
			pal &= 0x7F;
			assert(pal < m_hi_palettes.size());
			m_hi_palette_lookup.insert({ sprite, m_hi_palettes[pal] });
		}
	}
}

ByteVector SpriteData::SerialisePalArray(const std::vector<std::shared_ptr<PaletteEntry>>& pals) const
{
	ByteVector bytes;
	for (const auto& p : pals)
	{
		auto b = p->GetBytes();
		bytes.insert(bytes.end(), b->cbegin(), b->cend());
	}
	return bytes;
}

std::vector<std::shared_ptr<PaletteEntry>> SpriteData::DeserialisePalArray(const ByteVector& bytes, const std::string& name,
	const std::filesystem::path& path, Palette::Type type, bool unique_path)
{
	std::vector<std::shared_ptr<PaletteEntry>> result;
	const uint32_t size = Palette::GetSizeBytes(type);
	assert(bytes.size() % size == 0);
	auto it = bytes.cbegin();
	int idx = 0;
	bool format_name = (name.find('%') != std::string::npos);
	while (it != bytes.cend())
	{
		auto fname = format_name ? StrPrintf(name, idx + 1) : name + StrPrintf(":%d", idx);
		auto fpath = unique_path ? StrPrintf(path.string(), idx + 1) : path.string();
		auto b = ByteVector(it, it + size);
		if (b[0] > 0x0E)
		{
			// Invalid colour, probably signals end-of-data
			break;
		}
		auto e = PaletteEntry::Create(this, b, fname, fpath, type);
		e->SetIndex(idx);
		result.push_back(e);
		m_palettes_by_name.insert({ fname, e });
		it += size;
		idx++;
	}
	auto old_name = result.back()->GetName();
	if ((result.size() == 1) && (old_name.find(':') != std::string::npos))
	{
		auto pal = m_palettes_by_name.extract(old_name);
		auto new_name = old_name.substr(0, old_name.find(':'));
		pal.key() = new_name;
		pal.mapped()->SetName(new_name);
		m_palettes_by_name.insert(std::move(pal));
		
	}
	return result;
}

void SpriteData::DeserialiseRoomEntityTable(const ByteVector& offsets, const ByteVector& bytes)
{
	m_room_entity_table_size = std::max(m_room_entity_table_size, offsets.size() / 2);
	for (uint16_t i = 0; (i * 2) < static_cast<uint16_t>(offsets.size()); ++i)
	{
		uint16_t offset = (offsets[i * 2] << 8) | offsets[i * 2 + 1];
		if (offset == 0)
		{
			continue;
		}
		offset--;
		m_room_entities.insert({ i, std::vector<Entity>() });
		while (bytes[offset] != 0xFF || bytes[offset + 1] != 0xFF)
		{
			std::array<uint8_t, 8> data{};
			std::copy_n(bytes.cbegin() + offset, 8, data.begin());
			m_room_entities[i].emplace_back(data);
			offset += 8;
		}
	}
}

std::pair<ByteVector, ByteVector> SpriteData::SerialiseRoomEntityTable() const
{
	ByteVector bytes, offsets;
	// The table must span every room, not just up to the last one that has entities,
	// otherwise a trailing entity-less room makes the game index past the end of it.
	const std::size_t last_populated = m_room_entities.empty() ? std::size_t{ 0 } :
		static_cast<std::size_t>(m_room_entities.rbegin()->first) + 1;
	const std::size_t table_size = std::max(m_room_entity_table_size, last_populated);
	offsets.reserve(table_size * sizeof(uint16_t));
	for (std::size_t idx = 0; idx < table_size; ++idx)
	{
		const uint16_t i = static_cast<uint16_t>(idx);
		auto res = m_room_entities.find(i);
		if (res == m_room_entities.cend())
		{
			offsets.push_back(0);
			offsets.push_back(0);
			continue;
		}
		uint16_t offset = static_cast<uint16_t>(bytes.size() + 1);
		offsets.push_back((offset >> 8) & 0xFF);
		offsets.push_back(offset & 0xFF);
		for (const auto& ent : res->second)
		{
			auto data = ent.GetData();
			bytes.insert(bytes.end(), std::begin(data), std::end(data));
		}
		bytes.push_back(0xFF);
		bytes.push_back(0xFF);
	}
	return { bytes, offsets };
}

bool SpriteData::AsmLoadSpriteFrames()
{
	try
	{
		AsmFile file(GetBasePath() / m_sprite_frames_data_file);
		AsmFile::Label lbl;
		AsmFile::IncludeFile inc;
		while (file.IsGood())
		{
			file >> lbl >> inc;
			auto bytes = ReadBytes(GetBasePath() / inc.path);
			auto e = SpriteFrameEntry::Create(this, bytes, lbl, inc.path);
			m_frames.insert({ e->GetName(), e });
		}
		return true;
	}
	catch (const std::exception&)
	{
	}
	return false;
}

bool SpriteData::AsmLoadSpritePointers()
{
	std::vector<std::pair<uint16_t, uint16_t>> lut;
	try
	{
		auto lut_bytes = ReadBytes(GetBasePath() / m_sprite_lut_file);
		assert(lut_bytes.size() % 4 == 0);
		for (std::size_t i = 0; i < lut_bytes.size(); i += 4)
		{
			lut.push_back({ static_cast<uint16_t>((lut_bytes[i] << 8) | lut_bytes[i + 1]),
				            static_cast<uint16_t>((lut_bytes[i + 2] << 8) | lut_bytes[i + 3]) });
		}

		AsmFile anim_file(GetBasePath() / m_sprite_anims_file);
		std::string ptrname;
		for (uint8_t spr = 0; spr < static_cast<uint8_t>(lut.size()); ++spr)
		{
			std::string sprname = StrPrintf(RomLabels::Sprites::SPRITE_GFX, spr);
			if (anim_file.IsLabel())
			{
				AsmFile::Label lbl;
				anim_file >> lbl;
				if (lbl.label != RomLabels::Sprites::SPRITE_SECTION)
				{
					sprname = lbl.label;
				}
			}
			m_names.insert({ spr, sprname });
			m_ids.insert({ sprname, spr });
			m_sprite_max_tile_count[spr] = lut[spr].second;
			m_animations.insert({ spr, std::vector<std::string>() });
			int anim_end = 0xFFFF;
			if (spr < (lut.size() - 1))
			{
				anim_end = lut[spr + 1].first - lut[spr].first;
			}
			for (int anim = 0; anim < anim_end; ++anim)
			{
				if (!anim_file.IsGood())
				{
					break;
				}
				anim_file >> ptrname;
				m_animations[spr].push_back(ptrname);
			}
		}

		AsmFile frame_file(GetBasePath() / m_sprite_anim_frames_file);
		for (const auto& spr : m_animations)
		{
			for (const auto& animation : spr.second)
			{
				m_animation_frames.insert({ animation, std::vector<std::string>() });
				frame_file.Goto(animation);
				do
				{
					frame_file >> ptrname;
					assert(m_frames.find(ptrname) != m_frames.cend());
					m_animation_frames[animation].push_back(ptrname);
					m_frames[ptrname]->SetSprite(spr.first);
					if (m_sprite_frames.find(spr.first) == m_sprite_frames.cend())
					{
						m_sprite_frames.insert({spr.first, std::set<std::string>()});
					}
					m_sprite_frames[spr.first].insert(ptrname);
				} while (frame_file.IsGood() && !frame_file.IsLabel());
			}
		}
		return true;
	}
	catch (const std::exception&)
	{
	}
	return false;
}

bool SpriteData::AsmLoadSpritePalettes()
{
	std::vector<std::pair<uint16_t, uint16_t>> lut;
	try
	{
		AsmFile file(GetBasePath() / m_palette_data_file);
		AsmFile::IncludeFile inc;
		file.Goto(RomLabels::Sprites::PALETTE_LUT);
		file >> inc;
		m_palette_lut_file = inc.path;
		int idx = 0;
		file.Goto(RomLabels::Sprites::PALETTE_LO_DATA);
		do
		{
			file >> inc;
			std::string name = StrPrintf(RomLabels::Sprites::PALETTE_LO, idx + 1);
			auto e = PaletteEntry::Create(this, ReadBytes(GetBasePath() / inc.path), name, inc.path, Palette::Type::SPRITE_LOW);
			e->SetIndex(idx++);
			m_lo_palettes.push_back(e);
			m_palettes_by_name.insert({ name, e });
		} while (file.IsGood() && !file.IsLabel(RomLabels::Sprites::PALETTE_HI_DATA));
		idx = 0;
		file.Goto(RomLabels::Sprites::PALETTE_HI_DATA);
		do
		{
			file >> inc;
			std::string name = StrPrintf(RomLabels::Sprites::PALETTE_HI, idx + 1);
			auto e = PaletteEntry::Create(this, ReadBytes(GetBasePath() / inc.path), name, inc.path, Palette::Type::SPRITE_HIGH);
			e->SetIndex(idx++);
			m_hi_palettes.push_back(e);
			m_palettes_by_name.insert({ name, e });
		} while (file.IsGood() && !file.IsLabel(RomLabels::Sprites::PALETTE_LO_DATA));
		DeserialisePaletteLUT(ReadBytes(GetBasePath() / m_palette_lut_file));
		auto proj1_bytes = ReadBytes(GetBasePath() / m_proj1_pal_file);
		auto proj2_bytes = ReadBytes(GetBasePath() / m_proj2_pal_file);
		m_projectile1_palettes = DeserialisePalArray(proj1_bytes, RomLabels::Sprites::PALETTE_PROJECTILE_1, m_proj1_pal_file, Palette::Type::PROJECTILE);
		m_projectile2_palettes = DeserialisePalArray(proj2_bytes, RomLabels::Sprites::PALETTE_PROJECTILE_2, m_proj2_pal_file, Palette::Type::PROJECTILE2);
		return true;
	}
	catch (const std::exception&)
	{
	}
	return false;
}

bool SpriteData::AsmLoadSpriteData()
{

	m_sprite_visibility_flags  = DecodeFlags<EntityFlag>(DeserialiseFixedWidth<4>(ReadBytes(GetBasePath() / m_sprite_visibility_flags_file)));
	m_one_time_event_flags     = DecodeFlags<OneTimeEventFlag>(DeserialiseFixedWidth<6>(ReadBytes(GetBasePath() / m_one_time_event_flags_file)));
	m_room_clear_flags         = DecodeFlags<RoomClearFlag>(DeserialiseFixedWidth<4>(ReadBytes(GetBasePath() / m_room_clear_flags_file)));
	m_locked_door_flags        = DecodeFlags<RoomClearFlag>(DeserialiseFixedWidth<4>(ReadBytes(GetBasePath() / m_locked_door_sprite_flags_file)));
	m_permanent_switch_flags   = DecodeFlags<RoomClearFlag>(DeserialiseFixedWidth<4>(ReadBytes(GetBasePath() / m_permanent_switch_flags_file)));
	m_sacred_tree_flags        = DecodeFlags<SacredTreeFlag>(DeserialiseFixedWidth<4>(ReadBytes(GetBasePath() / m_sacred_tree_flags_file)));
	m_item_properties          = DeserialiseFixedWidth<4>(ReadBytes(GetBasePath() / m_item_properties_file));
	m_inventory_items          = ReadBytes(GetBasePath() / m_inventory_items_file);
	m_equip_inventory_layout   = ReadBytes(GetBasePath() / m_equip_inventory_layout_file);
	m_input_playback           = StripInputPlaybackFraming(ReadBytes(GetBasePath() / m_input_playback_file));
	m_friday_animations.clear();
	for (const auto& p : m_friday_animation_files)
	{
		m_friday_animations.push_back(ReadBytes(GetBasePath() / p));
	}
	AsmLoadDamageConstants();
	m_enemy_stats              = DeserialiseMap<5>(ReadBytes(GetBasePath() / m_enemy_stats_file));
	m_sprite_dimensions        = DeserialiseMap<2>(ReadBytes(GetBasePath() / m_sprite_dimensions_lookup_file));
	m_sprite_to_entity_lookup  = DeserialiseMap(ReadBytes(GetBasePath() / m_sprite_gfx_idx_lookup_file), true);
	auto anim_flags            = DeserialiseMap(ReadBytes(GetBasePath() / m_sprite_anim_flags_lookup_file));
	auto sprite_behaviour_offsets = ReadBytes(GetBasePath() / m_sprite_behaviour_offset_file);
	auto sprite_behaviours        = ReadBytes(GetBasePath() / m_sprite_behaviour_table_file);
	LoadBehaviours(sprite_behaviour_offsets, sprite_behaviours);
	DeserialiseRoomEntityTable(ReadBytes(GetBasePath() / m_room_sprite_table_offsets_file),
		ReadBytes(GetBasePath() / m_room_sprite_table_file));

	m_sprite_animation_flags.clear();
	std::transform(anim_flags.cbegin(), anim_flags.cend(), std::inserter(m_sprite_animation_flags, m_sprite_animation_flags.end()), [](const auto& elem)
		{
			return std::pair<uint8_t, AnimationFlags>(elem.first, AnimationFlags(elem.second));
		});
	return true;
}

bool SpriteData::RomLoadSpriteFrames(const Rom& rom)
{
	const uint32_t sprites_begin = rom.get_address(RomLabels::Sprites::POINTER);
	const uint32_t sprites_end = rom.get_section(RomLabels::Sprites::SPRITE_SECTION).end;
	const uint32_t anim_ptrs_begin = rom.read<uint32_t>(sprites_begin);

	// Read offset table
	const uint32_t lookup_table_begin = sprites_begin + sizeof(uint32_t);
	const uint32_t lookup_table_size = (anim_ptrs_begin - lookup_table_begin) / sizeof(uint16_t);
	auto offset_table = rom.read_array<uint16_t>(lookup_table_begin, lookup_table_size);

	// Read anim pointers
	uint32_t min_address = 0xFFFFFF;
	std::vector<uint32_t> anim_idxs;
	uint32_t addr = anim_ptrs_begin;
	uint32_t ptr;
	while (addr < min_address)
	{
		ptr = rom.inc_read<uint32_t>(addr);
		min_address = std::min(min_address, ptr);
		anim_idxs.push_back(ptr);
	}
	const uint32_t frame_ptr_begin = min_address;
	std::for_each(anim_idxs.begin(), anim_idxs.end(), [frame_ptr_begin](uint32_t& val) {
		val = (val - frame_ptr_begin) / sizeof(uint32_t);
	});

	// Read frame pointers
	addr = min_address;
	min_address = 0xFFFFFF;
	std::vector<uint32_t> anim_frame_ptrs;
	while(addr < min_address)
	{
		ptr = rom.inc_read<uint32_t>(addr);
		min_address = std::min(min_address, ptr);
		anim_frame_ptrs.push_back(ptr);
	}

	// Parse anim and frame pointer list, segregate by sprite/animation as appropriate
	assert((offset_table.size() & 1) == 0);
	std::map<uint32_t, std::string> frames;
	std::map<uint32_t, std::string> frame_filenames;
	std::map<uint32_t, uint8_t> frame_sprite;
	std::size_t total_anim_count = 0;
	for (uint8_t i = 0; i < static_cast<uint8_t>(offset_table.size() / 2); ++i)
	{
		int sprite_frame_count = 0;
		std::string sprname = StrPrintf(RomLabels::Sprites::SPRITE_GFX, i);
		m_sprite_max_tile_count.insert({ i, offset_table[i * 2 + 1] });
		m_names.insert({ i, sprname });
		m_ids.insert({ sprname, i });
		uint16_t anim_count;
		if (static_cast<std::size_t>(i * 2 + 2) < offset_table.size())
		{
			anim_count = offset_table[i * 2 + 2] - offset_table[i * 2];
		}
		else
		{
			anim_count = static_cast<uint16_t>(anim_idxs.size()) - offset_table[i * 2];
		}
		m_animations.insert({ i, std::vector<std::string>() });
		m_animations[i].reserve(anim_count);
		for (int j = 0; j < anim_count; ++j)
		{
			std::string anim_name = StrPrintf(RomLabels::Sprites::SPRITE_ANIM, i, j);
			m_animations[i].push_back(anim_name);
			// A damaged table can name animations and frames that are not there.
			if (total_anim_count >= anim_idxs.size())
			{
				throw std::runtime_error(StrPrintf("Sprite %d names animation %d, but there are only %d", i,
					static_cast<int>(total_anim_count), static_cast<int>(anim_idxs.size())));
			}
			uint16_t frame_count;
			if ((total_anim_count + 1) < anim_idxs.size())
			{
				frame_count = static_cast<uint16_t>(anim_idxs[total_anim_count + 1] - anim_idxs[total_anim_count]);
			}
			else
			{
				frame_count = static_cast<uint16_t>(anim_frame_ptrs.size() - anim_idxs[total_anim_count]);
			}
			m_animation_frames.insert({ anim_name, std::vector<std::string>() });
			m_animation_frames[anim_name].reserve(frame_count);
			for (int k = 0; k < frame_count; ++k)
			{
				std::string frame_name;
				if (anim_idxs[total_anim_count] + k >= anim_frame_ptrs.size())
				{
					throw std::runtime_error(StrPrintf("Sprite %d animation %d names frame %d, but there are only %d", i, j,
						static_cast<int>(anim_idxs[total_anim_count] + k), static_cast<int>(anim_frame_ptrs.size())));
				}
				uint32_t frame_ptr = anim_frame_ptrs[anim_idxs[total_anim_count] + k];
				auto res = frames.find(frame_ptr);
				if (res != frames.end())
				{
					frame_name = res->second;
				}
				else
				{
					frame_name = StrPrintf(RomLabels::Sprites::SPRITE_FRAME, i, sprite_frame_count);
					frames.insert({ frame_ptr, frame_name });
					frame_filenames.insert({ frame_ptr, StrPrintf(RomLabels::Sprites::SPRITE_FRAME_FILE, i, sprite_frame_count++) });
					frame_sprite.insert({ frame_ptr, i });
				}
				m_animation_frames[anim_name].push_back(frame_name);
			}
			total_anim_count++;
		}
	}

	// Get begin, end addresses for sprite frame data. The last frame runs to the end of
	// the sprite data, so there must be one (a damaged table can name none).
	if (frames.empty())
	{
		throw std::runtime_error("The sprite tables name no sprite frames");
	}
	auto it = frames.cbegin();
	std::vector<std::pair<uint32_t, uint32_t>> frame_addrs;
	for (int i = 0; i < static_cast<int>(frames.size()) - 1; ++i)
	{
		frame_addrs.push_back({ it->first, (++it)->first});
	}
	frame_addrs.push_back({ it->first, sprites_end });

	// Read each frame and store
	for (const auto& faddr : frame_addrs)
	{
		auto bytes = rom.read_array<uint8_t>(faddr.first, faddr.second - faddr.first);
		auto e = SpriteFrameEntry::Create(this, bytes, frames[faddr.first], frame_filenames[faddr.first]);
		e->SetStartAddress(faddr.first);
		e->SetSprite(frame_sprite[faddr.first]);
		m_frames.insert({ e->GetName(), e });
		if (m_sprite_frames.find(e->GetSprite()) == m_sprite_frames.cend())
		{
			m_sprite_frames.insert({ e->GetSprite(), std::set<std::string>() });
		}
		m_sprite_frames[e->GetSprite()].insert(e->GetName());
	}

	return true;
}

bool SpriteData::RomLoadSpritePalettes(const Rom& rom)
{
	uint32_t lut_begin = Disasm::ReadOffset16(rom, RomLabels::Sprites::PALETTE_LUT);
	uint32_t lo_begin = Disasm::ReadOffset16(rom, RomLabels::Sprites::PALETTE_LO_DATA);
	uint32_t hi_begin = Disasm::ReadOffset16(rom, RomLabels::Sprites::PALETTE_HI_DATA);
	uint32_t hi_end    = rom.get_section(RomLabels::Sprites::PALETTE_DATA).end;
	uint32_t proj1_begin = Disasm::ReadOffset8(rom, RomLabels::Sprites::PALETTE_PROJECTILE_1_MOVEW1);
	uint32_t proj1_end = rom.get_section(RomLabels::Sprites::PALETTE_PROJECTILE_1).end;
	uint32_t proj2_begin = Disasm::ReadOffset8(rom, RomLabels::Sprites::PALETTE_PROJECTILE_2_MOVEW1);
	uint32_t proj2_end = rom.get_section(RomLabels::Sprites::PALETTE_PROJECTILE_2).end;

	uint32_t lut_size = (lo_begin - lut_begin);
	uint32_t lo_size = (hi_begin - lo_begin);
	uint32_t hi_size = (hi_end - hi_begin);
	uint32_t proj1_size = (proj1_end - proj1_begin);
	uint32_t proj2_size = (proj2_end - proj2_begin);
	lut_size -= (lut_size % 2);
	lo_size -= (lo_size % Palette::GetSizeBytes(Palette::Type::SPRITE_LOW));
	hi_size -= (hi_size % Palette::GetSizeBytes(Palette::Type::SPRITE_HIGH));
	proj1_size -= (proj1_size % Palette::GetSizeBytes(Palette::Type::PROJECTILE));
	proj2_size -= (proj2_size % Palette::GetSizeBytes(Palette::Type::PROJECTILE2));

	auto lut_bytes = rom.read_array<uint8_t>(lut_begin, lut_size);
	auto hi_bytes = rom.read_array<uint8_t>(hi_begin, hi_size);
	auto lo_bytes = rom.read_array<uint8_t>(lo_begin, lo_size);
	auto proj1_bytes = rom.read_array<uint8_t>(proj1_begin, proj1_size);
	auto proj2_bytes = rom.read_array<uint8_t>(proj2_begin, proj2_size);

	m_hi_palettes = DeserialisePalArray(hi_bytes, RomLabels::Sprites::PALETTE_HI, RomLabels::Sprites::PALETTE_HI_FILE,
		Palette::Type::SPRITE_HIGH, true);
	m_lo_palettes = DeserialisePalArray(lo_bytes, RomLabels::Sprites::PALETTE_LO, RomLabels::Sprites::PALETTE_LO_FILE,
		Palette::Type::SPRITE_LOW, true);
	m_projectile1_palettes = DeserialisePalArray(proj1_bytes, RomLabels::Sprites::PALETTE_PROJECTILE_1,
		RomLabels::Sprites::PALETTE_PROJECTILE_1_FILE, Palette::Type::PROJECTILE, false);
	m_projectile2_palettes = DeserialisePalArray(proj2_bytes, RomLabels::Sprites::PALETTE_PROJECTILE_2,
		RomLabels::Sprites::PALETTE_PROJECTILE_2_FILE, Palette::Type::PROJECTILE2, false);

	DeserialisePaletteLUT(lut_bytes);

	return true;
}

bool SpriteData::RomLoadSpriteData(const Rom& rom)
{
	const uint32_t items_begin = Disasm::ReadOffset16(rom, RomLabels::Sprites::ITEM_PROPERTIES);
	const uint32_t items_size = rom.get_section(RomLabels::Sprites::ITEM_PROPERTIES_SECTION).end - items_begin;
	// The inventory layout tables are pc-relative incbin blobs with no pointer to follow,
	// so they are read straight out of their fixed sections.
	const auto inventory_items_section = rom.get_section(RomLabels::Sprites::INVENTORY_ITEMS_SECTION);
	const auto equip_layout_section = rom.get_section(RomLabels::Sprites::EQUIP_INVENTORY_LAYOUT_SECTION);
	const auto input_playback_section = rom.get_section(RomLabels::Sprites::INPUT_PLAYBACK_SECTION);
	const uint32_t anim_flags_begin = Disasm::ReadOffset16(rom, RomLabels::Sprites::SPRITE_ANIM_FLAGS_LOOKUP);
	const uint32_t anim_flags_size = rom.get_section(RomLabels::Sprites::SPRITE_ANIM_FLAGS_LOOKUP_SECTION).end - anim_flags_begin;

	const uint32_t behav_offsets_begin = Disasm::ReadOffset16(rom, RomLabels::Sprites::SPRITE_BEHAVIOUR_OFFSETS);
	const uint32_t behav_table_begin = Disasm::ReadOffset16(rom, RomLabels::Sprites::SPRITE_BEHAVIOUR_TABLE);
	const uint32_t behav_table_end = rom.get_section(RomLabels::Sprites::SPRITE_BEHAVIOUR_SECTION).end;
	const uint32_t behav_offsets_size = behav_table_begin - behav_offsets_begin;
	const uint32_t behav_table_size = behav_table_end - behav_table_begin;


	const uint32_t visib_begin = Disasm::ReadOffset16(rom, RomLabels::Sprites::SPRITE_VISIBILITY_FLAGS);
	const uint32_t onetime_begin = Disasm::ReadOffset16(rom, RomLabels::Sprites::ONE_TIME_EVENT_FLAGS);
	const uint32_t room_clear_begin = Disasm::ReadOffset16(rom, RomLabels::Sprites::ROOM_CLEAR_FLAGS);
	const uint32_t locked_doors_begin = Disasm::ReadOffset16(rom, RomLabels::Sprites::LOCKED_DOOR_SPRITE_FLAGS);
	const uint32_t permanent_switch_begin = Disasm::ReadOffset16(rom, RomLabels::Sprites::PERMANENT_SWITCH_FLAGS);
	const uint32_t trees_begin = Disasm::ReadOffset16(rom, RomLabels::Sprites::SACRED_TREE_FLAGS);
	const uint32_t sprite_ent_lut_begin = Disasm::ReadOffset16(rom, RomLabels::Sprites::SPRITE_GFX_IDX_LOOKUP);
	const uint32_t sprite_dims_begin = Disasm::ReadOffset16(rom, RomLabels::Sprites::SPRITE_DIMENSIONS_LOOKUP);
	const uint32_t offsets_begin = Disasm::ReadOffset16(rom, RomLabels::Sprites::ROOM_SPRITE_TABLE_OFFSETS);
	const uint32_t enemy_data_begin = Disasm::ReadOffset16(rom, RomLabels::Sprites::ENEMY_STATS);
	const uint32_t entity_table_begin = rom.read<uint32_t>(RomLabels::Sprites::ROOM_SPRITE_TABLE);
	const uint32_t entity_table_end = rom.get_section(RomLabels::Sprites::SPRITE_DATA_SECTION).end;

	const uint32_t visib_size = onetime_begin - visib_begin;
	const uint32_t onetime_size = room_clear_begin - onetime_begin;
	const uint32_t room_clear_size = locked_doors_begin - room_clear_begin;
	const uint32_t locked_doors_size = permanent_switch_begin - locked_doors_begin;
	const uint32_t permanent_switch_size = trees_begin - permanent_switch_begin;
	const uint32_t trees_size = sprite_ent_lut_begin - trees_begin;
	const uint32_t sprite_ent_lut_size = sprite_dims_begin - sprite_ent_lut_begin;
	const uint32_t sprite_dims_size = offsets_begin - sprite_dims_begin;
	const uint32_t offsets_size = enemy_data_begin - offsets_begin;
	const uint32_t enemy_data_size = entity_table_begin - enemy_data_begin;
	const uint32_t entity_table_size = entity_table_end - entity_table_begin;

	m_sprite_visibility_flags = DecodeFlags<EntityFlag>(DeserialiseFixedWidth<4>(rom.read_array<uint8_t>(visib_begin, visib_size)));
	m_one_time_event_flags = DecodeFlags<OneTimeEventFlag>(DeserialiseFixedWidth<6>(rom.read_array<uint8_t>(onetime_begin, onetime_size)));
	m_room_clear_flags = DecodeFlags<RoomClearFlag>(DeserialiseFixedWidth<4>(rom.read_array<uint8_t>(room_clear_begin, room_clear_size)));
	m_locked_door_flags = DecodeFlags<RoomClearFlag>(DeserialiseFixedWidth<4>(rom.read_array<uint8_t>(locked_doors_begin, locked_doors_size)));
	m_permanent_switch_flags = DecodeFlags<RoomClearFlag>(DeserialiseFixedWidth<4>(rom.read_array<uint8_t>(permanent_switch_begin, permanent_switch_size)));
	m_sacred_tree_flags = DecodeFlags<SacredTreeFlag>(DeserialiseFixedWidth<4>(rom.read_array<uint8_t>(trees_begin, trees_size)));
	m_item_properties = DeserialiseFixedWidth<4>(rom.read_array<uint8_t>(items_begin, items_size));
	m_inventory_items = rom.read_array<uint8_t>(inventory_items_section.begin, inventory_items_section.size());
	m_equip_inventory_layout = rom.read_array<uint8_t>(equip_layout_section.begin, equip_layout_section.size());
	m_input_playback = StripInputPlaybackFraming(rom.read_array<uint8_t>(input_playback_section.begin, input_playback_section.size()));

	// The 15 Friday animation tables are addressed by 15 individual pc-relative lea pointers. Each
	// table runs from its own pointer up to the next pointer (or the section end); computed by
	// nearest-greater boundary so the read is robust to the tables being reordered.
	const uint32_t friday_end = rom.get_section(RomLabels::Sprites::FRIDAY_ANIMATION_SECTION).end;
	std::array<uint32_t, NUM_FRIDAY_ANIMATIONS> friday_starts{};
	for (std::size_t i = 0; i < NUM_FRIDAY_ANIMATIONS; ++i)
	{
		friday_starts[i] = Disasm::ReadOffset16(rom, StrPrintf(RomLabels::Sprites::FRIDAY_ANIMATION, i + 1));
	}
	m_friday_animations.clear();
	m_friday_animation_files.clear();
	for (std::size_t i = 0; i < NUM_FRIDAY_ANIMATIONS; ++i)
	{
		uint32_t next = friday_end;
		for (uint32_t s : friday_starts)
		{
			if (s > friday_starts[i] && s < next)
			{
				next = s;
			}
		}
		m_friday_animations.push_back(rom.read_array<uint8_t>(friday_starts[i], next - friday_starts[i]));
		m_friday_animation_files.push_back(StrPrintf(RomLabels::Sprites::FRIDAY_ANIMATION_FILE, i + 1));
	}

	// The damage modifiers live in two fixed pc-relative word tables - four charged-sword boosts
	// then five armour defences - keyed here by the same constant names damage.inc uses in ASM mode.
	{
		const auto sword_section = rom.get_section(RomLabels::Sprites::CHARGED_SWORD_BOOST_SECTION);
		const auto armour_section = rom.get_section(RomLabels::Sprites::ARMOUR_DEFENCE_SECTION);
		const auto sword_values = rom.read_array<uint16_t>(sword_section.begin, sword_section.size() / sizeof(uint16_t));
		const auto armour_values = rom.read_array<uint16_t>(armour_section.begin, armour_section.size() / sizeof(uint16_t));
		m_damage_constants.clear();
		SetDefaultDamageConstants();
		for (std::size_t i = 0; i < DAMAGE_CONSTANTS.size(); ++i)
		{
			const auto& values = (i < NUM_SWORD_BOOSTS) ? sword_values : armour_values;
			const std::size_t idx = (i < NUM_SWORD_BOOSTS) ? i : (i - NUM_SWORD_BOOSTS);
			if (idx < values.size())
			{
				m_damage_constants[DAMAGE_CONSTANTS[i].name] = values[idx];
			}
		}
	}
	m_enemy_stats = DeserialiseMap<5>(rom.read_array<uint8_t>(enemy_data_begin, enemy_data_size));
	m_sprite_dimensions = DeserialiseMap<2>(rom.read_array<uint8_t>(sprite_dims_begin, sprite_dims_size));
	m_sprite_to_entity_lookup = DeserialiseMap(rom.read_array<uint8_t>(sprite_ent_lut_begin, sprite_ent_lut_size), true);
	auto anim_flags = DeserialiseMap(rom.read_array<uint8_t>(anim_flags_begin, anim_flags_size));
	std::transform(anim_flags.cbegin(), anim_flags.cend(), std::inserter(m_sprite_animation_flags, m_sprite_animation_flags.end()), [](const auto& elem)
		{
			return std::pair<uint8_t, AnimationFlags>(elem.first, AnimationFlags(elem.second));
		});
	auto sprite_behaviour_offsets = rom.read_array<uint8_t>(behav_offsets_begin, behav_offsets_size);
	auto sprite_behaviours = rom.read_array<uint8_t>(behav_table_begin, behav_table_size);
	LoadBehaviours(sprite_behaviour_offsets, sprite_behaviours);
	DeserialiseRoomEntityTable(rom.read_array<uint8_t>(offsets_begin, offsets_size),
		rom.read_array<uint8_t>(entity_table_begin, entity_table_size));

	return true;
}

bool SpriteData::AsmSaveSpriteFrames(const std::filesystem::path& dir)
{
	return std::all_of(m_frames.begin(), m_frames.end(), [&](auto& f) { return f.second->Save(dir); });
}

bool SpriteData::AsmSaveSpritePointers(const std::filesystem::path& dir)
{
	try
	{
		AsmFile frm_file, anim_file, spr_file;

		frm_file.WriteFileHeader(m_sprite_frames_data_file, "Sprite Frame Data");
		for (const auto& frame : m_frames)
		{
			frm_file << AsmFile::Label(frame.first) << AsmFile::IncludeFile(frame.second->GetFilename(), AsmFile::FileType::BINARY);
			frm_file << AsmFile::Align(2);
		}
		frm_file.WriteFile(dir / m_sprite_frames_data_file);
		anim_file.WriteFileHeader(m_sprite_anim_frames_file, "Sprite Frame Pointers");
		for (const auto& anim : m_animation_frames)
		{
			anim_file << AsmFile::Label(anim.first);
			for (const auto& frame : anim.second)
			{
				anim_file << frame;
			}
		}
		anim_file.WriteFile(dir / m_sprite_anim_frames_file);
		spr_file.WriteFileHeader(m_sprite_anims_file, "Sprite Animation Pointers");
		spr_file << AsmFile::Label(RomLabels::Sprites::SPRITE_SECTION);
		for (const auto& spr : m_animations)
		{
			spr_file << AsmFile::Label(m_names[spr.first]);
			for (const auto& anim : spr.second)
			{
				spr_file << anim;
			}
		}
		spr_file.WriteFile(dir / m_sprite_anims_file);
		ByteVector lut;
		lut.reserve(m_animations.size() * 2 * sizeof(uint16_t));
		uint16_t anim_count = 0;
		for (const auto& spr : m_animations)
		{
			lut.push_back((anim_count >> 8) & 0xFF);
			lut.push_back(anim_count & 0xFF);
			lut.push_back((m_sprite_max_tile_count[spr.first] >> 8) & 0xFF);
			lut.push_back(m_sprite_max_tile_count[spr.first] & 0xFF);
			anim_count += static_cast<uint16_t>(spr.second.size());
		}
		WriteBytes(lut, dir / m_sprite_lut_file);
		return true;
	}
	catch (const std::exception&)
	{
	}
	return false;
}

bool SpriteData::AsmSaveSpritePalettes(const std::filesystem::path& dir)
{
	try
	{
		auto proj1_bytes = SerialisePalArray(m_projectile1_palettes);
		WriteBytes(proj1_bytes, dir / m_proj1_pal_file);
		auto proj2_bytes = SerialisePalArray(m_projectile2_palettes);
		WriteBytes(proj2_bytes, dir / m_proj2_pal_file);
		auto lookup_bytes = SerialisePaletteLUT();
		WriteBytes(lookup_bytes, dir / m_palette_lut_file);

		AsmFile file;
		file.WriteFileHeader(m_palette_data_file, "Sprite Palette Data");
		file << AsmFile::Label(RomLabels::Sprites::PALETTE_LUT) << AsmFile::IncludeFile(m_palette_lut_file, AsmFile::FileType::BINARY);
		file << AsmFile::Label(RomLabels::Sprites::PALETTE_LO_DATA);
		for (const auto& pal : m_lo_palettes)
		{
			file << AsmFile::IncludeFile(pal->GetFilename(), AsmFile::FileType::BINARY);
			pal->Save(dir);
		}
		file << AsmFile::Label(RomLabels::Sprites::PALETTE_HI_DATA);
		for (const auto& pal : m_hi_palettes)
		{
			file << AsmFile::IncludeFile(pal->GetFilename(), AsmFile::FileType::BINARY);
			pal->Save(dir);
		}
		file.WriteFile(dir / m_palette_data_file);

		return true;
	}
	catch (const std::exception&)
	{
	}
	return false;
}

bool SpriteData::AsmSaveSpriteData(const std::filesystem::path& dir)
{
	std::vector<std::array<uint8_t, 2>> anim_flags;
	std::transform(m_sprite_animation_flags.cbegin(), m_sprite_animation_flags.cend(), std::back_inserter<std::vector<std::array<uint8_t, 2>>>(anim_flags), [](const auto& elem)
		{
			return std::array<uint8_t, 2>({ elem.first, elem.second.Pack() });
		});
	auto behaviour_bytes = PackBehaviours(m_sprite_behaviours, m_input_playback, m_sprite_behaviours_error);
	WriteBytes(SerialiseFixedWidth<4>(EncodeFlags(m_sprite_visibility_flags)), dir / m_sprite_visibility_flags_file);
	WriteBytes(SerialiseFixedWidth<6>(EncodeFlags(m_one_time_event_flags)), dir / m_one_time_event_flags_file);
	WriteBytes(SerialiseFixedWidth<4>(EncodeFlags(m_room_clear_flags)), dir / m_room_clear_flags_file);
	WriteBytes(SerialiseFixedWidth<4>(EncodeFlags(m_locked_door_flags)), dir / m_locked_door_sprite_flags_file);
	WriteBytes(SerialiseFixedWidth<4>(EncodeFlags(m_permanent_switch_flags)), dir / m_permanent_switch_flags_file);
	WriteBytes(SerialiseFixedWidth<4>(EncodeFlags(m_sacred_tree_flags)), dir / m_sacred_tree_flags_file);
	WriteBytes(SerialiseFixedWidth<4>(m_item_properties, false), dir / m_item_properties_file);
	WriteBytes(m_inventory_items, dir / m_inventory_items_file);
	WriteBytes(m_equip_inventory_layout, dir / m_equip_inventory_layout_file);
	WriteBytes(FrameInputPlayback(m_input_playback), dir / m_input_playback_file);
	WriteBytes(SerialiseMap<5>(m_enemy_stats), dir / m_enemy_stats_file);
	WriteBytes(SerialiseMap<2>(m_sprite_dimensions), dir / m_sprite_dimensions_lookup_file);
	WriteBytes(SerialiseMap(m_sprite_to_entity_lookup, true), dir / m_sprite_gfx_idx_lookup_file);
	WriteBytes(SerialiseFixedWidth<2>(anim_flags), dir / m_sprite_anim_flags_lookup_file);
	WriteBytes(behaviour_bytes.first, dir / m_sprite_behaviour_offset_file);
	WriteBytes(behaviour_bytes.second, dir / m_sprite_behaviour_table_file);
	auto result = SerialiseRoomEntityTable();
	WriteBytes(result.first, dir / m_room_sprite_table_file);
	WriteBytes(result.second, dir / m_room_sprite_table_offsets_file);
	bool retval = AsmSaveFridayAnimations(dir);
	retval = AsmSaveDamageConstants(dir) && retval;
	return retval;
}

bool SpriteData::AsmSaveFridayAnimations(const std::filesystem::path& dir)
{
	try
	{
		AsmFile file;
		file.WriteFileHeader(m_friday_animation_data_file, "Friday Animation Data");
		for (std::size_t i = 0; i < m_friday_animations.size(); ++i)
		{
			std::filesystem::path path = (i < m_friday_animation_files.size())
				? m_friday_animation_files[i]
				: std::filesystem::path(StrPrintf(RomLabels::Sprites::FRIDAY_ANIMATION_FILE, i + 1));
			file << AsmFile::Label(StrPrintf(RomLabels::Sprites::FRIDAY_ANIMATION, i + 1))
			     << AsmFile::IncludeFile(path, AsmFile::FileType::BINARY);
			file << AsmFile::Align(2);
			WriteBytes(m_friday_animations[i], dir / path);
		}
		file.WriteFile(dir / m_friday_animation_data_file);
		return true;
	}
	catch (const std::exception&)
	{
	}
	return false;
}

bool SpriteData::RomPrepareInjectSpriteFrames(const Rom& rom)
{
	uint32_t begin = rom.get_section(RomLabels::Sprites::SPRITE_SECTION).begin;
	uint32_t lut_size = static_cast<uint32_t>(m_animations.size() * 2 * sizeof(uint16_t));
	uint32_t anim_ptr_table_size = static_cast<uint32_t>(m_animation_frames.size() * sizeof(uint32_t));
	uint32_t frame_ptr_table_size = std::accumulate(m_animation_frames.cbegin(), m_animation_frames.cend(), 0,
		[](int sum, const auto& elem) {
			return sum + static_cast<int>(elem.second.size());
		}) * sizeof(uint32_t);

	// Reserve enough space for pointers, etc.
	const uint32_t anim_ptrs_begin = begin + sizeof(uint32_t) + lut_size;
	const uint32_t frame_ptrs_begin = anim_ptrs_begin + anim_ptr_table_size;
	const uint32_t frames_begin = frame_ptrs_begin + frame_ptr_table_size;
	ByteVectorPtr bytes(std::make_shared<ByteVector>(frames_begin - begin));
	std::unordered_map<std::string, uint32_t> frame_ptrs;

	for (const auto& f : m_frames)
	{
		auto b = f.second->GetBytes();
		frame_ptrs.insert({ f.first, static_cast<uint32_t>(begin + bytes->size()) });
		bytes->insert(bytes->end(), b->begin(), b->end());
		if (((bytes->size() + begin) & 1) == 1)
		{
			bytes->push_back(0xFF);
		}
	}

	auto it = Insert<uint32_t>(bytes->begin(), anim_ptrs_begin);
	uint16_t anim_count = 0;
	for (const auto& spr : m_animations)
	{
		it = Insert<uint16_t>(it, anim_count);
		it = Insert<uint16_t>(it, m_sprite_max_tile_count[spr.first]);
		anim_count += static_cast<uint16_t>(spr.second.size());
	}
	uint32_t frame_count = 0;
	for (const auto& anim : m_animation_frames)
	{
		it = Insert<uint32_t>(it, frame_count * sizeof(uint32_t) + frame_ptrs_begin);
		frame_count += static_cast<uint32_t>(anim.second.size());
	}
	for (const auto& anim : m_animation_frames)
	{
		for (const auto& frame : anim.second)
		{
			it = Insert<uint32_t>(it, frame_ptrs[frame]);
		}
	}

	m_pending_writes.push_back({ RomLabels::Sprites::SPRITE_SECTION, bytes });

	return true;
}

bool SpriteData::RomPrepareInjectSpritePalettes(const Rom& rom)
{
	uint32_t proj1_begin = rom.get_section(RomLabels::Sprites::PALETTE_PROJECTILE_1).begin;
	auto proj1_bytes = std::make_shared<ByteVector>(SerialisePalArray(m_projectile1_palettes));

	uint32_t proj2_begin = rom.get_section(RomLabels::Sprites::PALETTE_PROJECTILE_2).begin;
	auto proj2_bytes = std::make_shared<ByteVector>(SerialisePalArray(m_projectile2_palettes));

	uint32_t pal_lut_begin = rom.get_section(RomLabels::Sprites::PALETTE_DATA).begin;
	auto bytes = std::make_shared<ByteVector>(SerialisePaletteLUT());
	uint32_t lo_pals_begin = pal_lut_begin + static_cast<uint32_t>(bytes->size());
	for (const auto& p : m_lo_palettes)
	{
		auto b = p->GetBytes();
		bytes->insert(bytes->end(), b->cbegin(), b->cend());
	}
	uint32_t hi_pals_begin = pal_lut_begin + static_cast<uint32_t>(bytes->size());
	for (const auto& p : m_hi_palettes)
	{
		auto b = p->GetBytes();
		bytes->insert(bytes->end(), b->cbegin(), b->cend());
	}

	m_pending_writes.push_back({ RomLabels::Sprites::PALETTE_DATA, bytes });
	m_pending_writes.push_back(Asm::WriteOffset8(rom, RomLabels::Sprites::PALETTE_LUT, pal_lut_begin));
	m_pending_writes.push_back(Asm::WriteOffset8(rom, RomLabels::Sprites::PALETTE_LO_DATA, lo_pals_begin));
	m_pending_writes.push_back(Asm::WriteOffset8(rom, RomLabels::Sprites::PALETTE_HI_DATA, hi_pals_begin));
	m_pending_writes.push_back({ RomLabels::Sprites::PALETTE_PROJECTILE_1, proj1_bytes });
	m_pending_writes.push_back(Asm::WriteOffset8(rom, RomLabels::Sprites::PALETTE_PROJECTILE_1_MOVEW1, proj1_begin));
	m_pending_writes.push_back(Asm::WriteOffset8(rom, RomLabels::Sprites::PALETTE_PROJECTILE_1_MOVEW2, proj1_begin + 2));
	m_pending_writes.push_back(Asm::WriteOffset8(rom, RomLabels::Sprites::PALETTE_PROJECTILE_1_MOVEW3, proj1_begin));
	m_pending_writes.push_back(Asm::WriteOffset8(rom, RomLabels::Sprites::PALETTE_PROJECTILE_1_MOVEW4, proj1_begin + 2));
	m_pending_writes.push_back({ RomLabels::Sprites::PALETTE_PROJECTILE_2, proj2_bytes });
	m_pending_writes.push_back(Asm::WriteOffset8(rom, RomLabels::Sprites::PALETTE_PROJECTILE_2_MOVEW1, proj2_begin));
	m_pending_writes.push_back(Asm::WriteOffset8(rom, RomLabels::Sprites::PALETTE_PROJECTILE_2_MOVEW2, proj2_begin + 2));
	m_pending_writes.push_back(Asm::WriteOffset8(rom, RomLabels::Sprites::PALETTE_PROJECTILE_2_MOVEW3, proj2_begin + 4));
	m_pending_writes.push_back(Asm::WriteOffset8(rom, RomLabels::Sprites::PALETTE_PROJECTILE_2_MOVEW4, proj2_begin + 6));

	return true;
}

bool SpriteData::RomPrepareInjectSpriteData(const Rom& rom)
{
	auto room_entities = SerialiseRoomEntityTable();
	auto behaviour_bytes = PackBehaviours(m_sprite_behaviours, m_input_playback, m_sprite_behaviours_error);

	uint32_t item_begin = rom.get_section(RomLabels::Sprites::ITEM_PROPERTIES_SECTION).begin;
	auto item_bytes = std::make_shared<ByteVector>(SerialiseFixedWidth<4>(m_item_properties, false));

	// The inventory layout tables are referenced pc-relative, so they have no pointer to
	// patch - they are written back in place at their fixed sections.
	auto inventory_items_bytes = std::make_shared<ByteVector>(m_inventory_items);
	auto equip_layout_bytes = std::make_shared<ByteVector>(m_equip_inventory_layout);
	auto input_playback_bytes = std::make_shared<ByteVector>(FrameInputPlayback(m_input_playback));

	std::vector<std::array<uint8_t, 2>> anim_flags;
	std::transform(m_sprite_animation_flags.cbegin(), m_sprite_animation_flags.cend(), std::back_inserter<std::vector<std::array<uint8_t, 2>>>(anim_flags), [](const auto& elem)
		{
			return std::array<uint8_t, 2>({ elem.first, elem.second.Pack() });
		});
	uint32_t unk_begin = rom.get_section(RomLabels::Sprites::SPRITE_ANIM_FLAGS_LOOKUP_SECTION).begin;
	auto unk_bytes = std::make_shared<ByteVector>(SerialiseFixedWidth<2>(anim_flags));

	uint32_t behavoff_begin = rom.get_section(RomLabels::Sprites::SPRITE_BEHAVIOUR_SECTION).begin;
	auto behav_bytes = std::make_shared<ByteVector>(behaviour_bytes.first);
	uint32_t behavtab_begin = behavoff_begin + static_cast<uint32_t>(behav_bytes->size());
	behav_bytes->insert(behav_bytes->end(), behaviour_bytes.second.cbegin(), behaviour_bytes.second.cend());

	uint32_t visib_begin = rom.get_section(RomLabels::Sprites::SPRITE_DATA_SECTION).begin;
	auto data_bytes = std::make_shared<ByteVector>(SerialiseFixedWidth<4>(EncodeFlags(m_sprite_visibility_flags)));

	uint32_t onetime_begin = static_cast<uint32_t>(data_bytes->size()) + visib_begin;
	auto onetime_bytes = SerialiseFixedWidth<6>(EncodeFlags(m_one_time_event_flags));
	data_bytes->insert(data_bytes->end(), onetime_bytes.cbegin(), onetime_bytes.cend());

	uint32_t clear_begin = static_cast<uint32_t>(data_bytes->size()) + visib_begin;
	auto clear_bytes = SerialiseFixedWidth<4>(EncodeFlags(m_room_clear_flags));
	data_bytes->insert(data_bytes->end(), clear_bytes.cbegin(), clear_bytes.cend());

	uint32_t door_begin = static_cast<uint32_t>(data_bytes->size()) + visib_begin;
	auto door_bytes = SerialiseFixedWidth<4>(EncodeFlags(m_locked_door_flags));
	data_bytes->insert(data_bytes->end(), door_bytes.cbegin(), door_bytes.cend());

	uint32_t switch_begin = static_cast<uint32_t>(data_bytes->size()) + visib_begin;
	auto switch_bytes = SerialiseFixedWidth<4>(EncodeFlags(m_permanent_switch_flags));
	data_bytes->insert(data_bytes->end(), switch_bytes.cbegin(), switch_bytes.cend());

	uint32_t tree_begin = static_cast<uint32_t>(data_bytes->size()) + visib_begin;
	auto tree_bytes = SerialiseFixedWidth<4>(EncodeFlags(m_sacred_tree_flags));
	data_bytes->insert(data_bytes->end(), tree_bytes.cbegin(), tree_bytes.cend());

	uint32_t sprent_begin = static_cast<uint32_t>(data_bytes->size()) + visib_begin;
	auto sprent_bytes = SerialiseMap(m_sprite_to_entity_lookup, true);
	data_bytes->insert(data_bytes->end(), sprent_bytes.cbegin(), sprent_bytes.cend());

	uint32_t hitbox_begin = static_cast<uint32_t>(data_bytes->size()) + visib_begin;
	auto hitbox_bytes = SerialiseMap<2>(m_sprite_dimensions);
	data_bytes->insert(data_bytes->end(), hitbox_bytes.cbegin(), hitbox_bytes.cend());
	if ((data_bytes->size() & 1) == 1)
	{
		data_bytes->push_back(0xFF);
	}

	uint32_t offsets_begin = static_cast<uint32_t>(data_bytes->size()) + visib_begin;
	data_bytes->insert(data_bytes->end(), room_entities.second.cbegin(), room_entities.second.cend());

	uint32_t enemy_begin = static_cast<uint32_t>(data_bytes->size()) + visib_begin;
	auto enemy_bytes = SerialiseMap<5>(m_enemy_stats);
	data_bytes->insert(data_bytes->end(), enemy_bytes.cbegin(), enemy_bytes.cend());

	uint32_t table_begin = static_cast<uint32_t>(data_bytes->size()) + visib_begin;
	data_bytes->insert(data_bytes->end(), room_entities.first.cbegin(), room_entities.first.cend());

	m_pending_writes.push_back({ RomLabels::Sprites::ITEM_PROPERTIES_SECTION, item_bytes });
	m_pending_writes.push_back(Asm::WriteOffset8(rom, RomLabels::Sprites::ITEM_PROPERTIES, item_begin));
	m_pending_writes.push_back({ RomLabels::Sprites::INVENTORY_ITEMS_SECTION, inventory_items_bytes });
	m_pending_writes.push_back({ RomLabels::Sprites::EQUIP_INVENTORY_LAYOUT_SECTION, equip_layout_bytes });
	m_pending_writes.push_back({ RomLabels::Sprites::INPUT_PLAYBACK_SECTION, input_playback_bytes });

	// The damage modifiers are two fixed pc-relative word tables (four sword boosts, then five
	// armour defences), so like the inventory tables they are written back in place with no pointer
	// to patch. Words are big-endian, taken from m_damage_constants in the canonical order.
	auto sword_boost_bytes = std::make_shared<ByteVector>();
	auto armour_defence_bytes = std::make_shared<ByteVector>();
	for (std::size_t i = 0; i < DAMAGE_CONSTANTS.size(); ++i)
	{
		auto it = m_damage_constants.find(DAMAGE_CONSTANTS[i].name);
		const uint16_t value = (it != m_damage_constants.cend()) ? it->second : DAMAGE_CONSTANTS[i].value;
		auto& dst = (i < NUM_SWORD_BOOSTS) ? *sword_boost_bytes : *armour_defence_bytes;
		dst.push_back(static_cast<uint8_t>(value >> 8));
		dst.push_back(static_cast<uint8_t>(value & 0xFF));
	}
	m_pending_writes.push_back({ RomLabels::Sprites::CHARGED_SWORD_BOOST_SECTION, sword_boost_bytes });
	m_pending_writes.push_back({ RomLabels::Sprites::ARMOUR_DEFENCE_SECTION, armour_defence_bytes });

	// Lay the 15 Friday tables out contiguously in their section (kept 2-byte aligned) and patch
	// each animation's pc-relative lea to point at its new start.
	const uint32_t friday_begin = rom.get_section(RomLabels::Sprites::FRIDAY_ANIMATION_SECTION).begin;
	auto friday_bytes = std::make_shared<ByteVector>();
	for (std::size_t i = 0; i < m_friday_animations.size(); ++i)
	{
		const uint32_t addr = friday_begin + static_cast<uint32_t>(friday_bytes->size());
		friday_bytes->insert(friday_bytes->end(), m_friday_animations[i].cbegin(), m_friday_animations[i].cend());
		if ((friday_bytes->size() & 1) == 1)
		{
			friday_bytes->push_back(0xFF);
		}
		m_pending_writes.push_back(Asm::WriteOffset16(rom, StrPrintf(RomLabels::Sprites::FRIDAY_ANIMATION, i + 1), addr));
	}
	m_pending_writes.push_back({ RomLabels::Sprites::FRIDAY_ANIMATION_SECTION, friday_bytes });
	m_pending_writes.push_back({ RomLabels::Sprites::SPRITE_ANIM_FLAGS_LOOKUP_SECTION, unk_bytes });
	m_pending_writes.push_back(Asm::WriteOffset16(rom, RomLabels::Sprites::SPRITE_ANIM_FLAGS_LOOKUP, unk_begin));
	m_pending_writes.push_back({ RomLabels::Sprites::SPRITE_BEHAVIOUR_SECTION, behav_bytes });
	m_pending_writes.push_back(Asm::WriteOffset16(rom, RomLabels::Sprites::SPRITE_BEHAVIOUR_OFFSETS, behavoff_begin));
	m_pending_writes.push_back(Asm::WriteOffset16(rom, RomLabels::Sprites::SPRITE_BEHAVIOUR_TABLE, behavtab_begin));
	m_pending_writes.push_back({ RomLabels::Sprites::SPRITE_DATA_SECTION, data_bytes });
	m_pending_writes.push_back(Asm::WriteOffset16(rom, RomLabels::Sprites::SPRITE_VISIBILITY_FLAGS, visib_begin));
	m_pending_writes.push_back(Asm::WriteOffset16(rom, RomLabels::Sprites::ONE_TIME_EVENT_FLAGS, onetime_begin));
	m_pending_writes.push_back(Asm::WriteOffset16(rom, RomLabels::Sprites::ROOM_CLEAR_FLAGS, clear_begin));
	m_pending_writes.push_back(Asm::WriteOffset16(rom, RomLabels::Sprites::LOCKED_DOOR_SPRITE_FLAGS, door_begin));
	m_pending_writes.push_back(Asm::WriteOffset16(rom, RomLabels::Sprites::PERMANENT_SWITCH_FLAGS, switch_begin));
	m_pending_writes.push_back(Asm::WriteOffset16(rom, RomLabels::Sprites::SACRED_TREE_FLAGS, tree_begin));
	m_pending_writes.push_back(Asm::WriteOffset16(rom, RomLabels::Sprites::SPRITE_GFX_IDX_LOOKUP, sprent_begin));
	m_pending_writes.push_back(Asm::WriteOffset16(rom, RomLabels::Sprites::SPRITE_DIMENSIONS_LOOKUP, hitbox_begin));
	m_pending_writes.push_back(Asm::WriteOffset16(rom, RomLabels::Sprites::ROOM_SPRITE_TABLE_OFFSETS, offsets_begin));
	m_pending_writes.push_back(Asm::WriteOffset16(rom, RomLabels::Sprites::ENEMY_STATS, enemy_begin));
	m_pending_writes.push_back(Asm::WriteAddress32(RomLabels::Sprites::ROOM_SPRITE_TABLE, table_begin));

	return true;
}

SpriteData::AnimationFlags::AnimationFlags()
  : idle_animation_frames(IdleAnimationFrameCount::ONE_FRAME),
	idle_animation_source(IdleAnimationSource::USE_WALK_FRAMES),
	jump_animation_source(JumpAnimationSource::USE_IDLE_FRAMES),
	walk_animation_frame_count(WalkAnimationFrameCount::FOUR_FRAMES),
	do_not_rotate(false),
	take_damage_animation_source(TakeDamageAnimationSource::USE_IDLE_FRAMES),
	has_full_animations(false)
{
}

SpriteData::AnimationFlags::AnimationFlags(uint8_t packed)
  : idle_animation_frames((packed & (1 << 0)) > 0 ? IdleAnimationFrameCount::ONE_FRAME : IdleAnimationFrameCount::TWO_FRAMES),
	idle_animation_source((packed & (1 << 1)) > 0 ? IdleAnimationSource::DEDICATED : IdleAnimationSource::USE_WALK_FRAMES),
	jump_animation_source((packed & (1 << 2)) > 0 ? JumpAnimationSource::DEDICATED : JumpAnimationSource::USE_IDLE_FRAMES),
	walk_animation_frame_count((packed & (1 << 3)) > 0 ? WalkAnimationFrameCount::TWO_FRAMES : WalkAnimationFrameCount::FOUR_FRAMES),
	do_not_rotate((packed & (1 << 4)) > 0),
	take_damage_animation_source((packed & (1 << 5)) > 0 ? TakeDamageAnimationSource::DEDICATED : TakeDamageAnimationSource::USE_IDLE_FRAMES),
	has_full_animations((packed & (1 << 6)) > 0)
{
}

uint8_t SpriteData::AnimationFlags::Pack() const
{
	return uint8_t(
		(idle_animation_frames == IdleAnimationFrameCount::ONE_FRAME ? (1 << 0) : 0) |
		(idle_animation_source == IdleAnimationSource::DEDICATED ? (1 << 1) : 0) |
		(jump_animation_source == JumpAnimationSource::DEDICATED ? (1 << 2) : 0) |
		(walk_animation_frame_count == WalkAnimationFrameCount::TWO_FRAMES ? (1 << 3) : 0) |
		(do_not_rotate ? (1 << 4) : 0) |
		(take_damage_animation_source == TakeDamageAnimationSource::DEDICATED ? (1 << 5) : 0) |
		(has_full_animations ? (1 << 6) : 0)
	);
}

bool SpriteData::AnimationFlags::IsDefault() const
{
	return (idle_animation_frames == IdleAnimationFrameCount::ONE_FRAME) &&
		   (idle_animation_source == IdleAnimationSource::USE_WALK_FRAMES) &&
		   (jump_animation_source == JumpAnimationSource::USE_IDLE_FRAMES) &&
		   (walk_animation_frame_count == WalkAnimationFrameCount::FOUR_FRAMES) &&
		   !do_not_rotate &&
		   (take_damage_animation_source == TakeDamageAnimationSource::USE_IDLE_FRAMES) &&
		   !has_full_animations;
}

bool SpriteData::AnimationFlags::operator==(const AnimationFlags& rhs) const
{
	return (this->idle_animation_frames == rhs.idle_animation_frames) &&
		   (this->idle_animation_source == rhs.idle_animation_source) &&
		   (this->jump_animation_source == rhs.jump_animation_source) &&
		   (this->walk_animation_frame_count == rhs.walk_animation_frame_count) &&
	       (this->do_not_rotate == rhs.do_not_rotate) &&
		   (this->take_damage_animation_source == rhs.take_damage_animation_source) &&
		   (this->has_full_animations == rhs.has_full_animations);
}

bool SpriteData::AnimationFlags::operator!=(const AnimationFlags& rhs) const
{
	return !(*this == rhs);
}

SpriteData::ItemProperties::ItemProperties(const std::array<uint8_t, 4>& elems)
{
	verb = (elems[0] >> 4) + 12;
	max_quantity = elems[0] & 0x0F;
	equipment_index = elems[1];
	price = (elems[2] << 8) | elems[3];
}

std::array<uint8_t, 4> SpriteData::ItemProperties::Pack() const
{
	return std::array<uint8_t, 4>
	{
		static_cast<uint8_t>(((verb - 12) << 4) | (max_quantity & 0x0F)),
		equipment_index,
		static_cast<uint8_t>(price >> 8),
		static_cast<uint8_t>(price & 0xFF)
	};
}

SpriteData::EnemyStats::EnemyStats(const std::array<uint8_t, 5>& elems)
{
	health = elems[0];
	defence = elems[1];
	gold_drop = elems[2];
	attack = elems[3] & 0x7F;
	item_drop = elems[4] & 0x3F;
	drop_probability = static_cast<SpriteData::EnemyStats::DropProbability>((elems[4] >> 6) | ((elems[3] & 0x80) >> 5));
}

std::array<uint8_t, 5> SpriteData::EnemyStats::Pack() const
{
	uint8_t prob = static_cast<uint8_t>(drop_probability);
	return std::array<uint8_t, 5>
	{
		health,
		defence,
		gold_drop,
		static_cast<uint8_t>((attack & 0x7F) | ((prob & 0x04) << 5)),
		static_cast<uint8_t>((item_drop & 0x3F) | (prob << 6))
	};
}

namespace {

static_assert(NUM_ARMOUR_DEFENCES == SpriteData::ARMOUR_DEFENCE_COUNT, "ArmourDefence holds the five armour damage constants");

// The code the equipment rules are read from, as the stock routines have it.
// UpdatePlayerDefence: clr.w d0 / move.b (g_EquippedArmour).l,d0 / subi.b #first,d0 /
// addq.b #1,d0 / cmpi.b #ARMOUR_DEFENCE_COUNT,d0 / bcs.s +2 / clr.b d0 / add.b d0,d0 /
// move.w ArmourDefence(pc,d0.w),(Player_Defence).l / rts, the table right after it. The offsets
// are from the subi.b operand.
constexpr uint16_t OP_CLR_W_D0 = 0x4240;
constexpr uint16_t OP_MOVE_B_ABS_L_TO_D0 = 0x1039;
constexpr uint16_t OP_SUBI_B_D0 = 0x0400;
constexpr uint16_t OP_ADDQ_B_1_D0 = 0x5200;
constexpr uint16_t OP_CMPI_B_D0 = 0x0C00;
constexpr uint16_t OP_BCS_S_2 = 0x6502;
constexpr uint16_t OP_CLR_B_D0 = 0x4200;
constexpr uint16_t OP_ADD_B_D0_D0 = 0xD000;
constexpr uint16_t OP_MOVE_W_PC_INDEX_TO_ABS_L = 0x33FB;
constexpr uint16_t OP_RTS = 0x4E75;
constexpr uint16_t EXT_INDEX_D0_W_EQUIP = 0x0000;
// UpdateEquipPal: lea ArmourPalSwapIdx(pc),a0 / lea (abs).l,a1 / lea ArmourPalSwaps(pc),a2 /
// move.b (g_EquippedArmour).l,d0 / bsr.s UpdateEquipPalEntries / lea SwordPalSwapIdx(pc),a0 /
// lea SwordPalSwaps(pc),a2 / move.b (g_EquippedSword).l,d0 / bsr.s UpdateEquipPalEntries / rts,
// then UpdateEquipPalEntries itself (the scan, with no bound, and the copy of a colour pair).
// Graphics::ARMOUR_PAL_SWAPS names the third lea.
constexpr uint16_t OP_LEA_PC_A0 = 0x41FA;
constexpr uint16_t OP_LEA_ABS_L_A1 = 0x43F9;
constexpr uint16_t OP_LEA_PC_A2 = 0x45FA;
constexpr uint16_t OP_BSR_S = 0x6100;
constexpr uint16_t BRANCH_MASK = 0xFF00;
constexpr uint32_t EQUIP_PAL_TO_ARMOUR_PAL_LEA = 10;
constexpr uint32_t EQUIP_PAL_TO_SWORD_PAL_LEA = 26;
constexpr std::array<uint16_t, 11> EQUIP_PAL_SCAN = { 0x4241, 0xB010, 0x6706, 0x5288, 0x5841, 0x60F6, 0x32F2, 0x1000, 0x32F2, 0x1002, 0x4E75 };
// The bytes of a colour pair (two Mega Drive colours).
constexpr std::size_t EQUIP_PAL_PAIR_BYTES = 4;

const char* const EQUIP_ARMOUR_DEFENCE_KEY = "armour_defence";
const char* const EQUIP_DEFAULT_KEY = "default";
const char* const EQUIP_ITEMS_KEY = "items";
const char* const EQUIP_SWORD_PALETTE_ITEMS_KEY = "sword_palette_items";
const char* const EQUIP_ARMOUR_PALETTE_ITEMS_KEY = "armour_palette_items";

std::string EquipHex(uint16_t value)
{
	return StrPrintf(value > 0xFF ? "0x%03X" : "0x%02X", value);
}

// The equipment rules in the ROM's code (armour_defence left 0), and the colour pairs of the
// two palettes the lists select from. Throws, saying which code is not as expected, if it is
// not the stock code.
struct RomEquipmentCode
{
	SpriteData::EquipmentRules rules;
	std::size_t sword_pairs = 0;
	std::size_t armour_pairs = 0;
};

RomEquipmentCode ReadRomEquipmentRules(const Rom& rom)
{
	namespace L = RomLabels::Sprites;
	namespace G = RomLabels::Graphics;
	const auto word = [&](uint32_t address) { return rom.read<uint16_t>(address); };
	const auto pc_relative = [&](uint32_t extension) { return static_cast<uint32_t>(extension + static_cast<int16_t>(word(extension))); };
	const auto short_branch = [&](uint32_t at) { return static_cast<uint32_t>(at + 2 + static_cast<int8_t>(word(at) & 0xFF)); };
	for (const auto& label : { L::EQUIP_FIRST_BREASTPLATE, G::ARMOUR_PAL_SWAPS, G::SWORD_PAL_SWAPS })
	{
		if (!rom.address_exists(label))
		{
			throw std::runtime_error("this library has no address for " + label);
		}
	}
	for (const auto& label : { L::ARMOUR_DEFENCE_SECTION, L::EQUIP_SWORD_PAL_ITEMS_SECTION, L::EQUIP_ARMOUR_PAL_ITEMS_SECTION, G::EQUIP_PAL_SECTION })
	{
		if (!rom.section_exists(label))
		{
			throw std::runtime_error("this library has no address for " + label);
		}
	}
	RomEquipmentCode found;
	auto& rules = found.rules;

	const uint32_t first = rom.get_address(L::EQUIP_FIRST_BREASTPLATE);
	const auto defence = rom.get_section(L::ARMOUR_DEFENCE_SECTION);
	const uint16_t extension = word(first + 16);
	const uint32_t armour_ram = rom.read<uint32_t>(first - 6);
	if (word(first - 10) != OP_CLR_W_D0 || word(first - 8) != OP_MOVE_B_ABS_L_TO_D0 || word(first - 2) != OP_SUBI_B_D0 ||
		word(first) > 0xFF || word(first + 2) != OP_ADDQ_B_1_D0 || word(first + 4) != OP_CMPI_B_D0 ||
		word(first + 6) != SpriteData::ARMOUR_DEFENCE_COUNT || word(first + 8) != OP_BCS_S_2 || word(first + 10) != OP_CLR_B_D0 ||
		word(first + 12) != OP_ADD_B_D0_D0 || word(first + 14) != OP_MOVE_W_PC_INDEX_TO_ABS_L ||
		(extension & 0xFF00) != EXT_INDEX_D0_W_EQUIP || first + 16 + static_cast<int8_t>(extension & 0xFF) != defence.begin ||
		defence.size() != SpriteData::ARMOUR_DEFENCE_COUNT * sizeof(uint16_t) || word(first + 22) != OP_RTS)
	{
		throw std::runtime_error(L::EQUIP_DEFENCE_ROUTINE + " (" + L::EQUIP_DEFENCE_FILE + ") at " + RomAddressText(first - 10) +
			" isn't the code this library knows");
	}
	rules.first_breastplate = static_cast<uint8_t>(word(first));

	const uint32_t routine = rom.get_address(G::ARMOUR_PAL_SWAPS) - EQUIP_PAL_TO_ARMOUR_PAL_LEA;
	const auto sword_items = rom.get_section(L::EQUIP_SWORD_PAL_ITEMS_SECTION);
	const auto armour_items = rom.get_section(L::EQUIP_ARMOUR_PAL_ITEMS_SECTION);
	const uint32_t scan = short_branch(routine + 20);
	const uint32_t armour_pal = pc_relative(routine + 12);
	const uint32_t sword_pal = pc_relative(routine + 28);
	const uint32_t pal_end = rom.get_section(G::EQUIP_PAL_SECTION).end;
	bool scan_ok = true;
	for (std::size_t i = 0; i < EQUIP_PAL_SCAN.size(); ++i)
	{
		scan_ok = scan_ok && word(static_cast<uint32_t>(scan + 2 * i)) == EQUIP_PAL_SCAN[i];
	}
	if (word(routine) != OP_LEA_PC_A0 || pc_relative(routine + 2) != armour_items.begin || word(routine + 4) != OP_LEA_ABS_L_A1 ||
		word(routine + 10) != OP_LEA_PC_A2 || word(routine + 14) != OP_MOVE_B_ABS_L_TO_D0 ||
		rom.read<uint32_t>(routine + 16) != armour_ram || (word(routine + 20) & BRANCH_MASK) != OP_BSR_S ||
		word(routine + 22) != OP_LEA_PC_A0 || pc_relative(routine + 24) != sword_items.begin ||
		rom.get_address(G::SWORD_PAL_SWAPS) != routine + EQUIP_PAL_TO_SWORD_PAL_LEA || word(routine + 26) != OP_LEA_PC_A2 ||
		word(routine + 30) != OP_MOVE_B_ABS_L_TO_D0 || rom.read<uint32_t>(routine + 32) + 1 != armour_ram ||
		(word(routine + 36) & BRANCH_MASK) != OP_BSR_S || short_branch(routine + 36) != scan || word(routine + 38) != OP_RTS ||
		!scan_ok || sword_items.size() != SpriteData::EQUIP_PALETTE_ITEMS || armour_items.size() != SpriteData::EQUIP_PALETTE_ITEMS ||
		sword_pal >= armour_pal || armour_pal >= pal_end || (armour_pal - sword_pal) % EQUIP_PAL_PAIR_BYTES != 0 ||
		(pal_end - armour_pal) % EQUIP_PAL_PAIR_BYTES != 0)
	{
		throw std::runtime_error(L::EQUIP_PAL_ROUTINE + " (" + L::EQUIP_PAL_FILE + ") at " + RomAddressText(routine) +
			" isn't the code this library knows");
	}
	for (std::size_t i = 0; i < SpriteData::EQUIP_PALETTE_ITEMS; ++i)
	{
		rules.sword_palette_items[i] = rom.read<uint8_t>(static_cast<uint32_t>(sword_items.begin + i));
		rules.armour_palette_items[i] = rom.read<uint8_t>(static_cast<uint32_t>(armour_items.begin + i));
	}
	found.sword_pairs = (armour_pal - sword_pal) / EQUIP_PAL_PAIR_BYTES;
	found.armour_pairs = (pal_end - armour_pal) / EQUIP_PAL_PAIR_BYTES;
	return found;
}

// Why the rules can't be held by the code, or nullopt if they can. sword_pairs and armour_pairs
// are the colour pairs the lists select from.
std::optional<std::string> EquipmentValuesProblem(const SpriteData::EquipmentRules& r, std::size_t sword_pairs, std::size_t armour_pairs)
{
	if (r.first_breastplate + SpriteData::ARMOUR_DEFENCE_COUNT - 1 > SpriteData::ITEM_ID_COUNT)
	{
		return StrPrintf("The first breastplate must be an item from 0 to %d, so that the %d breastplates are all items.",
			static_cast<int>(SpriteData::ITEM_ID_COUNT - (SpriteData::ARMOUR_DEFENCE_COUNT - 1)),
			static_cast<int>(SpriteData::ARMOUR_DEFENCE_COUNT - 1));
	}
	const auto list = [](const auto& items, std::size_t pairs, const char* what) -> std::optional<std::string>
	{
		for (std::size_t i = 0; i < items.size(); ++i)
		{
			if (items[i] >= SpriteData::ITEM_ID_COUNT)
			{
				return StrPrintf("The %s must be items (0 to %d).", what, static_cast<int>(SpriteData::ITEM_ID_COUNT - 1));
			}
			if (i >= pairs && std::find(items.cbegin(), items.cbegin() + i, items[i]) == items.cbegin() + i)
			{
				return StrPrintf("The %s's entry %d must repeat an item listed before it: its palette has %d colour pairs, so "
					"the entry is never to be selected.", what, static_cast<int>(i), static_cast<int>(pairs));
			}
		}
		return std::nullopt;
	};
	if (auto problem = list(r.sword_palette_items, sword_pairs, EQUIP_SWORD_PALETTE_ITEMS_KEY))
	{
		return problem;
	}
	return list(r.armour_palette_items, armour_pairs, EQUIP_ARMOUR_PALETTE_ITEMS_KEY);
}

// The lines of UpdatePlayerDefence and UpdateEquipPal holding the writable equipment rules.
struct EquipmentCodeLines
{
	AsmSource::CodeLine first_breastplate;
	// The dc.b lines of SwordPalSwapIdx and ArmourPalSwapIdx.
	std::vector<AsmSource::CodeLine> sword_items;
	std::vector<AsmSource::CodeLine> armour_items;
};

bool IsEquipLine(const AsmSource::CodeLine& line, const std::string& mnemonic, const std::vector<std::string>& operands)
{
	return line.mnemonic == mnemonic && line.operands == operands;
}

// Throws, saying what is not as expected, unless the code has the stock shape. value parses an
// operand (without its '#'): -1 if it can't.
EquipmentCodeLines FindEquipmentCode(const std::vector<std::string>& defence_lines, const std::vector<std::string>& palette_lines,
	const std::function<int64_t(const std::string&)>& value)
{
	namespace L = RomLabels::Sprites;
	namespace G = RomLabels::Graphics;
	EquipmentCodeLines found;
	const auto immediate = [&](const AsmSource::CodeLine& line, const std::string& destination) -> int64_t
	{
		return line.operands.size() == 2 && AsmSource::IsImmediate(line) && line.operands[1] == destination ?
			value(line.operands[0].substr(1)) : -1;
	};
	const std::string armour = "(g_EquippedArmour).l";
	const auto d = AsmSource::FindRoutine(defence_lines, L::EQUIP_DEFENCE_ROUTINE);
	if (d.size() != 10 || !IsEquipLine(d[0], "clr.w", { "d0" }) || !IsEquipLine(d[1], "move.b", { armour, "d0" }) ||
		d[2].mnemonic != "subi.b" || immediate(d[2], "d0") < 0 ||
		d[3].mnemonic != "addq.b" || immediate(d[3], "d0") != 1 ||
		d[4].mnemonic != "cmpi.b" || immediate(d[4], "d0") != static_cast<int64_t>(SpriteData::ARMOUR_DEFENCE_COUNT) ||
		d[5].mnemonic != "bcs.s" || !IsEquipLine(d[6], "clr.b", { "d0" }) || !IsEquipLine(d[7], "add.b", { "d0", "d0" }) ||
		d[8].mnemonic != "move.w" || d[8].operands.size() != 2 || d[8].operands[0] != L::ARMOUR_DEFENCE + "(pc,d0.w)" ||
		!IsEquipLine(d[9], "rts", {}))
	{
		throw std::runtime_error(L::EQUIP_DEFENCE_ROUTINE + " (" + L::EQUIP_DEFENCE_FILE + ") isn't the code this library knows "
			"(the breastplate test, then move.w " + L::ARMOUR_DEFENCE + "(pc,d0.w))");
	}
	found.first_breastplate = d[2];
	// ArmourDefence: the armour damage constants, as dc.w, in order
	const auto table = AsmSource::FindRoutine(defence_lines, L::ARMOUR_DEFENCE);
	std::vector<std::string> names;
	for (const auto& line : table)
	{
		if (line.mnemonic != "dc.w")
		{
			break;
		}
		names.insert(names.end(), line.operands.cbegin(), line.operands.cend());
	}
	std::vector<std::string> expected;
	for (std::size_t i = 0; i < SpriteData::ARMOUR_DEFENCE_COUNT; ++i)
	{
		expected.push_back(DAMAGE_CONSTANTS[NUM_SWORD_BOOSTS + i].name);
	}
	if (names != expected)
	{
		throw std::runtime_error(L::ARMOUR_DEFENCE + " (" + L::EQUIP_DEFENCE_FILE + ") isn't dc.w " + expected.front() + " to " +
			expected.back() + ", the damage constants that hold the defences");
	}

	const auto p = AsmSource::FindRoutine(palette_lines, L::EQUIP_PAL_ROUTINE);
	const auto lea = [](const std::string& label, const std::string& reg) { return std::vector<std::string>{ label + "(pc)", reg }; };
	if (p.size() != 10 || !IsEquipLine(p[0], "lea", lea(L::EQUIP_ARMOUR_PAL_ITEMS, "a0")) ||
		p[1].mnemonic != "lea" || p[1].operands.size() != 2 || p[1].operands[1] != "a1" ||
		!IsEquipLine(p[2], "lea", lea(G::ARMOUR_PAL_SWAPS, "a2")) || !IsEquipLine(p[3], "move.b", { armour, "d0" }) ||
		!IsEquipLine(p[4], "bsr.s", { L::EQUIP_PAL_SCAN_ROUTINE }) || !IsEquipLine(p[5], "lea", lea(L::EQUIP_SWORD_PAL_ITEMS, "a0")) ||
		!IsEquipLine(p[6], "lea", lea(G::SWORD_PAL_SWAPS, "a2")) || !IsEquipLine(p[7], "move.b", { "(g_EquippedSword).l", "d0" }) ||
		!IsEquipLine(p[8], "bsr.s", { L::EQUIP_PAL_SCAN_ROUTINE }) || !IsEquipLine(p[9], "rts", {}))
	{
		throw std::runtime_error(L::EQUIP_PAL_ROUTINE + " (" + L::EQUIP_PAL_FILE + ") isn't the code this library knows "
			"(the armour's, then the sword's, list and palette)");
	}
	const auto s = AsmSource::FindRoutine(palette_lines, L::EQUIP_PAL_SCAN_ROUTINE);
	const auto addq = [&](const AsmSource::CodeLine& line, const std::string& mnemonic, int64_t n, const std::string& reg)
	{
		return line.mnemonic == mnemonic && immediate(line, reg) == n;
	};
	if (s.size() != 9 || !IsEquipLine(s[0], "clr.w", { "d1" }) || !IsEquipLine(s[1], "cmp.b", { "(a0)", "d0" }) ||
		s[2].mnemonic != "beq.s" || !addq(s[3], "addq.l", 1, "a0") || !addq(s[4], "addq.w", EQUIP_PAL_PAIR_BYTES, "d1") ||
		s[5].mnemonic != "bra.s" || !IsEquipLine(s[6], "move.w", { "(a2,d1.w)", "(a1)+" }) || s[7].mnemonic != "move.w" ||
		s[7].operands.size() != 2 || s[7].operands[1] != "(a1)+" || !IsEquipLine(s[8], "rts", {}))
	{
		throw std::runtime_error(L::EQUIP_PAL_SCAN_ROUTINE + " (" + L::EQUIP_PAL_FILE + ") isn't the code this library knows "
			"(the scan of the list, and the copy of a colour pair)");
	}
	const auto items = [&](const std::string& label)
	{
		std::vector<AsmSource::CodeLine> lines;
		std::size_t bytes = 0;
		for (const auto& line : AsmSource::FindRoutine(palette_lines, label))
		{
			if (line.mnemonic != "dc.b" || line.operands.empty())
			{
				break;
			}
			lines.push_back(line);
			bytes += line.operands.size();
		}
		if (bytes != SpriteData::EQUIP_PALETTE_ITEMS)
		{
			throw std::runtime_error(label + " (" + L::EQUIP_PAL_FILE + StrPrintf(") isn't %d bytes of dc.b",
				static_cast<int>(SpriteData::EQUIP_PALETTE_ITEMS)));
		}
		return lines;
	};
	found.sword_items = items(L::EQUIP_SWORD_PAL_ITEMS);
	found.armour_items = items(L::EQUIP_ARMOUR_PAL_ITEMS);
	return found;
}

// The name an ITM_* constant of the disassembly gives item (the first, by name), or the item in
// hex if none does.
std::string ItemOperand(const std::map<std::string, std::string>& defines, uint8_t item)
{
	const std::string prefix = "ITM_";
	for (const auto& define : defines)
	{
		if (define.first.compare(0, prefix.size(), prefix) == 0 && AsmFile::ParseValue(define.first, defines) == item)
		{
			return define.first;
		}
	}
	return StrPrintf("$%02X", item);
}

} // namespace

std::optional<SpriteData::EquipmentRules> SpriteData::GetEquipmentRules() const
{
	if (!m_equipment_rules)
	{
		return std::nullopt;
	}
	auto rules = *m_equipment_rules;
	for (std::size_t i = 0; i < rules.armour_defence.size(); ++i)
	{
		rules.armour_defence[i] = GetDamageConstant(DAMAGE_CONSTANTS[NUM_SWORD_BOOSTS + i].name);
	}
	return rules;
}

const std::string& SpriteData::GetEquipmentRulesError() const
{
	return m_equipment_rules_error;
}

std::optional<std::string> SpriteData::CheckEquipmentRules(const std::optional<EquipmentRules>& rules) const
{
	if (!rules)
	{
		if (m_equipment_rules_orig)
		{
			return "The equipment rules cannot be removed: the code always applies them.";
		}
		return std::nullopt;
	}
	if (!m_equipment_rules_orig)
	{
		return "The equipment code was not recognised (" + m_equipment_rules_error + "), so its rules cannot be set.";
	}
	return EquipmentValuesProblem(*rules, m_sword_palette_pairs, m_armour_palette_pairs);
}

bool SpriteData::SetEquipmentRules(const std::optional<EquipmentRules>& rules)
{
	if (CheckEquipmentRules(rules))
	{
		return false;
	}
	m_equipment_rules = rules;
	if (m_equipment_rules)
	{
		for (std::size_t i = 0; i < rules->armour_defence.size(); ++i)
		{
			SetDamageConstant(DAMAGE_CONSTANTS[NUM_SWORD_BOOSTS + i].name, rules->armour_defence[i]);
		}
		m_equipment_rules->armour_defence = {};
	}
	return true;
}

std::string SpriteData::GetEquipmentRulesYaml() const
{
	YAML::Emitter out;
	out << YAML::BeginMap;
	if (const auto rules = GetEquipmentRules())
	{
		const auto& r = *rules;
		out << YAML::Key << EQUIP_ARMOUR_DEFENCE_KEY << YAML::Value << YAML::BeginMap;
		out << YAML::Key << EQUIP_DEFAULT_KEY << YAML::Value << EquipHex(r.armour_defence[0]);
		out << YAML::Comment("damage taken x value / 256");
		out << YAML::Key << EQUIP_ITEMS_KEY << YAML::Value << YAML::Flow << YAML::BeginMap;
		for (std::size_t i = 1; i < r.armour_defence.size(); ++i)
		{
			out << YAML::Key << static_cast<int>(r.first_breastplate + i - 1) << YAML::Value << EquipHex(r.armour_defence[i]);
		}
		out << YAML::EndMap;
		out << YAML::Comment("by armour item, consecutive");
		out << YAML::EndMap;
		for (const auto& [key, items] : { std::make_pair(EQUIP_SWORD_PALETTE_ITEMS_KEY, r.sword_palette_items),
			std::make_pair(EQUIP_ARMOUR_PALETTE_ITEMS_KEY, r.armour_palette_items) })
		{
			out << YAML::Key << key << YAML::Value << YAML::Flow << YAML::BeginSeq;
			for (const auto item : items)
			{
				out << static_cast<int>(item);
			}
			out << YAML::EndSeq;
			out << YAML::Comment("the first entry holding the item selects that colour pair");
		}
	}
	out << YAML::EndMap;
	return std::string(out.c_str()) + "\n";
}

bool SpriteData::ApplyEquipmentRulesYaml(const std::string& yaml, std::string* error)
{
	const auto fail = [&](const std::string& reason)
	{
		if (error)
		{
			*error = reason;
		}
		Debug("Equipment rules not applied: " + reason);
		return false;
	};
	const auto number = [](const YAML::Node& node, const std::string& what, int max)
	{
		int value = 0;
		if (!node || !node.IsScalar() || !YAML::convert<int>::decode(node, value) || value < 0 || value > max)
		{
			throw std::runtime_error(what + StrPrintf(" must be a number between 0 and %d.", max));
		}
		return value;
	};
	const auto in = [](const char* section, const char* key) { return std::string(section) + '.' + key; };
	std::optional<EquipmentRules> rules;
	try
	{
		const YAML::Node root = YAML::Load(yaml);
		if (!root.IsNull() && !root.IsMap())
		{
			return fail("The equipment rules must be a map.");
		}
		if (root.size() > 0)
		{
			CheckPhysicsYamlKeys(root, "The equipment rules", { EQUIP_ARMOUR_DEFENCE_KEY, EQUIP_SWORD_PALETTE_ITEMS_KEY,
				EQUIP_ARMOUR_PALETTE_ITEMS_KEY });
			EquipmentRules r;
			const auto& defence = root[EQUIP_ARMOUR_DEFENCE_KEY];
			CheckPhysicsYamlKeys(defence, EQUIP_ARMOUR_DEFENCE_KEY, { EQUIP_DEFAULT_KEY, EQUIP_ITEMS_KEY });
			r.armour_defence[0] = static_cast<uint16_t>(number(defence[EQUIP_DEFAULT_KEY], in(EQUIP_ARMOUR_DEFENCE_KEY, EQUIP_DEFAULT_KEY), 0xFFFF));
			const auto& items = defence[EQUIP_ITEMS_KEY];
			const std::string items_name = in(EQUIP_ARMOUR_DEFENCE_KEY, EQUIP_ITEMS_KEY);
			if (!items.IsMap() || items.size() != ARMOUR_DEFENCE_COUNT - 1)
			{
				return fail(StrPrintf("%s must map %d items to their defences.", items_name.c_str(), static_cast<int>(ARMOUR_DEFENCE_COUNT - 1)));
			}
			std::map<int, uint16_t> by_item;
			for (const auto& entry : items)
			{
				const int item = number(entry.first, items_name + "'s items", static_cast<int>(ITEM_ID_COUNT - 1));
				if (!by_item.emplace(item, static_cast<uint16_t>(number(entry.second, items_name, 0xFFFF))).second)
				{
					return fail(items_name + StrPrintf(" has item %d twice.", item));
				}
			}
			if (by_item.crbegin()->first - by_item.cbegin()->first != static_cast<int>(ARMOUR_DEFENCE_COUNT) - 2)
			{
				return fail(items_name + " must be consecutive items: the code takes the breastplates as a range.");
			}
			r.first_breastplate = static_cast<uint8_t>(by_item.cbegin()->first);
			std::size_t i = 1;
			for (const auto& [item, value] : by_item)
			{
				r.armour_defence[i++] = value;
			}
			const auto list = [&](const char* key, std::array<uint8_t, EQUIP_PALETTE_ITEMS>& out_items)
			{
				const auto& node = root[key];
				if (!node.IsSequence() || node.size() != out_items.size())
				{
					throw std::runtime_error(StrPrintf("%s must list %d items.", key, static_cast<int>(out_items.size())));
				}
				for (std::size_t n = 0; n < out_items.size(); ++n)
				{
					out_items[n] = static_cast<uint8_t>(number(node[n], key, 0xFF));
				}
			};
			list(EQUIP_SWORD_PALETTE_ITEMS_KEY, r.sword_palette_items);
			list(EQUIP_ARMOUR_PALETTE_ITEMS_KEY, r.armour_palette_items);
			rules = r;
		}
	}
	catch (const std::exception& e)
	{
		return fail(e.what());
	}
	if (const auto reason = CheckEquipmentRules(rules))
	{
		return fail(*reason);
	}
	SetEquipmentRules(rules);
	return true;
}

bool SpriteData::RomLoadEquipmentRules(const Rom& rom)
{
	// Code that differs from the stock routines (a modified ROM) simply has no rules: nothing
	// here fails the load.
	m_equipment_rules.reset();
	m_equipment_rules_error.clear();
	try
	{
		const auto code = ReadRomEquipmentRules(rom);
		if (const auto problem = EquipmentValuesProblem(code.rules, code.sword_pairs, code.armour_pairs))
		{
			throw std::runtime_error("the code holds values these rules can't: " + *problem);
		}
		m_sword_palette_pairs = code.sword_pairs;
		m_armour_palette_pairs = code.armour_pairs;
		m_equipment_rules = code.rules;
	}
	catch (const std::exception& e)
	{
		m_equipment_rules.reset();
		m_equipment_rules_error = e.what();
	}
	m_equipment_rules_orig = m_equipment_rules;
	return true;
}

bool SpriteData::RomPrepareInjectEquipmentRules(const Rom& rom)
{
	namespace L = RomLabels::Sprites;
	if (!m_equipment_rules_orig || !m_equipment_rules)
	{
		return !m_equipment_rules;
	}
	if (CheckEquipmentRules(m_equipment_rules))
	{
		return false;
	}
	// Only into the code the rules were read from. The armour defences are written with the
	// damage constants (RomPrepareInjectSpriteData).
	try
	{
		ReadRomEquipmentRules(rom);
	}
	catch (const std::exception&)
	{
		return false;
	}
	const auto& r = *m_equipment_rules;
	m_pending_writes.push_back({ L::EQUIP_FIRST_BREASTPLATE, WordBytes(r.first_breastplate) });
	m_pending_writes.push_back({ L::EQUIP_SWORD_PAL_ITEMS_SECTION,
		std::make_shared<ByteVector>(r.sword_palette_items.cbegin(), r.sword_palette_items.cend()) });
	m_pending_writes.push_back({ L::EQUIP_ARMOUR_PAL_ITEMS_SECTION,
		std::make_shared<ByteVector>(r.armour_palette_items.cbegin(), r.armour_palette_items.cend()) });
	return true;
}

bool SpriteData::AsmLoadEquipmentRules()
{
	namespace L = RomLabels::Sprites;
	namespace G = RomLabels::Graphics;
	// A project whose code differs from the stock routines simply has no rules: nothing here
	// fails the load.
	m_equipment_rules.reset();
	m_equipment_rules_error.clear();
	try
	{
		// The operands are ITM_* constants (items.inc), and ArmourDefence names damage.inc's
		// constants, all among the disassembly's defines.
		const auto defines = AsmFile::LoadDefines(GetAsmFilename(), GetBasePath(), RomLabels::DEFINES_SECTION);
		const auto value = [&](const std::string& operand) { return AsmFile::ParseValue(Trim(operand), defines); };
		const auto read = [this](const std::string& file) { return AsmSource::ReadLines(GetBasePath() / file); };
		const auto code = FindEquipmentCode(read(L::EQUIP_DEFENCE_FILE), read(L::EQUIP_PAL_FILE), value);
		for (std::size_t i = 0; i < ARMOUR_DEFENCE_COUNT; ++i)
		{
			const std::string name = DAMAGE_CONSTANTS[NUM_SWORD_BOOSTS + i].name;
			if (defines.count(name) == 0 || value(name) < 0 || value(name) > 0xFFFF)
			{
				throw std::runtime_error(L::ARMOUR_DEFENCE + "'s " + name + " isn't a word that damage.inc defines");
			}
		}
		const auto byte = [&](const std::string& operand, const std::string& what)
		{
			const int64_t v = value(operand);
			if (v < 0 || v > 0xFF)
			{
				throw std::runtime_error(what + " (" + operand + ") isn't a number from 0 to 255");
			}
			return static_cast<uint8_t>(v);
		};
		EquipmentRules r;
		r.first_breastplate = byte(code.first_breastplate.operands[0].substr(1), L::EQUIP_DEFENCE_ROUTINE + "'s first breastplate");
		const auto items = [&](const std::vector<AsmSource::CodeLine>& lines, std::array<uint8_t, EQUIP_PALETTE_ITEMS>& out,
			const std::string& what)
		{
			std::size_t i = 0;
			for (const auto& line : lines)
			{
				for (const auto& operand : line.operands)
				{
					out[i++] = byte(operand, what);
				}
			}
		};
		items(code.sword_items, r.sword_palette_items, L::EQUIP_SWORD_PAL_ITEMS);
		items(code.armour_items, r.armour_palette_items, L::EQUIP_ARMOUR_PAL_ITEMS);
		// The colour pairs: the size of each palette's file
		const auto pairs = [&](const std::string& label)
		{
			AsmFile file(GetAsmFilename());
			AsmFile::IncludeFile inc;
			if (!file.Goto(label))
			{
				throw std::runtime_error(GetAsmFilename().filename().string() + " has no " + label + " label");
			}
			file >> inc;
			const auto size = std::filesystem::file_size(GetBasePath() / inc.path);
			if (size == 0 || size % EQUIP_PAL_PAIR_BYTES != 0)
			{
				throw std::runtime_error(label + " (" + inc.path.string() + ") isn't a whole number of colour pairs");
			}
			return static_cast<std::size_t>(size / EQUIP_PAL_PAIR_BYTES);
		};
		const std::size_t sword_pairs = pairs(G::SWORD_PAL_SWAPS);
		const std::size_t armour_pairs = pairs(G::ARMOUR_PAL_SWAPS);
		if (const auto problem = EquipmentValuesProblem(r, sword_pairs, armour_pairs))
		{
			throw std::runtime_error("the code holds values these rules can't: " + *problem);
		}
		m_sword_palette_pairs = sword_pairs;
		m_armour_palette_pairs = armour_pairs;
		m_equipment_rules = r;
	}
	catch (const std::exception& e)
	{
		m_equipment_rules.reset();
		m_equipment_rules_error = e.what();
	}
	m_equipment_rules_orig = m_equipment_rules;
	return true;
}

bool SpriteData::AsmSaveEquipmentRules(const std::filesystem::path& dir)
{
	namespace L = RomLabels::Sprites;
	if (!m_equipment_rules_orig || !m_equipment_rules)
	{
		return !m_equipment_rules;
	}
	if (CheckEquipmentRules(m_equipment_rules))
	{
		return false;
	}
	// Rewrites only the operands whose value changes, so unchanged code is left exactly as it
	// was. A rewritten line loses its comment, which may describe the old value. An item is
	// written as the ITM_* constant naming it, if there is one. The armour defences are written
	// with the damage constants (damage.inc).
	try
	{
		const auto defines = AsmFile::LoadDefines(GetAsmFilename(), GetBasePath(), RomLabels::DEFINES_SECTION);
		const auto value = [&](const std::string& operand) { return AsmFile::ParseValue(Trim(operand), defines); };
		const auto& r = *m_equipment_rules;
		const auto target_defence = dir / L::EQUIP_DEFENCE_FILE;
		const auto target_palette = dir / L::EQUIP_PAL_FILE;
		const bool defence_in_place = std::filesystem::exists(target_defence);
		const bool palette_in_place = std::filesystem::exists(target_palette);
		const auto source_defence = defence_in_place ? target_defence : GetBasePath() / L::EQUIP_DEFENCE_FILE;
		const auto source_palette = palette_in_place ? target_palette : GetBasePath() / L::EQUIP_PAL_FILE;
		if (!std::filesystem::exists(source_defence) || !std::filesystem::exists(source_palette))
		{
			// A project without the code (one loaded from a ROM) has nowhere to write rules,
			// which is only a problem if they changed.
			return m_equipment_rules == m_equipment_rules_orig;
		}
		auto defence_lines = AsmSource::ReadLines(source_defence);
		auto palette_lines = AsmSource::ReadLines(source_palette);
		const auto code = FindEquipmentCode(defence_lines, palette_lines, value);
		bool defence_changed = false;
		if (value(code.first_breastplate.operands[0].substr(1)) != r.first_breastplate)
		{
			AsmSource::ReplaceOperand(defence_lines, code.first_breastplate, '#' + ItemOperand(defines, r.first_breastplate));
			AsmSource::SetComment(defence_lines, code.first_breastplate.line, "");
			defence_changed = true;
		}
		bool palette_changed = false;
		const auto items = [&](const std::vector<AsmSource::CodeLine>& lines, const std::array<uint8_t, EQUIP_PALETTE_ITEMS>& values)
		{
			std::size_t i = 0;
			for (const auto& line : lines)
			{
				bool changed = false;
				std::string field;
				for (const auto& operand : line.operands)
				{
					changed = changed || value(operand) != values[i];
					field += (field.empty() ? "" : ",") + ItemOperand(defines, values[i]);
					++i;
				}
				if (changed)
				{
					AsmSource::ReplaceOperand(palette_lines, line, field, true);
					AsmSource::SetComment(palette_lines, line.line, "");
					palette_changed = true;
				}
			}
		};
		items(code.sword_items, r.sword_palette_items);
		items(code.armour_items, r.armour_palette_items);
		const auto write = [](const std::filesystem::path& target, const std::vector<std::string>& lines, bool changed, bool in_place)
		{
			if (!changed && in_place)
			{
				return true;
			}
			if (!CreateDirectoryTree(target))
			{
				return false;
			}
			std::ofstream ofs(target, std::ios::binary);
			for (const auto& line : lines)
			{
				ofs << line << '\n';
			}
			return ofs.good();
		};
		return write(target_defence, defence_lines, defence_changed, defence_in_place) &&
			write(target_palette, palette_lines, palette_changed, palette_in_place);
	}
	catch (const std::exception&)
	{
	}
	return false;
}

namespace {

// DispatchEnemyAI (enemyaidispatch.asm) as the stock code has it, right before EnemyTable, by
// offset from the routine: move.w Dialogue(a5),d0 / andi.w #$03FF,d0 / lea EnemyTable(pc),a0 /
// _findType: cmp.w (a0),d0 / beq.s _jump / addq.w #8,d1 / cmpi.w #$FFFF,(a0)+ / bne.s _findType /
// bsr.w j_j_OnTick / rts / _jump: lea EnemyAIHandlers(pc),a0 / nop / jmp (a0,d1.w). The handlers,
// a pair of bra.w per entry (d1 steps 8 an entry), follow the table's terminator.
constexpr uint32_t ENEMY_AI_DISPATCH_SIZE = 0x28;
constexpr std::array<std::pair<uint32_t, uint16_t>, 17> ENEMY_AI_DISPATCH = { {
	{ 0x00, 0x302D }, { 0x02, 0x003A }, { 0x04, 0x0240 }, { 0x06, 0x03FF }, { 0x08, 0x41FA }, { 0x0A, 0x001E },
	{ 0x0C, 0xB050 }, { 0x0E, 0x670E }, { 0x10, 0x5041 }, { 0x12, 0x0C58 }, { 0x14, 0xFFFF }, { 0x16, 0x66F4 },
	{ 0x18, 0x6100 }, { 0x1C, 0x4E75 }, { 0x1E, 0x41FA }, { 0x22, 0x4E71 }, { 0x24, 0x4EF0 } } };
constexpr uint32_t ENEMY_AI_HANDLERS_LEA = 0x20;  // lea EnemyAIHandlers(pc)'s displacement word
constexpr uint32_t ENEMY_AI_JMP_INDEX = 0x26;     // jmp (a0,d1.w)'s extension word
constexpr uint16_t EXT_INDEX_D1_W = 0x1000;
constexpr uint16_t ENEMY_AI_TABLE_END = 0xFFFF;
constexpr uint16_t OP_ENEMY_AI_BRA_W = 0x6000;
constexpr std::size_t ENEMY_AI_HANDLERS_PER_TYPE = 2; // the A and B routines
constexpr uint32_t ENEMY_AI_HANDLER_SIZE = 4;        // bra.w and its displacement
// An entry is compared with Dialogue & $3FF, whose bits 8 and 9 InitialiseSprites clears: the type
constexpr uint16_t ENEMY_AI_MAX_TYPE = 0xFF;
// More entries than this is not a table this library knows (the types are bytes, each once)
constexpr std::size_t ENEMY_AI_MAX_ENTRIES = 0x100;

const char* const ENEMY_AI_TYPES_KEY = "types";
const char* const ENEMY_AI_CONSTANT_PREFIX = "SPR_";

// The types in the ROM's table. Throws, saying which code is not as expected, if it is not the
// stock code.
std::vector<uint8_t> ReadRomEnemyAiTypes(const Rom& rom)
{
	namespace L = RomLabels::Sprites;
	if (!rom.address_exists(L::ENEMY_AI_TABLE) || !rom.section_exists(L::ENEMY_AI_TABLE_SECTION))
	{
		throw std::runtime_error("this library has no address for " + L::ENEMY_AI_TABLE);
	}
	const auto word = [&](uint32_t address) { return rom.read<uint16_t>(address); };
	const uint32_t table = rom.get_address(L::ENEMY_AI_TABLE);
	const uint32_t dispatch = table - ENEMY_AI_DISPATCH_SIZE;
	const auto unknown = [&](const std::string& what, uint32_t at)
	{
		return std::runtime_error(what + " (" + L::ENEMY_AI_FILE + ") at " + RomAddressText(at) + " isn't the code this library knows");
	};
	for (const auto& [offset, value] : ENEMY_AI_DISPATCH)
	{
		if (word(dispatch + offset) != value)
		{
			throw unknown(L::ENEMY_AI_DISPATCH_ROUTINE, dispatch);
		}
	}
	if (word(dispatch + ENEMY_AI_JMP_INDEX) != EXT_INDEX_D1_W)
	{
		throw unknown(L::ENEMY_AI_DISPATCH_ROUTINE, dispatch);
	}
	std::vector<uint8_t> types;
	uint32_t at = table;
	for (;; at += 2)
	{
		const uint16_t entry = word(at);
		if (entry == ENEMY_AI_TABLE_END)
		{
			break;
		}
		if (entry > ENEMY_AI_MAX_TYPE || types.size() >= ENEMY_AI_MAX_ENTRIES)
		{
			throw std::runtime_error(L::ENEMY_AI_TABLE + " at " + RomAddressText(table) + StrPrintf(" holds $%04X, which isn't an entity type", entry));
		}
		types.push_back(static_cast<uint8_t>(entry));
	}
	const uint32_t handlers = at + 2;
	if (dispatch + ENEMY_AI_HANDLERS_LEA + static_cast<int16_t>(word(dispatch + ENEMY_AI_HANDLERS_LEA)) != handlers)
	{
		throw unknown(L::ENEMY_AI_DISPATCH_ROUTINE + "'s " + L::ENEMY_AI_HANDLERS, dispatch);
	}
	for (std::size_t i = 0; i < types.size() * ENEMY_AI_HANDLERS_PER_TYPE; ++i)
	{
		if (word(static_cast<uint32_t>(handlers + i * ENEMY_AI_HANDLER_SIZE)) != OP_ENEMY_AI_BRA_W)
		{
			throw std::runtime_error(L::ENEMY_AI_HANDLERS + " at " + RomAddressText(handlers) +
				StrPrintf(" doesn't have a pair of bra.w for each of the %d types", static_cast<int>(types.size())));
		}
	}
	const auto section = rom.get_section(L::ENEMY_AI_TABLE_SECTION);
	if (section.begin != table || section.size() != (types.size() + 1) * sizeof(uint16_t))
	{
		throw std::runtime_error(L::ENEMY_AI_TABLE_SECTION + " isn't " + L::ENEMY_AI_TABLE + StrPrintf("'s %d entries and terminator",
			static_cast<int>(types.size())));
	}
	return types;
}

// The lines of enemyaidispatch.asm holding the types (each dc.w line's operands, in order), with
// the stock routines around them, or throws saying what isn't as expected.
struct EnemyAiCode
{
	std::vector<AsmSource::CodeLine> table; // The dc.w lines, the terminator's included
	std::vector<std::string> entries;       // Their operands, the terminator excluded
};

EnemyAiCode FindEnemyAiCode(const std::vector<std::string>& lines, const std::function<int64_t(const std::string&)>& value)
{
	namespace L = RomLabels::Sprites;
	using AsmSource::CodeLine;
	const auto unknown = [](const std::string& what) { return std::runtime_error(what + " (" + L::ENEMY_AI_FILE + ") isn't the code this library knows"); };
	const auto dispatch = AsmSource::FindRoutine(lines, L::ENEMY_AI_DISPATCH_ROUTINE);
	const std::vector<std::pair<const char*, std::vector<std::string>>> expected = {
		{ "move.w", { "Dialogue(a5)", "d0" } }, { "andi.w", { "#$03FF", "d0" } }, { "lea", { L::ENEMY_AI_TABLE + "(pc)", "a0" } },
		{ "cmp.w", { "(a0)", "d0" } }, { "beq.s", { "" } }, { "addq.w", { "#$08", "d1" } }, { "cmpi.w", { "#$FFFF", "(a0)+" } },
		{ "bne.s", { "" } }, { "bsr.w", { "" } }, { "rts", {} }, { "lea", { L::ENEMY_AI_HANDLERS + "(pc)", "a0" } }, { "nop", {} },
		{ "jmp", { "(a0,d1.w)" } } };
	if (dispatch.size() != expected.size())
	{
		throw unknown(L::ENEMY_AI_DISPATCH_ROUTINE);
	}
	for (std::size_t i = 0; i < expected.size(); ++i)
	{
		const auto& [mnemonic, operands] = expected[i];
		bool same = dispatch[i].mnemonic == mnemonic && dispatch[i].operands.size() == operands.size();
		for (std::size_t j = 0; same && j < operands.size(); ++j)
		{
			// An empty operand is a branch target, whatever its label; an immediate, whatever
			// it is written as
			const std::string& got = dispatch[i].operands[j];
			const std::string& want = operands[j];
			if (!want.empty() && want.front() == '#')
			{
				same = !got.empty() && got.front() == '#' && value(got.substr(1)) == value(want.substr(1));
			}
			else
			{
				same = want.empty() || got == want;
			}
		}
		if (!same)
		{
			throw unknown(L::ENEMY_AI_DISPATCH_ROUTINE);
		}
	}
	// The table's lines: from its label to the next, the first on the label's own line
	// ("EnemyTable: dc.w SPR_ORC1", which FindRoutine would skip), parsed as if the label were
	// blank so that operand positions hold for the line as it is
	std::vector<CodeLine> table_lines;
	bool found = false;
	for (std::size_t i = 0; i < lines.size(); ++i)
	{
		std::string text = lines[i];
		const std::size_t colon = text.find(':');
		const bool is_label = !text.empty() && !std::isspace(static_cast<unsigned char>(text.front())) && text.front() != ';' &&
			colon != std::string::npos && colon > 0 && text.find_first_of(" \t;") > colon;
		if (is_label)
		{
			if (found)
			{
				break;
			}
			if (text.substr(0, colon) != L::ENEMY_AI_TABLE)
			{
				continue;
			}
			found = true;
			text = std::string(colon + 1, ' ') + text.substr(colon + 1);
		}
		if (!found)
		{
			continue;
		}
		if (auto line = AsmSource::ParseCodeLine(text, i))
		{
			if (line->mnemonic == "modend")
			{
				break;
			}
			table_lines.push_back(*line);
		}
	}
	EnemyAiCode code;
	bool ended = false;
	for (const auto& line : table_lines)
	{
		if (ended || line.mnemonic != "dc.w" || line.operands.empty())
		{
			throw unknown(L::ENEMY_AI_TABLE);
		}
		code.table.push_back(line);
		for (const auto& operand : line.operands)
		{
			if (ended)
			{
				throw unknown(L::ENEMY_AI_TABLE);
			}
			if (value(operand) == ENEMY_AI_TABLE_END)
			{
				ended = true;
			}
			else
			{
				code.entries.push_back(operand);
			}
		}
	}
	if (!ended)
	{
		throw unknown(L::ENEMY_AI_TABLE);
	}
	const auto handlers = AsmSource::FindRoutine(lines, L::ENEMY_AI_HANDLERS);
	if (handlers.size() < code.entries.size() * ENEMY_AI_HANDLERS_PER_TYPE ||
		std::any_of(handlers.cbegin(), handlers.cbegin() + static_cast<std::ptrdiff_t>(code.entries.size() * ENEMY_AI_HANDLERS_PER_TYPE),
			[](const CodeLine& line) { return line.mnemonic != "bra.w" || line.operands.size() != 1; }))
	{
		throw std::runtime_error(L::ENEMY_AI_HANDLERS + StrPrintf(" doesn't have a pair of bra.w for each of the %d types",
			static_cast<int>(code.entries.size())));
	}
	return code;
}

// The SPR_* constant naming entity type id, if the disassembly has one
std::string EnemyAiTypeOperand(const std::map<std::string, std::string>& defines, uint8_t id)
{
	const std::string prefix = ENEMY_AI_CONSTANT_PREFIX;
	for (const auto& define : defines)
	{
		if (define.first.compare(0, prefix.size(), prefix) == 0)
		{
			try
			{
				if (AsmFile::ParseValue(define.first, defines) == id)
				{
					return define.first;
				}
			}
			catch (const std::exception&)
			{
			}
		}
	}
	return StrPrintf("$%02X", id);
}

} // namespace

const std::optional<std::vector<uint8_t>>& SpriteData::GetEnemyAiTypes() const
{
	return m_enemy_ai_types;
}

const std::string& SpriteData::GetEnemyAiTypesError() const
{
	return m_enemy_ai_types_error;
}

std::optional<std::string> SpriteData::CheckEnemyAiTypes(const std::optional<std::vector<uint8_t>>& types) const
{
	if (!types)
	{
		if (m_enemy_ai_types_orig)
		{
			return std::string("The enemy AI types cannot be removed: the code always searches them.");
		}
		return std::nullopt;
	}
	if (!m_enemy_ai_types_orig)
	{
		return "The enemy AI code was not recognised (" + m_enemy_ai_types_error + "), so its types cannot be set.";
	}
	if (types->size() != m_enemy_ai_types_orig->size())
	{
		return StrPrintf("There must be %d enemy AI types: each pairs with a pair of routines in the code.",
			static_cast<int>(m_enemy_ai_types_orig->size()));
	}
	std::set<uint8_t> seen;
	for (const auto type : *types)
	{
		if (!seen.insert(type).second)
		{
			return StrPrintf("Entity type %d has enemy AI twice: the code would never reach the second.", type);
		}
	}
	return std::nullopt;
}

bool SpriteData::SetEnemyAiTypes(const std::optional<std::vector<uint8_t>>& types)
{
	if (CheckEnemyAiTypes(types))
	{
		return false;
	}
	m_enemy_ai_types = types;
	return true;
}

std::string SpriteData::GetEnemyAiTypesYaml() const
{
	YAML::Emitter out;
	out << YAML::BeginMap;
	if (m_enemy_ai_types)
	{
		out << YAML::Key << ENEMY_AI_TYPES_KEY << YAML::Value << YAML::BeginSeq;
		for (const auto type : *m_enemy_ai_types)
		{
			out << static_cast<int>(type) << YAML::Comment(wstr_to_utf8(GetEntityDisplayName(type)));
		}
		out << YAML::EndSeq;
		if (m_enemy_ai_routines)
		{
			out << YAML::Key << EnemyAiRoutinesKey() << YAML::Value << YAML::Flow << *m_enemy_ai_routines;
		}
	}
	out << YAML::EndMap;
	return std::string(out.c_str()) + "\n";
}

bool SpriteData::ApplyEnemyAiTypesYaml(const std::string& yaml, std::string* error)
{
	const auto fail = [&](const std::string& reason)
	{
		if (error)
		{
			*error = reason;
		}
		Debug("Enemy AI types not applied: " + reason);
		return false;
	};
	std::optional<std::vector<uint8_t>> types;
	std::optional<std::vector<std::string>> routines;
	try
	{
		const YAML::Node root = YAML::Load(yaml);
		if (!root.IsNull() && !root.IsMap())
		{
			return fail("The enemy AI types must be a map.");
		}
		if (root.size() > 0)
		{
			// The routines too, where the project has them
			if (m_enemy_ai_routines_orig)
			{
				CheckPhysicsYamlKeys(root, "The enemy AI types", { ENEMY_AI_TYPES_KEY, EnemyAiRoutinesKey() });
				const auto& names = root[EnemyAiRoutinesKey()];
				if (!names.IsSequence())
				{
					return fail(std::string(EnemyAiRoutinesKey()) + " must be a list of routine names.");
				}
				routines = names.as<std::vector<std::string>>();
			}
			else
			{
				CheckPhysicsYamlKeys(root, "The enemy AI types", { ENEMY_AI_TYPES_KEY });
			}
			const auto& list = root[ENEMY_AI_TYPES_KEY];
			if (!list.IsSequence())
			{
				return fail(std::string(ENEMY_AI_TYPES_KEY) + " must be a list of entity types.");
			}
			std::vector<uint8_t> t;
			for (const auto& node : list)
			{
				int value = 0;
				if (!node.IsScalar() || !YAML::convert<int>::decode(node, value) || !InRange(value, 0, ENEMY_AI_MAX_TYPE))
				{
					return fail(std::string(ENEMY_AI_TYPES_KEY) + StrPrintf(" must hold entity types, 0 to %d.", ENEMY_AI_MAX_TYPE));
				}
				t.push_back(static_cast<uint8_t>(value));
			}
			types = t;
		}
	}
	catch (const std::exception& e)
	{
		return fail(e.what());
	}
	if (const auto reason = CheckEnemyAiTypes(types))
	{
		return fail(*reason);
	}
	if (const auto reason = CheckEnemyAiRoutines(routines))
	{
		return fail(*reason);
	}
	m_enemy_ai_types = types;
	m_enemy_ai_routines = routines;
	return true;
}

bool SpriteData::RomLoadEnemyAiTypes(const Rom& rom)
{
	// Code that differs from the stock routine (a modified ROM) simply has no types: nothing here
	// fails the load.
	m_enemy_ai_types.reset();
	m_enemy_ai_types_error.clear();
	try
	{
		// A table holding a type twice is one these types can't hold
		m_enemy_ai_types = ReadRomEnemyAiTypes(rom);
		m_enemy_ai_types_orig = m_enemy_ai_types;
		if (const auto reason = CheckEnemyAiTypes(m_enemy_ai_types))
		{
			throw std::runtime_error(*reason);
		}
	}
	catch (const std::exception& e)
	{
		m_enemy_ai_types.reset();
		m_enemy_ai_types_error = e.what();
	}
	m_enemy_ai_types_orig = m_enemy_ai_types;
	return true;
}

bool SpriteData::RomPrepareInjectEnemyAiTypes(const Rom& rom)
{
	namespace L = RomLabels::Sprites;
	if (!m_enemy_ai_types_orig || !m_enemy_ai_types)
	{
		return !m_enemy_ai_types;
	}
	if (CheckEnemyAiTypes(m_enemy_ai_types))
	{
		return false;
	}
	// Only into the code the types were read from
	try
	{
		if (ReadRomEnemyAiTypes(rom).size() != m_enemy_ai_types->size())
		{
			return false;
		}
	}
	catch (const std::exception&)
	{
		return false;
	}
	auto bytes = std::make_shared<ByteVector>();
	for (const auto type : *m_enemy_ai_types)
	{
		bytes->push_back(0);
		bytes->push_back(type);
	}
	bytes->push_back(ENEMY_AI_TABLE_END >> 8);
	bytes->push_back(ENEMY_AI_TABLE_END & 0xFF);
	m_pending_writes.push_back({ L::ENEMY_AI_TABLE_SECTION, bytes });
	return true;
}

bool SpriteData::AsmLoadEnemyAiTypes()
{
	namespace L = RomLabels::Sprites;
	// A project whose code differs from the stock routine simply has no types: nothing here fails
	// the load.
	m_enemy_ai_types.reset();
	m_enemy_ai_types_error.clear();
	try
	{
		// The entries are SPR_* constants (entities.inc), among the disassembly's defines
		const auto defines = AsmFile::LoadDefines(GetAsmFilename(), GetBasePath(), RomLabels::DEFINES_SECTION);
		const auto value = [&](const std::string& operand) { return AsmFile::ParseValue(Trim(operand), defines); };
		const auto code = FindEnemyAiCode(AsmSource::ReadLines(GetBasePath() / L::ENEMY_AI_FILE), value);
		std::vector<uint8_t> types;
		for (const auto& entry : code.entries)
		{
			const int64_t v = value(entry);
			if (v < 0 || v > ENEMY_AI_MAX_TYPE || types.size() >= ENEMY_AI_MAX_ENTRIES)
			{
				throw std::runtime_error(L::ENEMY_AI_TABLE + "'s " + entry + " isn't an entity type");
			}
			types.push_back(static_cast<uint8_t>(v));
		}
		// A table holding a type twice is one these types can't hold
		m_enemy_ai_types = types;
		m_enemy_ai_types_orig = m_enemy_ai_types;
		if (const auto reason = CheckEnemyAiTypes(m_enemy_ai_types))
		{
			throw std::runtime_error(*reason);
		}
	}
	catch (const std::exception& e)
	{
		m_enemy_ai_types.reset();
		m_enemy_ai_types_error = e.what();
	}
	m_enemy_ai_types_orig = m_enemy_ai_types;
	return true;
}

bool SpriteData::AsmSaveEnemyAiTypes(const std::filesystem::path& dir)
{
	namespace L = RomLabels::Sprites;
	if (!m_enemy_ai_types_orig || !m_enemy_ai_types)
	{
		return !m_enemy_ai_types;
	}
	if (CheckEnemyAiTypes(m_enemy_ai_types))
	{
		return false;
	}
	// Rewrites only the lines whose entries change, so an unchanged table is left exactly as it
	// was. A rewritten line loses its comment, which may name the old type. A type is written as
	// the SPR_* constant naming it, if there is one.
	try
	{
		const auto target = dir / L::ENEMY_AI_FILE;
		const bool in_place = std::filesystem::exists(target);
		const auto source = in_place ? target : GetBasePath() / L::ENEMY_AI_FILE;
		if (!std::filesystem::exists(source))
		{
			// A project without the code (one loaded from a ROM) has nowhere to write the types,
			// which is only a problem if they changed.
			return m_enemy_ai_types == m_enemy_ai_types_orig;
		}
		const auto defines = AsmFile::LoadDefines(GetAsmFilename(), GetBasePath(), RomLabels::DEFINES_SECTION);
		const auto value = [&](const std::string& operand) { return AsmFile::ParseValue(Trim(operand), defines); };
		auto lines = AsmSource::ReadLines(source);
		const auto code = FindEnemyAiCode(lines, value);
		if (code.entries.size() != m_enemy_ai_types->size())
		{
			return false;
		}
		bool changed = false;
		std::size_t i = 0;
		for (const auto& line : code.table)
		{
			bool line_changed = false;
			std::string field;
			for (const auto& operand : line.operands)
			{
				if (i < m_enemy_ai_types->size())
				{
					const uint8_t type = (*m_enemy_ai_types)[i++];
					line_changed = line_changed || value(operand) != type;
					field += (field.empty() ? "" : ",") + EnemyAiTypeOperand(defines, type);
				}
				else
				{
					field += (field.empty() ? "" : ",") + operand;
				}
			}
			if (line_changed)
			{
				AsmSource::ReplaceOperand(lines, line, field, true);
				AsmSource::SetComment(lines, line.line, "");
				changed = true;
			}
		}
		if (!changed && in_place)
		{
			return true;
		}
		if (!CreateDirectoryTree(target))
		{
			return false;
		}
		std::ofstream ofs(target, std::ios::binary);
		for (const auto& line : lines)
		{
			ofs << line << '\n';
		}
		return ofs.good();
	}
	catch (const std::exception&)
	{
	}
	return false;
}

namespace {

// EB_ActivateSwitch, whole (spritebehaviours.asm), as every release has it but for the calls'
// displacements
const CodeShape::Shape& SwitchSoundShape()
{
	namespace L = RomLabels::Sprites;
	static const CodeShape::Shape shape{ "EB_ActivateSwitch", L::BEHAVIOUR_CODE_FILE, L::SWITCH_SOUND_CODE, {
		{ "6100 ????",      "bsr.w", { "EB_TurnSW" } },
		{ "6100 ????",      "bsr.w", { "RefreshSpriteFacing" } },
		{ "4e40",           "trap",  { "#$00" } },
		{ "{sound:w}",      "dc.w",  { "{sound}" } },
		{ "6000 ????",      "bra.w", { "ProcessNextCmd" } },
	}, { { "sound", "SND_" } } };
	return shape;
}

} // namespace

const std::optional<SpriteData::BehaviourCodeRules>& SpriteData::GetBehaviourCodeRules() const
{
	return m_behaviour_code_rules;
}

const std::string& SpriteData::GetBehaviourCodeRulesError() const
{
	return m_behaviour_code_rules_error;
}

std::string SpriteData::GetBehaviourCodeRulesYaml() const
{
	YAML::Emitter out;
	out << YAML::BeginMap;
	if (m_behaviour_code_rules)
	{
		out << YAML::Key << "switch_sound" << YAML::Value << StrPrintf("0x%02X", m_behaviour_code_rules->switch_sound);
		out << YAML::Comment("EB_ActivateSwitch plays this (trap #0)");
	}
	out << YAML::EndMap;
	return std::string(out.c_str()) + "\n";
}

void SpriteData::RomLoadBehaviourCodeRules(const Rom& rom)
{
	// Code that differs from the stock routine (a modified ROM) simply has no rules
	m_behaviour_code_rules.reset();
	m_behaviour_code_rules_error.clear();
	try
	{
		const auto values = CodeShape::ReadRom(rom, SwitchSoundShape());
		m_behaviour_code_rules = BehaviourCodeRules{ static_cast<uint16_t>(values.at("sound")) };
	}
	catch (const std::exception& e)
	{
		m_behaviour_code_rules.reset();
		m_behaviour_code_rules_error = e.what();
	}
}

void SpriteData::AsmLoadBehaviourCodeRules()
{
	m_behaviour_code_rules.reset();
	m_behaviour_code_rules_error.clear();
	try
	{
		// The sound is an SND_* constant, among the disassembly's defines
		const auto defines = AsmFile::LoadDefines(GetAsmFilename(), GetBasePath(), RomLabels::DEFINES_SECTION);
		const auto& shape = SwitchSoundShape();
		const auto values = CodeShape::ReadAsm(AsmSource::ReadLines(GetBasePath() / shape.file), shape, defines);
		if (values.at("sound") > 0xFFFF)
		{
			throw std::runtime_error("EB_ActivateSwitch's sound isn't a word");
		}
		m_behaviour_code_rules = BehaviourCodeRules{ static_cast<uint16_t>(values.at("sound")) };
	}
	catch (const std::exception& e)
	{
		m_behaviour_code_rules.reset();
		m_behaviour_code_rules_error = e.what();
	}
}

namespace {

namespace IP = InputPlayback;

// The input playback's code, as every release has it but for the calls' and branches'
// displacements. "call" is the ROM's operand of a call to PlaybackInput (its jsr's address, or its
// bsr.w's displacement), checked to reach it (InputPlaybackCallReaches); the disassembly names it.
const CodeShape::Shape& PlaybackInputShape()
{
	namespace L = RomLabels::Sprites;
	// table: lea InputPlayback(pc)'s displacement, checked to reach the table
	static const CodeShape::Shape shape{ "PlaybackInput", L::PLAYBACK_INPUT_CODE_FILE, L::PLAYBACK_INPUT_CODE, {
		{ "4880",              "ext.w",  { "d0" } },
		{ "41fa {table:w}",    "lea",    { "InputPlayback(pc)", "a0" } },
		{ "5340",              "subq.w", { "#1", "d0" } },
		{ "6b0a",              "bmi.s",  { "_loadPair" } },
		{ "0c18 0080",         "cmpi.b", { "#$80", "(a0)+" } },
		{ "66fa",              "bne.s",  { "_skipSeq" } },
		{ "51c8 fff8",         "dbf",    { "d0", "_skipSeq" } },
		{ "13d8 00ff 12de",    "move.b", { "(a0)+", "(g_ControllerPlayback).l" } },
		{ "13d8 00ff 12df",    "move.b", { "(a0)+", "(g_ControllerPlaybackTimer).l" } },
		{ "23c8 00ff 1870",    "move.l", { "a0", "(g_InputPlaybackAddr).l" } },
		{ "4e75",              "rts",    {} },
	}, {} };
	return shape;
}

const CodeShape::Shape& ProcessControlScriptShape()
{
	namespace L = RomLabels::Sprites;
	static const CodeShape::Shape shape{ "ProcessControlScript", L::PLAYBACK_CONTROL_CODE_FILE, L::PLAYBACK_CONTROL_CODE, {
		{ "3039 00ff 12de",           "move.w",  { "(g_ControllerPlayback).l", "d0" } },
		{ "6736",                     "beq.s",   { "_liveInput" } },
		{ "13f9 00ff 12de 00ff 0f8e", "move.b",  { "(g_ControllerPlayback).l", "(g_Controller1State).l" } },
		{ "0c00 00fe",                "cmpi.b",  { "#$FE", "d0" } },
		{ "671e",                     "beq.s",   { "_keepInput" } },
		{ "5300",                     "subq.b",  { "#1", "d0" } },
		{ "6614",                     "bne.s",   { "_setPlayback" } },
		{ "2079 00ff 1870",           "movea.l", { "(g_InputPlaybackAddr).l", "a0" } },
		{ "1018",                     "move.b",  { "(a0)+", "d0" } },
		{ "6b12",                     "bmi.s",   { "_scriptEnd" } },
		{ "e148",                     "lsl.w",   { "#8", "d0" } },
		{ "1018",                     "move.b",  { "(a0)+", "d0" } },
		{ "23c8 00ff 1870",           "move.l",  { "a0", "(g_InputPlaybackAddr).l" } },
		{ "33c0 00ff 12de",           "move.w",  { "d0", "(g_ControllerPlayback).l" } },
		{ "4e75",                     "rts",     {} },
		{ "4279 00ff 12de",           "clr.w",   { "(g_ControllerPlayback).l" } },
		{ "4a39 00ff 1145",           "tst.b",   { "(g_PlayerAnimation).l" } },
		{ "6618",                     "bne.s",   { "_animLock" } },
		{ "6100 ????",                "bsr.w",   { "UpdateControllerInputs" } },
		{ "0839 0002 00ff 1146",      "btst",    { "#STATUS_PARALYSIS", "(g_PlayerStatus).l" } },
		{ "6708",                     "beq.s",   { "_ctrlDone" } },
		{ "0239 0080 00ff 0f8e",      "andi.b",  { "#CTRLBF_START", "(g_Controller1State).l" } },
		{ "4e75",                     "rts",     {} },
		{ "4239 00ff 0f8e",           "clr.b",   { "(g_Controller1State).l" } },
		{ "4e75",                     "rts",     {} },
	}, {} };
	return shape;
}

// The doors' sequences (ne, se, sw, nw), and their lock tests: NE, SE and SW test the lock
// (cmpi.w #$FE,(g_ControllerPlayback).l), NW doesn't (its move.b follows the Sleep)
const CodeShape::Shape& DoorNEShape()
{
	namespace L = RomLabels::Sprites;
	static const CodeShape::Shape shape{ "HandleFloorDoorNE", L::PLAYBACK_FLOOR_CODE_FILE, L::PLAYBACK_DOOR_NE_CODE, {
		{ "0c39 0007 00ff 5403", "cmpi.b", { "#$07", "(Player_SubY).l" } },
		{ "6400 ????",           "bcc.w",  { "_floorDone" } },
		{ "6100 ????",           "bsr.w",  { "CheckForDoorNE" } },
		{ "64??",                "bcc.s",  { "_doorNEGo" } },
		{ "303c 0006",           "move.w", { "#6", "d0" } },
		{ "6100 ????",           "bsr.w",  { "Sleep" } },
		{ "0c79 00fe 00ff 12de", "cmpi.w", { "#$FE", "(g_ControllerPlayback).l" } },
		{ "6700 ????",           "beq.w",  { "_doorEnter" } },
		{ "103c {ne:b}",         "move.b", { "#{ne}", "d0" } },
		{ "4eb9 {call:l}",       "jsr",    { "(j_PlaybackInput).l" } },
		{ "6000 ????",           "bra.w",  { "_doorEnter" } },
	}, {} };
	return shape;
}

const CodeShape::Shape& DoorSEShape()
{
	namespace L = RomLabels::Sprites;
	static const CodeShape::Shape shape{ "HandleFloorDoorSE", L::PLAYBACK_FLOOR_CODE_FILE, L::PLAYBACK_DOOR_SE_CODE, {
		{ "0c39 0009 00ff 5402",      "cmpi.b", { "#$09", "(Player_SubX).l" } },
		{ "6300 ????",                "bls.w",  { "_doorSEDone" } },
		{ "1039 00ff 5404",           "move.b", { "(Player_RotationAndSize).l", "d0" } },
		{ "0200 00c0",                "andi.b", { "#$C0", "d0" } },
		{ "0c00 0040",                "cmpi.b", { "#$40", "d0" } },
		{ "6600 ????",                "bne.w",  { "_doorSEDone" } },
		{ "33f9 00ff 5422 00ff 1208", "move.w", { "(Player_GroundHeight).l", "(g_PrevGroundHeight).l" } },
		{ "0c79 00fe 00ff 12de",      "cmpi.w", { "#$FE", "(g_ControllerPlayback).l" } },
		{ "67??",                     "beq.s",  { "_doorSEDone" } },
		{ "103c {se:b}",              "move.b", { "#{se}", "d0" } },
		{ "4eb9 {call:l}",            "jsr",    { "(j_PlaybackInput).l" } },
		{ "08f9 0007 00ff 1146",      "bset",   { "#STATUS_FLIP_DIR", "(g_PlayerStatus).l" } },
		{ "4e75",                     "rts",    {} },
	}, {} };
	return shape;
}

const CodeShape::Shape& DoorSWShape()
{
	namespace L = RomLabels::Sprites;
	static const CodeShape::Shape shape{ "HandleFloorDoorSW", L::PLAYBACK_FLOOR_CODE_FILE, L::PLAYBACK_DOOR_SW_CODE, {
		{ "0c39 0009 00ff 5403",      "cmpi.b", { "#$09", "(Player_SubY).l" } },
		{ "6300 ????",                "bls.w",  { "_doorSWDone" } },
		{ "1039 00ff 5404",           "move.b", { "(Player_RotationAndSize).l", "d0" } },
		{ "0200 00c0",                "andi.b", { "#$C0", "d0" } },
		{ "0c00 0080",                "cmpi.b", { "#$80", "d0" } },
		{ "6600 ????",                "bne.w",  { "_doorSWDone" } },
		{ "0c79 00fe 00ff 12de",      "cmpi.w", { "#$FE", "(g_ControllerPlayback).l" } },
		{ "67??",                     "beq.s",  { "_doorSWGo" } },
		{ "103c {sw:b}",              "move.b", { "#{sw}", "d0" } },
		{ "4eb9 {call:l}",            "jsr",    { "(j_PlaybackInput).l" } },
		{ "33f9 00ff 5422 00ff 1208", "move.w", { "(Player_GroundHeight).l", "(g_PrevGroundHeight).l" } },
		{ "08f9 0007 00ff 1146",      "bset",   { "#STATUS_FLIP_DIR", "(g_PlayerStatus).l" } },
		{ "4e75",                     "rts",    {} },
	}, {} };
	return shape;
}

const CodeShape::Shape& DoorNWShape()
{
	namespace L = RomLabels::Sprites;
	static const CodeShape::Shape shape{ "HandleFloorDoorNW", L::PLAYBACK_FLOOR_CODE_FILE, L::PLAYBACK_DOOR_NW_CODE, {
		{ "0c39 0007 00ff 5402", "cmpi.b", { "#$07", "(Player_SubX).l" } },
		{ "64??",                "bcc.s",  { "_doorDone" } },
		{ "6100 ????",           "bsr.w",  { "CheckForDoorNW" } },
		{ "64??",                "bcc.s",  { "_doorNWGo" } },
		{ "303c 0006",           "move.w", { "#6", "d0" } },
		{ "6100 ????",           "bsr.w",  { "Sleep" } },
		{ "103c {nw:b}",         "move.b", { "#{nw}", "d0" } },
		{ "4eb9 {call:l}",       "jsr",    { "(j_PlaybackInput).l" } },
	}, {} };
	return shape;
}

// HandleFloorDoor's start: under the lock, _chkCameFromDoor; otherwise the warp only when the timer
// byte is timer (cmpi.b #CTRLBF_DOWN: the disassembly names the 2 a button)
const CodeShape::Shape& FloorDoorShape()
{
	namespace L = RomLabels::Sprites;
	static const CodeShape::Shape shape{ "HandleFloorDoor", L::PLAYBACK_FLOOR_CODE_FILE, L::PLAYBACK_FLOOR_DOOR_CODE, {
		{ "0c79 00fe 00ff 12de",  "cmpi.w", { "#$FE", "(g_ControllerPlayback).l" } },
		{ "67??",                 "beq.s",  { "_chkCameFromDoor" } },
		{ "0c39 {timer:b} 00ff 12df", "cmpi.b", { "#{timer}", "(g_ControllerPlaybackTimer).l" } },
		{ "6600 ????",            "bne.w",  { "_doorDone" } },
		{ "60??",                 "bra.s",  { "_warpIfNewFloor" } },
	}, {} };
	return shape;
}

// HandleIceNE..NW (way NE, SE, SW or NW), from the tst.w: only while no playback runs. The boots
// test before it is the physics rules' (floors.ice: CombatCode's IceBootsShape), a region of its own.
CodeShape::Shape IceShape(const std::string& way, const std::string& address)
{
	return CodeShape::Shape{ "HandleIce" + way, RomLabels::Sprites::PLAYBACK_FLOOR_CODE_FILE, address, {
		{ "4a79 00ff 12de",      "tst.w",  { "(g_ControllerPlayback).l" } },
		{ "66??",                "bne.s",  { "_ice" + way + "Done" } },
		{ "103c {ice:b}",        "move.b", { "#{ice}", "d0" } },
		{ "4eb9 {call:l}",       "jsr",    { "(j_PlaybackInput).l" } },
		{ "4e75",                "rts",    {} },
	}, {} };
}

const std::array<CodeShape::Shape, 4>& IceShapes()
{
	namespace L = RomLabels::Sprites;
	static const std::array<CodeShape::Shape, 4> shapes = { IceShape("NE", L::PLAYBACK_ICE_NE_CODE), IceShape("SE", L::PLAYBACK_ICE_SE_CODE),
		IceShape("SW", L::PLAYBACK_ICE_SW_CODE), IceShape("NW", L::PLAYBACK_ICE_NW_CODE) };
	return shapes;
}

// _dmgFromFacing and _dmgRecoil (combat.asm): the recoil's sequence is DamageRecoilCmd's byte for
// the facing. They follow ParalysisClearChance's dc.w table, a global label, so that is the routine
// the disassembly holds them under. The move.b's displacement is part of the shape: it must reach
// DamageRecoilCmd (RECOIL_TABLE_OFFSET from the code's start).
const CodeShape::Shape& RecoilShape()
{
	namespace L = RomLabels::Sprites;
	static const CodeShape::Shape shape{ "ParalysisClearChance", L::PLAYBACK_COMBAT_CODE_FILE, L::PLAYBACK_RECOIL_CODE, {
		{ "1239 00ff 5404", "move.b", { "(Player_RotationAndSize).l", "d1" } },
		{ "ec09",           "lsr.b",  { "#6", "d1" } },
		{ "4881",           "ext.w",  { "d1" } },
		{ "103b 102a",      "move.b", { "DamageRecoilCmd(pc,d1.w)", "d0" } },
		{ "6100 {call:w}",  "bsr.w",  { "PlaybackInput" } },
	}, {} };
	return shape;
}
// Where the move.b's d8(pc,d1.w) reaches: its extension word (12 bytes in) + $2A
constexpr uint32_t RECOIL_TABLE_OFFSET = 12 + 0x2A;

const CodeShape::Shape& DeathShape()
{
	namespace L = RomLabels::Sprites;
	static const CodeShape::Shape shape{ "PlayerDeath", L::PLAYBACK_COMBAT_CODE_FILE, L::PLAYBACK_DEATH_CODE, {
		{ "4239 00ff 1142",      "clr.b",  { "(g_PlayerHurtTimer).l" } },
		{ "4239 00ff 1143",      "clr.b",  { "(g_PlayerPendingHit).l" } },
		{ "13fc 0001 00ff 1145", "move.b", { "#$01", "(g_PlayerAnimation).l" } },
		{ "103c {death:b}",      "move.b", { "#{death}", "d0" } },
		{ "6100 {call:w}",       "bsr.w",  { "PlaybackInput" } },
		{ "4e40",                "trap",   { "#$00" } },
		{ "????",                "dc.w",   { "*" } },
		{ "4239 00ff 1146",      "clr.b",  { "(g_PlayerStatus).l" } },
		{ "4e75",                "rts",    {} },
	}, {} };
	return shape;
}

// _massanRescue's end (playerspecialanim.asm), under EkeEkeRecover, the global label before it
const CodeShape::Shape& RescueShape()
{
	namespace L = RomLabels::Sprites;
	static const CodeShape::Shape shape{ "EkeEkeRecover", L::PLAYBACK_RESCUE_CODE_FILE, L::PLAYBACK_RESCUE_CODE, {
		{ "103c {rescue:b}", "move.b", { "#{rescue}", "d0" } },
		{ "6100 {call:w}",   "bsr.w",  { "PlaybackInput" } },
		{ "4ef9 ????????",   "jmp",    { "(j_FadeInFromDarkness).l" } },
	}, {} };
	return shape;
}

// EB_LockPlayerInput, whole: the lock's sequence, then clr.w Player_Action
const CodeShape::Shape& LockShape()
{
	namespace L = RomLabels::Sprites;
	static const CodeShape::Shape shape{ "EB_LockPlayerInput", L::BEHAVIOUR_CODE_FILE, L::PLAYBACK_LOCK_CODE, {
		{ "103c {lock:b}",  "move.b", { "#{lock}", "d0" } },
		{ "4eb9 {call:l}",  "jsr",    { "(PlaybackInput).l" } },
		{ "4279 00ff 542c", "clr.w",  { "(Player_Action).l" } },
		{ "6000 ????",      "bra.w",  { "ProcessNextCmdImmediately_1" } },
	}, {} };
	return shape;
}

// The quake's stun of EnemyAI_StoneWarrior and EnemyAI_Gola: only if the player isn't hurt
CodeShape::Shape StunShape(const std::string& routine, const std::string& file, const std::string& address, const std::string& skip)
{
	return CodeShape::Shape{ routine, file, address, {
		{ "4a39 00ff 1142", "tst.b",  { "(g_PlayerHurtTimer).l" } },
		{ "66??",           "bne.s",  { skip } },
		{ "103c {stun:b}",  "move.b", { "#{stun}", "d0" } },
		{ "4eb9 {call:l}",  "jsr",    { "(j_PlaybackInput).l" } },
	}, {} };
}

const CodeShape::Shape& StoneWarriorStunShape()
{
	namespace L = RomLabels::Sprites;
	static const CodeShape::Shape shape = StunShape("EnemyAI_StoneWarrior", L::PLAYBACK_STONE_WARRIOR_CODE_FILE,
		L::PLAYBACK_STUN_STONE_WARRIOR_CODE, "_quakeNoStun");
	return shape;
}

const CodeShape::Shape& GolaStunShape()
{
	namespace L = RomLabels::Sprites;
	static const CodeShape::Shape shape = StunShape("EnemyAI_Gola", L::PLAYBACK_GOLA_CODE_FILE, L::PLAYBACK_STUN_GOLA_CODE, "_quakeShake");
	return shape;
}

// The byte offset of the shape's operand name (in its ROM bytes)
std::size_t OperandOffset(const CodeShape::Shape& shape, const std::string& name)
{
	std::size_t at = 0;
	for (const auto& line : shape.lines)
	{
		for (const auto& token : CodeShape::Detail::Tokens(line.rom))
		{
			if (token.name == name)
			{
				return at;
			}
			at += token.name.empty() ? token.bytes.size() : CodeShape::Detail::FieldSize(token.kind);
		}
	}
	throw std::logic_error(shape.routine + "'s shape has no operand " + name);
}

uint32_t RomLong(const Rom& rom, uint32_t address)
{
	uint32_t value = 0;
	for (uint32_t i = 0; i < 4; ++i)
	{
		value = (value << 8) | rom.read<uint8_t>(address + i);
	}
	return value;
}

// Throws unless the shape's "call" (a jsr's address, a bsr.w's displacement) reaches PlaybackInput,
// at once or through a jmp to it (j_PlaybackInput, the jump table's entry: jmp PlaybackInput(pc),
// or jmp (PlaybackInput).l)
void CheckCallsPlaybackInput(const Rom& rom, const CodeShape::Shape& shape, const CodeShape::Values& values)
{
	const uint32_t playback_input = rom.get_section(RomLabels::Sprites::PLAYBACK_INPUT_CODE).begin;
	const uint32_t at = CodeShape::Detail::Address(rom, shape) + static_cast<uint32_t>(OperandOffset(shape, "call"));
	const int64_t call = values.at("call");
	const bool bsr = CodeShape::Detail::Kinds(shape).at("call") == 'w';
	const uint32_t target = bsr ? static_cast<uint32_t>(at + static_cast<int16_t>(call)) : static_cast<uint32_t>(call);
	bool jump = false;
	if (target + 6 <= rom.size() && rom.read<uint8_t>(target) == 0x4E)
	{
		const uint8_t mode = rom.read<uint8_t>(target + 1);
		const int16_t disp = static_cast<int16_t>((rom.read<uint8_t>(target + 2) << 8) | rom.read<uint8_t>(target + 3));
		jump = (mode == 0xF9 && RomLong(rom, target + 2) == playback_input) ||
			(mode == 0xFA && static_cast<uint32_t>(target + 2 + disp) == playback_input);
	}
	if (target != playback_input && !jump)
	{
		throw std::runtime_error(shape.routine + " (" + shape.file + ") calls " + CodeShape::Detail::Hex(target) +
			", not PlaybackInput (" + CodeShape::Detail::Hex(playback_input) + ")");
	}
}

uint8_t UseValue(const CodeShape::Values& values, const std::string& name)
{
	return static_cast<uint8_t>(values.at(name));
}

// DamageRecoilCmd's four bytes in the disassembly: its label's dc.b (on the label's line or the next)
std::array<uint8_t, 4> AsmRecoilTable(const std::vector<std::string>& lines, const CodeShape::Defines& defines)
{
	const std::string& label = RomLabels::Sprites::DAMAGE_RECOIL_CMD;
	const std::string file = RomLabels::Sprites::PLAYBACK_COMBAT_CODE_FILE;
	for (std::size_t i = 0; i < lines.size(); ++i)
	{
		const std::string& text = lines[i];
		if (text.compare(0, label.size() + 1, label + ":") != 0)
		{
			continue;
		}
		std::optional<AsmSource::CodeLine> line = AsmSource::ParseCodeLine(" " + text.substr(label.size() + 1), i);
		for (std::size_t next = i + 1; !line && next < lines.size(); ++next)
		{
			line = AsmSource::ParseCodeLine(lines[next], next);
		}
		if (!line || line->mnemonic != "dc.b" || line->operands.size() != 4)
		{
			throw std::runtime_error(label + " (" + file + ") isn't the four bytes this library knows (dc.b, one a facing)");
		}
		std::array<uint8_t, 4> table{};
		for (std::size_t k = 0; k < table.size(); ++k)
		{
			const int64_t value = CodeShape::Evaluate(line->operands[k], defines);
			if (value < 0 || value > 0xFF)
			{
				throw std::runtime_error(label + " (" + file + ")'s byte " + std::to_string(k) + " isn't a byte this library reads");
			}
			table[k] = static_cast<uint8_t>(value);
		}
		return table;
	}
	throw std::runtime_error(label + " (" + file + ") isn't there");
}

std::string UseValueText(int value)
{
	return std::to_string(value);
}

} // namespace

InputPlayback::Table SpriteData::GetInputPlaybackTable() const
{
	auto table = IP::FromBytes(m_input_playback);
	for (std::size_t k = 0; k < table.sequences.size(); ++k)
	{
		if (k < m_input_playback_names.size() && !m_input_playback_names[k].empty())
		{
			table.sequences[k].name = m_input_playback_names[k];
		}
		else if (const auto label = Labels::Get(Labels::C_INPUT_SCRIPT, static_cast<int>(k)))
		{
			table.sequences[k].name = wstr_to_utf8(*label);
		}
	}
	return table;
}

bool SpriteData::SetInputPlaybackTable(const InputPlayback::Table& table, std::string* error)
{
	std::optional<std::string> problem = IP::Validate(table, true);
	if (!problem && m_input_playback_uses)
	{
		problem = IP::ValidateUses(*m_input_playback_uses, table.sequences.size());
	}
	if (problem)
	{
		if (error)
		{
			*error = *problem;
		}
		Debug("Input playback table not set: " + *problem);
		return false;
	}
	m_input_playback = IP::ToBytes(table);
	m_input_playback_names.clear();
	for (const auto& sequence : table.sequences)
	{
		m_input_playback_names.push_back(sequence.name);
	}
	return true;
}

const std::optional<InputPlayback::Uses>& SpriteData::GetInputPlaybackUses() const
{
	return m_input_playback_uses;
}

const std::string& SpriteData::GetInputPlaybackUsesError() const
{
	return m_input_playback_uses_error;
}

std::string SpriteData::GetInputPlaybackYaml() const
{
	const auto table = GetInputPlaybackTable();
	// What plays each sequence: the uses' keys, and the behaviours' PlaybackInput (its parameter
	// through ext.w: $80 or more plays sequence 0) and LockPlayerInput (uses.lock)
	std::vector<std::vector<std::string>> uses(table.sequences.size());
	if (m_input_playback_uses)
	{
		for (const auto& [key, value] : IP::UseList(*m_input_playback_uses, true))
		{
			if (static_cast<std::size_t>(value) < uses.size())
			{
				uses[static_cast<std::size_t>(value)].push_back("uses." + key);
			}
		}
	}
	std::vector<std::vector<int>> plays(table.sequences.size());
	std::size_t locks = 0;
	std::set<int> lockers;
	for (const auto& [id, script] : m_sprite_behaviours)
	{
		for (const auto& command : script.second)
		{
			if (command.command == Behaviours::CommandType::LOCK_PLAYER_INPUT)
			{
				++locks;
				lockers.insert(id);
			}
			if (command.command != Behaviours::CommandType::PLAYBACK_INPUT || command.params.size() != 1)
			{
				continue;
			}
			const int* param = std::get_if<int>(&std::get<1>(command.params[0]));
			if (!param)
			{
				continue;
			}
			const std::size_t k = static_cast<std::size_t>(*param >= 0x80 ? 0 : *param);
			if (k < plays.size() && (plays[k].empty() || plays[k].back() != id))
			{
				plays[k].push_back(id);
			}
		}
	}
	const auto comment = [&](std::size_t k)
	{
		std::string text;
		for (const auto& use : uses[k])
		{
			text += (text.empty() ? "" : ", ") + use;
		}
		if (!plays[k].empty())
		{
			constexpr std::size_t LISTED = 8;
			std::string list;
			for (std::size_t i = 0; i < plays[k].size() && i < LISTED; ++i)
			{
				list += (i > 0 ? ", B" : "B") + std::to_string(plays[k][i]);
			}
			if (plays[k].size() > LISTED)
			{
				list += " and " + std::to_string(plays[k].size() - LISTED) + " more";
			}
			text += (text.empty() ? "" : "; ") + std::string("PlaybackInput in ") + list;
		}
		if (m_input_playback_uses && k == m_input_playback_uses->lock && locks > 0)
		{
			text += (text.empty() ? "" : "; ") + std::string("LockPlayerInput in ") + std::to_string(locks) + " commands of " +
				std::to_string(lockers.size()) + " behaviours";
		}
		return text;
	};
	return IP::ToYaml(table, m_input_playback_uses, comment);
}

bool SpriteData::ApplyInputPlaybackYaml(const std::string& yaml, std::string* error)
{
	std::pair<InputPlayback::Table, InputPlayback::Uses> read;
	try
	{
		read = IP::FromYaml(yaml);
	}
	catch (const std::exception& e)
	{
		if (error)
		{
			*error = e.what();
		}
		Debug(std::string("Input playback not applied: ") + e.what());
		return false;
	}
	const auto uses = m_input_playback_uses;
	m_input_playback_uses.reset();
	if (!SetInputPlaybackTable(read.first, error))
	{
		m_input_playback_uses = uses;
		return false;
	}
	m_input_playback_uses = read.second;
	return true;
}

std::optional<std::string> SpriteData::CheckInputPlaybackWrite() const
{
	if (m_input_playback_uses != m_input_playback_uses_orig)
	{
		if (!m_input_playback_uses || !m_input_playback_uses_orig)
		{
			return std::string("the input playback's uses can't be written: the code they are read from ") +
				(m_input_playback_uses_orig ? "can't be told to drop them" : "wasn't recognised (" + m_input_playback_uses_error + ")");
		}
		const auto have = IP::UseList(*m_input_playback_uses);
		const auto code = IP::UseList(*m_input_playback_uses_orig);
		for (std::size_t i = 0; i < have.size(); ++i)
		{
			if (have[i].second != code[i].second)
			{
				return "the input playback's uses." + have[i].first + " is " + UseValueText(have[i].second) + ", but the game's code has " +
					UseValueText(code[i].second) + ": the uses are read only (the code can't be written from them)";
			}
		}
	}
	if (m_input_playback != m_input_playback_orig)
	{
		try
		{
			const auto table = IP::FromBytes(m_input_playback);
			if (auto problem = IP::Validate(table, true))
			{
				return problem;
			}
			if (m_input_playback_uses_orig)
			{
				if (auto problem = IP::ValidateUses(*m_input_playback_uses_orig, table.sequences.size()))
				{
					return problem;
				}
			}
		}
		catch (const std::exception& e)
		{
			return std::string(e.what());
		}
	}
	return std::nullopt;
}

void SpriteData::RomLoadInputPlaybackUses(const Rom& rom)
{
	// Code that differs from the stock routines (a modified ROM) simply has no uses
	m_input_playback_uses.reset();
	m_input_playback_uses_error.clear();
	try
	{
		const auto input = CodeShape::ReadRom(rom, PlaybackInputShape());
		const uint32_t lea = CodeShape::Detail::Address(rom, PlaybackInputShape()) + static_cast<uint32_t>(OperandOffset(PlaybackInputShape(), "table"));
		const uint32_t table = rom.get_section(RomLabels::Sprites::INPUT_PLAYBACK_SECTION).begin;
		if (static_cast<uint32_t>(lea + static_cast<int16_t>(input.at("table"))) != table)
		{
			throw std::runtime_error("PlaybackInput (" + PlaybackInputShape().file + ") doesn't read the table at " + CodeShape::Detail::Hex(table));
		}
		CodeShape::ReadRom(rom, ProcessControlScriptShape());
		const auto read = [&](const CodeShape::Shape& shape, const std::string& name)
		{
			const auto values = CodeShape::ReadRom(rom, shape);
			CheckCallsPlaybackInput(rom, shape, values);
			return UseValue(values, name);
		};
		IP::Uses uses;
		uses.doors = { read(DoorNEShape(), "ne"), read(DoorSEShape(), "se"), read(DoorSWShape(), "sw"), read(DoorNWShape(), "nw") };
		uses.door_warp_timer = UseValue(CodeShape::ReadRom(rom, FloorDoorShape()), "timer");
		const auto& ice = IceShapes();
		uses.ice = { read(ice[0], "ice"), read(ice[1], "ice"), read(ice[2], "ice"), read(ice[3], "ice") };
		const auto recoil_code = CodeShape::ReadRom(rom, RecoilShape());
		CheckCallsPlaybackInput(rom, RecoilShape(), recoil_code);
		const uint32_t recoil_table = rom.get_section(RomLabels::Sprites::DAMAGE_RECOIL_CMD).begin;
		if (CodeShape::Detail::Address(rom, RecoilShape()) + RECOIL_TABLE_OFFSET != recoil_table)
		{
			throw std::runtime_error("_dmgRecoil (" + RecoilShape().file + ") doesn't read DamageRecoilCmd at " + CodeShape::Detail::Hex(recoil_table));
		}
		uses.recoil = { rom.read<uint8_t>(recoil_table), rom.read<uint8_t>(recoil_table + 1), rom.read<uint8_t>(recoil_table + 2),
			rom.read<uint8_t>(recoil_table + 3) };
		uses.death = read(DeathShape(), "death");
		uses.enemy_stun = { read(GolaStunShape(), "stun"), read(StoneWarriorStunShape(), "stun") };
		uses.lock = read(LockShape(), "lock");
		uses.rescue_lock = read(RescueShape(), "rescue");
		m_input_playback_uses = uses;
	}
	catch (const std::exception& e)
	{
		m_input_playback_uses.reset();
		m_input_playback_uses_error = e.what();
	}
	m_input_playback_uses_orig = m_input_playback_uses;
}

void SpriteData::AsmLoadInputPlaybackUses()
{
	m_input_playback_uses.reset();
	m_input_playback_uses_error.clear();
	try
	{
		// The operands may be constants (CTRLBF_DOWN), among the disassembly's defines
		const auto defines = AsmFile::LoadDefines(GetAsmFilename(), GetBasePath(), RomLabels::DEFINES_SECTION);
		std::map<std::string, std::vector<std::string>> files;
		const auto lines = [&](const std::string& file) -> const std::vector<std::string>&
		{
			auto found = files.find(file);
			if (found == files.end())
			{
				found = files.emplace(file, AsmSource::ReadLines(GetBasePath() / file)).first;
			}
			return found->second;
		};
		const auto read = [&](const CodeShape::Shape& shape, const std::string& name)
		{
			const int64_t value = CodeShape::ReadAsm(lines(shape.file), shape, defines).at(name);
			if (value < 0 || value > 0xFF)
			{
				throw std::runtime_error(shape.routine + " (" + shape.file + ")'s " + name + " isn't a byte");
			}
			return static_cast<uint8_t>(value);
		};
		CodeShape::ReadAsm(lines(PlaybackInputShape().file), PlaybackInputShape(), defines);
		CodeShape::ReadAsm(lines(ProcessControlScriptShape().file), ProcessControlScriptShape(), defines);
		IP::Uses uses;
		uses.doors = { read(DoorNEShape(), "ne"), read(DoorSEShape(), "se"), read(DoorSWShape(), "sw"), read(DoorNWShape(), "nw") };
		uses.door_warp_timer = read(FloorDoorShape(), "timer");
		const auto& ice = IceShapes();
		uses.ice = { read(ice[0], "ice"), read(ice[1], "ice"), read(ice[2], "ice"), read(ice[3], "ice") };
		CodeShape::ReadAsm(lines(RecoilShape().file), RecoilShape(), defines);
		const auto recoil = AsmRecoilTable(lines(RomLabels::Sprites::PLAYBACK_COMBAT_CODE_FILE), defines);
		uses.recoil = { recoil[0], recoil[1], recoil[2], recoil[3] };
		uses.death = read(DeathShape(), "death");
		uses.enemy_stun = { read(GolaStunShape(), "stun"), read(StoneWarriorStunShape(), "stun") };
		uses.lock = read(LockShape(), "lock");
		uses.rescue_lock = read(RescueShape(), "rescue");
		m_input_playback_uses = uses;
	}
	catch (const std::exception& e)
	{
		m_input_playback_uses.reset();
		m_input_playback_uses_error = e.what();
	}
	m_input_playback_uses_orig = m_input_playback_uses;
}

} // namespace Landstalker
