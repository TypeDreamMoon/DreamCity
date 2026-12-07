// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityStimuli.h"

#include "DreamCityAgentEvents.h"
#include "DreamCityAgentsSettings.h"

namespace DreamCityStimuliPrivate
{
	FDreamCityStimulusKind Kind(const FGameplayTag& Tag, const float RadiusM, const float Strength, const float Duration, const EDreamCityStimulusSpread Spread, const float Fan = 0.0f)
	{
		FDreamCityStimulusKind Out;
		Out.Tag = Tag;
		Out.Radius = RadiusM * 100.0f;
		Out.Strength = Strength;
		Out.Duration = Duration;
		Out.Spread = Spread;
		Out.Fan = Fan;
		return Out;
	}

	FDreamCityStimulusSource Source(const TCHAR* Event, const FGameplayTag& Stimulus, const float Scale = 1.0f, const TCHAR* When = nullptr)
	{
		FDreamCityStimulusSource Out;
		Out.Event = Event;
		Out.Stimulus = Stimulus;
		Out.Scale = Scale;
		Out.When = When ? FName(When) : NAME_None;
		return Out;
	}
}

TConstArrayView<FDreamCityStimulusKind> DreamCity::Stimuli::LibraryKinds()
{
	using namespace DreamCityStimuliPrivate;
	static const TArray<FDreamCityStimulusKind> Kinds = {
		Kind(DreamCity::Tags::StimulusGunshot, 80.0f, 1.0f, 5.0f, EDreamCityStimulusSpread::Full),
		Kind(DreamCity::Tags::StimulusExplosion, 150.0f, 1.0f, 10.0f, EDreamCityStimulusSpread::Full),
		Kind(DreamCity::Tags::StimulusCrash, 40.0f, 0.6f, 60.0f, EDreamCityStimulusSpread::Weak),
		Kind(DreamCity::Tags::StimulusPersonHit, 25.0f, 0.6f, 30.0f, EDreamCityStimulusSpread::Weak),
		Kind(DreamCity::Tags::StimulusPieceHit, 20.0f, 0.4f, 10.0f, EDreamCityStimulusSpread::None),
		Kind(DreamCity::Tags::StimulusKick, 8.0f, 0.2f, 3.0f, EDreamCityStimulusSpread::None),
		Kind(DreamCity::Tags::StimulusDoorForced, 12.0f, 0.35f, 5.0f, EDreamCityStimulusSpread::None),
		Kind(DreamCity::Tags::StimulusSeatLost, 1.5f, 0.5f, 2.0f, EDreamCityStimulusSpread::None),
		Kind(DreamCity::Tags::StimulusHonk, 12.0f, 0.25f, 1.0f, EDreamCityStimulusSpread::None, 45.0f),
		Kind(DreamCity::Tags::StimulusSiren, 60.0f, 0.15f, 2.0f, EDreamCityStimulusSpread::None, 45.0f),
		Kind(DreamCity::Tags::StimulusThunder, 120.0f, 0.35f, 3.0f, EDreamCityStimulusSpread::None),
		Kind(DreamCity::Tags::StimulusPanic, 8.0f, 0.6f, 3.0f, EDreamCityStimulusSpread::None),
		Kind(DreamCity::Tags::StimulusGathering, 20.0f, 0.2f, 5.0f, EDreamCityStimulusSpread::None),
	};
	return Kinds;
}

TConstArrayView<FDreamCityStimulusSource> DreamCity::Stimuli::LibrarySources()
{
	using namespace DreamCityStimuliPrivate;
	static const TArray<FDreamCityStimulusSource> Sources = {
		Source(TEXT("DreamCity.Event.Vehicle.Crashed"), DreamCity::Tags::StimulusCrash),
		Source(TEXT("DreamCity.Event.Person.Hit.Thrown"), DreamCity::Tags::StimulusPersonHit),
		Source(TEXT("DreamCity.Event.Person.Hit.KnockDown"), DreamCity::Tags::StimulusPersonHit, 0.75f),
		Source(TEXT("DreamCity.Event.Piece.Knocked"), DreamCity::Tags::StimulusPieceHit),
		Source(TEXT("DreamCity.Event.Piece.Broken"), DreamCity::Tags::StimulusPieceHit),
		Source(TEXT("DreamCity.Event.Piece.Bent"), DreamCity::Tags::StimulusPieceHit),
		Source(TEXT("DreamCity.Event.Piece.Kicked"), DreamCity::Tags::StimulusKick),
		Source(TEXT("DreamCity.Event.Door.Opened"), DreamCity::Tags::StimulusDoorForced, 1.0f, TEXT("bForced")),
		Source(TEXT("DreamCity.Event.Spot.Lost"), DreamCity::Tags::StimulusSeatLost),
		Source(TEXT("DreamCity.Event.Vehicle.Honk"), DreamCity::Tags::StimulusHonk),
	};
	return Sources;
}

