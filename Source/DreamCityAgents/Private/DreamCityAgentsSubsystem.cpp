// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityAgentsSubsystem.h"

#include "Components/ActorComponent.h"
#include "DreamCityAgentsSettings.h"
#include "DreamCityAgentsStats.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Actor.h"
#include "UObject/UnrealType.h"

namespace DreamCityAgentsSubsystemPrivate
{
	/** How many events are kept to look back on. */
	constexpr int32 RecentEvents = 64;

	/** Rain as hard as this, and it rains; as light as this, it does not again (DreamDynamicWorld's thresholds). */
	constexpr float RainFrom = 0.15f;
	constexpr float RainUntil = 0.05f;

	/** How far off the hour has to be set, or a time source's hour be from what it was, to be a jump of the time, h. */
	constexpr double JumpHours = 0.25;

	/** How far apart two hours are, the short way round the clock. */
	double HoursApart(const double A, const double B)
	{
		const double Apart = FMath::Abs(FMath::Fmod(A - B, 24.0));
		return FMath::Min(Apart, 24.0 - Apart);
	}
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
	// A clock the game has from the start stands at the game's hour from the start: no jump, nothing dealt again.
	if (UDreamCityAmbienceSubsystem* Ambience = Collection.InitializeDependency<UDreamCityAmbienceSubsystem>())
	{
		Ambience->OnChangedNative.AddUObject(this, &UDreamCityAgentsSubsystem::OnAmbienceChanged);
		if (Ambience->GetAmbience().Clock == EDreamCityClockOwner::Game)
		{
			bGameClock = true;
			Clock.bHourHeld = true;
			Clock.HeldHour = Ambience->GetGameClockHour();
		}
	}
}

void UDreamCityAgentsSubsystem::Deinitialize()
{
	if (UDreamCityAmbienceSubsystem* Ambience = UDreamCityAmbienceSubsystem::Get(this))
	{
		Ambience->OnChangedNative.RemoveAll(this);
	}
	DreamCity::Night::SetClock(GetWorld(), nullptr);
	Super::Deinitialize();
}

void UDreamCityAgentsSubsystem::OnAmbienceChanged(const FDreamCityAmbience& Now, const FDreamCityAmbience& Was)
{
	if (Now.Clock == Was.Clock)
	{
		return;
	}
	// Taken: the hour held at the game's, a jump where that is a quarter of an hour or more off. Given back: the day runs on
	// from the hour it is, as the city's own again.
	bGameClock = Now.Clock == EDreamCityClockOwner::Game;
	if (bGameClock)
	{
		const UDreamCityAmbienceSubsystem* Ambience = UDreamCityAmbienceSubsystem::Get(this);
		HoldHourOfDay(Ambience ? Ambience->GetGameClockHour() : GetHourOfDay());
	}
	else
	{
		ReleaseHourOfDay();
	}
}

void UDreamCityAgentsSubsystem::Tick(const float DeltaTime)
{
	using namespace DreamCityAgentsSubsystemPrivate;
	Super::Tick(DeltaTime);
	Clock.Advance(DeltaTime);
	// An area whose source is gone, gone with it.
	if (AreasBySource.ContainsByPredicate([](const TPair<TWeakObjectPtr<const UObject>, FDreamCityActiveArea>& Each) { return !Each.Key.IsValid(); }))
	{
		GatherActiveAreas();
	}
	// Following a time source: its hour, a jump where it says one or where its hour is far from what the clock came to.
	if (UObject* Source = TimeSource.Get())
	{
		double Hour = IDreamCityTimeSource::Execute_GetHourOfDay(Source);
		if (!FMath::IsFinite(Hour) || Hour < 0.0 || Hour > 24.0)
		{
			UE_LOG(LogDreamCityAgents, Error, TEXT("DCL1002: the time source %s gives the hour %f, outside 0 to 24"), *Source->GetName(), Hour);
			Hour = FMath::IsFinite(Hour) ? FMath::Clamp(Hour, 0.0, 24.0) : Clock.HourOfDay();
		}
		const int32 Serial = IDreamCityTimeSource::Execute_GetJumpSerial(Source);
		const double Apart = HoursApart(Hour, Clock.HourOfDay());
		if (Serial != SourceSerial || Apart >= JumpHours)
		{
			SourceSerial = Serial;
			Jumped(Apart);
		}
		if (Clock.bHourHeld)
		{
			Clock.HeldHour = Hour;
		}
		else
		{
			Clock.SetHourOfDay(Hour);
		}
	}
}

