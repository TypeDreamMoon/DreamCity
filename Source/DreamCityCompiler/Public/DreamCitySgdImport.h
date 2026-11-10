// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

// Importing UE's PCG shape grammars -- City Sample's buildings and streets are written in them -- as a kit and a building
// grammar or a street profile. A shape grammar definition (an SGD asset) stacks slots up a building, one per level, or lays
// them side by side across a road, and names for each the rules (RULE assets) that split it along the face or the road: a
// fit string and the modules its symbols stand for, each a length that places a mesh, or nothing. The structs below hold
// what the assets say, plain; Write turns them into a .dck with a slot per module mesh and a .dcg with a rule per level or
// slot and per module, and needs nothing loaded.

/** One module of a rule (STC_Module): a symbol of the rule's fit string and the mesh it places there. */
struct FDreamCitySgdModule
{
	FString Symbol;

	/** The static mesh's package path; empty when the module places nothing, a gap of its size. */
	FString Mesh;

	/** Whether the mesh is in the project, its bounds read. A mesh that is not keeps its path. */
	bool bMeshFound = false;

	/** The mesh's bounds in its own axes, cm, when it is found. */
	FBox Bounds = FBox(ForceInit);

	/** The module's length along the slot, cm; the mesh's own along its forward axis when bGuessSize. */
	double Size = 0;
	bool bGuessSize = false;

	/** Whether the module takes up what the row leaves over. */
	bool bScalable = false;

	/** From the module's centre to the mesh's origin, in the mesh's axes, cm; the centre of its bounds when bGuessPivotOffset. */
	FVector PivotOffset = FVector::ZeroVector;
	bool bGuessPivotOffset = false;

	/** The mesh's axis that runs along the slot, the other way when bFlipForward. The mesh stands on its Z. */
	EAxis::Type ForwardAxis = EAxis::X;
	bool bFlipForward = false;
};

/** A rule (BP_ShapeGrammarRule's STC_Rule): how a slot is split along the face. */
struct FDreamCitySgdRule
{
	/** The asset, for messages. */
	FString Path;

	/** The fit string, in UE's shape-grammar spelling. */
	FString Grammar;

	/** Whether Grammar is the rule's string; when not, the definition's RuleGrammar is. */
	bool bOverrideGrammar = true;

	TArray<FDreamCitySgdModule> Modules;

	// What a building grammar has no place for, said in the import when it is not the default.

	/** Where across the slot the modules stand, 0 to 1. */
	double PositionOnSlot = 0.5;
	bool bUseUpVector = false;
	FVector RandomPosition = FVector::ZeroVector;
	FVector RandomRotation = FVector::ZeroVector;
	FVector RandomScale = FVector::ZeroVector;
	FVector PositionOffset = FVector::ZeroVector;
	FVector Scale = FVector::OneVector;
	bool bSplineMesh = false;
};

/** A slot of a definition (STC_Slot): a level of a building. */
struct FDreamCitySgdSlot
{
	/** The symbol the definition's main grammar names it by. */
	FString Symbol;

	/** Its length along the definition's axis -- a level's height -- cm. */
	double Size = 0;
	bool bScalable = false;

	/** Whether its modules are placed mirrored. */
	bool bMirror = false;

	/** Not imported: an offset of the whole slot, and whether it is a corner slot. */
	FVector Offset = FVector::ZeroVector;
	bool bCorner = false;

	/** Indices into the definition's Rules, in order: the rules that split the slot, all over the same length. */
	TArray<int32> Rules;
};

enum class EDreamCitySgdOrientation : uint8
{
	/** Slots stacked up a building's walls. */
	Vertical,
	/** Slots side by side across a road. */
	Horizontal,
};

/** Which part of a street a horizontal definition dresses (DreamCity::Sgd::Write). */
enum class EDreamCitySgdPart : uint8
{
	/** Each sidewalk where a slot holds a curb -- one of its rules named for one, as City Sample's are -- else the carriageway. */
	Auto,
	/** Each sidewalk, from the street line to the kerb. */
	Sidewalk,
	/** The carriageway. */
	Road,
};

/** A shape grammar definition (BP_ShapeGrammarDefinition) and the rules its slots name. */
struct FDreamCitySgdDefinition
{
	/** The asset, for messages and the files' first lines. */
	FString Path;
	FString Description;
	EDreamCitySgdOrientation Orientation = EDreamCitySgdOrientation::Vertical;

	/** The slots in order, in UE's shape-grammar spelling: "L00, L01, L06*". */
	FString MainGrammar;

	/** The string of a rule that does not override it. */
	FString RuleGrammar;

	/** False places every slot once, in order, whatever MainGrammar says. */
	bool bUseGrammar = true;

	/** Whether the definition runs along its spline the other way. */
	bool bReverseSpline = false;

	/** The shortest frontage the definition is for, cm; 0 for any. */
	double MinimumSize = 0;

	TArray<FDreamCitySgdSlot> Slots;

	/** Each rule once, however many slots name it. */
	TArray<FDreamCitySgdRule> Rules;
};

/** What Write makes of a definition: the two files' text, or why there is none. */
struct FDreamCitySgdImport
{
	/** The .dck and .dcg files' text; empty when there are errors. */
	FString Kit;
	FString Grammar;

	/** The kit's slots and the grammar's levels -- a profile's slots across the road, on each side it dresses. */
	int32 Slots = 0;
	int32 Levels = 0;

	/** Grammar holds a street profile, of a horizontal definition; and the part of the street it dresses. */
	bool bProfile = false;
	EDreamCitySgdPart Part = EDreamCitySgdPart::Auto;

