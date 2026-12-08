// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityRoadNetwork.h"

#include "Algo/BinarySearch.h"
#include "Algo/Reverse.h"
#include "Clusters/PCGExClusterCommon.h"
#include "Data/PCGBasePointData.h"
#include "Data/PCGPointArrayData.h"
#include "DreamCityGeometry.h"
#include "DreamCityLayoutIds.h"
#include "DreamCityPCGRunner.h"
#include "Elements/Paths/PCGExPathToClusters.h"
#include "Metadata/PCGMetadata.h"
#include "Metadata/PCGMetadataAttributeTpl.h"
#include "Misc/Optional.h"
#include "Paths/PCGExPathsCommon.h"
#include "Paths/PCGExPathsHelpers.h"
#include "PCGExH.h"
#include "Hash/xxhash.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "UObject/StrongObjectPtr.h"

namespace DreamCityNetworkPrivate
{
	/** Two candidate segments within this of the best fit to a fused edge fit it equally: the roads overlap. */
	constexpr double TieSlack = 1.0;

	/** Fused edges shorter than this are left out of overlap reports: near a junction a tiny edge lies within a
	 *  centimetre of every road through it. */
	constexpr double MinOverlapEdgeLength = 10.0;

	/** A parameter this close to a road's first or last point is its start or end. */
	constexpr double EndParamEpsilon = 1e-6;

	/** Cell size of the segment lookup grid, cm. */
	constexpr double GridCell = 5000.0;

	/** One edge of the graph Path : To Clusters returns: a straight piece of one road between two vertices. */
	struct FFineEdge
	{
		int32 A = INDEX_NONE;
		int32 B = INDEX_NONE;

		/** Index into the parent edges; INDEX_NONE when it lies on no authored segment. */
		int32 Parent = INDEX_NONE;
		double ParamA = 0;
		double ParamB = 0;
		double ZA = 0;
		double ZB = 0;

		int32 Other(const int32 Vertex) const
		{
			return Vertex == A ? B : A;
		}

		double ParamAt(const int32 Vertex) const
		{
			return Vertex == A ? ParamA : ParamB;
		}

		double ZAt(const int32 Vertex) const
		{
			return Vertex == A ? ZA : ZB;
		}
	};

	struct FLayerGraph
	{
		TArray<FVector2D> Positions;
		TArray<FFineEdge> Edges;
	};

	int32 NumSegments(const FDreamCityParentEdge& Parent)
	{
		return Parent.bClosed ? Parent.Points.Num() : Parent.Points.Num() - 1;
	}

	/** A road on another level that comes down to a ground road at one of its ends, and so joins it. */
	struct FJoin
	{
		/** The road that joins (an index into the parent edges) and which of its ends. */
		int32 Parent = INDEX_NONE;
		bool bStart = false;

		/** The road it joins, on a level nearer the ground, the authored segment of it the end lies on, how far along that
		 *  segment, and where on it, within the fuse tolerance of the end. */
		int32 Host = INDEX_NONE;
		int32 Segment = INDEX_NONE;
		double Along = 0;
		FVector2D Position = FVector2D::ZeroVector;

		/** The joining road's own parameter at that end: 0, or its last. */
		double Param = 0;

		/** Whether the host's path is given a vertex there: not where one lies within the fuse tolerance already. */
		bool bInsert = false;
	};

	/** The end of a road that joined, seen from its own level: the node of the level it joined that it is. */
	struct FLanding
	{
		int32 Parent = INDEX_NONE;
		bool bStart = false;

		/** Index into FDreamCityNetwork::Nodes, and the node's identity. */
		int32 Node = INDEX_NONE;
		FDreamCityId Id;
	};

	/** Whether a road of the same level as Parents[Self] other than it runs within Tolerance of Point: there the end
	 *  is that level's to fuse, not the ground's. */
	bool MeetsOwnLevel(const TArray<FDreamCityParentEdge>& Parents, const int32 Self, const FVector2D& Point, const double Tolerance)
	{
		for (int32 Index = 0; Index < Parents.Num(); ++Index)
		{
			const FDreamCityParentEdge& Other = Parents[Index];
			if (Index == Self || Other.Layer != Parents[Self].Layer)
			{
				continue;
			}
			for (int32 Segment = 0; Segment < NumSegments(Other); ++Segment)
			{
				double Along = 0;
				if (DreamCityGeometry::DistanceToSegment(Point, FVector2D(Other.Points[Segment]), FVector2D(Other.Points[(Segment + 1) % Other.Points.Num()]), Along) <= Tolerance)
				{
					return true;
				}
			}
		}
		return false;
	}

	/** Whether a road on level Host is on a level nearer the ground than one on level Joiner, and on its side of it: the
	 *  ground for any level, a lower raised level for a raised one, a shallower sunken one for a sunken one. */
	bool NearerTheGround(const int32 Host, const int32 Joiner)
	{
		return Host == 0 || ((Host > 0) == (Joiner > 0) && FMath::Abs(Host) < FMath::Abs(Joiner));
	}

	/**
	 * The ends of roads that join a level nearer the ground: an open road's first or last point, on a level other than the
	 * ground, within the fuse tolerance of a road on a level nearer the ground on its side (NearerTheGround; of several, the
	 * one on the level nearest the ground, then the nearest, then the smaller identity) and no more than JoinHeight from its
	 * height there. A ramp on level 2 so comes down onto a
	 * raised road of level 1 as one of level 1 comes down onto the ground. Roads on one level do not join each other this
	 * way -- they fuse -- and an end that meets a road of its own level is that level's.
	 */
	TArray<FJoin> FindJoins(const TArray<FDreamCityParentEdge>& Parents, const FDreamCityNetworkSettings& Settings)
	{
		TArray<FJoin> Joins;
		for (int32 Index = 0; Index < Parents.Num(); ++Index)
		{
			const FDreamCityParentEdge& Other = Parents[Index];
			if (Other.Layer == 0 || Other.Kind != EDreamCityRoadKind::Road || Other.bClosed || Other.Points.Num() < 2)
			{
				continue;
			}
			for (const bool bStart : { true, false })
			{
				const FVector& End = bStart ? Other.Points[0] : Other.Points.Last();
				if (MeetsOwnLevel(Parents, Index, FVector2D(End), Settings.FuseTolerance))
				{
					continue;
				}
				FJoin Best;
				double BestDistance = TNumericLimits<double>::Max();
				int32 BestDepth = TNumericLimits<int32>::Max();
				for (int32 Host = 0; Host < Parents.Num(); ++Host)
				{
					const FDreamCityParentEdge& Nearer = Parents[Host];
					if (!NearerTheGround(Nearer.Layer, Other.Layer) || Nearer.Kind != EDreamCityRoadKind::Road)
					{
						continue;
					}
					for (int32 Segment = 0; Segment < NumSegments(Nearer); ++Segment)
					{
						const FVector& A = Nearer.Points[Segment];
						const FVector& B = Nearer.Points[(Segment + 1) % Nearer.Points.Num()];
						double Along = 0;
						const double Distance = DreamCityGeometry::DistanceToSegment(FVector2D(End), FVector2D(A), FVector2D(B), Along);
						// The level nearest the ground first, so two ramps that come down to a street at one place both join the
						// street, not each other; then the nearest. Hosts come in identity order, so of two as near the first, the
						// smaller, stays.
						const int32 Depth = FMath::Abs(Nearer.Layer);
						if (Distance > Settings.FuseTolerance || Depth > BestDepth || (Depth == BestDepth && Distance >= BestDistance)
							|| FMath::Abs(End.Z - FMath::Lerp(A.Z, B.Z, Along)) > Settings.JoinHeight)
						{
							continue;
						}
						BestDepth = Depth;
						BestDistance = Distance;
						Best.Host = Host;
						Best.Segment = Segment;
						Best.Along = Along;
						Best.Position = FMath::Lerp(FVector2D(A), FVector2D(B), Along);
						Best.bInsert = FVector2D::Distance(Best.Position, FVector2D(A)) > Settings.FuseTolerance && FVector2D::Distance(Best.Position, FVector2D(B)) > Settings.FuseTolerance;
					}
				}
				if (Best.Host != INDEX_NONE)
				{
					Best.Parent = Index;
					Best.bStart = bStart;
					Best.Param = bStart ? 0.0 : static_cast<double>(NumSegments(Other));
					Joins.Add(Best);
				}
			}
		}
		return Joins;
	}

