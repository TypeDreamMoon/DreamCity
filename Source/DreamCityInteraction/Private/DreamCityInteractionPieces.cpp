// Copyright DreamMoon. All Rights Reserved.

// How a world's cities' pieces stand where they differ from how they were baked: each city's states, shown on its cells as
// they are drawn -- the original instance hidden -- and what draws a piece moved or changed, on an actor of the
// interaction's own.

#include "Components/InstancedStaticMeshComponent.h"
#include "DreamCityActor.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityData.h"
#include "DreamCityDrawnCells.h"
#include "DreamCityNight.h"
#include "DreamCityInteractionEvents.h"
#include "DreamCityInteractionSubsystem.h"
#include "DreamCityPieceActor.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "Misc/ScopeExit.h"

namespace DreamCityInteractionPiecesPrivate
{
	/** An instance's transform that draws nothing and has no body (Interaction.md: how a piece is hidden). */
	FTransform Nothing(const FTransform& At)
	{
		return FTransform(At.GetRotation(), At.GetLocation(), FVector::ZeroVector);
	}

	/** What draws a piece moved or changed is grouped by: its mesh, its materials and how many custom floats it has. */
	FString GroupOf(const FDreamCityPieceState& State)
	{
		FString Key = State.Mesh.ToSoftObjectPath().ToString();
		for (const TSoftObjectPtr<UMaterialInterface>& Material : State.Materials)
		{
			Key += TEXT('|');
			Key += Material.ToSoftObjectPath().ToString();
		}
		Key += FString::Printf(TEXT("#%d"), State.CustomData.Num());
		return Key;
	}
}

const FDreamCityPieceState* UDreamCityInteractionSubsystem::PieceStateOf(const UDreamCityData& City, const FDreamCityId& Piece) const
{
	const FCityPieces* Of = Pieces.Find(TObjectKey<UDreamCityData>(&City));
	return Of ? Of->States.Find(Piece) : nullptr;
}

const FDreamCityPieceStates* UDreamCityInteractionSubsystem::PieceStatesOf(const UDreamCityData& City) const
{
	const FCityPieces* Of = Pieces.Find(TObjectKey<UDreamCityData>(&City));
	return Of ? &Of->States : nullptr;
}

void UDreamCityInteractionSubsystem::SetPieceState(const UDreamCityData& City, const FDreamCityId& Piece, const FDreamCityPieceState& State)
{
	SetPieceStateAs(City, Piece, State, /*bCarryKept*/ true);
}

void UDreamCityInteractionSubsystem::SetPieceStateAs(const UDreamCityData& City, const FDreamCityId& Piece, const FDreamCityPieceState& Given, const bool bCarryKept)
{
	check(IsInGameThread());
	const TObjectKey<UDreamCityData> Key(&City);
	FCityPieces& Of = Pieces.FindOrAdd(Key);
	Of.City = &City;
	FDreamCityPieceState Was;
	const bool bWas = Of.States.Find(Piece) != nullptr;
	if (bWas)
	{
		Was = *Of.States.Find(Piece);
	}
	// Kept over rounds, however it is changed; but as it is put back or let go of.
	FDreamCityPieceState State = Given;
	State.bKept |= bCarryKept && bWas && Was.bKept;
	const FBox Before = BoxOf(City, Piece, bWas ? &Was : nullptr);
	// A piece of a lot's merged collision there to hit as long as its original is shown: told only as that changes, whoever
	// changes it -- one of two who hid it putting it back leaves it hidden still.
	// Withheld, hidden all the same (SetPiecesWithheld).
	const bool bWithheld = IsWithheld(&Of, Piece);
	const bool bWasHidden = (bWas && Was.HidesOriginal()) || bWithheld;
	if (State.IsAsBaked())
	{
		// As it was baked: its state let go of, the original shown again.
		if (!bWas)
		{
			return;
		}
		Of.States.Remove(Piece);
		UndrawMoved({ Key, Piece });
		ApplyToOriginal(City, Piece, nullptr, &Was);
		SetLightsOff(City, ItemOf(City, Piece), bWithheld);
		TellOff(City, Piece, Was.Off, 0u);
		if (bWasHidden && !bWithheld)
		{
			DreamCity::Drawn::SetPieceCollision(City, Piece, true);
		}
		if (Was.Where == EDreamCityPieceWhere::Moved)
		{
			TellBlockers();
		}
		if (const FBox After = BoxOf(City, Piece, nullptr); After != Before && !IsDoor(City, ItemOf(City, Piece)))
		{
			TellAreaChanged(City, Before, After);
		}
		TellDoorChanged(City, Piece, Was, FDreamCityPieceState());
		return;
	}
	FDreamCityPieceState Made = State;
	Made.ChangedAt = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	// What it was learnt to be baked as and drawn with, kept.
	if (bWas && !Made.bBakedKnown && Was.bBakedKnown)
	{
		Made.Baked = Was.Baked;
		Made.bBakedKnown = true;
	}
	if (bWas && Made.CustomData.IsEmpty())
	{
		Made.CustomData = Was.CustomData;
	}
	if (bWas && Made.Mesh.IsNull() && !Made.bReplaced)
	{
		Made.Mesh = Was.Mesh;
		Made.Materials = Was.Materials;
	}
	FDreamCityPieceState& Kept = Of.States.Set(Piece, Made);
	ApplyToOriginal(City, Piece, &Kept, bWas ? &Was : nullptr);
	if (Kept.IsDrawnElsewhere())
	{
		DrawMoved({ Key, Piece }, Kept);
	}
	else
	{
		UndrawMoved({ Key, Piece });
	}
	if (Kept.Where == EDreamCityPieceWhere::Moved || (bWas && Was.Where == EDreamCityPieceWhere::Moved))
	{
		TellBlockers();
	}
	// A lamp moved, bent or hidden shines no more; a piece of a lot's merged collision is there to hit no more either.
	const bool bHidden = Kept.HidesOriginal() || bWithheld;
	SetLightsOff(City, ItemOf(City, Piece), bHidden);
	TellOff(City, Piece, bWas ? Was.Off : 0u, Kept.Off);
	if (bHidden != bWasHidden)
	{
		DreamCity::Drawn::SetPieceCollision(City, Piece, !bHidden);
	}
	// Where it stands told only as that changes: not for a game's flags, nor a door -- its opening and lock told as its access.
	if (const FBox After = BoxOf(City, Piece, &Kept); After != Before && !IsDoor(City, ItemOf(City, Piece)))
	{
		TellAreaChanged(City, Before, After);
	}
	TellDoorChanged(City, Piece, bWas ? Was : FDreamCityPieceState(), Kept);
	// Too many changed that may be put back: the one changed longest ago and seen by nobody lately put back. Those held to --
	// its owner's, kept over rounds, in someone's hands -- neither put back nor counted, so many of them leaving the others
	// their room all the same.
	if (Of.States.NumMayGo() > FDreamCityPieceStates::Capacity)
	{
		const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
		const FDreamCityId Oldest = Of.States.Oldest([Now](const FDreamCityId&, const FDreamCityPieceState& Each)
		{
			return !FDreamCityPieceStates::IsHeldTo(Each) && Now - Each.SeenAt > 5.0;
		});
		if (Oldest.IsValid())
		{
			if (Now - SaidFull >= 10.0)
			{
				SaidFull = Now;
				UE_LOG(LogDreamCityInteraction, Display, TEXT("DCI1009: %s has %d pieces changed that may be put back, more than the %d kept (and %d held to): the oldest put back as they were"),
					*City.City, Of.States.NumMayGo(), FDreamCityPieceStates::Capacity, Of.States.NumHeldTo());
			}
			RestorePiece(City, Oldest);
		}
	}
}

