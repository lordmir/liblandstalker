#ifndef LANDSTALKER_ASSET_EXPORT_H
#define LANDSTALKER_ASSET_EXPORT_H

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <landstalker/main/ArchiveRules.h>
#include <landstalker/main/RomOffsets.h>
#include <landstalker/main/ScreenRules.h>

namespace Landstalker
{
class GameData;
class Rom;
class Room;
class RoomData;
class SpriteData;
class TilesetEntry;

// Engine archive files, generated synchronously from an open game including its
// unsaved edits. The caller owns the container format and should discard all
// output on exception. No files are saved and no project changes are committed.
class AssetExport
{
public:
    using FileSink = std::function<void(const std::string&, const std::vector<uint8_t>&)>;

    // The ROM is used only during construction to read its build date. Pass
    // nullptr for an assembly project. Partial reads are for lazy loading only.
    AssetExport(std::shared_ptr<GameData> game, const Rom* rom, bool tolerate_damage = false);

    // e.g. "USA Release ROM (Build Date: 93/07/13 20:03)", or "USA disassembly (landstalker_us.asm)"
    const std::string& GetDescription() const { return description; }

    // Writes every file of the archive to `sink`. Throws std::runtime_error on data that the
    // archive format can't represent, but for a static screen (GetLeftOutScreens), which it goes on
    // without. Returns what to tell the person whose archive it is: a warning for each screen left
    // out, none for a whole archive.
    [[nodiscard]] std::vector<std::string> Export(const FileSink& sink) const;

    // The static screens (the island map, the lithograph, the start-up's) an archive of this game is
    // without, and why: this library doesn't know the code, or can't compose the pictures. The archive
    // then has neither the screen's rules (screens/<screen>.yaml) nor its pictures nor its entry in
    // screens/layout.yaml, and its manifest lists it. The fades are every screen's: unknown, all are out.
    std::vector<ArchiveRules::LeftOutScreen> GetLeftOutScreens() const;

    // Writes the file at `path` (a path in the archive) to `sink`, along with any others made with
    // it (e.g. all of a room map's CSV files, or the whole of strings/): the same contents Export
    // writes. False, writing nothing, if no producer covers the path; true if one ran, which may not
    // have written `path` itself (e.g. strings/nope.txt), so a caller looks for it among the files
    // written. Throws std::runtime_error as Export does if the part `path` falls in can't be made
    // (e.g. any rooms/ path when the room data couldn't be read).
    bool Produce(const std::string& path, const FileSink& sink) const;

    // Writes the static screens' pictures to `sink`: graphics/pictures/<Name>.png (8-bit, each
    // pixel a slot, its palette a preview of the code's colours) and <Name>.yaml, and
    // screens/layout.yaml, where the engine draws them: of the screens that have theirs. Throws
    // std::runtime_error if a picture can't be written.
    static void ExportScreenPictures(const ScreenPictures& pictures, const FileSink& sink);

    // Version of the archive format written (manifest.yaml's `version`)
    static constexpr int FORMAT_VERSION = 1;

private:
    void ExportManifest(const FileSink& sink, const std::vector<ArchiveRules::LeftOutScreen>& left_out) const;
    // allow_empty: write an empty string as a blank line, which the engine reads but the Landstalker
    // Editor doesn't (only for files the engine reads straight from a ROM)
    void ExportStrings(const FileSink& sink, bool allow_empty = false) const;
    void ExportGraphics(const FileSink& sink) const;
    void ExportPlayerPalettes(const FileSink& sink) const;
    void ExportSound(const FileSink& sink) const;

