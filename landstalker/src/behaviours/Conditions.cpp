#include <landstalker/behaviours/Conditions.h>

#include "ConditionYaml.h"
#include <landstalker/misc/Labels.h>
#include <landstalker/misc/Utils.h>

#include <yaml-cpp/yaml.h>

#include <algorithm>
#include <array>
#include <regex>
#include <set>
#include <sstream>
#include <stdexcept>

namespace Landstalker {
namespace Conditions {

namespace {

constexpr uint8_t BOTH = ON_PLAYER | ON_ENTITY;

// In the Field order, which is the order a field map is written in. The last two columns:
// spawn_writable (a room action writes it to an entity) and room_action_only.
const std::array<FieldInfo, static_cast<std::size_t>(Field::COUNT)> FIELDS = { {
    { Field::X,                 "x",                 ValueType::NUMBER,      0, 0xFFFF,   BOTH,       false, 2, false, false },
    { Field::Y,                 "y",                 ValueType::NUMBER,      0, 0xFFFF,   BOTH,       false, 2, false, false },
    { Field::CELL,              "cell",              ValueType::CELL,        0, 0xFFFF,   BOTH,       false, 2, true,  false },
    { Field::SUB_X,             "sub_x",             ValueType::NUMBER,      0, 15,       BOTH,       false, 0, false, false },
    { Field::SUB_Y,             "sub_y",             ValueType::NUMBER,      0, 15,       BOTH,       false, 0, false, false },
    { Field::FINE_X,            "fine_x",            ValueType::NUMBER,      0, 0xFFFFF,  BOTH,       false, 2, false, false },
    { Field::FINE_Y,            "fine_y",            ValueType::NUMBER,      0, 0xFFFFF,  BOTH,       false, 2, false, false },
    { Field::Z,                 "z",                 ValueType::NUMBER,      0, 0xFFFF,   BOTH,       false, 2, true,  false },
    { Field::Z_LOW,             "z_low",             ValueType::NUMBER,      0, 0xFF,     BOTH,       false, 2, false, false },
    { Field::FLOOR,             "floor",             ValueType::NUMBER,      0, 0xFFFF,   BOTH,       false, 2, false, false },
    { Field::ON_FLOOR,          "on_floor",          ValueType::BOOL,        0, 1,        BOTH,       false, 0, false, false },
    { Field::FACING,            "facing",            ValueType::FACING,      0, 3,        ON_PLAYER,  false, 0, true,  false },
    { Field::ACTION,            "action",            ValueType::NUMBER,      0, 0xFFFF,   BOTH,       false, 4, false, false },
    { Field::PREVIOUS_ACTION,   "previous_action",   ValueType::NUMBER,      0, 0xFFFF,   BOTH,       false, 4, false, false },
    { Field::FALL_JUMP_RATE,    "fall_jump_rate",    ValueType::NUMBER,      0, 0xFFFF,   ON_PLAYER,  false, 4, false, false },
    { Field::HURT_TIMER,        "hurt_timer",        ValueType::NUMBER,      0, 0xFF,     ON_PLAYER,  false, 2, false, false },
    { Field::SPECIAL_ANIMATION, "special_animation", ValueType::NUMBER,      0, 0xFF,     ON_PLAYER,  false, 2, false, false },
    { Field::STANDING_ON,       "standing_on",       ValueType::STANDING_ON, 0, MAX_SLOT, BOTH,       false, 0, false, false },
    { Field::HOSTILE,           "hostile",           ValueType::BOOL,        0, 1,        ON_ENTITY,  false, 0, false, false },
    { Field::INVINCIBLE,        "invincible",        ValueType::BOOL,        0, 1,        ON_ENTITY,  false, 0, false, false },
    { Field::HEALTH,            "health",            ValueType::NUMBER,      0, 0xFF,     ON_ENTITY,  false, 0, false, false },
    { Field::PARKED,            "parked",            ValueType::PARKED,      0, 3,        ON_ENTITY,  false, 0, true,  false },
    { Field::GRAVITY,           "gravity",           ValueType::BOOL,        0, 1,        ON_ENTITY,  true,  0, false, false },
    { Field::GROUND_TYPE,       "ground_type",       ValueType::NUMBER,      0, 0x3F,     ON_ENTITY,  false, 2, false, false },
    { Field::HITBOX_Z_END_LOW,  "hitbox_z_end_low",  ValueType::NUMBER,      0, 0xFF,     ON_ENTITY,  false, 2, false, false },
    { Field::CHEST_OPENED,      "chest_opened",      ValueType::BOOL,        0, 1,        ON_ENTITY,  false, 0, false, false },
    { Field::NOT_SOLID,         "not_solid",         ValueType::BOOL,        0, 1,        ON_ENTITY,  true,  0, false, false },
    { Field::WALK_BACKWARDS,    "walk_backwards",    ValueType::BOOL,        0, 1,        ON_PLAYER,  true,  0, false, false },
    { Field::HIDDEN,            "hidden",            ValueType::BOOL,        0, 1,        ON_ENTITY,  false, 0, true,  true  },
    { Field::BEHAVIOUR_WORD,    "behaviour_word",    ValueType::NUMBER,      0, 0xFFFF,   ON_ENTITY,  false, 4, true,  true  },
} };

const char* const FACINGS[] = { "NE", "SE", "SW", "NW" };

struct PlaybackInfo
{
    PlaybackField field;
    const char* name;
    int64_t maximum;
    int hex;
};
const PlaybackInfo PLAYBACK[] = {
    { PlaybackField::WORD,  "word",  0xFFFF, 4 },
    { PlaybackField::INPUT, "input", 0xFF,   2 },
    { PlaybackField::TIMER, "timer", 0xFF,   2 },
};

const PlaybackInfo& GetPlayback(PlaybackField f)
{
    return PLAYBACK[static_cast<int>(f)];
}

// A value's type and bounds, as comparisons and memory read them
struct Kind
{
    ValueType type = ValueType::NUMBER;
    int64_t minimum = 0;
    int64_t maximum = 0;
    int hex = 0;
};

Kind FieldKind(Field f)
{
    const auto& info = GetFieldInfo(f);
    return { info.type, info.minimum, info.maximum, info.hex };
}

Kind MemoryKind(MemoryDeclaration::Type t)
{
    switch (t)
    {
    case MemoryDeclaration::Type::CELL: return { ValueType::CELL, 0, 0xFFFF, 2 };
    case MemoryDeclaration::Type::U8: return { ValueType::NUMBER, 0, 0xFF, 2 };
    case MemoryDeclaration::Type::U16: return { ValueType::NUMBER, 0, 0xFFFF, 4 };
    case MemoryDeclaration::Type::BOOL: return { ValueType::BOOL, 0, 1, 0 };
    }
    return {};
}

const char* MEMORY_TYPES[] = { "cell", "u8", "u16", "bool" };
const char* MEMORY_SCOPES[] = { "session", "room" };

std::optional<int64_t> ParseInt(const std::string& text)
{
    static const std::regex number(R"(^(-?)(0[xX][0-9A-Fa-f]+|[0-9]+)$)");
    std::smatch m;
    if (!std::regex_match(text, m, number) || m[2].length() > 12)
    {
        return std::nullopt;
    }
    const std::string digits = m[2].str();
    int64_t value = (digits.size() > 1 && (digits[1] == 'x' || digits[1] == 'X')) ? std::stoll(digits.substr(2), nullptr, 16)
                                                                                 : std::stoll(digits, nullptr, 10);
    return m[1].length() > 0 ? -value : value;
}

std::string Hex(int64_t value, int digits)
{
    if (value < 0)
    {
        return "-" + Hex(-value, digits);
    }
    return StrPrintf("0x%0*llX", digits, static_cast<unsigned long long>(value));
}

std::string Number(int64_t value, int hex)
{
    return hex > 0 ? Hex(value, hex) : std::to_string(value);
}

// ---------------------------------------------------------------------------------------------
// Reading

// The entity fields the game sets only as InitSpritePositions places the room's entities, after the
// room actions (FloorHeight is still ClearSpriteTable's 0 until gravity writes it): a room action
// can't read an entity's
bool IsPlacedField(Field f)
{
    return f == Field::FLOOR || f == Field::ON_FLOOR || f == Field::GROUND_TYPE || f == Field::HITBOX_Z_END_LOW;
}

class Reader
{
public:
    explicit Reader(std::string where, Context context = Context::CONDITION) : where(std::move(where)), context(context) {}

    Condition Read(const std::string& yaml);

    // The parts room actions share (ConditionYaml.h)
    Test ReadTestAt(const YAML::Node& node, const std::string& path) const { return ReadTest(node, path); }
    std::vector<Action> ReadActionsAt(const YAML::Node& node, const std::string& path) const { return ReadActions(node, path); }
    std::vector<std::string> KeysAt(const YAML::Node& node, const std::string& path, const std::vector<std::string>& allowed,
        const std::string& what) const { return Keys(node, path, allowed, what); }
    int64_t IntAt(const YAML::Node& node, const std::string& path, int64_t minimum, int64_t maximum, const std::string& what) const
    {
        return Int(node, path, minimum, maximum, what);
    }
    bool BoolAt(const YAML::Node& node, const std::string& path) const { return Bool(node, path); }
    std::string ScalarAt(const YAML::Node& node, const std::string& path, const std::string& what) const { return Scalar(node, path, what); }
    [[noreturn]] void FailAt(const YAML::Node& node, const std::string& path, const std::string& message) const { Fail(node, path, message); }

private:
    std::string where;
    Context context = Context::CONDITION;
    std::vector<MemoryDeclaration> memory;

    // A field a test reads (of an entity if entity): refused where it isn't the context's
    void CheckRead(const YAML::Node& node, const std::string& path, Field field, bool entity) const
    {
        const auto& info = GetFieldInfo(field);
        if (context == Context::CONDITION && info.room_action_only)
        {
            Fail(node, path, std::string(info.name) + " is read only in room actions (rooms/room_actions.yaml), as the room's entities spawn");
        }
        if (context == Context::ROOM_ACTION && entity && IsPlacedField(field))
        {
            Fail(node, path, std::string(info.name) + " isn't set until the room's entities are placed, after the room actions: a room "
                "action can't read an entity's");
        }
    }

    [[noreturn]] void Fail(const YAML::Node& node, const std::string& path, const std::string& message) const
    {
        std::string at = where;
        if (node.IsDefined() && node.Mark().line >= 0)
        {
            at += (at.empty() ? "line " : " line ") + std::to_string(node.Mark().line + 1);
        }
        if (!path.empty())
        {
            at += (at.empty() ? "" : ": ") + path;
        }
        throw std::runtime_error(at.empty() ? message : at + ": " + message);
    }

    static std::string Join(const std::string& path, const std::string& key)
    {
        return path.empty() ? key : path + "." + key;
    }
    static std::string Item(const std::string& path, std::size_t i)
    {
        return path + "[" + std::to_string(i) + "]";
    }

