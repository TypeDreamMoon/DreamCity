// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityWords.generated.h"

class UMaterialInterface;

// A city's words drawn once each into one atlas of signed distances: every word its signs and its ads write -- a brand's,
// in the brand's face, and the city's or a district's SignWords -- along a line or upright as DreamCity::Lettering::ShapeSign
// would write it there, in a cell of its own. A face shows its word as a quad of the cell's box, scaled as ShapeSign
// would scale the word to the face, and its material draws the glyphs where the distance says they are: sharp near, smooth
// far, the same glyphs ShapeSign's triangles draw in the same places, but drawn from their outlines with their curves cut
// finely (ShapeSignOutline) -- round where the triangles, which cost vertices, are cut coarsely. Words the atlas has no room
// for are written as triangles still.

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

	/** How wide and high its glyphs' triangles stand in the cell's box (DreamCity::Words::CellBox), where ShapeSign writes them
	 *  about the box's middle: how much bigger a face writes it is the size it writes its triangles at over this
	 *  (DreamCity::Words::ScaleOf). */
	UPROPERTY()
	FVector2f Extent = FVector2f::ZeroVector;

	UPROPERTY()
	FVector2f Origin = FVector2f::ZeroVector;

	UPROPERTY()
	FVector2f Size = FVector2f::ZeroVector;

	/** The share of its cell's texels its glyphs' outline fills: what of a quad of its cell gives light, for measuring a
	 *  city's light as its triangles' area did (DreamCity::Words::InkArea). */
	UPROPERTY()
	float Ink = 0.0f;

	/** How far a word along a line in a file face (DreamCity::Lettering::IsFileFace) moves the pen, ems: what its cell is as
	 *  wide as, and what a face writes it as big as from its cell alone (DreamCity::Words::ScaleOnFace). 0 for every other
	 *  word. */
	UPROPERTY()
	float Advance = 0.0f;
};

/** A material a city's words are drawn in, and the city's own child of it, "<city>_Words_<its name>" beside the city's asset,
 *  which reads the city's atlas of words: what its signs' quads and its ads' pictures are drawn in instead. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityWordMaterial
{
	GENERATED_BODY()

	UPROPERTY()
	FString Material;

	UPROPERTY()
	FString Words;

	/** How bold the child draws its words where it draws them less bold than Material does -- a file face's dense words,
	 *  set as its BoldenParameter (DreamCity::Words::BoldenOf) -- or -1, as Material does. */
	UPROPERTY()
	float Bolden = -1.0f;

	/** Whether the child draws its words only farther off than a raised sign's letters stand near (DreamCity::RaisedNear, set as
	 *  its NearParameter): a raised sign's quad, fading away near as its letters fade in (City.md, Raised signs). */
	UPROPERTY()
	bool bNear = false;
};

/** A glyph of a line of text as the engine shapes it (DreamCity::Lettering::ShapeWithEngine): its index in the face the line
 *  was asked in, or, where that face has no glyph for a run of the line's characters, in the default face; and where it
 *  stands, its pen along the line and its offset from it, in the units of the face the line was asked in, Y up. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityShapedGlyph
{
	GENERATED_BODY()

	UPROPERTY()
	int32 Glyph = 0;

	UPROPERTY()
	bool bFallback = false;

	UPROPERTY()
	FVector2f At = FVector2f::ZeroVector;
};

/** A line of text as the engine shapes it in a face -- kerned, a ligature's characters one glyph -- its glyphs and how far it
 *  moves the pen on, in the face's units: what a sign writes the line by along a line where it is given one; what a city's
 *  asset keeps of every word its signs and ads write (FDreamCityExpansion::Shaped), so a lot grown again writes what the bake
 *  wrote, with no shaping of its own. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityShapedLine
{
	GENERATED_BODY()

	UPROPERTY()
	FString Text;

	UPROPERTY()
	FString Font;

	UPROPERTY()
	TArray<FDreamCityShapedGlyph> Glyphs;

	UPROPERTY()
	float Advance = 0.0f;
};

/** A character of a city's atlas of plates (DreamCity::Words::LayPlates), in the default face: how far it moves the pen, ems
 *  (DreamCity::Lettering::CharacterAdvance); its em in its cell, texels, as ShapeSign writes it alone on a face PlateCell
 *  square, the middle of its advance and of the face's ascent and descent at the cell's; and where its cell lies in the atlas,
 *  its top-left corner and its size as fractions of the atlas -- none for a space, which moves the pen and is drawn nowhere. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityPlateGlyph
{
	GENERATED_BODY()

	/** The character, a pair of surrogates one. */
	UPROPERTY()
	FString Character;

	UPROPERTY()
	float Advance = 0.0f;

	UPROPERTY()
	float Em = 0.0f;

	UPROPERTY()
	FVector2f Origin = FVector2f::ZeroVector;

	UPROPERTY()
	FVector2f Size = FVector2f::ZeroVector;
};

