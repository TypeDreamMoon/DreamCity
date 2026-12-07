// Copyright DreamMoon. All Rights Reserved.

// What the vehicle tool makes of the test car Tools/Blender/DreamCityTestCar.py made, imported from the plugin's
// Tests/Vehicles as the project imports an FBX but for a physics asset of its own (DreamCity::Vehicles; Traffic.md, From a
// vehicle's mesh): its physics asset, its body in two boxes and a box a part, each part held to the body at its hinge and
// opening as it would; a wheel class an axle, as large as its wheels, the front's steering; a Chaos vehicle Blueprint on
// them; its paint an instance of its own in the colour its FBX brought, a livery's picture over it where told, its lamps one
// too, its extra lamps in the colour given; a far mesh of its slots, cut to as few triangles as asked but every lamp; the car driven along a way and wrecked into
// a wall, coming apart, its front bumper and its hood loose; every body and joint of its physics asset as recorded. The test
// van the same script makes: its doors at its back, hinged at their outer edges, opening back and coming loose when it backs
// into a wall, its front held. And a car made wrongly on purpose, told each thing wrong, nothing made of it; and the size
// checks on shapes made for them, which tell a wrong unit and leave a vehicle's kind to its design.

#include "ChaosVehicleWheel.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DreamCityChaosVehicle.h"
#include "DreamCityDriving.h"
#include "DreamCityVehicleLook.h"
#include "Engine/Blueprint.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Interfaces/IPluginManager.h"
#include "Engine/Texture.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/PhysicsConstraintTemplate.h"
#include "PhysicsEngine/SkeletalBodySetup.h"
#include "StaticMeshResources.h"
#include "UObject/Package.h"
#include "Vehicles/DreamCityVehicleImport.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityVehicleImportTests
{
	using namespace DreamCity::Vehicles;

	constexpr float Frame = 1.0f / 60.0f;

	/** The test car, or the one made wrongly, imported into Folder and made what the traffic needs. */
	struct FCar
	{
		USkeletalMesh* Mesh = nullptr;
		/** Whatever physics asset the mesh came in with, before the tool gave it its own. */
		UPhysicsAsset* CameWith = nullptr;
		FShape Shape;
		FMade Made;
		TArray<FDreamCityDiagnostic> Diagnostics;
		bool bMade = false;
	};

	FCar MakeCar(FAutomationTestBase& Test, const TCHAR* File, const FString& Folder, FOptions Options = FOptions())
	{
		FCar Car;
		const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("DreamCity"));
		const FString Fbx = Plugin ? FPaths::ConvertRelativePathToFull(FPaths::Combine(Plugin->GetBaseDir(), TEXT("Tests/Vehicles"), File)) : FString();
		if (!Test.TestTrue(FString::Printf(TEXT("the car at %s"), *Fbx), FPaths::FileExists(Fbx)))
		{
			return Car;
		}
		TArray<UObject*> Imported;
		Car.Mesh = Import(Fbx, Folder, Imported, Car.Diagnostics);
		if (!Test.TestNotNull(TEXT("it comes in a skeletal mesh"), Car.Mesh))
		{
			return Car;
		}
		Car.CameWith = Car.Mesh->GetPhysicsAsset();
		Options.bSave = false;
		TArray<FDreamCityDiagnostic> Reading;
		Read(*Car.Mesh, Car.Shape, Reading);
		Car.bMade = Make(*Car.Mesh, Options, Car.Made, Car.Diagnostics);
		return Car;
	}

	FString Said(const TArray<FDreamCityDiagnostic>& Diagnostics)
	{
		FString Out;
		for (const FDreamCityDiagnostic& Diagnostic : Diagnostics)
		{
			Out += TEXT("\n  ") + Diagnostic.ToString();
		}
		return Out.IsEmpty() ? FString(TEXT(" nothing")) : Out;
	}

	bool Has(const TArray<FDreamCityDiagnostic>& Diagnostics, const TCHAR* Code, const EDreamCityDiagnosticSeverity Severity, const TCHAR* Naming = nullptr)
	{
		return Diagnostics.ContainsByPredicate([&](const FDreamCityDiagnostic& Diagnostic)
		{
			return Diagnostic.Code == Code && Diagnostic.Severity == Severity && (!Naming || Diagnostic.Message.Contains(Naming));
		});
	}

	/** Where a bone stands on the car, its bones placed and not turned. */
	FVector BoneAt(const USkeletalMesh& Mesh, const FName Bone)
	{
		FVector At = FVector::ZeroVector;
		for (int32 Each = Mesh.GetRefSkeleton().FindBoneIndex(Bone); Each != INDEX_NONE; Each = Mesh.GetRefSkeleton().GetParentIndex(Each))
		{
			At += Mesh.GetRefSkeleton().GetRefBonePose()[Each].GetLocation();
		}
		return At;
	}

	/** A body's boxes where they stand on the car: each box's middle from its bone, which is placed and not turned. */
	TArray<FBox> BoxesOf(const UPhysicsAsset& Asset, const USkeletalMesh& Mesh, const FName Bone)
	{
		TArray<FBox> Boxes;
		const int32 Index = Asset.FindBodyIndex(Bone);
		if (Index == INDEX_NONE || Mesh.GetRefSkeleton().FindBoneIndex(Bone) == INDEX_NONE)
		{
			return Boxes;
		}
		const FVector At = BoneAt(Mesh, Bone);
		for (const FKBoxElem& Box : Asset.SkeletalBodySetups[Index]->AggGeom.BoxElems)
		{
			const FVector Half(Box.X * 0.5, Box.Y * 0.5, Box.Z * 0.5);
			Boxes.Add(FBox(At + Box.Center - Half, At + Box.Center + Half));
		}
		return Boxes;
	}

	bool Near(const FBox& Box, const FVector& Min, const FVector& Max)
	{
		return Box.Min.Equals(Min, 0.6) && Box.Max.Equals(Max, 0.6);
	}

	/** A shape for the size checks alone, cm: on the ground, Length by Width by Height, two axles Span apart of wheels Radius in radius. */
	FShape ShapeOf(const double Length, const double Width, const double Height, const double Radius, const double Span)
	{
		FShape Shape;
		Shape.Name = TEXT("Sized");
		Shape.Bounds = FBox(FVector(-Length * 0.5, -Width * 0.5, 0.0), FVector(Length * 0.5, Width * 0.5, Height));
		Shape.Axles = { Span * 0.5, -Span * 0.5 };
		const TCHAR* const Bones[] = { TEXT("wheel_fl"), TEXT("wheel_fr"), TEXT("wheel_rl"), TEXT("wheel_rr") };
		for (int32 Index = 0; Index < 4; ++Index)
		{
			FWheel& Wheel = Shape.Wheels.AddDefaulted_GetRef();
			Wheel.Bone = Bones[Index];
			Wheel.Axle = Index / 2;
			Wheel.bLeft = Index % 2 == 0;
			Wheel.Radius = Radius;
			Wheel.Width = Radius * 0.6;
			Wheel.Center = FVector(Shape.Axles[Wheel.Axle], (Wheel.bLeft ? -0.4 : 0.4) * Width, Radius);
		}
		return Shape;
	}

	/** What the size checks say of Shape, of Class if set. */
	TArray<FDreamCityDiagnostic> SizeSaid(const FShape& Shape, const TOptional<EVehicleClass>& Class = {})
	{
		TArray<FDreamCityDiagnostic> Diagnostics;
		CheckSize(Shape, Class, Diagnostics, nullptr);
		return Diagnostics;
	}

	/** Whether a joint's part is loose, its joint broken; false for a part it has no joint of. */
	bool IsLoose(const USkeletalMeshComponent& Body, const FName Part)
	{
		for (const FConstraintInstance* Joint : Body.Constraints)
		{
			if (Joint && Joint->GetChildBoneName() == Part)
			{
				return Joint->IsTerminated();
			}
		}
		return false;
	}

	const TCHAR* MotionOf(const int32 Motion)
	{
		return Motion == ACM_Free ? TEXT("free") : Motion == ACM_Limited ? TEXT("limited") : TEXT("locked");
	}

	/** A number to a hundredth, written so: a zero always 0.00, never -0.00. */
	FString Num(const double Value)
	{
		return FString::Printf(TEXT("%.2f"), FMath::RoundToDouble(Value * 100.0) / 100.0 + 0.0);
	}

	FString FrameOf(const FTransform& RefFrame)
	{
		const FVector At = RefFrame.GetLocation();
		const FRotator Turned = RefFrame.Rotator();
		return FString::Printf(TEXT("at (%s, %s, %s) turned (%s, %s, %s)"), *Num(At.X), *Num(At.Y), *Num(At.Z), *Num(Turned.Pitch), *Num(Turned.Yaw), *Num(Turned.Roll));
	}

	/**
	 * A physics asset written out whole, a line a body and a line a joint, in its own order: each body's bone, mass and boxes,
	 * each box's middle from its bone and its size; each joint's bones, its two frames, and how far it moves and turns each way;
	 * and how many pairs of its bodies collide with none of the other.
	 */
	TArray<FString> Written(const UPhysicsAsset& Asset)
	{
		TArray<FString> Lines;
		for (const USkeletalBodySetup* Body : Asset.SkeletalBodySetups)
		{
			FString Line = FString::Printf(TEXT("body %s: %s kg%s"), *Body->BoneName.ToString(), *Num(Body->DefaultInstance.GetMassOverride()),
				Body->DefaultInstance.bOverrideMass ? TEXT("") : TEXT(" (not set)"));
			for (const FKBoxElem& Box : Body->AggGeom.BoxElems)
			{
				Line += FString::Printf(TEXT("; box at (%s, %s, %s) %s x %s x %s"), *Num(Box.Center.X), *Num(Box.Center.Y), *Num(Box.Center.Z), *Num(Box.X), *Num(Box.Y), *Num(Box.Z));
			}
			Lines.Add(Line);
		}
		for (const UPhysicsConstraintTemplate* Template : Asset.ConstraintSetup)
		{
			const FConstraintInstance& Joint = Template->DefaultInstance;
			Lines.Add(FString::Printf(TEXT("joint %s, %s to %s: frame 1 %s, frame 2 %s; moving %s %s %s; swing 1 %s %s, swing 2 %s %s, twist %s %s"),
				*Joint.JointName.ToString(), *Joint.ConstraintBone1.ToString(), *Joint.ConstraintBone2.ToString(), *FrameOf(Joint.GetRefFrame(EConstraintFrame::Frame1)),
				*FrameOf(Joint.GetRefFrame(EConstraintFrame::Frame2)), MotionOf(Joint.GetLinearXMotion()), MotionOf(Joint.GetLinearYMotion()), MotionOf(Joint.GetLinearZMotion()),
				MotionOf(Joint.GetAngularSwing1Motion()), *Num(Joint.GetAngularSwing1Limit()), MotionOf(Joint.GetAngularSwing2Motion()), *Num(Joint.GetAngularSwing2Limit()),
				MotionOf(Joint.GetAngularTwistMotion()), *Num(Joint.GetAngularTwistLimit())));
		}
		Lines.Add(FString::Printf(TEXT("pairs colliding with none of the other: %d"), Asset.CollisionDisableTable.Num()));
		return Lines;
	}

	/**
	 * A game world whose physics scene steps, begun play, with a floor 400 m square, its top at Z = 0; each tick moving the
	 * engine's frame counter on as a game's frame does. As DreamCityTests' physics world, which the editor's tests cannot reach.
	 */
	class FDrivingWorld
	{
	public:
		FDrivingWorld()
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

		~FDrivingWorld()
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

		void Tick(const float DeltaSeconds)
		{
			World->Tick(LEVELTICK_All, DeltaSeconds);
			++GFrameCounter;
		}

	private:
		UWorld* World = nullptr;
		uint64 FrameCounter = 0;
	};

	/** Drives a vehicle east along y = 0 at Target, cm/s, as the traffic drives one, for Ticks frames or until Until says;
	 *  the furthest it strayed from the way after the first three seconds. */
	double DriveEast(FDrivingWorld& World, ADreamCityChaosVehicle& Vehicle, const double Target, const int32 Ticks, TFunctionRef<bool()> Until)
	{
		FDreamCityDriverSettings Settings;
		Settings.WheelBase = Vehicle.GetTrafficWheelBase();
		FDreamCityPID Speed;
		Speed.Proportional = 0.003;
		Speed.Integral = 0.001;
		double Worst = 0.0;
		for (int32 Tick = 0; Tick < Ticks && !Until(); ++Tick)
		{
			const FTransform Now = Vehicle.GetActorTransform();
			TArray<FVector> Ahead;
			for (double X = FMath::CeilToDouble(Now.GetLocation().X / 100.0) * 100.0 + 100.0; X < 19000.0; X += 100.0)
			{
				Ahead.Add(FVector(X, 0.0, 0.0));
			}
			Vehicle.SetDriveInputs(DreamCity::Traffic::Drive(Now, Vehicle.GetMesh()->GetPhysicsLinearVelocity(), Ahead, Target, Settings, Speed, Frame));
			World.Tick(Frame);
			Worst = Tick > 180 ? FMath::Max(Worst, FMath::Abs(Vehicle.GetActorLocation().Y)) : Worst;
		}
		return Worst;
	}
}

