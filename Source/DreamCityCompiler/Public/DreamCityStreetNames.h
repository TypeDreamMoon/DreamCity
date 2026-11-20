// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

struct FDreamCityCompiledCity;
struct FDreamCityDiagnostic;
struct FDreamCityLayout;

// A city's streets named (City.md, Streets and names), once its layout is built. A name the city writes comes first: its
// streets block's, then a road drawn by hand's Title. The rest are drawn from the names table of the district a street fronts
// most along, else the city's: in the order of their identities, each the first stem of the table, tried in an order its own
// identity draws, that names no street before it the same; past every stem, the first again with a sequence number. A street
// whose format names the street it branches off ({parent}, {n}) is named once that one is. Names are values: none is part of
// an identity, and naming changes nothing of the layout but the names.

namespace DreamCity::StreetNames
{
	/** Names Layout's streets (FDreamCityNamedStreet::Name) as City says; what is wrong is said into OutDiagnostics. */
	DREAMCITYCOMPILER_API void Name(const FDreamCityCompiledCity& City, FDreamCityLayout& Layout, TArray<FDreamCityDiagnostic>& OutDiagnostics);

	/** A format filled: {stem}, {parent} and {n} as given, {seq} the sequence number where it is more than 0 and nothing where
	 *  it is 0; a sequence number a format has no {seq} for follows the name. */
	DREAMCITYCOMPILER_API FString Fill(const FString& Format, const FString& Stem, const FString& Parent, int32 Number, int32 Seq);
}
