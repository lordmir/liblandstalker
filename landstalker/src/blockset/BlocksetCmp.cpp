#include <landstalker/blockset/BlocksetCmp.h>

#include <cstdint>
#include <cstdlib>
#include <cctype>
#include <cstring>
#include <iostream>
#include <iomanip>
#include <deque>
#include <vector>
#include <algorithm>
#include <iterator>
#include <sstream>
#include <string>
#include <cassert>
#include <stdexcept>
#include <landstalker/misc/BitBarrel.h>
#include <landstalker/misc/BitBarrelWriter.h>
#include <landstalker/blockset/Block.h>
#include <landstalker/tileset/TileAttributes.h>

namespace Landstalker {

template<class T, size_t N>
class TileQueue
{
public:
    TileQueue()
    : d(std::deque<T>(N,0))
    {
    }
    void push(int x)
    {
        d.push_front(static_cast<T>(x));
        d.erase(d.end() - 1);
    }
    void moveToFront(int x)
    {
        std::rotate(d.begin(), d.begin() + x, d.begin() + x + 1);
    }
    uint16_t front()
    {
        return d.front();
    }
    int find(const T& param)
    {
        typename std::deque<T>::const_iterator it;
        it = std::find(d.begin(), d.end(), param);
        if(it == d.end()) return -1;
        return static_cast<int>(it - d.begin());
    }
    template <class T1, size_t N1>
    friend std::ostream& operator<< (std::ostream& str, const TileQueue<T1, N1>& rhs);
private:
    std::deque<T> d;  
};

template<class T1, size_t N1>
static std::ostream& operator<< (std::ostream& str, const TileQueue<T1, N1>& rhs)
{
    std::copy (rhs.d.begin(), rhs.d.end(), std::ostream_iterator<uint16_t>(str, ":"));
    return str;
}

static unsigned int ilog2(unsigned int in)
{
    unsigned int ret = 0;

    while (in) {
        in >>= 1;
        ret++;
    }

    return ret;
}

// BitBarrel also serves unbounded streams elsewhere. Keep the length of this
// particular CBS stream alongside it and check every read, including mask runs.
class BlocksetReader
{
public:
    BlocksetReader(const uint8_t* src, size_t length) : bits(src), size(length) {}

    uint32_t readBits(size_t count)
    {
        if ((position + count + 7) / 8 > size)
            throw std::runtime_error("Truncated blockset");
        position += count;
        return bits.readBits(count);
    }

