// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityAgentsSubsystem.h"

#include "Components/ActorComponent.h"
#include "DreamCityAgentsSettings.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

namespace DreamCityAgentsSubsystemPrivate
{
	/** How many events are kept to look back on. */
	constexpr int32 RecentEvents = 64;
}

UDreamCityAgentsSubsystem* UDreamCityAgentsSubsystem::Get(const UObject* Context)
{
	const UWorld* World = Context ? Context->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UDreamCityAgentsSubsystem>() : nullptr;
}

bool UDreamCityAgentsSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UDreamCityAgentsSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	const UDreamCityAgentsSettings* Settings = GetDefault<UDreamCityAgentsSettings>();
	Clock = FDreamCityClock();
	Clock.StartHour = Settings->StartHour;
	Clock.DayLength = FMath::Max(Settings->DayLength, 1.0f) * 60.0;
	Clock.bHourHeld = Settings->bHoldHour;
	Clock.HeldHour = Settings->HeldHour;
	Clock.TimeScale = FMath::Max(Settings->TimeScale, 0.0f);
	DreamCity::Night::SetClock(GetWorld(), this);
}

void UDreamCityAgentsSubsystem::Deinitialize()
{
	DreamCity::Night::SetClock(GetWorld(), nullptr);
	Super::Deinitialize();
}

void UDreamCityAgentsSubsystem::Tick(const float DeltaTime)
{
	Super::Tick(DeltaTime);
	Clock.Advance(DeltaTime);
}

TStatId UDreamCityAgentsSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UDreamCityAgentsSubsystem, STATGROUP_Tickables);
}

float UDreamCityAgentsSubsystem::GetHourOfDay() const
{
	return float(Clock.HourOfDay());
}

void UDreamCityAgentsSubsystem::SetHourOfDay(const float Hour)
{
	if (Clock.bHourHeld)
	{
		Clock.HeldHour = Hour;
	}
	else
	{
		Clock.SetHourOfDay(Hour);
	}
}

void UDreamCityAgentsSubsystem::HoldHourOfDay(const float Hour)
{
	Clock.bHourHeld = true;
	Clock.HeldHour = Hour;
}

void UDreamCityAgentsSubsystem::ReleaseHourOfDay()
{
	if (Clock.bHourHeld)
	{
		const double Hour = Clock.HourOfDay();
		Clock.bHourHeld = false;
		Clock.SetHourOfDay(Hour);
	}
}

void UDreamCityAgentsSubsystem::SetTimeScale(const float Scale)
{
	Clock.TimeScale = FMath::Max(Scale, 0.0f);
}

void UDreamCityAgentsSubsystem::SetPaused(const bool bPaused)
{
	Clock.bPaused = bPaused;
}

void UDreamCityAgentsSubsystem::ResetRound()
{
	const UDreamCityAgentsSettings* Settings = GetDefault<UDreamCityAgentsSettings>();
	Clock.Time = 0.0;
	Clock.StartHour = Settings->StartHour;
	++Round;
	Unclaimed.Reset();
	FDreamCityAgentEvent Reset;
	Reset.Tag = DreamCity::Tags::RoundReset;
	Tell(MoveTemp(Reset));
}

FDreamCityAgentsState UDreamCityAgentsSubsystem::CaptureState() const
{
	FDreamCityAgentsState State;
	State.Time = Clock.Time;
	State.TimeScale = Clock.TimeScale;
	State.bPaused = Clock.bPaused;
	State.StartHour = Clock.StartHour;
	State.bHourHeld = Clock.bHourHeld;
	State.HeldHour = Clock.HeldHour;
	State.Round = Round;
	for (const TWeakObjectPtr<UActorComponent>& Each : Agents)
	{
		const UActorComponent* Component = Each.Get();
		if (const IDreamCityAgentsSaved* Saved = Cast<IDreamCityAgentsSaved>(Component))
		{
			FDreamCityAgentsPart& Part = State.Parts.AddDefaulted_GetRef();
			Part.Key = KeyOf(*Component);
			Part.State = Saved->CaptureAgents();
		}
	}
	return State;
}

