// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityStationHalls.h"

#include "Algo/Reverse.h"
#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityGeometry.h"
#include "DreamCityTransit.h"

namespace DreamCityStationHallsPrivate
{
	using DreamCityGeometry::FPolygon;

	/** How far apart the points of a hall's ground are along its line, cm. */
	constexpr double Step = 200.0;

	/** What the names of a station's halls start with, their number after it. */
	FString HallPrefix(const FDreamCityRail& Line, const FDreamCityStation& Station)
	{
		return FString::Printf(TEXT("hall %s %s "), *Line.Name.ToString(), *Station.Name.ToString());
	}

	TArray<FVector2D> CounterClockwise(TArray<FVector2D> Ring)
	{
		double Area = 0.0;
		for (int32 Corner = 0; Corner < Ring.Num(); ++Corner)
		{
			Area += FVector2D::CrossProduct(Ring[Corner], Ring[(Corner + 1) % Ring.Num()]);
		}
		if (Area < 0.0)
		{
			Algo::Reverse(Ring);
		}
		return Ring;
	}
}

namespace DreamCity
{
	TArray<FDreamCityLandmark> StationHalls(const FDreamCityTransit& Transit, const TConstArrayView<FDreamCityRailClass> RailClasses,
		const TConstArrayView<FDreamCityRoad> Roads, const TConstArrayView<FDreamCityRoadClass> Classes)
	{
		using namespace DreamCityStationHallsPrivate;
		using namespace DreamCity::Transit;
		TArray<FDreamCityLandmark> Out;
		for (const FDreamCityStation& Station : Transit.Stations)
		{
			if (!Transit.Lines.IsValidIndex(Station.Line))
			{
				continue;
			}
			const FDreamCityRail& Line = Transit.Lines[Station.Line];
			const FDreamCityRailClass* Class = RailClasses.FindByPredicate([&Line](const FDreamCityRailClass& Each) { return Each.Name == Line.Class; });
			if (!Class || Class->Hall.IsNone() || Line.Layer <= 0 || Line.bThrough)
			{
				continue;
			}
			// The ground under its platforms.
			double Inner = 0.0;
			double Outer = 0.0;
			PlatformReach(Line, Inner, Outer);
			const double First = Station.Along - Line.Platform * 0.5;
			const int32 Rows = FMath::Max(1, FMath::CeilToInt32(Line.Platform / Step));
			TArray<FVector2D> Ground;
			for (int32 Row = 0; Row <= Rows; ++Row)
			{
				Ground.Add(FVector2D(OffsetAt(Line, First + Line.Platform * Row / Rows, Outer)));
			}
			for (int32 Row = Rows; Row >= 0; --Row)
			{
				Ground.Add(FVector2D(OffsetAt(Line, First + Line.Platform * Row / Rows, -Outer)));
			}
			const FBox2D Bounds(Ground);

			// Less the roads drawn on the ground there.
			TArray<FPolygon> Streets;
			for (const FDreamCityRoad& Road : Roads)
			{
				if (Road.Kind != EDreamCityRoadKind::Road || Road.Layer != 0 || Road.Points.Num() < 2)
				{
					continue;
				}
				const FDreamCityRoadClass* RoadClass = Classes.FindByPredicate([&Road](const FDreamCityRoadClass& Each) { return Each.Name == Road.Class; });
				const double Width = Road.Width > 0.0 ? Road.Width : RoadClass ? RoadClass->Width : 0.0;
				const double Sidewalk = Road.Sidewalk >= 0.0 ? Road.Sidewalk : RoadClass ? RoadClass->Sidewalk : 0.0;
				const double Reach = Width * 0.5 + FMath::Max(Sidewalk, 0.0) + HallStreetGap;
				TArray<FVector2D> Centre;
				FBox2D Near(ForceInit);
				for (const FVector& Point : Road.Points)
				{
					Centre.Add(FVector2D(Point));
					Near += FVector2D(Point);
				}
				if (Near.ExpandBy(Reach).Intersect(Bounds))
				{
					Streets.Append(DreamCityGeometry::Buffer(Centre, Road.bClosed, Reach));
				}
			}
			TArray<FPolygon> Pieces = DreamCityGeometry::Difference({ DreamCityGeometry::RingPolygon(Ground) }, Streets);

			// Each piece big enough to stand on, along the line.
			TArray<TPair<double, TArray<FVector2D>>> Kept;
			for (const FPolygon& Piece : Pieces)
			{
				if (DreamCityGeometry::PolygonsArea({ Piece }) < HallLeast)
				{
					continue;
				}
				TArray<FVector2D> Ring;
				for (const FVector2d& Vertex : Piece.GetOuter().GetVertices())
				{
					Ring.Add(FVector2D(Vertex));
				}
				Kept.Emplace(AlongNearest(Line, DreamCityGeometry::Centroid(Ring)), CounterClockwise(MoveTemp(Ring)));
			}
			Kept.Sort([](const TPair<double, TArray<FVector2D>>& A, const TPair<double, TArray<FVector2D>>& B) { return A.Key < B.Key; });
			for (int32 Index = 0; Index < Kept.Num(); ++Index)
			{
				FDreamCityLandmark& Hall = Out.AddDefaulted_GetRef();
				Hall.Name = FName(*FString::Printf(TEXT("%s%d"), *HallPrefix(Line, Station), Index));
				Hall.DisplayName = FString::Printf(TEXT("the hall of station %s"), *Station.Name.ToString());
				Hall.Footprint = MoveTemp(Kept[Index].Value);
				Hall.bUnderLine = true;
				Hall.Grammars = { { Class->Hall, 1.0 } };
			}
		}
		return Out;
	}