	const FPCGMetadataAttribute<int64>* FindInt64Attribute(const UPCGBasePointData* Data, const FName Name)
	{
		const UPCGMetadata* Metadata = Data ? Data->ConstMetadata() : nullptr;
		return Metadata ? Metadata->GetConstTypedAttribute<int64>(Name) : nullptr;
	}

	/** Reads the vertices and edges Path : To Clusters wrote: a vertex carries H64(point index, edge count) in
	 *  PCGEx/VData, an edge H64(start, end) in PCGEx/EData, both in terms of the vertex data's point indices. */
	bool ReadClusters(const FDreamCityPCGRun& Run, FLayerGraph& OutGraph, FString& OutError)
	{
		const TArray<const UPCGBasePointData*> Vertices = Run.PointsOn(PCGExClusters::Labels::OutputVerticesLabel);
		const TArray<const UPCGBasePointData*> EdgeSets = Run.PointsOn(PCGExClusters::Labels::OutputEdgesLabel);
		if (Vertices.IsEmpty())
		{
			if (EdgeSets.IsEmpty())
			{
				return true;
			}
			OutError = TEXT("edges came back without vertices");
			return false;
		}
		if (Vertices.Num() > 1)
		{
			OutError = FString::Printf(TEXT("expected one fused vertex set, got %d"), Vertices.Num());
			return false;
		}

		const UPCGBasePointData* VertexData = Vertices[0];
		const TConstPCGValueRange<FTransform> Transforms = VertexData->GetConstTransformValueRange();
		OutGraph.Positions.Reserve(Transforms.Num());
		for (const FTransform& Transform : Transforms)
		{
			const FVector Location = Transform.GetLocation();
			OutGraph.Positions.Emplace(Location.X, Location.Y);
		}

		const FPCGMetadataAttribute<int64>* VertexKeys = FindInt64Attribute(VertexData, PCGExClusters::Labels::Attr_PCGExVtxIdx);
		if (!VertexKeys)
		{
			OutError = TEXT("the vertices carry no PCGEx/VData");
			return false;
		}
		// Looked up, never iterated.
		TMap<uint32, int32> PointOfKey;
		{
			const auto Entries = VertexData->GetConstMetadataEntryValueRange();
			for (int32 Index = 0; Index < Entries.Num(); ++Index)
			{
				uint32 Key = 0;
				uint32 EdgeCount = 0;
				PCGEx::H64(static_cast<uint64>(VertexKeys->GetValueFromItemKey(Entries[Index])), Key, EdgeCount);
				PointOfKey.Add(Key, Index);
			}
		}

		for (const UPCGBasePointData* EdgeData : EdgeSets)
		{
			const FPCGMetadataAttribute<int64>* Endpoints = FindInt64Attribute(EdgeData, PCGExClusters::Labels::Attr_PCGExEdgeIdx);
			if (!Endpoints)
			{
				OutError = TEXT("an edge set carries no PCGEx/EData");
				return false;
			}
			const auto Entries = EdgeData->GetConstMetadataEntryValueRange();
			for (int32 Index = 0; Index < Entries.Num(); ++Index)
			{
				uint32 KeyA = 0;
				uint32 KeyB = 0;
				PCGEx::H64(static_cast<uint64>(Endpoints->GetValueFromItemKey(Entries[Index])), KeyA, KeyB);
				const int32* A = PointOfKey.Find(KeyA);
				const int32* B = PointOfKey.Find(KeyB);
				if (!A || !B)
				{
					OutError = TEXT("an edge names a vertex that is not there");
					return false;
				}
				if (*A == *B)
				{
					continue;
				}
				FFineEdge& Edge = OutGraph.Edges.AddDefaulted_GetRef();
				Edge.A = *A;
				Edge.B = *B;
			}
		}
		return true;
	}

	/** Every authored segment of one layer's roads, bucketed by grid cell for the parent lookup. */
	class FSegmentGrid
	{
	public:
		struct FSegment
		{
			int32 Parent = INDEX_NONE;
			int32 Segment = INDEX_NONE;
			FVector2D A = FVector2D::ZeroVector;
			FVector2D B = FVector2D::ZeroVector;
		};

		FSegmentGrid(const TArray<FDreamCityParentEdge>& Parents, const TConstArrayView<int32> LayerParents, const double Tolerance)
		{
			for (const int32 ParentIndex : LayerParents)
			{
				const FDreamCityParentEdge& Parent = Parents[ParentIndex];
				const int32 Count = NumSegments(Parent);
				for (int32 Segment = 0; Segment < Count; ++Segment)
				{
					FSegment& Entry = Segments.AddDefaulted_GetRef();
					Entry.Parent = ParentIndex;
					Entry.Segment = Segment;
					Entry.A = FVector2D(Parent.Points[Segment]);
					Entry.B = FVector2D(Parent.Points[(Segment + 1) % Parent.Points.Num()]);

					FBox2D Box(ForceInit);
					Box += Entry.A;
					Box += Entry.B;
					Box = Box.ExpandBy(Tolerance);
					const FIntPoint Min = CellOf(Box.Min);
					const FIntPoint Max = CellOf(Box.Max);
					for (int32 X = Min.X; X <= Max.X; ++X)
					{
						for (int32 Y = Min.Y; Y <= Max.Y; ++Y)
						{
							Cells.FindOrAdd(FIntPoint(X, Y)).Add(Segments.Num() - 1);
						}
					}
				}
			}
		}

		/** Segments whose grown bounds cover the point, in the order they were added. */
		TConstArrayView<int32> Near(const FVector2D& Point) const
		{
			const TArray<int32>* Found = Cells.Find(CellOf(Point));
			return Found ? TConstArrayView<int32>(*Found) : TConstArrayView<int32>();
		}

		TArray<FSegment> Segments;

	private:
		static FIntPoint CellOf(const FVector2D& Point)
		{
			return FIntPoint(FMath::FloorToInt32(Point.X / GridCell), FMath::FloorToInt32(Point.Y / GridCell));
		}

		TMap<FIntPoint, TArray<int32>> Cells;
	};

	/** What one layer's graph turned into. Node indices of the sub-edges are local to the layer, except that a sub-edge
	 *  ending at a node of a level nearer the ground, where its road joined it, names the landing, as -1 less its index. */
	struct FLayerResult
	{
		TArray<FDreamCityNode> Nodes;
		TArray<FDreamCitySubEdge> SubEdges;
		TArray<FDreamCityIdentityRecord> Identities;

		/** For each join the layer was given, the node of the layer it came to be, or INDEX_NONE. */
		TArray<int32> JoinNodes;
	};

	struct FVertexInfo
	{
		/** Matched fine edges touching the vertex, in edge order. */
		TArray<int32> Edges;

		/** Distinct parent edges among them, sorted by identity (then index, should two share one). */
		TArray<int32> Parents;
		bool bRoadStart = false;
		bool bRoadEnd = false;
		bool bAnchor = false;
		bool bNode = false;
		int32 NodeIndex = INDEX_NONE;

		/** The joins that came to this vertex, and the landing it is the end of a road's at. */
		TArray<int32> Joins;
		int32 Landing = INDEX_NONE;
	};

	class FLayerBuilder
	{
	public:
		/** Joins are the roads of other levels that join this layer, Landings the ends of this layer's roads that joined
		 *  a level nearer the ground. */
		FLayerBuilder(const TArray<FDreamCityParentEdge>& InParents, FLayerGraph&& InGraph, const int32 InLayer, const FDreamCityNetworkSettings& InSettings,
			const TConstArrayView<FJoin> InJoins = TConstArrayView<FJoin>(), const TConstArrayView<FLanding> InLandings = TConstArrayView<FLanding>())
			: Parents(InParents)
			, Graph(MoveTemp(InGraph))
			, Layer(InLayer)
			, Settings(InSettings)
			, Joins(InJoins)
			, Landings(InLandings)
		{
		}

