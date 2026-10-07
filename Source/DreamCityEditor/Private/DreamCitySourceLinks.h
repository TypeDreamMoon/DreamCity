// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

// Where a city's text is read and written: opening a source at the line a diagnostic or a slot names, in VS Code
// where it is there to open it.
namespace DreamCityEditor
{
	/**
	 * Opens File at Line and Column (1-based; 0 for none) in VS Code -- its command line on the PATH, or where its
	 * installer puts it -- or, without it, in whatever the system opens the file's type with. False when the file is
	 * not there or nothing would open it.
	 */
	bool OpenSource(const FString& File, int32 Line = 0, int32 Column = 0);

	/** VS Code's command line (code.cmd on Windows), or empty when it cannot be found. */
	FString FindVSCode();
}
