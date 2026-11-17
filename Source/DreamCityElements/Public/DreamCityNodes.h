// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityGrammarVM.h"

struct FDreamCityLayout;

/**
 * What a profile reads as near.<what> (IDreamCityNodes): how far a place is from the city's ways out of its buildings, its
 * crossings, its stops, its junctions and its stations' ways down, all made before its streets are dressed. Built once for
 * a city; read from any thread.
 */
class DREAMCITYELEMENTS_API FDreamCityNodes final : public IDreamCityNodes
{
public:
	FDreamCityNodes(const FDreamCityLayout& Layout, bool bKeepRight);

	virtual double Near(EDreamCityNear What, const FVector& Point, int32 Layer) const override;

	bool IsEmpty() const;

private:
	/** One thing near which a place is measured: a line or a ring, on a layer. */
	struct FThing
	{
		TArray<FVector2D> Points;
		bool bRing = false;
		int32 Layer = 0;
		FBox2D Box = FBox2D(ForceInit);
	};

	struct FKind
	{
		TArray<FThing> Things;
		TMap<FIntPoint, TArray<int32>> Squares;
	};

	void Add(EDreamCityNear What, TArray<FVector2D> Points, bool bRing, int32 Layer);

	FKind Kinds[static_cast<int32>(EDreamCityNear::Station) + 1];
};
