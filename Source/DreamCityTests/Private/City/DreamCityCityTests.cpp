// Copyright DreamMoon. All Rights Reserved.

// Zoning, on the twin towns (DreamCityCityFixture.h): lots take their district, height, grammar and reservation from
// it; the same definition gives the same city to the bit; changing a height expression changes no identity; a
// landmark stands on its own lot, with no road or other lot on its ground; roads drawn by hand end at the city's
// boundary; and a river keeps blocks and lots off its water and banks, bridged only by the classes it names.

#include "DreamCityCity.h"
#include "DreamCityDctCompiler.h"
#include "Fixtures/DreamCityCityFixture.h"
#include "Fixtures/DreamCityLayoutFixture.h"
#include "Fixtures/DreamCitySvg.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityCityTests
{
	using namespace DreamCityTests;

	FVector2D CentroidOf(const FDreamCityLot& Lot)
	{
		FVector2D Sum = FVector2D::ZeroVector;
		for (const FVector2D& Point : Lot.Polygon)
		{
			Sum += Point / Lot.Polygon.Num();
		}
		return Sum;
	}

	bool InLotRing(const TArray<FVector2D>& Ring, const FVector2D& Point)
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

	/**
	 * The blocks with a corner at a junction merged across a road drawn by hand: a node such a road runs through, where
	 * streets fills laid on both sides of it meet. A fill lays a block's streets alone, out to its own outline, so only the
	 * merging of near junctions brings the ends of two blocks' streets across a road to one node -- two T junctions made a
	 * crossing at their middle, each street's end moved half the way to the other's (Layout.md). Where the street on one side
	 * ends so turns on whether and where the other side has one; and so does how the junction at the street's other end is
	 * shaped, the street leaving it the way it now runs. The blocks with a corner there are those too, where that junction
	 * comes out otherwise in the other layout -- with the tower and without.
	 */
	TSet<FDreamCityId> BlocksAtMergedCrossings(const FDreamCityLayout& Layout, const FDreamCityLayout& Other)
	{
		const FDreamCityNetwork& Network = Layout.Network;
		TSet<FDreamCityId> Filled;
		for (const FDreamCityKeptStreet& Kept : Layout.Filled)
		{
			Filled.Add(Kept.Id);
		}
		const auto Leaving = [&Network](const FDreamCityNodeLink& Link)
		{
			const TArray<FVector>& Points = Network.SubEdges[Link.SubEdge].Points;
			return Link.bLeaves ? FVector2D(Points[1] - Points[0]) : FVector2D(Points.Last(1) - Points.Last());
		};
		TSet<int32> Crossings;
		for (int32 Node = 0; Node < Network.Nodes.Num(); ++Node)
		{
			TArray<FVector2D> Drawn;
			TArray<FVector2D> Laid;
			for (const FDreamCityNodeLink& Link : Network.Nodes[Node].Links)
			{
				const FDreamCityParentEdge& Parent = Network.ParentEdges[Network.SubEdges[Link.SubEdge].ParentIndex];
				if (Parent.Kind == EDreamCityRoadKind::Road)
				{
					(Filled.Contains(Parent.Id) ? Laid : Drawn).Add(Leaving(Link));
				}
			}
			if (Drawn.Num() != 2 || Laid.Num() < 2)
			{
				continue;
			}
			const FVector2D Through = (Drawn[0].GetSafeNormal() - Drawn[1].GetSafeNormal()).GetSafeNormal();
			const bool bLeft = Laid.ContainsByPredicate([&Through](const FVector2D& Way) { return FVector2D::CrossProduct(Through, Way) > 0.0; });
			const bool bRight = Laid.ContainsByPredicate([&Through](const FVector2D& Way) { return FVector2D::CrossProduct(Through, Way) < 0.0; });
			if (bLeft && bRight)
			{
				Crossings.Add(Node);
			}
		}
		// The merge moved each street's end there -- the road drawn by hand only slides along itself -- so the junction at its
		// other end is shaped for it again: those too, where it comes out otherwise in the other layout.
		TSet<int32> Turned = Crossings;
		for (const int32 Node : Crossings)
		{
			for (const FDreamCityNodeLink& Link : Network.Nodes[Node].Links)
			{
				const FDreamCitySubEdge& Edge = Network.SubEdges[Link.SubEdge];
				const int32 Far = Edge.StartNode == Node ? Edge.EndNode : Edge.StartNode;
				if (!Filled.Contains(Network.ParentEdges[Edge.ParentIndex].Id))
				{
					continue;
				}
				const int32 There = Other.Network.FindNode(Network.Nodes[Far].Id);
				const bool bSame = There != INDEX_NONE && Layout.Streets.Junctions.IsValidIndex(Far) && Other.Streets.Junctions.IsValidIndex(There)
					&& Layout.Streets.Junctions[Far].Polygon == Other.Streets.Junctions[There].Polygon;
				if (!bSame)
				{
					Turned.Add(Far);
				}
			}
		}
		TSet<FDreamCityId> Blocks;
		for (const FDreamCityBlock& Block : Layout.Blocks)
		{
			for (const FDreamCityBlockSide& Side : Block.Sides)
			{
				const FDreamCitySubEdge& Edge = Network.SubEdges[Side.SubEdge];
				if (Turned.Contains(Edge.StartNode) || Turned.Contains(Edge.EndNode))
				{
					Blocks.Add(Block.Id);
					break;
				}
			}
		}
		return Blocks;
	}

	/** Distance from a point to an axis-aligned box, 0 inside. */
	double DistanceToBox(const FBox2D& Box, const FVector2D& Point)
	{
		const double DX = FMath::Max3(Box.Min.X - Point.X, 0.0, Point.X - Box.Max.X);
		const double DY = FMath::Max3(Box.Min.Y - Point.Y, 0.0, Point.Y - Box.Max.Y);
		return FMath::Sqrt(DX * DX + DY * DY);
	}
}

namespace DreamCityCityTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityZoningTest, "DreamCity.City.LotsTakeTheirDistrictsHeightGrammarAndReservation",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityZoningTest::RunTest(const FString& Parameters)
{
	const FDreamCityDefinition Definition = TwinTowns();
	const FDreamCityLayout City = DreamCity::BuildCity(Definition);
	TestFalse(TEXT("no errors"), City.HasErrors());
	const FDreamCityId Id = DreamCity::CityId(TEXT("Twin"));
	TArray<FDreamCityId> Districts;
	for (const FDreamCityDistrictRules& Rules : Definition.Districts)
	{
		Districts.Add(DreamCity::DistrictId(Id, Rules.Name));
	}

