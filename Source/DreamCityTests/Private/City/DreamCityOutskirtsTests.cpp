// Copyright DreamMoon. All Rights Reserved.

// A city that is a world of its own draws its ground on past its boundary as far as its outskirts, its water too, and stands
// a barrier across each road where it meets the edge; a city set into a level of its own stops at its boundary.

#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "DreamCitySeams.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityOutskirtsTests
{
	using namespace DreamCityTests;

	// A street across the city, meeting its boundary at x = -200 m and 200 m; a lake straddling its southern edge.
	FString EdgeCity(const FString& Outskirts)
	{
		return FString::Printf(TEXT(R"DCT(city Edge(Seed = 61)
{
    Boundary = rect(Size = (400m, 300m));
    %s

    network {
        Lake = water(polygon((-60m, -200m), (60m, -200m), (60m, -120m), (-60m, -120m)), Bank = 5m);
        Main = line((-200m, 0m), (200m, 0m), Class = Street);
        class Street { Width = 10m; Sidewalk = 2m; Lanes = (1, 1); }
    }

    district Town {
        Fill = none;
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
    }
}
)DCT"), *Outskirts);
	}

	const FDreamCitySurfaceMesh* SurfaceOf(const UDreamCityData& Data, const EDreamCitySurfaceKind Kind)
	{
		return Data.Surfaces.FindByPredicate([Kind](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == Kind; });
	}

	/** Whether a surface covers a point in plan. */
	bool Covers(const FDreamCitySurfaceMesh* Surface, const FVector2D& Point)
	{
		for (int32 Index = 0; Surface && Index + 2 < Surface->Indices.Num(); Index += 3)
		{
			const FVector2D A(Surface->Positions[Surface->Indices[Index]].X, Surface->Positions[Surface->Indices[Index]].Y);
			const FVector2D B(Surface->Positions[Surface->Indices[Index + 1]].X, Surface->Positions[Surface->Indices[Index + 1]].Y);
			const FVector2D C(Surface->Positions[Surface->Indices[Index + 2]].X, Surface->Positions[Surface->Indices[Index + 2]].Y);
			const double D1 = FVector2D::CrossProduct(B - A, Point - A);
			const double D2 = FVector2D::CrossProduct(C - B, Point - B);
			const double D3 = FVector2D::CrossProduct(A - C, Point - C);
			if ((D1 >= 0 && D2 >= 0 && D3 >= 0) || (D1 <= 0 && D2 <= 0 && D3 <= 0))
			{
				return true;
			}
		}
		return false;
	}

	void Bake(FAutomationTestBase& Test, const FString& Text, UDreamCityData& Out)
	{
		FFileTable Files = SmallFiles();
		Files.Texts.Add(TEXT("Cities/Edge.dct"), Text);
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Edge.dct"), SmallSources(Files));
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		DreamCity::Project::Bake(City, DreamCity::Project::BuildCity(City), Out, [](const FString&) { return false; });
	}
}

using namespace DreamCityOutskirtsTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityOutskirtsTest, "DreamCity.City.Outskirts.AWorldOfItsOwnDrawsItsGroundPastItsEdge",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityOutskirtsTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Own(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	Bake(*this, EdgeCity(TEXT("Outskirts = 100m;")), *Own);
	const FDreamCitySurfaceMesh* Ground = SurfaceOf(*Own, EDreamCitySurfaceKind::Ground);
	TestTrue(TEXT("its ground carried on past its edge"), Covers(Ground, FVector2D(-25000.0, 5000.0)) && Covers(Ground, FVector2D(0.0, 22000.0)));
	TestFalse(TEXT("as far as its outskirts"), Covers(Ground, FVector2D(-32000.0, 5000.0)));
	TestTrue(TEXT("its lake carried on too"), Covers(SurfaceOf(*Own, EDreamCitySurfaceKind::Water), FVector2D(0.0, -18000.0)));
	TestFalse(TEXT("and no ground over it"), Covers(Ground, FVector2D(0.0, -18000.0)));
	// A barrier a metre high across the street at each end, where it meets the boundary.
	const FDreamCitySurfaceMesh* Viaduct = SurfaceOf(*Own, EDreamCitySurfaceKind::Viaduct);
	int32 West = 0;
	int32 East = 0;
	for (int32 Index = 0; Viaduct && Index < Viaduct->Positions.Num(); ++Index)
	{
		const FVector3f& Corner = Viaduct->Positions[Index];
		if (FMath::IsNearlyEqual(Corner.Z, 100.0f, 2.0f) && FMath::Abs(Corner.Y) <= 701.0f)
		{
			West += Corner.X < -19000.0f ? 1 : 0;
			East += Corner.X > 19000.0f ? 1 : 0;
		}
	}
	TestTrue(TEXT("a barrier across the street at its west end"), West > 0);
	TestTrue(TEXT("and at its east"), East > 0);
	// Its lake's edge a quay down into the water: nowhere a hole, nor a step nothing stands across, out to its outskirts.
	const FDreamCitySeams Seams = DreamCity::FindSeams(Own->Surfaces, { FVector2D(-29000.0, -24000.0), FVector2D(29000.0, -24000.0), FVector2D(29000.0, 24000.0), FVector2D(-29000.0, 24000.0) });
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

	// Set into a level of its own, it stops at its boundary.
	const TStrongObjectPtr<UDreamCityData> Set(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	Bake(*this, EdgeCity(TEXT("")), *Set);
	TestFalse(TEXT("set into a level, no ground past its edge"), Covers(SurfaceOf(*Set, EDreamCitySurfaceKind::Ground), FVector2D(-25000.0, 5000.0)));
	TestTrue(TEXT("and nothing across its streets"), SurfaceOf(*Set, EDreamCitySurfaceKind::Viaduct) == nullptr);
	return true;
}

#endif
