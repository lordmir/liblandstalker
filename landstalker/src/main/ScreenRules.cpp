// The static screens' rules (screens/islandmap.yaml, lithograph.yaml, startup.yaml, fades.yaml and
// graphics/effects/SineTable.yaml): the values the island map's, lithograph's, start-up's and fades'
// code keeps in its operands and tables, read from the code by its shapes (ScreenRulesShapes.h) in
// each release's ROM and in the disassembly, and written back into the operands only. Each file is
// a template: its YAML as written, with the operands' names where their values go. Writing the YAML
// fills it in; reading one back follows it key by key, so a file has exactly the template's keys and
// list lengths.
#include <landstalker/main/ScreenRules.h>

#include <landstalker/main/AsmFile.h>
#include <landstalker/main/AsmUtils.h>
#include <landstalker/main/Rom.h>
#include <landstalker/main/RomLabels.h>
#include <landstalker/misc/Utils.h>

#include "CodeShape.h"
#include "ScreenRulesShapes.h"

#include <yaml-cpp/yaml.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <functional>
#include <set>
#include <stdexcept>

namespace Landstalker {

namespace {

using File = ScreenRules::File;
using ShapeValues = ScreenRules::ShapeValues;
using Shape = CodeShape::Shape;
namespace S = ScreenShapes;
namespace L = RomLabels;

// A piece of the screens' code: the forms it has in the releases, of which each holds one
struct Piece
{
    File file;
    const char* name; // As the templates name it
    std::vector<const Shape*> forms;
};

// The piece every screen's pictures need
const char* const PLANES = "vdp";

const std::vector<Piece>& Pieces()
{
    static const std::vector<Piece> pieces = {
        { File::ISLAND_MAP, "display", { &S::IslandMapDisplayShape(), &S::IslandMapDisplayDeShape() } },
        { File::ISLAND_MAP, "coords", { &S::IslandMapCoordsShape() } },
        { File::ISLAND_MAP, "label", { &S::IslandMapLabelShape() } },
        { File::ISLAND_MAP, "route", { &S::IslandMapRouteShape() } },
        { File::ISLAND_MAP, "reindex", { &S::IslandMapReindexShape() } },
        { File::ISLAND_MAP, "location", { &S::IslandMapLocationShape() } },
        { File::ISLAND_MAP, "sine", { &S::SineCodeShape() } },
        { File::LITHOGRAPH, "lithograph", { &S::LithographShape() } },
        { File::STARTUP, "sega", { &S::SegaShape() } },
        { File::STARTUP, "sega_tiles", { &S::SegaTilesShape() } },
        { File::STARTUP, "climax", { &S::ClimaxShape() } },
        { File::STARTUP, "climax_wait", { &S::ClimaxWaitShape() } },
        { File::STARTUP, "title1", { &S::Title1Shape(), &S::Title1JpShape(), &S::Title1BetaShape() } },
        { File::STARTUP, "title2", { &S::Title2Shape() } },
        { File::STARTUP, "title3", { &S::Title3Shape(), &S::Title3NarrowShape() } },
        { File::STARTUP, "game_select", { &S::GameSelectStopShape() } },
        { File::STARTUP, PLANES, { &S::VdpRegsShape() } },
        { File::FADES, "black", { &S::FadeBlackShape() } },
        { File::FADES, "darkness", { &S::FadeDarknessShape() } },
    };
    return pieces;
}

// The screen's origin in the VDP's sprite coordinates: a sprite's position word less this is where
// the screen shows it, in pixels. The YAML has the screen's pixels.
constexpr int64_t SPRITE_ORIGIN = 0x80;
// The bits of a sprite's position the VDP reads
constexpr uint32_t SPRITE_POSITION_BITS = 0x1FF;
constexpr std::size_t MAP_COORDS = 6;
constexpr std::size_t MAP_FRAMES = 4;
constexpr std::size_t MAP_WAYPOINTS = 14;
constexpr std::size_t SINE_COUNT = 256;
constexpr uint16_t LAST_LOCATION = 0xFFFF; // The locations' end, a negative room
constexpr uint8_t NO_LOCATION = 0xFF;      // -1: no label
constexpr int MAX_ROOM = 0x7FFF;

// The frames the game's code works for while DisplayIslandMap loads the map (each a VBlank more than its
// waits), at each location, whose name it draws, and at none. The time the code takes is nowhere in the
// ROM: these are measured, each release's ROM in an emulator (BlastEm 1.0.0; the PAL releases at 50 Hz),
// not on a console. A changed game has those of the release it is made from: the library can't time its
// graphics and names.
struct MapLoading
{
    std::array<int, MAP_COORDS> locations;
    int other;
};
const std::map<RomOffsets::Region, MapLoading> MAP_LOADING = {
    { RomOffsets::Region::US,      { { 12, 11, 12, 12, 12, 12 }, 11 } },
    { RomOffsets::Region::UK,      { { 8, 8, 8, 9, 8, 9 }, 7 } },
    { RomOffsets::Region::DE,      { { 9, 8, 9, 9, 9, 9 }, 8 } },
    { RomOffsets::Region::FR,      { { 8, 8, 8, 9, 8, 9 }, 7 } },
    { RomOffsets::Region::JP,      { { 11, 11, 11, 12, 11, 12 }, 11 } },
    { RomOffsets::Region::US_BETA, { { 12, 11, 12, 12, 12, 12 }, 11 } },
};

// ---- The templates: "$name$" is the value of the operand name of the file's pieces, "$piece.name$"
// a piece's; after a '|': r read-only, p a sprite position (written less SPRITE_ORIGIN), x hex, with
// at least as many digits as the figure after it. A scalar without one is the code's structure,
// which an edit can't change either.

std::string Join(std::size_t count, const std::function<std::string(std::size_t)>& item, std::size_t per_line, const std::string& indent)
{
    std::string text = "[";
    for (std::size_t i = 0; i < count; ++i)
    {
        text += i == 0 ? "" : i % per_line == 0 ? ",\n" + indent : ", ";
        text += item(i);
    }
    return text + "]";
}

std::string IslandMapTemplate()
{
    const auto coords = [](const char* name)
    {
        return Join(MAP_COORDS, [&](std::size_t i)
            {
                return StrPrintf("[$%s_%d_x|p$, $%s_%d_y|p$]", name, static_cast<int>(i), name, static_cast<int>(i));
            }, MAP_COORDS, "");
    };
    const auto frames = Join(MAP_FRAMES, [](std::size_t i)
        { return StrPrintf("[$frame_%d$, $wait_%d$]", static_cast<int>(i), static_cast<int>(i)); }, MAP_FRAMES, "");
    const auto waypoints = Join(MAP_WAYPOINTS, [](std::size_t i)
        { return StrPrintf("[$waypoint_%d_x|x2$, $waypoint_%d_y|x2$]", static_cast<int>(i), static_cast<int>(i)); }, 6, "              ");
    return R"(# The island map (DisplayIslandMap, islandmaproutines.asm; GetIslandMapLocation, islandmaplocations.asm).
# Positions are the screen's pixels (the code's sprite words less 0x80). "Read-only": the code's
# structure, which an edit can't change
# The rooms with a label: its name (LoadUncompressedString's id) and its place in the coords below,
# or -1 for none; other: any other room (the table's end)
locations: $LOCATIONS$
other: $OTHER$
# Friday's and the label's top-left corner at each location
friday_coords: )" + coords("friday") + R"(
label_coords: )" + coords("label") + R"(
# Engine only (no ROM value; an edit stays an archive-only edit): the frames the game's code works for
# while it loads the map, on a black screen, at each location and at -1. A changed game has those of the
# release it is made from
loading: $LOADING$
# Read-only: where Friday is at location -1 (the code before the coords, read as a position)
before_coords: [$before_x|r$, $before_y|r$]
# Read-only: the code's modes, 0 to 3
modes: [route, route_rest, still, flight]
# Read-only: the palettes the code loads, and the first slot of each
palettes:
  - {name: IslandMapFgPal, at: 0}
  - {name: IslandMapBgPal, at: 16}
  - {name: InitialPlayerPal, at: 32}
# Loop counts: the longs of black palette while the map loads (2 colours each), and the colours the
# fade back to the room takes (each a count less 1)
palette: {black_longs: $black_longs|x$, fade_colours: $fade_colours|x$}
# Modes 0 and 1: the voyage's dots
route:
  # Added to a waypoint
  dot_offset: [$dot_x|p$, $dot_y|p$]
  # Each a dot's frame (MapDots) and the frames it stays
  frames: )" + frames + R"(
  waypoints: )" + waypoints + R"(
  # The voyage ends here (from 0)
  stop_waypoint: $stop_waypoint$
  # Mode 1: the steps already taken when the map appears, less 1
  preplant: $preplant|x$
# Mode 3: Friday circles in to the location, an angle step a frame, and out again at a press
flight:
  # The frames of each palette fade
  counter: $counter|x$
  radius: $radius|x$
  angle_range: $angle_range|x$
  # Circling out: the radius grows by this a frame, until it is radius again
  exit_step: $exit_step$
  # Circling in: below the first radius it is floor; below the second it shrinks by the first of the
  # slows a frame, else by the second
  thresholds: [$threshold_0$, $threshold_1|x$]
  floor: $floor$
  slows: [$slow_0$, $slow_1$]
  # A step of the palette fade when (counter & mask) == 0; colours: a count less 1
  fade: {mask: $fade_mask$, colours: $fade_colours_flight|x$}
  # Her place on the circle: the sine and cosine of angle << angle_shift
  angle_shift: $angle_shift$
  # The angle's bit that shows her second frame
  wing_bit: $wing_bit$
  # The label is hidden while (angle & mask) >= at
  blink: {mask: $blink_mask|x$, at: $blink_at|x$}
  # Read-only: the cosine is the sine this many steps on (graphics/effects/SineTable.yaml, 256 a turn)
  cos_offset: $cos_offset|rx$
# The label's text: its first glyph column, and the palette slots of its glyphs and outline
label:
  x: $label_x$
  colour: $label_colour$
  outline: $label_outline|x$
)";
}

const char* const LITHOGRAPH_TEMPLATE = R"(# The lithograph (DisplayLithograph, lithograph.asm). Its picture's place is screens/layout.yaml's
# Read-only: the palettes the code loads, and the first slot of each
palettes:
  - {name: LithographPalette, at: 0}
)";