void UDreamCityInteractionSubsystem::ForEachObstacle(const UDreamCityData& City, const FBox& Where, const TFunctionRef<void(const FDreamCityId& Piece, const FBox& Box)> Do)
{
	check(IsInGameThread());
	using namespace DreamCity::Interaction::ItemFlags;
	if (!Where.IsValid)
	{
		return;
	}
	const FDreamCityInteractionItems& Items = City.Interaction.Items;
	const TObjectKey<UDreamCityData> Key(&City);
	const auto Moves = [&Items](const int32 Item)
	{
		return Items.Flags.IsValidIndex(Item) && (Items.Flags[Item] & (Reacts | Carried)) && !(Items.Flags[Item] & (Door | Marked));
	};
	// At rest: neither carried nor going.
	const auto Settled = [this, &Key](const FDreamCityId& Piece)
	{
		const FPromoted* Body = Promoted.Find(FPieceKey(Key, Piece));
		return !Body || (!Body->bHeld && (!Body->Actor.IsValid() || !Body->Actor->IsLoose()));
	};
	TArray<TPair<FDreamCityId, FBox>> Found;
	// Where they were baked, by the cells they stand in -- far enough round for a lamp's arm -- as baked, or bent there.
	TArray<int32> Near;
	DreamCity::Interaction::FindItems(City.Interaction, Where.GetCenter(), Where.GetExtent().Size2D() + 500.0, Where.GetExtent().Z + 500.0, Where.GetExtent().Z + 500.0, Moves, 0,
		Near);
	for (const int32 Item : Near)
	{
		const FDreamCityId& Piece = Items.Pieces[Item];
		const FDreamCityPieceState* State = PieceStateOf(City, Piece);
		if ((State && State->Where != EDreamCityPieceWhere::There) || !Settled(Piece) || IsPieceWithheld(City, Piece))
		{
			continue;
		}
		const FBox Box = State && State->bReplaced ? BoxOf(City, Piece, State) : DreamCity::Interaction::WorldBox(City.Interaction, Item);
		if (Box.IsValid && Box.Intersect(Where))
		{
			Found.Emplace(Piece, Box);
		}
	}
	// Moved, by their states: where they are now.
	if (const FCityPieces* Of = Pieces.Find(Key))
	{
		for (const TPair<FDreamCityId, FDreamCityPieceState>& Each : Of->States.GetStates())
		{
			if (Each.Value.Where != EDreamCityPieceWhere::Moved || !Settled(Each.Key) || !Moves(ItemOf(City, Each.Key)))
			{
				continue;
			}
			const FBox Box = BoxOf(City, Each.Key, &Each.Value);
			if (Box.IsValid && Box.Intersect(Where))
			{
				Found.Emplace(Each.Key, Box);
			}
		}
	}
	for (const TPair<FDreamCityId, FBox>& Each : Found)
	{
		Do(Each.Key, Each.Value);
	}
}

void UDreamCityInteractionSubsystem::TellOff(const UDreamCityData& City, const FDreamCityId& Piece, const uint32 Was, const uint32 Is)
{
	// The city's own reasons alone: a game says its own.
	const uint32 Mine = DreamCity::Interaction::PieceOff::FirstOfGames - 1u;
	const uint32 Changed = (Was ^ Is) & Mine;
	const int32 Item = Changed ? ItemOf(City, Piece) : INDEX_NONE;
	if (Item == INDEX_NONE)
	{
		return;
	}
	for (uint32 Bit = 1u; Bit & Mine; Bit <<= 1)
	{
		if (Changed & Bit)
		{
			SetPieceOff(City, Item, Bit, (Is & Bit) != 0u);
		}
	}
}

