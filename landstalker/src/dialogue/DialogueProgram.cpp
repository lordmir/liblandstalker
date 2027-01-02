#include "DialogueProgram.h"

#include <landstalker/main/Rom.h>
#include <landstalker/main/RomLabels.h>
#include <landstalker/misc/Utils.h>

#include <algorithm>
#include <cctype>
#include <stdexcept>

namespace Landstalker {
namespace Dialogue {
namespace Detail {

void Fail(const std::string& message)
{
    throw std::runtime_error(message);
}

std::string Lower(std::string text)
{
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

std::string Trim(const std::string& text)
{
    const auto b = text.find_first_not_of(" \t\r\n");
    if (b == std::string::npos)
    {
        return "";
    }
    const auto e = text.find_last_not_of(" \t\r\n");
    return text.substr(b, e - b + 1);
}

// ---------------------------------------------------------------------------------------------
// Expressions

namespace {

class ExprParser
{
public:
    ExprParser(const std::string& text, const Defines& defines, const Options& options, int depth)
        : m_text(text), m_defines(defines), m_options(options), m_depth(depth)
    {
    }

    std::optional<int64_t> Parse()
    {
        if (m_depth > 32)
        {
            return std::nullopt;
        }
        const int64_t value = Or();
        Skip();
        if (!m_ok || m_pos != m_text.size())
        {
            return std::nullopt;
        }
        return value;
    }

private:
    void Skip()
    {
        while (m_pos < m_text.size() && std::isspace(static_cast<unsigned char>(m_text[m_pos])))
        {
            ++m_pos;
        }
    }
    bool Peek(const char* op)
    {
        Skip();
        return m_text.compare(m_pos, std::char_traits<char>::length(op), op) == 0;
    }
    bool Eat(const char* op)
    {
        if (Peek(op))
        {
            m_pos += std::char_traits<char>::length(op);
            return true;
        }
        return false;
    }
    int64_t Or()
    {
        int64_t v = Xor();
        for (;;)
        {
            if (Eat("|") || Eat("!"))
            {
                v |= Xor();
            }
            else
            {
                return v;
            }
        }
    }
    int64_t Xor()
    {
        int64_t v = And();
        while (Eat("^"))
        {
            v ^= And();
        }
        return v;
    }
    int64_t And()
    {
        int64_t v = Cmp();
        while (Eat("&"))
        {
            v &= Cmp();
        }
        return v;
    }
    int64_t Cmp()
    {
        int64_t v = Shift();
        for (;;)
        {
            if (Eat("<>"))
            {
                v = (v != Shift()) ? -1 : 0;
            }
            else if (Eat("<="))
            {
                v = (v <= Shift()) ? -1 : 0;
            }
            else if (Eat(">="))
            {
                v = (v >= Shift()) ? -1 : 0;
            }
            else if (Peek("<<") || Peek(">>"))
            {
                return v;
            }
            else if (Eat("=="))
            {
                v = (v == Shift()) ? -1 : 0;
            }
            else if (Eat("="))
            {
                v = (v == Shift()) ? -1 : 0;
            }
            else if (Eat("<"))
            {
                v = (v < Shift()) ? -1 : 0;
            }
            else if (Eat(">"))
            {
                v = (v > Shift()) ? -1 : 0;
            }
            else
            {
                return v;
            }
        }
    }
    int64_t Shift()
    {
        int64_t v = Add();
        for (;;)
        {
            if (Eat("<<"))
            {
                v = v << Add();
            }
            else if (Eat(">>"))
            {
                v = v >> Add();
            }
            else
            {
                return v;
            }
        }
    }
    int64_t Add()
    {
        int64_t v = Mul();
        for (;;)
        {
            if (Eat("+"))
            {
                v += Mul();
            }
            else if (Eat("-"))
            {
                v -= Mul();
            }
            else
            {
                return v;
            }
        }
    }
    int64_t Mul()
    {
        int64_t v = Unary();
        for (;;)
        {
            if (Eat("*"))
            {
                v *= Unary();
            }
            else if (Eat("/"))
            {
                const int64_t d = Unary();
                if (d == 0)
                {
                    m_ok = false;
                    return 0;
                }
                v /= d;
            }
            else
            {
                return v;
            }
        }
    }
    int64_t Unary()
    {
        if (Eat("-"))
        {
            return -Unary();
        }
        if (Eat("+"))
        {
            return Unary();
        }
        if (Eat("~"))
        {
            return ~Unary();
        }
        return Primary();
    }
    int64_t Primary()
    {
        Skip();
        if (Eat("("))
        {
            const int64_t v = Or();
            if (!Eat(")"))
            {
                m_ok = false;
            }
            return v;
        }
        if (m_pos >= m_text.size())
        {
            m_ok = false;
            return 0;
        }
        const char c = m_text[m_pos];
        if (c == '$' || c == '%' || std::isdigit(static_cast<unsigned char>(c)))
        {
            int base = 10;
            if (c == '$')
            {
                base = 16;
                ++m_pos;
            }
            else if (c == '%')
            {
                base = 2;
                ++m_pos;
            }
            const std::size_t start = m_pos;
            int64_t v = 0;
            while (m_pos < m_text.size())
            {
                const char d = static_cast<char>(std::tolower(static_cast<unsigned char>(m_text[m_pos])));
                int digit = -1;
                if (d >= '0' && d <= '9')
                {
                    digit = d - '0';
                }
                else if (d >= 'a' && d <= 'f')
                {
                    digit = d - 'a' + 10;
                }
                if (digit < 0 || digit >= base)
                {
                    break;
                }
                v = v * base + digit;
                ++m_pos;
            }
            if (m_pos == start)
            {
                m_ok = false;
            }
            return v;
        }
        if (std::isalpha(static_cast<unsigned char>(c)) || c == '_' || c == '.' || c == '@')
        {
            const std::size_t start = m_pos;
            while (m_pos < m_text.size() && (std::isalnum(static_cast<unsigned char>(m_text[m_pos])) || m_text[m_pos] == '_' ||
                m_text[m_pos] == '.' || m_text[m_pos] == '@'))
            {
                ++m_pos;
            }
            const std::string name = m_text.substr(start, m_pos - start);
            const auto option = m_options.find(name);
            if (option != m_options.cend())
            {
                return option->second;
            }
            const auto define = m_defines.find(name);
            if (define != m_defines.cend())
            {
                ExprParser inner(define->second, m_defines, m_options, m_depth + 1);
                if (const auto v = inner.Parse())
                {
                    return *v;
                }
            }
            m_ok = false;
            return 0;
        }
        m_ok = false;
        return 0;
    }

    const std::string& m_text;
    const Defines& m_defines;
    const Options& m_options;
    int m_depth = 0;
    std::size_t m_pos = 0;
    bool m_ok = true;
};

} // namespace

std::optional<int64_t> Eval(const std::string& text, const Defines& defines, const Options& options)
{
    ExprParser parser(text, defines, options, 0);
    return parser.Parse();
}

std::vector<std::string> SplitLines(const std::string& text)
{
    std::vector<std::string> lines;
    std::size_t pos = 0;
    while (pos < text.size())
    {
        std::size_t end = text.find('\n', pos);
        if (end == std::string::npos)
        {
            end = text.size();
        }
        std::string line = text.substr(pos, end - pos);
        if (!line.empty() && line.back() == '\r')
        {
            line.pop_back();
        }
        lines.push_back(line);
        pos = end + 1;
    }
    return lines;
}

std::string JoinLines(const std::vector<std::string>& lines, const std::string& original)
{
    const bool crlf = original.find("\r\n") != std::string::npos;
    const bool trailing = !original.empty() && original.back() == '\n';
    std::string out;
    for (std::size_t i = 0; i < lines.size(); ++i)
    {
        out += lines[i];
        if (i + 1 < lines.size() || trailing)
        {
            out += crlf ? "\r\n" : "\n";
        }
    }
    return out;
}

std::optional<AsmLine> ParseLine(const std::string& raw)
{
    std::string text = raw;
    if (!text.empty() && text.back() == '\r')
    {
        text.pop_back();
    }
    AsmLine line;
    // The comment
    char quote = 0;
    std::size_t code_end = text.size();
    for (std::size_t i = 0; i < text.size(); ++i)
    {
        const char c = text[i];
        if (quote)
        {
            if (c == quote)
            {
                quote = 0;
            }
        }
        else if (c == '\'' || c == '"')
        {
            quote = c;
        }
        else if (c == ';')
        {
            code_end = i;
            line.comment = i;
            break;
        }
    }
    std::size_t pos = 0;
    if (code_end > 0 && !std::isspace(static_cast<unsigned char>(text[0])))
    {
        while (pos < code_end && (std::isalnum(static_cast<unsigned char>(text[pos])) || text[pos] == '_' || text[pos] == '.' ||
            text[pos] == '@'))
        {
            ++pos;
        }
        line.label = text.substr(0, pos);
        if (pos < code_end && text[pos] == ':')
        {
            ++pos;
        }
    }
    while (pos < code_end && std::isspace(static_cast<unsigned char>(text[pos])))
    {
        ++pos;
    }
    if (pos < code_end)
    {
        line.mnemonic_begin = pos;
        while (pos < code_end && !std::isspace(static_cast<unsigned char>(text[pos])))
        {
            ++pos;
        }
        line.mnemonic_end = pos;
        line.mnemonic = text.substr(line.mnemonic_begin, pos - line.mnemonic_begin);
        while (pos < code_end && std::isspace(static_cast<unsigned char>(text[pos])))
        {
            ++pos;
        }
        // The operands, split at commas outside parentheses and quotes
        std::size_t end = code_end;
        while (end > pos && std::isspace(static_cast<unsigned char>(text[end - 1])))
        {
            --end;
        }
        if (pos < end)
        {
            int depth = 0;
            quote = 0;
            std::size_t start = pos;
            for (std::size_t i = pos; i <= end; ++i)
            {
                const char c = i < end ? text[i] : ',';
                if (quote)
                {
                    if (c == quote)
                    {
                        quote = 0;
                    }
                    continue;
                }
                if (i < end && (c == '\'' || c == '"'))
                {
                    quote = c;
                }
                else if (c == '(')
                {
                    ++depth;
                }
                else if (c == ')')
                {
                    --depth;
                }
                else if (c == ',' && depth == 0)
                {
                    std::size_t b = start, e = i;
                    while (b < e && std::isspace(static_cast<unsigned char>(text[b])))
                    {
                        ++b;
                    }
                    while (e > b && std::isspace(static_cast<unsigned char>(text[e - 1])))
                    {
                        --e;
                    }
                    line.operands.push_back({ text.substr(b, e - b), b, e });
                    start = i + 1;
                }
            }
        }
    }
    if (line.label.empty() && line.mnemonic.empty())
    {
        return std::nullopt;
    }
    return line;
}

std::vector<std::string> ActiveLines(const std::vector<std::string>& lines, const Defines& defines, const Options& options,
    const std::string& where)
{
    struct Level
    {
        bool parent = true;
        bool active = true;
        bool taken = false;
    };
    std::vector<Level> stack;
    std::vector<std::string> out(lines.size());
    const auto active = [&]() { return stack.empty() || (stack.back().parent && stack.back().active); };
    for (std::size_t i = 0; i < lines.size(); ++i)
    {
        const auto parsed = ParseLine(lines[i]);
        const std::string mnemonic = parsed ? Lower(parsed->mnemonic) : "";
        std::string condition;
        if (parsed && !parsed->operands.empty())
        {
            const auto& first = parsed->operands.front();
            const auto& last = parsed->operands.back();
            condition = lines[i].substr(first.begin, last.end - first.begin);
        }
        if (mnemonic == "if")
        {
            const bool parent = active();
            bool value = false;
            if (parent)
            {
                const auto v = Eval(condition, defines, options);
                if (!v)
                {
                    Fail(where + StrPrintf(" line %d: can't evaluate \"", static_cast<int>(i + 1)) + condition + "\"");
                }
                value = *v != 0;
            }
            stack.push_back({ parent, value, value });
            continue;
        }
        if (mnemonic == "elseif")
        {
            if (stack.empty())
            {
                Fail(where + StrPrintf(" line %d: elseif without if", static_cast<int>(i + 1)));
            }
            auto& level = stack.back();
            bool value = false;
            if (level.parent && !level.taken)
            {
                const auto v = Eval(condition, defines, options);
                if (!v)
                {
                    Fail(where + StrPrintf(" line %d: can't evaluate \"", static_cast<int>(i + 1)) + condition + "\"");
                }
                value = *v != 0;
            }
            level.active = value;
            level.taken = level.taken || value;
            continue;
        }
        if (mnemonic == "else")
        {
            if (stack.empty())
            {
                Fail(where + StrPrintf(" line %d: else without if", static_cast<int>(i + 1)));
            }
            auto& level = stack.back();
            level.active = !level.taken;
            level.taken = true;
            continue;
        }
        if (mnemonic == "endif" || mnemonic == "endc")
        {
            if (stack.empty())
            {
                Fail(where + StrPrintf(" line %d: endif without if", static_cast<int>(i + 1)));
            }
            stack.pop_back();
            continue;
        }
        if (active())
        {
            out[i] = lines[i];
        }
    }
    if (!stack.empty())
    {
        Fail(where + ": an if without its endif");
    }
    return out;
}

void ReadEquates(const std::string& text, Defines& defines)
{
    for (const auto& raw : SplitLines(text))
    {
        const auto line = ParseLine(raw);
        if (!line || line->label.empty())
        {
            continue;
        }
        const std::string m = Lower(line->mnemonic);
        if ((m == "equ" || m == "=" || m == "set") && !line->operands.empty())
        {
            const auto& first = line->operands.front();
            const auto& last = line->operands.back();
            std::string value = raw.substr(first.begin, last.end - first.begin);
            defines.emplace(line->label, Trim(value));
        }
    }
}

bool Opnd::operator==(const Opnd& o) const
{
    if (kind != o.kind)
    {
        return false;
    }
    switch (kind)
    {
    case TARGET:
    case PCREL:
        return loc == o.loc && (loc >= 0 || symbol == o.symbol);
    case DREG: case AREG: case IND: case POSTINC: case PREDEC:
        return reg == o.reg;
    case DISP:
        return reg == o.reg && value == o.value;
    case INDEX:
        return reg == o.reg && index == o.index && value == o.value;
    default:
        return value == o.value;
    }
}

// ---------------------------------------------------------------------------------------------
// ROM patterns

namespace {

std::vector<int> PatternBytes(const std::string& pattern)
{
    std::vector<int> bytes;
    std::string hex;
    for (char c : pattern)
    {
        if (!std::isspace(static_cast<unsigned char>(c)))
        {
            hex += c;
        }
    }
    for (std::size_t i = 0; i + 1 < hex.size(); i += 2)
    {
        const std::string b = hex.substr(i, 2);
        bytes.push_back(b == "??" ? -1 : std::stoi(b, nullptr, 16));
    }
    return bytes;
}

bool MatchBytes(const Rom& rom, uint32_t address, const std::vector<int>& bytes)
{
    if (address + bytes.size() > rom.size())
    {
        return false;
    }
    const uint8_t* data = rom.data();
    for (std::size_t i = 0; i < bytes.size(); ++i)
    {
        if (bytes[i] >= 0 && data[address + i] != bytes[i])
        {
            return false;
        }
    }
    return true;
}

} // namespace

bool MatchAt(const Rom& rom, uint32_t address, const std::string& pattern)
{
    return MatchBytes(rom, address, PatternBytes(pattern));
}

std::vector<uint32_t> FindAll(const Rom& rom, const std::string& pattern, uint32_t begin, uint32_t end)
{
    const auto bytes = PatternBytes(pattern);
    std::vector<uint32_t> found;
    if (end == 0 || end > rom.size())
    {
        end = static_cast<uint32_t>(rom.size());
    }
    if (bytes.empty() || bytes.size() > end)
    {
        return found;
    }
    const uint8_t* data = rom.data();
    for (uint32_t a = begin & ~1u; a + bytes.size() <= end; a += 2)
    {
        if (bytes[0] >= 0 && data[a] != bytes[0])
        {
            continue;
        }
        if (MatchBytes(rom, a, bytes))
        {
            found.push_back(a);
        }
    }
    return found;
}

uint32_t FindOnce(const Rom& rom, const std::string& pattern, const std::string& what)
{
    const auto found = FindAll(rom, pattern);
    if (found.size() != 1)
    {
        Fail(StrPrintf("the ROM's code for %s isn't the code this library knows (found %d times)", what.c_str(),
            static_cast<int>(found.size())));
    }
    return found.front();
}

uint32_t FollowStubs(const Rom& rom, uint32_t address)
{
    for (int i = 0; i < 4 && address + 6 <= rom.size(); ++i)
    {
        const uint16_t op = rom.read<uint16_t>(address);
        if (op == 0x4EFA)
        {
            address = address + 2 + static_cast<int16_t>(rom.read<uint16_t>(address + 2));
        }
        else if (op == 0x4EF9)
        {
            address = rom.read<uint32_t>(address + 2) & 0xFFFFFF;
        }
        else if (op == 0x6000)
        {
            address = address + 2 + static_cast<int16_t>(rom.read<uint16_t>(address + 2));
        }
        else
        {
            break;
        }
    }
    return address;
}

namespace {

struct HelperSignature
{
    const char* name;
    std::vector<const char*> variants;
};

#define DIALOGUE_HELPERS
const HelperSignature HELPERS[] = {
#include "DialogueHelpers.inc"
};
#undef DIALOGUE_HELPERS

} // namespace

std::map<std::string, std::pair<uint32_t, int>> FindHelpers(const Rom& rom)
{
    std::map<std::string, std::pair<uint32_t, int>> found;
    for (const auto& helper : HELPERS)
    {
        std::vector<std::pair<uint32_t, int>> at;
        for (std::size_t v = 0; v < helper.variants.size(); ++v)
        {
            for (const uint32_t a : FindAll(rom, helper.variants[v]))
            {
                at.push_back({ a, static_cast<int>(v) });
            }
        }
        if (at.empty() && std::string(helper.name) == "DisplayIslandMap")
        {
            // A changed island map is the static screens' to refuse (ScreenRules), not the scripts that
            // call it: where the release has it
            for (const auto& section : { RomLabels::IslandMap::DISPLAY_CODE, RomLabels::IslandMap::DISPLAY_CODE_DE })
            {
                try
                {
                    at.push_back({ rom.get_section(section).begin, 0 });
                }
                catch (const std::exception&)
                {
                    // Another release's form
                }
            }
        }
        if (at.size() == 1)
        {
            found[helper.name] = at.front();
        }
        else if (!(at.empty() && (std::string(helper.name) == "GetItemArticle" || std::string(helper.name) == "GetItemUseString" ||
                                    std::string(helper.name) == "GetItemFoundString")))
        {
            Fail(StrPrintf("the ROM's routine %s isn't the code this library knows (found %d times)", helper.name,
                static_cast<int>(at.size())));
        }
    }
    return found;
}

// ---------------------------------------------------------------------------------------------
// ROM decoding

namespace {

const char* const CONDITIONS[16] = { "bra", "bsr", "bhi", "bls", "bcc", "bcs", "bne", "beq", "bvc", "bvs", "bpl", "bmi", "bge", "blt",
    "bgt", "ble" };

uint16_t Word(const Rom& rom, uint32_t a)
{
    return rom.read<uint16_t>(a);
}

std::optional<Opnd> DecodeEa(const Rom& rom, int mode, int reg, char size, uint32_t& at, uint32_t insn_address)
{
    Opnd o;
    o.ext_offset = static_cast<uint8_t>(at - insn_address);
    switch (mode)
    {
    case 0: o.kind = Opnd::DREG; o.reg = reg; return o;
    case 1: o.kind = Opnd::AREG; o.reg = reg; return o;
    case 2: o.kind = Opnd::IND; o.reg = reg; return o;
    case 3: o.kind = Opnd::POSTINC; o.reg = reg; return o;
    case 4: o.kind = Opnd::PREDEC; o.reg = reg; return o;
    case 5:
        o.kind = Opnd::DISP;
        o.reg = reg;
        o.value = static_cast<int16_t>(Word(rom, at));
        o.ext_size = 2;
        at += 2;
        return o;
    case 6:
    {
        const uint16_t ext = Word(rom, at);
        at += 2;
        if ((ext & 0x8000) != 0 || (ext & 0x0800) != 0)
        {
            return std::nullopt;
        }
        o.kind = Opnd::INDEX;
        o.reg = reg;
        o.index = (ext >> 12) & 7;
        o.value = static_cast<int8_t>(ext & 0xFF);
        return o;
    }
    case 7:
        switch (reg)
        {
        case 0:
            o.kind = Opnd::ABS;
            o.value = static_cast<int16_t>(Word(rom, at)) & 0xFFFFFF;
            o.ext_size = 2;
            at += 2;
            return o;
        case 1:
            o.kind = Opnd::ABS;
            o.value = rom.read<uint32_t>(at) & 0xFFFFFF;
            o.ext_size = 4;
            at += 4;
            return o;
        case 2:
            o.kind = Opnd::PCREL;
            o.value = at + static_cast<int16_t>(Word(rom, at));
            at += 2;
            return o;
        case 4:
            o.kind = Opnd::IMM;
            if (size == 'l')
            {
                o.value = rom.read<uint32_t>(at);
                o.ext_size = 4;
                at += 4;
            }
            else
            {
                o.value = Word(rom, at);
                o.ext_size = 2;
                if (size == 'b')
                {
                    o.value &= 0xFF;
                    o.ext_offset += 1;
                    o.ext_size = 1;
                }
                at += 2;
            }
            return o;
        default:
            return std::nullopt;
        }
    default:
        return std::nullopt;
    }
}

uint16_t ReverseBits(uint16_t mask)
{
    uint16_t r = 0;
    for (int i = 0; i < 16; ++i)
    {
        if (mask & (1 << i))
        {
            r |= static_cast<uint16_t>(1 << (15 - i));
        }
    }
    return r;
}

// One instruction (no inline data)
std::optional<Insn> DecodeInsn(const Rom& rom, uint32_t address)
{
    Insn insn;
    insn.address = address;
    const uint16_t w = Word(rom, address);
    uint32_t at = address + 2;
    const auto done = [&]() -> std::optional<Insn> { insn.size = at - address; return insn; };
    if (w == 0x4E75)
    {
        insn.mnemonic = "rts";
        return done();
    }
    if (w == 0x4E71)
    {
        insn.mnemonic = "nop";
        return done();
    }
    if ((w & 0xFFF0) == 0x4E40)
    {
        insn.mnemonic = "trap";
        Opnd o;
        o.value = w & 0xF;
        insn.ops.push_back(o);
        return done();
    }
    if ((w & 0xF000) == 0x6000)
    {
        insn.mnemonic = CONDITIONS[(w >> 8) & 0xF];
        const int d8 = w & 0xFF;
        Opnd o;
        o.kind = Opnd::TARGET;
        if (d8 == 0)
        {
            insn.branch = 'w';
            o.value = at + static_cast<int16_t>(Word(rom, at));
            at += 2;
        }
        else if (d8 == 0xFF)
        {
            return std::nullopt;
        }
        else
        {
            insn.branch = 's';
            o.value = at + static_cast<int8_t>(d8);
        }
        insn.ops.push_back(o);
        return done();
    }
    if ((w & 0xFFC0) == 0x4E80 || (w & 0xFFC0) == 0x4EC0)
    {
        insn.mnemonic = (w & 0xFFC0) == 0x4E80 ? "jsr" : "jmp";
        auto o = DecodeEa(rom, (w >> 3) & 7, w & 7, 'l', at, address);
        if (!o || (o->kind != Opnd::ABS && o->kind != Opnd::PCREL))
        {
            return std::nullopt;
        }
        Opnd t;
        t.kind = Opnd::TARGET;
        t.value = o->value;
        insn.ops.push_back(t);
        return done();
    }
    if ((w & 0xF100) == 0x7000)
    {
        insn.mnemonic = "moveq";
        Opnd i;
        i.value = static_cast<int8_t>(w & 0xFF);
        i.ext_offset = 1;
        i.ext_size = 1;
        Opnd d;
        d.kind = Opnd::DREG;
        d.reg = (w >> 9) & 7;
        insn.ops = { i, d };
        return done();
    }
    if ((w & 0xC000) == 0 && (w & 0x3000) != 0)
    {
        const int sz = (w >> 12) & 3;
        const char size = sz == 1 ? 'b' : sz == 3 ? 'w' : 'l';
        auto src = DecodeEa(rom, (w >> 3) & 7, w & 7, size, at, address);
        auto dst = DecodeEa(rom, (w >> 6) & 7, (w >> 9) & 7, size, at, address);
        if (!src || !dst)
        {
            return std::nullopt;
        }
        insn.mnemonic = std::string(dst->kind == Opnd::AREG ? "movea." : "move.") + size;
        insn.ops = { *src, *dst };
        return done();
    }
    if ((w & 0xFB80) == 0x4880 && (w & 0x0038) != 0)
    {
        const bool to_regs = (w & 0x0400) != 0;
        const char size = (w & 0x0040) ? 'l' : 'w';
        uint16_t mask = Word(rom, at);
        at += 2;
        auto ea = DecodeEa(rom, (w >> 3) & 7, w & 7, size, at, address);
        if (!ea)
        {
            return std::nullopt;
        }
        if (ea->kind == Opnd::PREDEC)
        {
            mask = ReverseBits(mask);
        }
        Opnd list;
        list.kind = Opnd::REGLIST;
        list.value = mask;
        insn.mnemonic = std::string("movem.") + size;
        if (to_regs)
        {
            insn.ops = { *ea, list };
        }
        else
        {
            insn.ops = { list, *ea };
        }
        return done();
    }
    if ((w & 0xFF00) == 0x4200 && ((w >> 6) & 3) != 3)
    {
        const int sz = (w >> 6) & 3;
        const char size = sz == 0 ? 'b' : sz == 1 ? 'w' : 'l';
        auto ea = DecodeEa(rom, (w >> 3) & 7, w & 7, size, at, address);
        if (!ea)
        {
            return std::nullopt;
        }
        insn.mnemonic = std::string("clr.") + size;
        insn.ops = { *ea };
        return done();
    }
    if ((w & 0xFFC0) == 0x50C0)
    {
        auto ea = DecodeEa(rom, (w >> 3) & 7, w & 7, 'b', at, address);
        if (!ea)
        {
            return std::nullopt;
        }
        insn.mnemonic = "st";
        insn.ops = { *ea };
        return done();
    }
    if ((w & 0xF1C0) == 0x41C0)
    {
        auto ea = DecodeEa(rom, (w >> 3) & 7, w & 7, 'l', at, address);
        if (!ea)
        {
            return std::nullopt;
        }
        Opnd a;
        a.kind = Opnd::AREG;
        a.reg = (w >> 9) & 7;
        insn.mnemonic = "lea";
        insn.ops = { *ea, a };
        return done();
    }
    if ((w & 0xF000) == 0xD000 && ((w >> 6) & 7) <= 2)
    {
        const int sz = (w >> 6) & 7;
        const char size = sz == 0 ? 'b' : sz == 1 ? 'w' : 'l';
        auto ea = DecodeEa(rom, (w >> 3) & 7, w & 7, size, at, address);
        if (!ea)
        {
            return std::nullopt;
        }
        Opnd d;
        d.kind = Opnd::DREG;
        d.reg = (w >> 9) & 7;
        insn.mnemonic = std::string("add.") + size;
        insn.ops = { *ea, d };
        return done();
    }
    if (((w & 0xFF00) == 0x0C00 || (w & 0xFF00) == 0x0600) && ((w >> 6) & 3) != 3)
    {
        const int sz = (w >> 6) & 3;
        const char size = sz == 0 ? 'b' : sz == 1 ? 'w' : 'l';
        Opnd i;
        i.ext_offset = 2;
        if (size == 'l')
        {
            i.value = rom.read<uint32_t>(at);
            i.ext_size = 4;
            at += 4;
        }
        else
        {
            i.value = Word(rom, at) & (size == 'b' ? 0xFF : 0xFFFF);
            i.ext_size = 2;
            if (size == 'b')
            {
                i.ext_offset = 3;
                i.ext_size = 1;
            }
            at += 2;
        }
        auto ea = DecodeEa(rom, (w >> 3) & 7, w & 7, size, at, address);
        if (!ea)
        {
            return std::nullopt;
        }
        insn.mnemonic = std::string((w & 0xFF00) == 0x0C00 ? "cmpi." : "addi.") + size;
        insn.ops = { i, *ea };
        return done();
    }
    return std::nullopt;
}

Insn Data(uint32_t address, const std::vector<uint8_t>& bytes)
{
    Insn d;
    d.kind = Insn::DATA;
    d.address = address;
    d.size = static_cast<uint32_t>(bytes.size());
    d.bytes = bytes;
    return d;
}

Insn ActionWord(const Rom& rom, uint32_t address, uint32_t base)
{
    Insn a;
    a.kind = Insn::ACTION;
    a.address = address;
    a.size = 2;
    // Decoded once the modules are known (Resolve)
    a.script_id = static_cast<int16_t>(rom.read<uint16_t>(address));
    a.loc = -2;
    a.base = base;
    return a;
}

bool IsCallTo(const Insn& insn, const std::map<uint32_t, std::string>& names, const char* name)
{
    if (insn.kind != Insn::CODE || (insn.mnemonic != "bsr" && insn.mnemonic != "jsr" && insn.mnemonic != "jmp") || insn.ops.empty())
    {
        return false;
    }
    const auto it = names.find(static_cast<uint32_t>(insn.ops[0].value));
    return it != names.cend() && it->second == name;
}

} // namespace

std::optional<Action> DecodeActionWord(int16_t word, uint32_t base, const Program& program, int* loc, std::string* why)
{
    if (loc)
    {
        *loc = -1;
    }
    if (word & 1)
    {
        const int64_t address = static_cast<int64_t>(base) + word - 1;
        const int64_t offset = address - program.script_start;
        if (offset < 0 || offset % 2 != 0 || offset / 2 >= program.blob_words)
        {
            if (why)
            {
                *why = StrPrintf("the script word at $%06X is outside the Script blob", static_cast<unsigned>(address));
            }
            return std::nullopt;
        }
        return Action::Script(static_cast<uint16_t>(offset / 2));
    }
    const uint32_t target = static_cast<uint32_t>(static_cast<int64_t>(base) + word);
    const auto it = program.by_address.find(target);
    if (it != program.by_address.cend())
    {
        if (loc)
        {
            *loc = it->second;
        }
        return Action::Jump("");
    }
    for (const auto& r : program.routines)
    {
        if (r.second == target && (r.first == CLEAR_TEXTBOX || r.first == GAIN_ITEM))
        {
            return Action::Jump(r.first);
        }
    }
    if (why)
    {
        *why = StrPrintf("the code at $%06X is none of the modules' functions nor a builtin", target);
    }
    return std::nullopt;
}

void DecodeRom(const Rom& rom, ReadInput& input, std::map<std::string, std::pair<uint32_t, int>>& helpers)
{
    Program& p = input.program;
    p.rom = true;
    p.image = rom.get_vec();
    helpers = FindHelpers(rom);
    std::map<uint32_t, std::string> names;
    for (const auto& h : helpers)
    {
        names[h.second.first] = h.first;
        p.routines[h.first] = h.second.first;
    }
    const auto helper = [&](const char* name) {
        const auto it = helpers.find(name);
        if (it == helpers.cend())
        {
            Fail(std::string("the ROM has no ") + name);
        }
        return it->second.first;
    };

    // The blob: FindShopOrError's inline ScriptID 0 (its trap #1 word + offset), up to ProcessScriptWord
    const uint32_t shop_error = FindOnce(rom, "40E7 64?? 4A78 0210 6600 ???? 4E41 ????", "FindShopOrError");
    {
        const uint32_t word_at = shop_error + 14;
        const int16_t w = static_cast<int16_t>(rom.read<uint16_t>(word_at));
        if ((w & 1) == 0)
        {
            Fail("FindShopOrError's trap #1 word isn't a script");
        }
        p.script_start = static_cast<uint32_t>(word_at + w - 1);
        const uint32_t run_text = helper("RunTextCmd");
        uint32_t end = 0;
        for (uint32_t a = run_text; a < run_text + 24; a += 2)
        {
            if (rom.read<uint16_t>(a) == 0x6100)
            {
                end = a + 2 + static_cast<int16_t>(rom.read<uint16_t>(a + 2));
                break;
            }
        }
        if (end <= p.script_start || (end - p.script_start) % 2 != 0)
        {
            Fail("RunTextCmd's call of ProcessScriptWord isn't the code this library knows");
        }
        p.blob_words = static_cast<uint16_t>((end - p.script_start) / 2);
    }

    // The tables
    const auto lea_target = [&](uint32_t lea) {
        if (rom.read<uint16_t>(lea) != 0x41FA)
        {
            Fail(StrPrintf("no lea at $%06X", lea));
        }
        return static_cast<uint32_t>(lea + 2 + static_cast<int16_t>(rom.read<uint16_t>(lea + 2)));
    };
    const uint32_t char_table = lea_target(FindOnce(rom, "41FA ???? D040 3030 0000 6100", "PlayerTalk"));
    const uint32_t char_end = helper("CheckFlagAndDisplayMessage");
    const uint32_t cut_table = lea_target(FindOnce(rom, "48E7 8080 41FA ???? D040 3030 0000 61?? 4CDF 0101 4E75", "PlayCutsceneScript") + 4);
    const uint32_t cut_end = lea_target(FindOnce(rom, "48A7 C000 3039 ???? ???? 41FA ????", "GetDialogueForRoom") + 10);
    const uint32_t shop_table = lea_target(FindOnce(rom, "3031 1000 41FA ????", "RunShopDialogue") + 4);
    const uint32_t item_table = lea_target(FindOnce(rom, "6100 ???? 41FA ???? 1210 6D", "RunShopSpecialItemScript") + 4);
    if (char_end <= char_table || (char_end - char_table) % 2 || cut_end <= cut_table || (cut_end - cut_table) % 2)
    {
        Fail("the script tables' bounds aren't the layout this library knows");
    }

    // First, the tables' raw words (their targets give the modules' starts)
    struct RawEntry
    {
        uint32_t address, base;
        int16_t word;
    };
    std::vector<RawEntry> char_words, cut_words;
    for (uint32_t a = char_table; a < char_end; a += 2)
    {
        char_words.push_back({ a, char_table, static_cast<int16_t>(rom.read<uint16_t>(a)) });
    }
    for (uint32_t a = cut_table; a < cut_end; a += 2)
    {
        cut_words.push_back({ a, cut_table, static_cast<int16_t>(rom.read<uint16_t>(a)) });
    }
    struct RawShop
    {
        uint32_t address;
        std::vector<RawEntry> columns;
    };
    std::vector<RawShop> shop_rows;
    for (uint32_t a = shop_table;; a += 14)
    {
        if (static_cast<int16_t>(rom.read<uint16_t>(a)) < 0)
        {
            break;
        }
        RawShop row{ a, {} };
        for (int c = 0; c < 5; ++c)
        {
            row.columns.push_back({ a + 4 + 2 * c, shop_table, static_cast<int16_t>(rom.read<uint16_t>(a + 4 + 2 * c)) });
        }
        shop_rows.push_back(row);
        if (shop_rows.size() > 1000)
        {
            Fail("ShopScript has no end");
        }
    }
    struct RawSpecial
    {
        uint32_t address;
        uint8_t length;
    };
    std::vector<RawSpecial> special_rows;
    for (uint32_t a = item_table;;)
    {
        if (static_cast<int8_t>(rom.read<uint8_t>(a)) < 0)
        {
            break;
        }
        const uint8_t length = rom.read<uint8_t>(a + 1);
        if (length < 6 || length % 2)
        {
            Fail(StrPrintf("ShopSpecialItemsScript's record at $%06X has length %d", a, length));
        }
        special_rows.push_back({ a, length });
        a += length;
        if (special_rows.size() > 1000)
        {
            Fail("ShopSpecialItemsScript has no end");
        }
    }

    // The modules' extents
    const uint32_t yes_no = helper("HandleYesNoPrompt");
    const uint32_t church = helper("HandleChurchInteraction");
    const uint32_t shop_interaction = helper("HandleShopInteraction");
    const uint32_t player_talk = FindOnce(rom, "48E7FFFE 33FCFFFF00FF1926", "PlayerTalk");
    const auto code_targets = [&](const std::vector<RawEntry>& words) {
        std::vector<uint32_t> t;
        for (const auto& e : words)
        {
            if ((e.word & 1) == 0)
            {
                t.push_back(static_cast<uint32_t>(e.base + e.word));
            }
        }
        return t;
    };
    std::vector<uint32_t> char_targets = code_targets(char_words);
    std::vector<uint32_t> cut_targets = code_targets(cut_words);
    std::vector<uint32_t> shop_targets, special_targets;
    for (const auto& row : shop_rows)
    {
        for (const uint32_t t : code_targets(row.columns))
        {
            shop_targets.push_back(t);
        }
    }
    for (const auto& row : special_rows)
    {
        for (uint32_t off = 4; off < row.length && off <= 8; off += 2)
        {
            const int16_t w = static_cast<int16_t>(rom.read<uint16_t>(row.address + off));
            if ((w & 1) == 0)
            {
                special_targets.push_back(static_cast<uint32_t>(row.address + w));
            }
        }
    }
    std::vector<uint32_t> all_targets;
    for (const auto* v : { &char_targets, &cut_targets, &shop_targets, &special_targets })
    {
        all_targets.insert(all_targets.end(), v->begin(), v->end());
    }
    const auto min_in = [&](uint32_t lo, uint32_t hi, const char* what) {
        uint32_t best = hi;
        for (const uint32_t t : all_targets)
        {
            if (t > lo && t < hi && t < best)
            {
                best = t;
            }
        }
        if (best == hi)
        {
            Fail(std::string("no table reaches the ") + what + " module");
        }
        return best;
    };
    uint32_t max_char = 0;
    for (const uint32_t t : char_targets)
    {
        if (t > church && t < p.script_start)
        {
            max_char = std::max(max_char, t);
        }
    }
    uint32_t cut_start = p.script_start;
    for (const uint32_t t : cut_targets)
    {
        if (t > max_char && t < cut_start)
        {
            cut_start = t;
        }
    }
    struct Extent
    {
        uint32_t begin, end;
    };
    Extent extents[4];
    extents[MODULE_CHARACTERS] = { min_in(church, cut_start, "characters"), cut_start };
    extents[MODULE_CUTSCENES] = { cut_start, p.script_start };
    extents[MODULE_SHOPS] = { min_in(yes_no, church, "shops"), church };
    extents[MODULE_SPECIAL] = { min_in(shop_interaction, player_talk, "special items"), player_talk };
    const char* module_names[4] = { "Characters", "Cutscenes", "Shops", "SpecialItems" };

    // Sweep each module in address order
    int order[4] = { MODULE_SPECIAL, MODULE_SHOPS, MODULE_CHARACTERS, MODULE_CUTSCENES };
    std::sort(std::begin(order), std::end(order), [&](int a, int b) { return extents[a].begin < extents[b].begin; });
    std::map<uint32_t, int> table_counts; // lea targets -> entries
    for (const int m : order)
    {
        Module& mod = p.modules[m];
        mod.name = module_names[m];
        mod.begin = static_cast<int>(p.insns.size());
        uint32_t a = extents[m].begin;
        while (a < extents[m].end)
        {
            const auto table = table_counts.find(a);
            if (table != table_counts.cend())
            {
                p.tables[static_cast<int>(p.insns.size())] = table->second;
                for (int i = 0; i < table->second; ++i)
                {
                    p.by_address[a] = static_cast<int>(p.insns.size());
                    p.insns.push_back(ActionWord(rom, a, table->first));
                    a += 2;
                }
                continue;
            }
            auto insn = DecodeInsn(rom, a);
            if (!insn)
            {
                Fail(StrPrintf("the %s module's code at $%06X isn't code this library knows (%04X)", mod.name.c_str(), a,
                    rom.read<uint16_t>(a)));
            }
            p.by_address[a] = static_cast<int>(p.insns.size());
            const uint32_t next = a + insn->size;
            // Resolve calls' targets to routines now (inline data depends on them)
            if (!insn->ops.empty() && insn->ops[0].kind == Opnd::TARGET && (insn->mnemonic == "bsr" || insn->mnemonic == "jsr" ||
                insn->mnemonic == "jmp"))
            {
                const uint32_t t = static_cast<uint32_t>(insn->ops[0].value);
                if (t < extents[m].begin || t >= extents[m].end)
                {
                    const uint32_t r = FollowStubs(rom, t);
                    insn->ops[0].value = r;
                }
            }
            if (insn->mnemonic == "lea" && insn->ops[0].kind == Opnd::PCREL)
            {
                const uint32_t t = static_cast<uint32_t>(insn->ops[0].value);
                const auto peek = DecodeInsn(rom, next);
                int count = 0;
                if (peek && peek->mnemonic == "moveq" && peek->ops[1].reg == 6)
                {
                    count = static_cast<int>(peek->ops[0].value);
                }
                else if (peek && peek->mnemonic == "nop")
                {
                    count = ARTICLE_FORMS;
                }
                if (count <= 0 || t < next || t >= extents[m].end)
                {
                    Fail(StrPrintf("the local table at $%06X isn't one this library knows", t));
                }
                table_counts[t] = count;
            }
            p.insns.push_back(*insn);
            a = next;
            // The inline data the routine reads after the call
            const auto word_data = [&]() {
                std::vector<uint8_t> b{ rom.read<uint8_t>(a), rom.read<uint8_t>(a + 1) };
                p.insns.push_back(Data(a, b));
                a += 2;
            };
            const auto action = [&](uint32_t base) {
                p.insns.push_back(ActionWord(rom, a, base));
                a += 2;
            };
            const Insn& just = p.insns.back();
            if (just.mnemonic == "trap")
            {
                if (just.ops[0].value == 1)
                {
                    action(a);
                }
                else
                {
                    word_data();
                }
            }
            else if (IsCallTo(just, names, "HandleYesNoPrompt") || IsCallTo(just, names, "HandleShopInteraction") ||
                IsCallTo(just, names, "HandleChurchInteraction") || IsCallTo(just, names, "DisplayItemPriceMessage"))
            {
                int count = 3;
                if (IsCallTo(just, names, "HandleShopInteraction"))
                {
                    count = 4;
                }
                else if (IsCallTo(just, names, "HandleChurchInteraction"))
                {
                    count = 2;
                }
                else if (IsCallTo(just, names, "DisplayItemPriceMessage"))
                {
                    count = helpers.at("DisplayItemPriceMessage").second == 0 ? 1 : ARTICLE_FORMS;
                }
                const uint32_t base = a;
                for (int i = 0; i < count; ++i)
                {
                    action(base);
                }
            }
            else if (IsCallTo(just, names, "SetFlagBitOnTalking") || IsCallTo(just, names, "CheckFlagAndDisplayMessage"))
            {
                const uint32_t base = a;
                word_data();
                action(base);
                action(base);
            }
            else if (IsCallTo(just, names, "ScriptSleep"))
            {
                word_data();
            }
            else if (IsCallTo(just, names, "HandleProgressDependentDialogue"))
            {
                const uint32_t base = a;
                for (int guard = 0;; ++guard)
                {
                    if (guard > 256)
                    {
                        Fail(StrPrintf("the progress records at $%06X have no end", base));
                    }
                    if (static_cast<int8_t>(rom.read<uint8_t>(a)) < 0)
                    {
                        word_data();
                        break;
                    }
                    word_data();
                    action(base);
                }
            }
        }
        if (a != extents[m].end)
        {
            Fail(StrPrintf("the %s module's last instruction runs past $%06X", mod.name.c_str(), extents[m].end));
        }
        mod.end = static_cast<int>(p.insns.size());
    }

    // Resolve the targets
    for (auto& insn : p.insns)
    {
        if (insn.kind == Insn::CODE)
        {
            for (auto& o : insn.ops)
            {
                if (o.kind == Opnd::TARGET || o.kind == Opnd::PCREL)
                {
                    const uint32_t t = static_cast<uint32_t>(o.value);
                    const auto it = p.by_address.find(t);
                    if (it != p.by_address.cend())
                    {
                        o.loc = it->second;
                    }
                    else if (o.kind == Opnd::TARGET)
                    {
                        const auto n = names.find(t);
                        if (n != names.cend())
                        {
                            o.symbol = n->second;
                        }
                    }
                    o.value = 0;
                }
            }
        }
    }
    for (auto& insn : p.insns)
    {
        if (insn.kind == Insn::ACTION && insn.loc == -2)
        {
            const uint32_t base = insn.base;
            std::string why;
            int loc = -1;
            const auto action = DecodeActionWord(static_cast<int16_t>(insn.script_id), base, p, &loc, &why);
            if (!action)
            {
                Fail(StrPrintf("the action word at $%06X: ", insn.address) + why);
            }
            insn.script = action->kind == Action::Kind::SCRIPT;
            insn.script_id = action->script;
            insn.loc = loc;
            insn.routine = action->function;
        }
    }

    // The table entries
    const auto entry = [&](uint32_t address, uint32_t base) {
        TableEntry e;
        std::string why;
        const auto a = DecodeActionWord(static_cast<int16_t>(rom.read<uint16_t>(address)), base, p, &e.loc, &why);
        if (!a)
        {
            Fail(StrPrintf("the table word at $%06X: ", address) + why);
        }
        e.action = *a;
        e.slot.kind = Slot::ACTION;
        e.slot.address = address;
        e.slot.base = base;
        return e;
    };
    for (const auto& w : char_words)
    {
        input.characters.push_back(entry(w.address, w.base));
    }
    for (const auto& w : cut_words)
    {
        input.cutscenes.push_back(entry(w.address, w.base));
    }
    for (const auto& row : shop_rows)
    {
        ShopRow s;
        s.shop.room = rom.read<uint16_t>(row.address);
        s.shop.item_markup = rom.read<uint8_t>(row.address + 2);
        s.shop.lifestock_markup = rom.read<uint8_t>(row.address + 3);
        s.room = { Slot::WORD, row.address };
        s.item_markup = { Slot::BYTE, row.address + 2 };
        s.lifestock_markup = { Slot::BYTE, row.address + 3 };
        for (const auto& c : row.columns)
        {
            s.columns.push_back(entry(c.address, c.base));
        }
        input.shops.push_back(s);
    }
    for (const auto& row : special_rows)
    {
        SpecialRow s;
        s.item.item = rom.read<uint8_t>(row.address);
        s.item_slot = { Slot::BYTE, row.address };
        s.length = row.length;
        s.length_slot = { Slot::BYTE, row.address + 1 };
        const uint16_t room = rom.read<uint16_t>(row.address + 2);
        if (room != 0xFFFF)
        {
            s.item.room = room;
        }
        s.room_slot = { Slot::WORD, row.address + 2 };
        for (uint32_t off = SPECIAL_HEAD_SIZE; off < row.length; off += 2)
        {
            const uint32_t at = row.address + off;
            const int16_t w = static_cast<int16_t>(rom.read<uint16_t>(at));
            int loc = -1;
            const auto a = DecodeActionWord(w, row.address, p, &loc, nullptr);
            if (a && (off <= STEAL_COLUMN || (w & 1) || loc >= 0 || !a->function.empty()))
            {
                TableEntry e;
                e.action = *a;
                e.loc = loc;
                e.slot = { Slot::ACTION, at, row.address };
                s.columns[off] = e;
            }
            else if (off <= STEAL_COLUMN)
            {
                Fail(StrPrintf("ShopSpecialItemsScript's record at $%06X: column %d isn't an action", row.address, off));
            }
            else
            {
                s.data[off] = { Slot::WORD, at };
                s.item.columns[off].data = static_cast<uint16_t>(w);
            }
        }
        input.specials.push_back(s);
    }
}

} // namespace Detail
} // namespace Dialogue
} // namespace Landstalker
