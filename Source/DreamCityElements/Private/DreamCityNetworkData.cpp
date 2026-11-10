// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityNetworkData.h"

#include "Clusters/PCGExClusterCommon.h"
#include "Data/PCGBasePointData.h"
#include "Data/PCGExClusterData.h"
#include "Data/PCGPointArrayData.h"
#include "DreamCityPCGAttributes.h"
#include "Metadata/PCGMetadata.h"
#include "Paths/PCGExPathsHelpers.h"
#include "PCGContext.h"
#include "PCGExH.h"

namespace DreamCityNetworkDataPrivate
{
	using namespace DreamCityPCGAttributes;

	/** The vertex of a node, and the vertices of a sub-edge's bends in order, as NetworkToCluster numbers them. */
	struct FNumbering
	{
		/** Per sub-edge, the vertex of its first bend. */
		TArray<int32> FirstBend;
		int32 NumVertices = 0;

		explicit FNumbering(const FDreamCityNetwork& Network)
		{
			NumVertices = Network.Nodes.Num();
			for (const FDreamCitySubEdge& SubEdge : Network.SubEdges)
			{
				FirstBend.Add(NumVertices);
				NumVertices += FMath::Max(0, SubEdge.Points.Num() - 2);
			}
		}

		/** The vertex at a sub-edge's point: its nodes at either end, its bends between. */
		int32 VertexAt(const FDreamCityNetwork& Network, const int32 SubEdge, const int32 Point) const
		{
			const FDreamCitySubEdge& Edge = Network.SubEdges[SubEdge];
			if (Point == 0)
			{
				return Edge.StartNode;
			}
			if (Point == Edge.Points.Num() - 1)
			{
				return Edge.EndNode;
			}
			return FirstBend[SubEdge] + Point - 1;
		}
	};

	/** The connected parts of the network, each its sub-edges in order; the parts ordered by their first sub-edge. */
	TArray<TArray<int32>> ConnectedParts(const FDreamCityNetwork& Network)
	{
		TArray<int32> Root;
		Root.SetNum(Network.Nodes.Num());
		for (int32 Node = 0; Node < Root.Num(); ++Node)
		{
			Root[Node] = Node;
		}
		const auto Find = [&Root](int32 Node)
		{
			while (Root[Node] != Node)
			{
				Root[Node] = Root[Root[Node]];
				Node = Root[Node];
			}
			return Node;
		};
		for (const FDreamCitySubEdge& SubEdge : Network.SubEdges)
		{
			const int32 A = Find(SubEdge.StartNode);
			const int32 B = Find(SubEdge.EndNode);
			Root[FMath::Max(A, B)] = FMath::Min(A, B);
		}
		TArray<TArray<int32>> Parts;
		TMap<int32, int32> PartOf;
		for (int32 Index = 0; Index < Network.SubEdges.Num(); ++Index)
		{
			const int32 Part = Find(Network.SubEdges[Index].StartNode);
			int32* Found = PartOf.Find(Part);
			if (!Found)
			{
				Found = &PartOf.Add(Part, Parts.Num());
				Parts.AddDefaulted();
			}
			Parts[*Found].Add(Index);
		}
		return Parts;
	}

	/** A new entry for every point of a data, in point order. */
	TPCGValueRange<int64> AddEntries(UPCGBasePointData& Data)
	{
		TPCGValueRange<int64> Entries = Data.GetMetadataEntryValueRange();
		UPCGMetadata* Metadata = Data.MutableMetadata();
		for (int64& Entry : Entries)
		{
			Entry = Metadata->AddEntry();
		}
		return Entries;
	}

	template <typename T>
	FPCGMetadataAttribute<T>* Create(FPCGMetadataDomain& Domain, const FName Name, const T& Default = T{})
	{
		return Domain.CreateAttribute<T>(Name, Default, /*bAllowsInterpolation=*/false, /*bOverrideParent=*/false);
	}

	template <typename T>
	const FPCGMetadataAttribute<T>* Find(const FPCGMetadataDomain* Domain, const FName Name)
	{
		return Domain ? Domain->GetConstTypedAttribute<T>(Name) : nullptr;
	}

	const FPCGMetadataDomain* ElementsOf(const UPCGBasePointData& Data)
	{
		const UPCGMetadata* Metadata = Data.ConstMetadata();
		return Metadata ? Metadata->GetConstMetadataDomain(PCGMetadataDomainID::Elements) : nullptr;
	}

	FString ParentsText(TConstArrayView<FDreamCityId> Parents)
	{
		return FString::JoinBy(Parents, TEXT(","), [](const FDreamCityId& Parent) { return Parent.ToString(); });
	}

