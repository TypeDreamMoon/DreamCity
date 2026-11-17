// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityProject.h"

class ADreamCityActor;
class UWorld;
struct FDreamCityCompiledCity;

/**
 * The zones of a world, as a city reads them: every Dream City Zone actor of its levels that is for City, its outline made
 * a polygon within Tolerance (cm) of the curve, flat, in world X and Y. A null City is every zone (ADreamCityZoneActor::Serves),
 * as for plots. They come out ordered by path and then by the actor's name, so what is said about them is said in the same
 * order every time.
 */
class DREAMCITYCOMPILER_API FDreamCityLevelZones final : public IDreamCityZoneSource
{
public:
	explicit FDreamCityLevelZones(const UWorld& World, const ADreamCityActor* City = nullptr, double Tolerance = 10.0);

	virtual void ReadZones(TArray<FDreamCityZone>& OutZones) const override;

	int32 Num() const
	{
		return Zones.Num();
	}

private:
	TArray<FDreamCityZone> Zones;
};

namespace DreamCity::Zones
{
	/**
	 * Takes into the city's definition the zones of Source, and says, as warnings against File, those it leaves out: one that names a district the city lacks (DCT7001), one that
	 * names a grammar no import holds (DCT7002), one that covers no ground -- fewer than three points, or points in a line (DCT7003) -- one whose Yard is not a yard grammar an import
	 * holds (DCT7004), each with the zone as its Object. Call it once the city's grammars are in.
	 */
	DREAMCITYCOMPILER_API void Take(const IDreamCityZoneSource& Source, FDreamCityCompiledCity& City, const FString& File);
}
