// Copyright DreamMoon. All Rights Reserved.

#include "AssetRegistry/AssetRegistryModule.h"
#include "ChaosVehicleWheel.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "DreamCityChaosVehicle.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/SkeletalMesh.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/PhysicsConstraintTemplate.h"
#include "PhysicsEngine/SkeletalBodySetup.h"
#include "Vehicles/DreamCityVehicleImport.h"

namespace DreamCityVehicleBuildPrivate
{
	using namespace DreamCity::Vehicles;

	/** The share of a vehicle's mass its body has; its parts share the rest by their boxes' volumes. */
	constexpr float BodyShare = 0.85f;

	/** How far each part opens from shut, degrees: a door away from the car about Z, the hood and the trunk lid upward about Y; a bumper not at all. */
	constexpr float DoorOpens = 70.0f;
	constexpr float HoodOpens = 60.0f;
	constexpr float TrunkOpens = 80.0f;

	/** The asset Name in Package, of Class: the one there, or one made. */
	template <typename T>
	T* Existing(UPackage& Package, const FString& Name)
	{
		return FindObject<T>(&Package, *Name);
	}

	/** A Blueprint of Parent named Name beside Mesh: the one there, if of Parent, or one made. */
	UBlueprint* BlueprintBeside(const USkeletalMesh& Mesh, const FString& Name, UClass* Parent)
	{
		UPackage* Package = PackageBeside(Mesh, Name);
		if (UBlueprint* There = Existing<UBlueprint>(*Package, Name); There && There->ParentClass == Parent && There->GeneratedClass)
		{
			return There;
		}
		UBlueprint* Made = FKismetEditorUtilities::CreateBlueprint(Parent, Package, *Name, BPTYPE_Normal, UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass());
		if (Made)
		{
			FAssetRegistryModule::AssetCreated(Made);
		}
		return Made;
	}

	/** How many times a car's load each wheel of a vehicle of Mass, kg, on Wheels wheels carries: 1 for a car's 1500 kg on four. */
	double LoadOf(const float Mass, const int32 Wheels)
	{
		return (Mass / FMath::Max(Wheels, 1)) / (1500.0 / 4.0);
	}
}

