// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityDckPatch.h"

// Renaming a kit's slot everywhere it is named: in its .dck -- the slot, and the kit's categories that list it -- and in
// every .dcg whose grammars and profiles are built from the kit, at each Kit.<Slot>. Each name is found through the
// parsers' source positions and replaced where it stands, so every other character of every file is kept as it was.

/** A source file as a tool read it. */
struct FDreamCitySourceFile
{
	/** As the tool names it; passed through. */
	FString Path;
	FString Text;
};

/** One file a rename changes: its text after the rename, and where the old name stands in its text before it. */
struct FDreamCityRenamedFile
{
	FString Path;
	FString Text;
	TArray<FDreamCityTextSpan> Names;
};

/** What renaming a slot everywhere changes, or why it cannot be renamed. */
struct DREAMCITYCOMPILER_API FDreamCitySlotRename
{
	/** The .dck first, then each grammar file that names the slot, in the order they were given. Empty when the name
	 *  does not change. */
	TArray<FDreamCityRenamedFile> Files;

	/** Empty when the rename can be made. */
	FString Error;

	bool Succeeded() const;

	/** How many names change, in all the files. */
	int32 Count() const;
};

namespace DreamCity::Dcg
{
	/**
	 * Where the grammars and profiles of .dcg text that are built from Kit -- their header's Kit names it -- refer to
	 * its slot Slot: the slot's name after each Kit., in source order, compared without case as the compiler compares
	 * slots. Empty when the text does not lex and parse; OutProblems, when given, says why.
	 */
	DREAMCITYCOMPILER_API TArray<FDreamCityTextSpan> FindSlotReferences(FStringView Source, FStringView Kit, FStringView Slot,
		TArray<FDreamCityDiagnostic>* OutProblems = nullptr);
}

namespace DreamCity::Dck
{
	/**
	 * Renames Kit's slot Slot to NewName in its .dck, as RenameSlot does, and at every Kit.<Slot> of the grammar files
	 * given that are built from the kit; a file that does not name it is not among what changes. Refused, changing
	 * nothing, when the .dck refuses it; when a grammar built from the kit already names Kit.<NewName>, which would then
	 * mean the renamed slot; and when a grammar file that names the kit does not parse, so its references cannot be
	 * found.
	 */
	DREAMCITYCOMPILER_API FDreamCitySlotRename RenameSlotEverywhere(const FDreamCitySourceFile& KitFile, FStringView Kit, FStringView Slot, FStringView NewName,
		TConstArrayView<FDreamCitySourceFile> Grammars);
}
