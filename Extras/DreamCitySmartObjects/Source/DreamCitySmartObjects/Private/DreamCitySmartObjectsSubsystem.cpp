// Copyright DreamMoon. All Rights Reserved.

#include "DreamCitySmartObjectsSubsystem.h"

#include "DreamCityData.h"
#include "DreamCityInteractionSubsystem.h"
#include "DreamCitySmartObjects.h"
#include "DreamCitySpots.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "SmartObjectDefinition.h"
#include "SmartObjectSubsystem.h"

namespace DreamCitySmartObjectsSubsystemPrivate
{
	/** How often the points within reach are looked for again, s: in between, those made are shown the table each frame. */
	constexpr double LookEvery = 0.2;

	/** How much further than Radius one made stays, cm: one at the edge not made and let go of frame after frame. */
	constexpr double Keep = 500.0;

	FAutoConsoleCommandWithWorld ReportCommand(TEXT("DreamCity.SmartObjects.Report"), TEXT("Says how many of the world's Dream City points are Smart Objects now, and how many held through them."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			const UDreamCitySmartObjectsSubsystem* Subsystem = UDreamCitySmartObjectsSubsystem::Get(World);
			UE_LOG(LogDreamCitySmartObjects, Display, TEXT("%s"), Subsystem ? *Subsystem->Report() : TEXT("No Dream City Smart Objects in this world."));
		}));
}

UDreamCitySmartObjectsSubsystem* UDreamCitySmartObjectsSubsystem::Get(const UObject* Context)
{
	const UWorld* World = Context ? Context->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UDreamCitySmartObjectsSubsystem>() : nullptr;
}

bool UDreamCitySmartObjectsSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UDreamCitySmartObjectsSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Collection.InitializeDependency<USmartObjectSubsystem>();
	Collection.InitializeDependency<UDreamCityInteractionSubsystem>();
	Super::Initialize(Collection);
	const UDreamCitySmartObjectsSettings* Settings = GetDefault<UDreamCitySmartObjectsSettings>();
	Radius = Settings->Radius;
	MaxPerFrame = Settings->MaxPerFrame;
}

void UDreamCitySmartObjectsSubsystem::Deinitialize()
{
	USmartObjectSubsystem* Objects_ = Engine();
	TArray<FDreamCitySpotRef> Made;
	Objects.GetKeys(Made);
	for (const FDreamCitySpotRef& Spot : Made)
	{
		Unmake(Objects_, Interaction(), Spot);
	}
	Objects.Reset();
	ByHandle.Reset();
	Super::Deinitialize();
}

TStatId UDreamCitySmartObjectsSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UDreamCitySmartObjectsSubsystem, STATGROUP_Tickables);
}

UDreamCityInteractionSubsystem* UDreamCitySmartObjectsSubsystem::Interaction() const
{
	return UDreamCityInteractionSubsystem::Get(this);
}

USmartObjectSubsystem* UDreamCitySmartObjectsSubsystem::Engine() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetSubsystem<USmartObjectSubsystem>() : nullptr;
}

void UDreamCitySmartObjectsSubsystem::SetDefinitions(const UDreamCitySmartObjectDefinitions* InDefinitions)
{
	Definitions = InDefinitions;
	bOwnDefinitions = InDefinitions != nullptr;
	bSaidNoDefinitions = false;
}

void UDreamCitySmartObjectsSubsystem::SetViewers(TOptional<TArray<FVector>> InViewers)
{
	Viewers = MoveTemp(InViewers);
	NextLook = 0.0;
}

const UDreamCitySmartObjectDefinitions* UDreamCitySmartObjectsSubsystem::DefinitionsNow()
{
	if (!Definitions.IsValid() && !bOwnDefinitions)
	{
		Definitions = GetDefault<UDreamCitySmartObjectsSettings>()->Definitions.LoadSynchronous();
	}
	return Definitions.Get();
}

