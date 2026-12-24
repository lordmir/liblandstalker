#include <gtest/gtest.h>
#include <landstalker/misc/Utils.h>

#include <stdexcept>
#include <string>

using namespace Landstalker;

// utf8_to_wstr and wstr_to_utf8 (misc/Utils): what std::wstring_convert with std::codecvt_utf8 did,
// without the deprecated API. Well-formed UTF-8 converts both ways; anything else is a
// std::range_error, as wstring_convert threw.

namespace {

// The code point as a wide string: one wchar_t if it holds 32 bits, UTF-16 otherwise
std::wstring Wide(char32_t code_point)
{
    std::wstring result;
    if (sizeof(wchar_t) < 4 && code_point >= 0x10000)
    {
        code_point -= 0x10000;
        result += static_cast<wchar_t>(0xD800 + (code_point >> 10));
        result += static_cast<wchar_t>(0xDC00 + (code_point & 0x3FF));
    }
    else
    {
        result += static_cast<wchar_t>(code_point);
    }
    return result;
}

} // namespace

TEST(Utf8Test, EachLengthConverts)
{
    EXPECT_EQ(L"A", utf8_to_wstr("A"));
    EXPECT_EQ(Wide(0xE9), utf8_to_wstr("\xC3\xA9"));
    EXPECT_EQ(Wide(0x20AC), utf8_to_wstr("\xE2\x82\xAC"));
    EXPECT_EQ(Wide(0x1F600), utf8_to_wstr("\xF0\x9F\x98\x80"));
    EXPECT_EQ("A", wstr_to_utf8(L"A"));
    EXPECT_EQ("\xC3\xA9", wstr_to_utf8(Wide(0xE9)));
    EXPECT_EQ("\xE2\x82\xAC", wstr_to_utf8(Wide(0x20AC)));
    EXPECT_EQ("\xF0\x9F\x98\x80", wstr_to_utf8(Wide(0x1F600)));
    EXPECT_EQ(std::wstring(), utf8_to_wstr(""));
    EXPECT_EQ(std::string(), wstr_to_utf8(L""));
    // NUL is a character like any other
    EXPECT_EQ(std::wstring(1, L'\0'), utf8_to_wstr(std::string(1, '\0')));
}

TEST(Utf8Test, EveryCodePointRoundTrips)
{
    for (char32_t code_point = 0; code_point <= 0x10FFFF; ++code_point)
    {
        if (code_point >= 0xD800 && code_point < 0xE000)
        {
            continue;
        }
        const std::wstring wide = Wide(code_point);
        const std::string utf8 = wstr_to_utf8(wide);
        ASSERT_EQ(code_point < 0x80 ? 1u : code_point < 0x800 ? 2u : code_point < 0x10000 ? 3u : 4u, utf8.size())
            << std::hex << static_cast<uint32_t>(code_point);
        ASSERT_EQ(wide, utf8_to_wstr(utf8)) << std::hex << static_cast<uint32_t>(code_point);
    }
}

TEST(Utf8Test, IllFormedUtf8IsRefused)
{
    for (const std::string& bad : {
             std::string("\x80"),                // continuation byte with no lead
             std::string("\xC0\x80"),            // overlong NUL
             std::string("\xC1\xBF"),            // overlong
             std::string("\xE0\x80\x80"),        // overlong
             std::string("\xF0\x80\x80\x80"),    // overlong
             std::string("\xED\xA0\x80"),        // surrogate U+D800
             std::string("\xED\xBF\xBF"),        // surrogate U+DFFF
             std::string("\xF4\x90\x80\x80"),    // U+110000
             std::string("\xF5\x80\x80\x80"),    // lead past U+10FFFF
             std::string("\xFF"),
             std::string("\xC3"),                // truncated
             std::string("\xE2\x82"),            // truncated
             std::string("A\xF0\x9F\x98"),       // truncated after a good character
             std::string("\xC3\x28"),            // lead followed by ASCII
         })
    {
        EXPECT_THROW(utf8_to_wstr(bad), std::range_error) << ::testing::PrintToString(bad);
    }
}

TEST(Utf8Test, NonUnicodeWideStringsAreRefused)
{
    EXPECT_THROW(wstr_to_utf8(std::wstring(1, static_cast<wchar_t>(0xD800))), std::range_error);
    EXPECT_THROW(wstr_to_utf8(std::wstring(1, static_cast<wchar_t>(0xDFFF))), std::range_error);
    // A high surrogate the string ends on, or followed by no low one
    EXPECT_THROW(wstr_to_utf8(std::wstring{ L'A', static_cast<wchar_t>(0xDBFF) }), std::range_error);
    EXPECT_THROW(wstr_to_utf8(std::wstring{ static_cast<wchar_t>(0xD800), L'A' }), std::range_error);
    if constexpr (sizeof(wchar_t) >= 4)
    {
        EXPECT_THROW(wstr_to_utf8(std::wstring(1, static_cast<wchar_t>(0x110000))), std::range_error);
        EXPECT_THROW(wstr_to_utf8(std::wstring(1, static_cast<wchar_t>(-1))), std::range_error);
    }
}
