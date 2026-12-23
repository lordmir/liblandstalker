#ifndef _YAML_READ_H_
#define _YAML_READ_H_

#include <string>

#include <yaml-cpp/yaml.h>

namespace Landstalker {

// Reads a scalar int field, rethrowing yaml-cpp's error (or an out-of-range value) as a
// std::runtime_error prefixed with `context` - the shared field reader for the audio YAML codecs.
int ReadYamlInt(const YAML::Node& node, const std::string& context, int min, int max);

} // namespace Landstalker

#endif // _YAML_READ_H_
