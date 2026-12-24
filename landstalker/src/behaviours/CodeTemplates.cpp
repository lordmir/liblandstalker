#include "CodeTemplates.h"

#include <landstalker/main/Rom.h>
#include <landstalker/misc/Utils.h>

#include "../main/CodeShape.h"

#include <algorithm>
#include <cctype>
#include <regex>
#include <set>
#include <stdexcept>

namespace Landstalker {
namespace CodeTemplates {

// ---------------------------------------------------------------------------------------------
// The templates

std::size_t Token::Size() const
{
    switch (type)
    {
    case Type::BYTES: return bytes.size();
    case Type::BRANCH: return short_branch ? 1 : 2;
    case Type::CALL: return 4;
    case Type::HOLE:
        switch (kind)
        {
        case 'B': return 1;
        case 'b': case 'w': return 2;
        case 'l': case 'a': return 4;
        case 'f': return 6;
        }
    }
    return 0;
}

std::vector<Token> Tokens(const std::string& rom, const std::string& where)
{
    std::vector<Token> tokens;
    std::size_t pos = 0;
    while ((pos = rom.find_first_not_of(' ', pos)) != std::string::npos)
    {
        const std::size_t end = std::min(rom.find(' ', pos), rom.size());
        const std::string text = rom.substr(pos, end - pos);
        pos = end;
        Token t;
        if (text.front() == '{')
        {
            if (text.back() != '}')
            {
                throw std::logic_error(where + ": bad template token " + text);
            }
            const std::string inner = text.substr(1, text.size() - 2);
            if (inner.compare(0, 2, "->") == 0)
            {
                t.type = Token::Type::BRANCH;
                t.name = inner.substr(2);
                if (t.name.size() > 2 && t.name.compare(t.name.size() - 2, 2, ":s") == 0)
                {
                    t.short_branch = true;
                    t.name.resize(t.name.size() - 2);
                }
            }
            else if (inner.compare(0, 5, "call:") == 0)
            {
                t.type = Token::Type::CALL;
                t.name = inner.substr(5);
            }
            else
            {
                const std::size_t colon = inner.find(':');
                if (colon == std::string::npos || colon + 2 != inner.size() || std::string("bBwlfa").find(inner.back()) == std::string::npos)
                {
                    throw std::logic_error(where + ": bad template hole " + text);
                }
                t.type = Token::Type::HOLE;
                t.name = inner.substr(0, colon);
                t.kind = inner.back();
            }
        }
        else
        {
            if (text.size() % 2 != 0)
            {
                throw std::logic_error(where + ": bad template bytes " + text);
            }
            for (std::size_t i = 0; i < text.size(); i += 2)
            {
                t.bytes.push_back(std::stoi(text.substr(i, 2), nullptr, 16));
            }
        }
        tokens.push_back(t);
    }
    return tokens;
}

Template Build(const RawTemplate& raw)
{
    Template t;
    t.name = raw.name;
    for (const auto& rl : raw.lines)
    {
        Line l;
        l.label = rl.label;
        l.gap = std::string(rl.rom) == "{gap}";
        if (!l.gap)
        {
            l.tokens = Tokens(rl.rom, t.name);
        }
        l.mnemonic = rl.mnemonic;
        l.operands.assign(rl.operands.begin(), rl.operands.end());
        l.text = rl.mnemonic;
        for (std::size_t i = 0; i < rl.operands.size(); ++i)
        {
            l.text += std::string(i ? "," : " ") + rl.operands[i];
        }
        for (const auto& token : l.tokens)
        {
            l.size += token.Size();
            if (token.type == Token::Type::HOLE)
            {
                const auto [it, inserted] = t.holes.emplace(token.name, token.kind);
                if (!inserted && it->second != token.kind)
                {
                    throw std::logic_error(t.name + "'s hole " + token.name + " has two kinds");
                }
            }
        }
        t.size += l.size;
        t.lines.push_back(l);
    }
    for (const auto& [a, b] : raw.read) t.read.emplace_back(a, b);
    for (const auto& [a, b] : raw.write) t.write.emplace_back(a, b);
    for (const auto& [a, b] : raw.where) t.where.emplace_back(a, b);
    t.pattern = raw.pattern;
    return t;
}

// ---------------------------------------------------------------------------------------------
// The binders' expressions: integers and lists of them, with C's operators and precedence, and
// the functions flags(byte, mask), fbyte(list), fmask(list), seq(a, b), len(list) and log2(n)

namespace {

class Expression
{
public:
    Expression(const std::string& text, const Env& env) : s(text), env(env) {}

    Value Evaluate()
    {
        Value v = Or();
        Space();
        if (pos != s.size())
        {
            Fail("unexpected text");
        }
        return v;
    }

private:
    const std::string& s;
    const Env& env;
    std::size_t pos = 0;

