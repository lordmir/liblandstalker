#include <landstalker/items/ItemUse.h>
#include <landstalker/misc/Labels.h>
#include <landstalker/misc/Utils.h>

#include "../behaviours/ConditionYaml.h"

#include <yaml-cpp/yaml.h>

#include <algorithm>
#include <cctype>
#include <set>
#include <sstream>
#include <stdexcept>

namespace Landstalker {
namespace ItemUse {

namespace {

namespace D = Conditions::Detail;

bool Has(const std::vector<std::string>& keys, const std::string& key)
{
    return std::find(keys.cbegin(), keys.cend(), key) != keys.cend();
}

std::string Item(const std::string& path, std::size_t i)
{
    return path + "[" + std::to_string(i) + "]";
}

std::string Join(const std::string& path, const std::string& key)
{
    return path.empty() ? key : path + "." + key;
}

std::string LuaText(std::string source)
{
    while (!source.empty() && (source.back() == '\n' || source.back() == ' ' || source.back() == '\t' || source.back() == '\r'))
    {
        source.pop_back();
    }
    return source.empty() ? source : source + "\n";
}

std::string Hex(int64_t v, int digits)
{
    return D::Hex(v, digits);
}

const char* const PLAYER_FIELDS[] = { "x", "y", "floor", "status", "ground_type" };

std::optional<PlayerField> FindPlayerField(const std::string& name)
{
    for (int i = 0; i < 5; ++i)
    {
        if (name == PLAYER_FIELDS[i])
        {
            return static_cast<PlayerField>(i);
        }
    }
    return std::nullopt;
}

bool IsName(const std::string& s)
{
    if (s.empty() || s.size() > 64 || !(std::isalpha(static_cast<unsigned char>(s[0])) || s[0] == '_'))
    {
        return false;
    }
    return std::all_of(s.begin(), s.end(), [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; });
}

// The words a step may be written as alone (a scalar)
const std::map<std::string, Step::Kind> BARE_STEPS = {
    { "succeed", Step::Kind::SUCCEED },
    { "fail", Step::Kind::FAIL },
    { "consume", Step::Kind::CONSUME },
    { "light_room", Step::Kind::LIGHT_ROOM },
    { "queue_gaia_attack", Step::Kind::QUEUE_GAIA_ATTACK },
    { "restart_bgm", Step::Kind::RESTART_BGM },
};

class Reader
{
public:
    Reader(const RoomNames& rooms, std::string where) : rooms(rooms), where(std::move(where)) {}

    [[noreturn]] void Fail(const YAML::Node& node, const std::string& path, const std::string& message) const
    {
        D::Fail(node, where, path, message);
    }
    std::vector<std::string> Keys(const YAML::Node& node, const std::string& path, const std::vector<std::string>& allowed,
        const std::string& what) const
    {
        return D::Keys(node, where, path, allowed, what);
    }
    int64_t Int(const YAML::Node& node, const std::string& path, int64_t lo, int64_t hi, const std::string& what) const
    {
        return D::Int(node, where, path, lo, hi, what);
    }
    bool Bool(const YAML::Node& node, const std::string& path) const
    {
        return D::Bool(node, where, path);
    }
    std::string Scalar(const YAML::Node& node, const std::string& path, const std::string& what) const
    {
        return D::Scalar(node, where, path, what);
    }
    std::string LocalName(const YAML::Node& node, const std::string& path) const
    {
        const std::string name = Scalar(node, path, "a local's name");
        if (!IsName(name))
        {
            Fail(node, path, "must be a name ([A-Za-z_][A-Za-z0-9_]*), not " + name);
        }
        return name;
    }
    int64_t Room(const YAML::Node& node, const std::string& path) const
    {
        const std::string name = Scalar(node, path, "a room's name (RoomNNN)");
        const auto index = rooms.index ? rooms.index(name) : std::nullopt;
        if (!index)
        {
            Fail(node, path, "names no room: " + name);
        }
        return *index;
    }
    std::vector<int64_t> Flags(const YAML::Node& node, const std::string& path) const
    {
        if (!node.IsSequence() || node.size() == 0)
        {
            Fail(node, path, "must be a list of flag ids");
        }
        std::vector<int64_t> out;
        for (std::size_t i = 0; i < node.size(); ++i)
        {
            out.push_back(Int(node[i], Item(path, i), 0, MAX_FLAG, "a flag id"));
        }
        return out;
    }

    Comparison ReadComparison(const YAML::Node& node, const std::string& path, int64_t lo, int64_t hi) const
    {
        Comparison c;
        if (node.IsScalar())
        {
            c.values = { Int(node, path, lo, hi, "a value") };
            return c;
        }
        if (node.IsSequence())
        {
            if (node.size() != 2)
            {
                Fail(node, path, "must be a range [lo, hi]");
            }
            c.op = Comparison::Op::RANGE;
            c.values = { Int(node[0], Item(path, 0), lo, hi, "a value"), Int(node[1], Item(path, 1), lo, hi, "a value") };
            if (c.values[0] > c.values[1])
            {
                Fail(node, path, "has lo past hi");
            }
            return c;
        }
        const auto keys = Keys(node, path, { "min", "max", "one_of", "any_bits", "mask", "eq" }, "a comparison");
        ReadComparisonKeys(node, path, keys, lo, hi, c);
        return c;
    }

    void ReadComparisonKeys(const YAML::Node& node, const std::string& path, const std::vector<std::string>& keys, int64_t lo,
        int64_t hi, Comparison& c) const
    {
        const auto value = [&](const char* key) { return Int(node[key], Join(path, key), lo, hi, "a value"); };
        if (keys.size() == 1 && keys[0] == "min")
        {
            c.op = Comparison::Op::MIN;
            c.values = { value("min") };
        }
        else if (keys.size() == 1 && keys[0] == "max")
        {
            c.op = Comparison::Op::MAX;
            c.values = { value("max") };
        }
        else if (keys.size() == 2 && Has(keys, "min") && Has(keys, "max"))
        {
            c.op = Comparison::Op::RANGE;
            c.values = { value("min"), value("max") };
            if (c.values[0] > c.values[1])
            {
                Fail(node, path, "has min past max");
            }
        }
        else if (keys.size() == 1 && keys[0] == "eq")
        {
            c.op = Comparison::Op::EQ;
            c.values = { value("eq") };
        }
        else if (keys.size() == 1 && keys[0] == "one_of")
        {
            const YAML::Node list = node["one_of"];
            if (!list.IsSequence() || list.size() == 0)
            {
                Fail(list, Join(path, "one_of"), "must be a list of values");
            }
            c.op = Comparison::Op::ONE_OF;
            for (std::size_t i = 0; i < list.size(); ++i)
            {
                c.values.push_back(Int(list[i], Item(Join(path, "one_of"), i), lo, hi, "a value"));
            }
        }
        else if (keys.size() == 1 && keys[0] == "any_bits")
        {
            c.op = Comparison::Op::ANY_BITS;
            c.values = { value("any_bits") };
        }
        else if (keys.size() == 2 && Has(keys, "mask") && Has(keys, "eq"))
        {
            c.op = Comparison::Op::MASK_EQ;
            c.values = { value("mask"), value("eq") };
        }
        else
        {
            Fail(node, path, "must be one comparison: min, max, min and max, eq, one_of, any_bits, or mask and eq");
        }
    }

    Test ReadTest(const YAML::Node& node, const std::string& path) const
    {
        Test t;
        if (node.IsSequence())
        {
            if (node.size() == 0)
            {
                Fail(node, path, "must hold one test or more");
            }
            t.kind = Test::Kind::ALL;
            for (std::size_t i = 0; i < node.size(); ++i)
            {
                t.children.push_back(ReadTest(node[i], Item(path, i)));
            }
            return t;
        }
        if (node.IsScalar())
        {
            const std::string word = node.Scalar();
            if (word == "any_hostile_enemies")
            {
                t.kind = Test::Kind::ANY_HOSTILE_ENEMIES;
                return t;
            }
            if (word == "life_stock_nearby")
            {
                t.kind = Test::Kind::LIFE_STOCK_NEARBY;
                return t;
            }
            Fail(node, path, "is no test: " + word);
        }
        const auto keys = Keys(node, path, {}, "a test");
        if (keys.empty())
        {
            Fail(node, path, "must be a test");
        }
        if (keys[0] == "local")
        {
            t.kind = Test::Kind::LOCAL;
            t.local = LocalName(node["local"], Join(path, "local"));
            std::vector<std::string> rest(keys.begin() + 1, keys.end());
            for (const auto& k : rest)
            {
                if (k != "min" && k != "max" && k != "one_of" && k != "any_bits" && k != "mask" && k != "eq")
                {
                    Fail(node, path, "has an unknown key " + k + " (a local's test: min, max, one_of, any_bits, mask, eq)");
                }
            }
            ReadComparisonKeys(node, path, rest, 0, 0xFFFFFFFFll, t.comparison);
            return t;
        }
        if (keys.size() != 1)
        {
            Fail(node, path, "must be one test (a list for all of several)");
        }
        const std::string& key = keys[0];
        const YAML::Node v = node[key];
        const std::string at = Join(path, key);
        if (key == "any")
        {
            if (!v.IsSequence() || v.size() == 0)
            {
                Fail(v, at, "must be a list of tests");
            }
            t.kind = Test::Kind::ANY;
            for (std::size_t i = 0; i < v.size(); ++i)
            {
                t.children.push_back(ReadTest(v[i], Item(at, i)));
            }
        }
        else if (key == "not")
        {
            t.kind = Test::Kind::NOT;
            t.children.push_back(ReadTest(v, at));
        }
        else if (key == "flags")
        {
            t.kind = Test::Kind::FLAGS;
            const auto fk = Keys(v, at, { "set", "clear" }, "a flags test");
            if (fk.empty())
            {
                Fail(v, at, "must name set or clear flags");
            }
            if (Has(fk, "set")) t.set = Flags(v["set"], Join(at, "set"));
            if (Has(fk, "clear")) t.clear = Flags(v["clear"], Join(at, "clear"));
        }
        else if (key == "player")
        {
            t.kind = Test::Kind::PLAYER;
            const auto pk = Keys(v, at, { "x", "y", "floor", "status", "ground_type" }, "the player's fields");
            if (pk.empty())
            {
                Fail(v, at, "must test a field");
            }
            for (const auto& k : pk)
            {
                const auto f = *FindPlayerField(k);
                const int64_t hi = f == PlayerField::GROUND_TYPE ? 0x3F : 0xFF;
                t.player.emplace_back(f, ReadComparison(v[k], Join(at, k), 0, hi));
            }
        }
        else if (key == "room")
        {
            t.kind = Test::Kind::ROOM;
            t.room = Room(v, at);
        }
        else if (key == "locked_door")
        {
            if (Scalar(v, at, "unlockable") != "unlockable")
            {
                Fail(v, at, "must be unlockable");
            }
            t.kind = Test::Kind::LOCKED_DOOR;
        }
        else if (key == "lantern")
        {
            if (Scalar(v, at, "unlit") != "unlit")
            {
                Fail(v, at, "must be unlit");
            }
            t.kind = Test::Kind::LANTERN_UNLIT;
        }
        else
        {
            Fail(node, path, "has an unknown test " + key + " (any, not, flags, player, room, local, any_hostile_enemies, "
                "locked_door, lantern, life_stock_nearby)");
        }
        return t;
    }

