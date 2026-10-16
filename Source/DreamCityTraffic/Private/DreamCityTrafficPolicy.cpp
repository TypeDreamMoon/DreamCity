// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityTrafficPolicy.h"

#include "DreamCityRandom.h"

int32 FDreamCityTrafficPolicy::ChooseTurn(const FDreamCityVehicleSim& Traffic, const FDreamCityTurnChoice& Choice, FDreamCityRandom& Random)
{
	return Random.Weighted(Choice.Weights);
}