const char* const STARTUP_TEMPLATE = R"(# The start-up screens: the Sega and Climax logos and the title. "Read-only": the code's structure,
# which an edit can't change. Waits are in frames; a palette's at is its first slot
# DisplaySegaLogo (segalogo1.asm); buttons: the pad's bits that end it
sega:
  palettes: [{name: SegaLogoPalette, at: 0}]  # Read-only
  wait: $sega.wait$
  buttons: $sega.buttons|x2$
# DisplayClimaxLogo (climaxlogo.asm)
climax:
  palettes: [{name: ClimaxLogoPalette, at: 0}]  # Read-only
  wait: $climax_wait.wait$
  buttons: $climax_wait.buttons|rx2$  # Read-only
# DisplayTitle (titlesetup.asm, titlepalettefx.asm, titlereveal.asm)
title:
  entry_d6: $rl_w|rx2$  # Read-only: the register the first wait's random numbers start from
  # Read-only: the tables the effects fade to
  palettes: {final: Title3Palette, highlight: Title3PaletteHighlight, yellow: TitlePaletteYellowFade, blue: TitlePaletteBlueFade}
  # The sounds it starts with, in order
  music: [$music_0|x2$, $music_1|x2$]
  # In the order the loop runs them, each once the title's frame count is past its after. mask: a step
  # when (its own count & mask) == 0; colours: a count less 1; done: the arrivals (of colours, or of
  # their channels) that end it; first, read-only: the palette slot its first colour is in (the flash's in
  # each of the two lines), its other colours the slots after it
  effects:
    text_fade: {first: 16, after: $text_fade_after$, mask: $text_fade_mask$, colours: $text_fade_colours$, done: $text_fade_done|x2$}
    logo_fade: {first: 0, after: $logo_fade_after$, mask: $logo_fade_mask$, colours: $logo_fade_colours$, done: $logo_fade_done|x2$}
    flash: {first: [1, 17], after: $flash_after$, mask: $flash_mask$, colours: $flash_colours$, done: $flash_done|x2$, targets: [$flash_target_0|x4$, $flash_target_1|x4$]}
    ramp: {first: 22, after: $ramp_after$, colours: $ramp_colours$, done: $ramp_done$, stagger: $ramp_stagger$, stagger_mask: $ramp_stagger_mask|x4$, steps: [$ramp_step_0|x2$, $ramp_step_1|x2$]}
    yellow: {first: 17, after: $yellow_after$, mask: $yellow_mask$, colours: $yellow_colours$, done: $yellow_done|x2$}
    blue: {first: 1, after: $blue_after$, colours: $blue_colours$, done: $blue_done|x2$, lag: $blue_lag$, divisor: $blue_divisor$}
  # Read-only: a colour's step (each of its channels) and a channel's bits
  step: {channel: $step_channel|r$, mask: $step_mask|rx$}
  hold: $hold|x$
  start_wait: $start_wait$
  start_buttons: $start_buttons|x2$
