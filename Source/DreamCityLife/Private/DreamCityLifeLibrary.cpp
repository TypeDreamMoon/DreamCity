// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityLifeLibrary.h"

void UDreamCityLifeLibrary::SetCrowdProfile(const UObject* WorldContext, const FDreamCityCrowdProfile& Profile)
{
	if (UDreamCityDirectionSubsystem* Direction = UDreamCityDirectionSubsystem::Get(WorldContext))
	{
		Direction->SetCrowdProfile(Profile);
	}
}

void UDreamCityLifeLibrary::PushReactionsOff(const UObject* WorldContext, const UObject* Source)
{
	if (UDreamCityDirectionSubsystem* Direction = UDreamCityDirectionSubsystem::Get(WorldContext))
	{
		Direction->PushReactionsOff(Source);
	}
}

void UDreamCityLifeLibrary::PopReactionsOff(const UObject* WorldContext, const UObject* Source)
{
	if (UDreamCityDirectionSubsystem* Direction = UDreamCityDirectionSubsystem::Get(WorldContext))
	{
		Direction->PopReactionsOff(Source);
	}
}

void UDreamCityLifeLibrary::SetNoCrowdArea(const UObject* WorldContext, const UObject* Source, const FName Id, const FVector Center, const float Radius, const bool bKeepOut,
	const bool bClearNow)
{
	if (UDreamCityDirectionSubsystem* Direction = UDreamCityDirectionSubsystem::Get(WorldContext))
	{
		FDreamCityNoCrowdArea Area;
		Area.Id = Id;
		Area.Center = Center;
		Area.Radius = Radius;
		Area.bKeepOut = bKeepOut;
		Area.bClearNow = bClearNow;
		Direction->SetNoCrowdArea(Source, Area);
	}
}

void UDreamCityLifeLibrary::ClearNoCrowdArea(const UObject* WorldContext, const UObject* Source, const FName Id)
{
	if (UDreamCityDirectionSubsystem* Direction = UDreamCityDirectionSubsystem::Get(WorldContext))
	{
		Direction->ClearNoCrowdArea(Source, Id);
	}
}

void UDreamCityLifeLibrary::FadeOutCrowd(const UObject* WorldContext, const UObject* Source, const FDreamCityFadeOut& Volume)
{
	if (UDreamCityDirectionSubsystem* Direction = UDreamCityDirectionSubsystem::Get(WorldContext))
	{
		Direction->FadeOut(Source, Volume);
	}
}

void UDreamCityLifeLibrary::StopFadeOut(const UObject* WorldContext, const UObject* Source)
{
	if (UDreamCityDirectionSubsystem* Direction = UDreamCityDirectionSubsystem::Get(WorldContext))
	{
		Direction->StopFadeOut(Source);
	}
}
