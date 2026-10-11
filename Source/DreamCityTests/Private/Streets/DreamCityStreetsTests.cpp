// Copyright DreamMoon. All Rights Reserved.

// The streets of a whole layout: every junction and road shaped from the network, and lots cut to the street lines.

#include "DreamCityRoadNetwork.h"
#include "DreamCityStreets.h"
#include "Fixtures/DreamCityLayoutFixture.h"
#include "Fixtures/DreamCityRoadFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS


namespace DreamCityStreetsTests
{
	bool InRing(const TArray<FVector2D>& Ring, const FVector2D& Point)
	{
		bool bInside = false;
		for (int32 Index = 0, Previous = Ring.Num() - 1; Index < Ring.Num(); Previous = Index++)
		{
			const FVector2D& A = Ring[Index];
			const FVector2D& B = Ring[Previous];
			if ((A.Y > Point.Y) != (B.Y > Point.Y) && Point.X < (B.X - A.X) * (Point.Y - A.Y) / (B.Y - A.Y) + A.X)
			{
				bInside = !bInside;
			}
		}
		return bInside;
	}

	/** How much of the lot lies on the surfaces, sampled every 25 cm, cm2. */
	double AreaOnStreets(const TArray<FVector2D>& Lot, const TArray<TArray<FVector2D>>& Surfaces, const TArray<FBox2D>& SurfaceBounds)
	{
		constexpr double Step = 25.0;
		FBox2D Bounds(ForceInit);
		for (const FVector2D& Point : Lot)
		{
			Bounds += Point;
		}
		double Area = 0;
		for (double Y = Bounds.Min.Y + Step * 0.5; Y < Bounds.Max.Y; Y += Step)
		{
			for (double X = Bounds.Min.X + Step * 0.5; X < Bounds.Max.X; X += Step)
			{
				const FVector2D Point(X, Y);
				if (!InRing(Lot, Point))
				{
					continue;
				}
				for (int32 Index = 0; Index < Surfaces.Num(); ++Index)
				{
					if (SurfaceBounds[Index].IsInside(Point) && InRing(Surfaces[Index], Point))
					{
						Area += Step * Step;
						break;
					}
				}
			}
		}
		return Area;
	}
}

