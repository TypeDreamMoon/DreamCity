// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityReevaluation.h"

#if WITH_EDITOR

#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CoreDelegates.h"
#include "UObject/UObjectIterator.h"

namespace DreamCityReevaluationPrivate
{
	TFunction<void(ADreamCityActor&)> Handler;
	TArray<TWeakObjectPtr<ADreamCityActor>> Dirty;
	FDelegateHandle EndFrame;

	/** The end of every frame flushes, from the first city ever marked on. */
	void Listen()
	{
		if (!EndFrame.IsValid())
		{
			EndFrame = FCoreDelegates::OnEndFrame.AddLambda([]()
			{
				if (!Dirty.IsEmpty())
				{
					DreamCity::Reevaluation::Flush();
				}
			});
		}
	}
}

namespace DreamCity::Reevaluation
{
	TFunction<void(ADreamCityActor&)> SetHandler(TFunction<void(ADreamCityActor&)> InHandler)
	{
		using namespace DreamCityReevaluationPrivate;
		TFunction<void(ADreamCityActor&)> Before = MoveTemp(Handler);
		Handler = MoveTemp(InHandler);
		return Before;
	}

	void MarkDirty(const UDreamCityOverrides& Overrides)
	{
		for (TObjectIterator<ADreamCityActor> It; It; ++It)
		{
			ADreamCityActor* City = *It;
			const UWorld* World = IsValid(City) && !City->IsTemplate() ? City->GetWorld() : nullptr;
			if (World && World->WorldType == EWorldType::Editor && City->Overrides == &Overrides && City->bRemakeWhenOverridesChange)
			{
				MarkDirty(*City);
			}
		}
	}

	void MarkDirty(ADreamCityActor& City)
	{
		using namespace DreamCityReevaluationPrivate;
		Dirty.AddUnique(&City);
		Listen();
	}

	int32 MarkReaders(const UWorld& World, const TConstArrayView<FString> ActorPaths, const bool bInteractive)
	{
		if (World.WorldType != EWorldType::Editor)
		{
			return 0;
		}
		int32 Marked = 0;
		for (TActorIterator<ADreamCityActor> It(const_cast<UWorld*>(&World)); It; ++It)
		{
			ADreamCityActor* City = *It;
			if (!City->City || !ActorPaths.ContainsByPredicate([City](const FString& Path) { return City->City->Reads(Path); }))
			{
				continue;
			}
			if (!City->bRemakeWhenLevelChanges)
			{
				if (!bInteractive)
				{
					TellUnfollowed(*City);
				}
				continue;
			}
			if (bInteractive && !City->bPreview)
			{
				continue;
			}
			MarkDirty(*City);
			++Marked;
		}
		return Marked;
	}

	TFunction<void(ADreamCityActor&)> UnfollowedHandler;

	TFunction<void(ADreamCityActor&)> SetUnfollowedHandler(TFunction<void(ADreamCityActor&)> Told)
	{
		using namespace DreamCityReevaluationPrivate;
		TFunction<void(ADreamCityActor&)> Previous = MoveTemp(UnfollowedHandler);
		UnfollowedHandler = MoveTemp(Told);
		return Previous;
	}

	void TellUnfollowed(ADreamCityActor& City)
	{
		if (UnfollowedHandler)
		{
			UnfollowedHandler(City);
		}
	}

	int32 NumDirty()
	{
		using namespace DreamCityReevaluationPrivate;
		return Dirty.Num();
	}

	int32 Flush()
	{
		using namespace DreamCityReevaluationPrivate;
		const TArray<TWeakObjectPtr<ADreamCityActor>> Marked = MoveTemp(Dirty);
		Dirty.Reset();
		int32 Made = 0;
		for (const TWeakObjectPtr<ADreamCityActor>& Each : Marked)
		{
			if (ADreamCityActor* City = Each.Get(); City && Handler)
			{
				Handler(*City);
				++Made;
			}
		}
		return Made;
	}
}

#endif
