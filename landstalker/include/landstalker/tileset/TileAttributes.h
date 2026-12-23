#ifndef _TILE_ATTRIBUTES_H_
#define _TILE_ATTRIBUTES_H_

namespace Landstalker {

class TileAttributes
{
public:
    TileAttributes();
    TileAttributes(bool hflip, bool vflip, bool priority);
    
    enum class Attribute {ATTR_HFLIP, ATTR_VFLIP, ATTR_PRIORITY};

    void setAttribute(const Attribute& attr);
    void clearAttribute(const Attribute& attr);
    bool toggleAttribute(const Attribute& attr);
    bool getAttribute(const Attribute& attr) const;
    
private:
    bool hflip_;
    bool vflip_;
    bool priority_;
};

} // namespace Landstalker

#endif // _TILE_ATTRIBUTES_H_
