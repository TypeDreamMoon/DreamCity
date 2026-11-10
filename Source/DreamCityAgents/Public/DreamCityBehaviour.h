// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityAgentEvents.h"
#include "DreamCityAgents.h"
#include "GameplayTagContainer.h"
#include "Math/RandomStream.h"
#include "StateTreeExecutionTypes.h"
#include "StateTreeInstanceData.h"
#include "StructUtils/InstancedStruct.h"
#include "StructUtils/StructView.h"
#include "UObject/Interface.h"
#include "DreamCityBehaviour.generated.h"

class AActor;
class UActorComponent;
class UDreamCityAgentsSubsystem;
class UDreamCityData;
class UStateTree;
struct FStateTreeExecutionContext;
struct FStateTreeReference;

// What an agent of the city does, beyond how it moves, is a behaviour: a StateTree each vehicle, person or train runs of its
// own (DreamCityAgentSchema.h). The simulations stay as they are -- the numbers, the same every run -- and ask the behaviour
// where they decide. Mostly they do not run it to ask: a behaviour's states set rules -- turn towards home, never cross --
// that hold while the state is active, and a simulation reads the rules where it decides. A rule can say to ask, and then
// the behaviour is sent the question as an event, DreamCity.Decide.*, and runs at once to answer it. Behaviours run in the
// simulations' fixed steps, near the players every step and far off a few times a second, so the same seed and players still
// make the same city.

/** What an agent is. */
UENUM(BlueprintType)
enum class EDreamCityAgentKind : uint8
{
	Vehicle,
	Person,
	Train,
};

/** What an agent is to the players, by how near them it is. */
UENUM(BlueprintType)
enum class EDreamCityTier : uint8
{
	/** Drawn, or only numbers. */
	Far,

	/** An actor, put where its traffic, crowd or trains say. */
	Near,

	/** A body in the physics scene, or someone reacting to a hit on their own. */
	Body,
};

/**
 * An agent, as its behaviour sees it: who it is, and where and how it is now, made afresh each time the behaviour runs.
 * What a behaviour of the city's binds to as Agent.
 */
USTRUCT(BlueprintType)
struct DREAMCITYAGENTS_API FDreamCityAgent
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	EDreamCityAgentKind Kind = EDreamCityAgentKind::Vehicle;

	/** Who it is, for as long as it lives: counted from the first its traffic, crowd or trains made. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	int32 Number = INDEX_NONE;

	/** Which of its traffic's vehicles, its crowd's people or its trains' lines it is, by index. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	int32 Type = INDEX_NONE;

	/** The traffic, crowd or trains it is of. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	TWeakObjectPtr<UActorComponent> Agents;

	/** Where it is, on the ground, and the way it faces. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	FVector Location = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	FVector Forward = FVector::ForwardVector;

	/** cm/s. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	float Speed = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	EDreamCityTier Tier = EDreamCityTier::Far;

	/** Seconds it has stood still. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	float Standing = 0.0f;
};

/** A rule a behaviour set, while the state that set it is active. */
USTRUCT()
struct FDreamCityRuleEntry
{
	GENERATED_BODY()

	uint32 Id = 0;

	UPROPERTY()
	FInstancedStruct Rule;
};

/** What a rule holds of the task that set it: the entry it made. Every rule a behaviour sets derives from it. */
USTRUCT(meta = (Hidden))
struct DREAMCITYAGENTS_API FDreamCityRule
{
	GENERATED_BODY()

	/** The entry the rule was set as; 0 while it is not set. */
	uint32 Set = 0;
};

/**
 * What a behaviour keeps of its agent between runs, and works on: the rules its active states set, its own randomness, the
 * question it is asked and its answer, what it tells the city, and what it last heard. Its nodes reach it as external data
 * (TStateTreeExternalDataHandle<FDreamCityMind>).
 */
USTRUCT()
struct DREAMCITYAGENTS_API FDreamCityMind
{
	GENERATED_BODY()

	/** The rules set, the first set first: of one type, the last set is what holds. */
	UPROPERTY()
	TArray<FDreamCityRuleEntry> Rules;

	/** Counts every rule set and taken away: what reads the rules reads them again when it changed. */
	uint32 Changes = 0;

	/** What the behaviour asked to be done once -- turn back, say -- for its simulation to do as it next reads the rules. */
	UPROPERTY()
	TArray<FInstancedStruct> Once;

	/** The agent's own randomness, from its traffic's, crowd's or trains' seed and its Number: the same every run. */
	FRandomStream Random;

	/** How many times the agent came where its rules sent it: a task that sent it sees it come. */
	uint32 Arrivals = 0;

	/** The question asked, while the behaviour runs to answer it, and the answer, where one was given. */
	UPROPERTY()
	FInstancedStruct Question;

	UPROPERTY()
	FInstancedStruct Answer;

	/** What the behaviour told, to be told to the city when it is done running. */
	UPROPERTY()
	TArray<FDreamCityAgentEvent> Told;

