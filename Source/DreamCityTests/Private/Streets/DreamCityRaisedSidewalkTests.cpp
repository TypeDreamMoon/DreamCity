// Copyright DreamMoon. All Rights Reserved.

// A raised road with no sidewalk, a rail on a viaduct, has no sidewalk, kerb or crossing; with one, it has.

#include "DreamCityData.h"
#include "DreamCityLayout.h"
#include "Fixtures/DreamCityLayoutFixture.h"
#include "Fixtures/DreamCityRoadFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityRaisedSidewalkTests
{
	using namespace DreamCityTests;

	/** A layout of roads whose class Rail puts the default crossing at a junction of three. */
	FDreamCityLayoutInput RailInput(const TArray<FDreamCityRoad>& Roads)
	{
		FDreamCityLayoutInput Input;
		Input.City = TEXT("Rail");
		Input.Seed = 5;
		Input.bRecordRecipes = true;
		Input.Lots = TownLotRules();
		Input.Streets.Classes.Add(TEXT("Rail"));
		Input.Roads = Roads;
		return Input;
	}
}

using namespace DreamCityTests;
using namespace DreamCityRaisedSidewalkTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRailNoSidewalkTest, "DreamCity.Streets.Viaduct.ARaisedRoadWithoutSidewalksBakesNoSidewalkNorCrossing",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRailNoSidewalkTest::RunTest(const FString& Parameters)
{
	// A ramp, 8 m wide, that leaves the middle of a street on the ground and climbs to 10 m: a junction of three roads, where
	// the street's legs have their crossings. With no sidewalk the ramp has no sidewalk, kerb or crossing; with one, it has.
	const FDreamCityRoad Street = MakeRoad(TEXT("Street"), { FVector2D(0, 0), FVector2D(200, 0) }, 10.0, 2.0);
	for (const double Sidewalk : { 0.0, 2.0 })
	{
		FDreamCityRoad Ramp = MakeRoad3D(TEXT("Ramp"), { FVector(100, 0, 0), FVector(160, 40, 3), FVector(300, 60, 10) }, 8.0, Sidewalk, 1);
		Ramp.Class = TEXT("Rail");
		const FDreamCityLayout Layout = RunLayout(*this, RailInput({ Street, Ramp }), /*bAllowErrors=*/true);
		const int32 SubEdge = Layout.Network.SubEdges.IndexOfByPredicate([](const FDreamCitySubEdge& Each) { return Each.Layer > 0; });
		if (!TestTrue(TEXT("the ramp is a road"), SubEdge != INDEX_NONE && Layout.Streets.Roads.IsValidIndex(SubEdge)))
		{
			return false;
		}
		const FDreamCityRoadSurface& Road = Layout.Streets.Roads[SubEdge];
		TestEqual(TEXT("it joins the street"), Layout.Network.Nodes[Layout.Network.SubEdges[SubEdge].StartNode].Links.Num(), 3);
		TestTrue(TEXT("its sidewalks are there only if its road has them"), (!Road.LeftSidewalk.IsEmpty() && !Road.RightSidewalk.IsEmpty()) == (Sidewalk > 0));
		TestTrue(TEXT("and its crossing at the street"), !Road.StartCrossing.IsEmpty() == (Sidewalk > 0));

		TArray<FDreamCitySurfaceMesh> Surfaces;
		DreamCity::BakeStreets(Layout, Surfaces);
		double HighestWalk = TNumericLimits<double>::Lowest();
		double HighestCrossing = TNumericLimits<double>::Lowest();
		for (const FDreamCitySurfaceMesh& Surface : Surfaces)
		{
			double& Highest = Surface.Kind == EDreamCitySurfaceKind::Sidewalk ? HighestWalk : HighestCrossing;
			if (Surface.Kind == EDreamCitySurfaceKind::Sidewalk || Surface.Kind == EDreamCitySurfaceKind::Crossing)
			{
				for (const FVector3f& Position : Surface.Positions)
				{
					Highest = FMath::Max(Highest, static_cast<double>(Position.Z));
				}
			}
		}
		// The street's own sidewalks and crossings are at the ground; the ramp's, if it has them, climb to 10 m.
		TestTrue(FString::Printf(TEXT("sidewalks climb the ramp only if it has them (%.0f)"), HighestWalk), (HighestWalk > 300.0) == (Sidewalk > 0));
		TestFalse(TEXT("no crossing is drawn up the ramp"), HighestCrossing > 300.0);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