void UDreamCityAgentsSubsystem::SetTimeSource(UObject* Source)
{
	if (Source && !Source->GetClass()->ImplementsInterface(UDreamCityTimeSource::StaticClass()))
	{
		Source = nullptr;
	}
	if (TimeSource.IsValid() && Source && Source != TimeSource.Get())
	{
		UE_LOG(LogDreamCityAgents, Warning, TEXT("DCL1001: the city's clock follows %s now, no longer %s"), *Source->GetName(), *TimeSource->GetName());
	}
	TimeSource = Source;
	SourceSerial = Source ? IDreamCityTimeSource::Execute_GetJumpSerial(Source) : 0;
	// Set before the clock has run, it starts at the source's hour: no jump, nothing dealt again.
	if (Source && Clock.Time <= 0.0)
	{
		const double Hour = IDreamCityTimeSource::Execute_GetHourOfDay(Source);
		if (FMath::IsFinite(Hour) && Hour >= 0.0 && Hour <= 24.0)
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
	}
}

float UDreamCityAgentsSubsystem::GetRain() const
{
	// No rain where the ambience keeps the weather off, whatever the source or the game says.
	if (!DreamCity::Ambience::Of(GetWorld()).bWeather)
	{
		return 0.0f;
	}
	UObject* Source = TimeSource.Get();
	const float Said = Source ? IDreamCityTimeSource::Execute_GetRain(Source) : -1.0f;
	return Said >= 0.0f ? Said : RainSet;
}

void UDreamCityAgentsSubsystem::SetRain(const float Rain)
{
	RainSet = Rain >= 0.0f ? FMath::Min(Rain, 1.0f) : -1.0f;
}

void UDreamCityAgentsSubsystem::UpdateRain() const
{
	using namespace DreamCityAgentsSubsystemPrivate;
	const float Rain = GetRain();
	if (bRaining ? Rain < RainUntil : Rain >= RainFrom)
	{
		bRaining = !bRaining;
		++RainSerial;
	}
}

bool UDreamCityAgentsSubsystem::IsRaining() const
{
	UpdateRain();
	return bRaining;
}

int32 UDreamCityAgentsSubsystem::GetRainSerial() const
{
	UpdateRain();
	return RainSerial;
}

void UDreamCityAgentsSubsystem::RedealCity(const bool bEvenSeen)
{
	Jumped(0.0, /*bRedeal*/ true, bEvenSeen);
}

void UDreamCityAgentsSubsystem::Jumped(const double Hours, const bool bRedeal, const bool bEvenSeen)
{
	++Jump.Serial;
	Jump.Hours = Hours;
	Jump.bRedeal = bRedeal;
	Jump.bEvenSeen = bEvenSeen;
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
	const double Apart = DreamCityAgentsSubsystemPrivate::HoursApart(Hour, Clock.HourOfDay());
	if (Apart >= DreamCityAgentsSubsystemPrivate::JumpHours)
	{
		Jumped(Apart);
	}
	if (Clock.bHourHeld)
	{
		Clock.HeldHour = Hour;
	}
	else
	{
		Clock.SetHourOfDay(Hour);
	}
	OnHourAsked.Broadcast(EDreamCityHourAsk::Set, Hour);
}

void UDreamCityAgentsSubsystem::HoldHourOfDay(const float Hour)
{
	const double Apart = DreamCityAgentsSubsystemPrivate::HoursApart(Hour, Clock.HourOfDay());
	if (Apart >= DreamCityAgentsSubsystemPrivate::JumpHours)
	{
		Jumped(Apart);
	}
	Clock.bHourHeld = true;
	Clock.HeldHour = Hour;
	OnHourAsked.Broadcast(EDreamCityHourAsk::Hold, Hour);
}

