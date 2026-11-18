// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityNightLight.generated.h"

/**
 * How brightly a city gives light at night, as its .dct says (Night = night(...); Runtime.md, By night): the shops -- their
 * lit fronts, signs, screens and lightboxes -- the windows of the buildings, and the street lamps, each a factor of the light
 * the library's materials give it, and the lights standing near the view by night as much; and how many of those lights are
 * the shops' own. Each 1, the light as the library's materials and the night component give it, unless the city says: the
 * street lamps a fifth of a city's light at ten at night and the shops more than the windows (Environment.md, How much
 * light, and whose).
 */
USTRUCT(BlueprintType)
struct DREAMCITYELEMENTS_API FDreamCityNightLight
{
	GENERATED_BODY()

	/** The shops' light: their fronts' windows, their signs' neon, their screens and lightboxes, and the lights over their fronts. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Night", meta = (ClampMin = 0))
	float Shops = 1.0f;

	/** The buildings' windows, but a shop's front. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Night", meta = (ClampMin = 0))
	float Windows = 1.0f;

	/** The street lamps: their lenses, the columns of light, and the lights standing under them. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Night", meta = (ClampMin = 0))
	float Lamps = 1.0f;

	/** Of the lights standing near the view at night, at most this many over the shops' fronts (a building's point("light")),
	 *  the nearest of them; the rest the street lamps'. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Night", meta = (ClampMin = 0, ClampMax = 256))
	int32 ShopLights = 8;

	bool operator==(const FDreamCityNightLight& Other) const = default;
};
