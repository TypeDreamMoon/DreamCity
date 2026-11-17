// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"
#include "DreamCityDoors.generated.h"

struct FDreamCityLayout;

// How many doors open onto each side of each street: the ways out the buildings' grammars mark, as they are met to the
// streets (DreamCityConnections.h), counted by what they open into -- a shop, a home, anything else -- and the garages'
// driveways apart. What a street profile reads (road.doors and the rest), what the crowd and a game read of a street at run
// time. A door is counted on the side of the road it meets; one that meets no street is counted nowhere.

/** The doors along one side of one road on the ground. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityStreetDoors
{
	GENERATED_BODY()

	/** The road (its sub-edge, as FDreamCityConnection::Road), and its side: its right as it runs from its start node, or its
	 *  left. */
	UPROPERTY()
	FDreamCityId Road;

	UPROPERTY()
	bool bRight = false;

	/** How long its street line runs on that side -- the sidewalk's outer edge, or the kerb where it has no sidewalk -- cm. */
	UPROPERTY()
	double Length = 0;

	/** Its doors met to it, by what they open into, and its garages' driveways. */
	UPROPERTY()
	int32 Shop = 0;

	UPROPERTY()
	int32 Home = 0;

	UPROPERTY()
	int32 Other = 0;

	UPROPERTY()
	int32 Drives = 0;

	int32 Doors() const
	{
		return Shop + Home + Other;
	}

	/** Count to 100 m of the street line; 0 on a side of no length. */
	double Per100m(const int32 Count) const
	{
		return Length > 0.0 ? Count * 10000.0 / Length : 0.0;
	}
};

namespace DreamCity::Doors
{
	/** What a lot whose doors open into shops, or into homes, is for (FDreamCityLot::Use). */
	inline const FName ShopUse(TEXT("Shop"));
	inline const FName HomeUse(TEXT("Home"));

	/**
	 * Each side of each road on the ground -- every sub-edge's two, whether or not a door meets it -- with the doors and
	 * driveways of Layout.Connections that meet it, sorted by road and then left before right. A pure function of the
	 * layout's streets and connections: a door moved changes the side it meets, and the side it met, alone.
	 */
	DREAMCITYELEMENTS_API TArray<FDreamCityStreetDoors> Count(const FDreamCityLayout& Layout);

	/** Of Doors, sorted as Count sorts them, the side of Road; null for none. */
	DREAMCITYELEMENTS_API const FDreamCityStreetDoors* Along(TConstArrayView<FDreamCityStreetDoors> Doors, const FDreamCityId& Road, bool bRight);
}
