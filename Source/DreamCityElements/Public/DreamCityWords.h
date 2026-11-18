// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityWords.generated.h"

// A city's words drawn once each into one atlas of signed distances: every word its signs and its ads write -- a brand's,
// in the brand's face, and the city's or a district's SignWords -- along a line or upright as DreamCity::Lettering::ShapeSign
// would write it there, in a cell of its own. A face shows its word as a quad of the cell's box, scaled as ShapeSign
// would scale the word to the face, and its material draws the glyphs where the distance says they are: sharp near, smooth
// far, the same glyphs ShapeSign's triangles draw. Words the atlas has no room for are written as triangles still.

/** A word of a city's atlas: what it writes, in what face, along a line or upright, the size of its glyphs as ShapeSign
 *  writes it in its cell's box, and where its cell lies in the atlas -- the cell's top-left corner and its size, as
 *  fractions of the atlas. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityWordCell
{
	GENERATED_BODY()

	UPROPERTY()
	FString Text;

	UPROPERTY()
	FString Font;

	UPROPERTY()
	bool bUpright = false;

	/** How wide and high its glyphs stand in the cell's box (DreamCity::Words::CellBox), where ShapeSign writes them about the
	 *  box's middle: how much bigger a face writes it is the size it writes it at over this (DreamCity::Words::ScaleOf). */
	UPROPERTY()
	FVector2f Extent = FVector2f::ZeroVector;

	UPROPERTY()
	FVector2f Origin = FVector2f::ZeroVector;

	UPROPERTY()
	FVector2f Size = FVector2f::ZeroVector;
};

namespace DreamCity::Words
{
	/** A cell's sides, texels -- a word along a line Long wide and Short high, an upright one Short wide and Long high --
	 *  cells laid on a grid Short square; how far either side of a glyph's edge its distance runs, texels; and how much
	 *  finer the glyphs are drawn than the cell before their distance is taken. */
	inline constexpr int32 Long = 512;
	inline constexpr int32 Short = 128;
	inline constexpr int32 Spread = 8;
	inline constexpr int32 Fine = 4;

	/** An atlas's width, texels; the height it starts at, and the most it grows to when that holds too few. */
	inline constexpr int32 Width = 2048;
	inline constexpr int32 FirstHeight = 1024;
	inline constexpr int32 MostHeight = 2048;

	/** What draws an atlas: a city's whose fingerprint was taken by another is drawn again. */
	inline constexpr int32 Drawer = 1;

	/** What a sign or an ad writes, as its atlas keeps it. */
	struct DREAMCITYELEMENTS_API FWord
	{
		FString Text;
		FString Font;
		bool bUpright = false;

		bool operator==(const FWord& Other) const
		{
			return bUpright == Other.bUpright && Text.Equals(Other.Text, ESearchCase::CaseSensitive) && Font.Equals(Other.Font, ESearchCase::CaseSensitive);
		}

		friend uint32 GetTypeHash(const FWord& Word)
		{
			return HashCombine(HashCombine(GetTypeHash(Word.Text), GetTypeHash(Word.Font)), Word.bUpright ? 1u : 0u);
		}
	};

	/** A city's atlas: its texels, one byte each, 0.5 at a glyph's edge (128), more inside it, 0 beyond Spread outside;
	 *  its cells; and the words it had no room for. */
	struct DREAMCITYELEMENTS_API FAtlas
	{
		int32 Width = 0;
		int32 Height = 0;
		TArray<uint8> Texels;
		TArray<FDreamCityWordCell> Cells;
		TArray<FWord> Left;
	};

	/** The cell of Word among Cells, or none. */
	DREAMCITYELEMENTS_API const FDreamCityWordCell* Find(TConstArrayView<FDreamCityWordCell> Cells, const FWord& Word);

	/** The box a word is drawn in, in ShapeSign's units, its middle at the origin: Long by Short along a line, Short by Long
	 *  upright -- a cell, texel for unit. */
	DREAMCITYELEMENTS_API FVector2D CellBox(bool bUpright);

	/**
	 * Lays Words out in an atlas Width wide, each once, in a cell of its own, its Extent as ShapeSign writes it in the cell's
	 * box, its texels not yet drawn: the words along a line first, then the upright ones, each sorted, each at the first place
	 * on the grid its cell fits, rows from the top -- FirstHeight high, or MostHeight where that holds too few; what MostHeight
	 * has no room for is Left, in order. A word whose face cannot be read is left out, neither laid nor Left.
	 */
	DREAMCITYELEMENTS_API FAtlas Lay(TConstArrayView<FWord> Words);

	/** Draws the texels of an atlas Lay laid out, each word in its cell as ShapeSign writes it in the cell's box: its glyphs'
	 *  triangles drawn Fine times finer, the distance of each texel from their edges taken exactly inside and out, and the
	 *  texel the mean of its finer ones. */
	DREAMCITYELEMENTS_API void Draw(FAtlas& Atlas);

	/** Lays Words out and draws them. */
	DREAMCITYELEMENTS_API FAtlas MakeAtlas(TConstArrayView<FWord> Words);

	/** How much bigger than in its cell's box a word is written where ShapeSign wrote it as Glyphs: the same glyphs in the same
	 *  places, the same about their middle; 0 for none. */
	DREAMCITYELEMENTS_API double ScaleOf(const FDreamCityWordCell& Cell, TConstArrayView<FVector2D> Glyphs);

	/** Where a point of a face falls in a word's cell, 0 to 1 across it from the left and down it from the top, the word written
	 *  Scale times as big as in its box (ScaleOf), its middle at Middle on the face: beyond 0 and 1 outside the cell. */
	DREAMCITYELEMENTS_API FVector2f LocalAt(const FDreamCityWordCell& Cell, double Scale, const FVector2D& Middle, const FVector2D& At);

	/** What an atlas of Cells is drawn from: its words, its faces' files as they are now, Drawer and the cells' sides -- a
	 *  city's atlas whose fingerprint has changed is drawn again. */
	DREAMCITYELEMENTS_API uint64 Fingerprint(TConstArrayView<FDreamCityWordCell> Cells);
}
