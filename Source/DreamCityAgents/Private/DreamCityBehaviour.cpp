// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityBehaviour.h"

#include "Components/ActorComponent.h"
#include "DreamCityAgentsSettings.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityClock.h"
#include "DreamCityData.h"
#include "DreamCityRandom.h"
#include "Engine/World.h"
#include "StateTree.h"
#include "StateTreeExecutionContext.h"
#include "StateTreeReference.h"
#include "Subsystems/WorldSubsystem.h"

namespace DreamCity::Behaviour
{
	const FName AgentName(TEXT("Agent"));
	const FName CityName(TEXT("City"));
	const FName ClockName(TEXT("Clock"));
	const FName ActorName(TEXT("Actor"));

	double HourAt(const UDreamCityAgentsSubsystem* Agents, const double Time)
	{
		if (Agents)
		{
			return Agents->GetClock().HourAt(Time);
		}
		const UDreamCityAgentsSettings* Settings = GetDefault<UDreamCityAgentsSettings>();
		FDreamCityClock Clock;
		Clock.StartHour = Settings->StartHour;
		Clock.DayLength = FMath::Max(Settings->DayLength, 1.0f) * 60.0;
		Clock.bHourHeld = Settings->bHoldHour;
		Clock.HeldHour = Settings->HeldHour;
		return Clock.HourAt(Time);
	}

	int32 FarEvery(const double StepRate, const double FarRate)
	{
		if (FarRate <= 0.0)
		{
			return MAX_int32;
		}
		return FMath::Max(FMath::RoundToInt32(StepRate / FarRate), 1);
	}
}

uint32 FDreamCityMind::SetRule(const FConstStructView Rule)
{
	FDreamCityRuleEntry& Entry = Rules.AddDefaulted_GetRef();
	Entry.Id = NextRule++;
	if (NextRule == 0)
	{
		NextRule = 1;
	}
	Entry.Rule = FInstancedStruct(Rule);
	if (FDreamCityRule* Stored = Entry.Rule.GetMutablePtr<FDreamCityRule>())
	{
		Stored->Set = Entry.Id;
	}
	++Changes;
	return Entry.Id;
}

void FDreamCityMind::Order(const FConstStructView What)
{
	Once.Add(FInstancedStruct(What));
	++Changes;
}

void FDreamCityMind::TakeRule(const uint32 Id)
{
	if (Id != 0 && Rules.RemoveAll([Id](const FDreamCityRuleEntry& Entry) { return Entry.Id == Id; }) > 0)
	{
		++Changes;
	}
}

void FDreamCityBrains::Begin(UActorComponent& InOwner, const EDreamCityAgentKind InKind, UDreamCityData* InCity, UDreamCityAgentsSubsystem* InAgents, const uint64 InSeed)
{
	End();
	Owner = &InOwner;
	Kind = InKind;
	City = InCity;
	Agents = InAgents;
	Seed = InSeed;
}

void FDreamCityBrains::End()
{
	if (!bRunning)
	{
		for (FDreamCityBrain& Brain : Brains)
		{
			if (Brain.IsUsed())
			{
				Run(Brain, [](FStateTreeExecutionContext& Context) { Context.Stop(); });
			}
		}
	}
	Brains.Reset();
	Free.Reset();
	Numbers.Reset();
}

FDreamCityBrain* FDreamCityBrains::Find(const int32 Number)
{
	const int32* Index = Numbers.Find(Number);
	return Index ? &Brains[*Index] : nullptr;
}

const FDreamCityBrain* FDreamCityBrains::Find(const int32 Number) const
{
	const int32* Index = Numbers.Find(Number);
	return Index ? &Brains[*Index] : nullptr;
}

const FDreamCityBrain* FDreamCityBrains::FindByActor(const AActor* Actor) const
{
	if (!Actor)
	{
		return nullptr;
	}
	for (const FDreamCityBrain& Brain : Brains)
	{
		if (Brain.IsUsed() && Brain.Actor.Get() == Actor)
		{
			return &Brain;
		}
	}
	return nullptr;
}

