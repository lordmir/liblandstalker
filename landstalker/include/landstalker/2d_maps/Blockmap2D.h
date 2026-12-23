#ifndef _BLOCKMAP_2D_H_
#define _BLOCKMAP_2D_H_

#include <vector>
#include <landstalker/tileset/Tile.h>
#include <landstalker/2d_maps/Tilemap.h>
#include <landstalker/blockset/Block.h>

namespace Landstalker {

class Blockmap2D : public Tilemap
{
public:
	Blockmap2D(std::size_t width, std::size_t height, std::size_t tile_width, std::size_t tile_height, std::size_t left, std::size_t top, uint8_t palette);
	virtual ~Blockmap2D() = default;
	virtual TilePoint XYToTilePoint(const Point& point) const;
	virtual Point ToXYPoint(const TilePoint& point) const;
	virtual void Draw(ImageBuffer& imgbuf) const;
	void SetTileset(std::shared_ptr<const Tileset> tileset);
	std::shared_ptr<const Tileset> GetTileset() const;
	void SetBlockset(BlocksetPtr blockset);
	std::shared_ptr<std::vector<MapBlock>> GetBlockset();
	std::shared_ptr<const std::vector<MapBlock>> GetBlockset() const;
	const MapBlock& GetBigTile(const TilePoint& point) const;
	std::size_t GetBlockWidth() const;
	std::size_t GetBlockHeight() const;
	virtual std::size_t GetWidthInTiles() const;
	virtual std::size_t GetHeightInTiles() const;
private:
	std::shared_ptr<const Tileset> m_tileset;
	BlocksetPtr m_blockset;
};

} // namespace Landstalker

#endif // _BLOCKMAP_2D_H_