bool UDreamCityInteractionSubsystem::SetLightsOff(const UDreamCityData& City, const int32 Item, const bool bOff)
{
	const FDreamCityInteractionItems& Items = City.Interaction.Items;
	if (!Items.FirstLinks.IsValidIndex(Item) || Items.FirstLinks[Item] == INDEX_NONE || !Items.LinkCounts.IsValidIndex(Item))
	{
		return false;
	}
	TArray<FDreamCityId> Lit;
	for (int32 Link = Items.FirstLinks[Item]; Link < Items.FirstLinks[Item] + Items.LinkCounts[Item] && Items.Links.IsValidIndex(Link); ++Link)
	{
		const FDreamCityPoint* Point = City.Points.FindByPredicate([&](const FDreamCityPoint& Each) { return Each.Id == Items.Links[Link]; });
		if (Point && Point->HasTag(DreamCity::PointTags::Light))
		{
			Lit.Add(Point->Id);
		}
	}
	if (Lit.IsEmpty() || !GetWorld())
	{
		return false;
	}
	for (TActorIterator<ADreamCityActor> It(GetWorld()); It; ++It)
	{
		if (It->City == &City && It->Night)
		{
			for (const FDreamCityId& Point : Lit)
			{
				It->Night->SetPointOff(Point, bOff);
			}
		}
	}
	return true;
}

void UDreamCityInteractionSubsystem::TellBlockers()
{
	if (TellingHeld > 0)
	{
		bBlockersOwed = true;
		return;
	}
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this);
	if (!Agents)
	{
		return;
	}
	TArray<FDreamCityBlocker> Blockers;
	for (const TPair<TObjectKey<UDreamCityData>, FCityPieces>& Of : Pieces)
	{
		const UDreamCityData* City = Of.Value.City.Get();
		for (const TPair<FDreamCityId, FDreamCityPieceState>& Each : Of.Value.States.GetStates())
		{
			const FDreamCityPieceState& State = Each.Value;
			const UStaticMesh* Mesh = State.Where == EDreamCityPieceWhere::Moved ? State.Mesh.Get() : nullptr;
			// A door open is no more in the way than one shut: people come and go through them all day.
			if (!Mesh || (City && IsDoor(*City, ItemOf(*City, Each.Key))))
			{
				continue;
			}
			// The box of its mesh as it lies, and the mesh, to read what of it takes the ground.
			const FBox Local = Mesh->GetBoundingBox();
			FDreamCityBlocker& Blocker = Blockers.AddDefaulted_GetRef();
			Blocker.Where = FTransform(State.Transform.GetRotation(), State.Transform.TransformPosition(Local.GetCenter()));
			Blocker.HalfSize = Local.GetExtent() * State.Transform.GetScale3D().GetAbs();
			Blocker.Mesh = Mesh;
			Blocker.MeshWhere = State.Transform;
		}
	}
	Agents->SetBlockers(this, MoveTemp(Blockers));
}

void UDreamCityInteractionSubsystem::HoldTelling()
{
	++TellingHeld;
}

void UDreamCityInteractionSubsystem::LetGoTelling()
{
	if (TellingHeld == 0 || --TellingHeld > 0)
	{
		return;
	}
	TMap<TObjectKey<UDreamCityData>, TArray<FBox>> Areas = MoveTemp(HeldAreas);
	HeldAreas.Reset();
	if (bBlockersOwed)
	{
		bBlockersOwed = false;
		TellBlockers();
	}
	if (Areas.IsEmpty())
	{
		return;
	}
	bTellingAreas = true;
	ON_SCOPE_EXIT
	{
		bTellingAreas = false;
		OnAreasTold.Broadcast();
	};
	for (TPair<TObjectKey<UDreamCityData>, TArray<FBox>>& Of : Areas)
	{
		const UDreamCityData* City = Of.Key.ResolveObjectPtr();
		const TArray<FBox>& Boxes = Of.Value;
		if (!City || Boxes.IsEmpty())
		{
			continue;
		}
		// Those within the gap of each other as one: each box by the squares it reaches into, those of a square met paired.
		constexpr double Square = 2000.0;
		TArray<int32> Parent;
		Parent.SetNum(Boxes.Num());
		for (int32 Index = 0; Index < Boxes.Num(); ++Index)
		{
			Parent[Index] = Index;
		}
		const auto Root = [&Parent](int32 Index)
		{
			while (Parent[Index] != Index)
			{
				Parent[Index] = Parent[Parent[Index]];
				Index = Parent[Index];
			}
			return Index;
		};
		TMap<FIntVector, TArray<int32>> Squares;
		for (int32 Index = 0; Index < Boxes.Num(); ++Index)
		{
			const FBox Reach = Boxes[Index].ExpandBy(HeldAreaGap * 0.5);
			const FIntVector From(FMath::FloorToInt32(Reach.Min.X / Square), FMath::FloorToInt32(Reach.Min.Y / Square), FMath::FloorToInt32(Reach.Min.Z / Square));
			const FIntVector To(FMath::FloorToInt32(Reach.Max.X / Square), FMath::FloorToInt32(Reach.Max.Y / Square), FMath::FloorToInt32(Reach.Max.Z / Square));
			for (int32 Z = From.Z; Z <= To.Z; ++Z)
			{
				for (int32 Y = From.Y; Y <= To.Y; ++Y)
				{
					for (int32 X = From.X; X <= To.X; ++X)
					{
						TArray<int32>& In = Squares.FindOrAdd(FIntVector(X, Y, Z));
						for (const int32 Other : In)
						{
							if (Root(Other) != Root(Index) && Boxes[Other].ExpandBy(HeldAreaGap * 0.5).Intersect(Reach))
							{
								Parent[Root(Other)] = Root(Index);
							}
						}
						In.Add(Index);
					}
				}
			}
		}
		TMap<int32, FBox> Merged;
		for (int32 Index = 0; Index < Boxes.Num(); ++Index)
		{
			FBox& Into = Merged.FindOrAdd(Root(Index), FBox(ForceInit));
			Into += Boxes[Index];
		}
		for (const TPair<int32, FBox>& Each : Merged)
		{
			OnAreaChanged.Broadcast(*City, Each.Value, FBox(ForceInit));
		}
	}
}