void UDreamCityAgentsSubsystem::RestoreState(const FDreamCityAgentsState& State)
{
	Clock.Time = State.Time;
	Clock.TimeScale = State.TimeScale;
	Clock.bPaused = State.bPaused;
	Clock.StartHour = State.StartHour;
	Clock.bHourHeld = State.bHourHeld;
	Clock.HeldHour = State.HeldHour;
	Round = State.Round;
	Unclaimed = State.Parts;
	// Each given back what it kept, none to those it kept nothing of; what is left kept for those that come after.
	for (const TWeakObjectPtr<UActorComponent>& Each : TArray<TWeakObjectPtr<UActorComponent>>(Agents))
	{
		UActorComponent* Component = Each.Get();
		IDreamCityAgentsSaved* Saved = Cast<IDreamCityAgentsSaved>(Component);
		if (!Saved)
		{
			continue;
		}
		const FString Key = KeyOf(*Component);
		const int32 Part = Unclaimed.IndexOfByPredicate([&Key](const FDreamCityAgentsPart& Each) { return Each.Key == Key; });
		if (Part == INDEX_NONE)
		{
			Saved->RestoreAgents(FInstancedStruct());
			continue;
		}
		const FInstancedStruct Kept = Unclaimed[Part].State;
		Unclaimed.RemoveAt(Part);
		Saved->RestoreAgents(Kept);
	}
}

FString UDreamCityAgentsSubsystem::KeyOf(const UObject& InAgents) const
{
	if (const IDreamCityAgentsSaved* Saved = Cast<IDreamCityAgentsSaved>(&InAgents))
	{
		if (FString Key = Saved->GetAgentsKey(); !Key.IsEmpty())
		{
			return Key;
		}
	}
	return InAgents.GetPathName(GetWorld());
}

UActorComponent* UDreamCityAgentsSubsystem::FindByKey(const FString& Key) const
{
	for (const TWeakObjectPtr<UActorComponent>& Each : Agents)
	{
		UActorComponent* Component = Each.Get();
		if (Component && KeyOf(*Component) == Key)
		{
			return Component;
		}
	}
	return nullptr;
}

void UDreamCityAgentsSubsystem::AddAgents(UActorComponent* InAgents)
{
	Agents.RemoveAll([](const TWeakObjectPtr<UActorComponent>& Each) { return !Each.IsValid(); });
	if (!InAgents)
	{
		return;
	}
	Agents.AddUnique(InAgents);
	// One a game made again after a save was taken back: what it kept, as it comes.
	if (IDreamCityAgentsSaved* Saved = Cast<IDreamCityAgentsSaved>(InAgents); Saved && !Unclaimed.IsEmpty())
	{
		const FString Key = KeyOf(*InAgents);
		if (const int32 Part = Unclaimed.IndexOfByPredicate([&Key](const FDreamCityAgentsPart& Each) { return Each.Key == Key; }); Part != INDEX_NONE)
		{
			const FInstancedStruct Kept = Unclaimed[Part].State;
			Unclaimed.RemoveAt(Part);
			Saved->RestoreAgents(Kept);
		}
	}
}

void UDreamCityAgentsSubsystem::RemoveAgents(UActorComponent* InAgents)
{
	Agents.RemoveAll([InAgents](const TWeakObjectPtr<UActorComponent>& Each) { return !Each.IsValid() || Each.Get() == InAgents; });
}

const TArray<FDreamCityViewer>& UDreamCityAgentsSubsystem::GetViewers()
{
	if (ViewersFrame != GFrameCounter)
	{
		ViewersFrame = GFrameCounter;
		const UWorld* World = GetWorld();
		Viewers = World ? DreamCity::Agents::ViewersOf(*World) : TArray<FDreamCityViewer>();
	}
	return Viewers;
}

void UDreamCityAgentsSubsystem::SetMovers(const UObject* Source, TArray<FDreamCityMover> InMovers)
{
	if (InMovers.IsEmpty())
	{
		Movers.Remove(Source);
		return;
	}
	Movers.Add(Source, MoveTemp(InMovers));
}

