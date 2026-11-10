// Copyright DreamMoon. All Rights Reserved.

// Crossings between junctions: a road whose class says Midblock has a crossing over it every so far between the crossings at
// its ends -- none within 40 m of them, none further apart than it says -- its paint stopping short of each and no car parked
// on one; each a walkway from the one sidewalk to the other, cut there, at no junction and so with no lights, the road's lanes
// going over it; people's way over the road takes it; and the bake paints it. Where junctions meet at a slant, their
// crossings' bars keep to the carriageway.

#include "DreamCityCity.h"
#include "DreamCityCrossings.h"
#include "DreamCityData.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityMidblockCrossingTests
{
	/** An avenue 400 m long between two streets across it; its class says {Midblock}. */
	const TCHAR* const Town = TEXT(R"DCT(city Midblock(Seed = 4)
{
    Boundary = rect(Size = (560m, 300m));
    network {
        Main = line((-260m, 0m), (260m, 0m), Class = Avenue);
        West = line((-200m, -140m), (-200m, 140m), Class = Street);
        East = line((200m, -140m), (200m, 140m), Class = Street);
        class Avenue { Width = 16m; Sidewalk = 4m; Lanes = (2, 2); Corner = 6m; Crossing = 4m; Parking = 2.5m; Priority = 2; {Midblock} }
        class Street { Width = 8m; Sidewalk = 3m; Lanes = (1, 1); Corner = 5m; Crossing = 3m; }
    }
    district All { Fill = none; }
}
)DCT");

	FDreamCityCompiledCity Compile(FAutomationTestBase& Test, const TCHAR* Midblock, const TCHAR* Shape = nullptr)
	{
		DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
		FString Text = FString(Town).Replace(TEXT("{Midblock}"), Midblock);
		if (Shape)
		{
			Text = Text.Replace(TEXT("East = line((200m, -140m), (200m, 140m), Class = Street);"), Shape);
		}
		Files.Texts.Add(TEXT("Cities/Midblock.dct"), Text);
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Midblock.dct"), DreamCityTests::SmallSources(Files));
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		return City;
	}

	/** The middle of a strip, and how deep it is along its road. */
	FVector Centre(const FDreamCityRoadStrip& Strip)
	{
		return (Strip.Left[0] + Strip.Left.Last() + Strip.Right[0] + Strip.Right.Last()) * 0.25;
	}

	/** The avenue's piece between the two streets. */
	int32 MiddleOfMain(const FDreamCityLayout& Layout)
	{
		for (int32 Road = 0; Road < Layout.Streets.Roads.Num(); ++Road)
		{
			const FDreamCityRoadSurface& Surface = Layout.Streets.Roads[Road];
			if (Surface.Carriageway.Left.Num() >= 2 && FMath::Abs(Surface.Carriageway.Left[0].X) < 19500.0 && FMath::Abs(Surface.Carriageway.Left.Last().X) < 19500.0
				&& FMath::Abs(Surface.Carriageway.Left[0].Y) < 2000.0)
			{
				return Road;
			}
		}
		return INDEX_NONE;
	}
}

using namespace DreamCityMidblockCrossingTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityMidblockCrossingsTest, "DreamCity.Streets.Midblock.ARoadIsCrossedEverySoFarBetweenItsJunctions",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityMidblockCrossingsTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = Compile(*this, TEXT("Midblock = 80m;"));
	if (City.HasErrors())
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityLayout& Layout = Built.Layout;
	const int32 Road = MiddleOfMain(Layout);
	if (!TestTrue(TEXT("the avenue between the streets"), Road != INDEX_NONE))
	{
		for (const FDreamCityRoadSurface& Each : Layout.Streets.Roads)
		{
			if (Each.Carriageway.Left.Num() >= 2)
			{
				AddInfo(FString::Printf(TEXT("road %s from %s to %s"), *Each.SubEdge.ToString(), *Each.Carriageway.Left[0].ToString(), *Each.Carriageway.Left.Last().ToString()));
			}
		}
		return false;
	}
	const FDreamCityRoadSurface& Surface = Layout.Streets.Roads[Road];
	const TArray<FDreamCityRoadStrip>& Mids = Surface.MidCrossings;
	// Some 370 m between the streets' crossings: crossed four times, some 74 m apart.
	TestEqual(TEXT("four crossings between the junctions"), Mids.Num(), 4);
	const FVector WestCrossing = Centre(Surface.StartCrossing.Left.Num() >= 2 ? Surface.StartCrossing : Surface.EndCrossing);
	const FVector EastCrossing = Centre(Surface.StartCrossing.Left.Num() >= 2 ? Surface.EndCrossing : Surface.StartCrossing);
	TArray<double> Xs = { FMath::Min(WestCrossing.X, EastCrossing.X) };
	for (const FDreamCityRoadStrip& Mid : Mids)
	{
		Xs.Add(Centre(Mid).X);
		TestTrue(TEXT("a crossing as deep as the class's"), FMath::IsNearlyEqual(FVector::Dist2D(Mid.Left[0], Mid.Left.Last()), 400.0, 2.0));
	}
	Xs.Add(FMath::Max(WestCrossing.X, EastCrossing.X));
	Xs.Sort();
	for (int32 Index = 0; Index + 1 < Xs.Num(); ++Index)
	{
		const double Apart = Xs[Index + 1] - Xs[Index];
		TestTrue(FString::Printf(TEXT("none further apart than 80 m, nor within 40 m of a junction's (%.0f cm)"), Apart), Apart <= 8000.0 + 1.0 && Apart >= 4000.0);
	}
	// The paint stops short of each, and no car is parked on one.
	for (const FDreamCityRoadMarking& Line : Surface.Markings)
	{
		for (const FVector& Point : Line.Points)
		{
			for (const FDreamCityRoadStrip& Mid : Mids)
			{
				TestFalse(TEXT("no paint over a crossing"), FMath::Abs(Point.X - Centre(Mid).X) < 200.0 - 1.0 && Line.Kind != EDreamCityRoadMarking::Stop);
			}
		}
	}
	for (const FDreamCityParkingSpot& Spot : Layout.Traffic.Parking)
	{
		for (const FDreamCityRoadStrip& Mid : Mids)
		{
			TestTrue(TEXT("no car parked on a crossing, nor just short of it"), FMath::Abs(Spot.Location.X - Centre(Mid).X) >= 200.0 + Spot.Length * 0.5 + 499.0 || FMath::Abs(Spot.Location.Y) > 2000.0);
		}
	}

	// A walkway over each, from the one sidewalk to the other, at no junction; the road's four lanes go over it.
	const FDreamCityLaneGraph Lanes(Layout.Traffic);
	const FDreamCityWalkGraph Walks(Layout.Traffic);
	const FDreamCityCrossings Crossings(Layout.Traffic, Lanes, Walks);
	int32 Over = 0;
	for (int32 Walkway = 0; Walkway < Layout.Traffic.Walkways.Num(); ++Walkway)
	{
		const FDreamCityWalkway& Walk = Layout.Traffic.Walkways[Walkway];
		if (!Walk.bMidblock)
		{
			continue;
		}
		++Over;
		TestEqual(TEXT("a crossing"), Walk.Kind, EDreamCityWalkwayKind::Crossing);
		const FDreamCityCrossing* Crossing = Crossings.Find(Walkway);
		if (TestNotNull(TEXT("in the crossings"), Crossing))
		{
			TestEqual(TEXT("at no junction"), Crossing->Node, INDEX_NONE);
			TestEqual(TEXT("its road's four lanes over it"), Crossing->Lanes, 4);
		}
		// Each end a node of the sidewalk, cut there: two pieces of it and the crossing meet.
		for (const int32 End : { Walk.Start, Walk.End })
		{
			int32 Meeting = 0;
			for (const FDreamCityWalkway& Other : Layout.Traffic.Walkways)
			{
				Meeting += Other.Start == End || Other.End == End ? 1 : 0;
			}
			TestEqual(TEXT("two pieces of sidewalk and the crossing meet at its end"), Meeting, 3);
		}
	}
	TestEqual(TEXT("a walkway over each"), Over, Mids.Num());
	TestEqual(TEXT("the walkways are all of one piece"), Walks.NumPieces(), 1);
	// From the one sidewalk to the other halfway along: over the crossing there, not round by a junction.
	const FDreamCityWalkPoint From = Walks.FindNearest(FVector(Centre(Mids[1]).X + 300.0, -1000.0, 0.0), 1000.0);
	const FDreamCityWalkPoint To = Walks.FindNearest(FVector(Centre(Mids[1]).X + 300.0, 1000.0, 0.0), 1000.0);
	if (TestTrue(TEXT("both sidewalks found"), From.Edge != INDEX_NONE && To.Edge != INDEX_NONE))
	{
		const int32 A = Walks.GetEdges()[From.Edge].Start;
		const int32 B = Walks.GetEdges()[To.Edge].Start;
		double Length = 0.0;
		for (const int32 Edge : Walks.FindRoute(A, B))
		{
			Length += Walks.GetEdges()[Edge].Length;
		}
		TestTrue(FString::Printf(TEXT("a short way over (%.0f m)"), Length / 100.0), Length > 0.0 && Length < 12000.0);
	}

	// The bake paints them: more of the crossings' bars than without.
	const auto Bars = [this](const TCHAR* Midblock)
	{
		const FDreamCityCompiledCity Again = Compile(*this, Midblock);
		const FDreamCityBuiltCity Laid = DreamCity::Project::BuildCity(Again);
		const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
		DreamCity::Project::Bake(Again, Laid, *Data, [](const FString&) { return false; });
		const FDreamCitySurfaceMesh* Crossing = Data->Surfaces.FindByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Crossing; });
		return Crossing ? Crossing->Indices.Num() / 3 : 0;
	};
	const int32 With = Bars(TEXT("Midblock = 80m;"));
	const int32 Without = Bars(TEXT(""));
	TestTrue(FString::Printf(TEXT("the bake paints them (%d triangles of bars, %d without)"), With, Without), With > Without);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityMidblockStripsTest, "DreamCity.Streets.Midblock.ItsMedianBusAndBicycleLanesStopShortOfEach",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityMidblockStripsTest::RunTest(const FString& Parameters)
{
	// Painted strips lie on the carriageway as the crossing's bars do: one under the other would flicker. Each stops short of
	// each crossing as the lines do, a piece between each two; the parking, not painted, runs on.
	const FDreamCityCompiledCity City = Compile(*this, TEXT("Midblock = 80m; Median = 2m; BusLane = true; BikeLane = 1.5m;"));
	if (City.HasErrors())
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const int32 Road = MiddleOfMain(Built.Layout);
	if (!TestTrue(TEXT("the avenue between the streets"), Road != INDEX_NONE))
	{
		return false;
	}
	const FDreamCityRoadSurface& Surface = Built.Layout.Streets.Roads[Road];
	const TArray<FDreamCityRoadStrip>& Mids = Surface.MidCrossings;
	TestEqual(TEXT("four crossings between the junctions"), Mids.Num(), 4);
	const auto Along = [](const FDreamCityRoadStrip& Strip)
	{
		TInterval<double> Span(TNumericLimits<double>::Max(), TNumericLimits<double>::Lowest());
		for (const TArray<FVector>* Side : { &Strip.Left, &Strip.Right })
		{
			for (const FVector& Point : *Side)
			{
				Span.Include(Point.X);
			}
		}
		return Span;
	};
	const TPair<const TCHAR*, const TArray<FDreamCityRoadStrip>*> Painted[] = { { TEXT("median"), &Surface.Median }, { TEXT("left bus lane"), &Surface.LeftBusLane },
		{ TEXT("right bus lane"), &Surface.RightBusLane }, { TEXT("left bicycle lane"), &Surface.LeftBikeLane }, { TEXT("right bicycle lane"), &Surface.RightBikeLane } };
	for (const TPair<const TCHAR*, const TArray<FDreamCityRoadStrip>*>& Strips : Painted)
	{
		TestEqual(FString::Printf(TEXT("the %s in a piece between each two crossings"), Strips.Key), Strips.Value->Num(), Mids.Num() + 1);
		for (const FDreamCityRoadStrip& Piece : *Strips.Value)
		{
			const TInterval<double> Covers = Along(Piece);
			for (const FDreamCityRoadStrip& Mid : Mids)
			{
				const TInterval<double> Over = Along(Mid);
				TestTrue(FString::Printf(TEXT("the %s short of each crossing (%.0f..%.0f against %.0f..%.0f)"), Strips.Key, Covers.Min, Covers.Max, Over.Min, Over.Max),
					Covers.Max <= Over.Min - 99.0 || Covers.Min >= Over.Max + 99.0);
			}
		}
	}
	const TInterval<double> Parked = Along(Surface.RightParking);
	TestTrue(TEXT("the parking runs on over them"), Mids.Num() > 0 && Parked.Min < Along(Mids[0]).Min && Along(Mids.Last()).Max < Parked.Max);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySlantCrossingTest, "DreamCity.Streets.Midblock.AJunctionAtASlantKeepsItsCrossingsBarsOnTheCarriageway",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySlantCrossingTest::RunTest(const FString& Parameters)
{
	// The east street crosses the avenue at 50 degrees.
	const FDreamCityCompiledCity City = Compile(*this, TEXT(""), TEXT("East = line((116m, -100m), (284m, 100m), Class = Street);"));
	if (City.HasErrors())
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	const FDreamCitySurfaceMesh* Crossing = Data->Surfaces.FindByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Crossing; });
	const FDreamCitySurfaceMesh* Carriageway = Data->Surfaces.FindByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Carriageway; });
	if (!TestNotNull(TEXT("bars"), Crossing) || !TestNotNull(TEXT("a carriageway"), Carriageway))
	{
		return false;
	}
	// Every corner of every bar over the carriageway, in plan: none out past a kerb.
	const auto OnCarriageway = [Carriageway](const FVector2D& Point)
	{
		for (int32 Index = 0; Index + 2 < Carriageway->Indices.Num(); Index += 3)
		{
			const FVector2D A(FVector(Carriageway->Positions[Carriageway->Indices[Index]]));
			const FVector2D B(FVector(Carriageway->Positions[Carriageway->Indices[Index + 1]]));
			const FVector2D C(FVector(Carriageway->Positions[Carriageway->Indices[Index + 2]]));
			const double Area = FVector2D::CrossProduct(B - A, C - A);
			if (FMath::Abs(Area) < 1.0)
			{
				continue;
			}
			const double Sign = FMath::Sign(Area);
			const double Slack = 2.0;
			const auto Inside = [Sign, Slack](const FVector2D& P, const FVector2D& Q, const FVector2D& X)
			{
				return FVector2D::CrossProduct(Q - P, X - P) * Sign >= -Slack * (Q - P).Size();
			};
			if (Inside(A, B, Point) && Inside(B, C, Point) && Inside(C, A, Point))
			{
				return true;
			}
		}
		return false;
	};
	int32 Off = 0;
	for (const FVector3f& Position : Crossing->Positions)
	{
		Off += OnCarriageway(FVector2D(FVector(Position))) ? 0 : 1;
	}
	TestEqual(FString::Printf(TEXT("every corner of the %d of the bars on the carriageway"), Crossing->Positions.Num()), Off, 0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
