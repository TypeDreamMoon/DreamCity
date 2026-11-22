// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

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
}
