#include <gtest/gtest.h>

#include <landstalker/3d_maps/RoomToTmx.h>
#include <landstalker/3d_maps/RoomToYaml.h>
#include <landstalker/main/GameData.h>
#include <landstalker/main/Rom.h>
#include <landstalker/main/RomLabels.h>
#include <landstalker/rooms/Room.h>
#include <landstalker/rooms/WarpList.h>

#include <yaml-cpp/yaml.h>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <optional>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

using namespace Landstalker;

namespace {

using Warp = WarpList::Warp;

Warp MakeWarp(uint16_t room1, uint8_t x1, uint8_t y1, uint16_t room2, uint8_t x2, uint8_t y2,
	Warp::Type type = Warp::Type::NORMAL)
{
	Warp warp;
	warp.room1 = room1;
	warp.x1 = x1;
	warp.y1 = y1;
	warp.room2 = room2;
	warp.x2 = x2;
	warp.y2 = y2;
	warp.type = type;
	return warp;
}

} // namespace

// These need no ROM.

TEST(WarpDirectionTest, ReversedIsTheSameConnectionButNotIdentical)
{
	const Warp warp = MakeWarp(1, 10, 11, 2, 20, 21, Warp::Type::STAIR_SE);
	const Warp reversed = warp.Reversed();
	EXPECT_EQ(reversed.room1, 2);
	EXPECT_EQ(reversed.x1, 20);
	EXPECT_EQ(reversed.y1, 21);
	EXPECT_EQ(reversed.room2, 1);
	EXPECT_EQ(reversed.x2, 10);
	EXPECT_EQ(reversed.y2, 11);
	EXPECT_TRUE(warp == reversed);
	EXPECT_FALSE(warp.IsIdentical(reversed));
	EXPECT_TRUE(warp.IsIdentical(reversed.Reversed()));
	EXPECT_NE(warp.GetRaw(), reversed.GetRaw());
}

TEST(WarpDirectionTest, DirectionOnlyUpdateTakesEffectAndCountsAsAChange)
{
	WarpList list;
	const Warp stairs = MakeWarp(1, 10, 11, 2, 20, 21, Warp::Type::STAIR_SE);
	const Warp other = MakeWarp(1, 30, 31, 3, 40, 41);
	list.UpdateWarpsForRoom(1, { stairs, other });
	const WarpList before = list;
	ASSERT_TRUE(before == list);

	// Writing back an identical list stays a no-op.
	list.UpdateWarpsForRoom(1, list.GetWarpsForRoom(1));
	EXPECT_TRUE(before == list);
	EXPECT_EQ(before.GetWarpBytes(), list.GetWarpBytes());

	// Only the direction of the first warp changes: it must be stored, in the same slot.
	list.UpdateWarpsForRoom(1, { stairs.Reversed(), other });
	const auto warps = list.GetWarpsForRoom(1);
	ASSERT_EQ(warps.size(), 2u);
	EXPECT_TRUE(warps[0].IsIdentical(stairs.Reversed()));
	EXPECT_TRUE(warps[1].IsIdentical(other));
	EXPECT_FALSE(before == list);
	EXPECT_TRUE(before != list);
	EXPECT_NE(before.GetWarpBytes(), list.GetWarpBytes());

	// The same change made from the other room's side.
	list.UpdateWarpsForRoom(2, { stairs });
	EXPECT_TRUE(before == list);
	EXPECT_EQ(before.GetWarpBytes(), list.GetWarpBytes());
}

TEST(WarpDirectionTest, BothDirectionsOfOneConnectionAreDeduplicated)
{
	WarpList list;
	const Warp warp = MakeWarp(1, 10, 11, 2, 20, 21);
	list.UpdateWarpsForRoom(1, { warp.Reversed(), warp });
	const auto warps = list.GetWarpsForRoom(1);
	ASSERT_EQ(warps.size(), 1u);
	EXPECT_TRUE(warps[0].IsIdentical(warp.Reversed()));
}

// These need a ROM: set LANDSTALKER_ROM_PATH to a Landstalker ROM (e.g. the US release).

class RoomYamlWarpTest : public ::testing::Test
{
protected:
	static void SetUpTestSuite()
	{
		const char* path = std::getenv("LANDSTALKER_ROM_PATH");
		if (path != nullptr && std::filesystem::exists(path))
		{
			s_rom = std::make_unique<Rom>(std::string(path));
		}
	}

