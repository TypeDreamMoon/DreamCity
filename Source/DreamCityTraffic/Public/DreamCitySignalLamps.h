// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityVehicleSim.h"

class UDreamCityData;

// The lamps of a city's traffic lights, lit as its junctions' lights change. A corner profile stands a traffic light where it
// likes and marks the middle lens of its head with point("signal"); the bake keeps the point with its junction and the road
// whose end of the corner it stands nearer (City.md, Corner profiles). The traffic draws the lamp that road's light shows
// there, over the lens, and nothing over the others.

/** One traffic light's head: where its middle lamp is, the way it faces, and the light it shows. */
struct DREAMCITYTRAFFIC_API FDreamCitySignalHead
{
	/** The junction, and the junction the road it is for comes from: LightOf's Node and Road, indices into the network's nodes. */
	int32 Node = INDEX_NONE;
	int32 Road = INDEX_NONE;

	/** The front of its middle lens, and the way it faces: level, towards the traffic it is for. */
	FVector Location = FVector::ZeroVector;
	FVector Forward = FVector::ForwardVector;

	/** Its lamps one above another, red at the top, where the point says "upright"; else in a row across, red nearest the
	 *  road's middle -- on the right of a driver who keeps left, on the left of one who keeps right. */
	bool bUpright = false;
};

namespace DreamCity::Signals
{
	/** The tag of a point a traffic light's middle lens is marked with, and of one whose lamps stand one above another. */
	inline const FName Signal = TEXT("signal");
	inline const FName Upright = TEXT("upright");

	/** Every traffic light of a baked city whose junction Sim runs by lights and whose road comes into it there, in the
	 *  city's order of points. */
	DREAMCITYTRAFFIC_API TArray<FDreamCitySignalHead> HeadsOf(const UDreamCityData& City, const FDreamCityVehicleSim& Sim);

	/**
	 * Where a head's lamp for Light stands, Spacing from the next: its middle, and turned so its +X faces the way the head
	 * does, a little in front of the lens.
	 */
	DREAMCITYTRAFFIC_API FTransform LampOf(const FDreamCitySignalHead& Head, EDreamCitySignal Light, double Spacing, bool bKeepRight);
}
