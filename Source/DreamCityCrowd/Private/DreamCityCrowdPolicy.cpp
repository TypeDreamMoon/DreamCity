// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityCrowdPolicy.h"

#include "DreamCityRandom.h"

int32 FDreamCityCrowdPolicy::ChooseWay(const FDreamCityCrowdSim& Crowd, const FDreamCityWayChoice& Choice, FDreamCityRandom& Random)
{
	return Choice.Ways.IsEmpty() ? INDEX_NONE : Random.Weighted(Choice.Weights);
}

bool FDreamCityCrowdPolicy::Cross(const FDreamCityCrowdSim& Crowd, const FDreamCityCrossChoice& Choice)
{
	return Choice.bClear;
}

TOptional<EDreamCityHit> FDreamCityCrowdPolicy::TakeHit(const FDreamCityHitChoice& Choice)
{
	return Choice.Hit;
}

bool FDreamCityCrowdPolicy::Dodge(const FDreamCityDodgeChoice& Choice)
{
	return true;
}
