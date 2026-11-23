// Copyright DreamMoon. All Rights Reserved.

#include "DreamCitySplineActor.h"

#include "Components/SplineComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"

#define LOCTEXT_NAMESPACE "DreamCitySplineActor"

FOnDreamCitySourceIssued UDreamCitySourceRegistry::OnIssued;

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

#if WITH_EDITOR
void ADreamCitySplineActor::PostEditUndo()
{
	Super::PostEditUndo();
	Undone();
}

void ADreamCitySplineActor::PostEditUndo(TSharedPtr<ITransactionObjectAnnotation> TransactionAnnotation)
{
	// An actor undone with an annotation is not told the other way.
	Super::PostEditUndo(TransactionAnnotation);
	Undone();
}

void ADreamCitySplineActor::Undone()
{
	if (UDreamCitySourceRegistry* Registry = GetWorld() && !IsTemplate() ? GetWorld()->GetSubsystem<UDreamCitySourceRegistry>() : nullptr)
	{
		Registry->Reindex();
	}
	// An identity, a point or a place put back is a change to the road: what follows it follows.
	FPropertyChangedEvent Event(FindFProperty<FProperty>(StaticClass(), GET_MEMBER_NAME_CHECKED(ADreamCitySplineActor, SourceId)), EPropertyChangeType::ValueSet);
	FCoreUObjectDelegates::OnObjectPropertyChanged.Broadcast(this, Event);
}

void ADreamCitySplineActor::PostEditImport()
{
	Super::PostEditImport();
	// Pasted -- which is how the editor duplicates too -- the road came without the original's id, which copying never
	// takes along, and was given its own when it registered, before its properties were in: held again under what they
	// say now, and said, as for any copy. Issuing it another, Register says so itself.
	if (UDreamCitySourceRegistry* Registry = GetWorld() && !IsTemplate() ? GetWorld()->GetSubsystem<UDreamCitySourceRegistry>() : nullptr)
	{
		const FGuid Held = SourceId;
		Registry->Unregister(*this);
		Registry->Register(*this);
		if (SourceId == Held)
		{
			UDreamCitySourceRegistry::OnIssued.Broadcast(*this, FGuid());
		}
	}
}

void ADreamCitySplineActor::IdentityChanged()
{
	FPropertyChangedEvent Event(FindFProperty<FProperty>(StaticClass(), GET_MEMBER_NAME_CHECKED(ADreamCitySplineActor, SourceId)), EPropertyChangeType::ValueSet);
	PostEditChangeProperty(Event);
}

void ADreamCitySplineActor::IssueNewIdentity()
{
	UDreamCitySourceRegistry* Registry = GetWorld() ? GetWorld()->GetSubsystem<UDreamCitySourceRegistry>() : nullptr;
	if (!Registry || IsTemplate())
	{
		return;
	}
	const int32 Transaction = GEngine ? GEngine->BeginTransaction(TEXT("DreamCity"), LOCTEXT("IssueNewIdentity", "Give a Road a New Identity"), this) : INDEX_NONE;
	Registry->Reissue(*this);
	IdentityChanged();
	if (Transaction != INDEX_NONE)
	{
		GEngine->EndTransaction();
	}
}

void ADreamCitySplineActor::TakeIdentityFrom(ADreamCitySplineActor& From)
{
	UDreamCitySourceRegistry* Registry = GetWorld() ? GetWorld()->GetSubsystem<UDreamCitySourceRegistry>() : nullptr;
	if (!Registry || &From == this || From.GetWorld() != GetWorld() || !From.SourceId.IsValid())
	{
		return;
	}
	const int32 Transaction = GEngine ? GEngine->BeginTransaction(TEXT("DreamCity"), LOCTEXT("TakeIdentity", "Give a Road Another Road's Identity"), this) : INDEX_NONE;
	const FGuid Taken = From.SourceId;
	// From gives the id up first, so it is free when this road takes it.
	Registry->Reissue(From);
	Registry->Unregister(*this);
	Modify();
	SourceId = Taken;
	Registry->Register(*this);
	From.IdentityChanged();
	IdentityChanged();
	if (Transaction != INDEX_NONE)
	{
		GEngine->EndTransaction();
	}
}
#endif

void ADreamCitySplineActor::PostDuplicate(const EDuplicateMode::Type DuplicateMode)
{
	Super::PostDuplicate(DuplicateMode);
	// Duplicated alone, the road is a new one; in a world duplicated whole, or for play, it is the same road.
	bCopied = DuplicateMode == EDuplicateMode::Normal;
	// A copy made by code holds the original's id until it gives it up here. A pasted road is told it was duplicated too,
	// after it registered with an id of its own: that one it keeps.
	const UDreamCitySourceRegistry* Registry = GetWorld() ? GetWorld()->GetSubsystem<UDreamCitySourceRegistry>() : nullptr;
	if (bCopied && !(Registry && Registry->Find(SourceId).Contains(this)))
	{
		SourceId.Invalidate();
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
	const FGuid Before = Actor.SourceId;
	const bool bCopy = Before.IsValid() || Actor.bCopied;
	Actor.bCopied = false;
	Reissue(Actor);
	if (bCopy)
	{
		OnIssued.Broadcast(Actor, Before);
	}
}

void UDreamCitySourceRegistry::Reissue(ADreamCitySplineActor& Actor)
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

void UDreamCitySourceRegistry::Reindex()
{
	Actors.Reset();
	for (TActorIterator<ADreamCitySplineActor> It(GetWorld()); It; ++It)
	{
		if (It->SourceId.IsValid())
		{
			Actors.FindOrAdd(It->SourceId).Add(*It);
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

#undef LOCTEXT_NAMESPACE
