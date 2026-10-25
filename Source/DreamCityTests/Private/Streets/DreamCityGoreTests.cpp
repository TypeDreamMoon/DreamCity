// Copyright DreamMoon. All Rights Reserved.

// The gores where ramps part from a freeway and join it: the wedge between their facing edges from where they part out to
// where they are 3 m apart, paved, its sides lined and chevrons across it; its nose facing the traffic where the ramp leaves,
// not where it joins.

#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityGores.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityGoreTests
{
	using namespace DreamCityTests;

	// A one-way freeway on level 1 along X, eastward, 16 m up at x = 0 and climbing 2%; a ramp coming up off a street 40 m south
	// of it to join it at x = 0, and another leaving it at x = 100 m down to the street.
	const TCHAR* const GoreCity = TEXT(R"DCT(city Gores(Seed = 43)
{
    Boundary = rect(Size = (700m, 300m));

    network {
        Highway = line((-300m, 0m, 10m), (300m, 0m, 22m), Class = Free, Level = 1);
        Entry   = line((-250m, -40m, 0m), (0m, 0m, 16m), Class = Ramp, Level = 1);
        Exit    = line((100m, 0m, 18m), (300m, -40m, 0m), Class = Ramp, Level = 1);
        Avenue  = line((-320m, -40m), (320m, -40m), Class = Street);
        class Free   { Width = 14m; Sidewalk = 0m; Lanes = (2, 0); Access = Controlled; Piers = 30m; }
        class Ramp   { Width = 5m; Sidewalk = 0m; Lanes = 1; Piers = 25m; }
        class Street { Width = 10m; Sidewalk = 2m; Lanes = (1, 1); }
    }

    district Town {
        Fill = none;
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
    }
}
)DCT");

	FDreamCityBuiltCity Build(FAutomationTestBase& Test, FDreamCityCompiledCity& OutCity)
	{
		FFileTable Files = SmallFiles();
		Files.Texts.Add(TEXT("Cities/Gores.dct"), GoreCity);
		OutCity = DreamCity::Project::CompileCity(TEXT("Cities/Gores.dct"), SmallSources(Files));
		for (const FDreamCityDiagnostic& Diagnostic : OutCity.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		return DreamCity::Project::BuildCity(OutCity);
	}

	/** The highest face up of a surface over a point, cm; -1 where none is. */
	double TopAt(const FDreamCitySurfaceMesh& Surface, const FVector2D& Point)
	{
		double Top = -1.0;
		for (int32 Index = 0; Index + 2 < Surface.Indices.Num(); Index += 3)
		{
			const FVector A(Surface.Positions[Surface.Indices[Index]]);
			const FVector B(Surface.Positions[Surface.Indices[Index + 1]]);
			const FVector C(Surface.Positions[Surface.Indices[Index + 2]]);
			const double Area = (B.X - A.X) * (C.Y - A.Y) - (C.X - A.X) * (B.Y - A.Y);
			if (FMath::Abs(Area) < 1e-6 || FVector::CrossProduct(B - A, C - A).GetSafeNormal().Z < 0.9)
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
	}

	/** Where along a gore's middle a station lies, and which way it runs there. */
	FVector2D MiddleAt(const FDreamCityGore& Gore, const double Station, FVector2D& OutWay)
	{
		const TArray<FVector> Middle = Gore.Middle();
		const TArray<double> Stations = Gore.Stations();
		int32 Segment = 0;
		while (Segment + 2 < Stations.Num() && Stations[Segment + 1] < Station)
		{
			++Segment;
		}
		OutWay = FVector2D(Middle[Segment + 1] - Middle[Segment]).GetSafeNormal();
		const double T = (Station - Stations[Segment]) / FMath::Max(Stations[Segment + 1] - Stations[Segment], 1e-6);
		return FVector2D(FMath::Lerp(Middle[Segment], Middle[Segment + 1], T));
	}
}

using namespace DreamCityGoreTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityGoreShapeTest, "DreamCity.Streets.Gores.ARampPartsFromItsFreewayAtAGoreOutToItsNose",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityGoreShapeTest::RunTest(const FString& Parameters)
{
	FDreamCityCompiledCity City;
	const FDreamCityBuiltCity Built = Build(*this, City);
	const FDreamCityLayout& Layout = Built.Layout;
	const TArray<FDreamCityGore> Gores = DreamCity::Gores(Layout);
	if (!TestEqual(TEXT("a gore where each ramp meets the freeway"), Gores.Num(), 2))
	{
		return true;
	}
	for (const FDreamCityGore& Gore : Gores)
	{
		const bool bExit = Gore.Middle()[0].X > 5000.0;
		const TCHAR* Which = bExit ? TEXT("the exit's") : TEXT("the entry's");
		TestTrue(FString::Printf(TEXT("%s on a ramp's merge with the freeway"), Which), Layout.Streets.Junctions.IsValidIndex(Gore.Node) && Layout.Streets.Junctions[Gore.Node].bMerge);
		TestTrue(FString::Printf(TEXT("%s on the deck"), Which), Gore.bDecked);
		TestTrue(FString::Printf(TEXT("%s begins where the two edges meet (%.1f cm)"), Which, FVector::Dist2D(Gore.Right[0], Gore.Left[0])), FVector::Dist2D(Gore.Right[0], Gore.Left[0]) <= 2.0);
		TestTrue(FString::Printf(TEXT("%s nose 3 m across (%.1f cm)"), Which, Gore.Width()), FMath::IsNearlyEqual(Gore.Width(), DreamCity::GoreNose, 2.0));
		// The exit leaves 11.3 degrees off the freeway's way, the entry joins it at 9.1: 3 m apart 15 m and 19 m out.
		const double Expected = DreamCity::GoreNose / FMath::Tan(FMath::Atan(40.0 / (bExit ? 200.0 : 250.0)));
		TestTrue(FString::Printf(TEXT("%s as long as its angle makes it (%.0f cm, %.0f expected)"), Which, Gore.Length(), Expected), FMath::Abs(Gore.Length() - Expected) < 200.0);
		// Out away from its node: the exit's east of it, the entry's west.
		const TArray<FVector> Middle = Gore.Middle();
		TestTrue(FString::Printf(TEXT("%s runs out from its node"), Which), bExit ? Middle.Last().X > Middle[0].X : Middle.Last().X < Middle[0].X);
		// South of the freeway, its sides at the decks' height: the freeway's, and the ramp's as it eases off it.
		TestTrue(FString::Printf(TEXT("%s between the freeway and the ramp (%.0f cm)"), Which, Middle.Last().Y), Middle.Last().Y < -700.0 && Middle.Last().Y > -1100.0);
		for (int32 Rib = 0; Rib < Gore.Right.Num(); ++Rib)
		{
			const double Deck = 1600.0 + 0.02 * Gore.Right[Rib].X;
			TestTrue(FString::Printf(TEXT("%s rib %d at the freeway's height (%.0f, %.0f; %.0f cm)"), Which, Rib, Gore.Right[Rib].Z, Gore.Left[Rib].Z, Deck),
				FMath::Abs(Gore.Right[Rib].Z - Deck) <= DreamCity::GoreRise && FMath::Abs(Gore.Left[Rib].Z - Deck) <= DreamCity::GoreRise);
			// The ramp kept level with the freeway out to the gore's nose, its own profile only from there: level across.
			TestTrue(FString::Printf(TEXT("%s rib %d level across (%.1f cm)"), Which, Rib, Gore.Right[Rib].Z - Gore.Left[Rib].Z), FMath::Abs(Gore.Right[Rib].Z - Gore.Left[Rib].Z) <= 2.0);
		}
		// The traffic leaving by the exit drives at its nose; that joining by the entry drives away from it.
		TestEqual(FString::Printf(TEXT("%s nose faced"), Which), Gore.bFaced, bExit);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityGorePaintTest, "DreamCity.Streets.Gores.AGoreIsPavedLinedAndHatchedWithChevrons",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityGorePaintTest::RunTest(const FString& Parameters)
{
	FDreamCityCompiledCity City;
	const FDreamCityBuiltCity Built = Build(*this, City);
	const TArray<FDreamCityGore> Gores = DreamCity::Gores(Built.Layout);
	TArray<FDreamCitySurfaceMesh> Surfaces;
	DreamCity::BakeStreets(Built.Layout, Surfaces);
	const FDreamCitySurfaceMesh* Carriageway = Surfaces.FindByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Carriageway; });
	const FDreamCitySurfaceMesh* Marking = Surfaces.FindByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Marking; });
	if (!TestEqual(TEXT("two gores"), Gores.Num(), 2) || !TestNotNull(TEXT("a carriageway"), Carriageway) || !TestNotNull(TEXT("paint"), Marking))
	{
		return true;
	}
	for (const FDreamCityGore& Gore : Gores)
	{
		const double Length = Gore.Length();
		FVector2D Way;
		// Paved, at the decks' height, two thirds of the way out.
		const FVector2D Inside = MiddleAt(Gore, Length * 2.0 / 3.0, Way);
		TestTrue(FString::Printf(TEXT("paved within it (%.0f cm)"), TopAt(*Carriageway, Inside)), FMath::IsNearlyEqual(TopAt(*Carriageway, Inside), Gore.HeightAt(Inside), 2.0));
		// A line just within each side, at its middle.
		const int32 Half = Gore.Right.Num() / 2;
		for (const FVector& Side : { Gore.Right[Half], Gore.Left[Half] })
		{
			const FVector2D Within = FVector2D(Side) + (FVector2D(Gore.Middle()[Half]) - FVector2D(Side)).GetSafeNormal() * 7.0;
			TestTrue(TEXT("a line along its side"), TopAt(*Marking, Within) > Gore.HeightAt(Within));
		}
		// A chevron 1.5 m back from the nose, its point towards where the gore begins: painted just behind its point, bare
		// half way to the next one.
		const FVector2D Apex = MiddleAt(Gore, Length - 150.0, Way);
		TestTrue(TEXT("a chevron's point on its middle"), TopAt(*Marking, Apex + Way * 10.0) > Gore.HeightAt(Apex));
		TestEqual(TEXT("bare between chevrons"), TopAt(*Marking, Apex - Way * 150.0), -1.0);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
