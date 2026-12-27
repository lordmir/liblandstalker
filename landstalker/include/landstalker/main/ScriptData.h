#ifndef _SCRIPT_DATA_H_
#define _SCRIPT_DATA_H_

#include <landstalker/main/DataManager.h>
#include <landstalker/main/DataTypes.h>
#include <landstalker/script/Script.h>
#include <landstalker/script/ScriptFunctionTable.h>
#include <landstalker/script/AsmFunctionTable.h>
#include <landstalker/script/RoomActionTable.h>
#include <landstalker/script/ItemUseTable.h>
#include <landstalker/items/ItemUseCode.h>
#include <landstalker/cutscenes/CutsceneCode.h>
#include <landstalker/dialogue/DialogueCode.h>
#include <landstalker/script/ScriptTable.h>
#include <landstalker/rooms/RoomIndexMap.h>
#include <landstalker/behaviours/Conditions.h>
#include <landstalker/rooms/RoomActions.h>

namespace Landstalker {

class ScriptData : public DataManager
{
public:

    ScriptData(const std::filesystem::path& asm_file);
    ScriptData(const Rom& rom);

    virtual ~ScriptData() {}

    void UseAssemblyPaths(const std::filesystem::path& source);
    virtual bool Save(const std::filesystem::path& dir);
    virtual bool Save();

    virtual bool HasBeenModified() const;
    virtual void RefreshPendingWrites(const Rom& rom);

    static std::wstring GetScriptEntryDisplayName(int script_id);
    static std::wstring GetFlagDisplayName(int script_id);
    static std::wstring GetCutsceneDisplayName(int script_id);

    uint16_t GetStringStart() const;

    std::shared_ptr<Script> GetScript();
    std::shared_ptr<const Script> GetScript() const;

    bool HasTables() const;
    std::shared_ptr<const std::vector<ScriptTable::Action>> GetCharTable() const;
    std::shared_ptr<std::vector<ScriptTable::Action>> GetCharTable();
    std::shared_ptr<const std::vector<ScriptTable::Action>> GetCutsceneTable() const;
    std::shared_ptr<std::vector<ScriptTable::Action>> GetCutsceneTable();
    std::shared_ptr<const std::vector<ScriptTable::Shop>> GetShopTable() const;
    std::shared_ptr<std::vector<ScriptTable::Shop>> GetShopTable();
    // The rooms with a ShopScript record, in the table's order: those FindShopForRoom finds by
    // g_OriginalRoom (shoppricing.asm), as RunShopItemPickUp asks (GetShopTable's rooms).
    std::vector<uint16_t> GetShopScriptRooms() const;
    // A ROM's shop tables (GetShopTable, GetItemTable) are read from where the stock
    // FindShopForRoom's and RunShopSpecialItemScript's code points (each word decoded as RunTextCmd
    // runs it: a script line, or a routine of RomLabels::Actions::SHOP_CODE_PREFIX's). Empty, with
    // this saying why, if the code or the tables aren't what this library knows.
    const std::string& GetShopTablesError() const;
    // The shop table names the room each shop sits in. Go through GameData::MoveRoom
    // rather than calling this directly.
    void RemapRooms(const RoomIndexMap& mapping);
    std::shared_ptr<const std::vector<ScriptTable::Item>> GetItemTable() const;
    std::shared_ptr<std::vector<ScriptTable::Item>> GetItemTable();

    std::shared_ptr<const ScriptFunctionTable> GetCharFuncs() const;
    std::shared_ptr<ScriptFunctionTable> GetCharFuncs();
    void SetCharFuncs(const ScriptFunctionTable& funcs);
    std::shared_ptr<const ScriptFunctionTable> GetCutsceneFuncs() const;
    std::shared_ptr<ScriptFunctionTable> GetCutsceneFuncs();
    void SetCutsceneFuncs(const ScriptFunctionTable& funcs);
    std::shared_ptr<const ScriptFunctionTable> GetShopFuncs() const;
    std::shared_ptr<ScriptFunctionTable> GetShopFuncs();
    void SetShopFuncs(const ScriptFunctionTable& funcs);
    std::shared_ptr<const ScriptFunctionTable> GetItemFuncs() const;
    std::shared_ptr<ScriptFunctionTable> GetItemFuncs();
    void SetItemFuncs(ScriptFunctionTable& funcs); 
    std::shared_ptr<const ScriptFunctionTable> GetProgressFlagsFuncs() const;
    std::shared_ptr<ScriptFunctionTable> GetProgressFlagsFuncs();
    void SetProgressFlagsFuncs(const ScriptFunctionTable& funcs);

