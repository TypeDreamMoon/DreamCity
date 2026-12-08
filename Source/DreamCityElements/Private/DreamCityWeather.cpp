// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityWeather.h"

#include "DreamCityAmbience.h"
#include "DreamCityLog.h"
#include "DreamCityNight.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialParameterCollection.h"
#include "Misc/ScopeRWLock.h"
#include "UObject/ObjectKey.h"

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
		// And the wind's: "Wind", "Drea", "mCit", "y" and 1.
		if (Parameter == Wind)
		{
			return FGuid(0x57696E64, 0x44726561, 0x6D436974, 0x79000001);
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
}

namespace DreamCity::Wind
{
	namespace
	{
		FRWLock SourcesLock;

		/** Each world's source of wind, by the world. */
		TMap<TObjectKey<UWorld>, FSource>& Sources()
		{
			static TMap<TObjectKey<UWorld>, FSource> Held;
			return Held;
		}
	}

	FDreamCityWindSample At(const UWorld* World, const FVector& Position)
	{
		FDreamCityWindSample Out;
		// Still air everywhere while the ambience keeps the wind off, whatever says otherwise.
		if (!World || !DreamCity::Ambience::Of(World).bWind)
		{
			return Out;
		}
		FSource Source;
		{
			FReadScopeLock Read(SourcesLock);
			if (const FSource* Found = Sources().Find(TObjectKey<UWorld>(World)))
			{
				Source = *Found;
			}
		}
		if (Source && Source(*World, Position, Out))
		{
			return Out;
		}
		Out = FDreamCityWindSample();
		const FVector2D Velocity = UDreamCityWeatherLibrary::GetWind(World, Out.Gust);
		Out.Velocity = FVector(Velocity * 100.0, 0.0);
		return Out;
	}

	void SetSource(const UWorld* World, FSource Source)
	{
		if (!World)
		{
			return;
		}
		FWriteScopeLock Write(SourcesLock);
		// Worlds gone are forgotten as another is set.
		for (auto It = Sources().CreateIterator(); It; ++It)
		{
			if (!It.Key().ResolveObjectPtr())
			{
				It.RemoveCurrent();
			}
		}
		if (Source)
		{
			Sources().Add(TObjectKey<UWorld>(World), MoveTemp(Source));
		}
		else
		{
			Sources().Remove(TObjectKey<UWorld>(World));
		}
	}
}

namespace DreamCity::Season
{
	namespace
	{
		FDreamCitySeasonLook Deciduous()
		{
			// A street tree's crown: fresher in spring; rust going to ochre in autumn, the colour MI_LeavesAutumn is drawn in; a
			// dead brown as it falls, and bare in winter -- a masked crown's leaves gone, the library's opaque one keeping them --
			// the trees of a street turning days apart, a crown in patches. Its leaves the library's crown's green (MI_Leaves).
			FDreamCitySeasonLook Out;
			Out.SpringTint = FLinearColor(1.40f, 1.44f, 1.07f);
			Out.AutumnTint = FLinearColor(3.33f, 1.0f, 1.13f);
			Out.WinterTint = FLinearColor(2.13f, 1.0f, 1.69f);
			Out.AutumnLeaves = 0.85f;
			Out.WinterLeaves = 0.0f;
			Out.Spread = 0.3f;
			Out.ClumpSpread = 0.15f;
			Out.ClumpSize = 60.0f;
			Out.LeafColour = FLinearColor::FromSRGBColor(FColor(78, 96, 60));
			return Out;
		}

		FDreamCitySeasonLook Gold()
		{
			// The same going a dull gold in autumn, as a ginkgo or a birch does, and a little before the rest.
			FDreamCitySeasonLook Out = Deciduous();
			Out.AutumnTint = FLinearColor(4.48f, 2.17f, 1.43f);
			Out.Shift = -0.1f;
			return Out;
		}

		FDreamCitySeasonLook Evergreen()
		{
			// A hedge: a little fresher in spring, a little darker and greyer in winter, every leaf kept; the hedge's green.
			FDreamCitySeasonLook Out;
			Out.SpringTint = FLinearColor(1.10f, 1.15f, 1.0f);
			Out.AutumnTint = FLinearColor(1.06f, 1.0f, 0.95f);
			Out.WinterTint = FLinearColor(0.90f, 0.88f, 0.92f);
			Out.Spread = 0.1f;
			Out.ClumpSpread = 0.1f;
			Out.LeafColour = FLinearColor::FromSRGBColor(FColor(70, 84, 56));
			return Out;
		}

