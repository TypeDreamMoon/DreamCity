// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/** The nearest point of one of the polylines an index holds. */
struct FDreamCityPolylinePoint
{
	/** The polyline, and its segment: from its point Segment to the next. INDEX_NONE when nothing was near enough. */
	int32 Polyline = INDEX_NONE;
	int32 Segment = INDEX_NONE;

	/** How far along the polyline the point is, cm. */
	double Distance = 0;

	FVector Location = FVector::ZeroVector;

	/** How far it is from the point asked about, cm. */
	double Gap = TNumericLimits<double>::Max();

	bool IsValid() const
	{
		return Polyline != INDEX_NONE;
	}
};

/**
 * Polylines in square cells on the ground, to find what lies near a point: each segment is in every cell its bounds touch.
 * What it answers is in polyline order, ties broken by segment, so it comes out the same however the cells are kept. It
 * keeps views of the points and distances it is given: they must outlive it, unmoved.
 */
class DREAMCITYAGENTS_API FDreamCityPolylineIndex
{
public:
	explicit FDreamCityPolylineIndex(double InCellSize = 2000.0);

	FDreamCityPolylineIndex(const FDreamCityPolylineIndex&) = delete;
	FDreamCityPolylineIndex& operator=(const FDreamCityPolylineIndex&) = delete;

	/** Indexes the polyline Polyline: its points, and how far along it each is. */
	void Add(int32 Polyline, TConstArrayView<FVector> Points, TConstArrayView<double> Distances);

	/**
	 * The nearest point to Point of a polyline Accept takes, no further than MaxGap; measured in three dimensions, so that a
	 * road raised over another is told from it. Ties go to the smaller polyline, then the earlier segment.
	 */
	FDreamCityPolylinePoint FindNearest(const FVector& Point, double MaxGap, TFunctionRef<bool(int32)> Accept) const;
	FDreamCityPolylinePoint FindNearest(const FVector& Point, double MaxGap) const;

	/** The polylines with a segment within Radius of Center on the ground, ascending. */
	TArray<int32> Near(const FVector& Center, double Radius) const;

private:
	struct FSegment
	{
		int32 Polyline = INDEX_NONE;
		int32 Segment = INDEX_NONE;
	};

	struct FLine
	{
		TConstArrayView<FVector> Points;
		TConstArrayView<double> Distances;
	};

	FIntPoint CellOf(const FVector2D& Point) const;

	/** The nearest point of one segment to Point. */
	FDreamCityPolylinePoint Measure(const FSegment& Segment, const FVector& Point) const;

	double CellSize;
	TMap<FIntPoint, TArray<FSegment>> Cells;
	TMap<int32, FLine> Lines;

	/** The cells the segments fill, for a search to know when to stop going outwards. */
	FIntPoint MinCell = FIntPoint(MAX_int32, MAX_int32);
	FIntPoint MaxCell = FIntPoint(MIN_int32, MIN_int32);
};