	TMap<int32, int32> Count;
	int32 Markets = 0;
	int32 Parks = 0;
	int32 Misplaced = 0;
	int32 OutOfRange = 0;
	for (const FDreamCityLot& Lot : City.Lots)
	{
		const int32 District = Districts.IndexOfByKey(Lot.District);
		++Count.FindOrAdd(District);
		const FVector2D At = CentroidOf(Lot);
		const bool bReserved = Lot.Values.FindRef(DreamCity::LotValues::Reserved) == 1.0;
		const double Height = Lot.Values.FindRef(DreamCity::LotValues::Height);
		switch (District)
		{
		case OldDistrict:
			Misplaced += At.X < 20000 && At.Y > 15000 ? 0 : 1;
			OutOfRange += Height >= 600 && Height < 1000 ? 0 : 1;
			Markets += bReserved && Lot.Grammar == TEXT("Market") ? 1 : 0;
			Misplaced += bReserved || Lot.Grammar == TEXT("Kyoto") ? 0 : 1;
			break;
		case DenseDistrict:
		case SparseDistrict:
			Misplaced += At.X > 20000 && At.Y < 15000 ? 0 : 1;
			OutOfRange += District == DenseDistrict ? (Height >= 2000 && Height < 3000 ? 0 : 1) : (Height >= 800 && Height < 1200 ? 0 : 1);
			break;
		case NewDistrict:
			Misplaced += (At.X < 20000 && At.Y > 15000) || (At.X > 20000 && At.Y < 15000) ? 1 : 0;
			OutOfRange += Height >= 1200 && Height <= 4000 ? 0 : 1;
			Parks += bReserved && Lot.Grammar == TEXT("Park") ? 1 : 0;
			Misplaced += bReserved || Lot.Grammar == TEXT("NY_Tower") || Lot.Grammar == TEXT("Kyoto") ? 0 : 1;
			break;
		default:
			++Misplaced;
			break;
		}
	}
	TestTrue(FString::Printf(TEXT("lots in every district (old %d, dense %d, sparse %d, new %d)"), Count.FindRef(OldDistrict), Count.FindRef(DenseDistrict), Count.FindRef(SparseDistrict), Count.FindRef(NewDistrict)),
		Count.FindRef(OldDistrict) > 10 && Count.FindRef(DenseDistrict) > 0 && Count.FindRef(SparseDistrict) > 0 && Count.FindRef(NewDistrict) > 20);
	TestEqual(TEXT("no lot of the quarter itself: its patches are dense or sparse"), Count.FindRef(QuarterDistrict), 0);
	TestEqual(TEXT("every lot where and what its district says"), Misplaced, 0);
	TestEqual(TEXT("every height in its district's range"), OutOfRange, 0);
	TestEqual(TEXT("one market in the old town"), Markets, 1);
	TestTrue(FString::Printf(TEXT("parks in the new town (%d)"), Parks), Parks >= 1);

	DrawLayout(*this, TEXT("City_Twin"), City);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityZoningRepeatTest, "DreamCity.City.TheSameDefinitionGivesTheSameCityAndHeightsMoveNoIdentity",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityZoningRepeatTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout First = DreamCity::BuildCity(TwinTowns());
	const FDreamCityLayout Again = DreamCity::BuildCity(TwinTowns());
	bool bSame = First.Lots.Num() == Again.Lots.Num();
	for (int32 Index = 0; bSame && Index < First.Lots.Num(); ++Index)
	{
		const FDreamCityLot& A = First.Lots[Index];
		const FDreamCityLot& B = Again.Lots[Index];
		bSame = A.Id == B.Id && A.Polygon == B.Polygon && A.Grammar == B.Grammar && A.Values.OrderIndependentCompareEqual(B.Values);
	}
	TestTrue(TEXT("twice the same city, to the bit"), bSame);

	// Taller new town: the same lots, by identity, only their heights move.
	const FDreamCityLayout Taller = DreamCity::BuildCity(TwinTowns(1500.0, 5000.0));
	bool bSameLots = First.Lots.Num() == Taller.Lots.Num();
	int32 Moved = 0;
	for (int32 Index = 0; bSameLots && Index < First.Lots.Num(); ++Index)
	{
		bSameLots = First.Lots[Index].Id == Taller.Lots[Index].Id && First.Lots[Index].Grammar == Taller.Lots[Index].Grammar;
		Moved += First.Lots[Index].Values.FindRef(DreamCity::LotValues::Height) != Taller.Lots[Index].Values.FindRef(DreamCity::LotValues::Height) ? 1 : 0;
	}
	TestTrue(TEXT("a height expression changes no lot"), bSameLots);
	TestTrue(FString::Printf(TEXT("only heights (%d moved)"), Moved), Moved > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLandmarkTest, "DreamCity.City.ALandmarkStandsOnItsOwnGround",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLandmarkTest::RunTest(const FString& Parameters)
{
	// A tower in the new town's north-east block, 40 m by 30 m, with 6 m of open ground round it; the quarter's patchwork
	// keeping room by its roads (Fills.md, Patchwork), which leaves its blocks by the arterials deeper.
	const FBox2D Footprint(FVector2D(28000, 21000), FVector2D(32000, 24000));
	constexpr double Setback = 600.0;
	FDreamCityDefinition Plain = TwinTowns();
	Plain.Districts[QuarterDistrict].Fill.Patchwork.bRoom = true;
	FDreamCityDefinition Definition = Plain;
	FDreamCityLandmark& Tower = Definition.Landmarks.AddDefaulted_GetRef();
	Tower.Name = TEXT("Tower");
	Tower.Footprint = { Footprint.Min, FVector2D(Footprint.Max.X, Footprint.Min.Y), Footprint.Max, FVector2D(Footprint.Min.X, Footprint.Max.Y) };
	Tower.Setback = Setback;
	Tower.Grammars = { { TEXT("NY_Tower"), 1.0 } };
	FDreamCityExprBuilder Build(Definition.Expressions);
	Tower.Height = Build.Constant(24000);

	const FDreamCityLayout With = DreamCity::BuildCity(Definition);
	const FDreamCityLayout Without = DreamCity::BuildCity(Plain);
	TestFalse(TEXT("no errors"), With.HasErrors());
	TestFalse(TEXT("nothing to say about where it stands"), With.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Code.StartsWith(TEXT("DCT530")); }));

	const FDreamCityId Id = DreamCity::LandmarkId(DreamCity::CityId(TEXT("Twin")), TEXT("Tower"));
	const int32 Found = With.FindLot(Id);
	if (!TestTrue(TEXT("the tower has a lot"), Found != INDEX_NONE))
	{
		return false;
	}
	const FDreamCityLot& Lot = With.Lots[Found];
	TestEqual(TEXT("its footprint"), Lot.Polygon.Num(), 4);
	TestTrue(TEXT("counter-clockwise"), Lot.Values.FindRef(DreamCity::LotValues::Area) > 0);
	TestEqual(TEXT("1200 m2"), Lot.Values.FindRef(DreamCity::LotValues::Area), 1.2e7, 1.0);
	TestEqual(TEXT("its grammar"), Lot.Grammar, FName(TEXT("NY_Tower")));
	TestEqual(TEXT("its height"), Lot.Values.FindRef(DreamCity::LotValues::Height), 24000.0);
	TestEqual(TEXT("marked a landmark"), Lot.Values.FindRef(DreamCity::LotValues::Landmark), 1.0);
	TestTrue(TEXT("in a block"), With.FindBlock(Lot.Face) != INDEX_NONE);
	TestTrue(TEXT("facing a street, from its front anchor"), !Lot.bInner && Lot.Edges[0].Category == EDreamCityEdgeCategory::Front && Lot.Edges[0].Neighbor == Lot.FrontageEdge);

	// No other lot on its ground or its setback.
	const FBox2D Kept = Footprint.ExpandBy(Setback - 1.0);
	int32 Overlaps = 0;
	for (const FDreamCityLot& Other : With.Lots)
	{
		if (Other.Id == Id)
		{
			continue;
		}
		FBox2D Bounds(ForceInit);
		for (const FVector2D& Point : Other.Polygon)
		{
			Bounds += Point;
		}
		if (!Bounds.Intersect(Kept))
		{
			continue;
		}
		for (double X = Kept.Min.X; X <= Kept.Max.X; X += 50.0)
		{
			for (double Y = Kept.Min.Y; Y <= Kept.Max.Y; Y += 50.0)
			{
				Overlaps += InLotRing(Other.Polygon, FVector2D(X, Y)) ? 1 : 0;
			}
		}
	}
	TestEqual(TEXT("no lot on the tower's ground"), Overlaps, 0);

