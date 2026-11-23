// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"
#include "DreamCityShop.h"
#include "DreamCityRooms.generated.h"

struct FDreamCityConnection;
struct FDreamCityGrammarOutput;
struct FDreamCityKit;
struct FDreamCityLot;

/** What a wall of a room is: one of its shop's front -- glass and its doors in it -- the back the cut made (a room too shallow
 *  to cut, the wall its staff door is in), or a side. */
UENUM()
enum class EDreamCityRoomWall : uint8
{
	Side,
	Front,
	Back,
};

/** What a hole in a room's wall is for: a window's glass, a door of its shop, or its staff's door in its back wall. */
UENUM()
enum class EDreamCityRoomOpening : uint8
{
	Window,
	Door,
	Staff,
};

namespace DreamCity::Rooms
{
	/** The step a hole's place along its wall and over its floor is kept in, cm: 2 mm, as 16-bit numbers, so 131 m at most;
	 *  half a step at most off where it was cut, which a lining 2 cm behind a facade's glass does not show. */
	inline constexpr double HoleStep = 0.2;

	/** The most corners a room's outline may have and its holes still say which wall each is in. */
	inline constexpr int32 MostWalls = 255;
}

/** A hole in a wall of a room, which its lining leaves open: on which wall -- the edge of its Polygon from that corner to the
 *  next -- how far along it from that corner and how high over its floor it runs, cm, kept in steps of
 *  DreamCity::Rooms::HoleStep as 16-bit numbers: a city keeps tens of thousands of them. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityRoomHole
{
	GENERATED_BODY()

	UPROPERTY()
	uint8 Wall = 0;

	UPROPERTY()
	EDreamCityRoomOpening Kind = EDreamCityRoomOpening::Window;

	/** From and to along its wall, from and to over its floor, in steps of HoleStep. */
	UPROPERTY()
	uint16 AlongFrom = 0;

	UPROPERTY()
	uint16 AlongTo = 0;

	UPROPERTY()
	uint16 RiseFrom = 0;

	UPROPERTY()
	uint16 RiseTo = 0;

	/** How far along its wall it runs, and how high over its floor, cm. */
	FVector2f Along() const
	{
		return FVector2f(float(AlongFrom * DreamCity::Rooms::HoleStep), float(AlongTo * DreamCity::Rooms::HoleStep));
	}

	FVector2f Rise() const
	{
		return FVector2f(float(RiseFrom * DreamCity::Rooms::HoleStep), float(RiseTo * DreamCity::Rooms::HoleStep));
	}

	/** Kept as nearly as its steps keep it: on wall InWall (below MostWalls), From to To along it and Low to High over the floor,
	 *  cm, none of them less than nothing nor past 131 m. */
	void Set(int32 InWall, EDreamCityRoomOpening InKind, double From, double To, double Low, double High);
};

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

	/** What its shop sells (DreamCity::Brands::CategoryOf); a shop's room each, as interior("shop") marks them. */
	UPROPERTY()
	FName Category;

	/** The room grammar that furnishes it (Grammar.md, Room grammars): the city's named as what its shop sells, else its
	 *  GenericShop; none where it has neither. */
	UPROPERTY()
	FName Grammar;

	/** Its floor inside its walls, world space, counter-clockwise seen from above, kept to a float's precision -- a fiftieth of
	 *  a millimetre within 2 km of the world's middle; how high the floor stands and how high the room is, cm. */
	UPROPERTY()
	TArray<FVector2f> Polygon;

	/** What each of its walls is, the edge of Polygon from each corner to the next; and the holes in them its lining leaves
	 *  open -- its shop's windows' glass in its front, then its doors there in the order of Doors, its main door's first, then
	 *  its staff door in its back. */
	UPROPERTY()
	TArray<EDreamCityRoomWall> Walls;

	UPROPERTY()
	TArray<FDreamCityRoomHole> Holes;

	/** The ways out that open into it, its shop's doors on its walls, its main door first: indices into
	 *  UDreamCityData::Connections. */
	UPROPERTY()
	TArray<int32> Doors;

	/** The door in its back wall, for its staff and opening onto nothing, at its foot -- on its floor, Base high; and the way it
	 *  opens out of the room, level. */
	UPROPERTY()
	FVector2f StaffDoor = FVector2f::ZeroVector;

	UPROPERTY()
	FVector2f StaffFacing = FVector2f(1.0f, 0.0f);

	UPROPERTY()
	float Base = 0.0f;

	UPROPERTY()
	float Height = 0.0f;

	/** Cut from its building's footprint, its grammar marking no room. */
	UPROPERTY()
	bool bFallback = false;

	/** Its floor's outline as doubles, for what measures with them. */
	TArray<FVector2D> Outline() const;

	/** Its staff door where it stands, on its floor. */
	FVector StaffDoorAt() const
	{
		return FVector(FVector2D(StaffDoor), Base);
	}
};