const FDreamCityStimulusKind* DreamCity::Stimuli::KindOf(const FGameplayTag Tag)
{
	for (const FDreamCityStimulusKind& Each : GetDefault<UDreamCityAgentsSettings>()->Stimuli)
	{
		if (Each.Tag == Tag)
		{
			return &Each;
		}
	}
	for (const FDreamCityStimulusKind& Each : LibraryKinds())
	{
		if (Each.Tag == Tag)
		{
			return &Each;
		}
	}
	return nullptr;
}

TArray<FDreamCityStimulusSource> DreamCity::Stimuli::Sources()
{
	// The project's rows first; of the library's, those of an event the project says nothing of.
	const TArray<FDreamCityStimulusSource>& Own = GetDefault<UDreamCityAgentsSettings>()->StimulusSources;
	TArray<FDreamCityStimulusSource> Out = Own;
	for (const FDreamCityStimulusSource& Each : LibrarySources())
	{
		if (!Own.ContainsByPredicate([&Each](const FDreamCityStimulusSource& Mine) { return Mine.Event == Each.Event; }))
		{
			Out.Add(Each);
		}
	}
	return Out;
}

float DreamCity::Stimuli::FeltAt(const FDreamCityStimulus& Stimulus, const FVector& Location)
{
	if (Stimulus.Radius <= 0.0f)
	{
		return 0.0f;
	}
	const FVector Off = Location - Stimulus.Location;
	const double Distance = Off.Size();
	if (Distance >= Stimulus.Radius)
	{
		return 0.0f;
	}
	if (Stimulus.Fan > 0.0f && Stimulus.Fan < 180.0f && Distance > 1.0)
	{
		const FVector2D Way = FVector2D(Stimulus.Direction).GetSafeNormal();
		const FVector2D To = FVector2D(Off).GetSafeNormal();
		if (!Way.IsNearlyZero() && FVector2D::DotProduct(Way, To) < FMath::Cos(FMath::DegreesToRadians(Stimulus.Fan)))
		{
			return 0.0f;
		}
	}
	return Stimulus.Strength * float(1.0 - Distance / Stimulus.Radius);
}

EDreamCityReactionTier DreamCity::Stimuli::TierOf(const float Felt)
{
	return Felt >= 0.6f ? EDreamCityReactionTier::Panic : Felt >= 0.3f ? EDreamCityReactionTier::Scare : Felt >= 0.1f ? EDreamCityReactionTier::Notice
		: EDreamCityReactionTier::None;
}

int32 DreamCity::Stimuli::HopsOf(const EDreamCityStimulusSpread Spread)
{
	return Spread == EDreamCityStimulusSpread::Full ? FullHops : Spread == EDreamCityStimulusSpread::Weak ? WeakHops : 0;
}

void FDreamCityStimuli::Report(const FDreamCityStimulus& Stimulus)
{
	Pending.Add(Stimulus);
}

void FDreamCityStimuli::Update(const double Now)
{
	using namespace DreamCity::Stimuli;
	const int32 Was = Active.Num();
	Active.RemoveAll([Now](const FDreamCityStimulus& Each) { return Each.Until <= Now; });
	Revision += Active.Num() != Was ? 1 : 0;
	for (FDreamCityStimulus& Coming : Pending)
	{
		// Of a kind with one near it and lately come or kept up: the same, kept up -- an incident's shots, one gunfight.
		FDreamCityStimulus* Same = Active.FindByPredicate([&Coming](const FDreamCityStimulus& Each)
		{
			return Each.Tag == Coming.Tag && Each.Hop == Coming.Hop && (Coming.Incident == 0 || Coming.Incident == Each.Incident)
				&& FVector::DistSquared(Each.Location, Coming.Location) <= FMath::Square(MergeDistance) && Coming.Since - Each.Latest <= MergeTime;
		});
		if (Same)
		{
			Same->Until = FMath::Max(Same->Until, Coming.Until);
			Same->Latest = FMath::Max(Same->Latest, Coming.Since);
			Same->Strength = FMath::Max(Same->Strength, Coming.Strength);
			++Revision;
			continue;
		}
		if (Coming.Incident == 0)
		{
			Coming.Incident = NextIncident++;
			Coming.Origin = Coming.Location;
		}
		// Full: the weakest, soonest over, makes way.
		if (Active.Num() >= MaxStimuli)
		{
			int32 Weakest = 0;
			for (int32 Index = 1; Index < Active.Num(); ++Index)
			{
				const FDreamCityStimulus& A = Active[Index];
				const FDreamCityStimulus& B = Active[Weakest];
				if (A.Strength < B.Strength || (A.Strength == B.Strength && A.Until < B.Until))
				{
					Weakest = Index;
				}
			}
			if (Active[Weakest].Strength > Coming.Strength)
			{
				continue;
			}
			Active.RemoveAt(Weakest);
		}
		Active.Add(Coming);
		++Revision;
	}
	Pending.Reset();
}

void FDreamCityStimuli::Reset()
{
	Pending.Reset();
	Revision += Active.IsEmpty() ? 0 : 1;
	Active.Reset();
}
