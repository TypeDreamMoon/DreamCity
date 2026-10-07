// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityFit.h"
#include "DreamCityKit.h"

/** A fit string of a kit's slots fitted into a width, as the kit editor previews it. */
struct FDreamCityKitFit
{
	FDreamCityFitString Pattern;
	FDreamCityFitResult Result;

	/** Per symbol of Pattern: the size it was fitted with, cm. */
	TArray<double> Sizes;

	/** Why nothing was fitted: the string does not parse, or names what the kit does not have. Empty otherwise. */
	FString Error;
};

namespace DreamCity::Dck
{
	/**
	 * Fits a string of the kit's slots into Width with the grammar's own fitter, as a split along a face would: a symbol
	 * is a slot, measured along the face (its Size.X), or a category, measured by its first slot. Scalable names the
	 * symbols that absorb what is left; choices draw from Seed.
	 */
	DREAMCITYCOMPILER_API FDreamCityKitFit FitKit(const FDreamCityKit& Kit, FStringView Fit, double Width, EDreamCityFitMode Mode,
		TConstArrayView<FName> Scalable = TConstArrayView<FName>(), uint64 Seed = 0);
}