    // The map's keys, in order, refusing repeats and keys outside allowed (empty: any)
    std::vector<std::string> Keys(const YAML::Node& node, const std::string& path, const std::vector<std::string>& allowed,
        const std::string& what) const
    {
        if (!node.IsMap())
        {
            Fail(node, path, "must be a map (" + what + ")");
        }
        std::vector<std::string> keys;
        for (auto it = node.begin(); it != node.end(); ++it)
        {
            if (!it->first.IsScalar())
            {
                Fail(it->first, path, "has a key that isn't a name");
            }
            const std::string key = it->first.Scalar();
            if (std::find(keys.cbegin(), keys.cend(), key) != keys.cend())
            {
                Fail(it->first, path, "has " + key + " twice");
            }
            if (!allowed.empty() && std::find(allowed.cbegin(), allowed.cend(), key) == allowed.cend())
            {
                std::string list;
                for (const auto& a : allowed)
                {
                    list += (list.empty() ? "" : ", ") + a;
                }
                Fail(it->first, path, "has an unknown key " + key + " (" + what + ": " + list + ")");
            }
            keys.push_back(key);
        }
        return keys;
    }

    static bool Has(const std::vector<std::string>& keys, const std::string& key)
    {
        return std::find(keys.cbegin(), keys.cend(), key) != keys.cend();
    }

    std::string Scalar(const YAML::Node& node, const std::string& path, const std::string& what) const
    {
        if (!node.IsScalar())
        {
            Fail(node, path, "must be " + what);
        }
        return node.Scalar();
    }

    int64_t Int(const YAML::Node& node, const std::string& path, int64_t minimum, int64_t maximum, const std::string& what) const
    {
        const std::string text = Scalar(node, path, what);
        const auto value = ParseInt(text);
        if (!value)
        {
            Fail(node, path, "must be " + what + ", not " + text);
        }
        if (*value < minimum || *value > maximum)
        {
            Fail(node, path, text + " is outside " + what + " (" + std::to_string(minimum) + " to " + std::to_string(maximum) + ")");
        }
        return *value;
    }

    bool Bool(const YAML::Node& node, const std::string& path) const
    {
        const std::string text = Scalar(node, path, "true or false");
        if (text == "true")
        {
            return true;
        }
        if (text == "false")
        {
            return false;
        }
        Fail(node, path, "must be true or false, not " + text);
    }

    YAML::Node List(const YAML::Node& node, const std::string& path, const std::string& what) const
    {
        if (!node.IsSequence())
        {
            Fail(node, path, "must be a list (" + what + ")");
        }
        if (node.size() == 0)
        {
            Fail(node, path, "is an empty list (" + what + ")");
        }
        return node;
    }

    std::vector<int64_t> Ints(const YAML::Node& node, const std::string& path, int64_t maximum, const std::string& what) const
    {
        List(node, path, what);
        std::vector<int64_t> out;
        for (std::size_t i = 0; i < node.size(); ++i)
        {
            out.push_back(Int(node[i], Item(path, i), 0, maximum, what));
        }
        return out;
    }

    int64_t Slot(const YAML::Node& node, const std::string& path) const
    {
        return Int(node, path, 0, MAX_SLOT, "a slot (the room's entities from 0)");
    }

    const MemoryDeclaration* FindMemory(const std::string& name) const
    {
        for (const auto& m : memory)
        {
            if (m.name == name)
            {
                return &m;
            }
        }
        return nullptr;
    }

    // A slot or offset of a reference: refused (not read) when too long for ParseInt
    int64_t ReferenceNumber(const YAML::Node& node, const std::string& path, const std::string& text, const std::string& digits) const
    {
        const auto value = ParseInt(digits);
        if (!value)
        {
            Fail(node, path, text + ": the number " + digits + " is too long");
        }
        return *value;
    }

    // A reference's text, or nullopt if text isn't one
    std::optional<Reference> ParseReference(const YAML::Node& node, const std::string& path, const std::string& text, Kind* kind) const
    {
        static const std::regex ref(R"(^(self|player|memory|entity\(([0-9]+|0[xX][0-9A-Fa-f]+)\))\.([a-z_][a-z0-9_]*)(([+-])([0-9]+|0[xX][0-9A-Fa-f]+))?$)");
        std::smatch m;
        if (!std::regex_match(text, m, ref))
        {
            return std::nullopt;
        }
        Reference r;
        const std::string base = m[1].str();
        const std::string name = m[3].str();
        if (context == Context::ROOM_ACTION && (base == "self" || base == "memory"))
        {
            Fail(node, path, text + ": a room action has no " + base);
        }
        if (base == "memory")
        {
            r.base = Reference::Base::MEMORY;
            const auto* declared = FindMemory(name);
            if (!declared)
            {
                Fail(node, path, text + " names memory the condition doesn't declare (Memory)");
            }
            r.memory = name;
            *kind = MemoryKind(declared->type);
        }
        else
        {
            const auto field = FindField(name);
            uint8_t on = ON_ENTITY;
            if (base == "self")
            {
                r.base = Reference::Base::SELF;
            }
            else if (base == "player")
            {
                r.base = Reference::Base::PLAYER;
                on = ON_PLAYER;
            }
            else
            {
                r.base = Reference::Base::ENTITY;
                r.slot = ReferenceNumber(node, path, text, m[2].str());
                if (r.slot > MAX_SLOT)
                {
                    Fail(node, path, text + " names a slot past " + std::to_string(MAX_SLOT));
                }
            }
            if (!field)
            {
                Fail(node, path, text + " names no field (" + name + ")");
            }
            if ((GetFieldInfo(*field).on & on) == 0)
            {
                Fail(node, path, text + ": " + (on == ON_PLAYER ? "the player" : "an entity") + " has no " + name);
            }
            CheckRead(node, path, *field, on == ON_ENTITY);
            r.field = *field;
            *kind = FieldKind(*field);
        }
        if (m[4].length() > 0)
        {
            r.offset = ReferenceNumber(node, path, text, m[6].str());
            if (r.offset > MAX_OFFSET)
            {
                Fail(node, path, text + ": the offset is past " + std::to_string(MAX_OFFSET));
            }
            if (m[5].str() == "-")
            {
                r.offset = -r.offset;
            }
            if (kind->type != ValueType::NUMBER)
            {
                Fail(node, path, text + ": only a number can have an offset");
            }
        }
        return r;
    }

    Operand Value(const YAML::Node& node, const std::string& path, const Kind& kind) const
    {
        if (kind.type == ValueType::CELL && node.IsSequence())
        {
            if (node.size() != 2)
            {
                Fail(node, path, "must be a cell [x, y]");
            }
            return Operand::Cell(Int(node[0], Item(path, 0), kind.minimum, kind.maximum, "a cell's x"),
                                 Int(node[1], Item(path, 1), kind.minimum, kind.maximum, "a cell's y"));
        }
        const std::string text = Scalar(node, path, "a value");
        Kind ref_kind;
        if (const auto ref = ParseReference(node, path, text, &ref_kind))
        {
            if (ref_kind.type != kind.type)
            {
                Fail(node, path, text + " isn't the same kind of value");
            }
            return Operand::Ref(*ref);
        }
        switch (kind.type)
        {
        case ValueType::NUMBER:
            return Operand::Number(Int(node, path, kind.minimum, kind.maximum, "a number"));
        case ValueType::BOOL:
            return Operand::Number(Bool(node, path) ? 1 : 0);
        case ValueType::FACING:
            for (int i = 0; i < 4; ++i)
            {
                if (text == FACINGS[i])
                {
                    return Operand::Number(i);
                }
            }
            Fail(node, path, "must be NE, SE, SW or NW, not " + text);
        case ValueType::CELL:
            Fail(node, path, "must be a cell [x, y], not " + text);
        case ValueType::STANDING_ON:
            if (text == "self") return Operand::Number(STANDING_ON_SELF);
            if (text == "player") return Operand::Number(STANDING_ON_PLAYER);
            if (text == "none") return Operand::Number(STANDING_ON_NONE);
            if (text == "any") return Operand::Number(STANDING_ON_ANY);
            if (!ParseInt(text))
            {
                Fail(node, path, "must be a slot, self, player, none or any, not " + text);
            }
            return Operand::Number(Slot(node, path));
        case ValueType::PARKED:
            if (text == "false") return Operand::Number(PARKED_NO);
            if (text == "x") return Operand::Number(PARKED_X);
            if (text == "xy") return Operand::Number(PARKED_XY);
            if (text == "true") return Operand::Number(PARKED_ANY);
            Fail(node, path, "must be false, x, xy or true, not " + text);
        }
        Fail(node, path, "has an unknown kind of value");
    }

    Comparison Compare(const YAML::Node& node, const std::string& path, const Kind& kind) const
    {
        using Op = Comparison::Op;
        Comparison c;
        const auto allow = [&](std::initializer_list<ValueType> types, const std::string& form)
        {
            if (std::find(types.begin(), types.end(), kind.type) == types.end())
            {
                Fail(node, path, form + " can't compare this kind of value");
            }
        };
        if (node.IsScalar())
        {
            c.op = Op::EQ;
            c.operands.push_back(Value(node, path, kind));
            return c;
        }
        if (node.IsSequence())
        {
            if (kind.type == ValueType::CELL)
            {
                c.op = Op::EQ;
                c.operands.push_back(Value(node, path, kind));
                return c;
            }
            if (kind.type == ValueType::STANDING_ON)
            {
                List(node, path, "the bodies it may stand on");
                c.op = Op::ONE_OF;
                for (std::size_t i = 0; i < node.size(); ++i)
                {
                    c.operands.push_back(Value(node[i], Item(path, i), kind));
                }
                return c;
            }
            allow({ ValueType::NUMBER }, "A range [lo, hi]");
            if (node.size() != 2)
            {
                Fail(node, path, "must be a range [lo, hi]");
            }
            c.op = Op::RANGE;
            c.operands.push_back(Value(node[0], Item(path, 0), kind));
            c.operands.push_back(Value(node[1], Item(path, 1), kind));
            if (c.operands[0].kind == Operand::Kind::NUMBER && c.operands[1].kind == Operand::Kind::NUMBER &&
                c.operands[0].number > c.operands[1].number)
            {
                Fail(node, path, "is a range whose low end is above its high end");
            }
            return c;
        }
        const auto keys = Keys(node, path, { "min", "max", "ne", "one_of", "any_bits", "no_bits", "mask", "eq" }, "a comparison");
        const auto only = [&](std::vector<std::string> want)
        {
            std::sort(want.begin(), want.end());
            auto have = keys;
            std::sort(have.begin(), have.end());
            return have == want;
        };
        if (only({ "min" }) || only({ "max" }) || only({ "min", "max" }))
        {
            allow({ ValueType::NUMBER }, "min and max");
            if (keys.size() == 2)
            {
                c.op = Op::RANGE;
                c.operands.push_back(Value(node["min"], Join(path, "min"), kind));
                c.operands.push_back(Value(node["max"], Join(path, "max"), kind));
                if (c.operands[0].kind == Operand::Kind::NUMBER && c.operands[1].kind == Operand::Kind::NUMBER &&
                    c.operands[0].number > c.operands[1].number)
                {
                    Fail(node, path, "has a min above its max");
                }
                return c;
            }
            c.op = keys[0] == "min" ? Op::MIN : Op::MAX;
            c.operands.push_back(Value(node[keys[0]], Join(path, keys[0]), kind));
            return c;
        }
        if (only({ "ne" }))
        {
            allow({ ValueType::NUMBER, ValueType::FACING, ValueType::CELL, ValueType::STANDING_ON, ValueType::PARKED }, "ne");
            c.op = Op::NE;
            c.operands.push_back(Value(node["ne"], Join(path, "ne"), kind));
            return c;
        }
        if (only({ "one_of" }))
        {
            allow({ ValueType::NUMBER, ValueType::FACING, ValueType::CELL, ValueType::STANDING_ON, ValueType::PARKED }, "one_of");
            const YAML::Node list = List(node["one_of"], Join(path, "one_of"), "the values");
            c.op = Op::ONE_OF;
            for (std::size_t i = 0; i < list.size(); ++i)
            {
                c.operands.push_back(Value(list[i], Item(Join(path, "one_of"), i), kind));
            }
            return c;
        }
        if (only({ "any_bits" }) || only({ "no_bits" }))
        {
            allow({ ValueType::NUMBER }, keys[0]);
            c.op = keys[0] == "any_bits" ? Op::ANY_BITS : Op::NO_BITS;
            c.operands.push_back(Value(node[keys[0]], Join(path, keys[0]), kind));
            return c;
        }
        if (only({ "mask", "eq" }))
        {
            allow({ ValueType::NUMBER }, "mask and eq");
            c.op = Op::MASK_EQ;
            c.operands.push_back(Value(node["mask"], Join(path, "mask"), kind));
            c.operands.push_back(Value(node["eq"], Join(path, "eq"), kind));
            return c;
        }
        Fail(node, path, "must be one of {min}, {max}, {min, max}, {ne}, {one_of}, {any_bits}, {no_bits}, {mask, eq}");
    }

