// Copyright DreamMoon. All Rights Reserved.

// The cells a world's cities draw now, as their drawers tell them (DreamCity::Drawn): where each piece is drawn, by
// identity, and which piece a hit is on.

#include "Components/InstancedStaticMeshComponent.h"
#include "DreamCityAgents.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityData.h"
#include "DreamCityDrawnCells.h"
#include "DreamCityInteractionSubsystem.h"
#include "DreamCityLotCollision.h"
#include "DreamCityRegionState.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "Physics/Experimental/PhysScene_Chaos.h"

void UDreamCityInteractionSubsystem::CellDrawn(const FDreamCityDrawnCell& Cell)
{
	check(IsInGameThread());
	const FDrawnKey Key(Cell.Owner, Cell.Cell);
	if (FDrawnCell* Was = DrawnCells.Find(Key))
	{
		for (const FDrawnGroup& Group : Was->Groups)
		{
			DrawnGroups.Remove(Group.Component.Get());
		}
		ForgetMovers(*Was, Key);
	}
	FDrawnCell& Drawn = DrawnCells.FindOrAdd(Key);
	Drawn = FDrawnCell();
	Drawn.City = Cell.City;
	Drawn.Owner = Cell.Owner;
	Drawn.OwnerKey = FObjectKey(Cell.Owner);
	Drawn.Cell = Cell.Cell;
	for (const FDreamCityDrawnGroup& Group : Cell.Groups)
	{
		if (!Group.Component || !Group.Pieces)
		{
			continue;
		}
		DrawnGroups.Add(Group.Component, { Key, Drawn.Groups.Num() });
		Drawn.Groups.Add({ Group.Component, Group.Pieces, Group.bMoves });
		// Its pieces that move, where each is drawn.
		for (int32 Instance = 0; Group.bMoves && Cell.City && Instance < Group.Pieces->Num(); ++Instance)
		{
			const FDreamCityId& Piece = (*Group.Pieces)[Instance];
			MoversDrawn.Add(FPieceKey(TObjectKey<UDreamCityData>(Cell.City), Piece), { Group.Component, Instance, Key });
			Drawn.Movers.Add(Piece);
		}
		// Its instances just added: its bounds as they are now, not as it last said. Of pieces that move, heard hit -- registered
		// for the hits as their bodies are now, and again as they are made again.
		Group.Component->UpdateBounds();
		if (Group.bMoves)
		{
			Group.Component->OnComponentHit.AddUniqueDynamic(this, &UDreamCityInteractionSubsystem::OnMovingHit);
			Group.Component->OnComponentPhysicsStateChanged.AddUniqueDynamic(this, &UDreamCityInteractionSubsystem::MovingBodiesChanged);
			HearHits(*Group.Component);
		}
		Drawn.Bounds += Group.Component->Bounds.GetBox();
	}
	// What of it stands other than as it was baked, so again.
	ApplyToCell(Drawn);
	OnCellDrawn.Broadcast(Cell, Drawn.Bounds);
	// A city whose regions shut stop up what faces an open one: looked at the first time a cell of it is drawn.
	if (Cell.City && GetWorld() && DreamCity::Regions::StateOf(*GetWorld()) && !OpeningCities.Contains(TObjectKey<UDreamCityData>(Cell.City)))
	{
		OpeningCities.Add(TObjectKey<UDreamCityData>(Cell.City));
		StopUpOpenings();
		DreamCity::Interaction::OnBlockedOpeningsChanged().Broadcast(*GetWorld());
	}
}

void UDreamCityInteractionSubsystem::HearHits(UPrimitiveComponent& Component) const
{
	const UWorld* World = GetWorld();
	FPhysScene* Scene = World ? World->GetPhysicsScene() : nullptr;
	if (Scene && Component.IsPhysicsStateCreated() && Component.BodyInstance.bNotifyRigidBodyCollision)
	{
		Scene->RegisterForCollisionEvents(&Component);
	}
}

void UDreamCityInteractionSubsystem::Redraw(UInstancedStaticMeshComponent& Component, const int32 Instance, const FTransform& Where) const
{
	Component.UpdateInstanceTransform(Instance, Where, /*bWorldSpace*/ true, /*bMarkRenderStateDirty*/ true, /*bTeleport*/ true);
	HearHits(Component);
}