		FDreamCitySeasonLook Grass()
		{
			// A lawn: fresher in spring, straw in autumn and a dull straw in winter, in patches a few metres across; a park's green.
			FDreamCitySeasonLook Out;
			Out.SpringTint = FLinearColor(1.15f, 1.20f, 1.0f);
			Out.AutumnTint = FLinearColor(2.0f, 1.10f, 1.10f);
			Out.WinterTint = FLinearColor(1.80f, 1.0f, 1.50f);
			Out.ClumpSpread = 0.4f;
			Out.ClumpSize = 400.0f;
			Out.LeafColour = FLinearColor::FromSRGBColor(FColor(84, 112, 68));
			return Out;
		}

		float SmoothStep(const float From, const float To, const float X)
		{
			const float T = FMath::Clamp((X - From) / (To - From), 0.0f, 1.0f);
			return T * T * (3.0f - 2.0f * T);
		}

		/** One of the seasons, 0 to 3, as a weight each: the season's function's one-hot. */
		FVector4f OneOf(const float Season)
		{
			return FVector4f(Season < 0.5f ? 1.0f : 0.0f, FMath::Abs(Season - 1.0f) < 0.5f ? 1.0f : 0.0f, FMath::Abs(Season - 2.0f) < 0.5f ? 1.0f : 0.0f,
				Season > 2.5f ? 1.0f : 0.0f);
		}
	}

	TConstArrayView<TPair<FName, FDreamCitySeasonLook>> Looks()
	{
		static const TArray<TPair<FName, FDreamCitySeasonLook>> All = {
			{ TEXT("Deciduous"), Deciduous() }, { TEXT("Gold"), Gold() }, { TEXT("Evergreen"), Evergreen() }, { TEXT("Grass"), Grass() },
		};
		return All;
	}

	const FDreamCitySeasonLook* Find(const FName Name)
	{
		const TPair<FName, FDreamCitySeasonLook>* Found = Looks().FindByPredicate([Name](const TPair<FName, FDreamCitySeasonLook>& Each) { return Each.Key == Name; });
		return Found ? &Found->Value : nullptr;
	}

	FName KindOf(const TConstArrayView<FString> Tags)
	{
		for (const FString& Tag : Tags)
		{
			const FName Name(Tag);
			if (const TPair<FName, FDreamCitySeasonLook>* Look = Looks().FindByPredicate([Name](const TPair<FName, FDreamCitySeasonLook>& Each) { return Each.Key == Name; }))
			{
				return Look->Key;
			}
		}
		return TEXT("Deciduous");
	}

	// As the season's function works them out (DreamCityKitMaterials.cpp, SeasonAt and SeasonWeights), line for line.
	float At(const float Season, const FDreamCitySeasonLook& Look, const float Random, const float Clump)
	{
		const float R = Random > 0.0f ? Random : 0.5f;
		const float S = Season + Look.Shift + Look.Spread * (R - 0.5f) + Look.ClumpSpread * 0.5f * Clump;
		return S - 4.0f * FMath::FloorToFloat(S * 0.25f);
	}

	FVector4f Weights(const float S)
	{
		const float K = FMath::FloorToFloat(S);
		const float T = SmoothStep(0.25f, 0.75f, S - K);
		const float A = FMath::Fmod(K, 4.0f);
		const float B = FMath::Fmod(K + 1.0f, 4.0f);
		return OneOf(A) * (1.0f - T) + OneOf(B) * T;
	}

	FLinearColor TintAt(const FDreamCitySeasonLook& Look, const float S)
	{
		const FVector4f W = Weights(S);
		return Look.SpringTint * W.X + Look.SummerTint * W.Y + Look.AutumnTint * W.Z + Look.WinterTint * W.W;
	}

	float LeavesAt(const FDreamCitySeasonLook& Look, const float S)
	{
		const FVector4f W = Weights(S);
		return W.X * Look.SpringLeaves + W.Y * Look.SummerLeaves + W.Z * Look.AutumnLeaves + W.W * Look.WinterLeaves;
	}

	float FallingAt(const FDreamCitySeasonLook& Look, const float S)
	{
		// Over the last twentieth of a season, round past the start of spring as the season is.
		constexpr float Step = 0.05f;
		const float Before = S - Step - 4.0f * FMath::FloorToFloat((S - Step) * 0.25f);
		return FMath::Max(0.0f, (LeavesAt(Look, Before) - LeavesAt(Look, S)) / Step);
	}
}

namespace DreamCity::Weather
{
	namespace
	{
		UMaterialParameterCollection* Collection()
		{
			return LoadObject<UMaterialParameterCollection>(nullptr, DreamCity::Night::CollectionPath);
		}

