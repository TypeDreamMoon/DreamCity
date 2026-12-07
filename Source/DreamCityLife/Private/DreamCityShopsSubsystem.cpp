// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityShopsSubsystem.h"

#include "DreamCityActor.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityAmbience.h"
#include "DreamCityCrowdComponent.h"
#include "DreamCityData.h"
#include "DreamCityDoorLocks.h"
#include "DreamCityInteractionSubsystem.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"

namespace DreamCityShopsSubsystemPrivate
{
	/** How far the hour runs on before the shops are looked at again, h: a minute. */
	constexpr double LookEvery = 1.0 / 60.0;

	/** The library's shutter's slats' material, and the same down whatever its shop's hours (Life.md, Shutters). */
	constexpr const TCHAR* ShutterMaterial = TEXT("/DreamCity/Kits/Materials/MI_Shutter.MI_Shutter");
	constexpr const TCHAR* ShutterDownMaterial = TEXT("/DreamCity/Kits/Materials/MI_ShutterDown.MI_ShutterDown");

	/** An asset's object path, Package.Name, from what a city names it by: its package's path alone, or the whole. */
	FString ObjectPathOf(const FString& Named)
	{
		return Named.Contains(TEXT(".")) ? Named : Named + TEXT(".") + FPackageName::GetShortName(Named);
	}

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
			if (DreamCity::Life::IsOpen(World.Get(), *Query.City, Shop->Shop, Query.Hour))
			{
				return EDreamCityDoorAccess::Open;
			}
			// Shut: but to its staff at work, before it opens and after it shuts.
			const UDreamCityShopsSubsystem* Shops = World.IsValid() ? World->GetSubsystem<UDreamCityShopsSubsystem>() : nullptr;
			return Shops && Shops->IsOnShift(*Query.City, Shop->Shop, Query.User, Query.Hour) ? EDreamCityDoorAccess::Open : EDreamCityDoorAccess::Locked;
		}

	private:
		TWeakObjectPtr<const UWorld> World;
	};
}

const FName UDreamCityShopsSubsystem::ShuttersOwner(TEXT("Life.Shutters"));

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
	// Every shop open at every hour now, or by its hours again: every door and the shutters, at once.
	const bool bAllOpen = DreamCity::Ambience::ShopsAlwaysOpen(GetWorld());
	if (bAllOpen != bAllOpenSeen)
	{
		bAllOpenSeen = bAllOpen;
		SeenJump = Agents->GetTimeJump().Serial;
		LookedAt = Hour;
		TellDoors(Hour, Hour, /*bAll*/ true);
		DrawShuttersOtherwise(Hour);
		return;
	}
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
	// A minute on: the doors of the shops that opened or shut since, all of them at once; and the shutters a game has
	// otherwise.
	double Since = Hour - LookedAt;
	Since = Since < 0.0 ? Since + 24.0 : Since;
	if (Since >= LookEvery)
	{
		TellDoors(LookedAt, Hour, /*bAll*/ false);
		DrawShuttersOtherwise(Hour);
		LookedAt = Hour;
	}
}

const TArray<UDreamCityShopsSubsystem::FShutterPiece>* UDreamCityShopsSubsystem::ShuttersOf(const UDreamCityData& City, const FDreamCityId& Lot)
{
	TMap<FDreamCityId, TArray<FShutterPiece>>* Of = Shutters.Find(&City);
	if (!Of)
	{
		// Every piece of the city shown by its shop's hours, by its lot.
		Of = &Shutters.Add(&City);
		for (const FDreamCityInstanceGroup& Group : City.Instances)
		{
			if (Group.Shown != EDreamCityShown::Closed && Group.Shown != EDreamCityShown::Open)
			{
				continue;
			}
			for (int32 Index = 0; Index < Group.Instances.Num() && Index < Group.Lots.Num(); ++Index)
			{
				FShutterPiece& Piece = Of->FindOrAdd(Group.Lots[Index]).AddDefaulted_GetRef();
				Piece.Piece = Group.Instances[Index];
				Piece.Mesh = Group.Mesh;
				Piece.Materials = Group.Materials;
				Piece.bWhileShut = Group.Shown == EDreamCityShown::Closed;
			}
		}
	}
	return Of->Find(Lot);
}

