// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

struct FDreamCitySurfaceMesh;
struct FDreamCityShapedLine;

// Words drawn as the filled outlines of their glyphs, flat: a road's title on its name plates. The glyphs come from a
// TrueType or OpenType font read with FreeType -- the engine's DroidSansFallback unless another is named, which holds
// Chinese, Japanese and Korean as well as Latin -- each curve of an outline drawn as the fewest straight pieces that keep
// within a three-hundredth of the em of it, the outlines filled as the font fills them, and each glyph drawn once a font
// and kept. A word is added to a mesh with its triangles' corners shared (FDreamCitySurfaceMesh::AddWeldedTriangles).

namespace DreamCity::Lettering
{
	/** How high a name plate's letters stand -- the font's em -- and how wide its words may run, cm: longer ones are drawn
	 *  smaller to fit; and how far in front of the place marked for them they stand, off the plate's face. */
	inline constexpr double NameHeight = 14.0;
	inline constexpr double NameWidth = 80.0;
	inline constexpr double NameLift = 0.4;

	/** A stop sign's word: its em, the widest it runs, and how far in front of the face it stands, cm. */
	inline constexpr double SignHeight = 26.0;
	inline constexpr double SignWidth = 44.0;
	inline constexpr double SignLift = 0.4;

	/** The font the city letters with unless it names another: the engine's DroidSansFallback. */
	DREAMCITYELEMENTS_API FString DefaultFont();

	/**
	 * Whether Face is a file of a project's own or of the plugin's, written as a grammar names it -- "@game/Fonts/A.otf", under
	 * the project; "@dreamcity/...", under the plugin -- rather than one of the engine's: a face whose words a city lays from
	 * its atlas's cells alone, with no glyph of it read once the city is baked, and none of the default face's for what it
	 * lacks (City.md, Words).
	 */
	DREAMCITYELEMENTS_API bool IsFileFace(const FString& Face);

	/** The file Face is read from on this machine: a file face's under its project or the plugin; any other as it is. What is
	 *  kept of a face -- in a word's cell, a shaped line -- is the face as it is written, never this. */
	DREAMCITYELEMENTS_API FString FontFileOf(const FString& Face);

	/** Whether Face can be read: its file there and a font in it. */
	DREAMCITYELEMENTS_API bool CanRead(const FString& Face);

	/** Whether Face is a file face that can be read -- "@game/" or "@dreamcity/", then a .ttf, .otf or .ttc that is there and
	 *  holds a font -- and, where it is not, why, in OutWhy. */
	DREAMCITYELEMENTS_API bool CheckFileFace(const FString& Face, FString& OutWhy);

	/** The characters of Text Face has no glyph for, whitespace aside, each once, in order: all of them where it cannot be
	 *  read. The default face is not asked. */
	DREAMCITYELEMENTS_API FString MissingOf(const FString& Text, const FString& Face);

	/** The characters of Text, each once, in order, whose form for upright text Face's table names is of their box but not of
	 *  their shape: written upright as they stand -- or turned -- where a table believed by its box alone wrote the form
	 *  (ShapeSign). What believing a table by shapes too changed of a city's upright words. */
	DREAMCITYELEMENTS_API FString UprightFormsRefused(const FString& Text, const FString& Face);

	/**
	 * The triangles of Text written in a plane, X to the right and Y up, three corners each wound counter-clockwise: the
	 * middle of the line of text -- of its advance across and of the font's ascent and descent up -- at the origin, the em
	 * Height high, all of it drawn smaller where it would run wider than Width. Characters the font has no glyph for are
	 * left as a space and gathered in OutMissing. False where the font cannot be read. Coarse draws each curve of an outline
	 * with fewer pieces -- within a fortieth of the em of it, three at most -- for words read from across a street, a sign's.
	 */
	DREAMCITYELEMENTS_API bool Shape(const FString& Text, const FString& FontFile, double Height, double Width, TArray<FVector2D>& OutCorners, FString* OutMissing = nullptr,
		bool bCoarse = false);

	/**
	 * Adds Text to Mesh as Shape writes it, standing upright and facing Forward made level, its middle Lift in front of
	 * Location: read from in front, it runs left to right. False, adding nothing, where Forward is upright or the font
	 * cannot be read.
	 */
	DREAMCITYELEMENTS_API bool AddLettering(FDreamCitySurfaceMesh& Mesh, const FString& Text, const FVector& Location, const FVector& Forward, double Height, double Width,
		double Lift, const FString& FontFile, FString* OutMissing = nullptr);

