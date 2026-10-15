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