void UDreamCityInteractionSubsystem::TellAreaChanged(const UDreamCityData& City, const FBox& Before, const FBox& After)
{
	if (TellingHeld == 0)
	{
		OnAreaChanged.Broadcast(City, Before, After);
		return;
	}
	TArray<FBox>& Held = HeldAreas.FindOrAdd(TObjectKey<UDreamCityData>(&City));
	for (const FBox& Box : { Before, After })
	{
		if (Box.IsValid)
		{
			Held.Add(Box);
		}
	}
}

void UDreamCityInteractionSubsystem::ApplyToOriginal(const UDreamCityData& City, const FDreamCityId& Piece, FDreamCityPieceState* State, const FDreamCityPieceState* Was)
{
	using namespace DreamCityInteractionPiecesPrivate;
	UInstancedStaticMeshComponent* Component = nullptr;
	int32 Instance = INDEX_NONE;
	if (!FindDrawn(City, Piece, Component, Instance) || Instance >= Component->GetInstanceCount())
	{
		return;
	}
	if (!State || !State->HidesOriginal())
	{
		// Put back where it was baked: as the hidden instance was before it was hidden.
		const FDreamCityPieceState* Known = State && State->bBakedKnown ? State : Was && Was->bBakedKnown ? Was : nullptr;
		// Withheld still: left drawn as nothing, where it was baked learnt for it to be drawn again.
		FCityPieces* Of = Pieces.Find(TObjectKey<UDreamCityData>(&City));
		if (FTransform* Withheld = Of && !Of->Withheld.IsEmpty() ? Of->Withheld.Find(Piece) : nullptr)
		{
			FTransform Drawn;
			Component->GetInstanceTransform(Instance, Drawn, /*bWorldSpace*/ true);
			const FTransform At = Known ? Known->Baked : Drawn;
			if (Withheld->GetScale3D().IsNearlyZero() && !At.GetScale3D().IsNearlyZero())
			{
				*Withheld = At;
			}
			if (!Drawn.GetScale3D().IsNearlyZero())
			{
				Redraw(*Component, Instance, Nothing(Drawn));
			}
			return;
		}
		if (Known)
		{
			Redraw(*Component, Instance, Known->Baked);
		}
		return;
	}
	FTransform Drawn;
	Component->GetInstanceTransform(Instance, Drawn, /*bWorldSpace*/ true);
	if (!State->bBakedKnown && !Drawn.GetScale3D().IsNearlyZero())
	{
		State->Baked = Drawn;
		State->bBakedKnown = true;
	}
	// Drawn as the city drew it, wherever it is drawn now.
	if (State->CustomData.IsEmpty() && Component->NumCustomDataFloats > 0)
	{
		const int32 Floats = Component->NumCustomDataFloats;
		State->CustomData = TArray<float>(Component->PerInstanceSMCustomData.GetData() + Instance * Floats, Floats);
	}
	if (State->Mesh.IsNull() && !State->bReplaced)
	{
		State->Mesh = Component->GetStaticMesh();
		State->Materials.Reset();
		for (int32 Slot = 0; Slot < Component->GetNumMaterials(); ++Slot)
		{
			State->Materials.Add(Component->GetMaterial(Slot));
		}
	}
	if (!Drawn.GetScale3D().IsNearlyZero())
	{
		Redraw(*Component, Instance, Nothing(Drawn));
	}
}

void UDreamCityInteractionSubsystem::ApplyToCell(FDrawnCell& Cell)
{
	const UDreamCityData* City = Cell.City.Get();
	if (!City)
	{
		return;
	}
	FCityPieces* Of = Pieces.Find(TObjectKey<UDreamCityData>(City));
	const FBox Near = Cell.Bounds.ExpandBy(100.0);
	// Those with a body of their own drawn by it, not by the cell again.
	for (const TPair<FPieceKey, FPromoted>& Each : Promoted)
	{
		int32 Group = INDEX_NONE;
		int32 Instance = INDEX_NONE;
		if (Each.Key.Key == TObjectKey<UDreamCityData>(City) && Each.Value.bFromOriginal && FindIn(Cell, Each.Key.Value, Group, Instance))
		{
			UInstancedStaticMeshComponent* Original = Cell.Groups[Group].Component.Get();
			Redraw(*Original, Instance, FTransform(Each.Value.From.GetRotation(), Each.Value.From.GetLocation(), FVector::ZeroVector));
		}
	}
	if (!Of)
	{
		return;
	}
	// Those withheld hidden in it again, after those of states of their own -- what each was baked as learnt from it first.
	ON_SCOPE_EXIT
	{
		if (FCityPieces* Again = Pieces.Find(TObjectKey<UDreamCityData>(City)); Again && !Again->Withheld.IsEmpty())
		{
			DrawWithheld(Cell, Again->Withheld, nullptr, true);
		}
	};
	if (Of->States.Num() == 0)
	{
		return;
	}
	TArray<FDreamCityId> Here;
	for (const TPair<FDreamCityId, FDreamCityPieceState>& Each : Of->States.GetStates())
	{
		// Where it was baked is known once it was found drawn: only those that may be in this cell looked for in it.
		if (Each.Value.HidesOriginal() && (!Each.Value.bBakedKnown || Near.IsInsideOrOn(Each.Value.Baked.GetLocation())))
		{
			Here.Add(Each.Key);
		}
	}
	for (const FDreamCityId& Piece : Here)
	{
		int32 Group = INDEX_NONE;
		int32 Instance = INDEX_NONE;
		if (!FindIn(Cell, Piece, Group, Instance))
		{
			continue;
		}
		FDreamCityPieceState* State = Of->States.FindToLearn(Piece);
		const bool bLearnt = !State->bBakedKnown;
		ApplyToOriginal(*City, Piece, State, nullptr);
		// The cell's lots' merged collision made again as it was baked, with it: its piece there to hit no more again.
		DreamCity::Drawn::SetPieceCollision(*City, Piece, false);
		// Changed in place, unseen until now: drawn so once what it was baked as is known.
		if (bLearnt && State->IsDrawnElsewhere())
		{
			DrawMoved({ TObjectKey<UDreamCityData>(City), Piece }, *State);
		}
	}
}

