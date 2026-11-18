// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityWeather.h"

#include "DreamCityLog.h"
#include "DreamCityNight.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialParameterCollection.h"

namespace DreamCity::Weather
{
	FGuid ParameterId(const FName Parameter)
	{
		// "Weat", "herD", "ream", "Cit" and the parameter's number: Night's is "Nigh", "tDre", "amCi", "ty" and 1.
		const FName Names[] = { Wetness, Snow, Puddles };
		for (int32 Index = 0; Index < UE_ARRAY_COUNT(Names); ++Index)
		{
			if (Names[Index] == Parameter)
			{
				return FGuid(0x57656174, 0x68657244, 0x7265616D, 0x43697401 + Index);
			}
		}
		return FGuid();
	}

	namespace
	{
		UMaterialParameterCollection* Collection()
		{
			return LoadObject<UMaterialParameterCollection>(nullptr, DreamCity::Night::CollectionPath);
		}

		FAutoConsoleCommandWithWorldAndArgs WeatherCommand(
			TEXT("DreamCity.Weather"),
			TEXT("Sets the weather the library's materials draw the city in: DreamCity.Weather <Wetness> [Snow] [Puddles], each 0 to 1; ")
			TEXT("with nothing, says what it is."),
			FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
			{
				if (!World)
				{
					return;
				}
				FDreamCityWeather Weather = UDreamCityWeatherLibrary::GetWeather(World);
				if (!Args.IsEmpty())
				{
					float* const Values[] = { &Weather.Wetness, &Weather.Snow, &Weather.Puddles };
					for (int32 Index = 0; Index < Args.Num() && Index < UE_ARRAY_COUNT(Values); ++Index)
					{
						*Values[Index] = FCString::Atof(*Args[Index]);
					}
					UDreamCityWeatherLibrary::SetWeather(World, Weather);
					Weather = UDreamCityWeatherLibrary::GetWeather(World);
				}
				UE_LOG(LogDreamCity, Display, TEXT("Dream City weather: wetness %.2f, snow %.2f, puddles %.2f"), Weather.Wetness, Weather.Snow, Weather.Puddles);
			}));
	}
}

void UDreamCityWeatherLibrary::SetWeather(const UObject* WorldContext, const FDreamCityWeather& Weather)
{
	UMaterialParameterCollection* Collection = DreamCity::Weather::Collection();
	if (!Collection || !WorldContext)
	{
		return;
	}
	UObject* Context = const_cast<UObject*>(WorldContext);
	UKismetMaterialLibrary::SetScalarParameterValue(Context, Collection, DreamCity::Weather::Wetness, FMath::Clamp(Weather.Wetness, 0.0f, 1.0f));
	UKismetMaterialLibrary::SetScalarParameterValue(Context, Collection, DreamCity::Weather::Snow, FMath::Clamp(Weather.Snow, 0.0f, 1.0f));
	UKismetMaterialLibrary::SetScalarParameterValue(Context, Collection, DreamCity::Weather::Puddles, FMath::Clamp(Weather.Puddles, 0.0f, 1.0f));
}

FDreamCityWeather UDreamCityWeatherLibrary::GetWeather(const UObject* WorldContext)
{
	FDreamCityWeather Weather;
	UMaterialParameterCollection* Collection = DreamCity::Weather::Collection();
	if (!Collection || !WorldContext)
	{
		return Weather;
	}
	UObject* Context = const_cast<UObject*>(WorldContext);
	Weather.Wetness = UKismetMaterialLibrary::GetScalarParameterValue(Context, Collection, DreamCity::Weather::Wetness);
	Weather.Snow = UKismetMaterialLibrary::GetScalarParameterValue(Context, Collection, DreamCity::Weather::Snow);
	Weather.Puddles = UKismetMaterialLibrary::GetScalarParameterValue(Context, Collection, DreamCity::Weather::Puddles);
	return Weather;
}
