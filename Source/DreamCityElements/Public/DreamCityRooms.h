// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"
#include "DreamCityShop.h"
#include "DreamCityRooms.generated.h"

struct FDreamCityConnection;
struct FDreamCityGrammarOutput;
struct FDreamCityLot;

// A shop's room (City.md, Rooms): the front of its ground floor, cut from what its building's grammar marked with interior() --
// or, marked none, its building's footprint -- from its main door's face in as deep as what it sells has it, its walls set in
// from that. What its interior is furnished in when someone comes near; only its outline is kept with the city.

USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityRoom
{
	GENERATED_BODY()

	/** H(Room, its lot, which of the lot's shops it is): the same room from one bake to the next, while its lot is. */
	UPROPERTY()
	FDreamCityId Id;

	UPROPERTY()
	FDreamCityShopId Shop;

	/** What it is a room of, "shop", and what its shop sells (DreamCity::Brands::CategoryOf). */
	UPROPERTY()
	FName Kind;

	UPROPERTY()
	FName Category;

	/** Its floor inside its walls, world space, counter-clockwise seen from above; how high the floor stands and how high the
	 *  room is, cm. */
	UPROPERTY()
	TArray<FVector2D> Polygon;

	UPROPERTY()
	double Base = 0.0;

	UPROPERTY()
	double Height = 0.0;

	/** The ways out that open into it, its shop's doors on its walls, its main door first: indices into
	 *  UDreamCityData::Connections. */
	UPROPERTY()
	TArray<int32> Doors;

	/** The door in its back wall, for its staff and opening onto nothing, at its foot; and the way it opens out of the room. */
	UPROPERTY()
	FVector StaffDoor = FVector::ZeroVector;

	UPROPERTY()
	FVector StaffFacing = FVector::ForwardVector;

	/** Cut from its building's footprint, its grammar marking no room. */
	UPROPERTY()
	bool bFallback = false;

	/** Which of the city's interiors furnishes it; none for one its category chooses. */
	UPROPERTY()
	int32 Interior = INDEX_NONE;
};

namespace DreamCity::Rooms
{
	/** What a shop's room is a room of, as interior("shop") marks it. */
	inline const FName ShopKind(TEXT("shop"));

	/** H(Room, Lot, which of its shops). */
	DREAMCITYELEMENTS_API FDreamCityId RoomId(const FDreamCityId& Lot, int32 Index);

	/** How deep a shop's front room is by what it sells, the least and the most, cm: a cafe, bakery, noodle shop or bar 8 to
	 *  12 m; a convenience store, grocer or pharmacy 10 to 15 m; a bookshop or florist 6 to 10 m; anything else 8 to 12 m. */
	DREAMCITYELEMENTS_API FVector2D DepthRange(FName Category);

	/** How deep a room of a shop selling Category is: its range's, drawn by the room's identity, H(Room, "room/depth"). */
	DREAMCITYELEMENTS_API double DepthOf(const FDreamCityId& Room, FName Category);

	/**
	 * The room of Lot's shop, from its building: the floor its grammar marked with interior("shop") -- else the first of its
	 * footprints, as high as a shop's front, and bFallback -- cut from its main door's face in, as deep as DepthOf says, and the
	 * walls set in from that. Its main door is the lot's (DreamCity::MainDoor of its Doors, DreamCity::DoorsOf, indices into
	 * Connections), which opens into a shop; its Doors, that one and every other of the shop's doors on the cut's walls, in front of its back
	 * wall; its staff door, in the middle of the longest stretch of its back wall -- the cut -- or, where the lot is too shallow
	 * to cut, of its wall deepest behind its front. False, and Out untouched, where there is no room: no door into a shop, no
	 * floor, or nothing left inside its walls.
	 */
	DREAMCITYELEMENTS_API bool Cut(const FDreamCityLot& Lot, const FDreamCityGrammarOutput& Building, TConstArrayView<FDreamCityConnection> Connections,
		TConstArrayView<int32> Doors, FName Category, FDreamCityRoom& Out);
}
