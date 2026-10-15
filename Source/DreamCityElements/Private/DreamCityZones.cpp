// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityZones.h"

#include "DreamCityGeometry.h"
#include "DreamCityRandom.h"
#include "DreamCityZoning.h"

double FDreamCityZoneLength::Draw(FDreamCityRandom& Random) const
{
	return Random.Range(FMath::Min(Min, Max), FMath::Max(Min, Max));
}

double FDreamCityZoneShare::Draw(FDreamCityRandom& Random) const
{
	return FMath::Clamp(Random.Range(FMath::Min(Min, Max), FMath::Max(Min, Max)) / 100.0, 0.0, 1.0);
}

bool FDreamCityZone::Contains(const FVector2D& Point) const
{
	return Ring.Num() >= 3 && DreamCityGeometry::PointInRing(Point, Ring);
}

bool FDreamCityZone::Outranks(const FDreamCityZone& Other) const
{
	if (Priority != Other.Priority)
	{
		return Priority > Other.Priority;
	}
	const int32 ByPath = Path.Compare(Other.Path, ESearchCase::CaseSensitive);
	if (ByPath != 0)
	{
		return ByPath > 0;
	}
	return Object.Compare(Other.Object, ESearchCase::CaseSensitive) > 0;
}

FDreamCityZoning::FDreamCityZoning(const TConstArrayView<FDreamCityZone> Zones, const TConstArrayView<FDreamCityDistrictRules> Districts)
{
	for (const FDreamCityZone& Zone : Zones)
	{
		if (Zone.Ring.Num() < 3 || Zone.Rules.IsEmpty())
		{
			continue;
		}
		FHeard Each;
		Each.Zone = &Zone;
		if (Zone.Rules.bDistrict)
		{
			Each.District = Districts.IndexOfByPredicate([&Zone](const FDreamCityDistrictRules& District) { return District.Name == Zone.Rules.District; });
			if (Each.District == INDEX_NONE)
			{
				// It names a district the city does not have: it says nothing at all.
				continue;
			}
		}
		for (const FVector2D& Point : Zone.Ring)
		{
			Each.Bounds += Point;
		}
		Heard.Add(Each);
	}
	Heard.StableSort([](const FHeard& A, const FHeard& B) { return A.Zone->Outranks(*B.Zone); });
}

const FDreamCityZone* FDreamCityZoning::Find(const FVector2D& Point, bool FDreamCityZoneRules::* Enabled) const
{
	for (const FHeard& Each : Heard)
	{
		if ((Each.Zone->Rules.*Enabled) && Each.Bounds.IsInside(Point) && Each.Zone->Contains(Point))
		{
			return Each.Zone;
		}
	}
	return nullptr;
}

int32 FDreamCityZoning::DistrictAt(const FVector2D& Point) const
{
	for (const FHeard& Each : Heard)
	{
		if (Each.District != INDEX_NONE && Each.Bounds.IsInside(Point) && Each.Zone->Contains(Point))
		{
			return Each.District;
		}
	}
	return INDEX_NONE;
}