		/** The world's ambience where it keeps Part off -- what is asked of it kept for when it is on again, and a line said
		 *  the first time -- else none, to set it. */
		UDreamCityAmbienceSubsystem* KeptOff(const UObject* Context, bool FDreamCityAmbience::* Part, const uint8 Bit, const TCHAR* What)
		{
			UDreamCityAmbienceSubsystem* Ambience = UDreamCityAmbienceSubsystem::Get(Context);
			if (!Ambience || Ambience->GetAmbience().*Part)
			{
				return nullptr;
			}
			if (!(Ambience->Asked.Said & Bit))
			{
				Ambience->Asked.Said |= Bit;
				UE_LOG(LogDreamCity, Log, TEXT("Dream City: the %s is asked for while the ambience keeps it off; kept for when it is on again"), What);
			}
			return Ambience;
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

		FAutoConsoleCommandWithWorldAndArgs WindCommand(
			TEXT("DreamCity.Wind"),
			TEXT("Sets the wind the leaves' particles fall in: DreamCity.Wind <X> <Y> [Gust] -- the way it blows and how fast, m/s, in the world's X ")
			TEXT("and Y, and how gusty, 0 to 1 (0 unless given); with nothing, says what it is."),
			FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
			{
				if (!World)
				{
					return;
				}
				if (Args.Num() >= 2)
				{
					UDreamCityWeatherLibrary::SetWind(World, FVector2D(FCString::Atof(*Args[0]), FCString::Atof(*Args[1])), Args.Num() >= 3 ? FCString::Atof(*Args[2]) : 0.0f);
				}
				float Gust = 0.0f;
				const FVector2D Velocity = UDreamCityWeatherLibrary::GetWind(World, Gust);
				UE_LOG(LogDreamCity, Display, TEXT("Dream City wind: %.2f, %.2f m/s, gusts %.2f"), Velocity.X, Velocity.Y, Gust);
			}));
	}
}

void UDreamCityWeatherLibrary::SetWind(const UObject* WorldContext, const FVector2D Velocity, const float Gust)
{
	UMaterialParameterCollection* Collection = DreamCity::Weather::Collection();
	if (!Collection || !WorldContext)
	{
		return;
	}
	if (UDreamCityAmbienceSubsystem* Ambience = DreamCity::Weather::KeptOff(WorldContext, &FDreamCityAmbience::bWind, 1 << 2, TEXT("wind")))
	{
		Ambience->Asked.Wind = FVector(Velocity.X, Velocity.Y, FMath::Clamp(Gust, 0.0f, 1.0f));
		return;
	}
	UKismetMaterialLibrary::SetVectorParameterValue(const_cast<UObject*>(WorldContext), Collection, DreamCity::Weather::Wind,
		FLinearColor(static_cast<float>(Velocity.X), static_cast<float>(Velocity.Y), FMath::Clamp(Gust, 0.0f, 1.0f), 0.0f));
}

FVector2D UDreamCityWeatherLibrary::GetWind(const UObject* WorldContext, float& OutGust)
{
	UMaterialParameterCollection* Collection = DreamCity::Weather::Collection();
	const FLinearColor Value = Collection && WorldContext ? UKismetMaterialLibrary::GetVectorParameterValue(const_cast<UObject*>(WorldContext), Collection, DreamCity::Weather::Wind)
		: FLinearColor(0.0f, 0.0f, 0.0f, 0.0f);
	OutGust = Value.B;
	return FVector2D(Value.R, Value.G);
}

void UDreamCityWeatherLibrary::SetWeather(const UObject* WorldContext, const FDreamCityWeather& Weather)
{
	UMaterialParameterCollection* Collection = DreamCity::Weather::Collection();
	if (!Collection || !WorldContext)
	{
		return;
	}
	if (UDreamCityAmbienceSubsystem* Ambience = DreamCity::Weather::KeptOff(WorldContext, &FDreamCityAmbience::bWeather, 1 << 1, TEXT("weather")))
	{
		FDreamCityWeather Kept;
		Kept.Wetness = FMath::Clamp(Weather.Wetness, 0.0f, 1.0f);
		Kept.Snow = FMath::Clamp(Weather.Snow, 0.0f, 1.0f);
		Kept.Puddles = FMath::Clamp(Weather.Puddles, 0.0f, 1.0f);
		Ambience->Asked.Weather = Kept;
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
	const float Wrapped = DreamCity::Weather::WrapSeason(Season);
	if (UDreamCityAmbienceSubsystem* Ambience = DreamCity::Weather::KeptOff(WorldContext, &FDreamCityAmbience::bSeasons, 1 << 0, TEXT("season")))
	{
		Ambience->Asked.Season = Wrapped;
		if (bLitter)
		{
			Ambience->Asked.Litter = DreamCity::Weather::LitterOf(Wrapped);
		}
		return;
	}
	UObject* Context = const_cast<UObject*>(WorldContext);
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
	if (UDreamCityAmbienceSubsystem* Ambience = DreamCity::Weather::KeptOff(WorldContext, &FDreamCityAmbience::bSeasons, 1 << 0, TEXT("season")))
	{
		Ambience->Asked.Litter = FMath::Clamp(Litter, 0.0f, 1.0f);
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
