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
	 * again once; while it is dragged, only the handle moves. And each point of its kept small roads within 500 m of the
	 * view is a smaller handle, dragged in plan: let go, MoveKeptPoint.
	 */
	void RegisterStationHandles();
	void UnregisterStationHandles();

	/** How far along its line a station dragged to Point stands: the point of the line nearest it, as a share of the line. */
	double ShareNearest(const FDreamCityTransit& Transit, int32 Station, const FVector& Point);

	/** Moves a city's station by hand to where on its line Point is nearest: kept in its overrides, which it is given when it
	 *  has none, in one undoable step, and the city marked to be made again. False when it has no such station. */
	bool MoveStation(ADreamCityActor& City, int32 Station, const FVector& Point);

	/**
	 * Moves a point of a kept small road by hand (UDreamCityOverrides::KeptStreets) to To, in plan: and every point of every
	 * kept road where it stood, to the centimetre -- a junction of them moves whole. An end moved stays met to its block's edge
	 * where it still lies on the edge of a kept block, and is held where the hand put it where it does not. In one undoable
	 * step, the city marked to be made again. False when the city keeps no such point.
	 */
	bool MoveKeptPoint(ADreamCityActor& City, int32 Street, int32 Point, const FVector2D& To);
}
