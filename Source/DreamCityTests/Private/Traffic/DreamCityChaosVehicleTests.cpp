// Copyright DreamMoon. All Rights Reserved.

// A wheeled vehicle of the engine's as the traffic's, driven by the traffic's driver with no controller: City Sample's car,
// where the project has it, goes along its way on its wheels and stays on it, its wheels drawn turning and steering as
// they do; held, it stands, and backs on its brake only once a player has taken it; moved along kinematically it does not
// fall; put away it is hidden and collides with nothing. Made of its own panels, it is driven whole, one body; into a wall
// it is wrecked, its panels bodies of their own, those it hit with loose, its look -- its paint, its lights -- kept on all
// of them; put away, it is whole again. Asked to make its physics again while the physics step may be running -- told what
// to be, wrecked, mended, destroyed -- it says so, and before or after the step it says nothing.

#include "AnimationRuntime.h"
#include "ChaosVehicleWheel.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Curves/CurveFloat.h"
#include "DreamCityChaosVehicle.h"
#include "DreamCityDriving.h"
#include "DreamCityVehicleLook.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "PhysicsEngine/ConstraintInstance.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Misc/AutomationTest.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/SkeletalBodySetup.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityChaosVehicleTests
{
	constexpr float Frame = 1.0f / 60.0f;
	const TCHAR* const Car = TEXT("/Game/Vehicle/vehCar_vehicle02");

	template <typename T>
	T* Load(const FString& Path)
	{
		return LoadObject<T>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
	}

	/**
	 * A physics asset of one box on the root bone, over the wheels: City Sample's own makes every panel a body of its own, for
	 * cars that crumple, which is no vehicle's body to drive.
	 */
	UPhysicsAsset* OneBox(const FBox& Over)
	{
		UPhysicsAsset* Asset = NewObject<UPhysicsAsset>(GetTransientPackage(), NAME_None, RF_Transient);
		USkeletalBodySetup* Body = NewObject<USkeletalBodySetup>(Asset, NAME_None, RF_Transient);
		Body->BoneName = TEXT("root");
		Body->PhysicsType = PhysType_Default;
		Body->CollisionTraceFlag = CTF_UseSimpleAsComplex;
		FKBoxElem Box(Over.GetSize().X, Over.GetSize().Y, Over.GetSize().Z);
		Box.Center = Over.GetCenter();
		Body->AggGeom.BoxElems.Add(Box);
		Asset->SkeletalBodySetups.Add(Body);
		Asset->UpdateBodySetupIndexMap();
		Asset->UpdateBoundsBodiesArray();
		return Asset;
	}

	/** City Sample's second car with one box for its body -- or, bPanels, its own panels -- its wheels and engine as its
	 *  Blueprint has them: null where the project does not have it. */
	ADreamCityChaosVehicle* CitySampleCar(UWorld& World, const FTransform& Where, const bool bPanels = false)
	{
		const FString Base = Car;
		USkeletalMesh* Skeleton = Load<USkeletalMesh>(Base + TEXT("/Mesh/SKM_vehCar_vehicle02.SKM_vehCar_vehicle02"));
		USkeletalMesh* Look = Load<USkeletalMesh>(Base + TEXT("/Mesh/SKM_Exterior_vehCar_vehicle02.SKM_Exterior_vehCar_vehicle02"));
		USkeletalMesh* Hull = Load<USkeletalMesh>(Base + TEXT("/Mesh/SKM_Collision_vehCar_vehicle02.SKM_Collision_vehCar_vehicle02"));
		UClass* Front = Load<UClass>(Base + TEXT("/Physics/CVW_Front_Wheel_vehCar_vehicle02.CVW_Front_Wheel_vehCar_vehicle02_C"));
		UClass* Rear = Load<UClass>(Base + TEXT("/Physics/CVW_Rear_Wheel_vehCar_vehicle02.CVW_Rear_Wheel_vehCar_vehicle02_C"));
		UPhysicsAsset* Panels = Load<UPhysicsAsset>(Base + TEXT("/Physics/PA_Collision_vehCar_vehicle02.PA_Collision_vehCar_vehicle02"));
		UCurveFloat* Torque = Load<UCurveFloat>(Base + TEXT("/Physics/FC_torque_curve_vehCar_vehicle02.FC_torque_curve_vehCar_vehicle02"));
		if (!Skeleton || !Hull || !Front || !Rear || !Front->IsChildOf<UChaosVehicleWheel>() || !Rear->IsChildOf<UChaosVehicleWheel>() || (bPanels && !Panels))
		{
			return nullptr;
		}
		ADreamCityChaosVehicle* Vehicle = World.SpawnActorDeferred<ADreamCityChaosVehicle>(ADreamCityChaosVehicle::StaticClass(), Where);
		// Wheels and engine first: the vehicle is set up as its mesh's body is made, when the mesh is given.
		UChaosWheeledVehicleMovementComponent* Movement = Vehicle->GetWheeledMovement();
		Movement->WheelSetups.SetNum(4);
		const TCHAR* const Bones[] = { TEXT("wheel_front_l"), TEXT("wheel_front_r"), TEXT("wheel_rear_l"), TEXT("wheel_rear_r") };
		for (int32 Wheel = 0; Wheel < 4; ++Wheel)
		{
			Movement->WheelSetups[Wheel].WheelClass = Wheel < 2 ? Front : Rear;
			Movement->WheelSetups[Wheel].BoneName = Bones[Wheel];
		}
		// An engine of its own: City Sample's torque curve comes in empty.
		(void)Torque;
		Movement->EngineSetup.TorqueCurve.ExternalCurve = nullptr;
		FRichCurve* Curve = Movement->EngineSetup.TorqueCurve.GetRichCurve();
		Curve->Reset();
		Curve->AddKey(0.0f, 0.8f);
		Curve->AddKey(2500.0f, 1.0f);
		Curve->AddKey(6000.0f, 0.8f);
		Movement->EngineSetup.MaxTorque = 500.0f;
		Movement->EngineSetup.MaxRPM = 6000.0f;
		Movement->Mass = 1500.0f;
		// The box: the car's collision hull from 40 cm above its lowest, leaving the wheels to stand it on the road.
		FBox Over = Hull->GetBounds().GetBox();
		Over.Min.Z += 40.0;
		Vehicle->GetMesh()->SetSkeletalMeshAsset(Skeleton);
		if (bPanels)
		{
			Vehicle->Panels = Panels;
			Vehicle->GetMesh()->SetPhysicsAsset(Panels, /*bForceReInit*/ true);
		}
		else
		{
			Vehicle->GetMesh()->SetPhysicsAsset(OneBox(Over), /*bForceReInit*/ true);
		}
		Vehicle->Exterior->SetSkeletalMeshAsset(Look);
		Vehicle->FinishSpawning(Where);
		// It was first set up as it registered, with no engine, which turns its engine off for good: on again, and set up
		// as it now is.
		Movement->EnableMechanicalSim(true);
		Movement->RecreatePhysicsState();
		return Vehicle;
	}
}