/** A room as Cut made it, before it was kept small: its outline's corners and each hole's from, to, low and high (X, Y, Z, W),
 *  cm. What a test compares the room as kept with. */
struct FDreamCityRoomExact
{
	TArray<FVector2D> Polygon;
	TArray<FVector4> Holes;
};

namespace DreamCity::Rooms
{
	/** What a shop's room is a room of, as interior("shop") marks it. */
	inline const FName ShopKind(TEXT("shop"));

	/** How far in from its front a room's front walls stand -- just behind the facade, whatever its walls' thickness says -- so
	 *  that its lining meets the facade's glass; and how high a hole a door of its shop and its staff door leave, how wide its
	 *  staff door's, cm. */
	inline constexpr double FrontInset = 2.0;
	inline constexpr double DoorHoleHeight = 240.0;
	inline constexpr double StaffDoorWidth = 100.0;
	inline constexpr double StaffDoorHeight = 210.0;

	/** How far in from the corner its wall's face ends at a room's staff door stands, cm: what a room grammar lays along its back
	 *  wall from the face's start -- a counter, a register -- leaves it clear. */
	inline constexpr double StaffDoorInset = 60.0;

	/** H(Room, Lot, which of its shops). */
	DREAMCITYELEMENTS_API FDreamCityId RoomId(const FDreamCityId& Lot, int32 Index);

	/** The tag every point of a shop's room carries as it is shown, beside its kit's own ("shop:<its lot>/<its index>"): what
	 *  finds the points of one shop alone among the world's -- its staff's place behind its counter, its seats -- with the
	 *  interaction's FindSpots, whose tags must all be there. */
	DREAMCITYELEMENTS_API FString PointTagOf(const FDreamCityShopId& Shop);

	/** The room grammar a room of a shop selling Category is furnished with when its city says none: the one Category names,
	 *  else GenericShop. */
	inline const FName GenericShop(TEXT("GenericShop"));

	/** How deep a shop's front room is by what it sells, the least and the most, cm: a cafe, bakery, noodle shop or bar 8 to
	 *  12 m; a convenience store, grocer or pharmacy 10 to 15 m; a bookshop or florist 6 to 10 m; anything else 8 to 12 m. */
	DREAMCITYELEMENTS_API FVector2D DepthRange(FName Category);

	/** How deep a room of a shop selling Category is: its range's, drawn by the room's identity, H(Room, "room/depth"). */
	DREAMCITYELEMENTS_API double DepthOf(const FDreamCityId& Room, FName Category);

	/**
	 * The room of Lot's shop, from its building: the floor its grammar marked with interior("shop") -- else the first of its
	 * footprints, as high as a shop's front, and bFallback -- cut from its main door's face in, as deep as DepthOf says, and the
	 * walls set in from that -- its front walls, those its shop's windows' glass or doors stand on, only FrontInset, the rest
	 * the floor's Wall. Its main door is the lot's (DreamCity::MainDoor of its Doors, DreamCity::DoorsOf, indices into
	 * Connections), which opens into a shop; its Doors, that one and every other of the shop's doors on the cut's walls, in front of its back
	 * wall; its staff door in the longest stretch of its back wall -- the cut -- or, where the lot is too shallow to cut, in its
	 * wall deepest behind its front: StaffDoorInset in from the corner that wall's face ends at, in its middle where the wall is
	 * shorter than twice the door that far in. Its Holes, in its front walls each of its shop's windows' glass -- a piece
	 * of a shop's front (DreamCity::Windows::Shop), the glass its Kit's slot measured, else the whole piece -- and each of its
	 * Doors, DoorHoleHeight high and as wide as its way; in its back its staff door. False, and Out untouched, where there is no
	 * room: no door into a shop, no floor, or nothing left inside its walls.
	 */
	DREAMCITYELEMENTS_API bool Cut(const FDreamCityLot& Lot, const FDreamCityGrammarOutput& Building, const FDreamCityKit* Kit,
		TConstArrayView<FDreamCityConnection> Connections, TConstArrayView<int32> Doors, FName Category, FDreamCityRoom& Out,
		FDreamCityRoomExact* Exact = nullptr);
}
