#ifndef _LZ77_H_
#define _LZ77_H_

#include <cstdlib>
#include <cstdint>
#include <vector>
#include <cstddef>

namespace Landstalker {

class LZ77
{
public:
    static std::size_t Decode(const uint8_t* inbuf, std::size_t bufsize, uint8_t* outbuf, std::size_t& elen);
    // As above, but checked: throws std::runtime_error rather than write more than outsize
    // bytes, read past the end of the input, or copy from before outbuf further back than
    // history bytes (the output already in the buffer ahead of outbuf).
    static std::size_t Decode(const uint8_t* inbuf, std::size_t bufsize, uint8_t* outbuf, std::size_t outsize,
        std::size_t& elen, std::size_t history);
    static std::size_t Encode(const uint8_t* inbuf, std::size_t bufsize, uint8_t* outbuf);
private:
    static constexpr std::size_t UNCHECKED = static_cast<std::size_t>(-1);
    LZ77();

};

} // namespace Landstalker

#endif // _LZ77_H_