void UDreamCitySmartObjectsSubsystem::ViewersNow(TArray<FVector>& Out) const
{
	if (Viewers.IsSet())
	{
		Out = Viewers.GetValue();
		return;
	}
	const UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		FVector Location;
		FRotator Rotation;
		if (const APlayerController* Player = It->Get(); Player && Player->IsLocalController())
		{
			Player->GetPlayerViewPoint(Location, Rotation);
			Out.Add(Location);
		}
	}
}

void UDreamCitySmartObjectsSubsystem::Tick(const float DeltaTime)
{
	Super::Tick(DeltaTime);
	UWorld* World = GetWorld();
	USmartObjectSubsystem* Objects_ = Engine();
	UDreamCityInteractionSubsystem* Table = Interaction();
	if (!World || !World->HasBegunPlay() || !Table)
	{
		return;
	}
	if (!Objects_)
	{
		if (!bSaidNoRuntime)
		{
			bSaidNoRuntime = true;
			UE_LOG(LogDreamCitySmartObjects, Warning, TEXT("DCI1021: %s has no Smart Objects running: none of its points made Smart Objects"), *World->GetName());
		}
		return;
	}
	const UDreamCitySmartObjectDefinitions* Library = DefinitionsNow();
	if (!Library)
	{
		if (!bSaidNoDefinitions)
		{
			bSaidNoDefinitions = true;
			UE_LOG(LogDreamCitySmartObjects, Warning, TEXT("DCI1024: no Smart Object definitions of Dream City's points named (Project Settings > Plugins > Dream City Smart Objects): none of them made"));
		}
		return;
	}
	// Those to be made again, put away first: whoever held them through the Smart Objects told so.
	for (const FDreamCitySpotRef& Spot : ToRemake)
	{
		Unmake(Objects_, Table, Spot);
	}
	if (!ToRemake.IsEmpty())
	{
		ToRemake.Reset();
		NextLook = 0.0;
	}
	const double Now = World->GetTimeSeconds();
	if (Now >= NextLook)
	{
		NextLook = Now + DreamCitySmartObjectsSubsystemPrivate::LookEvery;
		Look(*Objects_, *Table, *Library);
	}
	Show(*Objects_, *Table);
}

void UDreamCitySmartObjectsSubsystem::Look(USmartObjectSubsystem& Engine_, UDreamCityInteractionSubsystem& Table, const UDreamCitySmartObjectDefinitions& Library)
{
	using namespace DreamCitySmartObjectsSubsystemPrivate;
	TArray<FVector> Views;
	ViewersNow(Views);
	// Within Radius of any of them, nearest first: every city of the world's, held or not, none off.
	TMap<FDreamCitySpotRef, FDreamCityFoundSpot> Wanted;
	for (const FVector& View : Views)
	{
		FDreamCitySpotSearch Search;
		Search.Query.Location = View;
		Search.Query.Radius = Radius + Keep;
		Search.bTaken = true;
		Search.bComponents = false;
		TArray<FDreamCityFoundSpot> Found;
		Table.FindSpots(Search, Found);
		for (FDreamCityFoundSpot& Each : Found)
		{
			FDreamCityFoundSpot* Was = Wanted.Find(Each.Ref);
			if (!Was || Each.Distance < Was->Distance)
			{
				Wanted.Add(Each.Ref, MoveTemp(Each));
			}
		}
	}
	// Gone from reach -- or off, or of a city gone -- let go of: not one held through them, while it is theirs.
	TArray<FDreamCitySpotRef> Gone;
	for (const TPair<FDreamCitySpotRef, FObject>& Each : Objects)
	{
		if (!Wanted.Contains(Each.Key) && !Each.Value.User.IsValid())
		{
			Gone.Add(Each.Key);
		}
	}
	for (const FDreamCitySpotRef& Spot : Gone)
	{
		Unmake(&Engine_, &Table, Spot);
	}
	// Each moved with its piece; those not made yet, within Radius, nearest first, MaxPerFrame of them.
	TArray<const FDreamCityFoundSpot*> ToMake;
	for (const TPair<FDreamCitySpotRef, FDreamCityFoundSpot>& Each : Wanted)
	{
		if (FObject* Made = Objects.Find(Each.Key))
		{
			if (!Made->At.Equals(Each.Value.Spot.Transform, 0.5))
			{
				Made->At = Each.Value.Spot.Transform;
				Engine_.UpdateSmartObjectTransform(Made->Handle, Made->At);
			}
		}
		else if (Each.Value.Distance <= Radius)
		{
			ToMake.Add(&Each.Value);
		}
	}
	ToMake.Sort([](const FDreamCityFoundSpot& A, const FDreamCityFoundSpot& B) { return A.Distance != B.Distance ? A.Distance < B.Distance : A.Ref < B.Ref; });
	int32 Count = 0;
	for (const FDreamCityFoundSpot* Each : ToMake)
	{
		if (Count >= MaxPerFrame)
		{
			// The rest the next frame.
			NextLook = 0.0;
			const double Now = GetWorld()->GetTimeSeconds();
			if (Now - SaidFull >= 10.0)
			{
				SaidFull = Now;
				UE_LOG(LogDreamCitySmartObjects, Display, TEXT("DCI1022: %d points come within reach in a frame, more than %d: the rest made the frames after"), ToMake.Num(), MaxPerFrame);
			}
			break;
		}
		Count += Make(Engine_, Library, *Each) ? 1 : 0;
	}
}

