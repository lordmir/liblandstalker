#include <gtest/gtest.h>
#include <landstalker/blockset/BlocksetCmp.h>

using namespace Landstalker;

TEST(BlocksetCmpTest, TruncatedStreamsLeaveDestinationIntact)
{
    Blockset input(8);
    for (size_t i = 0; i < input.size(); ++i)
        for (size_t t = 0; t < 4; ++t)
            input[i].SetTile(t, Tile(static_cast<uint16_t>((i << 11) | (i * 4 + t) | (t == 1 ? 0x8000 : 0))));
    uint8_t bytes[256];
    const auto size = BlocksetCmp::Encode(input, bytes, sizeof(bytes));
    Blockset result;
    for (size_t n = 0; n < size; ++n)
    {
        EXPECT_THROW(BlocksetCmp::Decode(bytes, n, result), std::runtime_error) << n;
        EXPECT_TRUE(result.empty());
    }
    EXPECT_EQ(size, BlocksetCmp::Decode(bytes, size, result));
    EXPECT_EQ(input, result);
}

TEST(BlocksetCmpTest, RejectsInvalidMaskRuns)
{
    Blockset result;
    const uint8_t oversized[] = {0, 1, 0x30}; // first run covers five of four tiles
    const uint8_t unterminated[] = {0, 1, 0, 0, 0};
    EXPECT_THROW(BlocksetCmp::Decode(oversized, sizeof(oversized), result), std::runtime_error);
    EXPECT_THROW(BlocksetCmp::Decode(unterminated, sizeof(unterminated), result), std::runtime_error);
    EXPECT_TRUE(result.empty());
}
