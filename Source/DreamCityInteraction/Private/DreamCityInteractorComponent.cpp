// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityInteractorComponent.h"

#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "DreamCityData.h"
#include "DreamCityInteractionSubsystem.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

UDreamCityInteractorComponent::UDreamCityInteractorComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

void UDreamCityInteractorComponent::OnRegister()
{
	Super::OnRegister();
	if (UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this))
	{
		Hearing = Interaction->OnSpotLost.AddUObject(this, &UDreamCityInteractorComponent::HearLost);
		HearingCarry = Interaction->OnCarryLost.AddUObject(this, &UDreamCityInteractorComponent::HearCarryLost);
	}
}

void UDreamCityInteractorComponent::OnUnregister()
{
	if (UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this))
	{
		Interaction->OnSpotLost.Remove(Hearing);
		Interaction->OnCarryLost.Remove(HearingCarry);
		if (Held.IsValid())
		{
			Interaction->Release(Held.Spot, GetUser());
		}
		// What they carry put down where it is: nobody carries it now.
		if (Carried.IsValid())
		{
			Interaction->Drop(*Carried.City, Carried.Piece, Interaction->DownWhereItIs(*Carried.City, Carried.Piece), GetOwner());
		}
	}
	if (USceneComponent* Own = OwnHand.Get())
	{
		Own->DestroyComponent();
	}
	Hearing.Reset();
	HearingCarry.Reset();
	Held = FDreamCitySpotFocus();
	Focus = FDreamCitySpotFocus();
	PieceFocus = FDreamCityPieceFocus();
	Carried = FDreamCityPieceFocus();
	Super::OnUnregister();
}

FDreamCitySpotUser UDreamCityInteractorComponent::GetUser() const
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	const APlayerController* Controller = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	const ULocalPlayer* Local = Controller ? Controller->GetLocalPlayer() : nullptr;
	return FDreamCitySpotUser::OfPlayer(Local ? Local->GetLocalPlayerIndex() : PlayerIndex);
}

bool UDreamCityInteractorComponent::GetFocus(FDreamCitySpotFocus& OutFocus) const
{
	OutFocus = Focus;
	return Focus.IsValid();
}

bool UDreamCityInteractorComponent::GetHeld(FDreamCitySpotFocus& OutHeld) const
{
	OutHeld = Held;
	return Held.IsValid();
}

bool UDreamCityInteractorComponent::Describe(const FDreamCityFoundSpot& Spot, const FVector& Feet, FDreamCitySpotFocus& Out) const
{
	const FDreamCitySpot& At = Spot.Spot;
	const FVector Point = At.Transform.GetLocation();
	const FVector Away = FVector(Feet - Point).GetSafeNormal2D();
	const double Out2D = (At.Kind == DreamCity::Interaction::Lie ? 25.0 : At.Width * 0.5) + 45.0;
	// Of its ways in, the one on the player's side.
	const FVector* Side = nullptr;
	double Best = 0.0;
	for (const FVector& Each : At.Enter)
	{
		const double Facing = FVector::DotProduct(Each.GetSafeNormal2D(), Away);
		if (Facing > Best)
		{
			Best = Facing;
			Side = &Each;
		}
	}
	if (!Side)
	{
		return false;
	}
	const FVector Step = FVector(Point.X, Point.Y, Feet.Z) + Side->GetSafeNormal2D() * Out2D;
	Out.Spot = Spot.Ref;
	Out.Kind = At.Kind;
	Out.Point = At.Transform;
	Out.Entry = FTransform(FRotationMatrix::MakeFromX(-Side->GetSafeNormal2D()).ToQuat(), Step);
	Out.Height = float(Point.Z - Feet.Z);
	Out.Anim = At.Point ? At.Point->Anim : NAME_None;
	Out.Tags = At.Point ? At.Point->Tags : TArray<FString>();
	Out.Event = At.Point ? At.Point->Event : FString();
	return true;
}

FVector UDreamCityInteractorComponent::FeetOf() const
{
	const AActor* Owner = GetOwner();
	FVector Feet = Owner ? Owner->GetActorLocation() : FVector::ZeroVector;
	if (const UCapsuleComponent* Capsule = Owner ? Cast<UCapsuleComponent>(Owner->GetRootComponent()) : nullptr)
	{
		Feet.Z -= Capsule->GetScaledCapsuleHalfHeight();
	}
	return Feet;
}