namespace DreamCity::Words
{
	/** Text shaped in Font among Shaped, or none. */
	DREAMCITYELEMENTS_API const FDreamCityShapedLine* FindShaped(TConstArrayView<FDreamCityShapedLine> Shaped, const FString& Text, const FString& Font);

	/** What a city's own child of a material its words are drawn in reads its atlas as. */
	inline const TCHAR* const AtlasParameter = TEXT("WordsAtlas");

	/** Words printed -- on a sign whose rule says, over an ad's picture as its texts (Grammar.md, Adverts tables) -- read from
	 *  their atlas, painted in the ink their corners carry and unlit; and on a lightbox, lit with its picture (Kits.md). A cell's
	 *  section in either casts no shadow, as it takes no part in distance fields or traced rays (CastsNoShadow). */
	inline const TCHAR* const PrintMaterial = TEXT("/DreamCity/Kits/Materials/MI_SignPrint");
	inline const TCHAR* const PrintLitMaterial = TEXT("/DreamCity/Kits/Materials/MI_SignPrintLit");

	/** Chalk on a board: printed so, but a chalk's off-white whatever ink its corners carry (Kits.md). */
	inline const TCHAR* const ChalkMaterial = TEXT("/DreamCity/Kits/Materials/MI_SignChalk");

	/** Whether words drawn in Material cast no shadow: it is one of the printed materials, or a child of one -- a city's own
	 *  (MaterialsOf). Printed words lie half a centimetre over what they are printed on. */
	DREAMCITYELEMENTS_API bool CastsNoShadow(const UMaterialInterface* Material);

	/** The city's own children of Materials, each "<City>_Words_<its name>" beside the city's asset at the package City --
	 *  "_2", "_3" after a name an earlier one took -- sorted by material. None for a city of no package. */
	DREAMCITYELEMENTS_API TArray<FDreamCityWordMaterial> MaterialsOf(const FString& City, TConstArrayView<FString> Materials);

	/** The same of Wanted, each a material, how bold it draws its words (FDreamCityWordMaterial::Bolden) and whether only far
	 *  (bNear): a child for each, "<City>_Words_<its name>", "_B<Bolden in thousandths>" after it where it draws them less bold,
	 *  and "_Near" after that where only far. */
	DREAMCITYELEMENTS_API TArray<FDreamCityWordMaterial> MaterialsOf(const FString& City, TConstArrayView<FDreamCityWordMaterial> Wanted);

	/** What a city draws Material's words in, by its Materials -- as bold as Bold where they are drawn less bold than
	 *  Material draws them, -1 as it does; only far where bNear: its own child of it -- one drawing at any distance where it
	 *  has none only far -- or Material where it has none at all. */
	DREAMCITYELEMENTS_API const FString& MaterialFor(TConstArrayView<FDreamCityWordMaterial> Materials, const FString& Material, float Bold = -1.0f, bool bNear = false);

	/** How near a material that reads words draws none -- a raised sign's quad, its letters standing there instead -- cm, 0 for
	 *  any distance; and over how much of that the words fade in from nothing (City.md, Raised signs). */
	inline const TCHAR* const NearParameter = TEXT("WordsNear");
	inline const TCHAR* const NearFadeParameter = TEXT("WordsNearFade");

	/** How a word drawn from its atlas in a material that reads its words less boldly from far is drawn: a file face's
	 *  (DreamCity::Lettering::IsFileFace) word mostly of Chinese, Japanese or Korean characters -- strokes close together,
	 *  which the edge Bolden moves out closes up -- whose em in its cell is under BoldEm texels, Bolden times the share its
	 *  em is of that, from LeastBoldShare, in quarters; -1, as Bolden, for every other. */
	DREAMCITYELEMENTS_API float BoldenOf(const FDreamCityWordCell& Cell);