    // The cutscene action code ("Cutscenes"): CSA_xxxx handlers + their dispatch table. Only
    // available on the ASM path (nullptr / invalid when loaded from ROM). See
    // [[cutscene-two-layer-architecture]].
    std::shared_ptr<const AsmFunctionTable> GetCutsceneActions() const;
    std::shared_ptr<AsmFunctionTable> GetCutsceneActions();
    void SetCutsceneActions(const AsmFunctionTable& actions);

    // The behaviour trigger action code ("Trigger Actions"): TA_xx handlers + their dispatch table,
    // dispatched by a behaviour WaitForCondition. Same structure/availability as the cutscene actions.
    std::shared_ptr<const AsmFunctionTable> GetTriggerActions() const;
    std::shared_ptr<AsmFunctionTable> GetTriggerActions();
    void SetTriggerActions(const AsmFunctionTable& actions);

    // The per-room fixup chain ("Room Actions"): customroomactions1/2.asm. Same availability as the
    // other action tables (nullptr / invalid on the ROM path or an older disassembly).
    std::shared_ptr<const RoomActionTable> GetRoomActions() const;
    std::shared_ptr<RoomActionTable> GetRoomActions();
    void SetRoomActions(const RoomActionTable& actions);

    // The item pre-use / post-use handlers + their two dispatch tables (itemuse1/2.asm,
    // itempostuse.asm). Same availability as the other action tables.
    std::shared_ptr<const ItemUseTable> GetItemUse() const;
    std::shared_ptr<ItemUseTable> GetItemUse();
    void SetItemUse(const ItemUseTable& table);

    // The conditions behaviour scripts' WaitForCondition waits on, read from the code (Conditions::ReadRom,
    // ConditionCode.h; from a disassembly, the same templates matched against triggeractions.asm's
    // text). None if they couldn't be read (GetConditionsError says why); the rest of the project
    // loads regardless.
    const std::optional<Conditions::ConditionMap>& GetConditions() const;
    const std::string& GetConditionsError() const;
    // Replaces them, refusing (false, with error set) any condition Conditions::Check refuses.
    // Names aren't code: a condition's new Name becomes its trigger_action label at once (refused,
    // changing nothing, if two conditions share a name or another label holds it), and a change of
    // names alone writes nothing. Writing them back to a ROM takes new values only
    // (Conditions::EncodeRom): RefreshPendingWrites throws, saying why, for anything else. A
    // disassembly takes no code changes yet: Save(dir) throws before writing any file.
    bool SetConditions(const Conditions::ConditionMap& conditions, std::string* error = nullptr);
    // As the archive's files: conditions.yaml and Condition<NNN>.yaml (Conditions::AllToYaml), and
    // back (Conditions::AllFromYaml: strict)
    std::map<std::string, std::string> GetConditionsYaml() const;
    bool ApplyConditionsYaml(const std::map<std::string, std::string>& files, std::string* error = nullptr);