void UDreamCityInteractorComponent::LookForFocus()
{
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this);
	const AActor* Owner = GetOwner();
	const FDreamCitySpotRef Was = Focus.Spot;
	Focus = FDreamCitySpotFocus();
	if (Interaction && Owner)
	{
		const FVector Feet = FeetOf();
		const FVector Ahead = Owner->GetActorForwardVector().GetSafeNormal2D(UE_DOUBLE_SMALL_NUMBER, FVector::ForwardVector);
		FDreamCitySpotSearch Search;
		Search.User = GetUser();
		Search.Query.Location = Feet;
		Search.Query.Radius = Reach + 150.0;
		Search.Query.Below = 100.0;
		Search.Query.Above = 250.0;
		Search.Query.Kinds.Append(Kinds);
		TArray<FDreamCityFoundSpot> Found;
		Interaction->FindSpots(Search, Found);
		const double Widest = FMath::Cos(FMath::DegreesToRadians(double(HalfAngle)));
		double Nearest = TNumericLimits<double>::Max();
		for (const FDreamCityFoundSpot& Spot : Found)
		{
			FDreamCitySpotFocus Each;
			if (!Describe(Spot, Feet, Each))
			{
				continue;
			}
			// In front of them, within reach of where they step onto it.
			const FVector To = Each.Entry.GetLocation() - Feet;
			const double Far = To.Size2D();
			const bool bAhead = Far < 1.0 || FVector::DotProduct(To.GetSafeNormal2D(), Ahead) >= Widest
				|| FVector::DotProduct(FVector(Spot.Spot.Transform.GetLocation() - Feet).GetSafeNormal2D(), Ahead) >= Widest;
			if (Far <= Reach && bAhead && Far < Nearest)
			{
				Nearest = Far;
				Focus = Each;
			}
		}
	}
	if (Focus.Spot != Was)
	{
		OnFocusChanged.Broadcast(Focus.IsValid(), Focus);
	}
	if (Owner)
	{
		LookForPiece(FeetOf(), Owner->GetActorForwardVector().GetSafeNormal2D(UE_DOUBLE_SMALL_NUMBER, FVector::ForwardVector));
	}
}

void UDreamCityInteractorComponent::LookForPiece(const FVector& Feet, const FVector& Ahead)
{
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this);
	const FDreamCityPieceFocus Was = PieceFocus;
	PieceFocus = FDreamCityPieceFocus();
	// Carrying, nothing else picked up.
	if (Interaction && !Carried.IsValid())
	{
		TArray<UDreamCityInteractionSubsystem::FCarriable> Found;
		Interaction->FindCarriable(Feet, Reach, 100.0, 250.0, Found);
		const double Widest = FMath::Cos(FMath::DegreesToRadians(double(HalfAngle)));
		for (const UDreamCityInteractionSubsystem::FCarriable& Each : Found)
		{
			// The nearest in front of them: the list is nearest first.
			const FVector To = Each.Transform.GetLocation() - Feet;
			if (To.Size2D() < 1.0 || FVector::DotProduct(To.GetSafeNormal2D(), Ahead) >= Widest)
			{
				const FDreamCityKitCarry* Carry = Interaction->CarryOf(*Each.City, Each.Item);
				PieceFocus.City = Each.City;
				PieceFocus.Piece = Each.Piece;
				PieceFocus.Item = Each.Item;
				PieceFocus.Hands = Carry ? Carry->Hands : 1;
				PieceFocus.Transform = Each.Transform;
				break;
			}
		}
	}
	if (PieceFocus.City != Was.City || PieceFocus.Piece != Was.Piece)
	{
		OnPieceFocusChanged.Broadcast(PieceFocus.IsValid(), PieceFocus);
	}
}

void UDreamCityInteractorComponent::SetHoldAt(USceneComponent* Component, const FName Socket)
{
	Hand = Component;
	HandSocket = Component ? Socket : NAME_None;
}

bool UDreamCityInteractorComponent::GetPieceFocus(FDreamCityPieceFocus& OutFocus) const
{
	OutFocus = PieceFocus;
	return PieceFocus.IsValid();
}

bool UDreamCityInteractorComponent::GetCarried(FDreamCityPieceFocus& OutCarried) const
{
	OutCarried = Carried;
	return Carried.IsValid();
}

USceneComponent* UDreamCityInteractorComponent::HandToHold()
{
	if (USceneComponent* Named = Hand.Get())
	{
		return Named;
	}
	AActor* Owner = GetOwner();
	if (!Owner || !Owner->GetRootComponent())
	{
		return nullptr;
	}
	if (!OwnHand.IsValid())
	{
		USceneComponent* Made = NewObject<USceneComponent>(Owner, MakeUniqueObjectName(Owner, USceneComponent::StaticClass(), TEXT("DreamCityHoldAt")), RF_Transient);
		Made->SetupAttachment(Owner->GetRootComponent());
		Made->RegisterComponent();
		OwnHand = Made;
	}
	// HoldAt from their feet, in their frame.
	const FVector Root = Owner->GetActorLocation();
	OwnHand->SetRelativeLocation(HoldAt - FVector(0.0, 0.0, Root.Z - FeetOf().Z));
	return OwnHand.Get();
}

bool UDreamCityInteractorComponent::PickUp()
{
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this);
	if (!Interaction || Carried.IsValid() || !PieceFocus.IsValid())
	{
		return false;
	}
	if (!Interaction->Carry(*PieceFocus.City, PieceFocus.Piece, GetUser(), HandToHold(), Hand.IsValid() ? HandSocket : NAME_None, GetOwner()))
	{
		return false;
	}
	Carried = PieceFocus;
	PieceFocus = FDreamCityPieceFocus();
	OnPieceFocusChanged.Broadcast(false, PieceFocus);
	OnPickedUp.Broadcast(Carried);
	return true;
}

