#pragma once

#include <landstalker/main/AssetExport.h>
#include <set>

namespace Landstalker
{
// Container-independent project overlay. Import into a fresh base project and
// discard that project on failure. Never read or execute files outside the map.
class AssetImport
{
public:
    using Files = std::map<std::string, std::vector<uint8_t>>;
    explicit AssetImport(Files files);
    const std::string& Region() const { return region; }
    const std::set<std::string>& Preserved() const { return preserved; }
    void Apply(const std::shared_ptr<GameData>& game, const Rom* rom);
    bool Modified(const AssetExport& current) const;
    // Produce a new snapshot without marking it saved until the ZIP is committed.
    Files Capture(const AssetExport& current) const;
    void Write(const Files& snapshot, const AssetExport::FileSink& sink) const;
    void Saved(Files snapshot);

private:
    Files original, initial, saved;
    std::string region, language;
    std::set<std::string> preserved;
};
}
