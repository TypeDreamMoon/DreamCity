// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"

struct FDreamCityIdentityRecord;
struct FDreamCityNetwork;

// The streets names belong to (Layout.md, Named streets). A road drawn by hand is one street, however many districts it
// crosses. The roads the fills laid run on into one another where they meet end to end at a junction, the two of one class
// and the one the straightest way on for the other, turning no more than MaxTurn: a grid's line across its blocks is one
// street. A street's identity is its anchor's -- its road drawn by hand, else the smallest of its parent edges -- so moving a
// road, reshaping it or adding a dead end keeps every street; a road cutting a block in two, which lays the block's fill
// again, can give the streets laid there new ones. A name is a value: chaining reads the network and changes nothing of it.

/** Where a street's name comes from (City.md, Streets and names). */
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

/** A street: the parent edges one name runs along, in order. */
struct DREAMCITYELEMENTS_API FDreamCityNamedStreet
{
	/** H(Street, anchor). */
	FDreamCityId Id;

	/** The parent edge it is known by: its road drawn by hand, else the smallest of its parent edges. */
	FDreamCityId Anchor;

	FName Class;

	/** A road drawn by hand, alone. */
	bool bDrawn = false;

	/** Its parent edges, as indices into the network's, in order from where it starts. */
	TArray<int32> Parents;

	/** For each, whether the street runs along it the way it is drawn. */
	TArray<bool> Forward;

	/** Where it starts: of its two ends, the one nearer the city's origin; a closed street at its anchor's start. */
	FVector2D Start = FVector2D::ZeroVector;

	/** Along its parent edges, cm. */
	double Length = 0;

	/** What it is called, as the city's own words write it; empty for none. Given once the city is compiled with its imports
	 *  (DreamCity::StreetNames::Name), a value: no identity is made of it. */
	FString Name;
	EDreamCityStreetNameSource NameSource = EDreamCityStreetNameSource::None;

	/** The names table it is named from, and the stem of it its name has (an index into the table's Stems), where a table named
	 *  it; INDEX_NONE for a name with no stem. Seq tells it from the streets before it of the same name, 0 for none. */
	FName Table;
	int32 Stem = INDEX_NONE;
	int32 Seq = 0;
};

namespace DreamCity::NamedStreets
{
	/** A fill's road runs on into another where it turns no more than this, degrees. */
	constexpr double MaxTurn = 30.0;

	/** The network's streets, sorted by identity; with Records, their identities' records appended, recipes where
	 *  bRecordRecipes. */
	DREAMCITYELEMENTS_API TArray<FDreamCityNamedStreet> Chain(const FDreamCityNetwork& Network, bool bRecordRecipes = false,
		TArray<FDreamCityIdentityRecord>* Records = nullptr);

	/** The street a parent edge (an index into the network's) belongs to, an index into Streets; INDEX_NONE for none. */
	DREAMCITYELEMENTS_API int32 StreetOf(TConstArrayView<FDreamCityNamedStreet> Streets, int32 ParentEdge);
}
