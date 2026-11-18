// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityDiagnostic.h"

struct FDreamCityKit;
struct FDreamCityKitPackMember;

// Field-level edits of .dck text, for tools that show a kit and write what is changed back into its file: the kit
// editor, an importer. The text stays the only truth. Each edit finds what it changes through the parser's source
// positions and rewrites that span alone, so every other character of the file -- comments, /// doc comments, blank
// lines, line endings, the order of everything -- is kept as it was.
//
// An edit is refused, with a message, when the file does not lex and parse cleanly, when the kit or the slot is not
// there, or when a name or a value it is given is not one; it never half-applies.

/** A property of a slot as it is written: Size = (12cm, 280cm, 12cm); has the text "(12cm, 280cm, 12cm)". */
struct FDreamCityDckOutlineProperty
{
	FString Name;

	/** The value's text, exactly as written. */
	FString Text;

	/** A value that is a single string, such as a mesh's path: its contents, escapes resolved. */
	bool bString = false;
	FString String;

	int32 Line = 0;
	int32 Column = 0;
};

struct DREAMCITYCOMPILER_API FDreamCityDckOutlineSlot
{
	FString Name;
	int32 Line = 0;
	int32 Column = 0;

	/** In the order they are written; a property written twice is listed twice. */
	TArray<FDreamCityDckOutlineProperty> Properties;

	/** The first property of that name, as the compiler reads it; null if it is not written. */
	const FDreamCityDckOutlineProperty* Find(FStringView Property) const;
};

struct DREAMCITYCOMPILER_API FDreamCityDckOutlineKit
{
	/** The package the kit is named by. */
	FString Name;
	int32 Line = 0;

	TArray<FDreamCityDckOutlineSlot> Slots;
	TArray<FString> Categories;
	/** The packs' names (pack Name { ... }), in file order. */
	TArray<FString> Packs;

	const FDreamCityDckOutlineSlot* Find(FStringView Slot) const;
};

/** A .dck file's kits, slots and properties as written: what a tool shows and edits, before meaning is checked. */
struct DREAMCITYCOMPILER_API FDreamCityDckOutline
{
	/** In file order; a kit declared twice is listed once, as the compiler keeps the first. */
	TArray<FDreamCityDckOutlineKit> Kits;

	/** Lexing and parsing problems (DCK1xxx). A file with any of them is not edited. */
	TArray<FDreamCityDiagnostic> Problems;

	bool CanEdit() const;
	const FDreamCityDckOutlineKit* Find(FStringView Kit) const;
};

/** What an edit gives: the whole new text, or why there is none. */
struct DREAMCITYCOMPILER_API FDreamCityDckEdit
{
	/** The file after the edit; the source as it was when the edit is refused. */
	FString Text;

	/** Empty when the edit applied. */
	FString Error;

	bool Succeeded() const;
};

/** One property of a slot to write, its value as text: { TEXT("Size"), TEXT("auto") }. */
struct FDreamCityDckProperty
{
	FString Name;
	FString Value;
};

/** Where a slot's mesh has its origin, for SetPivots: where its bounds say, or a point of the slot's box. */
enum class EDreamCityPivotAnchor : uint8
{
	/** Pivot = auto: the box is the mesh's bounds, wherever its origin is. */
	Auto,
	/** The box's minimum corner, (0, 0, 0): a piece modelled from its corner. */
	MinCorner,
	/** The middle of the box's foot -- half along it, at the bottom, half out of the face -- as posts are modelled. */
	BottomCenter,
	/** The middle of the box. */
	Center,
};

/** Where a name is written in a source text: its offset and length, and its line and column, both 1-based. */
struct FDreamCityTextSpan
{
	int32 Offset = 0;
	int32 Length = 0;
	int32 Line = 0;
	int32 Column = 0;
};

namespace DreamCity::Dck
{
	/** Reads the kits, slots and properties of .dck source text as written. */
	DREAMCITYCOMPILER_API FDreamCityDckOutline Outline(FStringView Source);

	/**
	 * Sets a slot's property to Value, given as text ("(91cm, 280cm, 8cm)", "auto", a quoted path). A property that is
	 * written has its value's text replaced and nothing else; one that is not is added in the slot's braces, in the
	 * order Mesh, Size, Pivot, Forward, Up, in the slot's style: a slot on one line stays on one line, a slot over
	 * several lines gets a line of its own, indented as its neighbours.
	 */
	DREAMCITYCOMPILER_API FDreamCityDckEdit SetProperty(FStringView Source, FStringView Kit, FStringView Slot, FStringView Property, FStringView Value);

