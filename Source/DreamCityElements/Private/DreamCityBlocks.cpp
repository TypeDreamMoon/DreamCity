// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityBlocks.h"

#include "Algo/Reverse.h"
#include "Clusters/Artifacts/PCGExPlanarFaceEnumerator.h"
#include "DreamCityGeometry.h"
#include "DreamCityLayoutIds.h"
#include "DreamCityRoadNetwork.h"
#include "PCGExH.h"

namespace DreamCityBlocksPrivate
{
	/** Faces with a signed area above this (cm^2, X/Y terms) are outsides: the enumerator winds blocks the
	 *  other way (Docs/PCGEx.md), and a tree's only face encloses nothing. */
	constexpr double OutsideAreaFloor = -1.0;

	/** Ties between blocks are broken on centroids quantised to this, cm. */
	constexpr double TieQuantum = 100.0;

	/** The ground layer as a plain graph: every node, and every bend of every sub-edge, a vertex. */
	struct FFineGraph
	{
		TArray<FVector2D> Positions;
		TArray<uint64> EdgeKeys;

		/** Directed edge H64(from, to) to the sub-edge it belongs to and whether it runs along its points. */
		TMap<uint64, TPair<int32, bool>> DirectedToSubEdge;

		/** Union-find parents, for connected components. */
		TArray<int32> Component;

		int32 Find(int32 Vertex)
		{
			while (Component[Vertex] != Vertex)
			{
				Component[Vertex] = Component[Component[Vertex]];
				Vertex = Component[Vertex];
			}
			return Vertex;
		}

		void Join(const int32 A, const int32 B)
		{
			const int32 RootA = Find(A);
			const int32 RootB = Find(B);
			if (RootA != RootB)
			{
				// The smaller root wins, so components do not depend on the order edges are joined in.
				Component[FMath::Max(RootA, RootB)] = FMath::Min(RootA, RootB);
			}
		}
	};

	FFineGraph BuildFineGraph(const FDreamCityNetwork& Network)
	{
		FFineGraph Graph;
		TArray<int32> VertexOfNode;
		VertexOfNode.Init(INDEX_NONE, Network.Nodes.Num());
		for (int32 Node = 0; Node < Network.Nodes.Num(); ++Node)
		{
			if (Network.Nodes[Node].Layer == 0)
			{
				VertexOfNode[Node] = Graph.Positions.Add(FVector2D(Network.Nodes[Node].Position));
			}
		}
		for (int32 SubEdgeIndex = 0; SubEdgeIndex < Network.SubEdges.Num(); ++SubEdgeIndex)
		{
			const FDreamCitySubEdge& SubEdge = Network.SubEdges[SubEdgeIndex];
			if (SubEdge.Layer != 0)
			{
				continue;
			}
			int32 Previous = VertexOfNode[SubEdge.StartNode];
			for (int32 Point = 1; Point < SubEdge.Points.Num(); ++Point)
			{
				const int32 Current = Point == SubEdge.Points.Num() - 1 ? VertexOfNode[SubEdge.EndNode] : Graph.Positions.Add(FVector2D(SubEdge.Points[Point]));
				if (Current != Previous)
				{
					Graph.EdgeKeys.Add(PCGEx::H64(Previous, Current));
					Graph.DirectedToSubEdge.Add(PCGEx::H64(Previous, Current), TPair<int32, bool>(SubEdgeIndex, true));
					Graph.DirectedToSubEdge.Add(PCGEx::H64(Current, Previous), TPair<int32, bool>(SubEdgeIndex, false));
				}
				Previous = Current;
			}
		}
		Graph.Component.SetNum(Graph.Positions.Num());
		for (int32 Vertex = 0; Vertex < Graph.Positions.Num(); ++Vertex)
		{
			Graph.Component[Vertex] = Vertex;
		}
		for (const uint64 Key : Graph.EdgeKeys)
		{
			uint32 A = 0;
			uint32 B = 0;
			PCGEx::H64(Key, A, B);
			Graph.Join(A, B);
		}
		return Graph;
	}

	struct FRawBlockFace
	{
		TArray<int32> Loop;
		double SignedArea = 0;
		int32 Component = INDEX_NONE;
		FBox2D Bounds = FBox2D(ForceInit);
	};

