// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "DreamCityMoodCommandlet.generated.h"

/**
 * Lights a baked city's map for a mood instead of the plain sun and sky a bake furnishes a new map with:
 *
 *   UnrealEditor-Cmd <project> -run=DreamCityMood -Map=/Game/DreamCityShots/ADBlocks_Map [-Mood=Morning]
 *
 * Morning is Xindu's perpetual artificial morning: a low sun with soft shadows, more light from the sky, a hazier and
 * paler sky with a thin layer of cloud, a little height fog, and a post process volume over the whole map that softens
 * contrast, takes a little saturation out, cools the white and deepens ambient occlusion. Run again, it sets the same
 * values on what is there; the cloud and the volume it adds are found again by their labels. Saves the map and the
 * actors it touched. Fails when the map does not load or a package does not save.
 */
UCLASS()
class UDreamCityMoodCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UDreamCityMoodCommandlet();

	virtual int32 Main(const FString& Params) override;
};
