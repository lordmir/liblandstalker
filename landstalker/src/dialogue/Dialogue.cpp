#include <landstalker/dialogue/Dialogue.h>

#include <landstalker/misc/Utils.h>

#include <stdexcept>

namespace Landstalker {
namespace Dialogue {

std::optional<uint16_t> EncodeWord(const Word& word, uint16_t strings_begin, std::string* why)
{
    const auto fail = [&](const std::string& message) -> std::optional<uint16_t> {
        if (why)
        {
            *why = message;
        }
        return std::nullopt;
    };
    uint16_t bits = 0;
    const auto argument = [&](int64_t a) -> bool {
        if (a < 0 || a >= INDIRECT_ARGUMENT)
        {
            return false;
        }
        bits |= static_cast<uint16_t>(a);
        return true;
    };
    switch (word.kind)
    {
    case Word::Kind::STRING:
        if (word.value < strings_begin || word.value - strings_begin > 0x1FFF)
        {
            return fail(StrPrintf("string %d is outside %d to %d", word.value, strings_begin, strings_begin + 0x1FFF));
        }
        bits = static_cast<uint16_t>(0x8000 | (word.value - strings_begin));
        break;
    case Word::Kind::LOAD_ITEM:
    case Word::Kind::LOAD_SPECIAL:
        if (word.slot > 3)
        {
            return fail(StrPrintf("text-item slot %d isn't 0 to 3", word.slot));
        }
        bits = static_cast<uint16_t>(word.slot << 10);
        if ((word.kind == Word::Kind::LOAD_ITEM && word.value >= SPECIAL_BASE) ||
            !argument(word.kind == Word::Kind::LOAD_ITEM ? word.value : word.value + SPECIAL_BASE))
        {
            return fail(StrPrintf("the argument %d doesn't fit", word.value));
        }
        break;
    case Word::Kind::NUMBER:
        bits = 4 << 10;
        if (!argument(word.value))
        {
            return fail(StrPrintf("the number %d isn't 0 to 1022", word.value));
        }
        break;
    case Word::Kind::SET_FLAG:
        bits = 5 << 10;
        if (word.value >= SPECIAL_BASE || !argument(word.value))
        {
            return fail(StrPrintf("flag %d isn't below 1000", word.value));
        }
        break;
    case Word::Kind::SPECIAL:
        bits = 5 << 10;
        if (word.value < SPECIAL_BASE || !argument(word.value))
        {
            return fail(StrPrintf("special action %d isn't 1000 to 1022", word.value));
        }
        break;
    case Word::Kind::SPEAKER:
    case Word::Kind::SPECIAL_SPEAKER:
        bits = 6 << 10;
        if ((word.kind == Word::Kind::SPEAKER && word.value >= SPECIAL_BASE) ||
            !argument(word.kind == Word::Kind::SPEAKER ? word.value : word.value + SPECIAL_BASE))
        {
            return fail(StrPrintf("the speaker %d doesn't fit", word.value));
        }
        break;
    case Word::Kind::CUTSCENE:
        bits = 7 << 10;
        if (!argument(word.value))
        {
            return fail(StrPrintf("cutscene %d isn't 0 to 1022", word.value));
        }
        break;
    }
    if (word.clear)
    {
        bits |= 0x4000;
    }
    if (word.end)
    {
        bits |= 0x2000;
    }
    return bits;
}

std::optional<Word> DecodeWord(uint16_t bits, uint16_t strings_begin, std::string* why)
{
    Word w;
    w.clear = (bits & 0x4000) != 0;
    w.end = (bits & 0x2000) != 0;
    if (bits & 0x8000)
    {
        w.kind = Word::Kind::STRING;
        w.value = static_cast<uint16_t>((bits & 0x1FFF) + strings_begin);
        return w;
    }
    const int action = (bits >> 10) & 7;
    const uint16_t argument = bits & 0x3FF;
    if (argument == INDIRECT_ARGUMENT)
    {
        if (why)
        {
            *why = "the argument $3FF (an indirect value) isn't one this library reads";
        }
        return std::nullopt;
    }
    switch (action)
    {
    case 0: case 1: case 2: case 3:
        w.slot = static_cast<uint8_t>(action);
        w.kind = argument < SPECIAL_BASE ? Word::Kind::LOAD_ITEM : Word::Kind::LOAD_SPECIAL;
        w.value = argument < SPECIAL_BASE ? argument : static_cast<uint16_t>(argument - SPECIAL_BASE);
        break;
    case 4:
        w.kind = Word::Kind::NUMBER;
        w.value = argument;
        break;
    case 5:
        w.kind = argument < SPECIAL_BASE ? Word::Kind::SET_FLAG : Word::Kind::SPECIAL;
        w.value = argument;
        break;
    case 6:
        w.kind = argument < SPECIAL_BASE ? Word::Kind::SPEAKER : Word::Kind::SPECIAL_SPEAKER;
        w.value = argument < SPECIAL_BASE ? argument : static_cast<uint16_t>(argument - SPECIAL_BASE);
        break;
    default:
        w.kind = Word::Kind::CUTSCENE;
        w.value = argument;
        break;
    }
    return w;
}

bool Statement::Ends() const
{
    switch (kind)
    {
    case Kind::RETURN:
    case Kind::BRANCH:
    case Kind::PROGRESS:
    case Kind::PRICE_MESSAGE:
    case Kind::SHOP:
    case Kind::END_GAME:
        return true;
    default:
        return false;
    }
}

std::map<std::string, const Function*> DialogueData::FunctionsByName() const
{
    std::map<std::string, const Function*> m;
    for (const auto* list : { &character_functions, &cutscene_functions, &shop_functions, &special_item_functions })
    {
        for (const auto& f : *list)
        {
            m[f.name] = &f;
        }
    }
    return m;
}

std::vector<std::string> RegisterNames(uint16_t mask)
{
    std::vector<std::string> names;
    for (int r = 0; r < 16; ++r)
    {
        if (mask & (1 << r))
        {
            names.push_back(StrPrintf("%c%d", r < 8 ? 'd' : 'a', r & 7));
        }
    }
    return names;
}

std::optional<uint16_t> RegisterMask(const std::vector<std::string>& names)
{
    uint16_t mask = 0;
    for (const auto& n : names)
    {
        if (n.size() != 2 || (n[0] != 'd' && n[0] != 'a') || n[1] < '0' || n[1] > '7')
        {
            return std::nullopt;
        }
        const int r = (n[0] == 'a' ? 8 : 0) + (n[1] - '0');
        if (mask & (1 << r))
        {
            return std::nullopt;
        }
        mask |= static_cast<uint16_t>(1 << r);
    }
    return mask;
}

} // namespace Dialogue
} // namespace Landstalker
