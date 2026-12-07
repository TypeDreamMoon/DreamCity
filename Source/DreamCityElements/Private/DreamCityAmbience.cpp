// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityAmbience.h"

#include "DreamCityLog.h"
#include "DreamCityNight.h"
#include "Engine/World.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialParameterCollection.h"

namespace DreamCityAmbiencePrivate
{
	UMaterialParameterCollection* Collection()
	{
		return LoadObject<UMaterialParameterCollection>(nullptr, DreamCity::Night::CollectionPath);
	}
}

UDreamCityAmbienceSubsystem* UDreamCityAmbienceSubsystem::Get(const UObject* Context)
{
	const UWorld* World = Context ? Context->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UDreamCityAmbienceSubsystem>() : nullptr;
}

void UDreamCityAmbienceSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	const UDreamCityAmbienceDefaults* Defaults = GetDefault<UDreamCityAmbienceDefaults>();
	Current = Defaults->Default;
	GameClockHour = FMath::Clamp(Defaults->GameClockHour, 0.0f, 24.0f);
}

void UDreamCityAmbienceSubsystem::PostInitialize()
{
	Super::PostInitialize();
	// The world's collection is there by now: what the parts turned off from the start stand at.
	Apply(Current, /*bFirst*/ true);
}

void UDreamCityAmbienceSubsystem::SetAmbience(const FDreamCityAmbience& Ambience)
{
	if (Ambience == Current)
	{
		return;
	}
	const FDreamCityAmbience Was = Current;
	Current = Ambience;
	Current.FixedSeason = DreamCity::Weather::WrapSeason(Current.FixedSeason);
	Apply(Was, /*bFirst*/ false);
	OnChangedNative.Broadcast(Current, Was);
	OnChanged.Broadcast(Current, Was);
}

void UDreamCityAmbienceSubsystem::SetGameClockHour(const float Hour)
{
	GameClockHour = FMath::Clamp(Hour, 0.0f, 24.0f);
}

void UDreamCityAmbienceSubsystem::Apply(const FDreamCityAmbience& Was, const bool bFirst)
{
	UWorld* World = GetWorld();
	UMaterialParameterCollection* Collection = DreamCityAmbiencePrivate::Collection();
	if (!World || !Collection)
	{
		return;
	}
	auto Scalar = [World, Collection](const FName Name) { return UKismetMaterialLibrary::GetScalarParameterValue(World, Collection, Name); };
	auto SetScalar = [World, Collection](const FName Name, const float Value) { UKismetMaterialLibrary::SetScalarParameterValue(World, Collection, Name, Value); };
	auto SetWind = [World, Collection](const FVector& Wind)
	{
		UKismetMaterialLibrary::SetVectorParameterValue(World, Collection, DreamCity::Weather::Wind,
			FLinearColor(static_cast<float>(Wind.X), static_cast<float>(Wind.Y), static_cast<float>(Wind.Z), 0.0f));
	};

	// A part turning off keeps what stood before -- what the game had asked, unless it asked again while off -- and stands
	// still; one turning on again is given what was asked last.
	if (!Current.bSeasons)
	{
		if (bFirst || Was.bSeasons)
		{
			Asked.Season = Asked.Season.IsSet() ? Asked.Season : TOptional<float>(Scalar(DreamCity::Weather::Season));
			Asked.Litter = Asked.Litter.IsSet() ? Asked.Litter : TOptional<float>(Scalar(DreamCity::Weather::Litter));
		}
		SetScalar(DreamCity::Weather::Season, DreamCity::Weather::WrapSeason(Current.FixedSeason));
		SetScalar(DreamCity::Weather::Litter, 0.0f);
	}
	else if (!bFirst && !Was.bSeasons)
	{
		SetScalar(DreamCity::Weather::Season, Asked.Season.Get(DreamCity::Weather::DefaultSeason));
		SetScalar(DreamCity::Weather::Litter, Asked.Litter.Get(0.0f));
		Asked.Season.Reset();
		Asked.Litter.Reset();
	}

	if (!Current.bWeather)
	{
		if ((bFirst || Was.bWeather) && !Asked.Weather.IsSet())
		{
			FDreamCityWeather Stood;
			Stood.Wetness = Scalar(DreamCity::Weather::Wetness);
			Stood.Snow = Scalar(DreamCity::Weather::Snow);
			Stood.Puddles = Scalar(DreamCity::Weather::Puddles);
			Asked.Weather = Stood;
		}
		SetScalar(DreamCity::Weather::Wetness, 0.0f);
		SetScalar(DreamCity::Weather::Snow, 0.0f);
		SetScalar(DreamCity::Weather::Puddles, 0.0f);
	}
	else if (!bFirst && !Was.bWeather)
	{
		const FDreamCityWeather Given = Asked.Weather.Get(FDreamCityWeather());
		SetScalar(DreamCity::Weather::Wetness, Given.Wetness);
		SetScalar(DreamCity::Weather::Snow, Given.Snow);
		SetScalar(DreamCity::Weather::Puddles, Given.Puddles);
		Asked.Weather.Reset();
	}

	if (!Current.bWind)
	{
		if ((bFirst || Was.bWind) && !Asked.Wind.IsSet())
		{
			const FLinearColor Stood = UKismetMaterialLibrary::GetVectorParameterValue(World, Collection, DreamCity::Weather::Wind);
			Asked.Wind = FVector(Stood.R, Stood.G, Stood.B);
		}
		SetWind(FVector::ZeroVector);
	}
	else if (!bFirst && !Was.bWind)
	{
		SetWind(Asked.Wind.Get(FVector::ZeroVector));
		Asked.Wind.Reset();
	}

	// The shops' signs and fronts, where the materials know to draw them open.
	if (DreamCity::Ambience::MaterialsKnowShopsAlwaysOpen())
	{
		SetScalar(DreamCity::Ambience::ShopsAlwaysOpenParameter, Current.bShopsAlwaysOpen ? 1.0f : 0.0f);
	}
	if (!bFirst)
	{
		UE_LOG(LogDreamCity, Log, TEXT("Dream City ambience: clock %s, day and night %d, seasons %d (%.2f), weather %d, wind %d, leaves %d, trails %d, shops always open %d"),
			Current.Clock == EDreamCityClockOwner::Game ? TEXT("the game's") : TEXT("the city's"), Current.bDayNight, Current.bSeasons, Current.FixedSeason,
			Current.bWeather, Current.bWind, Current.bLeaves, Current.bTrails, Current.bShopsAlwaysOpen);
	}
}

namespace DreamCity::Ambience
{
	const FDreamCityAmbience& Of(const UWorld* World)
	{
		static const FDreamCityAmbience AsV3;
		const UDreamCityAmbienceSubsystem* Ambience = World ? World->GetSubsystem<UDreamCityAmbienceSubsystem>() : nullptr;
		return Ambience ? Ambience->GetAmbience() : AsV3;
	}

	bool MaterialsKnowShopsAlwaysOpen()
	{
		const UMaterialParameterCollection* Collection = DreamCityAmbiencePrivate::Collection();
		return Collection && Collection->GetScalarParameterByName(ShopsAlwaysOpenParameter) != nullptr;
	}
}
