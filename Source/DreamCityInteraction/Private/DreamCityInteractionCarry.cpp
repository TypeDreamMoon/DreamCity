// Copyright DreamMoon. All Rights Reserved.

// A world's cities' pieces carried (Interaction.md, Carrying): taken up into someone's hands, a body of their own that goes with
// them; put down where they are set, thrown to come to rest where they fall, put away into a game's keeping and placed again;
// and put down where they are as whoever carried them is gone.

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DreamCityActor.h"
#include "DreamCityAgentEvents.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityData.h"
#include "DreamCityInteraction.h"
#include "DreamCityInteractionEvents.h"
#include "DreamCityInteractionSubsystem.h"
#include "DreamCityPieceActor.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "StructUtils/InstancedStruct.h"

namespace DreamCityInteractionCarryPrivate
{
	/** Said, and false: a piece not to be carried, put down, thrown, put away or placed as asked. */
	bool Refuse(const UDreamCityData& City, const FDreamCityId& Piece, const TCHAR* Asked, const FString& Why)
	{
		UE_LOG(LogDreamCityInteraction, Warning, TEXT("DCI1015: %s of %s is not %s: %s"), *Piece.ToString(), *City.City, Asked, *Why);
		return false;
	}

	FString Describe(const FDreamCitySpotUser& User)
	{
		switch (User.Kind)
		{
		case EDreamCitySpotUserKind::Player:
			return FString::Printf(TEXT("player %d"), User.Number);
		case EDreamCitySpotUserKind::CastMember:
			return User.Name.ToString();
		case EDreamCitySpotUserKind::Npc:
			return User.Name.IsNone() ? FString(TEXT("a game's character")) : User.Name.ToString();
		case EDreamCitySpotUserKind::Person:
			return FString::Printf(TEXT("person %d"), User.Number);
		default:
			return TEXT("nobody");
		}
	}
}

const FDreamCityKitCarry* UDreamCityInteractionSubsystem::CarryOf(const UDreamCityData& City, const int32 Item) const
{
	const FDreamCityInteractionItems& Items = City.Interaction.Items;
	if (!Items.Templates.IsValidIndex(Item) || !City.Interaction.Templates.IsValidIndex(Items.Templates[Item]))
	{
		return nullptr;
	}
	const FDreamCityKitCarry& Carry = City.Interaction.Templates[Items.Templates[Item]].Interaction.Carry;
	return Carry.bSaid ? &Carry : nullptr;
}