	bool IsHallOf(const FName Landmark, const FDreamCityRail& Line, const FDreamCityStation& Station)
	{
		const FString Name = Landmark.ToString();
		const FString Prefix = DreamCityStationHallsPrivate::HallPrefix(Line, Station);
		return Name.StartsWith(Prefix, ESearchCase::CaseSensitive) && Name.Len() > Prefix.Len() && Name.RightChop(Prefix.Len()).IsNumeric();
	}

	void StationHallLots(FDreamCityTransit& Transit, const FDreamCityId& City, const TConstArrayView<FDreamCityLandmark> Landmarks,
		const TConstArrayView<FDreamCityLot> Lots)
	{
		TSet<FDreamCityId> Standing;
		Standing.Reserve(Lots.Num());
		for (const FDreamCityLot& Lot : Lots)
		{
			Standing.Add(Lot.Id);
		}
		for (FDreamCityStation& Station : Transit.Stations)
		{
			Station.HallLots.Reset();
			if (!Transit.Lines.IsValidIndex(Station.Line))
			{
				continue;
			}
			for (const FDreamCityLandmark& Landmark : Landmarks)
			{
				if (Landmark.bUnderLine && IsHallOf(Landmark.Name, Transit.Lines[Station.Line], Station))
				{
					const FDreamCityId Id = LandmarkId(City, Landmark.Name);
					if (Standing.Contains(Id))
					{
						Station.HallLots.Add(Id);
					}
				}
			}
		}
	}

	void StationGates(FDreamCityTransit& Transit, const TConstArrayView<FDreamCityPoint> Points)
	{
		TMap<FDreamCityId, int32> StationOfLot;
		for (int32 Index = 0; Index < Transit.Stations.Num(); ++Index)
		{
			Transit.Stations[Index].Gates.Reset();
			for (const FDreamCityId& Lot : Transit.Stations[Index].HallLots)
			{
				StationOfLot.Add(Lot, Index);
			}
		}
		for (const FDreamCityPoint& Point : Points)
		{
			const int32* Station = Point.HasTag(PointTags::Gate) ? StationOfLot.Find(Point.Lot) : nullptr;
			if (!Station)
			{
				continue;
			}
			FDreamCityStationGate& Gate = Transit.Stations[*Station].Gates.AddDefaulted_GetRef();
			Gate.Location = Point.Location;
			Gate.Facing = FVector(FVector2D(Point.Forward).GetSafeNormal(), 0.0);
			Gate.Width = float(Point.Size.X > 0.0 ? Point.Size.X : GateWidth);
			Gate.Point = Point.Id;
			Gate.Lot = Point.Lot;
		}
	}
}
