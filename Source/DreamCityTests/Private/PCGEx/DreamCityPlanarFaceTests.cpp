// Copyright DreamMoon. All Rights Reserved.

// What DreamCity relies on in PCGEx's planar face enumerator, pinned down as tests.
//
// Blocks are the faces of the planarized road graph. The enumerator has a build path that takes plain
// node positions and node-pair edges -- no cluster, no point data, no PCG context -- which is what lets
// the compiler call it as a library. These tests fix the behaviour DreamCity builds on, so a rebase
// onto a newer PCGEx that changes any of it goes red here first:
//   - one face per block, plus the unbounded outside, wound the other way round: in X/Y terms a block has a
//     negative signed area (clockwise with X right and Y up, which is counter-clockwise in the editor's
//     top view, where X points up and Y right) and an outside a positive one;
//   - face indices follow the edge order and mean nothing, while the boundary of a face does not change
//     when the graph is renumbered -- which is why a block's identity is its boundary edges;
//   - a dead-end street leaves a spike (the dead end is walked out and back) inside its block's loop;
//   - a component not connected to the rest shows up with an outside face of its own, and the block around
//     it does not know it has a hole;
//   - the same input enumerates to the same faces, node for node.

#include "Clusters/Artifacts/PCGExPlanarFaceEnumerator.h"
#include "Misc/AutomationTest.h"
#include "PCGExH.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityPlanarFaceTests
{
	struct FRoadGraph
	{
		TArray<FVector2D> Nodes;
		TArray<TPair<int32, int32>> Edges;

		int32 AddNode(const FVector2D& Position)
		{
			return Nodes.Add(Position);
		}

		void AddEdge(const int32 A, const int32 B)
		{
			Edges.Emplace(A, B);
		}
	};

	struct FFace
	{
		TArray<int32> Nodes;
		double SignedArea = 0;
	};

	struct FFaces
	{
		TArray<FFace> Faces;
		int32 WrapperIndex = INDEX_NONE;
	};

	/** A grid of Columns x Rows street intersections, Spacing apart, with every street segment. */
	FRoadGraph MakeGrid(const int32 Columns, const int32 Rows, const double Spacing)
	{
		FRoadGraph Graph;
		for (int32 Row = 0; Row < Rows; ++Row)
		{
			for (int32 Column = 0; Column < Columns; ++Column)
			{
				Graph.AddNode(FVector2D(Column * Spacing, Row * Spacing));
			}
		}
		for (int32 Row = 0; Row < Rows; ++Row)
		{
			for (int32 Column = 0; Column < Columns; ++Column)
			{
				const int32 Node = Row * Columns + Column;
				if (Column + 1 < Columns) { Graph.AddEdge(Node, Node + 1); }
				if (Row + 1 < Rows) { Graph.AddEdge(Node, Node + Columns); }
			}
		}
		return Graph;
	}

	double SignedAreaOf(const TArray<FVector2D>& Polygon)
	{
		double Sum = 0;
		for (int32 Index = 0; Index < Polygon.Num(); ++Index)
		{
			const FVector2D& A = Polygon[Index];
			const FVector2D& B = Polygon[(Index + 1) % Polygon.Num()];
			Sum += A.X * B.Y - B.X * A.Y;
		}
		return Sum * 0.5;
	}

	/** Runs the cluster-free build and enumerates every face, the outside included. */
	FFaces Enumerate(const FRoadGraph& Graph)
	{
		TArray<uint64> EdgeKeys;
		EdgeKeys.Reserve(Graph.Edges.Num());
		for (const TPair<int32, int32>& Edge : Graph.Edges)
		{
			EdgeKeys.Add(PCGEx::H64(Edge.Key, Edge.Value));
		}

		const TSharedRef<PCGExClusters::FPlanarFaceEnumerator> Enumerator = MakeShared<PCGExClusters::FPlanarFaceEnumerator>();
		Enumerator->Build(Graph.Nodes.Num(), EdgeKeys, MakeShared<TArray<FVector2D>>(Graph.Nodes));

		FFaces Result;
		TArray<FVector2D> Polygon;
		for (const PCGExClusters::FRawFace& RawFace : Enumerator->EnumerateRawFaces())
		{
			FFace& Face = Result.Faces.AddDefaulted_GetRef();
			Face.Nodes = RawFace.Nodes;
			Enumerator->GetFacePolygon(RawFace.FaceIndex, Polygon);
			Face.SignedArea = SignedAreaOf(Polygon);
		}
		Result.WrapperIndex = Enumerator->GetWrapperFaceIndex();
		return Result;
	}

	/**
	 * A face's boundary as a set of street segments named by their end positions rather than by node
	 * indices, so it survives renumbering. Positions are integral in these tests, so they compare exactly.
	 */
	FString BoundaryKey(const FRoadGraph& Graph, const FFace& Face)
	{
		TArray<FString> Segments;
		for (int32 Index = 0; Index < Face.Nodes.Num(); ++Index)
		{
			const FVector2D& A = Graph.Nodes[Face.Nodes[Index]];
			const FVector2D& B = Graph.Nodes[Face.Nodes[(Index + 1) % Face.Nodes.Num()]];
			const FString Left = FString::Printf(TEXT("(%.0f,%.0f)"), A.X, A.Y);
			const FString Right = FString::Printf(TEXT("(%.0f,%.0f)"), B.X, B.Y);
			Segments.Add(Left < Right ? Left + Right : Right + Left);
		}
		Segments.Sort();
		return FString::Join(Segments, TEXT(" "));
	}

	/** Faces wound the way an outside is: positive signed area in X/Y terms. */
	int32 CountOutsides(const FFaces& Faces)
	{
		int32 Count = 0;
		for (const FFace& Face : Faces.Faces)
		{
			Count += Face.SignedArea > 0 ? 1 : 0;
		}
		return Count;
	}
}

using namespace DreamCityPlanarFaceTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFacesOfAGridTest, "DreamCity.PCGEx.PlanarFaces.AGridGivesOneFacePerBlockAndTheOutside",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFacesOfAGridTest::RunTest(const FString& Parameters)
{
	// Four streets each way, 100 apart: nine blocks.
	const FFaces Faces = Enumerate(MakeGrid(4, 4, 100.0));

	TestEqual(TEXT("faces, the outside included"), Faces.Faces.Num(), 10);
	if (!TestTrue(TEXT("the outside is found"), Faces.Faces.IsValidIndex(Faces.WrapperIndex)))
	{
		return false;
	}
	TestEqual(TEXT("the outside encloses the grid, wound the outside way"), Faces.Faces[Faces.WrapperIndex].SignedArea, 90000.0, 1e-6);

	for (int32 Index = 0; Index < Faces.Faces.Num(); ++Index)
	{
		if (Index == Faces.WrapperIndex)
		{
			continue;
		}
		const FFace& Face = Faces.Faces[Index];
		TestEqual(FString::Printf(TEXT("block %d is a square of the grid, wound the block way"), Index), Face.SignedArea, -10000.0, 1e-6);
		TestEqual(FString::Printf(TEXT("block %d has four corners"), Index), Face.Nodes.Num(), 4);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFacesSurviveRenumberingTest, "DreamCity.PCGEx.PlanarFaces.RenumberingMovesFaceIndicesButNotBoundaries",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFacesSurviveRenumberingTest::RunTest(const FString& Parameters)
{
	const FRoadGraph Original = MakeGrid(4, 4, 100.0);

	// The same streets with the nodes numbered backwards, the edges listed backwards, and every edge
	// written from its other end.
	FRoadGraph Renumbered;
	const int32 NumNodes = Original.Nodes.Num();
	for (int32 Index = NumNodes - 1; Index >= 0; --Index)
	{
		Renumbered.AddNode(Original.Nodes[Index]);
	}
	for (int32 Index = Original.Edges.Num() - 1; Index >= 0; --Index)
	{
		const TPair<int32, int32>& Edge = Original.Edges[Index];
		Renumbered.AddEdge(NumNodes - 1 - Edge.Value, NumNodes - 1 - Edge.Key);
	}

	const FFaces Before = Enumerate(Original);
	const FFaces After = Enumerate(Renumbered);
	if (!TestEqual(TEXT("same number of faces"), After.Faces.Num(), Before.Faces.Num()))
	{
		return false;
	}

	TArray<FString> BeforeKeys;
	TArray<FString> AfterKeys;
	int32 SameIndexSameBoundary = 0;
	for (int32 Index = 0; Index < Before.Faces.Num(); ++Index)
	{
		BeforeKeys.Add(BoundaryKey(Original, Before.Faces[Index]));
		AfterKeys.Add(BoundaryKey(Renumbered, After.Faces[Index]));
		SameIndexSameBoundary += BeforeKeys.Last() == AfterKeys.Last() ? 1 : 0;
	}

	// The faces are the same faces...
	TArray<FString> SortedBefore = BeforeKeys;
	TArray<FString> SortedAfter = AfterKeys;
	SortedBefore.Sort();
	SortedAfter.Sort();
	TestTrue(TEXT("renumbering yields the same set of face boundaries"), SortedBefore == SortedAfter);

	// ...but not under the same indices, so nothing may be keyed on a face index.
	TestTrue(TEXT("face indices follow the input order"), SameIndexSameBoundary < Before.Faces.Num());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDeadEndSpikeTest, "DreamCity.PCGEx.PlanarFaces.ADeadEndIsWalkedOutAndBackInsideItsBlock",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDeadEndSpikeTest::RunTest(const FString& Parameters)
{
	// One block, 100 square, with a dead-end lane running 40 into it from the middle of its south side.
	FRoadGraph Graph;
	const int32 SW = Graph.AddNode(FVector2D(0, 0));
	const int32 S = Graph.AddNode(FVector2D(50, 0));
	const int32 SE = Graph.AddNode(FVector2D(100, 0));
	const int32 NE = Graph.AddNode(FVector2D(100, 100));
	const int32 NW = Graph.AddNode(FVector2D(0, 100));
	const int32 End = Graph.AddNode(FVector2D(50, 40));
	Graph.AddEdge(SW, S);
	Graph.AddEdge(S, SE);
	Graph.AddEdge(SE, NE);
	Graph.AddEdge(NE, NW);
	Graph.AddEdge(NW, SW);
	Graph.AddEdge(S, End);

	const FFaces Faces = Enumerate(Graph);
	TestEqual(TEXT("the lane adds no face: the block and the outside"), Faces.Faces.Num(), 2);

	const FFace* Block = nullptr;
	for (int32 Index = 0; Index < Faces.Faces.Num(); ++Index)
	{
		if (Index != Faces.WrapperIndex)
		{
			Block = &Faces.Faces[Index];
		}
	}
	if (!TestNotNull(TEXT("the block"), Block))
	{
		return false;
	}

	// Five corners plus the lane walked out and back: S, End, S appear in sequence.
	TestEqual(TEXT("the block's loop visits the lane's junction twice"), Block->Nodes.FilterByPredicate([S](const int32 Node) { return Node == S; }).Num(), 2);
	TestTrue(TEXT("the lane's end is in the block's loop"), Block->Nodes.Contains(End));
	TestEqual(TEXT("walking the lane out and back encloses nothing"), Block->SignedArea, -10000.0, 1e-6);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDisconnectedIslandTest, "DreamCity.PCGEx.PlanarFaces.ADisconnectedLoopIsAFaceOfItsOwnAndLeavesNoHole",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDisconnectedIslandTest::RunTest(const FString& Parameters)
{
	// Nine blocks, and inside the middle one a 20-square loop that touches no street -- a ring road
	// around a plaza drawn on its own, say.
	FRoadGraph Graph = MakeGrid(4, 4, 100.0);
	const int32 A = Graph.AddNode(FVector2D(140, 140));
	const int32 B = Graph.AddNode(FVector2D(160, 140));
	const int32 C = Graph.AddNode(FVector2D(160, 160));
	const int32 D = Graph.AddNode(FVector2D(140, 160));
	Graph.AddEdge(A, B);
	Graph.AddEdge(B, C);
	Graph.AddEdge(C, D);
	Graph.AddEdge(D, A);

	const FFaces Faces = Enumerate(Graph);

	// Nine blocks and the outside, plus the loop's inside and the loop's own outside.
	TestEqual(TEXT("faces"), Faces.Faces.Num(), 12);
	TestEqual(TEXT("two outsides: the grid's and the loop's"), CountOutsides(Faces), 2);
	if (TestTrue(TEXT("the outside is found"), Faces.Faces.IsValidIndex(Faces.WrapperIndex)))
	{
		TestEqual(TEXT("the reported outside is the grid's, not the loop's"), Faces.Faces[Faces.WrapperIndex].SignedArea, 90000.0, 1e-6);
	}

	// The middle block keeps its full area: the enumerator does not attach the loop to it as a hole.
	int32 FullSizeBlocks = 0;
	for (const FFace& Face : Faces.Faces)
	{
		FullSizeBlocks += FMath::IsNearlyEqual(Face.SignedArea, -10000.0, 1e-6) ? 1 : 0;
	}
	TestEqual(TEXT("all nine blocks keep their full area"), FullSizeBlocks, 9);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFacesAreRepeatableTest, "DreamCity.PCGEx.PlanarFaces.TheSameInputGivesTheSameFacesEveryTime",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFacesAreRepeatableTest::RunTest(const FString& Parameters)
{
	const FRoadGraph Graph = MakeGrid(12, 9, 73.5);
	const FFaces First = Enumerate(Graph);
	for (int32 Run = 1; Run < 10; ++Run)
	{
		const FFaces Again = Enumerate(Graph);
		if (!TestEqual(FString::Printf(TEXT("run %d face count"), Run), Again.Faces.Num(), First.Faces.Num()))
		{
			return false;
		}
		for (int32 Index = 0; Index < First.Faces.Num(); ++Index)
		{
			if (Again.Faces[Index].Nodes != First.Faces[Index].Nodes)
			{
				AddError(FString::Printf(TEXT("run %d: face %d walks a different loop"), Run, Index));
				return false;
			}
		}
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