bool UDreamCityInteractionSubsystem::Carry(const UDreamCityData& City, const FDreamCityId& Piece, const FDreamCitySpotUser& User, USceneComponent* Hand, const FName Socket,
	AActor* By)
{
	check(IsInGameThread());
	using namespace DreamCityInteractionCarryPrivate;
	const int32 Item = ItemOf(City, Piece);
	if (Item == INDEX_NONE)
	{
		UE_LOG(LogDreamCityInteraction, Warning, TEXT("DCI1011: %s has no piece %s to carry"), *City.City, *Piece.ToString());
		return false;
	}
	const FDreamCityKitCarry* Kit = CarryOf(City, Item);
	if (!Kit)
	{
		return Refuse(City, Piece, TEXT("carried"), TEXT("its kit's slot says no carry"));
	}
	if (!Hand || !User.IsValid())
	{
		return Refuse(City, Piece, TEXT("carried"), TEXT("nobody's hand to carry it in"));
	}
	const FPieceKey Key(TObjectKey<UDreamCityData>(&City), Piece);
	if (const FPromoted* Body = Promoted.Find(Key))
	{
		if (Body->bHeld)
		{
			return Refuse(City, Piece, TEXT("carried"), FString::Printf(TEXT("%s carries it already"), *Describe(Body->Holder)));
		}
		if (Body->Actor.IsValid() && Body->Actor->IsLoose())
		{
			return Refuse(City, Piece, TEXT("carried"), TEXT("it is going still -- knocked or thrown -- and is taken up once it comes to rest"));
		}
	}
	const FDreamCityPieceState* Was = PieceStateOf(City, Piece);
	if (Was && Was->Where == EDreamCityPieceWhere::Stowed)
	{
		return Refuse(City, Piece, TEXT("carried"), TEXT("it is put away, and is placed in the world first"));
	}
	if (Was && Was->Where == EDreamCityPieceWhere::Hidden)
	{
		return Refuse(City, Piece, TEXT("carried"), TEXT("it is hidden"));
	}
	ADreamCityPieceActor* Actor = Promote(City, Piece);
	if (!Actor)
	{
		// No body to be had (DCI1010, said), or drawn nowhere now: its cell not drawn.
		return false;
	}
	FPromoted& Made = Promoted.FindChecked(Key);
	Made.bHeld = true;
	Made.bCarried = true;
	Made.Holder = User;
	Made.Hand = Hand;
	Made.Socket = Socket;
	Actor->Hold(Hand, Socket, Kit->Grip);
	FDreamCityPieceState State = Was ? *Was : FDreamCityPieceState();
	if (Made.bFromOriginal && !State.bBakedKnown)
	{
		State.Baked = Made.From;
		State.bBakedKnown = true;
	}
	State.Where = EDreamCityPieceWhere::Held;
	State.Holder = User;
	State.Mesh = Made.Mesh;
	State.Materials = Made.Materials;
	State.CustomData = Made.CustomData;
	State.Off = (State.Off | DreamCity::Interaction::PieceOff::Taken) & ~DreamCity::Interaction::PieceOff::Knocked;
	if (State.Owner.IsNone())
	{
		State.Restore = EDreamCityPieceRestore::Round;
	}
	SetPieceState(City, Piece, State);
	LetFallWhatStandsOn(City, Item);
	TellCarried(DreamCity::Tags::PieceTaken, City, Piece, Item, By, User, false, Actor->GetActorLocation());
	return true;
}

bool UDreamCityInteractionSubsystem::Drop(const UDreamCityData& City, const FDreamCityId& Piece, const FTransform& Where, AActor* By)
{
	check(IsInGameThread());
	const FPieceKey Key(TObjectKey<UDreamCityData>(&City), Piece);
	const FPromoted* Body = Promoted.Find(Key);
	if (!Body || !Body->bHeld)
	{
		return DreamCityInteractionCarryPrivate::Refuse(City, Piece, TEXT("put down"), TEXT("nobody carries it"));
	}
	PutDown(Key, Where, By);
	return true;
}

bool UDreamCityInteractionSubsystem::Throw(const UDreamCityData& City, const FDreamCityId& Piece, const FVector& Velocity, AActor* By)
{
	check(IsInGameThread());
	using namespace DreamCityInteractionCarryPrivate;
	const FPieceKey Key(TObjectKey<UDreamCityData>(&City), Piece);
	FPromoted* Body = Promoted.Find(Key);
	ADreamCityPieceActor* Actor = Body ? Body->Actor.Get() : nullptr;
	if (!Body || !Body->bHeld || !Actor)
	{
		return Refuse(City, Piece, TEXT("thrown"), TEXT("nobody carries it"));
	}
	const FDreamCityKitCarry* Kit = CarryOf(City, Body->Item);
	if (Kit && !Kit->bThrow)
	{
		return Refuse(City, Piece, TEXT("thrown"), TEXT("its carry says it is not thrown (Throw = false)"));
	}
	// Out of the hands, going as fast as it was thrown: drawn where it comes to rest, as a piece knocked over is.
	Actor->LetGoOfHand();
	Body->bHeld = false;
	Body->Holder = FDreamCitySpotUser();
	Body->Hand.Reset();
	Body->Reaction = EDreamCityPieceReaction::Fly;
	Body->RestingFor = 0.0;
	Actor->LetGo(EDreamCityPieceReaction::Fly, Velocity);
	if (const FDreamCityPieceState* Was = PieceStateOf(City, Piece))
	{
		FDreamCityPieceState State = *Was;
		State.Holder = FDreamCitySpotUser();
		SetPieceState(City, Piece, State);
	}
	return true;
}

