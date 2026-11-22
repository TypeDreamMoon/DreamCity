// Copyright DreamMoon. All Rights Reserved.

// Lots: what the layout hands to the grammar. Ordinals along the street, corner lots, inner lots, footprints
// wound and started as the contract says, and shared walls with one owner each.

#include "DreamCityLayout.h"
#include "DreamCityRandom.h"
#include "Fixtures/DreamCityBaselineChain.h"
#include "Fixtures/DreamCityLayoutFixture.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLayoutLotTests
{
	using namespace DreamCityTests;

	/** Where a point lies along a polyline: the index of the closest segment plus the fraction along it. */
	double ParamAlong(const TArray<FVector>& Points, const FVector2D& Point)
	{
		double Best = TNumericLimits<double>::Max();
		double Param = 0;
		for (int32 Segment = 0; Segment + 1 < Points.Num(); ++Segment)
		{
			const FVector2D A(Points[Segment]);
			const FVector2D B(Points[Segment + 1]);
			const FVector2D AB = B - A;
			const double T = FMath::Clamp(FVector2D::DotProduct(Point - A, AB) / AB.SizeSquared(), 0.0, 1.0);
			const double Distance = FVector2D::Distance(Point, A + AB * T);
			if (Distance < Best)
			{
				Best = Distance;
				Param = Segment + T;
			}
		}
		return Param;
	}

	FString DescribeLot(const FDreamCityLot& Lot)
	{
		TArray<FString> Parts;
		for (int32 Edge = 0; Edge < Lot.Edges.Num(); ++Edge)
		{
			const FVector2D& A = Lot.Polygon[Edge];
			const FDreamCityLotEdge& Out = Lot.Edges[Edge];
			Parts.Add(FString::Printf(TEXT("(%.2f %.2f) %d %s %s"), A.X, A.Y, static_cast<int32>(Out.Category), *Out.Neighbor.ToString(), *Out.Party.ToString()));
		}
		return Lot.Id.ToString() + TEXT(": ") + FString::Join(Parts, TEXT(" | "));
	}

	TArray<FDreamCityId> FrontStreets(const FDreamCityLot& Lot)
	{
		TArray<FDreamCityId> Streets;
		for (const FDreamCityLotEdge& Edge : Lot.Edges)
		{
			if (Edge.Category == EDreamCityEdgeCategory::Front)
			{
				Streets.AddUnique(Edge.Neighbor);
			}
		}
		Streets.Sort();
		return Streets;
	}
}