		void MatchParents(TConstArrayView<int32> LayerParents, TArray<FDreamCityDiagnostic>& Diagnostics);
		FLayerResult Build();

	private:
		struct FChain
		{
			TArray<int32> Vertices;
			TArray<int32> Edges;
		};

		double ParamOn(int32 Vertex, int32 Parent) const;
		double HeightOf(int32 Vertex) const;
		void Walk(int32 StartVertex, int32 FirstEdge, FChain& OutChain);
		bool LessParentIndex(const int32 A, const int32 B) const
		{
			return Parents[A].Id != Parents[B].Id ? Parents[A].Id < Parents[B].Id : A < B;
		}

		/** The identity of the node a sub-edge end names: one of this layer's, or a landing. */
		const FDreamCityId& IdOfNode(const FLayerResult& Result, const int32 Node) const
		{
			return Node >= 0 ? Result.Nodes[Node].Id : Landings[-1 - Node].Id;
		}

		const TArray<FDreamCityParentEdge>& Parents;
		FLayerGraph Graph;
		int32 Layer = 0;
		const FDreamCityNetworkSettings& Settings;
		TConstArrayView<FJoin> Joins;
		TConstArrayView<FLanding> Landings;
		TArray<FVertexInfo> Info;
		TArray<bool> Visited;
	};

	void FLayerBuilder::MatchParents(const TConstArrayView<int32> LayerParents, TArray<FDreamCityDiagnostic>& Diagnostics)
	{
		// A fused vertex may sit up to the fuse tolerance from where it was drawn.
		const double Tolerance = Settings.FuseTolerance + TieSlack;
		const FSegmentGrid Grid(Parents, LayerParents, 2.0 * Tolerance);

		struct FCandidate
		{
			int32 Segment = INDEX_NONE;
			double Score = 0;
			double TU = 0;
			double TV = 0;
		};
		struct FFit
		{
			TArray<FCandidate, TInlineAllocator<8>> Candidates;
			double BestScore = TNumericLimits<double>::Max();
			bool bReturned = false;
		};
		TArray<FFit> Fits;
		Fits.SetNum(Graph.Edges.Num());
		int32 Unmatched = 0;
		FVector2D FirstUnmatchedA = FVector2D::ZeroVector;
		FVector2D FirstUnmatchedB = FVector2D::ZeroVector;

		const auto Assign = [this, &Grid](FFineEdge& Edge, const FCandidate& Candidate)
		{
			const FSegmentGrid::FSegment& Segment = Grid.Segments[Candidate.Segment];
			const FDreamCityParentEdge& Parent = Parents[Segment.Parent];
			const FVector& PA = Parent.Points[Segment.Segment];
			const FVector& PB = Parent.Points[(Segment.Segment + 1) % Parent.Points.Num()];
			Edge.Parent = Segment.Parent;
			Edge.ParamA = Segment.Segment + Candidate.TU;
			Edge.ParamB = Segment.Segment + Candidate.TV;
			Edge.ZA = FMath::Lerp(PA.Z, PB.Z, Candidate.TU);
			Edge.ZB = FMath::Lerp(PA.Z, PB.Z, Candidate.TV);
		};

		for (int32 EdgeIndex = 0; EdgeIndex < Graph.Edges.Num(); ++EdgeIndex)
		{
			FFineEdge& Edge = Graph.Edges[EdgeIndex];
			FFit& Fit = Fits[EdgeIndex];
			const FVector2D U = Graph.Positions[Edge.A];
			const FVector2D V = Graph.Positions[Edge.B];

			// Where points within the tolerance of each other fused in a chain, their vertex may sit further than that from
			// one of them: an edge that lies on no segment within the tolerance is looked for again within twice it.
			for (const double Reach : { Tolerance, 2.0 * Tolerance })
			{
				for (const int32 SegmentIndex : Grid.Near(U))
				{
					const FSegmentGrid::FSegment& Segment = Grid.Segments[SegmentIndex];
					double TU = 0;
					double TV = 0;
					const double DU = DreamCityGeometry::DistanceToSegment(U, Segment.A, Segment.B, TU);
					const double DV = DreamCityGeometry::DistanceToSegment(V, Segment.A, Segment.B, TV);
					if (DU <= Reach && DV <= Reach)
					{
						Fit.Candidates.Add({ SegmentIndex, FMath::Max(DU, DV), TU, TV });
					}
				}
				if (!Fit.Candidates.IsEmpty())
				{
					break;
				}
			}
			if (Fit.Candidates.IsEmpty())
			{
				if (Unmatched++ == 0)
				{
					FirstUnmatchedA = U;
					FirstUnmatchedB = V;
				}
				continue;
			}

			for (const FCandidate& Candidate : Fit.Candidates)
			{
				Fit.BestScore = FMath::Min(Fit.BestScore, Candidate.Score);
			}
			// Among the fits as good as the best, a road drawn by hand wins over one a fill laid, then the smallest parent
			// edge; within one road, the closest segment, then the earliest.
			const FCandidate* Chosen = nullptr;
			for (const FCandidate& Candidate : Fit.Candidates)
			{
				if (Candidate.Score > Fit.BestScore + TieSlack)
				{
					continue;
				}
				if (!Chosen)
				{
					Chosen = &Candidate;
					continue;
				}
				const FSegmentGrid::FSegment& Mine = Grid.Segments[Candidate.Segment];
				const FSegmentGrid::FSegment& Theirs = Grid.Segments[Chosen->Segment];
				const bool bMineDrawn = Parents[Mine.Parent].Source.IsValid() || Parents[Mine.Parent].bDrawnNew;
				const bool bTheirsDrawn = Parents[Theirs.Parent].Source.IsValid() || Parents[Theirs.Parent].bDrawnNew;
				const bool bBetter = Mine.Parent != Theirs.Parent
					? (bMineDrawn != bTheirsDrawn ? bMineDrawn : LessParentIndex(Mine.Parent, Theirs.Parent))
					: Candidate.Score < Chosen->Score || (Candidate.Score == Chosen->Score && Mine.Segment < Theirs.Segment);
				if (bBetter)
				{
					Chosen = &Candidate;
				}
			}
			Assign(Edge, *Chosen);
		}

		// A road drawn by hand keeps its whole length. Where roads a fill laid start a hair apart on it and cross each other
		// within the fuse tolerance of it, its own way between is fused onto their pieces, which fit them better: such a
		// short piece, run along rather than across, where nothing of the road drawn by hand runs, is that road's again.
		TMap<int32, TArray<TPair<double, double>>> Covered;
		for (const FFineEdge& Edge : Graph.Edges)
		{
			if (Edge.Parent != INDEX_NONE)
			{
				Covered.FindOrAdd(Edge.Parent).Emplace(FMath::Min(Edge.ParamA, Edge.ParamB), FMath::Max(Edge.ParamA, Edge.ParamB));
			}
		}
		const auto Runs = [&Covered](const int32 Parent, const double Param)
		{
			const TArray<TPair<double, double>>* Spans = Covered.Find(Parent);
			return Spans && Spans->ContainsByPredicate([Param](const TPair<double, double>& Span) { return Param > Span.Key && Param < Span.Value; });
		};
		const auto IsRoad = [this](const int32 Parent) { return Parents[Parent].Kind == EDreamCityRoadKind::Road; };
		for (int32 EdgeIndex = 0; EdgeIndex < Graph.Edges.Num(); ++EdgeIndex)
		{
			FFineEdge& Edge = Graph.Edges[EdgeIndex];
			const double Length = FVector2D::Distance(Graph.Positions[Edge.A], Graph.Positions[Edge.B]);
			if (Edge.Parent == INDEX_NONE || !IsRoad(Edge.Parent) || Parents[Edge.Parent].Source.IsValid() || Length >= 2.0 * Settings.FuseTolerance)
			{
				continue;
			}
			const FCandidate* Hand = nullptr;
			for (const FCandidate& Candidate : Fits[EdgeIndex].Candidates)
			{
				const FSegmentGrid::FSegment& Segment = Grid.Segments[Candidate.Segment];
				const double Along = FMath::Abs(Candidate.TV - Candidate.TU) * FVector2D::Distance(Segment.A, Segment.B);
				if (!IsRoad(Segment.Parent) || !Parents[Segment.Parent].Source.IsValid() || Along < 0.5 * Length
					|| Runs(Segment.Parent, Segment.Segment + (Candidate.TU + Candidate.TV) * 0.5))
				{
					continue;
				}
				if (!Hand || Candidate.Score < Hand->Score || (Candidate.Score == Hand->Score && LessParentIndex(Segment.Parent, Grid.Segments[Hand->Segment].Parent)))
				{
					Hand = &Candidate;
				}
			}
			if (Hand)
			{
				Assign(Edge, *Hand);
				Fits[EdgeIndex].bReturned = true;
				Covered.FindOrAdd(Edge.Parent).Emplace(FMath::Min(Edge.ParamA, Edge.ParamB), FMath::Max(Edge.ParamA, Edge.ParamB));
			}
		}

		struct FOverlap
		{
			int32 Kept = INDEX_NONE;
			int32 Other = INDEX_NONE;
		};
		TArray<FOverlap> Overlaps;
		for (int32 EdgeIndex = 0; EdgeIndex < Graph.Edges.Num(); ++EdgeIndex)
		{
			const FFineEdge& Edge = Graph.Edges[EdgeIndex];
			const FFit& Fit = Fits[EdgeIndex];
			if (Edge.Parent == INDEX_NONE || Fit.bReturned || FVector2D::Distance(Graph.Positions[Edge.A], Graph.Positions[Edge.B]) < MinOverlapEdgeLength)
			{
				continue;
			}
			for (const FCandidate& Candidate : Fit.Candidates)
			{
				const int32 OtherParent = Grid.Segments[Candidate.Segment].Parent;
				if (Candidate.Score <= Fit.BestScore + TieSlack && OtherParent != Edge.Parent
					&& !Overlaps.ContainsByPredicate([&](const FOverlap& Known) { return Known.Kept == Edge.Parent && Known.Other == OtherParent; }))
				{
					Overlaps.Add({ Edge.Parent, OtherParent });
				}
			}
		}

		for (const FOverlap& Overlap : Overlaps)
		{
			FDreamCityDiagnostic& Diagnostic = Diagnostics.AddDefaulted_GetRef();
			Diagnostic.Severity = EDreamCityDiagnosticSeverity::Warning;
			Diagnostic.Code = TEXT("DCT5101");
			Diagnostic.Message = FString::Printf(TEXT("Two roads overlap on layer %d: the shared stretch belongs to %s -- one drawn by hand before one a fill laid, else the smaller identity -- and %s has no edge there."),
				Layer, *Parents[Overlap.Kept].Id.ToString(), *Parents[Overlap.Other].Id.ToString());
			Diagnostic.Ids = { Parents[Overlap.Kept].Id, Parents[Overlap.Other].Id };
		}
		if (Unmatched > 0)
		{
			FDreamCityDiagnostic& Diagnostic = Diagnostics.AddDefaulted_GetRef();
			Diagnostic.Severity = EDreamCityDiagnosticSeverity::Error;
			Diagnostic.Code = TEXT("DCT5102");
			Diagnostic.Message = FString::Printf(TEXT("%d fused edge(s) on layer %d lie on no authored road segment and were left out, the first from (%.0f, %.0f) to (%.0f, %.0f) cm."),
				Unmatched, Layer, FirstUnmatchedA.X, FirstUnmatchedA.Y, FirstUnmatchedB.X, FirstUnmatchedB.Y);
		}
	}

