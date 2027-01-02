#include <landstalker/main/AssetImport.h>
#include <landstalker/main/GameData.h>
#include <landstalker/main/Rom.h>
#include <landstalker/main/RomLabels.h>
#include <landstalker/3d_maps/RoomToYaml.h>
#include <landstalker/audio/AudioTablesYaml.h>
#include <landstalker/audio/InstrumentParamsYaml.h>
#include <landstalker/audio/SoundEventYaml.h>
#include <landstalker/audio/YmInstrumentYaml.h>
#include <landstalker/behaviours/BehaviourYamlConverter.h>
#include <landstalker/blockset/BlocksetCmp.h>
#include <landstalker/misc/Utils.h>
#include <yaml-cpp/yaml.h>
#include <png.h>
#include <algorithm>
#include <sstream>
#include <stdexcept>

namespace Landstalker
{
namespace
{
using Files = AssetImport::Files;
using Bytes = std::vector<uint8_t>;

std::string Text(const Files& files, const std::string& name)
{
    auto it = files.find(name);
    if (it == files.end())
        throw std::runtime_error("Missing archive entry: " + name);
    return {it->second.begin(), it->second.end()};
}

YAML::Node Manifest(const Files& files)
{
    const auto root = YAML::Load(Text(files, "manifest.yaml"));
    if (!root.IsMap() || root["format"].as<std::string>("") != "landstalker-assets" ||
        root["version"].as<int>(0) != AssetExport::FORMAT_VERSION)
        throw std::runtime_error("Expected a Landstalker assets ZIP (format version 1).");
    return root;
}

struct Image
{
    png_image image{};
    Bytes pixels;

    explicit Image(const Bytes& bytes)
    {
        image.version = PNG_IMAGE_VERSION;
        if (bytes.size() < 26 || bytes[25] != PNG_COLOR_TYPE_PALETTE ||
            !png_image_begin_read_from_memory(&image, bytes.data(), bytes.size()))
            throw std::runtime_error("Expected an indexed PNG.");
        struct Cleanup { png_image* p; ~Cleanup() { png_image_free(p); } } cleanup{&image};
        if (!image.width || !image.height || image.width > 16384 || image.height > 16384 ||
            static_cast<uint64_t>(image.width) * image.height > 32 * 1024 * 1024)
            throw std::runtime_error("Invalid image dimensions.");
        image.format = PNG_FORMAT_RGBA_COLORMAP;
        pixels.resize(PNG_IMAGE_SIZE(image));
        Bytes palette(PNG_IMAGE_COLORMAP_SIZE(image));
        if (!png_image_finish_read(&image, nullptr, pixels.data(), 0, palette.data()))
            throw std::runtime_error("Could not decode the indexed PNG.");
    }
};

class Overlay
{
public:
    const Files& files;
    std::set<std::string>& changes;

    template<class F>
    void Apply(const std::string& path, F apply)
    {
        if (!changes.count(path)) return;
        try
        {
            apply(files.at(path));
            changes.erase(path);
        }
        catch (const std::exception& e)
        {
            throw std::runtime_error(path + ": " + e.what());
        }
    }

    template<class F>
    void ApplyText(const std::string& path, F apply)
    {
        Apply(path, [&](const Bytes&) { apply(Text(files, path)); });
    }

    template<class F>
    void Rules(const std::string& path, F apply)
    {
        ApplyText(path, [&](const std::string& text) {
            std::string error;
            if (!apply(text, &error))
                throw std::runtime_error(error.empty() ? "Invalid data" : error);
        });
    }

