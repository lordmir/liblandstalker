#include <landstalker/main/RoomData.h>

#include <set>
#include <cassert>
#include <algorithm>
#include <cctype>
#include <sstream>
#include <tuple>
#include <fstream>

#include <yaml-cpp/yaml.h>

#include <landstalker/misc/Utils.h>
#include <landstalker/main/AsmUtils.h>
#include <landstalker/main/GameData.h>
#include <landstalker/main/RomLabels.h>
#include <landstalker/misc/Literals.h>
#include <landstalker/misc/Labels.h>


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

static std::map<uint16_t, uint16_t> DecodeToMap(const ByteVector& data)
{
    std::map<uint16_t, uint16_t> map;
    assert(data.size() % (sizeof(uint16_t) * 2) == 2);
    for (std::size_t i = 0; i < data.size() && data[i] != 0xFF; i += 4)
    {
        uint16_t room = (data[i] << 8) | data[i + 1];
        uint16_t flag = (data[i + 2] << 3) | (data[i + 3] & 0x07);
        map.insert({ room, flag });
    }
    return map;
}

static ByteVector EncodeFromMap(const std::map<uint16_t, uint16_t>& data)
{
    ByteVector ret;
    ret.reserve(data.size() * 4 + 2);
    for (const auto& e : data)
    {
        ret.push_back(e.first >> 8);
        ret.push_back(e.first & 0xFF);
        ret.push_back((e.second >> 3) & 0xFF);
        ret.push_back(e.second & 0x07);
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
    CheckRoomPalettes();
    UpdateTilesetRecommendedPalettes();
    ResetTilesetDefaultPalettes();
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
            "\' and \'" + m_tile_anim_code_filename.string() + '\'');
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
        frames == 0 || frame_size_bytes == 0)
    {
        return nullptr;
    }
    const auto used = static_cast<std::size_t>(std::count_if(m_animated_ts.cbegin(), m_animated_ts.cend(),
        [&](const auto& anim) { return anim.first.first == tileset; }));
    if (used >= MAX_ANIMS_PER_TILESET)
    {
        return nullptr;
    }
    // Every frame is held back to back in one tileset, so the blank graphics have to cover
    // all of them - GetFrameSizeTiles slices the animation out of this at draw time. Frame
    // sizes need not be a whole number of tiles: the stock animations include $B0 and $D0
    // byte frames, so round the buffer up rather than rejecting them.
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
        base, frame_size_bytes, speed, frames, tileset);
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
    m_lifestock_sold_flags = DecodeToMap(ReadBytes(GetBasePath() / m_lifestock_sold_flag_data_filename));
    m_big_tree_list = DecodeToSet(ReadBytes(GetBasePath() / m_bigtree_data_filename), false);
    m_lantern_flag_list = DecodeToMap(ReadBytes(GetBasePath() / m_lantern_flag_data_filename));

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
    m_lifestock_sold_flags = DecodeToMap(lifestock_bytes);
    m_big_tree_list = DecodeToSet(trees_bytes, false);
    m_lantern_flag_list = DecodeToMap(lantern_bytes);
    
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
    WriteBytes(EncodeFromMap(m_lifestock_sold_flags), dir / m_lifestock_sold_flag_data_filename);
    WriteBytes(EncodeFromSet(m_big_tree_list, false), dir / m_bigtree_data_filename);
    WriteBytes(EncodeFromMap(m_lantern_flag_list), dir / m_lantern_flag_data_filename);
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
    auto shop_bytes = std::make_shared<ByteVector>(EncodeFromSet(m_shop_list, true));
    auto lifestock_bytes = std::make_shared<ByteVector>(EncodeFromMap(m_lifestock_sold_flags));
    auto tree_bytes = std::make_shared<ByteVector>(EncodeFromSet(m_big_tree_list, false));
    auto lantern_bytes = std::make_shared<ByteVector>(EncodeFromMap(m_lantern_flag_list));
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

} // namespace

const RoomData::RoomEffects& RoomData::GetRoomEffects() const
{
    return m_room_effects;
}

bool RoomData::HasRoomEffectsCode() const
{
    return m_palette_anim_code && m_tile_anim_code;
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
        (m_room_effects.tile_animation_frame_count && m_room_effects.tile_animation_frame_count->room == room);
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
    return true;
}

int64_t RoomData::ParseRoomEffectOperand(const std::string& operand) const
{
    const std::string text = Trim(operand.substr(!operand.empty() && operand.front() == '#' ? 1 : 0));
    const auto constant = m_room_constants.find(text);
    if (constant != m_room_constants.cend())
    {
        return constant->second;
    }
    return AsmFile::ParseValue(text, {});
}

bool RoomData::AsmLoadRoomEffects()
{
    m_room_effects = RoomEffects();
    m_palette_anim_code = false;
    m_tile_anim_code = false;
    if (m_palette_anim_code_filename.empty())
    {
        m_palette_anim_code_filename = RomLabels::Rooms::PALETTE_ANIM_CODE_FILE;
    }
    if (m_tile_anim_code_filename.empty())
    {
        m_tile_anim_code_filename = RomLabels::Rooms::TILE_ANIM_CODE_FILE;
    }
    const auto room_exists = [&](int64_t room) { return room >= 0 && room < static_cast<int64_t>(m_roomlist.size()); };
    // A project whose code differs from the stock routines simply has no room effects:
    // nothing here fails the load.
    try
    {
        const auto code = MatchInstructions(FindRoutine(ReadLines(GetBasePath() / m_palette_anim_code_filename),
            RomLabels::Rooms::PALETTE_ANIM_ROUTINE), PALETTE_ANIMATION_INSTRUCTIONS);
        if (!code.empty())
        {
            const int64_t room = ParseRoomEffectOperand(code[0].operands[0]);
            const int64_t step_mask = ParseRoomEffectOperand(code[1].operands[0]);
            const int64_t phase_mask = ParseRoomEffectOperand(code[2].operands[0]);
            const int64_t shift = ParseRoomEffectOperand(code[3].operands[0]);
            const int64_t cram1 = ParseRoomEffectOperand(code[4].operands[0]);
            const int64_t cram2 = ParseRoomEffectOperand(code[5].operands[0]);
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
            const int64_t room = ParseRoomEffectOperand(code[0].operands[0]);
            const int64_t frame_count = ParseRoomEffectOperand(code[1].operands[0]);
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
    m_room_effects_orig = m_room_effects;
    return true;
}

bool RoomData::AsmSaveRoomEffects(const std::filesystem::path& dir)
{
    // Rewrites only the operands whose value changes, so an unchanged routine is left
    // exactly as it was - formatting, comments and constant names included. A rewritten
    // line's comment may describe the old value, so it is replaced by the one given for
    // that operand, or removed if none is.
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
            if (!operands[i] || ParseRoomEffectOperand(code[i].operands[0]) == operands[i]->first)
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
        return true;
    }
    catch (const std::exception&)
    {
    }
    return false;
}

} // namespace Landstalker
