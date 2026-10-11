// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityCity.h"
#include "DreamCityDctCodes.h"
#include "DreamCityDiagnostic.h"

/** A spline as a city reads it: the GUID its identity comes from, and its points in centimetres. */
struct FDreamCityDctSpline
{
	FGuid Guid;
	TArray<FVector> Points;
	bool bClosed = false;

	/** What it was read from, for messages: the actor's path in the level; empty in a table. */
	FString Source;

	/** What it says of itself where it is read as a road. */
	FDreamCityRoadOverrides Road;
};

/** Where spline("...") and splines("...") read from: the level's spline assets in the editor, a table in tests. */
class IDreamCityDctSplines
{
public:
	virtual ~IDreamCityDctSplines() = default;

	/** Every spline at Path, in an order that does not change between reads; false if there is nothing there. */
	virtual bool Read(const FString& Path, TArray<FDreamCityDctSpline>& OutSplines) const = 0;

	/** The paint at Path, where it lies; false if there is none there. */
	virtual bool ReadPaint(const FString& Path, FDreamCityPaint& OutPaint) const
	{
		return false;
	}
};

/** A grammar package a .dct imports, as written, and where the import stands. */
struct FDreamCityDctImport
{
	FString Path;
	FDreamCitySourcePosition Position;
};

/** What compiling one .dct file gives: the city, and every diagnostic in source order. */
struct DREAMCITYCOMPILER_API FDreamCityDctResult
{
	FDreamCityDefinition City;
	TArray<FDreamCityDiagnostic> Diagnostics;

	/** The grammar packages the file imports. They are recorded, not resolved yet. */
	TArray<FDreamCityDctImport> Imports;

	bool HasErrors() const;
};

namespace DreamCity::Dct
{
	/**
	 * Compiles .dct source text: lexing and parsing (DCT1xxx), then names, dimensions and the rest of the meaning
	 * (DCT2xxx), and the splines it names (DCT8xxx), read from Splines. The city is returned even when it has
	 * errors, so tools can show what was understood; do not build a city from a result with errors.
	 */
	DREAMCITYCOMPILER_API FDreamCityDctResult Compile(FStringView Source, const IDreamCityDctSplines* Splines = nullptr);

	/**
	 * The source GUID of a road drawn in the text, as line(...) or circle(...) are: it has no spline to carry one, so
	 * it is the 128-bit XXH3 of the name it is declared under. Renaming it is a new identity, as renaming any named
	 * declaration is.
	 */
	DREAMCITYCOMPILER_API FGuid InlineGuid(FStringView Name);
}
