// Copyright DreamMoon. All Rights Reserved.

// A vehicle bumped: one that begins to move on its own lying in something -- the road it was set into, a car's body -- is
// pushed out of it slowly, not thrown; and one knocked off its wheels comes to rest instead of sliding on as on ice.

#include "Components/BoxComponent.h"
#include "DreamCityVehicle.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVehicleBumpTest, "DreamCity.Traffic.Vehicle.ABodyBumpedIsPushedOutSlowlyAndComesToRest",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityVehicleBumpTest::RunTest(const FString& Parameters)
{
	constexpr float Frame = 1.0f / 60.0f;
	// Two cars 60 cm into each other when they begin to move on their own, as one rammed by another is.
	{
		DreamCityTests::FPhysicsWorld World(/*bPlayed=*/true);
		ADreamCityVehicle* First = World.Get().SpawnActor<ADreamCityVehicle>(FVector(0.0, 0.0, 76.0), FRotator::ZeroRotator);
		ADreamCityVehicle* Second = World.Get().SpawnActor<ADreamCityVehicle>(FVector(450.0 - 60.0, 0.0, 76.0), FRotator::ZeroRotator);
		if (!TestNotNull(TEXT("a vehicle"), First) || !TestNotNull(TEXT("another"), Second))
		{
			return false;
		}
		First->SetTrafficMode(EDreamCityVehicleMode::Physics, FVector::ZeroVector);
		Second->SetTrafficMode(EDreamCityVehicleMode::Physics, FVector::ZeroVector);
		double Fastest = 0;
		double Highest = 0;
		for (int32 Step = 0; Step < 120; ++Step)
		{
			World.Tick(Frame);
			for (const ADreamCityVehicle* Car : { First, Second })
			{
				Fastest = FMath::Max(Fastest, Car->GetTrafficBody()->GetPhysicsLinearVelocity().Size());
				Highest = FMath::Max(Highest, Car->GetActorLocation().Z);
			}
		}
		TestTrue(FString::Printf(TEXT("pushed apart slowly (%.0f cm/s at most)"), Fastest), Fastest <= 2.0 * First->MaxPushOut + 50.0);
		TestTrue(FString::Printf(TEXT("not thrown (%.0f cm high at most)"), Highest), Highest < 76.0 + 50.0);
	}
	// Knocked onto its side at 20 m/s: off its wheels nothing holds it, and it is slowed as if dragged.
	{
		DreamCityTests::FPhysicsWorld World(/*bPlayed=*/true);
		ADreamCityVehicle* Car = World.Get().SpawnActor<ADreamCityVehicle>(FVector(0.0, 0.0, 95.0), FRotator(0.0, 0.0, 90.0));
		if (!TestNotNull(TEXT("a vehicle"), Car))
		{
			return false;
		}
		Car->SetTrafficMode(EDreamCityVehicleMode::Physics, FVector(2000.0, 0.0, 0.0));
		for (int32 Step = 0; Step < 180; ++Step)
		{
			World.Tick(Frame);
		}
		const double Speed = Car->GetTrafficBody()->GetPhysicsLinearVelocity().Size2D();
		TestTrue(FString::Printf(TEXT("it comes to rest (%.0f cm/s after 3 s)"), Speed), Speed < 200.0);
		TestTrue(FString::Printf(TEXT("within 20 m (%.0f cm)"), Car->GetActorLocation().X), Car->GetActorLocation().X < 2000.0);
	}
	return true;
}

#endif
