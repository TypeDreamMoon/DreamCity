// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"

class UInstancedStaticMeshComponent;
struct FDreamCityInstanceGroup;
struct FDreamCityInteractionData;

namespace DreamCity::Drawn
{
	/** The pieces of a city that move -- its items that react, are carried or are doors -- by identity. */
	DREAMCITYELEMENTS_API TSet<FDreamCityId> MovingPieces(const FDreamCityInteractionData& Data);

	/** Group's pieces Moving holds, apart from the rest, each with what it has: OutStill and OutMoving keep Group's mesh,
	 *  materials and the rest, and the pieces of each in the order Group has them. False, and both empty, where it has none of
	 *  them: Group is drawn as it is. */
	DREAMCITYELEMENTS_API bool SplitMoving(const FDreamCityInstanceGroup& Group, const TSet<FDreamCityId>& Moving, FDreamCityInstanceGroup& OutStill,
		FDreamCityInstanceGroup& OutMoving);

	/** Groups, each that has pieces that move split in two as SplitMoving splits it, the still first and none left empty:
	 *  appended to Out, and whether each is of pieces that move to OutMoves. */
	DREAMCITYELEMENTS_API void SplitAllMoving(TConstArrayView<FDreamCityInstanceGroup> Groups, const TSet<FDreamCityId>& Moving, TArray<FDreamCityInstanceGroup>& Out,
		TArray<bool>& OutMoves);

	/** What an instanced mesh of pieces that move is drawn with, before it registers: movable, as they are hidden and drawn
	 *  elsewhere as they move; no part of the navigation, which they would only leave holes in; and told what hits them, as
	 *  what makes a body of a piece hit unawares. */
	DREAMCITYELEMENTS_API void ApplyMoving(UInstancedStaticMeshComponent& Component);
}
