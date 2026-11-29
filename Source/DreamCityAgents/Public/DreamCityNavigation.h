// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "NavAreas/NavArea.h"
#include "NavFilters/NavigationQueryFilter.h"
#include "DreamCityNavigation.generated.h"

// The navigation areas a city's cells mark (Navigation.md, What each part is): the cells' marks are DreamCityElements'
// (DreamCityNavMarks.h), the areas they mark with this module's, given them as it starts. And the doorways' areas and the
// filters a way is found with through them (Navigation.md, Doors).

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

/** A doorway whose door stands shut and opens to whoever comes (EDreamCityDoorAccess::Open): walked as the ground, and a
 *  moment to open it. An open door's doorway is marked nothing. */
UCLASS(Config = Engine)
class DREAMCITYAGENTS_API UDreamCityNavAreaDoor : public UNavArea
{
	GENERATED_BODY()

public:
	UDreamCityNavAreaDoor();
};

/** A doorway whose door is locked (EDreamCityDoorAccess::Locked): no way for the public (UDreamCityNavFilterPublic), a door
 *  like any other for whoever has its key (UDreamCityNavFilterKeyholder). Asked with no filter, it costs LockedCost a
 *  centimetre: gone through only where there is no other way. A door not ready yet (NotReady) marks its doorway with the
 *  engine's null area: no way at all. */
UCLASS(Config = Engine)
class DREAMCITYAGENTS_API UDreamCityNavAreaDoorLocked : public UNavArea
{
	GENERATED_BODY()

public:
	UDreamCityNavAreaDoorLocked();

	static constexpr float LockedCost = 1000.0f;
};

/** A blockade shut between regions (Navigation.md, Blockades): no way at all for whoever asks as the mesh does by default --
 *  its cost unwalkable, as an area excluded is -- but its polygons kept, so that a filter that lets someone through
 *  (UDreamCityNavFilterThroughBlockades) finds the way over it. */
UCLASS(Config = Engine)
class DREAMCITYAGENTS_API UDreamCityNavAreaBlockade : public UNavArea
{
	GENERATED_BODY()

public:
	UDreamCityNavAreaBlockade();
};

/** How whoever a blockade does not stop finds their way: over a blockade shut as over the ground, through no locked door.
 *  A game's own filter may do as it does (its Areas). */
UCLASS()
class DREAMCITYAGENTS_API UDreamCityNavFilterThroughBlockades : public UNavigationQueryFilter
{
	GENERATED_BODY()

public:
	UDreamCityNavFilterThroughBlockades();
};

/** How the public finds its way: through no locked door. What a city's crowd asks with but for those with keys. */
UCLASS()
class DREAMCITYAGENTS_API UDreamCityNavFilterPublic : public UNavigationQueryFilter
{
	GENERATED_BODY()

public:
	UDreamCityNavFilterPublic();
};

/** How whoever has the keys finds their way -- a shop's staff, someone let into a lot locked round them: through a locked
 *  door as through one that opens. */
UCLASS()
class DREAMCITYAGENTS_API UDreamCityNavFilterKeyholder : public UNavigationQueryFilter
{
	GENERATED_BODY()

public:
	UDreamCityNavFilterKeyholder();
};

namespace DreamCity::Navigation
{
	/** How many nodes a search of the crowd's may open: its ways are short -- back to a walkway, no further than its reach
	 *  -- and a search for where it cannot reach opens every node it may, on the game thread: some 0.8 ms at this, where a
	 *  game's own characters' searches may open the mesh's whole (SearchNodes, Navigation.md). */
	inline constexpr int32 CrowdSearchNodes = 4096;
}

/** The public's filter as the crowd asks with it: no more than CrowdSearchNodes opened. */
UCLASS()
class DREAMCITYAGENTS_API UDreamCityNavFilterCrowdPublic : public UDreamCityNavFilterPublic
{
	GENERATED_BODY()

public:
	virtual void InitializeFilter(const ANavigationData& NavData, const UObject* Querier, FNavigationQueryFilter& Filter) const override;
};

/** A keyholder's filter as the crowd asks with it: no more than CrowdSearchNodes opened. */
UCLASS()
class DREAMCITYAGENTS_API UDreamCityNavFilterCrowdKeyholder : public UDreamCityNavFilterKeyholder
{
	GENERATED_BODY()

public:
	virtual void InitializeFilter(const ANavigationData& NavData, const UObject* Querier, FNavigationQueryFilter& Filter) const override;
};

namespace DreamCity::Navigation
{
	/** The filter to find a way with: a keyholder's, or the public's. What everything that asks the navigation for a city's
	 *  people picks by -- an AI controller lent one of them, a MoveTo; and, bCrowd, the crowd's own short searches, which
	 *  open no more than CrowdSearchNodes. */
	DREAMCITYAGENTS_API TSubclassOf<UNavigationQueryFilter> FilterFor(bool bKeyholder, bool bCrowd = false);
}
