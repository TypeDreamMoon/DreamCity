// Copyright DreamMoon. All Rights Reserved.

// Roads on different levels. One that passes over another, across it or along it, fuses with nothing of it, forms no
// junction, cuts no block and shapes no street; one that comes down to a ground road at its end joins it there.

#include "DreamCityLayout.h"
#include "DreamCityRoadNetwork.h"
#include "Fixtures/DreamCityLayoutFixture.h"
#include "Fixtures/DreamCityRoadFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLevelNetworkTests
{
	using namespace DreamCityTests;

	/** How many diagnostics say roads meet badly: overlapping junctions, a face crossing itself, an acute approach, roads
	 *  left closer together than an operator asks, a bend that would cross. */
	int32 MeetingWarnings(const FDreamCityLayout& Layout)
	{
		int32 Count = 0;
		for (const FDreamCityDiagnostic& Diagnostic : Layout.Diagnostics)
		{
			for (const TCHAR* Code : { TEXT("DCT5201"), TEXT("DCT5202"), TEXT("DCT5203"), TEXT("DCT5207"), TEXT("DCT5401"), TEXT("DCT5403"), TEXT("DCT5404") })
			{
				Count += Diagnostic.Code == Code ? 1 : 0;
			}
		}
		return Count;
	}

	FDreamCityNetworkResult Build(FAutomationTestBase& Test, const TArray<FDreamCityRoad>& Roads)
	{
		FDreamCityNetworkSettings Settings;
		Settings.bRecordRecipes = true;
		FDreamCityNetworkResult Result = DreamCity::BuildRoadNetwork(Roads, Settings);
		Test.TestTrue(TEXT("the network was built"), Result.bCompleted);
		for (const FDreamCityDiagnostic& Diagnostic : Result.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(FString::Printf(TEXT("%s: %s"), *Diagnostic.Code, *Diagnostic.Message));
			}
		}
		return Result;
	}

	const FDreamCityNode* NodeNear(const FDreamCityNetwork& Network, const FVector2D& Metres, const int32 Layer, const double Tolerance = 50.0)
	{
		for (const FDreamCityNode& Node : Network.Nodes)
		{
			if (Node.Layer == Layer && FVector2D::Distance(FVector2D(Node.Position), Metres * 100.0) <= Tolerance)
			{
				return &Node;
			}
		}
		return nullptr;
	}

	int32 SubEdgesOf(const FDreamCityNetwork& Network, const FDreamCityId& Parent)
	{
		int32 Count = 0;
		for (const FDreamCitySubEdge& SubEdge : Network.SubEdges)
		{
			Count += SubEdge.Parent == Parent ? 1 : 0;
		}
		return Count;
	}

	const FDreamCitySubEdge* FirstSubEdgeOf(const FDreamCityNetwork& Network, const FDreamCityId& Parent)
	{
		return Network.SubEdges.FindByPredicate([&Parent](const FDreamCitySubEdge& SubEdge) { return SubEdge.Parent == Parent; });
	}

	/** A 24-sided ring of the given radius in metres, its last point its first again, as a hand draws a loop. */
	TArray<FVector> RingPoints(const double Radius, const double Height)
	{
		TArray<FVector> Points;
		for (int32 Step = 0; Step <= 24; ++Step)
		{
			const double Angle = Step * UE_DOUBLE_TWO_PI / 24.0;
			Points.Emplace(Radius * FMath::Cos(Angle), Radius * FMath::Sin(Angle), Height);
		}
		return Points;
	}
}

