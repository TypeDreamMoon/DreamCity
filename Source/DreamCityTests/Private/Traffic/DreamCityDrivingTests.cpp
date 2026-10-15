// Copyright DreamMoon. All Rights Reserved.

// Driving a body along a way: the wheels turn towards where the way goes, the throttle opens below the speed asked for and
// the brake closes above it, a vehicle asked to stand holds its brake; and a car driven so round a bend stays on its way and
// settles at the speed asked for.

#include "DreamCityDriving.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityDrivingTests
{
	/** A way from the origin along +X, then turning through a quarter circle of Radius towards +Y or -Y, cm. */
	TArray<FVector> Bend(const double Straight, const double Radius, const bool bRight)
	{
		TArray<FVector> Way;
		for (double X = 0.0; X < Straight; X += 100.0)
		{
			Way.Add(FVector(X, 0.0, 0.0));
		}
		const double Side = bRight ? 1.0 : -1.0;
		for (int32 Step = 0; Step <= 60; ++Step)
		{
			const double Angle = UE_DOUBLE_HALF_PI * Step / 60.0;
			Way.Add(FVector(Straight + Radius * FMath::Sin(Angle), Side * Radius * (1.0 - FMath::Cos(Angle)), 0.0));
		}
		for (double Y = 100.0; Y < 8000.0; Y += 100.0)
		{
			Way.Add(FVector(Straight + Radius, Side * (Radius + Y), 0.0));
		}
		return Way;
	}

	/** How far Point is from the polyline Way, on the ground. */
	double OffWay(const TArray<FVector>& Way, const FVector& Point)
	{
		double Nearest = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index + 1 < Way.Num(); ++Index)
		{
			Nearest = FMath::Min(Nearest, FMath::PointDistToSegment(FVector(FVector2D(Point), 0.0), Way[Index], Way[Index + 1]));
		}
		return Nearest;
	}
}

using namespace DreamCityDrivingTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDrivingInputsTest, "DreamCity.Traffic.Driving.TheWheelsTurnTowardsTheWayAndTheSpeedIsHeld",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDrivingInputsTest::RunTest(const FString& Parameters)
{
	using DreamCity::Traffic::Drive;
	const FDreamCityDriverSettings Settings;
	FDreamCityPID Speed;
	Speed.Proportional = 0.003;
	const FTransform AtOrigin = FTransform::Identity;
	const FVector Going(1000.0, 0.0, 0.0);

	const FDreamCityDriveInputs Straight = Drive(AtOrigin, Going, Bend(5000.0, 2000.0, true), 1000.0, Settings, Speed, 1.0 / 30.0);
	TestTrue(TEXT("on a straight way the wheels are straight"), FMath::Abs(Straight.Steering) < 0.01f);

	const FDreamCityDriveInputs Right = Drive(AtOrigin, Going, Bend(0.0, 800.0, true), 1000.0, Settings, Speed, 1.0 / 30.0);
	const FDreamCityDriveInputs Left = Drive(AtOrigin, Going, Bend(0.0, 800.0, false), 1000.0, Settings, Speed, 1.0 / 30.0);
	TestTrue(TEXT("a way bending right turns them right"), Right.Steering > 0.1f);
	TestTrue(TEXT("and one bending left, left, as much"), Left.Steering < -0.1f && FMath::IsNearlyEqual(Left.Steering, -Right.Steering, 0.001f));

	Speed.Reset();
	const FDreamCityDriveInputs Slow = Drive(AtOrigin, Going, Bend(5000.0, 2000.0, true), 1500.0, Settings, Speed, 1.0 / 30.0);
	TestTrue(TEXT("below the speed asked for, throttle"), Slow.Throttle > 0.0f && Slow.Brake == 0.0f);
	Speed.Reset();
	const FDreamCityDriveInputs Fast = Drive(AtOrigin, Going, Bend(5000.0, 2000.0, true), 500.0, Settings, Speed, 1.0 / 30.0);
	TestTrue(TEXT("above it, brake"), Fast.Brake > 0.0f && Fast.Throttle == 0.0f);
	const FDreamCityDriveInputs Stand = Drive(AtOrigin, FVector(20.0, 0.0, 0.0), Bend(5000.0, 2000.0, true), 0.0, Settings, Speed, 1.0 / 30.0);
	TestEqual(TEXT("asked to stand, it holds its brake"), Stand.Brake, 1.0f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDrivingBendTest, "DreamCity.Traffic.Driving.ACarDrivenRoundABendStaysOnItsWay",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDrivingBendTest::RunTest(const FString& Parameters)
{
	// A car as a bicycle: its speed from throttle and brake, its heading from its speed and its wheels' angle.
	const FDreamCityDriverSettings Settings;
	FDreamCityPID Speed;
	Speed.Proportional = 0.003;
	Speed.Integral = 0.001;
	const double Target = 800.0;
	for (const bool bRight : { true, false })
	{
		const TArray<FVector> Way = Bend(3000.0, 2000.0, bRight);
		FVector Location = FVector::ZeroVector;
		double Heading = 0.0;
		double Going = 0.0;
		double Worst = 0.0;
		Speed.Reset();
		const double Step = 1.0 / 60.0;
		for (int32 Tick = 0; Tick < 60 * 12; ++Tick)
		{
			// The way ahead of the car's front, as traffic would give it.
			const FVector Front = Location + FVector(FMath::Cos(Heading), FMath::Sin(Heading), 0.0) * 135.0;
			TArray<FVector> Ahead;
			int32 Nearest = 0;
			for (int32 Index = 1; Index < Way.Num(); ++Index)
			{
				Nearest = FVector::Dist2D(Way[Index], Front) < FVector::Dist2D(Way[Nearest], Front) ? Index : Nearest;
			}
			for (int32 Index = Nearest; Index < Way.Num(); ++Index)
			{
				Ahead.Add(Way[Index]);
			}
			const FTransform Car(FRotator(0.0, FMath::RadiansToDegrees(Heading), 0.0), Location);
			const FVector Velocity = FVector(FMath::Cos(Heading), FMath::Sin(Heading), 0.0) * Going;
			const FDreamCityDriveInputs Inputs = DreamCity::Traffic::Drive(Car, Velocity, Ahead, Target, Settings, Speed, Step);
			Going = FMath::Max(0.0, Going + (Inputs.Throttle * 450.0 - Inputs.Brake * 900.0) * Step);
			Heading += Going / Settings.WheelBase * FMath::Tan(Inputs.Steering * FMath::DegreesToRadians(Settings.MaxSteerAngle)) * Step;
			Location += FVector(FMath::Cos(Heading), FMath::Sin(Heading), 0.0) * Going * Step;
			if (Tick > 60)
			{
				Worst = FMath::Max(Worst, OffWay(Way, Location));
			}
		}
		const TCHAR* Side = bRight ? TEXT("right") : TEXT("left");
		TestTrue(FString::Printf(TEXT("round a bend to the %s it keeps within a metre of its way: %.0f"), Side, Worst), Worst < 100.0);
		TestTrue(FString::Printf(TEXT("and goes at the speed asked for: %.0f"), Going), FMath::Abs(Going - Target) < 60.0);
		TestTrue(TEXT("having come round the bend"), (bRight ? Location.Y : -Location.Y) > 2000.0);
	}
	return true;
}

#endif