# InitGameSelectScreen (saveselectmain.asm): the sound command that stops the title's music
handover:
  stop: $stop|x2$
)";

const char* const FADES_TEMPLATE = R"(# The palette fades the static screens run. Read-only, all of it, until the room's fades use it.
# steps, wait and colours are loop counts (a count less 1)
# FadeOutToDarkness and FadeInFromDarkness (screeninit.asm)
darkness: {steps: $darkness.steps|r$, wait: $darkness.wait|r$, colours: $darkness.colours|rx$}
# FadeToBlack and FadeFromBlack (palette.asm)
black: {steps: $black.steps|r$, wait: $black.wait|r$, colours: $black.colours|rx$}
brightness: {start: $brightness_start|rx$, step: $brightness_step|rx$}
)";

const std::string& Template(File file)
{
    static const std::map<File, std::string> templates = {
        { File::ISLAND_MAP, IslandMapTemplate() },
        { File::LITHOGRAPH, LITHOGRAPH_TEMPLATE },
        { File::STARTUP, STARTUP_TEMPLATE },
        { File::FADES, FADES_TEMPLATE },
    };
    return templates.at(file);
}

const std::string LOCATIONS_MARK = "$LOCATIONS$";
const std::string OTHER_MARK = "$OTHER$";
const std::string LOADING_MARK = "$LOADING$";

// What a template's "$...$" names
struct Placeholder
{
    std::string piece; // Empty: any
    std::string operand;
    bool read_only = false;
    bool position = false;
    int hex = -1; // The digits, at least; -1: decimal
};

Placeholder ParsePlaceholder(const std::string& mark)
{
    Placeholder p;
    std::string name = mark.substr(1, mark.size() - 2);
    if (const std::size_t bar = name.find('|'); bar != std::string::npos)
    {
        for (const char c : name.substr(bar + 1))
        {
            switch (c)
            {
            case 'r': p.read_only = true; break;
            case 'p': p.position = true; break;
            case 'x': p.hex = 0; break;
            default:
                if (p.hex < 0 || c < '0' || c > '9')
                {
                    throw std::logic_error("bad screen rules placeholder " + mark);
                }
                p.hex = c - '0';
            }
        }
        name.erase(bar);
    }
    if (const std::size_t dot = name.find('.'); dot != std::string::npos)
    {
        p.piece = name.substr(0, dot);
        name.erase(0, dot + 1);
    }
    p.operand = name;
    return p;
}

// An operand of a shape the release holds
struct Site
{
    const Shape* shape;
    std::string operand;
};

// Where values (of the shapes the release holds) has the placeholder's value. Every place holds one
// value, or the file isn't read (CheckOneValue).
std::vector<Site> Sites(File file, const Placeholder& p, const ShapeValues& values)
{
    std::vector<Site> sites;
    for (const auto& piece : Pieces())
    {
        if (piece.file != file || (!p.piece.empty() && p.piece != piece.name))
        {
            continue;
        }
        for (const auto* shape : piece.forms)
        {
            const auto found = values.find(shape->address);
            if (found != values.cend() && found->second.count(p.operand) > 0)
            {
                sites.push_back({ shape, p.operand });
            }
        }
    }
    return sites;
}

// The words before MapFridayCoords, which a location of -1 reads as Friday's position: the display
// code's last bytes, the shape's own, as the VDP reads a position
int64_t BeforeCoords(const ShapeValues& values, std::size_t word)
{
    const auto& display = Pieces().front();
    const auto found = std::find_if(display.forms.cbegin(), display.forms.cend(), [&](const Shape* s) { return values.count(s->address) > 0; });
    std::vector<int> bytes;
    for (const auto& line : (*found)->lines)
    {
        for (const auto& token : CodeShape::Detail::Tokens(line.rom))
        {
            bytes.insert(bytes.end(), token.bytes.cbegin(), token.bytes.cend());
            if (!token.name.empty())
            {
                bytes.insert(bytes.end(), CodeShape::Detail::FieldSize(token.kind), -1);
            }
        }
    }
    const std::size_t at = bytes.size() - 4 + word * 2;
    if (bytes[at] < 0 || bytes[at + 1] < 0)
    {
        throw std::logic_error("the island map's code before its coordinates isn't fixed");
    }
    return static_cast<int64_t>(static_cast<uint32_t>(bytes[at] << 8 | bytes[at + 1]) & SPRITE_POSITION_BITS) - SPRITE_ORIGIN;
}

// The placeholder's value as the YAML has it. Throws if its places differ.
int64_t ValueOf(File file, const Placeholder& p, const ShapeValues& values)
{
    if (p.operand == "before_x" || p.operand == "before_y")
    {
        return BeforeCoords(values, p.operand == "before_x" ? 0 : 1);
    }
    const auto sites = Sites(file, p, values);
    if (sites.empty())
    {
        throw std::logic_error("the screens' code has no operand " + p.operand);
    }
    const int64_t value = values.at(sites.front().shape->address).at(p.operand);
    for (const auto& site : sites)
    {
        if (values.at(site.shape->address).at(p.operand) != value)
        {
            throw std::runtime_error(p.operand + " differs between " + sites.front().shape->routine + "'s code and " + site.shape->routine + "'s");
        }
    }
    return p.position ? value - SPRITE_ORIGIN : value;
}

std::string Number(int64_t value, int hex)
{
    return hex < 0 || value < 0 ? StrPrintf("%lld", static_cast<long long>(value)) :
        StrPrintf("0x%0*llX", std::max(hex, 1), static_cast<unsigned long long>(value));
}

// The template with every placeholder replaced (the locations' and the loading's marks left)
std::string Fill(File file, const ShapeValues& values)
{
    const std::string& text = Template(file);
    std::string out;
    std::size_t pos = 0;
    while (true)
    {
        const std::size_t open = text.find('$', pos);
        out += text.substr(pos, open == std::string::npos ? open : open - pos);
        if (open == std::string::npos)
        {
            return out;
        }
        const std::size_t close = text.find('$', open + 1);
        const std::string mark = text.substr(open, close + 1 - open);
        if (mark == LOCATIONS_MARK || mark == OTHER_MARK || mark == LOADING_MARK)
        {
            out += mark;
        }
        else
        {
            const auto p = ParsePlaceholder(mark);
            out += Number(ValueOf(file, p, values), p.hex);
        }
        pos = close + 1;
    }
}

void Replace(std::string& text, const std::string& mark, const std::string& with)
{
    text.replace(text.find(mark), mark.size(), with);
}

// ---- Reading a file back

[[noreturn]] void Refuse(const std::string& reason)
{
    throw std::runtime_error(reason);
}

