// Copyright DreamMoon. All Rights Reserved.

#include "DreamCitySpotComponent.h"

#include "DreamCityActor.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityData.h"
#include "DreamCityInteractionComponent.h"
#include "DreamCityInteractionSubsystem.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"

TFunction<bool(const FString& Kit, FName Slot, FDreamCityInteractionTemplate& Out)> UDreamCitySpotComponent::ReadKitInEditor;

FDreamCityKitPoint FDreamCitySpotPoint::ToKitPoint() const
{
	FDreamCityKitPoint Point;
	Point.Kind = Kind;
	Point.At = At;
	Point.Facing = Facing.GetSafeNormal(UE_DOUBLE_SMALL_NUMBER, FVector::ForwardVector);
	for (const FVector& Side : Enter)
	{
		if (!Side.IsNearlyZero())
		{
			Point.Enter.Add(Side.GetSafeNormal());
		}
	}
	Point.Width = Width;
	Point.Length = Length;
	Point.bTouch = bTouch;
	Point.Touch = Touch;
	Point.Tags = Tags;
	Point.Users = Users;
	Point.Blocks = Blocks;
	Point.Event = Event;
	Point.Anim = Anim;
	return Point;
}

UDreamCitySpotComponent::UDreamCitySpotComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	bWantsOnUpdateTransform = true;
}

bool UDreamCitySpotComponent::Rebuild(const TFunctionRef<const FDreamCityInteractionTemplate*(const FString& Kit, FName Slot)> Found)
{
	Data.Reset();
	bool bFine = true;
	// Its own points, as a kit's slot of no size whose mesh stands where the component does.
	if (!Points.IsEmpty())
	{
		FDreamCityKit Own;
		FDreamCityKitSlot Hand;
		Hand.Name = TEXT("Hand");
		for (const FDreamCitySpotPoint& Point : Points)
		{
			Hand.Interaction.Points.Add(Point.ToKitPoint());
		}
		Data.Templates.Add(DreamCity::Interaction::TemplateOf(Own, Hand, false));
	}
	if (!Slot.IsNone())
	{
		const FDreamCityInteractionTemplate* Template = !KitTemplate.Interaction.Points.IsEmpty() ? &KitTemplate : Found(Kit, Slot);
		if (Template && !Template->Interaction.Points.IsEmpty())
		{
			Data.Templates.Add(*Template);
		}
		else
		{
			bFine = false;
			UE_LOG(LogDreamCityInteraction, Warning, TEXT("DCI1004: %s names %s.%s for its points, but %s: it has only its own"), *GetPathName(),
				Kit.IsEmpty() ? TEXT("a kit") : *Kit, *Slot.ToString(), Template ? TEXT("that slot has no points") : TEXT("no kit read in the editor, nor any city of the world, has that slot"));
		}
	}
	// Each an item where the component stands, as a city keeps its pieces.
	const FTransform Here = GetComponentTransform();
	FDreamCityInteractionItems& Items = Data.Items;
	for (int32 Template = 0; Template < Data.Templates.Num(); ++Template)
	{
		Items.Pieces.Add(FDreamCityId());
		Items.Locations.Add(FVector3f(Here.GetLocation()));
		Items.Rotations.Add(FQuat4f(Here.GetRotation()));
		Items.Scales.Add(FVector3f(Here.GetScale3D()));
		Items.Templates.Add(static_cast<uint16>(Template));
		Items.Flags.Add(DreamCity::Interaction::ItemFlags::Points);
		Items.Owners.Add(FDreamCityId());
		Items.FirstLinks.Add(0);
		Items.LinkCounts.Add(0);
	}
	Reach = 0.0;
	TArray<FDreamCitySpot> Spots;
	LaySpots(Spots);
	for (const FDreamCitySpot& Spot : Spots)
	{
		Reach = FMath::Max(Reach, FVector::Dist2D(Spot.Transform.GetLocation(), Here.GetLocation()));
	}
	return bFine;
}