	static void TearDownTestSuite()
	{
		s_rom.reset();
	}

	void SetUp() override
	{
		if (!s_rom)
		{
			GTEST_SKIP() << "LANDSTALKER_ROM_PATH not set";
		}
	}

	static std::shared_ptr<GameData> Load()
	{
		return std::make_shared<GameData>(*s_rom);
	}

	// The warp table exactly as the ROM stores it, terminator included.
	static std::vector<uint8_t> RomWarpBytes()
	{
		const uint32_t start = s_rom->read<uint32_t>(RomLabels::Rooms::ROOM_EXITS_PTR);
		uint32_t end = start;
		while (s_rom->read<uint16_t>(end) != 0xFFFF)
		{
			end += 8;
		}
		return s_rom->read_array<uint8_t>(start, end + 2 - start);
	}

	static std::vector<Warp> RomWarps()
	{
		return ParseWarps(RomWarpBytes());
	}

	static std::vector<uint8_t> WarpBytes(const std::shared_ptr<GameData>& gd)
	{
		return gd->GetRoomData()->GetWarpList().GetWarpBytes();
	}

	static std::vector<Warp> ParseWarps(const std::vector<uint8_t>& bytes)
	{
		std::vector<Warp> warps;
		for (std::size_t i = 0; i + 8 <= bytes.size(); i += 8)
		{
			warps.emplace_back(std::vector<uint8_t>(bytes.begin() + i, bytes.begin() + i + 8));
		}
		return warps;
	}

	// The table once any room's warps have really been edited: UpdateWarpsForRoom then drops
	// every entry that only repeats an earlier one in reverse (the ROM has such entries, e.g.
	// both directions of the tree warps). Made here by reversing a warp and reversing it back.
	static std::shared_ptr<GameData> LoadEdited()
	{
		const auto gd = Load();
		for (const auto& warp : RomWarps())
		{
			if (warp.room1 != warp.room2)
			{
				Flip(gd, warp);
				Flip(gd, warp.Reversed());
				break;
			}
		}
		return gd;
	}

	static std::vector<uint8_t> EditedBaselineBytes()
	{
		return WarpBytes(LoadEdited());
	}

	static std::string Export(const std::shared_ptr<GameData>& gd, uint16_t room)
	{
		YAML::Emitter out;
		RoomToYaml::EmitYaml(out, *gd->GetRoomData()->GetRoom(room), gd);
		EXPECT_TRUE(out.good());
		return out.c_str();
	}

	static void Import(const std::shared_ptr<GameData>& gd, const std::string& yaml, uint16_t room)
	{
		ASSERT_TRUE(RoomToYaml::ImportFromYamlText(yaml, RoomToYaml::RoomKey{ room }, gd));
	}

	// The room's map inside an exported document ({<name>: {...}}).
	static YAML::Node RoomNode(YAML::Node& root)
	{
		return root.begin()->second;
	}

	static std::string Emit(const YAML::Node& root)
	{
		YAML::Emitter out;
		out << root;
		return out.c_str();
	}

	// Reverses `warp` (matched exactly) in `gd`, as an editor would from one of its rooms.
	static void Flip(const std::shared_ptr<GameData>& gd, const Warp& warp)
	{
		auto warps = gd->GetRoomData()->GetWarpsForRoom(warp.room1);
		bool found = false;
		for (auto& w : warps)
		{
			if (w.IsIdentical(warp))
			{
				w = w.Reversed();
				found = true;
				break;
			}
		}
		ASSERT_TRUE(found);
		gd->GetRoomData()->SetWarpsForRoom(warp.room1, warps);
	}

	// The first stairs warp between two different rooms that satisfies `pred`.
	template <class Pred>
	static std::optional<Warp> FindStairs(Pred pred)
	{
		for (const auto& warp : RomWarps())
		{
			if ((warp.type == Warp::Type::STAIR_SE || warp.type == Warp::Type::STAIR_SW) &&
				warp.room1 != warp.room2 && pred(warp))
			{
				return warp;
			}
		}
		return std::nullopt;
	}

	static std::unique_ptr<Rom> s_rom;
};

std::unique_ptr<Rom> RoomYamlWarpTest::s_rom;

