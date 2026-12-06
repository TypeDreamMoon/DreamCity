// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityInteriorsSubsystem.h"

#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityInteractionSubsystem.h"
#include "DreamCityInteriorComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"

namespace DreamCityInteriorsSubsystemPrivate
{
	/** The interiors' layer of a world's doors: what its room components say. */
	class FInteriorDoorRule final : public IDreamCityDoorRule
	{
	public:
		explicit FInteriorDoorRule(const UDreamCityInteriorsSubsystem& InOwner)
			: Owner(&InOwner)
		{
		}

		virtual TOptional<EDreamCityDoorAccess> Access(const FDreamCityDoorQuery& Query) const override
		{
			const UDreamCityInteriorsSubsystem* Interiors = Owner.Get();
			return Interiors ? Interiors->AccessOf(Query) : TOptional<EDreamCityDoorAccess>();
		}

	private:
		TWeakObjectPtr<const UDreamCityInteriorsSubsystem> Owner;
	};
}

UDreamCityInteriorsSubsystem* UDreamCityInteriorsSubsystem::Get(const UObject* Context)
{
	const UWorld* World = Context ? Context->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UDreamCityInteriorsSubsystem>() : nullptr;
}

bool UDreamCityInteriorsSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE || WorldType == EWorldType::GamePreview || WorldType == EWorldType::GameRPC;
}

void UDreamCityInteriorsSubsystem::Add(UDreamCityInteriorComponent& Component)
{
	Components.RemoveAll([](const TWeakObjectPtr<UDreamCityInteriorComponent>& Each) { return !Each.IsValid(); });
	Components.AddUnique(&Component);
	if (!Rule)
	{
		if (UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this))
		{
			Rule = MakeShared<DreamCityInteriorsSubsystemPrivate::FInteriorDoorRule>(*this);
			Interaction->SetDoorRule(EDreamCityDoorLayer::Interior, Rule);
		}
	}
}

void UDreamCityInteriorsSubsystem::Remove(UDreamCityInteriorComponent& Component)
{
	Components.Remove(&Component);
	Components.RemoveAll([](const TWeakObjectPtr<UDreamCityInteriorComponent>& Each) { return !Each.IsValid(); });
	if (Components.IsEmpty() && Rule)
	{
		if (UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this))
		{
			Interaction->SetDoorRule(EDreamCityDoorLayer::Interior, nullptr);
		}
		Rule.Reset();
	}
}

TOptional<EDreamCityDoorAccess> UDreamCityInteriorsSubsystem::AccessOf(const FDreamCityDoorQuery& Query) const
{
	for (const TWeakObjectPtr<UDreamCityInteriorComponent>& Each : Components)
	{
		if (const UDreamCityInteriorComponent* Component = Each.Get())
		{
			const TOptional<EDreamCityDoorAccess> Said = Component->AccessOf(Query);
			if (Said.IsSet())
			{
				return Said;
			}
		}
	}
	return {};
}

void UDreamCityInteriorsSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	// Each city actor whose city has rooms, one room component, which begins as it is registered in play.
	for (TActorIterator<ADreamCityActor> It(&InWorld); It; ++It)
	{
		ADreamCityActor* Actor = *It;
		if (!Actor->City || Actor->City->Rooms.IsEmpty() || Actor->FindComponentByClass<UDreamCityInteriorComponent>())
		{
			continue;
		}
		UDreamCityInteriorComponent* Component = NewObject<UDreamCityInteriorComponent>(Actor, NAME_None, RF_Transient);
		Component->City = Actor->City;
		Component->RegisterComponent();
	}
}

void UDreamCityInteriorsSubsystem::Deinitialize()
{
	if (Rule)
	{
		if (UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this))
		{
			Interaction->SetDoorRule(EDreamCityDoorLayer::Interior, nullptr);
		}
		Rule.Reset();
	}
	Components.Reset();
	Super::Deinitialize();
}
