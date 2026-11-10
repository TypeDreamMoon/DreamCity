// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityOverrides.h"

#include "DreamCityGrammarOutput.h"
#include "DreamCityLot.h"
#include "DreamCityPolygon.h"
#include "DreamCityReevaluation.h"

#if WITH_EDITOR
void UDreamCityOverrides::PostEditChangeProperty(FPropertyChangedEvent& Event)
{
	Super::PostEditChangeProperty(Event);
	if (Event.ChangeType != EPropertyChangeType::Interactive)
	{
		DreamCity::Reevaluation::MarkDirty(*this);
	}
}

void UDreamCityOverrides::PostEditUndo()
{
	Super::PostEditUndo();
	DreamCity::Reevaluation::MarkDirty(*this);
}
#endif

const FDreamCityLotOverride* UDreamCityOverrides::FindLot(const FDreamCityId& Lot) const
{
	return Lots.FindByPredicate([&Lot](const FDreamCityLotOverride& Override) { return Override.Lot == Lot; });
}

const FDreamCityInstanceOverride* UDreamCityOverrides::FindInstance(const FDreamCityId& Instance) const
{
	return Instances.FindByPredicate([&Instance](const FDreamCityInstanceOverride& Override) { return Override.Instance == Instance; });
}

const FDreamCityStationOverride* UDreamCityOverrides::FindStation(const FDreamCityId& Station) const
{
	return Stations.FindByPredicate([&Station](const FDreamCityStationOverride& Override) { return Override.Station == Station; });
}

FDreamCityStationOverride& UDreamCityOverrides::FindOrAddStation(const FDreamCityId& Station)
{
	if (FDreamCityStationOverride* Found = Stations.FindByPredicate([&Station](const FDreamCityStationOverride& Override) { return Override.Station == Station; }))
	{
		return *Found;
	}
	FDreamCityStationOverride& Added = Stations.AddDefaulted_GetRef();
	Added.Station = Station;
	return Added;
}

FDreamCityLotOverride& UDreamCityOverrides::FindOrAddLot(const FDreamCityId& Lot)
{
	if (FDreamCityLotOverride* Found = Lots.FindByPredicate([&Lot](const FDreamCityLotOverride& Override) { return Override.Lot == Lot; }))
	{
		return *Found;
	}
	FDreamCityLotOverride& Added = Lots.AddDefaulted_GetRef();
	Added.Lot = Lot;
	return Added;
}

FDreamCityInstanceOverride& UDreamCityOverrides::FindOrAddInstance(const FDreamCityId& Instance, const FDreamCityId& Lot)
{
	FDreamCityInstanceOverride* Found = Instances.FindByPredicate([&Instance](const FDreamCityInstanceOverride& Override) { return Override.Instance == Instance; });
	if (!Found)
	{
		Found = &Instances.AddDefaulted_GetRef();
		Found->Instance = Instance;
	}
	if (Lot.IsValid())
	{
		Found->Lot = Lot;
	}
	return *Found;
}

TMap<FDreamCityId, const FDreamCityLotOverride*> UDreamCityOverrides::LotsById() const
{
	TMap<FDreamCityId, const FDreamCityLotOverride*> Map;
	for (const FDreamCityLotOverride& Override : Lots)
	{
		Map.Add(Override.Lot, &Override);
	}
	return Map;
}

TMap<FDreamCityId, const FDreamCityInstanceOverride*> UDreamCityOverrides::InstancesById() const
{
	TMap<FDreamCityId, const FDreamCityInstanceOverride*> Map;
	for (const FDreamCityInstanceOverride& Override : Instances)
	{
		Map.Add(Override.Instance, &Override);
	}
	return Map;
}