bool UDreamCitySmartObjectsSubsystem::Make(USmartObjectSubsystem& Engine_, const UDreamCitySmartObjectDefinitions& Library, const FDreamCityFoundSpot& Found)
{
	const UDreamCityData* City = Found.City.Get();
	const FDreamCityKitPoint* Point = Found.Spot.Point;
	const int32 Item = Found.Spot.Item;
	if (!City || !Point || !City->Interaction.Items.Templates.IsValidIndex(Item) || !City->Interaction.Templates.IsValidIndex(City->Interaction.Items.Templates[Item]))
	{
		return false;
	}
	const FDreamCityInteractionTemplate& Template = City->Interaction.Templates[City->Interaction.Items.Templates[Item]];
	const int32 Index = static_cast<int32>(Point - Template.Interaction.Points.GetData());
	const USmartObjectDefinition* Definition = Library.Find(Template, Index);
	if (!Definition)
	{
		const FString Key = DreamCity::SmartObjects::KeyOf(Template, Index);
		bool bSaid = false;
		SaidMissing.Add(Key, &bSaid);
		if (!bSaid)
		{
			UE_LOG(LogDreamCitySmartObjects, Warning, TEXT("DCI1024: %s has no Smart Object definition of %s among %s's: its points of it not made Smart Objects (the DreamCitySmartObjects commandlet makes them)"),
				*City->City, *Key, *Library.GetName());
		}
		return false;
	}
	FDreamCitySmartObjectOwner Owner;
	Owner.City = City;
	Owner.Spot = Found.Ref;
	Owner.Piece = Found.Piece;
	Owner.Point = Index;
	const FSmartObjectHandle Handle = Engine_.CreateSmartObject(*Definition, Found.Spot.Transform, FConstStructView::Make(Owner));
	TArray<FSmartObjectSlotHandle> Slots;
	if (Handle.IsValid())
	{
		Engine_.GetAllSlots(Handle, Slots);
	}
	if (Slots.IsEmpty())
	{
		if (Handle.IsValid())
		{
			Engine_.DestroySmartObject(Handle);
		}
		return false;
	}
	FObject& Made = Objects.Add(Found.Ref);
	Made.Handle = Handle;
	Made.Slot = Slots[0];
	Made.At = Found.Spot.Transform;
	ByHandle.Add(Handle, Found.Ref);
	if (FOnSmartObjectEvent* Events = Engine_.GetEventDelegate(Handle))
	{
		Events->AddUObject(this, &UDreamCitySmartObjectsSubsystem::HearObject);
	}
	return true;
}