namespace DreamCityLayoutLotTests
{
	using namespace DreamCityTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLayoutOrdinalsTest, "DreamCity.Layout.Lots.OrdinalsRunAlongTheStreetInItsDirection",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLayoutOrdinalsTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout Layout = RunLayout(*this, TownInput());
	if (!TestTrue(TEXT("the town has lots"), Layout.Lots.Num() > 40))
	{
		return false;
	}
	for (const FDreamCityBlock& Block : Layout.Blocks)
	{
		for (const FDreamCityId& Street : Block.Parents)
		{
			TArray<const FDreamCityLot*> Run;
			for (const FDreamCityLot& Lot : Layout.Lots)
			{
				if (Lot.Face == Block.Id && Lot.FrontageEdge == Street)
				{
					Run.Add(&Lot);
				}
			}
			Run.Sort([](const FDreamCityLot& A, const FDreamCityLot& B) { return A.Ordinal < B.Ordinal; });
			if (!TestTrue(TEXT("every street of a town block has lots"), Run.Num() > 0))
			{
				continue;
			}
			const FDreamCityParentEdge& Parent = Layout.Network.ParentEdges[Layout.Network.FindParentEdge(Street)];
			double Previous = -1;
			for (int32 Index = 0; Index < Run.Num(); ++Index)
			{
				TestEqual(TEXT("ordinals run 0, 1, 2 ... without a gap"), Run[Index]->Ordinal, Index);
				// The middle of the lot's frontage on its street.
				FVector2D Sum = FVector2D::ZeroVector;
				int32 Count = 0;
				for (int32 Edge = 0; Edge < Run[Index]->Edges.Num(); ++Edge)
				{
					if (Run[Index]->Edges[Edge].Category == EDreamCityEdgeCategory::Front && Run[Index]->Edges[Edge].Neighbor == Street)
					{
						Sum += Run[Index]->Polygon[Edge] + Run[Index]->Polygon[(Edge + 1) % Run[Index]->Polygon.Num()];
						Count += 2;
					}
				}
				if (!TestTrue(TEXT("a lot faces its frontage street"), Count > 0))
				{
					continue;
				}
				const double Along = ParamAlong(Parent.Points, Sum / Count);
				TestTrue(FString::Printf(TEXT("lot %d lies further along %s than lot %d"), Index, *Street.ToString(), Index - 1), Along > Previous);
				Previous = Along;
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLayoutCornerLotsTest, "DreamCity.Layout.Lots.CornerLotsFaceTwoStreetsAndAreNamedByTheSmaller",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLayoutCornerLotsTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout Layout = RunLayout(*this, TownInput());
	for (const FDreamCityBlock& Block : Layout.Blocks)
	{
		int32 Corners = 0;
		for (const FDreamCityLot& Lot : Layout.Lots)
		{
			if (Lot.Face != Block.Id)
			{
				continue;
			}
			const TArray<FDreamCityId> Streets = FrontStreets(Lot);
			const double* Corner = Lot.Values.Find(DreamCity::LotValues::Corner);
			TestTrue(TEXT("every lot says whether it is a corner"), Corner != nullptr);
			if (Streets.Num() < 2)
			{
				TestTrue(TEXT("a lot on one street is no corner"), Corner && *Corner == 0.0);
				continue;
			}
			++Corners;
			TestTrue(TEXT("a corner lot says so"), Corner && *Corner == 1.0);
			TestEqual(TEXT("a corner lot is named after the smaller of its streets"), Lot.FrontageEdge, Streets[0]);
			TestEqual(TEXT("and starts on it"), Lot.Edges[0].Neighbor, Streets[0]);
		}
		TestEqual(TEXT("a town block has a corner lot at each of its four corners"), Corners, 4);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLayoutInnerLotsTest, "DreamCity.Layout.Lots.InnerLotsAreWhatTheDepthCutLeavesAndArePositionAnchored",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLayoutInnerLotsTest::RunTest(const FString& Parameters)
{
	// Town lots reach 30 m deep; a block's land is about 86 m by 84 m, which leaves a core of about 26 m by 24 m.
	const FDreamCityLayout Layout = RunLayout(*this, TownInput());
	for (const FDreamCityBlock& Block : Layout.Blocks)
	{
		TArray<const FDreamCityLot*> Inner;
		for (const FDreamCityLot& Lot : Layout.Lots)
		{
			if (Lot.Face == Block.Id && Lot.bInner)
			{
				Inner.Add(&Lot);
			}
		}
		if (!TestEqual(TEXT("one inner lot per town block"), Inner.Num(), 1))
		{
			continue;
		}
		const FDreamCityLot& Lot = *Inner[0];
		TestTrue(TEXT("position-anchored"), Lot.bPositionAnchored);
		TestFalse(TEXT("no frontage edge"), Lot.FrontageEdge.IsValid());
		TestEqual(TEXT("H(Lot, face, \"inner\", 0)"), Lot.Id, FDreamCityIdBuilder(EDreamCityIdKind::Lot).Id(Block.Id).Text(TEXT("inner")).Int(0).Build());
		TestEqual(TEXT("its area is the core's"), Lot.Values.FindRef(DreamCity::LotValues::Area), 26.0 * 24.0 * 1.0e4, 20.0 * 1.0e4);
		FDreamCityId Smallest;
		for (const FDreamCityLotEdge& Edge : Lot.Edges)
		{
			TestNotEqual(TEXT("no front"), Edge.Category, EDreamCityEdgeCategory::Front);
			if (!(Edge.Neighbor.IsValid() && Edge.Neighbor.Kind == EDreamCityIdKind::Lot))
			{
				AddError(FString::Printf(TEXT("An inner lot's edge backs onto no lot: %s"), *DescribeLot(Lot)));
				break;
			}
			if (!Smallest.IsValid() || Edge.Neighbor < Smallest)
			{
				Smallest = Edge.Neighbor;
			}
		}
		TestEqual(TEXT("it starts at its edge with the smallest neighbour"), Lot.Edges[0].Neighbor, Smallest);
		const FDreamCityIdentityRecord* Record = Layout.Identities.FindByPredicate([&Lot](const FDreamCityIdentityRecord& Candidate) { return Candidate.Id == Lot.Id; });
		TestTrue(TEXT("the sidecar marks it position-anchored"), Record && Record->bPositionAnchored);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLayoutFootprintTest, "DreamCity.Layout.Lots.FootprintsAreCounterClockwiseFromTheirFrontAnchorAndNamedByTheRules",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLayoutFootprintTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayoutInput Input = TownInput();
	const FDreamCityLayout Layout = RunLayout(*this, Input);
	const uint64 Root = DreamCity::SeedRoot(DreamCity::CityId(Input.City), Input.Seed);
	TMap<FDreamCityId, double> AreaOfBlock;
	for (const FDreamCityLot& Lot : Layout.Lots)
	{
		const double Area = SignedArea(Lot.Polygon);
		TestTrue(TEXT("wound counter-clockwise"), Area > 0);
		TestEqual(TEXT("one edge per corner"), Lot.Edges.Num(), Lot.Polygon.Num());
		TestEqual(TEXT("its area value is its footprint's"), Lot.Values.FindRef(DreamCity::LotValues::Area), Area, 1.0);
		TestEqual(TEXT("its seed is H(seed, city seed root, lot)"), Lot.Seed, DreamCity::SeedFor(Root, Lot.Id));
		AreaOfBlock.FindOrAdd(Lot.Face) += Area;
		if (Lot.bInner)
		{
			continue;
		}
		const TArray<FDreamCityId> Streets = FrontStreets(Lot);
		TestEqual(TEXT("Polygon[0] starts a front edge"), Lot.Edges[0].Category, EDreamCityEdgeCategory::Front);
		TestTrue(TEXT("on the smallest street the lot faces"), Streets.Num() > 0 && Lot.Edges[0].Neighbor == Streets[0]);
		TestEqual(TEXT("H(Lot, face, frontage parent edge, ordinal)"), Lot.Id,
			FDreamCityIdBuilder(EDreamCityIdKind::Lot).Id(Lot.Face).Id(Lot.FrontageEdge).Int(Lot.Ordinal).Build());
		TestTrue(TEXT("a frontage of 4 m at least"), Lot.Values.FindRef(DreamCity::LotValues::Frontage) >= 400.0);
		TestTrue(TEXT("no deeper than the rules allow, give or take a leaning cut"), Lot.Values.FindRef(DreamCity::LotValues::Depth) <= 3000.0 + 150.0);
		for (const FDreamCityLotEdge& Edge : Lot.Edges)
		{
			TestFalse(TEXT("no shared walls unless the district builds against its neighbours"), Edge.Category == EDreamCityEdgeCategory::Party || Edge.Party.IsValid());
		}
	}
	for (const FDreamCityBlock& Block : Layout.Blocks)
	{
		// 86 m by 84 m of land between the streets' surfaces; lots never overlap, and only slivers are left open.
		const double Land = 86.0 * 84.0 * 1.0e4;
		const double Lots = AreaOfBlock.FindRef(Block.Id);
		TestTrue(FString::Printf(TEXT("the lots of a block cover at most its land (%.1f m2 of %.1f)"), Lots / 1.0e4, Land / 1.0e4), Lots <= Land + 1.0e4);
		TestTrue(FString::Printf(TEXT("and nearly all of it (%.1f m2 of %.1f)"), Lots / 1.0e4, Land / 1.0e4), Lots >= Land * 0.97);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLayoutPartyWallsTest, "DreamCity.Layout.Lots.SharedWallsHaveOneOwnerTheSmallerLotAndTheLowerTop",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLayoutPartyWallsTest::RunTest(const FString& Parameters)
{
	FDreamCityLayoutInput Input = TownInput();
	Input.Lots.bPartyWalls = true;
	FDreamCityLayout Layout = RunLayout(*this, Input);

	int32 Walls = 0;
	for (const FDreamCityLot& Lot : Layout.Lots)
	{
		TArray<FDreamCityId> WallsWith;
		for (const FDreamCityLotEdge& Edge : Lot.Edges)
		{
			if (Edge.Neighbor.Kind != EDreamCityIdKind::Lot)
			{
				continue;
			}
			if (!TestEqual(TEXT("an edge between two lots is a shared wall"), Edge.Category, EDreamCityEdgeCategory::Party))
			{
				continue;
			}
			++Walls;
			const int32 Other = Layout.FindLot(Edge.Neighbor);
			if (!TestTrue(TEXT("the neighbour exists"), Other != INDEX_NONE))
			{
				continue;
			}
			const FDreamCityLotEdge* Back = Edge.Party.IsValid()
				? Layout.Lots[Other].Edges.FindByPredicate([&](const FDreamCityLotEdge& Candidate) { return Candidate.Party == Edge.Party; })
				: nullptr;
			if (!Back)
			{
				AddError(FString::Printf(TEXT("A shared wall is not on both lots. %s || %s"), *DescribeLot(Lot), *DescribeLot(Layout.Lots[Other])));
				FFileHelper::SaveStringToFile(LayoutToJson(Layout, 3), *FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("DreamCity"), TEXT("PartyWalls.json")));
				return false;
			}
			TestEqual(TEXT("facing back"), Back->Neighbor, Lot.Id);
			TestEqual(TEXT("the wall draws from the city seed and its own identity"), Edge.PartySeed, DreamCity::SeedFor(Layout.SeedRoot, Edge.Party));
			TestEqual(TEXT("both sides carry the same wall seed"), Back->PartySeed, Edge.PartySeed);
			TestTrue(TEXT("exactly one of the two builds it"), Edge.bOwnsParty != Back->bOwnsParty);
			TestEqual(TEXT("the smaller lot builds it"), Edge.bOwnsParty, Lot.Id < Edge.Neighbor);
			if (Lot.Id < Edge.Neighbor)
			{
				// Numbered from the owner's Polygon[0], among the walls it shares with that neighbour.
				const int32 Ordinal = WallsWith.FilterByPredicate([&Edge](const FDreamCityId& Seen) { return Seen == Edge.Neighbor; }).Num();
				WallsWith.Add(Edge.Neighbor);
				TestEqual(TEXT("H(Party, smaller lot, larger lot, k)"), Edge.Party,
					FDreamCityIdBuilder(EDreamCityIdKind::Party).Id(Lot.Id).Id(Edge.Neighbor).Int(Ordinal).Build());
			}
		}
	}
	TestTrue(TEXT("the town's lots share walls"), Walls > 100);
	const uint64 OtherRoot = DreamCity::SeedRoot(Layout.City, Input.Seed + 1);
	const FDreamCityLotsResult Reseeded = DreamCity::SubdivideBlocks(Layout.Network, Layout.Blocks, Input.Lots, OtherRoot, false, &Layout.Streets);
	int32 ReseededWalls = 0;
	for (const FDreamCityLot& Lot : Reseeded.Lots)
	{
		for (const FDreamCityLotEdge& Edge : Lot.Edges)
		{
			if (Edge.Category == EDreamCityEdgeCategory::Party)
			{
				++ReseededWalls;
				TestEqual(TEXT("regeneration writes the new wall seed"), Edge.PartySeed, DreamCity::SeedFor(OtherRoot, Edge.Party));
				TestNotEqual(TEXT("changing the city seed changes wall randomness"), Edge.PartySeed, DreamCity::SeedFor(Layout.SeedRoot, Edge.Party));
			}
		}
	}
	TestEqual(TEXT("changing the seed keeps all shared walls"), ReseededWalls, Walls);

	// Zoning writes heights; the walls then run up to the lower building.
	for (FDreamCityLot& Lot : Layout.Lots)
	{
		Lot.Values.Add(DreamCity::LotValues::Height, 600.0 + static_cast<double>(Lot.Seed % 2000));
	}
	DreamCity::ResolvePartyTops(Layout.Lots);
	for (const FDreamCityLot& Lot : Layout.Lots)
	{
		for (const FDreamCityLotEdge& Edge : Lot.Edges)
		{
			if (Edge.Category == EDreamCityEdgeCategory::Party)
			{
				const FDreamCityLot& Other = Layout.Lots[Layout.FindLot(Edge.Neighbor)];
				TestEqual(TEXT("a wall's top is the lower of the two heights"), Edge.PartyTop,
					FMath::Min(Lot.Values[DreamCity::LotValues::Height], Other.Values[DreamCity::LotValues::Height]));
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLayoutCarvedLaneTest, "DreamCity.Layout.Lots.ADeadEndIsCarvedOutOfTheLotsItCrossesWhichThenFaceIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLayoutCarvedLaneTest::RunTest(const FString& Parameters)
{
	FDreamCityLayoutInput Input = TownInput();
	Input.Roads.Add(MakeRoad(TEXT("Lane"), { FVector2D(250, 0), FVector2D(250, 40) }, 6.0, 1.0));
	const FDreamCityLayout Layout = RunLayout(*this, Input);
	const FDreamCityId Lane = ParentOf(TEXT("Lane"));
	int32 Facing = 0;
	for (const FDreamCityLot& Lot : Layout.Lots)
	{
		for (int32 Edge = 0; Edge < Lot.Edges.Num(); ++Edge)
		{
			if (Lot.Edges[Edge].Category != EDreamCityEdgeCategory::Front || Lot.Edges[Edge].Neighbor != Lane)
			{
				continue;
			}
			++Facing;
			TestEqual(TEXT("only lots of the lane's block face it"), Lot.Face, TownBlock(2, 0));
			// The lane's surface reaches 4 m from its centreline (3 m of road, 1 m of sidewalk), rounded at its end.
			for (const FVector2D& Corner : { Lot.Polygon[Edge], Lot.Polygon[(Edge + 1) % Lot.Polygon.Num()] })
			{
				const FVector2D OnLane(25000.0, FMath::Clamp(Corner.Y, 0.0, 4000.0));
				TestEqual(TEXT("a lot facing the lane stops at its sidewalk"), FVector2D::Distance(Corner, OnLane), 400.0, 2.0);
			}
		}
	}
	TestTrue(TEXT("lots face the lane on both sides"), Facing >= 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLayoutLooseRingLotsTest, "DreamCity.Layout.Lots.LotsKeepOffARingRoadLyingLooseInTheirBlock",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLayoutLooseRingLotsTest::RunTest(const FString& Parameters)
{
	FDreamCityLayoutInput Input = TownInput();
	Input.Roads.Add(MakeRoad(TEXT("Plaza"), { FVector2D(130, 130), FVector2D(170, 130), FVector2D(170, 170), FVector2D(130, 170) }, 8.0, 2.0, /*bClosed=*/true));
	const FDreamCityLayout Layout = RunLayout(*this, Input);

	// The ring's surface reaches 6 m from its centreline (4 m of road, 2 m of sidewalk): no lot may come closer.
	const FPolygon2 Ring = { FVector2D(13000, 13000), FVector2D(17000, 13000), FVector2D(17000, 17000), FVector2D(13000, 17000) };
	int32 Facing = 0;
	for (const FDreamCityLot& Lot : Layout.Lots)
	{
		for (const FDreamCityLotEdge& Edge : Lot.Edges)
		{
			Facing += Edge.Category == EDreamCityEdgeCategory::Front && Edge.Neighbor == ParentOf(TEXT("Plaza")) ? 1 : 0;
		}
		for (const FVector2D& Corner : Lot.Polygon)
		{
			double Closest = TNumericLimits<double>::Max();
			for (int32 Index = 0; Index < Ring.Num(); ++Index)
			{
				const FVector2D A = Ring[Index];
				const FVector2D B = Ring[(Index + 1) % Ring.Num()];
				const double T = FMath::Clamp(FVector2D::DotProduct(Corner - A, B - A) / (B - A).SizeSquared(), 0.0, 1.0);
				Closest = FMath::Min(Closest, FVector2D::Distance(Corner, A + (B - A) * T));
			}
			if (Closest < 600.0 - 2.0)
			{
				AddError(FString::Printf(TEXT("Lot %s has a corner at (%.1f, %.1f), %.1f cm from the plaza's ring road."), *Lot.Id.ToString(), Corner.X, Corner.Y, Closest));
				return false;
			}
		}
	}
	TestTrue(TEXT("lots face the ring from outside and from inside"), Facing >= 8);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLayoutBoundaryLotsTest, "DreamCity.Layout.Lots.LotsBackOntoTheCityBoundaryButNeverFaceIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLayoutBoundaryLotsTest::RunTest(const FString& Parameters)
{
	// A boundary 30 m out from the outer streets, which stop 10 m short of it: the land between is one block
	// round the town, with the town as its hole, and its lots back onto the boundary.
	FDreamCityLayoutInput Input = TownInput();
	Input.Roads.Add(MakeBoundary(TEXT("Shore"), { FVector2D(-30, -30), FVector2D(330, -30), FVector2D(330, 230), FVector2D(-30, 230) }));
	const FDreamCityLayout Layout = RunLayout(*this, Input);
	const FDreamCityId Shore = ParentOf(TEXT("Shore"));

	const FDreamCityBlock* Around = Layout.Blocks.FindByPredicate([&Shore](const FDreamCityBlock& Block) { return Block.Parents.Contains(Shore); });
	if (!TestNotNull(TEXT("a block lies between the boundary and the town"), Around))
	{
		return false;
	}
	TestTrue(TEXT("with the town as its hole"), Around->Shape.Num() == 1 && Around->Shape[0].Holes.Num() == 1);
	int32 Backing = 0;
	int32 Deep = 0;
	for (const FDreamCityLot& Lot : Layout.Lots)
	{
		for (const FDreamCityLotEdge& Edge : Lot.Edges)
		{
			TestFalse(TEXT("no lot fronts the boundary"), Edge.Category == EDreamCityEdgeCategory::Front && Edge.Neighbor == Shore);
			if (Edge.Tags.Contains(TEXT("boundary")))
			{
				++Backing;
				TestFalse(TEXT("nothing is across the boundary"), Edge.Neighbor.IsValid());
			}
		}
		// 22 m of land between a street's sidewalk and the boundary is taken whole: there is no street across.
		Deep += Lot.Face == Around->Id && !Lot.bInner && Lot.Values.FindRef(DreamCity::LotValues::Depth) > 2100.0 ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("lots back onto the boundary (%d edges)"), Backing), Backing > 10);
	TestTrue(FString::Printf(TEXT("and reach it, not half way (%d lots)"), Deep), Deep > 10);
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
