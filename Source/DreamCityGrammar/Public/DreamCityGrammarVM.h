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

	/** Fill FDreamCityGrammarInstance::Path and FDreamCityGrammarPolygon::Path. */
	bool bRecordPaths = false;

	/** Fill FDreamCityGrammarOutput::Scopes. */
	bool bRecordScopes = false;

	/** Past this many scopes, or this many kit pieces, expansion stops with an error and the lot is left empty: a
	 *  grammar that runs away on a lot it was not written for builds nothing rather than millions of pieces. */
	int32 MaxScopes = 1 << 20;
	int32 MaxInstances = 1 << 18;
};

/** What a street profile reads of the road it dresses, as road.<name>: centimetres for lengths. */
namespace DreamCity::RoadValues
{
	/** The carriageway, kerb to kerb. */
	inline const FName Width = TEXT("width");

	/** Kerb to street line on each side. */
	inline const FName Sidewalk = TEXT("sidewalk");

	/** Lanes in all, and those travelling towards the road's end node and towards its start. */
	inline const FName Lanes = TEXT("lanes");
	inline const FName Forward = TEXT("forward");
	inline const FName Backward = TEXT("backward");

	/** The raised strip between the two directions; 0 for a painted line. */
	inline const FName Median = TEXT("median");

	/** The piece of road dressed, along its centreline. */
	inline const FName Length = TEXT("length");

	/** 0 on the ground, above it for raised roads, below for sunken ones. */
	inline const FName Layer = TEXT("layer");
}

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