    [[noreturn]] void Fail(const std::string& why) const
    {
        throw std::logic_error("template expression " + s + ": " + why + " at " + std::to_string(pos));
    }
    void Space()
    {
        while (pos < s.size() && std::isspace(static_cast<unsigned char>(s[pos])))
        {
            ++pos;
        }
    }
    bool Peek(const char* op)
    {
        Space();
        const std::size_t n = std::char_traits<char>::length(op);
        return s.compare(pos, n, op) == 0;
    }
    bool Take(const char* op, const char* unless = nullptr)
    {
        if (!Peek(op) || (unless && s.compare(pos, std::char_traits<char>::length(unless), unless) == 0))
        {
            return false;
        }
        pos += std::char_traits<char>::length(op);
        return true;
    }
    int64_t I(const Value& v) const
    {
        if (v.is_list)
        {
            Fail("a list where a number goes");
        }
        return v.n;
    }
    Value Or()
    {
        Value v = And();
        while (Take("||"))
        {
            const Value r = And();
            v = Value::Int(I(v) || I(r));
        }
        return v;
    }
    Value And()
    {
        Value v = BitOr();
        while (Take("&&"))
        {
            const Value r = BitOr();
            v = Value::Int(I(v) && I(r));
        }
        return v;
    }
    Value BitOr()
    {
        Value v = BitXor();
        while (Take("|", "||"))
        {
            v = Value::Int(I(v) | I(BitXor()));
        }
        return v;
    }
    Value BitXor()
    {
        Value v = BitAnd();
        while (Take("^"))
        {
            v = Value::Int(I(v) ^ I(BitAnd()));
        }
        return v;
    }
    Value BitAnd()
    {
        Value v = Equality();
        while (Take("&", "&&"))
        {
            v = Value::Int(I(v) & I(Equality()));
        }
        return v;
    }
    Value Equality()
    {
        Value v = Relation();
        for (;;)
        {
            if (Take("=="))
            {
                v = Value::Int(v == Relation());
            }
            else if (Take("!="))
            {
                v = Value::Int(!(v == Relation()));
            }
            else
            {
                return v;
            }
        }
    }
    Value Relation()
    {
        Value v = Shift();
        for (;;)
        {
            if (Take("<=")) v = Value::Int(I(v) <= I(Shift()));
            else if (Take(">=")) v = Value::Int(I(v) >= I(Shift()));
            else if (Take("<", "<<")) v = Value::Int(I(v) < I(Shift()));
            else if (Take(">", ">>")) v = Value::Int(I(v) > I(Shift()));
            else return v;
        }
    }
    Value Shift()
    {
        Value v = Add();
        for (;;)
        {
            if (Take("<<")) v = Value::Int(I(v) << I(Add()));
            else if (Take(">>")) v = Value::Int(I(v) >> I(Add()));
            else return v;
        }
    }
    Value Add()
    {
        Value v = Mul();
        for (;;)
        {
            if (Take("+"))
            {
                const Value r = Mul();
                if (v.is_list && r.is_list)
                {
                    auto joined = v.list;
                    joined.insert(joined.end(), r.list.begin(), r.list.end());
                    v = Value::List(joined);
                }
                else
                {
                    v = Value::Int(I(v) + I(r));
                }
            }
            else if (Take("-"))
            {
                v = Value::Int(I(v) - I(Mul()));
            }
            else
            {
                return v;
            }
        }
    }
    Value Mul()
    {
        Value v = Unary();
        for (;;)
        {
            if (Take("*")) v = Value::Int(I(v) * I(Unary()));
            else if (Take("/"))
            {
                const int64_t d = I(Unary());
                if (d == 0) Fail("division by 0");
                v = Value::Int(I(v) / d);
            }
            else if (Take("%"))
            {
                const int64_t d = I(Unary());
                if (d == 0) Fail("division by 0");
                v = Value::Int(I(v) % d);
            }
            else return v;
        }
    }
    Value Unary()
    {
        if (Take("-")) return Value::Int(-I(Unary()));
        if (Take("~")) return Value::Int(~I(Unary()));
        if (Take("!", "!=")) return Value::Int(!I(Unary()));
        return Primary();
    }
    Value Primary()
    {
        Space();
        if (Take("("))
        {
            Value v = Or();
            if (!Take(")")) Fail("no )");
            return v;
        }
        if (Take("["))
        {
            std::vector<int64_t> items;
            if (!Take("]"))
            {
                do
                {
                    items.push_back(I(Or()));
                } while (Take(","));
                if (!Take("]")) Fail("no ]");
            }
            return Value::List(items);
        }
        if (pos < s.size() && std::isdigit(static_cast<unsigned char>(s[pos])))
        {
            std::size_t used = 0;
            const int64_t v = std::stoll(s.substr(pos), &used, 0);
            pos += used;
            return Value::Int(v);
        }
        std::size_t start = pos;
        while (pos < s.size() && (std::isalnum(static_cast<unsigned char>(s[pos])) || s[pos] == '_'))
        {
            ++pos;
        }
        if (start == pos)
        {
            Fail("expected a value");
        }
        const std::string name = s.substr(start, pos - start);
        if (Take("("))
        {
            std::vector<Value> args;
            if (!Take(")"))
            {
                do
                {
                    args.push_back(Or());
                } while (Take(","));
                if (!Take(")")) Fail("no ) after the arguments");
            }
            return Call(name, args);
        }
        const auto it = env.find(name);
        if (it == env.cend())
        {
            Fail("no value " + name);
        }
        return it->second;
    }
    Value Call(const std::string& name, const std::vector<Value>& args) const
    {
        const auto want = [&](std::size_t n)
        {
            if (args.size() != n) Fail(name + " takes " + std::to_string(n) + " arguments");
        };
        const auto list = [&](const Value& v) -> const std::vector<int64_t>&
        {
            if (!v.is_list) Fail(name + " takes a list");
            return v.list;
        };
        if (name == "flags")
        {
            want(2);
            std::vector<int64_t> out;
            for (int bit = 0; bit < 8; ++bit)
            {
                if (I(args[1]) & (1 << bit))
                {
                    out.push_back(I(args[0]) * 8 + bit);
                }
            }
            return Value::List(out);
        }
        if (name == "fbyte")
        {
            want(1);
            const auto& l = list(args[0]);
            if (l.empty()) return Value::Int(-1);
            for (const auto f : l)
            {
                if (f >> 3 != l.front() >> 3) return Value::Int(-1);
            }
            return Value::Int(l.front() >> 3);
        }
        if (name == "fmask")
        {
            want(1);
            int64_t mask = 0;
            for (const auto f : list(args[0]))
            {
                mask |= int64_t(1) << (f & 7);
            }
            return Value::Int(mask);
        }
        if (name == "seq")
        {
            want(2);
            std::vector<int64_t> out;
            for (int64_t i = I(args[0]); i <= I(args[1]) && out.size() < 0x10000; ++i)
            {
                out.push_back(i);
            }
            return Value::List(out);
        }
        if (name == "len")
        {
            want(1);
            return Value::Int(static_cast<int64_t>(list(args[0]).size()));
        }
        if (name == "log2")
        {
            want(1);
            const int64_t n = I(args[0]);
            for (int b = 0; b < 62; ++b)
            {
                if (n == (int64_t(1) << b)) return Value::Int(b);
            }
            return Value::Int(-1);
        }
        Fail("no function " + name);
    }
};

} // namespace

Value Eval(const std::string& text, const Env& env)
{
    return Expression(text, env).Evaluate();
}

// ---------------------------------------------------------------------------------------------
// Patterns

std::string ValueText(const Value& v)
{
    if (!v.is_list)
    {
        return std::to_string(v.n);
    }
    std::string text;
    for (const auto n : v.list)
    {
        text += (text.empty() ? "" : ", ") + std::to_string(n);
    }
    return "[" + text + "]";
}

const char* const FACING_NAMES[4] = { "NE", "SE", "SW", "NW" };

std::string Instantiate(const std::string& pattern, const Env& env)
{
    static const std::regex hole(R"(\$\{([A-Za-z_][A-Za-z0-9_]*)\}|=([A-Za-z_][A-Za-z0-9_]*)(:facing)?)");
    std::string out;
    auto begin = std::sregex_iterator(pattern.begin(), pattern.end(), hole);
    std::size_t last = 0;
    for (auto it = begin; it != std::sregex_iterator(); ++it)
    {
        const auto& m = *it;
        out += pattern.substr(last, static_cast<std::size_t>(m.position()) - last);
        last = static_cast<std::size_t>(m.position() + m.length());
        const std::string name = m[1].matched ? m[1].str() : m[2].str();
        const auto found = env.find(name);
        if (found == env.cend())
        {
            throw std::logic_error("template pattern names " + name + ", which nothing gives");
        }
        if (m[3].matched)
        {
            const Value& v = found->second;
            out += !v.is_list && v.n >= 0 && v.n < 4 ? FACING_NAMES[v.n] : ValueText(v);
        }
        else
        {
            out += ValueText(found->second);
        }
    }
    out += pattern.substr(last);
    // A list a map key holds may be empty (TA_5F's flags: {set, clear}): the key is left out
    static const std::regex empty_first(R"(\b[a-z_]+: \[\], )");
    static const std::regex empty_last(R"(, [a-z_]+: \[\])");
    out = std::regex_replace(std::regex_replace(out, empty_first, ""), empty_last, "");
    return out;
}

std::optional<int64_t> ScalarInt(const YAML::Node& node)
{
    if (!node.IsScalar())
    {
        return std::nullopt;
    }
    static const std::regex number(R"(^-?(0[xX][0-9A-Fa-f]+|[0-9]+)$)");
    const std::string text = node.Scalar();
    if (!std::regex_match(text, number))
    {
        return std::nullopt;
    }
    return std::stoll(text, nullptr, 0);
}

bool Bind(const YAML::Node& pattern, const YAML::Node& node, Env& vars, const std::string& path, std::string& why)
{
    const auto fail = [&](const std::string& message)
    {
        why = (path.empty() ? std::string("the condition") : path) + ": " + message;
        return false;
    };
    const auto bind = [&](const std::string& name, const Value& v)
    {
        const auto [it, inserted] = vars.emplace(name, v);
        if (!inserted && !(it->second == v))
        {
            return fail("the code holds one value for this and " + ValueText(it->second) + ", which must stay equal");
        }
        return true;
    };
    if (pattern.IsScalar())
    {
        const std::string p = pattern.Scalar();
        if (!p.empty() && p.front() == '=')
        {
            const bool facing = p.size() > 7 && p.compare(p.size() - 7, 7, ":facing") == 0;
            const std::string name = p.substr(1, p.size() - 1 - (facing ? 7 : 0));
            if (facing)
            {
                for (int i = 0; i < 4; ++i)
                {
                    if (node.IsScalar() && node.Scalar() == FACING_NAMES[i])
                    {
                        return bind(name, Value::Int(i));
                    }
                }
                return fail("must be a facing");
            }
            if (const auto n = ScalarInt(node))
            {
                return bind(name, Value::Int(*n));
            }
            if (node.IsSequence())
            {
                std::vector<int64_t> items;
                for (std::size_t i = 0; i < node.size(); ++i)
                {
                    const auto n = ScalarInt(node[i]);
                    if (!n)
                    {
                        return fail("must be a number or a list of numbers, as the code holds it");
                    }
                    items.push_back(*n);
                }
                return bind(name, Value::List(items));
            }
            return fail("must be a number, as the code holds it");
        }
        if (p.find("${") != std::string::npos)
        {
            if (!node.IsScalar())
            {
                return fail("must be " + p);
            }
            std::string re;
            std::vector<std::string> names;
            static const std::regex hole(R"(\$\{([A-Za-z_][A-Za-z0-9_]*)\})");
            std::size_t last = 0;
            for (auto it = std::sregex_iterator(p.begin(), p.end(), hole); it != std::sregex_iterator(); ++it)
            {
                const std::string literal = p.substr(last, static_cast<std::size_t>(it->position()) - last);
                for (const char ch : literal)
                {
                    re += std::isalnum(static_cast<unsigned char>(ch)) || ch == '_' ? std::string(1, ch) : std::string("\\") + ch;
                }
                re += "(0[xX][0-9A-Fa-f]+|[0-9]+)";
                names.push_back((*it)[1].str());
                last = static_cast<std::size_t>(it->position() + it->length());
            }
            for (const char ch : p.substr(last))
            {
                re += std::isalnum(static_cast<unsigned char>(ch)) || ch == '_' ? std::string(1, ch) : std::string("\\") + ch;
            }
            std::smatch m;
            const std::string text = node.Scalar();
            if (!std::regex_match(text, m, std::regex(re)))
            {
                return fail("must be " + p + ", not " + text);
            }
            for (std::size_t i = 0; i < names.size(); ++i)
            {
                if (!bind(names[i], Value::Int(std::stoll(m[i + 1].str(), nullptr, 0))))
                {
                    return false;
                }
            }
            return true;
        }
        if (!node.IsScalar())
        {
            return fail("must be " + p);
        }
        const auto a = ScalarInt(pattern);
        const auto b = ScalarInt(node);
        if ((a && b && *a == *b) || (!a && !b && p == node.Scalar()))
        {
            return true;
        }
        return fail("must be " + p + " (the code holds it as part of its instructions), not " + node.Scalar());
    }
    if (pattern.IsSequence())
    {
        // A range of one value is written as that value
        if (node.IsScalar() && pattern.size() == 2 && pattern[0].IsScalar() && pattern[1].IsScalar() &&
            pattern[0].Scalar().front() == '=' && pattern[1].Scalar().front() == '=')
        {
            return Bind(pattern[0], node, vars, path, why) && Bind(pattern[1], node, vars, path, why);
        }
        if (!node.IsSequence())
        {
            return fail("must be a list, as the code holds it");
        }
        if (node.size() != pattern.size())
        {
            return fail("must have " + std::to_string(pattern.size()) + " items, as the code holds it, not " + std::to_string(node.size()));
        }
        for (std::size_t i = 0; i < pattern.size(); ++i)
        {
            if (!Bind(pattern[i], node[i], vars, path + "[" + std::to_string(i) + "]", why))
            {
                return false;
            }
        }
        return true;
    }
    if (pattern.IsMap())
    {
        if (!node.IsMap())
        {
            return fail("must be a map, as the code holds it");
        }
        std::vector<std::string> want, have;
        for (auto it = pattern.begin(); it != pattern.end(); ++it) want.push_back(it->first.Scalar());
        for (auto it = node.begin(); it != node.end(); ++it) have.push_back(it->first.Scalar());
        for (const auto& k : want)
        {
            if (std::find(have.cbegin(), have.cend(), k) == have.cend())
            {
                // A list hole whose key is left out: an empty list
                const YAML::Node p = pattern[k];
                if (p.IsScalar() && !p.Scalar().empty() && p.Scalar().front() == '=' && p.Scalar().find(':') == std::string::npos && pattern.size() > 1)
                {
                    const auto [it, inserted] = vars.emplace(p.Scalar().substr(1), Value::List({}));
                    if (!inserted && !(it->second == Value::List({})))
                    {
                        return fail("has no " + k + ", which the code tests");
                    }
                    continue;
                }
                return fail("has no " + k + ", which the code tests");
            }
        }
        for (const auto& k : have)
        {
            if (std::find(want.cbegin(), want.cend(), k) == want.cend())
            {
                return fail("has " + k + ", which the code doesn't test");
            }
        }
        for (const auto& k : want)
        {
            if (!node[k])
            {
                continue;
            }
            if (!Bind(pattern[k], node[k], vars, path.empty() ? k : path + "." + k, why))
            {
                return false;
            }
        }
        return true;
    }
    return fail("doesn't match the code");
}

// ---------------------------------------------------------------------------------------------
// Bytes

uint32_t Big(const std::vector<uint8_t>& b, std::size_t at, int n)
{
    uint32_t v = 0;
    for (int i = 0; i < n; ++i)
    {
        v = (v << 8) | b.at(at + i);
    }
    return v;
}

void PutBig(std::vector<uint8_t>& b, std::size_t at, uint32_t v, int n)
{
    for (int i = n - 1; i >= 0; --i)
    {
        b.at(at + i) = static_cast<uint8_t>(v & 0xFF);
        v >>= 8;
    }
}

std::optional<int64_t> DecodeHole(char kind, const std::vector<uint8_t>& b, std::size_t at)
{
    switch (kind)
    {
    case 'B': return b.at(at);
    case 'b': return b.at(at) == 0 ? std::optional<int64_t>(b.at(at + 1)) : std::nullopt;
    case 'w': return Big(b, at, 2);
    case 'l': return Big(b, at, 4);
    case 'f':
    {
        const uint32_t bit = Big(b, at, 2);
        const uint32_t address = Big(b, at + 2, 4);
        if (bit > 7 || address < FLAGS_RAM || address >= FLAGS_RAM + FLAG_BYTES) return std::nullopt;
        return static_cast<int64_t>((address - FLAGS_RAM) * 8 + bit);
    }
    case 'a':
    {
        const uint32_t address = Big(b, at, 4);
        if (address < FLAGS_RAM || address >= FLAGS_RAM + FLAG_BYTES) return std::nullopt;
        return static_cast<int64_t>(address - FLAGS_RAM);
    }
    }
    return std::nullopt;
}

// The range a hole of this kind holds
std::pair<int64_t, int64_t> HoleRange(char kind)
{
    switch (kind)
    {
    case 'B': case 'b': return { 0, 0xFF };
    case 'w': return { 0, 0xFFFF };
    case 'l': return { 0, 0xFFFFFFFFLL };
    case 'f': return { 0, FLAG_BYTES * 8 - 1 };
    case 'a': return { 0, FLAG_BYTES - 1 };
    }
    return { 0, -1 };
}

const char* HoleWhat(char kind)
{
    switch (kind)
    {
    case 'B': case 'b': return "a byte (0-255)";
    case 'w': return "a word (0-65535)";
    case 'l': return "a long";
    case 'f': return "a flag (0-0x1FFF)";
    case 'a': return "a flag byte (0-0x3FF)";
    }
    return "?";
}

void EncodeHole(char kind, int64_t v, std::vector<uint8_t>& b, std::size_t at)
{
    switch (kind)
    {
    case 'B': b.at(at) = static_cast<uint8_t>(v); break;
    case 'b': PutBig(b, at, static_cast<uint32_t>(v), 2); break;
    case 'w': PutBig(b, at, static_cast<uint32_t>(v), 2); break;
    case 'l': PutBig(b, at, static_cast<uint32_t>(v), 4); break;
    case 'f':
        PutBig(b, at, static_cast<uint32_t>(v & 7), 2);
        PutBig(b, at + 2, FLAGS_RAM + static_cast<uint32_t>(v >> 3), 4);
        break;
    case 'a': PutBig(b, at, FLAGS_RAM + static_cast<uint32_t>(v), 4); break;
    }
}

std::string Hex(uint32_t v)
{
    return StrPrintf("$%06X", v);
}

std::vector<uint8_t> RomBytes(const Rom& rom, uint32_t address, std::size_t size)
{
    if (address + size > rom.size())
    {
        throw std::runtime_error("the ROM ends before " + Hex(static_cast<uint32_t>(address + size)));
    }
    return rom.read_array<uint8_t>(address, static_cast<uint32_t>(size));
}

void CheckBytes(const Rom& rom, uint32_t address, const std::string& expected, const std::string& what)
{
    std::vector<int> want;
    for (std::size_t i = 0; i < expected.size();)
    {
        if (expected[i] == ' ')
        {
            ++i;
            continue;
        }
        want.push_back(std::stoi(expected.substr(i, 2), nullptr, 16));
        i += 2;
    }
    const auto have = RomBytes(rom, address, want.size());
    for (std::size_t i = 0; i < want.size(); ++i)
    {
        if (have[i] != want[i])
        {
            throw std::runtime_error(what + " at " + Hex(address) + " isn't the code this library knows");
        }
    }
}


std::optional<std::map<std::string, int64_t>> MatchBytes(const Rom& rom, const Template& t, const std::vector<uint8_t>& b, uint32_t address,
    const Externals& externals, std::size_t* lines_matched, std::size_t* size, std::vector<HolePlace>* places)
{
    // Each line's address, up to the first gap; after a gap, from the address a branch gives the
    // line after it
    std::map<std::string, uint32_t> labels = externals.labels;
    std::vector<std::optional<uint32_t>> at(t.lines.size());
    const auto place = [&](std::size_t from, uint32_t start)
    {
        uint32_t a = start;
        for (std::size_t i = from; i < t.lines.size() && !t.lines[i].gap; ++i)
        {
            at[i] = a;
            if (!t.lines[i].label.empty())
            {
                const auto [it, inserted] = labels.emplace(t.lines[i].label, a);
                if (!inserted && it->second != a)
                {
                    return false;
                }
            }
            a += static_cast<uint32_t>(t.lines[i].size);
        }
        return true;
    };
    // Labels after a gap, which a branch binds
    std::set<std::string> later;
    {
        bool gap = false;
        for (const auto& line : t.lines)
        {
            gap = gap || line.gap;
            if (gap && !line.label.empty())
            {
                later.insert(line.label);
            }
        }
    }
    place(0, address);
    for (const auto& name : later)
    {
        labels.erase(name);
    }
    std::map<std::string, int64_t> holes;
    std::vector<HolePlace> found;
    *lines_matched = 0;
    // Binds a name outside the template (a routine) to the code at target
    const auto bind = [&](const std::string& name, uint32_t target)
    {
        const auto known = labels.find(name);
        if (known != labels.cend())
        {
            return known->second == target;
        }
        const bool own = std::any_of(t.lines.cbegin(), t.lines.cend(), [&](const Line& l) { return l.label == name; });
        if (own)
        {
            // A label after a gap: where the code goes on
            labels.emplace(name, target);
            return true;
        }
        if (!externals.routine)
        {
            throw std::logic_error(t.name + " branches to " + name + ", which it doesn't have");
        }
        if (!externals.routine(name, target))
        {
            return false;
        }
        labels.emplace(name, target);
        return true;
    };
    for (std::size_t n = 0; n < t.lines.size(); ++n)
    {
        const Line& line = t.lines[n];
        if (line.gap)
        {
            // The next line is where a branch before the gap said
            if (n + 1 >= t.lines.size() || t.lines[n + 1].label.empty())
            {
                throw std::logic_error(t.name + "'s gap isn't followed by a label");
            }
            const auto next = labels.find(t.lines[n + 1].label);
            if (next == labels.cend() || next->second < address + 2)
            {
                return std::nullopt;
            }
            labels.erase(next->first);
            if (!place(n + 1, next->second))
            {
                return std::nullopt;
            }
            ++*lines_matched;
            continue;
        }
        if (!at[n])
        {
            return std::nullopt;
        }
        const std::size_t line_start = *at[n] - address;
        if (line_start + line.size > b.size())
        {
            return std::nullopt;
        }
        std::size_t offset = line_start;
        for (const auto& token : line.tokens)
        {
            switch (token.type)
            {
            case Token::Type::BYTES:
                for (std::size_t i = 0; i < token.bytes.size(); ++i)
                {
                    if (b[offset + i] != token.bytes[i]) return std::nullopt;
                }
                break;
            case Token::Type::HOLE:
            {
                const auto v = DecodeHole(token.kind, b, offset);
                if (!v) return std::nullopt;
                const auto [it, inserted] = holes.emplace(token.name, *v);
                if (!inserted && it->second != *v) return std::nullopt;
                found.push_back({ token.name, token.kind, offset });
                break;
            }
            case Token::Type::BRANCH:
            {
                const int32_t disp = token.short_branch ? static_cast<int8_t>(b[offset]) : static_cast<int16_t>(Big(b, offset, 2));
                if (token.short_branch && disp == 0) return std::nullopt;
                const uint32_t from = address + static_cast<uint32_t>(line_start) + 2;
                if (!bind(token.name, from + static_cast<uint32_t>(disp))) return std::nullopt;
                break;
            }
            case Token::Type::CALL:
            {
                const uint32_t target = Big(b, offset, 4);
                const auto want = externals.call ? externals.call(token.name) : std::nullopt;
                if (want ? target != *want : !bind(token.name, target)) return std::nullopt;
                break;
            }
            }
            offset += token.Size();
        }
        ++*lines_matched;
    }
    if (size)
    {
        std::size_t end = 0;
        for (std::size_t n = 0; n < t.lines.size(); ++n)
        {
            if (at[n])
            {
                end = std::max<std::size_t>(end, *at[n] - address + t.lines[n].size);
            }
        }
        *size = end;
    }
    if (places)
    {
        *places = found;
    }
    return holes;
}
// ---------------------------------------------------------------------------------------------
// The disassembly's text

std::vector<std::string> SplitOperands(const std::string& text)
{
    std::vector<std::string> out;
    std::string cur;
    int depth = 0;
    bool quoted = false;
    for (const char c : text)
    {
        if (c == '\'' || c == '"') quoted = !quoted;
        if (!quoted && c == '(') ++depth;
        if (!quoted && c == ')') --depth;
        if (!quoted && c == ',' && depth == 0)
        {
            out.push_back(Trim(cur));
            cur.clear();
            continue;
        }
        cur += c;
    }
    if (!Trim(cur).empty())
    {
        out.push_back(Trim(cur));
    }
    return out;
}

std::string StripComment(const std::string& line)
{
    bool quoted = false;
    for (std::size_t i = 0; i < line.size(); ++i)
    {
        if (line[i] == '\'' || line[i] == '"') quoted = !quoted;
        if (!quoted && line[i] == ';') return line.substr(0, i);
    }
    return line;
}

// An operand's text with each number literal ($hex, %binary, decimal) written in decimal, so that
// two spellings of one value ($02, $2, 2) compare equal. A digit inside a name (a0, Sprite1_X) is
// part of the name.
std::string CanonicalNumbers(const std::string& text)
{
    const auto is_name = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '.'; };
    std::string out;
    std::size_t i = 0;
    while (i < text.size())
    {
        const char c = text[i];
        const bool after_name = i > 0 && is_name(text[i - 1]);
        int base = 0;
        std::size_t start = i;
        if (!after_name && c == '$' && i + 1 < text.size() && std::isxdigit(static_cast<unsigned char>(text[i + 1])))
        {
            base = 16;
            start = i + 1;
        }
        else if (!after_name && c == '%' && i + 1 < text.size() && (text[i + 1] == '0' || text[i + 1] == '1'))
        {
            base = 2;
            start = i + 1;
        }
        else if (!after_name && std::isdigit(static_cast<unsigned char>(c)))
        {
            base = 10;
        }
        if (base == 0)
        {
            out += c;
            ++i;
            continue;
        }
        std::size_t end = start;
        uint64_t value = 0;
        while (end < text.size())
        {
            const char d = static_cast<char>(std::tolower(static_cast<unsigned char>(text[end])));
            const int digit = std::isdigit(static_cast<unsigned char>(d)) ? d - '0' : (d >= 'a' && d <= 'f') ? d - 'a' + 10 : 99;
            if (digit >= base)
            {
                break;
            }
            value = value * static_cast<uint64_t>(base) + static_cast<uint64_t>(digit);
            ++end;
        }
        if (end < text.size() && is_name(text[end]) && text[end] != '.')
        {
            // Not a number after all (e.g. 1st): keep the text
            out += text.substr(i, end - i);
            i = end;
            continue;
        }
        out += std::to_string(value);
        i = end;
    }
    return out;
}

// The global labels' blocks of code: each label (not starting with _) to the next, local labels
// marking the line after them
std::map<std::string, std::vector<AsmLine>> AsmBlocks(const std::vector<std::string>& lines)
{
    static const std::regex label(R"(^([A-Za-z_][A-Za-z0-9_]*):?(\s.*)?$)");
    std::map<std::string, std::vector<AsmLine>> blocks;
    std::vector<AsmLine>* current = nullptr;
    std::string pending;
    for (std::size_t n = 0; n < lines.size(); ++n)
    {
        std::string text = StripComment(lines[n]);
        while (!text.empty() && (text.back() == '\r' || std::isspace(static_cast<unsigned char>(text.back()))))
        {
            text.pop_back();
        }
        if (Trim(text).empty())
        {
            continue;
        }
        if (!std::isspace(static_cast<unsigned char>(text.front())))
        {
            std::smatch m;
            if (!std::regex_match(text, m, label))
            {
                current = nullptr;
                continue;
            }
            const std::string name = m[1].str();
            const std::string rest = m[2].matched ? Trim(m[2].str()) : std::string();
            if (name.front() == '_')
            {
                pending = name;
            }
            else if (rest.empty() || rest.back() == ':')
            {
                current = &blocks[name];
                pending.clear();
            }
            else
            {
                // e.g. "TriggerDispatch module", or an equate: not code this reads
                current = nullptr;
            }
            continue;
        }
        if (!current)
        {
            continue;
        }
        const std::string body = Trim(text);
        std::size_t split = 0;
        while (split < body.size() && !std::isspace(static_cast<unsigned char>(body[split])))
        {
            ++split;
        }
        AsmLine l;
        l.label = pending;
        pending.clear();
        l.mnemonic = body.substr(0, split);
        std::transform(l.mnemonic.begin(), l.mnemonic.end(), l.mnemonic.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (l.mnemonic == "modend")
        {
            current = nullptr;
            continue;
        }
        l.operands = SplitOperands(body.substr(split));
        l.line = n + 1;
        current->push_back(l);
    }
    return blocks;
}

// An operand's value: numbers, defines and a + b - c of them; nullopt if this can't read it
std::optional<int64_t> AsmValue(const std::string& text, const std::map<std::string, std::string>& defines)
{
    // Sums of products of numbers, constants and parenthesised sums ("(SPRITE_SIZE*8)")
    std::string t = Trim(text);
    if (t.empty())
    {
        return std::nullopt;
    }
    const auto split = [](const std::string& s, const std::string& ops)
    {
        std::vector<std::pair<char, std::string>> parts;
        int depth = 0;
        std::size_t start = 0;
        char op = '+';
        for (std::size_t i = 0; i <= s.size(); ++i)
        {
            if (i < s.size() && s[i] == '(') ++depth;
            if (i < s.size() && s[i] == ')') --depth;
            if (i == s.size() || (depth == 0 && i > start && ops.find(s[i]) != std::string::npos))
            {
                parts.emplace_back(op, s.substr(start, i - start));
                if (i < s.size())
                {
                    op = s[i];
                }
                start = i + 1;
            }
        }
        return parts;
    };
    const auto sum = split(t, "+-");
    int64_t total = 0;
    for (const auto& [sign, term] : sum)
    {
        int64_t product = 1;
        for (const auto& [op, factor] : split(Trim(term), "*"))
        {
            (void)op;
            std::string f = Trim(factor);
            std::optional<int64_t> v;
            if (f.size() >= 2 && f.front() == '(' && f.back() == ')')
            {
                v = AsmValue(f.substr(1, f.size() - 2), defines);
            }
            else
            {
                const int64_t n = CodeShape::Evaluate(f, defines);
                if (n >= 0)
                {
                    v = n;
                }
            }
            if (!v)
            {
                return std::nullopt;
            }
            product *= *v;
        }
        total += sign == '-' ? -product : product;
    }
    return total;
}

std::optional<std::map<std::string, int64_t>> MatchAsm(const Template& t, const std::vector<AsmLine>& code,
    const std::map<std::string, std::string>& defines, const AsmExits& exits, std::size_t* lines_matched)
{
    *lines_matched = 0;
    // The source's local labels, by the template's
    std::map<std::string, std::string> labels;
    for (std::size_t i = 0; i < t.lines.size() && i < code.size(); ++i)
    {
        if (!t.lines[i].label.empty())
        {
            if (code[i].label.empty())
            {
                break;
            }
            labels[t.lines[i].label] = code[i].label;
        }
    }
    const auto branches_to = [&](const std::string& name, const std::string& text)
    {
        const auto own = labels.find(name);
        if (own != labels.cend())
        {
            return own->second == text;
        }
        const auto exit = exits.find(name);
        if (exit != exits.cend())
        {
            return std::find(exit->second.cbegin(), exit->second.cend(), text) != exit->second.cend();
        }
        return text == name;
    };
    std::map<std::string, int64_t> holes;
    for (std::size_t i = 0; i < t.lines.size(); ++i)
    {
        if (i >= code.size())
        {
            return std::nullopt;
        }
        const Line& want = t.lines[i];
        const AsmLine& have = code[i];
        if (want.gap)
        {
            if (have.mnemonic != "{gap}")
            {
                return std::nullopt;
            }
            ++*lines_matched;
            continue;
        }
        if (have.mnemonic != want.mnemonic || have.operands.size() != want.operands.size())
        {
            return std::nullopt;
        }
        if (!want.label.empty() && have.label.empty())
        {
            return std::nullopt;
        }
        for (std::size_t k = 0; k < want.operands.size(); ++k)
        {
            const std::string& pattern = want.operands[k];
            const std::string& text = have.operands[k];
            const std::size_t open = pattern.find('{');
            if (open == std::string::npos)
            {
                // Numbers by value: the source may spell them otherwise than the listing did
                if (text != pattern && CanonicalNumbers(text) != CanonicalNumbers(pattern))
                {
                    return std::nullopt;
                }
                continue;
            }
            const std::size_t close = pattern.find('}', open);
            const std::string name = pattern.substr(open + 1, close - open - 1);
            const std::string prefix = CanonicalNumbers(pattern.substr(0, open));
            const std::string suffix = CanonicalNumbers(pattern.substr(close + 1));
            const std::string canonical = CanonicalNumbers(text);
            if (canonical.size() < prefix.size() + suffix.size() || canonical.compare(0, prefix.size(), prefix) != 0 ||
                canonical.compare(canonical.size() - suffix.size(), suffix.size(), suffix) != 0)
            {
                return std::nullopt;
            }
            const std::string middle = canonical.substr(prefix.size(), canonical.size() - prefix.size() - suffix.size());
            if (name.compare(0, 2, "->") == 0)
            {
                std::string target = name.substr(2);
                if (target.size() > 2 && target.compare(target.size() - 2, 2, ":s") == 0)
                {
                    target.resize(target.size() - 2);
                }
                if (!branches_to(target, middle))
                {
                    return std::nullopt;
                }
                continue;
            }
            if (name.compare(0, 5, "call:") == 0)
            {
                if (!branches_to(name.substr(5), middle))
                {
                    return std::nullopt;
                }
                continue;
            }
            const auto kind = t.holes.find(name);
            if (kind == t.holes.cend())
            {
                throw std::logic_error(t.name + "'s operand names " + name + ", which isn't a hole of its code");
            }
            auto value = AsmValue(middle, defines);
            if (IsForeign(name))
            {
                // Other data's: any text, its value kept if it has one
                if (value)
                {
                    holes.emplace(name, *value);
                }
                continue;
            }
            if (!value)
            {
                return std::nullopt;
            }
            if (kind->second == 'a')
            {
                *value -= FLAGS_RAM;
            }
            const auto [lo, hi] = HoleRange(kind->second);
            if (*value < lo || *value > hi)
            {
                return std::nullopt;
            }
            const auto [it, inserted] = holes.emplace(name, *value);
            if (!inserted && it->second != *value)
            {
                return std::nullopt;
            }
        }
        ++*lines_matched;
    }
    return holes;
}
} // namespace CodeTemplates
} // namespace Landstalker