    Value ReadValue(const YAML::Node& node, const std::string& path, int64_t lo, int64_t hi, bool lets) const
    {
        Value v;
        if (node.IsScalar())
        {
            v.number = Int(node, path, lo, hi, "a value");
            return v;
        }
        const auto keys = Keys(node, path, {}, "a value");
        if (keys.size() == 1 && keys[0] == "local")
        {
            v.kind = Value::Kind::LOCAL;
            v.name = LocalName(node["local"], Join(path, "local"));
        }
        else if (lets && keys.size() == 1 && keys[0] == "random")
        {
            v.kind = Value::Kind::RANDOM;
            v.number = Int(node["random"], Join(path, "random"), 1, 0xFFFF, "a count (1-$FFFF)");
        }
        else if (lets && keys.size() == 1 && keys[0] == "player")
        {
            if (Scalar(node["player"], Join(path, "player"), "position") != "position")
            {
                Fail(node["player"], Join(path, "player"), "must be position");
            }
            v.kind = Value::Kind::PLAYER_POSITION;
        }
        else if (keys.size() == 2 && keys[0] == "table" && keys[1] == "index")
        {
            v.kind = Value::Kind::TABLE;
            v.name = LocalName(node["table"], Join(path, "table"));
            const YAML::Node index = node["index"];
            const std::string ip = Join(path, "index");
            const auto ik = Keys(index, ip, { "local", "plus" }, "a table's index");
            if (!Has(ik, "local"))
            {
                Fail(index, ip, "must name a local");
            }
            v.index = LocalName(index["local"], Join(ip, "local"));
            if (Has(ik, "plus"))
            {
                v.plus = Int(index["plus"], Join(ip, "plus"), -0xFFFF, 0xFFFF, "an offset");
            }
        }
        else if (keys.size() == 2 && keys[0] == "max_health" && keys[1] == "at_least")
        {
            v.kind = Value::Kind::MAX_HEALTH;
            const YAML::Node mh = node["max_health"];
            const auto mk = Keys(mh, Join(path, "max_health"), { "shift" }, "the maximum health's use");
            if (!Has(mk, "shift"))
            {
                Fail(mh, Join(path, "max_health"), "must give shift");
            }
            v.number = Int(mh["shift"], Join(Join(path, "max_health"), "shift"), 1, 8, "a shift (1-8)");
            v.at_least = Int(node["at_least"], Join(path, "at_least"), 0, 0xFFFF, "a health");
        }
        else
        {
            Fail(node, path, lets ? "must be a number, {random: n}, {player: position}, {local: name}, a table's byte or a maximum "
                                    "health's part"
                                  : "must be a number, {local: name}, a table's byte or a maximum health's part");
        }
        return v;
    }

    std::vector<Step> ReadSteps(const YAML::Node& node, const std::string& path) const
    {
        if (!node.IsSequence() || node.size() == 0)
        {
            Fail(node, path, "must be a list of one step or more");
        }
        std::vector<Step> out;
        for (std::size_t i = 0; i < node.size(); ++i)
        {
            out.push_back(ReadStep(node[i], Item(path, i)));
        }
        return out;
    }

    Step ReadStep(const YAML::Node& node, const std::string& path) const
    {
        Step s;
        if (node.IsScalar())
        {
            const auto it = BARE_STEPS.find(node.Scalar());
            if (it == BARE_STEPS.cend())
            {
                Fail(node, path, "is no step: " + node.Scalar());
            }
            s.kind = it->second;
            return s;
        }
        const auto keys = Keys(node, path, {}, "a step");
        if (keys.empty())
        {
            Fail(node, path, "must be a step");
        }
        const std::string& key = keys[0];
        const std::string at = Join(path, key);
        const YAML::Node v = node[key];
        const auto only = [&]()
        {
            if (keys.size() != 1)
            {
                Fail(node, path, "must hold " + key + " alone");
            }
        };
        if (key == "if")
        {
            for (const auto& k : keys)
            {
                if (k != "if" && k != "then" && k != "else")
                {
                    Fail(node, path, "has an unknown key " + k + " (an if: if, then, else)");
                }
            }
            if (!Has(keys, "then"))
            {
                Fail(node, path, "must have then");
            }
            s.kind = Step::Kind::IF;
            s.test.push_back(ReadTest(v, at));
            s.then = ReadSteps(node["then"], Join(path, "then"));
            if (Has(keys, "else"))
            {
                s.otherwise = ReadSteps(node["else"], Join(path, "else"));
            }
            return s;
        }
        only();
        if (key == "succeed")
        {
            if (Scalar(v, at, "post") != "post")
            {
                Fail(v, at, "must be post (or succeed alone)");
            }
            s.kind = Step::Kind::SUCCEED_POST;
        }
        else if (key == "require")
        {
            s.kind = Step::Kind::REQUIRE;
            s.test.push_back(ReadTest(v, at));
        }
        else if (key == "let")
        {
            s.kind = Step::Kind::LET;
            const auto lk = Keys(v, at, {}, "a let");
            if (lk.size() != 1)
            {
                Fail(v, at, "must give one name its value");
            }
            s.name = lk[0];
            if (!IsName(s.name))
            {
                Fail(v, at, "names a local badly: " + s.name);
            }
            s.operand = ReadValue(v[s.name], Join(at, s.name), 0, 0xFFFFFFFFll, true);
        }
        else if (key == "call")
        {
            s.kind = Step::Kind::CALL;
            const auto ck = Keys(v, at, { "helper" }, "a call");
            if (!Has(ck, "helper"))
            {
                Fail(v, at, "must name a helper");
            }
            s.name = LocalName(v["helper"], Join(at, "helper"));
        }
        else if (key == "wait")
        {
            s.kind = Step::Kind::WAIT;
            s.value = Int(v, at, 1, 0x10000, "frames (1-$10000)");
        }
        else if (key == "sound")
        {
            s.kind = Step::Kind::SOUND;
            s.value = Int(v, at, 0, MAX_SOUND, "a sound");
        }
        else if (key == "set_flag" || key == "clear_flag")
        {
            s.kind = key == "set_flag" ? Step::Kind::SET_FLAG : Step::Kind::CLEAR_FLAG;
            s.value = Int(v, at, 0, MAX_FLAG, "a flag id");
        }
        else if (key == "message")
        {
            s.kind = Step::Kind::MESSAGE;
            s.value = Int(v, at, 0, MAX_STRING, "a main string");
        }
        else if (key == "dialogue")
        {
            s.kind = Step::Kind::DIALOGUE;
            s.value = Int(v, at, 0, MAX_STRING, "a cutscene script");
        }
        else if (key == "tile_swap")
        {
            s.kind = Step::Kind::TILE_SWAP;
            s.value = Int(v, at, 0, 30, "a tile swap of the room (0-30)");
        }
        else if (key == "set_item")
        {
            s.kind = Step::Kind::SET_ITEM;
            const auto sk = Keys(v, at, { "item", "count" }, "a set_item");
            if (!Has(sk, "item") || !Has(sk, "count"))
            {
                Fail(v, at, "must give item and count");
            }
            s.operand = ReadValue(v["item"], Join(at, "item"), 0, 0xFF, false);
            s.value = Int(v["count"], Join(at, "count"), -1, 0xFF, "a count");
        }
        else if (key == "inflict")
        {
            s.kind = Step::Kind::INFLICT;
            if (v.IsScalar())
            {
                const auto bit = FindStatus(v.Scalar());
                if (!bit || *bit > 3)
                {
                    Fail(v, at, "must be poison, confusion, paralysis, curse or {local: name, mask: m}");
                }
                s.value = *bit;
            }
            else
            {
                const auto ik = Keys(v, at, { "local", "mask" }, "an inflict");
                if (!Has(ik, "local") || !Has(ik, "mask"))
                {
                    Fail(v, at, "must give local and mask");
                }
                s.name = LocalName(v["local"], Join(at, "local"));
                s.value = Int(v["mask"], Join(at, "mask"), 0, 3, "a mask (0-3)");
            }
        }
        else if (key == "set")
        {
            s.kind = Step::Kind::SET;
            ReadSet(v, at, s.set);
        }
        else if (key == "health")
        {
            s.kind = Step::Kind::HEALTH_ADD;
            const auto hk = Keys(v, at, { "add" }, "a health change");
            if (!Has(hk, "add"))
            {
                Fail(v, at, "must give add");
            }
            s.operand = ReadValue(v["add"], Join(at, "add"), 0, 0xFFFF, false);
        }
        else if (key == "unlock_door")
        {
            s.kind = Step::Kind::UNLOCK_DOOR;
            if (v.IsScalar())
            {
                if (v.Scalar() != "sprite")
                {
                    Fail(v, at, "must be sprite or {tileswap: player.ground_type-N}");
                }
                s.value = 0;
            }
            else
            {
                const auto uk = Keys(v, at, { "tileswap" }, "an unlock_door");
                const std::string text = Has(uk, "tileswap") ? Scalar(v["tileswap"], Join(at, "tileswap"), "player.ground_type-N") : "";
                const std::string prefix = "player.ground_type-";
                if (text.compare(0, prefix.size(), prefix) != 0)
                {
                    Fail(v, at, "must be {tileswap: player.ground_type-N}");
                }
                YAML::Node n(text.substr(prefix.size()));
                s.value = Int(n, Join(at, "tileswap"), 1, 0x3F, "a ground type");
            }
        }
        else if (key == "drain_health_for_gold")
        {
            s.kind = Step::Kind::DRAIN;
            const auto dk = Keys(v, at, { "step", "gold", "floor", "sound", "wait" }, "a drain");
            if (dk.size() != 5)
            {
                Fail(v, at, "must give step, gold, floor, sound and wait");
            }
            s.drain.step = Int(v["step"], Join(at, "step"), 1, 0xFFFF, "a health");
            s.drain.gold = Int(v["gold"], Join(at, "gold"), 0, 0xFFFF, "gold");
            s.drain.floor = Int(v["floor"], Join(at, "floor"), 0, 0xFFFF, "a health");
            s.drain.sound = Int(v["sound"], Join(at, "sound"), 0, MAX_SOUND, "a sound");
            s.drain.wait = Int(v["wait"], Join(at, "wait"), 1, 0x10000, "frames (1-$10000)");
        }
        else if (key == "fade")
        {
            const auto fk = Keys(v, at, { "out" }, "a fade");
            if (!Has(fk, "out") || Scalar(v["out"], Join(at, "out"), "dark") != "dark")
            {
                Fail(v, at, "must be {out: dark}");
            }
            s.kind = Step::Kind::FADE_OUT;
        }
        else if (key == "load_room")
        {
            const auto lk = Keys(v, at, { "display", "bell" }, "a load_room");
            if (!Has(lk, "display") || Scalar(v["display"], Join(at, "display"), "fade_in") != "fade_in")
            {
                Fail(v, at, "must have display: fade_in");
            }
            s.kind = Step::Kind::LOAD_ROOM;
            s.value = Has(lk, "bell") && Bool(v["bell"], Join(at, "bell"));
        }
        else
        {
            Fail(node, path, "has an unknown step " + key);
        }
        return s;
    }

