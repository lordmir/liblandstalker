#ifndef _LABELS_H_
#define _LABELS_H_

#include <landstalker/Export.h>
#include <yaml-cpp/yaml.h>
#include <optional>
#include <iostream>
#include <map>
#include <string>
#include <utility>

namespace Landstalker {

class Labels {
public:
    static void InitDefaults();
    static void LoadData(const std::string& filename);
    static void SaveData(const std::string& filename);
    static bool Exists(const std::wstring& what, int id);
    static std::optional<std::wstring> Get(const std::wstring& what, int id);
    // All id -> label pairs in a category (e.g. to build a name picker).
    static std::map<int, std::wstring> GetCategory(const std::wstring& what);
    static std::optional<std::wstring> NormalizePath(const std::wstring& what);
    static bool IsValidPath(const std::wstring& what);
    static bool IsValid(const std::wstring& what);
    static bool IsValid(const std::wstring& what, const std::wstring& category, int id);
    static bool Update(const std::wstring& category, int id, const std::wstring& updated);
    static bool Reorder(const std::wstring& category, std::size_t old_index,
        std::size_t new_index, std::size_t count);
    static bool Erase(const std::wstring& category, std::size_t index, std::size_t count);
    // Moves labels between ids within a category, for index spaces Reorder and Erase
    // cannot express. Animated tilesets and blocksets key off composite ids that embed
    // the tileset number - (tileset << 8 | index) and (tileset << 16 | pri << 8 | sec) -
    // so renumbering one tileset rewrites scattered keys rather than a contiguous run.
    // Ids absent from the mapping keep their labels; ids mapped to -1 are dropped.
    static bool Remap(const std::wstring& category, const std::map<int, int>& mapping);

    static LANDSTALKER_DATA const std::wstring C_ROOMS;
    static LANDSTALKER_DATA const std::wstring C_BGMS;
    static LANDSTALKER_DATA const std::wstring C_SOUNDS;
    static LANDSTALKER_DATA const std::wstring C_ENTITIES;
    static LANDSTALKER_DATA const std::wstring C_SPRITES;
    static LANDSTALKER_DATA const std::wstring C_SPRITE_FRAMES;
    static LANDSTALKER_DATA const std::wstring C_SPRITE_ANIMATIONS;
    static LANDSTALKER_DATA const std::wstring C_MAPS;
    static LANDSTALKER_DATA const std::wstring C_ROOM_PALETTES;
    static LANDSTALKER_DATA const std::wstring C_HIGH_PALETTES;
    static LANDSTALKER_DATA const std::wstring C_LOW_PALETTES;
    static LANDSTALKER_DATA const std::wstring C_TILESETS;
    static LANDSTALKER_DATA const std::wstring C_ANIM_TILESETS;
    static LANDSTALKER_DATA const std::wstring C_BLOCKSETS;
    static LANDSTALKER_DATA const std::wstring C_FLAGS;
    static LANDSTALKER_DATA const std::wstring C_BEHAVIOURS;
    static LANDSTALKER_DATA const std::wstring C_SCRIPT;
    static LANDSTALKER_DATA const std::wstring C_CUTSCENE;
    // Names for cutscene dialogue scripts (the LoadCutsceneDialogue / <PlayCutscene $id> targets),
    // a distinct id space from C_CUTSCENE (the behaviour/script cutscene-action index).
    static LANDSTALKER_DATA const std::wstring C_CUTSCENE_SCRIPT;
    // Names for scripted-input playback sequences (the PlaybackInput / <Playback $id> targets),
    // indices into the InputPlayback table.
    static LANDSTALKER_DATA const std::wstring C_INPUT_SCRIPT;
    // Names for the FM (YM2612) instrument patches, YM_INSTMT_00-4F.
    static LANDSTALKER_DATA const std::wstring C_YM_INSTRUMENTS;
    // Names for behaviour trigger actions (the WaitForCondition / TA_xx targets), indices into the
    // trigger action dispatch table.
    static LANDSTALKER_DATA const std::wstring C_TRIGGER;
    // Names for per-room fixup actions (customroomactions1/2.asm branches), keyed by chain position.
    static LANDSTALKER_DATA const std::wstring C_ROOM_ACTION;
    static LANDSTALKER_DATA const std::wstring C_CHARACTER;
    static LANDSTALKER_DATA const std::wstring C_GLOBAL_CHARACTER;
private:
    static bool IsValid(const std::wstring& what,
        const std::optional<std::pair<std::wstring, int>>& excluded);
    static std::map<std::pair<std::wstring, int>, std::wstring> m_data;
    static const std::map<std::wstring, std::wstring>& GetFormatStrings();

};

} // namespace Landstalker

#endif // _LABELS_H_
