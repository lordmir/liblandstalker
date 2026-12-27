#include <landstalker/palettes/Palette.h>

#include <algorithm>
#include <cassert>
#include <numeric>

#include <landstalker/misc/Utils.h>

namespace Landstalker {

const std::unordered_map<Palette::Type, std::vector<bool>> LOCKED_ENTRIES =
{
	{Palette::Type::NONE,        { true,  true,  true,  true,  true,  true,  true,  true,
								   true,  true,  true,  true,  true,  true,  true,  true}},
	{Palette::Type::FULL,        {false, false, false, false, false, false, false, false,
								  false, false, false, false, false, false, false, false}},
	{Palette::Type::LOW8,        {false, false, false, false, false, false, false, false,
								   true,  true,  true,  true,  true,  true,  true,  true}},
	{Palette::Type::ROOM,        { true,  true, false, false, false, false, false, false,
								  false, false, false, false, false, false, false,  true}},
	{Palette::Type::HUD,         { true,  true,  true,  true,  true,  true,  true,  true,
								   true,  true, false, false, false, false, false,  true}},
	{Palette::Type::SPRITE_LOW,  { true,  true, false, false, false, false, false, false,
								   true,  true,  true,  true,  true,  true,  true,  true}},
	{Palette::Type::SPRITE_HIGH, { true,  true,  true,  true,  true,  true,  true,  true,
								  false, false, false, false, false, false, false,  true}},
	{Palette::Type::SPRITE_FULL, { true,  true, false, false, false, false, false, false,
								  false, false, false, false, false, false, false,  true}},
	{Palette::Type::PROJECTILE,  { true,  true,  true,  true,  true,  true,  true,  true,
								  false, false,  true,  true,  true,  true,  true,  true}},
	// (CB12B) LoadPal3Low's colours: CRAM $64 on (line 3's colours 2-5, g_Pal3Base+4 on)
	{Palette::Type::PROJECTILE2, { true,  true, false, false, false, false,  true,  true,
								   true,  true,  true,  true,  true,  true,  true,  true}},
	{Palette::Type::SWORD,       { true,  true,  true,  true,  true,  true,  true,  true,
								   true,  true,  true,  true,  true, false, false,  true}},
	{Palette::Type::ARMOUR,      { true,  true,  true,  true,  true,  true,  true,  true,
								   true,  true,  true, false, false,  true,  true,  true}},
	{Palette::Type::LAVA,        { true,  true,  true,  true,  true,  true,  true,  true,
								  false, false,  true,  true,  true,  true,  true,  true}},
	{Palette::Type::WARP,        { true,  true,  true,  true,  true,  true,  true,  true,
								   true,  true,  true,  true,  true, false, false,  true}},
	{Palette::Type::SEGA_LOGO,   {false, false, false, false, false, false, false,  true,
								   true,  true,  true,  true,  true,  true,  true,  true}},
	{Palette::Type::CLIMAX_LOGO, {false, false, false, false,  true,  true,  true,  true,
								   true,  true,  true,  true,  true,  true,  true,  true}},
	{Palette::Type::TITLE_YELLOW,{ true, false, false, false, false, false,  true,  true,
								   true,  true,  true,  true,  true,  true,  true,  true}},
	{Palette::Type::TITLE_SINGLE_COLOUR,{ true, false,  true,  true,  true,  true,  true,  true,
										  true,  true,  true,  true,  true,  true,  true,  true}},
	{Palette::Type::TITLE_BLUE_FADE, {false, false, false, false, false, false, false, false,
								      false, false, false, false, false, false, false, false}},
	{Palette::Type::END_CREDITS, {false, false, false, false,  true,  true,  true,  true,
								   true,  true,  true,  true,  true,  true,  true,  true}}
};

std::unordered_map<Palette::Type, int> PALETTE_SIZES =
{
	{Palette::Type::NONE,                 0},
	{Palette::Type::FULL,                16},
	{Palette::Type::LOW8,                 8},
	{Palette::Type::ROOM,                13},
	{Palette::Type::HUD,                  5},
	{Palette::Type::SPRITE_LOW,           6},
	{Palette::Type::SPRITE_HIGH,          7},
	{Palette::Type::SPRITE_FULL,         13},
	{Palette::Type::PROJECTILE,           2},
	{Palette::Type::PROJECTILE2,          4},
	{Palette::Type::SWORD,                2},
	{Palette::Type::ARMOUR,               2},
	{Palette::Type::LAVA,                 2},
	{Palette::Type::WARP,                 2},
	{Palette::Type::SEGA_LOGO,            7},
	{Palette::Type::CLIMAX_LOGO,          4},
	{Palette::Type::TITLE_YELLOW,         5},
	{Palette::Type::TITLE_SINGLE_COLOUR,  1},
	{Palette::Type::TITLE_BLUE_FADE,     -1},
	{Palette::Type::END_CREDITS,          4}
};

Palette::Palette(const std::string& name, const Type& type)
	: m_type(type),
	  m_name(name)
{
	m_pal.resize(16);
	std::for_each(m_pal.begin(), m_pal.end(), [](auto& e) { e = std::make_shared<Colour>(); });
	m_owner.resize(m_pal.size(), "");
	m_locked = LOCKED_ENTRIES.at(type);
	for (std::size_t i = 0; i < m_pal.size(); ++i)
	{
		if (!m_locked[i])
		{
			m_owner[i] = m_name;
		}
	}
	Clear();
	LoadDebugPal();
}

Palette::Palette(const std::string& name, const std::vector<Colour>& colours, const Type& type)
	: m_type(type),
	  m_name(name)
{
	assert(colours.size() == static_cast<std::size_t>(GetSize()));
	if (IsVarWidth())
	{
		auto it = colours.cbegin();
		m_pal.resize(colours.size());
		std::for_each(m_pal.begin(), m_pal.end(), [&](auto& e) { e = std::make_shared<Colour>(*it++); });
		m_owner.resize(m_pal.size(), m_name);
		m_locked.resize(m_pal.size(), false);
	}
	else
	{
		m_pal.resize(16);
		std::for_each(m_pal.begin(), m_pal.end(), [](auto& e) { e = std::make_shared<Colour>(); });
		Clear();
		auto it = colours.begin();
		for (std::size_t i = 0; i < m_pal.size(); ++i)
		{
			if (!LOCKED_ENTRIES.at(m_type).at(i))
			{
				*m_pal[i] = *it++;
			}
		}
		m_pal[0]->SetTransparent(true);
		m_owner.resize(m_pal.size(), "");
		m_locked = LOCKED_ENTRIES.at(type);
		for (std::size_t i = 0; i < m_pal.size(); ++i)
		{
			if (!m_locked[i])
			{
				m_owner[i] = m_name;
			}
		}
	}
}

Palette::Palette(const std::string& name, const std::vector<uint8_t>& bytes, const Type& type)
	: m_type(type),
	  m_name(name)
{	// Input must contain the right number of colours
	int size = PALETTE_SIZES[m_type];
	auto it = bytes.begin();
	if (size == -1) // Variable width palette
	{
		// The leading word holds (colour count - 1): e.g. the title blue fade stores 27 colours
		// behind a 0x001A (26) header. Read the full count so the final colour isn't dropped on
		// load (which then dropped it again on save, leaving the palette a word short).
		size = ((*it << 8) | *(it + 1)) + 1;
		it += 2;
		assert(static_cast<int>(bytes.size()) == ((size + 1) * 2));
	}
	else
	{
		assert(static_cast<int>(bytes.size()) == (size * 2));
	}

	std::vector<Colour> colours;
	colours.reserve(size);
	for (; it != bytes.end(); it += 2)
	{
		colours.emplace_back(static_cast<uint16_t>((*it << 8) | *(it + 1)));
		if (static_cast<int>(colours.size()) == size)
		{
			break;
		}
	}
	if (IsVarWidth())
	{
		auto cit = colours.cbegin();
		m_pal.resize(colours.size());
		std::for_each(m_pal.begin(), m_pal.end(), [&](auto& e) { e = std::make_shared<Colour>(*cit++); });
		m_owner.resize(m_pal.size(), m_name);
		m_locked.resize(m_pal.size(), false);
	}
	else
	{
		m_pal.resize(16);
		std::for_each(m_pal.begin(), m_pal.end(), [](auto& e) { e = std::make_shared<Colour>(); });
		Clear();
		auto cit = colours.begin();
		for (std::size_t i = 0; i < m_pal.size(); ++i)
		{
			if (!LOCKED_ENTRIES.at(m_type).at(i))
			{
				*m_pal[i] = *cit++;
			}
		}
		m_pal[0]->SetTransparent(true);
		m_owner.resize(m_pal.size(), "");
		m_locked = LOCKED_ENTRIES.at(type);
		for (std::size_t i = 0; i < m_pal.size(); ++i)
		{
			if (!m_locked[i])
			{
				m_owner[i] = m_name;
			}
		}
	}
}

Palette::Palette(const Palette& pal)
	: m_type(pal.m_type),
	  m_name(pal.m_name),
	  m_owner(pal.m_owner),
	  m_locked(pal.m_locked)
{
	m_pal.resize(pal.m_pal.size());
	auto it = pal.m_pal.cbegin();
	std::for_each(m_pal.begin(), m_pal.end(), [&](auto& e) { e = std::make_shared<Colour>(*(*it++)); });
}

Palette::Palette(const std::vector<std::shared_ptr<Palette>>& pals)
	: m_type(Type::FULL)
{
	if (pals.size() > 0)
	{
		m_pal.resize(pals.front()->m_pal.size());
		assert(std::all_of(pals.cbegin(), pals.cend(), [&](const auto& p) { return p->m_pal.size() == m_pal.size(); }));
		std::for_each(m_pal.begin(), m_pal.end(), [](auto& e) { e = std::make_shared<Colour>(); });
		m_locked.resize(m_pal.size(), true);
		m_owner.resize(m_pal.size(), "");
		Clear();
		for (const auto& pal : pals)
		{
			for (std::size_t i = 0; i < m_pal.size(); ++i)
			{
				if (pal->m_locked[i] == false)
				{
					m_locked[i] = false;
					m_owner[i] = pal->m_name;
					m_pal[i] = pal->m_pal[i];
				}
			}
		}
		m_name = std::accumulate(std::next(pals.cbegin()), pals.cend(), pals.front()->m_name, [](std::string list, const auto& p) {
			return std::move(list) + ',' + p->m_name;
			});
	}
	else
	{
		m_pal.resize(16);
		std::for_each(m_pal.begin(), m_pal.end(), [](auto& e) { e = std::make_shared<Colour>(); });
		m_owner.resize(m_pal.size(), "Default");
		m_locked.resize(m_pal.size(), true);
		Clear();
	}
}

void Palette::Clear()
{
	if (m_pal.size() > 0)
	{
		m_pal[0]->FromGenesis(0x0000, true);
	}
	if (m_pal.size() > 1)
	{
		m_pal[1]->FromGenesis(0x0CCC);
	}
	for (size_t i = 2; i < m_pal.size(); ++i)
	{
		m_pal[i]->FromGenesis(0x0000);
	}
}

void Palette::LoadDebugPal()
{
	m_pal[0]->FromGenesis(0x0C0C, true);
	m_pal[1]->FromGenesis(0x0CCC);
	m_pal[2]->FromGenesis(0x000E);
	m_pal[3]->FromGenesis(0x00E0);
	m_pal[4]->FromGenesis(0x00EE);
	m_pal[5]->FromGenesis(0x0E00);
	m_pal[6]->FromGenesis(0x0EE0);
	m_pal[7]->FromGenesis(0x0EEE);
	m_pal[8]->FromGenesis(0x0888);
	m_pal[9]->FromGenesis(0x0008);
	m_pal[10]->FromGenesis(0x0080);
	m_pal[11]->FromGenesis(0x0088);
	m_pal[12]->FromGenesis(0x0800);
	m_pal[13]->FromGenesis(0x0808);
	m_pal[14]->FromGenesis(0x0880);
	m_pal[15]->FromGenesis(0x0000);
}

Palette& Palette::operator=(const Palette& rhs)
{
	m_type = rhs.m_type;
	m_name = rhs.m_name;
	m_owner = rhs.m_owner;
	m_locked = rhs.m_locked;
	m_pal.resize(rhs.m_pal.size());
	auto it = rhs.m_pal.cbegin();
	std::for_each(m_pal.begin(), m_pal.end(), [&](auto& e) { e = std::make_shared<Colour>(*(*it++)); });
	return *this;
}

bool Palette::operator==(const Palette& rhs) const
{
	bool retval = (this->m_type == rhs.m_type);
	retval = retval && (this->m_pal.size() == rhs.m_pal.size());
	if (retval)
	{
		for (std::size_t i = 0; i < m_pal.size(); ++i)
		{
			retval = retval && (*this->m_pal[i] == *rhs.m_pal[i]);
		}
	}
	return retval;
}

bool Palette::operator!=(const Palette& rhs) const
{
	return !(*this == rhs);
}

std::vector<uint8_t> Palette::GetBytes() const
{
	std::vector<uint8_t> retval;
	int size = GetSize();
	if (IsVarWidth())
	{
		// On disk the leading word is (colour count - 1) - see the byte constructor - so it must
		// mirror what was read, otherwise the palette is written back one word short.
		const int header = size - 1;
		retval.reserve(size * 2 + 2);
		retval.push_back((header & 0xFF00) >> 8);
		retval.push_back(header & 0xFF);
		for (std::size_t i = 0; i < m_pal.size(); ++i)
		{
			uint16_t c = m_pal[i]->GetGenesis();
			retval.push_back((c & 0xFF00) >> 8);
			retval.push_back(c & 0xFF);
		}
	}
	else
	{
		retval.reserve(size * 2);
		for (std::size_t i = 0; i < m_pal.size(); ++i)
		{
			if (!LOCKED_ENTRIES.at(m_type).at(i))
			{
				uint16_t c = m_pal[i]->GetGenesis();
				retval.push_back((c & 0xFF00) >> 8);
				retval.push_back(c & 0xFF);
			}
		}
	}
	return retval;
}

std::string Palette::ToGpl() const
{
	std::ostringstream gpl;
	gpl << "GIMP Palette" << std::endl;
	gpl << "Name: " << m_name << std::endl;
	int i = 0;
	for (const auto& colour : m_pal)
	{
		gpl << static_cast<int>(colour->GetR()) << " "
		    << static_cast<int>(colour->GetG()) << " "
			<< static_cast<int>(colour->GetB()) << " "
			<< "Color" << i++ << std::endl;
	}
	return gpl.str();
}

Palette Palette::FromGpl(const std::string &gpl_data, const Type& type)
{
	std::vector<Palette::Colour> colours;
	std::istringstream stream(gpl_data);
	std::string line;
	std::getline(stream, line); // Skip first line
	std::getline(stream, line); // Read name
	std::string name = line.substr(line.find(":") + 1);
	while (std::getline(stream, line))
	{
		if (line.empty() || line[0] == '#') continue; // Skip comments and empty lines
		std::istringstream line_stream(line);
		int r, g, b;
		if (line_stream >> r >> g >> b)
		{
			colours.emplace_back(static_cast<uint8_t>(r), static_cast<uint8_t>(g), static_cast<uint8_t>(b));
		}
	}
	return Palette(name, colours, type);
}

std::shared_ptr<Palette> Palette::Remap(const std::vector<uint8_t> &indicies) const
{
	auto remapped_palette = std::make_shared<Palette>(m_name + "_remapped", m_type);
	remapped_palette->Clear();
	remapped_palette->m_pal.resize(m_pal.size());
	remapped_palette->m_locked.resize(m_pal.size());
	remapped_palette->m_owner.resize(m_pal.size());
	for (std::size_t i = 0; i < m_pal.size(); ++i)
	{
		if (indicies[i] < m_pal.size())
		{
			remapped_palette->m_pal[i] = m_pal[indicies[i]];
			remapped_palette->m_locked[i] = m_locked[indicies[i]];
			remapped_palette->m_owner[i] = m_owner[indicies[i]];
		}
		else
		{
			remapped_palette->m_pal[i] = m_pal[i];
			remapped_palette->m_locked[i] = m_locked[i];
			remapped_palette->m_owner[i] = m_owner[i];
		}
	}
	return remapped_palette;
}

uint8_t Palette::getR(uint8_t index) const
{
    return m_pal[index]->GetR();
}

uint8_t Palette::getG(uint8_t index) const
{
    return m_pal[index]->GetG();
}

uint8_t Palette::getB(uint8_t index) const
{
    return m_pal[index]->GetB();
}

uint8_t Palette::getA(uint8_t index) const
{
    return m_pal[index]->GetA();
}

uint32_t Palette::getRGB(uint8_t index) const
{
	return m_pal[index]->GetRGB(false);
}

uint32_t Palette::getRGBA(uint8_t index) const
{
	return m_pal[index]->GetRGB(true);
}

uint32_t Palette::getBGRA(uint8_t index) const
{
	return m_pal[index]->GetBGR(true);
}

std::string Palette::getOwner(uint8_t index) const
{
	return m_owner[index];
}

uint16_t Palette::getGenesisColour(uint8_t index) const
{
	return m_pal[index]->GetGenesis();
}

Palette::Colour Palette::GetColour(uint8_t index) const
{
	return *m_pal[index];
}

uint8_t Palette::GetNthUnlockedIndex(uint8_t n) const
{
	assert(n < GetSize());
	for (uint8_t i = 0; i < static_cast<uint8_t>(m_pal.size()); ++i)
	{
		if (m_locked[i] == true)
		{
			continue;
		}
		if (n == 0)
		{
			return i;
		}
		n--;
	}
	return static_cast<uint8_t>(m_pal.size());
}

Palette::Colour Palette::GetNthUnlockedColour(uint8_t n) const
{
	return GetColour(GetNthUnlockedIndex(n));
}

void Palette::SetNthUnlockedGenesisColour(uint8_t n, uint16_t colour)
{
	uint8_t index = GetNthUnlockedIndex(n);
	setGenesisColour(index, colour);
}

void Palette::setGenesisColour(uint8_t index, uint16_t colour)
{
	*m_pal[index] = Palette::Colour(colour);
}

bool Palette::ColourInRange(uint8_t colour) const
{
	return (colour < m_pal.size());
}

bool Palette::ColourEditable(uint8_t colour) const
{
	if (colour < m_pal.size())
	{
		return !m_locked.at(colour);
	}
	return false;
}

const std::vector<bool>& Palette::GetLockedColours() const
{
	return m_locked;
}

int Palette::GetSize() const
{
	int size = PALETTE_SIZES[m_type];
	if (size == -1)
	{
		// Var-width palette
		size = static_cast<int>(m_pal.size());
	}
	return size;
}

int Palette::GetSizeBytes() const
{
	int size = PALETTE_SIZES[m_type];
	if (size == -1)
	{
		// Var-width palette: a leading count word followed by one word per colour.
		return static_cast<int>(m_pal.size() * 2 + 2);
	}
	return size * 2;
}

bool Palette::IsVarWidth() const
{
	return IsVarWidth(m_type);
}

bool Palette::SetSize(int n)
{
	if (!IsVarWidth() || n <= 0)
	{
		return false;
	}
	const std::size_t target = static_cast<std::size_t>(n);
	if (target == m_pal.size())
	{
		return false;
	}
	const std::size_t old = m_pal.size();
	m_pal.resize(target);
	// Fresh slots start black; grown/shrunk metadata stays parallel to the colour vector.
	for (std::size_t i = old; i < target; ++i)
	{
		m_pal[i] = std::make_shared<Colour>();
	}
	m_owner.resize(target, m_name);
	m_locked.resize(target, false);
	return true;
}

const std::vector<bool>& Palette::GetLockedColours(const Type& type)
{
	return LOCKED_ENTRIES.at(type);
}

int Palette::GetSize(const Type& type)
{
	int size = PALETTE_SIZES[type];
	if (size == -1)
	{
		size = 0;
	}
	return size;
}

int Palette::GetSizeBytes(const Type& type)
{
	return GetSize(type) * 2;
}

bool Palette::IsVarWidth(const Type& type)
{
	return PALETTE_SIZES[type] == -1;
}

} // namespace Landstalker