	bool ParseParents(const FString& Text, TArray<FDreamCityId>& OutParents)
	{
		TArray<FString> Parts;
		Text.ParseIntoArray(Parts, TEXT(","), /*InCullEmpty=*/true);
		for (const FString& Part : Parts)
		{
			if (!FDreamCityId::Parse(Part, OutParents.AddDefaulted_GetRef()))
			{
				return false;
			}
		}
		return true;
	}

	template <typename EnumType>
	FName EnumName(const EnumType Value)
	{
		return FName(*StaticEnum<EnumType>()->GetNameStringByValue(static_cast<int64>(Value)));
	}

	template <typename EnumType>
	bool ParseEnum(const FName Name, EnumType& OutValue)
	{
		const int64 Value = StaticEnum<EnumType>()->GetValueByNameString(Name.ToString());
		OutValue = static_cast<EnumType>(Value);
		return Value != INDEX_NONE;
	}

	/** Slots indices up to Count are filled once each, in any order. */
	template <typename T>
	bool Place(TArray<T>& Into, TArray<bool>& Filled, const int32 Index, T&& Value)
	{
		if (!Filled.IsValidIndex(Index) || Filled[Index])
		{
			return false;
		}
		Filled[Index] = true;
		Into[Index] = MoveTemp(Value);
		return true;
	}

	bool Fail(FString* OutError, const FString& Reason)
	{
		if (OutError)
		{
			*OutError = Reason;
		}
		return false;
	}
}

void FDreamCityNetworkData::AddTo(FPCGDataCollection& Collection) const
{
	const FString PairTag = FString::Printf(TEXT("%s:%lld"), *PCGExClusters::Labels::TagStr_PCGExCluster, Pair);
	const auto Add = [&Collection](const UPCGData* Data, const FName Pin, TSet<FString> Tags)
	{
		FPCGTaggedData& Tagged = Collection.TaggedData.Emplace_GetRef();
		Tagged.Data = Data;
		Tagged.Pin = Pin;
		Tagged.Tags = MoveTemp(Tags);
	};
	if (Vtx)
	{
		Add(Vtx, PCGExClusters::Labels::OutputVerticesLabel, { PairTag, PCGExClusters::Labels::TagStr_PCGExVtx });
	}
	for (const UPCGBasePointData* Set : Edges)
	{
		Add(Set, PCGExClusters::Labels::OutputEdgesLabel, { PairTag, PCGExClusters::Labels::TagStr_PCGExEdges });
	}
	for (const UPCGBasePointData* Road : Roads)
	{
		Add(Road, DreamCity::NetworkAttributes::RoadsPin, {});
	}
}