void UDreamCityInteractionSubsystem::MoveSpots(const UDreamCityData& City, const int32 Item, TArray<FDreamCitySpot>& Spots) const
{
	const FDreamCityInteractionItems& Items = City.Interaction.Items;
	const FDreamCityPieceState* State = Items.Pieces.IsValidIndex(Item) ? PieceStateOf(City, Items.Pieces[Item]) : nullptr;
	// A door's ways through stay where its doorway is, however it stands open.
	if (!State || State->Where != EDreamCityPieceWhere::Moved || IsDoor(City, Item)
		|| (State->Off & (DreamCity::Interaction::PieceOff::Knocked | DreamCity::Interaction::PieceOff::Bent)))
	{
		return;
	}
	// Each as it stood to its piece, the piece where it was moved; its scale its own still.
	const FTransform Baked = Items.TransformOf(Item);
	const FTransform From(Baked.GetRotation(), Baked.GetLocation());
	const FTransform To(State->Transform.GetRotation(), State->Transform.GetLocation());
	const FQuat Turn = To.GetRotation() * From.GetRotation().Inverse();
	for (FDreamCitySpot& Spot : Spots)
	{
		Spot.Transform = Spot.Transform.GetRelativeTransform(From) * To;
		for (FVector& Way : Spot.Enter)
		{
			Way = Turn.RotateVector(Way);
		}
		if (Spot.bTouch)
		{
			Spot.Touch = To.TransformPosition(From.InverseTransformPosition(Spot.Touch));
		}
	}
}

bool UDreamCityInteractionSubsystem::HasInstance(const UDreamCityData& City, const FDreamCityId& Piece) const
{
	if (City.FindMadePiece(Piece))
	{
		return false;
	}
	for (const TArray<FDreamCityInstanceGroup>* Groups : { &City.Instances, &City.StreetPieces })
	{
		for (const FDreamCityInstanceGroup& Group : *Groups)
		{
			if (Group.Instances.Contains(Piece))
			{
				return true;
			}
		}
	}
	return false;
}

bool UDreamCityInteractionSubsystem::HidePiece(const UDreamCityData& City, const FDreamCityId& Piece, const FName Owner)
{
	UInstancedStaticMeshComponent* Component = nullptr;
	int32 Instance = INDEX_NONE;
	if (!FindDrawn(City, Piece, Component, Instance) && !HasInstance(City, Piece))
	{
		UE_LOG(LogDreamCityInteraction, Warning, TEXT("DCI1011: %s has no piece %s drawn as an instance to hide"), *City.City, *Piece.ToString());
		return false;
	}
	FDreamCityPieceState State;
	if (const FDreamCityPieceState* Was = PieceStateOf(City, Piece))
	{
		State = *Was;
	}
	State.Where = EDreamCityPieceWhere::Hidden;
	State.Restore = EDreamCityPieceRestore::Owner;
	State.Owner = Owner;
	SetPieceState(City, Piece, State);
	return true;
}

bool UDreamCityInteractionSubsystem::ReskinPiece(const UDreamCityData& City, const FDreamCityId& Piece, UStaticMesh* Mesh, const TConstArrayView<UMaterialInterface*> Materials,
	const FName Owner)
{
	UInstancedStaticMeshComponent* Component = nullptr;
	int32 Instance = INDEX_NONE;
	if (!Mesh || (!FindDrawn(City, Piece, Component, Instance) && !HasInstance(City, Piece)))
	{
		UE_LOG(LogDreamCityInteraction, Warning, TEXT("DCI1011: %s has no piece %s drawn as an instance to draw %s in place of"), *City.City, *Piece.ToString(),
			Mesh ? *Mesh->GetPathName() : TEXT("no mesh"));
		return false;
	}
	FDreamCityPieceState State;
	if (const FDreamCityPieceState* Was = PieceStateOf(City, Piece))
	{
		State = *Was;
	}
	if (State.Where == EDreamCityPieceWhere::Hidden)
	{
		State.Where = EDreamCityPieceWhere::There;
	}
	State.bReplaced = true;
	State.Mesh = Mesh;
	State.Materials.Reset();
	for (UMaterialInterface* Material : Materials)
	{
		State.Materials.Add(Material);
	}
	State.Restore = EDreamCityPieceRestore::Owner;
	State.Owner = Owner;
	SetPieceState(City, Piece, State);
	return true;
}