    void Fields(const YAML::Node& node, const std::string& path, uint8_t on, const std::vector<std::string>& skip,
        std::vector<FieldTest>& out) const
    {
        for (auto it = node.begin(); it != node.end(); ++it)
        {
            const std::string key = it->first.Scalar();
            if (std::find(skip.cbegin(), skip.cend(), key) != skip.cend())
            {
                continue;
            }
            const auto field = FindField(key);
            if (!field)
            {
                Fail(it->first, path, "has an unknown field " + key);
            }
            const auto& info = GetFieldInfo(*field);
            if ((info.on & on) != on)
            {
                Fail(it->first, path, on == BOTH ? key + " isn't a field of the player and the entities alike"
                                                 : std::string(on == ON_PLAYER ? "the player" : "an entity") + " has no " + key);
            }
            CheckRead(it->first, Join(path, key), *field, (on & ON_ENTITY) != 0);
            out.push_back({ *field, Compare(it->second, Join(path, key), FieldKind(*field)) });
        }
    }

    Test FieldMap(const YAML::Node& node, const std::string& path, Test::Kind kind, uint8_t on) const
    {
        Keys(node, path, {}, "fields");
        if (node.size() == 0)
        {
            Fail(node, path, "tests no field");
        }
        Test t;
        t.kind = kind;
        Fields(node, path, on, {}, t.fields);
        return t;
    }

    Test Body(const YAML::Node& node, const std::string& path, uint8_t on) const
    {
        Test t;
        if (node.IsSequence())
        {
            List(node, path, "body tests");
            t.kind = Test::Kind::ALL;
            for (std::size_t i = 0; i < node.size(); ++i)
            {
                t.children.push_back(Body(node[i], Item(path, i), on));
            }
            return t;
        }
        if (node.IsMap() && node.size() == 1)
        {
            const std::string key = node.begin()->first.Scalar();
            if (key == "all" || key == "any")
            {
                const YAML::Node list = List(node[key], Join(path, key), "body tests");
                t.kind = key == "all" ? Test::Kind::ALL : Test::Kind::ANY;
                for (std::size_t i = 0; i < list.size(); ++i)
                {
                    t.children.push_back(Body(list[i], Item(Join(path, key), i), on));
                }
                return t;
            }
            if (key == "not")
            {
                t.kind = Test::Kind::NOT;
                t.children.push_back(Body(node[key], Join(path, key), on));
                return t;
            }
        }
        if (!node.IsMap())
        {
            Fail(node, path, "must be a body test: a field map, a list, or all / any / not");
        }
        return FieldMap(node, path, Test::Kind::FIELDS, on);
    }

    Test Quantified(const YAML::Node& node, const std::string& path, Test::Kind kind) const
    {
        Test t;
        t.kind = kind;
        const bool entities = kind == Test::Kind::ENTITIES;
        const auto keys = Keys(node, path, entities ? std::vector<std::string>{ "slots", "all", "any", "none" }
                                                    : std::vector<std::string>{ "all", "any", "none" }, entities ? "entities" : "bodies");
        int quantifiers = 0;
        for (const auto& key : keys)
        {
            if (key == "slots")
            {
                t.slots = Ints(node["slots"], Join(path, "slots"), MAX_SLOT, "a slot (the room's entities from 0)");
                continue;
            }
            ++quantifiers;
            t.quantifier = key == "all" ? Quantifier::ALL : key == "any" ? Quantifier::ANY : Quantifier::NONE;
            t.children = { Body(node[key], Join(path, key), entities ? ON_ENTITY : BOTH) };
        }
        if (quantifiers != 1)
        {
            Fail(node, path, "must have one of all, any and none");
        }
        return t;
    }

    Test ReadTest(const YAML::Node& node, const std::string& path) const
    {
        Test t;
        if (node.IsSequence())
        {
            List(node, path, "tests that all hold");
            t.kind = Test::Kind::ALL;
            for (std::size_t i = 0; i < node.size(); ++i)
            {
                t.children.push_back(ReadTest(node[i], Item(path, i)));
            }
            return t;
        }
        const bool room_action = context == Context::ROOM_ACTION;
        if (!node.IsMap() || node.size() != 1)
        {
            Fail(node, path, room_action ? "must be a test: a list, or a map with one of all, any, not, player, entity, entities, "
                                           "bodies, flags, item, playback, flag_number and pad"
                                         : "must be a test: a list, or a map with one of all, any, not, player, self, entity, "
                                           "entities, bodies, flags, item, playback and memory");
        }
        const auto keys = Keys(node, path, { "all", "any", "not", "player", "self", "entity", "entities", "bodies", "flags",
                                             "item", "playback", "memory", "flag_number", "pad" }, "a test");
        const std::string key = keys.front();
        const YAML::Node value = node[key];
        const std::string at = Join(path, key);
        if (room_action && (key == "self" || key == "memory"))
        {
            Fail(node.begin()->first, path, "a room action has no " + key + ": it runs as the room's entities spawn, for no one entity "
                                            "and keeping nothing");
        }
        if (!room_action && (key == "flag_number" || key == "pad"))
        {
            Fail(node.begin()->first, path, key + " is a room action's test (rooms/room_actions.yaml), not a condition's");
        }
        if (key == "flag_number")
        {
            const auto fields = Keys(value, at, { "low", "bits", "value" }, "flag_number");
            for (const char* need : { "low", "bits", "value" })
            {
                if (!Has(fields, need))
                {
                    Fail(value, at, std::string("has no ") + need);
                }
            }
            t.kind = Test::Kind::FLAG_NUMBER;
            t.low = Int(value["low"], Join(at, "low"), 0, MAX_FLAG, "a flag");
            t.bits = Int(value["bits"], Join(at, "bits"), 1, 16, "a number of flags");
            if (t.low + t.bits - 1 > MAX_FLAG)
            {
                Fail(value, at, "names flags past " + Hex(MAX_FLAG, 3));
            }
            t.value = Compare(value["value"], Join(at, "value"), { ValueType::NUMBER, 0, (int64_t{ 1 } << t.bits) - 1, 0 });
            return t;
        }
        if (key == "pad")
        {
            const auto fields = Keys(value, at, { "port", "state" }, "pad");
            if (!Has(fields, "port") || !Has(fields, "state"))
            {
                Fail(value, at, "must have port and state");
            }
            t.kind = Test::Kind::PAD;
            t.port = Int(value["port"], Join(at, "port"), 1, 2, "a controller port (1 or 2)");
            if (t.port != 2)
            {
                // The game's chain tests the second controller alone (its template), and the first's
                // buttons as a room loads (g_Controller1State) aren't something the engine keeps
                Fail(value["port"], Join(at, "port"), "must be 2: a room action tests the second controller alone, not the "
                    "first (whose buttons as a room loads the engine doesn't keep)");
            }
            t.state = Int(value["state"], Join(at, "state"), 0, 0xFF, "a controller state byte");
            return t;
        }
        if (key == "all" || key == "any")
        {
            const YAML::Node list = List(value, at, "tests");
            t.kind = key == "all" ? Test::Kind::ALL : Test::Kind::ANY;
            for (std::size_t i = 0; i < list.size(); ++i)
            {
                t.children.push_back(ReadTest(list[i], Item(at, i)));
            }
        }
        else if (key == "not")
        {
            t.kind = Test::Kind::NOT;
            t.children.push_back(ReadTest(value, at));
        }
        else if (key == "player")
        {
            return FieldMap(value, at, Test::Kind::PLAYER, ON_PLAYER);
        }
        else if (key == "self")
        {
            return FieldMap(value, at, Test::Kind::SELF, ON_ENTITY);
        }
        else if (key == "entity")
        {
            const auto fields = Keys(value, at, {}, "slot and fields");
            if (!Has(fields, "slot"))
            {
                Fail(value, at, "has no slot");
            }
            if (fields.size() < 2)
            {
                Fail(value, at, "tests no field");
            }
            t.kind = Test::Kind::ENTITY;
            t.slot = Slot(value["slot"], Join(at, "slot"));
            Fields(value, at, ON_ENTITY, { "slot" }, t.fields);
        }
        else if (key == "entities")
        {
            return Quantified(value, at, Test::Kind::ENTITIES);
        }
        else if (key == "bodies")
        {
            return Quantified(value, at, Test::Kind::BODIES);
        }
        else if (key == "flags")
        {
            const auto fields = Keys(value, at, { "set", "clear" }, "flags");
            if (fields.empty())
            {
                Fail(value, at, "names no flag");
            }
            t.kind = Test::Kind::FLAGS;
            if (Has(fields, "set"))
            {
                t.set = Ints(value["set"], Join(at, "set"), MAX_FLAG, "a flag");
            }
            if (Has(fields, "clear"))
            {
                t.clear = Ints(value["clear"], Join(at, "clear"), MAX_FLAG, "a flag");
            }
        }
        else if (key == "item")
        {
            const auto fields = Keys(value, at, { "id", "carried", "count" }, "item");
            if (!Has(fields, "id") || fields.size() != 2)
            {
                Fail(value, at, "must have id and one of carried and count");
            }
            t.kind = Test::Kind::ITEM;
            t.item = Int(value["id"], Join(at, "id"), 0, MAX_ITEM, "an item");
            if (Has(fields, "carried"))
            {
                t.carried = Bool(value["carried"], Join(at, "carried"));
            }
            else
            {
                t.count = Compare(value["count"], Join(at, "count"), { ValueType::NUMBER, 0, 0xFF, 0 });
            }
        }
        else if (key == "playback")
        {
            const auto fields = Keys(value, at, { "word", "input", "timer" }, "playback");
            if (fields.empty())
            {
                Fail(value, at, "tests nothing");
            }
            t.kind = Test::Kind::PLAYBACK;
            for (const auto& f : fields)
            {
                for (const auto& p : PLAYBACK)
                {
                    if (f == p.name)
                    {
                        t.playback.push_back({ p.field, Compare(value[f], Join(at, f), { ValueType::NUMBER, 0, p.maximum, p.hex }) });
                    }
                }
            }
        }
        else // memory
        {
            const auto fields = Keys(value, at, {}, "memory");
            if (fields.empty())
            {
                Fail(value, at, "tests nothing");
            }
            t.kind = Test::Kind::MEMORY;
            for (const auto& f : fields)
            {
                const auto* declared = FindMemory(f);
                if (!declared)
                {
                    Fail(value, at, f + " isn't memory the condition declares (Memory)");
                }
                t.memory.push_back({ f, Compare(value[f], Join(at, f), MemoryKind(declared->type)) });
            }
        }
        return t;
    }

