#include <landstalker/main/ScreenPictures.h>

#include <landstalker/main/GraphicsData.h>
#include <landstalker/main/RomLabels.h>
#include <landstalker/misc/Utils.h>
#include <landstalker/palettes/Palette.h>
#include <landstalker/2d_maps/Tilemap2DRLE.h>
#include <landstalker/tileset/Tile.h>
#include <landstalker/tileset/Tileset.h>

#include <algorithm>
#include <climits>
#include <map>
#include <memory>
#include <sstream>
#include <stdexcept>

namespace Landstalker {

namespace {

namespace G = RomLabels::Graphics;
using Code = ScreenPictures::Code;

constexpr int T = ScreenPictures::TILE_SIZE;

// A tile word's fields, as the VDP reads them
constexpr uint16_t WORD_TILE = 0x07FF;
constexpr uint16_t WORD_HFLIP = 0x0800;
constexpr uint16_t WORD_VFLIP = 0x1000;
constexpr int WORD_LINE_SHIFT = 13;
constexpr uint16_t WORD_LINE = 0x0003;
constexpr uint16_t WORD_PRIORITY = 0x8000;
constexpr int LINE_COLOURS = 16;

std::runtime_error Error(const std::string& picture, const std::string& what)
{
    return std::runtime_error("The picture " + picture + " can't be composed: " + what);
}

const Tileset& FindTiles(const GraphicsData& gd, const std::string& name, const std::string& picture)
{
    const auto tilesets = gd.GetAllTilesets();
    const auto it = tilesets.find(name);
    if (it == tilesets.end() || !it->second->GetData())
    {
        throw Error(picture, "there is no tileset " + name);
    }
    const Tileset& tiles = *std::static_pointer_cast<const TilesetEntry>(it->second)->GetData();
    if (tiles.GetTileBitDepth() != 4 || tiles.GetTileWidth() % T != 0 || tiles.GetTileHeight() % T != 0 ||
        tiles.GetTileBlockType() == Tileset::BlockType::BLOCK4X6)
    {
        throw Error(picture, "the tileset " + name + " isn't of 4-bit 8x8 tiles");
    }
    return tiles;
}

const Tilemap2D& FindMap(const GraphicsData& gd, const std::string& name, const std::string& picture)
{
    const auto entry = std::static_pointer_cast<const Tilemap2DEntry>(gd.GetMap(name));
    if (!entry || !entry->GetData())
    {
        throw Error(picture, "there is no map " + name);
    }
    return *entry->GetData();
}

// The tileset's 8x8 tiles, as the VDP takes them from VRAM: a block tileset's blocks hold theirs
// column by column (as a sprite's cells are), so its tile k is block k / (its tiles a block),
// column r / rows, row r % rows (r its place in the block)
int TileCount(const Tileset& tiles)
{
    return static_cast<int>(tiles.GetTileCount() * (tiles.GetTileWidth() / T) * (tiles.GetTileHeight() / T));
}

std::array<uint8_t, T * T> TilePixels(const Tileset& tiles, int k)
{
    const int columns = static_cast<int>(tiles.GetTileWidth()) / T;
    const int rows = static_cast<int>(tiles.GetTileHeight()) / T;
    const int block = k / (columns * rows);
    const int r = k % (columns * rows);
    const auto pixels = tiles.GetTile(Tile(TileAttributes(), static_cast<uint16_t>(block)));
    std::array<uint8_t, T * T> tile{};
    for (int y = 0; y < T; ++y)
    {
        for (int x = 0; x < T; ++x)
        {
            tile[y * T + x] = pixels.at(((r % rows) * T + y) * tiles.GetTileWidth() + (r / rows) * T + x);
        }
    }
    return tile;
}

// The map's words as DecompTilemap leaves them in RAM (liblandstalker keeps them less their base)
std::vector<uint16_t> MapWords(const Tilemap2D& map)
{
    std::vector<uint16_t> words;
    for (std::size_t y = 0; y < map.GetHeight(); ++y)
    {
        for (std::size_t x = 0; x < map.GetWidth(); ++x)
        {
            Tile tile = map.GetTile(x, y);
            tile.SetIndex(static_cast<uint16_t>(tile.GetIndex() + map.GetBase()));
            words.push_back(tile.GetTileValue());
        }
    }
    return words;
}

uint16_t Rewrite(uint16_t word, const Code::Map& m)
{
    return static_cast<uint16_t>((((word & m.index_mask) - m.subtract + m.add) & 0xFFFF) | m.attributes);
}

// A cell the code writes to a plane
struct PlaneCell
{
    int column = 0;
    int row = 0;
    uint16_t word = 0;
};

// The tile words the code writes to one plane from one source
struct Layer
{
    std::string tileset;
    const Tileset* tiles = nullptr;
    std::string source;      // For errors: the map, or the code that writes the words
    int first_tile = 0;      // The tile number of the tileset's first tile (its VRAM address / 32)
    int plane = 0;           // 0: plane A (in front), 1: plane B
    std::vector<PlaneCell> cells;
};

// Which plane the VRAM address is in, and the cell's column and row
void PlaneCellAt(const Code& code, uint16_t address, const std::string& picture, int& plane, int& column, int& row)
{
    const int size = code.plane_width * code.plane_height * 2;
    if (code.plane_width <= 0 || code.plane_height <= 0)
    {
        throw Error(picture, "the planes have no size");
    }
    int offset = 0;
    if (address >= code.plane_a && address - code.plane_a < size)
    {
        plane = 0;
        offset = address - code.plane_a;
    }
    else if (address >= code.plane_b && address - code.plane_b < size)
    {
        plane = 1;
        offset = address - code.plane_b;
    }
    else
    {
        throw Error(picture, StrPrintf("VRAM $%04X is in neither plane", address));
    }
    if (offset % 2 != 0)
    {
        throw Error(picture, StrPrintf("VRAM $%04X isn't a cell's address", address));
    }
    column = offset / 2 % code.plane_width;
    row = offset / 2 / code.plane_width;
}

int FirstTile(uint16_t tiles_vram, const std::string& picture)
{
    if (tiles_vram % ScreenPictures::TILE_BYTES != 0)
    {
        throw Error(picture, StrPrintf("VRAM $%04X isn't a tile's address", tiles_vram));
    }
    return tiles_vram / ScreenPictures::TILE_BYTES;
}

// A map's words, rewritten as the code rewrites them, placed where it copies them
Layer MapLayer(const GraphicsData& gd, const Code& code, const std::string& tileset, const std::string& map_name,
    const Code::Map& m, const std::string& picture)
{
    Layer layer;
    layer.tileset = tileset;
    layer.tiles = &FindTiles(gd, tileset, picture);
    layer.source = map_name;
    layer.first_tile = FirstTile(m.tiles_vram, picture);
    int column = 0;
    int row = 0;
    PlaneCellAt(code, m.plane, picture, layer.plane, column, row);
    const Tilemap2D& map = FindMap(gd, map_name, picture);
    const auto words = MapWords(map);
    for (std::size_t i = 0; i < words.size(); ++i)
    {
        layer.cells.push_back({ column + static_cast<int>(i % map.GetWidth()), row + static_cast<int>(i / map.GetWidth()), Rewrite(words[i], m) });
    }
    return layer;
}

// The 64 slots' preview colours: each palette's words from the slot the code loads it to
std::array<uint16_t, 64> Preview(const GraphicsData& gd, const std::vector<std::pair<std::string, int>>& loads, const std::string& picture)
{
    std::array<uint16_t, 64> preview{};
    const auto palettes = gd.GetAllPalettes();
    for (const auto& [name, at] : loads)
    {
        const auto it = palettes.find(name);
        if (it == palettes.end() || !it->second->GetData())
        {
            throw Error(picture, "there is no palette " + name);
        }
        const Palette& palette = *std::static_pointer_cast<const PaletteEntry>(it->second)->GetData();
        for (int slot = 0; slot < LINE_COLOURS && at + slot < static_cast<int>(preview.size()); ++slot)
        {
            if (palette.ColourEditable(static_cast<uint8_t>(slot)))
            {
                preview[at + slot] = palette.GetColour(static_cast<uint8_t>(slot)).GetGenesis();
            }
        }
    }
    return preview;
}

// The picture of the layers' cells: plane B's, then plane A's over them where they aren't colour 0
// (each plane's cells as the code last wrote them)
ScreenPictures::Picture Compose(const std::string& name, const std::vector<Layer>& layers)
{
    struct Written
    {
        uint16_t word = 0;
        const Layer* layer = nullptr;
    };
    std::map<int, std::map<std::pair<int, int>, Written>> planes; // plane -> (row, column) -> word
    int left = INT_MAX;
    int top = INT_MAX;
    int right = INT_MIN;
    int bottom = INT_MIN;
    for (const auto& layer : layers)
    {
        for (const auto& cell : layer.cells)
        {
            planes[layer.plane][{ cell.row, cell.column }] = { cell.word, &layer };
            left = std::min(left, cell.column);
            top = std::min(top, cell.row);
            right = std::max(right, cell.column + 1);
            bottom = std::max(bottom, cell.row + 1);
        }
    }
    if (planes.empty())
    {
        throw Error(name, "it has no cells");
    }

    ScreenPictures::Picture picture;
    picture.name = name;
    picture.width = (right - left) * T;
    picture.height = (bottom - top) * T;
    picture.x = left * T;
    picture.y = top * T;
    picture.pixels.assign(static_cast<std::size_t>(picture.width) * picture.height, 0);
    int lowest_line = WORD_LINE;
    // Back to front
    for (auto plane = planes.rbegin(); plane != planes.rend(); ++plane)
    {
        for (const auto& [at, written] : plane->second)
        {
            const uint16_t word = written.word;
            const Layer& layer = *written.layer;
            const int number = word & WORD_TILE;
            const int tile = number - layer.first_tile;
            const int x0 = (at.second - left) * T;
            const int y0 = (at.first - top) * T;
            if (tile < 0 || tile >= TileCount(*layer.tiles))
            {
                throw Error(name, StrPrintf("%s's cell at (%d, %d) is tile $%03X, which isn't one of ", layer.source.c_str(), x0 / T, y0 / T, number) +
                    layer.tileset + "'s");
            }
            if ((word & WORD_PRIORITY) != 0 && planes.size() > 1)
            {
                throw Error(name, StrPrintf("%s's cell at (%d, %d) has the priority bit, which would show it over the other plane",
                    layer.source.c_str(), x0 / T, y0 / T));
            }
            ScreenPictures::Cell cell;
            cell.tileset = layer.tileset;
            cell.tile = static_cast<uint16_t>(tile);
            cell.line = static_cast<uint8_t>((word >> WORD_LINE_SHIFT) & WORD_LINE);
            cell.hflip = (word & WORD_HFLIP) != 0;
            cell.vflip = (word & WORD_VFLIP) != 0;
            cell.priority = (word & WORD_PRIORITY) != 0;
            cell.x = x0;
            cell.y = y0;
            cell.layer = plane->first;
            lowest_line = std::min<int>(lowest_line, cell.line);
            const auto pixels = TilePixels(*layer.tiles, tile);
            for (int y = 0; y < T; ++y)
            {
                for (int x = 0; x < T; ++x)
                {
                    const uint8_t colour = pixels[(cell.vflip ? T - 1 - y : y) * T + (cell.hflip ? T - 1 - x : x)];
                    if (colour != 0)
                    {
                        picture.pixels[static_cast<std::size_t>(y0 + y) * picture.width + x0 + x] =
                            static_cast<uint8_t>(LINE_COLOURS * cell.line + colour);
                    }
                }
            }
            picture.cells.push_back(cell);
        }
    }
    // The front plane's cells first
    std::stable_sort(picture.cells.begin(), picture.cells.end(), [](const auto& a, const auto& b) { return a.layer < b.layer; });
    picture.fade_with = LINE_COLOURS * lowest_line;
    return picture;
}

// A sprite's frames, left to right: frame f is the sprite's tile word + f * frame_step, its cells
// column by column (as the VDP takes a sprite's tiles), the whole sprite mirrored by its flips
ScreenPictures::Picture Sheet(const GraphicsData& gd, const std::string& name, const std::string& tileset, const Code::Sprite& s)
{
    const Tileset& tiles = FindTiles(gd, tileset, name);
    const int columns = ((s.size >> 2) & 3) + 1;
    const int rows = (s.size & 3) + 1;
    const int per_frame = columns * rows;
    const int first = (s.tile & WORD_TILE) - FirstTile(s.tiles_vram, name);
    const int count = TileCount(tiles);
    if (first < 0 || s.frame_step == 0 || count - first < per_frame)
    {
        throw Error(name, StrPrintf("its tile word $%04X isn't one of ", s.tile) + tileset + "'s tiles");
    }
    const int frames = (count - first - per_frame) / s.frame_step + 1;
    const uint8_t line = static_cast<uint8_t>((s.tile >> WORD_LINE_SHIFT) & WORD_LINE);
    const bool hflip = (s.tile & WORD_HFLIP) != 0;
    const bool vflip = (s.tile & WORD_VFLIP) != 0;

    ScreenPictures::Picture picture;
    picture.name = name;
    picture.cell_width = columns * T;
    picture.cell_height = rows * T;
    picture.frame_count = frames;
    picture.width = frames * picture.cell_width;
    picture.height = picture.cell_height;
    picture.fade_with = LINE_COLOURS * line;
    picture.pixels.assign(static_cast<std::size_t>(picture.width) * picture.height, 0);
    for (int f = 0; f < frames; ++f)
    {
        for (int c = 0; c < per_frame; ++c)
        {
            const int tile = first + f * s.frame_step + c;
            const int cx = hflip ? columns - 1 - c / rows : c / rows;
            const int cy = vflip ? rows - 1 - c % rows : c % rows;
            ScreenPictures::Cell cell{ tileset, static_cast<uint16_t>(tile), line, hflip, vflip, (s.tile & WORD_PRIORITY) != 0,
                f * picture.cell_width + cx * T, cy * T, f };
            const auto pixels = TilePixels(tiles, tile);
            for (int y = 0; y < T; ++y)
            {
                for (int x = 0; x < T; ++x)
                {
                    const uint8_t colour = pixels[(vflip ? T - 1 - y : y) * T + (hflip ? T - 1 - x : x)];
                    if (colour != 0)
                    {
                        picture.pixels[static_cast<std::size_t>(cell.y + y) * picture.width + cell.x + x] =
                            static_cast<uint8_t>(LINE_COLOURS * line + colour);
                    }
                }
            }
            picture.cells.push_back(cell);
        }
    }
    return picture;
}

// A YAML line's field, padded to the comments' column
std::string Field(const std::string& text)
{
    constexpr std::size_t COMMENT_COLUMN = 21;
    return text + std::string(text.size() < COMMENT_COLUMN ? COMMENT_COLUMN - text.size() : 1, ' ');
}

std::string Address(uint16_t address)
{
    return StrPrintf("$%04X", address);
}

std::string PlaneName(const Code& code, uint16_t address)
{
    return std::string(address >= code.plane_b && address - code.plane_b < code.plane_width * code.plane_height * 2 ? "plane B " : "plane A ") +
        Address(address);
}

std::vector<ScreenPictures::Picture> ComposeIslandMap(const GraphicsData& gd, const Code& code)
{
    std::vector<ScreenPictures::Picture> pictures;
    // The island map: its two planes, then the route's dots and Friday (DisplayIslandMap's loads:
    // IslandMapFgPal's 16 longs fill lines 0 and 1, LoadInitialPlayerPalette line 2)
    const std::vector<std::pair<std::string, int>> island_palettes = {
        { G::ISLAND_MAP_FG_PAL, 0 }, { G::ISLAND_MAP_BG_PAL, LINE_COLOURS }, { G::GAME_LOAD_PLAYER_PALETTE, 2 * LINE_COLOURS } };
    {
        const std::string name = "IslandMap";
        auto picture = Compose(name, {
            MapLayer(gd, code, G::ISLAND_MAP_FG_TILES, G::ISLAND_MAP_FG_MAP, code.island_fg, name),
            MapLayer(gd, code, G::ISLAND_MAP_BG_TILES, G::ISLAND_MAP_BG_MAP, code.island_bg, name) });
        picture.about = "the island map as DisplayIslandMap shows it: IslandMapFg (" + PlaneName(code, code.island_fg.plane) +
            ") over IslandMapBg (" + PlaneName(code, code.island_bg.plane) + "), re-indexed as _reindexTilemap does";
        picture.placed = PlaneName(code, code.island_fg.plane) + " and " + PlaneName(code, code.island_bg.plane);
        picture.preview = Preview(gd, island_palettes, name);
        pictures.push_back(picture);
    }
    {
        auto picture = Sheet(gd, "MapDots", G::ISLAND_MAP_DOTS, code.dots);
        picture.about = "the island map's route dots (_nextDotFrame): the frames of its tile word " + Address(code.dots.tile);
        picture.preview = Preview(gd, island_palettes, picture.name);
        pictures.push_back(picture);
    }
    {
        auto picture = Sheet(gd, "MapFriday", G::ISLAND_MAP_FRIDAY, code.friday);
        picture.about = "Friday flying over the island map (_ffDrawSprites): the frames of her tile word " + Address(code.friday.tile) +
            ", the wing bit's";
        picture.preview = Preview(gd, island_palettes, picture.name);
        pictures.push_back(picture);
    }
    return pictures;
}

std::vector<ScreenPictures::Picture> ComposeLithograph(const GraphicsData& gd, const Code& code)
{
    std::vector<ScreenPictures::Picture> pictures;
    const std::string name = "Lithograph";
    auto picture = Compose(name, { MapLayer(gd, code, G::LITHOGRAPH_TILES, G::LITHOGRAPH_MAP, code.lithograph, name) });
    picture.about = "the lithograph as DisplayLithograph shows it (its map's words written as they are)";
    picture.placed = PlaneName(code, code.lithograph.plane);
    picture.preview = Preview(gd, { { G::LITHOGRAPH_PAL, 0 } }, name);
    pictures.push_back(picture);
    return pictures;
}

std::vector<ScreenPictures::Picture> ComposeStartup(const GraphicsData& gd, const Code& code)
{
    std::vector<ScreenPictures::Picture> pictures;
    {
        const std::string name = "SegaLogo";
        Layer layer;
        layer.tileset = G::SEGA_LOGO_TILES;
        layer.tiles = &FindTiles(gd, layer.tileset, name);
        layer.source = "LoadSegaLogoTilemap";
        layer.first_tile = FirstTile(code.sega_tiles_vram, name);
        uint16_t word = code.sega_first_tile;
        int first_plane = -1;
        for (const uint32_t command : code.sega_rows)
        {
            int column = 0;
            int row = 0;
            uint16_t address = 0;
            try
            {
                address = ScreenPictures::VramAddress(command);
            }
            catch (const std::exception& e)
            {
                throw Error(name, e.what());
            }
            PlaneCellAt(code, address, name, layer.plane, column, row);
            if (first_plane >= 0 && first_plane != layer.plane)
            {
                throw Error(name, "its rows are on two planes");
            }
            first_plane = layer.plane;
            for (int i = 0; i < code.sega_row_tiles; ++i)
            {
                layer.cells.push_back({ column + i, row, word });
                // addq.b #1,d0: the low byte counts on, the high byte stays
                word = static_cast<uint16_t>((word & 0xFF00) | ((word + 1) & 0x00FF));
            }
        }
        auto picture = Compose(name, { layer });
        picture.about = "the Sega logo as DisplaySegaLogo lays it out: rows of ascending tile numbers (LoadSegaLogoTilemap)";
        picture.placed = code.sega_rows.empty() ? std::string() : PlaneName(code, ScreenPictures::VramAddress(code.sega_rows.front()));
        picture.preview = Preview(gd, { { G::SEGA_LOGO_PAL, 0 } }, name);
        pictures.push_back(picture);
    }

    {
        const std::string name = "ClimaxLogo";
        auto picture = Compose(name, { MapLayer(gd, code, G::CLIMAX_LOGO_TILES, G::CLIMAX_LOGO_MAP, code.climax, name) });
        picture.about = "the Climax logo as DisplayClimaxLogo shows it, re-indexed as ReindexDecompTilemap does";
        picture.placed = PlaneName(code, code.climax.plane);
        picture.preview = Preview(gd, { { G::CLIMAX_LOGO_PAL, 0 } }, name);
        pictures.push_back(picture);
    }

    // The title: the logo, then the finished title (both previewed in Title3Palette, the colours
    // the title's effects end at, as _finalTitle sets lines 0 and 1)
    const std::vector<std::pair<std::string, int>> title_palettes = { { G::TITLE_3_PAL, 0 }, { G::TITLE_3_PAL, LINE_COLOURS } };
    {
        const std::string name = "TitleLogo";
        auto picture = Compose(name, {
            MapLayer(gd, code, G::TITLE_1_TILES, G::TITLE_1_MAP, code.title1, name),
            MapLayer(gd, code, G::TITLE_2_TILES, G::TITLE_2_MAP, code.title2, name) });
        picture.about = "the title's logo until the swap: Title1 (" + PlaneName(code, code.title1.plane) + ") over Title2 (" +
            PlaneName(code, code.title2.plane) + "), re-indexed as ReindexDecompTilemap does";
        picture.placed = "Title1 " + PlaneName(code, code.title1.plane) + " over Title2 " + PlaneName(code, code.title2.plane);
        picture.preview = Preview(gd, title_palettes, name);
        pictures.push_back(picture);
    }
    {
        const std::string name = "Title3";
        Layer layer = MapLayer(gd, code, G::TITLE_3_TILES, G::TITLE_3_MAP, code.title3, name);
        const Tilemap2D& map = FindMap(gd, G::TITLE_3_MAP, name);
        const int width = static_cast<int>(map.GetWidth());
        const int height = static_cast<int>(map.GetHeight());
        const auto inside = [&](int x, int y, int w, int h) { return x >= 0 && y >= 0 && w >= 0 && h >= 0 && x + w <= width && y + h <= height; };
        // SetTilemapRectPalette, each rectangle in turn
        for (const auto& r : code.rectangles)
        {
            if (!inside(r.x, r.y, r.width, r.height))
            {
                throw Error(name, StrPrintf("the rectangle at (%d, %d), %d by %d, is past Title3Map", r.x, r.y, r.width, r.height));
            }
            for (int y = r.y; y < r.y + r.height; ++y)
            {
                for (int x = r.x; x < r.x + r.width; ++x)
                {
                    auto& word = layer.cells[static_cast<std::size_t>(y) * width + x].word;
                    word = static_cast<uint16_t>((word & code.rect_mask) | code.rect_palette);
                }
            }
        }
        // CopyTitle3BlockJP: word by word, forward, row by row
        for (const auto& m : code.moves)
        {
            if (!inside(m.from_x, m.from_y, m.width, m.height) || !inside(m.to_x, m.to_y, m.width, m.height))
            {
                throw Error(name, StrPrintf("the move from (%d, %d) to (%d, %d), %d by %d, is past Title3Map", m.from_x, m.from_y,
                    m.to_x, m.to_y, m.width, m.height));
            }
            for (int y = 0; y < m.height; ++y)
            {
                for (int x = 0; x < m.width; ++x)
                {
                    layer.cells[static_cast<std::size_t>(m.to_y + y) * width + m.to_x + x].word =
                        layer.cells[static_cast<std::size_t>(m.from_y + y) * width + m.from_x + x].word;
                }
            }
        }
        auto picture = Compose(name, { layer });
        picture.about = "the finished title, shown from the swap (RevealTitle3): Title3Map re-indexed as ReindexDecompTilemap "
            "does, with the code's palette-1 rectangles" + std::string(code.moves.empty() ? "" : " and moves");
        picture.placed = PlaneName(code, code.title3.plane);
        picture.preview = Preview(gd, title_palettes, name);
        pictures.push_back(picture);
    }
    return pictures;
}

} // namespace

uint16_t ScreenPictures::VramAddress(uint32_t command)
{
    // CD1-0 in bits 31-30 (01: a VRAM write), A13-0 in 29-16, CD5-2 in 7-4 (0), A15-14 in 1-0
    if ((command & 0xC000FFFC) != 0x40000000)
    {
        throw std::runtime_error(StrPrintf("$%08X isn't a VDP command writing VRAM", command));
    }
    return static_cast<uint16_t>(((command >> 16) & 0x3FFF) | ((command & 3) << 14));
}

const std::vector<ScreenPictures::Screen>& ScreenPictures::Screens()
{
    static const std::vector<Screen> screens = { Screen::ISLAND_MAP, Screen::LITHOGRAPH, Screen::STARTUP };
    return screens;
}

ScreenPictures::ScreenPictures(const GraphicsData& gd, const Code& code) : errors(code.unknown)
{
    for (const Screen screen : Screens())
    {
        if (!Has(screen))
        {
            continue;
        }
        try
        {
            const auto compose = screen == Screen::ISLAND_MAP ? ComposeIslandMap : screen == Screen::LITHOGRAPH ? ComposeLithograph : ComposeStartup;
            const auto composed = compose(gd, code);
            pictures.insert(pictures.end(), composed.cbegin(), composed.cend());
        }
        catch (const std::exception& e)
        {
            errors[screen] = e.what();
        }
    }
}

std::string ScreenPictures::GetError(Screen screen) const
{
    const auto found = errors.find(screen);
    return found == errors.cend() ? std::string() : found->second;
}

const ScreenPictures::Picture& ScreenPictures::Get(const std::string& name) const
{
    for (const auto& picture : pictures)
    {
        if (picture.name == name)
        {
            return picture;
        }
    }
    throw std::runtime_error("There is no picture " + name);
}

std::string ScreenPictures::GetPictureYaml(const std::string& name) const
{
    const Picture& p = Get(name);
    std::ostringstream out;
    out << "# graphics/pictures/" << p.name << ".yaml: " << p.about << ".\n"
        << "# Composed by liblandstalker at export; an edit is engine-only (an archive-only edit)\n"
        << "colours: slots       # each pixel a slot of the screen's RAM palette (0-63: the code's words, which the PNG's\n"
        << "                     #   palette only previews), or one of the picture's own colours (64-254, from its palette)\n"
        << "transparent: 0       # the pixel value drawn as transparent\n"
        << Field("fade_with: " + std::to_string(p.fade_with)) << "# the slot whose fade level tints the picture's own colours\n"
        << "pixel_scale: 1       # picture pixels per game pixel\n"
        << "origin: [0, 0]       # the point drawn at the picture's position, in game pixels\n";
    if (p.frame_count > 0)
    {
        out << Field("cell_width: " + std::to_string(p.cell_width)) << "# a frame's size: the frames are left to right\n"
            << "cell_height: " << p.cell_height << "\n"
            << "frame_count: " << p.frame_count << "\n";
    }
    return out.str();
}

std::string ScreenPictures::GetLayoutYaml() const
{
    const auto at = [this](const std::string& name)
    {
        const Picture& p = Get(name);
        return "{name: " + name + ", at: [" + std::to_string(p.x) + ", " + std::to_string(p.y) + "]}";
    };
    const auto placed = [this](const std::string& name) { return Get(name).placed; };
    const std::string frame = "  frame: [" + std::to_string(SCREEN_WIDTH) + ", " + std::to_string(SCREEN_HEIGHT) + "]\n";
    std::ostringstream out;
    out << "# screens/layout.yaml: where the engine draws each static screen (engine only: no ROM value; an edit stays an\n"
        << "# archive-only edit). The frame is the screen's own size in game pixels, centred in the window at the rooms' pixel\n"
        << "# size with black around it; positions are game pixels in the frame, exported from where the code puts each\n"
        << "# picture (the Mega Drive's H40 x V28 screen is " << SCREEN_WIDTH << " x " << SCREEN_HEIGHT << ")\n";
    if (Has(Screen::ISLAND_MAP))
    {
        out << "islandmap:\n" << frame
            << "  pictures: [" << at("IslandMap") << "]  # " << placed("IslandMap") << "\n"
            << "  sprites: {dots: MapDots, friday: MapFriday}  # the label is made at run time\n";
    }
    if (Has(Screen::LITHOGRAPH))
    {
        out << "lithograph:\n" << frame
            << "  pictures: [" << at("Lithograph") << "]  # " << placed("Lithograph") << "\n";
    }
    if (Has(Screen::STARTUP))
    {
        out << "sega:\n" << frame
            << "  pictures: [" << at("SegaLogo") << "]  # " << placed("SegaLogo") << "\n"
            << "climax:\n" << frame
            << "  pictures: [" << at("ClimaxLogo") << "]  # " << placed("ClimaxLogo") << "\n"
            << "title:\n" << frame
            << "  before: [" << at("TitleLogo") << "]  # " << placed("TitleLogo") << "\n"
            << "  after: [" << at("Title3") << "]  # " << placed("Title3") << ", from the swap\n";
    }
    return out.str();
}

} // namespace Landstalker
