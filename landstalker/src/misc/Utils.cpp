#include <landstalker/misc/Utils.h>

#ifdef _WIN32
#include <Windows.h>
#else
#include <iostream>
#endif

#include <fstream>
#include <iterator>
#include <algorithm>
#include <stdexcept>
#include <type_traits>

namespace Landstalker {

#ifndef NDEBUG
void Debug(const std::string& message)
{
#if defined _WIN32
	OutputDebugStringA(message.c_str());
	OutputDebugStringA("\n");
#else
	std::cout << message << std::endl;
#endif
}
#else
void Debug(const std::string&)
{
}
#endif

std::vector<uint8_t> ReadBytes(const std::string& filename)
{
	std::vector<uint8_t> ret;

	std::ifstream file(filename, std::ios::binary);
	if (!file.good())
	{
		throw std::runtime_error("Unable to open file for reading");
	}

	// stop eating new lines in binary mode!!!
	file.unsetf(std::ios::skipws);

	std::streampos fileSize;
	file.seekg(0, std::ios::end);
	fileSize = file.tellg();
	file.seekg(0, std::ios::beg);

	// reserve capacity
	ret.reserve(static_cast<unsigned int>(fileSize));

	// read the data:
	ret.insert(ret.begin(),
		std::istream_iterator<uint8_t>(file),
		std::istream_iterator<uint8_t>());

	return ret;
}

std::vector<uint8_t> ReadBytes(const std::filesystem::path& filename)
{
	return ReadBytes(filename.string());
}

void WriteBytes(const std::vector<uint8_t>& data, const std::string& filename)
{
	std::ofstream file(filename, std::ios::out | std::ios::binary);
	if (!file.good())
	{
		throw std::runtime_error("Unable to open file for writing");
	}
	file.write(reinterpret_cast<const char*>(&data[0]), data.size());
}

void WriteBytes(const std::vector<uint8_t>& data, const std::filesystem::path& filename)
{
	WriteBytes(data, filename.string());
}

bool IsHex(const std::string& str)
{
	return str.compare(0, 2, "0x") == 0
		&& str.size() > 2
		&& str.find_first_not_of("0123456789abcdefABCDEF", 2) == std::string::npos;
}

std::string Trim(const std::string& str)
{
	const auto whitespace = " \t\r";
	const auto start = str.find_first_not_of(whitespace);
	if (start == std::string::npos)
		return ""; // no content

	const auto end = str.find_last_not_of(whitespace);
	const auto len = end - start + 1;

	return str.substr(start, len);
}

std::string RemoveQuotes(const std::string& str)
{
	std::string s(Trim(str));
	s.erase(std::remove(s.begin(), s.end(), '\"'), s.end());
	return s;
}

std::string ReformatPath(const std::string& str)
{
	auto s = RemoveQuotes(str);
	// Convert Backslashes to forward slashes
	std::replace(s.begin(), s.end(), '\\', '/');
	return s;
}

bool StrToHex(const std::string& s, uint32_t& val)
{
	bool valid = false;
	val = 0;
	for (char c : s)
	{
		if (c >= '0' && c <= '9')
		{
			val <<= 4;
			val |= (c - '0');
			valid = true;
		}
		else if (c >= 'a' && c <= 'f')
		{
			val <<= 4;
			val |= (c - 'a' + 10);
			valid = true;
		}
		else if (c >= 'A' && c <= 'F')
		{
			val <<= 4;
			val |= (c - 'A' + 10);
			valid = true;
		}
	}
	return valid;
}

bool CreateDirectoryTree(const std::filesystem::path& path)
{
	if (!std::filesystem::is_directory(path.parent_path()) &&
		!std::filesystem::create_directories(path.parent_path()))
	{
		throw std::runtime_error(std::string("Unable to create directory \"") + path.parent_path().string() + "\"");
	}
	return true;
}

bool StrToInt(const std::string& s, uint32_t& val)
{
	try
	{
		auto pos1 = s.find_first_of('x');
		auto pos2 = s.find_first_of('X');
		if (pos1 != std::string::npos || pos2 != std::string::npos)
		{
			val = std::stoi(s, nullptr, 16);
		}
		else
		{
			val = std::stoi(s);
		}
		return true;
	}
	catch (...)
	{
	}
	return false;
}

// UTF-8 to wide strings and back, in place of std::wstring_convert and std::codecvt_utf8
// (deprecated since C++17): well-formed UTF-8 only (no overlong forms, surrogates or code points
// past U+10FFFF), std::range_error otherwise, as wstring_convert threw. A 32-bit wchar_t holds code
// points; a 16-bit one (Windows) UTF-16.
std::wstring utf8_to_wstr(const std::string& utf8)
{
	// The smallest code point each length may encode
	static constexpr char32_t MIN_CODE_POINT[] = { 0, 0, 0x80, 0x800, 0x10000 };
	std::wstring result;
	result.reserve(utf8.size());
	for (std::size_t i = 0; i < utf8.size();)
	{
		const unsigned char lead = static_cast<unsigned char>(utf8[i]);
		std::size_t length;
		char32_t code_point;
		if (lead < 0x80)
		{
			length = 1;
			code_point = lead;
		}
		else if (lead >= 0xC2 && lead < 0xE0)
		{
			length = 2;
			code_point = lead & 0x1F;
		}
		else if (lead >= 0xE0 && lead < 0xF0)
		{
			length = 3;
			code_point = lead & 0x0F;
		}
		else if (lead >= 0xF0 && lead < 0xF5)
		{
			length = 4;
			code_point = lead & 0x07;
		}
		else
		{
			throw std::range_error("utf8_to_wstr: invalid UTF-8");
		}
		if (utf8.size() - i < length)
		{
			throw std::range_error("utf8_to_wstr: truncated UTF-8");
		}
		for (std::size_t k = 1; k < length; ++k)
		{
			const unsigned char next = static_cast<unsigned char>(utf8[i + k]);
			if ((next & 0xC0) != 0x80)
			{
				throw std::range_error("utf8_to_wstr: invalid UTF-8");
			}
			code_point = (code_point << 6) | (next & 0x3F);
		}
		if (code_point < MIN_CODE_POINT[length] || code_point > 0x10FFFF || (code_point >= 0xD800 && code_point < 0xE000))
		{
			throw std::range_error("utf8_to_wstr: invalid UTF-8");
		}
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
		i += length;
	}
	return result;
}

std::string wstr_to_utf8(const std::wstring& unicode)
{
	std::string result;
	result.reserve(unicode.size());
	for (std::size_t i = 0; i < unicode.size(); ++i)
	{
		char32_t code_point = static_cast<char32_t>(static_cast<std::make_unsigned_t<wchar_t>>(unicode[i]));
		if (sizeof(wchar_t) < 4 && code_point >= 0xD800 && code_point < 0xDC00 && i + 1 < unicode.size())
		{
			const char32_t low = static_cast<char32_t>(static_cast<std::make_unsigned_t<wchar_t>>(unicode[i + 1]));
			if (low >= 0xDC00 && low < 0xE000)
			{
				code_point = 0x10000 + ((code_point - 0xD800) << 10) + (low - 0xDC00);
				++i;
			}
		}
		if (code_point > 0x10FFFF || (code_point >= 0xD800 && code_point < 0xE000))
		{
			throw std::range_error("wstr_to_utf8: not a Unicode string");
		}
		if (code_point < 0x80)
		{
			result += static_cast<char>(code_point);
		}
		else if (code_point < 0x800)
		{
			result += static_cast<char>(0xC0 | (code_point >> 6));
			result += static_cast<char>(0x80 | (code_point & 0x3F));
		}
		else if (code_point < 0x10000)
		{
			result += static_cast<char>(0xE0 | (code_point >> 12));
			result += static_cast<char>(0x80 | ((code_point >> 6) & 0x3F));
			result += static_cast<char>(0x80 | (code_point & 0x3F));
		}
		else
		{
			result += static_cast<char>(0xF0 | (code_point >> 18));
			result += static_cast<char>(0x80 | ((code_point >> 12) & 0x3F));
			result += static_cast<char>(0x80 | ((code_point >> 6) & 0x3F));
			result += static_cast<char>(0x80 | (code_point & 0x3F));
		}
	}
	return result;
}

std::string str_to_lower(const std::string& str)
{
	std::string result(str);
	std::transform(str.begin(), str.end(), result.begin(),
		[](unsigned char c) { return static_cast<unsigned char>(std::tolower(c)); });

	return result;
}

} // namespace Landstalker
