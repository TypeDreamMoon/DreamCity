// Copyright DreamMoon. All Rights Reserved.

// Pieces that break (Kits.md, react: Break; Interaction.md, Broken): what is left of one drawn where it stood, or nothing, its
// points off and told; the pieces it breaks into flung from there, each a body of its own until it comes to rest, then drawn
// where it lies until the piece is put back -- none of them kept over a save.

#include "DreamCityInteractionSubsystem.h"

#include "DreamCityAgentsSubsystem.h"
#include "DreamCityData.h"
#include "DreamCityInteraction.h"
#include "DreamCityInteractionEvents.h"
#include "DreamCityPieceActor.h"
#include "DreamCityRandom.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"

namespace DreamCityInteractionBreakPrivate
{
	/** How a piece's restore reads its kit's. */
	void RestoreAsKit(const FDreamCityKitReact& Kit, FDreamCityPieceState& State)
	{
		State.Restore = Kit.Restore == EDreamCityRestore::Never ? EDreamCityPieceRestore::Never : Kit.Restore == EDreamCityRestore::Round ? EDreamCityPieceRestore::Round
			: EDreamCityPieceRestore::Unseen;
		State.RestoreAfter = Kit.Restore == EDreamCityRestore::Unseen && Kit.RestoreAfter > 0.0 ? Kit.RestoreAfter : 600.0;
	}

	/** The identity of a piece's Index-th fragment: its own, never a city's piece's. */
	FDreamCityId FragmentOf(const FDreamCityId& Piece, const int32 Index)
	{
		return FDreamCityId(EDreamCityIdKind::Instance, DreamCity::SeedFor(DreamCity::SeedFor(Piece.Value, TEXT("fragment")), *FString::Printf(TEXT("%d"), Index)));
	}
}