	/** The widest face a level's string needs, cm, and that level: on a narrower face a level places nothing. */
	double WidestFace = 0;
	FString WidestLevel;

	/** Why nothing was written. */
	TArray<FString> Errors;

	/** What the definition says that the files leave out, one sentence each; the grammar says them too. */
	TArray<FString> LeftOut;

	/** The meshes the kit names that are not in the project: their slots are sized from the rules alone. */
	TArray<FString> MissingMeshes;

	bool IsValid() const { return Errors.IsEmpty(); }
};

namespace DreamCity::Sgd
{
	/** What a fit string in UE's shape-grammar spelling reads as here. */
	struct FFitString
	{
		/** The string as a .dcg split writes it, each symbol renamed. */
		FString Text;

		/** The symbols it names, as the source spells them, in order of first appearance. */
		TArray<FString> Symbols;

		/** What UE's parser would skip or drop and the string leaves out, one sentence each. */
		TArray<FString> Notes;
	};

	/**
	 * Reads a fit string as UE's shape-grammar parser reads it -- symbols bare or grouped, "," between items, a group's
	 * repetition after it, a choice's weights after ':' -- and writes it as DreamCity's fitter reads it, each symbol
	 * renamed by Rename. The string is kept as written, symbols renamed, when the fitter reads that the same way;
	 * otherwise it is written out again, a bare symbol at the top or with a repetition as a group ("L06*" is
	 * "[L06]*"), every weight given ("{A, B: 2}" is "{A: 1, B: 2}"), and what UE drops left out: empty items and groups,
	 * a repetition of 0, a word after an item with no ',' before it. False, with OutError, when it does not parse --
	 * a group not closed or closed by the wrong bracket -- or leaves nothing.
	 */
	DREAMCITYCOMPILER_API bool TranslateFitString(FStringView Source, TFunctionRef<FString(const FString&)> Rename, FFitString& Out, FString& OutError);

	/**
	 * The part of a City Sample mesh's name that says what the piece is: "SM_BLDG_CHA_L01_A_Wall_01_N1" is "Wall_01",
	 * its prefix, city, level and variant and its LOD gone. A name without a level part loses only its SM_ prefix and
	 * LOD: "SM_Post_02_LOD0" is "Post_02". Letters, digits and '_' only; empty when nothing is left.
	 */
	DREAMCITYCOMPILER_API FString GuessSlotName(FStringView Mesh);

	/**
	 * A definition as a kit and a building grammar, or a street profile. Kit is the kit's package, the string the grammar's
	 * header names; Grammar the grammar's or the profile's name. Every line ends in LineBreak.
	 *
	 * The kit has a slot per mesh the used levels' modules place -- modules alike in mesh, length, height and pivot
	 * share one -- named after its level and its mesh, Size its length along the face and its level's height up it,
	 * Pivot where the module puts the mesh's origin: on the face, at the level's foot, as far along as the module's
	 * pivot offset says. The grammar extrudes the lot, splits each wall up it as the main grammar says, and each level
	 * along it as its rule says, module symbols prefixed with their level's; a module with a mesh is a mesh terminal,
	 * Size = auto, one without a gap of its size.
	 *
	 * A horizontal definition is a street profile dressing the Part of the street it says, Auto by its slots. A sidewalk's
	 * slots run from the street line to the kerb -- as the definition lists them where it runs its spline reversed, as
	 * City Sample's sidewalks do, the other way round where not -- up to the last that holds a curb; those past it lie on
	 * the carriageway, where DreamCity lays its own parking, and are left out. The right sidewalk is split across into them
	 * in that order and the left one in the other, mirrored; the widest is Scalable where none is. The carriageway is split
	 * across as the main grammar says. Each slot is split along the road by each of its rules, module symbols prefixed with
	 * their slot's and side's, any character a .dcg cannot write a '_'. A module of a Scalable length fills its cell --
	 * across its slot, along its length -- bent along the road (Fit = Deform); any other with a mesh stands at its own size
	 * (Fit = None) the rule's position of the way across its slot, mirrored on a mirrored side or slot. The kit has a slot
	 * per mesh, in a road's section's axes -- X across, Y along, Z up -- its Up the module's axis along the road and its
	 * Forward the one across: Size its own size from the mesh's bounds scaled by the rule, or the slot's width and the
	 * module's length where the mesh is not in the project, and Pivot where the module puts the mesh's origin. Heights are
	 * the slots' over the sidewalk's -- the highest of its slots -- or the carriageway's -- its lowest -- and the rules'
	 * offsets.
	 *
	 * Errors: a name or symbol that cannot be written, a symbol no slot or module stands for, a fit string that does not
	 * parse, a module with no length or modelled along Z, a sidewalk whose main grammar is not a plain row of slots.
	 */
	DREAMCITYCOMPILER_API FDreamCitySgdImport Write(const FDreamCitySgdDefinition& Definition, FStringView Kit, FStringView Grammar, FStringView LineBreak = TEXT("\r\n"),
		EDreamCitySgdPart Part = EDreamCitySgdPart::Auto);

	/**
	 * Reads a shape grammar definition -- an object path, "/CitySamplePCG/PCG/DataAssets/Buildings/CHA/SGD_CHA_A" -- and
	 * the rules its slots name, by reflection: their classes are Blueprints of the PCG Primitives plugin, and their
	 * fields are found by the names they are given there. Each rule is read again from its file into a copy of its own,
	 * a mesh it names that is not in the project held by a stand-in, so its module keeps the mesh's path. False, with
	 * OutError, when there is no asset at Definition, it does not load, or it is not a definition.
	 */
	DREAMCITYCOMPILER_API bool Read(FStringView Definition, FDreamCitySgdDefinition& Out, FString& OutError);
}
