#include "M68k.h"

#include <algorithm>
#include <cctype>
#include <stdexcept>

namespace Landstalker {
namespace Cutscenes {
namespace M68k {

namespace {

uint32_t Word(const std::vector<uint8_t>& b, uint32_t at)
{
    if (at + 2 > b.size())
    {
        throw std::out_of_range("past the ROM's end");
    }
    return (static_cast<uint32_t>(b[at]) << 8) | b[at + 1];
}

uint32_t Long(const std::vector<uint8_t>& b, uint32_t at)
{
    return (Word(b, at) << 16) | Word(b, at + 2);
}

int64_t Signed(uint32_t v, int bytes)
{
    const int shift = 64 - 8 * bytes;
    return static_cast<int64_t>(static_cast<uint64_t>(v) << shift) >> shift;
}

char SizeOf(uint32_t bits)
{
    switch (bits)
    {
    case 0: return 'b';
    case 1: return 'w';
    case 2: return 'l';
    default: return 0;
    }
}

// The effective address of mode/reg, its extension words at pos (advanced past them)
std::optional<Operand> Ea(int mode, int reg, char size, const std::vector<uint8_t>& b, uint32_t& pos)
{
    Operand o;
    switch (mode)
    {
    case 0: o.mode = Mode::DN; o.reg = reg; return o;
    case 1: o.mode = Mode::AN; o.reg = reg; return o;
    case 2: o.mode = Mode::IND; o.reg = reg; return o;
    case 3: o.mode = Mode::POSTINC; o.reg = reg; return o;
    case 4: o.mode = Mode::PREDEC; o.reg = reg; return o;
    case 5:
        o.mode = Mode::DISP;
        o.reg = reg;
        o.value = Signed(Word(b, pos), 2);
        o.place = { pos, 2, 0 };
        pos += 2;
        return o;
    case 6:
    {
        const uint32_t ext = Word(b, pos);
        if (ext & 0x0700)
        {
            return std::nullopt; // A 68020 full extension
        }
        o.mode = Mode::INDEX;
        o.reg = reg;
        o.xreg = (ext >> 12) & 0xF;
        o.xlong = (ext & 0x0800) != 0;
        o.value = Signed(ext & 0xFF, 1);
        o.place = { pos + 1, 1, 0 };
        pos += 2;
        return o;
    }
    case 7:
        switch (reg)
        {
        case 0:
            o.mode = Mode::ABSW;
            o.value = Signed(Word(b, pos), 2) & 0xFFFFFF;
            o.place = { pos, 2, 0 };
            pos += 2;
            return o;
        case 1:
            o.mode = Mode::ABSL;
            o.value = Long(b, pos);
            o.place = { pos, 4, 0 };
            pos += 4;
            return o;
        case 2:
            o.mode = Mode::PCDISP;
            o.value = static_cast<int64_t>(pos) + Signed(Word(b, pos), 2);
            o.place = { pos, 2, 0 };
            pos += 2;
            return o;
        case 3:
        {
            const uint32_t ext = Word(b, pos);
            if (ext & 0x0700)
            {
                return std::nullopt;
            }
            o.mode = Mode::PCINDEX;
            o.xreg = (ext >> 12) & 0xF;
            o.xlong = (ext & 0x0800) != 0;
            o.value = static_cast<int64_t>(pos) + Signed(ext & 0xFF, 1);
            o.place = { pos + 1, 1, 0 };
            pos += 2;
            return o;
        }
        case 4:
            o.mode = Mode::IMM;
            if (size == 'l')
            {
                o.value = Long(b, pos);
                o.place = { pos, 4, 0 };
                pos += 4;
            }
            else if (size == 'w')
            {
                o.value = Word(b, pos);
                o.place = { pos, 2, 0 };
                pos += 2;
            }
            else if (size == 'b')
            {
                o.value = Word(b, pos) & 0xFF;
                if ((Word(b, pos) & 0xFF00) != 0)
                {
                    return std::nullopt;
                }
                o.place = { pos, 2, 'b' };
                pos += 2;
            }
            else
            {
                return std::nullopt;
            }
            return o;
        default:
            return std::nullopt;
        }
    default:
        return std::nullopt;
    }
}

Operand Dn(int reg)
{
    Operand o;
    o.mode = Mode::DN;
    o.reg = reg;
    return o;
}

Operand An(int reg)
{
    Operand o;
    o.mode = Mode::AN;
    o.reg = reg;
    return o;
}

Operand Imm(int64_t v, Place place = {})
{
    Operand o;
    o.mode = Mode::IMM;
    o.value = v;
    o.place = place;
    return o;
}

const char* const CONDITIONS[16] = { "t", "f", "hi", "ls", "cc", "cs", "ne", "eq", "vc", "vs", "pl", "mi", "ge", "lt", "gt", "le" };

// The flag macros' form: setflag/clrflag/tstflag #id for bset/bclr/btst #n,(g_Flags+k).l
void FoldFlag(Insn& i)
{
    static const std::map<std::string, std::string> names = { { "bset", "setflag" }, { "bclr", "clrflag" }, { "btst", "tstflag" } };
    const auto it = names.find(i.op);
    if (it == names.cend() || i.ops.size() != 2 || i.ops[0].mode != Mode::IMM || i.ops[1].mode != Mode::ABSL)
    {
        return;
    }
    const int64_t address = i.ops[1].value;
    const int64_t bit = i.ops[0].value;
    if (address < FLAGS_RAM || address >= FLAGS_RAM + FLAG_BYTES || bit < 0 || bit > 7)
    {
        return;
    }
    Operand flag = Imm((address - FLAGS_RAM) * 8 + bit);
    // Its places: the bit (as the first operand's) and the address (as the second's), joined in Place's
    // rule: at = the bit word, the address 2 bytes after it
    flag.place = i.ops[0].place;
    flag.place.kind = 'f';
    flag.place.bytes = 6;
    i.op = it->second;
    i.size = 0;
    i.ops = { flag };
}

} // namespace

bool Operand::SameShape(const Operand& o) const
{
    return mode == o.mode && reg == o.reg && xreg == o.xreg && xlong == o.xlong;
}

std::string Insn::Text() const
{
    std::string text = op;
    if (size)
    {
        text += std::string(".") + size;
    }
    for (std::size_t k = 0; k < ops.size(); ++k)
    {
        const Operand& o = ops[k];
        text += k == 0 ? " " : ",";
        char buf[64];
        switch (o.mode)
        {
        case Mode::DN: snprintf(buf, sizeof(buf), "d%d", o.reg); break;
        case Mode::AN: snprintf(buf, sizeof(buf), "a%d", o.reg); break;
        case Mode::IND: snprintf(buf, sizeof(buf), "(a%d)", o.reg); break;
        case Mode::POSTINC: snprintf(buf, sizeof(buf), "(a%d)+", o.reg); break;
        case Mode::PREDEC: snprintf(buf, sizeof(buf), "-(a%d)", o.reg); break;
        case Mode::DISP: snprintf(buf, sizeof(buf), "$%llX(a%d)", static_cast<long long>(o.value), o.reg); break;
        case Mode::INDEX: snprintf(buf, sizeof(buf), "$%llX(a%d,%c%d)", static_cast<long long>(o.value), o.reg, o.xreg < 8 ? 'd' : 'a', o.xreg & 7); break;
        case Mode::ABSW: snprintf(buf, sizeof(buf), "($%llX).w", static_cast<long long>(o.value)); break;
        case Mode::ABSL: snprintf(buf, sizeof(buf), "($%llX).l", static_cast<long long>(o.value)); break;
        case Mode::PCDISP: snprintf(buf, sizeof(buf), "$%llX(pc)", static_cast<long long>(o.value)); break;
        case Mode::PCINDEX: snprintf(buf, sizeof(buf), "$%llX(pc,%c%d)", static_cast<long long>(o.value), o.xreg < 8 ? 'd' : 'a', o.xreg & 7); break;
        case Mode::IMM: snprintf(buf, sizeof(buf), "#$%llX", static_cast<long long>(o.value)); break;
        case Mode::REGLIST: snprintf(buf, sizeof(buf), "<$%04llX>", static_cast<long long>(o.value)); break;
        case Mode::TARGET:
            if (!o.name.empty())
            {
                snprintf(buf, sizeof(buf), "%s", o.name.c_str());
            }
            else
            {
                snprintf(buf, sizeof(buf), "$%llX", static_cast<long long>(o.value));
            }
            break;
        default: snprintf(buf, sizeof(buf), "?"); break;
        }
        text += o.hole.empty() ? std::string(buf) : "{" + o.hole + "}";
    }
    return text;
}

std::optional<Insn> Decode(const std::vector<uint8_t>& b, uint32_t address)
{
    try
    {
        Insn i;
        i.address = address;
        uint32_t pos = address + 2;
        const uint32_t w = Word(b, address);
        const int top = (w >> 12) & 0xF;
        const int mode = (w >> 3) & 7;
        const int reg = w & 7;
        const int reg2 = (w >> 9) & 7;
        const auto ea = [&](int m, int r, char size) -> Operand
        {
            const auto o = Ea(m, r, size, b, pos);
            if (!o)
            {
                throw std::runtime_error("ea");
            }
            return *o;
        };
        const auto done = [&]() -> std::optional<Insn>
        {
            i.length = pos - address;
            FoldFlag(i);
            return i;
        };
        if (w == 0x4E75)
        {
            i.op = "rts";
            return done();
        }
        if (w == 0x4E71)
        {
            i.op = "nop";
            return done();
        }
        if ((w & 0xFFF0) == 0x4E40)
        {
            i.op = "trap";
            i.ops.push_back(Imm(w & 0xF));
            // The sound command word the trap reads after itself
            i.ops.push_back(Imm(Word(b, pos), { pos, 2, 0 }));
            pos += 2;
            return done();
        }
        if ((w & 0xFFC0) == 0x4E80 || (w & 0xFFC0) == 0x4EC0)
        {
            i.op = (w & 0x0040) ? "jmp" : "jsr";
            Operand t = ea(mode, reg, 0);
            if (t.mode == Mode::ABSL || t.mode == Mode::ABSW || t.mode == Mode::PCDISP)
            {
                t.mode = Mode::TARGET;
            }
            i.ops.push_back(t);
            return done();
        }
        if ((w & 0xF1C0) == 0x41C0)
        {
            i.op = "lea";
            i.size = 0;
            i.ops = { ea(mode, reg, 'l'), An(reg2) };
            return done();
        }
        if ((w & 0xFFB8) == 0x4880)
        {
            i.op = "ext";
            i.size = (w & 0x0040) ? 'l' : 'w';
            i.ops = { Dn(reg) };
            return done();
        }
        if ((w & 0xFB80) == 0x4880)
        {
            i.op = "movem";
            i.size = (w & 0x0040) ? 'l' : 'w';
            uint32_t mask = Word(b, pos);
            Operand list;
            list.mode = Mode::REGLIST;
            list.place = { pos, 2, 0 };
            pos += 2;
            if (mode == 4)
            {
                // -(an): bit 0 is a7 .. bit 15 d0
                uint32_t r = 0;
                for (int k = 0; k < 16; ++k)
                {
                    if (mask & (1u << k))
                    {
                        r |= 1u << (15 - k);
                    }
                }
                mask = r;
            }
            list.value = mask;
            const Operand m = ea(mode, reg, i.size);
            if (w & 0x0400)
            {
                i.ops = { m, list };
            }
            else
            {
                i.ops = { list, m };
            }
            return done();
        }
        if ((w & 0xFF00) == 0x4200 || (w & 0xFF00) == 0x4400 || (w & 0xFF00) == 0x4A00)
        {
            const char size = SizeOf((w >> 6) & 3);
            if (!size)
            {
                return std::nullopt;
            }
            i.op = (w & 0xFF00) == 0x4200 ? "clr" : (w & 0xFF00) == 0x4400 ? "neg" : "tst";
            i.size = size;
            i.ops = { ea(mode, reg, size) };
            return done();
        }
        if ((w & 0xFF00) == 0x0800)
        {
            static const char* const ops[4] = { "btst", "bchg", "bclr", "bset" };
            i.op = ops[(w >> 6) & 3];
            const uint32_t bit = Word(b, pos);
            if (bit & 0xFF00)
            {
                return std::nullopt;
            }
            i.ops.push_back(Imm(bit, { pos, 2, 'b' }));
            pos += 2;
            i.ops.push_back(ea(mode, reg, 'b'));
            return done();
        }
        if ((w & 0xF100) == 0x0100 && top == 0)
        {
            static const char* const ops[4] = { "btst", "bchg", "bclr", "bset" };
            i.op = ops[(w >> 6) & 3];
            i.ops = { Dn(reg2), ea(mode, reg, 'b') };
            return done();
        }
        if (top == 0 && (w & 0x0100) == 0)
        {
            static const char* const ops[8] = { "ori", "andi", "subi", "addi", nullptr, "eori", "cmpi", nullptr };
            const char* op = ops[(w >> 9) & 7];
            const char size = SizeOf((w >> 6) & 3);
            if (!op || !size)
            {
                return std::nullopt;
            }
            i.op = op;
            i.size = size;
            Operand imm = ea(7, 4, size);
            i.ops = { imm, ea(mode, reg, size) };
            return done();
        }
        if (top == 1 || top == 2 || top == 3)
        {
            static const char sizes[4] = { 0, 'b', 'l', 'w' };
            i.size = sizes[top];
            const int dmode = (w >> 6) & 7;
            const Operand src = ea(mode, reg, i.size);
            const Operand dst = ea(dmode, reg2, i.size);
            i.op = dmode == 1 ? "movea" : "move";
            i.ops = { src, dst };
            return done();
        }
        if ((w & 0xF100) == 0x7000)
        {
            i.op = "moveq";
            i.size = 'l';
            Operand imm = Imm(Signed(w & 0xFF, 1), { address, 2, 'm' });
            i.ops = { imm, Dn(reg2) };
            return done();
        }
        if (top == 5)
        {
            if ((w & 0x00F8) == 0x00C8)
            {
                i.op = std::string("db") + CONDITIONS[(w >> 8) & 0xF];
                i.ops.push_back(Dn(reg));
                Operand t;
                t.mode = Mode::TARGET;
                t.value = static_cast<int64_t>(pos) + Signed(Word(b, pos), 2);
                t.place = { pos, 2, 0 };
                pos += 2;
                i.ops.push_back(t);
                return done();
            }
            const char size = SizeOf((w >> 6) & 3);
            if (!size)
            {
                return std::nullopt;
            }
            i.op = (w & 0x0100) ? "subq" : "addq";
            i.size = size;
            const int q = reg2 == 0 ? 8 : reg2;
            i.ops = { Imm(q, { address, 2, 'q' }), ea(mode, reg, size) };
            return done();
        }
        if (top == 6)
        {
            const int cc = (w >> 8) & 0xF;
            i.op = cc == 0 ? "bra" : cc == 1 ? "bsr" : std::string("b") + CONDITIONS[cc];
            Operand t;
            t.mode = Mode::TARGET;
            if ((w & 0xFF) == 0)
            {
                i.size = 'w';
                t.value = static_cast<int64_t>(pos) + Signed(Word(b, pos), 2);
                t.place = { pos, 2, 0 };
                pos += 2;
            }
            else if ((w & 0xFF) == 0xFF)
            {
                return std::nullopt;
            }
            else
            {
                i.size = 's';
                t.value = static_cast<int64_t>(pos) + Signed(w & 0xFF, 1);
                t.place = { address + 1, 1, 's' };
            }
            i.ops.push_back(t);
            return done();
        }
        if (top == 0x8 || top == 0x9 || top == 0xB || top == 0xC || top == 0xD)
        {
            const int opmode = (w >> 6) & 7;
            if (top == 0xC && opmode == 3)
            {
                i.op = "mulu";
                i.size = 'w';
                i.ops = { ea(mode, reg, 'w'), Dn(reg2) };
                return done();
            }
            if ((top == 0x9 || top == 0xD || top == 0xB) && (opmode == 3 || opmode == 7))
            {
                i.op = top == 0x9 ? "suba" : top == 0xD ? "adda" : "cmpa";
                i.size = opmode == 7 ? 'l' : 'w';
                i.ops = { ea(mode, reg, i.size), An(reg2) };
                return done();
            }
            const char size = SizeOf(opmode & 3);
            if (!size)
            {
                return std::nullopt;
            }
            i.size = size;
            if (top == 0xB)
            {
                if (opmode < 3)
                {
                    i.op = "cmp";
                    i.ops = { ea(mode, reg, size), Dn(reg2) };
                }
                else
                {
                    i.op = "eor";
                    i.ops = { Dn(reg2), ea(mode, reg, size) };
                }
                return done();
            }
            i.op = top == 0x8 ? "or" : top == 0x9 ? "sub" : top == 0xC ? "and" : "add";
            if (opmode < 3)
            {
                i.ops = { ea(mode, reg, size), Dn(reg2) };
            }
            else
            {
                if (mode == 0 || mode == 1)
                {
                    return std::nullopt; // addx/subx/abcd and the like
                }
                i.ops = { Dn(reg2), ea(mode, reg, size) };
            }
            return done();
        }
        if (top == 0xE)
        {
            const char size = SizeOf((w >> 6) & 3);
            if (!size)
            {
                return std::nullopt;
            }
            static const char* const kinds[4] = { "as", "ls", "rox", "ro" };
            i.op = std::string(kinds[(w >> 3) & 3]) + ((w & 0x0100) ? "l" : "r");
            i.size = size;
            if (w & 0x0020)
            {
                i.ops = { Dn(reg2), Dn(reg) };
            }
            else
            {
                i.ops = { Imm(reg2 == 0 ? 8 : reg2, { address, 2, 'q' }), Dn(reg) };
            }
            return done();
        }
        return std::nullopt;
    }
    catch (const std::exception&)
    {
        return std::nullopt;
    }
}

// ---------------------------------------------------------------------------------------------
// Text

namespace {

std::string Lower(std::string s)
{
    for (auto& c : s)
    {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

std::string Trim(const std::string& s)
{
    const auto a = s.find_first_not_of(" \t");
    if (a == std::string::npos)
    {
        return {};
    }
    const auto e = s.find_last_not_of(" \t\r");
    return s.substr(a, e - a + 1);
}

class Expr
{
public:
    Expr(const std::string& text, const Symbols& symbols) : t(text), symbols(symbols) {}

    std::optional<int64_t> Run()
    {
        const auto v = Or();
        Skip();
        if (!v || p != t.size())
        {
            return std::nullopt;
        }
        return v;
    }

private:
    const std::string& t;
    const Symbols& symbols;
    std::size_t p = 0;

    void Skip()
    {
        while (p < t.size() && (t[p] == ' ' || t[p] == '\t'))
        {
            ++p;
        }
    }
    bool Eat(const char* s)
    {
        Skip();
        const std::size_t n = std::char_traits<char>::length(s);
        if (t.compare(p, n, s) == 0)
        {
            // "<" mustn't take "<<"'s first half and the like
            if (n == 1 && (s[0] == '<' || s[0] == '>') && p + 1 < t.size() && t[p + 1] == s[0])
            {
                return false;
            }
            p += n;
            return true;
        }
        return false;
    }
    using V = std::optional<int64_t>;
    template <typename F, typename G>
    V Binary(F next, std::initializer_list<const char*> ops, G apply)
    {
        V a = (this->*next)();
        while (a)
        {
            bool matched = false;
            for (const char* op : ops)
            {
                if (Eat(op))
                {
                    const V b = (this->*next)();
                    if (!b)
                    {
                        return std::nullopt;
                    }
                    a = apply(op, *a, *b);
                    matched = true;
                    break;
                }
            }
            if (!matched)
            {
                break;
            }
        }
        return a;
    }
    V Or() { return Binary(&Expr::Xor, { "|", "!" }, [](const char*, int64_t a, int64_t b) { return a | b; }); }
    V Xor() { return Binary(&Expr::And, { "^" }, [](const char*, int64_t a, int64_t b) { return a ^ b; }); }
    V And() { return Binary(&Expr::Shift, { "&" }, [](const char*, int64_t a, int64_t b) { return a & b; }); }
    V Shift()
    {
        return Binary(&Expr::Sum, { "<<", ">>" }, [](const char* op, int64_t a, int64_t b) { return op[0] == '<' ? a << b : a >> b; });
    }
    V Sum()
    {
        return Binary(&Expr::Product, { "+", "-" }, [](const char* op, int64_t a, int64_t b) { return op[0] == '+' ? a + b : a - b; });
    }
    V Product()
    {
        return Binary(&Expr::Unary, { "*", "/", "%" }, [](const char* op, int64_t a, int64_t b) -> int64_t
        {
            if (op[0] == '*') return a * b;
            if (b == 0) return 0;
            return op[0] == '/' ? a / b : a % b;
        });
    }
    V Unary()
    {
        if (Eat("-"))
        {
            const V v = Unary();
            return v ? V(-*v) : V();
        }
        if (Eat("~"))
        {
            const V v = Unary();
            return v ? V(~*v) : V();
        }
        if (Eat("+"))
        {
            return Unary();
        }
        return Atom();
    }
    V Atom()
    {
        Skip();
        if (Eat("("))
        {
            const V v = Or();
            if (!Eat(")"))
            {
                return std::nullopt;
            }
            return v;
        }
        if (p >= t.size())
        {
            return std::nullopt;
        }
        const char c = t[p];
        if (c == '$')
        {
            const std::size_t s = ++p;
            while (p < t.size() && std::isxdigit(static_cast<unsigned char>(t[p])))
            {
                ++p;
            }
            if (p == s)
            {
                return std::nullopt;
            }
            return static_cast<int64_t>(std::stoull(t.substr(s, p - s), nullptr, 16));
        }
        if (c == '%')
        {
            const std::size_t s = ++p;
            while (p < t.size() && (t[p] == '0' || t[p] == '1'))
            {
                ++p;
            }
            if (p == s)
            {
                return std::nullopt;
            }
            return static_cast<int64_t>(std::stoull(t.substr(s, p - s), nullptr, 2));
        }
        if (std::isdigit(static_cast<unsigned char>(c)))
        {
            const std::size_t s = p;
            if (c == '0' && p + 1 < t.size() && (t[p + 1] == 'x' || t[p + 1] == 'X'))
            {
                p += 2;
                const std::size_t h = p;
                while (p < t.size() && std::isxdigit(static_cast<unsigned char>(t[p])))
                {
                    ++p;
                }
                return static_cast<int64_t>(std::stoull(t.substr(h, p - h), nullptr, 16));
            }
            while (p < t.size() && std::isdigit(static_cast<unsigned char>(t[p])))
            {
                ++p;
            }
            return static_cast<int64_t>(std::stoull(t.substr(s, p - s)));
        }
        if (std::isalpha(static_cast<unsigned char>(c)) || c == '_' || c == '.' || c == '@')
        {
            const std::size_t s = p;
            while (p < t.size() && (std::isalnum(static_cast<unsigned char>(t[p])) || t[p] == '_' || t[p] == '.' || t[p] == '@'))
            {
                ++p;
            }
            const std::string name = t.substr(s, p - s);
            return symbols ? symbols(name) : std::nullopt;
        }
        return std::nullopt;
    }
};

std::optional<int> Register(const std::string& text, bool& address)
{
    const std::string s = Lower(Trim(text));
    if (s == "sp")
    {
        address = true;
        return 7;
    }
    if (s.size() == 2 && (s[0] == 'd' || s[0] == 'a') && s[1] >= '0' && s[1] <= '7')
    {
        address = s[0] == 'a';
        return s[1] - '0';
    }
    return std::nullopt;
}

// A movem register list ("d7-a0/a5"): bit 0 d0 .. bit 15 a7
std::optional<int64_t> RegisterList(const std::string& text)
{
    int64_t mask = 0;
    std::size_t start = 0;
    while (start <= text.size())
    {
        const std::size_t slash = std::min(text.find('/', start), text.size());
        const std::string part = Trim(text.substr(start, slash - start));
        const std::size_t dash = part.find('-');
        bool a1 = false, a2 = false;
        if (dash == std::string::npos)
        {
            const auto r = Register(part, a1);
            if (!r)
            {
                return std::nullopt;
            }
            mask |= int64_t(1) << (*r + (a1 ? 8 : 0));
        }
        else
        {
            const auto r1 = Register(part.substr(0, dash), a1);
            const auto r2 = Register(part.substr(dash + 1), a2);
            if (!r1 || !r2)
            {
                return std::nullopt;
            }
            const int from = *r1 + (a1 ? 8 : 0);
            const int to = *r2 + (a2 ? 8 : 0);
            if (from > to)
            {
                return std::nullopt;
            }
            for (int k = from; k <= to; ++k)
            {
                mask |= int64_t(1) << k;
            }
        }
        start = slash + 1;
    }
    return mask;
}

bool IsHole(const std::string& s, std::string& name)
{
    const std::string t = Trim(s);
    if (t.size() > 2 && t.front() == '{' && t.back() == '}' && t.find('{', 1) == std::string::npos)
    {
        name = t.substr(1, t.size() - 2);
        return true;
    }
    return false;
}

Operand ParseOperand(const std::string& raw, const Symbols& symbols, bool holes, bool branch)
{
    const std::string s = Trim(raw);
    Operand o;
    const auto value = [&](const std::string& e) -> int64_t
    {
        std::string h;
        if (holes && IsHole(e, h))
        {
            o.hole = h;
            return 0;
        }
        const auto v = Evaluate(e, symbols);
        if (!v)
        {
            throw std::runtime_error("can't read the value of \"" + Trim(e) + "\"");
        }
        return *v;
    };
    if (branch)
    {
        o.mode = Mode::TARGET;
        std::string h;
        if (holes && IsHole(s, h))
        {
            o.hole = h;
        }
        else
        {
            o.name = s;
        }
        return o;
    }
    bool is_a = false;
    if (const auto r = Register(s, is_a))
    {
        o.mode = is_a ? Mode::AN : Mode::DN;
        o.reg = *r;
        return o;
    }
    if (!s.empty() && s.front() == '#')
    {
        o.mode = Mode::IMM;
        o.value = value(s.substr(1));
        return o;
    }
    const std::string low = Lower(s);
    if (low.size() > 3 && low.compare(0, 2, "-(") == 0 && low.back() == ')')
    {
        bool a = false;
        const auto r = Register(s.substr(2, s.size() - 3), a);
        if (!r || !a)
        {
            throw std::runtime_error("can't read \"" + s + "\"");
        }
        o.mode = Mode::PREDEC;
        o.reg = *r;
        return o;
    }
    if (low.size() > 3 && low.front() == '(' && low.compare(low.size() - 2, 2, ")+") == 0)
    {
        bool a = false;
        const auto r = Register(s.substr(1, s.size() - 3), a);
        if (!r || !a)
        {
            throw std::runtime_error("can't read \"" + s + "\"");
        }
        o.mode = Mode::POSTINC;
        o.reg = *r;
        return o;
    }
    // (x).l / (x).w
    if (low.size() > 4 && (low.compare(low.size() - 2, 2, ".l") == 0 || low.compare(low.size() - 2, 2, ".w") == 0) && low[low.size() - 3] == ')')
    {
        o.mode = low.back() == 'l' ? Mode::ABSL : Mode::ABSW;
        // The outermost parentheses
        int depth = 0;
        std::size_t open = std::string::npos;
        for (std::size_t k = s.size() - 3 + 1; k-- > 0;)
        {
            if (s[k] == ')') ++depth;
            if (s[k] == '(' && --depth == 0)
            {
                open = k;
                break;
            }
        }
        if (open != 0)
        {
            throw std::runtime_error("can't read \"" + s + "\"");
        }
        o.value = value(s.substr(1, s.size() - 4));
        if (o.hole.empty() && o.mode == Mode::ABSW)
        {
            o.value &= 0xFFFFFF;
        }
        return o;
    }
    // disp(an) / disp(an,xn.s) / disp(pc) / disp(pc,xn.s) / (an)
    if (!s.empty() && s.back() == ')')
    {
        int depth = 0;
        std::size_t open = std::string::npos;
        for (std::size_t k = s.size(); k-- > 0;)
        {
            if (s[k] == ')') ++depth;
            if (s[k] == '(' && --depth == 0)
            {
                open = k;
                break;
            }
        }
        if (open == std::string::npos)
        {
            throw std::runtime_error("can't read \"" + s + "\"");
        }
        const std::string inner = Lower(Trim(s.substr(open + 1, s.size() - open - 2)));
        const std::string disp = Trim(s.substr(0, open));
        std::string base = inner;
        std::string index;
        const auto comma = inner.find(',');
        if (comma != std::string::npos)
        {
            base = Trim(inner.substr(0, comma));
            index = Trim(inner.substr(comma + 1));
        }
        bool a = false;
        const auto r = Register(base, a);
        if (base == "pc" || (r && a))
        {
            if (!index.empty())
            {
                const auto dot = index.find('.');
                bool xa = false;
                const auto x = Register(index.substr(0, dot), xa);
                if (!x)
                {
                    throw std::runtime_error("can't read \"" + s + "\"");
                }
                o.xreg = *x + (xa ? 8 : 0);
                o.xlong = dot != std::string::npos && index.substr(dot + 1) == "l";
            }
            if (base == "pc")
            {
                o.mode = index.empty() ? Mode::PCDISP : Mode::PCINDEX;
                if (holes && IsHole(disp, o.hole))
                {
                    return o;
                }
                o.name = disp;
                return o;
            }
            o.reg = *r;
            if (disp.empty() && index.empty())
            {
                o.mode = Mode::IND;
                return o;
            }
            o.mode = index.empty() ? Mode::DISP : Mode::INDEX;
            o.value = disp.empty() ? 0 : value(disp);
            if (o.mode == Mode::DISP && o.value == 0 && o.hole.empty())
            {
                o.mode = Mode::IND; // The assembler writes a zero displacement as (an)
            }
            return o;
        }
    }
    if (const auto list = RegisterList(s))
    {
        o.mode = Mode::REGLIST;
        o.value = *list;
        return o;
    }
    throw std::runtime_error("can't read the operand \"" + s + "\"");
}

bool IsBranch(const std::string& op)
{
    if (op == "bra" || op == "bsr" || op == "jsr" || op == "jmp")
    {
        return true;
    }
    if (op.size() >= 3 && op[0] == 'd' && op[1] == 'b')
    {
        return true;
    }
    static const char* const ccs[] = { "hi", "ls", "cc", "cs", "ne", "eq", "vc", "vs", "pl", "mi", "ge", "lt", "gt", "le", "hs", "lo" };
    if (op.size() == 3 && op[0] == 'b')
    {
        for (const char* c : ccs)
        {
            if (op.compare(1, 2, c) == 0)
            {
                return true;
            }
        }
    }
    return false;
}

} // namespace

std::optional<int64_t> Evaluate(const std::string& text, const Symbols& symbols)
{
    Expr e(text, symbols);
    return e.Run();
}

Insn Parse(const std::string& mnemonic_text, const std::vector<std::string>& operands, const Symbols& symbols, bool holes)
{
    Insn i;
    const std::string mnemonic = Trim(mnemonic_text);
    // The macros (macros.inc)
    if (mnemonic == "SetFlag" || mnemonic == "ClearFlag" || mnemonic == "TestFlag")
    {
        if (operands.size() != 1)
        {
            throw std::runtime_error(mnemonic + " takes one flag");
        }
        i.op = mnemonic == "SetFlag" ? "setflag" : mnemonic == "ClearFlag" ? "clrflag" : "tstflag";
        i.macro = mnemonic;
        Operand flag;
        flag.mode = Mode::IMM;
        std::string h;
        if (holes && IsHole(operands[0], h))
        {
            flag.hole = h;
        }
        else
        {
            const auto v = Evaluate(operands[0], symbols);
            if (!v)
            {
                throw std::runtime_error("can't read the flag \"" + operands[0] + "\"");
            }
            flag.value = *v;
        }
        flag.place.operand = 0;
        i.ops.push_back(flag);
        return i;
    }
    if (mnemonic == "SetHeightmap")
    {
        if (operands.size() != 2)
        {
            throw std::runtime_error("SetHeightmap takes two numbers");
        }
        i.op = "move";
        i.size = 'w';
        i.macro = mnemonic;
        Operand imm;
        imm.mode = Mode::IMM;
        const auto x = Evaluate(operands[0], symbols);
        const auto y = Evaluate(operands[1], symbols);
        const auto map = symbols ? symbols("g_HeightMap") : std::nullopt;
        const auto offset = symbols ? symbols("Player_HeightmapOffset") : std::nullopt;
        if (!x || !y || !map || !offset)
        {
            throw std::runtime_error("can't read SetHeightmap's values");
        }
        imm.value = (*map + *y * 0x94 + *x * 2) & 0xFFFF;
        imm.place.operand = -2;
        Operand dst;
        dst.mode = Mode::ABSL;
        dst.value = *offset;
        i.ops = { imm, dst };
        return i;
    }
    const std::string low = Lower(mnemonic);
    const auto dot = low.find('.');
    i.op = low.substr(0, dot);
    if (dot != std::string::npos)
    {
        const std::string size = low.substr(dot + 1);
        if (size.size() != 1 || std::string("bwls").find(size[0]) == std::string::npos)
        {
            throw std::runtime_error("unknown size ." + size);
        }
        i.size = size[0];
    }
    if (i.op == "dbra")
    {
        i.op = "dbf";
    }
    if (i.op == "bhs") i.op = "bcc";
    if (i.op == "blo") i.op = "bcs";
    if (i.op == "moveq")
    {
        i.size = 'l';
    }
    if (i.op == "lea")
    {
        i.size = 0;
    }
    if (i.op == "dc")
    {
        i.data = true;
        for (std::size_t k = 0; k < operands.size(); ++k)
        {
            Operand o;
            o.mode = Mode::IMM;
            std::string h;
            if (holes && IsHole(operands[k], h))
            {
                o.hole = h;
            }
            else
            {
                const auto v = Evaluate(operands[k], symbols);
                if (!v)
                {
                    throw std::runtime_error("can't read the value \"" + operands[k] + "\"");
                }
                o.value = *v;
            }
            o.place.operand = static_cast<int>(k);
            i.words.push_back(o);
        }
        return i;
    }
    const bool branch = IsBranch(i.op);
    for (std::size_t k = 0; k < operands.size(); ++k)
    {
        // dbf's first operand is a register, the second the target; jsr/jmp's (x).l or x(pc,...) a target too
        const bool is_target = branch && !(i.op[0] == 'd' && k == 0);
        Operand o;
        if (is_target && (i.op == "jsr" || i.op == "jmp"))
        {
            const std::string t = Trim(operands[k]);
            const std::string lt = Lower(t);
            if (lt.size() > 4 && (lt.compare(lt.size() - 2, 2, ".l") == 0 || lt.compare(lt.size() - 2, 2, ".w") == 0) && lt.front() == '(')
            {
                o.mode = Mode::TARGET;
                const std::string inner = Trim(t.substr(1, t.size() - 4));
                std::string h;
                if (holes && IsHole(inner, h))
                {
                    o.hole = h;
                }
                else
                {
                    o.name = inner;
                }
            }
            else if (lt.find("(pc") != std::string::npos)
            {
                o = ParseOperand(t, symbols, holes, false);
            }
            else
            {
                o = ParseOperand(t, symbols, holes, true);
            }
        }
        else
        {
            o = ParseOperand(operands[k], symbols, holes, is_target);
        }
        o.place.operand = static_cast<int>(k);
        i.ops.push_back(o);
    }
    // movem's register list: a single register is a list of one
    if (i.op == "movem")
    {
        for (auto& o : i.ops)
        {
            if (o.mode == Mode::DN || o.mode == Mode::AN)
            {
                o.value = int64_t(1) << (o.reg + (o.mode == Mode::AN ? 8 : 0));
                o.mode = Mode::REGLIST;
                o.reg = 0;
            }
        }
    }
    // Immediates as the code holds them: moveq's a signed byte, the others the size's bits
    for (auto& o : i.ops)
    {
        if (o.mode != Mode::IMM || !o.hole.empty())
        {
            continue;
        }
        if (i.op == "moveq")
        {
            o.value = static_cast<int8_t>(o.value & 0xFF);
        }
        else if (i.op != "addq" && i.op != "subq" && i.op != "trap" && i.op.compare(0, 2, "ls") != 0 && i.op.compare(0, 2, "as") != 0 &&
                 i.op.compare(0, 2, "ro") != 0 && i.op[0] != 'b')
        {
            if (i.size == 'b') o.value &= 0xFF;
            if (i.size == 'w') o.value &= 0xFFFF;
            if (i.size == 'l') o.value &= 0xFFFFFFFF;
        }
    }
    // The flag bit operations on g_Flags: the macros' form
    if ((i.op == "bset" || i.op == "bclr" || i.op == "btst") && i.ops.size() == 2 && i.ops[0].mode == Mode::IMM &&
        i.ops[1].mode == Mode::ABSL && i.ops[0].hole.empty() && i.ops[1].hole.empty())
    {
        const int64_t address = i.ops[1].value;
        const int64_t bit = i.ops[0].value;
        if (address >= FLAGS_RAM && address < FLAGS_RAM + FLAG_BYTES && bit >= 0 && bit <= 7)
        {
            Operand flag;
            flag.mode = Mode::IMM;
            flag.value = (address - FLAGS_RAM) * 8 + bit;
            flag.place.operand = -3; // two operands: the bit and the address
            i.op = i.op == "bset" ? "setflag" : i.op == "bclr" ? "clrflag" : "tstflag";
            i.size = 0;
            i.ops = { flag };
        }
    }
    if (i.op == "bset" || i.op == "bclr" || i.op == "btst" || i.op == "bchg")
    {
        i.size = 0;
    }
    return i;
}

} // namespace M68k
} // namespace Cutscenes
} // namespace Landstalker
