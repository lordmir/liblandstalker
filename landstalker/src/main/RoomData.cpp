#include <landstalker/main/RoomData.h>

#include <array>
#include <set>
#include <cassert>
#include <algorithm>
#include <cctype>
#include <sstream>
#include <tuple>
#include <fstream>
#include <functional>

#include <yaml-cpp/yaml.h>

#include <landstalker/misc/Utils.h>
#include <landstalker/main/AsmUtils.h>
#include <landstalker/main/GameData.h>
#include <landstalker/main/RomLabels.h>
#include <landstalker/misc/Literals.h>
#include <landstalker/misc/Labels.h>
#include <landstalker/src/main/CodeShape.h>
#include <landstalker/rooms/RoomActionCode.h>


namespace Landstalker {

static std::map<uint16_t, std::vector<TileSwapFlag>> DecodeGfxSwap(const ByteVector& data)
{
    std::map<uint16_t, std::vector<TileSwapFlag>> flags;
    assert(data.size() % (sizeof(uint16_t) * 2) == 2);
    for (std::size_t i = 0; i < data.size() && data[i] != 0xFF; i += 4)
    {
        auto flag = TileSwapFlag({ data[i], data[i + 1], data[i + 2], data[i + 3] });
        if (flags.find(flag.room) == flags.cend())
        {
            flags.insert({ flag.room, { flag } });
        }
        else
        {
            flags[flag.room].push_back(flag);
        }
    }
    return flags;
}

static ByteVector EncodeGfxSwap(const std::map<uint16_t, std::vector<TileSwapFlag>>& data)
{
    ByteVector ret;
    ret.reserve(data.size() * 4 + 2);
    for (const auto& room : data)
    {
        for (const auto& e : room.second)
        {
            auto bytes = e.GetData();
            ret.insert(ret.end(), bytes.cbegin(), bytes.cend());
        }
    }
    ret.push_back(0xFF);
    ret.push_back(0xFF);
    return ret;
}

static std::vector<TreeWarpFlag> DecodeTreeWarp(const ByteVector& data)
{
    std::vector<TreeWarpFlag> flags;
    assert(data.size() % TreeWarpFlag::SIZE == 2);
    for (std::size_t i = 0; i < data.size() && data[i] != 0xFF; i += 8)
    {
        std::array<uint8_t, TreeWarpFlag::SIZE> bytes{ 0 };
        std::copy_n(data.begin() + i, TreeWarpFlag::SIZE, bytes.begin());
        flags.push_back(TreeWarpFlag(bytes));
    }
    return flags;
}

static ByteVector EncodeTreeWarp(const std::vector<TreeWarpFlag>& data)
{
    ByteVector ret;
    ret.reserve(data.size() * TreeWarpFlag::SIZE + 2);
    for (const auto& e : data)
    {
        auto bytes = e.GetData();
        ret.insert(ret.end(), bytes.cbegin(), bytes.cend());
    }
    ret.push_back(0xFF);
    ret.push_back(0xFF);
    return ret;
}

// A room/flag table (the Life Stock and lantern flags): the map, and in order its rooms as the table
// has them
static std::map<uint16_t, uint16_t> DecodeToMap(const ByteVector& data, std::vector<uint16_t>& order)
{
    std::map<uint16_t, uint16_t> map;
    order.clear();
    assert(data.size() % (sizeof(uint16_t) * 2) == 2);
    for (std::size_t i = 0; i < data.size() && data[i] != 0xFF; i += 4)
    {
        uint16_t room = (data[i] << 8) | data[i + 1];
        uint16_t flag = (data[i + 2] << 3) | (data[i + 3] & 0x07);
        if (map.insert({ room, flag }).second)
        {
            order.push_back(room);
        }
    }
    return map;
}

// The table: the rooms in order's order first (those still in data), then any others, by room. So
// an unchanged table is written as it was read, and an edit changes only its own entry.
static ByteVector EncodeFromMap(const std::map<uint16_t, uint16_t>& data, const std::vector<uint16_t>& order)
{
    ByteVector ret;
    ret.reserve(data.size() * 4 + 2);
    std::vector<uint16_t> rooms;
    std::set<uint16_t> placed;
    for (const uint16_t room : order)
    {
        if (data.count(room) > 0 && placed.insert(room).second)
        {
            rooms.push_back(room);
        }
    }
    for (const auto& e : data)
    {
        if (placed.count(e.first) == 0)
        {
            rooms.push_back(e.first);
        }
    }
    for (const uint16_t room : rooms)
    {
        const uint16_t flag = data.at(room);
        ret.push_back(room >> 8);
        ret.push_back(room & 0xFF);
        ret.push_back((flag >> 3) & 0xFF);
        ret.push_back(flag & 0x07);
    }
    ret.push_back(0xFF);
    ret.push_back(0xFF);
    return ret;
}

static std::set<uint16_t> DecodeToSet(const ByteVector& data, bool terminate = true)
{
    std::set<uint16_t> set;
    assert(data.size() % sizeof(uint16_t) == 0);
    for (std::size_t i = 0; i < data.size(); i += 2)
    {
        if (terminate && data[i] == 0xFF)
        {
            break;
        }
        set.insert((data[i] << 8) | data[i + 1]);
    }
    return set;
}

static ByteVector EncodeFromSet(const std::set<uint16_t>& data, bool terminate = true)
{
    ByteVector ret;
    ret.reserve(data.size() * 2 + 2);
    for (const auto& e : data)
    {
        ret.push_back(e >> 8);
        ret.push_back(e & 0xFF);
    }
    if (terminate)
    {
        ret.push_back(0xFF);
        ret.push_back(0xFF);
    }
    return ret;
}

RoomData::RoomData(const std::filesystem::path& asm_file)
    : DataManager("Room Data", asm_file)
{
    if (!LoadAsmFilenames())
    {
        throw std::runtime_error(std::string("Unable to load file data from \'") + asm_file.string() + '\'');
    }
    if (!AsmLoadRoomTable())
    {
        throw std::runtime_error(std::string("Unable to load room data from \'") + m_room_data_filename.string() + '\'');
    }
    if (!AsmLoadRoomConstants())
    {
        throw std::runtime_error(std::string("Unable to load room constants from \'") + m_room_constants_filename.string() + '\'');
    }
    if (!AsmLoadMaps())
    {
        throw std::runtime_error(std::string("Unable to load map data from \'") + m_map_data_filename.string() + '\'');
    }
    if (!AsmLoadWarpData())
    {
        throw std::runtime_error(std::string("Unable to load warp data from \'") + m_warp_data_filename.string() + '\'');
    }
    if (!AsmLoadRoomPalettes())
    {
        throw std::runtime_error(std::string("Unable to load room palette data from \'") + m_palette_data_filename.string() + '\'');
    }
    if (!AsmLoadMiscPaletteData())
    {
        throw std::runtime_error(std::string("Unable to load misc palette data from \'") + asm_file.string() + '\'');
    }
    if (!AsmLoadBlocksetData())
    {
        throw std::runtime_error(std::string("Unable to load blockset data from \'") + m_blockset_data_filename.string() + '\'');
    }
    if (!AsmLoadBlocksetPtrData())
    {
        throw std::runtime_error(std::string("Unable to load blockset pointers from \'") + m_blockset_pri_ptr_filename.string() + '\'');
    }
    if (!AsmLoadAnimatedTilesetData())
    {
        throw std::runtime_error(std::string("Unable to load animated tileset data from \'") + m_tileset_anim_filename.string() + '\'');
    }
    if (!AsmLoadTilesetData())
    {
        throw std::runtime_error(std::string("Unable to load tileset data from \'") + m_tileset_data_filename.string() + '\'');
    }
    if (!AsmLoadChestData())
    {
        throw std::runtime_error(std::string("Unable to load chest data from \'") + m_chest_data_filename.string() + '\'');
    }
    if (!AsmLoadDoorData())
    {
        throw std::runtime_error(std::string("Unable to load door data from \'") + m_door_table_data_filename.string() + '\'');
    }
    if (!AsmLoadGfxSwapData())
    {
        throw std::runtime_error(std::string("Unable to load tile swap data from \'") + m_gfxswap_table_data_filename.string() + '\'');
    }
    if (!AsmLoadMiscData())
    {
        throw std::runtime_error(std::string("Unable to load miscellaneous room data from \'") + asm_file.string() + '\'');
    }
    AsmLoadRoomEffects();
    AsmLoadGameState();
    AsmLoadRoomMusic();
    AsmLoadTileSwapRules();
    AsmLoadRoomPaletteRules();
    AsmCheckRoomTransitionCode();
    CheckRoomPalettes();
    UpdateTilesetRecommendedPalettes();
    ResetTilesetDefaultPalettes();
}

RoomData::RoomData(const Rom& rom)
    : DataManager("Room Data", rom)
{
    SetDefaultFilenames();
    if (!RomLoadRoomData(rom))
    {
        throw std::runtime_error(std::string("Unable to load room data from ROM"));
    }
    if (!RomLoadWarpData(rom))
    {
        throw std::runtime_error(std::string("Unable to load warp data from ROM"));
    }
    if (!RomLoadRoomPalettes(rom))
    {
        throw std::runtime_error(std::string("Unable to load room palette data from ROM"));
    }
    if (!RomLoadMiscPaletteData(rom))
    {
        throw std::runtime_error(std::string("Unable to load misc palette data from ROM"));
    }
    if (!RomLoadBlocksetData(rom))
    {
        throw std::runtime_error(std::string("Unable to load blockset data from ROM"));
    }
    if (!RomLoadAllTilesetData(rom))
    {
        throw std::runtime_error(std::string("Unable to load tileset data from ROM"));
    }
    if (!RomLoadChestData(rom))
    {
        throw std::runtime_error(std::string("Unable to load chest data from ROM"));
    }
    if (!RomLoadDoorData(rom))
    {
        throw std::runtime_error(std::string("Unable to load door data from ROM"));
    }
    if (!RomLoadGfxSwapData(rom))
    {
        throw std::runtime_error(std::string("Unable to load graphic swap data from ROM"));
    }
    if (!RomLoadMiscData(rom))
    {
        throw std::runtime_error(std::string("Unable to load miscellaneous room data from ROM"));
    }
    RomLoadRoomEffects(rom);
    RomLoadGameState(rom);
    RomLoadRoomMusic(rom);
    RomLoadTileSwapRules(rom);
    RomLoadRoomPaletteRules(rom);
    RomCheckRoomTransitionCode(rom);
    CheckRoomPalettes();
    UpdateTilesetRecommendedPalettes();
    ResetTilesetDefaultPalettes();
}

void RoomData::UseAssemblyPaths(const std::filesystem::path& source)
{
    DataManager::Open(source);
    if (!LoadAsmFilenames())
        throw std::runtime_error("Cannot resolve RoomData paths in " + source.string());

    // Keep filenames for new entries which have no label in the template.
    auto bind = [&](AsmFile& file, const auto& entry)
    {
        std::filesystem::path path;
        if (file.LabelExists(entry->GetName()) && GetFilenameFromAsm(file, entry->GetName(), path))
            entry->SetFilename(path);
    };
    AsmFile maps(GetBasePath() / m_map_data_filename);
    for (const auto& entry : m_maps)
        bind(maps, entry.second);
    AsmFile blocks(GetBasePath() / m_blockset_data_filename);
    for (const auto& entry : m_blocksets_by_name)
        bind(blocks, entry.second);
    AsmFile tiles(GetBasePath() / m_tileset_data_filename);
    bind(tiles, m_intro_font);
}

bool RoomData::Save(const std::filesystem::path& dir)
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
    if (!AsmSaveMaps(dir))
    {
        throw std::runtime_error(std::string("Unable to save map file list to \'") + m_map_data_filename.string() + '\'');
    }
    if (!AsmSaveRoomData(dir))
    {
        throw std::runtime_error(std::string("Unable to save room data to \'") + m_room_data_filename.string() + '\'');
    }
    if (!AsmSaveRoomConstants(dir))
    {
        throw std::runtime_error(std::string("Unable to save room constants to \'") + m_room_constants_filename.string() + '\'');
    }
    if (!AsmSaveWarpData(dir))
    {
        throw std::runtime_error(std::string("Unable to save warp data to \'") + m_warp_data_filename.string() + '\'');
    }
    if (!AsmSaveRoomPalettes(dir))
    {
        throw std::runtime_error(std::string("Unable to save palette data to \'") + m_palette_data_filename.string() + '\'');
    }
    if (!AsmSaveMiscPaletteData(dir))
    {
        throw std::runtime_error(std::string("Unable to save misc palette data"));
    }
    if (!AsmSaveBlocksetData(dir))
    {
        throw std::runtime_error(std::string("Unable to save blockset data to \'") + m_blockset_data_filename.string() + '\'');
    }
    if (!AsmSaveBlocksetPointerData(dir))
    {
        throw std::runtime_error(std::string("Unable to save blockset pointer data to \'") + m_blockset_pri_ptr_filename.string() + '\'');
    }
    if (!AsmSaveTilesetData(dir))
    {
        throw std::runtime_error(std::string("Unable to save tileset data to \'") + m_tileset_data_filename.string() + '\'');
    }
    if (!AsmSaveTilesetPointerData(dir))
    {
        throw std::runtime_error(std::string("Unable to save tileset pointer data to \'") + m_tileset_ptrtab_filename.string() + '\'');
    }
    if (!AsmSaveAnimatedTilesetData(dir))
    {
        throw std::runtime_error(std::string("Unable to save animated tileset data to \'") + m_tileset_anim_filename.string() + '\'');
    }
    if (!AsmSaveChestData(dir))
    {
        throw std::runtime_error(std::string("Unable to save chest data to \'") + m_chest_data_filename.string() + '\'');
    }
    if (!AsmSaveDoorData(dir))
    {
        throw std::runtime_error(std::string("Unable to save door data to \'") + m_door_table_data_filename.string() + '\'');
    }
    if (!AsmSaveGfxSwapData(dir))
    {
        throw std::runtime_error(std::string("Unable to save tile swap data to \'") + m_gfxswap_table_data_filename.string() + '\'');
    }
    if (!AsmSaveMiscData(dir))
    {
        throw std::runtime_error(std::string("Unable to save miscellaneous room data to \'") + directory.string() + '\'');
    }
    if (!AsmSaveRoomEffects(dir))
    {
        throw std::runtime_error(std::string("Unable to save room effects to \'") + m_palette_anim_code_filename.string() +
            "\', \'" + m_tile_anim_code_filename.string() + "\' and \'" + RomLabels::Rooms::WARP_PAD_CODE_FILE + '\'');
    }
    if (!AsmSaveRoomMusic(dir))
    {
        throw std::runtime_error(std::string("Unable to save room music to \'") + RomLabels::Rooms::ROOM_MUSIC_CODE_FILE +
            "\' and \'" + RomLabels::Rooms::WARP_PAD_CODE_FILE + '\'');
    }
    if (!AsmSaveRoomPaletteRules(dir))
    {
        throw std::runtime_error(std::string("Unable to save the room palette rules to \'") + RomLabels::Rooms::ROOM_MUSIC_CODE_FILE + '\'');
    }
    if (!AsmSaveGameState(dir))
    {
        throw std::runtime_error(std::string("Unable to save the game state's rules to the code"));
    }
    CommitAllChanges();
    return true;
}

bool RoomData::Save()
{
    return Save(GetBasePath());
}

bool RoomData::HasBeenModified() const
{
    auto entry_pred = [](const auto& e) {return e != nullptr && e->HasSavedDataChanged(); };
    auto pair_pred = [](const auto& e) {return e.second != nullptr && e.second->HasSavedDataChanged(); };
    if (std::any_of(m_animated_ts.begin(), m_animated_ts.end(), pair_pred))
    {
        return true;
    }
    if ((m_animated_ts != m_animated_ts_orig) ||
        (m_animated_ts_by_name != m_animated_ts_by_name_orig) ||
        (m_animated_ts_by_ptr != m_animated_ts_by_ptr_orig))
    {
        return true;
    }
    if (std::any_of(m_blocksets.begin(), m_blocksets.end(), pair_pred))
    {
        return true;
    }
    if ((m_blocksets != m_blocksets_orig) ||
        (m_blocksets_by_name != m_blocksets_by_name_orig))
    {
        return true;
    }
    if (std::any_of(m_lava_palette.begin(), m_lava_palette.end(), entry_pred))
    {
        return true;
    }
    if (m_lava_palette != m_lava_palette_orig)
    {
        return true;
    }
    if (std::any_of(m_maps.begin(), m_maps.end(), pair_pred))
    {
        return true;
    }
    if (m_maps != m_maps_orig)
    {
        return true;
    }
    if (m_map_order != m_map_order_orig)
    {
        return true;
    }
    if (std::any_of(m_room_pals.begin(), m_room_pals.end(), entry_pred))
    {
        return true;
    }
    if (m_room_pals != m_room_pals_orig)
    {
        return true;
    }
    if (std::any_of(m_tilesets.begin(), m_tilesets.end(), pair_pred))
    {
        return true;
    }
    if ((m_tilesets != m_tilesets_orig) ||
        (m_tilesets_by_name != m_tilesets_by_name_orig))
    {
        return true;
    }
    if (std::any_of(m_warp_palette.begin(), m_warp_palette.end(), entry_pred))
    {
        return true;
    }
    if (m_warp_palette != m_warp_palette_orig)
    {
        return true;
    }
    if (entry_pred(m_labrynth_lit_palette) == true)
    {
        return true;
    }
    if (entry_pred(m_intro_font) == true)
    {
        return true;
    }
    if (m_roomlist.size() != m_roomlist_orig.size())
    {
        return true;
    }
    for (std::size_t i = 0; i < m_roomlist.size(); ++i)
    {
        if (m_roomlist[i]->name != m_roomlist_orig[i]->name ||
            *m_roomlist[i] != *m_roomlist_orig[i])
        {
            return true;
        }
    }
    if (m_room_constants != m_room_constants_orig)
    {
        return true;
    }
    if (m_warps != m_warps_orig)
    {
        return true;
    }
    if (m_chests != m_chests_orig)
    {
        return true;
    }
    if (m_doors != m_doors_orig)
    {
        return true;
    }
    if (m_gfxswap_flags != m_gfxswap_flags_orig)
    {
        return true;
    }
    if (m_gfxswap_locked_door_flags != m_gfxswap_locked_door_flags_orig)
    {
        return true;
    }
    if (m_gfxswap_big_tree_flags != m_gfxswap_big_tree_flags_orig)
    {
        return true;
    }
    if (m_gfxswaps != m_gfxswaps_orig)
    {
        return true;
    }
    if (m_shop_list != m_shop_list_orig)
    {
        return true;
    }
    if (m_lifestock_sold_flags != m_lifestock_sold_flags_orig)
    {
        return true;
    }
    if (m_big_tree_list != m_big_tree_list_orig)
    {
        return true;
    }
    if (m_lantern_flag_list != m_lantern_flag_list_orig)
    {
        return true;
    }
    if (m_room_effects != m_room_effects_orig)
    {
        return true;
    }
    if (m_room_music != m_room_music_orig)
    {
        return true;
    }
    if (m_room_palette_rules != m_room_palette_rules_orig)
    {
        return true;
    }
    if (m_game_state_rules != m_game_state_rules_orig || m_new_game_rules != m_new_game_rules_orig)
    {
        return true;
    }
    
    return false;
}

void RoomData::RefreshPendingWrites(const Rom& rom)
{
    DataManager::RefreshPendingWrites(rom);
    if (!RomPrepareInjectMiscWarp(rom))
    {
        throw std::runtime_error(std::string("Unable to prepare misc warps for ROM injection"));
    }
    if (!RomPrepareInjectRoomData(rom))
    {
        throw std::runtime_error(std::string("Unable to prepare room data for ROM injection"));
    }
    if (!RomPrepareInjectMiscPaletteData(rom))
    {
        throw std::runtime_error(std::string("Unable to prepare misc palette data for ROM injection"));
    }
    if (!RomPrepareInjectBlocksetData(rom))
    {
        throw std::runtime_error(std::string("Unable to prepare blockset data for ROM injection"));
    }
    if (!RomPrepareInjectAnimatedTilesetData(rom))
    {
        throw std::runtime_error(std::string("Unable to prepare animated tileset data for ROM injection"));
    }
    if (!RomPrepareInjectTilesetData(rom))
    {
        throw std::runtime_error(std::string("Unable to prepare tileset data for ROM injection"));
    }
    if (!RomPrepareInjectChestData(rom))
    {
        throw std::runtime_error(std::string("Unable to prepare chest data for ROM injection"));
    }
    if (!RomPrepareInjectDoorData(rom))
    {
        throw std::runtime_error(std::string("Unable to prepare door data for ROM injection"));
    }
    if (!RomPrepareInjectGfxSwapData(rom))
    {
        throw std::runtime_error(std::string("Unable to prepare tile swap data for ROM injection"));
    }
    if (!RomPrepareInjectMiscData(rom))
    {
        throw std::runtime_error(std::string("Unable to prepare miscellaneous room data for ROM injection"));
    }
    if (!RomPrepareInjectRoomEffects(rom))
    {
        throw std::runtime_error(std::string("Unable to prepare room effects for ROM injection"));
    }
    if (!RomPrepareInjectRoomMusic(rom))
    {
        throw std::runtime_error(std::string("Unable to prepare room music for ROM injection"));
    }
    if (!RomPrepareInjectRoomPaletteRules(rom))
    {
        throw std::runtime_error(std::string("Unable to prepare the room palette rules for ROM injection"));
    }
    if (!RomPrepareInjectGameState(rom))
    {
        throw std::runtime_error(std::string("Unable to prepare the game state's rules for ROM injection"));
    }
}

std::wstring RoomData::GetTilesetDisplayName(uint8_t index) const
{
    return Labels::Get(Labels::C_TILESETS, index).value_or(StrWPrintf(RomLabels::Tilesets::LABEL_FORMAT_STRING, index + 1));
}

std::wstring RoomData::GetAnimatedTilesetDisplayName(uint8_t tileset, uint8_t index) const
{
    return Labels::Get(Labels::C_ANIM_TILESETS, (tileset << 8) | index).value_or(StrWPrintf(RomLabels::Tilesets::ANIM_LABEL_FORMAT_STRING, tileset + 1, index));
}

std::wstring RoomData::GetRoomPaletteDisplayName(uint8_t index) const
{
    return Labels::Get(Labels::C_ROOM_PALETTES, index).value_or(StrWPrintf(RomLabels::Rooms::ROOM_PAL_NAME, index + 1));
}

std::wstring RoomData::GetBlocksetDisplayName(uint8_t tileset, uint8_t pri, uint8_t sec) const
{
    // C_BLOCKSETS, not C_ANIM_TILESETS: the two categories share the shape of their ids but
    // not their meaning, so reading from the wrong one made blockset labels invisible and
    // let an animation's label surface under a blockset that happened to collide with it.
    return Labels::Get(Labels::C_BLOCKSETS, (tileset << 16) | (pri << 8) | sec).value_or(
        StrWPrintf(RomLabels::Blocksets::BLOCKSET_LABEL, tileset + (pri << 5), sec));
}

std::wstring RoomData::GetRoomDisplayName(uint16_t room) const
{
    return m_roomlist.at(room)->GetDisplayName();
}

std::wstring RoomData::GetMapDisplayName(const std::string& map) const
{
    const auto entry = std::find(m_map_order.cbegin(), m_map_order.cend(), map);
    const int index = entry == m_map_order.cend()
        ? -1
        : static_cast<int>(std::distance(m_map_order.cbegin(), entry));
    return Labels::Get(Labels::C_MAPS, index).value_or(std::wstring(map.cbegin(), map.cend()));
}

std::vector<std::shared_ptr<TilesetEntry>> RoomData::GetTilesets() const
{
    std::vector<std::shared_ptr<TilesetEntry>> retval;
    for (const auto& t : m_tilesets)
    {
        retval.push_back(t.second);
    }
    return retval;
}

std::vector<std::shared_ptr<AnimatedTilesetEntry>> RoomData::GetAnimatedTilesets(const std::string& tileset) const
{
    std::vector<std::shared_ptr<AnimatedTilesetEntry>> retval;
    auto it = m_tilesets_by_name.find(tileset);
    if (it != m_tilesets_by_name.cend())
    {
        uint8_t idx = static_cast<uint8_t>(it->second->GetIndex());
        for (const auto& ts : m_animated_ts)
        {
            if (ts.first.first == idx)
            {
                retval.push_back(ts.second);
            }
        }
    }
    return retval;
}

bool RoomData::HasAnimatedTilesets(const std::string& tileset) const
{
    auto it = m_tilesets_by_name.find(tileset);
    if (it != m_tilesets_by_name.cend())
    {
        uint8_t idx = static_cast<uint8_t>(it->second->GetIndex());
        for (const auto& ts : m_animated_ts)
        {
            if (ts.first.first == idx)
            {
                return true;
            }
        }
    }
    return false;
}

std::shared_ptr<TilesetEntry> RoomData::GetTileset(uint8_t index) const
{
    assert(m_tilesets.find(index) != m_tilesets.cend());
    return m_tilesets.find(index)->second;
}

std::shared_ptr<TilesetEntry> RoomData::GetTileset(const std::string& name) const
{
    assert(m_tilesets_by_name.find(name) != m_tilesets_by_name.cend());
    return m_tilesets_by_name.find(name)->second;
}

std::map<std::string, std::shared_ptr<TilesetEntry>> RoomData::GetAllTilesets() const
{
    std::map<std::string, std::shared_ptr<TilesetEntry>> result;
    for (auto& t : m_tilesets_by_name)
    {
        result.insert(t);
    }
    result.insert({ m_intro_font->GetName(), m_intro_font });
    return result;
}

std::shared_ptr<AnimatedTilesetEntry> RoomData::GetAnimatedTileset(uint8_t tileset, uint8_t idx) const
{
    // Returns nullptr rather than dereferencing an end iterator: the assert alone vanishes
    // in a release build, and callers walking animation slots cannot know which are filled
    // without asking. This doubles as the "does this slot exist?" check.
    const auto anim = m_animated_ts.find({ tileset, idx });
    return anim == m_animated_ts.cend() ? nullptr : anim->second;
}

std::shared_ptr<AnimatedTilesetEntry> RoomData::GetAnimatedTileset(const std::string& name) const
{
    const auto anim = m_animated_ts_by_name.find(name);
    return anim == m_animated_ts_by_name.cend() ? nullptr : anim->second;
}

std::map<std::string, std::shared_ptr<AnimatedTilesetEntry>> RoomData::GetAllAnimatedTilesets() const
{
    std::map<std::string, std::shared_ptr<AnimatedTilesetEntry>> result;
    for (auto& t : m_animated_ts_by_name)
    {
        result.insert(t);
    }
    return result;
}

std::shared_ptr<TilesetEntry> RoomData::GetIntroFont() const
{
    return m_intro_font;
}

std::shared_ptr<PaletteEntry> RoomData::GetRoomPalette(const std::string& name) const
{
    assert(m_room_pals_by_name.find(name) != m_room_pals_by_name.cend());
    return m_room_pals_by_name.find(name)->second;
}

std::shared_ptr<PaletteEntry> RoomData::GetRoomPalette(uint8_t index) const
{
    assert(index < m_room_pals.size());
    return m_room_pals.at(index);
}

const std::vector<std::shared_ptr<PaletteEntry>>& RoomData::GetRoomPalettes() const
{
    return m_room_pals;
}

std::vector<std::shared_ptr<PaletteEntry>> RoomData::GetMiscPalette(const MiscPaletteType& type) const
{
    switch (type)
    {
    case MiscPaletteType::LANTERN:
        return std::vector<std::shared_ptr<PaletteEntry>>({ m_labrynth_lit_palette });
    case MiscPaletteType::LAVA:
        return m_lava_palette;
    case MiscPaletteType::WARP:
        return m_warp_palette;
    default:
        return std::vector<std::shared_ptr<PaletteEntry>>();
    }
}

std::map<std::string, std::shared_ptr<PaletteEntry>> RoomData::GetAllPalettes() const
{
    std::map<std::string, std::shared_ptr<PaletteEntry>> result;
    for (auto& p : m_room_pals_by_name)
    {
        result.insert(p);
    }
    for (auto& p : m_lava_palette)
    {
        result.insert({p->GetName(), p});
    }
    for (auto& p : m_warp_palette)
    {
        result.insert({p->GetName(), p});
    }
    result.insert({ m_labrynth_lit_palette->GetName(), m_labrynth_lit_palette });
    return result;
}

std::shared_ptr<PaletteEntry> RoomData::GetDefaultTilesetPalette(const std::string& name) const
{
    auto p = m_tileset_defaultpal.find(name);
    if (p != m_tileset_defaultpal.cend())
    {
        return p->second;
    }
    else
    {
        return m_room_pals.front();
    }
}

std::shared_ptr<PaletteEntry> RoomData::GetDefaultTilesetPalette(uint8_t index) const
{
    return GetDefaultTilesetPalette(GetTileset(index)->GetName());
}

std::list<std::shared_ptr<PaletteEntry>> RoomData::GetTilesetRecommendedPalettes(const std::string& name) const
{
    auto p = m_tileset_pals.find(name);
    if (p != m_tileset_pals.cend())
    {
        return p->second;
    }
    else
    {
        return std::list<std::shared_ptr<PaletteEntry>>(m_room_pals.cbegin(), m_room_pals.cend());
    }
}

std::list<std::shared_ptr<PaletteEntry>> RoomData::GetTilesetRecommendedPalettes(uint8_t index) const
{
    return GetTilesetRecommendedPalettes(GetTileset(index)->GetName());
}

std::vector<std::shared_ptr<BlocksetEntry>> RoomData::GetBlocksetList(const std::string& tileset) const
{
    std::vector<std::shared_ptr<BlocksetEntry>> retval;
    for (const auto& bs : m_blocksets)
    {
        if (bs.second->GetTileset() == GetTileset(tileset)->GetIndex())
        {
            retval.push_back(bs.second);
        }
    }
    return retval;
}

std::map<std::string, std::shared_ptr<BlocksetEntry>> RoomData::GetAllBlocksets() const
{
    std::map<std::string, std::shared_ptr<BlocksetEntry>> result;
    for (const auto& b : m_blocksets_by_name)
    {
        result.insert(b);
    }
    return result;
}

std::shared_ptr<BlocksetEntry> RoomData::GetBlockset(const std::string& name) const
{
    assert(m_blocksets_by_name.find(name) != m_blocksets_by_name.cend());
    return m_blocksets_by_name.find(name)->second;
}

std::shared_ptr<BlocksetEntry> RoomData::GetBlockset(uint8_t pri, uint8_t sec) const
{
    if (m_blocksets.find({ pri, sec }) == m_blocksets.cend())
    {
        return nullptr;
    }
    return m_blocksets.find({ pri, sec })->second;
}

std::shared_ptr<BlocksetEntry> RoomData::GetBlockset(uint8_t tileset, uint8_t pri, uint8_t sec) const
{
    return GetBlockset(pri << 5 | tileset, sec);
}

std::shared_ptr<BlocksetEntry> RoomData::GetBlockset(const std::string& tileset, uint8_t pri, uint8_t sec) const
{
    return GetBlockset(static_cast<uint8_t>(pri << 5 | GetTileset(tileset)->GetIndex()), sec);
}

const std::vector<std::shared_ptr<Room>>& RoomData::GetRoomlist() const
{
    return m_roomlist;
}

std::size_t RoomData::GetRoomCount() const
{
    return m_roomlist.size();
}

std::shared_ptr<Room> RoomData::GetRoom(uint16_t index) const
{
    assert(index < m_roomlist.size());
    return m_roomlist.at(index);
}

std::shared_ptr<Room> RoomData::GetRoom(const std::string& name) const
{
    // Returns nullptr rather than dereferencing an end iterator, so this doubles as the
    // "is this name taken?" check when adding or renaming a room.
    const auto room = m_roomlist_by_name.find(name);
    return room == m_roomlist_by_name.cend() ? nullptr : room->second;
}

bool RoomData::IsValidRoomName(const std::string& name)
{
    if (name.empty() || std::isdigit(static_cast<unsigned char>(name.front())))
    {
        return false;
    }
    return std::all_of(name.cbegin(), name.cend(), [](const unsigned char c)
    {
        return std::isalnum(c) || c == '_';
    });
}

bool RoomData::RenameRoom(uint16_t index, const std::string& name)
{
    if (index >= m_roomlist.size() || !IsValidRoomName(name))
    {
        return false;
    }

    const auto room = m_roomlist[index];
    const auto existing = m_roomlist_by_name.find(name);
    if (existing != m_roomlist_by_name.cend() && existing->second != room)
    {
        return false;
    }
    if (room->name == name)
    {
        return true;
    }

    const auto old = m_roomlist_by_name.find(room->name);
    if (old != m_roomlist_by_name.cend() && old->second == room)
    {
        m_roomlist_by_name.erase(old);
    }
    room->name = name;
    m_roomlist_by_name[name] = room;
    return true;
}

std::shared_ptr<Room> RoomData::AddRoom(const std::string& map, const std::string& name,
    const std::wstring& display_name, uint8_t tileset, uint8_t room_palette,
    uint8_t pri_blockset, uint8_t sec_blockset, uint8_t room_z_begin,
    uint8_t room_z_end, uint8_t bgm)
{
    if (m_roomlist.size() >= MAX_ROOMS ||
        !IsValidRoomName(name) || m_roomlist_by_name.count(name) != 0 ||
        m_maps.count(map) == 0 ||
        m_tilesets.count(tileset) == 0 ||
        room_palette >= m_room_pals.size() ||
        pri_blockset > 1 || sec_blockset > 7 ||
        room_z_begin > 15 || room_z_end > 15 || bgm > 31)
    {
        return nullptr;
    }
    // A room resolves its blocksets as (primary, 0) and (primary, secondary + 1) - see
    // GetBlocksetsForRoom. Both have to exist, or drawing the room dereferences a null.
    const auto blockset_id = static_cast<uint8_t>(pri_blockset << 5 | tileset);
    if (GetBlockset(blockset_id, 0) == nullptr ||
        GetBlockset(blockset_id, static_cast<uint8_t>(sec_blockset + 1)) == nullptr)
    {
        return nullptr;
    }

    const auto index = static_cast<uint16_t>(m_roomlist.size());
    if (!display_name.empty() && !Labels::Update(Labels::C_ROOMS, index, display_name))
    {
        return nullptr;
    }
    auto room = std::make_shared<Room>(name, map, index, tileset, room_palette,
        pri_blockset, sec_blockset, room_z_begin, room_z_end, bgm);
    m_roomlist.push_back(room);
    m_roomlist_by_name.insert({ name, room });
    return room;
}

bool RoomData::IsRoomListSequential() const
{
    for (std::size_t i = 0; i < m_roomlist.size(); ++i)
    {
        if (m_roomlist[i] == nullptr || m_roomlist[i]->index != i)
        {
            return false;
        }
    }
    return true;
}

void RoomData::RemapRooms(const RoomIndexMap& mapping)
{
    if (!IsValidRoomRenumbering(mapping) || mapping.size() != m_roomlist.size())
    {
        return;
    }

    // Reposition the surviving rooms, then repoint every table that names a room. The
    // mapping is validated, so the survivors land on a contiguous 0..M-1 - no gaps, no
    // collisions.
    std::vector<std::shared_ptr<Room>> reordered(mapping.size() - CountDeletedRooms(mapping));
    for (std::size_t old_index = 0; old_index < m_roomlist.size(); ++old_index)
    {
        if (IsRoomDeleted(mapping, static_cast<uint16_t>(old_index)))
        {
            m_roomlist_by_name.erase(m_roomlist[old_index]->name);
            continue;
        }
        const auto new_index = mapping[old_index];
        reordered[new_index] = m_roomlist[old_index];
        reordered[new_index]->index = new_index;
    }
    m_roomlist.swap(reordered);
    assert(IsRoomListSequential());

    // A constant naming a deleted room is reset to 0 rather than removed. Game code
    // refers to these by name, so dropping the symbol would break the build; pointing it
    // at room 0 keeps the disassembly assembling and leaves an obvious wrong value for
    // the user to fix up.
    for (auto& constant : m_room_constants)
    {
        constant.second = IsRoomDeleted(mapping, constant.second) ? 0 : RemapRoom(mapping, constant.second);
    }
    // The new game's rooms are operands, reset the same way.
    if (m_new_game_rules)
    {
        auto* room = &m_new_game_rules->location.room;
        if (*room < mapping.size())
        {
            *room = IsRoomDeleted(mapping, *room) ? 0 : RemapRoom(mapping, *room);
        }
    }
    m_warps.RemapRooms(mapping);
    m_chests.RemapRooms(mapping);
    m_doors.RemapRooms(mapping);
    m_gfxswaps.RemapRooms(mapping);
    // The tile swap and tree warp flag tables key on the room and repeat it inside each
    // record, so both have to move.
    for (auto* flags : { &m_gfxswap_flags, &m_gfxswap_locked_door_flags })
    {
        for (auto& room : *flags)
        {
            RemapRoomRecords(mapping, room.second, { &TileSwapFlag::room });
        }
        RemapRoomKeys(mapping, *flags);
    }
    RemapRoomRecords(mapping, m_gfxswap_big_tree_flags, { &TreeWarpFlag::room1, &TreeWarpFlag::room2 });
    RemapRoomValues(mapping, m_shop_list);
    RemapRoomValues(mapping, m_big_tree_list);
    RemapRoomKeys(mapping, m_lifestock_sold_flags);
    RemapRoomKeys(mapping, m_lantern_flag_list);
    for (auto* order : { &m_lifestock_sold_flag_order, &m_lantern_flag_order })
    {
        std::vector<uint16_t> remapped;
        for (const uint16_t room : *order)
        {
            if (!IsRoomDeleted(mapping, room))
            {
                remapped.push_back(RemapRoom(mapping, room));
            }
        }
        order->swap(remapped);
    }
    // Each effect follows its room, and is switched off if the room is deleted.
    if (auto& p = m_room_effects.palette_animation)
    {
        if (IsRoomDeleted(mapping, p->room))
        {
            p.reset();
        }
        else
        {
            p->room = RemapRoom(mapping, p->room);
        }
    }
    if (auto& t = m_room_effects.tile_animation_frame_count)
    {
        if (IsRoomDeleted(mapping, t->room))
        {
            t.reset();
        }
        else
        {
            t->room = RemapRoom(mapping, t->room);
        }
    }
    if (auto& n = m_room_effects.nole_warp_pad)
    {
        if (IsRoomDeleted(mapping, n->room))
        {
            n.reset();
        }
        else
        {
            n->room = RemapRoom(mapping, n->room);
        }
    }
}

const std::map<std::string, uint16_t>& RoomData::GetRoomConstants() const
{
    return m_room_constants;
}

std::optional<uint16_t> RoomData::GetRoomConstant(const std::string& name) const
{
    const auto it = m_room_constants.find(name);
    if (it == m_room_constants.cend())
    {
        return std::nullopt;
    }
    return it->second;
}

std::vector<std::string> RoomData::GetRoomConstantsForRoom(uint16_t room) const
{
    std::vector<std::string> names;
    for (const auto& c : m_room_constants)
    {
        if (c.second == room)
        {
            names.push_back(c.first);
        }
    }
    return names;
}

bool RoomData::IsValidRoomConstantName(const std::string& name)
{
    // Assembler symbol rules: no leading digit, alphanumerics and underscores only.
    if (name.empty() || std::isdigit(static_cast<unsigned char>(name.front())))
    {
        return false;
    }
    return std::all_of(name.cbegin(), name.cend(), [](const unsigned char c)
    {
        return std::isalnum(c) || c == '_';
    });
}

bool RoomData::SetRoomConstant(const std::string& name, uint16_t room)
{
    if (!IsValidRoomConstantName(name) || room >= m_roomlist.size())
    {
        return false;
    }
    m_room_constants[name] = room;
    return true;
}

bool RoomData::RenameRoomConstant(const std::string& old_name, const std::string& new_name)
{
    const auto existing = m_room_constants.find(old_name);
    if (existing == m_room_constants.cend() || !IsValidRoomConstantName(new_name))
    {
        return false;
    }
    if (old_name == new_name)
    {
        return true;
    }
    if (m_room_constants.count(new_name) != 0)
    {
        return false;
    }
    const auto room = existing->second;
    m_room_constants.erase(existing);
    m_room_constants[new_name] = room;
    return true;
}

bool RoomData::DeleteRoomConstant(const std::string& name)
{
    return m_room_constants.erase(name) > 0;
}

const std::map<std::string, std::shared_ptr<Tilemap3DEntry>>& RoomData::GetMaps() const
{
    return m_maps;
}

const std::vector<std::string>& RoomData::GetMapOrder() const
{
    return m_map_order;
}

std::shared_ptr<Tilemap3DEntry> RoomData::GetMap(const std::string& name) const
{
    assert(m_maps.find(name) != m_maps.cend());
    return m_maps.find(name)->second;
}

bool RoomData::IsValidMapName(const std::string& name)
{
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

bool RoomData::RenameMap(const std::string& old_name, const std::string& new_name)
{
    const auto old = m_maps.find(old_name);
    if (old == m_maps.cend() || !IsValidMapName(new_name))
    {
        return false;
    }
    const auto existing = m_maps.find(new_name);
    if (existing != m_maps.cend() && existing != old)
    {
        return false;
    }
    if (old_name == new_name)
    {
        return true;
    }

    const auto map = old->second;
    m_maps.erase(old);
    m_maps.emplace(new_name, map);
    map->SetName(new_name);
    const auto order = std::find(m_map_order.begin(), m_map_order.end(), old_name);
    if (order != m_map_order.end())
    {
        *order = new_name;
    }
    for (const auto& room : m_roomlist)
    {
        if (room->map == old_name)
        {
            room->map = new_name;
        }
    }
    return true;
}

std::shared_ptr<Tilemap3DEntry> RoomData::CreateMap(const std::string& name,
    uint8_t width, uint8_t height, uint8_t heightmap_width, uint8_t heightmap_height,
    uint8_t heightmap_left, uint8_t heightmap_top)
{
    if (!IsValidMapName(name) || m_maps.count(name) != 0 ||
        width == 0 || width > 64 || height == 0 || height > 64 ||
        heightmap_width == 0 || heightmap_width > 64 ||
        heightmap_height == 0 || heightmap_height > 64 ||
        heightmap_left > 63 || heightmap_top > 63)
    {
        return nullptr;
    }

    Tilemap3D map;
    map.Resize(width, height);
    map.ResizeHeightmap(heightmap_width, heightmap_height);
    map.SetLeft(heightmap_left);
    map.SetTop(heightmap_top);
    ByteVector bytes(65536);
    const auto length = map.Encode(bytes.data(), bytes.size());
    if (length == 0)
    {
        return nullptr;
    }
    bytes.resize(length);

    std::filesystem::path filename;
    if (!m_map_order.empty())
    {
        const auto existing = m_maps.at(m_map_order.front())->GetFilename();
        filename = existing.parent_path() / (name + existing.extension().string());
    }
    else
    {
        filename = StrPrintf(RomLabels::Rooms::MAP_FILENAME_FORMAT_STRING, name.c_str());
    }
    const auto filename_in_use = [&](const std::filesystem::path& candidate)
    {
        auto normalized = candidate.generic_string();
        std::transform(normalized.begin(), normalized.end(), normalized.begin(), [](const unsigned char c)
        {
            return static_cast<char>(std::tolower(c));
        });
        return std::any_of(m_maps.cbegin(), m_maps.cend(), [&](const auto& existing)
        {
            auto other = existing.second->GetFilename().generic_string();
            std::transform(other.begin(), other.end(), other.begin(), [](const unsigned char c)
            {
                return static_cast<char>(std::tolower(c));
            });
            return other == normalized;
        });
    };
    if (filename_in_use(filename))
    {
        const auto parent = filename.parent_path();
        const auto stem = filename.stem().string();
        const auto extension = filename.extension().string();
        for (unsigned int suffix = 1; filename_in_use(filename); ++suffix)
        {
            filename = parent / (stem + "_" + std::to_string(suffix) + extension);
        }
    }
    const auto entry = Tilemap3DEntry::Create(this, bytes, name, filename);
    m_maps.emplace(name, entry);
    m_map_order.push_back(name);
    return entry;
}

bool RoomData::IsMapReferenced(const std::string& name) const
{
    return std::any_of(m_roomlist.cbegin(), m_roomlist.cend(), [&](const auto& room)
    {
        return room->map == name;
    });
}

bool RoomData::DeleteMap(const std::string& name)
{
    const auto map = m_maps.find(name);
    const auto order = std::find(m_map_order.begin(), m_map_order.end(), name);
    if (map == m_maps.end() || order == m_map_order.end() || IsMapReferenced(name))
    {
        return false;
    }
    const auto index = static_cast<std::size_t>(std::distance(m_map_order.begin(), order));
    if (!Labels::Erase(Labels::C_MAPS, index, m_map_order.size()))
    {
        return false;
    }
    m_map_order.erase(order);
    m_maps.erase(map);
    return true;
}

bool RoomData::ReorderMap(const std::string& name, std::size_t new_index)
{
    const auto current = std::find(m_map_order.begin(), m_map_order.end(), name);
    if (current == m_map_order.end() || new_index >= m_map_order.size())
    {
        return false;
    }
    const auto current_index = static_cast<std::size_t>(std::distance(m_map_order.begin(), current));
    if (current_index == new_index)
    {
        return true;
    }
    if (!Labels::Reorder(Labels::C_MAPS, current_index, new_index, m_map_order.size()))
    {
        return false;
    }
    const auto value = *current;
    m_map_order.erase(current);
    m_map_order.insert(m_map_order.begin() + static_cast<std::ptrdiff_t>(new_index), value);
    return true;
}

std::filesystem::path RoomData::AllocateAssetFilename(const std::string& stem,
    const std::filesystem::path& sibling, const std::string& fallback_format) const
{
    // The stock format strings name their files after the slot number rather than the
    // asset ("tileset%02d.lz77"), so they are no use for a named asset. Following an
    // existing sibling instead keeps new files beside the ones they belong with, whatever
    // layout the project uses; fallback_format is a plain "%s" path for the empty case.
    std::filesystem::path filename = sibling.empty()
        ? std::filesystem::path(StrPrintf(fallback_format, stem.c_str()))
        : sibling.parent_path() / (stem + sibling.extension().string());

    const auto lowered = [](const std::filesystem::path& path)
    {
        auto text = path.generic_string();
        std::transform(text.begin(), text.end(), text.begin(), [](const unsigned char c)
        {
            return static_cast<char>(std::tolower(c));
        });
        return text;
    };
    // Every asset this manager writes shares one output tree, so a clash with any of them
    // would have one Save overwrite another.
    std::set<std::string> taken;
    const auto collect = [&](const auto& entries)
    {
        for (const auto& entry : entries)
        {
            taken.insert(lowered(entry.second->GetFilename()));
        }
    };
    collect(m_tilesets_by_name);
    collect(m_animated_ts_by_name);
    collect(m_blocksets_by_name);
    collect(m_maps);

    if (taken.count(lowered(filename)) != 0)
    {
        const auto parent = filename.parent_path();
        const auto base = filename.stem().string();
        const auto extension = filename.extension().string();
        for (unsigned int suffix = 1; taken.count(lowered(filename)) != 0; ++suffix)
        {
            filename = parent / (base + "_" + std::to_string(suffix) + extension);
        }
    }
    // operator/ joins with a backslash on Windows, which would leave the emitted incbin
    // path mixing separators with the forward slashes every other entry uses.
    return std::filesystem::path(filename.generic_string());
}

namespace
{
// Where a new asset goes when the project has no existing one of its kind to sit beside.
// Named after the asset rather than its slot, unlike the stock RomLabels formats.
const std::string TILESET_NAMED_FILE("assets_packed/graphics/tilesets/%s.lz77");
const std::string ANIM_TILESET_NAMED_FILE("assets_packed/graphics/tilesets/animated/%s.bin");
const std::string BLOCKSET_NAMED_FILE("assets_packed/graphics/blocksets/%s.cbs");
const std::string ROOM_PALETTE_NAMED_FILE("assets_packed/palettes/%s.bin");
}

bool RoomData::IsRoomPaletteUsed(uint8_t index) const
{
    return std::any_of(m_roomlist.cbegin(), m_roomlist.cend(),
        [index](const auto& room) { return room->room_palette == index; });
}

std::vector<uint16_t> RoomData::GetRoomsUsingRoomPalette(uint8_t index) const
{
    std::vector<uint16_t> result;
    for (const auto& room : m_roomlist)
    {
        if (room->room_palette == index)
        {
            result.push_back(room->index);
        }
    }
    return result;
}

std::optional<uint8_t> RoomData::AddRoomPalette()
{
    if (m_room_pals.size() >= MAX_ROOM_PALETTES)
    {
        return std::nullopt;
    }
    // A fresh, unique asm name in the stock style; the display label is edited separately.
    std::string name = StrPrintf(RomLabels::Rooms::ROOM_PAL_NAME, m_room_pals.size() + 1);
    for (unsigned int suffix = 1; m_room_pals_by_name.count(name) != 0; ++suffix)
    {
        name = StrPrintf(RomLabels::Rooms::ROOM_PAL_NAME, m_room_pals.size() + 1) + "_" + std::to_string(suffix);
    }
    const auto sibling = m_room_pals.empty() ? std::filesystem::path() : m_room_pals.front()->GetFilename();
    const auto bytes = Palette(name, Palette::Type::ROOM).GetBytes();
    const auto entry = PaletteEntry::Create(this, bytes, name,
        AllocateAssetFilename(name, sibling, ROOM_PALETTE_NAMED_FILE), Palette::Type::ROOM);
    const auto index = static_cast<uint8_t>(m_room_pals.size());
    entry->SetIndex(index);
    m_room_pals.push_back(entry);
    m_room_pals_by_name.insert({ name, entry });
    return index;
}

bool RoomData::DeleteRoomPalette(uint8_t index)
{
    if (index >= m_room_pals.size() || m_room_pals.size() <= 1 || IsRoomPaletteUsed(index))
    {
        return false;
    }
    m_room_pals_by_name.erase(m_room_pals[index]->GetName());
    m_room_pals.erase(m_room_pals.begin() + index);

    // Pull the higher slots down so the numbering stays dense, and move every room that pointed
    // above the hole down with them so it still draws the same palette.
    std::map<int, int> label_map;
    label_map.emplace(index, -1);
    for (std::size_t slot = index; slot < m_room_pals.size(); ++slot)
    {
        m_room_pals[slot]->SetIndex(static_cast<int>(slot));
        label_map.emplace(static_cast<int>(slot) + 1, static_cast<int>(slot));
    }
    for (const auto& room : m_roomlist)
    {
        if (room->room_palette > index)
        {
            room->room_palette = static_cast<uint8_t>(room->room_palette - 1);
        }
    }
    Labels::Remap(Labels::C_ROOM_PALETTES, label_map);
    return true;
}

bool RoomData::SwapRoomPalettes(uint8_t a, uint8_t b)
{
    if (a >= m_room_pals.size() || b >= m_room_pals.size())
    {
        return false;
    }
    if (a == b)
    {
        return true;
    }
    // Swap the colours in place so both entries keep their slot - every room's room_palette byte
    // still resolves to the same index - then swap the display labels so the palette the user
    // moved carries its name to its new row.
    std::swap(*m_room_pals[a]->GetData(), *m_room_pals[b]->GetData());
    Labels::Remap(Labels::C_ROOM_PALETTES, { { a, b }, { b, a } });
    return true;
}

bool RoomData::IsValidTilesetName(const std::string& name)
{
    // Asm labels, so the same character rules the map names follow.
    return IsValidMapName(name);
}

bool RoomData::IsAssetNameInUse(const std::string& name) const
{
    return m_tilesets_by_name.count(name) != 0 ||
        m_animated_ts_by_name.count(name) != 0 ||
        m_blocksets_by_name.count(name) != 0 ||
        (m_intro_font && m_intro_font->GetName() == name);
}

std::shared_ptr<TilesetEntry> RoomData::AddTileset(const std::string& name, std::size_t tile_count)
{
    if (!IsValidTilesetName(name) || IsAssetNameInUse(name) ||
        tile_count == 0 || tile_count > MAX_TILESET_TILES ||
        m_tilesets.size() >= MAX_TILESETS)
    {
        return nullptr;
    }
    // Slots are dense, so the next one is one past the highest in use. Appending rather
    // than filling a gap keeps every existing tileset at the index its rooms already name.
    const auto index = m_tilesets.empty()
        ? 0u : static_cast<unsigned int>(m_tilesets.rbegin()->first) + 1u;
    if (index >= MAX_TILESETS)
    {
        return nullptr;
    }

    // Built from a zeroed byte buffer rather than with Resize(), which only grows the tile
    // vector and leaves each new tile's pixels empty - SetBits is what sizes them.
    Tileset tiles(ByteVector(tile_count * Tileset().GetTileSizeBytes(), 0), false);
    const auto bytes = tiles.GetBits(true);
    if (bytes.empty())
    {
        return nullptr;
    }
    const auto sibling = m_tilesets.empty()
        ? std::filesystem::path() : m_tilesets.begin()->second->GetFilename();
    const auto entry = TilesetEntry::Create(this, bytes, name,
        AllocateAssetFilename(name, sibling, TILESET_NAMED_FILE), true);
    entry->SetIndex(static_cast<int>(index));

    // A room resolves its blocksets as (primary, 0) and (primary, secondary + 1), so the
    // tileset is unusable until both exist - see GetBlocksetsForRoom and AddRoom.
    const auto blockset_key = static_cast<uint8_t>(index);
    const auto blockset_bytes = MakeBlankBlockset(1);
    if (blockset_bytes.empty())
    {
        return nullptr;
    }
    const auto blockset_sibling = m_blocksets_by_name.empty()
        ? std::filesystem::path() : m_blocksets_by_name.begin()->second->GetFilename();
    for (uint8_t sec = 0; sec < 2; ++sec)
    {
        // Named after the tileset rather than built from its slot number: the stock labels
        // ("BT18_00") count tilesets from one, so a slot-derived name for a newly appended
        // tileset lands on the label the previous tileset already owns. These are only asm
        // labels, so following the name avoids the whole numbering question.
        auto blockset_name = StrPrintf("%s_%02d", name.c_str(), sec);
        for (unsigned int suffix = 1; IsAssetNameInUse(blockset_name); ++suffix)
        {
            blockset_name = StrPrintf("%s_%02d_%u", name.c_str(), sec, suffix);
        }
        const auto blockset = BlocksetEntry::Create(this, blockset_bytes, blockset_name,
            AllocateAssetFilename(blockset_name, blockset_sibling, BLOCKSET_NAMED_FILE));
        blockset->SetIndex({ blockset_key, sec });
        m_blocksets_by_name.insert({ blockset_name, blockset });
        m_blocksets.insert({ { blockset_key, sec }, blockset });
    }

    m_tilesets_by_name.insert({ name, entry });
    m_tilesets.insert({ static_cast<uint8_t>(index), entry });
    UpdateTilesetRecommendedPalettes();
    ResetTilesetDefaultPalettes();
    return entry;
}

bool RoomData::RenameTileset(const std::string& old_name, const std::string& new_name)
{
    const auto old = m_tilesets_by_name.find(old_name);
    if (old == m_tilesets_by_name.cend() || !IsValidTilesetName(new_name))
    {
        return false;
    }
    if (old_name == new_name)
    {
        return true;
    }
    if (IsAssetNameInUse(new_name))
    {
        return false;
    }
    const auto entry = old->second;
    m_tilesets_by_name.erase(old);
    m_tilesets_by_name.emplace(new_name, entry);
    entry->SetName(new_name);
    return true;
}

bool RoomData::RenameAnimatedTileset(const std::string& old_name, const std::string& new_name)
{
    const auto old = m_animated_ts_by_name.find(old_name);
    if (old == m_animated_ts_by_name.cend() || !IsValidTilesetName(new_name))
    {
        return false;
    }
    if (old_name == new_name)
    {
        return true;
    }
    if (IsAssetNameInUse(new_name))
    {
        return false;
    }
    const auto entry = old->second;
    m_animated_ts_by_name.erase(old);
    m_animated_ts_by_name.emplace(new_name, entry);
    entry->SetName(new_name);
    return true;
}

std::size_t RoomData::TilesetReferences::Total() const
{
    return rooms + blocksets + animated_tilesets;
}

RoomData::TilesetReferences RoomData::CountTilesetReferences(uint8_t index) const
{
    TilesetReferences refs;
    refs.rooms = static_cast<std::size_t>(std::count_if(m_roomlist.cbegin(), m_roomlist.cend(),
        [&](const auto& room) { return room->tileset == index; }));
    refs.blocksets = static_cast<std::size_t>(std::count_if(m_blocksets.cbegin(), m_blocksets.cend(),
        [&](const auto& blockset) { return (blockset.first.first & 0x1F) == index; }));
    refs.animated_tilesets = static_cast<std::size_t>(std::count_if(m_animated_ts.cbegin(), m_animated_ts.cend(),
        [&](const auto& anim) { return anim.first.first == index; }));
    return refs;
}

bool RoomData::IsTilesetUsedByRooms(uint8_t index) const
{
    return std::any_of(m_roomlist.cbegin(), m_roomlist.cend(),
        [&](const auto& room) { return room->tileset == index; });
}

void RoomData::RemapTilesets(const std::map<uint8_t, int>& mapping, bool remap_room_tilesets)
{
    const auto remapped = [&](uint8_t tileset)
    {
        const auto entry = mapping.find(tileset);
        return entry == mapping.cend() ? static_cast<int>(tileset) : entry->second;
    };

    if (remap_room_tilesets)
    {
        for (const auto& room : m_roomlist)
        {
            const auto updated = remapped(room->tileset);
            if (updated >= 0)
            {
                room->tileset = static_cast<uint8_t>(updated);
            }
        }
    }

    // Rebuilt wholesale rather than edited in place: the mapping is a permutation, so an
    // in-place pass would collide with keys it has not visited yet.
    std::map<uint8_t, std::shared_ptr<TilesetEntry>> tilesets;
    for (const auto& tileset : m_tilesets)
    {
        const auto updated = remapped(tileset.first);
        if (updated >= 0)
        {
            tileset.second->SetIndex(updated);
            tilesets.emplace(static_cast<uint8_t>(updated), tileset.second);
        }
    }
    m_tilesets = tilesets;

    std::map<std::pair<uint8_t, uint8_t>, std::shared_ptr<BlocksetEntry>> blocksets;
    for (const auto& blockset : m_blocksets)
    {
        const auto updated = remapped(static_cast<uint8_t>(blockset.first.first & 0x1F));
        if (updated >= 0)
        {
            const auto key = std::make_pair(
                static_cast<uint8_t>((blockset.first.first & 0xE0) | updated), blockset.first.second);
            blockset.second->SetIndex(key);
            blocksets.emplace(key, blockset.second);
        }
    }
    m_blocksets = blocksets;

    std::map<std::pair<uint8_t, uint8_t>, std::shared_ptr<AnimatedTilesetEntry>> anims;
    for (const auto& anim : m_animated_ts)
    {
        const auto updated = remapped(anim.first.first);
        if (updated >= 0)
        {
            anim.second->GetData()->SetBaseTileset(static_cast<uint8_t>(updated));
            anim.second->SetIndex(static_cast<uint8_t>(updated), anim.first.second);
            anims.emplace(std::make_pair(static_cast<uint8_t>(updated), anim.first.second), anim.second);
        }
    }
    m_animated_ts = anims;

    // The display-name categories key off the same numbers, animated tilesets and
    // blocksets through composite ids that embed the tileset in their high bits.
    std::map<int, int> tileset_labels;
    std::map<int, int> anim_labels;
    std::map<int, int> blockset_labels;
    for (const auto& entry : mapping)
    {
        tileset_labels.emplace(entry.first, entry.second);
        for (unsigned int anim = 0; anim < MAX_ANIMS_PER_TILESET; ++anim)
        {
            anim_labels.emplace((entry.first << 8) | anim,
                entry.second < 0 ? -1 : ((entry.second << 8) | static_cast<int>(anim)));
        }
        for (unsigned int pri = 0; pri < 2; ++pri)
        {
            for (unsigned int sec = 0; sec < 32; ++sec)
            {
                blockset_labels.emplace((entry.first << 16) | (pri << 8) | sec,
                    entry.second < 0 ? -1
                        : ((entry.second << 16) | static_cast<int>(pri << 8) | static_cast<int>(sec)));
            }
        }
    }
    Labels::Remap(Labels::C_TILESETS, tileset_labels);
    Labels::Remap(Labels::C_ANIM_TILESETS, anim_labels);
    Labels::Remap(Labels::C_BLOCKSETS, blockset_labels);

    UpdateTilesetRecommendedPalettes();
    ResetTilesetDefaultPalettes();
}

bool RoomData::SwapTilesets(uint8_t a, uint8_t b)
{
    if (m_tilesets.count(a) == 0 || m_tilesets.count(b) == 0)
    {
        return false;
    }
    if (a == b)
    {
        return true;
    }
    // A two-way mapping re-keys everything held under a and b (tileset, its animated tilesets,
    // its blocksets and their labels) but, with room references left alone, the swapped content
    // stays put under the same room fields - so the two tilesets change places in every room.
    std::map<uint8_t, int> mapping;
    mapping.emplace(a, static_cast<int>(b));
    mapping.emplace(b, static_cast<int>(a));
    RemapTilesets(mapping, false);
    return true;
}

bool RoomData::DeleteTileset(uint8_t index)
{
    if (m_tilesets.count(index) == 0 || m_tilesets.size() <= 1 || IsTilesetUsedByRooms(index))
    {
        return false;
    }
    const auto entry = m_tilesets.at(index);

    for (auto it = m_animated_ts.begin(); it != m_animated_ts.end();)
    {
        if (it->first.first == index)
        {
            m_animated_ts_by_name.erase(it->second->GetName());
            m_animated_ts_by_ptr.erase(it->second->GetPointerName());
            it = m_animated_ts.erase(it);
        }
        else
        {
            ++it;
        }
    }
    for (auto it = m_blocksets.begin(); it != m_blocksets.end();)
    {
        if ((it->first.first & 0x1F) == index)
        {
            m_blocksets_by_name.erase(it->second->GetName());
            it = m_blocksets.erase(it);
        }
        else
        {
            ++it;
        }
    }
    m_tilesets_by_name.erase(entry->GetName());
    m_tilesets.erase(index);

    // Pull the higher slots down so the numbering stays dense: the game reads the pointer
    // table by index, so a hole would be loaded as a real tileset.
    std::map<uint8_t, int> mapping;
    mapping.emplace(index, -1);
    for (uint8_t slot = static_cast<uint8_t>(index + 1); slot < MAX_TILESETS; ++slot)
    {
        mapping.emplace(slot, static_cast<int>(slot) - 1);
    }
    RemapTilesets(mapping);
    return true;
}

std::shared_ptr<AnimatedTilesetEntry> RoomData::AddAnimatedTileset(uint8_t tileset, const std::string& name,
    uint16_t base, uint16_t frame_size_bytes, uint8_t speed, uint8_t frames)
{
    if (m_tilesets.count(tileset) == 0 || !IsValidTilesetName(name) || IsAssetNameInUse(name) ||
        frames == 0 || frame_size_bytes == 0 || frame_size_bytes % 2 != 0)
    {
        return nullptr;
    }
    const auto used = static_cast<std::size_t>(std::count_if(m_animated_ts.cbegin(), m_animated_ts.cend(),
        [&](const auto& anim) { return anim.first.first == tileset; }));
    if (used >= MAX_ANIMS_PER_TILESET)
    {
        return nullptr;
    }
    // Allocate the graphics in bytes. The animation table stores the DMA
    // length in 16-bit words, so convert only when creating the entry.
    const auto frame_words = static_cast<uint16_t>(frame_size_bytes / 2);
    const auto tile_size = Tileset().GetTileSizeBytes();
    if (tile_size == 0)
    {
        return nullptr;
    }
    const auto total_bytes = static_cast<std::size_t>(frame_size_bytes) * frames;
    const auto tile_count = (total_bytes + tile_size - 1) / tile_size;
    if (tile_count == 0 || tile_count > MAX_TILESET_TILES)
    {
        return nullptr;
    }
    // Animated tilesets are stored uncompressed, so the blank graphics are just zeroed
    // pixel data - AnimatedTilesetEntry::Deserialise reads the bytes back as they are.
    const ByteVector bytes(tile_count * tile_size, 0);

    const auto slot = static_cast<uint8_t>(used);
    auto pointer_name = name + "Ptr";
    for (unsigned int suffix = 1; m_animated_ts_by_ptr.count(pointer_name) != 0; ++suffix)
    {
        pointer_name = name + "Ptr" + std::to_string(suffix);
    }
    const auto sibling = m_animated_ts_by_name.empty()
        ? std::filesystem::path() : m_animated_ts_by_name.begin()->second->GetFilename();
    const auto entry = AnimatedTilesetEntry::Create(this, bytes, name,
        AllocateAssetFilename(name, sibling, ANIM_TILESET_NAMED_FILE),
        base, frame_words, speed, frames, tileset);
    entry->SetPointerName(pointer_name);
    entry->SetIndex(tileset, slot);
    m_animated_ts_by_name.insert({ name, entry });
    m_animated_ts_by_ptr.insert({ pointer_name, entry });
    m_animated_ts.insert({ { tileset, slot }, entry });
    UpdateTilesetRecommendedPalettes();
    return entry;
}

bool RoomData::DeleteAnimatedTileset(uint8_t tileset, uint8_t index)
{
    const auto entry = m_animated_ts.find({ tileset, index });
    if (entry == m_animated_ts.cend())
    {
        return false;
    }
    m_animated_ts_by_name.erase(entry->second->GetName());
    m_animated_ts_by_ptr.erase(entry->second->GetPointerName());
    m_animated_ts.erase(entry);
    // Animation slots are read in order, so close the gap rather than leaving slot 1
    // occupied while slot 0 is empty.
    std::map<std::pair<uint8_t, uint8_t>, std::shared_ptr<AnimatedTilesetEntry>> anims;
    std::map<int, int> labels;
    uint8_t slot = 0;
    for (const auto& anim : m_animated_ts)
    {
        auto key = anim.first;
        if (key.first == tileset)
        {
            labels.emplace((tileset << 8) | key.second, (tileset << 8) | slot);
            key.second = slot++;
            anim.second->SetIndex(tileset, key.second);
        }
        anims.emplace(key, anim.second);
    }
    labels.emplace((tileset << 8) | index, -1);
    m_animated_ts = anims;
    Labels::Remap(Labels::C_ANIM_TILESETS, labels);
    return true;
}

ByteVector RoomData::MakeBlankBlockset(std::size_t block_count) const
{
    const Blockset blank(block_count);
    ByteVector bytes(65536);
    const auto length = BlocksetCmp::Encode(blank, bytes.data(), bytes.size());
    if (length == 0)
    {
        return ByteVector();
    }
    bytes.resize(length);
    return bytes;
}

bool RoomData::HasBlocksetGroup(uint8_t tileset, uint8_t primary) const
{
    if (primary >= MAX_PRIMARY_SETS)
    {
        return false;
    }
    const auto key = static_cast<uint8_t>(primary << 5 | (tileset & 0x1F));
    return m_blocksets.count({ key, 0 }) != 0;
}

std::vector<std::shared_ptr<BlocksetEntry>> RoomData::GetBlocksetGroup(uint8_t tileset, uint8_t primary) const
{
    std::vector<std::shared_ptr<BlocksetEntry>> group;
    if (primary >= MAX_PRIMARY_SETS)
    {
        return group;
    }
    const auto key = static_cast<uint8_t>(primary << 5 | (tileset & 0x1F));
    // m_blocksets is ordered by (primary key, slot), so the group comes out base first.
    for (const auto& blockset : m_blocksets)
    {
        if (blockset.first.first == key)
        {
            group.push_back(blockset.second);
        }
    }
    return group;
}

std::vector<uint16_t> RoomData::GetRoomsUsingBlockset(uint8_t tileset, uint8_t primary, uint8_t sec) const
{
    std::vector<uint16_t> rooms;
    for (std::size_t i = 0; i < m_roomlist.size(); ++i)
    {
        const auto& room = m_roomlist[i];
        if (room->tileset != (tileset & 0x1F) || room->pri_blockset != primary)
        {
            continue;
        }
        // Every room in the group draws the base; only some select any given alternate.
        if (sec == 0 || room->sec_blockset + 1 == sec)
        {
            rooms.push_back(static_cast<uint16_t>(i));
        }
    }
    return rooms;
}

std::shared_ptr<BlocksetEntry> RoomData::AddBlocksetGroup(uint8_t tileset, uint8_t primary,
    const std::string& name, std::size_t block_count)
{
    if (primary >= MAX_PRIMARY_SETS || m_tilesets.count(tileset) == 0 ||
        HasBlocksetGroup(tileset, primary) ||
        !IsValidTilesetName(name) || IsAssetNameInUse(name) ||
        block_count == 0 || block_count > MAX_COMBINED_BLOCKS)
    {
        return nullptr;
    }
    const auto bytes = MakeBlankBlockset(block_count);
    if (bytes.empty())
    {
        return nullptr;
    }
    const auto key = std::make_pair(static_cast<uint8_t>(primary << 5 | (tileset & 0x1F)),
        static_cast<uint8_t>(0));
    const auto sibling = m_blocksets_by_name.empty()
        ? std::filesystem::path() : m_blocksets_by_name.begin()->second->GetFilename();
    const auto entry = BlocksetEntry::Create(this, bytes, name,
        AllocateAssetFilename(name, sibling, BLOCKSET_NAMED_FILE));
    entry->SetIndex(key);
    m_blocksets_by_name.insert({ name, entry });
    m_blocksets.insert({ key, entry });
    return entry;
}

std::shared_ptr<BlocksetEntry> RoomData::AddBlockset(uint8_t tileset, uint8_t primary,
    const std::string& name, std::size_t block_count)
{
    if (!HasBlocksetGroup(tileset, primary) ||
        !IsValidTilesetName(name) || IsAssetNameInUse(name) ||
        block_count == 0 || block_count > MAX_COMBINED_BLOCKS)
    {
        return nullptr;
    }
    const auto group = GetBlocksetGroup(tileset, primary);
    if (group.size() >= MAX_BLOCKSETS_PER_GROUP)
    {
        return nullptr;
    }
    const auto bytes = MakeBlankBlockset(block_count);
    if (bytes.empty())
    {
        return nullptr;
    }
    // Slots are dense within a group - the game indexes straight into the pointer list -
    // so the new alternate goes on the end.
    const auto key = std::make_pair(static_cast<uint8_t>(primary << 5 | (tileset & 0x1F)),
        static_cast<uint8_t>(group.size()));
    // Guarded rather than assumed: HasBlocksetGroup means one exists today, but a caller
    // reaching here with an empty map would dereference the end iterator.
    const auto sibling = m_blocksets_by_name.empty()
        ? std::filesystem::path() : m_blocksets_by_name.begin()->second->GetFilename();
    const auto entry = BlocksetEntry::Create(this, bytes, name,
        AllocateAssetFilename(name, sibling, BLOCKSET_NAMED_FILE));
    entry->SetIndex(key);
    m_blocksets_by_name.insert({ name, entry });
    m_blocksets.insert({ key, entry });
    return entry;
}

bool RoomData::RenameBlockset(const std::string& old_name, const std::string& new_name)
{
    const auto old = m_blocksets_by_name.find(old_name);
    if (old == m_blocksets_by_name.cend() || !IsValidTilesetName(new_name))
    {
        return false;
    }
    if (old_name == new_name)
    {
        return true;
    }
    if (IsAssetNameInUse(new_name))
    {
        return false;
    }
    const auto entry = old->second;
    m_blocksets_by_name.erase(old);
    m_blocksets_by_name.emplace(new_name, entry);
    entry->SetName(new_name);
    return true;
}

void RoomData::RemapBlocksets(uint8_t tileset, uint8_t primary, const std::map<uint8_t, int>& mapping,
    bool remap_room_blocksets)
{
    const auto key = static_cast<uint8_t>(primary << 5 | (tileset & 0x1F));
    const auto remapped = [&](uint8_t sec)
    {
        const auto entry = mapping.find(sec);
        return entry == mapping.cend() ? static_cast<int>(sec) : entry->second;
    };

    // Rebuilt wholesale rather than edited in place: the mapping is a permutation, so an
    // in-place pass would collide with keys it has not visited yet.
    std::map<std::pair<uint8_t, uint8_t>, std::shared_ptr<BlocksetEntry>> blocksets;
    for (const auto& blockset : m_blocksets)
    {
        if (blockset.first.first != key)
        {
            blocksets.emplace(blockset.first, blockset.second);
            continue;
        }
        const auto updated = remapped(blockset.first.second);
        if (updated >= 0)
        {
            const auto moved = std::make_pair(key, static_cast<uint8_t>(updated));
            blockset.second->SetIndex(moved);
            blocksets.emplace(moved, blockset.second);
        }
    }
    m_blocksets = blocksets;

    // A room stores the alternate it selects one lower than the slot it lives in.
    if (remap_room_blocksets)
    {
        for (const auto& room : m_roomlist)
        {
            if (room->tileset != (tileset & 0x1F) || room->pri_blockset != primary)
            {
                continue;
            }
            const auto updated = remapped(static_cast<uint8_t>(room->sec_blockset + 1));
            if (updated > 0)
            {
                room->sec_blockset = static_cast<uint8_t>(updated - 1);
            }
        }
    }

    std::map<int, int> labels;
    for (const auto& entry : mapping)
    {
        labels.emplace((tileset << 16) | (primary << 8) | entry.first,
            entry.second < 0 ? -1 : ((tileset << 16) | (primary << 8) | entry.second));
    }
    Labels::Remap(Labels::C_BLOCKSETS, labels);
}

bool RoomData::SwapBlockset(uint8_t tileset, uint8_t primary, uint8_t sec_a, uint8_t sec_b)
{
    const auto group = GetBlocksetGroup(tileset, primary);
    // Slot zero is the base every room in the group draws, not one of the alternates, so
    // it has no meaningful position to swap to or from.
    if (sec_a == 0 || sec_b == 0 ||
        sec_a >= group.size() || sec_b >= group.size())
    {
        return false;
    }
    if (sec_a == sec_b)
    {
        return true;
    }
    // A two-way mapping swaps the two alternates' content; with room references left alone the
    // rooms keep their sec_blockset, so the two alternates change places in the rooms selecting
    // them.
    std::map<uint8_t, int> mapping;
    mapping.emplace(sec_a, static_cast<int>(sec_b));
    mapping.emplace(sec_b, static_cast<int>(sec_a));
    RemapBlocksets(tileset, primary, mapping, false);
    return true;
}

bool RoomData::DeleteBlockset(uint8_t tileset, uint8_t primary, uint8_t sec)
{
    const auto group = GetBlocksetGroup(tileset, primary);
    if (sec == 0 || sec >= group.size())
    {
        return false;
    }
    if (!GetRoomsUsingBlockset(tileset, primary, sec).empty())
    {
        return false;
    }
    const auto key = static_cast<uint8_t>(primary << 5 | (tileset & 0x1F));
    const auto entry = m_blocksets.find({ key, sec });
    if (entry == m_blocksets.cend())
    {
        return false;
    }
    m_blocksets_by_name.erase(entry->second->GetName());
    m_blocksets.erase(entry);

    // Pull the higher slots down so the numbering stays dense: the game indexes the
    // pointer list directly, so a hole would be read as a real blockset.
    std::map<uint8_t, int> mapping;
    mapping.emplace(sec, -1);
    for (uint8_t slot = static_cast<uint8_t>(sec + 1); slot < group.size(); ++slot)
    {
        mapping.emplace(slot, static_cast<int>(slot) - 1);
    }
    RemapBlocksets(tileset, primary, mapping);
    return true;
}

bool RoomData::DeleteBlocksetGroup(uint8_t tileset, uint8_t primary)
{
    if (!HasBlocksetGroup(tileset, primary))
    {
        return false;
    }
    // Every room in the group draws its base, so there is no way to remove it from under
    // them - unlike an alternate, there is nothing else for them to fall back to.
    if (!GetRoomsUsingBlockset(tileset, primary, 0).empty())
    {
        return false;
    }
    const auto key = static_cast<uint8_t>(primary << 5 | (tileset & 0x1F));
    std::map<int, int> labels;
    for (auto it = m_blocksets.begin(); it != m_blocksets.end();)
    {
        if (it->first.first == key)
        {
            labels.emplace((tileset << 16) | (primary << 8) | it->first.second, -1);
            m_blocksets_by_name.erase(it->second->GetName());
            it = m_blocksets.erase(it);
        }
        else
        {
            ++it;
        }
    }
    Labels::Remap(Labels::C_BLOCKSETS, labels);
    return true;
}

std::shared_ptr<PaletteEntry> RoomData::GetPaletteForRoom(const std::string& name) const
{
    auto rm = GetRoom(name);
    return GetRoomPalette(rm->room_palette);
}

std::shared_ptr<PaletteEntry> RoomData::GetPaletteForRoom(uint16_t roomnum) const
{
    auto rm = GetRoom(roomnum);
    return GetRoomPalette(rm->room_palette);
}

std::shared_ptr<TilesetEntry> RoomData::GetTilesetForRoom(const std::string& name) const
{
    auto rm = GetRoom(name);
    return GetTileset(rm->tileset);
}

std::shared_ptr<TilesetEntry> RoomData::GetTilesetForRoom(uint16_t roomnum) const
{
    auto rm = GetRoom(roomnum);
    return GetTileset(rm->tileset);
}

std::list<std::shared_ptr<BlocksetEntry>> RoomData::GetBlocksetsForRoom(const std::string& name) const
{
    std::list<std::shared_ptr<BlocksetEntry>> retval;
    auto rm = GetRoom(name);
    retval.push_back(GetBlockset(rm->GetBlocksetId(), 0));
    retval.push_back(GetBlockset(rm->GetBlocksetId(), rm->sec_blockset + 1));
    return retval;
}

std::list<std::shared_ptr<BlocksetEntry>> RoomData::GetBlocksetsForRoom(uint16_t roomnum) const
{
    auto rm = GetRoom(roomnum);
    return GetBlocksetsForRoom(rm->name);
}

std::shared_ptr<Blockset> RoomData::GetCombinedBlocksetForRoom(const std::string& name) const
{
    auto blockset = std::make_shared<Blockset>();
    for (const auto& b : GetBlocksetsForRoom(name))
    {
        blockset->insert(blockset->end(), b->GetData()->cbegin(), b->GetData()->cend());
    }
    return blockset;
}

std::shared_ptr<Blockset> RoomData::GetCombinedBlocksetForRoom(uint16_t roomnum) const
{
    auto blockset = std::make_shared<Blockset>();
    for (const auto& b : GetBlocksetsForRoom(roomnum))
    {
        blockset->insert(blockset->end(), b->GetData()->cbegin(), b->GetData()->cend());
    }
    return blockset;
}

std::shared_ptr<Tilemap3DEntry> RoomData::GetMapForRoom(const std::string& name) const
{
    auto rm = GetRoom(name);
    return GetMap(rm->map);
}

std::shared_ptr<Tilemap3DEntry> RoomData::GetMapForRoom(uint16_t roomnum) const
{
    auto rm = GetRoom(roomnum);
    return GetMap(rm->map);
}

std::vector<uint8_t> RoomData::GetChestsForRoom(uint16_t roomnum) const
{
    return m_chests.GetChestsForRoom(roomnum);
}

std::pair<std::vector<uint8_t>, std::vector<uint8_t>> RoomData::GetChestTable() const
{
    return m_chests.GetData(static_cast<int>(GetRoomCount()));
}

int RoomData::GetChestFlagBaseForRoom(uint16_t roomnum) const
{
    return m_chests.GetChestFlagBaseForRoom(roomnum);
}

uint8_t RoomData::GetChestContentsFromFlag(int flag)
{
    return m_chests.GetChestItemFromFlagID(flag);
}

void RoomData::SetChestsForRoom(uint16_t roomnum, const std::vector<uint8_t>& chests)
{
    m_chests.SetRoomChests(roomnum, chests);
}

bool RoomData::GetNoChestFlagForRoom(uint16_t roomnum) const
{
    return m_chests.RoomHasNoChestsSet(roomnum);
}

void RoomData::SetNoChestFlagForRoom(uint16_t roomnum, bool flag)
{
    if (flag)
    {
        m_chests.SetRoomNoChestsFlag(roomnum);
    }
    else
    {
        m_chests.ClearRoomNoChestsFlag(roomnum);
    }
}

bool RoomData::CleanupChests(const GameData& g)
{
    return m_chests.CleanupRoomChests(g);
}

std::vector<WarpList::Warp> RoomData::GetWarpsForRoom(uint16_t roomnum)
{
    return m_warps.GetWarpsForRoom(roomnum);
}

void RoomData::SetWarpsForRoom(uint16_t roomnum, const std::vector<WarpList::Warp>& warps)
{
    m_warps.UpdateWarpsForRoom(roomnum, warps);
}

bool RoomData::HasFallDestination(uint16_t room) const
{
    return m_warps.HasFallDestination(room);
}

uint16_t RoomData::GetFallDestination(uint16_t room) const
{
    return m_warps.GetFallDestination(room);
}

void RoomData::SetHasFallDestination(uint16_t room, bool enabled)
{
    m_warps.SetHasFallDestination(room, enabled);
}

void RoomData::SetFallDestination(uint16_t room, uint16_t dest)
{
    m_warps.SetFallDestination(room, dest);
}

bool RoomData::HasClimbDestination(uint16_t room) const
{
    return m_warps.HasClimbDestination(room);
}

uint16_t RoomData::GetClimbDestination(uint16_t room) const
{
    return m_warps.GetClimbDestination(room);
}

void RoomData::SetHasClimbDestination(uint16_t room, bool enabled)
{
    m_warps.SetHasClimbDestination(room, enabled);
}

void RoomData::SetClimbDestination(uint16_t room, uint16_t dest)
{
    return m_warps.SetClimbDestination(room, dest);
}

std::vector<WarpList::Transition> RoomData::GetTransitions(uint16_t room) const
{
    return m_warps.GetAllTransitionsForRoom(room);
}

std::vector<WarpList::Transition> RoomData::GetSrcTransitions(uint16_t room) const
{
    return m_warps.GetSrcTransitionsForRoom(room);
}

void RoomData::SetTransitions(uint16_t room, const std::vector<WarpList::Transition>& data)
{
    m_warps.UpdateTransitionsForRoom(room, data);
}

void RoomData::SetSrcTransitions(uint16_t room, const std::vector<WarpList::Transition>& data)
{
    m_warps.SetSrcTransitionsForRoom(room, data);
}

std::vector<std::size_t> RoomData::GetTransitionPositions(uint16_t room) const
{
    return m_warps.GetAllTransitionPositionsForRoom(room);
}

std::vector<std::size_t> RoomData::GetTransitionPositionsAfterSet(uint16_t room, std::size_t count) const
{
    return m_warps.GetTransitionPositionsAfterUpdate(room, count);
}

const std::string& RoomData::GetRoomTransitionsError() const
{
    return m_room_transitions_error;
}

bool RoomData::IsShop(uint16_t room) const
{
    return m_shop_list.count(room) > 0;
}

void RoomData::SetShop(uint16_t room, bool is_shop)
{
    if (is_shop && !IsShop(room))
    {
        m_shop_list.insert(room);
    }
    else if (!is_shop && IsShop(room))
    {
        m_shop_list.erase(room);
    }
}

bool RoomData::IsTree(uint16_t room) const
{
    return m_big_tree_list.count(room) > 0;
}

std::size_t RoomData::GetTreeCount() const
{
    return m_big_tree_list.size();
}

void RoomData::SetTree(uint16_t room, bool is_tree)
{
    if (is_tree && !IsTree(room))
    {
        m_big_tree_list.insert(room);
    }
    else if (!is_tree && IsTree(room))
    {
        m_big_tree_list.erase(room);
    }
}

bool RoomData::HasLifestockSaleFlag(uint16_t room) const
{
    return m_lifestock_sold_flags.count(room) > 0;
}

uint16_t RoomData::GetLifestockSaleFlag(uint16_t room) const
{
    if (HasLifestockSaleFlag(room))
    {
        return m_lifestock_sold_flags.at(room);
    }
    else
    {
        return 0xFFFF;
    }
}

void RoomData::SetLifestockSaleFlag(uint16_t room, uint16_t flag)
{
    if (flag != 0xFFFF)
    {
        m_lifestock_sold_flags[room] = flag;
    }
    else if (flag == 0xFFFF && HasLifestockSaleFlag(room))
    {
        m_lifestock_sold_flags.erase(room);
    }
}

void RoomData::ClearLifestockSaleFlag(uint16_t room)
{
    SetLifestockSaleFlag(room, 0xFFFF);
}

bool RoomData::HasLanternFlag(uint16_t room) const
{
    return m_lantern_flag_list.count(room) > 0;
}

uint16_t RoomData::GetLanternFlag(uint16_t room) const
{
    if (HasLanternFlag(room))
    {
        return m_lantern_flag_list.at(room);
    }
    else
    {
        return 0xFFFF;
    }
}

void RoomData::SetLanternFlag(uint16_t room, uint16_t flag)
{
    if (flag != 0xFFFF)
    {
        m_lantern_flag_list[room] = flag;
    }
    else if (flag == 0xFFFF && HasLanternFlag(room))
    {
        m_lantern_flag_list.erase(room);
    }
}

void RoomData::ClearLanternFlag(uint16_t room)
{
    SetLanternFlag(room, 0xFFFF);
}

bool RoomData::HasTreeWarpFlag(uint16_t room) const
{
    return std::any_of(m_gfxswap_big_tree_flags.cbegin(), m_gfxswap_big_tree_flags.cend(), [&](const auto& w) {
        return w.room1 == room || w.room2 == room;
        });
}

TreeWarpFlag RoomData::GetTreeWarp(uint16_t room) const
{
    auto result = std::find_if(m_gfxswap_big_tree_flags.cbegin(), m_gfxswap_big_tree_flags.cend(), [&](const auto& w) {
        return w.room1 == room || w.room2 == room;
        });
    if (result == m_gfxswap_big_tree_flags.cend())
    {
        return { 0_u16, 0_u16, 0_u16 };
    }
    return {room, result->room1 == room ? result->room2 : result->room1, result->flag};
}

void RoomData::SetTreeWarp(const TreeWarpFlag& flags)
{
    TreeWarpFlag new_flags = flags;
    if (flags.room2 < flags.room1)
    {
        new_flags = { flags.room2, flags.room1, flags.flag };
    }
    auto result = std::find_if(m_gfxswap_big_tree_flags.begin(), m_gfxswap_big_tree_flags.end(), [&](const auto& w) {
        return w.room1 == new_flags.room1 || w.room2 == new_flags.room1 || w.room1 == new_flags.room2 || w.room2 == new_flags.room2;
        });
    if (result == m_gfxswap_big_tree_flags.cend())
    {
        m_gfxswap_big_tree_flags.push_back(new_flags);
    }
    else
    {
        *result = new_flags;
    }
}

void RoomData::ClearTreeWarp(uint16_t room)
{
    m_gfxswap_big_tree_flags.erase(std::remove_if(m_gfxswap_big_tree_flags.begin(), m_gfxswap_big_tree_flags.end(), [&](const auto& w) {
        return w.room1 == room || w.room2 == room;
        }), m_gfxswap_big_tree_flags.end());
}

bool RoomData::HasNormalTileSwaps(uint16_t room) const
{
    return m_gfxswap_flags.find(room) != m_gfxswap_flags.cend();
}

std::vector<TileSwapFlag> RoomData::GetNormalTileSwaps(uint16_t room) const
{
    if (m_gfxswap_flags.find(room) != m_gfxswap_flags.cend())
    {
        return m_gfxswap_flags.at(room);
    }
    return std::vector<TileSwapFlag>();
}

void RoomData::SetNormalTileSwaps(uint16_t room, const std::vector<TileSwapFlag>& swaps)
{
    if (swaps.empty() == false)
    {
        m_gfxswap_flags[room] = swaps;
    }
    else
    {
        m_gfxswap_flags.erase(room);
    }
}

bool RoomData::HasLockedDoorTileSwaps(uint16_t room) const
{
    return m_gfxswap_locked_door_flags.find(room) != m_gfxswap_locked_door_flags.cend();
}

std::vector<TileSwapFlag> RoomData::GetLockedDoorTileSwaps(uint16_t room) const
{
    if (m_gfxswap_locked_door_flags.find(room) != m_gfxswap_locked_door_flags.cend())
    {
        return m_gfxswap_locked_door_flags.at(room);
    }
    return std::vector<TileSwapFlag>();
}

void RoomData::SetLockedDoorTileSwaps(uint16_t room, const std::vector<TileSwapFlag>& swaps)
{
    if (swaps.empty() == false)
    {
        m_gfxswap_locked_door_flags[room] = swaps;
    }
    else
    {
        m_gfxswap_locked_door_flags.erase(room);
    }
}

bool RoomData::HasTileSwaps(uint16_t room) const
{
    return m_gfxswaps.RoomHasSwaps(room);
}

std::vector<TileSwap> RoomData::GetTileSwaps(uint16_t room) const
{
    return m_gfxswaps.GetSwapsForRoom(room);
}

void RoomData::SetTileSwaps(uint16_t room, const std::vector<TileSwap>& swaps)
{
    m_gfxswaps.SetRoomSwaps(room, swaps);
}

bool RoomData::HasDoors(uint16_t room) const
{
    return m_doors.RoomHasDoors(room);
}

std::vector<Door> RoomData::GetDoors(uint16_t room) const
{
    return m_doors.GetDoorsForRoom(room);
}

void RoomData::SetDoors(uint16_t room, const std::vector<Door>& doors)
{
    m_doors.SetRoomDoors(room, doors);
}

void RoomData::CommitAllChanges()
{
    auto entry_commit = [](const auto& e) {return e->Commit(); };
    auto pair_commit = [](const auto& e) {return e.second->Commit(); };
    std::for_each(m_animated_ts.begin(), m_animated_ts.end(), pair_commit);
    std::for_each(m_blocksets.begin(), m_blocksets.end(), pair_commit);
    std::for_each(m_lava_palette.begin(), m_lava_palette.end(), entry_commit);
    std::for_each(m_maps.begin(), m_maps.end(), pair_commit);
    std::for_each(m_room_pals.begin(), m_room_pals.end(), entry_commit);
    std::for_each(m_tilesets.begin(), m_tilesets.end(), pair_commit);
    std::for_each(m_warp_palette.begin(), m_warp_palette.end(), entry_commit);
    entry_commit(m_labrynth_lit_palette);
    m_roomlist_orig.clear();
    for (std::size_t i = 0; i < m_roomlist.size(); ++i)
    {
        m_roomlist_orig.push_back(std::make_shared<Room>(*m_roomlist[i]));
    }
    m_room_constants_orig = m_room_constants;
    m_warps_orig = m_warps;
    m_animated_ts_orig = m_animated_ts;
    m_animated_ts_by_name_orig = m_animated_ts_by_name;
    m_animated_ts_by_ptr_orig = m_animated_ts_by_ptr;
    m_blocksets_orig = m_blocksets;
    m_lava_palette_orig = m_lava_palette;
    m_maps_orig = m_maps;
    m_map_order_orig = m_map_order;
    m_room_pals_orig = m_room_pals;
    m_tilesets_orig = m_tilesets;
    m_warp_palette_orig = m_warp_palette;
    m_chests_orig = m_chests;
    m_doors_orig = m_doors;
    m_gfxswap_flags_orig = m_gfxswap_flags;
    m_gfxswap_locked_door_flags_orig = m_gfxswap_locked_door_flags;
    m_gfxswap_big_tree_flags_orig = m_gfxswap_big_tree_flags;
    m_gfxswaps_orig = m_gfxswaps;
    m_shop_list_orig = m_shop_list;
    m_lifestock_sold_flags_orig = m_lifestock_sold_flags;
    m_big_tree_list_orig = m_big_tree_list;
    m_lantern_flag_list_orig = m_lantern_flag_list;
    m_room_effects_orig = m_room_effects;
    m_room_music_orig = m_room_music;
    m_room_palette_rules_orig = m_room_palette_rules;
    m_game_state_rules_orig = m_game_state_rules;
    m_new_game_rules_orig = m_new_game_rules;
    m_pending_writes.clear();
}

bool RoomData::LoadAsmFilenames()
{
    try
    {
        bool retval = true;
        AsmFile f(GetAsmFilename().string());
        retval = retval && GetFilenameFromAsm(f, RomLabels::Rooms::ROOM_DATA, m_room_data_filename);
        retval = retval && GetFilenameFromAsm(f, RomLabels::Rooms::MAP_DATA, m_map_data_filename);
        retval = retval && GetFilenameFromAsm(f, RomLabels::Rooms::ROOM_EXITS, m_warp_data_filename);
        retval = retval && GetFilenameFromAsm(f, RomLabels::Rooms::ROOM_FALL_DEST, m_fall_data_filename);
        retval = retval && GetFilenameFromAsm(f, RomLabels::Rooms::ROOM_CLIMB_DEST, m_climb_data_filename);
        retval = retval && GetFilenameFromAsm(f, RomLabels::Rooms::ROOM_TRANSITIONS, m_transition_data_filename);
        retval = retval && GetFilenameFromAsm(f, RomLabels::Rooms::ROOM_PALS, m_palette_data_filename);
        retval = retval && GetFilenameFromAsm(f, RomLabels::Rooms::PALETTE_WARP, m_warp_pal_data_filename);
        retval = retval && GetFilenameFromAsm(f, RomLabels::Rooms::PALETTE_LAVA, m_lava_pal_data_filename);
        retval = retval && GetFilenameFromAsm(f, RomLabels::Rooms::PALETTE_LANTERN, m_lantern_pal_data_filename);
        retval = retval && GetFilenameFromAsm(f, RomLabels::Tilesets::DATA_LOC, m_tileset_data_filename);
        retval = retval && GetFilenameFromAsm(f, RomLabels::Tilesets::PTRTAB_LOC, m_tileset_ptrtab_filename);
        retval = retval && GetFilenameFromAsm(f, RomLabels::Tilesets::ANIM_DATA_LOC, m_tileset_anim_filename);
        retval = retval && GetFilenameFromAsm(f, RomLabels::Blocksets::PRI_PTRS, m_blockset_pri_ptr_filename);
        retval = retval && GetFilenameFromAsm(f, RomLabels::Blocksets::SEC_PTRS, m_blockset_sec_ptr_filename);
        retval = retval && GetFilenameFromAsm(f, RomLabels::Blocksets::DATA, m_blockset_data_filename);
        retval = retval && GetFilenameFromAsm(f, RomLabels::Rooms::CHEST_OFFSETS, m_chest_offset_data_filename);
        retval = retval && GetFilenameFromAsm(f, RomLabels::Rooms::CHEST_CONTENTS, m_chest_data_filename);
        retval = retval && GetFilenameFromAsm(f, RomLabels::Rooms::DOOR_OFFSET_TABLE, m_door_offset_data_filename);
        retval = retval && GetFilenameFromAsm(f, RomLabels::Rooms::DOOR_TABLE, m_door_table_data_filename);
        retval = retval && GetFilenameFromAsm(f, RomLabels::Rooms::GFX_SWAP_FLAGS, m_gfxswap_flag_data_filename);
        retval = retval && GetFilenameFromAsm(f, RomLabels::Rooms::GFX_SWAP_LOCKED_DOOR_FLAGS_LEA1, m_gfxswap_locked_door_flag_data_filename);
        retval = retval && GetFilenameFromAsm(f, RomLabels::Rooms::GFX_SWAP_TREE_FLAGS, m_gfxswap_big_tree_flag_data_filename);
        retval = retval && GetFilenameFromAsm(f, RomLabels::Rooms::GFX_SWAP_TABLE, m_gfxswap_table_data_filename);
        retval = retval && GetFilenameFromAsm(f, RomLabels::Rooms::SHOP_LIST_LEA1, m_shop_table_data_filename);
        retval = retval && GetFilenameFromAsm(f, RomLabels::Rooms::LIFESTOCK_SOLD_FLAGS, m_lifestock_sold_flag_data_filename);
        retval = retval && GetFilenameFromAsm(f, RomLabels::Rooms::BIG_TREE_LOCATIONS, m_bigtree_data_filename);
        retval = retval && GetFilenameFromAsm(f, RomLabels::Rooms::LANTERN_ROOM_FLAGS, m_lantern_flag_data_filename);
        // Not a labelled data include, so it has no entry in the main asm to look up.
        // Resolve it by walking the Defines include tree, and do not fail the load if
        // the project does not have one.
        m_room_constants_filename = AsmFile::FindDefineInclude(GetAsmFilename(), GetBasePath(),
            RomLabels::DEFINES_SECTION, RomLabels::Rooms::ROOM_CONSTANTS_FILE);
        return retval;
    }
    catch (...)
    {
    }
    return false;
}

void RoomData::SetDefaultFilenames()
{
    if (m_room_data_filename.empty())                     m_room_data_filename                     = RomLabels::Rooms::ROOM_DATA_FILE;
    if (m_map_data_filename.empty())                      m_map_data_filename                      = RomLabels::Rooms::MAP_DATA_FILE;
    if (m_warp_data_filename.empty())                     m_warp_data_filename                     = RomLabels::Rooms::WARP_FILENAME;
    if (m_fall_data_filename.empty())                     m_fall_data_filename                     = RomLabels::Rooms::FALL_DEST_FILENAME;
    if (m_climb_data_filename.empty())                    m_climb_data_filename                    = RomLabels::Rooms::CLIMB_DEST_FILENAME;
    if (m_transition_data_filename.empty())               m_transition_data_filename               = RomLabels::Rooms::TRANSITION_FILENAME;
    if (m_palette_data_filename.empty())                  m_palette_data_filename                  = RomLabels::Rooms::PALETTE_DATA_FILE;
    if (m_lava_pal_data_filename.empty())                 m_lava_pal_data_filename                 = RomLabels::Rooms::PALETTE_LAVA_FILENAME;
    if (m_warp_pal_data_filename.empty())                 m_warp_pal_data_filename                 = RomLabels::Rooms::PALETTE_WARP_FILENAME;
    if (m_lantern_pal_data_filename.empty())              m_lantern_pal_data_filename              = RomLabels::Rooms::PALETTE_LANTERN_FILENAME;
    if (m_tileset_data_filename.empty())                  m_tileset_data_filename                  = RomLabels::Tilesets::INCLUDE_FILE;
    if (m_tileset_ptrtab_filename.empty())                m_tileset_ptrtab_filename                = RomLabels::Tilesets::PTRTAB_FILE;
    if (m_tileset_anim_filename.empty())                  m_tileset_anim_filename                  = RomLabels::Tilesets::ANIM_FILE;
    if (m_blockset_pri_ptr_filename.empty())              m_blockset_pri_ptr_filename              = RomLabels::Blocksets::PRI_PTR_FILE;
    if (m_blockset_sec_ptr_filename.empty())              m_blockset_sec_ptr_filename              = RomLabels::Blocksets::SEC_PTR_FILE;
    if (m_blockset_data_filename.empty())                 m_blockset_data_filename                 = RomLabels::Blocksets::DATA_FILE;
    if (m_chest_data_filename.empty())                    m_chest_data_filename                    = RomLabels::Rooms::CHEST_CONTENTS_FILENAME;
    if (m_chest_offset_data_filename.empty())             m_chest_offset_data_filename             = RomLabels::Rooms::CHEST_OFFSETS_FILENAME;
    if (m_door_offset_data_filename.empty())              m_door_offset_data_filename              = RomLabels::Rooms::DOOR_OFFSET_TABLE_FILE;
    if (m_door_table_data_filename.empty())               m_door_table_data_filename               = RomLabels::Rooms::DOOR_TABLE_FILE;
    if (m_gfxswap_flag_data_filename.empty())             m_gfxswap_flag_data_filename             = RomLabels::Rooms::GFX_SWAP_FLAGS_FILE;
    if (m_gfxswap_locked_door_flag_data_filename.empty()) m_gfxswap_locked_door_flag_data_filename = RomLabels::Rooms::GFX_SWAP_LOCKED_DOOR_FLAGS_FILE;
    if (m_gfxswap_big_tree_flag_data_filename.empty())    m_gfxswap_big_tree_flag_data_filename    = RomLabels::Rooms::GFX_SWAP_TREE_FLAGS_FILE;
    if (m_gfxswap_table_data_filename.empty())            m_gfxswap_table_data_filename            = RomLabels::Rooms::GFX_SWAP_TABLE_FILE;
    if (m_shop_table_data_filename.empty())               m_shop_table_data_filename               = RomLabels::Rooms::SHOP_LIST_FILE;
    if (m_lifestock_sold_flag_data_filename.empty())      m_lifestock_sold_flag_data_filename      = RomLabels::Rooms::LIFESTOCK_SOLD_FLAGS_FILE;
    if (m_bigtree_data_filename.empty())                  m_bigtree_data_filename                  = RomLabels::Rooms::BIG_TREE_LOCATIONS_FILE;
    if (m_lantern_flag_data_filename.empty())             m_lantern_flag_data_filename             = RomLabels::Rooms::LANTERN_ROOM_FILE;
    if (m_room_constants_filename.empty())                m_room_constants_filename                = RomLabels::Rooms::ROOM_CONSTANTS_FILE;
    if (m_palette_anim_code_filename.empty())             m_palette_anim_code_filename             = RomLabels::Rooms::PALETTE_ANIM_CODE_FILE;
    if (m_tile_anim_code_filename.empty())                m_tile_anim_code_filename                = RomLabels::Rooms::TILE_ANIM_CODE_FILE;
}

bool RoomData::CreateDirectoryStructure(const std::filesystem::path& dir)
{
    bool retval = true;

    retval = retval && CreateDirectoryTree(dir / m_room_data_filename);
    retval = retval && CreateDirectoryTree(dir / m_map_data_filename);
    retval = retval && CreateDirectoryTree(dir / m_warp_data_filename);
    retval = retval && CreateDirectoryTree(dir / m_fall_data_filename);
    retval = retval && CreateDirectoryTree(dir / m_climb_data_filename);
    retval = retval && CreateDirectoryTree(dir / m_transition_data_filename);
    retval = retval && CreateDirectoryTree(dir / m_palette_data_filename);
    retval = retval && CreateDirectoryTree(dir / m_lava_pal_data_filename);
    retval = retval && CreateDirectoryTree(dir / m_warp_pal_data_filename);
    retval = retval && CreateDirectoryTree(dir / m_lantern_pal_data_filename);
    retval = retval && CreateDirectoryTree(dir / m_tileset_data_filename);
    retval = retval && CreateDirectoryTree(dir / m_tileset_ptrtab_filename);
    retval = retval && CreateDirectoryTree(dir / m_tileset_anim_filename);
    retval = retval && CreateDirectoryTree(dir / m_blockset_pri_ptr_filename);
    retval = retval && CreateDirectoryTree(dir / m_blockset_sec_ptr_filename);
    retval = retval && CreateDirectoryTree(dir / m_blockset_data_filename);
    retval = retval && CreateDirectoryTree(dir / m_chest_data_filename);
    retval = retval && CreateDirectoryTree(dir / m_chest_offset_data_filename);
    retval = retval && CreateDirectoryTree(dir / m_door_offset_data_filename);
    retval = retval && CreateDirectoryTree(dir / m_door_table_data_filename);
    retval = retval && CreateDirectoryTree(dir / m_gfxswap_flag_data_filename);
    retval = retval && CreateDirectoryTree(dir / m_gfxswap_locked_door_flag_data_filename);
    retval = retval && CreateDirectoryTree(dir / m_gfxswap_big_tree_flag_data_filename);
    retval = retval && CreateDirectoryTree(dir / m_gfxswap_table_data_filename);
    retval = retval && CreateDirectoryTree(dir / m_shop_table_data_filename);
    retval = retval && CreateDirectoryTree(dir / m_lifestock_sold_flag_data_filename);
    retval = retval && CreateDirectoryTree(dir / m_bigtree_data_filename);
    retval = retval && CreateDirectoryTree(dir / m_lantern_flag_data_filename);
    retval = retval && CreateDirectoryTree(dir / m_room_constants_filename);

    for (const auto& m : m_maps)
    {
        retval = retval && CreateDirectoryTree(dir / m.second->GetFilename());
    }
    return retval;
}

bool RoomData::AsmLoadRoomTable()
{
    try
    {
        AsmFile file(GetBasePath() / m_room_data_filename);
        std::string map;
        uint8_t params[4];
        uint16_t index = 0;
        while (file.IsGood())
        {
            std::string name = StrPrintf("Room%03d", index);
            if (file.IsLabel())
            {
                AsmFile::Label l;
                file >> l;
                name = l;
            }
            file >> map >> params;
            auto room = std::make_shared<Room>(name, map, index, params);
            m_roomlist.push_back(room);
            m_roomlist_by_name.insert({ name, room });
            m_roomlist_orig.push_back(std::make_shared<Room>(*room));
            index++;
        }
        return true;
    }
    catch (const std::exception&)
    {
    }
    return false;
}

bool RoomData::AsmLoadRoomConstants()
{
    m_room_constants.clear();
    if (m_room_constants_filename.empty())
    {
        return true;
    }
    const auto path = GetBasePath() / m_room_constants_filename;
    if (!std::filesystem::exists(path))
    {
        return true;
    }
    try
    {
        // The file holds nothing but room constants, so take every define it declares
        // rather than filtering on the ROOM_ prefix - a project is free to rename them.
        AsmFile file(path);
        AsmFile::Define define;
        while (file.IsGood())
        {
            file >> define;
            if (define.value >= 0 && define.value < static_cast<int64_t>(MAX_ROOMS))
            {
                m_room_constants[define.name] = static_cast<uint16_t>(define.value);
            }
        }
    }
    catch (const std::exception&)
    {
        // A malformed or unexpected line ends the read; keep whatever parsed cleanly.
    }
    m_room_constants_orig = m_room_constants;
    return true;
}

bool RoomData::AsmLoadMaps()
{
    try
    {
        AsmFile file(GetBasePath() / m_map_data_filename);
        AsmFile::IncludeFile inc;
        AsmFile::Label lbl;
        while (file.IsGood())
        {
            file >> lbl >> inc;
            auto mapfile = GetBasePath() / inc.path;
            auto raw_data = std::make_shared<std::vector<uint8_t>>(ReadBytes(mapfile));
            auto map_entry = Tilemap3DEntry::Create(this, ReadBytes(mapfile), lbl, inc.path);
            m_maps[lbl] = map_entry;
            m_map_order.push_back(lbl);
        }
        m_maps_orig = m_maps;
        m_map_order_orig = m_map_order;
        return true;
    }
    catch (const std::exception&)
    {
    }
    return false;
}

bool RoomData::AsmLoadRoomPalettes()
{
    try
    {
        AsmFile file(GetBasePath() / m_palette_data_filename);
        AsmFile::IncludeFile inc;
        unsigned int i = 0;
        while (file.IsGood())
        {
            std::string name = StrPrintf(RomLabels::Rooms::ROOM_PAL_NAME, i + 1);
            if (file.IsLabel())
            {
                AsmFile::Label l;
                file >> l;
                name = l;
            }
            file >> inc;
            auto palfile = GetBasePath() / inc.path;
            auto e = PaletteEntry::Create(this, ReadBytes(palfile), name, inc.path, Palette::Type::ROOM);
            m_room_pals.push_back(e);
            m_room_pals_by_name.insert({ name, e });
            i++;
        }
        m_room_pals_orig = m_room_pals;
        return true;
    }
    catch (const std::exception&)
    {
    }
    return false;
}

bool RoomData::AsmLoadWarpData()
{
    m_warps = WarpList(GetBasePath() / m_warp_data_filename,
        GetBasePath() / m_fall_data_filename,
        GetBasePath() / m_climb_data_filename,
        GetBasePath() / m_transition_data_filename);
    m_warps_orig = m_warps;
    return true;
}

bool RoomData::AsmLoadMiscPaletteData()
{
    auto load_pal_array = [&](const std::string& name, const std::filesystem::path& fname, const Palette::Type& ptype)
    {
        auto path = GetBasePath() / fname;
        auto data = ReadBytes(path);
        auto size = Palette::GetSizeBytes(ptype);
        assert(data.size() % size == 0);
        std::vector<std::shared_ptr<PaletteEntry>> ret;
        auto it = data.begin();
        int idx = 0;
        for(it = data.begin(); it != data.end(); it += size)
        {
            std::vector<uint8_t> bytes(it, it + size);
            auto e = PaletteEntry::Create(this, bytes, name + ":" + std::to_string(idx++), fname, ptype);
            ret.push_back(e);
        }
        return ret;
    };

    m_lava_palette = load_pal_array(RomLabels::Rooms::PALETTE_LAVA, m_lava_pal_data_filename, Palette::Type::LAVA);
    m_warp_palette = load_pal_array(RomLabels::Rooms::PALETTE_WARP, m_warp_pal_data_filename, Palette::Type::WARP);
    m_labrynth_lit_palette = load_pal_array(RomLabels::Rooms::PALETTE_LANTERN, m_lantern_pal_data_filename, Palette::Type::ROOM).front();
    
    m_lava_palette_orig = m_lava_palette;
    m_warp_palette_orig = m_warp_palette;
    
    return true;
}

bool RoomData::AsmLoadBlocksetData()
{
    try
    {
        m_blocksets_by_name.clear();
        m_blocksets.clear();
        AsmFile dfile(GetBasePath() / m_blockset_data_filename);
        AsmFile::Label lbl;
        AsmFile::IncludeFile inc;
        while (dfile.IsGood())
        {
            dfile >> lbl >> inc;
            auto ep = BlocksetEntry::Create(this, ReadBytes(GetBasePath() / inc.path), lbl, inc.path);
            m_blocksets_by_name.insert({ ep->GetName(), ep});
        }
        m_blocksets_by_name_orig = m_blocksets_by_name;
        m_blocksets_orig = m_blocksets;
        return true;
    }
    catch (const std::exception& e)
    {
        Debug(e.what());
    }
    return false;
}

bool RoomData::AsmLoadBlocksetPtrData()
{
    try
    {
        std::map<std::string, uint8_t> blockset_pri_ptrs;
        std::map<std::string, std::pair<uint8_t, uint8_t>> m_blockset_sec_ptrs;

        AsmFile pri_file(GetBasePath() / m_blockset_pri_ptr_filename);
        AsmFile sec_file(GetBasePath() / m_blockset_sec_ptr_filename);

        pri_file.Goto(RomLabels::Blocksets::POINTER);
        // First item is always a pointer to the start of the regular tileset list.
        // We can safely ignore this
        std::string name;
        AsmFile::Label lbl;
        pri_file >> lbl >> name;
        uint8_t p = 0, s = 0;
        while (pri_file.IsGood())
        {
            pri_file >> name;
            if (m_blocksets_by_name.find(name) == m_blocksets_by_name.end())
            {
                if (blockset_pri_ptrs.find(name) == blockset_pri_ptrs.end())
                {
                    blockset_pri_ptrs.insert({ name, p });
                }
                else
                {
                    blockset_pri_ptrs[name] = p;
                }
            }
            p++;
        }
        while (sec_file.IsGood())
        {
            if (sec_file.IsLabel())
            {
                sec_file >> lbl;
                p = blockset_pri_ptrs[lbl];
                s = 0;
            }
            sec_file >> name;
            if (m_blocksets_by_name.find(name) != m_blocksets_by_name.end())
            {
                m_blockset_sec_ptrs.insert({ name, {p, s++} });
            }
        }
        for (const auto& ptr : m_blockset_sec_ptrs)
        {
            if (m_blocksets_by_name.find(ptr.first) != m_blocksets_by_name.end())
            {
                auto& e = m_blocksets_by_name[ptr.first];
                e->SetIndex(ptr.second);
                m_blocksets.insert({ ptr.second, e });
            }
        }
        m_blocksets_orig = m_blocksets;
        return true;
    }
    catch (...)
    {
    }
    return false;
}

bool RoomData::AsmLoadAnimatedTilesetData()
{
    try
    {
        AsmFile animfile(GetBasePath() / m_tileset_anim_filename);
        AsmFile ptrfile(GetBasePath() / m_tileset_ptrtab_filename);
        AsmFile datafile(GetBasePath() / m_tileset_data_filename);
        uint16_t base;
        uint16_t length;
        uint8_t speed;
        uint8_t frames;
        std::string ptrname;
        std::string name;
        AsmFile::IncludeFile inc;

        std::vector<uint8_t> ts_idxs;
        std::map<uint8_t, uint8_t> ts_counts;
        animfile.Goto(RomLabels::Tilesets::ANIM_IDX_LOC);
        uint8_t cur_byte = 0;
        do
        {
            animfile >> cur_byte;
            if (cur_byte != 0xFF)
            {
                ts_idxs.push_back(cur_byte);
            }
        } while (cur_byte != 0xFF);

        auto ts_idx_it = ts_idxs.begin();
        animfile.Goto(RomLabels::Tilesets::ANIM_LIST_LOC);
        while (animfile.IsGood())
        {
            animfile >> base >> length >> speed >> frames >> ptrname;
            ptrfile.Goto(ptrname);
            ptrfile >> name;
            datafile.Goto(name);
            datafile >> inc;
            auto fpath = GetBasePath() / inc.path;
            auto e = AnimatedTilesetEntry::Create(this, ReadBytes(fpath), name, inc.path, base, length, speed, frames, *ts_idx_it);
            e->SetPointerName(ptrname);
            e->SetIndex(*ts_idx_it, ts_counts[*ts_idx_it]);
            m_animated_ts_by_name.insert({ name, e });
            m_animated_ts_by_ptr.insert({ ptrname, e });
            m_animated_ts.insert({ e->GetIndex() , e});
            ts_counts[*ts_idx_it++]++;
        }
        m_animated_ts_by_name_orig = m_animated_ts_by_name;
        m_animated_ts_by_ptr_orig = m_animated_ts_by_ptr;
        m_animated_ts_orig = m_animated_ts;
        return true;
    }
    catch (const std::exception&)
    {
    }
    return false;
}

bool RoomData::AsmLoadTilesetData()
{
    try
    {
        AsmFile ptrfile(GetBasePath() / m_tileset_ptrtab_filename);
        AsmFile datafile(GetBasePath() / m_tileset_data_filename);
        ptrfile.Goto(RomLabels::Tilesets::PTR_LOC);
        // First item is a pointer to the start of the regular tileset list.
        std::string tileset_begin_label;
        ptrfile >> tileset_begin_label;
        std::size_t i = 0;
        while (ptrfile.IsGood())
        {
            AsmFile::Label lbl;
            std::string name;
            // If it has a label, then it is either the intro font, or an animated tileset.
            if (ptrfile.IsLabel() && !ptrfile.IsLabel(tileset_begin_label))
            {
                ptrfile >> lbl >> name;
                auto it = m_animated_ts_by_ptr.find(lbl);
                if (it == m_animated_ts_by_ptr.end())
                {
                    // Must be the intro font
                    AsmFile::IncludeFile inc;
                    datafile.Goto(name);
                    datafile >> inc;
                    m_intro_font = TilesetEntry::Create(this, ReadBytes(GetBasePath() / inc.path), name, inc.path, false, 8, 16);
                    m_intro_font->SetPointerName(lbl.label);
                }
            }
            else
            {
                // Regular tileset
                ptrfile >> name;
                if (m_animated_ts_by_name.find(name) == m_animated_ts_by_name.end())
                {
                    AsmFile::IncludeFile inc;
                    datafile.Goto(name);
                    datafile >> inc;
                    auto e = TilesetEntry::Create(this, ReadBytes(GetBasePath() / inc.path), name, inc.path, true);
                    m_tilesets_by_name.insert({ name, e });
                    e->SetIndex(static_cast<int>(i++));
                    m_tilesets.insert({ static_cast<uint8_t>(e->GetIndex()), e});
                }
                else
                {
                    // This is a dummy entry and can be ignored
                    i++;
                }
            }
        }
        m_tilesets_orig = m_tilesets;
        m_tilesets_by_name_orig = m_tilesets_by_name;
        return true;
    }
    catch (const std::exception& e)
    {
        std::cerr << e.what();
    }
    return false;
}

bool RoomData::AsmLoadChestData()
{
    auto contents = ReadBytes(GetBasePath() / m_chest_data_filename);
    auto offsets = ReadBytes(GetBasePath() / m_chest_offset_data_filename);
    while (contents.back() == 0xFF)
    {
        contents.pop_back();
    }
    m_chests = Chests(offsets, contents);
    m_chests_orig = m_chests;
    return true;
}

bool RoomData::AsmLoadDoorData()
{
    auto door_offsets = ReadBytes(GetBasePath() / m_door_offset_data_filename);
    auto door_table = ReadBytes(GetBasePath() / m_door_table_data_filename);
    m_doors = Doors(door_offsets, door_table);
    m_doors_orig = m_doors;
    return true;
}

bool RoomData::AsmLoadGfxSwapData()
{
    m_gfxswap_flags = DecodeGfxSwap(ReadBytes(GetBasePath() / m_gfxswap_flag_data_filename));
    m_gfxswap_locked_door_flags = DecodeGfxSwap(ReadBytes(GetBasePath() / m_gfxswap_locked_door_flag_data_filename));
    m_gfxswap_big_tree_flags = DecodeTreeWarp(ReadBytes(GetBasePath() / m_gfxswap_big_tree_flag_data_filename));
    m_gfxswaps = TileSwaps(ReadBytes(GetBasePath() / m_gfxswap_table_data_filename));

    m_gfxswap_flags_orig = m_gfxswap_flags;
    m_gfxswap_locked_door_flags_orig = m_gfxswap_locked_door_flags;
    m_gfxswap_big_tree_flags_orig = m_gfxswap_big_tree_flags;
    m_gfxswaps_orig = m_gfxswaps;
    return true;
}

bool RoomData::AsmLoadMiscData()
{
    m_shop_list = DecodeToSet(ReadBytes(GetBasePath() / m_shop_table_data_filename), true);
    m_lifestock_sold_flags = DecodeToMap(ReadBytes(GetBasePath() / m_lifestock_sold_flag_data_filename), m_lifestock_sold_flag_order);
    m_big_tree_list = DecodeToSet(ReadBytes(GetBasePath() / m_bigtree_data_filename), false);
    m_lantern_flag_list = DecodeToMap(ReadBytes(GetBasePath() / m_lantern_flag_data_filename), m_lantern_flag_order);

    m_shop_list_orig = m_shop_list;
    m_lifestock_sold_flags_orig = m_lifestock_sold_flags;
    m_big_tree_list_orig = m_big_tree_list;
    m_lantern_flag_list_orig = m_lantern_flag_list;
    return true;
}

bool RoomData::RomLoadRoomData(const Rom& rom)
{
    try
    {
        uint32_t addr = rom.read<uint32_t>(rom.get_address(RomLabels::Rooms::ROOM_DATA_PTR));
        const uint32_t map_end_addr = rom.read<uint32_t>(rom.get_address(RomLabels::Rooms::ROOM_PALS_PTR));

        uint32_t table_end_addr = map_end_addr;
        uint32_t map_addr = map_end_addr;
        std::set<uint32_t> map_list;
        uint16_t index = 0;
        do
        {
            map_addr = rom.read<uint32_t>(addr);
            table_end_addr = std::min(map_addr, table_end_addr);
            map_list.insert(map_addr);
            std::string name = StrPrintf("Room%03d", index);
            auto room = std::make_shared<Room>(name, Hex(map_addr), index++, rom.read_array<uint8_t>(addr + 4, 4));
            m_roomlist.push_back(room);
            m_roomlist_by_name.insert({ name, room });
            addr += 8;
        } while (addr < table_end_addr);
        std::map<std::string, std::string> map_names;
        unsigned int count = 0;
        for (auto it = map_list.begin(); it != map_list.end(); ++it)
        {
            uint32_t begin = *it;
            uint32_t end;
            if (std::next(it) == map_list.end())
            {
                end = map_end_addr;
            }
            else
            {
                end = *std::next(it);
            }
            std::string name = StrPrintf(RomLabels::Rooms::MAP_FORMAT_STRING, ++count);
            map_names[Hex(begin)] = name;
            auto fname = StrPrintf(RomLabels::Rooms::MAP_FILENAME_FORMAT_STRING, name.c_str());
            std::transform(fname.begin(), fname.end(), fname.begin(), [](const unsigned char i) { return static_cast<unsigned char>(std::tolower(i)); });
            auto map_entry = Tilemap3DEntry::Create(this, rom.read_array<uint8_t>(begin, end - begin), name, fname);
            map_entry->SetStartAddress(begin);
            m_maps.insert(std::make_pair(name, map_entry));
            m_map_order.push_back(name);
        }
        for (auto& room : m_roomlist)
        {
            room->map = map_names[room->map];
            m_roomlist_orig.push_back(std::make_shared<Room>(*room));
        }
        m_maps_orig = m_maps;
        m_map_order_orig = m_map_order;
        return true;
    }
    catch (...)
    {
    }
    return false;
}

bool RoomData::RomLoadRoomPalettes(const Rom& rom)
{
    uint32_t palettes_begin = rom.read<uint32_t>(rom.get_address(RomLabels::Rooms::ROOM_PALS_PTR));
    uint32_t palettes_end = rom.read<uint32_t>(rom.get_address(RomLabels::Rooms::ROOM_EXITS_PTR));
    assert(palettes_end > palettes_begin);
    uint32_t size = Palette::GetSizeBytes(Palette::Type::ROOM);
    assert((palettes_end - palettes_begin) % size == 0);
    unsigned int i = 0;
    unsigned int addr = palettes_begin;
    while (addr < palettes_end)
    {
        std::string name = StrPrintf(RomLabels::Rooms::ROOM_PAL_NAME, i + 1);
        auto fname = StrPrintf(RomLabels::Rooms::PALETTE_FORMAT_STRING, i + 1);
        auto fpath = StrPrintf(RomLabels::Rooms::PALETTE_FILENAME_FORMAT_STRING, fname.c_str());
        std::transform(fpath.begin(), fpath.end(), fpath.begin(), [](const unsigned char i) { return static_cast<unsigned char>(std::tolower(i)); });
        auto e = PaletteEntry::Create(this, rom.read_array<uint8_t>(addr, size), name, fpath, Palette::Type::ROOM);
        e->SetStartAddress(addr);
        m_room_pals.push_back(e);
        m_room_pals_by_name.insert({ name, e });
        addr += size;
        i++;
    }
    m_room_pals_orig = m_room_pals;
    return true;
}

bool RoomData::RomLoadWarpData(const Rom& rom)
{
    m_warps = WarpList(rom);
    m_warps_orig = m_warps;
    return true;
}

bool RoomData::RomLoadMiscPaletteData(const Rom& rom)
{
    auto load_pal_array = [&](const std::string& name, const std::filesystem::path& fname, const Palette::Type& ptype)
    {
        uint32_t addr = rom.get_section(name).begin;
        uint32_t end = rom.get_section(name).end;
        uint32_t size = Palette::GetSizeBytes(ptype);
        std::vector<std::shared_ptr<PaletteEntry>> ret;
        int idx = 0;
        for (; addr < end; addr += size)
        {
            auto bytes = rom.read_array<uint8_t>(addr, size);
            auto e = PaletteEntry::Create(this, bytes, name + ":" + std::to_string(idx++), fname, ptype);
            e->SetStartAddress(addr);
            ret.push_back(e);
        }
        return ret;
    };
    m_lava_palette = load_pal_array(RomLabels::Rooms::PALETTE_LAVA, RomLabels::Rooms::PALETTE_LAVA_FILENAME, Palette::Type::LAVA);
    m_warp_palette = load_pal_array(RomLabels::Rooms::PALETTE_WARP, RomLabels::Rooms::PALETTE_WARP_FILENAME, Palette::Type::WARP);
    m_labrynth_lit_palette = load_pal_array(RomLabels::Rooms::PALETTE_LANTERN, RomLabels::Rooms::PALETTE_LANTERN_FILENAME, Palette::Type::ROOM).front();
    
    m_lava_palette_orig = m_lava_palette;
    m_warp_palette_orig = m_warp_palette;
    
    return true;
}

bool RoomData::RomLoadBlocksetData(const Rom& rom)
{
    uint32_t blockset_begin = rom.read<uint32_t>(RomLabels::Blocksets::POINTER);
    std::map<uint32_t, uint8_t> pri_ptrs;
    std::map<uint32_t, std::pair<uint8_t, uint8_t>> sec_ptrs;
    std::set<uint32_t> b_ptrs;
    for (uint8_t i = 0; i < 64; ++i)
    {
        uint32_t ptr = rom.read<uint32_t>(blockset_begin + i * 4);
        pri_ptrs[ptr] = i;
    }
    auto p_it = pri_ptrs.cbegin();
    while (p_it != std::prev(pri_ptrs.cend()))
    {
        uint8_t pri = p_it->second;
        uint8_t sec = 0;
        uint32_t begin = p_it->first;
        ++p_it;
        uint32_t end = p_it->first;
        for (uint32_t addr = begin; addr < end; addr += 4)
        {
            sec_ptrs[addr] = { pri, sec++ };
        }
    }
    for (auto s_it = sec_ptrs.cbegin(); s_it != sec_ptrs.cend(); ++s_it)
    {
        uint32_t begin = rom.read<uint32_t>(s_it->first);
        uint32_t end;
        if (std::next(s_it) != sec_ptrs.cend())
        {
            end = rom.read<uint32_t>(std::next(s_it)->first);
        }
        else
        {
            end = rom.get_section(RomLabels::Blocksets::SECTION).end;
        }
        if (!RomLoadBlockset(rom, s_it->second.first, s_it->second.second, begin, end))
        {
            return false;
        }
    }
    m_blocksets_by_name_orig = m_blocksets_by_name;
    m_blocksets_orig = m_blocksets;
    return true;
}

bool RoomData::RomLoadBlockset(const Rom& rom, uint8_t pri, uint8_t sec, uint32_t begin, uint32_t end)
{
    std::string name = StrPrintf(RomLabels::Blocksets::BLOCKSET_LABEL, (pri & 0x1F) + 1, sec + 10 * (pri >> 5));
    std::filesystem::path filename = StrPrintf(RomLabels::Blocksets::BLOCKSET_FILE, (pri & 0x1F) + 1, sec + 10 * (pri >> 5));
    auto e = BlocksetEntry::Create(this, rom.read_array<uint8_t>(begin, end - begin), name, filename);
    e->SetStartAddress(begin);
    e->SetIndex({ pri, sec });
    m_blocksets_by_name.insert({ name, e });
    m_blocksets.insert({ {pri, sec}, e });
    return true;
}

bool RoomData::RomLoadAllTilesetData(const Rom& rom)
{
    uint32_t anim_addr = rom.get_section(RomLabels::Tilesets::ANIM_DATA_LOC).begin;
    uint32_t data_addr = rom.get_section(RomLabels::Tilesets::DATA_LOC).begin;
    uint32_t introfont_ptr = rom.read<uint32_t>(rom.get_address(RomLabels::Tilesets::INTRO_FONT_PTR));
    uint32_t introfont_begin = rom.read<uint32_t>(introfont_ptr);
    uint32_t introfont_size = rom.get_section(RomLabels::Tilesets::INTRO_FONT).size();
    std::map<uint32_t, uint32_t> anim_tileset_ptr_list;
    std::map<uint32_t, uint32_t> room_tileset_ptr_list;
    std::set<uint32_t> ts_ptrs;
    std::set<uint32_t> anim_ts_ptrs;
    std::map<uint32_t, std::vector<uint8_t>> tilesets;
    std::vector<uint32_t> room_tileset_ptrs;

    uint32_t ts_ptr_start = rom.inc_read<uint32_t>(data_addr);
    uint32_t ts_ptr_end = ts_ptr_start + 32 * sizeof(uint32_t);
    while (data_addr < ts_ptr_end)
    {
        uint32_t addr = rom.read<uint32_t>(data_addr);
        ts_ptrs.insert(addr);
        if (data_addr >= ts_ptr_start)
        {
            if (anim_ts_ptrs.find(addr) == anim_ts_ptrs.cend())
            {
                room_tileset_ptrs.push_back(addr);
                room_tileset_ptr_list.insert({ data_addr, addr });
            }
            else
            {
                room_tileset_ptrs.push_back(0);
            }
        }
        else if (addr != introfont_begin)
        {
            anim_tileset_ptr_list.insert({ data_addr, addr });
            anim_ts_ptrs.insert(addr);
        }
        data_addr += sizeof(uint32_t);
    }
    for (auto it = ts_ptrs.cbegin(); it != std::prev(ts_ptrs.cend()); ++it)
    {
        uint32_t start_addr = *it;
        uint32_t end_addr = *std::next(it);
        auto bytes = rom.read_array<uint8_t>(start_addr, end_addr - start_addr);
        tilesets.insert({ start_addr, bytes });
    }
    auto introfont_bytes = rom.read_array<uint8_t>(introfont_begin, introfont_size);
    m_intro_font = TilesetEntry::Create(this, introfont_bytes, RomLabels::Tilesets::INTRO_FONT,
        RomLabels::Tilesets::INTRO_FONT_FILENAME, false, 8, 16);
    m_intro_font->SetStartAddress(introfont_begin);
    m_intro_font->SetPointerName(RomLabels::Tilesets::INTRO_FONT_PTR);

    std::map<uint32_t, std::string> ptr_names;
    std::map<uint32_t, std::string> tileset_names;

    for (uint8_t i = 0; i < static_cast<uint8_t>(room_tileset_ptrs.size()); ++i)
    {
        uint32_t addr = room_tileset_ptrs[i];
        if (addr == 0)
        {
            continue;
        }
        std::string name = StrPrintf(RomLabels::Tilesets::LABEL_FORMAT_STRING, i + 1);
        std::string fname = StrPrintf(RomLabels::Tilesets::FILENAME_FORMAT_STRING, i + 1);
        auto e = TilesetEntry::Create(this, tilesets[addr], name, fname);
        e->SetStartAddress(addr);
        e->SetIndex(i);
        m_tilesets.insert({ i, e });
        m_tilesets_by_name.insert({ name, e });
    }

    std::map<int, std::set<uint32_t>> animts_ptr_list;
    std::vector<uint8_t> idx_list;
    // Read in animation index table
    for (uint8_t next = rom.inc_read<uint8_t>(anim_addr); next != 0xFF; next = rom.inc_read<uint8_t>(anim_addr))
    {
        idx_list.push_back(next);
    };
    anim_addr += anim_addr & 1; // Fix alignment
    // Next, read in the animation list
    uint16_t base, length;
    uint8_t speed, frames;
    uint32_t ts_addr;

    for (auto idx = idx_list.begin(); idx != idx_list.end(); idx++)
    {
        base = rom.inc_read<uint16_t>(anim_addr);
        length = rom.inc_read<uint16_t>(anim_addr);
        speed = rom.inc_read<uint8_t>(anim_addr);
        frames = rom.inc_read<uint8_t>(anim_addr);
        ts_addr = rom.inc_read<uint32_t>(anim_addr);
        uint32_t start_address = ts_addr;
        if (animts_ptr_list.find(*idx) == animts_ptr_list.end())
        {
            animts_ptr_list.insert({ *idx, std::set<uint32_t>() });
        }
        animts_ptr_list[*idx].insert(start_address);
        std::size_t subts = animts_ptr_list[*idx].size();
        auto name = StrPrintf(RomLabels::Tilesets::ANIM_LABEL_FORMAT_STRING, *idx + 1, subts);
        auto ptrname = StrPrintf(RomLabels::Tilesets::ANIM_PTR_LABEL_FORMAT_STRING, *idx + 1, subts);
        auto filename = StrPrintf(RomLabels::Tilesets::ANIM_FILENAME_FORMAT_STRING, *idx + 1, subts);
        uint32_t addr = rom.read<uint32_t>(ts_addr);
        auto e = AnimatedTilesetEntry::Create(this, tilesets[addr], name, filename, base, length, speed, frames, *idx);
        e->SetStartAddress(addr);
        e->SetPointerName(ptrname);
        e->SetIndex(*idx, static_cast<uint8_t>(subts - 1));
        m_animated_ts.insert({ e->GetIndex(), e });
        m_animated_ts_by_name.insert({ name, e });
        m_animated_ts_by_ptr.insert({ ptrname, e });
    }
    m_tilesets_orig = m_tilesets;
    m_tilesets_by_name_orig = m_tilesets_by_name;
    m_animated_ts_orig = m_animated_ts;
    m_animated_ts_by_name_orig = m_animated_ts_by_name;
    m_animated_ts_by_ptr_orig = m_animated_ts_by_ptr;
    return true;
}

bool RoomData::RomLoadChestData(const Rom& rom)
{
    uint32_t offsets_begin = Disasm::ReadOffset16(rom, RomLabels::Rooms::CHEST_OFFSETS);
    uint32_t chests_begin = Disasm::ReadOffset16(rom, RomLabels::Rooms::CHEST_CONTENTS);
    uint32_t offsets_end = chests_begin;
    uint32_t chests_end = rom.get_section(RomLabels::Rooms::CHEST_SECTION).end;
    auto offset_bytes = rom.read_array<uint8_t>(offsets_begin, offsets_end - offsets_begin);
    auto chest_bytes = rom.read_array<uint8_t>(chests_begin, chests_end - chests_begin);
    while (chest_bytes.back() == 0xFF)
    {
        chest_bytes.pop_back();
    }
    m_chests = Chests(offset_bytes, chest_bytes);
    m_chests_orig = m_chests;
    return true;
}

bool RoomData::RomLoadDoorData(const Rom& rom)
{
    uint32_t offsets_begin = Disasm::ReadOffset16(rom, RomLabels::Rooms::DOOR_OFFSET_TABLE);
    uint32_t doors_begin = Disasm::ReadOffset16(rom, RomLabels::Rooms::DOOR_TABLE);
    uint32_t offsets_end = doors_begin;
    uint32_t doors_end = rom.get_section(RomLabels::Rooms::DOOR_TABLE_SECTION).end;
    auto offset_bytes = rom.read_array<uint8_t>(offsets_begin, offsets_end - offsets_begin);
    auto door_bytes = rom.read_array<uint8_t>(doors_begin, doors_end - doors_begin);
    m_doors = Doors(offset_bytes, door_bytes);
    m_doors_orig = m_doors;
    return true;
}

bool RoomData::RomLoadGfxSwapData(const Rom& rom)
{
    uint32_t flags_begin = Disasm::ReadOffset16(rom, RomLabels::Rooms::GFX_SWAP_FLAGS);
    uint32_t locked_door_flags_begin = Disasm::ReadOffset16(rom, RomLabels::Rooms::GFX_SWAP_LOCKED_DOOR_FLAGS_LEA1);
    uint32_t tree_flags_begin = Disasm::ReadOffset16(rom, RomLabels::Rooms::GFX_SWAP_TREE_FLAGS);
    uint32_t swap_table_begin = Disasm::ReadOffset16(rom, RomLabels::Rooms::GFX_SWAP_TABLE);
    uint32_t swap_table_end = rom.get_section(RomLabels::Rooms::GFX_SWAP_SECTION).end;
    auto flag_bytes = rom.read_array<uint8_t>(flags_begin, locked_door_flags_begin - flags_begin);
    auto door_bytes = rom.read_array<uint8_t>(locked_door_flags_begin, tree_flags_begin - locked_door_flags_begin);
    auto tree_bytes = rom.read_array<uint8_t>(tree_flags_begin, swap_table_begin - tree_flags_begin);
    m_gfxswaps = TileSwaps(rom.read_array<uint8_t>(swap_table_begin, swap_table_end - swap_table_begin));
    m_gfxswap_flags = DecodeGfxSwap(flag_bytes);
    m_gfxswap_locked_door_flags = DecodeGfxSwap(door_bytes);
    m_gfxswap_big_tree_flags = DecodeTreeWarp(tree_bytes);
    m_gfxswap_flags_orig = m_gfxswap_flags;
    m_gfxswap_locked_door_flags_orig = m_gfxswap_locked_door_flags;
    m_gfxswap_big_tree_flags_orig = m_gfxswap_big_tree_flags;
    m_gfxswaps_orig = m_gfxswaps;
    return true;
}

bool RoomData::RomLoadMiscData(const Rom& rom)
{
    uint32_t shops_begin = Disasm::ReadOffset16(rom, RomLabels::Rooms::SHOP_LIST_LEA1);
    uint32_t shops_end = rom.get_section(RomLabels::Rooms::SHOP_LIST_SECTION).end;
    uint32_t lifestock_begin = Disasm::ReadOffset16(rom, RomLabels::Rooms::LIFESTOCK_SOLD_FLAGS);
    uint32_t lifestock_end = rom.get_section(RomLabels::Rooms::LIFESTOCK_SOLD_FLAGS_SECTION).end;
    uint32_t trees_begin = Disasm::ReadOffset16(rom, RomLabels::Rooms::BIG_TREE_LOCATIONS);
    uint32_t trees_end = rom.get_section(RomLabels::Rooms::BIG_TREE_LOCATIONS_SECTION).end;
    uint32_t lantern_begin = Disasm::ReadOffset16(rom, RomLabels::Rooms::LANTERN_ROOM_FLAGS);
    uint32_t lantern_end = rom.get_section(RomLabels::Rooms::LANTERN_ROOM_FLAGS_SECTION).end;

    auto shops_bytes = rom.read_array<uint8_t>(shops_begin, shops_end - shops_begin);
    auto lifestock_bytes = rom.read_array<uint8_t>(lifestock_begin, lifestock_end - lifestock_begin);
    auto trees_bytes = rom.read_array<uint8_t>(trees_begin, trees_end - trees_begin);
    auto lantern_bytes = rom.read_array<uint8_t>(lantern_begin, lantern_end - lantern_begin);
    m_shop_list = DecodeToSet(shops_bytes, true);
    m_lifestock_sold_flags = DecodeToMap(lifestock_bytes, m_lifestock_sold_flag_order);
    m_big_tree_list = DecodeToSet(trees_bytes, false);
    m_lantern_flag_list = DecodeToMap(lantern_bytes, m_lantern_flag_order);
    
    m_shop_list_orig = m_shop_list;
    m_lifestock_sold_flags_orig = m_lifestock_sold_flags;
    m_big_tree_list_orig = m_big_tree_list;
    m_lantern_flag_list_orig = m_lantern_flag_list;
    return true;
}

bool RoomData::AsmSaveMaps(const std::filesystem::path& dir)
{
    try
    {
        AsmFile file;
        file.WriteFileHeader(m_map_data_filename, "Map data include file");
        for (const auto& name : m_map_order)
        {
            const auto map = m_maps.at(name);
            file << AsmFile::Label(name) << AsmFile::IncludeFile(map->GetFilename(), AsmFile::FileType::BINARY);
            if (!map->Save(dir))
            {
                return false;
            }
        }
        file.WriteFile(dir / m_map_data_filename);
        return true;
    }
    catch (const std::exception&)
    {
    }
    return false;
}

bool RoomData::AsmSaveRoomData(const std::filesystem::path& dir)
{
    try
    {
        AsmFile file;
        file.WriteFileHeader(m_room_data_filename, "Room data include file");
        for (const auto& room : m_roomlist)
        {
            auto params = room->GetParams();
            file << AsmFile::Label(room->name) << room->map << params;
        }
        auto f = dir / m_room_data_filename;
        file.WriteFile(f);
        return true;
    }
    catch (const std::exception&)
    {
    }
    return false;
}

bool RoomData::AsmSaveRoomConstants(const std::filesystem::path& dir)
{
    // Nothing to write for ROM-loaded projects, which never had an include file. Do not
    // create an empty one - the disassembly's copy is the authority in that case.
    if (m_room_constants.empty() || m_room_constants_filename.empty())
    {
        return true;
    }
    try
    {
        // Emitted in room order so the file reads as a map of the game, matching how the
        // disassembly maintains it by hand.
        std::vector<std::pair<std::string, uint16_t>> sorted(m_room_constants.cbegin(), m_room_constants.cend());
        std::sort(sorted.begin(), sorted.end(), [](const auto& lhs, const auto& rhs)
        {
            return std::tie(lhs.second, lhs.first) < std::tie(rhs.second, rhs.first);
        });
        AsmFile file;
        file.WriteFileHeader(m_room_constants_filename, "Room index constants");
        for (const auto& c : sorted)
        {
            file << AsmFile::Define(c.first, c.second);
        }
        return file.WriteFile(dir / m_room_constants_filename);
    }
    catch (const std::exception&)
    {
    }
    return false;
}

bool RoomData::AsmSaveWarpData(const std::filesystem::path& dir)
{
    auto warp_bytes = m_warps.GetWarpBytes();
    auto fall_bytes = m_warps.GetFallBytes();
    auto climb_bytes = m_warps.GetClimbBytes();
    auto transition_bytes = m_warps.GetTransitionBytes();

    WriteBytes(warp_bytes, dir / m_warp_data_filename);
    WriteBytes(fall_bytes, dir / m_fall_data_filename);
    WriteBytes(climb_bytes, dir / m_climb_data_filename);
    WriteBytes(transition_bytes, dir / m_transition_data_filename);

    return true;
}

bool RoomData::AsmSaveRoomPalettes(const std::filesystem::path& dir)
{
    try
    {
        AsmFile file;
        file.WriteFileHeader(m_palette_data_filename, "Room palette data include file");
        for (const auto& palette : m_room_pals)
        {
            if (!palette->Save(dir))
            {
                return false;
            }
            file << AsmFile::Label(palette->GetName()) << AsmFile::IncludeFile(palette->GetFilename(), AsmFile::FileType::BINARY);
        }
        file.WriteFile(dir / m_palette_data_filename);
        return true;
    }
    catch (const std::exception&)
    {
    }
    return false;
}

bool RoomData::AsmSaveMiscPaletteData(const std::filesystem::path& dir)
{
    m_labrynth_lit_palette->Save(dir);

    auto combine_palette_array = [](std::vector<std::shared_ptr<PaletteEntry>>& pals)
    {
        std::vector<uint8_t> ret;
        for (auto& p : pals)
        {
            auto bytes = p->GetBytes();
            ret.insert(ret.end(), bytes->begin(), bytes->end());
        }
        return ret;
    };
    auto lava_pal_bytes = combine_palette_array(m_lava_palette);
    auto warp_pal_bytes = combine_palette_array(m_warp_palette);

    WriteBytes(lava_pal_bytes, dir / m_lava_pal_data_filename);
    WriteBytes(warp_pal_bytes, dir / m_warp_pal_data_filename);
    return true;
}

bool RoomData::AsmSaveBlocksetPointerData(const std::filesystem::path& dir)
{
    try
    {
        AsmFile pri_file;
        AsmFile sec_file;
        pri_file.WriteFileHeader(m_blockset_pri_ptr_filename, "Blockset primary pointer file");
        sec_file.WriteFileHeader(m_blockset_sec_ptr_filename, "Blockset secondary pointer file");

        pri_file << AsmFile::Label(RomLabels::Blocksets::POINTER) << RomLabels::Blocksets::PRI_LABEL;
        pri_file << AsmFile::Label(RomLabels::Blocksets::PRI_LABEL);

        int pri_ptr_count = 0;
        int pri = -1;
        for (const auto& bs : m_blocksets)
        {
            if (bs.first.first != pri)
            {
                pri = bs.first.first;
                auto name = StrPrintf(RomLabels::Blocksets::SEC_LABEL, (pri & 0x1F) + 1);
                if (pri > 0x1F)
                {
                    name += "A";
                }
                do
                {
                    pri_file << name;
                } while (++pri_ptr_count < (pri + 1));
                sec_file << AsmFile::Label(name);
            }
            sec_file << bs.second->GetName();
        }
        while (pri_ptr_count++ < 64)
        {
            pri_file << m_blocksets.begin()->second->GetName();
        }

        auto prifname = dir / m_blockset_pri_ptr_filename;
        auto secfname = dir / m_blockset_sec_ptr_filename;
        pri_file.WriteFile(prifname);
        sec_file.WriteFile(secfname);
        return true;
    }
    catch (...)
    {
    }
    return false;
}

bool RoomData::AsmSaveBlocksetData(const std::filesystem::path& dir)
{
    try
    {
        AsmFile file;
        file.WriteFileHeader(m_blockset_data_filename, "Blockset data include file");
        for (const auto& bs : m_blocksets)
        {
            file << AsmFile::Label(bs.second->GetName()) << AsmFile::IncludeFile(bs.second->GetFilename(), AsmFile::FileType::BINARY);
            bs.second->Save(dir);
        }
        auto incfname = dir / m_blockset_data_filename;
        file.WriteFile(incfname);
        return true;
    }
    catch (...)
    {
    }
    return false;
}

bool RoomData::AsmSaveTilesetData(const std::filesystem::path& dir)
{
    try
    {
        AsmFile file;
        file.WriteFileHeader(m_tileset_data_filename, "Tileset data include file");
        for (const auto& ts : m_tilesets)
        {
            file << AsmFile::Label(ts.second->GetName()) << AsmFile::IncludeFile(ts.second->GetFilename(), AsmFile::FileType::BINARY);
            ts.second->Save(dir);
        }
        file << AsmFile::Align(2);
        for (const auto& ts : m_animated_ts)
        {
            file << AsmFile::Label(ts.second->GetName()) << AsmFile::IncludeFile(ts.second->GetFilename(), AsmFile::FileType::BINARY);
            ts.second->Save(dir);
        }
        file << AsmFile::Label(m_intro_font->GetName()) << AsmFile::IncludeFile(m_intro_font->GetFilename(), AsmFile::FileType::BINARY);
        m_intro_font->Save(dir);
        auto incfname = dir / m_tileset_data_filename;
        file.WriteFile(incfname);
        return true;
    }
    catch (...)
    {
    }
    return false;
}

bool RoomData::AsmSaveTilesetPointerData(const std::filesystem::path& dir)
{
    try
    {
        AsmFile file;
        file.WriteFileHeader(m_tileset_ptrtab_filename, "Tileset pointer table file");
        
        file << AsmFile::Label(RomLabels::Tilesets::PTR_LOC);
        file << RomLabels::Tilesets::PTRTAB_BEGIN_LOC;

        for (const auto& ts : m_animated_ts)
        {
            file << AsmFile::Label(ts.second->GetPointerName()) << ts.second->GetName();
        }
        file << AsmFile::Label(m_intro_font->GetPointerName()) << m_intro_font->GetName();
        file << AsmFile::Label(RomLabels::Tilesets::PTRTAB_BEGIN_LOC);
        unsigned int i = 0;
        for (const auto& ts : m_tilesets)
        {
            do
            {
                file << ts.second->GetName();
            } while (i++ < ts.first);
        }
        while (i++ < 32)
        {
            file << m_animated_ts_by_name.begin()->first;
        }

        auto incfname = dir / m_tileset_ptrtab_filename;
        file.WriteFile(incfname);
        return true;
    }
    catch (...)
    {
    }
    return false;
}

bool RoomData::AsmSaveAnimatedTilesetData(const std::filesystem::path& dir)
{
    try
    {
        AsmFile file;
        file.WriteFileHeader(m_tileset_anim_filename, "Animated tileset definition file");

        std::vector<uint8_t> idxs;
        for (const auto& ts : m_animated_ts)
        {
            idxs.push_back(ts.second->GetData()->GetBaseTileset());
        }
        idxs.push_back(0xFF);
        file << AsmFile::Label(RomLabels::Tilesets::ANIM_IDX_LOC) << idxs;
        file << AsmFile::Align(2) << AsmFile::Label(RomLabels::Tilesets::ANIM_LIST_LOC);

        for (const auto& ts : m_animated_ts)
        {
            auto ats = ts.second->GetData();
            file << ats->GetBaseBytes() << ats->GetFrameSizeBytes()
                << ats->GetAnimationSpeed() << ats->GetAnimationFrames()
                << ts.second->GetPointerName();
        }
        auto f = dir / m_tileset_anim_filename;
        file.WriteFile(f);
        return true;
    }
    catch (const std::exception&)
    {
    }
    return false;
}

bool RoomData::AsmSaveChestData(const std::filesystem::path& dir)
{
    auto result = m_chests.GetData(static_cast<int>(GetRoomCount()));
    WriteBytes(result.first, dir / m_chest_offset_data_filename);
    WriteBytes(result.second, dir / m_chest_data_filename);
    return true;
}

bool RoomData::AsmSaveDoorData(const std::filesystem::path& dir)
{
    auto result = m_doors.GetData(static_cast<int>(GetRoomCount()));
    WriteBytes(result.first, dir / m_door_offset_data_filename);
    WriteBytes(result.second, dir / m_door_table_data_filename);
    return true;
}

bool RoomData::AsmSaveGfxSwapData(const std::filesystem::path& dir)
{
    WriteBytes(EncodeGfxSwap(m_gfxswap_flags), dir / m_gfxswap_flag_data_filename);
    WriteBytes(EncodeGfxSwap(m_gfxswap_locked_door_flags), dir / m_gfxswap_locked_door_flag_data_filename);
    WriteBytes(EncodeTreeWarp(m_gfxswap_big_tree_flags), dir / m_gfxswap_big_tree_flag_data_filename);
    WriteBytes(m_gfxswaps.GetData(), dir / m_gfxswap_table_data_filename);
    return true;
}

bool RoomData::AsmSaveMiscData(const std::filesystem::path& dir)
{
    WriteBytes(EncodeFromSet(m_shop_list, true), dir / m_shop_table_data_filename);
    WriteBytes(EncodeFromMap(m_lifestock_sold_flags, m_lifestock_sold_flag_order), dir / m_lifestock_sold_flag_data_filename);
    WriteBytes(EncodeFromSet(m_big_tree_list, false), dir / m_bigtree_data_filename);
    WriteBytes(EncodeFromMap(m_lantern_flag_list, m_lantern_flag_order), dir / m_lantern_flag_data_filename);
    return true;
}

bool RoomData::RomPrepareInjectMiscWarp(const Rom& rom)
{
    auto fall_bytes = m_warps.GetFallBytes();
    auto climb_bytes = m_warps.GetClimbBytes();
    auto transition_bytes = m_warps.GetTransitionBytes();
    ByteVectorPtr pend_write = std::make_shared<ByteVector>(fall_bytes);
    pend_write->insert(pend_write->end(), climb_bytes.begin(), climb_bytes.end());
    pend_write->insert(pend_write->end(), transition_bytes.begin(), transition_bytes.end());
    m_pending_writes.push_back({ RomLabels::Rooms::MISC_WARP_SECTION, pend_write });

    uint32_t fall_addr = rom.get_section(RomLabels::Rooms::MISC_WARP_SECTION).begin;
    uint32_t climb_addr = fall_addr + static_cast<uint32_t>(fall_bytes.size());
    uint32_t transition_addr = climb_addr + static_cast<uint32_t>(climb_bytes.size());

    m_pending_writes.push_back(Asm::WriteOffset16(rom, RomLabels::Rooms::FALL_TABLE_LEA_LOC, fall_addr));
    m_pending_writes.push_back(Asm::WriteOffset16(rom, RomLabels::Rooms::CLIMB_TABLE_LEA_LOC, climb_addr));
    m_pending_writes.push_back(Asm::WriteOffset16(rom, RomLabels::Rooms::TRANSITION_TABLE_LEA_LOC1, transition_addr));
    m_pending_writes.push_back(Asm::WriteOffset16(rom, RomLabels::Rooms::TRANSITION_TABLE_LEA_LOC2, transition_addr));

    return true;
}

bool RoomData::RomPrepareInjectRoomData(const Rom& rom)
{
    std::map<std::string, uint32_t> map_addrs;
    std::vector<uint8_t> map_bytes;
    std::vector<uint8_t> pal_bytes;
    auto bytes = std::make_shared<std::vector<uint8_t>>();
    uint32_t roomlist_size = static_cast<uint32_t>(m_roomlist.size()) * 8;
    uint32_t data_begin = rom.get_section(RomLabels::Rooms::ROOM_DATA_SECTION).begin;
    auto warp_bytes = m_warps.GetWarpBytes();
    for (const auto& name : m_map_order)
    {
        const auto map = m_maps.at(name);
        map_addrs.insert({ name, static_cast<uint32_t>(map_bytes.size() + roomlist_size + data_begin) });
        auto mbytes = map->GetBytes();
        map_bytes.insert(map_bytes.end(), mbytes->begin(), mbytes->end());
    }
    for (const auto& room : m_roomlist)
    {
        auto mapaddr = Split<uint8_t>(map_addrs[room->map]);
        auto params = room->GetParams();
        bytes->insert(bytes->end(), mapaddr.begin(), mapaddr.end());
        bytes->insert(bytes->end(), params.begin(), params.end());
    }
    bytes->insert(bytes->end(), map_bytes.begin(), map_bytes.end());
    // Alignment correction
    if ((bytes->size() & 1) == 1)
    {
        bytes->push_back(0xFF);
    }
    uint32_t pal_begin = data_begin + static_cast<uint32_t>(bytes->size());
    for (auto& pal : m_room_pals)
    {
        auto pbytes = pal->GetBytes();
        bytes->insert(bytes->end(), pbytes->begin(), pbytes->end());
    }
    uint32_t warp_begin = data_begin + static_cast<uint32_t>(bytes->size());
    bytes->insert(bytes->end(), warp_bytes.begin(), warp_bytes.end());
    m_pending_writes.push_back({ RomLabels::Rooms::ROOM_DATA_SECTION, bytes });
    m_pending_writes.push_back({ RomLabels::Rooms::ROOM_DATA_PTR, std::make_shared<std::vector<uint8_t>>(Split<uint8_t>(data_begin)) });
    m_pending_writes.push_back({ RomLabels::Rooms::ROOM_PALS_PTR, std::make_shared<std::vector<uint8_t>>(Split<uint8_t>(pal_begin)) });
    m_pending_writes.push_back({ RomLabels::Rooms::ROOM_EXITS_PTR, std::make_shared<std::vector<uint8_t>>(Split<uint8_t>(warp_begin)) });
    return true;
}

bool RoomData::RomPrepareInjectMiscPaletteData(const Rom& /*rom*/)
{
    auto combine_palette_array = [](std::vector<std::shared_ptr<PaletteEntry>>& pals)
    {
        std::shared_ptr<std::vector<uint8_t>> ret = std::make_shared<std::vector<uint8_t>>();
        for (auto& p : pals)
        {
            auto bytes = p->GetBytes();
            ret->insert(ret->end(), bytes->begin(), bytes->end());
        }
        return ret;
    };
    auto lantern_pal_bytes = m_labrynth_lit_palette->GetBytes();
    auto lava_pal_bytes = combine_palette_array(m_lava_palette);
    auto warp_pal_bytes = combine_palette_array(m_warp_palette);

    m_pending_writes.push_back({ RomLabels::Rooms::PALETTE_LANTERN, lantern_pal_bytes });
    m_pending_writes.push_back({ RomLabels::Rooms::PALETTE_LAVA, lava_pal_bytes });
    m_pending_writes.push_back({ RomLabels::Rooms::PALETTE_WARP, warp_pal_bytes });

    return true;
}

bool RoomData::RomPrepareInjectBlocksetData(const Rom& rom)
{
    std::map<std::string, uint32_t> blockset_addrs;
    uint32_t base = rom.get_section(RomLabels::Blocksets::SECTION).begin;
    uint32_t pri_size = (64 + 1) * 4;
    uint32_t sec_size = static_cast<uint32_t>(m_blocksets.size()) * 4;
    uint32_t blockset_data_offset = base + pri_size + sec_size;
    ByteVectorPtr bytes = std::make_shared<ByteVector>();
    ByteVector blocks;
    ByteVector sec;
    auto start_ptr = Split<uint8_t, uint32_t>(base + 4);
    bytes->insert(bytes->end(), start_ptr.begin(), start_ptr.end());
    int pri_ptr_count = 0;
    int pri = -1;
    int idx = 0;
    for (const auto& bs : m_blocksets)
    {
        blockset_addrs.insert({ bs.second->GetName(), static_cast<uint32_t>(blocks.size() + blockset_data_offset)});
        auto data = bs.second->GetBytes();
        blocks.insert(blocks.end(), data->begin(), data->end());
    }
    for (const auto& bs : m_blocksets)
    {
        if (bs.first.first != pri)
        {
            pri = bs.first.first;
            auto secptr = Split<uint8_t, uint32_t>(base + pri_size + idx * 4);
            do
            {
                bytes->insert(bytes->end(), secptr.begin(), secptr.end());
            } while (++pri_ptr_count < (pri + 1));
        }
        auto bsptr = Split<uint8_t, uint32_t>(blockset_addrs[bs.second->GetName()]);
        sec.insert(sec.end(), bsptr.begin(), bsptr.end());
        idx++;
    }
    auto bsptr = Split<uint8_t, uint32_t>(blockset_addrs.begin()->second);
    while (pri_ptr_count++ < 64)
    {
        bytes->insert(bytes->end(), bsptr.begin(), bsptr.end());
    }
    bytes->insert(bytes->end(), sec.begin(), sec.end());
    bytes->insert(bytes->end(), blocks.begin(), blocks.end());
    m_pending_writes.push_back({ RomLabels::Blocksets::SECTION, bytes });
    return true;
}

bool RoomData::RomPrepareInjectTilesetData(const Rom& rom)
{
    const uint32_t tilesets_begin = rom.get_section(RomLabels::Tilesets::SECTION).begin;
    auto bytes = std::make_shared<ByteVector>();
    ByteVector tilesets;
    const uint32_t misc_pointer_space = static_cast<uint32_t>((2 + m_animated_ts.size()) * sizeof(uint32_t));
    const uint32_t tileset_pointer_space = 32 * sizeof(uint32_t);
    const uint32_t tileset_base = tilesets_begin + misc_pointer_space + tileset_pointer_space;
    std::map<std::string, uint32_t> addrs;

    for (const auto& ts : m_tilesets_by_name)
    {
        addrs[ts.first] = tileset_base + static_cast<uint32_t>(tilesets.size());
        auto data = ts.second->GetBytes();
        tilesets.insert(tilesets.end(), data->cbegin(), data->cend());
    }
    if ((tilesets.size() & 1) == 1)
    {
        tilesets.push_back(0xFF);
    }
    for (const auto& ts : m_animated_ts_by_name)
    {
        addrs[ts.first] = tileset_base + static_cast<uint32_t>(tilesets.size());
        auto data = ts.second->GetBytes();
        tilesets.insert(tilesets.end(), data->cbegin(), data->cend());
    }
    addrs[m_intro_font->GetName()] = tileset_base + static_cast<uint32_t>(tilesets.size());
    auto data = m_intro_font->GetBytes();
    tilesets.insert(tilesets.end(), data->cbegin(), data->cend());

    const auto insert_pointer = [](ByteVectorPtr& dest, uint32_t value)
    {
        auto ptrbytes = Split<uint8_t, uint32_t>(value);
        dest->insert(dest->end(), ptrbytes.cbegin(), ptrbytes.cend());
    };

    insert_pointer(bytes, static_cast<uint32_t>(tilesets_begin + misc_pointer_space));
    for (const auto& ts : m_animated_ts_by_name)
    {
        insert_pointer(bytes, addrs.at(ts.first));
    }
    insert_pointer(bytes, addrs.at(m_intro_font->GetName()));

    int i = 0;
    for (const auto& ts : m_tilesets)
    {
        do
        {
            insert_pointer(bytes, addrs.at(ts.second->GetName()));
        } while (i++ < ts.first);
    }
    while (i++ < 32)
    {
        insert_pointer(bytes, addrs.at(m_animated_ts_by_name.begin()->first));
    }

    bytes->insert(bytes->end(), tilesets.cbegin(), tilesets.cend());

    m_pending_writes.push_back({ RomLabels::Tilesets::SECTION, bytes });

    return true;
}

bool RoomData::RomPrepareInjectAnimatedTilesetData(const Rom& rom)
{
    const std::size_t tilesets_begin = rom.get_section(RomLabels::Tilesets::SECTION).begin;

    ByteVectorPtr bytes = std::make_shared<ByteVector>();
    for (const auto& ts : m_animated_ts)
    {
        bytes->push_back(ts.second->GetData()->GetBaseTileset());
    }
    bytes->push_back(0xFF);

    if ((bytes->size() & 1) == 1)
    {
        bytes->push_back(0xFF);
    }

    int i = 1;
    for (const auto& ts : m_animated_ts)
    {
        bytes->push_back(ts.second->GetData()->GetBaseBytes() >> 8);
        bytes->push_back(ts.second->GetData()->GetBaseBytes() & 0xFF);
        bytes->push_back(ts.second->GetData()->GetFrameSizeBytes() >> 8);
        bytes->push_back(ts.second->GetData()->GetFrameSizeBytes() & 0xFF);
        bytes->push_back(ts.second->GetData()->GetAnimationSpeed());
        bytes->push_back(ts.second->GetData()->GetAnimationFrames());
        auto ptr = Split<uint8_t, uint32_t>(static_cast<uint32_t>(tilesets_begin + (i * sizeof(uint32_t))));
        bytes->insert(bytes->end(), ptr.cbegin(), ptr.cend());
        i++;
    }

    m_pending_writes.push_back({ RomLabels::Tilesets::ANIM_DATA_LOC, bytes });

    return true;
}

bool RoomData::RomPrepareInjectChestData(const Rom& rom)
{
    auto results = m_chests.GetData(static_cast<int>(GetRoomCount()));
    uint32_t offsets_begin = rom.get_section(RomLabels::Rooms::CHEST_SECTION).begin;
    uint32_t chests_begin = offsets_begin + static_cast<uint32_t>(results.first.size());
    auto data = std::make_shared<ByteVector>(results.first);
    data->insert(data->end(), results.second.begin(), results.second.end());
    m_pending_writes.push_back(Asm::WriteOffset16(rom, RomLabels::Rooms::CHEST_OFFSETS, offsets_begin));
    m_pending_writes.push_back(Asm::WriteOffset16(rom, RomLabels::Rooms::CHEST_CONTENTS, chests_begin));
    m_pending_writes.push_back({ RomLabels::Rooms::CHEST_SECTION, data });
    return true;
}

bool RoomData::RomPrepareInjectDoorData(const Rom& rom)
{
    auto result = m_doors.GetData(static_cast<int>(GetRoomCount()));
    uint32_t offsets_begin = rom.get_section(RomLabels::Rooms::DOOR_TABLE_SECTION).begin;
    uint32_t doors_begin = offsets_begin + static_cast<uint32_t>(result.first.size());
    auto data = std::make_shared<ByteVector>(result.first);
    data->insert(data->end(), result.second.begin(), result.second.end());
    m_pending_writes.push_back(Asm::WriteOffset16(rom, RomLabels::Rooms::DOOR_OFFSET_TABLE, offsets_begin));
    m_pending_writes.push_back(Asm::WriteOffset16(rom, RomLabels::Rooms::DOOR_TABLE, doors_begin));
    m_pending_writes.push_back({ RomLabels::Rooms::DOOR_TABLE_SECTION, data });
    return true;
}

bool RoomData::RomPrepareInjectGfxSwapData(const Rom& rom)
{
    auto flag_bytes = EncodeGfxSwap(m_gfxswap_flags);
    auto door_bytes = EncodeGfxSwap(m_gfxswap_locked_door_flags);
    auto tree_bytes = EncodeTreeWarp(m_gfxswap_big_tree_flags);
    auto table_bytes = m_gfxswaps.GetData();
    uint32_t flags_begin = rom.get_section(RomLabels::Rooms::GFX_SWAP_SECTION).begin;
    uint32_t doors_begin = flags_begin + static_cast<uint32_t>(flag_bytes.size());
    uint32_t trees_begin = doors_begin + static_cast<uint32_t>(door_bytes.size());
    uint32_t table_begin = trees_begin + static_cast<uint32_t>(tree_bytes.size());
    auto data = std::make_shared<ByteVector>(flag_bytes);
    data->insert(data->end(), door_bytes.begin(), door_bytes.end());
    data->insert(data->end(), tree_bytes.begin(), tree_bytes.end());
    data->insert(data->end(), table_bytes.begin(), table_bytes.end());
    m_pending_writes.push_back(Asm::WriteOffset16(rom, RomLabels::Rooms::GFX_SWAP_FLAGS, flags_begin));
    m_pending_writes.push_back(Asm::WriteOffset16(rom, RomLabels::Rooms::GFX_SWAP_LOCKED_DOOR_FLAGS_LEA1, doors_begin));
    m_pending_writes.push_back(Asm::WriteOffset16(rom, RomLabels::Rooms::GFX_SWAP_LOCKED_DOOR_FLAGS_LEA2, doors_begin));
    m_pending_writes.push_back(Asm::WriteOffset16(rom, RomLabels::Rooms::GFX_SWAP_TREE_FLAGS, trees_begin));
    m_pending_writes.push_back(Asm::WriteOffset16(rom, RomLabels::Rooms::GFX_SWAP_TABLE, table_begin));
    m_pending_writes.push_back({ RomLabels::Rooms::GFX_SWAP_SECTION, data });
    return true;
}

bool RoomData::RomPrepareInjectMiscData(const Rom& rom)
{
    // The tree-warp clearing room action scans BigTreeLocations with its own count (move.w
    // #count-1,d7, DoCustomRoomActions): a ROM's code keeps it, so the list keeps its length
    if (m_big_tree_list != m_big_tree_list_orig)
    {
        const auto count = RoomActions::RomBigTreeCount(rom);
        if (count && static_cast<int64_t>(m_big_tree_list.size()) != *count)
        {
            throw std::runtime_error(StrPrintf("has_warp_tree: %zu rooms are big-tree rooms, and the ROM's tree-warp clearing "
                "(DoCustomRoomActions) scans %lld: a ROM's code keeps its count. Keep %lld big-tree rooms, or change them in a "
                "disassembly project or an assets archive.", m_big_tree_list.size(), static_cast<long long>(*count),
                static_cast<long long>(*count)));
        }
    }
    auto shop_bytes = std::make_shared<ByteVector>(EncodeFromSet(m_shop_list, true));
    auto lifestock_bytes = std::make_shared<ByteVector>(EncodeFromMap(m_lifestock_sold_flags, m_lifestock_sold_flag_order));
    auto tree_bytes = std::make_shared<ByteVector>(EncodeFromSet(m_big_tree_list, false));
    auto lantern_bytes = std::make_shared<ByteVector>(EncodeFromMap(m_lantern_flag_list, m_lantern_flag_order));
    uint32_t shops_begin = rom.get_section(RomLabels::Rooms::SHOP_LIST_SECTION).begin;
    uint32_t lifestock_begin = rom.get_section(RomLabels::Rooms::LIFESTOCK_SOLD_FLAGS_SECTION).begin;
    uint32_t trees_begin = rom.get_section(RomLabels::Rooms::BIG_TREE_LOCATIONS_SECTION).begin;
    uint32_t lantern_begin = rom.get_section(RomLabels::Rooms::LANTERN_ROOM_FLAGS_SECTION).begin;

    m_pending_writes.push_back(Asm::WriteOffset16(rom, RomLabels::Rooms::SHOP_LIST_LEA1, shops_begin));
    m_pending_writes.push_back(Asm::WriteOffset16(rom, RomLabels::Rooms::SHOP_LIST_LEA2, shops_begin));
    m_pending_writes.push_back(Asm::WriteOffset16(rom, RomLabels::Rooms::LIFESTOCK_SOLD_FLAGS, lifestock_begin));
    m_pending_writes.push_back(Asm::WriteOffset16(rom, RomLabels::Rooms::BIG_TREE_LOCATIONS, trees_begin));
    m_pending_writes.push_back(Asm::WriteOffset16(rom, RomLabels::Rooms::LANTERN_ROOM_FLAGS, lantern_begin));
    m_pending_writes.push_back({ RomLabels::Rooms::SHOP_LIST_SECTION, shop_bytes });
    m_pending_writes.push_back({ RomLabels::Rooms::LIFESTOCK_SOLD_FLAGS_SECTION, lifestock_bytes });
    m_pending_writes.push_back({ RomLabels::Rooms::BIG_TREE_LOCATIONS_SECTION, tree_bytes });
    m_pending_writes.push_back({ RomLabels::Rooms::LANTERN_ROOM_FLAGS_SECTION, lantern_bytes });
    return true;
}

void RoomData::CheckRoomPalettes() const
{
    // GetPaletteForRoom assumes every room's palette exists, so data that breaks that (a
    // damaged ROM) is refused when loaded, where OpenPartial can report it.
    for (const auto& r : m_roomlist)
    {
        if (r->room_palette >= m_room_pals.size() || !m_room_pals[r->room_palette])
        {
            throw std::runtime_error(StrPrintf("Room %d uses room palette %d, but there are only %d",
                r->index, r->room_palette, static_cast<int>(m_room_pals.size())));
        }
    }
}

void RoomData::UpdateTilesetRecommendedPalettes()
{
    std::vector<std::string> palettes;
    for (const auto& p : GetAllPalettes())
    {
        palettes.push_back(p.first);
    }
    std::unordered_map<uint8_t, std::unordered_map<uint8_t, int>> frequencies;
    for (const auto& r : m_roomlist)
    {
        frequencies[r->tileset][r->room_palette]++;
    }
    for (const auto& freqs : frequencies)
    {
        // Looked up rather than GetTileset, which assumes the tileset exists: a room naming
        // one that does not (a damaged ROM) has nothing to recommend palettes for.
        const auto ts_it = m_tilesets.find(freqs.first);
        if (ts_it == m_tilesets.cend() || !ts_it->second)
        {
            continue;
        }
        const auto& ts = ts_it->second;
        std::vector<std::pair<uint8_t, int>> freqlist(freqs.second.cbegin(), freqs.second.cend());
        std::sort(freqlist.begin(), freqlist.end(), [](const auto& lhs, const auto& rhs) {
            return lhs.second > rhs.second;
            });
        std::vector<std::string> recommended_pals;
        for (const auto& f : freqlist)
        {
            // A room may name a palette that does not exist; it recommends nothing.
            if (f.first >= m_room_pals.size() || !m_room_pals[f.first])
            {
                continue;
            }
            auto p = GetRoomPalette(f.first);
            recommended_pals.push_back(p->GetName());
        }
        ts->SetAllPalettes(palettes);
        ts->SetRecommendedPalettes(recommended_pals, true);
        for (const auto& a : m_animated_ts)
        {
            if (a.first.first == freqs.first)
            {
                a.second->SetAllPalettes(palettes);
                a.second->SetRecommendedPalettes(recommended_pals, true);
            }
        }
    }
}

void RoomData::ResetTilesetDefaultPalettes()
{
    for (const auto& ts : m_tilesets_by_name)
    {
        if (ts.second->GetRecommendedPalettes().size() == 0)
        {
            ts.second->SetDefaultPalette(m_room_pals.front()->GetName());
        }
        else
        {
            ts.second->SetDefaultPalette(ts.second->GetRecommendedPalettes().front());
        }
    }
}


namespace {

// The opcode words of the instructions holding the room effects, as the routines are
// assembled. A routine is only read from, or written to, if all of its opcodes match.
constexpr uint16_t OP_CMPI_W_ABS_L = 0x0C79;      // cmpi.w #imm,(abs).l
constexpr uint16_t OP_ANDI_B_D0 = 0x0200;         // andi.b #imm,d0
constexpr uint16_t OP_ANDI_W_D0 = 0x0240;         // andi.w #imm,d0
constexpr uint16_t OP_LSR_B_D0 = 0xE008;          // lsr.b #n,d0
constexpr uint16_t OP_LSR_COUNT_MASK = 0x0E00;    // ...with n in bits 9-11, where 0 means 8
constexpr uint16_t OP_MOVE_L_IMM_ABS_L = 0x23FC;  // move.l #imm,(abs).l
constexpr uint16_t OP_MOVE_B_IMM_A4_INC = 0x18FC; // move.b #imm,(a4)+
// A VDP command long writing CRAM: the address sits in bits 16-29, and CRAM is 0x80 bytes.
constexpr uint32_t VDP_CRAM_WRITE = 0xC0000000;
constexpr uint32_t VDP_CRAM_WRITE_MASK = 0xFF80FFFF;
// Written into a routine's room test to switch its effect off: no room has this number.
constexpr uint16_t NO_ROOM = 0xFFFF;

const char* const PALETTE_ANIMATION_KEY = "palette_animation";
const char* const PALETTE_KEY = "palette";
const char* const SLOTS_KEY = "slots";
const char* const FRAME_DELAY_KEY = "frame_delay";
const char* const TILE_ANIMATION_FRAME_COUNT_KEY = "tile_animation_frame_count";

// CheckAndDoLavaPaletteFx steps when (counter & step_mask) == 0 and takes the table
// offset as (counter & phase_mask) >> shift, each table entry being two colours (4
// bytes). With frame_delay = 2^k that is step_mask = 2^k - 1, phase_mask = 7 << k and
// shift = k - 2: the counter is a byte, so k <= 5, and lsr cannot shift by 0, so k >= 3.
struct PaletteAnimationTiming
{
    uint8_t step_mask;
    uint16_t phase_mask;
    uint8_t shift;
};

std::optional<PaletteAnimationTiming> EncodePaletteAnimationTiming(uint16_t frame_delay)
{
    for (uint8_t k = 3; k <= 5; ++k)
    {
        if (frame_delay == (1u << k))
        {
            return PaletteAnimationTiming{ static_cast<uint8_t>(frame_delay - 1),
                static_cast<uint16_t>(7u << k), static_cast<uint8_t>(k - 2) };
        }
    }
    return std::nullopt;
}

std::optional<uint16_t> DecodePaletteAnimationTiming(const PaletteAnimationTiming& timing)
{
    const uint16_t frame_delay = static_cast<uint16_t>(timing.step_mask + 1);
    const auto expected = EncodePaletteAnimationTiming(frame_delay);
    if (!expected || expected->phase_mask != timing.phase_mask || expected->shift != timing.shift)
    {
        return std::nullopt;
    }
    return frame_delay;
}

uint16_t EncodeLsr(uint8_t shift)
{
    return static_cast<uint16_t>(OP_LSR_B_D0 | ((shift & 7) << 9));
}

uint8_t DecodeLsr(uint16_t opcode)
{
    const uint8_t count = static_cast<uint8_t>((opcode & OP_LSR_COUNT_MASK) >> 9);
    return count == 0 ? 8 : count;
}

uint32_t EncodeCramWrite(uint8_t slot)
{
    return VDP_CRAM_WRITE | (static_cast<uint32_t>(slot) * 2) << 16;
}

std::optional<uint8_t> DecodeCramWrite(uint32_t command)
{
    const uint32_t address = (command >> 16) & 0x3FFF;
    if ((command & VDP_CRAM_WRITE_MASK) != VDP_CRAM_WRITE || (address & 1) != 0)
    {
        return std::nullopt;
    }
    return static_cast<uint8_t>(address / 2);
}

// A big-endian word or long, as an immediate operand is stored.
ByteVectorPtr OperandBytes(uint32_t value, int size = 2)
{
    auto bytes = std::make_shared<ByteVector>();
    for (int i = size - 1; i >= 0; --i)
    {
        bytes->push_back(static_cast<uint8_t>((value >> (8 * i)) & 0xFF));
    }
    return bytes;
}

using AsmSource::CodeLine;
using AsmSource::FindRoutine;
using AsmSource::IsImmediate;
using AsmSource::ReadLines;

// The routine's instructions with the given mnemonics, matched in order: each is the
// first instruction with that mnemonic (and an immediate first operand) after the one
// before it. Empty unless every one is found.
std::vector<CodeLine> MatchInstructions(const std::vector<CodeLine>& routine, const std::vector<std::string>& mnemonics)
{
    std::vector<CodeLine> matched;
    auto it = routine.cbegin();
    for (const auto& mnemonic : mnemonics)
    {
        it = std::find_if(it, routine.cend(), [&](const CodeLine& line)
            {
                return line.mnemonic == mnemonic && IsImmediate(line);
            });
        if (it == routine.cend())
        {
            return {};
        }
        matched.push_back(*it++);
    }
    return matched;
}

const std::vector<std::string> PALETTE_ANIMATION_INSTRUCTIONS = { "cmpi.w", "andi.b", "andi.w", "lsr.b", "move.l", "move.l" };
const std::vector<std::string> TILE_ANIMATION_INSTRUCTIONS = { "cmpi.w", "move.b" };

using OperandValue = std::optional<std::pair<int64_t, std::string>>;

OperandValue HexOperand(int64_t value, int digits)
{
    return std::make_pair(value, StrPrintf("$%0*llX", digits, static_cast<unsigned long long>(value)));
}

const char* const WARP_PAD_KEY = "warp_pad";
const char* const NOLE_WARP_VALUE = "nole_warp";
const char* const ROOM_MUSIC_TRACKS_KEY = "tracks";
const char* const ROOM_MUSIC_TREE_WARP_TRACK_KEY = "tree_warp_track";
const char* const ROOM_MUSIC_SILENT_KEY = "silent_while_flag";
const char* const ROOM_MUSIC_SWAPS_KEY = "swaps";
const char* const ROOM_MUSIC_SWAP_TRACK_KEY = "track";
const char* const ROOM_MUSIC_SWAP_FLAG_KEY = "flag";
const char* const ROOM_MUSIC_SWAP_PLAYS_KEY = "plays";

// LoadRoomMusic from its entry to move.b d0,(g_BGM).l: nothing while the intro's flag is set, then
// the table's track, swapped twice. The table load's displacement is checked with the table
// (CheckRomRoomMusicCode).
const CodeShape::Shape& RoomMusicShape()
{
    namespace L = RomLabels::Rooms;
    static const CodeShape::Shape shape{ L::ROOM_MUSIC_ROUTINE, L::ROOM_MUSIC_CODE_FILE, L::ROOM_MUSIC_CODE, {
        { "0839 {silent:f}",   "testflag", { "{silent}" } },
        { "663e",              "bne.s",    { "_musicDone" } },
        { "1039 00ff 1140",    "move.b",   { "(g_RoomBGM).l", "d0" } },
        { "4880",              "ext.w",    { "d0" } },
        { "103b ????",         "move.b",   { "RoomMusicLUT(pc,d0.w)", "d0" } },
        { "0c00 {track0:b}",   "cmpi.b",   { "#{track0}", "d0" } },
        { "660e",              "bne.s",    { "_chkOverworld" } },
        { "0839 {flag0:f}",    "testflag", { "{flag0}" } },
        { "6704",              "beq.s",    { "_chkOverworld" } },
        { "103c {plays0:b}",   "move.b",   { "#{plays0}", "d0" } },
        { "0c00 {track1:b}",   "cmpi.b",   { "#{track1}", "d0" } },
        { "660e",              "bne.s",    { "_playMusic" } },
        { "0839 {flag1:f}",    "testflag", { "{flag1}" } },
        { "6704",              "beq.s",    { "_playMusic" } },
        { "103c {plays1:b}",   "move.b",   { "#{plays1}", "d0" } },
        { "13c0 00ff 1156",    "move.b",   { "d0", "(g_BGM).l" } },
    }, { { "silent", "FLAG_" }, { "flag0", "FLAG_" }, { "flag1", "FLAG_" }, { "track0", "SND_" }, { "plays0", "SND_" },
         { "track1", "SND_" }, { "plays1", "SND_" } } };
    return shape;
}

void ReadRoomMusicCode(const CodeShape::Values& values, RoomData::RoomMusic& music)
{
    music.silent_while_flag = static_cast<uint16_t>(values.at("silent"));
    for (std::size_t i = 0; i < music.swaps.size(); ++i)
    {
        const std::string n = std::to_string(i);
        music.swaps[i] = { static_cast<uint8_t>(values.at("track" + n)), static_cast<uint16_t>(values.at("flag" + n)),
            static_cast<uint8_t>(values.at("plays" + n)) };
    }
}

// Why the music's flags can't be written (a flag past those the operand can name, or the game's
// flags, if known), or nullopt
std::optional<std::string> RoomMusicFlagsProblem(const RoomData::RoomMusic& music, std::optional<uint16_t> flag_count)
{
    const int flags = flag_count ? *flag_count : static_cast<int>(CodeShape::FLAG_BYTES_ADDRESSABLE * 8);
    std::vector<uint16_t> used = { music.silent_while_flag };
    for (const auto& swap : music.swaps)
    {
        used.push_back(swap.flag);
    }
    for (const uint16_t flag : used)
    {
        if (flag >= flags)
        {
            return StrPrintf("The room music's flag 0x%03X is not one of the game's %d flags.", flag, flags);
        }
    }
    return std::nullopt;
}

CodeShape::Values RoomMusicCodeValues(const RoomData::RoomMusic& music)
{
    CodeShape::Values values = { { "silent", music.silent_while_flag } };
    for (std::size_t i = 0; i < music.swaps.size(); ++i)
    {
        const std::string n = std::to_string(i);
        values["track" + n] = music.swaps[i].track;
        values["flag" + n] = music.swaps[i].flag;
        values["plays" + n] = music.swaps[i].plays;
    }
    return values;
}

// The code HandleFloorWarpPad and LoadRoomMusic are read from, as the stock routines have it.
// HandleFloorWarpPad: cmpi.w #room,(g_CurrentRoom).l / bne.s _padWarp, then at _padWarp
// cmpi.b #track,(g_BGM).l / beq.s _treeWarp. LoadRoomMusic: move.b (g_RoomBGM).l,d0 /
// ext.w d0 / move.b RoomMusicLUT(pc,d0.w),d0, whose brief extension word indexes by d0.w
// (high byte 0) and holds the table's 8-bit displacement.
constexpr uint16_t OP_CMPI_B_ABS_L = 0x0C39;
constexpr uint16_t OP_BNE_S = 0x6600;
constexpr uint16_t OP_BEQ_S = 0x6700;
constexpr uint16_t BRANCH_OPCODE_MASK = 0xFF00;
constexpr uint32_t WARP_PAD_ROOM_TO_BRANCH = 6;
constexpr uint32_t WARP_PAD_TRACK_TO_BRANCH = 6;
constexpr uint16_t OP_MOVE_B_ABS_L_TO_D0 = 0x1039;
constexpr uint16_t OP_EXT_W_D0 = 0x4880;
constexpr uint16_t OP_MOVE_B_PC_INDEX_TO_D0 = 0x103B;
constexpr uint16_t EXT_INDEX_D0_W = 0x0000;

std::string RomAddressText(uint32_t address)
{
    return StrPrintf("$%06X", address);
}

// Throws, saying what is not as expected, unless HandleFloorWarpPad's room and track tests are
// the stock code.
void CheckRomWarpPadCode(const Rom& rom)
{
    namespace L = RomLabels::Rooms;
    if (!rom.address_exists(L::NOLE_WARP_ROOM_CHECK) || !rom.address_exists(L::TREE_WARP_TRACK_CHECK))
    {
        throw std::runtime_error("this library has no address for " + L::WARP_PAD_ROUTINE + "'s room and track tests");
    }
    const uint32_t room = rom.get_address(L::NOLE_WARP_ROOM_CHECK);
    const uint32_t track = rom.get_address(L::TREE_WARP_TRACK_CHECK);
    const uint16_t bne = rom.read<uint16_t>(room + WARP_PAD_ROOM_TO_BRANCH);
    const auto bne_target = static_cast<uint32_t>(room + WARP_PAD_ROOM_TO_BRANCH + 2 + static_cast<int8_t>(bne & 0xFF));
    if (rom.read<uint16_t>(room - 2) != OP_CMPI_W_ABS_L || (bne & BRANCH_OPCODE_MASK) != OP_BNE_S || bne_target != track - 2 ||
        rom.read<uint16_t>(track - 2) != OP_CMPI_B_ABS_L || rom.read<uint16_t>(track) > 0xFF ||
        (rom.read<uint16_t>(track + WARP_PAD_TRACK_TO_BRANCH) & BRANCH_OPCODE_MASK) != OP_BEQ_S)
    {
        throw std::runtime_error(L::WARP_PAD_ROUTINE + "'s room and track tests (" + L::WARP_PAD_CODE_FILE + ") at " +
            RomAddressText(room - 2) + " aren't the code this library knows");
    }
}

// The table LoadRoomMusic reads. Throws, saying what is not as expected, unless the load is the
// stock code and reads the table's section.
uint32_t CheckRomRoomMusicCode(const Rom& rom)
{
    namespace L = RomLabels::Rooms;
    if (!rom.address_exists(L::ROOM_MUSIC_TABLE_LOAD) || !rom.section_exists(L::ROOM_MUSIC_TABLE_SECTION))
    {
        throw std::runtime_error("this library has no address for " + L::ROOM_MUSIC_ROUTINE + "'s table");
    }
    const uint32_t load = rom.get_address(L::ROOM_MUSIC_TABLE_LOAD);
    const auto section = rom.get_section(L::ROOM_MUSIC_TABLE_SECTION);
    const uint16_t extension = rom.read<uint16_t>(load + 2);
    const auto table = static_cast<uint32_t>(load + 2 + static_cast<int8_t>(extension & 0xFF));
    if (rom.read<uint16_t>(load - 8) != OP_MOVE_B_ABS_L_TO_D0 || rom.read<uint16_t>(load - 2) != OP_EXT_W_D0 ||
        rom.read<uint16_t>(load) != OP_MOVE_B_PC_INDEX_TO_D0 || (extension & 0xFF00) != EXT_INDEX_D0_W ||
        table != section.begin || section.size() != RoomData::ROOM_MUSIC_TRACKS)
    {
        throw std::runtime_error(L::ROOM_MUSIC_ROUTINE + "'s " + L::ROOM_MUSIC_TABLE + " (" + L::ROOM_MUSIC_CODE_FILE + ") at " +
            RomAddressText(load) + " isn't the code this library knows");
    }
    return table;
}

bool IsLabelLine(const std::string& text, std::string* label = nullptr)
{
    const std::size_t colon = text.find(':');
    const bool is_label = !text.empty() && !std::isspace(static_cast<unsigned char>(text.front())) && text.front() != ';' &&
        colon != std::string::npos && colon > 0 && text.find_first_of(" \t;") > colon;
    if (is_label && label)
    {
        *label = text.substr(0, colon);
    }
    return is_label;
}

// The lines of HandleFloorWarpPad holding the room and track tests.
struct WarpPadCodeLines
{
    CodeLine room;
    CodeLine track;
};

// Throws, saying what is not as expected, unless HandleFloorWarpPad has the stock shape:
// cmpi.w #room,(g_CurrentRoom).l / bne.s <label>, once, and <label> directly before
// cmpi.b #track,(g_BGM).l / beq.s, once.
WarpPadCodeLines FindWarpPadCode(const std::vector<std::string>& lines)
{
    namespace L = RomLabels::Rooms;
    const auto code = FindRoutine(lines, L::WARP_PAD_ROUTINE);
    const auto tests = [&](const std::string& mnemonic, const std::string& address, const std::string& branch)
    {
        std::vector<std::size_t> found;
        for (std::size_t i = 0; i + 1 < code.size(); ++i)
        {
            if (code[i].mnemonic == mnemonic && code[i].operands.size() == 2 && IsImmediate(code[i]) &&
                code[i].operands[1] == address && code[i + 1].mnemonic == branch && code[i + 1].operands.size() == 1)
            {
                found.push_back(i);
            }
        }
        return found;
    };
    const auto rooms = tests("cmpi.w", "(g_CurrentRoom).l", "bne.s");
    const auto tracks = tests("cmpi.b", "(g_BGM).l", "beq.s");
    if (rooms.size() != 1 || tracks.size() != 1)
    {
        throw std::runtime_error(L::WARP_PAD_ROUTINE + " (" + L::WARP_PAD_CODE_FILE + ") doesn't test the room with "
            "cmpi.w #room,(g_CurrentRoom).l / bne.s and the music with cmpi.b #track,(g_BGM).l / beq.s, once each");
    }
    // The room test branches to the track test: the label just before it, past blank and
    // comment lines.
    const auto& room = code[rooms.front()];
    const auto& track = code[tracks.front()];
    std::string label;
    for (std::size_t i = track.line; i-- > 0;)
    {
        const std::string text = Trim(lines[i]);
        if (text.empty() || text.front() == ';')
        {
            continue;
        }
        IsLabelLine(lines[i], &label);
        break;
    }
    if (label != code[rooms.front() + 1].operands.front())
    {
        throw std::runtime_error(L::WARP_PAD_ROUTINE + " (" + L::WARP_PAD_CODE_FILE + ")'s room test doesn't branch to its "
            "music test");
    }
    return { room, track };
}

// The dc.b lines of LoadRoomMusic's table, the first on the label's own line
// ("RoomMusicLUT: dc.b ..."), parsed as if the label were blank so that operand positions hold
// for the line as it is. Throws, saying what is not as expected, unless LoadRoomMusic reads the
// table with move.b (g_RoomBGM).l,d0 / ext.w d0 / move.b RoomMusicLUT(pc,d0.w),d0, once, and the
// table is ROOM_MUSIC_TRACKS bytes of dc.b.
std::vector<CodeLine> FindRoomMusicTable(const std::vector<std::string>& lines)
{
    namespace L = RomLabels::Rooms;
    const auto code = FindRoutine(lines, L::ROOM_MUSIC_ROUTINE);
    const std::string load = L::ROOM_MUSIC_TABLE + "(pc,d0.w)";
    int loads = 0;
    for (std::size_t i = 2; i < code.size(); ++i)
    {
        const auto& line = code[i];
        if (line.mnemonic == "move.b" && line.operands == std::vector<std::string>{ load, "d0" } &&
            code[i - 1].mnemonic == "ext.w" && code[i - 1].operands == std::vector<std::string>{ "d0" } &&
            code[i - 2].mnemonic == "move.b" && code[i - 2].operands == std::vector<std::string>{ "(g_RoomBGM).l", "d0" })
        {
            ++loads;
        }
    }
    if (loads != 1)
    {
        throw std::runtime_error(L::ROOM_MUSIC_ROUTINE + " (" + L::ROOM_MUSIC_CODE_FILE + ") doesn't read move.b (g_RoomBGM).l,d0 / "
            "ext.w d0 / move.b " + load + ",d0, once");
    }
    std::vector<CodeLine> table;
    bool found = false;
    std::size_t bytes = 0;
    for (std::size_t i = 0; i < lines.size(); ++i)
    {
        std::string label;
        std::string text = lines[i];
        if (IsLabelLine(text, &label))
        {
            if (found)
            {
                break;
            }
            if (label != L::ROOM_MUSIC_TABLE)
            {
                continue;
            }
            found = true;
            text = std::string(label.size() + 1, ' ') + text.substr(label.size() + 1);
        }
        if (!found)
        {
            continue;
        }
        const auto line = AsmSource::ParseCodeLine(text, i);
        if (!line)
        {
            continue;
        }
        if (line->mnemonic != "dc.b" || line->operands.empty() || bytes >= RoomData::ROOM_MUSIC_TRACKS)
        {
            break;
        }
        table.push_back(*line);
        bytes += line->operands.size();
    }
    if (!found)
    {
        throw std::runtime_error(L::ROOM_MUSIC_CODE_FILE + " has no " + L::ROOM_MUSIC_TABLE + " label");
    }
    if (bytes != RoomData::ROOM_MUSIC_TRACKS)
    {
        throw std::runtime_error(L::ROOM_MUSIC_TABLE + " (" + L::ROOM_MUSIC_CODE_FILE + StrPrintf(") isn't %d bytes of dc.b",
            static_cast<int>(RoomData::ROOM_MUSIC_TRACKS)));
    }
    return table;
}

// The name a constant of the disassembly gives value (the first, by name, of those starting
// with prefix), or value in hex if none does.
std::string ConstantOperand(const std::map<std::string, std::string>& defines, const std::string& prefix, int64_t value, int digits)
{
    for (const auto& define : defines)
    {
        if (define.first.compare(0, prefix.size(), prefix) == 0 && AsmFile::ParseValue(define.first, defines) == value)
        {
            return define.first;
        }
    }
    return StrPrintf("$%0*llX", digits, static_cast<unsigned long long>(value));
}

bool WriteAsmLines(const std::filesystem::path& target, const std::vector<std::string>& lines)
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
}

} // namespace

const RoomData::RoomEffects& RoomData::GetRoomEffects() const
{
    return m_room_effects;
}

bool RoomData::HasRoomEffectsCode() const
{
    return m_palette_anim_code && m_tile_anim_code && m_warp_pad_code;
}

std::vector<std::string> RoomData::GetUnrecognisedRoomEffectsRoutines() const
{
    std::vector<std::string> routines;
    if (!m_palette_anim_code)
    {
        routines.push_back(RomLabels::Rooms::PALETTE_ANIM_ROUTINE);
    }
    if (!m_tile_anim_code)
    {
        routines.push_back(RomLabels::Rooms::TILE_ANIM_ROUTINE);
    }
    if (!m_warp_pad_code)
    {
        routines.push_back(RomLabels::Rooms::WARP_PAD_ROUTINE);
    }
    return routines;
}

std::optional<std::string> RoomData::CheckRoomEffects(const RoomEffects& effects) const
{
    if (const auto& p = effects.palette_animation)
    {
        if (!m_palette_anim_code)
        {
            return "The palette animation routine (" + RomLabels::Rooms::PALETTE_ANIM_ROUTINE + ") was not recognised, so it cannot be changed.";
        }
        if (p->room >= m_roomlist.size())
        {
            return "Palette animation room " + std::to_string(p->room) + " does not exist.";
        }
        if (!EncodePaletteAnimationTiming(p->frame_delay))
        {
            return "Palette animation frame_delay " + std::to_string(p->frame_delay) + " cannot be encoded: it must be 8, 16 or 32.";
        }
        for (const auto slot : p->slots)
        {
            if (slot >= CRAM_COLOURS)
            {
                return "Palette animation slot " + std::to_string(slot) + " is outside CRAM (0-63).";
            }
        }
    }
    if (const auto& t = effects.tile_animation_frame_count)
    {
        if (!m_tile_anim_code)
        {
            return "The tile animation routine (" + RomLabels::Rooms::TILE_ANIM_ROUTINE + ") was not recognised, so it cannot be changed.";
        }
        if (t->room >= m_roomlist.size())
        {
            return "Tile animation frame count room " + std::to_string(t->room) + " does not exist.";
        }
        if (t->frame_count == 0)
        {
            return std::string("Tile animation frame count must be at least 1.");
        }
    }
    if (const auto& n = effects.nole_warp_pad)
    {
        if (!m_warp_pad_code)
        {
            return "The warp pad routine (" + RomLabels::Rooms::WARP_PAD_ROUTINE + ") was not recognised, so it cannot be changed.";
        }
        if (n->room >= m_roomlist.size())
        {
            return "Nole warp pad room " + std::to_string(n->room) + " does not exist.";
        }
    }
    return std::nullopt;
}

bool RoomData::SetRoomEffects(const RoomEffects& effects)
{
    if (CheckRoomEffects(effects))
    {
        return false;
    }
    m_room_effects = effects;
    return true;
}

bool RoomData::HasRoomEffects(uint16_t room) const
{
    return (m_room_effects.palette_animation && m_room_effects.palette_animation->room == room) ||
        (m_room_effects.tile_animation_frame_count && m_room_effects.tile_animation_frame_count->room == room) ||
        (m_room_effects.nole_warp_pad && m_room_effects.nole_warp_pad->room == room);
}

std::string RoomData::GetRoomEffectsYaml() const
{
    std::set<uint16_t> rooms;
    if (m_room_effects.palette_animation)
    {
        rooms.insert(m_room_effects.palette_animation->room);
    }
    if (m_room_effects.tile_animation_frame_count)
    {
        rooms.insert(m_room_effects.tile_animation_frame_count->room);
    }
    if (m_room_effects.nole_warp_pad)
    {
        rooms.insert(m_room_effects.nole_warp_pad->room);
    }
    YAML::Emitter out;
    out << YAML::BeginMap;
    for (const auto room : rooms)
    {
        out << YAML::Key << m_roomlist.at(room)->name << YAML::Value << YAML::BeginMap;
        const auto& p = m_room_effects.palette_animation;
        if (p && p->room == room)
        {
            out << YAML::Key << PALETTE_ANIMATION_KEY << YAML::Value << YAML::BeginMap;
            out << YAML::Key << PALETTE_KEY << YAML::Value << RomLabels::Rooms::PALETTE_LAVA;
            out << YAML::Key << SLOTS_KEY << YAML::Value << YAML::Flow << YAML::BeginSeq;
            for (const auto slot : p->slots)
            {
                out << static_cast<int>(slot);
            }
            out << YAML::EndSeq;
            out << YAML::Key << FRAME_DELAY_KEY << YAML::Value << static_cast<int>(p->frame_delay);
            out << YAML::EndMap;
        }
        const auto& t = m_room_effects.tile_animation_frame_count;
        if (t && t->room == room)
        {
            out << YAML::Key << TILE_ANIMATION_FRAME_COUNT_KEY << YAML::Value << static_cast<int>(t->frame_count);
        }
        const auto& n = m_room_effects.nole_warp_pad;
        if (n && n->room == room)
        {
            out << YAML::Key << WARP_PAD_KEY << YAML::Value << NOLE_WARP_VALUE;
        }
        out << YAML::EndMap;
    }
    out << YAML::EndMap;
    return std::string(out.c_str()) + "\n";
}

bool RoomData::ApplyRoomEffectsYaml(const std::string& yaml, std::string* error)
{
    const auto fail = [&](const std::string& reason)
    {
        if (error)
        {
            *error = reason;
        }
        Debug("Room effects not applied: " + reason);
        return false;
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
        return value;
    };
    RoomEffects effects;
    try
    {
        const YAML::Node root = YAML::Load(yaml);
        if (!root.IsNull() && !root.IsMap())
        {
            return fail("The room effects must be a map keyed by room name.");
        }
        for (const auto& entry : root)
        {
            const auto name = entry.first.as<std::string>();
            const auto room = GetRoom(name);
            if (!room)
            {
                return fail("There is no room named '" + name + "'.");
            }
            if (!entry.second.IsMap())
            {
                return fail("The effects of room '" + name + "' must be a map.");
            }
            for (const auto& effect : entry.second)
            {
                const auto key = effect.first.as<std::string>();
                const std::string where = name + '.' + key;
                if (key == PALETTE_ANIMATION_KEY)
                {
                    if (effects.palette_animation)
                    {
                        return fail(std::string("Only one room can have a ") + PALETTE_ANIMATION_KEY + '.');
                    }
                    const auto& node = effect.second;
                    if (!node.IsMap())
                    {
                        return fail(where + " must be a map.");
                    }
                    for (const auto& field : node)
                    {
                        const auto field_name = field.first.as<std::string>();
                        if (field_name != PALETTE_KEY && field_name != SLOTS_KEY && field_name != FRAME_DELAY_KEY)
                        {
                            return fail(where + " has an unknown key '" + field_name + "'.");
                        }
                    }
                    if (!node[PALETTE_KEY] || !node[PALETTE_KEY].IsScalar() ||
                        node[PALETTE_KEY].as<std::string>() != RomLabels::Rooms::PALETTE_LAVA)
                    {
                        return fail(where + '.' + PALETTE_KEY + " must be " + RomLabels::Rooms::PALETTE_LAVA +
                            ", the only table the routine reads.");
                    }
                    const auto& slots = node[SLOTS_KEY];
                    PaletteAnimationEffect p;
                    if (!slots || !slots.IsSequence() || slots.size() != p.slots.size())
                    {
                        return fail(where + '.' + SLOTS_KEY + " must list two CRAM colour indices.");
                    }
                    p.room = room->index;
                    for (std::size_t i = 0; i < p.slots.size(); ++i)
                    {
                        p.slots[i] = static_cast<uint8_t>(read_int(slots[i], where + '.' + SLOTS_KEY,
                            0, static_cast<int>(CRAM_COLOURS) - 1));
                    }
                    p.frame_delay = static_cast<uint16_t>(read_int(node[FRAME_DELAY_KEY], where + '.' + FRAME_DELAY_KEY, 0, 0xFFFF));
                    effects.palette_animation = p;
                }
                else if (key == TILE_ANIMATION_FRAME_COUNT_KEY)
                {
                    if (effects.tile_animation_frame_count)
                    {
                        return fail(std::string("Only one room can have a ") + TILE_ANIMATION_FRAME_COUNT_KEY + '.');
                    }
                    TileAnimationFrameCountEffect t;
                    t.room = room->index;
                    t.frame_count = static_cast<uint8_t>(read_int(effect.second, where, 1, 0xFF));
                    effects.tile_animation_frame_count = t;
                }
                else if (key == WARP_PAD_KEY)
                {
                    if (effects.nole_warp_pad)
                    {
                        return fail(std::string("Only one room can have a ") + WARP_PAD_KEY + " of " + NOLE_WARP_VALUE + '.');
                    }
                    if (!effect.second.IsScalar() || effect.second.as<std::string>() != NOLE_WARP_VALUE)
                    {
                        return fail(where + " must be " + NOLE_WARP_VALUE + ", the only warp pad transition a room can choose.");
                    }
                    effects.nole_warp_pad = NoleWarpPadEffect{ room->index };
                }
                else
                {
                    return fail("Room '" + name + "' has an unknown effect '" + key + "'.");
                }
            }
        }
    }
    catch (const std::exception& e)
    {
        return fail(e.what());
    }
    if (const auto reason = CheckRoomEffects(effects))
    {
        return fail(*reason);
    }
    m_room_effects = effects;
    return true;
}

bool RoomData::RomLoadRoomEffects(const Rom& rom)
{
    using namespace RomLabels::Rooms;
    m_room_effects = RoomEffects();
    m_palette_anim_code = false;
    m_tile_anim_code = false;
    m_warp_pad_code = false;
    // The labels name each immediate operand, which follows its instruction's opcode
    // word - except the phase shift, which is a count inside the opcode word it names.
    const auto has = [&](const std::string& label) { return rom.address_exists(label); };
    const auto opcode = [&](const std::string& label) { return rom.read<uint16_t>(rom.get_address(label) - 2); };
    const auto operand16 = [&](const std::string& label) { return rom.read<uint16_t>(rom.get_address(label)); };
    const auto operand32 = [&](const std::string& label) { return rom.read<uint32_t>(rom.get_address(label)); };

    // Code that differs from the stock routines (a modified ROM) simply has no room
    // effects: nothing here fails the load.
    if (has(PALETTE_ANIM_ROOM_CHECK) && has(PALETTE_ANIM_STEP_MASK) && has(PALETTE_ANIM_PHASE_MASK) &&
        has(PALETTE_ANIM_PHASE_SHIFT) && has(PALETTE_ANIM_CRAM_WRITE1) && has(PALETTE_ANIM_CRAM_WRITE2) &&
        opcode(PALETTE_ANIM_ROOM_CHECK) == OP_CMPI_W_ABS_L && opcode(PALETTE_ANIM_STEP_MASK) == OP_ANDI_B_D0 &&
        opcode(PALETTE_ANIM_PHASE_MASK) == OP_ANDI_W_D0 &&
        (operand16(PALETTE_ANIM_PHASE_SHIFT) & ~OP_LSR_COUNT_MASK) == OP_LSR_B_D0 &&
        opcode(PALETTE_ANIM_CRAM_WRITE1) == OP_MOVE_L_IMM_ABS_L && opcode(PALETTE_ANIM_CRAM_WRITE2) == OP_MOVE_L_IMM_ABS_L)
    {
        const auto frame_delay = DecodePaletteAnimationTiming({ static_cast<uint8_t>(operand16(PALETTE_ANIM_STEP_MASK) & 0xFF),
            operand16(PALETTE_ANIM_PHASE_MASK), DecodeLsr(operand16(PALETTE_ANIM_PHASE_SHIFT)) });
        const auto slot1 = DecodeCramWrite(operand32(PALETTE_ANIM_CRAM_WRITE1));
        const auto slot2 = DecodeCramWrite(operand32(PALETTE_ANIM_CRAM_WRITE2));
        if (frame_delay && slot1 && slot2)
        {
            m_palette_anim_code = true;
            const uint16_t room = operand16(PALETTE_ANIM_ROOM_CHECK);
            if (room < m_roomlist.size())
            {
                m_room_effects.palette_animation = PaletteAnimationEffect{ room, { *slot1, *slot2 }, *frame_delay };
            }
        }
    }
    if (has(TILE_ANIM_FRAME_COUNT_ROOM_CHECK) && has(TILE_ANIM_FRAME_COUNT) &&
        opcode(TILE_ANIM_FRAME_COUNT_ROOM_CHECK) == OP_CMPI_W_ABS_L && opcode(TILE_ANIM_FRAME_COUNT) == OP_MOVE_B_IMM_A4_INC)
    {
        m_tile_anim_code = true;
        const uint16_t room = operand16(TILE_ANIM_FRAME_COUNT_ROOM_CHECK);
        const uint8_t frame_count = static_cast<uint8_t>(operand16(TILE_ANIM_FRAME_COUNT) & 0xFF);
        if (room < m_roomlist.size() && frame_count > 0)
        {
            m_room_effects.tile_animation_frame_count = TileAnimationFrameCountEffect{ room, frame_count };
        }
    }
    try
    {
        CheckRomWarpPadCode(rom);
        m_warp_pad_code = true;
        const uint16_t room = operand16(NOLE_WARP_ROOM_CHECK);
        if (room < m_roomlist.size())
        {
            m_room_effects.nole_warp_pad = NoleWarpPadEffect{ room };
        }
    }
    catch (const std::exception&)
    {
    }
    m_room_effects_orig = m_room_effects;
    return true;
}

bool RoomData::RomPrepareInjectRoomEffects(const Rom& /*rom*/)
{
    using namespace RomLabels::Rooms;
    // Only the operands are written. The opcodes were checked when the project was loaded,
    // and the phase shift's opcode word only changes in its count.
    if (m_palette_anim_code)
    {
        const auto& p = m_room_effects.palette_animation;
        m_pending_writes.push_back({ PALETTE_ANIM_ROOM_CHECK, OperandBytes(p ? p->room : NO_ROOM) });
        if (p)
        {
            const auto timing = EncodePaletteAnimationTiming(p->frame_delay);
            if (!timing)
            {
                return false;
            }
            m_pending_writes.push_back({ PALETTE_ANIM_STEP_MASK, OperandBytes(timing->step_mask) });
            m_pending_writes.push_back({ PALETTE_ANIM_PHASE_MASK, OperandBytes(timing->phase_mask) });
            m_pending_writes.push_back({ PALETTE_ANIM_PHASE_SHIFT, OperandBytes(EncodeLsr(timing->shift)) });
            m_pending_writes.push_back({ PALETTE_ANIM_CRAM_WRITE1, OperandBytes(EncodeCramWrite(p->slots[0]), 4) });
            m_pending_writes.push_back({ PALETTE_ANIM_CRAM_WRITE2, OperandBytes(EncodeCramWrite(p->slots[1]), 4) });
        }
    }
    if (m_tile_anim_code)
    {
        const auto& t = m_room_effects.tile_animation_frame_count;
        m_pending_writes.push_back({ TILE_ANIM_FRAME_COUNT_ROOM_CHECK, OperandBytes(t ? t->room : NO_ROOM) });
        if (t)
        {
            m_pending_writes.push_back({ TILE_ANIM_FRAME_COUNT, OperandBytes(t->frame_count) });
        }
    }
    if (m_warp_pad_code)
    {
        const auto& n = m_room_effects.nole_warp_pad;
        m_pending_writes.push_back({ NOLE_WARP_ROOM_CHECK, OperandBytes(n ? n->room : NO_ROOM) });
    }
    return true;
}

int64_t RoomData::ParseRoomEffectOperand(const std::string& operand, const std::map<std::string, std::string>& defines) const
{
    const std::string text = Trim(operand.substr(!operand.empty() && operand.front() == '#' ? 1 : 0));
    const auto constant = m_room_constants.find(text);
    if (constant != m_room_constants.cend())
    {
        return constant->second;
    }
    return AsmFile::ParseValue(text, defines);
}

std::map<std::string, std::string> RoomData::LoadRoomEffectDefines() const
{
    try
    {
        return AsmFile::LoadDefines(GetAsmFilename(), GetBasePath(), RomLabels::DEFINES_SECTION);
    }
    catch (const std::exception&)
    {
        // An operand naming a constant of the disassembly's then isn't understood, and its
        // routine isn't recognised (HasRoomEffectsCode)
        return {};
    }
}

bool RoomData::AsmLoadRoomEffects()
{
    m_room_effects = RoomEffects();
    m_palette_anim_code = false;
    m_tile_anim_code = false;
    m_warp_pad_code = false;
    if (m_palette_anim_code_filename.empty())
    {
        m_palette_anim_code_filename = RomLabels::Rooms::PALETTE_ANIM_CODE_FILE;
    }
    if (m_tile_anim_code_filename.empty())
    {
        m_tile_anim_code_filename = RomLabels::Rooms::TILE_ANIM_CODE_FILE;
    }
    const auto room_exists = [&](int64_t room) { return room >= 0 && room < static_cast<int64_t>(m_roomlist.size()); };
    const auto defines = LoadRoomEffectDefines();
    const auto operand_value = [&](const std::string& operand) { return ParseRoomEffectOperand(operand, defines); };
    // A project whose code differs from the stock routines simply has no room effects:
    // nothing here fails the load.
    try
    {
        const auto code = MatchInstructions(FindRoutine(ReadLines(GetBasePath() / m_palette_anim_code_filename),
            RomLabels::Rooms::PALETTE_ANIM_ROUTINE), PALETTE_ANIMATION_INSTRUCTIONS);
        if (!code.empty())
        {
            const int64_t room = operand_value(code[0].operands[0]);
            const int64_t step_mask = operand_value(code[1].operands[0]);
            const int64_t phase_mask = operand_value(code[2].operands[0]);
            const int64_t shift = operand_value(code[3].operands[0]);
            const int64_t cram1 = operand_value(code[4].operands[0]);
            const int64_t cram2 = operand_value(code[5].operands[0]);
            std::optional<uint16_t> frame_delay;
            if (step_mask >= 0 && step_mask <= 0xFF && phase_mask >= 0 && phase_mask <= 0xFFFF && shift >= 1 && shift <= 8)
            {
                frame_delay = DecodePaletteAnimationTiming({ static_cast<uint8_t>(step_mask),
                    static_cast<uint16_t>(phase_mask), static_cast<uint8_t>(shift) });
            }
            std::optional<uint8_t> slot1, slot2;
            if (cram1 >= 0 && cram1 <= 0xFFFFFFFF && cram2 >= 0 && cram2 <= 0xFFFFFFFF)
            {
                slot1 = DecodeCramWrite(static_cast<uint32_t>(cram1));
                slot2 = DecodeCramWrite(static_cast<uint32_t>(cram2));
            }
            if (room >= 0 && room <= 0xFFFF && frame_delay && slot1 && slot2)
            {
                m_palette_anim_code = true;
                if (room_exists(room))
                {
                    m_room_effects.palette_animation = PaletteAnimationEffect{ static_cast<uint16_t>(room), { *slot1, *slot2 }, *frame_delay };
                }
            }
        }
    }
    catch (const std::exception&)
    {
    }
    try
    {
        const auto code = MatchInstructions(FindRoutine(ReadLines(GetBasePath() / m_tile_anim_code_filename),
            RomLabels::Rooms::TILE_ANIM_ROUTINE), TILE_ANIMATION_INSTRUCTIONS);
        if (!code.empty())
        {
            const int64_t room = operand_value(code[0].operands[0]);
            const int64_t frame_count = operand_value(code[1].operands[0]);
            if (room >= 0 && room <= 0xFFFF && frame_count >= 0 && frame_count <= 0xFF)
            {
                m_tile_anim_code = true;
                if (room_exists(room) && frame_count > 0)
                {
                    m_room_effects.tile_animation_frame_count = TileAnimationFrameCountEffect{
                        static_cast<uint16_t>(room), static_cast<uint8_t>(frame_count) };
                }
            }
        }
    }
    catch (const std::exception&)
    {
    }
    try
    {
        const auto code = FindWarpPadCode(ReadLines(GetBasePath() / RomLabels::Rooms::WARP_PAD_CODE_FILE));
        const int64_t room = operand_value(code.room.operands[0]);
        if (room >= 0 && room <= 0xFFFF)
        {
            m_warp_pad_code = true;
            if (room_exists(room))
            {
                m_room_effects.nole_warp_pad = NoleWarpPadEffect{ static_cast<uint16_t>(room) };
            }
        }
    }
    catch (const std::exception&)
    {
    }
    m_room_effects_orig = m_room_effects;
    return true;
}

bool RoomData::AsmSaveRoomEffects(const std::filesystem::path& dir)
{
    // Rewrites only the operands whose value changes, so an unchanged routine is left
    // exactly as it was - formatting, comments and constant names included. A rewritten
    // line's comment may describe the old value, so it is replaced by the one given for
    // that operand, or removed if none is.
    const auto defines = LoadRoomEffectDefines();
    const auto operand_value = [&](const std::string& operand) { return ParseRoomEffectOperand(operand, defines); };
    const auto patch = [&](const std::filesystem::path& filename, const std::string& routine,
        const std::vector<std::string>& mnemonics, const std::vector<OperandValue>& operands,
        const std::vector<std::string>& comments)
    {
        const auto target = dir / filename;
        const bool in_place = std::filesystem::exists(target);
        auto lines = ReadLines(in_place ? target : GetBasePath() / filename);
        const auto code = MatchInstructions(FindRoutine(lines, routine), mnemonics);
        if (code.empty())
        {
            return false;
        }
        bool changed = false;
        for (std::size_t i = 0; i < code.size() && i < operands.size(); ++i)
        {
            if (!operands[i] || operand_value(code[i].operands[0]) == operands[i]->first)
            {
                continue;
            }
            AsmSource::ReplaceOperand(lines, code[i], '#' + operands[i]->second);
            AsmSource::SetComment(lines, code[i].line, i < comments.size() ? comments[i] : std::string());
            changed = true;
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
    };
    // A room is written as its rooms.inc constant when it has one, as the disassembly does.
    const auto room_operand = [&](uint16_t room) -> OperandValue
    {
        const auto names = GetRoomConstantsForRoom(room);
        if (!names.empty())
        {
            return std::make_pair(static_cast<int64_t>(room), names.front());
        }
        return HexOperand(room, 4);
    };
    // The comment for a room test: the room it now tests.
    const auto room_comment = [&](const auto& effect) -> std::string
    {
        return effect ? m_roomlist.at(effect->room)->name : std::string("No room: effect switched off");
    };
    try
    {
        if (m_palette_anim_code)
        {
            std::vector<OperandValue> operands(PALETTE_ANIMATION_INSTRUCTIONS.size());
            std::vector<std::string> comments(PALETTE_ANIMATION_INSTRUCTIONS.size());
            const auto& p = m_room_effects.palette_animation;
            operands[0] = p ? room_operand(p->room) : HexOperand(NO_ROOM, 4);
            comments[0] = room_comment(p);
            if (p)
            {
                const auto timing = EncodePaletteAnimationTiming(p->frame_delay);
                if (!timing)
                {
                    return false;
                }
                operands[1] = HexOperand(timing->step_mask, 2);
                operands[2] = HexOperand(timing->phase_mask, 4);
                operands[3] = HexOperand(timing->shift, 2);
                operands[4] = HexOperand(EncodeCramWrite(p->slots[0]), 8);
                operands[5] = HexOperand(EncodeCramWrite(p->slots[1]), 8);
                // As the disassembly comments them: the CRAM byte address written.
                comments[4] = StrPrintf("Write CRAM 0x%04X", p->slots[0] * 2);
                comments[5] = StrPrintf("Write CRAM 0x%04X", p->slots[1] * 2);
            }
            if (!patch(m_palette_anim_code_filename, RomLabels::Rooms::PALETTE_ANIM_ROUTINE, PALETTE_ANIMATION_INSTRUCTIONS, operands, comments))
            {
                return false;
            }
        }
        if (m_tile_anim_code)
        {
            std::vector<OperandValue> operands(TILE_ANIMATION_INSTRUCTIONS.size());
            std::vector<std::string> comments(TILE_ANIMATION_INSTRUCTIONS.size());
            const auto& t = m_room_effects.tile_animation_frame_count;
            operands[0] = t ? room_operand(t->room) : HexOperand(NO_ROOM, 4);
            comments[0] = room_comment(t);
            if (t)
            {
                operands[1] = HexOperand(t->frame_count, 2);
            }
            if (!patch(m_tile_anim_code_filename, RomLabels::Rooms::TILE_ANIM_ROUTINE, TILE_ANIMATION_INSTRUCTIONS, operands, comments))
            {
                return false;
            }
        }
        if (m_warp_pad_code)
        {
            const auto& n = m_room_effects.nole_warp_pad;
            const auto operand = n ? room_operand(n->room) : HexOperand(NO_ROOM, 4);
            const auto target = dir / RomLabels::Rooms::WARP_PAD_CODE_FILE;
            const bool in_place = std::filesystem::exists(target);
            auto lines = ReadLines(in_place ? target : GetBasePath() / RomLabels::Rooms::WARP_PAD_CODE_FILE);
            const auto code = FindWarpPadCode(lines);
            if (operand_value(code.room.operands[0]) != operand->first)
            {
                AsmSource::ReplaceOperand(lines, code.room, '#' + operand->second);
                AsmSource::SetComment(lines, code.room.line, room_comment(n));
            }
            else if (in_place)
            {
                return true;
            }
            if (!WriteAsmLines(target, lines))
            {
                return false;
            }
        }
        return true;
    }
    catch (const std::exception&)
    {
    }
    return false;
}

const std::optional<RoomData::RoomMusic>& RoomData::GetRoomMusic() const
{
    return m_room_music;
}

const std::string& RoomData::GetRoomMusicError() const
{
    return m_room_music_error;
}

std::optional<std::string> RoomData::CheckRoomMusic(const std::optional<RoomMusic>& music) const
{
    if (!music)
    {
        if (m_room_music_orig)
        {
            return std::string("The room music cannot be removed: the code always plays it.");
        }
        return std::nullopt;
    }
    if (!m_room_music_orig)
    {
        return "The room music code was not recognised (" + m_room_music_error + "), so its music cannot be set.";
    }
    return RoomMusicFlagsProblem(*music, GetFlagCount());
}

bool RoomData::SetRoomMusic(const std::optional<RoomMusic>& music)
{
    if (CheckRoomMusic(music))
    {
        return false;
    }
    m_room_music = music;
    return true;
}

std::string RoomData::GetRoomMusicYaml() const
{
    const auto hex = [](uint8_t value) { return StrPrintf("0x%02X", value); };
    YAML::Emitter out;
    out << YAML::BeginMap;
    if (m_room_music)
    {
        out << YAML::Key << ROOM_MUSIC_TRACKS_KEY << YAML::Value << YAML::Flow << YAML::BeginSeq;
        for (const auto track : m_room_music->tracks)
        {
            out << hex(track);
        }
        out << YAML::EndSeq;
        out << YAML::Comment("the sound command for each room music index");
        out << YAML::Key << ROOM_MUSIC_TREE_WARP_TRACK_KEY << YAML::Value << hex(m_room_music->tree_warp_track);
        out << YAML::Comment("warp pads play the tree warp while this plays");
        out << YAML::Key << ROOM_MUSIC_SILENT_KEY << YAML::Value << StrPrintf("0x%03X", m_room_music->silent_while_flag);
        out << YAML::Comment("nothing plays while this flag is set");
        out << YAML::Key << ROOM_MUSIC_SWAPS_KEY << YAML::Value << YAML::BeginSeq;
        for (const auto& swap : m_room_music->swaps)
        {
            out << YAML::Flow << YAML::BeginMap;
            out << YAML::Key << ROOM_MUSIC_SWAP_TRACK_KEY << YAML::Value << hex(swap.track);
            out << YAML::Key << ROOM_MUSIC_SWAP_FLAG_KEY << YAML::Value << StrPrintf("0x%03X", swap.flag);
            out << YAML::Key << ROOM_MUSIC_SWAP_PLAYS_KEY << YAML::Value << hex(swap.plays);
            out << YAML::EndMap;
            const auto name = Labels::Get(Labels::C_FLAGS, swap.flag);
            out << YAML::Comment("then: this track plays that once the flag is set" +
                (name ? " (" + wstr_to_utf8(*name) + ")" : std::string()));
        }
        out << YAML::EndSeq;
    }
    out << YAML::EndMap;
    return std::string(out.c_str()) + "\n";
}

bool RoomData::ApplyRoomMusicYaml(const std::string& yaml, std::string* error)
{
    const auto fail = [&](const std::string& reason)
    {
        if (error)
        {
            *error = reason;
        }
        Debug("Room music not applied: " + reason);
        return false;
    };
    const auto read_byte = [](const YAML::Node& node, const std::string& what)
    {
        int value = 0;
        if (!node || !node.IsScalar() || !YAML::convert<int>::decode(node, value) || value < 0 || value > 0xFF)
        {
            throw std::runtime_error(what + " must be a number between 0 and 255.");
        }
        return static_cast<uint8_t>(value);
    };
    std::optional<RoomMusic> music;
    try
    {
        const YAML::Node root = YAML::Load(yaml);
        if (!root.IsNull() && !root.IsMap())
        {
            return fail("The room music must be a map.");
        }
        if (root.size() > 0)
        {
            // Every key once: yaml-cpp keeps a repeated key, and node[key] would quietly give its
            // first value.
            const std::vector<std::string> keys = { ROOM_MUSIC_TRACKS_KEY, ROOM_MUSIC_TREE_WARP_TRACK_KEY, ROOM_MUSIC_SILENT_KEY,
                ROOM_MUSIC_SWAPS_KEY };
            std::set<std::string> seen;
            for (const auto& entry : root)
            {
                const auto key = entry.first.as<std::string>();
                if (std::find(keys.cbegin(), keys.cend(), key) == keys.cend())
                {
                    return fail("The room music has an unknown key '" + key + "'.");
                }
                if (!seen.insert(key).second)
                {
                    return fail("The room music has '" + key + "' twice.");
                }
            }
            for (const auto& key : keys)
            {
                if (!root[key])
                {
                    return fail("The room music lacks '" + key + "'.");
                }
            }
            RoomMusic m;
            const auto& tracks = root[ROOM_MUSIC_TRACKS_KEY];
            if (!tracks.IsSequence() || tracks.size() != m.tracks.size())
            {
                return fail(StrPrintf("%s must list %d tracks.", ROOM_MUSIC_TRACKS_KEY, static_cast<int>(m.tracks.size())));
            }
            for (std::size_t i = 0; i < m.tracks.size(); ++i)
            {
                m.tracks[i] = read_byte(tracks[i], ROOM_MUSIC_TRACKS_KEY);
            }
            m.tree_warp_track = read_byte(root[ROOM_MUSIC_TREE_WARP_TRACK_KEY], ROOM_MUSIC_TREE_WARP_TRACK_KEY);
            const auto read_flag = [](const YAML::Node& node, const std::string& what)
            {
                int value = 0;
                if (!node || !node.IsScalar() || !YAML::convert<int>::decode(node, value) || value < 0 || value > 0xFFFF)
                {
                    throw std::runtime_error(what + " must be a flag, a number between 0 and 65535.");
                }
                return static_cast<uint16_t>(value);
            };
            m.silent_while_flag = read_flag(root[ROOM_MUSIC_SILENT_KEY], ROOM_MUSIC_SILENT_KEY);
            const auto& swaps = root[ROOM_MUSIC_SWAPS_KEY];
            if (!swaps.IsSequence() || swaps.size() != m.swaps.size())
            {
                return fail(StrPrintf("%s must list %d swaps: the code has that many.", ROOM_MUSIC_SWAPS_KEY, static_cast<int>(m.swaps.size())));
            }
            for (std::size_t i = 0; i < m.swaps.size(); ++i)
            {
                const auto& swap = swaps[i];
                const std::string where = StrPrintf("%s[%d]", ROOM_MUSIC_SWAPS_KEY, static_cast<int>(i));
                const std::vector<std::string> swap_keys = { ROOM_MUSIC_SWAP_TRACK_KEY, ROOM_MUSIC_SWAP_FLAG_KEY, ROOM_MUSIC_SWAP_PLAYS_KEY };
                if (!swap.IsMap())
                {
                    return fail(where + " must be a map.");
                }
                std::set<std::string> swap_seen;
                for (const auto& entry : swap)
                {
                    const auto key = entry.first.as<std::string>();
                    if (std::find(swap_keys.cbegin(), swap_keys.cend(), key) == swap_keys.cend() || !swap_seen.insert(key).second)
                    {
                        return fail(where + " has an unknown or repeated key '" + key + "'.");
                    }
                }
                if (swap_seen.size() != swap_keys.size())
                {
                    return fail(where + " must give track, flag and plays.");
                }
                m.swaps[i].track = read_byte(swap[ROOM_MUSIC_SWAP_TRACK_KEY], where + ".track");
                m.swaps[i].flag = read_flag(swap[ROOM_MUSIC_SWAP_FLAG_KEY], where + ".flag");
                m.swaps[i].plays = read_byte(swap[ROOM_MUSIC_SWAP_PLAYS_KEY], where + ".plays");
            }
            music = m;
        }
    }
    catch (const std::exception& e)
    {
        return fail(e.what());
    }
    if (const auto reason = CheckRoomMusic(music))
    {
        return fail(*reason);
    }
    m_room_music = music;
    return true;
}

bool RoomData::RomLoadRoomMusic(const Rom& rom)
{
    // Code that differs from the stock routines (a modified ROM) simply has no music: nothing
    // here fails the load.
    m_room_music.reset();
    m_room_music_error.clear();
    try
    {
        RoomMusic m;
        const uint32_t table = CheckRomRoomMusicCode(rom);
        CheckRomWarpPadCode(rom);
        for (std::size_t i = 0; i < m.tracks.size(); ++i)
        {
            m.tracks[i] = rom.read<uint8_t>(static_cast<uint32_t>(table + i));
        }
        m.tree_warp_track = static_cast<uint8_t>(rom.read<uint16_t>(rom.get_address(RomLabels::Rooms::TREE_WARP_TRACK_CHECK)));
        if (rom.get_address(RomLabels::Rooms::ROOM_MUSIC_TABLE_LOAD) != rom.get_section(RomLabels::Rooms::ROOM_MUSIC_CODE).begin + 0x12)
        {
            throw std::runtime_error("this library's addresses for " + RomLabels::Rooms::ROOM_MUSIC_ROUTINE + " disagree");
        }
        ReadRoomMusicCode(CodeShape::ReadRom(rom, RoomMusicShape()), m);
        m_room_music = m;
        if (const auto problem = RoomMusicFlagsProblem(m, GetFlagCount()))
        {
            throw std::runtime_error(*problem);
        }
    }
    catch (const std::exception& e)
    {
        m_room_music.reset();
        m_room_music_error = e.what();
    }
    m_room_music_orig = m_room_music;
    return true;
}

bool RoomData::RomPrepareInjectRoomMusic(const Rom& rom)
{
    namespace L = RomLabels::Rooms;
    if (!m_room_music_orig || !m_room_music)
    {
        return !m_room_music;
    }
    // Only into the code the music was read from.
    try
    {
        CheckRomRoomMusicCode(rom);
        CheckRomWarpPadCode(rom);
        const auto& m = *m_room_music;
        m_pending_writes.push_back({ L::ROOM_MUSIC_CODE, CodeShape::EncodeRom(rom, RoomMusicShape(), RoomMusicCodeValues(m)) });
        m_pending_writes.push_back({ L::ROOM_MUSIC_TABLE_SECTION, std::make_shared<ByteVector>(m.tracks.cbegin(), m.tracks.cend()) });
        m_pending_writes.push_back({ L::TREE_WARP_TRACK_CHECK, OperandBytes(m.tree_warp_track) });
    }
    catch (const std::exception&)
    {
        return false;
    }
    return true;
}

bool RoomData::AsmLoadRoomMusic()
{
    namespace L = RomLabels::Rooms;
    // A project whose code differs from the stock routines simply has no music: nothing here
    // fails the load.
    m_room_music.reset();
    m_room_music_error.clear();
    try
    {
        // The tracks are SND_* constants (sounds.inc), among the disassembly's defines.
        const auto defines = AsmFile::LoadDefines(GetAsmFilename(), GetBasePath(), RomLabels::DEFINES_SECTION);
        const auto byte = [&](const std::string& operand, const std::string& what)
        {
            const std::string text = Trim(operand.substr(!operand.empty() && operand.front() == '#' ? 1 : 0));
            const int64_t value = AsmFile::ParseValue(text, defines);
            if (value < 0 || value > 0xFF)
            {
                throw std::runtime_error(what + " (" + operand + ") isn't a number from 0 to 255");
            }
            return static_cast<uint8_t>(value);
        };
        RoomMusic m;
        std::size_t i = 0;
        for (const auto& line : FindRoomMusicTable(ReadLines(GetBasePath() / L::ROOM_MUSIC_CODE_FILE)))
        {
            for (const auto& operand : line.operands)
            {
                m.tracks[i++] = byte(operand, L::ROOM_MUSIC_TABLE + "'s tracks");
            }
        }
        const auto warp_pad = FindWarpPadCode(ReadLines(GetBasePath() / L::WARP_PAD_CODE_FILE));
        m.tree_warp_track = byte(warp_pad.track.operands[0], L::WARP_PAD_ROUTINE + "'s tree warp track");
        ReadRoomMusicCode(CodeShape::ReadAsm(ReadLines(GetBasePath() / L::ROOM_MUSIC_CODE_FILE), RoomMusicShape(), defines), m);
        m_room_music = m;
        if (const auto problem = RoomMusicFlagsProblem(m, GetFlagCount()))
        {
            throw std::runtime_error(*problem);
        }
    }
    catch (const std::exception& e)
    {
        m_room_music.reset();
        m_room_music_error = e.what();
    }
    m_room_music_orig = m_room_music;
    return true;
}

bool RoomData::AsmSaveRoomMusic(const std::filesystem::path& dir)
{
    namespace L = RomLabels::Rooms;
    if (!m_room_music_orig || !m_room_music)
    {
        return !m_room_music;
    }
    // Rewrites only the operands whose value changes, so unchanged code is left exactly as it
    // was. A rewritten line loses its comment, which may describe the old value. A value is
    // written as the SND_* constant naming it, if there is one.
    try
    {
        const auto defines = AsmFile::LoadDefines(GetAsmFilename(), GetBasePath(), RomLabels::DEFINES_SECTION);
        const auto value = [&](const std::string& operand)
        {
            return AsmFile::ParseValue(Trim(operand.substr(!operand.empty() && operand.front() == '#' ? 1 : 0)), defines);
        };
        const auto name = [&](uint8_t track) { return ConstantOperand(defines, "SND_", track, 2); };
        const auto& m = *m_room_music;
        const auto patch = [&](const std::string& file, const std::function<bool(std::vector<std::string>&)>& change)
        {
            const auto target = dir / file;
            const bool in_place = std::filesystem::exists(target);
            const auto source = in_place ? target : GetBasePath() / file;
            if (!std::filesystem::exists(source))
            {
                // A project without the code (one loaded from a ROM) has nowhere to write the
                // music, which is only a problem if it changed.
                return m_room_music == m_room_music_orig;
            }
            auto lines = ReadLines(source);
            if (!change(lines) && in_place)
            {
                return true;
            }
            return WriteAsmLines(target, lines);
        };
        const bool table = patch(L::ROOM_MUSIC_CODE_FILE, [&](std::vector<std::string>& lines)
        {
            bool changed = false;
            std::size_t i = 0;
            for (const auto& line : FindRoomMusicTable(lines))
            {
                bool line_changed = false;
                std::string field;
                for (const auto& operand : line.operands)
                {
                    const uint8_t track = m.tracks.at(i++);
                    line_changed = line_changed || value(operand) != track;
                    field += (field.empty() ? "" : ",") + name(track);
                }
                if (line_changed)
                {
                    AsmSource::ReplaceOperand(lines, line, field, true);
                    AsmSource::SetComment(lines, line.line, "");
                    changed = true;
                }
            }
            return CodeShape::WriteAsm(lines, RoomMusicShape(), RoomMusicCodeValues(m), defines) || changed;
        });
        const bool warp_pad = patch(L::WARP_PAD_CODE_FILE, [&](std::vector<std::string>& lines)
        {
            const auto code = FindWarpPadCode(lines);
            if (value(code.track.operands[0]) == m.tree_warp_track)
            {
                return false;
            }
            AsmSource::ReplaceOperand(lines, code.track, '#' + name(m.tree_warp_track));
            AsmSource::SetComment(lines, code.track.line, "");
            return true;
        });
        return table && warp_pad;
    }
    catch (const std::exception&)
    {
    }
    return false;
}


namespace CodeShape {

std::optional<std::set<std::string>> ReadBuildDefines(const std::filesystem::path& main_asm, const std::filesystem::path& base)
{
    const std::string source = main_asm.filename().string();
    const auto list = base / RomLabels::Sprites::BUILD_LIST_FILE;
    if (std::filesystem::exists(list))
    {
        try
        {
            const YAML::Node builds = YAML::LoadFile(list.string())["Builds"];
            if (builds && builds.IsMap())
            {
                for (const auto& build : builds)
                {
                    const auto& entry = build.second;
                    if (!entry.IsMap() || !entry["Source"] || entry["Source"].as<std::string>() != source)
                    {
                        continue;
                    }
                    std::set<std::string> names;
                    if (entry["Defines"] && entry["Defines"].IsMap())
                    {
                        for (const auto& define : entry["Defines"])
                        {
                            names.insert(define.first.as<std::string>());
                        }
                    }
                    return names;
                }
            }
        }
        catch (const std::exception&)
        {
        }
    }
    for (const auto& line : AsmSource::ReadLines(main_asm))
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
        const std::string defines = begin == std::string::npos ? std::string() : text.substr(begin, text.find_first_of(" \t", begin) - begin);
        std::set<std::string> names;
        std::size_t pos = 0;
        while (pos < defines.size())
        {
            const std::size_t end = std::min(defines.find(';', pos), defines.size());
            const std::string define = defines.substr(pos, end - pos);
            if (!define.empty())
            {
                names.insert(define.substr(0, define.find('=')));
            }
            pos = end + 1;
        }
        return names;
    }
    return std::nullopt;
}

} // namespace CodeShape

namespace {

namespace CS = CodeShape;

// The game state's code, as the stock routines have it (every release the same but for the
// addresses, and the calls marked ????, whose targets differ by release). RAM addresses are the
// layout of ram.inc.

// LoadGame, for a blank save: tst.w (Player_X).l / bne.s _lgHaveSave, the intro's flag, the flag
// byte, then ClearGameData and LoadRoom_0. The intro's flag is set unless built with DISABLE_INTRO,
// whose code this isn't.
const CS::Shape& LoadGameNewShape()
{
    namespace L = RomLabels::Rooms;
    static const CS::Shape shape{ "LoadGame", L::ROOM_MUSIC_CODE_FILE, L::STATE_LOAD_GAME_NEW, {
        { "4a79 00ff 5400",                         "tst.w",   { "(Player_X).l" } },
        { "661a",                                   "bne.s",   { "_lgHaveSave" } },
        { "",                                       "if",      { "~def(DISABLE_INTRO)" } },
        { "08f9 {intro_flag:f}",                    "setflag", { "{intro_flag}" } },
        { "",                                       "endif",   {} },
        { "13fc {byte_value:b} {byte:a}",           "move.b",  { "#{byte_value}", "(g_Flags+{byte}).l" } },
        { "6100 00a0",                              "bsr.w",   { "ClearGameData" } },
        { "4200",                                   "clr.b",   { "d0" } },
        { "6000 010c",                              "bra.w",   { "LoadRoom_0" } },
    }, { { "intro_flag", "FLAG_" }, { "byte", "FLAGBYTE_" } } };
    return shape;
}

// ClearGameData, whole. The defence it sets is any: UpdatePlayerDefence replaces it at the first
// room load (LoadRoom_0), so it is no part of the state.
const CS::Shape& ClearGameDataShape()
{
    namespace L = RomLabels::Rooms;
    static const CS::Shape shape{ "ClearGameData", L::ROOM_MUSIC_CODE_FILE, L::STATE_CLEAR_GAME_DATA, {
        { "33fc {health:w} 00ff 543e",              "move.w", { "#{health}", "(Player_CurrentHealth).l" } },
        { "33fc {max_health:w} 00ff 547e",          "move.w", { "#{max_health}", "(Player_MaxHealth).l" } },
        { "33fc ???? 00ff 547c",                    "move.w", { "*", "(Player_Defence).l" } },
        { "4279 00ff 1bf0",                         "clr.w",  { "(g_CurrentEquippedItems).l" } },
        { "4279 00ff 0fde",                         "clr.w",  { "(g_FrameCount).l" } },
        { "4279 00ff 0fe0",                         "clr.w",  { "(g_MinuteCount).l" } },
        { "4279 00ff 0fe2",                         "clr.w",  { "(g_HourCount).l" } },
        { "41f9 {chests_ram:l}",                    "lea",    { "({chests_ram}).l", "a0" } },
        { "3e3c {chests_clear:w}",                  "move.w", { "#{chests_clear}", "d7" } },
        { "4218",                                   "clr.b",  { "(a0)+" } },
        { "51cf fffc",                              "dbf",    { "d7", "_clrChestLoop" } },
        { "33fc {room:w} 00ff 1204",                "move.w", { "#{room}", "(g_CurrentRoom).l" } },
        { "13fc {x:b} 00ff 5400",                   "move.b", { "#{x}", "(Player_X).l" } },
        { "13fc {y:b} 00ff 5401",                   "move.b", { "#{y}", "(Player_Y).l" } },
        { "13fc {floor:b} 00ff 5439",               "move.b", { "#{floor}", "(Player_FloorHeight).l" } },
        { "33fc {z:w} 00ff 5412",                   "move.w", { "#{z}", "(Player_Z).l" } },
        { "",                                       "if",     { "~def(DISABLE_INTRO)" } },
        { "33fc {playback:w} 00ff 12de",            "move.w", { "#{playback}", "(g_ControllerPlayback).l" } },
        { "",                                       "endif",  {} },
        { "4e75",                                   "rts",    {} },
    }, {} };
    return shape;
}

// LoadRoom_0's first five instructions: the scratch flag byte cleared, then CheckTempHealthRestore
const CS::Shape& LoadRoomShape()
{
    namespace L = RomLabels::Rooms;
    static const CS::Shape shape{ "LoadRoom_0", L::ROOM_MUSIC_CODE_FILE, L::STATE_LOAD_ROOM, {
        { "4241",                                   "clr.w",   { "d1" } },
        { "1239 00ff 1131",                         "move.b",  { "(g_RoomMaxHeight).l", "d1" } },
        { "48a7 c000",                              "movem.w", { "d0-d1", "-(sp)" } },
        { "4239 {scratch:a}",                       "clr.b",   { "(g_Flags+{scratch}).l" } },
        { "6100 0126",                              "bsr.w",   { "CheckTempHealthRestore" } },
    }, { { "scratch", "FLAGBYTE_" } } };
    return shape;
}

// SetRoomVisited, whole: the room's bit of the rooms visited
const CS::Shape& SetRoomVisitedShape()
{
    namespace L = RomLabels::Rooms;
    static const CS::Shape shape{ "SetRoomVisited", L::ROOM_MUSIC_CODE_FILE, L::STATE_SET_ROOM_VISITED, {
        { "3200",                                   "move.w", { "d0", "d1" } },
        { "d241",                                   "add.w",  { "d1", "d1" } },
        { "41f9 ???? ????",                         "lea",    { "(RoomVisitedFlagLookup).l", "a0" } },
        { "3230 1000",                              "move.w", { "(a0,d1.w)", "d1" } },
        { "3401",                                   "move.w", { "d1", "d2" } },
        { "0201 0007",                              "andi.b", { "#$07", "d1" } },
        { "e64a",                                   "lsr.w",  { "#$03", "d2" } },
        { "41f9 {visited_ram:l}",                   "lea",    { "({visited_ram}).l", "a0" } },
        { "03f0 2000",                              "bset",   { "d1", "(a0,d2.w)" } },
        { "4e75",                                   "rts",    {} },
    }, {} };
    return shape;
}

// CheckTempHealthRestore, whole. Its other two bit numbers are the engine's STATUS_NOHEAL (4) and
// LPA_NO_MENU (2).
const CS::Shape& TempHealthRestoreShape()
{
    namespace L = RomLabels::Rooms;
    static const CS::Shape shape{ "CheckTempHealthRestore", L::ROOM_MUSIC_CODE_FILE, L::STATE_TEMP_HEALTH_RESTORE, {
        { "08b9 {duel_flag:f}",                     "clearflag", { "{duel_flag}" } },
        { "672c",                                   "beq.s",     { "_thrDone" } },
        { "08b9 0004 00ff 1146",                    "bclr",      { "#STATUS_NOHEAL", "(g_PlayerStatus).l" } },
        { "08b9 0002 00ff 1153",                    "bclr",      { "#LPA_NO_MENU", "(g_LockPlayerActions).l" } },
        { "33f9 00ff 5458 00ff 543e",               "move.w",    { "(Player_TempHealth).l", "(Player_CurrentHealth).l" } },
        { "4eb9 0001 03aa",                         "jsr",       { "(j_RefreshCurrentHealthHUD).l" } },
        { "4eb9 0001 036c",                         "jsr",       { "(j_MarkHUDForUpdate).l" } },
        { "4eb9 0001 0340",                         "jsr",       { "(j_RefreshHUD).l" } },
        { "4e75",                                   "rts",       {} },
    }, { { "duel_flag", "FLAG_" } } };
    return shape;
}

// CheckPocketsTransform, whole: the flag tested (and cleared on a revert: one value), the room
// table read by its lea (straight after its rts: PocketsRoomsShape) and counted by its moveq
// (three rooms), the AnimCtrl:SpriteGraphic word and SpriteType of the form, and the word,
// AnimFlags and lock mask of the revert
const CS::Shape& PocketsTransformShape()
{
    namespace L = RomLabels::Rooms;
    static const CS::Shape shape{ "CheckPocketsTransform", L::ROOM_MUSIC_CODE_FILE, L::STATE_POCKETS_TRANSFORM, {
        { "0839 {flag:f}",                          "testflag",  { "{flag}" } },
        { "674a",                                   "beq.s",     { "_pocketsDone" } },
        { "41fa 004a",                              "lea",       { "RoomsPocketsXformReversed(pc)", "a0" } },
        { "3039 00ff 1204",                         "move.w",    { "(g_CurrentRoom).l", "d0" } },
        { "7e02",                                   "moveq",     { "#2", "d7" } },
        { "b058",                                   "cmp.w",     { "(a0)+", "d0" } },
        { "6716",                                   "beq.s",     { "_revertForm" } },
        { "51cf fffa",                              "dbf",       { "d7", "_revertScan" } },
        { "33fc {form:w} 00ff 540a",                "move.w",    { "#{form}", "(Player_AnimCtrl).l" } },
        { "13fc {sprite_type:b} 00ff 543b",         "move.b",    { "#{sprite_type}", "(Player_SpriteType).l" } },
        { "4e75",                                   "rts",       {} },
        { "33fc {revert_form:w} 00ff 540a",         "move.w",    { "#{revert_form}", "(Player_AnimCtrl).l" } },
        { "13fc {revert_anim_flags:b} 00ff 546f",   "move.b",    { "#{revert_anim_flags}", "(Player_AnimFlags).l" } },
        { "08b9 {flag:f}",                          "clearflag", { "{flag}" } },
        { "0239 {revert_locks_and:b} 00ff 1153",    "andi.b",    { "#{revert_locks_and}", "(g_LockPlayerActions).l" } },
        { "6100 ????",                              "bsr.w",     { "LoadPlayerPalette" } },
        { "4e75",                                   "rts",       {} },
    }, { { "flag", "FLAG_" }, { "sprite_type", "SPR_" } } };
    return shape;
}

// RoomsPocketsXformReversed, the rooms CheckPocketsTransform reverts the form in
const CS::Shape& PocketsRoomsShape()
{
    namespace L = RomLabels::Rooms;
    static const CS::Shape shape{ "RoomsPocketsXformReversed", L::ROOM_MUSIC_CODE_FILE, L::STATE_POCKETS_ROOMS, {
        { "{room_0:w}",                             "dc.w",      { "{room_0}" } },
        { "{room_1:w}",                             "dc.w",      { "{room_1}" } },
        { "{room_2:w}",                             "dc.w",      { "{room_2}" } },
    }, {} };
    return shape;
}

// InitPlayerForRoom's first instruction, bsr.w CheckPocketsTransform: the rule runs at every room
// load (LoadRoom_0) only because of it. Throws unless the ROM's code (at its RomOffsets address)
// or the disassembly's (the routine's first line) is that call.
constexpr uint16_t OP_BSR_W = 0x6100;

void CheckRomPocketsCall(const Rom& rom)
{
    namespace L = RomLabels::Rooms;
    if (!rom.address_exists(L::STATE_INIT_PLAYER_FOR_ROOM) || !rom.section_exists(L::STATE_POCKETS_TRANSFORM))
    {
        throw std::runtime_error("this library has no address for InitPlayerForRoom");
    }
    const uint32_t at = rom.get_address(L::STATE_INIT_PLAYER_FOR_ROOM);
    const int64_t target = static_cast<int64_t>(at) + 2 + static_cast<int16_t>(rom.read<uint16_t>(at + 2));
    if (rom.read<uint16_t>(at) != OP_BSR_W || target != rom.get_section(L::STATE_POCKETS_TRANSFORM).begin)
    {
        throw std::runtime_error(StrPrintf("InitPlayerForRoom (%s) at $%06X doesn't start with bsr.w CheckPocketsTransform",
            L::ROOM_MUSIC_CODE_FILE.c_str(), at));
    }
}

void CheckAsmPocketsCall(const std::vector<std::string>& lines)
{
    const auto code = AsmSource::FindRoutine(lines, "InitPlayerForRoom");
    if (code.empty() || code.front().mnemonic != "bsr.w" || code.front().operands != std::vector<std::string>{ "CheckPocketsTransform" })
    {
        throw std::runtime_error("InitPlayerForRoom (" + RomLabels::Rooms::ROOM_MUSIC_CODE_FILE + ") doesn't start with bsr.w CheckPocketsTransform");
    }
}

// GetItemInventoryQty and UpdateItemQtyInInventory: an item's nibble, the item id masked
const CS::Shape& GetItemQtyShape()
{
    namespace L = RomLabels::Rooms;
    static const CS::Shape shape{ "GetItemInventoryQty", L::STATE_ITEMS_CODE_FILE, L::STATE_GET_ITEM_QTY, {
        { "48e7 8080",                              "movem.l", { "d0/a0", "-(sp)" } },
        { "41f9 {inventory_ram:l}",                 "lea",     { "({inventory_ram}).l", "a0" } },
        { "0240 {item_mask:w}",                     "andi.w",  { "#{item_mask}", "d0" } },
        { "e240",                                   "asr.w",   { "#$01", "d0" } },
        { "6408",                                   "bcc.s",   { "_giqEven" } },
        { "1230 0000",                              "move.b",  { "(a0,d0.w)", "d1" } },
        { "e809",                                   "lsr.b",   { "#$04", "d1" } },
        { "6004",                                   "bra.s",   { "_giqDone" } },
        { "1230 0000",                              "move.b",  { "(a0,d0.w)", "d1" } },
        { "0241 000f",                              "andi.w",  { "#$000F", "d1" } },
    }, {} };
    return shape;
}

const CS::Shape& SetItemQtyShape()
{
    namespace L = RomLabels::Rooms;
    static const CS::Shape shape{ "UpdateItemQtyInInventory", L::STATE_ITEMS_CODE_FILE, L::STATE_SET_ITEM_QTY, {
        { "48e7 c080",                              "movem.l", { "d0-d1/a0", "-(sp)" } },
        { "41f9 {inventory_ram:l}",                 "lea",     { "({inventory_ram}).l", "a0" } },
        { "0240 {item_mask:w}",                     "andi.w",  { "#{item_mask}", "d0" } },
        { "e240",                                   "asr.w",   { "#$01", "d0" } },
        { "640a",                                   "bcc.s",   { "_uiqEven" } },
        { "0230 000f 0000",                         "andi.b",  { "#$0F", "(a0,d0.w)" } },
        { "e909",                                   "lsl.b",   { "#$04", "d1" } },
        { "600a",                                   "bra.s",   { "_uiqStore" } },
        { "0230 00f0 0000",                         "andi.b",  { "#$F0", "(a0,d0.w)" } },
        { "0201 000f",                              "andi.b",  { "#$0F", "d1" } },
        { "8330 0000",                              "or.b",    { "d1", "(a0,d0.w)" } },
    }, {} };
    return shape;
}

// AddGold, to its saturation
const CS::Shape& AddGoldShape()
{
    namespace L = RomLabels::Rooms;
    static const CS::Shape shape{ "AddGold", L::STATE_STATS_CODE_FILE, L::STATE_ADD_GOLD, {
        { "d179 00ff 120e",                         "add.w",  { "d0", "(g_Gold).l" } },
        { "6408",                                   "bcc.s",  { "_goldHUD" } },
        { "33fc {gold_limit:w} 00ff 120e",          "move.w", { "#{gold_limit}", "(g_Gold).l" } },
    }, {} };
    return shape;
}

// IncrementSwordCharge's _applyRate: the full charge, three operands
const CS::Shape& SwordChargeShape()
{
    namespace L = RomLabels::Rooms;
    static const CS::Shape shape{ "IncrementSwordCharge", L::STATE_STATS_CODE_FILE, L::STATE_SWORD_CHARGE, {
        { "0c79 {full:w} 00ff 120a",                "cmpi.w", { "#{full}", "(g_SwordChargeMeter).l" } },
        { "641c",                                   "bcc.s",  { "_incDone" } },
        { "d179 00ff 120a",                         "add.w",  { "d0", "(g_SwordChargeMeter).l" } },
        { "0c79 {full:w} 00ff 120a",                "cmpi.w", { "#{full}", "(g_SwordChargeMeter).l" } },
        { "6308",                                   "bls.s",  { "_chargeHUD" } },
        { "33fc {full:w} 00ff 120a",                "move.w", { "#{full}", "(g_SwordChargeMeter).l" } },
    }, {} };
    return shape;
}

// GetItem, from its entry through its Life Stock branch
const CS::Shape& GetItemShape()
{
    namespace L = RomLabels::Rooms;
    static const CS::Shape shape{ "GetItem", L::STATE_ITEMS_CODE_FILE, L::STATE_GET_ITEM, {
        { "48e7 fffe",                              "movem.l", { "d0-a6", "-(sp)" } },
        { "0c00 {item:b}",                          "cmpi.b",  { "#{item}", "d0" } },
        { "6622",                                   "bne.s",   { "_giNormal" } },
        { "303c {max_health_gain:w}",               "move.w",  { "#{max_health_gain}", "d0" } },
        { "4bf9 00ff 5400",                         "lea",     { "(Player_X).l", "a5" } },
        { "4eb9 0001 0370",                         "jsr",     { "(j_AddToMaxHealth).l" } },
        { "303c {health_gain:w}",                   "move.w",  { "#{health_gain}", "d0" } },
        { "4eb9 0001 0338",                         "jsr",     { "(j_AddHealth).l" } },
        { "4eb9 0000 049a",                         "jsr",     { "(j_SetLifestockSoldFlag).l" } },
        { "6010",                                   "bra.s",   { "_giHUD" } },
    }, { { "item", "ITM_" } } };
    return shape;
}

// The end of InitLoadGameState, which every load runs before the slot's values are read: the
// sub-position (a save holds only the cell)
const CS::Shape& InitLoadGameShape()
{
    namespace L = RomLabels::Rooms;
    static const CS::Shape shape{ "InitLoadGameState", L::ROOM_MUSIC_CODE_FILE, L::STATE_INIT_LOAD_GAME, {
        { "13fc {sub_x:b} 00ff 5402",               "move.b", { "#{sub_x}", "(Player_SubX).l" } },
        { "13fc {sub_y:b} 00ff 5403",               "move.b", { "#{sub_y}", "(Player_SubY).l" } },
        { "33fc 0000 00ff 540a",                    "move.w", { "#$0000", "(Player_AnimCtrl).l" } },
        { "4e75",                                   "rts",    {} },
    }, {} };
    return shape;
}

// UpdateEkeEkeHUD's first four instructions: the item whose count the HUD shows
const CS::Shape& HudItemShape()
{
    namespace L = RomLabels::Rooms;
    static const CS::Shape shape{ "UpdateEkeEkeHUD", L::STATE_HUD_CODE_FILE, L::STATE_HUD_ITEM, {
        { "7e00",                                   "moveq",  { "#$00000000", "d7" } },
        { "103c {item:b}",                          "move.b", { "#{item}", "d0" } },
        { "4eb9 ???? ????",                         "jsr",    { "(j_GetItemQtyAndMaxQty).l" } },
        { "1e01",                                   "move.b", { "d1", "d7" } },
    }, { { "item", "ITM_" } } };
    return shape;
}

// (A room operand changed is written as a number, not as a ROOM_ constant: after a room is moved,
// the constants the disassembly holds on disk name the rooms as they were.)

// The code shapes the state rules and the new game rules are read from, in the order read
const std::vector<const CS::Shape*>& StateRulesShapes()
{
    static const std::vector<const CS::Shape*> shapes = { &ClearGameDataShape(), &SetRoomVisitedShape(), &GetItemQtyShape(),
        &SetItemQtyShape(), &LoadRoomShape(), &TempHealthRestoreShape(), &AddGoldShape(), &SwordChargeShape(), &GetItemShape(),
        &HudItemShape(), &PocketsTransformShape(), &PocketsRoomsShape() };
    return shapes;
}

const std::vector<const CS::Shape*>& NewGameShapes()
{
    static const std::vector<const CS::Shape*> shapes = { &LoadGameNewShape(), &ClearGameDataShape(), &InitLoadGameShape() };
    return shapes;
}

using ShapeValues = std::map<const CS::Shape*, CS::Values>;

// SaveGameRamPtrs: the RAM blocks the save holds, as {address, bytes}, in order
struct RamBlock
{
    uint32_t address = 0;
    uint32_t bytes = 0;
};
// The table is a list of {dc.l address, dc.w bytes - 1}, ended by dc.l 0: no more than this many
constexpr std::size_t MAX_SAVE_BLOCKS = 64;
constexpr uint32_t RAM_BEGIN = 0xFF0000;
// The facing is RotationAndSize's top two bits
constexpr int FACING_SHIFT = 6;
constexpr int64_t FACING_BITS = 0xC0;

std::vector<RamBlock> ReadRomSaveBlocks(const Rom& rom)
{
    namespace L = RomLabels::Rooms;
    if (!rom.address_exists(L::STATE_SAVE_RAM_PTRS))
    {
        throw std::runtime_error("this library has no address for SaveGameRamPtrs");
    }
    const uint32_t table = rom.get_address(L::STATE_SAVE_RAM_PTRS);
    std::vector<RamBlock> blocks;
    for (uint32_t at = table; blocks.size() <= MAX_SAVE_BLOCKS; at += 6)
    {
        const uint32_t address = rom.read<uint32_t>(at);
        if (address == 0)
        {
            return blocks;
        }
        if (address < RAM_BEGIN)
        {
            break;
        }
        blocks.push_back({ address, rom.read<uint16_t>(at + 4) + 1u });
    }
    throw std::runtime_error(StrPrintf("SaveGameRamPtrs (%s) at $%06X isn't the table this library knows",
        RomLabels::Rooms::STATE_SAVE_CODE_FILE.c_str(), table));
}

std::vector<RamBlock> ReadAsmSaveBlocks(const std::vector<std::string>& lines, const CS::Defines& defines)
{
    const std::string label = "SaveGameRamPtrs";
    const auto fail = [&]()
    {
        return std::runtime_error(label + " (" + RomLabels::Rooms::STATE_SAVE_CODE_FILE + ") isn't the table this library knows");
    };
    std::vector<AsmSource::CodeLine> code;
    bool found = false;
    for (std::size_t i = 0; i < lines.size(); ++i)
    {
        std::string name;
        std::string text = lines[i];
        if (IsLabelLine(text, &name))
        {
            if (found)
            {
                break;
            }
            if (name != label)
            {
                continue;
            }
            found = true;
            text = std::string(name.size() + 1, ' ') + text.substr(name.size() + 1);
        }
        if (found)
        {
            if (const auto line = AsmSource::ParseCodeLine(text, i))
            {
                code.push_back(*line);
            }
        }
    }
    std::vector<RamBlock> blocks;
    for (std::size_t i = 0; i < code.size() && blocks.size() <= MAX_SAVE_BLOCKS; i += 2)
    {
        if (code[i].mnemonic != "dc.l" || code[i].operands.size() != 1)
        {
            break;
        }
        const int64_t address = CS::Evaluate(code[i].operands[0], defines);
        if (address == 0)
        {
            return blocks;
        }
        if (address < RAM_BEGIN || i + 1 >= code.size() || code[i + 1].mnemonic != "dc.w" || code[i + 1].operands.size() != 1)
        {
            break;
        }
        const int64_t length = CS::Evaluate(code[i + 1].operands[0], defines);
        if (length < 0 || length > 0xFFFF)
        {
            break;
        }
        blocks.push_back({ static_cast<uint32_t>(address), static_cast<uint32_t>(length) + 1 });
    }
    throw fail();
}

// DebugModeEnable, the ROM header's word (RomLabels::Rooms::STATE_DEBUG_MODE_ENABLE): its section's
// two bytes
uint32_t RomDebugModeEnableAddress(const Rom& rom)
{
    namespace L = RomLabels::Rooms;
    if (!rom.section_exists(L::STATE_DEBUG_MODE_ENABLE) || rom.get_section(L::STATE_DEBUG_MODE_ENABLE).size() != 2)
    {
        throw std::runtime_error("this library has no address for the ROM header's " + L::STATE_DEBUG_MODE_ENABLE);
    }
    return rom.get_section(L::STATE_DEBUG_MODE_ENABLE).begin;
}

// Where the disassembly defines DebugModeEnable: the file (from the base path) of the first include
// of the release's entry point whose label line defines it, the line and its dc.w, and the value
struct AsmHeaderWord
{
    std::string file;
    AsmSource::CodeLine code;
    uint16_t value = 0;
};

// The DebugModeEnable definition in lines (a file's): its dc.w, or nullopt if no line defines the
// label. Throws if the line isn't one word the defines evaluate.
std::optional<std::pair<AsmSource::CodeLine, uint16_t>> FindAsmDebugModeEnable(const std::vector<std::string>& lines,
    const CS::Defines& defines, const std::string& file)
{
    const std::string& label = RomLabels::Rooms::STATE_DEBUG_MODE_ENABLE;
    for (std::size_t i = 0; i < lines.size(); ++i)
    {
        std::string name;
        if (!IsLabelLine(lines[i], &name) || name != label)
        {
            continue;
        }
        // The label's column blanked, so that the operand's place is the line's
        const std::string text = std::string(name.size() + 1, ' ') + lines[i].substr(name.size() + 1);
        const auto code = AsmSource::ParseCodeLine(text, i);
        const int64_t value = code && code->mnemonic == "dc.w" && code->operands.size() == 1 ? CS::Evaluate(code->operands[0], defines) : -1;
        if (value < 0 || value > 0xFFFF)
        {
            throw std::runtime_error(label + " (" + file + ") isn't defined as one word (dc.w)");
        }
        return std::pair{ *code, static_cast<uint16_t>(value) };
    }
    return std::nullopt;
}

AsmHeaderWord ReadAsmDebugModeEnable(const std::filesystem::path& main_asm, const std::filesystem::path& base,
    const CS::Defines& defines)
{
    const auto lines = AsmSource::ReadLines(main_asm);
    for (std::size_t i = 0; i < lines.size(); ++i)
    {
        // Its includes, each its own line (some after a label, as Defines: is)
        std::string name;
        const std::string text = IsLabelLine(lines[i], &name) ? std::string(name.size() + 1, ' ') + lines[i].substr(name.size() + 1)
                                                              : lines[i];
        const auto code = AsmSource::ParseCodeLine(text, i);
        if (!code || code->mnemonic != "include" || code->operands.size() != 1 || code->operands[0].size() < 2 ||
            code->operands[0].front() != '"' || code->operands[0].back() != '"')
        {
            continue;
        }
        const std::string file = code->operands[0].substr(1, code->operands[0].size() - 2);
        if (!std::filesystem::exists(base / file))
        {
            continue;
        }
        if (const auto found = FindAsmDebugModeEnable(AsmSource::ReadLines(base / file), defines, file))
        {
            return { file, found->first, found->second };
        }
    }
    throw std::runtime_error(main_asm.filename().string() + " includes no file that defines " + RomLabels::Rooms::STATE_DEBUG_MODE_ENABLE);
}

const RamBlock& SaveBlock(const std::vector<RamBlock>& blocks, int64_t address, const std::string& what)
{
    const auto it = std::find_if(blocks.cbegin(), blocks.cend(), [&](const RamBlock& block) { return block.address == address; });
    if (it == blocks.cend())
    {
        throw std::runtime_error(StrPrintf("SaveGameRamPtrs saves no block at $%06X, ", static_cast<unsigned>(address)) + what);
    }
    return *it;
}

// The rules the code and the save's blocks give. Throws, saying why, if they don't fit together.
RoomData::GameStateRules MakeGameStateRules(const std::vector<RamBlock>& blocks, ShapeValues& v)
{
    RoomData::GameStateRules r;
    const auto& flags = SaveBlock(blocks, CS::FLAGS_RAM, "the flags (g_Flags)");
    const auto& more_flags = SaveBlock(blocks, CS::FLAGS_RAM + flags.bytes, "the flags after g_Flags (g_AdditionalFlags)");
    const uint32_t flag_bytes = flags.bytes + more_flags.bytes;
    if (flag_bytes > CS::FLAG_BYTES_ADDRESSABLE)
    {
        throw std::runtime_error(StrPrintf("the flags (g_Flags) are $%X bytes, more than a flag operand can address", flag_bytes));
    }
    r.flags = static_cast<uint16_t>(flag_bytes * 8);
    const auto& clear = v[&ClearGameDataShape()];
    const auto& chests = SaveBlock(blocks, clear.at("chests_ram"), "the chests ClearGameData clears");
    if (chests.bytes != clear.at("chests_clear") + 1 || chests.bytes * 8 > 0xFFFF)
    {
        throw std::runtime_error("ClearGameData doesn't clear the chests' block (g_ChestOpenFlags) SaveGameRamPtrs saves");
    }
    r.chests = static_cast<uint16_t>(chests.bytes * 8);
    const auto& visited = SaveBlock(blocks, v[&SetRoomVisitedShape()].at("visited_ram"), "the rooms visited SetRoomVisited sets");
    if (visited.bytes * 8 > 0xFFFF)
    {
        throw std::runtime_error("the rooms visited (g_RoomVisitedFlags) are too many");
    }
    r.rooms_visited = static_cast<uint16_t>(visited.bytes * 8);
    const auto& get = v[&GetItemQtyShape()];
    if (get != v[&SetItemQtyShape()])
    {
        throw std::runtime_error("GetItemInventoryQty and UpdateItemQtyInInventory don't read the same inventory");
    }
    const int64_t items = get.at("item_mask") + 1;
    const auto& inventory = SaveBlock(blocks, get.at("inventory_ram"), "the inventory (g_Inventory)");
    if ((items & (items - 1)) != 0 || items > 0x100 || static_cast<uint32_t>(items / 2) > inventory.bytes)
    {
        throw std::runtime_error(StrPrintf("the inventory's item mask ($%04X) isn't one less than a power of two whose items "
            "the saved inventory holds, a nibble each", static_cast<unsigned>(get.at("item_mask"))));
    }
    r.inventory_items = static_cast<uint16_t>(items);
    r.scratch_flag_byte = static_cast<uint16_t>(v[&LoadRoomShape()].at("scratch"));
    r.duel_flag = static_cast<uint16_t>(v[&TempHealthRestoreShape()].at("duel_flag"));
    r.gold_limit = static_cast<uint16_t>(v[&AddGoldShape()].at("gold_limit"));
    r.sword_charge_full = static_cast<uint16_t>(v[&SwordChargeShape()].at("full"));
    const auto& item = v[&GetItemShape()];
    r.life_stock_item = static_cast<uint8_t>(item.at("item"));
    r.life_stock_max_health_gain = static_cast<uint16_t>(item.at("max_health_gain"));
    r.life_stock_health_gain = static_cast<uint16_t>(item.at("health_gain"));
    r.hud_item = static_cast<uint8_t>(v[&HudItemShape()].at("item"));
    const auto& pockets = v[&PocketsTransformShape()];
    r.pockets.flag = static_cast<uint16_t>(pockets.at("flag"));
    r.pockets.form = static_cast<uint16_t>(pockets.at("form"));
    r.pockets.sprite_type = static_cast<uint8_t>(pockets.at("sprite_type"));
    r.pockets.revert_form = static_cast<uint16_t>(pockets.at("revert_form"));
    r.pockets.revert_anim_flags = static_cast<uint8_t>(pockets.at("revert_anim_flags"));
    r.pockets.revert_locks_and = static_cast<uint8_t>(pockets.at("revert_locks_and"));
    const auto& rooms = v[&PocketsRoomsShape()];
    for (std::size_t i = 0; i < r.pockets.revert_rooms.size(); ++i)
    {
        r.pockets.revert_rooms[i] = static_cast<uint16_t>(rooms.at("room_" + std::to_string(i)));
    }
    return r;
}

// ClearGameData's move.w #$00FE,(g_ControllerPlayback).l: the controller playback's lock (its timer
// byte the hold, $FE, with no buttons), which the new game starts with
constexpr int64_t NEW_GAME_PLAYBACK_LOCK = 0x00FE;

// The intro's end: the cutscenes the game's code runs as the intro ends (CSA_0112, Friday's story
// and the Statue of Jypta; CSA_0113, the game proper's start), read as cutscenes
const std::vector<uint16_t> INTRO_END_CUTSCENES = { 0x112, 0x113 };

RoomData::NewGameRules MakeNewGameRules(ShapeValues& v)
{
    RoomData::NewGameRules r;
    const auto& load = v[&LoadGameNewShape()];
    const auto& clear = v[&ClearGameDataShape()];
    r.location.room = static_cast<uint16_t>(clear.at("room"));
    r.location.x = static_cast<uint8_t>(clear.at("x"));
    r.location.y = static_cast<uint8_t>(clear.at("y"));
    r.location.sub_x = static_cast<uint8_t>(v[&InitLoadGameShape()].at("sub_x"));
    r.location.sub_y = static_cast<uint8_t>(v[&InitLoadGameShape()].at("sub_y"));
    r.location.z = static_cast<uint16_t>(clear.at("z"));
    r.location.floor = static_cast<uint8_t>(clear.at("floor"));
    r.health = static_cast<uint16_t>(clear.at("health"));
    r.max_health = static_cast<uint16_t>(clear.at("max_health"));
    // The controller playback word: $00FE, the lock (the input playback's hold with no buttons), or 0
    if (clear.at("playback") != NEW_GAME_PLAYBACK_LOCK && clear.at("playback") != 0)
    {
        throw std::runtime_error("ClearGameData's controller playback word ($" + StrPrintf("%04X", static_cast<unsigned>(clear.at("playback"))) +
            ") is neither the lock ($00FE) nor 0");
    }
    r.controls_locked = clear.at("playback") == NEW_GAME_PLAYBACK_LOCK;
    r.flags_set = { static_cast<uint16_t>(load.at("intro_flag")) };
    r.flag_bytes = { { static_cast<uint16_t>(load.at("byte")), static_cast<uint8_t>(load.at("byte_value")) } };
    r.intro_end.cutscenes = INTRO_END_CUTSCENES;
    return r;
}

// The operands each code shape is written with: the values read from it, with the rules' in place
void PutGameStateRules(const RoomData::GameStateRules& r, ShapeValues& v)
{
    v[&LoadRoomShape()]["scratch"] = r.scratch_flag_byte;
    v[&TempHealthRestoreShape()]["duel_flag"] = r.duel_flag;
    v[&SwordChargeShape()]["full"] = r.sword_charge_full;
    auto& item = v[&GetItemShape()];
    item["item"] = r.life_stock_item;
    item["max_health_gain"] = r.life_stock_max_health_gain;
    item["health_gain"] = r.life_stock_health_gain;
    auto& pockets = v[&PocketsTransformShape()];
    pockets["flag"] = r.pockets.flag;
    pockets["form"] = r.pockets.form;
    pockets["sprite_type"] = r.pockets.sprite_type;
    pockets["revert_form"] = r.pockets.revert_form;
    pockets["revert_anim_flags"] = r.pockets.revert_anim_flags;
    pockets["revert_locks_and"] = r.pockets.revert_locks_and;
    auto& rooms = v[&PocketsRoomsShape()];
    for (std::size_t i = 0; i < r.pockets.revert_rooms.size(); ++i)
    {
        rooms["room_" + std::to_string(i)] = r.pockets.revert_rooms[i];
    }
}

void PutNewGameRules(const RoomData::NewGameRules& r, ShapeValues& v)
{
    auto& load = v[&LoadGameNewShape()];
    load["intro_flag"] = r.flags_set.at(0);
    load["byte"] = r.flag_bytes.begin()->first;
    load["byte_value"] = r.flag_bytes.begin()->second;
    auto& clear = v[&ClearGameDataShape()];
    clear["room"] = r.location.room;
    clear["x"] = r.location.x;
    clear["y"] = r.location.y;
    clear["z"] = r.location.z;
    clear["floor"] = r.location.floor;
    auto& init = v[&InitLoadGameShape()];
    init["sub_x"] = r.location.sub_x;
    init["sub_y"] = r.location.sub_y;
    clear["health"] = r.health;
    clear["max_health"] = r.max_health;
    clear["playback"] = r.controls_locked ? NEW_GAME_PLAYBACK_LOCK : 0;
}

// Why the state rules can't be held by the code, beside what is read only, or nullopt
std::optional<std::string> GameStateRulesProblem(const RoomData::GameStateRules& r, std::size_t rooms)
{
    if (r.scratch_flag_byte >= r.flags / 8)
    {
        return StrPrintf("The scratch flag byte 0x%02X is not one of the game's %d flag bytes.", r.scratch_flag_byte, r.flags / 8);
    }
    if (r.hud_item >= r.inventory_items)
    {
        return StrPrintf("The HUD's item %d is not one of the game's %d items.", r.hud_item, r.inventory_items);
    }
    if (r.duel_flag >= r.flags)
    {
        return StrPrintf("The duel flag 0x%03X is not one of the game's %d flags.", r.duel_flag, r.flags);
    }
    if (r.life_stock_item >= r.inventory_items)
    {
        return StrPrintf("The Life Stock item %d is not one of the game's %d items.", r.life_stock_item, r.inventory_items);
    }
    if (r.pockets.flag >= r.flags)
    {
        return StrPrintf("The Pockets flag 0x%03X is not one of the game's %d flags.", r.pockets.flag, r.flags);
    }
    for (const uint16_t room : r.pockets.revert_rooms)
    {
        if (room >= rooms)
        {
            return StrPrintf("The Pockets revert room %d doesn't exist.", room);
        }
    }
    return std::nullopt;
}

// Why the new game can't be held by the code, or nullopt. flags and items: the game's, or
// nullopt if they aren't known.
std::optional<std::string> NewGameRulesProblem(const RoomData::NewGameRules& r, std::optional<uint16_t> flag_count,
    std::optional<uint16_t> item_count, std::size_t rooms)
{
    const int flags = flag_count ? *flag_count : static_cast<int>(CS::FLAG_BYTES_ADDRESSABLE * 8);
    const int items = item_count ? *item_count : 0x100;
    if (r.flags_set.size() != 1 || r.flag_bytes.size() != 1)
    {
        return std::string("The new game sets one flag and one flag byte: the code has that many.");
    }
    if (r.intro_end.cutscenes != INTRO_END_CUTSCENES)
    {
        return std::string("The intro's end is cutscenes 274 and 275 (CSA_0112, CSA_0113): the game's code runs those.");
    }
    for (const uint16_t flag : { r.flags_set.front() })
    {
        if (flag >= flags)
        {
            return StrPrintf("The new game's flag 0x%03X is not one of the game's %d flags.", flag, flags);
        }
    }
    if (r.flag_bytes.begin()->first >= flags / 8)
    {
        return StrPrintf("The new game's flag byte 0x%02X is not one of the game's %d flag bytes.", r.flag_bytes.begin()->first, flags / 8);
    }
    for (const uint16_t room : { r.location.room })
    {
        if (room >= rooms)
        {
            return StrPrintf("The new game's room %d doesn't exist.", room);
        }
    }
    if (r.location.facing != 0)
    {
        return std::string("The new game's facing is NE: no code sets it, and the blank save slot holds 0.");
    }
    return std::nullopt;
}

// Throws unless the build is one whose new game this library knows: one with the intro.
void CheckIntroBuilt(const std::filesystem::path& main_asm, const std::filesystem::path& base)
{
    const auto defines = CS::ReadBuildDefines(main_asm, base);
    if (!defines)
    {
        throw std::runtime_error(main_asm.filename().string() + " doesn't say which build it is (neither " +
            RomLabels::Sprites::BUILD_LIST_FILE + " nor its \";; BUILDOPTS\" header), so whether it has the intro (DISABLE_INTRO) is unknown");
    }
    if (defines->count("DISABLE_INTRO") > 0)
    {
        throw std::runtime_error(main_asm.filename().string() + " is built with DISABLE_INTRO, whose new game this library doesn't read");
    }
}

// YAML

const char* const STATE_FLAGS_KEY = "flags";
const char* const STATE_INVENTORY_ITEMS_KEY = "inventory_items";
const char* const STATE_CHESTS_KEY = "chests";
const char* const STATE_ROOMS_VISITED_KEY = "rooms_visited";
const char* const STATE_ROOM_LOAD_KEY = "room_load";
const char* const STATE_SCRATCH_KEY = "scratch_flags";
const char* const STATE_DUEL_FLAG_KEY = "duel_flag";
const char* const STATE_POCKETS_KEY = "pockets";
const char* const POCKETS_FLAG_KEY = "flag";
const char* const POCKETS_FORM_KEY = "form";
const char* const POCKETS_SPRITE_TYPE_KEY = "sprite_type";
const char* const POCKETS_REVERT_ROOMS_KEY = "revert_rooms";
const char* const POCKETS_REVERT_FORM_KEY = "revert_form";
const char* const POCKETS_REVERT_ANIM_FLAGS_KEY = "revert_anim_flags";
const char* const POCKETS_REVERT_LOCKS_AND_KEY = "revert_locks_and";
const char* const STATE_GOLD_LIMIT_KEY = "gold_limit";
const char* const STATE_SWORD_CHARGE_KEY = "sword_charge_full";
const char* const STATE_LIFE_STOCK_KEY = "life_stock";
const char* const STATE_ITEM_KEY = "item";
const char* const STATE_MAX_HEALTH_GAIN_KEY = "max_health_gain";
const char* const STATE_HEALTH_GAIN_KEY = "health_gain";
const char* const STATE_HUD_ITEM_KEY = "hud_item";
const char* const STATE_DEBUG_MODE_ENABLE_KEY = "debug_mode_enable";
const char* const NEW_LOCATION_KEY = "location";
const char* const NEW_HEALTH_KEY = "health";
const char* const NEW_MAX_HEALTH_KEY = "max_health";
const char* const NEW_FLAGS_SET_KEY = "flags_set";
const char* const NEW_FLAG_BYTES_KEY = "flag_bytes";
const char* const NEW_INTRO_END_KEY = "intro_end";
const char* const NEW_CONTROLS_LOCKED_KEY = "controls_locked";
const char* const NEW_INTRO_CUTSCENES_KEY = "cutscenes";
const char* const LOCATION_ROOM_KEY = "room";
const char* const LOCATION_X_KEY = "x";
const char* const LOCATION_Y_KEY = "y";
const char* const LOCATION_SUB_X_KEY = "sub_x";
const char* const LOCATION_SUB_Y_KEY = "sub_y";
const char* const LOCATION_Z_KEY = "z";
const char* const LOCATION_FLOOR_KEY = "floor";
const char* const LOCATION_FACING_KEY = "facing";
const std::array<const char*, 4> FACING_NAMES = { "NE", "SE", "SW", "NW" };

std::string FlagHex(uint16_t flag)
{
    return StrPrintf("0x%03X", flag);
}

// A byte, or a flag byte (which may be past $FF)
std::string ByteHex(unsigned value)
{
    return StrPrintf("0x%02X", value);
}

std::string WordHex(uint16_t value)
{
    return StrPrintf("0x%X", value);
}

// The flag's name in the flags labels, for a comment
std::string FlagComment(uint16_t flag)
{
    const auto name = Labels::Get(Labels::C_FLAGS, flag);
    return name ? wstr_to_utf8(*name) : std::string();
}

// node, which must be a map with exactly these keys, each once (yaml-cpp keeps a repeated key, and
// node[key] would quietly give its first value)
void RequireStateKeys(const YAML::Node& node, const std::string& where, const std::vector<std::string>& keys)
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

int64_t ReadStateNumber(const YAML::Node& node, const std::string& what, int64_t max)
{
    int64_t value = 0;
    if (!node || !node.IsScalar() || !YAML::convert<int64_t>::decode(node, value) || value < 0 || value > max)
    {
        throw std::runtime_error(what + StrPrintf(" must be a number between 0 and %lld.", static_cast<long long>(max)));
    }
    return value;
}

std::vector<uint16_t> ReadStateFlagList(const YAML::Node& node, const std::string& what)
{
    if (!node || !node.IsSequence())
    {
        throw std::runtime_error(what + " must be a list of flags.");
    }
    std::vector<uint16_t> flags;
    for (std::size_t i = 0; i < node.size(); ++i)
    {
        flags.push_back(static_cast<uint16_t>(ReadStateNumber(node[i], what, 0xFFFF)));
    }
    return flags;
}

} // namespace

std::optional<uint16_t> RoomData::GetFlagCount() const
{
    if (m_game_state_rules)
    {
        return m_game_state_rules->flags;
    }
    return std::nullopt;
}

const std::optional<RoomData::GameStateRules>& RoomData::GetGameStateRules() const
{
    return m_game_state_rules;
}

const std::string& RoomData::GetGameStateRulesError() const
{
    return m_game_state_rules_error;
}

std::optional<std::string> RoomData::CheckGameStateRules(const std::optional<GameStateRules>& rules) const
{
    if (!rules)
    {
        if (m_game_state_rules_orig)
        {
            return std::string("The game state's rules cannot be removed: the code always applies them.");
        }
        return std::nullopt;
    }
    if (!m_game_state_rules_orig)
    {
        return "The game state's code was not recognised (" + m_game_state_rules_error + "), so its rules cannot be set.";
    }
    const auto& o = *m_game_state_rules_orig;
    if (rules->flags != o.flags || rules->inventory_items != o.inventory_items || rules->chests != o.chests ||
        rules->rooms_visited != o.rooms_visited)
    {
        return std::string("The game state's sizes (flags, inventory_items, chests, rooms_visited) are the RAM's layout, "
            "and cannot be changed.");
    }
    if (rules->gold_limit != o.gold_limit)
    {
        return std::string("The gold limit cannot be changed: AddGold saturates on the 16-bit word's carry.");
    }
    if (rules->hud_item != o.hud_item)
    {
        return std::string("The HUD's item cannot be changed: GetItem and the item routines refresh the HUD for their own items.");
    }
    return GameStateRulesProblem(*rules, m_roomlist.size());
}

bool RoomData::SetGameStateRules(const std::optional<GameStateRules>& rules)
{
    if (CheckGameStateRules(rules))
    {
        return false;
    }
    m_game_state_rules = rules;
    return true;
}

std::string RoomData::GetGameStateRulesYaml() const
{
    YAML::Emitter out;
    out << YAML::BeginMap;
    if (m_game_state_rules)
    {
        const auto& r = *m_game_state_rules;
        out << YAML::Key << STATE_FLAGS_KEY << YAML::Value << r.flags;
        out << YAML::Comment("the story flags, bits (g_Flags and g_AdditionalFlags: SaveGameRamPtrs)");
        out << YAML::Key << STATE_INVENTORY_ITEMS_KEY << YAML::Value << r.inventory_items;
        out << YAML::Comment("items, a nibble each holding count + 1 (GetItemInventoryQty)");
        out << YAML::Key << STATE_CHESTS_KEY << YAML::Value << r.chests;
        out << YAML::Comment("the chests opened, bits (g_ChestOpenFlags)");
        out << YAML::Key << STATE_ROOMS_VISITED_KEY << YAML::Value << r.rooms_visited;
        out << YAML::Comment("the rooms visited, bits (g_RoomVisitedFlags)");
        out << YAML::Key << STATE_ROOM_LOAD_KEY << YAML::Value << YAML::BeginMap;
        out << YAML::Key << STATE_SCRATCH_KEY << YAML::Value << ByteHex(r.scratch_flag_byte);
        out << YAML::Comment("LoadRoom_0 clears this flag byte");
        out << YAML::Key << STATE_DUEL_FLAG_KEY << YAML::Value << FlagHex(r.duel_flag);
        out << YAML::Comment("CheckTempHealthRestore: if set, cleared and the health restored" +
            (FlagComment(r.duel_flag).empty() ? std::string() : " (" + FlagComment(r.duel_flag) + ")"));
        const auto& p = r.pockets;
        const auto room_name = [this](uint16_t room)
        {
            return room < m_roomlist.size() ? m_roomlist[room]->name : std::to_string(room);
        };
        out << YAML::Key << STATE_POCKETS_KEY << YAML::Value << YAML::BeginMap;
        out << YAML::Key << POCKETS_FLAG_KEY << YAML::Value << FlagHex(p.flag);
        out << YAML::Comment("CheckPocketsTransform (InitPlayerForRoom's first call) acts only while this is set" +
            (FlagComment(p.flag).empty() ? std::string() : " (" + FlagComment(p.flag) + ")"));
        out << YAML::Key << POCKETS_FORM_KEY << YAML::Value << StrPrintf("0x%04X", p.form);
        out << YAML::Comment("the player's AnimCtrl:SpriteGraphic word written in any other room");
        out << YAML::Key << POCKETS_SPRITE_TYPE_KEY << YAML::Value << ByteHex(p.sprite_type);
        out << YAML::Comment("its SpriteType written (InitPlayerForRoom's reset clears it straight after)");
        out << YAML::Key << POCKETS_REVERT_ROOMS_KEY << YAML::Value << YAML::Flow << YAML::BeginSeq;
        for (const uint16_t room : p.revert_rooms)
        {
            out << room_name(room);
        }
        out << YAML::EndSeq;
        out << YAML::Comment("RoomsPocketsXformReversed: in these instead");
        out << YAML::Key << POCKETS_REVERT_FORM_KEY << YAML::Value << StrPrintf("0x%04X", p.revert_form);
        out << YAML::Comment("the AnimCtrl:SpriteGraphic word");
        out << YAML::Key << POCKETS_REVERT_ANIM_FLAGS_KEY << YAML::Value << ByteHex(p.revert_anim_flags);
        out << YAML::Comment("AnimFlags");
        out << YAML::Key << POCKETS_REVERT_LOCKS_AND_KEY << YAML::Value << ByteHex(p.revert_locks_and);
        out << YAML::Comment("g_LockPlayerActions &= this; then the flag cleared and LoadPlayerPalette");
        out << YAML::EndMap;
        out << YAML::EndMap;
        out << YAML::Key << STATE_GOLD_LIMIT_KEY << YAML::Value << WordHex(r.gold_limit);
        out << YAML::Comment("AddGold saturates here");
        out << YAML::Key << STATE_SWORD_CHARGE_KEY << YAML::Value << WordHex(r.sword_charge_full);
        out << YAML::Comment("IncrementSwordCharge fills the charge to this");
        out << YAML::Key << STATE_LIFE_STOCK_KEY << YAML::Value << YAML::BeginMap;
        out << YAML::Key << STATE_ITEM_KEY << YAML::Value << static_cast<int>(r.life_stock_item);
        out << YAML::Comment("GetItem: this item is a Life Stock, not stored");
        out << YAML::Key << STATE_MAX_HEALTH_GAIN_KEY << YAML::Value << WordHex(r.life_stock_max_health_gain);
        out << YAML::Comment("added to the maximum health");
        out << YAML::Key << STATE_HEALTH_GAIN_KEY << YAML::Value << WordHex(r.life_stock_health_gain);
        out << YAML::Comment("added to the health");
        out << YAML::EndMap;
        out << YAML::Key << STATE_HUD_ITEM_KEY << YAML::Value << static_cast<int>(r.hud_item);
        out << YAML::Comment("UpdateEkeEkeHUD: the HUD shows this item's count");
        out << YAML::Key << STATE_DEBUG_MODE_ENABLE_KEY << YAML::Value << WordHex(r.debug_mode_enable);
        out << YAML::Comment("DebugModeEnable, the ROM header's word: the debug paths test it (e.g. the Life Stock alarm "
            "unless negative, the debug menu while clear)");
    }
    out << YAML::EndMap;
    return std::string(out.c_str()) + "\n";
}

bool RoomData::ApplyGameStateRulesYaml(const std::string& yaml, std::string* error)
{
    const auto fail = [&](const std::string& reason)
    {
        if (error)
        {
            *error = reason;
        }
        Debug("Game state rules not applied: " + reason);
        return false;
    };
    std::optional<GameStateRules> rules;
    try
    {
        const YAML::Node root = YAML::Load(yaml);
        if (!root.IsNull() && !root.IsMap())
        {
            return fail("The game state's rules must be a map.");
        }
        if (root.size() > 0)
        {
            RequireStateKeys(root, "The game state's rules", { STATE_FLAGS_KEY, STATE_INVENTORY_ITEMS_KEY, STATE_CHESTS_KEY,
                STATE_ROOMS_VISITED_KEY, STATE_ROOM_LOAD_KEY, STATE_GOLD_LIMIT_KEY, STATE_SWORD_CHARGE_KEY, STATE_LIFE_STOCK_KEY,
                STATE_HUD_ITEM_KEY, STATE_DEBUG_MODE_ENABLE_KEY });
            const auto& load = root[STATE_ROOM_LOAD_KEY];
            RequireStateKeys(load, STATE_ROOM_LOAD_KEY, { STATE_SCRATCH_KEY, STATE_DUEL_FLAG_KEY, STATE_POCKETS_KEY });
            const auto& pockets = load[STATE_POCKETS_KEY];
            const std::string pockets_where = std::string(STATE_ROOM_LOAD_KEY) + "." + STATE_POCKETS_KEY;
            RequireStateKeys(pockets, pockets_where, { POCKETS_FLAG_KEY, POCKETS_FORM_KEY, POCKETS_SPRITE_TYPE_KEY,
                POCKETS_REVERT_ROOMS_KEY, POCKETS_REVERT_FORM_KEY, POCKETS_REVERT_ANIM_FLAGS_KEY, POCKETS_REVERT_LOCKS_AND_KEY });
            const auto& life = root[STATE_LIFE_STOCK_KEY];
            RequireStateKeys(life, STATE_LIFE_STOCK_KEY, { STATE_ITEM_KEY, STATE_MAX_HEALTH_GAIN_KEY, STATE_HEALTH_GAIN_KEY });
            GameStateRules r;
            r.flags = static_cast<uint16_t>(ReadStateNumber(root[STATE_FLAGS_KEY], STATE_FLAGS_KEY, 0xFFFF));
            r.inventory_items = static_cast<uint16_t>(ReadStateNumber(root[STATE_INVENTORY_ITEMS_KEY], STATE_INVENTORY_ITEMS_KEY, 0xFFFF));
            r.chests = static_cast<uint16_t>(ReadStateNumber(root[STATE_CHESTS_KEY], STATE_CHESTS_KEY, 0xFFFF));
            r.rooms_visited = static_cast<uint16_t>(ReadStateNumber(root[STATE_ROOMS_VISITED_KEY], STATE_ROOMS_VISITED_KEY, 0xFFFF));
            r.scratch_flag_byte = static_cast<uint16_t>(ReadStateNumber(load[STATE_SCRATCH_KEY], STATE_SCRATCH_KEY, 0xFFFF));
            r.duel_flag = static_cast<uint16_t>(ReadStateNumber(load[STATE_DUEL_FLAG_KEY], STATE_DUEL_FLAG_KEY, 0xFFFF));
            const auto in = [&](const char* key) { return pockets_where + "." + key; };
            r.pockets.flag = static_cast<uint16_t>(ReadStateNumber(pockets[POCKETS_FLAG_KEY], in(POCKETS_FLAG_KEY), 0xFFFF));
            r.pockets.form = static_cast<uint16_t>(ReadStateNumber(pockets[POCKETS_FORM_KEY], in(POCKETS_FORM_KEY), 0xFFFF));
            r.pockets.sprite_type = static_cast<uint8_t>(ReadStateNumber(pockets[POCKETS_SPRITE_TYPE_KEY], in(POCKETS_SPRITE_TYPE_KEY), 0xFF));
            const auto& rooms = pockets[POCKETS_REVERT_ROOMS_KEY];
            if (!rooms.IsSequence() || rooms.size() != r.pockets.revert_rooms.size())
            {
                throw std::runtime_error(in(POCKETS_REVERT_ROOMS_KEY) + StrPrintf(" must list %d rooms: CheckPocketsTransform's "
                    "table and its moveq hold that many.", static_cast<int>(r.pockets.revert_rooms.size())));
            }
            for (std::size_t i = 0; i < r.pockets.revert_rooms.size(); ++i)
            {
                const auto room = rooms[i].IsScalar() ? GetRoom(rooms[i].as<std::string>()) : nullptr;
                if (!room)
                {
                    throw std::runtime_error(in(POCKETS_REVERT_ROOMS_KEY) + " must list rooms.");
                }
                r.pockets.revert_rooms[i] = room->index;
            }
            r.pockets.revert_form = static_cast<uint16_t>(ReadStateNumber(pockets[POCKETS_REVERT_FORM_KEY], in(POCKETS_REVERT_FORM_KEY), 0xFFFF));
            r.pockets.revert_anim_flags = static_cast<uint8_t>(ReadStateNumber(pockets[POCKETS_REVERT_ANIM_FLAGS_KEY],
                in(POCKETS_REVERT_ANIM_FLAGS_KEY), 0xFF));
            r.pockets.revert_locks_and = static_cast<uint8_t>(ReadStateNumber(pockets[POCKETS_REVERT_LOCKS_AND_KEY],
                in(POCKETS_REVERT_LOCKS_AND_KEY), 0xFF));
            r.gold_limit = static_cast<uint16_t>(ReadStateNumber(root[STATE_GOLD_LIMIT_KEY], STATE_GOLD_LIMIT_KEY, 0xFFFF));
            r.sword_charge_full = static_cast<uint16_t>(ReadStateNumber(root[STATE_SWORD_CHARGE_KEY], STATE_SWORD_CHARGE_KEY, 0xFFFF));
            r.life_stock_item = static_cast<uint8_t>(ReadStateNumber(life[STATE_ITEM_KEY], "life_stock.item", 0xFF));
            r.life_stock_max_health_gain = static_cast<uint16_t>(ReadStateNumber(life[STATE_MAX_HEALTH_GAIN_KEY],
                "life_stock.max_health_gain", 0xFFFF));
            r.life_stock_health_gain = static_cast<uint16_t>(ReadStateNumber(life[STATE_HEALTH_GAIN_KEY], "life_stock.health_gain", 0xFFFF));
            r.hud_item = static_cast<uint8_t>(ReadStateNumber(root[STATE_HUD_ITEM_KEY], STATE_HUD_ITEM_KEY, 0xFF));
            r.debug_mode_enable = static_cast<uint16_t>(ReadStateNumber(root[STATE_DEBUG_MODE_ENABLE_KEY],
                STATE_DEBUG_MODE_ENABLE_KEY, 0xFFFF));
            rules = r;
        }
    }
    catch (const std::exception& e)
    {
        return fail(e.what());
    }
    if (const auto reason = CheckGameStateRules(rules))
    {
        return fail(*reason);
    }
    m_game_state_rules = rules;
    return true;
}

const std::optional<RoomData::NewGameRules>& RoomData::GetNewGameRules() const
{
    return m_new_game_rules;
}

const std::string& RoomData::GetNewGameRulesError() const
{
    return m_new_game_rules_error;
}

std::optional<std::string> RoomData::CheckNewGameRules(const std::optional<NewGameRules>& rules) const
{
    if (!rules)
    {
        if (m_new_game_rules_orig)
        {
            return std::string("The new game's rules cannot be removed: the code always applies them.");
        }
        return std::nullopt;
    }
    if (!m_new_game_rules_orig)
    {
        return "The new game's code was not recognised (" + m_new_game_rules_error + "), so its rules cannot be set.";
    }
    return NewGameRulesProblem(*rules, GetFlagCount(),
        m_game_state_rules ? std::optional<uint16_t>(m_game_state_rules->inventory_items) : std::nullopt, m_roomlist.size());
}

bool RoomData::SetNewGameRules(const std::optional<NewGameRules>& rules)
{
    if (CheckNewGameRules(rules))
    {
        return false;
    }
    m_new_game_rules = rules;
    return true;
}

std::string RoomData::GetNewGameRulesYaml() const
{
    YAML::Emitter out;
    const auto room_name = [this](uint16_t room)
    {
        return room < m_roomlist.size() ? m_roomlist[room]->name : std::to_string(room);
    };
    // The keys each location's code sets (the new game's sub-position InitLoadGameState's), and the
    // new game's floor height and facing (the blank slot's NE)
    const auto location = [&](const NewGameRules::Location& l, bool clear_game_data)
    {
        out << YAML::Flow << YAML::BeginMap;
        out << YAML::Key << LOCATION_ROOM_KEY << YAML::Value << room_name(l.room);
        out << YAML::Key << LOCATION_X_KEY << YAML::Value << ByteHex(l.x);
        out << YAML::Key << LOCATION_Y_KEY << YAML::Value << ByteHex(l.y);
        out << YAML::Key << LOCATION_SUB_X_KEY << YAML::Value << ByteHex(l.sub_x);
        out << YAML::Key << LOCATION_SUB_Y_KEY << YAML::Value << ByteHex(l.sub_y);
        out << YAML::Key << LOCATION_Z_KEY << YAML::Value << WordHex(l.z);
        if (clear_game_data)
        {
            out << YAML::Key << LOCATION_FLOOR_KEY << YAML::Value << ByteHex(l.floor);
        }
        out << YAML::Key << LOCATION_FACING_KEY << YAML::Value << FACING_NAMES.at(l.facing & 3);
        out << YAML::EndMap;
    };
    const auto flag_list = [&](const std::vector<uint16_t>& flags)
    {
        out << YAML::Flow << YAML::BeginSeq;
        std::string names;
        for (const uint16_t flag : flags)
        {
            out << FlagHex(flag);
            const auto name = FlagComment(flag);
            names += (names.empty() ? "" : ", ") + (name.empty() ? FlagHex(flag) : name);
        }
        out << YAML::EndSeq;
        return names;
    };
    out << YAML::BeginMap;
    if (m_new_game_rules)
    {
        const auto& r = *m_new_game_rules;
        out << YAML::Key << NEW_LOCATION_KEY << YAML::Value;
        location(r.location, true);
        out << YAML::Comment("ClearGameData: where the new game starts (the intro); the sub-position InitLoadGameState's, "
            "the facing the blank save slot's");
        out << YAML::Key << NEW_HEALTH_KEY << YAML::Value << WordHex(r.health);
        out << YAML::Comment("ClearGameData: the health ($100 a heart)");
        out << YAML::Key << NEW_MAX_HEALTH_KEY << YAML::Value << WordHex(r.max_health);
        out << YAML::Key << NEW_CONTROLS_LOCKED_KEY << YAML::Value << r.controls_locked;
        out << YAML::Comment("ClearGameData: the controller playback starts locked (move.w #$00FE,(g_ControllerPlayback).l), "
            "until the intro's cutscenes release it");
        out << YAML::Key << NEW_FLAGS_SET_KEY << YAML::Value;
        out << YAML::Comment("LoadGame sets these flags (" + flag_list(r.flags_set) + ")");
        out << YAML::Key << NEW_FLAG_BYTES_KEY << YAML::Value << YAML::Flow << YAML::BeginMap;
        for (const auto& [byte, value] : r.flag_bytes)
        {
            out << YAML::Key << ByteHex(byte) << YAML::Value << ByteHex(value);
        }
        out << YAML::EndMap;
        out << YAML::Comment("LoadGame sets these flag bytes");
        out << YAML::Key << NEW_INTRO_END_KEY << YAML::Value << YAML::Flow << YAML::BeginMap;
        out << YAML::Key << NEW_INTRO_CUTSCENES_KEY << YAML::Value << YAML::Flow << YAML::BeginSeq;
        for (const uint16_t cutscene : r.intro_end.cutscenes)
        {
            out << StrPrintf("Cutscene%03d", cutscene);
        }
        out << YAML::EndSeq << YAML::EndMap;
        out << YAML::Comment("the intro's end: what these cutscenes take, set and clear (cutscenes/)");
    }
    out << YAML::EndMap;
    return std::string(out.c_str()) + "\n";
}

bool RoomData::ApplyNewGameRulesYaml(const std::string& yaml, std::string* error)
{
    const auto fail = [&](const std::string& reason)
    {
        if (error)
        {
            *error = reason;
        }
        Debug("New game rules not applied: " + reason);
        return false;
    };
    const auto room = [this](const YAML::Node& node, const std::string& where)
    {
        const auto r = node && node.IsScalar() ? GetRoom(node.as<std::string>()) : nullptr;
        if (!r)
        {
            throw std::runtime_error(where + " must name a room.");
        }
        return r->index;
    };
    const auto location = [&](const YAML::Node& node, const std::string& where, bool clear_game_data)
    {
        if (clear_game_data)
        {
            RequireStateKeys(node, where, { LOCATION_ROOM_KEY, LOCATION_X_KEY, LOCATION_Y_KEY, LOCATION_SUB_X_KEY, LOCATION_SUB_Y_KEY,
                LOCATION_Z_KEY, LOCATION_FLOOR_KEY, LOCATION_FACING_KEY });
        }
        else
        {
            RequireStateKeys(node, where, { LOCATION_ROOM_KEY, LOCATION_X_KEY, LOCATION_Y_KEY, LOCATION_SUB_X_KEY, LOCATION_SUB_Y_KEY,
                LOCATION_Z_KEY, LOCATION_FACING_KEY });
        }
        NewGameRules::Location l;
        l.room = room(node[LOCATION_ROOM_KEY], where + ".room");
        l.x = static_cast<uint8_t>(ReadStateNumber(node[LOCATION_X_KEY], where + ".x", 0xFF));
        l.y = static_cast<uint8_t>(ReadStateNumber(node[LOCATION_Y_KEY], where + ".y", 0xFF));
        l.sub_x = static_cast<uint8_t>(ReadStateNumber(node[LOCATION_SUB_X_KEY], where + ".sub_x", 0xFF));
        l.sub_y = static_cast<uint8_t>(ReadStateNumber(node[LOCATION_SUB_Y_KEY], where + ".sub_y", 0xFF));
        l.z = static_cast<uint16_t>(ReadStateNumber(node[LOCATION_Z_KEY], where + ".z", 0xFFFF));
        if (clear_game_data)
        {
            l.floor = static_cast<uint8_t>(ReadStateNumber(node[LOCATION_FLOOR_KEY], where + ".floor", 0xFF));
        }
        const auto& facing = node[LOCATION_FACING_KEY];
        const std::string name = facing.IsScalar() ? facing.as<std::string>() : std::string();
        const auto it = std::find(FACING_NAMES.cbegin(), FACING_NAMES.cend(), name);
        if (it == FACING_NAMES.cend())
        {
            throw std::runtime_error(where + ".facing must be NE, SE, SW or NW.");
        }
        l.facing = static_cast<uint8_t>(it - FACING_NAMES.cbegin());
        return l;
    };
    std::optional<NewGameRules> rules;
    try
    {
        const YAML::Node root = YAML::Load(yaml);
        if (!root.IsNull() && !root.IsMap())
        {
            return fail("The new game's rules must be a map.");
        }
        if (root.size() > 0)
        {
            RequireStateKeys(root, "The new game's rules", { NEW_LOCATION_KEY, NEW_HEALTH_KEY, NEW_MAX_HEALTH_KEY, NEW_CONTROLS_LOCKED_KEY,
                NEW_FLAGS_SET_KEY, NEW_FLAG_BYTES_KEY, NEW_INTRO_END_KEY });
            NewGameRules r;
            r.location = location(root[NEW_LOCATION_KEY], NEW_LOCATION_KEY, true);
            r.health = static_cast<uint16_t>(ReadStateNumber(root[NEW_HEALTH_KEY], NEW_HEALTH_KEY, 0xFFFF));
            r.max_health = static_cast<uint16_t>(ReadStateNumber(root[NEW_MAX_HEALTH_KEY], NEW_MAX_HEALTH_KEY, 0xFFFF));
            const auto& locked = root[NEW_CONTROLS_LOCKED_KEY];
            const std::string locked_text = locked.IsScalar() ? locked.as<std::string>() : std::string();
            if (locked_text != "true" && locked_text != "false")
            {
                return fail(std::string(NEW_CONTROLS_LOCKED_KEY) + " must be true or false.");
            }
            r.controls_locked = locked_text == "true";
            r.flags_set = ReadStateFlagList(root[NEW_FLAGS_SET_KEY], NEW_FLAGS_SET_KEY);
            const auto& bytes = root[NEW_FLAG_BYTES_KEY];
            if (!bytes.IsMap())
            {
                return fail(std::string(NEW_FLAG_BYTES_KEY) + " must be a map of flag byte to value.");
            }
            for (const auto& entry : bytes)
            {
                const auto byte = static_cast<uint16_t>(ReadStateNumber(entry.first, NEW_FLAG_BYTES_KEY, 0xFFFF));
                if (!r.flag_bytes.emplace(byte, static_cast<uint8_t>(ReadStateNumber(entry.second, NEW_FLAG_BYTES_KEY, 0xFF))).second)
                {
                    return fail(std::string(NEW_FLAG_BYTES_KEY) + " gives a flag byte twice.");
                }
            }
            const auto& end = root[NEW_INTRO_END_KEY];
            RequireStateKeys(end, NEW_INTRO_END_KEY, { NEW_INTRO_CUTSCENES_KEY });
            const auto& list = end[NEW_INTRO_CUTSCENES_KEY];
            if (!list.IsSequence())
            {
                return fail("intro_end.cutscenes must be a list of cutscenes (Cutscene274).");
            }
            for (const auto& item : list)
            {
                const std::string name = item.IsScalar() ? item.Scalar() : std::string();
                int index = -1;
                if (name.size() == 11 && name.compare(0, 8, "Cutscene") == 0 && std::isdigit(static_cast<unsigned char>(name[8])) &&
                    std::isdigit(static_cast<unsigned char>(name[9])) && std::isdigit(static_cast<unsigned char>(name[10])))
                {
                    index = std::stoi(name.substr(8));
                }
                if (index < 0)
                {
                    return fail("intro_end.cutscenes: " + name + " is not a cutscene (Cutscene274).");
                }
                r.intro_end.cutscenes.push_back(static_cast<uint16_t>(index));
            }
            rules = r;
        }
    }
    catch (const std::exception& e)
    {
        return fail(e.what());
    }
    if (const auto reason = CheckNewGameRules(rules))
    {
        return fail(*reason);
    }
    m_new_game_rules = rules;
    return true;
}

bool RoomData::RomLoadGameState(const Rom& rom)
{
    // Code that differs from the stock routines (a modified ROM) simply has no rules: nothing here
    // fails the load.
    m_game_state_rules.reset();
    m_game_state_rules_error.clear();
    m_new_game_rules.reset();
    m_new_game_rules_error.clear();
    ShapeValues values;
    try
    {
        for (const auto* shape : StateRulesShapes())
        {
            values[shape] = CS::ReadRom(rom, *shape);
        }
        CheckRomPocketsCall(rom);
        auto rules = MakeGameStateRules(ReadRomSaveBlocks(rom), values);
        rules.debug_mode_enable = rom.read<uint16_t>(RomDebugModeEnableAddress(rom));
        if (const auto problem = GameStateRulesProblem(rules, m_roomlist.size()))
        {
            throw std::runtime_error(*problem);
        }
        m_game_state_rules = rules;
    }
    catch (const std::exception& e)
    {
        m_game_state_rules_error = e.what();
    }
    try
    {
        for (const auto* shape : NewGameShapes())
        {
            values[shape] = CS::ReadRom(rom, *shape);
        }
        auto rules = MakeNewGameRules(values);
        if (const auto problem = NewGameRulesProblem(rules, GetFlagCount(),
            m_game_state_rules ? std::optional<uint16_t>(m_game_state_rules->inventory_items) : std::nullopt, m_roomlist.size()))
        {
            throw std::runtime_error(*problem);
        }
        m_new_game_rules = rules;
    }
    catch (const std::exception& e)
    {
        m_new_game_rules_error = e.what();
    }
    m_game_state_rules_orig = m_game_state_rules;
    m_new_game_rules_orig = m_new_game_rules;
    return true;
}

bool RoomData::RomPrepareInjectGameState(const Rom& rom)
{
    if ((!m_game_state_rules_orig || !m_game_state_rules) && m_game_state_rules)
    {
        return false;
    }
    if ((!m_new_game_rules_orig || !m_new_game_rules) && m_new_game_rules)
    {
        return false;
    }
    // Only into the code the rules were read from: each shape is read again, and written with the
    // rules' values in place of its own.
    try
    {
        ShapeValues values;
        std::set<const CS::Shape*> written;
        if (m_game_state_rules)
        {
            for (const auto* shape : StateRulesShapes())
            {
                values[shape] = CS::ReadRom(rom, *shape);
                written.insert(shape);
            }
            ReadRomSaveBlocks(rom);
            CheckRomPocketsCall(rom);
            PutGameStateRules(*m_game_state_rules, values);
            // The header's word, big-endian
            RomDebugModeEnableAddress(rom);
            const uint16_t debug = m_game_state_rules->debug_mode_enable;
            m_pending_writes.push_back({ RomLabels::Rooms::STATE_DEBUG_MODE_ENABLE, std::make_shared<ByteVector>(ByteVector{
                static_cast<uint8_t>(debug >> 8), static_cast<uint8_t>(debug & 0xFF) }) });
        }
        if (m_new_game_rules)
        {
            for (const auto* shape : NewGameShapes())
            {
                values[shape] = CS::ReadRom(rom, *shape);
                written.insert(shape);
            }
            PutNewGameRules(*m_new_game_rules, values);
        }
        for (const auto* shape : written)
        {
            m_pending_writes.push_back({ shape->address, CS::EncodeRom(rom, *shape, values.at(shape)) });
        }
    }
    catch (const std::exception&)
    {
        return false;
    }
    return true;
}

bool RoomData::AsmLoadGameState()
{
    namespace L = RomLabels::Rooms;
    // A project whose code differs from the stock routines simply has no rules: nothing here fails
    // the load.
    m_game_state_rules.reset();
    m_game_state_rules_error.clear();
    m_new_game_rules.reset();
    m_new_game_rules_error.clear();
    std::map<std::string, std::vector<std::string>> files;
    const auto lines = [&](const std::string& file) -> const std::vector<std::string>&
    {
        auto it = files.find(file);
        if (it == files.end())
        {
            it = files.emplace(file, AsmSource::ReadLines(GetBasePath() / file)).first;
        }
        return it->second;
    };
    CS::Defines defines;
    ShapeValues values;
    try
    {
        defines = AsmFile::LoadDefines(GetAsmFilename(), GetBasePath(), RomLabels::DEFINES_SECTION);
        CheckIntroBuilt(GetAsmFilename(), GetBasePath());
        for (const auto* shape : StateRulesShapes())
        {
            values[shape] = CS::ReadAsm(lines(shape->file), *shape, defines);
        }
        CheckAsmPocketsCall(lines(L::ROOM_MUSIC_CODE_FILE));
        auto rules = MakeGameStateRules(ReadAsmSaveBlocks(lines(L::STATE_SAVE_CODE_FILE), defines), values);
        rules.debug_mode_enable = ReadAsmDebugModeEnable(GetAsmFilename(), GetBasePath(), defines).value;
        if (const auto problem = GameStateRulesProblem(rules, m_roomlist.size()))
        {
            throw std::runtime_error(*problem);
        }
        m_game_state_rules = rules;
    }
    catch (const std::exception& e)
    {
        m_game_state_rules_error = e.what();
    }
    try
    {
        if (defines.empty())
        {
            defines = AsmFile::LoadDefines(GetAsmFilename(), GetBasePath(), RomLabels::DEFINES_SECTION);
        }
        CheckIntroBuilt(GetAsmFilename(), GetBasePath());
        for (const auto* shape : NewGameShapes())
        {
            values[shape] = CS::ReadAsm(lines(shape->file), *shape, defines);
        }
        auto rules = MakeNewGameRules(values);
        if (const auto problem = NewGameRulesProblem(rules, GetFlagCount(),
            m_game_state_rules ? std::optional<uint16_t>(m_game_state_rules->inventory_items) : std::nullopt, m_roomlist.size()))
        {
            throw std::runtime_error(*problem);
        }
        m_new_game_rules = rules;
    }
    catch (const std::exception& e)
    {
        m_new_game_rules_error = e.what();
    }
    m_game_state_rules_orig = m_game_state_rules;
    m_new_game_rules_orig = m_new_game_rules;
    return true;
}

bool RoomData::AsmSaveGameState(const std::filesystem::path& dir)
{
    const bool state = m_game_state_rules_orig && m_game_state_rules;
    const bool new_game = m_new_game_rules_orig && m_new_game_rules;
    if ((!state && m_game_state_rules) || (!new_game && m_new_game_rules))
    {
        return false;
    }
    if (!state && !new_game)
    {
        return true;
    }
    // Rewrites only the operands whose value changes, so unchanged code is left exactly as it was.
    // A rewritten line loses its comment, which may describe the old value. A value is written as
    // the disassembly's constant naming it, if there is one.
    try
    {
        const auto defines = AsmFile::LoadDefines(GetAsmFilename(), GetBasePath(), RomLabels::DEFINES_SECTION);
        const bool unchanged = m_game_state_rules == m_game_state_rules_orig && m_new_game_rules == m_new_game_rules_orig;
        std::map<std::string, std::vector<const CS::Shape*>> by_file;
        std::set<const CS::Shape*> shapes;
        if (state)
        {
            shapes.insert(StateRulesShapes().cbegin(), StateRulesShapes().cend());
        }
        if (new_game)
        {
            shapes.insert(NewGameShapes().cbegin(), NewGameShapes().cend());
        }
        for (const auto* shape : shapes)
        {
            by_file[shape->file].push_back(shape);
        }
        bool ok = true;
        for (const auto& [file, file_shapes] : by_file)
        {
            ok = CS::PatchAsmFile(dir, GetBasePath(), file, unchanged, [&](std::vector<std::string>& lines)
            {
                ShapeValues values;
                for (const auto* shape : file_shapes)
                {
                    values[shape] = CS::ReadAsm(lines, *shape, defines);
                }
                if (state)
                {
                    PutGameStateRules(*m_game_state_rules, values);
                }
                if (new_game)
                {
                    PutNewGameRules(*m_new_game_rules, values);
                }
                bool changed = false;
                for (const auto* shape : file_shapes)
                {
                    // Only the shapes in this file: the rules put values in the others too
                    changed = CS::WriteAsm(lines, *shape, values.at(shape), defines) || changed;
                }
                return changed;
            }) && ok;
        }
        if (state)
        {
            // The header's DebugModeEnable, where the release's entry point's includes define it:
            // its dc.w's operand, in hex as the disassembly writes it
            const auto header = ReadAsmDebugModeEnable(GetAsmFilename(), GetBasePath(), defines);
            const uint16_t value = m_game_state_rules->debug_mode_enable;
            ok = CS::PatchAsmFile(dir, GetBasePath(), header.file, unchanged, [&](std::vector<std::string>& lines)
            {
                const auto found = FindAsmDebugModeEnable(lines, defines, header.file);
                if (!found)
                {
                    throw std::runtime_error(header.file + " no longer defines " + RomLabels::Rooms::STATE_DEBUG_MODE_ENABLE);
                }
                if (found->second == value)
                {
                    return false;
                }
                AsmSource::ReplaceOperand(lines, found->first, StrPrintf("$%04X", value));
                return true;
            }) && ok;
        }
        return ok;
    }
    catch (const std::exception&)
    {
    }
    return false;
}

namespace {

// CheckTreeWarpFlags from its entry to move.b #$08,d0 (mapflagchanges.asm), as every release has it
const CodeShape::Shape& TreeWarpSwapShape()
{
    namespace L = RomLabels::Rooms;
    static const CodeShape::Shape shape{ "CheckTreeWarpFlags", L::TILE_SWAP_CODE_FILE, L::TREE_WARP_SWAP_CODE, {
        { "41fa ????",          "lea",      { "TreeWarpGfxSwapFlags(pc)", "a0" } },
        { "0839 {gate:f}",      "testflag", { "{gate}" } },
        { "673a",               "beq.s",    { "_twDone" } },
        { "3010",               "move.w",   { "(a0)", "d0" } },
        { "6b36",               "bmi.s",    { "_twDone" } },
        { "b079 00ff 1204",     "cmp.w",    { "(g_CurrentRoom).l", "d0" } },
        { "662a",               "bne.s",    { "_twNext" } },
        { "1028 0002",          "move.b",   { "2(a0)", "d0" } },
        { "4880",               "ext.w",    { "d0" } },
        { "1228 0003",          "move.b",   { "3(a0)", "d1" } },
        { "0201 0007",          "andi.b",   { "#$07", "d1" } },
        { "0331 0000",          "btst",     { "d1", "(a1,d0.w)" } },
        { "6716",               "beq.s",    { "_twNext" } },
        { "5201",               "addq.b",   { "#1", "d1" } },
        { "0331 0000",          "btst",     { "d1", "(a1,d0.w)" } },
        { "670e",               "beq.s",    { "_twNext" } },
        { "103c {swap:b}",      "move.b",   { "#{swap}", "d0" } },
    }, { { "gate", "FLAG_" } } };
    return shape;
}

// The rules from the shape's operands. LoadTileSwap (subi.b #$08,d0, then cmp.b $E(a0),d0)
// finds the entry whose byte $E is the swap id - 8: a trigger << 3, so a swap id that isn't a
// multiple of 8 finds none (the game hangs).
RoomData::TileSwapRules MakeTileSwapRules(const CodeShape::Values& values, std::optional<uint16_t> flag_count)
{
    RoomData::TileSwapRules rules;
    rules.tree_warp_gate_flag = static_cast<uint16_t>(values.at("gate"));
    const int64_t swap = values.at("swap");
    if ((swap & 7) != 0)
    {
        throw std::runtime_error(StrPrintf("CheckTreeWarpFlags' swap id $%02X isn't a multiple of 8: no tile swap has it",
            static_cast<int>(swap)));
    }
    rules.tree_warp_trigger = static_cast<uint8_t>(((swap - 8) >> 3) & 0x1F);
    if (flag_count && rules.tree_warp_gate_flag >= *flag_count)
    {
        throw std::runtime_error(StrPrintf("CheckTreeWarpFlags' gate flag 0x%03X is not one of the game's %d flags",
            rules.tree_warp_gate_flag, *flag_count));
    }
    return rules;
}

// DoTileSwap's start (spriterender.asm): move.b (g_PendingBlockCopies).l,(g_SavedBlockCopies).l,
// then with FIX_TS_GLITCH clr.b (g_PendingBlockCopies).l, then movem.w d0,-(sp)
constexpr std::array<uint16_t, 5> DTS_SAVE_PENDING = { 0x13F9, 0x00FF, 0x1128, 0x00FF, 0x115A };
constexpr std::array<uint16_t, 3> DTS_CLEAR_PENDING = { 0x4239, 0x00FF, 0x1128 };
constexpr std::array<uint16_t, 2> DTS_PUSH_D0 = { 0x48A7, 0x8000 };

// Whether the ROM's DoTileSwap clears g_PendingBlockCopies (the FIX_TS_GLITCH build). Throws
// unless its start is one of the two builds' code.
bool RomClearsPendingBlockCopies(const Rom& rom)
{
    namespace L = RomLabels::Rooms;
    const uint32_t at = rom.get_address(L::DO_TILE_SWAP_CODE);
    const auto words_at = [&](uint32_t address, const auto& words)
    {
        for (std::size_t i = 0; i < words.size(); ++i)
        {
            if (rom.read<uint16_t>(static_cast<uint32_t>(address + 2 * i)) != words[i])
            {
                return false;
            }
        }
        return true;
    };
    const uint32_t next = static_cast<uint32_t>(at + 2 * DTS_SAVE_PENDING.size());
    if (words_at(at, DTS_SAVE_PENDING))
    {
        if (words_at(next, DTS_PUSH_D0))
        {
            return false;
        }
        if (words_at(next, DTS_CLEAR_PENDING) && words_at(static_cast<uint32_t>(next + 2 * DTS_CLEAR_PENDING.size()), DTS_PUSH_D0))
        {
            return true;
        }
    }
    throw std::runtime_error(StrPrintf("%s (%s) at $%06X isn't the code this library knows (the block copy queue's save, and "
        "its clear under %s)", L::DO_TILE_SWAP_ROUTINE.c_str(), L::DO_TILE_SWAP_CODE_FILE.c_str(), at, L::TS_GLITCH_FIX.c_str()));
}

// The value of build option name (an /e NAME=value define) for the disassembly's entry point
// asm_file: its build in base's build list (BUILD_LIST_FILE's Builds, the one whose Source is
// asm_file's name), else asm_file's header line ";; BUILDOPTS = ... /e NAME=value;...". Throws,
// saying what was tried, if neither gives it.
int64_t AsmBuildOption(const std::filesystem::path& asm_file, const std::filesystem::path& base, const std::string& name)
{
    const std::string source = asm_file.filename().string();
    std::string tried;
    const auto list = base / RomLabels::Sprites::BUILD_LIST_FILE;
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
                    if (entry["Defines"] && entry["Defines"].IsMap() && entry["Defines"][name])
                    {
                        const int64_t value = AsmFile::ParseValue(entry["Defines"][name].as<std::string>(), {});
                        if (value >= 0)
                        {
                            return value;
                        }
                    }
                    tried = RomLabels::Sprites::BUILD_LIST_FILE + "'s " + build.first.as<std::string>() + " build doesn't define " + name;
                    break;
                }
            }
            if (!listed)
            {
                tried = RomLabels::Sprites::BUILD_LIST_FILE + " has no build whose Source is " + source;
            }
        }
        catch (const std::exception& e)
        {
            tried = RomLabels::Sprites::BUILD_LIST_FILE + " can't be read (" + e.what() + ")";
        }
    }
    else
    {
        tried = "there is no " + RomLabels::Sprites::BUILD_LIST_FILE;
    }
    for (const auto& line : AsmSource::ReadLines(asm_file))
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
        const std::string defines = begin == std::string::npos ? std::string() : text.substr(begin, text.find_first_of(" \t", begin) - begin);
        std::size_t pos = 0;
        while (pos < defines.size())
        {
            const std::size_t end = std::min(defines.find(';', pos), defines.size());
            const std::string define = defines.substr(pos, end - pos);
            if (define.rfind(name + "=", 0) == 0)
            {
                const int64_t value = AsmFile::ParseValue(define.substr(name.size() + 1), {});
                if (value >= 0)
                {
                    return value;
                }
            }
            pos = end + 1;
        }
        break;
    }
    throw std::runtime_error(source + " doesn't say which build it is, so its " + name + " is unknown: " + tried +
        ", and its header has no \";; BUILDOPTS = ... /e " + name + "=n\" line giving it");
}

// Whether the disassembly's DoTileSwap clears g_PendingBlockCopies: its code (the clear, under if
// FIX_TS_GLITCH), and the build's FIX_TS_GLITCH. Throws unless the code is the stock code and the
// build says.
bool AsmClearsPendingBlockCopies(const std::filesystem::path& asm_file, const std::filesystem::path& base)
{
    namespace L = RomLabels::Rooms;
    const auto code = AsmSource::FindRoutine(AsmSource::ReadLines(base / L::DO_TILE_SWAP_CODE_FILE), L::DO_TILE_SWAP_ROUTINE);
    const auto is = [&](std::size_t i, const std::string& mnemonic, const std::vector<std::string>& operands)
    {
        return i < code.size() && code[i].mnemonic == mnemonic && code[i].operands == operands;
    };
    if (!is(0, "move.b", { "(g_PendingBlockCopies).l", "(g_SavedBlockCopies).l" }) || !is(1, "if", { L::TS_GLITCH_FIX }) ||
        !is(2, "clr.b", { "(g_PendingBlockCopies).l" }) || !is(3, "endif", {}) || !is(4, "movem.w", { "d0", "-(sp)" }))
    {
        throw std::runtime_error(L::DO_TILE_SWAP_ROUTINE + " (" + L::DO_TILE_SWAP_CODE_FILE + ") isn't the code this library knows "
            "(the block copy queue's save, and its clear under if " + L::TS_GLITCH_FIX + ")");
    }
    return AsmBuildOption(asm_file, base, L::TS_GLITCH_FIX) != 0;
}

} // namespace

namespace CodeShape {

int64_t BuildOption(const std::filesystem::path& main_asm, const std::filesystem::path& base, const std::string& name)
{
    return AsmBuildOption(main_asm, base, name);
}

} // namespace CodeShape

const std::optional<RoomData::TileSwapRules>& RoomData::GetTileSwapRules() const
{
    return m_tile_swap_rules;
}

const std::string& RoomData::GetTileSwapRulesError() const
{
    return m_tile_swap_rules_error;
}

std::string RoomData::GetTileSwapRulesYaml() const
{
    YAML::Emitter out;
    out << YAML::BeginMap;
    if (m_tile_swap_rules)
    {
        const auto& r = *m_tile_swap_rules;
        out << YAML::Key << "tree_warp" << YAML::Value << YAML::BeginMap;
        out << YAML::Key << "gate_flag" << YAML::Value << FlagHex(r.tree_warp_gate_flag);
        out << YAML::Comment("a room's tree warp entry applies its swap only while this flag is set" +
            (FlagComment(r.tree_warp_gate_flag).empty() ? std::string() : " (" + FlagComment(r.tree_warp_gate_flag) + ")"));
        out << YAML::Key << "trigger" << YAML::Value << static_cast<int>(r.tree_warp_trigger);
        out << YAML::Comment("the room's tile swap it applies (move.b #$08,d0: the trigger + 1, << 3)");
        out << YAML::EndMap;
        out << YAML::Key << "clears_pending_block_copies" << YAML::Value << r.clears_pending_block_copies;
        out << YAML::Comment("read-only: " + RomLabels::Rooms::TS_GLITCH_FIX + " (DoTileSwap zeroes the block copy queue's count "
            "while it queues a swap's blocks, so an HBlank then can't leave the queue out of step and stray blocks on screen)");
    }
    out << YAML::EndMap;
    return std::string(out.c_str()) + "\n";
}

void RoomData::RomLoadTileSwapRules(const Rom& rom)
{
    // Code that differs from the stock routine (a modified ROM) simply has no rules
    m_tile_swap_rules.reset();
    m_tile_swap_rules_error.clear();
    try
    {
        m_tile_swap_rules = MakeTileSwapRules(CodeShape::ReadRom(rom, TreeWarpSwapShape()), GetFlagCount());
        m_tile_swap_rules->clears_pending_block_copies = RomClearsPendingBlockCopies(rom);
    }
    catch (const std::exception& e)
    {
        m_tile_swap_rules.reset();
        m_tile_swap_rules_error = e.what();
    }
}

void RoomData::AsmLoadTileSwapRules()
{
    m_tile_swap_rules.reset();
    m_tile_swap_rules_error.clear();
    try
    {
        // The flag is a FLAG_* constant, among the disassembly's defines
        const auto defines = AsmFile::LoadDefines(GetAsmFilename(), GetBasePath(), RomLabels::DEFINES_SECTION);
        const auto& shape = TreeWarpSwapShape();
        m_tile_swap_rules = MakeTileSwapRules(CodeShape::ReadAsm(ReadLines(GetBasePath() / shape.file), shape, defines),
            GetFlagCount());
        m_tile_swap_rules->clears_pending_block_copies = AsmClearsPendingBlockCopies(GetAsmFilename(), GetBasePath());
    }
    catch (const std::exception& e)
    {
        m_tile_swap_rules.reset();
        m_tile_swap_rules_error = e.what();
    }
}

namespace {

// SetRoomPal (mapload.asm), whole, as every release has it: the lit palette's lea ({lit}, its
// displacement: the disassembly's names LabrynthLitPal) and colour 1's move.w; the rest the code
// the engine models (colours 2-14 from the lit palette when CheckIfRoomIsLit carries, else the room
// palette; 0 and 15 cleared)
const CodeShape::Shape& SetRoomPalShape()
{
    namespace L = RomLabels::Rooms;
    static const CodeShape::Shape shape{ L::SET_ROOM_PAL_ROUTINE, L::ROOM_MUSIC_CODE_FILE, L::SET_ROOM_PAL_CODE, {
        { "6100 ????",                   "bsr.w",   { "CheckIfRoomIsLit" } },
        { "41fa {lit:w}",                "lea",     { L::PALETTE_LANTERN + "(pc)", "a0" } },
        { "6408",                        "bcc.s",   { "*" } },
        { "13c4 00ff 112f",              "move.b",  { "d4", "(g_CurPalIdx).l" } },
        { "601a",                        "bra.s",   { "*" } },
        { "b839 00ff 112f",              "cmp.b",   { "(g_CurPalIdx).l", "d4" } },
        { "6734",                        "beq.s",   { "*" } },
        { "13c4 00ff 112f",              "move.b",  { "d4", "(g_CurPalIdx).l" } },
        { "2079 ???? ????",              "movea.l", { "(RoomPalPtr).l", "a0" } },
        { "c8fc 001a",                   "mulu.w",  { "#26", "d4" } },
        { "d1c4",                        "adda.l",  { "d4", "a0" } },
        { "43f9 00ff 0084",              "lea",     { "((g_Pal0Base+4)).l", "a1" } },
        { "303c 000c",                   "move.w",  { "#$C", "d0" } },
        { "6100 ????",                   "bsr.w",   { "WordCopy" } },
        { "4279 00ff 0080",              "clr.w",   { "(g_Pal0Base).l" } },
        { "33fc {colour1:w} 00ff 0082",  "move.w",  { "#{colour1}", "(g_Pal0Base+2).l" } },
        { "4279 00ff 009e",              "clr.w",   { "(g_Pal0Base+$1E).l" } },
        { "4e75",                        "rts",     {} },
    }, {} };
    return shape;
}

constexpr const char* ROOM_PALETTES_LIT_KEY = "lit_palette";
constexpr const char* ROOM_PALETTES_FIXED_KEY = "fixed_colours";

std::optional<std::string> RoomPaletteColourProblem(int64_t colour)
{
    if (colour < 0 || colour > 0xEEE || (colour & ~0xEEE) != 0)
    {
        return StrPrintf("fixed_colours' colour 1 (0x%llX) isn't a Mega Drive colour (0BGR, each of 0x0 to 0xE, even)",
            static_cast<long long>(colour));
    }
    return std::nullopt;
}

RoomData::RoomPaletteRules MakeRoomPaletteRules(const CodeShape::Values& values)
{
    RoomData::RoomPaletteRules rules;
    if (const auto problem = RoomPaletteColourProblem(values.at("colour1")))
    {
        throw std::runtime_error(RomLabels::Rooms::SET_ROOM_PAL_ROUTINE + "'s " + *problem);
    }
    rules.colour1 = static_cast<uint16_t>(values.at("colour1"));
    return rules;
}

} // namespace

const std::optional<RoomData::RoomPaletteRules>& RoomData::GetRoomPaletteRules() const
{
    return m_room_palette_rules;
}

const std::string& RoomData::GetRoomPaletteRulesError() const
{
    return m_room_palette_rules_error;
}

std::string RoomData::GetRoomPaletteRulesYaml() const
{
    YAML::Emitter out;
    out << YAML::BeginMap;
    if (m_room_palette_rules)
    {
        out << YAML::Key << ROOM_PALETTES_LIT_KEY << YAML::Value << RomLabels::Rooms::PALETTE_LANTERN;
        out << YAML::Comment("read-only: graphics/palettes/" + RomLabels::Rooms::PALETTE_LANTERN + ".yaml (slots 2-14), a room's "
            "in place of its room_palette while its lantern_flag (rooms/RoomNNN.yaml) is set");
        out << YAML::Key << ROOM_PALETTES_FIXED_KEY << YAML::Value << YAML::Flow << YAML::BeginMap;
        out << YAML::Key << 0 << YAML::Value << "0x000";
        out << YAML::Key << 1 << YAML::Value << StrPrintf("0x%03X", m_room_palette_rules->colour1);
        out << YAML::Key << 15 << YAML::Value << "0x000";
        out << YAML::EndMap;
        out << YAML::Comment("every room palette's: 0 and 15 read-only (clr.w); 1 is move.w #$0CCC's operand");
    }
    out << YAML::EndMap;
    return std::string(out.c_str()) + "\n";
}

bool RoomData::ApplyRoomPaletteRulesYaml(const std::string& yaml, std::string* error)
{
    const auto fail = [&](const std::string& reason)
    {
        if (error)
        {
            *error = reason;
        }
        Debug("Room palette rules not applied: " + reason);
        return false;
    };
    std::optional<RoomPaletteRules> rules;
    try
    {
        const YAML::Node root = YAML::Load(yaml);
        if (!root.IsNull() && !root.IsMap())
        {
            return fail("The room palette rules must be a map.");
        }
        if (root.size() > 0)
        {
            const std::vector<std::string> keys = { ROOM_PALETTES_LIT_KEY, ROOM_PALETTES_FIXED_KEY };
            std::set<std::string> seen;
            for (const auto& entry : root)
            {
                const auto key = entry.first.as<std::string>();
                if (std::find(keys.cbegin(), keys.cend(), key) == keys.cend())
                {
                    return fail("The room palette rules have an unknown key '" + key + "'.");
                }
                if (!seen.insert(key).second)
                {
                    return fail("The room palette rules have '" + key + "' twice.");
                }
            }
            for (const auto& key : keys)
            {
                if (!root[key])
                {
                    return fail("The room palette rules lack '" + key + "'.");
                }
            }
            const auto& lit = root[ROOM_PALETTES_LIT_KEY];
            if (!lit.IsScalar() || lit.as<std::string>() != RomLabels::Rooms::PALETTE_LANTERN)
            {
                return fail(std::string(ROOM_PALETTES_LIT_KEY) + " is read-only: " + RomLabels::Rooms::PALETTE_LANTERN +
                    " (SetRoomPal's lea; its colours are graphics/palettes/" + RomLabels::Rooms::PALETTE_LANTERN + ".yaml).");
            }
            const auto& fixed = root[ROOM_PALETTES_FIXED_KEY];
            if (!fixed.IsMap())
            {
                return fail(std::string(ROOM_PALETTES_FIXED_KEY) + " must map colours 0, 1 and 15 to their values.");
            }
            std::map<int, int> colours;
            for (const auto& entry : fixed)
            {
                int slot = -1;
                int value = -1;
                if (!YAML::convert<int>::decode(entry.first, slot) || !entry.second.IsScalar() ||
                    !YAML::convert<int>::decode(entry.second, value) || !colours.insert({ slot, value }).second)
                {
                    return fail(std::string(ROOM_PALETTES_FIXED_KEY) + " must map colours 0, 1 and 15, once each, to numbers.");
                }
            }
            if (colours.size() != 3 || colours.count(0) == 0 || colours.count(1) == 0 || colours.count(15) == 0)
            {
                return fail(std::string(ROOM_PALETTES_FIXED_KEY) + " must give colours 0, 1 and 15: SetRoomPal sets those.");
            }
            if (colours.at(0) != 0 || colours.at(15) != 0)
            {
                return fail(std::string(ROOM_PALETTES_FIXED_KEY) + "' colours 0 and 15 are read-only: SetRoomPal clears them (clr.w).");
            }
            if (const auto problem = RoomPaletteColourProblem(colours.at(1)))
            {
                return fail(*problem + ".");
            }
            rules = RoomPaletteRules{ static_cast<uint16_t>(colours.at(1)) };
        }
    }
    catch (const std::exception& e)
    {
        return fail(e.what());
    }
    if (rules.has_value() != m_room_palette_rules_orig.has_value())
    {
        return fail(rules ? "SetRoomPal wasn't recognised (" + m_room_palette_rules_error + "), so its rules can't be set."
                          : std::string("The room palette rules can't be removed: SetRoomPal always sets them."));
    }
    m_room_palette_rules = rules;
    return true;
}

void RoomData::RomLoadRoomPaletteRules(const Rom& rom)
{
    m_room_palette_rules.reset();
    m_room_palette_rules_error.clear();
    try
    {
        const auto values = CodeShape::ReadRom(rom, SetRoomPalShape());
        // The lea (SetRoomPal + 4) reads its displacement's address + the displacement
        const uint32_t lit = static_cast<uint32_t>(rom.get_section(RomLabels::Rooms::SET_ROOM_PAL_CODE).begin + 6 +
            static_cast<int16_t>(values.at("lit")));
        if (lit != rom.get_section(RomLabels::Rooms::PALETTE_LANTERN).begin)
        {
            throw std::runtime_error(StrPrintf("%s's lea addresses $%06X, not %s at $%06X", RomLabels::Rooms::SET_ROOM_PAL_ROUTINE.c_str(),
                lit, RomLabels::Rooms::PALETTE_LANTERN.c_str(), rom.get_section(RomLabels::Rooms::PALETTE_LANTERN).begin));
        }
        m_room_palette_rules = MakeRoomPaletteRules(values);
    }
    catch (const std::exception& e)
    {
        m_room_palette_rules.reset();
        m_room_palette_rules_error = e.what();
    }
    m_room_palette_rules_orig = m_room_palette_rules;
}

void RoomData::AsmLoadRoomPaletteRules()
{
    m_room_palette_rules.reset();
    m_room_palette_rules_error.clear();
    try
    {
        const auto defines = AsmFile::LoadDefines(GetAsmFilename(), GetBasePath(), RomLabels::DEFINES_SECTION);
        const auto& shape = SetRoomPalShape();
        m_room_palette_rules = MakeRoomPaletteRules(CodeShape::ReadAsm(ReadLines(GetBasePath() / shape.file), shape, defines));
    }
    catch (const std::exception& e)
    {
        m_room_palette_rules.reset();
        m_room_palette_rules_error = e.what();
    }
    m_room_palette_rules_orig = m_room_palette_rules;
}

bool RoomData::RomPrepareInjectRoomPaletteRules(const Rom& rom)
{
    if (!m_room_palette_rules_orig || !m_room_palette_rules)
    {
        return !m_room_palette_rules;
    }
    if (m_room_palette_rules == m_room_palette_rules_orig)
    {
        return true;
    }
    // Colour 1's operand only, into the code the rules were read from
    try
    {
        const auto& shape = SetRoomPalShape();
        const auto orig = CodeShape::ReadRom(rom, shape);
        auto values = orig;
        values["colour1"] = m_room_palette_rules->colour1;
        for (const auto& [address, bytes] : CodeShape::EncodeRomOperands(rom, shape, values, &orig))
        {
            m_pending_writes.push_back({ StrPrintf("%s@%06X", RomLabels::Rooms::SET_ROOM_PAL_CODE.c_str(), address),
                std::make_shared<ByteVector>(bytes.cbegin(), bytes.cend()) });
        }
    }
    catch (const std::exception&)
    {
        return false;
    }
    return true;
}

bool RoomData::AsmSaveRoomPaletteRules(const std::filesystem::path& dir)
{
    if (!m_room_palette_rules_orig || !m_room_palette_rules)
    {
        return !m_room_palette_rules;
    }
    try
    {
        const auto defines = AsmFile::LoadDefines(GetAsmFilename(), GetBasePath(), RomLabels::DEFINES_SECTION);
        const auto& shape = SetRoomPalShape();
        return CodeShape::PatchAsmFile(dir, GetBasePath(), shape.file, m_room_palette_rules == m_room_palette_rules_orig,
            [&](std::vector<std::string>& lines)
            {
                return CodeShape::WriteAsm(lines, shape, { { "colour1", m_room_palette_rules->colour1 } }, defines);
            });
    }
    catch (const std::exception&)
    {
    }
    return false;
}

namespace {

// CheckForRoomTransition (roomwarps.asm:286-308), as every release has it: the table's order is
// what it means (every entry whose room is the room so far and whose flag is set replaces it), so
// a project whose code differs can't say what its table does. table: the lea's displacement to
// RoomTransitionLookup.
const CodeShape::Shape& RoomTransitionCheckShape()
{
    namespace L = RomLabels::Rooms;
    static const CodeShape::Shape shape{ L::CHECK_ROOM_TRANSITION_ROUTINE, L::ROOM_TRANSITION_CODE_FILE, L::ROOM_TRANSITION_CHECK_CODE, {
        { "48e7 60c0",      "movem.l", { "d1-d2/a0-a1", "-(sp)" } },
        { "41fa {table:w}", "lea",     { "RoomTransitionLookup(pc)", "a0" } },
        { "43f9 00ff 1000", "lea",     { "(g_Flags).l", "a1" } },
        { "3210",           "move.w",  { "(a0)", "d1" } },
        { "6b1c",           "bmi.s",   { "*" } },
        { "b240",           "cmp.w",   { "d0", "d1" } },
        { "6614",           "bne.s",   { "*" } },
        { "4241",           "clr.w",   { "d1" } },
        { "1228 0004",      "move.b",  { "4(a0)", "d1" } },
        { "1428 0005",      "move.b",  { "5(a0)", "d2" } },
        { "0531 1000",      "btst",    { "d2", "(a1,d1.w)" } },
        { "6704",           "beq.s",   { "*" } },
        { "3028 0002",      "move.w",  { "2(a0)", "d0" } },
        { "5c88",           "addq.l",  { "#6", "a0" } },
        { "60e0",           "bra.s",   { "*" } },
        { "4cdf 0306",      "movem.l", { "(sp)+", "d1-d2/a0-a1" } },
        { "4e75",           "rts",     {} },
    }, {} };
    return shape;
}

// GetOriginalRoomNum (roomwarps.asm:316-338), likewise: the room of the last entry naming the room
// as its variant, whatever its flag
const CodeShape::Shape& RoomTransitionOriginalShape()
{
    namespace L = RomLabels::Rooms;
    static const CodeShape::Shape shape{ L::GET_ORIGINAL_ROOM_ROUTINE, L::ROOM_TRANSITION_CODE_FILE, L::ROOM_TRANSITION_ORIGINAL_CODE, {
        { "48e7 70c0",      "movem.l", { "d1-d3/a0-a1", "-(sp)" } },
        { "3600",           "move.w",  { "d0", "d3" } },
        { "41fa {table:w}", "lea",     { "RoomTransitionLookup(pc)", "a0" } },
        { "43f9 00ff 1000", "lea",     { "(g_Flags).l", "a1" } },
        { "3228 0002",      "move.w",  { "2(a0)", "d1" } },
        { "6b0a",           "bmi.s",   { "*" } },
        { "b240",           "cmp.w",   { "d0", "d1" } },
        { "6602",           "bne.s",   { "*" } },
        { "3610",           "move.w",  { "(a0)", "d3" } },
        { "5c88",           "addq.l",  { "#6", "a0" } },
        { "60f0",           "bra.s",   { "*" } },
        { "3003",           "move.w",  { "d3", "d0" } },
        { "4cdf 030e",      "movem.l", { "(sp)+", "d1-d3/a0-a1" } },
        { "4e75",           "rts",     {} },
    }, {} };
    return shape;
}

// Where each routine's lea displacement (its extension word) is, from the routine's start
constexpr uint32_t ROOM_TRANSITION_CHECK_TABLE_DISPLACEMENT = 6;
constexpr uint32_t ROOM_TRANSITION_ORIGINAL_TABLE_DISPLACEMENT = 8;

} // namespace

void RoomData::RomCheckRoomTransitionCode(const Rom& rom)
{
    namespace L = RomLabels::Rooms;
    m_room_transitions_error.clear();
    try
    {
        // Both routines must be the stock code, but for the displacement of their lea to the table,
        // which moves with it (RomPrepareInjectWarpData): each must reach the table this library read
        const auto check = [&](const CodeShape::Shape& shape, uint32_t displacement)
        {
            const auto values = CodeShape::ReadRom(rom, shape);
            const uint32_t extension = rom.get_section(shape.address).begin + displacement;
            const auto target = static_cast<uint32_t>(extension + static_cast<int16_t>(values.at("table")));
            if (rom.section_exists(L::ROOM_TRANSITIONS) && target != rom.get_section(L::ROOM_TRANSITIONS).begin)
            {
                throw std::runtime_error(shape.routine + " (" + shape.file + StrPrintf(") reads a table at $%06X, not ", target) +
                    L::ROOM_TRANSITIONS + StrPrintf(" at $%06X", rom.get_section(L::ROOM_TRANSITIONS).begin));
            }
        };
        check(RoomTransitionCheckShape(), ROOM_TRANSITION_CHECK_TABLE_DISPLACEMENT);
        check(RoomTransitionOriginalShape(), ROOM_TRANSITION_ORIGINAL_TABLE_DISPLACEMENT);
        if (m_warps.HasTransitionBitsPast7())
        {
            throw std::runtime_error(L::ROOM_TRANSITIONS + " has a flag bit past 7, which the game takes mod 8");
        }
    }
    catch (const std::exception& e)
    {
        m_room_transitions_error = e.what();
    }
}

void RoomData::AsmCheckRoomTransitionCode()
{
    namespace L = RomLabels::Rooms;
    m_room_transitions_error.clear();
    try
    {
        for (const auto* shape : { &RoomTransitionCheckShape(), &RoomTransitionOriginalShape() })
        {
            CodeShape::FindAsm(ReadLines(GetBasePath() / shape->file), *shape, {});
        }
        if (m_warps.HasTransitionBitsPast7())
        {
            throw std::runtime_error(L::ROOM_TRANSITIONS + " has a flag bit past 7, which the game takes mod 8");
        }
    }
    catch (const std::exception& e)
    {
        m_room_transitions_error = e.what();
    }
}

} // namespace Landstalker
