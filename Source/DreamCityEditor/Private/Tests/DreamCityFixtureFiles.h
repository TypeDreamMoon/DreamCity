// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"

namespace DreamCityEditorTests
{
	/**
	 * A test's own fixture directory deleted, with all in it. A file just saved there is read a moment by whatever watches the
	 * disk -- the asset registry, a virus scanner -- and Windows lets none delete it then (a sharing violation): tried again
	 * for two seconds. True once it is gone.
	 */
	inline bool DeleteFixtureDirectory(const FString& Directory)
	{
		IFileManager& Files = IFileManager::Get();
		for (int32 Try = 0; Try < 40; ++Try)
		{
			if (!Files.DirectoryExists(*Directory) || Files.DeleteDirectory(*Directory, /*RequireExists*/ false, /*Tree*/ true))
			{
				return true;
			}
			FPlatformProcess::Sleep(0.05f);
		}
		return false;
	}
}
