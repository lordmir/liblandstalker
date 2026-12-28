#include <gtest/gtest.h>
#include <landstalker/main/GameData.h>
#include <landstalker/main/ImageBuffer.h>
#include <cstdlib>

using namespace Landstalker;
using Compression = Tilemap2D::Compression;

TEST(Tilemap2DTest, CsvPreservesBaseOffsetsAndAttributes)
{
	Tilemap2D map(2, 1, 0x100);
	map.SetTile(Tile(0x9801), 0, 0);
	map.SetLeft(3);
	map.SetTop(4);
	map.SetCompression(Compression::LZ77);
	const auto copy = Tilemap2D::FromCsv(map.ToCsv());
	EXPECT_EQ(copy, map);
	EXPECT_EQ(copy.GetBase(), 0x100u);
	EXPECT_EQ(copy.GetCompression(), Compression::LZ77);
	EXPECT_EQ(copy.GetTile(0, 0).GetTileValue(), 0x9801);
}

TEST(Tilemap2DTest, RejectsInvalidCsv)
{
	for (const char* csv : {"", "1,2,3\n1", "3,0,0,0\n1", "1,0,256,0\n1", "1,0,0,0\n1,2\n3",
	                       "1,0,0,0\n1,2,", "1,0,0,0\n10000", "1,0,0,0\n1oops", "1,0,0,0\n-1"})
	{
		EXPECT_THROW(Tilemap2D::FromCsv(csv), std::exception) << csv;
	}
}

TEST(Tilemap2DTest, FailedImportLeavesMapIntact)
{
	Tilemap2D map(3, 2, 0x100);
	map.SetTile(Tile(0x9123), 1, 1);
	const auto before = map.ToCsv();
	EXPECT_EQ(map.Open(ByteVector{1,2}, 5, 3, Compression::NONE, 5), 0u);
	EXPECT_EQ(map.Open(ByteVector{1,1,4,0,0,0x40,0}, Compression::RLE), 0u);
	EXPECT_EQ(map.Open(ByteVector{1,1,4,0,0,7,255}, Compression::RLE), 0u);
	EXPECT_EQ(map.Open(ByteVector{0,0,1}, Compression::LZ77), 0u);
	EXPECT_EQ(map.Open(ByteVector{0xFF}, Compression::LZ77), 0u);
	EXPECT_EQ(map.ToCsv(), before);
}

TEST(Tilemap2DTest, RleRunBoundariesAndEndMarkerTile)
{
	for (int height : {1, 205, 255})
	{
		Tilemap2D map(5, height);
		map.SetCompression(Compression::RLE);
		map.SetTile(Tile(0x7FF), 3, 0);
		ByteVector data;
		ASSERT_TRUE(map.GetBits(data, Compression::RLE));
		Tilemap2D copy;
		ASSERT_EQ(copy.Open(data, Compression::RLE), data.size());
		EXPECT_EQ(copy, map);
		for (size_t i = 0; i < data.size(); ++i)
			EXPECT_EQ(copy.Open(ByteVector(data.begin(), data.begin() + i), Compression::RLE), 0u);
	}
}

TEST(Tilemap2DTest, InsertUsesRelativeTileAndInvalidPositionsAreIgnored)
{
	Tilemap2D map(2, 2, 0x100);
	const Tile tile(0x9805);
	map.InsertRow(2, tile);
	map.InsertColumn(0, tile);
	map.InsertColumn(-1);
	map.DeleteRow(3);
	EXPECT_EQ(map.GetWidth(), 3u);
	EXPECT_EQ(map.GetHeight(), 3u);
	EXPECT_EQ(map.GetTile(2, 2), tile);
	EXPECT_EQ(map.GetTile(0, 0), tile);
}

TEST(Tilemap2DTest, NonSquareTileMustFitBuffer)
{
	Tileset tiles(ByteVector(64, 0x11), false, 8, 16, 4);
	ImageBuffer image(8, 16);
	image.InsertTile(0, 1, 0, Tile(), tiles);
	EXPECT_EQ(image.GetPixels().back(), 0);
	image.InsertTile(0, 0, 0, Tile(), tiles);
	EXPECT_EQ(image.GetPixels().back(), 1);
	image.ClearTile(0, 1, tiles);
	EXPECT_EQ(image.GetPixels().back(), 1);
	image.ClearTile(0, 0, tiles);
	EXPECT_EQ(image.GetPixels().back(), 0);
}

TEST(Tilemap2DTest, OversizeMapsCannotBeCompressed)
{
	Tilemap2D map(256, 1);
	ByteVector bytes;
	EXPECT_FALSE(map.GetBits(bytes, Compression::RLE));
	EXPECT_FALSE(map.GetBits(bytes, Compression::LZ77));
	EXPECT_TRUE(map.GetBits(bytes, Compression::NONE));
	EXPECT_EQ(bytes.size(), 512u);
}

TEST(Tilemap2DTest, RomMapsRoundTrip)
{
	const auto path = std::getenv("LANDSTALKER_ROM_PATH");
	if (!path || !*path) GTEST_SKIP();
	GameData game;
	ASSERT_TRUE(game.Open(Rom(path)));
	ASSERT_FALSE(game.GetAllTilemaps().empty());
	for (const auto& [name, entry] : game.GetAllTilemaps())
	{
		SCOPED_TRACE(name);
		const auto map = entry->GetData();
		ASSERT_GT(map->GetWidth(), 0u);
		ASSERT_GT(map->GetHeight(), 0u);
		EXPECT_EQ(Tilemap2D::FromCsv(map->ToCsv()), *map);
		ByteVector bytes;
		ASSERT_TRUE(map->GetBits(bytes, map->GetCompression()));
		Tilemap2D copy;
		ASSERT_EQ(copy.Open(bytes, map->GetWidth(), map->GetHeight(), map->GetCompression(), map->GetBase()), bytes.size());
		EXPECT_EQ(copy, *map);
	}
}
