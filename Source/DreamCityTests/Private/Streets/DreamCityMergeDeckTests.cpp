// Copyright DreamMoon. All Rights Reserved.

// Off the ground, roads meet as decks: a ramp merging onto a raised freeway comes up level with it at its nose, its taper
// lying level with the freeway beside it however it climbs, open to the air along its far edge with a face down to the slab
// and a parapet, and none along the freeway's kerb it carries on into; at its other end it comes down to the street's
// junction level with it; and nowhere is there a hole or a step nothing stands across.

#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "DreamCitySeams.h"
#include "DreamCityViaducts.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityMergeDeckTests
{
	using namespace DreamCityTests;

	// A freeway on level 1 along X, climbing 2% from 10 m to 22 m, well up on piers; a ramp coming up off a street 40 m south
	// of it to merge onto it at x = 0, 16 m up.
	const TCHAR* const MergeCity = TEXT(R"DCT(city Merge(Seed = 41)
{
    Boundary = rect(Size = (700m, 300m));

    network {
        Highway = line((-300m, 0m, 10m), (300m, 0m, 22m), Class = Free, Level = 1);
        Feeder  = line((-250m, -40m, 0m), (0m, 0m, 16m), Class = Ramp, Level = 1);
        Avenue  = line((-320m, -40m), (320m, -40m), Class = Street);
        class Free   { Width = 14m; Sidewalk = 0m; Lanes = (2, 2); Access = Controlled; Piers = 30m; }
        class Ramp   { Width = 5m; Sidewalk = 0m; Lanes = 1; Piers = 25m; }
        class Street { Width = 10m; Sidewalk = 2m; Lanes = (1, 1); }
    }

    district Town {
        Fill = none;
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
    }
}
)DCT");

	FDreamCityBuiltCity Build(FAutomationTestBase& Test, const FString& Name, const FString& Text, FDreamCityCompiledCity& OutCity)
	{
		FFileTable Files = SmallFiles();
		const FString Path = FString::Printf(TEXT("Cities/%s.dct"), *Name);
		Files.Texts.Add(Path, Text);
		OutCity = DreamCity::Project::CompileCity(Path, SmallSources(Files));
		for (const FDreamCityDiagnostic& Diagnostic : OutCity.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		return DreamCity::Project::BuildCity(OutCity);
	}

	/** How many of a surface's corners lie within Radius of a point in plan, between two heights. */
	int32 CornersNear(const FDreamCitySurfaceMesh& Surface, const FVector2D& Point, const double Radius, const double Low, const double High)
	{
		int32 Count = 0;
		for (const FVector3f& Corner : Surface.Positions)
		{
			Count += FVector2D::Distance(FVector2D(Corner.X, Corner.Y), Point) < Radius && Corner.Z >= Low && Corner.Z <= High ? 1 : 0;
		}
		return Count;
	}
}

using namespace DreamCityMergeDeckTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityMergeDeckTest, "DreamCity.Streets.Merge.ARampMeetsARaisedFreewayLevelAtItsNose",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityMergeDeckTest::RunTest(const FString& Parameters)
{
	FDreamCityCompiledCity City;
	const FDreamCityBuiltCity Built = Build(*this, TEXT("Merge"), MergeCity, City);
	const FDreamCityLayout& Layout = Built.Layout;
	const FDreamCityStreets& Streets = Layout.Streets;
	// The freeway's height at a point: 16 m at the origin, 2% up eastward.
	const auto FreewayZ = [](const FVector2D& Point) { return 1600.0 + 0.02 * Point.X; };

	int32 Merge = INDEX_NONE;
	for (int32 Node = 0; Node < Streets.Junctions.Num(); ++Node)
	{
		Merge = Streets.Junctions[Node].bMerge ? Node : Merge;
	}
	if (!TestTrue(TEXT("the ramp merges onto the freeway"), Merge != INDEX_NONE))
	{
		return true;
	}
	const FDreamCityJunction& Junction = Streets.Junctions[Merge];
	if (!TestEqual(TEXT("by one taper"), Junction.Tapers.Num(), 1) || !TestEqual(TEXT("its corners' heights set"), Junction.TaperHeights.Num(), 1))
	{
		return true;
	}
	const TArray<FVector2D>& Taper = Junction.Tapers[0];
	for (int32 Corner = 0; Corner < Taper.Num() && Corner < Junction.TaperHeights[0].Num(); ++Corner)
	{
		TestEqual(FString::Printf(TEXT("taper corner %d level with the freeway beside it"), Corner), Junction.TaperHeights[0][Corner], FreewayZ(Taper[Corner]), 2.0);
	}

	// The ramp at its nose, level with the freeway there, though drawn from 0 m 250 m off to 16 m at the node.
	const TArray<int32>& Legs = Streets.LegLinks[Merge];
	bool bRamp = false;
	for (int32 Leg = 0; Leg < Legs.Num() && Leg < Junction.Cuts.Num(); ++Leg)
	{
		if (Junction.Cuts[Leg].Setback <= 0)
		{
			continue;
		}
		const FDreamCityNodeLink& Link = Layout.Network.Nodes[Merge].Links[Legs[Leg]];
		const FDreamCityRoadStrip& Carriageway = Streets.Roads[Link.SubEdge].Carriageway;
		if (!TestTrue(TEXT("the ramp's surface"), Carriageway.Left.Num() >= 2 && Carriageway.Right.Num() >= 2))
		{
			continue;
		}
		bRamp = true;
		const int32 Nose = Link.bLeaves ? 0 : Carriageway.Left.Num() - 1;
		const FVector Middle = (Carriageway.Left[Nose] + Carriageway.Right[Nose]) * 0.5;
		TestEqual(TEXT("the ramp level with the freeway at its nose"), Middle.Z, FreewayZ(FVector2D(Middle)), 2.0);
		const int32 Far = Link.bLeaves ? Carriageway.Left.Num() - 1 : 0;
		// At its far end, where it comes down to the street at a sharp angle and is cut tens of metres short of the node, down
		// at the junction's face, not still metres up.
		const FVector FarMiddle = (Carriageway.Left[Far] + Carriageway.Right[Far]) * 0.5;
		TestEqual(TEXT("and down at the street's junction at its far end"), FarMiddle.Z, 0.0, 2.0);
		for (const FDreamCityRoadLane& Lane : Streets.Roads[Link.SubEdge].Lanes)
		{
			const FVector& End = Link.bLeaves ? Lane.Points[0] : Lane.Points.Last();
			TestEqual(TEXT("its lane with it"), End.Z, FreewayZ(FVector2D(End)), 5.0);
		}
	}
	TestTrue(TEXT("a ramp cut at its nose"), bRamp);

	// Baked: along the taper's far edge, out in the air, a face down to the slab's underside and a parapet; along the freeway's
	// kerb it lies against, neither.
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	const FDreamCitySurfaceMesh* Viaduct = Data->Surfaces.FindByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Viaduct; });
	if (!TestNotNull(TEXT("what holds them up"), Viaduct))
	{
		return true;
	}
	// The taper's outline on the freeway's kerb, 7 m out, and its far edge, as far out as it reaches: the middle of each.
	TArray<FVector2D> OnKerb;
	double Outmost = 0.0;
	for (const FVector2D& Corner : Taper)
	{
		Outmost = FMath::Max(Outmost, FMath::Abs(Corner.Y));
		if (FMath::Abs(FMath::Abs(Corner.Y) - 700.0) < 50.0)
		{
			OnKerb.Add(Corner);
		}
	}
	const TArray<FVector2D> Far = Taper.FilterByPredicate([Outmost](const FVector2D& Corner) { return FMath::Abs(Corner.Y) > Outmost - 50.0; });
	if (!TestTrue(TEXT("the taper lies on the freeway's kerb"), OnKerb.Num() >= 2) || !TestTrue(TEXT("and runs out beside it"), Far.Num() >= 2 && Outmost > 900.0))
	{
		return true;
	}
	const auto Middle = [](const TArray<FVector2D>& Points)
	{
		FVector2D West = Points[0];
		FVector2D East = Points[0];
		for (const FVector2D& Point : Points)
		{
			West = Point.X < West.X ? Point : West;
			East = Point.X > East.X ? Point : East;
		}
		return (West + East) * 0.5;
	};
	const FVector2D FarEdge = Middle(Far);
	const FVector2D Kerb = Middle(OnKerb);
	TestTrue(TEXT("a face down the taper's far edge"), CornersNear(*Viaduct, FarEdge, 150.0, FreewayZ(FarEdge) - DreamCity::DeckThickness - 5.0, FreewayZ(FarEdge) - DreamCity::DeckThickness + 5.0) > 0);
	TestTrue(TEXT("and a parapet on it"), CornersNear(*Viaduct, FarEdge, 150.0, FreewayZ(FarEdge) + 100.0, FreewayZ(FarEdge) + 120.0) > 0);
	TestEqual(TEXT("no parapet along the freeway's kerb the taper lies against"), CornersNear(*Viaduct, Kerb, 150.0, FreewayZ(Kerb) + 50.0, FreewayZ(Kerb) + 200.0), 0);
	TestTrue(TEXT("but along it where no taper lies"), CornersNear(*Viaduct, FVector2D(15000.0, -700.0), 300.0, FreewayZ(FVector2D(15000.0, 0.0)) + 100.0, FreewayZ(FVector2D(15000.0, 0.0)) + 120.0) > 0);

	// Nowhere in the city a hole, nor a step nothing stands across.
	const FDreamCitySeams Seams = DreamCity::FindSeams(Data->Surfaces, { FVector2D(-35000.0, -15000.0), FVector2D(35000.0, -15000.0), FVector2D(35000.0, 15000.0), FVector2D(-35000.0, 15000.0) });
	TestEqual(TEXT("no hole"), Seams.Holes.Num(), 0);
	TestEqual(TEXT("no open step"), Seams.Steps.Num(), 0);
	for (int32 Index = 0; Index < Seams.Steps.Num() && Index < 5; ++Index)
	{
		AddInfo(FString::Printf(TEXT("a step at %s, %.0f cm"), *Seams.Steps[Index].ToString(), Seams.Drops[Index]));
	}
	for (int32 Index = 0; Index < Seams.Holes.Num() && Index < 5; ++Index)
	{
		AddInfo(FString::Printf(TEXT("a hole at %s"), *Seams.Holes[Index].ToString()));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityMergeBendTest, "DreamCity.Streets.Merge.ATaperFollowsItsFreewayWhereItsProfileBends",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityMergeBendTest::RunTest(const FString& Parameters)
{
	// The freeway level at 16 m on past the node at x = 0 to x = 25 m, then climbing 4%: the taper runs 90 m on past the node
	// beside it, and drawn from its corners alone would cut across the bend, a metre and more above the deck there.
	FDreamCityCompiledCity City;
	const FDreamCityBuiltCity Built = Build(*this, TEXT("Bend"), FString(MergeCity).Replace(TEXT("line((-300m, 0m, 10m), (300m, 0m, 22m)"), TEXT("line((-300m, 0m, 16m), (0m, 0m, 16m), (25m, 0m, 16m), (300m, 0m, 27m)")), City);
	const auto FreewayZ = [](const double X) { return X <= 2500.0 ? 1600.0 : 1600.0 + 0.04 * (X - 2500.0); };
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	const FDreamCitySurfaceMesh* Carriageway = Data->Surfaces.FindByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Carriageway; });
	if (!TestNotNull(TEXT("the carriageway"), Carriageway))
	{
		return true;
	}
	// The highest face up over a point, cm; -1 where none is.
	const auto TopAt = [Carriageway](const FVector2D& Point)
	{
		double Top = -1.0;
		for (int32 Index = 0; Index + 2 < Carriageway->Indices.Num(); Index += 3)
		{
			const FVector A(Carriageway->Positions[Carriageway->Indices[Index]]);
			const FVector B(Carriageway->Positions[Carriageway->Indices[Index + 1]]);
			const FVector C(Carriageway->Positions[Carriageway->Indices[Index + 2]]);
			const double Area = (B.X - A.X) * (C.Y - A.Y) - (C.X - A.X) * (B.Y - A.Y);
			if (FMath::Abs(Area) < 1e-6)
			{
				continue;
			}
			const double W0 = ((B.X - Point.X) * (C.Y - Point.Y) - (C.X - Point.X) * (B.Y - Point.Y)) / Area;
			const double W1 = ((C.X - Point.X) * (A.Y - Point.Y) - (A.X - Point.X) * (C.Y - Point.Y)) / Area;
			if (W0 >= -1e-6 && W1 >= -1e-6 && 1.0 - W0 - W1 >= -1e-6)
			{
				Top = FMath::Max(Top, W0 * A.Z + W1 * B.Z + (1.0 - W0 - W1) * C.Z);
			}
		}
		return Top;
	};
	// The taper's lane, 9.5 m south of the freeway's middle, from the node on.
	int32 Over = 0;
	for (const double X : { 0.0, 2000.0, 4000.0, 6000.0 })
	{
		const double Top = TopAt(FVector2D(X, -950.0));
		if (Top < 0.0)
		{
			continue;
		}
		++Over;
		TestEqual(FString::Printf(TEXT("the taper at x = %.0f m level with the freeway beside it"), X / 100.0), Top, FreewayZ(X), 10.0);
	}
	TestTrue(FString::Printf(TEXT("the taper paves the lane beside the freeway (%d of 4 places)"), Over), Over >= 3);
	// And no crack along the kerb the two share, bend or none: just inside it the freeway, just outside the taper.
	double Worst = 0.0;
	double WorstX = 0.0;
	int32 Across = 0;
	for (double X = -1000.0; X <= 9000.0; X += 50.0)
	{
		const double Freeway = TopAt(FVector2D(X, -690.0));
		const double Taper = TopAt(FVector2D(X, -710.0));
		if (Freeway < 0.0 || Taper < 0.0)
		{
			continue;
		}
		++Across;
		if (FMath::Abs(Freeway - Taper) > Worst)
		{
			Worst = FMath::Abs(Freeway - Taper);
			WorstX = X;
		}
	}
	TestTrue(FString::Printf(TEXT("the kerb crossed in places (%d)"), Across), Across > 100);
	TestTrue(FString::Printf(TEXT("the taper level with the freeway across their kerb (worst %.1f cm at x = %.1f m)"), Worst, WorstX / 100.0), Worst < 1.0);
	return true;
}

#endif
