// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"
#include "DreamCityKit.h"
#include "DreamCityInteraction.generated.h"

/**
 * How a kind of piece is used (Kits.md, Interaction), as the bake keeps it: its slot's interaction -- or a grammar's point's --
 * with every place and way in it given in the frame its pieces' transforms place, so that a piece's transform alone puts its
 * points in the world. For a piece drawn with its mesh that frame is the mesh's own, from its origin; for one drawn as its
 * slot's box, the engine's unit cube's.
 */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityInteractionTemplate
{
	GENERATED_BODY()

	/** The kit and the slot it is of; none for a point a grammar marked, whose item stands where the point does. */
	UPROPERTY()
	FString Kit;

	UPROPERTY()
	FName Slot;

	/** Its points, grip and the rest, their places in the frame its items' transforms place. A direction is given in that frame
	 *  as it is to be carried: turned by an item's transform, scale and all, then made a unit vector. */
	UPROPERTY()
	FDreamCityKitInteraction Interaction;

	/** Its slot's box in that frame: what Every lays a point along, and what a piece's own lights and signs stand in. */
	UPROPERTY()
	FBox Box = FBox(ForceInit);

	/** What the grammar that placed its pieces tagged them with besides their slot's tags, as in mesh(Kit.Bench, Tags = "view"):
	 *  every one of its points has them too. Pieces of one slot tagged otherwise are of templates of their own. */
	UPROPERTY()
	TArray<FString> Tags;

	/** When its pieces are drawn (FDreamCityInstanceGroup::Shown): their points are off while they are not -- a cafe's chairs
	 *  set out by day are sat on by day alone. */
	UPROPERTY()
	EDreamCityShown Shown = EDreamCityShown::Always;

	/** The rounds its pieces are drawn in (FDreamCityInstanceGroup::Rounds): their points are off in the others. */
	UPROPERTY()
	uint8 Rounds = 0;
};

/** What one item is: flags of FDreamCityInteractionItems::Flags. */
namespace DreamCity::Interaction::ItemFlags
{
	/** It has points someone uses. */
	inline constexpr uint16 Points = 1 << 0;
	/** It reacts when it is hit or kicked. */
	inline constexpr uint16 Reacts = 1 << 1;
	/** It may be carried. */
	inline constexpr uint16 Carried = 1 << 2;
	/** It is a door. */
	inline constexpr uint16 Door = 1 << 3;
	/** It is a point a grammar marked, no piece: Pieces holds the point's identity. */
	inline constexpr uint16 Marked = 1 << 4;
}

/**
 * Every piece of a city that is used -- sat on, leant on, used, knocked over, carried, opened -- and every point a grammar
 * marked for someone to use, as the bake laid them: an item each, a column each of what items have, sorted by the cell of
 * CellSize they stand in and then by identity, the cells listed with where their items start. Kept in bulk, 81 B an item and
 * about 13 B more for the links and cells; nothing of it runs until something asks.
 */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityInteractionItems
{
	GENERATED_BODY()

	/** The piece's instance identity, or the marked point's. */
	TArray<FDreamCityId> Pieces;

	/** Where its template's frame stands: the transform the piece is drawn with, or the point's. */
	TArray<FVector3f> Locations;
	TArray<FQuat4f> Rotations;
	TArray<FVector3f> Scales;

	/** Its template (FDreamCityInteractionData::Templates). */
	TArray<uint16> Templates;

	/** What it is: DreamCity::Interaction::ItemFlags. */
	TArray<uint16> Flags;

	/** The lot it is on, or the road (sub-edge) whose street placed it. */
	TArray<FDreamCityId> Owners;

	/** The points of the city's that are the piece's own -- its lamp's light, its sign's face, the door point it opens --
	 *  LinkCounts of them from FirstLinks in Links, by identity (UDreamCityData::Points). */
	TArray<int32> FirstLinks;
	TArray<uint8> LinkCounts;
	TArray<FDreamCityId> Links;

	/** The square cells, cm, the items are sorted by, starting at the origin as UDreamCityData::CellOf counts them; each cell
	 *  with an item, by Y and then X, and where its items start, one past the last cell's end. */
	double CellSize = 1600.0;
	TArray<FIntPoint> Cells;
	TArray<int32> CellStarts;

	/** How far from where an item stands any of its points may be, across the ground, cm: how much further than it asks for a
	 *  search looks for items whose points it may find. */
	double Reach = 0.0;

	int32 Num() const
	{
		return Pieces.Num();
	}

	FTransform TransformOf(const int32 Item) const
	{
		return FTransform(FQuat(Rotations[Item]), FVector(Locations[Item]), FVector(Scales[Item]));
	}

	/** In bulk, its columns as they are. */
	bool Serialize(FArchive& Ar);

	/** Column by column: what tells a city's items from none, which nothing of reflection sees, its columns being no properties
	 *  -- without it they would be taken for their defaults, and never written. */
	bool Identical(const FDreamCityInteractionItems* Other, uint32 PortFlags) const;
};

