// CodeShape's alternatives and conditional assembly (src/main/CodeShape.h), on hand-written lines:
// ActiveLines keeps the lines a build assembles (if, elseif, else, endif, nested; an elseif's
// condition read only if no branch before it was taken; a stray directive refused), and
// ResolvePairs keeps, of a pair of shapes both found, the one that starts its routine.

#include "../landstalker/src/main/CodeShape.h"

#include <gtest/gtest.h>

#include <map>
#include <stdexcept>
#include <string>
#include <vector>

using namespace Landstalker;

namespace {

// REGION's value by release, as the disassembly's builds define it; any other name is refused
std::function<int64_t(const std::string&)> Build(int64_t region)
{
	return [region](const std::string& name) -> int64_t
	{
		static const std::map<std::string, int64_t> constants = { { "US", 0 }, { "DE", 1 }, { "FR", 2 }, { "JP", 3 } };
		if (name == "REGION")
		{
			return region;
		}
		const auto it = constants.find(name);
		if (it == constants.end())
		{
			throw std::runtime_error("unknown name " + name);
		}
		return it->second;
	};
}

// The lines a build assembles, the blank ones left out
std::vector<std::string> Kept(const std::vector<std::string>& lines, int64_t region)
{
	std::vector<std::string> kept;
	for (const auto& line : CodeShape::ActiveLines(lines, Build(region)))
	{
		if (!line.empty())
		{
			kept.push_back(line);
		}
	}
	return kept;
}

const std::vector<std::string> TITLE = {
	"Title:",
	"\t\tmove.w\t#1,d0",
	"\t\tif REGION=DE",
	"\t\tmove.w\t#2,d1",
	"\t\telseif REGION=FR",
	"\t\tmove.w\t#3,d1",
	"\t\telseif REGION=JP",
	"\t\tmove.w\t#4,d1",
	"\t\telse",
	"\t\tmove.w\t#5,d1",
	"\t\tendif",
	"\t\trts",
};

} // namespace

TEST(CodeShapeActiveLines, ElseIfTakesTheFirstBranchThatHolds)
{
	EXPECT_EQ(Kept(TITLE, 1), (std::vector<std::string>{ "Title:", "\t\tmove.w\t#1,d0", "\t\tmove.w\t#2,d1", "\t\trts" }));
	EXPECT_EQ(Kept(TITLE, 2), (std::vector<std::string>{ "Title:", "\t\tmove.w\t#1,d0", "\t\tmove.w\t#3,d1", "\t\trts" }));
	EXPECT_EQ(Kept(TITLE, 3), (std::vector<std::string>{ "Title:", "\t\tmove.w\t#1,d0", "\t\tmove.w\t#4,d1", "\t\trts" }));
	EXPECT_EQ(Kept(TITLE, 0), (std::vector<std::string>{ "Title:", "\t\tmove.w\t#1,d0", "\t\tmove.w\t#5,d1", "\t\trts" }));
}

TEST(CodeShapeActiveLines, KeepsEachLinesPlace)
{
	const auto active = CodeShape::ActiveLines(TITLE, Build(2));
	ASSERT_EQ(active.size(), TITLE.size());
	EXPECT_EQ(active[5], TITLE[5]);
	EXPECT_TRUE(active[3].empty());
	EXPECT_TRUE(active[4].empty()); // The directive itself
}

TEST(CodeShapeActiveLines, ElseIfAfterATakenBranchIsNotRead)
{
	const std::vector<std::string> lines = {
		"\t\tif REGION=US",
		"\t\tnop",
		"\t\telseif UNDEFINED_NAME",
		"\t\trts",
		"\t\tendif",
	};
	EXPECT_EQ(Kept(lines, 0), (std::vector<std::string>{ "\t\tnop" }));
	EXPECT_THROW(Kept(lines, 1), std::runtime_error);
}

