#ifndef _BLOCKSET_CMP_H_
#define _BLOCKSET_CMP_H_

#include <cstdint>
#include <vector>
#include <landstalker/blockset/Block.h>

namespace Landstalker {

class BlocksetCmp
{
public:
    static uint16_t Decode(const uint8_t* src, size_t length, Blockset& blocks);
    static uint16_t Encode(const Blockset& blocks, uint8_t* dst, size_t bufsize);
    static std::string ToCsv(const Blockset& blocks);
    static Blockset FromCsv(const std::string& csv_data);
private:
    BlocksetCmp();
};

} // namespace Landstalker

#endif // _BLOCKSET_CMP_H_