    void ReadSet(const YAML::Node& node, const std::string& path, std::vector<Assignment>& out) const
    {
        const auto keys = Keys(node, path, { "golden_statue_timer", "status", "room", "player" }, "a set");
        if (keys.empty())
        {
            Fail(node, path, "must write something");
        }
        for (const auto& k : keys)
        {
            const YAML::Node v = node[k];
            const std::string at = Join(path, k);
            if (k == "golden_statue_timer")
            {
                Assignment a;
                a.target = Assignment::Target::GOLDEN_STATUE_TIMER;
                a.value.number = Int(v, at, 0, 0xFFFF, "frames");
                out.push_back(a);
            }
            else if (k == "room")
            {
                Assignment a;
                a.target = Assignment::Target::ROOM;
                a.value.number = Room(v, at);
                out.push_back(a);
            }
            else if (k == "status")
            {
                const auto sk = Keys(v, at, { "poison", "confusion", "paralysis", "curse", "no_heal" }, "the ailments");
                if (sk.empty())
                {
                    Fail(v, at, "must clear an ailment");
                }
                for (const auto& name : sk)
                {
                    if (Bool(v[name], Join(at, name)))
                    {
                        Fail(v[name], Join(at, name), "must be false (an ailment is inflicted by inflict:)");
                    }
                    Assignment a;
                    a.target = Assignment::Target::STATUS;
                    a.bit = *FindStatus(name);
                    out.push_back(a);
                }
            }
            else
            {
                const auto pk = Keys(v, at, { "cell", "position", "no_draw", "health", "ground_height" }, "the player's writes");
                if (pk.empty())
                {
                    Fail(v, at, "must write a field");
                }
                for (const auto& f : pk)
                {
                    const YAML::Node fv = v[f];
                    const std::string fp = Join(at, f);
                    Assignment a;
                    if (f == "cell")
                    {
                        if (!fv.IsSequence() || fv.size() != 2)
                        {
                            Fail(fv, fp, "must be a cell [x, y]");
                        }
                        a.target = Assignment::Target::PLAYER_CELL;
                        a.value.number = Int(fv[0], Item(fp, 0), 0, 0xFF, "a cell");
                        a.y = Int(fv[1], Item(fp, 1), 0, 0xFF, "a cell");
                    }
                    else if (f == "position")
                    {
                        a.target = Assignment::Target::PLAYER_POSITION;
                        a.value = ReadValue(fv, fp, 0, 0xFFFFFFFFll, false);
                        if (a.value.kind != Value::Kind::LOCAL)
                        {
                            Fail(fv, fp, "must be {local: name} (a position a let kept)");
                        }
                    }
                    else if (f == "no_draw")
                    {
                        a.target = Assignment::Target::PLAYER_NO_DRAW;
                        a.value.number = Bool(fv, fp);
                    }
                    else if (f == "health")
                    {
                        a.target = Assignment::Target::PLAYER_HEALTH;
                        a.value.number = Int(fv, fp, 0, 0xFFFF, "a health");
                    }
                    else
                    {
                        if (Scalar(fv, fp, "from_heightmap") != "from_heightmap")
                        {
                            Fail(fv, fp, "must be from_heightmap");
                        }
                        a.target = Assignment::Target::PLAYER_GROUND_HEIGHT;
                    }
                    out.push_back(a);
                }
            }
        }
    }

    std::vector<uint8_t> ParseBytes(const YAML::Node& node, const std::string& path) const
    {
        const std::string text = Scalar(node, path, "the code's bytes in hex");
        std::string digits;
        for (const char c : text)
        {
            if (std::isspace(static_cast<unsigned char>(c)))
            {
                continue;
            }
            if (!std::isxdigit(static_cast<unsigned char>(c)))
            {
                Fail(node, path, "must be the code's bytes in hex");
            }
            digits += c;
        }
        if (digits.empty() || digits.size() % 2 != 0)
        {
            Fail(node, path, "must be whole bytes in hex");
        }
        std::vector<uint8_t> out;
        for (std::size_t i = 0; i < digits.size(); i += 2)
        {
            out.push_back(static_cast<uint8_t>(std::stoi(digits.substr(i, 2), nullptr, 16)));
        }
        return out;
    }

    Raw ReadRaw(const YAML::Node& node, const std::string& path) const
    {
        const auto keys = Keys(node, path, { "bytes", "asm", "reason" }, "raw code");
        if (Has(keys, "bytes") == Has(keys, "asm"))
        {
            Fail(node, path, "must hold bytes or asm");
        }
        Raw r;
        if (Has(keys, "bytes"))
        {
            r.bytes = ParseBytes(node["bytes"], Join(path, "bytes"));
        }
        else
        {
            r.text = Scalar(node["asm"], Join(path, "asm"), "the code's text");
        }
        if (Has(keys, "reason"))
        {
            r.reason = Scalar(node["reason"], Join(path, "reason"), "a reason");
        }
        return r;
    }

    Pass ReadPass(const YAML::Node& node, const std::string& path) const
    {
        const auto keys = Keys(node, path, { "Do", "Data", "Lua", "Raw" }, "a pass");
        const int bodies = Has(keys, "Do") + Has(keys, "Lua") + Has(keys, "Raw");
        if (bodies != 1)
        {
            Fail(node, path, "must have one of Do, Lua and Raw");
        }
        Pass p;
        if (Has(keys, "Data"))
        {
            if (!Has(keys, "Do"))
            {
                Fail(node, path, "has Data without Do");
            }
            const YAML::Node data = node["Data"];
            const std::string dp = Join(path, "Data");
            for (const auto& name : Keys(data, dp, {}, "the pass's tables"))
            {
                if (!IsName(name))
                {
                    Fail(data, dp, "names a table badly: " + name);
                }
                const YAML::Node list = data[name];
                if (!list.IsSequence() || list.size() == 0)
                {
                    Fail(list, Join(dp, name), "must be a list of bytes");
                }
                std::vector<uint8_t> bytes;
                for (std::size_t i = 0; i < list.size(); ++i)
                {
                    bytes.push_back(static_cast<uint8_t>(Int(list[i], Item(Join(dp, name), i), 0, 0xFF, "a byte")));
                }
                p.data.emplace(name, bytes);
            }
        }
        if (Has(keys, "Do"))
        {
            p.steps = ReadSteps(node["Do"], Join(path, "Do"));
        }
        else if (Has(keys, "Lua"))
        {
            p.lua = LuaText(Scalar(node["Lua"], Join(path, "Lua"), "Lua source"));
            if (p.lua->empty())
            {
                Fail(node["Lua"], Join(path, "Lua"), "must hold Lua source");
            }
        }
        else
        {
            p.raw = ReadRaw(node["Raw"], Join(path, "Raw"));
        }
        return p;
    }

