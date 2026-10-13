// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityFit.h"
#include "DreamCityGrammarIR.h"
#include "DreamCityGrammarOutput.h"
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

/** A fitted row's pieces as a face holds them, as the kit editor shows them with their meshes. */
struct FDreamCityKitRow
{
	/** How tall the face is, cm. */
	double Height = 0;

	/**
	 * Per piece of the fit, in order: the slot placed -- a category's drawn by weight -- with its mesh, and where the
	 * mesh's origin goes and how it is scaled, in the face's axes: X along it from where the row starts, Y up, Z out.
	 */
	TArray<FDreamCityGrammarInstance> Pieces;
};

namespace DreamCity::Dck
{
	/**
	 * Fits a string of the kit's slots into Width with the grammar's own fitter, as a split along a face would: a symbol
	 * is a slot, measured along the face (its Size.X), or a category, measured by its first slot. Scalable names the
	 * symbols that absorb what is left, as do the slots the kit marks Scalable; choices draw from Seed.
	 */
	DREAMCITYCOMPILER_API FDreamCityKitFit FitKit(const FDreamCityKit& Kit, FStringView Fit, double Width, EDreamCityFitMode Mode,
		TConstArrayView<FName> Scalable = TConstArrayView<FName>(), uint64 Seed = 0);

	/**
	 * Places a fitted row's pieces in a face Height tall as mesh(Kit.<Symbol>, Fit = MeshFit) places each in its cell --
	 * Stretch, None or Center -- through the grammar's own placing, DreamCity::Grammar::PlaceInBox. A category draws one
	 * of its slots by weight, each piece from a stream of its own under Seed, as each cell of a split draws from its own.
	 * A Height of 0 is the tallest piece's.
	 */
	DREAMCITYCOMPILER_API FDreamCityKitRow PlaceKitRow(const FDreamCityKit& Kit, const FDreamCityKitFit& Fitted, double Height = 0,
		EDreamCityMeshFit MeshFit = EDreamCityMeshFit::Stretch, uint64 Seed = 0);
}
