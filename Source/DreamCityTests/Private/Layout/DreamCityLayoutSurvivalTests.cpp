// Copyright DreamMoon. All Rights Reserved.

// The stable identity rules' judgment table, row by row: the town is laid out, edited the way a person would
// edit it, laid out again, and the identities that survive are compared with what the table says should.

#include "DreamCityLayout.h"
#include "DreamCityRandom.h"
#include "Fixtures/DreamCityLayoutFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLayoutSurvivalTests
{
	using namespace DreamCityTests;

	bool AllOf(const TArray<FDreamCityId>& Ids, TFunctionRef<bool(const FDreamCityId&)> Predicate)
	{
		for (const FDreamCityId& Id : Ids)
		{
			if (!Predicate(Id))
			{
				return false;
			}
		}
		return true;
	}

	void ExpectUnchanged(FAutomationTestBase& Test, const TCHAR* What, const FIdDiff& Diff)
	{
		Test.TestTrue(FString::Printf(TEXT("%s unchanged (%s)"), What, *Diff.Describe()), Diff.Unchanged());
	}

	const FDreamCityNode* NodeAt(const FDreamCityLayout& Layout, const FVector2D& Metres)
	{
		for (const FDreamCityNode& Node : Layout.Network.Nodes)
		{
			if (Node.Layer == 0 && FVector2D::Distance(FVector2D(Node.Position), Metres * 100.0) < 50.0)
			{
				return &Node;
			}
		}
		return nullptr;
	}
}

namespace DreamCityLayoutSurvivalTests
{
	using namespace DreamCityTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySurvivalDragTest, "DreamCity.Layout.Survival.DraggingAControlPointKeepsEveryIdentity",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySurvivalDragTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayoutInput Input = TownInput();
	const FDreamCityLayout Before = RunLayout(*this, Input);

	// V1's bend, where it crosses H1, nudged 40 cm east: every crossing stays a crossing.
	{
		FDreamCityLayoutInput Nudged = Input;
		FindRoad(Nudged, TEXT("V1"))->Points[1].X += 40.0;
		const FDreamCityLayout After = RunLayout(*this, Nudged);
		const FSurvival Survival = CompareLayouts(Before, After);
		ExpectUnchanged(*this, TEXT("parent edges"), Survival.ParentEdges);
		ExpectUnchanged(*this, TEXT("nodes"), Survival.Nodes);
		ExpectUnchanged(*this, TEXT("sub-edges"), Survival.SubEdges);
		ExpectUnchanged(*this, TEXT("blocks"), Survival.Blocks);
		ExpectUnchanged(*this, TEXT("lots"), Survival.Lots);
	}

