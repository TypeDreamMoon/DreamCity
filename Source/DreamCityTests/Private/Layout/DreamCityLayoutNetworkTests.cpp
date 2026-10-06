// Copyright DreamMoon. All Rights Reserved.

// The road network: authored roads fused by Path : To Clusters and read back as nodes and sub-edges, with the
// identities the stable identity rules define. Every expected identity here is rebuilt from its recipe with
// FDreamCityIdBuilder, independently of the code that made it.

#include "DreamCityRoadNetwork.h"
#include "Fixtures/DreamCityRoadFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLayoutNetworkTests
{
	using namespace DreamCityTests;

	/** The network of some roads, with a failure or an error reported on the test. */
	FDreamCityNetworkResult BuildNetwork(FAutomationTestBase& Test, const TArray<FDreamCityRoad>& Roads)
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

	const FDreamCityNode* NodeNear(const FDreamCityNetwork& Network, const FVector2D& Metres, const double Tolerance = 50.0)
	{
		for (const FDreamCityNode& Node : Network.Nodes)
		{
			if (FVector2D::Distance(FVector2D(Node.Position), Metres * 100.0) <= Tolerance)
			{
				return &Node;
			}
		}
		return nullptr;
	}

	FDreamCityId EndNode(const FDreamCityId& Edge, const TCHAR* Which)
	{
		return FDreamCityIdBuilder(EDreamCityIdKind::Node).Id(Edge).Text(Which).Build();
	}

	FDreamCityId CrossingNode(const FDreamCityId& A, const FDreamCityId& B, const int32 Ordinal)
	{
		const FDreamCityId& Smaller = A < B ? A : B;
		const FDreamCityId& Larger = A < B ? B : A;
		return FDreamCityIdBuilder(EDreamCityIdKind::Node).Id(Smaller).Id(Larger).Int(Ordinal).Build();
	}

	FDreamCityId SubEdgeId(const FDreamCityId& Parent, const FDreamCityId& NodeA, const FDreamCityId& NodeB)
	{
		const FDreamCityId& Smaller = NodeA < NodeB ? NodeA : NodeB;
		const FDreamCityId& Larger = NodeA < NodeB ? NodeB : NodeA;
		return FDreamCityIdBuilder(EDreamCityIdKind::Edge).Id(Parent).Id(Smaller).Id(Larger).Build();
	}
}

