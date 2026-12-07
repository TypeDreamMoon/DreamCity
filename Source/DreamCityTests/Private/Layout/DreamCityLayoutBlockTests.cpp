// Copyright DreamMoon. All Rights Reserved.

// Blocks: the bounded faces of the ground layer, named by the parent edges on their boundary. Dead ends and
// loose roads inside a block are spikes, not boundary; a loose loop is a hole whose roads are boundary; the city
// boundary is a parent edge like a road.

#include "DreamCityBlocks.h"
#include "DreamCityRoadNetwork.h"
#include "Fixtures/DreamCityBaselineChain.h"
#include "Fixtures/DreamCityRoadFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLayoutBlockTests
{
	using namespace DreamCityTests;

	struct FBlocks
	{
		FDreamCityNetworkResult Network;
		FDreamCityBlocksResult Blocks;

		int32 Find(const FDreamCityId& Id) const
		{
			return Blocks.Blocks.IndexOfByPredicate([&Id](const FDreamCityBlock& Block) { return Block.Id == Id; });
		}
	};

	FBlocks BuildBlocks(FAutomationTestBase& Test, const TArray<FDreamCityRoad>& Roads)
	{
		FBlocks Result;
		Result.Network = DreamCity::BuildRoadNetwork(Roads, FDreamCityNetworkSettings());
		Test.TestTrue(TEXT("the network was built"), Result.Network.bCompleted);
		Result.Blocks = DreamCity::FindBlocks(Result.Network.Network);
		return Result;
	}

	FDreamCityId FaceOf(const TArray<FDreamCityId>& Parents, const int32 Ordinal = INDEX_NONE)
	{
		FDreamCityIdBuilder Builder(EDreamCityIdKind::Face);
		Builder.IdSet(Parents);
		if (Ordinal != INDEX_NONE)
		{
			Builder.Int(Ordinal);
		}
		return Builder.Build();
	}
}