void UDreamCityAgentsSubsystem::ReleaseHourOfDay()
{
	if (Clock.bHourHeld)
	{
		const double Hour = Clock.HourOfDay();
		Clock.bHourHeld = false;
		Clock.SetHourOfDay(Hour);
		OnHourAsked.Broadcast(EDreamCityHourAsk::Release, Hour);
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
	Stimuli.Reset();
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
	for (UObject* Each : SavedNow())
	{
		if (const IDreamCityAgentsSaved* Saved = Cast<IDreamCityAgentsSaved>(Each))
		{
			FDreamCityAgentsPart& Part = State.Parts.AddDefaulted_GetRef();
			Part.Key = KeyOf(*Each);
			Part.State = Saved->CaptureAgents();
		}
	}
	return State;
}

TArray<UObject*> UDreamCityAgentsSubsystem::SavedNow() const
{
	TArray<UObject*> Out;
	for (const TWeakObjectPtr<UActorComponent>& Each : Agents)
	{
		if (UActorComponent* Component = Each.Get())
		{
			Out.Add(Component);
		}
	}
	for (const TWeakObjectPtr<UObject>& Each : OtherSaved)
	{
		if (UObject* Other = Each.Get())
		{
			Out.Add(Other);
		}
	}
	return Out;
}

void UDreamCityAgentsSubsystem::AddSaved(UObject* Saved)
{
	OtherSaved.RemoveAll([](const TWeakObjectPtr<UObject>& Each) { return !Each.IsValid(); });
	IDreamCityAgentsSaved* AsSaved = Cast<IDreamCityAgentsSaved>(Saved);
	if (!AsSaved)
	{
		return;
	}
	OtherSaved.AddUnique(Saved);
	// Come after a save was taken back: what it kept, as it comes.
	const FString Key = KeyOf(*Saved);
	if (const int32 Part = Unclaimed.IndexOfByPredicate([&Key](const FDreamCityAgentsPart& Each) { return Each.Key == Key; }); Part != INDEX_NONE)
	{
		const FInstancedStruct Kept = Unclaimed[Part].State;
		Unclaimed.RemoveAt(Part);
		AsSaved->RestoreAgents(Kept);
	}
}

void UDreamCityAgentsSubsystem::RemoveSaved(UObject* Saved)
{
	OtherSaved.RemoveAll([Saved](const TWeakObjectPtr<UObject>& Each) { return !Each.IsValid() || Each.Get() == Saved; });
}

void UDreamCityAgentsSubsystem::RestoreState(const FDreamCityAgentsState& State)
{
	// What was felt before the save is over by now: a world loaded feels nothing it did not see.
	Stimuli.Reset();
	Clock.Time = State.Time;
	Clock.TimeScale = State.TimeScale;
	Clock.bPaused = State.bPaused;
	Clock.StartHour = State.StartHour;
	Clock.bHourHeld = State.bHourHeld;
	Clock.HeldHour = State.HeldHour;
	Round = State.Round;
	Unclaimed = State.Parts;
	// Each given back what it kept, none to those it kept nothing of; what is left kept for those that come after.
	for (UObject* Each : SavedNow())
	{
		IDreamCityAgentsSaved* Saved = Cast<IDreamCityAgentsSaved>(Each);
		if (!Saved)
		{
			continue;
		}
		const FString Key = KeyOf(*Each);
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

void UDreamCityAgentsSubsystem::SetActiveArea(const UObject* Source, const FVector Center, const float Radius, const int32 OutsideEvery)
{
	FDreamCityActiveArea Area;
	Area.Center = Center;
	Area.Radius = FMath::Max(Radius, 0.0f);
	Area.OutsideEvery = FMath::Max(OutsideEvery, 1);
	TPair<TWeakObjectPtr<const UObject>, FDreamCityActiveArea>* Had = AreasBySource.FindByPredicate([Source](const TPair<TWeakObjectPtr<const UObject>, FDreamCityActiveArea>& Each)
	{
		return Each.Key == Source;
	});
	if (Had)
	{
		Had->Value = Area;
	}
	else
	{
		AreasBySource.Emplace(Source, Area);
	}
	GatherActiveAreas();
}

void UDreamCityAgentsSubsystem::ClearActiveArea(const UObject* Source)
{
	if (AreasBySource.RemoveAll([Source](const TPair<TWeakObjectPtr<const UObject>, FDreamCityActiveArea>& Each) { return Each.Key == Source; }) > 0)
	{
		GatherActiveAreas();
	}
}

void UDreamCityAgentsSubsystem::GatherActiveAreas()
{
	AreasBySource.RemoveAll([](const TPair<TWeakObjectPtr<const UObject>, FDreamCityActiveArea>& Each) { return !Each.Key.IsValid(); });
	ActiveAreas.Reset();
	for (const TPair<TWeakObjectPtr<const UObject>, FDreamCityActiveArea>& Each : AreasBySource)
	{
		ActiveAreas.Add(Each.Value);
	}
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
	ReportStimulusOf(Event);
}

void UDreamCityAgentsSubsystem::ReportStimulusOf(const FDreamCityAgentEvent& Event)
{
	if (!bStimulusSources)
	{
		StimulusSources = DreamCity::Stimuli::Sources();
		bStimulusSources = true;
	}
	if (!Event.Tag.IsValid())
	{
		return;
	}
	for (const FDreamCityStimulusSource& Source : StimulusSources)
	{
		const FGameplayTag Of = FGameplayTag::RequestGameplayTag(Source.Event, false);
		if (!Of.IsValid() || !Event.Tag.MatchesTag(Of))
		{
			continue;
		}
		// Only where the payload's bool says so: a door forced open, not one opened.
		if (!Source.When.IsNone())
		{
			const UScriptStruct* Struct = Event.Payload.GetScriptStruct();
			const FBoolProperty* Flag = Struct ? CastField<FBoolProperty>(Struct->FindPropertyByName(Source.When)) : nullptr;
			if (!Flag || !Flag->GetPropertyValue_InContainer(Event.Payload.GetMemory()))
			{
				continue;
			}
		}
		const AActor* Actor = Event.Actor.Get();
		const FVector Where = !Event.Location.IsNearlyZero() ? Event.Location : Actor ? Actor->GetActorLocation() : FVector::ZeroVector;
		if (Where.IsNearlyZero() && !Actor)
		{
			continue;
		}
		ReportStimulus(Source.Stimulus, Where, const_cast<AActor*>(Actor), Actor ? Actor->GetActorForwardVector() : FVector::ZeroVector, Source.Scale);
		return;
	}
}

bool UDreamCityAgentsSubsystem::ReportStimulus(const FGameplayTag Tag, const FVector Location, AActor* Instigator, const FVector Direction, const float StrengthScale)
{
	const FDreamCityStimulusKind* Kind = DreamCity::Stimuli::KindOf(Tag);
	if (!Kind)
	{
		return false;
	}
	FDreamCityStimulus Stimulus;
	Stimulus.Tag = Tag;
	Stimulus.Location = Location;
	Stimulus.Origin = Location;
	Stimulus.Radius = Kind->Radius;
	Stimulus.Strength = Kind->Strength * FMath::Clamp(StrengthScale, 0.0f, 1.0f);
	Stimulus.Since = Clock.Time;
	Stimulus.Latest = Clock.Time;
	Stimulus.Until = Clock.Time + Kind->Duration;
	Stimulus.Spread = Kind->Spread;
	Stimulus.Instigator = Instigator;
	Stimulus.Fan = Kind->Fan;
	Stimulus.Direction = Direction.IsNearlyZero() ? FVector::ForwardVector : Direction.GetSafeNormal();
	Stimuli.Report(Stimulus);
	return true;
}

void UDreamCityAgentsSubsystem::SpreadStimulus(const FDreamCityStimulus& From, const FVector& Location, const float Strength)
{
	const FDreamCityStimulusKind* Kind = DreamCity::Stimuli::KindOf(DreamCity::Tags::StimulusPanic);
	if (!Kind || From.Hop + 1 > DreamCity::Stimuli::HopsOf(From.Spread))
	{
		return;
	}
	FDreamCityStimulus Stimulus;
	Stimulus.Tag = DreamCity::Tags::StimulusPanic;
	Stimulus.Incident = From.Incident;
	Stimulus.Origin = From.Origin;
	Stimulus.Location = Location;
	Stimulus.Radius = Kind->Radius;
	Stimulus.Strength = FMath::Clamp(Strength, 0.0f, 1.0f);
	Stimulus.Since = Clock.Time;
	Stimulus.Latest = Clock.Time;
	Stimulus.Until = Clock.Time + Kind->Duration;
	Stimulus.Hop = From.Hop + 1;
	Stimulus.Spread = From.Spread;
	Stimulus.Instigator = From.Instigator;
	Stimuli.Report(Stimulus);
}

TConstArrayView<FDreamCityStimulus> UDreamCityAgentsSubsystem::GetStimuli()
{
	Stimuli.Update(Clock.Time);
	return Stimuli.Get();
}

int32 UDreamCityAgentsSubsystem::GetStimuliRevision()
{
	Stimuli.Update(Clock.Time);
	return Stimuli.GetRevision();
}