namespace DreamCity::Vehicles
{
	UPhysicsAsset* MakePhysics(USkeletalMesh& Mesh, const FShape& Shape, const float Mass)
	{
		using namespace DreamCityVehicleBuildPrivate;
		const FString Name = TEXT("PA_Veh_") + Shape.Name;
		UPackage* Package = PackageBeside(Mesh, Name);
		UPhysicsAsset* Asset = Existing<UPhysicsAsset>(*Package, Name);
		if (!Asset)
		{
			Asset = NewObject<UPhysicsAsset>(Package, *Name, RF_Public | RF_Standalone | RF_Transactional);
			FAssetRegistryModule::AssetCreated(Asset);
		}
		Asset->PreEditChange(nullptr);
		Asset->SkeletalBodySetups.Reset();
		Asset->ConstraintSetup.Reset();
		Asset->CollisionDisableTable.Reset();

		// A body a bone, its boxes where they stand from its bone, which is placed and not turned.
		double PartsVolume = 0.0;
		for (const FPart& Part : Shape.Parts)
		{
			PartsVolume += Part.Box.GetVolume();
		}
		const auto AddBody = [Asset](const FName Bone, const FVector& BoneAt, const TArray<FBox>& Boxes, const float Kg)
		{
			USkeletalBodySetup* Body = NewObject<USkeletalBodySetup>(Asset, NAME_None, RF_Transactional);
			Body->BoneName = Bone;
			Body->PhysicsType = PhysType_Default;
			Body->CollisionTraceFlag = CTF_UseSimpleAsComplex;
			for (const FBox& Box : Boxes)
			{
				const FVector Size = Box.GetSize();
				FKBoxElem Element(FMath::Max(Size.X, 1.0), FMath::Max(Size.Y, 1.0), FMath::Max(Size.Z, 1.0));
				Element.Center = Box.GetCenter() - BoneAt;
				Body->AggGeom.BoxElems.Add(Element);
			}
			Body->DefaultInstance.SetMassOverride(Kg, true);
			return Asset->SkeletalBodySetups.Add(Body);
		};
		const float PartsMass = Shape.Parts.Num() ? Mass * (1.0f - BodyShare) : 0.0f;
		AddBody(TEXT("body"), Shape.BodyBone, Shape.Body, Mass - PartsMass);
		for (const FPart& Part : Shape.Parts)
		{
			AddBody(Part.Bone, Part.Hinge, { Part.Box }, FMath::Max(1.0f, PartsMass * static_cast<float>(Part.Box.GetVolume() / FMath::Max(PartsVolume, 1.0))));
		}
		Asset->UpdateBodySetupIndexMap();
		// The car does not collide with itself: a part held at its hinge lies against the body.
		for (int32 A = 0; A < Asset->SkeletalBodySetups.Num(); ++A)
		{
			for (int32 B = A + 1; B < Asset->SkeletalBodySetups.Num(); ++B)
			{
				Asset->DisableCollision(A, B);
			}
		}

		// Each part held to the body at its hinge, where its bone is: moving with it, turning only as it opens -- its range set
		// about its shut place by turning the body's frame half of it the way the part opens.
		for (const FPart& Part : Shape.Parts)
		{
			const FString Bone = Part.Bone.ToString();
			UPhysicsConstraintTemplate* Template = NewObject<UPhysicsConstraintTemplate>(Asset, NAME_None, RF_Transactional);
			FConstraintInstance& Joint = Template->DefaultInstance;
			Joint.JointName = Part.Bone;
			Joint.ConstraintBone1 = Part.Bone;
			Joint.ConstraintBone2 = TEXT("body");
			Joint.SetLinearXLimit(LCM_Locked, 0.0f);
			Joint.SetLinearYLimit(LCM_Locked, 0.0f);
			Joint.SetLinearZLimit(LCM_Locked, 0.0f);
			Joint.SetAngularSwing1Limit(ACM_Locked, 0.0f);
			Joint.SetAngularSwing2Limit(ACM_Locked, 0.0f);
			Joint.SetAngularTwistLimit(ACM_Locked, 0.0f);
			FRotator Half = FRotator::ZeroRotator;
			if (Bone.StartsWith(TEXT("door_")))
			{
				// A door hinged at an edge on its car's left, -Y, turns the same way about Z as any other there, its free edge
				// swinging away from the car: a door at its side, hinged at its front edge, its back edge outward; a door at its
				// back, hinged at its outer edge, its inner edge back. A door on the right turns the other way.
				const bool bLeft = Part.Hinge.Y < Shape.BodyBone.Y;
				Joint.SetAngularSwing1Limit(ACM_Limited, DoorOpens * 0.5f);
				Half.Yaw = (bLeft ? 1.0f : -1.0f) * DoorOpens * 0.5f;
			}
			else if (Bone == TEXT("hood"))
			{
				// Hinged at its back edge, its front lifts.
				Joint.SetAngularSwing2Limit(ACM_Limited, HoodOpens * 0.5f);
				Half.Pitch = HoodOpens * 0.5f;
			}
			else if (Bone == TEXT("trunk"))
			{
				// Hinged at its front edge, its back lifts.
				Joint.SetAngularSwing2Limit(ACM_Limited, TrunkOpens * 0.5f);
				Half.Pitch = -TrunkOpens * 0.5f;
			}
			Joint.SetRefFrame(EConstraintFrame::Frame1, FTransform::Identity);
			Joint.SetRefFrame(EConstraintFrame::Frame2, FTransform(Half, Part.Hinge - Shape.BodyBone));
			Template->SetDefaultProfile(Joint);
			Asset->ConstraintSetup.Add(Template);
		}
		Asset->UpdateBoundsBodiesArray();
		Asset->SetPreviewMesh(&Mesh, /*bMarkAsDirty*/ false);
		Asset->PostEditChange();
		Asset->MarkPackageDirty();
		Mesh.SetPhysicsAsset(Asset);
		Mesh.MarkPackageDirty();
		return Asset;
	}

	TArray<UBlueprint*> MakeWheels(const USkeletalMesh& Mesh, const FShape& Shape, const EDrive Drive, const float Mass)
	{
		using namespace DreamCityVehicleBuildPrivate;
		// Each wheel's spring as stiff, and its brakes as strong, as a car's wheel's are for the load it carries: a lorry stands
		// as high on its wheels as a car, and stops as soon.
		const double Load = LoadOf(Mass, Shape.Wheels.Num());
		const UChaosVehicleWheel* Car = GetDefault<UChaosVehicleWheel>();
		TArray<UBlueprint*> Wheels;
		for (int32 Axle = 0; Axle < Shape.Axles.Num(); ++Axle)
		{
			const FString Which = Axle == 0 ? TEXT("Front") : Shape.Axles.Num() == 2 ? TEXT("Rear") : FString::Printf(TEXT("Axle%d"), Axle);
			UBlueprint* Blueprint = BlueprintBeside(Mesh, FString::Printf(TEXT("CVW_Veh_%s_%s"), *Shape.Name, *Which), UChaosVehicleWheel::StaticClass());
			UChaosVehicleWheel* Wheel = Blueprint ? Cast<UChaosVehicleWheel>(Blueprint->GeneratedClass->GetDefaultObject()) : nullptr;
			if (!Wheel)
			{
				Wheels.Add(nullptr);
				continue;
			}
			// Its size the axle's wheels', measured; the front axle steers as far as the standard leaves the arches room for.
			double Radius = 0.0;
			double Width = 0.0;
			int32 Count = 0;
			for (const FWheel& Each : Shape.Wheels)
			{
				if (Each.Axle == Axle)
				{
					Radius += Each.Radius;
					Width += Each.Width;
					++Count;
				}
			}
			Wheel->Modify();
			Wheel->WheelRadius = static_cast<float>(Radius / FMath::Max(Count, 1));
			Wheel->WheelWidth = static_cast<float>(Width / FMath::Max(Count, 1));
			Wheel->bAffectedBySteering = Axle == 0;
			Wheel->MaxSteerAngle = Axle == 0 ? 35.0f : 0.0f;
			Wheel->bAffectedByHandbrake = Axle != 0;
			Wheel->bAffectedByEngine = Drive == EDrive::All || (Drive == EDrive::Front) == (Axle == 0);
			Wheel->SpringRate = static_cast<float>(Car->SpringRate * Load);
			Wheel->SpringPreload = static_cast<float>(Car->SpringPreload * Load);
			Wheel->MaxBrakeTorque = static_cast<float>(Car->MaxBrakeTorque * Load);
			Wheel->MaxHandBrakeTorque = static_cast<float>(Car->MaxHandBrakeTorque * Load);
			// Told it was changed: its class then copies what was set into each wheel made of it, as loaded again it would --
			// else a wheel made in the same session is the engine's as it comes.
			FBlueprintEditorUtils::MarkBlueprintAsModified(Blueprint);
			Wheels.Add(Blueprint);
		}
		return Wheels;
	}