namespace DreamCity
{
	FDreamCityOverrideAnchor AnchorOf(const FDreamCityLot& Lot)
	{
		FDreamCityOverrideAnchor Anchor;
		if (Lot.Polygon.Num() >= 3)
		{
			Anchor.bSet = true;
			Anchor.Where = FVector(DreamCity::Polygon::Centroid(Lot.Polygon), Lot.BaseZ);
			Anchor.Size = FMath::Abs(DreamCity::Polygon::SignedArea(Lot.Polygon));
			Anchor.District = Lot.District;
		}
		return Anchor;
	}

	FDreamCityOverrideAnchor AnchorOf(const FDreamCityGrammarInstance& Piece)
	{
		FDreamCityOverrideAnchor Anchor;
		Anchor.bSet = true;
		Anchor.Where = Piece.Transform.GetLocation();
		Anchor.Size = Piece.Transform.GetScale3D().GetAbsMax();
		Anchor.Slot = Piece.Slot.IsNone() ? FName(*Piece.Asset) : Piece.Slot;
		return Anchor;
	}

	bool SameAnchor(const FDreamCityOverrideAnchor& A, const FDreamCityOverrideAnchor& B)
	{
		return A.bSet == B.bSet && A.District == B.District && A.Slot == B.Slot && FVector::Distance(A.Where, B.Where) <= 100.0
			&& FMath::Abs(A.Size - B.Size) <= 0.01 * FMath::Max(FMath::Abs(A.Size), FMath::Abs(B.Size));
	}
}

namespace DreamCityOverridesPrivate
{
	/** Whether a size is between half and twice another. */
	bool AlikeInSize(const double Size, const double Was)
	{
		return Was > 0 ? Size >= Was * 0.5 && Size <= Was * 2.0 : Size <= 0;
	}
}

namespace DreamCity
{
	TMap<FDreamCityId, FDreamCityId> FollowLots(const UDreamCityOverrides& Overrides, const TConstArrayView<FDreamCityLot> Lots)
	{
		using namespace DreamCityOverridesPrivate;

		TMap<FDreamCityId, FDreamCityId> Out;
		TSet<FDreamCityId> Made;
		for (const FDreamCityLot& Lot : Lots)
		{
			Made.Add(Lot.Id);
		}
		TSet<FDreamCityId> Held;
		TArray<const FDreamCityLotOverride*> Gone;
		for (const FDreamCityLotOverride& Override : Overrides.Lots)
		{
			if (Made.Contains(Override.Lot))
			{
				Held.Add(Override.Lot);
			}
			else if (Override.Anchor.bSet)
			{
				Gone.Add(&Override);
			}
		}
		if (Gone.IsEmpty())
		{
			return Out;
		}
		Gone.Sort([](const FDreamCityLotOverride& A, const FDreamCityLotOverride& B) { return A.Lot < B.Lot; });
		TArray<FDreamCityOverrideAnchor> Anchors;
		Anchors.Reserve(Lots.Num());
		for (const FDreamCityLot& Lot : Lots)
		{
			Anchors.Add(AnchorOf(Lot));
		}
		for (const FDreamCityLotOverride* Override : Gone)
		{
			const FDreamCityOverrideAnchor& Was = Override->Anchor;
			int32 Best = INDEX_NONE;
			double Nearest = LotAnchorReach;
			for (int32 Index = 0; Index < Lots.Num(); ++Index)
			{
				const FDreamCityOverrideAnchor& Here = Anchors[Index];
				if (!Here.bSet || Here.District != Was.District || Held.Contains(Lots[Index].Id) || !AlikeInSize(Here.Size, Was.Size))
				{
					continue;
				}
				const double Distance = FVector2D::Distance(FVector2D(Here.Where), FVector2D(Was.Where));
				if (Distance < Nearest || (Distance == Nearest && Best != INDEX_NONE && Lots[Index].Id < Lots[Best].Id) || (Distance == Nearest && Best == INDEX_NONE))
				{
					Nearest = Distance;
					Best = Index;
				}
			}
			if (Best != INDEX_NONE)
			{
				Out.Add(Override->Lot, Lots[Best].Id);
				Held.Add(Lots[Best].Id);
			}
		}
		return Out;
	}