    // Room graphics, room by room
    void ExportTileset(const FileSink& sink, TilesetEntry& tileset) const;
    void ExportBlockset(const FileSink& sink, const std::string& name) const;
    void ExportRoomPalette(const FileSink& sink, std::size_t index) const;
    void ExportMap(const FileSink& sink, const std::string& name) const;
    void ExportRoom(const FileSink& sink, const Room& room) const;
    void ExportRoomList(const FileSink& sink) const;
    // Throws unless liblandstalker could read the room transitions (RoomData::
    // GetRoomTransitionsError) and room's (or every room's) transition flags are the state's
    void CheckRoomTransitions(std::optional<uint16_t> room) const;
    // rooms/room_effects.yaml: what the game does in particular rooms, which it keeps as its code's
    // operands (liblandstalker's RoomData::GetRoomEffectsYaml)
    void ExportRoomEffects(const FileSink& sink) const;
    // rooms/room_actions.yaml (ScriptData::GetRoomActionsYaml)
    void ExportRoomActions(const FileSink& sink) const;
    // items/use/ItemNNN.yaml and items/item_use.yaml (ScriptData::GetItemUseYaml)
    void ExportItemUse(const FileSink& sink) const;
    // cutscenes/CutsceneNNN.yaml and cutscenes/helpers.yaml (ScriptData::GetCutsceneData)
    void ExportCutscenes(const FileSink& sink) const;
    // dialogue/*.yaml and (FR, DE) strings/item_articles.yaml (ScriptData::GetDialogueYaml)
    void ExportDialogue(const FileSink& sink) const;
    // rooms/view_masks.yaml: the blocks a view bigger than the game's screen leaves out, not the
    // game's data: liblandstalker's list for the game's rooms (ViewMasks::ForGame)
    void ExportViewMasks(const FileSink& sink) const;
    // rooms/tile_swaps.yaml: what the code that applies the rooms' tile swaps keeps as its operands,
    // the tree warp's gate flag and swap (RoomData::GetTileSwapRulesYaml)
    void ExportTileSwapRules(const FileSink& sink) const;
    // The lava's colour steps (LavaPaletteRotation), which the room effects' palette animation names
    void ExportPaletteAnimation(const FileSink& sink) const;
    // The Nole warp's colour steps (KazaltWarpPalette), which the effect writes to the room's colours
    // 13 and 14
    void ExportKazaltWarpPalette(const FileSink& sink) const;
    // SetRoomPal's lit palette (LabrynthLitPal), as graphics/palettes/LabrynthLitPal.yaml in a room
    // palette's form
    void ExportLanternPalette(const FileSink& sink) const;
    // rooms/room_palettes.yaml: SetRoomPal's lit palette and fixed colours (RoomData::
    // GetRoomPaletteRulesYaml)
    void ExportRoomPaletteRules(const FileSink& sink) const;
    // The title's blue sweep's colours (TitlePaletteBlueFade), a colour a step
    void ExportTitleBlueFade(const FileSink& sink) const;
    // Why it can't be written ("" if it can)
    std::string GetTitleBlueFadeError() const;

    // Sprites, one by one
    void ExportSprite(const FileSink& sink, uint8_t id) const;
    void ExportSpriteList(const FileSink& sink) const;
    // How many sprites there are, ids 0 up. Throws if there are none, or there are gaps.
    std::size_t GetSpriteCount() const;
    // The entities' low and high palettes (SpritePaletteLo/Hi), all of them
    void ExportSpritePalettes(const FileSink& sink) const;

