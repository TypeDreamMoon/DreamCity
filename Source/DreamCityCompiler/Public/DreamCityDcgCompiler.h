// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityGrammarCodes.h"
#include "DreamCityGrammarIR.h"

struct FDreamCityKit;

/**
 * A preset a .dcg holds (City.md, Presets): what a city says of itself -- its properties, fields, classes' properties, surfaces --
 * and the palettes and colours of the kits it draws with, written as a city writes them, for a city to take with Preset = Name.
 */
struct FDreamCityPresetSource
{
	FName Name;

	/** Its statements, as written between its braces. */
	FString Text;

	/** The file it is in, and the line and column its text starts at there. */
	FString File;
	int32 Line = 0;
	int32 Column = 0;
};

/** What compiling one .dcg file gives: every grammar in it, and every diagnostic in source order of discovery. */
struct DREAMCITYCOMPILER_API FDreamCityDcgResult
{
	TArray<FDreamCityGrammarIR> Grammars;

	/** Its presets, by names of their own: a preset is only ever named by a city's Preset = Name, so a grammar, a profile or
	 *  a table may be called as one is. */
	TArray<FDreamCityPresetSource> Presets;

	TArray<FDreamCityDiagnostic> Diagnostics;
	/** The packages the file imports, as written. They are recorded, not resolved yet. */
	TArray<FString> Imports;

	/** By grammar: where the file declares it, and where its header names its Kit. For a compile that reads the file
	 *  with others, to say a problem with either there. */
	TMap<FName, FDreamCitySourcePosition> GrammarPositions;
	TMap<FName, FDreamCitySourcePosition> KitPositions;

	/** By preset: where the file declares it. */
	TMap<FName, FDreamCitySourcePosition> PresetPositions;

	bool HasErrors() const;
	const FDreamCityGrammarIR* Find(FName Grammar) const;
};

namespace DreamCity::Dcg
{
	/**
	 * Compiles .dcg source text: lexing and parsing (DCG1xxx), then names, dimensions, sizes and the rest of the
	 * meaning (DCG2xxx). A grammar is returned even when it has errors, so tools can show what was understood; do not
	 * expand a grammar from a result with errors.
	 *
	 * Kit references (Kit.<Slot>, mesh(Kit.<Slot>), Size = auto) are resolved when a lot is expanded, against the kit
	 * given then, so one compiled grammar works with any kit that has its slots. Pass a kit here to have the slots
	 * checked now as well.
	 */
	DREAMCITYCOMPILER_API FDreamCityDcgResult Compile(FStringView Source, const FString& FileName = FString(), const FDreamCityKit* Kit = nullptr);
}
