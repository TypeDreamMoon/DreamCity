// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "DreamCityAdAtlasCommandlet.generated.h"

/**
 * Brings an atlas of advertisements' pictures into a project (City.md, Adverts; Tools/Ads):
 *
 *   UnrealEditor-Cmd <project> -run=DreamCityAdAtlas -Png=<file> -Package=/Game/Ads/T_Ads_Town -Columns=8 -Rows=4 -Pad=8
 *
 * imports the picture as the texture Package -- sRGB, compressed as the engine compresses a colour texture, of the world's
 * texture group -- and makes beside it the materials its adverts table's pictures are drawn in (DreamCity::Adverts::MaterialOf):
 * MI_<its name less T_>_Paper, _Back and _Front, of the library's MI_AdPaper, MI_AdBack and MI_AdFront, each reading the
 * atlas as Columns by Rows cells Pad texels in from their edges. What is there already is replaced. Fails where the picture
 * cannot be read, is not square, or anything cannot be saved.
 */
UCLASS()
class UDreamCityAdAtlasCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UDreamCityAdAtlasCommandlet();

	virtual int32 Main(const FString& Params) override;
};
