// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityInteractorComponent.h"

#include "Components/CapsuleComponent.h"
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
	}
}

void UDreamCityInteractorComponent::OnUnregister()
{
	if (UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this))
	{
		Interaction->OnSpotLost.Remove(Hearing);
		if (Held.IsValid())
		{
			Interaction->Release(Held.Spot, GetUser());
		}
	}
	Hearing.Reset();
	Held = FDreamCitySpotFocus();
	Focus = FDreamCitySpotFocus();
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

void UDreamCityInteractorComponent::LookForFocus()
{
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this);
	const AActor* Owner = GetOwner();
	const FDreamCitySpotRef Was = Focus.Spot;
	Focus = FDreamCitySpotFocus();
	if (Interaction && Owner)
	{
		// Where they stand: the foot of their capsule, else where the actor is.
		FVector Feet = Owner->GetActorLocation();
		if (const UCapsuleComponent* Capsule = Cast<UCapsuleComponent>(Owner->GetRootComponent()))
		{
			Feet.Z -= Capsule->GetScaledCapsuleHalfHeight();
		}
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
}

bool UDreamCityInteractorComponent::Interact(FTransform& OutEntry, FTransform& OutPoint)
{
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this);
	if (!Interaction || !Focus.IsValid())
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