int64_t Integer(const YAML::Node& node, const std::string& path)
{
    int64_t value = 0;
    if (!node.IsScalar() || !YAML::convert<int64_t>::decode(node, value))
    {
        Refuse(path + " must be a whole number.");
    }
    // No operand is longer than a long
    if (value < INT32_MIN || value > UINT32_MAX)
    {
        Refuse(path + " can't be " + node.Scalar() + ": the code can't hold it.");
    }
    return value;
}

// The node's entries: a map with exactly the keys wanted, each once
std::map<std::string, YAML::Node> Entries(const YAML::Node& node, const std::set<std::string>& wanted, const std::string& path)
{
    const std::string where = path.empty() ? "the file" : path;
    if (!node.IsMap())
    {
        Refuse(where + " must be a map.");
    }
    std::map<std::string, YAML::Node> entries;
    for (const auto& entry : node)
    {
        const std::string key = entry.first.IsScalar() ? entry.first.Scalar() : std::string();
        if (wanted.count(key) == 0)
        {
            Refuse(where + " has an unknown key '" + key + "'.");
        }
        if (!entries.emplace(key, entry.second).second)
        {
            Refuse(where + " has '" + key + "' twice.");
        }
    }
    for (const auto& key : wanted)
    {
        if (entries.count(key) == 0)
        {
            Refuse(where + " has no '" + key + "'.");
        }
    }
    return entries;
}

bool StartsWith(const std::string& text, const std::string& start)
{
    return text.compare(0, start.size(), start) == 0;
}

// Whether the operand can hold value: its kind's range; a moveq's constant is signed, and as a loop
// count or a limit past $7F it would be another value; and a value that would end the table it is in
void CheckHolds(const Site& site, int64_t value, const std::string& path, const std::string& written)
{
    for (const auto& line : site.shape->lines)
    {
        for (const auto& token : CodeShape::Detail::Tokens(line.rom))
        {
            if (token.name != site.operand)
            {
                continue;
            }
            std::vector<uint8_t> bytes(static_cast<std::size_t>(CodeShape::Detail::FieldSize(token.kind)));
            if (!CodeShape::Detail::Encode(token, value, bytes, 0) || (line.mnemonic == "moveq" && value > 0x7F))
            {
                Refuse(path + " can't be " + written + ": the code can't hold it.");
            }
        }
    }
    if (StartsWith(site.operand, "frame_") && value > 0x7F)
    {
        Refuse(path + " can't be " + written + ": a frame past 127 ends the route's frames.");
    }
    if (StartsWith(site.operand, "waypoint_") && site.operand.back() == 'x' && value == 0)
    {
        Refuse(path + " can't be 0: an X of 0 ends the route's waypoints.");
    }
}

class Reader
{
public:
    Reader(File file, const ShapeValues& current, ScreenRules::Locations* locations) : m_file(file), m_current(current), m_values(current), m_locations(locations) {}

    void Read(const std::string& yaml)
    {
        Walk(YAML::Load(Template(m_file)), YAML::Load(yaml), "");
    }
    const ShapeValues& Values() const { return m_values; }
    const ScreenRules::Locations& Locations() const { return m_new_locations; }

private:
    void Walk(const YAML::Node& want, const YAML::Node& have, const std::string& path)
    {
        if (want.IsMap())
        {
            std::set<std::string> keys;
            for (const auto& entry : want)
            {
                keys.insert(entry.first.Scalar());
            }
            const auto entries = Entries(have, keys, path);
            for (const auto& entry : want)
            {
                const auto& key = entry.first.Scalar();
                Walk(entry.second, entries.at(key), path.empty() ? key : path + "." + key);
            }
        }
        else if (want.IsSequence())
        {
            if (!have.IsSequence())
            {
                Refuse(path + " must be a list.");
            }
            if (have.size() != want.size())
            {
                Refuse(path + StrPrintf(" has %d entries: the code holds %d.", static_cast<int>(have.size()), static_cast<int>(want.size())));
            }
            for (std::size_t i = 0; i < want.size(); ++i)
            {
                Walk(want[i], have[i], path + StrPrintf("[%d]", static_cast<int>(i)));
            }
        }
        else if (want.Scalar() == LOCATIONS_MARK)
        {
            ReadLocations(have);
        }
        else if (want.Scalar() == OTHER_MARK)
        {
            m_new_locations[LAST_LOCATION] = Location(Entries(have, { "name", "location" }, path), path);
        }
        else if (want.Scalar() == LOADING_MARK)
        {
            CheckLoading(have, path);
        }
        else if (want.Scalar().front() != '$')
        {
            if (!have.IsScalar() || have.Scalar() != want.Scalar())
            {
                Refuse(path + " is read-only: it must be " + want.Scalar() + ".");
            }
        }
        else
        {
            Set(ParsePlaceholder(want.Scalar()), Integer(have, path), path);
        }
    }

    void Set(const Placeholder& p, int64_t value, const std::string& path)
    {
        const int64_t now = ValueOf(m_file, p, m_current);
        if (value == now)
        {
            return;
        }
        if (p.read_only)
        {
            Refuse(path + " is read-only" + (m_file == File::FADES ? " until the room's fades use it" : "") + ": it must be " + Number(now, p.hex) + ".");
        }
        const int64_t stored = p.position ? value + SPRITE_ORIGIN : value;
        for (const auto& site : Sites(m_file, p, m_current))
        {
            CheckHolds(site, stored, path, Number(value, p.hex));
            m_values.at(site.shape->address).at(site.operand) = stored;
        }
    }

    std::pair<uint8_t, uint8_t> Location(const std::map<std::string, YAML::Node>& entry, const std::string& path)
    {
        const int64_t name = Integer(entry.at("name"), path + ".name");
        const int64_t location = Integer(entry.at("location"), path + ".location");
        if (name < 0 || name > 0xFF)
        {
            Refuse(path + ".name must be a byte.");
        }
        if (location < -1 || location >= static_cast<int64_t>(MAP_COORDS))
        {
            Refuse(path + StrPrintf(".location must be -1 to %d.", static_cast<int>(MAP_COORDS) - 1));
        }
        return { static_cast<uint8_t>(name), static_cast<uint8_t>(location) };
    }

    // The engine's: there is nothing in the code to write it to
    static void CheckLoading(const YAML::Node& node, const std::string& path)
    {
        const auto entries = Entries(node, { "locations", "other" }, path);
        const auto& locations = entries.at("locations");
        if (!locations.IsSequence() || locations.size() != MAP_COORDS)
        {
            Refuse(path + StrPrintf(".locations must be a list of %d.", static_cast<int>(MAP_COORDS)));
        }
        const auto check = [](const YAML::Node& value, const std::string& where)
        {
            const int64_t frames = Integer(value, where);
            if (frames < 0 || frames > UINT16_MAX)
            {
                Refuse(where + StrPrintf(" must be 0 to %d.", UINT16_MAX));
            }
        };
        for (std::size_t i = 0; i < locations.size(); ++i)
        {
            check(locations[i], path + StrPrintf(".locations[%d]", static_cast<int>(i)));
        }
        check(entries.at("other"), path + ".other");
    }