    // A set's fields (of an entity if on is ON_ENTITY): a condition writes the writable (BOOL) fields;
    // a room action an entity's spawn_writable ones too
    std::vector<std::pair<Field, Operand>> Writes(const YAML::Node& node, const std::string& path, uint8_t on,
        const std::vector<std::string>& skip) const
    {
        const bool room_action = context == Context::ROOM_ACTION;
        std::vector<std::pair<Field, Operand>> out;
        for (auto it = node.begin(); it != node.end(); ++it)
        {
            const std::string key = it->first.Scalar();
            if (std::find(skip.cbegin(), skip.cend(), key) != skip.cend())
            {
                continue;
            }
            const auto field = FindField(key);
            if (!field)
            {
                Fail(it->first, path, "has an unknown field " + key);
            }
            const auto& info = GetFieldInfo(*field);
            const bool spawn = room_action && on == ON_ENTITY && info.spawn_writable;
            if (!spawn && (info.on & on) == 0)
            {
                Fail(it->first, path, std::string(on == ON_PLAYER ? "the player" : "an entity") + " has no " + key);
            }
            if (!spawn && !info.writable)
            {
                if (!room_action && info.spawn_writable)
                {
                    Fail(it->first, path, key + " is written only by a room action, as the room's entities spawn "
                                                "(rooms/room_actions.yaml)");
                }
                Fail(it->first, path, key + (room_action ? " can't be written (a room action writes an entity's cell, z, facing, "
                                                           "parked, hidden, behaviour_word, gravity and not_solid)"
                                                         : " can't be written (only gravity, not_solid and walk_backwards can)"));
            }
            const std::string at = Join(path, key);
            Operand value;
            if (info.type == ValueType::BOOL)
            {
                value = Operand::Number(Bool(it->second, at) ? 1 : 0);
            }
            else
            {
                value = Value(it->second, at, FieldKind(*field));
                if (value.kind == Operand::Kind::REFERENCE)
                {
                    Fail(it->second, at, "must be a value, not a reference");
                }
            }
            if (*field == Field::PARKED && value.number != PARKED_X)
            {
                Fail(it->second, at, "a room action parks X alone (parked: x, the X byte $7F); hide parks X and Y");
            }
            if (*field == Field::CELL && (value.number >= 0x7F || value.y > 0xFF))
            {
                Fail(it->second, at, value.number >= 0x7F ? "an X of 0x7F or more isn't a cell: the game reads 0x7F as parked and "
                                                            "0x80 or more as the end of the list (parked: x, end_list)"
                                                          : "a cell's y is a byte (0 to 0xFF)");
            }
            out.push_back({ *field, value });
        }
        if (out.empty())
        {
            Fail(node, path, "writes no field");
        }
        return out;
    }

    Action ReadAction(const YAML::Node& node, const std::string& path) const
    {
        const bool room_action = context == Context::ROOM_ACTION;
        Action a;
        if (!node.IsMap() || node.size() == 0)
        {
            Fail(node, path, room_action ? "must be an action: set_flag, clear_flag, set, hide, end_list, retype or if"
                                         : "must be an action: sound, set_flag, clear_flag, set, hide or if");
        }
        if (node["if"])
        {
            const auto keys = Keys(node, path, { "if", "then", "else" }, "if");
            if (!Has(keys, "then"))
            {
                Fail(node, path, "has if without then");
            }
            a.kind = Action::Kind::IF;
            a.test.push_back(ReadTest(node["if"], Join(path, "if")));
            a.then = ReadActions(node["then"], Join(path, "then"));
            if (Has(keys, "else"))
            {
                a.otherwise = ReadActions(node["else"], Join(path, "else"));
            }
            return a;
        }
        const auto keys = Keys(node, path, { "sound", "set_flag", "clear_flag", "set", "hide", "end_list", "retype" }, "an action");
        if (keys.size() != 1)
        {
            Fail(node, path, "must be one action (a map with one key)");
        }
        const std::string key = keys.front();
        const YAML::Node value = node[key];
        const std::string at = Join(path, key);
        if (room_action && key == "sound")
        {
            Fail(node.begin()->first, path, "a room action plays no sound");
        }
        if (!room_action && (key == "end_list" || key == "retype"))
        {
            Fail(node.begin()->first, path, key + " is a room action's (rooms/room_actions.yaml), not a condition's");
        }
        if (key == "sound")
        {
            a.kind = Action::Kind::SOUND;
            a.value = Int(value, at, 0, MAX_SOUND, "a sound");
        }
        else if (key == "set_flag" || key == "clear_flag")
        {
            a.kind = key == "set_flag" ? Action::Kind::SET_FLAG : Action::Kind::CLEAR_FLAG;
            a.value = Int(value, at, 0, MAX_FLAG, "a flag");
        }
        else if (key == "hide")
        {
            a.kind = Action::Kind::HIDE;
            a.slots = Ints(value, at, MAX_SLOT, "a slot (the room's entities from 0)");
        }
        else if (key == "end_list")
        {
            a.kind = Action::Kind::END_LIST;
            a.value = Slot(value, at);
        }
        else if (key == "retype")
        {
            const auto fields = Keys(value, at, { "slots", "type", "graphic", "palette", "height", "rotation_and_size" }, "retype");
            for (const char* need : { "slots", "type", "graphic", "palette", "height", "rotation_and_size" })
            {
                if (!Has(fields, need))
                {
                    Fail(value, at, std::string("has no ") + need);
                }
            }
            a.kind = Action::Kind::RETYPE;
            a.slots = Ints(value["slots"], Join(at, "slots"), MAX_SLOT, "a slot (the room's entities from 0)");
            a.retype.type = Int(value["type"], Join(at, "type"), 0, 0xFF, "an entity type (SpriteType, a byte)");
            a.retype.graphic = Int(value["graphic"], Join(at, "graphic"), 0, 0xFF, "a sprite (SpriteGraphic)");
            a.retype.palette = Int(value["palette"], Join(at, "palette"), 0, 3, "a palette select");
            a.retype.height = Int(value["height"], Join(at, "height"), 0, 0xFF, "a height (a byte)");
            a.retype.rotation_and_size = Int(value["rotation_and_size"], Join(at, "rotation_and_size"), 0, 0xFF,
                "a RotationAndSize byte");
        }
        else // set
        {
            a.kind = Action::Kind::SET;
            const auto targets = Keys(value, at, { "self", "player", "entity", "entities", "memory", "playback" }, "what set writes");
            if (targets.size() != 1)
            {
                Fail(value, at, room_action ? "must write one of entity, entities and playback"
                                            : "must write one of self, player, entity, entities and memory");
            }
            const std::string target = targets.front();
            if (room_action && (target == "self" || target == "player" || target == "memory"))
            {
                Fail(value.begin()->first, at, "a room action writes an entity's fields or the playback word, not " + target);
            }
            if (!room_action && target == "playback")
            {
                Fail(value.begin()->first, at, "the playback word is written only by a room action (rooms/room_actions.yaml)");
            }
            const YAML::Node fields = value[target];
            const std::string fat = Join(at, target);
            Keys(fields, fat, {}, "fields");
            if (target == "self" || target == "player")
            {
                a.target = target == "self" ? Action::Target::SELF : Action::Target::PLAYER;
                a.fields = Writes(fields, fat, target == "self" ? ON_ENTITY : ON_PLAYER, {});
            }
            else if (target == "entity")
            {
                a.target = Action::Target::ENTITY;
                if (!fields["slot"])
                {
                    Fail(fields, fat, "has no slot");
                }
                a.slot = Slot(fields["slot"], Join(fat, "slot"));
                a.fields = Writes(fields, fat, ON_ENTITY, { "slot" });
            }
            else if (target == "entities")
            {
                a.target = Action::Target::ENTITIES;
                if (!fields["slots"])
                {
                    Fail(fields, fat, "has no slots");
                }
                a.slots = Ints(fields["slots"], Join(fat, "slots"), MAX_SLOT, "a slot (the room's entities from 0)");
                a.fields = Writes(fields, fat, ON_ENTITY, { "slots" });
            }
            else if (target == "playback")
            {
                a.target = Action::Target::PLAYBACK;
                const auto names = Keys(fields, fat, { "word", "input", "timer" }, "playback");
                if (names.empty())
                {
                    Fail(fields, fat, "writes nothing");
                }
                for (const auto& f : names)
                {
                    for (const auto& p : PLAYBACK)
                    {
                        if (f == p.name)
                        {
                            a.playback.push_back({ p.field, Int(fields[f], Join(fat, f), 0, p.maximum, "a number") });
                        }
                    }
                }
            }
            else
            {
                a.target = Action::Target::MEMORY;
                for (auto it = fields.begin(); it != fields.end(); ++it)
                {
                    const std::string name = it->first.Scalar();
                    const auto* declared = FindMemory(name);
                    if (!declared)
                    {
                        Fail(it->first, fat, name + " isn't memory the condition declares (Memory)");
                    }
                    a.memory.push_back({ name, Value(it->second, Join(fat, name), MemoryKind(declared->type)) });
                }
                if (a.memory.empty())
                {
                    Fail(fields, fat, "writes nothing");
                }
            }
        }
        return a;
    }

