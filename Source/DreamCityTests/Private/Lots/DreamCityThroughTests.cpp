// Copyright DreamMoon. All Rights Reserved.

// Ways through buildings: a raised road or rail line of a class that says Through runs through the buildings of the blocks
// it crosses, instead of the lots keeping off the ground under it. The lots it lies over stand in pieces of their buildings:
// beside it, built as the building is; under it, up to the underside of its deck, with nothing on their roofs; and over it,
// from its headroom to the building's top, its underside drawn as the roof of what the way passes through. Every piece draws
// from its building's seed and takes its grammar and height, the walls between them are shared, and none covers less than
// its lot. Without Through the lots keep off the ground as they did. And where a district asks, buildings facing each other
// across a street are joined over it by a piece of one of them, the street passing under.

#include "DreamCityData.h"
#include "DreamCityDctCompiler.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "DreamCityThrough.h"
#include "DreamCityViaducts.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityThroughTests
{
	/** A block between two streets, a road raised 14 m crossing it from street to street. */
	const TCHAR* const Town = TEXT(R"DCT(import "@dreamcity/grammars/Box.dcg";

city Through(Seed = 8)
{
    Boundary = rect(Size = (300m, 200m), Center = (0m, 0m));
    network {
        Avenue = line((-160m, -60m), (160m, -60m), Class = Street);
        North  = line((-160m, 60m), (160m, 60m), Class = Street);
        Skyway = line((-20m, -110m, 14m), (-20m, 110m, 14m), Class = Elevated, Level = 1);
        class Street   { Width = 12m; Sidewalk = 3m; }
        class Elevated { Width = 10m; Sidewalk = 0m; Clearance = 1m; Through = true; }
    }
    district All { Fill = none; Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 25m, MinArea = 60m2); Height = 30m; Grammar = Box; Coverage = 80%; }
}
)DCT");

	/** A rail line raised 20 m across the same block, through its buildings, a station in them. */
	const TCHAR* const Rails = TEXT(R"DCT(
        transit {
            class Light { Tracks = 2; Spacing = 3.6m; Width = 8m; Platform = 40m; PlatformWidth = 3m; Through = true; }
            Line1 = line((-160m, 20m, 20m), (160m, 20m, 20m), Class = Light, Level = 1);
            station Inside { Line = Line1; At = 50%; }
        }
        class Street)DCT");

	/** Three streets, the buildings along the middle one joined over it two floors up, and bridged where they are not. */
	const TCHAR* const Spanned = TEXT(R"DCT(import "@dreamcity/grammars/Box.dcg";

city Through(Seed = 9)
{
    Boundary = rect(Size = (300m, 200m), Center = (0m, 0m));
    network {
        Avenue = line((-160m, 0m), (160m, 0m), Class = Street);
        South  = line((-160m, -60m), (160m, -60m), Class = Street);
        North  = line((-160m, 60m), (160m, 60m), Class = Street);
        class Street { Width = 10m; Sidewalk = 3m; }
    }
    district All {
        Fill = none; Lots = subdivide(Frontage = 14m .. 20m, MaxDepth = 25m, MinArea = 60m2); Height = 30m; Grammar = Box;
        Spans = spans(Chance = 100%, Floors = 2..2, Width = 10m, Spacing = 30m);
        Skybridges = bridges(Chance = 100%, Floors = 4..6, Width = 4m, Spacing = 20m);
    }
}
)DCT");

	bool Inside(const TArray<FVector2D>& Ring, const FVector2D& Point)
	{
		bool bIn = false;
		for (int32 Index = 0, Last = Ring.Num() - 1; Index < Ring.Num(); Last = Index++)
		{
			const FVector2D& A = Ring[Index];
			const FVector2D& B = Ring[Last];
			if ((A.Y > Point.Y) != (B.Y > Point.Y) && Point.X < (B.X - A.X) * (Point.Y - A.Y) / (B.Y - A.Y) + A.X)
			{
				bIn = !bIn;
			}
		}
		return bIn;
	}

	const FDreamCityLot* LotOf(const TArray<FDreamCityLot>& Lots, const FDreamCityId& Id)
	{
		return Lots.FindByPredicate([&Id](const FDreamCityLot& Lot) { return Lot.Id == Id; });
	}

	bool Build(FAutomationTestBase& Test, const FString& Text, FDreamCityCompiledCity& OutCity, FDreamCityBuiltCity& OutBuilt)
	{
		DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
		Files.Texts.Add(TEXT("Cities/Through.dct"), Text);
		OutCity = DreamCity::Project::CompileCity(TEXT("Cities/Through.dct"), DreamCityTests::SmallSources(Files));
		for (const FDreamCityDiagnostic& Diagnostic : OutCity.Diagnostics)
		{
			Test.AddError(Diagnostic.ToString());
		}
		if (OutCity.HasErrors())
		{
			return false;
		}
		OutBuilt = DreamCity::Project::BuildCity(OutCity);
		return true;
	}
}