TEST(CodeShapeActiveLines, NestedInAnUnassembledBranch)
{
	const std::vector<std::string> lines = {
		"\t\tif REGION=JP",
		"\t\tif REGION=JP",
		"\t\tnop",
		"\t\telse",
		"\t\trts",
		"\t\tendif",
		"\t\telseif REGION=FR",
		"\t\tif REGION=DE",
		"\t\tnop",
		"\t\telse",
		"\t\trte",
		"\t\tendif",
		"\t\tendif",
		"\t\tmoveq\t#0,d0",
	};
	EXPECT_EQ(Kept(lines, 3), (std::vector<std::string>{ "\t\tnop", "\t\tmoveq\t#0,d0" }));
	EXPECT_EQ(Kept(lines, 2), (std::vector<std::string>{ "\t\trte", "\t\tmoveq\t#0,d0" }));
	EXPECT_EQ(Kept(lines, 0), (std::vector<std::string>{ "\t\tmoveq\t#0,d0" }));
}

TEST(CodeShapeActiveLines, RefusesAStrayDirective)
{
	EXPECT_THROW(Kept({ "\t\telseif REGION=JP" }, 3), std::runtime_error);
	EXPECT_THROW(Kept({ "\t\telse" }, 3), std::runtime_error);
	EXPECT_THROW(Kept({ "\t\tendif" }, 3), std::runtime_error);
}

TEST(CodeShapeAlternatives, ResolvePairsKeepsTheFormThatStartsItsRoutine)
{
	// The long form starts the routine; the short one is found inside it too
	CodeShape::Shape long_form{ "Wait", "wait.asm", "WAIT_LONG",
		{ { "303C {a:w}", "move.w", { "#{a}", "d0" } }, { "323C {b:w}", "move.w", { "#{b}", "d1" } } }, {} };
	CodeShape::Shape short_form{ "Wait", "wait.asm", "WAIT_SHORT", { { "323C {b:w}", "move.w", { "#{b}", "d1" } } }, {} };
	const CodeShape::Alternatives pairs = { { &long_form, &short_form } };
	EXPECT_TRUE(CodeShape::IsAlternative(&long_form, pairs));
	EXPECT_TRUE(CodeShape::IsAlternative(&short_form, pairs));
	CodeShape::Shape other = short_form;
	EXPECT_FALSE(CodeShape::IsAlternative(&other, pairs));

	const std::vector<std::string> with_long = { "Wait:", "\t\tmove.w\t#1,d0", "\t\tmove.w\t#2,d1", "\t\trts" };
	CodeShape::ShapeValues values = { { "WAIT_LONG", { { "a", 1 }, { "b", 2 } } }, { "WAIT_SHORT", { { "b", 2 } } } };
	CodeShape::ResolvePairs(values, pairs, { { "wait.asm", with_long } }, {});
	EXPECT_EQ(values.count("WAIT_LONG"), 1u);
	EXPECT_EQ(values.count("WAIT_SHORT"), 0u);

	// A pair of which one form was found is left alone
	const std::vector<std::string> with_short = { "Wait:", "\t\tmove.w\t#2,d1", "\t\trts" };
	values = { { "WAIT_SHORT", { { "b", 2 } } } };
	CodeShape::ResolvePairs(values, pairs, { { "wait.asm", with_short } }, {});
	EXPECT_EQ(values.count("WAIT_SHORT"), 1u);
}

TEST(CodeShapeActiveLines, DefIsAskedByItsWholeText)
{
	const std::vector<std::string> lines = {
		"\tif ~def(DISABLE_INTRO)",
		"\t\tnop",
		"\telse",
		"\t\trts",
		"\tendif",
		"\tif (REGION=JP)&def( DISABLE_INTRO )",
		"\t\trte",
		"\tendif",
	};
	const auto kept = [&](int64_t defined)
	{
		std::vector<std::string> out;
		for (const auto& line : CodeShape::ActiveLines(lines, [&](const std::string& name) -> int64_t
			{ return name == "def(DISABLE_INTRO)" ? defined : Build(3)(name); }))
		{
			if (!line.empty())
			{
				out.push_back(line);
			}
		}
		return out;
	};
	EXPECT_EQ(kept(0), (std::vector<std::string>{ "\t\tnop" }));
	EXPECT_EQ(kept(1), (std::vector<std::string>{ "\t\trts", "\t\trte" }));
	// A caller that doesn't answer a def refuses it, and one left open is refused
	EXPECT_THROW(Kept(lines, 3), std::runtime_error);
	EXPECT_THROW(Kept({ "\tif def(DISABLE_INTRO", "\tendif" }, 3), std::runtime_error);
}
