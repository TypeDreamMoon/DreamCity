// Copyright DreamMoon. All Rights Reserved.

// Open public ground in a city: the lots round a landmark's setback ground face it, and the lots across a street from a
// block reserved as a park, a plaza or a square are told so. A reservation under any other name is built, and no ground.

#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "Fixtures/DreamCityCityFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityOpenGroundTests
{
	using namespace DreamCityTests;

	/** Distance from a point to an axis-aligned box, 0 inside. */
	double FromBox(const FBox2D& Box, const FVector2D& Point)
	{
		const double DX = FMath::Max3(Box.Min.X - Point.X, 0.0, Point.X - Box.Max.X);
		const double DY = FMath::Max3(Box.Min.Y - Point.Y, 0.0, Point.Y - Box.Max.Y);
		return FMath::Sqrt(DX * DX + DY * DY);
	}

	bool InRing(const TArray<FVector2D>& Ring, const FVector2D& Point)
	{
		bool bInside = false;
		for (int32 Index = 0, Previous = Ring.Num() - 1; Index < Ring.Num(); Previous = Index++)
		{
			const FVector2D& A = Ring[Index];
			const FVector2D& B = Ring[Previous];
			if ((A.Y > Point.Y) != (B.Y > Point.Y) && Point.X < (B.X - A.X) * (Point.Y - A.Y) / (B.Y - A.Y) + A.X)
			{
				bInside = !bInside;
			}
		}
		return bInside;
	}

	const FDreamCitySurfaceMesh* SurfaceOf(const TArray<FDreamCitySurfaceMesh>& Surfaces, const EDreamCitySurfaceKind Kind)
	{
		return Surfaces.FindByPredicate([Kind](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == Kind; });
	}

	/** The area a surface's triangles cover, seen from above, cm2, and how many face down. */
	double AreaOf(const FDreamCitySurfaceMesh& Surface, int32& OutDown)
	{
		double Sum = 0;
		OutDown = 0;
		for (int32 Index = 0; Index + 2 < Surface.Indices.Num(); Index += 3)
		{
			const FVector3f A = Surface.Positions[Surface.Indices[Index]];
			const FVector3f B = Surface.Positions[Surface.Indices[Index + 1]];
			const FVector3f C = Surface.Positions[Surface.Indices[Index + 2]];
			const double Cross = (B.X - A.X) * (C.Y - A.Y) - (B.Y - A.Y) * (C.X - A.X);
			Sum += FMath::Abs(Cross) * 0.5;
			OutDown += Cross < 0 ? 1 : 0;
		}
		return Sum;
	}

	double RingArea(const TArray<FVector2D>& Ring)
	{
		double Sum = 0;
		for (int32 Index = 0; Index < Ring.Num(); ++Index)
		{
			const FVector2D& A = Ring[Index];
			const FVector2D& B = Ring[(Index + 1) % Ring.Num()];
			Sum += A.X * B.Y - B.X * A.Y;
		}
		return FMath::Abs(Sum) * 0.5;
	}

	double AreaOf(const TArray<FDreamCityOpenArea>& Grounds)
	{
		double Sum = 0;
		for (const FDreamCityOpenArea& Ground : Grounds)
		{
			Sum += RingArea(Ground.Area.Outer.Points);
			for (const FDreamCityRing& Hole : Ground.Area.Holes)
			{
				Sum -= RingArea(Hole.Points);
			}
		}
		return Sum;
	}

	/** The first lot straight out from the middle of a lot's edge, across the street: a lot of the city, or none. */
	const FDreamCityLot* LotAcross(const FDreamCityLayout& City, const FDreamCityLot& Lot, const int32 Edge)
	{
		const FVector2D& A = Lot.Polygon[Edge];
		const FVector2D& B = Lot.Polygon[(Edge + 1) % Lot.Polygon.Num()];
		const FVector2D Along = (B - A).GetSafeNormal();
		const FVector2D Out(Along.Y, -Along.X);
		for (double Distance = 100.0; Distance <= 4000.0; Distance += 50.0)
		{
			const FVector2D Probe = (A + B) * 0.5 + Out * Distance;
			for (const FDreamCityLot& Other : City.Lots)
			{
				if (Other.Id != Lot.Id && InRing(Other.Polygon, Probe))
				{
					return &Other;
				}
			}
		}
		return nullptr;
	}
}