    // The room actions (rooms/room_actions.yaml), read from the code (RoomActions::ReadRom,
    // RoomActionCode.h; from a disassembly, the same templates matched against
    // customroomactions1.asm and customroomactions2.asm). None if they couldn't be read
    // (GetRoomActionListError says why); the rest of the project loads regardless. A ROM takes new
    // values only (RoomActions::EncodeRom): RefreshPendingWrites throws, saying why, for anything
    // else. A disassembly takes any change its templates can write (RoomActions::WriteAsm):
    // Save(dir) throws, before writing these files, for one they can't.
    const std::optional<RoomActions::RoomActionList>& GetRoomActionList() const;
    const std::string& GetRoomActionListError() const;
    // Replaces them, refusing (false, with error set) a list RoomActions::Check refuses
    bool SetRoomActionList(const RoomActions::RoomActionList& list, std::string* error = nullptr);
    // As the archive's file (RoomActions::ToYaml), and back (RoomActions::FromYaml: strict)
    std::string GetRoomActionsYaml(const RoomActions::Names& names) const;
    bool ApplyRoomActionsYaml(const std::string& text, const RoomActions::RoomNames& rooms, std::string* error = nullptr);
    // The tree-warp clearing's count of big-tree rooms as the code holds it (move.w #count-1,d7),
    // and the count to write it with: RoomData's has_warp_tree rooms (GameData::Save sets it)
    std::optional<int64_t> GetBigTreeCount() const;
    void SetBigTreeCount(std::optional<int64_t> count);

    // Item use (items/use/ItemNNN.yaml, items/item_use.yaml), read from the code by shape
    // (ItemUse::ReadRom, ItemUseCode.h; from a disassembly, the same templates matched against the
    // item-use files, the build's options deciding its "if" code). None if it couldn't be read
    // (GetItemUseDataError says why); the rest of the project loads regardless. A ROM takes new
    // values only (ItemUse::EncodeRom): RefreshPendingWrites throws, saying why, for anything else.
    // A disassembly takes the same (ItemUse::WriteAsm, spliced into the text): Save(dir) throws,
    // before writing any file, for anything else, and if the text table (GetItemUse) changed too.
    const std::optional<ItemUse::ItemUseData>& GetItemUseData() const;
    const std::string& GetItemUseDataError() const;
    // Replaces it, refusing (false, with error set) an entry ItemUse::Check refuses
    bool SetItemUseData(const ItemUse::ItemUseData& data, std::string* error = nullptr);
    // As the archive's files (ItemUse::AllToYaml), and back (ItemUse::AllFromYaml: strict)
    std::map<std::string, std::string> GetItemUseYaml(const ItemUse::Names& names) const;
    bool ApplyItemUseYaml(const std::map<std::string, std::string>& files, const ItemUse::RoomNames& rooms, std::string* error = nullptr);

    // The cutscenes (cutscenes/CutsceneNNN.yaml, cutscenes/helpers.yaml), read from the cutscene
    // module's code by statement templates (Cutscenes::ReadRom, CutsceneCode.h; from a disassembly,
    // the same templates over its three files, the build's options deciding its "if" code). None
    // if it couldn't be read (GetCutsceneDataError says why); the rest of the project loads
    // regardless. A ROM takes new values only (Cutscenes::EncodeRom): RefreshPendingWrites throws,
    // saying why, for anything else. A disassembly takes the same (Cutscenes::WriteAsm, spliced
    // into the text): Save(dir) throws, before writing any file, for anything else, and if the
    // cutscene actions' text (GetCutsceneActions) changed too.
    const std::optional<Cutscenes::CutsceneSet>& GetCutsceneData() const;
    const std::string& GetCutsceneDataError() const;
    // Replaces it, refusing (false, with error set) a set Cutscenes::Check refuses
    bool SetCutsceneData(const Cutscenes::CutsceneSet& data, std::string* error = nullptr);

    // The dialogue scripts (dialogue/*.yaml, strings/item_articles.yaml), read from the script
    // modules' code by shape (Dialogue::ReadRom, DialogueCode.h; from a disassembly, the same over
    // its files, the build's options deciding its "if" code). None if they couldn't be read
    // (GetDialogueDataError says why); the rest of the project loads regardless. Read only here:
    // the text model above (GetCharFuncs ...) owns these files' saving; Dialogue::EncodeRom and
    // Dialogue::WriteAsm write the data back.
    const std::optional<Dialogue::DialogueData>& GetDialogueData() const;
    const std::string& GetDialogueDataError() const;
    // As the archive's files (Dialogue::AllToYaml)
    std::map<std::string, std::string> GetDialogueYaml(const Dialogue::Names& names) const;

