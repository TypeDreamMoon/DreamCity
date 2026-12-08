// Copyright DreamMoon. All Rights Reserved.

// How the crowd's people react to the stimuli in the world (Life.md, Reactions): each step, who feels which and how strongly,
// what each does about it by how they feel it and who they are, and what each reacting does next -- all of it the crowd's, far
// off as near, by the orders and the ways it already has.

#include "DreamCityAgentsSubsystem.h"
#include "DreamCityCrowdComponent.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityPersonBehaviour.h"
#include "DreamCityPlaces.h"
#include "DreamCityRandom.h"
#include "DreamCityAgentsStats.h"
#include "GameFramework/Actor.h"
#include "Hash/CityHash.h"

namespace DreamCityCrowdReactionsPrivate
{
	/** How many decide how they react a step at most: an incident's crowd decides over a few steps, not one. */
	constexpr int32 ReactionsPerStep = 64;

	/** How fast someone runs, and hurries, of their own pace. */
	constexpr double RunPace = 2.2;
	constexpr double HurryPace = 1.3;

	/** Of an incident, as many look on at most; within so far of its origin, cm, those who do; and how near and far of it they
	 *  stand, cm. */
	constexpr int32 MostGawkers = 12;
	constexpr double GawkReach = 1000.0;
	constexpr double GawkNear = 600.0;
	constexpr double GawkFar = 1500.0;

	/** As many looking on as this, and the incident gathers those curious about it, every so many seconds. */
	constexpr int32 GatheringFrom = 3;
	constexpr double GatheringEvery = 2.0;

	/** As many going to look on find their way there a step at most: the rest the next (a way found is the dearest of a
	 *  reaction). */
	constexpr int32 GawkRoutesPerStep = 4;

	/** Someone calling it in, nearer than this to it, first goes off this far. */
	constexpr double CallNear = 1500.0;

	double CoolOf(const EDreamCityReactionTier Tier)
	{
		return Tier == EDreamCityReactionTier::Panic ? 20.0 : Tier == EDreamCityReactionTier::Scare ? 10.0 : 5.0;
	}

	/** A seed of Root's for A, B and C: who someone is, of an incident. */
	uint64 SeedOf(const uint64 Root, const uint32 What, const uint32 A, const uint32 B = 0, const uint32 C = 0)
	{
		const uint32 Of[4] = { What, A, B, C };
		return CityHash64WithSeed(reinterpret_cast<const char*>(Of), sizeof(Of), Root);
	}

	/** What a seed is of. */
	enum ESeed : uint32
	{
		Temper = 1,
		Reacting,
		Gawking,
		Calling,
		Filming,
	};

	/** The poses of the crowd's far-off figures a reaction draws them in, after the interaction's 1 to 3 (Crowd.md, Drawing). */
	constexpr uint8 RunPose = 4;
	constexpr uint8 CowerPose = 5;
	constexpr uint8 PhonePose = 6;

	bool IsLoud(const FGameplayTag& Tag)
	{
		return Tag == DreamCity::Tags::StimulusGunshot || Tag == DreamCity::Tags::StimulusExplosion;
	}

	/** Whether Person walks towards Origin: the way they go where they stand, not where their walk edge ends -- one that runs on
	 *  past it they walk towards it till they pass it -- and not near across it. */
	bool WalksTowards(const FDreamCityCrowdSim& Crowd, const FDreamCityPerson& Person, const FVector& Origin)
	{
		const FDreamCityWalkGraph& Walks = Crowd.GetWalks();
		if (!Walks.GetEdges().IsValidIndex(Person.Place.Edge))
		{
			return false;
		}
		FVector Along = FVector::ZeroVector;
		Walks.PointAt(Person.Place.Edge, Person.Place.Distance, &Along);
		const FVector Way = (Person.Place.bForward ? Along : -Along).GetSafeNormal2D();
		return FVector::DotProduct(Way, (Origin - Crowd.LocationOf(Person.Place)).GetSafeNormal2D()) > 0.1;
	}
}

EDreamCityStimulusReaction UDreamCityCrowdComponent::GetReaction(const int32 Number) const
{
	const FReaction* Reaction = Reactions.Find(uint32(Number));
	return Reaction ? Reaction->Kind : EDreamCityStimulusReaction::None;
}

EDreamCityReactionTier UDreamCityCrowdComponent::GetReactionTier(const int32 Number) const
{
	const FReaction* Reaction = Reactions.Find(uint32(Number));
	return Reaction && Reaction->Kind != EDreamCityStimulusReaction::None ? Reaction->Tier : EDreamCityReactionTier::None;
}