FDreamCityBrain* FDreamCityBrains::Start(const FDreamCityAgent& Agent, AActor* Actor, const FStateTreeReference& Behaviour, const double Now)
{
	if (FDreamCityBrain* Found = Find(Agent.Number))
	{
		return Found;
	}
	const UStateTree* Tree = Behaviour.GetStateTree();
	if (!ensure(!bRunning) || !Tree || !Tree->IsReadyToRun() || !Owner.IsValid())
	{
		return nullptr;
	}
	const int32 Index = Free.IsEmpty() ? Brains.AddDefaulted() : Free.Pop(EAllowShrinking::No);
	FDreamCityBrain& Brain = Brains[Index];
	Brain = FDreamCityBrain();
	Brain.Tree = Tree;
	Brain.Agent = Agent;
	Brain.Agent.Kind = Kind;
	Brain.Agent.Agents = Owner;
	Brain.Actor = Actor;
	Brain.Thought = Now;
	Brain.Mind.Time = Now;
	const uint64 Own = DreamCity::SeedFor(Seed, *FString::Printf(TEXT("behaviour/%d"), Agent.Number));
	Brain.Mind.Random.Initialize(int32(Own & 0x7fffffff));
	Numbers.Add(Agent.Number, Index);

	const bool bRan = Run(Brain, [&Behaviour, Own](FStateTreeExecutionContext& Context)
	{
		FStateTreeExecutionContext::FStartParameters Parameters;
		Parameters.InitialGlobalParameters = Behaviour.GetGlobalParameters();
		// StateTree's own randomness -- a child state chosen at random, a transition's random delay -- from the agent's seed.
		Parameters.RandomSeed = int32((Own >> 32) & 0x7fffffff);
		Context.Start(MoveTemp(Parameters));
	});
	if (!bRan)
	{
		Numbers.Remove(Agent.Number);
		Brain = FDreamCityBrain();
		Free.Add(Index);
		return nullptr;
	}
	return &Brain;
}

void FDreamCityBrains::Stop(const int32 Number)
{
	const int32* Found = Numbers.Find(Number);
	if (!Found || !ensure(!bRunning))
	{
		return;
	}
	const int32 Index = *Found;
	FDreamCityBrain& Brain = Brains[Index];
	Run(Brain, [](FStateTreeExecutionContext& Context) { Context.Stop(); });
	// What it told as it stopped is still told.
	TArray<FDreamCityAgentEvent> Told = MoveTemp(Brain.Mind.Told);
	Numbers.Remove(Number);
	Brain = FDreamCityBrain();
	Free.Add(Index);
	if (!Told.IsEmpty())
	{
		if (UDreamCityAgentsSubsystem* Listening = Agents.Get())
		{
			for (FDreamCityAgentEvent& Event : Told)
			{
				Listening->Tell(MoveTemp(Event));
			}
		}
	}
}

void FDreamCityBrains::StopAllBut(const TFunctionRef<bool(int32 Number)> Keep)
{
	TArray<int32> Gone;
	for (const FDreamCityBrain& Brain : Brains)
	{
		if (Brain.IsUsed() && !Keep(Brain.Agent.Number))
		{
			Gone.Add(Brain.Agent.Number);
		}
	}
	for (const int32 Number : Gone)
	{
		Stop(Number);
	}
}

void FDreamCityBrains::Think(FDreamCityBrain& Brain, const double Now)
{
	const float Delta = float(FMath::Max(Now - Brain.Thought, 0.0));
	Brain.Thought = Now;
	Brain.Mind.Time = Now;
	Brain.bWoken = false;
	Run(Brain, [Delta](FStateTreeExecutionContext& Context) { Context.Tick(Delta); });
}

FInstancedStruct FDreamCityBrains::Ask(FDreamCityBrain& Brain, const FGameplayTag Tag, const FConstStructView Question, const double Now)
{
	FInstancedStruct Answer;
	if (bRunning || !Brain.IsUsed())
	{
		return Answer;
	}
	Brain.Mind.Time = FMath::Max(Now, Brain.Thought);
	Brain.Mind.Question = FInstancedStruct(Question);
	Brain.Mind.Answer.Reset();
	// Answered at once: no time passes for it, what is under way goes on as it was.
	Run(Brain, [Tag, Question](FStateTreeExecutionContext& Context)
	{
		Context.SendEvent(Tag, Question);
		Context.Tick(0.0f);
	});
	Answer = MoveTemp(Brain.Mind.Answer);
	Brain.Mind.Answer.Reset();
	Brain.Mind.Question.Reset();
	Brain.Mind.Asked = Tag;
	Brain.Mind.bAnswered = Answer.IsValid();
	return Answer;
}

