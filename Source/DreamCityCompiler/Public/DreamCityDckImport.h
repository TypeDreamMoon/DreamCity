// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

// Starting a kit from meshes: a slot per mesh, named after it, its box and pivot left to the mesh's bounds. The names
// are guesses, and every slot written says so, to be read and renamed in the kit editor. Import rules guess more of a
// slot from its mesh's name -- the category it goes in, whether it tiles, the tags it carries, the mirror image it pairs
// with -- and each guess is said above the slot too.

/** What a kit imported from meshes guesses of each slot from its mesh's name (Kits.md, Importing a kit). */
struct DREAMCITYCOMPILER_API FDreamCityKitImportRules
{
	/** A pattern, matched against a mesh's name without its SM_ prefix, ignoring case. */
	struct FRule
	{
		FString Name;
		FString Pattern;
	};

	/** In order: a slot goes in the first category whose pattern its mesh's name matches. */
	TArray<FRule> Categories;

	/** A slot whose mesh's name matches one of these is Tileable. */
	TArray<FString> Tileable;

	/** Each tag a slot carries where its mesh's name matches the pattern. */
	TArray<FRule> Tags;

	/** Two meshes whose names differ only in a last part Left and Right -- "_L" and "_R" -- are mirror images: both slots
	 *  Mirrorable, each tagged with the other's name, as "pair:DoorR". */
	TArray<TPair<FString, FString>> Pairs;

	/** In order: a slot whose mesh's name matches is used as the first rule it matches says -- its Name a point's kind, Seat,
	 *  Lean, Lie, Use, Stand -- a point of that kind guessed where its mesh says (FDreamCityKitImportShape). */
	TArray<FRule> Points;
};

/** What a mesh measures of itself, for a point guessed on it: its slot's box, cm, in the slot's axes, and how high over its
 *  foot what faces up at the middle of it stands -- a seat, a ledge's top -- cm; 0 where nothing faces up there. */
struct FDreamCityKitImportShape
{
	FVector Size = FVector::ZeroVector;
	double Rest = 0.0;
};

/** One kit a preset writes: its package and its text. */
struct FDreamCityImportedKit
{
	FString Kit;
	FString Text;
	int32 Slots = 0;
};

namespace DreamCity::Dck
{
	/**
	 * Import rules read from an .ini's text: [Categories] Name = pattern, in order; [Tileable] Name = pattern; [Tags]
	 * tag = pattern; [Pairs] Name = Left, Right (the last parts of two names, such as L, R). Lines starting with ; are
	 * comments. A line that is none of these, or a section of another name, is said in OutProblems.
	 */
	DREAMCITYCOMPILER_API FDreamCityKitImportRules ParseImportRules(FStringView Text, TArray<FString>& OutProblems);

	/** The modulus most of Widths are whole numbers of, within 2% each, of those 50 cm or wider: the largest such that
	 *  four in five pieces are; 0 where none is. */
	DREAMCITYCOMPILER_API double GuessModulus(TConstArrayView<double> Widths);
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

	/**
	 * The same with Rules guessing more of each slot: Tileable, Mirrorable, Tags, each said in the slot's doc comment, and
	 * a category of the slots the rules put in it -- where its name is no slot's -- under a "/// guessed" comment. With
	 * Widths, each slot's width as its mesh measures it, the modulus they share is said at the top (GuessModulus).
	 */
	DREAMCITYCOMPILER_API FString WriteImportedKit(FStringView Kit, TConstArrayView<FString> Meshes, FStringView From, const FDreamCityKitImportRules& Rules,
		TConstArrayView<double> Widths = TConstArrayView<double>(), FStringView LineBreak = TEXT("\r\n"),
		TConstArrayView<FDreamCityKitImportShape> Shapes = TConstArrayView<FDreamCityKitImportShape>());

	/**
	 * The point a slot of a kind guessed by an import rule is used at, where its mesh measures it (Shape): a seat at the middle of
	 * what faces up there -- else just over half its height -- facing out of its face, laid every 60 cm along it where it is 110 cm
	 * long or more; a lean along its top, every 70 cm where it is 140 cm long or more; a lie along it, as long as it is; a use or a
	 * stand of any other kind 40 cm out in front of it, facing it. Written as a .dck writes it, on one line; empty with no box.
	 */
	DREAMCITYCOMPILER_API FString GuessPoint(FStringView Kind, const FDreamCityKitImportShape& Shape);

	/**
	 * City Sample's building meshes, SM_BLDG_<City>_L<Level>_<Variant>_<Part>_<Index>_N<LOD>, as a kit per city and
	 * variant, KitPrefix_<City>_<Variant>: a slot per mesh of the finest detail, N1 -- the others left out -- named
	 * L<Level>_<Part>_<Index>, tagged city:<City> and level:<Level>, in a category per part, <Part>s; a CornerEx or
	 * CornerIn Mirrorable. Meshes of other names are left out. In the order of the kits' names.
	 */
	DREAMCITYCOMPILER_API TArray<FDreamCityImportedKit> WriteCitySampleKits(FStringView KitPrefix, TConstArrayView<FString> Meshes, FStringView From,
		FStringView LineBreak = TEXT("\r\n"));
}