bool UDreamCityInteractionSubsystem::Stow(const UDreamCityData& City, const FDreamCityId& Piece, AActor* By)
{
	check(IsInGameThread());
	using namespace DreamCityInteractionCarryPrivate;
	const int32 Item = ItemOf(City, Piece);
	if (Item == INDEX_NONE)
	{
		UE_LOG(LogDreamCityInteraction, Warning, TEXT("DCI1011: %s has no piece %s to put away"), *City.City, *Piece.ToString());
		return false;
	}
	if (!CarryOf(City, Item))
	{
		return Refuse(City, Piece, TEXT("put away"), TEXT("its kit's slot says no carry"));
	}
	const FDreamCityPieceState* Was = PieceStateOf(City, Piece);
	if (Was && (Was->Where == EDreamCityPieceWhere::Stowed || Was->Where == EDreamCityPieceWhere::Hidden))
	{
		return Refuse(City, Piece, TEXT("put away"), Was->Where == EDreamCityPieceWhere::Stowed ? TEXT("it is put away already") : TEXT("it is hidden"));
	}
	const FPieceKey Key(TObjectKey<UDreamCityData>(&City), Piece);
	if (const FPromoted* Body = Promoted.Find(Key); Body && !Body->bHeld && Body->Actor.IsValid() && Body->Actor->IsLoose())
	{
		return Refuse(City, Piece, TEXT("put away"), TEXT("it is going still -- knocked or thrown"));
	}
	FDreamCityPieceState State = Was ? *Was : FDreamCityPieceState();
	// Carried or made ready: its body put away, what drew it kept to draw it again once it is placed.
	FPromoted Body;
	if (Promoted.RemoveAndCopyValue(Key, Body))
	{
		if (ADreamCityPieceActor* Actor = Body.Actor.Get())
		{
			Actor->PutAway();
		}
		if (Body.bFromOriginal && !State.bBakedKnown)
		{
			State.Baked = Body.From;
			State.bBakedKnown = true;
		}
		State.Mesh = Body.Mesh;
		State.Materials = Body.Materials;
		State.CustomData = Body.CustomData;
	}
	State.Where = EDreamCityPieceWhere::Stowed;
	State.Holder = FDreamCitySpotUser();
	State.Off = (State.Off | DreamCity::Interaction::PieceOff::Taken) & ~DreamCity::Interaction::PieceOff::Knocked;
	if (State.Owner.IsNone())
	{
		State.Restore = EDreamCityPieceRestore::Round;
	}
	const FVector At = Body.Actor.IsValid() ? Body.Actor->GetActorLocation() : FVector(City.Interaction.Items.Locations[Item]);
	SetPieceState(City, Piece, State);
	if (!Body.bHeld)
	{
		LetFallWhatStandsOn(City, Item);
	}
	TellCarried(DreamCity::Tags::PieceTaken, City, Piece, Item, By, Body.Holder, true, At);
	return true;
}

bool UDreamCityInteractionSubsystem::Place(const UDreamCityData& City, const FDreamCityId& Piece, const FTransform& Where, AActor* By)
{
	check(IsInGameThread());
	const FDreamCityPieceState* Was = PieceStateOf(City, Piece);
	if (!Was || Was->Where != EDreamCityPieceWhere::Stowed)
	{
		return DreamCityInteractionCarryPrivate::Refuse(City, Piece, TEXT("placed"), TEXT("it is not put away"));
	}
	FDreamCityPieceState State = *Was;
	State.Where = EDreamCityPieceWhere::Moved;
	State.Transform = Where;
	State.Off &= ~(DreamCity::Interaction::PieceOff::Taken | DreamCity::Interaction::PieceOff::Knocked);
	SetPieceState(City, Piece, State);
	TellCarried(DreamCity::Tags::PieceMoved, City, Piece, ItemOf(City, Piece), By, FDreamCitySpotUser(), false, Where.GetLocation());
	return true;
}

