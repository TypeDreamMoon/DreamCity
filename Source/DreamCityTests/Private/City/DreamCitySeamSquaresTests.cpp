// Copyright DreamMoon. All Rights Reserved.

// Seams gathered as the editor lists them: by the 20 m squares they lie in, the square with the most first, each with its
// holes and steps, its deepest drop, where to look and what its first step parts; looked for within the city's boundary.

#include "DreamCitySeams.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySeamSquaresTest, "DreamCity.City.Seams.GatheredByTheSquaresTheyLieIn",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySeamSquaresTest::RunTest(const FString& Parameters)
{
	// Ground over the west half of a 20 m by 40 m boundary, the east half nothing: holes there, in two squares.
	FDreamCityNetwork Network;
	FDreamCityParentEdge& Boundary = Network.ParentEdges.AddDefaulted_GetRef();
	Boundary.Kind = EDreamCityRoadKind::Boundary;
	Boundary.Points = { FVector(0, 0, 0), FVector(2000, 0, 0), FVector(2000, 4000, 0), FVector(0, 4000, 0) };
	const TArray<FVector2D> Ring = DreamCity::SeamsRingOf(Network);
	TestEqual(TEXT("the ring is the boundary"), Ring.Num(), 4);
	FDreamCitySurfaceMesh Ground;
	Ground.Kind = EDreamCitySurfaceKind::Ground;
	Ground.Positions = { FVector3f(0, 0, 0), FVector3f(1000, 0, 0), FVector3f(1000, 4000, 0), FVector3f(0, 4000, 0) };
	Ground.UVs.SetNumZeroed(4);
	Ground.Indices = { 0, 1, 2, 0, 2, 3 };
	const FDreamCitySeams Seams = DreamCity::FindSeams({ Ground }, Ring, 100.0, 40.0);
	TestTrue(FString::Printf(TEXT("holes on the east half (%d)"), Seams.Holes.Num()), Seams.Holes.Num() > 0);
	const TArray<FDreamCitySeamSquare> Squares = DreamCity::GatherSeams(Seams);
	TestEqual(TEXT("in the two squares of the east half"), Squares.Num(), 2);
	int32 Holes = 0;
	for (const FDreamCitySeamSquare& Square : Squares)
	{
		Holes += Square.Holes;
		TestTrue(TEXT("each looked at where its first hole is"), Square.At.X >= 1000.0 && Square.At.X <= 2000.0 && !Square.bStep);
	}
	TestEqual(TEXT("every hole in a square"), Holes, Seams.Holes.Num());

	// Steps: the square with the most first, its deepest drop, what its first step parts.
	FDreamCitySeams Made;
	Made.Steps = { FVector(100, 100, 500), FVector(150, 120, 500), FVector(2500, 100, 300) };
	Made.Drops = { 60.0, 90.0, 50.0 };
	Made.Higher = { EDreamCitySurfaceKind::Viaduct, EDreamCitySurfaceKind::Viaduct, EDreamCitySurfaceKind::Sidewalk };
	Made.Lower = { EDreamCitySurfaceKind::Ground, EDreamCitySurfaceKind::Ground, EDreamCitySurfaceKind::Carriageway };
	Made.Holes = { FVector2D(2600, 150) };
	const TArray<FDreamCitySeamSquare> Stepped = DreamCity::GatherSeams(Made);
	if (TestEqual(TEXT("two squares"), Stepped.Num(), 2))
	{
		TestEqual(TEXT("the first square has two seams"), Stepped[0].Holes + Stepped[0].Steps, 2);
		TestTrue(TEXT("both steps"), Stepped[0].Steps == 2 && Stepped[0].bStep);
		TestEqual(TEXT("its deepest drop"), Stepped[0].Drop, 90.0);
		TestTrue(TEXT("what its first step parts"), Stepped[0].Higher == EDreamCitySurfaceKind::Viaduct && Stepped[0].Lower == EDreamCitySurfaceKind::Ground);
		TestTrue(TEXT("looked at where its first step is"), Stepped[0].At.Equals(FVector(100, 100, 500)));
		TestTrue(TEXT("the other a hole and a step, looked at the hole"), Stepped[1].Holes == 1 && Stepped[1].Steps == 1 && Stepped[1].At.Equals(FVector(2600, 150, 0)));
	}
	return true;
}

#endif
