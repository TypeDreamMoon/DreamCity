// Copyright DreamMoon. All Rights Reserved.

// Open public ground in a city: the lots round a landmark's setback ground face it, and the lots across a street from a
// block reserved as a park, a plaza or a square are told so. A reservation under any other name is built, and no ground.

#include "DreamCityCity.h"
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
			// Not the plazas and parks reserved elsewhere in the city, whose streets are tagged too.
			const bool bOpen = Out.Tags.Contains(DreamCity::LotEdgeTags::Open) && Out.Tags.Contains(DreamCity::LotEdgeTags::Plaza) && !Out.Neighbor.IsValid();
			// The setback ground is the footprint grown by the setback, mitred: its straight sides lie a setback from the box.
			const bool bOnSide = FMath::Abs(FromBox(Footprint, A) - Setback) < 3.0 && FMath::Abs(FromBox(Footprint, B) - Setback) < 3.0
				&& FMath::Abs(FromBox(Footprint, (A + B) * 0.5) - Setback) < 3.0;
			if (bOnSide)
			{
				++Along;
				TestTrue(FString::Printf(TEXT("%s: an edge along the tower's ground is a front, tagged open and plaza"), *Lot.Id.ToString()),
					Out.Category == EDreamCityEdgeCategory::Front && bOpen && Out.Tags.Contains(DreamCity::LotEdgeTags::Plaza) && !Out.Neighbor.IsValid());
			}
			if (bOpen)
			{
				++Tagged;
				const double Reach = FMath::Max(FromBox(Footprint, A), FromBox(Footprint, B));
				TestTrue(FString::Printf(TEXT("%s: an open edge lies on the tower's ground (%.0f cm out)"), *Lot.Id.ToString(), Reach), Reach > Setback - 3.0 && Reach < Setback * 1.5);
			}
		}
	}
	TestTrue(FString::Printf(TEXT("lots stand along the tower's ground (%d edges, %d open)"), Along, Tagged), Along >= 4 && Tagged >= Along);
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
					TestTrue(TEXT("... with the ground across it, ..."), Across && IsGround(*Across));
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
		TestTrue(TEXT("and few that do are missed, but at a corner"), Missed * 10 <= Tagged);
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

#endif // WITH_DEV_AUTOMATION_TESTS
