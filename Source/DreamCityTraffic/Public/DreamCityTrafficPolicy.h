// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class FDreamCityRandom;
class FDreamCityVehicleSim;
struct FDreamCityVehicle;

/** A vehicle choosing its way through the junction at the end of its lane: the lane, the movements out of it there, and how
 *  likely the traffic of its own would take each. */
struct FDreamCityTurnChoice
{
	/** The vehicle as it is; one being made, as it will be. Its Number is who it is for as long as it drives. */
	const FDreamCityVehicle* Vehicle = nullptr;

	int32 Lane = INDEX_NONE;

	/** The movements, as tracks of the lane graph, and the traffic's own weight for each: by how traffic tends to turn, a
	 *  way on that leads nowhere taken rarely. */
	TConstArrayView<int32> Movements;
	TConstArrayView<double> Weights;
};

/**
 * What vehicles decide, answered for the traffic: by a game, or by a behaviour. The traffic asks at the moments it decides
 * -- which way a vehicle goes at the junction ahead, asked as it comes onto a lane or is made on one -- and does as it is
 * told; how it drives between, following, changing lanes, stopping for lights, is the traffic's. FDreamCityTrafficPolicy
 * is the traffic's own.
 */
class DREAMCITYTRAFFIC_API IDreamCityTrafficPolicy
{
public:
	virtual ~IDreamCityTrafficPolicy() = default;

	/** Which of Choice.Movements the vehicle takes, by its index; any other answer takes the first. Random is the traffic's
	 *  own: what draws from it, and nothing else, keeps the traffic the same for the same seed. */
	virtual int32 ChooseTurn(const FDreamCityVehicleSim& Traffic, const FDreamCityTurnChoice& Choice, FDreamCityRandom& Random) = 0;
};

/** The traffic's own: a movement drawn by its weight. */
class DREAMCITYTRAFFIC_API FDreamCityTrafficPolicy : public IDreamCityTrafficPolicy
{
public:
	virtual int32 ChooseTurn(const FDreamCityVehicleSim& Traffic, const FDreamCityTurnChoice& Choice, FDreamCityRandom& Random) override;
};
