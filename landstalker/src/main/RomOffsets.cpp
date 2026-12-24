#include <landstalker/main/RomOffsets.h>
#include <landstalker/main/RomLabels.h>
#include <landstalker/misc/Utils.h>

namespace Landstalker {
using namespace RomLabels;

std::optional<std::string> RomOffsets::GetRegionName(Region region)
{
	const auto& offsets = GetInstance();
	auto it = offsets.REGION_NAMES.find(region);
	if (it != offsets.REGION_NAMES.end())
	{
		return it->second;
	}
	return std::nullopt;
}

std::optional<RomOffsets::Region> RomOffsets::GetRegionFromReleaseDate(const std::string& release_date)
{
	const auto& offsets = GetInstance();
	auto it = offsets.RELEASE_BUILD_DATE.find(release_date);
	if (it != offsets.RELEASE_BUILD_DATE.end())
	{
		return it->second;
	}
	return std::nullopt;
}

std::optional<uint32_t> RomOffsets::GetAddress(const std::string& label, std::optional<Region> region)
{
	const auto& offsets = GetInstance();
	if(region == std::nullopt)
	{
		region = Region::US;
	}
	auto addr_it = offsets.ADDRESS.find(std::string(label));
	if (addr_it != offsets.ADDRESS.end())
	{
		auto region_it = addr_it->second.find(*region);
		if (region_it != addr_it->second.end())
		{
			return region_it->second;
		}
	}
	return std::nullopt;
}

std::optional<RomOffsets::Section> RomOffsets::GetSection(const std::string& label, std::optional<Region> region)
{
	const auto& offsets = GetInstance();
	if(region == std::nullopt)
	{
		region = Region::US;
	}
	auto sec_it = offsets.SECTION.find(std::string(label));
	if (sec_it != offsets.SECTION.end())
	{
		auto region_it = sec_it->second.find(*region);
		if (region_it != sec_it->second.end())
		{
			return region_it->second;
		}
	}
	return std::nullopt;
}

bool RomOffsets::SectionExists(const std::string &label)
{
	const auto& offsets = GetInstance();
	auto sec_it = offsets.SECTION.find(label);
	return sec_it != offsets.SECTION.end();
}

bool RomOffsets::AddressExists(const std::string &label)
{
	const auto& offsets = GetInstance();
	auto addr_it = offsets.ADDRESS.find(label);
	return addr_it != offsets.ADDRESS.end();
}

RomOffsets::RomOffsets()
	: REGION_NAMES
	  ({
			{Region::JP,      "Japanese"},
			{Region::US,      "USA"     },
			{Region::UK,      "UK"      },
			{Region::FR,      "French"  },
			{Region::DE,      "German"  },
			{Region::US_BETA, "USA Beta"}
	  }),
	  RELEASE_BUILD_DATE
	  ({
			{"92/09/18 14:30", Region::JP},
			{"93/07/13 20:03", Region::US},
			{"93/07/15 18:08", Region::UK},
			{"93/11/05 13:22", Region::FR},
			{"93/11/05 13:58", Region::DE},
			{"93/02/24 11:55", Region::US_BETA}
	  }),
	  ADDRESS
	  ({
		{ Sprites::POINTER,                        {{Region::JP, 0x120000}, {Region::US, 0x120000}, {Region::UK, 0x120000}, {Region::FR, 0x120000}, {Region::DE, 0x120000}, {Region::US_BETA, 0x120000}}},
		{ Sprites::SPRITE_VISIBILITY_FLAGS,        {{Region::JP, 0x01A35E}, {Region::US, 0x01A382}, {Region::UK, 0x01A382}, {Region::FR, 0x01A376}, {Region::DE, 0x01A37C}, {Region::US_BETA, 0x01A35E}}},
		{ Sprites::ONE_TIME_EVENT_FLAGS,           {{Region::JP, 0x01A3B4}, {Region::US, 0x01A3D8}, {Region::UK, 0x01A3D8}, {Region::FR, 0x01A3CC}, {Region::DE, 0x01A3D2}, {Region::US_BETA, 0x01A3B4}}},
		{ Sprites::ROOM_CLEAR_FLAGS,               {{Region::JP, 0x01A428}, {Region::US, 0x01A44C}, {Region::UK, 0x01A44C}, {Region::FR, 0x01A440}, {Region::DE, 0x01A446}, {Region::US_BETA, 0x01A428}}},
		{ Sprites::LOCKED_DOOR_SPRITE_FLAGS,       {{Region::JP, 0x01A422}, {Region::US, 0x01A446}, {Region::UK, 0x01A446}, {Region::FR, 0x01A43A}, {Region::DE, 0x01A440}, {Region::US_BETA, 0x01A422}}},
		{ Sprites::LOCKED_DOOR_SPRITE_FLAGS_LEA2,  {{Region::JP, 0x01A476}, {Region::US, 0x01A4A4}, {Region::UK, 0x01A4A4}, {Region::FR, 0x01A498}, {Region::DE, 0x01A49E}, {Region::US_BETA, 0x01A476}}},
		{ Sprites::LOCKED_DOOR_SPRITE_FLAGS_LEA3,  {{Region::JP, 0x01A48E}, {Region::US, 0x01A4BC}, {Region::UK, 0x01A4BC}, {Region::FR, 0x01A4B0}, {Region::DE, 0x01A4B6}, {Region::US_BETA, 0x01A48E}}},
		{ Sprites::PERMANENT_SWITCH_FLAGS,         {{Region::JP, 0x01A43E}, {Region::US, 0x01A46C}, {Region::UK, 0x01A46C}, {Region::FR, 0x01A460}, {Region::DE, 0x01A466}, {Region::US_BETA, 0x01A43E}}},
		{ Sprites::SACRED_TREE_FLAGS,              {{Region::JP, 0x01A4E2}, {Region::US, 0x01A510}, {Region::UK, 0x01A510}, {Region::FR, 0x01A504}, {Region::DE, 0x01A50A}, {Region::US_BETA, 0x01A4E2}}},
		{ Sprites::SACRED_TREE_FLAGS_LEA2,         {{Region::JP, 0x01A55E}, {Region::US, 0x01A58C}, {Region::UK, 0x01A58C}, {Region::FR, 0x01A580}, {Region::DE, 0x01A586}, {Region::US_BETA, 0x01A55E}}},
		{ Sprites::SPRITE_GFX_IDX_LOOKUP,          {{Region::JP, 0x0196F2}, {Region::US, 0x019716}, {Region::UK, 0x019716}, {Region::FR, 0x01970A}, {Region::DE, 0x019710}, {Region::US_BETA, 0x0196F2}}},
		{ Sprites::SPRITE_DIMENSIONS_LOOKUP,       {{Region::JP, 0x0197F8}, {Region::US, 0x01981C}, {Region::UK, 0x01981C}, {Region::FR, 0x019810}, {Region::DE, 0x019816}, {Region::US_BETA, 0x0197F8}}},
		{ Sprites::ROOM_SPRITE_TABLE_OFFSETS,      {{Region::JP, 0x019516}, {Region::US, 0x01953A}, {Region::UK, 0x01953A}, {Region::FR, 0x01952E}, {Region::DE, 0x019534}, {Region::US_BETA, 0x019516}}},
		{ Sprites::ENEMY_STATS,                    {{Region::JP, 0x019940}, {Region::US, 0x019964}, {Region::UK, 0x019964}, {Region::FR, 0x019958}, {Region::DE, 0x01995E}, {Region::US_BETA, 0x019940}}},
		{ Sprites::ROOM_SPRITE_TABLE,              {{Region::JP, 0x019542}, {Region::US, 0x019566}, {Region::UK, 0x019566}, {Region::FR, 0x01955A}, {Region::DE, 0x019560}, {Region::US_BETA, 0x019542}}},
		{ Sprites::ITEM_PROPERTIES,                {{Region::JP, 0x02A094}, {Region::US, 0x0292FC}, {Region::UK, 0x0292FC}, {Region::FR, 0x028EE2}, {Region::DE, 0x028BC8}, {Region::US_BETA, 0x0291EE}}},
		{ Sprites::SPRITE_BEHAVIOUR_OFFSETS,       {{Region::JP, 0x09B02C}, {Region::US, 0x09B02C}, {Region::UK, 0x09B02C}, {Region::FR, 0x09B02C}, {Region::DE, 0x09B02C}, {Region::US_BETA, 0x09B02C}}},
		{ Sprites::SPRITE_BEHAVIOUR_TABLE,         {{Region::JP, 0x09B044}, {Region::US, 0x09B044}, {Region::UK, 0x09B044}, {Region::FR, 0x09B044}, {Region::DE, 0x09B044}, {Region::US_BETA, 0x09B044}}},
		{ Sprites::SPRITE_ANIM_FLAGS_LOOKUP,       {{Region::JP, 0x0107BC}, {Region::US, 0x0107BC}, {Region::UK, 0x0107BC}, {Region::FR, 0x0107BC}, {Region::DE, 0x0107BC}, {Region::US_BETA, 0x0107BC}}},
		// InitialiseSprites: the operands holding the entity spawn rules. The addq and lsr counts sit in the
		// opcode word itself, so those labels name the instruction; SpeedLUT is the table.
		{ Sprites::SPAWN_SPEED_TABLE,            {{Region::JP, 0x0195CC}, {Region::US, 0x0195F0}, {Region::UK, 0x0195F0}, {Region::FR, 0x0195E4}, {Region::DE, 0x0195EA}, {Region::US_BETA, 0x0195CC}}},
		{ Sprites::SPAWN_FIRST_ITEM_CHECK,       {{Region::JP, 0x01960E}, {Region::US, 0x019632}, {Region::UK, 0x019632}, {Region::FR, 0x019626}, {Region::DE, 0x01962C}, {Region::US_BETA, 0x01960E}}},
		{ Sprites::SPAWN_FIRST_ITEM_SUBTRACT,    {{Region::JP, 0x01961A}, {Region::US, 0x01963E}, {Region::UK, 0x01963E}, {Region::FR, 0x019632}, {Region::DE, 0x019638}, {Region::US_BETA, 0x01961A}}},
		{ Sprites::SPAWN_ITEM_FRAME_MASK,        {{Region::JP, 0x0196BA}, {Region::US, 0x0196DE}, {Region::UK, 0x0196DE}, {Region::FR, 0x0196D2}, {Region::DE, 0x0196D8}, {Region::US_BETA, 0x0196BA}}},
		{ Sprites::SPAWN_ITEM_ANIM_MASK,         {{Region::JP, 0x0196C6}, {Region::US, 0x0196EA}, {Region::UK, 0x0196EA}, {Region::FR, 0x0196DE}, {Region::DE, 0x0196E4}, {Region::US_BETA, 0x0196C6}}},
		{ Sprites::SPAWN_ITEM_ANIM_SHIFT,        {{Region::JP, 0x0196C8}, {Region::US, 0x0196EC}, {Region::UK, 0x0196EC}, {Region::FR, 0x0196E0}, {Region::DE, 0x0196E6}, {Region::US_BETA, 0x0196C8}}},
		{ Sprites::SPAWN_ITEM_SPRITE,            {{Region::JP, 0x0196D2}, {Region::US, 0x0196F6}, {Region::UK, 0x0196F6}, {Region::FR, 0x0196EA}, {Region::DE, 0x0196F0}, {Region::US_BETA, 0x0196D2}}},
		{ Sprites::SPAWN_CHEST_SPRITE,           {{Region::JP, 0x019720}, {Region::US, 0x019744}, {Region::UK, 0x019744}, {Region::FR, 0x019738}, {Region::DE, 0x01973E}, {Region::US_BETA, 0x019720}}},
		{ Sprites::SPAWN_CHEST_OPENED_FRAME,     {{Region::JP, 0x01975C}, {Region::US, 0x019780}, {Region::UK, 0x019780}, {Region::FR, 0x019774}, {Region::DE, 0x01977A}, {Region::US_BETA, 0x01975C}}},
		{ Sprites::SPAWN_CHEST_OPENED_SIZE,      {{Region::JP, 0x019762}, {Region::US, 0x019786}, {Region::UK, 0x019786}, {Region::FR, 0x01977A}, {Region::DE, 0x019780}, {Region::US_BETA, 0x019762}}},
		{ Sprites::SPAWN_CHEST_OPENED_HEIGHT,    {{Region::JP, 0x019766}, {Region::US, 0x01978A}, {Region::UK, 0x01978A}, {Region::FR, 0x01977E}, {Region::DE, 0x019784}, {Region::US_BETA, 0x019766}}},
		{ Sprites::SPAWN_ANIM_FLAGS_CHECK,       {{Region::JP, 0x019794}, {Region::US, 0x0197B8}, {Region::UK, 0x0197B8}, {Region::FR, 0x0197AC}, {Region::DE, 0x0197B2}, {Region::US_BETA, 0x019794}}},
		{ Sprites::SPAWN_ANIM_FLAGS_OFFSET,      {{Region::JP, 0x01979A}, {Region::US, 0x0197BE}, {Region::UK, 0x0197BE}, {Region::FR, 0x0197B2}, {Region::DE, 0x0197B8}, {Region::US_BETA, 0x01979A}}},
		{ Sprites::SPAWN_MIMIC_SPRITE,           {{Region::JP, 0x01979E}, {Region::US, 0x0197C2}, {Region::UK, 0x0197C2}, {Region::FR, 0x0197B6}, {Region::DE, 0x0197BC}, {Region::US_BETA, 0x01979E}}},
		{ Sprites::SPAWN_AMBUSH_ANIM,            {{Region::JP, 0x0197AA}, {Region::US, 0x0197CE}, {Region::UK, 0x0197CE}, {Region::FR, 0x0197C2}, {Region::DE, 0x0197C8}, {Region::US_BETA, 0x0197AA}}},
		{ Sprites::SPAWN_MUSHROOM_SPRITE,        {{Region::JP, 0x0197BE}, {Region::US, 0x0197E2}, {Region::UK, 0x0197E2}, {Region::FR, 0x0197D6}, {Region::DE, 0x0197DC}, {Region::US_BETA, 0x0197BE}}},
		{ Sprites::SPAWN_MUSHROOM_FRAME,         {{Region::JP, 0x0197C6}, {Region::US, 0x0197EA}, {Region::UK, 0x0197EA}, {Region::FR, 0x0197DE}, {Region::DE, 0x0197E4}, {Region::US_BETA, 0x0197C6}}},
		{ Sprites::SPAWN_WIDE_MIN_SIZE,          {{Region::JP, 0x019822}, {Region::US, 0x019846}, {Region::UK, 0x019846}, {Region::FR, 0x01983A}, {Region::DE, 0x019840}, {Region::US_BETA, 0x019822}}},
		{ Sprites::SPAWN_WIDE_OFFSET_X,          {{Region::JP, 0x019826}, {Region::US, 0x01984A}, {Region::UK, 0x01984A}, {Region::FR, 0x01983E}, {Region::DE, 0x019844}, {Region::US_BETA, 0x019826}}},
		{ Sprites::SPAWN_WIDE_OFFSET_Y,          {{Region::JP, 0x01983A}, {Region::US, 0x01985E}, {Region::UK, 0x01985E}, {Region::FR, 0x019852}, {Region::DE, 0x019858}, {Region::US_BETA, 0x01983A}}},
		{ Sprites::SPAWN_GHOST_SPRITE,           {{Region::JP, 0x0198AC}, {Region::US, 0x0198D0}, {Region::UK, 0x0198D0}, {Region::FR, 0x0198C4}, {Region::DE, 0x0198CA}, {Region::US_BETA, 0x0198AC}}},
		{ Sprites::SPAWN_GHOST_ANIM,             {{Region::JP, 0x0198B4}, {Region::US, 0x0198D8}, {Region::UK, 0x0198D8}, {Region::FR, 0x0198CC}, {Region::DE, 0x0198D2}, {Region::US_BETA, 0x0198B4}}},
		{ Sprites::SPAWN_ITEM_BEHAVIOUR,         {{Region::JP, 0x0196B0}, {Region::US, 0x0196D4}, {Region::UK, 0x0196D4}, {Region::FR, 0x0196C8}, {Region::DE, 0x0196CE}, {Region::US_BETA, 0x0196B0}}},
		{ Sprites::SPAWN_STAGGER_BEHAVIOUR,      {{Region::JP, 0x0198F2}, {Region::US, 0x019916}, {Region::UK, 0x019916}, {Region::FR, 0x01990A}, {Region::DE, 0x019910}, {Region::US_BETA, 0x0198F2}}},
		{ Sprites::SPAWN_STAGGER_STEP,           {{Region::JP, 0x019900}, {Region::US, 0x019924}, {Region::UK, 0x019924}, {Region::FR, 0x019918}, {Region::DE, 0x01991E}, {Region::US_BETA, 0x019900}}},
		{ Sprites::SPAWN_STAGGER_MASK,           {{Region::JP, 0x019908}, {Region::US, 0x01992C}, {Region::UK, 0x01992C}, {Region::FR, 0x019920}, {Region::DE, 0x019926}, {Region::US_BETA, 0x019908}}},
		// InitialiseSprites' Life Stock and item limit tests (a code shape, from cmpi.b #ITM_LIFESTOCK,d0)
		{ Sprites::ENEMY_AI_TABLE,               {{Region::JP, 0x1A8418}, {Region::US, 0x1A8418}, {Region::UK, 0x1A8418}, {Region::FR, 0x1A8418}, {Region::DE, 0x1A8418}, {Region::US_BETA, 0x1A8418}}},
		// GetEnemyStats: the item drop chance table (ItemDropProbabilityLookup), eight words.
		{ Sprites::SPAWN_ITEM_DROP_CHANCES,      {{Region::JP, 0x0199B2}, {Region::US, 0x0199D6}, {Region::UK, 0x0199D6}, {Region::FR, 0x0199CA}, {Region::DE, 0x0199D0}, {Region::US_BETA, 0x0199B2}}},
		// The physics rules (SpriteData::GetPhysicsRules). InitPlayerForRoom's size and height operands;
		// ProcessGravity's FallAcceleration read (the instruction); CalcSpriteHitbox's flat-top sprite
		// operand; CollisionDetectNonHostile's _cnHostile and the player's _neCollide, _seCollide,
		// _swCollide and _nwCollide (the code, whose shape tells the FIX_COLL_1 and FIX_COLL_2 builds).
		{ Sprites::PHYS_PLAYER_SIZE,             {{Region::JP, 0x002A88}, {Region::US, 0x002A8E}, {Region::UK, 0x002A8E}, {Region::FR, 0x002A8E}, {Region::DE, 0x002A8E}, {Region::US_BETA, 0x002A88}}},
		{ Sprites::PHYS_PLAYER_HEIGHT,           {{Region::JP, 0x002A8C}, {Region::US, 0x002A92}, {Region::UK, 0x002A92}, {Region::FR, 0x002A92}, {Region::DE, 0x002A92}, {Region::US_BETA, 0x002A8C}}},
		{ Sprites::PHYS_FALL_ACCEL_LOAD,         {{Region::JP, 0x003280}, {Region::US, 0x003294}, {Region::UK, 0x003294}, {Region::FR, 0x003294}, {Region::DE, 0x003294}, {Region::US_BETA, 0x00328E}}},
		{ Sprites::PHYS_FLAT_TOP_CMP,            {{Region::JP, 0x019AF0}, {Region::US, 0x019B14}, {Region::UK, 0x019B14}, {Region::FR, 0x019B08}, {Region::DE, 0x019B0E}, {Region::US_BETA, 0x019AF0}}},
		{ Sprites::PHYS_NON_HOSTILE_HOSTILE,     {{Region::JP, 0x0030B6}, {Region::US, 0x0030BC}, {Region::UK, 0x0030BC}, {Region::FR, 0x0030BC}, {Region::DE, 0x0030BC}, {Region::US_BETA, 0x0030B6}}},
		{ Sprites::PHYS_COLLIDE_NE,              {{Region::JP, 0x001B48}, {Region::US, 0x001B4E}, {Region::UK, 0x001B4E}, {Region::FR, 0x001B4E}, {Region::DE, 0x001B4E}, {Region::US_BETA, 0x001B48}}},
		{ Sprites::PHYS_COLLIDE_SE,              {{Region::JP, 0x001CE0}, {Region::US, 0x001CE6}, {Region::UK, 0x001CE6}, {Region::FR, 0x001CE6}, {Region::DE, 0x001CE6}, {Region::US_BETA, 0x001CE0}}},
		{ Sprites::PHYS_COLLIDE_SW,              {{Region::JP, 0x001E62}, {Region::US, 0x001E68}, {Region::UK, 0x001E68}, {Region::FR, 0x001E68}, {Region::DE, 0x001E68}, {Region::US_BETA, 0x001E62}}},
		{ Sprites::PHYS_COLLIDE_NW,              {{Region::JP, 0x002068}, {Region::US, 0x00206E}, {Region::UK, 0x00206E}, {Region::FR, 0x00206E}, {Region::DE, 0x00206E}, {Region::US_BETA, 0x002068}}},
		{ Sprites::EQUIP_FIRST_BREASTPLATE,     {{Region::JP, 0x00769C}, {Region::US, 0x0076F6}, {Region::UK, 0x0076F6}, {Region::FR, 0x0076F6}, {Region::DE, 0x007700}, {Region::US_BETA, 0x0076AA}}},
		{ Sprites::PALETTE_LUT,                    {{Region::JP, 0x1A4468}, {Region::US, 0x1A4468}, {Region::UK, 0x1A4468}, {Region::FR, 0x1A4468}, {Region::DE, 0x1A4468}, {Region::US_BETA, 0x1A4468}}},
		{ Sprites::PALETTE_HI_DATA,                {{Region::JP, 0x1A44AE}, {Region::US, 0x1A44AE}, {Region::UK, 0x1A44AE}, {Region::FR, 0x1A44AE}, {Region::DE, 0x1A44AE}, {Region::US_BETA, 0x1A44AE}}},
		{ Sprites::PALETTE_LO_DATA,                {{Region::JP, 0x1A4498}, {Region::US, 0x1A4498}, {Region::UK, 0x1A4498}, {Region::FR, 0x1A4498}, {Region::DE, 0x1A4498}, {Region::US_BETA, 0x1A4498}}},
		{ Sprites::PALETTE_LO_LEA,                 {{Region::JP, 0x1A44C4}, {Region::US, 0x1A44C4}, {Region::UK, 0x1A44C4}, {Region::FR, 0x1A44C4}, {Region::DE, 0x1A44C4}, {Region::US_BETA, 0x1A44C4}}},
		{ Sprites::PALETTE_PROJECTILE_1_MOVEW1,    {{Region::JP, 0x1AC404}, {Region::US, 0x1AC404}, {Region::UK, 0x1AC404}, {Region::FR, 0x1AC404}, {Region::DE, 0x1AC404}, {Region::US_BETA, 0x1AC404}}},
		{ Sprites::PALETTE_PROJECTILE_1_MOVEW2,    {{Region::JP, 0x1AC41A}, {Region::US, 0x1AC41A}, {Region::UK, 0x1AC41A}, {Region::FR, 0x1AC41A}, {Region::DE, 0x1AC41A}, {Region::US_BETA, 0x1AC41A}}},
		{ Sprites::PALETTE_PROJECTILE_1_MOVEW3,    {{Region::JP, 0x1AC43A}, {Region::US, 0x1AC43A}, {Region::UK, 0x1AC43A}, {Region::FR, 0x1AC43A}, {Region::DE, 0x1AC43A}, {Region::US_BETA, 0x1AC43A}}},
		{ Sprites::PALETTE_PROJECTILE_1_MOVEW4,    {{Region::JP, 0x1AC450}, {Region::US, 0x1AC450}, {Region::UK, 0x1AC450}, {Region::FR, 0x1AC450}, {Region::DE, 0x1AC450}, {Region::US_BETA, 0x1AC450}}},
		{ Sprites::PALETTE_PROJECTILE_2_MOVEW1,    {{Region::JP, 0x1AF590}, {Region::US, 0x1AF590}, {Region::UK, 0x1AF590}, {Region::FR, 0x1AF590}, {Region::DE, 0x1AF590}, {Region::US_BETA, 0x1AF590}}},
		{ Sprites::PALETTE_PROJECTILE_2_MOVEW2,    {{Region::JP, 0x1AF5A8}, {Region::US, 0x1AF5A8}, {Region::UK, 0x1AF5A8}, {Region::FR, 0x1AF5A8}, {Region::DE, 0x1AF5A8}, {Region::US_BETA, 0x1AF5A8}}},
		{ Sprites::PALETTE_PROJECTILE_2_MOVEW3,    {{Region::JP, 0x1AF5C0}, {Region::US, 0x1AF5C0}, {Region::UK, 0x1AF5C0}, {Region::FR, 0x1AF5C0}, {Region::DE, 0x1AF5C0}, {Region::US_BETA, 0x1AF5C0}}},
		{ Sprites::PALETTE_PROJECTILE_2_MOVEW4,    {{Region::JP, 0x1AF5D8}, {Region::US, 0x1AF5D8}, {Region::UK, 0x1AF5D8}, {Region::FR, 0x1AF5D8}, {Region::DE, 0x1AF5D8}, {Region::US_BETA, 0x1AF5D8}}},
		{ Strings::SPRITE_TALK_SFX,                {{Region::JP, 0x029E40}, {Region::US, 0x0290A8}, {Region::UK, 0x0290A8}, {Region::FR, 0x028C7E}, {Region::DE, 0x028964}, {Region::US_BETA, 0x028F9A}}},
		{ Strings::CHARACTER_TALK_SFX,             {{Region::JP, 0x029ECA}, {Region::US, 0x029132}, {Region::UK, 0x029132}, {Region::FR, 0x028D08}, {Region::DE, 0x0289EE}, {Region::US_BETA, 0x029024}}},
		{ Strings::SAVE_GAME_LOCATIONS_LEA,        {{Region::JP, 0x02A264}, {Region::US, 0x0294CC}, {Region::UK, 0x0294CC}, {Region::FR, 0x02912C}, {Region::DE, 0x028E12}, {Region::US_BETA, 0x0293BE}}},
		{ Strings::ISLAND_MAP_LOCATIONS,           {{Region::JP, 0x02A2B2}, {Region::US, 0x02951A}, {Region::UK, 0x02951A}, {Region::FR, 0x02917A}, {Region::DE, 0x028E60}, {Region::US_BETA, 0x02940C}}},
		{ Strings::CHAR_NAME_TABLE,                {{Region::JP, 0x02A228}, {Region::US, 0x029490}, {Region::UK, 0x029490}, {Region::FR, 0x0290F0}, {Region::DE, 0x028DD6}, {Region::US_BETA, 0x029382}}},
		{ Strings::SPECIAL_CHAR_NAME_TABLE,        {{Region::JP, 0x02A214}, {Region::US, 0x02947C}, {Region::UK, 0x02947C}, {Region::FR, 0x0290DC}, {Region::DE, 0x028DC2}, {Region::US_BETA, 0x02936E}}},
		{ Strings::DEFAULT_NAME,                   {{Region::JP, 0x02A222}, {Region::US, 0x02948A}, {Region::UK, 0x02948A}, {Region::FR, 0x0290EA}, {Region::DE, 0x028DD0}, {Region::US_BETA, 0x02937C}}},
		{ Strings::ITEM_NAME_TABLE,                {{Region::JP, 0x02A23A}, {Region::US, 0x0294A2}, {Region::UK, 0x0294A2}, {Region::FR, 0x029102}, {Region::DE, 0x028DE8}, {Region::US_BETA, 0x029394}}},
		{ Strings::MENU_STRING_TABLE,              {{Region::JP, 0x02A244}, {Region::US, 0x0294AC}, {Region::UK, 0x0294AC}, {Region::FR, 0x02910C}, {Region::DE, 0x028DF2}, {Region::US_BETA, 0x02939E}}},
		{ Strings::STRING_BANK_PTR_PTR,            {{Region::JP, 0x022E00}, {Region::US, 0x022E80}, {Region::UK, 0x022E80}, {Region::FR, 0x022E80}, {Region::DE, 0x022E80}, {Region::US_BETA, 0x022E00}}},
		{ Strings::HUFFMAN_OFFSETS,                {{Region::JP, 0x025590}, {Region::US, 0x0246CA}, {Region::UK, 0x0246CA}, {Region::FR, 0x024760}, {Region::DE, 0x024440}, {Region::US_BETA, 0x0245F2}}},
		{ Strings::HUFFMAN_TABLES,                 {{Region::JP, 0x025598}, {Region::US, 0x0246D2}, {Region::UK, 0x0246D2}, {Region::FR, 0x024768}, {Region::DE, 0x024448}, {Region::US_BETA, 0x0245FA}}},
		{ Strings::INTRO_STRING_PTRS,              {{Region::JP, 0x00C41C}, {Region::US, 0x00C482}, {Region::UK, 0x00C482}, {Region::FR, 0x00C482}, {Region::DE, 0x00C48C}, {Region::US_BETA, 0x00C42A}}},
		{ Strings::END_CREDIT_STRINGS,             {{Region::JP, 0x09EC8E}, {Region::US, 0x09EC96}, {Region::UK, 0x09EC96}, {Region::FR, 0x09EC96}, {Region::DE, 0x09EC96}, {Region::US_BETA, 0x09EC96}}},
		{ Strings::REGION_ERROR_LINE1,             {{Region::JP, 0x000000}, {Region::US, 0x11EA82}, {Region::UK, 0x11EA82}, {Region::FR, 0x11EA82}, {Region::DE, 0x11EA82}, {Region::US_BETA, 0x000000}}},
		{ Strings::REGION_ERROR_NTSC,              {{Region::JP, 0x000000}, {Region::US, 0x11EA9A}, {Region::UK, 0x11EA9A}, {Region::FR, 0x11EA9A}, {Region::DE, 0x11EA9A}, {Region::US_BETA, 0x000000}}},
		{ Strings::REGION_ERROR_PAL,               {{Region::JP, 0x000000}, {Region::US, 0x11EAAA}, {Region::UK, 0x11EAAA}, {Region::FR, 0x11EAAA}, {Region::DE, 0x11EAAA}, {Region::US_BETA, 0x000000}}},
		{ Strings::REGION_ERROR_LINE3,             {{Region::JP, 0x000000}, {Region::US, 0x11EAB8}, {Region::UK, 0x11EAB8}, {Region::FR, 0x11EAB8}, {Region::DE, 0x11EAB8}, {Region::US_BETA, 0x000000}}},
		{ Strings::CUTSCENE_SCRIPT_TABLE,          {{Region::JP, 0x0262E2}, {Region::US, 0x02541C}, {Region::UK, 0x02541C}, {Region::FR, 0x0254E4}, {Region::DE, 0x0251C4}, {Region::US_BETA, 0x025344}}},
		{ Strings::ROOM_CHARACTER_TABLE,           {{Region::JP, 0x026142}, {Region::US, 0x02527C}, {Region::UK, 0x02527C}, {Region::FR, 0x025344}, {Region::DE, 0x025024}, {Region::US_BETA, 0x0251A4}}},
		{ Strings::CHARACTER_SCRIPT_TABLE,         {{Region::JP, 0x026082}, {Region::US, 0x0251BC}, {Region::UK, 0x0251BC}, {Region::FR, 0x025284}, {Region::DE, 0x024F64}, {Region::US_BETA, 0x0250E4}}},
		{ Graphics::GAME_LOAD_PALETTE_LEA,         {{Region::JP, 0x00F800}, {Region::US, 0x00F694}, {Region::UK, 0x00F694}, {Region::FR, 0x00F5FE}, {Region::DE, 0x00F5F2}, {Region::US_BETA, 0x00F630}}},
		{ Graphics::GAME_LOAD_PLAYER_PALETTE,      {{Region::JP, 0x00FC8A}, {Region::US, 0x00FB1E}, {Region::UK, 0x00FB1E}, {Region::FR, 0x00FA88}, {Region::DE, 0x00FA7C}, {Region::US_BETA, 0x00FABA}}},
		{ Graphics::GAME_LOAD_CHARS,               {{Region::JP, 0x00F7B2}, {Region::US, 0x00F646}, {Region::UK, 0x00F646}, {Region::FR, 0x00F5B0}, {Region::DE, 0x00F5A4}, {Region::US_BETA, 0x00F5E2}}},
		{ Graphics::GAME_LOAD_TILES,               {{Region::JP, 0x00F7C6}, {Region::US, 0x00F65A}, {Region::UK, 0x00F65A}, {Region::FR, 0x00F5C4}, {Region::DE, 0x00F5B8}, {Region::US_BETA, 0x00F5F6}}},
		{ Graphics::GAME_LOAD_MAP,                 {{Region::JP, 0x00F7DA}, {Region::US, 0x00F66E}, {Region::UK, 0x00F66E}, {Region::FR, 0x00F5D8}, {Region::DE, 0x00F5CC}, {Region::US_BETA, 0x00F60A}}},
		{ Graphics::CLIMAX_LOGO_TILES,             {{Region::JP, 0x03DE06}, {Region::US, 0x03DF2E}, {Region::UK, 0x03DF2E}, {Region::FR, 0x03DF28}, {Region::DE, 0x03DFBE}, {Region::US_BETA, 0x03DEB4}}},
		{ Graphics::CLIMAX_LOGO_MAP,               {{Region::JP, 0x03DE1A}, {Region::US, 0x03DF42}, {Region::UK, 0x03DF42}, {Region::FR, 0x03DF3C}, {Region::DE, 0x03DFD2}, {Region::US_BETA, 0x03DEC8}}},
		{ Graphics::CLIMAX_LOGO_PAL,               {{Region::JP, 0x03DE3A}, {Region::US, 0x03DF62}, {Region::UK, 0x03DF62}, {Region::FR, 0x03DF5C}, {Region::DE, 0x03DFF2}, {Region::US_BETA, 0x03DEE8}}},
		{ Graphics::SEGA_LOGO_PAL_LEA,             {{Region::JP, 0x0386B6}, {Region::US, 0x0386B6}, {Region::UK, 0x0386B6}, {Region::FR, 0x0386B6}, {Region::DE, 0x0386B6}, {Region::US_BETA, 0x0386B6}}},
		{ Graphics::SEGA_LOGO_TILES,               {{Region::JP, 0x0386D0}, {Region::US, 0x0386D0}, {Region::UK, 0x0386D0}, {Region::FR, 0x0386D0}, {Region::DE, 0x0386D0}, {Region::US_BETA, 0x0386D0}}},
		{ Graphics::LITHOGRAPH_PAL,                {{Region::JP, 0x038A8E}, {Region::US, 0x038AA2}, {Region::UK, 0x038AA2}, {Region::FR, 0x038A8E}, {Region::DE, 0x038A8E}, {Region::US_BETA, 0x038AA2}}},
		{ Graphics::LITHOGRAPH_TILES,              {{Region::JP, 0x0389FE}, {Region::US, 0x038A12}, {Region::UK, 0x038A12}, {Region::FR, 0x0389FE}, {Region::DE, 0x0389FE}, {Region::US_BETA, 0x038A12}}},
		{ Graphics::LITHOGRAPH_MAP,                {{Region::JP, 0x038A4A}, {Region::US, 0x038A5E}, {Region::UK, 0x038A5E}, {Region::FR, 0x038A4A}, {Region::DE, 0x038A4A}, {Region::US_BETA, 0x038A5E}}},
		{ Graphics::TITLE_1_TILES,                 {{Region::JP, 0x03984A}, {Region::US, 0x03985E}, {Region::UK, 0x03985E}, {Region::FR, 0x03984A}, {Region::DE, 0x03984A}, {Region::US_BETA, 0x03985E}}},
		{ Graphics::TITLE_2_TILES,                 {{Region::JP, 0x03987E}, {Region::US, 0x039892}, {Region::UK, 0x039892}, {Region::FR, 0x03987E}, {Region::DE, 0x03987E}, {Region::US_BETA, 0x039892}}},
		{ Graphics::TITLE_3_TILES,                 {{Region::JP, 0x0398B2}, {Region::US, 0x0398C6}, {Region::UK, 0x0398C6}, {Region::FR, 0x0398B2}, {Region::DE, 0x0398B2}, {Region::US_BETA, 0x0398C6}}},
		{ Graphics::TITLE_1_MAP,                   {{Region::JP, 0x03985E}, {Region::US, 0x039872}, {Region::UK, 0x039872}, {Region::FR, 0x03985E}, {Region::DE, 0x03985E}, {Region::US_BETA, 0x039872}}},
		{ Graphics::TITLE_2_MAP,                   {{Region::JP, 0x039892}, {Region::US, 0x0398A6}, {Region::UK, 0x0398A6}, {Region::FR, 0x039892}, {Region::DE, 0x039892}, {Region::US_BETA, 0x0398A6}}},
		{ Graphics::TITLE_3_MAP,                   {{Region::JP, 0x0398C6}, {Region::US, 0x0398DA}, {Region::UK, 0x0398DA}, {Region::FR, 0x0398C6}, {Region::DE, 0x0398C6}, {Region::US_BETA, 0x0398DA}}},
		{ Graphics::TITLE_3_PAL,                   {{Region::JP, 0x03993C}, {Region::US, 0x03994C}, {Region::UK, 0x03994C}, {Region::FR, 0x039938}, {Region::DE, 0x039938}, {Region::US_BETA, 0x039958}}},
		{ Graphics::TITLE_3_PAL_LEA2,              {{Region::JP, 0x039946}, {Region::US, 0x039956}, {Region::UK, 0x039956}, {Region::FR, 0x039942}, {Region::DE, 0x039942}, {Region::US_BETA, 0x039962}}},
		{ Graphics::TITLE_3_PAL_LEA3,              {{Region::JP, 0x039CB8}, {Region::US, 0x039CC8}, {Region::UK, 0x039CC8}, {Region::FR, 0x039CB4}, {Region::DE, 0x039CB4}, {Region::US_BETA, 0x039CD4}}},
		{ Graphics::TITLE_3_PAL_LEA4,              {{Region::JP, 0x039DE0}, {Region::US, 0x039DF4}, {Region::UK, 0x039DF4}, {Region::FR, 0x039DE0}, {Region::DE, 0x039DE0}, {Region::US_BETA, 0x039DFC}}},
		{ Graphics::TITLE_3_PAL_HIGHLIGHT,         {{Region::JP, 0x039D38}, {Region::US, 0x039D4A}, {Region::UK, 0x039D4A}, {Region::FR, 0x039D36}, {Region::DE, 0x039D36}, {Region::US_BETA, 0x039D56}}},
		{ Graphics::TITLE_PALETTE_BLUE_LEA,        {{Region::JP, 0x039AA4}, {Region::US, 0x039AB4}, {Region::UK, 0x039AB4}, {Region::FR, 0x039AA0}, {Region::DE, 0x039AA0}, {Region::US_BETA, 0x039AC0}}},
		{ Graphics::TITLE_PALETTE_YELLOW_LEA,      {{Region::JP, 0x039BB6}, {Region::US, 0x039BC6}, {Region::UK, 0x039BC6}, {Region::FR, 0x039BB2}, {Region::DE, 0x039BB2}, {Region::US_BETA, 0x039BD2}}},
		{ Graphics::ISLAND_MAP_FG_TILES,           {{Region::JP, 0x03E5CA}, {Region::US, 0x03E6F2}, {Region::UK, 0x03E6F2}, {Region::FR, 0x03E6EC}, {Region::DE, 0x03E782}, {Region::US_BETA, 0x03E678}}},
		{ Graphics::ISLAND_MAP_FG_MAP,             {{Region::JP, 0x03E5FE}, {Region::US, 0x03E726}, {Region::UK, 0x03E726}, {Region::FR, 0x03E720}, {Region::DE, 0x03E7B6}, {Region::US_BETA, 0x03E6AC}}},
		{ Graphics::ISLAND_MAP_BG_TILES,           {{Region::JP, 0x03E5E4}, {Region::US, 0x03E70C}, {Region::UK, 0x03E70C}, {Region::FR, 0x03E706}, {Region::DE, 0x03E79C}, {Region::US_BETA, 0x03E692}}},
		{ Graphics::ISLAND_MAP_BG_MAP,             {{Region::JP, 0x03E63E}, {Region::US, 0x03E766}, {Region::UK, 0x03E766}, {Region::FR, 0x03E760}, {Region::DE, 0x03E7F6}, {Region::US_BETA, 0x03E6EC}}},
		{ Graphics::ISLAND_MAP_DOTS,               {{Region::JP, 0x03E56C}, {Region::US, 0x03E694}, {Region::UK, 0x03E694}, {Region::FR, 0x03E68E}, {Region::DE, 0x03E724}, {Region::US_BETA, 0x03E61A}}},
		{ Graphics::ISLAND_MAP_FRIDAY,             {{Region::JP, 0x03E586}, {Region::US, 0x03E6AE}, {Region::UK, 0x03E6AE}, {Region::FR, 0x03E6A8}, {Region::DE, 0x03E73E}, {Region::US_BETA, 0x03E634}}},
		{ Graphics::ISLAND_MAP_FG_PAL,             {{Region::JP, 0x03E6A8}, {Region::US, 0x03E7D0}, {Region::UK, 0x03E7D0}, {Region::FR, 0x03E7CA}, {Region::DE, 0x03E860}, {Region::US_BETA, 0x03E756}}},
		{ Graphics::END_CREDITS_PAL,               {{Region::JP, 0x09EC4E}, {Region::US, 0x09EC56}, {Region::UK, 0x09EC56}, {Region::FR, 0x09EC56}, {Region::DE, 0x09EC56}, {Region::US_BETA, 0x09EC56}}},
		{ Graphics::END_CREDITS_FONT,              {{Region::JP, 0x09EC16}, {Region::US, 0x09EC1E}, {Region::UK, 0x09EC1E}, {Region::FR, 0x09EC1E}, {Region::DE, 0x09EC1E}, {Region::US_BETA, 0x09EC1E}}},
		{ Graphics::END_CREDITS_LOGOS,             {{Region::JP, 0x09EC2A}, {Region::US, 0x09EC32}, {Region::UK, 0x09EC32}, {Region::FR, 0x09EC32}, {Region::DE, 0x09EC32}, {Region::US_BETA, 0x09EC32}}},
		{ Graphics::END_CREDITS_MAP,               {{Region::JP, 0x09EC3E}, {Region::US, 0x09EC46}, {Region::UK, 0x09EC46}, {Region::FR, 0x09EC46}, {Region::DE, 0x09EC46}, {Region::US_BETA, 0x09EC46}}},
		{ Graphics::HUD_TILEMAP,                   {{Region::JP, 0x008F26}, {Region::US, 0x008F8C}, {Region::UK, 0x008F8C}, {Region::FR, 0x008F8C}, {Region::DE, 0x008F96}, {Region::US_BETA, 0x008F34}}},
		{ Graphics::HUD_TILESET,                   {{Region::JP, 0x008ECE}, {Region::US, 0x008F34}, {Region::UK, 0x008F34}, {Region::FR, 0x008F34}, {Region::DE, 0x008F3E}, {Region::US_BETA, 0x008EDC}}},
		{ Graphics::TEXTBOX_2LINE_MAP,             {{Region::JP, 0x02341C}, {Region::US, 0x0234D4}, {Region::UK, 0x0234D4}, {Region::FR, 0x0234EA}, {Region::DE, 0x0234FE}, {Region::US_BETA, 0x023444}}},
		{ Graphics::TEXTBOX_3LINE_MAP,             {{Region::JP, 0x02342E}, {Region::US, 0x0234E6}, {Region::UK, 0x0234E6}, {Region::FR, 0x0234FC}, {Region::DE, 0x023510}, {Region::US_BETA, 0x023456}}},
		{ Graphics::STATUS_FX_POISON,              {{Region::JP, 0x016E6E}, {Region::US, 0x016E92}, {Region::UK, 0x016E92}, {Region::FR, 0x016E86}, {Region::DE, 0x016E86}, {Region::US_BETA, 0x016E6E}}},
		{ Graphics::STATUS_FX_CONFUSION,           {{Region::JP, 0x016E64}, {Region::US, 0x016E88}, {Region::UK, 0x016E88}, {Region::FR, 0x016E7C}, {Region::DE, 0x016E7C}, {Region::US_BETA, 0x016E64}}},
		{ Graphics::STATUS_FX_PARALYSIS,           {{Region::JP, 0x016E5A}, {Region::US, 0x016E7E}, {Region::UK, 0x016E7E}, {Region::FR, 0x016E72}, {Region::DE, 0x016E72}, {Region::US_BETA, 0x016E5A}}},
		{ Graphics::STATUS_FX_CURSE,               {{Region::JP, 0x016E4C}, {Region::US, 0x016E70}, {Region::UK, 0x016E70}, {Region::FR, 0x016E64}, {Region::DE, 0x016E64}, {Region::US_BETA, 0x016E4C}}},
		{ Graphics::INV_TILEMAP,                   {{Region::JP, 0x0077BC}, {Region::US, 0x007816}, {Region::UK, 0x007816}, {Region::FR, 0x007816}, {Region::DE, 0x007820}, {Region::US_BETA, 0x0077CA}}},
		{ Graphics::SWORD_MAGIC,                   {{Region::JP, 0x007758}, {Region::US, 0x0077B2}, {Region::UK, 0x0077B2}, {Region::FR, 0x0077B2}, {Region::DE, 0x0077BC}, {Region::US_BETA, 0x007766}}},
		{ Graphics::SWORD_MAGIC_LEA,               {{Region::JP, 0x00779A}, {Region::US, 0x0077F4}, {Region::UK, 0x0077F4}, {Region::FR, 0x0077F4}, {Region::DE, 0x0077FE}, {Region::US_BETA, 0x0077A8}}},
		{ Graphics::SWORD_THUNDER,                 {{Region::JP, 0x007762}, {Region::US, 0x0077BC}, {Region::UK, 0x0077BC}, {Region::FR, 0x0077BC}, {Region::DE, 0x0077C6}, {Region::US_BETA, 0x007770}}},
		{ Graphics::SWORD_THUNDER_LEA,             {{Region::JP, 0x0077A4}, {Region::US, 0x0077FE}, {Region::UK, 0x0077FE}, {Region::FR, 0x0077FE}, {Region::DE, 0x007808}, {Region::US_BETA, 0x0077B2}}},
		{ Graphics::SWORD_GAIA,                    {{Region::JP, 0x00776C}, {Region::US, 0x0077C6}, {Region::UK, 0x0077C6}, {Region::FR, 0x0077C6}, {Region::DE, 0x0077D0}, {Region::US_BETA, 0x00777A}}},
		{ Graphics::SWORD_ICE,                     {{Region::JP, 0x007776}, {Region::US, 0x0077D0}, {Region::UK, 0x0077D0}, {Region::FR, 0x0077D0}, {Region::DE, 0x0077DA}, {Region::US_BETA, 0x007784}}},
		{ Graphics::SWORD_ICE_LEA,                 {{Region::JP, 0x0077AE}, {Region::US, 0x007808}, {Region::UK, 0x007808}, {Region::FR, 0x007808}, {Region::DE, 0x007812}, {Region::US_BETA, 0x0077BC}}},
		{ Graphics::COINFALL,                      {{Region::JP, 0x007780}, {Region::US, 0x0077DA}, {Region::UK, 0x0077DA}, {Region::FR, 0x0077DA}, {Region::DE, 0x0077E4}, {Region::US_BETA, 0x00778E}}},
		{ Graphics::DOWN_ARROW,                    {{Region::JP, 0x0232E6}, {Region::US, 0x02339E}, {Region::UK, 0x02339E}, {Region::FR, 0x0233B4}, {Region::DE, 0x0233C8}, {Region::US_BETA, 0x02330E}}},
		{ Graphics::RIGHT_ARROW,                   {{Region::JP, 0x02585E}, {Region::US, 0x024998}, {Region::UK, 0x024998}, {Region::FR, 0x024A2E}, {Region::DE, 0x02470E}, {Region::US_BETA, 0x0248C0}}},
		{ Graphics::SWORD_PAL_SWAPS,               {{Region::JP, 0x007876}, {Region::US, 0x0078D0}, {Region::UK, 0x0078D0}, {Region::FR, 0x0078D0}, {Region::DE, 0x0078DA}, {Region::US_BETA, 0x007884}}},
		{ Graphics::ARMOUR_PAL_SWAPS,              {{Region::JP, 0x007866}, {Region::US, 0x0078C0}, {Region::UK, 0x0078C0}, {Region::FR, 0x0078C0}, {Region::DE, 0x0078CA}, {Region::US_BETA, 0x007874}}},
		{ Graphics::INV_ITEM_PAL,                  {{Region::JP, 0x00781C}, {Region::US, 0x007876}, {Region::UK, 0x007876}, {Region::FR, 0x007876}, {Region::DE, 0x007880}, {Region::US_BETA, 0x00782A}}},
		{ Graphics::HUD_PAL,                       {{Region::JP, 0x008E1A}, {Region::US, 0x008E80}, {Region::UK, 0x008E80}, {Region::FR, 0x008E80}, {Region::DE, 0x008E8A}, {Region::US_BETA, 0x008F76}}},
		{ Graphics::HUD_PAL_LEA2,                  {{Region::JP, 0x008F68}, {Region::US, 0x008FCE}, {Region::UK, 0x008FCE}, {Region::FR, 0x008FCE}, {Region::DE, 0x008FD8}, {Region::US_BETA, 0x008E28}}},
		{ Graphics::PLAYER_PAL,                    {{Region::JP, 0x008F4E}, {Region::US, 0x008FB4}, {Region::UK, 0x008FB4}, {Region::FR, 0x008FB4}, {Region::DE, 0x008FBE}, {Region::US_BETA, 0x008F5C}}},
		{ Graphics::MAIN_FONT_PTR,                 {{Region::JP, 0x022E04}, {Region::US, 0x022E84}, {Region::UK, 0x022E84}, {Region::FR, 0x022E84}, {Region::DE, 0x022E84}, {Region::US_BETA, 0x022E04}}},
		{ Graphics::SYS_FONT_SIZE,                 {{Region::JP, 0x000000}, {Region::US, 0x000800}, {Region::UK, 0x000800}, {Region::FR, 0x000800}, {Region::DE, 0x000800}, {Region::US_BETA, 0x000000}}},
		{ Graphics::SYS_FONT,                      {{Region::JP, 0x000000}, {Region::US, 0x11EAE4}, {Region::UK, 0x11EAE4}, {Region::FR, 0x11EAE4}, {Region::DE, 0x11EAE4}, {Region::US_BETA, 0x000000}}},
		{ Graphics::INV_FONT,                      {{Region::JP, 0x00D97E}, {Region::US, 0x00DA02}, {Region::UK, 0x00DA02}, {Region::FR, 0x00DA5A}, {Region::DE, 0x00DA56}, {Region::US_BETA, 0x00D9AC}}},
		{ Graphics::INV_FONT_SIZE,                 {{Region::JP, 0x000500}, {Region::US, 0x000300}, {Region::UK, 0x000300}, {Region::FR, 0x000000}, {Region::DE, 0x000000}, {Region::US_BETA, 0x000300}}},
		{ Graphics::INV_CURSOR,                    {{Region::JP, 0x00D918}, {Region::US, 0x00D99C}, {Region::UK, 0x00D99C}, {Region::FR, 0x00D9FA}, {Region::DE, 0x00D9F6}, {Region::US_BETA, 0x00D946}}},
		{ Graphics::INV_CURSOR_SIZE,               {{Region::JP, 0x000100}, {Region::US, 0x000100}, {Region::UK, 0x000100}, {Region::FR, 0x000100}, {Region::DE, 0x000100}, {Region::US_BETA, 0x000100}}},
		{ Graphics::INV_ARROW,                     {{Region::JP, 0x00D93A}, {Region::US, 0x00D9BE}, {Region::UK, 0x00D9BE}, {Region::FR, 0x00DA1C}, {Region::DE, 0x00DA18}, {Region::US_BETA, 0x00D968}}},
		{ Graphics::INV_ARROW_SIZE,                {{Region::JP, 0x000040}, {Region::US, 0x000040}, {Region::UK, 0x000040}, {Region::FR, 0x000040}, {Region::DE, 0x000040}, {Region::US_BETA, 0x000040}}},
		{ Graphics::INV_UNUSED1,                   {{Region::JP, 0x00D9DE}, {Region::US, 0x00DA62}, {Region::UK, 0x00DA62}, {Region::FR, 0x000000}, {Region::DE, 0x00DAEE}, {Region::US_BETA, 0x00DA0C}}},
		{ Graphics::INV_UNUSED1_PLUS6,             {{Region::JP, 0x00D9E6}, {Region::US, 0x00DA6A}, {Region::UK, 0x00DA6A}, {Region::FR, 0x000000}, {Region::DE, 0x00DAF6}, {Region::US_BETA, 0x00DA14}}},
		{ Graphics::INV_UNUSED1_SIZE,              {{Region::JP, 0x000016}, {Region::US, 0x000016}, {Region::UK, 0x000016}, {Region::FR, 0x000000}, {Region::DE, 0x000016}, {Region::US_BETA, 0x000016}}},
		{ Graphics::INV_UNUSED2,                   {{Region::JP, 0x00D9EE}, {Region::US, 0x00DA72}, {Region::UK, 0x00DA72}, {Region::FR, 0x000000}, {Region::DE, 0x00DAFE}, {Region::US_BETA, 0x00DA1C}}},
		{ Graphics::INV_UNUSED2_PLUS4,             {{Region::JP, 0x00D9F6}, {Region::US, 0x00DA7A}, {Region::UK, 0x00DA7A}, {Region::FR, 0x000000}, {Region::DE, 0x00DB06}, {Region::US_BETA, 0x00DA24}}},
		{ Graphics::INV_UNUSED2_SIZE,              {{Region::JP, 0x000014}, {Region::US, 0x000014}, {Region::UK, 0x000014}, {Region::FR, 0x000000}, {Region::DE, 0x000014}, {Region::US_BETA, 0x000014}}},
		{ Graphics::INV_PAL1,                      {{Region::JP, 0x00D26E}, {Region::US, 0x00D2D2}, {Region::UK, 0x00D2D2}, {Region::FR, 0x00D2D2}, {Region::DE, 0x00D2DA}, {Region::US_BETA, 0x00D27C}}},
		{ Graphics::INV_PAL2,                      {{Region::JP, 0x00D290}, {Region::US, 0x00D2F4}, {Region::UK, 0x00D2F4}, {Region::FR, 0x00D2F4}, {Region::DE, 0x00D2FC}, {Region::US_BETA, 0x00D29E}}},
		{ Blocksets::POINTER,                      {{Region::JP, 0x1AF800}, {Region::US, 0x1AF800}, {Region::UK, 0x1AF800}, {Region::FR, 0x1AF800}, {Region::DE, 0x1AF800}, {Region::US_BETA, 0x1AF800}}},
		{ Rooms::ROOM_DATA_PTR,                    {{Region::JP, 0x0A0A00}, {Region::US, 0x0A0A00}, {Region::UK, 0x0A0A00}, {Region::FR, 0x0A0A00}, {Region::DE, 0x0A0A00}, {Region::US_BETA, 0x0A0A00}}},
		{ Rooms::ROOM_PALS_PTR,                    {{Region::JP, 0x0A0A04}, {Region::US, 0x0A0A04}, {Region::UK, 0x0A0A04}, {Region::FR, 0x0A0A04}, {Region::DE, 0x0A0A04}, {Region::US_BETA, 0x0A0A04}}},
		{ Rooms::ROOM_EXITS_PTR,                   {{Region::JP, 0x0A0A08}, {Region::US, 0x0A0A08}, {Region::UK, 0x0A0A08}, {Region::FR, 0x0A0A08}, {Region::DE, 0x0A0A08}, {Region::US_BETA, 0x0A0A08}}},
		{ Rooms::FALL_TABLE_LEA_LOC,               {{Region::JP, 0x00A0AE}, {Region::US, 0x00A114}, {Region::UK, 0x00A114}, {Region::FR, 0x00A114}, {Region::DE, 0x00A11E}, {Region::US_BETA, 0x00A0BC}}},
		{ Rooms::CLIMB_TABLE_LEA_LOC,              {{Region::JP, 0x00A0BA}, {Region::US, 0x00A120}, {Region::UK, 0x00A120}, {Region::FR, 0x00A120}, {Region::DE, 0x00A12A}, {Region::US_BETA, 0x00A0C8}}},
		{ Rooms::TRANSITION_TABLE_LEA_LOC1,        {{Region::JP, 0x00A0EA}, {Region::US, 0x00A150}, {Region::UK, 0x00A150}, {Region::FR, 0x00A150}, {Region::DE, 0x00A15A}, {Region::US_BETA, 0x00A0F8}}},
		{ Rooms::TRANSITION_TABLE_LEA_LOC2,        {{Region::JP, 0x00A120}, {Region::US, 0x00A186}, {Region::UK, 0x00A186}, {Region::FR, 0x00A186}, {Region::DE, 0x00A190}, {Region::US_BETA, 0x00A12E}}},
		{ Rooms::ROOM_VISIT_FLAGS,                 {{Region::JP, 0x00293C}, {Region::US, 0x002942}, {Region::UK, 0x002942}, {Region::FR, 0x002942}, {Region::DE, 0x002942}, {Region::US_BETA, 0x00293C}}},
		{ Rooms::CHEST_CONTENTS,                   {{Region::JP, 0x09E76E}, {Region::US, 0x09E776}, {Region::UK, 0x09E776}, {Region::FR, 0x09E776}, {Region::DE, 0x09E776}, {Region::US_BETA, 0x09E776}}},
		{ Rooms::CHEST_OFFSETS,                    {{Region::JP, 0x09E764}, {Region::US, 0x09E76C}, {Region::UK, 0x09E76C}, {Region::FR, 0x09E76C}, {Region::DE, 0x09E76C}, {Region::US_BETA, 0x09E76C}}},
		{ Rooms::DOOR_OFFSET_TABLE,                {{Region::JP, 0x0095B8}, {Region::US, 0x00961E}, {Region::UK, 0x00961E}, {Region::FR, 0x00961E}, {Region::DE, 0x009628}, {Region::US_BETA, 0x0095C6}}},
		{ Rooms::DOOR_TABLE,                       {{Region::JP, 0x0095D8}, {Region::US, 0x00963E}, {Region::UK, 0x00963E}, {Region::FR, 0x00963E}, {Region::DE, 0x009648}, {Region::US_BETA, 0x0095E6}}},
		{ Rooms::GFX_SWAP_FLAGS,                   {{Region::JP, 0x004DE2}, {Region::US, 0x004DFC}, {Region::UK, 0x004DFC}, {Region::FR, 0x004DFC}, {Region::DE, 0x004DFC}, {Region::US_BETA, 0x004DF0}}},
		{ Rooms::GFX_SWAP_LOCKED_DOOR_FLAGS_LEA1,  {{Region::JP, 0x004DEE}, {Region::US, 0x004E08}, {Region::UK, 0x004E08}, {Region::FR, 0x004E08}, {Region::DE, 0x004E08}, {Region::US_BETA, 0x004DFC}}},
		{ Rooms::GFX_SWAP_LOCKED_DOOR_FLAGS_LEA2,  {{Region::JP, 0x004F92}, {Region::US, 0x004FAC}, {Region::UK, 0x004FAC}, {Region::FR, 0x004FAC}, {Region::DE, 0x004FAC}, {Region::US_BETA, 0x004FA0}}},
		{ Rooms::GFX_SWAP_TREE_FLAGS,              {{Region::JP, 0x004E2C}, {Region::US, 0x004E46}, {Region::UK, 0x004E46}, {Region::FR, 0x004E46}, {Region::DE, 0x004E46}, {Region::US_BETA, 0x004E3A}}},
		{ Rooms::GFX_SWAP_TABLE,                   {{Region::JP, 0x004EB0}, {Region::US, 0x004ECA}, {Region::UK, 0x004ECA}, {Region::FR, 0x004ECA}, {Region::DE, 0x004ECA}, {Region::US_BETA, 0x004EBE}}},
		{ Rooms::BIG_TREE_LOCATIONS,               {{Region::JP, 0x01A01A}, {Region::US, 0x01A03E}, {Region::UK, 0x01A03E}, {Region::FR, 0x01A032}, {Region::DE, 0x01A038}, {Region::US_BETA, 0x01A01A}}},
		{ Rooms::SHOP_LIST_LEA1,                   {{Region::JP, 0x009B7E}, {Region::US, 0x009BE4}, {Region::UK, 0x009BE4}, {Region::FR, 0x009BE4}, {Region::DE, 0x009BEE}, {Region::US_BETA, 0x009B8C}}},
		{ Rooms::SHOP_LIST_LEA2,                   {{Region::JP, 0x009BAC}, {Region::US, 0x009C12}, {Region::UK, 0x009C12}, {Region::FR, 0x009C12}, {Region::DE, 0x009C1C}, {Region::US_BETA, 0x009BBA}}},
		{ Rooms::LIFESTOCK_SOLD_FLAGS,             {{Region::JP, 0x009C70}, {Region::US, 0x009CD6}, {Region::UK, 0x009CD6}, {Region::FR, 0x009CD6}, {Region::DE, 0x009CE0}, {Region::US_BETA, 0x009C7E}}},
		{ Rooms::LANTERN_ROOM_FLAGS,               {{Region::JP, 0x008764}, {Region::US, 0x0087BE}, {Region::UK, 0x0087BE}, {Region::FR, 0x0087BE}, {Region::DE, 0x0087C8}, {Region::US_BETA, 0x008772}}},
		// CheckAndDoLavaPaletteFx and LoadAnimTiles: the immediate operands holding the room effects. The
		// phase shift is a count inside the lsr opcode word itself, so that one is the instruction.
		{ Rooms::PALETTE_ANIM_ROOM_CHECK,          {{Region::JP, 0x0025C2}, {Region::US, 0x0025C8}, {Region::UK, 0x0025C8}, {Region::FR, 0x0025C8}, {Region::DE, 0x0025C8}, {Region::US_BETA, 0x0025C2}}},
		{ Rooms::PALETTE_ANIM_STEP_MASK,           {{Region::JP, 0x0025D2}, {Region::US, 0x0025D8}, {Region::UK, 0x0025D8}, {Region::FR, 0x0025D8}, {Region::DE, 0x0025D8}, {Region::US_BETA, 0x0025D2}}},
		{ Rooms::PALETTE_ANIM_PHASE_MASK,          {{Region::JP, 0x0025DE}, {Region::US, 0x0025E4}, {Region::UK, 0x0025E4}, {Region::FR, 0x0025E4}, {Region::DE, 0x0025E4}, {Region::US_BETA, 0x0025DE}}},
		{ Rooms::PALETTE_ANIM_PHASE_SHIFT,         {{Region::JP, 0x0025E0}, {Region::US, 0x0025E6}, {Region::UK, 0x0025E6}, {Region::FR, 0x0025E6}, {Region::DE, 0x0025E6}, {Region::US_BETA, 0x0025E0}}},
		{ Rooms::PALETTE_ANIM_CRAM_WRITE1,         {{Region::JP, 0x0025E4}, {Region::US, 0x0025EA}, {Region::UK, 0x0025EA}, {Region::FR, 0x0025EA}, {Region::DE, 0x0025EA}, {Region::US_BETA, 0x0025E4}}},
		{ Rooms::PALETTE_ANIM_CRAM_WRITE2,         {{Region::JP, 0x0025F6}, {Region::US, 0x0025FC}, {Region::UK, 0x0025FC}, {Region::FR, 0x0025FC}, {Region::DE, 0x0025FC}, {Region::US_BETA, 0x0025F6}}},
		{ Rooms::TILE_ANIM_FRAME_COUNT_ROOM_CHECK,  {{Region::JP, 0x009D1C}, {Region::US, 0x009D82}, {Region::UK, 0x009D82}, {Region::FR, 0x009D82}, {Region::DE, 0x009D8C}, {Region::US_BETA, 0x009D2A}}},
		{ Rooms::TILE_ANIM_FRAME_COUNT,            {{Region::JP, 0x009D26}, {Region::US, 0x009D8C}, {Region::UK, 0x009D8C}, {Region::FR, 0x009D8C}, {Region::DE, 0x009D96}, {Region::US_BETA, 0x009D34}}},
		{ Rooms::NOLE_WARP_ROOM_CHECK,          {{Region::JP, 0x0062BE}, {Region::US, 0x0062EC}, {Region::UK, 0x0062EC}, {Region::FR, 0x0062EC}, {Region::DE, 0x0062EC}, {Region::US_BETA, 0x0062CC}}},
		{ Rooms::TREE_WARP_TRACK_CHECK,         {{Region::JP, 0x0062E4}, {Region::US, 0x006312}, {Region::UK, 0x006312}, {Region::FR, 0x006312}, {Region::DE, 0x006312}, {Region::US_BETA, 0x0062F2}}},
		{ Rooms::DO_TILE_SWAP_CODE,             {{Region::JP, 0x004B3E}, {Region::US, 0x004B52}, {Region::UK, 0x004B52}, {Region::FR, 0x004B52}, {Region::DE, 0x004B52}, {Region::US_BETA, 0x004B4C}}},
		{ Rooms::ROOM_MUSIC_TABLE_LOAD,         {{Region::JP, 0x0029F4}, {Region::US, 0x0029FA}, {Region::UK, 0x0029FA}, {Region::FR, 0x0029FA}, {Region::DE, 0x0029FA}, {Region::US_BETA, 0x0029F4}}},
		// The game state's code shapes (RoomData::GetGameStateRules, GetNewGameRules): each one's first instruction
		{ Rooms::STATE_SAVE_RAM_PTRS, {{Region::JP, 0x001622}, {Region::US, 0x001628}, {Region::UK, 0x001628}, {Region::FR, 0x001628}, {Region::DE, 0x001628}, {Region::US_BETA, 0x001622}}},
		{ Tilesets::INTRO_FONT_PTR,                {{Region::JP, 0x00C4C2}, {Region::US, 0x00C528}, {Region::UK, 0x00C528}, {Region::FR, 0x00C528}, {Region::DE, 0x00C532}, {Region::US_BETA, 0x00C4D0}}},
		{ Script::SCRIPT_END,                      {{Region::JP, 0x0262CE}, {Region::US, 0x025408}, {Region::UK, 0x025408}, {Region::FR, 0x0254D0}, {Region::DE, 0x0251B0}, {Region::US_BETA, 0x025330}}},
		{ Script::SCRIPT_STRINGS_BEGIN,            {{Region::JP, 0x029B4C}, {Region::US, 0x028DB4}, {Region::UK, 0x028DB4}, {Region::FR, 0x028988}, {Region::DE, 0x02866E}, {Region::US_BETA, 0x028CA6}}},
		// WaitForCondition's code (Conditions::ReadRom): the listings' addresses (code/scripthandling/
		// triggeractionjumptable.asm, triggeractions.asm's _met and _notMet, spritebehaviours.asm)
		{ Script::CONDITION_DISPATCH,                  {{Region::JP, 0x010CFE}, {Region::US, 0x010CFE}, {Region::UK, 0x010CFE}, {Region::FR, 0x010CFE}, {Region::DE, 0x010CFE}, {Region::US_BETA, 0x010CFE}}},
		{ Script::CONDITION_MET,                       {{Region::JP, 0x010F4C}, {Region::US, 0x010F4C}, {Region::UK, 0x010F4C}, {Region::FR, 0x010F4C}, {Region::DE, 0x010F4C}, {Region::US_BETA, 0x010F4C}}},
		{ Script::CONDITION_NOT_MET,                   {{Region::JP, 0x010F52}, {Region::US, 0x010F52}, {Region::UK, 0x010F52}, {Region::FR, 0x010F52}, {Region::DE, 0x010F52}, {Region::US_BETA, 0x010F52}}},
		{ Script::CONDITION_DEAD,                      {{Region::JP, 0x0120F6}, {Region::US, 0x0120F6}, {Region::UK, 0x0120F6}, {Region::FR, 0x0120F6}, {Region::DE, 0x0120F6}, {Region::US_BETA, 0x0120F6}}},
		{ Script::CONDITION_WAIT_COMMAND,              {{Region::JP, 0x018B2C}, {Region::US, 0x018B50}, {Region::UK, 0x018B50}, {Region::FR, 0x018B44}, {Region::DE, 0x018B4A}, {Region::US_BETA, 0x018B2C}}},
		{ Script::CONDITION_WAIT_NEXT,                 {{Region::JP, 0x017A9E}, {Region::US, 0x017AC2}, {Region::UK, 0x017AC2}, {Region::FR, 0x017AB6}, {Region::DE, 0x017AB6}, {Region::US_BETA, 0x017A9E}}},
		{ Script::CONDITION_GET_ITEM_QTY,              {{Region::JP, 0x022E50}, {Region::US, 0x022ED0}, {Region::UK, 0x022ED0}, {Region::FR, 0x022ED0}, {Region::DE, 0x022ED0}, {Region::US_BETA, 0x022E50}}},
		{ Script::CONDITION_CHEST_OPENED,              {{Region::JP, 0x09B010}, {Region::US, 0x09B010}, {Region::UK, 0x09B010}, {Region::FR, 0x09B010}, {Region::DE, 0x09B010}, {Region::US_BETA, 0x09B010}}},
		{ Script::CONDITION_HIDE_SPRITE,               {{Region::JP, 0x1A4400}, {Region::US, 0x1A4400}, {Region::UK, 0x1A4400}, {Region::FR, 0x1A4400}, {Region::DE, 0x1A4400}, {Region::US_BETA, 0x1A4400}}},
		// The Friday animation tables are reached through 15 individual pc-relative lea instructions
		// (SetFridayWaypoints); each is patched to point at its table. Keyed by FridayAnimation%d.
		{ StrPrintf(Sprites::FRIDAY_ANIMATION, 1),  {{Region::JP, 0x00388E}, {Region::US, 0x0038A2}, {Region::UK, 0x0038A2}, {Region::FR, 0x0038A2}, {Region::DE, 0x0038A2}, {Region::US_BETA, 0x00389C}}},
		{ StrPrintf(Sprites::FRIDAY_ANIMATION, 2),  {{Region::JP, 0x00389A}, {Region::US, 0x0038AE}, {Region::UK, 0x0038AE}, {Region::FR, 0x0038AE}, {Region::DE, 0x0038AE}, {Region::US_BETA, 0x0038A8}}},
		{ StrPrintf(Sprites::FRIDAY_ANIMATION, 3),  {{Region::JP, 0x0038A6}, {Region::US, 0x0038BA}, {Region::UK, 0x0038BA}, {Region::FR, 0x0038BA}, {Region::DE, 0x0038BA}, {Region::US_BETA, 0x0038B4}}},
		{ StrPrintf(Sprites::FRIDAY_ANIMATION, 4),  {{Region::JP, 0x0038B0}, {Region::US, 0x0038C4}, {Region::UK, 0x0038C4}, {Region::FR, 0x0038C4}, {Region::DE, 0x0038C4}, {Region::US_BETA, 0x0038BE}}},
		{ StrPrintf(Sprites::FRIDAY_ANIMATION, 5),  {{Region::JP, 0x0038BA}, {Region::US, 0x0038CE}, {Region::UK, 0x0038CE}, {Region::FR, 0x0038CE}, {Region::DE, 0x0038CE}, {Region::US_BETA, 0x0038C8}}},
		{ StrPrintf(Sprites::FRIDAY_ANIMATION, 6),  {{Region::JP, 0x0038C4}, {Region::US, 0x0038D8}, {Region::UK, 0x0038D8}, {Region::FR, 0x0038D8}, {Region::DE, 0x0038D8}, {Region::US_BETA, 0x0038D2}}},
		{ StrPrintf(Sprites::FRIDAY_ANIMATION, 7),  {{Region::JP, 0x0038CE}, {Region::US, 0x0038E2}, {Region::UK, 0x0038E2}, {Region::FR, 0x0038E2}, {Region::DE, 0x0038E2}, {Region::US_BETA, 0x0038DC}}},
		{ StrPrintf(Sprites::FRIDAY_ANIMATION, 8),  {{Region::JP, 0x0038D8}, {Region::US, 0x0038EC}, {Region::UK, 0x0038EC}, {Region::FR, 0x0038EC}, {Region::DE, 0x0038EC}, {Region::US_BETA, 0x0038E6}}},
		{ StrPrintf(Sprites::FRIDAY_ANIMATION, 9),  {{Region::JP, 0x0038E2}, {Region::US, 0x0038F6}, {Region::UK, 0x0038F6}, {Region::FR, 0x0038F6}, {Region::DE, 0x0038F6}, {Region::US_BETA, 0x0038F0}}},
		{ StrPrintf(Sprites::FRIDAY_ANIMATION, 10), {{Region::JP, 0x0038EC}, {Region::US, 0x003900}, {Region::UK, 0x003900}, {Region::FR, 0x003900}, {Region::DE, 0x003900}, {Region::US_BETA, 0x0038FA}}},
		{ StrPrintf(Sprites::FRIDAY_ANIMATION, 11), {{Region::JP, 0x0038F6}, {Region::US, 0x00390A}, {Region::UK, 0x00390A}, {Region::FR, 0x00390A}, {Region::DE, 0x00390A}, {Region::US_BETA, 0x003904}}},
		{ StrPrintf(Sprites::FRIDAY_ANIMATION, 12), {{Region::JP, 0x003900}, {Region::US, 0x003914}, {Region::UK, 0x003914}, {Region::FR, 0x003914}, {Region::DE, 0x003914}, {Region::US_BETA, 0x00390E}}},
		{ StrPrintf(Sprites::FRIDAY_ANIMATION, 13), {{Region::JP, 0x00390A}, {Region::US, 0x00391E}, {Region::UK, 0x00391E}, {Region::FR, 0x00391E}, {Region::DE, 0x00391E}, {Region::US_BETA, 0x003918}}},
		{ StrPrintf(Sprites::FRIDAY_ANIMATION, 14), {{Region::JP, 0x003914}, {Region::US, 0x003928}, {Region::UK, 0x003928}, {Region::FR, 0x003928}, {Region::DE, 0x003928}, {Region::US_BETA, 0x003922}}},
		{ StrPrintf(Sprites::FRIDAY_ANIMATION, 15), {{Region::JP, 0x00391E}, {Region::US, 0x003932}, {Region::UK, 0x003932}, {Region::FR, 0x003932}, {Region::DE, 0x003932}, {Region::US_BETA, 0x00392C}}},
	}),
	SECTION
	({
		{ Sprites::SPRITE_SECTION,                   {{Region::JP, {0x120000, 0x1A4400}}, {Region::US, {0x120000, 0x1AF800}}, {Region::UK, {0x120000, 0x1AF800}}, {Region::FR, {0x120000, 0x1A4400}}, {Region::DE, {0x120000, 0x1A4400}}, {Region::US_BETA, {0x120000, 0x1A4400}}}},
		{ Sprites::SPRITE_DATA_SECTION,              {{Region::JP, {0x01A58C, 0x022E00}}, {Region::US, {0x01A5BA, 0x022E80}}, {Region::UK, {0x01A5BA, 0x022E80}}, {Region::FR, {0x01A5AE, 0x022E80}}, {Region::DE, {0x01A5B4, 0x022E80}}, {Region::US_BETA, {0x01A58C, 0x022E00}}}},
		{ Sprites::SPRITE_BEHAVIOUR_SECTION,         {{Region::JP, {0x09B058, 0x09E756}}, {Region::US, {0x09B058, 0x09E75E}}, {Region::UK, {0x09B058, 0x09E75E}}, {Region::FR, {0x09B058, 0x09E75E}}, {Region::DE, {0x09B058, 0x09E75E}}, {Region::US_BETA, {0x09B058, 0x09E75E}}}},
		{ Sprites::ITEM_PROPERTIES_SECTION,          {{Region::JP, {0x02A09C, 0x02A19C}}, {Region::US, {0x029304, 0x029404}}, {Region::UK, {0x029304, 0x029404}}, {Region::FR, {0x028EEA, 0x028FEA}}, {Region::DE, {0x028BD0, 0x028CD0}}, {Region::US_BETA, {0x0291F6, 0x0292F6}}}},
		{ Sprites::INVENTORY_ITEMS_SECTION,          {{Region::JP, {0x00D4F8, 0x00D520}}, {Region::US, {0x00D55C, 0x00D584}}, {Region::UK, {0x00D55C, 0x00D584}}, {Region::FR, {0x00D55C, 0x00D584}}, {Region::DE, {0x00D564, 0x00D58C}}, {Region::US_BETA, {0x00D506, 0x00D52E}}}},
		{ Sprites::EQUIP_INVENTORY_LAYOUT_SECTION,   {{Region::JP, {0x00EE5C, 0x00EE70}}, {Region::US, {0x00ECE0, 0x00ECF4}}, {Region::UK, {0x00ECE0, 0x00ECF4}}, {Region::FR, {0x00EC4A, 0x00EC5E}}, {Region::DE, {0x00EC3E, 0x00EC52}}, {Region::US_BETA, {0x00EC8A, 0x00EC9E}}}},
		{ Sprites::INPUT_PLAYBACK_SECTION,           {{Region::JP, {0x01086A, 0x010ACE}}, {Region::US, {0x01086A, 0x010ACE}}, {Region::UK, {0x01086A, 0x010ACE}}, {Region::FR, {0x01086A, 0x010ACE}}, {Region::DE, {0x01086A, 0x010ACE}}, {Region::US_BETA, {0x01086A, 0x010ACE}}}},
		{ Sprites::FRIDAY_ANIMATION_SECTION,         {{Region::JP, {0x0039F0, 0x003F7E}}, {Region::US, {0x003A04, 0x003F92}}, {Region::UK, {0x003A04, 0x003F92}}, {Region::FR, {0x003A04, 0x003F92}}, {Region::DE, {0x003A04, 0x003F92}}, {Region::US_BETA, {0x0039FE, 0x003F8C}}}},
		{ Sprites::CHARGED_SWORD_BOOST_SECTION,      {{Region::JP, {0x0165A4, 0x0165AC}}, {Region::US, {0x0165C8, 0x0165D0}}, {Region::UK, {0x0165C8, 0x0165D0}}, {Region::FR, {0x0165BC, 0x0165C4}}, {Region::DE, {0x0165BC, 0x0165C4}}, {Region::US_BETA, {0x0165A4, 0x0165AC}}}},
		{ Sprites::ARMOUR_DEFENCE_SECTION,           {{Region::JP, {0x0076B4, 0x0076BE}}, {Region::US, {0x00770E, 0x007718}}, {Region::UK, {0x00770E, 0x007718}}, {Region::FR, {0x00770E, 0x007718}}, {Region::DE, {0x007718, 0x007722}}, {Region::US_BETA, {0x0076C2, 0x0076CC}}}},
		{ Sprites::SPAWN_SPEED_TABLE_SECTION,        {{Region::JP, {0x0195CC, 0x0195D2}}, {Region::US, {0x0195F0, 0x0195F6}}, {Region::UK, {0x0195F0, 0x0195F6}}, {Region::FR, {0x0195E4, 0x0195EA}}, {Region::DE, {0x0195EA, 0x0195F0}}, {Region::US_BETA, {0x0195CC, 0x0195D2}}}},
		{ Sprites::SPAWN_ITEM_LIMIT_CODE, {{Region::JP, {0x019620, 0x01969C}}, {Region::US, {0x019644, 0x0196C0}}, {Region::UK, {0x019644, 0x0196C0}}, {Region::FR, {0x019638, 0x0196B4}}, {Region::DE, {0x01963E, 0x0196BA}}, {Region::US_BETA, {0x019620, 0x01969C}}}},
		{ Sprites::SPAWN_OVERLAP_CODE, {{Region::JP, {0x019A52, 0x019A92}}, {Region::US, {0x019A76, 0x019AB6}}, {Region::UK, {0x019A76, 0x019AB6}}, {Region::FR, {0x019A6A, 0x019AAA}}, {Region::DE, {0x019A70, 0x019AB0}}, {Region::US_BETA, {0x019A52, 0x019A92}}}},
		{ Sprites::SWITCH_SOUND_CODE, {{Region::JP, {0x018BF8, 0x018C08}}, {Region::US, {0x018C1C, 0x018C2C}}, {Region::UK, {0x018C1C, 0x018C2C}}, {Region::FR, {0x018C10, 0x018C20}}, {Region::DE, {0x018C16, 0x018C26}}, {Region::US_BETA, {0x018BF8, 0x018C08}}}},
		{ Sprites::SPAWN_ITEM_DROP_CHANCES_SECTION,  {{Region::JP, {0x0199B2, 0x0199C2}}, {Region::US, {0x0199D6, 0x0199E6}}, {Region::UK, {0x0199D6, 0x0199E6}}, {Region::FR, {0x0199CA, 0x0199DA}}, {Region::DE, {0x0199D0, 0x0199E0}}, {Region::US_BETA, {0x0199B2, 0x0199C2}}}},
		{ Sprites::ENEMY_AI_TABLE_SECTION,           {{Region::JP, {0x1A8418, 0x1A84A6}}, {Region::US, {0x1A8418, 0x1A84A6}}, {Region::UK, {0x1A8418, 0x1A84A6}}, {Region::FR, {0x1A8418, 0x1A84A6}}, {Region::DE, {0x1A8418, 0x1A84A6}}, {Region::US_BETA, {0x1A8418, 0x1A84A6}}}},
		{ Sprites::PHYS_NOLE_STAIRCASE_CODE, {{Region::JP, {0x006454, 0x00656A}}, {Region::US, {0x006482, 0x006598}}, {Region::UK, {0x006482, 0x006598}}, {Region::FR, {0x006482, 0x006598}}, {Region::DE, {0x006482, 0x006598}}, {Region::US_BETA, {0x006462, 0x006578}}}},
		{ Sprites::PHYS_ARRIVAL_CODE, {{Region::JP, {0x002890, 0x002936}}, {Region::US, {0x002896, 0x00293C}}, {Region::UK, {0x002896, 0x00293C}}, {Region::FR, {0x002896, 0x00293C}}, {Region::DE, {0x002896, 0x00293C}}, {Region::US_BETA, {0x002890, 0x002936}}}},
		{ Sprites::PHYS_GODDESS_STATUE_CODE, {{Region::JP, {0x0065E2, 0x00664C}}, {Region::US, {0x006610, 0x00667A}}, {Region::UK, {0x006610, 0x00667A}}, {Region::FR, {0x006610, 0x00667A}}, {Region::DE, {0x006610, 0x00667A}}, {Region::US_BETA, {0x0065F0, 0x00665A}}}},
		{ Sprites::PHYS_FALL_ACCEL_SECTION,          {{Region::JP, {0x0032A0, 0x0032B1}}, {Region::US, {0x0032B4, 0x0032C5}}, {Region::UK, {0x0032B4, 0x0032C5}}, {Region::FR, {0x0032B4, 0x0032C5}}, {Region::DE, {0x0032B4, 0x0032C5}}, {Region::US_BETA, {0x0032AE, 0x0032BF}}}},
		{ Sprites::EQUIP_SWORD_PAL_ITEMS_SECTION, {{Region::JP, {0x00789A, 0x0078A0}}, {Region::US, {0x0078F4, 0x0078FA}}, {Region::UK, {0x0078F4, 0x0078FA}}, {Region::FR, {0x0078F4, 0x0078FA}}, {Region::DE, {0x0078FE, 0x007904}}, {Region::US_BETA, {0x0078A8, 0x0078AE}}}},
		{ Sprites::EQUIP_ARMOUR_PAL_ITEMS_SECTION, {{Region::JP, {0x0078A0, 0x0078A6}}, {Region::US, {0x0078FA, 0x007900}}, {Region::UK, {0x0078FA, 0x007900}}, {Region::FR, {0x0078FA, 0x007900}}, {Region::DE, {0x007904, 0x00790A}}, {Region::US_BETA, {0x0078AE, 0x0078B4}}}},
		{ Sprites::SPRITE_ANIM_FLAGS_LOOKUP_SECTION, {{Region::JP, {0x0107D8, 0x010842}}, {Region::US, {0x0107D8, 0x010842}}, {Region::UK, {0x0107D8, 0x010842}}, {Region::FR, {0x0107D8, 0x010842}}, {Region::DE, {0x0107D8, 0x010842}}, {Region::US_BETA, {0x0107D8, 0x010842}}}},
		{ Sprites::PALETTE_DATA,                     {{Region::JP, {0x1A453A, 0x1A4C8E}}, {Region::US, {0x1A453A, 0x1A4C8E}}, {Region::UK, {0x1A453A, 0x1A4C8E}}, {Region::FR, {0x1A453A, 0x1A4C8E}}, {Region::DE, {0x1A453A, 0x1A4C8E}}, {Region::US_BETA, {0x1A453A, 0x1A4C8E}}}},
		{ Strings::STRING_SECTION,                   {{Region::JP, {0x02B4B8, 0x038600}}, {Region::US, {0x02A884, 0x038600}}, {Region::UK, {0x02A884, 0x038600}}, {Region::FR, {0x02A58E, 0x038600}}, {Region::DE, {0x02A280, 0x038600}}, {Region::US_BETA, {0x02A772, 0x038600}}}},
		{ Strings::HUFFMAN_SECTION,                  {{Region::JP, {0x023834, 0x025562}}, {Region::US, {0x023900, 0x02469C}}, {Region::UK, {0x023900, 0x02469C}}, {Region::FR, {0x023916, 0x024732}}, {Region::DE, {0x02392A, 0x024412}}, {Region::US_BETA, {0x02385C, 0x0245C4}}}},
		{ Strings::SPRITE_TALK_SFX_SECTION,          {{Region::JP, {0x029E62, 0x029EC4}}, {Region::US, {0x0290CA, 0x02912C}}, {Region::UK, {0x0290CA, 0x02912C}}, {Region::FR, {0x028CA0, 0x028D02}}, {Region::DE, {0x028986, 0x0289E8}}, {Region::US_BETA, {0x028FBC, 0x02901E}}}},
		{ Strings::CHARACTER_TALK_SFX_SECTION,       {{Region::JP, {0x029ED6, 0x029EE6}}, {Region::US, {0x02913E, 0x02914E}}, {Region::UK, {0x02913E, 0x02914E}}, {Region::FR, {0x028D14, 0x028D24}}, {Region::DE, {0x0289FA, 0x028A0A}}, {Region::US_BETA, {0x029030, 0x029040}}}},
		{ Strings::SAVE_GAME_LOCATIONS,              {{Region::JP, {0x02A27E, 0x02A2AE}}, {Region::US, {0x0294E6, 0x029516}}, {Region::UK, {0x0294E6, 0x029516}}, {Region::FR, {0x029146, 0x029176}}, {Region::DE, {0x028E2C, 0x028E5C}}, {Region::US_BETA, {0x0293D8, 0x029408}}}},
		{ Strings::STRING_TABLE_DATA,                {{Region::JP, {0x02A2CE, 0x02A700}}, {Region::US, {0x029536, 0x029ACC}}, {Region::UK, {0x029536, 0x029ACC}}, {Region::FR, {0x029196, 0x0297D4}}, {Region::DE, {0x028E7C, 0x0294C6}}, {Region::US_BETA, {0x029428, 0x0299BA}}}},
		{ Strings::INTRO_STRING_DATA,                {{Region::JP, {0x00C538, 0x00CD4A}}, {Region::US, {0x00C59E, 0x00CDAE}}, {Region::UK, {0x00C59E, 0x00CDAE}}, {Region::FR, {0x00C59E, 0x00CDAE}}, {Region::DE, {0x00C5A8, 0x00CDB6}}, {Region::US_BETA, {0x00C546, 0x00CD58}}}},
		{ Strings::END_CREDIT_STRING_SECTION,        {{Region::JP, {0x09ED12, 0x09F62E}}, {Region::US, {0x09ED1A, 0x09F644}}, {Region::UK, {0x09ED1A, 0x09F49C}}, {Region::FR, {0x09ED1A, 0x09F474}}, {Region::DE, {0x09ED1A, 0x09F472}}, {Region::US_BETA, {0x09ED1A, 0x09F636}}}},
		{ Strings::REGION_CHECK_DATA_SECTION,        {{Region::JP, {0x000000, 0x000000}}, {Region::US, {0x11EB4C, 0x120000}}, {Region::UK, {0x11EB4C, 0x120000}}, {Region::FR, {0x11EB4C, 0x120000}}, {Region::DE, {0x11EB4C, 0x120000}}, {Region::US_BETA, {0x000000, 0x000000}}}},
		{ Strings::MISC_SCRIPT_SECTION,              {{Region::JP, {0x0262F4, 0x026C5C}}, {Region::US, {0x02542E, 0x025D96}}, {Region::UK, {0x02542E, 0x025D96}}, {Region::FR, {0x0254F6, 0x025E5E}}, {Region::DE, {0x0251D6, 0x025B3E}}, {Region::US_BETA, {0x025356, 0x025CBE}}}},
		{ Strings::ROOM_CHARACTER_TABLE_SECTION,     {{Region::JP, {0x02659A, 0x0269D2}}, {Region::US, {0x0256D6, 0x025B0C}}, {Region::UK, {0x0256D6, 0x025B0C}}, {Region::FR, {0x02579E, 0x025BD4}}, {Region::DE, {0x02547E, 0x0258B4}}, {Region::US_BETA, {0x0255FC, 0x025A36}}}},
		{ Graphics::LITHOGRAPH_DATA,                 {{Region::JP, {0x038A98, 0x03974E}}, {Region::US, {0x038AAC, 0x039762}}, {Region::UK, {0x038AAC, 0x039762}}, {Region::FR, {0x038A98, 0x03974E}}, {Region::DE, {0x038A98, 0x03974E}}, {Region::US_BETA, {0x038AAC, 0x039762}}}},
		{ Graphics::SEGA_LOGO_DATA,                  {{Region::JP, {0x0386E4, 0x0389D0}}, {Region::US, {0x0386E4, 0x0389D4}}, {Region::UK, {0x0386E4, 0x0389D4}}, {Region::FR, {0x0386E4, 0x0389C0}}, {Region::DE, {0x0386E4, 0x0389C0}}, {Region::US_BETA, {0x0386E4, 0x0389D4}}}},
		{ Graphics::CLIMAX_LOGO_DATA,                {{Region::JP, {0x03DE62, 0x03E52C}}, {Region::US, {0x03DF8A, 0x03E654}}, {Region::UK, {0x03DF8A, 0x03E654}}, {Region::FR, {0x03DF84, 0x03E64E}}, {Region::DE, {0x03E01A, 0x03E6E4}}, {Region::US_BETA, {0x03DF10, 0x03E5DA}}}},
		{ Graphics::GAME_LOAD_DATA,                  {{Region::JP, {0x00FC9E, 0x01007E}}, {Region::US, {0x00FB32, 0x00FF12}}, {Region::UK, {0x00FB32, 0x00FF12}}, {Region::FR, {0x00FA9C, 0x00FE7C}}, {Region::DE, {0x00FA90, 0x00FE70}}, {Region::US_BETA, {0x00FACE, 0x00FEAE}}}},
		{ Graphics::TITLE_DATA,                      {{Region::JP, {0x039EC4, 0x03DDE2}}, {Region::US, {0x039ED8, 0x03DF0A}}, {Region::UK, {0x039ED8, 0x03DF0A}}, {Region::FR, {0x039EC4, 0x03DF04}}, {Region::DE, {0x039EC4, 0x03DF9A}}, {Region::US_BETA, {0x039EE0, 0x03DE90}}}},
		{ Graphics::ISLAND_MAP_DATA,                 {{Region::JP, {0x03EC72, 0x043E10}}, {Region::US, {0x03ED9A, 0x044010}}, {Region::UK, {0x03ED9A, 0x044010}}, {Region::FR, {0x03ED94, 0x044010}}, {Region::DE, {0x03EE58, 0x044010}}, {Region::US_BETA, {0x03ED20, 0x043E10}}}},
		{ Graphics::END_CREDITS_DATA,                {{Region::JP, {0x09FA24, 0x0A0A00}}, {Region::US, {0x09FA3A, 0x0A0A00}}, {Region::UK, {0x09FA3A, 0x0A0A00}}, {Region::FR, {0x09F86A, 0x0A0A00}}, {Region::DE, {0x09F868, 0x0A0A00}}, {Region::US_BETA, {0x09FA2C, 0x0A0A00}}}},
		{ Graphics::HUD_SECTION,                     {{Region::JP, {0x0090EC, 0x009546}}, {Region::US, {0x009152, 0x0095AC}}, {Region::UK, {0x009152, 0x0095AC}}, {Region::FR, {0x009152, 0x0095AC}}, {Region::DE, {0x00915C, 0x0095B6}}, {Region::US_BETA, {0x0090FA, 0x009554}}}},
		{ Graphics::SWORD_FX_SECTION,                {{Region::JP, {0x0079E2, 0x008598}}, {Region::US, {0x007A3C, 0x0085F2}}, {Region::UK, {0x007A3C, 0x0085F2}}, {Region::FR, {0x007A3C, 0x0085F2}}, {Region::DE, {0x007A46, 0x0085FC}}, {Region::US_BETA, {0x0079F0, 0x0085A6}}}},
		{ Graphics::STATUS_FX_SECTION,               {{Region::JP, {0x016EA6, 0x017748}}, {Region::US, {0x016ECA, 0x01776C}}, {Region::UK, {0x016ECA, 0x01776C}}, {Region::FR, {0x016EBE, 0x017760}}, {Region::DE, {0x016EBE, 0x017760}}, {Region::US_BETA, {0x016EA6, 0x017748}}}},
		{ Graphics::DOWN_ARROW_SECTION,              {{Region::JP, {0x023302, 0x023382}}, {Region::US, {0x0233BA, 0x02343A}}, {Region::UK, {0x0233BA, 0x02343A}}, {Region::FR, {0x0233D0, 0x023450}}, {Region::DE, {0x0233E4, 0x023464}}, {Region::US_BETA, {0x0248DC, 0x02495C}}}},
		{ Graphics::RIGHT_ARROW_SECTION,             {{Region::JP, {0x02587A, 0x0258FA}}, {Region::US, {0x0249B4, 0x024A34}}, {Region::UK, {0x0249B4, 0x024A34}}, {Region::FR, {0x024A4A, 0x024ACA}}, {Region::DE, {0x02472A, 0x0247AA}}, {Region::US_BETA, {0x02332A, 0x0233AA}}}},
		{ Graphics::INV_SECTION,                     {{Region::JP, {0x00DBF2, 0x00E28C}}, {Region::US, {0x00DC76, 0x00E110}}, {Region::UK, {0x00DC76, 0x00E110}}, {Region::FR, {0x00DD06, 0x00E07A}}, {Region::DE, {0x00DD02, 0x00E06E}}, {Region::US_BETA, {0x00DC20, 0x00E0BA}}}},
		{ Blocksets::SECTION,                        {{Region::JP, {0x1AF800, 0x1E0000}}, {Region::US, {0x1AF800, 0x1E0000}}, {Region::UK, {0x1AF800, 0x1E0000}}, {Region::FR, {0x1AF800, 0x1E0000}}, {Region::DE, {0x1AF800, 0x1E0000}}, {Region::US_BETA, {0x1AF800, 0x1E0000}}}},
		{ Audio::PCM_BANK_0_SECTION,                 {{Region::JP, {0x1E0000, 0x1E8000}}, {Region::US, {0x1E0000, 0x1E8000}}, {Region::UK, {0x1E0000, 0x1E8000}}, {Region::FR, {0x1E0000, 0x1E8000}}, {Region::DE, {0x1E0000, 0x1E8000}}, {Region::US_BETA, {0x1E0000, 0x1E8000}}}},
		{ Audio::PCM_BANK_1_SECTION,                 {{Region::JP, {0x1E8000, 0x1F0000}}, {Region::US, {0x1E8000, 0x1F0000}}, {Region::UK, {0x1E8000, 0x1F0000}}, {Region::FR, {0x1E8000, 0x1F0000}}, {Region::DE, {0x1E8000, 0x1F0000}}, {Region::US_BETA, {0x1E8000, 0x1F0000}}}},
		// 24 8-byte entries at driver offset 14D4h, within the fixed SoundDriver blob (1F6000h).
		{ Audio::PCM_TABLE_SECTION,                  {{Region::JP, {0x1F74D4, 0x1F7594}}, {Region::US, {0x1F74D4, 0x1F7594}}, {Region::UK, {0x1F74D4, 0x1F7594}}, {Region::FR, {0x1F74D4, 0x1F7594}}, {Region::DE, {0x1F74D4, 0x1F7594}}, {Region::US_BETA, {0x1F74D4, 0x1F7594}}}},
		{ Audio::MUSIC_BANK_3_SECTION,               {{Region::JP, {0x1F0000, 0x1F6000}}, {Region::US, {0x1F0000, 0x1F6000}}, {Region::UK, {0x1F0000, 0x1F6000}}, {Region::FR, {0x1F0000, 0x1F6000}}, {Region::DE, {0x1F0000, 0x1F6000}}, {Region::US_BETA, {0x1F0000, 0x1F6000}}}},
		{ Audio::SOUND_DRIVER_SECTION,               {{Region::JP, {0x1F6000, 0x1F8000}}, {Region::US, {0x1F6000, 0x1F8000}}, {Region::UK, {0x1F6000, 0x1F8000}}, {Region::FR, {0x1F6000, 0x1F8000}}, {Region::DE, {0x1F6000, 0x1F8000}}, {Region::US_BETA, {0x1F6000, 0x1F8000}}}},
		{ Audio::MUSIC_BANK_4_SECTION,               {{Region::JP, {0x1F8000, 0x200000}}, {Region::US, {0x1F8000, 0x200000}}, {Region::UK, {0x1F8000, 0x200000}}, {Region::FR, {0x1F8000, 0x200000}}, {Region::DE, {0x1F8000, 0x200000}}, {Region::US_BETA, {0x1F8000, 0x200000}}}},
		// 32 dw pointers at file offset 0 (right after `org 8000h`).
		{ Audio::MUSIC_BANK_3_TABLE_SECTION,         {{Region::JP, {0x1F0000, 0x1F0040}}, {Region::US, {0x1F0000, 0x1F0040}}, {Region::UK, {0x1F0000, 0x1F0040}}, {Region::FR, {0x1F0000, 0x1F0040}}, {Region::DE, {0x1F0000, 0x1F0040}}, {Region::US_BETA, {0x1F0000, 0x1F0040}}}},
		// 32 dw pointers at file offset 910h (after `org 8910h`, following the included YM instrument data).
		{ Audio::MUSIC_BANK_4_TABLE_SECTION,         {{Region::JP, {0x1F8910, 0x1F8950}}, {Region::US, {0x1F8910, 0x1F8950}}, {Region::UK, {0x1F8910, 0x1F8950}}, {Region::FR, {0x1F8910, 0x1F8950}}, {Region::DE, {0x1F8910, 0x1F8950}}, {Region::US_BETA, {0x1F8910, 0x1F8950}}}},
		// 58 dw pointers (pt_SFX) at driver offset 1594h, immediately after the PCM sample table.
		{ Audio::SFX_TABLE_SECTION,                  {{Region::JP, {0x1F7594, 0x1F7608}}, {Region::US, {0x1F7594, 0x1F7608}}, {Region::UK, {0x1F7594, 0x1F7608}}, {Region::FR, {0x1F7594, 0x1F7608}}, {Region::DE, {0x1F7594, 0x1F7608}}, {Region::US_BETA, {0x1F7594, 0x1F7608}}}},
		{ Audio::INSTRUMENT_PARAMS_SECTION,          {{Region::JP, {0x1F70A3, 0x1F7300}}, {Region::US, {0x1F70A3, 0x1F7300}}, {Region::UK, {0x1F70A3, 0x1F7300}}, {Region::FR, {0x1F70A3, 0x1F7300}}, {Region::DE, {0x1F70A3, 0x1F7300}}, {Region::US_BETA, {0x1F70A3, 0x1F7300}}}},
		{ Tilesets::SECTION,                         {{Region::JP, {0x043E10, 0x09B000}}, {Region::US, {0x044010, 0x09B000}}, {Region::UK, {0x044010, 0x09B000}}, {Region::FR, {0x044010, 0x09B000}}, {Region::DE, {0x044010, 0x09B000}}, {Region::US_BETA, {0x043E10, 0x09B000}}}},
		{ Tilesets::DATA_LOC,                        {{Region::JP, {0x043E10, 0x09B000}}, {Region::US, {0x044010, 0x09B000}}, {Region::UK, {0x044010, 0x09B000}}, {Region::FR, {0x044010, 0x09B000}}, {Region::DE, {0x044010, 0x09B000}}, {Region::US_BETA, {0x043E10, 0x09B000}}}},
		{ Tilesets::INTRO_FONT,                      {{Region::JP, {0x09A2EA, 0x09AA6A}}, {Region::US, {0x09A4EA, 0x09AC6A}}, {Region::UK, {0x09A4EA, 0x09AC6A}}, {Region::FR, {0x09A4EA, 0x09ACAA}}, {Region::DE, {0x09A4EA, 0x09ACAA}}, {Region::US_BETA, {0x09A2EA, 0x09AA6A}}}},
		{ Tilesets::ANIM_DATA_LOC,                   {{Region::JP, {0x009D9E, 0x009E92}}, {Region::US, {0x009E04, 0x009EF8}}, {Region::UK, {0x009E04, 0x009EF8}}, {Region::FR, {0x009E04, 0x009EF8}}, {Region::DE, {0x009E0E, 0x009F02}}, {Region::US_BETA, {0x009DAC, 0x009EA0}}}},
		{ Rooms::ROOM_DATA_SECTION,                  {{Region::JP, {0x0A0A0C, 0x120000}}, {Region::US, {0x0A0A12, 0x11EA64}}, {Region::UK, {0x0A0A12, 0x11EA64}}, {Region::FR, {0x0A0A12, 0x11EA64}}, {Region::DE, {0x0A0A12, 0x11EA64}}, {Region::US_BETA, {0x0A0A0C, 0x120000}}}},
		{ Rooms::ROOM_FALL_DEST,                     {{Region::JP, {0x00A142, 0x00A2F4}}, {Region::US, {0x00A1A8, 0x00A35A}}, {Region::UK, {0x00A1A8, 0x00A35A}}, {Region::FR, {0x00A1A8, 0x00A35A}}, {Region::DE, {0x00A1B2, 0x00A364}}, {Region::US_BETA, {0x00A150, 0x00A302}}}},
		{ Rooms::ROOM_CLIMB_DEST,                    {{Region::JP, {0x00A2F4, 0x00A372}}, {Region::US, {0x00A35A, 0x00A3D8}}, {Region::UK, {0x00A35A, 0x00A3D8}}, {Region::FR, {0x00A35A, 0x00A3D8}}, {Region::DE, {0x00A364, 0x00A3E2}}, {Region::US_BETA, {0x00A302, 0x00A380}}}},
		{ Rooms::ROOM_TRANSITIONS,                   {{Region::JP, {0x00A372, 0x00A5B6}}, {Region::US, {0x00A3D8, 0x00A61C}}, {Region::UK, {0x00A3D8, 0x00A61C}}, {Region::FR, {0x00A3D8, 0x00A61C}}, {Region::DE, {0x00A3E2, 0x00A626}}, {Region::US_BETA, {0x00A380, 0x00A5C4}}}},
		{ Rooms::MISC_WARP_SECTION,                  {{Region::JP, {0x00A142, 0x00A5B6}}, {Region::US, {0x00A1A8, 0x00A61C}}, {Region::UK, {0x00A1A8, 0x00A61C}}, {Region::FR, {0x00A1A8, 0x00A61C}}, {Region::DE, {0x00A1B2, 0x00A626}}, {Region::US_BETA, {0x00A150, 0x00A5C4}}}},
		{ Sprites::PALETTE_PROJECTILE_1,             {{Region::JP, {0x1AC468, 0x1AC474}}, {Region::US, {0x1AC468, 0x1AC474}}, {Region::UK, {0x1AC468, 0x1AC474}}, {Region::FR, {0x1AC468, 0x1AC474}}, {Region::DE, {0x1AC468, 0x1AC474}}, {Region::US_BETA, {0x1AC468, 0x1AC474}}}},
		{ Sprites::PALETTE_PROJECTILE_2,             {{Region::JP, {0x1AF5F2, 0x1AF800}}, {Region::US, {0x1AF5F2, 0x1AF800}}, {Region::UK, {0x1AF5F2, 0x1AF800}}, {Region::FR, {0x1AF5F2, 0x1AF800}}, {Region::DE, {0x1AF5F2, 0x1AF800}}, {Region::US_BETA, {0x1AF5F2, 0x1AF800}}}},
		{ Rooms::PALETTE_LAVA,                       {{Region::JP, {0x002608, 0x002628}}, {Region::US, {0x00260E, 0x00262E}}, {Region::UK, {0x00260E, 0x00262E}}, {Region::FR, {0x00260E, 0x00262E}}, {Region::DE, {0x00260E, 0x00262E}}, {Region::US_BETA, {0x002608, 0x002628}}}},
		{ Rooms::PALETTE_LANTERN,                    {{Region::JP, {0x002DAE, 0x002DC8}}, {Region::US, {0x002DB4, 0x002DCE}}, {Region::UK, {0x002DB4, 0x002DCE}}, {Region::FR, {0x002DB4, 0x002DCE}}, {Region::DE, {0x002DB4, 0x002DCE}}, {Region::US_BETA, {0x002DAE, 0x002DC8}}}},
		{ Rooms::PALETTE_WARP,                       {{Region::JP, {0x00E98A, 0x00E9AE}}, {Region::US, {0x00E80E, 0x00E832}}, {Region::UK, {0x00E80E, 0x00E832}}, {Region::FR, {0x00E778, 0x00E79C}}, {Region::DE, {0x00E76C, 0x00E790}}, {Region::US_BETA, {0x00E7B8, 0x00E7DC}}}},
		{ Rooms::CHEST_SECTION,                      {{Region::JP, {0x09E786, 0x09EB94}}, {Region::US, {0x09E78E, 0x09EB9C}}, {Region::UK, {0x09E78E, 0x09EB9C}}, {Region::FR, {0x09E78E, 0x09EB9C}}, {Region::DE, {0x09E78E, 0x09EB9C}}, {Region::US_BETA, {0x09E78E, 0x09EB9C}}}},
		{ Rooms::DOOR_TABLE_SECTION,                 {{Region::JP, {0x009706, 0x009B64}}, {Region::US, {0x00976C, 0x009BCA}}, {Region::UK, {0x00976C, 0x009BCA}}, {Region::FR, {0x00976C, 0x009BCA}}, {Region::DE, {0x009776, 0x009BD4}}, {Region::US_BETA, {0x009714, 0x009B72}}}},
		{ Rooms::GFX_SWAP_SECTION,                   {{Region::JP, {0x004FD0, 0x00600E}}, {Region::US, {0x004FEA, 0x00603C}}, {Region::UK, {0x004FEA, 0x00603C}}, {Region::FR, {0x004FEA, 0x00603C}}, {Region::DE, {0x004FEA, 0x00603C}}, {Region::US_BETA, {0x004FDE, 0x00601C}}}},
		{ Rooms::BIG_TREE_LOCATIONS_SECTION,         {{Region::JP, {0x01A034, 0x01A048}}, {Region::US, {0x01A058, 0x01A06C}}, {Region::UK, {0x01A058, 0x01A06C}}, {Region::FR, {0x01A04C, 0x01A060}}, {Region::DE, {0x01A052, 0x01A066}}, {Region::US_BETA, {0x01A034, 0x01A048}}}},
		{ Rooms::SHOP_LIST_SECTION,                  {{Region::JP, {0x009BDC, 0x009C1C}}, {Region::US, {0x009C42, 0x009C82}}, {Region::UK, {0x009C42, 0x009C82}}, {Region::FR, {0x009C42, 0x009C82}}, {Region::DE, {0x009C4C, 0x009C8C}}, {Region::US_BETA, {0x009BEA, 0x009C2A}}}},
		{ Rooms::LIFESTOCK_SOLD_FLAGS_SECTION,       {{Region::JP, {0x009CB2, 0x009CD0}}, {Region::US, {0x009D18, 0x009D36}}, {Region::UK, {0x009D18, 0x009D36}}, {Region::FR, {0x009D18, 0x009D36}}, {Region::DE, {0x009D22, 0x009D40}}, {Region::US_BETA, {0x009CC0, 0x009CDE}}}},
		{ Rooms::LANTERN_ROOM_FLAGS_SECTION,         {{Region::JP, {0x0087A6, 0x0087D8}}, {Region::US, {0x008800, 0x008832}}, {Region::UK, {0x008800, 0x008832}}, {Region::FR, {0x008800, 0x008832}}, {Region::DE, {0x00880A, 0x00883C}}, {Region::US_BETA, {0x0087B4, 0x0087E6}}}},
		{ Rooms::ROOM_MUSIC_TABLE_SECTION,        {{Region::JP, {0x002A2C, 0x002A40}}, {Region::US, {0x002A32, 0x002A46}}, {Region::UK, {0x002A32, 0x002A46}}, {Region::FR, {0x002A32, 0x002A46}}, {Region::DE, {0x002A32, 0x002A46}}, {Region::US_BETA, {0x002A2C, 0x002A40}}}},
		{ Rooms::ROOM_MUSIC_CODE, {{Region::JP, {0x0029E2, 0x002A26}}, {Region::US, {0x0029E8, 0x002A2C}}, {Region::UK, {0x0029E8, 0x002A2C}}, {Region::FR, {0x0029E8, 0x002A2C}}, {Region::DE, {0x0029E8, 0x002A2C}}, {Region::US_BETA, {0x0029E2, 0x002A26}}}},
		{ Rooms::TREE_WARP_SWAP_CODE, {{Region::JP, {0x004E2C, 0x004E66}}, {Region::US, {0x004E46, 0x004E80}}, {Region::UK, {0x004E46, 0x004E80}}, {Region::FR, {0x004E46, 0x004E80}}, {Region::DE, {0x004E46, 0x004E80}}, {Region::US_BETA, {0x004E3A, 0x004E74}}}},
		{ Rooms::ROOM_TRANSITION_CHECK_CODE, {{Region::JP, {0x00A0E6, 0x00A11A}}, {Region::US, {0x00A14C, 0x00A180}}, {Region::UK, {0x00A14C, 0x00A180}}, {Region::FR, {0x00A14C, 0x00A180}}, {Region::DE, {0x00A156, 0x00A18A}}, {Region::US_BETA, {0x00A0F4, 0x00A128}}}},
		{ Rooms::ROOM_TRANSITION_ORIGINAL_CODE, {{Region::JP, {0x00A11A, 0x00A142}}, {Region::US, {0x00A180, 0x00A1A8}}, {Region::UK, {0x00A180, 0x00A1A8}}, {Region::FR, {0x00A180, 0x00A1A8}}, {Region::DE, {0x00A18A, 0x00A1B2}}, {Region::US_BETA, {0x00A128, 0x00A150}}}},
		{ Rooms::STATE_LOAD_GAME_NEW, {{Region::JP, {0x0026F2, 0x002714}}, {Region::US, {0x0026F8, 0x00271A}}, {Region::UK, {0x0026F8, 0x00271A}}, {Region::FR, {0x0026F8, 0x00271A}}, {Region::DE, {0x0026F8, 0x00271A}}, {Region::US_BETA, {0x0026F2, 0x002714}}}},
		{ Rooms::STATE_CLEAR_GAME_DATA, {{Region::JP, {0x0027AC, 0x00281E}}, {Region::US, {0x0027B2, 0x002824}}, {Region::UK, {0x0027B2, 0x002824}}, {Region::FR, {0x0027B2, 0x002824}}, {Region::DE, {0x0027B2, 0x002824}}, {Region::US_BETA, {0x0027AC, 0x00281E}}}},
		{ Rooms::STATE_LOAD_ROOM, {{Region::JP, {0x00281E, 0x002834}}, {Region::US, {0x002824, 0x00283A}}, {Region::UK, {0x002824, 0x00283A}}, {Region::FR, {0x002824, 0x00283A}}, {Region::DE, {0x002824, 0x00283A}}, {Region::US_BETA, {0x00281E, 0x002834}}}},
		{ Rooms::STATE_SET_ROOM_VISITED, {{Region::JP, {0x002936, 0x002958}}, {Region::US, {0x00293C, 0x00295E}}, {Region::UK, {0x00293C, 0x00295E}}, {Region::FR, {0x00293C, 0x00295E}}, {Region::DE, {0x00293C, 0x00295E}}, {Region::US_BETA, {0x002936, 0x002958}}}},
		{ Rooms::STATE_TEMP_HEALTH_RESTORE, {{Region::JP, {0x002958, 0x002990}}, {Region::US, {0x00295E, 0x002996}}, {Region::UK, {0x00295E, 0x002996}}, {Region::FR, {0x00295E, 0x002996}}, {Region::DE, {0x00295E, 0x002996}}, {Region::US_BETA, {0x002958, 0x002990}}}},
		{ Rooms::STATE_GET_ITEM_QTY, {{Region::JP, {0x029FF8, 0x02A01A}}, {Region::US, {0x029260, 0x029282}}, {Region::UK, {0x029260, 0x029282}}, {Region::FR, {0x028E36, 0x028E58}}, {Region::DE, {0x028B1C, 0x028B3E}}, {Region::US_BETA, {0x029152, 0x029174}}}},
		{ Rooms::STATE_SET_ITEM_QTY, {{Region::JP, {0x02A020, 0x02A04A}}, {Region::US, {0x029288, 0x0292B2}}, {Region::UK, {0x029288, 0x0292B2}}, {Region::FR, {0x028E5E, 0x028E88}}, {Region::DE, {0x028B44, 0x028B6E}}, {Region::US_BETA, {0x02917A, 0x0291A4}}}},
		{ Rooms::STATE_ADD_GOLD, {{Region::JP, {0x0177B8, 0x0177C8}}, {Region::US, {0x0177DC, 0x0177EC}}, {Region::UK, {0x0177DC, 0x0177EC}}, {Region::FR, {0x0177D0, 0x0177E0}}, {Region::DE, {0x0177D0, 0x0177E0}}, {Region::US_BETA, {0x0177B8, 0x0177C8}}}},
		{ Rooms::STATE_SWORD_CHARGE, {{Region::JP, {0x017868, 0x01788A}}, {Region::US, {0x01788C, 0x0178AE}}, {Region::UK, {0x01788C, 0x0178AE}}, {Region::FR, {0x017880, 0x0178A2}}, {Region::DE, {0x017880, 0x0178A2}}, {Region::US_BETA, {0x017868, 0x01788A}}}},
		{ Rooms::STATE_GET_ITEM, {{Region::JP, {0x029F6E, 0x029F9A}}, {Region::US, {0x0291D6, 0x029202}}, {Region::UK, {0x0291D6, 0x029202}}, {Region::FR, {0x028DAC, 0x028DD8}}, {Region::DE, {0x028A92, 0x028ABE}}, {Region::US_BETA, {0x0290C8, 0x0290F4}}}},
		{ Rooms::STATE_INTRO_CONSUME, {{Region::JP, {0x014CF2, 0x014D04}}, {Region::US, {0x014CFE, 0x014D10}}, {Region::UK, {0x014CFE, 0x014D10}}, {Region::FR, {0x014CFE, 0x014D10}}, {Region::DE, {0x014CFE, 0x014D10}}, {Region::US_BETA, {0x014CF2, 0x014D04}}}},
		{ Rooms::STATE_INTRO_END, {{Region::JP, {0x014D16, 0x014D4E}}, {Region::US, {0x014D22, 0x014D5A}}, {Region::UK, {0x014D22, 0x014D5A}}, {Region::FR, {0x014D22, 0x014D5A}}, {Region::DE, {0x014D22, 0x014D5A}}, {Region::US_BETA, {0x014D16, 0x014D4E}}}},
		{ Rooms::STATE_INIT_LOAD_GAME, {{Region::JP, {0x002792, 0x0027AC}}, {Region::US, {0x002798, 0x0027B2}}, {Region::UK, {0x002798, 0x0027B2}}, {Region::FR, {0x002798, 0x0027B2}}, {Region::DE, {0x002798, 0x0027B2}}, {Region::US_BETA, {0x002792, 0x0027AC}}}},
		{ Rooms::STATE_HUD_ITEM, {{Region::JP, {0x016C18, 0x016C26}}, {Region::US, {0x016C3C, 0x016C4A}}, {Region::UK, {0x016C3C, 0x016C4A}}, {Region::FR, {0x016C30, 0x016C3E}}, {Region::DE, {0x016C30, 0x016C3E}}, {Region::US_BETA, {0x016C18, 0x016C26}}}},
		{ Rooms::STATE_DEBUG_MODE_ENABLE, {{Region::JP, {0x000210, 0x000212}}, {Region::US, {0x000210, 0x000212}}, {Region::UK, {0x000210, 0x000212}}, {Region::FR, {0x000210, 0x000212}}, {Region::DE, {0x000210, 0x000212}}, {Region::US_BETA, {0x000210, 0x000212}}}},
		{ Graphics::SEGA_LOGO_PAL,                   {{Region::JP, {0x0386C2, 0x0386D0}}, {Region::US, {0x0386C2, 0x0386D0}}, {Region::UK, {0x0386C2, 0x0386D0}}, {Region::FR, {0x0386C2, 0x0386D0}}, {Region::DE, {0x0386C2, 0x0386D0}}, {Region::US_BETA, {0x0386C2, 0x0386D0}}}},
		{ Graphics::GAME_LOAD_PALETTE,               {{Region::JP, {0x00F828, 0x00F848}}, {Region::US, {0x00F6BC, 0x00F6DC}}, {Region::UK, {0x00F6BC, 0x00F6DC}}, {Region::FR, {0x00F626, 0x00F646}}, {Region::DE, {0x00F61A, 0x00F63A}}, {Region::US_BETA, {0x00F658, 0x00F678}}}},
		{ Graphics::TITLE_PALETTE_BLUE,              {{Region::JP, {0x039AF4, 0x039B2C}}, {Region::US, {0x039B04, 0x039B3C}}, {Region::UK, {0x039B04, 0x039B3C}}, {Region::FR, {0x039AF0, 0x039B28}}, {Region::DE, {0x039AF0, 0x039B28}}, {Region::US_BETA, {0x039B10, 0x039B48}}}},
		{ Graphics::TITLE_PALETTE_YELLOW,            {{Region::JP, {0x039C2C, 0x039C36}}, {Region::US, {0x039C3C, 0x039C46}}, {Region::UK, {0x039C3C, 0x039C46}}, {Region::FR, {0x039C28, 0x039C32}}, {Region::DE, {0x039C28, 0x039C32}}, {Region::US_BETA, {0x039C48, 0x039C52}}}},
		{ Graphics::EQUIP_PAL_SECTION,               {{Region::JP, {0x0078A6, 0x0078D2}}, {Region::US, {0x007900, 0x00792C}}, {Region::UK, {0x007900, 0x00792C}}, {Region::FR, {0x007900, 0x00792C}}, {Region::DE, {0x00790A, 0x007936}}, {Region::US_BETA, {0x0078B4, 0x0078E0}}}},
		{ Graphics::MISC_PAL_SECTION,                {{Region::JP, {0x008FB6, 0x008FE0}}, {Region::US, {0x00901C, 0x009046}}, {Region::UK, {0x00901C, 0x009046}}, {Region::FR, {0x00901C, 0x009046}}, {Region::DE, {0x009026, 0x009050}}, {Region::US_BETA, {0x008FC4, 0x008FEE}}}},
		{ Graphics::INV_ITEM_PAL_SECTION,            {{Region::JP, {0x00783C, 0x00785C}}, {Region::US, {0x007896, 0x0078B6}}, {Region::UK, {0x007896, 0x0078B6}}, {Region::FR, {0x007896, 0x0078B6}}, {Region::DE, {0x0078A0, 0x0078C0}}, {Region::US_BETA, {0x00784A, 0x00786A}}}},
		{ Script::SCRIPT_SECTION,                    {{Region::JP, {0x0286BC, 0x029AFC}}, {Region::US, {0x0277F6, 0x028D64}}, {Region::UK, {0x0277F6, 0x028D64}}, {Region::FR, {0x02791A, 0x028938}}, {Region::DE, {0x0275FA, 0x02861E}}, {Region::US_BETA, {0x02771E, 0x028C56}}}},
		{ Script::CONDITION_CODE_SECTION,             {{Region::JP, {0x010CFE, 0x0120F6}}, {Region::US, {0x010CFE, 0x0120F6}}, {Region::UK, {0x010CFE, 0x0120F6}}, {Region::FR, {0x010CFE, 0x0120F6}}, {Region::DE, {0x010CFE, 0x0120F6}}, {Region::US_BETA, {0x010CFE, 0x0120F6}}}},
		{ Script::ITEM_ARTICLES_SECTION,             {{Region::JP, {0x000000, 0x000000}}, {Region::US, {0x000000, 0x000000}}, {Region::UK, {0x000000, 0x000000}}, {Region::FR, {0x029026, 0x029046}}, {Region::DE, {0x028D0C, 0x028D2C}}, {Region::US_BETA, {0x000000, 0x000000}}}},
		{ Script::ITEM_FOUND_ARTICLE_TABLE_SECTION,  {{Region::JP, {0x000000, 0x000000}}, {Region::US, {0x000000, 0x000000}}, {Region::UK, {0x000000, 0x000000}}, {Region::FR, {0x029078, 0x029082}}, {Region::DE, {0x028D5E, 0x028D68}}, {Region::US_BETA, {0x000000, 0x000000}}}},
		{ Script::ITEM_USE_ARTICLE_TABLE_SECTION,    {{Region::JP, {0x000000, 0x000000}}, {Region::US, {0x000000, 0x000000}}, {Region::UK, {0x000000, 0x000000}}, {Region::FR, {0x029064, 0x02906E}}, {Region::DE, {0x028D4A, 0x028D54}}, {Region::US_BETA, {0x000000, 0x000000}}}}
	})
	{}

	const RomOffsets& RomOffsets::GetInstance()
	{
		static RomOffsets offsets;
		return offsets;
	}

} // namespace Landstalker
