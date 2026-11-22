// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityTestPoses.h"

#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#if WITH_EDITOR
#include "Animation/AnimData/IAnimationDataController.h"
#endif

#define LOCTEXT_NAMESPACE "DreamCityTestPoses"

bool DreamCityTestPoses::PoseOf(const USkeleton& Skeleton, const FName Kind, TArray<FTransform>& Local)
{
	const FReferenceSkeleton& Reference = Skeleton.GetReferenceSkeleton();
	const int32 Count = Reference.GetNum();
	Local = Reference.GetRefBonePose();
	const auto Component = [&Reference, &Local, Count]()
	{
		TArray<FTransform> Out;
		Out.SetNum(Count);
		for (int32 Bone = 0; Bone < Count; ++Bone)
		{
			const int32 Parent = Reference.GetParentIndex(Bone);
			Out[Bone] = Parent == INDEX_NONE ? Local[Bone] : Local[Bone] * Out[Parent];
		}
		return Out;
	};
	// A bone turned by Turn in the mesh's frame about where it is, and moved by By: what hangs from it goes with it.
	const auto Pose = [&](const TCHAR* Name, const FQuat& Turn, const FVector& By = FVector::ZeroVector)
	{
		const int32 Bone = Reference.FindBoneIndex(FName(Name));
		if (Bone == INDEX_NONE)
		{
			return;
		}
		const TArray<FTransform> Now = Component();
		const int32 Parent = Reference.GetParentIndex(Bone);
		const FQuat Above = Parent == INDEX_NONE ? FQuat::Identity : Now[Parent].GetRotation();
		Local[Bone].SetRotation(Above.Inverse() * Turn * Now[Bone].GetRotation());
		Local[Bone].AddToTranslation(Above.Inverse().RotateVector(By));
	};
	const auto Where = [&](const TCHAR* Name)
	{
		const int32 Bone = Reference.FindBoneIndex(FName(Name));
		return Bone == INDEX_NONE ? FVector::ZeroVector : Component()[Bone].GetLocation();
	};
	// A limb's bone turned so that it points from where it is towards a place, its next bone -- Child -- the way it points now.
	const auto Aim = [&](const TCHAR* Name, const TCHAR* Child, const FVector& Towards)
	{
		const FVector From = Where(Name);
		const FVector Now = (Where(Child) - From).GetSafeNormal();
		const FVector Then = (Towards - From).GetSafeNormal();
		if (!Now.IsNearlyZero() && !Then.IsNearlyZero())
		{
			Pose(Name, FQuat::FindBetweenNormals(Now, Then));
		}
	};
	// The mannequin is made facing +Y, X across it: a turn about X pitches a limb forward or back.
	const FQuat Forward(FVector::XAxisVector, UE_DOUBLE_HALF_PI);
	const FQuat Back(FVector::XAxisVector, -UE_DOUBLE_HALF_PI);
	if (Kind == TEXT("seat"))
	{
		// The pelvis on the seat a little behind the point, the thighs level forward, the shins down to the ground.
		Pose(TEXT("pelvis"), FQuat::Identity, FVector(0.0, -10.0, 12.0) - Where(TEXT("pelvis")));
		Pose(TEXT("thigh_l"), Forward);
		Pose(TEXT("thigh_r"), Forward);
		Pose(TEXT("calf_l"), Back);
		Pose(TEXT("calf_r"), Back);
	}
	else if (Kind == TEXT("lean"))
	{
		// Stood a hand in front of what they lean on, the small of the back at it, leant back a little.
		Pose(TEXT("pelvis"), FQuat::Identity, FVector(0.0, 12.0, -5.0) - Where(TEXT("pelvis")));
		Pose(TEXT("spine_01"), FQuat(FVector::XAxisVector, FMath::DegreesToRadians(8.0)));
	}
	else if (Kind == TEXT("lie"))
	{
		// On the back, the head the way the point faces, the middle at the point a body's thickness up.
		Pose(TEXT("pelvis"), FQuat(FVector::ZAxisVector, UE_DOUBLE_PI) * Forward, FVector(0.0, 0.0, 12.0) - Where(TEXT("pelvis")));
	}
	else if (Kind == TEXT("carry"))
	{
		// Both hands either side of what is held before the chest, a carton's half width off its middle: each arm reaching
		// to it, the elbow a little down and out on the way.
		for (const TCHAR* const Side : { TEXT("l"), TEXT("r") })
		{
			const FString Upper = FString::Printf(TEXT("upperarm_%s"), Side);
			const FString Lower = FString::Printf(TEXT("lowerarm_%s"), Side);
			const FString Hand = FString::Printf(TEXT("hand_%s"), Side);
			const double Across = FMath::Sign(Where(*Hand).X);
			const FVector Hold(Across * 27.0, HoldAt.X, HoldAt.Z);
			const FVector Shoulder = Where(*Upper);
			Aim(*Upper, *Lower, FMath::Lerp(Shoulder, Hold, 0.5) + FVector(Across * 8.0, 0.0, -10.0));
			Aim(*Lower, *Hand, Hold);
		}
	}
	else if (Kind == TEXT("hold"))
	{
		// In the right hand at the side, the hand a little before the hip, the elbow bent.
		const double Across = FMath::Sign(Where(TEXT("hand_r")).X);
		const FVector Hand(Across * 24.0, 22.0, 88.0);
		const FVector Shoulder = Where(TEXT("upperarm_r"));
		Aim(TEXT("upperarm_r"), TEXT("lowerarm_r"), FMath::Lerp(Shoulder, Hand, 0.5) + FVector(Across * 4.0, -8.0, 0.0));
		Aim(TEXT("lowerarm_r"), TEXT("hand_r"), Hand);
	}
	else
	{
		return false;
	}
	return true;
}

UAnimSequence* DreamCityTestPoses::Make(USkeleton& Skeleton, const FName Kind, UObject* Outer)
{
#if WITH_EDITOR
	TArray<FTransform> Local;
	if (!PoseOf(Skeleton, Kind, Local))
	{
		return nullptr;
	}
	const FReferenceSkeleton& Reference = Skeleton.GetReferenceSkeleton();
	const int32 Count = Reference.GetNum();
	UAnimSequence* Sequence = NewObject<UAnimSequence>(Outer, *FString::Printf(TEXT("AS_Placeholder_%s"), *Kind.ToString()), RF_Transient);
	Sequence->SetSkeleton(&Skeleton);
	IAnimationDataController& Controller = Sequence->GetController();
	Controller.InitializeModel();
	Controller.OpenBracket(LOCTEXT("Pose", "A pose made by the host"), false);
	Controller.SetFrameRate(FFrameRate(30, 1), false);
	Controller.SetNumberOfFrames(FFrameNumber(1), false);
	for (int32 Bone = 0; Bone < Count; ++Bone)
	{
		const FName Name = Reference.GetBoneName(Bone);
		const FTransform& Each = Local[Bone];
		Controller.AddBoneCurve(Name, false);
		Controller.SetBoneTrackKeys(Name, TArray<FVector>{ Each.GetLocation(), Each.GetLocation() }, TArray<FQuat>{ Each.GetRotation(), Each.GetRotation() },
			TArray<FVector>{ Each.GetScale3D(), Each.GetScale3D() }, false);
	}
	Controller.NotifyPopulated();
	Controller.CloseBracket(false);
	Sequence->PostEditChange();
	Sequence->CacheDerivedDataForCurrentPlatform();
	return Sequence;
#else
	return nullptr;
#endif
}

#undef LOCTEXT_NAMESPACE
