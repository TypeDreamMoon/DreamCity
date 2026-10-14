// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityProject.h"
#include "Serialization/MemoryWriter.h"

class FAutomationTestBase;

namespace DreamCityTests
{
	/** The disk, but one file with a piece of its text changed. */
	class FNudgedFile final : public IDreamCityTextFiles
	{
	public:
		FString File;
		FString From;
		FString To;

		virtual bool Read(const FString& Path, FString& OutText) const override;
	};

	/** The library city at Package compiled with the meshes' real bounds, one piece of its text changed when From is given. */
	FDreamCityCompiledCity CompileLibrary(FAutomationTestBase& Test, const TCHAR* Package, const FString& From = FString(), const FString& To = FString());

	/** Whether a mesh is there, as the editor asks. */
	bool LibraryMeshExists(const FString& Mesh);

	/** Structs as reflection writes them, one after another, into Writer: every field, in the order a bake keeps them. */
	template <typename T>
	void WriteStructs(FMemoryWriter& Writer, const TArray<T>& Items)
	{
		int32 Count = Items.Num();
		Writer << Count;
		for (T Item : Items)
		{
			T::StaticStruct()->SerializeBin(Writer, &Item);
		}
	}
}
