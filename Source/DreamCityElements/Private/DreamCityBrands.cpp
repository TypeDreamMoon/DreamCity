// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityBrands.h"

#include "DreamCityGrammarVM.h"
#include "DreamCityRandom.h"
#include "Misc/Paths.h"

namespace DreamCityBrandsPrivate
{
	/** A side of a street: the lots of a block along one road. */
	struct FSide
	{
		FDreamCityId Road;
		FDreamCityId Block;

		bool operator==(const FSide& Other) const
		{
			return Road == Other.Road && Block == Other.Block;
		}

		friend uint32 GetTypeHash(const FSide& Side)
		{
			return HashCombine(GetTypeHash(Side.Road), GetTypeHash(Side.Block));
		}
	};

	bool Before(const FDreamCityId& A, const FDreamCityId& B)
	{
		return A.Kind != B.Kind ? A.Kind < B.Kind : A.Value < B.Value;
	}

	/** What all the brands sell, in the order of their names: what a shop whose district says nothing draws from. */
	TArray<FName> SoldBy(const TConstArrayView<FDreamCityBrand> Brands)
	{
		TArray<FName> Everything;
		for (const FDreamCityBrand& Brand : Brands)
		{
			Everything.AddUnique(Brand.Category);
		}
		Everything.Sort(FNameLexicalLess());
		return Everything;
	}

	/** What a shop's lot draws to sell: from its district's Shops by weight, H(its seed, "brand/category"), or, where it says
	 *  none, from Everything alike; none where there is nothing to draw. */
	FName Drawn(const FDreamCityLot& Lot, const TConstArrayView<FName> Everything, const DreamCity::Brands::FShopsOf ShopsOf)
	{
		FDreamCityRandom Random(DreamCity::SeedFor(Lot.Seed, TEXT("brand/category")));
		const TArray<TPair<FName, double>>* Shops = ShopsOf(Lot);
		if (Shops && !Shops->IsEmpty())
		{
			TArray<double> Weights;
			for (const TPair<FName, double>& Shop : *Shops)
			{
				Weights.Add(Shop.Value);
			}
			const int32 Chosen = Random.Weighted(Weights);
			return Shops->IsValidIndex(Chosen) ? (*Shops)[Chosen].Key : NAME_None;
		}
		return Everything.IsEmpty() ? NAME_None : Everything[Random.RangeInt(0, Everything.Num() - 1)];
	}
}

