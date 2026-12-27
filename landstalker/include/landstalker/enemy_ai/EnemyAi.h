#ifndef _ENEMY_AI_H_
#define _ENEMY_AI_H_

// The enemy AI bank's routines ported to Lua (entities/enemy_ai/<Module>.yaml and .lua): for each
// module (ai_common, the chase idioms the routines share, then each ported routine), its template
// (its code, generated from the disassembly by tools/gen_enemy_ai_templates.py: every byte and line
// as the stock code has them, with its values as holes), its values (the immediates the template
// names: box sizes, odds, behaviour scripts, poses, counts; never the code's structure: its state
// codes, bit numbers, masks and ccr operations), and its canonical Lua body, which the archive's
// <Module>.lua mirrors and the engine runs. The values are read from each release's code by the
// template (the AI bank is the same bytes in all six) and written back into its operands only; code
// that isn't the template's is refused, naming the routine, the address or line, and the first line
// that differs.

#include <landstalker/main/Rom.h>

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace Landstalker {
namespace EnemyAi {

// The API level the canonical bodies are written for: the engine's Lua API level that first ran
// them all. Each body's "-- ai_api: N" header is the level its own kit first came at (10, 11 for
// the fields behaviour_param and invulnerable, or 13 for the casters' and teleporters' kit:
// spawn_projectile, teleport_beside_player, set_position, calc_hitbox, position_blocked,
// set_facing, ai.load_sword_effect, ai.load_projectile_palette, and the writes of z and
// hitbox_z_end), or 14 for the bosses' (CB12A, CB12B: e:direction_to_player, e:rotation_pose, the
// pose and fall fields, layout_dirty, tile_source, spawn_projectile's handle), at most this.
constexpr int AI_API = 14;

// The modules, in the order the engine loads them: ai_common first
const std::vector<std::string>& Modules();
bool IsModule(const std::string& module);
// The disassembly's file holding a module's code
const std::string& File(const std::string& module);

// A value: its name in the params file ("pounce.outer.ahead": nested maps, by '.'), and what its
// operand can hold
struct Value
{
	std::string name;
	int64_t min = 0;
	int64_t max = 0;
};
// A module's values, in its code's order (throws std::out_of_range for an unknown module)
const std::vector<Value>& Schema(const std::string& module);

// A module's values, by name, in Schema's order
using Params = std::vector<std::pair<std::string, int64_t>>;

// The params file (entities/enemy_ai/<Module>.yaml): the values as nested maps, in Schema's order,
// e.g. Orc1's:
//   detect: {ahead: 0x60, behind: 0x20, side: 0x30}
//   pounce:
//     outer: {ahead: 0x50, behind: 0x50, side: 0x50}
//     ...
std::string ToYaml(const std::string& module, const Params& params);
// The values of a params file. Strict: every value of the schema once, each in its range, nothing
// else; throws std::runtime_error naming the key that isn't
Params FromYaml(const std::string& module, const std::string& yaml);

// The canonical body (entities/enemy_ai/<Module>.lua as liblandstalker writes it)
const std::string& CanonicalBody(const std::string& module);
// nullopt if text is the canonical body (line endings aside), else why not: "line 12 isn't the
// canonical body's (...)"
std::optional<std::string> CheckBody(const std::string& module, const std::string& text);

// The stock code's values (the AI bank is the same bytes in all six releases)
Params StockParams(const std::string& module);

// The values in a ROM's code. Throws std::runtime_error unless the code is the template's, naming
// the routine, the address and the first line that differs.
Params ReadRom(const Rom& rom, const std::string& module);
// The writes (address, bytes) that put values into a ROM's code: each operand whose value differs
// from orig's (all of them without orig), and nothing else. Throws as ReadRom, or if a value can't
// be held.
std::vector<std::pair<uint32_t, std::vector<uint8_t>>> EncodeRom(const Rom& rom, const std::string& module,
	const Params& values, const Params* orig = nullptr);
// The values in the module's code file (its lines), its operands' constants read with defines.
// Throws std::runtime_error unless the lines from the module's first label are the template's,
// naming the routine, the file's line and the first line that differs.
Params ReadAsm(const std::vector<std::string>& lines, const std::string& module, const std::map<std::string, std::string>& defines);
// Rewrites the operands whose values change (as constants of the template's prefix, when one has
// the value, else in hex), clearing those lines' comments. True if a line changed. Throws as ReadAsm.
bool WriteAsm(std::vector<std::string>& lines, const std::string& module, const Params& values,
	const std::map<std::string, std::string>& defines);
// The ROM's ranges the modules' code covers ([begin, end)), the same in every release
std::vector<std::pair<uint32_t, uint32_t>> CodeRanges();

} // namespace EnemyAi
} // namespace Landstalker

#endif // _ENEMY_AI_H_