	double FLayerBuilder::ParamOn(const int32 Vertex, const int32 Parent) const
	{
		double Param = TNumericLimits<double>::Max();
		for (const int32 EdgeIndex : Info[Vertex].Edges)
		{
			const FFineEdge& Edge = Graph.Edges[EdgeIndex];
			if (Edge.Parent == Parent)
			{
				Param = FMath::Min(Param, Edge.ParamAt(Vertex));
			}
		}
		// A road that joined here has no edge in this layer: it is at the end it joined by.
		for (const int32 JoinIndex : Info[Vertex].Joins)
		{
			if (Joins[JoinIndex].Parent == Parent)
			{
				Param = FMath::Min(Param, Joins[JoinIndex].Param);
			}
		}
		return Param;
	}

	double FLayerBuilder::HeightOf(const int32 Vertex) const
	{
		// The road with the smallest identity that runs through the vertex on this layer; a road that joined has no edge here.
		for (const int32 Parent : Info[Vertex].Parents)
		{
			for (const int32 EdgeIndex : Info[Vertex].Edges)
			{
				if (Graph.Edges[EdgeIndex].Parent == Parent)
				{
					return Graph.Edges[EdgeIndex].ZAt(Vertex);
				}
			}
		}
		return 0;
	}

	void FLayerBuilder::Walk(const int32 StartVertex, const int32 FirstEdge, FChain& OutChain)
	{
		OutChain.Vertices = { StartVertex };
		OutChain.Edges.Reset();
		int32 Current = StartVertex;
		int32 EdgeIndex = FirstEdge;
		while (true)
		{
			Visited[EdgeIndex] = true;
			OutChain.Edges.Add(EdgeIndex);
			const int32 Next = Graph.Edges[EdgeIndex].Other(Current);
			OutChain.Vertices.Add(Next);
			if (Info[Next].bNode)
			{
				break;
			}
			// Not a node, so exactly two edges of one road meet here.
			const TArray<int32>& Around = Info[Next].Edges;
			const int32 Following = Around[0] == EdgeIndex ? Around[1] : Around[0];
			if (Visited[Following])
			{
				break;
			}
			Current = Next;
			EdgeIndex = Following;
		}
	}