	/** The last question it was asked, and whether it answered. */
	FGameplayTag Asked;
	bool bAnswered = false;

	/** The last event of the city's it was sent. */
	UPROPERTY()
	FDreamCityAgentEvent Heard;

	/** The time its traffic, crowd or trains are at, s. */
	double Time = 0.0;

	/** Where the players see from, as its traffic, crowd or trains keep round them: while it runs. */
	TConstArrayView<FDreamCityViewer> Viewers;

	/** Sets a rule; the entry it is, for taking it away. */
	uint32 SetRule(FConstStructView Rule);

	void TakeRule(uint32 Id);

	/** Asks for something to be done once. */
	void Order(FConstStructView What);

	/** Whether something of type T was asked to be done once since the simulation last read the rules. */
	template <typename T>
	bool HasOrder() const
	{
		return Once.ContainsByPredicate([](const FInstancedStruct& Each) { return Each.GetPtr<T>() != nullptr; });
	}

	/** The rule of type T that holds; null when none is set. */
	template <typename T>
	const T* FindRule() const
	{
		for (int32 Index = Rules.Num() - 1; Index >= 0; --Index)
		{
			if (const T* Rule = Rules[Index].Rule.GetPtr<T>())
			{
				return Rule;
			}
		}
		return nullptr;
	}

	/** Answers the question asked with Answer. */
	template <typename T>
	void Give(const T& InAnswer)
	{
		Answer.InitializeAs<T>(InAnswer);
	}

	/** The answer given, as a T; null when none, or one of another type. */
	template <typename T>
	const T* GetAnswer() const
	{
		return Answer.GetPtr<T>();
	}

private:
	uint32 NextRule = 1;
};

/** One agent's behaviour: the agent as it sees it, its mind, and the StateTree running for it. */
USTRUCT()
struct DREAMCITYAGENTS_API FDreamCityBrain
{
	GENERATED_BODY()

	UPROPERTY()
	FDreamCityAgent Agent;

	UPROPERTY()
	FDreamCityMind Mind;

	UPROPERTY()
	FStateTreeInstanceData Data;

	UPROPERTY()
	TObjectPtr<const UStateTree> Tree;

	/** The agent's actor, near the players; none far off. */
	UPROPERTY()
	TWeakObjectPtr<AActor> Actor;

	/** When it last ran, on its traffic's, crowd's or trains' time, s. */
	double Thought = 0.0;

	/** Sent something it has not run since. */
	bool bWoken = false;

	/** Mind.Changes when its simulation last read its rules. */
	uint32 Read = 0;

	bool IsUsed() const
	{
		return Tree != nullptr;
	}

	/** Whether its rules changed since its simulation last read them; and marks them read. */
	bool TakeChanges()
	{
		const bool bChanged = Read != Mind.Changes;
		Read = Mind.Changes;
		return bChanged;
	}
};

/**
 * The behaviours of one traffic, crowd or trains, by their agents' Numbers. It runs them with what they need: the agent, its
 * city, the city's clock and its actor as context, its mind as external data. Not to be changed while one of them runs.
 */
USTRUCT()
struct DREAMCITYAGENTS_API FDreamCityBrains
{
	GENERATED_BODY()

	/** What the behaviours run in: Owner, the traffic, crowd or trains they are of; their city; the world's city agents, null
	 *  where there are none; and the seed their randomness comes from. Ends every behaviour there was. */
	void Begin(UActorComponent& InOwner, EDreamCityAgentKind InKind, UDreamCityData* InCity, UDreamCityAgentsSubsystem* InAgents, uint64 InSeed);

	/** Ends every behaviour, and forgets them. */
	void End();

	/** The behaviour of the agent of Number; null when it has none. */
	FDreamCityBrain* Find(int32 Number);
	const FDreamCityBrain* Find(int32 Number) const;

	/** The behaviour of the agent an actor is; null when none. */
	const FDreamCityBrain* FindByActor(const AActor* Actor) const;

	/**
	 * Starts Behaviour for Agent -- its Number, Type and how it is now -- at Now: its states entered, the rules they set set.
	 * Actor is the agent's, near the players. Null when the reference has no tree, or it cannot run. An agent with a
	 * behaviour already keeps it.
	 */
	FDreamCityBrain* Start(const FDreamCityAgent& Agent, AActor* Actor, const FStateTreeReference& Behaviour, double Now);

	/** Ends the behaviour of the agent of Number: its states exited, its rules taken away. */
	void Stop(int32 Number);

	/** Ends the behaviours of the agents Keep does not keep. */
	void StopAllBut(TFunctionRef<bool(int32 Number)> Keep);

	/** Runs a behaviour at Now, for the time since it last ran. */
	void Think(FDreamCityBrain& Brain, double Now);

	/**
	 * Asks a behaviour Tag at Now, with Question as what to choose from: sent to it as an event, it runs at once to answer,
	 * no time passing for it. The answer it gave; empty when it gave none, or it is running already.
	 */
	FInstancedStruct Ask(FDreamCityBrain& Brain, FGameplayTag Tag, FConstStructView Question, double Now);

