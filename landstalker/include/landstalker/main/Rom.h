#ifndef _ROM_H_
#define _ROM_H_

#include <string>
#include <cstdint>
#include <fstream>
#include <sstream>
#include <exception>
#include <stdexcept>
#include <vector>

#include <landstalker/misc/Utils.h>
#include <landstalker/main/RomOffsets.h>

namespace Landstalker {

class Rom
{
public:

	explicit Rom(const std::string filename);
	explicit Rom(const std::vector<uint8_t>& arr);
	Rom(const Rom& rhs);
	Rom();

	Rom& operator=(const Rom& rhs);
	void load_from_file(std::string filename);
	void writeFile(const std::string& filename);

	template< class T >
	T read(uint32_t offset) const;
	template< class T >
	T read(const std::string& name) const;
	template< class T >
	T inc_read(uint32_t& offset) const;
	template<class T>
	std::vector<T> read_array(uint32_t offset, uint32_t count) const;
	template<class T>
	std::vector<T> read_array(const std::string& name) const;
	std::string read_string(const std::string& name) const;
	std::string read_string(uint32_t offset) const;

	template< class T >
	void write(const T& data, uint32_t offset);
	template< class T >
	void write(const T& data, const std::string& name);
	template< class T >
	void inc_write(const T& data, uint32_t& offset);
	template<class Iter>
	void write_array(Iter begin, Iter end, uint32_t offset);
	template<class Iter>
	void write_array(Iter begin, Iter end, const std::string& name);
	template<template <typename T, typename... Rest> typename C, typename T, typename... Rest>
	void write_array(const C<T, Rest...>& container, uint32_t offset);
	template<template <typename T, typename... Rest> typename C, typename T, typename... Rest>
	void write_array(const C<T, Rest...>& container, const std::string& name);
	template<typename T, std::size_t N>
	void write_array(const T(&arr)[N], uint32_t offset);
	template<typename T, std::size_t N>
	void write_array(const T(&arr)[N], const std::string& name);
	template<template <typename, std::size_t> typename C, typename T, std::size_t N>
	void write_array(const C<T, N>& arr, uint32_t offset);
	template<template <typename, std::size_t> typename C, typename T, std::size_t N>
	void write_array(const C<T, N>& arr, const std::string& name);
	void write_string(const std::string& str, const std::string& name);
	void write_string(const std::string& str, uint32_t offset);


	template< class T >
	T deref(uint32_t address, uint32_t offset = 0) const
	{
		return read<T>(read<uint32_t>(address) + offset * sizeof(T));
	}

	const std::string& get_filename() const { return m_filename; }
	uint32_t get_address(const std::string& name) const;
	RomOffsets::Section get_section(const std::string& name) const;
	const uint8_t* data(uint32_t address = 0) const;
	std::size_t size(uint32_t address = 0) const;
	void resize(std::size_t amt);
	std::string get_description() const;
	RomOffsets::Region get_region() const;
	const std::vector<uint8_t>& get_vec() const;

	static bool section_exists(const std::string& name);
	static bool address_exists(const std::string& name);

	uint16_t read_checksum() const;
	uint16_t calc_checksum() const;

private:
	void ValidateRomChecksum();
	void FixRomChecksum();

	std::string m_filename;
	std::string m_build_date;
	bool m_initialised;
	std::vector<uint8_t> m_rom;

