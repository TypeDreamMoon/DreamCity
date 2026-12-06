// Copyright DreamMoon. All Rights Reserved.

// A megastructure: one building across two blocks and the avenue between them. Its podium arches over the avenue, which
// runs through it, shopfronts along it; its roof is a deck people walk on, up the stairs from the sidewalks of the streets
// along it; its towers stand on the deck. The .dct says what is wrong with one.

#include "DreamCityData.h"
#include "DreamCityDctCompiler.h"
#include "DreamCityDecks.h"
#include "DreamCityLayout.h"
#include "DreamCityMegastructures.h"
#include "DreamCityPolygon.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityMegastructureTests
{
	/** An avenue between two streets, a megastructure from the one street's line to the other's across it. */
	const TCHAR* const Town = TEXT(R"DCT(import "@dreamcity/grammars/Box.dcg";

city Mega(Seed = 12)
{
    Boundary = rect(Size = (300m, 200m), Center = (0m, 0m));
    network {
        Avenue = line((-160m, 0m), (160m, 0m), Class = Street);
        North  = line((-160m, 60m), (160m, 60m), Class = Lane);
        South  = line((-160m, -60m), (160m, -60m), Class = Lane);
        class Street { Width = 12m; Sidewalk = 3m; }
        class Lane   { Width = 8m; Sidewalk = 3m; }
        class Stair  { Width = 1.6m; Sidewalk = 0m; Foot = true; Piers = 12m; }
    }
    megastructure Hive { Footprint = rect(Size = (100m, 106m), Center = (0m, 0m)); Podium = 15m; Arch = 7m; Grammar = Box; Towers = towers(Count = 2, Size = 20m..24m, Height = 40m); Stairs = Stair; Entrances = 40m; }
    district All { Fill = none; Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 25m, MinArea = 60m2); Height = 12m; Grammar = Box; }
}
)DCT");

	const TCHAR* const Hive = TEXT("megastructure Hive { Footprint = rect(Size = (100m, 106m), Center = (0m, 0m)); Podium = 15m; Arch = 7m; Grammar = Box; Towers = towers(Count = 2, Size = 20m..24m, Height = 40m); Stairs = Stair; Entrances = 40m; }");
}

