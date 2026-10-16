// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class ADreamCityActor;
struct FDreamCityTransit;

namespace DreamCityEditor
{
	/**
	 * Station handles: with a city's actor selected, each of its stations is a handle in the viewport, picked by a click
	 * and dragged with the move tool along its line -- held on it, as far along as the drag comes nearest. Let go, the
	 * station is moved by hand: its share of its line kept in the city's overrides, one undoable step, and the city made
	 * again once; while it is dragged, only the handle moves.
	 */
	void RegisterStationHandles();
	void UnregisterStationHandles();

	/** How far along its line a station dragged to Point stands: the point of the line nearest it, as a share of the line. */
	double ShareNearest(const FDreamCityTransit& Transit, int32 Station, const FVector& Point);

	/** Moves a city's station by hand to where on its line Point is nearest: kept in its overrides, which it is given when it
	 *  has none, in one undoable step, and the city marked to be made again. False when it has no such station. */
	bool MoveStation(ADreamCityActor& City, int32 Station, const FVector& Point);
}
