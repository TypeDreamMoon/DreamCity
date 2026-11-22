// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityDckCodes.h"
#include "DreamCityDiagnostic.h"
#include "DreamCityKit.h"

/** Where Size = auto and Pivot = auto read a mesh's bounds from, and where a slot's materials are looked for: the loaded
 *  assets in the editor, a table in tests. */
class IDreamCityDckMeshes
{
public:
	virtual ~IDreamCityDckMeshes() = default;

	/** The mesh's bounds in its own axes, cm; false if there is no mesh at Path. */
	virtual bool Bounds(const FString& Path, FBox& OutBounds) const = 0;

	/** Whether there is a material at Path; true where nothing can tell. */
	virtual bool MaterialExists(const FString& Path) const
	{
		return true;
	}

	/** How the mesh's texture lies across what of it faces up in a slot's axes -- the mesh turned by Turn, its origin
	 *  at Pivot -- as FDreamCityKitSlot::TopU, TopV and TopOrigin say; false where it cannot be read or is no plane. */
	virtual bool TopTexture(const FString& Path, const FQuat& Turn, const FVector& Pivot, FVector2D& OutU, FVector2D& OutV, FVector2D& OutOrigin) const
	{
		return false;
	}

	/** The box of the mesh's glass in a slot's axes -- the mesh turned by Turn, its origin at Pivot -- of its sections whose
	 *  material slot or material is called glass, or is translucent (FDreamCityKitSlot::GlassMin); false where it has none or
	 *  it cannot be read. */
	virtual bool GlassBox(const FString& Path, const FQuat& Turn, const FVector& Pivot, FBox& OutBox) const
	{
		return false;
	}

	/** Whether there is an asset of any kind at Path -- a geometry collection a piece breaks into; true where nothing can tell. */
	virtual bool AssetExists(const FString& Path) const
	{
		return true;
	}
};

/** What compiling one .dck file gives: its kits, and every diagnostic in source order. */
struct DREAMCITYCOMPILER_API FDreamCityDckResult
{
	TArray<FDreamCityKit> Kits;
	TArray<FDreamCityDiagnostic> Diagnostics;

	bool HasErrors() const;
	const FDreamCityKit* Find(FStringView Kit) const;
};

namespace DreamCity::Dck
{
	/**
	 * Compiles .dck source text: lexing and parsing (DCK1xxx), then the slots and categories (DCK2xxx), and the meshes'
	 * bounds Size = auto and Pivot = auto read (DCK8xxx). A kit's name is the package it is written as, the string a
	 * grammar's Kit names it by.
	 */
	DREAMCITYCOMPILER_API FDreamCityDckResult Compile(FStringView Source, const IDreamCityDckMeshes* Meshes = nullptr);
}