template <>
struct TStructOpsTypeTraits<FDreamCityInteractionItems> : TStructOpsTypeTraitsBase2<FDreamCityInteractionItems>
{
	enum
	{
		WithSerializer = true,
		WithIdentical = true,
	};
};

/** What a city keeps of how its pieces are used (UDreamCityData::Interaction): the kinds, and the items laid. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityInteractionData
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FDreamCityInteractionTemplate> Templates;

	UPROPERTY()
	FDreamCityInteractionItems Items;

	bool IsEmpty() const
	{
		return Items.Num() == 0;
	}

	void Reset()
	{
		Templates.Reset();
		Items = FDreamCityInteractionItems();
	}
};

/** One point of an item, where it is now in the world: what DreamCity::Interaction::SpotsOf lays out. */
struct FDreamCitySpot
{
	/** The item (FDreamCityInteractionItems) and which of its points, in the order its template lays them. */
	int32 Item = INDEX_NONE;
	int32 Index = INDEX_NONE;

	FName Kind;

	/** Where its point of reference is, X the way someone there faces -- for someone lying the way their head is -- level, Z up. */
	FTransform Transform;

	/** The sides it is come to from, level unit vectors. */
	TArray<FVector, TInlineAllocator<2>> Enter;

	/** How much room it takes across, and how long someone lying there lies, cm. */
	double Width = 0.0;
	double Length = 0.0;

	bool bTouch = false;
	FVector Touch = FVector::ZeroVector;

	EDreamCityPointUsers Users = EDreamCityPointUsers::All;

	/** Its template's point: its tags, what it blocks, its event and its animation's word. */
	const FDreamCityKitPoint* Point = nullptr;
};

/** What FindSpots looks for. */
struct FDreamCitySpotQuery
{
	FVector Location = FVector::ZeroVector;

	/** How far round Location, across the ground; and how far above and below it, cm. */
	double Radius = 5000.0;
	double Below = 300.0;
	double Above = 300.0;

	/** Of these kinds alone; any where empty. */
	TArray<FName, TInlineAllocator<2>> Kinds;

	/** With every one of these tags. */
	TArray<FString, TInlineAllocator<2>> Tags;

	/** Of a point a player may use (false: one the city's people and a game's may use). */
	TOptional<bool> bForPlayers;

	/** At most this many, the nearest; all where 0. */
	int32 Max = 0;
};

class UDreamCityData;
class UWorld;

/** How a point stands, as the debug view colours it: nobody's, reserved, in use -- or taken with another point of its piece --
 *  or off. What the world's interaction says (DreamCityInteraction), where it runs. */
enum class EDreamCitySpotLook : uint8
{
	Free,
	Reserved,
	Used,
	Off,
};

namespace DreamCity::Interaction
{
	/** Who says how each point of a city in a world stands, for DreamCity.Interact.Debug to colour it by, and what
	 *  DreamCity.Interact.Report says of a world besides its cities: the world's interaction, as its module starts. None, every
	 *  point free and nothing more said. */
	using FSpotLooks = TFunction<EDreamCitySpotLook(const UWorld& World, const UDreamCityData& City, int32 Item, int32 Point)>;
	using FWorldReport = TFunction<FString(const UWorld& World)>;
	DREAMCITYELEMENTS_API void SetSpotLooks(FSpotLooks Looks, FWorldReport Report);

