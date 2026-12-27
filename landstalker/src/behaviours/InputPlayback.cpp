#include <landstalker/behaviours/InputPlayback.h>

#include <yaml-cpp/yaml.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdio>
#include <set>
#include <sstream>
#include <stdexcept>

namespace Landstalker {
namespace InputPlayback {

namespace {

// In the order the YAML lists them
const std::array<std::pair<const char*, uint8_t>, 7> BUTTONS = {{
    {"up", BUTTON_UP}, {"down", BUTTON_DOWN}, {"left", BUTTON_LEFT}, {"right", BUTTON_RIGHT},
    {"a", BUTTON_A}, {"b", BUTTON_B}, {"c", BUTTON_C},
}};

std::string Hex(int value)
{
    char text[8];
    std::snprintf(text, sizeof(text), "$%02X", value & 0xFF);
    return text;
}

std::string Where(const YAML::Node& node, const std::string& what)
{
    const auto mark = node.Mark();
    return mark.line >= 0 ? "line " + std::to_string(mark.line + 1) + ": " + what : what;
}

void RequireKeys(const YAML::Node& node, const std::string& where, const std::vector<std::string>& required,
    const std::vector<std::string>& optional = {})
{
    if (!node || !node.IsMap())
    {
        throw std::runtime_error(Where(node, where + " must be a map"));
    }
    std::set<std::string> seen;
    for (const auto& entry : node)
    {
        const auto key = entry.first.as<std::string>();
        if (std::find(required.cbegin(), required.cend(), key) == required.cend() &&
            std::find(optional.cbegin(), optional.cend(), key) == optional.cend())
        {
            throw std::runtime_error(Where(entry.first, where + " has an unknown key '" + key + "'"));
        }
        if (!seen.insert(key).second)
        {
            throw std::runtime_error(Where(entry.first, where + " has '" + key + "' twice"));
        }
    }
    for (const auto& key : required)
    {
        if (!node[key])
        {
            throw std::runtime_error(Where(node, where + " lacks '" + key + "'"));
        }
    }
}

int ReadNumber(const YAML::Node& node, const std::string& where, int max)
{
    long long value = -1;
    try
    {
        if (node && node.IsScalar())
        {
            // Decimal, or hex after 0x: no sign, no octal (a leading 0 is decimal's), nothing after
            const std::string text = node.as<std::string>();
            const bool hex = text.size() > 2 && text[0] == '0' && (text[1] == 'x' || text[1] == 'X');
            const char* first = text.data() + (hex ? 2 : 0);
            const char* last = text.data() + text.size();
            long long read = -1;
            const auto [end, error] = std::from_chars(first, last, read, hex ? 16 : 10);
            if (first != last && *first != '-' && error == std::errc() && end == last)
            {
                value = read;
            }
        }
    }
    catch (const std::exception&)
    {
        value = -1;
    }
    if (value < 0 || value > max)
    {
        throw std::runtime_error(Where(node, where + " must be a number from 0 to " + std::to_string(max)));
    }
    return static_cast<int>(value);
}

const std::array<const char*, 4> WAYS = {"ne", "se", "sw", "nw"};

std::array<uint8_t*, 4> WayFields(Uses::Ways& w)
{
    return {&w.ne, &w.se, &w.sw, &w.nw};
}

std::array<uint8_t, 4> WayValues(const Uses::Ways& w)
{
    return {w.ne, w.se, w.sw, w.nw};
}

} // namespace

Table FromBytes(const std::vector<uint8_t>& bytes)
{
    Table table;
    std::size_t at = 0;
    while (at < bytes.size())
    {
        const std::size_t index = table.sequences.size();
        const std::string where = "the input playback table's sequence " + std::to_string(index) + " (byte " + std::to_string(at) + ")";
        // Where PlaybackInput's seek stops: the next $80 byte, whatever its place in a pair
        const auto end = std::find(bytes.cbegin() + static_cast<std::ptrdiff_t>(at), bytes.cend(), END);
        if (end == bytes.cend())
        {
            throw std::runtime_error("the input playback table has bytes after its last $80 (from byte " + std::to_string(at) + ")");
        }
        const std::size_t stop = static_cast<std::size_t>(end - bytes.cbegin());
        Sequence sequence;
        std::size_t pos = at;
        if (pos == stop)
        {
            throw std::runtime_error(where + " is empty: PlaybackInput would load its $80 as buttons");
        }
        while (pos < stop)
        {
            if (pos + 1 >= stop)
            {
                throw std::runtime_error(where + " ends in half a step: byte " + std::to_string(pos) + " has no timer before the $80");
            }
            const Step step{bytes[pos], bytes[pos + 1]};
            if ((step.buttons & BUTTON_START) != 0)
            {
                throw std::runtime_error(where + ": step " + std::to_string(sequence.steps.size() + 1) + "'s buttons " + Hex(step.buttons) +
                    (sequence.steps.empty() ? " hold START, which no step can" : " would end the sequence before its $80"));
            }
            if (step.timer == 0 || step.timer == 0xFF)
            {
                throw std::runtime_error(where + ": step " + std::to_string(sequence.steps.size() + 1) + "'s timer is " + Hex(step.timer) +
                    ", which isn't a step's (1-253, or $FE to hold)");
            }
            sequence.steps.push_back(step);
            pos += 2;
            if (step.IsHold() && pos < stop)
            {
                throw std::runtime_error(where + " has steps after its hold (step " + std::to_string(sequence.steps.size()) + "), which no frame reads");
            }
        }
        table.sequences.push_back(std::move(sequence));
        at = stop + 1;
    }
    return table;
}

std::vector<uint8_t> ToBytes(const Table& table)
{
    std::vector<uint8_t> bytes;
    for (const auto& sequence : table.sequences)
    {
        for (const auto& step : sequence.steps)
        {
            bytes.push_back(step.buttons);
            bytes.push_back(step.timer);
        }
        bytes.push_back(END);
    }
    return bytes;
}

std::optional<std::string> Validate(const Table& table, bool rom)
{
    if (table.sequences.empty())
    {
        return std::string("the input playback table has no sequences");
    }
    for (std::size_t k = 0; k < table.sequences.size(); ++k)
    {
        const auto& steps = table.sequences[k].steps;
        const std::string where = "input playback sequence " + std::to_string(k);
        if (steps.empty())
        {
            return where + " has no steps (PlaybackInput would load its end as buttons)";
        }
        for (std::size_t s = 0; s < steps.size(); ++s)
        {
            const auto& step = steps[s];
            const std::string at = where + " step " + std::to_string(s + 1);
            if ((step.buttons & BUTTON_START) != 0)
            {
                return at + " holds START (buttons " + Hex(step.buttons) + "), which ends a sequence";
            }
            if (step.timer == 0 || step.timer == 0xFF)
            {
                return at + "'s frames are " + std::to_string(step.timer) + ": they must be 1-253, or a hold";
            }
            if (step.IsHold() && s + 1 != steps.size())
            {
                return at + " is a hold, and steps follow it, which no frame reads";
            }
            if (rom && step.timer == END)
            {
                return at + "'s frames are 128 ($80), which PlaybackInput's byte-wise seek would take for the sequence's end: the ROM's table can't hold it";
            }
        }
    }
    return std::nullopt;
}

std::vector<std::string> ButtonNames(uint8_t buttons)
{
    std::vector<std::string> names;
    for (const auto& [name, bit] : BUTTONS)
    {
        if ((buttons & bit) != 0)
        {
            names.emplace_back(name);
        }
    }
    return names;
}

std::optional<uint8_t> ButtonBit(const std::string& name)
{
    for (const auto& [n, bit] : BUTTONS)
    {
        if (name == n)
        {
            return bit;
        }
    }
    return std::nullopt;
}

std::vector<std::pair<std::string, int>> UseList(const Uses& uses, bool sequences_only)
{
    std::vector<std::pair<std::string, int>> list;
    const auto ways = [&](const std::string& key, const Uses::Ways& w)
    {
        const auto values = WayValues(w);
        for (std::size_t i = 0; i < WAYS.size(); ++i)
        {
            list.emplace_back(key + "." + WAYS[i], values[i]);
        }
    };
    ways("doors", uses.doors);
    if (!sequences_only)
    {
        list.emplace_back("door_warp_timer", uses.door_warp_timer);
    }
    ways("ice", uses.ice);
    ways("recoil", uses.recoil);
    list.emplace_back("death", uses.death);
    list.emplace_back("enemy_stun.gola", uses.enemy_stun.gola);
    list.emplace_back("enemy_stun.stone_warrior", uses.enemy_stun.stone_warrior);
    list.emplace_back("lock", uses.lock);
    list.emplace_back("rescue_lock", uses.rescue_lock);
    return list;
}

std::optional<std::string> ValidateUses(const Uses& uses, std::size_t count)
{
    for (const auto& [key, value] : UseList(uses, true))
    {
        if (static_cast<std::size_t>(value) >= count)
        {
            return "uses." + key + " is sequence " + std::to_string(value) + ", which the input playback table (" +
                std::to_string(count) + " sequences) lacks";
        }
    }
    return std::nullopt;
}

std::string ToYaml(const Table& table, const std::optional<Uses>& uses, const std::function<std::string(std::size_t)>& comment)
{
    std::ostringstream out;
    const auto step_text = [](const Step& step)
    {
        std::string text = "{buttons: [";
        const auto names = ButtonNames(step.buttons);
        for (std::size_t i = 0; i < names.size(); ++i)
        {
            text += (i > 0 ? ", " : "") + names[i];
        }
        text += "], ";
        text += step.IsHold() ? std::string("hold: true}") : "frames: " + std::to_string(step.timer) + "}";
        return text;
    };
    out << "sequences:\n";
    for (std::size_t k = 0; k < table.sequences.size(); ++k)
    {
        const auto& sequence = table.sequences[k];
        const std::string note = comment ? comment(k) : std::string();
        out << "  # " << k << (sequence.name.empty() ? "" : " " + sequence.name) << (note.empty() ? "" : ": " + note) << "\n";
        out << "  - ";
        if (!sequence.name.empty())
        {
            YAML::Emitter name;
            name << sequence.name;
            out << "name: " << name.c_str() << "\n    ";
        }
        // Short sequences on one line; longer ones a step a line
        constexpr std::size_t FLOW_STEPS = 4;
        if (sequence.steps.size() <= FLOW_STEPS)
        {
            out << "steps: [";
            for (std::size_t s = 0; s < sequence.steps.size(); ++s)
            {
                out << (s > 0 ? ", " : "") << step_text(sequence.steps[s]);
            }
            out << "]\n";
        }
        else
        {
            out << "steps:\n";
            for (const auto& step : sequence.steps)
            {
                out << "      - " << step_text(step) << "\n";
            }
        }
    }
    if (uses)
    {
        const auto ways = [](const Uses::Ways& w)
        {
            return "{ne: " + std::to_string(w.ne) + ", se: " + std::to_string(w.se) + ", sw: " + std::to_string(w.sw) +
                ", nw: " + std::to_string(w.nw) + "}";
        };
        const Uses& u = *uses;
        out << "uses: # read only: the sequences (and the timer byte) the game's code plays and tests, read from it\n";
        out << "  doors: " << ways(u.doors) << " # HandleFloorDoorNE/SE/SW/NW: the walk through a door\n";
        out << "  door_warp_timer: " << static_cast<int>(u.door_warp_timer)
            << " # HandleFloorDoor: a FLOOR_DOOR sends the player on when a playback's timer byte is this\n";
        out << "  ice: " << ways(u.ice) << " # HandleIceNE/SE/SW/NW: the slide, only while no playback runs\n";
        out << "  recoil: " << ways(u.recoil) << " # DamageRecoilCmd: by the player's facing after the hit\n";
        out << "  death: " << static_cast<int>(u.death) << " # PlayerDeath\n";
        out << "  enemy_stun: {gola: " << static_cast<int>(u.enemy_stun.gola) << ", stone_warrior: "
            << static_cast<int>(u.enemy_stun.stone_warrior) << "} # EnemyAI_Gola, EnemyAI_StoneWarrior: their quake's stun\n";
        out << "  lock: " << static_cast<int>(u.lock) << " # EB_LockPlayerInput (behaviour command LockPlayerInput)\n";
        out << "  rescue_lock: " << static_cast<int>(u.rescue_lock) << " # _massanRescue: the intro's wake-up in Massan\n";
    }
    return out.str();
}

std::pair<Table, Uses> FromYaml(const std::string& yaml)
{
    const YAML::Node root = YAML::Load(yaml);
    RequireKeys(root, "the input playback", {"sequences", "uses"});
    const auto& list = root["sequences"];
    if (!list.IsSequence())
    {
        throw std::runtime_error(Where(list, "sequences must be a list"));
    }
    Table table;
    for (const auto& node : list)
    {
        const std::string where = "sequence " + std::to_string(table.sequences.size());
        RequireKeys(node, where, {"steps"}, {"name"});
        Sequence sequence;
        if (node["name"])
        {
            if (!node["name"].IsScalar() || node["name"].as<std::string>().empty())
            {
                throw std::runtime_error(Where(node["name"], where + "'s name must be text"));
            }
            sequence.name = node["name"].as<std::string>();
        }
        const auto& steps = node["steps"];
        if (!steps.IsSequence() || steps.size() == 0)
        {
            throw std::runtime_error(Where(steps, where + "'s steps must be a list of at least one step"));
        }
        for (const auto& s : steps)
        {
            const std::string at = where + " step " + std::to_string(sequence.steps.size() + 1);
            RequireKeys(s, at, {"buttons"}, {"frames", "hold"});
            Step step;
            const auto& buttons = s["buttons"];
            if (!buttons.IsSequence())
            {
                throw std::runtime_error(Where(buttons, at + "'s buttons must be a list (up down left right a b c)"));
            }
            for (const auto& b : buttons)
            {
                const std::string name = b.IsScalar() ? b.as<std::string>() : std::string();
                const auto bit = ButtonBit(name);
                if (!bit)
                {
                    throw std::runtime_error(Where(b, at + " has the button '" + name + "', which isn't one a step can hold " +
                        "(up down left right a b c" + (name == "start" ? "; START ends a sequence" : "") + ")"));
                }
                if ((step.buttons & *bit) != 0)
                {
                    throw std::runtime_error(Where(b, at + " gives the button '" + name + "' twice"));
                }
                step.buttons = static_cast<uint8_t>(step.buttons | *bit);
            }
            const bool frames = static_cast<bool>(s["frames"]);
            const bool hold = static_cast<bool>(s["hold"]);
            if (frames == hold)
            {
                throw std::runtime_error(Where(s, at + " must give frames (1-253) or hold: true, and not both"));
            }
            if (hold)
            {
                if (!s["hold"].IsScalar() || s["hold"].as<std::string>() != "true")
                {
                    throw std::runtime_error(Where(s["hold"], at + "'s hold must be true"));
                }
                step.timer = HOLD;
            }
            else
            {
                const int value = ReadNumber(s["frames"], at + "'s frames", 0xFF);
                if (value < 1 || value > MAX_FRAMES)
                {
                    throw std::runtime_error(Where(s["frames"], at + "'s frames must be 1-253 (254 is a hold: hold: true)"));
                }
                step.timer = static_cast<uint8_t>(value);
            }
            if (!sequence.steps.empty() && sequence.steps.back().IsHold())
            {
                throw std::runtime_error(Where(s, at + " follows a hold, which no frame gets past"));
            }
            sequence.steps.push_back(step);
        }
        table.sequences.push_back(std::move(sequence));
    }
    const auto& u = root["uses"];
    RequireKeys(u, "uses", {"doors", "door_warp_timer", "ice", "recoil", "death", "enemy_stun", "lock", "rescue_lock"});
    Uses uses;
    const auto ways = [&](const std::string& key, Uses::Ways& w)
    {
        const auto& node = u[key];
        RequireKeys(node, "uses." + key, {"ne", "se", "sw", "nw"});
        const auto fields = WayFields(w);
        for (std::size_t i = 0; i < WAYS.size(); ++i)
        {
            *fields[i] = static_cast<uint8_t>(ReadNumber(node[WAYS[i]], "uses." + key + "." + WAYS[i], 0xFF));
        }
    };
    ways("doors", uses.doors);
    uses.door_warp_timer = static_cast<uint8_t>(ReadNumber(u["door_warp_timer"], "uses.door_warp_timer", 0xFF));
    ways("ice", uses.ice);
    ways("recoil", uses.recoil);
    uses.death = static_cast<uint8_t>(ReadNumber(u["death"], "uses.death", 0xFF));
    RequireKeys(u["enemy_stun"], "uses.enemy_stun", {"gola", "stone_warrior"});
    uses.enemy_stun.gola = static_cast<uint8_t>(ReadNumber(u["enemy_stun"]["gola"], "uses.enemy_stun.gola", 0xFF));
    uses.enemy_stun.stone_warrior = static_cast<uint8_t>(ReadNumber(u["enemy_stun"]["stone_warrior"], "uses.enemy_stun.stone_warrior", 0xFF));
    uses.lock = static_cast<uint8_t>(ReadNumber(u["lock"], "uses.lock", 0xFF));
    uses.rescue_lock = static_cast<uint8_t>(ReadNumber(u["rescue_lock"], "uses.rescue_lock", 0xFF));
    if (const auto problem = Validate(table, false))
    {
        throw std::runtime_error(*problem);
    }
    if (const auto problem = ValidateUses(uses, table.sequences.size()))
    {
        throw std::runtime_error(*problem);
    }
    return {table, uses};
}

} // namespace InputPlayback
} // namespace Landstalker
