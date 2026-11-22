// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityRaised.generated.h"

struct FDreamCityShapedLine;
struct FDreamCitySurfaceMesh;

// Raised signs (Grammar.md, Signs; City.md, Raised signs): a sign's word near enough to be seen as letters standing out from
// its face -- extruded from the word's filled glyphs (DreamCity::Lettering::ShapeSignFilled), their front's edge rounded
// over -- where far off it is the flat quad of its atlas's cell as ever, in the same place.

/** A raised word of a city's: what it writes, in what face, along a line or upright, its bevel (DreamCity::Raised::FLook) --
 *  what its mesh is made from -- and the mesh asset beside the city it is made into, "<city>_Raised_<its fingerprint>"
 *  (DreamCity::Raised::MeshPathOf), a package path; empty until it is kept there. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityRaisedWord
{
	GENERATED_BODY()

	UPROPERTY()
	FString Text;

	UPROPERTY()
	FString Font;

	UPROPERTY()
	bool bUpright = false;

	UPROPERTY()
	float BevelEm = 0.0f;

	UPROPERTY()
	int32 Steps = 0;

	UPROPERTY()
	float BevelDepth = 0.0f;

	UPROPERTY()
	FString Mesh;
};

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
		float BevelEm = 0.02f;
		int32 Steps = 2;
		float BevelDepth = 0.25f;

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

	/** A raised word's look, as it keeps it. */
	DREAMCITYELEMENTS_API FLook LookOf(const FDreamCityRaisedWord& Word);

	/** What makes a raised word's mesh: a word kept beside its city whose drawer, look, line or face's file changed is made
	 *  again, under another name. 1: extruded and bevelled, smooth round curves. */
	inline constexpr int32 Drawer = 1;

	/** What a raised word's mesh is made from: its word, face, way and look, its face's file as it is now, Drawer, and its line
	 *  as the engine shaped it where it is written by one. */
	DREAMCITYELEMENTS_API uint64 Fingerprint(const FDreamCityRaisedWord& Word, const FDreamCityShapedLine* Line);

	/** Where a raised word made as Fingerprint says lies beside a city's asset at the package City: "<City>_Raised_<the
	 *  fingerprint, sixteen hexadecimal digits>". */
	inline const TCHAR* const MeshInfix = TEXT("_Raised_");
	DREAMCITYELEMENTS_API FString MeshPathOf(const FString& City, uint64 Print);

	/** The raised word among Words that writes Text in Font, that way, with Look; none where there is none. */
	DREAMCITYELEMENTS_API const FDreamCityRaisedWord* Find(TConstArrayView<FDreamCityRaisedWord> Words, const FString& Text, const FString& Font, bool bUpright, const FLook& Look);
}