using namespace DreamCityThroughTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityThroughPiecesTest, "DreamCity.Lots.Through.TheBuildingsAWayPassesThroughStandBesideItUnderItAndOverIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityThroughPiecesTest::RunTest(const FString& Parameters)
{
	FDreamCityCompiledCity City;
	FDreamCityBuiltCity Built;
	if (!Build(*this, Town, City, Built))
	{
		return false;
	}
	const TArray<FDreamCityLot>& Lots = Built.Layout.Lots;
	const double Deck = 1400.0;
	int32 Under = 0;
	int32 Over = 0;
	int32 Beside = 0;
	int32 Wrong = 0;
	const auto Flag = [this, &Wrong](const bool bBad, const TCHAR* What, const FDreamCityLot& Lot)
	{
		if (bBad)
		{
			++Wrong;
			AddError(FString::Printf(TEXT("%s: lot %s at %.0f, %.0f high"), What, *Lot.Id.ToString(), Lot.BaseZ, Lot.Values.FindRef(DreamCity::LotValues::Height)));
		}
	};
	bool bCovered = false;
	for (int32 Index = 0; Index < Lots.Num(); ++Index)
	{
		const FDreamCityLot& Lot = Lots[Index];
		const double Height = Lot.Values.FindRef(DreamCity::LotValues::Height);
		const FDreamCityLot* Building = Lot.Building.IsValid() ? LotOf(Lots, Lot.Building) : nullptr;
		const bool bPiece = Building || Lot.Values.Contains(DreamCity::LotValues::Through) || Lots.ContainsByPredicate([&Lot](const FDreamCityLot& Other) { return Other.Building == Lot.Id; });
		// A piece of a building is built as the building is, and covers its whole lot.
		if (Building)
		{
			Flag(Lot.Seed != Building->Seed || Lot.Grammar != Building->Grammar, TEXT("not built as its building"), Lot);
		}
		Flag(bPiece == Lot.Values.Contains(DreamCity::LotValues::Coverage), TEXT("coverage"), Lot);
		if (Lot.Values.Contains(DreamCity::LotValues::Over))
		{
			// Over the way: from its headroom up to the building's top, for nothing, building none of its walls.
			++Over;
			if (!Building)
			{
				++Wrong;
				continue;
			}
			Flag(Lot.BaseZ < Deck + DreamCity::TunnelHeadroom - 1.0 || !FMath::IsNearlyEqual(Lot.BaseZ + Height, Building->BaseZ + 3000.0, 1.0)
				|| !FMath::IsNearlyEqual(Lot.Values.FindRef(DreamCity::LotValues::Over), Lot.BaseZ - Building->BaseZ, 1.0) || !Lot.Use.IsNone(), TEXT("over the way"), Lot);
			Flag(Lot.Edges.ContainsByPredicate([](const FDreamCityLotEdge& Edge) { return Edge.bOwnsParty; }), TEXT("owns a wall over the way"), Lot);
		}
		else if (Lot.Values.Contains(DreamCity::LotValues::Through))
		{
			// Under the way -- its middle passing through, what is too small to build beside it joined -- up to its deck's
			// underside and room under that, nothing on its roof.
			++Under;
			const FBox2D Box(Lot.Polygon);
			bool bAcross = false;
			for (int32 Step = 1; Step < 20 && !bAcross; ++Step)
			{
				for (double X = -2550.0; X <= -1450.0 && !bAcross; X += 100.0)
				{
					bAcross = Inside(Lot.Polygon, FVector2D(X, FMath::Lerp(Box.Min.Y, Box.Max.Y, Step / 20.0)));
				}
			}
			Flag(!bAcross, TEXT("not under the way"), Lot);
			const double Top = Lot.BaseZ + Height;
			Flag(Top > Deck - DreamCity::DeckThickness - DreamCity::ThroughGap + 1.0, TEXT("up to the deck"), Lot);
			if (Built.Buildings.IsValidIndex(Index))
			{
				Flag(Built.Buildings[Index].Instances.ContainsByPredicate([Top](const FDreamCityGrammarInstance& Instance) { return Instance.Transform.GetLocation().Z >= Top - 1.0; }), TEXT("a piece on its roof"), Lot);
				Flag(Built.Buildings[Index].Polygons.ContainsByPredicate([Top](const FDreamCityGrammarPolygon& Polygon)
				{
					return Polygon.Points.ContainsByPredicate([Top](const FVector& Point) { return Point.Z > Top + 1.0; });
				}), TEXT("a polygon over its roof"), Lot);
			}
			bCovered |= Inside(Lot.Polygon, FVector2D(-2000.0, 0.0));
		}
		else if (bPiece)
		{
			++Beside;
			Flag(!FMath::IsNearlyEqual(Height, 3000.0), TEXT("beside the way, as high as its building"), Lot);
		}
		// The walls between the pieces of one building are shared, though the district shares none.
		for (const FDreamCityLotEdge& Edge : Lot.Edges)
		{
			const FDreamCityLot* Across = LotOf(Lots, Edge.Neighbor);
			const auto BuildingOf = [](const FDreamCityLot& Of) { return Of.Building.IsValid() ? Of.Building : Of.Id; };
			if (Across && !Lot.Values.Contains(DreamCity::LotValues::Over) && !Across->Values.Contains(DreamCity::LotValues::Over))
			{
				Flag((BuildingOf(*Across) == BuildingOf(Lot)) != (Edge.Category == EDreamCityEdgeCategory::Party), TEXT("a wall shared or not"), Lot);
			}
		}
	}
	TestTrue(FString::Printf(TEXT("pieces under the way (%d), over it (%d) and beside it (%d)"), Under, Over, Beside), Under >= 3 && Over >= 3 && Beside >= 3);
	TestTrue(TEXT("the ground under the way is built on"), bCovered);
	TestEqual(TEXT("each as it should be"), Wrong, 0);

	// The roof of what the way passes through: the underside of every piece over it, facing down.
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	int32 Roofs = 0;
	for (const FDreamCitySurfaceMesh& Surface : Data->Surfaces)
	{
		for (int32 Index = 0; Surface.Kind == EDreamCitySurfaceKind::Tunnel && Index + 2 < Surface.Indices.Num(); Index += 3)
		{
			const FVector3f A = Surface.Positions[Surface.Indices[Index]];
			const FVector3f B = Surface.Positions[Surface.Indices[Index + 1]];
			const FVector3f C = Surface.Positions[Surface.Indices[Index + 2]];
			Roofs += A.Z >= Deck + DreamCity::TunnelHeadroom - 1.0 && ((B - A) ^ (C - A)).Z < 0.0f ? 1 : 0;
		}
	}
	TestTrue(FString::Printf(TEXT("the underside of the pieces over the way (%d)"), Roofs), Roofs >= Over);

	// Without Through, the lots keep off the ground under the way.
	FDreamCityCompiledCity Plain;
	FDreamCityBuiltCity PlainBuilt;
	if (Build(*this, FString(Town).Replace(TEXT("Through = true; "), TEXT("")), Plain, PlainBuilt))
	{
		TestFalse(TEXT("no piece without Through"), PlainBuilt.Layout.Lots.ContainsByPredicate([](const FDreamCityLot& Lot) { return Lot.Building.IsValid() || Lot.Values.Contains(DreamCity::LotValues::Through); }));
		TestFalse(TEXT("and nothing under the way"), PlainBuilt.Layout.Lots.ContainsByPredicate([](const FDreamCityLot& Lot) { return Inside(Lot.Polygon, FVector2D(-2000.0, 0.0)); }));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityThroughRailTest, "DreamCity.Lots.Through.ARailLineThroughBuildingsTheirStationInThem",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityThroughRailTest::RunTest(const FString& Parameters)
{
	FDreamCityCompiledCity City;
	FDreamCityBuiltCity Built;
	const FString Text = FString(Town).Replace(TEXT("Through = true; "), TEXT("")).Replace(TEXT("        class Street"), Rails);
	if (!Build(*this, Text, City, Built))
	{
		return false;
	}
	int32 Under = 0;
	int32 Over = 0;
	int32 Wrong = 0;
	for (const FDreamCityLot& Lot : Built.Layout.Lots)
	{
		if (Lot.Values.Contains(DreamCity::LotValues::Over))
		{
			++Over;
			Wrong += Lot.BaseZ < 2000.0 + DreamCity::TunnelHeadroom - 1.0 ? 1 : 0;
		}
		else if (Lot.Values.Contains(DreamCity::LotValues::Through))
		{
			++Under;
			// The deck and its platforms, 3 m either side.
			for (const FVector2D& Corner : Lot.Polygon)
			{
				Wrong += FMath::Abs(Corner.Y - 2000.0) > 400.0 + 300.0 + DreamCity::RailMargin + 1.0 ? 1 : 0;
			}
			Wrong += Lot.BaseZ + Lot.Values.FindRef(DreamCity::LotValues::Height) > 2000.0 - DreamCity::DeckThickness - DreamCity::ThroughGap + 1.0 ? 1 : 0;
		}
	}
	TestTrue(FString::Printf(TEXT("pieces under the line (%d) and over it (%d)"), Under, Over), Under >= 3 && Over >= 3);
	TestEqual(TEXT("each where the line leaves room"), Wrong, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityThroughSpansTest, "DreamCity.Lots.Through.BuildingsJoinedOverTheirStreetTheStreetPassingUnder",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityThroughSpansTest::RunTest(const FString& Parameters)
{
	FDreamCityCompiledCity City;
	FDreamCityBuiltCity Built;
	if (!Build(*this, Spanned, City, Built))
	{
		return false;
	}
	const TArray<FDreamCityLot>& Lots = Built.Layout.Lots;
	int32 Spans = 0;
	int32 Wrong = 0;
	const auto Flag = [this, &Wrong](const bool bBad, const TCHAR* What, const FDreamCityLot& Lot)
	{
		if (bBad)
		{
			++Wrong;
			AddError(FString::Printf(TEXT("%s: span %s at %.0f, %.0f high"), What, *Lot.Id.ToString(), Lot.BaseZ, Lot.Values.FindRef(DreamCity::LotValues::Height)));
		}
	};
	TArray<FVector2D> Middles;
	TSet<FDreamCityId> Joined;
	for (const FDreamCityLot& Lot : Lots)
	{
		if (!Lot.Values.Contains(DreamCity::LotValues::Over))
		{
			continue;
		}
		++Spans;
		// A piece of the building with the lesser identity of the two it joins, both ends walls it builds none of.
		TArray<const FDreamCityLot*> Ends;
		for (const FDreamCityLotEdge& Edge : Lot.Edges)
		{
			if (Edge.Category == EDreamCityEdgeCategory::Party)
			{
				Ends.Add(LotOf(Lots, Edge.Neighbor));
				Flag(Edge.bOwnsParty, TEXT("builds a wall it shares"), Lot);
			}
		}
		if (Ends.Num() != 2 || !Ends[0] || !Ends[1])
		{
			Flag(true, TEXT("does not join two buildings"), Lot);
			continue;
		}
		Joined.Add(Ends[0]->Id);
		Joined.Add(Ends[1]->Id);
		const FDreamCityLot& Lesser = Ends[0]->Id < Ends[1]->Id ? *Ends[0] : *Ends[1];
		Flag(Lot.Building != Lesser.Id || Lot.Seed != Lesser.Seed || Lot.Grammar != Lesser.Grammar || !Lot.Use.IsNone(), TEXT("not a piece of the lesser building"), Lot);
		// Two floors up, over the street's headroom, to the lower building's top.
		const double Base = FMath::Max(Ends[0]->BaseZ, Ends[1]->BaseZ);
		const double Top = FMath::Min(Ends[0]->BaseZ + Ends[0]->Values.FindRef(DreamCity::LotValues::Height), Ends[1]->BaseZ + Ends[1]->Values.FindRef(DreamCity::LotValues::Height));
		Flag(!FMath::IsNearlyEqual(Lot.BaseZ, Base + 700.0, 1.0) || Lot.BaseZ < DreamCity::TunnelHeadroom || !FMath::IsNearlyEqual(Lot.BaseZ + Lot.Values.FindRef(DreamCity::LotValues::Height), Top, 1.0)
			|| !FMath::IsNearlyEqual(Lot.Values.FindRef(DreamCity::LotValues::Over), Lot.BaseZ - Lesser.BaseZ, 1.0), TEXT("not from its floor to the lower top"), Lot);
		// 10 m along a street, over it from kerb to kerb.
		const FBox2D Box(Lot.Polygon);
		const bool bOver = Box.Min.Y < -6500.0 && Box.Max.Y > -5500.0 || Box.Min.Y < -500.0 && Box.Max.Y > 500.0 || Box.Min.Y < 5500.0 && Box.Max.Y > 6500.0;
		Flag(!FMath::IsNearlyEqual(Box.GetSize().X, 1000.0, 2.0) || !bOver, TEXT("not 10 m wide across a street"), Lot);
		Middles.Add(Box.GetCenter());
	}
	TestTrue(FString::Printf(TEXT("buildings joined over the street (%d)"), Spans), Spans >= 2);
	TestEqual(TEXT("each as it should be"), Wrong, 0);
	// Along the street, 30 m apart at least.
	int32 Near = 0;
	for (int32 A = 0; A < Middles.Num(); ++A)
	{
		for (int32 B = A + 1; B < Middles.Num(); ++B)
		{
			Near += FMath::Abs(Middles[A].Y - Middles[B].Y) < 2000.0 && FMath::Abs(Middles[A].X - Middles[B].X) < 3000.0 - 1.0 ? 1 : 0;
		}
	}
	TestEqual(TEXT("as far apart as they ask"), Near, 0);
	// What they join is not bridged as well.
	TestFalse(TEXT("no bridge from a building joined over the street"), Built.Layout.Skybridges.ContainsByPredicate([&Joined](const FDreamCitySkybridge& Bridge)
	{
		return Joined.Contains(Bridge.FromLot) || Joined.Contains(Bridge.ToLot);
	}));

	// Their undersides drawn over the street.
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	int32 Roofs = 0;
	for (const FDreamCitySurfaceMesh& Surface : Data->Surfaces)
	{
		for (int32 Index = 0; Surface.Kind == EDreamCitySurfaceKind::Tunnel && Index + 2 < Surface.Indices.Num(); Index += 3)
		{
			const FVector3f A = Surface.Positions[Surface.Indices[Index]];
			const FVector3f B = Surface.Positions[Surface.Indices[Index + 1]];
			const FVector3f C = Surface.Positions[Surface.Indices[Index + 2]];
			Roofs += FMath::Abs(A.Z - 715.0f) < 2.0f && ((B - A) ^ (C - A)).Z < 0.0f ? 1 : 0;
		}
	}
	TestTrue(FString::Printf(TEXT("their undersides (%d)"), Roofs), Roofs >= Spans);
	// And lamps under them.
	int32 Lamps = 0;
	for (const FDreamCitySurfaceMesh& Surface : Data->Surfaces)
	{
		for (int32 Index = 0; Surface.Kind == EDreamCitySurfaceKind::Lamp && Index + 2 < Surface.Indices.Num(); Index += 3)
		{
			Lamps += FMath::Abs(Surface.Positions[Surface.Indices[Index]].Z - 710.0f) < 2.0f ? 1 : 0;
		}
	}
	TestTrue(FString::Printf(TEXT("lamps under them (%d)"), Lamps), Lamps >= Spans);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityThroughLandmarkTest, "DreamCity.Lots.Through.ALandmarkArchesOverItsStreetAndAWayPassesThroughAnother",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityThroughLandmarkTest::RunTest(const FString& Parameters)
{
	FDreamCityCompiledCity City;
	FDreamCityBuiltCity Built;
	const FString Text = FString(Town).Replace(TEXT("    district All"),
		TEXT("    landmark Gate { Footprint = rect(Size = (20m, 30m), Center = (60m, 60m)); Grammar = Box; Height = 30m; Arch = 7m; }\n")
		TEXT("    landmark Tower { Footprint = rect(Size = (20m, 20m), Center = (-20m, 10m)); Grammar = Box; Height = 40m; }\n")
		TEXT("    district All"));
	if (!Build(*this, Text, City, Built))
	{
		return false;
	}
	const TArray<FDreamCityLot>& Lots = Built.Layout.Lots;
	const auto Within = [](const FDreamCityLot& Lot, const FBox2D& Box)
	{
		return !Lot.Polygon.ContainsByPredicate([&Box](const FVector2D& Corner) { return !Box.ExpandBy(1.0).IsInside(Corner); });
	};
	const FBox2D Gate(FVector2D(5000.0, 4500.0), FVector2D(7000.0, 7500.0));
	const FBox2D Tower(FVector2D(-3000.0, 0.0), FVector2D(-1000.0, 2000.0));
	int32 GateBeside = 0;
	int32 GateOver = 0;
	int32 TowerUnder = 0;
	int32 TowerOver = 0;
	int32 Wrong = 0;
	const auto Flag = [this, &Wrong](const bool bBad, const TCHAR* What, const FDreamCityLot& Lot)
	{
		if (bBad)
		{
			++Wrong;
			AddError(FString::Printf(TEXT("%s: lot %s at %.0f, %.0f high"), What, *Lot.Id.ToString(), Lot.BaseZ, Lot.Values.FindRef(DreamCity::LotValues::Height)));
		}
	};
	for (const FDreamCityLot& Lot : Lots)
	{
		const double Height = Lot.Values.FindRef(DreamCity::LotValues::Height);
		const FDreamCityLot* Building = Lot.Building.IsValid() ? LotOf(Lots, Lot.Building) : nullptr;
		if (Within(Lot, Gate) && Lot.Values.Contains(DreamCity::LotValues::Landmark))
		{
			if (Lot.Values.Contains(DreamCity::LotValues::Over))
			{
				// Over the street, 7 m up, to the gate's top; for nothing.
				++GateOver;
				Flag(!FMath::IsNearlyEqual(Lot.BaseZ, 700.0, 1.0) || !FMath::IsNearlyEqual(Lot.BaseZ + Height, 3000.0, 1.0) || !Lot.Use.IsNone() || !Building, TEXT("the gate over its street"), Lot);
				const FBox2D Box(Lot.Polygon);
				Flag(Box.Min.Y > 5200.0 || Box.Max.Y < 6800.0, TEXT("not over the whole street"), Lot);
			}
			else
			{
				++GateBeside;
				Flag(!FMath::IsNearlyEqual(Height, 3000.0) || Lot.Values.Contains(DreamCity::LotValues::Through), TEXT("the gate beside its street"), Lot);
			}
		}
		if (Within(Lot, Tower) && Lot.Values.Contains(DreamCity::LotValues::Landmark))
		{
			if (Lot.Values.Contains(DreamCity::LotValues::Over))
			{
				++TowerOver;
				Flag(Lot.BaseZ < 1400.0 + DreamCity::TunnelHeadroom - 1.0 || !FMath::IsNearlyEqual(Lot.BaseZ + Height, 4000.0, 1.0), TEXT("the tower over the way"), Lot);
			}
			else if (Lot.Values.Contains(DreamCity::LotValues::Through))
			{
				++TowerUnder;
				Flag(Lot.BaseZ + Height > 1400.0 - DreamCity::DeckThickness - DreamCity::ThroughGap + 1.0, TEXT("the tower under the way"), Lot);
			}
			else
			{
				Flag(!FMath::IsNearlyEqual(Height, 4000.0), TEXT("the tower beside the way"), Lot);
			}
		}
	}
	TestTrue(FString::Printf(TEXT("the gate beside its street (%d) and over it (%d)"), GateBeside, GateOver), GateBeside == 2 && GateOver == 1);
	TestTrue(FString::Printf(TEXT("the tower under the way (%d) and over it (%d)"), TowerUnder, TowerOver), TowerUnder == 1 && TowerOver == 1);
	TestEqual(TEXT("each as it should be"), Wrong, 0);
	TestFalse(TEXT("the gate is not said to stand on its street, nor in no block"), Built.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic)
	{
		return Diagnostic.Code == TEXT("DCT5301") || Diagnostic.Code == TEXT("DCT5303");
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityThroughWrongTest, "DreamCity.Lots.Through.TheDctSaysThroughIsTrueOrFalse",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityThroughWrongTest::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("a road class's Through is true or false"), DreamCity::Dct::Compile(FString(Town).Replace(TEXT("Through = true;"), TEXT("Through = 1;"))).HasErrors());
	const FString Text = FString(Town).Replace(TEXT("Through = true; "), TEXT("")).Replace(TEXT("        class Street"), Rails);
	TestFalse(TEXT("a rail class's too"), DreamCity::Dct::Compile(Text).HasErrors());
	TestTrue(TEXT("and nothing else"), DreamCity::Dct::Compile(Text.Replace(TEXT("Through = true;"), TEXT("Through = 2m;"))).HasErrors());

	// A landmark arches 3 m to 100 m over its streets.
	for (const TPair<const TCHAR*, bool> Arch : { TPair<const TCHAR*, bool>(TEXT("7m"), false), TPair<const TCHAR*, bool>(TEXT("1m"), true), TPair<const TCHAR*, bool>(TEXT("120m"), true) })
	{
		const FString Landmark = FString::Printf(TEXT("    landmark Gate { Footprint = rect(Size = (20m, 30m), Center = (60m, 60m)); Height = 30m; Arch = %s; }\n    district All"), Arch.Key);
		TestEqual(FString::Printf(TEXT("Arch = %s"), Arch.Key), DreamCity::Dct::Compile(FString(Town).Replace(TEXT("    district All"), *Landmark)).HasErrors(), Arch.Value);
	}

	// Spans are spans(...) or none.
	const TCHAR* const Asked = TEXT("Spans = spans(Chance = 100%, Floors = 2..2, Width = 10m, Spacing = 30m);");
	TestFalse(TEXT("spans(...)"), DreamCity::Dct::Compile(Spanned).HasErrors());
	TestFalse(TEXT("none"), DreamCity::Dct::Compile(FString(Spanned).Replace(Asked, TEXT("Spans = none;"))).HasErrors());
	for (const TCHAR* Wrong : { TEXT("Spans = spans(Width = 1m);"), TEXT("Spans = spans(Floors = 0..2);"), TEXT("Spans = bridges();"), TEXT("Spans = spans(Height = 3m);") })
	{
		TestTrue(FString::Printf(TEXT("refused: %s"), Wrong), DreamCity::Dct::Compile(FString(Spanned).Replace(Asked, Wrong)).HasErrors());
	}
	return true;
}

#endif
