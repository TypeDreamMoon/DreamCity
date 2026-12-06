// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"
#include "DreamCityNamedStreets.generated.h"

struct FDreamCityIdentityRecord;
struct FDreamCityNetwork;

// The streets names belong to (Layout.md, Named streets). A road drawn by hand is one street, however many districts it
// crosses. The roads the fills laid run on into one another where they meet end to end at a junction, the two of one class
// and the one the straightest way on for the other, turning no more than MaxTurn: a grid's line across its blocks is one
// street. A street's identity is its anchor's -- its road drawn by hand, else the smallest of its parent edges -- so moving a
// road, reshaping it or adding a dead end keeps every street; a road cutting a block in two, which lays the block's fill
// again, can give the streets laid there new ones. A name is a value: chaining reads the network and changes nothing of it.

/** Where a street's name comes from (City.md, Streets and names). */
UENUM()
enum class EDreamCityStreetNameSource : uint8
{
	/** It has none. */
	None,
	/** Its road drawn by hand's Title. */
	Written,
	/** The city's streets block: a name written there, or a stem of its names table kept there. */
	Pinned,
	/** Drawn from its names table. */
	Auto,
};

/** How the doors along a street are numbered (City.md, Addresses): as the names table of the district it fronts most along
 *  says in its Numbers, else the city's, else as these say. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityNumbering
{
	GENERATED_BODY()

	/** The names table it is from; none for the defaults. */
	UPROPERTY()
	FName Table;

	/** How an address is written, with {street} and {n} in it; and a number shared, with {n} and {sub}. */
	UPROPERTY()
	FString Format = TEXT("{street}{n}");

	UPROPERTY()
	FString Sub = TEXT("{n}-{sub}");

	/** What the plate by a door says, with {n} in it: the number alone unless its table says (point("number")). */
	UPROPERTY()
	FString Plate = TEXT("{n}");

	/** The namespace its table's formats are in for a localization, "DCity/<the table's file's base name>" (City.md,
	 *  Localization); empty for the defaults, and in a city made before. */
	UPROPERTY()
	FString TextSpace;

	/** The odd numbers are on its left, looking along it from where it starts; else on its right. */
	UPROPERTY()
	bool bOddLeft = true;

	/** How far along it one pair of numbers runs, cm. */
	UPROPERTY()
	double Step = 1000.0;
};

/** A street: the parent edges one name runs along, in order. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityNamedStreet
{
	GENERATED_BODY()

	/** H(Street, anchor). */
	UPROPERTY()
	FDreamCityId Id;

	/** The parent edge it is known by: its road drawn by hand, else the smallest of its parent edges. */
	UPROPERTY()
	FDreamCityId Anchor;

	UPROPERTY()
	FName Class;

	/** A road drawn by hand, alone. */
	UPROPERTY()
	bool bDrawn = false;

	/** Its parent edges, as indices into the network's, in order from where it starts. */
	UPROPERTY()
	TArray<int32> Parents;

	/** For each, whether the street runs along it the way it is drawn. */
	UPROPERTY()
	TArray<bool> Forward;

	/** Where it starts: of its two ends, the one nearer the city's origin -- or its AddressFrom -- a closed street at its
	 *  anchor's start. */
	UPROPERTY()
	FVector2D Start = FVector2D::ZeroVector;

	/** Along its parent edges, cm. */
	UPROPERTY()
	double Length = 0;

	/** What it is called, as the city's own words write it; empty for none. Given once the city is compiled with its imports
	 *  (DreamCity::StreetNames::Name), a value: no identity is made of it. */
	UPROPERTY()
	FString Name;

	UPROPERTY()
	EDreamCityStreetNameSource NameSource = EDreamCityStreetNameSource::None;

	/** The names table it is named from, and the stem of it its name has (an index into the table's Stems), where a table named
	 *  it; INDEX_NONE for a name with no stem. Seq tells it from the streets before it of the same name, 0 for none. */
	UPROPERTY()
	FName Table;

	UPROPERTY()
	int32 Stem = INDEX_NONE;

	UPROPERTY()
	int32 Seq = 0;

	/** How its doors are numbered, given with its name: a value too. */
	UPROPERTY()
	FDreamCityNumbering Numbering;

	/** Its name's words for a localization (City.md, Localization; DreamCity::Address::StreetName): the namespace they are in --
	 *  its table's file's where a table names it, else its city's file's, "DCity/<the file's base name>"; and, of a name from a
	 *  table, the format it was filled from, its stem, and the street it branches off and its number along that one (an index
	 *  into the streets, INDEX_NONE for none). Empty in a city made before. */
	UPROPERTY()
	FString TextSpace;

	UPROPERTY()
	FString Format;

	UPROPERTY()
	FString StemText;

	UPROPERTY()
	int32 Branch = INDEX_NONE;

	UPROPERTY()
	int32 BranchNumber = 0;
};

namespace DreamCity::NamedStreets
{
	/** A fill's road runs on into another where it turns no more than this, degrees. */
	constexpr double MaxTurn = 30.0;

	/** The network's streets, sorted by identity, each starting at its end nearer From -- a closed one at its anchor's start
	 *  -- which changes no identity; with Records, their identities' records appended, recipes where bRecordRecipes. */
	DREAMCITYELEMENTS_API TArray<FDreamCityNamedStreet> Chain(const FDreamCityNetwork& Network, bool bRecordRecipes = false,
		TArray<FDreamCityIdentityRecord>* Records = nullptr, const FVector2D& From = FVector2D::ZeroVector);

	/** The street a parent edge (an index into the network's) belongs to, an index into Streets; INDEX_NONE for none. */
	DREAMCITYELEMENTS_API int32 StreetOf(TConstArrayView<FDreamCityNamedStreet> Streets, int32 ParentEdge);
}