	/** The em in texels a dense word is drawn as bold as Bolden at, and the share of Bolden the finest is drawn at. */
	inline constexpr double BoldEm = 72.0;
	inline constexpr double FinestEm = 24.0;
	inline constexpr double LeastBoldShare = 0.25;

	/** A cell's sides, texels -- a word along a line Long wide and Short high, an upright one Short wide and Long high, or
	 *  higher, LineTexels a character, in steps of Short, up to MostLong -- cells laid on a grid Short square; how far either
	 *  side of a glyph's edge its distance runs, texels; and how much finer the glyphs are drawn than the cell before their
	 *  distance is taken. */
	inline constexpr int32 Long = 512;
	inline constexpr int32 Short = 128;
	inline constexpr int32 LineTexels = 64;
	inline constexpr int32 MostLong = 1024;
	inline constexpr int32 Spread = 8;
	inline constexpr int32 Fine = 4;

	/** An atlas's width, texels; the height it starts at, and the most it grows to when that holds too few -- a city's that
	 *  writes words in a file face, MostFileHeight, every one of them laid in it. */
	inline constexpr int32 Width = 2048;
	inline constexpr int32 FirstHeight = 1024;
	inline constexpr int32 MostHeight = 2048;
	inline constexpr int32 MostFileHeight = 4096;

	/** The widest a cell of a word along a line in a file face grows, texels: LineTexels an em of its advance, its margins
	 *  added, in steps of Short, from Long. */
	inline constexpr int32 MostWide = 1024;

	/** What draws an atlas: a city's whose fingerprint was taken by another is drawn again. 2: from the glyphs' outlines; 3: an
	 *  upright word's characters in their forms for upright text; 4: a word along a line as the engine shapes it. */
	inline constexpr int32 Drawer = 4;

	/** How a city's atlas is kept: BC4, a byte a texel halved, or as it is drawn, G8. What a material reads it as follows. */
	inline constexpr bool bAtlasBC4 = true;

	/** How much bolder a word is drawn read from far: where its atlas is read at a mip coarser than its own, the edge of its
	 *  glyphs moves out by this share of a texel of that mip, less one of the atlas's own -- so a stroke narrower than a texel
	 *  there is kept rather than lost to the mip's mean -- and by MostBolden texels of the atlas's own at most. What the
	 *  BoldenParameter of the materials that read words defaults to; a material instance may say its own. */
	inline constexpr float Bolden = 0.5f;
	inline constexpr float MostBolden = 4.0f;
	inline const TCHAR* const BoldenParameter = TEXT("WordsBolden");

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
	 *  its cells; the words it had no room for; and the lines its words along a line are written by, as the engine shaped
	 *  them (FDreamCityShapedLine), its cells drawn by. */
	struct DREAMCITYELEMENTS_API FAtlas
	{
		int32 Width = 0;
		int32 Height = 0;
		TArray<uint8> Texels;
		TArray<FDreamCityWordCell> Cells;
		TArray<FWord> Left;
		TArray<FDreamCityShapedLine> Shaped;
	};

	/** The cell of Word among Cells, or none. */
	DREAMCITYELEMENTS_API const FDreamCityWordCell* Find(TConstArrayView<FDreamCityWordCell> Cells, const FWord& Word);

	/** The box Text is drawn in, in ShapeSign's units, its middle at the origin: Long by Short along a line -- a file face's,
	 *  Advance ems along, LineTexels an em and its margins added, in steps of Short, Long to MostWide; upright, Short wide and
	 *  LineTexels a character high in steps of Short, Long at least and MostLong at most -- a cell, texel for unit. */
	DREAMCITYELEMENTS_API FVector2D CellBox(bool bUpright, const FString& Text, double Advance = 0.0);

	/** A cell's own box (CellBox), as its word was laid. */
	DREAMCITYELEMENTS_API FVector2D CellBox(const FDreamCityWordCell& Cell);

	/** How much bigger than in its box a word of a file face is written on a face Face wide and high, from its cell alone --
	 *  its em on the face over its em in the box, as a sign writes it (DreamCity::Lettering::SignEm) -- with no glyph of its
	 *  font read: what a city that writes in a font file places its words by, baked and grown alike. */
	DREAMCITYELEMENTS_API double ScaleOnFace(const FDreamCityWordCell& Cell, const FVector2D& Face);

