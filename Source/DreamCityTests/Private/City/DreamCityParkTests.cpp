// Copyright DreamMoon. All Rights Reserved.

// Parks and plazas: on ground of its own, a park on a slope cut into level terraces a step apart, together covering it, each
// near the ground it stands on, a flight of steps down between each two and ramps where a run holds one, drawn level with
// walls between; and the open ground dressed with the city's grammars, each terrace as a lot of its own at its height, a
// plaza on flat ground at its land's, nothing kept that the grammar puts off the ground, nothing at its edges laid on the
// streets round it, a piece the cut at the street lines leaves with points a hair apart dressed as any other, and what its
// grammar says said with the city's diagnostics, at the city's naming of it.

#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityGroundDressing.h"
#include "DreamCityLayout.h"
#include "DreamCityLots.h"
#include "DreamCityParks.h"
#include "DreamCityProject.h"
#include "DreamCityTerrain.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityParkTests
{
	/** A block between four streets, the ground rising 8% eastward, every block a park. */
	const TCHAR* const Slope = TEXT(R"DCT(import "@dreamcity/grammars/Grove.dcg";

city Terraced(Seed = 7)
{
    Boundary = rect(Size = (320m, 220m));
    area Foot = circle(Radius = 1m, Center = (-2000m, 0m), Segments = 8);
    Ground = Height(dist(Foot) * 0.08);
    {Terraces}
    {Dress}

    network {
        South = line((-150m, -50m), (150m, -50m), Class = Street);
        North = line((-150m, 50m), (150m, 50m), Class = Street);
        West  = line((-110m, -100m), (-110m, 100m), Class = Street);
        East  = line((110m, -100m), (110m, 100m), Class = Street);
        class Street { Width = 8m; Sidewalk = 2m; Lanes = (1, 1); Priority = 1; Corner = 4m; Crossing = 3m; }
    }

    district Green {
        Fill    = none;
        Reserve = { {Kind}: 100% };
    }
}
)DCT");

	/** A grammar for open ground: a lawn inset from its edges, a box in its middle, and a seat. */
	const TCHAR* const Grove = TEXT(R"DCG(grammar Grove(Kit = "@dreamcity/kits/Box")
{
    Lot   -> Lawn Bench Seat
    Lawn  -> offset(-2m) Grass
    Grass -> poly(Material = "/Game/M_Grass")
    Bench -> mesh(Kit.Panel, Fit = Center, Place = 0.5)
    Seat  -> point("seat")
}
)DCG");

	/** Every seat of a city's -- kept with how its pieces are used -- where it stands, and the lot its item is on. */
	TArray<TPair<FVector, FDreamCityId>> SeatsOf(const UDreamCityData& Data)
	{
		TArray<TPair<FVector, FDreamCityId>> Seats;
		TArray<FDreamCitySpot> Spots;
		for (int32 Item = 0; Item < Data.Interaction.Items.Num(); ++Item)
		{
			Spots.Reset();
			DreamCity::Interaction::SpotsOf(Data.Interaction, Item, Spots);
			for (const FDreamCitySpot& Spot : Spots)
			{
				if (Spot.Kind == DreamCity::Interaction::Seat)
				{
					Seats.Emplace(Spot.Transform.GetLocation(), Data.Interaction.Items.Owners[Item]);
				}
			}
		}
		return Seats;
	}

	/** A grammar for open ground that lays a box just inside each side of the ground's box, and paves it. */
	const TCHAR* const Rims = TEXT(R"DCG(
grammar Rims(Kit = "@dreamcity/kits/Box")
{
    Lot    -> Paving Sides
    Paving -> poly(Material = "/Game/M_Paving")
    Sides  -> split(X) "[Rim][Across][Rim]"
    Across(Size = 1m, Scalable) -> split(Y) "[Rim][Middle][Rim]"
    Middle(Size = 1m, Scalable) -> nil
    Rim(Size = 1m) -> mesh(Kit.Panel, Fit = Center)
}
)DCG");

	/** A grammar for open ground that goes wrong on every piece of it: an inset that leaves nothing, and a rule that names
	 *  itself. */
	const TCHAR* const Amiss = TEXT(R"DCG(
grammar Amiss(Kit = "@dreamcity/kits/Box")
{
    Lot    -> Paving Inner Deeper
    Paving -> poly(Material = "/Game/M_Paving")
    Inner  -> offset(-100m) Gone
    Gone   -> poly(Material = "/Game/M_Grass")
    Deeper -> Deeper
}
)DCG");

	/** A grammar for open ground that lays a box in every eight metres of the ground's box, on the ground or off it. */
	const TCHAR* const Spots = TEXT(R"DCG(
grammar Spots(Kit = "@dreamcity/kits/Box")
{
    Lot   -> split(X) "[Strip]*"
    Strip(Size = 8m, Scalable) -> split(Y) "[Spot]*"
    Spot(Size = 8m, Scalable) -> mesh(Kit.Panel, Fit = Center)
}
)DCG");

	/** Four streets round a block of homes, a tower of 30 m by 30 m in its middle and the ground its setback keeps clear round it
	 *  a plaza. */
	const TCHAR* const Towered = TEXT(R"DCT(import "@dreamcity/grammars/Box.dcg";
import "@dreamcity/grammars/Grove.dcg";

city Towered(Seed = 7)
{
    Boundary = rect(Size = (320m, 220m));
    PlazaGrammar = Spots;

    network {
        South = line((-150m, -50m), (150m, -50m), Class = Street);
        North = line((-150m, 50m), (150m, 50m), Class = Street);
        West  = line((-110m, -100m), (-110m, 100m), Class = Street);
        East  = line((110m, -100m), (110m, 100m), Class = Street);
        class Street { Width = 8m; Sidewalk = 2m; Lanes = (1, 1); Priority = 1; Corner = 4m; Crossing = 3m; }
    }

    district Homes {
        Fill    = none;
        Lots    = subdivide(Frontage = 18m .. 24m, MaxDepth = 18m, MinArea = 150m2);
        Height  = 9m .. 12m;
        Grammar = Box;
    }

    landmark Tower {
        Footprint = rect(Size = (30m, 30m), Center = (0m, 0m));
        Grammar   = Box;
        Height    = 50m;
        Setback   = 14m;
    }
}
)DCT");

	FDreamCityCompiledCity Compile(FAutomationTestBase& Test, const FString& Terraces, const FString& Dress, const FString& Kind = TEXT("Park"), const bool bFlat = false)
	{
		DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
		FString Text = FString(Slope).Replace(TEXT("{Terraces}"), *Terraces).Replace(TEXT("{Dress}"), *Dress).Replace(TEXT("{Kind}"), *Kind);
		if (bFlat)
		{
			Text = Text.Replace(TEXT("Ground = Height(dist(Foot) * 0.08);"), TEXT(""));
		}
		Files.Texts.Add(TEXT("Cities/Terraced.dct"), Text);
		Files.Texts.Add(TEXT("Lib/grammars/Grove.dcg"), FString(Grove) + Rims + Amiss + Spots);
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Terraced.dct"), DreamCityTests::SmallSources(Files));
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		return City;
	}

	double AreaOf(TConstArrayView<FVector2D> Ring)
	{
		double Twice = 0.0;
		for (int32 Index = 0; Index < Ring.Num(); ++Index)
		{
			Twice += FVector2D::CrossProduct(Ring[Index], Ring[(Index + 1) % Ring.Num()]);
		}
		return FMath::Abs(Twice) * 0.5;
	}

	bool InRing(const FVector2D& Point, TConstArrayView<FVector2D> Ring)
	{
		bool bInside = false;
		for (int32 Index = 0, Previous = Ring.Num() - 1; Index < Ring.Num(); Previous = Index++)
		{
			const FVector2D& A = Ring[Previous];
			const FVector2D& B = Ring[Index];
			if ((A.Y > Point.Y) != (B.Y > Point.Y) && Point.X < A.X + (Point.Y - A.Y) * (B.X - A.X) / (B.Y - A.Y))
			{
				bInside = !bInside;
			}
		}
		return bInside;
	}

	/** How far a point lies from a ring's edge. */
	double FromEdge(const FVector2D& Point, TConstArrayView<FVector2D> Ring)
	{
		double Best = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index < Ring.Num(); ++Index)
		{
			const FVector2D A = Ring[Index];
			const FVector2D Ab = Ring[(Index + 1) % Ring.Num()] - A;
			const double T = Ab.SizeSquared() > 0.0 ? FMath::Clamp(FVector2D::DotProduct(Point - A, Ab) / Ab.SizeSquared(), 0.0, 1.0) : 0.0;
			Best = FMath::Min(Best, FVector2D::Distance(Point, A + Ab * T));
		}
		return Best;
	}
}

