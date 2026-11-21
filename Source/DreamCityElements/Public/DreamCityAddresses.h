// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"
#include "DreamCityAddresses.generated.h"

struct FDreamCityLayout;
struct FDreamCityNamedStreet;
struct FDreamCityNetwork;
struct FDreamCityNumbering;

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

namespace DreamCity::Addresses
{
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
