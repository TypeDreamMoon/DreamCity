// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityOverrides.h"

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
