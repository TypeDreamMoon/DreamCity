// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityCrowdLevels.generated.h"

/**
 * How busy a city's sidewalks are, one to the next, as its .dct says (Crowd = crowd(...); Crowd.md, How many where): each
 * sidewalk's share of the crowd a factor of its length, from its street's lanes -- a main street busier than a side street --
 * the doors onto it, into shops and into homes, and how near it is to a station's way up and to a crossing; and how much of a
 * shopping street's crowd goes home as its shops shut. A crowd's Density stays how many come to the kilometre; these share
 * them out, a side street of two lanes with no doors, far from anything, 1.
 */
USTRUCT(BlueprintType)
struct DREAMCITYELEMENTS_API FDreamCityCrowdLevels
{
	GENERATED_BODY()

	/** How much busier a street of four lanes or more is than one of two or fewer; straight between by its lanes. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Crowd", meta = (ClampMin = 0))
	float Main = 2.0f;

	/** How much busier for each door into a shop, and into a home, to 100 m of its side of the street (DreamCityDoors.h). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Crowd", meta = (ClampMin = 0))
	float ShopDoors = 0.08f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Crowd", meta = (ClampMin = 0))
	float HomeDoors = 0.02f;

	/** How much busier at a station's way up from the street, and at a crossing, falling away to none 150 m and 30 m off. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Crowd", meta = (ClampMin = 0))
	float Station = 1.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Crowd", meta = (ClampMin = 0))
	float Crossing = 0.3f;

	/** How much of the crowd of a sidewalk with shops on it goes as they shut: of it, as large a share as are shut at the
	 *  hour, by the table their fronts are lit by (DreamCity::Night::WindowShare). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Crowd", meta = (ClampMin = 0, ClampMax = 1))
	float Night = 0.6f;

	bool operator==(const FDreamCityCrowdLevels& Other) const = default;
};

namespace DreamCity::CrowdLevels
{
	/** How far a station's way up, and a crossing, make a sidewalk busier, cm. */
	inline constexpr double StationReach = 15000.0;
	inline constexpr double CrossingReach = 3000.0;

	/** A sidewalk's share of the crowd to its length: by its street's lanes, the doors onto its side of the street to 100 m,
	 *  and how far it is from the nearest station's way up and crossing, cm. */
	DREAMCITYELEMENTS_API double Base(const FDreamCityCrowdLevels& Levels, int32 Lanes, double ShopsPer100m, double HomesPer100m, double ToStation, double ToCrossing);

	/** The share of a city's shops open at Hour, 1 by day: their fronts' table (DreamCity::Night::WindowShare). */
	DREAMCITYELEMENTS_API double ShopsOpen(double Hour);

	/** What is left at Hour of the crowd of a sidewalk with Shops doors into shops on it: all of it where there are none. */
	DREAMCITYELEMENTS_API double AtHour(const FDreamCityCrowdLevels& Levels, int32 Shops, double Hour);

	/** The same of a sidewalk whose shops keep Hours (DreamCity::Life::HoursCode), one each: as many of them as are open at Hour
	 *  keep their share of it. */
	DREAMCITYELEMENTS_API double AtHour(const FDreamCityCrowdLevels& Levels, TConstArrayView<uint32> Hours, double Hour);
}
