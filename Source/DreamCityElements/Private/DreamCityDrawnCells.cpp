// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityDrawnCells.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "DreamCityCellActor.h"
#include "DreamCityData.h"
#include "DreamCityInteraction.h"
#include "DreamCityLotCollision.h"
#include "Engine/World.h"
#include "UObject/ObjectKey.h"

namespace DreamCityDrawnCellsPrivate
{
	DreamCity::Drawn::FDrawnHook& Drawn()
	{
		static DreamCity::Drawn::FDrawnHook Kept;
		return Kept;
	}

	DreamCity::Drawn::FGoneHook& Gone()
	{
		static DreamCity::Drawn::FGoneHook Kept;
		return Kept;
	}

	DreamCity::Drawn::FPieceCollisionHook& Collision()
	{
		static DreamCity::Drawn::FPieceCollisionHook Kept;
		return Kept;
	}

	/** A cell drawn now, as its drawer told it (DreamCity::Drawn::ForEachDrawnNow). */
	struct FDrawnNow
	{
		TWeakObjectPtr<const UObject> Owner;
		TWeakObjectPtr<const UDreamCityData> City;
		FIntPoint Cell = FIntPoint::ZeroValue;
		TArray<TWeakObjectPtr<const UPrimitiveComponent>> Ground;
	};

	/** The cells drawn now, by drawer and cell. */
	TMap<TPair<FObjectKey, FIntPoint>, FDrawnNow>& DrawnNow()
	{
		static TMap<TPair<FObjectKey, FIntPoint>, FDrawnNow> Kept;
		return Kept;
	}

	/** Appends Group's entry Index to Out: each column Group has, an entry for every piece Out takes of it. */
	void Take(const FDreamCityInstanceGroup& Group, const int32 Index, FDreamCityInstanceGroup& Out)
	{
		Out.Transforms.Add(Group.Transforms[Index]);
		if (Group.Instances.IsValidIndex(Index))
		{
			Out.Instances.Add(Group.Instances[Index]);
		}
		if (Group.Lots.IsValidIndex(Index))
		{
			Out.Lots.Add(Group.Lots[Index]);
		}
		if (!Group.Tints.IsEmpty())
		{
			Out.Tints.Add(Group.Tints.IsValidIndex(Index) ? Group.Tints[Index] : FVector3f::OneVector);
		}
		if (!Group.Grimes.IsEmpty())
		{
			Out.Grimes.Add(Group.Grimes.IsValidIndex(Index) ? Group.Grimes[Index] : FVector2f::ZeroVector);
		}
		if (!Group.Lights.IsEmpty())
		{
			Out.Lights.Add(Group.Lights.IsValidIndex(Index) ? Group.Lights[Index] : FVector3f::ZeroVector);
		}
	}

	/** Out as Group is but for its pieces. */
	void Like(const FDreamCityInstanceGroup& Group, FDreamCityInstanceGroup& Out)
	{
		Out = FDreamCityInstanceGroup();
		Out.Mesh = Group.Mesh;
		Out.Materials = Group.Materials;
		Out.bDecal = Group.bDecal;
		Out.Shown = Group.Shown;
		Out.Rounds = Group.Rounds;
		Out.Collision = Group.Collision;
		Out.CullDistance = Group.CullDistance;
	}
}

namespace DreamCity::Drawn
{
	void SetHooks(FDrawnHook InDrawn, FGoneHook InGone)
	{
		DreamCityDrawnCellsPrivate::Drawn() = MoveTemp(InDrawn);
		DreamCityDrawnCellsPrivate::Gone() = MoveTemp(InGone);
	}

	void TellDrawn(const FDreamCityDrawnCell& Cell)
	{
		if (!Cell.City || !Cell.Owner)
		{
			return;
		}
		DreamCityDrawnCellsPrivate::FDrawnNow& Now = DreamCityDrawnCellsPrivate::DrawnNow().Add({ FObjectKey(Cell.Owner), Cell.Cell }, { Cell.Owner, Cell.City, Cell.Cell });
		for (const UPrimitiveComponent* Ground : Cell.Ground)
		{
			if (Ground)
			{
				Now.Ground.Add(Ground);
			}
		}
		const UWorld* World = Cell.Owner->GetWorld();
		if (const FDrawnHook& Hook = DreamCityDrawnCellsPrivate::Drawn(); Hook && World && World->IsGameWorld())
		{
			Hook(Cell);
		}
		OnDrawn().Broadcast(Cell);
	}

	void ForEachDrawnNow(const TFunctionRef<void(const FDreamCityDrawnCell& Cell)> Each)
	{
		check(IsInGameThread());
		// Those whose drawers or cities are gone forgotten first; the rest told from a copy, so that what hears may tell.
		TArray<FDreamCityDrawnCell> Now;
		for (auto It = DreamCityDrawnCellsPrivate::DrawnNow().CreateIterator(); It; ++It)
		{
			const UObject* Owner = It.Value().Owner.Get();
			const UDreamCityData* City = It.Value().City.Get();
			if (!Owner || !City)
			{
				It.RemoveCurrent();
				continue;
			}
			FDreamCityDrawnCell& Cell = Now.AddDefaulted_GetRef();
			Cell.City = City;
			Cell.Owner = Owner;
			Cell.Cell = It.Value().Cell;
			for (const TWeakObjectPtr<const UPrimitiveComponent>& Ground : It.Value().Ground)
			{
				if (const UPrimitiveComponent* Kept = Ground.Get())
				{
					Cell.Ground.Add(Kept);
				}
			}
		}
		for (const FDreamCityDrawnCell& Cell : Now)
		{
			Each(Cell);
		}
	}