    void Strings(StringData& sd)
    {
        ApplyText("strings/charset.yaml", [&](const std::string& text) {
            auto sets = sd.GetCharsets();
            if (!Charset::LoadCharsetsFromYamlText(text, sets))
                throw std::runtime_error("Invalid character sets");
            sd.SetCharsets(sets);
        });
        ApplyText("strings/talk_sfx.yaml", [&](const std::string& text) { sd.ImportSpecialCharTalkSfxYaml(text); });
        using Type = StringData::Type;
        const std::pair<Type, std::string> tables[] = {
            {Type::MAIN,"main"}, {Type::NAMES,"character_names"}, {Type::SPECIAL_NAMES,"special_character_names"},
            {Type::DEFAULT_NAME,"default_name"}, {Type::ITEM_NAMES,"item_names"}, {Type::MENU,"menu"},
            {Type::SYSTEM,"system"}, {Type::INTRO,"intro"}, {Type::END_CREDITS,"end_credits"}
        };
        for (const auto& [type, name] : tables)
        {
            ApplyText("strings/" + name + ".txt", [&](const std::string& text) {
                std::istringstream input(text);
                std::string line;
                if (type == Type::INTRO || type == Type::END_CREDITS) std::getline(input, line);
                const auto count = sd.GetStringCount(type);
                for (std::size_t i = 0; i < count; ++i)
                {
                    if (!std::getline(input, line)) throw std::runtime_error("Too few strings for the base project");
                    if (!line.empty() && line.back() == '\r') line.pop_back();
                    auto value = utf8_to_wstr(line);
                    if (type == Type::INTRO)
                    {
                        auto row = sd.GetIntroString(i);
                        row.Deserialise(value);
                        sd.SetIntroString(i, row);
                    }
                    else if (type == Type::END_CREDITS)
                    {
                        auto row = sd.GetEndCreditString(i);
                        row.Deserialise(value);
                        sd.SetEndCreditString(i, row);
                    }
                    else sd.SetString(type, i, value);
                }
                if (std::getline(input, line)) throw std::runtime_error("Too many strings for the base project");
            });
        }
    }

    void Audio(MusicData& md, AudioData& ad)
    {
        Apply("sound/pcm/pcmbank0.bin", [&](const Bytes& data) { ad.SetPcmBank0(data); });
        Apply("sound/pcm/pcmbank1.bin", [&](const Bytes& data) { ad.SetPcmBank1(data); });
        ApplyText("sound/pcm/samples.yaml", [&](const std::string& text) {
            ad.SetPcmSampleTable(PcmSampleTableFromYamlText(text));
        });
        ApplyText("sound/instruments.yaml", [&](const std::string& text) {
            auto instruments = md.GetYmInstruments();
            auto params = md.GetInstrumentParams();
            ApplyYmInstrumentsFromYamlText(text, instruments);
            ApplyInstrumentParamsFromYamlText(text, params);
            md.SetYmInstruments(instruments);
            md.SetInstrumentParams(params);
        });
        auto tracks = md.GetMusicTrackPool();
        auto effects = md.GetSfxPool();
        bool music = false, sfx = false;
        for (std::size_t i = 0; i < tracks.size(); ++i)
            ApplyText("sound/music/" + md.GetMusicTrackFileName(i) + ".yaml", [&](const std::string& text) {
                tracks[i] = MusicTrackEntryFromYamlText(text);
                music = true;
            });
        for (std::size_t i = 0; i < effects.size(); ++i)
            ApplyText("sound/sfx/" + md.GetSfxFileName(i) + ".yaml", [&](const std::string& text) {
                effects[i] = SfxPoolEntryFromYamlText(text);
                sfx = true;
            });
        if (music) md.SetMusicTrackPool(tracks);
        if (sfx) md.SetSfxPool(effects);
        ApplyText("sound/bank_mapping.yaml", [&](const std::string& text) {
            auto a = md.GetMusicSlotMap(), b = md.GetSfxSlotMap();
            ApplyBankMappingFromYamlText(text, md, a, b);
            md.SetMusicSlotMap(a);
            md.SetSfxSlotMap(b);
        });
    }

