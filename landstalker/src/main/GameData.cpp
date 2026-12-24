#include <landstalker/main/GameData.h>

#include <algorithm>

#include <landstalker/main/RomLabels.h>

namespace Landstalker {

GameData::GameData()
	: DataManager("Game Data")
{
}

GameData::GameData(const std::filesystem::path& asm_file)
	: DataManager("Game Data", asm_file)
{
	Open(asm_file);
}

GameData::GameData(const Rom& rom)
	: DataManager("Game Data", rom)
{
	Open(rom);
}

template <class Manager, class Source>
std::shared_ptr<Manager> GameData::OpenManager(const Source& source, const std::string& name, bool partial)
{
	if (!partial)
	{
		auto manager = std::make_shared<Manager>(source);
		m_data.push_back(manager);
		return manager;
	}
	try
	{
		auto manager = std::make_shared<Manager>(source);
		m_data.push_back(manager);
		return manager;
	}
	catch (const std::exception& e)
	{
		m_load_errors[name] = e.what();
	}
	return nullptr;
}

template <class Source>
bool GameData::OpenManagers(const Source& source, const std::string& from, bool partial)
{
	std::lock_guard<std::mutex> guard(m_busy_lock);
	if (m_ready)
	{
		return false;
	}
	m_load_errors.clear();
	try
	{
		SetProgress("Opening " + from + " project...", 0.0);
		DataManager::Open(source);
		SetProgress("Loading Room data from " + from + "...", 0.0);
		m_rd = OpenManager<RoomData>(source, "RoomData", partial);
		SetProgress("Loading Graphics data from " + from + "...", 1.0 / 7.0);
		m_gd = OpenManager<GraphicsData>(source, "GraphicsData", partial);
		SetProgress("Loading String data from " + from + "...", 2.0 / 7.0);
		m_sd = OpenManager<StringData>(source, "StringData", partial);
		SetProgress("Loading Sprite data from " + from + "...", 3.0 / 7.0);
		m_spd = OpenManager<SpriteData>(source, "SpriteData", partial);
		SetProgress("Loading Script data from " + from + "...", 4.0 / 7.0);
		m_scd = OpenManager<ScriptData>(source, "ScriptData", partial);
		SetProgress("Loading Audio data from " + from + "...", 5.0 / 7.0);
		m_ad = OpenManager<AudioData>(source, "AudioData", partial);
		SetProgress("Loading Music data from " + from + "...", 6.0 / 7.0);
		m_md = OpenManager<MusicData>(source, "MusicData", partial);
		CacheData();
		SetDefaults();
		SetProgress("Done", 1.0);
		m_ready = true;
	}
	catch (const std::exception& e)
	{
		m_ready = false;
		SetProgress(std::string("Error: ") + e.what(), GetProgress().second);
		throw;
	}
	return true;
}

bool GameData::Open(const std::filesystem::path& asm_file)
{
	return OpenManagers(asm_file, "ASM", false);
}

bool GameData::Open(const Rom& rom)
{
	return OpenManagers(rom, "ROM", false);
}

bool GameData::OpenPartial(const std::filesystem::path& asm_file)
{
	return OpenManagers(asm_file, "ASM", true);
}

bool GameData::OpenPartial(const Rom& rom)
{
	return OpenManagers(rom, "ROM", true);
}

bool GameData::Save(const std::filesystem::path& dir)
{
	if (!m_ready || IsPartiallyLoaded())
	{
		return false;
	}
	std::lock_guard<std::mutex> guard(m_busy_lock);
	SyncBigTreeCount();
	double count = 0.0;
	auto success = std::all_of(m_data.begin(), m_data.end(), [&](auto& d)
		{
			SetProgress("Saving " + d->GetContentDescription(), count / static_cast<double>(m_data.size()));
			count += 1.0;
			return d->Save(dir);
		});
	SetProgress("Done", 1.0);
	return success;
}

bool GameData::Save()
{
	if (!m_ready || IsPartiallyLoaded())
	{
		return false;
	}
	std::lock_guard<std::mutex> guard(m_busy_lock);
	SyncBigTreeCount();
	double count = 0.0;
	bool success = std::all_of(m_data.begin(), m_data.end(), [&](auto& d)
		{
			SetProgress("Saving " + d->GetContentDescription(), count / static_cast<double>(m_data.size()));
			count += 1.0;
			return d->Save();
		});
	SetProgress("Done", 1.0);
	return success;
}

void GameData::SyncBigTreeCount()
{
	// The tree-warp clearing's scan count is RoomData's list's: a disassembly writes both
	if (m_rd && m_scd && m_scd->GetBigTreeCount())
	{
		m_scd->SetBigTreeCount(static_cast<int64_t>(m_rd->GetTreeCount()));
	}
}

PendingWrites GameData::GetPendingWrites() const
{
	if (!m_ready)
	{
		return {};
	}
	std::lock_guard<std::mutex> guard(m_busy_lock);
	PendingWrites retval;
	std::for_each(m_data.begin(), m_data.end(), [&](auto& d)
		{
			auto w = d->GetPendingWrites();
			retval.insert(retval.end(), w.cbegin(), w.cend());
		});
	return retval;
}

bool GameData::WillFitInRom(const Rom& rom) const
{
	if (!m_ready || IsPartiallyLoaded())
	{
		return false;
	}
	std::lock_guard<std::mutex> guard(m_busy_lock);
	double count = 0.0;
	return std::all_of(m_data.begin(), m_data.end(), [&](auto& d)
		{
			SetProgress("Preparing " + d->GetContentDescription(), count / static_cast<double>(m_data.size()));
			return d->WillFitInRom(rom);
		});
}

bool GameData::HasBeenModified() const
{
	if (!m_ready)
	{
		return false;
	}
	std::lock_guard<std::mutex> guard(m_busy_lock);
	return std::any_of(m_data.begin(), m_data.end(), [](auto& d)
		{
			return d->HasBeenModified();
		});
}

bool GameData::InjectIntoRom(Rom& rom)
{
	if (!m_ready || IsPartiallyLoaded())
	{
		return false;
	}
	std::lock_guard<std::mutex> guard(m_busy_lock);
	return std::all_of(m_data.begin(), m_data.end(), [&](auto& d)
		{
			return d->InjectIntoRom(rom);
		});
}

void GameData::RefreshPendingWrites(const Rom& rom)
{
	if (!m_ready)
	{
		return;
	}
	std::lock_guard<std::mutex> guard(m_busy_lock);
	std::for_each(m_data.begin(), m_data.end(), [&](auto& d)
		{
			d->RefreshPendingWrites(rom);
		});
}

std::shared_ptr<Room> GameData::AddRoom(const std::string& map, const std::string& name,
	const std::wstring& display_name, uint8_t tileset, uint8_t room_palette,
	uint8_t pri_blockset, uint8_t sec_blockset, uint8_t room_z_begin,
	uint8_t room_z_end, uint8_t bgm)
{
	if (!m_ready || !m_rd || !m_sd || !m_spd || !m_scd)
	{
		return nullptr;
	}
	std::lock_guard<std::mutex> guard(m_busy_lock);

	// The visit flag has to be allocated before the room is created, so that running out
	// of flags leaves the room list untouched rather than half-added.
	const uint16_t visit_flag = m_sd->GetUnusedRoomVisitFlag();
	if (visit_flag == StringData::INVALID_ROOM_VISIT_FLAG)
	{
		return nullptr;
	}
	auto room = m_rd->AddRoom(map, name, display_name, tileset, room_palette,
		pri_blockset, sec_blockset, room_z_begin, room_z_end, bgm);
	if (room == nullptr)
	{
		return nullptr;
	}

	const std::size_t room_count = m_rd->GetRoomCount();
	// Both of these tables are indexed by room number with no bounds check by the game,
	// so they have to grow in step with the room list. Everything else keyed off the
	// room number (chests, doors, tile swaps, warps, per-room flags) is stored sparsely
	// and sized from the room count when it is serialised, so it needs nothing here.
	m_sd->SetRoomVisitFlag(room->index, visit_flag);
	m_spd->SetRoomEntityTableSize(room_count);
	return room;
}

bool GameData::MoveRoom(uint16_t room, uint16_t new_index)
{
	if (!m_ready || !m_rd || !m_sd || !m_spd || !m_scd)
	{
		return false;
	}
	std::lock_guard<std::mutex> guard(m_busy_lock);

	const auto room_count = m_rd->GetRoomCount();
	const auto mapping = MakeRoomMoveMap(room_count, room, new_index);
	// Validate before touching anything. Every manager applies the same mapping, so a
	// mapping any one of them would reject must not be applied by any of them - a
	// half-applied reorder leaves references pointing at the wrong rooms with no way to
	// tell which are stale. MakeRoomMoveMap returns an empty map on bad arguments, which
	// fails both checks.
	if (mapping.size() != room_count || !IsValidRoomIndexMap(mapping))
	{
		return false;
	}
	if (room == new_index)
	{
		return true;
	}
	// Labels are keyed by room number too, so the display names have to travel with the
	// rooms. Do this first: it is the only step that can fail, and failing here leaves
	// everything else untouched.
	if (!Labels::Reorder(Labels::C_ROOMS, room, new_index, room_count))
	{
		return false;
	}

	m_rd->RemapRooms(mapping);
	m_sd->RemapRooms(mapping);
	m_spd->RemapRooms(mapping);
	m_scd->RemapRooms(mapping);
	return true;
}

bool GameData::DeleteRoom(uint16_t room)
{
	if (!m_ready || !m_rd || !m_sd || !m_spd || !m_scd)
	{
		return false;
	}
	std::lock_guard<std::mutex> guard(m_busy_lock);

	const auto room_count = m_rd->GetRoomCount();
	const auto mapping = MakeRoomDeleteMap(room_count, room);
	// Same all-or-nothing rule as MoveRoom: validate before touching anything, so a
	// mapping any manager would reject is applied by none of them.
	if (mapping.size() != room_count || !IsValidRoomRenumbering(mapping) ||
		CountDeletedRooms(mapping) != 1)
	{
		return false;
	}
	// Labels are keyed by room number, so drop this room's name and pull the rest down.
	// Do it first - it is the only step that can fail.
	if (!Labels::Erase(Labels::C_ROOMS, room, room_count))
	{
		return false;
	}

	m_rd->RemapRooms(mapping);
	m_sd->RemapRooms(mapping);
	m_spd->RemapRooms(mapping);
	m_scd->RemapRooms(mapping);
	return true;
}

bool GameData::IsRoomReferenced(uint16_t room) const
{
	if (!m_ready || !m_rd || !m_spd || !m_scd || room >= m_rd->GetRoomCount())
	{
		return false;
	}
	std::lock_guard<std::mutex> guard(m_busy_lock);

	// Ordered cheapest-first so the common cases bail out early.
	if (!m_rd->GetWarpsForRoom(room).empty() ||
		m_rd->HasFallDestination(room) || m_rd->HasClimbDestination(room) ||
		!m_rd->GetTransitions(room).empty() ||
		!m_rd->GetChestsForRoom(room).empty() ||
		!m_rd->GetNormalTileSwaps(room).empty() ||
		!m_rd->GetLockedDoorTileSwaps(room).empty() ||
		m_rd->HasTreeWarpFlag(room) || m_rd->HasLifestockSaleFlag(room) ||
		m_rd->HasLanternFlag(room) || m_rd->HasRoomEffects(room) ||
		!m_rd->GetRoomConstantsForRoom(room).empty())
	{
		return true;
	}
	if (!m_spd->GetRoomEntities(room).empty() ||
		!m_spd->GetEntityVisibilityFlagsForRoom(room).empty() ||
		!m_spd->GetOneTimeEventFlagsForRoom(room).empty() ||
		!m_spd->GetMultipleEntityHideFlagsForRoom(room).empty() ||
		!m_spd->GetLockedDoorFlagsForRoom(room).empty() ||
		!m_spd->GetPermanentSwitchFlagsForRoom(room).empty() ||
		!m_spd->GetSacredTreeFlagsForRoom(room).empty())
	{
		return true;
	}
	const auto shops = m_scd->GetShopTable();
	return shops && std::any_of(shops->cbegin(), shops->cend(),
		[room](const auto& shop) { return shop.room == room; });
}

std::size_t GameData::RoomReferences::Total() const
{
	return warps + fall_climb_routes + transitions + entities + flags + chests + shops + constants + effects;
}

GameData::RoomReferences GameData::CountRoomReferences(uint16_t room) const
{
	RoomReferences refs;
	if (!m_ready || !m_rd || !m_spd || !m_scd || room >= m_rd->GetRoomCount())
	{
		return refs;
	}
	std::lock_guard<std::mutex> guard(m_busy_lock);

	// Warps are held once but reachable from either end, so ask the room itself.
	refs.warps = m_rd->GetWarpsForRoom(room).size();
	refs.fall_climb_routes = (m_rd->HasFallDestination(room) ? 1u : 0u) +
		(m_rd->HasClimbDestination(room) ? 1u : 0u);
	// GetTransitions covers both directions - a transition into this room counts too.
	refs.transitions = m_rd->GetTransitions(room).size();
	refs.entities = m_spd->GetRoomEntities(room).size();
	refs.flags = m_spd->GetEntityVisibilityFlagsForRoom(room).size() +
		m_spd->GetOneTimeEventFlagsForRoom(room).size() +
		m_spd->GetMultipleEntityHideFlagsForRoom(room).size() +
		m_spd->GetLockedDoorFlagsForRoom(room).size() +
		m_spd->GetPermanentSwitchFlagsForRoom(room).size() +
		m_spd->GetSacredTreeFlagsForRoom(room).size() +
		m_rd->GetNormalTileSwaps(room).size() +
		m_rd->GetLockedDoorTileSwaps(room).size() +
		(m_rd->HasTreeWarpFlag(room) ? 1u : 0u) +
		(m_rd->HasLifestockSaleFlag(room) ? 1u : 0u) +
		(m_rd->HasLanternFlag(room) ? 1u : 0u);
	refs.chests = m_rd->GetChestsForRoom(room).size();
	const auto shops = m_scd->GetShopTable();
	refs.shops = shops ? static_cast<std::size_t>(std::count_if(shops->cbegin(), shops->cend(),
		[room](const auto& shop) { return shop.room == room; })) : 0u;
	refs.constants = m_rd->GetRoomConstantsForRoom(room).size();
	// Each room effect the room has is switched off when it is deleted.
	const auto& effects = m_rd->GetRoomEffects();
	refs.effects = (effects.palette_animation && effects.palette_animation->room == room ? 1u : 0u) +
		(effects.tile_animation_frame_count && effects.tile_animation_frame_count->room == room ? 1u : 0u) +
		(effects.nole_warp_pad && effects.nole_warp_pad->room == room ? 1u : 0u);
	return refs;
}

const std::map<std::string, std::shared_ptr<PaletteEntry>>& GameData::GetAllPalettes() const
{
	return m_palettes;
}

const std::map<std::string, std::shared_ptr<TilesetEntry>>& GameData::GetAllTilesets() const
{
	return m_tilesets;
}

const std::map<std::string, std::shared_ptr<AnimatedTilesetEntry>>& GameData::GetAllAnimatedTilesets() const
{
	return m_anim_tilesets;
}

const std::map<std::string, std::shared_ptr<Tilemap2DEntry>>& GameData::GetAllTilemaps() const
{
	return m_tilemaps;
}

std::shared_ptr<PaletteEntry> GameData::GetPalette(const std::string& name) const
{
	if (!m_ready)
	{
		return nullptr;
	}
	if (m_palettes.find(name) == m_palettes.cend())
	{
		return nullptr;
	}
	return m_palettes.at(name);
}

std::shared_ptr<TilesetEntry> GameData::GetTileset(const std::string& name) const
{
	if (!m_ready)
	{
		return nullptr;
	}
	// nullptr rather than the out_of_range that .at() would throw: callers reach here with
	// a name from the navigation tree, which can name something the cache has not been
	// told about yet. Matches GetPalette.
	const auto tileset = m_tilesets.find(name);
	return tileset == m_tilesets.cend() ? nullptr : tileset->second;
}

std::shared_ptr<AnimatedTilesetEntry> GameData::GetAnimatedTileset(const std::string& name) const
{
	if (!m_ready)
	{
		return nullptr;
	}
	const auto anim = m_anim_tilesets.find(name);
	return anim == m_anim_tilesets.cend() ? nullptr : anim->second;
}

std::shared_ptr<Tilemap2DEntry> GameData::GetTilemap(const std::string& name) const
{
	if (!m_ready)
	{
		return nullptr;
	}
	const auto tilemap = m_tilemaps.find(name);
	return tilemap == m_tilemaps.cend() ? nullptr : tilemap->second;
}

void GameData::RefreshCaches()
{
	if (!m_ready)
	{
		return;
	}
	// Cleared first: CacheData inserts, which leaves an existing key untouched, so a
	// rebuild over the top would keep entries that have since been renamed or removed.
	m_palettes.clear();
	m_tilesets.clear();
	m_anim_tilesets.clear();
	m_tilemaps.clear();
	CacheData();
}

void GameData::CacheData()
{
	// Any of the managers may be missing after OpenPartial.
	if (m_rd)
	{
		auto room_pals = m_rd->GetAllPalettes();
		m_palettes.insert(room_pals.cbegin(), room_pals.cend());
	}
	if (m_gd)
	{
		auto gfx_pals = m_gd->GetAllPalettes();
		m_palettes.insert(gfx_pals.cbegin(), gfx_pals.cend());
	}
	if (m_spd)
	{
		const auto& sprite_pals = m_spd->GetAllPalettes();
		m_palettes.insert(sprite_pals.cbegin(), sprite_pals.cend());
	}

	if (m_rd)
	{
		auto room_ts = m_rd->GetAllTilesets();
		m_tilesets.insert(room_ts.cbegin(), room_ts.cend());
	}
	if (m_gd)
	{
		auto gfx_ts = m_gd->GetAllTilesets();
		m_tilesets.insert(gfx_ts.cbegin(), gfx_ts.cend());
	}
	if (m_sd)
	{
		auto font_ts = m_sd->GetAllTilesets();
		m_tilesets.insert(font_ts.cbegin(), font_ts.cend());
	}

	if (m_rd)
	{
		auto anim_ts = m_rd->GetAllAnimatedTilesets();
		m_anim_tilesets.insert(anim_ts.cbegin(), anim_ts.cend());
	}

	if (m_gd)
	{
		auto maps = m_gd->GetAllMaps();
		m_tilemaps.insert(maps.cbegin(), maps.cend());
	}
	if (m_sd)
	{
		auto textbox_maps = m_sd->GetAllMaps();
		m_tilemaps.insert(textbox_maps.cbegin(), textbox_maps.cend());
	}
}

void GameData::SetDefaults()
{
	// Looked up rather than indexed: after OpenPartial the manager owning an entry may be
	// missing, and indexing would insert a null entry and then dereference it.
	const auto tilemap = [this](const std::string& name) -> std::shared_ptr<Tilemap2DEntry>
	{
		const auto it = m_tilemaps.find(name);
		return it == m_tilemaps.cend() ? nullptr : it->second;
	};
	const auto tileset = [this](const std::string& name) -> std::shared_ptr<TilesetEntry>
	{
		const auto it = m_tilesets.find(name);
		return it == m_tilesets.cend() ? nullptr : it->second;
	};

	if (auto map = tilemap(RomLabels::Graphics::HUD_TILEMAP)) { map->SetTileset(RomLabels::Graphics::HUD_TILESET); }
	if (auto map = tilemap(RomLabels::Graphics::INV_TILEMAP)) { map->SetTileset(RomLabels::Graphics::HUD_TILESET); }
	if (auto map = tilemap(RomLabels::Graphics::TEXTBOX_2LINE_MAP)) { map->SetTileset(RomLabels::Graphics::HUD_TILESET); }
	if (auto map = tilemap(RomLabels::Graphics::TEXTBOX_3LINE_MAP)) { map->SetTileset(RomLabels::Graphics::HUD_TILESET); }
	if (auto map = tilemap(RomLabels::Graphics::ISLAND_MAP_BG_MAP)) { map->SetTileset(RomLabels::Graphics::ISLAND_MAP_BG_TILES); }
	if (auto map = tilemap(RomLabels::Graphics::ISLAND_MAP_FG_MAP)) { map->SetTileset(RomLabels::Graphics::ISLAND_MAP_FG_TILES); }
	if (auto map = tilemap(RomLabels::Graphics::LITHOGRAPH_MAP)) { map->SetTileset(RomLabels::Graphics::LITHOGRAPH_TILES); }
	if (auto map = tilemap(RomLabels::Graphics::END_CREDITS_MAP)) { map->SetTileset(RomLabels::Graphics::END_CREDITS_LOGOS); }
	if (auto map = tilemap(RomLabels::Graphics::CLIMAX_LOGO_MAP)) { map->SetTileset(RomLabels::Graphics::CLIMAX_LOGO_TILES); }
	if (auto map = tilemap(RomLabels::Graphics::TITLE_1_MAP)) { map->SetTileset(RomLabels::Graphics::TITLE_1_TILES); }
	if (auto map = tilemap(RomLabels::Graphics::TITLE_2_MAP)) { map->SetTileset(RomLabels::Graphics::TITLE_2_TILES); }
	if (auto map = tilemap(RomLabels::Graphics::TITLE_3_MAP)) { map->SetTileset(RomLabels::Graphics::TITLE_3_TILES); }
	if (auto map = tilemap(RomLabels::Graphics::GAME_LOAD_MAP)) { map->SetTileset(RomLabels::Graphics::GAME_LOAD_TILES); }

	if (auto ts = tileset(RomLabels::Graphics::HUD_TILESET)) { ts->SetDefaultPalette(RomLabels::Graphics::HUD_PAL); }
	if (auto ts = tileset(RomLabels::Graphics::MAIN_FONT)) { ts->SetDefaultPalette(RomLabels::Graphics::HUD_PAL); }
	if (auto ts = tileset(RomLabels::Graphics::MAIN_FONT)) { ts->SetPalIndicies("10,1"); }
	if (auto ts = tileset(RomLabels::Graphics::INV_FONT)) { ts->SetDefaultPalette(RomLabels::Graphics::HUD_PAL); }
	if (auto ts = tileset(RomLabels::Graphics::INV_FONT)) { ts->SetPalIndicies("10,1"); }
	if (auto ts = tileset(RomLabels::Tilesets::INTRO_FONT)) { ts->SetDefaultPalette(RomLabels::Graphics::HUD_PAL); }
	if (m_tilesets.find(RomLabels::Graphics::END_CREDITS_FONT) != m_tilesets.end())
	{
		m_tilesets[RomLabels::Graphics::END_CREDITS_FONT]->SetDefaultPalette(RomLabels::Graphics::HUD_PAL);
	}
	if (auto ts = tileset(RomLabels::Graphics::END_CREDITS_FONT)) { ts->SetDefaultPalette(RomLabels::Graphics::END_CREDITS_PAL); }
	if (auto ts = tileset(RomLabels::Graphics::DOWN_ARROW)) { ts->SetDefaultPalette(RomLabels::Graphics::HUD_PAL); }
	if (auto ts = tileset(RomLabels::Graphics::RIGHT_ARROW)) { ts->SetDefaultPalette(RomLabels::Graphics::HUD_PAL); }
	if (auto ts = tileset(RomLabels::Graphics::INV_ARROW)) { ts->SetDefaultPalette(RomLabels::Graphics::HUD_PAL); }
	if (auto ts = tileset(RomLabels::Graphics::INV_ARROW)) { ts->SetPalIndicies("0,11,14,15"); }
	if (auto ts = tileset(RomLabels::Graphics::INV_CURSOR)) { ts->SetDefaultPalette(RomLabels::Graphics::INV_ITEM_PAL); }
	if (auto ts = tileset(RomLabels::Graphics::INV_CURSOR)) { ts->SetPalIndicies("0,5,10,15"); }
	if (m_tilesets.find(RomLabels::Graphics::INV_UNUSED1) != m_tilesets.cend())
	{
		m_tilesets[RomLabels::Graphics::INV_UNUSED1]->SetDefaultPalette(RomLabels::Graphics::HUD_PAL);
	}
	if (m_tilesets.find(RomLabels::Graphics::INV_UNUSED2) != m_tilesets.cend())
	{
		m_tilesets[RomLabels::Graphics::INV_UNUSED2]->SetDefaultPalette(RomLabels::Graphics::HUD_PAL);
	}
	if (auto ts = tileset(RomLabels::Graphics::SWORD_MAGIC)) { ts->SetDefaultPalette(RomLabels::Graphics::SWORD_PAL_SWAPS + ":1"); }
	if (auto ts = tileset(RomLabels::Graphics::SWORD_THUNDER)) { ts->SetDefaultPalette(RomLabels::Graphics::SWORD_PAL_SWAPS + ":2"); }
	if (auto ts = tileset(RomLabels::Graphics::SWORD_ICE)) { ts->SetDefaultPalette(RomLabels::Graphics::SWORD_PAL_SWAPS + ":3"); }
	if (auto ts = tileset(RomLabels::Graphics::SWORD_GAIA)) { ts->SetDefaultPalette(RomLabels::Graphics::SWORD_PAL_SWAPS + ":4"); }
	if (auto ts = tileset(RomLabels::Graphics::COINFALL)) { ts->SetDefaultPalette(RomLabels::Graphics::SWORD_PAL_SWAPS + ":5"); }
	if (auto ts = tileset(RomLabels::Graphics::ISLAND_MAP_BG_TILES)) { ts->SetDefaultPalette(RomLabels::Graphics::ISLAND_MAP_BG_PAL); }
	if (auto ts = tileset(RomLabels::Graphics::ISLAND_MAP_FG_TILES)) { ts->SetDefaultPalette(RomLabels::Graphics::ISLAND_MAP_FG_PAL); }
	if (auto ts = tileset(RomLabels::Graphics::ISLAND_MAP_DOTS)) { ts->SetDefaultPalette(RomLabels::Graphics::ISLAND_MAP_BG_PAL); }
	if (auto ts = tileset(RomLabels::Graphics::ISLAND_MAP_FRIDAY)) { ts->SetDefaultPalette(RomLabels::Graphics::PLAYER_PAL); }
	if (auto ts = tileset(RomLabels::Graphics::LITHOGRAPH_TILES)) { ts->SetDefaultPalette(RomLabels::Graphics::LITHOGRAPH_PAL); }
	if (auto ts = tileset(RomLabels::Graphics::SEGA_LOGO_TILES)) { ts->SetDefaultPalette(RomLabels::Graphics::SEGA_LOGO_PAL); }
	if (auto ts = tileset(RomLabels::Graphics::CLIMAX_LOGO_TILES)) { ts->SetDefaultPalette(RomLabels::Graphics::CLIMAX_LOGO_PAL); }
	if (auto ts = tileset(RomLabels::Graphics::TITLE_1_TILES)) { ts->SetDefaultPalette(RomLabels::Graphics::TITLE_PALETTE_BLUE); }
	if (auto ts = tileset(RomLabels::Graphics::TITLE_2_TILES)) { ts->SetDefaultPalette(RomLabels::Graphics::TITLE_PALETTE_YELLOW); }
	if (auto ts = tileset(RomLabels::Graphics::TITLE_3_TILES)) { ts->SetDefaultPalette(RomLabels::Graphics::TITLE_3_PAL); }
	if (auto ts = tileset(RomLabels::Graphics::GAME_LOAD_CHARS)) { ts->SetDefaultPalette(RomLabels::Graphics::GAME_LOAD_PALETTE); }
	if (auto ts = tileset(RomLabels::Graphics::GAME_LOAD_TILES)) { ts->SetDefaultPalette(RomLabels::Graphics::GAME_LOAD_PALETTE); }

	if (m_gd)
	{
		for (auto& t : m_gd->GetStatusEffects())
		{
			t->SetDefaultPalette(RomLabels::Graphics::PLAYER_PAL);
		}
	}
}

} // namespace Landstalker
