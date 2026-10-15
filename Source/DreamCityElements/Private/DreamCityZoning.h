// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityCity.h"
#include "DreamCityZones.h"

/**
 * The zones of a definition as zoning asks them. Overlapping zones are weighed by FDreamCityZone::Outranks and each
 * rule is heard on its own: the zone that wins a point for Height need not be the one that wins it for District. A zone
 * that names a district the city does not have is not heard at all; the project compile has said so already.
 */
class FDreamCityZoning
{
public:
	FDreamCityZoning(TConstArrayView<FDreamCityZone> Zones, TConstArrayView<FDreamCityDistrictRules> Districts);

	bool IsEmpty() const
	{
		return Heard.IsEmpty();
	}

	/** The zone heard at Point for the rule whose box is Enabled -- a pointer to one of FDreamCityZoneRules' flags --
	 *  null where none says it. */
	const FDreamCityZone* Find(const FVector2D& Point, bool FDreamCityZoneRules::* Enabled) const;

	/** The district, by index into the definition's districts, the zones set at Point; INDEX_NONE where none does. */
	int32 DistrictAt(const FVector2D& Point) const;

private:
	struct FHeard
	{
		const FDreamCityZone* Zone = nullptr;
		FBox2D Bounds = FBox2D(ForceInit);

		/** The district the zone names, by index; INDEX_NONE when it names none. */
		int32 District = INDEX_NONE;
	};

	/** Strongest first, so the first to cover a point is the one heard. */
	TArray<FHeard> Heard;
};
