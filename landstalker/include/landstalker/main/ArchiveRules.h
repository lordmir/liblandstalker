#ifndef LANDSTALKER_ARCHIVE_RULES_H
#define LANDSTALKER_ARCHIVE_RULES_H

#include <cstdint>
#include <string>

// What the engine can use of the values the game keeps in its code, which liblandstalker reads
// from any byte the code can hold: AssetExport refuses an archive with anything else, and
// AssetSource one written otherwise, each saying why.
namespace Landstalker::ArchiveRules
{
    // The archive contains a Lua manifest even when there are no modules.
    constexpr const char* LUA_MANIFEST = "lua/lua.yaml";
    constexpr int LUA_API = 16;
    constexpr uint64_t DEFAULT_INSTRUCTIONS = 10000000;
    constexpr uint64_t DEFAULT_MEMORY = 0x10000000;
    std::string DefaultManifest();
    bool IsArchiveBehaviourCommand(int id);

    // A static screen an archive was made without, as its code isn't the code this library knows or its
    // pictures can't be composed: an entry of manifest.yaml's left_out, which a whole archive doesn't have
    constexpr const char* LEFT_OUT = "left_out";
    struct LeftOutScreen
    {
        std::string screen; // Of screens/<screen>.yaml: islandmap, lithograph or startup
        std::string reason;
        bool operator==(const LeftOutScreen& other) const { return screen == other.screen && reason == other.reason; }
    };
    // A screen as a person is told of it
    inline std::string ScreenName(const std::string& screen)
    {
        return screen == "islandmap" ? "the island map" :
            screen == "lithograph" ? "the lithograph" :
            screen == "startup" ? "the start-up screens (the Sega and Climax logos and the title)" : "the screen " + screen;
    }
    // What whoever makes the archive is told
    inline std::string LeftOutWarning(const LeftOutScreen& left_out)
    {
        return "The archive is without " + ScreenName(left_out.screen) + ", which can't be read from this game: " + left_out.reason +
            ". Everything else is in it, and the engine plays it without " + (left_out.screen == "startup" ? "them." : "that screen.");
    }

    // The sound driver's commands, as the game queues them (ProcessSoundQueue; the Cube driver's
    // CubeCommand): music tracks, sound effects, and from $FD the driver's own (fade out, stop, mute)
    constexpr int FIRST_MUSIC = 0x01;
    constexpr int LAST_MUSIC = 0x40;
    constexpr int FIRST_SFX = 0x41;
    constexpr int LAST_SFX = 0x7A;
    constexpr int FIRST_DRIVER_COMMAND = 0xFD;

    // What a room plays (sound/room_music.yaml's tracks and tree_warp_track): a music track or one
    // of the driver's own commands
    constexpr bool IsRoomMusicTrack(int value)
    {
        return (value >= FIRST_MUSIC && value <= LAST_MUSIC) || (value >= FIRST_DRIVER_COMMAND && value <= 0xFF);
    }
    inline std::string RoomMusicTrackRule()
    {
        return "a music track (" + std::to_string(FIRST_MUSIC) + " to " + std::to_string(LAST_MUSIC) +
            ") or a command of the sound driver's (253 fade out, 254 stop, 255 mute)";
    }

    // The item the game holds in an empty equipment slot (g_EquippedSword, g_EquippedArmour), which
    // entities/equipment.yaml's palette item lists must hold: its colours are for nothing worn
    constexpr uint16_t NOTHING_WORN = 0;

    // A flag's name (state/flag_names.yaml): what the engine shows for it and the dump writes,
    // as flags.inc spells them without their FLAG_ prefix
    inline bool IsFlagName(const std::string& name)
    {
        if (name.empty())
        {
            return false;
        }
        for (const char c : name)
        {
            if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'))
            {
                return false;
            }
        }
        return true;
    }
    inline std::string FlagNameRule()
    {
        return "a name of capital letters, digits and underscores";
    }
}

#endif // LANDSTALKER_ARCHIVE_RULES_H