    std::string Location(const std::string& name, const YAML::Node& node, const std::string& path, std::string& after) const
    {
        const auto keys = Keys(node, path, {}, name);
        if (!Has(keys, "File") || !Has(keys, "After"))
        {
            Fail(node, path, "must give File and After");
        }
        const std::string file = Scalar(node["File"], Join(path, "File"), "itemuse1, itemuse2 or itempostuse");
        if (file != "itemuse1" && file != "itemuse2" && file != "itempostuse")
        {
            Fail(node["File"], Join(path, "File"), "must be itemuse1, itemuse2 or itempostuse");
        }
        after = Scalar(node["After"], Join(path, "After"), "a handler (ItemNNN)");
        if (after.size() != 7 || after.compare(0, 4, "Item") != 0 || !std::all_of(after.begin() + 4, after.end(), ::isdigit))
        {
            Fail(node["After"], Join(path, "After"), "must name a handler: ItemNNN");
        }
        return file;
    }

    const RoomNames& rooms;
    std::string where;
};

// ---------------------------------------------------------------------------------------------
// Writing

class Writer
{
public:
    explicit Writer(const Names& names) : names(names) {}

    std::string Comparison(const ItemUse::Comparison& c, int digits) const
    {
        const auto h = [&](int64_t v) { return Hex(v, digits); };
        switch (c.op)
        {
        case Comparison::Op::EQ: return h(c.values[0]);
        case Comparison::Op::RANGE: return "[" + h(c.values[0]) + ", " + h(c.values[1]) + "]";
        case Comparison::Op::MIN: return "{min: " + h(c.values[0]) + "}";
        case Comparison::Op::MAX: return "{max: " + h(c.values[0]) + "}";
        case Comparison::Op::ONE_OF:
        {
            std::string s = "{one_of: [";
            for (std::size_t i = 0; i < c.values.size(); ++i)
            {
                s += (i ? ", " : "") + h(c.values[i]);
            }
            return s + "]}";
        }
        case Comparison::Op::ANY_BITS: return "{any_bits: " + h(c.values[0]) + "}";
        case Comparison::Op::MASK_EQ: return "{mask: " + h(c.values[0]) + ", eq: " + h(c.values[1]) + "}";
        }
        return "";
    }

    // A local's comparison, as keys after local:
    std::string LocalComparison(const ItemUse::Comparison& c) const
    {
        const auto n = [](int64_t v) { return v > 9 ? Hex(v, 2) : std::to_string(v); };
        switch (c.op)
        {
        case Comparison::Op::EQ: return "eq: " + n(c.values[0]);
        case Comparison::Op::RANGE: return "min: " + n(c.values[0]) + ", max: " + n(c.values[1]);
        case Comparison::Op::MIN: return "min: " + n(c.values[0]);
        case Comparison::Op::MAX: return "max: " + n(c.values[0]);
        case Comparison::Op::ONE_OF:
        {
            std::string s = "one_of: [";
            for (std::size_t i = 0; i < c.values.size(); ++i)
            {
                s += (i ? ", " : "") + n(c.values[i]);
            }
            return s + "]";
        }
        case Comparison::Op::ANY_BITS: return "any_bits: " + Hex(c.values[0], 2);
        case Comparison::Op::MASK_EQ: return "mask: " + Hex(c.values[0], 2) + ", eq: " + n(c.values[1]);
        }
        return "";
    }

    std::string FlagList(const std::vector<int64_t>& flags) const
    {
        std::string s = "[";
        for (std::size_t i = 0; i < flags.size(); ++i)
        {
            s += (i ? ", " : "") + Hex(flags[i], 3);
        }
        return s + "]";
    }

    std::string Room(int64_t room) const
    {
        const auto name = names.rooms.name ? names.rooms.name(room) : std::nullopt;
        if (!name)
        {
            throw std::runtime_error(StrPrintf("room %lld has no name (rooms/rooms.yaml)", static_cast<long long>(room)));
        }
        return *name;
    }

    std::string Test(const ItemUse::Test& t) const
    {
        switch (t.kind)
        {
        case Test::Kind::ALL:
        {
            std::string s = "[";
            for (std::size_t i = 0; i < t.children.size(); ++i)
            {
                s += (i ? ", " : "") + Test(t.children[i]);
            }
            return s + "]";
        }
        case Test::Kind::ANY:
        {
            std::string s = "{any: [";
            for (std::size_t i = 0; i < t.children.size(); ++i)
            {
                s += (i ? ", " : "") + Test(t.children[i]);
            }
            return s + "]}";
        }
        case Test::Kind::NOT: return "{not: " + Test(t.children[0]) + "}";
        case Test::Kind::FLAGS:
        {
            std::string s = "{flags: {";
            if (!t.set.empty()) s += "set: " + FlagList(t.set);
            if (!t.clear.empty()) s += std::string(t.set.empty() ? "" : ", ") + "clear: " + FlagList(t.clear);
            return s + "}}";
        }
        case Test::Kind::PLAYER:
        {
            std::string s = "{player: {";
            for (std::size_t i = 0; i < t.player.size(); ++i)
            {
                s += (i ? ", " : "") + std::string(PLAYER_FIELDS[static_cast<int>(t.player[i].first)]) + ": " +
                     Comparison(t.player[i].second, 2);
            }
            return s + "}}";
        }
        case Test::Kind::ROOM: return "{room: " + Room(t.room) + "}";
        case Test::Kind::LOCAL: return "{local: " + t.local + ", " + LocalComparison(t.comparison) + "}";
        case Test::Kind::ANY_HOSTILE_ENEMIES: return "any_hostile_enemies";
        case Test::Kind::LOCKED_DOOR: return "{locked_door: unlockable}";
        case Test::Kind::LANTERN_UNLIT: return "{lantern: unlit}";
        case Test::Kind::LIFE_STOCK_NEARBY: return "life_stock_nearby";
        }
        return "";
    }

    std::string Value(const ItemUse::Value& v, int digits) const
    {
        switch (v.kind)
        {
        case Value::Kind::NUMBER: return digits > 0 ? Hex(v.number, digits) : std::to_string(v.number);
        case Value::Kind::RANDOM: return "{random: " + std::to_string(v.number) + "}";
        case Value::Kind::PLAYER_POSITION: return "{player: position}";
        case Value::Kind::LOCAL: return "{local: " + v.name + "}";
        case Value::Kind::TABLE:
            return "{table: " + v.name + ", index: {local: " + v.index + (v.plus ? ", plus: " + std::to_string(v.plus) : "") + "}}";
        case Value::Kind::MAX_HEALTH:
            return "{max_health: {shift: " + std::to_string(v.number) + "}, at_least: " + Hex(v.at_least, 4) + "}";
        }
        return "";
    }

    std::string Set(const std::vector<Assignment>& set) const
    {
        std::string s = "{set: {";
        std::size_t i = 0;
        bool first = true;
        while (i < set.size())
        {
            const auto& a = set[i];
            s += first ? "" : ", ";
            first = false;
            switch (a.target)
            {
            case Assignment::Target::GOLDEN_STATUE_TIMER:
                s += "golden_statue_timer: " + std::to_string(a.value.number);
                ++i;
                break;
            case Assignment::Target::ROOM:
                s += "room: " + Room(a.value.number);
                ++i;
                break;
            case Assignment::Target::STATUS:
            {
                s += "status: {";
                bool f = true;
                while (i < set.size() && set[i].target == Assignment::Target::STATUS)
                {
                    s += std::string(f ? "" : ", ") + STATUS_NAMES[set[i].bit] + ": false";
                    f = false;
                    ++i;
                }
                s += "}";
                break;
            }
            default:
            {
                s += "player: {";
                bool f = true;
                while (i < set.size() && set[i].target >= Assignment::Target::PLAYER_CELL)
                {
                    const auto& p = set[i];
                    s += f ? "" : ", ";
                    f = false;
                    switch (p.target)
                    {
                    case Assignment::Target::PLAYER_CELL: s += "cell: [" + Hex(p.value.number, 2) + ", " + Hex(p.y, 2) + "]"; break;
                    case Assignment::Target::PLAYER_POSITION: s += "position: " + Value(p.value, 0); break;
                    case Assignment::Target::PLAYER_NO_DRAW: s += std::string("no_draw: ") + (p.value.number ? "true" : "false"); break;
                    case Assignment::Target::PLAYER_HEALTH: s += "health: " + Hex(p.value.number, 2); break;
                    default: s += "ground_height: from_heightmap"; break;
                    }
                    ++i;
                }
                s += "}";
                break;
            }
            }
        }
        return s + "}}";
    }

    std::vector<std::string> NamedComment(const char* what, int64_t v) const
    {
        std::vector<std::string> out;
        if (std::string(what) == "flag" && names.flag)
        {
            if (auto n = names.flag(v)) out.push_back(*n);
        }
        if (std::string(what) == "sound" && names.sound)
        {
            if (auto n = names.sound(v)) out.push_back(*n);
        }
        return out;
    }