void UDreamCitySpotComponent::LaySpots(TArray<FDreamCitySpot>& Out) const
{
	const int32 First = Out.Num();
	for (int32 Item = 0; Item < Data.Items.Num(); ++Item)
	{
		DreamCity::Interaction::SpotsOf(Data, Item, Out);
	}
	// One run of points, its own first: the component is the one item they are of.
	for (int32 Index = First; Index < Out.Num(); ++Index)
	{
		Out[Index].Item = 0;
		Out[Index].Index = Index - First;
	}
}

bool UDreamCitySpotComponent::IsKept() const
{
	if (bKeyTaken)
	{
		return false;
	}
	if (!Key.IsEmpty())
	{
		return true;
	}
	const AActor* Owner = GetOwner();
	return Owner && (Owner->IsNetStartupActor() || Owner->HasAnyFlags(RF_WasLoaded));
}

namespace DreamCitySpotComponentPrivate
{
	/** A kit's slot as one of a world's city actors keeps it: where a world has no interaction, the editor's. */
	const FDreamCityInteractionTemplate* FindInWorld(const UWorld* World, const FString& Kit, const FName Slot)
	{
		if (!World)
		{
			return nullptr;
		}
		for (TActorIterator<ADreamCityActor> It(World); It; ++It)
		{
			const UDreamCityData* City = It->City.Get();
			if (const FDreamCityInteractionTemplate* Found = City ? City->Interaction.Templates.FindByPredicate([&Kit, Slot](const FDreamCityInteractionTemplate& Each)
				{
					return Each.Slot == Slot && (Kit.IsEmpty() || Each.Kit == Kit) && !Each.Interaction.Points.IsEmpty();
				}) : nullptr)
			{
				return Found;
			}
		}
		return nullptr;
	}
}

void UDreamCitySpotComponent::OnRegister()
{
	Super::OnRegister();
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this);
	if (!Interaction)
	{
		// The editor's world: its points made for the editor to show.
		const UWorld* World = GetWorld();
		Rebuild([World](const FString& InKit, const FName InSlot) { return DreamCitySpotComponentPrivate::FindInWorld(World, InKit, InSlot); });
		return;
	}
	Interaction->AddComponent(*this);
	// After its points have come in: what a save kept of it, given back as it comes.
	if (UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this))
	{
		Agents->AddAgents(this);
	}
}

void UDreamCitySpotComponent::OnUnregister()
{
	if (UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this))
	{
		Agents->RemoveAgents(this);
	}
	if (UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this))
	{
		Interaction->RemoveComponent(*this);
	}
	Super::OnUnregister();
}

void UDreamCitySpotComponent::BeginPlay()
{
	Super::BeginPlay();
	// Made as the game ran, with no key: a save cannot find it again.
	if (Key.IsEmpty() && !IsKept() && Data.Items.Num() > 0)
	{
		UE_LOG(LogDreamCityInteraction, Warning, TEXT("DCI1005: %s was made as the game ran and has no Key: what is held of its points is not kept over a save"), *GetPathName());
	}
}

void UDreamCitySpotComponent::SetKey(const FString& InKey)
{
	if (Key == InKey)
	{
		return;
	}
	const bool bOn = IsRegistered();
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this);
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this);
	if (bOn && Agents)
	{
		Agents->RemoveAgents(this);
	}
	Key = InKey;
	if (bOn && Interaction)
	{
		Interaction->CheckKey(*this);
	}
	if (bOn && Agents)
	{
		Agents->AddAgents(this);
	}
}

void UDreamCitySpotComponent::SetEnabled(const int32 Reason, const bool bEnabled)
{
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this);
	if (Interaction && Source != 0 && Reason >= 0 && Reason < 32)
	{
		Interaction->SetComponentOff(*this, 1u << Reason, !bEnabled);
	}
}

void UDreamCitySpotComponent::OnUpdateTransform(const EUpdateTransformFlags UpdateTransformFlags, const ETeleportType Teleport)
{
	Super::OnUpdateTransform(UpdateTransformFlags, Teleport);
	const FTransform Here = GetComponentTransform();
	for (int32 Item = 0; Item < Data.Items.Num(); ++Item)
	{
		Data.Items.Locations[Item] = FVector3f(Here.GetLocation());
		Data.Items.Rotations[Item] = FQuat4f(Here.GetRotation());
		Data.Items.Scales[Item] = FVector3f(Here.GetScale3D());
	}
	if (UDreamCityInteractionSubsystem* Interaction = Source != 0 ? UDreamCityInteractionSubsystem::Get(this) : nullptr)
	{
		Interaction->MoveComponent(*this);
	}
}

