// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityDeform.h"

#include "Algo/BinarySearch.h"

namespace DreamCityDeformPrivate
{
	constexpr double Tiny = 1e-6;

	/** How far a mitre may reach, in offsets: a hairpin is cut short here instead of throwing the offset out of sight. */
	constexpr double MiterLimit = 2.0;

	/** How far a stretch may rise or fall, cm, and be level; and how far its length may differ from its stations' span,
	 *  relative, and be run at a centimetre to the centimetre. */
	constexpr double LevelTolerance = 1e-4;
	constexpr double SpeedTolerance = 1e-4;

	/** The unit vector to the right of a run, level; zero where the run has no direction in plan. */
	FVector RightOfRun(const FVector& Run)
	{
		const FVector2D Level(Run);
		return Level.SizeSquared() > Tiny * Tiny ? FVector(-Level.Y, Level.X, 0.0) / Level.Size() : FVector::ZeroVector;
	}

	/** The one vector whose offset from the corner of two stretches stands a unit from both, A and B their rights; a
	 *  reversal, which has none, keeps A. */
	FVector Mitre(const FVector& A, const FVector& B)
	{
		const FVector Sum = A + B;
		const double Cosine = FVector::DotProduct(A, B);
		if (Sum.SizeSquared() <= Tiny)
		{
			return A;
		}
		return FMath::Sqrt(2.0 / (1.0 + Cosine)) <= MiterLimit ? Sum / (1.0 + Cosine) : Sum.GetUnsafeNormal() * MiterLimit;
	}

	/** One corner of a polygon being cut: where it is and its texture coordinate. */
	struct FCorner
	{
		FVector Position;
		FVector2D UV;
	};

	/** What of a convex polygon lies on one side of U = At along X (Keep 1: at or past it, -1: at or before it), the
	 *  texture coordinate carried along each edge the plane cuts (Sutherland and Hodgman). */
	TArray<FCorner, TInlineAllocator<8>> KeepSide(const TArray<FCorner, TInlineAllocator<8>>& In, const double At, const double Keep)
	{
		TArray<FCorner, TInlineAllocator<8>> Out;
		for (int32 Index = 0; Index < In.Num(); ++Index)
		{
			const FCorner& A = In[Index];
			const FCorner& B = In[(Index + 1) % In.Num()];
			const double SideA = (A.Position.X - At) * Keep;
			const double SideB = (B.Position.X - At) * Keep;
			if (SideA >= 0.0)
			{
				Out.Add(A);
			}
			if ((SideA >= 0.0) != (SideB >= 0.0))
			{
				const double T = SideA / (SideA - SideB);
				Out.Add({ FMath::Lerp(A.Position, B.Position, T), FMath::Lerp(A.UV, B.UV, T) });
			}
		}
		return Out;
	}
}

FDreamCityDeformCurve FDreamCityDeformCurve::Through(const TConstArrayView<FVector> InPoints, const TConstArrayView<double> InStations)
{
	using namespace DreamCityDeformPrivate;
	FDreamCityDeformCurve Curve;
	const int32 Count = FMath::Min(InPoints.Num(), InStations.Num());
	if (Count < 2)
	{
		return Curve;
	}
	Curve.Points.Append(InPoints.GetData(), Count);
	Curve.Stations.Append(InStations.GetData(), Count);

	// The right of each stretch; one that has no direction in plan takes the one before it, else the one after.
	TArray<FVector> Rights;
	Rights.SetNum(Count - 1);
	for (int32 Stretch = 0; Stretch < Count - 1; ++Stretch)
	{
		Rights[Stretch] = RightOfRun(Curve.Points[Stretch + 1] - Curve.Points[Stretch]);
	}
	for (int32 Stretch = 1; Stretch < Count - 1; ++Stretch)
	{
		if (Rights[Stretch].IsZero())
		{
			Rights[Stretch] = Rights[Stretch - 1];
		}
	}
	for (int32 Stretch = Count - 3; Stretch >= 0; --Stretch)
	{
		if (Rights[Stretch].IsZero())
		{
			Rights[Stretch] = Rights[Stretch + 1];
		}
	}
	if (Rights[0].IsZero())
	{
		Rights.Init(FVector::YAxisVector, Count - 1);
	}

	Curve.Sides.SetNum(Count);
	Curve.Sides[0] = Rights[0];
	Curve.Sides[Count - 1] = Rights[Count - 2];
	for (int32 Joint = 1; Joint < Count - 1; ++Joint)
	{
		Curve.Sides[Joint] = Mitre(Rights[Joint - 1], Rights[Joint]);
	}
	return Curve;
}

int32 FDreamCityDeformCurve::StretchAt(const double U) const
{
	return FMath::Clamp(Algo::UpperBound(Stations, U) - 1, 0, FMath::Max(Stations.Num() - 2, 0));
}