    // One step's lines, the first starting with "- "
    void Step(const ItemUse::Step& s, const std::string& indent, std::vector<std::string>& out) const
    {
        const auto line = [&](const std::string& text, const std::vector<std::string>& comment = {})
        {
            out.push_back(D::WithComment(indent + "- " + text, comment));
        };
        switch (s.kind)
        {
        case Step::Kind::SUCCEED: line("succeed"); break;
        case Step::Kind::SUCCEED_POST: line("succeed: post"); break;
        case Step::Kind::FAIL: line("fail"); break;
        case Step::Kind::CONSUME: line("consume"); break;
        case Step::Kind::LIGHT_ROOM: line("light_room"); break;
        case Step::Kind::QUEUE_GAIA_ATTACK: line("queue_gaia_attack"); break;
        case Step::Kind::RESTART_BGM: line("restart_bgm"); break;
        case Step::Kind::REQUIRE: line("require: " + Test(s.test[0])); break;
        case Step::Kind::IF:
            out.push_back(indent + "- if: " + Test(s.test[0]));
            out.push_back(indent + "  then:");
            for (const auto& t : s.then) Step(t, indent + "    ", out);
            if (!s.otherwise.empty())
            {
                out.push_back(indent + "  else:");
                for (const auto& t : s.otherwise) Step(t, indent + "    ", out);
            }
            break;
        case Step::Kind::LET: line("let: {" + s.name + ": " + Value(s.operand, 0) + "}"); break;
        case Step::Kind::CALL: line("call: {helper: " + s.name + "}"); break;
        case Step::Kind::WAIT: line("wait: " + std::to_string(s.value)); break;
        case Step::Kind::SOUND: line("sound: " + Hex(s.value, 2), NamedComment("sound", s.value)); break;
        case Step::Kind::SET_FLAG: line("set_flag: " + Hex(s.value, 3), NamedComment("flag", s.value)); break;
        case Step::Kind::CLEAR_FLAG: line("clear_flag: " + Hex(s.value, 3), NamedComment("flag", s.value)); break;
        case Step::Kind::MESSAGE: line("message: " + Hex(s.value, 2)); break;
        case Step::Kind::DIALOGUE: line("dialogue: " + Hex(s.value, 3)); break;
        case Step::Kind::TILE_SWAP: line("tile_swap: " + std::to_string(s.value)); break;
        case Step::Kind::SET_ITEM:
            line("set_item: {item: " + Value(s.operand, 2) + ", count: " + std::to_string(s.value) + "}");
            break;
        case Step::Kind::INFLICT:
            line(s.name.empty() ? std::string("inflict: ") + STATUS_NAMES[s.value]
                                : "inflict: {local: " + s.name + ", mask: " + std::to_string(s.value) + "}");
            break;
        case Step::Kind::SET: line(Set(s.set).substr(1, Set(s.set).size() - 2)); break;
        case Step::Kind::HEALTH_ADD: line("health: {add: " + Value(s.operand, 4) + "}"); break;
        case Step::Kind::UNLOCK_DOOR:
            line(s.value == 0 ? std::string("unlock_door: sprite")
                              : "unlock_door: {tileswap: player.ground_type-" + std::to_string(s.value) + "}");
            break;
        case Step::Kind::DRAIN:
            line(StrPrintf("drain_health_for_gold: {step: %s, gold: %lld, floor: %s, sound: %s, wait: %lld}",
                Hex(s.drain.step, 3).c_str(), static_cast<long long>(s.drain.gold), Hex(s.drain.floor, 2).c_str(),
                Hex(s.drain.sound, 2).c_str(), static_cast<long long>(s.drain.wait)));
            break;
        case Step::Kind::FADE_OUT: line("fade: {out: dark}"); break;
        case Step::Kind::LOAD_ROOM: line(std::string("load_room: {display: fade_in, bell: ") + (s.value ? "true" : "false") + "}"); break;
        }
    }

    void Steps(const std::vector<ItemUse::Step>& steps, const std::string& indent, std::vector<std::string>& out) const
    {
        for (const auto& s : steps)
        {
            Step(s, indent, out);
        }
    }

    static void BlockScalar(std::vector<std::string>& out, const std::string& indent, const std::string& key, const std::string& text)
    {
        const bool leading_space = !text.empty() && text.front() == ' ';
        const bool ends = !text.empty() && text.back() == '\n';
        out.push_back(indent + key + (leading_space ? ": |2" : ": |") + (!ends ? "-" : ""));
        std::istringstream lines(text);
        std::string l;
        while (std::getline(lines, l))
        {
            out.push_back(l.empty() ? std::string() : indent + "  " + l);
        }
    }

    static std::string BytesText(const std::vector<uint8_t>& bytes)
    {
        std::string text;
        for (std::size_t i = 0; i < bytes.size(); ++i)
        {
            text += StrPrintf(i == 0 ? "%02X" : (i % 2 == 0 ? " %02X" : "%02X"), bytes[i]);
        }
        return text;
    }

    static void RawLines(const Raw& raw, const std::string& indent, std::vector<std::string>& out)
    {
        out.push_back(indent + "Raw:");
        if (raw.bytes)
        {
            out.push_back(indent + "  bytes: \"" + BytesText(*raw.bytes) + "\"");
        }
        else
        {
            BlockScalar(out, indent + "  ", "asm", raw.text.value_or(""));
        }
        if (!raw.reason.empty())
        {
            YAML::Emitter e;
            e << YAML::DoubleQuoted << raw.reason;
            out.push_back(indent + "  reason: " + e.c_str());
        }
    }

    void PassLines(const std::string& key, const Pass& p, std::vector<std::string>& out) const
    {
        out.push_back(key + ":");
        if (p.lua)
        {
            BlockScalar(out, "  ", "Lua", *p.lua);
            return;
        }
        if (p.raw)
        {
            RawLines(*p.raw, "  ", out);
            return;
        }
        out.push_back("  Do:");
        Steps(p.steps, "    ", out);
        if (!p.data.empty())
        {
            out.push_back("  Data:");
            for (const auto& [name, bytes] : p.data)
            {
                std::string s = "    " + name + ": [";
                for (std::size_t i = 0; i < bytes.size(); ++i)
                {
                    s += (i ? ", " : "") + Hex(bytes[i], 2);
                }
                out.push_back(s + "]");
            }
        }
    }

