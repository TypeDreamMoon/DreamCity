// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "DreamCityStimuli.generated.h"

class AActor;
struct FDreamCityAgentEvent;

// What the city's people react to (Life.md, Reactions): a stimulus, a gunshot, a crash, something knocked over, somewhere and
// for a while, as strong as it is out to as far as it reaches. Every source of one -- a game's report, an event of the city's
// agents a table turns into one -- comes to the world's agents as one of these; the crowd works out who feels it and how.

/** Whether one who runs or cowers from a stimulus spreads it on to those about them, and how far: not at all, a hop, three. */
UENUM(BlueprintType)
enum class EDreamCityStimulusSpread : uint8
{
	None,
	Weak,
	Full,
};

/** How strongly someone feels a stimulus, by how strong it is where they are (DreamCity::Stimuli::TierOf): not at all, they
 *  notice it, it scares them, they panic. */
UENUM(BlueprintType)
enum class EDreamCityReactionTier : uint8
{
	None,
	Notice,
	Scare,
	Panic,
};

/** What someone does about a stimulus (Life.md, Reactions): looks at it, gets out of its way, runs from it, cowers and then
 *  runs, goes to look on, calls someone about it, hurries on. */
UENUM(BlueprintType)
enum class EDreamCityStimulusReaction : uint8
{
	None,
	Look,
	Avoid,
	Run,
	Cower,
	Gawk,
	Call,
	Hurry,
};

/** A kind of stimulus: how far it reaches, cm, how strong it is at its middle, 0 to 1, how long it lasts, s, whether it spreads,
 *  and, a fan's, how wide either side of the way it points, degrees -- 0 for all round. */
USTRUCT(BlueprintType)
struct DREAMCITYAGENTS_API FDreamCityStimulusKind
{
	GENERATED_BODY()

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Dream City", meta = (Categories = "DreamCity.Stimulus"))
	FGameplayTag Tag;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Dream City", meta = (Units = "cm", ClampMin = "0"))
	float Radius = 2000.0f;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Dream City", meta = (ClampMin = "0", ClampMax = "1"))
	float Strength = 0.5f;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Dream City", meta = (Units = "s", ClampMin = "0"))
	float Duration = 10.0f;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	EDreamCityStimulusSpread Spread = EDreamCityStimulusSpread::None;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Dream City", meta = (Units = "deg", ClampMin = "0", ClampMax = "180"))
	float Fan = 0.0f;
};

/** An event of the city's agents that is a stimulus: the event by its tag's name -- it and every tag below it -- the stimulus
 *  it is, how much of its strength, and, where it says one, the name of a bool of the event's payload that has to be true -- a
 *  door's bForced. */
USTRUCT(BlueprintType)
struct DREAMCITYAGENTS_API FDreamCityStimulusSource
{
	GENERATED_BODY()

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	FName Event;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Dream City", meta = (Categories = "DreamCity.Stimulus"))
	FGameplayTag Stimulus;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Dream City", meta = (ClampMin = "0", ClampMax = "1"))
	float Scale = 1.0f;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	FName When;
};

/**
 * A stimulus in the world: what, the incident it is of -- every stimulus of one gunfight, and every one spread from them,
 * shares one -- where the incident is (Origin), where this one is (Location: where someone ran, for one spread), how far it
 * reaches and how strong it is, until when on the city's clock, which hop of spreading it is, who did it, and a fan's way
 * and width.
 */
USTRUCT(BlueprintType)
struct DREAMCITYAGENTS_API FDreamCityStimulus
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FGameplayTag Tag;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	int32 Incident = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FVector Origin = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FVector Location = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	float Radius = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	float Strength = 0.0f;

	/** Since when and until when, on the city's clock, s: since its first report, until its last's end. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	double Since = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	double Until = 0.0;

	/** When it was last reported, s: one of its kind near it and within MergeTime of it is the same. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	double Latest = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	int32 Hop = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	EDreamCityStimulusSpread Spread = EDreamCityStimulusSpread::None;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	TWeakObjectPtr<AActor> Instigator;

	/** A fan's: the way it points and how wide either side of it, degrees; 0 for all round. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FVector Direction = FVector::ForwardVector;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	float Fan = 0.0f;
};

/** What someone reacting to a stimulus does: DreamCity.Event.Person.Reacted's payload, and what their behaviour is sent near
 *  the players. */
USTRUCT(BlueprintType)
struct DREAMCITYAGENTS_API FDreamCityStimulusEvent
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FDreamCityStimulus Stimulus;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	EDreamCityReactionTier Tier = EDreamCityReactionTier::None;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	EDreamCityStimulusReaction Reaction = EDreamCityStimulusReaction::None;

	/** How far they are from the incident, cm. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	float Distance = 0.0f;
};

namespace DreamCity::Stimuli
{
	/** How many stimuli a world holds at once: the weakest, soonest over, makes way for a new one. */
	inline constexpr int32 MaxStimuli = 32;

	/** How near and how soon after a stimulus another of its kind is the same, cm and s: its time put back. */
	inline constexpr double MergeDistance = 1000.0;
	inline constexpr double MergeTime = 3.0;

	/** How far a stimulus spreads: to how many hops, and how strong each hop is of who spread it (Life.md, Reactions). */
	inline constexpr int32 FullHops = 3;
	inline constexpr int32 WeakHops = 1;
	inline constexpr float HopStrength = 0.6f;

	/** The library's kinds of stimulus and the events that are stimuli (Life.md, Reactions), and a project's over them, by tag
	 *  and by event (UDreamCityAgentsSettings). */
	DREAMCITYAGENTS_API TConstArrayView<FDreamCityStimulusKind> LibraryKinds();
	DREAMCITYAGENTS_API TConstArrayView<FDreamCityStimulusSource> LibrarySources();
	DREAMCITYAGENTS_API const FDreamCityStimulusKind* KindOf(FGameplayTag Tag);
	DREAMCITYAGENTS_API TArray<FDreamCityStimulusSource> Sources();

	/** How strong Stimulus is at Location, 0 to 1: its strength, less as far out as it reaches; none outside its fan. */
	DREAMCITYAGENTS_API float FeltAt(const FDreamCityStimulus& Stimulus, const FVector& Location);

	/** How someone feels a stimulus as strong as Felt: panic 0.6 and over, scared 0.3, noticing 0.1. */
	DREAMCITYAGENTS_API EDreamCityReactionTier TierOf(float Felt);

	/** How many hops a stimulus that spreads so goes. */
	DREAMCITYAGENTS_API int32 HopsOf(EDreamCityStimulusSpread Spread);
}

/**
 * The stimuli of a world, as many as MaxStimuli: reported, taken in as the next step looks at them -- in the order they were
 * reported, so that the same reports between the same steps are the same stimuli -- one of a kind near and soon after
 * another made the same; and gone as their time is over.
 */
class DREAMCITYAGENTS_API FDreamCityStimuli
{
public:
	/** Reports a stimulus, taken in by the next Update: its incident a new one, unless it gives one (one spread). */
	void Report(const FDreamCityStimulus& Stimulus);

	/** Takes in what was reported, in the order it was, and lets go of what is over, at Now on the city's clock. */
	void Update(double Now);

	TConstArrayView<FDreamCityStimulus> Get() const
	{
		return Active;
	}

	/** Changed each time a stimulus comes, goes or is made the same as one. */
	int32 GetRevision() const
	{
		return Revision;
	}

	void Reset();

private:
	TArray<FDreamCityStimulus> Pending;
	TArray<FDreamCityStimulus> Active;
	int32 NextIncident = 1;
	int32 Revision = 0;
};