bool UDreamCityInteractionSubsystem::BreakPiece(const UDreamCityData& City, const FDreamCityId& Piece, const int32 Item, const FDreamCityKitReact& Kit, const FVector& Velocity,
	AActor* By)
{
	using namespace DreamCityInteractionBreakPrivate;
	FDreamCityPieceState State;
	if (const FDreamCityPieceState* Before = PieceStateOf(City, Piece))
	{
		State = *Before;
	}
	// Broken once: what is left of it stays as it is.
	if (State.Off & DreamCity::Interaction::PieceOff::Broken)
	{
		return false;
	}
	const FPieceKey Key(TObjectKey<UDreamCityData>(&City), Piece);
	if (Promoted.Contains(Key))
	{
		Demote(Key, false);
	}
	if (const FDreamCityPieceState* Now = PieceStateOf(City, Piece))
	{
		State = *Now;
	}
	const FTransform Stood = State.Where == EDreamCityPieceWhere::Moved ? State.Transform : City.Interaction.Items.TransformOf(Item);
	// What is left of it where it stood, or nothing: an asset baked before pieces broke so has neither, and goes.
	UStaticMesh* Left = Kit.Broken.IsEmpty() ? nullptr : LoadObject<UStaticMesh>(nullptr, *Kit.Broken, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (Kit.Broken.IsEmpty() && Kit.Fragments.IsEmpty() && !Kit.Pieces.IsEmpty() && !SaidNoBreaker.Contains(Kit.Pieces))
	{
		SaidNoBreaker.Add(Kit.Pieces);
		UE_LOG(LogDreamCityInteraction, Warning, TEXT("DCI1018: %s of %s breaks into a geometry collection (%s), and nothing here breaks one: it is put away whole"), *Piece.ToString(), *City.City,
			*Kit.Pieces);
	}
	if (Left)
	{
		State.bReplaced = true;
		State.Mesh = Left;
		State.Materials.Reset();
		if (State.Where != EDreamCityPieceWhere::Moved && !State.bBakedKnown)
		{
			State.Baked = Stood;
			State.bBakedKnown = true;
		}
	}
	else
	{
		State.Where = EDreamCityPieceWhere::Hidden;
	}
	State.Off |= DreamCity::Interaction::PieceOff::Broken;
	if (State.Owner.IsNone())
	{
		RestoreAsKit(Kit, State);
	}
	SetPieceState(City, Piece, State);
	SetPieceOff(City, Item, DreamCity::Interaction::PieceOff::Broken, true);
	SetLightsOff(City, Item, true);
	const int32 Flung = Fling(City, Piece, Item, Kit, Stood, Velocity);
	TellBroken(City, Piece, Item, By, Velocity, Flung, Stood.GetLocation());
	return true;
}

int32 UDreamCityInteractionSubsystem::Fling(const UDreamCityData& City, const FDreamCityId& Piece, const int32 Item, const FDreamCityKitReact& Kit, const FTransform& Stood,
	const FVector& Velocity)
{
	using namespace DreamCityInteractionBreakPrivate;
	UWorld* World = GetWorld();
	if (!World || Kit.Fragments.IsEmpty())
	{
		return 0;
	}
	// Each of its pieces made as it stood -- they are modelled about its origin, together it as it was -- and sent on the way it
	// was hit, spread as its identity says, the same each time.
	const FPieceKey Owner(TObjectKey<UDreamCityData>(&City), Piece);
	FDreamCityRandom Spread(DreamCity::SeedFor(Piece.Value, TEXT("fling")));
	const double Mass = Kit.Mass > 0.0 ? Kit.Mass / Kit.Fragments.Num() : 0.0;
	const FVector Came = Velocity.IsNearlyZero() ? FVector(0.0, 0.0, 100.0) : Velocity;
	int32 Flung = 0;
	for (int32 Index = 0; Index < FMath::Min(Kit.Fragments.Num(), 6); ++Index)
	{
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Kit.Fragments[Index], nullptr, LOAD_NoWarn | LOAD_Quiet);
		const double Turn = Spread.Range(-35.0, 35.0);
		const double Pace = Spread.Range(0.45, 0.75);
		const double Up = Spread.Range(80.0, 260.0);
		if (!Mesh)
		{
			continue;
		}
		const FPieceKey Key(TObjectKey<UDreamCityData>(&City), FragmentOf(Piece, Index));
		FPromoted Made;
		Made.City = &City;
		Made.Item = INDEX_NONE;
		Made.Mesh = Mesh;
		Made.From = Stood;
		Made.Reaction = EDreamCityPieceReaction::Fly;
		Made.FragmentOf = Piece;
		ADreamCityPieceActor* Actor = TakeBody(Key, MoveTemp(Made), *Mesh, Mass);
		if (!Actor)
		{
			UE_LOG(LogDreamCityInteraction, Log, TEXT("DCI1017: no body left for a piece of %s of %s broken: %d of its %d flung"), *Piece.ToString(), *City.City, Flung, Kit.Fragments.Num());
			break;
		}
		const FVector Way = FRotator(0.0, Turn, 0.0).RotateVector(FVector(Came.X, Came.Y, 0.0)) * Pace + FVector(0.0, 0.0, Up);
		Actor->LetGo(EDreamCityPieceReaction::Fly, Way, /*bDebris*/ true);
		Fragments.FindOrAdd(Owner).AddUnique(Key);
		++Flung;
	}
	return Flung;
}

void UDreamCityInteractionSubsystem::ClearFragments(const FPieceKey& Owner)
{
	TArray<FPieceKey> Keys;
	if (!Fragments.RemoveAndCopyValue(Owner, Keys))
	{
		return;
	}
	for (const FPieceKey& Key : Keys)
	{
		if (FPromoted* Body = Promoted.Find(Key))
		{
			if (ADreamCityPieceActor* Actor = Body->Actor.Get())
			{
				Actor->PutAway();
			}
			Promoted.Remove(Key);
		}
		UndrawMoved(Key);
	}
}

int32 UDreamCityInteractionSubsystem::NumFragments() const
{
	int32 Count = 0;
	for (const TPair<FPieceKey, TArray<FPieceKey>>& Each : Fragments)
	{
		Count += Each.Value.Num();
	}
	return Count;
}

void UDreamCityInteractionSubsystem::TellBroken(const UDreamCityData& City, const FDreamCityId& Piece, const int32 Item, AActor* By, const FVector& Velocity, const int32 Flung,
	const FVector& Location)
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
	Payload.Velocity = Velocity;
	Payload.Reaction = EDreamCityPieceReaction::Break;
	Payload.Flung = Flung;
	FDreamCityAgentEvent Event;
	Event.Tag = DreamCity::Tags::PieceBroken;
	Event.Location = Location;
	Event.Other = By;
	Event.Speed = float(Velocity.Size());
	Event.Payload = FInstancedStruct::Make(Payload);
	Agents->Tell(MoveTemp(Event));
}