void UDreamCityShopsSubsystem::DrawShutters(const UDreamCityData& City, const FDreamCityShopId& Shop, const double Hour)
{
	using namespace DreamCityShopsSubsystemPrivate;
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this);
	const FDreamCityShop* Found = DreamCity::Life::FindShop(City, Shop);
	const TArray<FShutterPiece>* Pieces = Found && Interaction ? ShuttersOf(City, Shop.Lot) : nullptr;
	if (!Pieces)
	{
		return;
	}
	// What its material has it -- by its hours, or open at every hour where the ambience says so and the materials know it --
	// and what it is: open as a game set it, or held open by a room.
	const bool bByHours = DreamCity::Life::IsOpenAt(Found->Hours, Hour)
		|| (DreamCity::Ambience::ShopsAlwaysOpen(GetWorld()) && DreamCity::Ambience::MaterialsKnowShopsAlwaysOpen());
	const bool bUp = DreamCity::Life::IsOpen(GetWorld(), City, Shop, Hour) || Held.Contains(Shop);
	for (const FShutterPiece& Piece : *Pieces)
	{
		const bool bShown = Piece.bWhileShut ? !bUp : bUp;
		const bool bAsDrawn = Piece.bWhileShut ? !bByHours : bByHours;
		const TPair<TObjectKey<UDreamCityData>, FDreamCityId> Key(&City, Piece.Piece);
		const EShutterDrawn* Was = Drawn.Find(Key);
		if (bShown == bAsDrawn)
		{
			// As its hours have it: put back what was drawn otherwise.
			if (Was)
			{
				Interaction->RestorePiece(City, Piece.Piece);
				Drawn.Remove(Key);
			}
			continue;
		}
		if (!bShown)
		{
			if (!Was || *Was != EShutterDrawn::Hidden)
			{
				if (Was)
				{
					Interaction->RestorePiece(City, Piece.Piece);
				}
				if (Interaction->HidePiece(City, Piece.Piece, ShuttersOwner))
				{
					Drawn.Add(Key, EShutterDrawn::Hidden);
				}
			}
			continue;
		}
		// Shown against its hours: a shutter drawn down in the steel that keeps no hours. What is out while a shop is open
		// cannot be drawn out against them, its material its own.
		if (!Piece.bWhileShut || (Was && *Was == EShutterDrawn::Down))
		{
			continue;
		}
		UStaticMesh* Mesh = Piece.Mesh.IsEmpty() ? nullptr : LoadObject<UStaticMesh>(nullptr, *ObjectPathOf(Piece.Mesh));
		if (!Mesh)
		{
			continue;
		}
		TArray<UMaterialInterface*> Materials;
		for (int32 Slot = 0; Slot < Mesh->GetStaticMaterials().Num(); ++Slot)
		{
			UMaterialInterface* Material = Piece.Materials.IsValidIndex(Slot) && !Piece.Materials[Slot].IsEmpty()
				? LoadObject<UMaterialInterface>(nullptr, *ObjectPathOf(Piece.Materials[Slot])) : Mesh->GetMaterial(Slot);
			if (Material && Material->GetPathName() == ShutterMaterial)
			{
				Material = LoadObject<UMaterialInterface>(nullptr, ShutterDownMaterial);
			}
			Materials.Add(Material);
		}
		if (Was)
		{
			Interaction->RestorePiece(City, Piece.Piece);
		}
		if (Interaction->ReskinPiece(City, Piece.Piece, Mesh, Materials, ShuttersOwner))
		{
			Drawn.Add(Key, EShutterDrawn::Down);
		}
	}
}

