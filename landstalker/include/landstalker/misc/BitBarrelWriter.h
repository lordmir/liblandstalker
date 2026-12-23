#ifndef _BIT_BARREL_WRITER_H_
#define _BIT_BARREL_WRITER_H_

#include <landstalker/misc/BitBarrel.h>
#include <vector>

namespace Landstalker {

class BitBarrelWriter
{
public:
    BitBarrelWriter();

    template <class T>
    void Write(T value);
    void WriteBits(uint32_t value, size_t numBits);
    void AdvanceNextByte();
    void SetNextBit(bool value);
    size_t GetByteCount() const;
    std::vector<uint8_t>::const_iterator Begin() const;
    std::vector<uint8_t>::const_iterator End() const;

private:
    std::vector<uint8_t> m_buffer;
    int m_bitpos;
};


} // namespace Landstalker

#endif // _BIT_BARREL_WRITER_H_