namespace DreamCity
{
	FDreamCityNetworkData NetworkToCluster(const FDreamCityNetwork& Network, FPCGContext* Context)
	{
		using namespace DreamCityNetworkDataPrivate;
		using namespace DreamCity::NetworkAttributes;

		FDreamCityNetworkData Out;
		const FNumbering Numbering(Network);

		// How many pieces meet at each vertex: PCGEx keeps the count beside the vertex's key.
		TArray<int32> Degree;
		Degree.Init(0, Numbering.NumVertices);
		for (int32 SubEdge = 0; SubEdge < Network.SubEdges.Num(); ++SubEdge)
		{
			for (int32 Point = 0; Point + 1 < Network.SubEdges[SubEdge].Points.Num(); ++Point)
			{
				++Degree[Numbering.VertexAt(Network, SubEdge, Point)];
				++Degree[Numbering.VertexAt(Network, SubEdge, Point + 1)];
			}
		}

		// The vertices: the nodes, then the bends.
		UPCGBasePointData* Vtx = FPCGContext::NewObject_AnyThread<UPCGExClusterNodesData>(Context);
		Vtx->SetNumPoints(Numbering.NumVertices);
		{
			TPCGValueRange<FTransform> Transforms = Vtx->GetTransformValueRange();
			const TPCGValueRange<int64> Entries = AddEntries(*Vtx);
			FPCGMetadataDomain& Domain = *Vtx->MutableMetadata()->GetMetadataDomain(PCGMetadataDomainID::Elements);
			FPCGMetadataAttribute<int64>* Keys = Create<int64>(Domain, PCGExClusters::Labels::Attr_PCGExVtxIdx);
			FPCGMetadataAttribute<int64>* Ids = Create<int64>(Domain, NodeId);
			FPCGMetadataAttribute<int32>* Indices = Create<int32>(Domain, NodeIndex, INDEX_NONE);
			FPCGMetadataAttribute<FName>* Kinds = Create<FName>(Domain, NodeKind);
			FPCGMetadataAttribute<FString>* ParentLists = Create<FString>(Domain, Parents);
			FPCGMetadataAttribute<int32>* Layers = Create<int32>(Domain, Layer);
			FPCGMetadataAttribute<FVector>* OriginalPositions = Create<FVector>(Domain, OriginalPosition);
			for (int32 Vertex = 0; Vertex < Numbering.NumVertices; ++Vertex)
			{
				Keys->SetValue(Entries[Vertex], static_cast<int64>(PCGEx::H64(static_cast<uint32>(Vertex), static_cast<uint32>(Degree[Vertex]))));
			}
			for (int32 Node = 0; Node < Network.Nodes.Num(); ++Node)
			{
				const FDreamCityNode& Each = Network.Nodes[Node];
				Transforms[Node] = FTransform(Each.Position);
				OriginalPositions->SetValue(Entries[Node], Each.Position);
				Ids->SetValue(Entries[Node], Bits(Each.Id));
				Indices->SetValue(Entries[Node], Node);
				Kinds->SetValue(Entries[Node], EnumName(Each.Kind));
				ParentLists->SetValue(Entries[Node], ParentsText(Each.Parents));
				Layers->SetValue(Entries[Node], Each.Layer);
			}
			for (int32 SubEdge = 0; SubEdge < Network.SubEdges.Num(); ++SubEdge)
			{
				const FDreamCitySubEdge& Each = Network.SubEdges[SubEdge];
				for (int32 Point = 1; Point + 1 < Each.Points.Num(); ++Point)
				{
					const int32 Vertex = Numbering.VertexAt(Network, SubEdge, Point);
					Transforms[Vertex] = FTransform(Each.Points[Point]);
					OriginalPositions->SetValue(Entries[Vertex], Each.Points[Point]);
					Layers->SetValue(Entries[Vertex], Each.Layer);
				}
			}
		}
		Out.Vtx = Vtx;
		Out.Pair = static_cast<int64>(Vtx->GetUniqueID());

		// The edges, a set per connected part: each sub-edge's pieces from its start to its end.
		const TConstPCGValueRange<FTransform> VertexTransforms = Vtx->GetConstTransformValueRange();
		for (const TArray<int32>& Part : ConnectedParts(Network))
		{
			int32 NumPieces = 0;
			for (const int32 SubEdge : Part)
			{
				NumPieces += FMath::Max(0, Network.SubEdges[SubEdge].Points.Num() - 1);
			}
			UPCGBasePointData* Set = FPCGContext::NewObject_AnyThread<UPCGExClusterEdgesData>(Context);
			Set->SetNumPoints(NumPieces);
			TPCGValueRange<FTransform> Transforms = Set->GetTransformValueRange();
			const TPCGValueRange<int64> Entries = AddEntries(*Set);
			FPCGMetadataDomain& Domain = *Set->MutableMetadata()->GetMetadataDomain(PCGMetadataDomainID::Elements);
			FPCGMetadataAttribute<int64>* Endpoints = Create<int64>(Domain, PCGExClusters::Labels::Attr_PCGExEdgeIdx);
			FPCGMetadataAttribute<int64>* Ids = Create<int64>(Domain, SubEdgeId);
			FPCGMetadataAttribute<int32>* Indices = Create<int32>(Domain, SubEdgeIndex);
			FPCGMetadataAttribute<int32>* Pieces = Create<int32>(Domain, Piece);
			FPCGMetadataAttribute<int64>* ParentIds = Create<int64>(Domain, NetworkAttributes::ParentEdgeId);
			FPCGMetadataAttribute<int32>* ParentIndices = Create<int32>(Domain, ParentIndex);
			FPCGMetadataAttribute<int32>* Starts = Create<int32>(Domain, StartNode);
			FPCGMetadataAttribute<int32>* Ends = Create<int32>(Domain, EndNode);
			FPCGMetadataAttribute<double>* StartParams = Create<double>(Domain, StartParam);
			FPCGMetadataAttribute<double>* EndParams = Create<double>(Domain, EndParam);
			FPCGMetadataAttribute<FVector>* StartPoints = Create<FVector>(Domain, StartPoint);
			FPCGMetadataAttribute<FVector>* EndPoints = Create<FVector>(Domain, EndPoint);
			FPCGMetadataAttribute<int32>* StartLinks = Create<int32>(Domain, StartLink);
			FPCGMetadataAttribute<int32>* EndLinks = Create<int32>(Domain, EndLink);
			FPCGMetadataAttribute<double>* StartAngles = Create<double>(Domain, StartAngle);
			FPCGMetadataAttribute<double>* EndAngles = Create<double>(Domain, EndAngle);
			FPCGMetadataAttribute<int32>* Layers = Create<int32>(Domain, Layer);
			FPCGMetadataAttribute<FName>* Classes = Create<FName>(Domain, Class);
			FPCGMetadataAttribute<double>* Widths = Create<double>(Domain, Width);
			FPCGMetadataAttribute<double>* Sidewalks = Create<double>(Domain, Sidewalk);
			FPCGMetadataAttribute<int32>* Forwards = Create<int32>(Domain, ForwardLanes, -1);
			FPCGMetadataAttribute<int32>* Backwards = Create<int32>(Domain, BackwardLanes, -1);
			FPCGMetadataAttribute<double>* Medians = Create<double>(Domain, Median, -1.0);
			FPCGMetadataAttribute<bool>* Rings = Create<bool>(Domain, Roundabout, false);

			int32 Item = 0;
			for (const int32 SubEdge : Part)
			{
				const FDreamCitySubEdge& Each = Network.SubEdges[SubEdge];
				// Where the sub-edge sits among the links of the nodes it leaves and arrives at.
				int32 Leaves = INDEX_NONE;
				int32 Arrives = INDEX_NONE;
				const TArray<FDreamCityNodeLink>& StartLinksOf = Network.Nodes[Each.StartNode].Links;
				const TArray<FDreamCityNodeLink>& EndLinksOf = Network.Nodes[Each.EndNode].Links;
				for (int32 Link = 0; Link < StartLinksOf.Num() && Leaves == INDEX_NONE; ++Link)
				{
					Leaves = StartLinksOf[Link].SubEdge == SubEdge && StartLinksOf[Link].bLeaves ? Link : INDEX_NONE;
				}
				for (int32 Link = 0; Link < EndLinksOf.Num() && Arrives == INDEX_NONE; ++Link)
				{
					Arrives = EndLinksOf[Link].SubEdge == SubEdge && !EndLinksOf[Link].bLeaves ? Link : INDEX_NONE;
				}
				for (int32 Point = 0; Point + 1 < Each.Points.Num(); ++Point, ++Item)
				{
					const int32 A = Numbering.VertexAt(Network, SubEdge, Point);
					const int32 B = Numbering.VertexAt(Network, SubEdge, Point + 1);
					Transforms[Item] = FTransform((VertexTransforms[A].GetLocation() + VertexTransforms[B].GetLocation()) * 0.5);
					const int64 Entry = Entries[Item];
					Endpoints->SetValue(Entry, static_cast<int64>(PCGEx::H64(static_cast<uint32>(A), static_cast<uint32>(B))));
					Ids->SetValue(Entry, Bits(Each.Id));
					Indices->SetValue(Entry, SubEdge);
					Pieces->SetValue(Entry, Point);
					ParentIds->SetValue(Entry, Bits(Each.Parent));
					ParentIndices->SetValue(Entry, Each.ParentIndex);
					Starts->SetValue(Entry, Each.StartNode);
					Ends->SetValue(Entry, Each.EndNode);
					StartParams->SetValue(Entry, Each.StartParam);
					EndParams->SetValue(Entry, Each.EndParam);
					StartPoints->SetValue(Entry, Each.Points[0]);
					EndPoints->SetValue(Entry, Each.Points.Last());
					StartLinks->SetValue(Entry, Leaves);
					EndLinks->SetValue(Entry, Arrives);
					StartAngles->SetValue(Entry, StartLinksOf.IsValidIndex(Leaves) ? StartLinksOf[Leaves].Angle : 0.0);
					EndAngles->SetValue(Entry, EndLinksOf.IsValidIndex(Arrives) ? EndLinksOf[Arrives].Angle : 0.0);
					Layers->SetValue(Entry, Each.Layer);
					Classes->SetValue(Entry, Each.Class);
					Widths->SetValue(Entry, Each.Width);
					Sidewalks->SetValue(Entry, Each.Sidewalk);
					Forwards->SetValue(Entry, Each.ForwardLanes);
					Backwards->SetValue(Entry, Each.BackwardLanes);
					Medians->SetValue(Entry, Each.Median);
					Rings->SetValue(Entry, Each.bRoundabout);
				}
			}
			Out.Edges.Add(Set);
		}

		// The roads, a path each.
		for (int32 Index = 0; Index < Network.ParentEdges.Num(); ++Index)
		{
			const FDreamCityParentEdge& Parent = Network.ParentEdges[Index];
			UPCGBasePointData* Path = FPCGContext::NewPointData_AnyThread(Context);
			Path->SetNumPoints(Parent.Points.Num());
			TPCGValueRange<FTransform> Transforms = Path->GetTransformValueRange();
			for (int32 Point = 0; Point < Parent.Points.Num(); ++Point)
			{
				Transforms[Point] = FTransform(Parent.Points[Point]);
			}
			PCGExPaths::Helpers::SetClosedLoop(Path, Parent.bClosed);
			FPCGMetadataDomain& Domain = *Path->MutableMetadata()->GetMetadataDomain(PCGMetadataDomainID::Data);
			SetData<int64>(Domain, NetworkAttributes::ParentEdgeId, Bits(Parent.Id));
			SetData<int32>(Domain, ParentIndex, Index);
			SetData<int64>(Domain, NetworkAttributes::SourceId, Bits(Parent.Source));
			SetData<int32>(Domain, Road, Parent.Road);
			SetData<FName>(Domain, RoadKind, EnumName(Parent.Kind));
			SetData<FName>(Domain, Class, Parent.Class);
			SetData<double>(Domain, Width, Parent.Width);
			SetData<double>(Domain, Sidewalk, Parent.Sidewalk);
			SetData<int32>(Domain, ForwardLanes, Parent.ForwardLanes);
			SetData<int32>(Domain, BackwardLanes, Parent.BackwardLanes);
			SetData<double>(Domain, Median, Parent.Median);
			SetData<int32>(Domain, Layer, Parent.Layer);
			SetData<FString>(Domain, Title, Parent.Title);
			SetData<bool>(Domain, Roundabout, Parent.bRoundabout);
			Out.Roads.Add(Path);
		}
		return Out;
	}

