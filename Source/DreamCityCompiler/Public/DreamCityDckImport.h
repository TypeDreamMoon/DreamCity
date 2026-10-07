// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

// Starting a kit from meshes: a slot per mesh, named after it, its box and pivot left to the mesh's bounds. The names
// are guesses, and every slot written says so, to be read and renamed in the kit editor.

namespace DreamCity::Dck
{
	/**
	 * A slot's name guessed from a mesh's: the asset's name ("/Game/Kit/SM_Wall_Door_01.SM_Wall_Door_01" or
	 * "SM_Wall_Door_01") without its SM_ prefix and its trailing LOD and number parts, in PascalCase: "WallDoor". A name
	 * that would start with a digit starts with "Slot"; "Slot" when nothing is left.
	 */
	DREAMCITYCOMPILER_API FString GuessSlotName(FStringView Mesh);

	/** GuessSlotName for each mesh, in order; a name taken already, or given before, gets 2, 3, ...: "Window", "Window2". */
	DREAMCITYCOMPILER_API TArray<FString> GuessSlotNames(TConstArrayView<FString> Meshes, TConstArrayView<FString> Taken = TConstArrayView<FString>());

	/**
	 * A new .dck file holding one kit with a slot per mesh -- Mesh = its path; Size = auto; Pivot = auto; -- each under a
	 * "/// guessed" doc comment, braces aligned, every line ending in LineBreak. From says where the meshes came from.
	 */
	DREAMCITYCOMPILER_API FString WriteImportedKit(FStringView Kit, TConstArrayView<FString> Meshes, FStringView From, FStringView LineBreak = TEXT("\r\n"));
}
