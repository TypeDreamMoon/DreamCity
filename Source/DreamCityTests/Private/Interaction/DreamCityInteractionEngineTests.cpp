// Copyright DreamMoon. All Rights Reserved.

// What the engine does that the city's moving pieces rely on: an instance of a city's instanced mesh, Static or Movable,
// scaled to nothing as the game runs loses its body -- a ray passes where it stood -- and gets it back as it is put back,
// the other instances' numbers as they were; and a piece made a body of its own is drawn by one instance on that body,
// the original's custom data and all, the body alone colliding.

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityInteractionEngineTests
{
	UStaticMesh* Cube()
	{
		return LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	}

	/** Three cubes a metre across standing in a row along X, 3 m apart, of an instanced mesh of Mobility. */
	UInstancedStaticMeshComponent* ThreeInARow(UWorld& World, const EComponentMobility::Type Mobility)
	{
		AActor* Holder = World.SpawnActor<AActor>();
		UInstancedStaticMeshComponent* Row = NewObject<UInstancedStaticMeshComponent>(Holder);
		Row->SetStaticMesh(Cube());
		Row->SetMobility(Mobility);
		Row->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Row->SetCollisionResponseToAllChannels(ECR_Block);
		Holder->SetRootComponent(Row);
		Row->RegisterComponent();
		for (int32 Index = 0; Index < 3; ++Index)
		{
			Row->AddInstance(FTransform(FVector(300.0 * Index, 0.0, 50.0)), /*bWorldSpace*/ true);
		}
		return Row;
	}

	/** Which instance of Row a ray across the row at X, half a metre up, hits; INDEX_NONE for none of Row's. */
	int32 HitAcross(const UWorld& World, const UInstancedStaticMeshComponent& Row, const double X)
	{
		FHitResult Hit;
		const bool bHit = World.LineTraceSingleByChannel(Hit, FVector(X, -500.0, 50.0), FVector(X, 500.0, 50.0), ECC_WorldStatic);
		return bHit && Hit.GetComponent() == &Row ? Hit.Item : INDEX_NONE;
	}
}

using namespace DreamCityInteractionEngineTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractEngineHideTest, "DreamCity.Interact.Engine.AnInstanceScaledToNothingLosesItsBodyAndGetsItBack",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractEngineHideTest::RunTest(const FString& Parameters)
{
	if (!TestNotNull(TEXT("the engine's cube"), Cube()))
	{
		return false;
	}
	for (const EComponentMobility::Type Mobility : { EComponentMobility::Static, EComponentMobility::Movable })
	{
		const FString Of = Mobility == EComponentMobility::Static ? TEXT("static") : TEXT("movable");
		DreamCityTests::FPhysicsWorld World;
		UInstancedStaticMeshComponent* Row = ThreeInARow(World.Get(), Mobility);
		World.Tick(0.02f);
		TestEqual(FString::Printf(TEXT("%s: the middle cube hit"), *Of), HitAcross(World.Get(), *Row, 300.0), 1);

		// Scaled to nothing: no body, a ray goes through; the others there still, by the same numbers.
		const FTransform Was(FVector(300.0, 0.0, 50.0));
		TestTrue(FString::Printf(TEXT("%s: its transform set"), *Of), Row->UpdateInstanceTransform(1, FTransform(FQuat::Identity, Was.GetLocation(), FVector::ZeroVector),
			/*bWorldSpace*/ true, /*bMarkRenderStateDirty*/ true, /*bTeleport*/ true));
		World.Tick(0.02f);
		TestEqual(FString::Printf(TEXT("%s: a ray goes where it stood"), *Of), HitAcross(World.Get(), *Row, 300.0), int32(INDEX_NONE));
		TestEqual(FString::Printf(TEXT("%s: the last still the last"), *Of), HitAcross(World.Get(), *Row, 600.0), 2);
		TestEqual(FString::Printf(TEXT("%s: as many instances"), *Of), Row->GetInstanceCount(), 3);

		// Put back: there again.
		Row->UpdateInstanceTransform(1, Was, /*bWorldSpace*/ true, /*bMarkRenderStateDirty*/ true, /*bTeleport*/ true);
		World.Tick(0.02f);
		TestEqual(FString::Printf(TEXT("%s: hit again as it is put back"), *Of), HitAcross(World.Get(), *Row, 300.0), 1);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractEngineBodyTest, "DreamCity.Interact.Engine.APieceOnABodyOfItsOwnIsDrawnAsItsInstanceWas",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractEngineBodyTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FPhysicsWorld World;
	// The city's: a cube with the eight floats a city's instance has -- its tint, grime and window light.
	UInstancedStaticMeshComponent* Row = ThreeInARow(World.Get(), EComponentMobility::Static);
	Row->SetNumCustomDataFloats(8);
	const TArray<float> Floats = { 0.6f, 0.5f, 0.4f, 0.3f, 0.2f, 0.9f, 0.8f, 0.7f };
	Row->SetCustomData(1, Floats, /*bMarkRenderStateDirty*/ true);

	// A body of its own where it stood, a metre up, hidden, falling as bodies do; on it, drawing it, one instance with the
	// original's floats, colliding with nothing.
	AActor* Piece = World.Get().SpawnActor<AActor>();
	UStaticMeshComponent* Body = NewObject<UStaticMeshComponent>(Piece);
	Body->SetStaticMesh(Cube());
	Body->SetMobility(EComponentMobility::Movable);
	Body->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Body->SetCollisionResponseToAllChannels(ECR_Block);
	Body->SetHiddenInGame(true);
	Piece->SetRootComponent(Body);
	Body->SetWorldLocation(FVector(300.0, 0.0, 150.0));
	Body->RegisterComponent();
	UInstancedStaticMeshComponent* Drawn = NewObject<UInstancedStaticMeshComponent>(Piece);
	Drawn->SetStaticMesh(Cube());
	Drawn->SetMobility(EComponentMobility::Movable);
	Drawn->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Drawn->SetupAttachment(Body);
	Drawn->RegisterComponent();
	Drawn->SetNumCustomDataFloats(8);
	Drawn->AddInstance(FTransform::Identity, /*bWorldSpace*/ false);
	TArray<float> Original;
	for (int32 Index = 0; Index < 8; ++Index)
	{
		Original.Add(Row->PerInstanceSMCustomData[1 * 8 + Index]);
	}
	Drawn->SetCustomData(0, Original, /*bMarkRenderStateDirty*/ true);
	Row->UpdateInstanceTransform(1, FTransform(FQuat::Identity, FVector(300.0, 0.0, 50.0), FVector::ZeroVector), true, true, true);
	Body->SetSimulatePhysics(true);
	for (int32 Frame = 0; Frame < 120; ++Frame)
	{
		World.Tick(1.0f / 60.0f);
	}

	TestTrue(TEXT("the body hidden"), Body->bHiddenInGame);
	TestEqual(TEXT("one instance draws it"), Drawn->GetInstanceCount(), 1);
	TestTrue(TEXT("its floats the original's"), Drawn->PerInstanceSMCustomData == Floats);
	FTransform Placed;
	Drawn->GetInstanceTransform(0, Placed, /*bWorldSpace*/ true);
	TestTrue(FString::Printf(TEXT("drawn where the body is: %s against %s"), *Placed.GetLocation().ToString(), *Body->GetComponentLocation().ToString()),
		Placed.GetLocation().Equals(Body->GetComponentLocation(), 0.5));
	TestTrue(FString::Printf(TEXT("fallen onto the floor (%.1f)"), Body->GetComponentLocation().Z), FMath::IsNearlyEqual(Body->GetComponentLocation().Z, 50.0, 5.0));
	// The body alone in the way: a ray across stops at it, not at what draws it.
	FHitResult Hit;
	const bool bHit = World.Get().LineTraceSingleByChannel(Hit, FVector(300.0, -500.0, 50.0), FVector(300.0, 500.0, 50.0), ECC_WorldStatic);
	TestTrue(TEXT("the body in the way, not its drawing nor the original"), bHit && Hit.GetComponent() == Body);
	return true;
}

#endif