    const Names& names;
};

std::string JoinLines(const std::vector<std::string>& lines)
{
    std::string s;
    for (const auto& l : lines)
    {
        s += l + "\n";
    }
    return s;
}

YAML::Node LoadOne(const std::string& yaml, const std::string& where)
{
    std::vector<YAML::Node> documents;
    try
    {
        documents = YAML::LoadAll(yaml);
    }
    catch (const YAML::Exception& e)
    {
        throw std::runtime_error((where.empty() ? std::string() : where + ": ") + e.what());
    }
    if (documents.size() != 1)
    {
        throw std::runtime_error((where.empty() ? std::string() : where + ": ") + "must hold one YAML document");
    }
    return documents[0];
}

// ---------------------------------------------------------------------------------------------
// Checking

struct Flow
{
    Context context;
    const std::map<std::string, std::vector<uint8_t>>* data;
    const Module* module;
    std::string where;
};

[[noreturn]] void Refuse(const Flow& f, const std::string& path, const std::string& message)
{
    throw std::runtime_error((f.where.empty() ? std::string() : f.where + ": ") + path + ": " + message);
}

void CheckLocals(const Flow& f, const std::string& path, const Value& v, const std::set<std::string>& defined)
{
    if (v.kind == Value::Kind::LOCAL && !defined.count(v.name))
    {
        Refuse(f, path, "reads local " + v.name + " before a let gives it");
    }
    if (v.kind == Value::Kind::TABLE)
    {
        if (!defined.count(v.index))
        {
            Refuse(f, path, "reads local " + v.index + " before a let gives it");
        }
        if (!f.data || !f.data->count(v.name))
        {
            Refuse(f, path, "reads table " + v.name + ", which the pass's Data doesn't hold");
        }
    }
    if ((v.kind == Value::Kind::RANDOM || v.kind == Value::Kind::PLAYER_POSITION) && false)
    {
        return;
    }
}

void CheckTest(const Flow& f, const std::string& path, const Test& t, const std::set<std::string>& defined)
{
    for (std::size_t i = 0; i < t.children.size(); ++i)
    {
        CheckTest(f, Item(path, i), t.children[i], defined);
    }
    if (t.kind == Test::Kind::LOCAL && !defined.count(t.local))
    {
        Refuse(f, path, "tests local " + t.local + " before a let gives it");
    }
    if ((t.kind == Test::Kind::ALL || t.kind == Test::Kind::ANY) && t.children.empty())
    {
        Refuse(f, path, "must hold a test");
    }
    if (t.kind == Test::Kind::NOT && t.children.size() != 1)
    {
        Refuse(f, path, "must hold one test");
    }
}

// The last test a require's test runs (its list's last), for light_room's rule
const Test& LastTest(const Test& t)
{
    return t.kind == Test::Kind::ALL && !t.children.empty() ? LastTest(t.children.back()) : t;
}

// Checks steps; returns whether every path through them ends in an exit
bool CheckFlow(const Flow& f, const std::string& path, const std::vector<Step>& steps, std::set<std::string> defined)
{
    const bool pre = f.context == Context::PRE;
    for (std::size_t i = 0; i < steps.size(); ++i)
    {
        const Step& s = steps[i];
        const std::string at = Item(path, i);
        const auto refused = [&](const std::string& what)
        {
            Refuse(f, at, what + (pre ? " can't run in a Pre (the menu is shown)" : " can't run in a Post (the menu has closed)"));
        };
        switch (s.kind)
        {
        case Step::Kind::SUCCEED:
        case Step::Kind::SUCCEED_POST:
        case Step::Kind::FAIL:
            if (!pre)
            {
                refused("an exit");
            }
            if (i + 1 != steps.size())
            {
                Refuse(f, Item(path, i + 1), "is never reached (an exit ends the pass)");
            }
            return true;
        case Step::Kind::REQUIRE:
            if (!pre)
            {
                refused("require (its failure is an exit)");
            }
            CheckTest(f, at, s.test[0], defined);
            break;
        case Step::Kind::CONSUME:
            if (!pre) refused("consume");
            break;
        case Step::Kind::MESSAGE:
            if (!pre) refused("message");
            break;
        case Step::Kind::FADE_OUT:
        case Step::Kind::LOAD_ROOM:
        case Step::Kind::DIALOGUE:
        case Step::Kind::RESTART_BGM:
        case Step::Kind::TILE_SWAP:
        case Step::Kind::UNLOCK_DOOR:
            if (pre) refused("a room or screen step");
            break;
        case Step::Kind::LIGHT_ROOM:
            if (!pre) refused("light_room");
            if (i == 0 || steps[i - 1].kind != Step::Kind::REQUIRE || LastTest(steps[i - 1].test[0]).kind != Test::Kind::LANTERN_UNLIT)
            {
                Refuse(f, at, "must follow a require whose last test is lantern: unlit (it lights the flag that test found)");
            }
            break;
        case Step::Kind::IF:
        {
            CheckTest(f, at, s.test[0], defined);
            const bool a = CheckFlow(f, Join(at, "then"), s.then, defined);
            const bool b = !s.otherwise.empty() && CheckFlow(f, Join(at, "else"), s.otherwise, defined);
            if (a && b)
            {
                if (i + 1 != steps.size())
                {
                    Refuse(f, Item(path, i + 1), "is never reached (both branches end the pass)");
                }
                return true;
            }
            break;
        }
        case Step::Kind::LET:
            if (s.operand.kind == Value::Kind::PLAYER_POSITION && pre)
            {
                refused("a position's let");
            }
            CheckLocals(f, at, s.operand, defined);
            defined.insert(s.name);
            break;
        case Step::Kind::CALL:
            if (f.module && !f.module->helpers.count(s.name))
            {
                Refuse(f, at, "calls helper " + s.name + ", which items/item_use.yaml doesn't have");
            }
            break;
        case Step::Kind::SET_ITEM:
        case Step::Kind::HEALTH_ADD:
            CheckLocals(f, at, s.operand, defined);
            if (s.kind == Step::Kind::SET_ITEM && s.operand.kind != Value::Kind::NUMBER && s.operand.kind != Value::Kind::TABLE)
            {
                Refuse(f, at, "must give an item or a table's byte");
            }
            if (s.kind == Step::Kind::HEALTH_ADD && s.operand.kind != Value::Kind::NUMBER && s.operand.kind != Value::Kind::MAX_HEALTH)
            {
                Refuse(f, at, "must add a number or a maximum health's part");
            }
            break;
        case Step::Kind::INFLICT:
            if (!s.name.empty() && !defined.count(s.name))
            {
                Refuse(f, at, "reads local " + s.name + " before a let gives it");
            }
            break;
        case Step::Kind::SET:
            for (std::size_t k = 0; k < s.set.size(); ++k)
            {
                const auto& a = s.set[k];
                if (pre && (a.target == Assignment::Target::ROOM || a.target == Assignment::Target::PLAYER_CELL ||
                            a.target == Assignment::Target::PLAYER_POSITION || a.target == Assignment::Target::PLAYER_NO_DRAW ||
                            a.target == Assignment::Target::PLAYER_GROUND_HEIGHT))
                {
                    refused("a room or place write");
                }
                CheckLocals(f, Join(at, "set"), a.value, defined);
            }
            break;
        default:
            break;
        }
    }
    return false;
}

bool Reaches(const std::vector<Step>& steps, Step::Kind kind)
{
    for (const auto& s : steps)
    {
        if (s.kind == kind)
        {
            return true;
        }
        if (s.kind == Step::Kind::IF && (Reaches(s.then, kind) || Reaches(s.otherwise, kind)))
        {
            return true;
        }
    }
    return false;
}

Test NormaliseTest(const Test& in)
{
    Test t = in;
    for (auto& c : t.children)
    {
        c = NormaliseTest(c);
    }
    if (t.kind == Test::Kind::ALL)
    {
        std::vector<Test> flat;
        for (const auto& c : t.children)
        {
            if (c.kind == Test::Kind::ALL)
            {
                flat.insert(flat.end(), c.children.begin(), c.children.end());
            }
            else
            {
                flat.push_back(c);
            }
        }
        t.children = flat;
        if (t.children.size() == 1)
        {
            return t.children[0];
        }
    }
    const auto norm = [](Comparison& c)
    {
        if (c.op == Comparison::Op::RANGE && c.values[0] == c.values[1])
        {
            c.op = Comparison::Op::EQ;
            c.values.resize(1);
        }
        if (c.op == Comparison::Op::ONE_OF && c.values.size() == 1)
        {
            c.op = Comparison::Op::EQ;
        }
    };
    for (auto& [f, c] : t.player)
    {
        norm(c);
    }
    if (t.kind == Test::Kind::LOCAL)
    {
        norm(t.comparison);
    }
    return t;
}

std::vector<Step> NormaliseSteps(const std::vector<Step>& in)
{
    std::vector<Step> out = in;
    for (auto& s : out)
    {
        for (auto& t : s.test)
        {
            t = NormaliseTest(t);
        }
        s.then = NormaliseSteps(s.then);
        s.otherwise = NormaliseSteps(s.otherwise);
    }
    return out;
}

void ValidateTest(const Test& t, const Limits& limits, const std::string& where)
{
    for (const auto& c : t.children)
    {
        ValidateTest(c, limits, where);
    }
    for (const auto v : t.set) if (v >= limits.flag_count) throw std::runtime_error(where + ": tests flag " + Hex(v, 3) + ", past the game's flags");
    for (const auto v : t.clear) if (v >= limits.flag_count) throw std::runtime_error(where + ": tests flag " + Hex(v, 3) + ", past the game's flags");
    if (t.kind == Test::Kind::ROOM && t.room >= limits.room_count)
    {
        throw std::runtime_error(where + StrPrintf(": tests room %lld, past the game's rooms", static_cast<long long>(t.room)));
    }
}

void ValidateSteps(const std::vector<Step>& steps, const Limits& limits, const std::string& where)
{
    for (const auto& s : steps)
    {
        for (const auto& t : s.test) ValidateTest(t, limits, where);
        ValidateSteps(s.then, limits, where);
        ValidateSteps(s.otherwise, limits, where);
        if ((s.kind == Step::Kind::SET_FLAG || s.kind == Step::Kind::CLEAR_FLAG) && s.value >= limits.flag_count)
        {
            throw std::runtime_error(where + ": writes flag " + Hex(s.value, 3) + ", past the game's flags");
        }
        if (s.kind == Step::Kind::SET_ITEM && s.operand.kind == Value::Kind::NUMBER && s.operand.number >= limits.item_count)
        {
            throw std::runtime_error(where + ": sets item " + Hex(s.operand.number, 2) + ", past the game's items");
        }
        for (const auto& a : s.set)
        {
            if (a.target == Assignment::Target::ROOM && a.value.number >= limits.room_count)
            {
                throw std::runtime_error(where + StrPrintf(": sets room %lld, past the game's rooms", static_cast<long long>(a.value.number)));
            }
        }
    }
}

void RemapSteps(std::vector<Step>& steps, const std::function<std::optional<int64_t>(int64_t)>& mapping)
{
    const auto map = [&](int64_t room)
    {
        const auto to = mapping(room);
        if (!to)
        {
            throw std::runtime_error(StrPrintf("an item's handler names room %lld, which is gone", static_cast<long long>(room)));
        }
        return *to;
    };
    std::function<void(Test&)> test = [&](Test& t)
    {
        for (auto& c : t.children) test(c);
        if (t.kind == Test::Kind::ROOM) t.room = map(t.room);
    };
    for (auto& s : steps)
    {
        for (auto& t : s.test) test(t);
        RemapSteps(s.then, mapping);
        RemapSteps(s.otherwise, mapping);
        for (auto& a : s.set)
        {
            if (a.target == Assignment::Target::ROOM) a.value.number = map(a.value.number);
        }
    }
}

} // namespace

std::optional<int> FindStatus(const std::string& name)
{
    for (int i = 0; i < 5; ++i)
    {
        if (name == STATUS_NAMES[i])
        {
            return i;
        }
    }
    return std::nullopt;
}

bool Comparison::Holds(int64_t v) const
{
    switch (op)
    {
    case Op::EQ: return v == values[0];
    case Op::RANGE: return v >= values[0] && v <= values[1];
    case Op::MIN: return v >= values[0];
    case Op::MAX: return v <= values[0];
    case Op::ONE_OF: return std::find(values.begin(), values.end(), v) != values.end();
    case Op::ANY_BITS: return (v & values[0]) != 0;
    case Op::MASK_EQ: return (v & values[0]) == values[1];
    }
    return false;
}

int64_t ExploredPercent::Percent(int64_t count) const
{
    if (divisor == 0)
    {
        return cap;
    }
    const int64_t p = (count + start) * scale / divisor;
    return p > cap ? cap : p;
}

RoomNames RoomNames::Numbered(int64_t count)
{
    RoomNames r;
    r.name = [count](int64_t room) -> std::optional<std::string>
    {
        return room >= 0 && room < count ? std::optional<std::string>(StrPrintf("Room%03d", static_cast<int>(room))) : std::nullopt;
    };
    r.index = [count](const std::string& name) -> std::optional<int64_t>
    {
        if (name.size() < 7 || name.compare(0, 4, "Room") != 0 || !std::all_of(name.begin() + 4, name.end(), ::isdigit))
        {
            return std::nullopt;
        }
        const int64_t v = std::stoll(name.substr(4));
        return v < count && StrPrintf("Room%03d", static_cast<int>(v)) == name ? std::optional<int64_t>(v) : std::nullopt;
    };
    return r;
}

Names Names::Default(const RoomNames& rooms)
{
    Names n;
    n.rooms = rooms;
    const auto conditions = Conditions::Names::Default();
    n.flag = conditions.flag;
    n.sound = conditions.sound;
    n.item = conditions.item;
    return n;
}

std::string GetFileName(int64_t index)
{
    return StrPrintf("Item%03d.yaml", static_cast<int>(index));
}

Entry FromYaml(const std::string& yaml, const RoomNames& rooms, const std::string& where)
{
    const YAML::Node root = LoadOne(yaml, where);
    Reader r(rooms, where);
    const auto keys = r.Keys(root, "", { "Index", "Name", "Pre", "Post" }, "an item's handler");
    if (!Has(keys, "Index"))
    {
        r.Fail(root, "", "must have Index");
    }
    if (!Has(keys, "Pre"))
    {
        r.Fail(root, "", "must have Pre (a Post runs only after a Pre arms it)");
    }
    Entry e;
    e.index = r.Int(root["Index"], "Index", 0, MAX_INDEX, "an item id (0-$7E)");
    if (Has(keys, "Name"))
    {
        e.name = r.Scalar(root["Name"], "Name", "a name");
        if (!IsName(e.name))
        {
            r.Fail(root["Name"], "Name", "must be a name ([A-Za-z_][A-Za-z0-9_]{0,63})");
        }
    }
    e.pre = r.ReadPass(root["Pre"], "Pre");
    if (Has(keys, "Post"))
    {
        e.post = r.ReadPass(root["Post"], "Post");
    }
    Check(e, where);
    return e;
}

void CheckSteps(const std::vector<Step>& steps, Context context, bool needs_exit, const std::string& where,
    const std::map<std::string, std::vector<uint8_t>>& data)
{
    Flow f{ context, &data, nullptr, where };
    const bool exits = CheckFlow(f, context == Context::PRE ? "Pre.Do" : "Post.Do", steps, {});
    if (needs_exit && !exits)
    {
        Refuse(f, "Pre.Do", "has a path that doesn't end in an exit (succeed, succeed: post or fail)");
    }
}

void Check(const Entry& entry, const std::string& where, const Module* module)
{
    const std::string at = where;
    if (entry.index < 0 || entry.index > MAX_INDEX)
    {
        throw std::runtime_error(at + ": Index: must be an item id (0-$7E)");
    }
    if (!entry.name.empty() && !IsName(entry.name))
    {
        throw std::runtime_error(at + ": Name: must be a name");
    }
    if (!entry.pre)
    {
        throw std::runtime_error(at + ": must have Pre");
    }
    for (const auto* pass : { &*entry.pre, entry.post ? &*entry.post : nullptr })
    {
        if (!pass)
        {
            continue;
        }
        const int bodies = (!pass->steps.empty()) + pass->lua.has_value() + pass->raw.has_value();
        if (bodies != 1)
        {
            throw std::runtime_error(at + ": " + (pass == &*entry.pre ? "Pre" : "Post") + ": must have one of Do, Lua and Raw");
        }
        if (!pass->data.empty() && pass->steps.empty())
        {
            throw std::runtime_error(at + ": " + (pass == &*entry.pre ? "Pre" : "Post") + ": has Data without Do");
        }
    }
    if (!entry.pre->steps.empty())
    {
        Flow f{ Context::PRE, &entry.pre->data, module, at };
        if (!CheckFlow(f, "Pre.Do", entry.pre->steps, {}))
        {
            Refuse(f, "Pre.Do", "has a path that doesn't end in an exit (succeed, succeed: post or fail)");
        }
        if (entry.post && !ArmsPost(entry.pre->steps))
        {
            Refuse(f, "Post", "is never run: no path of Pre ends in succeed: post");
        }
    }
    if (entry.post && !entry.post->steps.empty())
    {
        Flow f{ Context::POST, &entry.post->data, module, at };
        CheckFlow(f, "Post.Do", entry.post->steps, {});
    }
}

std::string ToYaml(const Entry& entry, const Names& names)
{
    Check(entry, GetFileName(entry.index));
    Writer w(names);
    std::vector<std::string> out;
    std::string item_name;
    if (names.item)
    {
        if (auto n = names.item(entry.index)) item_name = *n;
    }
    out.push_back(D::WithComment("Index: " + std::to_string(entry.index), item_name.empty() ? std::vector<std::string>{}
                                                                                            : std::vector<std::string>{ item_name }));
    if (!entry.name.empty())
    {
        out.push_back("Name: " + entry.name);
    }
    w.PassLines("Pre", *entry.pre, out);
    if (entry.post)
    {
        w.PassLines("Post", *entry.post, out);
    }
    return JoinLines(out);
}

Pass PassFromYaml(const std::string& yaml, Context context, const RoomNames& rooms, const std::string& where)
{
    const YAML::Node root = LoadOne(yaml, where);
    Reader r(rooms, where);
    Pass p = r.ReadPass(root, "");
    if (!p.lua && !p.raw)
    {
        CheckSteps(p.steps, context, context == Context::PRE, where, p.data);
    }
    return p;
}

std::string PassToYaml(const Pass& pass, const Names& names)
{
    Writer w(names);
    std::vector<std::string> out;
    w.PassLines("P", pass, out);
    std::string s;
    for (std::size_t i = 1; i < out.size(); ++i)
    {
        s += (out[i].size() >= 2 ? out[i].substr(2) : out[i]) + "\n";
    }
    return s;
}

Pass NormalisePass(const Pass& pass)
{
    Entry e;
    e.pre = pass;
    return *Normalise(e).pre;
}

Module ModuleFromYaml(const std::string& yaml, const RoomNames& rooms, const std::string& where)
{
    const YAML::Node root = LoadOne(yaml, where);
    Reader r(rooms, where);
    const auto keys = r.Keys(root, "", { "NothingHappened", "MenuText", "Helpers", "Tests", "Unreachable", "Order" }, "the item-use module");
    if (!Has(keys, "NothingHappened"))
    {
        r.Fail(root, "", "must have NothingHappened");
    }
    Module m;
    m.nothing_happened = r.Int(root["NothingHappened"], "NothingHappened", 0, MAX_STRING, "a main string");
    if (Has(keys, "MenuText"))
    {
        const YAML::Node list = root["MenuText"];
        if (!list.IsSequence())
        {
            r.Fail(list, "MenuText", "must be a list");
        }
        for (std::size_t i = 0; i < list.size(); ++i)
        {
            const std::string at = Item("MenuText", i);
            const auto mk = r.Keys(list[i], at, { "Item", "String", "ExploredPercent" }, "a menu text");
            if (!Has(mk, "Item") || Has(mk, "String") == Has(mk, "ExploredPercent"))
            {
                r.Fail(list[i], at, "must have Item and one of String and ExploredPercent");
            }
            MenuText t;
            t.item = r.Int(list[i]["Item"], Join(at, "Item"), 0, 0xFF, "an item id");
            if (Has(mk, "String"))
            {
                t.string = r.Int(list[i]["String"], Join(at, "String"), 0, MAX_STRING, "a main string");
            }
            else
            {
                const YAML::Node ep = list[i]["ExploredPercent"];
                const std::string ap = Join(at, "ExploredPercent");
                const auto ek = r.Keys(ep, ap, { "String", "Flags", "Start", "Scale", "Divisor", "Cap" }, "the explored percentage");
                if (ek.size() != 6)
                {
                    r.Fail(ep, ap, "must give String, Flags, Start, Scale, Divisor and Cap");
                }
                ExploredPercent e;
                e.string = r.Int(ep["String"], Join(ap, "String"), 0, MAX_STRING, "a main string");
                e.flags = r.Int(ep["Flags"], Join(ap, "Flags"), 1, 0x10000, "a count of room-visited flags");
                e.start = r.Int(ep["Start"], Join(ap, "Start"), -128, 127, "a start (moveq: -128 to 127)");
                e.scale = r.Int(ep["Scale"], Join(ap, "Scale"), 0, 0xFFFF, "a scale");
                e.divisor = r.Int(ep["Divisor"], Join(ap, "Divisor"), 1, 0xFFFF, "a divisor");
                e.cap = r.Int(ep["Cap"], Join(ap, "Cap"), 0, 127, "a cap (moveq: 0 to 127)");
                t.explored = e;
            }
            m.menu_text.push_back(t);
        }
    }
    if (Has(keys, "Helpers"))
    {
        const YAML::Node hs = root["Helpers"];
        for (const auto& name : r.Keys(hs, "Helpers", {}, "the helpers"))
        {
            const std::string at = Join("Helpers", name);
            if (!IsName(name))
            {
                r.Fail(hs, "Helpers", "names a helper badly: " + name);
            }
            const YAML::Node h = hs[name];
            const auto hk = r.Keys(h, at, { "File", "After", "Do" }, "a helper");
            if (!Has(hk, "Do"))
            {
                r.Fail(h, at, "must have Do");
            }
            Helper helper;
            helper.file = r.Location("a helper", h, at, helper.after);
            helper.steps = r.ReadSteps(h["Do"], Join(at, "Do"));
            CheckSteps(helper.steps, Context::PRE, false, where + ": " + at);
            for (const auto& s : helper.steps)
            {
                if (s.kind == Step::Kind::SUCCEED || s.kind == Step::Kind::SUCCEED_POST || s.kind == Step::Kind::FAIL ||
                    s.kind == Step::Kind::REQUIRE || s.kind == Step::Kind::CALL || s.kind == Step::Kind::CONSUME)
                {
                    r.Fail(h["Do"], Join(at, "Do"), "can't hold an exit, a require, a call or consume (a helper returns to its caller)");
                }
            }
            m.helpers.emplace(name, helper);
        }
    }
    if (Has(keys, "Tests"))
    {
        const YAML::Node ts = root["Tests"];
        for (const auto& name : r.Keys(ts, "Tests", { "lantern", "life_stock_nearby" }, "the shared tests"))
        {
            const std::string at = Join("Tests", name);
            const YAML::Node t = ts[name];
            SharedTest test;
            test.file = r.Location("a shared test", t, at, test.after);
            const std::vector<std::string> allowed = name == "life_stock_nearby" ? std::vector<std::string>{ "File", "After", "Item", "Slots", "Sound" }
                                                                                 : std::vector<std::string>{ "File", "After" };
            const auto tk = r.Keys(t, at, allowed, "a shared test");
            if (tk.size() != allowed.size())
            {
                r.Fail(t, at, "must give every key of its kind");
            }
            if (name == "life_stock_nearby")
            {
                test.values["Item"] = r.Int(t["Item"], Join(at, "Item"), 0, 0xFF, "an item id");
                test.values["Slots"] = r.Int(t["Slots"], Join(at, "Slots"), 1, 15, "a slot count (1-15)");
                test.values["Sound"] = r.Int(t["Sound"], Join(at, "Sound"), 0, MAX_SOUND, "a sound");
            }
            m.tests.emplace(name, test);
        }
    }
    if (Has(keys, "Unreachable"))
    {
        const YAML::Node list = root["Unreachable"];
        if (!list.IsSequence())
        {
            r.Fail(list, "Unreachable", "must be a list");
        }
        for (std::size_t i = 0; i < list.size(); ++i)
        {
            const std::string at = Item("Unreachable", i);
            const auto uk = r.Keys(list[i], at, { "File", "After", "Size" }, "unreachable code");
            if (uk.size() != 3)
            {
                r.Fail(list[i], at, "must give File, After and Size");
            }
            Unreachable u;
            u.file = r.Location("unreachable code", list[i], at, u.after);
            u.size = r.Int(list[i]["Size"], Join(at, "Size"), 2, 0x10000, "a size in bytes");
            m.unreachable.push_back(u);
        }
    }
    if (Has(keys, "Order"))
    {
        const YAML::Node o = root["Order"];
        const auto ok = r.Keys(o, "Order", { "pre", "post" }, "the tables' order");
        for (const auto& k : ok)
        {
            const YAML::Node list = o[k];
            if (!list.IsSequence())
            {
                r.Fail(list, Join("Order", k), "must be a list of item ids");
            }
            auto& out = k == "pre" ? m.order_pre : m.order_post;
            for (std::size_t i = 0; i < list.size(); ++i)
            {
                out.push_back(r.Int(list[i], Item(Join("Order", k), i), 0, MAX_INDEX, "an item id"));
            }
        }
    }
    return m;
}

std::string ModuleToYaml(const Module& m, const Names& names)
{
    Writer w(names);
    std::vector<std::string> out;
    out.push_back("NothingHappened: " + Hex(m.nothing_happened, 2));
    if (!m.menu_text.empty())
    {
        out.push_back("MenuText:");
        for (const auto& t : m.menu_text)
        {
            std::string item;
            if (names.item)
            {
                if (auto n = names.item(t.item)) item = *n;
            }
            const std::vector<std::string> comment = item.empty() ? std::vector<std::string>{} : std::vector<std::string>{ item };
            if (t.explored)
            {
                const auto& e = *t.explored;
                out.push_back(D::WithComment("  - Item: " + Hex(t.item, 2), comment));
                out.push_back(StrPrintf("    ExploredPercent: {String: %s, Flags: %lld, Start: %lld, Scale: %lld, Divisor: %lld, Cap: %lld}",
                    Hex(e.string, 2).c_str(), static_cast<long long>(e.flags), static_cast<long long>(e.start),
                    static_cast<long long>(e.scale), static_cast<long long>(e.divisor), static_cast<long long>(e.cap)));
            }
            else
            {
                out.push_back(D::WithComment("  - {Item: " + Hex(t.item, 2) + ", String: " + Hex(t.string, 2) + "}", comment));
            }
        }
    }
    if (!m.helpers.empty())
    {
        out.push_back("Helpers:");
        for (const auto& [name, h] : m.helpers)
        {
            out.push_back("  " + name + ":");
            out.push_back("    File: " + h.file);
            out.push_back("    After: " + h.after);
            out.push_back("    Do:");
            w.Steps(h.steps, "      ", out);
        }
    }
    if (!m.tests.empty())
    {
        out.push_back("Tests:");
        for (const auto& [name, t] : m.tests)
        {
            std::string s = "  " + name + ": {File: " + t.file + ", After: " + t.after;
            if (name == "life_stock_nearby")
            {
                s += StrPrintf(", Item: %lld, Slots: %lld, Sound: %s", static_cast<long long>(t.values.at("Item")),
                    static_cast<long long>(t.values.at("Slots")), Hex(t.values.at("Sound"), 2).c_str());
            }
            out.push_back(s + "}");
        }
    }
    if (!m.unreachable.empty())
    {
        out.push_back("Unreachable:");
        for (const auto& u : m.unreachable)
        {
            out.push_back(StrPrintf("  - {File: %s, After: %s, Size: %d}", u.file.c_str(), u.after.c_str(),
                static_cast<int>(u.size)));
        }
    }
    if (!m.order_pre.empty() || !m.order_post.empty())
    {
        const auto list = [](const std::vector<int64_t>& v)
        {
            std::string s = "[";
            for (std::size_t i = 0; i < v.size(); ++i) s += (i ? ", " : "") + std::to_string(v[i]);
            return s + "]";
        };
        out.push_back("Order: {pre: " + list(m.order_pre) + ", post: " + list(m.order_post) + "}");
    }
    return JoinLines(out);
}

Entry Normalise(const Entry& entry)
{
    Entry e = entry;
    if (e.pre) e.pre->steps = NormaliseSteps(e.pre->steps);
    if (e.post) e.post->steps = NormaliseSteps(e.post->steps);
    return e;
}

void Validate(const Entry& entry, const Limits& limits, const std::string& where)
{
    if (entry.index >= limits.item_count)
    {
        throw std::runtime_error(where + StrPrintf(": Index: item %lld is past the game's items", static_cast<long long>(entry.index)));
    }
    if (entry.pre) ValidateSteps(entry.pre->steps, limits, where);
    if (entry.post) ValidateSteps(entry.post->steps, limits, where);
}

Entry RemapRooms(const Entry& entry, const std::function<std::optional<int64_t>(int64_t)>& mapping)
{
    Entry e = entry;
    if (e.pre) RemapSteps(e.pre->steps, mapping);
    if (e.post) RemapSteps(e.post->steps, mapping);
    return e;
}

bool ArmsPost(const std::vector<Step>& steps)
{
    return Reaches(steps, Step::Kind::SUCCEED_POST);
}

bool Consumes(const std::vector<Step>& steps)
{
    return Reaches(steps, Step::Kind::CONSUME);
}

std::map<std::string, std::string> AllToYaml(const ItemUseData& data, const Names& names)
{
    std::map<std::string, std::string> out;
    out.emplace(MODULE_FILE, ModuleToYaml(data.module, names));
    for (const auto& [index, e] : data.entries)
    {
        if (index != e.index)
        {
            throw std::runtime_error(StrPrintf("item use: entry %lld holds Index %lld", static_cast<long long>(index), static_cast<long long>(e.index)));
        }
        Check(e, std::string(FOLDER) + "/" + GetFileName(index), &data.module);
        out.emplace(std::string(FOLDER) + "/" + GetFileName(index), ToYaml(e, names));
    }
    return out;
}

ItemUseData AllFromYaml(const std::map<std::string, std::string>& files, const RoomNames& rooms, const std::string& where_prefix)
{
    ItemUseData data;
    const auto module = files.find(MODULE_FILE);
    if (module == files.cend())
    {
        throw std::runtime_error(where_prefix + MODULE_FILE + " is missing");
    }
    data.module = ModuleFromYaml(module->second, rooms, where_prefix + MODULE_FILE);
    const std::string folder = std::string(FOLDER) + "/";
    for (const auto& [path, text] : files)
    {
        if (path == MODULE_FILE)
        {
            continue;
        }
        if (path.compare(0, folder.size(), folder) != 0)
        {
            throw std::runtime_error(where_prefix + path + ": isn't an item-use file (items/use/ItemNNN.yaml or " + MODULE_FILE + ")");
        }
        Entry e = FromYaml(text, rooms, where_prefix + path);
        if (path.substr(folder.size()) != GetFileName(e.index))
        {
            throw std::runtime_error(where_prefix + path + ": holds Index " + std::to_string(e.index) + ", so must be named " + GetFileName(e.index));
        }
        Check(e, where_prefix + path, &data.module);
        data.entries.emplace(e.index, e);
    }
    for (const auto& [item, list] : { std::pair{ "pre", &data.module.order_pre }, std::pair{ "post", &data.module.order_post } })
    {
        if (list->empty())
        {
            continue;
        }
        std::vector<int64_t> have;
        for (const auto& [index, e] : data.entries)
        {
            if (std::string(item) == "pre" || e.post)
            {
                have.push_back(index);
            }
        }
        std::vector<int64_t> sorted = *list;
        std::sort(sorted.begin(), sorted.end());
        if (sorted != have)
        {
            throw std::runtime_error(where_prefix + MODULE_FILE + ": Order." + item + " must list each item with a " +
                (std::string(item) == "pre" ? "Pre" : "Post") + " once");
        }
    }
    return data;
}

} // namespace ItemUse
} // namespace Landstalker
