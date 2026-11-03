// Copyright DreamMoon. All Rights Reserved.

// Paint laid on the carriageway (DreamCity::RoadPaint): cut where the carriageway's triangles meet and each piece on the plane
// of the one under it, the paint's lift above; on the road it is painted on, not one passing over it; where a coat lies over
// another, the one under cut away there; and over nothing, where it was made.

#include "DreamCityBakeCache.h"
#include "DreamCityData.h"
#include "DreamCityRoadPaint.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityRoadPaintTests
{
	/** A surface of the kind, of quads A B C D each split along A C, their texture coordinates where they lie. */
	FDreamCitySurfaceMesh Quads(const EDreamCitySurfaceKind Kind, const TArray<TArray<FVector>>& Corners)
	{
		FDreamCitySurfaceMesh Surface;
		Surface.Kind = Kind;
		for (const TArray<FVector>& Quad : Corners)
		{
			Surface.AddTriangles({ Quad[0], Quad[1], Quad[2], Quad[0], Quad[2], Quad[3] },
				{ FVector2D(Quad[0]), FVector2D(Quad[1]), FVector2D(Quad[2]), FVector2D(Quad[0]), FVector2D(Quad[2]), FVector2D(Quad[3]) });
		}
		return Surface;
	}

	/** A box in plan, Min to Max, flat at Z. */
	TArray<FVector> Box(const FVector2D& Min, const FVector2D& Max, const double Z)
	{
		return { FVector(Min.X, Min.Y, Z), FVector(Max.X, Min.Y, Z), FVector(Max.X, Max.Y, Z), FVector(Min.X, Max.Y, Z) };
	}

	/** The height of the highest triangle of Surface over a point, within Near of Z; false where none is. */
	bool HeightUnder(const FDreamCitySurfaceMesh& Surface, const FVector2D& Point, const double Z, const double Near, double& OutZ)
	{
		bool bFound = false;
		for (int32 Index = 0; Index + 2 < Surface.Indices.Num(); Index += 3)
		{
			const FVector A(Surface.Positions[Surface.Indices[Index]]);
			const FVector B(Surface.Positions[Surface.Indices[Index + 1]]);
			const FVector C(Surface.Positions[Surface.Indices[Index + 2]]);
			const double Area = (B.X - A.X) * (C.Y - A.Y) - (B.Y - A.Y) * (C.X - A.X);
			if (FMath::Abs(Area) < 1e-6)
			{
				continue;
			}
			const double U = ((B.X - Point.X) * (C.Y - Point.Y) - (B.Y - Point.Y) * (C.X - Point.X)) / Area;
			const double V = ((C.X - Point.X) * (A.Y - Point.Y) - (C.Y - Point.Y) * (A.X - Point.X)) / Area;
			const double W = 1.0 - U - V;
			const double At = U * A.Z + V * B.Z + W * C.Z;
			if (U >= -1e-4 && V >= -1e-4 && W >= -1e-4 && FMath::Abs(At - Z) <= Near && (!bFound || At > OutZ))
			{
				OutZ = At;
				bFound = true;
			}
		}
		return bFound;
	}

	/** The area of a surface's triangles in plan, cm2, and how much of it lies within a box. */
	double AreaOf(const FDreamCitySurfaceMesh& Surface, const FBox2D* Within = nullptr)
	{
		double Area = 0.0;
		for (int32 Index = 0; Index + 2 < Surface.Indices.Num(); Index += 3)
		{
			const FVector2D A(Surface.Positions[Surface.Indices[Index]].X, Surface.Positions[Surface.Indices[Index]].Y);
			const FVector2D B(Surface.Positions[Surface.Indices[Index + 1]].X, Surface.Positions[Surface.Indices[Index + 1]].Y);
			const FVector2D C(Surface.Positions[Surface.Indices[Index + 2]].X, Surface.Positions[Surface.Indices[Index + 2]].Y);
			if (Within && !Within->IsInside((A + B + C) / 3.0))
			{
				continue;
			}
			Area += FVector2D::CrossProduct(B - A, C - A) * 0.5;
		}
		return Area;
	}

	const FDreamCitySurfaceMesh* Find(const TArray<FDreamCitySurfaceMesh>& Surfaces, const EDreamCitySurfaceKind Kind)
	{
		return Surfaces.FindByPredicate([Kind](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == Kind; });
	}
}