bool UDreamCityInteractorComponent::PutDown()
{
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this);
	const AActor* Owner = GetOwner();
	if (!Interaction || !Owner || !Carried.IsValid())
	{
		return false;
	}
	const FVector Ahead = Owner->GetActorForwardVector().GetSafeNormal2D(UE_DOUBLE_SMALL_NUMBER, FVector::ForwardVector);
	const FTransform Where = Interaction->DownAt(*Carried.City, Carried.Piece, FeetOf() + Ahead * PutDownAhead, Owner->GetActorRotation().Yaw, Owner);
	if (!Interaction->Drop(*Carried.City, Carried.Piece, Where, GetOwner()))
	{
		return false;
	}
	const FDreamCityPieceFocus Was = Carried;
	Carried = FDreamCityPieceFocus();
	OnPutDown.Broadcast(Was);
	return true;
}

bool UDreamCityInteractorComponent::ThrowCarried()
{
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this);
	AActor* Owner = GetOwner();
	if (!Interaction || !Owner || !Carried.IsValid())
	{
		return false;
	}
	const FVector Ahead = Owner->GetActorForwardVector().GetSafeNormal2D(UE_DOUBLE_SMALL_NUMBER, FVector::ForwardVector);
	const FVector Velocity = Ahead * ThrowSpeed + FVector(0.0, 0.0, ThrowSpeed * 0.4) + Owner->GetVelocity();
	if (!Interaction->Throw(*Carried.City, Carried.Piece, Velocity, Owner))
	{
		return false;
	}
	const FDreamCityPieceFocus Was = Carried;
	Carried = FDreamCityPieceFocus();
	OnPutDown.Broadcast(Was);
	return true;
}

void UDreamCityInteractorComponent::HearCarryLost(const UDreamCityData& City, const FDreamCityId& Piece, const FDreamCitySpotUser& Holder)
{
	if (!Carried.IsValid() || Carried.City != &City || Carried.Piece != Piece)
	{
		return;
	}
	const FDreamCityPieceFocus Was = Carried;
	Carried = FDreamCityPieceFocus();
	OnCarryLost.Broadcast(Was);
}

bool UDreamCityInteractorComponent::Interact(FTransform& OutEntry, FTransform& OutPoint)
{
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this);
	// Carrying something in both hands, nothing else used.
	if (!Interaction || !Focus.IsValid() || (Carried.IsValid() && Carried.Hands >= 2))
	{
		return false;
	}
	// A door's way through: the door opened, or shut where it stands open -- nothing held; they go through it as the game moves
	// them. Kept shut by its lock: false, and told so.
	const UDreamCityData* City = Interaction->CityOf(Focus.Spot.Source);
	if (City && Focus.Kind == DreamCity::Interaction::Use && Interaction->IsDoor(*City, Focus.Spot.Item))
	{
		OutEntry = Focus.Entry;
		OutPoint = Focus.Point;
		if (Interaction->DoorOpenOf(*City, Focus.Spot.Item) != 0.0f)
		{
			return Interaction->CloseDoor(*City, Focus.Spot.Item, GetUser(), GetOwner());
		}
		return Interaction->OpenDoor(*City, Focus.Spot.Item, GetUser(), Interaction->DoorSideOf(*City, Focus.Spot.Item, Focus.Spot.Point), /*bForce*/ false, GetOwner());
	}
	const double Walk = FVector::Dist2D(Focus.Entry.GetLocation(), GetOwner() ? GetOwner()->GetActorLocation() : Focus.Entry.GetLocation()) / 150.0;
	if (!Interaction->Reserve(Focus.Spot, GetUser(), Walk))
	{
		return false;
	}
	Held = Focus;
	OutEntry = Held.Entry;
	OutPoint = Held.Point;
	return true;
}

bool UDreamCityInteractorComponent::Occupy()
{
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this);
	return Interaction && Held.IsValid() && Interaction->Occupy(Held.Spot, GetUser());
}

void UDreamCityInteractorComponent::Release()
{
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this);
	if (Interaction && Held.IsValid())
	{
		Interaction->Release(Held.Spot, GetUser());
	}
	Held = FDreamCitySpotFocus();
}

void UDreamCityInteractorComponent::HearLost(const FDreamCitySpotLost& Lost)
{
	if (!Held.IsValid() || Lost.Spot != Held.Spot || !(Lost.User == GetUser()))
	{
		return;
	}
	const FDreamCitySpotFocus Was = Held;
	Held = FDreamCitySpotFocus();
	OnLost.Broadcast(Was, Lost.Why);
}

void UDreamCityInteractorComponent::TickComponent(const float DeltaTime, const ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	Looked += DeltaTime;
	if (Looked >= LookEvery)
	{
		Looked = 0.0;
		LookForFocus();
	}
}
