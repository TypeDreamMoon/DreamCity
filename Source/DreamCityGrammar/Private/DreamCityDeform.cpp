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

	using FPolygon = TArray<FDreamCityMeshCorner, TInlineAllocator<8>>;

	/** The corner T of the way from A to B: its normal and tangent, which are unit, mixed and made unit again. */
	FDreamCityMeshCorner Mix(const FDreamCityMeshCorner& A, const FDreamCityMeshCorner& B, const double T, const int32 Carried)
	{
		FDreamCityMeshCorner Out = A;
		Out.Position = FMath::Lerp(A.Position, B.Position, T);
		if (!A.Normal.IsZero() && !B.Normal.IsZero())
		{
			Out.Normal = FMath::Lerp(A.Normal, B.Normal, T).GetSafeNormal();
		}
		if (!A.Tangent.IsZero() && !B.Tangent.IsZero())
		{
			Out.Tangent = FMath::Lerp(A.Tangent, B.Tangent, T).GetSafeNormal();
		}
		for (int32 Index = 0; Index < Carried; ++Index)
		{
			Out.Carried[Index] = FMath::Lerp(A.Carried[Index], B.Carried[Index], static_cast<float>(T));
		}
		return Out;
	}

	/** What of a convex polygon lies on one side of U = At along X (Keep 1: at or past it, -1: at or before it), what
	 *  the corners carry mixed along each edge the plane cuts (Sutherland and Hodgman). */
	FPolygon KeepSide(const FPolygon& In, const double At, const double Keep, const int32 Carried)
	{
		FPolygon Out;
		for (int32 Index = 0; Index < In.Num(); ++Index)
		{
			const FDreamCityMeshCorner& A = In[Index];
			const FDreamCityMeshCorner& B = In[(Index + 1) % In.Num()];
			const double SideA = (A.Position.X - At) * Keep;
			const double SideB = (B.Position.X - At) * Keep;
			if (SideA >= 0.0)
			{
				Out.Add(A);
			}
			if ((SideA >= 0.0) != (SideB >= 0.0))
			{
				Out.Add(Mix(A, B, SideA / (SideA - SideB), Carried));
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

FVector FDreamCityDeformCurve::MapIn(const int32 Stretch, const FVector& Straight, FVector* OutAlong, FVector* OutAcross) const
{
	const double Span = Stations[Stretch + 1] - Stations[Stretch];
	const double T = Span > 0.0 ? (Straight.X - Stations[Stretch]) / Span : 0.0;
	const FVector Run = Points[Stretch + 1] - Points[Stretch];
	// Past the curve's ends the end stretch carries on, its right as it is at the end.
	const bool bWithin = T >= 0.0 && T <= 1.0;
	const FVector Side = T < 0.0 ? Sides[Stretch] : T > 1.0 ? Sides[Stretch + 1] : FMath::Lerp(Sides[Stretch], Sides[Stretch + 1], T);
	if (OutAlong)
	{
		// The map's slope along the curve: the curve's own, and the right leaning more or less as it goes.
		*OutAlong = Span > 0.0 ? (Run + (bWithin ? (Sides[Stretch + 1] - Sides[Stretch]) * Straight.Y : FVector::ZeroVector)) / Span : Run.GetSafeNormal();
	}
	if (OutAcross)
	{
		*OutAcross = Side;
	}
	return Points[Stretch] + Run * T + Side * Straight.Y + FVector(0.0, 0.0, Straight.Z);
}

FVector FDreamCityDeformCurve::Map(const FVector& Straight) const
{
	return IsEmpty() ? Straight : MapIn(StretchAt(Straight.X), Straight);
}

void FDreamCityDeformCurve::Frame(const FVector& Straight, FVector& OutAlong, FVector& OutAcross, FVector& OutUp) const
{
	OutUp = FVector::UpVector;
	if (IsEmpty())
	{
		OutAlong = FVector::XAxisVector;
		OutAcross = FVector::YAxisVector;
		return;
	}
	MapIn(StretchAt(Straight.X), Straight, &OutAlong, &OutAcross);
}

FDreamCityMeshCorner FDreamCityDeformCurve::BendCorner(const int32 Stretch, const FDreamCityMeshCorner& Corner) const
{
	FVector Along;
	FVector Across;
	const FVector Up = FVector::UpVector;
	FDreamCityMeshCorner Out = Corner;
	Out.Position = MapIn(Stretch, Corner.Position, &Along, &Across);
	const double Determinant = FVector::DotProduct(Along, FVector::CrossProduct(Across, Up));
	if (!FMath::IsFinite(Determinant) || FMath::Abs(Determinant) <= UE_DOUBLE_SMALL_NUMBER)
	{
		return Out;
	}
	if (!Corner.Normal.IsZero())
	{
		// A normal goes by the inverse transpose: each component picks the vector square to the other two axes.
		const FVector Turned = FVector::CrossProduct(Across, Up) * Corner.Normal.X + FVector::CrossProduct(Up, Along) * Corner.Normal.Y + FVector::CrossProduct(Along, Across) * Corner.Normal.Z;
		Out.Normal = (Determinant < 0.0 ? -Turned : Turned).GetSafeNormal();
	}
	if (!Corner.Tangent.IsZero())
	{
		Out.Tangent = (Along * Corner.Tangent.X + Across * Corner.Tangent.Y + Up * Corner.Tangent.Z).GetSafeNormal();
	}
	if (Determinant < 0.0)
	{
		Out.BinormalSign = -Corner.BinormalSign;
	}
	return Out;
}

void FDreamCityDeformCurve::BendTriangles(const TConstArrayView<FDreamCityMeshCorner> Corners, const int32 Carried, TArray<FDreamCityMeshCorner>& OutCorners) const
{
	using namespace DreamCityDeformPrivate;
	// A part is whole in one stretch: its corners go through that stretch whichever side of a joint they lie on.
	const auto Emit = [this, &OutCorners](const FPolygon& Part, const int32 Stretch)
	{
		for (int32 Index = 1; Index + 1 < Part.Num(); ++Index)
		{
			const FDreamCityMeshCorner Fan[3] = { BendCorner(Stretch, Part[0]), BendCorner(Stretch, Part[Index]), BendCorner(Stretch, Part[Index + 1]) };
			if (FVector::CrossProduct(Fan[1].Position - Fan[0].Position, Fan[2].Position - Fan[0].Position).SizeSquared() <= UE_SMALL_NUMBER)
			{
				continue;
			}
			OutCorners.Append(Fan, 3);
		}
	};

	for (int32 Index = 0; Index + 2 < Corners.Num(); Index += 3)
	{
		if (IsEmpty())
		{
			OutCorners.Append(Corners.GetData() + Index, 3);
			continue;
		}
		FPolygon Rest;
		double Low = TNumericLimits<double>::Max();
		double High = TNumericLimits<double>::Lowest();
		for (int32 Corner = 0; Corner < 3; ++Corner)
		{
			Rest.Add(Corners[Index + Corner]);
			Low = FMath::Min(Low, Corners[Index + Corner].Position.X);
			High = FMath::Max(High, Corners[Index + Corner].Position.X);
		}

		// Cut at every joint the triangle reaches across, from the first, part by part: the part before a joint is on the
		// stretch that ends there, the rest on the stretch that starts.
		const int32 First = Algo::UpperBound(Stations, Low + Tiny);
		int32 Stretch = FMath::Clamp(First - 1, 0, Stations.Num() - 2);
		for (int32 Joint = First; Joint < Stations.Num() && Stations[Joint] < High - Tiny; ++Joint)
		{
			Emit(KeepSide(Rest, Stations[Joint], -1.0, Carried), Stretch);
			Rest = KeepSide(Rest, Stations[Joint], 1.0, Carried);
			Stretch = FMath::Min(Joint, Stations.Num() - 2);
		}
		Emit(Rest, Stretch);
	}
}
