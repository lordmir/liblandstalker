#include <landstalker/src/audio/YamlRead.h>

#include <stdexcept>

namespace Landstalker {

int ReadYamlInt(const YAML::Node& node, const std::string& context, int min, int max)
{
	try
	{
		const int value = node.as<int>();
		if (value < min || value > max)
		{
			throw std::runtime_error(context + ": value " + std::to_string(value) + " out of range");
		}
		return value;
	}
	catch (const YAML::Exception& e)
	{
		throw std::runtime_error(context + ": " + e.what());
	}
}

} // namespace Landstalker