	FLayerResult FLayerBuilder::Build()
	{
		FLayerResult Result;
		const int32 NumVertices = Graph.Positions.Num();
		Info.SetNum(NumVertices);
		Visited.Init(false, Graph.Edges.Num());

		for (int32 EdgeIndex = 0; EdgeIndex < Graph.Edges.Num(); ++EdgeIndex)
		{
			const FFineEdge& Edge = Graph.Edges[EdgeIndex];
			if (Edge.Parent == INDEX_NONE)
			{
				Visited[EdgeIndex] = true;
				continue;
			}
			const FDreamCityParentEdge& Parent = Parents[Edge.Parent];
			const double LastParam = NumSegments(Parent);
			for (const int32 Vertex : { Edge.A, Edge.B })
			{
				FVertexInfo& Touching = Info[Vertex];
				Touching.Edges.Add(EdgeIndex);
				Touching.Parents.AddUnique(Edge.Parent);
				if (!Parent.bClosed)
				{
					const double Param = Edge.ParamAt(Vertex);
					Touching.bRoadStart |= Param <= EndParamEpsilon;
					Touching.bRoadEnd |= Param >= LastParam - EndParamEpsilon;
				}
			}
		}

		// A road of another level that comes down to a road here meets it at the vertex nearest where its end lies: a
		// node of both, though only the road of this layer runs through it.
		TArray<int32> JoinVertices;
		JoinVertices.Init(INDEX_NONE, Joins.Num());
		for (int32 JoinIndex = 0; JoinIndex < Joins.Num(); ++JoinIndex)
		{
			const FJoin& Join = Joins[JoinIndex];
			// A fused vertex may sit up to the fuse tolerance from where it was drawn, and so may the end it is looked for by.
			const double Reach = 2.0 * Settings.FuseTolerance + TieSlack;
			double BestDistance = Reach;
			for (int32 Vertex = 0; Vertex < NumVertices; ++Vertex)
			{
				if (Info[Vertex].Edges.IsEmpty())
				{
					continue;
				}
				const FVector2D& At = Graph.Positions[Vertex];
				const double Distance = FVector2D::Distance(At, Join.Position);
				const FVector2D* Kept = JoinVertices[JoinIndex] == INDEX_NONE ? nullptr : &Graph.Positions[JoinVertices[JoinIndex]];
				if (Distance < BestDistance || (Kept && Distance == BestDistance && (At.X != Kept->X ? At.X < Kept->X : At.Y < Kept->Y)))
				{
					BestDistance = Distance;
					JoinVertices[JoinIndex] = Vertex;
				}
			}
			if (JoinVertices[JoinIndex] != INDEX_NONE)
			{
				Info[JoinVertices[JoinIndex]].Parents.AddUnique(Join.Parent);
				Info[JoinVertices[JoinIndex]].Joins.Add(JoinIndex);
			}
		}

		// A node is where the network branches or ends, where one road hands over to another, or where a road
		// starts or stops. Everything else is a bend in one road.
		for (FVertexInfo& Vertex : Info)
		{
			Vertex.Parents.Sort([this](const int32 A, const int32 B) { return LessParentIndex(A, B); });
			Vertex.bNode = !Vertex.Edges.IsEmpty() && (Vertex.Edges.Num() != 2 || Vertex.Parents.Num() > 1 || Vertex.bRoadStart || Vertex.bRoadEnd);
		}

		// The end of a road that joined the ground is the ground's node, not one of this layer's.
		if (!Landings.IsEmpty())
		{
			for (FVertexInfo& Vertex : Info)
			{
				if (Vertex.Parents.Num() != 1)
				{
					continue;
				}
				for (int32 LandingIndex = 0; LandingIndex < Landings.Num(); ++LandingIndex)
				{
					if (Landings[LandingIndex].Parent == Vertex.Parents[0] && (Landings[LandingIndex].bStart ? Vertex.bRoadStart : Vertex.bRoadEnd))
					{
						Vertex.Landing = LandingIndex;
					}
				}
			}
		}

		TArray<FChain> Chains;
		for (int32 Vertex = 0; Vertex < NumVertices; ++Vertex)
		{
			if (!Info[Vertex].bNode)
			{
				continue;
			}
			for (const int32 EdgeIndex : Info[Vertex].Edges)
			{
				if (!Visited[EdgeIndex])
				{
					Walk(Vertex, EdgeIndex, Chains.AddDefaulted_GetRef());
				}
			}
		}

		// What is left are closed roads that meet nothing: each gets a node where it comes closest to its own
		// first point, named like a road start.
		for (int32 EdgeIndex = 0; EdgeIndex < Graph.Edges.Num(); ++EdgeIndex)
		{
			if (Visited[EdgeIndex])
			{
				continue;
			}
			const int32 Parent = Graph.Edges[EdgeIndex].Parent;
			int32 Anchor = Graph.Edges[EdgeIndex].A;
			{
				int32 Current = Anchor;
				int32 Edge = EdgeIndex;
				for (int32 Guard = 0; Guard <= Graph.Edges.Num(); ++Guard)
				{
					const int32 Next = Graph.Edges[Edge].Other(Current);
					if (Next == Graph.Edges[EdgeIndex].A)
					{
						break;
					}
					const double NextParam = ParamOn(Next, Parent);
					const double AnchorParam = ParamOn(Anchor, Parent);
					if (NextParam < AnchorParam || (NextParam == AnchorParam && Next < Anchor))
					{
						Anchor = Next;
					}
					const TArray<int32>& Around = Info[Next].Edges;
					Edge = Around[0] == Edge ? Around[1] : Around[0];
					Current = Next;
				}
			}
			Info[Anchor].bNode = true;
			Info[Anchor].bAnchor = true;
			Walk(Anchor, Info[Anchor].Edges[0], Chains.AddDefaulted_GetRef());
		}

		// Every chain runs the way its road does.
		for (FChain& Chain : Chains)
		{
			for (int32 Step = 0; Step < Chain.Edges.Num(); ++Step)
			{
				const FFineEdge& Edge = Graph.Edges[Chain.Edges[Step]];
				const double From = Edge.ParamAt(Chain.Vertices[Step]);
				const double To = Edge.ParamAt(Chain.Vertices[Step + 1]);
				if (From != To)
				{
					if (From > To)
					{
						Algo::Reverse(Chain.Vertices);
						Algo::Reverse(Chain.Edges);
					}
					break;
				}
			}
		}

		// Nodes, in vertex order for now. A landing is named by its negated index and made no node here.
		TArray<int32> NodeVertices;
		for (int32 Vertex = 0; Vertex < NumVertices; ++Vertex)
		{
			if (Info[Vertex].bNode)
			{
				Info[Vertex].NodeIndex = Info[Vertex].Landing != INDEX_NONE ? -1 - Info[Vertex].Landing : NodeVertices.Add(Vertex);
			}
		}

		struct FNodeShape
		{
			EDreamCityNodeKind Kind = EDreamCityNodeKind::End;
			bool bStart = false;
			int32 SortParent = INDEX_NONE;
			FDreamCityId Group;
		};
		TArray<FNodeShape> Shapes;
		Shapes.SetNum(NodeVertices.Num());
		TMap<FDreamCityId, TArray<int32>> Groups;
		for (int32 Node = 0; Node < NodeVertices.Num(); ++Node)
		{
			const FVertexInfo& Vertex = Info[NodeVertices[Node]];
			FNodeShape& Shape = Shapes[Node];
			Shape.SortParent = Vertex.Parents[0];
			const FDreamCityId& First = Parents[Vertex.Parents[0]].Id;
			if (Vertex.Parents.Num() == 1)
			{
				if (Vertex.bAnchor || Vertex.bRoadStart || Vertex.bRoadEnd)
				{
					Shape.Kind = EDreamCityNodeKind::End;
					Shape.bStart = Vertex.bAnchor || Vertex.bRoadStart;
					continue;
				}
				Shape.Kind = EDreamCityNodeKind::SelfCrossing;
				Shape.Group = FDreamCityIdBuilder(EDreamCityIdKind::Node).Id(First).Id(First).Build();
			}
			else if (Vertex.Parents.Num() == 2)
			{
				Shape.Kind = EDreamCityNodeKind::Crossing;
				Shape.Group = FDreamCityIdBuilder(EDreamCityIdKind::Node).Id(First).Id(Parents[Vertex.Parents[1]].Id).Build();
			}
			else
			{
				Shape.Kind = EDreamCityNodeKind::Junction;
				TArray<FDreamCityId> Ids;
				for (const int32 Parent : Vertex.Parents)
				{
					Ids.Add(Parents[Parent].Id);
				}
				Shape.Group = FDreamCityIdBuilder(EDreamCityIdKind::Node).IdSet(Ids).Build();
			}
			Groups.FindOrAdd(Shape.Group).Add(Node);
		}
		// Within a group the ordinal counts along the smallest parent edge. Sorting each group on its own makes
		// the order the map is walked in irrelevant.
		for (TPair<FDreamCityId, TArray<int32>>& Group : Groups)
		{
			Group.Value.Sort([&](const int32 A, const int32 B)
			{
				const double ParamA = ParamOn(NodeVertices[A], Shapes[A].SortParent);
				const double ParamB = ParamOn(NodeVertices[B], Shapes[B].SortParent);
				if (ParamA != ParamB)
				{
					return ParamA < ParamB;
				}
				// Two nodes at one parameter: only a degenerate road gets here.
				const FVector2D& PA = Graph.Positions[NodeVertices[A]];
				const FVector2D& PB = Graph.Positions[NodeVertices[B]];
				return PA.X != PB.X ? PA.X < PB.X : PA.Y < PB.Y;
			});
		}

		const bool bRecord = Settings.bRecordRecipes;
		Result.Nodes.SetNum(NodeVertices.Num());
		for (int32 Node = 0; Node < NodeVertices.Num(); ++Node)
		{
			const int32 VertexIndex = NodeVertices[Node];
			const FVertexInfo& Vertex = Info[VertexIndex];
			const FNodeShape& Shape = Shapes[Node];
			FDreamCityNode& Out = Result.Nodes[Node];
			Out.Kind = Shape.Kind;
			Out.Layer = Layer;
			for (const int32 Parent : Vertex.Parents)
			{
				Out.Parents.Add(Parents[Parent].Id);
			}
			const FVector2D& XY = Graph.Positions[VertexIndex];
			Out.Position = FVector(XY.X, XY.Y, HeightOf(VertexIndex));

			const int32 Ordinal = Shape.Kind == EDreamCityNodeKind::End ? INDEX_NONE : Groups.FindChecked(Shape.Group).IndexOfByKey(Node);
			const int32 GroupSize = Shape.Kind == EDreamCityNodeKind::End ? 1 : Groups.FindChecked(Shape.Group).Num();
			DreamCityIds::FMade Made;
			switch (Shape.Kind)
			{
			case EDreamCityNodeKind::End:
				Made = DreamCityIds::EndNode(Out.Parents[0], Shape.bStart, bRecord);
				break;
			case EDreamCityNodeKind::Crossing:
				Made = DreamCityIds::CrossingNode(Out.Parents[0], Out.Parents[1], Ordinal, bRecord);
				break;
			case EDreamCityNodeKind::SelfCrossing:
				Made = DreamCityIds::SelfCrossingNode(Out.Parents[0], Ordinal, bRecord);
				break;
			case EDreamCityNodeKind::Junction:
				// The set alone names a junction; an ordinal is added only when two junctions share the set.
				Made = DreamCityIds::JunctionNode(Out.Parents, GroupSize > 1 ? Ordinal : INDEX_NONE, bRecord);
				break;
			}
			Out.Id = Made.Id;
			Result.Identities.Add(DreamCityIds::Record(Made));
		}

		// Sub-edges.
		Result.SubEdges.SetNum(Chains.Num());
		TMap<FDreamCityId, TArray<int32>> SubEdgeGroups;
		for (int32 ChainIndex = 0; ChainIndex < Chains.Num(); ++ChainIndex)
		{
			const FChain& Chain = Chains[ChainIndex];
			const FFineEdge& FirstEdge = Graph.Edges[Chain.Edges[0]];
			const FFineEdge& LastEdge = Graph.Edges[Chain.Edges.Last()];
			const FDreamCityParentEdge& Parent = Parents[FirstEdge.Parent];
			FDreamCitySubEdge& Out = Result.SubEdges[ChainIndex];
			Out.Parent = Parent.Id;
			Out.ParentIndex = FirstEdge.Parent;
			Out.StartNode = Info[Chain.Vertices[0]].NodeIndex;
			Out.EndNode = Info[Chain.Vertices.Last()].NodeIndex;
			Out.StartParam = FirstEdge.ParamAt(Chain.Vertices[0]);
			Out.EndParam = LastEdge.ParamAt(Chain.Vertices.Last());
			Out.Layer = Layer;
			Out.Class = Parent.Class;
			Out.Width = Parent.Width;
			Out.Sidewalk = Parent.Sidewalk;
			Out.ForwardLanes = Parent.ForwardLanes;
			Out.BackwardLanes = Parent.BackwardLanes;
			Out.Median = Parent.Median;
			Out.bRoundabout = Parent.bRoundabout;
			Out.Points.Reserve(Chain.Vertices.Num());
			for (int32 Step = 0; Step < Chain.Vertices.Num(); ++Step)
			{
				const int32 VertexIndex = Chain.Vertices[Step];
				const FFineEdge& Edge = Graph.Edges[Chain.Edges[Step == 0 ? 0 : Step - 1]];
				const FVector2D& XY = Graph.Positions[VertexIndex];
				Out.Points.Emplace(XY.X, XY.Y, Edge.ZAt(VertexIndex));
			}
			const FDreamCityId Group = DreamCityIds::SubEdge(Out.Parent, IdOfNode(Result, Out.StartNode), IdOfNode(Result, Out.EndNode), INDEX_NONE, false).Id;
			SubEdgeGroups.FindOrAdd(Group).Add(ChainIndex);
		}
		for (TPair<FDreamCityId, TArray<int32>>& Group : SubEdgeGroups)
		{
			Group.Value.Sort([&Result](const int32 A, const int32 B)
			{
				const FDreamCitySubEdge& EA = Result.SubEdges[A];
				const FDreamCitySubEdge& EB = Result.SubEdges[B];
				return EA.StartParam != EB.StartParam ? EA.StartParam < EB.StartParam : EA.EndParam < EB.EndParam;
			});
		}
		for (int32 Index = 0; Index < Result.SubEdges.Num(); ++Index)
		{
			FDreamCitySubEdge& Out = Result.SubEdges[Index];
			const FDreamCityId& A = IdOfNode(Result, Out.StartNode);
			const FDreamCityId& B = IdOfNode(Result, Out.EndNode);
			const TArray<int32>& Group = SubEdgeGroups.FindChecked(DreamCityIds::SubEdge(Out.Parent, A, B, INDEX_NONE, false).Id);
			// Only a closed road met at exactly two nodes, or a road between the same two crossings twice, has two
			// sub-edges between one pair of nodes; they are told apart by their order along the road.
			const DreamCityIds::FMade Made = DreamCityIds::SubEdge(Out.Parent, A, B, Group.Num() > 1 ? Group.IndexOfByKey(Index) : INDEX_NONE, bRecord);
			Out.Id = Made.Id;
			Result.Identities.Add(DreamCityIds::Record(Made, Out.Parent));
		}

		Result.JoinNodes.Init(INDEX_NONE, Joins.Num());
		for (int32 JoinIndex = 0; JoinIndex < Joins.Num(); ++JoinIndex)
		{
			if (JoinVertices[JoinIndex] != INDEX_NONE)
			{
				Result.JoinNodes[JoinIndex] = Info[JoinVertices[JoinIndex]].NodeIndex;
			}
		}
		return Result;
	}

