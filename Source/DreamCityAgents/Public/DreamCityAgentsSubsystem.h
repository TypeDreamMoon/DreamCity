// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityAgentEvents.h"
#include "DreamCityAgents.h"
#include "DreamCityAgentsState.h"
#include "DreamCityAmbience.h"
#include "DreamCityBehaviour.h"
#include "DreamCityClock.h"
#include "DreamCityNight.h"
#include "DreamCityStimuli.h"
#include "DreamCityTimeSource.h"
#include "Subsystems/WorldSubsystem.h"
#include "DreamCityAgentsSubsystem.generated.h"

class UActorComponent;
class UDreamCityData;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FDreamCityAgentEventSignature, const FDreamCityAgentEvent&, Event);

/** What was asked of the city's hour (UDreamCityAgentsSubsystem::OnHourAsked): set, held, or let run on. */
enum class EDreamCityHourAsk : uint8
{
	Set,
	Hold,
	Release,
};

/**
 * What a world's traffic, crowd and trains share. One clock for all of them, which the lights turn by, the trains keep their
 * timetable by and the hour of the day is read from: it can run faster or slower than the world, stand, hold the hour, and
 * start again at a new round, when every one of them is made afresh. The agents of every city in the world, for one to
 * find another -- the crowd the traffic whose lights it crosses by. The players' points of view, gathered once a frame. And
 * what happens to the agents, told to whoever listens, as events tagged DreamCity.Event.* (DreamCityAgentEvents.h); and
 * what a game says to their behaviours (DreamCityBehaviour.h). Its clock is the world's city clock the night goes by too
 * (IDreamCityClock, DreamCityNight.h): the hour the windows are lit by and the shops shut at is the one the agents move by.
 */
UCLASS()
class DREAMCITYAGENTS_API UDreamCityAgentsSubsystem : public UTickableWorldSubsystem, public IDreamCityClock
{
	GENERATED_BODY()

public:
	/** The subsystem of the world Context is in; null in a world that has none, as the editor's own. */
	static UDreamCityAgentsSubsystem* Get(const UObject* Context);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	// IDreamCityClock: the hour of the day, and making it another.
	virtual double GetClockHour() const override
	{
		return GetHourOfDay();
	}

	virtual void SetClockHour(const double Hour) override
	{
		// Following a time source, the night's hour is the source's: what the night says is not set back on the clock. Nor on
		// a clock the game has taken (Life.md, Ambience).
		if (!HasTimeSource() && !bGameClock)
		{
			SetHourOfDay(static_cast<float>(Hour));
		}
	}

	virtual bool IsClockDriven() const override
	{
		return HasTimeSource() || bGameClock;
	}

	/** Whether the game has taken the clock (FDreamCityAmbience::Clock): it stands at the game's hour until the game moves it
	 *  -- SetHourOfDay, ReleaseHourOfDay, a time source. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Clock")
	bool IsGameClock() const
	{
		return bGameClock;
	}

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Seconds since the round began, on the city's clock. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Clock")
	double GetTime() const
	{
		return Clock.Time;
	}

	/** The hour it is, from 0 up to 24. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Clock")
	float GetHourOfDay() const;

	/** Makes it Hour now: the day runs on from there, or stands there while the hour is held. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Clock")
	void SetHourOfDay(float Hour);

	/** Holds the day at Hour: the agents move on, the hour does not. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Clock")
	void HoldHourOfDay(float Hour);

	/** Lets the day run on from the hour it was held at. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Clock")
	void ReleaseHourOfDay();

	UFUNCTION(BlueprintCallable, Category = "Dream City|Clock")
	bool IsHourOfDayHeld() const
	{
		return Clock.bHourHeld;
	}

	/** Told as the hour is asked to be set, held or let run on (SetHourOfDay, HoldHourOfDay, ReleaseHourOfDay; the game taking
	 *  the clock holds it), with the hour asked for (let run on, the hour it runs on from), after the city's own clock took it: for a time
	 *  source with a clock of its own to take it too, that the city's follows. */
	TMulticastDelegate<void(EDreamCityHourAsk Ask, double Hour)> OnHourAsked;

