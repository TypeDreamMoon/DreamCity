// Copyright DreamMoon. All Rights Reserved.

// The network's pipeline, each operator on a small network drawn for it inside a square of roads drawn by hand: what
// it removes or moves is what it says, every sub-edge and node that stays keeps its identity, and the roads drawn by
// hand keep every point. What an operator cannot do is reported; the same network refines to the same result to the
// bit; and a layout with a pipeline keeps no identity of what it left out.

#include "Algo/Reverse.h"
#include "DreamCityCity.h"
#include "DreamCityDctCompiler.h"
#include "DreamCityFills.h"
#include "DreamCityLayout.h"
#include "DreamCityPipeline.h"
#include "DreamCityRoadNetwork.h"
#include "Fixtures/DreamCityLayoutFixture.h"
#include "Fixtures/DreamCityRoadFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityPipelineTests
{
	using namespace DreamCityTests;

	FDreamCityId LaidRoadId(const FStringView Name)
	{
		return FDreamCityIdBuilder(EDreamCityIdKind::Edge).Text(TEXT("laid")).Text(Name).Build();
	}

	/** A road as a fill lays it: no source, the identity the fill gave it. Points in metres. */
	FDreamCityRoad LaidRoad(const FStringView Name, const TConstArrayView<FVector2D> Metres, const FName Class = TEXT("Local"))
	{
		FDreamCityRoad Road = MakeRoad(Name, Metres, 8.0, 2.0, false, 0, Class);
		Road.Source = FGuid();
		Road.ParentEdge = LaidRoadId(Name);
		return Road;
	}

	/** Four roads drawn by hand round a 200 m square, each running 20 m past the corners. */
	TArray<FDreamCityRoad> SquareOfAvenues()
	{
		return {
			MakeRoad(TEXT("South"), { FVector2D(-20, 0), FVector2D(220, 0) }, 12.0, 2.0, false, 0, TEXT("Avenue")),
			MakeRoad(TEXT("North"), { FVector2D(-20, 200), FVector2D(220, 200) }, 12.0, 2.0, false, 0, TEXT("Avenue")),
			MakeRoad(TEXT("West"), { FVector2D(0, -20), FVector2D(0, 220) }, 12.0, 2.0, false, 0, TEXT("Avenue")),
			MakeRoad(TEXT("East"), { FVector2D(200, -20), FVector2D(200, 220) }, 12.0, 2.0, false, 0, TEXT("Avenue")),
		};
	}

	FDreamCityStreetSettings StreetClasses()
	{
		FDreamCityStreetSettings Settings;
		Settings.Classes.Add(TEXT("Avenue")).Rank = 3;
		Settings.Classes.Add(TEXT("Collector")).Rank = 2;
		Settings.Classes.Add(TEXT("Local")).Rank = 1;
		return Settings;
	}

	FDreamCityNetwork NetworkOfRoads(FAutomationTestBase& Test, const TArray<FDreamCityRoad>& Roads)
	{
		FDreamCityNetworkResult Result = DreamCity::BuildRoadNetwork(Roads, FDreamCityNetworkSettings());
		Test.TestTrue(TEXT("the network was built"), Result.bCompleted);
		for (const FDreamCityDiagnostic& Diagnostic : Result.Diagnostics)
		{
			Test.AddError(FString::Printf(TEXT("%s: %s"), *Diagnostic.Code, *Diagnostic.Message));
		}
		return MoveTemp(Result.Network);
	}

	FDreamCityPipeline OneStep(const FDreamCityPipelineStep& Step)
	{
		FDreamCityPipeline Pipeline;
		Pipeline.Steps.Add(Step);
		return Pipeline;
	}

	bool HasParentEdge(const FDreamCityNetwork& Network, const FDreamCityId& Parent)
	{
		return Network.SubEdges.ContainsByPredicate([&Parent](const FDreamCitySubEdge& Edge) { return Edge.Parent == Parent; });
	}

	/** The laid roads, by name, that the refined network no longer has any of. */
	TArray<FString> LaidGone(const FDreamCityNetwork& Network, const TArray<FDreamCityRoad>& Roads)
	{
		TArray<FString> Out;
		for (const FDreamCityRoad& Road : Roads)
		{
			if (Road.ParentEdge.IsValid() && !HasParentEdge(Network, Road.ParentEdge))
			{
				for (const TCHAR* Name : { TEXT("Through"), TEXT("Stub"), TEXT("Long"), TEXT("Stem"), TEXT("BranchA"), TEXT("BranchB"), TEXT("L1"), TEXT("L2"), TEXT("L3"),
					TEXT("Shallow"), TEXT("Steep"), TEXT("SouthStreet"), TEXT("NorthStreet"), TEXT("S100"), TEXT("N100"), TEXT("S120"), TEXT("N120"), TEXT("Bendable"), TEXT("Square"),
					TEXT("Chain1"), TEXT("Chain2"), TEXT("Nub"), TEXT("Cul"), TEXT("Converging"), TEXT("Beside"), TEXT("Way"), TEXT("Street") })
				{
					if (LaidRoadId(Name) == Road.ParentEdge)
					{
						Out.Add(Name);
					}
				}
			}
		}
		Out.Sort();
		return Out;
	}

	/**
	 * Every sub-edge and node the refined network has, the network had, under the same identity; every sub-edge of a
	 * road drawn by hand is still there -- unless bHand, with every point where it was, and so is every node such a road
	 * reaches.
	 */
	void CheckKept(FAutomationTestBase& Test, const FDreamCityNetwork& Before, const FDreamCityNetwork& After, const bool bHand = false)
	{
		bool bSubEdges = true;
		for (const FDreamCitySubEdge& Edge : After.SubEdges)
		{
			bSubEdges &= Before.FindSubEdge(Edge.Id) != INDEX_NONE;
		}
		bool bNodes = true;
		for (const FDreamCityNode& Node : After.Nodes)
		{
			bNodes &= Before.FindNode(Node.Id) != INDEX_NONE;
		}
		bool bDrawn = true;
		for (const FDreamCitySubEdge& Edge : Before.SubEdges)
		{
			if (Before.ParentEdges[Edge.ParentIndex].Source.IsValid())
			{
				const int32 Found = After.FindSubEdge(Edge.Id);
				bDrawn &= Found != INDEX_NONE && (bHand || (After.SubEdges[Found].Points == Edge.Points
					&& After.Nodes[After.SubEdges[Found].StartNode].Position == Before.Nodes[Edge.StartNode].Position
					&& After.Nodes[After.SubEdges[Found].EndNode].Position == Before.Nodes[Edge.EndNode].Position));
			}
		}
		bool bSorted = true;
		for (int32 Index = 1; Index < After.SubEdges.Num(); ++Index)
		{
			bSorted &= After.SubEdges[Index - 1].Id < After.SubEdges[Index].Id;
		}
		Test.TestTrue(TEXT("every sub-edge left keeps its identity"), bSubEdges);
		Test.TestTrue(TEXT("every node left keeps its identity"), bNodes);
		Test.TestTrue(TEXT("roads drawn by hand keep every sub-edge, every point and every node where it was"), bDrawn);
		Test.TestTrue(TEXT("sub-edges stay in identity order"), bSorted);
	}

	FString DumpNetwork(const FDreamCityNetwork& Network)
	{
		FString Out;
		for (const FDreamCityNode& Node : Network.Nodes)
		{
			Out += FString::Printf(TEXT("%s %.17g %.17g %d\n"), *Node.Id.ToString(), Node.Position.X, Node.Position.Y, Node.Links.Num());
		}
		for (const FDreamCitySubEdge& Edge : Network.SubEdges)
		{
			Out += Edge.Id.ToString();
			for (const FVector& Point : Edge.Points)
			{
				Out += FString::Printf(TEXT(" %.17g %.17g"), Point.X, Point.Y);
			}
			Out += TEXT("\n");
		}
		return Out;
	}

	const FDreamCityNode* NodeAt(const FDreamCityNetwork& Network, const FVector2D& Metres)
	{
		return Network.Nodes.FindByPredicate([&Metres](const FDreamCityNode& Node) { return FVector2D::Distance(FVector2D(Node.Position), Metres * 100.0) < 50.0; });
	}

	bool Warns(const FDreamCityPipelineResult& Result, const TCHAR* Code)
	{
		return Result.Diagnostics.ContainsByPredicate([Code](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Code == Code && Diagnostic.Severity == EDreamCityDiagnosticSeverity::Warning; });
	}
}

namespace DreamCityPipelineTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPipelineLeavesTest, "DreamCity.Layout.Pipeline.RemoveLeavesTakesShortDeadEndsAFillLaid",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPipelineLeavesTest::RunTest(const FString& Parameters)
{
	// A street across the square; a 20 m stub off it and a 60 m dead end; a Y hanging off it, a 15 m stem and two
	// 14 m branches; and a 15 m dead end drawn by hand off the east road.
	TArray<FDreamCityRoad> Roads = SquareOfAvenues();
	Roads.Add(LaidRoad(TEXT("Through"), { FVector2D(0, 100), FVector2D(200, 100) }));
	Roads.Add(LaidRoad(TEXT("Stub"), { FVector2D(100, 100), FVector2D(100, 120) }));
	Roads.Add(LaidRoad(TEXT("Long"), { FVector2D(50, 100), FVector2D(50, 40) }));
	Roads.Add(LaidRoad(TEXT("Stem"), { FVector2D(150, 100), FVector2D(150, 85) }));
	Roads.Add(LaidRoad(TEXT("BranchA"), { FVector2D(150, 85), FVector2D(140, 75) }));
	Roads.Add(LaidRoad(TEXT("BranchB"), { FVector2D(150, 85), FVector2D(160, 75) }));
	Roads.Add(MakeRoad(TEXT("Spur"), { FVector2D(200, 150), FVector2D(185, 150) }, 8.0, 2.0));
	const FDreamCityNetwork Before = NetworkOfRoads(*this, Roads);

	FDreamCityPipelineStep Step;
	Step.Op = EDreamCityPipelineOp::RemoveLeaves;
	Step.MinLength = 4000;
	FDreamCityNetwork Once = Before;
	const FDreamCityPipelineResult Result = DreamCity::RefineNetwork(Once, OneStep(Step), StreetClasses());
	TestEqual(TEXT("dead ends under 40 m go, the Y's branches but not its stem"), LaidGone(Once, Roads), TArray<FString>{ TEXT("BranchA"), TEXT("BranchB"), TEXT("Stub") });
	TestEqual(TEXT("three sub-edges removed"), Result.Removed, 3);
	TestTrue(TEXT("the dead end drawn by hand stays"), HasParentEdge(Once, ParentOf(TEXT("Spur"))));
	CheckKept(*this, Before, Once);

	Step.bRecursive = true;
	FDreamCityNetwork Again = Before;
	DreamCity::RefineNetwork(Again, OneStep(Step), StreetClasses());
	TestEqual(TEXT("recursive: the stem goes once its branches have"), LaidGone(Again, Roads), TArray<FString>{ TEXT("BranchA"), TEXT("BranchB"), TEXT("Stem"), TEXT("Stub") });
	CheckKept(*this, Before, Again);

