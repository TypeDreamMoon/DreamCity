// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityData.h"
#include "DreamCityOverrides.h"
#include "DreamCityProject.h"

namespace DreamCitySurvivalPrivate
{
	template <typename ItemType>
	FDreamCityKept Keep(const TArray<ItemType>& Before, const TSet<FDreamCityId>& After)
	{
		FDreamCityKept Kept;
		Kept.Before = Before.Num();
		for (const ItemType& Item : Before)
		{
			Kept.Kept += After.Contains(Item.Id) ? 1 : 0;
		}
		return Kept;
	}

	template <typename ItemType>
	TSet<FDreamCityId> IdsOf(const TArray<ItemType>& Items)
	{
		TSet<FDreamCityId> Ids;
		Ids.Reserve(Items.Num());
		for (const ItemType& Item : Items)
		{
			Ids.Add(Item.Id);
		}
		return Ids;
	}

	FString Percent(const FDreamCityKept& Kept)
	{
		const double Rate = 100.0 * Kept.Rate();
		return Kept.Kept == Kept.Before ? FString(TEXT("100%")) : FString::Printf(TEXT("%.1f%%"), FMath::Min(Rate, 99.9));
	}

	const TCHAR* Describe(const EDreamCityOverrideLoss Loss)
	{
		switch (Loss)
		{
		case EDreamCityOverrideLoss::BlockGone:    return TEXT("block gone");
		case EDreamCityOverrideLoss::LotCutAgain:  return TEXT("lot cut again");
		case EDreamCityOverrideLoss::LotGone:      return TEXT("lot gone");
		case EDreamCityOverrideLoss::GrownWithout: return TEXT("building grown without it");
		default:                                   return TEXT("not in the last bake");
		}
	}
}

int32 FDreamCitySurvival::LostTo(const EDreamCityOverrideLoss Loss) const
{
	int32 Count = 0;
	for (const TPair<FDreamCityId, EDreamCityOverrideLoss>& Entry : Lost)
	{
		Count += Entry.Value == Loss ? 1 : 0;
	}
	return Count;
}

FString FDreamCitySurvival::ToString() const
{
	using namespace DreamCitySurvivalPrivate;
	FString Text = FString::Printf(TEXT("made again %s of %d blocks, %s of %d lots, %s of %d pieces, %s of %d nodes, %s of %d sub-edges"),
		*Percent(Blocks), Blocks.Before, *Percent(Lots), Lots.Before, *Percent(Pieces), Pieces.Before, *Percent(Nodes), Nodes.Before, *Percent(SubEdges), SubEdges.Before);
	if (Overrides.Before > 0)
	{
		Text += FString::Printf(TEXT("; %d of %d overrides"), Overrides.Kept, Overrides.Before);
		TArray<FString> Why;
		for (const EDreamCityOverrideLoss Loss : { EDreamCityOverrideLoss::BlockGone, EDreamCityOverrideLoss::LotCutAgain, EDreamCityOverrideLoss::LotGone,
			EDreamCityOverrideLoss::GrownWithout, EDreamCityOverrideLoss::NotBaked })
		{
			if (const int32 Count = LostTo(Loss))
			{
				Why.Add(FString::Printf(TEXT("%d %s"), Count, Describe(Loss)));
			}
		}
		if (!Why.IsEmpty())
		{
			Text += FString::Printf(TEXT(" (lost: %s)"), *FString::Join(Why, TEXT(", ")));
		}
	}
	return Text;
}

namespace DreamCity::Project
{
	using namespace DreamCitySurvivalPrivate;

	FDreamCitySurvival Survival(const UDreamCityData& Before, const FDreamCityBuiltCity& After, const UDreamCityOverrides* Overrides)
	{
		const FDreamCityLayout& Layout = After.Layout;
		FDreamCitySurvival Out;
		const TSet<FDreamCityId> Blocks = IdsOf(Layout.Blocks);
		const TSet<FDreamCityId> Lots = IdsOf(Layout.Lots);
		Out.Nodes = Keep(Before.Network.Nodes, IdsOf(Layout.Network.Nodes));
		Out.SubEdges = Keep(Before.Network.SubEdges, IdsOf(Layout.Network.SubEdges));
		Out.Blocks = Keep(Before.Blocks, Blocks);
		Out.Lots = Keep(Before.Lots, Lots);

		// The pieces made now, and where the bake put each piece it made: the lot it stood on.
		TSet<FDreamCityId> Pieces;
		for (const FDreamCityGrammarOutput& Building : After.Buildings)
		{
			for (const FDreamCityGrammarInstance& Instance : Building.Instances)
			{
				Pieces.Add(Instance.Instance);
			}
		}
		TMap<FDreamCityId, FDreamCityId> LotOfPiece;
		const auto Place = [&Out, &Pieces, &LotOfPiece](const TArray<FDreamCityInstanceGroup>& Groups)
		{
			for (const FDreamCityInstanceGroup& Group : Groups)
			{
				for (int32 Index = 0; Index < Group.Instances.Num(); ++Index)
				{
					LotOfPiece.Add(Group.Instances[Index], Group.Lots.IsValidIndex(Index) ? Group.Lots[Index] : FDreamCityId());
					++Out.Pieces.Before;
					Out.Pieces.Kept += Pieces.Contains(Group.Instances[Index]) ? 1 : 0;
				}
			}
		};
		Place(Before.Instances);
		for (const FDreamCityDetachedLot& Detached : Before.Detached)
		{
			Place(Detached.Instances);
		}
		if (!Overrides)
		{
			return Out;
		}

		TMap<FDreamCityId, FDreamCityId> BlockOfLot;
		for (const FDreamCityLot& Lot : Before.Lots)
		{
			BlockOfLot.Add(Lot.Id, Lot.Face);
		}
		const auto LotLoss = [&Blocks, &BlockOfLot](const FDreamCityId& Lot)
		{
			const FDreamCityId* Block = BlockOfLot.Find(Lot);
			return !Block ? EDreamCityOverrideLoss::NotBaked : Blocks.Contains(*Block) ? EDreamCityOverrideLoss::LotCutAgain : EDreamCityOverrideLoss::BlockGone;
		};
		for (const FDreamCityLotOverride& Override : Overrides->Lots)
		{
			++Out.Overrides.Before;
			if (Lots.Contains(Override.Lot))
			{
				++Out.Overrides.Kept;
				continue;
			}
			Out.Lost.Emplace(Override.Lot, LotLoss(Override.Lot));
		}
		for (const FDreamCityInstanceOverride& Override : Overrides->Instances)
		{
			++Out.Overrides.Before;
			if (Pieces.Contains(Override.Instance))
			{
				++Out.Overrides.Kept;
				continue;
			}
			FDreamCityId Lot = Override.Lot;
			if (!Lot.IsValid())
			{
				Lot = LotOfPiece.FindRef(Override.Instance);
			}
			Out.Lost.Emplace(Override.Instance, !Lot.IsValid() ? EDreamCityOverrideLoss::NotBaked
				: Lots.Contains(Lot) ? EDreamCityOverrideLoss::GrownWithout : EDreamCityOverrideLoss::LotGone);
		}
		return Out;
	}
}
