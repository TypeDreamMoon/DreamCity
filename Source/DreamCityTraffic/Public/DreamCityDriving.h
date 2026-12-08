// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityDriving.generated.h"

/** What a driver does with a vehicle: throttle and brake from 0 to 1, steering from -1, full left, to 1, full right -- the
 *  part of the furthest its front wheels turn that they are asked to be turned by. */
USTRUCT(BlueprintType)
struct DREAMCITYTRAFFIC_API FDreamCityDriveInputs
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	float Throttle = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	float Brake = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	float Steering = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	bool bHandbrake = false;
};

/** A controller that turns an error into an output: in proportion to it, to what of it has built up, and to how fast it changes. */
struct DREAMCITYTRAFFIC_API FDreamCityPID
{
	double Proportional = 1.0;
	double Integral = 0.0;
	double Derivative = 0.0;

	/** How large what has built up may grow, either way, in the output's units. */
	double MaxBuildUp = 0.5;

	double Accumulated = 0.0;
	double LastError = 0.0;
	bool bStarted = false;

	double Tick(double Error, double DeltaSeconds);

	void Reset();
};

/** How a driver follows a way. */
struct FDreamCityDriverSettings
{
	/** The point steered for is this far ahead in time, but no nearer than MinLookAhead, cm. Further is steadier; nearer
	 *  cuts a bend less: by about the look-ahead squared over twice the bend's radius. */
	double LookAheadTime = 0.6;
	double MinLookAhead = 450.0;

	/** cm; and the furthest the front wheels turn, degrees. */
	double WheelBase = 270.0;
	double MaxSteerAngle = 35.0;

	/** Below this, a vehicle meant to stand holds its brake, cm/s. */
	double HoldSpeed = 30.0;
};

namespace DreamCity::Traffic
{
	/**
	 * The inputs that take a vehicle standing at Vehicle, going Velocity, along Way -- points ahead of it, nearest first --
	 * at TargetSpeed: steering by pure pursuit of the point of the way a look-ahead away from its rear axle, throttle and
	 * brake by Speed on how far off TargetSpeed it is going.
	 */
	DREAMCITYTRAFFIC_API FDreamCityDriveInputs Drive(const FTransform& Vehicle, const FVector& Velocity, TConstArrayView<FVector> Way, double TargetSpeed,
		const FDreamCityDriverSettings& Settings, FDreamCityPID& Speed, double DeltaSeconds);

	/**
	 * The fastest a vehicle may go now, no faster than Most, cm/s, to turn the bends of Way -- points from its front on,
	 * nearest first -- as tight as they are: braking by Braking, cm/s², to the speed each bend allows, the
	 * fastest its wheels, WheelBase apart, still turn as far as the bend needs, with a little to spare. SteerAt is the
	 * furthest its front wheels turn, degrees, going at a speed, cm/s; a bend tighter than they turn at all, it takes at Least.
	 */
	DREAMCITYTRAFFIC_API double BendSpeed(TConstArrayView<FVector> Way, double WheelBase, TFunctionRef<double(double)> SteerAt,
		double Braking, double Least, double Most);
}
