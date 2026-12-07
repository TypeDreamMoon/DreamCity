// Copyright DreamMoon. All Rights Reserved.

#include "DreamCitySight.h"

#include "DreamCityData.h"
#include "DreamCityFar.h"

namespace DreamCitySightPrivate
{
	FIntPoint SquareOf(const FVector2D& Point)
	{
		return FIntPoint(FMath::FloorToInt32(Point.X / FDreamCitySightField::Cell), FMath::FloorToInt32(Point.Y / FDreamCitySightField::Cell));
	}
}

FDreamCitySightField::FDreamCitySightField(const UDreamCityData& City, const TConstArrayView<FDreamCityId> IgnoreLots)
{
	using namespace DreamCitySightPrivate;
	const TSet<FDreamCityId> Ignored(IgnoreLots);
	Boxes.Reserve(City.FarMasses.Num());
	for (const FDreamCityFarMass& Mass : City.FarMasses)
	{
		if (Ignored.Contains(Mass.Lot) || Mass.Height <= 0.0f)
		{
			continue;
		}
		FSightBox& Box = Boxes.AddDefaulted_GetRef();
		const double Yaw = FMath::DegreesToRadians(static_cast<double>(Mass.Yaw));
		Box.Middle = FVector2D(Mass.Base.X, Mass.Base.Y);
		Box.AxisX = FVector2D(FMath::Cos(Yaw), FMath::Sin(Yaw));
		Box.Half = FVector2D(Mass.Half);
		Box.Bottom = Mass.Base.Z;
		Box.Top = Mass.Base.Z + Mass.Height + (Mass.Roof != EDreamCityFarRoof::Flat ? Mass.RoofHeight * 0.5 : 0.0);
		Box.Lot = Mass.Lot;
		const FVector2D AxisY(-Box.AxisX.Y, Box.AxisX.X);
		const FVector2D Reach(FMath::Abs(Box.AxisX.X) * Box.Half.X + FMath::Abs(AxisY.X) * Box.Half.Y, FMath::Abs(Box.AxisX.Y) * Box.Half.X + FMath::Abs(AxisY.Y) * Box.Half.Y);
		const FIntPoint Low = SquareOf(Box.Middle - Reach);
		const FIntPoint High = SquareOf(Box.Middle + Reach);
		for (int32 X = Low.X; X <= High.X; ++X)
		{
			for (int32 Y = Low.Y; Y <= High.Y; ++Y)
			{
				In.FindOrAdd(FIntPoint(X, Y)).Add(Boxes.Num() - 1);
			}
		}
	}
	const FDreamCityFarGround& Ground = City.FarGround;
	if (!Ground.IsEmpty())
	{
		GroundOrigin = Ground.Origin;
		GroundStep = Ground.Step;
		GroundWidth = Ground.Width;
		GroundHeight = Ground.Height;
		GroundHeights = Ground.Heights;
	}
}

const FDreamCityId& FDreamCitySightField::LotOf(const int32 Mass) const
{
	return Boxes[Mass].Lot;
}

double FDreamCitySightField::TopOf(const int32 Mass) const
{
	return Boxes[Mass].Top;
}

double FDreamCitySightField::GroundAt(const FVector2D& Point) const
{
	if (GroundStep <= 0.0)
	{
		return 0.0;
	}
	const FVector2D At = (Point - GroundOrigin) / GroundStep;
	const double X = FMath::Clamp(At.X, 0.0, static_cast<double>(GroundWidth));
	const double Y = FMath::Clamp(At.Y, 0.0, static_cast<double>(GroundHeight));
	const int32 X0 = FMath::Min(FMath::FloorToInt32(X), GroundWidth - 1);
	const int32 Y0 = FMath::Min(FMath::FloorToInt32(Y), GroundHeight - 1);
	const double TX = X - X0;
	const double TY = Y - Y0;
	const int32 Columns = GroundWidth + 1;
	const auto Corner = [this, Columns](const int32 CX, const int32 CY) { return static_cast<double>(GroundHeights[CY * Columns + CX]); };
	return FMath::Lerp(FMath::Lerp(Corner(X0, Y0), Corner(X0 + 1, Y0), TX), FMath::Lerp(Corner(X0, Y0 + 1), Corner(X0 + 1, Y0 + 1), TX), TY);
}

