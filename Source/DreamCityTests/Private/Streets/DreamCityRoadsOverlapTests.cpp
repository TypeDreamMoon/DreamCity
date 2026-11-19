// Copyright DreamMoon. All Rights Reserved.

// Two roads that do not meet lying on each other are said (DCT5209): a road laid beside another nearer than their widths
// leave room for, and a road ending in another's carriageway with no junction there. Two that cross at a junction, and a
// road over another on a layer of its own, are not.

#include "DreamCityLayout.h"
#include "DreamCityRoadNetwork.h"
#include "DreamCityStreets.h"
#include "Fixtures/DreamCityRoadFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoadsOverlapTest, "DreamCity.Streets.TwoRoadsThatDoNotMeetLyingOnEachOtherAreSaid",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoadsOverlapTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests;

	// A main street 8 m wide with sidewalks of 2 m along Y = 0; another as wide laid 6 m beside it for 100 m, meeting
	// nothing; a lane 6 m wide coming down to end 3 m off the main street's middle, in its carriageway; a street crossing it,
	// meeting it at a junction; and a road over it on a layer of its own.
	FDreamCityLayoutInput Input;
	Input.City = TEXT("Overlaps");
	Input.Roads = {
		MakeRoad(TEXT("Main"), { FVector2D(-200, 0), FVector2D(200, 0) }, 8.0, 2.0),
		MakeRoad(TEXT("Beside"), { FVector2D(-150, 6), FVector2D(-50, 6) }, 8.0, 2.0),
		MakeRoad(TEXT("Lane"), { FVector2D(100, 40), FVector2D(100, 3) }, 6.0, 1.0),
		MakeRoad(TEXT("Cross"), { FVector2D(0, -60), FVector2D(0, 60) }, 8.0, 2.0),
		MakeRoad(TEXT("Over"), { FVector2D(160, -60), FVector2D(160, 60) }, 8.0, 2.0, false, 1),
	};
	const FDreamCityLayout Layout = DreamCity::BuildLayout(Input);
	const FDreamCityNetwork& Network = Layout.Network;
	// The input road each sub-edge was laid from.
	const auto RoadOf = [&Network](const int32 SubEdge)
	{
		const int32 Parent = Network.SubEdges.IsValidIndex(SubEdge) ? Network.SubEdges[SubEdge].ParentIndex : INDEX_NONE;
		return Network.ParentEdges.IsValidIndex(Parent) ? Network.ParentEdges[Parent].Road : INDEX_NONE;
	};
	constexpr int32 Main = 0;
	constexpr int32 Beside = 1;
	constexpr int32 Lane = 2;

	const TArray<FDreamCityRoadsOverlap> Overlaps = DreamCity::RoadsLyingOnEachOther(Network, Layout.Streets);
	for (const FDreamCityRoadsOverlap& Each : Overlaps)
	{
		AddInfo(FString::Printf(TEXT("road %d (input %d) on %s %d (input %d): %.1f m2 about (%.0f m, %.0f m)"), Each.Road, RoadOf(Each.Road), Each.Other != INDEX_NONE ? TEXT("road") : TEXT("junction"),
			Each.Other != INDEX_NONE ? Each.Other : Each.Node, RoadOf(Each.Other), Each.Area / 1.0e4, Each.At.X / 100.0, Each.At.Y / 100.0));
	}
	const auto Between = [&](const int32 A, const int32 B)
	{
		return Overlaps.FindByPredicate([&](const FDreamCityRoadsOverlap& Each)
		{
			return Each.Other != INDEX_NONE && ((RoadOf(Each.Road) == A && RoadOf(Each.Other) == B) || (RoadOf(Each.Road) == B && RoadOf(Each.Other) == A));
		});
	};
	TestEqual(TEXT("two pairs lie on each other"), Overlaps.Num(), 2);
	// Beside the main street: 2 m of each carriageway under the other's, and the 2 m between under both, for 100 m.
	const FDreamCityRoadsOverlap* Laid = Between(Main, Beside);
	if (TestNotNull(TEXT("the street laid beside the main street, on it"), Laid))
	{
		TestTrue(FString::Printf(TEXT("600 m2 of their carriageways under each other (%.1f)"), Laid->Area / 1.0e4), FMath::IsNearlyEqual(Laid->Area / 1.0e4, 600.0, 30.0));
		TestTrue(TEXT("about where it lies"), FMath::Abs(Laid->At.X + 10000.0) < 2000.0 && FMath::Abs(Laid->At.Y - 300.0) < 300.0);
	}
	// The lane's end, a metre of it in the main street's carriageway and the rest on its sidewalk.
	const FDreamCityRoadsOverlap* Ending = Between(Main, Lane);
	if (TestNotNull(TEXT("the lane ending in the main street's carriageway, on it"), Ending))
	{
		TestTrue(FString::Printf(TEXT("20 m2 of it (%.1f)"), Ending->Area / 1.0e4), FMath::IsNearlyEqual(Ending->Area / 1.0e4, 20.0, 2.0));
	}
	TestFalse(TEXT("none of the crossing street, which meets the main street, nor of the road over it"), Overlaps.ContainsByPredicate([&](const FDreamCityRoadsOverlap& Each)
	{
		return RoadOf(Each.Road) > Lane || RoadOf(Each.Other) > Lane;
	}));

	// Each said as the layout is laid, with the two roads.
	TArray<const FDreamCityDiagnostic*> Said;
	for (const FDreamCityDiagnostic& Diagnostic : Layout.Diagnostics)
	{
		if (Diagnostic.Code == TEXT("DCT5209"))
		{
			Said.Add(&Diagnostic);
			AddInfo(Diagnostic.ToString());
		}
	}
	TestEqual(TEXT("each said once"), Said.Num(), 2);
	TestTrue(TEXT("a warning, naming the two roads"), Said.Num() == 2 && Said[0]->Severity == EDreamCityDiagnosticSeverity::Warning && Said[0]->Ids.Num() == 2
		&& Network.FindSubEdge(Said[0]->Ids[0]) != INDEX_NONE && Network.FindSubEdge(Said[0]->Ids[1]) != INDEX_NONE);
	return true;
}

#endif