	/** Whether a cell holds Word: along a line any; upright, one of no more characters than MostLong holds LineTexels each,
	 *  sixteen. A longer one is written as triangles, and said (Lay leaves it Left). */
	DREAMCITYELEMENTS_API bool FitsACell(const FWord& Word);

	/** How much of a quad of a word's cell gives light: its area -- of Corners, three a triangle -- over the share of the cell
	 *  it shows, by where its corners fall in it (Local, 0 to 1 across and down the cell), times the share the glyphs cover. */
	DREAMCITYELEMENTS_API double InkArea(const FDreamCityWordCell& Cell, TConstArrayView<FVector> Corners, TConstArrayView<FVector2D> Local);

	/**
	 * Lays Words out in an atlas Width wide, each once, in a cell of its own, its Extent as ShapeSign writes it in the cell's
	 * box, its texels not yet drawn: the words along a line first, then the upright ones, each sorted, each at the first place
	 * on the grid its cell fits, rows from the top -- FirstHeight high, or MostHeight where that holds too few; what no cell
	 * holds (FitsACell), then what MostHeight has no room for, is Left, in order. A word whose face cannot be read is left
	 * out, neither laid nor Left. A word along a line written by its line among Shaped where there is one, which the atlas
	 * keeps with it.
	 */
	DREAMCITYELEMENTS_API FAtlas Lay(TConstArrayView<FWord> Words, TConstArrayView<FDreamCityShapedLine> Shaped = TConstArrayView<FDreamCityShapedLine>());

	/** Draws the texels of an atlas Lay laid out, each word in its cell as ShapeSign writes it in the cell's box -- along a
	 *  line by its line among the atlas's Shaped where it has one -- its glyphs' outlines (ShapeSignOutline) filled Fine times
	 *  finer, the distance of each texel from their edges taken exactly inside and out, and the texel the mean of its finer
	 *  ones. */
	DREAMCITYELEMENTS_API void Draw(FAtlas& Atlas);

	/** Lays Words out and draws them. */
	DREAMCITYELEMENTS_API FAtlas MakeAtlas(TConstArrayView<FWord> Words, TConstArrayView<FDreamCityShapedLine> Shaped = TConstArrayView<FDreamCityShapedLine>());

	/** How much bigger than in its cell's box a word is written where ShapeSign wrote it as Glyphs: the same glyphs in the same
	 *  places, the same about their middle; 0 for none. */
	DREAMCITYELEMENTS_API double ScaleOf(const FDreamCityWordCell& Cell, TConstArrayView<FVector2D> Glyphs);

	/** Where a point of a face falls in a word's cell, 0 to 1 across it from the left and down it from the top, the word written
	 *  Scale times as big as in its box (ScaleOf), its middle at Middle on the face: beyond 0 and 1 outside the cell. */
	DREAMCITYELEMENTS_API FVector2f LocalAt(const FDreamCityWordCell& Cell, double Scale, const FVector2D& Middle, const FVector2D& At);

	/** What an atlas of Cells is drawn from: its words, its faces' files as they are now, Drawer and the cells' sides, and the
	 *  lines among Shaped its words along a line are written by -- a city's atlas whose fingerprint has changed is drawn
	 *  again. */
	DREAMCITYELEMENTS_API uint64 Fingerprint(TConstArrayView<FDreamCityWordCell> Cells, TConstArrayView<FDreamCityShapedLine> Shaped = TConstArrayView<FDreamCityShapedLine>());

	/** A face's file as it is now: its bytes' hash, as Fingerprint takes it. */
	DREAMCITYELEMENTS_API uint64 FaceFingerprint(const FString& Face);

	/** Hash on, with a line as the engine shaped it, as Fingerprint takes it: its glyphs, where each stands, and its advance. */
	DREAMCITYELEMENTS_API uint64 LineFingerprint(const FDreamCityShapedLine& Line, uint64 Hash);

	// A city's door plates (DreamCity::Addresses::PlatesOf) are as many words as it has doors, each its own: no atlas of
	// words holds them. They are written from an atlas of their characters instead, apart from its words', each drawn once, in
	// the default face, in a cell of its own: a plate a quad of each character's cell, side by side as the pen moves along it.

