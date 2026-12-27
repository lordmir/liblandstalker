#include <landstalker/main/ScriptData.h>
#include "CodeShape.h"
#include <landstalker/behaviours/ConditionCode.h>
#include <landstalker/rooms/RoomActionCode.h>

#include <landstalker/main/AsmUtils.h>
#include <landstalker/main/RomLabels.h>
#include <landstalker/misc/Literals.h>
#include <landstalker/misc/Labels.h>
#include <landstalker/misc/Utils.h>

#include <fstream>
#include <set>
#include <sstream>

namespace Landstalker {

namespace {

// A file's text, or empty if there is none
std::string ReadText(const std::filesystem::path& path)
{
	if (!std::filesystem::exists(path))
	{
		return std::string();
	}
	std::ifstream in(path, std::ios::binary);
	std::stringstream ss;
	ss << in.rdbuf();
	return ss.str();
}

// The conditions as code: their names aside, which are the trigger_action labels (ConditionCode.h)
std::optional<Conditions::ConditionMap> WithoutNames(const std::optional<Conditions::ConditionMap>& conditions)
{
	if (!conditions)
	{
		return std::nullopt;
	}
	auto out = *conditions;
	for (auto& entry : out)
	{
		entry.second.name.clear();
	}
	return out;
}

bool SameCode(const std::optional<Conditions::ConditionMap>& a, const std::optional<Conditions::ConditionMap>& b)
{
	return WithoutNames(a) == WithoutNames(b);
}

// The trigger_action labels the conditions' names give: id -> name, for each name that isn't
// already its condition's (Conditions::GetDefaultName). Throws, changing nothing, if a name can't
// be a label: two conditions named the same, or a name another label already holds.
std::map<int, std::wstring> ConditionRenames(const Conditions::ConditionMap& conditions)
{
	std::map<int, std::wstring> renames;
	std::set<std::string> names;
	for (const auto& [id, condition] : conditions)
	{
		if (!names.insert(condition.name).second)
		{
			throw std::runtime_error(Conditions::GetFileName(id) + ": the Name " + condition.name + " is another condition's");
		}
		if (condition.name == Conditions::GetDefaultName(id))
		{
			continue;
		}
		const std::wstring label = utf8_to_wstr(condition.name);
		if (!Labels::IsValid(label, Labels::C_TRIGGER, id))
		{
			throw std::runtime_error(Conditions::GetFileName(id) + ": the Name " + condition.name +
				" can't be its trigger_action label: another label holds it (rename that one first)");
		}
		renames.emplace(id, label);
	}
	return renames;
}

} // namespace

ScriptData::ScriptData(const std::filesystem::path& asm_file)
	: DataManager("Script Data", asm_file),
	  m_is_asm(true)
{
	if (!LoadAsmFilenames())
	{
		throw std::runtime_error(std::string("Unable to load file data from \'") + asm_file.string() + '\'');
	}
	if (!AsmLoadScript())
	{
		throw std::runtime_error(std::string("Unable to load script from \'") + m_script_filename.string() + '\'');
	}
	if (!AsmLoadScriptTables())
	{
		throw std::runtime_error(std::string("Unable to load script tables from \'") + asm_file.string() + '\'');
	}
	if (!AsmLoadScriptFunctions())
	{
		throw std::runtime_error(std::string("Unable to load script functions from \'") + asm_file.string() + '\'');
	}
	if (!AsmLoadCutsceneActions())
	{
		throw std::runtime_error(std::string("Unable to load cutscene actions from \'") + asm_file.string() + '\'');
	}
	if (!AsmLoadTriggerActions())
	{
		throw std::runtime_error(std::string("Unable to load trigger actions from \'") + asm_file.string() + '\'');
	}
	AsmLoadConditions();
	if (!AsmLoadRoomActions())
	{
		throw std::runtime_error(std::string("Unable to load room actions from \'") + asm_file.string() + '\'');
	}
	AsmLoadRoomActionList();
	if (!AsmLoadItemUse())
	{
		throw std::runtime_error(std::string("Unable to load item use handlers from \'") + asm_file.string() + '\'');
	}
	AsmLoadItemUseData();
	AsmLoadCutsceneData();
	AsmLoadDialogueData();
	if (!AsmLoadItemArticles())
	{
		throw std::runtime_error(std::string("Unable to load item articles from \'") + m_item_articles_filename.string() + '\'');
	}
	// The index of the first string script entry varies by region (e.g. 0x4D for US/JP,
	// 0x4E for FR/DE) - read it from the disassembly's SCRIPT_STRINGS_BEGIN constant,
	// falling back to the US value if the define is missing.
	const auto script_start = m_defines.find(RomLabels::Script::SCRIPT_STRINGS_BEGIN);
	if (script_start != m_defines.cend())
	{
		m_script_start = static_cast<uint16_t>(AsmFile::ParseValue(script_start->second, m_defines));
	}
	else
	{
		m_script_start = 0x4D;
	}
	InitCache();
}

namespace
{
// FindShopForRoom (code/scripthandling/shops/shoppricing.asm)
const CodeShape::Shape& FindShopShape()
{
	static const CodeShape::Shape shape{ "FindShopForRoom", "code/scripthandling/shops/shoppricing.asm", RomLabels::Actions::FIND_SHOP_CODE, {
		{ "48a7 c000",                          "movem.w", { "d0-d1", "-(sp)" } },
		{ "3039 00ff 1206",                     "move.w",  { "(g_OriginalRoom).l", "d0" } },
		{ "43fa 001c",                          "lea",     { "ShopScript(pc)", "a1" } },
		{ "3211",                               "move.w",  { "(a1)", "d1" } },
		{ "6d10",                               "blt.s",   { "_fsrNone" } },
		{ "b240",                               "cmp.w",   { "d0", "d1" } },
		{ "6706",                               "beq.s",   { "_fsrDone" } },
		{ "43e9 000e",                          "lea",     { "$E(a1)", "a1" } },
		{ "60f2",                               "bra.s",   { "_fsrScan" } },
		{ "4c9f 0003",                          "movem.w", { "(sp)+", "d0-d1" } },
		{ "4e75",                               "rts",     {  } },
		{ "003c 0001",                          "ori",     { "#$01", "ccr" } },
		{ "60f4",                               "bra.s",   { "_fsrDone" } },
	}, {  } };
	return shape;
}

// A ShopScript record's size, and the most records a table is read for (the room words are
// below $8000; the table ends at a negative one)
constexpr uint32_t SHOP_SCRIPT_RECORD_SIZE = 14;
constexpr std::size_t SHOP_SCRIPT_MAX_RECORDS = 0x400;
// FindShopForRoom's lea ShopScript(pc),a1: where in its code, and its opcode
constexpr uint32_t FIND_SHOP_LEA_AT = 10;
constexpr uint16_t LEA_PC_A1 = 0x43FA;

// RunShopSpecialItemScript (code/scripthandling/shops/shopactions.asm): the special items' table
// its lea points at, the first record whose item is the shop item's and whose room is any (a
// negative word) or g_OriginalRoom; it runs that record's word at the event's column
const CodeShape::Shape& SpecialItemsShape()
{
	static const CodeShape::Shape shape{ "RunShopSpecialItemScript", "code/scripthandling/shops/shopactions.asm", RomLabels::Actions::SPECIAL_ITEMS_CODE, {
		{ "48e7 c080",                           "movem.l", { "d0-d1/a0", "-(sp)" } },
		{ "6100 0174",                           "bsr.w",   { "GetItemShopSellPrice" } },
		{ "41fa 0038",                           "lea",     { "ShopSpecialItemsScript(pc)", "a0" } },
		{ "1210",                                "move.b",  { "(a0)", "d1" } },
		{ "6d2c",                                "blt.s",   { "_rssNone" } },
		{ "b200",                                "cmp.b",   { "d0", "d1" } },
		{ "660e",                                "bne.s",   { "_rssSkip" } },
		{ "3228 0002",                           "move.w",  { "$2(a0)", "d1" } },
		{ "6d12",                                "blt.s",   { "_rssRun" } },
		{ "b279 00ff 1206",                      "cmp.w",   { "(g_OriginalRoom).l", "d1" } },
		{ "670a",                                "beq.s",   { "_rssRun" } },
		{ "4241",                                "clr.w",   { "d1" } },
		{ "1228 0001",                           "move.b",  { "$1(a0)", "d1" } },
		{ "d0c1",                                "adda.w",  { "d1", "a0" } },
		{ "60e0",                                "bra.s",   { "_rssRecord" } },
		{ "3030 2000",                           "move.w",  { "(a0,d2.w)", "d0" } },
		{ "6100 08??",                           "bsr.w",   { "RunTextCmd" } },
		{ "8040",                                "or.w",    { "d0", "d0" } },
		{ "4cdf 0103",                           "movem.l", { "(sp)+", "d0-d1/a0" } },
		{ "4e75",                                "rts",     {  } },
		{ "003c 0001",                           "ori",     { "#$01", "ccr" } },
		{ "60f4",                                "bra.s",   { "_rssDone" } },
	}, {  } };
	return shape;
}

// RunShopSpecialItemScript's lea ShopSpecialItemsScript(pc),a0: where in its code, and its opcode;
// a special record's head (item byte, length byte, room word) and the most records read
constexpr uint32_t SPECIAL_ITEMS_LEA_AT = 8;
constexpr uint16_t LEA_PC_A0 = 0x41FA;
constexpr uint32_t SPECIAL_ITEM_HEAD_SIZE = 4;
constexpr std::size_t SPECIAL_ITEMS_MAX_RECORDS = 0x400;

// The routines the shop tables' code words jump to, by the disassembly's label (each a
// RomOffsets address, RomLabels::Actions::SHOP_CODE_PREFIX + label)
const std::vector<std::string>& ShopCodeLabels()
{
	static const std::vector<std::string> labels = {
		"ShopPrice_01", "Shop_01", "CS_NULL", "ShopPrice_02", "Shop_02", "ShopPrice_03", "Shop_03", "ShopPrice_04",
		"Shop_04", "ShopPrice_05", "Shop_05", "ShopPrice_06", "Shop_06", "ShopEnter_07", "ShopLeave_07", "ShopPrice_07",
		"Shop_07", "ShopSteal_07", "ShopLeave_08", "ShopPrice_08", "Shop_08", "HandleInnStay", "HandleMap", "ShopMap_07",
		"ShopConfirmMap_07", "HandleSpellbook", "GainItem", "HandleStatusCure", "HandleIdentifyRecordBook",
		"HandleRecordBookUse", "HandleRecordBookTheft", "RequestGameSaveMsg", "InitiateGameSaveMsg", "GameSaveCompleteMsg",
		"GameSaveRefusedMsg", "RequestGameContinueMsg", "ConfirmGameContinueMsg", "ConfirmGameStopMsg",
	};
	return labels;
}

// A table word as RunTextCmd runs it from base: odd, the script line at base + word - 1 (a
// ScriptID: its index in the script); even, the code at base + word (a ScriptJump: its label).
// nullopt if it is neither a line of the script nor a routine this library knows.
std::optional<ScriptTable::Action> DecodeShopWord(const Rom& rom, uint32_t base, uint16_t word)
{
	const int64_t target = static_cast<int64_t>(base) + static_cast<int16_t>(word & 0xFFFE);
	if (word & 1)
	{
		const auto script = rom.get_section(RomLabels::Script::SCRIPT_SECTION);
		if (target < script.begin || target >= script.end || ((target - script.begin) & 1) != 0)
		{
			return std::nullopt;
		}
		return ScriptTable::Action(static_cast<uint16_t>((target - script.begin) / 2));
	}
	for (const auto& label : ShopCodeLabels())
	{
		const auto address = RomOffsets::GetAddress(RomLabels::Actions::SHOP_CODE_PREFIX + label, rom.get_region());
		if (address && *address == target)
		{
			return ScriptTable::Action(label);
		}
	}
	return std::nullopt;
}

// Where a pc-relative lea in code shape's routine points: its opcode at code + at, then its
// displacement
uint32_t LeaTarget(const Rom& rom, const CodeShape::Shape& shape, uint32_t at, uint16_t opcode)
{
	CodeShape::ReadRom(rom, shape);
	const uint32_t lea = rom.get_section(shape.address).begin + at;
	if (rom.read<uint16_t>(lea) != opcode)
	{
		throw std::logic_error(shape.routine + "'s lea isn't where this library looks");
	}
	return lea + 2 + static_cast<int16_t>(rom.read<uint16_t>(lea + 2));
}
} // namespace

ScriptData::ScriptData(const Rom& rom)
	: DataManager("Script Data", rom),
	  m_is_asm(false)
{
	SetDefaultFilenames();
	if (!RomLoadScript(rom))
	{
		throw std::runtime_error(std::string("Unable to load script from ROM"));
	}
	if (!RomLoadItemArticles(rom))
	{
		throw std::runtime_error(std::string("Unable to load item articles from ROM"));
	}
	RomLoadConditions(rom);
	RomLoadRoomActionList(rom);
	RomLoadItemUseData(rom);
	RomLoadCutsceneData(rom);
	RomLoadShopTables(rom);
	RomLoadDialogueData(rom);
	InitCache();
}

bool ScriptData::RomLoadShopTables(const Rom& rom)
{
	// The table FindShopForRoom scans (its lea's target: records of 14 bytes up to a negative room
	// word, each the room, the price modifiers and five words from ShopScript), and the special
	// items' RunShopSpecialItemScript scans (its lea's: records of their own length, up to a
	// negative item byte, each the item, the length, the room and words from the record's start;
	// a last word that is neither a script line nor known code is the record's data). Code that
	// isn't the stock routines has no tables (nothing here fails the load).
	m_shoptable = std::make_shared<std::vector<ScriptTable::Shop>>();
	m_itemtable = std::make_shared<std::vector<ScriptTable::Item>>();
	m_shop_tables_error.clear();
	try
	{
		const auto word = [&](uint32_t at)
		{
			if (at + 2 > rom.size())
			{
				throw std::runtime_error(StrPrintf("the shop tables run past the ROM's end at $%06X", at));
			}
			return rom.read<uint16_t>(at);
		};
		const uint32_t shops = LeaTarget(rom, FindShopShape(), FIND_SHOP_LEA_AT, LEA_PC_A1);
		for (uint32_t at = shops; ; at += SHOP_SCRIPT_RECORD_SIZE)
		{
			if (m_shoptable->size() > SHOP_SCRIPT_MAX_RECORDS)
			{
				throw std::runtime_error(StrPrintf("ShopScript at $%06X has no end", shops));
			}
			const uint16_t room = word(at);
			if (room & 0x8000)
			{
				break;
			}
			ScriptTable::Shop shop;
			shop.room = room;
			shop.markup = static_cast<uint8_t>(word(at + 2) >> 8);
			shop.lifestock_markup = static_cast<uint8_t>(word(at + 2) & 0xFF);
			for (std::size_t i = 0; i < shop.actions.size(); ++i)
			{
				const uint32_t where = at + 4 + static_cast<uint32_t>(i) * 2;
				const auto action = DecodeShopWord(rom, shops, word(where));
				if (!action)
				{
					throw std::runtime_error(StrPrintf("ShopScript's word at $%06X is neither a script line nor known code", where));
				}
				shop.actions[i] = *action;
			}
			m_shoptable->push_back(shop);
		}
		const uint32_t items = LeaTarget(rom, SpecialItemsShape(), SPECIAL_ITEMS_LEA_AT, LEA_PC_A0);
		for (uint32_t at = items; ; )
		{
			if (m_itemtable->size() > SPECIAL_ITEMS_MAX_RECORDS)
			{
				throw std::runtime_error(StrPrintf("ShopSpecialItemsScript at $%06X has no end", items));
			}
			const uint16_t head = word(at);
			if (head & 0x8000)
			{
				break;
			}
			const uint8_t length = static_cast<uint8_t>(head & 0xFF);
			if (length < SPECIAL_ITEM_HEAD_SIZE || (length & 1) != 0)
			{
				throw std::runtime_error(StrPrintf("ShopSpecialItemsScript's record at $%06X has a length of %d", at, length));
			}
			ScriptTable::Item item;
			item.item = static_cast<uint8_t>(head >> 8);
			item.shop = word(at + 2);
			for (uint32_t offset = SPECIAL_ITEM_HEAD_SIZE; offset < length; offset += 2)
			{
				const auto action = DecodeShopWord(rom, at, word(at + offset));
				if (action)
				{
					item.actions.push_back(*action);
				}
				else if (offset + 2 == length)
				{
					item.other = word(at + offset);
				}
				else
				{
					throw std::runtime_error(StrPrintf("ShopSpecialItemsScript's word at $%06X is neither a script line nor known code", at + offset));
				}
			}
			m_itemtable->push_back(item);
			at += length;
		}
	}
	catch (const std::exception& e)
	{
		m_shoptable->clear();
		m_itemtable->clear();
		m_shop_tables_error = e.what();
	}
	m_shoptable_orig = std::make_shared<std::vector<ScriptTable::Shop>>(*m_shoptable);
	m_itemtable_orig = std::make_shared<std::vector<ScriptTable::Item>>(*m_itemtable);
	return true;
}

std::vector<uint16_t> ScriptData::GetShopScriptRooms() const
{
	std::vector<uint16_t> rooms;
	if (m_shoptable)
	{
		for (const auto& shop : *m_shoptable)
		{
			rooms.push_back(shop.room);
		}
	}
	return rooms;
}

const std::string& ScriptData::GetShopTablesError() const
{
	return m_shop_tables_error;
}

void ScriptData::UseAssemblyPaths(const std::filesystem::path& source)
{
	DataManager::Open(source);
	if (!LoadAsmFilenames())
		throw std::runtime_error("Cannot resolve ScriptData paths in " + source.string());
}

bool ScriptData::Save(const std::filesystem::path& dir)
{
	// What can't be saved is refused before anything is written
	AsmSaveConditions(dir);
	if (m_is_asm && RoomActionListChanged() && !m_room_actions1_filename.empty() && !m_room_actions2_filename.empty())
	{
		// One writer of customroomactions1/2.asm (AsmSaveRoomActions): refused here, before the
		// other files are written, as a list no template writes is
		if (RoomActionTableChanged())
		{
			throw std::runtime_error("The room actions changed both as data (rooms/room_actions.yaml) and as text: "
				"save one change before making the other");
		}
		const auto read = [&](const std::filesystem::path& file)
		{
			const auto bytes = ReadBytes(GetBasePath() / file);
			return std::string(bytes.begin(), bytes.end());
		};
		RoomActions::WriteAsm({ read(m_room_actions1_filename), read(m_room_actions2_filename) }, *m_room_action_list, m_defines,
			m_big_tree_count_target);
	}
	if (m_is_asm && CutsceneDataChanged())
	{
		// One writer of the cutscene files (AsmSaveCutsceneActions): refused here, before any file
		// is written, as values the code can't hold are
		if (m_cutscene_actions && m_cutscene_actions_orig && m_cutscene_actions->IsValid() && *m_cutscene_actions != *m_cutscene_actions_orig)
		{
			throw std::runtime_error("The cutscenes changed both as data (cutscenes) and as text: save one change before making the other");
		}
		Cutscenes::WriteAsm(ReadCutsceneAsmFiles(), *m_cutscene_data, m_defines,
			ItemUse::ReadBuildOptions(ReadText(GetAsmFilename()), ReadText(GetBasePath() / "build.yaml"), GetAsmFilename().filename().string()));
	}
	if (m_is_asm && ItemUseDataChanged())
	{
		// One writer of the item-use files (AsmSaveItemUse): refused here, before any file is
		// written, as data the code can't hold is
		if (ItemUseTableChanged())
		{
			throw std::runtime_error("The item-use handlers changed both as data (items/use) and as text: save one change before "
				"making the other");
		}
		ItemUse::WriteAsm(ReadItemUseAsmFiles(), GetItemUseAsmPaths(), *m_item_use_data, m_defines,
			ItemUse::ReadBuildOptions(ReadText(GetAsmFilename()), ReadText(GetBasePath() / "build.yaml"), GetAsmFilename().filename().string()));
	}
	std::filesystem::path directory = dir;
	if (std::filesystem::exists(directory) && std::filesystem::is_regular_file(directory))
	{
		directory = directory.parent_path();
	}
	if (!CreateDirectoryStructure(directory))
	{
		throw std::runtime_error(std::string("Unable to create directory structure at \'") + directory.string() + '\'');
	}
	if (!AsmSaveScript(dir))
	{
		throw std::runtime_error(std::string("Unable to save script to \'") + m_script_filename.string() + '\'');
	}
	if (m_is_asm && !AsmSaveScriptTables(dir))
	{
		throw std::runtime_error(std::string("Unable to save script tables to \'") + directory.string() + '\'');
	}
	if (m_is_asm && !AsmSaveScriptFunctions(dir))
	{
		throw std::runtime_error(std::string("Unable to save script functions to \'") + directory.string() + '\'');
	}
	if (m_is_asm && !AsmSaveCutsceneActions(dir))
	{
		throw std::runtime_error(std::string("Unable to save cutscene actions to \'") + directory.string() + '\'');
	}
	if (m_is_asm && !AsmSaveTriggerActions(dir))
	{
		throw std::runtime_error(std::string("Unable to save trigger actions to \'") + directory.string() + '\'');
	}
	if (m_is_asm && !AsmSaveRoomActions(dir))
	{
		throw std::runtime_error(std::string("Unable to save room actions to \'") + directory.string() + '\'');
	}
	if (m_is_asm && !AsmSaveItemUse(dir))
	{
		throw std::runtime_error(std::string("Unable to save item use handlers to \'") + directory.string() + '\'');
	}
	if (!AsmSaveItemArticles(dir))
	{
		throw std::runtime_error(std::string("Unable to save item articles to \'") + directory.string() + '\'');
	}
	CommitAllChanges();
	return true;
}

bool ScriptData::Save()
{
	return Save(GetBasePath());
}

bool ScriptData::HasBeenModified() const
{
	if (m_script_orig != *m_script)
	{
		return true;
	}
	if (m_is_asm && *m_chartable != *m_chartable_orig)
	{
		return true;
	}
	if (m_is_asm && *m_cutscene_table != *m_cutscene_table_orig)
	{
		return true;
	}
	if (m_is_asm && *m_shoptable != *m_shoptable_orig)
	{
		return true;
	}
	if (m_is_asm && *m_itemtable != *m_itemtable_orig)
	{
		return true;
	}
	if (m_is_asm && *m_charfuncs != *m_charfuncs_orig)
	{
		return true;
	}
	if (m_is_asm && *m_cutscenefuncs != *m_cutscenefuncs_orig)
	{
		return true;
	}
	if (m_is_asm && *m_shopfuncs != *m_shopfuncs_orig)
	{
		return true;
	}
	if (m_is_asm && *m_itemfuncs != *m_itemfuncs_orig)
	{
		return true;
	}
	if (m_is_asm && *m_flagprogress != *m_flagprogress_orig)
	{
		return true;
	}
	if (m_is_asm && m_cutscene_actions && m_cutscene_actions_orig
		&& *m_cutscene_actions != *m_cutscene_actions_orig)
	{
		return true;
	}
	if (m_is_asm && m_trigger_actions && m_trigger_actions_orig
		&& *m_trigger_actions != *m_trigger_actions_orig)
	{
		return true;
	}
	if (m_is_asm && m_room_actions && m_room_actions_orig
		&& *m_room_actions != *m_room_actions_orig)
	{
		return true;
	}
	if (RoomActionListChanged())
	{
		return true;
	}
	if (ItemUseDataChanged())
	{
		return true;
	}
	if (CutsceneDataChanged())
	{
		return true;
	}
	if (m_is_asm && m_item_use && m_item_use_orig
		&& *m_item_use != *m_item_use_orig)
	{
		return true;
	}
	if (!SameCode(m_conditions, m_conditions_orig))
	{
		return true;
	}
	if (m_itemarticles != m_itemarticles_orig)
	{
		return true;
	}
	if (m_itemfoundarticles != m_itemfoundarticles_orig)
	{
		return true;
	}
	if (m_itemusearticles != m_itemusearticles_orig)
	{
		return true;
	}
	return false;
}

void ScriptData::RefreshPendingWrites(const Rom& rom)
{
	DataManager::RefreshPendingWrites(rom);
	if (!RomPrepareInjectScript(rom))
	{
		throw std::runtime_error(std::string("Unable to prepare script for ROM injection"));
	}
	if (!RomPrepareInjectItemArticles(rom))
	{
		throw std::runtime_error(std::string("Unable to prepare item articles for ROM injection"));
	}
	RomPrepareInjectConditions(rom);
	RomPrepareInjectRoomActionList(rom);
	RomPrepareInjectItemUseData(rom);
	RomPrepareInjectCutsceneData(rom);
}

std::wstring ScriptData::GetScriptEntryDisplayName(int script_id)
{
	std::wstring label = StrWPrintf("Script%04d", script_id);
	if (Labels::Exists(Labels::C_SCRIPT, script_id))
	{
		label += L" " + *Labels::Get(Labels::C_SCRIPT, script_id);
	}
	return label;
}

std::wstring ScriptData::GetFlagDisplayName(int flag)
{
	std::wstring label = StrWPrintf("[Flag %04d]", flag);
	if (Labels::Exists(Labels::C_FLAGS, flag))
	{
		label += L" (" + *Labels::Get(Labels::C_FLAGS, flag) + L")";
	}
	return label;
}

std::wstring ScriptData::GetCutsceneDisplayName(int cutscene)
{
	std::wstring label = StrWPrintf("Cutscene%03d", cutscene);
	if (Labels::Exists(Labels::C_CUTSCENE, cutscene))
	{
		label += L" " + *Labels::Get(Labels::C_CUTSCENE, cutscene);
	}
	return label;
}

uint16_t ScriptData::GetStringStart() const
{
	return m_script_start;
}

std::shared_ptr<Script> ScriptData::GetScript()
{
	return m_script;
}

std::shared_ptr<const Script> ScriptData::GetScript() const
{
	return m_script;
}

bool ScriptData::HasTables() const
{
	return m_is_asm;
}

std::shared_ptr<const std::vector<ScriptTable::Action>> ScriptData::GetCharTable() const
{
	return m_chartable;
}

std::shared_ptr<std::vector<ScriptTable::Action>> ScriptData::GetCharTable()
{
	return m_chartable;
}

std::shared_ptr<const std::vector<ScriptTable::Action>> ScriptData::GetCutsceneTable() const
{
	return m_cutscene_table;
}

std::shared_ptr<std::vector<ScriptTable::Action>> ScriptData::GetCutsceneTable()
{
	return m_cutscene_table;
}

std::shared_ptr<const std::vector<ScriptTable::Shop>> ScriptData::GetShopTable() const
{
	return m_shoptable;
}

std::shared_ptr<std::vector<ScriptTable::Shop>> ScriptData::GetShopTable()
{
	return m_shoptable;
}

void ScriptData::RemapRooms(const RoomIndexMap& mapping)
{
	if (!IsValidRoomRenumbering(mapping))
	{
		return;
	}
	// A room action keyed on a deleted room goes with it
	if (m_room_action_list)
	{
		m_room_action_list = RoomActions::RemapRooms(*m_room_action_list, [&](int64_t room) -> std::optional<int64_t>
		{
			if (room < 0 || room > 0xFFFF)
			{
				return room;
			}
			if (IsRoomDeleted(mapping, static_cast<uint16_t>(room)))
			{
				return std::nullopt;
			}
			return RemapRoom(mapping, static_cast<uint16_t>(room));
		});
	}
	if (!m_shoptable)
	{
		return;
	}
	// A shop in a deleted room goes with it.
	RemapRoomRecords(mapping, *m_shoptable, { &ScriptTable::Shop::room });
}

std::shared_ptr<const std::vector<ScriptTable::Item>> ScriptData::GetItemTable() const
{
	return m_itemtable;
}

std::shared_ptr<std::vector<ScriptTable::Item>> ScriptData::GetItemTable()
{
	return m_itemtable;
}

std::shared_ptr<const ScriptFunctionTable> ScriptData::GetCharFuncs() const
{
	return m_charfuncs;
}

std::shared_ptr<ScriptFunctionTable> ScriptData::GetCharFuncs()
{
	return m_charfuncs;
}

void ScriptData::SetCharFuncs(const ScriptFunctionTable& funcs)
{
	*m_charfuncs = funcs;
}

std::shared_ptr<const ScriptFunctionTable> ScriptData::GetCutsceneFuncs() const
{
	return m_cutscenefuncs;
}

std::shared_ptr<ScriptFunctionTable> ScriptData::GetCutsceneFuncs()
{
	return m_cutscenefuncs;
}

void ScriptData::SetCutsceneFuncs(const ScriptFunctionTable& funcs)
{
	*m_cutscenefuncs = funcs;
}

std::shared_ptr<const ScriptFunctionTable> ScriptData::GetShopFuncs() const
{
	return m_shopfuncs;
}

std::shared_ptr<ScriptFunctionTable> ScriptData::GetShopFuncs()
{
	return m_shopfuncs;
}

void ScriptData::SetShopFuncs(const ScriptFunctionTable& funcs)
{
	*m_shopfuncs = funcs;
}

std::shared_ptr<const ScriptFunctionTable> ScriptData::GetItemFuncs() const
{
	return m_itemfuncs;
}

std::shared_ptr<ScriptFunctionTable> ScriptData::GetItemFuncs()
{
	return m_itemfuncs;
}

void ScriptData::SetItemFuncs(ScriptFunctionTable& funcs)
{
	*m_itemfuncs = funcs;
}

std::shared_ptr<const ScriptFunctionTable> ScriptData::GetProgressFlagsFuncs() const
{
	return m_flagprogress;
}

std::shared_ptr<ScriptFunctionTable> ScriptData::GetProgressFlagsFuncs()
{
	return m_flagprogress;
}

void ScriptData::SetProgressFlagsFuncs(const ScriptFunctionTable& funcs)
{
	*m_flagprogress = funcs;
}

std::shared_ptr<const AsmFunctionTable> ScriptData::GetCutsceneActions() const
{
	return m_cutscene_actions;
}

std::shared_ptr<AsmFunctionTable> ScriptData::GetCutsceneActions()
{
	return m_cutscene_actions;
}

void ScriptData::SetCutsceneActions(const AsmFunctionTable& actions)
{
	if (!m_cutscene_actions)
	{
		m_cutscene_actions = std::make_shared<AsmFunctionTable>();
	}
	*m_cutscene_actions = actions;
}

std::shared_ptr<const AsmFunctionTable> ScriptData::GetTriggerActions() const
{
	return m_trigger_actions;
}

std::shared_ptr<AsmFunctionTable> ScriptData::GetTriggerActions()
{
	return m_trigger_actions;
}

void ScriptData::SetTriggerActions(const AsmFunctionTable& actions)
{
	if (!m_trigger_actions)
	{
		m_trigger_actions = std::make_shared<AsmFunctionTable>();
	}
	*m_trigger_actions = actions;
}

std::shared_ptr<const RoomActionTable> ScriptData::GetRoomActions() const
{
	return m_room_actions;
}

std::shared_ptr<RoomActionTable> ScriptData::GetRoomActions()
{
	return m_room_actions;
}

void ScriptData::SetRoomActions(const RoomActionTable& actions)
{
	if (!m_room_actions)
	{
		m_room_actions = std::make_shared<RoomActionTable>();
	}
	*m_room_actions = actions;
}

std::shared_ptr<const ItemUseTable> ScriptData::GetItemUse() const { return m_item_use; }
std::shared_ptr<ItemUseTable> ScriptData::GetItemUse() { return m_item_use; }
void ScriptData::SetItemUse(const ItemUseTable& table)
{
	if (!m_item_use)
	{
		m_item_use = std::make_shared<ItemUseTable>();
	}
	*m_item_use = table;
}

bool ScriptData::HasItemArticles() const
{
	return m_itemarticles.has_value();
}

uint8_t ScriptData::GetItemArticle(uint8_t item) const
{
	if (!m_itemarticles || item >= m_itemarticles->size())
	{
		return 0;
	}
	return m_itemarticles->at(item);
}

void ScriptData::SetItemArticle(uint8_t item, uint8_t article)
{
	if (!m_itemarticles || item >= m_itemarticles->size())
	{
		return;
	}
	m_itemarticles->at(item) = article & 0x07;
}

void ScriptData::CommitAllChanges()
{
	m_conditions_orig = m_conditions;
	m_room_action_list_orig = m_room_action_list;
	if (m_big_tree_count_target)
	{
		m_big_tree_count = m_big_tree_count_target;
	}
	m_pending_writes.clear();
}

const std::optional<Conditions::ConditionMap>& ScriptData::GetConditions() const
{
	return m_conditions;
}

const std::string& ScriptData::GetConditionsError() const
{
	return m_conditions_error;
}

bool ScriptData::SetConditions(const Conditions::ConditionMap& conditions, std::string* error)
{
	try
	{
		for (const auto& [id, condition] : conditions)
		{
			if (condition.index != id)
			{
				throw std::runtime_error(Conditions::GetFileName(id) + " holds condition " + std::to_string(condition.index));
			}
			Conditions::Check(condition, Conditions::GetFileName(id));
		}
		// Names aren't code: a new name is kept as the condition's trigger_action label
		for (const auto& [id, label] : ConditionRenames(conditions))
		{
			if (!Labels::Update(Labels::C_TRIGGER, id, label))
			{
				throw std::runtime_error(Conditions::GetFileName(id) + ": the label " + wstr_to_utf8(label) + " can't be set");
			}
		}
	}
	catch (const std::exception& e)
	{
		if (error)
		{
			*error = e.what();
		}
		return false;
	}
	m_conditions = conditions;
	return true;
}

std::map<std::string, std::string> ScriptData::GetConditionsYaml() const
{
	if (!m_conditions)
	{
		return {};
	}
	return Conditions::AllToYaml(*m_conditions);
}

bool ScriptData::ApplyConditionsYaml(const std::map<std::string, std::string>& files, std::string* error)
{
	try
	{
		const auto index = files.find(Conditions::INDEX_FILE);
		if (index == files.cend())
		{
			throw std::runtime_error(std::string("There is no ") + Conditions::INDEX_FILE);
		}
		const auto conditions = Conditions::AllFromYaml(index->second, [&](const std::string& file) -> std::optional<std::string>
		{
			const auto it = files.find(file);
			return it == files.cend() ? std::nullopt : std::optional<std::string>(it->second);
		});
		return SetConditions(conditions, error);
	}
	catch (const std::exception& e)
	{
		if (error)
		{
			*error = e.what();
		}
		return false;
	}
}

bool ScriptData::RomLoadConditions(const Rom& rom)
{
	// A ROM whose code differs from the templates simply has no conditions: nothing here fails the load
	m_conditions.reset();
	m_conditions_error.clear();
	try
	{
		m_conditions = Conditions::ReadRom(rom);
	}
	catch (const std::exception& e)
	{
		m_conditions_error = e.what();
	}
	m_conditions_orig = m_conditions;
	return true;
}

bool ScriptData::RomPrepareInjectConditions(const Rom& rom)
{
	if (!m_conditions || SameCode(m_conditions, m_conditions_orig))
	{
		return true;
	}
	// New values only, into the code they were read from: anything else is refused, saying why
	const auto bytes = Conditions::EncodeRom(rom, *m_conditions);
	m_pending_writes.push_back({ RomLabels::Script::CONDITION_CODE_SECTION, std::make_shared<ByteVector>(bytes.cbegin(), bytes.cend()) });
	return true;
}

bool ScriptData::AsmLoadConditions()
{
	// As the ROM path: a project whose handlers differ from the templates has no conditions
	m_conditions.reset();
	m_conditions_error.clear();
	try
	{
		if (m_trigger_actions_filename.empty() || m_trigger_jumptable_filename.empty())
		{
			throw std::runtime_error("the disassembly has no trigger actions (" + RomLabels::Script::TRIGGER_ACTIONS_SECTION + ")");
		}
		m_conditions = Conditions::ReadAsm(AsmSource::ReadLines(GetBasePath() / m_trigger_jumptable_filename),
			AsmSource::ReadLines(GetBasePath() / m_trigger_actions_filename), m_defines);
	}
	catch (const std::exception& e)
	{
		m_conditions_error = e.what();
	}
	m_conditions_orig = m_conditions;
	return true;
}

bool ScriptData::AsmSaveConditions(const std::filesystem::path& /*dir*/)
{
	// Only checks, so Save runs it before writing anything. A new name is already a label (SetConditions).
	if (SameCode(m_conditions, m_conditions_orig))
	{
		return true;
	}
	// Not yet: the design's operand rewrite and generated blocks (docs/assets_format.md)
	throw std::runtime_error("The WaitForCondition conditions changed, and this library can't write them to a disassembly yet: "
		"edit triggeractions.asm, or keep the changes in an assets archive");
}

const std::optional<RoomActions::RoomActionList>& ScriptData::GetRoomActionList() const
{
	return m_room_action_list;
}

const std::string& ScriptData::GetRoomActionListError() const
{
	return m_room_action_list_error;
}

bool ScriptData::SetRoomActionList(const RoomActions::RoomActionList& list, std::string* error)
{
	try
	{
		RoomActions::Check(list, RoomActions::RoomNames::Numbered());
	}
	catch (const std::exception& e)
	{
		if (error)
		{
			*error = e.what();
		}
		return false;
	}
	m_room_action_list = list;
	return true;
}

std::string ScriptData::GetRoomActionsYaml(const RoomActions::Names& names) const
{
	if (!m_room_action_list)
	{
		return std::string();
	}
	return RoomActions::ToYaml(*m_room_action_list, names);
}

bool ScriptData::ApplyRoomActionsYaml(const std::string& text, const RoomActions::RoomNames& rooms, std::string* error)
{
	try
	{
		return SetRoomActionList(RoomActions::FromYaml(text, rooms), error);
	}
	catch (const std::exception& e)
	{
		if (error)
		{
			*error = e.what();
		}
		return false;
	}
}

std::optional<int64_t> ScriptData::GetBigTreeCount() const
{
	return m_big_tree_count;
}

void ScriptData::SetBigTreeCount(std::optional<int64_t> count)
{
	m_big_tree_count_target = count;
}

bool ScriptData::RoomActionListChanged() const
{
	if (!m_room_action_list)
	{
		return false;
	}
	if (m_room_action_list != m_room_action_list_orig)
	{
		return true;
	}
	return m_big_tree_count_target && m_big_tree_count && *m_big_tree_count_target != *m_big_tree_count;
}

bool ScriptData::RoomActionTableChanged() const
{
	return m_room_actions && m_room_actions_orig && m_room_actions->IsValid() && *m_room_actions != *m_room_actions_orig;
}

bool ScriptData::RomLoadRoomActionList(const Rom& rom)
{
	// A ROM whose chain differs from what this library reads has no room actions: the load goes on
	m_room_action_list.reset();
	m_room_action_list_error.clear();
	m_big_tree_count.reset();
	try
	{
		RoomActions::RomCode code;
		m_room_action_list = RoomActions::ReadRom(rom, &code);
		m_big_tree_count = code.big_tree_count;
	}
	catch (const std::exception& e)
	{
		m_room_action_list_error = e.what();
	}
	m_room_action_list_orig = m_room_action_list;
	return true;
}

bool ScriptData::RomPrepareInjectRoomActionList(const Rom& rom)
{
	if (!m_room_action_list || m_room_action_list == m_room_action_list_orig)
	{
		return true;
	}
	// Each changed value's bytes, at its address
	for (const auto& [address, bytes] : RoomActions::EncodeRom(rom, *m_room_action_list))
	{
		m_pending_writes.push_back({ StrPrintf("RoomActions@%06X", address), std::make_shared<ByteVector>(bytes) });
	}
	return true;
}

bool ScriptData::AsmLoadRoomActionList()
{
	// As the ROM path: a disassembly whose chain differs has no room actions
	m_room_action_list.reset();
	m_room_action_list_error.clear();
	m_big_tree_count.reset();
	try
	{
		if (m_room_actions1_filename.empty() || m_room_actions2_filename.empty())
		{
			throw std::runtime_error("the disassembly has no room actions (" + RomLabels::Script::ROOM_ACTIONS1_SECTION + ")");
		}
		const auto read = [&](const std::filesystem::path& file)
		{
			const auto bytes = ReadBytes(GetBasePath() / file);
			return std::string(bytes.begin(), bytes.end());
		};
		m_room_action_list = RoomActions::ReadAsm({ read(m_room_actions1_filename), read(m_room_actions2_filename) }, m_defines,
			&m_big_tree_count);
	}
	catch (const std::exception& e)
	{
		m_room_action_list_error = e.what();
	}
	m_room_action_list_orig = m_room_action_list;
	return true;
}

const std::optional<ItemUse::ItemUseData>& ScriptData::GetItemUseData() const
{
	return m_item_use_data;
}

const std::string& ScriptData::GetItemUseDataError() const
{
	return m_item_use_data_error;
}

bool ScriptData::SetItemUseData(const ItemUse::ItemUseData& data, std::string* error)
{
	try
	{
		for (const auto& [id, e] : data.entries)
		{
			ItemUse::Check(e, ItemUse::GetFileName(id), &data.module);
		}
	}
	catch (const std::exception& e)
	{
		if (error)
		{
			*error = e.what();
		}
		return false;
	}
	m_item_use_data = data;
	return true;
}

std::map<std::string, std::string> ScriptData::GetItemUseYaml(const ItemUse::Names& names) const
{
	if (!m_item_use_data)
	{
		return {};
	}
	return ItemUse::AllToYaml(*m_item_use_data, names);
}

bool ScriptData::ApplyItemUseYaml(const std::map<std::string, std::string>& files, const ItemUse::RoomNames& rooms, std::string* error)
{
	try
	{
		return SetItemUseData(ItemUse::AllFromYaml(files, rooms), error);
	}
	catch (const std::exception& e)
	{
		if (error)
		{
			*error = e.what();
		}
		return false;
	}
}

bool ScriptData::ItemUseDataChanged() const
{
	return m_item_use_data && m_item_use_data != m_item_use_data_orig;
}

bool ScriptData::ItemUseTableChanged() const
{
	return m_item_use && m_item_use_orig && m_item_use->IsValid() && *m_item_use != *m_item_use_orig;
}

bool ScriptData::RomLoadItemUseData(const Rom& rom)
{
	// A ROM whose module differs from what this library reads has no item-use data: the load goes on
	m_item_use_data.reset();
	m_item_use_data_error.clear();
	try
	{
		m_item_use_data = ItemUse::ReadRom(rom);
	}
	catch (const std::exception& e)
	{
		m_item_use_data_error = e.what();
	}
	m_item_use_data_orig = m_item_use_data;
	return true;
}

bool ScriptData::RomPrepareInjectItemUseData(const Rom& rom)
{
	if (!ItemUseDataChanged())
	{
		return true;
	}
	for (const auto& [address, bytes] : ItemUse::EncodeRom(rom, *m_item_use_data))
	{
		m_pending_writes.push_back({ StrPrintf("ItemUse@%06X", address), std::make_shared<ByteVector>(bytes) });
	}
	return true;
}

ItemUse::AsmPaths ScriptData::GetItemUseAsmPaths() const
{
	ItemUse::AsmPaths p;
	p.pre_table = m_item_preuse_table_filename.generic_string();
	p.post_table = m_item_postuse_table_filename.generic_string();
	p.use1 = m_itemuse1_filename.generic_string();
	p.use2 = m_itemuse2_filename.generic_string();
	p.post_use = m_itempostuse_filename.generic_string();
	return p;
}

ItemUse::AsmFiles ScriptData::ReadItemUseAsmFiles() const
{
	const auto p = GetItemUseAsmPaths();
	ItemUse::AsmFiles files;
	for (const auto& path : { p.dispatch, p.pre_table, p.post_table, p.use1, p.use2, p.post_use, p.menu })
	{
		const auto full = GetBasePath() / path;
		if (!std::filesystem::exists(full))
		{
			throw std::runtime_error("the disassembly has no " + path);
		}
		files[path] = ReadText(full);
	}
	return files;
}

const std::optional<Cutscenes::CutsceneSet>& ScriptData::GetCutsceneData() const
{
	return m_cutscene_data;
}

const std::string& ScriptData::GetCutsceneDataError() const
{
	return m_cutscene_data_error;
}

bool ScriptData::SetCutsceneData(const Cutscenes::CutsceneSet& data, std::string* error)
{
	try
	{
		Cutscenes::Check(data);
	}
	catch (const std::exception& e)
	{
		if (error)
		{
			*error = e.what();
		}
		return false;
	}
	m_cutscene_data = data;
	return true;
}

bool ScriptData::CutsceneDataChanged() const
{
	return m_cutscene_data && m_cutscene_data_orig && !(*m_cutscene_data == *m_cutscene_data_orig);
}

bool ScriptData::RomLoadDialogueData(const Rom& rom)
{
	// A ROM whose script modules this library can't read has no dialogue data: the load goes on
	m_dialogue_data.reset();
	m_dialogue_data_error.clear();
	try
	{
		m_dialogue_data = Dialogue::ReadRom(rom);
	}
	catch (const std::exception& e)
	{
		m_dialogue_data_error = e.what();
	}
	return true;
}

bool ScriptData::AsmLoadDialogueData()
{
	// As the ROM path; the files are the entry point's (Dialogue::AsmPaths::FromMain)
	m_dialogue_data.reset();
	m_dialogue_data_error.clear();
	try
	{
		const auto paths = Dialogue::AsmPaths::FromMain(ReadText(GetAsmFilename()));
		Dialogue::AsmFiles files;
		for (const auto& path : paths.All())
		{
			const auto full = GetBasePath() / path;
			if (!std::filesystem::exists(full))
			{
				throw std::runtime_error("the disassembly has no " + path);
			}
			files[path] = ReadText(full);
		}
		m_dialogue_data = Dialogue::ReadAsm(files, paths, m_defines,
			ItemUse::ReadBuildOptions(ReadText(GetAsmFilename()), ReadText(GetBasePath() / "build.yaml"), GetAsmFilename().filename().string()));
	}
	catch (const std::exception& e)
	{
		m_dialogue_data_error = e.what();
	}
	return true;
}

const std::optional<Dialogue::DialogueData>& ScriptData::GetDialogueData() const
{
	return m_dialogue_data;
}

const std::string& ScriptData::GetDialogueDataError() const
{
	return m_dialogue_data_error;
}

std::map<std::string, std::string> ScriptData::GetDialogueYaml(const Dialogue::Names& names) const
{
	if (!m_dialogue_data)
	{
		return {};
	}
	return Dialogue::AllToYaml(*m_dialogue_data, names);
}

bool ScriptData::RomLoadCutsceneData(const Rom& rom)
{
	// A ROM whose cutscene module this library can't read has no cutscene data: the load goes on
	m_cutscene_data.reset();
	m_cutscene_data_error.clear();
	try
	{
		m_cutscene_data = Cutscenes::ReadRom(rom);
	}
	catch (const std::exception& e)
	{
		m_cutscene_data_error = e.what();
	}
	m_cutscene_data_orig = m_cutscene_data;
	return true;
}

bool ScriptData::RomPrepareInjectCutsceneData(const Rom& rom)
{
	if (!CutsceneDataChanged())
	{
		return true;
	}
	for (const auto& [address, bytes] : Cutscenes::EncodeRom(rom, *m_cutscene_data))
	{
		m_pending_writes.push_back({ StrPrintf("Cutscenes@%06X", address), std::make_shared<ByteVector>(bytes) });
	}
	return true;
}

std::filesystem::path ScriptData::GetCutsceneHelpersFilename() const
{
	// Beside the cutscene actions (dialogueactionshelpers.asm, included after them)
	return m_cutscene_actions_filename.parent_path() / "dialogueactionshelpers.asm";
}

Cutscenes::AsmFiles ScriptData::ReadCutsceneAsmFiles() const
{
	Cutscenes::AsmFiles files;
	const std::pair<std::string*, std::filesystem::path> in[] = { { &files.jumptable, m_cutscene_jumptable_filename },
		{ &files.actions, m_cutscene_actions_filename }, { &files.helpers, GetCutsceneHelpersFilename() } };
	for (const auto& [text, file] : in)
	{
		const auto full = GetBasePath() / file;
		if (file.empty() || !std::filesystem::exists(full))
		{
			throw std::runtime_error("the disassembly has no " + file.generic_string());
		}
		*text = ReadText(full);
	}
	return files;
}

bool ScriptData::AsmLoadCutsceneData()
{
	// As the ROM path: a disassembly whose cutscene module differs has no cutscene data
	m_cutscene_data.reset();
	m_cutscene_data_error.clear();
	try
	{
		m_cutscene_data = Cutscenes::ReadAsm(ReadCutsceneAsmFiles(), m_defines,
			ItemUse::ReadBuildOptions(ReadText(GetAsmFilename()), ReadText(GetBasePath() / "build.yaml"), GetAsmFilename().filename().string()));
	}
	catch (const std::exception& e)
	{
		m_cutscene_data_error = e.what();
	}
	m_cutscene_data_orig = m_cutscene_data;
	return true;
}

bool ScriptData::AsmLoadItemUseData()
{
	// As the ROM path: a disassembly whose module differs has no item-use data
	m_item_use_data.reset();
	m_item_use_data_error.clear();
	try
	{
		m_item_use_data = ItemUse::ReadAsm(ReadItemUseAsmFiles(), GetItemUseAsmPaths(), m_defines,
			ItemUse::ReadBuildOptions(ReadText(GetAsmFilename()), ReadText(GetBasePath() / "build.yaml"), GetAsmFilename().filename().string()));
	}
	catch (const std::exception& e)
	{
		m_item_use_data_error = e.what();
	}
	m_item_use_data_orig = m_item_use_data;
	return true;
}

bool ScriptData::LoadAsmFilenames()
{
	try
	{
		bool retval = true;
		AsmFile f(GetAsmFilename().string());
		retval = retval && GetFilenameFromAsm(f, RomLabels::DEFINES_SECTION, m_defines_filename);
		retval = retval && GetFilenameFromAsm(f, RomLabels::Script::SCRIPT_SECTION, m_script_filename);
		retval = retval && GetFilenameFromAsm(f, RomLabels::Script::CUTSCENE_TABLE_SECTION, m_cutscene_table_filename);
		retval = retval && GetFilenameFromAsm(f, RomLabels::Script::CHAR_TABLE_SECTION, m_char_table_filename);
		retval = retval && GetFilenameFromAsm(f, RomLabels::Script::SHOP_TABLE_SECTION, m_shop_table_filename);
		retval = retval && GetFilenameFromAsm(f, RomLabels::Script::ITEM_TABLE_SECTION, m_item_table_filename);
		retval = retval && GetFilenameFromAsm(f, RomLabels::Script::CHAR_FUNCS_SECTION, m_char_funcs_filename);
		retval = retval && GetFilenameFromAsm(f, RomLabels::Script::CUTSCENE_FUNCS_SECTION, m_cutscene_funcs_filename);
		retval = retval && GetFilenameFromAsm(f, RomLabels::Script::SHOP_FUNCS_SECTION, m_shop_funcs_filename);
		retval = retval && GetFilenameFromAsm(f, RomLabels::Script::ITEM_FUNCS_SECTION, m_item_funcs_filename);
		retval = retval && GetFilenameFromAsm(f, RomLabels::Script::FLAG_PROGRESS_SECTION, m_flag_progress_filename);
		// Optional (older disassemblies lack these): don't fail the whole load if absent.
		if (f.LabelExists(RomLabels::Script::CUTSCENE_ACTIONS_SECTION))
		{
			retval = retval && GetFilenameFromAsm(f, RomLabels::Script::CUTSCENE_JUMPTABLE_SECTION, m_cutscene_jumptable_filename);
			retval = retval && GetFilenameFromAsm(f, RomLabels::Script::CUTSCENE_ACTIONS_SECTION, m_cutscene_actions_filename);
		}
		if (f.LabelExists(RomLabels::Script::TRIGGER_ACTIONS_SECTION))
		{
			retval = retval && GetFilenameFromAsm(f, RomLabels::Script::TRIGGER_JUMPTABLE_SECTION, m_trigger_jumptable_filename);
			retval = retval && GetFilenameFromAsm(f, RomLabels::Script::TRIGGER_ACTIONS_SECTION, m_trigger_actions_filename);
		}
		if (f.LabelExists(RomLabels::Script::ROOM_ACTIONS1_SECTION))
		{
			retval = retval && GetFilenameFromAsm(f, RomLabels::Script::ROOM_ACTIONS1_SECTION, m_room_actions1_filename);
			retval = retval && GetFilenameFromAsm(f, RomLabels::Script::ROOM_ACTIONS2_SECTION, m_room_actions2_filename);
		}
		if (f.LabelExists(RomLabels::Script::ITEM_USE1_SECTION))
		{
			retval = retval && GetFilenameFromAsm(f, RomLabels::Script::ITEM_PREUSE_TABLE_SECTION, m_item_preuse_table_filename);
			retval = retval && GetFilenameFromAsm(f, RomLabels::Script::ITEM_POSTUSE_TABLE_SECTION, m_item_postuse_table_filename);
			retval = retval && GetFilenameFromAsm(f, RomLabels::Script::ITEM_USE1_SECTION, m_itemuse1_filename);
			retval = retval && GetFilenameFromAsm(f, RomLabels::Script::ITEM_USE2_SECTION, m_itemuse2_filename);
			// itempostuse.asm has no section label of its own (SetDefaultFilenames isn't run on the
			// asm path), so set its default path here.
			m_itempostuse_filename = RomLabels::Script::ITEM_POSTUSE_FILE;
		}
		if (f.LabelExists(RomLabels::Script::ITEM_ARTICLES_SECTION))
		{
			retval = retval && GetFilenameFromAsm(f, RomLabels::Script::ITEM_ARTICLES_SECTION, m_item_articles_filename);
			retval = retval && GetFilenameFromAsm(f, RomLabels::Script::ITEM_FOUND_ARTICLE_TABLE_SECTION, m_item_found_article_table_filename);
			retval = retval && GetFilenameFromAsm(f, RomLabels::Script::ITEM_USE_ARTICLE_TABLE_SECTION, m_item_use_article_table_filename);
		}
		return retval;
	}
	catch (...)
	{
	}
	return false;
}

void ScriptData::SetDefaultFilenames()
{
	if (m_defines_filename.empty()) m_defines_filename = RomLabels::DEFINES_FILE;
	if (m_script_filename.empty()) m_script_filename = RomLabels::Script::SCRIPT_FILE;
	if (m_cutscene_table_filename.empty()) m_cutscene_table_filename = RomLabels::Script::CUTSCENE_TABLE_FILE;
	if (m_char_table_filename.empty()) m_char_table_filename = RomLabels::Script::CHAR_TABLE_FILE;
	if (m_shop_table_filename.empty()) m_shop_table_filename = RomLabels::Script::SHOP_TABLE_FILE;
	if (m_item_table_filename.empty()) m_item_table_filename = RomLabels::Script::ITEM_TABLE_FILE;
	if (m_char_funcs_filename.empty()) m_char_funcs_filename = RomLabels::Script::CHAR_FUNCS_FILE;
	if (m_cutscene_funcs_filename.empty()) m_cutscene_funcs_filename = RomLabels::Script::CUTSCENE_FUNCS_FILE;
	if (m_shop_funcs_filename.empty()) m_shop_funcs_filename = RomLabels::Script::SHOP_FUNCS_FILE;
	if (m_item_funcs_filename.empty()) m_item_funcs_filename = RomLabels::Script::ITEM_FUNCS_FILE;
	if (m_flag_progress_filename.empty()) m_flag_progress_filename = RomLabels::Script::FLAG_PROGRESS_FILE;
	if (m_cutscene_actions_filename.empty()) m_cutscene_actions_filename = RomLabels::Script::CUTSCENE_ACTIONS_FILE;
	if (m_cutscene_jumptable_filename.empty()) m_cutscene_jumptable_filename = RomLabels::Script::CUTSCENE_JUMPTABLE_FILE;
	if (m_trigger_actions_filename.empty()) m_trigger_actions_filename = RomLabels::Script::TRIGGER_ACTIONS_FILE;
	if (m_trigger_jumptable_filename.empty()) m_trigger_jumptable_filename = RomLabels::Script::TRIGGER_JUMPTABLE_FILE;
	if (m_room_actions1_filename.empty()) m_room_actions1_filename = RomLabels::Script::ROOM_ACTIONS1_FILE;
	if (m_room_actions2_filename.empty()) m_room_actions2_filename = RomLabels::Script::ROOM_ACTIONS2_FILE;
	if (m_item_preuse_table_filename.empty()) m_item_preuse_table_filename = RomLabels::Script::ITEM_PREUSE_TABLE_FILE;
	if (m_item_postuse_table_filename.empty()) m_item_postuse_table_filename = RomLabels::Script::ITEM_POSTUSE_TABLE_FILE;
	if (m_itemuse1_filename.empty()) m_itemuse1_filename = RomLabels::Script::ITEM_USE1_FILE;
	if (m_itemuse2_filename.empty()) m_itemuse2_filename = RomLabels::Script::ITEM_USE2_FILE;
	if (m_itempostuse_filename.empty()) m_itempostuse_filename = RomLabels::Script::ITEM_POSTUSE_FILE;
	if (m_itemarticles.has_value() && m_itemfoundarticles.has_value() && m_itemusearticles.has_value())
	{
		if (m_item_articles_filename.empty()) m_item_articles_filename = RomLabels::Script::ITEM_ARTICLES_FILE;
		if (m_item_found_article_table_filename.empty()) m_item_found_article_table_filename = RomLabels::Script::ITEM_FOUND_ARTICLE_TABLE_FILE;
		if (m_item_use_article_table_filename.empty()) m_item_use_article_table_filename = RomLabels::Script::ITEM_USE_ARTICLE_TABLE_FILE;
	}
}

bool ScriptData::CreateDirectoryStructure(const std::filesystem::path& dir)
{
	bool retval = true;

	retval = retval && CreateDirectoryTree(dir / m_script_filename);
	if (m_is_asm)
	{
		retval = retval && CreateDirectoryTree(dir / m_cutscene_table_filename);
		retval = retval && CreateDirectoryTree(dir / m_char_table_filename);
		retval = retval && CreateDirectoryTree(dir / m_shop_table_filename);
		retval = retval && CreateDirectoryTree(dir / m_item_table_filename);
		retval = retval && CreateDirectoryTree(dir / m_char_funcs_filename);
		retval = retval && CreateDirectoryTree(dir / m_cutscene_funcs_filename);
		retval = retval && CreateDirectoryTree(dir / m_shop_funcs_filename);
		retval = retval && CreateDirectoryTree(dir / m_item_funcs_filename);
		retval = retval && CreateDirectoryTree(dir / m_flag_progress_filename);
		if (m_cutscene_actions && m_cutscene_actions->IsValid()
			&& !m_cutscene_actions_filename.empty() && !m_cutscene_jumptable_filename.empty())
		{
			retval = retval && CreateDirectoryTree(dir / m_cutscene_actions_filename);
			retval = retval && CreateDirectoryTree(dir / m_cutscene_jumptable_filename);
		}
		if (m_trigger_actions && m_trigger_actions->IsValid()
			&& !m_trigger_actions_filename.empty() && !m_trigger_jumptable_filename.empty())
		{
			retval = retval && CreateDirectoryTree(dir / m_trigger_actions_filename);
			retval = retval && CreateDirectoryTree(dir / m_trigger_jumptable_filename);
		}
		if (m_room_actions && m_room_actions->IsValid()
			&& !m_room_actions1_filename.empty() && !m_room_actions2_filename.empty())
		{
			retval = retval && CreateDirectoryTree(dir / m_room_actions1_filename);
			retval = retval && CreateDirectoryTree(dir / m_room_actions2_filename);
		}
		if (m_item_use && m_item_use->IsValid())
		{
			retval = retval && CreateDirectoryTree(dir / m_item_preuse_table_filename);
			retval = retval && CreateDirectoryTree(dir / m_item_postuse_table_filename);
			retval = retval && CreateDirectoryTree(dir / m_itemuse1_filename);
			retval = retval && CreateDirectoryTree(dir / m_itemuse2_filename);
			retval = retval && CreateDirectoryTree(dir / m_itempostuse_filename);
		}
		if (!m_item_articles_filename.empty() && !m_item_use_article_table_filename.empty() && !m_item_found_article_table_filename.empty())
		{
			retval = retval && CreateDirectoryTree(dir / m_item_articles_filename);
			retval = retval && CreateDirectoryTree(dir / m_item_found_article_table_filename);
			retval = retval && CreateDirectoryTree(dir / m_item_use_article_table_filename);
		}
	}

	return retval;
}

void ScriptData::InitCache()
{
	m_script_orig = *m_script;
	if (m_is_asm)
	{
		m_cutscene_table_orig = std::make_shared<std::vector<ScriptTable::Action>>(*m_cutscene_table);
		m_chartable_orig = std::make_shared<std::vector<ScriptTable::Action>>(*m_chartable);
		m_shoptable_orig = std::make_shared<std::vector<ScriptTable::Shop>>(*m_shoptable);
		m_itemtable_orig = std::make_shared<std::vector<ScriptTable::Item>>(*m_itemtable);
		m_charfuncs_orig = std::make_shared<ScriptFunctionTable>(*m_charfuncs);
		m_cutscenefuncs_orig = std::make_shared<ScriptFunctionTable>(*m_cutscenefuncs);
		m_shopfuncs_orig = std::make_shared<ScriptFunctionTable>(*m_shopfuncs);
		m_itemfuncs_orig = std::make_shared<ScriptFunctionTable>(*m_itemfuncs);
		m_flagprogress_orig = std::make_shared<ScriptFunctionTable>(*m_flagprogress);
		if (m_cutscene_actions)
		{
			m_cutscene_actions_orig = std::make_shared<AsmFunctionTable>(*m_cutscene_actions);
		}
		if (m_trigger_actions)
		{
			m_trigger_actions_orig = std::make_shared<AsmFunctionTable>(*m_trigger_actions);
		}
		if (m_room_actions)
		{
			m_room_actions_orig = std::make_shared<RoomActionTable>(*m_room_actions);
		}
		if (m_item_use)
		{
			m_item_use_orig = std::make_shared<ItemUseTable>(*m_item_use);
		}
	}
	// Copies nullopt for regions without the article tables. Cached for the ROM path too,
	// which also loads (and can modify) the article data.
	m_itemarticles_orig = m_itemarticles;
	m_itemfoundarticles_orig = m_itemfoundarticles;
	m_itemusearticles_orig = m_itemusearticles;
}

bool ScriptData::AsmLoadScript()
{
	std::filesystem::path path = GetBasePath() / m_script_filename;
	m_script = std::make_shared<Script>(ReadBytes(path));
	return true;
}

bool ScriptData::AsmLoadScriptTables()
{
	m_defines = AsmFile::LoadDefines(GetAsmFilename(), GetBasePath(), RomLabels::DEFINES_SECTION);
	if (m_defines.empty() && !m_defines_filename.empty())
	{
		m_defines = AsmFile::ParseDefines((GetBasePath() / m_defines_filename).string(), GetBasePath());
	}
	m_cutscene_table = ScriptTable::ReadTable((GetBasePath() / m_cutscene_table_filename).string(), m_defines);
	m_chartable = ScriptTable::ReadTable((GetBasePath() / m_char_table_filename).string(), m_defines);
	m_shoptable = ScriptTable::ReadShopTable((GetBasePath() / m_shop_table_filename).string(), m_defines);
	m_itemtable = ScriptTable::ReadItemTable((GetBasePath() / m_item_table_filename).string(), m_defines);
	return true;
}

bool ScriptData::AsmLoadScriptFunctions()
{
	m_charfuncs = std::make_shared<ScriptFunctionTable>(AsmFile(GetBasePath() / m_char_funcs_filename, m_defines));
	m_cutscenefuncs = std::make_shared<ScriptFunctionTable>(AsmFile(GetBasePath() / m_cutscene_funcs_filename, m_defines));
	m_shopfuncs = std::make_shared<ScriptFunctionTable>(AsmFile(GetBasePath() / m_shop_funcs_filename, m_defines));
	m_itemfuncs = std::make_shared<ScriptFunctionTable>(AsmFile(GetBasePath() / m_item_funcs_filename, m_defines));
	m_flagprogress = std::make_shared<ScriptFunctionTable>(AsmFile(GetBasePath() / m_flag_progress_filename, m_defines));
	return true;
}

bool ScriptData::AsmLoadCutsceneActions()
{
	// Parsed as verbatim text rather than via AsmFile - see AsmFunctionTable /
	// [[dialogueactions-asm-format]]. Absent in older disassemblies: leave the table invalid
	// (the editor stays disabled) rather than failing the whole project load.
	m_cutscene_actions = std::make_shared<AsmFunctionTable>();
	if (m_cutscene_actions_filename.empty() || m_cutscene_jumptable_filename.empty())
	{
		return true;
	}
	const auto jump_bytes = ReadBytes(GetBasePath() / m_cutscene_jumptable_filename);
	const auto action_bytes = ReadBytes(GetBasePath() / m_cutscene_actions_filename);
	if (jump_bytes.empty() || action_bytes.empty())
	{
		return true;
	}
	const std::string jump_text(jump_bytes.begin(), jump_bytes.end());
	const std::string action_text(action_bytes.begin(), action_bytes.end());
	m_cutscene_actions->Parse(jump_text, action_text, RomLabels::Script::CUTSCENE_ACTION_DISPATCH_LABEL);
	return true;
}

bool ScriptData::AsmLoadTriggerActions()
{
	// Same verbatim-text handling as the cutscene actions (see AsmLoadCutsceneActions). Absent in
	// older disassemblies: leave the table invalid rather than failing the project load.
	m_trigger_actions = std::make_shared<AsmFunctionTable>();
	if (m_trigger_actions_filename.empty() || m_trigger_jumptable_filename.empty())
	{
		return true;
	}
	const auto jump_bytes = ReadBytes(GetBasePath() / m_trigger_jumptable_filename);
	const auto action_bytes = ReadBytes(GetBasePath() / m_trigger_actions_filename);
	if (jump_bytes.empty() || action_bytes.empty())
	{
		return true;
	}
	const std::string jump_text(jump_bytes.begin(), jump_bytes.end());
	const std::string action_text(action_bytes.begin(), action_bytes.end());
	m_trigger_actions->Parse(jump_text, action_text, RomLabels::Script::TRIGGER_ACTION_DISPATCH_LABEL);
	return true;
}

bool ScriptData::AsmLoadRoomActions()
{
	// The per-room fixup chain, parsed as verbatim text (RoomActionTable). Absent in older
	// disassemblies: leave the table invalid rather than failing the project load. m_defines was
	// loaded by AsmLoadScriptTables and resolves the ROOM_x tokens in the branch guards.
	m_room_actions = std::make_shared<RoomActionTable>();
	if (m_room_actions1_filename.empty() || m_room_actions2_filename.empty())
	{
		return true;
	}
	const auto bytes1 = ReadBytes(GetBasePath() / m_room_actions1_filename);
	const auto bytes2 = ReadBytes(GetBasePath() / m_room_actions2_filename);
	if (bytes1.empty() || bytes2.empty())
	{
		return true;
	}
	const std::string text1(bytes1.begin(), bytes1.end());
	const std::string text2(bytes2.begin(), bytes2.end());
	m_room_actions->Parse(text1, text2, m_defines);
	return true;
}

bool ScriptData::AsmLoadItemUse()
{
	// Item pre-use / post-use handlers + their two dispatch tables (verbatim blocks; see ItemUseTable).
	// Absent in older disassemblies: leave the table invalid rather than failing the project load.
	m_item_use = std::make_shared<ItemUseTable>();
	if (m_itemuse1_filename.empty() || m_itemuse2_filename.empty() || m_itempostuse_filename.empty()
		|| m_item_preuse_table_filename.empty() || m_item_postuse_table_filename.empty())
	{
		return true;
	}
	const auto pre_tbl = ReadBytes(GetBasePath() / m_item_preuse_table_filename);
	const auto post_tbl = ReadBytes(GetBasePath() / m_item_postuse_table_filename);
	const auto u1 = ReadBytes(GetBasePath() / m_itemuse1_filename);
	const auto u2 = ReadBytes(GetBasePath() / m_itemuse2_filename);
	const auto pu = ReadBytes(GetBasePath() / m_itempostuse_filename);
	if (pre_tbl.empty() || post_tbl.empty() || u1.empty() || u2.empty() || pu.empty())
	{
		return true;
	}
	m_item_use->Parse(std::string(pre_tbl.begin(), pre_tbl.end()), std::string(post_tbl.begin(), post_tbl.end()),
		std::string(u1.begin(), u1.end()), std::string(u2.begin(), u2.end()),
		std::string(pu.begin(), pu.end()), m_defines);
	return true;
}

bool ScriptData::AsmLoadItemArticles()
{
	if (!m_item_articles_filename.empty() && !m_item_use_article_table_filename.empty() && !m_item_found_article_table_filename.empty())
	{
		std::filesystem::path articles_path = GetBasePath() / m_item_articles_filename;
		auto data = ReadBytes(articles_path);
		m_itemarticles = std::vector<uint8_t>(data.size() * 2);
		std::size_t i = 0;
		for (const auto& byte : data)
		{
			(*m_itemarticles)[i++] = (byte >> 5) & 0x07;
			(*m_itemarticles)[i++] = (byte >> 1) & 0x07;
		}
		std::filesystem::path itemuse_path = GetBasePath() / m_item_use_article_table_filename;
		data = ReadBytes(itemuse_path);
		m_itemusearticles = std::vector<uint16_t>(data.size() / 2);
		for (i = 0; i + 1 < data.size(); i += 2)
		{
			(*m_itemusearticles)[i / 2] = (data[i] << 8) | data[i + 1];
		}
		std::filesystem::path itemfound_path = GetBasePath() / m_item_found_article_table_filename;
		data = ReadBytes(itemfound_path);
		m_itemfoundarticles = std::vector<uint16_t>(data.size() / 2);
		for (i = 0; i + 1 < data.size(); i += 2)
		{
			(*m_itemfoundarticles)[i / 2] = (data[i] << 8) | data[i + 1];
		}
	}
	else
	{
		m_itemarticles.reset();
		m_itemfoundarticles.reset();
		m_itemusearticles.reset();
	}
	return true;
}

bool ScriptData::RomLoadScript(const Rom& rom)
{
	uint32_t script_begin = rom.get_section(RomLabels::Script::SCRIPT_SECTION).begin;
	uint32_t script_end = Disasm::ReadOffset16(rom, RomLabels::Script::SCRIPT_END);
	uint32_t script_size = script_end - script_begin;
	m_script = std::make_shared<Script>(rom.read_array<uint8_t>(script_begin, script_size));
	m_script_start = rom.read<uint16_t>(RomLabels::Script::SCRIPT_STRINGS_BEGIN);
	return true;
}

bool ScriptData::RomLoadItemArticles(const Rom& rom)
{
	uint32_t articles_begin = rom.get_section(RomLabels::Script::ITEM_ARTICLES_SECTION).begin;
	uint32_t articles_end = rom.get_section(RomLabels::Script::ITEM_ARTICLES_SECTION).end;
	uint32_t articles_size = articles_end - articles_begin;
	uint32_t itemuse_begin = rom.get_section(RomLabels::Script::ITEM_USE_ARTICLE_TABLE_SECTION).begin;
	uint32_t itemuse_end = rom.get_section(RomLabels::Script::ITEM_USE_ARTICLE_TABLE_SECTION).end;
	uint32_t itemuse_size = itemuse_end - itemuse_begin;
	uint32_t itemfound_begin = rom.get_section(RomLabels::Script::ITEM_FOUND_ARTICLE_TABLE_SECTION).begin;
	uint32_t itemfound_end = rom.get_section(RomLabels::Script::ITEM_FOUND_ARTICLE_TABLE_SECTION).end;
	uint32_t itemfound_size = itemfound_end - itemfound_begin;
	if (articles_size && itemuse_size && itemfound_size)
	{
		auto data = rom.read_array<uint8_t>(articles_begin, articles_size);
		std::size_t i = 0;
		m_itemarticles = std::vector<uint8_t>(data.size() * 2);
		for (const auto& byte : data)
		{
			(*m_itemarticles)[i++] = (byte >> 5) & 0x07;
			(*m_itemarticles)[i++] = (byte >> 1) & 0x07;
		}
		m_itemusearticles = rom.read_array<uint16_t>(itemuse_begin, itemuse_size / sizeof(uint16_t));
		m_itemfoundarticles = rom.read_array<uint16_t>(itemfound_begin, itemfound_size / sizeof(uint16_t));
	}
	else
	{
		m_itemarticles.reset();
		m_itemfoundarticles.reset();
		m_itemusearticles.reset();
	}
	return true;
}

bool ScriptData::AsmSaveScript(const std::filesystem::path& dir)
{
	WriteBytes(m_script->ToBytes(), dir / m_script_filename);
	return true;
}

bool ScriptData::AsmSaveScriptTables(const std::filesystem::path& dir)
{
	bool retval = true;
	retval = retval && ScriptTable::WriteTable(dir, m_cutscene_table_filename, "Cutscene Script Table", m_cutscene_table);
	retval = retval && ScriptTable::WriteTable(dir, m_char_table_filename, "Character Script Table", m_chartable);
	retval = retval && ScriptTable::WriteShopTable(dir, m_shop_table_filename, "Shop Script Table", m_shoptable);
	retval = retval && ScriptTable::WriteItemTable(dir, m_item_table_filename, "Item Script Table", m_itemtable);
	return retval;
}

bool ScriptData::AsmSaveScriptFunctions(const std::filesystem::path& dir)
{
	bool retval = true;
	AsmFile char_funcs_asm;
	AsmFile cutscene_funcs_asm;
	AsmFile shop_funcs_asm;
	AsmFile item_funcs_asm;
	AsmFile flag_progress_asm;

	char_funcs_asm.WriteFileHeader(m_char_funcs_filename, "Character Script Functions");
	retval = retval && m_charfuncs->WriteAsm(char_funcs_asm);
	retval = retval && char_funcs_asm.WriteFile(dir / m_char_funcs_filename);

	cutscene_funcs_asm.WriteFileHeader(m_cutscene_funcs_filename, "Cutscene Script Functions");
	retval = retval && m_cutscenefuncs->WriteAsm(cutscene_funcs_asm);
	retval = retval && cutscene_funcs_asm.WriteFile(dir / m_cutscene_funcs_filename);

	shop_funcs_asm.WriteFileHeader(m_shop_funcs_filename, "Shop Script Functions");
	retval = retval && m_shopfuncs->WriteAsm(shop_funcs_asm);
	retval = retval && shop_funcs_asm.WriteFile(dir / m_shop_funcs_filename);

	item_funcs_asm.WriteFileHeader(m_item_funcs_filename, "Special Shop Item Script Functions");
	retval = retval && m_itemfuncs->WriteAsm(item_funcs_asm);
	retval = retval && item_funcs_asm.WriteFile(dir / m_item_funcs_filename);

	flag_progress_asm.WriteFileHeader(m_flag_progress_filename, "Quest Progress Flag Mapping");
	retval = retval && m_flagprogress->WriteAsm(flag_progress_asm);
	retval = retval && flag_progress_asm.WriteFile(dir / m_flag_progress_filename);

	return retval;
}

bool ScriptData::AsmSaveCutsceneActions(const std::filesystem::path& dir)
{
	if (CutsceneDataChanged())
	{
		// The cutscenes' new values spliced into the three files; the text table follows the text
		const auto files = ReadCutsceneAsmFiles();
		const auto written = Cutscenes::WriteAsm(files, *m_cutscene_data, m_defines,
			ItemUse::ReadBuildOptions(ReadText(GetAsmFilename()), ReadText(GetBasePath() / "build.yaml"), GetAsmFilename().filename().string()));
		const std::pair<const std::string*, std::filesystem::path> out[] = { { &written.jumptable, m_cutscene_jumptable_filename },
			{ &written.actions, m_cutscene_actions_filename }, { &written.helpers, GetCutsceneHelpersFilename() } };
		for (const auto& [text, file] : out)
		{
			CreateDirectoryTree(dir / file);
			WriteBytes(ByteVector(text->begin(), text->end()), dir / file);
		}
		m_cutscene_data_orig = m_cutscene_data;
		m_cutscene_actions = std::make_shared<AsmFunctionTable>();
		m_cutscene_actions->Parse(written.jumptable, written.actions, RomLabels::Script::CUTSCENE_ACTION_DISPATCH_LABEL);
		m_cutscene_actions_orig = std::make_shared<AsmFunctionTable>(*m_cutscene_actions);
		return true;
	}
	// Nothing to save if the disassembly didn't provide these files.
	if (!m_cutscene_actions || !m_cutscene_actions->IsValid()
		|| m_cutscene_actions_filename.empty() || m_cutscene_jumptable_filename.empty())
	{
		return true;
	}
	// Written verbatim (NOT via AsmFile), preserving comments/formatting byte-for-byte.
	const std::string jump_text = m_cutscene_actions->EmitDispatch();
	const std::string action_text = m_cutscene_actions->EmitActions();
	WriteBytes(ByteVector(jump_text.begin(), jump_text.end()), dir / m_cutscene_jumptable_filename);
	WriteBytes(ByteVector(action_text.begin(), action_text.end()), dir / m_cutscene_actions_filename);
	return true;
}

bool ScriptData::AsmSaveTriggerActions(const std::filesystem::path& dir)
{
	// Nothing to save if the disassembly didn't provide these files.
	if (!m_trigger_actions || !m_trigger_actions->IsValid()
		|| m_trigger_actions_filename.empty() || m_trigger_jumptable_filename.empty())
	{
		return true;
	}
	// Written verbatim (NOT via AsmFile), preserving comments/formatting byte-for-byte.
	const std::string jump_text = m_trigger_actions->EmitDispatch();
	const std::string action_text = m_trigger_actions->EmitActions();
	WriteBytes(ByteVector(jump_text.begin(), jump_text.end()), dir / m_trigger_jumptable_filename);
	WriteBytes(ByteVector(action_text.begin(), action_text.end()), dir / m_trigger_actions_filename);
	return true;
}

bool ScriptData::AsmSaveRoomActions(const std::filesystem::path& dir)
{
	if (m_room_actions1_filename.empty() || m_room_actions2_filename.empty())
	{
		return true;
	}
	// One writer of the two files: the room actions (RoomActions::WriteAsm, splicing into the
	// text), or the text table, whichever changed; unchanged, the files keep their text
	// (Both changed is refused by Save before any file is written)
	const bool list_changed = RoomActionListChanged();
	const bool table_changed = RoomActionTableChanged();
	const auto read = [&](const std::filesystem::path& file)
	{
		const auto bytes = ReadBytes(GetBasePath() / file);
		return std::string(bytes.begin(), bytes.end());
	};
	const auto write = [&](const std::string& text, const std::filesystem::path& file)
	{
		const auto path = dir / file;
		if (std::filesystem::exists(path))
		{
			const auto bytes = ReadBytes(path);
			if (std::string(bytes.begin(), bytes.end()) == text)
			{
				return;
			}
		}
		WriteBytes(ByteVector(text.begin(), text.end()), path);
	};
	if (table_changed)
	{
		// Regenerated (renumbered labels, standard boilerplate) but assembling to an identical binary; each
		// file gets the standard AsmFile header comment block.
		AsmFile hdr1, hdr2;
		hdr1.WriteFileHeader(m_room_actions1_filename, "Custom Room Actions");
		hdr2.WriteFileHeader(m_room_actions2_filename, "Custom Room Actions (continued)");
		write(m_room_actions->EmitFile1(hdr1.ToAssembly()), m_room_actions1_filename);
		write(m_room_actions->EmitFile2(hdr2.ToAssembly()), m_room_actions2_filename);
		return true;
	}
	RoomActions::AsmFiles files{ read(m_room_actions1_filename), read(m_room_actions2_filename) };
	if (list_changed)
	{
		files = RoomActions::WriteAsm(files, *m_room_action_list, m_defines, m_big_tree_count_target);
		// The text table follows the text
		m_room_actions = std::make_shared<RoomActionTable>();
		m_room_actions->Parse(files.first, files.second, m_defines);
		m_room_actions_orig = std::make_shared<RoomActionTable>(*m_room_actions);
	}
	write(files.first, m_room_actions1_filename);
	write(files.second, m_room_actions2_filename);
	return true;
}

bool ScriptData::AsmSaveItemUse(const std::filesystem::path& dir)
{
	// One writer of the item-use files: the data (ItemUse::WriteAsm, splicing values into the
	// text), or the text table, whichever changed; unchanged, the files keep their text (both
	// changed is refused by Save before any file is written)
	const auto write = [&](const std::string& text, const std::filesystem::path& file)
	{
		const auto path = dir / file;
		if (std::filesystem::exists(path))
		{
			const auto bytes = ReadBytes(path);
			if (std::string(bytes.begin(), bytes.end()) == text)
			{
				return;
			}
		}
		CreateDirectoryTree(path);
		WriteBytes(ByteVector(text.begin(), text.end()), path);
	};
	if (ItemUseDataChanged())
	{
		const auto files = ReadItemUseAsmFiles();
		const auto written = ItemUse::WriteAsm(files, GetItemUseAsmPaths(), *m_item_use_data, m_defines,
			ItemUse::ReadBuildOptions(ReadText(GetAsmFilename()), ReadText(GetBasePath() / "build.yaml"), GetAsmFilename().filename().string()));
		for (const auto& [path, text] : written)
		{
			if (text != files.at(path) || dir != GetBasePath())
			{
				write(text, path);
			}
		}
		m_item_use_data_orig = m_item_use_data;
		AsmLoadItemUse(); // The text table follows the text
		m_item_use_orig = m_item_use ? std::make_shared<ItemUseTable>(*m_item_use) : nullptr;
		return true;
	}
	if (!ItemUseTableChanged())
	{
		return true;
	}
	AsmFile h1, h2, h3;
	h1.WriteFileHeader(m_itemuse1_filename, "Item Pre-Use Handlers");
	h2.WriteFileHeader(m_itemuse2_filename, "Item Pre-Use Handlers (continued)");
	h3.WriteFileHeader(m_itempostuse_filename, "Item Post-Use Handlers");
	const std::string pre_tbl = m_item_use->EmitPreTable();
	const std::string post_tbl = m_item_use->EmitPostTable();
	const std::string u1 = m_item_use->EmitItemUse1(h1.ToAssembly());
	const std::string u2 = m_item_use->EmitItemUse2(h2.ToAssembly());
	const std::string pu = m_item_use->EmitItemPostUse(h3.ToAssembly());
	write(pre_tbl, m_item_preuse_table_filename);
	write(post_tbl, m_item_postuse_table_filename);
	write(u1, m_itemuse1_filename);
	write(u2, m_itemuse2_filename);
	write(pu, m_itempostuse_filename);
	return true;
}

bool ScriptData::AsmSaveItemArticles(const std::filesystem::path& dir)
{
	bool retval = true;
	if (m_itemarticles.has_value() && m_itemfoundarticles.has_value() && m_itemusearticles.has_value())
	{
		auto article_data = ByteVector(m_itemarticles->size() / 2);
		for (std::size_t i = 0; i < article_data.size(); ++i)
		{
			article_data[i] = ((*m_itemarticles)[i * 2] & 0x07) << 5;
			article_data[i] |= ((*m_itemarticles)[i * 2 + 1] & 0x07) << 1;
		}
		auto found_data = ByteVector(m_itemfoundarticles->size() * 2);
		for (std::size_t i = 0; i < m_itemfoundarticles->size(); ++i)
		{
			found_data[i * 2] = (*m_itemfoundarticles)[i] >> 8;
			found_data[i * 2 + 1] = (*m_itemfoundarticles)[i] & 0xFF;
		}
		auto use_data = ByteVector(m_itemusearticles->size() * 2);
		for (std::size_t i = 0; i < m_itemusearticles->size(); ++i)
		{
			use_data[i * 2] = (*m_itemusearticles)[i] >> 8;
			use_data[i * 2 + 1] = (*m_itemusearticles)[i] & 0xFF;
		}
		WriteBytes(article_data, dir / m_item_articles_filename);
		WriteBytes(found_data, dir / m_item_found_article_table_filename);
		WriteBytes(use_data, dir / m_item_use_article_table_filename);
	}
	return retval;
}

bool ScriptData::RomPrepareInjectScript(const Rom& /*rom*/)
{
	m_pending_writes.push_back({ RomLabels::Script::SCRIPT_SECTION, std::make_shared<ByteVector>(m_script->ToBytes()) });
	return true;
}

bool ScriptData::RomPrepareInjectItemArticles(const Rom& /*rom*/)
{
	if (m_itemarticles.has_value() && m_itemfoundarticles.has_value() && m_itemusearticles.has_value())
	{
		auto article_data = ByteVector(m_itemarticles->size() / 2);
		for (std::size_t i = 0; i < article_data.size(); ++i)
		{
			article_data[i] = ((*m_itemarticles)[i * 2] & 0x07) << 5;
			article_data[i] |= ((*m_itemarticles)[i * 2 + 1] & 0x07) << 1;
		}
		auto found_data = ByteVector(m_itemfoundarticles->size() * 2);
		for (std::size_t i = 0; i < m_itemfoundarticles->size(); ++i)
		{
			found_data[i * 2] = (*m_itemfoundarticles)[i] >> 8;
			found_data[i * 2 + 1] = (*m_itemfoundarticles)[i] & 0xFF;
		}
		auto use_data = ByteVector(m_itemusearticles->size() * 2);
		for (std::size_t i = 0; i < m_itemusearticles->size(); ++i)
		{
			use_data[i * 2] = (*m_itemusearticles)[i] >> 8;
			use_data[i * 2 + 1] = (*m_itemusearticles)[i] & 0xFF;
		}
		m_pending_writes.push_back({ RomLabels::Script::ITEM_ARTICLES_SECTION, std::make_shared<ByteVector>(article_data) });
		m_pending_writes.push_back({ RomLabels::Script::ITEM_FOUND_ARTICLE_TABLE_SECTION, std::make_shared<ByteVector>(found_data) });
		m_pending_writes.push_back({ RomLabels::Script::ITEM_USE_ARTICLE_TABLE_SECTION, std::make_shared<ByteVector>(use_data) });
	}
	return true;
}

} // namespace Landstalker
