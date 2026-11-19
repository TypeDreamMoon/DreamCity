// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityChaosWheels.h"

#include "Animation/AnimNodeBase.h"
#include "BonePose.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "GameFramework/Actor.h"

bool FDreamCityChaosWheelsProxy::Evaluate(FPoseContext& Output)
{
	Output.ResetToRefPose();
	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	FCSPose<FCompactPose> Pose;
	Pose.InitPose(Output.Pose);
	// In the component's frame, as the engine's wheel controller does: turned and steered about where the bone is, then
	// moved as its suspension has it.
	TArray<FBoneTransform> Wheels;
	for (const FWheelAnimationData& Wheel : GetWheelAnimData())
	{
		const int32 InMesh = Bones.GetPoseBoneIndexForBoneName(Wheel.BoneName);
		if (InMesh == INDEX_NONE)
		{
			continue;
		}
		const FCompactPoseBoneIndex Bone = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(InMesh));
		if (!Bone.IsValid())
		{
			continue;
		}
		FTransform Drawn = Pose.GetComponentSpaceTransform(Bone);
		Drawn.SetRotation(FQuat(Wheel.RotOffset) * Drawn.GetRotation());
		Drawn.AddToTranslation(Wheel.LocOffset);
		Wheels.Emplace(Bone, Drawn);
	}
	if (!Wheels.IsEmpty())
	{
		Wheels.Sort(FCompareBoneTransformIndex());
		Pose.LocalBlendCSBoneTransforms(Wheels, 1.0f);
		FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(MoveTemp(Pose), Output.Pose);
	}
	return true;
}

void UDreamCityChaosWheels::NativeInitializeAnimation()
{
	const AActor* Actor = GetOwningActor();
	if (const UChaosWheeledVehicleMovementComponent* Movement = Actor ? Actor->FindComponentByClass<UChaosWheeledVehicleMovementComponent>() : nullptr)
	{
		SetWheeledVehicleComponent(Movement);
		Proxy.SetWheeledVehicleComponent(Movement);
	}
}

FAnimInstanceProxy* UDreamCityChaosWheels::CreateAnimInstanceProxy()
{
	return &Proxy;
}

void UDreamCityChaosWheels::DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy)
{
}