void UDreamCityShopsSubsystem::DrawShuttersOtherwise(const double Hour)
{
	// A new round put every piece back.
	if (const UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this))
	{
		if (Agents->GetRound() != DrawnRound)
		{
			DrawnRound = Agents->GetRound();
			Drawn.Reset();
		}
	}
	// Every shop open at every hour where the materials draw them by their hours alone: every shop's, open over its material.
	const bool bAllOver = DreamCity::Ambience::ShopsAlwaysOpen(GetWorld()) && !DreamCity::Ambience::MaterialsKnowShopsAlwaysOpen();
	if (Set.IsEmpty() && Held.IsEmpty() && Drawn.IsEmpty() && !bAllOver)
	{
		return;
	}
	for (const UDreamCityData* City : CitiesOfWorld())
	{
		TSet<FDreamCityShopId> Shops;
		Shops.Append(Held);
		if (bAllOver)
		{
			for (const FDreamCityShop& Shop : DreamCity::Life::ShopsOf(*City))
			{
				Shops.Add(Shop.Shop);
			}
		}
		for (const TPair<FDreamCityShopId, bool>& Each : Set)
		{
			Shops.Add(Each.Key);
		}
		for (const TPair<TPair<TObjectKey<UDreamCityData>, FDreamCityId>, EShutterDrawn>& Each : Drawn)
		{
			if (Each.Key.Key == TObjectKey<UDreamCityData>(City))
			{
				// The shop of the lot whose piece it is.
				for (const TPair<FDreamCityId, TArray<FShutterPiece>>& Lot : Shutters.FindRef(City))
				{
					if (Lot.Value.ContainsByPredicate([&Each](const FShutterPiece& Piece) { return Piece.Piece == Each.Key.Value; }))
					{
						FDreamCityShopId Shop;
						Shop.Lot = Lot.Key;
						Shops.Add(Shop);
					}
				}
			}
		}
		for (const FDreamCityShopId& Shop : Shops)
		{
			DrawShutters(*City, Shop, Hour);
		}
	}
}

int32 UDreamCityShopsSubsystem::NumShuttersHidden() const
{
	int32 Count = 0;
	for (const TPair<TPair<TObjectKey<UDreamCityData>, FDreamCityId>, EShutterDrawn>& Each : Drawn)
	{
		Count += Each.Value == EShutterDrawn::Hidden ? 1 : 0;
	}
	return Count;
}

int32 UDreamCityShopsSubsystem::NumShuttersDown() const
{
	return Drawn.Num() - NumShuttersHidden();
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
	// Open at every hour: none opens or shuts by its hours.
	if (DreamCity::Ambience::ShopsAlwaysOpen(GetWorld()))
	{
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
		const UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this);
		DrawShutters(City, Shop, Agents ? Agents->GetHourOfDay() : 12.0);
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
	const UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this);
	DrawShutters(City, Shop, Agents ? Agents->GetHourOfDay() : 12.0);
}

bool UDreamCityShopsSubsystem::IsHeldOpen(const FDreamCityShopId& Shop) const
{
	return Held.Contains(Shop);
}

bool UDreamCityShopsSubsystem::IsOnShift(const UDreamCityData& City, const FDreamCityShopId& Shop, const FDreamCitySpotUser& User, const double Hour) const
{
	const UDreamCityCrowdComponent* Crowd = User.Kind == EDreamCitySpotUserKind::Person ? Cast<UDreamCityCrowdComponent>(User.Object.Get()) : nullptr;
	return Crowd && Crowd->City == &City && Crowd->IsOnShift(User.Number, Shop, Hour);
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

namespace DreamCity::Life
{
	void NameShutterAssets(const TFunctionRef<void(const FString& Path)> Name)
	{
		Name(DreamCityShopsSubsystemPrivate::ShutterMaterial);
		Name(DreamCityShopsSubsystemPrivate::ShutterDownMaterial);
	}
}
