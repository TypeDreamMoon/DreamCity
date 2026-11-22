// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

struct FDreamCityShapedLine;
struct FDreamCitySurfaceMesh;

// Raised signs (Grammar.md, Signs; City.md, Raised signs): a sign's word near enough to be seen as letters standing out from
// its face -- extruded from the word's filled glyphs (DreamCity::Lettering::ShapeSignFilled), their front's edge rounded
// over -- where far off it is the flat quad of its atlas's cell as ever, in the same place.

namespace DreamCity::Raised
{
	/** How far a bevel's corner may run in along its bisector, in its width: a sharper corner's is cut off there. */
	inline constexpr double MostMitre = 3.0;

	/**
	 * A filled shape of a raised word and its bevel: its rings as the word's glyphs are filled -- the outer counter-clockwise,
	 * then its holes clockwise -- and, at each step of the bevel from the side's top to the front, every ring moved in by
	 * that step's inset, vertex for vertex with it, each vertex along its corner's bisector (MostMitre widths at most), and
	 * how far up the bevel that step stands, 0 at the side's top to 1 at the front. A shape whose rings moved in cross one
	 * another, cross its rings or turn over -- a stroke too thin for the bevel -- is not bevelled: its steps are none, its
	 * front its rings.
	 */
	struct FBevelledShape
	{
		TArray<TArray<FVector2D>> Rings;
		TArray<TArray<TArray<FVector2D>>> Steps;
		TArray<double> Insets;
		TArray<double> Rises;

		bool IsBevelled() const
		{
			return !Steps.IsEmpty();
		}
	};

	/**
	 * Shapes' bevels Width in, in Steps steps along a quarter round from the side, upright, to the front, flat: step k of N
	 * stands at the angle k / N of a right angle, in Width (1 - cos) of it and up sin of it. A Width or Steps of none bevels none.
	 */
	DREAMCITYELEMENTS_API TArray<FBevelledShape> Bevel(TConstArrayView<TArray<TArray<FVector2D>>> Shapes, double Width, int32 Steps);

	/** A ring moved in Distance -- to its left, the inside of an outer ring counter-clockwise and of a hole clockwise -- vertex
	 *  for vertex, each along its corner's bisector, MostMitre times Distance at most. */
	DREAMCITYELEMENTS_API TArray<FVector2D> Inset(TConstArrayView<FVector2D> Ring, double Distance);

	/** How a raised word is made: how far in its bevel runs, a share of its em; in how many steps; and how much of its depth
	 *  the bevel takes. What its mesh is drawn from, with its word, face and way. */
	struct FLook
	{
		double BevelEm = 0.02;
		int32 Steps = 2;
		double BevelDepth = 0.25;

		bool operator==(const FLook& Other) const
		{
			return BevelEm == Other.BevelEm && Steps == Other.Steps && BevelDepth == Other.BevelDepth;
		}
	};

	/**
	 * A raised word's mesh, made from its filled shapes (ShapeSignFilled), as Out's triangles, each wound out, in the word's
	 * own frame: X to the reader's right and Z up as the shapes run -- their units, the word's cell's box Box wide and high
	 * about its middle -- and Y out of the face, the letters a unit deep, from the face at 0 to their front at 1. Each shape's
	 * front, flat, facing out, is drawn within its bevel's last step (Bevel; BevelWidth in the shapes' units, in Steps steps),
	 * the bevel rounding it over down to BevelDepth of the depth below the front, and its sides run from there back to the
	 * face, straight, each edge's normal its own; a shape the bevel does not hold has a sharp front edge and sides all the
	 * way up. There is no back: the letters stand on the face. Every vertex's normal is given, and its colour's red how much
	 * it faces out of the face: 255 at the front, 0 on a side, the bevel between; its texture coordinates where it stands in
	 * the box, 0 to 1 across it from the left and down it from the top. False, adding nothing, where no shape is drawn.
	 */
	DREAMCITYELEMENTS_API bool Extrude(TConstArrayView<TArray<TArray<FVector2D>>> Shapes, const FVector2D& Box, double BevelWidth, int32 Steps, double BevelDepth,
		FDreamCitySurfaceMesh& Out);

	/**
	 * Text raised in Font, along a line -- written by Line where it is given, as the engine shaped it -- or upright: its
	 * glyphs filled as ShapeSign writes them in its cell's box (DreamCity::Words::CellBox), extruded as Look says, the bevel
	 * Look's share of the em the box writes it at. False where the face cannot be read or nothing is drawn.
	 */
	DREAMCITYELEMENTS_API bool MakeWord(const FString& Text, const FString& Font, bool bUpright, const FDreamCityShapedLine* Line, const FLook& Look, FDreamCitySurfaceMesh& Out);
}