void UDreamCitySmartObjectsSubsystem::Unmake(USmartObjectSubsystem* Engine_, UDreamCityInteractionSubsystem* Table, const FDreamCitySpotRef& Spot)
{
	FObject Was;
	if (!Objects.RemoveAndCopyValue(Spot, Was))
	{
		return;
	}
	ByHandle.Remove(Was.Handle);
	// Theirs no more in the table; and, heard no more, the engine tells them their claim is lost as the object goes.
	if (Was.User.IsValid() && Table)
	{
		Table->Release(Spot, Was.User);
	}
	if (Engine_)
	{
		if (FOnSmartObjectEvent* Events = Engine_->GetEventDelegate(Was.Handle))
		{
			Events->RemoveAll(this);
		}
		Engine_->DestroySmartObject(Was.Handle);
	}
}

void UDreamCitySmartObjectsSubsystem::Show(USmartObjectSubsystem& Engine_, UDreamCityInteractionSubsystem& Table)
{
	TArray<FDreamCitySpotRef> Off;
	for (TPair<FDreamCitySpotRef, FObject>& Each : Objects)
	{
		FObject& Made = Each.Value;
		const EDreamCitySpotState State = Table.StateOf(Each.Key);
		const FDreamCityOccupant* Holder = Table.FindHolder(Each.Key);
		// Off -- its piece knocked over, carried, broken: made again once it is on, whoever held it put out.
		if (State == EDreamCitySpotState::Off)
		{
			Off.Add(Each.Key);
			continue;
		}
		if (Made.User.IsValid())
		{
			if (Holder && Holder->User == Made.User)
			{
				// Theirs as long as their claim is.
				if (Holder->State == EDreamCitySpotState::Reserved)
				{
					Table.Renew(Each.Key, Made.User, 0.0);
				}
				continue;
			}
			// Someone before them took it, or the table let it go: no more theirs.
			ToRemake.Add(Each.Key);
			continue;
		}
		const bool bTheirs = Holder != nullptr || State == EDreamCitySpotState::Blocked;
		if (bTheirs && !Made.Mirror.IsValid())
		{
			Made.Mirror = Engine_.MarkSlotAsClaimed(Made.Slot, ESmartObjectClaimPriority::High, FConstStructView::Make(FDreamCitySmartObjectMirror()));
		}
		else if (!bTheirs && Made.Mirror.IsValid())
		{
			const FSmartObjectClaimHandle Mirror = Made.Mirror;
			Made.Mirror = FSmartObjectClaimHandle::InvalidHandle;
			Engine_.MarkSlotAsFree(Mirror);
		}
	}
	for (const FDreamCitySpotRef& Spot : Off)
	{
		Unmake(&Engine_, &Table, Spot);
	}
}

void UDreamCitySmartObjectsSubsystem::HearObject(const FSmartObjectEventData& Event)
{
	const FDreamCitySpotRef* Spot = ByHandle.Find(Event.SmartObjectHandle);
	FObject* Made = Spot ? Objects.Find(*Spot) : nullptr;
	UDreamCityInteractionSubsystem* Table = Interaction();
	// Dream City's own claims, and what is not a slot's, said nothing of.
	if (!Made || !Table || !Event.SlotHandle.IsValid() || Event.EventPayload.GetScriptStruct() == FDreamCitySmartObjectMirror::StaticStruct())
	{
		return;
	}
	const FDreamCitySpotRef Ref = *Spot;
	switch (Event.Reason)
	{
	case ESmartObjectChangeReason::OnClaimed:
	{
		const FDreamCitySpotUser User = ClaimerOf(Event.EventPayload, Event.SlotHandle);
		if (Table->Reserve(Ref, User, 0.0))
		{
			Made->User = User;
			Made->bUsed = false;
		}
		else
		{
			UE_LOG(LogDreamCitySmartObjects, Warning, TEXT("DCI1023: %s claimed point %s through the Smart Objects, which Dream City will not have them hold: put out of it"),
				*User.ToString(), *Ref.ToString());
			ToRemake.Add(Ref);
		}
		break;
	}
	case ESmartObjectChangeReason::OnOccupied:
		if (Made->User.IsValid())
		{
			if (Table->Occupy(Ref, Made->User))
			{
				Made->bUsed = true;
			}
			else
			{
				UE_LOG(LogDreamCitySmartObjects, Warning, TEXT("DCI1023: %s took point %s into use through the Smart Objects, which Dream City will not have them use: put out of it"),
					*Made->User.ToString(), *Ref.ToString());
				ToRemake.Add(Ref);
			}
		}
		break;
	case ESmartObjectChangeReason::OnReleased:
		if (Made->User.IsValid())
		{
			const FDreamCitySpotUser User = Made->User;
			Made->User = FDreamCitySpotUser();
			Made->bUsed = false;
			Table->Release(Ref, User);
		}
		break;
	default:
		break;
	}
}

