// Copyright DreamMoon. All Rights Reserved.

// A deck: a raised floor for people on foot at its height, the ground under it kept from the lots and paved, a landmark on it
// standing on it, walked round inside its edge and reached by stairs from the sidewalk; baked as a slab on columns with a
// parapet open where the stairs come through.

#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "DreamCityViaducts.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityDeckTests
{
	using namespace DreamCityTests;

	bool Inside(const FVector2D& Point, TConstArrayView<FVector2D> Ring)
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

	// The deck's floor, less a metre round: x 10 m to 70 m, y -75 m to -25 m.
	const FBox2D Within(FVector2D(1100.0, -7400.0), FVector2D(6900.0, -2600.0));

	// A street along X; south of it a deck 6 m up, 60 m by 50 m, a tower on it, and stairs from the south sidewalk climbing to a
	// landing that runs onto the deck across its north edge.
	const TCHAR* const DeckCity = TEXT(R"DCT(city Decks(Seed = 21)
{
    Boundary = rect(Size = (300m, 200m));

    network {
        Main   = line((-160m, 0m), (160m, 0m), Class = Street);
        Cross  = line((0m, -110m), (0m, 110m), Class = Street);
        Stairs = line((40m, -8m, 0m), (40m, -22m, 6m), (40m, -35m, 6m), Class = Steps, Level = 1);
        class Street { Width = 10m; Sidewalk = 2m; Lanes = (1, 1); Crossing = 3m; }
        class Steps  { Width = 3m; Sidewalk = 0m; Foot = true; }
    }

    deck Podium {
        Area = rect(Size = (60m, 50m), Center = (40m, -50m));
        Height = 6m;
    }

    landmark Tower {
        Footprint = rect(Size = (20m, 20m), Center = (45m, -55m));
        Height = 40m;
    }

    district Town {
        Fill = none;
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
    }
}
)DCT");
}