void UDreamCityInteractionSubsystem::MovingBodiesChanged(UPrimitiveComponent* Component, const EComponentPhysicsStateChange Change)
{
	if (Component && Change == EComponentPhysicsStateChange::Created)
	{
		HearHits(*Component);
	}
}

void UDreamCityInteractionSubsystem::CellGone(const UObject& Owner, const FIntPoint& Cell)
{
	check(IsInGameThread());
	ForgetCell(FDrawnKey(&Owner, Cell));
}

void UDreamCityInteractionSubsystem::ForgetCell(const FDrawnKey& Key)
{
	FDrawnCell Gone;
	if (!DrawnCells.RemoveAndCopyValue(Key, Gone))
	{
		return;
	}
	for (const FDrawnGroup& Group : Gone.Groups)
	{
		DrawnGroups.Remove(Group.Component.Get());
	}
	ForgetMovers(Gone, Key);
	OnCellGone.Broadcast(Gone.OwnerKey, Gone.Cell);
}

void UDreamCityInteractionSubsystem::ForgetMovers(const FDrawnCell& Cell, const FDrawnKey& Key)
{
	// Each still as this cell drew it: another cell drawing it since keeps it.
	const TObjectKey<UDreamCityData> City(Cell.City.Get());
	for (const FDreamCityId& Piece : Cell.Movers)
	{
		const FPieceKey Mover(City, Piece);
		const FMoverDrawn* Drawn = MoversDrawn.Find(Mover);
		if (Drawn && Drawn->Cell == Key)
		{
			MoversDrawn.Remove(Mover);
		}
	}
}

void UDreamCityInteractionSubsystem::ForgetGoneDrawers()
{
	TArray<FDrawnKey, TInlineAllocator<8>> Gone;
	for (const TPair<FDrawnKey, FDrawnCell>& Each : DrawnCells)
	{
		if (!Each.Value.Owner.IsValid())
		{
			Gone.Add(Each.Key);
		}
	}
	for (const FDrawnKey& Key : Gone)
	{
		ForgetCell(Key);
	}
}

void UDreamCityInteractionSubsystem::IndexCell(FDrawnCell& Cell)
{
	if (Cell.bIndexed)
	{
		return;
	}
	// Every piece of it, once: a few thousand at most.
	Cell.bIndexed = true;
	for (int32 Group = 0; Group < Cell.Groups.Num(); ++Group)
	{
		const TArray<FDreamCityId>& Ids = *Cell.Groups[Group].Pieces;
		for (int32 Instance = 0; Instance < Ids.Num(); ++Instance)
		{
			Cell.Index.Add(Ids[Instance], FIntPoint(Group, Instance));
		}
	}
}

void UDreamCityInteractionSubsystem::IndexAhead()
{
	// The nearest a player sees from first: where a room is shown and a piece changed soonest. With no players, any.
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this);
	const TArray<FDreamCityViewer> None;
	const TArray<FDreamCityViewer>& Viewers = Agents ? Agents->GetViewers() : None;
	FDrawnCell* Nearest = nullptr;
	double NearestDistance = TNumericLimits<double>::Max();
	for (TPair<FDrawnKey, FDrawnCell>& Each : DrawnCells)
	{
		if (Each.Value.bIndexed)
		{
			continue;
		}
		double Distance = 0.0;
		if (!Viewers.IsEmpty() && Each.Value.Bounds.IsValid)
		{
			Distance = TNumericLimits<double>::Max();
			for (const FDreamCityViewer& Viewer : Viewers)
			{
				Distance = FMath::Min(Distance, Each.Value.Bounds.ComputeSquaredDistanceToPoint(Viewer.Location));
			}
		}
		if (!Nearest || Distance < NearestDistance)
		{
			Nearest = &Each.Value;
			NearestDistance = Distance;
		}
	}
	if (Nearest)
	{
		IndexCell(*Nearest);
	}
}