namespace DreamCityVehicleImportTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVehicleToolPhysicsTest, "DreamCity.Editor.Vehicles.ATestCarsPhysicsAssetIsItsBodyAndItsPartsHeldAtTheirHinges",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityVehicleToolPhysicsTest::RunTest(const FString& Parameters)
{
	const FCar Car = MakeCar(*this, TEXT("SK_Veh_TestCar.fbx"), TEXT("/Temp/DreamCityVehicleTool/Physics"));
	if (!Car.Mesh)
	{
		return false;
	}
	TestTrue(FString::Printf(TEXT("the test car is made as the standard says: said%s"), *Said(Car.Diagnostics)), Car.bMade && Car.Diagnostics.IsEmpty());
	TestNull(TEXT("it came in with no physics asset of the importer's"), Car.CameWith);
	const UPhysicsAsset* Physics = Car.Made.Physics;
	if (!TestNotNull(TEXT("its physics asset"), Physics))
	{
		return false;
	}
	TestTrue(TEXT("the mesh's own, PA_Veh_TestCar"), Car.Mesh->GetPhysicsAsset() == Physics && Physics->GetName() == TEXT("PA_Veh_TestCar"));

	// A body for the body and each of its eight parts; none for a wheel, which the vehicle's movement turns.
	TArray<FString> Bodies;
	for (const USkeletalBodySetup* Body : Physics->SkeletalBodySetups)
	{
		Bodies.Add(Body->BoneName.ToString());
	}
	Bodies.Sort();
	TestEqual(TEXT("a body for the body and each part, none for a wheel"), FString::Join(Bodies, TEXT(" ")),
		FString(TEXT("body bumper_f bumper_r door_fl door_fr door_rl door_rr hood trunk")));

	// The body below its windows' foot, 95 cm, from its wheels' middles, 33, over its shell and its lamps; and above it, over its
	// glass, roof and the sign on its roof. The test car's numbers, as its script makes it.
	const TArray<FBox> Body = BoxesOf(*Physics, *Car.Mesh, TEXT("body"));
	TestTrue(FString::Printf(TEXT("its body two boxes: %s"), *FString::JoinBy(Body, TEXT(" "), [](const FBox& Box) { return Box.ToString(); })), Body.Num() == 2
		&& Near(Body[0], FVector(-215.0, -85.0, 33.0), FVector(215.0, 85.0, 95.0)) && Near(Body[1], FVector(-110.0, -80.0, 95.0), FVector(90.0, 80.0, 157.0)));
	const TArray<FBox> Door = BoxesOf(*Physics, *Car.Mesh, TEXT("door_fl"));
	TestTrue(TEXT("its front left door a box over it, on the car's left, -Y"), Door.Num() == 1 && Near(Door[0], FVector(5.0, -90.0, 40.0), FVector(75.0, -85.3, 95.0)));
	const TArray<FBox> Hood = BoxesOf(*Physics, *Car.Mesh, TEXT("hood"));
	TestTrue(TEXT("its hood a box over it"), Hood.Num() == 1 && Near(Hood[0], FVector(95.0, -80.0, 95.3), FVector(205.0, 80.0, 100.0)));
	TestEqual(TEXT("the car collides with none of itself: every pair of its bodies"), Physics->CollisionDisableTable.Num(), 9 * 8 / 2);

