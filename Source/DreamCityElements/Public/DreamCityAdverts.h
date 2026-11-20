// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityBuildings.h"
#include "DreamCityGrammarIR.h"
#include "DreamCityGrammarOutput.h"
#include "DreamCityLot.h"

// A city's advertisements (City.md, Adverts; Grammar.md, Ads). On each face a grammar or a profile marks point("ad"), a picture
// of the city's adverts tables: one whose shape the face's is near, of the brand its Ad says, chosen from the point's identity
// alone and kept off the brand of another face of the same building or piece of street near it. It is drawn as two triangles
// just in front of the face, in its atlas's material, showing as much of the picture's middle as the face's proportions hold,
// and its brand's word is written over it where its ad says, in its brand's face and the ad's ink.

namespace DreamCity::Adverts
{
	/** How far in front of its face a picture is drawn, and its words, cm. */
	inline constexpr double PictureLift = 0.5;
	inline constexpr double WordsLift = 1.0;

	/** How far apart a face's proportions and a picture's may be -- the size of the log of their ratio -- for the face to show
	 *  it: where the face is the wider, ShapeTolerance, the picture's words at its top or bottom kept on it, so a square face
	 *  shows no 2:3 poster; where it is the narrower, NarrowTolerance, the middle of the picture across, at least 61% of it.
	 *  A poster's 2:3 face shows no 2:1 billboard; a shelter's lightbox, 0.59, a 2:3 poster, and its end, 0.41, too. */
	inline constexpr double ShapeTolerance = 0.35;
	inline constexpr double NarrowTolerance = 0.5;

	/** How near a picture's proportions must be the shape a face says it shows alone (point("ad", Shape = (3, 1))): within a
	 *  hundredth. */
	inline constexpr double ShapeExact = 0.01;

	/** How near another face of the same building or piece of street stands, cm, to keep a face off its brand. */
	inline constexpr double Neighbours = 1000.0;

	/** What an ad's words are drawn in: printed, or lit from behind as its picture is. */
	inline constexpr const TCHAR* WordsMaterial = TEXT("/DreamCity/Kits/Materials/MI_AdWords");
	inline constexpr const TCHAR* LitWordsMaterial = TEXT("/DreamCity/Kits/Materials/MI_AdWordsLit");

	/** The adverts tables of Named a city shows: those Find finds that are adverts tables of the brands table Brands, in the
	 *  order named; none where Brands is none. */
	DREAMCITYELEMENTS_API TArray<FDreamCityAdverts> TablesOf(TConstArrayView<FName> Named, FName Brands, TFunctionRef<const FDreamCityGrammarIR*(FName)> Find);

	/** What a table's pictures are drawn in on a face lit so: the material beside its atlas, MI_<atlas>_Paper, _Back or
	 *  _Front, as DreamCityAdAtlas makes them. */
	DREAMCITYELEMENTS_API FString MaterialOf(const FDreamCityAdverts& Table, EDreamCityAdLit Lit);

	/** An ad's picture's proportions, width over height: its Shape, else its cells' own in a square atlas. */
	DREAMCITYELEMENTS_API double ShapeOf(const FDreamCityAdverts& Table, const FDreamCityAd& Ad);

	/**
	 * Which picture each of Points shows, by its place among them: of each that is an ad's face (Grammar::AdTag) with a Size,
	 * of the ads of Tables of a brand of Brands whose shape is near enough the face's (ShapeTolerance, NarrowTolerance) -- or is
	 * the shape the point says it shows alone (FDreamCityGrammarPoint::AdShape, ShapeExact) -- those its Ad says --
	 * Shop's brand's where it says Shop and there is one, else any -- the one H(its identity, "ad") draws, not of the brand of
	 * an earlier face among Points within Neighbours where another is left, and of its versions H(its identity, "ad/version")'s.
	 * None for any other point, or where no ad fits it.
	 */
	DREAMCITYELEMENTS_API TArray<FDreamCityAdPick> Choose(TConstArrayView<FDreamCityGrammarPoint> Points, const FDreamCityBrand* Shop, TConstArrayView<FDreamCityAdverts> Tables,
		TConstArrayView<FDreamCityBrand> Brands);