using namespace DreamCityOpenGroundTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLandmarkGroundLotsTest, "DreamCity.City.OpenGround.LotsFaceTheGroundRoundALandmark",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLandmarkGroundLotsTest::RunTest(const FString& Parameters)
{
	// A tower 40 m by 30 m in the new town's north-east block, with 6 m of open ground round it.
	const FBox2D Footprint(FVector2D(28000, 21000), FVector2D(32000, 24000));
	constexpr double Setback = 600.0;
	FDreamCityDefinition Definition = TwinTowns();
	FDreamCityLandmark& Tower = Definition.Landmarks.AddDefaulted_GetRef();
	Tower.Name = TEXT("Tower");
	Tower.Footprint = { Footprint.Min, FVector2D(Footprint.Max.X, Footprint.Min.Y), Footprint.Max, FVector2D(Footprint.Min.X, Footprint.Max.Y) };
	Tower.Setback = Setback;
	Tower.Grammars = { { TEXT("NY_Tower"), 1.0 } };

	const FDreamCityLayout With = DreamCity::BuildCity(Definition);
	const FDreamCityId Id = DreamCity::LandmarkId(DreamCity::CityId(TEXT("Twin")), TEXT("Tower"));
	TestFalse(TEXT("no errors"), With.HasErrors());

	// The new town's grid reaches the tower's ground, and lays a street along it: the lots round it face its ground across
	// that street, as lots across a street from a plaza do -- fronts of the street, tagged open and plaza.
	int32 Along = 0;
	int32 Tagged = 0;
	for (const FDreamCityLot& Lot : With.Lots)
	{
		if (Lot.Id == Id)
		{
			continue;
		}
		for (int32 Edge = 0; Edge < Lot.Edges.Num(); ++Edge)
		{
			const FVector2D& A = Lot.Polygon[Edge];
			const FVector2D& B = Lot.Polygon[(Edge + 1) % Lot.Polygon.Num()];
			const FDreamCityLotEdge& Out = Lot.Edges[Edge];
			const double Reach = FMath::Max(FromBox(Footprint, A), FromBox(Footprint, B));
			// Not the plazas and parks reserved elsewhere in the city, whose streets are tagged too.
			if (!Out.Tags.Contains(DreamCity::LotEdgeTags::Open) || Reach > 4000.0)
			{
				continue;
			}
			++Tagged;
			TestTrue(FString::Printf(TEXT("%s: an edge facing the tower's ground is a front, tagged plaza"), *Lot.Id.ToString()),
				Out.Category == EDreamCityEdgeCategory::Front && Out.Tags.Contains(DreamCity::LotEdgeTags::Plaza));
			TestTrue(FString::Printf(TEXT("%s: off its ground (%.0f cm out)"), *Lot.Id.ToString(), Reach), FMath::Min(FromBox(Footprint, A), FromBox(Footprint, B)) > Setback - 3.0);
			Along += Out.Neighbor.IsValid() ? 1 : 0;
		}
	}
	TestTrue(FString::Printf(TEXT("lots face the tower's ground (%d edges, %d across a street)"), Tagged, Along), Tagged >= 4 && Along >= 4);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityReservedGroundAcrossTest, "DreamCity.City.OpenGround.LotsAcrossAStreetFromAParkAPlazaOrASquareAreTaggedForIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityReservedGroundAcrossTest::RunTest(const FString& Parameters)
{
	struct FCase
	{
		const TCHAR* Reservation;
		FName Tag;
	};
	for (const FCase& Case : { FCase{ TEXT("Park"), DreamCity::LotEdgeTags::Park }, FCase{ TEXT("Plaza"), DreamCity::LotEdgeTags::Plaza }, FCase{ TEXT("Square"), DreamCity::LotEdgeTags::Plaza } })
	{
		FDreamCityDefinition Definition = TwinTowns();
		Definition.Districts[NewDistrict].Reserve[0].Name = Case.Reservation;
		const FDreamCityLayout City = DreamCity::BuildCity(Definition);
		TestFalse(TEXT("no errors"), City.HasErrors());

		const auto IsGround = [&Case](const FDreamCityLot& Lot) { return Lot.Values.FindRef(DreamCity::LotValues::Reserved) == 1.0 && Lot.Grammar == Case.Reservation; };
		TSet<FDreamCityId> Streets;
		int32 Reserved = 0;
		for (const FDreamCityLot& Lot : City.Lots)
		{
			if (IsGround(Lot))
			{
				++Reserved;
				for (const FDreamCityLotEdge& Edge : Lot.Edges)
				{
					if (Edge.Category == EDreamCityEdgeCategory::Front)
					{
						Streets.Add(Edge.Neighbor);
					}
				}
			}
		}
		TestTrue(FString::Printf(TEXT("%s: blocks reserved (%d)"), Case.Reservation, Reserved), Reserved >= 1);

		int32 Tagged = 0;
		int32 Missed = 0;
		int32 Askew = 0;
		for (const FDreamCityLot& Lot : City.Lots)
		{
			for (int32 Edge = 0; Edge < Lot.Edges.Num(); ++Edge)
			{
				const FDreamCityLotEdge& Out = Lot.Edges[Edge];
				if (Out.Tags.Contains(DreamCity::LotEdgeTags::Open))
				{
					++Tagged;
					const FDreamCityLot* Across = LotAcross(City, Lot, Edge);
					TestTrue(FString::Printf(TEXT("%s: %s: an open edge is a front of a street ..."), Case.Reservation, *Lot.Id.ToString()), Out.Category == EDreamCityEdgeCategory::Front && Out.Neighbor.IsValid());
					// A lot at the corner of a crossing faces the ground diagonally: what lies straight out from its edge may be a gap.
					Askew += Across && IsGround(*Across) ? 0 : 1;
					TestTrue(TEXT("... told as what kind"), Out.Tags.Contains(Case.Tag));
				}
				else if (Out.Category == EDreamCityEdgeCategory::Front && Streets.Contains(Out.Neighbor) && !IsGround(Lot))
				{
					const FDreamCityLot* Across = LotAcross(City, Lot, Edge);
					Missed += Across && IsGround(*Across) ? 1 : 0;
				}
			}
		}
		AddInfo(FString::Printf(TEXT("%s: %d open edges, %d fronts on those streets with the ground across them not told"), Case.Reservation, Tagged, Missed));
		TestTrue(FString::Printf(TEXT("%s: lots face the ground across a street (%d edges)"), Case.Reservation, Tagged), Tagged >= 4);
		TestTrue(FString::Printf(TEXT("%s: with the ground across them, but for those at a corner (%d)"), Case.Reservation, Askew), Askew * 4 <= Tagged);
		TestTrue(TEXT("and few that do are missed, but at a corner"), Missed * 5 <= Tagged);
	}

	// A reservation of another name is built by its grammar and is no open ground.
	FDreamCityDefinition Definition = TwinTowns();
	Definition.Districts[NewDistrict].Reserve[0].Name = TEXT("Temple");
	int32 Open = 0;
	for (const FDreamCityLot& Lot : DreamCity::BuildCity(Definition).Lots)
	{
		Open += Lot.Edges.ContainsByPredicate([](const FDreamCityLotEdge& Edge) { return Edge.Tags.Contains(DreamCity::LotEdgeTags::Open); }) ? 1 : 0;
	}
	TestEqual(TEXT("a temple is no open ground"), Open, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityOpenGroundSurfacesTest, "DreamCity.City.OpenGround.OpenGroundIsPavedOrGreenOverItsBlocksLand",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityOpenGroundSurfacesTest::RunTest(const FString& Parameters)
{
	// The tower's 6 m of ground, paved: its footprint grown by the setback, 52 m by 42 m, wholly in its block.
	const FBox2D Footprint(FVector2D(28000, 21000), FVector2D(32000, 24000));
	// Its streets flush: open ground lies over the whole of its block, the roads drawn over it.
	FDreamCityDefinition Definition = TwinTowns();
	Definition.Kerb = 0.0;
	FDreamCityLandmark& Tower = Definition.Landmarks.AddDefaulted_GetRef();
	Tower.Name = TEXT("Tower");
	Tower.Footprint = { Footprint.Min, FVector2D(Footprint.Max.X, Footprint.Min.Y), Footprint.Max, FVector2D(Footprint.Min.X, Footprint.Max.Y) };
	Tower.Setback = 600.0;

	const FDreamCityLayout City = DreamCity::BuildCity(Definition);
	TArray<FDreamCitySurfaceMesh> Surfaces;
	DreamCity::BakeStreets(City, Surfaces);

	// The parks are the blocks reserved as parks, whole; there are no plazas but the tower's.
	const FDreamCitySurfaceMesh* Plaza = SurfaceOf(Surfaces, EDreamCitySurfaceKind::Plaza);
	const FDreamCitySurfaceMesh* Park = SurfaceOf(Surfaces, EDreamCitySurfaceKind::Park);
	if (!TestNotNull(TEXT("the tower's ground is paved"), Plaza) || !TestNotNull(TEXT("the parks are green"), Park))
	{
		return false;
	}
	int32 Down = 0;
	TestEqual(TEXT("the tower's ground, 52 m by 42 m"), AreaOf(*Plaza, Down), 5200.0 * 4200.0, 5200.0 * 4200.0 * 0.01);
	TestEqual(TEXT("facing up"), Down, 0);
	TestEqual(TEXT("a texture coordinate for every vertex"), Plaza->UVs.Num(), Plaza->Positions.Num());
	int32 ParkBlocks = 0;
	for (const FDreamCityLot& Lot : City.Lots)
	{
		ParkBlocks += Lot.Values.FindRef(DreamCity::LotValues::Reserved) == 1.0 && Lot.Grammar == TEXT("Park") ? 1 : 0;
	}
	TestEqual(TEXT("a park over every block reserved as one"), City.Parks.Num(), ParkBlocks);
	TestEqual(TEXT("and over all of it"), AreaOf(*Park, Down), AreaOf(City.Parks), AreaOf(City.Parks) * 0.001);
	TestEqual(TEXT("facing up"), Down, 0);

	// A centimetre over the land of the block, which is drawn whole under it.
	const FDreamCitySurfaceMesh* Ground = SurfaceOf(Surfaces, EDreamCitySurfaceKind::Ground);
	if (TestNotNull(TEXT("the ground is drawn"), Ground) && !Plaza->Positions.IsEmpty())
	{
		const FVector3f Over = Plaza->Positions[0];
		bool bFound = false;
		for (int32 Index = 0; !bFound && Index + 2 < Ground->Indices.Num(); Index += 3)
		{
			const FVector3f A = Ground->Positions[Ground->Indices[Index]];
			const FVector3f B = Ground->Positions[Ground->Indices[Index + 1]];
			const FVector3f C = Ground->Positions[Ground->Indices[Index + 2]];
			const double D0 = (B.X - A.X) * (Over.Y - A.Y) - (B.Y - A.Y) * (Over.X - A.X);
			const double D1 = (C.X - B.X) * (Over.Y - B.Y) - (C.Y - B.Y) * (Over.X - B.X);
			const double D2 = (A.X - C.X) * (Over.Y - C.Y) - (A.Y - C.Y) * (Over.X - C.X);
			if ((D0 >= -1.0 && D1 >= -1.0 && D2 >= -1.0) || (D0 <= 1.0 && D1 <= 1.0 && D2 <= 1.0))
			{
				bFound = true;
				TestEqual(TEXT("a centimetre over the ground"), Over.Z - A.Z, 1.0f, 0.01f);
			}
		}
		TestTrue(TEXT("with ground under it"), bFound);
	}

	// A plaza or a square is paved, whole blocks of it.
	for (const TCHAR* Name : { TEXT("Plaza"), TEXT("Square") })
	{
		FDreamCityDefinition Reserved = TwinTowns();
		Reserved.Kerb = 0.0;
		Reserved.Districts[NewDistrict].Reserve[0].Name = Name;
		const FDreamCityLayout Paved = DreamCity::BuildCity(Reserved);
		TArray<FDreamCitySurfaceMesh> Bare;
		DreamCity::BakeStreets(Paved, Bare);
		TestTrue(FString::Printf(TEXT("%s: blocks are paved"), Name), !Paved.Plazas.IsEmpty() && Paved.Parks.IsEmpty());
		const FDreamCitySurfaceMesh* Paving = SurfaceOf(Bare, EDreamCitySurfaceKind::Plaza);
		TestTrue(FString::Printf(TEXT("%s: and drawn so"), Name), Paving && !SurfaceOf(Bare, EDreamCitySurfaceKind::Park));
		if (Paving)
		{
			TestEqual(TEXT("all of it"), AreaOf(*Paving, Down), AreaOf(Paved.Plazas), AreaOf(Paved.Plazas) * 0.001);
		}
	}

	// A kerb above its roads, it is cut round them, as high as the land round it: none of it under a road.
	{
		FDreamCityDefinition Reserved = TwinTowns();
		Reserved.Districts[NewDistrict].Reserve[0].Name = TEXT("Plaza");
		const FDreamCityLayout Paved = DreamCity::BuildCity(Reserved);
		TArray<FDreamCitySurfaceMesh> Bare;
		DreamCity::BakeStreets(Paved, Bare);
		const FDreamCitySurfaceMesh* Paving = SurfaceOf(Bare, EDreamCitySurfaceKind::Plaza);
		if (TestNotNull(TEXT("kerbed, the plaza is paved"), Paving))
		{
			const double Whole = AreaOf(Paved.Plazas);
			const double Area = AreaOf(*Paving, Down);
			TestTrue(FString::Printf(TEXT("off the roads round it (%.0f of %.0f m2)"), Area / 1e4, Whole / 1e4), Area < Whole * 0.95 && Area > Whole * 0.4);
			TestFalse(TEXT("a kerb above them"), Paving->Positions.ContainsByPredicate([](const FVector3f& Point) { return !FMath::IsNearlyEqual(Point.Z, 13.0f, 0.5f); }));
		}
	}

	// And a block reserved under another name is neither.
	FDreamCityDefinition Built = TwinTowns();
	Built.Districts[NewDistrict].Reserve[0].Name = TEXT("Temple");
	const FDreamCityLayout Temples = DreamCity::BuildCity(Built);
	TestTrue(TEXT("a temple stands on the ground"), Temples.Plazas.IsEmpty() && Temples.Parks.IsEmpty());
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
