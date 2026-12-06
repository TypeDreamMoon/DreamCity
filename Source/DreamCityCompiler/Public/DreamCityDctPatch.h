// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityRoadEdits.h"

// Edits of .dct text, for tools that move what a city draws and write it back into its file -- the editor's Dream City Roads
// mode: a road drawn in the text, Name = line(...), moved point by point where its points are written; and the city's edits
// { ... } written edit by edit (DreamCityRoadEdits.h). The text stays the only truth. Each edit finds what it changes through
// the parser's source positions and rewrites that span alone, so every other character of the file -- comments, blank lines,
// line endings, the order of everything -- is kept as it was; what it adds follows what is around it, one line or several.
//
// An edit is refused, with why, when the file does not lex and parse cleanly, when what it names is not there, or when what
// it would rewrite is not written so it can be -- a point of a road that is not numbers alone; it never half-applies.
//
// Each edit it writes stands on a line of its own in the edits block, a // note after it saying what it moves in words,
// which the next write of it writes again: the note is the tool's, and any other comment is the hand's and stays.

/** What an edit of .dct text gives: the whole new text, or why there is none. */
struct DREAMCITYCOMPILER_API FDreamCityDctEdit
{
	/** The file after the edit; the source as it was when the edit is refused. */
	FString Text;

	/** Empty when the edit applied. */
	FString Error;

	bool Succeeded() const
	{
		return Error.IsEmpty();
	}
};

/** A point of a road drawn in the text, as written. */
struct FDreamCityDctLinePoint
{
	/** cm; Z where the point gives a height. */
	FVector Point = FVector::ZeroVector;
	bool bHeight = false;

	/** Written as numbers alone, (12m, -4.5m) or (12m, -4.5m, 3m): what a tool can move. */
	bool bNumbers = false;

	/** Where it is written, '(' to ')'. */
	int32 Begin = 0;
	int32 End = 0;
};

namespace DreamCity::Dct
{
	/** The points of the road Road = line(...) in the city's network, as written; false, with why, where the text holds no such
	 *  road or does not lex and parse cleanly. */
	DREAMCITYCOMPILER_API bool ReadLine(FStringView Source, FStringView Road, TArray<FDreamCityDctLinePoint>& OutPoints, FString& OutError);

	/** Moves point Point of the road Road = line(...) to At, in plan: its two numbers alone written again, in the unit its first
	 *  is written in, to the centimetre; a height it gives stays as written. Refused where the point is not numbers alone. */
	DREAMCITYCOMPILER_API FDreamCityDctEdit SetLinePoint(FStringView Source, FStringView Road, int32 Point, const FVector2D& At);

	/** Adds a point to the road before point Before -- after its last, where Before is its number of points -- written as its
	 *  neighbour is, on the same line where they share one, else on a line of its own as indented; its height, where its
	 *  neighbours give theirs, between theirs as it lies between them. */
	DREAMCITYCOMPILER_API FDreamCityDctEdit InsertLinePoint(FStringView Source, FStringView Road, int32 Before, const FVector2D& At);

	/** Takes a point out of the road, with the comma that parts it from its neighbour; refused where the road would be left with
	 *  fewer than two. */
	DREAMCITYCOMPILER_API FDreamCityDctEdit RemoveLinePoint(FStringView Source, FStringView Road, int32 Point);

	/** Writes a junction's edit, or a road's, into the city's edits: over the edit of its identity where one is written --
	 *  a road's taken out or bent alike -- else after the block's last statement; the block made at the city's end, where it has
	 *  none. Note, when given, is the // note after it. */
	DREAMCITYCOMPILER_API FDreamCityDctEdit SetEdit(FStringView Source, const FDreamCityJunctionEdit& Edit, FStringView Note = FStringView());
	DREAMCITYCOMPILER_API FDreamCityDctEdit SetEdit(FStringView Source, const FDreamCityRoadEdit& Edit, FStringView Note = FStringView());

	/** Takes the edit of a junction or a road out of the city's edits, with its line where it stands alone on it, and the
	 *  block with it where nothing else is left in it. */
	DREAMCITYCOMPILER_API FDreamCityDctEdit RemoveEdit(FStringView Source, const FDreamCityId& Id);

	/** Writes street Name = line(Points..., Class = Class[, Infill = true]); into the city's edits, over the street of that name
	 *  where one is written. */
	DREAMCITYCOMPILER_API FDreamCityDctEdit SetStreet(FStringView Source, FStringView Name, TConstArrayView<FVector2D> Points, FName Class, bool bInfill,
		FStringView Note = FStringView());

	/** Takes a street of that name out of the city's edits. */
	DREAMCITYCOMPILER_API FDreamCityDctEdit RemoveStreet(FStringView Source, FStringView Name);

	/** Writes street "DC:street:..." { Name = "..."; } -- or, Name empty, { Stem = "..."; } -- into the city's streets block, over
	 *  the street of that identity where one is written; the block made at the city's end, where it has none (City.md, Streets
	 *  and names). */
	DREAMCITYCOMPILER_API FDreamCityDctEdit SetStreetName(FStringView Source, const FDreamCityId& Street, FStringView Name, FStringView Stem);

	/** An edit as SetEdit writes it, without its note: junction("DC:node:...", Near = (12m, 34m), By = (4m, -1.5m)); and
	 *  road "DC:edge:..."(Near = ..., Heading = 90deg) { bend(28m, 3.5m); } or remove("DC:edge:...", Near = ..., Heading = ...);
	 *  with Fill where it is not the block's own. */
	DREAMCITYCOMPILER_API FString EditText(const FDreamCityJunctionEdit& Edit);
	DREAMCITYCOMPILER_API FString EditText(const FDreamCityRoadEdit& Edit);

	/** A length as these write it: metres, to the centimetre, in the fewest digits that read back as the same number -- 12.5m. */
	DREAMCITYCOMPILER_API FString LengthText(double Centimetres);
}
