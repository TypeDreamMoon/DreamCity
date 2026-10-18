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
	// The taper's corners on the freeway's kerb, 7 m out, and those out beside it: its far edge runs between the latter.
	TArray<FVector2D> OnKerb;
	TArray<FVector2D> Beside;
	for (const FVector2D& Corner : Taper)
	{
		(FMath::Abs(FMath::Abs(Corner.Y) - 700.0) < 50.0 ? OnKerb : Beside).Add(Corner);
	}
	if (!TestEqual(TEXT("two corners on the freeway's kerb"), OnKerb.Num(), 2) || !TestEqual(TEXT("two beside it"), Beside.Num(), 2))
	{
		return true;
	}
	const FVector2D FarEdge = (Beside[0] + Beside[1]) * 0.5;
	const FVector2D Kerb = (OnKerb[0] + OnKerb[1]) * 0.5;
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

#endif
