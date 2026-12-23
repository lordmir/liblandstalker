#ifndef _IMAGE_BUFFER_H_
#define _IMAGE_BUFFER_H_

#include <vector>
#include <memory>
#include <optional>

#include <landstalker/tileset/Tile.h>
#include <landstalker/tileset/Tileset.h>
#include <landstalker/palettes/Palette.h>
#include <landstalker/blockset/Block.h>
#include <landstalker/sprites/SpriteFrame.h>
#include <landstalker/2d_maps/Tilemap2DRLE.h>
#include <landstalker/3d_maps/Tilemap3D.h>
#include <landstalker/3d_maps/TileSwaps.h>
#include <landstalker/3d_maps/Doors.h>

namespace Landstalker {

class ImageBuffer
{
public:
	enum class BlockMode
	{
		NORMAL,
		PRIORITY_ONLY,
		NO_PRIORITY_ONLY
	};
	// A colour-indexed PNG decoded to one palette index per pixel, row-major.
	struct IndexedImage
	{
		std::size_t width = 0;
		std::size_t height = 0;
		std::vector<uint8_t> pixels;    // valid only when `indexed`
		std::vector<uint32_t> palette;  // PLTE entries as 0x00RRGGBB, one per slot (indexed only)
		bool ok = false;                // the file decoded as a PNG
		bool indexed = false;           // and it was a colour-indexed (palette) image
		int max_index = -1;             // largest palette index used (indexed images only)
	};
	// Decodes an indexed PNG. `ok` is false when the file could not be read as a PNG at all;
	// `indexed` is false when it decoded but is not a palette image (`pixels` then left empty).
	static IndexedImage ReadIndexedPNG(const std::string& filename);

	ImageBuffer();
	ImageBuffer(std::size_t width, std::size_t height);
	virtual ~ImageBuffer() = default;
	void Clear();
	void Clear(uint8_t colour);
	void Resize(std::size_t width, std::size_t height);
	void PutPixel(std::size_t x, std::size_t y, uint8_t colour);
	void InsertTile(int x, int y, uint8_t palette_index, const Tile& tile, const Tileset& tileset, bool use_alpha = true, BlockMode mode = BlockMode::NORMAL);
	void ClearTile(int x, int y, const Tileset& ts);
	void ClearBlock(int x, int y, const Blockset& bs, const Tileset& ts);
	void InsertSprite(int x, int y, uint8_t palette_index, const SpriteFrame& frame, bool hflip = false);
	void InsertMap(int x, int y, uint8_t palette_index, const Tilemap2D& map, const Tileset& tileset);
	void Insert3DMapLayer(int x, int y, uint8_t palette_index, Tilemap3D::Layer layer,
		const std::shared_ptr<const Tilemap3D> map, const std::shared_ptr<const Tileset> tileset,
		const std::shared_ptr<const std::vector<MapBlock>> blockset, bool offset = true,
		std::optional<std::vector<TileSwap>> swaps = std::nullopt, std::optional<std::vector<Door>> doors = std::nullopt, BlockMode mode = BlockMode::NORMAL);
	bool WritePNG(const std::string& filename, const std::vector<std::shared_ptr<Palette>>& pals, bool use_alpha = true);
	void InsertBlock(std::size_t x, std::size_t y, uint8_t palette_index, const MapBlock& block, const Tileset& tileset, BlockMode mode = BlockMode::NORMAL);
	const std::vector<uint8_t>& GetRGB(const std::vector<std::shared_ptr<Palette>>& pals) const;
	const std::vector<uint8_t>& GetAlpha(const std::vector<std::shared_ptr<Palette>>& pals, uint8_t low_pri_max_opacity = 0xFF, uint8_t high_pri_max_opacity = 0xFF) const;
	const std::vector<uint8_t>& GetPixels() const;
	std::size_t GetHeight() const;
	std::size_t GetWidth() const;
private:
	std::size_t m_width;
	std::size_t m_height;
	std::vector<uint8_t> m_pixels;
	std::vector<uint8_t> m_priority;
	mutable std::vector<uint8_t> m_rgb;
	mutable std::vector<uint8_t> m_rgba;
	mutable std::vector<uint8_t> m_alpha;
	//mutable wxImage m_img;
};

} // namespace Landstalker

#endif // _IMAGE_BUFFER_H_