void UDreamCityInteractionSubsystem::SetPiecesWithheld(const UDreamCityData& City, const TConstArrayView<FDreamCityId> Given, const bool bWithheld)
{
	check(IsInGameThread());
	const TObjectKey<UDreamCityData> Key(&City);
	// Changed otherwise by none who holds to it -- knocked over, going -- put back as it was baked first, as it goes.
	if (bWithheld)
	{
		const FCityPieces* Was = Pieces.Find(Key);
		TArray<FDreamCityId> Back;
		for (const FDreamCityId& Piece : Given)
		{
			if (Piece.IsValid() && !IsWithheld(Was, Piece))
			{
				const FDreamCityPieceState* State = Was ? Was->States.Find(Piece) : nullptr;
				if (State ? !FDreamCityPieceStates::IsHeldTo(*State) : Promoted.Contains(FPieceKey(Key, Piece)))
				{
					Back.Add(Piece);
				}
			}
		}
		for (const FDreamCityId& Piece : Back)
		{
			RestorePiece(City, Piece);
		}
	}
	FCityPieces& Of = Pieces.FindOrAdd(Key);
	Of.City = &City;
	// Each new to it: as yet with no instance known it was drawn as (scaled to nothing), learnt as its cell is found drawn.
	TSet<FDreamCityId> Withheld;
	TMap<FDreamCityId, FTransform> Shown;
	for (const FDreamCityId& Piece : Given)
	{
		FTransform Was;
		if (!Piece.IsValid())
		{
			continue;
		}
		if (bWithheld && !Of.Withheld.Contains(Piece))
		{
			Of.Withheld.Add(Piece, FTransform(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector));
			Withheld.Add(Piece);
		}
		else if (!bWithheld && Of.Withheld.RemoveAndCopyValue(Piece, Was))
		{
			Shown.Add(Piece, Was);
		}
	}
	if (Withheld.IsEmpty() && Shown.IsEmpty())
	{
		return;
	}
	// Where its cell is drawn now, so now -- what stood there gone from or come back to the ground, told as one.
	HoldTelling();
	for (TPair<FDrawnKey, FDrawnCell>& Each : DrawnCells)
	{
		if (Each.Value.City.Get() == &City)
		{
			if (bWithheld)
			{
				DrawWithheld(Each.Value, Of.Withheld, &Withheld, true);
			}
			else
			{
				DrawWithheld(Each.Value, Shown, nullptr, false);
			}
		}
	}
	LetGoTelling();
	// A lamp withheld shines no more; one shown again, unless a state of its own hides it still.
	const auto Light = [this, &City](const FDreamCityId& Piece, const bool bOff)
	{
		const FDreamCityPieceState* State = PieceStateOf(City, Piece);
		SetLightsOff(City, ItemOf(City, Piece), bOff || (State && State->HidesOriginal()));
	};
	for (const FDreamCityId& Piece : Withheld)
	{
		Light(Piece, true);
	}
	for (const TPair<FDreamCityId, FTransform>& Piece : Shown)
	{
		Light(Piece.Key, false);
	}
}

bool UDreamCityInteractionSubsystem::IsPieceWithheld(const UDreamCityData& City, const FDreamCityId& Piece) const
{
	return IsWithheld(Pieces.Find(TObjectKey<UDreamCityData>(&City)), Piece);
}

int32 UDreamCityInteractionSubsystem::NumWithheld(const UDreamCityData& City) const
{
	const FCityPieces* Of = Pieces.Find(TObjectKey<UDreamCityData>(&City));
	return Of ? Of->Withheld.Num() : 0;
}

void UDreamCityInteractionSubsystem::DrawWithheld(FDrawnCell& Cell, TMap<FDreamCityId, FTransform>& Which, const TSet<FDreamCityId>* Only, const bool bHide)
{
	using namespace DreamCityInteractionPiecesPrivate;
	const UDreamCityData* City = Cell.City.Get();
	const FCityPieces* Of = City ? Pieces.Find(TObjectKey<UDreamCityData>(City)) : nullptr;
	if (!Of || Which.IsEmpty() || (Only && Only->IsEmpty()))
	{
		return;
	}
	const auto Draw = [&](const int32 Group, const int32 Instance, const FDreamCityId& Piece, FTransform& Known)
	{
		UInstancedStaticMeshComponent* Component = Cell.Groups[Group].Component.Get();
		const FDreamCityPieceState* State = Of->States.Find(Piece);
		// Hidden by a state of its own, and left to it: shown again as that is let go of, as it may be then.
		if (!Component || Instance >= Component->GetInstanceCount() || (State && State->HidesOriginal()))
		{
			return;
		}
		FTransform Drawn;
		Component->GetInstanceTransform(Instance, Drawn, /*bWorldSpace*/ true);
		const UStaticMesh* Mesh = Component->GetStaticMesh();
		if (bHide)
		{
			if (!Drawn.GetScale3D().IsNearlyZero())
			{
				if (Known.GetScale3D().IsNearlyZero())
				{
					Known = Drawn;
				}
				Redraw(*Component, Instance, Nothing(Drawn));
				// Told as it goes from a cell drawn already, not from one just drawn.
				if (Mesh && TellingHeld > 0)
				{
					TellAreaChanged(*City, Mesh->GetBoundingBox().TransformBy(Drawn), FBox(ForceInit));
				}
			}
			DreamCity::Drawn::SetPieceCollision(*City, Piece, false);
			return;
		}
		const FTransform* Back = !Known.GetScale3D().IsNearlyZero() ? &Known : State && State->bBakedKnown ? &State->Baked : nullptr;
		if (Back && Drawn.GetScale3D().IsNearlyZero())
		{
			Redraw(*Component, Instance, *Back);
			if (Mesh)
			{
				TellAreaChanged(*City, FBox(ForceInit), Mesh->GetBoundingBox().TransformBy(*Back));
			}
		}
		DreamCity::Drawn::SetPieceCollision(*City, Piece, true);
	};
	// By those looked for where they are few or the cell indexed already, else by every piece of it: a few thousand at most.
	const int32 Wanted = Only ? Only->Num() : Which.Num();
	if (Cell.bIndexed ? Wanted < Cell.Index.Num() : Wanted < 64)
	{
		const auto Find = [&](const FDreamCityId& Piece, FTransform& Known)
		{
			int32 Group = INDEX_NONE;
			int32 Instance = INDEX_NONE;
			if (FindIn(Cell, Piece, Group, Instance))
			{
				Draw(Group, Instance, Piece, Known);
			}
		};
		if (Only)
		{
			for (const FDreamCityId& Piece : *Only)
			{
				if (FTransform* Known = Which.Find(Piece))
				{
					Find(Piece, *Known);
				}
			}
		}
		else
		{
			for (TPair<FDreamCityId, FTransform>& Each : Which)
			{
				Find(Each.Key, Each.Value);
			}
		}
		return;
	}
	for (int32 Group = 0; Group < Cell.Groups.Num(); ++Group)
	{
		const TArray<FDreamCityId>& Ids = *Cell.Groups[Group].Pieces;
		for (int32 Instance = 0; Instance < Ids.Num(); ++Instance)
		{
			FTransform* Known = !Only || Only->Contains(Ids[Instance]) ? Which.Find(Ids[Instance]) : nullptr;
			if (Known)
			{
				Draw(Group, Instance, Ids[Instance], *Known);
			}
		}
	}
}

