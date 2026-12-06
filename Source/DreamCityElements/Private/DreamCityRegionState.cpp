// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityRegionState.h"

#include "Engine/World.h"
#include "UObject/ObjectKey.h"

namespace DreamCityRegionsPrivate
{
	TMap<TObjectKey<UWorld>, IDreamCityRegionState*>& States()
	{
		static TMap<TObjectKey<UWorld>, IDreamCityRegionState*> Kept;
		return Kept;
	}
}

namespace DreamCity::Regions
{
	void SetState(const UWorld& World, IDreamCityRegionState* State)
	{
		check(IsInGameThread());
		TMap<TObjectKey<UWorld>, IDreamCityRegionState*>& States = DreamCityRegionsPrivate::States();
		// The worlds gone let go of.
		for (auto It = States.CreateIterator(); It; ++It)
		{
			if (!It.Key().ResolveObjectPtr())
			{
				It.RemoveCurrent();
			}
		}
		if (State)
		{
			States.Add(TObjectKey<UWorld>(&World), State);
		}
		else
		{
			States.Remove(TObjectKey<UWorld>(&World));
		}
		TellChanged(World);
	}

	IDreamCityRegionState* StateOf(const UWorld& World)
	{
		IDreamCityRegionState* const* State = DreamCityRegionsPrivate::States().Find(TObjectKey<UWorld>(&World));
		return State ? *State : nullptr;
	}

	bool IsOpen(const UWorld& World, const FName Region)
	{
		const IDreamCityRegionState* State = StateOf(World);
		return !State || Region.IsNone() || State->IsRegionOpen(Region);
	}

	bool IsBlockadeClosed(const UWorld& World, const FDreamCityId& Blockade)
	{
		const IDreamCityRegionState* State = StateOf(World);
		return State && Blockade.IsValid() && State->IsBlockadeClosed(Blockade);
	}

	TMulticastDelegate<void(const UWorld&)>& OnChanged()
	{
		static TMulticastDelegate<void(const UWorld&)> Listeners;
		return Listeners;
	}

	void TellChanged(const UWorld& World)
	{
		check(IsInGameThread());
		OnChanged().Broadcast(World);
	}
}
