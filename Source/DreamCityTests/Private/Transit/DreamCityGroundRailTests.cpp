// Copyright DreamMoon. All Rights Reserved.

// A rail line on the ground: laid between walls, the lots keeping off it and no street a fill lays crossing it; where a road
// drawn on the ground crosses it, a level crossing, the rails flush in the road and the beds and walls broken there.

#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "DreamCityTransit.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityGroundRailTests
{
	/** Two avenues, and a tram line on the ground across both, north to south at x = -60 m; a grid round it. */
	const TCHAR* const Town = TEXT(R"DCT(import "@dreamcity/grammars/Box.dcg";

city Grade(Seed = 31)
{
    Boundary = rect(Size = (400m, 300m));
    network {
        South  = line((-210m, 0m), (210m, 0m), Class = Avenue);
        North  = line((-210m, 100m), (210m, 100m), Class = Avenue);
        transit {
            class Tram { Tracks = 2; Spacing = 4m; Width = 8m; Platform = 40m; PlatformWidth = 3m; Speed = 40; }
            Line = line((-60m, -160m, 0m), (-60m, 160m, 0m), Class = Tram, Level = 0);
            station Mid { Line = Line; At = 30%; }
        }
        class Avenue { Width = 12m; Sidewalk = 3m; Lanes = (1, 1); Crossing = 3m; }
        class Local  { Width = 8m; Sidewalk = 2m; }
    }
    district Town { Fill = grid(Cell = (50m, 40m), Class = Local); Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m); Height = 10m; Grammar = Box; }
}
)DCT");
}

using namespace DreamCityGroundRailTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityGroundRailTest, "DreamCity.Transit.Ground.ALineOnTheGroundCrossesItsRoadsAtLevelCrossings",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityGroundRailTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	Files.Texts.Add(TEXT("Cities/Grade.dct"), Town);
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Grade.dct"), DreamCityTests::SmallSources(Files));
	for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
	{
		if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
		{
			AddError(Diagnostic.ToString());
		}
	}
	if (City.HasErrors())
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityLayout& Layout = Built.Layout;
	if (!TestEqual(TEXT("one line, on the ground"), Layout.Transit.Lines.Num(), 1) || !TestEqual(TEXT("on the ground"), Layout.Transit.Lines[0].Layer, 0))
	{
		return false;
	}
	const FDreamCityRail& Line = Layout.Transit.Lines[0];
	const double Corridor = DreamCity::Transit::CorridorHalfWidth(Line);

	// The two avenues cross it, each a level crossing as wide along it as the avenue is street line to street line.
	int32 OnAvenues = 0;
	for (const FDreamCityLevelCrossing& Crossing : Layout.Transit.Crossings)
	{
		const bool bAvenue = FMath::IsNearlyEqual(Crossing.Point.Y, 0.0, 1.0) || FMath::IsNearlyEqual(Crossing.Point.Y, 10000.0, 1.0);
		OnAvenues += bAvenue && FMath::IsNearlyEqual(Crossing.Point.X, -6000.0, 1.0) && FMath::IsNearlyEqual(Crossing.To - Crossing.From, 1800.0, 2.0) ? 1 : 0;
	}
	TestEqual(TEXT("a level crossing at each avenue"), OnAvenues, 2);

	// No street the grid laid crosses it, and the lots keep off it out to its walls.
	int32 Crossed = 0;
	for (const FDreamCityParentEdge& Edge : Layout.Network.ParentEdges)
	{
		if (Edge.Class != TEXT("Local"))
		{
			continue;
		}
		for (int32 Index = 0; Index + 1 < Edge.Points.Num(); ++Index)
		{
			const double X0 = Edge.Points[Index].X;
			const double X1 = Edge.Points[Index + 1].X;
			Crossed += (X0 - -6000.0) * (X1 - -6000.0) < 0.0 ? 1 : 0;
		}
	}
	TestEqual(TEXT("no street the grid laid crosses it"), Crossed, 0);
	int32 OnIt = 0;
	for (const FDreamCityLot& Lot : Layout.Lots)
	{
		for (const FVector2D& Point : Lot.Polygon)
		{
			OnIt += FMath::Abs(Point.X - -6000.0) < Corridor - 1.0 ? 1 : 0;
		}
	}
	TestEqual(TEXT("no lot within its walls"), OnIt, 0);

	// Baked: beds and walls along it but not across the avenues, its rails flush in them.
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	const auto Count = [&Data](const EDreamCitySurfaceKind Kind, TFunctionRef<bool(const FVector&)> Where)
	{
		int32 Found = 0;
		for (const FDreamCitySurfaceMesh& Surface : Data->Surfaces)
		{
			for (int32 Index = 0; Surface.Kind == Kind && Index < Surface.Positions.Num(); ++Index)
			{
				Found += Where(FVector(Surface.Positions[Index])) ? 1 : 0;
			}
		}
		return Found;
	};
	const auto NearLine = [](const FVector& Point) { return FMath::Abs(Point.X - -6000.0) < 700.0; };
	const auto OnAnAvenue = [](const FVector& Point) { return FMath::Abs(Point.Y) < 850.0 || FMath::Abs(Point.Y - 10000.0) < 850.0; };
	TestTrue(TEXT("its beds along it"), Count(EDreamCitySurfaceKind::Trackbed, [&](const FVector& Point) { return NearLine(Point) && !OnAnAvenue(Point); }) > 0);
	TestEqual(TEXT("and none across an avenue"), Count(EDreamCitySurfaceKind::Trackbed, [&](const FVector& Point) { return NearLine(Point) && OnAnAvenue(Point); }), 0);
	// Flush from street line to street line, 9 m either side of the avenue's middle.
	const auto ToStreetLines = [](const FVector& Point) { return FMath::Abs(Point.Y) < 905.0 || FMath::Abs(Point.Y - 10000.0) < 905.0; };
	TestTrue(TEXT("its rails flush in the avenues"), Count(EDreamCitySurfaceKind::Rail, [&](const FVector& Point) { return NearLine(Point) && ToStreetLines(Point) && Point.Z < 5.0; }) > 0);
	TestTrue(TEXT("its walls along it"), Count(EDreamCitySurfaceKind::Viaduct, [&](const FVector& Point)
	{
		return FMath::Abs(FMath::Abs(Point.X - -6000.0) - (DreamCity::Transit::CorridorHalfWidth(Data->Transit.Lines[0]) - DreamCity::CorridorWallThickness * 0.5)) < DreamCity::CorridorWallThickness
			&& FMath::IsNearlyEqual(Point.Z, DreamCity::CorridorWallHeight, 1.0);
	}) > 0);
	TestEqual(TEXT("broken across the avenues"), Count(EDreamCitySurfaceKind::Viaduct, [&](const FVector& Point)
	{
		return NearLine(Point) && (FMath::Abs(Point.Y) < 850.0 || FMath::Abs(Point.Y - 10000.0) < 850.0) && FMath::IsNearlyEqual(Point.Z, DreamCity::CorridorWallHeight, 1.0);
	}), 0);
	TestEqual(TEXT("the bake keeps the crossings"), Data->Transit.Crossings.Num(), Layout.Transit.Crossings.Num());
	return true;
}

#endif