	bool LessNode(const FDreamCityNode& A, const FDreamCityNode& B)
	{
		if (A.Id != B.Id)
		{
			return A.Id < B.Id;
		}
		if (A.Position.X != B.Position.X)
		{
			return A.Position.X < B.Position.X;
		}
		return A.Position.Y < B.Position.Y;
	}
}

int32 FDreamCityNetwork::FindNode(const FDreamCityId& Id) const
{
	const int32 Index = Algo::LowerBound(Nodes, Id, [](const FDreamCityNode& Node, const FDreamCityId& Value) { return Node.Id < Value; });
	return Nodes.IsValidIndex(Index) && Nodes[Index].Id == Id ? Index : INDEX_NONE;
}

int32 FDreamCityNetwork::FindSubEdge(const FDreamCityId& Id) const
{
	const int32 Index = Algo::LowerBound(SubEdges, Id, [](const FDreamCitySubEdge& Edge, const FDreamCityId& Value) { return Edge.Id < Value; });
	return SubEdges.IsValidIndex(Index) && SubEdges[Index].Id == Id ? Index : INDEX_NONE;
}

int32 FDreamCityNetwork::FindParentEdge(const FDreamCityId& Id) const
{
	const int32 Index = Algo::LowerBound(ParentEdges, Id, [](const FDreamCityParentEdge& Edge, const FDreamCityId& Value) { return Edge.Id < Value; });
	return ParentEdges.IsValidIndex(Index) && ParentEdges[Index].Id == Id ? Index : INDEX_NONE;
}

void FDreamCityLevelCache::BeginBuild()
{
	++Build;
	LevelsKept = 0;
	LevelsMade = 0;
}

void FDreamCityLevelCache::EndBuild()
{
	// A build whose networks were all taken whole asked for no level: what is kept is still what the next one may want.
	if (LevelsKept + LevelsMade == 0)
	{
		return;
	}
	for (auto It = Levels.CreateIterator(); It; ++It)
	{
		if (It.Value().Build != Build)
		{
			It.RemoveCurrent();
		}
	}
}

const TArray<uint8>* FDreamCityLevelCache::Find(const TArray<uint8>& Key)
{
	FEntry* Found = Levels.Find(FXxHash64::HashBuffer(Key.GetData(), Key.Num()).Hash);
	if (!Found || Found->Key != Key)
	{
		++LevelsMade;
		return nullptr;
	}
	Found->Build = Build;
	++LevelsKept;
	return &Found->Value;
}