	UBlueprint* MakeVehicle(USkeletalMesh& Mesh, const FShape& Shape, UPhysicsAsset& Physics, const TArray<UBlueprint*>& Wheels, const float Mass, const EDrive Drive)
	{
		using namespace DreamCityVehicleBuildPrivate;
		UBlueprint* Blueprint = BlueprintBeside(Mesh, TEXT("BP_Veh_") + Shape.Name, ADreamCityChaosVehicle::StaticClass());
		ADreamCityChaosVehicle* Vehicle = Blueprint ? Cast<ADreamCityChaosVehicle>(Blueprint->GeneratedClass->GetDefaultObject()) : nullptr;
		UChaosWheeledVehicleMovementComponent* Movement = Vehicle ? Cast<UChaosWheeledVehicleMovementComponent>(Vehicle->GetVehicleMovementComponent()) : nullptr;
		if (!Movement)
		{
			return nullptr;
		}
		Vehicle->Modify();
		Vehicle->GetMesh()->Modify();
		Movement->Modify();
		Vehicle->GetMesh()->SetSkeletalMeshAsset(&Mesh);
		Vehicle->Panels = Shape.Parts.Num() ? &Physics : nullptr;
		Vehicle->WheelBase = static_cast<float>(Shape.WheelBase());
		Vehicle->RoadOffset = FVector::ZeroVector;

		// Its wheels by their bones, each axle's class.
		Movement->WheelSetups.Reset();
		for (const FWheel& Wheel : Shape.Wheels)
		{
			FChaosWheelSetup& Setup = Movement->WheelSetups.AddDefaulted_GetRef();
			Setup.WheelClass = Wheels.IsValidIndex(Wheel.Axle) && Wheels[Wheel.Axle] ? Wheels[Wheel.Axle]->GeneratedClass.Get() : nullptr;
			Setup.BoneName = Wheel.Bone;
		}
		// An engine as the traffic's test car's, as strong for its mass: 500 Nm a car's 1500 kg.
		Movement->EngineSetup.TorqueCurve.ExternalCurve = nullptr;
		FRichCurve* Curve = Movement->EngineSetup.TorqueCurve.GetRichCurve();
		Curve->Reset();
		Curve->AddKey(0.0f, 0.8f);
		Curve->AddKey(2500.0f, 1.0f);
		Curve->AddKey(6000.0f, 0.8f);
		Movement->EngineSetup.MaxTorque = 500.0f * Mass / 1500.0f;
		Movement->EngineSetup.MaxRPM = 6000.0f;
		Movement->DifferentialSetup.DifferentialType = Drive == EDrive::Front ? EVehicleDifferential::FrontWheelDrive
			: Drive == EDrive::Rear ? EVehicleDifferential::RearWheelDrive : EVehicleDifferential::AllWheelDrive;
		Movement->Mass = Mass;
		// Its mass low, at its wheels' middles, halfway along its wheelbase.
		Movement->bEnableCenterOfMassOverride = true;
		Movement->CenterOfMassOverride = FVector(Shape.Middle(), 0.0, Shape.AxleHeight());
		const FVector Size = Shape.Bounds.GetSize();
		Movement->ChassisWidth = static_cast<float>(Size.Y);
		Movement->ChassisHeight = static_cast<float>(Size.Z);
		FBlueprintEditorUtils::MarkBlueprintAsModified(Blueprint);
		return Blueprint;
	}
}