    bool getNextBit() { return readBits(1) != 0; }
    size_t bytesRead() const { return (position + 7) / 8; }

private:
    BitBarrel bits;
    size_t size;
    size_t position = 0;
};

static size_t getCompNumber(BlocksetReader& bb)
{
    unsigned exponent = 0;
    while (!bb.getNextBit())
    {
        if (++exponent > 15)
            throw std::runtime_error("Invalid blockset mask length");
    }
    return (1u << exponent) + bb.readBits(exponent) - 1;
}

static void writeCompNumber(BitBarrelWriter& bb, uint16_t val)
{
    uint16_t exp = static_cast<uint16_t>(ilog2(val) - 1);
    uint16_t i = exp;
    uint16_t num = val - (1 << exp);


    while (i--)
    {
        bb.WriteBits(0, 1);
    }
    bb.WriteBits(1, 1);

    if (exp)
    {
        bb.WriteBits(num, exp);
    }
}

static uint16_t decodeTile(TileQueue<uint16_t, 16>& tq, BlocksetReader& bb)
{
    if(bb.getNextBit())
    {
        uint8_t idx = static_cast<uint8_t>(bb.readBits(4));
        if(idx) tq.moveToFront(idx);
    }
    else
    {
        uint16_t val = static_cast<uint16_t>(bb.readBits(11));
        tq.push(val);
    }
    return tq.front();
}

static void decompressTiles(std::vector<Tile>& tiles, BlocksetReader& bb)
{
    TileQueue<uint16_t, 16> tq;
    std::vector<Tile>::iterator it;
    for(it = tiles.begin(); it != tiles.end(); it += 2)
    {
        uint16_t tile = decodeTile(tq, bb);
        it->SetIndex(tile);
        if(!bb.getNextBit())
        {
            (it + 1)->SetIndex(decodeTile(tq, bb));
        }
        else
        {
            if(it->Attributes().getAttribute(TileAttributes::Attribute::ATTR_HFLIP))
            {
                (it + 1)->SetIndex(tile - 1);
            }
            else
            {
                (it + 1)->SetIndex(tile + 1);
            }
        }
    }
}

static void maskTiles(std::vector<Tile>& tiles, const TileAttributes::Attribute& attr, BlocksetReader& bb)
{
    size_t pos = 0;
    bool first = true;
    bool set = false;
    do
    {
        const size_t count = getCompNumber(bb) + (first ? 0 : 1);
        if (count > tiles.size() - pos)
            throw std::runtime_error("Blockset attribute run exceeds tile count");
        if (set)
        {
            for (size_t i = 0; i < count; ++i)
                tiles[pos + i].Attributes().setAttribute(attr);
        }
        pos += count;
        first = false;
        set = !set;
    } while (pos < tiles.size());
}

uint16_t BlocksetCmp::Decode(const uint8_t* src, size_t length, Blockset& blocks)
{
    if (!src) throw std::runtime_error("Missing blockset data");
    BlocksetReader bb(src, length);
    std::vector<Tile> new_tiles;
    const uint16_t TOTAL = static_cast<uint16_t>(bb.readBits(16));
    
    new_tiles.resize(static_cast<std::size_t>(TOTAL) * 4);   
    blocks.reserve(blocks.size() + TOTAL);
    
    maskTiles(new_tiles, TileAttributes::Attribute::ATTR_PRIORITY, bb);
    maskTiles(new_tiles, TileAttributes::Attribute::ATTR_VFLIP, bb);
    maskTiles(new_tiles, TileAttributes::Attribute::ATTR_HFLIP, bb);
    
    decompressTiles(new_tiles, bb);
    
    if (bb.bytesRead() > UINT16_MAX)
        throw std::runtime_error("Compressed blockset exceeds 65535 bytes");
    std::vector<Tile>::const_iterator it;

    for(it = new_tiles.begin(); it != new_tiles.end(); it+=4)
    {
        blocks.push_back(MapBlock(it, it+4));
    }

    return static_cast<uint16_t>(bb.bytesRead());
}

static void SetMask(const Blockset& blocks, const TileAttributes::Attribute& attr, BitBarrelWriter& cbs)
{
    bool attr_set = false;
    uint16_t count = 0;
    for (const auto& block : blocks)
    {
        for (size_t t = 0; t < 4; ++t)
        {
            if (block.GetTile(t).Attributes().getAttribute(attr) == attr_set)
            {
                count++;
            }
            else
            {
                attr_set = !attr_set;
                writeCompNumber(cbs, ++count);
                count = 0;
            }
        }
    }
    writeCompNumber(cbs, ++count);
}

static void EncodeTile(TileQueue<uint16_t, 16>& tq, uint16_t tileval, BitBarrelWriter& cbs)
{
    int tq_idx = tq.find(tileval);
    if (tq_idx == -1)
    {
        cbs.WriteBits(tileval, 12);
        tq.push(tileval);
    }
    else
    {
        cbs.WriteBits(1, 1);
        cbs.WriteBits(tq_idx, 4);
        if (tq_idx) tq.moveToFront(tq_idx);
    }
}

static void CompressTiles(const Blockset& blocks, BitBarrelWriter& cbs)
{
    TileQueue<uint16_t, 16> tq;
    for (const auto& block : blocks)
    {
        for (size_t i = 0; i < 4; i += 2)
        {
            uint16_t next = block.GetTile(i).GetIndex();
            EncodeTile(tq, next, cbs);
            if (block.GetTile(i).Attributes().getAttribute(TileAttributes::Attribute::ATTR_HFLIP))
            {
                next--;
            }
            else
            {
                next++;
            }

            if (block.GetTile(i + 1).GetIndex() == next)
            {
                cbs.WriteBits(1, 1);
            }
            else
            {
                cbs.WriteBits(0, 1);
                EncodeTile(tq, block.GetTile(i + 1).GetIndex(), cbs);
            }
        }
    }
}

uint16_t BlocksetCmp::Encode(const Blockset& blocks, uint8_t* dst, size_t bufsize)
{
    // A single mask run can span all four tiles of every block, plus one.
    if (blocks.size() > (UINT16_MAX - 1) / 4)
        throw std::runtime_error("Too many blocks for CBS mask encoding");
    BitBarrelWriter cbs;
    // STEP 1: Write out total blocks
    cbs.Write<uint16_t>(static_cast<uint16_t>(blocks.size()));
    // STEP 2: Calculate mask for PRIORITY
    SetMask(blocks, TileAttributes::Attribute::ATTR_PRIORITY, cbs);
    // STEP 3: Calculate mask for VFLIP
    SetMask(blocks, TileAttributes::Attribute::ATTR_VFLIP, cbs);
    // STEP 4: Calculate mask for HFLIP
    SetMask(blocks, TileAttributes::Attribute::ATTR_HFLIP, cbs);
    // STEP 5: Encode tile values
    CompressTiles(blocks, cbs);
    // Done!
    if (dst && cbs.GetByteCount() <= bufsize && cbs.GetByteCount() <= UINT16_MAX)
    {
        std::copy(cbs.Begin(), cbs.End(), dst);
    }
    else
    {
        throw std::runtime_error("Output buffer not large enough to hold result.");
    }
    return static_cast<uint16_t>(cbs.GetByteCount());
}

std::string BlocksetCmp::ToCsv(const Blockset &blocks)
{
    std::ostringstream ss;
    for (size_t b = 0; b < blocks.size(); ++b)
    {
        const auto& block = blocks[b];
        for (size_t t = 0; t < MapBlock::GetBlockSize(); ++t)
        {
            const auto& tile = block.GetTile(t);
            std::ostringstream tile_ss;
            tile_ss << std::hex << std::setw(4) << std::setfill('0') << tile.GetIndex();
            if (tile.Attributes().getAttribute(TileAttributes::Attribute::ATTR_HFLIP))
            {
                tile_ss << "H";
            }
            if (tile.Attributes().getAttribute(TileAttributes::Attribute::ATTR_VFLIP))
            {
                tile_ss << "V";
            }
            if (tile.Attributes().getAttribute(TileAttributes::Attribute::ATTR_PRIORITY))
            {
                tile_ss << "P";
            }
            ss << std::setw(7) << std::setfill(' ') << std::right << tile_ss.str();
            if (t < 3)
            {
                ss << ",";
            }
        }
        if (b < blocks.size() - 1)
        {
            ss << "\n";
        }
    }
    return ss.str();
}

namespace
{
    // Reads the H/V/P flags, and any spaces among them, at tile_str[pos...], returning where they end
    std::size_t ReadTileFlags(const std::string& tile_str, std::size_t pos, TileAttributes& attrs)
    {
        for (; pos < tile_str.size(); ++pos)
        {
            switch (tile_str[pos])
            {
            case ' ':
            case '\t':
                break;
            case 'H':
            case 'h':
                attrs.setAttribute(TileAttributes::Attribute::ATTR_HFLIP);
                break;
            case 'V':
            case 'v':
                attrs.setAttribute(TileAttributes::Attribute::ATTR_VFLIP);
                break;
            case 'P':
            case 'p':
                attrs.setAttribute(TileAttributes::Attribute::ATTR_PRIORITY);
                break;
            default:
                return pos;
            }
        }
        return pos;
    }