	TArray<FVector2D> LoopPositions(const FFineGraph& Graph, const TArray<int32>& Loop)
	{
		TArray<FVector2D> Points;
		Points.Reserve(Loop.Num());
		for (const int32 Vertex : Loop)
		{
			Points.Add(Graph.Positions[Vertex]);
		}
		return Points;
	}

	/**
	 * Whether a face is water or wall: most of it inside a shore or between a wall's faces. A shore can run beside a
	 * road for a long way and the two cross where they meet the coast, so a face's outline weaves between them and one
	 * point near an edge cannot tell; its area can.
	 */
	bool InWater(const DreamCityGeometry::FPolygon& Face, TConstArrayView<DreamCityGeometry::FPolygon> Water)
	{
		const double Area = DreamCityGeometry::PolygonArea(Face);
		if (Area <= 0)
		{
			return false;
		}
		double Wet = 0;
		for (const DreamCityGeometry::FPolygon& Piece : DreamCityGeometry::Intersection({ Face }, Water))
		{
			Wet += FMath::Abs(Piece.SignedArea());
		}
		return Wet > Area * 0.5;
	}

	/** A wall's faces as the land between them: each outer face, wound counter-clockwise, with the inner faces, wound
	 *  clockwise, that lie in it as its holes; an inner face goes to the smallest outer face it lies in. */
	TArray<DreamCityGeometry::FPolygon> WallLand(TConstArrayView<TArray<FVector2D>> Faces)
	{
		TArray<int32> Outer;
		for (int32 Index = 0; Index < Faces.Num(); ++Index)
		{
			if (DreamCityGeometry::SignedArea(Faces[Index]) > 0)
			{
				Outer.Add(Index);
			}
		}
		TArray<DreamCityGeometry::FPolygon> Land;
		for (const int32 Index : Outer)
		{
			Land.Add(DreamCityGeometry::RingPolygon(Faces[Index]));
		}
		for (int32 Index = 0; Index < Faces.Num(); ++Index)
		{
			if (DreamCityGeometry::SignedArea(Faces[Index]) >= 0 || Faces[Index].IsEmpty())
			{
				continue;
			}
			int32 Holder = INDEX_NONE;
			for (int32 Candidate = 0; Candidate < Outer.Num(); ++Candidate)
			{
				const TArray<FVector2D>& Ring = Faces[Outer[Candidate]];
				if (DreamCityGeometry::PointInRing(Faces[Index][0], Ring)
					&& (Holder == INDEX_NONE || DreamCityGeometry::SignedArea(Ring) < DreamCityGeometry::SignedArea(Faces[Outer[Holder]])))
				{
					Holder = Candidate;
				}
			}
			if (Holder != INDEX_NONE)
			{
				Land[Holder].AddHole(UE::Geometry::FPolygon2d(Faces[Index]), /*bCheckContainment=*/false, /*bCheckOrientation=*/false);
			}
		}
		return Land;
	}

	FVector2D PointInside(const FFineGraph& Graph, const TArray<int32>& Loop)
	{
		int32 Longest = 0;
		double LongestLength = -1;
		for (int32 Index = 0; Index < Loop.Num(); ++Index)
		{
			const double Length = FVector2D::DistSquared(Graph.Positions[Loop[Index]], Graph.Positions[Loop[(Index + 1) % Loop.Num()]]);
			if (Length > LongestLength)
			{
				LongestLength = Length;
				Longest = Index;
			}
		}
		const FVector2D A = Graph.Positions[Loop[Longest]];
		const FVector2D B = Graph.Positions[Loop[(Longest + 1) % Loop.Num()]];
		const FVector2D Along = (B - A).GetSafeNormal();
		return (A + B) * 0.5 + FVector2D(Along.Y, -Along.X);
	}
}