void FDreamCityLevelCache::Keep(TArray<uint8>&& Key, TArray<uint8>&& Value)
{
	FEntry& Entry = Levels.FindOrAdd(FXxHash64::HashBuffer(Key.GetData(), Key.Num()).Hash);
	Entry.Key = MoveTemp(Key);
	Entry.Value = MoveTemp(Value);
	Entry.Build = Build;
}

namespace DreamCity
{
	FDreamCityId SourceId(const FGuid& Guid)
	{
		return DreamCityIds::Source(Guid, false).Id;
	}

	FDreamCityId ParentEdgeId(const FDreamCityId& Source)
	{
		return DreamCityIds::ParentEdge(Source, false).Id;
	}

	void LinkNodes(FDreamCityNetwork& Network)
	{
		for (FDreamCityNode& Node : Network.Nodes)
		{
			Node.Links.Reset();
		}
		for (int32 Index = 0; Index < Network.SubEdges.Num(); ++Index)
		{
			const FDreamCitySubEdge& SubEdge = Network.SubEdges[Index];
			const TArray<FVector>& Points = SubEdge.Points;
			const FVector2D Leave = FVector2D(Points[1] - Points[0]);
			const FVector2D Arrive = FVector2D(Points[Points.Num() - 2] - Points.Last());
			FDreamCityNodeLink& Leaving = Network.Nodes[SubEdge.StartNode].Links.AddDefaulted_GetRef();
			Leaving.SubEdge = Index;
			Leaving.bLeaves = true;
			Leaving.Angle = FMath::Atan2(Leave.Y, Leave.X);
			FDreamCityNodeLink& Arriving = Network.Nodes[SubEdge.EndNode].Links.AddDefaulted_GetRef();
			Arriving.SubEdge = Index;
			Arriving.bLeaves = false;
			Arriving.Angle = FMath::Atan2(Arrive.Y, Arrive.X);
		}
		for (FDreamCityNode& Node : Network.Nodes)
		{
			Node.Links.Sort([&Network](const FDreamCityNodeLink& A, const FDreamCityNodeLink& B)
			{
				if (A.Angle != B.Angle)
				{
					return A.Angle < B.Angle;
				}
				if (A.SubEdge != B.SubEdge)
				{
					return Network.SubEdges[A.SubEdge].Id < Network.SubEdges[B.SubEdge].Id;
				}
				return A.bLeaves && !B.bLeaves;
			});
		}
	}

