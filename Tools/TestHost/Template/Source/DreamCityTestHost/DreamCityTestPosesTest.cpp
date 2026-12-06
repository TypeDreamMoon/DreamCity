// Copyright DreamMoon. All Rights Reserved.

// The host's poses made by code put a mannequin where the city's points say someone is: sat, the pelvis on the seat and the
// feet on the ground below it; lying, the head the way the point faces; carrying, its hands where what it carries is held;
// and each made a sequence to play.

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "DreamCityTestPoses.h"
#include "Misc/AutomationTest.h"
#include "UObject/Package.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityHostPosesTest, "DreamCityHost.Poses.TheHostsPosesPutTheBodyWhereThePointSays",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityHostPosesTest::RunTest(const FString& Parameters)
{
	USkeleton* Skeleton = LoadObject<USkeleton>(nullptr, DreamCityTestPoses::SkeletonPath);
	if (!TestNotNull(TEXT("the mannequins' skeleton"), Skeleton))
	{
		return false;
	}
	const FReferenceSkeleton& Reference = Skeleton->GetReferenceSkeleton();
	const auto At = [&Reference](const TArray<FTransform>& Local, const TCHAR* Name)
	{
		const int32 Bone = Reference.FindBoneIndex(FName(Name));
		FTransform Out = FTransform::Identity;
		for (int32 Each = Bone; Each != INDEX_NONE; Each = Reference.GetParentIndex(Each))
		{
			Out = Out * Local[Each];
		}
		return Out.GetLocation();
	};
	// Sat: the pelvis just above the point, the feet about a seat's height below it, the knees ahead of it (the mannequin faces +Y).
	TArray<FTransform> Sat;
	TestTrue(TEXT("a pose for a seat"), DreamCityTestPoses::PoseOf(*Skeleton, TEXT("seat"), Sat));
	TestTrue(FString::Printf(TEXT("the pelvis on the seat (%s)"), *At(Sat, TEXT("pelvis")).ToString()), FMath::IsNearlyEqual(At(Sat, TEXT("pelvis")).Z, 12.0, 1.0));
	const FVector Foot = At(Sat, TEXT("foot_l"));
	TestTrue(FString::Printf(TEXT("the feet on the ground below it (%s)"), *Foot.ToString()), Foot.Z < -25.0 && Foot.Z > -60.0);
	TestTrue(FString::Printf(TEXT("the knees ahead (%s)"), *At(Sat, TEXT("calf_l")).ToString()), At(Sat, TEXT("calf_l")).Y > At(Sat, TEXT("pelvis")).Y + 20.0);
	// Lying: the head the way the point faces, level with the pelvis, the feet the other way.
	TArray<FTransform> Lying;
	TestTrue(TEXT("a pose for lying"), DreamCityTestPoses::PoseOf(*Skeleton, TEXT("lie"), Lying));
	const FVector Head = At(Lying, TEXT("head"));
	TestTrue(FString::Printf(TEXT("the head ahead, level (%s)"), *Head.ToString()), Head.Y > 40.0 && FMath::Abs(Head.Z - At(Lying, TEXT("pelvis")).Z) < 25.0);
	TestTrue(TEXT("the feet behind"), At(Lying, TEXT("foot_l")).Y < -40.0);
	TestFalse(TEXT("none for another kind"), DreamCityTestPoses::PoseOf(*Skeleton, TEXT("use"), Lying));
	// Carrying in both hands: each hand ahead, either side of where the player holds it, a carton's width apart, as high.
	TArray<FTransform> Carrying;
	TestTrue(TEXT("a pose for carrying in both hands"), DreamCityTestPoses::PoseOf(*Skeleton, TEXT("carry"), Carrying));
	const FVector Left = At(Carrying, TEXT("hand_l"));
	const FVector Right = At(Carrying, TEXT("hand_r"));
	const FVector Held(0.0, DreamCityTestPoses::HoldAt.X, DreamCityTestPoses::HoldAt.Z);
	TestTrue(FString::Printf(TEXT("the hands ahead, where it is held (%s, %s)"), *Left.ToString(), *Right.ToString()), FMath::Min(Left.Y, Right.Y) > 25.0
		&& FMath::Abs(Left.Z - Held.Z) < 15.0 && FMath::Abs(Right.Z - Held.Z) < 15.0);
	TestTrue(TEXT("either side of it, a carton's width apart"), Left.X * Right.X < 0.0 && FMath::IsNearlyEqual(FMath::Abs(Left.X - Right.X), 54.0, 16.0));
	// In one hand: the right hand before the hip, the left as it hangs.
	TArray<FTransform> Holding;
	TestTrue(TEXT("a pose for carrying in one hand"), DreamCityTestPoses::PoseOf(*Skeleton, TEXT("hold"), Holding));
	const FVector Hand = At(Holding, TEXT("hand_r"));
	TestTrue(FString::Printf(TEXT("the right hand before the hip (%s)"), *Hand.ToString()), Hand.Y > 12.0 && Hand.Z > 70.0 && Hand.Z < 105.0);
	TestTrue(TEXT("the left as it hangs"), At(Holding, TEXT("hand_l")).Equals(At(Reference.GetRefBonePose(), TEXT("hand_l")), 0.5));
	// Each a sequence to play.
	for (const TCHAR* Kind : { TEXT("seat"), TEXT("lean"), TEXT("lie"), TEXT("carry"), TEXT("hold") })
	{
		const UAnimSequence* Made = DreamCityTestPoses::Make(*Skeleton, Kind, GetTransientPackage());
		TestTrue(FString::Printf(TEXT("%s made a sequence of the skeleton"), Kind), Made && Made->GetSkeleton() == Skeleton && Made->GetPlayLength() > 0.0f);
	}
	return true;
}

#endif