	/** Has the city's clock follow Source's hour every frame, and the city's night go by it (IDreamCityTimeSource); none,
	 *  the clock runs on its own again from the hour it is. Source must be one: anything else is taken as none. Set before
	 *  the clock has run, the city starts at its hour, with no jump. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Clock")
	void SetTimeSource(UObject* Source);

	UFUNCTION(BlueprintCallable, Category = "Dream City|Clock")
	bool HasTimeSource() const
	{
		return TimeSource.IsValid();
	}

	/** How it rains, as the time source says, else as the game set it (SetRain): 0 to 1, -1 where neither says. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Clock")
	float GetRain() const;

	/** How it rains where no time source says (GetRain): 0 to 1, -1 for not said -- a game's own weather. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Clock")
	void SetRain(float Rain);

	/** Whether it rains, as the city's people take it (Life.md, Rain): from when the rain comes to 0.15 until it is down below
	 *  0.05 again, so that rain on the edge is not on and off; and how many times that has turned. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Clock")
	bool IsRaining() const;
	int32 GetRainSerial() const;

	/**
	 * Deals the city's agents again for the hour it is now: every traffic's vehicles and every crowd's people no player sees
	 * taken away and the city round the players filled again, as after a jump of the time -- and with bEvenSeen those they see
	 * too, at once: for a night slept through or a scene behind a black screen. The cast, the lines' vehicles and what a
	 * player took stay.
	 */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Clock")
	void RedealCity(bool bEvenSeen = false);

	/** How the city's time last jumped, for its agents to catch up by. */
	const FDreamCityTimeJump& GetTimeJump() const
	{
		return Jump;
	}

	/** How fast the city's clock runs against the world's: the traffic, the crowd and the trains with it. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Clock")
	void SetTimeScale(float Scale);

	UFUNCTION(BlueprintCallable, Category = "Dream City|Clock")
	float GetTimeScale() const
	{
		return float(Clock.TimeScale);
	}

	/** Stands the city's clock, or lets it run: standing, its agents keep where they are -- what is in the physics scene is
	 *  the physics scene's. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Clock")
	void SetPaused(bool bPaused);

	UFUNCTION(BlueprintCallable, Category = "Dream City|Clock")
	bool IsPaused() const
	{
		return Clock.bPaused;
	}

	/** Starts the city again at a new round: the clock at 0 and the hour it begins at, every traffic, crowd and trains of the
	 *  world made afresh as they tick next -- the cars taken, the parked cars knocked away, the people down, all as at the
	 *  start -- and DreamCity.Event.Round.Reset told. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Clock")
	void ResetRound();

	/** The rounds started again since the world began. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Clock")
	int32 GetRound() const
	{
		return Round;
	}

	const FDreamCityClock& GetClock() const
	{
		return Clock;
	}

	/** What the world's city agents keep over a save, as they are now: the clock, the round, and what each traffic, crowd and
	 *  trains keeps (IDreamCityAgentsSaved), for a game to keep in a save game of its own. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Save")
	FDreamCityAgentsState CaptureState() const;

	/** Takes back what was kept: the clock and the round at once, and each traffic, crowd and trains, by its path in the world,
	 *  made again for it as it next ticks. What none of the world's agents is called is kept for one that comes after, as a game
	 *  makes again what it made as it ran: given back as it registers, until the next save is taken back or the round begun. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Save")
	void RestoreState(const FDreamCityAgentsState& State);

	/** What a save calls agents -- the key they give themselves (IDreamCityAgentsSaved::GetAgentsKey), else their path in the
	 *  world -- and the agents of the world it calls so; null for none. */
	FString KeyOf(const UObject& Agents) const;
	UActorComponent* FindByKey(const FString& Key) const;

	/** The city's time a frame of the world's makes: for an agent's step. */
	double CityDelta(const float WorldSeconds) const
	{
		return Clock.Scale(WorldSeconds);
	}