uint8 UDreamCityCrowdComponent::ReactionPoseOf(const uint32 Number) const
{
	using namespace DreamCityCrowdReactionsPrivate;
	const FReaction* Reaction = Reactions.Find(Number);
	if (!Reaction)
	{
		return 0;
	}
	switch (Reaction->Kind)
	{
	case EDreamCityStimulusReaction::Run:
		return RunPose;
	case EDreamCityStimulusReaction::Cower:
		return Reaction->Stage == 0 ? CowerPose : RunPose;
	case EDreamCityStimulusReaction::Call:
		return Reaction->Stage == 1 ? PhonePose : 0;
	case EDreamCityStimulusReaction::Gawk:
	{
		// Of those looking on, half film it, by who they are.
		FDreamCityRandom Random(SeedOf(TripSeed, Filming, Number));
		return Reaction->Stage == 1 && Random.Fraction() < 0.5 ? PhonePose : 0;
	}
	default:
		return 0;
	}
}

const FVector* UDreamCityCrowdComponent::ReactionLookedAt(const uint32 Number) const
{
	const FReaction* Reaction = Reactions.Find(Number);
	if (!Reaction)
	{
		return nullptr;
	}
	const bool bLooks = Reaction->Kind == EDreamCityStimulusReaction::Look || (Reaction->Kind == EDreamCityStimulusReaction::Gawk && Reaction->Stage == 1)
		|| (Reaction->Kind == EDreamCityStimulusReaction::Call && Reaction->Stage == 1);
	return bLooks ? &Reaction->Origin : nullptr;
}

FName UDreamCityCrowdComponent::ReactionPoseKind(const uint8 Pose)
{
	using namespace DreamCityCrowdReactionsPrivate;
	return Pose == RunPose ? FName(TEXT("run")) : Pose == CowerPose ? FName(TEXT("cower")) : Pose == PhonePose ? FName(TEXT("phone")) : NAME_None;
}

int32 UDreamCityCrowdComponent::GetReactionIncident(const int32 Number) const
{
	const FReaction* Reaction = Reactions.Find(uint32(Number));
	return Reaction ? Reaction->Incident : 0;
}

int32 UDreamCityCrowdComponent::NumReacting() const
{
	int32 Count = 0;
	for (const TPair<uint32, FReaction>& Each : Reactions)
	{
		Count += Each.Value.Kind != EDreamCityStimulusReaction::None ? 1 : 0;
	}
	return Count;
}

int32 UDreamCityCrowdComponent::NumReactingTo(const int32 Incident, const EDreamCityStimulusReaction Reaction) const
{
	int32 Count = 0;
	for (const TPair<uint32, FReaction>& Each : Reactions)
	{
		Count += Each.Value.Kind != EDreamCityStimulusReaction::None && Each.Value.Incident == Incident && (Reaction == EDreamCityStimulusReaction::None || Each.Value.Kind == Reaction) ? 1 : 0;
	}
	return Count;
}

UDreamCityCrowdComponent::ETemper UDreamCityCrowdComponent::TemperOf(const uint32 Number) const
{
	// A quarter timid, a quarter curious, by who they are: the same draw each time.
	FDreamCityRandom Random(DreamCityCrowdReactionsPrivate::SeedOf(TripSeed, DreamCityCrowdReactionsPrivate::Temper, Number));
	const double Draw = Random.Fraction();
	return Draw < 0.25 ? ETemper::Timid : Draw < 0.5 ? ETemper::Curious : ETemper::Plain;
}

FDreamCityPersonOrders UDreamCityCrowdComponent::OrdersWith(const uint32 Number, const FDreamCityPersonOrders& Base) const
{
	using namespace DreamCityCrowdReactionsPrivate;
	FDreamCityPersonOrders Out = Base;
	// In the rain with no umbrella: quicker, out of it (Life.md, Rain).
	if (bRaining && !HasUmbrella(Number))
	{
		Out.PaceFactor = FMath::Max(Out.PaceFactor, double(RainPace));
	}
	// Turned back for a reaction: not turned again by their behaviour's orders as they were then.
	if (const TPair<uint32, uint32>* Kept = TurnsKept.Find(Number); Kept && Base.TurnBack == Kept->Key)
	{
		Out.TurnBack = Kept->Value;
	}
	const FReaction* Reaction = Reactions.Find(Number);
	if (!Reaction)
	{
		return Out;
	}
	switch (Reaction->Kind)
	{
	case EDreamCityStimulusReaction::Look:
		Out.bStand = true;
		break;
	case EDreamCityStimulusReaction::Avoid:
		Out.bStand = false;
		Out.TurnBack = Reaction->TurnBack;
		break;
	case EDreamCityStimulusReaction::Run:
		Out.bStand = false;
		Out.PaceFactor = FMath::Max(Base.PaceFactor, RunPace);
		Out.TurnBack = Reaction->TurnBack != 0 ? Reaction->TurnBack : Out.TurnBack;
		break;
	case EDreamCityStimulusReaction::Cower:
		Out.bStand = Reaction->Stage == 0;
		Out.PaceFactor = Reaction->Stage == 0 ? Base.PaceFactor : FMath::Max(Base.PaceFactor, RunPace);
		break;
	case EDreamCityStimulusReaction::Gawk:
		Out.bStand = Reaction->Stage == 1;
		break;
	case EDreamCityStimulusReaction::Call:
		Out.bStand = Reaction->Stage == 1;
		Out.PaceFactor = Reaction->Stage == 0 ? FMath::Max(Base.PaceFactor, HurryPace) : Base.PaceFactor;
		break;
	case EDreamCityStimulusReaction::Hurry:
		Out.PaceFactor = FMath::Max(Base.PaceFactor, HurryPace);
		break;
	default:
		break;
	}
	return Out;
}

