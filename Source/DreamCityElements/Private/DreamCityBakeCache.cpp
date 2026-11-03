// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityBakeCache.h"

void FDreamCityBakeCache::BeginBake()
{
	++Bake;
	LotsKept = 0;
	LotsMade = 0;
	JunctionsKept = 0;
	JunctionsMade = 0;
	LandsKept = 0;
	LandsMade = 0;
	PaintKept = 0;
	PaintMade = 0;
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
	for (auto It = Junctions.CreateIterator(); It; ++It)
	{
		if (It.Value().Bake != Bake)
		{
			It.RemoveCurrent();
		}
	}
	for (auto It = Lands.CreateIterator(); It; ++It)
	{
		if (It.Value().Bake != Bake)
		{
			It.RemoveCurrent();
		}
	}
	for (auto It = Paint.CreateIterator(); It; ++It)
	{
		if (It.Value().Bake != Bake)
		{
			It.RemoveCurrent();
		}
	}
}