	Step.MinLength = 0;
	FDreamCityNetwork Every = Before;
	DreamCity::RefineNetwork(Every, OneStep(Step), StreetClasses());
	TestEqual(TEXT("no MinLength: every dead end a fill laid goes"), LaidGone(Every, Roads), TArray<FString>{ TEXT("BranchA"), TEXT("BranchB"), TEXT("Long"), TEXT("Stem"), TEXT("Stub") });
	TestTrue(TEXT("and the roads drawn by hand stay, their stubs past the corners too"), HasParentEdge(Every, ParentOf(TEXT("Spur"))) && Every.Nodes.Num() >= 8);
	CheckKept(*this, Before, Every);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPipelineSpanningTest, "DreamCity.Layout.Pipeline.SpanningLeavesATreeOfWhatAFillLaid",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPipelineSpanningTest::RunTest(const FString& Parameters)
{
	// A three by three grid laid in the square, its middle street of a class kept whole.
	TArray<FDreamCityRoad> Roads = SquareOfAvenues();
	for (int32 Line = 1; Line <= 3; ++Line)
	{
		const double At = Line * 50.0;
		Roads.Add(LaidRoad(FString::Printf(TEXT("V%d"), Line), { FVector2D(At, 0), FVector2D(At, 200) }));
		Roads.Add(LaidRoad(FString::Printf(TEXT("H%d"), Line), { FVector2D(0, At), FVector2D(200, At) }, Line == 2 ? TEXT("Collector") : TEXT("Local")));
	}
	const FDreamCityNetwork Before = NetworkOfRoads(*this, Roads);
	FDreamCityPipelineStep Step;
	Step.Op = EDreamCityPipelineOp::Spanning;
	Step.Keep = { TEXT("Collector") };
	FDreamCityNetwork After = Before;
	const FDreamCityPipelineResult Result = DreamCity::RefineNetwork(After, OneStep(Step), StreetClasses());

	// What is kept whole joins first; then no road a fill laid may close a loop, and every node is still reached.
	TArray<int32> Root;
	for (int32 Node = 0; Node < After.Nodes.Num(); ++Node)
	{
		Root.Add(Node);
	}
	const auto Find = [&Root](int32 Node)
	{
		while (Root[Node] != Node)
		{
			Node = Root[Node];
		}
		return Node;
	};
	bool bTree = true;
	for (const bool bWhole : { true, false })
	{
		for (const FDreamCitySubEdge& Edge : After.SubEdges)
		{
			const FDreamCityParentEdge& Parent = After.ParentEdges[Edge.ParentIndex];
			if ((Parent.Source.IsValid() || Edge.Class == TEXT("Collector")) != bWhole)
			{
				continue;
			}
			const int32 A = Find(Edge.StartNode);
			const int32 B = Find(Edge.EndNode);
			bTree &= bWhole || A != B;
			Root[A] = B;
		}
	}
	int32 Components = 0;
	for (int32 Node = 0; Node < After.Nodes.Num(); ++Node)
	{
		Components += Find(Node) == Node ? 1 : 0;
	}
	AddInfo(FString::Printf(TEXT("%d of %d sub-edges removed"), Result.Removed, Before.SubEdges.Num()));
	TestTrue(TEXT("roads were removed"), Result.Removed > 0);
	TestTrue(TEXT("no road a fill laid closes a loop"), bTree);
	TestEqual(TEXT("every node still reached, all in one network"), Components, 1);
	TestEqual(TEXT("no node lost"), After.Nodes.Num(), Before.Nodes.Num());
	int32 Collectors = 0;
	for (const FDreamCitySubEdge& Edge : Before.SubEdges)
	{
		Collectors += Edge.Class == TEXT("Collector") && After.FindSubEdge(Edge.Id) != INDEX_NONE ? 1 : 0;
	}
	TestEqual(TEXT("the street of the class kept whole keeps all four stretches"), Collectors, 4);
	CheckKept(*this, Before, After);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPipelineThinTest, "DreamCity.Layout.Pipeline.ThinTakesARoadWithANodeInItsCircle",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPipelineThinTest::RunTest(const FString& Parameters)
{
	// Two roads drawn by hand 100 m apart; between them a laid rung at 0 m and one at 60 m, and a laid street from the
	// upper rung down to 10 m above the lower: its end lies inside the circle the lower rung spans.
	TArray<FDreamCityRoad> Roads = {
		MakeRoad(TEXT("Left"), { FVector2D(0, -50), FVector2D(0, 100) }, 12.0, 2.0),
		MakeRoad(TEXT("Right"), { FVector2D(100, -50), FVector2D(100, 100) }, 12.0, 2.0),
		LaidRoad(TEXT("L1"), { FVector2D(0, 0), FVector2D(100, 0) }),
		LaidRoad(TEXT("L2"), { FVector2D(0, 60), FVector2D(100, 60) }),
		LaidRoad(TEXT("L3"), { FVector2D(50, 60), FVector2D(50, 10) }),
	};
	const FDreamCityNetwork Before = NetworkOfRoads(*this, Roads);
	FDreamCityPipelineStep Step;
	Step.Op = EDreamCityPipelineOp::Thin;
	FDreamCityNetwork After = Before;
	DreamCity::RefineNetwork(After, OneStep(Step), StreetClasses());
	TestEqual(TEXT("the lower rung goes, nothing else"), LaidGone(After, Roads), TArray<FString>{ TEXT("L1") });
	TestEqual(TEXT("one sub-edge fewer"), After.SubEdges.Num(), Before.SubEdges.Num() - 1);
	TestFalse(TEXT("its parent edge is gone with it"), After.FindParentEdge(LaidRoadId(TEXT("L1"))) != INDEX_NONE);
	CheckKept(*this, Before, After);

	// A square grid has no node inside any street's circle: nothing goes.
	TArray<FDreamCityRoad> Grid = SquareOfAvenues();
	Grid.Add(LaidRoad(TEXT("Through"), { FVector2D(0, 100), FVector2D(200, 100) }));
	Grid.Add(LaidRoad(TEXT("Stem"), { FVector2D(100, 0), FVector2D(100, 200) }));
	FDreamCityNetwork Plain = NetworkOfRoads(*this, Grid);
	const int32 Count = Plain.SubEdges.Num();
	DreamCity::RefineNetwork(Plain, OneStep(Step), StreetClasses());
	TestEqual(TEXT("a square grid keeps every street"), Plain.SubEdges.Num(), Count);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPipelineStraightenTest, "DreamCity.Layout.Pipeline.StraightenMovesAKinkedCrossingOntoItsStreets",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPipelineStraightenTest::RunTest(const FString& Parameters)
{
	// A street across the square kinked 6 m up where a street up the square crosses it: it turns 6.9 degrees there.
	TArray<FDreamCityRoad> Roads = SquareOfAvenues();
	Roads.Add(LaidRoad(TEXT("Through"), { FVector2D(0, 100), FVector2D(100, 106), FVector2D(200, 100) }));
	Roads.Add(LaidRoad(TEXT("Stem"), { FVector2D(100, 0), FVector2D(100, 200) }));
	const FDreamCityNetwork Before = NetworkOfRoads(*this, Roads);
	const FDreamCityNode* Kink = NodeAt(Before, FVector2D(100, 106));
	if (!TestNotNull(TEXT("the crossing"), Kink))
	{
		return false;
	}
	const FDreamCityId KinkId = Kink->Id;

	FDreamCityPipelineStep Step;
	Step.Op = EDreamCityPipelineOp::Straighten;
	Step.MaxTurn = FMath::DegreesToRadians(10.0);
	Step.Damping = 0.5;
	FDreamCityNetwork Half = Before;
	const FDreamCityPipelineResult Result = DreamCity::RefineNetwork(Half, OneStep(Step), StreetClasses());
	const int32 Moved = Half.FindNode(KinkId);
	TestTrue(TEXT("damped by half, the crossing moves half way to where both streets are straight"),
		Moved != INDEX_NONE && FVector2D(Half.Nodes[Moved].Position).Equals(FVector2D(10000, 10300), 0.01));
	TestEqual(TEXT("one node moved"), Result.Moved, 1);
	bool bFollowed = true;
	for (const FDreamCitySubEdge& Edge : Half.SubEdges)
	{
		if (Edge.StartNode == Moved)
		{
			bFollowed &= FVector2D(Edge.Points[0]) == FVector2D(Half.Nodes[Moved].Position);
		}
		if (Edge.EndNode == Moved)
		{
			bFollowed &= FVector2D(Edge.Points.Last()) == FVector2D(Half.Nodes[Moved].Position);
		}
	}
	TestTrue(TEXT("its sub-edges end where it is now"), bFollowed);
	TestEqual(TEXT("nothing removed"), Half.SubEdges.Num(), Before.SubEdges.Num());
	CheckKept(*this, Before, Half);

	Step.Damping = 0;
	FDreamCityNetwork Full = Before;
	DreamCity::RefineNetwork(Full, OneStep(Step), StreetClasses());
	TestTrue(TEXT("undamped, it moves all the way"), FVector2D(Full.Nodes[Full.FindNode(KinkId)].Position).Equals(FVector2D(10000, 10000), 0.01));

	Step.MaxTurn = FMath::DegreesToRadians(5.0);
	FDreamCityNetwork Tight = Before;
	DreamCity::RefineNetwork(Tight, OneStep(Step), StreetClasses());
	TestTrue(TEXT("a street turning more than MaxTurn is not straightened"), Tight.Nodes[Tight.FindNode(KinkId)].Position == Kink->Position);

	// A dead end reaching to just under the kinked street: straightening would run the street across it.
	Roads.Add(LaidRoad(TEXT("Under"), { FVector2D(0, 90), FVector2D(90, 102) }));
	const FDreamCityNetwork Crowded = NetworkOfRoads(*this, Roads);
	Step.MaxTurn = FMath::DegreesToRadians(10.0);
	FDreamCityNetwork Held = Crowded;
	const FDreamCityPipelineResult HeldResult = DreamCity::RefineNetwork(Held, OneStep(Step), StreetClasses());
	TestTrue(TEXT("a move that would cross another road is not made"), Held.Nodes[Held.FindNode(KinkId)].Position == Crowded.Nodes[Crowded.FindNode(KinkId)].Position);
	TestTrue(TEXT("and is reported"), Warns(HeldResult, TEXT("DCT5403")));
	TestEqual(TEXT("so nothing moved"), DumpNetwork(Held), DumpNetwork(Crowded));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPipelineSmoothTest, "DreamCity.Layout.Pipeline.SmoothEvensOutARunAndHoldsItsEnds",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPipelineSmoothTest::RunTest(const FString& Parameters)
{
	// A zigzag street across the square; and a street up it in two pieces that meet in a bend, where nothing else does.
	TArray<FDreamCityRoad> Roads = SquareOfAvenues();
	Roads.Add(LaidRoad(TEXT("Through"), { FVector2D(0, 100), FVector2D(50, 112), FVector2D(100, 88), FVector2D(150, 112), FVector2D(200, 100) }));
	Roads.Add(LaidRoad(TEXT("L1"), { FVector2D(40, 0), FVector2D(60, 50) }));
	Roads.Add(LaidRoad(TEXT("L2"), { FVector2D(60, 50), FVector2D(40, 90) }));
	const FDreamCityNetwork Before = NetworkOfRoads(*this, Roads);
	const FDreamCityNode* Bend = NodeAt(Before, FVector2D(60, 50));
	if (!TestNotNull(TEXT("the bend between the two pieces"), Bend))
	{
		return false;
	}
	const FDreamCityId BendId = Bend->Id;

	FDreamCityPipelineStep Step;
	Step.Op = EDreamCityPipelineOp::Smooth;
	Step.Iterations = 4;
	Step.Strength = 0.5;
	FDreamCityNetwork After = Before;
	const FDreamCityPipelineResult Result = DreamCity::RefineNetwork(After, OneStep(Step), StreetClasses());
	double WiggleBefore = 0;
	double WiggleAfter = 0;
	bool bEnds = true;
	for (const FDreamCityNetwork* Network : TArray<const FDreamCityNetwork*>{ &Before, &After })
	{
		for (const FDreamCitySubEdge& Edge : Network->SubEdges)
		{
			if (Edge.Parent != LaidRoadId(TEXT("Through")))
			{
				continue;
			}
			for (const FVector& Point : Edge.Points)
			{
				double& Wiggle = Network == &Before ? WiggleBefore : WiggleAfter;
				Wiggle = FMath::Max(Wiggle, FMath::Abs(Point.Y - 10000.0));
			}
			const int32 Same = Before.FindSubEdge(Edge.Id);
			bEnds &= Same != INDEX_NONE && Edge.Points.Num() == Before.SubEdges[Same].Points.Num() && Edge.Points[0] == Before.SubEdges[Same].Points[0]
				&& Edge.Points.Last() == Before.SubEdges[Same].Points.Last();
		}
	}
	TestTrue(FString::Printf(TEXT("the zigzag evens out (%.0f cm off its line, from %.0f)"), WiggleAfter, WiggleBefore), WiggleAfter < WiggleBefore * 0.5);
	TestTrue(TEXT("its ends hold, and it keeps its points and its identity"), bEnds);
	const FDreamCityNode* Smoothed = After.Nodes.FindByPredicate([&BendId](const FDreamCityNode& Node) { return Node.Id == BendId; });
	TestTrue(TEXT("the bend between two pieces moves, under its own identity"), Smoothed && Smoothed->Position.X < Bend->Position.X - 100.0);
	TestEqual(TEXT("two runs reshaped"), Result.Moved, 2);
	TestEqual(TEXT("nothing removed"), After.SubEdges.Num(), Before.SubEdges.Num());
	CheckKept(*this, Before, After);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPipelineBendCrossingTest, "DreamCity.Layout.Pipeline.SmoothRejectsCrossingsAtPolylineVertices",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPipelineBendCrossingTest::RunTest(const FString& Parameters)
{
	FDreamCityPipelineStep Step;
	Step.Op = EDreamCityPipelineOp::Smooth;
	Step.Iterations = 1;
	Step.Strength = 1.0;
	for (const bool bEndpoint : { false, true })
	{
		// Smoothing moves the middle of A to (50, 0): a new meeting at a polyline vertex, not an existing node.
		const TArray<FDreamCityRoad> Roads = {
			LaidRoad(TEXT("Through"), { FVector2D(0, 0), FVector2D(50, 10), FVector2D(100, 0) }),
			MakeRoad(TEXT("Obstacle"), { FVector2D(50, -10), FVector2D(50, bEndpoint ? 0 : 5) }) };
		const FDreamCityNetwork Before = NetworkOfRoads(*this, Roads);
		FDreamCityNetwork After = Before;
		const FDreamCityPipelineResult Result = DreamCity::RefineNetwork(After, OneStep(Step), StreetClasses());
		TestTrue(TEXT("the new crossing is reported"), Warns(Result, TEXT("DCT5403")));
		TestEqual(TEXT("the run keeps its original geometry"), DumpNetwork(After), DumpNetwork(Before));
		TestEqual(TEXT("no run moved"), Result.Moved, 0);
	}
	// A road already ending at a shared node may still be smoothed.
	const TArray<FDreamCityRoad> JoinedRoads = {
		LaidRoad(TEXT("Through"), { FVector2D(0, 0), FVector2D(50, 10), FVector2D(100, 0) }),
		MakeRoad(TEXT("Joined"), { FVector2D(0, -10), FVector2D(0, 10) }) };
	FDreamCityNetwork Joined = NetworkOfRoads(*this, JoinedRoads);
	const FDreamCityPipelineResult JoinedResult = DreamCity::RefineNetwork(Joined, OneStep(Step), StreetClasses());
	TestEqual(TEXT("a shared network node allows smoothing"), JoinedResult.Moved, 1);
	TestFalse(TEXT("the existing junction is not a new crossing"), Warns(JoinedResult, TEXT("DCT5403")));
	// The crossing is also permitted when the other road is on another layer.
	const TArray<FDreamCityRoad> LayeredRoads = {
		LaidRoad(TEXT("Through"), { FVector2D(0, 0), FVector2D(50, 10), FVector2D(100, 0) }),
		MakeRoad(TEXT("Bridge"), { FVector2D(50, -10), FVector2D(50, 5) }, 10.0, 2.0, false, 1) };
	FDreamCityNetwork Layered = NetworkOfRoads(*this, LayeredRoads);
	const FDreamCityPipelineResult LayeredResult = DreamCity::RefineNetwork(Layered, OneStep(Step), StreetClasses());
	TestEqual(TEXT("another layer does not block smoothing"), LayeredResult.Moved, 1);
	TestFalse(TEXT("another layer is not a crossing"), Warns(LayeredResult, TEXT("DCT5403")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPipelineSharedNodeToleranceTest, "DreamCity.Layout.Pipeline.NearlyParallelRoadsMeetAtTheirSharedNode",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPipelineSharedNodeToleranceTest::RunTest(const FString& Parameters)
{
	const auto Edge = [](const int32 Start, const int32 End, const TArray<FVector>& Points)
	{
		FDreamCitySubEdge Out;
		Out.StartNode = Start;
		Out.EndNode = End;
		Out.Points = Points;
		return Out;
	};
	// Two 10 m roads leave node 0 less than a degree apart. B's end is 20 micrometres off A's, as rounding leaves it:
	// their segments then meet 1.5e-6 along A, a parameter well past any margin a segment parameter could allow.
	const FDreamCitySubEdge A = Edge(0, 1, { FVector(0, 0, 0), FVector(1000, 10, 0) });
	const FDreamCitySubEdge B = Edge(0, 2, { FVector(0.001, 0.00002, 0), FVector(1000, -10, 0) });
	TestFalse(TEXT("meeting at their shared node is not a crossing"), DreamCity::SubEdgesCross(A, B));
	TestFalse(TEXT("in either order"), DreamCity::SubEdgesCross(B, A));
	const FDreamCitySubEdge Reversed = Edge(2, 0, { FVector(1000, -10, 0), FVector(0.001, 0.00002, 0) });
	TestFalse(TEXT("whichever end the node is at"), DreamCity::SubEdgesCross(A, Reversed));

	// The same geometry is a crossing when the ends are different nodes, and so is any meeting away from the node.
	TestTrue(TEXT("ends at different nodes cross"), DreamCity::SubEdgesCross(A, Edge(3, 2, B.Points)));
	const FDreamCitySubEdge Across = Edge(0, 4, { FVector(0, 0, 0), FVector(500, 5, 0), FVector(500, -20, 0) });
	TestTrue(TEXT("a later bend that touches the other road crosses it"), DreamCity::SubEdgesCross(A, Across));
	const FDreamCitySubEdge Through = Edge(0, 5, { FVector(0, 0, 0), FVector(400, -10, 0), FVector(600, 30, 0) });
	TestTrue(TEXT("sharing a node does not excuse crossing elsewhere"), DreamCity::SubEdgesCross(A, Through));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPipelineSpacingDrawInTest, "DreamCity.Layout.Pipeline.JunctionSpacingDrawsInAShortSideStreetToTheFillsOwnCorner",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPipelineSpacingDrawInTest::RunTest(const FString& Parameters)
{
	// An avenue across the square; a laid street meets it from the south at x = 80 m, and 10 m on a stub of 2 m leaves it
	// for a corner of the fill's own, 2 m off its middle -- in its carriageway -- where its lanes go on north. The two
	// junctions on the avenue are nearer than the spacing.
	FDreamCityPipelineStep Step;
	Step.Op = EDreamCityPipelineOp::JunctionSpacing;
	Step.MinSpacing = 2500;
	const FVector2D Corner(90, 102);
	const auto Town = [&Corner](const TArray<TPair<const TCHAR*, FVector2D>>& Lanes)
	{
		TArray<FDreamCityRoad> Roads = SquareOfAvenues();
		Roads.Add(MakeRoad(TEXT("Middle"), { FVector2D(-20, 100), FVector2D(220, 100) }, 12.0, 2.0, false, 0, TEXT("Avenue")));
		Roads.Add(LaidRoad(TEXT("Long"), { FVector2D(80, 0), FVector2D(80, 100) }));
		Roads.Add(LaidRoad(TEXT("Stub"), { FVector2D(90, 100), Corner }));
		for (const TPair<const TCHAR*, FVector2D>& Lane : Lanes)
		{
			Roads.Add(LaidRoad(Lane.Key, { Corner, Lane.Value }));
		}
		return Roads;
	};
	// Where the roads a fill laid of these names end, the nearest to Corner.
	const auto EndsNear = [&Corner](const FDreamCityNetwork& Network, const FStringView Name)
	{
		FVector2D Best(TNumericLimits<double>::Max());
		for (const FDreamCitySubEdge& Edge : Network.SubEdges)
		{
			if (Edge.Parent == LaidRoadId(Name))
			{
				for (const FVector& End : { Edge.Points[0], Edge.Points.Last() })
				{
					if (FVector2D::Distance(FVector2D(End), Corner * 100.0) < FVector2D::Distance(Best, Corner * 100.0))
					{
						Best = FVector2D(End);
					}
				}
			}
		}
		return Best;
	};

	// Two lanes go on from the corner: the stub is drawn in, and they meet the avenue where it left it; the junctions on the
	// avenue still too near, the street from the south goes, as any side street would.
	{
		const TArray<FDreamCityRoad> Roads = Town({ { TEXT("BranchA"), FVector2D(40, 200) }, { TEXT("BranchB"), FVector2D(150, 200) } });
		const FDreamCityNetwork Before = NetworkOfRoads(*this, Roads);
		FDreamCityNetwork After = Before;
		const FDreamCityPipelineResult Result = DreamCity::RefineNetwork(After, OneStep(Step), StreetClasses());
		TestEqual(TEXT("the stub drawn in, the street from the south left out"), LaidGone(After, Roads), TArray<FString>({ TEXT("Long"), TEXT("Stub") }));
		for (const TCHAR* Lane : { TEXT("BranchA"), TEXT("BranchB") })
		{
			const FVector2D End = EndsNear(After, Lane);
			TestTrue(FString::Printf(TEXT("%s meets the avenue where the stub left it (%.0f, %.0f)"), Lane, End.X, End.Y), End.Equals(FVector2D(9000, 10000), 1.0));
		}
		TestFalse(TEXT("nothing is left where the corner was"), After.Nodes.ContainsByPredicate([&Corner](const FDreamCityNode& Node)
		{
			return FVector2D::Distance(FVector2D(Node.Position), Corner * 100.0) < 150.0;
		}));
		TestFalse(TEXT("nothing to report"), Warns(Result, TEXT("DCT5402")));
		CheckKept(*this, Before, After);
	}

	// Four lanes go on from it: drawn in, the junction would be of six roads, more than a merge may make. The stub is left
	// out, and the corner drawn back square from the avenue, out of the room the two need side by side -- the avenue's 6 m
	// and 2 m, a lane's 4 m and 2 m -- its four lanes meeting there still.
	{
		const TArray<FDreamCityRoad> Roads = Town({ { TEXT("L1"), FVector2D(30, 200) }, { TEXT("L2"), FVector2D(70, 200) }, { TEXT("L3"), FVector2D(120, 200) },
			{ TEXT("Bendable"), FVector2D(170, 200) } });
		const FDreamCityNetwork Before = NetworkOfRoads(*this, Roads);
		FDreamCityNetwork After = Before;
		const FDreamCityPipelineResult Result = DreamCity::RefineNetwork(After, OneStep(Step), StreetClasses());
		TestEqual(TEXT("the stub left out, the street from the south kept"), LaidGone(After, Roads), TArray<FString>({ TEXT("Stub") }));
		const FVector2D Drawn = EndsNear(After, TEXT("L1"));
		TestTrue(FString::Printf(TEXT("the corner drawn back 14 m off the avenue's middle (%.0f, %.0f)"), Drawn.X, Drawn.Y), Drawn.Equals(FVector2D(9000, 11400), 1.0));
		for (const TCHAR* Lane : { TEXT("L2"), TEXT("L3"), TEXT("Bendable") })
		{
			TestTrue(FString::Printf(TEXT("%s meets the others there"), Lane), EndsNear(After, Lane).Equals(Drawn, 1.0));
		}
		TestFalse(TEXT("nothing to report"), Warns(Result, TEXT("DCT5402")));
		CheckKept(*this, Before, After);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPipelineSpacingTest, "DreamCity.Layout.Pipeline.JunctionSpacingPartsNearJunctionsByASideStreet",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPipelineSpacingTest::RunTest(const FString& Parameters)
{
	// An avenue across the square; a laid street meets it from the south and another from the north, 10 m apart.
	TArray<FDreamCityRoad> Roads = SquareOfAvenues();
	Roads.Add(MakeRoad(TEXT("Middle"), { FVector2D(-20, 100), FVector2D(220, 100) }, 12.0, 2.0, false, 0, TEXT("Avenue")));
	Roads.Add(LaidRoad(TEXT("SouthStreet"), { FVector2D(100, 0), FVector2D(100, 100) }));
	Roads.Add(LaidRoad(TEXT("NorthStreet"), { FVector2D(110, 100), FVector2D(110, 200) }));
	const FDreamCityNetwork Before = NetworkOfRoads(*this, Roads);
	FDreamCityPipelineStep Step;
	Step.Op = EDreamCityPipelineOp::JunctionSpacing;
	Step.MinSpacing = 2500;
	FDreamCityNetwork After = Before;
	const FDreamCityPipelineResult Result = DreamCity::RefineNetwork(After, OneStep(Step), StreetClasses());
	const TArray<FString> Removed = LaidGone(After, Roads);
	TestTrue(TEXT("one of the two side streets goes"), Removed.Num() == 1 && (Removed[0] == TEXT("SouthStreet") || Removed[0] == TEXT("NorthStreet")));
	TestEqual(TEXT("one sub-edge removed"), Result.Removed, 1);
	TestFalse(TEXT("nothing to report"), Warns(Result, TEXT("DCT5402")));
	CheckKept(*this, Before, After);

	// Two streets drawn by hand as near each other: nothing a fill laid to leave out, so it is said.
	TArray<FDreamCityRoad> Drawn = SquareOfAvenues();
	Drawn.Add(MakeRoad(TEXT("Middle"), { FVector2D(-20, 100), FVector2D(220, 100) }, 12.0, 2.0, false, 0, TEXT("Avenue")));
	Drawn.Add(MakeRoad(TEXT("SouthDrawn"), { FVector2D(100, 0), FVector2D(100, 100) }, 8.0, 2.0));
	Drawn.Add(MakeRoad(TEXT("NorthDrawn"), { FVector2D(110, 100), FVector2D(110, 200) }, 8.0, 2.0));
	FDreamCityNetwork Fixed = NetworkOfRoads(*this, Drawn);
	const FString Unchanged = DumpNetwork(Fixed);
	const FDreamCityPipelineResult FixedResult = DreamCity::RefineNetwork(Fixed, OneStep(Step), StreetClasses());
	TestTrue(TEXT("junctions drawn by hand too near are reported"), Warns(FixedResult, TEXT("DCT5402")));
	TestEqual(TEXT("and left as they are"), DumpNetwork(Fixed), Unchanged);

	// Told Hand, one of the two junctions slides along the middle avenue until they are the spacing apart, and that is said.
	Step.bHand = true;
	const FDreamCityNetwork Drawn0 = NetworkOfRoads(*this, Drawn);
	FDreamCityNetwork Slid = Drawn0;
	const FDreamCityPipelineResult SlidResult = DreamCity::RefineNetwork(Slid, OneStep(Step), StreetClasses());
	TestFalse(TEXT("told Hand, nothing to report"), Warns(SlidResult, TEXT("DCT5402")));
	TestTrue(TEXT("but the slide is said"), SlidResult.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic)
	{
		return Diagnostic.Code == TEXT("DCT5208") && Diagnostic.Severity == EDreamCityDiagnosticSeverity::Info;
	}));
	TestEqual(TEXT("nothing removed"), Slid.SubEdges.Num(), Drawn0.SubEdges.Num());
	CheckKept(*this, Drawn0, Slid, true);
	// The two junctions on the middle avenue: where the streets drawn from the south and from the north now end.
	const auto EndOn = [&Slid](const FDreamCityId& Parent, const double Y)
	{
		for (const FDreamCitySubEdge& Edge : Slid.SubEdges)
		{
			if (Edge.Parent == Parent)
			{
				for (const int32 Node : { Edge.StartNode, Edge.EndNode })
				{
					if (FMath::IsNearlyEqual(Slid.Nodes[Node].Position.Y, Y, 1.0))
					{
						return FVector2D(Slid.Nodes[Node].Position);
					}
				}
			}
		}
		return FVector2D(TNumericLimits<double>::Max());
	};
	const FVector2D South = EndOn(ParentOf(TEXT("SouthDrawn")), 10000.0);
	const FVector2D North = EndOn(ParentOf(TEXT("NorthDrawn")), 10000.0);
	TestEqual(TEXT("the two junctions now the spacing apart along the avenue"), FMath::Abs(South.X - North.X), 2500.0, 1.0);
	TestTrue(TEXT("each still on the avenue"), FMath::IsNearlyEqual(South.Y, 10000.0, 1.0) && FMath::IsNearlyEqual(North.Y, 10000.0, 1.0));
	// The street whose junction slid still starts where it was drawn, at the south or the north avenue.
	bool bFarEnds = true;
	for (const FDreamCitySubEdge& Edge : Slid.SubEdges)
	{
		if (Edge.Parent == ParentOf(TEXT("SouthDrawn")))
		{
			bFarEnds &= FVector2D(Edge.Points[0]).Equals(FVector2D(10000.0, 0.0), 1.0);
		}
		if (Edge.Parent == ParentOf(TEXT("NorthDrawn")))
		{
			bFarEnds &= FVector2D(Edge.Points.Last()).Equals(FVector2D(11000.0, 20000.0), 1.0);
		}
	}
	TestTrue(TEXT("the streets keep their far ends"), bFarEnds);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPipelineMinAngleTest, "DreamCity.Layout.Pipeline.MinAngleTakesALaidRoadLeavingTooCloseToAnother",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPipelineMinAngleTest::RunTest(const FString& Parameters)
{
	// Off the south road, a laid road at 10 degrees and one at 40; off the east road, a road drawn by hand at 10.
	TArray<FDreamCityRoad> Roads = SquareOfAvenues();
	const auto At = [](const FVector2D& From, const double Degrees, const double Length)
	{
		return From + FVector2D(FMath::Cos(FMath::DegreesToRadians(Degrees)), FMath::Sin(FMath::DegreesToRadians(Degrees))) * Length;
	};
	Roads.Add(LaidRoad(TEXT("Shallow"), { FVector2D(100, 0), At(FVector2D(100, 0), 10.0, 60.0) }));
	Roads.Add(LaidRoad(TEXT("Steep"), { FVector2D(40, 0), At(FVector2D(40, 0), 40.0, 40.0) }));
	Roads.Add(MakeRoad(TEXT("Sharp"), { FVector2D(200, 100), At(FVector2D(200, 100), 100.0, 50.0) }, 8.0, 2.0));
	const FDreamCityNetwork Before = NetworkOfRoads(*this, Roads);
	FDreamCityPipelineStep Step;
	Step.Op = EDreamCityPipelineOp::MinAngle;
	Step.MinAngle = FMath::DegreesToRadians(15.0);
	FDreamCityNetwork After = Before;
	const FDreamCityPipelineResult Result = DreamCity::RefineNetwork(After, OneStep(Step), StreetClasses());
	TestEqual(TEXT("the road at 10 degrees goes, the one at 40 stays"), LaidGone(After, Roads), TArray<FString>{ TEXT("Shallow") });
	TestTrue(TEXT("roads drawn by hand at 10 degrees are reported"), Warns(Result, TEXT("DCT5401")));
	TestTrue(TEXT("and stay"), HasParentEdge(After, ParentOf(TEXT("Sharp"))));
	CheckKept(*this, Before, After);

	// A Realign told Hand after it bends them instead, so MinAngle does not report them.
	FDreamCityPipeline Then = OneStep(Step);
	FDreamCityPipelineStep& Realign = Then.Steps.AddDefaulted_GetRef();
	Realign.Op = EDreamCityPipelineOp::Realign;
	Realign.MinAngle = FMath::DegreesToRadians(30.0);
	Realign.bHand = true;
	FDreamCityNetwork Bent = Before;
	const FDreamCityPipelineResult BentResult = DreamCity::RefineNetwork(Bent, Then, StreetClasses());
	TestFalse(TEXT("left to Realign told Hand, not reported"), Warns(BentResult, TEXT("DCT5401")));
	TestTrue(TEXT("which bends the road drawn by hand"), BentResult.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Code == TEXT("DCT5405"); }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPipelineWholeDrawnRoadTest, "DreamCity.Layout.Pipeline.ARoadDrawnByHandStaysWholeWhereLaidRoadsCrossBesideIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPipelineWholeDrawnRoadTest::RunTest(const FString& Parameters)
{
	// Two laid roads start 42.5 cm apart on a road drawn by hand and run to a corner they share 21 cm off it, inside the
	// fuse tolerance, then on their ways: the hand's road runs on between them, and still does once MinAngle has taken
	// what leaves it too close.
	TArray<FDreamCityRoad> Roads;
	Roads.Add(MakeRoad(TEXT("Main"), { FVector2D(0, 0), FVector2D(200, 0) }, 18.0, 4.0, false, 0, TEXT("Avenue")));
	const FVector2D Corner(100.269, 0.213);
	Roads.Add(LaidRoad(TEXT("Chain1"), { FVector2D(100, 0), Corner, Corner + FVector2D(-0.6, 0.8) * 50.0 }));
	Roads.Add(LaidRoad(TEXT("Chain2"), { FVector2D(100.425, 0), Corner, Corner + FVector2D(0.8, 0.6) * 50.0 }));
	const auto Whole = [&](const FDreamCityNetwork& Network)
	{
		const FDreamCityId Main = ParentOf(TEXT("Main"));
		const FDreamCityNode* From = NodeAt(Network, FVector2D(0, 0));
		const FDreamCityNode* To = NodeAt(Network, FVector2D(200, 0));
		if (!From || !To)
		{
			return false;
		}
		// Along Main's own sub-edges from one of its ends to the other.
		TSet<int32> Reached = { int32(From - Network.Nodes.GetData()) };
		for (bool bMore = true; bMore;)
		{
			bMore = false;
			for (const FDreamCitySubEdge& Edge : Network.SubEdges)
			{
				if (Edge.Parent == Main && Reached.Contains(Edge.StartNode) != Reached.Contains(Edge.EndNode))
				{
					Reached.Add(Edge.StartNode);
					Reached.Add(Edge.EndNode);
					bMore = true;
				}
			}
		}
		return Reached.Contains(int32(To - Network.Nodes.GetData()));
	};
	const FDreamCityNetwork Before = NetworkOfRoads(*this, Roads);
	TestTrue(TEXT("the road drawn by hand runs whole between the laid roads"), Whole(Before));
	TestTrue(TEXT("both laid roads are kept"), LaidGone(Before, Roads).IsEmpty());

	FDreamCityPipelineStep Step;
	Step.Op = EDreamCityPipelineOp::MinAngle;
	Step.MinAngle = FMath::DegreesToRadians(12.0);
	FDreamCityNetwork After = Before;
	DreamCity::RefineNetwork(After, OneStep(Step), StreetClasses());
	TestTrue(TEXT("and still does once MinAngle has run"), Whole(After));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPipelineDrawnSmallRoadTest, "DreamCity.Layout.Pipeline.ASmallRoadDrawnNewByHandIsHeldAsARoadDrawnByHand",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPipelineDrawnSmallRoadTest::RunTest(const FString& Parameters)
{
	// Two dead ends off a street across the square, both carrying a fill's identity: Cul as a fill laid it, Way drawn by
	// hand as a small road. Every dead end a fill laid goes; the one drawn by hand stays.
	TArray<FDreamCityRoad> Roads = SquareOfAvenues();
	Roads.Add(LaidRoad(TEXT("Through"), { FVector2D(0, 100), FVector2D(200, 100) }));
	Roads.Add(LaidRoad(TEXT("Cul"), { FVector2D(60, 100), FVector2D(60, 130) }));
	FDreamCityRoad& Way = Roads.Add_GetRef(LaidRoad(TEXT("Way"), { FVector2D(140, 100), FVector2D(140, 130) }));
	Way.bDrawnNew = true;
	const FDreamCityNetwork Before = NetworkOfRoads(*this, Roads);
	FDreamCityPipelineStep Step;
	Step.Op = EDreamCityPipelineOp::RemoveLeaves;
	Step.MinLength = 0;
	Step.bRecursive = true;
	FDreamCityNetwork After = Before;
	DreamCity::RefineNetwork(After, OneStep(Step), StreetClasses());
	TestEqual(TEXT("the dead end a fill laid goes, the one drawn by hand stays"), LaidGone(After, Roads), TArray<FString>{ TEXT("Cul") });

	// Two small roads lying on each other, one a fill laid and one drawn by hand: the stretch they share is the hand's,
	// whichever identity is the smaller.
	for (const bool bStreetDrawn : { false, true })
	{
		TArray<FDreamCityRoad> Lying = SquareOfAvenues();
		const int32 Street = Lying.Add(LaidRoad(TEXT("Street"), { FVector2D(100, 0), FVector2D(100, 200) }));
		const int32 Beside = Lying.Add(LaidRoad(TEXT("Beside"), { FVector2D(100, 0), FVector2D(100, 200) }));
		Lying[bStreetDrawn ? Street : Beside].bDrawnNew = true;
		const FDreamCityNetworkResult Built = DreamCity::BuildRoadNetwork(Lying, FDreamCityNetworkSettings());
		const FDreamCityId Drawn = LaidRoadId(bStreetDrawn ? TEXT("Street") : TEXT("Beside"));
		const FDreamCityId Laid = LaidRoadId(bStreetDrawn ? TEXT("Beside") : TEXT("Street"));
		TestTrue(FString::Printf(TEXT("drawn %s: the shared stretch is the hand's"), bStreetDrawn ? TEXT("Street") : TEXT("Beside")),
			HasParentEdge(Built.Network, Drawn) && !HasParentEdge(Built.Network, Laid));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPipelineRealignTest, "DreamCity.Layout.Pipeline.RealignBendsALaidRoadOffAnAcuteJunction",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPipelineRealignTest::RunTest(const FString& Parameters)
{
	// Off the south road, a laid road at 15 degrees running on to the east road; off the north road, a road drawn by
	// hand at 10 degrees.
	TArray<FDreamCityRoad> Roads = SquareOfAvenues();
	const auto At = [](const FVector2D& From, const double Degrees, const double Length)
	{
		return From + FVector2D(FMath::Cos(FMath::DegreesToRadians(Degrees)), FMath::Sin(FMath::DegreesToRadians(Degrees))) * Length;
	};
	Roads.Add(LaidRoad(TEXT("Shallow"), { FVector2D(100, 0), At(FVector2D(100, 0), 15.0, 100.0 / FMath::Cos(FMath::DegreesToRadians(15.0))) }));
	Roads.Add(MakeRoad(TEXT("Sharp"), { FVector2D(40, 200), At(FVector2D(40, 200), -10.0, 80.0) }, 8.0, 2.0));
	const FDreamCityNetwork Before = NetworkOfRoads(*this, Roads);
	FDreamCityPipelineStep Step;
	Step.Op = EDreamCityPipelineOp::Realign;
	Step.MinAngle = FMath::DegreesToRadians(30.0);
	Step.Reach = 3000.0;
	FDreamCityNetwork After = Before;
	const FDreamCityPipelineResult Result = DreamCity::RefineNetwork(After, OneStep(Step), StreetClasses());
	TestEqual(TEXT("one road bent"), Result.Moved, 1);
	TestTrue(TEXT("roads drawn by hand at 10 degrees are reported"), Warns(Result, TEXT("DCT5404")));
	TestTrue(TEXT("nothing is removed"), LaidGone(After, Roads).IsEmpty() && After.SubEdges.Num() == Before.SubEdges.Num());
	CheckKept(*this, Before, After);

	const FDreamCityId Parent = LaidRoadId(TEXT("Shallow"));
	const FDreamCitySubEdge* Bent = After.SubEdges.FindByPredicate([&Parent](const FDreamCitySubEdge& Edge) { return Edge.Parent == Parent; });
	const FDreamCitySubEdge* Was = Before.SubEdges.FindByPredicate([&Parent](const FDreamCitySubEdge& Edge) { return Edge.Parent == Parent; });
	if (!TestNotNull(TEXT("the laid road"), Bent) || !TestNotNull(TEXT("as it was"), Was))
	{
		return false;
	}
	const FVector2D First = (FVector2D(Bent->Points[1]) - FVector2D(Bent->Points[0])).GetSafeNormal();
	const double Leaves = FMath::RadiansToDegrees(FMath::Atan2(First.Y, First.X));
	TestEqual(TEXT("it leaves the south road at 30 degrees"), Leaves, 30.0, 0.01);
	TestTrue(TEXT("from where it did, to where it went"), Bent->Points[0] == Was->Points[0] && Bent->Points.Last() == Was->Points.Last());
	TestEqual(TEXT("its nodes stay where they were"), After.Nodes[Bent->StartNode].Position, Before.Nodes[Was->StartNode].Position);
	// Beyond its first 30 m it runs where it ran.
	bool bRejoins = true;
	for (const FVector& Point : Bent->Points)
	{
		const double Along = FVector2D::DotProduct(FVector2D(Point) - FVector2D(Was->Points[0]), (FVector2D(Was->Points.Last()) - FVector2D(Was->Points[0])).GetSafeNormal());
		if (Along > 3000.0 + 1.0)
		{
			bRejoins &= FMath::Abs(FVector2D::CrossProduct(FVector2D(Point) - FVector2D(Was->Points[0]), (FVector2D(Was->Points.Last()) - FVector2D(Was->Points[0])).GetSafeNormal())) < 1.0;
		}
	}
	TestTrue(TEXT("and past its reach it runs where it ran"), bRejoins);

	// Told Hand, the road drawn by hand at 10 degrees is bent too, and said, where it meets the north road; its nodes stay.
	Step.bHand = true;
	FDreamCityNetwork Tidied = Before;
	const FDreamCityPipelineResult HandResult = DreamCity::RefineNetwork(Tidied, OneStep(Step), StreetClasses());
	TestEqual(TEXT("told Hand, both roads bent"), HandResult.Moved, 2);
	TestFalse(TEXT("nothing left to report"), Warns(HandResult, TEXT("DCT5404")));
	TestTrue(TEXT("the road drawn by hand bent, and said"), HandResult.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic)
	{
		return Diagnostic.Code == TEXT("DCT5405") && Diagnostic.Severity == EDreamCityDiagnosticSeverity::Info;
	}));
	const FDreamCityId Sharp = ParentOf(TEXT("Sharp"));
	const FDreamCitySubEdge* Drawn = Tidied.SubEdges.FindByPredicate([&Sharp](const FDreamCitySubEdge& Edge) { return Edge.Parent == Sharp; });
	const FDreamCitySubEdge* DrawnWas = Before.SubEdges.FindByPredicate([&Sharp](const FDreamCitySubEdge& Edge) { return Edge.Parent == Sharp; });
	if (TestNotNull(TEXT("the road drawn by hand"), Drawn) && TestNotNull(TEXT("as drawn"), DrawnWas))
	{
		const FVector2D Leaving = (FVector2D(Drawn->Points[1]) - FVector2D(Drawn->Points[0])).GetSafeNormal();
		TestEqual(TEXT("it leaves the north road at 30 degrees"), FMath::RadiansToDegrees(FMath::Acos(FVector2D::DotProduct(Leaving, FVector2D(1, 0)))), 30.0, 0.01);
		TestTrue(TEXT("from where it was drawn to where it went"), Drawn->Points[0] == DrawnWas->Points[0] && Drawn->Points.Last() == DrawnWas->Points.Last());
	}
	CheckKept(*this, Before, Tidied, true);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPipelineDeterminismTest, "DreamCity.Layout.Pipeline.EveryOperatorInARowGivesTheSameLayoutToTheBit",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPipelineDeterminismTest::RunTest(const FString& Parameters)
{
	// The town, a jittered, merged grid in every block, and every operator in a row.
	FDreamCityLayoutInput Input = TownInput();
	{
		const FDreamCityNetwork Town = DreamCity::BuildRoadNetwork(Input.Roads, FDreamCityNetworkSettings()).Network;
		const FDreamCityBlocksResult Blocks = DreamCity::FindBlocks(Town);
		for (const FDreamCityBlock& Block : Blocks.Blocks)
		{
			FDreamCityGridSettings Grid;
			Grid.Cell = FVector2D(3300, 2700);
			Grid.Jitter = 0.4;
			Grid.Merge = 0.2;
			Grid.Class = TEXT("Local");
			for (const FDreamCityFillRoad& Street : FillGrid(DreamCity::FillFrameOf(Town, Block, FDreamCityId(EDreamCityIdKind::District, 7), 11, true), Grid).Roads)
			{
				FDreamCityRoad& Road = Input.Roads.AddDefaulted_GetRef();
				Road.ParentEdge = Street.ParentEdge;
				Road.ParentRecipe = Street.Recipe;
				Road.Class = Street.Class;
				Road.Width = 600;
				Road.Sidewalk = 150;
				for (const FVector2D& Point : Street.Points)
				{
					Road.Points.Add(FVector(Point, 0.0));
				}
			}
		}
	}
	const auto Add = [&Input](const EDreamCityPipelineOp Op, const TFunctionRef<void(FDreamCityPipelineStep&)> Set)
	{
		FDreamCityPipelineStep& Step = Input.Pipeline.Steps.AddDefaulted_GetRef();
		Step.Op = Op;
		Set(Step);
	};
	Add(EDreamCityPipelineOp::MinAngle, [](FDreamCityPipelineStep& Step) { Step.MinAngle = FMath::DegreesToRadians(20.0); });
	Add(EDreamCityPipelineOp::JunctionSpacing, [](FDreamCityPipelineStep& Step) { Step.MinSpacing = 1500; });
	Add(EDreamCityPipelineOp::Straighten, [](FDreamCityPipelineStep& Step) { Step.MaxTurn = FMath::DegreesToRadians(20.0); Step.Damping = 0.3; });
	Add(EDreamCityPipelineOp::Smooth, [](FDreamCityPipelineStep& Step) { Step.Iterations = 2; });
	Add(EDreamCityPipelineOp::Thin, [](FDreamCityPipelineStep&) {});
	Add(EDreamCityPipelineOp::RemoveLeaves, [](FDreamCityPipelineStep& Step) { Step.MinLength = 2000; Step.bRecursive = true; });
	Add(EDreamCityPipelineOp::Realign, [](FDreamCityPipelineStep& Step) { Step.MinAngle = FMath::DegreesToRadians(35.0); });
	Add(EDreamCityPipelineOp::Conform, [](FDreamCityPipelineStep& Step) { Step.MinAngle = FMath::DegreesToRadians(40.0); });
	Add(EDreamCityPipelineOp::JunctionRoom, [](FDreamCityPipelineStep&) {});

	const FDreamCityLayout First = RunLayout(*this, Input);
	const FDreamCityLayout Second = RunLayout(*this, Input);
	const FString A = LayoutToJson(First, 0);
	const FString B = LayoutToJson(Second, 0);
	TestTrue(FString::Printf(TEXT("the same layout to the bit (%s)"), *FirstDifference(A, B)), A == B);

	// Nothing the pipeline left out keeps a record, and nothing kept lost one.
	TSet<FDreamCityId> Recorded;
	for (const FDreamCityIdentityRecord& Record : First.Identities)
	{
		Recorded.Add(Record.Id);
	}
	bool bRecords = true;
	for (const FDreamCitySubEdge& Edge : First.Network.SubEdges)
	{
		bRecords &= Recorded.Contains(Edge.Id) && Recorded.Contains(Edge.Parent);
	}
	for (const FDreamCityNode& Node : First.Network.Nodes)
	{
		bRecords &= Recorded.Contains(Node.Id);
	}
	int32 Edges = 0;
	for (const FDreamCityIdentityRecord& Record : First.Identities)
	{
		Edges += Record.Id.Kind == EDreamCityIdKind::Edge ? 1 : 0;
	}
	TestTrue(TEXT("every sub-edge, parent edge and node is recorded"), bRecords);
	TestEqual(TEXT("and only those edges"), Edges, First.Network.SubEdges.Num() + First.Network.ParentEdges.Num());

	FDreamCityLayoutInput Plain = Input;
	Plain.Pipeline = FDreamCityPipeline();
	const FDreamCityLayout Unrefined = RunLayout(*this, Plain);
	AddInfo(FString::Printf(TEXT("%d sub-edges and %d lots without the pipeline, %d and %d with it"), Unrefined.Network.SubEdges.Num(), Unrefined.Lots.Num(),
		First.Network.SubEdges.Num(), First.Lots.Num()));
	TestTrue(TEXT("the pipeline changed the network"), Unrefined.Network.SubEdges.Num() != First.Network.SubEdges.Num());
	DrawLayout(*this, TEXT("Layout_Pipeline"), First);
	return true;
}
}

namespace DreamCityFitTests
{
	using namespace DreamCityTests;
	using namespace DreamCityPipelineTests;

	FVector2D Toward(const FVector2D& From, const double Degrees, const double Length)
	{
		return From + FVector2D(FMath::Cos(FMath::DegreesToRadians(Degrees)), FMath::Sin(FMath::DegreesToRadians(Degrees))) * Length;
	}

	double LengthOf(const TArray<FVector>& Points)
	{
		double Sum = 0;
		for (int32 Index = 1; Index < Points.Num(); ++Index)
		{
			Sum += FVector2D::Distance(FVector2D(Points[Index - 1]), FVector2D(Points[Index]));
		}
		return Sum;
	}

	/** Where a sub-edge runs Reach along from the node it leaves, as a direction from that node. */
	FVector2D Chord(const FDreamCitySubEdge& Edge, const bool bLeaves, const double Reach)
	{
		TArray<FVector> From = Edge.Points;
		if (!bLeaves)
		{
			Algo::Reverse(From);
		}
		const double Distance = FMath::Min(Reach, LengthOf(From) * 0.9);
		double Walked = 0;
		for (int32 Index = 1; Index < From.Num(); ++Index)
		{
			const double Span = FVector2D::Distance(FVector2D(From[Index - 1]), FVector2D(From[Index]));
			if (Span > 0 && Walked + Span >= Distance)
			{
				const FVector2D Point = FMath::Lerp(FVector2D(From[Index - 1]), FVector2D(From[Index]), (Distance - Walked) / Span);
				return (Point - FVector2D(From[0])).GetSafeNormal();
			}
			Walked += Span;
		}
		return (FVector2D(From.Last()) - FVector2D(From[0])).GetSafeNormal();
	}

	bool IsLaidRoad(const FDreamCityNetwork& Network, const FDreamCitySubEdge& Edge)
	{
		const FDreamCityParentEdge& Parent = Network.ParentEdges[Edge.ParentIndex];
		return Parent.Kind == EDreamCityRoadKind::Road && !Parent.Source.IsValid();
	}

	/**
	 * The least angle, in degrees, at which a road a fill laid leaves a node from the road beside it, each measured towards
	 * where it runs Reach along; 360 when there is none.
	 */
	double LeastApproach(const FDreamCityNetwork& Network, const double Reach)
	{
		double Least = 360.0;
		for (const FDreamCityNode& Node : Network.Nodes)
		{
			TArray<TPair<double, bool>> Around;
			for (const FDreamCityNodeLink& Link : Node.Links)
			{
				const FDreamCitySubEdge& Edge = Network.SubEdges[Link.SubEdge];
				if (Network.ParentEdges[Edge.ParentIndex].Kind == EDreamCityRoadKind::Road)
				{
					const FVector2D Direction = Chord(Edge, Link.bLeaves, Reach);
					Around.Emplace(FMath::Atan2(Direction.Y, Direction.X), IsLaidRoad(Network, Edge));
				}
			}
			Around.Sort([](const TPair<double, bool>& A, const TPair<double, bool>& B) { return A.Key < B.Key; });
			for (int32 Index = 0; Around.Num() >= 2 && Index < Around.Num(); ++Index)
			{
				const TPair<double, bool>& A = Around[Index];
				const TPair<double, bool>& B = Around[(Index + 1) % Around.Num()];
				const double Gap = Index + 1 < Around.Num() ? B.Key - A.Key : B.Key + UE_DOUBLE_TWO_PI - A.Key;
				if (A.Value || B.Value)
				{
					Least = FMath::Min(Least, FMath::RadiansToDegrees(Gap));
				}
			}
		}
		return Least;
	}

	/**
	 * The most of its length, cm, that any road a fill laid runs alongside a road drawn by hand: within Angle of its direction
	 * and nearer than their surfaces and Clearance.
	 */
	double MostAlongside(const FDreamCityNetwork& Network, const double Angle, const double Clearance)
	{
		const double SineLimit = FMath::Sin(FMath::DegreesToRadians(Angle));
		double Most = 0;
		for (const FDreamCitySubEdge& Laid : Network.SubEdges)
		{
			if (!IsLaidRoad(Network, Laid))
			{
				continue;
			}
			double Along = 0;
			for (int32 Point = 1; Point < Laid.Points.Num(); ++Point)
			{
				const FVector2D A(Laid.Points[Point - 1]);
				const FVector2D B(Laid.Points[Point]);
				const double Span = FVector2D::Distance(A, B);
				if (Span <= 0)
				{
					continue;
				}
				const FVector2D Direction = (B - A) / Span;
				const int32 Steps = FMath::Max(1, FMath::CeilToInt32(Span / 100.0));
				for (int32 Sample = 0; Sample < Steps; ++Sample)
				{
					const FVector2D At = A + Direction * (Span * (Sample + 0.5) / Steps);
					bool bNear = false;
					for (const FDreamCitySubEdge& Drawn : Network.SubEdges)
					{
						const FDreamCityParentEdge& Parent = Network.ParentEdges[Drawn.ParentIndex];
						if (Parent.Kind != EDreamCityRoadKind::Road || !Parent.Source.IsValid())
						{
							continue;
						}
						const double Reach = Laid.Width * 0.5 + Laid.Sidewalk + Drawn.Width * 0.5 + Drawn.Sidewalk + Clearance;
						for (int32 Segment = 1; Segment < Drawn.Points.Num() && !bNear; ++Segment)
						{
							const FVector2D C(Drawn.Points[Segment - 1]);
							const FVector2D D(Drawn.Points[Segment]);
							const FVector2D Along2 = D - C;
							const double T = Along2.SizeSquared() > 0 ? FMath::Clamp(FVector2D::DotProduct(At - C, Along2) / Along2.SizeSquared(), 0.0, 1.0) : 0.0;
							bNear = FMath::Abs(FVector2D::CrossProduct(Direction, Along2.GetSafeNormal())) <= SineLimit && FVector2D::Distance(At, C + Along2 * T) < Reach;
						}
					}
					Along += bNear ? Span / Steps : 0.0;
				}
			}
			Most = FMath::Max(Most, Along);
		}
		return Most;
	}

	int32 Said(const FDreamCityLayout& Layout, const TCHAR* Code)
	{
		int32 Count = 0;
		for (const FDreamCityDiagnostic& Diagnostic : Layout.Diagnostics)
		{
			Count += Diagnostic.Code == Code ? 1 : 0;
		}
		return Count;
	}

	FDreamCityPipelineStep ConformStep()
	{
		FDreamCityPipelineStep Step;
		Step.Op = EDreamCityPipelineOp::Conform;
		Step.MinAngle = FMath::DegreesToRadians(40.0);
		Step.MaxTurn = FMath::DegreesToRadians(10.0);
		Step.Reach = 3000.0;
		Step.Clearance = 0;
		Step.MinLength = 600.0;
		return Step;
	}

	/** Two radials 60 degrees apart and two arcs between them, drawn by hand: the sector of a ring city. */
	TArray<FDreamCityRoad> SectorOfRings()
	{
		const auto Arc = [](const double Radius)
		{
			TArray<FVector2D> Points;
			for (int32 Step = 0; Step <= 13; ++Step)
			{
				Points.Add(Toward(FVector2D::ZeroVector, -2.5 + 5.0 * Step, Radius));
			}
			return Points;
		};
		return {
			MakeRoad(TEXT("Inner"), Arc(100.0), 14.0, 3.0, false, 0, TEXT("Avenue")),
			MakeRoad(TEXT("Outer"), Arc(220.0), 14.0, 3.0, false, 0, TEXT("Avenue")),
			MakeRoad(TEXT("RadialA"), { Toward(FVector2D::ZeroVector, 0.0, 85.0), Toward(FVector2D::ZeroVector, 0.0, 235.0) }, 14.0, 3.0, false, 0, TEXT("Avenue")),
			MakeRoad(TEXT("RadialB"), { Toward(FVector2D::ZeroVector, 60.0, 85.0), Toward(FVector2D::ZeroVector, 60.0, 235.0) }, 14.0, 3.0, false, 0, TEXT("Avenue")),
		};
	}
}

namespace DreamCityFitTests
{
	using namespace DreamCityPipelineTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPipelineJunctionRoomTest, "DreamCity.Layout.Pipeline.JunctionRoomLeavesOutARoadWhereJunctionsThatCannotMergeOverlap",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPipelineJunctionRoomTest::RunTest(const FString& Parameters)
{
	// An avenue across the square, and four-way crossings of laid streets on it at 100 m and at 120 m, the second's leaning
	// away: 20 m apart, where each needs more than 13 m of the avenue either side. Merged they would be six roads, more than a
	// junction may have.
	TArray<FDreamCityRoad> Roads = SquareOfAvenues();
	Roads.Add(MakeRoad(TEXT("Middle"), { FVector2D(-20, 100), FVector2D(220, 100) }, 12.0, 2.0, false, 0, TEXT("Avenue")));
	Roads.Add(LaidRoad(TEXT("S100"), { FVector2D(100, 0), FVector2D(100, 100) }));
	Roads.Add(LaidRoad(TEXT("N100"), { FVector2D(100, 100), FVector2D(100, 200) }));
	Roads.Add(LaidRoad(TEXT("S120"), { FVector2D(160, 0), FVector2D(120, 100) }));
	Roads.Add(LaidRoad(TEXT("N120"), { FVector2D(120, 100), FVector2D(160, 200) }));
	const FDreamCityNetwork Before = NetworkOfRoads(*this, Roads);

	FDreamCityPipelineStep Step;
	Step.Op = EDreamCityPipelineOp::JunctionRoom;
	FDreamCityNetwork After = Before;
	const FDreamCityPipelineResult Result = DreamCity::RefineNetwork(After, OneStep(Step), StreetClasses());
	const TArray<FString> Gone = LaidGone(After, Roads);
	AddInfo(FString::Printf(TEXT("left out: %s"), *FString::Join(Gone, TEXT(", "))));
	TestEqual(TEXT("one road of the four goes"), Gone.Num(), 1);
	TestEqual(TEXT("one sub-edge removed"), Result.Removed, 1);
	CheckKept(*this, Before, After);

	// Laid out, the crossings overlap and are refused when nothing is left out; with it, one is gone and the rest merge.
	FDreamCityLayoutInput Input;
	Input.City = TEXT("Room");
	Input.Roads = Roads;
	Input.Streets = StreetClasses();
	const FDreamCityLayout Plain = RunLayout(*this, Input);
	TestTrue(TEXT("without it, junctions overlap that may not be merged"), Said(Plain, TEXT("DCT5207")) > 0 && Said(Plain, TEXT("DCT5201")) > 0);
	Input.Pipeline = OneStep(Step);
	const FDreamCityLayout Roomy = RunLayout(*this, Input);
	TestEqual(TEXT("with it, no overlap is left (DCT5201)"), Said(Roomy, TEXT("DCT5201")), 0);
	TestEqual(TEXT("and none is refused (DCT5207)"), Said(Roomy, TEXT("DCT5207")), 0);
	const FString A = LayoutToJson(Roomy, 0);
	const FString B = LayoutToJson(RunLayout(*this, Input), 0);
	TestTrue(TEXT("the same layout to the bit"), A == B);

	// Roads drawn by hand are never left out: the same crossings drawn, nothing goes.
	TArray<FDreamCityRoad> Drawn = SquareOfAvenues();
	Drawn.Add(MakeRoad(TEXT("Middle"), { FVector2D(-20, 100), FVector2D(220, 100) }, 12.0, 2.0, false, 0, TEXT("Avenue")));
	for (const double X : { 100.0, 120.0 })
	{
		Drawn.Add(MakeRoad(FString::Printf(TEXT("Cross%.0f"), X), { FVector2D(X, 0), FVector2D(X, 100), FVector2D(X, 200) }, 8.0, 2.0));
	}
	const FDreamCityNetwork Fixed = NetworkOfRoads(*this, Drawn);
	FDreamCityNetwork Unchanged = Fixed;
	const FDreamCityPipelineResult FixedResult = DreamCity::RefineNetwork(Unchanged, OneStep(Step), StreetClasses());
	TestEqual(TEXT("junctions drawn by hand are left as drawn"), FixedResult.Removed, 0);
	TestEqual(TEXT("to the bit"), DumpNetwork(Unchanged), DumpNetwork(Fixed));

	// Laid out, the crossings drawn overlap; told Hand, one slides along the avenue until they do not, and that is said.
	FDreamCityLayoutInput DrawnInput;
	DrawnInput.City = TEXT("Room");
	DrawnInput.Roads = Drawn;
	DrawnInput.Streets = StreetClasses();
	DrawnInput.Pipeline = OneStep(Step);
	const FDreamCityLayout AsDrawn = RunLayout(*this, DrawnInput);
	TestTrue(TEXT("drawn, junctions overlap that may not be merged"), Said(AsDrawn, TEXT("DCT5207")) > 0 && Said(AsDrawn, TEXT("DCT5201")) > 0);
	FDreamCityPipelineStep HandRoom = Step;
	HandRoom.bHand = true;
	DrawnInput.Pipeline = OneStep(HandRoom);
	const FDreamCityLayout Slid = RunLayout(*this, DrawnInput);
	TestEqual(TEXT("told Hand, no overlap is left (DCT5201)"), Said(Slid, TEXT("DCT5201")), 0);
	TestEqual(TEXT("and none is refused (DCT5207)"), Said(Slid, TEXT("DCT5207")), 0);
	TestTrue(TEXT("a junction slid, and said"), Said(Slid, TEXT("DCT5208")) > 0);
	TestEqual(TEXT("nothing drawn left out"), Slid.Network.SubEdges.Num(), AsDrawn.Network.SubEdges.Num());
	TestTrue(TEXT("the same layout to the bit"), LayoutToJson(Slid, 0) == LayoutToJson(RunLayout(*this, DrawnInput), 0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPipelineJunctionNeedTest, "DreamCity.Layout.Pipeline.TwoJunctionsArePartedWhereNearerThanTheirNeedsAndNoFarther",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPipelineJunctionNeedTest::RunTest(const FString& Parameters)
{
	// Two laid streets crossing the middle avenue, square to it -- two four-way crossings, six roads were they merged, more than
	// a junction may have: what each takes of the avenue, as JunctionNeed says before either is made, is what JunctionRoom parts
	// them by -- a metre nearer than both ask, one goes; a metre farther, neither.
	const FDreamCityStreetSettings Streets = StreetClasses();
	const double Need = DreamCity::JunctionNeed(Streets, { TEXT("Avenue"), 1200.0, 200.0 }, FVector2D(1.0, 0.0), { TEXT("Local"), 800.0, 200.0 }, FVector2D(0.0, -1.0));
	AddInfo(FString::Printf(TEXT("a local square to the avenue takes %.2f m of it each way"), Need / 100.0));
	TestTrue(TEXT("more of it than the local is wide"), Need > 400.0);
	FDreamCityPipelineStep Step;
	Step.Op = EDreamCityPipelineOp::JunctionRoom;
	for (const double Apart : { 2.0 * Need + 100.0, 2.0 * Need - 100.0 })
	{
		TArray<FDreamCityRoad> Roads = SquareOfAvenues();
		Roads.Add(MakeRoad(TEXT("Middle"), { FVector2D(-20, 100), FVector2D(220, 100) }, 12.0, 2.0, false, 0, TEXT("Avenue")));
		Roads.Add(LaidRoad(TEXT("S100"), { FVector2D(80.0, 50.0), FVector2D(80.0, 150.0) }));
		Roads.Add(LaidRoad(TEXT("S120"), { FVector2D(80.0 + Apart / 100.0, 50.0), FVector2D(80.0 + Apart / 100.0, 150.0) }));
		FDreamCityNetwork Network = NetworkOfRoads(*this, Roads);
		const FDreamCityPipelineResult Result = DreamCity::RefineNetwork(Network, OneStep(Step), Streets);
		TestEqual(*FString::Printf(TEXT("%.2f m apart: %s"), Apart / 100.0, Apart < 2.0 * Need ? TEXT("parted") : TEXT("left as they are")), Result.Removed > 0, Apart < 2.0 * Need);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPipelineEdgeRoomTest, "DreamCity.Layout.Pipeline.TwoRoadsEndingOnTheTownsEdgeArePartedWhereNearerThanTheyTakeOfIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPipelineEdgeRoomTest::RunTest(const FString& Parameters)
{
	// Three avenues and the town's edge round a square, its south side the edge, where no junction is shaped nor merged. Two
	// local streets end on that side, one
	// leaning west at 75 degrees to it, the other east at 47: each takes 6 m of the edge, its half width and sidewalk. 6.3 m
	// apart they lie on each other, and one goes; 13 m apart, neither. Drawn by hand, neither goes however near. And a street
	// leaving the edge at 11 degrees with a square one 4.5 m beside it: one goes.
	const FDreamCityStreetSettings Streets = StreetClasses();
	FDreamCityPipelineStep Step;
	Step.Op = EDreamCityPipelineOp::JunctionRoom;
	const auto Square = []()
	{
		return TArray<FDreamCityRoad>{
			MakeBoundary(TEXT("Edge"), { FVector2D(-20, 0), FVector2D(220, 0), FVector2D(220, 240), FVector2D(-20, 240) }),
			MakeRoad(TEXT("North"), { FVector2D(-20, 200), FVector2D(220, 200) }, 12.0, 2.0, false, 0, TEXT("Avenue")),
			MakeRoad(TEXT("West"), { FVector2D(0, 0), FVector2D(0, 240) }, 12.0, 2.0, false, 0, TEXT("Avenue")),
			MakeRoad(TEXT("East"), { FVector2D(200, 0), FVector2D(200, 240) }, 12.0, 2.0, false, 0, TEXT("Avenue")),
		};
	};
	const FVector2D East(FMath::Cos(FMath::DegreesToRadians(47.0)), FMath::Sin(FMath::DegreesToRadians(47.0)));
	const auto Pair = [&](const double Apart, const bool bLaid)
	{
		TArray<FDreamCityRoad> Roads = Square();
		const TArray<FVector2D> West = { FVector2D(100, 0), FVector2D(100 - 200.0 / FMath::Tan(FMath::DegreesToRadians(75.0)), 200) };
		const FVector2D From(100 + Apart, 0);
		const TArray<FVector2D> Leaning = { From, From + East * ((200 - From.X) / East.X) };
		Roads.Add(bLaid ? LaidRoad(TEXT("L1"), West) : MakeRoad(TEXT("L1"), West, 8.0, 2.0, false, 0, TEXT("Local")));
		Roads.Add(bLaid ? LaidRoad(TEXT("L2"), Leaning) : MakeRoad(TEXT("L2"), Leaning, 8.0, 2.0, false, 0, TEXT("Local")));
		FDreamCityNetwork Network = NetworkOfRoads(*this, Roads);
		return DreamCity::RefineNetwork(Network, OneStep(Step), Streets).Removed;
	};
	TestTrue(TEXT("6.3 m apart, one goes"), Pair(6.3, true) > 0);
	TestEqual(TEXT("13 m apart, neither"), Pair(13.0, true), 0);
	TestEqual(TEXT("drawn by hand, neither"), Pair(6.3, false), 0);

	TArray<FDreamCityRoad> Roads = Square();
	const FVector2D Slant(FMath::Cos(FMath::DegreesToRadians(11.0)), FMath::Sin(FMath::DegreesToRadians(11.0)));
	Roads.Add(LaidRoad(TEXT("Shallow"), { FVector2D(100, 0), FVector2D(100, 0) + Slant * (100.0 / Slant.X) }));
	Roads.Add(LaidRoad(TEXT("Square"), { FVector2D(95.5, 0), FVector2D(95.5, 200) }));
	FDreamCityNetwork Network = NetworkOfRoads(*this, Roads);
	TestTrue(TEXT("a street at 11 degrees and a square one 4.5 m beside it: one goes"), DreamCity::RefineNetwork(Network, OneStep(Step), Streets).Removed > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPipelineConformThroughTest, "DreamCity.Layout.Pipeline.ConformBendsTheRoadEndingAtAJunctionNotThePieceOfTheRoadItMeets",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPipelineConformThroughTest::RunTest(const FString& Parameters)
{
	// A laid street across the square, another laid street crossing it at 110 m, and a third ending on it at 100 m, meeting it at
	// 29 degrees from the east: of the two a fill laid leaving that junction too close, the piece of the street it meets is
	// shorter, 10 m to the crossing, but runs on through the junction; the third ends there, and is the one bent or left out.
	TArray<FDreamCityRoad> Roads = SquareOfAvenues();
	Roads.Add(LaidRoad(TEXT("Through"), { FVector2D(0, 100), FVector2D(200, 100) }));
	Roads.Add(LaidRoad(TEXT("Long"), { FVector2D(110, 0), FVector2D(110, 200) }));
	Roads.Add(LaidRoad(TEXT("Stem"), { FVector2D(100, 100), FVector2D(190, 150) }));
	const FDreamCityNetwork Before = NetworkOfRoads(*this, Roads);
	FDreamCityNetwork After = Before;
	DreamCity::RefineNetwork(After, OneStep(ConformStep()), StreetClasses());
	// The street met still runs from the square's west road to its east one: every stretch of it there.
	const FDreamCityId Through = LaidRoadId(TEXT("Through"));
	double Length = 0;
	for (const FDreamCitySubEdge& Edge : After.SubEdges)
	{
		Length += Edge.Parent == Through ? FVector2D::Distance(FVector2D(Edge.Points[0]), FVector2D(Edge.Points.Last())) : 0.0;
	}
	TestTrue(*FString::Printf(TEXT("the street it meets, whole (%.1f m of 200)"), Length / 100.0), FMath::IsNearlyEqual(Length, 20000.0, 1.0));
	// The third no longer meets it there as it did: the stretch of it there bent away, or left out.
	const FDreamCityId Stem = LaidRoadId(TEXT("Stem"));
	const FVector2D Junction(10000.0, 10000.0);
	bool bAsItWas = false;
	for (const FDreamCitySubEdge& Edge : After.SubEdges)
	{
		const FDreamCitySubEdge* Was = Before.SubEdges.FindByPredicate([&Edge](const FDreamCitySubEdge& Each) { return Each.Id == Edge.Id; });
		bAsItWas |= Edge.Parent == Stem && Was && Was->Points == Edge.Points
			&& (FVector2D(Edge.Points[0]).Equals(Junction, 1.0) || FVector2D(Edge.Points.Last()).Equals(Junction, 1.0));
	}
	TestFalse(TEXT("the road ending there bent away, or left out there"), bAsItWas);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPipelineConformAnglesTest, "DreamCity.Layout.Pipeline.ConformBendsALaidRoadToMeetAtItsAngleOrLeavesItOut",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPipelineConformAnglesTest::RunTest(const FString& Parameters)
{
	// Off the south road: a laid road at 35 degrees that runs on to the east road, a square road across it, and a chain of two laid
	// roads, the first at 12 degrees, the second a dead end; and off the north road, a laid road at 15 degrees, a 4 m stub and a
	// 20 m dead end.
	TArray<FDreamCityRoad> Roads = SquareOfAvenues();
	Roads.Add(LaidRoad(TEXT("Shallow"), { FVector2D(150, 200), Toward(FVector2D(150, 200), 195.0, 150.0 / FMath::Cos(FMath::DegreesToRadians(15.0))) }));
	Roads.Add(LaidRoad(TEXT("Bendable"), { FVector2D(40, 0), Toward(FVector2D(40, 0), 35.0, 160.0 / FMath::Cos(FMath::DegreesToRadians(35.0))) }));
	Roads.Add(LaidRoad(TEXT("Square"), { FVector2D(170, 0), FVector2D(170, 200) }));
	const FVector2D Joint = Toward(FVector2D(15, 0), 12.0, 30.0);
	Roads.Add(LaidRoad(TEXT("Chain1"), { FVector2D(15, 0), Joint }));
	Roads.Add(LaidRoad(TEXT("Chain2"), { Joint, Joint + FVector2D(10, 50) }));
	Roads.Add(LaidRoad(TEXT("Nub"), { FVector2D(100, 200), FVector2D(100, 196) }));
	Roads.Add(LaidRoad(TEXT("Cul"), { FVector2D(60, 200), FVector2D(60, 180) }));
	const FDreamCityNetwork Before = NetworkOfRoads(*this, Roads);

	const FDreamCityPipelineStep Step = ConformStep();
	FDreamCityNetwork After = Before;
	const FDreamCityPipelineResult Result = DreamCity::RefineNetwork(After, OneStep(Step), StreetClasses());
	TestEqual(TEXT("the roads at 15 and 12 degrees go, the dead end they leave with them, and the stub; the long dead end stays"), LaidGone(After, Roads),
		TArray<FString>{ TEXT("Chain1"), TEXT("Chain2"), TEXT("Nub"), TEXT("Shallow") });
	TestEqual(TEXT("four sub-edges removed"), Result.Removed, 4);
	TestEqual(TEXT("the road at 35 degrees is bent"), Result.Moved, 1);
	CheckKept(*this, Before, After);

	// The bent road leaves the south road at 40 degrees, straight for its first 30 m, and from 50 m on it is where it was.
	const FDreamCityId Parent = LaidRoadId(TEXT("Bendable"));
	const FDreamCitySubEdge* Bent = nullptr;
	for (const FDreamCitySubEdge& Edge : After.SubEdges)
	{
		if (Edge.Parent == Parent && FVector2D::Distance(FVector2D(Edge.Points[0]), FVector2D(4000, 0)) < 1.0)
		{
			Bent = &Edge;
		}
	}
	if (!TestNotNull(TEXT("the road at 35 degrees, from the south road"), Bent))
	{
		return false;
	}
	const int32 Was = Before.FindSubEdge(Bent->Id);
	if (!TestTrue(TEXT("under the identity it had"), Was != INDEX_NONE))
	{
		return false;
	}
	const FVector2D Along = Chord(*Bent, true, 3000.0);
	TestTrue(FString::Printf(TEXT("it leaves at 40 degrees (%.2f)"), FMath::RadiansToDegrees(FMath::Atan2(Along.Y, Along.X))), FMath::RadiansToDegrees(FMath::Atan2(Along.Y, Along.X)) >= 39.7);
	TestTrue(TEXT("from where it did, to where it went"), Bent->Points[0] == Before.SubEdges[Was].Points[0] && Bent->Points.Last() == Before.SubEdges[Was].Points.Last());
	TestEqual(TEXT("its nodes stay where they were"), After.Nodes[Bent->StartNode].Position, Before.Nodes[Before.SubEdges[Was].StartNode].Position);
	bool bRejoins = true;
	for (const FVector& Point : Bent->Points)
	{
		const FVector2D Course = (FVector2D(Before.SubEdges[Was].Points.Last()) - FVector2D(Before.SubEdges[Was].Points[0])).GetSafeNormal();
		if (FVector2D::DotProduct(FVector2D(Point) - FVector2D(4000, 0), Course) > 5000.0 + 1.0)
		{
			bRejoins &= FMath::Abs(FVector2D::CrossProduct(FVector2D(Point) - FVector2D(4000, 0), Course)) < 1.0;
		}
	}
	TestTrue(TEXT("and beyond its first 50 m it runs where it ran"), bRejoins);

	// Every other road a fill laid that stays is exactly as it was, and the square one has no reason to change.
	bool bSame = true;
	for (const FDreamCitySubEdge& Edge : After.SubEdges)
	{
		const int32 Found = Before.FindSubEdge(Edge.Id);
		bSame &= Edge.Id == Bent->Id || (Found != INDEX_NONE && Before.SubEdges[Found].Points == Edge.Points);
	}
	TestTrue(TEXT("no other road is touched"), bSame);

	// Off, it changes nothing.
	FDreamCityPipelineStep Off = Step;
	Off.MinAngle = 0;
	Off.Clearance = 0;
	Off.MinLength = 0;
	FDreamCityNetwork Left = Before;
	DreamCity::RefineNetwork(Left, OneStep(Off), StreetClasses());
	TestEqual(TEXT("with no angle, no clearance and no stub length it changes nothing"), DumpNetwork(Left), DumpNetwork(Before));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPipelineConformConvergingTest, "DreamCity.Layout.Pipeline.ConformLeavesOutALaidDeadEndRunningIntoAnotherLaidRoad",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPipelineConformConvergingTest::RunTest(const FString& Parameters)
{
	// Across the square a laid road from the west road to the east; off the east road two laid dead ends running back along it
	// at 6 degrees, one coming within its surface -- 12 m apart at the east road, 4 m at its end -- and one 17 m from it all
	// along: their surfaces never meet, though they lie within Clearance of each other.
	TArray<FDreamCityRoad> Roads = SquareOfAvenues();
	Roads.Add(LaidRoad(TEXT("Through"), { FVector2D(0, 100), FVector2D(200, 100) }));
	Roads.Add(LaidRoad(TEXT("Converging"), { FVector2D(200, 112), FVector2D(120, 104) }));
	Roads.Add(LaidRoad(TEXT("Beside"), { FVector2D(200, 83), FVector2D(120, 83) }));
	const FDreamCityNetwork Before = NetworkOfRoads(*this, Roads);
	FDreamCityNetwork After = Before;
	FDreamCityPipelineStep Step = ConformStep();
	Step.Clearance = 800.0;
	const FDreamCityPipelineResult Result = DreamCity::RefineNetwork(After, OneStep(Step), StreetClasses());
	TestEqual(TEXT("the dead end running into the road across goes; the road across and the one beside it stay"), LaidGone(After, Roads), TArray<FString>{ TEXT("Converging") });
	TestEqual(TEXT("one sub-edge removed"), Result.Removed, 1);
	CheckKept(*this, Before, After);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPipelineConformOppositeTest, "DreamCity.Layout.Pipeline.ConformKeepsARoadLeavingTheEndOfAHandDrawnRoadNearlyOppositeIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPipelineConformOppositeTest::RunTest(const FString& Parameters)
{
	// An avenue drawn by hand from the east road 80 m into the square, ending at a junction with two roads a fill laid: one north
	// to the north road, one on to the west road, leaving the junction 159 degrees from the avenue -- its line 21 degrees off the
	// avenue's. Its first 22 m lie within the two surfaces and Clearance of the avenue's end, but it runs away from the avenue,
	// not along it: both roads a fill laid stay.
	TArray<FDreamCityRoad> Roads = SquareOfAvenues();
	Roads.Add(MakeRoad(TEXT("Spur"), { FVector2D(200, 100), FVector2D(120, 100) }, 12.0, 2.0, false, 0, TEXT("Avenue")));
	Roads.Add(LaidRoad(TEXT("Up"), { FVector2D(120, 100), FVector2D(120, 200) }));
	Roads.Add(LaidRoad(TEXT("Onward"), { FVector2D(120, 100), FVector2D(0, 55) }));
	const FDreamCityNetwork Before = NetworkOfRoads(*this, Roads);
	FDreamCityNetwork After = Before;
	FDreamCityPipelineStep Step = ConformStep();
	Step.Clearance = 800.0;
	const FDreamCityPipelineResult Result = DreamCity::RefineNetwork(After, OneStep(Step), StreetClasses());
	TestEqual(TEXT("both roads a fill laid at the avenue's end stay"), LaidGone(After, Roads), TArray<FString>());
	TestEqual(TEXT("none removed"), Result.Removed, 0);
	CheckKept(*this, Before, After);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPipelineConformSectorTest, "DreamCity.Layout.Pipeline.ConformFitsAGridToASectorBetweenTwoArcsAndTwoRadials",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPipelineConformSectorTest::RunTest(const FString& Parameters)
{
	// The sector's block, and a grid laid along its middle ray: its streets that run along the ray meet the radials at 30
	// degrees, and the ones across it run nearly along the arcs near their ends.
	TArray<FDreamCityRoad> Roads = SectorOfRings();
	const FDreamCityNetwork Drawn = NetworkOfRoads(*this, Roads);
	const FDreamCityBlocksResult Blocks = DreamCity::FindBlocks(Drawn);
	if (!TestEqual(TEXT("one block"), Blocks.Blocks.Num(), 1))
	{
		return false;
	}
	FDreamCityFillFrame Frame = DreamCity::FillFrameOf(Drawn, Blocks.Blocks[0], FDreamCityId(EDreamCityIdKind::District, 3), 5, true);
	Frame.Axis = FVector2D(FMath::Cos(FMath::DegreesToRadians(30.0)), FMath::Sin(FMath::DegreesToRadians(30.0)));
	FDreamCityGridSettings Grid;
	Grid.Cell = FVector2D(3200, 2700);
	Grid.Class = TEXT("Local");
	for (const FDreamCityFillRoad& Street : FillGrid(Frame, Grid).Roads)
	{
		FDreamCityRoad& Road = Roads.AddDefaulted_GetRef();
		Road.ParentEdge = Street.ParentEdge;
		Road.ParentRecipe = Street.Recipe;
		Road.Class = Street.Class;
		Road.Width = 800;
		Road.Sidewalk = 200;
		for (const FVector2D& Point : Street.Points)
		{
			Road.Points.Add(FVector(Point, 0.0));
		}
	}
	const FDreamCityNetwork Before = NetworkOfRoads(*this, Roads);
	int32 LaidBefore = 0;
	for (const FDreamCitySubEdge& Edge : Before.SubEdges)
	{
		LaidBefore += IsLaidRoad(Before, Edge) ? 1 : 0;
	}
	const double ApproachBefore = LeastApproach(Before, 3000.0);
	const double AlongsideBefore = MostAlongside(Before, 30.0, 800.0);
	AddInfo(FString::Printf(TEXT("%d laid sub-edges; least approach %.1f degrees, most alongside an arc %.1f m"), LaidBefore, ApproachBefore, AlongsideBefore / 100.0));
	TestTrue(TEXT("the grid meets a road at under 40 degrees"), ApproachBefore < 39.5);
	TestTrue(TEXT("and runs along an arc for 20 m or more"), AlongsideBefore >= 2000.0);

	FDreamCityPipelineStep Step = ConformStep();
	Step.Clearance = 800.0;
	FDreamCityNetwork After = Before;
	const FDreamCityPipelineResult Result = DreamCity::RefineNetwork(After, OneStep(Step), StreetClasses());
	int32 LaidAfter = 0;
	for (const FDreamCitySubEdge& Edge : After.SubEdges)
	{
		LaidAfter += IsLaidRoad(After, Edge) ? 1 : 0;
	}
	const double ApproachAfter = LeastApproach(After, 3000.0);
	const double AlongsideAfter = MostAlongside(After, 30.0, 800.0);
	AddInfo(FString::Printf(TEXT("%d removed, %d bent, %d laid sub-edges left; least approach %.1f degrees, most alongside an arc %.1f m"), Result.Removed, Result.Moved, LaidAfter, ApproachAfter, AlongsideAfter / 100.0));
	TestTrue(FString::Printf(TEXT("no road meets another at under 40 degrees (%.1f)"), ApproachAfter), ApproachAfter >= 39.5);
	TestTrue(FString::Printf(TEXT("none runs alongside an arc for 20 m (%.1f m)"), AlongsideAfter / 100.0), AlongsideAfter < 2000.0);
	TestTrue(TEXT("most of the grid stays"), LaidAfter * 10 >= LaidBefore * 6);
	CheckKept(*this, Before, After);

	FDreamCityNetwork Again = Before;
	DreamCity::RefineNetwork(Again, OneStep(Step), StreetClasses());
	TestEqual(TEXT("the same to the bit"), DumpNetwork(Again), DumpNetwork(After));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPipelineDefaultStepsTest, "DreamCity.Layout.Pipeline.ConformAndJunctionRoomRunUnlessACityNamesThem",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPipelineDefaultStepsTest::RunTest(const FString& Parameters)
{
	FDreamCityPipelineStep Realign;
	Realign.Op = EDreamCityPipelineOp::Realign;
	FDreamCityPipeline Mine;
	Mine.Steps.Add(Realign);
	const FDreamCityPipeline With = DreamCity::WithDefaultSteps(Mine);
	if (!TestEqual(TEXT("its own step, between Conform and JunctionRoom"), With.Steps.Num(), 3))
	{
		return false;
	}
	TestTrue(TEXT("Conform first, at 40 degrees"), With.Steps[0].Op == EDreamCityPipelineOp::Conform && FMath::IsNearlyEqual(With.Steps[0].MinAngle, FMath::DegreesToRadians(40.0)));
	TestTrue(TEXT("the city's step as it was"), With.Steps[1].Op == EDreamCityPipelineOp::Realign);
	TestTrue(TEXT("JunctionRoom last"), With.Steps[2].Op == EDreamCityPipelineOp::JunctionRoom);
	TestEqual(TEXT("a city with nothing to say gets both"), DreamCity::WithDefaultSteps(FDreamCityPipeline()).Steps.Num(), 2);

	FDreamCityPipelineStep Conform;
	Conform.Op = EDreamCityPipelineOp::Conform;
	Conform.MinAngle = 0;
	FDreamCityPipelineStep Room;
	Room.Op = EDreamCityPipelineOp::JunctionRoom;
	Room.Slack = 1e9;
	FDreamCityPipeline Named;
	Named.Steps = { Realign, Room, Conform };
	const FDreamCityPipeline Kept = DreamCity::WithDefaultSteps(Named);
	TestTrue(TEXT("a city that names them runs them where it wrote them, with its values"), Kept.Steps.Num() == 3 && Kept.Steps[1].Op == EDreamCityPipelineOp::JunctionRoom
		&& Kept.Steps[1].Slack == 1e9 && Kept.Steps[2].Op == EDreamCityPipelineOp::Conform && Kept.Steps[2].MinAngle == 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPipelineSectorCityTest, "DreamCity.Layout.Pipeline.ACityOfSectorsMeetsItsRoadsAtAnglesAndWithRoomForTheirJunctions",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPipelineSectorCityTest::RunTest(const FString& Parameters)
{
	// A ring city: three rings and six radials, each block grid-filled along the ring, as the plan of a radial city has it.
	FString Rings;
	for (const double Radius : { 120.0, 260.0, 400.0 })
	{
		FString Points;
		for (int32 Step = 0; Step <= 24; ++Step)
		{
			const FVector2D Point = Toward(FVector2D::ZeroVector, 15.0 * Step, Radius);
			Points += FString::Printf(TEXT("%s(%.1fm, %.1fm)"), Step ? TEXT(", ") : TEXT(""), Point.X, Point.Y);
		}
		Rings += FString::Printf(TEXT("        Ring%d = line(%s, Class = Ring);\n"), FMath::RoundToInt(Radius), *Points);
	}
	FString Radials;
	for (int32 Index = 0; Index < 6; ++Index)
	{
		const FVector2D From = Toward(FVector2D::ZeroVector, 60.0 * Index + 7.0, 120.0);
		const FVector2D To = Toward(FVector2D::ZeroVector, 60.0 * Index + 7.0, 470.0);
		Radials += FString::Printf(TEXT("        Spoke%d = line((%.1fm, %.1fm), (%.1fm, %.1fm), Class = Arterial);\n"), Index, From.X, From.Y, To.X, To.Y);
	}
	const FString Source = FString::Printf(TEXT(R"DCT(
city Radial(Seed = 4)
{
    Boundary = circle(Radius = 430m, Segments = 48);
    network {
%s%s
        class Ring     { Width = 20m; Sidewalk = 5m; Priority = 4; Corner = 10m; Crossing = 4m; }
        class Arterial { Width = 18m; Sidewalk = 4m; Priority = 3; Corner = 9m;  Crossing = 4m; }
        class Local    { Width = 8m;  Sidewalk = 2m; Priority = 1; Corner = 4.5m; Crossing = 2.5m; }
    }
    district Town {
        Fill = grid(Cell = (70m, 50m), Turn = follow(Ring), Jitter = 0.05, Class = Local);
        Lots = subdivide(Frontage = 14m .. 22m, MaxDepth = 24m, MinArea = 100m2);
    }
}
)DCT"), *Rings, *Radials);
	const FDreamCityDctResult Result = DreamCity::Dct::Compile(Source);
	for (const FDreamCityDiagnostic& Diagnostic : Result.Diagnostics)
	{
		AddInfo(Diagnostic.ToString());
	}
	if (!TestFalse(TEXT("it compiles"), Result.HasErrors()))
	{
		return false;
	}

	// Without the steps that run unless a city names them -- named, and told to do nothing -- the fills' roads overlap at the rings.
	FDreamCityDefinition Plain = Result.City;
	FDreamCityPipelineStep Off = ConformStep();
	Off.MinAngle = 0;
	Off.Clearance = 0;
	Off.MinLength = 0;
	Plain.Pipeline.Steps.Add(Off);
	FDreamCityPipelineStep NoRoom;
	NoRoom.Op = EDreamCityPipelineOp::JunctionRoom;
	NoRoom.Slack = 1e12;
	Plain.Pipeline.Steps.Add(NoRoom);
	const FDreamCityLayout Without = DreamCity::BuildCity(Plain);
	const FDreamCityLayout With = DreamCity::BuildCity(Result.City);
	int32 BadWithout = 0;
	int32 BadWith = 0;
	for (const TCHAR* Code : { TEXT("DCT5201"), TEXT("DCT5203"), TEXT("DCT5207") })
	{
		BadWithout += Said(Without, Code);
		BadWith += Said(With, Code);
	}
	AddInfo(FString::Printf(TEXT("junction warnings %d without the steps, %d with them; %d lots and %d without"), BadWithout, BadWith, With.Lots.Num(), Without.Lots.Num()));
	for (const FDreamCityDiagnostic& Diagnostic : With.Diagnostics)
	{
		if (Diagnostic.Code == TEXT("DCT5201") || Diagnostic.Code == TEXT("DCT5203") || Diagnostic.Code == TEXT("DCT5207"))
		{
			FString Where;
			for (const FDreamCityId& Id : Diagnostic.Ids)
			{
				const int32 Node = With.Network.FindNode(Id);
				const int32 SubEdge = With.Network.FindSubEdge(Id);
				if (Node != INDEX_NONE)
				{
					Where += FString::Printf(TEXT(" node (%.0f, %.0f) %d roads"), With.Network.Nodes[Node].Position.X / 100.0, With.Network.Nodes[Node].Position.Y / 100.0, With.Network.Nodes[Node].Links.Num());
				}
				else if (SubEdge != INDEX_NONE)
				{
					Where += FString::Printf(TEXT(" %s %s %.0f m"), With.Network.ParentEdges[With.Network.SubEdges[SubEdge].ParentIndex].Source.IsValid() ? TEXT("drawn") : TEXT("laid"),
						*With.Network.SubEdges[SubEdge].Class.ToString(), LengthOf(With.Network.SubEdges[SubEdge].Points) / 100.0);
				}
			}
			AddInfo(FString::Printf(TEXT("%s%s"), *Diagnostic.Code, *Where));
		}
	}
	TestTrue(TEXT("without them the city says something of its junctions"), BadWithout > 0);
	TestEqual(TEXT("with them no road meets another acutely (DCT5203)"), Said(With, TEXT("DCT5203")), 0);
	TestTrue(TEXT("and of the overlaps and refused merges it said, nine in ten are gone"), BadWith * 10 <= BadWithout);
	TestFalse(TEXT("laid out"), With.HasErrors());
	TestTrue(TEXT("and still has lots in most of what it had"), With.Lots.Num() * 10 >= Without.Lots.Num() * 8);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPipelineNarrowerFirstTest, "DreamCity.Layout.Pipeline.OfTwoRoadsOfOneRankTheNarrowerGivesWayBeforeTheShorter",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPipelineNarrowerFirstTest::RunTest(const FString& Parameters)
{
	// Off the south road, 10 degrees apart, two roads a fill laid of one class: a way on foot 3 m wide running 80 m, and a street
	// 8 m wide running 40 m. Of the two, the way on foot goes, though the street is the shorter.
	TArray<FDreamCityRoad> Roads = SquareOfAvenues();
	const auto At = [](const FVector2D& From, const double Degrees, const double Length)
	{
		return From + FVector2D(FMath::Cos(FMath::DegreesToRadians(Degrees)), FMath::Sin(FMath::DegreesToRadians(Degrees))) * Length;
	};
	FDreamCityRoad Way = LaidRoad(TEXT("Way"), { FVector2D(100, 0), At(FVector2D(100, 0), 80.0, 80.0) });
	Way.Width = 300.0;
	Way.Sidewalk = 0.0;
	Roads.Add(Way);
	Roads.Add(LaidRoad(TEXT("Street"), { FVector2D(100, 0), At(FVector2D(100, 0), 90.0, 40.0) }));
	const FDreamCityNetwork Before = NetworkOfRoads(*this, Roads);
	FDreamCityPipelineStep Step;
	Step.Op = EDreamCityPipelineOp::MinAngle;
	Step.MinAngle = FMath::DegreesToRadians(15.0);
	FDreamCityNetwork After = Before;
	DreamCity::RefineNetwork(After, OneStep(Step), StreetClasses());
	TestEqual(TEXT("the way on foot goes, not the shorter street"), LaidGone(After, Roads), TArray<FString>{ TEXT("Way") });
	CheckKept(*this, Before, After);

	// Of one width, the shorter goes, as before.
	Roads.Last(1).Width = Roads.Last().Width;
	const FDreamCityNetwork Even = NetworkOfRoads(*this, Roads);
	FDreamCityNetwork EvenAfter = Even;
	DreamCity::RefineNetwork(EvenAfter, OneStep(Step), StreetClasses());
	TestEqual(TEXT("of one width, the shorter goes"), LaidGone(EvenAfter, Roads), TArray<FString>{ TEXT("Street") });
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