void UDreamCityCrowdComponent::ApplyOrders(const FDreamCityAgentHandle& Handle, const uint32 Number)
{
	if (Sim)
	{
		const FDreamCityPersonOrders* Base = BehaviourOrders.Find(Number);
		Sim->SetOrders(Handle, OrdersWith(Number, Base ? *Base : FDreamCityPersonOrders()));
	}
}

bool UDreamCityCrowdComponent::ReactionWayAway(const FDreamCityWayChoice& Choice, int32& OutWay) const
{
	const FReaction* Reaction = Choice.Person && Sim ? Reactions.Find(Choice.Person->Number) : nullptr;
	if (!Reaction)
	{
		return false;
	}
	const bool bAway = Reaction->Kind == EDreamCityStimulusReaction::Run || Reaction->Kind == EDreamCityStimulusReaction::Avoid
		|| (Reaction->Kind == EDreamCityStimulusReaction::Cower && Reaction->Stage == 1) || (Reaction->Kind == EDreamCityStimulusReaction::Call && Reaction->Stage == 0);
	if (!bAway)
	{
		return false;
	}
	OutWay = DreamCity::Crowd::ChooseWayAway(*Sim, Choice, Reaction->Origin);
	return true;
}

int32 UDreamCityCrowdComponent::GawkersNear(const FVector& Origin) const
{
	using namespace DreamCityCrowdReactionsPrivate;
	int32 Count = 0;
	for (const TPair<uint32, FReaction>& Each : Reactions)
	{
		Count += Each.Value.Kind == EDreamCityStimulusReaction::Gawk && FVector::DistSquared2D(Each.Value.Origin, Origin) < FMath::Square(GawkReach) ? 1 : 0;
	}
	return Count;
}

void UDreamCityCrowdComponent::EndReaction(const FDreamCityAgentHandle& Handle, const uint32 Number)
{
	using namespace DreamCityCrowdReactionsPrivate;
	FReaction* Reaction = Reactions.Find(Number);
	if (!Reaction)
	{
		return;
	}
	if (Reaction->Kind == EDreamCityStimulusReaction::Avoid || (Reaction->Kind == EDreamCityStimulusReaction::Run && Reaction->TurnBack != 0))
	{
		const FDreamCityPersonOrders* Base = BehaviourOrders.Find(Number);
		TurnsKept.Add(Number, { Base ? Base->TurnBack : 0u, Reaction->TurnBack });
	}
	const bool bWent = Reaction->Kind == EDreamCityStimulusReaction::Gawk;
	Reaction->Kind = EDreamCityStimulusReaction::None;
	Reaction->CoolUntil = Sim ? Sim->GetTime() + CoolOf(Reaction->Tier) : 0.0;
	Reaction->SpreadAt = -1.0;
	if (Sim && bWent)
	{
		Sim->ClearGoal(Handle);
	}
	ApplyOrders(Handle, Number);
}