TEST_F(RoomYamlWarpTest, GameDataWarpTableMatchesRom)
{
	const auto gd = Load();
	EXPECT_EQ(WarpBytes(gd), RomWarpBytes());
	EXPECT_FALSE(gd->GetRoomData()->HasBeenModified());
}

// What an edit drops: only entries that reverse an earlier entry between two different rooms.
// A warp within one room keeps both directions - they are two one-way warps (room 367).
TEST_F(RoomYamlWarpTest, EditDropsOnlyRedundantReversedEntries)
{
	const auto rom = RomWarps();
	const auto edited = ParseWarps(EditedBaselineBytes());
	std::size_t j = 0;
	std::size_t dropped = 0;
	std::size_t same_room_pairs = 0;
	for (std::size_t i = 0; i < rom.size(); ++i)
	{
		const bool reverses_earlier = std::any_of(rom.begin(), rom.begin() + i,
			[&](const Warp& earlier) { return earlier == rom[i] && !earlier.IsIdentical(rom[i]); });
		if (j < edited.size() && edited[j].IsIdentical(rom[i]))
		{
			++j;
			same_room_pairs += reverses_earlier && rom[i].room1 == rom[i].room2;
			EXPECT_FALSE(reverses_earlier && rom[i].room1 != rom[i].room2) << "entry " << i << " kept";
		}
		else
		{
			++dropped;
			EXPECT_TRUE(reverses_earlier && rom[i].room1 != rom[i].room2) << "entry " << i << " dropped";
		}
	}
	EXPECT_EQ(j, edited.size());
	EXPECT_GT(dropped, 0u);
	EXPECT_GT(same_room_pairs, 0u);
}

TEST_F(RoomYamlWarpTest, WriterEmitsDirectionOnEveryWarp)
{
	const auto gd = Load();
	const auto room_data = gd->GetRoomData();
	std::size_t forward = 0;
	std::size_t reverse = 0;
	for (uint16_t room = 0; room < room_data->GetRoomCount(); ++room)
	{
		YAML::Node root = YAML::Load(Export(gd, room));
		const auto node = RoomNode(root);
		const auto warps = room_data->GetWarpsForRoom(room);
		ASSERT_EQ(node["warps"].size(), warps.size()) << "room " << room;
		for (std::size_t i = 0; i < warps.size(); ++i)
		{
			ASSERT_TRUE(node["warps"][i]["direction"].IsDefined()) << "room " << room << " warp " << i;
			const auto direction = node["warps"][i]["direction"].as<std::string>();
			// A warp within one room is forward.
			EXPECT_EQ(direction, warps[i].room1 == room ? "forward" : "reverse") << "room " << room << " warp " << i;
			(direction == "forward" ? forward : reverse)++;
		}
	}
	EXPECT_GT(forward, 0u);
	EXPECT_GT(reverse, 0u);
}

// Export both rooms of a stairs warp, reverse that warp in fresh game data, then import the
// two rooms in either order (or just one of them): the ROM's table comes back byte for byte.
// Run for a warp whose room1 has the lower room number and one whose room1 has the higher.
TEST_F(RoomYamlWarpTest, StairsRoundTripInEitherOrder)
{
	const auto rom_bytes = RomWarpBytes();
	const auto edited_bytes = EditedBaselineBytes();
	const auto lower_first = FindStairs([](const Warp& w) { return w.room1 < w.room2; });
	const auto higher_first = FindStairs([](const Warp& w) { return w.room1 > w.room2; });
	ASSERT_TRUE(lower_first.has_value());
	ASSERT_TRUE(higher_first.has_value());

	for (const auto& stairs : { *lower_first, *higher_first })
	{
		SCOPED_TRACE("stairs " + std::to_string(stairs.room1) + " -> " + std::to_string(stairs.room2));
		const auto source = Load();
		const std::string yaml1 = Export(source, stairs.room1);
		const std::string yaml2 = Export(source, stairs.room2);

		// Fresh game data, both orders: a no-op.
		{
			const auto gd = Load();
			Import(gd, yaml2, stairs.room2);
			Import(gd, yaml1, stairs.room1);
			EXPECT_EQ(WarpBytes(gd), rom_bytes);
		}

		const auto flipped = [&]()
		{
			auto gd = Load();
			Flip(gd, stairs);
			EXPECT_NE(WarpBytes(gd), edited_bytes);
			EXPECT_TRUE(gd->GetRoomData()->HasBeenModified());
			return gd;
		};
		// The flip is a real edit, so the table is compared with the edited baseline (the ROM's
		// table less its redundant reversed entries; see EditDropsOnlyRedundantReversedEntries).
		{
			const auto gd = flipped();
			Import(gd, yaml1, stairs.room1);
			Import(gd, yaml2, stairs.room2);
			EXPECT_EQ(WarpBytes(gd), edited_bytes);
		}
		{
			const auto gd = flipped();
			Import(gd, yaml2, stairs.room2);
			Import(gd, yaml1, stairs.room1);
			EXPECT_EQ(WarpBytes(gd), edited_bytes);
		}
		{
			// room1's file says forward.
			const auto gd = flipped();
			Import(gd, yaml1, stairs.room1);
			EXPECT_EQ(WarpBytes(gd), edited_bytes);
		}
		{
			// room2's file says reverse.
			const auto gd = flipped();
			Import(gd, yaml2, stairs.room2);
			EXPECT_EQ(WarpBytes(gd), edited_bytes);
		}
	}
}

