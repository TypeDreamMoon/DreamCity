// Copyright DreamMoon. All Rights Reserved.

// The seams FindSeams looks for: a place nothing is drawn under, and a drop between two places with nothing standing across
// it; a kerb's height is no step, and a face closes one.

#include "DreamCityData.h"
#include "DreamCitySeams.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCitySeamTests
{
	/** A square floor, Size across from Min, at Z. */
	void AddFloor(FDreamCitySurfaceMesh& Out, const FVector2D& Min, const FVector2D& Size, const double Z)
	{
		Out.AddPolygon({ FVector(Min, Z), FVector(Min.X + Size.X, Min.Y, Z), FVector(Min + Size, Z), FVector(Min.X, Min.Y + Size.Y, Z) }, FVector::UpVector);
	}

	const TArray<FVector2D> Within = { FVector2D(0.0, 0.0), FVector2D(2000.0, 0.0), FVector2D(2000.0, 1000.0), FVector2D(0.0, 1000.0) };
}

using namespace DreamCitySeamTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySeamFinderTest, "DreamCity.Streets.Seams.HolesAndStepsWithNothingAcrossThemAreFound",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySeamFinderTest::RunTest(const FString& Parameters)
{
	// Two floors meeting, a kerb's height apart: no seam.
	{
		FDreamCitySurfaceMesh Floors;
		Floors.Kind = EDreamCitySurfaceKind::Ground;
		AddFloor(Floors, FVector2D(0.0, 0.0), FVector2D(1000.0, 1000.0), 0.0);
		AddFloor(Floors, FVector2D(1000.0, 0.0), FVector2D(1000.0, 1000.0), 15.0);
		const FDreamCitySeams Seams = DreamCity::FindSeams({ Floors }, Within, 50.0);
		TestTrue(TEXT("places looked at"), Seams.Places > 500);
		TestEqual(TEXT("no hole"), Seams.Holes.Num(), 0);
		TestEqual(TEXT("a kerb is no step"), Seams.Steps.Num(), 0);
	}
	// A metre apart, with nothing between: a step all along where they meet; a face standing between closes it.
	{
		FDreamCitySurfaceMesh Floors;
		Floors.Kind = EDreamCitySurfaceKind::Ground;
		AddFloor(Floors, FVector2D(0.0, 0.0), FVector2D(1000.0, 1000.0), 0.0);
		AddFloor(Floors, FVector2D(1000.0, 0.0), FVector2D(1000.0, 1000.0), 100.0);
		const FDreamCitySeams Open = DreamCity::FindSeams({ Floors }, Within, 50.0);
		TestTrue(TEXT("a step where they meet"), Open.Steps.Num() >= 15);
		TestTrue(TEXT("the higher place given"), !Open.Steps.IsEmpty() && FMath::IsNearlyEqual(Open.Steps[0].Z, 100.0) && Open.Steps[0].X >= 1000.0);
		FDreamCitySurfaceMesh Wall;
		Wall.Kind = EDreamCitySurfaceKind::Retaining;
		Wall.AddPolygon({ FVector(1000.0, 0.0, 0.0), FVector(1000.0, 1000.0, 0.0), FVector(1000.0, 1000.0, 100.0), FVector(1000.0, 0.0, 100.0) }, FVector(-1.0, 0.0, 0.0));
		const FDreamCitySeams Closed = DreamCity::FindSeams({ Floors, Wall }, Within, 50.0);
		TestEqual(TEXT("closed by a wall between them"), Closed.Steps.Num(), 0);
		// Faces one over the other close it together -- a parapet on a wall, a wall drawn in bands -- where neither alone
		// stands over all of it; with a gap between them they don't.
		const auto Band = [](const double Low, const double High)
		{
			FDreamCitySurfaceMesh Out;
			Out.Kind = EDreamCitySurfaceKind::Retaining;
			Out.AddPolygon({ FVector(1000.0, 0.0, Low), FVector(1000.0, 1000.0, Low), FVector(1000.0, 1000.0, High), FVector(1000.0, 0.0, High) }, FVector(-1.0, 0.0, 0.0));
			return Out;
		};
		const FDreamCitySeams Banded = DreamCity::FindSeams({ Floors, Band(0.0, 60.0), Band(60.0, 100.0) }, Within, 50.0);
		TestEqual(TEXT("closed by two bands one over the other"), Banded.Steps.Num(), 0);
		const FDreamCitySeams Parted = DreamCity::FindSeams({ Floors, Band(0.0, 40.0), Band(60.0, 100.0) }, Within, 50.0);
		TestTrue(TEXT("but not with a gap between them"), Parted.Steps.Num() >= 15);
	}
	// A gap between them: holes; what a grammar builds over it is no floor.
	{
		FDreamCitySurfaceMesh Floors;
		Floors.Kind = EDreamCitySurfaceKind::Ground;
		AddFloor(Floors, FVector2D(0.0, 0.0), FVector2D(900.0, 1000.0), 0.0);
		AddFloor(Floors, FVector2D(1000.0, 0.0), FVector2D(1000.0, 1000.0), 0.0);
		FDreamCitySurfaceMesh Roof;
		Roof.Kind = EDreamCitySurfaceKind::Building;
		AddFloor(Roof, FVector2D(850.0, 0.0), FVector2D(200.0, 1000.0), 500.0);
		const FDreamCitySeams Seams = DreamCity::FindSeams({ Floors, Roof }, Within, 50.0);
		TestTrue(TEXT("holes in the gap"), Seams.Holes.Num() >= 15);
		TestTrue(TEXT("and only there"), !Seams.Holes.ContainsByPredicate([](const FVector2D& Hole) { return Hole.X < 899.0 || Hole.X > 1001.0; }));
	}
	return true;
}

#endif