void UDreamCityAgentsSubsystem::GetMovers(TArray<FDreamCityMover>& Out) const
{
	Out.Reset();
	for (const TPair<TWeakObjectPtr<const UObject>, TArray<FDreamCityMover>>& Each : Movers)
	{
		if (Each.Key.IsValid())
		{
			Out.Append(Each.Value);
		}
	}
	// And the players, as they move, but where a source said them already -- in a car of a traffic's.
	const UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		APawn* Pawn = It->IsValid() ? It->Get()->GetPawn() : nullptr;
		if (!Pawn || Out.ContainsByPredicate([Pawn](const FDreamCityMover& Mover) { return Mover.Actor.Get() == Pawn; }))
		{
			continue;
		}
		const FBox Extent = Pawn->GetComponentsBoundingBox();
		if (!Extent.IsValid)
		{
			continue;
		}
		FDreamCityMover& Mover = Out.AddDefaulted_GetRef();
		Mover.Actor = Pawn;
		Mover.Ground = FTransform(FRotator(0.0, Pawn->GetActorRotation().Yaw, 0.0), FVector(Extent.GetCenter().X, Extent.GetCenter().Y, Extent.Min.Z));
		Mover.HalfSize = Extent.GetExtent();
		Mover.Velocity = Pawn->GetVelocity();
	}
}

void UDreamCityAgentsSubsystem::SetBlockers(const UObject* Source, TArray<FDreamCityBlocker> InBlockers)
{
	const bool bHad = Blockers.Contains(Source);
	if (InBlockers.IsEmpty())
	{
		if (bHad)
		{
			Blockers.Remove(Source);
			++BlockersRevision;
		}
		return;
	}
	Blockers.Add(Source, MoveTemp(InBlockers));
	++BlockersRevision;
}

void UDreamCityAgentsSubsystem::GetBlockers(TArray<FDreamCityBlocker>& Out) const
{
	Out.Reset();
	for (const TPair<TWeakObjectPtr<const UObject>, TArray<FDreamCityBlocker>>& Each : Blockers)
	{
		if (Each.Key.IsValid())
		{
			Out.Append(Each.Value);
		}
	}
}

bool UDreamCityAgentsSubsystem::SendToAgent(const FDreamCityAgent& Agent, const FGameplayTag Tag, const FInstancedStruct& Payload)
{
	IDreamCityBehaviourHost* Host = Cast<IDreamCityBehaviourHost>(Agent.Agents.Get());
	return Host && Host->SendToAgent(Agent.Number, Tag, FConstStructView(Payload));
}

void UDreamCityAgentsSubsystem::SendToAll(UDreamCityData* City, const TArray<EDreamCityAgentKind>& Kinds, const FGameplayTag Tag, const FInstancedStruct& Payload)
{
	// Each sends to its own: none of them changes who is registered.
	for (const TWeakObjectPtr<UActorComponent>& Each : TArray<TWeakObjectPtr<UActorComponent>>(Agents))
	{
		IDreamCityBehaviourHost* Host = Cast<IDreamCityBehaviourHost>(Each.Get());
		if (Host && (!City || Host->GetAgentsCity() == City) && (Kinds.IsEmpty() || Kinds.Contains(Host->GetAgentKind())))
		{
			Host->SendToAll(Tag, FConstStructView(Payload));
		}
	}
}

bool UDreamCityAgentsSubsystem::FindAgent(const AActor* Actor, FDreamCityAgent& OutAgent) const
{
	const FDreamCityBrain* Brain = FindBrain(Actor);
	if (Brain)
	{
		OutAgent = Brain->Agent;
	}
	return Brain != nullptr;
}

const FDreamCityBrain* UDreamCityAgentsSubsystem::FindBrain(const AActor* Actor) const
{
	for (const TWeakObjectPtr<UActorComponent>& Each : Agents)
	{
		const IDreamCityBehaviourHost* Host = Cast<IDreamCityBehaviourHost>(Each.Get());
		const FDreamCityBrains* Brains = Host ? Host->GetBrains() : nullptr;
		if (const FDreamCityBrain* Brain = Brains ? Brains->FindByActor(Actor) : nullptr)
		{
			return Brain;
		}
	}
	return nullptr;
}

void UDreamCityAgentsSubsystem::Tell(FDreamCityAgentEvent Event)
{
	using namespace DreamCityAgentsSubsystemPrivate;
	Event.Time = Clock.Time;
	if (Recent.Num() >= RecentEvents)
	{
		Recent.RemoveAt(0, Recent.Num() - RecentEvents + 1, EAllowShrinking::No);
	}
	Recent.Add(Event);
	OnAgentEvent.Broadcast(Event);
	OnEvent.Broadcast(Event);
}
