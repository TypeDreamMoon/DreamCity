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

namespace DreamCityNavigationPrivate
{
	/** What opening a shut door costs, as far walked, cm: a moment's pause at it. */
	constexpr float DoorOpening = 100.0f;
}

UDreamCityNavAreaDoor::UDreamCityNavAreaDoor()
{
	DefaultCost = 1.0f;
	FixedAreaEnteringCost = DreamCityNavigationPrivate::DoorOpening;
	DrawColor = FColor(176, 150, 110);
}

UDreamCityNavAreaDoorLocked::UDreamCityNavAreaDoorLocked()
{
	DefaultCost = LockedCost;
	FixedAreaEnteringCost = DreamCityNavigationPrivate::DoorOpening;
	DrawColor = FColor(150, 70, 60);
}

UDreamCityNavAreaBlockade::UDreamCityNavAreaBlockade()
{
	DefaultCost = TNumericLimits<float>::Max();
	DrawColor = FColor(170, 40, 150);
}

UDreamCityNavFilterThroughBlockades::UDreamCityNavFilterThroughBlockades()
{
	FNavigationFilterArea& Blockade = Areas.AddDefaulted_GetRef();
	Blockade.AreaClass = UDreamCityNavAreaBlockade::StaticClass();
	Blockade.bOverrideTravelCost = true;
	Blockade.TravelCostOverride = 1.0f;
	FNavigationFilterArea& Locked = Areas.AddDefaulted_GetRef();
	Locked.AreaClass = UDreamCityNavAreaDoorLocked::StaticClass();
	Locked.bIsExcluded = true;
}

UDreamCityNavFilterPublic::UDreamCityNavFilterPublic()
{
	FNavigationFilterArea& Locked = Areas.AddDefaulted_GetRef();
	Locked.AreaClass = UDreamCityNavAreaDoorLocked::StaticClass();
	Locked.bIsExcluded = true;
}

UDreamCityNavFilterKeyholder::UDreamCityNavFilterKeyholder()
{
	FNavigationFilterArea& Locked = Areas.AddDefaulted_GetRef();
	Locked.AreaClass = UDreamCityNavAreaDoorLocked::StaticClass();
	Locked.bOverrideTravelCost = true;
	Locked.TravelCostOverride = GetDefault<UDreamCityNavAreaDoor>()->DefaultCost;
	Locked.bOverrideEnteringCost = true;
	Locked.EnteringCostOverride = DreamCityNavigationPrivate::DoorOpening;
}

void UDreamCityNavFilterCrowdPublic::InitializeFilter(const ANavigationData& NavData, const UObject* Querier, FNavigationQueryFilter& Filter) const
{
	Super::InitializeFilter(NavData, Querier, Filter);
	Filter.SetMaxSearchNodes(DreamCity::Navigation::CrowdSearchNodes);
}

void UDreamCityNavFilterCrowdKeyholder::InitializeFilter(const ANavigationData& NavData, const UObject* Querier, FNavigationQueryFilter& Filter) const
{
	Super::InitializeFilter(NavData, Querier, Filter);
	Filter.SetMaxSearchNodes(DreamCity::Navigation::CrowdSearchNodes);
}

namespace DreamCity::Navigation
{
	TSubclassOf<UNavigationQueryFilter> FilterFor(const bool bKeyholder, const bool bCrowd)
	{
		if (bCrowd)
		{
			return bKeyholder ? TSubclassOf<UNavigationQueryFilter>(UDreamCityNavFilterCrowdKeyholder::StaticClass())
				: TSubclassOf<UNavigationQueryFilter>(UDreamCityNavFilterCrowdPublic::StaticClass());
		}
		return bKeyholder ? TSubclassOf<UNavigationQueryFilter>(UDreamCityNavFilterKeyholder::StaticClass())
			: TSubclassOf<UNavigationQueryFilter>(UDreamCityNavFilterPublic::StaticClass());
	}
}