// Every room exported, every warp reversed, every room imported: every direction is back.
// Exported from edited data, as the ROM's redundant reversed entries would otherwise shift the
// table slots on import (they are dropped by the first real edit, before the import).
TEST_F(RoomYamlWarpTest, AllRoomsRoundTripRestoresEveryDirection)
{
	const auto source = LoadEdited();
	const auto room_count = source->GetRoomData()->GetRoomCount();
	std::vector<std::string> yaml;
	for (uint16_t room = 0; room < room_count; ++room)
	{
		yaml.push_back(Export(source, room));
	}

	const auto gd = Load();
	const auto room_data = gd->GetRoomData();
	// Reverse each warp once, from the room with the lower number.
	for (uint16_t room = 0; room < room_count; ++room)
	{
		auto warps = room_data->GetWarpsForRoom(room);
		for (auto& warp : warps)
		{
			if (std::min(warp.room1, warp.room2) == room)
			{
				warp = warp.Reversed();
			}
		}
		room_data->SetWarpsForRoom(room, warps);
	}
	// The edits drop the ROM's redundant reversed entries (see
	// EditDropsOnlyRedundantReversedEntries); everything else is now reversed, in place.
	const auto edited_bytes = EditedBaselineBytes();
	const auto flipped_bytes = WarpBytes(gd);
	ASSERT_EQ(flipped_bytes.size(), edited_bytes.size());
	const auto edited = ParseWarps(edited_bytes);
	const auto flipped = ParseWarps(flipped_bytes);
	for (std::size_t i = 0; i < edited.size(); ++i)
	{
		EXPECT_TRUE(flipped[i].IsIdentical(edited[i].Reversed())) << "entry " << i;
	}
	// Edited project data no longer compares equal to the original.
	EXPECT_FALSE(source->GetRoomData()->GetWarpList() == room_data->GetWarpList());

	for (uint16_t room = room_count; room-- > 0;)
	{
		Import(gd, yaml[room], room);
	}
	const auto restored = ParseWarps(WarpBytes(gd));
	ASSERT_EQ(restored.size(), edited.size());
	for (std::size_t i = 0; i < edited.size(); ++i)
	{
		EXPECT_TRUE(restored[i].IsIdentical(edited[i])) << "entry " << i << ": rooms " << restored[i].room1
			<< " (" << int(restored[i].x1) << "," << int(restored[i].y1) << ") -> " << restored[i].room2
			<< " (" << int(restored[i].x2) << "," << int(restored[i].y2) << "), expected " << edited[i].room1
			<< " (" << int(edited[i].x1) << "," << int(edited[i].y1) << ") -> " << edited[i].room2
			<< " (" << int(edited[i].x2) << "," << int(edited[i].y2) << ")";
	}
	EXPECT_EQ(WarpBytes(gd), edited_bytes);
}

