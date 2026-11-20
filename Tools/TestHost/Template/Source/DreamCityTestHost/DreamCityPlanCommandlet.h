// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "DreamCityPlanCommandlet.generated.h"

/**
 * Draws a baked city from straight above into a PNG, for a person to look at its layout without a renderer or a level:
 *
 *   UnrealEditor-Cmd <project> -run=DreamCityPlan -Data=/Game/DreamCity/X -Out=<file.png> [-Size=2400] [-Box=x0,y0,x1,y1] [-Only=Kind,...]
 *
 * Every surface is drawn in a colour of its kind, the highest of what overlaps showing, shaded by the slope it faces and
 * lightened by its height; the pieces of the buildings are drawn as the tops of their meshes' bounds. -Box, in metres, draws
 * that part only; -Only, the kinds of surface to draw and Pieces for the buildings. North is up. Fails when the data cannot be loaded or the file cannot be written.
 */
UCLASS()
class UDreamCityPlanCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UDreamCityPlanCommandlet();

	virtual int32 Main(const FString& Params) override;
};
