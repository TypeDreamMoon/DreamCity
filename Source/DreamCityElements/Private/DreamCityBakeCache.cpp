// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityBakeCache.h"

void FDreamCityBakeCache::BeginBake()
{
	++Bake;
	LotsKept = 0;
	LotsMade = 0;
}

void FDreamCityBakeCache::EndBake()
{
	for (auto It = Lots.CreateIterator(); It; ++It)
	{
		if (It.Value().Bake != Bake)
		{
			It.RemoveCurrent();
		}
	}
}
