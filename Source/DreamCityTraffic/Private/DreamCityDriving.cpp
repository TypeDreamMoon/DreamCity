// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityDriving.h"

double FDreamCityPID::Tick(const double Error, const double DeltaSeconds)
{
	if (DeltaSeconds <= 0.0)
	{
		return Proportional * Error;
	}
	Accumulated = Integral > 0.0 ? FMath::Clamp(Accumulated + Error * DeltaSeconds, -MaxBuildUp / Integral, MaxBuildUp / Integral) : 0.0;
	const double Change = bStarted ? (Error - LastError) / DeltaSeconds : 0.0;
	LastError = Error;
	bStarted = true;
	return Proportional * Error + Integral * Accumulated + Derivative * Change;
}

void FDreamCityPID::Reset()
{
	Accumulated = 0.0;
	LastError = 0.0;
	bStarted = false;
}

FDreamCityDriveInputs DreamCity::Traffic::Drive(const FTransform& Vehicle, const FVector& Velocity, const TConstArrayView<FVector> Way, const double TargetSpeed,
	const FDreamCityDriverSettings& Settings, FDreamCityPID& Speed, const double DeltaSeconds)
{
	FDreamCityDriveInputs Inputs;
	const FVector Forward = Vehicle.GetRotation().GetForwardVector();
	const double Going = FVector::DotProduct(Velocity, Forward);

	// Steering: the rear axle aims at the point of the way a look-ahead off, along the arc that reaches it.
	if (!Way.IsEmpty())
	{
		const FVector Rear = Vehicle.GetLocation() - Forward * (Settings.WheelBase * 0.5);
		const double LookAhead = FMath::Max(Settings.MinLookAhead, FMath::Abs(Going) * Settings.LookAheadTime);
		FVector Aim = Way.Last();
		for (const FVector& Point : Way)
		{
			if (FVector::Dist2D(Point, Rear) >= LookAhead)
			{
				Aim = Point;
				break;
			}
		}
		const FVector2D Towards = FVector2D(Aim - Rear);
		const FVector2D Ahead = FVector2D(Forward).GetSafeNormal();
		const double Reach = Towards.Size();
		if (Reach > UE_DOUBLE_KINDA_SMALL_NUMBER && !Ahead.IsNearlyZero())
		{
			// The angle to the aim, positive to the right: in the engine's world +Y is on the right of +X.
			const double Off = FMath::Atan2(Ahead.X * Towards.Y - Ahead.Y * Towards.X, FVector2D::DotProduct(Ahead, Towards));
			const double Wheels = FMath::Atan(2.0 * Settings.WheelBase * FMath::Sin(Off) / Reach);
			Inputs.Steering = float(FMath::Clamp(Wheels / FMath::DegreesToRadians(Settings.MaxSteerAngle), -1.0, 1.0));
		}
	}

	// Throttle and brake: on how far off the speed it should go it is going.
	if (TargetSpeed <= Settings.HoldSpeed && Going <= Settings.HoldSpeed * 2.0)
	{
		Speed.Reset();
		Inputs.Brake = 1.0f;
		return Inputs;
	}
	const double Output = Speed.Tick(TargetSpeed - Going, DeltaSeconds);
	if (Output >= 0.0)
	{
		Inputs.Throttle = float(FMath::Min(Output, 1.0));
	}
	else
	{
		Inputs.Brake = float(FMath::Min(-Output, 1.0));
	}
	return Inputs;
}

double DreamCity::Traffic::BendSpeed(const TConstArrayView<FVector> Way, const double WheelBase, const TFunctionRef<double(double)> SteerAt,
	const double Braking, const double Least, const double Most)
{
	if (Way.Num() < 3 || WheelBase <= 0.0 || Most <= Least)
	{
		return Most;
	}
	// How tight its wheels turn it, 1/cm, at speeds from Least to Most: the tighter the slower, a car's steering taken back as
	// it goes faster.
	constexpr int32 Speeds = 24;
	double Tightest[Speeds + 1];
	for (int32 Index = 0; Index <= Speeds; ++Index)
	{
		const double Angle = FMath::Clamp(SteerAt(FMath::Lerp(Least, Most, double(Index) / Speeds)), 0.0, 80.0);
		Tightest[Index] = FMath::Tan(FMath::DegreesToRadians(Angle)) / WheelBase;
	}
	// A bend is taken as the circle through a point and those two either side of it -- not the next, so that where two tracks
	// meet a little askew is no bend -- needing this much more than that; and taken from the first of them on, the bend begun
	// there, so that one at its front already is one it is in.
	constexpr double Spare = 1.15;
	constexpr int32 Apart = 2;
	double Fastest = Most;
	TArray<double, TInlineAllocator<64>> Along;
	Along.Add(0.0);
	for (int32 Index = 1; Index < Way.Num(); ++Index)
	{
		Along.Add(Along.Last() + FVector::Dist2D(Way[Index - 1], Way[Index]));
	}
	for (int32 Index = Apart; Index + Apart < Way.Num(); ++Index)
	{
		const FVector2D A(Way[Index - Apart]);
		const FVector2D B(Way[Index]);
		const FVector2D C(Way[Index + Apart]);
		const double Sides = FVector2D::Distance(A, B) * FVector2D::Distance(B, C) * FVector2D::Distance(A, C);
		if (Sides <= UE_DOUBLE_KINDA_SMALL_NUMBER)
		{
			continue;
		}
		const double Bend = 2.0 * FMath::Abs(FVector2D::CrossProduct(B - A, C - A)) / Sides * Spare;
		double There = Least;
		for (int32 Speed = Speeds; Speed >= 0; --Speed)
		{
			if (Tightest[Speed] >= Bend)
			{
				There = FMath::Lerp(Least, Most, double(Speed) / Speeds);
				break;
			}
		}
		Fastest = FMath::Min(Fastest, FMath::Sqrt(There * There + 2.0 * FMath::Max(Braking, 0.0) * Along[Index - Apart]));
	}
	return FMath::Max(Fastest, Least);
}
