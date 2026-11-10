// Copyright DreamMoon. All Rights Reserved.

// What a city read of its level, as one number: the same read twice; changed by moving or reshaping a spline it read, or by
// a zone it reads edited; not by an actor it did not read. A city that does not follow its level is told of when what it
// read changes, once the change ends.

#include "Components/SplineComponent.h"
#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityLevelFingerprint.h"
#include "DreamCityReevaluation.h"
#include "DreamCitySplineActor.h"
#include "DreamCityZoneActor.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLevelFingerprintTest, "DreamCity.Editor.LevelEdits.WhatACityReadOfItsLevelIsOneNumber",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityLevelFingerprintTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	if (!TestNotNull(TEXT("an editor world"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	ADreamCitySplineActor* Road = World->SpawnActor<ADreamCitySplineActor>();
	Road->SetActorLabel(TEXT("Road"));
	Road->SetFolderPath(TEXT("Town"));
	AStaticMeshActor* Other = World->SpawnActor<AStaticMeshActor>();
	Other->SetActorLabel(TEXT("Elsewhere"));
	const TArray<FString> Paths = { TEXT("Town") };
	const auto Read = [World, &Paths]() { return DreamCity::Project::LevelFingerprint(*World, nullptr, Paths); };

	const uint64 First = Read();
	TestNotEqual(TEXT("a city that read something has a number"), First, uint64(0));
	TestEqual(TEXT("read twice, the same"), Read(), First);
	TestEqual(TEXT("a city that read nothing has none"), DreamCity::Project::LevelFingerprint(*World, nullptr, { TEXT("Nowhere") }), uint64(0));

	Other->SetActorLocation(FVector(5000.0, 0.0, 0.0));
	TestEqual(TEXT("an actor it did not read moved: the same"), Read(), First);

	Road->SetActorLocation(FVector(0.0, 1000.0, 0.0));
	const uint64 Moved = Read();
	TestNotEqual(TEXT("the spline it read moved: another"), Moved, First);

	Road->Spline->AddSplinePoint(FVector(3000.0, 3000.0, 0.0), ESplineCoordinateSpace::World);
	const uint64 Reshaped = Read();
	TestNotEqual(TEXT("reshaped: another"), Reshaped, Moved);

	// A zone, for every city.
	ADreamCityZoneActor* Zone = World->SpawnActor<ADreamCityZoneActor>();
	const uint64 Zoned = Read();
	TestNotEqual(TEXT("a zone added: another"), Zoned, Reshaped);
	Zone->Priority += 1;
	TestNotEqual(TEXT("its priority edited: another"), Read(), Zoned);

	// A city that does not follow its level: told of, not made again, once a change to what it read ends.
	ADreamCityActor* City = World->SpawnActor<ADreamCityActor>();
	City->City = NewObject<UDreamCityData>();
	City->City->LevelPaths = { TEXT("Town/Road") };
	City->bRemakeWhenLevelChanges = false;
	int32 Told = 0;
	TFunction<void(ADreamCityActor&)> Previous = DreamCity::Reevaluation::SetUnfollowedHandler([City, &Told](ADreamCityActor& Actor) { Told += &Actor == City ? 1 : 0; });
	ON_SCOPE_EXIT { DreamCity::Reevaluation::SetUnfollowedHandler(MoveTemp(Previous)); };
	TestEqual(TEXT("while dragged, nothing is made again"), DreamCity::Reevaluation::MarkReaders(*World, { TEXT("Town/Road") }, true), 0);
	TestEqual(TEXT("and nothing told"), Told, 0);
	TestEqual(TEXT("the change ended, nothing is made again"), DreamCity::Reevaluation::MarkReaders(*World, { TEXT("Town/Road") }, false), 0);
	TestEqual(TEXT("and it is told of"), Told, 1);
	return true;
}

#endif