bool FDreamCitySightField::Crosses(const FSightBox& Box, const FVector& A, const FVector& B)
{
	// The segment in the box's own frame, clipped by its six faces.
	const FVector2D AxisY(-Box.AxisX.Y, Box.AxisX.X);
	const FVector2D RelA = FVector2D(A) - Box.Middle;
	const FVector2D RelB = FVector2D(B) - Box.Middle;
	const double Start[3] = { FVector2D::DotProduct(RelA, Box.AxisX), FVector2D::DotProduct(RelA, AxisY), A.Z };
	const double End[3] = { FVector2D::DotProduct(RelB, Box.AxisX), FVector2D::DotProduct(RelB, AxisY), B.Z };
	const double Low[3] = { -Box.Half.X, -Box.Half.Y, Box.Bottom };
	const double High[3] = { Box.Half.X, Box.Half.Y, Box.Top };
	double Enter = 0.0;
	double Leave = 1.0;
	for (int32 Axis = 0; Axis < 3; ++Axis)
	{
		const double Delta = End[Axis] - Start[Axis];
		if (FMath::Abs(Delta) < UE_DOUBLE_SMALL_NUMBER)
		{
			if (Start[Axis] < Low[Axis] || Start[Axis] > High[Axis])
			{
				return false;
			}
			continue;
		}
		double T0 = (Low[Axis] - Start[Axis]) / Delta;
		double T1 = (High[Axis] - Start[Axis]) / Delta;
		if (T0 > T1)
		{
			Swap(T0, T1);
		}
		Enter = FMath::Max(Enter, T0);
		Leave = FMath::Min(Leave, T1);
		if (Enter > Leave)
		{
			return false;
		}
	}
	return true;
}

bool FDreamCitySightField::IsClear(const FVector& From, const FVector& To, const FDreamCityId& IgnoreLot, int32* OutBlocker) const
{
	using namespace DreamCitySightPrivate;
	if (OutBlocker)
	{
		*OutBlocker = INDEX_NONE;
	}
	// The squares the line passes over, walked from From to To; each box looked at once.
	const FVector2D A(From);
	const FVector2D B(To);
	const FVector2D Delta = B - A;
	const double Length = Delta.Size();
	const int32 Steps = FMath::Max(1, FMath::CeilToInt32(Length / (Cell * 0.25)));
	TSet<FIntPoint> Seen;
	TSet<int32> Tried;
	for (int32 Step = 0; Step <= Steps; ++Step)
	{
		const FVector2D At = A + Delta * (static_cast<double>(Step) / Steps);
		for (int32 X = -1; X <= 1; ++X)
		{
			for (int32 Y = -1; Y <= 1; ++Y)
			{
				const FIntPoint Square = SquareOf(At) + FIntPoint(X, Y);
				bool bAlready = false;
				Seen.Add(Square, &bAlready);
				const TArray<int32>* Here = bAlready ? nullptr : In.Find(Square);
				for (int32 Index = 0; Here && Index < Here->Num(); ++Index)
				{
					const int32 Mass = (*Here)[Index];
					bool bTried = false;
					Tried.Add(Mass, &bTried);
					if (!bTried && (!IgnoreLot.IsValid() || Boxes[Mass].Lot != IgnoreLot) && Crosses(Boxes[Mass], From, To))
					{
						if (OutBlocker)
						{
							*OutBlocker = Mass;
						}
						return false;
					}
				}
			}
		}
	}
	// The ground, every half a square of it, its ends left out: what stands on it is not hidden by it.
	if (GroundStep > 0.0)
	{
		const int32 Samples = FMath::CeilToInt32(Length / (GroundStep * 0.5));
		for (int32 Sample = 1; Sample < Samples; ++Sample)
		{
			const double T = static_cast<double>(Sample) / Samples;
			const FVector At = FMath::Lerp(From, To, T);
			if (GroundAt(FVector2D(At)) > At.Z + GroundSlack)
			{
				return false;
			}
		}
	}
	return true;
}
