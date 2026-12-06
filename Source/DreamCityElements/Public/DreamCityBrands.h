// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityGrammarIR.h"
#include "DreamCityLot.h"

// A city's shops and their brands (City.md, Shops and brands). A lot on a street has a shop on its ground floor where it is
// for Shop or its district says what its shops sell (Shops); each shop is of a brand of the city's brands table (Brands)
// that sells what it draws, its neighbours along its side of the street of others, a chain standing no more often than its
// limit lets. The lot says so to its grammar -- lot.shops, lot.brand, lot.sign_band -- and its signs are written with its
// brand's word, face and colour (DreamCity::LetterSigns).

namespace DreamCity::Brands
{
	/** The sign band's height, from a street side's identity: one of these, 10 cm apart. */
	inline constexpr double LowestBand = 300.0;
	inline constexpr double HighestBand = 450.0;

	/** What a lot's shops sell, by weight: its district's Shops; null or empty for none said. */
	using FShopsOf = TFunctionRef<const TArray<TPair<FName, double>>*(const FDreamCityLot&)>;

	/**
	 * Gives each lot on a street that has a building and is for Shop, or whose district says what its shops sell, its shops:
	 * lot.shops 1, lot.sign_band its side of the street's, and of Brands -- empty for none -- lot.brand. What it sells it
	 * draws from its district's Shops by weight, H(its seed, "brand/category"), or, where it says none, from all Brands sell
	 * alike. Along each side of each street -- the lots of a block along one road, by their order along it -- each takes the
	 * first of the brands that sell it, in an order of its own, H(its seed, "brand/<name>"), that is not the brand of the shop
	 * before it and has not stood its limit: a brand that is no chain stands once along a road, a chain as often as its Limit
	 * in Settle lets in each city, district, block, road or street -- counted side by side, in their order -- and as often as
	 * it likes with none. A shop no brand is left for has none. All of it from identities, so a lot is a brand's every time.
	 */
	DREAMCITYELEMENTS_API void Assign(TArrayView<FDreamCityLot> Lots, TConstArrayView<FDreamCityBrand> Brands, FShopsOf ShopsOf,
		const FDreamCitySettleRules* Settle);

	/** The brand Lot's shops are of, as Assign gave it; null for none. */
	DREAMCITYELEMENTS_API const FDreamCityBrand* BrandOf(const FDreamCityLot& Lot, TConstArrayView<FDreamCityBrand> Brands);

	/**
	 * What Lot's shops sell, an open name of the brands table's (FDreamCityBrand::Category): its brand's, where it has one; else
	 * what Assign drew it to sell -- from its district's Shops by weight, H(its seed, "brand/category"), or, where it says none,
	 * from all Brands sell alike -- the same draw, so a shop no brand was left for still sells what it drew. None for a lot of no
	 * shops (lot.shops). What its hours, its room's depth and its room's furniture go by (City.md, Shops and brands).
	 */
	DREAMCITYELEMENTS_API FName CategoryOf(const FDreamCityLot& Lot, TConstArrayView<FDreamCityBrand> Brands, FShopsOf ShopsOf);

	/** The font file a face writes with: the engine's Roboto TTFs, Droid Sans Mono and Droid Sans Fallback. */
	DREAMCITYELEMENTS_API FString FontFile(EDreamCityBrandFont Font);

	/** The face a brand's signs are written in: the file its table names, as written (DreamCity::Lettering::IsFileFace), or
	 *  its engine face's (FontFile). */
	DREAMCITYELEMENTS_API FString FaceOf(const FDreamCityBrand& Brand);
}