using namespace DreamCityDeckTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDeckTest, "DreamCity.Streets.Deck.ADeckIsAFloorOnColumnsWalkedRoundAndReachedByStairs",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDeckTest::RunTest(const FString& Parameters)
{
	FFileTable Files = SmallFiles();
	Files.Texts.Add(TEXT("Cities/Decks.dct"), DeckCity);
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Decks.dct"), SmallSources(Files));
	for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
	{
		if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
		{
			AddError(Diagnostic.ToString());
		}
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityLayout& Layout = Built.Layout;
	if (!TestEqual(TEXT("one deck"), Layout.Decks.Num(), 1))
	{
		return true;
	}
	const FDreamCityDeck& Deck = Layout.Decks[0];
	TestEqual(TEXT("its floor 6 m over the ground"), Deck.Z, 600.0, 1.0);

	// Nothing but the tower is built on its ground; the ground is paved; the tower stands on the deck.
	const FDreamCityLot* Tower = Layout.Lots.FindByPredicate([](const FDreamCityLot& Lot) { return Lot.Values.Contains(DreamCity::LotValues::Landmark); });
	TestTrue(TEXT("there are lots round it"), Layout.Lots.Num() > 5);
	int32 Samples = 0;
	int32 Under = 0;
	int32 Paved = 0;
	for (double Y = Within.Min.Y; Y <= Within.Max.Y; Y += 400.0)
	{
		for (double X = Within.Min.X; X <= Within.Max.X; X += 400.0)
		{
			++Samples;
			Under += Layout.Lots.ContainsByPredicate([X, Y, Tower](const FDreamCityLot& Lot) { return &Lot != Tower && Inside(FVector2D(X, Y), Lot.Polygon); }) ? 1 : 0;
			Paved += Layout.Plazas.ContainsByPredicate([X, Y](const FDreamCityOpenArea& Open) { return Inside(FVector2D(X, Y), Open.Area.Outer.Points); }) ? 1 : 0;
		}
	}
	TestEqual(TEXT("no lot under it"), Under, 0);
	TestEqual(TEXT("the ground under it paved"), Paved, Samples);
	if (TestNotNull(TEXT("the tower"), Tower))
	{
		TestEqual(TEXT("standing on the deck"), Tower->BaseZ, 600.0, 1.0);
		TestFalse(TEXT("with no clearance under it"), Tower->Values.Contains(DreamCity::LotValues::Clearance));
	}
	TestFalse(TEXT("and nothing said of it standing off a block"), Layout.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic)
	{
		return Diagnostic.Code == TEXT("DCT5301") || Diagnostic.Code == TEXT("DCT5303");
	}));

	// Walked round inside its edge, and reached from the south sidewalk by the stairs.
	int32 Round = 0;
	for (const FDreamCityWalkway& Walk : Layout.Traffic.Walkways)
	{
		Round += Walk.SubEdge == Deck.Id ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("walked round (%d ways)"), Round), Round >= 4);
	TArray<TArray<int32>> Next;
	Next.SetNum(Layout.Traffic.WalkNodes.Num());
	for (const FDreamCityWalkway& Walk : Layout.Traffic.Walkways)
	{
		if (Walk.Kind != EDreamCityWalkwayKind::Crossing && Next.IsValidIndex(Walk.Start) && Next.IsValidIndex(Walk.End))
		{
			Next[Walk.Start].Add(Walk.End);
			Next[Walk.End].Add(Walk.Start);
		}
	}
	int32 Sidewalk = INDEX_NONE;
	double Nearest = TNumericLimits<double>::Max();
	for (int32 Index = 0; Index < Layout.Traffic.WalkNodes.Num(); ++Index)
	{
		const double Distance = FVector::Distance(Layout.Traffic.WalkNodes[Index], FVector(4000.0, -600.0, 0.0));
		if (Distance < Nearest)
		{
			Nearest = Distance;
			Sidewalk = Index;
		}
	}
	TSet<int32> Reached = { Sidewalk };
	TArray<int32> Open = { Sidewalk };
	bool bOnDeck = false;
	while (!Open.IsEmpty())
	{
		const int32 At = Open.Pop();
		bOnDeck |= DreamCity::DeckAt(Layout.Decks, Layout.Traffic.WalkNodes[At], 1.0) != INDEX_NONE;
		for (const int32 To : Next.IsValidIndex(At) ? Next[At] : TArray<int32>())
		{
			if (!Reached.Contains(To))
			{
				Reached.Add(To);
				Open.Add(To);
			}
		}
	}
	TestTrue(TEXT("up the stairs from the sidewalk onto it"), bOnDeck);

	// Columns under it, a column every 12 m each way; a slab, its parapet open where the stairs come through.
	TestEqual(TEXT("its columns"), DreamCity::PlaceDeckColumns(Layout).Num(), 20);
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	const FDreamCitySurfaceMesh* Structure = Data->Surfaces.FindByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Viaduct; });
	const FDreamCitySurfaceMesh* Paving = Data->Surfaces.FindByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Plaza; });
	if (TestNotNull(TEXT("what holds it up"), Structure) && TestNotNull(TEXT("its floor"), Paving))
	{
		int32 Parapet = 0;
		int32 InTheOpening = 0;
		int32 Feet = 0;
		for (const FVector3f& Point : Structure->Positions)
		{
			if (FMath::IsNearlyEqual(Point.Z, 710.0f, 1.0f))
			{
				++Parapet;
				InTheOpening += FMath::Abs(Point.Y + 2500.0f) < 50.0f && FMath::Abs(Point.X - 4000.0f) < 190.0f ? 1 : 0;
			}
			// Their footings half a metre into the land, which stands a kerb above the road.
			Feet += Point.Z < -30.0f && Point.Z > -100.0f ? 1 : 0;
		}
		TestTrue(TEXT("a parapet round it"), Parapet >= 16);
		TestEqual(TEXT("open where the stairs come through"), InTheOpening, 0);
		TestTrue(TEXT("columns standing in the ground"), Feet >= 80);
		TestTrue(TEXT("its floor paved at its height"), Paving->Positions.ContainsByPredicate([](const FVector3f& Point) { return FMath::IsNearlyEqual(Point.Z, 600.0f, 1.0f); }));
	}

	// A deck needs an Area; it takes no other values.
	for (const TCHAR* Bad : { TEXT("Area = rect(Size = (60m, 50m), Center = (40m, -50m));"), TEXT("Height = 6m;") })
	{
		FFileTable Wrong = SmallFiles();
		Wrong.Texts.Add(TEXT("Cities/Decks.dct"), FString(DeckCity).Replace(Bad, FCString::Strcmp(Bad, TEXT("Height = 6m;")) == 0 ? TEXT("Floors = 2;") : TEXT("")));
		const FDreamCityCompiledCity Said = DreamCity::Project::CompileCity(TEXT("Cities/Decks.dct"), SmallSources(Wrong));
		TestTrue(FString::Printf(TEXT("without %s it is said"), Bad), Said.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error; }));
	}
	return true;
}

#endif