    bool HasItemArticles() const;
    uint8_t GetItemArticle(uint8_t item) const;
    void SetItemArticle(uint8_t item, uint8_t article);
protected:
    virtual void CommitAllChanges();
private:
    bool LoadAsmFilenames();
    void SetDefaultFilenames();
    bool CreateDirectoryStructure(const std::filesystem::path& dir);
    void InitCache();

    bool AsmLoadScript();
    bool AsmLoadScriptTables();
    bool AsmLoadScriptFunctions();
    bool AsmLoadCutsceneActions();
    bool AsmLoadTriggerActions();
    bool AsmLoadRoomActions();
    bool AsmLoadItemUse();
    bool AsmLoadItemArticles();

    bool AsmLoadConditions();
    bool AsmSaveConditions(const std::filesystem::path& dir);
    bool RomLoadConditions(const Rom& rom);
    bool RomPrepareInjectConditions(const Rom& rom);

    bool AsmLoadRoomActionList();
    bool AsmLoadItemUseData();
    bool AsmLoadCutsceneData();
    bool AsmLoadDialogueData();
    bool RomLoadDialogueData(const Rom& rom);
    bool RomLoadCutsceneData(const Rom& rom);
    bool RomPrepareInjectCutsceneData(const Rom& rom);
    bool CutsceneDataChanged() const;
    Cutscenes::AsmFiles ReadCutsceneAsmFiles() const;
    std::filesystem::path GetCutsceneHelpersFilename() const;
    bool RomLoadItemUseData(const Rom& rom);
    bool RomPrepareInjectItemUseData(const Rom& rom);
    bool ItemUseDataChanged() const;
    bool ItemUseTableChanged() const;
    ItemUse::AsmPaths GetItemUseAsmPaths() const;
    ItemUse::AsmFiles ReadItemUseAsmFiles() const;
    bool RomLoadRoomActionList(const Rom& rom);
    bool RomPrepareInjectRoomActionList(const Rom& rom);
    bool RoomActionListChanged() const;
    bool RoomActionTableChanged() const;

    bool RomLoadScript(const Rom& rom);
    bool RomLoadItemArticles(const Rom& rom);
    bool RomLoadShopTables(const Rom& rom);

    bool AsmSaveScript(const std::filesystem::path& dir);
    bool AsmSaveScriptTables(const std::filesystem::path& dir);
    bool AsmSaveScriptFunctions(const std::filesystem::path& dir);
    bool AsmSaveCutsceneActions(const std::filesystem::path& dir);
    bool AsmSaveTriggerActions(const std::filesystem::path& dir);
    bool AsmSaveRoomActions(const std::filesystem::path& dir);
    bool AsmSaveItemUse(const std::filesystem::path& dir);
    bool AsmSaveItemArticles(const std::filesystem::path& dir);

    bool RomPrepareInjectScript(const Rom& rom);
    bool RomPrepareInjectItemArticles(const Rom& rom);

    std::filesystem::path m_defines_filename;
    std::filesystem::path m_script_filename;
    std::filesystem::path m_cutscene_table_filename;
    std::filesystem::path m_char_table_filename;
    std::filesystem::path m_shop_table_filename;
    std::filesystem::path m_item_table_filename;

    std::filesystem::path m_char_funcs_filename;
    std::filesystem::path m_cutscene_funcs_filename;
    std::filesystem::path m_shop_funcs_filename;
    std::filesystem::path m_item_funcs_filename;
    std::filesystem::path m_flag_progress_filename;

    std::filesystem::path m_cutscene_actions_filename;
    std::filesystem::path m_cutscene_jumptable_filename;

    std::filesystem::path m_trigger_actions_filename;
    std::filesystem::path m_trigger_jumptable_filename;

    std::filesystem::path m_room_actions1_filename;
    std::filesystem::path m_room_actions2_filename;

    std::filesystem::path m_item_preuse_table_filename;
    std::filesystem::path m_item_postuse_table_filename;
    std::filesystem::path m_itemuse1_filename;
    std::filesystem::path m_itemuse2_filename;
    std::filesystem::path m_itempostuse_filename;