	// Throws std::out_of_range if [offset, offset + length) isn't all in the ROM, e.g. when
	// following a pointer from a corrupt or edited ROM
	void check_read(uint64_t offset, uint64_t length) const
	{
		if (m_initialised == false)
		{
			throw std::runtime_error("Attempt to read from uninitialised ROM.");
		}
		if (offset > m_rom.size() || length > m_rom.size() - offset)
		{
			std::ostringstream ss;
			ss << "Attempt to read " << length << " bytes at 0x" << std::hex << offset << ", beyond the end of the ROM (0x"
			   << m_rom.size() << " bytes).";
			throw std::out_of_range(ss.str());
		}
	}
	RomOffsets::Region m_region;
};

template< class T >
inline T Rom::read(uint32_t offset) const
{
	T retval = 0;
	if (m_initialised == false)
	{
		throw std::runtime_error("Attempt to read from uninitialised ROM.");
	}
	check_read(offset, sizeof(T));
	for (uint32_t i = 0; i < sizeof(T); ++i)
	{
		retval <<= (8 % (8 * sizeof(T)));
		retval |= m_rom[static_cast<std::size_t>(offset) + i];
	}

	return retval;
}

template<>
inline bool Rom::read<bool>(uint32_t offset) const
{
	if (m_initialised == false)
	{
		throw std::runtime_error("Attempt to read from uninitialised ROM.");
	}
	check_read(offset, 1);
	return (m_rom[offset] > 0);
}

template<class T>
inline T Rom::read(const std::string& name) const
{
	auto addrs = RomOffsets::GetAddress(name, m_region);
	if (!addrs)
	{
		throw std::runtime_error("Named address " + name + " does not exist for " + RomOffsets::GetRegionName(m_region).value_or("Unknown") + " ROM!");
	}
	return read<T>(*addrs);
}

template< class T >
inline T Rom::inc_read(uint32_t& offset) const
{
	auto ret = read<T>(offset);
	offset += sizeof(T);
	return ret;
}

template<class T>
inline std::vector<T> Rom::read_array(uint32_t offset, uint32_t count) const
{
	// Checked up front, so a corrupt count fails before reserving memory for it
	check_read(offset, static_cast<uint64_t>(count) * sizeof(T));
	std::vector<T> ret;
	ret.reserve(count);
	for (uint32_t i = 0; i < count; ++i)
	{
		ret.push_back(read<T>(offset + i * sizeof(T)));
	}
	return ret;
}

template<>
inline std::vector<bool> Rom::read_array(uint32_t offset, uint32_t count) const
{
	check_read(offset, count);
	std::vector<bool> ret;
	ret.reserve(count);
	for (uint32_t i = 0; i < count; ++i)
	{
		ret.push_back(read<bool>(offset + i));
	}
	return ret;
}

template<class T>
inline std::vector<T> Rom::read_array(const std::string& name) const
{
	auto secs = RomOffsets::GetSection(name);
	if (!secs)
	{
		throw std::runtime_error("Named section " + name + " does not exist for " + RomOffsets::GetRegionName(m_region).value_or("Unknown") + " ROM!");
	}
	return read_array<T>(secs->begin, secs->size() / sizeof(T));
}

template<>
inline std::vector<bool> Rom::read_array<bool>(const std::string& name) const
{
	auto secs = RomOffsets::GetSection(name);
	if (!secs)
	{
		throw std::runtime_error("Named section " + name + " does not exist for " + RomOffsets::GetRegionName(m_region).value_or("Unknown") + " ROM!");
	}
	return read_array<bool>(secs->begin, secs->size());
}

template<class T>
inline void Rom::write(const T& data, uint32_t offset)
{
	if (m_initialised == false)
	{
		throw std::runtime_error("Attempt to write to uninitialised ROM.");
	}
	for (uint32_t i = 0; i < sizeof(T); ++i)
	{
		m_rom[offset++] = (data >> ((sizeof(T) - i - 1) * 8)) & 0xFF;
	}
}

template<class T>
inline void Rom::write(const T& data, const std::string& name)
{
	if (m_initialised == false)
	{
		throw std::runtime_error("Attempt to write to uninitialised ROM.");
	}
	uint32_t offset = get_address(name);
	write<T>(data, offset);
}

template<class T>
inline void Rom::inc_write(const T& data, uint32_t& offset)
{
	if (m_initialised == false)
	{
		throw std::runtime_error("Attempt to write to uninitialised ROM.");
	}
	write<T>(data, offset);
	offset += sizeof(T);
}

template<class Iter>
inline void Rom::write_array(Iter begin, Iter end, uint32_t offset)
{
	if (m_initialised == false)
	{
		throw std::runtime_error("Attempt to write to uninitialised ROM.");
	}
	while (begin != end)
	{
		inc_write(*begin++, offset);
	}
}

template<class Iter>
inline void Rom::write_array(Iter begin, Iter end, const std::string& name)
{
	uint32_t offset = get_address(name);
	write_array(begin, end, offset);
}

template<template <typename T, typename... Rest> typename C, typename T, typename... Rest>
inline void Rom::write_array(const C<T, Rest...>& container, uint32_t offset)
{
	write_array(container.begin(), container.end(), offset);
}

template<template <typename T, typename... Rest> typename C, typename T, typename... Rest>
inline void Rom::write_array(const C<T, Rest...>& container, const std::string& name)
{
	uint32_t offset = get_address(name);
	write_array(container, offset);
}

template<typename T, std::size_t N>
inline void Rom::write_array(const T(&arr)[N], uint32_t offset)
{
	const T* begin = arr;
	const T* end = arr + N;
	write_array(begin, end, offset);
}

template<typename T, std::size_t N>
inline void Rom::write_array(const T(&arr)[N], const std::string& name)
{
	uint32_t offset = get_address(name);
	write_array(arr, offset);
}

template<template <typename, std::size_t> typename C, typename T, std::size_t N>
inline void Rom::write_array(const C<T, N>& arr, const std::string& name)
{
	write_array(arr.begin(), arr.end(), get_address(name));
}

template<template <typename, std::size_t> typename C, typename T, std::size_t N>
inline void Rom::write_array(const C<T, N>& arr, uint32_t offset)
{
	write_array(arr.begin(), arr.end(), offset);
}

} // namespace Landstalker

#endif // _ROM_H_