    void Rooms(const std::shared_ptr<GameData>& game)
    {
        auto rd = game->GetRoomData();
        for (const auto& [name, entry] : rd->GetMaps())
        {
            const auto dir = "rooms/maps/" + name + "/";
            const auto fg = dir + "foreground.csv", bg = dir + "background.csv", hm = dir + "heightmap.csv";
            if (!changes.count(fg) && !changes.count(bg) && !changes.count(hm)) continue;
            if (!entry->GetData()->FromCsv(Text(files, fg), Text(files, bg), Text(files, hm)))
                throw std::runtime_error("Invalid map CSV in " + dir);
            changes.erase(fg);
            changes.erase(bg);
            changes.erase(hm);
        }
        for (const auto& room : rd->GetRoomlist())
            ApplyText("rooms/" + room->name + ".yaml", [&](const std::string& text) {
                if (!RoomToYaml::ImportFromYamlText(text, static_cast<uint16_t>(room->index), game))
                    throw std::runtime_error("Incompatible room data");
            });
        for (const auto& [name, entry] : rd->GetAllBlocksets())
            ApplyText("graphics/blocksets/" + name + ".csv", [&](const std::string& text) {
                auto data = BlocksetCmp::FromCsv(text);
                if (data.empty()) throw std::runtime_error("Empty blockset");
                *entry->GetData() = std::move(data);
            });
    }

    void PaletteFile(const std::shared_ptr<PaletteEntry>& entry, const std::string& name = "")
    {
        const auto path = "graphics/palettes/" + (name.empty() ? entry->GetName() : name) + ".yaml";
        ApplyText(path, [&](const std::string& text) {
            const auto node = YAML::Load(text);
            const auto slots = node["slots"].as<std::vector<unsigned>>();
            const auto colours = node["colours"].as<std::vector<std::string>>();
            auto pal = entry->GetData();
            if (slots.size() != colours.size() || slots.size() != static_cast<std::size_t>(pal->GetSize()))
                throw std::runtime_error("Palette size differs from the base");
            for (std::size_t i = 0; i < slots.size(); ++i)
            {
                const auto& c = colours[i];
                if (slots[i] >= 16 || !pal->ColourEditable(slots[i]) || (i && slots[i] <= slots[i-1]) ||
                    c.size() != 7 || c[0] != '#' || c.find_first_not_of("0123456789abcdefABCDEF", 1) != std::string::npos)
                    throw std::runtime_error("Invalid palette slot or colour");
                const auto rgb = std::stoul(c.substr(1), nullptr, 16);
                pal->setGenesisColour(slots[i], Palette::Colour(rgb >> 16, (rgb >> 8) & 255, rgb & 255).GetGenesis());
            }
        });
    }

    void Bitmap(const std::string& base, Tileset& tileset)
    {
        Apply(base + ".png", [&](const Bytes& data) {
            const Image image(data);
            const auto layout = YAML::Load(Text(files, base + ".yaml"));
            const auto cols = layout["tiles_per_row"].as<std::size_t>();
            const auto count = tileset.GetTileCount();
            if (!cols || cols > count || layout["tiles"].as<std::size_t>() != count ||
                cols * tileset.GetTileWidth() != image.image.width ||
                ((count + cols - 1) / cols) * tileset.GetTileHeight() != image.image.height ||
                *std::max_element(image.pixels.begin(), image.pixels.end()) >= (1u << tileset.GetTileBitDepth()))
                throw std::runtime_error("Image dimensions or pixel indices differ from the base layout");
            tileset.SetTilesFromIndexedImage(image.pixels, image.image.width, image.image.height, count);
        });
    }