	/** Removes a slot's property, with its line when it stands alone on it, and the /// doc comment above it. */
	DREAMCITYCOMPILER_API FDreamCityDckEdit RemoveProperty(FStringView Source, FStringView Kit, FStringView Slot, FStringView Property);

	/**
	 * Adds a slot after the kit's last slot, written as that slot is: on one line, its brace aligned with the last
	 * slot's when the kit aligns them, or over several lines. Doc, when given, goes above it as /// lines.
	 */
	DREAMCITYCOMPILER_API FDreamCityDckEdit AddSlot(FStringView Source, FStringView Kit, FStringView Slot, TConstArrayView<FDreamCityDckProperty> Properties, FStringView Doc = FStringView());

	/** Removes a slot, with its /// doc comment. Categories that name it are left as they are, and report it. */
	DREAMCITYCOMPILER_API FDreamCityDckEdit RemoveSlot(FStringView Source, FStringView Kit, FStringView Slot);

	/**
	 * Renames a slot, and the entries of the kit's categories that name it. Grammars that name it are not touched;
	 * RenameSlotEverywhere (DreamCitySlotRename.h) renames them too.
	 */
	DREAMCITYCOMPILER_API FDreamCityDckEdit RenameSlot(FStringView Source, FStringView Kit, FStringView Slot, FStringView NewName);

	/**
	 * Where a slot's name is written in its kit: the slot itself, then each entry of the kit's categories that names it,
	 * in source order. Empty when the file does not lex and parse, or has no such kit or slot.
	 */
	DREAMCITYCOMPILER_API TArray<FDreamCityTextSpan> FindSlotNames(FStringView Source, FStringView Kit, FStringView Slot);

	/**
	 * The Pivot that puts a mesh's origin at Anchor of a box of Size, as a .dck writes it: "auto", "(0, 0, 0)",
	 * "(45.5cm, 0, 4cm)". Lengths are rounded to a ten-thousandth of a centimetre.
	 */
	DREAMCITYCOMPILER_API FString PivotText(EDreamCityPivotAnchor Anchor, const FVector& Size);

	/**
	 * Sets the Pivot of several slots of one kit in one edit, each to Anchor of its own box as Kit -- the kit as its file
	 * compiles -- measures it. Refused, changing nothing, when a slot is not in the text or the kit, when Auto is asked
	 * of a slot with no mesh to measure, and when a box with no size is to be anchored at its middle.
	 */
	DREAMCITYCOMPILER_API FDreamCityDckEdit SetPivots(FStringView Source, const FDreamCityKit& Kit, TConstArrayView<FString> Slots, EDreamCityPivotAnchor Anchor);

	/** Text as a .dck string literal, quoted and escaped: a mesh's path for SetProperty. */
	DREAMCITYCOMPILER_API FString Quote(FStringView Text);

	/**
	 * Writes a pack into a kit (Kits.md, Packs): Tags, and each of Members as place Slot { At = ...; Rotation = ...;
	 * Scale = ...; } -- or place "/path/to/Mesh" where it names no slot -- Rotation left out when the piece is not turned and
	 * Scale when it is not scaled, every number written so that it reads back as the same number. A pack of that name in
	 * the kit is written over where it stands; else the pack goes after the kit's last slot or pack, in its indentation. A
	 * slot or a category of that name refuses it, as no members do.
	 */
	DREAMCITYCOMPILER_API FDreamCityDckEdit SetPack(FStringView Source, FStringView Kit, FStringView Pack, TConstArrayView<FString> Tags,
		TConstArrayView<FDreamCityKitPackMember> Members);

	/** A number as a .dck writes it, with Unit after it: the fewest digits that read back as the very same number, never with
	 *  an exponent, which the lexer does not read; a negative number with its minus, -0 too. */
	DREAMCITYCOMPILER_API FString NumberText(double Value, FStringView Unit = FStringView());

	/** Whether Name can name a slot or a property: a letter or '_', then letters, digits and '_'. */
	DREAMCITYCOMPILER_API bool IsName(FStringView Name);
}