using namespace DreamCityStreetsTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStreetsLotsTest, "DreamCity.Streets.NoLotLiesOnAStreet",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStreetsLotsTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests;
	for (const FDreamCityLayoutInput& Input : { TownInput(), MixedInput() })
	{
		const FDreamCityLayout Layout = RunLayout(*this, Input, /*bAllowErrors=*/true);
		TArray<TArray<FVector2D>> Surfaces;
		for (int32 Node = 0; Node < Layout.Network.Nodes.Num(); ++Node)
		{
			if (Layout.Network.Nodes[Node].Layer == 0)
			{
				Surfaces.Append(Layout.Streets.NodeSurface(Node));
			}
		}
		for (int32 SubEdge = 0; SubEdge < Layout.Network.SubEdges.Num(); ++SubEdge)
		{
			if (Layout.Network.SubEdges[SubEdge].Layer == 0)
			{
				Surfaces.Append(Layout.Streets.RoadSurface(SubEdge));
			}
		}
		TArray<FBox2D> SurfaceBounds;
		for (const TArray<FVector2D>& Surface : Surfaces)
		{
			FBox2D& Box = SurfaceBounds.Emplace_GetRef(ForceInit);
			for (const FVector2D& Point : Surface)
			{
				Box += Point;
			}
		}
		// Lots meet the streets along shared edges; a hand's breadth of overlap there is the arithmetic's, not a lot
		// built on a street.
		int32 Overlaps = 0;
		FString First;
		for (const FDreamCityLot& Lot : Layout.Lots)
		{
			const double Area = AreaOnStreets(Lot.Polygon, Surfaces, SurfaceBounds);
			if (Area > 5000.0)
			{
				First = First.IsEmpty() ? FString::Printf(TEXT("%s, %.1f m2"), *Lot.Id.ToString(), Area / 1.0e4) : First;
				++Overlaps;
			}
		}
		TestEqual(FString::Printf(TEXT("%s: lots on a street (%d lots; first %s)"), *Input.City, Layout.Lots.Num(), *First), Overlaps, 0);
		TestTrue(FString::Printf(TEXT("%s has lots"), *Input.City), Layout.Lots.Num() > 50);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStreetsAimTest, "DreamCity.Streets.ARoadThatBendsInsideItsJunctionIsAimedWhereItGoes",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStreetsAimTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests;

	// A street crossing another, as roads drawn by hand do: 5 m past the crossing it turns 4 degrees east and runs on
	// 95 m. The crossing's corners need 10 m of it and its crossing 3 m more, well past the turn.
	const double Turn = FMath::DegreesToRadians(4.0);
	const FVector2D Far(95.0 * FMath::Sin(Turn), 5.0 + 95.0 * FMath::Cos(Turn));
	FDreamCityNetworkResult Built = DreamCity::BuildRoadNetwork({
		MakeRoad(TEXT("Main"), { FVector2D(-100, 0), FVector2D(100, 0) }, 8.0, 2.0),
		MakeRoad(TEXT("Bent"), { FVector2D(0, -100), FVector2D(0, 5), Far }, 8.0, 2.0),
	}, FDreamCityNetworkSettings());
	const FDreamCityNetwork& Network = Built.Network;
	const FDreamCityStreets Streets = DreamCity::ShapeStreets(Network, FDreamCityStreetSettings());
	for (const FDreamCityDiagnostic& Diagnostic : Streets.Diagnostics)
	{
		AddInfo(Diagnostic.ToString());
	}
	TestFalse(TEXT("no road is cut off its centreline"), Streets.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Code == TEXT("DCT5206"); }));

	// The crossing, and the cut of each road leaving it.
	const int32 Node = Network.Nodes.IndexOfByPredicate([](const FDreamCityNode& Each) { return FVector2D(Each.Position).IsNearlyZero(1.0); });
	if (!TestTrue(TEXT("the roads cross at the origin"), Node != INDEX_NONE && Streets.Junctions[Node].Cuts.Num() == 4))
	{
		return false;
	}
	const auto CutTowards = [&](const FVector2D& Way, int32& OutSubEdge) -> const FDreamCityJunctionCut*
	{
		for (int32 Leg = 0; Leg < Streets.LegLinks[Node].Num(); ++Leg)
		{
			const FDreamCityNodeLink& Link = Network.Nodes[Node].Links[Streets.LegLinks[Node][Leg]];
			const FDreamCitySubEdge& Edge = Network.SubEdges[Link.SubEdge];
			const FVector2D Next(Link.bLeaves ? Edge.Points[1] : Edge.Points[Edge.Points.Num() - 2]);
			if (FVector2D::DotProduct(Next.GetSafeNormal(), Way) > 0.99)
			{
				OutSubEdge = Link.SubEdge;
				return &Streets.Junctions[Node].Cuts[Leg];
			}
		}
		return nullptr;
	};
	int32 North = INDEX_NONE;
	int32 East = INDEX_NONE;
	const FDreamCityJunctionCut* Bent = CutTowards(FVector2D(0, 1), North);
	const FDreamCityJunctionCut* Straight = CutTowards(FVector2D(1, 0), East);
	if (!TestTrue(TEXT("both roads leave the crossing"), Bent && Straight))
	{
		return false;
	}

	// A road straight past its cut leaves along its first stretch, exactly as before.
	const FVector2D StraightCentre = (Straight->Left + Straight->Right) * 0.5;
	TestTrue(TEXT("the straight road is cut on its own line"), FMath::IsNearlyZero(StraightCentre.Y, 1e-6) && StraightCentre.X > 0);

	// The bent one is aimed where it goes: its cut lies on the road as it runs past the turn, not 35 cm off it along its
	// first 5 m, and its surface starts exactly there.
	const FVector2D Centre = (Bent->Left + Bent->Right) * 0.5;
	const auto OffTheRoad = [&Far](const FVector2D& Point)
	{
		return FMath::Min(FMath::PointDistToSegment(FVector(Point, 0), FVector(0, 0, 0), FVector(0, 500, 0)),
			FMath::PointDistToSegment(FVector(Point, 0), FVector(0, 500, 0), FVector(Far * 100.0, 0)));
	};
	const double Along = OffTheRoad(FVector2D(0, Bent->Setback));
	TestTrue(FString::Printf(TEXT("its cut stands %.1f cm off the road, where leaving along its first stretch puts it %.1f cm off"), OffTheRoad(Centre), Along),
		Along > 30.0 && OffTheRoad(Centre) < Along * 0.6);
	const FDreamCityRoadStrip& Way = Streets.Roads[North].Carriageway;
	TestTrue(TEXT("its carriageway starts on the cut"), !Way.IsEmpty() && FVector2D(Way.Left[0]) == Bent->Left && FVector2D(Way.Right[0]) == Bent->Right);
	double Worst = 0;
	for (int32 Row = 0; Row < Way.Left.Num(); ++Row)
	{
		Worst = FMath::Max(Worst, OffTheRoad((FVector2D(Way.Left[Row]) + FVector2D(Way.Right[Row])) * 0.5));
	}
	TestTrue(FString::Printf(TEXT("and it is paved within %.1f cm of where the road was drawn"), Worst), Worst < 25.0);
	TestTrue(TEXT("ending where the road ends"), FVector2D((Way.Left.Last() + Way.Right.Last()) * 0.5).Equals(Far * 100.0, 0.01));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStreetsDrawingTest, "DreamCity.Streets.DrawingsShowTownsWithTheirStreetsAndLots",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStreetsDrawingTest::RunTest(const FString& Parameters)
{
	// Not a check: drawings under Saved/DreamCity/Drawings, for a person to look at.
	using namespace DreamCityTests;
	DrawLayout(*this, TEXT("Streets_Town"), RunLayout(*this, TownInput(), /*bAllowErrors=*/true));
	DrawLayout(*this, TEXT("Streets_Mixed"), RunLayout(*this, MixedInput(), /*bAllowErrors=*/true));
	{
		FDreamCityLayoutInput Shore = TownInput();
		Shore.Roads.Add(MakeBoundary(TEXT("Shore"), { FVector2D(-30, -30), FVector2D(330, -30), FVector2D(330, 230), FVector2D(-30, 230) }));
		Shore.Roads.Add(MakeRoad(TEXT("Lane"), { FVector2D(250, 0), FVector2D(250, 40) }, 6.0, 1.0));
		DrawLayout(*this, TEXT("Streets_Shore"), RunLayout(*this, Shore, /*bAllowErrors=*/true));
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
