#ifndef _TILEMAP_H_
#define _TILEMAP_H_

#include <cstdint>
#include <memory>

#include <landstalker/tileset/Tileset.h>
#include <landstalker/palettes/Palette.h>
#include <landstalker/main/ImageBuffer.h>
#include <landstalker/misc/Point.h>

namespace Landstalker {

struct TilePoint
{
	std::size_t x;
	std::size_t y;
};

class Tilemap
{
public:
	Tilemap(std::size_t width, std::size_t height, std::size_t tile_width, std::size_t tile_height, std::size_t left = 0, std::size_t top = 0, uint8_t palette = 0);
	Tilemap() = delete;
	virtual ~Tilemap() = default;
	virtual bool operator==(const Tilemap& rhs);
	std::size_t GetWidth() const;
	std::size_t GetHeight() const;
	std::size_t GetLeft() const;
	std::size_t GetTop() const;
	std::size_t GetTileWidth() const;
	std::size_t GetTileHeight() const;
	void SetLeft(std::size_t new_left);
	void SetTop(std::size_t new_top);
	void Resize(std::size_t new_width, std::size_t new_height);
	uint8_t GetPalette() const;
	void SetPalette(uint8_t palette);
	uint16_t GetTileValue(const TilePoint& point) const;
	void SetTileValue(const TilePoint& point, uint16_t index);
	void Fill(uint16_t base, uint16_t increment = 0, int limit = -1);
	void Copy(const uint8_t* src, uint16_t base = 0);
	void Copy(std::vector<uint16_t>::const_iterator begin, std::vector<uint16_t>::const_iterator end);
	void Clear();
	bool IsXYPointValid(const Point& point) const;
	bool WriteBinaryFile(const std::string& filename, bool include_dimensions);
	bool WriteCSVFile(const std::string& filename);
	bool ReadBinaryFile(const std::string& filename, bool dimensions_included);
	bool ReadCSVFile(const std::string& filename);

	virtual TilePoint XYToTilePoint(const Point& point) const = 0;
	virtual Point ToXYPoint(const TilePoint& point) const = 0;
	virtual void Draw(ImageBuffer& imgbuf) const = 0;
	virtual std::size_t GetWidthInTiles() const = 0;
	virtual std::size_t GetHeightInTiles() const = 0;
	virtual std::size_t GetBitmapWidth() const;
	virtual std::size_t GetBitmapHeight() const;
protected:
	const std::size_t TILE_WIDTH;
	const std::size_t TILE_HEIGHT;
	std::vector<uint16_t> m_tilevals;

private:
	std::size_t m_width;
	std::size_t m_height;
	std::size_t m_left;
	std::size_t m_top;
	uint8_t m_palette;
};

} // namespace Landstalker

#endif // _TILEMAP_H_