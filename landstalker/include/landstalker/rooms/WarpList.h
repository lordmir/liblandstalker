#ifndef _WARP_LIST_H_
#define _WARP_LIST_H_

#include <vector>
#include <cstdint>
#include <list>
#include <map>
#include <utility>
#include <landstalker/main/Rom.h>
#include <landstalker/rooms/RoomIndexMap.h>
#include <filesystem>

namespace Landstalker {

class WarpList
{
public:
	struct Warp
	{
		enum class Type : uint8_t
		{
			NORMAL,
			STAIR_SE,
			STAIR_SW,
			UNKNOWN
		};

		uint16_t room1;
		uint8_t x1;
		uint8_t y1;
		uint16_t room2;
		uint8_t x2;
		uint8_t y2;
		uint8_t x_size;
		uint8_t y_size;
		Type type;

		Warp(const std::vector<uint8_t>& raw);
		Warp() : room1(0xFFFF), x1(0), y1(0), room2(0xFFFF), x2(0), y2(0), x_size(1), y_size(1), type(Type::NORMAL) {}
		std::vector<uint8_t> GetRaw() const;
		bool IsValid() const;
		// The same connection described from the other end: room1/room2 and their
		// coordinates swapped. Which room is room1 is the order of the ROM's warp table; for
		// stairs it decides which way the arrival cell moves, so it is not interchangeable.
		Warp Reversed() const;
		// Exact comparison, including which room is room1.
		bool IsIdentical(const Warp& rhs) const;

		// Orientation-insensitive: a warp and its Reversed() compare equal, as they describe
		// the same connection. Use IsIdentical() where a change of direction must count.
		bool operator==(const Warp& rhs) const;
		bool operator!=(const Warp& rhs) const;
	};

	// Exact, element by element (Warp::IsIdentical): a list whose only change is the
	// direction of one warp is different.
	static bool AreIdentical(const std::vector<Warp>& lhs, const std::vector<Warp>& rhs);

	struct Transition
	{
		Transition(uint16_t src, uint16_t dst, uint16_t flagp)
			: src_rm(src), dst_rm(dst), flag(flagp)
		{}

		Transition(uint16_t src)
			: src_rm(src), dst_rm(0), flag(0)
		{}

		uint16_t src_rm;
		uint16_t dst_rm;
		uint16_t flag;

		bool operator==(const Transition& rhs) const;
		bool operator!=(const Transition& rhs) const;
		bool operator<(const Transition& rhs) const;
		bool operator<=(const Transition& rhs) const;
		bool operator>(const Transition& rhs) const;
		bool operator>=(const Transition& rhs) const;
	};
	WarpList(const std::filesystem::path& warp_path, const std::filesystem::path& fall_dest_path, const std::filesystem::path& climb_dest_path, const std::filesystem::path& transition_path);
	WarpList(const Rom& rom);
	WarpList() = default;

	// Exact: the warps must be identical, in the same order and the same direction.
	bool operator==(const WarpList& rhs) const;
	bool operator!=(const WarpList& rhs) const;

	std::vector<Warp> GetWarpsForRoom(uint16_t room) const;
	static bool HasDuplicateWarps(const std::vector<Warp>& warps);
	// Returns the (i, j) index pairs of warps whose footprint within `room`
	// overlaps another's - e.g. two warps with different destinations that
	// both sit on the same tile, so only one is ever actually reachable.
	static std::vector<std::pair<std::size_t, std::size_t>> FindWarpsWithDuplicatePosition(
		uint16_t room, const std::vector<Warp>& warps);
	// Replaces the warps that touch `room` with `warps`, in place and in order, keeping each
	// warp's direction (room1/room2) as given. Writing back an identical list is a no-op.
	void UpdateWarpsForRoom(uint16_t room, const std::vector<Warp>& warps);
	bool HasFallDestination(uint16_t room) const;
	uint16_t GetFallDestination(uint16_t room) const;
	bool HasClimbDestination(uint16_t room) const;
	uint16_t GetClimbDestination(uint16_t room) const;
	// The room itself, followed by possible pre-transition rooms in reverse table order.
	std::vector<uint16_t> GetPossibleOriginalRooms(uint16_t room) const;
	std::vector<Transition> GetAllTransitionsForRoom(uint16_t room) const;
	std::vector<Transition> GetSrcTransitionsForRoom(uint16_t room) const;
	// Replaces the entries naming `room` (either side) with `data`, in place and in order: the
	// k-th entry naming the room takes data[k] where it stands in the table, so an edit keeps
	// the table's order (see GetTransitionBytes). Extra old entries are erased; extra new ones
	// are appended. Writing back an identical list is a no-op.
	void UpdateTransitionsForRoom(uint16_t room, const std::vector<Transition>& data);
	// Where each of GetAllTransitionsForRoom's entries stands in the table (0 first), in the same
	// order
	std::vector<std::size_t> GetAllTransitionPositionsForRoom(uint16_t room) const;
	// Where UpdateTransitionsForRoom(room, data) would put each of data's count entries (0 first)
	std::vector<std::size_t> GetTransitionPositionsAfterUpdate(uint16_t room, std::size_t count) const;
	// Whether the table read had an entry whose flag bit was past 7: the game takes the bit mod 8
	// (btst on memory), as the flag kept here does, but GetTransitionBytes writes it masked
	bool HasTransitionBitsPast7() const;
	void SetSrcTransitionsForRoom(uint16_t room, const std::vector<Transition>& data);

	void SetHasFallDestination(uint16_t room, bool enabled);
	void SetFallDestination(uint16_t room, uint16_t dest);
	void SetHasClimbDestination(uint16_t room, bool enabled);
	void SetClimbDestination(uint16_t room, uint16_t dest);

	void RemapRooms(const RoomIndexMap& mapping);

	std::vector<uint8_t> GetWarpBytes() const;
	std::vector<uint8_t> GetFallBytes() const;
	std::vector<uint8_t> GetClimbBytes() const;
	std::vector<uint8_t> GetTransitionBytes() const;

private:
	void ProcessWarpList(const std::vector<uint8_t>& bytes);
	void ProcessRouteList(const std::vector<uint8_t>& bytes, std::map<uint16_t, uint16_t>& routes);
	void ProcessTransitionList(const std::vector<uint8_t>& bytes);

	std::vector<Warp> m_warps;
	std::map<uint16_t, uint16_t> m_fall_dests;
	std::map<uint16_t, uint16_t> m_climb_dests;
	std::vector<Transition> m_transitions;
	bool m_transition_bits_past_7 = false;
};

} // namespace Landstalker

#endif // _WARP_LIST_H_
