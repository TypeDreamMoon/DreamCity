// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityData.h"
#include "DreamCityLayout.h"
#include "Fixtures/DreamCityRoadFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityStreetElevationTests
{
	bool CheckSharedVertex(FAutomationTestBase& Test, const FDreamCitySurfaceMesh& Surface, const FVector& Expected)
	{
		const FVector3f Stored(Expected);
		int32 Found = 0;
		bool bSameHeight = true;
		for (const FVector3f& Position : Surface.Positions)
		{
			if (FVector2D(Position.X, Position.Y).Equals(FVector2D(Stored.X, Stored.Y), 0.01))
			{
				++Found;
				bSameHeight &= FMath::IsNearlyEqual(Position.Z, Stored.Z, 0.01f);
			}
		}
		const bool bBoth = Test.TestTrue(FString::Printf(TEXT("road and junction both have a cut vertex at %s"), *Expected.ToString()), Found >= 2);
		return Test.TestTrue(FString::Printf(TEXT("every copy of the cut vertex has Z %.3f"), Expected.Z), bSameHeight) && bBoth;
	}

	bool CheckCross(FAutomationTestBase& Test, const bool bCrossfall, const FVector& Offset = FVector::ZeroVector)
	{
		using namespace DreamCityTests;
		TArray<FDreamCityRoad> Roads = {
			MakeRoad3D(TEXT("Slope"), { FVector(-100, 0, -10), FVector(100, 0, 10) }, 8, 2, 0),
			MakeRoad3D(TEXT("Cross"), { FVector(0, -100, 0), FVector(0, 100, 0) }, 8, 2, 0)
		};
		for (FDreamCityRoad& Road : Roads)
		{
			for (FVector& Point : Road.Points) { Point += Offset; }
		}
		FDreamCityNetworkResult Network = DreamCity::BuildRoadNetwork(Roads, FDreamCityNetworkSettings());
		if (!Test.TestTrue(TEXT("sloping cross built"), Network.bCompleted)) { return false; }
		FDreamCityLayout Layout;
		Layout.Network = MoveTemp(Network.Network);
		Layout.Streets = DreamCity::ShapeStreets(Layout.Network, FDreamCityStreetSettings());
		const int32 Junction = Layout.Network.Nodes.IndexOfByPredicate([](const FDreamCityNode& Node) { return Node.Links.Num() == 4; });
		if (!Test.TestTrue(TEXT("one four-way junction"), Junction != INDEX_NONE)) { return false; }
		if (bCrossfall)
		{
			// Terrain can give the two sides of a cut different heights. Corners must meet both independently.
			for (FDreamCityRoadSurface& Road : Layout.Streets.Roads)
			{
				for (FDreamCityRoadStrip* Strip : { &Road.Carriageway, &Road.LeftSidewalk, &Road.RightSidewalk })
				{
					for (FVector& Point : Strip->Left) { Point.Z += (Point.Y - Offset.Y) * 0.05; }
					for (FVector& Point : Strip->Right) { Point.Z += (Point.Y - Offset.Y) * 0.05; }
				}
			}
		}
		TArray<FDreamCitySurfaceMesh> Surfaces;
		DreamCity::BakeStreets(Layout, Surfaces);
		const FDreamCitySurfaceMesh* Carriageway = Surfaces.FindByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Carriageway; });
		const FDreamCitySurfaceMesh* Sidewalk = Surfaces.FindByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Sidewalk; });
		if (!Test.TestNotNull(TEXT("carriageway baked"), Carriageway) || !Test.TestNotNull(TEXT("sidewalk baked"), Sidewalk)) { return false; }
		bool bOK = true;
		bool bSlopingCut = false;
		for (const FDreamCityNodeLink& Link : Layout.Network.Nodes[Junction].Links)
		{
			const FDreamCityRoadSurface& Road = Layout.Streets.Roads[Link.SubEdge];
			for (const FDreamCityRoadStrip* Strip : { &Road.Carriageway, &Road.LeftSidewalk, &Road.RightSidewalk })
			{
				if (!Test.TestFalse(TEXT("each approach has a strip"), Strip->IsEmpty())) { return false; }
				const bool bCarriageway = Strip == &Road.Carriageway;
				const FVector Lift(0, 0, bCarriageway ? 0.0 : 1.0);
				const FVector Left = Link.bLeaves ? Strip->Left[0] : Strip->Left.Last();
				const FVector Right = Link.bLeaves ? Strip->Right[0] : Strip->Right.Last();
				bSlopingCut |= FMath::Abs(Left.Z - Layout.Network.Nodes[Junction].Position.Z) >= 99.0;
				bOK &= CheckSharedVertex(Test, bCarriageway ? *Carriageway : *Sidewalk, Left + Lift);
				bOK &= CheckSharedVertex(Test, bCarriageway ? *Carriageway : *Sidewalk, Right + Lift);
			}
		}
		Test.TestTrue(TEXT("fixture includes cut heights different from the junction centre"), bSlopingCut);
		return bOK;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySlopingJunctionTest, "DreamCity.Streets.Elevation.SlopedRoadsAndJunctionsShareThreeDimensionalCuts",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySlopingJunctionTest::RunTest(const FString& Parameters)
{
	return DreamCityStreetElevationTests::CheckCross(*this, false);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCrossfallJunctionTest, "DreamCity.Streets.Elevation.CrossfallsMeetBothEndsOfEachSidewalkCut",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCrossfallJunctionTest::RunTest(const FString& Parameters)
{
	return DreamCityStreetElevationTests::CheckCross(*this, true);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLargeWorldJunctionTest, "DreamCity.Streets.Elevation.LargeWorldCrossfallsKeepCutHeightsBeforeFloatStorage",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLargeWorldJunctionTest::RunTest(const FString& Parameters)
{
	// At this distance, storing either XY coordinate as a float moves it by several centimetres.
	return DreamCityStreetElevationTests::CheckCross(*this, true, FVector(100000003.0, 100000005.0, 0.0));
}

#endif // WITH_DEV_AUTOMATION_TESTS
