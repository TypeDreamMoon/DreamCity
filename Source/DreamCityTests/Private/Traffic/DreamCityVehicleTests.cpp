// Copyright DreamMoon. All Rights Reserved.

// The vehicle that needs nothing but a mesh, as a body in the physics scene: driven along a way it stays on it at the speed
// asked for and on its wheels; hit hard from the side it slides off its way; and put away, it is hidden and collides with
// nothing.

#include "Components/BoxComponent.h"
#include "DreamCityDriving.h"
#include "DreamCityVehicle.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityVehicleTests
{
	constexpr float Step = 1.0f / 60.0f;

	ADreamCityVehicle* CarIn(UWorld& World, const FVector& Ground, const double Yaw)
	{
		const FVector Size(450.0, 180.0, 150.0);
		ADreamCityVehicle* Car = World.SpawnActor<ADreamCityVehicle>(Ground + FVector(0.0, 0.0, Size.Z * 0.5 + 2.0), FRotator(0.0, Yaw, 0.0));
		Car->SetTrafficLook(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")), FTransform(FQuat::Identity, FVector(0.0, 0.0, Size.Z * 0.5), Size / 100.0), Size);
		return Car;
	}

	/** Steps the world, driving the car along Way at Target, for Seconds; the worst it strayed from the way after the first two. */
	double DriveAlong(DreamCityTests::FPhysicsWorld& World, ADreamCityVehicle& Car, const TArray<FVector>& Way, const double Target, const double Seconds)
	{
		FDreamCityDriverSettings Settings;
		FDreamCityPID Speed;
		Speed.Proportional = 0.003;
		Speed.Integral = 0.001;
		double Worst = 0.0;
		for (int32 Tick = 0; Tick < FMath::RoundToInt32(Seconds / Step); ++Tick)
		{
			const FTransform Frame = Car.GetActorTransform();
			const FVector Front = Frame.GetLocation() + Frame.GetUnitAxis(EAxis::X) * 225.0;
			int32 Nearest = 0;
			for (int32 Index = 1; Index < Way.Num(); ++Index)
			{
				Nearest = FVector::Dist2D(Way[Index], Front) < FVector::Dist2D(Way[Nearest], Front) ? Index : Nearest;
			}
			const TArray<FVector> Ahead(Way.GetData() + Nearest, Way.Num() - Nearest);
			Car.SetInputs(DreamCity::Traffic::Drive(Frame, Car.Body->GetPhysicsLinearVelocity(), Ahead, Target, Settings, Speed, Step));
			Car.Drive(Step);
			World.Tick(Step);
			if (Tick > 120)
			{
				double Off = TNumericLimits<double>::Max();
				for (int32 Index = 0; Index + 1 < Way.Num(); ++Index)
				{
					Off = FMath::Min(Off, FMath::PointDistToSegment(FVector(FVector2D(Car.GetActorLocation()), 0.0), Way[Index], Way[Index + 1]));
				}
				Worst = FMath::Max(Worst, Off);
			}
		}
		return Worst;
	}
}

using namespace DreamCityVehicleTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVehicleDriveTest, "DreamCity.Traffic.Vehicle.ABodyDrivenAlongAWayStaysOnItOnItsWheels",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityVehicleDriveTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FPhysicsWorld World;
	ADreamCityVehicle* Car = CarIn(World.Get(), FVector(-8000.0, 0.0, 0.0), 0.0);
	Car->SetTrafficMode(EDreamCityVehicleMode::Physics, FVector(500.0, 0.0, 0.0));
	TestTrue(TEXT("as a body it simulates"), Car->Body->IsSimulatingPhysics());

	// Along +X, then round a bend of 25 m to the right, towards +Y.
	TArray<FVector> Way;
	for (double X = -8000.0; X < 0.0; X += 100.0)
	{
		Way.Add(FVector(X, 0.0, 0.0));
	}
	for (int32 Index = 0; Index <= 40; ++Index)
	{
		const double Angle = UE_DOUBLE_HALF_PI * Index / 40.0;
		Way.Add(FVector(2500.0 * FMath::Sin(Angle), 2500.0 * (1.0 - FMath::Cos(Angle)), 0.0));
	}
	for (double Y = 2600.0; Y < 9000.0; Y += 100.0)
	{
		Way.Add(FVector(2500.0, Y, 0.0));
	}
	const double Worst = DriveAlong(World, *Car, Way, 1000.0, 16.0);
	const double Going = Car->Body->GetPhysicsLinearVelocity().Size();
	TestTrue(FString::Printf(TEXT("it stays within 1.5 m of its way: %.0f cm"), Worst), Worst < 150.0);
	TestTrue(FString::Printf(TEXT("goes at about the speed asked for: %.0f cm/s"), Going), FMath::Abs(Going - 1000.0) < 150.0);
	TestTrue(FString::Printf(TEXT("has come round the bend: at %s"), *Car->GetActorLocation().ToString()), Car->GetActorLocation().Y > 3000.0);
	TestTrue(TEXT("and is on its wheels"), Car->IsOnItsWheels());

	// Hit hard from the side, it slides: what the road holds it with is less than what hit it.
	Car->Body->AddImpulse(FVector(-1.0, 0.0, 0.0) * 1500.0, NAME_None, /*bVelChange*/ true);
	const FVector Before = Car->GetActorLocation();
	for (int32 Tick = 0; Tick < 30; ++Tick)
	{
		Car->SetInputs(FDreamCityDriveInputs());
		Car->Drive(Step);
		World.Tick(Step);
	}
	TestTrue(FString::Printf(TEXT("hit from the side, it slides off its way: %.0f cm"), Before.X - Car->GetActorLocation().X), Before.X - Car->GetActorLocation().X > 300.0);

	Car->SetTrafficMode(EDreamCityVehicleMode::Stored, FVector::ZeroVector);
	TestTrue(TEXT("put away, it is hidden and collides with nothing"), Car->IsHidden() && !Car->GetActorEnableCollision() && !Car->Body->IsSimulatingPhysics());
	return true;
}

#endif