namespace DreamCityChaosVehicleTests
{
	/** Drives a vehicle east along y = 0 at Target, cm/s, for Ticks frames, or until Until says; the furthest it strayed from
	 *  the way after the first three seconds. */
	double DriveEast(DreamCityTests::FPhysicsWorld& World, ADreamCityChaosVehicle& Vehicle, const double Target, const int32 Ticks, TFunctionRef<bool()> Until)
	{
		TArray<FVector> Way;
		for (double X = -12000.0; X < 40000.0; X += 100.0)
		{
			Way.Add(FVector(X, 0.0, 0.0));
		}
		FDreamCityDriverSettings Settings;
		Settings.WheelBase = Vehicle.GetTrafficWheelBase();
		FDreamCityPID Speed;
		Speed.Proportional = 0.003;
		Speed.Integral = 0.001;
		double Worst = 0.0;
		for (int32 Tick = 0; Tick < Ticks && !Until(); ++Tick)
		{
			const FTransform Frame0 = Vehicle.GetActorTransform();
			TArray<FVector> Ahead;
			for (const FVector& Point : Way)
			{
				if (Point.X > Frame0.GetLocation().X)
				{
					Ahead.Add(Point);
				}
			}
			Vehicle.SetDriveInputs(DreamCity::Traffic::Drive(Frame0, Vehicle.GetMesh()->GetPhysicsLinearVelocity(), Ahead, Target, Settings, Speed, Frame));
			World.Tick(Frame);
			if (Tick > 180)
			{
				Worst = FMath::Max(Worst, FMath::Abs(Vehicle.GetActorLocation().Y));
			}
		}
		return Worst;
	}
}

namespace DreamCityChaosVehicleTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityChaosVehicleDriveTest, "DreamCity.Traffic.Chaos.AWheeledVehicleIsDrivenAlongItsWayWithNoController",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityChaosVehicleDriveTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FPhysicsWorld World(/*bPlayed*/ true);
	ADreamCityChaosVehicle* Vehicle = CitySampleCar(World.Get(), FTransform(FVector(-10000.0, 0.0, 60.0)));
	if (!Vehicle)
	{
		AddInfo(TEXT("City Sample's cars are not in this project: nothing to drive"));
		return true;
	}
	UChaosWheeledVehicleMovementComponent* Movement = Vehicle->GetWheeledMovement();

	// Moved along kinematically, it is put where it is put and does not fall.
	Vehicle->SetTrafficMode(EDreamCityVehicleMode::Kinematic, FVector::ZeroVector);
	for (int32 Tick = 0; Tick < 30; ++Tick)
	{
		Vehicle->SetActorLocation(FVector(-10000.0 + Tick * 10.0, 0.0, 60.0));
		World.Tick(Frame);
	}
	TestTrue(TEXT("moved along, it is where it is put"), Vehicle->GetActorLocation().Equals(FVector(-9710.0, 0.0, 60.0), 1.0));

	// A body, driven east along a straight way at 10 m/s by the traffic's driver.
	Vehicle->SetTrafficMode(EDreamCityVehicleMode::Physics, FVector::ZeroVector);
	const double Worst = DriveEast(World, *Vehicle, 1000.0, 60 * 12, [] { return false; });
	const FVector At = Vehicle->GetActorLocation();
	TestTrue(FString::Printf(TEXT("it drives along its way: from -100 m to %.1f m"), At.X / 100.0), At.X > -10000.0 + 5000.0);
	TestTrue(FString::Printf(TEXT("and stays on it: at most %.0f cm off"), Worst), Worst < 200.0);
	TestTrue(TEXT("on its wheels"), Vehicle->GetActorUpVector().Z > 0.9);
	TestTrue(FString::Printf(TEXT("in gear: %d"), Movement->GetCurrentGear()), Movement->GetCurrentGear() > 0);

	Vehicle->SetTrafficMode(EDreamCityVehicleMode::Stored, FVector::ZeroVector);
	TestTrue(TEXT("put away, it is hidden and collides with nothing"), Vehicle->IsHidden() && !Vehicle->GetActorEnableCollision());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityChaosVehicleHoldTest, "DreamCity.Traffic.Chaos.HeldByTheTrafficItStandsTakenItBacksAsItsOwnSettingsSay",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityChaosVehicleHoldTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FPhysicsWorld World(/*bPlayed*/ true);
	ADreamCityChaosVehicle* Vehicle = CitySampleCar(World.Get(), FTransform(FVector(-10000.0, 0.0, 60.0)));
	if (!Vehicle)
	{
		AddInfo(TEXT("City Sample's cars are not in this project: nothing to drive"));
		return true;
	}
	UChaosWheeledVehicleMovementComponent* Movement = Vehicle->GetWheeledMovement();
	// Held as the traffic holds a car, the brake on, for Ticks frames: how far it went back from the furthest it got.
	const auto Hold = [&](const int32 Ticks, double& Back)
	{
		FDreamCityDriveInputs Brake;
		Brake.Brake = 1.0f;
		double Furthest = Vehicle->GetActorLocation().X;
		Back = 0.0;
		for (int32 Tick = 0; Tick < Ticks; ++Tick)
		{
			Vehicle->SetDriveInputs(Brake);
			World.Tick(Frame);
			Furthest = FMath::Max(Furthest, Vehicle->GetActorLocation().X);
			Back = FMath::Max(Back, Furthest - Vehicle->GetActorLocation().X);
		}
	};

	// Driven east at 8 m/s, then held: it stops and stands, four seconds.
	Vehicle->SetTrafficMode(EDreamCityVehicleMode::Physics, FVector::ZeroVector);
	DriveEast(World, *Vehicle, 800.0, 60 * 4, [] { return false; });
	TestTrue(FString::Printf(TEXT("driven, it goes: %.1f m/s"), Movement->GetForwardSpeed() / 100.0), Movement->GetForwardSpeed() > 500.0f);
	// Rocking back on its springs as it stops, no more.
	double Back = 0.0;
	Hold(60 * 4, Back);
	TestTrue(FString::Printf(TEXT("held by the traffic, it stops and stands: %.0f cm back at most, going %.0f cm/s"), Back, Movement->GetForwardSpeed()),
		Back < 10.0 && FMath::Abs(Movement->GetForwardSpeed()) < 5.0f);

	// Taken by a player: the brake held at a standstill backs it, as the Chaos vehicle it is has it.
	const bool bOwn = GetDefault<UChaosWheeledVehicleMovementComponent>()->bReverseAsBrake;
	Vehicle->SetTaken(true);
	TestEqual(TEXT("taken, its brake is as its own settings say"), bool(Movement->bReverseAsBrake), bOwn);
	if (bOwn)
	{
		Hold(60 * 2, Back);
		TestTrue(FString::Printf(TEXT("and held at a standstill it backs, as a player's would: %.0f cm"), Back), Back > 50.0);
	}
	Vehicle->SetTaken(false);
	TestFalse(TEXT("given back, its brake is a brake again"), bool(Movement->bReverseAsBrake));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityChaosVehicleWheelsTest, "DreamCity.Traffic.Chaos.ItsWheelsAreDrawnAsTheyTurnAndSteer",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityChaosVehicleWheelsTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FPhysicsWorld World(/*bPlayed*/ true);
	ADreamCityChaosVehicle* Vehicle = CitySampleCar(World.Get(), FTransform(FVector(-10000.0, 0.0, 60.0)));
	if (!Vehicle)
	{
		AddInfo(TEXT("City Sample's cars are not in this project: nothing to drive"));
		return true;
	}
	UChaosWheeledVehicleMovementComponent* Movement = Vehicle->GetWheeledMovement();
	USkeletalMeshComponent* Body = Vehicle->GetMesh();
	// Its front left wheel's bone, and how it lies as the mesh was made, in the component's frame.
	const FName Wheel = Movement->WheelSetups[0].BoneName;
	const FReferenceSkeleton& Skeleton = Body->GetSkeletalMeshAsset()->GetRefSkeleton();
	const FQuat Made = FAnimationRuntime::GetComponentSpaceTransformRefPose(Skeleton, Skeleton.FindBoneIndex(Wheel)).GetRotation();
	// As Chaos has the wheel -- turned, steered -- the bone over how it was made.
	const auto Had = [&]
	{
		const UChaosVehicleWheel* Chaos = Movement->Wheels[0];
		return FQuat(FRotator(Chaos->GetRotationAngle(), Chaos->GetSteerAngle(), 0.0f)) * Made;
	};
	const auto Apart = [](const FQuat& A, const FQuat& B)
	{
		return FMath::RadiansToDegrees(A.AngularDistance(B));
	};

	// Driven ahead and to the left by the traffic's throttle and steering.
	Vehicle->SetTrafficMode(EDreamCityVehicleMode::Physics, FVector::ZeroVector);
	FDreamCityDriveInputs Turning;
	Turning.Throttle = 0.6f;
	Turning.Steering = -0.6f;
	for (int32 Tick = 0; Tick < 120; ++Tick)
	{
		Vehicle->SetDriveInputs(Turning);
		World.Tick(Frame);
	}
	// Each frame for a sixth of a second its bone drawn as the wheel was, this frame or the one before: whichever of the
	// two, the mesh or the wheels, comes first in a frame.
	double Worst = 0.0;
	double Farthest = 0.0;
	FQuat Before = Had();
	const FQuat First = Body->GetBoneQuaternion(Wheel, EBoneSpaces::ComponentSpace);
	for (int32 Tick = 0; Tick < 10; ++Tick)
	{
		Vehicle->SetDriveInputs(Turning);
		World.Tick(Frame);
		const FQuat Drawn = Body->GetBoneQuaternion(Wheel, EBoneSpaces::ComponentSpace);
		const FQuat Now = Had();
		Worst = FMath::Max(Worst, FMath::Min(Apart(Drawn, Now), Apart(Drawn, Before)));
		Farthest = FMath::Max(Farthest, Apart(Drawn, First));
		Before = Now;
	}
	const UChaosVehicleWheel* Front = Movement->Wheels[0];
	TestTrue(FString::Printf(TEXT("going at %.1f m/s, its front wheel steered %.1f degrees"), Vehicle->GetVelocity().Size() / 100.0, Front->GetSteerAngle()),
		Vehicle->GetVelocity().Size() > 200.0 && FMath::Abs(Front->GetSteerAngle()) > 10.0f);
	TestTrue(FString::Printf(TEXT("its wheel's bone drawn as the wheel is, turned and steered: %.2f degrees off at worst"), Worst), Worst < 1.5);
	TestTrue(FString::Printf(TEXT("and turning as it goes: %.0f degrees in a sixth of a second"), Farthest), Farthest > 10.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityChaosVehiclePanelsTest, "DreamCity.Traffic.Chaos.ACarOfPanelsIsDrivenWholeAndComesApartWhenWrecked",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityChaosVehiclePanelsTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FPhysicsWorld World(/*bPlayed*/ true);
	ADreamCityChaosVehicle* Vehicle = CitySampleCar(World.Get(), FTransform(FVector(-10000.0, 0.0, 60.0)), /*bPanels*/ true);
	if (!Vehicle)
	{
		AddInfo(TEXT("City Sample's cars are not in this project: nothing to drive"));
		return true;
	}
	USkeletalMeshComponent* Body = Vehicle->GetMesh();
	const int32 Panels = Vehicle->Panels->SkeletalBodySetups.Num();
	TestTrue(FString::Printf(TEXT("made of %d panels, it is one body of them all"), Panels), Vehicle->GetWhole() && Body->Bodies.Num() == 1 && Panels > 10);
	// Painted as the traffic paints it: its body and its exterior carry the look.
	DreamCity::Traffic::FDreamCityVehicleLook Look;
	Look.Paint = FLinearColor(0.6f, 0.1f, 0.1f);
	Look.Metallic = 0.5f;
	Look.Roughness = 0.3f;
	Look.Random = 0.25f;
	Look.Flags = DreamCity::Traffic::VehicleFlags::Painted | DreamCity::Traffic::VehicleFlags::FrontPosition | DreamCity::Traffic::VehicleFlags::RearPosition;
	DreamCity::Traffic::ApplyVehicleLook(*Vehicle, Look);
	const auto Carried = [Vehicle, &Look]()
	{
		const auto Carries = [&Look](const UPrimitiveComponent* Component)
		{
			return Component && DreamCity::Traffic::FDreamCityVehicleLook::FromFloats(Component->GetCustomPrimitiveData().Data) == Look;
		};
		return Carries(Vehicle->GetMesh()) && Carries(Vehicle->Exterior);
	};
	TestTrue(TEXT("its body and its exterior carry its look"), Carried());

	// Driven east at 10 m/s, it goes along its way whole.
	Vehicle->SetTrafficMode(EDreamCityVehicleMode::Physics, FVector::ZeroVector);
	const double Worst = DriveEast(World, *Vehicle, 1000.0, 60 * 8, [] { return false; });
	TestTrue(FString::Printf(TEXT("driven, it goes along its way: to %.1f m, %.0f cm off at most"), Vehicle->GetActorLocation().X / 100.0, Worst),
		Vehicle->GetActorLocation().X > -10000.0 + 3000.0 && Worst < 200.0);
	TestTrue(TEXT("and stays whole"), !Vehicle->IsWrecked() && Body->Bodies.Num() == 1);

	// Into a wall 40 m on, as fast as it goes: wrecked, its panels bodies of their own, those at its front loose.
	AStaticMeshActor* Wall = World.Get().SpawnActor<AStaticMeshActor>(FVector(Vehicle->GetActorLocation().X + 4000.0, 0.0, 200.0), FRotator::ZeroRotator);
	// Movable: a static one's mesh is not to be changed once play has begun.
	Wall->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
	Wall->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Wall->SetActorScale3D(FVector(2.0, 20.0, 4.0));
	double Struck = 0.0;
	DriveEast(World, *Vehicle, 2500.0, 60 * 10, [&]
	{
		Struck = FMath::Max(Struck, Vehicle->GetMesh()->GetPhysicsLinearVelocity().X);
		return Vehicle->IsWrecked();
	});
	for (int32 Tick = 0; Tick < 30; ++Tick)
	{
		World.Tick(Frame);
	}
	int32 Loose = 0;
	for (const FConstraintInstance* Joint : Body->Constraints)
	{
		Loose += Joint && Joint->IsTerminated() ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("into a wall at %.1f m/s, it is wrecked"), Struck / 100.0), Vehicle->IsWrecked());
	TestEqual(TEXT("its panels each a body of its own"), Body->Bodies.Num(), Panels);
	TestTrue(FString::Printf(TEXT("those it hit with loose: %d"), Loose), Loose > 0 && Loose < Body->Constraints.Num());
	TestTrue(TEXT("its look kept, its loose panels' with it: the same components"), Carried());

	// Put away, whole again.
	Vehicle->SetTrafficMode(EDreamCityVehicleMode::Stored, FVector::ZeroVector);
	Vehicle->SetTrafficMode(EDreamCityVehicleMode::Kinematic, FVector::ZeroVector);
	TestTrue(TEXT("put away, it is whole again"), !Vehicle->IsWrecked() && Body->Bodies.Num() == 1 && Body->GetPhysicsAsset() == Vehicle->GetWhole());
	TestTrue(TEXT("its look still on it"), Carried());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityChaosVehicleStepTest, "DreamCity.Traffic.Chaos.AskedToBeMadeAgainWhileThePhysicsStepMayRunItSaysSo",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityChaosVehicleStepTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FPhysicsWorld World(/*bPlayed*/ true);
	ADreamCityChaosVehicle* Vehicle = CitySampleCar(World.Get(), FTransform(FVector(-10000.0, 0.0, 60.0)), /*bPanels*/ true);
	if (!Vehicle)
	{
		AddInfo(TEXT("City Sample's cars are not in this project: nothing to drive"));
		return true;
	}
	// The world as if ticking a group, its physics scene not stepping -- nothing ticks it here, so nothing runs beside what
	// is asked: told to be a body, wrecked, mended.
	UWorld& Played = World.Get();
	const auto Ask = [&](const bool bInTick, const ETickingGroup Group, TFunctionRef<void()> What)
	{
		Played.bInTick = bInTick;
		Played.TickGroup = Group;
		What();
		Played.bInTick = false;
		Played.TickGroup = TG_PrePhysics;
	};
	const auto MadeAgain = [Vehicle]
	{
		Vehicle->SetTrafficMode(EDreamCityVehicleMode::Physics, FVector::ZeroVector);
		Vehicle->Wreck(Vehicle->GetActorLocation(), 0.0f);
		Vehicle->Mend();
	};
	// Each time it is asked as the world ticks a group beside the step, and only then: the error found other than these
	// seven times fails the test.
	AddExpectedError(TEXT("while the physics step may be running"), EAutomationExpectedErrorFlags::Contains, 7);
	// Outside the world's tick; in it before the step, and after -- once the step is done, in EndPhysics, hits are told.
	Ask(false, TG_PrePhysics, MadeAgain);
	Ask(true, TG_PrePhysics, MadeAgain);
	Ask(true, TG_EndPhysics, MadeAgain);
	Ask(true, TG_PostPhysics, MadeAgain);
	// Beside the step: three times each.
	Ask(true, TG_StartPhysics, MadeAgain);
	Ask(true, TG_DuringPhysics, MadeAgain);
	// And destroyed.
	Ask(true, TG_DuringPhysics, [Vehicle] { Vehicle->Destroy(); });
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityChaosVehicleGroundGoneTest, "DreamCity.Traffic.Chaos.TheGroundUnderItTakenAwayItIsLeftStandingOnNothingNotOnWhatWasThere",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityChaosVehicleGroundGoneTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FPhysicsWorld World(/*bPlayed*/ true);
	UWorld& Played = World.Get();
	// A slab a metre over the floor, 40 m square: what a cell's road is, gone as the cell is.
	AStaticMeshActor* Slab = Played.SpawnActor<AStaticMeshActor>(FVector(0.0, 0.0, 50.0), FRotator::ZeroRotator);
	Slab->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
	Slab->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Slab->SetActorScale3D(FVector(40.0, 40.0, 1.0));
	// Three cars on it: one moved along kinematically, one put away, one a body held still.
	ADreamCityChaosVehicle* Moved = CitySampleCar(Played, FTransform(FVector(-800.0, 0.0, 160.0)));
	ADreamCityChaosVehicle* Away = CitySampleCar(Played, FTransform(FVector(0.0, 0.0, 160.0)));
	ADreamCityChaosVehicle* Held = CitySampleCar(Played, FTransform(FVector(800.0, 0.0, 160.0)));
	if (!Moved || !Away || !Held)
	{
		AddInfo(TEXT("City Sample's cars are not in this project: nothing to stand"));
		return true;
	}
	// Each a body come to rest on the slab, its wheels on it: the slab what its suspension stands on.
	FDreamCityDriveInputs Brake;
	Brake.Brake = 1.0f;
	for (ADreamCityChaosVehicle* Vehicle : { Moved, Away, Held })
	{
		Vehicle->SetTrafficMode(EDreamCityVehicleMode::Physics, FVector::ZeroVector);
	}
	for (int32 Tick = 0; Tick < 120; ++Tick)
	{
		for (ADreamCityChaosVehicle* Vehicle : { Moved, Away, Held })
		{
			Vehicle->SetDriveInputs(Brake);
		}
		World.Tick(Frame);
	}
	TestTrue(FString::Printf(TEXT("they stand on the slab: the held one at %.0f cm"), Held->GetActorLocation().Z), FMath::Abs(Held->GetActorLocation().Z - 100.0) < 60.0);
	// No more bodies, but the one held: nothing of the engine's goes on with the other two, nor tells their suspension of
	// what is under them now.
	Moved->SetTrafficMode(EDreamCityVehicleMode::Kinematic, FVector::ZeroVector);
	Away->SetTrafficMode(EDreamCityVehicleMode::Stored, FVector::ZeroVector);
	for (int32 Tick = 0; Tick < 10; ++Tick)
	{
		Held->SetDriveInputs(Brake);
		World.Tick(Frame);
	}
	// The slab gone, as a cell streamed out is: its body taken out of the physics scene.
	Slab->Destroy();
	for (int32 Tick = 0; Tick < 60; ++Tick)
	{
		Held->SetDriveInputs(Brake);
		World.Tick(Frame);
	}
	// Still stepping, its physics never reading the slab's body that is no more.
	TestTrue(FString::Printf(TEXT("the slab gone, the held one fell to the floor: at %.0f cm"), Held->GetActorLocation().Z), Held->GetActorLocation().Z < 60.0);
	Moved->SetTrafficMode(EDreamCityVehicleMode::Physics, FVector::ZeroVector);
	Away->SetTrafficMode(EDreamCityVehicleMode::Physics, FVector::ZeroVector);
	for (int32 Tick = 0; Tick < 60; ++Tick)
	{
		World.Tick(Frame);
	}
	TestTrue(FString::Printf(TEXT("bodies again, the other two fell to the floor too: at %.0f and %.0f cm"), Moved->GetActorLocation().Z, Away->GetActorLocation().Z),
		Moved->GetActorLocation().Z < 60.0 && Away->GetActorLocation().Z < 60.0);
	return true;
}
}

#endif
