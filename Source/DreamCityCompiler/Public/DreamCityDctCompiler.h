// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityCity.h"
#include "DreamCityDcgCompiler.h"
#include "DreamCityDctCodes.h"
#include "DreamCityDiagnostic.h"
#include "DreamCityKit.h"

/** A spline as a city reads it: the GUID its identity comes from, and its points in centimetres. */
struct FDreamCityDctSpline
{
	FGuid Guid;
	TArray<FVector> Points;
	bool bClosed = false;

	/** What it was read from, for messages and the names a city gives what it draws: the actor's outliner folder and
	 *  label, as a .dct names it -- the same in a copy of the map; empty in a table. */
	FString Source;

	/** The actor it was read from, by its object path: what tells two actors that share an identity apart, never shown;
	 *  empty in a table. */
	FString Actor;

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

/** Of a city's text with a preset written into it (DreamCity::Dct::WithPreset), a statement of the preset's: the line it starts
 *  at there, the line it starts at in the preset's file, and how many it takes. */
struct FDreamCityPresetSpan
{
	int32 Line = 0;
	int32 PresetLine = 0;
	int32 Lines = 1;
};

namespace DreamCity::Dct
{
	/**
	 * The city's text with Preset written into it where the city says none of it (City.md, Presets): before the city's closing
	 * brace, each of the preset's properties the city does not give, each field it does not declare, and its surfaces where
	 * the city has none; into each of the city's classes, and its surfaces, each property of the preset's of that name the city's
	 * does not give, on the line it closes on. A class the city does not have takes nothing; a kit's palettes and colours are not
	 * the city's text (PresetKits). So a city that takes a preset is the city that writes what it takes by hand. Spans says
	 * where each statement written in came from, for what is said of it.
	 */
	DREAMCITYCOMPILER_API FString WithPreset(FStringView City, const FDreamCityPresetSource& Preset, TArray<FDreamCityPresetSpan>& OutSpans);

	/** The palettes and colours Preset gives the kits it names, kit "@a/k" { palette ...; color ...; }, each as a kit of that
	 *  name: what is said of them at the preset's lines. */
	DREAMCITYCOMPILER_API TArray<FDreamCityKit> PresetKits(const FDreamCityPresetSource& Preset, TArray<FDreamCityDiagnostic>& OutDiagnostics);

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
