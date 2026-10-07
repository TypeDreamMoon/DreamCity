// Copyright DreamMoon. All Rights Reserved.

#include "DreamCitySplineActor.h"

#include "Components/SplineComponent.h"
#include "Engine/World.h"

ADreamCitySplineActor::ADreamCitySplineActor()
{
	Spline = CreateDefaultSubobject<USplineComponent>(TEXT("Spline"));
	RootComponent = Spline;
	PrimaryActorTick.bCanEverTick = false;
#if WITH_EDITORONLY_DATA
	// A city reads its splines whole: in a partitioned world they are always loaded.
	bIsSpatiallyLoaded = false;
#endif
}

void ADreamCitySplineActor::PostRegisterAllComponents()
{
	Super::PostRegisterAllComponents();
	UWorld* World = GetWorld();
	if (!IsTemplate() && World)
	{
		if (UDreamCitySourceRegistry* Registry = World->GetSubsystem<UDreamCitySourceRegistry>())
		{
			Registry->Register(*this);
		}
	}
}

void ADreamCitySplineActor::UnregisterAllComponents(const bool bForReregister)
{
	if (!bForReregister && !IsTemplate())
	{
		if (UWorld* World = GetWorld())
		{
			if (UDreamCitySourceRegistry* Registry = World->GetSubsystem<UDreamCitySourceRegistry>())
			{
				Registry->Unregister(*this);
			}
		}
	}
	Super::UnregisterAllComponents(bForReregister);
}

void UDreamCitySourceRegistry::Issue(ADreamCitySplineActor& Actor)
{
	Unregister(Actor);
	Actor.Modify();
	Actor.SourceId = FGuid::NewGuid();
	Actors.FindOrAdd(Actor.SourceId).Add(&Actor);
}

void UDreamCitySourceRegistry::Register(ADreamCitySplineActor& Actor)
{
	if (!Actor.SourceId.IsValid())
	{
		Issue(Actor);
		return;
	}
	TArray<TWeakObjectPtr<ADreamCitySplineActor>>& Holders = Actors.FindOrAdd(Actor.SourceId);
	Holders.RemoveAll([](const TWeakObjectPtr<ADreamCitySplineActor>& Holder) { return !Holder.IsValid(); });
	if (Holders.Contains(&Actor))
	{
		return;
	}
	const bool bLoaded = Actor.HasAnyFlags(RF_WasLoaded);
	ADreamCitySplineActor* Made = nullptr;
	for (const TWeakObjectPtr<ADreamCitySplineActor>& Holder : Holders)
	{
		if (!Holder->HasAnyFlags(RF_WasLoaded))
		{
			Made = Holder.Get();
		}
	}
	if (Holders.IsEmpty() || (bLoaded && !Made))
	{
		// The id is free, or every holder came from disk as this one did: kept, and reported when compiled.
		Holders.Add(&Actor);
	}
	else if (!bLoaded)
	{
		Issue(Actor);
	}
	else
	{
		// This one came from disk and a holder was made in this session: the holder gives way.
		Holders.Add(&Actor);
		Issue(*Made);
	}
}

void UDreamCitySourceRegistry::Unregister(const ADreamCitySplineActor& Actor)
{
	for (auto It = Actors.CreateIterator(); It; ++It)
	{
		It.Value().RemoveAll([&Actor](const TWeakObjectPtr<ADreamCitySplineActor>& Holder) { return !Holder.IsValid() || Holder.Get() == &Actor; });
		if (It.Value().IsEmpty())
		{
			It.RemoveCurrent();
		}
	}
}

TArray<ADreamCitySplineActor*> UDreamCitySourceRegistry::Find(const FGuid& Id) const
{
	TArray<ADreamCitySplineActor*> Found;
	if (const TArray<TWeakObjectPtr<ADreamCitySplineActor>>* Holders = Actors.Find(Id))
	{
		for (const TWeakObjectPtr<ADreamCitySplineActor>& Holder : *Holders)
		{
			if (Holder.IsValid())
			{
				Found.Add(Holder.Get());
			}
		}
	}
	return Found;
}
