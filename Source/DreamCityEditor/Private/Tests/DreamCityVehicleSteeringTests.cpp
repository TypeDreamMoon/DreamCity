// Copyright DreamMoon. All Rights Reserved.

// How a Chaos vehicle's wheels turn as its driver asks, told on a car the vehicle tool makes of the plugin's own test car, its
// wheels on a floor in a physics scene: its front wheels turned, as the mean of them, by the part asked of the furthest the
// traffic takes them to turn, at one speed and another and to either side, and asked for more than they turn at its speed, as
// far as the engine then turns them; the same with its input, its wheels' angle and how
// they are turned set otherwise, and set again as its physics is made again; given its steering as it is, and said so once,
// where it cannot be worked out, and none where what is asked is no number; and a player's input, its brake, its stops and
// what it is told to be leaving its steering as they always have.

#include "ChaosVehicleWheel.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DreamCityChaosVehicle.h"
#include "DreamCityDriving.h"
#include "Engine/Blueprint.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "SteeringSystem.h"
#include "VehicleUtility.h"
#include "Vehicles/DreamCityVehicleImport.h"

#include <limits>

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityVehicleSteeringTests
{
	constexpr float Frame = 1.0f / 60.0f;

	/** How far the wheels may be from what is asked, degrees. */
	constexpr double Least = 0.1;

	/** A game world whose physics scene steps, begun play, with a floor 400 m square, its top at Z = 0. */
	class FRoad
	{
	public:
		FRoad()
		{
			FrameCounter = GFrameCounter;
			const UWorld::InitializationValues Values = UWorld::InitializationValues().CreatePhysicsScene(true).ShouldSimulatePhysics(true).EnableTraceCollision(true);
			World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			AStaticMeshActor* Floor = World->SpawnActor<AStaticMeshActor>(FVector(0.0, 0.0, -50.0), FRotator::ZeroRotator);
			Floor->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
			Floor->SetActorScale3D(FVector(400.0, 400.0, 1.0));
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
			if (!World->HasBegunPlay() && World->GetWorldSettings())
			{
				World->GetWorldSettings()->NotifyBeginPlay();
			}
		}

		~FRoad()
		{
			World->BeginTearingDown();
			World->EndPlay(EEndPlayReason::Quit);
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
			GFrameCounter = FrameCounter;
		}

		UWorld& Get() const
		{
			return *World;
		}

		void Tick()
		{
			World->Tick(LEVELTICK_All, Frame);
			++GFrameCounter;
		}

	private:
		UWorld* World = nullptr;
		uint64 FrameCounter = 0;
	};

	/** The plugin's test car made what the traffic needs, in Folder, a folder of its own: its Blueprint's class. */
	UClass* MakeCar(FAutomationTestBase& Test, const FString& Folder)
	{
		const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("DreamCity"));
		const FString Fbx = Plugin ? FPaths::ConvertRelativePathToFull(FPaths::Combine(Plugin->GetBaseDir(), TEXT("Tests/Vehicles/SK_Veh_TestCar.fbx"))) : FString();
		if (!Test.TestTrue(FString::Printf(TEXT("the car at %s"), *Fbx), FPaths::FileExists(Fbx)))
		{
			return nullptr;
		}
		TArray<UObject*> Imported;
		TArray<FDreamCityDiagnostic> Diagnostics;
		USkeletalMesh* Mesh = DreamCity::Vehicles::Import(Fbx, Folder, Imported, Diagnostics);
		if (!Test.TestNotNull(TEXT("it comes in a skeletal mesh"), Mesh))
		{
			return nullptr;
		}
		DreamCity::Vehicles::FOptions Options;
		Options.bSave = false;
		DreamCity::Vehicles::FMade Made;
		const bool bMade = DreamCity::Vehicles::Make(*Mesh, Options, Made, Diagnostics);
		return Test.TestTrue(TEXT("made"), bMade && Made.Vehicle && Made.Vehicle->GeneratedClass) ? *Made.Vehicle->GeneratedClass : nullptr;
	}

	/** One of them a little over the floor, set as Set says and its physics made again of that, and then a body. */
	ADreamCityChaosVehicle* PutCar(FAutomationTestBase& Test, FRoad& Road, UClass* Class, TFunctionRef<void(UChaosWheeledVehicleMovementComponent&)> Set)
	{
		FActorSpawnParameters Spawning;
		Spawning.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ADreamCityChaosVehicle* Vehicle = Road.Get().SpawnActor<ADreamCityChaosVehicle>(Class, FTransform(FVector(-15000.0, 0.0, 40.0)), Spawning);
		if (!Test.TestTrue(TEXT("its Blueprint spawned, on four wheels"), Vehicle && Vehicle->GetWheeledMovement() && Vehicle->GetWheeledMovement()->Wheels.Num() == 4))
		{
			return nullptr;
		}
		Set(*Vehicle->GetWheeledMovement());
		Vehicle->GetWheeledMovement()->RecreatePhysicsState();
		Vehicle->SetTrafficMode(EDreamCityVehicleMode::Physics, FVector::ZeroVector);
		return Vehicle;
	}

	/** What a car's front wheels came to, held to one steering. */
	struct FTurned
	{
		/** The mean of the front wheels' angles, the furthest from it any frame had, and the speed along itself, cm/s. */
		double Mean = 0.0;
		double Apart = 0.0;
		double Speed = 0.0;
		bool bOnWheels = true;

		/** Whether it was given all of its steering, the way asked, in every frame; and the furthest its wheels were in any from
		 *  all they turn at the speed that frame began with. */
		bool bGivenAll = true;
		double FromAll = 0.0;
	};

	/** All that the mean of its front wheels turns, going at Speed, cm/s, along itself, to the right or to the left: by the
	 *  engine's own share and angles, of how the car is set. */
	double AllItTurns(const UChaosWheeledVehicleMovementComponent& Movement, const double Speed, const bool bRight)
	{
		FVehicleSteeringConfig Config = Movement.SteeringSetup;
		Chaos::FSimpleSteeringSim Sim(&Config.GetPhysicsSteeringConfig(FVector2D(290.0, 154.0)));
		const float Part = (bRight ? 1.0f : -1.0f) * Sim.GetSteeringFromVelocity(Chaos::CmSToMPH(float(Speed)));
		// The first of them the one on the left.
		return 0.5 * (Sim.GetSteeringAngle(Part, Movement.Wheels[0]->MaxSteerAngle, -1.0f) + Sim.GetSteeringAngle(Part, Movement.Wheels[1]->MaxSteerAngle, 1.0f));
	}

	/** Driven straight at Target, cm/s, for four seconds, then given Steering for two: as it was over the last half second. */
	FTurned Drive(FRoad& Road, ADreamCityChaosVehicle& Vehicle, const double Target, const float Steering)
	{
		// Each from where the last began, on its wheels and facing along the floor, going as fast as it is to.
		Vehicle.SetTrafficMode(EDreamCityVehicleMode::Kinematic, FVector::ZeroVector);
		Vehicle.SetActorTransform(FTransform(FVector(-15000.0, 0.0, 40.0)), false, nullptr, ETeleportType::TeleportPhysics);
		Road.Tick();
		Vehicle.SetTrafficMode(EDreamCityVehicleMode::Physics, FVector(Target, 0.0, 0.0));
		FDreamCityPID Speed;
		Speed.Proportional = 0.003;
		Speed.Integral = 0.001;
		const FDreamCityDriverSettings Settings;
		UChaosWheeledVehicleMovementComponent& Movement = *Vehicle.GetWheeledMovement();
		constexpr int32 Straight = 240;
		constexpr int32 Held = 120;
		constexpr int32 Last = 30;
		TArray<double> Means;
		FTurned Turned;
		for (int32 Tick = 0; Tick < Straight + Held; ++Tick)
		{
			// No way to steer along: the driver's throttle and brake alone, and the steering given here.
			FDreamCityDriveInputs Inputs = DreamCity::Traffic::Drive(Vehicle.GetActorTransform(), Vehicle.GetMesh()->GetPhysicsLinearVelocity(), TConstArrayView<FVector>(), Target, Settings, Speed, Frame);
			Inputs.Steering = Tick < Straight ? 0.0f : Steering;
			Vehicle.SetDriveInputs(Inputs);
			const double Begun = FVector::DotProduct(Vehicle.GetMesh()->GetPhysicsLinearVelocity(), Vehicle.GetActorForwardVector());
			Road.Tick();
			if (Tick >= Straight + Held - Last)
			{
				Means.Add(0.5 * (Movement.Wheels[0]->GetSteerAngle() + Movement.Wheels[1]->GetSteerAngle()));
				Turned.bGivenAll &= Movement.GetSteeringInput() == (Steering > 0.0f ? 1.0f : -1.0f);
				Turned.FromAll = FMath::Max(Turned.FromAll, FMath::Abs(Means.Last() - AllItTurns(Movement, Begun, Steering > 0.0f)));
				Turned.Mean += Means.Last() / Last;
				Turned.Speed += FVector::DotProduct(Vehicle.GetMesh()->GetPhysicsLinearVelocity(), Vehicle.GetActorForwardVector()) / Last;
				for (int32 Wheel = 0; Wheel < 4; ++Wheel)
				{
					Turned.bOnWheels &= bool(Movement.GetWheelState(Wheel).bInContact);
				}
			}
		}
		for (const double Mean : Means)
		{
			Turned.Apart = FMath::Max(Turned.Apart, FMath::Abs(Mean - Turned.Mean));
		}
		return Turned;
	}

	/** Whether its front wheels are turned, as the mean of them in each frame, as far as Steering asks. */
	void TestTurned(FAutomationTestBase& Test, const TCHAR* What, FRoad& Road, ADreamCityChaosVehicle& Vehicle, const double Target, const float Steering)
	{
		const FTurned Turned = Drive(Road, Vehicle, Target, Steering);
		const double Asked = Steering * Vehicle.GetTrafficMaxSteerAngle();
		Test.TestTrue(FString::Printf(TEXT("%s, %.0f cm/s, asked %+.2f: its wheels turned %.4f degrees of %.4f, %.4f from that in any frame at most, going %.1f cm/s"),
			What, Target, Steering, Turned.Mean, Asked, Turned.Apart, Turned.Speed), FMath::Abs(Turned.Mean - Asked) + Turned.Apart <= Least);
		Test.TestTrue(FString::Printf(TEXT("%s, %.0f cm/s, asked %+.2f: on all its wheels, going so"), What, Target, Steering),
			Turned.bOnWheels && FMath::Abs(Turned.Speed - Target) < 0.25 * Target);
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVehicleSteeringAngleTest, "DreamCity.Editor.Vehicles.ATestCarsFrontWheelsTurnAsFarAsItsDriverAsks",
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

	bool FDreamCityVehicleSteeringAngleTest::RunTest(const FString& Parameters)
	{
		UClass* Class = MakeCar(*this, TEXT("/Temp/DreamCityVehicleSteering/Angle"));
		if (!Class)
		{
			return false;
		}
		FRoad Road;
		ADreamCityChaosVehicle* Vehicle = PutCar(*this, Road, Class, [](UChaosWheeledVehicleMovementComponent&) {});
		if (!Vehicle)
		{
			return false;
		}
		// Set as any Chaos vehicle is at first: its input squared, less of it the faster it goes, and one of its wheels turned
		// by 0.7 of the other. What its wheels turn by is none of what is asked by itself.
		const UChaosWheeledVehicleMovementComponent& Movement = *Vehicle->GetWheeledMovement();
		const bool bAsForetold = Movement.SteeringInputRate.InputCurveFunction == EInputFunctionType::SquaredFunction && Movement.SteeringSetup.SteeringType == ESteeringType::AngleRatio
			&& FMath::IsNearlyEqual(Movement.SteeringSetup.AngleRatio, 0.7f) && FMath::IsNearlyEqual(Movement.Wheels[0]->MaxSteerAngle, 35.0f)
			&& FMath::IsNearlyEqual(Movement.Wheels[1]->MaxSteerAngle, 35.0f) && FMath::IsNearlyEqual(Movement.SteeringSetup.SteeringCurve.GetRichCurveConst()->Eval(20.0f), 0.8f);
		if (!TestTrue(TEXT("set as a Chaos vehicle is at first, its front wheels turning by 35 degrees"), bAsForetold))
		{
			return false;
		}
		for (const double Target : { 200.0, 800.0 })
		{
			for (const float Steering : { 0.05f, 0.2f, 0.5f })
			{
				TestTurned(*this, TEXT("to the right"), Road, *Vehicle, Target, Steering);
				TestTurned(*this, TEXT("to the left"), Road, *Vehicle, Target, -Steering);
			}
		}
		// Asked for more than they turn at any speed, all of it is given: 35 degrees, and 29.75 at most as it stands. No part
		// of what tells the steering worked out from the steering as it is -- that gives all of it too -- but that it stays so.
		for (const double Target : { 300.0, 800.0 })
		{
			for (const float Steering : { 1.0f, -1.0f })
			{
				const FTurned Turned = Drive(Road, *Vehicle, Target, Steering);
				TestTrue(FString::Printf(TEXT("%.0f cm/s, asked %+.0f: all of it given"), Target, Steering), Turned.bGivenAll);
				TestTrue(FString::Printf(TEXT("%.0f cm/s, asked %+.0f: its wheels turned %.4f degrees, %.4f at most from all they turn, going %.1f cm/s, on all its wheels %d"),
					Target, Steering, Turned.Mean, Turned.FromAll, Turned.Speed, Turned.bOnWheels), Turned.FromAll <= Least && FMath::Abs(Turned.Mean) < Vehicle->GetTrafficMaxSteerAngle());
			}
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVehicleSteeringSettingsTest, "DreamCity.Editor.Vehicles.ATestCarsSettingsChangedAreDrivenByAsItsWheelsAre",
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

	bool FDreamCityVehicleSteeringSettingsTest::RunTest(const FString& Parameters)
	{
		UClass* Class = MakeCar(*this, TEXT("/Temp/DreamCityVehicleSteering/Settings"));
		if (!Class)
		{
			return false;
		}
		FRoad Road;
		// Its wheels are made of their classes each time its physics is: the front ones' further, put back at the end.
		UChaosVehicleWheel* Front = nullptr;
		float Was = 0.0f;
		ADreamCityChaosVehicle* Vehicle = PutCar(*this, Road, Class, [&](UChaosWheeledVehicleMovementComponent& Movement)
		{
			Front = Movement.WheelSetups[0].WheelClass->GetDefaultObject<UChaosVehicleWheel>();
			Was = Front->MaxSteerAngle;
			Front->MaxSteerAngle = 45.0f;
			Movement.SteeringSetup.SteeringType = ESteeringType::SingleAngle;
			Movement.SteeringInputRate.InputCurveFunction = EInputFunctionType::LinearFunction;
		});
		if (Vehicle)
		{
			UChaosWheeledVehicleMovementComponent& Movement = *Vehicle->GetWheeledMovement();
			TestTrue(TEXT("its front wheels turn by 45 degrees"), FMath::IsNearlyEqual(Movement.Wheels[0]->MaxSteerAngle, 45.0f) && FMath::IsNearlyEqual(Movement.Wheels[1]->MaxSteerAngle, 45.0f));
			TestTurned(*this, TEXT("linear, both alike, 45 degrees"), Road, *Vehicle, 800.0, 0.2f);
			TestTurned(*this, TEXT("linear, both alike, 45 degrees"), Road, *Vehicle, 800.0, -0.2f);

			// Set again, and its physics made again of that: driven by what it is now, put away and taken up after it too.
			Front->MaxSteerAngle = 40.0f;
			Movement.SteeringSetup.SteeringType = ESteeringType::AngleRatio;
			Movement.SteeringSetup.AngleRatio = 0.5f;
			Movement.SteeringInputRate.InputCurveFunction = EInputFunctionType::SquaredFunction;
			Movement.RecreatePhysicsState();
			TestTurned(*this, TEXT("made again: squared, half, 40 degrees"), Road, *Vehicle, 800.0, 0.2f);
			Vehicle->SetTrafficMode(EDreamCityVehicleMode::Stored, FVector::ZeroVector);
			TestTurned(*this, TEXT("put away and taken up again"), Road, *Vehicle, 800.0, -0.2f);
		}
		if (Front)
		{
			Front->MaxSteerAngle = Was;
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVehicleSteeringAsBeforeTest, "DreamCity.Editor.Vehicles.ATestCarItCannotWorkOutIsSteeredAsBefore",
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

	bool FDreamCityVehicleSteeringAsBeforeTest::RunTest(const FString& Parameters)
	{
		UClass* Class = MakeCar(*this, TEXT("/Temp/DreamCityVehicleSteering/AsBefore"));
		if (!Class)
		{
			return false;
		}
		// Each said once of each car, however often it is driven and whatever it is told to be between.
		AddExpectedMessage(TEXT("its wheels are turned as Ackermann has them"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1, false);
		AddExpectedMessage(TEXT("its steering input goes by a curve of its own"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1, false);
		AddExpectedMessage(TEXT("its steering was asked for by no number"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1, false);
		FRoad Road;
		const auto TestAsItIs = [&](const TCHAR* What, ADreamCityChaosVehicle& Vehicle)
		{
			for (int32 Time = 0; Time < 2; ++Time)
			{
				Vehicle.SetTrafficMode(EDreamCityVehicleMode::Kinematic, FVector::ZeroVector);
				Vehicle.SetTrafficMode(EDreamCityVehicleMode::Physics, FVector::ZeroVector);
				for (const float Steering : { 0.3f, -0.7f, 1.5f })
				{
					FDreamCityDriveInputs Inputs;
					Inputs.Brake = 1.0f;
					Inputs.Steering = Steering;
					Vehicle.SetDriveInputs(Inputs);
					TestEqual(FString::Printf(TEXT("%s, given %.1f as it is"), What, Steering), Vehicle.GetWheeledMovement()->GetSteeringInput(), FMath::Clamp(Steering, -1.0f, 1.0f));
					Road.Tick();
				}
			}
		};
		if (ADreamCityChaosVehicle* Ackermann = PutCar(*this, Road, Class, [](UChaosWheeledVehicleMovementComponent& Movement)
		{
			Movement.SteeringSetup.SteeringType = ESteeringType::Ackermann;
		}))
		{
			TestAsItIs(TEXT("Ackermann"), *Ackermann);
			// What is no number is no steering at all, whatever the car.
			for (const float Nothing : { std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity() })
			{
				FDreamCityDriveInputs Inputs;
				Inputs.Brake = 1.0f;
				Inputs.Steering = Nothing;
				Ackermann->SetDriveInputs(Inputs);
				TestEqual(TEXT("no number, no steering"), Ackermann->GetWheeledMovement()->GetSteeringInput(), 0.0f);
				TestEqual(TEXT("and braked as it is told"), Ackermann->GetWheeledMovement()->GetBrakeInput(), 1.0f);
			}
			Ackermann->Destroy();
		}
		if (ADreamCityChaosVehicle* Curved = PutCar(*this, Road, Class, [](UChaosWheeledVehicleMovementComponent& Movement)
		{
			Movement.SteeringInputRate.InputCurveFunction = EInputFunctionType::CustomCurve;
			FRichCurve* Curve = Movement.SteeringInputRate.UserCurve.GetRichCurve();
			Curve->AddKey(0.0f, 0.0f);
			Curve->AddKey(1.0f, 1.0f);
		}))
		{
			TestAsItIs(TEXT("a curve of its own"), *Curved);
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVehicleSteeringPlayerTest, "DreamCity.Editor.Vehicles.ATestCarsPlayerAndStopsAreAsTheyWere",
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

	bool FDreamCityVehicleSteeringPlayerTest::RunTest(const FString& Parameters)
	{
		UClass* Class = MakeCar(*this, TEXT("/Temp/DreamCityVehicleSteering/Player"));
		if (!Class)
		{
			return false;
		}
		FRoad Road;
		ADreamCityChaosVehicle* Vehicle = PutCar(*this, Road, Class, [](UChaosWheeledVehicleMovementComponent&) {});
		if (!Vehicle)
		{
			return false;
		}
		UChaosWheeledVehicleMovementComponent& Movement = *Vehicle->GetWheeledMovement();
		const bool bOwn = GetDefault<ADreamCityChaosVehicle>(Class)->GetWheeledMovement()->bReverseAsBrake;
		FDreamCityDriveInputs Turning;
		Turning.Steering = 0.4f;
		FDreamCityDriveInputs Stop;
		Stop.Brake = 1.0f;
		Stop.bHandbrake = true;

		// Stopped, and let go of.
		Vehicle->SetDriveInputs(Turning);
		TestTrue(TEXT("steered to the right"), Movement.GetSteeringInput() > 0.0f);
		Vehicle->SetDriveInputs(Stop);
		TestTrue(TEXT("stopped, it is not steered, its brakes on"), Movement.GetSteeringInput() == 0.0f && Movement.GetBrakeInput() == 1.0f && Movement.GetHandbrakeInput());
		TestFalse(TEXT("the traffic's, its brake is a brake"), bool(Movement.bReverseAsBrake));

		// Taken by a player: given nothing by the traffic, and then what the player gives it, as it is.
		Vehicle->SetDriveInputs(Turning);
		Vehicle->SetDriveInputs(FDreamCityDriveInputs());
		Vehicle->SetTaken(true);
		TestEqual(TEXT("taken, it is not steered"), Movement.GetSteeringInput(), 0.0f);
		TestEqual(TEXT("and its brake is its own"), bool(Movement.bReverseAsBrake), bOwn);
		Movement.SetSteeringInput(0.3f);
		Road.Tick();
		TestEqual(TEXT("a player's steering is as the player gives it"), Movement.GetSteeringInput(), 0.3f);
		Vehicle->SetTaken(false);
		TestFalse(TEXT("given back, its brake is a brake again"), bool(Movement.bReverseAsBrake));
		Vehicle->SetDriveInputs(FDreamCityDriveInputs());
		TestEqual(TEXT("and it is not steered"), Movement.GetSteeringInput(), 0.0f);

		// Told to be something else, and wrecked.
		Vehicle->SetDriveInputs(Turning);
		Vehicle->SetTrafficMode(EDreamCityVehicleMode::Kinematic, FVector::ZeroVector);
		TestEqual(TEXT("moved along, it is not steered"), Movement.GetSteeringInput(), 0.0f);
		Vehicle->SetDriveInputs(Turning);
		TestEqual(TEXT("nor by what it is given meanwhile"), Movement.GetSteeringInput(), 0.0f);
		Vehicle->SetTrafficMode(EDreamCityVehicleMode::Physics, FVector::ZeroVector);
		Vehicle->SetDriveInputs(Turning);
		Vehicle->Wreck(Vehicle->GetActorLocation(), 0.0f);
		TestTrue(TEXT("wrecked, it is not steered"), Vehicle->IsWrecked() && Movement.GetSteeringInput() == 0.0f);
		return true;
	}
}

#endif // WITH_DEV_AUTOMATION_TESTS
