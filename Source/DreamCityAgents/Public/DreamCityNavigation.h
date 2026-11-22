// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "NavAreas/NavArea.h"
#include "DreamCityNavigation.generated.h"

// The navigation areas a city's cells mark (Navigation.md, What each part is): the cells' marks are DreamCityElements'
// (DreamCityNavMarks.h), the areas they mark with this module's, given them as it starts.

/** A road's carriageway on the navigation mesh: walked, and dearly, so that a way over the city keeps to its sidewalks,
 *  crossings, plazas and parks unless the road is far the shorter. */
UCLASS(Config = Engine)
class DREAMCITYAGENTS_API UDreamCityNavAreaRoad : public UNavArea
{
	GENERATED_BODY()

public:
	UDreamCityNavAreaRoad();
};

/** A crossing over a road on the navigation mesh: walked as the sidewalks are, and told apart from them. */
UCLASS(Config = Engine)
class DREAMCITYAGENTS_API UDreamCityNavAreaCrossing : public UNavArea
{
	GENERATED_BODY()

public:
	UDreamCityNavAreaCrossing();
};

/** A lift's link from one floor of ways to another: as far as it goes, and a wait to get in, as the walk graph counts a lift
 *  (FDreamCityWalkGraph::LiftWait) -- taken where it saves a long way round, not before the stairs beside it. */
UCLASS(Config = Engine)
class DREAMCITYAGENTS_API UDreamCityNavAreaLift : public UNavArea
{
	GENERATED_BODY()

public:
	UDreamCityNavAreaLift();
};