FDreamCityDeformCurve FDreamCityDeformCurve::Slice(const double From, const double To) const
{
	using namespace DreamCityDeformPrivate;
	if (IsEmpty())
	{
		return *this;
	}
	const double Low = FMath::Min(From, To);
	const double High = FMath::Max(From, To);
	const int32 First = StretchAt(Low);
	const int32 Last = FMath::Max(First, StretchAt(High - Tiny));
	FDreamCityDeformCurve Part;
	for (int32 Joint = First; Joint <= Last + 1; ++Joint)
	{
		Part.Stations.Add(Stations[Joint]);
		Part.Points.Add(Points[Joint]);
		Part.Sides.Add(Sides[Joint]);
	}
	return Part;
}

bool FDreamCityDeformCurve::IsRigid() const
{
	using namespace DreamCityDeformPrivate;
	if (IsEmpty())
	{
		return true;
	}
	const FVector Direction = (Points[1] - Points[0]).GetSafeNormal();
	for (int32 Joint = 0; Joint < Points.Num(); ++Joint)
	{
		if (!Sides[Joint].Equals(Sides[0], 1e-6))
		{
			return false;
		}
		if (Joint + 1 == Points.Num())
		{
			break;
		}
		const FVector Run = Points[Joint + 1] - Points[Joint];
		const double Length = Run.Size();
		if (FMath::Abs(Run.Z) > LevelTolerance || FMath::Abs(Length - (Stations[Joint + 1] - Stations[Joint])) > SpeedTolerance * FMath::Max(Length, 1.0)
			|| FVector::DotProduct(Run, Direction) < Length * (1.0 - 1e-9))
		{
			return false;
		}
	}
	return true;
}

FVector FDreamCityDeformCurve::Map(const FVector& Straight) const
{
	if (IsEmpty())
	{
		return Straight;
	}
	const int32 Stretch = StretchAt(Straight.X);
	const double Span = Stations[Stretch + 1] - Stations[Stretch];
	const double T = Span > 0.0 ? (Straight.X - Stations[Stretch]) / Span : 0.0;
	// Past the curve's ends the end stretch carries on, its right as it is at the end.
	const FVector Point = Points[Stretch] + (Points[Stretch + 1] - Points[Stretch]) * T;
	const FVector Side = T < 0.0 ? Sides[Stretch] : T > 1.0 ? Sides[Stretch + 1] : FMath::Lerp(Sides[Stretch], Sides[Stretch + 1], T);
	return Point + Side * Straight.Y + FVector(0.0, 0.0, Straight.Z);
}

void FDreamCityDeformCurve::BendTriangles(const TConstArrayView<FVector> Corners, const TConstArrayView<FVector2D> UVs, TArray<FVector>& OutCorners, TArray<FVector2D>& OutUVs) const
{
	using namespace DreamCityDeformPrivate;
	const auto Emit = [this, &OutCorners, &OutUVs](const TArray<FCorner, TInlineAllocator<8>>& Part)
	{
		for (int32 Index = 1; Index + 1 < Part.Num(); ++Index)
		{
			const FCorner* Fan[3] = { &Part[0], &Part[Index], &Part[Index + 1] };
			const FVector A = Map(Fan[0]->Position);
			const FVector B = Map(Fan[1]->Position);
			const FVector C = Map(Fan[2]->Position);
			if (FVector::CrossProduct(B - A, C - A).SizeSquared() <= UE_SMALL_NUMBER)
			{
				continue;
			}
			OutCorners.Append({ A, B, C });
			OutUVs.Append({ Fan[0]->UV, Fan[1]->UV, Fan[2]->UV });
		}
	};

	for (int32 Index = 0; Index + 2 < Corners.Num(); Index += 3)
	{
		TArray<FCorner, TInlineAllocator<8>> Rest;
		double Low = TNumericLimits<double>::Max();
		double High = TNumericLimits<double>::Lowest();
		for (int32 Corner = 0; Corner < 3; ++Corner)
		{
			Rest.Add({ Corners[Index + Corner], UVs.IsValidIndex(Index + Corner) ? UVs[Index + Corner] : FVector2D::ZeroVector });
			Low = FMath::Min(Low, Corners[Index + Corner].X);
			High = FMath::Max(High, Corners[Index + Corner].X);
		}

		// Cut at every joint the triangle reaches across, from the first, part by part.
		if (!IsEmpty())
		{
			for (int32 Joint = Algo::UpperBound(Stations, Low + Tiny); Joint < Stations.Num() && Stations[Joint] < High - Tiny; ++Joint)
			{
				Emit(KeepSide(Rest, Stations[Joint], -1.0));
				Rest = KeepSide(Rest, Stations[Joint], 1.0);
			}
		}
		Emit(Rest);
	}
}