FDreamCitySpotUser UDreamCitySmartObjectsSubsystem::ClaimerOf(const FConstStructView Payload, const FSmartObjectSlotHandle& Slot)
{
	const UScriptStruct* Type = Payload.GetScriptStruct();
	if (Type == FDreamCitySmartObjectUser::StaticStruct())
	{
		const FDreamCitySpotUser& User = Payload.Get<FDreamCitySmartObjectUser>().User;
		if (User.IsValid())
		{
			return User;
		}
	}
	if (Type && Type->IsChildOf(FSmartObjectActorUserData::StaticStruct()))
	{
		if (const AActor* Actor = reinterpret_cast<const FSmartObjectActorUserData*>(Payload.GetMemory())->UserActor.Get())
		{
			return FDreamCitySpotUser::OfNpc(NAME_None, const_cast<AActor*>(Actor));
		}
	}
	// Nobody it says: one of the slot's own.
	return FDreamCitySpotUser::OfNpc(FName(TEXT("SmartObjects"), static_cast<int32>(GetTypeHash(Slot) & 0x7fffffff)));
}

FSmartObjectHandle UDreamCitySmartObjectsSubsystem::HandleOf(const FDreamCitySpotRef& Spot) const
{
	const FObject* Made = Objects.Find(Spot);
	return Made ? Made->Handle : FSmartObjectHandle::Invalid;
}

FSmartObjectSlotHandle UDreamCitySmartObjectsSubsystem::SlotOf(const FDreamCitySpotRef& Spot) const
{
	const FObject* Made = Objects.Find(Spot);
	return Made ? Made->Slot : FSmartObjectSlotHandle();
}

FDreamCitySpotRef UDreamCitySmartObjectsSubsystem::SpotOf(const FSmartObjectHandle Handle) const
{
	const FDreamCitySpotRef* Spot = ByHandle.Find(Handle);
	return Spot ? *Spot : FDreamCitySpotRef();
}

FDreamCitySpotUser UDreamCitySmartObjectsSubsystem::UserOf(const FDreamCitySpotRef& Spot) const
{
	const FObject* Made = Objects.Find(Spot);
	return Made ? Made->User : FDreamCitySpotUser();
}

int32 UDreamCitySmartObjectsSubsystem::NumHeld() const
{
	int32 Held = 0;
	for (const TPair<FDreamCitySpotRef, FObject>& Each : Objects)
	{
		Held += Each.Value.User.IsValid() ? 1 : 0;
	}
	return Held;
}

FString UDreamCitySmartObjectsSubsystem::Report() const
{
	int32 Mirrored = 0;
	for (const TPair<FDreamCitySpotRef, FObject>& Each : Objects)
	{
		Mirrored += Each.Value.Mirror.IsValid() ? 1 : 0;
	}
	return FString::Printf(TEXT("%d points as Smart Objects, %d held through them, %d claimed for Dream City"), Objects.Num(), NumHeld(), Mirrored);
}
