// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityLevelWatch.h"

#include "Components/ActorComponent.h"
#include "DreamCityActor.h"
#include "DreamCityCellActor.h"
#include "DreamCityLevelSplines.h"
#include "DreamCityReevaluation.h"
#include "Editor.h"
#include "Engine/Engine.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/CoreDelegates.h"
#include "UObject/ObjectKey.h"
#include "UObject/UObjectGlobals.h"
#include "UObject/UObjectIterator.h"

namespace DreamCityLevelWatchPrivate
{
	FDelegateHandle PreChanged;
	FDelegateHandle Changed;
	FDelegateHandle LabelChanged;
	FDelegateHandle Moving;
	FDelegateHandle Moved;
	FDelegateHandle Added;
	FDelegateHandle Deleted;
	FDelegateHandle FolderChanged;
	FDelegateHandle MapChanged;
	FDelegateHandle LevelAdded;
	FDelegateHandle WorldCleanup;
	FDelegateHandle PostEngineInit;
	bool bWatching = false;

	/** Where an actor stood before a property of it changes: a renamed spline was read where it was. */
	TMap<FObjectKey, FString> PathsBefore;
	// SetActorLabel sends only PostEditChangeProperty. Keep the last observed path as well as pre-edit paths.
	TMap<FObjectKey, FString> KnownPaths;

	/** The actor a change is to: the object's own, or the actor holding the component changed. A city's own actors
	 *  are what it makes, never what it reads. */
	const AActor* ActorOf(const UObject* Object)
	{
		const AActor* Actor = Cast<AActor>(Object);
		if (!Actor)
		{
			const UActorComponent* Component = Cast<UActorComponent>(Object);
			Actor = Component ? Component->GetOwner() : nullptr;
		}
		if (!Actor || Actor->IsTemplate() || Actor->IsA<ADreamCityActor>() || Actor->IsA<ADreamCityCellActor>())
		{
			return nullptr;
		}
		const UWorld* World = Actor->GetWorld();
		return World && World->WorldType == EWorldType::Editor ? Actor : nullptr;
	}

	void Remember(const AActor& Actor)
	{
		KnownPaths.Add(FObjectKey(&Actor), FDreamCityLevelSplines::PathOf(Actor));
	}

	void RememberActors()
	{
		for (TObjectIterator<AActor> It; It; ++It)
		{
			if (const AActor* Actor = ActorOf(*It))
			{
				Remember(*Actor);
			}
		}
	}
}

namespace DreamCityEditor
{
	using namespace DreamCityLevelWatchPrivate;

	int32 LevelActorChanged(const AActor& Actor, const FString& OldPath, const bool bInteractive)
	{
		const UWorld* World = Actor.GetWorld();
		if (!World)
		{
			return 0;
		}
		TArray<FString, TInlineAllocator<2>> Paths;
		Paths.Add(FDreamCityLevelSplines::PathOf(Actor));
		if (!OldPath.IsEmpty() && OldPath != Paths[0])
		{
			Paths.Add(FDreamCityLevelSplines::Normalize(OldPath));
		}
		return DreamCity::Reevaluation::MarkReaders(*World, Paths, bInteractive);
	}

	void BindEngineWatch()
	{
		if (!bWatching || !GEngine || Moving.IsValid())
		{
			return;
		}
		Moving = GEngine->OnActorMoving().AddLambda([](AActor* Actor)
		{
			if (const AActor* Watched = ActorOf(Actor))
			{
				LevelActorChanged(*Watched, FString(), true);
			}
		});
		Moved = GEngine->OnActorMoved().AddLambda([](AActor* Actor)
		{
			if (const AActor* Watched = ActorOf(Actor))
			{
				Remember(*Watched);
				LevelActorChanged(*Watched, FString(), false);
			}
		});
		Added = GEngine->OnLevelActorAdded().AddLambda([](AActor* Actor)
		{
			if (const AActor* Watched = ActorOf(Actor))
			{
				Remember(*Watched);
				LevelActorChanged(*Watched, FString(), false);
			}
		});
		Deleted = GEngine->OnLevelActorDeleted().AddLambda([](AActor* Actor)
		{
			if (const AActor* Watched = ActorOf(Actor))
			{
				LevelActorChanged(*Watched, FString(), false);
				KnownPaths.Remove(FObjectKey(Watched));
				PathsBefore.Remove(FObjectKey(Watched));
			}
		});
		FolderChanged = GEngine->OnLevelActorFolderChanged().AddLambda([](const AActor* Actor, const FName OldFolder)
		{
			if (const AActor* Watched = ActorOf(Actor))
			{
				const FString Folder = OldFolder.IsNone() ? FString() : FDreamCityLevelSplines::Normalize(OldFolder.ToString());
				const FString Label = Watched->GetActorLabel();
				LevelActorChanged(*Watched, Folder.IsEmpty() ? Label : Folder + TEXT("/") + Label, false);
				Remember(*Watched);
			}
		});
	}

