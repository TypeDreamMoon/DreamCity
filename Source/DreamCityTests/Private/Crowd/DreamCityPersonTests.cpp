// Copyright DreamMoon. All Rights Reserved.

// A person of the crowd with a skinned body -- City Sample's, where the project has it: walking it plays its walk at the
// rate its speed asks, dressed by a mesh following its pose; thrown, it goes limp in the physics scene, is carried along by the blow, and once still gets up where
// it lies, its feet on the ground, ready to walk again.

#include "Animation/AnimSequenceBase.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "DreamCityPerson.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Misc/AutomationTest.h"
#include "PhysicsEngine/PhysicsAsset.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityPersonTests
{
	constexpr float Frame = 1.0f / 60.0f;

	template <typename T>
	T* Load(const TCHAR* Path)
	{
		return LoadObject<T>(nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
	}

	/** City Sample's man: a bare skeleton walking and standing by its animations, limp by its physics asset, dressed in his
	 *  body; null where the project does not have him. */
	ADreamCityPerson* CitySampleMan(UWorld& World, const FVector& Feet)
	{
		USkeletalMesh* Skeleton = Load<USkeletalMesh>(TEXT("/Game/Crowd/Character/Male/NormalWeight/Meshes/m_tal_nrw_base.m_tal_nrw_base"));
		USkeletalMesh* Dressed = Load<USkeletalMesh>(TEXT("/Game/Crowd/Character/Male/NormalWeight/Meshes/m_tal_nrw_body.m_tal_nrw_body"));
		UPhysicsAsset* Limbs = Load<UPhysicsAsset>(TEXT("/Game/Character/Shared/Skeleton/PA_Base.PA_Base"));
		UAnimSequenceBase* Walk = Load<UAnimSequenceBase>(TEXT("/Game/Crowd/Character/Anims/Loco/MTN_N_Walk_F.MTN_N_Walk_F"));
		UAnimSequenceBase* Idle = Load<UAnimSequenceBase>(TEXT("/Game/Crowd/Character/Anims/Loco/MTN_N_Idle.MTN_N_Idle"));
		if (!Skeleton || !Dressed || !Limbs || !Walk || !Idle)
		{
			return nullptr;
		}
		ADreamCityPerson* Person = World.SpawnActorDeferred<ADreamCityPerson>(ADreamCityPerson::StaticClass(), FTransform(Feet + FVector(0.0, 0.0, 90.0)));
		Person->Body->SetSkeletalMeshAsset(Skeleton);
		Person->Body->SetPhysicsAsset(Limbs);
		Person->Outfit->SetSkeletalMeshAsset(Dressed);
		Person->WalkAnimation = Walk;
		Person->IdleAnimation = Idle;
		Person->FinishSpawning(FTransform(Feet + FVector(0.0, 0.0, 90.0)));
		return Person;
	}
}

using namespace DreamCityPersonTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPersonThrownTest, "DreamCity.Crowd.Person.ThrownTheyGoLimpAndGetUpWhereTheyStop",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPersonThrownTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FPhysicsWorld World(/*bPlayed*/ true);
	ADreamCityPerson* Person = CitySampleMan(World.Get(), FVector::ZeroVector);
	if (!Person)
	{
		AddInfo(TEXT("City Sample's people are not in this project: nobody to throw"));
		return true;
	}

	// Walking: its walk, at the rate its speed asks.
	Person->SetCrowdMode(EDreamCityPersonMode::Walking);
	Person->SetCrowdWalk(FTransform(FVector::ZeroVector), 300.0f, false);
	World.Tick(Frame);
	TestEqual(TEXT("walking, it plays its walk"), Person->Body->GetAnimationMode(), EAnimationMode::AnimationSingleNode);
	TestEqual(TEXT("at the rate its speed asks"), Person->Body->GetPlayRate(), 300.0f / Person->WalkAnimationSpeed);
	TestTrue(TEXT("dressed, its skeleton is not drawn, and what it wears follows it"), Person->Body->bHiddenInGame && Person->Outfit->LeaderPoseComponent.Get() == Person->Body);

	// Thrown by something at 12 m/s along +X.
	Person->SetCrowdMode(EDreamCityPersonMode::Reacting);
	Person->ReactToHit(EDreamCityHit::Thrown, FVector(1200.0, 0.0, 0.0));
	TestEqual(TEXT("thrown, it goes limp"), Person->GetState(), EDreamCityPersonState::Limp);
	TestTrue(TEXT("its body in the physics scene"), Person->Body->IsSimulatingPhysics());
	TestTrue(TEXT("and players no longer bump into its capsule"), Person->Capsule->GetCollisionEnabled() == ECollisionEnabled::NoCollision);

	double Furthest = 0.0;
	int32 Frames = 0;
	for (; Frames < 60 * 12 && Person->IsReacting(); ++Frames)
	{
		World.Tick(Frame);
		Furthest = FMath::Max(Furthest, Person->GetCrowdFeet().GetLocation().X);
	}
	const FVector Feet = Person->GetCrowdFeet().GetLocation();
	TestFalse(FString::Printf(TEXT("once still it gets up: after %.1f s"), Frames * Frame), Person->IsReacting());
	TestTrue(FString::Printf(TEXT("carried along by the blow: %.0f cm"), Feet.X), Feet.X > 100.0);
	TestTrue(FString::Printf(TEXT("its feet on the ground: %.0f cm up"), Feet.Z), FMath::Abs(Feet.Z) < 30.0);
	TestFalse(TEXT("its body out of the physics scene"), Person->Body->IsSimulatingPhysics());
	TestTrue(TEXT("back on its capsule"), Person->Body->GetAttachParent() == Person->Capsule);
	TestTrue(TEXT("which players bump into again"), Person->Capsule->GetCollisionEnabled() == ECollisionEnabled::QueryOnly);
	return true;
}

#endif
