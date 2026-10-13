// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityLevelWatch.h"
#include "DreamCityReevaluation.h"
#include "DreamCitySplineActor.h"
#include "Editor.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UObject/UnrealType.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityEngineLevelWatchTest, "DreamCity.Editor.LevelEdits.EngineActorEventsAreBoundAfterStartup",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityEngineLevelWatchTest::RunTest(const FString& Parameters)
{
	if (IsRunningCommandlet())
	{
		AddInfo(TEXT("commandlets intentionally do not register editor level watches"));
		return true;
	}
	using namespace DreamCity::Reevaluation;
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	ADreamCitySplineActor* Spline = World->SpawnActor<ADreamCitySplineActor>();
	Spline->SetActorLabel(TEXT("WatchedRoad"));
	ADreamCityActor* City = World->SpawnActor<ADreamCityActor>();
	City->City = NewObject<UDreamCityData>();
	City->City->LevelPaths = { TEXT("WatchedRoad") };
	City->bPreview = false;
	int32 Made = 0;
	TFunction<void(ADreamCityActor&)> Previous = SetHandler([City, &Made](ADreamCityActor& Actor) { if (&Actor == City) { ++Made; } });
	ON_SCOPE_EXIT { Flush(); SetHandler(MoveTemp(Previous)); };
	Flush();
	Made = 0;

	// No explicit registration here: StartupModule runs before GEngine exists and must finish binding later.
	GEngine->OnActorMoving().Broadcast(Spline);
	Flush();
	TestEqual(TEXT("a baked city waits for the drag's end"), Made, 0);
	GEngine->OnActorMoved().Broadcast(Spline);
	Flush();
	TestEqual(TEXT("the engine's move event reaches the watch installed at startup"), Made, 1);
	Made = 0;
	GEngine->OnLevelActorDeleted().Broadcast(Spline);
	Flush();
	TestEqual(TEXT("deleting a source also reaches that watch"), Made, 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLevelRenameTest, "DreamCity.Editor.LevelEdits.LabelChangesMarkOldAndNewReaders",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityLevelRenameTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Reevaluation;
	const bool bInstalledWatch = DreamCityEditor::RegisterLevelWatch();
	ON_SCOPE_EXIT { if (bInstalledWatch) { DreamCityEditor::UnregisterLevelWatch(); } };
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	if (!TestNotNull(TEXT("an editor world"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	TArray<ADreamCityActor*> Made;
	TFunction<void(ADreamCityActor&)> Previous = SetHandler([&Made](ADreamCityActor& Actor) { Made.Add(&Actor); });
	ON_SCOPE_EXIT { Flush(); SetHandler(MoveTemp(Previous)); };
	Flush();
	Made.Reset();

	ADreamCitySplineActor* Spline = World->SpawnActor<ADreamCitySplineActor>();
	Spline->SetActorLabel(TEXT("Coast"));
	Spline->SetFolderPath(TEXT("Town"));
	const auto Reader = [World](const FString& Path)
	{
		ADreamCityActor* Actor = World->SpawnActor<ADreamCityActor>();
		Actor->City = NewObject<UDreamCityData>();
		Actor->City->LevelPaths = { Path };
		return Actor;
	};
	ADreamCityActor* OldReader = Reader(TEXT("Town/Coast"));
	ADreamCityActor* NewReader = Reader(TEXT("Town/Coast2"));
	ADreamCityActor* OtherReader = Reader(TEXT("Town/Other"));
	Flush();
	Made.Reset();

	// This is the Outliner's setter: it never sends PreEditChange before changing ActorLabel.
	Spline->SetActorLabel(TEXT("Coast2"));
	TestEqual(TEXT("the old and new path readers are marked"), Flush(), 2);
	TestTrue(TEXT("exactly those readers are made"), Made.Num() == 2 && Made.Contains(OldReader) && Made.Contains(NewReader) && !Made.Contains(OtherReader));
	Made.Reset();

	Spline->SetActorLabel(TEXT("Coast3"));
	TestEqual(TEXT("a second rename reads the last label, not the original"), Flush(), 1);
	TestTrue(TEXT("only the reader of Coast2 was affected"), Made.Num() == 1 && Made[0] == NewReader);
	Made.Reset();

	Spline->SetActorLabel(TEXT("Coast"));
	TestEqual(TEXT("renaming back marks the original reader"), Flush(), 1);
	TestTrue(TEXT("the original reader"), Made.Num() == 1 && Made[0] == OldReader);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLoadedLevelRenameTest, "DreamCity.Editor.LevelEdits.LoadedActorsKeepTheirOldLabelForARename",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityLoadedLevelRenameTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Reevaluation;
	const bool bWasWatching = !DreamCityEditor::RegisterLevelWatch();
	DreamCityEditor::UnregisterLevelWatch();
	ON_SCOPE_EXIT
	{
		DreamCityEditor::UnregisterLevelWatch();
		if (bWasWatching) { DreamCityEditor::RegisterLevelWatch(); }
	};
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	if (!TestNotNull(TEXT("an editor world"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	ADreamCitySplineActor* Spline = World->SpawnActor<ADreamCitySplineActor>();
	Spline->SetActorLabel(TEXT("LoadedCoast"));
	ADreamCityActor* City = World->SpawnActor<ADreamCityActor>();
	City->City = NewObject<UDreamCityData>();
	City->City->LevelPaths = { TEXT("LoadedCoast") };
	int32 Made = 0;
	TFunction<void(ADreamCityActor&)> Previous = SetHandler([City, &Made](ADreamCityActor& Actor) { if (&Actor == City) { ++Made; } });
	ON_SCOPE_EXIT { Flush(); SetHandler(MoveTemp(Previous)); };
	Flush();
	Made = 0;

	DreamCityEditor::RegisterLevelWatch();
	Spline->SetActorLabel(TEXT("RenamedCoast"));
	Flush();
	TestEqual(TEXT("actors already present when watching begins keep their old paths"), Made, 1);
	Made = 0;

	// Loading a level deserializes its labels without property-change events.
	FStrProperty* Label = FindFProperty<FStrProperty>(AActor::StaticClass(), TEXT("ActorLabel"));
	if (!TestNotNull(TEXT("the serialized actor label"), Label))
	{
		return false;
	}
	Label->SetPropertyValue_InContainer(Spline, TEXT("StreamedCoast"));
	City->City->LevelPaths = { TEXT("StreamedCoast") };
	FWorldDelegates::LevelAddedToWorld.Broadcast(World->PersistentLevel, World);
	Spline->SetActorLabel(TEXT("MovedStreamedCoast"));
	Flush();
	TestEqual(TEXT("adding a loaded level seeds its actors' old paths"), Made, 1);
	Made = 0;

	Label->SetPropertyValue_InContainer(Spline, TEXT("MapCoast"));
	City->City->LevelPaths = { TEXT("MapCoast") };
	FEditorDelegates::MapChange.Broadcast(0);
	Spline->SetActorLabel(TEXT("MovedMapCoast"));
	Flush();
	TestEqual(TEXT("opening a map seeds its actors' old paths"), Made, 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRootFolderWatchTest, "DreamCity.Editor.LevelEdits.FolderChangesMarkReadersAcrossTheRootFolder",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityRootFolderWatchTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Reevaluation;
	const bool bInstalledWatch = DreamCityEditor::RegisterLevelWatch();
	ON_SCOPE_EXIT { if (bInstalledWatch) { DreamCityEditor::UnregisterLevelWatch(); } };
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	ADreamCitySplineActor* Spline = World->SpawnActor<ADreamCitySplineActor>();
	Spline->SetActorLabel(TEXT("Coast"));
	const auto Reader = [World](const FString& Path)
	{
		ADreamCityActor* Actor = World->SpawnActor<ADreamCityActor>();
		Actor->City = NewObject<UDreamCityData>();
		Actor->City->LevelPaths = { Path };
		return Actor;
	};
	ADreamCityActor* RootReader = Reader(TEXT("Coast"));
	ADreamCityActor* FolderReader = Reader(TEXT("Town/Coast"));
	TArray<ADreamCityActor*> Made;
	TFunction<void(ADreamCityActor&)> Previous = SetHandler([&Made](ADreamCityActor& Actor) { Made.Add(&Actor); });
	ON_SCOPE_EXIT { Flush(); SetHandler(MoveTemp(Previous)); };
	Flush();
	Made.Reset();

	Spline->SetFolderPath(TEXT("Town"));
	TestEqual(TEXT("leaving the root folder marks both old and new readers"), Flush(), 2);
	TestTrue(TEXT("the root and named-folder readers"), Made.Num() == 2 && Made.Contains(RootReader) && Made.Contains(FolderReader));
	Made.Reset();
	Spline->SetFolderPath(NAME_None);
	TestEqual(TEXT("returning to the root folder also marks both readers"), Flush(), 2);
	TestTrue(TEXT("both readers again"), Made.Num() == 2 && Made.Contains(RootReader) && Made.Contains(FolderReader));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStreamedActorRenameTest, "DreamCity.Editor.LevelEdits.AnActorStreamedInAfterTheMapKeepsItsOldLabelForItsFirstRename",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityStreamedActorRenameTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Reevaluation;
	const bool bWasWatching = !DreamCityEditor::RegisterLevelWatch();
	DreamCityEditor::UnregisterLevelWatch();
	ON_SCOPE_EXIT
	{
		DreamCityEditor::UnregisterLevelWatch();
		if (bWasWatching) { DreamCityEditor::RegisterLevelWatch(); }
	};
	FStrProperty* Label = FindFProperty<FStrProperty>(AActor::StaticClass(), TEXT("ActorLabel"));
	if (!TestNotNull(TEXT("the serialized actor label"), Label))
	{
		return false;
	}

	// A world partition loads an actor when it streams its cell in: the label is read from the actor's file, no property
	// changes, no actor is spawned, and the level says only that it loaded the actor.
	const auto Scenario = [this, Label](UWorld& World, const TCHAR* Context)
	{
		ADreamCitySplineActor* Ground = World.SpawnActor<ADreamCitySplineActor>();
		ADreamCityActor* City = World.SpawnActor<ADreamCityActor>();
		City->bPreview = false;
		City->City = NewObject<UDreamCityData>();
		City->City->LevelPaths = { TEXT("Ground") };
		int32 Made = 0;
		TFunction<void(ADreamCityActor&)> Previous = SetHandler([City, &Made](ADreamCityActor& Actor) { if (&Actor == City) { ++Made; } });
		ON_SCOPE_EXIT { Flush(); SetHandler(MoveTemp(Previous)); };
		Flush();
		Made = 0;

		Label->SetPropertyValue_InContainer(Ground, TEXT("Ground"));
		World.PersistentLevel->OnLoadedActorAddedToLevelEvent.Broadcast(*Ground);
		Ground->SetActorLabel(TEXT("Lawn"));
		Flush();
		TestEqual(FString::Printf(TEXT("%s: the first rename marks the city that read the old path"), Context), Made, 1);
		Made = 0;

		// Let go of by the level, it is not remembered, and when it is loaded again, it is.
		const TArray<AActor*> Unloading{ Ground };
		World.PersistentLevel->OnLoadedActorRemovedFromLevelPreEvent.Broadcast(Unloading);
		Label->SetPropertyValue_InContainer(Ground, TEXT("Ground"));
		World.PersistentLevel->OnLoadedActorAddedToLevelEvent.Broadcast(*Ground);
		Ground->SetActorLabel(TEXT("Meadow"));
		Flush();
		TestEqual(FString::Printf(TEXT("%s: so is the first rename after it is loaded again"), Context), Made, 1);
	};

	// A world made after the watch began.
	DreamCityEditor::RegisterLevelWatch();
	{
		UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
		if (!TestNotNull(TEXT("an editor world"), World))
		{
			return false;
		}
		ON_SCOPE_EXIT { World->DestroyWorld(false); };
		Scenario(*World, TEXT("a world made after the watch"));
	}

	// A world that was there before it.
	DreamCityEditor::UnregisterLevelWatch();
	{
		UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
		if (!TestNotNull(TEXT("an editor world"), World))
		{
			return false;
		}
		ON_SCOPE_EXIT { World->DestroyWorld(false); };
		DreamCityEditor::RegisterLevelWatch();
		Scenario(*World, TEXT("a world that was there"));
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
