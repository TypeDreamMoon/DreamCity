// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityWalkedLine.h"

#include "DreamCityGeometry.h"

namespace DreamCity
{
	FDreamCityWalkedLine::FDreamCityWalkedLine(const TConstArrayView<FVector> InPoints)
	{
		double Along = 0.0;
		for (int32 Index = 0; Index < InPoints.Num(); ++Index)
		{
			if (Index > 0)
			{
				const double Length = FVector::Dist2D(InPoints[Index - 1], InPoints[Index]);
				if (Length <= KINDA_SMALL_NUMBER)
				{
					continue;
				}
				Along += Length;
			}
			Points.Add(InPoints[Index]);
			Stations.Add(Along);
		}
	}

	FVector FDreamCityWalkedLine::At(const double Station, FVector2D& OutWay) const
	{
		const int32 Last = Points.Num() - 1;
		int32 Segment = 0;
		while (Segment + 1 < Last && Stations[Segment + 1] < Station)
		{
			++Segment;
		}
		const double Span = Stations[Segment + 1] - Stations[Segment];
		const double T = Span > 0.0 ? FMath::Clamp((Station - Stations[Segment]) / Span, 0.0, 1.0) : 0.0;
		OutWay = FVector2D(Points[Segment + 1] - Points[Segment]).GetSafeNormal();
		return FMath::Lerp(Points[Segment], Points[Segment + 1], T);
	}

	TArray<FVector> FDreamCityWalkedLine::Between(const double From, const double To) const
	{
		TArray<FVector> Out;
		for (int32 Index = 0; Index < Points.Num(); ++Index)
		{
			if (Stations[Index] > From + 1.0 && Stations[Index] < To - 1.0)
			{
				Out.Add(Points[Index]);
			}
		}
		return Out;
	}

	bool FDreamCityWalkedLine::LongestInside(const TConstArrayView<FVector2D> Ring, const double Step, double& OutFrom, double& OutTo) const
	{
		OutFrom = 0.0;
		OutTo = -1.0;
		if (Points.Num() < 2)
		{
			return false;
		}
		double RunFrom = -1.0;
		const int32 Steps = FMath::Max(1, FMath::CeilToInt32(Length() / Step));
		for (int32 Index = 0; Index <= Steps; ++Index)
		{
			const double Station = Length() * Index / Steps;
			FVector2D Way;
			const bool bIn = Ring.Num() < 3 || DreamCityGeometry::PointInRing(FVector2D(At(Station, Way)), Ring);
			if (bIn && RunFrom < 0.0)
			{
				RunFrom = Station;
			}
			if ((!bIn || Index == Steps) && RunFrom >= 0.0)
			{
				const double RunTo = bIn ? Station : Length() * (Index - 1) / Steps;
				if (RunTo - RunFrom > OutTo - OutFrom)
				{
					OutFrom = RunFrom;
					OutTo = RunTo;
				}
				RunFrom = -1.0;
			}
		}
		return OutTo > OutFrom;
	}

	double DistanceToLine(const TConstArrayView<FVector> Line, const FVector2D& Point)
	{
		double Nearest = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index + 1 < Line.Num(); ++Index)
		{
			double T = 0.0;
			Nearest = FMath::Min(Nearest, DreamCityGeometry::DistanceToSegment(Point, FVector2D(Line[Index]), FVector2D(Line[Index + 1]), T));
		}
		return Nearest;
	}
}
