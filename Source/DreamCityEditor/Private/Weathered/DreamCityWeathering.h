// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class UMaterial;
class UMaterialFunction;
class UMaterialInterface;
class UMaterialInstanceConstant;

/**
 * Another pack's materials made to take the city's season and weather (Environment.md, Any mesh in the weather): copies of
 * them, the originals left as they are, each root material's copy with the library's functions between what it had and its
 * outputs -- MF_DreamCityWeather, and before it MF_DreamCitySeason for a ground or a plant -- each instance's copy the child of
 * its parent's copy, its parameters as they were. A mesh's materials hooked up so, slot by slot: a slot of leaves following the
 * season as a plant does, every other as an upright piece takes the weather -- as wet as its normal faces the sky, snow on what
 * faces up, no fallen leaves -- and the mesh's slots given the copies. The DreamCityWeathered commandlet and the content
 * browser's Dream City > Hook Up Season and Weather do it.
 */
namespace DreamCity::Weathering
{
	/** Where the copies go unless said, and the plant whose season a plant's leaves take unless said. */
	inline constexpr const TCHAR* DefaultOut = TEXT("/Game/DreamCity/Weathered");
	inline constexpr const TCHAR* DefaultLook = TEXT("/DreamCity/Kits/Materials/MI_Leaves");

	/** The name of the parameter a prop's copy takes how much of the weather it takes by, 1 unless set: the weather's input of
	 *  the same name. */
	inline const FName WeatheredParameter(TEXT("Weathered"));

	/** What a copy is: taking the weather alone, as a kit's mesh does; a ground's, fallen leaves gathering on it from the season
	 *  before the weather; a plant's, its colour and leaves following the season, named _Seasoned; or a prop's, the weather
	 *  alone and how much of it a parameter of its own, Weathered. */
	enum class ECopy : uint8
	{
		Weathered,
		Ground,
		Plant,
		Prop,
	};

	/**
	 * Makes copies, each once: a material's copy for a kind of copy is made the first time it is asked for, and given back
	 * every time after. Each package it makes goes in Out, a fresh one where one was saved before, and is kept to be saved.
	 */
	class FWeatherer
	{
	public:
		explicit FWeatherer(const FString& InOut);

		/** Loads the library's functions; false, said in the log, where they do not load: the plugin's content older than the
		 *  code. bSeason: the season's too. */
		bool LoadFunctions(bool bSeason);

		/** Material's copy of that kind -- its root's, and each instance's the child of its parent's copy -- or null, said in
		 *  the log, where it cannot be made: a root drawn by material attributes, a material neither a material nor an
		 *  instance constant. */
		UMaterialInterface* Copy(UMaterialInterface* Material, ECopy Kind);

		/** A fresh package at Out/Name for a new object of that name, whatever was saved there before put aside. */
		UPackage* PackageFor(const FString& Name);

		/** Keeps an object made outside Copy to be saved with the copies. */
		void Keep(UObject& Object);

		/** Saves every package made, and those Others hold; false where one did not save. */
		bool Save(TConstArrayView<UObject*> Others = {});

		const TArray<UObject*>& Made() const { return Written; }
		bool Failed() const { return bFailed; }

	private:
		FString Out;
		UMaterialFunction* Weather = nullptr;
		UMaterialFunction* Season = nullptr;
		UMaterialFunction* Bend = nullptr;
		TMap<FString, UMaterialInterface*> Copies;
		TArray<UObject*> Written;
		bool bFailed = false;

		UMaterial* CopyRoot(UMaterial& Root, ECopy Kind);
	};

	/** A material's chain: the material itself, its parent, and so on to its root material, last. */
	TArray<UMaterialInterface*> ChainOf(UMaterialInterface* Material);

	/** Whether a material already takes the weather: its root, or a function it calls, calls the library's weather or nature
	 *  functions -- the library's masters do, and so does a copy made before. */
	bool TakesWeather(const UMaterialInterface* Material);

	/** Whether a slot is a plant's leaves: its name ends with Leaves, whatever its case (a kit's <Kit>_Leaves), or is one of
	 *  LeafSlots, or its material's root is shaded as two-sided foliage. */
	bool IsLeafSlot(FName Slot, const UMaterialInterface* Material, TConstArrayView<FName> LeafSlots);

	/** How a mesh's materials are hooked up (HookUp). */
	struct FPropOptions
	{
		FString Out = DefaultOut;
		TArray<FName> LeafSlots;
		FString Look = DefaultLook;
		/** Leave the meshes as they are: only make the copies, and say each mesh's slots for a kit's Materials. */
		bool bCopies = false;
		/** Say how each slot would be hooked up, and write nothing. */
		bool bDryRun = false;
		/** Save what was made and changed. */
		bool bSave = true;
		/** Where a mesh may be: the project's content; never the engine's or a plugin's. */
		TArray<FString> Roots = { TEXT("/Game/") };
	};

	/** What HookUp did: a line for each mesh and slot, the meshes changed, and whether anything failed. */
	struct FPropResult
	{
		TArray<FString> Lines;
		TArray<UObject*> Changed;
		int32 Meshes = 0;
		int32 Skipped = 0;
		bool bFailed = false;
	};

	/**
	 * Hooks every slot of each mesh -- a static or skeletal mesh -- up to the season and the weather: a leaf slot's material
	 * copied as a plant's (ECopy::Plant), the season's parameters as Look has them; any other slot's as a prop's (ECopy::Prop);
	 * a slot whose material already takes the weather, or has none, left as it is. Then, unless bCopies or bDryRun, each mesh's
	 * slots given the copies. A mesh outside Roots is left alone, and said so. Run again over meshes it hooked up, it makes
	 * nothing: their slots take the weather already.
	 */
	FPropResult HookUp(TConstArrayView<UObject*> Meshes, const FPropOptions& Options);

	/** Every static and skeletal mesh in a folder of content and the folders in it. */
	TArray<UObject*> MeshesIn(const FString& Folder);
}

namespace DreamCityEditor
{
	/** The content browser's Dream City > Hook Up Season and Weather, on a folder or on meshes. */
	void RegisterWeatheredMenu();
	void UnregisterWeatheredMenu();
}
