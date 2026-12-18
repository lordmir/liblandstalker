#include <landstalker/behaviours/BehaviourYamlConverter.h>
#include <landstalker/misc/Utils.h>
#include <landstalker/misc/Labels.h>
#include <yaml-cpp/yaml.h>

#include <algorithm>
#include <cstdio>
#include <charconv>
#include <cmath>
#include <iomanip>
#include <locale>
#include <numeric>
#include <optional>
#include <regex>
#include <set>
#include <sstream>
#include <stdexcept>

namespace Landstalker {

namespace {

using PT = Behaviours::ParamType;

// A label as a single-line comment.
std::string CommentText(const std::wstring& label)
{
    std::string s = wstr_to_utf8(label);
    std::replace_if(s.begin(), s.end(), [](char c) { return c == '\n' || c == '\r'; }, ' ');
    return s;
}

// Exact: values are validated multiples of 1/16, which need at most 4 decimals.
std::string FormatValue(const Behaviours::ParameterValue& v)
{
    if (std::holds_alternative<int>(v))
    {
        return std::to_string(std::get<int>(v));
    }
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.4f", std::get<double>(v) + 0.0);   // + 0.0: no "-0"
    std::string s(buf);
    s.erase(s.find_last_not_of('0') + 1);
    if (!s.empty() && s.back() == '.')
    {
        s.pop_back();
    }
    return s;
}

std::string ParamComment(Behaviours::CommandType cmd, const Behaviours::Parameter& param)
{
    const auto& [name, value, type] = param;
    const int iv = std::holds_alternative<int>(value) ? std::get<int>(value) : 0;
    std::optional<std::wstring> label;
    switch (type)
    {
    case PT::SOUND:
        label = Labels::Get(Labels::C_SOUNDS, iv);
        break;
    case PT::FLAG:
        label = Labels::Get(Labels::C_FLAGS, iv);
        break;
    case PT::LOW_CUTSCENE:
    case PT::HIGH_CUTSCENE:
        label = Labels::Get(Labels::C_CUTSCENE, iv);
        break;
    case PT::INPUT_SCRIPT:
        label = Labels::Get(Labels::C_INPUT_SCRIPT, iv);
        break;
    default:
        if (cmd == Behaviours::CommandType::WAIT_FOR_CONDITION)
        {
            label = Labels::Get(Labels::C_TRIGGER, iv);
        }
        break;
    }
    return label ? CommentText(*label) : std::string();
}

std::string Quoted(const std::string& s)
{
    YAML::Emitter e;
    e << YAML::DoubleQuoted << s;
    return e.c_str();
}

// A whole script checks goto targets against its own commands; a fragment (a Script-only
// document, e.g. one command the editor is moving) only against the 1-255 range, since its
// targets refer to the script it belongs to.
void ValidateScript(const std::vector<Behaviours::Command>& cmds, bool whole_script)
{
    for (std::size_t i = 0; i < cmds.size(); ++i)
    {
        try
        {
            Behaviours::Validate(cmds[i], whole_script ? static_cast<int>(cmds.size()) : -1);
        }
        catch (const std::exception& e)
        {
            throw std::runtime_error("#" + std::to_string(i + 1) + ": " + e.what());
        }
    }
}

// Exactly one document: YAML::Load would quietly drop any after a "---".
YAML::Node LoadDocument(const std::string& yaml)
{
    std::vector<YAML::Node> docs;
    try
    {
        docs = YAML::LoadAll(yaml);
    }
    catch (const YAML::Exception& e)
    {
        throw std::runtime_error(std::string("Behaviour YAML does not parse: ") + e.what());
    }
    if (docs.size() != 1)
    {
        throw std::runtime_error("Behaviour YAML must hold exactly one document (one script); it holds " +
            std::to_string(docs.size()));
    }
    return docs.front();
}

// Numbers are plain (unquoted, untagged) decimal scalars: no octal "010", hex, exponents or
// strings, which yaml-cpp's as<>() would otherwise accept or reinterpret.
const std::string& NumberText(const YAML::Node& node, const std::string& where)
{
    if (!node.IsScalar())
    {
        throw std::runtime_error(where + " must be a number");
    }
    if (node.Tag() != "?")
    {
        throw std::runtime_error(where + " \"" + node.Scalar() + "\" must be a plain number, not quoted or tagged");
    }
    return node.Scalar();
}

int ReadInteger(const YAML::Node& node, const std::string& where)
{
    static const std::regex INTEGER("-?(0|[1-9][0-9]*)");
    const std::string& text = NumberText(node, where);
    if (!std::regex_match(text, INTEGER))
    {
        throw std::runtime_error(where + " \"" + text + "\" is not an integer (decimal, without leading zeros)");
    }
    int value = 0;
    const auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (ec != std::errc() || end != text.data() + text.size())
    {
        throw std::runtime_error(where + " " + text + " is out of range");
    }
    return value;
}

double ReadDecimal(const YAML::Node& node, const std::string& where)
{
    static const std::regex DECIMAL("-?(0|[1-9][0-9]*)(\\.[0-9]+)?");
    const std::string& text = NumberText(node, where);
    if (!std::regex_match(text, DECIMAL))
    {
        throw std::runtime_error(where + " \"" + text + "\" is not a number (decimal, such as 19 or 19.0625)");
    }
    std::istringstream ss(text);
    ss.imbue(std::locale::classic());
    double value = 0;
    ss >> value;
    if (!ss || !std::isfinite(value))
    {
        throw std::runtime_error(where + " " + text + " is out of range");
    }
    return value + 0.0;   // -0 reads as 0
}

void CheckKeys(const YAML::Node& node, const std::set<std::string>& allowed)
{
    if (!node.IsMap())
    {
        throw std::runtime_error("Behaviour YAML must be a map with the keys " +
            std::accumulate(std::next(allowed.cbegin()), allowed.cend(), *allowed.cbegin(),
                [](std::string r, const std::string& k) { return std::move(r) + ", " + k; }));
    }
    std::set<std::string> seen;
    for (const auto& kv : node)
    {
        const std::string key = kv.first.IsScalar() ? kv.first.Scalar() : std::string("?");
        if (allowed.count(key) == 0)
        {
            throw std::runtime_error("Behaviour YAML: unknown key \"" + key + "\"");
        }
        if (!seen.insert(key).second)
        {
            throw std::runtime_error("Behaviour YAML: key \"" + key + "\" appears twice");
        }
    }
    for (const auto& key : allowed)
    {
        if (seen.count(key) == 0)
        {
            throw std::runtime_error("Behaviour YAML: missing key \"" + key + "\"");
        }
    }
}

Behaviours::ParameterValue ReadValue(const YAML::Node& node, PT type, const std::string& where)
{
    if (type == PT::COORDINATE || type == PT::LONG_COORDINATE)
    {
        return ReadDecimal(node, where);
    }
    return ReadInteger(node, where);
}

const Behaviours::CommandDefinition& CommandNamed(const std::string& name, const std::string& at)
{
    try
    {
        return Behaviours::GetCommandByName(name);
    }
    catch (const std::exception& e)
    {
        throw std::runtime_error(at + ": " + e.what());
    }
}

std::vector<Behaviours::Command> ReadScript(const YAML::Node& script, bool whole_script)
{
    if (!script.IsSequence())
    {
        throw std::runtime_error("Behaviour YAML: Script must be a list of commands ([] when empty)");
    }
    std::vector<Behaviours::Command> cmds;
    int cmd_index = 1;
    for (const auto& item : script)
    {
        const std::string at = "#" + std::to_string(cmd_index);
        if (item.IsScalar())
        {
            const auto& def = CommandNamed(item.Scalar(), at);
            if (!def.params.empty())
            {
                throw std::runtime_error(at + ": " + def.name + " needs parameters: " +
                    std::accumulate(std::next(def.params.cbegin()), def.params.cend(), def.params.front().first,
                        [](std::string r, const auto& p) { return std::move(r) + ", " + p.first; }));
            }
            cmds.push_back({ def.id, {} });
        }
        else if (item.IsMap() && item.size() == 1 && item.begin()->first.IsScalar())
        {
            const auto& def = CommandNamed(item.begin()->first.Scalar(), at);
            const YAML::Node params = item.begin()->second;
            if (def.params.empty())
            {
                throw std::runtime_error(at + ": " + def.name + " takes no parameters; write it as a plain list item");
            }
            if (!params.IsMap())
            {
                throw std::runtime_error(at + ": " + def.name + " parameters must be a map of name: value");
            }
            Behaviours::Command cmd{ def.id, {} };
            std::vector<bool> set(def.params.size(), false);
            for (const auto& p : def.params)
            {
                cmd.params.emplace_back(p.first, 0, p.second);
            }
            for (const auto& kv : params)
            {
                const std::string pname = kv.first.IsScalar() ? kv.first.Scalar() : std::string("?");
                const auto it = std::find_if(def.params.cbegin(), def.params.cend(), [&](const auto& p) { return p.first == pname; });
                if (it == def.params.cend())
                {
                    throw std::runtime_error(at + ": " + def.name + " has no parameter \"" + pname + "\"");
                }
                const auto index = static_cast<std::size_t>(std::distance(def.params.cbegin(), it));
                if (set[index])
                {
                    throw std::runtime_error(at + ": " + def.name + " parameter " + pname + " appears twice");
                }
                set[index] = true;
                std::get<1>(cmd.params[index]) = ReadValue(kv.second, it->second, at + ": " + def.name + " " + pname);
            }
            for (std::size_t i = 0; i < set.size(); ++i)
            {
                if (!set[i])
                {
                    throw std::runtime_error(at + ": " + def.name + " is missing parameter " + def.params[i].first);
                }
            }
            cmds.push_back(std::move(cmd));
        }
        else
        {
            throw std::runtime_error(at + ": a command must be a name, or a map of one name to its parameters");
        }
        ++cmd_index;
    }
    ValidateScript(cmds, whole_script);
    return cmds;
}

// The comment written above a whole script (id >= 0) the game runs past (Behaviours::FallsThrough).
std::string FallThroughComment(int id, const std::vector<Behaviours::Command>& behaviour)
{
    if (id < 0 || !Behaviours::FallsThrough(behaviour))
    {
        return "";
    }
    const std::string next = (id + 1 < Behaviours::MAX_SCRIPTS) ? Behaviours::GetScriptName(id + 1)
                                                                : std::string("the bytes after the behaviour table");
    if (behaviour.empty())
    {
        return "# Empty: the game runs " + next + " in its place.\n";
    }
    return "# No terminating command: after the last one the game runs on into " + next + ".\n";
}

std::string WriteScript(const std::vector<Behaviours::Command>& behaviour, bool whole_script, int id = -1)
{
    ValidateScript(behaviour, whole_script);
    std::ostringstream ss;
    ss << FallThroughComment(id, behaviour);
    if (behaviour.empty())
    {
        ss << "Script: []\n";
        return ss.str();
    }
    ss << "Script:\n";
    int line = 0;
    for (const auto& c : behaviour)
    {
        const auto& def = Behaviours::GetCommand(c.command);
        ss << "- " << std::setw(28) << std::left << (def.name + (c.params.empty() ? "" : ":"))
           << "  # <Command #" << ++line << ">\n";
        for (const auto& p : c.params)
        {
            const std::string value = FormatValue(std::get<1>(p));
            const std::string comment = ParamComment(c.command, p);
            ss << "    " << std::setw(16) << std::left << (std::get<0>(p) + ": ");
            if (comment.empty())
            {
                ss << value << "\n";
            }
            else
            {
                ss << std::setw(10) << std::left << value << "  # " << comment << "\n";
            }
        }
    }
    return ss.str();
}

} // namespace

std::string BehaviourYamlConverter::ToYaml(int id, const std::string& name, const std::vector<Behaviours::Command>& behaviour)
{
    const std::string script_name = Behaviours::GetScriptName(id);   // refuses ids outside 0-1023
    std::ostringstream ss;
    ss << "Index: " << std::dec << id << "\n";
    ss << "Name: " << Quoted(name) << "\n";
    try
    {
        ss << WriteScript(behaviour, true, id);
    }
    catch (const std::exception& e)
    {
        throw std::runtime_error(script_name + " " + e.what());
    }
    return ss.str();
}

std::string BehaviourYamlConverter::ToYaml(const std::vector<Behaviours::Command>& behaviour)
{
    return WriteScript(behaviour, false);
}

std::vector<Behaviours::Command> BehaviourYamlConverter::FromYaml(const std::string& yaml, int& id, std::string& name)
{
    const YAML::Node node = LoadDocument(yaml);
    CheckKeys(node, { "Index", "Name", "Script" });
    const std::string index_range = "an integer 0-" + std::to_string(Behaviours::MAX_SCRIPTS - 1);
    const int read_id = ReadInteger(node["Index"], "Behaviour YAML: Index (" + index_range + ")");
    if (read_id < 0 || read_id >= Behaviours::MAX_SCRIPTS)
    {
        throw std::runtime_error("Behaviour YAML: Index " + std::to_string(read_id) + " must be " + index_range);
    }
    const YAML::Node name_node = node["Name"];
    if (!name_node.IsScalar())
    {
        throw std::runtime_error("Behaviour YAML (Index " + std::to_string(read_id) + "): Name must be a string");
    }
    std::vector<Behaviours::Command> cmds;
    try
    {
        cmds = ReadScript(node["Script"], true);
    }
    catch (const std::exception& e)
    {
        throw std::runtime_error(Behaviours::GetScriptName(read_id) + " " + e.what());
    }
    id = read_id;
    name = name_node.Scalar();
    return cmds;
}

std::vector<Behaviours::Command> BehaviourYamlConverter::FromYaml(const std::string& yaml)
{
    const YAML::Node node = LoadDocument(yaml);
    CheckKeys(node, { "Script" });
    return ReadScript(node["Script"], false);
}

Behaviours::ScriptMap BehaviourYamlConverter::AllFromYaml(const std::vector<std::string>& yamls, std::map<int, std::string>& display_names)
{
    Behaviours::ScriptMap behaviours;
    std::map<int, std::string> names;
    for (std::size_t i = 0; i < yamls.size(); ++i)
    {
        int id = 0;
        std::string name;
        std::vector<Behaviours::Command> cmds;
        try
        {
            cmds = FromYaml(yamls[i], id, name);
        }
        catch (const std::exception& e)
        {
            throw std::runtime_error("Behaviour YAML document " + std::to_string(i + 1) + " of " +
                std::to_string(yamls.size()) + ": " + e.what());
        }
        if (!behaviours.emplace(id, std::make_pair(Behaviours::GetScriptName(id), std::move(cmds))).second)
        {
            throw std::runtime_error("Behaviour YAML: Index " + std::to_string(id) + " appears in more than one document (\"" +
                names.at(id) + "\" and \"" + name + "\")");
        }
        names.emplace(id, name);
    }
    for (int id = 0; id < Behaviours::MAX_SCRIPTS; ++id)
    {
        if (behaviours.count(id) == 0)
        {
            throw std::runtime_error("Behaviour YAML: Index " + std::to_string(id) + " is missing (the game has exactly " +
                std::to_string(Behaviours::MAX_SCRIPTS) + " scripts, ids 0-" + std::to_string(Behaviours::MAX_SCRIPTS - 1) + ")");
        }
    }
    display_names = std::move(names);
    return behaviours;
}

std::vector<std::string> BehaviourYamlConverter::AllToYaml(const Behaviours::ScriptMap& behaviours)
{
    std::vector<std::string> behaviours_yaml;
    for (const auto& b : behaviours)
    {
        behaviours_yaml.push_back(ToYaml(b.first, wstr_to_utf8(Behaviours::GetDisplayName(b.first)), b.second.second));
    }
    return behaviours_yaml;
}

} // namespace Landstalker