void FDreamCityBrains::Send(FDreamCityBrain& Brain, const FGameplayTag Tag, const FConstStructView Payload)
{
	if (const FDreamCityAgentEvent* Event = Payload.GetPtr<const FDreamCityAgentEvent>())
	{
		Brain.Mind.Heard = *Event;
	}
	UActorComponent* OwnerComponent = Owner.Get();
	if (!OwnerComponent || !Brain.IsUsed())
	{
		return;
	}
	FStateTreeMinimalExecutionContext Context(OwnerComponent, Brain.Tree.Get(), Brain.Data);
	Context.SendEvent(Tag, Payload);
	Brain.bWoken = true;
}

void FDreamCityBrains::Flush()
{
	UDreamCityAgentsSubsystem* Listening = Agents.Get();
	TArray<FDreamCityAgentEvent> Told;
	for (FDreamCityBrain& Brain : Brains)
	{
		if (!Brain.Mind.Told.IsEmpty())
		{
			Told.Append(MoveTemp(Brain.Mind.Told));
			Brain.Mind.Told.Reset();
		}
	}
	if (Listening)
	{
		for (FDreamCityAgentEvent& Event : Told)
		{
			Listening->Tell(MoveTemp(Event));
		}
	}
}

void FDreamCityBrains::ForEach(const TFunctionRef<void(FDreamCityBrain&)> Visit)
{
	for (FDreamCityBrain& Brain : Brains)
	{
		if (Brain.IsUsed())
		{
			Visit(Brain);
		}
	}
}

void FDreamCityBrains::ForEach(const TFunctionRef<void(const FDreamCityBrain&)> Visit) const
{
	for (const FDreamCityBrain& Brain : Brains)
	{
		if (Brain.IsUsed())
		{
			Visit(Brain);
		}
	}
}

bool FDreamCityBrains::IsTurnOf(const FDreamCityBrain& Brain, const int64 Step, const int32 FarEvery)
{
	if (Brain.Agent.Tier != EDreamCityTier::Far || Brain.bWoken)
	{
		return true;
	}
	return FarEvery < MAX_int32 && (Step + Brain.Agent.Number) % FMath::Max(FarEvery, 1) == 0;
}

bool FDreamCityBrains::Run(FDreamCityBrain& Brain, const TFunctionRef<void(FStateTreeExecutionContext&)> Do)
{
	using namespace DreamCity::Behaviour;
	UActorComponent* OwnerComponent = Owner.Get();
	if (!OwnerComponent || !Brain.Tree || bRunning)
	{
		return false;
	}
	FStateTreeExecutionContext Context(*OwnerComponent, *Brain.Tree, Brain.Data);
	if (!Context.IsValid())
	{
		return false;
	}
	Context.SetContextDataByName(AgentName, FStateTreeDataView(FStructView::Make(Brain.Agent)));
	Context.SetContextDataByName(CityName, FStateTreeDataView(City.Get()));
	Context.SetContextDataByName(ClockName, FStateTreeDataView(Agents.Get()));
	Context.SetContextDataByName(ActorName, FStateTreeDataView(Brain.Actor.Get()));
	Context.SetCollectExternalDataCallback(FOnCollectStateTreeExternalData::CreateLambda(
		[&Brain, OwnerComponent](const FStateTreeExecutionContext&, const UStateTree*, TArrayView<const FStateTreeExternalDataDesc> Descs, TArrayView<FStateTreeDataView> Out)
		{
			UWorld* World = OwnerComponent->GetWorld();
			for (int32 Index = 0; Index < Descs.Num(); ++Index)
			{
				const UStruct* Struct = Descs[Index].Struct;
				if (Struct == FDreamCityMind::StaticStruct())
				{
					Out[Index] = FStateTreeDataView(FStructView::Make(Brain.Mind));
				}
				else if (const UClass* Class = Cast<UClass>(Struct))
				{
					if (World && Class->IsChildOf(UWorldSubsystem::StaticClass()))
					{
						Out[Index] = FStateTreeDataView(World->GetSubsystemBase(const_cast<UClass*>(Class)));
					}
					else if (OwnerComponent->IsA(Class))
					{
						Out[Index] = FStateTreeDataView(OwnerComponent);
					}
				}
			}
			return true;
		}));
	if (!Context.AreContextDataViewsValid())
	{
		return false;
	}
	TGuardValue<bool> Running(bRunning, true);
	Brain.Mind.Viewers = Viewers;
	Do(Context);
	Brain.Mind.Viewers = TConstArrayView<FDreamCityViewer>();
	return true;
}
