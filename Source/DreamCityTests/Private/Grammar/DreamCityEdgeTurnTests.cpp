// Copyright DreamMoon. All Rights Reserved.

// edge.start_turn and edge.end_turn: how far the outline turns where a side face begins and where it ends -- 90 at a
// square outside corner, -90 at an inside one -- read anywhere under the face, so a corner piece can tell the two apart.

#include "DreamCityDcgCompiler.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityEdgeTurnTests
{
	using namespace DreamCityTests::Grammar;

	const TCHAR* const TurnSource = TEXT(R"DCG(grammar Turns
{
    Lot  -> extrude(lot.height) Mass
    Mass -> comp(Faces) { Front: Face  Side: Face  Back: Face }
    Face -> split(X) "[Start][Rest]"
    Start(Size = 1m) when edge.start_turn < 0deg -> poly(Material = "inside")
    Start -> poly(Material = "outside")
    Rest(Size = 1m, Scalable) when edge.end_turn < -45deg -> poly(Material = "before_inside")
    Rest -> nil
}
)DCG");

	int32 Count(const FDreamCityGrammarOutput& Output, const TCHAR* Material)
	{
		return Output.Polygons.FilterByPredicate([Material](const FDreamCityGrammarPolygon& Polygon) { return Polygon.Material == FName(Material); }).Num();
	}
}

using namespace DreamCityEdgeTurnTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityEdgeTurnTest, "DreamCity.Grammar.Comp.AFaceReadsHowItsOutlineTurnsWhereItBeginsAndEnds",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityEdgeTurnTest::RunTest(const FString& Parameters)
{
	FDreamCityGrammarIR Turns;
	if (!CompileGrammar(*this, TurnSource, TEXT("Turns"), Turns))
	{
		return false;
	}
	const FDreamCityKit NoKit;
	// An L: five outside corners and one inside, where the fourth edge begins and the third ends.
	const FDreamCityLot L = MakeLot(TEXT("L"), { FVector2D(0, 0), FVector2D(2000, 0), FVector2D(2000, 1000), FVector2D(1000, 1000), FVector2D(1000, 2000), FVector2D(0, 2000) },
		{ EDreamCityEdgeCategory::Front, EDreamCityEdgeCategory::Side, EDreamCityEdgeCategory::Side, EDreamCityEdgeCategory::Side, EDreamCityEdgeCategory::Side, EDreamCityEdgeCategory::Back }, 900.0);
	const FDreamCityGrammarOutput Out = ExpandForTest(L, Turns, NoKit);
	TestEqual(TEXT("one face begins at the inside corner"), Count(Out, TEXT("inside")), 1);
	TestEqual(TEXT("five at outside ones"), Count(Out, TEXT("outside")), 5);
	TestEqual(TEXT("one ends at the inside corner, its cells reading it"), Count(Out, TEXT("before_inside")), 1);

	// A rectangle: no inside corner.
	const FDreamCityGrammarOutput Box = ExpandForTest(MakeRectLot(TEXT("Box"), FVector2D(0, 0), 0.0, 2000.0, 1000.0, 900.0), Turns, NoKit);
	TestEqual(TEXT("a rectangle's corners all outside"), Count(Box, TEXT("outside")), 4);
	TestEqual(TEXT("none inside"), Count(Box, TEXT("inside")) + Count(Box, TEXT("before_inside")), 0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