    void Graphics(const GameData& game)
    {
        auto gd = game.GetGraphicsData();
        auto rd = game.GetRoomData();
        auto sd = game.GetStringData();
        auto sp = game.GetSpriteData();
        for (const auto& entry : rd->GetRoomPalettes()) PaletteFile(entry);
        for (const auto& entry : rd->GetMiscPalette(RoomData::MiscPaletteType::LANTERN))
            PaletteFile(entry, RomLabels::Rooms::PALETTE_LANTERN);
        for (const auto& [name, entry] : gd->GetAllPalettes()) PaletteFile(entry);
        for (unsigned i = 0; i < sp->GetLoPaletteCount(); ++i) PaletteFile(sp->GetLoPalette(i));
        for (unsigned i = 0; i < sp->GetHiPaletteCount(); ++i) PaletteFile(sp->GetHiPalette(i));

        for (const auto& sets : {rd->GetAllTilesets(), gd->GetAllTilesets(), sd->GetAllTilesets()})
            for (const auto& [name, entry] : sets)
            {
                Bitmap("graphics/fonts/" + name, *entry->GetData());
                Bitmap("graphics/tilesets/" + name, *entry->GetData());
            }
        for (const auto& [name, entry] : rd->GetAllAnimatedTilesets())
            Bitmap("graphics/tilesets/" + name, *entry->GetData());
        for (const auto& entry : gd->GetSwordEffects())
            Bitmap("graphics/effects/sword/" + entry->GetName(), *entry->GetData());
        for (const auto& entry : gd->GetStatusEffects())
            Bitmap("graphics/effects/status/" + entry->GetName(), *entry->GetData());

        auto tilemap = [&](const std::shared_ptr<Tilemap2DEntry>& map) {
            ApplyText("graphics/tilemaps/" + map->GetName() + ".csv", [&](const std::string& text) {
                *map->GetData() = Tilemap2D::FromCsv(text);
            });
        };
        tilemap(gd->GetMap("InvScreenTilemap"));
        for (const auto& map : sd->GetTextboxMaps()) tilemap(map);
        for (unsigned id = 0; id < 256 && sp->IsSprite(id); ++id)
        {
            const auto base = "graphics/sprites/" + sp->GetSpriteName(id) + "/sheet";
            if (!changes.count(base + ".png") && !changes.count(base + ".yaml")) continue;
            const Image image(files.at(base + ".png"));
            SpriteData::SpriteSheetInfo info;
            SpriteData::SpriteSheetImportResult result{};
            if (!SpriteData::ReadSpriteSheetInfoText(Text(files, base + ".yaml"), info) ||
                info.cell_width > static_cast<int>(image.image.width) || info.cell_height > static_cast<int>(image.image.height) ||
                info.frame_count < 1 || info.frame_count > 65535 ||
                info.origin_x < 0 || info.origin_x > info.cell_width || info.origin_y < 0 || info.origin_y > info.cell_height ||
                *std::max_element(image.pixels.begin(), image.pixels.end()) > 15 ||
                !sp->ImportSpriteSheetIntoExistingPixels(id, image.pixels, image.image.width, image.image.height,
                    info.cell_width, info.cell_height, info.frame_count, {info.origin_x, info.origin_y}, info, result))
                throw std::runtime_error("Invalid sprite sheet: " + base);
            changes.erase(base + ".png");
            changes.erase(base + ".yaml");
        }
    }

