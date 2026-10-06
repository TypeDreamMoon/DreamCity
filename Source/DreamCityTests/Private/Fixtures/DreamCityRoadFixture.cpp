// Copyright DreamMoon. All Rights Reserved.

#include "Fixtures/DreamCityRoadFixture.h"

#include "DreamCityRoadNetwork.h"
#include "Hash/xxhash.h"

namespace DreamCityTests
{
	namespace
	{
		constexpr double RoadCentimetresPerMetre = 100.0;
	}

	FGuid NameGuid(const FStringView Name)
	{
		const FTCHARToUTF8 Utf8(Name.GetData(), Name.Len());
		const FXxHash128 Hash = FXxHash128::HashBuffer(Utf8.Get(), Utf8.Length());
		return FGuid(static_cast<uint32>(Hash.HashHigh >> 32), static_cast<uint32>(Hash.HashHigh), static_cast<uint32>(Hash.HashLow >> 32), static_cast<uint32>(Hash.HashLow));
	}

	FDreamCityRoad MakeRoad(const FStringView Name, const TConstArrayView<FVector2D> PointsInMetres, const double WidthMetres, const double SidewalkMetres, const bool bClosed,
		const int32 Layer, const FName Class)
	{
		FDreamCityRoad Road;
		Road.Source = NameGuid(Name);
		for (const FVector2D& Point : PointsInMetres)
		{
			Road.Points.Emplace(Point.X * RoadCentimetresPerMetre, Point.Y * RoadCentimetresPerMetre, 0.0);
		}
		Road.bClosed = bClosed;
		Road.Width = WidthMetres * RoadCentimetresPerMetre;
		Road.Sidewalk = SidewalkMetres * RoadCentimetresPerMetre;
		Road.Layer = Layer;
		Road.Class = Class;
		return Road;
	}

	FDreamCityRoad MakeRoad3D(const FStringView Name, const TConstArrayView<FVector> PointsInMetres, const double WidthMetres, const double SidewalkMetres, const int32 Layer)
	{
		FDreamCityRoad Road;
		Road.Source = NameGuid(Name);
		for (const FVector& Point : PointsInMetres)
		{
			Road.Points.Add(Point * RoadCentimetresPerMetre);
		}
		Road.Width = WidthMetres * RoadCentimetresPerMetre;
		Road.Sidewalk = SidewalkMetres * RoadCentimetresPerMetre;
		Road.Layer = Layer;
		return Road;
	}

	FDreamCityRoad MakeBoundary(const FStringView Name, const TConstArrayView<FVector2D> PointsInMetres)
	{
		FDreamCityRoad Road = MakeRoad(Name, PointsInMetres, 0.0, 0.0, /*bClosed=*/true);
		Road.Kind = EDreamCityRoadKind::Boundary;
		return Road;
	}

	FDreamCityId ParentOf(const FStringView RoadName)
	{
		return DreamCity::ParentEdgeId(DreamCity::SourceId(NameGuid(RoadName)));
	}

	TArray<FDreamCityRoad> TownRoads()
	{
		TArray<FDreamCityRoad> Roads;
		for (int32 Row = 0; Row < 3; ++Row)
		{
			const double Y = Row * 100.0;
			Roads.Add(MakeRoad(FString::Printf(TEXT("H%d"), Row), { FVector2D(-20.0, Y), FVector2D(320.0, Y) }, 12.0, 2.0, false, 0, TEXT("Collector")));
		}
		for (int32 Column = 0; Column < 4; ++Column)
		{
			const double X = Column * 100.0;
			if (Column == 1)
			{
				Roads.Add(MakeRoad(TEXT("V1"), { FVector2D(X, -20.0), FVector2D(X, 100.0), FVector2D(X, 220.0) }, 10.0, 2.0, false, 0, TEXT("Local")));
			}
			else
			{
				Roads.Add(MakeRoad(FString::Printf(TEXT("V%d"), Column), { FVector2D(X, -20.0), FVector2D(X, 220.0) }, 10.0, 2.0, false, 0, TEXT("Local")));
			}
		}
		return Roads;
	}

	FDreamCityId TownBlock(const int32 Column, const int32 Row)
	{
		const TArray<FDreamCityId> Parents = {
			ParentOf(FString::Printf(TEXT("H%d"), Row)),
			ParentOf(FString::Printf(TEXT("H%d"), Row + 1)),
			ParentOf(FString::Printf(TEXT("V%d"), Column)),
			ParentOf(FString::Printf(TEXT("V%d"), Column + 1)),
		};
		return FDreamCityIdBuilder(EDreamCityIdKind::Face).IdSet(Parents).Build();
	}
}