void UDreamCityCrowdComponent::React(const FDreamCityAgentHandle& Handle, const FDreamCityPerson& Person, const FDreamCityStimulus& Stimulus, const float Felt,
	const double Distance)
{
	using namespace DreamCityCrowdReactionsPrivate;
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this);
	if (!Sim || !Agents)
	{
		return;
	}
	const double Now = Sim->GetTime();
	const uint32 Number = Person.Number;
	EDreamCityReactionTier Tier = DreamCity::Stimuli::TierOf(Felt);
	// Their behaviour's say first: no notice taken -- once for the incident, as though they had -- or felt no harder than it
	// has them feel any.
	const FDreamCityBrain* Brain = Brains.Find(int32(Number));
	const FDreamCityReactRule* Rule = Brain ? Brain->Mind.FindRule<FDreamCityReactRule>() : nullptr;
	if (Rule && Rule->Response == EDreamCityStimulusResponse::AtMost)
	{
		Tier = FMath::Min(Tier, Rule->Most);
	}
	const auto NoNotice = [&]
	{
		FReaction& Taken = Reactions.FindOrAdd(Number);
		Taken.Incident = Stimulus.Incident;
		Taken.Tier = FMath::Max(Taken.Tier, Tier);
		Taken.CoolUntil = FMath::Max(Taken.CoolUntil, Now);
	};
	if ((Rule && Rule->Response == EDreamCityStimulusResponse::Ignore) || Tier == EDreamCityReactionTier::None)
	{
		NoNotice();
		return;
	}
	FDreamCityRandom Random(SeedOf(TripSeed, Reacting, uint32(Stimulus.Incident), uint32(Stimulus.Hop), Number));
	const ETemper Temper = TemperOf(Number);
	const bool bOnTheirWay = GetActivity(int32(Number)) == EDreamCityActivity::Commute;
	const double Draw = Random.Fraction();
	EDreamCityStimulusReaction Kind = EDreamCityStimulusReaction::Look;
	switch (Tier)
	{
	case EDreamCityReactionTier::Panic:
		// Run, most; cower first at a gunshot or a blast; those far enough, call it in.
		Kind = Draw < 0.6 ? EDreamCityStimulusReaction::Run : Draw < 0.85 ? (IsLoud(Stimulus.Tag) ? EDreamCityStimulusReaction::Cower : EDreamCityStimulusReaction::Run)
			: (Distance > CallNear ? EDreamCityStimulusReaction::Call : EDreamCityStimulusReaction::Run);
		break;
	case EDreamCityReactionTier::Scare:
		// The timid run, the curious go to look on -- half as many on their way somewhere -- the rest keep out of its way; of
		// them all, some call it in.
		Kind = Temper == ETemper::Timid ? EDreamCityStimulusReaction::Run : Temper == ETemper::Curious && (!bOnTheirWay || Draw < 0.5) ? EDreamCityStimulusReaction::Gawk
			: EDreamCityStimulusReaction::Avoid;
		Kind = Random.Fraction() < 0.15 ? EDreamCityStimulusReaction::Call : Kind;
		break;
	default:
		// A look; half the curious -- a quarter, on their way -- go to look on.
		Kind = Temper == ETemper::Curious && Draw < (bOnTheirWay ? 0.25 : 0.5) ? EDreamCityStimulusReaction::Gawk : EDreamCityStimulusReaction::Look;
		break;
	}
	// As many look on as the incident has room for, the nearest first: the rest only look, or keep out of its way.
	if (Kind == EDreamCityStimulusReaction::Gawk && GawkersNear(Stimulus.Origin) >= MostGawkers)
	{
		Kind = Tier == EDreamCityReactionTier::Scare ? EDreamCityStimulusReaction::Avoid : EDreamCityStimulusReaction::Look;
	}
	// Asked: their behaviour, where it says to, else the game's policy.
	AActor* Actor = nullptr;
	for (const FNear& Each : Near)
	{
		Actor = Each.Number == Number && Each.Actor.IsValid() ? Each.Actor.Get() : Actor;
	}
	FDreamCityReactionChoice Choice;
	Choice.Person = &Person;
	Choice.PersonActor = Actor;
	Choice.Stimulus = &Stimulus;
	Choice.Tier = Tier;
	Choice.Felt = Felt;
	Choice.Distance = Distance;
	Choice.Reaction = Kind;
	Kind = Sim->GetPolicy().ChooseReaction(Choice);
	if (Kind == EDreamCityStimulusReaction::None)
	{
		NoNotice();
		return;
	}
	// A look on given where the incident has no room for more, a look.
	if (Kind == EDreamCityStimulusReaction::Gawk && GawkersNear(Stimulus.Origin) >= MostGawkers)
	{
		Kind = EDreamCityStimulusReaction::Look;
	}

	// Seated, up first.
	if (Seated.Contains(Number))
	{
		Sim->GetUp(Handle);
		Seated.Remove(Number);
		LetGoOf(Number);
	}
	FReaction& Reaction = Reactions.FindOrAdd(Number);
	const EDreamCityReactionTier WasTier = Reaction.Kind != EDreamCityStimulusReaction::None ? Reaction.Tier : EDreamCityReactionTier::None;
	Reaction = FReaction();
	Reaction.Incident = Stimulus.Incident;
	Reaction.Tier = FMath::Max(Tier, WasTier);
	Reaction.Kind = Kind;
	Reaction.Origin = Stimulus.Origin;
	Reaction.Felt = Felt;
	Reaction.Hop = Stimulus.Hop;
	Reaction.Spread = Stimulus.Spread;
	// What they do changes where they go: their trip, but for a look or a hurry, given up -- their day sends them on after.
	const bool bKeepsTrip = Kind == EDreamCityStimulusReaction::Look || Kind == EDreamCityStimulusReaction::Hurry;
	if (!bKeepsTrip)
	{
		TripsByNumber.Remove(Number);
		LetGoOf(Number);
		Sim->ClearGoal(Handle);
	}
	switch (Kind)
	{
	case EDreamCityStimulusReaction::Look:
		Reaction.Until = Now + Random.Range(1.0, 3.0);
		break;
	case EDreamCityStimulusReaction::Avoid:
		Reaction.Until = Now + 15.0;
		Reaction.TurnBack = ++TurnBacks == 0 ? ++TurnBacks : TurnBacks;
		break;
	case EDreamCityStimulusReaction::Run:
		Reaction.Until = Now + 40.0;
		Reaction.Away = FMath::Max(Random.Range(4000.0, 8000.0), Distance + 2000.0);
		// Walking towards it, back the way they came first, not on to the next corner.
		if (DreamCityCrowdReactionsPrivate::WalksTowards(*Sim, Person, Stimulus.Origin))
		{
			Reaction.TurnBack = ++TurnBacks == 0 ? ++TurnBacks : TurnBacks;
		}
		break;
	case EDreamCityStimulusReaction::Cower:
		Reaction.Until = Now + Random.Range(2.0, 6.0);
		Reaction.Away = FMath::Max(Random.Range(4000.0, 8000.0), Distance + 2000.0);
		break;
	case EDreamCityStimulusReaction::Gawk:
	{
		// To the walkway 6 to 15 m off the incident on their side of it, there to stand looking on.
		Reaction.Until = Now + 60.0;
		const FVector Here = Sim->LocationOf(Person.Place);
		const FVector2D Out = FVector2D(Here - Stimulus.Origin).GetSafeNormal();
		Reaction.Ring = Stimulus.Origin + FVector((Out.IsNearlyZero() ? FVector2D(1.0, 0.0) : Out) * Random.Range(GawkNear, GawkFar), 0.0);
		// Their way there found as the step's turn comes (TendReactions).
		Reaction.bRouted = false;
		break;
	}
	case EDreamCityStimulusReaction::Call:
		Reaction.Stage = Distance < CallNear ? 0 : 1;
		Reaction.Away = Random.Range(CallNear, 2.0 * CallNear);
		Reaction.Until = Now + (Reaction.Stage == 0 ? 30.0 : Random.Range(10.0, 30.0));
		break;
	case EDreamCityStimulusReaction::Hurry:
		Reaction.Until = Now + 30.0;
		break;
	default:
		break;
	}
	// Running or cowering: spread on to those about them, a moment after, as far as the stimulus spreads.
	if ((Reaction.Kind == EDreamCityStimulusReaction::Run || Reaction.Kind == EDreamCityStimulusReaction::Cower) && Stimulus.Hop < DreamCity::Stimuli::HopsOf(Stimulus.Spread))
	{
		Reaction.SpreadAt = Now + Random.Range(0.3, 0.8);
	}
	ApplyOrders(Handle, Number);

	// Told, near the players.
	for (const FNear& Each : Near)
	{
		if (Each.Number == Number && Each.Actor.IsValid())
		{
			FDreamCityAgentEvent Event;
			Event.Tag = DreamCity::Tags::PersonReacted;
			Event.Actor = Each.Actor;
			Event.Location = Stimulus.Origin;
			FDreamCityStimulusEvent Said;
			Said.Stimulus = Stimulus;
			Said.Tier = Reaction.Tier;
			Said.Reaction = Reaction.Kind;
			Said.Distance = float(Distance);
			Event.Payload = FInstancedStruct::Make(Said);
			Agents->Tell(MoveTemp(Event));
			break;
		}
	}
}

