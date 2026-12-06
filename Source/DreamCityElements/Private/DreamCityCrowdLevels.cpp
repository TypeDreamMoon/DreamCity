// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityCrowdLevels.h"
#include "DreamCityLife.h"

#include "DreamCityGrammarVM.h"
#include "DreamCityNight.h"

namespace DreamCity::CrowdLevels
{
	double Base(const FDreamCityCrowdLevels& Levels, const int32 Lanes, const double ShopsPer100m, const double HomesPer100m, const double ToStation, const double ToCrossing)
	{
		const double Street = 1.0 + (FMath::Max(Levels.Main, 0.0f) - 1.0) * FMath::Clamp((Lanes - 2) / 2.0, 0.0, 1.0);
		const double Doors = 1.0 + Levels.ShopDoors * FMath::Max(ShopsPer100m, 0.0) + Levels.HomeDoors * FMath::Max(HomesPer100m, 0.0);
		const double Station = 1.0 + Levels.Station * FMath::Max(1.0 - ToStation / StationReach, 0.0);
		const double Crossing = 1.0 + Levels.Crossing * FMath::Max(1.0 - ToCrossing / CrossingReach, 0.0);
		return Street * Doors * Station * Crossing;
	}

	double ShopsOpen(const double Hour)
	{
		const double Noon = DreamCity::Night::WindowShare(DreamCity::Windows::Shop, 12.0);
		return Noon > 0.0 ? FMath::Clamp(DreamCity::Night::WindowShare(DreamCity::Windows::Shop, Hour) / Noon, 0.0, 1.0) : 1.0;
	}

	double AtHour(const FDreamCityCrowdLevels& Levels, const int32 Shops, const double Hour)
	{
		const double Goes = FMath::Clamp(static_cast<double>(Levels.Night), 0.0, 1.0);
		return Shops > 0 ? (1.0 - Goes) + Goes * ShopsOpen(Hour) : 1.0;
	}

	double AtHour(const FDreamCityCrowdLevels& Levels, const TConstArrayView<uint32> Hours, const double Hour)
	{
		if (Hours.IsEmpty())
		{
			return 1.0;
		}
		int32 Open = 0;
		for (const uint32 Code : Hours)
		{
			Open += DreamCity::Life::IsOpenAt(Code, Hour) ? 1 : 0;
		}
		const double Goes = FMath::Clamp(static_cast<double>(Levels.Night), 0.0, 1.0);
		return (1.0 - Goes) + Goes * Open / Hours.Num();
	}
}