    std::filesystem::path m_item_articles_filename;
    std::filesystem::path m_item_found_article_table_filename;
    std::filesystem::path m_item_use_article_table_filename;

    std::map<std::string, std::string> m_defines;
    std::shared_ptr<Script> m_script;
    Script m_script_orig;
    uint16_t m_script_start;
    bool m_is_asm;

    std::shared_ptr<std::vector<ScriptTable::Action>> m_chartable;
    std::shared_ptr<std::vector<ScriptTable::Action>> m_chartable_orig;
    std::shared_ptr<std::vector<ScriptTable::Action>> m_cutscene_table;
    std::shared_ptr<std::vector<ScriptTable::Action>> m_cutscene_table_orig;
    std::shared_ptr<std::vector<ScriptTable::Shop>> m_shoptable;
    std::shared_ptr<std::vector<ScriptTable::Shop>> m_shoptable_orig;
    // Why a ROM's shop tables couldn't be read (RomLoadShopTables)
    std::string m_shop_tables_error;
    std::shared_ptr<std::vector<ScriptTable::Item>> m_itemtable;
    std::shared_ptr<std::vector<ScriptTable::Item>> m_itemtable_orig;

    std::shared_ptr<ScriptFunctionTable> m_charfuncs;
    std::shared_ptr<ScriptFunctionTable> m_charfuncs_orig;
    std::shared_ptr<ScriptFunctionTable> m_cutscenefuncs;
    std::shared_ptr<ScriptFunctionTable> m_cutscenefuncs_orig;
    std::shared_ptr<ScriptFunctionTable> m_shopfuncs;
    std::shared_ptr<ScriptFunctionTable> m_shopfuncs_orig;
    std::shared_ptr<ScriptFunctionTable> m_itemfuncs;
    std::shared_ptr<ScriptFunctionTable> m_itemfuncs_orig;
    std::shared_ptr<ScriptFunctionTable> m_flagprogress;
    std::shared_ptr<ScriptFunctionTable> m_flagprogress_orig;

    std::shared_ptr<AsmFunctionTable> m_cutscene_actions;
    std::shared_ptr<AsmFunctionTable> m_cutscene_actions_orig;

    std::shared_ptr<AsmFunctionTable> m_trigger_actions;
    std::shared_ptr<AsmFunctionTable> m_trigger_actions_orig;

    std::shared_ptr<RoomActionTable> m_room_actions;
    std::shared_ptr<RoomActionTable> m_room_actions_orig;

    std::shared_ptr<ItemUseTable> m_item_use;
    std::shared_ptr<ItemUseTable> m_item_use_orig;

    std::optional<Conditions::ConditionMap> m_conditions;
    std::optional<Conditions::ConditionMap> m_conditions_orig;
    std::string m_conditions_error;

    std::optional<RoomActions::RoomActionList> m_room_action_list;
    std::optional<RoomActions::RoomActionList> m_room_action_list_orig;
    std::string m_room_action_list_error;
    std::optional<ItemUse::ItemUseData> m_item_use_data;
    std::optional<ItemUse::ItemUseData> m_item_use_data_orig;
    std::string m_item_use_data_error;
    std::optional<Cutscenes::CutsceneSet> m_cutscene_data;
    std::optional<Cutscenes::CutsceneSet> m_cutscene_data_orig;
    std::string m_cutscene_data_error;
    std::optional<Dialogue::DialogueData> m_dialogue_data;
    std::string m_dialogue_data_error;
    std::optional<int64_t> m_big_tree_count;
    std::optional<int64_t> m_big_tree_count_target;

    std::optional<std::vector<uint8_t>> m_itemarticles;
    std::optional<std::vector<uint8_t>> m_itemarticles_orig;
    std::optional<std::vector<uint16_t>> m_itemfoundarticles;
    std::optional<std::vector<uint16_t>> m_itemfoundarticles_orig;
    std::optional<std::vector<uint16_t>> m_itemusearticles;
    std::optional<std::vector<uint16_t>> m_itemusearticles_orig;
};

} // namespace Landstalker

#endif // _SCRIPT_DATA_H_