namespace DreamCityLayoutBlockTests
{
	using namespace DreamCityTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLayoutTownBlocksTest, "DreamCity.Layout.Blocks.TheTownHasSixBlocksNamedByTheirFourStreets",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLayoutTownBlocksTest::RunTest(const FString& Parameters)
{
	const FBlocks Result = BuildBlocks(*this, TownRoads());
	TestEqual(TEXT("six blocks; the street ends past the grid enclose nothing"), Result.Blocks.Blocks.Num(), 6);
	for (int32 Row = 0; Row < 2; ++Row)
	{
		for (int32 Column = 0; Column < 3; ++Column)
		{
			const int32 Index = Result.Find(TownBlock(Column, Row));
			if (!TestTrue(FString::Printf(TEXT("block (%d, %d) is H(Face, {its four streets})"), Column, Row), Index != INDEX_NONE))
			{
				continue;
			}
			const FDreamCityBlock& Block = Result.Blocks.Blocks[Index];
			TestEqual(TEXT("four parent edges"), Block.Parents.Num(), 4);
			TestFalse(TEXT("not position-anchored"), Block.bPositionAnchored);
			TestTrue(TEXT("no spikes"), Block.Spikes.IsEmpty());
			TestEqual(TEXT("four sides"), Block.Sides.Num(), 4);
			TestEqual(TEXT("100 m square between centrelines"), Block.Area, 1.0e8, 1.0);
			TestEqual(TEXT("one part"), Block.Shape.Num(), 1);
			if (Block.Shape.Num() == 1)
			{
				TestTrue(TEXT("wound counter-clockwise"), SignedArea(Block.Shape[0].Outer.Points) > 0);
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLayoutDeadEndSpikeTest, "DreamCity.Layout.Blocks.ADeadEndIsASpikeAndNotPartOfTheBoundary",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLayoutDeadEndSpikeTest::RunTest(const FString& Parameters)
{
	TArray<FDreamCityRoad> Roads = TownRoads();
	Roads.Add(MakeRoad(TEXT("Lane"), { FVector2D(250, 0), FVector2D(250, 40) }, 6.0, 1.0));
	const FBlocks Result = BuildBlocks(*this, Roads);
	const int32 Index = Result.Find(TownBlock(2, 0));
	if (!TestTrue(TEXT("the block keeps its name"), Index != INDEX_NONE))
	{
		return false;
	}
	const FDreamCityBlock& Block = Result.Blocks.Blocks[Index];
	TestFalse(TEXT("the lane is not among its parent edges"), Block.Parents.Contains(ParentOf(TEXT("Lane"))));
	if (TestEqual(TEXT("the lane is its one spike"), Block.Spikes.Num(), 1))
	{
		TestEqual(TEXT("the spike is the lane"), Result.Network.Network.SubEdges[Block.Spikes[0]].Parent, ParentOf(TEXT("Lane")));
	}
	TestEqual(TEXT("H0's two pieces either side of the lane are both sides of the block"), Block.Sides.Num(), 5);
	TestEqual(TEXT("the area is the whole block's"), Block.Area, 1.0e8, 1.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLayoutLooseLoopTest, "DreamCity.Layout.Blocks.ALooseLoopIsAHoleOfItsBlockAndABlockOfItsOwn",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLayoutLooseLoopTest::RunTest(const FString& Parameters)
{
	// A ring road round a plaza in the middle of block (1, 1), touching no street.
	TArray<FDreamCityRoad> Roads = TownRoads();
	Roads.Add(MakeRoad(TEXT("Plaza"), { FVector2D(130, 130), FVector2D(170, 130), FVector2D(170, 170), FVector2D(130, 170) }, 8.0, 2.0, /*bClosed=*/true));
	const FBlocks Result = BuildBlocks(*this, Roads);

	const FDreamCityId Plaza = ParentOf(TEXT("Plaza"));
	const TArray<FDreamCityId> AroundParents = { ParentOf(TEXT("H1")), ParentOf(TEXT("H2")), ParentOf(TEXT("V1")), ParentOf(TEXT("V2")), Plaza };
	TestEqual(TEXT("the plain block (1, 1) is gone"), Result.Find(TownBlock(1, 1)), INDEX_NONE);
	const int32 Around = Result.Find(FaceOf(AroundParents));
	const int32 Inside = Result.Find(FaceOf({ Plaza }));
	if (!TestTrue(TEXT("the block round the plaza is named by its streets and the ring"), Around != INDEX_NONE)
		|| !TestTrue(TEXT("the plaza is a block named by the ring alone"), Inside != INDEX_NONE))
	{
		return false;
	}
	const FDreamCityBlock& Block = Result.Blocks.Blocks[Around];
	TestTrue(TEXT("the ring is a hole in it"), Block.Shape.Num() == 1 && Block.Shape[0].Holes.Num() == 1);
	TestEqual(TEXT("its area excludes the plaza"), Block.Area, 1.0e8 - 1.6e7, 1.0);
	TestEqual(TEXT("the plaza is 40 m square"), Result.Blocks.Blocks[Inside].Area, 1.6e7, 1.0);
	TestEqual(TEXT("the five blocks around it keep their names"), Result.Blocks.Blocks.Num(), 7);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLayoutBoundaryTest, "DreamCity.Layout.Blocks.TheBoundaryClosesBlocksAndNothingOutsideItIsOne",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLayoutBoundaryTest::RunTest(const FString& Parameters)
{
	// The town inside a boundary 10 m out from its outer streets on every side; the street ends cross it.
	TArray<FDreamCityRoad> Roads = TownRoads();
	Roads.Add(MakeBoundary(TEXT("Shore"), { FVector2D(-10, -10), FVector2D(310, -10), FVector2D(310, 210), FVector2D(-10, 210) }));
	const FBlocks Result = BuildBlocks(*this, Roads);
	const FDreamCityId Shore = ParentOf(TEXT("Shore"));

	int32 Edged = 0;
	for (const FDreamCityBlock& Block : Result.Blocks.Blocks)
	{
		TestTrue(TEXT("every block lies inside the boundary"), Block.Centroid.X > -1000 && Block.Centroid.X < 31000 && Block.Centroid.Y > -1000 && Block.Centroid.Y < 21000);
		Edged += Block.Parents.Contains(Shore) ? 1 : 0;
	}
	for (int32 Row = 0; Row < 2; ++Row)
	{
		for (int32 Column = 0; Column < 3; ++Column)
		{
			TestTrue(TEXT("the town's blocks keep their names"), Result.Find(TownBlock(Column, Row)) != INDEX_NONE);
		}
	}
	// Between the boundary and the outer streets: five pieces along the south, five along the north, two more
	// on each of the west and east sides.
	TestEqual(TEXT("fourteen blocks have the boundary as a parent edge"), Edged, 14);
	TestEqual(TEXT("and nothing else is a block"), Result.Blocks.Blocks.Num(), 20);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLayoutTiedBlocksTest, "DreamCity.Layout.Blocks.BlocksWithTheSameRoadsAreToldApartByTheirCorners",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLayoutTiedBlocksTest::RunTest(const FString& Parameters)
{
	// B zigzags across A four times: three lenses, each bounded by A and B alone, each turning at two crossings of its
	// own -- told apart by those, not by where they lie, so moving B's points, its crossings the same, names each as before.
	const auto Lenses = [this](const double Swing, const double Shift)
	{
		return BuildBlocks(*this, {
			MakeRoad(TEXT("A"), { FVector2D(0, 0), FVector2D(300, 0) }),
			MakeRoad(TEXT("B"), { FVector2D(20 + Shift, Swing), FVector2D(80 + Shift, -Swing), FVector2D(140 + Shift, Swing), FVector2D(200 + Shift, -Swing), FVector2D(260 + Shift, Swing) }),
		});
	};
	const FBlocks Result = Lenses(40, 0);
	const FBlocks Moved = Lenses(55, 12);
	const TArray<FDreamCityId> Pair = { ParentOf(TEXT("A")), ParentOf(TEXT("B")) };
	if (!TestEqual(TEXT("three lenses"), Result.Blocks.Blocks.Num(), 3) || !TestEqual(TEXT("three lenses, B moved"), Moved.Blocks.Blocks.Num(), 3))
	{
		return false;
	}
	const auto WestToEast = [](const FBlocks& Of)
	{
		TArray<const FDreamCityBlock*> ByX;
		for (const FDreamCityBlock& Block : Of.Blocks.Blocks)
		{
			ByX.Add(&Block);
		}
		ByX.Sort([](const FDreamCityBlock& A, const FDreamCityBlock& B) { return A.Centroid.X < B.Centroid.X; });
		return ByX;
	};
	const TArray<const FDreamCityBlock*> Before = WestToEast(Result);
	const TArray<const FDreamCityBlock*> After = WestToEast(Moved);
	TSet<FDreamCityId> Ids;
	for (int32 Index = 0; Index < Before.Num(); ++Index)
	{
		TestFalse(TEXT("not position-anchored"), Before[Index]->bPositionAnchored);
		TestEqual(TEXT("bounded by A and B"), Before[Index]->Parents, Pair[0] < Pair[1] ? Pair : TArray<FDreamCityId>{ Pair[1], Pair[0] });
		TestEqual(TEXT("no ordinal: H(Face, {A, B}, {its corners})"), Before[Index]->Ordinal, INDEX_NONE);
		Ids.Add(Before[Index]->Id);
		TestEqual(FString::Printf(TEXT("lens %d, west to east, keeps its identity as B moves"), Index), After[Index]->Id, Before[Index]->Id);
	}
	TestEqual(TEXT("each its own identity"), Ids.Num(), 3);
	TestFalse(TEXT("nothing is told apart by position"), Result.Blocks.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Code == TEXT("DCT5105"); }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLayoutTiedJunctionsTest, "DreamCity.Layout.Blocks.BlocksWithTheSameRoadsAndCornersAreToldApartByPosition",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLayoutTiedJunctionsTest::RunTest(const FString& Parameters)
{
	// A ring road cut in two by one road across it: two halves bounded by the ring and the road, turning at the same two
	// crossings -- only where they lie tells them apart.
	const FBlocks Result = BuildBlocks(*this, {
		MakeRoad(TEXT("Ring"), { FVector2D(-100, -100), FVector2D(100, -100), FVector2D(100, 100), FVector2D(-100, 100) }, 10.0, 2.0, true),
		MakeRoad(TEXT("Across"), { FVector2D(0, -100), FVector2D(0, 100) }),
	});
	if (!TestEqual(TEXT("two halves"), Result.Blocks.Blocks.Num(), 2))
	{
		return false;
	}
	for (const FDreamCityBlock& Block : Result.Blocks.Blocks)
	{
		TestTrue(TEXT("position-anchored"), Block.bPositionAnchored);
	}
	TestTrue(TEXT("the tie is reported"), Result.Blocks.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Code == TEXT("DCT5105"); }));
	const FDreamCityIdentityRecord* Record = Result.Blocks.Identities.FindByPredicate([&Result](const FDreamCityIdentityRecord& Candidate) { return Candidate.Id == Result.Blocks.Blocks[0].Id; });
	TestTrue(TEXT("and recorded as position-anchored"), Record && Record->bPositionAnchored);
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
