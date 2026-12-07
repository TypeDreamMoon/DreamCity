// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"

class UDreamCityData;
class UInstancedStaticMeshComponent;
class UPrimitiveComponent;
struct FDreamCityCellPieces;
struct FDreamCityInstanceGroup;
struct FDreamCityInteractionData;

/** One instanced mesh a city draws pieces with in a cell, and the identities of its pieces in the order of its instances;
 *  bMoves where they are pieces that move -- that react, are carried or are doors -- drawn apart from the rest. */
struct FDreamCityDrawnGroup
{
	UInstancedStaticMeshComponent* Component = nullptr;
	const TArray<FDreamCityId>* Pieces = nullptr;
	bool bMoves = false;
};

/**
 * A cell as a city draws it now -- a baked cell's actor, a grown cell of a city grown as the game runs, a square of a city's
 * preview -- for what changes how its pieces look (the world's interaction, Interaction.md): told as it is drawn, again as
 * what it draws changes, and as it goes. Owner and Cell tell one from another; its groups hold until it is told of again or
 * is gone.
 */
struct FDreamCityDrawnCell
{
	const UDreamCityData* City = nullptr;
	const UObject* Owner = nullptr;
	FIntPoint Cell = FIntPoint::ZeroValue;
	TArray<FDreamCityDrawnGroup> Groups;

	/** What its ground collides with: the components its surfaces are drawn with that collide, none of its decals'. */
	TArray<const UPrimitiveComponent*> Ground;
};

namespace DreamCity::Drawn
{
	/** Who hears of cells drawn and gone: the world's interaction, as its module starts. None, nobody. */
	using FDrawnHook = TFunction<void(const FDreamCityDrawnCell& Cell)>;
	using FGoneHook = TFunction<void(const UObject& Owner, const FIntPoint& Cell)>;
	DREAMCITYELEMENTS_API void SetHooks(FDrawnHook Drawn, FGoneHook Gone);

	/** What the drawers tell: a cell drawn, or drawn again, and a cell gone. The hooks hear of those of game worlds alone. */
	DREAMCITYELEMENTS_API void TellDrawn(const FDreamCityDrawnCell& Cell);
	DREAMCITYELEMENTS_API void TellGone(const UObject& Owner, const FIntPoint& Cell);

	/** Who else hears of cells drawn and gone, as many as listen and of every world, the editor's too: what keeps something of
	 *  each cell drawn below the world's interaction -- a city's far view hides its proxies in them (Far.md). Told after the
	 *  hooks; game thread. Only what a drawer tells: a cell the world's interaction forgets of itself, its drawer gone without
	 *  a word, is told to nobody here -- a listener that outlives the drawers must forget them itself. */
	DREAMCITYELEMENTS_API TMulticastDelegate<void(const FDreamCityDrawnCell& Cell)>& OnDrawn();
	DREAMCITYELEMENTS_API TMulticastDelegate<void(const UObject& Owner, const FIntPoint& Cell)>& OnGone();

	/** The cells drawn now -- told drawn and not gone since, their drawers still there -- each with its city, its drawer and
	 *  its cell, not its groups, which hold no longer than its drawer's telling: what a listener that begins after them
	 *  hears of them by (a city's far view, built after the cells round the players were drawn as its map loaded). A drawer
	 *  gone without a word is forgotten. Game thread. */
	DREAMCITYELEMENTS_API void ForEachDrawnNow(TFunctionRef<void(const FDreamCityDrawnCell& Cell)> Each);

	/** The groups of what a baked or grown cell keeps (FDreamCityCellPieces): its Pieces, then its StreetPieces; appended to
	 *  Out. */
	DREAMCITYELEMENTS_API void GroupsOf(TConstArrayView<FDreamCityCellPieces> Pieces, TConstArrayView<FDreamCityCellPieces> StreetPieces,
		TArray<FDreamCityDrawnGroup>& Out);

	/** The pieces of a city that move -- its items that react, are carried or are doors, but for a door gone through that does
	 *  not move (Kind = Pass) -- by identity. */
	DREAMCITYELEMENTS_API TSet<FDreamCityId> MovingPieces(const FDreamCityInteractionData& Data);

	/** Group's pieces Moving holds, apart from the rest, each with what it has: OutStill and OutMoving keep Group's mesh,
	 *  materials and the rest, and the pieces of each in the order Group has them. False, and both empty, where it has none of
	 *  them: Group is drawn as it is. */
	DREAMCITYELEMENTS_API bool SplitMoving(const FDreamCityInstanceGroup& Group, const TSet<FDreamCityId>& Moving, FDreamCityInstanceGroup& OutStill,
		FDreamCityInstanceGroup& OutMoving);

	/** Groups, each that has pieces that move split in two as SplitMoving splits it, the still first and none left empty:
	 *  appended to Out, and whether each is of pieces that move to OutMoves. */
	DREAMCITYELEMENTS_API void SplitAllMoving(TConstArrayView<FDreamCityInstanceGroup> Groups, const TSet<FDreamCityId>& Moving, TArray<FDreamCityInstanceGroup>& Out,
		TArray<bool>& OutMoves);

	/** What an instanced mesh of pieces that move is drawn with, before it registers: movable, as they are hidden and drawn
	 *  elsewhere as they move; no part of the navigation, which they would only leave holes in; and told what hits them, as
	 *  what makes a body of a piece hit unawares. */
	DREAMCITYELEMENTS_API void ApplyMoving(UInstancedStaticMeshComponent& Component);

	/**
	 * A piece's collision where it is not its instance's own -- a lot's collision made of its pieces', merged -- put off as the
	 * piece is hidden, drawn with another mesh or moved, and on again as it is put back: what keeps a hidden piece from being
	 * there to hit all the same. Said only as whether its original is shown changes, however many hid it, and said off again
	 * as a cell that draws it hidden is drawn again -- its lots' merged collision made again as it was baked, at the same
	 * moment its instance is hidden again. A hook given says how, for collision merged otherwise; none, the city's lots' merged
	 * collision does (DreamCity::Collision::SetPieceCollision; a piece with a body of its own has it go with its instance).
	 * True where the piece's collision was found and put so; false where it cannot be put off alone, merged into a larger
	 * shape.
	 */
	using FPieceCollisionHook = TFunction<bool(const UDreamCityData& City, const FDreamCityId& Piece, bool bOn)>;
	DREAMCITYELEMENTS_API void SetPieceCollisionHook(FPieceCollisionHook Hook);
	DREAMCITYELEMENTS_API bool SetPieceCollision(const UDreamCityData& City, const FDreamCityId& Piece, bool bOn);
}