	/**
	 * Point's picture, as Pick says: two triangles PictureLift in front of the face, upright, facing the point's way, as wide
	 * and high as its Size, in MaterialOf its table for its Lit; each corner's place on the picture its middle as the face's
	 * proportions hold, the cell of the version shown and of the next, its span and H(its identity, "ad/turn") as a random;
	 * and its brand's word written WordsLift in front of it over the ad's Words, in its brand's face -- Droid Sans Fallback
	 * where the face has no glyph for all of it -- and the ad's Ink, in LitWordsMaterial where it is lit from behind, else
	 * WordsMaterial. False, drawing nothing, for no pick or an upright face. Characters no font has go into OutMissing.
	 *
	 * Where Cells -- its city's atlas of words -- is not empty, each corner also keeps where it falls in the cell its word is
	 * drawn in and the cell, and the ad's Ink (FDreamCityAdvert::bWordsLaid); a word Cells has is not written over it, the
	 * picture's material drawing it from the atlas. A word along a line is written by its line among Shaped where it has one,
	 * as the engine shaped it (DreamCity::Lettering::ShapeWithEngine). A word in a file face (DreamCity::Lettering::IsFileFace)
	 * is written from its cell alone, its font not read, or not at all where Cells has it not.
	 *
	 * An ad of texts (FDreamCityAd::Texts) writes them in place of its brand's word: each in its box over the picture, as
	 * much of it as the face shows, its lines -- or its brand's word -- at one size, the largest its box holds, a line Leading
	 * ems from the next, along a line from the top or upright from the right, standing Align along the way they run, each a
	 * quad of its cell WordsLift in front of the picture in DreamCity::Words::PrintMaterial, or PrintLitMaterial where the face
	 * is lit from behind, in the text's ink or the ad's; its rule a solid quad along the side it says, RuleGap ems off its
	 * lines, RuleWeight thick, as long as RuleLength of the picture or its longest line, standing as they do. A line in a
	 * file face the atlas has not is not written; one of an engine face, along a line, is written as triangles.
	 */
	DREAMCITYELEMENTS_API bool Draw(const FDreamCityGrammarPoint& Point, const FDreamCityAdPick& Pick, TConstArrayView<FDreamCityAdverts> Tables, TConstArrayView<FDreamCityBrand> Brands,
		FDreamCityAdvert& Out, FString* OutMissing = nullptr, TConstArrayView<FDreamCityWordCell> Cells = TConstArrayView<FDreamCityWordCell>(),
		TConstArrayView<FDreamCityShapedLine> Shaped = TConstArrayView<FDreamCityShapedLine>());

	/** The word Draw writes over Point's picture as Pick says, in its face, along a line or upright as Draw writes it; false
	 *  where it writes none. */
	DREAMCITYELEMENTS_API bool WordOf(const FDreamCityGrammarPoint& Point, const FDreamCityAdPick& Pick, TConstArrayView<FDreamCityAdverts> Tables, TConstArrayView<FDreamCityBrand> Brands,
		DreamCity::Words::FWord& Out);

	/** The words written over the pictures of the ads' faces among Points as Choose chooses them for Shop's brand -- their
	 *  brands' and their texts' lines -- added to Out: what its city's atlas of words is drawn of; to OutMaterials, what every
	 *  picture among them is drawn in; and to OutTexts, each line of a text with what it is printed in. */
	DREAMCITYELEMENTS_API void WordsOf(TConstArrayView<FDreamCityGrammarPoint> Points, const FDreamCityBrand* Shop, TConstArrayView<FDreamCityAdverts> Tables,
		TConstArrayView<FDreamCityBrand> Brands, TArray<DreamCity::Words::FWord>& Out, TArray<FString>* OutMaterials = nullptr,
		TArray<TPair<DreamCity::Words::FWord, FString>>* OutTexts = nullptr);

	/** What an ad's texts are known by to a localization: its Id where it says one, else its brand. */
	DREAMCITYELEMENTS_API FName KeyOf(const FDreamCityAd& Ad);

	/** The pictures on a lot's ads' faces among Points: chosen, its shops' brand (DreamCity::Brands) the one Shop shows, and
	 *  drawn, in their order, their words of Cells read from its city's atlas of words, their words along a line by their lines
	 *  among Shaped. */
	DREAMCITYELEMENTS_API TArray<FDreamCityAdvert> AdvertSigns(const FDreamCityLot& Lot, TConstArrayView<FDreamCityGrammarPoint> Points, TConstArrayView<FDreamCityAdverts> Tables,
		TConstArrayView<FDreamCityBrand> Brands, FString* OutMissing = nullptr, TConstArrayView<FDreamCityWordCell> Cells = TConstArrayView<FDreamCityWordCell>(),
		TConstArrayView<FDreamCityShapedLine> Shaped = TConstArrayView<FDreamCityShapedLine>());

	/** The brand whose picture a face shows -- the ad Ad of Tables' Table, as the asset keeps them (FDreamCityPoint::AdTable,
	 *  Ad; FDreamCityExpansion::Adverts, Brands) -- for what else stands on the face, a live page over a screen, to show the
	 *  same. None where it shows none. */
	DREAMCITYELEMENTS_API const FDreamCityBrand* BrandOf(TConstArrayView<FDreamCityAdverts> Tables, TConstArrayView<FDreamCityBrand> Brands, int32 Table, int32 Ad);
}