bool UDreamCityInteractionSubsystem::IsCarried(const UDreamCityData& City, const FDreamCityId& Piece, FDreamCitySpotUser* OutHolder) const
{
	const FPromoted* Body = Promoted.Find(FPieceKey(TObjectKey<UDreamCityData>(&City), Piece));
	if (!Body || !Body->bHeld)
	{
		return false;
	}
	if (OutHolder)
	{
		*OutHolder = Body->Holder;
	}
	return true;
}

void UDreamCityInteractionSubsystem::CarriedBy(const FDreamCitySpotUser& User, TArray<TPair<const UDreamCityData*, FDreamCityId>>& Out) const
{
	Out.Reset();
	for (const TPair<FPieceKey, FPromoted>& Each : Promoted)
	{
		if (Each.Value.bHeld && Each.Value.Holder == User && Each.Value.City.IsValid())
		{
			Out.Emplace(Each.Value.City.Get(), Each.Key.Value);
		}
	}
	Out.Sort([](const TPair<const UDreamCityData*, FDreamCityId>& A, const TPair<const UDreamCityData*, FDreamCityId>& B) { return A.Value < B.Value; });
}

FTransform UDreamCityInteractionSubsystem::DownWhereItIs(const UDreamCityData& City, const FDreamCityId& Piece) const
{
	const FPromoted* Body = Promoted.Find(FPieceKey(TObjectKey<UDreamCityData>(&City), Piece));
	if (Body && Body->Actor.IsValid())
	{
		return DownWhere(*Body->Actor.Get(), Body->Hand.IsValid() ? Body->Hand->GetOwner() : nullptr);
	}
	const FDreamCityPieceState* State = PieceStateOf(City, Piece);
	return State && State->Where == EDreamCityPieceWhere::Moved ? State->Transform : State && State->bBakedKnown ? State->Baked : FTransform::Identity;
}

void UDreamCityInteractionSubsystem::FindCarriable(const FVector& Location, const double Radius, const double Below, const double Above, TArray<FCarriable>& Out)
{
	check(IsInGameThread());
	Out.Reset();
	// Every city of the world, its pieces in whatever asks after them first.
	if (const UWorld* World = GetWorld())
	{
		for (TActorIterator<ADreamCityActor> It(World); It; ++It)
		{
			if (const UDreamCityData* City = It->City.Get())
			{
				AddCity(*City);
			}
		}
	}
	// On the ground: neither carried nor going.
	const auto Still = [this](const UDreamCityData& City, const FDreamCityId& Piece)
	{
		const FPromoted* Body = Promoted.Find(FPieceKey(TObjectKey<UDreamCityData>(&City), Piece));
		return !Body || (!Body->bHeld && (!Body->Actor.IsValid() || !Body->Actor->IsLoose()));
	};
	const auto Near = [&Location, Radius, Below, Above](const FVector& At)
	{
		return FVector::Dist2D(At, Location) <= Radius && At.Z >= Location.Z - Below && At.Z <= Location.Z + Above;
	};
	TArray<int32> Sources;
	Cities.GetKeys(Sources);
	Sources.Sort();
	for (const int32 Source : Sources)
	{
		const UDreamCityData* City = LiveCity(Source);
		if (!City)
		{
			continue;
		}
		const FDreamCityInteractionItems& Items = City->Interaction.Items;
		// Those where they were baked, by the cells they stand in; those moved, by their states.
		TArray<int32> Found;
		DreamCity::Interaction::FindItems(City->Interaction, Location, Radius, Below, Above,
			[&Items](const int32 Item) { return (Items.Flags[Item] & DreamCity::Interaction::ItemFlags::Carried) != 0; }, 0, Found);
		for (const int32 Item : Found)
		{
			const FDreamCityPieceState* State = PieceStateOf(*City, Items.Pieces[Item]);
			if ((!State || State->Where == EDreamCityPieceWhere::There) && Still(*City, Items.Pieces[Item]))
			{
				Out.Add({ City, Item, Items.Pieces[Item], Items.TransformOf(Item) });
			}
		}
		if (const FCityPieces* Of = Pieces.Find(TObjectKey<UDreamCityData>(City)))
		{
			for (const TPair<FDreamCityId, FDreamCityPieceState>& Each : Of->States.GetStates())
			{
				if (Each.Value.Where != EDreamCityPieceWhere::Moved || !Near(Each.Value.Transform.GetLocation()) || !Still(*City, Each.Key))
				{
					continue;
				}
				const int32 Item = ItemOf(*City, Each.Key);
				if (Items.Flags.IsValidIndex(Item) && (Items.Flags[Item] & DreamCity::Interaction::ItemFlags::Carried))
				{
					Out.Add({ City, Item, Each.Key, Each.Value.Transform });
				}
			}
		}
	}
	// Nearest in all three: of two stacked, the lower to someone standing by them.
	Out.Sort([&Location](const FCarriable& A, const FCarriable& B)
	{
		return FVector::DistSquared(A.Transform.GetLocation(), Location) < FVector::DistSquared(B.Transform.GetLocation(), Location);
	});
}

