// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityGrammarIR.h"
#include "DreamCityGrammarOutput.h"
#include "DreamCityKit.h"
#include "DreamCityLot.h"

struct FDreamCityExpandOptions
{
	/** The symbol the lot starts as; none means the grammar's own start symbol (Lot). */
	FName Start;

	/**
	 * The city's seed root, H(seed, city, Seed). Shared walls draw their randomness from H(seed, root, party) rather
	 * than from the owning building, so a wall looks the same whichever lot builds it -- and the lot does not carry
	 * that seed yet, so it comes in here.
	 */
	uint64 CitySeedRoot = 0;

	/** Fill FDreamCityGrammarInstance::Path and FDreamCityGrammarPolygon::Path. */
	bool bRecordPaths = false;

	/** Fill FDreamCityGrammarOutput::Scopes. */
	bool bRecordScopes = false;

	/** Expansion stops with an error after this many scopes. */
	int32 MaxScopes = 1 << 20;
};

namespace DreamCity::Grammar
{
	/**
	 * Expands one lot with one grammar and one kit.
	 *
	 * A pure function of its inputs: no shared state is read or written, so any number of lots may expand at once on
	 * any threads, and the same inputs give the same output to the bit. Randomness comes only from the scopes' own
	 * streams, seeded from the building's seed (or a shared wall's) and the scope path.
	 */
	DREAMCITYGRAMMAR_API FDreamCityGrammarOutput Expand(const FDreamCityLot& Lot, const FDreamCityGrammarIR& Grammar, const FDreamCityKit& Kit,
		const FDreamCityExpandOptions& Options = FDreamCityExpandOptions());

	/** The identity of a scope: H(Scope, root, path), root being the building or a shared wall. */
	DREAMCITYGRAMMAR_API FDreamCityId ScopeId(const FDreamCityId& Root, FStringView Path);

	/** The identity of the instance a terminal scope emits: H(Instance, scope). */
	DREAMCITYGRAMMAR_API FDreamCityId InstanceId(const FDreamCityId& Scope);
}