// A file written before 'direction' existed keeps the direction the room's matching warps
// already have; a warp with no match is forward (this room is room1), as such files were read.
TEST_F(RoomYamlWarpTest, MissingDirectionKeepsExistingDirection)
{
	const auto rom_bytes = RomWarpBytes();
	// A room that is room2 of a stairs warp and has at least one other warp.
	const auto source = Load();
	std::optional<Warp> stairs;
	for (const auto& candidate : RomWarps())
	{
		if ((candidate.type == Warp::Type::STAIR_SE || candidate.type == Warp::Type::STAIR_SW) &&
			candidate.room1 != candidate.room2 &&
			source->GetRoomData()->GetWarpsForRoom(candidate.room2).size() >= 2)
		{
			stairs = candidate;
			break;
		}
	}
	ASSERT_TRUE(stairs.has_value());
	const uint16_t room = stairs->room2;

	YAML::Node root = YAML::Load(Export(source, room));
	auto warps_node = RoomNode(root)["warps"];
	for (auto warp_node : warps_node)
	{
		ASSERT_TRUE(warp_node.remove("direction"));
	}
	const std::string legacy = Emit(root);
	ASSERT_EQ(legacy.find("direction"), std::string::npos);

	{
		// Unchanged game data: the ROM's table.
		const auto gd = Load();
		Import(gd, legacy, room);
		EXPECT_EQ(WarpBytes(gd), rom_bytes);
	}
	{
		// The stairs reversed beforehand stay reversed: the file doesn't say otherwise.
		const auto gd = Load();
		Flip(gd, *stairs);
		const auto before = WarpBytes(gd);
		Import(gd, legacy, room);
		EXPECT_EQ(WarpBytes(gd), before);
	}
	{
		// Another warp of the room is edited, so the room's list is rewritten: the stairs
		// keep their direction, the edited warp (no longer matching anything) is forward.
		const auto original = source->GetRoomData()->GetWarpsForRoom(room);
		std::size_t stairs_index = original.size();
		for (std::size_t i = 0; i < original.size(); ++i)
		{
			if (original[i].IsIdentical(*stairs))
			{
				stairs_index = i;
			}
		}
		ASSERT_LT(stairs_index, original.size());
		const std::size_t edited = stairs_index == 0 ? 1 : 0;
		YAML::Node edited_root = YAML::Load(legacy);
		auto edited_warp = RoomNode(edited_root)["warps"][edited];
		edited_warp["destination"]["x"] = edited_warp["destination"]["x"].as<int>() + 1;

		const auto gd = Load();
		Import(gd, Emit(edited_root), room);
		const auto warps = gd->GetRoomData()->GetWarpsForRoom(room);
		ASSERT_EQ(warps.size(), original.size());
		EXPECT_TRUE(warps[stairs_index].IsIdentical(*stairs));
		EXPECT_EQ(warps[edited].room1, room);
		for (std::size_t i = 0; i < warps.size(); ++i)
		{
			if (i != edited)
			{
				EXPECT_TRUE(warps[i].IsIdentical(original[i])) << "warp " << i;
			}
		}
	}
}

// Re-importing every room's own, unedited export leaves the warps as they are, with or without the
// 'direction' keys. Rooms that hold both orientations of one connection (e.g. 114, 123, 367)
// must get both back from a file without the keys, where both entries read the same.
TEST_F(RoomYamlWarpTest, UneditedReimportIsANoOp)
{
	const auto rom_bytes = RomWarpBytes();
	const auto source = Load();
	const auto room_count = source->GetRoomData()->GetRoomCount();
	for (const bool legacy : { false, true })
	{
		const auto gd = Load();
		for (uint16_t room = 0; room < room_count; ++room)
		{
			std::string yaml = Export(source, room);
			if (legacy)
			{
				YAML::Node root = YAML::Load(yaml);
				auto warps_node = RoomNode(root)["warps"];
				if (warps_node.IsDefined())
				{
					for (auto warp_node : warps_node)
					{
						warp_node.remove("direction");
					}
				}
				yaml = Emit(root);
				ASSERT_EQ(yaml.find("direction:"), std::string::npos) << "room " << room;
			}
			Import(gd, yaml, room);
			// The bytes hold every field of every warp, so equal bytes mean an identical warp
			// list (the warp part of WarpList::operator==). Any change, the table-wide drop of
			// redundant reversed entries included, would show here.
			ASSERT_EQ(WarpBytes(gd), rom_bytes) << (legacy ? "legacy" : "current") << " file, room " << room;
		}
	}
}