	void TellGone(const UObject& Owner, const FIntPoint& Cell)
	{
		DreamCityDrawnCellsPrivate::DrawnNow().Remove({ FObjectKey(&Owner), Cell });
		if (const FGoneHook& Hook = DreamCityDrawnCellsPrivate::Gone())
		{
			Hook(Owner, Cell);
		}
		OnGone().Broadcast(Owner, Cell);
	}

	TMulticastDelegate<void(const FDreamCityDrawnCell& Cell)>& OnDrawn()
	{
		static TMulticastDelegate<void(const FDreamCityDrawnCell& Cell)> Listeners;
		return Listeners;
	}

	TMulticastDelegate<void(const UObject& Owner, const FIntPoint& Cell)>& OnGone()
	{
		static TMulticastDelegate<void(const UObject& Owner, const FIntPoint& Cell)> Listeners;
		return Listeners;
	}

	void GroupsOf(const TConstArrayView<FDreamCityCellPieces> Pieces, const TConstArrayView<FDreamCityCellPieces> StreetPieces, TArray<FDreamCityDrawnGroup>& Out)
	{
		for (const TConstArrayView<FDreamCityCellPieces> Groups : { Pieces, StreetPieces })
		{
			for (const FDreamCityCellPieces& Each : Groups)
			{
				if (Each.Component)
				{
					Out.Add({ Each.Component.Get(), &Each.Instances, Each.bMoves });
				}
			}
		}
	}

	TSet<FDreamCityId> MovingPieces(const FDreamCityInteractionData& Data)
	{
		using namespace DreamCity::Interaction::ItemFlags;
		TSet<FDreamCityId> Out;
		const FDreamCityInteractionItems& Items = Data.Items;
		for (int32 Item = 0; Item < Items.Num(); ++Item)
		{
			if (!Items.Flags.IsValidIndex(Item) || (Items.Flags[Item] & Marked))
			{
				continue;
			}
			// A door moves as it opens -- but one gone through that does not move, a curtain, a shop's front of glass, stands
			// as still as a wall, in the way and in the navigation.
			const int32 Template = Items.Templates.IsValidIndex(Item) ? Items.Templates[Item] : INDEX_NONE;
			const bool bStillDoor = Data.Templates.IsValidIndex(Template) && Data.Templates[Template].Interaction.Door.bSaid
				&& Data.Templates[Template].Interaction.Door.Kind == EDreamCityDoorOpening::Pass;
			if ((Items.Flags[Item] & (Reacts | Carried)) || ((Items.Flags[Item] & Door) && !bStillDoor))
			{
				Out.Add(Items.Pieces[Item]);
			}
		}
		return Out;
	}

	bool SplitMoving(const FDreamCityInstanceGroup& Group, const TSet<FDreamCityId>& Moving, FDreamCityInstanceGroup& OutStill, FDreamCityInstanceGroup& OutMoving)
	{
		using namespace DreamCityDrawnCellsPrivate;
		OutStill = FDreamCityInstanceGroup();
		OutMoving = FDreamCityInstanceGroup();
		if (Moving.IsEmpty() || !Group.Instances.ContainsByPredicate([&Moving](const FDreamCityId& Piece) { return Moving.Contains(Piece); }))
		{
			return false;
		}
		Like(Group, OutStill);
		Like(Group, OutMoving);
		for (int32 Index = 0; Index < Group.Transforms.Num(); ++Index)
		{
			const bool bMoves = Group.Instances.IsValidIndex(Index) && Moving.Contains(Group.Instances[Index]);
			Take(Group, Index, bMoves ? OutMoving : OutStill);
		}
		return true;
	}

	void SplitAllMoving(const TConstArrayView<FDreamCityInstanceGroup> Groups, const TSet<FDreamCityId>& Moving, TArray<FDreamCityInstanceGroup>& Out, TArray<bool>& OutMoves)
	{
		for (const FDreamCityInstanceGroup& Group : Groups)
		{
			FDreamCityInstanceGroup Still;
			FDreamCityInstanceGroup Moves;
			if (!SplitMoving(Group, Moving, Still, Moves))
			{
				Out.Add(Group);
				OutMoves.Add(false);
				continue;
			}
			if (!Still.Transforms.IsEmpty())
			{
				Out.Add(MoveTemp(Still));
				OutMoves.Add(false);
			}
			Out.Add(MoveTemp(Moves));
			OutMoves.Add(true);
		}
	}

	void SetPieceCollisionHook(FPieceCollisionHook Hook)
	{
		DreamCityDrawnCellsPrivate::Collision() = MoveTemp(Hook);
	}

	bool SetPieceCollision(const UDreamCityData& City, const FDreamCityId& Piece, const bool bOn)
	{
		const FPieceCollisionHook& Hook = DreamCityDrawnCellsPrivate::Collision();
		return Hook ? Hook(City, Piece, bOn) : DreamCity::Collision::SetPieceCollision(City, Piece, bOn);
	}

	void ApplyMoving(UInstancedStaticMeshComponent& Component)
	{
		Component.SetMobility(EComponentMobility::Movable);
		Component.SetCanEverAffectNavigation(false);
		Component.SetNotifyRigidBodyCollision(true);
	}
}