FTransform UDreamCityInteractionSubsystem::DownAt(const UDreamCityData& City, const FDreamCityId& Piece, const FVector& Location, const double Yaw, const AActor* Ignore)
{
	// As big as it is now -- its body, where it was moved, as it was baked -- its foot the bottom of its box.
	const FPromoted* Body = Promoted.Find(FPieceKey(TObjectKey<UDreamCityData>(&City), Piece));
	const ADreamCityPieceActor* Actor = Body ? Body->Actor.Get() : nullptr;
	const int32 Item = ItemOf(City, Piece);
	const FDreamCityPieceState* State = PieceStateOf(City, Piece);
	const FVector Scale = Actor ? Actor->PieceTransform().GetScale3D() : State && State->Where == EDreamCityPieceWhere::Moved ? State->Transform.GetScale3D()
		: Item != INDEX_NONE ? City.Interaction.Items.TransformOf(Item).GetScale3D() : FVector::OneVector;
	double Foot = 0.0;
	if (const UStaticMesh* Mesh = Actor && Actor->Body ? Actor->Body->GetStaticMesh() : nullptr)
	{
		Foot = Mesh->GetBoundingBox().Min.Z;
	}
	else if (const FDreamCityInteractionItems& Items = City.Interaction.Items; Items.Templates.IsValidIndex(Item) && City.Interaction.Templates.IsValidIndex(Items.Templates[Item]))
	{
		const FBox& Box = City.Interaction.Templates[Items.Templates[Item]].Box;
		Foot = Box.IsValid ? Box.Min.Z : 0.0;
	}
	FVector At = Location;
	const UWorld* World = GetWorld();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(DreamCityPutDown), false, Actor);
	if (Ignore)
	{
		Params.AddIgnoredActor(Ignore);
	}
	FHitResult Hit;
	if (World && World->LineTraceSingleByChannel(Hit, Location + FVector(0.0, 0.0, 100.0), Location - FVector(0.0, 0.0, 1000.0), ECC_WorldStatic, Params))
	{
		At.Z = Hit.ImpactPoint.Z;
	}
	return FTransform(FRotator(0.0, Yaw, 0.0).Quaternion(), FVector(At.X, At.Y, At.Z - Foot * Scale.Z), Scale);
}