	/** A cell of the atlas of plates, texels square; its width, texels; and the highest it grows, holding MostPlateGlyphs. */
	inline constexpr int32 PlateCell = 128;
	inline constexpr int32 PlateWidth = 1024;
	inline constexpr int32 MostPlateHeight = 1024;
	inline constexpr int32 MostPlateGlyphs = (PlateWidth / PlateCell) * (MostPlateHeight / PlateCell);

	/** What draws an atlas of plates: a city's whose fingerprint was taken by another is drawn again. */
	inline constexpr int32 PlateDrawer = 1;

	/** What a city's own child of a material its plates are drawn in is called: "<City>_Plates_<its name>". */
	inline const TCHAR* const PlatesSuffix = TEXT("_Plates");

	/** A city's atlas of plates: its texels, as an atlas of words's; its characters, sorted, those with a cell and the spaces;
	 *  and the characters it had no room for, in order. */
	struct DREAMCITYELEMENTS_API FPlateAtlas
	{
		int32 Width = 0;
		int32 Height = 0;
		TArray<uint8> Texels;
		TArray<FDreamCityPlateGlyph> Glyphs;
		TArray<FString> Left;
	};

	/**
	 * Lays out the characters of Texts, trimmed, each once, sorted: a space with no cell; every other in a cell of its own, in
	 * order, on a grid PlateWidth wide, rows from the top, as high as holds them -- PlateCell at least, a power of two, and
	 * MostPlateHeight at most: what that has no room for is Left. A character the default face cannot be read for is left out.
	 * Its texels not yet drawn.
	 */
	DREAMCITYELEMENTS_API FPlateAtlas LayPlates(TConstArrayView<FString> Texts);

	/** Draws the texels of an atlas of plates LayPlates laid out: each character in its cell as ShapeSign writes it alone, from
	 *  its outline, as an atlas of words's are drawn. */
	DREAMCITYELEMENTS_API void Draw(FPlateAtlas& Atlas);

	/** The glyph of Character among Glyphs, or none. */
	DREAMCITYELEMENTS_API const FDreamCityPlateGlyph* FindGlyph(TConstArrayView<FDreamCityPlateGlyph> Glyphs, const FString& Character);

	/** A character of a plate on its face: its glyph; how big the face writes its cell, cm a texel; the middle of its cell, on
	 *  the face, its middle at the origin, Y up; and the part of the cell the face shows, from Low to High. */
	struct FPlateQuad
	{
		const FDreamCityPlateGlyph* Glyph = nullptr;
		double Scale = 0.0;
		FVector2D Middle = FVector2D::ZeroVector;
		FVector2D Low = FVector2D::ZeroVector;
		FVector2D High = FVector2D::ZeroVector;
	};

	/**
	 * Text, trimmed, written on a face Face wide and high from Glyphs alone, along a line, as ShapeSign writes it in the default
	 * face: at the em it writes it at (DreamCity::Lettering::SignEm), each character's middle where the pen stands half its
	 * advance on, the line's middle at the face's -- each character but a space a quad of its cell, cut to the face. False where
	 * a character of it has no glyph among them, or it has none at all.
	 */
	DREAMCITYELEMENTS_API bool PlateQuads(const FString& Text, TConstArrayView<FDreamCityPlateGlyph> Glyphs, const FVector2D& Face, TArray<FPlateQuad>& Out);

	/** Where a point of a face falls in a quad's cell, 0 to 1 across it from the left and down it from the top. */
	DREAMCITYELEMENTS_API FVector2f PlateLocalAt(const FPlateQuad& Quad, const FVector2D& At);

	/** What an atlas of plates is drawn from: its characters and their cells, the default face's file as it is now, PlateDrawer
	 *  and the cells' sides. */
	DREAMCITYELEMENTS_API uint64 PlateFingerprint(TConstArrayView<FDreamCityPlateGlyph> Glyphs);

	/** The city's own children of Materials its plates are drawn in, each "<City>_Plates_<its name>" beside the city's asset --
	 *  "_2", "_3" after a name an earlier one took -- sorted by material, reading its atlas of plates. None for a city of no
	 *  package. */
	DREAMCITYELEMENTS_API TArray<FDreamCityWordMaterial> PlateMaterialsOf(const FString& City, TConstArrayView<FString> Materials);
}