    std::vector<Action> ReadActions(const YAML::Node& node, const std::string& path) const
    {
        List(node, path, "actions");
        std::vector<Action> out;
        for (std::size_t i = 0; i < node.size(); ++i)
        {
            out.push_back(ReadAction(node[i], Item(path, i)));
        }
        return out;
    }

    bool Result(const YAML::Node& node, const std::string& path) const
    {
        const std::string text = Scalar(node, path, "met or not_met");
        if (text == "met")
        {
            return true;
        }
        if (text == "not_met")
        {
            return false;
        }
        Fail(node, path, "must be met or not_met, not " + text);
    }
};

Condition Reader::Read(const std::string& yaml)
{
    std::vector<YAML::Node> documents;
    try
    {
        documents = YAML::LoadAll(yaml);
    }
    catch (const YAML::Exception& e)
    {
        throw std::runtime_error((where.empty() ? std::string() : where + ": ") + "isn't YAML: " + e.what());
    }
    if (documents.size() != 1)
    {
        throw std::runtime_error((where.empty() ? std::string() : where + ": ") + "must hold one YAML document, not " +
            std::to_string(documents.size()));
    }
    const YAML::Node root = documents.front();
    const auto keys = Keys(root, "", { "Index", "Name", "Memory", "Test", "Then", "Cases", "Otherwise", "Lua" }, "a condition");
    Condition c;
    if (!Has(keys, "Index"))
    {
        Fail(root, "", "has no Index");
    }
    if (!Has(keys, "Name"))
    {
        Fail(root, "", "has no Name");
    }
    c.index = static_cast<int>(Int(root["Index"], "Index", 0, MAX_ID, "a condition id"));
    c.name = Scalar(root["Name"], "Name", "a name");
    if (!IsValidName(c.name))
    {
        Fail(root["Name"], "Name", c.name + " isn't a name ([A-Za-z_][A-Za-z0-9_]*, at most 64 characters)");
    }
    const int bodies = Has(keys, "Test") + Has(keys, "Cases") + Has(keys, "Lua");
    if (bodies != 1)
    {
        Fail(root, "", "must have one of Test, Cases and Lua");
    }
    if (Has(keys, "Then") && !Has(keys, "Test"))
    {
        Fail(root["Then"], "Then", "goes with Test");
    }
    if (Has(keys, "Otherwise") && !Has(keys, "Cases"))
    {
        Fail(root["Otherwise"], "Otherwise", "goes with Cases");
    }
    if (Has(keys, "Lua"))
    {
        if (Has(keys, "Memory"))
        {
            Fail(root["Memory"], "Memory", "doesn't go with Lua");
        }
        std::string source = Scalar(root["Lua"], "Lua", "the Lua source text");
        while (!source.empty() && (source.back() == '\n' || source.back() == ' ' || source.back() == '\t' || source.back() == '\r'))
        {
            source.pop_back();
        }
        if (source.empty())
        {
            Fail(root["Lua"], "Lua", "is empty");
        }
        c.lua = source + "\n";
        return c;
    }
    if (Has(keys, "Memory"))
    {
        const YAML::Node mem = root["Memory"];
        const auto names = Keys(mem, "Memory", {}, "named values");
        if (names.empty())
        {
            Fail(mem, "Memory", "declares nothing");
        }
        static const std::regex memory_name(R"(^[a-z_][a-z0-9_]{0,63}$)");
        for (const auto& name : names)
        {
            const std::string at = "Memory." + name;
            if (!std::regex_match(name, memory_name))
            {
                Fail(mem, at, name + " isn't a memory name ([a-z_][a-z0-9_]*)");
            }
            const YAML::Node decl = mem[name];
            const auto fields = Keys(decl, at, { "type", "initial", "scope" }, "a memory declaration");
            for (const char* need : { "type", "initial", "scope" })
            {
                if (!Has(fields, need))
                {
                    Fail(decl, at, std::string("has no ") + need);
                }
            }
            MemoryDeclaration d;
            d.name = name;
            const std::string type = Scalar(decl["type"], at + ".type", "cell, u8, u16 or bool");
            const std::string scope = Scalar(decl["scope"], at + ".scope", "session or room");
            bool found = false;
            for (int i = 0; i < 4; ++i)
            {
                if (type == MEMORY_TYPES[i])
                {
                    d.type = static_cast<MemoryDeclaration::Type>(i);
                    found = true;
                }
            }
            if (!found)
            {
                Fail(decl["type"], at + ".type", "must be cell, u8, u16 or bool, not " + type);
            }
            if (scope == "session" || scope == "room")
            {
                d.scope = scope == "session" ? MemoryDeclaration::Scope::SESSION : MemoryDeclaration::Scope::ROOM;
            }
            else
            {
                Fail(decl["scope"], at + ".scope", "must be session or room, not " + scope);
            }
            d.initial = Value(decl["initial"], at + ".initial", MemoryKind(d.type));
            if (d.initial.kind == Operand::Kind::REFERENCE)
            {
                Fail(decl["initial"], at + ".initial", "must be a value, not a reference");
            }
            memory.push_back(d);
        }
        c.memory = memory;
    }
    if (Has(keys, "Test"))
    {
        Case k;
        k.when = ReadTest(root["Test"], "Test");
        if (Has(keys, "Then"))
        {
            k.actions = ReadActions(root["Then"], "Then");
        }
        c.cases.push_back(k);
        c.otherwise_met = false;
    }
    else
    {
        const YAML::Node cases = List(root["Cases"], "Cases", "cases");
        for (std::size_t i = 0; i < cases.size(); ++i)
        {
            const std::string at = Item("Cases", i);
            const auto fields = Keys(cases[i], at, { "when", "do", "result" }, "a case");
            if (!Has(fields, "when"))
            {
                Fail(cases[i], at, "has no when");
            }
            Case k;
            k.when = ReadTest(cases[i]["when"], at + ".when");
            if (Has(fields, "do"))
            {
                k.actions = ReadActions(cases[i]["do"], at + ".do");
            }
            if (Has(fields, "result"))
            {
                k.met = Result(cases[i]["result"], at + ".result");
            }
            c.cases.push_back(k);
        }
        if (Has(keys, "Otherwise"))
        {
            c.otherwise_met = Result(root["Otherwise"], "Otherwise");
        }
    }
    return c;
}

// ---------------------------------------------------------------------------------------------
// Writing. Each part is a block of lines (relative indents), placed under a key or as a list item.

struct Block
{
    std::vector<std::string> lines;
};

void Indent(Block& out, const Block& in, int by)
{
    for (const auto& line : in.lines)
    {
        out.lines.push_back(std::string(by, ' ') + line);
    }
}

// key: block (its lines indented under the key)
void Under(Block& out, const std::string& key, const Block& in)
{
    out.lines.push_back(key + ":");
    Indent(out, in, 2);
}

// - block
void AsItem(Block& out, const Block& in)
{
    for (std::size_t i = 0; i < in.lines.size(); ++i)
    {
        out.lines.push_back((i == 0 ? "- " : "  ") + in.lines[i]);
    }
}

std::string WithComment(const std::string& line, const std::vector<std::string>& names)
{
    std::string text;
    for (const auto& n : names)
    {
        if (!n.empty())
        {
            text += (text.empty() ? "" : ", ") + n;
        }
    }
    if (text.empty())
    {
        return line;
    }
    for (auto& ch : text)
    {
        if (ch == '\n' || ch == '\r')
        {
            ch = ' ';
        }
    }
    return line + "  # " + text;
}

class Writer
{
public:
    // flow_tests: an if's test written on its line in flow style where it fits (room actions)
    explicit Writer(const Names& names, bool flow_tests = false) : names(names), flow_tests(flow_tests) {}

    std::string Write(const Condition& c) const;

    // The parts room actions share (ConditionYaml.h)
    std::vector<std::string> ActionLines(const Action& a) const { return ActionBlock(a, {}).lines; }
    std::vector<std::string> ActionListLines(const std::vector<Action>& actions) const { return ActionsBlock(actions, {}).lines; }

private:
    const Names& names;
    bool flow_tests = false;
    mutable const std::vector<MemoryDeclaration>* declared = nullptr;

    Kind MemoryKindOf(const std::string& name) const
    {
        if (declared)
        {
            for (const auto& m : *declared)
            {
                if (m.name == name)
                {
                    return MemoryKind(m.type);
                }
            }
        }
        return { ValueType::NUMBER, 0, 0xFFFF, 2 };
    }

    std::string Name(const std::function<std::optional<std::string>(int64_t)>& f, int64_t id) const
    {
        if (!f)
        {
            return {};
        }
        const auto n = f(id);
        return n ? *n : std::string();
    }

    static std::string ReferenceText(const Reference& r)
    {
        std::string text;
        switch (r.base)
        {
        case Reference::Base::SELF: text = "self." + std::string(GetFieldInfo(r.field).name); break;
        case Reference::Base::PLAYER: text = "player." + std::string(GetFieldInfo(r.field).name); break;
        case Reference::Base::ENTITY: text = "entity(" + std::to_string(r.slot) + ")." + GetFieldInfo(r.field).name; break;
        case Reference::Base::MEMORY: text = "memory." + r.memory; break;
        }
        if (r.offset > 0)
        {
            text += "+" + std::to_string(r.offset);
        }
        else if (r.offset < 0)
        {
            text += std::to_string(r.offset);
        }
        return text;
    }

    static std::string ValueText(const Operand& o, const Kind& kind)
    {
        if (o.kind == Operand::Kind::REFERENCE)
        {
            return ReferenceText(o.reference);
        }
        if (o.kind == Operand::Kind::CELL || kind.type == ValueType::CELL)
        {
            return "[" + Number(o.number, kind.hex) + ", " + Number(o.y, kind.hex) + "]";
        }
        switch (kind.type)
        {
        case ValueType::BOOL:
            return o.number ? "true" : "false";
        case ValueType::FACING:
            return o.number >= 0 && o.number < 4 ? FACINGS[o.number] : std::to_string(o.number);
        case ValueType::STANDING_ON:
            switch (o.number)
            {
            case STANDING_ON_SELF: return "self";
            case STANDING_ON_PLAYER: return "player";
            case STANDING_ON_NONE: return "none";
            case STANDING_ON_ANY: return "any";
            default: return std::to_string(o.number);
            }
        case ValueType::PARKED:
            switch (o.number)
            {
            case PARKED_NO: return "false";
            case PARKED_X: return "x";
            case PARKED_XY: return "xy";
            case PARKED_ANY: return "true";
            default: return std::to_string(o.number);
            }
        default:
            return Number(o.number, kind.hex);
        }
    }

