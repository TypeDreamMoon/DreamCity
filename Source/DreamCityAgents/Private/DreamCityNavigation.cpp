// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityNavigation.h"

#include "DreamCityLaneGraph.h"

UDreamCityNavAreaRoad::UDreamCityNavAreaRoad()
{
	DefaultCost = 10.0f;
	DrawColor = FColor(150, 96, 88);
}

UDreamCityNavAreaCrossing::UDreamCityNavAreaCrossing()
{
	DefaultCost = 1.0f;
	DrawColor = FColor(176, 172, 150);
}

UDreamCityNavAreaLift::UDreamCityNavAreaLift()
{
	DefaultCost = 1.0f;
	FixedAreaEnteringCost = static_cast<float>(FDreamCityWalkGraph::LiftWait);
	DrawColor = FColor(120, 150, 176);
}
