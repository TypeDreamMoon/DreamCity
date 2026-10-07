// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityOverrides.h"

const FDreamCityLotOverride* UDreamCityOverrides::FindLot(const FDreamCityId& Lot) const
{
	return Lots.FindByPredicate([&Lot](const FDreamCityLotOverride& Override) { return Override.Lot == Lot; });
}

const FDreamCityInstanceOverride* UDreamCityOverrides::FindInstance(const FDreamCityId& Instance) const
{
	return Instances.FindByPredicate([&Instance](const FDreamCityInstanceOverride& Override) { return Override.Instance == Instance; });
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

FDreamCityInstanceOverride& UDreamCityOverrides::FindOrAddInstance(const FDreamCityId& Instance)
{
	if (FDreamCityInstanceOverride* Found = Instances.FindByPredicate([&Instance](const FDreamCityInstanceOverride& Override) { return Override.Instance == Instance; }))
	{
		return *Found;
	}
	FDreamCityInstanceOverride& Added = Instances.AddDefaulted_GetRef();
	Added.Instance = Instance;
	return Added;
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