using namespace DreamCityRoadPaintTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoadPaintDrapeTest, "DreamCity.Streets.Paint.PaintIsLaidOnTheTrianglesUnderIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoadPaintDrapeTest::RunTest(const FString& Parameters)
{
	// A carriageway 10 m square folded along its diagonal -- one corner a metre up -- and a line across it, made flat at the
	// height of the fold's middle: over one half it would float, into the other it would sink.
	TArray<FDreamCitySurfaceMesh> Surfaces;
	Surfaces.Add(Quads(EDreamCitySurfaceKind::Carriageway, { { FVector(0, 0, 0), FVector(1000, 0, 0), FVector(1000, 1000, 100), FVector(0, 1000, 0) } }));
	Surfaces.Add(Quads(EDreamCitySurfaceKind::Marking, { Box(FVector2D(100, 492.5), FVector2D(900, 507.5), 25.0) }));
	const DreamCity::RoadPaint::FLaid Laid = DreamCity::RoadPaint::Lay(Surfaces);
	const FDreamCitySurfaceMesh* Carriageway = Find(Surfaces, EDreamCitySurfaceKind::Carriageway);
	const FDreamCitySurfaceMesh* Marking = Find(Surfaces, EDreamCitySurfaceKind::Marking);
	if (!TestNotNull(TEXT("the carriageway"), Carriageway) || !TestNotNull(TEXT("the line"), Marking))
	{
		return false;
	}
	TestTrue(FString::Printf(TEXT("cut where the carriageway folds (%d triangles from %d)"), Laid.After, Laid.Before), Laid.After > Laid.Before && Laid.Draped > 0);
	TestTrue(TEXT("none of it lost"), FMath::IsNearlyEqual(AreaOf(*Marking), 800.0 * 15.0, 1.0));
	int32 Off = 0;
	for (int32 Index = 0; Index + 2 < Marking->Indices.Num(); Index += 3)
	{
		const FVector A(Marking->Positions[Marking->Indices[Index]]);
		const FVector B(Marking->Positions[Marking->Indices[Index + 1]]);
		const FVector C(Marking->Positions[Marking->Indices[Index + 2]]);
		TestTrue(TEXT("each triangle faces up"), FVector::CrossProduct(B - A, C - A).Z > 0.0);
		// Each corner and the middle, as the triangle lies: the paint's lift over the carriageway, every one.
		for (const FVector& Point : { A, B, C, (A + B + C) / 3.0 })
		{
			double Z = 0.0;
			Off += HeightUnder(*Carriageway, FVector2D(Point), Point.Z, 100.0, Z) && FMath::IsNearlyEqual(Point.Z - Z, DreamCity::RoadPaint::Lift, 0.05) ? 0 : 1;
		}
	}
	TestEqual(TEXT("the paint's lift over the carriageway everywhere"), Off, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoadPaintCoatsTest, "DreamCity.Streets.Paint.ACoatIsCutAwayUnderTheCoatOverIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoadPaintCoatsTest::RunTest(const FString& Parameters)
{
	// A bus lane 3 m wide, a white line along its edge half over it, and a yellow box over both.
	TArray<FDreamCitySurfaceMesh> Surfaces;
	Surfaces.Add(Quads(EDreamCitySurfaceKind::Carriageway, { Box(FVector2D(0, 0), FVector2D(1000, 1000), 0.0) }));
	Surfaces.Add(Quads(EDreamCitySurfaceKind::BusLane, { Box(FVector2D(0, 0), FVector2D(1000, 300), 0.0) }));
	Surfaces.Add(Quads(EDreamCitySurfaceKind::Marking, { Box(FVector2D(0, 280), FVector2D(1000, 320), 0.0) }));
	Surfaces.Add(Quads(EDreamCitySurfaceKind::MarkingYellow, { Box(FVector2D(400, 100), FVector2D(600, 400), 0.0) }));
	const DreamCity::RoadPaint::FLaid Laid = DreamCity::RoadPaint::Lay(Surfaces);
	const FDreamCitySurfaceMesh* Bus = Find(Surfaces, EDreamCitySurfaceKind::BusLane);
	const FDreamCitySurfaceMesh* White = Find(Surfaces, EDreamCitySurfaceKind::Marking);
	const FDreamCitySurfaceMesh* Yellow = Find(Surfaces, EDreamCitySurfaceKind::MarkingYellow);
	if (!TestNotNull(TEXT("the bus lane"), Bus) || !TestNotNull(TEXT("the line"), White) || !TestNotNull(TEXT("the box"), Yellow))
	{
		return false;
	}
	TestTrue(TEXT("coats cut"), Laid.Covered > 0);
	// The bus lane, but under the line and the box; the line, but under the box; the box whole.
	const double BusArea = 1000.0 * 280.0 - 200.0 * 180.0;
	const double WhiteArea = 1000.0 * 40.0 - 200.0 * 40.0;
	TestTrue(FString::Printf(TEXT("the bus lane but under the line and the box (%.0f cm2)"), AreaOf(*Bus)), FMath::IsNearlyEqual(AreaOf(*Bus), BusArea, 10.0));
	TestTrue(FString::Printf(TEXT("the line but under the box (%.0f cm2)"), AreaOf(*White)), FMath::IsNearlyEqual(AreaOf(*White), WhiteArea, 10.0));
	TestTrue(FString::Printf(TEXT("the box whole (%.0f cm2)"), AreaOf(*Yellow)), FMath::IsNearlyEqual(AreaOf(*Yellow), 200.0 * 300.0, 1.0));
	const FBox2D UnderLine(FVector2D(0, 281), FVector2D(1000, 319));
	TestTrue(TEXT("nothing of the bus lane under the line"), AreaOf(*Bus, &UnderLine) < 1.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoadPaintLevelTest, "DreamCity.Streets.Paint.PaintLiesOnTheRoadItIsPaintedOnNotOnePassingOverIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoadPaintLevelTest::RunTest(const FString& Parameters)
{
	// A street, a raised road 6 m over it, a line on each; and a line from the street out over the land beyond its end.
	TArray<FDreamCitySurfaceMesh> Surfaces;
	Surfaces.Add(Quads(EDreamCitySurfaceKind::Carriageway, { Box(FVector2D(0, 0), FVector2D(1000, 1000), 0.0), Box(FVector2D(0, 0), FVector2D(1000, 1000), 600.0) }));
	Surfaces.Add(Quads(EDreamCitySurfaceKind::Marking, { Box(FVector2D(100, 200), FVector2D(900, 215), 3.0), Box(FVector2D(100, 400), FVector2D(900, 415), 598.0),
		Box(FVector2D(800, 600), FVector2D(1200, 615), 10.0) }));
	DreamCity::RoadPaint::Lay(Surfaces);
	const FDreamCitySurfaceMesh* Marking = Find(Surfaces, EDreamCitySurfaceKind::Marking);
	if (!TestNotNull(TEXT("the lines"), Marking))
	{
		return false;
	}
	int32 Street = 0;
	int32 Raised = 0;
	int32 Beyond = 0;
	int32 Wrong = 0;
	for (const FVector3f& Position : Marking->Positions)
	{
		const FVector Point(Position);
		if (FMath::Abs(Point.X - 1000.0) < 0.5)
		{
			// Where the street ends the line is cut: there both.
			continue;
		}
		if (Point.X > 1000.0)
		{
			// Over nothing: where it was made, the lift above.
			++Beyond;
			Wrong += FMath::IsNearlyEqual(Point.Z, 10.0 + DreamCity::RoadPaint::Lift, 0.05) ? 0 : 1;
		}
		else if (Point.Y < 300.0 || Point.Y > 500.0)
		{
			++Street;
			Wrong += FMath::IsNearlyEqual(Point.Z, DreamCity::RoadPaint::Lift, 0.05) ? 0 : 1;
		}
		else
		{
			++Raised;
			Wrong += FMath::IsNearlyEqual(Point.Z, 600.0 + DreamCity::RoadPaint::Lift, 0.05) ? 0 : 1;
		}
	}
	TestTrue(TEXT("lines on the street, on the raised road and beyond"), Street > 0 && Raised > 0 && Beyond > 0);
	TestEqual(TEXT("each on its own road, the lift above it, and over nothing where it was made"), Wrong, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoadPaintSquaresTest, "DreamCity.Streets.Paint.PaintIsLaidSquareBySquareAndASquareAsItWasIsKept",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoadPaintSquaresTest::RunTest(const FString& Parameters)
{
	// A carriageway 300 m long, a white line along it and a yellow box over the line at each end: five squares of paint.
	const auto Make = [](const double Shift)
	{
		TArray<FDreamCitySurfaceMesh> Surfaces;
		Surfaces.Add(Quads(EDreamCitySurfaceKind::Carriageway, { Box(FVector2D(0, 0), FVector2D(30000, 1000), 0.0) }));
		TArray<TArray<FVector>> Dashes;
		for (double X = 100; X < 29900; X += 1000)
		{
			Dashes.Add(Box(FVector2D(X, 492.5), FVector2D(X + 600, 507.5), 0.0));
		}
		Surfaces.Add(Quads(EDreamCitySurfaceKind::Marking, Dashes));
		Surfaces.Add(Quads(EDreamCitySurfaceKind::MarkingYellow, { Box(FVector2D(200, 400), FVector2D(800, 600), 0.0), Box(FVector2D(29000 + Shift, 400), FVector2D(29600 + Shift, 600), 0.0) }));
		return Surfaces;
	};
	TArray<FDreamCitySurfaceMesh> Alone = Make(0.0);
	DreamCity::RoadPaint::Lay(Alone);

	// Laid with a cache, then again: the second time every square is kept, and both come out as laying it without one.
	FDreamCityBakeCache Cache;
	TArray<FDreamCitySurfaceMesh> First = Make(0.0);
	Cache.BeginBake();
	DreamCity::RoadPaint::Lay(First, &Cache);
	Cache.EndBake();
	const int32 Squares = Cache.PaintMade;
	TArray<FDreamCitySurfaceMesh> Again = Make(0.0);
	Cache.BeginBake();
	DreamCity::RoadPaint::Lay(Again, &Cache);
	Cache.EndBake();
	TestTrue(FString::Printf(TEXT("laid in squares (%d), every one kept the second time (%d kept, %d laid)"), Squares, Cache.PaintKept, Cache.PaintMade),
		Squares >= 4 && Cache.PaintKept == Squares && Cache.PaintMade == 0);
	TestEqual(TEXT("kept, the same as laid"), DreamCity::SurfacesFingerprint(Again), DreamCity::SurfacesFingerprint(First));
	TestEqual(TEXT("and as laid with no cache"), DreamCity::SurfacesFingerprint(First), DreamCity::SurfacesFingerprint(Alone));

	// The box at the far end moved: only the squares it lies over, or lay over, are laid again.
	TArray<FDreamCitySurfaceMesh> Moved = Make(-150.0);
	Cache.BeginBake();
	DreamCity::RoadPaint::Lay(Moved, &Cache);
	Cache.EndBake();
	TestTrue(FString::Printf(TEXT("the far end laid again, the rest kept (%d kept, %d laid)"), Cache.PaintKept, Cache.PaintMade), Cache.PaintMade >= 1 && Cache.PaintMade <= 2 && Cache.PaintKept >= Squares - 2);
	TArray<FDreamCitySurfaceMesh> MovedAlone = Make(-150.0);
	DreamCity::RoadPaint::Lay(MovedAlone);
	TestEqual(TEXT("as laid with no cache"), DreamCity::SurfacesFingerprint(Moved), DreamCity::SurfacesFingerprint(MovedAlone));
	return true;
}

#endif
