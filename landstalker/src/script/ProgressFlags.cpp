#include <landstalker/script/ProgressFlags.h>
#include <landstalker/main/ScriptData.h>
#include <yaml-cpp/yaml.h>

namespace Landstalker {

ProgressFlags::Flags ProgressFlags::GetFlags(ScriptFunctionTable& table)
{
    Flags flags;
    auto func = table.GetMapping("GetFlagProgress");
    if (!func)
    {
        return flags;
    }
    int quest = 0;
    for (const auto& statement : *func->statements)
    {
        if (const auto* mapping = std::get_if<Statements::ProgressFlagMapping>(&statement))
        {
            for (const auto& [progress, flag] : mapping->mapping)
            {
                if (!progress || quest >= QUEST_COUNT || (flag >= FLAG_COUNT && flag != NONE))
                    throw std::invalid_argument("Progress mapping outside the supported quest, progress or flag range");
                auto& list = flags[static_cast<uint8_t>(quest)];
                if (progress > list.size()) list.resize(progress, NONE);
                list[progress - 1] = flag;
            }
        }
        else if (const auto* code = std::get_if<Statements::CustomAsm>(&statement))
        {
            for (const auto& ins : code->instructions)
            {
                if (ins.mnemonic != "addq" || ins.operands.size() != 2) continue;
                const auto* reg = std::get_if<std::string>(&ins.operands[1]);
                const auto* inc = std::get_if<AsmFile::Immediate>(&ins.operands[0]);
                if (reg && *reg == "a0" && inc)
                {
                    if (inc->val < 1 || inc->val >= QUEST_COUNT - quest)
                        throw std::invalid_argument("Progress mapping exceeds the eight quest bytes");
                    quest += static_cast<int>(inc->val);
                }
            }
        }
    }
    return flags;
}

ScriptFunctionTable ProgressFlags::MakeAsm(const ProgressFlags::Flags& flags)
{
    ScriptFunctionTable table;
    ScriptFunction func("GetFlagProgress", { Statements::CustomAsm(
        {
            AsmFile::Instruction("move", AsmFile::Width::L, {"a0", "-(sp)"}),
            AsmFile::Instruction("lea", AsmFile::Width::NONE, {"(g_GameFlagProgress1).l", "a0"})
        }) });

    if (flags.empty() || flags.rbegin()->first >= QUEST_COUNT)
        throw std::invalid_argument("Expected quest IDs between 0 and 7");

    const int last_quest = flags.rbegin()->first;
    for (int quest = 0; quest <= last_quest; ++quest)
    {
        std::map<uint8_t, uint16_t, std::greater<uint8_t>> quest_flags;
        auto it = flags.find(static_cast<uint8_t>(quest));
        if (it != flags.end())
        {
            const auto& list = it->second;
            if (list.empty() || list.size() > MAX_PROGRESS)
                throw std::invalid_argument("Expected 1 to 255 progress steps per quest");
            for (std::size_t i = 0; i < list.size(); ++i)
            {
                if (list[i] >= FLAG_COUNT && list[i] != NONE)
                    throw std::invalid_argument("Expected a flag between 0 and 2047 or 0xFFFF");
                // Retain a trailing blank for editing and YAML. No record is emitted for it.
                if (list[i] != NONE || i + 1 == list.size())
                    quest_flags.emplace(static_cast<uint8_t>(i + 1), list[i]);
            }
        }
        func.statements->emplace_back(Statements::ProgressFlagMapping(std::move(quest_flags)));
        if (quest < last_quest)
        {
            func.statements->push_back(Statements::CustomAsm({AsmFile::Instruction("addq", AsmFile::Width::L, {AsmFile::Immediate(1), "a0"})}));
        }
    }
    func.statements->push_back(Statements::CustomAsm({ AsmFile::Instruction("movea", AsmFile::Width::L, {"(sp)+", "a0"}) }));
    func.statements->push_back(Statements::Rts());
    
    table.AddFunction(std::move(func));
    return table;
}

std::string ProgressFlags::ToYaml(ScriptFunctionTable& table)
{
    Flags flags(GetFlags(table));
    if (flags.empty()) throw std::invalid_argument("No progress flags to export");
    std::ostringstream ss;
    for (const auto& quest : flags)
    {
        ss << "- Quest: " << Hex(quest.first) << std::endl;
        ss << "  Flags: " << std::endl;
        for (std::size_t i = 0; i < quest.second.size(); ++i)
        {
            uint16_t flag = quest.second[i];
            ss << StrPrintf("  - 0x%04X   # %02d/%02d (%d%%) %s\n", static_cast<unsigned>(flag), static_cast<int>(i + 1), static_cast<int>(quest.second.size()),
                static_cast<int>(static_cast<double>((i + 1) * 100)/static_cast<double>(quest.second.size())),
                    flag == NONE ? "<NONE>" : wstr_to_utf8(ScriptData::GetFlagDisplayName(flag)).c_str());
        }
    }
    return ss.str();
}

ScriptFunctionTable ProgressFlags::FromYaml(const std::string& yaml)
{
    Flags flags;
    const auto documents = YAML::LoadAll(yaml);
    if (documents.size() != 1 || !documents.front().IsSequence() || !documents.front().size())
        throw std::invalid_argument("Expected a non-empty list of quests");
    for (const auto& entry : documents.front())
    {
        if (!entry.IsMap() || entry.size() != 2 || !entry["Quest"].IsScalar() || !entry["Flags"].IsSequence())
            throw std::invalid_argument("Each entry needs a Quest number and a Flags list");
        const auto quest = entry["Quest"].as<int>();
        if (quest < 0 || quest >= QUEST_COUNT || flags.count(static_cast<uint8_t>(quest)))
            throw std::invalid_argument("Quest IDs must be unique and between 0 and 7");
        const auto list = entry["Flags"];
        if (!list.size() || list.size() > MAX_PROGRESS)
            throw std::invalid_argument("Expected 1 to 255 progress steps per quest");
        auto& steps = flags[static_cast<uint8_t>(quest)];
        for (const auto& flag : list) steps.push_back(flag.as<uint16_t>());
    }
    return MakeAsm(flags);
}

} // namespace Landstalker