	FDreamCityNetworkResult BuildRoadNetwork(const TConstArrayView<FDreamCityRoad> Roads, const FDreamCityNetworkSettings& Settings, FDreamCityPCGRunner* Runner,
		FDreamCityLevelCache* Levels)
	{
		using namespace DreamCityNetworkPrivate;

		FDreamCityNetworkResult Result;
		FDreamCityNetwork& Network = Result.Network;

		TOptional<FDreamCityPCGRunner> OwnRunner;
		if (!Runner)
		{
			OwnRunner.Emplace();
			Runner = &OwnRunner.GetValue();
		}

		// Parent edges, sorted by identity from the start so every index into them is final.
		for (int32 RoadIndex = 0; RoadIndex < Roads.Num(); ++RoadIndex)
		{
			const FDreamCityRoad& Road = Roads[RoadIndex];
			const bool bLaid = Road.ParentEdge.IsValid();
			const DreamCityIds::FMade Source = bLaid ? DreamCityIds::FMade() : DreamCityIds::Source(Road.Source, Settings.bRecordRecipes);
			const DreamCityIds::FMade Edge = bLaid ? DreamCityIds::FMade{ Road.ParentEdge, Road.ParentRecipe } : DreamCityIds::ParentEdge(Source.Id, Settings.bRecordRecipes);
			if (Road.Points.Num() < 2 || (Road.bClosed && Road.Points.Num() < 3))
			{
				FDreamCityDiagnostic& Diagnostic = Result.Diagnostics.AddDefaulted_GetRef();
				Diagnostic.Severity = EDreamCityDiagnosticSeverity::Error;
				Diagnostic.Code = TEXT("DCT5104");
				Diagnostic.Message = FString::Printf(TEXT("Road %d has too few points to be a road and was left out."), RoadIndex);
				Diagnostic.Ids = { Edge.Id };
				continue;
			}
			FDreamCityParentEdge& Parent = Network.ParentEdges.AddDefaulted_GetRef();
			Parent.Id = Edge.Id;
			Parent.Source = Source.Id;
			Parent.Road = RoadIndex;
			Parent.Kind = Road.Kind;
			Parent.Class = Road.Class;
			const bool bEdge = Road.Kind != EDreamCityRoadKind::Road;
			Parent.Width = bEdge ? 0.0 : Road.Width;
			Parent.Sidewalk = bEdge ? 0.0 : Road.Sidewalk;
			Parent.ForwardLanes = bEdge ? -1 : Road.ForwardLanes;
			Parent.BackwardLanes = bEdge ? -1 : Road.BackwardLanes;
			Parent.Median = bEdge ? -1.0 : Road.Median;
			Parent.Layer = bEdge ? 0 : Road.Layer;
			Parent.bClosed = Road.bClosed;
			Parent.Title = bEdge ? FString() : Road.Title;
			Parent.bRoundabout = !bEdge && Road.bRoundabout;
			Parent.bHeld = !bEdge && Road.bHeld;
			Parent.bDrawnNew = !bEdge && Road.bDrawnNew;
			Parent.Points = Road.Points;
			if (!bLaid)
			{
				Result.Identities.Add(DreamCityIds::Record(Source));
			}
			Result.Identities.Add(DreamCityIds::Record(Edge, Source.Id));
		}
		Network.ParentEdges.Sort([](const FDreamCityParentEdge& A, const FDreamCityParentEdge& B)
		{
			return A.Id != B.Id ? A.Id < B.Id : A.Road < B.Road;
		});

		// The ground first, then each level the further from it: the ends of roads that join a level nearer the ground are
		// nodes of that level, built before theirs, which they then end at.
		TArray<int32> Layers;
		for (const FDreamCityParentEdge& Parent : Network.ParentEdges)
		{
			Layers.AddUnique(Parent.Layer);
		}
		Layers.Sort([](const int32 A, const int32 B) { return FMath::Abs(A) != FMath::Abs(B) ? FMath::Abs(A) < FMath::Abs(B) : A < B; });
		const TArray<FJoin> Joins = FindJoins(Network.ParentEdges, Settings);
		TArray<int32> JoinNodes;
		JoinNodes.Init(INDEX_NONE, Joins.Num());

		for (const int32 Layer : Layers)
		{
			TArray<int32> LayerParents;
			for (int32 ParentIndex = 0; ParentIndex < Network.ParentEdges.Num(); ++ParentIndex)
			{
				if (Network.ParentEdges[ParentIndex].Layer == Layer)
				{
					LayerParents.Add(ParentIndex);
				}
			}

			// Each layer is fused on its own and flat: on one layer every crossing is a junction whatever the
			// heights, and roads on different layers never meet. Heights come back from the authored points. Where a
			// road of another level joins a road of this one away from any vertex of it, that road is given one there,
			// on its own line, for the join to be a node.
			TArray<TArray<FVector2D>> Lines;
			for (const int32 ParentIndex : LayerParents)
			{
				const FDreamCityParentEdge& Parent = Network.ParentEdges[ParentIndex];
				TArray<FVector2D>& Line = Lines.AddDefaulted_GetRef();
				for (int32 Point = 0; Point < Parent.Points.Num(); ++Point)
				{
					Line.Emplace(Parent.Points[Point].X, Parent.Points[Point].Y);
					TArray<const FJoin*, TInlineAllocator<4>> Here;
					for (const FJoin& Join : Joins)
					{
						if (Join.bInsert && Join.Host == ParentIndex && Join.Segment == Point)
						{
							Here.Add(&Join);
						}
					}
					Here.Sort([](const FJoin& A, const FJoin& B) { return A.Along < B.Along; });
					for (const FJoin* Join : Here)
					{
						Line.Add(Join->Position);
					}
				}
			}

			// What PCGEx is given, as bytes: a level fused before from the same is taken as it fused it.
			TArray<uint8> Key;
			if (Levels)
			{
				FMemoryWriter Writer(Key);
				double Tolerance = Settings.FuseTolerance;
				Writer << Tolerance;
				for (int32 Index = 0; Index < Lines.Num(); ++Index)
				{
					uint8 bClosed = Network.ParentEdges[LayerParents[Index]].bClosed ? 1 : 0;
					Writer << Lines[Index] << bClosed;
				}
			}
			FLayerGraph Graph;
			const TArray<uint8>* Kept = Levels ? Levels->Find(Key) : nullptr;
			if (Kept)
			{
				FMemoryReader Reader(*Kept);
				TArray<FIntPoint> Ends;
				Reader << Graph.Positions << Ends;
				for (const FIntPoint& End : Ends)
				{
					FFineEdge& Edge = Graph.Edges.AddDefaulted_GetRef();
					Edge.A = End.X;
					Edge.B = End.Y;
				}
			}
			else
			{
				TArray<TStrongObjectPtr<UPCGBasePointData>> Paths;
				FPCGDataCollection Inputs;
				for (int32 Index = 0; Index < Lines.Num(); ++Index)
				{
					const FDreamCityParentEdge& Parent = Network.ParentEdges[LayerParents[Index]];
					const TArray<FVector2D>& Line = Lines[Index];
					UPCGBasePointData* Path = NewObject<UPCGPointArrayData>();
					Path->SetNumPoints(Line.Num());
					TPCGValueRange<FTransform> Transforms = Path->GetTransformValueRange();
					for (int32 Point = 0; Point < Line.Num(); ++Point)
					{
						Transforms[Point] = FTransform(FVector(Line[Point].X, Line[Point].Y, 0.0));
					}
					PCGExPaths::Helpers::SetClosedLoop(Path, Parent.bClosed);
					Paths.Emplace(Path);
					FDreamCityPCGRunner::AddInput(Inputs, PCGExPaths::Labels::SourcePathsLabel, Path);
				}

				const TStrongObjectPtr<UPCGExPathToClustersSettings> ToClusters(NewObject<UPCGExPathToClustersSettings>());
				ToClusters->bFusePaths = true;
				ToClusters->PointPointIntersectionDetails.FuseDetails.Tolerance = Settings.FuseTolerance;
				ToClusters->bFindPointEdgeIntersections = true;
				ToClusters->PointEdgeIntersectionDetails.FuseDetails.Tolerance = Settings.FuseTolerance;
				ToClusters->bFindEdgeEdgeIntersections = true;
				const FDreamCityPCGRun Run = Runner->Run(ToClusters.Get(), Inputs);

				FString Error;
				if (!Run.bCompleted || !ReadClusters(Run, Graph, Error))
				{
					FDreamCityDiagnostic& Diagnostic = Result.Diagnostics.AddDefaulted_GetRef();
					Diagnostic.Severity = EDreamCityDiagnosticSeverity::Error;
					Diagnostic.Code = TEXT("DCT5901");
					Diagnostic.Message = Run.bCompleted
						? FString::Printf(TEXT("Path : To Clusters gave layer %d back in a form the layout cannot read: %s."), Layer, *Error)
						: FString::Printf(TEXT("Path : To Clusters did not finish layer %d."), Layer);
					return Result;
				}
				if (Levels)
				{
					TArray<uint8> Value;
					FMemoryWriter Writer(Value);
					TArray<FIntPoint> Ends;
					for (const FFineEdge& Edge : Graph.Edges)
					{
						Ends.Emplace(Edge.A, Edge.B);
					}
					Writer << Graph.Positions << Ends;
					Levels->Keep(MoveTemp(Key), MoveTemp(Value));
				}
			}

			// The joins onto this layer's roads, and the ends of this layer's roads that came to be nodes of a level
			// nearer the ground, built already.
			TArray<FJoin> LayerJoins;
			TArray<int32> LayerJoinIndices;
			TArray<FLanding> Landings;
			for (int32 JoinIndex = 0; JoinIndex < Joins.Num(); ++JoinIndex)
			{
				const FJoin& Join = Joins[JoinIndex];
				if (Network.ParentEdges[Join.Host].Layer == Layer)
				{
					LayerJoins.Add(Join);
					LayerJoinIndices.Add(JoinIndex);
				}
				else if (Network.ParentEdges[Join.Parent].Layer == Layer && JoinNodes[JoinIndex] != INDEX_NONE)
				{
					FLanding& Landing = Landings.AddDefaulted_GetRef();
					Landing.Parent = Join.Parent;
					Landing.bStart = Join.bStart;
					Landing.Node = JoinNodes[JoinIndex];
					Landing.Id = Network.Nodes[Landing.Node].Id;
				}
			}

			FLayerBuilder Builder(Network.ParentEdges, MoveTemp(Graph), Layer, Settings, LayerJoins, Landings);
			Builder.MatchParents(LayerParents, Result.Diagnostics);
			FLayerResult LayerResult = Builder.Build();

			const int32 NodeOffset = Network.Nodes.Num();
			for (int32 LayerJoin = 0; LayerJoin < LayerJoinIndices.Num(); ++LayerJoin)
			{
				const int32 Node = LayerResult.JoinNodes[LayerJoin];
				JoinNodes[LayerJoinIndices[LayerJoin]] = Node == INDEX_NONE ? Node : Node + NodeOffset;
			}
			Network.Nodes.Append(MoveTemp(LayerResult.Nodes));
			for (FDreamCitySubEdge& SubEdge : LayerResult.SubEdges)
			{
				// An end that joined a level nearer the ground is that level's node, and takes its place and its height.
				for (const bool bStart : { true, false })
				{
					int32& Node = bStart ? SubEdge.StartNode : SubEdge.EndNode;
					if (Node < 0)
					{
						Node = Landings[-1 - Node].Node;
						(bStart ? SubEdge.Points[0] : SubEdge.Points.Last()) = Network.Nodes[Node].Position;
					}
					else
					{
						Node += NodeOffset;
					}
				}
				Network.SubEdges.Add(MoveTemp(SubEdge));
			}
			Result.Identities.Append(MoveTemp(LayerResult.Identities));
		}

		// Everything in identity order, so nothing downstream sees the order PCGEx produced things in.
		TArray<int32> NodeOrder;
		for (int32 Index = 0; Index < Network.Nodes.Num(); ++Index)
		{
			NodeOrder.Add(Index);
		}
		NodeOrder.Sort([&Network](const int32 A, const int32 B) { return LessNode(Network.Nodes[A], Network.Nodes[B]); });
		TArray<int32> NodeRemap;
		NodeRemap.SetNum(NodeOrder.Num());
		TArray<FDreamCityNode> SortedNodes;
		SortedNodes.Reserve(NodeOrder.Num());
		for (int32 Rank = 0; Rank < NodeOrder.Num(); ++Rank)
		{
			NodeRemap[NodeOrder[Rank]] = Rank;
			SortedNodes.Add(MoveTemp(Network.Nodes[NodeOrder[Rank]]));
		}
		Network.Nodes = MoveTemp(SortedNodes);
		for (FDreamCitySubEdge& SubEdge : Network.SubEdges)
		{
			SubEdge.StartNode = NodeRemap[SubEdge.StartNode];
			SubEdge.EndNode = NodeRemap[SubEdge.EndNode];
		}
		Network.SubEdges.Sort([](const FDreamCitySubEdge& A, const FDreamCitySubEdge& B)
		{
			if (A.Id != B.Id)
			{
				return A.Id < B.Id;
			}
			return A.StartParam != B.StartParam ? A.StartParam < B.StartParam : A.EndParam < B.EndParam;
		});

		// What junction shaping reads: every node's sub-edges, counter-clockwise by the way they leave it.
		LinkNodes(Network);

		Result.bCompleted = true;
		return Result;
	}
}