	/** An agent of a city -- a traffic, a crowd, trains -- for others to find, from its registration until its unregistration. */
	void AddAgents(UActorComponent* Agents);
	void RemoveAgents(UActorComponent* Agents);

	/** Something else of the world's that keeps what it has over a save as the agents do (IDreamCityAgentsSaved) -- the city's
	 *  shops as a game set them -- by the key it gives, from its registration until its unregistration. */
	void AddSaved(UObject* Saved);
	void RemoveSaved(UObject* Saved);

	/** The first agents of type T that Where takes; null when none does. */
	template <typename T>
	T* FindAgents(TFunctionRef<bool(const T&)> Where) const
	{
		for (const TWeakObjectPtr<UActorComponent>& Each : Agents)
		{
			T* Found = Cast<T>(Each.Get());
			if (Found && Where(*Found))
			{
				return Found;
			}
		}
		return nullptr;
	}

	/** Where the players see from this frame, gathered once (DreamCity::Agents::ViewersOf). */
	const TArray<FDreamCityViewer>& GetViewers();

	/**
	 * What moves fast among the agents, as Source says each frame -- a traffic's vehicles near the players -- in place of what
	 * it said before; none, none of its. And all of them, every source's and the players' pawns besides: what a city's pieces
	 * that move are made ready for before something hits them (Interaction.md, Knocked over).
	 */
	void SetMovers(const UObject* Source, TArray<FDreamCityMover> Movers);
	void GetMovers(TArray<FDreamCityMover>& Out) const;

	/**
	 * What stands in the way where it should not, as Source says -- the world's interaction, its pieces knocked over -- in
	 * place of what it said before; and all of them, every source's, with a count of their changes: what vehicles stop short of
	 * and people step round (Agents.md, In the way).
	 */
	void SetBlockers(const UObject* Source, TArray<FDreamCityBlocker> Blockers);
	void GetBlockers(TArray<FDreamCityBlocker>& Out) const;
	int32 GetBlockersRevision() const
	{
		return BlockersRevision;
	}

	/**
	 * Where the city's agents step every step, as Source says -- a game's sweep, each time it closes in -- in place of what it
	 * said before (Agents.md, Active areas): Radius about Center on the ground. Out of every area set, the people and vehicles
	 * each step once every OutsideEvery steps, by turns; with none set, all every step.
	 */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Agents", meta = (DefaultToSelf = "Source"))
	void SetActiveArea(const UObject* Source, FVector Center, float Radius, int32 OutsideEvery = 4);

	UFUNCTION(BlueprintCallable, Category = "Dream City|Agents", meta = (DefaultToSelf = "Source"))
	void ClearActiveArea(const UObject* Source);

	/** Every source's area, in the order they were first set. */
	const TArray<FDreamCityActiveArea>& GetActiveAreas() const
	{
		return ActiveAreas;
	}

	/** Tells what happened to whoever listens, on the city's clock now; an event the stimuli's table names (Life.md, Reactions)
	 *  reported as the stimulus it is besides. */
	void Tell(FDreamCityAgentEvent Event);

	/**
	 * Reports a stimulus of Tag at Location -- a game's gunshot -- as far, as strong and for as long as its kind says
	 * (DreamCity::Stimuli::KindOf), as strong as StrengthScale of that; a fan's pointing along Direction. The city's people
	 * feel it from the next step on (Life.md, Reactions); one of its kind near and soon after another is the same, kept up.
	 * False where no kind is of Tag.
	 */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Reactions", meta = (AdvancedDisplay = "Instigator,Direction,StrengthScale"))
	bool ReportStimulus(FGameplayTag Tag, FVector Location, AActor* Instigator = nullptr, FVector Direction = FVector::ZeroVector, float StrengthScale = 1.0f);

	/** Reports a stimulus spread from From -- someone running from its incident at Location -- a hop on, as strong as Strength,
	 *  of From's incident and origin. None past the hops its spreading goes. */
	void SpreadStimulus(const FDreamCityStimulus& From, const FVector& Location, float Strength);