using namespace DreamCityTests;
using namespace DreamCityLayoutNetworkTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLayoutBendsTest, "DreamCity.Layout.Network.BendsAreGeometryAndOnlyCrossingsAndEndsAreNodes",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLayoutBendsTest::RunTest(const FString& Parameters)
{
	// A straight road and a bent one crossing it once, at (50, 0).
	const FDreamCityNetworkResult Result = BuildNetwork(*this, {
		MakeRoad(TEXT("A"), { FVector2D(0, 0), FVector2D(100, 0) }),
		MakeRoad(TEXT("B"), { FVector2D(50, -50), FVector2D(40, -20), FVector2D(60, 20), FVector2D(50, 50) }),
	});
	const FDreamCityNetwork& Network = Result.Network;
	const FDreamCityId A = ParentOf(TEXT("A"));
	const FDreamCityId B = ParentOf(TEXT("B"));

	TestEqual(TEXT("parent edges"), Network.ParentEdges.Num(), 2);
	TestEqual(TEXT("nodes: four road ends and the crossing, none at B's bends"), Network.Nodes.Num(), 5);
	TestEqual(TEXT("sub-edges: each road cut once"), Network.SubEdges.Num(), 4);

	const FDreamCityNode* Crossing = NodeNear(Network, FVector2D(50, 0));
	if (!TestNotNull(TEXT("a node where the roads cross"), Crossing))
	{
		return false;
	}
	TestEqual(TEXT("the crossing is H(Node, smaller, larger, 0)"), Crossing->Id, CrossingNode(A, B, 0));
	TestEqual(TEXT("it is a crossing"), Crossing->Kind, EDreamCityNodeKind::Crossing);
	TestEqual(TEXT("four sub-edges touch it"), Crossing->Links.Num(), 4);
	TestTrue(TEXT("A's start is H(Node, A, \"start\")"), Network.FindNode(EndNode(A, TEXT("start"))) != INDEX_NONE);
	TestTrue(TEXT("A's end is H(Node, A, \"end\")"), Network.FindNode(EndNode(A, TEXT("end"))) != INDEX_NONE);
	TestTrue(TEXT("B's start is H(Node, B, \"start\")"), Network.FindNode(EndNode(B, TEXT("start"))) != INDEX_NONE);
	TestTrue(TEXT("B's end is H(Node, B, \"end\")"), Network.FindNode(EndNode(B, TEXT("end"))) != INDEX_NONE);

	// B's first piece keeps its bend as geometry, in B's own direction.
	const int32 FirstOfB = Network.FindSubEdge(SubEdgeId(B, EndNode(B, TEXT("start")), Crossing->Id));
	if (TestTrue(TEXT("B's first sub-edge is H(Edge, B, start, crossing)"), FirstOfB != INDEX_NONE))
	{
		const FDreamCitySubEdge& SubEdge = Network.SubEdges[FirstOfB];
		TestEqual(TEXT("it runs from B's start, through its bend, to the crossing"), SubEdge.Points.Num(), 3);
		TestTrue(TEXT("its first point is B's start"), FVector2D(SubEdge.Points[0]).Equals(FVector2D(5000, -5000), 1.0));
		TestTrue(TEXT("its second is the bend"), FVector2D(SubEdge.Points[1]).Equals(FVector2D(4000, -2000), 1.0));
		TestEqual(TEXT("it starts at B's start node"), Network.Nodes[SubEdge.StartNode].Id, EndNode(B, TEXT("start")));
		TestEqual(TEXT("it starts where B does"), SubEdge.StartParam, 0.0, 1e-9);
		TestEqual(TEXT("it ends halfway along B's second segment"), SubEdge.EndParam, 1.5, 1e-6);
	}
	TestTrue(TEXT("A's second sub-edge is H(Edge, A, crossing, end)"), Network.FindSubEdge(SubEdgeId(A, Crossing->Id, EndNode(A, TEXT("end")))) != INDEX_NONE);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLayoutTwoCrossingsTest, "DreamCity.Layout.Network.TwoCrossingsOfOnePairAreNumberedAlongTheSmallerRoad",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLayoutTwoCrossingsTest::RunTest(const FString& Parameters)
{
	// B dips across A at x = 35 and comes back across at x = 165. Both roads run west to east, so whichever is
	// the smaller identity meets the western crossing first.
	const FDreamCityNetworkResult Result = BuildNetwork(*this, {
		MakeRoad(TEXT("A"), { FVector2D(0, 0), FVector2D(200, 0) }),
		MakeRoad(TEXT("B"), { FVector2D(20, -50), FVector2D(50, 50), FVector2D(150, 50), FVector2D(180, -50) }),
	});
	const FDreamCityId A = ParentOf(TEXT("A"));
	const FDreamCityId B = ParentOf(TEXT("B"));
	const FDreamCityNode* West = NodeNear(Result.Network, FVector2D(35, 0));
	const FDreamCityNode* East = NodeNear(Result.Network, FVector2D(165, 0));
	if (!TestNotNull(TEXT("the western crossing"), West) || !TestNotNull(TEXT("the eastern crossing"), East))
	{
		return false;
	}
	TestEqual(TEXT("the western crossing is k = 0"), West->Id, CrossingNode(A, B, 0));
	TestEqual(TEXT("the eastern crossing is k = 1"), East->Id, CrossingNode(A, B, 1));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLayoutJunctionTest, "DreamCity.Layout.Network.ThreeRoadsMeetingMakeOneJunctionNamedByTheirSet",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLayoutJunctionTest::RunTest(const FString& Parameters)
{
	// B and C both start on A at (50, 0).
	const FDreamCityNetworkResult Result = BuildNetwork(*this, {
		MakeRoad(TEXT("A"), { FVector2D(0, 0), FVector2D(100, 0) }),
		MakeRoad(TEXT("B"), { FVector2D(50, 0), FVector2D(50, 100) }),
		MakeRoad(TEXT("C"), { FVector2D(50, 0), FVector2D(0, -80) }),
	});
	const TArray<FDreamCityId> Set = { ParentOf(TEXT("A")), ParentOf(TEXT("B")), ParentOf(TEXT("C")) };
	const FDreamCityNode* Junction = NodeNear(Result.Network, FVector2D(50, 0));
	if (!TestNotNull(TEXT("the junction"), Junction))
	{
		return false;
	}
	TestEqual(TEXT("it is H(Node, {A, B, C})"), Junction->Id, FDreamCityIdBuilder(EDreamCityIdKind::Node).IdSet(Set).Build());
	TestEqual(TEXT("it is a junction"), Junction->Kind, EDreamCityNodeKind::Junction);
	TestEqual(TEXT("four sub-edges leave it"), Junction->Links.Num(), 4);
	TestEqual(TEXT("B and C start at the junction, not at end nodes of their own: A's two ends, B's and C's far ends, the junction"),
		Result.Network.Nodes.Num(), 5);

	// Counter-clockwise from +X: A east (0), B north (90), A west (180), C south-west.
	TArray<double> Angles;
	for (const FDreamCityNodeLink& Link : Junction->Links)
	{
		Angles.Add(Link.Angle);
	}
	TestTrue(TEXT("links are sorted counter-clockwise"), Angles.Num() == 4 && Angles[0] <= Angles[1] && Angles[1] <= Angles[2] && Angles[2] <= Angles[3]);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLayoutLayersTest, "DreamCity.Layout.Network.LayersNeverMeetAndHeightsAreKept",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLayoutLayersTest::RunTest(const FString& Parameters)
{
	// G climbs 10 m going east; H crosses it at 5 m, on the ground layer too; E passes over both at 8 m on layer 1.
	const FDreamCityNetworkResult Result = BuildNetwork(*this, {
		MakeRoad3D(TEXT("G"), { FVector(0, 0, 0), FVector(200, 0, 10) }, 10.0, 2.0, 0),
		MakeRoad3D(TEXT("H"), { FVector(50, -50, 5), FVector(50, 50, 5) }, 10.0, 2.0, 0),
		MakeRoad3D(TEXT("E"), { FVector(100, -100, 8), FVector(100, 100, 8) }, 10.0, 2.0, 1),
	});
	const FDreamCityNetwork& Network = Result.Network;
	const FDreamCityId G = ParentOf(TEXT("G"));
	const FDreamCityId H = ParentOf(TEXT("H"));
	const FDreamCityId E = ParentOf(TEXT("E"));

	TestNull(TEXT("no node where E passes over G"), NodeNear(Network, FVector2D(100, 0)));
	const FDreamCityNode* Crossing = NodeNear(Network, FVector2D(50, 0));
	if (TestNotNull(TEXT("G and H, on one layer, cross whatever their heights"), Crossing))
	{
		// G is 2.5 m up at x = 50, H 5 m: the node takes the smaller identity's height.
		const double Expected = G < H ? 250.0 : 500.0;
		TestEqual(TEXT("the node's height is the smaller road's"), Crossing->Position.Z, Expected, 0.01);
		for (const FDreamCityNodeLink& Link : Crossing->Links)
		{
			const FDreamCitySubEdge& SubEdge = Network.SubEdges[Link.SubEdge];
			const FVector& End = Link.bLeaves ? SubEdge.Points[0] : SubEdge.Points.Last();
			TestEqual(TEXT("each sub-edge keeps its own road's height at the node"), End.Z, SubEdge.Parent == G ? 250.0 : 500.0, 0.01);
		}
	}

	const int32 ElevatedStart = Network.FindNode(EndNode(E, TEXT("start")));
	if (TestTrue(TEXT("E has its start node"), ElevatedStart != INDEX_NONE))
	{
		TestEqual(TEXT("on layer 1"), Network.Nodes[ElevatedStart].Layer, 1);
		TestEqual(TEXT("at its height"), Network.Nodes[ElevatedStart].Position.Z, 800.0, 0.01);
	}
	int32 ElevatedSubEdges = 0;
	for (const FDreamCitySubEdge& SubEdge : Network.SubEdges)
	{
		if (SubEdge.Parent == E)
		{
			++ElevatedSubEdges;
			TestEqual(TEXT("E's sub-edge is on layer 1"), SubEdge.Layer, 1);
		}
		if (SubEdge.Parent == G && SubEdge.EndNode == Network.FindNode(EndNode(G, TEXT("end"))))
		{
			TestEqual(TEXT("G's last sub-edge ends 10 m up"), SubEdge.Points.Last().Z, 1000.0, 0.01);
		}
	}
	TestEqual(TEXT("E is one sub-edge: nothing on its layer cuts it"), ElevatedSubEdges, 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLayoutOverlapTest, "DreamCity.Layout.Network.OverlappingRoadsAreReportedAndTheSmallerTakesTheStretch",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLayoutOverlapTest::RunTest(const FString& Parameters)
{
	// A and B share x = 50 to 100.
	const FDreamCityNetworkResult Result = BuildNetwork(*this, {
		MakeRoad(TEXT("A"), { FVector2D(0, 0), FVector2D(100, 0) }),
		MakeRoad(TEXT("B"), { FVector2D(50, 0), FVector2D(150, 0) }),
	});
	const FDreamCityId A = ParentOf(TEXT("A"));
	const FDreamCityId B = ParentOf(TEXT("B"));
	const FDreamCityId& Smaller = A < B ? A : B;
	const FDreamCityId& Larger = A < B ? B : A;

	const FDreamCityDiagnostic* Overlap = Result.Diagnostics.FindByPredicate([](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Code == TEXT("DCT5101"); });
	if (TestNotNull(TEXT("the overlap is reported"), Overlap))
	{
		TestTrue(TEXT("naming the road that keeps the stretch first, then the other"), Overlap->Ids.Num() == 2 && Overlap->Ids[0] == Smaller && Overlap->Ids[1] == Larger);
	}

	bool bFound = false;
	for (const FDreamCitySubEdge& SubEdge : Result.Network.SubEdges)
	{
		for (int32 Point = 0; Point + 1 < SubEdge.Points.Num(); ++Point)
		{
			const FVector2D From(SubEdge.Points[Point]);
			const FVector2D To(SubEdge.Points[Point + 1]);
			if (FMath::Min(From.X, To.X) <= 7500.0 && FMath::Max(From.X, To.X) >= 7500.0)
			{
				bFound = true;
				TestEqual(TEXT("the shared stretch belongs to the smaller identity"), SubEdge.Parent, Smaller);
			}
		}
	}
	TestTrue(TEXT("the shared stretch is in the network once"), bFound);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLayoutLoneLoopTest, "DreamCity.Layout.Network.AClosedRoadMeetingNothingHasOneNodeAtItsFirstPoint",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLayoutLoneLoopTest::RunTest(const FString& Parameters)
{
	const FDreamCityNetworkResult Result = BuildNetwork(*this, {
		MakeRoad(TEXT("Ring"), { FVector2D(0, 0), FVector2D(100, 0), FVector2D(100, 100), FVector2D(0, 100) }, 10.0, 2.0, /*bClosed=*/true),
	});
	const FDreamCityNetwork& Network = Result.Network;
	const FDreamCityId Ring = ParentOf(TEXT("Ring"));
	if (!TestEqual(TEXT("one node"), Network.Nodes.Num(), 1) || !TestEqual(TEXT("one sub-edge"), Network.SubEdges.Num(), 1))
	{
		return false;
	}
	const FDreamCityNode& Node = Network.Nodes[0];
	TestEqual(TEXT("named like a road start"), Node.Id, EndNode(Ring, TEXT("start")));
	TestTrue(TEXT("at the ring's first point"), FVector2D(Node.Position).Equals(FVector2D::ZeroVector, 1.0));
	const FDreamCitySubEdge& SubEdge = Network.SubEdges[0];
	TestEqual(TEXT("the sub-edge runs from the node round to itself"), SubEdge.Id, SubEdgeId(Ring, Node.Id, Node.Id));
	TestEqual(TEXT("through every corner"), SubEdge.Points.Num(), 5);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
