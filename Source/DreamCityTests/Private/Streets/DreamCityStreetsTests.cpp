// Copyright DreamMoon. All Rights Reserved.

// The streets of a whole layout: every junction and road shaped from the network, and lots cut to the street lines.

#include "DreamCityStreets.h"
#include "Fixtures/DreamCityLayoutFixture.h"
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