	// Each part held to the body where its bone is, at its hinge, moving with it: a door turning about Z, the hood and the trunk
	// lid about Y, as far as each opens; a bumper not at all.
	TestEqual(TEXT("a joint a part"), Physics->ConstraintSetup.Num(), 8);
	for (const UPhysicsConstraintTemplate* Template : Physics->ConstraintSetup)
	{
		const FConstraintInstance& Joint = Template->DefaultInstance;
		const FString Part = Joint.ConstraintBone1.ToString();
		const int32 Bone = Car.Mesh->GetRefSkeleton().FindBoneIndex(Joint.ConstraintBone1);
		const FVector Hinge = Bone == INDEX_NONE ? FVector(MAX_dbl) : Car.Mesh->GetRefSkeleton().GetRefBonePose()[Bone].GetLocation();
		TestTrue(FString::Printf(TEXT("%s held to the body at its hinge"), *Part), Joint.ConstraintBone2 == TEXT("body") && Joint.GetRefFrame(EConstraintFrame::Frame1).GetLocation().IsNearlyZero()
			&& Joint.GetRefFrame(EConstraintFrame::Frame2).GetLocation().Equals(Hinge, 0.5));
		TestTrue(FString::Printf(TEXT("%s moving with it"), *Part), Joint.GetLinearXMotion() == LCM_Locked && Joint.GetLinearYMotion() == LCM_Locked && Joint.GetLinearZMotion() == LCM_Locked);
		const bool bDoor = Part.StartsWith(TEXT("door_"));
		const bool bLid = Part == TEXT("hood") || Part == TEXT("trunk");
		TestTrue(FString::Printf(TEXT("%s turning only as it opens"), *Part), Joint.GetAngularTwistMotion() == ACM_Locked
			&& Joint.GetAngularSwing1Motion() == (bDoor ? ACM_Limited : ACM_Locked) && Joint.GetAngularSwing2Motion() == (bLid ? ACM_Limited : ACM_Locked));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVehicleToolBlueprintTest, "DreamCity.Editor.Vehicles.ATestCarsWheelsAndBlueprintAreMeasuredFromIt",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityVehicleToolBlueprintTest::RunTest(const FString& Parameters)
{
	const FCar Car = MakeCar(*this, TEXT("SK_Veh_TestCar.fbx"), TEXT("/Temp/DreamCityVehicleTool/Blueprint"));
	if (!Car.Mesh || !TestTrue(TEXT("made"), Car.bMade) || !TestEqual(TEXT("a wheel class an axle"), Car.Made.Wheels.Num(), 2))
	{
		return false;
	}
	// Its wheels as large as the test car's, 33 cm and 22 cm wide; the front's steering 35 degrees, the rear's driven and braked by hand.
	const UChaosVehicleWheel* Front = Car.Made.Wheels[0] ? Cast<UChaosVehicleWheel>(Car.Made.Wheels[0]->GeneratedClass->GetDefaultObject()) : nullptr;
	const UChaosVehicleWheel* Rear = Car.Made.Wheels[1] ? Cast<UChaosVehicleWheel>(Car.Made.Wheels[1]->GeneratedClass->GetDefaultObject()) : nullptr;
	if (!TestNotNull(TEXT("a front wheel"), Front) || !TestNotNull(TEXT("a rear wheel"), Rear))
	{
		return false;
	}
	TestTrue(FString::Printf(TEXT("its wheels measured: %.1f and %.1f in radius, %.1f and %.1f wide"), Front->WheelRadius, Rear->WheelRadius, Front->WheelWidth, Rear->WheelWidth),
		FMath::IsNearlyEqual(Front->WheelRadius, 33.0f, 0.5f) && FMath::IsNearlyEqual(Rear->WheelRadius, 33.0f, 0.5f)
		&& FMath::IsNearlyEqual(Front->WheelWidth, 22.0f, 0.5f) && FMath::IsNearlyEqual(Rear->WheelWidth, 22.0f, 0.5f));
	TestTrue(TEXT("the front steering, 35 degrees, not driven"), Front->bAffectedBySteering && Front->MaxSteerAngle == 35.0f && !Front->bAffectedByEngine && !Front->bAffectedByHandbrake);
	TestTrue(TEXT("the rear driven and braked by hand, not steering"), !Rear->bAffectedBySteering && Rear->bAffectedByEngine && Rear->bAffectedByHandbrake);
	// A wheel made of its class now, in the session that made it -- as a vehicle makes its wheels as it begins -- is as its
	// class was set, not as the engine's wheel comes.
	const UChaosVehicleWheel* Made = NewObject<UChaosVehicleWheel>(GetTransientPackage(), Front->GetClass());
	TestTrue(FString::Printf(TEXT("a wheel made of it as it was set: %.1f in radius, steering %.0f degrees"), Made->WheelRadius, Made->MaxSteerAngle),
		Made->WheelRadius == Front->WheelRadius && Made->MaxSteerAngle == 35.0f);

	// The Blueprint: the traffic's Chaos vehicle on its mesh, its panels, its wheels by their bones; between its axles 2.8 m.
	const UBlueprint* Blueprint = Car.Made.Vehicle;
	const ADreamCityChaosVehicle* Vehicle = Blueprint ? Cast<ADreamCityChaosVehicle>(Blueprint->GeneratedClass->GetDefaultObject()) : nullptr;
	const UChaosWheeledVehicleMovementComponent* Movement = Vehicle ? Cast<UChaosWheeledVehicleMovementComponent>(Vehicle->GetVehicleMovementComponent()) : nullptr;
	if (!TestNotNull(TEXT("a Chaos vehicle Blueprint"), Movement))
	{
		return false;
	}
	TestTrue(TEXT("BP_Veh_TestCar on the car, its panels its physics asset"), Blueprint->GetName() == TEXT("BP_Veh_TestCar") && Vehicle->GetMesh()->GetSkeletalMeshAsset() == Car.Mesh
		&& Vehicle->Panels == Car.Made.Physics);
	TestTrue(FString::Printf(TEXT("between its axles %.1f"), Vehicle->WheelBase), FMath::IsNearlyEqual(Vehicle->WheelBase, 280.0f, 0.5f));
	FString Wheels;
	for (const FChaosWheelSetup& Setup : Movement->WheelSetups)
	{
		Wheels += FString::Printf(TEXT("%s %s; "), *Setup.BoneName.ToString(), Setup.WheelClass == Car.Made.Wheels[0]->GeneratedClass ? TEXT("front")
			: Setup.WheelClass == Car.Made.Wheels[1]->GeneratedClass ? TEXT("rear") : TEXT("none"));
	}
	TestEqual(TEXT("its wheels by their bones"), Wheels, FString(TEXT("wheel_fl front; wheel_fr front; wheel_rl rear; wheel_rr rear; ")));
	TestTrue(TEXT("a car's 1500 kg, its rear wheels driven, an engine"), Movement->Mass == 1500.0f && Movement->DifferentialSetup.DifferentialType == EVehicleDifferential::RearWheelDrive
		&& Movement->EngineSetup.MaxTorque > 0.0f && Movement->EngineSetup.TorqueCurve.GetRichCurveConst()->GetNumKeys() == 3);

	// Its Paint, Lamps and Glass slots the traffic's masters, each of its other slots its own; its kind, as a traffic's
	// Vehicles takes it, its far mesh and its Blueprint.
	const UMaterial* Paint = LoadObject<UMaterial>(nullptr, *(FString(DreamCity::Traffic::VehiclePaintMasterPath) + TEXT(".M_DreamCityVehiclePaint")));
	const UMaterial* Lamps = LoadObject<UMaterial>(nullptr, *(FString(DreamCity::Traffic::VehicleLampsMasterPath) + TEXT(".M_DreamCityVehicleLamps")));
	const UMaterial* Glass = LoadObject<UMaterial>(nullptr, *(FString(DreamCity::Traffic::VehicleGlassMasterPath) + TEXT(".M_DreamCityVehicleGlass")));
	bool bMasters = Paint && Lamps;
	bool bGlass = false;
	bool bOwn = true;
	for (const FSkeletalMaterial& Material : Car.Mesh->GetMaterials())
	{
		const UMaterial* Base = Material.MaterialInterface ? Material.MaterialInterface->GetBaseMaterial() : nullptr;
		bMasters &= Material.MaterialSlotName == TEXT("Paint") ? Base == Paint : Material.MaterialSlotName == TEXT("Lamps") ? Base == Lamps : true;
		bGlass |= Glass && Material.MaterialSlotName == TEXT("Glass") && Base == Glass;
		bOwn &= Material.MaterialSlotName == TEXT("Paint") || Material.MaterialSlotName == TEXT("Lamps") || Material.MaterialSlotName == TEXT("Glass")
			|| (Material.MaterialInterface && !Material.MaterialInterface->GetPathName().StartsWith(TEXT("/DreamCity/")));
	}
	TestTrue(TEXT("its Paint and Lamps slots the traffic's masters"), bMasters);
	TestTrue(TEXT("its Glass slot the traffic's near glass"), bGlass);
	TestTrue(TEXT("each of its other slots its own, Interior among them"), bOwn);
	TestTrue(TEXT("told its Glass slot was given the near glass"), Car.Made.Lines.Contains(TEXT("Glass slot: given M_DreamCityVehicleGlass")));
	TestTrue(FString::Printf(TEXT("its kind, to paste: %s"), *Car.Made.Kind), Car.Made.Far && Car.Made.Kind.Contains(Car.Made.Far->GetPathName())
		&& Car.Made.Kind.Contains(Blueprint->GeneratedClass->GetPathName()) && !Car.Made.Kind.Contains(TEXT("Role=")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVehicleToolPaintTest, "DreamCity.Editor.Vehicles.ATestCarsPaintIsItsOwnColourAndItsLiveryWhereGiven",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityVehicleToolPaintTest::RunTest(const FString& Parameters)
{
	namespace Traffic = DreamCity::Traffic;
	FCar Car = MakeCar(*this, TEXT("SK_Veh_TestCar.fbx"), TEXT("/Temp/DreamCityVehicleTool/Paint"));
	const UMaterial* Master = LoadObject<UMaterial>(nullptr, *(FString(Traffic::VehiclePaintMasterPath) + TEXT(".M_DreamCityVehiclePaint")));
	UMaterialInstanceConstant* Paint = Car.Made.Paint;
	if (!Car.Mesh || !TestTrue(TEXT("made"), Car.bMade) || !TestNotNull(TEXT("the paint master"), Master) || !TestNotNull(TEXT("its paint"), Paint))
	{
		return false;
	}
	const auto SlotOf = [](const USkeletalMesh& Mesh) -> UMaterialInterface*
	{
		const FSkeletalMaterial* Slot = Mesh.GetMaterials().FindByPredicate([](const FSkeletalMaterial& Each) { return Each.MaterialSlotName == TEXT("Paint"); });
		return Slot ? Slot->MaterialInterface.Get() : nullptr;
	};
	const auto FarSlotOf = [](const UStaticMesh* Far) -> UMaterialInterface*
	{
		const FStaticMaterial* Slot = Far ? Far->GetStaticMaterials().FindByPredicate([](const FStaticMaterial& Each) { return Each.MaterialSlotName == TEXT("Paint"); }) : nullptr;
		return Slot ? Slot->MaterialInterface.Get() : nullptr;
	};
	const auto ColourOf = [](const UMaterialInstanceConstant& Instance)
	{
		FLinearColor Colour(FLinearColor::Black);
		Instance.GetVectorParameterValue(FHashedMaterialParameterInfo(Traffic::BodyColourName), Colour);
		return Colour;
	};
	const auto LiveryOf = [](const UMaterialInstanceConstant& Instance, UTexture*& OutPicture)
	{
		bool bOn = false;
		FGuid Id;
		Instance.GetStaticSwitchParameterValue(FHashedMaterialParameterInfo(Traffic::LiveryName), bOn, Id);
		OutPicture = nullptr;
		Instance.GetTextureParameterValue(FHashedMaterialParameterInfo(Traffic::LiveryTextureName), OutPicture);
		return bOn;
	};

	// Its Paint slot an instance of the paint master of its own, near and far, in the colour its Paint material has as the
	// FBX brought it -- Blender's own grey, 0.8, the test car's script giving its materials their colours in the viewport
	// alone, not the master's 0.5; no livery over it, and its kind left to be painted as Auto says.
	const FLinearColor Made(0.8f, 0.8f, 0.8f);
	TestTrue(FString::Printf(TEXT("MI_Veh_TestCar_Paint, of the paint master: %s"), *Paint->GetPathName()), Paint->GetName() == TEXT("MI_Veh_TestCar_Paint")
		&& Paint->Parent == Master && Paint->GetPathName().StartsWith(TEXT("/Temp/DreamCityVehicleTool/Paint/")));
	TestTrue(TEXT("on its Paint slot, near and far"), SlotOf(*Car.Mesh) == Paint && FarSlotOf(Car.Made.Far) == Paint);
	TestTrue(FString::Printf(TEXT("its own colour, as made: %s"), *ColourOf(*Paint).ToString()), ColourOf(*Paint).Equals(Made, 0.005f));
	UTexture* Picture = nullptr;
	TestFalse(TEXT("no livery over it"), LiveryOf(*Paint, Picture));
	TestFalse(FString::Printf(TEXT("its kind painted as Auto says: %s"), *Car.Made.Kind), Car.Made.Kind.Contains(TEXT("Paint=")));
	TestFalse(TEXT("its colour found"), Has(Car.Diagnostics, Codes::NoOwnColour, EDreamCityDiagnosticSeverity::Warning));
	TestTrue(TEXT("told so"), Car.Made.Lines.Contains(TEXT("Paint slot: given MI_Veh_TestCar_Paint, its own colour (0.800, 0.800, 0.800) from Paint")));

	// Made again, as -Mesh makes it, in its livery and a picture laid over it: the same instance, its colour as it was -- read
	// from the Paint material the import left beside it -- the picture on, and its kind in its livery.
	UTexture* Given = LoadObject<UTexture>(nullptr, TEXT("/Engine/EngineResources/Black.Black"));
	FOptions Livery;
	Livery.bSave = false;
	Livery.bLivery = true;
	Livery.LiveryTexture = Given;
	FMade Again;
	TArray<FDreamCityDiagnostic> Told;
	TestTrue(TEXT("made again"), Given && Make(*Car.Mesh, Livery, Again, Told));
	TestTrue(TEXT("the same instance on its slot, near and far"), Again.Paint == Paint && SlotOf(*Car.Mesh) == Paint && FarSlotOf(Again.Far) == Paint);
	TestTrue(FString::Printf(TEXT("its colour as it was: %s"), *ColourOf(*Paint).ToString()), ColourOf(*Paint).Equals(Made, 0.005f));
	TestTrue(TEXT("the picture over it"), LiveryOf(*Paint, Picture) && Picture == Given);
	TestTrue(FString::Printf(TEXT("its kind in its livery: %s"), *Again.Kind), Again.Kind.Contains(TEXT("Paint=Livery")));
	TestTrue(TEXT("told its livery"), Again.Lines.ContainsByPredicate([](const FString& Line) { return Line.StartsWith(TEXT("Paint slot: given MI_Veh_TestCar_Paint")) && Line.EndsWith(TEXT(", its livery Black")); }));

	// Made again as it was first: no picture, as it is told each time.
	FOptions Plain;
	Plain.bSave = false;
	TestTrue(TEXT("made as first"), Make(*Car.Mesh, Plain, Again, Told));
	TestFalse(TEXT("no picture over it again"), LiveryOf(*Paint, Picture));
	TestTrue(FString::Printf(TEXT("its picture the master's again: %s"), Picture ? *Picture->GetName() : TEXT("none")), Picture != Given);

	// Its Paint slot given a material with no colour to read: told so, and drawn in the master's grey.
	UMaterialInterface* Bare = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/EngineMaterials/DefaultMaterial.DefaultMaterial"));
	for (FSkeletalMaterial& Slot : Car.Mesh->GetMaterials())
	{
		if (Slot.MaterialSlotName == TEXT("Paint"))
		{
			Slot.MaterialInterface = Bare;
		}
	}
	Told.Reset();
	TestTrue(TEXT("made with no colour of its own"), Bare && Make(*Car.Mesh, Plain, Again, Told));
	TestTrue(FString::Printf(TEXT("told it has none:%s"), *Said(Told)), Has(Told, Codes::NoOwnColour, EDreamCityDiagnosticSeverity::Warning, TEXT("DefaultMaterial")));
	TestTrue(FString::Printf(TEXT("the master's grey: %s"), *ColourOf(*Paint).ToString()), SlotOf(*Car.Mesh) == Paint && ColourOf(*Paint).Equals(FLinearColor(0.5f, 0.5f, 0.5f), 0.001f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVehicleToolLampsTest, "DreamCity.Editor.Vehicles.ATestCarsExtraLampsShineTheColourItIsGiven",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityVehicleToolLampsTest::RunTest(const FString& Parameters)
{
	namespace Traffic = DreamCity::Traffic;
	// A colour as -ExtraColour takes it: R,G,B, each a whole number 0 to 255, sRGB, made linear; anything else not.
	FLinearColor Cyan;
	TestTrue(TEXT("119,246,236 read, made linear"), ColourOf(TEXT("119,246,236"), Cyan) && Cyan.Equals(FLinearColor::FromSRGBColor(FColor(119, 246, 236)), 1.0e-6f));
	FLinearColor Wrong;
	bool bWrong = false;
	for (const TCHAR* Text : { TEXT("119,246"), TEXT("119,246,236,1"), TEXT("256,0,0"), TEXT("-1,0,0"), TEXT("0.5,0,0"), TEXT("a,b,c"), TEXT("1,,2"), TEXT("") })
	{
		bWrong |= ColourOf(Text, Wrong);
	}
	TestFalse(TEXT("two numbers, four, past 255, below 0, a fraction, words or none, not read"), bWrong);

	// Its Lamps slot an instance of the lamps master of its own, near and far: unsaid, its extra lamps white; made again with a
	// colour, the same instance in it.
	FCar Car = MakeCar(*this, TEXT("SK_Veh_TestCar.fbx"), TEXT("/Temp/DreamCityVehicleTool/Lamps"));
	const UMaterial* Master = LoadObject<UMaterial>(nullptr, *(FString(Traffic::VehicleLampsMasterPath) + TEXT(".M_DreamCityVehicleLamps")));
	UMaterialInstanceConstant* Lamps = Car.Made.Lamps;
	if (!Car.Mesh || !TestTrue(TEXT("made"), Car.bMade) || !TestNotNull(TEXT("its lamps"), Lamps))
	{
		return false;
	}
	const auto ExtraOf = [](const UMaterialInstanceConstant& Instance)
	{
		FLinearColor Colour(FLinearColor::Black);
		Instance.GetVectorParameterValue(FHashedMaterialParameterInfo(Traffic::ExtraColourName), Colour);
		return Colour;
	};
	const FSkeletalMaterial* Near = Car.Mesh->GetMaterials().FindByPredicate([](const FSkeletalMaterial& Each) { return Each.MaterialSlotName == TEXT("Lamps"); });
	const FStaticMaterial* Far = Car.Made.Far ? Car.Made.Far->GetStaticMaterials().FindByPredicate([](const FStaticMaterial& Each) { return Each.MaterialSlotName == TEXT("Lamps"); }) : nullptr;
	TestTrue(FString::Printf(TEXT("MI_Veh_TestCar_Lamps, of the lamps master, near and far: %s"), *Lamps->GetPathName()), Lamps->GetName() == TEXT("MI_Veh_TestCar_Lamps")
		&& Master && Lamps->Parent == Master && Near && Near->MaterialInterface == Lamps && Far && Far->MaterialInterface == Lamps);
	TestTrue(FString::Printf(TEXT("unsaid, its extra lamps white: %s"), *ExtraOf(*Lamps).ToString()), ExtraOf(*Lamps).Equals(FLinearColor::White, 1.0e-6f));
	TestTrue(TEXT("told so"), Car.Made.Lines.Contains(TEXT("Lamps slot: given MI_Veh_TestCar_Lamps, its extra lamps (255, 255, 255)")));
	FOptions Coloured;
	Coloured.bSave = false;
	Coloured.ExtraColour = Cyan;
	FMade Again;
	TArray<FDreamCityDiagnostic> Told;
	TestTrue(TEXT("made again"), Make(*Car.Mesh, Coloured, Again, Told));
	TestTrue(FString::Printf(TEXT("the same instance, its extra lamps the colour given: %s"), *ExtraOf(*Lamps).ToString()), Again.Lamps == Lamps
		&& ExtraOf(*Lamps).Equals(Cyan, 1.0e-6f));
	TestTrue(TEXT("told so"), Again.Lines.Contains(TEXT("Lamps slot: given MI_Veh_TestCar_Lamps, its extra lamps (119, 246, 236)")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVehicleToolFarTest, "DreamCity.Editor.Vehicles.ATestCarsFarMeshKeepsItsSlotsAndEveryLamp",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityVehicleToolFarTest::RunTest(const FString& Parameters)
{
	namespace Traffic = DreamCity::Traffic;
	// As it was made, every triangle of it; then cut to fewer triangles than it has, its lamps' kept every one.
	FOptions Cut;
	Cut.FarTriangles = 400;
	for (const FOptions& Options : { FOptions(), Cut })
	{
		const bool bCut = Options.FarTriangles < FOptions().FarTriangles;
		const FCar Car = MakeCar(*this, TEXT("SK_Veh_TestCar.fbx"), bCut ? TEXT("/Temp/DreamCityVehicleTool/FarCut") : TEXT("/Temp/DreamCityVehicleTool/Far"), Options);
		const UStaticMesh* Far = Car.Made.Far;
		if (!Car.Mesh || !TestNotNull(TEXT("its far mesh"), Far) || !TestTrue(TEXT("built"), Far->GetRenderData() && Far->GetRenderData()->LODResources.Num() > 0))
		{
			return false;
		}
		const TCHAR* Which = bCut ? TEXT("cut") : TEXT("whole");
		const FStaticMeshLODResources& Lod = Far->GetRenderData()->LODResources[0];
		TestTrue(FString::Printf(TEXT("%s: SM_Veh_TestCar, not Nanite"), Which), Far->GetName() == TEXT("SM_Veh_TestCar") && !Far->GetNaniteSettings().bEnabled);
		if (bCut)
		{
			TestTrue(FString::Printf(TEXT("cut to at most %d triangles of %d: %d"), Options.FarTriangles, Car.Shape.Triangles, Lod.GetNumTriangles()),
				Lod.GetNumTriangles() <= Options.FarTriangles + 1 && Car.Shape.Triangles > Options.FarTriangles);
		}
		else
		{
			TestEqual(TEXT("whole: every triangle of the car"), Lod.GetNumTriangles(), Car.Shape.Triangles);
		}

		// Its slots the car's, by name and in order; each section on its slot.
		TArray<FString> Slots;
		for (const FStaticMaterial& Material : Far->GetStaticMaterials())
		{
			Slots.Add(Material.MaterialSlotName.ToString());
		}
		TArray<FString> Wanted;
		for (const FSkeletalMaterial& Material : Car.Mesh->GetMaterials())
		{
			Wanted.Add(Material.MaterialSlotName.ToString());
		}
		TestEqual(FString::Printf(TEXT("%s: its slots the car's, in order"), Which), FString::Join(Slots, TEXT(" ")), FString::Join(Wanted, TEXT(" ")));
		// Drawn in the traffic's masters, a kind of it left to itself carries the traffic's look far off; its glass the far
		// glass, opaque, in place of the near pane the car itself is drawn with.
		TestTrue(FString::Printf(TEXT("%s: its materials read the traffic's look"), Which), DreamCity::Traffic::ReadsVehicleLook(*Far));
		const UMaterial* FarGlass = LoadObject<UMaterial>(nullptr, *(FString(Traffic::VehicleGlassFarMasterPath) + TEXT(".M_DreamCityVehicleGlassFar")));
		const FStaticMaterial* GlassSlot = Far->GetStaticMaterials().FindByPredicate([](const FStaticMaterial& Slot) { return Slot.MaterialSlotName == TEXT("Glass"); });
		TestTrue(FString::Printf(TEXT("%s: its Glass slot the far glass, opaque"), Which), FarGlass && GlassSlot && GlassSlot->MaterialInterface == FarGlass
			&& FarGlass->GetBlendMode() == BLEND_Opaque);
		TestTrue(FString::Printf(TEXT("%s: its bounds the car's, on the ground: %s"), Which, *Far->GetBoundingBox().ToString()),
			Far->GetBoundingBox().Min.Equals(Car.Shape.Bounds.Min, 1.0) && Far->GetBoundingBox().Max.Equals(Car.Shape.Bounds.Max, 1.0));

		// Its lamps, every one of them: as many triangles as the car's, every band the car's, each red its band's middle.
		int32 LampTriangles = 0;
		uint32 Bands = 0;
		int32 Furthest = 0;
		for (const FStaticMeshSection& Section : Lod.Sections)
		{
			if (!Far->GetStaticMaterials().IsValidIndex(Section.MaterialIndex) || Far->GetStaticMaterials()[Section.MaterialIndex].MaterialSlotName != TEXT("Lamps"))
			{
				continue;
			}
			LampTriangles += Section.NumTriangles;
			for (uint32 Index = Section.FirstIndex; Index < Section.FirstIndex + Section.NumTriangles * 3; ++Index)
			{
				const FColor Colour = Lod.VertexBuffers.ColorVertexBuffer.VertexColor(Lod.IndexBuffer.GetIndex(Index));
				const int32 Band = Traffic::LampBandOf(Colour.R);
				Bands |= 1u << Band;
				Furthest = FMath::Max(Furthest, FMath::Abs(Colour.R - (16 + 32 * Band)) + Colour.G + Colour.B);
			}
		}
		TestEqual(FString::Printf(TEXT("%s: its lamps' triangles every one"), Which), LampTriangles, Car.Shape.LampTriangles);
		TestEqual(FString::Printf(TEXT("%s: its lamps every band"), Which), Bands, 0xFFu);
		TestEqual(FString::Printf(TEXT("%s: each red its band's middle, green and blue 0"), Which), Furthest, 0);

		// Every slot it draws with streamed at a size: its texel density above zero, a slot whose coordinates meet at a point
		// given the others'.
		TArray<FString> Flat;
		for (const FStaticMeshSection& Section : Lod.Sections)
		{
			const FStaticMaterial* Slot = Far->GetStaticMaterials().IsValidIndex(Section.MaterialIndex) ? &Far->GetStaticMaterials()[Section.MaterialIndex] : nullptr;
			if (Section.NumTriangles > 0 && Lod.GetNumTexCoords() > 0 && !(Slot && Slot->UVChannelData.bInitialized && Slot->UVChannelData.LocalUVDensities[0] > 0.0f))
			{
				Flat.AddUnique(Slot ? Slot->MaterialSlotName.ToString() : FString::FromInt(Section.MaterialIndex));
			}
		}
		TestTrue(FString::Printf(TEXT("%s: every slot drawn of a texel density: none of %s"), Which, *FString::Join(Flat, TEXT(", "))), Flat.IsEmpty());
		if (!bCut && Far->GetStaticMaterials().Num() > 1)
		{
			// One made flat again, as coordinates at a point leave it: given the mean of the others', and kept so.
			UStaticMesh& Made = *Car.Made.Far;
			FMeshUVChannelInfo& First = Made.GetStaticMaterials()[0].UVChannelData;
			First.bOverrideDensities = false;
			First.LocalUVDensities[0] = 0.0f;
			double Others = 0.0;
			for (int32 Index = 1; Index < Made.GetStaticMaterials().Num(); ++Index)
			{
				Others += Made.GetStaticMaterials()[Index].UVChannelData.LocalUVDensities[0] / (Made.GetStaticMaterials().Num() - 1);
			}
			TestEqual(TEXT("whole: one slot flat, given one"), DreamCity::Vehicles::FillZeroDensities(Made), 1);
			TestTrue(FString::Printf(TEXT("whole: the others' mean, %.1f: %.1f"), Others, First.LocalUVDensities[0]),
				FMath::IsNearlyEqual(First.LocalUVDensities[0], static_cast<float>(Others), 0.01f) && First.bOverrideDensities);
			TestEqual(TEXT("whole: none flat now, none given"), DreamCity::Vehicles::FillZeroDensities(Made), 0);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVehicleToolDriveTest, "DreamCity.Editor.Vehicles.ATestCarMadeSoIsDrivenAndComesApart",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityVehicleToolDriveTest::RunTest(const FString& Parameters)
{
	const FCar Car = MakeCar(*this, TEXT("SK_Veh_TestCar.fbx"), TEXT("/Temp/DreamCityVehicleTool/Drive"));
	if (!Car.Mesh || !TestTrue(TEXT("made"), Car.bMade && Car.Made.Vehicle))
	{
		return false;
	}
	FDrivingWorld World;
	// A little over the floor, to settle on its wheels.
	FActorSpawnParameters Spawning;
	Spawning.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ADreamCityChaosVehicle* Vehicle = World.Get().SpawnActor<ADreamCityChaosVehicle>(Car.Made.Vehicle->GeneratedClass, FTransform(FVector(-10000.0, 0.0, 40.0)), Spawning);
	if (!TestNotNull(TEXT("its Blueprint spawned"), Vehicle))
	{
		return false;
	}
	USkeletalMeshComponent* Body = Vehicle->GetMesh();
	TestTrue(TEXT("made of its panels, it is one body of them all"), Vehicle->GetWhole() && Body->Bodies.Num() == 1);

	// Driven east at 10 m/s by the traffic's driver, it goes along its way, whole, on its wheels.
	Vehicle->SetTrafficMode(EDreamCityVehicleMode::Physics, FVector::ZeroVector);
	const double Worst = DriveEast(World, *Vehicle, 1000.0, 60 * 8, [] { return false; });
	TestTrue(FString::Printf(TEXT("driven, it goes along its way: to %.1f m, %.0f cm off at most"), Vehicle->GetActorLocation().X / 100.0, Worst),
		Vehicle->GetActorLocation().X > -10000.0 + 3000.0 && Worst < 200.0);
	TestTrue(TEXT("on its wheels, whole"), Vehicle->GetActorUpVector().Z > 0.9 && !Vehicle->IsWrecked() && Body->Bodies.Num() == 1);

	// Into a wall 40 m on, as fast as it goes: wrecked, a body each part and the body, those it hit with loose.
	AStaticMeshActor* Wall = World.Get().SpawnActor<AStaticMeshActor>(FVector(Vehicle->GetActorLocation().X + 4000.0, 0.0, 200.0), FRotator::ZeroRotator);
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
	TestEqual(TEXT("a body each part and the body"), Body->Bodies.Num(), 9);
	TestTrue(FString::Printf(TEXT("those it hit with loose: %d of %d"), Loose, Body->Constraints.Num()), Loose > 0 && Loose < Body->Constraints.Num());
	// Those it hit, however far their hinges are from where: its front bumper, and its hood, hinged at the windscreen.
	TestTrue(TEXT("its front bumper loose"), IsLoose(*Body, TEXT("bumper_f")));
	TestTrue(TEXT("and its hood, hinged at the windscreen"), IsLoose(*Body, TEXT("hood")));
	TestFalse(TEXT("its trunk, at the back, held"), IsLoose(*Body, TEXT("trunk")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVehicleToolLoadTest, "DreamCity.Editor.Vehicles.AHeavyVehicleStandsAsHighOnItsWheelsAsACar",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityVehicleToolLoadTest::RunTest(const FString& Parameters)
{
	// The test car made as a car, 1500 kg, and as heavy as a loaded van, 6000 kg: each wheel of the heavy one carrying four
	// times the load, its spring four times as stiff and its brakes four times as strong.
	const FCar Light = MakeCar(*this, TEXT("SK_Veh_TestCar.fbx"), TEXT("/Temp/DreamCityVehicleTool/Light"));
	FOptions Heavier;
	Heavier.Mass = 6000.0f;
	const FCar Heavy = MakeCar(*this, TEXT("SK_Veh_TestCar.fbx"), TEXT("/Temp/DreamCityVehicleTool/Heavy"), Heavier);
	if (!Light.Mesh || !Heavy.Mesh || !TestTrue(TEXT("both made"), Light.bMade && Heavy.bMade && Light.Made.Vehicle && Heavy.Made.Vehicle))
	{
		return false;
	}
	const UChaosVehicleWheel* LightWheel = Cast<UChaosVehicleWheel>(Light.Made.Wheels[0]->GeneratedClass->GetDefaultObject());
	const UChaosVehicleWheel* HeavyWheel = Cast<UChaosVehicleWheel>(Heavy.Made.Wheels[0]->GeneratedClass->GetDefaultObject());
	TestTrue(FString::Printf(TEXT("a car's wheel a car's: spring %.0f, brake %.0f"), LightWheel->SpringRate, LightWheel->MaxBrakeTorque),
		LightWheel->SpringRate == GetDefault<UChaosVehicleWheel>()->SpringRate && LightWheel->MaxBrakeTorque == GetDefault<UChaosVehicleWheel>()->MaxBrakeTorque);
	TestTrue(FString::Printf(TEXT("the heavy one's four times: spring %.0f, preload %.0f, brake %.0f"), HeavyWheel->SpringRate, HeavyWheel->SpringPreload, HeavyWheel->MaxBrakeTorque),
		FMath::IsNearlyEqual(HeavyWheel->SpringRate, LightWheel->SpringRate * 4.0f) && FMath::IsNearlyEqual(HeavyWheel->SpringPreload, LightWheel->SpringPreload * 4.0f)
		&& FMath::IsNearlyEqual(HeavyWheel->MaxBrakeTorque, LightWheel->MaxBrakeTorque * 4.0f));

	// Stood side by side, braked, and left to settle on their wheels: the heavy one as high as the car.
	FDrivingWorld World;
	FActorSpawnParameters Spawning;
	Spawning.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ADreamCityChaosVehicle* Car = World.Get().SpawnActor<ADreamCityChaosVehicle>(Light.Made.Vehicle->GeneratedClass, FTransform(FVector(-2000.0, 0.0, 40.0)), Spawning);
	ADreamCityChaosVehicle* Van = World.Get().SpawnActor<ADreamCityChaosVehicle>(Heavy.Made.Vehicle->GeneratedClass, FTransform(FVector(2000.0, 0.0, 40.0)), Spawning);
	if (!TestNotNull(TEXT("the car spawned"), Car) || !TestNotNull(TEXT("the heavy one spawned"), Van))
	{
		return false;
	}
	FDreamCityDriveInputs Hold;
	Hold.Brake = 1.0f;
	Hold.bHandbrake = true;
	for (ADreamCityChaosVehicle* Each : { Car, Van })
	{
		Each->SetTrafficMode(EDreamCityVehicleMode::Physics, FVector::ZeroVector);
	}
	for (int32 Tick = 0; Tick < 60 * 4; ++Tick)
	{
		Car->SetDriveInputs(Hold);
		Van->SetDriveInputs(Hold);
		World.Tick(Frame);
	}
	const double CarZ = Car->GetActorLocation().Z;
	const double VanZ = Van->GetActorLocation().Z;
	TestTrue(FString::Printf(TEXT("standing, the heavy one as high on its wheels as the car: %.1f cm and %.1f cm"), VanZ, CarZ), FMath::Abs(VanZ - CarZ) < 2.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVehicleToolRecordTest, "DreamCity.Editor.Vehicles.ATestCarsBodiesAndJointsAreEachAsRecorded",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityVehicleToolRecordTest::RunTest(const FString& Parameters)
{
	// The test car's physics asset, every body and every joint of it, as recorded: what a van needs of the tool -- doors at its
	// back among them -- changes nothing it makes of a car.
	static const TCHAR* const Recorded[] = {
		TEXT("body body: 1275.00 kg; box at (0.00, 0.00, 4.00) 430.00 x 170.00 x 62.00; box at (-10.00, 0.00, 66.00) 200.00 x 160.00 x 62.00"),
		TEXT("body door_fl: 10.21 kg; box at (-35.00, 2.35, -7.50) 70.00 x 4.70 x 55.00"),
		TEXT("body door_fr: 10.21 kg; box at (-35.00, -2.35, -7.50) 70.00 x 4.70 x 55.00"),
		TEXT("body door_rl: 10.94 kg; box at (-12.50, 2.35, -7.50) 75.00 x 4.70 x 55.00"),
		TEXT("body door_rr: 10.94 kg; box at (-12.50, -2.35, -7.50) 75.00 x 4.70 x 55.00"),
		TEXT("body hood: 46.68 kg; box at (55.00, 0.00, -2.35) 110.00 x 160.00 x 4.70"),
		TEXT("body trunk: 38.19 kg; box at (-45.00, 0.00, -2.35) 90.00 x 160.00 x 4.70"),
		TEXT("body bumper_f: 48.91 kg; box at (5.15, 0.00, 0.50) 19.70 x 176.00 x 25.00"),
		TEXT("body bumper_r: 48.91 kg; box at (-5.15, 0.00, 0.50) 19.70 x 176.00 x 25.00"),
		TEXT("joint door_fl, door_fl to body: frame 1 at (0.00, 0.00, 0.00) turned (0.00, 0.00, 0.00), frame 2 at (75.00, -90.00, 15.00) turned (0.00, 35.00, 0.00); moving locked locked locked; swing 1 limited 35.00, swing 2 locked 0.00, twist locked 0.00"),
		TEXT("joint door_fr, door_fr to body: frame 1 at (0.00, 0.00, 0.00) turned (0.00, 0.00, 0.00), frame 2 at (75.00, 90.00, 15.00) turned (0.00, -35.00, 0.00); moving locked locked locked; swing 1 limited 35.00, swing 2 locked 0.00, twist locked 0.00"),
		TEXT("joint door_rl, door_rl to body: frame 1 at (0.00, 0.00, 0.00) turned (0.00, 0.00, 0.00), frame 2 at (-25.00, -90.00, 15.00) turned (0.00, 35.00, 0.00); moving locked locked locked; swing 1 limited 35.00, swing 2 locked 0.00, twist locked 0.00"),
		TEXT("joint door_rr, door_rr to body: frame 1 at (0.00, 0.00, 0.00) turned (0.00, 0.00, 0.00), frame 2 at (-25.00, 90.00, 15.00) turned (0.00, -35.00, 0.00); moving locked locked locked; swing 1 limited 35.00, swing 2 locked 0.00, twist locked 0.00"),
		TEXT("joint hood, hood to body: frame 1 at (0.00, 0.00, 0.00) turned (0.00, 0.00, 0.00), frame 2 at (95.00, 0.00, 40.00) turned (30.00, 0.00, 0.00); moving locked locked locked; swing 1 locked 0.00, swing 2 limited 30.00, twist locked 0.00"),
		TEXT("joint trunk, trunk to body: frame 1 at (0.00, 0.00, 0.00) turned (0.00, 0.00, 0.00), frame 2 at (-115.00, 0.00, 40.00) turned (-40.00, 0.00, 0.00); moving locked locked locked; swing 1 locked 0.00, swing 2 limited 40.00, twist locked 0.00"),
		TEXT("joint bumper_f, bumper_f to body: frame 1 at (0.00, 0.00, 0.00) turned (0.00, 0.00, 0.00), frame 2 at (215.00, 0.00, -18.00) turned (0.00, 0.00, 0.00); moving locked locked locked; swing 1 locked 0.00, swing 2 locked 0.00, twist locked 0.00"),
		TEXT("joint bumper_r, bumper_r to body: frame 1 at (0.00, 0.00, 0.00) turned (0.00, 0.00, 0.00), frame 2 at (-215.00, 0.00, -18.00) turned (0.00, 0.00, 0.00); moving locked locked locked; swing 1 locked 0.00, swing 2 locked 0.00, twist locked 0.00"),
		TEXT("pairs colliding with none of the other: 36"),
	};
	const FCar Car = MakeCar(*this, TEXT("SK_Veh_TestCar.fbx"), TEXT("/Temp/DreamCityVehicleTool/Record"));
	if (!Car.Mesh || !TestNotNull(TEXT("its physics asset"), Car.Made.Physics))
	{
		return false;
	}
	const TArray<FString> Lines = Written(*Car.Made.Physics);
	TestEqual(TEXT("as many bodies and joints as recorded"), Lines.Num(), static_cast<int32>(UE_ARRAY_COUNT(Recorded)));
	for (int32 Index = 0; Index < Lines.Num(); ++Index)
	{
		TestEqual(FString::Printf(TEXT("line %d as recorded"), Index), Lines[Index], FString(Index < static_cast<int32>(UE_ARRAY_COUNT(Recorded)) ? Recorded[Index] : TEXT("(not recorded)")));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVehicleToolVanTest, "DreamCity.Editor.Vehicles.ATestVansDoorsAtItsBackOpenBackAndComeLooseWhenItBacksIntoAWall",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityVehicleToolVanTest::RunTest(const FString& Parameters)
{
	const FCar Van = MakeCar(*this, TEXT("SK_Veh_TestVan.fbx"), TEXT("/Temp/DreamCityVehicleTool/Van"));
	if (!Van.Mesh || !TestTrue(TEXT("made"), Van.bMade && Van.Made.Vehicle && Van.Made.Physics))
	{
		return false;
	}
	// Made as the standard says, the doors at its back among the bones it names.
	TestTrue(FString::Printf(TEXT("the test van is made as the standard says, each of its bones one it names: said%s"), *Said(Van.Diagnostics)), Van.Diagnostics.IsEmpty());
	const UPhysicsAsset* Physics = Van.Made.Physics;
	TArray<FString> Bodies;
	for (const USkeletalBodySetup* Body : Physics->SkeletalBodySetups)
	{
		Bodies.Add(Body->BoneName.ToString());
	}
	Bodies.Sort();
	TestEqual(TEXT("a body for the body and each of its seven parts: its cab's doors, the door to its cargo, the two at its back, its bumpers"),
		FString::Join(Bodies, TEXT(" ")), FString(TEXT("body bumper_f bumper_r door_bl door_br door_fl door_fr door_rr")));

	// Each door held at its hinge, turning about Z alone, 35 degrees either way of the middle of its way. Opened to that middle,
	// a door at its side swings out from the van, one at its back -- hinged at its outer edge -- back from it.
	int32 Doors = 0;
	for (const UPhysicsConstraintTemplate* Template : Physics->ConstraintSetup)
	{
		const FConstraintInstance& Joint = Template->DefaultInstance;
		const FString Part = Joint.ConstraintBone1.ToString();
		if (!Part.StartsWith(TEXT("door_")))
		{
			continue;
		}
		++Doors;
		TestTrue(FString::Printf(TEXT("%s turning about Z alone, 35 degrees either way of the middle of its way"), *Part), Joint.GetAngularSwing1Motion() == ACM_Limited
			&& FMath::IsNearlyEqual(Joint.GetAngularSwing1Limit(), 35.0f) && Joint.GetAngularSwing2Motion() == ACM_Locked && Joint.GetAngularTwistMotion() == ACM_Locked);
		const TArray<FBox> Box = BoxesOf(*Physics, *Van.Mesh, Joint.ConstraintBone1);
		if (!TestEqual(FString::Printf(TEXT("%s a box"), *Part), Box.Num(), 1))
		{
			continue;
		}
		const FVector Hinge = BoneAt(*Van.Mesh, Joint.ConstraintBone1);
		const FVector Shut = Box[0].GetCenter();
		const FVector Opened = Hinge + Joint.GetRefFrame(EConstraintFrame::Frame2).GetRotation().RotateVector(Shut - Hinge);
		if (Part == TEXT("door_bl") || Part == TEXT("door_br"))
		{
			TestTrue(FString::Printf(TEXT("%s, at its back, swings back: its middle from X %.1f to %.1f"), *Part, Shut.X, Opened.X), Opened.X < Shut.X - 10.0);
		}
		else
		{
			TestTrue(FString::Printf(TEXT("%s, at its side, swings out: its middle from Y %.1f to %.1f"), *Part, Shut.Y, Opened.Y), FMath::Abs(Opened.Y) > FMath::Abs(Shut.Y) + 10.0);
		}
	}
	TestEqual(TEXT("a joint each of its five doors"), Doors, 5);

	// Driven east at 10 m/s by the traffic's driver, it goes along its way, whole, on its wheels.
	FDrivingWorld World;
	FActorSpawnParameters Spawning;
	Spawning.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ADreamCityChaosVehicle* Vehicle = World.Get().SpawnActor<ADreamCityChaosVehicle>(Van.Made.Vehicle->GeneratedClass, FTransform(FVector(-10000.0, 0.0, 40.0)), Spawning);
	if (!TestNotNull(TEXT("its Blueprint spawned"), Vehicle))
	{
		return false;
	}
	USkeletalMeshComponent* Body = Vehicle->GetMesh();
	Vehicle->SetTrafficMode(EDreamCityVehicleMode::Physics, FVector::ZeroVector);
	const double Worst = DriveEast(World, *Vehicle, 1000.0, 60 * 6, [] { return false; });
	TestTrue(FString::Printf(TEXT("driven, it goes along its way: to %.1f m, %.0f cm off at most"), Vehicle->GetActorLocation().X / 100.0, Worst),
		Vehicle->GetActorLocation().X > -10000.0 + 2000.0 && Worst < 200.0);
	TestTrue(TEXT("on its wheels, whole"), Vehicle->GetActorUpVector().Z > 0.9 && !Vehicle->IsWrecked() && Body->Bodies.Num() == 1);

	// Its throttle let go, pushed back at 54 km/h into a wall 3 m behind it, as one reversing into it: wrecked, a body each part
	// and the body, a door at its back loose at least; its front, 4 m from the hit, held.
	Vehicle->SetDriveInputs(FDreamCityDriveInputs());
	const FVector Back = -Vehicle->GetActorForwardVector().GetSafeNormal2D();
	AStaticMeshActor* Wall = World.Get().SpawnActor<AStaticMeshActor>(Vehicle->GetActorLocation() + Back * (240.0 + 300.0 + 100.0) + FVector(0.0, 0.0, 200.0), Back.Rotation());
	Wall->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
	Wall->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Wall->SetActorScale3D(FVector(2.0, 20.0, 4.0));
	Body->SetAllPhysicsLinearVelocity(Back * 1500.0);
	double Struck = 0.0;
	for (int32 Tick = 0; Tick < 120 && !Vehicle->IsWrecked(); ++Tick)
	{
		Struck = FMath::Max(Struck, Body->GetPhysicsLinearVelocity() | Back);
		World.Tick(Frame);
	}
	for (int32 Tick = 0; Tick < 30; ++Tick)
	{
		World.Tick(Frame);
	}
	int32 Loose = 0;
	for (const FConstraintInstance* Joint : Body->Constraints)
	{
		Loose += Joint && Joint->IsTerminated() ? 1 : 0;
	}
	TArray<FString> LooseParts;
	for (const FConstraintInstance* Joint : Body->Constraints)
	{
		if (Joint && Joint->IsTerminated())
		{
			LooseParts.Add(Joint->GetChildBoneName().ToString());
		}
	}
	AddInfo(FString::Printf(TEXT("backed into the wall at %.1f m/s; loose: %s"), Struck / 100.0, *FString::Join(LooseParts, TEXT(", "))));
	TestTrue(FString::Printf(TEXT("backed into a wall at %.1f m/s, it is wrecked"), Struck / 100.0), Vehicle->IsWrecked());
	TestEqual(TEXT("a body each part and the body"), Body->Bodies.Num(), 8);
	TestTrue(FString::Printf(TEXT("those it hit with loose: %d of %d"), Loose, Body->Constraints.Num()), Loose > 0 && Loose < Body->Constraints.Num());
	TestTrue(FString::Printf(TEXT("a door at its back loose: door_bl %s, door_br %s"), IsLoose(*Body, TEXT("door_bl")) ? TEXT("loose") : TEXT("held"),
		IsLoose(*Body, TEXT("door_br")) ? TEXT("loose") : TEXT("held")), IsLoose(*Body, TEXT("door_bl")) || IsLoose(*Body, TEXT("door_br")));
	TestFalse(TEXT("its front bumper held"), IsLoose(*Body, TEXT("bumper_f")));
	TestFalse(TEXT("its cab's doors held"), IsLoose(*Body, TEXT("door_fl")) || IsLoose(*Body, TEXT("door_fr")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVehicleToolSizeTest, "DreamCity.Editor.Vehicles.ASizeIsCheckedForWhatAWrongUnitDoesNotForAKind",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityVehicleToolSizeTest::RunTest(const FString& Parameters)
{
	using Severity = EDreamCityDiagnosticSeverity;
	// Road vehicles of every kind and size, told nothing: a 3 m kei car, a family car, a 9.1 m truck, a 12 m bus.
	const FShape Kei = ShapeOf(300.0, 148.0, 160.0, 27.0, 200.0);
	const FShape Family = ShapeOf(430.0, 180.0, 185.0, 34.0, 290.0);
	const FShape Truck = ShapeOf(910.0, 250.0, 320.0, 50.0, 550.0);
	const FShape Bus = ShapeOf(1200.0, 255.0, 320.0, 50.0, 600.0);
	for (const TPair<const TCHAR*, const FShape*>& Each : { TPair<const TCHAR*, const FShape*>(TEXT("a 3 m kei car"), &Kei), TPair<const TCHAR*, const FShape*>(TEXT("a family car"), &Family),
		TPair<const TCHAR*, const FShape*>(TEXT("a 9.1 m truck"), &Truck), TPair<const TCHAR*, const FShape*>(TEXT("a 12 m bus"), &Bus) })
	{
		TestTrue(FString::Printf(TEXT("%s told nothing: said%s"), Each.Key, *Said(SizeSaid(*Each.Value))), SizeSaid(*Each.Value).IsEmpty());
	}

	// The family car made in metres, a hundred times too small, and in inches: told its units are most likely wrong, and what
	// it would be in the units it was made in; made in metres, its wheels too small as well.
	const TArray<FDreamCityDiagnostic> Metres = SizeSaid(ShapeOf(4.3, 1.8, 1.85, 0.34, 2.9));
	TestTrue(FString::Printf(TEXT("made in metres, told so, 430 long so: said%s"), *Said(Metres)), Has(Metres, Codes::OddSize, Severity::Warning, TEXT("made in metres, it would be 430 long, 180 wide and 185 high")));
	TestTrue(TEXT("and its wheels too small"), Has(Metres, Codes::OddWheel, Severity::Warning, TEXT("wheel_fl 0.3")));
	TestFalse(TEXT("but not its axles' span, which no unit changes"), Has(Metres, Codes::OddWheelBase, Severity::Warning));
	const TArray<FDreamCityDiagnostic> Inches = SizeSaid(ShapeOf(430.0 / 2.54, 180.0 / 2.54, 185.0 / 2.54, 34.0 / 2.54, 290.0 / 2.54));
	TestTrue(FString::Printf(TEXT("made in inches, told so: said%s"), *Said(Inches)), Has(Inches, Codes::OddSize, Severity::Warning, TEXT("made in inches, it would be 430 long")));

	// Its wheels or its axles' span out of a road vehicle's, whatever its size.
	TestTrue(TEXT("wheels 80 cm in radius told"), Has(SizeSaid(ShapeOf(430.0, 180.0, 185.0, 80.0, 290.0)), Codes::OddWheel, Severity::Warning, TEXT("wheel_rr 80.0")));
	TestTrue(TEXT("its axles 1 m apart on a car 4.3 m long told"), Has(SizeSaid(ShapeOf(430.0, 180.0, 185.0, 34.0, 100.0)), Codes::OddWheelBase, Severity::Warning, TEXT("0.23 of it")));

	// Said to be of a kind: of its kind's size, told nothing; of another's, only told -- no warning.
	TestTrue(TEXT("the family car as a Car told nothing"), SizeSaid(Family, EVehicleClass::Car).IsEmpty());
	TestTrue(TEXT("the kei car as a Compact told nothing"), SizeSaid(Kei, EVehicleClass::Compact).IsEmpty());
	TestTrue(TEXT("the truck as a Truck told nothing"), SizeSaid(Truck, EVehicleClass::Truck).IsEmpty());
	const TArray<FDreamCityDiagnostic> TruckAsCar = SizeSaid(Truck, EVehicleClass::Car);
	TestTrue(FString::Printf(TEXT("the truck as a Car only told it is not a car's size: said%s"), *Said(TruckAsCar)), TruckAsCar.Num() == 1
		&& Has(TruckAsCar, Codes::NotItsClass, Severity::Info, TEXT("where a Car is 400 to 520 long")));
	TestTrue(TEXT("the kei car as a Bus only told"), SizeSaid(Kei, EVehicleClass::Bus).Num() == 1 && Has(SizeSaid(Kei, EVehicleClass::Bus), Codes::NotItsClass, Severity::Info));

	// A kind by its name, its case as it may be.
	EVehicleClass Kind = EVehicleClass::Car;
	TestTrue(TEXT("van a Van"), ClassOf(TEXT("van"), Kind) && Kind == EVehicleClass::Van);
	TestFalse(TEXT("Lorry no kind"), ClassOf(TEXT("Lorry"), Kind));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVehicleToolStandingTest, "DreamCity.Editor.Vehicles.ALorrysTwoAxlesAtItsBackAreOneWhereItsOriginIsTold",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityVehicleToolStandingTest::RunTest(const FString& Parameters)
{
	using Severity = EDreamCityDiagnosticSeverity;
	const auto Standing = [](const FShape& Shape)
	{
		TArray<FDreamCityDiagnostic> Diagnostics;
		CheckStanding(Shape, 0.0, Diagnostics, nullptr);
		return Diagnostics;
	};
	// A lorry of three axles, its front one 2.8 m ahead of its origin and its two at the back 135 cm apart, their middle 2.8 m
	// behind it: its wheelbase from its front axle to the middle of the others, its origin halfway along that.
	FShape Lorry = ShapeOf(910.0, 245.0, 320.0, 48.0, 560.0);
	Lorry.Axles = { 280.0, -212.5, -347.5 };
	for (FWheel& Wheel : Lorry.Wheels)
	{
		Wheel.Center.X = Lorry.Axles[Wheel.Axle];
	}
	const FWheel Front = Lorry.Wheels[0];
	for (const bool bLeft : { true, false })
	{
		FWheel& Wheel = Lorry.Wheels.Add_GetRef(Front);
		Wheel.Axle = 2;
		Wheel.bLeft = bLeft;
		Wheel.Center = FVector(Lorry.Axles[2], (bLeft ? -0.4 : 0.4) * 245.0, 48.0);
	}
	TestEqual(TEXT("its wheelbase from its front axle to the middle of the others"), Lorry.WheelBase(), 560.0);
	TestEqual(TEXT("its middle halfway along that, where its origin is"), Lorry.Middle(), 0.0);
	TestTrue(FString::Printf(TEXT("standing on its origin so, told nothing: said%s"), *Said(Standing(Lorry))), Standing(Lorry).IsEmpty());
	// Its origin halfway between its first axle and its last instead: told where its wheelbase's middle is.
	FShape Moved = Lorry;
	for (double& Axle : Moved.Axles)
	{
		Axle += 33.75;
	}
	TestTrue(FString::Printf(TEXT("its origin between its first and last axles, told so: said%s"), *Said(Standing(Moved))),
		Has(Standing(Moved), Codes::OffGround, Severity::Warning, TEXT("wheelbase's middle at X 33.8")));
	// A car of two axles, as ever.
	const FShape Family = ShapeOf(430.0, 180.0, 185.0, 34.0, 290.0);
	TestEqual(TEXT("a car's middle between its two axles"), Family.Middle(), 0.0);
	TestTrue(TEXT("a car on its origin told nothing"), Standing(Family).IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVehicleToolKindTest, "DreamCity.Editor.Vehicles.ALorrySaidToBeATruckIsHeavyButNoBus",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityVehicleToolKindTest::RunTest(const FString& Parameters)
{
	const FShape Lorry = ShapeOf(910.0, 245.0, 320.0, 48.0, 560.0);
	const FShape Van = ShapeOf(570.0, 200.0, 265.0, 38.0, 370.0);
	const auto Kind = [](const FShape& Shape, const TOptional<EVehicleClass> Class, const TOptional<EDreamCityVehicleRole> Role = {}, const float Mass = 0.0f)
	{
		FOptions Options;
		Options.Class = Class;
		Options.Role = Role;
		Options.Mass = Mass;
		return KindOfSize(Shape, Options);
	};
	// Of no kind said, its size says: longer than 9 m, a bus, heavy; a van a car.
	const FKindOfSize Long = Kind(Lorry, {});
	TestTrue(FString::Printf(TEXT("9.1 m long, no kind said: a bus of 12000 kg, %s"), *Long.Size), Long.Role == EDreamCityVehicleRole::Bus && Long.Mass == 12000.0f);
	TestTrue(TEXT("a 5.7 m van, no kind said: a car of 1500 kg"), Kind(Van, {}).Role == EDreamCityVehicleRole::Car && Kind(Van, {}).Mass == 1500.0f);
	// Said to be a Truck, the lorry is as heavy, but a car of the traffic: no bus to run the city's lines.
	const FKindOfSize Truck = Kind(Lorry, EVehicleClass::Truck);
	TestTrue(FString::Printf(TEXT("a Truck a car of the traffic, 12000 kg: %s, %.0f kg%s"), *Truck.Size, Truck.Mass, *Truck.MassOf),
		Truck.Role == EDreamCityVehicleRole::Car && Truck.Mass == 12000.0f && Truck.Size.Contains(TEXT("a truck")) && Truck.MassOf == TEXT(", a truck's"));
	// Said to be a Bus, a bus whatever its length; a Van, a car.
	TestTrue(TEXT("a 5.7 m Bus a bus"), Kind(Van, EVehicleClass::Bus).Role == EDreamCityVehicleRole::Bus && Kind(Van, EVehicleClass::Bus).Mass == 12000.0f);
	TestTrue(TEXT("a Van a car of 1500 kg"), Kind(Van, EVehicleClass::Van).Role == EDreamCityVehicleRole::Car && Kind(Van, EVehicleClass::Van).Mass == 1500.0f);
	// Its role and mass given are as given, whatever its kind.
	const FKindOfSize Given = Kind(Lorry, EVehicleClass::Truck, EDreamCityVehicleRole::Bus, 9000.0f);
	TestTrue(TEXT("its role and mass given kept"), Given.Role == EDreamCityVehicleRole::Bus && Given.Mass == 9000.0f && Given.MassOf.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVehicleToolBadCarTest, "DreamCity.Editor.Vehicles.ABadCarIsToldWhatIsWrongAndNothingIsMade",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityVehicleToolBadCarTest::RunTest(const FString& Parameters)
{
	// The test car made wrongly: its front left wheel's bone named Wheel_FL, one of its front bumper's vertices half on the body.
	const FString Folder = TEXT("/Temp/DreamCityVehicleTool/Bad");
	const FCar Car = MakeCar(*this, TEXT("SK_Veh_BadCar.fbx"), Folder);
	if (!Car.Mesh)
	{
		return false;
	}
	TestFalse(TEXT("not made"), Car.bMade);
	TestTrue(FString::Printf(TEXT("told its wheels are not on two axles, a left and a right on each: said%s"), *Said(Car.Diagnostics)),
		Has(Car.Diagnostics, Codes::MissingBone, EDreamCityDiagnosticSeverity::Error));
	TestTrue(TEXT("told a vertex is on two bones, the bumper's and the body's"), Has(Car.Diagnostics, Codes::SharedVertex, EDreamCityDiagnosticSeverity::Error, TEXT("bumper_f")));
	TestTrue(TEXT("and that Wheel_FL is no bone the standard names"), Has(Car.Diagnostics, Codes::UnknownBone, EDreamCityDiagnosticSeverity::Warning, TEXT("Wheel_FL")));
	bool bNothing = Car.Mesh->GetPhysicsAsset() == nullptr;
	for (const TCHAR* Name : { TEXT("PA_Veh_BadCar"), TEXT("BP_Veh_BadCar"), TEXT("SM_Veh_BadCar"), TEXT("CVW_Veh_BadCar_Front"), TEXT("CVW_Veh_BadCar_Rear") })
	{
		bNothing &= FindPackage(nullptr, *(Folder / Name)) == nullptr;
	}
	TestTrue(TEXT("nothing made of it, nor its mesh given a physics asset"), bNothing);
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