using namespace DreamCityParkTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityParkTerracesTest, "DreamCity.City.Parks.AParkOnASlopeIsCutIntoLevelTerracesWithStepsBetween",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityParkTerracesTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = Compile(*this, TEXT("ParkTerraces = 1.5m;"), TEXT(""));
	if (City.HasErrors())
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityLayout& Layout = Built.Layout;
	TestEqual(TEXT("the step"), Layout.ParkTerraces, 150.0);
	const FDreamCityFittedGround Ground(Layout);
	const FDreamCityParkTerraces Cut = DreamCity::Parks::Terraces(Layout, Ground);
	if (!TestTrue(TEXT("terraces"), !Cut.Terraces.IsEmpty() && !Cut.Terraced.IsEmpty()))
	{
		return false;
	}
	// The middle park, between the four streets: the largest.
	int32 Middle = INDEX_NONE;
	double Largest = 0.0;
	for (const int32 Park : Cut.Terraced)
	{
		double Area = AreaOf(Layout.Parks[Park].Area.Outer.Points);
		for (const FDreamCityRing& Hole : Layout.Parks[Park].Area.Holes)
		{
			Area -= AreaOf(Hole.Points);
		}
		if (Area > Largest)
		{
			Largest = Area;
			Middle = Park;
		}
	}
	double Covered = 0.0;
	TSet<int32> Levels;
	int32 Astray = 0;
	for (const FDreamCityParkTerrace& Terrace : Cut.Terraces)
	{
		// Each level halfway between two multiples of the step, and near the ground it stands on.
		TestTrue(FString::Printf(TEXT("level halfway between two steps (%.1f cm)"), Terrace.Z), FMath::IsNearlyEqual(FMath::Fmod(Terrace.Z, 150.0), 75.0, 0.5));
		FVector2D Centre = FVector2D::ZeroVector;
		for (const FVector2D& Point : Terrace.Ring)
		{
			Centre += Point / Terrace.Ring.Num();
		}
		Astray += InRing(Centre, Terrace.Ring) && FMath::Abs(Ground.At(Centre) - Terrace.Z) > 150.0 ? 1 : 0;
		if (Terrace.Park == Middle)
		{
			Covered += AreaOf(Terrace.Ring);
			Levels.Add(FMath::RoundToInt32(Terrace.Z));
		}
	}
	TestEqual(TEXT("each terrace near the ground under its middle"), Astray, 0);
	TestTrue(FString::Printf(TEXT("the park covered by its terraces (%.0f of %.0f m2)"), Covered / 10000.0, Largest / 10000.0), FMath::Abs(Covered - Largest) < Largest * 0.02);
	TestTrue(FString::Printf(TEXT("its ground climbing 8%% across it, many levels (%d)"), Levels.Num()), Levels.Num() >= 8);

	// A flight down from each level of the middle park to the next, on the upper's edge, out across the lower; a ramp somewhere.
	int32 Flights = 0;
	int32 Ramps = 0;
	for (const FDreamCityParkWay& Way : Cut.Ways)
	{
		const FDreamCityParkTerrace& Upper = Cut.Terraces[Way.Upper];
		const FDreamCityParkTerrace& Lower = Cut.Terraces[Way.Lower];
		TestTrue(TEXT("down a step"), FMath::IsNearlyEqual(Upper.Z - Lower.Z, 150.0, 0.5) && FMath::IsNearlyEqual(Way.Drop, 150.0, 0.5) && FMath::IsNearlyEqual(Way.Top.Z, Upper.Z, 0.1));
		const FVector2D Far = FVector2D(Way.Top) + Way.Down * Way.Length;
		TestTrue(TEXT("ending on the lower"), InRing(Far, Lower.Ring));
		if (Way.bRamp)
		{
			++Ramps;
			TestTrue(TEXT("a ramp falls 1 in 8"), FMath::IsNearlyEqual(Way.Length, 150.0 * DreamCity::Parks::RampRun, 0.5));
		}
		else
		{
			++Flights;
			TestTrue(FString::Printf(TEXT("a flight from the upper's edge (%.1f cm off)"), FromEdge(FVector2D(Way.Top), Upper.Ring)), FromEdge(FVector2D(Way.Top), Upper.Ring) < 1.0);
			TestTrue(TEXT("its risers no higher than 16 cm"), Way.Drop / Way.Risers <= DreamCity::Parks::Riser + 0.01);
		}
	}
	TestTrue(FString::Printf(TEXT("a flight between each two levels of the middle park (%d flights, %d levels)"), Flights, Levels.Num()), Flights >= Levels.Num() - 1);
	TestTrue(FString::Printf(TEXT("and ramps (%d)"), Ramps), Ramps > 0);

	// Baked: the terraces level as the park, the flights paved, the walls between.
	TArray<FDreamCitySurfaceMesh> Surfaces;
	DreamCity::BakeStreets(Layout, Surfaces);
	const FDreamCitySurfaceMesh* Park = Surfaces.FindByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Park; });
	const FDreamCitySurfaceMesh* Walls = Surfaces.FindByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Retaining; });
	if (TestNotNull(TEXT("the park drawn"), Park) && TestNotNull(TEXT("walls"), Walls))
	{
		int32 OffLevel = 0;
		for (const FVector3f& Corner : Park->Positions)
		{
			OffLevel += FMath::IsNearlyEqual(FMath::Fmod(static_cast<double>(Corner.Z), 150.0), 75.0, 0.5) ? 0 : 1;
		}
		TestEqual(TEXT("every corner of the park on a terrace's level"), OffLevel, 0);
		TestTrue(TEXT("walls between them"), Walls->Indices.Num() > 3 * 50);
	}

	// No step, no terraces: the park follows the ground.
	const FDreamCityBuiltCity Plain = DreamCity::Project::BuildCity(Compile(*this, TEXT(""), TEXT("")));
	TestEqual(TEXT("none where the city says nothing"), DreamCity::Parks::Terraces(Plain.Layout, FDreamCityFittedGround(Plain.Layout)).Terraces.Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityOpenDressTest, "DreamCity.City.Parks.OpenGroundIsDressedWithTheCitysGrammars",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityOpenDressTest::RunTest(const FString& Parameters)
{
	// Each terrace of each terraced park a lot of its own, at its level: a seat each, at its height.
	{
		const FDreamCityCompiledCity City = Compile(*this, TEXT("ParkTerraces = 1.5m;"), TEXT("ParkGrammar = Grove;"));
		if (City.HasErrors())
		{
			return false;
		}
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
		const FDreamCityParkTerraces Cut = DreamCity::Parks::Terraces(Built.Layout, FDreamCityFittedGround(Built.Layout));
		const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
		DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
		int32 Seats = 0;
		int32 OffLevel = 0;
		for (const TPair<FVector, FDreamCityId>& Seat : SeatsOf(*Data))
		{
			const FDreamCityParkTerrace* Terrace = Cut.Terraces.FindByPredicate([&Seat](const FDreamCityParkTerrace& Each) { return Each.Id == Seat.Value; });
			if (Terrace)
			{
				++Seats;
				OffLevel += FMath::IsNearlyEqual(Seat.Key.Z, Terrace->Z, 1.0) ? 0 : 1;
			}
		}
		TestTrue(TEXT("there are terraces to sit on"), Cut.Terraces.Num() > 0);
		// A seat where the grammar puts it -- the middle of a terrace's box -- and not where that lies off the terrace.
		TestTrue(FString::Printf(TEXT("a seat on each terrace whose middle lies on it (%d of %d)"), Seats, Cut.Terraces.Num()), Seats * 4 >= Cut.Terraces.Num() * 3 && Seats <= Cut.Terraces.Num());
		TestEqual(TEXT("each at its terrace's height"), OffLevel, 0);
		// And each on its terrace's ground.
		int32 Off = 0;
		for (const FDreamCityPoint& Point : Data->Points)
		{
			const FDreamCityParkTerrace* Terrace = Cut.Terraces.FindByPredicate([&Point](const FDreamCityParkTerrace& Each) { return Each.Id == Point.Lot; });
			Off += Terrace && !InRing(FVector2D(Point.Location), Terrace->Outline.Num() >= 3 ? Terrace->Outline : Terrace->Ring) ? 1 : 0;
		}
		TestEqual(TEXT("none off its terrace"), Off, 0);
		const FDreamCitySurfaceMesh* Grass = Data->Surfaces.FindByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Material == TEXT("/Game/M_Grass"); });
		TestTrue(TEXT("its lawns drawn with the streets' pieces"), Grass && Grass->Kind == EDreamCitySurfaceKind::StreetPiece && !Grass->Indices.IsEmpty());
		int32 Benches = 0;
		for (const FDreamCityInstanceGroup& Group : Data->StreetPieces)
		{
			Benches += Group.Transforms.Num();
		}
		TestTrue(FString::Printf(TEXT("a box on each terrace wide enough for it (%d of %d)"), Benches, Cut.Terraces.Num()), Benches * 2 >= Cut.Terraces.Num());
	}

	// On flat ground each plaza is a lot of its own at its land's height, a little above it.
	{
		const FDreamCityCompiledCity City = Compile(*this, TEXT(""), TEXT("PlazaGrammar = Grove;"), TEXT("Plaza"), /*bFlat=*/true);
		if (City.HasErrors())
		{
			return false;
		}
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
		const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
		DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
		int32 Seats = 0;
		int32 Astray = 0;
		const FDreamCityFittedGround Ground(Built.Layout);
		for (const TPair<FVector, FDreamCityId>& Seat : SeatsOf(*Data))
		{
			const FVector& Location = Seat.Key;
			++Seats;
			const int32 Block = Built.Layout.Blocks.IndexOfByPredicate([&Location](const FDreamCityBlock& Each)
			{
				return Each.Shape.ContainsByPredicate([&Location](const FDreamCityArea& Area) { return InRing(FVector2D(Location), Area.Outer.Points); });
			});
			Astray += FMath::IsNearlyEqual(Location.Z, DreamCity::OpenGroundHeight(Built.Layout, Ground, Block, FVector2D(Location)), 1.0) ? 0 : 1;
		}
		TestTrue(FString::Printf(TEXT("a seat on the plazas whose middles lie on them (%d of %d)"), Seats, Built.Layout.Plazas.Num()), Seats >= 1 && Seats <= Built.Layout.Plazas.Num());
		TestEqual(TEXT("each at its plaza's height"), Astray, 0);
	}

	// A grammar no import holds is said.
	const FDreamCityCompiledCity Missing = Compile(*this, TEXT(""), TEXT("ParkGrammar = Nowhere;"));
	TestTrue(TEXT("a grammar no import holds is said"), Missing.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic)
	{
		return Diagnostic.Code == TEXT("DCT2092") && Diagnostic.Message.Contains(TEXT("Nowhere"));
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityOpenInsideTest, "DreamCity.City.Parks.WhatOpenGroundsGrammarLaysAtItsEdgesStandsInsideTheStreetLines",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityOpenInsideTest::RunTest(const FString& Parameters)
{
	// The plazas run to the middles of the streets round them, as their blocks do; what their grammar lays a metre in from the
	// sides of their box stands on the plazas, inside the street lines, not on a sidewalk, a carriageway or a junction.
	for (const TCHAR* Kind : { TEXT("Plaza"), TEXT("Park") })
	{
		const FString Dress = FString::Printf(TEXT("%sGrammar = Rims;"), Kind);
		const FDreamCityCompiledCity City = Compile(*this, TEXT(""), Dress, Kind, /*bFlat=*/true);
		if (City.HasErrors())
		{
			return false;
		}
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
		const FDreamCityLayout& Layout = Built.Layout;
		TArray<TArray<FVector2D>> Streets;
		for (const FDreamCityRoadSurface& Road : Layout.Streets.Roads)
		{
			for (const FDreamCityRoadStrip* Strip : { &Road.Carriageway, &Road.LeftSidewalk, &Road.RightSidewalk })
			{
				if (Strip->Left.Num() >= 2 && Strip->Left.Num() == Strip->Right.Num())
				{
					TArray<FVector2D>& Ring = Streets.AddDefaulted_GetRef();
					for (const FVector& Point : Strip->Left)
					{
						Ring.Add(FVector2D(Point));
					}
					for (int32 Index = Strip->Right.Num() - 1; Index >= 0; --Index)
					{
						Ring.Add(FVector2D(Strip->Right[Index]));
					}
				}
			}
		}
		for (int32 Node = 0; Node < Layout.Network.Nodes.Num(); ++Node)
		{
			Streets.Append(Layout.Streets.NodeSurface(Node));
		}
		const FDreamCityKit* Kit = City.Kits.Find(TEXT("@dreamcity/kits/Box"));
		const int32 Slot = Kit ? Kit->FindSlot(TEXT("Panel")) : INDEX_NONE;
		const FVector Size = Kit && Kit->Slots.IsValidIndex(Slot) ? Kit->Slots[Slot].Size : FVector(100.0);
		int32 Pieces = 0;
		int32 OnStreets = 0;
		int32 Polygons = 0;
		int32 PolygonsOnStreets = 0;
		for (const FDreamCityDressedStreet& Dressed : Built.Streets)
		{
			if (!Dressed.IsGround())
			{
				continue;
			}
			for (const FDreamCityGrammarInstance& Piece : Dressed.Output.Instances)
			{
				const FVector2D At(Piece.Transform.TransformPosition(Size * 0.5));
				++Pieces;
				OnStreets += Streets.ContainsByPredicate([&At](const TArray<FVector2D>& Ring) { return InRing(At, Ring); }) ? 1 : 0;
			}
			for (const FDreamCityGrammarPolygon& Polygon : Dressed.Output.Polygons)
			{
				++Polygons;
				// The middle of each of its edges: on a street, and more than a centimetre in from the street's edge, it is
				// paving laid on the street.
				for (int32 Index = 0; Index < Polygon.Points.Num(); ++Index)
				{
					const FVector2D At = (FVector2D(Polygon.Points[Index]) + FVector2D(Polygon.Points[(Index + 1) % Polygon.Points.Num()])) * 0.5;
					if (Streets.ContainsByPredicate([&At](const TArray<FVector2D>& Ring) { return InRing(At, Ring) && FromEdge(At, Ring) > 1.0; }))
					{
						++PolygonsOnStreets;
						break;
					}
				}
			}
		}
		TestTrue(FString::Printf(TEXT("%s: a box laid inside each side of each piece of open ground (%d)"), Kind, Pieces), Pieces >= 4 * Layout.Blocks.Num());
		TestEqual(FString::Printf(TEXT("%s: none on a street"), Kind), OnStreets, 0);
		TestTrue(FString::Printf(TEXT("%s: paved"), Kind), Polygons >= 1);
		TestEqual(FString::Printf(TEXT("%s: and its paving on no street"), Kind), PolygonsOnStreets, 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityOpenTidiedTest, "DreamCity.City.Parks.APieceOfOpenGroundTheCutLeavesPointsAHairApartIsDressed",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityOpenTidiedTest::RunTest(const FString& Parameters)
{
	// The plazas cut at their blocks' street lines, each of those lines with a point two thousandths of a millimetre on from
	// its first -- as where two boundaries all but meet -- and one straight on halfway along its second edge: each piece the
	// cut leaves is dressed as it is without them, not refused for an edge no grammar takes, and has neither.
	const FDreamCityCompiledCity City = Compile(*this, TEXT(""), TEXT("PlazaGrammar = Grove;"), TEXT("Plaza"), /*bFlat=*/true);
	if (City.HasErrors())
	{
		return false;
	}
	const FDreamCityLayout Plain = DreamCity::Project::BuildCity(City).Layout;
	FDreamCityLayout Haired = Plain;
	int32 Hairs = 0;
	for (FDreamCityBlockLand& Land : Haired.BlockLand)
	{
		for (FDreamCityArea& Area : Land.Land)
		{
			TArray<FVector2D>& Ring = Area.Outer.Points;
			if (Ring.Num() >= 3)
			{
				Ring.Insert((Ring[1] + Ring[2]) * 0.5, 2);
				Ring.Insert(Ring[0] + (Ring[1] - Ring[0]).GetSafeNormal() * 2.0e-4, 1);
				++Hairs;
			}
		}
	}
	if (!TestTrue(TEXT("street lines to put the points on"), Hairs > 0))
	{
		return false;
	}
	const auto GrammarOf = [&City](const FName Grammar) { return City.Grammars.Find(Grammar); };
	const auto KitOf = [&City](const FString& Kit) { return City.Kits.Find(Kit); };
	const TArray<FDreamCityDressedStreet> Before = DreamCity::DressOpenGround(Plain, City.Definition, GrammarOf, KitOf);
	const TArray<FDreamCityDressedStreet> After = DreamCity::DressOpenGround(Haired, City.Definition, GrammarOf, KitOf);
	if (!TestTrue(TEXT("plazas dressed"), Before.Num() >= Plain.Plazas.Num()) || !TestEqual(TEXT("the same pieces"), After.Num(), Before.Num()))
	{
		return false;
	}
	int32 Refused = 0;
	int32 Undressed = 0;
	int32 Kept = 0;
	for (int32 Index = 0; Index < After.Num(); ++Index)
	{
		const FDreamCityDressedStreet& Was = Before[Index];
		const FDreamCityDressedStreet& Is = After[Index];
		for (const FDreamCityDiagnostic& Diagnostic : Is.Output.Diagnostics)
		{
			Refused += Diagnostic.Code == TEXT("DCG5001") ? 1 : 0;
		}
		Undressed += Is.Lot != Was.Lot || Is.Output.Instances.Num() != Was.Output.Instances.Num() || Is.Output.Polygons.Num() != Was.Output.Polygons.Num() ? 1 : 0;
		const int32 Points = Is.Ground.Rings.IsEmpty() ? 0 : Is.Ground.Rings[0].Num();
		Kept += Points != (Was.Ground.Rings.IsEmpty() ? 0 : Was.Ground.Rings[0].Num()) ? 1 : 0;
	}
	TestEqual(TEXT("no piece refused for an edge too short"), Refused, 0);
	TestEqual(TEXT("each dressed as it is without the points"), Undressed, 0);
	TestEqual(TEXT("and without them"), Kept, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityOpenSaidTest, "DreamCity.City.Parks.WhatOpenGroundsGrammarSaysIsSaidAtTheCitysNamingOfIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityOpenSaidTest::RunTest(const FString& Parameters)
{
	// A grammar for the plazas that goes wrong on them: what it says is said with the city's diagnostics, as hard as it said
	// it, at the city's PlazaGrammar, its own place before the message; each thing once, naming every piece it was met on.
	const FDreamCityCompiledCity City = Compile(*this, TEXT(""), TEXT("PlazaGrammar = Amiss;"), TEXT("Plaza"), /*bFlat=*/true);
	if (City.HasErrors())
	{
		return false;
	}
	const FString Before = FString(Slope).Left(FString(Slope).Find(TEXT("{Dress}")));
	int32 Line = 1;
	for (const TCHAR Each : Before)
	{
		Line += Each == TEXT('\n') ? 1 : 0;
	}
	// At the grammar's name.
	const int32 Column = Before.Len() - Before.Find(TEXT("\n"), ESearchCase::CaseSensitive, ESearchDir::FromEnd) + FString(TEXT("PlazaGrammar = ")).Len();
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	int32 Grounds = 0;
	for (const FDreamCityDressedStreet& Street : Built.Streets)
	{
		Grounds += Street.IsGround() ? 1 : 0;
	}
	if (!TestTrue(TEXT("pieces of ground"), Grounds > 1))
	{
		return false;
	}
	for (const TCHAR* Code : { TEXT("DCG5010"), TEXT("DCG5040") })
	{
		const FDreamCityDiagnostic* Said = nullptr;
		TSet<FDreamCityId> Pieces;
		for (const FDreamCityDressedStreet& Street : Built.Streets)
		{
			const FDreamCityDiagnostic* Here = Street.IsGround() ? Street.Output.Diagnostics.FindByPredicate([Code](const FDreamCityDiagnostic& Each) { return Each.Code == Code; }) : nullptr;
			if (Here)
			{
				Said = Said ? Said : Here;
				Pieces.Add(Street.Lot);
			}
		}
		if (FCString::Strcmp(Code, TEXT("DCG5040")) == 0)
		{
			TestEqual(TEXT("the rule that names itself met on every piece"), Pieces.Num(), Grounds);
		}
		TArray<const FDreamCityDiagnostic*> Heard;
		for (const FDreamCityDiagnostic& Diagnostic : Built.Diagnostics)
		{
			if (Diagnostic.Code == Code)
			{
				Heard.Add(&Diagnostic);
			}
		}
		if (!TestNotNull(FString::Printf(TEXT("%s: said by the grammar"), Code), Said) || !TestEqual(FString::Printf(TEXT("%s: said once with the city's"), Code), Heard.Num(), 1))
		{
			continue;
		}
		const FDreamCityDiagnostic& Diagnostic = *Heard[0];
		TestEqual(FString::Printf(TEXT("%s: as hard"), Code), static_cast<int32>(Diagnostic.Severity), static_cast<int32>(Said->Severity));
		TestEqual(FString::Printf(TEXT("%s: in the city's file"), Code), Diagnostic.File, City.File);
		TestEqual(FString::Printf(TEXT("%s: at the line of its PlazaGrammar"), Code), Diagnostic.Line, Line);
		TestEqual(FString::Printf(TEXT("%s: and the column"), Code), Diagnostic.Column, Column);
		TestTrue(FString::Printf(TEXT("%s: the grammar's place before the message (%s)"), Code, *Diagnostic.Message),
			Said->Line > 0 && Diagnostic.Message.StartsWith(FString::Printf(TEXT("Grove.dcg:%d:%d: "), Said->Line, Said->Column)));
		TSet<FDreamCityId> Named;
		for (const FDreamCityId& Id : Diagnostic.Ids)
		{
			Named.Add(Id);
		}
		TestEqual(FString::Printf(TEXT("%s: naming every piece it was met on"), Code), Named.Num(), Pieces.Num());
		TestTrue(FString::Printf(TEXT("%s: and only them"), Code), Named.Difference(Pieces).IsEmpty());
	}
	TestTrue(TEXT("an error among them"), Built.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Each)
	{
		return Each.Code == TEXT("DCG5040") && Each.Severity == EDreamCityDiagnosticSeverity::Error;
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityOpenLandmarkTest, "DreamCity.City.Parks.WhatOpenGroundsGrammarLaysWhereALandmarkStandsIsLeftOut",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityOpenLandmarkTest::RunTest(const FString& Parameters)
{
	// A tower of 30 m by 30 m: the ground its setback keeps clear round it a plaza, and a block reserved as a plaza it stands
	// in. Either is paved under the tower as round it, but dressed round a hole where it stands: of the boxes its grammar lays
	// in every eight metres of the ground's box none is kept on the tower's footprint, though the rest of the ground is dressed.
	const FString Tower = TEXT("landmark Tower { Footprint = rect(Size = (30m, 30m), Center = (0m, 0m)); Grammar = Grove; Height = 50m; }");
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	Files.Texts.Add(TEXT("Cities/Towered.dct"), Towered);
	Files.Texts.Add(TEXT("Lib/grammars/Grove.dcg"), FString(Grove) + Rims + Amiss + Spots);
	const TPair<const TCHAR*, FDreamCityCompiledCity> Cities[] = {
		{ TEXT("round a landmark"), DreamCity::Project::CompileCity(TEXT("Cities/Towered.dct"), DreamCityTests::SmallSources(Files)) },
		{ TEXT("a block reserved as a plaza"), Compile(*this, Tower, TEXT("PlazaGrammar = Spots;"), TEXT("Plaza"), /*bFlat=*/true) },
	};
	const TArray<FVector2D> Footprint = { FVector2D(-1500.0, -1500.0), FVector2D(1500.0, -1500.0), FVector2D(1500.0, 1500.0), FVector2D(-1500.0, 1500.0) };
	// Inside the footprint, by more than a centimetre.
	const auto OnTower = [](const FVector& At) { return FMath::Abs(At.X) < 1499.0 && FMath::Abs(At.Y) < 1499.0; };
	for (const TPair<const TCHAR*, FDreamCityCompiledCity>& Each : Cities)
	{
		const TCHAR* What = Each.Key;
		if (!TestFalse(FString::Printf(TEXT("%s: compiles"), What), Each.Value.HasErrors()))
		{
			continue;
		}
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(Each.Value);
		// A box stands where its middle is.
		const FDreamCityKit* Kit = Each.Value.Kits.Find(TEXT("@dreamcity/kits/Box"));
		const int32 Slot = Kit ? Kit->FindSlot(TEXT("Panel")) : INDEX_NONE;
		const FVector Middle = Kit && Kit->Slots.IsValidIndex(Slot) ? Kit->Slots[Slot].Size * 0.5 : FVector(50.0);
		// Paved under the tower as round it.
		TestTrue(FString::Printf(TEXT("%s: paved under the tower"), What), Built.Layout.Plazas.ContainsByPredicate([](const FDreamCityOpenArea& Plaza)
		{
			return InRing(FVector2D::ZeroVector, Plaza.Area.Outer.Points) && !Plaza.Area.Holes.ContainsByPredicate([](const FDreamCityRing& Hole) { return InRing(FVector2D::ZeroVector, Hole.Points); });
		}));
		int32 Holed = 0;
		int32 Kept = 0;
		int32 Astray = 0;
		for (const FDreamCityDressedStreet& Street : Built.Streets)
		{
			if (!Street.IsGround())
			{
				continue;
			}
			Holed += Street.Ground.Holes.ContainsByPredicate([](const TArray<FVector2D>& Hole)
			{
				return InRing(FVector2D::ZeroVector, Hole) && FMath::IsNearlyEqual(AreaOf(Hole), 9.0e6, 1.0e3);
			}) ? 1 : 0;
			for (const FDreamCityGrammarInstance& Piece : Street.Output.Instances)
			{
				++Kept;
				Astray += OnTower(Piece.Transform.TransformPosition(Middle)) ? 1 : 0;
			}
		}
		TestEqual(FString::Printf(TEXT("%s: dressed round a hole where the tower stands"), What), Holed, 1);
		TestTrue(FString::Printf(TEXT("%s: its ground dressed (%d boxes)"), What, Kept), Kept > 10);
		TestEqual(FString::Printf(TEXT("%s: none on the tower"), What), Astray, 0);
		TestTrue(FString::Printf(TEXT("%s: the tower a lot of its own"), What), Built.Layout.Lots.ContainsByPredicate([&Footprint](const FDreamCityLot& Lot)
		{
			return InRing(FVector2D::ZeroVector, Lot.Polygon) && FMath::IsNearlyEqual(AreaOf(Lot.Polygon), AreaOf(Footprint), 1.0e3);
		}));
	}
	return true;
}

#endif
