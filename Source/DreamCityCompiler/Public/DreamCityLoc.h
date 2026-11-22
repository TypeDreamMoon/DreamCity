// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

struct FDreamCityCompiledCity;
struct FDreamCityGrammarIR;

// What a city writes for a localization to take up (City.md, Localization): each brands table's brands' words and each adverts
// table's ads' texts, a file's in an extraction list of its own beside the project's other sources -- the list DreamLoc reads
// (its design, 7.1, Extraction lists) -- by keys that stand whatever else of the file changes. Only taken up: the words a city
// is baked with are its sources' own.

namespace DreamCity::Loc
{
	/** One string a localization translates: its key, its text as the file writes it, where it stands in the file, what it is,
	 *  and what a translator is told of it. */
	struct FEntry
	{
		FString Key;
		FString Source;
		FString At;
		FString Kind;
		TArray<TPair<FString, FString>> Context;
	};

	/**
	 * The strings of Tables -- the tables of one file -- in order: of a names table, each stem, "names.<table>.stem.<stem>", of the
	 * kind street-stem, each class's format, "names.<table>.format.<class>", and its doors' address and shared number,
	 * "names.<table>.number" and ".sub", of the kind street-format, and how its stops and stations are called,
	 * "names.<table>.stop.cross", ".stop.along" and ".stop.station", of the kind place-format, each with what it fills -- a street
	 * named from the table is its parts, translated each, never a name whole; each brand of a brands table,
	 * "brand.<table>.<brand>", its Word, of the kind brand; each text of each ad of an adverts table that writes lines of its own,
	 * "<table>.<ad's key>.<text>" (DreamCity::Adverts::KeyOf), its lines one string apart at each "\n", of the kind ad, with its
	 * brand, its picture's shape, its box and whether it is upright.
	 */
	DREAMCITYCOMPILER_API TArray<FEntry> EntriesOf(TConstArrayView<const FDreamCityGrammarIR*> Tables);

	/** The extraction list of a file of Entries as DreamLoc reads it: its source's path under its root, its namespace
	 *  "DCity/<file's base name>", and "root": "Plugin.DreamCity" for the plugin's own. */
	DREAMCITYCOMPILER_API FString ListOf(const FString& Source, bool bPlugin, TConstArrayView<FEntry> Entries);

	/**
	 * Writes the extraction list of SourceFile -- a .dcg on disk under the project's DCity or the plugin's Library -- of Tables,
	 * its tables, into Intermediate/DLoc/extract/DreamCity/<its path under the project or the plugin>.json of the one it is
	 * under, unless the file there says the same -- bOutWritten says whether it wrote. False where the source is under
	 * neither, or it could not be written; no list for a file of no strings.
	 */
	DREAMCITYCOMPILER_API bool WriteList(const FString& SourceFile, TConstArrayView<const FDreamCityGrammarIR*> Tables, bool* bOutWritten = nullptr);

	/** Writes the list of each file a compiled city imported that holds a brands, adverts or names table; how many it wrote
	 *  anew. */
	DREAMCITYCOMPILER_API int32 WriteLists(const FDreamCityCompiledCity& City);
}