	bool ClusterToNetwork(const UPCGBasePointData& Vtx, const TConstArrayView<const UPCGBasePointData*> Edges, const TConstArrayView<const UPCGBasePointData*> Roads,
		FDreamCityNetwork& OutNetwork, FString* OutError)
	{
		using namespace DreamCityNetworkDataPrivate;
		using namespace DreamCity::NetworkAttributes;

		FDreamCityNetwork Network;

		// The roads: each path's fields, at its place among the parent edges.
		Network.ParentEdges.SetNum(Roads.Num());
		TArray<bool> ParentFilled;
		ParentFilled.Init(false, Roads.Num());
		for (const UPCGBasePointData* Path : Roads)
		{
			const UPCGMetadata* Metadata = Path ? Path->ConstMetadata() : nullptr;
			const FPCGMetadataDomain* Domain = Metadata ? Metadata->GetConstMetadataDomain(PCGMetadataDomainID::Data) : nullptr;
			if (!Domain || !Domain->GetConstTypedAttribute<int32>(ParentIndex))
			{
				return Fail(OutError, TEXT("A road carries no parent edge."));
			}
			FDreamCityParentEdge Parent;
			Parent.Id = FromBits(GetData<int64>(*Domain, NetworkAttributes::ParentEdgeId), EDreamCityIdKind::Edge);
			Parent.Source = FromBits(GetData<int64>(*Domain, NetworkAttributes::SourceId), EDreamCityIdKind::Source);
			Parent.Road = GetData<int32>(*Domain, Road);
			if (!ParseEnum(GetData<FName>(*Domain, RoadKind), Parent.Kind))
			{
				return Fail(OutError, TEXT("A road is of no kind a road can be."));
			}
			Parent.Class = GetData<FName>(*Domain, Class);
			Parent.Width = GetData<double>(*Domain, Width);
			Parent.Sidewalk = GetData<double>(*Domain, Sidewalk);
			Parent.ForwardLanes = Domain->GetConstTypedAttribute<int32>(ForwardLanes) ? GetData<int32>(*Domain, ForwardLanes) : -1;
			Parent.BackwardLanes = Domain->GetConstTypedAttribute<int32>(BackwardLanes) ? GetData<int32>(*Domain, BackwardLanes) : -1;
			Parent.Median = Domain->GetConstTypedAttribute<double>(Median) ? GetData<double>(*Domain, Median) : -1.0;
			Parent.Layer = GetData<int32>(*Domain, Layer);
			Parent.Title = Domain->GetConstTypedAttribute<FString>(Title) ? GetData<FString>(*Domain, Title) : FString();
			Parent.bRoundabout = Domain->GetConstTypedAttribute<bool>(Roundabout) && GetData<bool>(*Domain, Roundabout);
			Parent.bClosed = PCGExPaths::Helpers::GetClosedLoop(Path);
			for (const FTransform& Transform : Path->GetConstTransformValueRange())
			{
				Parent.Points.Add(Transform.GetLocation());
			}
			if (!Place(Network.ParentEdges, ParentFilled, GetData<int32>(*Domain, ParentIndex), MoveTemp(Parent)))
			{
				return Fail(OutError, TEXT("Two roads claim one place, or one claims a place out of range."));
			}
		}

		// The vertices: nodes at their places, bends by their PCGEx keys.
		const FPCGMetadataDomain* VtxDomain = ElementsOf(Vtx);
		const FPCGMetadataAttribute<int64>* Keys = Find<int64>(VtxDomain, PCGExClusters::Labels::Attr_PCGExVtxIdx);
		const FPCGMetadataAttribute<int32>* NodeIndices = Find<int32>(VtxDomain, NodeIndex);
		if (!Keys || !NodeIndices)
		{
			return Fail(OutError, TEXT("The vertices are not a network's: no PCGEx/VData or no DC/NodeIndex."));
		}
		const FPCGMetadataAttribute<int64>* NodeIds = Find<int64>(VtxDomain, NodeId);
		const FPCGMetadataAttribute<FName>* NodeKinds = Find<FName>(VtxDomain, NodeKind);
		const FPCGMetadataAttribute<FString>* ParentLists = Find<FString>(VtxDomain, Parents);
		const FPCGMetadataAttribute<int32>* VertexLayers = Find<int32>(VtxDomain, Layer);
		const FPCGMetadataAttribute<FVector>* OriginalPositions = Find<FVector>(VtxDomain, OriginalPosition);
		const TConstPCGValueRange<int64> VertexEntries = Vtx.GetConstMetadataEntryValueRange();
		const TConstPCGValueRange<FTransform> VertexTransforms = Vtx.GetConstTransformValueRange();
		TMap<uint32, int32> VertexOfKey;
		TArray<int32> NodeVertex;
		// Older clusters have no original positions. Their endpoint Z stays authored, and links are rebuilt.
		bool bGeometryChanged = !OriginalPositions;
		for (int32 Vertex = 0; Vertex < VertexEntries.Num(); ++Vertex)
		{
			bGeometryChanged |= OriginalPositions && VertexTransforms[Vertex].GetLocation() != GetItem<FVector>(OriginalPositions, VertexEntries, Vertex);
			VertexOfKey.Add(PCGEx::H64A(static_cast<uint64>(GetItem<int64>(Keys, VertexEntries, Vertex))), Vertex);
			const int32 Node = GetItem<int32>(NodeIndices, VertexEntries, Vertex, INDEX_NONE);
			if (Node != INDEX_NONE)
			{
				if (Node < 0 || Node >= VertexEntries.Num())
				{
					return Fail(OutError, TEXT("A vertex claims a node out of range."));
				}
				if (NodeVertex.Num() <= Node)
				{
					NodeVertex.SetNum(Node + 1);
				}
				NodeVertex[Node] = Vertex + 1;
			}
		}
		Network.Nodes.SetNum(NodeVertex.Num());
		for (int32 Node = 0; Node < NodeVertex.Num(); ++Node)
		{
			const int32 Vertex = NodeVertex[Node] - 1;
			if (Vertex < 0)
			{
				return Fail(OutError, FString::Printf(TEXT("No vertex holds node %d."), Node));
			}
			FDreamCityNode& Out = Network.Nodes[Node];
			Out.Id = FromBits(GetItem<int64>(NodeIds, VertexEntries, Vertex), EDreamCityIdKind::Node);
			if (!ParseEnum(GetItem<FName>(NodeKinds, VertexEntries, Vertex), Out.Kind) || !ParseParents(GetItem<FString>(ParentLists, VertexEntries, Vertex), Out.Parents))
			{
				return Fail(OutError, FString::Printf(TEXT("Node %d's kind or parent edges do not read."), Node));
			}
			Out.Position = VertexTransforms[Vertex].GetLocation();
			Out.Layer = GetItem<int32>(VertexLayers, VertexEntries, Vertex);
		}

		// The pieces of every sub-edge, from every edge set.
		struct FPieceAt
		{
			const UPCGBasePointData* Set = nullptr;
			int32 Item = INDEX_NONE;
			int32 Piece = INDEX_NONE;
			int32 A = INDEX_NONE;
			int32 B = INDEX_NONE;
		};
		TArray<TArray<FPieceAt>> PiecesOf;
		int32 NumPieces = 0;
		for (const UPCGBasePointData* Set : Edges)
		{
			NumPieces += Set ? Set->GetNumPoints() : 0;
		}
		for (const UPCGBasePointData* Set : Edges)
		{
			const FPCGMetadataDomain* Domain = Set ? ElementsOf(*Set) : nullptr;
			const FPCGMetadataAttribute<int64>* Endpoints = Find<int64>(Domain, PCGExClusters::Labels::Attr_PCGExEdgeIdx);
			const FPCGMetadataAttribute<int32>* SubEdgeIndices = Find<int32>(Domain, SubEdgeIndex);
			const FPCGMetadataAttribute<int32>* Pieces = Find<int32>(Domain, Piece);
			if (!Endpoints || !SubEdgeIndices || !Pieces)
			{
				return Fail(OutError, TEXT("An edge set is not a network's: no PCGEx/EData, DC/SubEdgeIndex or DC/Piece."));
			}
			const TConstPCGValueRange<int64> Entries = Set->GetConstMetadataEntryValueRange();
			for (int32 Item = 0; Item < Entries.Num(); ++Item)
			{
				const int32 SubEdge = GetItem<int32>(SubEdgeIndices, Entries, Item, INDEX_NONE);
				uint32 KeyA = 0;
				uint32 KeyB = 0;
				PCGEx::H64(static_cast<uint64>(GetItem<int64>(Endpoints, Entries, Item)), KeyA, KeyB);
				const int32* A = VertexOfKey.Find(KeyA);
				const int32* B = VertexOfKey.Find(KeyB);
				if (SubEdge < 0 || SubEdge >= NumPieces || !A || !B)
				{
					return Fail(OutError, TEXT("An edge names a sub-edge out of range, or a vertex that is not there."));
				}
				if (PiecesOf.Num() <= SubEdge)
				{
					PiecesOf.SetNum(SubEdge + 1);
				}
				PiecesOf[SubEdge].Add({ Set, Item, GetItem<int32>(Pieces, Entries, Item), *A, *B });
			}
		}

		// Each sub-edge from its pieces in order: its first point, every bend walked to from the vertex before it, its
		// last point.
		Network.SubEdges.SetNum(PiecesOf.Num());
		TArray<TArray<bool>> LinkFilled;
		LinkFilled.SetNum(Network.Nodes.Num());
		for (int32 SubEdge = 0; SubEdge < PiecesOf.Num(); ++SubEdge)
		{
			TArray<FPieceAt>& Pieces = PiecesOf[SubEdge];
			if (Pieces.IsEmpty())
			{
				return Fail(OutError, FString::Printf(TEXT("Sub-edge %d has no pieces."), SubEdge));
			}
			Pieces.Sort([](const FPieceAt& A, const FPieceAt& B) { return A.Piece < B.Piece; });
			const FPieceAt& First = Pieces[0];
			const FPCGMetadataDomain* Domain = ElementsOf(*First.Set);
			const TConstPCGValueRange<int64> Entries = First.Set->GetConstMetadataEntryValueRange();
			const auto Read = [Domain, &Entries, &First]<typename T>(const FName Name, const T& Default)
			{
				return GetItem<T>(Find<T>(Domain, Name), Entries, First.Item, Default);
			};
			FDreamCitySubEdge& Out = Network.SubEdges[SubEdge];
			Out.Id = FromBits(Read(SubEdgeId, int64(0)), EDreamCityIdKind::Edge);
			Out.Parent = FromBits(Read(NetworkAttributes::ParentEdgeId, int64(0)), EDreamCityIdKind::Edge);
			Out.ParentIndex = Read(ParentIndex, int32(INDEX_NONE));
			Out.StartNode = Read(StartNode, int32(INDEX_NONE));
			Out.EndNode = Read(EndNode, int32(INDEX_NONE));
			Out.StartParam = Read(StartParam, 0.0);
			Out.EndParam = Read(EndParam, 0.0);
			Out.Layer = Read(Layer, int32(0));
			Out.Class = Read(Class, FName());
			Out.Width = Read(Width, 0.0);
			Out.Sidewalk = Read(Sidewalk, 0.0);
			Out.ForwardLanes = Read(ForwardLanes, int32(-1));
			Out.BackwardLanes = Read(BackwardLanes, int32(-1));
			Out.Median = Read(Median, -1.0);
			Out.bRoundabout = Read(Roundabout, false);
			if (!Network.Nodes.IsValidIndex(Out.StartNode) || !Network.Nodes.IsValidIndex(Out.EndNode))
			{
				return Fail(OutError, FString::Printf(TEXT("Sub-edge %d runs between nodes that are not there."), SubEdge));
			}
			if (!Network.ParentEdges.IsValidIndex(Out.ParentIndex) || Network.ParentEdges[Out.ParentIndex].Id != Out.Parent)
			{
				return Fail(OutError, FString::Printf(TEXT("Sub-edge %d's road is not there."), SubEdge));
			}

			const auto MovedEnd = [&](const int32 Node, const FVector& Point)
			{
				const FVector& Position = Network.Nodes[Node].Position;
				if (!OriginalPositions)
				{
					return FVector(Position.X, Position.Y, Point.Z);
				}
				const FVector Before = GetItem<FVector>(OriginalPositions, VertexEntries, NodeVertex[Node] - 1);
				// Keep an unchanged endpoint bit for bit, including a road's own height at a shared node.
				return Position == Before ? Point : Point + (Position - Before);
			};
			int32 At = NodeVertex[Out.StartNode] - 1;
			Out.Points.Add(MovedEnd(Out.StartNode, Read(StartPoint, FVector::ZeroVector)));
			for (int32 Index = 0; Index < Pieces.Num(); ++Index)
			{
				const FPieceAt& Each = Pieces[Index];
				if (Each.Piece != Index || (Each.A != At && Each.B != At))
				{
					return Fail(OutError, FString::Printf(TEXT("Sub-edge %d's pieces do not follow on from each other."), SubEdge));
				}
				At = Each.A == At ? Each.B : Each.A;
				if (Index + 1 < Pieces.Num())
				{
					Out.Points.Add(VertexTransforms[At].GetLocation());
				}
			}
			if (At != NodeVertex[Out.EndNode] - 1)
			{
				return Fail(OutError, FString::Printf(TEXT("Sub-edge %d does not end at its end node."), SubEdge));
			}
			Out.Points.Add(MovedEnd(Out.EndNode, Read(EndPoint, FVector::ZeroVector)));

			// Its two links, at their places among its nodes'.
			const int32 Ends[2] = { Out.StartNode, Out.EndNode };
			const int32 Slots[2] = { Read(StartLink, int32(INDEX_NONE)), Read(EndLink, int32(INDEX_NONE)) };
			const double Angles[2] = { Read(StartAngle, 0.0), Read(EndAngle, 0.0) };
			for (int32 End = 0; End < 2; ++End)
			{
				TArray<FDreamCityNodeLink>& Links = Network.Nodes[Ends[End]].Links;
				TArray<bool>& Filled = LinkFilled[Ends[End]];
				if (Slots[End] < 0 || Slots[End] > Network.SubEdges.Num() * 2)
				{
					return Fail(OutError, FString::Printf(TEXT("Sub-edge %d has no place among its nodes' links."), SubEdge));
				}
				if (Links.Num() <= Slots[End])
				{
					Links.SetNum(Slots[End] + 1);
					Filled.SetNum(Slots[End] + 1);
				}
				FDreamCityNodeLink Link;
				Link.SubEdge = SubEdge;
				Link.bLeaves = End == 0;
				Link.Angle = Angles[End];
				if (!Place(Links, Filled, Slots[End], MoveTemp(Link)))
				{
					return Fail(OutError, FString::Printf(TEXT("Sub-edge %d takes a link another already has."), SubEdge));
				}
			}
		}
		for (int32 Node = 0; Node < LinkFilled.Num(); ++Node)
		{
			if (LinkFilled[Node].Contains(false))
			{
				return Fail(OutError, FString::Printf(TEXT("Node %d has a link no sub-edge takes."), Node));
			}
		}
		if (ParentFilled.Contains(false))
		{
			return Fail(OutError, TEXT("A parent edge has no road."));
		}

		if (bGeometryChanged)
		{
			LinkNodes(Network);
		}
		OutNetwork = MoveTemp(Network);
		return true;
	}

	bool ClusterToNetwork(const FDreamCityNetworkData& Data, FDreamCityNetwork& OutNetwork, FString* OutError)
	{
		if (!Data.Vtx)
		{
			return DreamCityNetworkDataPrivate::Fail(OutError, TEXT("There are no vertices."));
		}
		TArray<const UPCGBasePointData*> Edges(Data.Edges);
		TArray<const UPCGBasePointData*> Roads(Data.Roads);
		return ClusterToNetwork(*Data.Vtx, Edges, Roads, OutNetwork, OutError);
	}
}