    static std::string ComparisonText(const Comparison& c, const Kind& kind)
    {
        using Op = Comparison::Op;
        const auto v = [&](std::size_t i) { return i < c.operands.size() ? ValueText(c.operands[i], kind) : std::string("~"); };
        switch (c.op)
        {
        case Op::EQ: return v(0);
        case Op::NE: return "{ne: " + v(0) + "}";
        case Op::MIN: return "{min: " + v(0) + "}";
        case Op::MAX: return "{max: " + v(0) + "}";
        case Op::RANGE: return "[" + v(0) + ", " + v(1) + "]";
        case Op::ANY_BITS: return "{any_bits: " + v(0) + "}";
        case Op::NO_BITS: return "{no_bits: " + v(0) + "}";
        case Op::MASK_EQ: return "{mask: " + v(0) + ", eq: " + v(1) + "}";
        case Op::ONE_OF:
        {
            std::string text;
            for (std::size_t i = 0; i < c.operands.size(); ++i)
            {
                text += (i ? ", " : "") + v(i);
            }
            return kind.type == ValueType::STANDING_ON ? "[" + text + "]" : "{one_of: [" + text + "]}";
        }
        }
        return "~";
    }

    static std::string FieldsText(const std::vector<FieldTest>& fields)
    {
        std::string text;
        for (const auto& f : fields)
        {
            text += (text.empty() ? "" : ", ") + std::string(GetFieldInfo(f.field).name) + ": " + ComparisonText(f.comparison, FieldKind(f.field));
        }
        return text;
    }

    static std::string Slots(const std::vector<int64_t>& slots)
    {
        std::string text;
        for (const auto s : slots)
        {
            text += (text.empty() ? "" : ", ") + std::to_string(s);
        }
        return "[" + text + "]";
    }

    std::string FlagList(const std::vector<int64_t>& flags, std::vector<std::string>& comment) const
    {
        std::string text;
        for (const auto f : flags)
        {
            text += (text.empty() ? "" : ", ") + Hex(f, 3);
            comment.push_back(Name(names.flag, f));
        }
        return "[" + text + "]";
    }

    // A body test, in flow style
    static std::string BodyText(const Test& t)
    {
        switch (t.kind)
        {
        case Test::Kind::FIELDS:
            return "{" + FieldsText(t.fields) + "}";
        case Test::Kind::ALL:
        case Test::Kind::ANY:
        {
            std::string text;
            for (const auto& c : t.children)
            {
                text += (text.empty() ? "" : ", ") + BodyText(c);
            }
            return std::string(t.kind == Test::Kind::ALL ? "{all: [" : "{any: [") + text + "]}";
        }
        case Test::Kind::NOT:
            return "{not: " + (t.children.empty() ? std::string("~") : BodyText(t.children.front())) + "}";
        default:
            return "~";
        }
    }

    static const char* QuantifierName(Quantifier q)
    {
        return q == Quantifier::ALL ? "all" : q == Quantifier::ANY ? "any" : "none";
    }

    std::vector<std::string> FlagNames(const std::vector<int64_t>& flags) const
    {
        std::vector<std::string> out;
        for (const auto f : flags)
        {
            out.push_back(Name(names.flag, f));
        }
        return out;
    }

    static std::vector<int64_t> FlagRange(int64_t low, int64_t bits)
    {
        std::vector<int64_t> out;
        for (int64_t i = 0; i < bits; ++i)
        {
            out.push_back(low + i);
        }
        return out;
    }

    static std::string FlagNumberText(const Test& t)
    {
        return "flag_number: {low: " + Hex(t.low, 3) + ", bits: " + std::to_string(t.bits) + ", value: " +
               (t.value ? ComparisonText(*t.value, { ValueType::NUMBER, 0, 0xFFFF, 0 }) : std::string("~")) + "}";
    }

    static std::string PadText(const Test& t)
    {
        return "pad: {port: " + std::to_string(t.port) + ", state: " + Hex(t.state, 2) + "}";
    }

    // A test in flow style ({key: ...}, [a, b] for all) and its comment's names; nullopt for one
    // that doesn't go on one line (memory)
    std::optional<std::pair<std::string, std::vector<std::string>>> TestFlow(const Test& t) const
    {
        using Result = std::optional<std::pair<std::string, std::vector<std::string>>>;
        const auto join = [&](const std::vector<Test>& children, std::vector<std::string>& comment) -> std::optional<std::string>
        {
            std::string text;
            for (const auto& c : children)
            {
                const auto f = TestFlow(c);
                if (!f)
                {
                    return std::nullopt;
                }
                text += (text.empty() ? "" : ", ") + f->first;
                comment.insert(comment.end(), f->second.begin(), f->second.end());
            }
            return text;
        };
        std::vector<std::string> comment;
        switch (t.kind)
        {
        case Test::Kind::ALL:
        case Test::Kind::ANY:
        {
            const auto text = join(t.children, comment);
            if (!text)
            {
                return std::nullopt;
            }
            return Result({ t.kind == Test::Kind::ALL ? "[" + *text + "]" : "{any: [" + *text + "]}", comment });
        }
        case Test::Kind::NOT:
        {
            const auto text = join(t.children, comment);
            if (!text)
            {
                return std::nullopt;
            }
            return Result({ "{not: " + *text + "}", comment });
        }
        case Test::Kind::FLAGS:
        {
            std::vector<std::string> set_names, clear_names;
            const std::string set = FlagList(t.set, set_names);
            const std::string clear = FlagList(t.clear, clear_names);
            std::string text;
            if (!t.set.empty())
            {
                text = "set: " + set;
            }
            if (!t.clear.empty())
            {
                text += (text.empty() ? "" : ", ") + std::string("clear: ") + clear;
            }
            comment = set_names;
            comment.insert(comment.end(), clear_names.begin(), clear_names.end());
            return Result({ "{flags: {" + text + "}}", comment });
        }
        case Test::Kind::FLAG_NUMBER:
            return Result({ "{" + FlagNumberText(t) + "}", FlagNames(FlagRange(t.low, t.bits)) });
        case Test::Kind::MEMORY:
            return std::nullopt;
        default:
        {
            // A leaf test: its one line (as TestBlock writes it), without its comment
            const Block b = TestBlock(t);
            if (b.lines.size() != 1)
            {
                return std::nullopt;
            }
            std::string line = b.lines.front();
            const auto hash = line.find("  # ");
            if (hash != std::string::npos)
            {
                line.resize(hash);
            }
            if (t.kind == Test::Kind::ITEM)
            {
                comment.push_back(Name(names.item, t.item));
            }
            return Result({ "{" + line + "}", comment });
        }
        }
    }

    Block TestBlock(const Test& t) const
    {
        Block b;
        switch (t.kind)
        {
        case Test::Kind::FLAG_NUMBER:
            b.lines.push_back(WithComment(FlagNumberText(t), FlagNames(FlagRange(t.low, t.bits))));
            break;
        case Test::Kind::PAD:
            b.lines.push_back(PadText(t));
            break;
        case Test::Kind::ALL:
            for (const auto& c : t.children)
            {
                AsItem(b, TestBlock(c));
            }
            if (t.children.empty())
            {
                b.lines.push_back("[]");
            }
            break;
        case Test::Kind::ANY:
        {
            Block list;
            for (const auto& c : t.children)
            {
                AsItem(list, TestBlock(c));
            }
            Under(b, "any", list);
            break;
        }
        case Test::Kind::NOT:
            Under(b, "not", t.children.empty() ? Block{ { "~" } } : TestBlock(t.children.front()));
            break;
        case Test::Kind::PLAYER:
            b.lines.push_back("player: {" + FieldsText(t.fields) + "}");
            break;
        case Test::Kind::SELF:
            b.lines.push_back("self: {" + FieldsText(t.fields) + "}");
            break;
        case Test::Kind::ENTITY:
            b.lines.push_back("entity: {slot: " + std::to_string(t.slot) + (t.fields.empty() ? "" : ", ") + FieldsText(t.fields) + "}");
            break;
        case Test::Kind::ENTITIES:
        case Test::Kind::BODIES:
        {
            std::string text = t.kind == Test::Kind::ENTITIES ? "entities: {" : "bodies: {";
            if (t.slots)
            {
                text += "slots: " + Slots(*t.slots) + ", ";
            }
            text += std::string(QuantifierName(t.quantifier)) + ": " + (t.children.empty() ? std::string("~") : BodyText(t.children.front())) + "}";
            b.lines.push_back(text);
            break;
        }
        case Test::Kind::FIELDS:
            b.lines.push_back(BodyText(t));
            break;
        case Test::Kind::FLAGS:
        {
            std::vector<std::string> set_names, clear_names;
            const std::string set = FlagList(t.set, set_names);
            const std::string clear = FlagList(t.clear, clear_names);
            if (t.set.empty() || t.clear.empty())
            {
                const bool is_set = !t.set.empty();
                b.lines.push_back(WithComment(std::string("flags: {") + (is_set ? "set: " + set : "clear: " + clear) + "}",
                    is_set ? set_names : clear_names));
            }
            else
            {
                b.lines.push_back("flags:");
                b.lines.push_back(WithComment("  set: " + set, set_names));
                b.lines.push_back(WithComment("  clear: " + clear, clear_names));
            }
            break;
        }
        case Test::Kind::ITEM:
        {
            std::string text = "item: {id: " + Hex(t.item, 2) + ", ";
            if (t.carried)
            {
                text += std::string("carried: ") + (*t.carried ? "true" : "false");
            }
            else if (t.count)
            {
                text += "count: " + ComparisonText(*t.count, { ValueType::NUMBER, 0, 0xFF, 0 });
            }
            b.lines.push_back(WithComment(text + "}", { Name(names.item, t.item) }));
            break;
        }
        case Test::Kind::PLAYBACK:
        {
            std::string text;
            for (const auto& p : t.playback)
            {
                const auto& info = GetPlayback(p.field);
                text += (text.empty() ? "" : ", ") + std::string(info.name) + ": " +
                        ComparisonText(p.comparison, { ValueType::NUMBER, 0, info.maximum, info.hex });
            }
            b.lines.push_back("playback: {" + text + "}");
            break;
        }
        case Test::Kind::MEMORY:
        {
            std::string text;
            for (const auto& m : t.memory)
            {
                text += (text.empty() ? "" : ", ") + m.name + ": " + ComparisonText(m.comparison, MemoryKindOf(m.name));
            }
            b.lines.push_back("memory: {" + text + "}");
            break;
        }
        }
        return b;
    }

    std::string WritesText(const std::vector<std::pair<Field, Operand>>& fields) const
    {
        std::string text;
        for (const auto& [field, value] : fields)
        {
            text += (text.empty() ? "" : ", ") + std::string(GetFieldInfo(field).name) + ": " + ValueText(value, FieldKind(field));
        }
        return text;
    }

    Block ActionsBlock(const std::vector<Action>& actions, const std::vector<MemoryDeclaration>& memory) const
    {
        Block b;
        for (const auto& a : actions)
        {
            AsItem(b, ActionBlock(a, memory));
        }
        return b;
    }