    // Entities: entities/entities.yaml, every entity type (SpriteData::GetEntitiesMetadataYaml),
    // and entities/spawn_rules.yaml, how the game spawns a room's entities, which it keeps as its
    // code's operands (SpriteData::GetEntitySpawnRulesYaml)
    void ExportEntities(const FileSink& sink) const;
    void ExportEntitySpawnRules(const FileSink& sink) const;
    // entities/physics.yaml: how the game's collision and gravity code works, which it keeps as its
    // code's operands, a table in its code and build-time code variants (SpriteData::GetPhysicsRulesYaml)
    void ExportPhysicsRules(const FileSink& sink) const;
    // entities/input_playback.yaml: the input playback table's sequences, and what the game's code
    // plays from it and tests of it (SpriteData::GetInputPlaybackYaml)
    void ExportInputPlayback(const FileSink& sink) const;
    // sound/room_music.yaml: the sound command LoadRoomMusic plays for each room music index, and
    // the track during which warp pads play the tree warp, which the game keeps as a table in its
    // code and an operand (RoomData::GetRoomMusicYaml)
    void ExportRoomMusic(const FileSink& sink) const;
    // state/state.yaml and state/new_game.yaml: the saved state's sizes and the values its code
    // keeps, and how a new game starts, which the game keeps as its code's operands
    // (RoomData::GetGameStateRulesYaml and GetNewGameRulesYaml)
    void ExportGameState(const FileSink& sink) const;
    // state/flag_names.yaml: the game's flags' names, from the "flags" labels
    void ExportFlagNames(const FileSink& sink) const;
    // entities/equipment.yaml: the armour defences by armour item, and the items that select the
    // player's sword and armour colours, which the game keeps as an operand and tables in its code
    // (SpriteData::GetEquipmentRulesYaml)
    void ExportEquipmentRules(const FileSink& sink) const;
    // entities/behaviours/: behaviours.yaml, listing the scripts in id order, and each script's
    // BehaviourNNN.yaml (BehaviourYamlConverter::AllToYaml), all of them at once. Throws if there
    // aren't the game's 1024, or one holds a command only the game's code sets (IsArchiveBehaviourCommand),
    // or they don't pack as the game's tables do.
    void ExportBehaviours(const FileSink& sink) const;
    // entities/behaviours/conditions/: conditions.yaml and Condition<NNN>.yaml, the conditions
    // WaitForCondition waits on (ScriptData::GetConditionsYaml), written with the behaviours
    void ExportConditions(const FileSink& sink) const;
    // entities/enemy_ai.yaml: the entity types with enemy AI, which the game keeps as a table in its
    // code (SpriteData::GetEnemyAiTypesYaml)
    void ExportEnemyAiTypes(const FileSink& sink) const;
    // entities/enemy_ai/<Module>.yaml and .lua (API 10): the ported enemy AI's values, read from the
    // code by liblandstalker's templates, and its canonical Lua bodies
    void ExportEnemyAiBodies(const FileSink& sink) const;
    // entities/combat.yaml: the combat values the game keeps in its code (SpriteData::GetCombatRulesYaml)
    void ExportCombatRules(const FileSink& sink) const;
    // entities/friday.yaml: Friday's overlay animation (SpriteData::GetFridayRulesYaml)
    void ExportFridayRules(const FileSink& sink) const;
    // The static screens' rules (ScreenRules' files), and their pictures and layout, composed with the
    // values their code has
    void ExportScreenRules(const FileSink& sink, ScreenRules::File file) const;
    // All of them, but for the screens left out
    void ExportScreens(const FileSink& sink, const std::vector<ArchiveRules::LeftOutScreen>& left_out) const;
    ScreenPictures ComposeScreenPictures() const;
    // entities/player_actions.yaml: what the player's action button routines keep in their code
    // (SpriteData::GetPlayerActionRulesYaml)
    void ExportPlayerActionRules(const FileSink& sink) const;
    // state/debug_menu.yaml: the debug menu's strings, lists and buttons (SpriteData::GetDebugMenuYaml)
    void ExportDebugMenu(const FileSink& sink) const;
    // graphics/effects/sword/ and graphics/effects/status/: the charged swords' and coin fall's
    // tiles (GraphicsData::GetSwordEffects) and the ailments' icon frames (GetStatusEffects), each
    // a bitmap and its layout
    void ExportEffectGraphics(const FileSink& sink) const;
    // entities/behaviour_rules.yaml: what the behaviour commands' handlers keep as their code's
    // operands, the switch's sound (SpriteData::GetBehaviourCodeRulesYaml)
    void ExportBehaviourCodeRules(const FileSink& sink) const;

    // The loaded parts the files are made from: throw, saying what went wrong, if one couldn't be loaded
    std::shared_ptr<RoomData> GetRoomData() const;
    std::shared_ptr<SpriteData> GetSpriteData() const;

    std::shared_ptr<GameData> game_data;
    bool tolerate_damage;
    std::map<std::string, std::string> load_errors; // Part that couldn't be loaded -> why (tolerate_damage)
    bool from_rom = false;
    std::optional<std::string> build_date; // ROMs only
    RomOffsets::Region region = RomOffsets::Region::US;
    bool has_region_check = true; // Whether the game has the region-lockout screen (and its system strings)
    std::string description;
};

}

#endif
