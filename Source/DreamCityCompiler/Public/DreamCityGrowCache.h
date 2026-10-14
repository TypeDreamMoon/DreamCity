// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityGrammarOutput.h"
#include "DreamCityId.h"

/**
 * What growing a city's buildings again can take from the builds before, so a city built again and again -- while a
 * spline is dragged -- runs its grammars only on the lots whose growing reads something new. Each lot's building is kept
 * under a fingerprint of everything growing it reads -- the lot, its grammar and that grammar's kit, as they are, and
 * how it is grown -- so a lot as it was comes out as it did, to the bit, without its grammar being run; and under the
 * identity of the lot, so a change replaces what it changes and the rest stays where it is. Whatever a build does not use
 * is forgotten when it ends.
 */
struct DREAMCITYCOMPILER_API FDreamCityGrowCache
{
	/** Begins a build: EndBuild then forgets every lot it did not use, and the counts start again. */
	void BeginBuild();
	void EndBuild();

	/** Of the lots the build since BeginBuild grew, how many it took from the cache, and how many it ran a grammar on. */
	int32 Kept = 0;
	int32 Grown = 0;

	struct FEntry
	{
		uint64 Fingerprint = 0;
		FDreamCityGrammarOutput Building;
		uint32 Build = 0;
	};

	/** By the lot's identity. */
	TMap<FDreamCityId, FEntry> Lots;

	uint32 Build = 0;
};