	/** A sign's words keep this share of its face clear at each edge; written along one line, the em is this share of the
	 *  height left; and they stand this far in front of the face, cm. */
	inline constexpr double SignMargin = 0.08;
	inline constexpr double SignLine = 0.8;
	inline constexpr double SignWordsLift = 0.5;

	/**
	 * Text written on a sign's face Width wide and Height high, as Shape writes it, its middle at the origin, as big as the
	 * face holds less SignMargin at each edge: along one line, or, on a face half again as high as it is wide, a character a
	 * line down from the top, as an upright sign is written: each character in its face's form for upright text where it has
	 * one (its OpenType vert or vrt2 substitution: a long vowel mark running down, a comma at the top right) and the form is of
	 * the character's own box and shape, moved or turned a quarter clockwise -- filled on a grid of each one's box, seven
	 * tenths of the points either fills filled by both (DroidSansFallback's table names other glyphs, and is not believed) --
	 * else, if it runs along a line -- a long vowel mark, a dash, a tilde, a bracket -- turned a quarter clockwise, else as it
	 * stands. A character the font has no glyph for is written in the default face's, at the font's em -- the line about the
	 * default face's middle where it writes all of it -- and one neither has is left as a space and gathered in OutMissing; a
	 * file face (IsFileFace) takes none of the default face's, and leaves each it lacks as a space, gathered.
	 * Along a line, as Shaped places its glyphs where it is given for Text, trimmed, in FontFile: as the engine shapes it
	 * (ShapeWithEngine), kerned, a ligature's characters one glyph. Leading and trailing spaces are left out. False where the
	 * font cannot be read.
	 */
	DREAMCITYELEMENTS_API bool ShapeSign(const FString& Text, const FString& FontFile, double Width, double Height, TArray<FVector2D>& OutCorners, FString* OutMissing = nullptr,
		const FDreamCityShapedLine* Shaped = nullptr);

	/**
	 * Text's glyphs on a sign's face as ShapeSign writes them -- in the same places, at the same size -- as their outlines
	 * instead of triangles: each contour of each glyph a ring of points, its curves drawn finely, within a thousandth of the
	 * em, sixteen pieces at most; filled where the rings wind round a point (Fills). What an atlas of words draws its words
	 * from (DreamCity::Words), where pieces cost nothing on screen. False where the font cannot be read.
	 */
	DREAMCITYELEMENTS_API bool ShapeSignOutline(const FString& Text, const FString& FontFile, double Width, double Height, TArray<TArray<FVector2D>>& OutRings,
		FString* OutMissing = nullptr, const FDreamCityShapedLine* Shaped = nullptr);

	/**
	 * The same glyphs, each filled as its font fills it -- wherever its contours wind round a point, however they overlap (the
	 * non-zero rule) -- as shapes: each an outer ring, counter-clockwise, and then the rings of its holes, clockwise. What a
	 * raised sign's letters are made of (DreamCity::Raised). False where the font cannot be read.
	 */
	DREAMCITYELEMENTS_API bool ShapeSignFilled(const FString& Text, const FString& FontFile, double Width, double Height, TArray<TArray<TArray<FVector2D>>>& OutShapes,
		FString* OutMissing = nullptr, const FDreamCityShapedLine* Shaped = nullptr);

	/**
	 * Each line, Text in a font's file, trimmed, along a line as the engine writes it: shaped by Slate's font cache, with
	 * HarfBuzz -- kerned where the face has a kerning table, a ligature's characters one glyph -- each glyph where it stands,
	 * in the font's units. Its characters in runs, each of one face: the font's own, or, for those it lacks -- by its own
	 * table of characters, not the engine's, which writes them in a face of its own and says nothing -- the default face's, at
	 * the font's em; a character neither has a space half an em wide, as ShapeSign leaves it. Each run shaped in its face
	 * alone, none across from one run to the next. What ShapeSign writes a sign by along a line where it is given one.
	 * In the editor, on the game thread, where the engine's font cache can be made; none of a line whose face cannot be
	 * read or is still loading, and none at all elsewhere: a city keeps the lines it was baked with.
	 */
	DREAMCITYELEMENTS_API TArray<FDreamCityShapedLine> ShapeWithEngine(TConstArrayView<TPair<FString, FString>> Lines);

	/** Whether rings of an outline fill a point: whether they wind round it, either way, as a font's outlines fill. */
	DREAMCITYELEMENTS_API bool Fills(TConstArrayView<TArray<FVector2D>> Rings, const FVector2D& At);

	/** Whether ShapeSign writes Text upright on a face Width wide and Height high: a character a line, on a face half again
	 *  as high as it is wide, where it is more than one character. */
	DREAMCITYELEMENTS_API bool SignUpright(const FString& Text, double Width, double Height);