namespace DreamCityMegastructureTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityMegastructureTest, "DreamCity.Lots.Megastructure.ABuildingAcrossBlocksTheStreetThroughItItsRoofADeckItsTowersOnIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityMegastructureTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	Files.Texts.Add(TEXT("Cities/Mega.dct"), Town);
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Mega.dct"), DreamCityTests::SmallSources(Files));
	for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
	{
		AddError(Diagnostic.ToString());
	}
	if (City.HasErrors())
	{
		return false;
	}
	// A deck its roof, its podium under it, two towers on it, and its stairs on a level of their own up to it.
	const FDreamCityDeckDefinition* Deck = City.Definition.Decks.FindByPredicate([](const FDreamCityDeckDefinition& Each) { return Each.Name == TEXT("Hive"); });
	TestTrue(TEXT("its roof a deck"), Deck && FMath::IsNearlyEqual(Deck->Height, 1500.0));
	const FDreamCityLandmark* Podium = City.Definition.Landmarks.FindByPredicate([](const FDreamCityLandmark& Each) { return Each.Name == TEXT("Hive/podium"); });
	TestTrue(TEXT("its podium under it, arching over the avenue"), Podium && Podium->bUnderDeck && FMath::IsNearlyEqual(Podium->Arch, 700.0));
	TestEqual(TEXT("its towers"), City.Definition.Landmarks.FilterByPredicate([](const FDreamCityLandmark& Each) { return Each.Name.ToString().StartsWith(TEXT("Hive/tower/")); }).Num(), 2);
	TestTrue(TEXT("its stairs asked for, laid once the streets are"), City.Definition.MegastructureStairs.Num() == 1
		&& !City.Definition.Roads.ContainsByPredicate([](const FDreamCityRoad& Road) { return Road.Class == TEXT("Stair"); }));

	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const TArray<FDreamCityParentEdge> Stairs = Built.Layout.Network.ParentEdges.FilterByPredicate([](const FDreamCityParentEdge& Edge) { return Edge.Class == TEXT("Stair"); });
	TestTrue(FString::Printf(TEXT("stairs from the sidewalks up to it (%d)"), Stairs.Num()), Stairs.Num() >= 2 && !Stairs.ContainsByPredicate([](const FDreamCityParentEdge& Edge)
	{
		return Edge.Layer <= 0 || Edge.Points.IsEmpty() || !FMath::IsNearlyEqual(FMath::Min(Edge.Points[0].Z, Edge.Points.Last().Z), 15.0)
			|| !FMath::IsNearlyEqual(FMath::Max(Edge.Points[0].Z, Edge.Points.Last().Z), 1500.0);
	}));
	const TArray<FDreamCityLot>& Lots = Built.Layout.Lots;
	int32 Beside = 0;
	int32 Over = 0;
	int32 Towers = 0;
	int32 Wrong = 0;
	const auto Flag = [this, &Wrong](const bool bBad, const TCHAR* What, const FDreamCityLot& Lot)
	{
		if (bBad)
		{
			++Wrong;
			AddError(FString::Printf(TEXT("%s: lot %s at %.0f, %.0f high"), What, *Lot.Id.ToString(), Lot.BaseZ, Lot.Values.FindRef(DreamCity::LotValues::Height)));
		}
	};
	for (int32 Index = 0; Index < Lots.Num(); ++Index)
	{
		const FDreamCityLot& Lot = Lots[Index];
		if (!Lot.Values.Contains(DreamCity::LotValues::Landmark))
		{
			continue;
		}
		const double Height = Lot.Values.FindRef(DreamCity::LotValues::Height);
		if (FMath::IsNearlyEqual(Lot.BaseZ, 1500.0, 1.0))
		{
			// A tower, on the deck.
			++Towers;
			Flag(!FMath::IsNearlyEqual(Height, 4000.0), TEXT("a tower"), Lot);
		}
		else if (Lot.Values.Contains(DreamCity::LotValues::Over))
		{
			// Over the avenue, 7 m up, to the deck's slab.
			++Over;
			Flag(!FMath::IsNearlyEqual(Lot.BaseZ, 700.0, 1.0) || !FMath::IsNearlyEqual(Lot.BaseZ + Height, 1500.0 - DreamCity::DeckSlab, 1.0), TEXT("over the avenue"), Lot);
		}
		else
		{
			// Beside the avenue, up to the deck's slab, nothing on its roof, its front along the avenue under the podium.
			++Beside;
			const double Top = Lot.BaseZ + Height;
			Flag(!FMath::IsNearlyEqual(Top, 1500.0 - DreamCity::DeckSlab, 1.0) || !Lot.Values.Contains(DreamCity::LotValues::Through), TEXT("beside the avenue"), Lot);
			Flag(Built.Buildings.IsValidIndex(Index) && Built.Buildings[Index].Instances.ContainsByPredicate([Top](const FDreamCityGrammarInstance& Instance) { return Instance.Transform.GetLocation().Z >= Top - 1.0; }),
				TEXT("something on the podium's roof"), Lot);
			Flag(!Lot.Edges.ContainsByPredicate([](const FDreamCityLotEdge& Edge) { return Edge.Category == EDreamCityEdgeCategory::Front; }), TEXT("no front"), Lot);
		}
	}
	TestTrue(FString::Printf(TEXT("its podium beside the avenue (%d), over it (%d), and its towers (%d)"), Beside, Over, Towers), Beside == 2 && Over == 1 && Towers == 2);
	TestEqual(TEXT("each as it should be"), Wrong, 0);
	TestFalse(TEXT("nothing said of its landmarks"), Built.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic)
	{
		return Diagnostic.Code.StartsWith(TEXT("DCT530"));
	}));

	// From a sidewalk up the stairs onto its roof.
	TMap<int32, TArray<int32>> Next;
	for (const FDreamCityWalkway& Walk : Built.Layout.Traffic.Walkways)
	{
		Next.FindOrAdd(Walk.Start).Add(Walk.End);
		Next.FindOrAdd(Walk.End).Add(Walk.Start);
	}
	const FDreamCityWalkway* Start = Built.Layout.Traffic.Walkways.FindByPredicate([](const FDreamCityWalkway& Walk) { return Walk.Kind == EDreamCityWalkwayKind::Sidewalk && Walk.Points[0].Z < 100.0; });
	bool bUp = false;
	if (TestNotNull(TEXT("a sidewalk"), Start))
	{
		TSet<int32> Reached = { Start->Start };
		TArray<int32> Open = { Start->Start };
		while (!Open.IsEmpty())
		{
			const int32 At = Open.Pop();
			bUp |= Built.Layout.Traffic.WalkNodes.IsValidIndex(At) && FMath::IsNearlyEqual(Built.Layout.Traffic.WalkNodes[At].Z, 1500.0, 50.0);
			for (const int32 To : Next.FindRef(At))
			{
				if (!Reached.Contains(To))
				{
					Reached.Add(To);
					Open.Add(To);
				}
			}
		}
	}
	TestTrue(TEXT("from a sidewalk up onto its roof"), bUp);

	// Baked: the street through it roofed and lit.
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	int32 Lamps = 0;
	for (const FDreamCitySurfaceMesh& Surface : Data->Surfaces)
	{
		for (int32 Index = 0; Surface.Kind == EDreamCitySurfaceKind::Lamp && Index + 2 < Surface.Indices.Num(); Index += 3)
		{
			Lamps += FMath::Abs(Surface.Positions[Surface.Indices[Index]].Z - 695.0f) < 2.0f ? 1 : 0;
		}
	}
	TestTrue(FString::Printf(TEXT("lamps over the avenue through it (%d)"), Lamps), Lamps > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityMegastructureFillTest, "DreamCity.Lots.Megastructure.TheStreetsAFillLaysRunUnderIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityMegastructureFillTest::RunTest(const FString& Parameters)
{
	// A grid laid across a block a megastructure stands over the whole of, from its streets' lines: its streets run under the
	// podium, which arches over them, as under a drawn one -- the blocks they leave under the deck, open ground with no lot, keep
	// them -- and its stairs on the streets' sidewalks round it give way to the grid's streets.
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	Files.Texts.Add(TEXT("Cities/MegaFill.dct"), TEXT(R"DCT(import "@dreamcity/grammars/Box.dcg";

city MegaFill(Seed = 3)
{
    Boundary = rect(Size = (300m, 200m), Center = (0m, 0m));
    network {
        North = line((-160m, 90m), (160m, 90m), Class = Lane);
        South = line((-160m, -90m), (160m, -90m), Class = Lane);
        West  = line((-140m, -110m), (-140m, 110m), Class = Lane);
        East  = line((140m, -110m), (140m, 110m), Class = Lane);
        class Lane  { Width = 8m; Sidewalk = 3m; }
        class Stair { Width = 1.6m; Sidewalk = 0m; Foot = true; Piers = 12m; }
    }
    megastructure Hive { Footprint = rect(Size = (266m, 166m), Center = (0m, 0m)); Podium = 15m; Arch = 7m; Grammar = Box; Towers = none; Stairs = Stair; Entrances = 30m; }
    district All { Fill = grid(Cell = (45m, 45m), Class = Lane); Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m, MinArea = 60m2); Height = 12m; Grammar = Box; }
}
)DCT"));
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/MegaFill.dct"), DreamCityTests::SmallSources(Files));
	for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
	{
		AddError(Diagnostic.ToString());
	}
	if (City.HasErrors())
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FBox2D Inside(FVector2D(-4500.0, -3500.0), FVector2D(4500.0, 3500.0));
	const bool bUnder = Built.Layout.Network.SubEdges.ContainsByPredicate([&Inside](const FDreamCitySubEdge& Edge)
	{
		return Edge.Layer == 0 && Edge.Points.ContainsByPredicate([&Inside](const FVector& Point) { return Inside.IsInside(FVector2D(Point)); });
	});
	TestTrue(TEXT("a street the grid laid runs under it"), bUnder);
	TestTrue(TEXT("and its podium arches over it"), Built.Layout.Lots.ContainsByPredicate([](const FDreamCityLot& Lot)
	{
		return Lot.Values.Contains(DreamCity::LotValues::Landmark) && Lot.Values.Contains(DreamCity::LotValues::Over);
	}));

	// Its stairs, laid once the grid is, keep clear of its streets: none comes within 3 m of one near the ground.
	// The grid's streets: the lanes but the four drawn round the block.
	TArray<const FDreamCityParentEdge*> Grid;
	for (const FDreamCityParentEdge& Street : Built.Layout.Network.ParentEdges)
	{
		const bool bDrawn = !Street.Points.ContainsByPredicate([](const FVector& Point) { return !FMath::IsNearlyEqual(FMath::Abs(Point.Y), 9000.0, 1.0); })
			|| !Street.Points.ContainsByPredicate([](const FVector& Point) { return !FMath::IsNearlyEqual(FMath::Abs(Point.X), 14000.0, 1.0); });
		if (Street.Class == TEXT("Lane") && !bDrawn && Street.Points.Num() >= 2)
		{
			Grid.Add(&Street);
		}
	}
	TestTrue(FString::Printf(TEXT("a grid laid (%d streets)"), Grid.Num()), Grid.Num() > 0);
	const auto NearAStreet = [&Grid](const FDreamCityParentEdge& Stair)
	{
		for (int32 Index = 0; Index + 1 < Stair.Points.Num(); ++Index)
		{
			for (int32 Step = 0; Step <= 20; ++Step)
			{
				const FVector Point = FMath::Lerp(Stair.Points[Index], Stair.Points[Index + 1], Step / 20.0);
				if (Point.Z >= 570.0)
				{
					continue;
				}
				for (const FDreamCityParentEdge* Street : Grid)
				{
					for (int32 Along = 0; Along + 1 < Street->Points.Num(); ++Along)
					{
						const FVector Closest = FMath::ClosestPointOnSegment(FVector(FVector2D(Point), 0.0), FVector(FVector2D(Street->Points[Along]), 0.0), FVector(FVector2D(Street->Points[Along + 1]), 0.0));
						if (FVector2D::Distance(FVector2D(Closest), FVector2D(Point)) < 400.0 + 300.0 + 300.0 + Stair.Width * 0.5)
						{
							return true;
						}
					}
				}
			}
		}
		return false;
	};
	int32 Stairs = 0;
	int32 Wrong = 0;
	for (const FDreamCityParentEdge& Stair : Built.Layout.Network.ParentEdges)
	{
		if (Stair.Class != TEXT("Stair"))
		{
			continue;
		}
		++Stairs;
		if (NearAStreet(Stair))
		{
			++Wrong;
			AddInfo(FString::Printf(TEXT("stair from %s to %s near a street"), *Stair.Points[0].ToString(), *Stair.Points.Last().ToString()));
		}
	}
	TestTrue(FString::Printf(TEXT("stairs up to its roof on the streets' sidewalks (%d)"), Stairs), Stairs > 0);
	TestEqual(TEXT("each clear of the grid's streets"), Wrong, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityMegastructureGridStairsTest, "DreamCity.Lots.Megastructure.ItsStairsClimbFromTheSidewalksOfTheStreetsAFillLaysToo",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityMegastructureGridStairsTest::RunTest(const FString& Parameters)
{
	// A megastructure built along a grid's streets, none of them drawn -- as Xindu's stands along its centre's grid: its stairs
	// climb from their sidewalks, laid once the grid is. One along no street says why it has none, edge by edge.
	const auto GridTown = [](const FString& Megastructures)
	{
		return FString(TEXT(R"DCT(import "@dreamcity/grammars/Box.dcg";

city GridHive(Seed = 5)
{
    Boundary = rect(Size = (400m, 400m), Center = (0m, 0m));
    network {
        North = line((-210m, 190m), (210m, 190m), Class = Lane);
        South = line((-210m, -190m), (210m, -190m), Class = Lane);
        West  = line((-190m, -210m), (-190m, 210m), Class = Lane);
        East  = line((190m, -210m), (190m, 210m), Class = Lane);
        class Lane  { Width = 8m; Sidewalk = 3m; }
        class Stair { Width = 1.6m; Sidewalk = 0m; Foot = true; Piers = 12m; }
    }
)DCT")) + Megastructures + TEXT(R"DCT(
    district All { Fill = grid(Cell = (90m, 90m), Class = Lane); Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m, MinArea = 60m2); Height = 12m; Grammar = Box; }
}
)DCT");
	};
	const auto Build = [this](const FString& Text, FDreamCityBuiltCity& Out)
	{
		DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
		Files.Texts.Add(TEXT("Cities/GridHive.dct"), Text);
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/GridHive.dct"), DreamCityTests::SmallSources(Files));
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			AddError(Diagnostic.ToString());
		}
		if (City.HasErrors())
		{
			return false;
		}
		Out = DreamCity::Project::BuildCity(City);
		return true;
	};

	// The grid alone: a stretch of one of its streets running north, between two of its crossings, well inside.
	FDreamCityBuiltCity Plain;
	if (!Build(GridTown(FString()), Plain))
	{
		return false;
	}
	const FDreamCitySubEdge* Along = nullptr;
	for (const FDreamCitySubEdge& Edge : Plain.Layout.Network.SubEdges)
	{
		const FDreamCityParentEdge* Parent = Plain.Layout.Network.ParentEdges.IsValidIndex(Edge.ParentIndex) ? &Plain.Layout.Network.ParentEdges[Edge.ParentIndex] : nullptr;
		if (!Parent || Parent->Class != TEXT("Lane") || Parent->Layer != 0 || Edge.Points.Num() < 2)
		{
			continue;
		}
		const FVector2D From(Edge.Points[0]);
		const FVector2D To(Edge.Points.Last());
		const bool bNorth = FMath::Abs(To.X - From.X) < 50.0 && FMath::Abs(To.Y - From.Y) >= 6000.0;
		const bool bInside = FMath::Max(FMath::Abs(From.X), FMath::Abs(To.X)) < 15000.0 && FMath::Max(FMath::Abs(From.Y), FMath::Abs(To.Y)) < 15000.0;
		if (bNorth && bInside)
		{
			Along = &Edge;
			break;
		}
	}
	if (!TestNotNull(TEXT("a street the grid laid, running north between two crossings"), Along))
	{
		return false;
	}
	const double X = Along->Points[0].X;
	const double Low = FMath::Min(Along->Points[0].Y, Along->Points.Last().Y);
	const double High = FMath::Max(Along->Points[0].Y, Along->Points.Last().Y);
	// Beside it to the east, its west edge on the street's line -- 4 m of half width and 3 m of sidewalk off its middle -- and
	// clear of the crossings at its ends by their street lines and 3 m; a second far from every street.
	const double West = X + 700.0;
	const double Bottom = Low + 1300.0;
	const double Top = High - 1300.0;
	const FString Hives = FString::Printf(TEXT("    megastructure Hive { Footprint = polygon((%.1fm, %.1fm), (%.1fm, %.1fm), (%.1fm, %.1fm), (%.1fm, %.1fm)); Podium = 8m; Arch = 4m; Grammar = Box; Towers = none; Stairs = Stair; Entrances = 20m; }\n    megastructure Lone { Footprint = rect(Size = (30m, 30m), Center = (%.1fm, %.1fm)); Podium = 8m; Arch = 4m; Grammar = Box; Towers = none; Stairs = Stair; Entrances = 20m; }\n"),
		West / 100.0, Bottom / 100.0, (West + 2000.0) / 100.0, Bottom / 100.0, (West + 2000.0) / 100.0, Top / 100.0, West / 100.0, Top / 100.0,
		(X - 4500.0) / 100.0, (Low + High) * 0.5 / 100.0);
	FDreamCityBuiltCity Built;
	if (!Build(GridTown(Hives), Built))
	{
		return false;
	}
	int32 Climbing = 0;
	for (const FDreamCityParentEdge& Stair : Built.Layout.Network.ParentEdges)
	{
		if (Stair.Class == TEXT("Stair") && Stair.Points.Num() >= 2)
		{
			// Its foot on the grid street's sidewalk, beside the west edge, half its width and the gap off it.
			const FVector Foot = Stair.Points[0].Z < Stair.Points.Last().Z ? Stair.Points[0] : Stair.Points.Last();
			Climbing += FMath::Abs(Foot.X - (West - DreamCity::MegastructureStairGap - 80.0)) < 5.0 ? 1 : 0;
		}
	}
	TestTrue(FString::Printf(TEXT("its stairs climb from the grid street's sidewalk (%d)"), Climbing), Climbing >= 1);
	const FDreamCityDiagnostic* Said = Built.Diagnostics.FindByPredicate([](const FDreamCityDiagnostic& Diagnostic)
	{
		return Diagnostic.Code == TEXT("DCT5306") && Diagnostic.Message.Contains(TEXT("megastructure Lone"));
	});
	TestTrue(TEXT("the one along no street says why it has no stairs"), Said && Said->Message.Contains(TEXT("its edge from")));
	TestFalse(TEXT("nothing said of the one along the grid's street"), Built.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic)
	{
		return Diagnostic.Code == TEXT("DCT5306") && Diagnostic.Message.Contains(TEXT("megastructure Hive"));
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityMegastructureSliverTest, "DreamCity.Lots.Megastructure.AnEdgeJustOverAStreetLineLeavesNoSliver",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityMegastructureSliverTest::RunTest(const FString& Parameters)
{
	// Its north and south edges 10 cm over the street lines of the streets along it.
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	Files.Texts.Add(TEXT("Cities/Mega.dct"), FString(Town).Replace(TEXT("rect(Size = (100m, 106m)"), TEXT("rect(Size = (100m, 106.2m)")));
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Mega.dct"), DreamCityTests::SmallSources(Files));
	if (!TestFalse(TEXT("it compiles"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	for (const FDreamCityDiagnostic& Diagnostic : Built.Diagnostics)
	{
		if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
		{
			AddError(Diagnostic.ToString());
		}
	}
	int32 Pieces = 0;
	int32 Thin = 0;
	for (const FDreamCityLot& Lot : Built.Layout.Lots)
	{
		if (!Lot.Values.Contains(DreamCity::LotValues::Landmark) || FMath::IsNearlyEqual(Lot.BaseZ, 1500.0, 1.0))
		{
			continue;
		}
		++Pieces;
		Thin += DreamCity::Polygon::Inradius(Lot.Polygon) < 50.0 ? 1 : 0;
	}
	TestEqual(TEXT("its podium beside the avenue and over it, as with its edges on the street lines"), Pieces, 3);
	TestEqual(TEXT("no sliver over the streets along it"), Thin, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityMegastructureWrongTest, "DreamCity.Lots.Megastructure.TheDctSaysWhatIsWrongWithOne",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityMegastructureWrongTest::RunTest(const FString& Parameters)
{
	TestFalse(TEXT("as it is"), DreamCity::Dct::Compile(Town).HasErrors());
	for (const TCHAR* Wrong : {
		TEXT("megastructure Hive { Podium = 15m; }"),
		TEXT("megastructure Hive { Footprint = rect(Size = (100m, 106m), Center = (0m, 0m)); Podium = 5m; }"),
		TEXT("megastructure Hive { Footprint = rect(Size = (100m, 106m), Center = (0m, 0m)); Podium = 9m; Arch = 7m; }"),
		TEXT("megastructure Hive { Footprint = rect(Size = (100m, 106m), Center = (0m, 0m)); Stairs = Lane; }"),
		TEXT("megastructure Hive { Footprint = rect(Size = (100m, 106m), Center = (0m, 0m)); Towers = bridges(); }"),
		TEXT("megastructure Hive { Footprint = rect(Size = (100m, 106m), Center = (0m, 0m)); Towers = towers(Size = 2m); }"),
		TEXT("megastructure Hive { Footprint = rect(Size = (100m, 106m), Center = (0m, 0m)); Height = 30m; }") })
	{
		TestTrue(FString::Printf(TEXT("refused: %s"), Wrong), DreamCity::Dct::Compile(FString(Town).Replace(Hive, Wrong)).HasErrors());
	}
	return true;
}
}

#endif