    void ReadLocations(const YAML::Node& list)
    {
        if (!m_locations)
        {
            throw std::logic_error("the island map's rules need the locations");
        }
        // No list is a map with no rooms
        if (!list.IsSequence() && !list.IsNull())
        {
            Refuse("locations must be a list.");
        }
        for (std::size_t i = 0; i < list.size(); ++i)
        {
            const std::string path = StrPrintf("locations[%d]", static_cast<int>(i));
            const auto entry = Entries(list[i], { "room", "name", "location" }, path);
            const int64_t room = Integer(entry.at("room"), path + ".room");
            if (room < 0 || room > MAX_ROOM)
            {
                Refuse(path + StrPrintf(".room must be 0 to %d.", MAX_ROOM));
            }
            if (!m_new_locations.emplace(static_cast<uint16_t>(room), Location(entry, path)).second)
            {
                Refuse(StrPrintf("locations has room %d twice.", static_cast<int>(room)));
            }
        }
    }

    File m_file;
    const ShapeValues& m_current;
    ShapeValues m_values;
    ScreenRules::Locations* m_locations;
    ScreenRules::Locations m_new_locations;
};

std::string LocationText(const std::pair<uint8_t, uint8_t>& location)
{
    return StrPrintf("name: 0x%02X, location: %d}", location.first, static_cast<int>(static_cast<int8_t>(location.second)));
}

// ---- The code

// Whether the ROM's release has the section (Rom::section_exists is whether any has)
bool HasSection(const Rom& rom, const std::string& name)
{
    try
    {
        rom.get_section(name);
        return true;
    }
    catch (const std::exception&)
    {
        return false;
    }
}

// The form the ROM holds: the one whose section its release has
const Shape& RomForm(const Rom& rom, const Piece& piece)
{
    const Shape* form = nullptr;
    for (const auto* shape : piece.forms)
    {
        if (HasSection(rom, shape->address))
        {
            if (form)
            {
                throw std::logic_error("this library has two forms of " + shape->routine + "'s code for the release");
            }
            form = shape;
        }
    }
    if (!form)
    {
        throw std::runtime_error("this library has no address for " + piece.forms.front()->routine + "'s code");
    }
    return *form;
}

// How the build's lines read: the ones it assembles, every label but the shapes' starts taken off
// (a shape runs through the labels after its start, and names the ones it needs)
class AsmView
{
public:
    AsmView(const std::filesystem::path& asm_file, const std::filesystem::path& base) :
        m_asm_file(asm_file), m_base(base), m_defines(AsmFile::LoadDefines(asm_file, base, L::DEFINES_SECTION)) {}

    const CodeShape::Defines& Defines() const { return m_defines; }

    std::vector<std::string> Lines(const std::vector<std::string>& file, const std::string& name)
    {
        std::set<std::string> starts;
        for (const auto& piece : Pieces())
        {
            for (const auto* shape : piece.forms)
            {
                if (shape->file == name)
                {
                    starts.insert(shape->routine);
                }
            }
        }
        auto lines = CodeShape::ActiveLines(file, [this](const std::string& n) { return Value(n); });
        for (auto& text : lines)
        {
            const std::size_t label = LabelSize(text);
            if (label > 0 && starts.count(text.substr(0, label - 1)) == 0)
            {
                text.replace(0, label, std::string(label, ' '));
            }
        }
        return lines;
    }

    // The code file's lines, as Lines has them
    const std::vector<std::string>& Read(const std::string& name)
    {
        auto found = m_files.find(name);
        if (found == m_files.end())
        {
            found = m_files.emplace(name, Lines(AsmSource::ReadLines(m_base / name), name)).first;
        }
        return found->second;
    }

    // The form of the piece the lines hold, and its operands. Throws unless they hold one.
    std::pair<const Shape*, CodeShape::Values> Form(const std::vector<std::string>& lines, const Piece& piece) const
    {
        std::vector<std::pair<const Shape*, CodeShape::Values>> found;
        std::string error;
        for (const auto* shape : piece.forms)
        {
            try
            {
                found.push_back({ shape, CodeShape::ReadAsm(lines, *shape, m_defines) });
            }
            catch (const std::exception& e)
            {
                error = e.what();
            }
        }
        if (found.empty())
        {
            throw std::runtime_error(error);
        }
        if (found.size() > 1)
        {
            throw std::runtime_error(piece.forms.front()->routine + " (" + piece.forms.front()->file + ") holds two forms of the code this library knows");
        }
        return found.front();
    }

    // The line the view's (written) one stands for, its label back on it
    static std::string Restored(const std::string& original, const std::string& written)
    {
        const std::size_t label = LabelSize(original);
        return label > 0 && written.compare(0, label, std::string(label, ' ')) == 0 ? original.substr(0, label) + written.substr(label) : written;
    }

private:
    // The length of the line's label, with its colon; 0 if it has none
    static std::size_t LabelSize(const std::string& text)
    {
        const std::size_t colon = text.find(':');
        if (text.empty() || text.front() == ';' || std::isspace(static_cast<unsigned char>(text.front())) || colon == std::string::npos ||
            colon == 0 || text.find_first_of(" \t;") < colon)
        {
            return 0;
        }
        return colon + 1;
    }

    int64_t Value(const std::string& name)
    {
        const auto found = m_options.find(name);
        if (found != m_options.end())
        {
            return found->second;
        }
        int64_t value = 0;
        if (StartsWith(name, "def("))
        {
            const std::string defined = name.substr(4, name.size() - 5);
            const auto build = CodeShape::ReadBuildDefines(m_asm_file, m_base);
            if (!build)
            {
                throw std::runtime_error("whether the build defines " + defined + " is unknown");
            }
            value = build->count(defined) > 0 || m_defines.count(defined) > 0 ? 1 : 0;
        }
        else if (m_defines.count(name) == 0 && (std::isalpha(static_cast<unsigned char>(name.front())) || name.front() == '_'))
        {
            value = CodeShape::BuildOption(m_asm_file, m_base, name);
        }
        else
        {
            value = CodeShape::Evaluate(name, m_defines);
            if (value < 0)
            {
                throw std::runtime_error("the condition's " + name + " has no value");
            }
        }
        m_options[name] = value;
        return value;
    }