	// Dragged 6 m: the crossings and blocks still keep their names. A street whose frontage grew or shrank may
	// gain or lose a lot, and then only at the end of its ordinals; every other lot keeps its name.
	{
		FDreamCityLayoutInput Dragged = Input;
		FindRoad(Dragged, TEXT("V1"))->Points[1].X += 600.0;
		const FDreamCityLayout After = RunLayout(*this, Dragged);
		const FSurvival Survival = CompareLayouts(Before, After);
		ExpectUnchanged(*this, TEXT("parent edges after a long drag"), Survival.ParentEdges);
		ExpectUnchanged(*this, TEXT("nodes after a long drag"), Survival.Nodes);
		ExpectUnchanged(*this, TEXT("sub-edges after a long drag"), Survival.SubEdges);
		ExpectUnchanged(*this, TEXT("blocks after a long drag"), Survival.Blocks);
		FString Why;
		TestTrue(FString::Printf(TEXT("only lots at the end of a street's ordinals change (%s): %s"), *Survival.Lots.Describe(), *Why), OnlyTrailingLotsDiffer(Before, After, Why));
		AddInfo(FString::Printf(TEXT("A 6 m drag: lots %s."), *Survival.Lots.Describe()));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySurvivalExtraCrossingTest, "DreamCity.Layout.Survival.AnExtraCrossingChangesOnlyWhatItTouches",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySurvivalExtraCrossingTest::RunTest(const FString& Parameters)
{
	// S comes up across H0 at x = 150 and stops inside block (1, 0); bent back, it crosses H0 a second time, 30 m on,
	// far enough for the two junctions to keep apart.
	FDreamCityLayoutInput Input = TownInput();
	Input.Roads.Add(MakeRoad(TEXT("S"), { FVector2D(150, -60), FVector2D(150, 60) }, 8.0, 2.0));
	const FDreamCityLayout Before = RunLayout(*this, Input);
	*FindRoad(Input, TEXT("S")) = MakeRoad(TEXT("S"), { FVector2D(150, -60), FVector2D(150, 60), FVector2D(180, 60), FVector2D(180, -30) }, 8.0, 2.0);
	const FDreamCityLayout After = RunLayout(*this, Input);
	const FSurvival Survival = CompareLayouts(Before, After);

	const FDreamCityId H0 = ParentOf(TEXT("H0"));
	const FDreamCityId S = ParentOf(TEXT("S"));
	ExpectUnchanged(*this, TEXT("parent edges"), Survival.ParentEdges);
	TestTrue(FString::Printf(TEXT("one new node, none lost (%s)"), *Survival.Nodes.Describe()), Survival.Nodes.Removed.IsEmpty() && Survival.Nodes.Added.Num() == 1);
	const FDreamCityNode* Second = NodeAt(After, FVector2D(180, 0));
	if (TestNotNull(TEXT("the new crossing"), Second))
	{
		TestTrue(TEXT("it is the new node, H(Node, H0, S, 1)"), Survival.Nodes.Added.Contains(Second->Id)
			&& Second->Id == FDreamCityIdBuilder(EDreamCityIdKind::Node).Id(H0 < S ? H0 : S).Id(H0 < S ? S : H0).Int(1).Build());
	}
	const auto OnTouchedRoads = [&](const FDreamCityLayout& Layout)
	{
		return [&Layout, &H0, &S](const FDreamCityId& Id)
		{
			const FDreamCitySubEdge& SubEdge = Layout.Network.SubEdges[Layout.Network.FindSubEdge(Id)];
			return SubEdge.Parent == H0 || SubEdge.Parent == S;
		};
	};
	TestTrue(FString::Printf(TEXT("only sub-edges of H0 and S change (%s)"), *Survival.SubEdges.Describe()),
		AllOf(Survival.SubEdges.Removed, OnTouchedRoads(Before)) && AllOf(Survival.SubEdges.Added, OnTouchedRoads(After)));
	TestEqual(TEXT("H0's piece east of S and S's end piece are cut"), Survival.SubEdges.Removed.Num(), 2);

	const FDreamCityId Crossed = TownBlock(1, 0);
	TestTrue(FString::Printf(TEXT("only the crossed block goes, split in two (%s)"), *Survival.Blocks.Describe()),
		Survival.Blocks.Removed.Num() == 1 && Survival.Blocks.Removed[0] == Crossed && Survival.Blocks.Added.Num() == 2);
	const TArray<FDreamCityId> CrossedLots = LotsOfBlock(Before, Crossed);
	TestTrue(FString::Printf(TEXT("only the crossed block's lots go (%s)"), *Survival.Lots.Describe()),
		AllOf(Survival.Lots.Removed, [&CrossedLots](const FDreamCityId& Id) { return CrossedLots.Contains(Id); }));
	TestTrue(TEXT("and only the new blocks have new lots"), AllOf(Survival.Lots.Added, [&](const FDreamCityId& Id)
	{
		return Survival.Blocks.Added.Contains(After.Lots[After.FindLot(Id)].Face);
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySurvivalDeadEndTest, "DreamCity.Layout.Survival.ADeadEndAddedToABlocksEdgeKeepsTheBlockAndItsLots",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySurvivalDeadEndTest::RunTest(const FString& Parameters)
{
	FDreamCityLayoutInput Input = TownInput();
	const FDreamCityLayout Before = RunLayout(*this, Input);
	Input.Roads.Add(MakeRoad(TEXT("Lane"), { FVector2D(250, 0), FVector2D(250, 40) }, 6.0, 1.0));
	const FDreamCityLayout After = RunLayout(*this, Input);
	const FSurvival Survival = CompareLayouts(Before, After);

	TestTrue(TEXT("one new parent edge, the lane"), Survival.ParentEdges.Removed.IsEmpty() && Survival.ParentEdges.Added.Num() == 1
		&& Survival.ParentEdges.Added[0] == ParentOf(TEXT("Lane")));
	TestTrue(FString::Printf(TEXT("two new nodes, where the lane joins and where it ends (%s)"), *Survival.Nodes.Describe()),
		Survival.Nodes.Removed.IsEmpty() && Survival.Nodes.Added.Num() == 2);
	TestTrue(FString::Printf(TEXT("H0's piece under the lane is cut in two, and the lane is one (%s)"), *Survival.SubEdges.Describe()),
		Survival.SubEdges.Removed.Num() == 1 && Survival.SubEdges.Added.Num() == 3);
	ExpectUnchanged(*this, TEXT("blocks"), Survival.Blocks);
	ExpectUnchanged(*this, TEXT("lots"), Survival.Lots);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySurvivalThroughTest, "DreamCity.Layout.Survival.ARoadThroughABlockMakesTwoNewBlocks",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySurvivalThroughTest::RunTest(const FString& Parameters)
{
	// X crosses block (2, 0) from H0 to H1 and stops 20 m into block (2, 1).
	FDreamCityLayoutInput Input = TownInput();
	const FDreamCityLayout Before = RunLayout(*this, Input);
	Input.Roads.Add(MakeRoad(TEXT("X"), { FVector2D(250, -20), FVector2D(250, 120) }, 8.0, 2.0));
	const FDreamCityLayout After = RunLayout(*this, Input);
	const FSurvival Survival = CompareLayouts(Before, After);

	const FDreamCityId Crossed = TownBlock(2, 0);
	TestTrue(FString::Printf(TEXT("the crossed block is replaced by two (%s)"), *Survival.Blocks.Describe()),
		Survival.Blocks.Removed.Num() == 1 && Survival.Blocks.Removed[0] == Crossed && Survival.Blocks.Added.Num() == 2);
	TestTrue(TEXT("the block X stops in keeps its name"), After.FindBlock(TownBlock(2, 1)) != INDEX_NONE);
	const TArray<FDreamCityId> CrossedLots = LotsOfBlock(Before, Crossed);
	TArray<FDreamCityId> Removed = Survival.Lots.Removed;
	TArray<FDreamCityId> Expected = CrossedLots;
	Removed.Sort();
	Expected.Sort();
	TestEqual(FString::Printf(TEXT("the crossed block's lots, and only they, are gone (%s)"), *Survival.Lots.Describe()), Removed, Expected);
	TestTrue(TEXT("new lots are in the new blocks only"), AllOf(Survival.Lots.Added, [&](const FDreamCityId& Id)
	{
		return Survival.Blocks.Added.Contains(After.Lots[After.FindLot(Id)].Face);
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySurvivalExtendTest, "DreamCity.Layout.Survival.ExtendingARoadIntoAJunctionChangesThatNodeOnly",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySurvivalExtendTest::RunTest(const FString& Parameters)
{
	// R comes in from the south-east and stops 14 m short of the crossing of H0 and V3; then it is extended into it.
	FDreamCityLayoutInput Input = TownInput();
	Input.Roads.Add(MakeRoad(TEXT("R"), { FVector2D(360, -60), FVector2D(310, -10) }, 8.0, 2.0));
	const FDreamCityLayout Before = RunLayout(*this, Input);
	FindRoad(Input, TEXT("R"))->Points[1] = FVector(30000.0, 0.0, 0.0);
	const FDreamCityLayout After = RunLayout(*this, Input);
	const FSurvival Survival = CompareLayouts(Before, After);

	const FDreamCityNode* Old = NodeAt(Before, FVector2D(300, 0));
	const FDreamCityNode* New = NodeAt(After, FVector2D(300, 0));
	if (!TestNotNull(TEXT("the crossing before"), Old) || !TestNotNull(TEXT("the junction after"), New))
	{
		return false;
	}
	const FDreamCityId REnd = FDreamCityIdBuilder(EDreamCityIdKind::Node).Id(ParentOf(TEXT("R"))).Text(TEXT("end")).Build();
	TArray<FDreamCityId> Removed = Survival.Nodes.Removed;
	TArray<FDreamCityId> Expected = { Old->Id, REnd };
	Removed.Sort();
	Expected.Sort();
	TestEqual(FString::Printf(TEXT("the junction is renamed, and R's loose end goes (%s)"), *Survival.Nodes.Describe()), Removed, Expected);
	TestTrue(TEXT("the one new node is the junction, named by its three roads"), Survival.Nodes.Added.Num() == 1 && Survival.Nodes.Added[0] == New->Id
		&& New->Id == FDreamCityIdBuilder(EDreamCityIdKind::Node).IdSet({ ParentOf(TEXT("H0")), ParentOf(TEXT("V3")), ParentOf(TEXT("R")) }).Build());
	TestTrue(TEXT("only sub-edges touching the junction change"), AllOf(Survival.SubEdges.Added, [&After, New](const FDreamCityId& Id)
	{
		const FDreamCitySubEdge& SubEdge = After.Network.SubEdges[After.Network.FindSubEdge(Id)];
		return After.Network.Nodes[SubEdge.StartNode].Id == New->Id || After.Network.Nodes[SubEdge.EndNode].Id == New->Id;
	}));
	ExpectUnchanged(*this, TEXT("blocks"), Survival.Blocks);
	ExpectUnchanged(*this, TEXT("lots"), Survival.Lots);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySurvivalValuesTest, "DreamCity.Layout.Survival.JitterHeightsAndTheSeedChangeNoIdentity",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySurvivalValuesTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayoutInput Input = TownInput();
	const FDreamCityLayout Before = RunLayout(*this, Input);

	// Jitter: every point moved by up to 30 cm, as a fill's jitter value would.
	{
		FDreamCityLayoutInput Jittered = Input;
		FDreamCityRandom Random(0x5eed);
		for (FDreamCityRoad& Road : Jittered.Roads)
		{
			for (FVector& Point : Road.Points)
			{
				Point.X += Random.Range(-30.0, 30.0);
				Point.Y += Random.Range(-30.0, 30.0);
			}
		}
		const FDreamCityLayout After = RunLayout(*this, Jittered);
		const FSurvival Survival = CompareLayouts(Before, After);
		ExpectUnchanged(*this, TEXT("jittered parent edges"), Survival.ParentEdges);
		ExpectUnchanged(*this, TEXT("jittered nodes"), Survival.Nodes);
		ExpectUnchanged(*this, TEXT("jittered sub-edges"), Survival.SubEdges);
		ExpectUnchanged(*this, TEXT("jittered blocks"), Survival.Blocks);
		FString Why;
		TestTrue(FString::Printf(TEXT("jittered lots change at most at the end of a street (%s): %s"), *Survival.Lots.Describe(), *Why), OnlyTrailingLotsDiffer(Before, After, Why));
		AddInfo(FString::Printf(TEXT("Jitter: lots %s."), *Survival.Lots.Describe()));
	}

	// Heights: the town on a slope with a hump.
	{
		FDreamCityLayoutInput Sloped = Input;
		for (FDreamCityRoad& Road : Sloped.Roads)
		{
			for (FVector& Point : Road.Points)
			{
				Point.Z = 0.02 * Point.X + 400.0 * FMath::Sin(Point.Y / 5000.0);
			}
		}
		const FDreamCityLayout After = RunLayout(*this, Sloped);
		const FSurvival Survival = CompareLayouts(Before, After);
		ExpectUnchanged(*this, TEXT("sloped parent edges"), Survival.ParentEdges);
		ExpectUnchanged(*this, TEXT("sloped nodes"), Survival.Nodes);
		ExpectUnchanged(*this, TEXT("sloped sub-edges"), Survival.SubEdges);
		ExpectUnchanged(*this, TEXT("sloped blocks"), Survival.Blocks);
		ExpectUnchanged(*this, TEXT("sloped lots"), Survival.Lots);
		TestTrue(TEXT("and the heights are there"), After.Network.Nodes.ContainsByPredicate([](const FDreamCityNode& Node) { return FMath::Abs(Node.Position.Z) > 10.0; }));
	}

	// The seed: a new one changes the buildings' seeds and nothing else.
	{
		FDreamCityLayoutInput Reseeded = Input;
		Reseeded.Seed = Input.Seed + 1;
		const FDreamCityLayout After = RunLayout(*this, Reseeded);
		const FSurvival Survival = CompareLayouts(Before, After);
		ExpectUnchanged(*this, TEXT("reseeded nodes"), Survival.Nodes);
		ExpectUnchanged(*this, TEXT("reseeded sub-edges"), Survival.SubEdges);
		ExpectUnchanged(*this, TEXT("reseeded blocks"), Survival.Blocks);
		ExpectUnchanged(*this, TEXT("reseeded lots"), Survival.Lots);
		int32 SameGeometry = 0;
		int32 NewSeeds = 0;
		for (const FDreamCityLot& Lot : After.Lots)
		{
			const int32 Index = Before.FindLot(Lot.Id);
			if (Index == INDEX_NONE)
			{
				continue;
			}
			SameGeometry += Lot.Polygon == Before.Lots[Index].Polygon ? 1 : 0;
			NewSeeds += Lot.Seed != Before.Lots[Index].Seed ? 1 : 0;
		}
		TestEqual(TEXT("every lot keeps its footprint to the bit"), SameGeometry, After.Lots.Num());
		TestEqual(TEXT("every building gets a new seed"), NewSeeds, After.Lots.Num());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySurvivalCopyTest, "DreamCity.Layout.Survival.ACopiedRoadGetsANewSourceAndAnUncopiedSourceCollides",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySurvivalCopyTest::RunTest(const FString& Parameters)
{
	FDreamCityLayoutInput Input = TownInput();
	const FDreamCityLayout Before = RunLayout(*this, Input);

	// H1 pasted 50 m north with a new source, as the editor gives a copy.
	FDreamCityRoad Copy = *FindRoad(Input, TEXT("H1"));
	for (FVector& Point : Copy.Points)
	{
		Point.Y += 5000.0;
	}
	{
		FDreamCityLayoutInput Pasted = Input;
		FDreamCityRoad Fresh = Copy;
		Fresh.Source = NameGuid(TEXT("H1 copy"));
		Pasted.Roads.Add(Fresh);
		const FDreamCityLayout After = RunLayout(*this, Pasted);
		const FSurvival Survival = CompareLayouts(Before, After);
		TestTrue(TEXT("the original keeps its parent edge, the copy has its own"), Survival.ParentEdges.Removed.IsEmpty() && Survival.ParentEdges.Added.Num() == 1
			&& Survival.ParentEdges.Added[0] == ParentOf(TEXT("H1 copy")));
		TestFalse(TEXT("nothing collides"), After.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Code == TEXT("DCT5103"); }));
		TestTrue(FString::Printf(TEXT("the copy splits the three northern blocks and leaves the southern ones (%s)"), *Survival.Blocks.Describe()),
			Survival.Blocks.Removed.Num() == 3 && Survival.Blocks.Added.Num() == 6
			&& Survival.Blocks.Kept.Contains(TownBlock(0, 0)) && Survival.Blocks.Kept.Contains(TownBlock(1, 0)) && Survival.Blocks.Kept.Contains(TownBlock(2, 0)));
		TestTrue(TEXT("the southern blocks keep their lots"), AllOf(Survival.Lots.Removed, [&Before](const FDreamCityId& Id)
		{
			const FDreamCityId& Face = Before.Lots[Before.FindLot(Id)].Face;
			return Face != TownBlock(0, 0) && Face != TownBlock(1, 0) && Face != TownBlock(2, 0);
		}));
	}

	// The same copy still carrying H1's source, as a copy made around the editor's reissue would.
	{
		FDreamCityLayoutInput Duplicated = Input;
		Duplicated.Roads.Add(Copy);
		const FDreamCityLayout After = RunLayout(*this, Duplicated, /*bAllowErrors=*/true);
		const FDreamCityDiagnostic* Collision = After.Diagnostics.FindByPredicate([](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Code == TEXT("DCT5103"); });
		if (TestNotNull(TEXT("two roads with one source are an error"), Collision))
		{
			TestEqual(TEXT("an error"), Collision->Severity, EDreamCityDiagnosticSeverity::Error);
		}
		TestTrue(TEXT("naming the shared parent edge"), After.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic)
		{
			return Diagnostic.Code == TEXT("DCT5103") && Diagnostic.Ids.Contains(ParentOf(TEXT("H1")));
		}));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySurvivalElevateTest, "DreamCity.Layout.Survival.AGroundRoadMadeElevatedMergesTheBlocksItSeparated",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySurvivalElevateTest::RunTest(const FString& Parameters)
{
	FDreamCityLayoutInput Input = TownInput();
	const FDreamCityLayout Before = RunLayout(*this, Input);
	FDreamCityRoad& V1 = *FindRoad(Input, TEXT("V1"));
	V1.Layer = 1;
	for (FVector& Point : V1.Points)
	{
		Point.Z = 900.0;
	}
	const FDreamCityLayout After = RunLayout(*this, Input);
	const FSurvival Survival = CompareLayouts(Before, After);

	ExpectUnchanged(*this, TEXT("parent edges: the layer is a value"), Survival.ParentEdges);
	TestTrue(FString::Printf(TEXT("V1's three level crossings go, its ends stay (%s)"), *Survival.Nodes.Describe()),
		Survival.Nodes.Removed.Num() == 3 && Survival.Nodes.Added.IsEmpty());
	TArray<FDreamCityId> Removed = Survival.Blocks.Removed;
	TArray<FDreamCityId> Expected = { TownBlock(0, 0), TownBlock(1, 0), TownBlock(0, 1), TownBlock(1, 1) };
	Removed.Sort();
	Expected.Sort();
	TestEqual(FString::Printf(TEXT("the four blocks V1 separated go (%s)"), *Survival.Blocks.Describe()), Removed, Expected);
	TestEqual(TEXT("merged into two"), Survival.Blocks.Added.Num(), 2);
	TestTrue(TEXT("the blocks V1 did not touch keep their names"), After.FindBlock(TownBlock(2, 0)) != INDEX_NONE && After.FindBlock(TownBlock(2, 1)) != INDEX_NONE);
	int32 Under = 0;
	for (const FDreamCityLot& Lot : After.Lots)
	{
		Under += ClosestApproachToDecks(After, Lot) < 295.0 ? 1 : 0;
	}
	TestEqual(TEXT("no lot stands under V1: the ground under it is kept open"), Under, 0);
	TestTrue(TEXT("while lots stand beside it"), After.Lots.Num() > 20);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySurvivalViaductTest, "DreamCity.Layout.Survival.AViaductOverTheGroundChangesNoGroundIdentity",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySurvivalViaductTest::RunTest(const FString& Parameters)
{
	FDreamCityLayoutInput Input = TownInput();
	const FDreamCityLayout Before = RunLayout(*this, Input);
	Input.Roads.Add(MakeRoad3D(TEXT("Viaduct"), { FVector(150, -40, 8), FVector(160, 240, 8) }, 14.0, 0.0, 1));
	const FDreamCityLayout After = RunLayout(*this, Input);
	const FSurvival Survival = CompareLayouts(Before, After);
	const FDreamCityId Viaduct = ParentOf(TEXT("Viaduct"));

	TestTrue(TEXT("one new parent edge"), Survival.ParentEdges.Added.Num() == 1 && Survival.ParentEdges.Removed.IsEmpty());
	TestTrue(FString::Printf(TEXT("the viaduct's two ends are the only new nodes (%s)"), *Survival.Nodes.Describe()), Survival.Nodes.Removed.IsEmpty()
		&& Survival.Nodes.Added.Num() == 2 && AllOf(Survival.Nodes.Added, [&After](const FDreamCityId& Id) { return After.Network.Nodes[After.Network.FindNode(Id)].Layer == 1; }));
	TestTrue(FString::Printf(TEXT("its one sub-edge is the only new one (%s)"), *Survival.SubEdges.Describe()), Survival.SubEdges.Removed.IsEmpty() && Survival.SubEdges.Added.Num() == 1);
	ExpectUnchanged(*this, TEXT("blocks"), Survival.Blocks);

	// The ground under the viaduct is kept open, its deck and three metres either side of it: lots keep their identities and
	// lose what lies there, those wholly under it are gone, and no lot away from it moves.
	TestTrue(FString::Printf(TEXT("no lot is new (%s)"), *Survival.Lots.Describe()), Survival.Lots.Added.IsEmpty());
	for (const FDreamCityId& Gone : Survival.Lots.Removed)
	{
		TestTrue(TEXT("a lot that went lay under the viaduct"), ClosestApproachToDecks(After, Before.Lots[Before.FindLot(Gone)]) < 300.0);
	}
	int32 Cut = 0;
	int32 Under = 0;
	for (const FDreamCityLot& Lot : After.Lots)
	{
		const FDreamCityLot& Old = Before.Lots[Before.FindLot(Lot.Id)];
		const double Approach = ClosestApproachToDecks(After, Old);
		Under += ClosestApproachToDecks(After, Lot) < 295.0 ? 1 : 0;
		Cut += Lot.Polygon != Old.Polygon ? 1 : 0;
		if (Approach > 2000.0)
		{
			TestTrue(TEXT("lots away from the viaduct keep their footprints"), Lot.Polygon == Old.Polygon);
		}
		TestFalse(TEXT("no lot had a clearance before"), Old.Values.Contains(DreamCity::LotValues::Clearance));
		TestFalse(TEXT("nor has any now: none stands under the deck"), Lot.Values.Contains(DreamCity::LotValues::Clearance));
	}
	TestEqual(TEXT("no lot stands under the viaduct"), Under, 0);
	TestTrue(FString::Printf(TEXT("the lots it crossed were cut back (%d)"), Cut), Cut >= 3);
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