bool UDreamCityInteractionSubsystem::SetPieceFlags(const UDreamCityData& City, const FDreamCityId& Piece, const uint32 Flags, const uint32 Mask)
{
	if (!Piece.IsValid())
	{
		return false;
	}
	FDreamCityPieceState State;
	const FDreamCityPieceState* Was = PieceStateOf(City, Piece);
	if (Was)
	{
		State = *Was;
	}
	State.Flags = (State.Flags & ~Mask) | (Flags & Mask);
	if (State.Flags == (Was ? Was->Flags : 0u))
	{
		return true;
	}
	// A game's switch kept until a new round, where nothing else of the piece says when it goes back.
	if (!Was || Was->IsAsBaked())
	{
		State.Restore = EDreamCityPieceRestore::Round;
	}
	SetPieceState(City, Piece, State);
	return true;
}

uint32 UDreamCityInteractionSubsystem::GetPieceFlags(const UDreamCityData& City, const FDreamCityId& Piece) const
{
	const FDreamCityPieceState* State = PieceStateOf(City, Piece);
	return State ? State->Flags : 0u;
}

bool UDreamCityInteractionSubsystem::SetPieceKept(const UDreamCityData& City, const FDreamCityId& Piece, const bool bKept)
{
	if (!Piece.IsValid())
	{
		return false;
	}
	const FDreamCityPieceState* Was = PieceStateOf(City, Piece);
	if ((Was && Was->bKept) == bKept)
	{
		return true;
	}
	FDreamCityPieceState State = Was ? *Was : FDreamCityPieceState();
	State.bKept = bKept;
	SetPieceStateAs(City, Piece, State, /*bCarryKept*/ false);
	return true;
}

bool UDreamCityInteractionSubsystem::IsPieceKept(const UDreamCityData& City, const FDreamCityId& Piece) const
{
	const FDreamCityPieceState* State = PieceStateOf(City, Piece);
	return State && State->bKept;
}

bool UDreamCityInteractionSubsystem::RestorePiece(const UDreamCityData& City, const FDreamCityId& Piece)
{
	const FPieceKey Key(TObjectKey<UDreamCityData>(&City), Piece);
	if (!PieceStateOf(City, Piece))
	{
		// Going still -- knocked, not come to rest, nothing of it kept yet: its body put away, it stands where it was baked,
		// nothing of it off for being knocked over, a lamp's light lit again.
		const FPromoted* Body = Promoted.Find(Key);
		const ADreamCityPieceActor* Actor = Body ? Body->Actor.Get() : nullptr;
		if (!Actor || !Actor->IsLoose() || Body->FragmentOf.IsValid())
		{
			return false;
		}
		const int32 Item = Body->Item;
		Demote(Key, false);
		if (Item != INDEX_NONE)
		{
			SetPieceOff(City, Item, DreamCity::Interaction::PieceOff::Knocked, false);
			SetLightsOff(City, Item, false);
		}
		return true;
	}
	// One with a body of its own -- carried, going -- put away first: what is carried taken from whoever carries it, told.
	FDreamCitySpotUser Holder;
	if (const FPromoted* Body = Promoted.Find(Key))
	{
		Holder = Body->bHeld ? Body->Holder : FDreamCitySpotUser();
		Demote(Key, false);
	}
	// What was flung from it as it broke, gone; a door broken open shut, told.
	ClearFragments(Key);
	const FDreamCityPieceState Was = *PieceStateOf(City, Piece);
	const int32 Item = (Was.Off & DreamCity::Interaction::PieceOff::Broken) && Was.DoorOpen != 0.0f ? ItemOf(City, Piece) : INDEX_NONE;
	SetPieceState(City, Piece, FDreamCityPieceState());
	FDreamCityDoorQuery Query;
	if (Item != INDEX_NONE && QueryDoor(City, Item, Query))
	{
		TellDoor(DreamCity::Tags::DoorClosed, Query, FDreamCitySpotUser(), EDreamCityDoorSide::Outside, false, EDreamCityDoorAccess::Open, EDreamCityDoorLayer::Default, nullptr);
		const int32 Items[] = { Item };
		OnDoorAccessChanged.Broadcast(&City, Items);
	}
	if (Holder.IsValid())
	{
		OnCarryLost.Broadcast(City, Piece, Holder);
	}
	return true;
}

int32 UDreamCityInteractionSubsystem::RestoreOwned(const FName Owner)
{
	TArray<TPair<const UDreamCityData*, FDreamCityId>> Owned;
	for (const TPair<TObjectKey<UDreamCityData>, FCityPieces>& Of : Pieces)
	{
		const UDreamCityData* City = Of.Value.City.Get();
		if (!City)
		{
			continue;
		}
		for (const TPair<FDreamCityId, FDreamCityPieceState>& Each : Of.Value.States.GetStates())
		{
			if (Each.Value.Owner == Owner && Each.Value.Restore == EDreamCityPieceRestore::Owner)
			{
				Owned.Emplace(City, Each.Key);
			}
		}
	}
	for (const TPair<const UDreamCityData*, FDreamCityId>& Each : Owned)
	{
		RestorePiece(*Each.Key, Each.Value);
	}
	return Owned.Num();
}