using namespace DreamCityTests;
using namespace DreamCityLevelNetworkTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLevelsOverTest, "DreamCity.Layout.Levels.ARoadOverAnotherAlongOrAcrossMeetsNothingOfIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLevelsOverTest::RunTest(const FString& Parameters)
{
	FDreamCityLayoutInput Input = TownInput();
	FDreamCityPipelineStep Apart;
	Apart.Op = EDreamCityPipelineOp::MinAngle;
	Apart.MinAngle = FMath::DegreesToRadians(12.0);
	FDreamCityPipelineStep Realign;
	Realign.Op = EDreamCityPipelineOp::Realign;
	Realign.MinAngle = FMath::DegreesToRadians(35.0);
	Realign.Reach = 2500.0;
	Input.Pipeline.Steps = { Apart, Realign };
	const FDreamCityLayout Before = RunLayout(*this, Input, /*bAllowErrors=*/true);

	// One runs along H1 exactly over it, one across the blocks and over the streets, and one over the ends of V0 and V3,
	// each on a level of its own, so that no two of them meet either.
	FDreamCityLayoutInput Raised = Input;
	Raised.Roads.Add(MakeRoad3D(TEXT("Along"), { FVector(-20, 100, 12), FVector(320, 100, 12) }, 16.0, 0.0, 1));
	Raised.Roads.Add(MakeRoad3D(TEXT("Across"), { FVector(150, -20, 9), FVector(160, 220, 9) }, 14.0, 0.0, 2));
	Raised.Roads.Add(MakeRoad3D(TEXT("Over"), { FVector(0, -20, 12), FVector(300, 220, 12) }, 14.0, 0.0, 3));
	const FDreamCityLayout After = RunLayout(*this, Raised, /*bAllowErrors=*/true);
	const FSurvival Survival = CompareLayouts(Before, After);

	TestEqual(TEXT("three new roads"), Survival.ParentEdges.Added.Num(), 3);
	TestTrue(FString::Printf(TEXT("no node of the ground went (%s)"), *Survival.Nodes.Describe()), Survival.Nodes.Removed.IsEmpty());
	TestEqual(TEXT("each raised road made its two ends and nothing more"), Survival.Nodes.Added.Num(), 6);
	for (const FDreamCityId& Added : Survival.Nodes.Added)
	{
		const FDreamCityNode& Node = After.Network.Nodes[After.Network.FindNode(Added)];
		TestTrue(TEXT("a new node is an end of a raised road"), Node.Layer > 0 && Node.Kind == EDreamCityNodeKind::End);
	}
	TestTrue(FString::Printf(TEXT("no sub-edge of the ground went (%s)"), *Survival.SubEdges.Describe()), Survival.SubEdges.Removed.IsEmpty() && Survival.SubEdges.Added.Num() == 3);
	TestTrue(FString::Printf(TEXT("no block was cut (%s)"), *Survival.Blocks.Describe()), Survival.Blocks.Unchanged());
	TestEqual(TEXT("nothing said of roads that meet badly that was not said before"), MeetingWarnings(After), MeetingWarnings(Before));

	// The ground's junctions and roads are shaped as they were.
	int32 Shaped = 0;
	for (int32 Node = 0; Node < Before.Network.Nodes.Num(); ++Node)
	{
		const int32 Same = After.Network.FindNode(Before.Network.Nodes[Node].Id);
		if (Same != INDEX_NONE && Before.Streets.Junctions.IsValidIndex(Node) && After.Streets.Junctions.IsValidIndex(Same))
		{
			TestTrue(TEXT("a junction of the ground keeps its face"), Before.Streets.Junctions[Node].Polygon == After.Streets.Junctions[Same].Polygon);
			TestEqual(TEXT("and its legs"), Before.Streets.Junctions[Node].Cuts.Num(), After.Streets.Junctions[Same].Cuts.Num());
			++Shaped;
		}
	}
	TestTrue(TEXT("junctions were compared"), Shaped > 10);
	for (int32 SubEdge = 0; SubEdge < Before.Network.SubEdges.Num(); ++SubEdge)
	{
		const int32 Same = After.Network.FindSubEdge(Before.Network.SubEdges[SubEdge].Id);
		if (Same != INDEX_NONE)
		{
			TestTrue(TEXT("a road of the ground keeps its carriageway"), Before.Streets.Roads[SubEdge].Carriageway.Left == After.Streets.Roads[Same].Carriageway.Left
				&& Before.Streets.Roads[SubEdge].Carriageway.Right == After.Streets.Roads[Same].Carriageway.Right);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLevelsRingTest, "DreamCity.Layout.Levels.ARingOverARingOfTheSameShapeMeetsNothingOfIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLevelsRingTest::RunTest(const FString& Parameters)
{
	// A loop drawn as a hand draws one, its last point its first, with an avenue through its start, and the same loop 12 m
	// above it with the same points: a rail on a ring road.
	FDreamCityLayoutInput Input;
	Input.City = TEXT("Ring");
	Input.Seed = 3;
	Input.bRecordRecipes = true;
	Input.Lots = TownLotRules();
	Input.Streets.Classes.Add(TEXT("Ring")).Rank = 4;
	Input.Streets.Classes.Add(TEXT("Avenue")).Rank = 3;
	Input.Streets.Classes.Add(TEXT("Rail")).Rank = 1;
	FDreamCityRoad Ring = MakeRoad3D(TEXT("Ring"), RingPoints(200.0, 0.0), 20.0, 5.0, 0);
	Ring.Class = TEXT("Ring");
	FDreamCityRoad Avenue = MakeRoad(TEXT("Avenue"), { FVector2D(60, 0), FVector2D(400, 0) }, 18.0, 4.0, false, 0, TEXT("Avenue"));
	Input.Roads = { Ring, Avenue };
	FDreamCityPipelineStep Apart;
	Apart.Op = EDreamCityPipelineOp::MinAngle;
	Apart.MinAngle = FMath::DegreesToRadians(12.0);
	FDreamCityPipelineStep Realign;
	Realign.Op = EDreamCityPipelineOp::Realign;
	Realign.MinAngle = FMath::DegreesToRadians(35.0);
	Realign.Reach = 2500.0;
	Input.Pipeline.Steps = { Apart, Realign };
	const FDreamCityLayout Before = RunLayout(*this, Input, /*bAllowErrors=*/true);

	FDreamCityLayoutInput Railed = Input;
	FDreamCityRoad Rail = MakeRoad3D(TEXT("Rail"), RingPoints(200.0, 12.0), 16.0, 0.0, 1);
	Rail.Class = TEXT("Rail");
	Railed.Roads.Add(Rail);
	const FDreamCityLayout After = RunLayout(*this, Railed, /*bAllowErrors=*/true);
	const FSurvival Survival = CompareLayouts(Before, After);

	TestTrue(FString::Printf(TEXT("nothing of the ground changed (%s; %s)"), *Survival.Nodes.Describe(), *Survival.SubEdges.Describe()),
		Survival.Nodes.Removed.IsEmpty() && Survival.SubEdges.Removed.IsEmpty());
	TestTrue(TEXT("the rail has the one node of its start and end, and its one road"), Survival.Nodes.Added.Num() == 1 && Survival.SubEdges.Added.Num() == 1);
	TestTrue(FString::Printf(TEXT("no block was cut (%s)"), *Survival.Blocks.Describe()), Survival.Blocks.Unchanged());
	TestEqual(TEXT("and nothing is said of roads that meet badly that was not said before"), MeetingWarnings(After), MeetingWarnings(Before));
	TestEqual(TEXT("the rail's start and end are one node on its own level"), After.Network.Nodes.FilterByPredicate([](const FDreamCityNode& Node) { return Node.Layer == 1; }).Num(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLevelsJoinTest, "DreamCity.Layout.Levels.ARoadJoinsTheGroundOnlyWhereItHasComeDownToIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLevelsJoinTest::RunTest(const FString& Parameters)
{
	const FDreamCityId G = ParentOf(TEXT("G"));
	const FDreamCityId R = ParentOf(TEXT("R"));
	const FDreamCityRoad Ground = MakeRoad(TEXT("G"), { FVector2D(0, 0), FVector2D(200, 0) });

	// A ramp that leaves the middle of G on the ground and climbs away: G is cut there, at a node of the ground that both
	// roads belong to, and the ramp's first point is that node.
	const FDreamCityRoad Ramp = MakeRoad3D(TEXT("R"), { FVector(100, 0, 0), FVector(160, 40, 3), FVector(300, 60, 10) }, 8.0, 0.0, 1);
	const FDreamCityNetworkResult Joined = Build(*this, { Ground, Ramp });
	const FDreamCityNetwork& Network = Joined.Network;
	const FDreamCityNode* Join = NodeNear(Network, FVector2D(100, 0), 0);
	if (TestNotNull(TEXT("the ramp's foot is a node of the ground"), Join))
	{
		TestEqual(TEXT("two roads meet there"), Join->Kind, EDreamCityNodeKind::Crossing);
		TestTrue(TEXT("G and the ramp"), Join->Parents.Num() == 2 && Join->Parents.Contains(G) && Join->Parents.Contains(R));
		TestTrue(TEXT("named as any crossing of the two"), Join->Id == FDreamCityIdBuilder(EDreamCityIdKind::Node).Id(G < R ? G : R).Id(G < R ? R : G).Int(0).Build());
		TestEqual(TEXT("at the height of G"), Join->Position.Z, 0.0, 0.01);
		TestEqual(TEXT("three roads leave it"), Join->Links.Num(), 3);
		TestEqual(TEXT("G is cut in two there"), SubEdgesOf(Network, G), 2);
		const FDreamCitySubEdge* Climb = FirstSubEdgeOf(Network, R);
		if (TestNotNull(TEXT("the ramp is one road"), Climb) && TestEqual(TEXT("whole"), SubEdgesOf(Network, R), 1))
		{
			TestEqual(TEXT("on its own level"), Climb->Layer, 1);
			TestTrue(TEXT("it starts at the node"), Network.Nodes[Climb->StartNode].Id == Join->Id);
			TestTrue(TEXT("and begins where the node is, at its height"), Climb->Points[0] == Join->Position);
			TestEqual(TEXT("it keeps the heights it climbs to"), Climb->Points.Last().Z, 1000.0, 0.01);
			const FDreamCityNode& Tip = Network.Nodes[Climb->EndNode];
			TestTrue(TEXT("its other end, in the air, is its own"), Tip.Layer == 1 && Tip.Kind == EDreamCityNodeKind::End);
		}
	}
	const FDreamCityNetworkResult Again = Build(*this, { Ground, Ramp });
	TestEqual(TEXT("the same roads give the same nodes"), Again.Network.Nodes.Num(), Network.Nodes.Num());
	for (int32 Index = 0; Index < Network.Nodes.Num() && Index < Again.Network.Nodes.Num(); ++Index)
	{
		TestTrue(TEXT("in the same order"), Network.Nodes[Index].Id == Again.Network.Nodes[Index].Id && Network.Nodes[Index].Position == Again.Network.Nodes[Index].Position);
	}

	// Five metres up, the same ramp has not come down to G, and joins nothing.
	const FDreamCityNetworkResult Hanging = Build(*this, { Ground, MakeRoad3D(TEXT("R"), { FVector(100, 0, 5), FVector(160, 40, 8), FVector(300, 60, 10) }, 8.0, 0.0, 1) });
	TestNull(TEXT("no node of the ground where it ends over G"), NodeNear(Hanging.Network, FVector2D(100, 0), 0));
	TestEqual(TEXT("G is whole"), SubEdgesOf(Hanging.Network, G), 1);
	TestNotNull(TEXT("the ramp's end is its own"), NodeNear(Hanging.Network, FVector2D(100, 0), 1));

	// A metre short of G in height it has; two metres, it has not.
	const FDreamCityNetworkResult CloseRoad = Build(*this, { Ground, MakeRoad3D(TEXT("R"), { FVector(100, 0, 0.9), FVector(160, 40, 3), FVector(300, 60, 10) }, 8.0, 0.0, 1) });
	TestNotNull(TEXT("within a metre of G's height it joins"), NodeNear(CloseRoad.Network, FVector2D(100, 0), 0));
	const FDreamCityNetworkResult HighRoad = Build(*this, { Ground, MakeRoad3D(TEXT("R"), { FVector(100, 0, 2), FVector(160, 40, 3), FVector(300, 60, 10) }, 8.0, 0.0, 1) });
	TestNull(TEXT("two metres above it does not"), NodeNear(HighRoad.Network, FVector2D(100, 0), 0));

	// Within the fuse tolerance of G in the plane it joins; beyond it, it does not.
	const FDreamCityNetworkResult NearRoad = Build(*this, { Ground, MakeRoad3D(TEXT("R"), { FVector(100, 0.45, 0), FVector(160, 40, 3), FVector(300, 60, 10) }, 8.0, 0.0, 1) });
	TestNotNull(TEXT("45 cm off G it joins"), NodeNear(NearRoad.Network, FVector2D(100, 0), 0));
	const FDreamCityNetworkResult FarRoad = Build(*this, { Ground, MakeRoad3D(TEXT("R"), { FVector(100, 0.8, 0), FVector(160, 40, 3), FVector(300, 60, 10) }, 8.0, 0.0, 1) });
	TestNull(TEXT("80 cm off it does not"), NodeNear(FarRoad.Network, FVector2D(100, 0), 0));

	// At G's own end it joins the end: one node of the two roads where G's end node was.
	const FDreamCityNetworkResult AtEnd = Build(*this, { Ground, MakeRoad3D(TEXT("R"), { FVector(200, 0, 0), FVector(260, 30, 6), FVector(400, 30, 10) }, 8.0, 0.0, 1) });
	const FDreamCityNode* End = NodeNear(AtEnd.Network, FVector2D(200, 0), 0);
	if (TestNotNull(TEXT("G's end is the ramp's foot"), End))
	{
		TestTrue(TEXT("of both roads"), End->Parents.Contains(G) && End->Parents.Contains(R));
		TestEqual(TEXT("G is still one road"), SubEdgesOf(AtEnd.Network, G), 1);
	}

	// A road that comes down at both ends, over a stretch of G, joins it at both.
	const FDreamCityNetworkResult Both = Build(*this, { Ground, MakeRoad3D(TEXT("R"), { FVector(50, 0, 0), FVector(70, 30, 8), FVector(130, 30, 8), FVector(150, 0, 0) }, 8.0, 0.0, 1) });
	TestNotNull(TEXT("at its start"), NodeNear(Both.Network, FVector2D(50, 0), 0));
	TestNotNull(TEXT("and its end"), NodeNear(Both.Network, FVector2D(150, 0), 0));
	TestEqual(TEXT("G is cut in three"), SubEdgesOf(Both.Network, G), 3);
	TestEqual(TEXT("the road between is one"), SubEdgesOf(Both.Network, R), 1);
	TestEqual(TEXT("the two nodes of G and R are told apart"), Both.Network.Nodes.FilterByPredicate([&G, &R](const FDreamCityNode& Node) { return Node.Parents.Contains(G) && Node.Parents.Contains(R); }).Num(), 2);

	// A loop never joins, and neither does a road that meets a road of its own level there.
	const FDreamCityNetworkResult Loop = Build(*this, { Ground, MakeRoad(TEXT("R"), { FVector2D(80, -20), FVector2D(120, -20), FVector2D(120, 20), FVector2D(80, 20) }, 8.0, 0.0, /*bClosed=*/true, 1) });
	TestEqual(TEXT("a loop crossing G meets none of it"), Loop.Network.Nodes.FilterByPredicate([](const FDreamCityNode& Node) { return Node.Layer == 0; }).Num(), 2);
	const FDreamCityNetworkResult Siblings = Build(*this, { Ground, MakeRoad3D(TEXT("R"), { FVector(100, 0, 0), FVector(160, 40, 3) }, 8.0, 0.0, 1), MakeRoad3D(TEXT("S"), { FVector(100, 0, 0), FVector(160, -40, 3) }, 8.0, 0.0, 1) });
	TestNull(TEXT("two roads of one level that part at a point over G fuse there, and not with G"), NodeNear(Siblings.Network, FVector2D(100, 0), 0));
	TestNotNull(TEXT("their node is theirs"), NodeNear(Siblings.Network, FVector2D(100, 0), 1));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLevelsJoinNearerTest, "DreamCity.Layout.Levels.ARoadJoinsAnyLevelNearerTheGroundOnItsSide",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLevelsJoinNearerTest::RunTest(const FString& Parameters)
{
	const FDreamCityId G = ParentOf(TEXT("G"));
	const FDreamCityId F = ParentOf(TEXT("F"));
	const FDreamCityId R = ParentOf(TEXT("R"));

	// A raised road 7 m up on level 1, over a ground road, and a ramp on level 2 that leaves its middle and comes down to the
	// ground road: the ramp's foot on F is a node of level 1, its other foot a node of the ground.
	const FDreamCityRoad Ground = MakeRoad(TEXT("G"), { FVector2D(0, -100), FVector2D(0, 100) });
	const FDreamCityRoad Freeway = MakeRoad3D(TEXT("F"), { FVector(-200, 0, 7), FVector(200, 0, 7) }, 20.0, 0.0, 1);
	const FDreamCityRoad Ramp = MakeRoad3D(TEXT("R"), { FVector(-120, 0, 7), FVector(-60, -30, 4), FVector(0, -60, 0) }, 8.0, 0.0, 2);
	const FDreamCityNetworkResult Joined = Build(*this, { Ground, Freeway, Ramp });
	const FDreamCityNetwork& Network = Joined.Network;
	const FDreamCityNode* OnFreeway = NodeNear(Network, FVector2D(-120, 0), 1);
	if (TestNotNull(TEXT("where the ramp leaves F is a node of F's level"), OnFreeway))
	{
		TestTrue(TEXT("of F and the ramp"), OnFreeway->Parents.Num() == 2 && OnFreeway->Parents.Contains(F) && OnFreeway->Parents.Contains(R));
		TestTrue(TEXT("named as any crossing of the two"), OnFreeway->Id == FDreamCityIdBuilder(EDreamCityIdKind::Node).Id(F < R ? F : R).Id(F < R ? R : F).Int(0).Build());
		TestEqual(TEXT("at F's height"), OnFreeway->Position.Z, 700.0, 0.01);
		TestEqual(TEXT("three roads leave it"), OnFreeway->Links.Num(), 3);
	}
	TestEqual(TEXT("F is cut in two there, and F and G never meet"), SubEdgesOf(Network, F), 2);
	TestNotNull(TEXT("its other foot is a node of the ground"), NodeNear(Network, FVector2D(0, -60), 0));
	TestEqual(TEXT("G is cut there"), SubEdgesOf(Network, G), 2);
	const FDreamCitySubEdge* Down = FirstSubEdgeOf(Network, R);
	if (TestNotNull(TEXT("the ramp is one road"), Down) && TestEqual(TEXT("whole"), SubEdgesOf(Network, R), 1))
	{
		TestEqual(TEXT("on its own level"), Down->Layer, 2);
		TestTrue(TEXT("from F's node to the ground's"), Network.Nodes[Down->StartNode].Layer == 1 && Network.Nodes[Down->EndNode].Layer == 0);
	}
	const FDreamCityNetworkResult Again = Build(*this, { Ground, Freeway, Ramp });
	bool bSame = Again.Network.Nodes.Num() == Network.Nodes.Num();
	for (int32 Index = 0; bSame && Index < Network.Nodes.Num(); ++Index)
	{
		bSame = Network.Nodes[Index].Id == Again.Network.Nodes[Index].Id && Network.Nodes[Index].Position == Again.Network.Nodes[Index].Position;
	}
	TestTrue(TEXT("the same roads give the same nodes"), bSame);

	// The other way round it does not: a road of level 1 that ends on a road of level 2 at its height has not come down onto
	// a level nearer the ground, and its end is its own.
	const FDreamCityNetworkResult Upward = Build(*this, { MakeRoad3D(TEXT("F"), { FVector(-200, 0, 7), FVector(200, 0, 7) }, 20.0, 0.0, 2),
		MakeRoad3D(TEXT("R"), { FVector(-120, 0, 7), FVector(-60, -30, 4), FVector(0, -60, 0) }, 8.0, 0.0, 1) });
	TestNull(TEXT("a road does not join a level further from the ground"), NodeNear(Upward.Network, FVector2D(-120, 0), 2));
	TestEqual(TEXT("and the road it ends on is whole"), SubEdgesOf(Upward.Network, F), 1);

	// Below the ground the same: a sunken road on level -2 comes up onto one on level -1, and a raised one never joins a sunken.
	const FDreamCityNetworkResult Sunken = Build(*this, { MakeRoad3D(TEXT("F"), { FVector(-200, 0, -8), FVector(200, 0, -8) }, 20.0, 0.0, -1),
		MakeRoad3D(TEXT("R"), { FVector(-120, 0, -8), FVector(-60, -30, -14), FVector(0, -60, -16) }, 8.0, 0.0, -2) });
	TestNotNull(TEXT("a deeper road joins a shallower one"), NodeNear(Sunken.Network, FVector2D(-120, 0), -1));
	const FDreamCityNetworkResult Across = Build(*this, { MakeRoad3D(TEXT("F"), { FVector(-200, 0, -1), FVector(200, 0, -1) }, 20.0, 0.0, -1),
		MakeRoad3D(TEXT("R"), { FVector(-120, 0, -1), FVector(-60, -30, 4), FVector(0, -60, 7) }, 8.0, 0.0, 2) });
	TestNull(TEXT("a raised road ending on a sunken one at its height joins nothing"), NodeNear(Across.Network, FVector2D(-120, 0), -1));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
