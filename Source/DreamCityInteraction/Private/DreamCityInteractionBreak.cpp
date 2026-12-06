// Copyright DreamMoon. All Rights Reserved.

// Pieces that break (Kits.md, react: Break; Interaction.md, Broken): what is left of one drawn where it stood, or nothing, its
// points off and told; the pieces it breaks into flung from there, each a body of its own until it comes to rest, then drawn
// where it lies until the piece is put back -- none of them kept over a save. And a door broken open, standing open until
// it is put back, whatever its lock says.

#include "DreamCityInteractionSubsystem.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityData.h"
#include "DreamCityInteraction.h"
#include "DreamCityInteractionEvents.h"
#include "DreamCityPieceActor.h"
#include "DreamCityRandom.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInterface.h"
#if WITH_EDITOR
#include "StaticMeshCompiler.h"
#endif

namespace DreamCityInteractionBreakPrivate
{
	/** How a piece's restore reads its kit's. */
	void RestoreAsKit(const FDreamCityKitReact& Kit, FDreamCityPieceState& State)
	{
		State.Restore = Kit.Restore == EDreamCityRestore::Never ? EDreamCityPieceRestore::Never : Kit.Restore == EDreamCityRestore::Round ? EDreamCityPieceRestore::Round
			: EDreamCityPieceRestore::Unseen;
		State.RestoreAfter = Kit.Restore == EDreamCityRestore::Unseen && Kit.RestoreAfter > 0.0 ? Kit.RestoreAfter : 600.0;
	}

	/** Of the materials a piece is drawn with by From, by the names of its mesh's slots, those for Target's slots -- what is
	 *  left of it and what flies from it painted as it was; a slot of no such name as Target has it. None where none matches. */
	TArray<TSoftObjectPtr<UMaterialInterface>> MaterialsLike(const UStaticMesh& Target, const UInstancedStaticMeshComponent* From)
	{
		TArray<TSoftObjectPtr<UMaterialInterface>> Out;
		const UStaticMesh* Was = From ? From->GetStaticMesh().Get() : nullptr;
		if (!Was)
		{
			return Out;
		}
		bool bAny = false;
		for (const FStaticMaterial& Slot : Target.GetStaticMaterials())
		{
			const int32 Index = Was->GetMaterialIndex(Slot.MaterialSlotName);
			UMaterialInterface* Material = Index != INDEX_NONE ? From->GetMaterial(Index) : nullptr;
			Out.Add(Material ? Material : Slot.MaterialInterface.Get());
			bAny |= Material != nullptr;
		}
		if (!bAny)
		{
			Out.Reset();
		}
		return Out;
	}

