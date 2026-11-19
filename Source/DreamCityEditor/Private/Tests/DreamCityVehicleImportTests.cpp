// Copyright DreamMoon. All Rights Reserved.

// What the vehicle tool makes of the test car Tools/Blender/DreamCityTestCar.py made, imported from the plugin's
// Tests/Vehicles as the project imports an FBX but for a physics asset of its own (DreamCity::Vehicles; Traffic.md, From a
// vehicle's mesh): its physics asset, its body in two boxes and a box a part, each part held to the body at its hinge and
// opening as it would; a wheel class an axle, as large as its wheels, the front's steering; a Chaos vehicle Blueprint on
// them; a far mesh of its slots, cut to as few triangles as asked but every lamp; the car driven along a way and wrecked into
// a wall, coming apart, its front bumper and its hood loose. And a car made wrongly on purpose, told each thing wrong,
// nothing made of it.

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
#include "Materials/Material.h"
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

	/** A body's boxes where they stand on the car: each box's middle from its bone, which is placed and not turned. */
	TArray<FBox> BoxesOf(const UPhysicsAsset& Asset, const USkeletalMesh& Mesh, const FName Bone)
	{
		TArray<FBox> Boxes;
		const int32 Index = Asset.FindBodyIndex(Bone);
		const int32 BoneIndex = Mesh.GetRefSkeleton().FindBoneIndex(Bone);
		if (Index == INDEX_NONE || BoneIndex == INDEX_NONE)
		{
			return Boxes;
		}
		FVector At = FVector::ZeroVector;
		for (int32 Each = BoneIndex; Each != INDEX_NONE; Each = Mesh.GetRefSkeleton().GetParentIndex(Each))
		{
			At += Mesh.GetRefSkeleton().GetRefBonePose()[Each].GetLocation();
		}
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

using namespace DreamCityVehicleImportTests;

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

	// Its Paint and Lamps slots the traffic's masters; its kind, as a traffic's Vehicles takes it, its far mesh and its Blueprint.
	const UMaterial* Paint = LoadObject<UMaterial>(nullptr, *(FString(DreamCity::Traffic::VehiclePaintMasterPath) + TEXT(".M_DreamCityVehiclePaint")));
	const UMaterial* Lamps = LoadObject<UMaterial>(nullptr, *(FString(DreamCity::Traffic::VehicleLampsMasterPath) + TEXT(".M_DreamCityVehicleLamps")));
	bool bMasters = Paint && Lamps;
	for (const FSkeletalMaterial& Material : Car.Mesh->GetMaterials())
	{
		const UMaterial* Base = Material.MaterialInterface ? Material.MaterialInterface->GetBaseMaterial() : nullptr;
		bMasters &= Material.MaterialSlotName == TEXT("Paint") ? Base == Paint : Material.MaterialSlotName == TEXT("Lamps") ? Base == Lamps : true;
	}
	TestTrue(TEXT("its Paint and Lamps slots the traffic's masters"), bMasters);
	TestTrue(FString::Printf(TEXT("its kind, to paste: %s"), *Car.Made.Kind), Car.Made.Far && Car.Made.Kind.Contains(Car.Made.Far->GetPathName())
		&& Car.Made.Kind.Contains(Blueprint->GeneratedClass->GetPathName()) && !Car.Made.Kind.Contains(TEXT("Role=")));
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
		// Drawn in the traffic's masters, a kind of it left to itself carries the traffic's look far off.
		TestTrue(FString::Printf(TEXT("%s: its materials read the traffic's look"), Which), DreamCity::Traffic::ReadsVehicleLook(*Far));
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
	const auto IsLoose = [Body](const FName Part)
	{
		for (const FConstraintInstance* Joint : Body->Constraints)
		{
			if (Joint && Joint->GetChildBoneName() == Part)
			{
				return Joint->IsTerminated();
			}
		}
		return false;
	};
	TestTrue(TEXT("its front bumper loose"), IsLoose(TEXT("bumper_f")));
	TestTrue(TEXT("and its hood, hinged at the windscreen"), IsLoose(TEXT("hood")));
	TestFalse(TEXT("its trunk, at the back, held"), IsLoose(TEXT("trunk")));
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

#endif // WITH_DEV_AUTOMATION_TESTS