    std::string Trim(const std::string& str)
    {
        const auto begin = str.find_first_not_of(" \t\r");
        if (begin == std::string::npos)
        {
            return {};
        }
        return str.substr(begin, str.find_last_not_of(" \t\r") - begin + 1);
    }
}

Blockset BlocksetCmp::FromCsv(const std::string &csv_data)
{
    // Each cell is a tile index in hex, with H, V and/or P (flip and priority) flags. ToCsv writes
    // the flags after the index (e.g. "006fH"); older files had them before it ("H006f"), so both
    // are accepted.
    std::istringstream ss(csv_data);
    std::string line;
    Blockset blocks;
    std::size_t line_number = 0;
    while (std::getline(ss, line))
    {
        ++line_number;
        if (Trim(line).empty())
        {
            continue;
        }
        std::istringstream line_ss(line);
        std::string cell;
        std::vector<Tile> tiles;
        while (std::getline(line_ss, cell, ','))
        {
            const std::string tile_str = Trim(cell);
            TileAttributes attrs;
            const std::size_t digits_begin = ReadTileFlags(tile_str, 0, attrs);
            std::size_t digits_end = digits_begin;
            unsigned long index = 0;
            while (digits_end < tile_str.size() && std::isxdigit(static_cast<unsigned char>(tile_str[digits_end])))
            {
                // Stop growing past the limit, so any number of digits is safe
                const char c = tile_str[digits_end];
                const unsigned long digit = c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10;
                index = std::min(index * 16 + digit, 0x800UL);
                ++digits_end;
            }
            const std::size_t flags_end = ReadTileFlags(tile_str, digits_end, attrs);
            if (digits_end == digits_begin || flags_end != tile_str.size())
            {
                throw std::runtime_error("Line " + std::to_string(line_number) + " of the blockset CSV data has a tile that isn't "
                    "a hex tile index with optional H, V and P flags: \"" + tile_str + "\"");
            }
            if (index > 0x7FF)
            {
                throw std::runtime_error("Line " + std::to_string(line_number) + " of the blockset CSV data has a tile index over 7FF: \"" +
                    tile_str + "\"");
            }
            tiles.push_back(Tile(attrs, static_cast<uint16_t>(index)));
        }
        if (tiles.size() != MapBlock::GetBlockSize())
        {
            throw std::runtime_error("Line " + std::to_string(line_number) + " of the blockset CSV data has " +
                std::to_string(tiles.size()) + " tiles: a block needs " + std::to_string(MapBlock::GetBlockSize()));
        }
        blocks.push_back(MapBlock(tiles.begin(), tiles.end()));
    }
    return blocks;
}

} // namespace Landstalker
