#ifndef _BEHAVIOUR_YAML_CONVERTER_H_
#define _BEHAVIOUR_YAML_CONVERTER_H_

#include <landstalker/behaviours/Behaviours.h>
#include <string>
#include <vector>
#include <map>

namespace Landstalker {

// One behaviour script per YAML document:
//
//   Index: 216                 # script id, 0-1023
//   Name: "Walk to the door"   # display name (always quoted)
//   Script:                    # [] when empty
//   - SetTargetPosition:       # <Command #1>
//       X: 19                  # parameters by name, all required, no others
//       Y: 21
//   - MoveToTargetPosition     # <Command #2>   (commands without parameters are plain items)
//
// A script the game runs past (Behaviours::FallsThrough) gets a comment line above Script
// naming the script it runs on into. Comments are written, never read.
//
// Readers refuse, with an error naming the command number, more or fewer than one YAML
// document, unknown commands, keys or parameters, missing parameters, numbers that are not
// plain decimals (quoted, tagged, octal "010", hex, exponents), and out-of-range or inexact
// values (Behaviours::Validate).
class BehaviourYamlConverter
{
public:
    // Writes each script with its display name (Behaviours::GetDisplayName).
    static std::vector<std::string> AllToYaml(const Behaviours::ScriptMap& behaviours);
    // Throws std::runtime_error for an id outside 0-1023 or invalid commands.
    static std::string ToYaml(int id, const std::string& name, const std::vector<Behaviours::Command>& behaviour);
    // A document with only the Script key: a fragment of a script (e.g. one command). Its
    // GoToInstruction targets are checked only against 1-255, as they refer to the whole script.
    static std::string ToYaml(const std::vector<Behaviours::Command>& behaviour);

    // Returns scripts under their canonical names; display_names receives each Name. Refuses
    // a repeated Index and any id 0 .. Behaviours::MAX_SCRIPTS - 1 without a document; errors
    // name the document ("document N of M").
    static Behaviours::ScriptMap AllFromYaml(const std::vector<std::string>& yamls, std::map<int, std::string>& display_names);
    static std::vector<Behaviours::Command> FromYaml(const std::string& yaml, int& id, std::string& name);
    // A document with only the Script key (a fragment: see ToYaml above).
    static std::vector<Behaviours::Command> FromYaml(const std::string& yaml);
};

} // namespace Landstalker

#endif // _BEHAVIOUR_YAML_CONVERTER_H_