	bool RegisterLevelWatch()
	{
		if (bWatching)
		{
			return false;
		}
		bWatching = true;
		RememberActors();
		MapChanged = FEditorDelegates::MapChange.AddLambda([](uint32) { RememberActors(); });
		LevelAdded = FWorldDelegates::LevelAddedToWorld.AddLambda([](ULevel* Level, UWorld*)
		{
			if (Level)
			{
				for (AActor* Each : Level->Actors)
				{
					if (const AActor* Actor = ActorOf(Each))
					{
						Remember(*Actor);
					}
				}
			}
		});
		WorldCleanup = FWorldDelegates::OnWorldCleanup.AddLambda([](UWorld* World, bool, bool)
		{
			for (TMap<FObjectKey, FString>* Paths : { &KnownPaths, &PathsBefore })
			{
				for (auto It = Paths->CreateIterator(); It; ++It)
				{
					const AActor* Actor = Cast<AActor>(It.Key().ResolveObjectPtr());
					if (!Actor || Actor->GetWorld() == World)
					{
						It.RemoveCurrent();
					}
				}
			}
		});
		PreChanged = FCoreUObjectDelegates::OnPreObjectPropertyChanged.AddLambda([](UObject* Object, const FEditPropertyChain&)
		{
			if (const AActor* Actor = ActorOf(Object))
			{
				PathsBefore.Add(FObjectKey(Actor), FDreamCityLevelSplines::PathOf(*Actor));
			}
		});
		Changed = FCoreUObjectDelegates::OnObjectPropertyChanged.AddLambda([](UObject* Object, const FPropertyChangedEvent& Event)
		{
			if (const AActor* Actor = ActorOf(Object))
			{
				FString Before;
				if (!PathsBefore.RemoveAndCopyValue(FObjectKey(Actor), Before))
				{
					Before = KnownPaths.FindRef(FObjectKey(Actor));
				}
				Remember(*Actor);
				LevelActorChanged(*Actor, Before, Event.ChangeType == EPropertyChangeType::Interactive);
			}
		});
		LabelChanged = FCoreDelegates::OnActorLabelChanged.AddLambda([](AActor* ChangedActor)
		{
			if (const AActor* Actor = ActorOf(ChangedActor))
			{
				const FString Before = KnownPaths.FindRef(FObjectKey(Actor));
				if (Before != FDreamCityLevelSplines::PathOf(*Actor))
				{
					Remember(*Actor);
					LevelActorChanged(*Actor, Before, false);
				}
			}
		});
		if (GEngine)
		{
			BindEngineWatch();
		}
		else
		{
			PostEngineInit = FCoreDelegates::GetOnPostEngineInit().AddLambda([]() { BindEngineWatch(); });
		}
		return true;
	}

	void UnregisterLevelWatch()
	{
		if (!bWatching)
		{
			return;
		}
		bWatching = false;
		FCoreDelegates::GetOnPostEngineInit().Remove(PostEngineInit);
		FEditorDelegates::MapChange.Remove(MapChanged);
		FWorldDelegates::LevelAddedToWorld.Remove(LevelAdded);
		FWorldDelegates::OnWorldCleanup.Remove(WorldCleanup);
		FCoreUObjectDelegates::OnPreObjectPropertyChanged.Remove(PreChanged);
		FCoreUObjectDelegates::OnObjectPropertyChanged.Remove(Changed);
		FCoreDelegates::OnActorLabelChanged.Remove(LabelChanged);
		if (GEngine)
		{
			GEngine->OnActorMoving().Remove(Moving);
			GEngine->OnActorMoved().Remove(Moved);
			GEngine->OnLevelActorAdded().Remove(Added);
			GEngine->OnLevelActorDeleted().Remove(Deleted);
			GEngine->OnLevelActorFolderChanged().Remove(FolderChanged);
		}
		Moving.Reset();
		Moved.Reset();
		Added.Reset();
		Deleted.Reset();
		FolderChanged.Reset();
		PathsBefore.Reset();
		KnownPaths.Reset();
	}
}
