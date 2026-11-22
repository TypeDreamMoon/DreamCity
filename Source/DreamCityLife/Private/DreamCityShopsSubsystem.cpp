// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityShopsSubsystem.h"

#include "DreamCityActor.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityData.h"
#include "DreamCityDoorLocks.h"
#include "DreamCityInteractionSubsystem.h"
#include "Engine/World.h"
#include "EngineUtils.h"

namespace DreamCityShopsSubsystemPrivate
{
	/** How far the hour runs on before the shops are looked at again, h: a minute. */
	constexpr double LookEvery = 1.0 / 60.0;

	/** A shop's say on its doors: open from outside while it is open, locked while it is shut; nothing from inside, nor of a door
	 *  into no shop. */
	class FShopDoors final : public IDreamCityDoorRule
	{
	public:
		explicit FShopDoors(const UWorld* InWorld)
			: World(InWorld)
		{
		}

		virtual TOptional<EDreamCityDoorAccess> Access(const FDreamCityDoorQuery& Query) const override
		{
			if (!Query.City || Query.Kind != EDreamCityDoorKind::Shop || Query.Side == EDreamCityDoorSide::Inside)
			{
				return {};
			}
			const FDreamCityShop* Shop = DreamCity::Life::ShopOfDoor(*Query.City, Query.Connection);
			if (!Shop)
			{
				return {};
			}
			return DreamCity::Life::IsOpen(World.Get(), *Query.City, Shop->Shop, Query.Hour) ? EDreamCityDoorAccess::Open : EDreamCityDoorAccess::Locked;
		}

	private:
		TWeakObjectPtr<const UWorld> World;
	};
}

UDreamCityShopsSubsystem* UDreamCityShopsSubsystem::Get(const UObject* Context)
{
	const UWorld* World = Context ? Context->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UDreamCityShopsSubsystem>() : nullptr;
}

bool UDreamCityShopsSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UDreamCityShopsSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	UDreamCityAgentsSubsystem* Agents = Collection.InitializeDependency<UDreamCityAgentsSubsystem>();
	UDreamCityInteractionSubsystem* Interaction = Collection.InitializeDependency<UDreamCityInteractionSubsystem>();
	DreamCity::Life::SetShopStates(GetWorld(), this);
	if (Interaction)
	{
		Interaction->SetDoorRule(EDreamCityDoorLayer::Shop, MakeShared<DreamCityShopsSubsystemPrivate::FShopDoors>(GetWorld()));
	}
	if (Agents)
	{
		Agents->AddSaved(this);
	}
}

void UDreamCityShopsSubsystem::Deinitialize()
{
	if (UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this))
	{
		Interaction->SetDoorRule(EDreamCityDoorLayer::Shop, nullptr);
	}
	if (UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this))
	{
		Agents->RemoveSaved(this);
	}
	if (DreamCity::Life::ShopStatesOf(GetWorld()) == this)
	{
		DreamCity::Life::SetShopStates(GetWorld(), nullptr);
	}
	Super::Deinitialize();
}

TStatId UDreamCityShopsSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UDreamCityShopsSubsystem, STATGROUP_Tickables);
}

void UDreamCityShopsSubsystem::Tick(const float DeltaTime)
{
	using namespace DreamCityShopsSubsystemPrivate;
	Super::Tick(DeltaTime);
	const UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this);
	if (!Agents)
	{
		return;
	}
	const double Hour = Agents->GetHourOfDay();
	// The first look: nothing told before, nothing to tell.
	if (LookedAt < 0.0 && !bTellAll)
	{
		SeenJump = Agents->GetTimeJump().Serial;
		LookedAt = Hour;
		return;
	}
	// The time jumped, or a save was taken back: every door, once.
	if (Agents->GetTimeJump().Serial != SeenJump || bTellAll)
	{
		SeenJump = Agents->GetTimeJump().Serial;
		LookedAt = Hour;
		bTellAll = false;
		TellDoors(Hour, Hour, /*bAll*/ true);
		return;
	}
	// A minute on: the doors of the shops that opened or shut since, all of them at once.
	double Since = Hour - LookedAt;
	Since = Since < 0.0 ? Since + 24.0 : Since;
	if (Since >= LookEvery)
	{
		TellDoors(LookedAt, Hour, /*bAll*/ false);
		LookedAt = Hour;
	}
}