    std::filesystem::path m_asm_file;
    std::filesystem::path m_base;
    CodeShape::Defines m_defines;
    std::map<std::string, int64_t> m_options;
    std::map<std::string, std::vector<std::string>> m_files;
};

const Piece& SineCode()
{
    return *std::find_if(Pieces().cbegin(), Pieces().cend(), [](const Piece& p) { return p.forms.front() == &S::SineCodeShape(); });
}

std::vector<int16_t> SineWords(const std::vector<uint8_t>& bytes)
{
    if (bytes.size() != SINE_COUNT * 2)
    {
        throw std::runtime_error(StrPrintf("the sine table holds %d bytes, not %d", static_cast<int>(bytes.size()), static_cast<int>(SINE_COUNT * 2)));
    }
    std::vector<int16_t> words;
    for (std::size_t i = 0; i < bytes.size(); i += 2)
    {
        words.push_back(static_cast<int16_t>(static_cast<uint16_t>(bytes[i] << 8 | bytes[i + 1])));
    }
    return words;
}

ByteVector SineBytes(const std::vector<int16_t>& words)
{
    ByteVector bytes;
    for (const int16_t word : words)
    {
        bytes.push_back(static_cast<uint8_t>(static_cast<uint16_t>(word) >> 8));
        bytes.push_back(static_cast<uint8_t>(word & 0xFF));
    }
    return bytes;
}

std::vector<uint8_t> SineBytesOf(const Rom& rom)
{
    const auto section = rom.get_section(L::IslandMap::SINE_TABLE);
    return rom.read_array<uint8_t>(section.begin, static_cast<uint32_t>(section.size()));
}

// The sine table's file, as the disassembly's entry point includes it
std::filesystem::path SineFile(const std::filesystem::path& asm_file)
{
    AsmFile file(asm_file);
    std::filesystem::path path;
    if (!file.Goto(L::IslandMap::SINE_TABLE))
    {
        throw std::runtime_error(asm_file.filename().string() + " has no " + L::IslandMap::SINE_TABLE);
    }
    file >> path;
    return path;
}

// Every piece of the code that can be read, and for each file with one that can't, why not (its first)
void ReadPieces(const std::function<std::pair<const Shape*, CodeShape::Values>(const Piece&)>& read, ShapeValues& values,
    std::map<File, std::string>& errors, std::string& planes_error)
{
    values.clear();
    errors.clear();
    planes_error.clear();
    for (const auto& piece : Pieces())
    {
        try
        {
            const auto form = read(piece);
            values[form.first->address] = form.second;
        }
        catch (const std::exception& e)
        {
            errors.emplace(piece.file, e.what());
            if (piece.name == std::string(PLANES))
            {
                planes_error = e.what();
            }
        }
    }
}

// The file's code, checked further than the shapes: every value the YAML takes from more than one
// place is one value
void CheckOneValue(File file, const ShapeValues& values)
{
    if (file != File::SINE)
    {
        Fill(file, values);
    }
}

bool SameValues(File file, const ShapeValues& a, const ShapeValues& b)
{
    for (const auto& piece : Pieces())
    {
        for (const auto* shape : piece.forms)
        {
            const auto in_a = a.find(shape->address);
            const auto in_b = b.find(shape->address);
            if (piece.file == file && ((in_a == a.cend()) != (in_b == b.cend()) || (in_a != a.cend() && in_a->second != in_b->second)))
            {
                return false;
            }
        }
    }
    return true;
}

} // namespace

const std::vector<ScreenRules::File>& ScreenRules::Files()
{
    static const std::vector<File> files = { File::ISLAND_MAP, File::LITHOGRAPH, File::STARTUP, File::FADES, File::SINE };
    return files;
}

std::string ScreenRules::ArchivePath(File file)
{
    switch (file)
    {
    case File::ISLAND_MAP: return "screens/islandmap.yaml";
    case File::LITHOGRAPH: return "screens/lithograph.yaml";
    case File::STARTUP: return "screens/startup.yaml";
    case File::FADES: return "screens/fades.yaml";
    case File::SINE: return "graphics/effects/SineTable.yaml";
    }
    throw std::logic_error("unknown screen rules file");
}

void ScreenRules::RomLoad(const Rom& rom)
{
    m_region = rom.get_region();
    m_values.clear();
    m_sine.clear();
    ReadPieces([&](const Piece& piece)
        {
            const auto& shape = RomForm(rom, piece);
            return std::make_pair(&shape, CodeShape::ReadRom(rom, shape));
        }, m_values, m_errors, m_planes_error);
    m_loaded = true;
    for (const File file : Files())
    {
        if (m_errors.count(file) > 0)
        {
            continue;
        }
        try
        {
            CheckOneValue(file, m_values);
            if (file == File::SINE)
            {
                // The table is where this code says it is
                CodeShape::ReadRom(rom, RomForm(rom, SineCode()));
                m_sine = SineWords(SineBytesOf(rom));
            }
        }
        catch (const std::exception& e)
        {
            m_errors[file] = e.what();
        }
    }
    Commit();
}

void ScreenRules::AsmLoad(const std::filesystem::path& asm_file, const std::filesystem::path& base)
{
    m_values.clear();
    m_sine.clear();
    try
    {
        m_region = CodeShape::RegionOf(CodeShape::BuildOption(asm_file, base, "REGION")).value_or(RomOffsets::Region::US);
    }
    catch (const std::exception&)
    {
        // Nothing says: the code's conditions need it too, and give their own error
        m_region = RomOffsets::Region::US;
    }
    std::optional<AsmView> view;
    const auto form = [&](const Piece& piece)
    {
        if (!view)
        {
            view.emplace(asm_file, base);
        }
        return view->Form(view->Read(piece.forms.front()->file), piece);
    };
    ReadPieces(form, m_values, m_errors, m_planes_error);
    m_loaded = true;
    for (const File file : Files())
    {
        if (m_errors.count(file) > 0)
        {
            continue;
        }
        try
        {
            CheckOneValue(file, m_values);
            if (file == File::SINE)
            {
                form(SineCode());
                m_sine = SineWords(ReadBytes(base / SineFile(asm_file)));
            }
        }
        catch (const std::exception& e)
        {
            m_errors[file] = e.what();
        }
    }
    Commit();
}