    void Scripts(const GameData& game)
    {
        auto sp = game.GetSpriteData();
        auto rd = game.GetRoomData();
        auto sc = game.GetScriptData();
        std::vector<std::string> names;
        for (const auto& room : rd->GetRoomlist()) names.push_back(room->name);
        auto name = [&](int64_t id) -> std::optional<std::string> {
            if (id < 0 || static_cast<std::size_t>(id) >= names.size()) return std::nullopt;
            return names[id];
        };
        auto index = [&](const std::string& label) -> std::optional<int64_t> {
            const auto it = std::find(names.begin(), names.end(), label);
            if (it == names.end()) return std::nullopt;
            return it - names.begin();
        };

        Rules("rooms/room_actions.yaml", [&](const auto& text, auto error) {
            RoomActions::RoomNames rooms;
            rooms.name = name;
            rooms.index = index;
            return sc->ApplyRoomActionsYaml(text, rooms, error);
        });
        std::map<std::string, std::string> conditions, items;
        const std::string prefix = "entities/behaviours/conditions/";
        for (const auto& path : changes)
        {
            if (path.rfind(prefix, 0) == 0 && conditions.empty())
                for (const auto& pair : sc->GetConditionsYaml())
                    conditions[pair.first] = Text(files, prefix + pair.first);
            if (path.rfind("items/", 0) == 0 && items.empty())
                for (const auto& file : files)
                    if (file.first.rfind("items/", 0) == 0)
                        items[file.first] = Text(files, file.first);
        }
        std::string error;
        if (!conditions.empty())
        {
            if (!sc->ApplyConditionsYaml(conditions, &error)) throw std::runtime_error("Conditions: " + error);
            for (const auto& pair : conditions) changes.erase(prefix + pair.first);
        }
        if (!items.empty())
        {
            ItemUse::RoomNames rooms;
            rooms.name = name;
            rooms.index = index;
            if (!sc->ApplyItemUseYaml(items, rooms, &error)) throw std::runtime_error("Item use: " + error);
            for (const auto& pair : items) changes.erase(pair.first);
        }
        if (sc->GetCutsceneData())
        {
            auto set = *sc->GetCutsceneData();
            bool changed = false;
            for (auto& c : set.cutscenes)
            {
                const auto file = Cutscenes::FileName(c.index);
                ApplyText(file, [&](const auto& text) {
                    auto entry = Cutscenes::FromYaml(text, file);
                    if (entry.index != c.index) throw std::runtime_error("Cutscene index mismatch");
                    c = std::move(entry);
                    changed = true;
                });
            }
            ApplyText(Cutscenes::HELPERS_FILE, [&](const auto& text) {
                set.helpers = Cutscenes::HelpersFromYaml(text);
                changed = true;
            });
            if (changed && !sc->SetCutsceneData(set, &error)) throw std::runtime_error("Cutscenes: " + error);
        }
        for (const auto& [id, label] : sp->GetScriptNames())
            ApplyText("entities/behaviours/" + label + ".yaml", [&](const auto& text) {
                int actual = -1;
                std::string display;
                auto commands = BehaviourYamlConverter::FromYaml(text, actual, display);
                if (actual != id) throw std::runtime_error("Behaviour index mismatch");
                sp->SetScript(id, commands);
            });
        Rules("entities/entities.yaml", [&](const auto& t, auto e) { return sp->ApplyEntitiesMetadataYaml(t, game.GetStringData(), e); });
        Rules("entities/spawn_rules.yaml", [&](const auto& t, auto e) { return sp->ApplyEntitySpawnRulesYaml(t, names, e); });
        Rules("entities/input_playback.yaml", [&](const auto& t, auto e) { return sp->ApplyInputPlaybackYaml(t, e); });
        Rules("entities/physics.yaml", [&](const auto& t, auto e) { return sp->ApplyPhysicsRulesYaml(t, e); });
        Rules("entities/equipment.yaml", [&](const auto& t, auto e) { return sp->ApplyEquipmentRulesYaml(t, e); });
        Rules("entities/enemy_ai.yaml", [&](const auto& t, auto e) { return sp->ApplyEnemyAiTypesYaml(t, e); });
        Rules("entities/combat.yaml", [&](const auto& t, auto e) { return sp->ApplyCombatRulesYaml(t, e); });
        Rules("entities/player_actions.yaml", [&](const auto& t, auto e) { return sp->ApplyPlayerActionRulesYaml(t, e); });
        Rules("entities/friday.yaml", [&](const auto& t, auto e) { return sp->ApplyFridayRulesYaml(t, e); });
        Rules("state/debug_menu.yaml", [&](const auto& t, auto e) { return sp->ApplyDebugMenuYaml(t, e); });
        Rules("state/state.yaml", [&](const auto& t, auto e) { return rd->ApplyGameStateRulesYaml(t, e); });
        Rules("state/new_game.yaml", [&](const auto& t, auto e) { return rd->ApplyNewGameRulesYaml(t, e); });
        Rules("sound/room_music.yaml", [&](const auto& t, auto e) { return rd->ApplyRoomMusicYaml(t, e); });
        Rules("rooms/room_effects.yaml", [&](const auto& t, auto e) { return rd->ApplyRoomEffectsYaml(t, e); });
        Rules("rooms/room_palettes.yaml", [&](const auto& t, auto e) { return rd->ApplyRoomPaletteRulesYaml(t, e); });
        Apply("entities/inventory.bin", [&](const Bytes& data) {
            if (data.size() != sp->GetInventoryItems().size()) throw std::runtime_error("Inventory size mismatch");
            sp->SetInventoryItems(data);
        });
        Apply("entities/equip_inventory.bin", [&](const Bytes& data) {
            if (data.size() != sp->GetEquipInventoryLayout().size()) throw std::runtime_error("Equipment size mismatch");
            sp->SetEquipInventoryLayout(data);
        });
    }
};
}

AssetImport::AssetImport(Files files) : original(std::move(files))
{
    auto root = Manifest(original);
    region = root["source"]["region"].as<std::string>("");
    language = root["language"].as<std::string>();
    for (const auto* key : {"strings/main.txt", "strings/charset.yaml", "rooms/rooms.yaml", "entities/entities.yaml"})
        if (!original.count(key)) throw std::runtime_error(std::string("Missing archive entry: ") + key);
}

AssetImport::Files AssetImport::Capture(const AssetExport& current) const
{
    Files result;
    // (What it leaves out is in its manifest: AssetExport::GetLeftOutScreens says it again)
    static_cast<void>(current.Export([&](const auto& name, const auto& data) { result.emplace(name, data); }));
    return result;
}

void AssetImport::Apply(const std::shared_ptr<GameData>& game, const Rom* rom)
{
    AssetExport base(game, rom);
    auto files = Capture(base);
    auto manifest = Manifest(files);
    if ((!region.empty() && region != manifest["source"]["region"].as<std::string>()) ||
        language != manifest["language"].as<std::string>())
        throw std::runtime_error("The base project does not match the archive region and language.");
    preserved.clear();
    for (const auto& [name, data] : original)
        if (name != "manifest.yaml" && (!files.count(name) || files.at(name) != data))
            preserved.insert(name);

    Overlay overlay{original, preserved};
    overlay.Strings(*game->GetStringData());
    overlay.Audio(*game->GetMusicData(), *game->GetAudioData());
    overlay.Graphics(*game);
    overlay.Rooms(game);
    overlay.Scripts(*game);
    // Compare subsequent edits to the imported model, not the base or the
    // original byte representation (e.g. comments or alternate PNG encodings).
    initial = Capture(base);
    saved = initial;
}

bool AssetImport::Modified(const AssetExport& current) const
{
    return Capture(current) != saved;
}

void AssetImport::Write(const Files& snapshot, const AssetExport::FileSink& sink) const
{
    for (const auto& [name, data] : original)
    {
        const auto before = initial.find(name);
        const auto now = snapshot.find(name);
        if (before == initial.end())
        {
            if (now != snapshot.end()) throw std::runtime_error("Archive file already exists: " + name);
            sink(name, data);
        }
        else if (now != snapshot.end() && now->second == before->second)
            sink(name, data);
        else if (preserved.count(name))
            throw std::runtime_error("Cannot overwrite an archive-only edit: " + name);
        else if (now != snapshot.end())
            sink(name, now->second);
    }
    for (const auto& [name, data] : snapshot)
        if (!original.count(name) && (!initial.count(name) || initial.at(name) != data))
            sink(name, data);
}

void AssetImport::Saved(Files snapshot)
{
    saved = std::move(snapshot);
}
}
