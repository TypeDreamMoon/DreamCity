// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"
#include "DreamCityInteraction.h"
#include "DreamCityOccupancy.h"
#include "DreamCitySpotUser.h"

class UActorComponent;
class UDreamCityData;

/** A point someone uses, as the world's interaction finds it: where it is, what it is, how it stands, and whose. */
struct FDreamCityFoundSpot
{
	FDreamCitySpotRef Ref;

	/** Where it is now and what it is (FDreamCitySpot): its point of its template, its kind and the ways in. */
	FDreamCitySpot Spot;

	EDreamCitySpotState State = EDreamCitySpotState::Free;

	/** Who holds it, where someone does. */
	FDreamCitySpotUser Holder;

	/** Of a city's pieces: the city, and the piece's identity -- the point's, for one a grammar marked. */
	TWeakObjectPtr<const UDreamCityData> City;
	FDreamCityId Piece;

	/** Of a point component (UDreamCitySpotComponent): it. */
	TWeakObjectPtr<UActorComponent> Component;

	/** How far from where the search was made, across the ground, cm. */
	double Distance = 0.0;
};

/** What the world's interaction looks for: the points a query asks for (FDreamCitySpotQuery), and of those, for whom. */
struct FDreamCitySpotSearch
{
	FDreamCitySpotQuery Query;

	/** Who looks: the points they may use, and, without bTaken, may take now -- theirs among them. Nobody, any point not held. */
	FDreamCitySpotUser User;

	/** Those someone else holds too, reserved, in use or taken with another; never one off. */
	bool bTaken = false;

	/** Of this city alone, where given. */
	const UDreamCityData* City = nullptr;

	/** And the points of components, where no city is given. */
	bool bComponents = true;
};

/**
 * Who may use what, as a game says: a seat kept for someone, a shop's chair after hours, a game's own rules over a point's
 * Users. Asked of every point a search finds for someone, and as someone reserves or takes one.
 */
class DREAMCITYINTERACTION_API IDreamCityInteractionPolicy
{
public:
	virtual ~IDreamCityInteractionPolicy() = default;

	/** As the point's Users say, by default: All, anyone; Players, a player; People, anyone but a player. */
	virtual bool CanUse(const FDreamCitySpotUser& User, const FDreamCityFoundSpot& Spot) const;
};