    Block ActionBlock(const Action& a, const std::vector<MemoryDeclaration>& memory) const
    {
        Block b;
        switch (a.kind)
        {
        case Action::Kind::SOUND:
            b.lines.push_back(WithComment("sound: " + Hex(a.value, 2), { Name(names.sound, a.value) }));
            break;
        case Action::Kind::SET_FLAG:
        case Action::Kind::CLEAR_FLAG:
            b.lines.push_back(WithComment(std::string(a.kind == Action::Kind::SET_FLAG ? "set_flag: " : "clear_flag: ") + Hex(a.value, 3),
                { Name(names.flag, a.value) }));
            break;
        case Action::Kind::HIDE:
            b.lines.push_back("hide: " + Slots(a.slots));
            break;
        case Action::Kind::END_LIST:
            b.lines.push_back("end_list: " + std::to_string(a.value));
            break;
        case Action::Kind::RETYPE:
            b.lines.push_back(WithComment("retype: {slots: " + Slots(a.slots) + ", type: " + Hex(a.retype.type, 2) + ", graphic: " +
                Hex(a.retype.graphic, 2) + ", palette: " + std::to_string(a.retype.palette) + ", height: " + Hex(a.retype.height, 2) +
                ", rotation_and_size: " + Hex(a.retype.rotation_and_size, 2) + "}", { Name(names.sprite, a.retype.graphic) }));
            break;
        case Action::Kind::SET:
        {
            std::string inner;
            switch (a.target)
            {
            case Action::Target::PLAYBACK:
            {
                std::string text;
                for (const auto& [field, value] : a.playback)
                {
                    const auto& info = GetPlayback(field);
                    text += (text.empty() ? "" : ", ") + std::string(info.name) + ": " + Number(value, info.hex);
                }
                inner = "playback: {" + text + "}";
                break;
            }
            case Action::Target::SELF: inner = "self: {" + WritesText(a.fields) + "}"; break;
            case Action::Target::PLAYER: inner = "player: {" + WritesText(a.fields) + "}"; break;
            case Action::Target::ENTITY: inner = "entity: {slot: " + std::to_string(a.slot) + ", " + WritesText(a.fields) + "}"; break;
            case Action::Target::ENTITIES: inner = "entities: {slots: " + Slots(a.slots) + ", " + WritesText(a.fields) + "}"; break;
            case Action::Target::MEMORY:
            {
                std::string text;
                for (const auto& [name, value] : a.memory)
                {
                    text += (text.empty() ? "" : ", ") + name + ": " + ValueText(value, MemoryKindOf(name));
                }
                inner = "memory: {" + text + "}";
                break;
            }
            }
            b.lines.push_back("set: {" + inner + "}");
            break;
        }
        case Action::Kind::IF:
        {
            constexpr std::size_t FLOW_WIDTH = 100;
            const auto flow = flow_tests && !a.test.empty() && a.test.front().kind != Test::Kind::ALL ? TestFlow(a.test.front()) : std::nullopt;
            if (flow && flow->first.size() <= FLOW_WIDTH)
            {
                b.lines.push_back(WithComment("if: " + flow->first, flow->second));
            }
            else
            {
                Under(b, "if", a.test.empty() ? Block{ { "~" } } : TestBlock(a.test.front()));
            }
            Under(b, "then", ActionsBlock(a.then, memory));
            if (!a.otherwise.empty())
            {
                Under(b, "else", ActionsBlock(a.otherwise, memory));
            }
            break;
        }
        }
        return b;
    }
};

std::string Writer::Write(const Condition& c) const
{
    Block b;
    declared = &c.memory;
    b.lines.push_back("Index: " + std::to_string(c.index));
    b.lines.push_back("Name: " + c.name);
    if (c.lua)
    {
        std::string source = *c.lua;
        const bool leading_space = !source.empty() && (source.front() == ' ' || source.front() == '\t');
        b.lines.push_back(leading_space ? "Lua: |2" : "Lua: |");
        std::istringstream lines(source);
        std::string line;
        while (std::getline(lines, line))
        {
            b.lines.push_back(line.empty() ? std::string() : "  " + line);
        }
    }
    else
    {
        if (!c.memory.empty())
        {
            Block mem;
            for (const auto& m : c.memory)
            {
                mem.lines.push_back(m.name + ": {type: " + MEMORY_TYPES[static_cast<int>(m.type)] + ", initial: " +
                    ValueText(m.initial, MemoryKind(m.type)) + ", scope: " + MEMORY_SCOPES[static_cast<int>(m.scope)] + "}");
            }
            Under(b, "Memory", mem);
        }
        if (c.cases.size() == 1 && c.cases.front().met && !c.otherwise_met)
        {
            Under(b, "Test", TestBlock(c.cases.front().when));
            if (!c.cases.front().actions.empty())
            {
                Under(b, "Then", ActionsBlock(c.cases.front().actions, c.memory));
            }
        }
        else
        {
            Block cases;
            for (const auto& k : c.cases)
            {
                Block item;
                Under(item, "when", TestBlock(k.when));
                if (!k.actions.empty())
                {
                    Under(item, "do", ActionsBlock(k.actions, c.memory));
                }
                if (!k.met)
                {
                    item.lines.push_back("result: not_met");
                }
                AsItem(cases, item);
            }
            if (c.cases.empty())
            {
                cases.lines.push_back("[]");
            }
            Under(b, "Cases", cases);
            if (c.otherwise_met)
            {
                b.lines.push_back("Otherwise: met");
            }
        }
    }
    std::string text;
    for (const auto& line : b.lines)
    {
        text += line + "\n";
    }
    return text;
}

// ---------------------------------------------------------------------------------------------
// Normal form

void SortFields(std::vector<FieldTest>& fields)
{
    using Op = Comparison::Op;
    std::stable_sort(fields.begin(), fields.end(), [](const FieldTest& a, const FieldTest& b) { return a.field < b.field; });
    // {min: a} and {max: b} of one field: [a, b]
    for (std::size_t i = 0; i + 1 < fields.size(); ++i)
    {
        auto& a = fields[i];
        auto& b = fields[i + 1];
        if (a.field == b.field && ((a.comparison.op == Op::MIN && b.comparison.op == Op::MAX) ||
                                   (a.comparison.op == Op::MAX && b.comparison.op == Op::MIN)))
        {
            const Operand lo = a.comparison.op == Op::MIN ? a.comparison.operands[0] : b.comparison.operands[0];
            const Operand hi = a.comparison.op == Op::MIN ? b.comparison.operands[0] : a.comparison.operands[0];
            if (!(lo.kind == Operand::Kind::NUMBER && hi.kind == Operand::Kind::NUMBER && lo.number > hi.number))
            {
                a.comparison.op = Op::RANGE;
                a.comparison.operands = { lo, hi };
                fields.erase(fields.begin() + static_cast<std::ptrdiff_t>(i) + 1);
            }
        }
    }
}

void NormaliseComparison(Comparison& c)
{
    using Op = Comparison::Op;
    if (c.op == Op::RANGE && c.operands.size() == 2 && c.operands[0] == c.operands[1])
    {
        c.op = Op::EQ;
        c.operands.resize(1);
    }
    if (c.op == Op::ONE_OF && c.operands.size() == 1)
    {
        c.op = Op::EQ;
    }
}

void NormaliseFields(std::vector<FieldTest>& fields)
{
    for (auto& f : fields)
    {
        NormaliseComparison(f.comparison);
    }
    SortFields(fields);
    for (auto& f : fields)
    {
        NormaliseComparison(f.comparison);
    }
}

void SortUnique(std::vector<int64_t>& v)
{
    std::sort(v.begin(), v.end());
    v.erase(std::unique(v.begin(), v.end()), v.end());
}

Test NormaliseTest(const Test& in)
{
    Test t = in;
    for (auto& c : t.children)
    {
        c = NormaliseTest(c);
    }
    switch (t.kind)
    {
    case Test::Kind::PLAYER:
    case Test::Kind::SELF:
    case Test::Kind::ENTITY:
    case Test::Kind::FIELDS:
        NormaliseFields(t.fields);
        break;
    case Test::Kind::FLAGS:
        SortUnique(t.set);
        SortUnique(t.clear);
        break;
    case Test::Kind::ITEM:
        if (t.count)
        {
            NormaliseComparison(*t.count);
        }
        break;
    case Test::Kind::PLAYBACK:
        for (auto& p : t.playback)
        {
            NormaliseComparison(p.comparison);
        }
        std::stable_sort(t.playback.begin(), t.playback.end(), [](const PlaybackTest& a, const PlaybackTest& b) { return a.field < b.field; });
        break;
    case Test::Kind::MEMORY:
        for (auto& m : t.memory)
        {
            NormaliseComparison(m.comparison);
        }
        break;
    case Test::Kind::FLAG_NUMBER:
        if (t.value)
        {
            NormaliseComparison(*t.value);
        }
        break;
    default:
        break;
    }
    if (t.kind == Test::Kind::ALL || t.kind == Test::Kind::ANY)
    {
        // Flatten the same kind nested in it
        std::vector<Test> flat;
        for (auto& c : t.children)
        {
            if (c.kind == t.kind)
            {
                flat.insert(flat.end(), c.children.begin(), c.children.end());
            }
            else
            {
                flat.push_back(c);
            }
        }
        t.children = flat;
    }
    if (t.kind == Test::Kind::ALL)
    {
        // Merge each subject's tests into its first
        std::vector<Test> merged;
        for (auto& c : t.children)
        {
            const bool mergeable = c.kind == Test::Kind::PLAYER || c.kind == Test::Kind::SELF || c.kind == Test::Kind::ENTITY ||
                                   c.kind == Test::Kind::FLAGS || c.kind == Test::Kind::PLAYBACK || c.kind == Test::Kind::FIELDS;
            Test* into = nullptr;
            if (mergeable)
            {
                for (auto& m : merged)
                {
                    if (m.kind == c.kind && (c.kind != Test::Kind::ENTITY || m.slot == c.slot))
                    {
                        into = &m;
                        break;
                    }
                }
            }
            if (!into)
            {
                merged.push_back(c);
                continue;
            }
            into->fields.insert(into->fields.end(), c.fields.begin(), c.fields.end());
            into->set.insert(into->set.end(), c.set.begin(), c.set.end());
            into->clear.insert(into->clear.end(), c.clear.begin(), c.clear.end());
            into->playback.insert(into->playback.end(), c.playback.begin(), c.playback.end());
            *into = NormaliseTest(*into);
        }
        t.children = merged;
    }
    if ((t.kind == Test::Kind::ALL || t.kind == Test::Kind::ANY) && t.children.size() == 1)
    {
        return t.children.front();
    }
    return t;
}

// sort_writes: a set's fields in the Field order, which is the order a room action applies them in
std::vector<Action> NormaliseActions(const std::vector<Action>& in, bool sort_writes = false)
{
    std::vector<Action> out = in;
    for (auto& a : out)
    {
        for (auto& t : a.test)
        {
            t = NormaliseTest(t);
        }
        if (sort_writes)
        {
            std::stable_sort(a.fields.begin(), a.fields.end(), [](const auto& x, const auto& y) { return x.first < y.first; });
            std::stable_sort(a.playback.begin(), a.playback.end(), [](const auto& x, const auto& y) { return x.first < y.first; });
        }
        a.then = NormaliseActions(a.then, sort_writes);
        a.otherwise = NormaliseActions(a.otherwise, sort_writes);
    }
    return out;
}

void ValidateTest(const Test& t, const Limits& limits, const std::string& where, const std::string& name)
{
    for (const auto& c : t.children)
    {
        ValidateTest(c, limits, where, name);
    }
    for (const auto f : t.set)
    {
        if (f >= limits.flag_count)
        {
            throw std::runtime_error(where + name + StrPrintf(" tests flag 0x%03llX: the game has %lld flags", static_cast<long long>(f),
                static_cast<long long>(limits.flag_count)));
        }
    }
    for (const auto f : t.clear)
    {
        if (f >= limits.flag_count)
        {
            throw std::runtime_error(where + name + StrPrintf(" tests flag 0x%03llX: the game has %lld flags", static_cast<long long>(f),
                static_cast<long long>(limits.flag_count)));
        }
    }
    if (t.kind == Test::Kind::FLAG_NUMBER && t.low + t.bits > limits.flag_count)
    {
        throw std::runtime_error(where + name + StrPrintf(" reads flags 0x%03llX to 0x%03llX: the game has %lld flags", static_cast<long long>(t.low),
            static_cast<long long>(t.low + t.bits - 1), static_cast<long long>(limits.flag_count)));
    }
    if (t.kind == Test::Kind::ITEM && t.item >= limits.item_count)
    {
        throw std::runtime_error(where + name + StrPrintf(" tests item 0x%02llX: the game has %lld items", static_cast<long long>(t.item),
            static_cast<long long>(limits.item_count)));
    }
}

void ValidateActions(const std::vector<Action>& actions, const Limits& limits, const std::string& where, const std::string& name)
{
    for (const auto& a : actions)
    {
        if ((a.kind == Action::Kind::SET_FLAG || a.kind == Action::Kind::CLEAR_FLAG) && a.value >= limits.flag_count)
        {
            throw std::runtime_error(where + name + StrPrintf(" writes flag 0x%03llX: the game has %lld flags", static_cast<long long>(a.value),
                static_cast<long long>(limits.flag_count)));
        }
        for (const auto& t : a.test)
        {
            ValidateTest(t, limits, where, name);
        }
        ValidateActions(a.then, limits, where, name);
        ValidateActions(a.otherwise, limits, where, name);
    }
}

std::string Prefix(const std::string& where)
{
    return where.empty() ? std::string() : where + ": ";
}

} // namespace

// ---------------------------------------------------------------------------------------------
// The parts room actions share (ConditionYaml.h)

namespace Detail {

Test ReadTest(const YAML::Node& node, const std::string& where, const std::string& path, Context context)
{
    return Reader(where, context).ReadTestAt(node, path);
}

std::vector<Action> ReadActions(const YAML::Node& node, const std::string& where, const std::string& path, Context context)
{
    return Reader(where, context).ReadActionsAt(node, path);
}

std::vector<std::string> Keys(const YAML::Node& node, const std::string& where, const std::string& path,
    const std::vector<std::string>& allowed, const std::string& what)
{
    return Reader(where).KeysAt(node, path, allowed, what);
}

int64_t Int(const YAML::Node& node, const std::string& where, const std::string& path, int64_t minimum, int64_t maximum,
    const std::string& what)
{
    return Reader(where).IntAt(node, path, minimum, maximum, what);
}

bool Bool(const YAML::Node& node, const std::string& where, const std::string& path)
{
    return Reader(where).BoolAt(node, path);
}

std::string Scalar(const YAML::Node& node, const std::string& where, const std::string& path, const std::string& what)
{
    return Reader(where).ScalarAt(node, path, what);
}

void Fail(const YAML::Node& node, const std::string& where, const std::string& path, const std::string& message)
{
    Reader(where).FailAt(node, path, message);
}

std::vector<std::string> ActionLines(const Action& action, const Names& names)
{
    return Writer(names, true).ActionLines(action);
}

std::vector<std::string> ActionListLines(const std::vector<Action>& actions, const Names& names)
{
    return Writer(names, true).ActionListLines(actions);
}

std::string WithComment(const std::string& line, const std::vector<std::string>& names)
{
    return ::Landstalker::Conditions::WithComment(line, names);
}

std::string Hex(int64_t value, int digits)
{
    return ::Landstalker::Conditions::Hex(value, digits);
}

std::vector<Action> Normalise(const std::vector<Action>& actions)
{
    return NormaliseActions(actions, true);
}

void Validate(const std::vector<Action>& actions, const Limits& limits, const std::string& where, const std::string& name)
{
    ValidateActions(actions, limits, Prefix(where), name);
}

} // namespace Detail

const FieldInfo& GetFieldInfo(Field field)
{
    return FIELDS.at(static_cast<std::size_t>(field));
}

std::optional<Field> FindField(const std::string& name)
{
    for (const auto& f : FIELDS)
    {
        if (name == f.name)
        {
            return f.field;
        }
    }
    return std::nullopt;
}

Names Names::Default()
{
    Names n;
    n.flag = [](int64_t id) -> std::optional<std::string>
    {
        const auto label = Labels::Get(Labels::C_FLAGS, static_cast<int>(id));
        return label ? std::optional<std::string>(wstr_to_utf8(*label)) : std::nullopt;
    };
    n.sound = [](int64_t id) -> std::optional<std::string>
    {
        const auto label = Labels::Get(Labels::C_SOUNDS, static_cast<int>(id));
        return label ? std::optional<std::string>(wstr_to_utf8(*label)) : std::nullopt;
    };
    return n;
}

std::string GetFileName(int id)
{
    return StrPrintf("Condition%03d", id);
}

bool IsValidName(const std::string& name)
{
    static const std::regex valid(R"(^[A-Za-z_][A-Za-z0-9_]{0,63}$)");
    return std::regex_match(name, valid);
}

std::string GetDefaultName(int id)
{
    const auto label = Labels::Get(Labels::C_TRIGGER, id);
    if (label)
    {
        const std::string name = wstr_to_utf8(*label);
        if (IsValidName(name))
        {
            return name;
        }
    }
    return GetFileName(id);
}

Condition FromYaml(const std::string& yaml, const std::string& where)
{
    return Reader(where).Read(yaml);
}

void Check(const Condition& condition, const std::string& where)
{
    const std::string text = Writer(Names{}).Write(condition);
    Condition back;
    try
    {
        back = FromYaml(text, where);
    }
    catch (const std::exception& e)
    {
        throw std::runtime_error(std::string(e.what()) + "\n" + text);
    }
    if (back != condition)
    {
        throw std::runtime_error(Prefix(where) + "condition " + std::to_string(condition.index) +
            " has parts its YAML can't hold (e.g. a comparison with the wrong number of values)");
    }
}

std::string ToYaml(const Condition& condition, const Names& names)
{
    Check(condition, GetFileName(condition.index));
    return Writer(names).Write(condition);
}

Condition Normalise(const Condition& condition)
{
    Condition c = condition;
    for (auto& k : c.cases)
    {
        k.when = NormaliseTest(k.when);
        k.actions = NormaliseActions(k.actions);
    }
    return c;
}

void Validate(const Condition& condition, const Limits& limits, const std::string& where)
{
    const std::string name = "condition " + std::to_string(condition.index) + " (" + condition.name + ")";
    for (const auto& k : condition.cases)
    {
        ValidateTest(k.when, limits, Prefix(where), name);
        ValidateActions(k.actions, limits, Prefix(where), name);
    }
}

std::string IndexToYaml(const ConditionMap& conditions)
{
    std::string text = "conditions:\n";
    if (conditions.empty())
    {
        return "conditions: []\n";
    }
    for (const auto& [id, c] : conditions)
    {
        text += "  - " + GetFileName(id) + "\n";
    }
    return text;
}

std::vector<int> IndexFromYaml(const std::string& yaml, const std::string& where)
{
    const std::string at = Prefix(where);
    YAML::Node root;
    try
    {
        const auto documents = YAML::LoadAll(yaml);
        if (documents.size() != 1)
        {
            throw std::runtime_error(at + "must hold one YAML document");
        }
        root = documents.front();
    }
    catch (const YAML::Exception& e)
    {
        throw std::runtime_error(at + "isn't YAML: " + e.what());
    }
    if (!root.IsMap() || root.size() != 1 || !root["conditions"])
    {
        throw std::runtime_error(at + "must be a map with one key, conditions");
    }
    const YAML::Node list = root["conditions"];
    if (!list.IsSequence())
    {
        throw std::runtime_error(at + "conditions must be a list of file names (Condition000 ...)");
    }
    static const std::regex file(R"(^Condition([0-9]{3})$)");
    std::vector<int> ids;
    for (std::size_t i = 0; i < list.size(); ++i)
    {
        std::smatch m;
        const std::string name = list[i].IsScalar() ? list[i].Scalar() : std::string();
        if (!std::regex_match(name, m, file) || std::stoi(m[1].str()) > MAX_ID)
        {
            throw std::runtime_error(at + "conditions[" + std::to_string(i) + "] must be Condition000 to Condition255, not " + name);
        }
        const int id = std::stoi(m[1].str());
        if (!ids.empty() && id <= ids.back())
        {
            throw std::runtime_error(at + "conditions[" + std::to_string(i) + "]: " + name + (id == ids.back() ? " is listed twice" :
                " is out of order: the files are listed by id"));
        }
        ids.push_back(id);
    }
    return ids;
}

std::map<std::string, std::string> AllToYaml(const ConditionMap& conditions, const Names& names)
{
    std::map<std::string, std::string> files;
    files[INDEX_FILE] = IndexToYaml(conditions);
    for (const auto& [id, c] : conditions)
    {
        if (c.index != id)
        {
            throw std::runtime_error(GetFileName(id) + " holds condition " + std::to_string(c.index));
        }
        files[GetFileName(id) + ".yaml"] = ToYaml(c, names);
    }
    return files;
}

ConditionMap AllFromYaml(const std::string& index_yaml, const std::function<std::optional<std::string>(const std::string& file)>& read,
    const std::string& where_prefix)
{
    ConditionMap out;
    std::map<std::string, int> names;
    for (const int id : IndexFromYaml(index_yaml, where_prefix + INDEX_FILE))
    {
        const std::string file = GetFileName(id) + ".yaml";
        const auto text = read(file);
        if (!text)
        {
            throw std::runtime_error("There is no " + where_prefix + file + " (" + where_prefix + INDEX_FILE + " lists it)");
        }
        Condition c = FromYaml(*text, where_prefix + file);
        if (c.index != id)
        {
            throw std::runtime_error(where_prefix + file + ": Index is " + std::to_string(c.index) + ": it must be its file's, " + std::to_string(id));
        }
        const auto [it, inserted] = names.emplace(c.name, id);
        if (!inserted)
        {
            throw std::runtime_error(where_prefix + file + ": Name " + c.name + " is also " + GetFileName(it->second) + "'s");
        }
        out.emplace(id, std::move(c));
    }
    return out;
}

} // namespace Conditions
} // namespace Landstalker
