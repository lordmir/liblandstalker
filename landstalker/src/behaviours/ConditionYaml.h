#ifndef _CONDITION_YAML_H_
#define _CONDITION_YAML_H_

#include <landstalker/behaviours/Conditions.h>

#include <yaml-cpp/yaml.h>

#include <cstdint>
#include <string>
#include <vector>

// The parts of the conditions' strict YAML reader and canonical writer (Conditions.cpp) that the
// room actions (rooms/RoomActions.h) share: their tests and actions are the conditions' vocabulary,
// in Context::ROOM_ACTION. Private to liblandstalker.
namespace Landstalker {
namespace Conditions {
namespace Detail {

// Each throws std::runtime_error naming where, the line and the key path, as FromYaml does
Test ReadTest(const YAML::Node& node, const std::string& where, const std::string& path, Context context);
std::vector<Action> ReadActions(const YAML::Node& node, const std::string& where, const std::string& path, Context context);
// The map's keys in order, refusing repeats and keys outside allowed (empty: any)
std::vector<std::string> Keys(const YAML::Node& node, const std::string& where, const std::string& path,
    const std::vector<std::string>& allowed, const std::string& what);
int64_t Int(const YAML::Node& node, const std::string& where, const std::string& path, int64_t minimum, int64_t maximum,
    const std::string& what);
bool Bool(const YAML::Node& node, const std::string& where, const std::string& path);
std::string Scalar(const YAML::Node& node, const std::string& where, const std::string& path, const std::string& what);
[[noreturn]] void Fail(const YAML::Node& node, const std::string& where, const std::string& path, const std::string& message);

// The canonical text: one action's lines (an if's are if: (its test in flow style where it fits),
// then: and else:), and a list's ("- ..." items)
std::vector<std::string> ActionLines(const Action& action, const Names& names);
std::vector<std::string> ActionListLines(const std::vector<Action>& actions, const Names& names);
// line + "  # " + the names that aren't empty, joined by ", "
std::string WithComment(const std::string& line, const std::vector<std::string>& names);
// 0x%0*X
std::string Hex(int64_t value, int digits);

// The normal form of a list of actions: each if's test normalised (Normalise), each set's fields in
// the Field order
std::vector<Action> Normalise(const std::vector<Action>& actions);
// Refuses flags (and items) past limits; where: the file, name: the part (an entry)
void Validate(const std::vector<Action>& actions, const Limits& limits, const std::string& where, const std::string& name);

} // namespace Detail
} // namespace Conditions
} // namespace Landstalker

#endif // _CONDITION_YAML_H_
