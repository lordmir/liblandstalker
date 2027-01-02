#ifndef _SCREEN_PICTURES_H_
#define _SCREEN_PICTURES_H_

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace Landstalker {

class GraphicsData;

// The static screens' pictures as the game shows them: the island map, the lithograph, the Sega and
// Climax logos and the title, each composed from the tiles and maps GraphicsData loads, by the rules
// the screens' code applies to them (its re-indexing, masks, palette lines, rectangles and moves),
// into one image of palette slots. Where the code shows two planes together (the island map, the
// title's logo), they become one picture: a pixel is the front plane's where that is not colour 0,
// else the back plane's. Sprites the code shows (the island map's dots and Friday) become sprite
// sheets, a frame of the sprite's cells each.
//
// A pixel is 16 * line + colour: the slot of the screen's 64-colour palette the VDP shows it in
// (line from the cell's tile word, colour from its tile), or 0 where every plane has colour 0
// (transparent: the backdrop, black in these screens). The pictures are made for the engine's
// archive (graphics/pictures/, screens/layout.yaml, written by AssetExport::ExportScreenPictures);
// nothing reads them back into a ROM.
class ScreenPictures
{
public:
    // The screens, whose pictures are there or not apart from each other's. The start-up's are its four:
    // the logos and the title.
    enum class Screen
    {
        ISLAND_MAP, // IslandMap, MapDots, MapFriday
        LITHOGRAPH, // Lithograph
        STARTUP     // SegaLogo, ClimaxLogo, TitleLogo, Title3
    };
    static const std::vector<Screen>& Screens();

    // The values the screens' code places and colours its graphics with: its operands, in the
    // code's own forms. ScreenRules reads them from each release's code (the full shape values).
    struct Code
    {
        // A map the code decompresses (DecompTilemap) and rewrites word by word, then copies to a
        // plane, a row of the plane a row of the map: each word becomes
        // ((word & index_mask) - subtract + add) | attributes, in 16 bits (the island map's
        // _reindexTilemap, ReindexDecompTilemap; a map written as it is has 0xFFFF, 0, 0, 0)
        struct Map
        {
            uint16_t index_mask = 0xFFFF;
            uint16_t subtract = 0;
            uint16_t add = 0;
            uint16_t attributes = 0;
            uint16_t tiles_vram = 0; // The VRAM address the code loads the map's tiles to
            uint16_t plane = 0;      // The VRAM address the code copies the map's first cell to
        };
        // A sprite the code shows: its frames are its tile word's tiles, frame_step tiles apart
        struct Sprite
        {
            uint16_t tiles_vram = 0; // The VRAM address the code loads the sprite's tiles to
            uint16_t tile = 0;       // Its tile word (the first frame's)
            uint8_t size = 0;        // Its size byte: (width - 1) << 2 | (height - 1), in cells
            uint16_t frame_step = 1; // Tiles from one frame to the next
        };
        // Map cells the code recolours (SetTilemapRectPalette: word & rect_mask | rect_palette):
        // the first cell and the size in cells (the code's dbf counts + 1)
        struct Rect
        {
            int x = 0;
            int y = 0;
            int width = 0;
            int height = 0;
        };
        // Map cells the code copies over others (the JP title's CopyTitle3BlockJP), forward, row by row:
        // from the cell (from_x, from_y) to (to_x, to_y), width by height cells
        struct Move
        {
            int from_x = 0;
            int from_y = 0;
            int to_x = 0;
            int to_y = 0;
            int width = 0;
            int height = 0;
        };

        // The VDP's planes as the game sets them (InitVDPRegs): where planes A and B start in VRAM,
        // and their size in cells
        uint16_t plane_a = 0;
        uint16_t plane_b = 0;
        int plane_width = 0;
        int plane_height = 0;

        // DisplayIslandMap: IslandMapFgMap on plane A, IslandMapBgMap on plane B; the route's dots
        // (MapDots) and Friday (MapFriday)
        Map island_fg;
        Map island_bg;
        Sprite dots;
        Sprite friday;
        // DisplayLithograph: LithographTilemap, written as it is
        Map lithograph;
        // DisplaySegaLogo: SegaLogoTiles at sega_tiles_vram, and rows of sega_row_tiles ascending tile
        // numbers from sega_first_tile (addq.b: the low byte counts on), each row where one of the
        // VDP write commands in sega_rows puts it
        uint16_t sega_tiles_vram = 0;
        uint16_t sega_first_tile = 0;
        int sega_row_tiles = 0;
        std::vector<uint32_t> sega_rows;
        // DisplayClimaxLogo: ClimaxLogoMap
        Map climax;
        // DisplayTitle: Title1Map on plane A over Title2Map on plane B; Title3Map, recoloured by the
        // rectangles and then moved by the moves, in order, then copied to plane A at the swap
        Map title1;
        Map title2;
        Map title3;
        uint16_t rect_mask = 0;
        uint16_t rect_palette = 0;
        std::vector<Rect> rectangles;
        std::vector<Move> moves;

        // The screens whose values aren't here, and why: their code isn't known
        std::map<Screen, std::string> unknown;
    };

    // A cell of a picture: the tile it shows and how
    struct Cell
    {
        std::string tileset;  // GraphicsData's name
        uint16_t tile = 0;    // In the tileset (8x8 tiles; a block tileset's blocks counted in tiles)
        uint8_t line = 0;     // The palette line (the cell's colours are slots 16 * line + colour)
        bool hflip = false;
        bool vflip = false;
        bool priority = false;
        int x = 0;            // Its top-left in the picture, in pixels
        int y = 0;
        int layer = 0;        // 0: the front plane (or a sheet's first frame), 1 the plane behind it (or the second frame)...
    };

    struct Picture
    {
        std::string name;              // graphics/pictures/<name>
        std::string about;             // What it is, for its YAML's first line
        int width = 0;                 // In pixels
        int height = 0;
        std::vector<uint8_t> pixels;   // Row-major: 16 * line + colour, 0 transparent
        int x = 0;                     // Where the code shows it on the screen, in pixels (not a sheet)
        int y = 0;
        std::string placed;            // How the code places it, for the layout's comment
        int cell_width = 0;            // A sprite sheet's frame size (0: not a sheet); frames left to right
        int cell_height = 0;
        int frame_count = 0;
        int fade_with = 0;             // The slot whose fade tints the picture's own colours: its first line's
        std::vector<Cell> cells;
        // The palette written into its PNG, for viewing it (the engine shows the code's words
        // instead): the words the code loads into each of the 64 slots, as Genesis colours
        std::array<uint16_t, 64> preview{};
    };

    // Composes the pictures, each screen's on its own: a screen whose code isn't known, or with a
    // picture that can't be composed, has none (GetError says why, naming the picture), and the
    // others have theirs. A picture can't be for a missing tileset, map or palette, a cell naming a
    // tile past its tileset, a rectangle or move past its map, or a cell of one plane with the
    // priority bit in a picture of two planes (which one image can't show: on the VDP a high-priority
    // cell of the back plane shows over the front's).
    ScreenPictures(const GraphicsData& gd, const Code& code);

    bool Has(Screen screen) const { return errors.count(screen) == 0; }
    // Why the screen has no pictures ("" if it has)
    std::string GetError(Screen screen) const;

    // In the order the archive lists them: IslandMap, MapDots, MapFriday, Lithograph, SegaLogo,
    // ClimaxLogo, TitleLogo, Title3 (but those of a screen without)
    const std::vector<Picture>& GetPictures() const { return pictures; }
    // Throws std::runtime_error if there is no picture name
    const Picture& Get(const std::string& name) const;
    // The picture's cells: the tile each shows, its palette line and flips, and where it is
    const std::vector<Cell>& Cells(const std::string& name) const { return Get(name).cells; }

    // graphics/pictures/<name>.yaml
    std::string GetPictureYaml(const std::string& name) const;
    // screens/layout.yaml: where the engine draws each static screen's pictures (engine only). A
    // screen without pictures isn't in it.
    std::string GetLayoutYaml() const;

    // The VRAM address a VDP write command (a long the code writes to the control port) names
    static uint16_t VramAddress(uint32_t command);

    // The screen the static screens fill: the Mega Drive's H40 x V28 display, in pixels
    static constexpr int SCREEN_WIDTH = 320;
    static constexpr int SCREEN_HEIGHT = 224;
    // A tile's size, in pixels
    static constexpr int TILE_SIZE = 8;
    // A tile's bytes in VRAM (4 bits a pixel): its VRAM address over this is its tile number
    static constexpr int TILE_BYTES = 32;

private:
    std::vector<Picture> pictures;
    std::map<Screen, std::string> errors;
};

} // namespace Landstalker

#endif // _SCREEN_PICTURES_H_
