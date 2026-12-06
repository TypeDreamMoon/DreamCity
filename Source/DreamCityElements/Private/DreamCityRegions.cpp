// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityRegions.h"

#include "DreamCityCity.h"
#include "DreamCityDiagnostic.h"
#include "DreamCityGeometry.h"
#include "DreamCityLayout.h"

namespace DreamCityRegionsPrivate
{
	int32 RoundOf(const FDreamCityRegionDefinition& Region)
	{
		return Region.Opens == INDEX_NONE ? TNumericLimits<int32>::Max() : Region.Opens;
	}
}

namespace DreamCity::Regions
{
	bool OpensBefore(const TConstArrayView<FDreamCityRegionDefinition> Regions, const int32 A, const int32 B)
	{
		const int32 RoundA = DreamCityRegionsPrivate::RoundOf(Regions[A]);
		const int32 RoundB = DreamCityRegionsPrivate::RoundOf(Regions[B]);
		return RoundA != RoundB ? RoundA < RoundB : A < B;
	}

	void Assign(FDreamCityLayout& Layout, const TConstArrayView<FDreamCityRegionDefinition> Regions, const TConstArrayView<int32> Of,
		TArray<FDreamCityDiagnostic>& OutDiagnostics)
	{
		Layout.Regions.Reset();
		Layout.RoadRegions.Reset();
		const TArray<FDreamCitySubEdge>& SubEdges = Layout.Network.SubEdges;

		// Each block's region, and of each sub-edge on a block's edge, or loose in it, the first to open of those either side.
		TMap<FDreamCityId, int32> RegionOfBlock;
		TArray<TArray<int32>> BlocksOf;
		BlocksOf.SetNum(Regions.Num());
		TArray<int32> RoadOf;
		RoadOf.Init(INDEX_NONE, SubEdges.Num());
		const auto Hold = [&RoadOf, Regions](const int32 SubEdge, const int32 Region)
		{
			if (RoadOf.IsValidIndex(SubEdge) && (RoadOf[SubEdge] == INDEX_NONE || OpensBefore(Regions, Region, RoadOf[SubEdge])))
			{
				RoadOf[SubEdge] = Region;
			}
		};
		for (int32 Index = 0; Index < Layout.Blocks.Num(); ++Index)
		{
			FDreamCityBlock& Block = Layout.Blocks[Index];
			const int32 Region = Of.IsValidIndex(Index) && Regions.IsValidIndex(Of[Index]) ? Of[Index] : INDEX_NONE;
			Block.Region = Region == INDEX_NONE ? NAME_None : Regions[Region].Id;
			if (Region == INDEX_NONE)
			{
				continue;
			}
			RegionOfBlock.Add(Block.Id, Region);
			BlocksOf[Region].Add(Index);
			for (const FDreamCityBlockSide& Side : Block.Sides)
			{
				Hold(Side.SubEdge, Region);
			}
			for (const int32 Spike : Block.Spikes)
			{
				Hold(Spike, Region);
			}
		}
		TMultiMap<FDreamCityId, int32> SubEdgesOf;
		for (int32 SubEdge = 0; SubEdge < SubEdges.Num(); ++SubEdge)
		{
			if (RoadOf[SubEdge] != INDEX_NONE)
			{
				Layout.RoadRegions.Add(SubEdges[SubEdge].Id, Regions[RoadOf[SubEdge]].Id);
				SubEdgesOf.Add(SubEdges[SubEdge].Parent, SubEdge);
			}
		}

		// Each lot its block's region, and those of the stretches of road its fronts face: of the parent road edge a front
		// faces, the sub-edge nearest the front's middle.
		for (FDreamCityLot& Lot : Layout.Lots)
		{
			Lot.Region = NAME_None;
			Lot.FacesRegions.Reset();
			const double* Landmark = Lot.Values.Find(DreamCity::LotValues::Landmark);
			if (Landmark && *Landmark > 0.0)
			{
				continue;
			}
			if (const int32* Region = RegionOfBlock.Find(Lot.Face))
			{
				Lot.Region = Regions[*Region].Id;
			}
			const int32 Corners = Lot.Polygon.Num();
			for (int32 Edge = 0; Edge < Lot.Edges.Num() && Edge < Corners; ++Edge)
			{
				const FDreamCityLotEdge& Side = Lot.Edges[Edge];
				if (Side.Category != EDreamCityEdgeCategory::Front || !Side.Neighbor.IsValid())
				{
					continue;
				}
				const FVector2D Middle = (Lot.Polygon[Edge] + Lot.Polygon[(Edge + 1) % Corners]) * 0.5;
				int32 Nearest = INDEX_NONE;
				double Least = TNumericLimits<double>::Max();
				for (TMultiMap<FDreamCityId, int32>::TConstKeyIterator It = SubEdgesOf.CreateConstKeyIterator(Side.Neighbor); It; ++It)
				{
					const double Distance = DreamCityGeometry::ClosestOnPolyline(Middle, SubEdges[It.Value()].Points, /*bClosed*/ false).Distance;
					if (Distance < Least)
					{
						Least = Distance;
						Nearest = It.Value();
					}
				}
				if (Nearest != INDEX_NONE)
				{
					Lot.FacesRegions.AddUnique(Regions[RoadOf[Nearest]].Id);
				}
			}
		}

		// The regions: their blocks, and their shapes put together.
		for (int32 Index = 0; Index < Regions.Num(); ++Index)
		{
			FDreamCityRegion& Region = Layout.Regions.AddDefaulted_GetRef();
			Region.Id = Regions[Index].Id;
			Region.Opens = Regions[Index].Opens;
			TArray<DreamCityGeometry::FPolygon> Shapes;
			for (const int32 Block : BlocksOf[Index])
			{
				Region.Blocks.Add(Layout.Blocks[Block].Id);
				for (const FDreamCityArea& Area : Layout.Blocks[Block].Shape)
				{
					Shapes.Add(DreamCityGeometry::ToPolygon(Area));
				}
			}
			Region.Blocks.Sort();
			for (const DreamCityGeometry::FPolygon& Part : DreamCityGeometry::Union(Shapes))
			{
				Region.Outline.Add(DreamCityGeometry::ToArea(Part));
			}
			if (Region.Blocks.IsEmpty())
			{
				FDreamCityDiagnostic& Diagnostic = OutDiagnostics.AddDefaulted_GetRef();
				Diagnostic.Severity = EDreamCityDiagnosticSeverity::Warning;
				Diagnostic.Code = TEXT("DCT6121");
				Diagnostic.Message = FString::Printf(TEXT("region %s takes no block: no block's middle is where it says"), *Region.Id.ToString());
				Diagnostic.Line = Regions[Index].Position.Line;
				Diagnostic.Column = Regions[Index].Position.Column;
			}
		}
	}
}
