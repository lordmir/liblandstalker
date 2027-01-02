#ifndef _SCREEN_RULES_H_
#define _SCREEN_RULES_H_

#include <landstalker/main/DataManager.h>
#include <landstalker/main/RomOffsets.h>
#include <landstalker/main/ScreenPictures.h>

#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace Landstalker {

class Rom;

// The static screens' rules (GraphicsData::GetScreenRules): the values the island map, lithograph,
// start-up and fade code keeps in its operands and tables, read by the code's shapes (each
// release's ROM or the disassembly's build, which must hold the code this library knows) and
// written back into the operands and tables only. Exported as screens/islandmap.yaml,
// lithograph.yaml, startup.yaml, fades.yaml and graphics/effects/SineTable.yaml.
class ScreenRules
{
public:
    enum class File
    {
        ISLAND_MAP,
        LITHOGRAPH,
        STARTUP,
        FADES,
        SINE
    };
    static const std::vector<File>& Files();
    // Its archive path, e.g. "screens/islandmap.yaml"
    static std::string ArchivePath(File file);

    using Values = std::map<std::string, int64_t>;
    // The operands' values of the shapes a release holds, by each shape's RomOffsets section label
    using ShapeValues = std::map<std::string, Values>;
    // StringData's island map locations: room -> (name, location); room $FFFF the terminator
    using Locations = std::map<uint16_t, std::pair<uint8_t, uint8_t>>;

    // Reading never fails the load: a file whose code isn't the code this library knows simply has
    // no rules, and GetError says why
    void RomLoad(const Rom& rom);
    void AsmLoad(const std::filesystem::path& asm_file, const std::filesystem::path& base);
    // The changed operands, each at its own address ("Label@XXXXXX"), and the sine table if it
    // changed. False if a changed file can't be written (its code isn't the code known).
    bool RomPrepareInject(const Rom& rom, PendingWrites& writes) const;
    // Rewrites the changed operands' text in the build's lines (shared if-lines are shared by the
    // builds that assemble them) and the sine table's file
    bool AsmSave(const std::filesystem::path& dir, const std::filesystem::path& asm_file, const std::filesystem::path& base) const;
    bool Modified() const;
    void Commit();

    bool Has(File file) const;
    // Why the file has no rules ("" if it has)
    std::string GetError(File file) const;

    // The file's YAML ("" if it has no rules). The island map's takes the locations table.
    std::string GetYaml(File file, const Locations& locations = {}) const;
    // Applies the file's YAML: false (the reason in error) if it doesn't parse, has a key missing,
    // unknown or twice, changes a read-only value or a fixed list's count, or a value its operand
    // can't hold. fades.yaml is read-only as a whole (until the room's fades use it). The island
    // map's locations go to locations (which must be given); its loading is the engine's only, checked
    // and not kept.
    bool ApplyYaml(File file, const std::string& yaml, Locations* locations = nullptr, std::string* error = nullptr);

    std::string GetIslandMapRulesYaml(const Locations& locations) const { return GetYaml(File::ISLAND_MAP, locations); }
    bool ApplyIslandMapRulesYaml(const std::string& yaml, Locations& locations, std::string* error = nullptr)
    {
        return ApplyYaml(File::ISLAND_MAP, yaml, &locations, error);
    }
    std::string GetLithographRulesYaml() const { return GetYaml(File::LITHOGRAPH); }
    bool ApplyLithographRulesYaml(const std::string& yaml, std::string* error = nullptr) { return ApplyYaml(File::LITHOGRAPH, yaml, nullptr, error); }
    std::string GetStartupRulesYaml() const { return GetYaml(File::STARTUP); }
    bool ApplyStartupRulesYaml(const std::string& yaml, std::string* error = nullptr) { return ApplyYaml(File::STARTUP, yaml, nullptr, error); }
    std::string GetScreenFadesYaml() const { return GetYaml(File::FADES); }
    bool ApplyScreenFadesYaml(const std::string& yaml, std::string* error = nullptr) { return ApplyYaml(File::FADES, yaml, nullptr, error); }
    std::string GetSineTableYaml() const { return GetYaml(File::SINE); }
    bool ApplySineTableYaml(const std::string& yaml, std::string* error = nullptr) { return ApplyYaml(File::SINE, yaml, nullptr, error); }

    // Test-facing: every shape's operand values (the VDP operands the YAML leaves out included), by
    // section label; and the sine table (signed words)
    const ShapeValues& GetShapeValues() const { return m_values; }
    const std::vector<int16_t>& GetSineTable() const { return m_sine; }
    // Where each operand's bytes are in the ROM, by "Section.operand" (the shapes the ROM holds)
    std::map<std::string, std::vector<std::pair<uint32_t, int>>> GetOperandBytes(const Rom& rom) const;
    // The values the picture composer takes from the code: each screen's, or why its pictures can't be
    // composed (ScreenPictures::Code::unknown): its own code isn't known, or the VDP's set-up, which
    // says where every screen's planes are
    ScreenPictures::Code GetPictureCode() const;

private:
    // Of every piece of the code that could be read, its file's others or not
    ShapeValues m_values;
    ShapeValues m_values_orig;
    std::vector<int16_t> m_sine;
    std::vector<int16_t> m_sine_orig;
    std::map<File, std::string> m_errors;
    std::string m_planes_error; // Why InitVDPRegs couldn't be read
    RomOffsets::Region m_region = RomOffsets::Region::US; // The release, whose loading the island map has
    bool m_loaded = false;
};

} // namespace Landstalker

#endif // _SCREEN_RULES_H_