	/** Sends an event to a behaviour, to run by when it runs next; a city's event (FDreamCityAgentEvent) is what it heard last. */
	void Send(FDreamCityBrain& Brain, FGameplayTag Tag, FConstStructView Payload);

	/** Tells the city what the behaviours told since this was last called. */
	void Flush();

	/** Where the players see from, for the behaviours to know, until told again. */
	void SetViewers(TConstArrayView<FDreamCityViewer> InViewers)
	{
		Viewers = TArray<FDreamCityViewer>(InViewers);
	}

	/** Calls Visit for every behaviour, by Number. */
	void ForEach(TFunctionRef<void(FDreamCityBrain&)> Visit);
	void ForEach(TFunctionRef<void(const FDreamCityBrain&)> Visit) const;

	int32 Num() const
	{
		return Numbers.Num();
	}

	/** Whether an agent runs this step: near the players every step; far off, once every FarEvery steps, at a step of its
	 *  own by its Number; and any sent something since it last ran. */
	static bool IsTurnOf(const FDreamCityBrain& Brain, int64 Step, int32 FarEvery);

private:
	/** Runs Do with a context for the brain, its context data and external data set; false when the brain cannot run. */
	bool Run(FDreamCityBrain& Brain, TFunctionRef<void(FStateTreeExecutionContext&)> Do);

	UPROPERTY()
	TArray<FDreamCityBrain> Brains;

	TArray<int32> Free;

	/** Each agent's brain, by its Number. */
	TMap<int32, int32> Numbers;

	TArray<FDreamCityViewer> Viewers;
	TWeakObjectPtr<UActorComponent> Owner;
	TWeakObjectPtr<UDreamCityData> City;
	TWeakObjectPtr<UDreamCityAgentsSubsystem> Agents;
	EDreamCityAgentKind Kind = EDreamCityAgentKind::Vehicle;
	uint64 Seed = 0;

	/** Running a behaviour now: none is started, stopped or run inside another's run. */
	bool bRunning = false;
};

UINTERFACE(MinimalAPI, meta = (CannotImplementInterfaceInBlueprint))
class UDreamCityBehaviourHost : public UInterface
{
	GENERATED_BODY()
};

/** What runs its agents' behaviours: a traffic, a crowd, trains. What the city's agents subsystem reaches them by. */
class DREAMCITYAGENTS_API IDreamCityBehaviourHost
{
	GENERATED_BODY()

public:
	virtual EDreamCityAgentKind GetAgentKind() const = 0;

	/** The city its agents are of. */
	virtual UDreamCityData* GetAgentsCity() const = 0;

	/** Sends an event to the behaviour of its agent of Number; false when that agent has none. */
	virtual bool SendToAgent(int32 Number, FGameplayTag Tag, FConstStructView Payload) = 0;

	/** Sends an event to the behaviour of every agent of its. */
	virtual void SendToAll(FGameplayTag Tag, FConstStructView Payload) = 0;

	/** Its agents' behaviours. */
	virtual const FDreamCityBrains* GetBrains() const = 0;

	/** What the gameplay debugger shows of the agent Actor is, where it is one of its own: lines of text, and the way it goes
	 *  from where it is. False where Actor is none of its agents. */
	virtual bool DescribeAgent(const AActor& Actor, TArray<FString>& OutLines, TArray<FVector>& OutWay) const
	{
		return false;
	}
};

namespace DreamCity::Behaviour
{
	/** The names of the context data every behaviour of the city's has. */
	DREAMCITYAGENTS_API extern const FName AgentName;
	DREAMCITYAGENTS_API extern const FName CityName;
	DREAMCITYAGENTS_API extern const FName ClockName;
	DREAMCITYAGENTS_API extern const FName ActorName;

	/** The hour it is at Time, on the clock Agents keeps; on a clock as the project's settings start one, without. */
	DREAMCITYAGENTS_API double HourAt(const UDreamCityAgentsSubsystem* Agents, double Time);

	/** How many steps apart an agent far off runs: StepRate steps a second, FarRate runs a second. */
	DREAMCITYAGENTS_API int32 FarEvery(double StepRate, double FarRate);
}

/** What a task that sets a rule does: its instance data is the rule, set as its state is entered, taken away as it is exited. */
template <typename TRule>
struct TDreamCityRuleTask
{
	/** Sets the rule a task's instance data is. */
	static EStateTreeRunStatus Enter(FDreamCityMind& Mind, TRule& Rule)
	{
		Rule.Set = Mind.SetRule(FConstStructView::Make(Rule));
		return EStateTreeRunStatus::Running;
	}

	/** Takes it away, as the state is exited. */
	static void Exit(FDreamCityMind& Mind, TRule& Rule)
	{
		Mind.TakeRule(Rule.Set);
		Rule.Set = 0;
	}
};