	TMap<FDreamCityId, FDreamCityId> FollowPieces(const UDreamCityOverrides& Overrides, const TConstArrayView<FDreamCityLot> Lots,
		const TConstArrayView<FDreamCityGrammarOutput> Buildings, const TMap<FDreamCityId, FDreamCityId>& LotsFollowed)
	{
		using namespace DreamCityOverridesPrivate;

		TMap<FDreamCityId, FDreamCityId> Out;
		TSet<FDreamCityId> Made;
		TMap<FDreamCityId, int32> LotIndex;
		const int32 Count = FMath::Min(Lots.Num(), Buildings.Num());
		for (int32 Lot = 0; Lot < Count; ++Lot)
		{
			LotIndex.Add(Lots[Lot].Id, Lot);
			for (const FDreamCityGrammarInstance& Piece : Buildings[Lot].Instances)
			{
				Made.Add(Piece.Instance);
			}
		}
		TSet<FDreamCityId> Held;
		TArray<const FDreamCityInstanceOverride*> Gone;
		for (const FDreamCityInstanceOverride& Override : Overrides.Instances)
		{
			if (Made.Contains(Override.Instance))
			{
				Held.Add(Override.Instance);
			}
			else if (Override.Anchor.bSet)
			{
				Gone.Add(&Override);
			}
		}
		if (Gone.IsEmpty())
		{
			return Out;
		}
		Gone.Sort([](const FDreamCityInstanceOverride& A, const FDreamCityInstanceOverride& B) { return A.Instance < B.Instance; });
		// The pieces of each slot, by lot and place in it.
		TMap<FName, TArray<TPair<int32, int32>>> BySlot;
		for (int32 Lot = 0; Lot < Count; ++Lot)
		{
			const TArray<FDreamCityGrammarInstance>& Pieces = Buildings[Lot].Instances;
			for (int32 Piece = 0; Piece < Pieces.Num(); ++Piece)
			{
				BySlot.FindOrAdd(Pieces[Piece].Slot.IsNone() ? FName(*Pieces[Piece].Asset) : Pieces[Piece].Slot).Emplace(Lot, Piece);
			}
		}
		for (const FDreamCityInstanceOverride* Override : Gone)
		{
			const FDreamCityOverrideAnchor& Was = Override->Anchor;
			const TArray<TPair<int32, int32>>* Candidates = BySlot.Find(Was.Slot);
			if (!Candidates)
			{
				continue;
			}
			// On the lot it stood on, or the one that lot's override follows; else on any.
			int32 OnLot = INDEX_NONE;
			if (Override->Lot.IsValid())
			{
				const int32* Still = LotIndex.Find(Override->Lot);
				const FDreamCityId* Followed = Still ? nullptr : LotsFollowed.Find(Override->Lot);
				const int32* Now = Followed ? LotIndex.Find(*Followed) : nullptr;
				OnLot = Still ? *Still : Now ? *Now : INDEX_NONE;
			}
			const FDreamCityGrammarInstance* Best = nullptr;
			double Nearest = PieceAnchorReach;
			for (const TPair<int32, int32>& Candidate : *Candidates)
			{
				if (OnLot != INDEX_NONE && Candidate.Key != OnLot)
				{
					continue;
				}
				const FDreamCityGrammarInstance& Piece = Buildings[Candidate.Key].Instances[Candidate.Value];
				if (Held.Contains(Piece.Instance) || !AlikeInSize(Piece.Transform.GetScale3D().GetAbsMax(), Was.Size))
				{
					continue;
				}
				const double Distance = FVector::Distance(Piece.Transform.GetLocation(), Was.Where);
				if (Distance < Nearest || (Distance == Nearest && (!Best || Piece.Instance < Best->Instance)))
				{
					Nearest = Distance;
					Best = &Piece;
				}
			}
			if (Best)
			{
				Out.Add(Override->Instance, Best->Instance);
				Held.Add(Best->Instance);
			}
		}
		return Out;
	}
}
