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
		// And the season's: "Seas", "onDr", "eamC", "it" and the parameter's number.
		const FName Seasons[] = { Season, Litter };
		for (int32 Index = 0; Index < UE_ARRAY_COUNT(Seasons); ++Index)
		{
			if (Seasons[Index] == Parameter)
			{
				return FGuid(0x53656173, 0x6F6E4472, 0x65616D43, 0x69740001 + Index);
			}
		}
		return FGuid();
	}

	float WrapSeason(const float Value)
	{
		const float Wrapped = Value - 4.0f * FMath::FloorToFloat(Value / 4.0f);
		return Wrapped >= 4.0f ? 0.0f : Wrapped;
	}

	float LitterOf(const float Value)
	{
		// None until autumn starts, all by its end, fewer through winter, none by spring.
		const float At = WrapSeason(Value);
		const FVector2f Points[] = { { 0.0f, 0.0f }, { 1.6f, 0.0f }, { 2.6f, 1.0f }, { 3.0f, 0.4f }, { 3.6f, 0.0f }, { 4.0f, 0.0f } };
		for (int32 Index = 1; Index < UE_ARRAY_COUNT(Points); ++Index)
		{
			if (At <= Points[Index].X)
			{
				const FVector2f& From = Points[Index - 1];
				const FVector2f& To = Points[Index];
				return FMath::Lerp(From.Y, To.Y, (At - From.X) / (To.X - From.X));
			}
		}
		return 0.0f;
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

		FAutoConsoleCommandWithWorldAndArgs SeasonCommand(
			TEXT("DreamCity.Season"),
			TEXT("Sets the season the library's materials draw the city's plants in: DreamCity.Season <Season> [Litter] -- Season 0 to 4 from the middle of ")
			TEXT("spring, Litter 0 to 1 (as the season leaves it, unless given); with nothing, says what they are."),
			FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
			{
				if (!World)
				{
					return;
				}
				if (!Args.IsEmpty())
				{
					UDreamCityWeatherLibrary::SetSeason(World, FCString::Atof(*Args[0]), Args.Num() < 2);
					if (Args.Num() >= 2)
					{
						UDreamCityWeatherLibrary::SetLitter(World, FCString::Atof(*Args[1]));
					}
				}
				UE_LOG(LogDreamCity, Display, TEXT("Dream City season: %.2f, litter %.2f"), UDreamCityWeatherLibrary::GetSeason(World), UDreamCityWeatherLibrary::GetLitter(World));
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

void UDreamCityWeatherLibrary::SetSeason(const UObject* WorldContext, const float Season, const bool bLitter)
{
	UMaterialParameterCollection* Collection = DreamCity::Weather::Collection();
	if (!Collection || !WorldContext)
	{
		return;
	}
	UObject* Context = const_cast<UObject*>(WorldContext);
	const float Wrapped = DreamCity::Weather::WrapSeason(Season);
	UKismetMaterialLibrary::SetScalarParameterValue(Context, Collection, DreamCity::Weather::Season, Wrapped);
	if (bLitter)
	{
		UKismetMaterialLibrary::SetScalarParameterValue(Context, Collection, DreamCity::Weather::Litter, DreamCity::Weather::LitterOf(Wrapped));
	}
}

void UDreamCityWeatherLibrary::SetLitter(const UObject* WorldContext, const float Litter)
{
	UMaterialParameterCollection* Collection = DreamCity::Weather::Collection();
	if (!Collection || !WorldContext)
	{
		return;
	}
	UKismetMaterialLibrary::SetScalarParameterValue(const_cast<UObject*>(WorldContext), Collection, DreamCity::Weather::Litter, FMath::Clamp(Litter, 0.0f, 1.0f));
}

float UDreamCityWeatherLibrary::GetSeason(const UObject* WorldContext)
{
	UMaterialParameterCollection* Collection = DreamCity::Weather::Collection();
	return Collection && WorldContext ? UKismetMaterialLibrary::GetScalarParameterValue(const_cast<UObject*>(WorldContext), Collection, DreamCity::Weather::Season)
		: DreamCity::Weather::DefaultSeason;
}

float UDreamCityWeatherLibrary::GetLitter(const UObject* WorldContext)
{
	UMaterialParameterCollection* Collection = DreamCity::Weather::Collection();
	return Collection && WorldContext ? UKismetMaterialLibrary::GetScalarParameterValue(const_cast<UObject*>(WorldContext), Collection, DreamCity::Weather::Litter) : 0.0f;
}

float UDreamCityWeatherLibrary::LitterOfSeason(const float Season)
{
	return DreamCity::Weather::LitterOf(Season);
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