int32 UDreamCityInteractionSubsystem::NumIndexedCells() const
{
	int32 Indexed = 0;
	for (const TPair<FDrawnKey, FDrawnCell>& Each : DrawnCells)
	{
		Indexed += Each.Value.bIndexed ? 1 : 0;
	}
	return Indexed;
}

bool UDreamCityInteractionSubsystem::FindIn(FDrawnCell& Cell, const FDreamCityId& Piece, int32& OutGroup, int32& OutInstance)
{
	IndexCell(Cell);
	const FIntPoint* Found = Cell.Index.Find(Piece);
	if (!Found || !Cell.Groups.IsValidIndex(Found->X) || !Cell.Groups[Found->X].Component.IsValid())
	{
		return false;
	}
	OutGroup = Found->X;
	OutInstance = Found->Y;
	return true;
}

bool UDreamCityInteractionSubsystem::FindDrawn(const UDreamCityData& City, const FDreamCityId& Piece, UInstancedStaticMeshComponent*& OutComponent, int32& OutInstance)
{
	OutComponent = nullptr;
	OutInstance = INDEX_NONE;
	// Of those indexed already first -- the nearest the players, as they are indexed ahead -- and then of the rest, each indexed
	// as it is looked in.
	for (const bool bIndexed : { true, false })
	{
		for (TPair<FDrawnKey, FDrawnCell>& Each : DrawnCells)
		{
			int32 Group = INDEX_NONE;
			if (Each.Value.bIndexed == bIndexed && Each.Value.City.Get() == &City && FindIn(Each.Value, Piece, Group, OutInstance))
			{
				OutComponent = Each.Value.Groups[Group].Component.Get();
				return true;
			}
		}
	}
	OutInstance = INDEX_NONE;
	return false;
}

bool UDreamCityInteractionSubsystem::ResolveHit(const FHitResult& Hit, const UDreamCityData*& OutCity, FDreamCityId& OutPiece, bool* bOutMoves) const
{
	OutCity = nullptr;
	OutPiece = FDreamCityId();
	// A lot's merged collision: the piece where it was hit, of the city whose cells are drawn here. None of them moves.
	if (const UDreamCityLotCollisionComponent* Lot = Cast<UDreamCityLotCollisionComponent>(Hit.GetComponent()))
	{
		OutPiece = Lot->PieceAt(Hit);
		for (const TPair<FDrawnKey, FDrawnCell>& Drawn : DrawnCells)
		{
			const UDreamCityData* Of = Drawn.Value.City.Get();
			if (Of && Of->GetOutermost()->GetFName() == Lot->City)
			{
				OutCity = Of;
				break;
			}
		}
		if (bOutMoves)
		{
			*bOutMoves = false;
		}
		return OutCity && OutPiece.IsValid();
	}
	const UInstancedStaticMeshComponent* Component = Cast<UInstancedStaticMeshComponent>(Hit.GetComponent());
	// A piece moved or changed, drawn by the interaction itself.
	for (const TPair<FString, FMovedGroup>& Moved : MovedGroups)
	{
		if (Component && Moved.Value.Component.Get() == Component && Moved.Value.Pieces.IsValidIndex(Hit.Item))
		{
			const FPieceKey& Key = Moved.Value.Pieces[Hit.Item];
			const FCityPieces* Of = Pieces.Find(Key.Key);
			OutCity = Of ? Of->City.Get() : nullptr;
			OutPiece = Key.Value;
			if (bOutMoves)
			{
				*bOutMoves = true;
			}
			return OutCity != nullptr;
		}
	}
	const TPair<FDrawnKey, int32>* Where = Component ? DrawnGroups.Find(Component) : nullptr;
	const FDrawnCell* Cell = Where ? DrawnCells.Find(Where->Key) : nullptr;
	if (!Cell || !Cell->Groups.IsValidIndex(Where->Value) || !Cell->City.IsValid())
	{
		return false;
	}
	const FDrawnGroup& Group = Cell->Groups[Where->Value];
	if (!Group.Pieces->IsValidIndex(Hit.Item))
	{
		return false;
	}
	OutCity = Cell->City.Get();
	OutPiece = (*Group.Pieces)[Hit.Item];
	if (bOutMoves)
	{
		*bOutMoves = Group.bMoves;
	}
	return true;
}
