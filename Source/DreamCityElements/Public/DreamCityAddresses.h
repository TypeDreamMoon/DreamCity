// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"
#include "DreamCityAddresses.generated.h"

struct FDreamCityConnection;
struct FDreamCityLayout;
struct FDreamCityNamedStreet;
struct FDreamCityNetwork;
struct FDreamCityNumbering;
class UDreamCityData;

// The addresses of a city's doors (City.md, Addresses): a street and a number, by how far along the street the door is. A
// street runs from where it starts (FDreamCityNamedStreet::Start); a door s along it on its odd side is numbered
// 2 * floor(s / Step) + 1, on its even side 2 * floor(s / Step) + 2, Step and which side is odd as the street's numbering
// says. So a lot laid or taken away leaves the numbers of the rest as they were, with numbers between them no door has.
// Along each side of each street, from where it starts, each lot's first door there -- its main door, where that is on it --
// takes its number; where a door before it has it, the next on that side, where no such door stands in that step itself and
// none has it; else the last number given on that side, shared: the first door with 12, the next 12-1, then 12-2. So the
// numbers along a side never go back, and a door laid or taken away moves no number but in its step and the one before. A
// lot's other doors on the street take their own numbers where no door has them or stands at them, else its first's there,
// shared; on another street, that street's. A lot with no door that meets a
// street is numbered where its front is, an inner lot along the pole it reaches its street by, and one reaching none shares
// the number of the nearest lot that has one. A door that meets no street has no address of its own. An address is a value:
// none is part of any identity, and numbering changes nothing of the layout.

/** One address: a door's, or a lot's that has no door meeting a street. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityAddress
{
	GENERATED_BODY()

	/** H(Address, its lot, its door's place among its lot's doors (DreamCity::DoorsOf), -1 for the lot's own). */
	UPROPERTY()
	FDreamCityId Id;

	UPROPERTY()
	FDreamCityId Lot;

	/** Its door, an index into the connections; INDEX_NONE for a lot's own. */
	UPROPERTY()
	int32 Connection = INDEX_NONE;

	/** Its street, an index into the streets (FDreamCityLayout::NamedStreets, UDreamCityData::Streets). */
	UPROPERTY()
	int32 Street = INDEX_NONE;

	UPROPERTY()
	int32 Number = 0;

	/** Of a number shared, which: 0 for the first door with it, then 1, 2 and on. */
	UPROPERTY()
	int32 Sub = 0;

	/** On the street's odd side. */
	UPROPERTY()
	bool bOdd = false;

	/** How far along the street from where it starts, cm. */
	UPROPERTY()
	double Along = 0;
};

/** What the plate by a door says (point("number"); DreamCity::Addresses::PlatesOf), by the door's point. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityDoorPlate
{
	GENERATED_BODY()

	/** The door's point (FDreamCityConnection::Source): the instance a grammar's point("door") made. */
	UPROPERTY()
	FDreamCityId Door;

	UPROPERTY()
	FString Text;
};

namespace DreamCity::Addresses
{
	/** What the plate by a door of Address says: its number -- a number shared as Numbering's Sub writes it -- as its Plate
	 *  writes it. */
	DREAMCITYELEMENTS_API FString PlateOf(const FDreamCityAddress& Address, const FDreamCityNumbering& Numbering);

	/** The plate of each door that has an address of its own, sorted by its point: a layout's, or a city's. */
	DREAMCITYELEMENTS_API TArray<FDreamCityDoorPlate> PlatesOf(TConstArrayView<FDreamCityConnection> Connections, TConstArrayView<FDreamCityAddress> Addresses,
		TConstArrayView<FDreamCityNamedStreet> Streets);

	/** The plate of the door at Door among Plates (sorted, as PlatesOf gives them); null for none. */
	DREAMCITYELEMENTS_API const FDreamCityDoorPlate* FindPlate(TConstArrayView<FDreamCityDoorPlate> Plates, const FDreamCityId& Door);

	/** Where a point is to a street: how far along it from where it starts, cm, how far off it, the street's way there, and on
	 *  which side, looking along it. */
	struct FStreetPlace
	{
		double Along = 0;
		double Off = TNumericLimits<double>::Max();
		FVector2D Way = FVector2D(1.0, 0.0);
		bool bLeft = false;
	};

