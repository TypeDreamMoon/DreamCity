// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"

class ADreamCityActor;
class ADreamCityPlotActor;
class UDreamCityData;

// Claiming a lot the city generated for a building made by hand: the lot is claimed in the city's overrides, so that the city
// keeps it where it is and grows nothing on it, and a plot stands for it in the level -- following the lot whenever the city is
// made again, and giving the lot back when it is deleted.
namespace DreamCityEditor
{
	/** Starts the context menu of the actors, the follow after a compile and the release on deletion; true only when this call
	 *  installed them. */
	bool RegisterPlotClaims();
	void UnregisterPlotClaims();

	/** The lot of the city's asset whose footprint holds Point (X and Y, cm), else the nearest within Reach of it; none when there
	 *  is none. A landmark's lot is never one: its building is by hand already. */
	FDreamCityId LotAt(const UDreamCityData& Data, const FVector2D& Point, double Reach = 300.0);

	/** Whether the city lets Lot be claimed: it makes it, it is no landmark's, and nothing claims it already. */
	bool CanClaim(const ADreamCityActor& City, const FDreamCityId& Lot);

	/**
	 * Claims Lot of the city for a building made by hand: in its overrides (made beside the city's asset the first time), and
	 * with a plot in the city's level, placed on the lot. The city is made again without the building. One transaction; null,
	 * and nothing done, when the lot cannot be claimed.
	 */
	ADreamCityPlotActor* ClaimLot(ADreamCityActor& City, const FDreamCityId& Lot);

	/**
	 * Reshapes Lot of the city by hand: in its overrides, its outline as the city cut it (FDreamCityLotOverride::Outline), and a
	 * plot in the city's level on the lot, its spline that outline, for the hand to shape -- what it draws is the lot's
	 * outline from then on, the city growing the lot as ever and the lots beside it giving way. One transaction; null, and
	 * nothing done, when the lot cannot be claimed.
	 */
	ADreamCityPlotActor* ReshapeLot(ADreamCityActor& City, const FDreamCityId& Lot);

	/** A plot reshaping its lot drawn anew: its footprint into the lot's outline in the overrides of the cities it is for, made
	 *  again. True when an outline changed. */
	bool ReshapeFromPlot(const ADreamCityPlotActor& Plot);

	/** Clears the claim a plot makes in the overrides of the cities it is for, unless another plot makes it as well: the city
	 *  grows the lot again, as it cut it where the plot reshaped it. What deleting the plot does. True when a claim was
	 *  cleared. */
	bool ReleaseClaim(const ADreamCityPlotActor& Plot);

	/** Releases the plot's claim and removes the plot, in one transaction. */
	bool Unclaim(ADreamCityPlotActor& Plot);
}
