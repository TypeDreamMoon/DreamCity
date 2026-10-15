// Copyright DreamMoon. All Rights Reserved.

// The network's pipeline, each operator on a small network drawn for it inside a square of roads drawn by hand: what
// it removes or moves is what it says, every sub-edge and node that stays keeps its identity, and the roads drawn by
// hand keep every point. What an operator cannot do is reported; the same network refines to the same result to the
// bit; and a layout with a pipeline keeps no identity of what it left out.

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
					TEXT("Shallow"), TEXT("Steep"), TEXT("SouthStreet"), TEXT("NorthStreet"), TEXT("S100"), TEXT("N100"), TEXT("S120"), TEXT("N120") })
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
	 * road drawn by hand is still there with every point where it was, and so is every node such a road reaches.
	 */
	void CheckKept(FAutomationTestBase& Test, const FDreamCityNetwork& Before, const FDreamCityNetwork& After)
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
				bDrawn &= Found != INDEX_NONE && After.SubEdges[Found].Points == Edge.Points
					&& After.Nodes[After.SubEdges[Found].StartNode].Position == Before.Nodes[Edge.StartNode].Position
					&& After.Nodes[After.SubEdges[Found].EndNode].Position == Before.Nodes[Edge.EndNode].Position;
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

using namespace DreamCityPipelineTests;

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

namespace DreamCityFitTests
{
	using namespace DreamCityTests;
	using namespace DreamCityPipelineTests;

	int32 Said(const FDreamCityLayout& Layout, const TCHAR* Code)
	{
		int32 Count = 0;
		for (const FDreamCityDiagnostic& Diagnostic : Layout.Diagnostics)
		{
			Count += Diagnostic.Code == Code ? 1 : 0;
		}
		return Count;
	}

}

using namespace DreamCityFitTests;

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
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