	/** A street's line in plan, from where it starts, its parent edges' points end to end. */
	DREAMCITYELEMENTS_API TArray<FVector2D> LineOf(const FDreamCityNetwork& Network, const FDreamCityNamedStreet& Street);

	/** Where Point is to the street whose line is Line. */
	DREAMCITYELEMENTS_API FStreetPlace PlaceOn(TConstArrayView<FVector2D> Line, const FVector2D& Point);

	/** The number at Along on a street's left side, or on its right, as Numbering numbers it. */
	DREAMCITYELEMENTS_API int32 NumberAt(double Along, bool bLeft, const FDreamCityNumbering& Numbering);

	/** A number of a street shared by more doors on one side than it should be, for a Step too wide to be said. */
	struct FCrowded
	{
		int32 Street = INDEX_NONE;
		int32 Number = 0;

		/** How many doors share it. */
		int32 Doors = 0;
	};

	/** A number shared by this many doors or more is crowded. */
	constexpr int32 CrowdedAt = 4;

	/**
	 * Every door's and every doorless lot's address, as its street's numbering numbers it: Layout's Addresses, sorted by
	 * street, then number, then sub, and each lot's Address, its main door's, else its first door's that has one, else its
	 * own. Its streets are named and numbered already, and its connections made. The numbers shared by CrowdedAt doors or
	 * more go into OutCrowded, the most crowded of each street.
	 */
	DREAMCITYELEMENTS_API void Number(FDreamCityLayout& Layout, TArray<FCrowded>* OutCrowded = nullptr);
}

/**
 * A baked city's addresses asked after (City.md, Addresses): a lot's street and address, a street by its name, an address by
 * its street and number, the door it is, and the addresses along a street. A lot is an index into the city's Lots, a street
 * into its Streets, an address into its Addresses, a door into its Connections; none is INDEX_NONE, or null. A city made
 * before addresses has none to give. Game thread only: a street's name is looked up in a table the city builds once each time
 * it is baked or read.
 */
namespace DreamCity::Address
{
	/** The street a lot's address is on. */
	DREAMCITYELEMENTS_API int32 StreetOf(const UDreamCityData& City, int32 Lot);

	/** A lot's address: its main door's, else its first door's that has one, else its own. */
	DREAMCITYELEMENTS_API const FDreamCityAddress* AddressOf(const UDreamCityData& City, int32 Lot);

	/** The street of Name, as the city's own words write it; of two of one name, the one of the smaller identity. */
	DREAMCITYELEMENTS_API int32 FindStreet(const UDreamCityData& City, const FString& Name);

	/** The address of Number on Street, Sub the number shared (0 for the first door with it). */
	DREAMCITYELEMENTS_API int32 FindAddress(const UDreamCityData& City, int32 Street, int32 Number, int32 Sub = 0);

	/** The door an address is; none for a lot's own. Its point (FDreamCityConnection::Source) is what finds the piece of the
	 *  door, where it has one. */
	DREAMCITYELEMENTS_API int32 DoorOf(const UDreamCityData& City, int32 Address);

	/** The addresses on Street numbered FromNumber to ToNumber, both of them included, in order of number and sub. */
	DREAMCITYELEMENTS_API TArray<int32> AddressesAlong(const UDreamCityData& City, int32 Street, int32 FromNumber, int32 ToNumber);

	/**
	 * A street's name in the game's language (City.md, Localization): one the city writes, its own words by the key
	 * "street.<its identity>" in its city's namespace; one a table names, the table's format for its class filled with the
	 * table's stem, the street it branches off and its number, each by its key in the table's namespace -- as the extraction
	 * lists key them (DreamCity::Loc), so a translation of those strings writes it. Untranslated, the city's own words; of a city
	 * made before, its name as it is. Empty for none.
	 */
	DREAMCITYELEMENTS_API FText StreetName(const UDreamCityData& City, int32 Street);

	/** An address written as its street's numbering writes it, its Format with {street} and {n}, a number shared its Sub with
	 *  {n} and {sub}: "12 Main Road", "12-1 Main Road" -- in the game's language, its table's formats translated as its street's
	 *  name is (StreetName). Empty for none. */
	DREAMCITYELEMENTS_API FText FormatAddress(const UDreamCityData& City, int32 Address);
}