	// No road surface nearer than the setback.
	int32 Near = 0;
	int32 Cut = 0;
	for (const FDreamCitySubEdge& SubEdge : With.Network.SubEdges)
	{
		if (SubEdge.Layer != 0 || SubEdge.Width <= 0)
		{
			continue;
		}
		const double Keep = Setback + SubEdge.Width * 0.5 + SubEdge.Sidewalk - 1.0;
		for (int32 Index = 1; Index < SubEdge.Points.Num(); ++Index)
		{
			const FVector2D A(SubEdge.Points[Index - 1]);
			const FVector2D B(SubEdge.Points[Index]);
			const int32 Steps = FMath::Max(1, FMath::CeilToInt32(FVector2D::Distance(A, B) / 50.0));
			for (int32 Step = 0; Step <= Steps; ++Step)
			{
				const double Distance = DistanceToBox(Footprint, FMath::Lerp(A, B, double(Step) / Steps));
				Near += Distance < Keep ? 1 : 0;
				Cut += Distance < Keep + 200.0 ? 1 : 0;
			}
		}
	}
	TestEqual(TEXT("no road on its ground or its setback"), Near, 0);
	TestTrue(TEXT("and streets cut short to reach it"), Cut > 0);

	// The other districts do not notice, but where a street the new town's grid lays, or leaves to the street round the
	// tower, ends by an arterial it shares with them across from one of theirs: the two junctions are merged into a crossing
	// at their middle, so the other district's street there moves with the new town's, and so do the blocks with a corner
	// at that crossing, those at the junction at the street's other end where it is shaped otherwise for the street's new
	// way, and the lots cut from them. Those are left out, with the tower and without; every other lot of theirs is where it
	// was, the ones along the arterials too.
	TSet<FDreamCityId> Elsewhere;
	const FDreamCityId City = DreamCity::CityId(TEXT("Twin"));
	for (const FDreamCityDistrictRules& Rules : Definition.Districts)
	{
		if (Rules.Name != TEXT("New"))
		{
			Elsewhere.Add(DreamCity::DistrictId(City, Rules.Name));
		}
	}
	const TSet<FDreamCityId> MergedWithout = BlocksAtMergedCrossings(Without, With);
	const TSet<FDreamCityId> MergedWith = BlocksAtMergedCrossings(With, Without);
	TestTrue(FString::Printf(TEXT("streets across the arterials are merged into crossings with the new town's (%d blocks at them, %d with the tower)"),
		MergedWithout.Num(), MergedWith.Num()), !MergedWithout.IsEmpty() && !MergedWith.IsEmpty());
	int32 Compared = 0;
	int32 Moved = 0;
	for (const FDreamCityLot& Before : Without.Lots)
	{
		const int32 Same = With.FindLot(Before.Id);
		if (!Elsewhere.Contains(Before.District) || MergedWithout.Contains(Before.Face) || (Same != INDEX_NONE && MergedWith.Contains(With.Lots[Same].Face)))
		{
			continue;
		}
		++Compared;
		const int32 After = With.FindLot(Before.Id);
		// The same lot, its corners where they were: the booleans that cut it snap to a grid spanning their input, so
		// a road changed across the street may move them by a hair.
		bool bMoved = After == INDEX_NONE || With.Lots[After].Polygon.Num() != Before.Polygon.Num() || With.Lots[After].Grammar != Before.Grammar;
		for (int32 Point = 0; !bMoved && Point < Before.Polygon.Num(); ++Point)
		{
			bMoved = !With.Lots[After].Polygon[Point].Equals(Before.Polygon[Point], 0.1);
		}
		if (bMoved)
		{
			AddInfo(FString::Printf(TEXT("moved: %s at (%.0f, %.0f)"), *Before.Id.ToString(), Before.Polygon[0].X, Before.Polygon[0].Y));
		}
		Moved += bMoved ? 1 : 0;
	}
	AddInfo(FString::Printf(TEXT("%d of the other districts' lots compared, %d moved; %d blocks at merged crossings without the tower, %d with"),
		Compared, Moved, MergedWithout.Num(), MergedWith.Num()));
	TestTrue(FString::Printf(TEXT("the old town and the quarter keep every lot but at those crossings (%d of %d moved by more than a millimetre)"), Moved, Compared),
		Compared > 90 && Moved == 0);