	/** The em ShapeSign writes a word at on a face Width wide and Height high, SignMargin clear at each edge: along a line,
	 *  SignLine of the height left, less where its Advance -- ems -- would run wider than the width left; upright, a
	 *  character a line, Characters of them, the width left at most. */
	DREAMCITYELEMENTS_API double SignEm(bool bUpright, int32 Characters, double Advance, double Width, double Height);

	/** How far Text, trimmed, moves the pen along a line in a face, ems: by Shaped where it is given for it, as the engine
	 *  shaped it, else by its glyphs' own advances -- a character the face lacks half an em. 0 where it cannot be read. */
	DREAMCITYELEMENTS_API double AdvanceOf(const FString& Text, const FString& Face, const FDreamCityShapedLine* Shaped = nullptr);

	/** How many characters Text is: code points, a pair of surrogates one. */
	DREAMCITYELEMENTS_API int32 CharactersOf(const FString& Text);

	/** Text's characters, each a string of its own -- a pair of surrogates one -- in order, spaces and all. */
	DREAMCITYELEMENTS_API TArray<FString> CharactersIn(const FString& Text);

	/** How far one character moves the pen along a line in a face, ems, as AdvanceOf counts it: its glyph's own advance, a
	 *  space's too, half an em for one the face lacks. 0 where the face cannot be read or Character is not one character. */
	DREAMCITYELEMENTS_API double CharacterAdvance(const FString& Character, const FString& Face);

	/** The face a brand's word is written in: FontFile, or, where it has none of the characters of Text but its spaces --
	 *  Chinese, Japanese -- the default face, which writes every script. FontFile where it has some -- ShapeSign writes the
	 *  rest in the default face -- or cannot be read; and a file face (IsFileFace) always, without reading it. */
	DREAMCITYELEMENTS_API FString FaceFor(const FString& Text, const FString& FontFile);

	/** A timetable's lines: its title's em and the height of its line, the height of each stop's line, and the room before
	 *  each stop's name for the mark, in stops' ems. */
	inline constexpr double TimetableHead = 1.6;
	inline constexpr double TimetableHeadLine = 2.2;
	inline constexpr double TimetableLine = 1.35;
	inline constexpr double TimetableIndent = 1.3;

	/** What marks the stop a timetable stands at, before its name. */
	inline const TCHAR* const TimetableHere = TEXT("●");

	/**
	 * A stop's timetable written on a face Width wide and Height high, as Shape writes it, its middle at the origin, SignMargin
	 * of the face clear at each edge: the line's title across the top, TimetableHead stops' ems high, and under it each of its
	 * stops a line, in the order the line runs them, from the left, the one at Here marked with TimetableHere before it -- all
	 * at one size, as big as the face holds them, down it and across it. False where the font cannot be read.
	 */
	DREAMCITYELEMENTS_API bool ShapeTimetable(const FString& Title, TConstArrayView<FString> Stops, int32 Here, const FString& FontFile, double Width, double Height,
		TArray<FVector2D>& OutCorners, FString* OutMissing = nullptr);

	/** Flat triangles, counter-clockwise in X to the right and Y up, stood upright facing Forward made level, their origin Lift
	 *  in front of Location: read from in front, X to the reader's right. Added to OutWorld three corners each, wound to face
	 *  the reader, and their flat corners to OutUVs. False, adding nothing, where Forward is upright. Where bLeans says the face
	 *  leans (FDreamCityGrammarPoint::bLeans) they lie square to Forward as it is, Y up the face -- the world's up as it lies on
	 *  the face -- and Lift out of it along Forward; false, adding nothing, where Forward is upright or down. */
	DREAMCITYELEMENTS_API bool Stand(TConstArrayView<FVector2D> Corners, const FVector& Location, const FVector& Forward, double Lift, TArray<FVector>& OutWorld,
		TArray<FVector2D>& OutUVs, bool bLeans = false);

	/** ShapeSign's triangles standing upright, facing Forward made level, their middle SignWordsLift in front of Location;
	 *  added to OutCorners three corners each, wound to face the reader, and their flat corners to OutUVs. False, adding
	 *  nothing, where Forward is upright or the font cannot be read. Where bLeans, lying on the face as Stand lays them. */
	DREAMCITYELEMENTS_API bool StandSign(const FString& Text, const FVector& Location, const FVector& Forward, double Width, double Height, const FString& FontFile,
		TArray<FVector>& OutCorners, TArray<FVector2D>& OutUVs, FString* OutMissing = nullptr, const FDreamCityShapedLine* Shaped = nullptr, bool bLeans = false);
}
