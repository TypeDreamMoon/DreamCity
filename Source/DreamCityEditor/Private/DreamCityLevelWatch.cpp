// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityLevelWatch.h"

#include "Components/ActorComponent.h"
#include "DreamCityActor.h"
#include "DreamCityCellActor.h"
#include "DreamCityLevelSplines.h"
#include "DreamCityReevaluation.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "UObject/ObjectKey.h"
#include "UObject/UObjectGlobals.h"

namespace DreamCityLevelWatchPrivate
{
	FDelegateHandle PreChanged;
	FDelegateHandle Changed;
	FDelegateHandle Moving;
	FDelegateHandle Moved;
	FDelegateHandle Added;
	FDelegateHandle Deleted;
	FDelegateHandle FolderChanged;

	/** Where an actor stood before a property of it changes: a renamed spline was read where it was. */
	TMap<FObjectKey, FString> PathsBefore;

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

	void RegisterLevelWatch()
	{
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
				PathsBefore.RemoveAndCopyValue(FObjectKey(Actor), Before);
				LevelActorChanged(*Actor, Before, Event.ChangeType == EPropertyChangeType::Interactive);
			}
		});
		if (!GEngine)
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
				LevelActorChanged(*Watched, FString(), false);
			}
		});
		Added = GEngine->OnLevelActorAdded().AddLambda([](AActor* Actor)
		{
			if (const AActor* Watched = ActorOf(Actor))
			{
				LevelActorChanged(*Watched, FString(), false);
			}
		});
		Deleted = GEngine->OnLevelActorDeleted().AddLambda([](AActor* Actor)
		{
			if (const AActor* Watched = ActorOf(Actor))
			{
				LevelActorChanged(*Watched, FString(), false);
			}
		});
		FolderChanged = GEngine->OnLevelActorFolderChanged().AddLambda([](const AActor* Actor, const FName OldFolder)
		{
			if (const AActor* Watched = ActorOf(Actor))
			{
				const FString Folder = FDreamCityLevelSplines::Normalize(OldFolder.ToString());
				const FString Label = Watched->GetActorLabel();
				LevelActorChanged(*Watched, Folder.IsEmpty() ? Label : Folder + TEXT("/") + Label, false);
			}
		});
	}

	void UnregisterLevelWatch()
	{
		FCoreUObjectDelegates::OnPreObjectPropertyChanged.Remove(PreChanged);
		FCoreUObjectDelegates::OnObjectPropertyChanged.Remove(Changed);
		if (GEngine)
		{
			GEngine->OnActorMoving().Remove(Moving);
			GEngine->OnActorMoved().Remove(Moved);
			GEngine->OnLevelActorAdded().Remove(Added);
			GEngine->OnLevelActorDeleted().Remove(Deleted);
			GEngine->OnLevelActorFolderChanged().Remove(FolderChanged);
		}
		PathsBefore.Reset();
	}
}