void UDreamCityShopsSubsystem::TellDoors(const double From, const double To, const bool bAll)
{
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this);
	if (!Interaction)
	{
		return;
	}
	if (bAll)
	{
		Interaction->DoorRulesChanged();
		return;
	}
	for (const UDreamCityData* City : CitiesOfWorld())
	{
		TArray<int32> Doors;
		for (const FDreamCityShop& Shop : DreamCity::Life::ShopsOf(*City))
		{
			// What a game set stands whatever the hour.
			if (Set.Contains(Shop.Shop))
			{
				continue;
			}
			if (DreamCity::Life::IsOpenAt(Shop.Hours, From) != DreamCity::Life::IsOpenAt(Shop.Hours, To))
			{
				Doors.Append(Shop.Doors);
			}
		}
		if (!Doors.IsEmpty())
		{
			DoorsTold += Doors.Num();
			Interaction->DoorRulesChanged(*City, Doors);
		}
	}
}

void UDreamCityShopsSubsystem::TellShop(const UDreamCityData& City, const FDreamCityShopId& Shop)
{
	const FDreamCityShop* Found = DreamCity::Life::FindShop(City, Shop);
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this);
	if (Found && Interaction && !Found->Doors.IsEmpty())
	{
		DoorsTold += Found->Doors.Num();
		Interaction->DoorRulesChanged(City, Found->Doors);
	}
}

TArray<const UDreamCityData*> UDreamCityShopsSubsystem::CitiesOfWorld() const
{
	TArray<const UDreamCityData*> Cities;
	if (const UWorld* World = GetWorld())
	{
		for (TActorIterator<ADreamCityActor> It(World); It; ++It)
		{
			if (It->City)
			{
				Cities.AddUnique(It->City);
			}
		}
	}
	return Cities;
}

void UDreamCityShopsSubsystem::SetShopState(const UDreamCityData& City, const FDreamCityShopId& Shop, const EDreamCityShopState State)
{
	if (!DreamCity::Life::FindShop(City, Shop))
	{
		UE_LOG(LogDreamCityLife, Warning, TEXT("DCL1004: %s has no shop of lot %s to set"), *City.GetName(), *Shop.Lot.ToString());
		return;
	}
	const bool* Was = Set.Find(Shop);
	const TOptional<bool> Before = Was ? TOptional<bool>(*Was) : TOptional<bool>();
	if (State == EDreamCityShopState::Auto)
	{
		Set.Remove(Shop);
	}
	else
	{
		Set.Add(Shop, State == EDreamCityShopState::Open);
	}
	const bool* Now = Set.Find(Shop);
	if ((Now ? TOptional<bool>(*Now) : TOptional<bool>()) != Before)
	{
		TellShop(City, Shop);
	}
}

EDreamCityShopState UDreamCityShopsSubsystem::GetShopState(const FDreamCityShopId& Shop) const
{
	const bool* Found = Set.Find(Shop);
	return !Found ? EDreamCityShopState::Auto : *Found ? EDreamCityShopState::Open : EDreamCityShopState::Closed;
}

void UDreamCityShopsSubsystem::HoldOpen(const UDreamCityData& City, const FDreamCityShopId& Shop, const bool bHold)
{
	if (!DreamCity::Life::FindShop(City, Shop))
	{
		UE_LOG(LogDreamCityLife, Warning, TEXT("DCL1004: %s has no shop of lot %s to hold open"), *City.GetName(), *Shop.Lot.ToString());
		return;
	}
	if (bHold)
	{
		Held.Add(Shop);
	}
	else
	{
		Held.Remove(Shop);
	}
}

bool UDreamCityShopsSubsystem::IsHeldOpen(const FDreamCityShopId& Shop) const
{
	return Held.Contains(Shop);
}

bool UDreamCityShopsSubsystem::IsOpenNow(const UDreamCityData& City, const FDreamCityShopId& Shop) const
{
	const UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this);
	return DreamCity::Life::IsOpen(GetWorld(), City, Shop, Agents ? Agents->GetHourOfDay() : 12.0);
}

TOptional<bool> UDreamCityShopsSubsystem::StateOf(const UDreamCityData& City, const FDreamCityShopId& Shop) const
{
	const bool* Found = Set.Find(Shop);
	return Found ? TOptional<bool>(*Found) : TOptional<bool>();
}

FInstancedStruct UDreamCityShopsSubsystem::CaptureAgents() const
{
	FDreamCityShopsSaved Saved;
	for (const TPair<FDreamCityShopId, bool>& Each : Set)
	{
		(Each.Value ? Saved.Open : Saved.Closed).Add(Each.Key);
	}
	return FInstancedStruct::Make(Saved);
}

void UDreamCityShopsSubsystem::RestoreAgents(const FInstancedStruct& State)
{
	Set.Reset();
	if (const FDreamCityShopsSaved* Saved = State.GetPtr<FDreamCityShopsSaved>())
	{
		for (const FDreamCityShopId& Shop : Saved->Open)
		{
			Set.Add(Shop, true);
		}
		for (const FDreamCityShopId& Shop : Saved->Closed)
		{
			Set.Add(Shop, false);
		}
	}
	// What a city no longer has goes as it is next asked of; every door told again.
	bTellAll = true;
}