	/**
	 * A slot's interaction as its pieces' template: every place and way in it given in the frame the pieces are drawn in -- a
	 * mesh's own, from its origin, the mesh turned into the slot's axes by MeshRotation and its origin at Pivot; or, drawn as
	 * its box (bBox), the engine's unit cube made the box -- so that the transform a piece is drawn with puts its points where
	 * they are. A door's two ways through are laid as points of its own, a use each side; a carried piece is held at its grip,
	 * its middle where it says none. What the bake keeps of each kind of piece, and what the kit editor shows.
	 */
	DREAMCITYELEMENTS_API FDreamCityInteractionTemplate TemplateOf(const FDreamCityKit& Kit, const FDreamCityKitSlot& Slot, bool bBox);

	/** Of a city: how many of its pieces are used and how, and how many stand to a cell (DreamCity.Interact.Report). */
	DREAMCITYELEMENTS_API FString Report(const UDreamCityData& City);

	/** The world-space box an item's piece stands in, from its template's slot box. */
	DREAMCITYELEMENTS_API FBox WorldBox(const FDreamCityInteractionData& Data, int32 Item);

	/** Every point of an item, in the order its template lays them -- one laid Every so far as many times as it fits along its
	 *  piece as the piece stands -- each where it is in the world; appended to Out. */
	DREAMCITYELEMENTS_API void SpotsOf(const FDreamCityInteractionData& Data, int32 Item, TArray<FDreamCitySpot>& Out);

	/** The items whose cells meet Area, in the order they are kept, each once; appended to Out. What stands in a cell may stand
	 *  a little outside it: filter by where each is where that matters. */
	DREAMCITYELEMENTS_API void ItemsIn(const FDreamCityInteractionData& Data, const FBox2D& Area, TArray<int32>& Out);

	/** The items within Radius of Location across the ground and Below and Above it, nearest first -- ties by identity -- those
	 *  Keep keeps; at most Max where Max is more than 0. */
	DREAMCITYELEMENTS_API void FindItems(const FDreamCityInteractionData& Data, const FVector& Location, double Radius, double Below, double Above,
		TFunctionRef<bool(int32 Item)> Keep, int32 Max, TArray<int32>& Out);

	/** The points Query asks for, nearest first -- across the ground, then up and down; ties by item and then by point. */
	DREAMCITYELEMENTS_API void FindSpots(const FDreamCityInteractionData& Data, const FDreamCitySpotQuery& Query, TArray<FDreamCitySpot>& Out);

	/** Sorts Items into its cells: what a bake does once it has laid them all. */
	DREAMCITYELEMENTS_API void SortIntoCells(FDreamCityInteractionItems& Items);

	/** The items by the identity of their pieces, or of the points marked. */
	DREAMCITYELEMENTS_API TMap<FDreamCityId, int32> ItemsByPiece(const FDreamCityInteractionData& Data);

	/** The items by the points of the city's that are their own (FDreamCityInteractionItems::Links): a door by the door point
	 *  before it -- what a door's connection (FDreamCityConnection::Source) finds its door by -- a lamp by its light; of two
	 *  items one point is the own of, the first. */
	DREAMCITYELEMENTS_API TMap<FDreamCityId, int32> ItemsByLink(const FDreamCityInteractionData& Data);

	/** A kit's slot as a city keeps it, with points -- a point component's that names it: as its slot says, not tagged by a
	 *  grammar nor drawn by day or night alone, where the city has such pieces of it; else the first of it. Of any kit where
	 *  Kit is empty; null for none. */
	DREAMCITYELEMENTS_API const FDreamCityInteractionTemplate* SlotTemplate(const FDreamCityInteractionData& Data, const FString& Kit, FName Slot);

	/** Whether pieces drawn as Shown says are drawn now, by night or by day. */
	inline bool IsShown(const EDreamCityShown Shown, const bool bNight)
	{
		return Shown == EDreamCityShown::Always || (Shown == EDreamCityShown::Night) == bNight;
	}

	/** Whether pieces drawn as Shown and Rounds say are drawn now, by night or by day, in Round. */
	inline bool IsShown(const EDreamCityShown Shown, const uint8 Rounds, const bool bNight, const EDreamCityRound Round)
	{
		return IsShown(Shown, bNight) && DreamCity::Rounds::ShownIn(Rounds, Round);
	}
}