	DrawLayout(*this, TEXT("City_TwinLandmark"), With);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLandmarkCornersTest, "DreamCity.City.ALandmarkHasEachCornerOnce",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLandmarkCornersTest::RunTest(const FString& Parameters)
{
	// The tower again, drawn with a corner twice, a hair apart, and closed back on its first: its lot has each corner once, no
	// edge of no length a grammar would refuse.
	const FBox2D Footprint(FVector2D(28000, 21000), FVector2D(32000, 24000));
	FDreamCityDefinition Definition = TwinTowns();
	FDreamCityLandmark& Tower = Definition.Landmarks.AddDefaulted_GetRef();
	Tower.Name = TEXT("Tower");
	Tower.Footprint = { Footprint.Min, FVector2D(Footprint.Max.X, Footprint.Min.Y), FVector2D(Footprint.Max.X, Footprint.Min.Y) + FVector2D(0.0, 1e-4), Footprint.Max,
		FVector2D(Footprint.Min.X, Footprint.Max.Y), Footprint.Min };
	Tower.Setback = 600.0;
	const FDreamCityLayout Layout = DreamCity::BuildCity(Definition);
	const int32 Found = Layout.FindLot(DreamCity::LandmarkId(DreamCity::CityId(TEXT("Twin")), TEXT("Tower")));
	if (!TestTrue(TEXT("the tower has a lot"), Found != INDEX_NONE))
	{
		return false;
	}
	const TArray<FVector2D>& Polygon = Layout.Lots[Found].Polygon;
	TestEqual(TEXT("four corners"), Polygon.Num(), 4);
	for (int32 Index = 0; Index < Polygon.Num(); ++Index)
	{
		TestTrue(TEXT("every edge some length"), FVector2D::Distance(Polygon[Index], Polygon[(Index + 1) % Polygon.Num()]) > 1.0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLandmarkPlacementTest, "DreamCity.City.ALandmarkSaysWhatItStandsOn",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLandmarkPlacementTest::RunTest(const FString& Parameters)
{
	const auto Square = [](const FName Name, const FVector2D& Min, const double Size)
	{
		FDreamCityLandmark Landmark;
		Landmark.Name = Name;
		Landmark.Footprint = { Min, Min + FVector2D(Size, 0), Min + FVector2D(Size, Size), Min + FVector2D(0, Size) };
		return Landmark;
	};
	FDreamCityDefinition Definition = TwinTowns();
	Definition.Landmarks.Add(Square(TEXT("Bridge"), FVector2D(10000, 14000), 2000));
	Definition.Landmarks.Add(Square(TEXT("Offshore"), FVector2D(45000, 10000), 1000));
	Definition.Landmarks.Add(Square(TEXT("Annex"), FVector2D(11000, 15000), 2000));
	const FDreamCityLayout City = DreamCity::BuildCity(Definition);

	const FDreamCityId Id = DreamCity::CityId(TEXT("Twin"));
	const auto Says = [&City](const TCHAR* Code, const FDreamCityId& About)
	{
		return City.Diagnostics.ContainsByPredicate([Code, &About](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Code == Code && Diagnostic.Ids.Contains(About); });
	};
	TestTrue(TEXT("a landmark on an arterial says so"), Says(TEXT("DCT5301"), DreamCity::LandmarkId(Id, TEXT("Bridge"))));
	TestTrue(TEXT("two landmarks on one another say so"), Says(TEXT("DCT5302"), DreamCity::LandmarkId(Id, TEXT("Annex"))));
	TestTrue(TEXT("a landmark outside the city says so"), Says(TEXT("DCT5303"), DreamCity::LandmarkId(Id, TEXT("Offshore"))));
	TestFalse(TEXT("all of them warnings"), City.HasErrors());
	TestTrue(TEXT("each still has its lot"), City.FindLot(DreamCity::LandmarkId(Id, TEXT("Bridge"))) != INDEX_NONE
		&& City.FindLot(DreamCity::LandmarkId(Id, TEXT("Offshore"))) != INDEX_NONE && City.FindLot(DreamCity::LandmarkId(Id, TEXT("Annex"))) != INDEX_NONE);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLandmarkReachTest, "DreamCity.City.ALandmarkIsOnARoadOnlyWithinItsReach",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLandmarkReachTest::RunTest(const FString& Parameters)
{
	// A road turning a corner at the origin, 10 m wide with 2 m sidewalks; landmarks keep 5 m from it: 12 m in all.
	FDreamCityDefinition Definition;
	Definition.City = TEXT("Corner");
	Definition.Seed = 3;
	FDreamCityRoad& Road = Definition.Roads.AddDefaulted_GetRef();
	Road.Source = FGuid(1, 2, 3, 4);
	Road.Points = { FVector(-20000, 0, 0), FVector(0, 0, 0), FVector(0, 20000, 0) };
	Road.Width = 1000;
	Road.Sidewalk = 200;
	const auto Square = [](const FName Name, const FVector2D& Min)
	{
		FDreamCityLandmark Landmark;
		Landmark.Name = Name;
		Landmark.Setback = 500;
		Landmark.Footprint = { Min, Min + FVector2D(2000, 0), Min + FVector2D(2000, 2000), Min + FVector2D(0, 2000) };
		return Landmark;
	};
	// Off the corner's outer side, its nearest corner 14 m from the road's: further than 12 m, though its footprint
	// grown 12 m with square corners would take the road in.
	Definition.Landmarks.Add(Square(TEXT("Diagonal"), FVector2D(1000, -3000)));
	// Beside the road, 10 m from its centreline.
	Definition.Landmarks.Add(Square(TEXT("Beside"), FVector2D(-5000, -3000)));
	const FDreamCityLayout City = DreamCity::BuildCity(Definition);

	const FDreamCityId Id = DreamCity::CityId(TEXT("Corner"));
	const auto Says = [&City](const FDreamCityId& About)
	{
		return City.Diagnostics.ContainsByPredicate([&About](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Code == TEXT("DCT5301") && Diagnostic.Ids.Contains(About); });
	};
	TestFalse(TEXT("a landmark diagonally off a corner, beyond its reach, is not on the road"), Says(DreamCity::LandmarkId(Id, TEXT("Diagonal"))));
	TestTrue(TEXT("one within its reach is"), Says(DreamCity::LandmarkId(Id, TEXT("Beside"))));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLandmarkOnRingTest, "DreamCity.City.ALandmarkIsOnAClosedRoadAsOnAnOpenOne",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLandmarkOnRingTest::RunTest(const FString& Parameters)
{
	// A ring road 200 m across, 10 m wide with 2 m sidewalks; a landmark on its closing side, the one from its last point
	// back to its first.
	FDreamCityDefinition Definition;
	Definition.City = TEXT("Ring");
	Definition.Seed = 3;
	FDreamCityRoad& Road = Definition.Roads.AddDefaulted_GetRef();
	Road.Source = FGuid(1, 2, 3, 4);
	Road.Points = { FVector(-10000, -10000, 0), FVector(10000, -10000, 0), FVector(10000, 10000, 0), FVector(-10000, 10000, 0) };
	Road.bClosed = true;
	Road.Width = 1000;
	Road.Sidewalk = 200;
	FDreamCityLandmark& Landmark = Definition.Landmarks.AddDefaulted_GetRef();
	Landmark.Name = TEXT("OnTheRing");
	Landmark.Footprint = { FVector2D(-11000, -1000), FVector2D(-9000, -1000), FVector2D(-9000, 1000), FVector2D(-11000, 1000) };
	const FDreamCityLayout City = DreamCity::BuildCity(Definition);
	const FDreamCityId Id = DreamCity::LandmarkId(DreamCity::CityId(TEXT("Ring")), TEXT("OnTheRing"));
	TestTrue(TEXT("a landmark on a ring road's closing side is on it"), City.Diagnostics.ContainsByPredicate([&Id](const FDreamCityDiagnostic& Diagnostic)
	{
		return Diagnostic.Code == TEXT("DCT5301") && Diagnostic.Ids.Contains(Id);
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBoundaryCutTest, "DreamCity.City.RoadsDrawnByHandEndAtTheBoundary",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBoundaryCutTest::RunTest(const FString& Parameters)
{
	// Through runs out at both ends; Bay leaves and comes back; Sea is never inside; Bridge is raised.
	const FDreamCityDctResult Compiled = DreamCity::Dct::Compile(TEXT(R"DCT(city Cut(Seed = 5)
{
    Boundary = rect(Size = (300m, 200m), Center = (0m, 0m));

    network {
        Through = line((-250m, 0m), (250m, 0m), Class = Road);
        Bay     = line((-100m, -50m), (-100m, -150m), (100m, -150m), (100m, -50m), Class = Road);
        Sea     = line((-250m, 150m), (250m, 150m), Class = Road);
        Bridge  = line((0m, 0m), (0m, 250m), Class = Road, Level = 1);
        class Road { Width = 10m; Sidewalk = 2m; }
    }

    district All {
        Fill = none;
        Lots = whole;
    }
}
)DCT"));
	if (!TestFalse(TEXT("it compiles"), Compiled.HasErrors()))
	{
		return false;
	}
	const FDreamCityLayout City = DreamCity::BuildCity(Compiled.City);
	const FBox2D Inside(FVector2D(-15000.5, -10000.5), FVector2D(15000.5, 10000.5));
	int32 Ground = 0;
	int32 Outside = 0;
	TSet<FDreamCityId> Sources;
	for (const FDreamCityParentEdge& Parent : City.Network.ParentEdges)
	{
		if (Parent.Kind != EDreamCityRoadKind::Road)
		{
			continue;
		}
		if (Parent.Layer != 0)
		{
			TestTrue(TEXT("the bridge is left whole"), Parent.Points.ContainsByPredicate([](const FVector& Point) { return Point.Y > 24000.0; }));
			continue;
		}
		++Ground;
		Sources.Add(Parent.Source);
		for (const FVector& Point : Parent.Points)
		{
			Outside += Inside.IsInside(FVector2D(Point)) ? 0 : 1;
		}
	}
	TestEqual(TEXT("Through, and Bay in two pieces"), Ground, 3);
	TestEqual(TEXT("each from a source of its own, all drawn by hand"), Sources.Num(), 3);
	TestEqual(TEXT("nothing on the ground past the boundary"), Outside, 0);
	TestTrue(TEXT("the road never inside is said (DCT5304)"), City.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Code == TEXT("DCT5304"); }));
	return true;
}
}

namespace DreamCityCityTests
{
	const TCHAR* const Riverside = TEXT(R"DCT(city Riverside(Seed = 9)
{
    Boundary = rect(Size = (400m, 300m), Center = (0m, 0m));

    network {
        River = water(line((-250m, -20m), (0m, 10m), (250m, 0m)), Width = 30m, Bank = 6m, Bridges = Arterial);
        Main  = line((0m, -200m), (0m, 200m), Class = Arterial);
        Side  = line((-100m, -200m), (-100m, 200m), Class = Local);
        class Arterial { Width = 16m; Sidewalk = 3m; }
        class Local    { Width = 8m;  Sidewalk = 2m; }
    }

    district All {
        Fill = grid(Cell = (60m, 40m), Class = Local);
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m, MinArea = 60m2);
    }
}
)DCT");

	/** How far a point is from the river's middle, cm. */
	double FromRiver(const FVector2D& Point)
	{
		const TArray<FVector> Middle = { FVector(-25000, -2000, 0), FVector(0, 1000, 0), FVector(25000, 0, 0) };
		double Nearest = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index + 1 < Middle.Num(); ++Index)
		{
			Nearest = FMath::Min(Nearest, FMath::PointDistToSegment(FVector(Point, 0.0), Middle[Index], Middle[Index + 1]));
		}
		return Nearest;
	}
}

namespace DreamCityCityTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRiverTest, "DreamCity.City.ARiverKeepsTheCityOffItsWaterAndBanks",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRiverTest::RunTest(const FString& Parameters)
{
	const FDreamCityDctResult Compiled = DreamCity::Dct::Compile(Riverside);
	for (const FDreamCityDiagnostic& Diagnostic : Compiled.Diagnostics)
	{
		AddInfo(Diagnostic.ToString());
	}
	if (!TestFalse(TEXT("it compiles"), Compiled.HasErrors()) || !TestEqual(TEXT("one river"), Compiled.City.Waters.Num(), 1))
	{
		return false;
	}
	const FDreamCityWater& River = Compiled.City.Waters[0];
	TestTrue(TEXT("30 m wide, 6 m of bank, bridged by arterials"), River.Width == 3000.0 && River.Bank == 600.0 && River.Bridges == TArray<FName>{ TEXT("Arterial") } && !River.bClosed);

	const FDreamCityLayout City = DreamCity::BuildCity(Compiled.City);
	TestTrue(TEXT("its shore closes blocks"), City.Network.ParentEdges.ContainsByPredicate([](const FDreamCityParentEdge& Parent) { return Parent.Kind == EDreamCityRoadKind::Water && Parent.bClosed; }));
	TestTrue(TEXT("blocks on both sides"), City.Blocks.Num() >= 4);
	int32 Wet = 0;
	for (const FDreamCityLot& Lot : City.Lots)
	{
		for (const FVector2D& Corner : Lot.Polygon)
		{
			Wet += FromRiver(Corner) < 1500.0 + 600.0 - 1.0 ? 1 : 0;
		}
	}
	TestTrue(FString::Printf(TEXT("lots on both banks (%d)"), City.Lots.Num()), City.Lots.Num() > 20);
	TestEqual(TEXT("no lot reaches into the water or onto a bank"), Wet, 0);

	// The arterial crosses on its bridge; the local road ends at either bank.
	int32 MainPieces = 0;
	int32 SidePieces = 0;
	bool bMainCrosses = false;
	int32 SideInWater = 0;
	for (const FDreamCityParentEdge& Parent : City.Network.ParentEdges)
	{
		if (Parent.Kind != EDreamCityRoadKind::Road || Parent.Points.IsEmpty())
		{
			continue;
		}
		const double X = Parent.Points[0].X;
		if (FMath::IsNearlyEqual(X, 0.0, 1.0) && FMath::IsNearlyEqual(Parent.Points.Last().X, 0.0, 1.0))
		{
			++MainPieces;
			bMainCrosses |= Parent.Points.ContainsByPredicate([](const FVector& Point) { return Point.Y < -5000.0; }) && Parent.Points.ContainsByPredicate([](const FVector& Point) { return Point.Y > 5000.0; });
		}
		else if (FMath::IsNearlyEqual(X, -10000.0, 1.0) && FMath::IsNearlyEqual(Parent.Points.Last().X, -10000.0, 1.0))
		{
			++SidePieces;
			for (const FVector& Point : Parent.Points)
			{
				SideInWater += FromRiver(FVector2D(Point)) < 1500.0 + 600.0 - 1.0 ? 1 : 0;
			}
		}
	}
	TestTrue(TEXT("the arterial is one road across the river"), MainPieces == 1 && bMainCrosses);
	TestEqual(TEXT("the local road is two, one on each bank"), SidePieces, 2);
	TestEqual(TEXT("neither reaching the water"), SideInWater, 0);
	TestTrue(TEXT("the water and its banks are there to be drawn"), !City.Water.IsEmpty() && !City.Banks.IsEmpty());

	// Problems, where they are.
	const auto Fails = [this](const FString& Text, const TCHAR* Code, const TCHAR* What)
	{
		const FDreamCityDctResult Result = DreamCity::Dct::Compile(Text);
		TestTrue(What, Result.Diagnostics.ContainsByPredicate([Code](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Code == Code && Diagnostic.Line == 6; }));
	};
	Fails(FString(Riverside).Replace(TEXT("Width = 30m, "), TEXT("")), DreamCity::DctCodes::MissingArgument, TEXT("a river needs a Width"));
	Fails(FString(Riverside).Replace(TEXT("Bridges = Arterial"), TEXT("Bridges = Ferry")), DreamCity::DctCodes::UnknownName, TEXT("bridges name road classes"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWholeLotsTest, "DreamCity.City.ADistrictsWholeBlocksAreNotCut",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityWholeLotsTest::RunTest(const FString& Parameters)
{
	// Four blocks a cross of avenues closes, the two west of it whole, the two east of it cut into lots.
	const FDreamCityDctResult Compiled = DreamCity::Dct::Compile(TEXT(R"DCT(city Whole(Seed = 3)
{
    Boundary = rect(Size = (200m, 160m));

    network {
        NorthSouth = line((0m, -100m), (0m, 100m), Class = Avenue);
        WestEast   = line((-120m, 0m), (120m, 0m), Class = Avenue);
        class Avenue { Width = 10m; Sidewalk = 2m; }
    }

    district West { Where = block.x < 0m; Fill = none; Lots = whole; }
    district East { Where = else; Fill = none; Lots = subdivide(Frontage = 12m .. 16m, MaxDepth = 20m, MinArea = 60m2); }
}
)DCT"));
	if (!TestFalse(TEXT("it compiles"), Compiled.HasErrors()))
	{
		return false;
	}
	const FDreamCityLayout City = DreamCity::BuildCity(Compiled.City);
	const FDreamCityId West = DreamCity::DistrictId(DreamCity::CityId(TEXT("Whole")), TEXT("West"));
	const int32 Whole = City.Lots.FilterByPredicate([&West](const FDreamCityLot& Lot) { return Lot.District == West; }).Num();
	TestEqual(TEXT("a lot for each of the western blocks"), Whole, 2);
	TestTrue(FString::Printf(TEXT("and many in the eastern ones (%d)"), City.Lots.Num() - Whole), City.Lots.Num() - Whole > 10);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityAlleyLotsTest, "DreamCity.City.BackAlleysKeepTheRowsOfLotsApart",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityAlleyLotsTest::RunTest(const FString& Parameters)
{
	const FString Source = TEXT(R"DCT(city Alleys(Seed = 6)
{
    Boundary = rect(Size = (240m, 180m));

    network {
        NorthSouth = line((0m, -100m), (0m, 100m), Class = Avenue);
        class Avenue { Width = 12m; Sidewalk = 3m; }
        class Lane   { Width = 7m; Sidewalk = 1.5m; }
    }

    district Rows {
        Fill = grid(Cell = (70m, 44m), Alley = 100%, Class = Lane);
        Lots = subdivide(Frontage = 8m .. 12m, MaxDepth = 30m, MinArea = 50m2);
    }
}
)DCT");
	const FDreamCityDctResult Compiled = DreamCity::Dct::Compile(Source);
	for (const FDreamCityDiagnostic& Diagnostic : Compiled.Diagnostics)
	{
		AddInfo(Diagnostic.ToString());
	}
	TestEqual(TEXT("nothing to say: the alley is read, not left out"), Compiled.Diagnostics.Num(), 0);
	if (Compiled.HasErrors())
	{
		return false;
	}
	TestEqual(TEXT("every cell has its alley"), Compiled.City.Districts[0].Fill.Grid.Alley, 1.0);
	const FDreamCityLayout City = DreamCity::BuildCity(Compiled.City);
	TestFalse(TEXT("it builds"), City.HasErrors());
	TestTrue(FString::Printf(TEXT("alleys to be paved (%d) and lots (%d)"), City.Alleys.Num(), City.Lots.Num()), City.Alleys.Num() >= 6 && City.Lots.Num() > 60);

	// No lot reaches into an alley: no corner of a lot, taken a little into the lot, inside one, and no alley's middle in
	// a lot.
	int32 Into = 0;
	for (const FDreamCityArea& Alley : City.Alleys)
	{
		FVector2D Middle = FVector2D::ZeroVector;
		for (const FVector2D& Point : Alley.Outer.Points)
		{
			Middle += Point / Alley.Outer.Points.Num();
		}
		for (const FDreamCityLot& Lot : City.Lots)
		{
			const FVector2D LotMiddle = CentroidOf(Lot);
			Into += InLotRing(Lot.Polygon, Middle) ? 1 : 0;
			for (const FVector2D& Corner : Lot.Polygon)
			{
				if (InLotRing(Alley.Outer.Points, Corner + (LotMiddle - Corner).GetSafeNormal() * 5.0))
				{
					++Into;
					AddInfo(FString::Printf(TEXT("lot %s [%s] corner %s in the alley %s"), *Lot.Id.ToString(), *FString::JoinBy(Lot.Polygon, TEXT(" "), [](const FVector2D& P) { return FString::Printf(TEXT("(%.0f,%.0f)"), P.X, P.Y); }), *Corner.ToString(), *FString::JoinBy(Alley.Outer.Points, TEXT(" "), [](const FVector2D& P) { return P.ToString(); })));
				}
			}
		}
	}
	TestEqual(TEXT("no lot reaches into an alley"), Into, 0);

	// An alley is not a road: the same network, the same blocks, without one.
	FDreamCityDefinition Without = Compiled.City;
	Without.Districts[0].Fill.Grid.Alley = 0;
	const FDreamCityLayout Plain = DreamCity::BuildCity(Without);
	TestTrue(TEXT("no alley without the chance of one"), Plain.Alleys.IsEmpty());
	bool bSameNetwork = Plain.Network.SubEdges.Num() == City.Network.SubEdges.Num() && Plain.Blocks.Num() == City.Blocks.Num();
	for (int32 Index = 0; bSameNetwork && Index < City.Network.SubEdges.Num(); ++Index)
	{
		bSameNetwork = Plain.Network.SubEdges[Index].Id == City.Network.SubEdges[Index].Id;
	}
	TestTrue(TEXT("the same network and blocks with or without alleys"), bSameNetwork);
	DrawLayout(*this, TEXT("City_Alleys"), City);
	return true;
}
}

namespace DreamCityCityTests
{
	const TCHAR* const FarmsSource = TEXT(R"DCT(city Farms(Seed = 8)
{
    Boundary = rect(Size = (600m, 400m));

    network {
        Road = line((-320m, 10m), (320m, -10m), Class = Lane);
        class Lane  { Width = 6m; Sidewalk = 1m; }
        class Track { Width = 3m; Sidewalk = 0m; Corner = 1m; }
    }

    district Farms { Fill = fields(Size = 60m .. 140m, Hedge = 2m, Class = Track); }
}
)DCT");
}

namespace DreamCityCityTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFieldLotsTest, "DreamCity.City.EachFieldIsALotOfFarmland",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFieldLotsTest::RunTest(const FString& Parameters)
{
	const FDreamCityDctResult Compiled = DreamCity::Dct::Compile(FarmsSource);
	for (const FDreamCityDiagnostic& Diagnostic : Compiled.Diagnostics)
	{
		AddInfo(Diagnostic.ToString());
	}
	TestEqual(TEXT("nothing to say: fields are read, not left out"), Compiled.Diagnostics.Num(), 0);
	if (Compiled.HasErrors())
	{
		return false;
	}
	const FDreamCityFieldSettings& Settings = Compiled.City.Districts[0].Fill.Fields;
	TestTrue(TEXT("fields 60 to 140 m long, hedged 2 m, along tracks"), Compiled.City.Districts[0].Fill.Kind == EDreamCityFillKind::Fields && Settings.SizeMin == 6000.0
		&& Settings.SizeMax == 14000.0 && Settings.Hedge == 200.0 && Settings.Class == TEXT("Track"));

	const FDreamCityLayout City = DreamCity::BuildCity(Compiled.City);
	TestFalse(TEXT("it builds"), City.HasErrors());
	TMap<FDreamCityId, int32> LotsPerBlock;
	int32 Unmarked = 0;
	double Longest = 0;
	for (const FDreamCityLot& Lot : City.Lots)
	{
		++LotsPerBlock.FindOrAdd(Lot.Face);
		Unmarked += Lot.Values.FindRef(DreamCity::LotValues::Field) == 1.0 && Lot.Values.FindRef(DreamCity::LotValues::Hedge) == 200.0 ? 0 : 1;
		for (const FVector2D& A : Lot.Polygon)
		{
			for (const FVector2D& B : Lot.Polygon)
			{
				Longest = FMath::Max(Longest, FVector2D::Distance(A, B));
			}
		}
	}
	TestTrue(FString::Printf(TEXT("many fields (%d)"), City.Lots.Num()), City.Lots.Num() >= 12);
	TestEqual(TEXT("each marked a field, with its hedge"), Unmarked, 0);
	TArray<int32> Counts;
	LotsPerBlock.GenerateValueArray(Counts);
	// A block is not cut into lots along its tracks: each is one field, or a few where its land comes in parts.
	const int32 Single = Counts.FilterByPredicate([](const int32 Count) { return Count == 1; }).Num();
	TestTrue(FString::Printf(TEXT("nearly every block one field (%d of %d)"), Single, Counts.Num()), Single * 5 >= Counts.Num() * 4 && !Counts.ContainsByPredicate([](const int32 Count) { return Count > 3; }));
	TestTrue(FString::Printf(TEXT("none much longer than 140 m across (%.0f m)"), Longest / 100.0), Longest <= 14000.0 * 1.5);

	// Drawn from the fields' identities, not the city's seed: another seed, the same fields.
	FDreamCityDefinition Reseeded = Compiled.City;
	Reseeded.Seed = 9;
	const FDreamCityLayout Other = DreamCity::BuildCity(Reseeded);
	bool bSame = Other.Lots.Num() == City.Lots.Num();
	for (int32 Index = 0; bSame && Index < City.Lots.Num(); ++Index)
	{
		bSame = Other.Lots[Index].Id == City.Lots[Index].Id && Other.Lots[Index].Polygon == City.Lots[Index].Polygon;
	}
	TestTrue(TEXT("the same fields whatever the seed"), bSame);
	DrawLayout(*this, TEXT("City_Fields"), City);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityHoleZoningTest, "DreamCity.City.ABlockInAnothersHoleIsZonedByItsOwn",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityHoleZoningTest::RunTest(const FString& Parameters)
{
	// A ring road lying loose in the town: the land round it has the ring as a hole, and the land in it is a block of
	// its own, zoned by its own district.
	const FDreamCityDctResult Compiled = DreamCity::Dct::Compile(TEXT(R"DCT(city Holed(Seed = 2)
{
    Boundary = rect(Size = (200m, 200m));
    area Yard = rect(Size = (60m, 60m), Center = (50m, 50m));

    network {
        Ring = polygon((20m, 20m), (80m, 20m), (80m, 80m), (20m, 80m), Class = Lane);
        class Lane { Width = 6m; Sidewalk = 1m; }
    }

    district Inner { Where = inside(Yard); Fill = none; Lots = whole; }
    district Outer { Where = else; Fill = none; Lots = subdivide(Frontage = 12m .. 16m, MaxDepth = 20m, MinArea = 60m2); }
}
)DCT"));
	if (!TestFalse(TEXT("it compiles"), Compiled.HasErrors()))
	{
		return false;
	}
	const FDreamCityLayout City = DreamCity::BuildCity(Compiled.City);
	const FDreamCityId Id = DreamCity::CityId(TEXT("Holed"));
	const FBox2D Yard(FVector2D(2000, 2000), FVector2D(8000, 8000));
	int32 Inner = 0;
	int32 Outer = 0;
	int32 Misplaced = 0;
	for (const FDreamCityLot& Lot : City.Lots)
	{
		const bool bInYard = !Lot.Polygon.ContainsByPredicate([&Yard](const FVector2D& Point) { return !Yard.IsInside(Point); });
		if (Lot.District == DreamCity::DistrictId(Id, TEXT("Inner")))
		{
			++Inner;
			Misplaced += bInYard ? 0 : 1;
		}
		else
		{
			++Outer;
			Misplaced += bInYard ? 1 : 0;
		}
	}
	TestTrue(FString::Printf(TEXT("the yard is of its own district, the land round it of the other (%d, %d)"), Inner, Outer), Inner >= 1 && Outer > 10);
	TestEqual(TEXT("each lot in its own district"), Misplaced, 0);
	return true;
}
}

namespace DreamCityCityTests
{
	/** A patchwork whose patches are parks by a weight of WeightText, and homes otherwise. */
	FString WeightedPatches(const TCHAR* WeightText)
	{
		return FString::Printf(TEXT(R"DCT(city Weighted(Seed = 5)
{
    Boundary = rect(Size = (600m, 500m));

    network {
        class Collector { Width = 10m; Sidewalk = 2m; }
        class Lane      { Width = 6m;  Sidewalk = 1.5m; }
    }

    district Town {
        Fill = patchwork(Size = 90m, Jitter = 0.4, Class = Collector);
        Lots = subdivide(Frontage = 10m .. 16m, MaxDepth = 20m, MinArea = 60m2);

        patch Park {
            Weight = %s;
            Fill   = none;
            Lots   = whole;
        }

        patch Homes {
            Fill = grid(Cell = (45m, 35m), Class = Lane);
        }
    }
}
)DCT"), WeightText);
	}

	/** How many of the city's patches each of its patch districts took, by the lots they hold: every patch has some. */
	TMap<FName, TSet<FDreamCityId>> PatchesByDistrict(const FDreamCityDefinition& Definition, const FDreamCityLayout& City)
	{
		const FDreamCityId Id = DreamCity::CityId(Definition.City);
		TMap<FName, TSet<FDreamCityId>> Blocks;
		for (const FDreamCityLot& Lot : City.Lots)
		{
			for (const FDreamCityDistrictRules& Rules : Definition.Districts)
			{
				if (Lot.District == DreamCity::DistrictId(Id, Rules.Name))
				{
					Blocks.FindOrAdd(Rules.Name).Add(Lot.Face);
				}
			}
		}
		return Blocks;
	}
}

namespace DreamCityCityTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPatchWeightTest, "DreamCity.City.APatchIsChosenByItsWeight",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPatchWeightTest::RunTest(const FString& Parameters)
{
	const FDreamCityDctResult Compiled = DreamCity::Dct::Compile(WeightedPatches(TEXT("30%")));
	for (const FDreamCityDiagnostic& Diagnostic : Compiled.Diagnostics)
	{
		AddInfo(Diagnostic.ToString());
	}
	TestEqual(TEXT("nothing to say: the weight is read, and the homes after the parks are reached"), Compiled.Diagnostics.Num(), 0);
	if (Compiled.HasErrors() || !TestEqual(TEXT("a district and two patches"), Compiled.City.Districts.Num(), 3))
	{
		return false;
	}
	TestEqual(TEXT("the parks' weight"), Compiled.City.Districts[1].Weight, 0.3);
	TestEqual(TEXT("the homes are always chosen"), Compiled.City.Districts[2].Weight, 1.0);

	const FDreamCityLayout City = DreamCity::BuildCity(Compiled.City);
	TestFalse(TEXT("it builds"), City.HasErrors());
	const TMap<FName, TSet<FDreamCityId>> Blocks = PatchesByDistrict(Compiled.City, City);
	const int32 Parks = Blocks.Contains(TEXT("Park")) ? Blocks[TEXT("Park")].Num() : 0;
	const int32 Homes = Blocks.Contains(TEXT("Homes")) ? Blocks[TEXT("Homes")].Num() : 0;
	AddInfo(FString::Printf(TEXT("%d park blocks, %d blocks of homes"), Parks, Homes));
	TestTrue(FString::Printf(TEXT("some patches are parks, and many more are homes (%d, %d)"), Parks, Homes), Parks >= 2 && Homes > Parks);

	// Drawn from each patch's own stream: the same parks every time, and none when the weight is all but nothing.
	const TMap<FName, TSet<FDreamCityId>> Again = PatchesByDistrict(Compiled.City, DreamCity::BuildCity(Compiled.City));
	TestTrue(TEXT("the same parks every time"), Again.Contains(TEXT("Park")) && Blocks.Contains(TEXT("Park"))
		&& Again[TEXT("Park")].Num() == Blocks[TEXT("Park")].Num() && Again[TEXT("Park")].Includes(Blocks[TEXT("Park")]));
	const FDreamCityDctResult Rare = DreamCity::Dct::Compile(WeightedPatches(TEXT("0.001%")));
	const TMap<FName, TSet<FDreamCityId>> Few = PatchesByDistrict(Rare.City, DreamCity::BuildCity(Rare.City));
	TestFalse(TEXT("no park at a weight of next to nothing"), Few.Contains(TEXT("Park")));

	// Out of range, or on a district.
	const FDreamCityDctResult Over = DreamCity::Dct::Compile(WeightedPatches(TEXT("150%")));
	TestTrue(TEXT("a weight is at most 100%"), Over.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic)
	{
		return Diagnostic.Code == DreamCity::DctCodes::WrongArgument && Diagnostic.Line == 15;
	}));
	const FDreamCityDctResult OnDistrict = DreamCity::Dct::Compile(TEXT("city A {\n  district D { Weight = 50%; }\n}"));
	TestTrue(TEXT("a district has no weight"), OnDistrict.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic)
	{
		return Diagnostic.Code == DreamCity::DctCodes::UnknownArgument && Diagnostic.Line == 2;
	}));
	return true;
}

namespace LandmarkFacing
{
	/** A square landmark 20 m across at the origin, keeping 65 m round it, in a square ring road Ring cm out, roads 200 m long
	 *  leaving the ring north, east, south and west, the one at Wide an arterial and the others local streets: the way its
	 *  lot's front faces out. */
	FVector2D FrontOf(FAutomationTestBase& Test, const double Ring, const FVector2D& Wide, const FVector2D& Direction = FVector2D::ZeroVector,
		const TArray<TArray<FVector2D>>& Lines = {})
	{
		const auto Define = [&](const TArray<FGuid>& Guids)
		{
			FDreamCityDefinition Definition;
			Definition.City = TEXT("Plaza");
			Definition.Seed = 3;
			const TPair<const TCHAR*, int32> Ranks[] = { { TEXT("Collector"), 2 }, { TEXT("Arterial"), 3 }, { TEXT("Local"), 1 } };
			for (const TPair<const TCHAR*, int32>& Rank : Ranks)
			{
				FDreamCityRoadClass& Class = Definition.Classes.AddDefaulted_GetRef();
				Class.Name = Rank.Key;
				Class.Street.Rank = Rank.Value;
			}
			FDreamCityRoad& Around = Definition.Roads.AddDefaulted_GetRef();
			Around.Source = Guids[0];
			Around.Points = { FVector(-Ring, -Ring, 0), FVector(Ring, -Ring, 0), FVector(Ring, Ring, 0), FVector(-Ring, Ring, 0) };
			Around.bClosed = true;
			Around.Class = TEXT("Collector");
			Around.Width = 1000;
			Around.Sidewalk = 300;
			const FVector2D Ways[] = { FVector2D(0, 1), FVector2D(1, 0), FVector2D(0, -1), FVector2D(-1, 0) };
			for (int32 Way = 0; Way < 4; ++Way)
			{
				FDreamCityRoad& Spoke = Definition.Roads.AddDefaulted_GetRef();
				Spoke.Source = Guids[Way + 1];
				Spoke.Points = { FVector(Ways[Way] * Ring, 0), FVector(Ways[Way] * (Ring + 20000), 0) };
				Spoke.Class = Ways[Way] == Wide ? TEXT("Arterial") : TEXT("Local");
				Spoke.Width = Ways[Way] == Wide ? 1800 : 800;
				Spoke.Sidewalk = 300;
			}
			FDreamCityLandmark& Landmark = Definition.Landmarks.AddDefaulted_GetRef();
			Landmark.Name = TEXT("Tower");
			Landmark.Setback = 6500;
			Landmark.Footprint = { FVector2D(-1000, -1000), FVector2D(1000, -1000), FVector2D(1000, 1000), FVector2D(-1000, 1000) };
			Landmark.FacingDirection = Direction;
			Landmark.FacingLines = Lines;
			return Definition;
		};
		// The ring gets the source whose road has the smallest identity, so each of the tower's sides faces the ring first.
		TArray<FGuid> Guids = { FGuid(1, 2, 3, 4), FGuid(2, 3, 4, 5), FGuid(3, 4, 5, 6), FGuid(4, 5, 6, 7), FGuid(5, 6, 7, 8) };
		const FDreamCityLayout First = DreamCity::BuildCity(Define(Guids));
		TArray<TPair<FDreamCityId, int32>> ByRoad;
		for (const FDreamCityParentEdge& Parent : First.Network.ParentEdges)
		{
			if (Guids.IsValidIndex(Parent.Road))
			{
				ByRoad.Add({ Parent.Id, Parent.Road });
			}
		}
		ByRoad.Sort([](const TPair<FDreamCityId, int32>& A, const TPair<FDreamCityId, int32>& B) { return A.Key < B.Key; });
		if (!ByRoad.IsEmpty())
		{
			Guids.Swap(0, ByRoad[0].Value);
		}
		const FDreamCityLayout City = DreamCity::BuildCity(Define(Guids));
		const int32 Lot = City.FindLot(DreamCity::LandmarkId(DreamCity::CityId(TEXT("Plaza")), TEXT("Tower")));
		if (!Test.TestTrue(TEXT("the tower has its lot"), Lot != INDEX_NONE) || City.Lots[Lot].Polygon.Num() < 2)
		{
			return FVector2D::ZeroVector;
		}
		const TArray<FVector2D>& Polygon = City.Lots[Lot].Polygon;
		const FVector2D Along = (Polygon[1] - Polygon[0]).GetSafeNormal();
		return FVector2D(FMath::RoundToDouble(Along.Y), FMath::RoundToDouble(-Along.X));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLandmarkFacingTest, "DreamCity.City.ALandmarkInARingFacesTheWayItIsToldOrTheBiggestRoadIn",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLandmarkFacingTest::RunTest(const FString& Parameters)
{
	const FVector2D N(0, 1), E(1, 0), S(0, -1), W(-1, 0);
	const auto Expect = [this](const TCHAR* What, const FVector2D& Got, const FVector2D& Want)
	{
		TestTrue(FString::Printf(TEXT("%s (it faces %s)"), What, *Got.ToString()), Got == Want);
	};
	const auto Front = [this](const double Ring, const FVector2D& Wide, const FVector2D& Direction = FVector2D::ZeroVector,
		const TArray<TArray<FVector2D>>& Lines = {})
	{
		return LandmarkFacing::FrontOf(*this, Ring, Wide, Direction, Lines);
	};
	// Facing only the ring on every side: the front faces where the arterial comes in, the ring 60 m out or 80 m.
	Expect(TEXT("in a ring 60 m out, facing the arterial in from the north"), Front(6000, N), N);
	Expect(TEXT("in a ring 80 m out, the same"), Front(8000, N), N);
	Expect(TEXT("the arterial in from the east, facing east"), Front(8000, E), E);
	// Told which way: so, however the ring lies and whatever comes into it.
	Expect(TEXT("told to face west, in a ring 60 m out"), Front(6000, N, W), W);
	Expect(TEXT("and 80 m out"), Front(8000, N, W), W);
	// Told a road far off to the north-west, as an avenue starting 440 m out: north, the ring 60 m out or 80 m.
	const TArray<TArray<FVector2D>> Avenue = { { FVector2D(-22000, 38110), FVector2D(-68970, 91520) } };
	Expect(TEXT("facing an avenue off to the north-west, in a ring 60 m out"), Front(6000, S, FVector2D::ZeroVector, Avenue), N);
	Expect(TEXT("and 80 m out"), Front(8000, S, FVector2D::ZeroVector, Avenue), N);

	// The .dct's Facing: a road the network draws, before or after the landmark is; a compass word; nothing else.
	const FDreamCityDctResult Compiled = DreamCity::Dct::Compile(TEXT(R"DCT(city A
{
    landmark T { Footprint = rect(Size = (20m, 20m), Center = (0m, 0m)); Facing = Avenue; }
    network {
        class C { Width = 10m; }
        Avenue = line((-220m, 381m), (-689m, 915m), Class = C);
    }
    landmark U { Footprint = rect(Size = (20m, 20m), Center = (100m, 0m)); Facing = W; }
    landmark V { Footprint = rect(Size = (20m, 20m), Center = (200m, 0m)); Facing = Canal; }
}
)DCT"));
	const FDreamCityLandmark* T = Compiled.City.Landmarks.FindByPredicate([](const FDreamCityLandmark& Landmark) { return Landmark.Name == TEXT("T"); });
	const FDreamCityLandmark* U = Compiled.City.Landmarks.FindByPredicate([](const FDreamCityLandmark& Landmark) { return Landmark.Name == TEXT("U"); });
	TestTrue(TEXT("facing a road drawn after it, the road's line"), T && T->FacingLines.Num() == 1 && T->FacingDirection.IsZero());
	TestTrue(TEXT("facing W, west"), U && U->FacingLines.IsEmpty() && U->FacingDirection == W);
	TestTrue(TEXT("facing no road and no compass word, an error"), Compiled.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic)
	{
		return Diagnostic.Code == DreamCity::DctCodes::UnknownName && Diagnostic.Line == 9;
	}));
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