FTransform UDreamCityInteractionSubsystem::DownWhere(const ADreamCityPieceActor& Actor, const AActor* Ignore) const
{
	// Upright, turned about its up as it faces now; its foot on whatever is below it -- the ground, or what stands on it.
	const FTransform Now = Actor.PieceTransform();
	FTransform Out(FRotator(0.0, Now.Rotator().Yaw, 0.0).Quaternion(), Now.GetLocation(), Now.GetScale3D());
	const UStaticMesh* Mesh = Actor.Body ? Actor.Body->GetStaticMesh() : nullptr;
	const double Foot = Mesh ? Mesh->GetBoundingBox().Min.Z * Now.GetScale3D().Z : 0.0;
	const FBox Bounds = Actor.Body ? Actor.Body->Bounds.GetBox() : FBox(Now.GetLocation(), Now.GetLocation());
	const UWorld* World = GetWorld();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(DreamCityPutDown), false, &Actor);
	if (Ignore)
	{
		Params.AddIgnoredActor(Ignore);
	}
	FHitResult Hit;
	const FVector From(Now.GetLocation().X, Now.GetLocation().Y, Bounds.IsValid ? Bounds.Min.Z + 10.0 : Now.GetLocation().Z);
	if (World && World->LineTraceSingleByChannel(Hit, From, From - FVector(0.0, 0.0, 100000.0), ECC_WorldStatic, Params))
	{
		Out.SetLocation(FVector(Now.GetLocation().X, Now.GetLocation().Y, Hit.ImpactPoint.Z - Foot));
	}
	return Out;
}

void UDreamCityInteractionSubsystem::PutDown(const FPieceKey& Key, const FTransform& Where, AActor* By)
{
	FPromoted Was;
	if (!Promoted.RemoveAndCopyValue(Key, Was))
	{
		return;
	}
	if (ADreamCityPieceActor* Actor = Was.Actor.Get())
	{
		Actor->PutAway();
	}
	const UDreamCityData* City = Was.City.Get();
	if (!City)
	{
		return;
	}
	FDreamCityPieceState State;
	if (const FDreamCityPieceState* Before = PieceStateOf(*City, Key.Value))
	{
		State = *Before;
	}
	if (Was.bFromOriginal && !State.bBakedKnown)
	{
		State.Baked = Was.From;
		State.bBakedKnown = true;
	}
	State.Where = EDreamCityPieceWhere::Moved;
	State.Transform = Where;
	State.Holder = FDreamCitySpotUser();
	State.Mesh = Was.Mesh;
	State.Materials = Was.Materials;
	State.CustomData = Was.CustomData;
	State.Off &= ~(DreamCity::Interaction::PieceOff::Taken | DreamCity::Interaction::PieceOff::Knocked);
	if (State.Owner.IsNone())
	{
		State.Restore = EDreamCityPieceRestore::Round;
	}
	SetPieceState(*City, Key.Value, State);
	TellCarried(DreamCity::Tags::PieceMoved, *City, Key.Value, Was.Item, By, FDreamCitySpotUser(), false, Where.GetLocation());
}

void UDreamCityInteractionSubsystem::TendCarried()
{
	using namespace DreamCityInteractionCarryPrivate;
	// Whoever carried it gone -- the hand or its actor destroyed, or let go of -- it is put down where it is.
	TArray<FPieceKey> Gone;
	for (const TPair<FPieceKey, FPromoted>& Each : Promoted)
	{
		const USceneComponent* Hand = Each.Value.Hand.Get();
		const AActor* Owner = Hand ? Hand->GetOwner() : nullptr;
		if (Each.Value.bHeld && (!Hand || !Hand->IsRegistered() || !Owner || Owner->IsActorBeingDestroyed() || !Each.Value.Actor.IsValid()))
		{
			Gone.Add(Each.Key);
		}
	}
	for (const FPieceKey& Key : Gone)
	{
		const FPromoted& Body = Promoted.FindChecked(Key);
		const UDreamCityData* City = Body.City.Get();
		const FDreamCitySpotUser Holder = Body.Holder;
		const FTransform Where = Body.Actor.IsValid() ? DownWhere(*Body.Actor.Get(), nullptr) : FTransform::Identity;
		if (City)
		{
			UE_LOG(LogDreamCityInteraction, Log, TEXT("DCI1016: %s of %s, carried by %s, who is gone: put down where it was, at %s"), *Key.Value.ToString(), *City->City,
				*Describe(Holder), *Where.GetLocation().ToCompactString());
		}
		if (!Body.Actor.IsValid())
		{
			// Its body gone with whatever it was attached to: drawn as it was before.
			Demote(Key, false);
			if (City)
			{
				RestorePiece(*City, Key.Value);
				OnCarryLost.Broadcast(*City, Key.Value, Holder);
			}
			continue;
		}
		PutDown(Key, Where, nullptr);
		if (City)
		{
			OnCarryLost.Broadcast(*City, Key.Value, Holder);
		}
	}
}