bool ScreenRules::RomPrepareInject(const Rom& rom, PendingWrites& writes) const
{
    PendingWrites changes;
    for (const auto& piece : Pieces())
    {
        if (!Has(piece.file))
        {
            continue;
        }
        try
        {
            // What the ROM's own code differs in, each operand at its own address: the ROM may be
            // another than the one read
            const auto& shape = RomForm(rom, piece);
            const auto found = m_values.find(shape.address);
            if (found == m_values.cend())
            {
                throw std::runtime_error(shape.routine + "'s code has another form in this ROM");
            }
            const auto now = CodeShape::ReadRom(rom, shape);
            for (const auto& [address, bytes] : CodeShape::EncodeRomOperands(rom, shape, found->second, &now))
            {
                changes.push_back({ StrPrintf("%s@%06X", shape.address.c_str(), address), std::make_shared<ByteVector>(bytes) });
            }
        }
        catch (const std::exception& e)
        {
            // Code this library doesn't know is left alone, unless there is a change to write to it
            if (!SameValues(piece.file, m_values, m_values_orig))
            {
                Debug(std::string("Screen rules not written: ") + e.what());
                return false;
            }
        }
    }
    if (Has(File::SINE))
    {
        try
        {
            CodeShape::ReadRom(rom, RomForm(rom, SineCode()));
            if (SineWords(SineBytesOf(rom)) != m_sine)
            {
                changes.push_back({ L::IslandMap::SINE_TABLE, std::make_shared<ByteVector>(SineBytes(m_sine)) });
            }
        }
        catch (const std::exception& e)
        {
            if (m_sine != m_sine_orig)
            {
                Debug(std::string("The sine table isn't written: ") + e.what());
                return false;
            }
        }
    }
    writes.insert(writes.end(), changes.cbegin(), changes.cend());
    return true;
}

bool ScreenRules::AsmSave(const std::filesystem::path& dir, const std::filesystem::path& asm_file, const std::filesystem::path& base) const
{
    std::map<std::string, std::vector<const Piece*>> by_file;
    for (const auto& piece : Pieces())
    {
        if (Has(piece.file))
        {
            by_file[piece.forms.front()->file].push_back(&piece);
        }
    }
    bool ok = true;
    std::optional<AsmView> view;
    for (const auto& [name, pieces] : by_file)
    {
        const bool unchanged = std::all_of(pieces.cbegin(), pieces.cend(), [this](const Piece* p) { return SameValues(p->file, m_values, m_values_orig); });
        try
        {
            ok = CodeShape::PatchAsmFile(dir, base, name, unchanged, [&, &list = pieces, &file = name](std::vector<std::string>& lines)
                {
                    if (!view)
                    {
                        view.emplace(asm_file, base);
                    }
                    auto active = view->Lines(lines, file);
                    const auto before = active;
                    bool changed = false;
                    for (const auto* piece : list)
                    {
                        const auto form = view->Form(active, *piece);
                        const auto found = m_values.find(form.first->address);
                        if (found == m_values.cend())
                        {
                            throw std::runtime_error(form.first->routine + "'s code has another form in this build");
                        }
                        changed = CodeShape::WriteAsm(active, *form.first, found->second, view->Defines()) || changed;
                    }
                    for (std::size_t i = 0; i < lines.size(); ++i)
                    {
                        if (active[i] != before[i])
                        {
                            lines[i] = AsmView::Restored(lines[i], active[i]);
                        }
                    }
                    return changed;
                }) && ok;
        }
        catch (const std::exception& e)
        {
            // As RomPrepareInject
            if (!unchanged)
            {
                Debug(std::string("Screen rules not written: ") + e.what());
                ok = false;
            }
        }
    }
    if (Has(File::SINE))
    {
        try
        {
            const auto target = dir / (asm_file.empty() ? std::filesystem::path(L::IslandMap::SINE_TABLE_FILE) : SineFile(asm_file));
            CreateDirectoryTree(target);
            WriteBytes(SineBytes(m_sine), target);
        }
        catch (const std::exception& e)
        {
            Debug(std::string("The sine table isn't written: ") + e.what());
            ok = ok && m_sine == m_sine_orig;
        }
    }
    return ok;
}

bool ScreenRules::Modified() const
{
    return m_values != m_values_orig || m_sine != m_sine_orig;
}

void ScreenRules::Commit()
{
    m_values_orig = m_values;
    m_sine_orig = m_sine;
}

bool ScreenRules::Has(File file) const
{
    return m_loaded && m_errors.count(file) == 0;
}

std::string ScreenRules::GetError(File file) const
{
    const auto found = m_errors.find(file);
    return found == m_errors.cend() ? std::string() : found->second;
}

std::string ScreenRules::GetYaml(File file, const Locations& locations) const
{
    if (!Has(file))
    {
        return {};
    }
    if (file == File::SINE)
    {
        return "# The game's sine table (SineTable: Sine and Cosine, script_visualfx.asm): 256 steps to a turn, in 256ths,\n"
            "# rounded towards zero\n"
            "values: " + Join(m_sine.size(), [this](std::size_t i) { return Number(m_sine[i], -1); }, 16, "  ") + "\n";
    }
    std::string text = Fill(file, m_values);
    if (file == File::ISLAND_MAP)
    {
        std::string list;
        std::pair<uint8_t, uint8_t> other{ 0, NO_LOCATION };
        for (const auto& [room, location] : locations)
        {
            if (room > MAX_ROOM)
            {
                // The first negative room ends the table
                other = location;
                break;
            }
            list += StrPrintf("\n  - {room: %d, ", static_cast<int>(room)) + LocationText(location);
        }
        Replace(text, " " + LOCATIONS_MARK, list.empty() ? " []" : list);
        Replace(text, OTHER_MARK, "{" + LocationText(other));
        const MapLoading& loading = MAP_LOADING.at(m_region);
        Replace(text, LOADING_MARK, "{locations: " + Join(loading.locations.size(), [&](std::size_t i) { return Number(loading.locations[i], -1); },
            loading.locations.size(), "") + ", other: " + Number(loading.other, -1) + "}");
    }
    return text;
}

bool ScreenRules::ApplyYaml(File file, const std::string& yaml, Locations* locations, std::string* error)
{
    const auto fail = [&](const std::string& reason)
    {
        const std::string text = ArchivePath(file) + ": " + reason;
        if (error)
        {
            *error = text;
        }
        Debug("Screen rules not applied: " + text);
        return false;
    };
    if (!Has(file))
    {
        return fail("there is no code to write it into (" + GetError(file) + ").");
    }
    try
    {
        if (file == File::SINE)
        {
            const auto list = Entries(YAML::Load(yaml), { "values" }, "").at("values");
            if (!list.IsSequence() || list.size() != SINE_COUNT)
            {
                return fail(StrPrintf("values must be a list of %d.", static_cast<int>(SINE_COUNT)));
            }
            std::vector<int16_t> words;
            for (std::size_t i = 0; i < SINE_COUNT; ++i)
            {
                const std::string path = StrPrintf("values[%d]", static_cast<int>(i));
                const int64_t value = Integer(list[i], path);
                if (value < INT16_MIN || value > INT16_MAX)
                {
                    return fail(path + " must be a signed word.");
                }
                words.push_back(static_cast<int16_t>(value));
            }
            m_sine = words;
            return true;
        }
        Reader reader(file, m_values, locations);
        reader.Read(yaml);
        m_values = reader.Values();
        if (file == File::ISLAND_MAP)
        {
            *locations = reader.Locations();
        }
        return true;
    }
    catch (const std::exception& e)
    {
        return fail(e.what());
    }
}