TEST_F(RoomYamlWarpTest, DirectionReverseFlipsTheEntry)
{
	const auto edited_bytes = EditedBaselineBytes();
	const auto edited_warps = ParseWarps(edited_bytes);
	const auto stairs = FindStairs([](const Warp&) { return true; });
	ASSERT_TRUE(stairs.has_value());
	const uint16_t room = stairs->room1;

	const auto source = Load();
	const auto original = source->GetRoomData()->GetWarpsForRoom(room);
	std::size_t index = original.size();
	for (std::size_t i = 0; i < original.size(); ++i)
	{
		if (original[i].IsIdentical(*stairs))
		{
			index = i;
		}
	}
	ASSERT_LT(index, original.size());

	YAML::Node root = YAML::Load(Export(source, room));
	auto warp_node = RoomNode(root)["warps"][index];
	ASSERT_EQ(warp_node["direction"].as<std::string>(), "forward");
	warp_node["direction"] = "reverse";

	const auto gd = Load();
	Import(gd, Emit(root), room);
	const auto warps = gd->GetRoomData()->GetWarpsForRoom(room);
	ASSERT_EQ(warps.size(), original.size());
	EXPECT_TRUE(warps[index].IsIdentical(stairs->Reversed()));
	EXPECT_TRUE(gd->GetRoomData()->HasBeenModified());

	// The same table slot now holds the reversed entry; nothing else changed.
	std::size_t slot = edited_warps.size();
	for (std::size_t i = 0; i < edited_warps.size(); ++i)
	{
		if (edited_warps[i].IsIdentical(*stairs))
		{
			slot = i;
			break;
		}
	}
	ASSERT_LT(slot, edited_warps.size());
	auto expected = edited_bytes;
	const auto raw = stairs->Reversed().GetRaw();
	std::copy(raw.begin(), raw.end(), expected.begin() + slot * 8);
	EXPECT_EQ(WarpBytes(gd), expected);
}

TEST_F(RoomYamlWarpTest, InvalidDirectionIsAnError)
{
	const auto stairs = FindStairs([](const Warp&) { return true; });
	ASSERT_TRUE(stairs.has_value());
	const uint16_t room = stairs->room1;
	const auto source = Load();
	const auto count = source->GetRoomData()->GetWarpsForRoom(room).size();
	ASSERT_GE(count, 1u);
	const std::size_t last = count - 1;
	const std::string context = "warps[" + std::to_string(last) + "].direction";

	const auto expect_error = [&](const YAML::Node& value)
	{
		YAML::Node root = YAML::Load(Export(source, room));
		RoomNode(root)["warps"][last]["direction"] = value;
		const auto gd = Load();
		try
		{
			RoomToYaml::ImportFromYamlText(Emit(root), RoomToYaml::RoomKey{ room }, gd);
			ADD_FAILURE() << "no error for direction " << Emit(value);
		}
		catch (const std::runtime_error& e)
		{
			EXPECT_NE(std::string(e.what()).find(context), std::string::npos) << e.what();
		}
		// Nothing was applied.
		EXPECT_EQ(WarpBytes(gd), RomWarpBytes());
	};
	expect_error(YAML::Node("sideways"));
	expect_error(YAML::Node("Forward"));
	expect_error(YAML::Node(1));
	YAML::Node sequence(YAML::NodeType::Sequence);
	sequence.push_back("forward");
	expect_error(sequence);
}

// The TMX export records room1/room2; importing it carries the direction through.
TEST_F(RoomYamlWarpTest, TmxRoundTripKeepsDirection)
{
	const auto edited_bytes = EditedBaselineBytes();
	const auto stairs = FindStairs([](const Warp&) { return true; });
	ASSERT_TRUE(stairs.has_value());
	// Unique per run, so test runs for several ROMs can go in parallel.
	const auto dir = std::filesystem::temp_directory_path() /
		("landstalker_warp_direction_" + std::to_string(std::random_device{}()));
	std::filesystem::create_directories(dir);
	const auto source = Load();
	for (const uint16_t room : { stairs->room1, stairs->room2 })
	{
		const auto tmx = (dir / ("room" + std::to_string(room) + ".tmx")).string();
		ASSERT_TRUE(RoomToTmx::ExportToTmx(tmx, room, source, (dir / "blockset.png").string()));
		const auto gd = Load();
		Flip(gd, *stairs);
		ASSERT_TRUE(RoomToTmx::ImportFromTmx(tmx, RoomToYaml::RoomKey{ room }, gd));
		EXPECT_EQ(WarpBytes(gd), edited_bytes) << "room " << room;
	}
	std::filesystem::remove_all(dir);
}
