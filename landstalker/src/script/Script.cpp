#include <landstalker/script/Script.h>
#include <landstalker/misc/Utils.h>
#include <landstalker/script/ScriptSegment.h>
#include <landstalker/main/GameData.h>
#include <yaml-cpp/yaml.h>
#include <optional>

namespace Landstalker {

Script::Script()
{
}

Script::Script(const std::vector<uint8_t>& bytes)
{
	if (bytes.size() % 2) throw std::invalid_argument("A script must contain complete 16-bit words.");
	m_table.reserve(bytes.size() / 2);
	for (std::size_t i = 0; i < bytes.size(); i += 2)
	{
		uint16_t word = (bytes.at(i) << 8) | bytes.at(i + 1);
		m_table.push_back(std::move(ScriptTableEntry::FromBytes(word)));
	}
}

Script::Script(const Script& rhs)
{
	Copy(rhs);
}

bool Script::operator==(const Script& rhs) const
{
	if (this->m_table.size() != rhs.m_table.size())
	{
		return false;
	}
	for (std::size_t i = 0; i < this->m_table.size(); ++i)
	{
		if (this->m_table[i]->ToBytes() != rhs.m_table[i]->ToBytes())
		{
			return false;
		}
	}
	return true;
}

Script& Script::operator=(const Script& rhs)
{
	Copy(rhs);
	return *this;
}

bool Script::operator!=(const Script& rhs) const
{
	return !(*this == rhs);
}

std::vector<uint8_t> Script::ToBytes() const
{
	std::vector<uint8_t> bytes;
	bytes.reserve(m_table.size() << 1);
	for (const auto& e : m_table)
	{
		uint16_t word = e->ToBytes();
		bytes.push_back(word >> 8);
		bytes.push_back(word & 0xFF);
	}
	return bytes;
}

std::size_t Script::GetScriptLineCount() const
{
	return m_table.size();
}

const ScriptTableEntry& Script::GetScriptLine(std::size_t line) const
{
	return *m_table.at(line);
}

void Script::SetScriptLine(std::size_t line, std::unique_ptr<ScriptTableEntry> content)
{
	if (line < m_table.size())
	{
		m_table[line] = std::move(content);
	}
}

void Script::SetScriptLineClear(std::size_t line, bool clear)
{
	m_table[line]->clear_box = clear;
}

void Script::SetScriptLineEnd(std::size_t line, bool end)
{
	m_table[line]->end = end;
}

void Script::SetScriptLineData(std::size_t line, uint16_t data)
{
	m_table[line]->SetData(data);
}

bool Script::GetScriptLineClear(std::size_t line) const
{
	return m_table.at(line)->GetClear();
}

bool Script::GetScriptLineEnd(std::size_t line) const
{
	return m_table.at(line)->GetEnd();
}

uint16_t Script::GetScriptLineData(std::size_t line) const
{
	return m_table.at(line)->GetData();
}

void Script::AddScriptLineBefore(std::size_t line, std::unique_ptr<ScriptTableEntry> content)
{
	m_table.insert(m_table.cbegin() + line, std::move(content));
}

void Script::DeleteScriptLine(std::size_t line)
{
	m_table.erase(m_table.cbegin() + line);
}

void Script::SwapScriptLines(std::size_t line1, std::size_t line2)
{
	if (line1 < m_table.size() && line2 < m_table.size() && line1 != line2)
	{
		std::iter_swap(m_table.begin() + line1, m_table.begin() + line2);
	}
}

std::wstring Script::GetScriptString(std::size_t line, std::shared_ptr<GameData> gd) const
{
	return m_table.at(line)->ToString(gd);
}

std::wstring Script::GetScriptAtLine(std::size_t line, std::shared_ptr<GameData> gd) const
{
	std::wstring script;
	if (line >= m_table.size())
	{
		return StrWPrintf(L"Invalid Script ID: %d", line);
	}
	for (; line < m_table.size(); ++line)
	{
		if (!script.empty())
		{
			script += L"\n";
		}
		script += GetScriptString(line, gd);
		if (IsSegmentTerminator(GetScriptLine(line)))
		{
			break;
		}
	}
	return script;
}

std::wstring Script::GetScriptSummaryAtLine(std::size_t line, std::shared_ptr<GameData> gd) const
{
	std::wstring script;
	if (line >= m_table.size())
	{
		return StrWPrintf(L"Invalid Script ID: %d", line);
	}
	for (; line < m_table.size(); ++line)
	{
		if (!script.empty())
		{
			script += L", ";
		}
		script += GetScriptString(line, gd);
		if (script.size() > 120)
		{
			return script.substr(0, 117) + L"...";
		}
		if (IsSegmentTerminator(GetScriptLine(line)))
		{
			break;
		}
	}
	return script;
}

std::wstring Script::GetAllScriptStrings(std::shared_ptr<GameData> gd) const
{
	std::wstring lines;
	for (const auto& line : m_table)
	{
		lines += line->ToString(gd);
		lines += L"\n";
	}

	return lines;
}

static std::string ScriptRowComment(std::size_t index, const ScriptTableEntry& entry,
	const std::shared_ptr<GameData>& gd)
{
	std::string comment = StrPrintf("0x%04X", static_cast<unsigned int>(index));
	if (gd)
	{
		comment += " | " + wstr_to_utf8(entry.ToString(gd));
	}
	return comment;
}

static void EmitScriptEntry(YAML::Emitter& out, const ScriptTableEntry& entry,
	const std::shared_ptr<GameData>& gd, std::size_t index)
{
	out << YAML::BeginMap;
	entry.ToYaml(out, gd);
	out << YAML::Comment(ScriptRowComment(index, entry, gd));
	if (entry.GetClear())
	{
		out << YAML::Key << "Clear" << YAML::Value << true;
	}
	if (entry.GetEnd())
	{
		out << YAML::Key << "End" << YAML::Value << true;
	}
	out << YAML::EndMap;
}

std::wstring Script::ToYaml(std::shared_ptr<GameData> gd) const
{
	YAML::Emitter out;
	out << YAML::BeginSeq;
	for (std::size_t i = 0; i < m_table.size(); ++i)
	{
		EmitScriptEntry(out, *m_table[i], gd, i);
	}
	out << YAML::EndSeq;
	return utf8_to_wstr(std::string(out.c_str()) + "\n");
}

static std::unique_ptr<ScriptTableEntry> DecodeYamlEntry(std::shared_ptr<GameData> gd, const std::string& type, std::optional<YAML::const_iterator> it = std::nullopt)
{
	std::unique_ptr<ScriptTableEntry> entry = ScriptTableEntry::MakeEntry(type);
	if (entry)
	{
		if (it && (*it)->IsMap())
		{
			const auto& node = **it;
			auto operand = [&](unsigned max) {
				const auto value = node[type].as<unsigned>();
				if (value > max) throw std::runtime_error(type + " value must be between 0 and " + std::to_string(max));
				return value;
			};
			auto slot = [&]() {
				const auto value = node["Slot"].as<unsigned>();
				if (value < 1 || value > 4) throw std::runtime_error("Slot must be between 1 and 4.");
				return static_cast<uint8_t>(value - 1);
			};
			switch (entry->GetType())
			{
			case ScriptTableEntryType::STRING:
				{
					auto& string_entry = dynamic_cast<ScriptStringEntry&>(*entry);
					const auto start = gd ? gd->GetScriptData()->GetStringStart() : 0;
					const auto index = node[type].as<uint16_t>();
					if (index < start || index - start > 0x1FFF)
					{
						throw std::runtime_error("String index is outside the script's 13-bit range.");
					}
					string_entry.string = static_cast<uint16_t>(index - start);
				}
				break;
			case ScriptTableEntryType::ITEM_LOAD:
				{
					auto& item_entry = dynamic_cast<ScriptItemLoadEntry&>(*entry);
					item_entry.item = static_cast<uint8_t>(operand(0x3F));
					if (node["Slot"])
					{
						item_entry.slot = slot();
					}
				}
				break;
			case ScriptTableEntryType::NUMBER_LOAD:
				{
					auto& num_entry = dynamic_cast<ScriptNumLoadEntry&>(*entry);
					num_entry.num = static_cast<uint16_t>(operand(0x3FF));
				}
				break;
			case ScriptTableEntryType::GLOBAL_CHAR_LOAD:
				{
					auto& chr_entry = dynamic_cast<ScriptGlobalCharLoadEntry&>(*entry);
					chr_entry.chr = static_cast<uint8_t>(operand(23));
					if (node["Slot"])
					{
						chr_entry.slot = slot();
					}
				}
				break;
			case ScriptTableEntryType::SET_FLAG:
				{
					auto& flag_entry = dynamic_cast<ScriptSetFlagEntry&>(*entry);
					flag_entry.flag = static_cast<uint16_t>(operand(999));
				}
				break;
			case ScriptTableEntryType::SET_SPEAKER:
				{
					auto& chr_entry = dynamic_cast<ScriptSetSpeakerEntry&>(*entry);
					chr_entry.chr = static_cast<uint16_t>(operand(999));
				}
				break;
			case ScriptTableEntryType::SET_GLOBAL_SPEAKER:
				{
					auto& chr_entry = dynamic_cast<ScriptSetGlobalSpeakerEntry&>(*entry);
					chr_entry.chr = static_cast<uint8_t>(operand(23));
				}
				break;
			case ScriptTableEntryType::PLAY_CUTSCENE:
				{
					auto& cs_entry = dynamic_cast<ScriptInitiateCutsceneEntry&>(*entry);
					cs_entry.cutscene = static_cast<uint16_t>(operand(0x3FF));
				}
				break;
			case ScriptTableEntryType::PLAY_BGM:
				{
					auto& bgm_entry = dynamic_cast<ScriptPlayBgmEntry&>(*entry);
					const auto index = node[type].as<unsigned int>();
					if (index >= ScriptPlayBgmEntry::BGMS.size())
					{
						throw std::runtime_error("PlayBGM index must be between 0 and " +
							std::to_string(ScriptPlayBgmEntry::BGMS.size() - 1) + ".");
					}
					bgm_entry.bgm = static_cast<uint8_t>(index);
				}
				break;
			case ScriptTableEntryType::INVALID:
				{
					auto& unk_entry = dynamic_cast<ScriptInvalidEntry&>(*entry);
					unk_entry.bits = node[type.c_str()].as<uint16_t>();
				}
				break;
			case ScriptTableEntryType::GIVE_ITEM:
			case ScriptTableEntryType::GIVE_MONEY:
			default:
				break;
			}
			if (node["Clear"])
			{
				if (node["Clear"].IsScalar())
				{
					entry->clear_box = node["Clear"].as<bool>();
				}
				else
				{
					entry->clear_box = true;
				}
			}
			if (node["End"])
			{
				if (node["End"].IsScalar())
				{
					entry->end = node["End"].as<bool>();
				}
				else
				{
					entry->end = true;
				}
			}
		}
	}
	else
	{
		throw std::runtime_error(StrPrintf("%s: Unknown Command", type.c_str()));
	}
	return entry;
}

bool Script::FromYaml(std::shared_ptr<GameData> gd, const std::string& yaml)
{
	const auto documents = YAML::LoadAll(yaml);
	if (documents.size() != 1) throw std::runtime_error("Expected one script document.");
	const auto& node = documents.front();
	if (!node.IsSequence() || !node.size() || node.size() > 65536)
	{
		throw std::runtime_error("Expected a YAML sequence of 1 to 65536 script commands.");
	}

	std::vector<std::unique_ptr<ScriptTableEntry>> entries;
	entries.reserve(node.size());
	for (auto it = node.begin(); it != node.end(); ++it)
	{
		try
		{
			std::unique_ptr<ScriptTableEntry> entry;
			if (it->IsMap() && it->size() >= 1 && it->begin()->first.IsScalar())
			{
				std::string command;
				bool clear = false, end = false, slot = false;
				for (const auto& field : *it)
				{
					const auto key = field.first.as<std::string>();
					if (key == "Clear" && !clear) clear = true;
					else if (key == "End" && !end) end = true;
					else if (key == "Slot" && !slot) slot = true;
					else if (command.empty() && key != "Clear" && key != "End" && key != "Slot") command = key;
					else throw std::runtime_error("Unexpected or duplicate field: " + key);
				}
				if (slot && command != "LoadItem" && command != "LoadGlobalChar")
					throw std::runtime_error("This command has no slot.");
				entry = DecodeYamlEntry(gd, command, it);
			}
			else if (it->IsScalar())
			{
				entry = DecodeYamlEntry(gd, it->as<std::string>());
			}
			else
			{
				throw std::runtime_error("Expected a command name or mapping.");
			}
			entries.push_back(ScriptTableEntry::FromBytes(entry->ToBytes()));
		}
		catch (const std::exception& e)
		{
			// Match the zero-based row IDs in exported comments and the editor.
			const auto row = static_cast<unsigned int>(entries.size());
			throw std::runtime_error(StrPrintf("Malformed YAML: Element %u (0x%04X, line %d): %s",
				row, row, it->Mark().line + 1, e.what()));
		}
	}
	m_table.swap(entries);
	return true;
}

void Script::Copy(const Script& rhs)
{
	m_table.clear();
	m_table.reserve(rhs.m_table.size());
	for (const auto& e : rhs.m_table)
	{
		m_table.push_back(std::move(ScriptTableEntry::FromBytes(e->ToBytes())));
	}
}

} // namespace Landstalker