FInstancedStruct UDreamCitySpotComponent::CaptureAgents() const
{
	FDreamCityInteractionSaved Saved;
	const UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this);
	if (!Interaction || Source == 0 || !IsKept())
	{
		return FInstancedStruct::Make(Saved);
	}
	Interaction->GetOccupancy().ForEach([&](const FDreamCitySpotRef& Spot, const FDreamCityOccupant& Holder)
	{
		if (Spot.Source != Source || !Holder.User.IsKept())
		{
			return;
		}
		FDreamCityHeldSpotSaved& Kept = Saved.Held.AddDefaulted_GetRef();
		Kept.Point = Spot.Point;
		Kept.Kind = Holder.User.Kind;
		Kept.Number = Holder.User.Number;
		Kept.Name = Holder.User.Name;
		Kept.bUsed = Holder.State == EDreamCitySpotState::Used;
		Kept.Left = Kept.bUsed ? 0.0 : FMath::Max(Holder.Until - Interaction->NowFor(Holder.User), 0.0);
	});
	Saved.Held.Sort([](const FDreamCityHeldSpotSaved& A, const FDreamCityHeldSpotSaved& B) { return A.Point < B.Point; });
	return FInstancedStruct::Make(Saved);
}

void UDreamCitySpotComponent::RestoreAgents(const FInstancedStruct& State)
{
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this);
	if (!Interaction || Source == 0 || !IsKept())
	{
		return;
	}
	const int32 Of = Source;
	Interaction->ReleaseIf([Of](const FDreamCitySpotRef& Spot, const FDreamCitySpotUser& User)
	{
		return Spot.Source == Of && (User.IsKept() || User.Kind == EDreamCitySpotUserKind::Person);
	});
	const FDreamCityInteractionSaved* Saved = State.GetPtr<FDreamCityInteractionSaved>();
	if (!Saved)
	{
		return;
	}
	int32 Missing = 0;
	for (const FDreamCityHeldSpotSaved& Kept : Saved->Held)
	{
		FDreamCitySpotUser User;
		User.Kind = Kept.Kind;
		User.Number = Kept.Number;
		User.Name = Kept.Name;
		Missing += Interaction->Hold(FDreamCitySpotRef(Source, 0, Kept.Point), User, Kept.bUsed, Kept.Left) ? 0 : 1;
	}
	if (Missing > 0)
	{
		UE_LOG(LogDreamCityInteraction, Warning, TEXT("DCI1003: %s could not take back %d of the %d points held at it as it was saved -- no such point now, or taken"),
			*GetPathName(), Missing, Saved->Held.Num());
	}
}

#if WITH_EDITOR
void UDreamCitySpotComponent::PostEditChangeProperty(FPropertyChangedEvent& Event)
{
	Super::PostEditChangeProperty(Event);
	const FName Changed = Event.GetMemberPropertyName();
	if (Changed == GET_MEMBER_NAME_CHECKED(UDreamCitySpotComponent, Kit) || Changed == GET_MEMBER_NAME_CHECKED(UDreamCitySpotComponent, Slot))
	{
		KitTemplate = FDreamCityInteractionTemplate();
		if (!Slot.IsNone() && ReadKitInEditor)
		{
			ReadKitInEditor(Kit, Slot, KitTemplate);
		}
	}
	if (UDreamCityInteractionSubsystem* Interaction = Source != 0 ? UDreamCityInteractionSubsystem::Get(this) : nullptr)
	{
		Interaction->RemoveComponent(*this);
		Interaction->AddComponent(*this);
	}
	else
	{
		const UWorld* World = GetWorld();
		Rebuild([World](const FString& InKit, const FName InSlot) { return DreamCitySpotComponentPrivate::FindInWorld(World, InKit, InSlot); });
	}
}
#endif
