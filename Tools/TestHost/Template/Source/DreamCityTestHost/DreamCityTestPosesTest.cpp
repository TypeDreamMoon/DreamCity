// Copyright DreamMoon. All Rights Reserved.

// The host's poses made by code put a mannequin where the city's points say someone is: sat, the pelvis on the seat and the
// feet on the ground below it; lying, the head the way the point faces; and each made a sequence to play.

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
	// Each a sequence to play.
	for (const TCHAR* Kind : { TEXT("seat"), TEXT("lean"), TEXT("lie") })
	{
		const UAnimSequence* Made = DreamCityTestPoses::Make(*Skeleton, Kind, GetTransientPackage());
		TestTrue(FString::Printf(TEXT("%s made a sequence of the skeleton"), Kind), Made && Made->GetSkeleton() == Skeleton && Made->GetPlayLength() > 0.0f);
	}
	return true;
}

#endif