	/** The stimuli in the world now, those reported since taken in and those over let go. */
	TConstArrayView<FDreamCityStimulus> GetStimuli();
	int32 GetStimuliRevision();

	/** What happened lately, oldest first: the last 64 events. */
	TConstArrayView<FDreamCityAgentEvent> GetRecentEvents() const
	{
		return Recent;
	}

	/** Sends an event to the behaviour of one agent, to run by when it runs next: a story's, say. False when it has none. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Behaviour")
	bool SendToAgent(const FDreamCityAgent& Agent, FGameplayTag Tag, const FInstancedStruct& Payload);

	/** Sends an event to the behaviour of every agent of City's -- every city's, with none -- of Kinds -- every kind, with
	 *  none. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Behaviour")
	void SendToAll(UDreamCityData* City, const TArray<EDreamCityAgentKind>& Kinds, FGameplayTag Tag, const FInstancedStruct& Payload);

	/** The agent an actor is, where it runs a behaviour; false when it is no agent's, or runs none. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Behaviour")
	bool FindAgent(const AActor* Actor, FDreamCityAgent& OutAgent) const;

	/** The behaviour of the agent an actor is; null when it is no agent's, or runs none. */
	const FDreamCityBrain* FindBrain(const AActor* Actor) const;

	/** Everything that happens to the agents, as it happens. */
	UPROPERTY(BlueprintAssignable, Category = "Dream City|Events")
	FDreamCityAgentEventSignature OnEvent;

	/** The same, for code. */
	TMulticastDelegate<void(const FDreamCityAgentEvent&)> OnAgentEvent;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	FDreamCityClock Clock;
	int32 Round = 0;

	/** Whether the game has the clock, as the world's ambience says; and what it changes as it says another. */
	bool bGameClock = false;
	void OnAmbienceChanged(const FDreamCityAmbience& Now, const FDreamCityAmbience& Was);

	/** What the clock follows, and the jump serial it said last. */
	TWeakObjectPtr<UObject> TimeSource;
	int32 SourceSerial = 0;

	/** How the time last jumped. */
	FDreamCityTimeJump Jump;

	/** The rain as the game set it; and whether it rains, as last looked at, and its turns. */
	float RainSet = -1.0f;
	mutable bool bRaining = false;
	mutable int32 RainSerial = 0;
	void UpdateRain() const;

	/** Notes a jump of Hours. */
	void Jumped(double Hours, bool bRedeal = false, bool bEvenSeen = false);
	TArray<TWeakObjectPtr<UActorComponent>> Agents;
	TArray<FDreamCityViewer> Viewers;
	uint64 ViewersFrame = MAX_uint64;
	TArray<FDreamCityAgentEvent> Recent;

	/** What the last save taken back kept of agents not in the world as it was: for them as they come. */
	TArray<FDreamCityAgentsPart> Unclaimed;

	/** What else keeps something over a save (AddSaved); and every one that does now, the agents first. */
	TArray<TWeakObjectPtr<UObject>> OtherSaved;
	TArray<UObject*> SavedNow() const;

	/** What moves fast and what stands in the way, by source. */
	TMap<TWeakObjectPtr<const UObject>, TArray<FDreamCityMover>> Movers;
	TMap<TWeakObjectPtr<const UObject>, TArray<FDreamCityBlocker>> Blockers;
	int32 BlockersRevision = 0;

	/** The active areas by source, and all of them, the sources gone left out. */
	TArray<TPair<TWeakObjectPtr<const UObject>, FDreamCityActiveArea>> AreasBySource;
	TArray<FDreamCityActiveArea> ActiveAreas;
	void GatherActiveAreas();

	/** The stimuli in the world (not kept over a save: one is over in a minute at most); and the events that are stimuli, as
	 *  the settings say, the stimulus each is a kind of. */
	FDreamCityStimuli Stimuli;
	TArray<FDreamCityStimulusSource> StimulusSources;
	bool bStimulusSources = false;

	/** Reports the stimulus Event is, where the table names it. */
	void ReportStimulusOf(const FDreamCityAgentEvent& Event);
};