void UDreamCityInteractionSubsystem::LetFallWhatStandsOn(const UDreamCityData& City, const int32 Item)
{
	// What stands on it -- its foot on its top, over it -- left in the air: those that react let go to fall, a body each.
	const FBox Under = DreamCity::Interaction::WorldBox(City.Interaction, Item);
	if (!Under.IsValid)
	{
		return;
	}
	const FDreamCityInteractionItems& Items = City.Interaction.Items;
	TArray<int32> Near;
	DreamCity::Interaction::FindItems(City.Interaction, Under.GetCenter(), Under.GetExtent().Size2D() + 100.0, Under.GetExtent().Z + 50.0, Under.GetExtent().Z + 300.0,
		[&Items, Item](const int32 Each) { return Each != Item && (Items.Flags[Each] & DreamCity::Interaction::ItemFlags::Reacts); }, 0, Near);
	for (const int32 Above : Near)
	{
		const FDreamCityId& Piece = Items.Pieces[Above];
		const FDreamCityPieceState* State = PieceStateOf(City, Piece);
		if (State && State->HidesOriginal())
		{
			continue;
		}
		const FBox Over = DreamCity::Interaction::WorldBox(City.Interaction, Above);
		const bool bOnTop = Over.IsValid && FMath::Abs(Over.Min.Z - Under.Max.Z) < 5.0 && Over.Min.X < Under.Max.X && Over.Max.X > Under.Min.X && Over.Min.Y < Under.Max.Y
			&& Over.Max.Y > Under.Min.Y;
		if (!bOnTop)
		{
			continue;
		}
		if (ADreamCityPieceActor* Actor = Promote(City, Piece); Actor && !Actor->IsLoose())
		{
			FPromoted& Made = Promoted.FindChecked(FPieceKey(TObjectKey<UDreamCityData>(&City), Piece));
			if (Made.bHeld)
			{
				continue;
			}
			// Kept where it comes to rest until a new round, as what it stood on is: put back unseen, it would stand on nothing.
			Made.Reaction = EDreamCityPieceReaction::Fly;
			Made.bKeep = true;
			Actor->LetGo(EDreamCityPieceReaction::Fly, FVector::ZeroVector);
			SetPieceOff(City, Above, DreamCity::Interaction::PieceOff::Knocked, true);
		}
	}
}

void UDreamCityInteractionSubsystem::TellCarried(const FGameplayTag& Tag, const UDreamCityData& City, const FDreamCityId& Piece, const int32 Item, AActor* By,
	const FDreamCitySpotUser& Holder, const bool bStowed, const FVector& Location)
{
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this);
	if (!Agents)
	{
		return;
	}
	FDreamCityPieceEvent Payload;
	Payload.City = &City;
	Payload.Piece = Piece;
	Payload.Item = Item;
	Payload.By = By;
	Payload.Holder = Holder;
	Payload.bStowed = bStowed;
	FDreamCityAgentEvent Event;
	Event.Tag = Tag;
	Event.Location = Location;
	Event.Other = By;
	Event.Payload = FInstancedStruct::Make(Payload);
	Agents->Tell(MoveTemp(Event));
}