void UDreamCityInteractionSubsystem::DrawMoved(const FPieceKey& Key, const FDreamCityPieceState& State)
{
	using namespace DreamCityInteractionPiecesPrivate;
	UStaticMesh* Mesh = State.Mesh.LoadSynchronous();
	const bool bPlaced = State.Where == EDreamCityPieceWhere::Moved || State.bBakedKnown;
	// A piece with a body of its own is drawn by its body.
	if (!Mesh || !bPlaced || !GetWorld() || Promoted.Contains(Key))
	{
		// Changed in place where it was baked, not drawn yet: once its cell is.
		UndrawMoved(Key);
		return;
	}
	const FTransform Where = State.Where == EDreamCityPieceWhere::Moved ? State.Transform : State.Baked;
	const FString GroupKey = GroupOf(State);
	if (const FString* Was = MovedAt.Find(Key); Was && *Was != GroupKey)
	{
		UndrawMoved(Key);
	}
	FMovedGroup& Group = MovedGroups.FindOrAdd(GroupKey);
	UInstancedStaticMeshComponent* Component = Group.Component.Get();
	if (!Component)
	{
		AActor* Holder = MovedHolder.Get();
		if (!Holder)
		{
			FActorSpawnParameters Params;
			Params.ObjectFlags |= RF_Transient;
			Params.Name = MakeUniqueObjectName(GetWorld(), AActor::StaticClass(), TEXT("DreamCityMovedPieces"));
			Holder = GetWorld()->SpawnActor<AActor>(Params);
			Holder->SetRootComponent(NewObject<USceneComponent>(Holder, TEXT("Root")));
			Holder->GetRootComponent()->RegisterComponent();
			MovedHolder = Holder;
		}
		Component = NewObject<UInstancedStaticMeshComponent>(Holder, NAME_None, RF_Transient);
		TArray<UMaterialInterface*, TInlineAllocator<8>> Materials;
		for (const TSoftObjectPtr<UMaterialInterface>& Each : State.Materials)
		{
			Materials.Add(Each.LoadSynchronous());
		}
		// Drawn by Nanite only as long as all it is drawn with is opaque or masked: a shop's window glass is not.
		Component->bDisallowNanite = !DreamCity::Interaction::DrawsWithNanite(Materials);
		Component->SetStaticMesh(Mesh);
		for (int32 Slot = 0; Slot < Materials.Num(); ++Slot)
		{
			if (Materials[Slot])
			{
				Component->SetMaterial(Slot, Materials[Slot]);
			}
		}
		Component->SetMobility(EComponentMobility::Movable);
		Component->SetCanEverAffectNavigation(false);
		Component->SetNotifyRigidBodyCollision(true);
		Component->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Component->SetNumCustomDataFloats(State.CustomData.Num());
		Component->SetupAttachment(Holder->GetRootComponent());
		Component->RegisterComponent();
		Component->OnComponentHit.AddUniqueDynamic(this, &UDreamCityInteractionSubsystem::OnMovingHit);
		Component->OnComponentPhysicsStateChanged.AddUniqueDynamic(this, &UDreamCityInteractionSubsystem::MovingBodiesChanged);
		Group.Component = Component;
		Group.Pieces.Reset();
	}
	int32 Instance = Group.Pieces.IndexOfByKey(Key);
	if (Instance == INDEX_NONE)
	{
		Instance = Component->AddInstance(Where, /*bWorldSpace*/ true);
		Group.Pieces.Add(Key);
		MovedAt.Add(Key, GroupKey);
	}
	else
	{
		Component->UpdateInstanceTransform(Instance, Where, /*bWorldSpace*/ true, /*bMarkRenderStateDirty*/ true, /*bTeleport*/ true);
	}
	if (!State.CustomData.IsEmpty())
	{
		Component->SetCustomData(Instance, State.CustomData, /*bMarkRenderStateDirty*/ true);
	}
}

void UDreamCityInteractionSubsystem::UndrawMoved(const FPieceKey& Key)
{
	FString GroupKey;
	if (!MovedAt.RemoveAndCopyValue(Key, GroupKey))
	{
		return;
	}
	FMovedGroup* Group = MovedGroups.Find(GroupKey);
	UInstancedStaticMeshComponent* Component = Group ? Group->Component.Get() : nullptr;
	const int32 Instance = Group ? Group->Pieces.IndexOfByKey(Key) : INDEX_NONE;
	if (!Component || Instance == INDEX_NONE)
	{
		return;
	}
	// The last drawn in its place, so that no other's number changes but the last's.
	const int32 Last = Group->Pieces.Num() - 1;
	if (Instance != Last)
	{
		FTransform Moved;
		Component->GetInstanceTransform(Last, Moved, /*bWorldSpace*/ true);
		Component->UpdateInstanceTransform(Instance, Moved, /*bWorldSpace*/ true, /*bMarkRenderStateDirty*/ true, /*bTeleport*/ true);
		const int32 Floats = Component->NumCustomDataFloats;
		if (Floats > 0)
		{
			const TArray<float> Data(Component->PerInstanceSMCustomData.GetData() + Last * Floats, Floats);
			Component->SetCustomData(Instance, Data, /*bMarkRenderStateDirty*/ true);
		}
		Group->Pieces[Instance] = Group->Pieces[Last];
	}
	Component->RemoveInstance(Last);
	Group->Pieces.RemoveAt(Last);
	// Its instance's body let go of, the engine lets go of every hit on the group: heard again, the others knocked over still.
	HearHits(*Component);
}