	/** An instance's custom floats: what its material draws it by -- a palette's colour, say. */
	TArray<float> CustomDataOf(const UInstancedStaticMeshComponent* From, const int32 Instance)
	{
		if (!From || Instance == INDEX_NONE || From->NumCustomDataFloats <= 0 || !From->PerInstanceSMCustomData.IsValidIndex((Instance + 1) * From->NumCustomDataFloats - 1))
		{
			return {};
		}
		return TArray<float>(From->PerInstanceSMCustomData.GetData() + Instance * From->NumCustomDataFloats, From->NumCustomDataFloats);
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
	if (IsDoor(City, Item))
	{
		return ForceDoor(City, Piece, Item, Kit, Velocity, By);
	}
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
	// How it is drawn: what is left of it and what flies from it painted as it was.
	UInstancedStaticMeshComponent* Drawn = nullptr;
	int32 Instance = INDEX_NONE;
	FindDrawn(City, Piece, Drawn, Instance);
	const TArray<float> Paint = CustomDataOf(Drawn, Instance);
	if (Left)
	{
		State.bReplaced = true;
		State.Mesh = Left;
		State.Materials = MaterialsLike(*Left, Drawn);
		if (State.CustomData.IsEmpty())
		{
			State.CustomData = Paint;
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
	const int32 Flung = Fling(City, Piece, Item, Kit, Stood, Velocity, Drawn, Paint);
	TellBroken(City, Piece, Item, By, Velocity, Flung, Stood.GetLocation());
	return true;
}

int32 UDreamCityInteractionSubsystem::Fling(const UDreamCityData& City, const FDreamCityId& Piece, const int32 Item, const FDreamCityKitReact& Kit, const FTransform& Stood,
	const FVector& Velocity, const UInstancedStaticMeshComponent* Drawn, const TConstArrayView<float> Paint)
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
	// Its pieces' meshes, loaded, and in the editor built: one still being built has its body made again once it is, and
	// what it was sent off at is lost -- it would fall where it stood.
	TArray<UStaticMesh*> Meshes;
	for (int32 Index = 0; Index < FMath::Min(Kit.Fragments.Num(), 6); ++Index)
	{
		Meshes.Add(LoadObject<UStaticMesh>(nullptr, *Kit.Fragments[Index], nullptr, LOAD_NoWarn | LOAD_Quiet));
	}
#if WITH_EDITOR
	TArray<UStaticMesh*> Building = Meshes.FilterByPredicate([](const UStaticMesh* Each) { return Each && Each->IsCompiling(); });
	if (!Building.IsEmpty())
	{
		FStaticMeshCompilingManager::Get().FinishCompilation(Building);
	}
#endif
	int32 Flung = 0;
	for (int32 Index = 0; Index < Meshes.Num(); ++Index)
	{
		UStaticMesh* Mesh = Meshes[Index];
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
		Made.Materials = MaterialsLike(*Mesh, Drawn);
		Made.CustomData = TArray<float>(Paint);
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

void UDreamCityInteractionSubsystem::FragmentsOf(const UDreamCityData& City, const FDreamCityId& Piece, TArray<FTransform>& Out) const
{
	Out.Reset();
	const TArray<FPieceKey>* Keys = Fragments.Find(FPieceKey(TObjectKey<UDreamCityData>(&City), Piece));
	if (!Keys)
	{
		return;
	}
	for (const FPieceKey& Key : *Keys)
	{
		if (const FPromoted* Body = Promoted.Find(Key); Body && Body->Actor.IsValid())
		{
			Out.Add(Body->Actor->PieceTransform());
		}
		else if (const FString* GroupKey = MovedAt.Find(Key))
		{
			const FMovedGroup* Group = MovedGroups.Find(*GroupKey);
			const UInstancedStaticMeshComponent* Component = Group ? Group->Component.Get() : nullptr;
			const int32 Instance = Group ? Group->Pieces.IndexOfByKey(Key) : INDEX_NONE;
			FTransform At;
			if (Component && Instance != INDEX_NONE && Component->GetInstanceTransform(Instance, At, /*bWorldSpace*/ true))
			{
				Out.Add(At);
			}
		}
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

bool UDreamCityInteractionSubsystem::ForceDoor(const UDreamCityData& City, const FDreamCityId& Piece, const int32 Item, const FDreamCityKitReact& Kit, const FVector& Velocity,
	AActor* By)
{
	using namespace DreamCityInteractionBreakPrivate;
	const FDreamCityKitDoor* Door = DoorBlockOf(City, Item);
	FDreamCityDoorQuery Query;
	if (!Door || Door->Kind == EDreamCityDoorOpening::Pass || !QueryDoor(City, Item, Query))
	{
		return false;
	}
	FDreamCityPieceState State;
	if (const FDreamCityPieceState* Before = PieceStateOf(City, Piece))
	{
		State = *Before;
	}
	if (State.Off & DreamCity::Interaction::PieceOff::Broken)
	{
		return false;
	}
	// The way it was hit from: from before its face, going in -- swung into it -- or from behind, going out; as it may swing, or
	// slid.
	FDreamCityDoorWay Way;
	const bool bFromOutside = !DoorWay(City, Item, Way) || FVector::DotProduct(Velocity, Way.In) >= 0.0;
	const float To = Door->Kind == EDreamCityDoorOpening::Slide || Door->Swing == EDreamCityDoorSwing::Out ? 1.0f
		: Door->Swing == EDreamCityDoorSwing::In ? -1.0f : bFromOutside ? -1.0f : 1.0f;
	const APawn* Pawn = Cast<APawn>(By);
	const FDreamCitySpotUser User = Pawn && Pawn->IsPlayerControlled() ? FDreamCitySpotUser::OfPlayer(0) : FDreamCitySpotUser();
	// Its leaf flung where it gives pieces to break into; swung open where it does not -- open whatever its lock says, and left so.
	TellDoor(DreamCity::Tags::DoorOpened, Query, User, bFromOutside ? EDreamCityDoorSide::Outside : EDreamCityDoorSide::Inside, /*bForce*/ true, EDreamCityDoorAccess::Open,
		EDreamCityDoorLayer::Default, By);
	if (IsDoorLocked(City, Item) == EDreamCityDoorAccess::NotReady)
	{
		UE_LOG(LogDreamCityInteraction, Log, TEXT("DCI1019: door %d of %s broken open, what is behind it not ready: it stands open, nobody let through"), Item, *City.City);
	}
	// Shut of itself no more, whatever it was going to.
	ShutsAt.Remove(TPair<TObjectKey<UDreamCityData>, FDreamCityId>(TObjectKey<UDreamCityData>(&City), Piece));
	if (!Kit.Fragments.IsEmpty())
	{
		State.Where = EDreamCityPieceWhere::Hidden;
		State.DoorOpen = To;
		State.Off |= DreamCity::Interaction::PieceOff::Broken;
		if (State.Owner.IsNone())
		{
			RestoreAsKit(Kit, State);
		}
		SetPieceState(City, Piece, State);
		SetPieceOff(City, Item, DreamCity::Interaction::PieceOff::Broken, true);
		UInstancedStaticMeshComponent* Drawn = nullptr;
		int32 Instance = INDEX_NONE;
		FindDrawn(City, Piece, Drawn, Instance);
		Fling(City, Piece, Item, Kit, City.Interaction.Items.TransformOf(Item), Velocity, Drawn, CustomDataOf(Drawn, Instance));
		OnDoorAccessChanged.Broadcast(&City, TArray<int32>{ Item });
		return true;
	}
	State.Off |= DreamCity::Interaction::PieceOff::Broken;
	if (State.Owner.IsNone())
	{
		RestoreAsKit(Kit, State);
	}
	SetPieceState(City, Piece, State);
	SetPieceOff(City, Item, DreamCity::Interaction::PieceOff::Broken, true);
	MoveDoor(City, Item, To, User, By);
	return true;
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