namespace DreamCity
{
	FDreamCityBlocksResult FindBlocks(const FDreamCityNetwork& Network, const bool bRecordRecipes)
	{
		using namespace DreamCityBlocksPrivate;
		FDreamCityBlocksResult Result;

		FFineGraph Graph = BuildFineGraph(Network);
		if (Graph.EdgeKeys.IsEmpty())
		{
			return Result;
		}

		const TSharedRef<PCGExClusters::FPlanarFaceEnumerator> Enumerator = MakeShared<PCGExClusters::FPlanarFaceEnumerator>();
		Enumerator->Build(Graph.Positions.Num(), Graph.EdgeKeys, MakeShared<TArray<FVector2D>>(Graph.Positions));

		TArray<FRawBlockFace> Faces;
		for (const PCGExClusters::FRawFace& RawFace : Enumerator->EnumerateRawFaces())
		{
			if (RawFace.Nodes.Num() < 2)
			{
				continue;
			}
			FRawBlockFace& Face = Faces.AddDefaulted_GetRef();
			Face.Loop = RawFace.Nodes;
			const TArray<FVector2D> Points = LoopPositions(Graph, Face.Loop);
			Face.SignedArea = DreamCityGeometry::SignedArea(Points);
			Face.Component = Graph.Find(Face.Loop[0]);
			for (const FVector2D& Point : Points)
			{
				Face.Bounds += Point;
			}
		}

		// The boundary: a face outside every boundary ring is not a block, and neither is one inside a shore or between a
		// wall's faces.
		TArray<TArray<FVector2D>> BoundaryRings;
		TArray<TArray<FVector2D>> ShoreRings;
		TArray<TArray<FVector2D>> WallFaces;
		for (const FDreamCityParentEdge& Parent : Network.ParentEdges)
		{
			if (Parent.Kind != EDreamCityRoadKind::Road && Parent.bClosed)
			{
				TArray<FVector2D>& Ring = (Parent.Kind == EDreamCityRoadKind::Water ? ShoreRings : Parent.Kind == EDreamCityRoadKind::Wall ? WallFaces : BoundaryRings).AddDefaulted_GetRef();
				for (const FVector& Point : Parent.Points)
				{
					Ring.Emplace(Point.X, Point.Y);
				}
			}
		}
		TArray<DreamCityGeometry::FPolygon> Water = WallLand(WallFaces);
		for (const TArray<FVector2D>& Shore : ShoreRings)
		{
			Water.Add(DreamCityGeometry::RingPolygon(Shore));
		}

		TArray<int32> Bounded;
		for (int32 FaceIndex = 0; FaceIndex < Faces.Num(); ++FaceIndex)
		{
			if (Faces[FaceIndex].SignedArea >= OutsideAreaFloor)
			{
				continue;
			}
			if (!BoundaryRings.IsEmpty())
			{
				const FVector2D Probe = PointInside(Graph, Faces[FaceIndex].Loop);
				if (!BoundaryRings.ContainsByPredicate([&Probe](const TArray<FVector2D>& Ring) { return DreamCityGeometry::PointInRing(Probe, Ring); }))
				{
					continue;
				}
			}
			Bounded.Add(FaceIndex);
		}

		// A component lying loose inside a face of another one: its outside is part of that face, the innermost that
		// holds it.
		TArray<TArray<int32>> MergedInto;
		MergedInto.SetNum(Faces.Num());
		for (int32 FaceIndex = 0; FaceIndex < Faces.Num(); ++FaceIndex)
		{
			const FRawBlockFace& Outside = Faces[FaceIndex];
			if (Outside.SignedArea < OutsideAreaFloor)
			{
				continue;
			}
			const FVector2D Probe = Graph.Positions[Outside.Loop[0]];
			int32 Container = INDEX_NONE;
			for (const int32 BlockFace : Bounded)
			{
				const FRawBlockFace& Candidate = Faces[BlockFace];
				if (Candidate.Component == Outside.Component || !Candidate.Bounds.IsInside(Probe))
				{
					continue;
				}
				if (!DreamCityGeometry::PointInRing(Probe, LoopPositions(Graph, Candidate.Loop)))
				{
					continue;
				}
				if (Container == INDEX_NONE || FMath::Abs(Candidate.SignedArea) < FMath::Abs(Faces[Container].SignedArea))
				{
					Container = BlockFace;
				}
			}
			if (Container != INDEX_NONE)
			{
				MergedInto[Container].Add(FaceIndex);
			}
		}

		// A face that is mostly water or wall, its holes left out, is not a block: a lake's shore lying loose, or the land
		// between a wall's two faces when no road joins them.
		TArray<int32> BlockFaces;
		for (const int32 FaceIndex : Bounded)
		{
			if (!Water.IsEmpty())
			{
				DreamCityGeometry::FPolygon Region = DreamCityGeometry::RingPolygon(LoopPositions(Graph, Faces[FaceIndex].Loop));
				for (const int32 Hole : MergedInto[FaceIndex])
				{
					TArray<FVector2D> Ring = LoopPositions(Graph, Faces[Hole].Loop);
					if (DreamCityGeometry::SignedArea(Ring) > 0)
					{
						Algo::Reverse(Ring);
					}
					Region.AddHole(UE::Geometry::FPolygon2d(Ring), /*bCheckContainment=*/false, /*bCheckOrientation=*/false);
				}
				if (InWater(Region, Water))
				{
					continue;
				}
			}
			BlockFaces.Add(FaceIndex);
		}

		const auto SubEdgeOf = [&Graph](const int32 From, const int32 To) -> const TPair<int32, bool>*
		{
			return Graph.DirectedToSubEdge.Find(PCGEx::H64(From, To));
		};

		TArray<FDreamCityBlock> Blocks;
		for (const int32 BlockFace : BlockFaces)
		{
			TArray<int32> Region = { BlockFace };
			Region.Append(MergedInto[BlockFace]);

			// Every directed edge of the region; one whose reverse is also in it has the block on both sides.
			TSet<uint64> Directed;
			for (const int32 FaceIndex : Region)
			{
				const TArray<int32>& Loop = Faces[FaceIndex].Loop;
				for (int32 Index = 0; Index < Loop.Num(); ++Index)
				{
					Directed.Add(PCGEx::H64(Loop[Index], Loop[(Index + 1) % Loop.Num()]));
				}
			}

			FDreamCityBlock& Block = Blocks.AddDefaulted_GetRef();
			for (const int32 FaceIndex : Region)
			{
				const TArray<int32>& Loop = Faces[FaceIndex].Loop;
				for (int32 Index = 0; Index < Loop.Num(); ++Index)
				{
					const int32 From = Loop[Index];
					const int32 To = Loop[(Index + 1) % Loop.Num()];
					const TPair<int32, bool>* Found = SubEdgeOf(From, To);
					if (!Found)
					{
						continue;
					}
					const int32 SubEdge = Found->Key;
					if (Directed.Contains(PCGEx::H64(To, From)))
					{
						Block.Spikes.AddUnique(SubEdge);
						continue;
					}
					// The enumerator walks a face clockwise in X/Y terms, so the face lies on the plane's right of the walk,
					// which is a driver's left in Unreal's left-handed world. Walking against the sub-edge's points puts
					// the block on the sub-edge's right.
					const bool bRight = !Found->Value;
					if (!Block.Sides.ContainsByPredicate([SubEdge, bRight](const FDreamCityBlockSide& Side) { return Side.SubEdge == SubEdge && Side.bRight == bRight; }))
					{
						FDreamCityBlockSide& Side = Block.Sides.AddDefaulted_GetRef();
						Side.SubEdge = SubEdge;
						Side.bRight = bRight;
					}
					Block.Parents.AddUnique(Network.SubEdges[SubEdge].Parent);
				}
			}
			Block.Parents.Sort();
			Block.Spikes.Sort();
			Block.Sides.Sort([](const FDreamCityBlockSide& A, const FDreamCityBlockSide& B)
			{
				return A.SubEdge != B.SubEdge ? A.SubEdge < B.SubEdge : !A.bRight && B.bRight;
			});

			// The shape: the block's loop turned counter-clockwise, loose loops inside as holes. The union drops
			// the zero-width spikes and the bridges to anything attached by a single road.
			TArray<FVector2D> Outer = LoopPositions(Graph, Faces[BlockFace].Loop);
			Algo::Reverse(Outer);
			DreamCityGeometry::FPolygon Polygon = DreamCityGeometry::RingPolygon(Outer);
			for (const int32 FaceIndex : MergedInto[BlockFace])
			{
				TArray<FVector2D> Hole = LoopPositions(Graph, Faces[FaceIndex].Loop);
				Algo::Reverse(Hole);
				Polygon.AddHole(UE::Geometry::FPolygon2d(Hole), /*bCheckContainment=*/false, /*bCheckOrientation=*/false);
			}
			const TArray<DreamCityGeometry::FPolygon> Parts = DreamCityGeometry::Union({ Polygon });
			double CentroidWeight = 0;
			FVector2D CentroidSum = FVector2D::ZeroVector;
			for (const DreamCityGeometry::FPolygon& Part : Parts)
			{
				FDreamCityArea& Area = Block.Shape.Add_GetRef(DreamCityGeometry::ToArea(Part));
				const double OuterArea = DreamCityGeometry::SignedArea(Area.Outer.Points);
				CentroidSum += DreamCityGeometry::Centroid(Area.Outer.Points) * OuterArea;
				CentroidWeight += OuterArea;
				for (const FDreamCityRing& Hole : Area.Holes)
				{
					const double HoleArea = DreamCityGeometry::SignedArea(Hole.Points);
					CentroidSum += DreamCityGeometry::Centroid(Hole.Points) * HoleArea;
					CentroidWeight += HoleArea;
				}
			}
			Block.Area = CentroidWeight;
			Block.Centroid = CentroidWeight > 0 ? CentroidSum / CentroidWeight : DreamCityGeometry::Centroid(Outer);
		}

		// Identities: the parent edge set; where blocks share one, the corners too -- where the boundary turns from one parent
		// edge to another -- which no move of a road that keeps who meets whom changes, nor a change at another block of the
		// set; and an ordinal by position only where two share the corners as well (DCT5105), position-anchored.
		TMap<FDreamCityId, TArray<int32>> Groups;
		for (int32 Index = 0; Index < Blocks.Num(); ++Index)
		{
			Groups.FindOrAdd(DreamCityIds::Face(Blocks[Index].Parents, INDEX_NONE, false).Id).Add(Index);
		}
		TArray<TArray<FDreamCityId>> Corners;
		Corners.SetNum(Blocks.Num());
		// Where along each parent edge meeting there each node lies, the least where a closed road meets itself.
		TArray<TMap<FDreamCityId, double>> Along;
		const auto AlongOf = [&Network, &Along]() -> const TArray<TMap<FDreamCityId, double>>&
		{
			if (Along.IsEmpty() && !Network.Nodes.IsEmpty())
			{
				Along.SetNum(Network.Nodes.Num());
				for (const FDreamCitySubEdge& SubEdge : Network.SubEdges)
				{
					for (const TPair<int32, double> End : { TPair<int32, double>(SubEdge.StartNode, SubEdge.StartParam), TPair<int32, double>(SubEdge.EndNode, SubEdge.EndParam) })
					{
						if (Along.IsValidIndex(End.Key))
						{
							double& Param = Along[End.Key].FindOrAdd(SubEdge.Parent, End.Value);
							Param = FMath::Min(Param, End.Value);
						}
					}
				}
			}
			return Along;
		};
		for (int32 Index = 0; Index < Blocks.Num(); ++Index)
		{
			if (Groups.FindChecked(DreamCityIds::Face(Blocks[Index].Parents, INDEX_NONE, false).Id).Num() < 2)
			{
				continue;
			}
			TMap<int32, TArray<FDreamCityId>> ParentsAt;
			for (const FDreamCityBlockSide& Side : Blocks[Index].Sides)
			{
				const FDreamCitySubEdge& SubEdge = Network.SubEdges[Side.SubEdge];
				for (const int32 Node : { SubEdge.StartNode, SubEdge.EndNode })
				{
					if (Network.Nodes.IsValidIndex(Node))
					{
						ParentsAt.FindOrAdd(Node).AddUnique(SubEdge.Parent);
					}
				}
			}
			// A corner is its own parent edges meeting there, and how many nodes where they all meet come before it along the
			// smallest of them: a road from beyond ending at the corner, which renames the junction, leaves the block's name.
			for (TPair<int32, TArray<FDreamCityId>>& At : ParentsAt)
			{
				if (At.Value.Num() < 2)
				{
					continue;
				}
				At.Value.Sort();
				const TArray<TMap<FDreamCityId, double>>& Params = AlongOf();
				const double* Here = Params[At.Key].Find(At.Value[0]);
				int32 Before = 0;
				for (int32 Node = 0; Here && Node < Params.Num(); ++Node)
				{
					const double* There = Node == At.Key ? nullptr : Params[Node].Find(At.Value[0]);
					if (There && *There < *Here && !At.Value.ContainsByPredicate([&Params, Node](const FDreamCityId& Parent) { return !Params[Node].Contains(Parent); }))
					{
						++Before;
					}
				}
				Corners[Index].AddUnique(DreamCityIds::JunctionNode(At.Value, Before, false).Id);
			}
			Corners[Index].Sort();
		}
		TMap<FDreamCityId, TArray<int32>> Ties;
		for (int32 Index = 0; Index < Blocks.Num(); ++Index)
		{
			if (Groups.FindChecked(DreamCityIds::Face(Blocks[Index].Parents, INDEX_NONE, false).Id).Num() > 1)
			{
				Ties.FindOrAdd(DreamCityIds::Face(Blocks[Index].Parents, Corners[Index], INDEX_NONE, false).Id).Add(Index);
			}
		}
		for (TPair<FDreamCityId, TArray<int32>>& Tie : Ties)
		{
			Tie.Value.Sort([&Blocks](const int32 A, const int32 B)
			{
				const FVector2D& CA = Blocks[A].Centroid;
				const FVector2D& CB = Blocks[B].Centroid;
				const int64 QAX = FMath::RoundToInt64(CA.X / TieQuantum);
				const int64 QAY = FMath::RoundToInt64(CA.Y / TieQuantum);
				const int64 QBX = FMath::RoundToInt64(CB.X / TieQuantum);
				const int64 QBY = FMath::RoundToInt64(CB.Y / TieQuantum);
				if (QAX != QBX)
				{
					return QAX < QBX;
				}
				if (QAY != QBY)
				{
					return QAY < QBY;
				}
				return CA.X != CB.X ? CA.X < CB.X : CA.Y < CB.Y;
			});
		}
		for (int32 Index = 0; Index < Blocks.Num(); ++Index)
		{
			FDreamCityBlock& Block = Blocks[Index];
			DreamCityIds::FMade Made;
			if (Groups.FindChecked(DreamCityIds::Face(Block.Parents, INDEX_NONE, false).Id).Num() > 1)
			{
				const TArray<int32>& Tie = Ties.FindChecked(DreamCityIds::Face(Block.Parents, Corners[Index], INDEX_NONE, false).Id);
				if (Tie.Num() > 1)
				{
					Block.Ordinal = Tie.IndexOfByKey(Index);
					Block.bPositionAnchored = true;
				}
				Made = DreamCityIds::Face(Block.Parents, Corners[Index], Block.Ordinal, bRecordRecipes);
			}
			else
			{
				Made = DreamCityIds::Face(Block.Parents, INDEX_NONE, bRecordRecipes);
			}
			Block.Id = Made.Id;
			Result.Identities.Add(DreamCityIds::Record(Made, FDreamCityId(), Block.bPositionAnchored));
		}
		// Said once for each set of blocks told apart by position.
		for (const TPair<FDreamCityId, TArray<int32>>& Tie : Ties)
		{
			if (Tie.Value.Num() < 2)
			{
				continue;
			}
			FDreamCityDiagnostic& Diagnostic = Result.Diagnostics.AddDefaulted_GetRef();
			Diagnostic.Severity = EDreamCityDiagnosticSeverity::Info;
			Diagnostic.Code = TEXT("DCT5105");
			Diagnostic.Message = FString::Printf(TEXT("%d blocks are bounded by the same parent edges and turn at the same junctions; they are told apart by position, and their identities may change when the roads move."), Tie.Value.Num());
			for (const int32 Member : Tie.Value)
			{
				Diagnostic.Ids.Add(Blocks[Member].Id);
			}
		}

		Blocks.Sort([](const FDreamCityBlock& A, const FDreamCityBlock& B)
		{
			if (A.Id != B.Id)
			{
				return A.Id < B.Id;
			}
			return A.Centroid.X != B.Centroid.X ? A.Centroid.X < B.Centroid.X : A.Centroid.Y < B.Centroid.Y;
		});
		Result.Blocks = MoveTemp(Blocks);
		return Result;
	}
}
