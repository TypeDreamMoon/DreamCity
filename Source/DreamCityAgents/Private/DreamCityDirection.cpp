// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityDirection.h"

#include "DreamCityAgentsStats.h"
#include "DreamCityStimuli.h"
#include "Engine/World.h"

bool DreamCityProfileTakes(const FDreamCityCrowdProfile& Profile, const FDreamCityStimulus& Stimulus)
{
	return Profile.IgnoredStimuli.IsEmpty() || !Profile.IgnoredStimuli.Matches(FGameplayTagContainer(Stimulus.Tag));
}

bool FDreamCityFadeOut::Contains(const FVector& Location) const
{
	switch (Shape)
	{
	case EDreamCityFadeShape::Sphere:
		return FVector::DistSquared(Location, Center) <= FMath::Square(double(Radius));
	case EDreamCityFadeShape::Box:
	{
		const FVector Local = FRotator(0.0, Yaw, 0.0).UnrotateVector(Location - Center);
		return FMath::Abs(Local.X) <= HalfSize.X && FMath::Abs(Local.Y) <= HalfSize.Y && FMath::Abs(Local.Z) <= HalfSize.Z;
	}
	default:
		return FVector::DistSquared2D(Location, Center) > FMath::Square(double(Radius));
	}
}

bool FDreamCityFadeOut::Touches(const FVector& Location, const double Within) const
{
	switch (Shape)
	{
	case EDreamCityFadeShape::Sphere:
		return FVector::Dist(Location, Center) <= double(Radius) + Within;
	case EDreamCityFadeShape::Box:
	{
		const FVector Local = FRotator(0.0, Yaw, 0.0).UnrotateVector(Location - Center);
		const FVector Out(FMath::Max(FMath::Abs(Local.X) - HalfSize.X, 0.0), FMath::Max(FMath::Abs(Local.Y) - HalfSize.Y, 0.0), FMath::Max(FMath::Abs(Local.Z) - HalfSize.Z, 0.0));
		return Out.Size() <= Within;
	}
	default:
		return FVector::Dist2D(Location, Center) + Within > double(Radius);
	}
}

UDreamCityDirectionSubsystem* UDreamCityDirectionSubsystem::Get(const UObject* Context)
{
	const UWorld* World = Context ? Context->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UDreamCityDirectionSubsystem>() : nullptr;
}

void UDreamCityDirectionSubsystem::SetCrowdProfile(const FDreamCityCrowdProfile& InProfile)
{
	Profile = InProfile;
	Profile.SyncedPace = FMath::Max(Profile.SyncedPace, 1.0f);
	Profile.GlitchEvery = FMath::Max(Profile.GlitchEvery, 0.0f);
	Profile.GlitchFrames = FInt32Interval(FMath::Max(Profile.GlitchFrames.Min, 1), FMath::Max(Profile.GlitchFrames.Max, FMath::Max(Profile.GlitchFrames.Min, 1)));
	++Revision;
	UE_LOG(LogDreamCityAgents, Log, TEXT("Dream City crowd profile: stimuli %d, traffic %d, player contact %s, synced gait %d (%.0f cm/s), glitch every %.1f s, jaywalk %.2f"),
		Profile.bReactToStimuli, Profile.bTrafficReacts, Profile.PlayerContact == EDreamCityPlayerContact::StepAround ? TEXT("step around") : TEXT("as v3"),
		Profile.bSyncedGait, Profile.SyncedPace, Profile.GlitchEvery, Profile.JaywalkShare);
}

void UDreamCityDirectionSubsystem::PushReactionsOff(const UObject* Source)
{
	++Off.FindOrAdd(Source);
	++Revision;
}

void UDreamCityDirectionSubsystem::PopReactionsOff(const UObject* Source)
{
	int32* Count = Off.Find(Source);
	if (!Count)
	{
		return;
	}
	if (--*Count <= 0)
	{
		Off.Remove(Source);
	}
	++Revision;
}

void UDreamCityDirectionSubsystem::SetNoCrowdArea(const UObject* Source, const FDreamCityNoCrowdArea& Area)
{
	TArray<FDreamCityNoCrowdArea>& Of = Areas.FindOrAdd(Source);
	Of.RemoveAll([&Area](const FDreamCityNoCrowdArea& Each) { return Each.Id == Area.Id; });
	Of.Add(Area);
	Of.Last().Radius = FMath::Max(Of.Last().Radius, 0.0f);
	++Revision;
}

void UDreamCityDirectionSubsystem::ClearNoCrowdArea(const UObject* Source, const FName Id)
{
	TArray<FDreamCityNoCrowdArea>* Of = Areas.Find(Source);
	if (!Of)
	{
		return;
	}
	if (Id.IsNone())
	{
		Of->Reset();
	}
	else
	{
		Of->RemoveAll([Id](const FDreamCityNoCrowdArea& Each) { return Each.Id == Id; });
	}
	if (Of->IsEmpty())
	{
		Areas.Remove(Source);
	}
	++Revision;
}

void UDreamCityDirectionSubsystem::FadeOut(const UObject* Source, const FDreamCityFadeOut& Volume)
{
	Fades.Add(Source, Volume);
	++Revision;
}

void UDreamCityDirectionSubsystem::StopFadeOut(const UObject* Source)
{
	if (Fades.Remove(Source) > 0)
	{
		++Revision;
	}
}

void UDreamCityDirectionSubsystem::GetNoCrowdAreas(TArray<FDreamCityNoCrowdArea>& Out) const
{
	Out.Reset();
	for (const TPair<TObjectKey<UObject>, TArray<FDreamCityNoCrowdArea>>& Each : Areas)
	{
		Out.Append(Each.Value);
	}
}

void UDreamCityDirectionSubsystem::GetFadeOuts(TArray<FDreamCityFadeOut>& Out) const
{
	Out.Reset();
	for (const TPair<TObjectKey<UObject>, FDreamCityFadeOut>& Each : Fades)
	{
		Out.Add(Each.Value);
	}
}