void UDreamCityCrowdComponent::TendReactions()
{
	using namespace DreamCityCrowdReactionsPrivate;
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this);
	if (!Sim || !Agents)
	{
		return;
	}
	DREAMCITY_SCOPE(STAT_DreamCityReactions);
	const double Began = FPlatformTime::Seconds();
	ON_SCOPE_EXIT { ReactionsTime += FPlatformTime::Seconds() - Began; };
	// What their behaviours ordered of those gone, let go of now and then.
	if (++ReactionSteps % 600 == 0 && (!BehaviourOrders.IsEmpty() || !TurnsKept.IsEmpty()))
	{
		TSet<uint32> Here;
		Sim->GetPeople().ForEach([&Here](const int32, const FDreamCityPerson& Person) { Here.Add(Person.Number); });
		for (auto It = BehaviourOrders.CreateIterator(); It; ++It)
		{
			if (!Here.Contains(It.Key()))
			{
				It.RemoveCurrent();
			}
		}
		for (auto It = TurnsKept.CreateIterator(); It; ++It)
		{
			if (!Here.Contains(It.Key()))
			{
				It.RemoveCurrent();
			}
		}
	}
	// The stimuli as they are now, kept aside: what this step spreads or reports is taken in by the world's agents as it next
	// looks, which may move them in memory -- not under this step's feet.
	const int32 Revision = Agents->GetStimuliRevision();
	// Of them, those the profile has them take (Life.md, Profiles): none while it, or the world, has them off -- and what came
	// meanwhile, never after.
	const TConstArrayView<FDreamCityStimulus> All = Agents->GetStimuli();
	const bool bTakes = TakesStimuli();
	TArray<FDreamCityStimulus> Stimuli;
	TSet<int32> StillOut;
	for (const FDreamCityStimulus& Each : All)
	{
		StillOut.Add(Each.Incident);
		if (!bTakes)
		{
			Untaken.Add(Each.Incident);
		}
		else if (!Untaken.Contains(Each.Incident) && DreamCityProfileTakes(ProfileNow, Each))
		{
			Stimuli.Add(Each);
		}
	}
	for (auto It = Untaken.CreateIterator(); It; ++It)
	{
		if (!StillOut.Contains(*It))
		{
			It.RemoveCurrent();
		}
	}
	if (Stimuli.IsEmpty() && Reactions.IsEmpty() && GawkersSaid == 0)
	{
		return;
	}
	const double Now = Sim->GetTime();
	const double AgentsNow = Agents->GetClock().Time;
	const TDreamCityAgentPool<FDreamCityPerson>& Crowd = Sim->GetPeople();
	// Off: whoever reacts ends it now, back to their way.
	if (!bTakes && !Reactions.IsEmpty())
	{
		TArray<TPair<FDreamCityAgentHandle, uint32>> Reacting;
		Crowd.ForEach([&](const int32 Slot, const FDreamCityPerson& Person)
		{
			const FReaction* Reaction = Reactions.Find(Person.Number);
			if (Reaction && Reaction->Kind != EDreamCityStimulusReaction::None)
			{
				Reacting.Emplace(Crowd.HandleOf(Slot), Person.Number);
			}
		});
		for (const TPair<FDreamCityAgentHandle, uint32>& Each : Reacting)
		{
			EndReaction(Each.Key, Each.Value);
		}
	}

	// Those reacting: on with what they do, on to its next part, or done; those gone, and those cooled, forgotten.
	TSet<uint32> Present;
	TArray<TPair<FDreamCityAgentHandle, uint32>> Ending;
	TArray<TPair<FDreamCityAgentHandle, uint32>> Changed;
	TArray<TPair<FDreamCityStimulus, FVector>> Spreading;
	TArray<TPair<FDreamCityAgentHandle, uint32>> Unrouted;
	if (!Reactions.IsEmpty())
	{
		Crowd.ForEach([&](const int32 Slot, const FDreamCityPerson& Person)
		{
			FReaction* Reaction = Reactions.Find(Person.Number);
			if (!Reaction)
			{
				return;
			}
			Present.Add(Person.Number);
			if (Reaction->Kind == EDreamCityStimulusReaction::None)
			{
				return;
			}
			const FDreamCityAgentHandle Handle = Crowd.HandleOf(Slot);
			const FVector Here = Sim->LocationOf(Person.Place);
			if (Reaction->SpreadAt >= 0.0 && Now >= Reaction->SpreadAt)
			{
				Reaction->SpreadAt = -1.0;
				FDreamCityStimulus From;
				From.Incident = Reaction->Incident;
				From.Origin = Reaction->Origin;
				From.Hop = Reaction->Hop;
				From.Spread = Reaction->Spread;
				Spreading.Emplace(From, Here);
				// What they spread is as strong as they felt it, less.
				Spreading.Last().Key.Strength = Reaction->Felt * DreamCity::Stimuli::HopStrength;
			}
			const double From = FVector::Dist2D(Here, Reaction->Origin);
			switch (Reaction->Kind)
			{
			case EDreamCityStimulusReaction::Run:
			{
				// Onto a walkway towards it -- off a road crossed away from its crossings, where the crossing had them come down,
				// or at a corner with no way on away from it: back the way they came.
				const int32 Was = Reaction->OnEdge;
				Reaction->OnEdge = Person.Place.Edge;
				if (From >= Reaction->Away || Now >= Reaction->Until)
				{
					Ending.Emplace(Handle, Person.Number);
				}
				else if (Was != INDEX_NONE && Was != Person.Place.Edge && DreamCityCrowdReactionsPrivate::WalksTowards(*Sim, Person, Reaction->Origin))
				{
					Reaction->TurnBack = ++TurnBacks == 0 ? ++TurnBacks : TurnBacks;
					Changed.Emplace(Handle, Person.Number);
				}
				break;
			}
			case EDreamCityStimulusReaction::Cower:
				if (Reaction->Stage == 0 && Now >= Reaction->Until)
				{
					Reaction->Stage = 1;
					Reaction->Until = Now + 40.0;
					Changed.Emplace(Handle, Person.Number);
				}
				else if (Reaction->Stage == 1 && (From >= Reaction->Away || Now >= Reaction->Until))
				{
					Ending.Emplace(Handle, Person.Number);
				}
				break;
			case EDreamCityStimulusReaction::Gawk:
				if (!Reaction->bRouted)
				{
					Unrouted.Emplace(Handle, Person.Number);
				}
				else if (Reaction->Stage == 0 && (Person.bArrived || Person.GoalEdge == INDEX_NONE))
				{
					// Come to look on: there for a while, no longer than what they look at lasts.
					const FDreamCityStimulus* Of = Stimuli.FindByPredicate([Reaction](const FDreamCityStimulus& Each) { return Each.Incident == Reaction->Incident; });
					FDreamCityRandom Random(SeedOf(TripSeed, Gawking, uint32(Reaction->Incident), Person.Number));
					Reaction->Stage = 1;
					Reaction->Until = Now + FMath::Min(Random.Range(20.0, 60.0), Of ? FMath::Max(Of->Until - AgentsNow, 0.0) : 0.0);
					Changed.Emplace(Handle, Person.Number);
				}
				else if (Now >= Reaction->Until)
				{
					Ending.Emplace(Handle, Person.Number);
				}
				break;
			case EDreamCityStimulusReaction::Call:
				if (Reaction->Stage == 0 && (From >= Reaction->Away || Now >= Reaction->Until))
				{
					FDreamCityRandom Random(SeedOf(TripSeed, Calling, uint32(Reaction->Incident), Person.Number));
					Reaction->Stage = 1;
					Reaction->Until = Now + Random.Range(10.0, 30.0);
					Changed.Emplace(Handle, Person.Number);
				}
				else if (Reaction->Stage == 1 && Now >= Reaction->Until)
				{
					Ending.Emplace(Handle, Person.Number);
				}
				break;
			default:
				if (Now >= Reaction->Until)
				{
					Ending.Emplace(Handle, Person.Number);
				}
				break;
			}
		});
		for (auto It = Reactions.CreateIterator(); It; ++It)
		{
			if (!Present.Contains(It.Key()) || (It.Value().Kind == EDreamCityStimulusReaction::None && Now >= It.Value().CoolUntil))
			{
				It.RemoveCurrent();
			}
		}
		// Those going to look on, their ways there: as many as GawkRoutesPerStep, in the crowd's order. None to be found, they
		// only look.
		for (int32 Index = 0; Index < FMath::Min(Unrouted.Num(), GawkRoutesPerStep); ++Index)
		{
			FReaction& Reaction = Reactions[Unrouted[Index].Value];
			Reaction.bRouted = true;
			int32 Edge = INDEX_NONE;
			double Along = 0.0;
			if (!FDreamCityPlaces::FindWalk(Sim->GetWalks(), Reaction.Ring, 1000.0, Edge, Along) || !Sim->SetGoal(Unrouted[Index].Key, Edge, Along))
			{
				FDreamCityRandom Random(SeedOf(TripSeed, Gawking, uint32(Reaction.Incident), Unrouted[Index].Value, 1));
				Reaction.Kind = EDreamCityStimulusReaction::Look;
				Reaction.Until = Now + Random.Range(1.0, 3.0);
				Changed.Add(Unrouted[Index]);
			}
		}
		for (const TPair<FDreamCityAgentHandle, uint32>& Each : Changed)
		{
			ApplyOrders(Each.Key, Each.Value);
		}
		for (const TPair<FDreamCityAgentHandle, uint32>& Each : Ending)
		{
			EndReaction(Each.Key, Each.Value);
		}
		for (const TPair<FDreamCityStimulus, FVector>& Each : Spreading)
		{
			Agents->SpreadStimulus(Each.Key, Each.Value, Each.Key.Strength);
		}
	}
	// Those feeling a stimulus: by the cells of the crowd round it, the nearest first, as many a step as ReactionsPerStep -- as
	// the stimuli change, while some were left over, else every half a second, for those come into their reach.
	const bool bLook = !Stimuli.IsEmpty() && (Revision != FeltRevision || bFeltLeft || ReactionSteps % 5 == 0);
	if (bLook)
	{
		FeltRevision = Revision;
		bFeltLeft = false;
		// Of each stimulus, those about it as the crowd's own cells have them, and those at a point, which the cells do not
		// hold -- each where they are now.
		TArray<int32> About;
		TArray<int32> AtSpots;
		Crowd.ForEach([&AtSpots](const int32 Slot, const FDreamCityPerson& Person)
		{
			if (!Person.bExternal && Person.AtSpot.Stage != EDreamCityAtSpot::None)
			{
				AtSpots.Add(Slot);
			}
		});
		TMap<int32, FVector> Where;
		TMap<uint32, uint32> Looked;
		const bool bAll = ReactionSteps % 5 == 0;
		int32 Budget = ReactionsPerStep;
		for (const FDreamCityStimulus& Stimulus : Stimuli)
		{
			if (Budget <= 0)
			{
				bFeltLeft = true;
				break;
			}
			TArray<TPair<double, int32>> Feeling;
			Sim->PeopleAbout(Stimulus.Location, Stimulus.Radius, About);
			About.Append(AtSpots);
			// Who took its incident already, not again: no need to know where they are. Nor anyone out of the active areas
			// (Agents.md, Active areas): they take none.
			About.RemoveAll([&](const int32 Slot)
			{
				const FReaction* Was = Reactions.Find(Crowd[Slot].Number);
				return Crowd[Slot].Every > 1 || (Was && Was->Incident == Stimulus.Incident);
			});
			// The same as it was, with the same about it: nothing to look at again, but every half a second.
			const uint32 Key = HashCombineFast(GetTypeHash(Stimulus.Tag), HashCombineFast(uint32(Stimulus.Incident), uint32(Stimulus.Hop)));
			uint32 Seen = HashCombineFast(GetTypeHash(Stimulus.Location), HashCombineFast(GetTypeHash(Stimulus.Radius), GetTypeHash(Stimulus.Strength)));
			for (const int32 Slot : About)
			{
				Seen = HashCombineFast(Seen, Crowd[Slot].Number);
			}
			if (const uint32* Was = LookedAt.Find(Key); Was && *Was == Seen && !bAll)
			{
				Looked.Add(Key, Seen);
				continue;
			}
			for (const int32 Slot : About)
			{
				const FVector* Known = Where.Find(Slot);
				const FVector Here = Known ? *Known : Where.Add(Slot, Sim->LocationOf(Crowd[Slot].Place));
				const double Distance = FVector::Dist(Here, Stimulus.Location);
				if (Distance < Stimulus.Radius)
				{
					Feeling.Emplace(Distance, Slot);
				}
			}
			Feeling.Sort([&Crowd](const TPair<double, int32>& A, const TPair<double, int32>& B)
			{
				return A.Key < B.Key || (A.Key == B.Key && Crowd[A.Value].Number < Crowd[B.Value].Number);
			});
			for (const TPair<double, int32>& Each : Feeling)
			{
				if (Budget <= 0)
				{
					bFeltLeft = true;
					break;
				}
				const FDreamCityPerson& Person = Crowd[Each.Value];
				const float Felt = DreamCity::Stimuli::FeltAt(Stimulus, Where[Each.Value]);
				const EDreamCityReactionTier Tier = DreamCity::Stimuli::TierOf(Felt);
				if (Tier == EDreamCityReactionTier::None)
				{
					continue;
				}
				// Once an incident; while reacting, or cooling after, only to a stronger one.
				if (const FReaction* Was = Reactions.Find(Person.Number))
				{
					if (Was->Incident == Stimulus.Incident || ((Was->Kind != EDreamCityStimulusReaction::None || Now < Was->CoolUntil) && Tier <= Was->Tier))
					{
						continue;
					}
				}
				React(Crowd.HandleOf(Each.Value), Person, Stimulus, Felt, FVector::Dist2D(Where[Each.Value], Stimulus.Origin));
				--Budget;
			}
			// Looked at all through: as it was, for the next look.
			if (!bFeltLeft)
			{
				Looked.Add(Key, Seen);
			}
		}
		LookedAt = MoveTemp(Looked);
	}

	// Enough looking on at an incident: it draws the curious about it.
	TMap<int32, TPair<FVector, int32>> Gathered;
	for (const TPair<uint32, FReaction>& Each : Reactions)
	{
		if (Each.Value.Kind == EDreamCityStimulusReaction::Gawk)
		{
			TPair<FVector, int32>& Count = Gathered.FindOrAdd(Each.Value.Incident, { Each.Value.Origin, 0 });
			++Count.Value;
		}
	}
	for (const TPair<int32, TPair<FVector, int32>>& Each : Gathered)
	{
		double& Said = GatheringSaid.FindOrAdd(Each.Key, -GatheringEvery);
		if (Each.Value.Value >= GatheringFrom && Now - Said >= GatheringEvery)
		{
			Said = Now;
			Agents->ReportStimulus(DreamCity::Tags::StimulusGathering, Each.Value.Key);
		}
	}
	for (auto It = GatheringSaid.CreateIterator(); It; ++It)
	{
		if (!Gathered.Contains(It.Key()))
		{
			It.RemoveCurrent();
		}
	}

	// Those standing looking on in the way, as their ring changes: vehicles stop short of them, people step round.
	TArray<uint32> Standing;
	for (const TPair<uint32, FReaction>& Each : Reactions)
	{
		if (Each.Value.Kind == EDreamCityStimulusReaction::Gawk && Each.Value.Stage == 1)
		{
			Standing.Add(Each.Key);
		}
	}
	Standing.Sort();
	uint32 Said = Standing.Num();
	for (const uint32 Number : Standing)
	{
		Said = HashCombineFast(Said, Number);
	}
	if (Said != GawkersSaid)
	{
		GawkersSaid = Said;
		TArray<FDreamCityBlocker> Ring;
		const TSet<uint32> Ones(Standing);
		Crowd.ForEach([&](const int32, const FDreamCityPerson& Person)
		{
			if (Ones.Contains(Person.Number))
			{
				FDreamCityBlocker& Blocker = Ring.AddDefaulted_GetRef();
				Blocker.Where = FTransform(Sim->LocationOf(Person.Place) + FVector(0.0, 0.0, 90.0));
				Blocker.HalfSize = FVector(35.0, 35.0, 90.0);
			}
		});
		Agents->SetBlockers(this, MoveTemp(Ring));
	}
}