namespace DreamCity::Brands
{
	void Assign(const TArrayView<FDreamCityLot> Lots, const TConstArrayView<FDreamCityBrand> Brands, const FShopsOf ShopsOf, const FDreamCitySettleRules* Settle)
	{
		using namespace DreamCityBrandsPrivate;
		// What all the brands sell, for a shop whose district says nothing.
		const TArray<FName> Everything = SoldBy(Brands);

		// The shops, each with what it sells, on its side of its street.
		TMap<FSide, TArray<int32>> Sides;
		TArray<FName> Sells;
		Sells.SetNum(Lots.Num());
		for (int32 Index = 0; Index < Lots.Num(); ++Index)
		{
			FDreamCityLot& Lot = Lots[Index];
			const TArray<TPair<FName, double>>* Shops = ShopsOf(Lot);
			const bool bSaid = Shops && !Shops->IsEmpty();
			if ((!bSaid && Lot.Use != DreamCity::Windows::ShopUse) || Lot.bInner || !Lot.FrontageEdge.IsValid() || Lot.Grammar.IsNone())
			{
				continue;
			}
			Lot.Values.Add(DreamCity::LotValues::Shops, 1.0);
			Sides.FindOrAdd({ Lot.FrontageEdge, Lot.Face }).Add(Index);
			// What it sells, drawn as CategoryOf draws it for a shop of no brand.
			Sells[Index] = DreamCityBrandsPrivate::Drawn(Lot, Everything, ShopsOf);
		}

		// Side by side, in the order of their identities; along each, in the lots' order along their road.
		TArray<FSide> Order;
		Sides.GetKeys(Order);
		Order.Sort([](const FSide& A, const FSide& B) { return A.Road != B.Road ? Before(A.Road, B.Road) : Before(A.Block, B.Block); });
		TMap<FString, int32> Stood;
		for (const FSide& Side : Order)
		{
			TArray<int32>& Along = Sides[Side];
			Along.Sort([&Lots](const int32 A, const int32 B) { return Lots[A].Ordinal != Lots[B].Ordinal ? Lots[A].Ordinal < Lots[B].Ordinal : Before(Lots[A].Id, Lots[B].Id); });
			// Its signs' band, from its identity.
			const uint64 Seed = DreamCity::SeedFor(DreamCity::SeedFor(Side.Road.Value, Side.Block), TEXT("brand/sign_band"));
			const int32 Steps = FMath::RoundToInt32((HighestBand - LowestBand) / 10.0) + 1;
			const double Band = LowestBand + 10.0 * static_cast<double>(Seed % static_cast<uint64>(Steps));
			int32 Previous = INDEX_NONE;
			for (const int32 Index : Along)
			{
				FDreamCityLot& Lot = Lots[Index];
				Lot.Values.Add(DreamCity::LotValues::SignBand, Band);
				// Its brands in an order of its own.
				TArray<TPair<uint64, int32>> Ranked;
				for (int32 Brand = 0; Brand < Brands.Num(); ++Brand)
				{
					if (Brands[Brand].Category == Sells[Index] && !Sells[Index].IsNone())
					{
						Ranked.Emplace(DreamCity::SeedFor(Lot.Seed, FString::Printf(TEXT("brand/%s"), *Brands[Brand].Name.ToString())), Brand);
					}
				}
				Ranked.Sort([](const TPair<uint64, int32>& A, const TPair<uint64, int32>& B) { return A.Key != B.Key ? A.Key < B.Key : A.Value < B.Value; });
				int32 Chosen = INDEX_NONE;
				FString Counted;
				for (const TPair<uint64, int32>& Each : Ranked)
				{
					const FDreamCityBrand& Brand = Brands[Each.Value];
					if (Each.Value == Previous)
					{
						continue;
					}
					// A shop that is no chain stands once along a road; a chain as its limit says, where the settle table has it.
					int32 Most = 1;
					FString Key = FString::Printf(TEXT("%s/road/%d:%llu"), *Brand.Name.ToString(), static_cast<int32>(Lot.FrontageEdge.Kind), Lot.FrontageEdge.Value);
					if (Brand.bChain)
					{
						const FDreamCitySettleLimit* Limit = Settle && !Brand.Limit.IsNone() ? Settle->FindLimit(Brand.Limit) : nullptr;
						if (!Limit)
						{
							Chosen = Each.Value;
							break;
						}
						const FDreamCityId Within = Limit->Per == EDreamCitySettlePer::District ? Lot.District : Limit->Per == EDreamCitySettlePer::Block ? Lot.Face
							: Limit->Per == EDreamCitySettlePer::Road ? Lot.FrontageEdge : Limit->Per == EDreamCitySettlePer::Street ? FDreamCityId(Lot.Face.Kind, DreamCity::SeedFor(Lot.FrontageEdge.Value, Lot.Face))
							: FDreamCityId();
						Most = Limit->Count;
						Key = FString::Printf(TEXT("%s/%s/%d:%llu"), *Brand.Name.ToString(), *Limit->Name.ToString(), static_cast<int32>(Within.Kind), Within.Value);
					}
					if (Stood.FindRef(Key) < Most)
					{
						Chosen = Each.Value;
						Counted = Key;
						break;
					}
				}
				if (Chosen != INDEX_NONE)
				{
					if (!Counted.IsEmpty())
					{
						++Stood.FindOrAdd(Counted);
					}
					Lot.Values.Add(DreamCity::LotValues::Brand, static_cast<double>(Chosen + 1));
				}
				Previous = Chosen;
			}
		}
	}

	const FDreamCityBrand* BrandOf(const FDreamCityLot& Lot, const TConstArrayView<FDreamCityBrand> Brands)
	{
		const int32 Index = FMath::RoundToInt32(Lot.Values.FindRef(DreamCity::LotValues::Brand)) - 1;
		return Brands.IsValidIndex(Index) ? &Brands[Index] : nullptr;
	}

	FName CategoryOf(const FDreamCityLot& Lot, const TConstArrayView<FDreamCityBrand> Brands, const FShopsOf ShopsOf)
	{
		using namespace DreamCityBrandsPrivate;
		if (Lot.Values.FindRef(DreamCity::LotValues::Shops) <= 0.0)
		{
			return NAME_None;
		}
		if (const FDreamCityBrand* Brand = BrandOf(Lot, Brands))
		{
			return Brand->Category;
		}
		return DreamCityBrandsPrivate::Drawn(Lot, SoldBy(Brands), ShopsOf);
	}

	FString FontFile(const EDreamCityBrandFont Font)
	{
		const TCHAR* Name = TEXT("DroidSansFallback.ttf");
		switch (Font)
		{
		case EDreamCityBrandFont::Sans: Name = TEXT("Roboto-Regular.ttf"); break;
		case EDreamCityBrandFont::Bold: Name = TEXT("Roboto-Bold.ttf"); break;
		case EDreamCityBrandFont::Condensed: Name = TEXT("Roboto-BoldCondensed.ttf"); break;
		case EDreamCityBrandFont::Light: Name = TEXT("Roboto-Light.ttf"); break;
		case EDreamCityBrandFont::Black: Name = TEXT("Roboto-Black.ttf"); break;
		case EDreamCityBrandFont::Italic: Name = TEXT("Roboto-Italic.ttf"); break;
		case EDreamCityBrandFont::Mono: Name = TEXT("DroidSansMono.ttf"); break;
		case EDreamCityBrandFont::CJK: break;
		}
		return FPaths::Combine(FPaths::EngineContentDir(), TEXT("Slate/Fonts"), Name);
	}

	FString FaceOf(const FDreamCityBrand& Brand)
	{
		return Brand.FontPath.IsEmpty() ? FontFile(Brand.Font) : Brand.FontPath;
	}
}