std::map<std::string, std::vector<std::pair<uint32_t, int>>> ScreenRules::GetOperandBytes(const Rom& rom) const
{
    std::map<std::string, std::vector<std::pair<uint32_t, int>>> operands;
    for (const auto& piece : Pieces())
    {
        for (const auto* shape : piece.forms)
        {
            if (m_values.count(shape->address) == 0 || !HasSection(rom, shape->address))
            {
                continue;
            }
            uint32_t at = CodeShape::Detail::Address(rom, *shape);
            for (const auto& line : shape->lines)
            {
                for (const auto& token : CodeShape::Detail::Tokens(line.rom))
                {
                    const int size = token.name.empty() ? static_cast<int>(token.bytes.size()) : CodeShape::Detail::FieldSize(token.kind);
                    if (!token.name.empty())
                    {
                        operands[shape->address + "." + token.name].push_back({ at, size });
                    }
                    at += static_cast<uint32_t>(size);
                }
            }
        }
    }
    return operands;
}

ScreenPictures::Code ScreenRules::GetPictureCode() const
{
    using Screen = ScreenPictures::Screen;
    ScreenPictures::Code code;
    for (const auto& [screen, file] : { std::pair{ Screen::ISLAND_MAP, File::ISLAND_MAP }, { Screen::LITHOGRAPH, File::LITHOGRAPH },
        { Screen::STARTUP, File::STARTUP } })
    {
        if (!Has(file) || !m_planes_error.empty())
        {
            const std::string error = Has(file) ? m_planes_error : GetError(file);
            code.unknown[screen] = error.empty() ? "no code was read" : error;
        }
    }
    const auto known = [&code](Screen screen) { return code.unknown.count(screen) == 0; };
    if (!m_loaded || !m_planes_error.empty())
    {
        return code;
    }
    const auto value = [this](File file, const char* piece, const std::string& operand)
    {
        Placeholder p;
        p.piece = piece;
        p.operand = operand;
        return ValueOf(file, p, m_values);
    };
    const auto map = [&](const std::string& operand) { return static_cast<uint16_t>(value(File::ISLAND_MAP, "", operand)); };
    const auto start = [&](const char* piece, const std::string& operand) { return static_cast<uint16_t>(value(File::STARTUP, piece, operand)); };
    const auto lithograph = [&](const std::string& operand) { return value(File::LITHOGRAPH, "", operand); };

    // The VDP's registers 2, 4 and 16 (each word 0x8000 | register << 8 | value)
    code.plane_a = static_cast<uint16_t>((start(PLANES, "reg_plane_a") & 0x38) << 10);
    code.plane_b = static_cast<uint16_t>((start(PLANES, "reg_plane_b") & 0x07) << 13);
    code.plane_width = 32 * ((start(PLANES, "reg_plane_size") & 3) + 1);
    code.plane_height = 32 * (((start(PLANES, "reg_plane_size") >> 4) & 3) + 1);

    if (known(Screen::ISLAND_MAP))
    {
        code.island_fg = { map("index_mask"), map("subtract"), map("fg_add"), map("fg_attributes"), map("fg_vram"), map("fg_plane") };
        code.island_bg = { map("index_mask"), map("subtract"), map("bg_add"), map("bg_attributes"), map("bg_vram"), map("bg_plane") };
        // The dots' size byte is cleared, one cell, and their frames follow one another
        code.dots = { map("dots_vram"), map("dot_tile"), 0, 1 };
        code.friday = { map("friday_vram"), map("friday_tile"), static_cast<uint8_t>(map("friday_size")), map("friday_frame_step") };
    }
    if (known(Screen::LITHOGRAPH))
    {
        try
        {
            code.lithograph = { 0xFFFF, 0, 0, 0, static_cast<uint16_t>(lithograph("tiles_vram")),
                ScreenPictures::VramAddress(static_cast<uint32_t>(lithograph("plane"))) };
        }
        catch (const std::exception& e)
        {
            code.unknown[Screen::LITHOGRAPH] = std::string("DisplayLithograph's plane: ") + e.what();
        }
    }
    if (!known(Screen::STARTUP))
    {
        return code;
    }

    code.sega_tiles_vram = start("sega_tiles", "tiles_vram");
    code.sega_first_tile = start("sega", "first_tile");
    code.sega_row_tiles = start("sega", "row_tiles") + 1;
    for (int row = 0; row < 4; ++row)
    {
        code.sega_rows.push_back(static_cast<uint32_t>(value(File::STARTUP, "sega", StrPrintf("row_%d", row))));
    }
    const uint16_t subtract = start("title3", "subtract"); // ReindexDecompTilemap, the logo's too
    code.climax = { 0xFFFF, subtract, start("climax", "add"), 0, start("climax", "tiles_vram"), start("climax", "plane") };
    code.title1 = { 0xFFFF, subtract, start("title1", "t1_add"), 0, start("title1", "t1_tiles_vram"), start("title1", "t1_plane") };
    code.title2 = { 0xFFFF, subtract, start("title1", "t2_add"), 0, start("title1", "t2_tiles_vram"), start("title1", "t2_plane") };
    code.title3 = { 0xFFFF, subtract, start("title1", "t3_add"), 0, start("title1", "t3_tiles_vram"), start("title3", "t3_plane") };
    code.rect_mask = start("title3", "rect_mask");
    code.rect_palette = start("title1", "rect_palette");
    std::vector<std::string> rectangles = { "r0", "r1", "rl" };
    if (m_values.count(S::Title1BetaShape().address) > 0)
    {
        rectangles.insert(rectangles.end() - 1, "r2");
    }
    for (const auto& r : rectangles)
    {
        code.rectangles.push_back({ start("title1", r + "_x"), start("title1", r + "_y"), start("title1", r + "_w") + 1, start("title1", r + "_h") + 1 });
    }
    // Every release has the block move's routine: JP's title calls it
    if (m_values.count(S::Title1JpShape().address) > 0)
    {
        code.moves.push_back({ start("title3", "move_from_x"), start("title3", "move_from_y"), start("title3", "move_to_x"), start("title3", "move_to_y"),
            start("title3", "move_w") + 1, start("title3", "move_h") + 1 });
    }
    return code;
}

} // namespace Landstalker
