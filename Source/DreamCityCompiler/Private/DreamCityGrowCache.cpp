// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityGrowCache.h"

void FDreamCityGrowCache::BeginBuild()
{
	++Build;
	Kept = 0;
	Grown = 0;
}

void FDreamCityGrowCache::EndBuild()
{
	for (auto It = Lots.CreateIterator(); It; ++It)
	{
		if (It.Value().Build != Build)
		{
			It.RemoveCurrent();
		}
	}
}
