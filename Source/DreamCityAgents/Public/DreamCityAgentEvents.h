// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "NativeGameplayTags.h"
#include "StructUtils/InstancedStruct.h"
#include "DreamCityAgentEvents.generated.h"

/** What happens to the city's agents, as gameplay tags: what a listener matches, a parent tag matching every one below it. */
namespace DreamCity::Tags
{
	/** DreamCity.Event: every event of the city's agents. */
	DREAMCITYAGENTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Event);

	/** A vehicle of the traffic hit by something moving, first in a while: Actor the vehicle, Other what hit it, Speed how
	 *  fast that came. */
	DREAMCITYAGENTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(VehicleHit);

	/** A vehicle taken by a player: Actor the vehicle. */
	DREAMCITYAGENTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(VehicleTaken);

	/** A parked car knocked out of its spot by something moving: Actor the car, Other what hit it. */
	DREAMCITYAGENTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(VehicleUnparked);

	/** Someone of the crowd hit, and how they took it, below: Actor the person, Other what hit them, Speed how fast that
	 *  came at them. */
	DREAMCITYAGENTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(PersonHit);
	DREAMCITYAGENTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(PersonHitStagger);
	DREAMCITYAGENTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(PersonHitKnockDown);
	DREAMCITYAGENTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(PersonHitThrown);

	/** Someone of the crowd running out of the way of what comes at them: Actor the person, Other what. */
	DREAMCITYAGENTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(PersonDodged);

	/** A train standing at a station, and leaving it: Line, Train and Station, by their indices; Location its front car. */
	DREAMCITYAGENTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(TrainArrived);
	DREAMCITYAGENTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(TrainDeparted);

	/** The city's clock started again at a new round: everything of the agents made afresh. */
	DREAMCITYAGENTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(RoundReset);

	/** A vehicle near the players sounding its horn, as its behaviour says: Actor the vehicle. */
	DREAMCITYAGENTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(VehicleHonk);

	/** Someone of the crowd running from something, as their behaviour says: Actor the person, where near the players;
	 *  Location where they ran from. */
	DREAMCITYAGENTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(PersonFled);

	/** Someone of the crowd come where their behaviour sent them: Actor the person, where near the players; Location the
	 *  place. */
	DREAMCITYAGENTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(PersonArrived);

	/** A vehicle of the traffic come where its behaviour sent it: Actor the vehicle, where near the players; Location the
	 *  place. */
	DREAMCITYAGENTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(VehicleArrived);

	/** A vehicle's siren on, and off again (FDreamCityDutyEvent::bEnd), for a sound to play: Actor the vehicle, where near the
	 *  players; Location where it is (Traffic.md, Duties). */
	DREAMCITYAGENTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(VehicleSiren);

	/** A delivery van standing at a shop's door, and going again (FDreamCityDutyEvent::bEnd): Location where it stands, the
	 *  payload's Lot the shop's. */
	DREAMCITYAGENTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(VehicleDelivering);

	/** A street sweeper done with a lane: the payload's Track the lane. For what lies on the street to be swept with it. */
	DREAMCITYAGENTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(VehicleSwept);

	/** DreamCity.Decide: a question an agent's behaviour is asked, sent to it alone, its payload what to choose from
	 *  (DreamCityBehaviour.h). */
	DREAMCITYAGENTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Decide);

	/** Which way a vehicle goes through the junction at the end of its lane. */
	DREAMCITYAGENTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(DecideTurn);

	/** Which way someone goes on at the end of a walkway; whether they step onto the road; how they take a hit; whether
	 *  they run from what comes at them. */
	DREAMCITYAGENTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(DecideWay);
	DREAMCITYAGENTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(DecideCross);
	DREAMCITYAGENTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(DecideTakeHit);
	DREAMCITYAGENTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(DecideDodge);

	/** What someone does about a stimulus they feel (Life.md, Reactions). */
	DREAMCITYAGENTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(DecideReact);

	/** What a train does at the station it comes to: stand longer, or not at all. */
	DREAMCITYAGENTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(DecideStop);

	/** Two bodies of the traffic's, or one and what does not move, come together hard near the players, the first time in a
	 *  while: Actor the vehicle, Other what it hit, Speed how much of its speed it lost, Location where. */
	DREAMCITYAGENTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(VehicleCrashed);

	/** Someone of the crowd near the players reacting to a stimulus (Life.md, Reactions): Actor the person, Location the
	 *  incident's, Payload what they do (FDreamCityStimulusEvent). */
	DREAMCITYAGENTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(PersonReacted);

	/** DreamCity.Stimulus: what the city's people react to (DreamCityStimuli.h), and the library's kinds of it: a gunshot, an
	 *  explosion, a crash, someone hit, a piece knocked over and one kicked, a door forced open, a seat lost from under someone, a
	 *  horn, a siren, thunder; someone running from one, those gathered to look at one. A game adds its own under it. */
	DREAMCITYAGENTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Stimulus);
	DREAMCITYAGENTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(StimulusGunshot);
	DREAMCITYAGENTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(StimulusExplosion);
	DREAMCITYAGENTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(StimulusCrash);
	DREAMCITYAGENTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(StimulusPersonHit);
	DREAMCITYAGENTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(StimulusPieceHit);
	DREAMCITYAGENTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(StimulusKick);
	DREAMCITYAGENTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(StimulusDoorForced);
	DREAMCITYAGENTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(StimulusSeatLost);
	DREAMCITYAGENTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(StimulusHonk);
	DREAMCITYAGENTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(StimulusSiren);
	DREAMCITYAGENTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(StimulusThunder);
	DREAMCITYAGENTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(StimulusPanic);
	DREAMCITYAGENTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(StimulusGathering);
}

/** Something that happened to the city's agents, as the city tells it: what (Tag), when, where, to whom and by whom. What
 *  each field holds is the tag's to say (DreamCity::Tags); what one does not use stays as it is here. */
USTRUCT(BlueprintType)
struct DREAMCITYAGENTS_API FDreamCityAgentEvent
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FGameplayTag Tag;

	/** On the city's clock, s. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	double Time = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FVector Location = FVector::ZeroVector;

	/** Who it happened to, and who or what did it, where they are actors. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	TWeakObjectPtr<AActor> Actor;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	TWeakObjectPtr<AActor> Other;

	/** cm/s. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	float Speed = 0.0f;

	/** A rail line, a train on it and a station, by their indices in the city's transit and the trains' lines. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	int32 Line = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	int32 Train = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	int32 Station = INDEX_NONE;

	/** Anything more, for whoever reads it. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FInstancedStruct Payload;
};
