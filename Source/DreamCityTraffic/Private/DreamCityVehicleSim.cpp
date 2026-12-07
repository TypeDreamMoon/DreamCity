// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityVehicleSim.h"

#include "Algo/AnyOf.h"
#include "Async/ParallelFor.h"
#include "DreamCityCrossings.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityVehicleLook.h"

namespace DreamCityVehicleSimPrivate
{
	/** Over towards the kerb in a lane (Traffic.md, Pulling over): how fast a vehicle eases over, cm/s; how far over the lane's
	 *  edge it may go, cm -- the gutter; how much room beside one there has to be to pass it, cm, and how fast it is passed,
	 *  cm/s (15 km/h); and how far beyond its front another keeps that speed. */
	constexpr double SideRate = 100.0;
	constexpr double KerbOverhang = 40.0;

	/** A body pulling in to its place has a kerb to meet where the lane ends, not a gutter: how far short of its lane's edge it
	 *  keeps, cm; and going over towards it, how fast it eases over for how fast it goes -- at most so steep at the kerb (8 degrees), its front corner not
	 *  run up against the kerb's face -- and the least it eases over at, as at 1 m/s. */
	constexpr double BodyKerbClear = 10.0;
	constexpr double BodySideSlope = 0.14;
	constexpr double BodySideLeastSpeed = 100.0;

	/** How far one pulled over keeps from the cars parked beside its lane, cm. */
	constexpr double ParkedClearance = 15.0;
	constexpr double PassRoom = 30.0;
	constexpr double PassSpeed = 15.0 / 3.6 * 100.0;
	constexpr double PassClear = 300.0;

	/** Making way for one with the way (Traffic.md, Emergency): as far ahead of it, along its way, cm; how fast those beside
	 *  its way go then, cm/s (30 km/h); how near behind one pulled aside in its lane it stops, cm; how long one with the way
	 *  may stand still and still be made way for, s; how soon before one with the way comes to a junction those coming up to
	 *  it stop for it, s, and how soon it waits for what comes across; and how fast it goes through a red light, cm/s. */
	constexpr double YieldReach = 12000.0;
	constexpr double YieldSpeed = 30.0 / 3.6 * 100.0;
	constexpr double YieldStopNear = 3000.0;
	constexpr double YieldLasts = 10.0;
	constexpr double PriorityAhead = 6.0;
	constexpr double PriorityClear = 2.0;
	constexpr double PriorityThroughRed = 15.0 / 3.6 * 100.0;

	/** Going over the centre further than a vehicle's gutter, by a body pulled aside, one with the way looks this far ahead of its
	 *  front, cm, and as far again as both it and what comes the other way go in OncomingLook, s; what comes the other way is
	 *  heading against it within so much (about 60 degrees), and within so far up or down, cm. */
	constexpr double OncomingReach = 3000.0;
	constexpr double OncomingLook = 4.0;
	constexpr double OncomingFacing = -0.5;
	constexpr double OncomingHeight = 300.0;

	/** How fast one with the way is taken to come on at least, as people work out when it comes to their crossing, cm/s. */
	constexpr double PriorityComingSpeed = 300.0;

	/** Pulling over: from how far short of its place it eases over and signals, cm; how near and slow it has to be there to
	 *  stand, cm and cm/s. */
	constexpr double PullInReach = 3000.0;
	constexpr double PullThere = 60.0;
	constexpr double PullStill = 30.0;

	/** Pulling over, going by what holds it up: no nearer its place than this, nor to its lane's end, cm; and back over once
	 *  what is ahead there goes this fast, cm/s, or is as far on as its place or this, cm. */
	constexpr double PassFar = 5000.0;
	constexpr double PassBackSpeed = 300.0;
	constexpr double PassBackClear = 3000.0;

	/** Where nobody pulls over: within this of a place kept clear, cm; in this much of a lane before its stop line, cm; nor so
	 *  near its start a vehicle's back would stand in the junction behind. And the step a place to stop is looked for by, cm. */
	constexpr double StopClearOf = 300.0;
	constexpr double NoStopBeforeLine = 1000.0;
	constexpr double StopSearchStep = 50.0;

	/** How far off a place found may be once kept: a float's worth, and what adding up its way leaves, cm. */
	constexpr double StopRounding = 0.1;

	/** Whether one Length long with its front at Front would stand on a place kept clear, or in what nobody stops on: in
	 *  finding a place to stop and in driving up to it alike. */
	bool StandsOn(const double Front, const double Length, const double From, const double To)
	{
		return Front > From && Front - Length < To;
	}

	/** A limit for a track with none given: 50 km/h, in cm/s. */
	constexpr double DefaultLimit = 50.0 / 3.6 * 100.0;

	/** Dealt again (Redeal): how many may come a step, and how many steps on with none coming it gives up. */
	constexpr int32 RedealSpawnsPerStep = 16;
	constexpr int32 RedealPatience = 30;

	/** Viewers that moved less than this since the lanes round them were gathered keep them, cm. */
	constexpr double RegatherDistance = 2000.0;

	/** Slower than this is standing, cm/s. */
	constexpr double StandingSpeed = 10.0;

	/** Seconds a vehicle with a body, pulling over, stands still before it stands where its body is, however far off the side it
	 *  goes for: a body standing still goes over no further. As long as one let go of waits to be taken back (RejoinTime). */
	constexpr double BodyStandWait = 3.0;

	/** How far a body may be across from where the traffic draws it, cm, and still begin to move over: the way it eases along
	 *  starts from where it is drawn, so one already off that would start the change further off still. */
	constexpr double BodyChangeSlack = 60.0;

	/** How far ahead across of its body the traffic draws one with a body moving over, cm, at most: further, and the move waits
	 *  for its body. A body goes over only as it drives on; slow, it would be left behind -- and let go of -- by a move timed for
	 *  the traffic. */
	constexpr double BodyChangeLead = 80.0;

	/** Room spare past the room to pass, cm, that lets one with the way go by one with a body, or as one: each body a half of
	 *  it over from where it goes for, at most. With less, the bodies never have the room to pass between them. */
	constexpr double BodySpareLeast = 5.0;

	/** How much further over the centre, cm, one with the way goes to get by one pulled aside where its lane is too narrow for
	 *  it to otherwise -- a narrow street, cars parked along it -- nothing coming the other way there. */
	constexpr double OverCentreMost = 120.0;

	/** How far over its lane's centre towards the middle of the road a vehicle this wide goes, cm: into the gutter a little,
	 *  as at the kerb -- whatever is parked along the kerb, on the other side. */
	double CentreRoom(const FDreamCityTrack& Lane, const double Width)
	{
		return Lane.IsLane() ? FMath::Max(Lane.Width * 0.5 - Width * 0.5 + KerbOverhang, 0.0) : 0.0;
	}

	/** Slower than this, cm/s, one close behind a vehicle waiting to go back into its lane is waiting on it: it goes ahead. */
	constexpr double CreepingSpeed = 150.0;

	/** How near its stop line a vehicle stands to have stopped at it, cm. */
	constexpr double StopReach = 400.0;

	/** Whether two ways through a junction cross in plan. */
	bool Cross(const TConstArrayView<FVector> A, const TConstArrayView<FVector> B)
	{
		for (int32 I = 0; I + 1 < A.Num(); ++I)
		{
			for (int32 J = 0; J + 1 < B.Num(); ++J)
			{
				FVector Hit;
				if (FMath::SegmentIntersection2D(FVector(A[I].X, A[I].Y, 0.0), FVector(A[I + 1].X, A[I + 1].Y, 0.0), FVector(B[J].X, B[J].Y, 0.0), FVector(B[J + 1].X, B[J + 1].Y, 0.0), Hit))
				{
					return true;
				}
			}
		}
		return false;
	}

	/** How far along B it is first crossed by A in plan, cm; B's length where A does not cross it. */
	double CrossedAlong(const TConstArrayView<FVector> A, const TConstArrayView<FVector> B)
	{
		double Along = 0.0;
		for (int32 J = 0; J + 1 < B.Num(); ++J)
		{
			const FVector From(B[J].X, B[J].Y, 0.0);
			const FVector To(B[J + 1].X, B[J + 1].Y, 0.0);
			double Nearest = TNumericLimits<double>::Max();
			for (int32 I = 0; I + 1 < A.Num(); ++I)
			{
				FVector Hit;
				if (FMath::SegmentIntersection2D(FVector(A[I].X, A[I].Y, 0.0), FVector(A[I + 1].X, A[I + 1].Y, 0.0), From, To, Hit))
				{
					Nearest = FMath::Min(Nearest, FVector::Dist(From, Hit));
				}
			}
			if (Nearest < TNumericLimits<double>::Max())
			{
				return Along + Nearest;
			}
			Along += FVector::Dist(B[J], B[J + 1]);
		}
		return Along;
	}

	/** One with the way minds those across its way this far either side of where they cross it, cm; and one stood there slower
	 *  than this, short of it, is not coming on into it, cm/s. */
	constexpr double PriorityCrossReach = 250.0;
	constexpr double PriorityStoodSpeed = 100.0;

	/** At a junction no lights run: one in it standing short of where it crosses a way this long is held there by a jam, s; and
	 *  one standing at its line this long, its turn come, goes nowhere for something else, s. */
	constexpr double JammedAfter = 3.0;
	constexpr double StoodAtLineMost = 8.0;

	/** What a vehicle never closes to behind another, whatever its speed: no two ever touch, cm. */
	constexpr double Contact = 30.0;

	/** How far ahead along its way a vehicle told to stop at its goal minds it, cm; and how near the end of its lane one whose
	 *  way moves over may still move over, cm. */
	constexpr double GoalLookahead = 20000.0;
	constexpr double MustChangeBeforeEnd = 600.0;

	/** How far ahead in time the speed a body is told to go is, s. */
	constexpr double CommandAhead = 1.0;

	/** A place to keep clear: what is ahead past it slower than this is taken to stand where it would, braking, for one waiting
	 *  short of it, cm/s; one waits this far short of it, cm; and the place that begins where a track does begins no further
	 *  along it than this, cm. */
	constexpr double KeepClearSpeed = 500.0;
	constexpr double KeepClearShort = 100.0;
	constexpr double KeepClearAtStart = 100.0;

	/** Brake lights: on slowing harder than BrakeOnSlowing, or going slower than BrakeStillSpeed; off again once slowing less
	 *  than BrakeOffSlowing, faster than that, and on BrakeHeldFor at least. cm/s², cm/s and s. */
	constexpr double BrakeOnSlowing = 80.0;
	constexpr double BrakeOffSlowing = 30.0;
	constexpr double BrakeStillSpeed = 30.0;
	constexpr double BrakeHeldFor = 0.4;

	/** Turn signals: on from SignalAhead before the stop line of the lane it turns at the end of, or SignalSeconds at the
	 *  speed it goes, whichever is further; off again SignalAfter into the lane after, cm and s. */
	constexpr double SignalAhead = 3500.0;
	constexpr double SignalSeconds = 3.0;
	constexpr double SignalAfter = 300.0;

	/** How much more often traffic goes on straight than it turns, and how rarely it turns back. */
	double Tendency(const EDreamCityTurn Turn)
	{
		switch (Turn)
		{
		case EDreamCityTurn::Straight:
			return 4.0;
		case EDreamCityTurn::UTurn:
			return 0.02;
		default:
			return 1.0;
		}
	}
}

FDreamCityVehicleSim::FDreamCityVehicleSim(TSharedRef<const FDreamCityLaneGraph> InGraph, TArray<double> InSpeedLimits, TArray<FDreamCityVehicleKind> InKinds,
	const FDreamCityTrafficSettings& InSettings, const uint64 Seed, TArray<bool> InControlled, TArray<FDreamCityLaneRule> InLaneRules,
	TMap<int32, EDreamCityControl> InNodeControls)
	: Graph(MoveTemp(InGraph))
	, SpeedLimits(MoveTemp(InSpeedLimits))
	, Kinds(MoveTemp(InKinds))
	, Settings(InSettings)
	, Random(DreamCity::SeedFor(Seed, TEXT("traffic")))
	, SeedRoot(Seed)
	, Policy(MakeShared<FDreamCityTrafficPolicy>())
{
	using namespace DreamCityVehicleSimPrivate;
	const TArray<FDreamCityTrack>& Tracks = Graph->GetTracks();
	if (Kinds.IsEmpty())
	{
		Kinds.AddDefaulted();
	}
	SpeedLimits.SetNum(Tracks.Num());
	for (int32 Track = 0; Track < Tracks.Num(); ++Track)
	{
		double& Limit = SpeedLimits[Track];
		if (Limit <= 0.0)
		{
			Limit = DefaultLimit;
		}
		if (!Tracks[Track].IsLane() && Tracks[Track].Turn != EDreamCityTurn::Straight)
		{
			Limit = FMath::Min(Limit, Tracks[Track].Turn == EDreamCityTurn::UTurn ? Settings.UTurnSpeed : Settings.TurnSpeed);
			// And no faster than its tightest bend allows: the radius through each three points in a row.
			const TArray<FVector>& Points = Tracks[Track].Points;
			double Tightest = TNumericLimits<double>::Max();
			for (int32 Index = 1; Index + 1 < Points.Num(); ++Index)
			{
				const FVector2D A(Points[Index - 1]);
				const FVector2D B(Points[Index]);
				const FVector2D C(Points[Index + 1]);
				const double Twice = FMath::Abs(FVector2D::CrossProduct(B - A, C - A));
				if (Twice > UE_KINDA_SMALL_NUMBER)
				{
					Tightest = FMath::Min(Tightest, FVector2D::Distance(A, B) * FVector2D::Distance(B, C) * FVector2D::Distance(C, A) / (2.0 * Twice));
				}
			}
			if (Tightest < TNumericLimits<double>::Max() && Settings.TurnLateral > 0.0)
			{
				Limit = FMath::Min(Limit, FMath::Sqrt(Settings.TurnLateral * Tightest));
			}
		}
	}

	// A freeway's lanes: a movement onto one from a lane that is not gives way, and no junction one runs through has lights.
	InControlled.SetNumZeroed(Graph->NumLanes());
	InLaneRules.SetNum(Graph->NumLanes());
	Yields.Init(false, Tracks.Num());
	TArray<FDreamCitySignalMovement> Movements;
	for (int32 Track = Graph->NumLanes(); Track < Tracks.Num(); ++Track)
	{
		const TConstArrayView<int32> From = Graph->PreviousOf(Track);
		const TConstArrayView<int32> To = Graph->NextOf(Track);
		const bool bFromControlled = !From.IsEmpty() && InControlled[From[0]];
		const bool bToControlled = !To.IsEmpty() && InControlled[To[0]];
		Yields[Track] = bToControlled && !bFromControlled;
		if (!From.IsEmpty())
		{
			const FDreamCityLaneRule& Rule = InLaneRules[From[0]];
			Movements.Add({ Tracks[Track].Node, Tracks[From[0]].FromNode, bFromControlled || bToControlled, Rule.Control, Rule.Rank, Rule.bRing });
		}
	}

	// The junctions with lights, as the bake that dressed their corners found them: each road in by the junction it comes
	// from, in order; and how each road comes into the others.
	const FDreamCityJunctionRules Rules = DreamCity::JunctionRules(Movements, InNodeControls);
	Legs = Rules.Signalled;
	Approach.Init(0, Tracks.Num());
	TurnsAcross.Init(false, Tracks.Num());
	Conflicts.SetNum(Tracks.Num());
	ConflictsAt.SetNum(Tracks.Num());
	TMap<int32, TArray<int32>> RuledAt;
	for (int32 Track = Graph->NumLanes(); Track < Tracks.Num(); ++Track)
	{
		const TConstArrayView<int32> From = Graph->PreviousOf(Track);
		const FDreamCityTrack& Movement = Tracks[Track];
		if (From.IsEmpty() || !Rules.Approaches.Contains(Movement.Node))
		{
			continue;
		}
		Approach[Track] = 1 + static_cast<uint8>(Rules.ApproachOf(Movement.Node, Tracks[From[0]].FromNode));
		TurnsAcross[Track] = Movement.Turn == EDreamCityTurn::UTurn || Movement.Turn == (Settings.bKeepRight ? EDreamCityTurn::Left : EDreamCityTurn::Right);
		RuledAt.FindOrAdd(Movement.Node).Add(Track);
	}
	// Two movements of a junction from different roads conflict where their ways cross, or end on one lane: of the junctions no
	// lights run, for who gives way; of every junction, lights or not, for whoever comes to it with the way (Traffic.md,
	// Emergency).
	TMap<int32, TArray<int32>> AllAt;
	for (int32 Track = Graph->NumLanes(); Track < Tracks.Num(); ++Track)
	{
		if (!Graph->PreviousOf(Track).IsEmpty())
		{
			AllAt.FindOrAdd(Tracks[Track].Node).Add(Track);
		}
	}
	Crossings.SetNum(Tracks.Num());
	CrossingsAt.SetNum(Tracks.Num());
	for (const TPair<int32, TArray<int32>>& Junction : AllAt)
	{
		const bool bRuled = RuledAt.Contains(Junction.Key);
		for (const int32 A : Junction.Value)
		{
			for (const int32 B : Junction.Value)
			{
				if (A == B || Tracks[Graph->PreviousOf(A)[0]].FromNode == Tracks[Graph->PreviousOf(B)[0]].FromNode)
				{
					continue;
				}
				const TConstArrayView<int32> OntoA = Graph->NextOf(A);
				const TConstArrayView<int32> OntoB = Graph->NextOf(B);
				if ((!OntoA.IsEmpty() && !OntoB.IsEmpty() && OntoA[0] == OntoB[0]) || Cross(Tracks[A].Points, Tracks[B].Points))
				{
					Crossings[A].Add(B);
					CrossingsAt[A].Add(CrossedAlong(Tracks[A].Points, Tracks[B].Points));
					if (bRuled && Approach[A] != 0 && Approach[B] != 0)
					{
						Conflicts[A].Add(B);
						ConflictsAt[A].Add(CrossingsAt[A].Last());
					}
				}
			}
		}
	}
	LegOf.Init(INDEX_NONE, Tracks.Num());
	for (const TPair<int32, TArray<int32>>& Junction : Legs)
	{
		// Each junction starts its cycle somewhere of its own, drawn from the city's seed and the junction: not every light in
		// the city turns at once.
		FDreamCityRandom Offset(DreamCity::SeedFor(Seed, *FString::Printf(TEXT("signal/%d"), Junction.Key)));
		const double Cycle = Junction.Value.Num() * (Settings.Green + Settings.Yellow + Settings.AllRed);
		Offsets.Add(Junction.Key, Offset.Fraction() * Cycle);
	}
	for (int32 Track = Graph->NumLanes(); Track < Tracks.Num(); ++Track)
	{
		const TConstArrayView<int32> From = Graph->PreviousOf(Track);
		if (const TArray<int32>* Roads = From.IsEmpty() ? nullptr : Legs.Find(Tracks[Track].Node))
		{
			LegOf[Track] = Roads->IndexOfByKey(Tracks[From[0]].FromNode);
		}
	}
}

void FDreamCityVehicleSim::SetSettings(const FDreamCityTrafficSettings& InSettings)
{
	const FDreamCityTrafficSettings Before = Settings;
	Settings = InSettings;
	// What the junctions' cycles and limits were laid out with.
	Settings.Green = Before.Green;
	Settings.Yellow = Before.Yellow;
	Settings.AllRed = Before.AllRed;
	Settings.TurnSpeed = Before.TurnSpeed;
	Settings.UTurnSpeed = Before.UTurnSpeed;
	Settings.bKeepRight = Before.bKeepRight;
}

EDreamCitySignal FDreamCityVehicleSim::LegLightAt(const int32 Node, const int32 Leg, const double At, double* OutFor) const
{
	const int32 Roads = Legs.FindChecked(Node).Num();
	const double Turn = Settings.Green + Settings.Yellow + Settings.AllRed;
	const double Cycle = Roads * Turn;
	const double Into = FMath::Fmod(At + Offsets.FindChecked(Node), Cycle);
	const int32 Open = FMath::Min(FMath::FloorToInt32(Into / Turn), Roads - 1);
	const double Within = Into - Open * Turn;
	EDreamCitySignal Signal = EDreamCitySignal::Red;
	double For = 0.0;
	if (Open == Leg && Within < Settings.Green)
	{
		Signal = EDreamCitySignal::Green;
		For = Settings.Green - Within;
	}
	else if (Open == Leg && Within < Settings.Green + Settings.Yellow)
	{
		Signal = EDreamCitySignal::Yellow;
		For = Settings.Green + Settings.Yellow - Within;
	}
	else
	{
		// Red until the road's turn comes round again.
		For = FMath::Fmod(Leg * Turn - Into + 2.0 * Cycle, Cycle);
		if (For <= 0.0)
		{
			For = Cycle;
		}
	}
	if (OutFor)
	{
		*OutFor = For;
	}
	return Signal;
}

EDreamCitySignal FDreamCityVehicleSim::SignalAt(const int32 MovementTrack, const double At) const
{
	if (!LegOf.IsValidIndex(MovementTrack) || LegOf[MovementTrack] == INDEX_NONE)
	{
		return EDreamCitySignal::None;
	}
	return LegLightAt(Graph->GetTrack(MovementTrack).Node, LegOf[MovementTrack], At, nullptr);
}

bool FDreamCityVehicleSim::LightOf(const int32 Node, const int32 Road, EDreamCitySignal& OutSignal, double& OutFor) const
{
	const TArray<int32>* Roads = Legs.Find(Node);
	const int32 Leg = Roads ? Roads->IndexOfByKey(Road) : INDEX_NONE;
	if (Leg == INDEX_NONE)
	{
		return false;
	}
	OutSignal = LegLightAt(Node, Leg, Time, &OutFor);
	return true;
}

EDreamCitySignal FDreamCityVehicleSim::SignalOf(const int32 MovementTrack) const
{
	return SignalAt(MovementTrack, Time);
}

FDreamCityAgentHandle FDreamCityVehicleSim::Add(const int32 Track, const double Distance, const double Speed, const int32 Kind)
{
	if (!Graph->GetTracks().IsValidIndex(Track))
	{
		return FDreamCityAgentHandle();
	}
	FDreamCityVehicle Vehicle;
	Vehicle.Kind = Kinds.IsValidIndex(Kind) ? Kind : 0;
	Vehicle.Place.Track = Track;
	Vehicle.Place.Distance = FMath::Clamp(Distance, 0.0, Graph->GetTrack(Track).Length);
	Vehicle.Previous = Vehicle.Place;
	Vehicle.Speed = FMath::Max(Speed, 0.0);
	Vehicle.Keenness = 1.0 + Random.Range(-Settings.SpeedSpread, Settings.SpeedSpread);
	Vehicle.Number = Made++;
	Vehicle.NextMovement = Graph->GetTrack(Track).IsLane() ? ChooseMovement(Track, Vehicle) : INDEX_NONE;
	// Its lamps from the first it is seen: a car put down standing shows its brake lights, one put down near its turn signals.
	Vehicle.BrakeSince = Time;
	LightLamps(Vehicle);
	return Vehicles.Add(MoveTemp(Vehicle));
}

FDreamCityAgentHandle FDreamCityVehicleSim::AddPulledOver(const int32 Track, const double Distance, const int32 Kind)
{
	if (!Graph->GetTracks().IsValidIndex(Track) || !Graph->GetTrack(Track).IsLane())
	{
		return FDreamCityAgentHandle();
	}
	const FDreamCityAgentHandle Handle = Add(Track, Distance, 0.0, Kind);
	if (FDreamCityVehicle* Vehicle = Vehicles.Find(Handle))
	{
		Vehicle->Side = MaxSide(*Vehicle);
		Vehicle->PreviousSide = Vehicle->Side;
		Vehicle->PullStage = EDreamCityPullStage::Merging;
		Vehicle->bMayMerge = false;
		LightLamps(*Vehicle);
	}
	return Handle;
}

double FDreamCityVehicleSim::MaxSideOf(const int32 Track, const int32 Kind) const
{
	using namespace DreamCityVehicleSimPrivate;
	const FDreamCityTrack* Lane = Graph->GetTracks().IsValidIndex(Track) ? &Graph->GetTrack(Track) : nullptr;
	if (!Lane || !Lane->IsLane() || !Kinds.IsValidIndex(Kind))
	{
		return 0.0;
	}
	// Into the gutter a little; beside a row of parking, no nearer the cars parked in it than ParkedClearance.
	double Most = Lane->Width * 0.5 - Kinds[Kind].Width * 0.5 + KerbOverhang;
	if (const double* Room = KerbRooms.Find(Track))
	{
		Most = FMath::Min(Most, *Room - Kinds[Kind].Width * 0.5 - ParkedClearance);
	}
	return FMath::Max(Most, 0.0);
}

bool FDreamCityVehicleSim::Remove(const FDreamCityAgentHandle& Vehicle)
{
	return Vehicles.Remove(Vehicle);
}

void FDreamCityVehicleSim::SetPolicy(TSharedPtr<IDreamCityTrafficPolicy> InPolicy)
{
	Policy = InPolicy ? InPolicy.ToSharedRef() : MakeShared<FDreamCityTrafficPolicy>();
}

int32 FDreamCityVehicleSim::ChooseMovement(const int32 Lane, const FDreamCityVehicle& Vehicle)
{
	using namespace DreamCityVehicleSimPrivate;
	const TConstArrayView<int32> All = Graph->NextOf(Lane);
	if (All.IsEmpty())
	{
		return INDEX_NONE;
	}
	// None closed, where any way on is open: every one closed, on as ever.
	TArray<int32, TInlineAllocator<8>> Open;
	if (!Closed.IsEmpty())
	{
		for (const int32 Movement : All)
		{
			if (!IsClosed(Movement))
			{
				Open.Add(Movement);
			}
		}
	}
	const TConstArrayView<int32> Options = Open.IsEmpty() ? All : TConstArrayView<int32>(Open);
	TArray<double, TInlineAllocator<8>> Weights;
	for (const int32 Movement : Options)
	{
		double Weight = Tendency(Graph->GetTrack(Movement).Turn);
		// A lane that goes on nowhere and does not leave the city is a trap: rarely taken.
		const TConstArrayView<int32> Onto = Graph->NextOf(Movement);
		if (!Onto.IsEmpty() && Graph->NextOf(Onto[0]).IsEmpty() && !Graph->GetTrack(Onto[0]).bLeaves)
		{
			Weight *= 0.05;
		}
		Weights.Add(Weight);
	}
	FDreamCityTurnChoice Choice;
	Choice.Vehicle = &Vehicle;
	Choice.Lane = Lane;
	Choice.Movements = Options;
	Choice.Weights = Weights;
	const int32 Chosen = Policy->ChooseTurn(*this, Choice, Random);
	return Options.IsValidIndex(Chosen) ? Options[Chosen] : Options[0];
}

bool FDreamCityVehicleSim::IsBeside(const int32 Lane, const int32 Other) const
{
	const TArray<FDreamCityTrack>& Tracks = Graph->GetTracks();
	return Tracks.IsValidIndex(Lane) && Other != INDEX_NONE && Tracks[Lane].IsLane() && (Tracks[Lane].Left == Other || Tracks[Lane].Right == Other);
}

int32 FDreamCityVehicleSim::ChooseNext(const int32 Lane, FDreamCityVehicle& Vehicle)
{
	if (Vehicle.GoalTrack != INDEX_NONE && !Vehicle.bArrived)
	{
		// On its way: the next track of it; or where it moves over to the lane beside first, for now as it chooses, should it
		// find no room to. A way that goes into what is closed, found again.
		if (Vehicle.Route.Num() >= 2 && Vehicle.Route[0] == Lane && !GoesIntoClosed(Vehicle.Route))
		{
			if (Graph->NextOf(Lane).Contains(Vehicle.Route[1]))
			{
				return Vehicle.Route[1];
			}
			if (IsBeside(Lane, Vehicle.Route[1]))
			{
				return ChooseMovement(Lane, Vehicle);
			}
		}
		if (Lane != Vehicle.GoalTrack)
		{
			Vehicle.Route = Graph->FindRoute(Lane, Vehicle.GoalTrack, GetClosed());
			if (Vehicle.Route.Num() >= 2 && Vehicle.Route[0] == Lane && Graph->NextOf(Lane).Contains(Vehicle.Route[1]))
			{
				return Vehicle.Route[1];
			}
			// No way there from here: nowhere in particular.
			Vehicle.GoalTrack = INDEX_NONE;
			Vehicle.Route.Reset();
		}
		else
		{
			// Come onto the lane it goes to.
			Vehicle.Route = { Lane };
		}
	}
	return ChooseMovement(Lane, Vehicle);
}

bool FDreamCityVehicleSim::SetGoal(const FDreamCityAgentHandle& Handle, const int32 Track, const double Distance)
{
	FDreamCityVehicle* Vehicle = Vehicles.Find(Handle);
	if (!Vehicle || !Graph->GetTracks().IsValidIndex(Track) || !Graph->GetTrack(Track).IsLane())
	{
		return false;
	}
	Vehicle->GoalTrack = Track;
	Vehicle->GoalDistance = FMath::Clamp(Distance, 0.0, Graph->GetTrack(Track).Length);
	Vehicle->Route.Reset();
	Vehicle->bArrived = false;
	const int32 On = Vehicle->Place.Track;
	if (Graph->GetTrack(On).IsLane())
	{
		if (On == Track && Vehicle->Place.Distance <= Vehicle->GoalDistance)
		{
			return true;
		}
		Vehicle->NextMovement = ChooseNext(On, *Vehicle);
		return Vehicle->GoalTrack != INDEX_NONE;
	}
	// Through a junction: on its way from the lane it comes onto.
	const TConstArrayView<int32> Onto = Graph->NextOf(On);
	TArray<int32> Way = Onto.IsEmpty() ? TArray<int32>() : Graph->FindRoute(Onto[0], Track, GetClosed());
	if (Way.IsEmpty())
	{
		Vehicle->GoalTrack = INDEX_NONE;
		return false;
	}
	Way.Insert(On, 0);
	Vehicle->Route = MoveTemp(Way);
	return true;
}

bool FDreamCityVehicleSim::SetWay(const FDreamCityAgentHandle& Handle, const TConstArrayView<int32> Tracks, const double Distance)
{
	FDreamCityVehicle* Vehicle = Vehicles.Find(Handle);
	if (!Vehicle || Tracks.IsEmpty() || !Graph->GetTracks().IsValidIndex(Tracks.Last()) || !Graph->GetTrack(Tracks.Last()).IsLane())
	{
		return false;
	}
	int32 From = INDEX_NONE;
	for (int32 Index = 0; Index < Tracks.Num() && From == INDEX_NONE; ++Index)
	{
		From = Tracks[Index] == Vehicle->Place.Track ? Index : INDEX_NONE;
	}
	if (From == INDEX_NONE)
	{
		return false;
	}
	Vehicle->GoalTrack = Tracks.Last();
	Vehicle->GoalDistance = FMath::Clamp(Distance, 0.0, Graph->GetTrack(Tracks.Last()).Length);
	Vehicle->Route = TArray<int32>(Tracks.RightChop(From));
	Vehicle->bArrived = false;
	if (Graph->GetTrack(Vehicle->Place.Track).IsLane())
	{
		Vehicle->NextMovement = ChooseNext(Vehicle->Place.Track, *Vehicle);
	}
	return true;
}

void FDreamCityVehicleSim::SetDensity(FDreamCityDensity InDensity)
{
	Density = MoveTemp(InDensity);
	GatheredAt.Reset();
}

bool FDreamCityVehicleSim::ClearGoal(const FDreamCityAgentHandle& Handle)
{
	FDreamCityVehicle* Vehicle = Vehicles.Find(Handle);
	if (!Vehicle)
	{
		return false;
	}
	const bool bHad = Vehicle->GoalTrack != INDEX_NONE;
	Vehicle->GoalTrack = INDEX_NONE;
	Vehicle->Route.Reset();
	Vehicle->bArrived = false;
	if (bHad && Graph->GetTrack(Vehicle->Place.Track).IsLane())
	{
		Vehicle->NextMovement = ChooseMovement(Vehicle->Place.Track, *Vehicle);
	}
	return true;
}

void FDreamCityVehicleSim::Sort()
{
	Order.Reset();
	Vehicles.ForEach([this](const int32 Slot, const FDreamCityVehicle&) { Order.Add(Slot); });
	Order.Sort([this](const int32 A, const int32 B)
	{
		const FDreamCityVehiclePlace& PA = Vehicles[A].Place;
		const FDreamCityVehiclePlace& PB = Vehicles[B].Place;
		if (PA.Track != PB.Track)
		{
			return PA.Track < PB.Track;
		}
		return PA.Distance != PB.Distance ? PA.Distance > PB.Distance : A < B;
	});
	Ranges.Reset();
	Position.SetNumUninitialized(Vehicles.Slots());
	for (int32 Index = 0; Index < Order.Num(); ++Index)
	{
		Position[Order[Index]] = Index;
		TPair<int32, int32>& Range = Ranges.FindOrAdd(Vehicles[Order[Index]].Place.Track, TPair<int32, int32>(Index, 0));
		++Range.Value;
	}

	// Vehicles moving over are still half in the lane they left, for the first half of it.
	Ghosts.Reset();
	Vehicles.ForEach([this](const int32, const FDreamCityVehicle& Vehicle)
	{
		const bool bBeside = Vehicle.ChangedFrom != INDEX_NONE
			&& (Graph->GetTrack(Vehicle.ChangedFrom).Left == Vehicle.Place.Track || Graph->GetTrack(Vehicle.ChangedFrom).Right == Vehicle.Place.Track);
		if (bBeside && Vehicle.ChangeLeft > Settings.LaneChangeTime * 0.5)
		{
			FDreamCityObstacle& Ghost = Ghosts.FindOrAdd(Vehicle.ChangedFrom).AddDefaulted_GetRef();
			Ghost.Track = Vehicle.ChangedFrom;
			Ghost.Distance = Vehicle.Place.Distance + Vehicle.ChangeDelta;
			Ghost.Length = Kinds[Vehicle.Kind].Length;
			Ghost.Speed = Vehicle.Speed;
		}
	});
	for (TPair<int32, TArray<FDreamCityObstacle>>& On : Ghosts)
	{
		On.Value.Sort([](const FDreamCityObstacle& A, const FDreamCityObstacle& B) { return A.Distance > B.Distance; });
	}
}

double FDreamCityVehicleSim::Along(const int32 Track, const FVector& Point) const
{
	const FDreamCityTrack& Data = Graph->GetTrack(Track);
	double Best = TNumericLimits<double>::Max();
	double At = 0.0;
	for (int32 Index = 0; Index + 1 < Data.Points.Num(); ++Index)
	{
		const FVector A = Data.Points[Index];
		const FVector AB = Data.Points[Index + 1] - A;
		const double T = AB.SizeSquared() > UE_DOUBLE_SMALL_NUMBER ? FMath::Clamp(FVector::DotProduct(Point - A, AB) / AB.SizeSquared(), 0.0, 1.0) : 0.0;
		const double Off = FVector::DistSquared(A + AB * T, Point);
		if (Off < Best)
		{
			Best = Off;
			At = FMath::Lerp(Data.Distances[Index], Data.Distances[Index + 1], T);
		}
	}
	return At;
}

FDreamCityVehicleSim::FAhead FDreamCityVehicleSim::AheadOn(const int32 Track, const double Here, const int32 Skip) const
{
	FAhead Best;
	const auto Consider = [&Best](const double Gap, const double Speed)
	{
		if (Gap < Best.Gap)
		{
			Best.Gap = Gap;
			Best.Speed = Speed;
		}
	};
	if (const TPair<int32, int32>* Range = Ranges.Find(Track))
	{
		for (int32 Index = Range->Key; Index < Range->Key + Range->Value; ++Index)
		{
			const FDreamCityVehicle& Other = Vehicles[Order[Index]];
			if (Order[Index] != Skip && Other.Place.Distance > Here)
			{
				Consider(Other.Place.Distance - Kinds[Other.Kind].Length - Here, Other.Speed);
			}
		}
	}
	for (const TMap<int32, TArray<FDreamCityObstacle>>* In : { &Obstacles, &Ghosts })
	{
		if (const TArray<FDreamCityObstacle>* On = In->Find(Track))
		{
			for (const FDreamCityObstacle& Obstacle : *On)
			{
				if (Obstacle.Distance >= Here)
				{
					Consider(Obstacle.Distance - Obstacle.Length - Here, Obstacle.Speed);
				}
			}
		}
	}
	return Best;
}

bool FDreamCityVehicleSim::HasRoomToPullOut(const int32 Track, const double Front, const double Length) const
{
	if (!Graph->GetTracks().IsValidIndex(Track))
	{
		return false;
	}
	const double Back = Front - Length;
	// None beside where it comes out, nor just ahead or behind it.
	if (const TPair<int32, int32>* Range = Ranges.Find(Track))
	{
		for (int32 Index = Range->Key; Index < Range->Key + Range->Value; ++Index)
		{
			const FDreamCityVehicle& Other = Vehicles[Order[Index]];
			if (Other.Place.Distance > Back - Settings.MinGap && Other.Place.Distance - Kinds[Other.Kind].Length < Front + Settings.MinGap)
			{
				return false;
			}
		}
	}
	// Whoever comes up behind it able to stop short of it.
	const auto Stops = [&](const FDreamCityVehicle& Other, const double Gap)
	{
		FAhead Standing;
		Standing.Gap = Gap;
		Standing.Speed = 0.0;
		return Gap >= Settings.MinGap && Accelerate(Other, Standing) >= -Settings.SafeBraking;
	};
	if (const int32 Behind = BehindOn(Track, Back, INDEX_NONE); Behind != INDEX_NONE)
	{
		return Stops(Vehicles[Behind], Back - Vehicles[Behind].Place.Distance);
	}
	for (const int32 Before : Graph->PreviousOf(Track))
	{
		const double Onto = Graph->GetTrack(Before).Length;
		if (const int32 Last = BehindOn(Before, Onto, INDEX_NONE); Last != INDEX_NONE && !Stops(Vehicles[Last], Back + Onto - Vehicles[Last].Place.Distance))
		{
			return false;
		}
	}
	return true;
}

int32 FDreamCityVehicleSim::BehindOn(const int32 Track, const double Here, const int32 Skip) const
{
	int32 Found = INDEX_NONE;
	if (const TPair<int32, int32>* Range = Ranges.Find(Track))
	{
		// Front first: the first at or behind Here is the nearest.
		for (int32 Index = Range->Key; Index < Range->Key + Range->Value && Found == INDEX_NONE; ++Index)
		{
			if (Order[Index] != Skip && Vehicles[Order[Index]].Place.Distance <= Here)
			{
				Found = Order[Index];
			}
		}
	}
	return Found;
}

int32 FDreamCityVehicleSim::ChooseLane(const int32 Slot, const TConstArrayView<double> Accelerations, double& OutDistance) const
{
	using namespace DreamCityVehicleSimPrivate;
	const FDreamCityVehicle& Vehicle = Vehicles[Slot];
	const FDreamCityTrack& Track = Graph->GetTrack(Vehicle.Place.Track);
	const double Length = Kinds[Vehicle.Kind].Length;
	const double Here = Vehicle.Place.Distance;
	const auto EndOf = [](const FDreamCityTrack& Lane) { return Lane.StopAt >= 0.0 ? Lane.StopAt : Lane.Length; };
	// Its way going on along the lane beside: it moves over as soon as there is room, whatever it gains, told to or not, until
	// a little before the lane's end.
	// Or making way: over to the lane by the kerb.
	// Or told to keep to the lane by the kerb: over to it.
	const int32 Kerb = Vehicle.Orders.bKerbLane && Track.IsLane() ? KerbLaneOf(Vehicle.Place.Track) : INDEX_NONE;
	const int32 Must = Vehicle.Yield == EDreamCityYield::MoveOver && Vehicle.YieldOnto != INDEX_NONE && IsBeside(Vehicle.Place.Track, Vehicle.YieldOnto) ? Vehicle.YieldOnto
		: Vehicle.Route.Num() >= 2 && Vehicle.Route[0] == Vehicle.Place.Track && IsBeside(Vehicle.Place.Track, Vehicle.Route[1]) ? Vehicle.Route[1]
		: Kerb != INDEX_NONE && Kerb != Vehicle.Place.Track && IsBeside(Vehicle.Place.Track, Kerb) ? Kerb : INDEX_NONE;
	const double KeepBeforeEnd = Must != INDEX_NONE ? MustChangeBeforeEnd : Settings.NoChangeBeforeEnd;
	// Told to pull over, or pulling over: none of its own choosing until it is back in its lane.
	const bool bPulling = Vehicle.PullStage != EDreamCityPullStage::None || (Vehicle.Orders.PullOver.Track != INDEX_NONE && !Vehicle.bPullDone);
	// Save that, its place still far on, and as far to its lane's end, it goes by what holds it up as any would -- over into
	// the lane beside and back (bPassing) -- rather than wait behind one standing at its own delivery.
	const FDreamCityPullOver& Told = Vehicle.Orders.PullOver;
	double ToPlace = TNumericLimits<double>::Max();
	const bool bToPlace = Told.Track != INDEX_NONE && DistanceOnWay(Vehicle, Told.Track, Told.Distance, ToPlace);
	const bool bPassing = Vehicle.bPassing && Must != INDEX_NONE && Vehicle.Route.Num() >= 2 && Must == Vehicle.Route[1];
	// As far to its lane's end, or its place past it: on along the lane beside through the junction, where its way goes on so.
	const bool bMayPass = bPulling && Must == INDEX_NONE && bToPlace && ToPlace > PassFar && (EndOf(Track) - Here > PassFar || Told.Track != Vehicle.Place.Track)
		&& (Vehicle.PullStage == EDreamCityPullStage::None || Vehicle.PullStage == EDreamCityPullStage::Pulling)
		&& (Vehicle.Route.IsEmpty() ? Told.Track == Vehicle.Place.Track : Vehicle.Route[0] == Vehicle.Place.Track);
	const bool bChanges = Must != INDEX_NONE
		|| ((!bPulling || bMayPass) && !Vehicle.Orders.bKerbLane && (Vehicle.ChangesLanes() > 0 || (Vehicle.ChangesLanes() == 0 && Settings.bChangeLanes)));
	// One with a body moves over as any, its body steering after where it is drawn (WayAhead) -- once it has told where it is and
	// that is near where it is drawn.
	const bool bBodyReady = !Vehicle.bExternal || (Vehicle.bBodyAcross && FMath::Abs(Vehicle.BodyAcross - AcrossOf(Vehicle)) <= BodyChangeSlack);
	if (!bChanges || Vehicle.Holds() || !Track.IsLane() || !bBodyReady || Vehicle.ChangeLeft > 0.0 || (Must == INDEX_NONE && Vehicle.SinceChange < Settings.ChangeCooldown)
		|| Here < Length + Settings.MinGap || EndOf(Track) - Here < KeepBeforeEnd)
	{
		return INDEX_NONE;
	}
	const FVector Front = Graph->PointAt(Vehicle.Place.Track, Here);
	int32 Best = INDEX_NONE;
	double BestGain = Settings.ChangeGain;
	for (const int32 Beside : { Track.Left, Track.Right })
	{
		// Into a bus lane, a bus alone; and where its way moves over, that way alone.
		if (Beside == INDEX_NONE || (Graph->GetTrack(Beside).bBus && !Kinds[Vehicle.Kind].bBus) || (Must != INDEX_NONE && Beside != Must))
		{
			continue;
		}
		const double There = Along(Beside, Front);
		if (There < Length + Settings.MinGap || EndOf(Graph->GetTrack(Beside)) - There < KeepBeforeEnd)
		{
			continue;
		}
		// Room there: nothing in the lane beside it, a gap ahead, and behind to whoever is nearest.
		bool bClear = true;
		for (const TMap<int32, TArray<FDreamCityObstacle>>* In : { &Obstacles, &Ghosts })
		{
			if (const TArray<FDreamCityObstacle>* On = In->Find(Beside))
			{
				for (const FDreamCityObstacle& Obstacle : *On)
				{
					bClear &= Obstacle.Distance < There - Length - Settings.MinGap * 0.5 || Obstacle.Distance - Obstacle.Length > There + Settings.MinGap * 0.5;
				}
			}
		}
		const FAhead What = AheadOn(Beside, There, Slot);
		if (!bClear || What.Gap < Settings.MinGap * 0.5)
		{
			continue;
		}
		// Going by: back over once what is ahead there goes on, or stands no nearer than its place -- else it would only come
		// back in behind what it went by. Near its place, or the lane's end, back over at the first room.
		if (bPassing && What.Speed < PassBackSpeed && What.Gap < FMath::Min(ToPlace, PassBackClear) && ToPlace > PullInReach
			&& EndOf(Track) - Here > 2.0 * MustChangeBeforeEnd)
		{
			continue;
		}
		double Gain = Accelerate(Vehicle, What) - Accelerations[Slot];
		const int32 Follower = BehindOn(Beside, There, Slot);
		if (Follower != INDEX_NONE)
		{
			const FDreamCityVehicle& Other = Vehicles[Follower];
			FAhead Pulled;
			Pulled.Gap = There - Length - Other.Place.Distance;
			Pulled.Speed = Vehicle.Speed;
			if (Pulled.Gap < Settings.MinGap * 0.5)
			{
				continue;
			}
			// One that must move over asks more of whoever it pulls in ahead of: as hard as it can brake.
			const double Then = Accelerate(Other, Pulled);
			if (Then < -(Must != INDEX_NONE ? Settings.MaxBraking : Settings.SafeBraking))
			{
				continue;
			}
			Gain += (Vehicle.Orders.Politeness >= 0.0 ? Vehicle.Orders.Politeness : Settings.Politeness) * (Then - Accelerations[Follower]);
		}
		if (Must != INDEX_NONE)
		{
			OutDistance = There;
			return Beside;
		}
		const bool bToKerb = (Beside == Track.Right) == Settings.bKeepRight;
		Gain += bToKerb ? Settings.KerbBias : -Settings.KerbBias;
		if (Gain > BestGain)
		{
			BestGain = Gain;
			Best = Beside;
			OutDistance = There;
		}
	}
	return Best;
}

bool FDreamCityVehicleSim::SignalOver(FDreamCityVehicle& Vehicle, const int32 Onto) const
{
	// Moving over: signalling until it is across.
	if (Vehicle.ChangeLeft > 0.0)
	{
		return false;
	}
	const FDreamCityTrack& Track = Graph->GetTrack(Vehicle.Place.Track);
	const auto SideOf = [&Track](const int32 Lane) -> int8
	{
		return Lane == INDEX_NONE ? int8(0) : Lane == Track.Left ? int8(-1) : Lane == Track.Right ? int8(1) : int8(0);
	};
	const auto Begin = [&Vehicle, this](const int8 Side)
	{
		if (Vehicle.Signal != Side || Vehicle.SignalTrack != Vehicle.Place.Track)
		{
			Vehicle.Signal = Side;
			Vehicle.SignalSince = Time;
			Vehicle.SignalTrack = Side != 0 ? Vehicle.Place.Track : INDEX_NONE;
		}
	};
	// Its way moving over to the lane beside: signalling as soon as its way says, over at the first room.
	if (Track.IsLane() && Vehicle.Route.Num() >= 2 && Vehicle.Route[0] == Vehicle.Place.Track && IsBeside(Vehicle.Place.Track, Vehicle.Route[1]))
	{
		// Going by what held it up: signalling back only once it goes back.
		if (Vehicle.bPassing && Onto == INDEX_NONE)
		{
			Begin(0);
			return false;
		}
		Begin(SideOf(Vehicle.Route[1]));
		return Onto != INDEX_NONE;
	}
	// Of its own choosing: it signals first, and asks again once it has signalled long enough -- over where it still means to
	// go there, else it gives up. A signal begun on another track is over.
	if (Vehicle.Signal != 0 && Vehicle.SignalTrack == Vehicle.Place.Track)
	{
		if (Time - Vehicle.SignalSince < Settings.SignalLead - UE_KINDA_SMALL_NUMBER)
		{
			return false;
		}
		if (SideOf(Onto) == Vehicle.Signal)
		{
			return true;
		}
		Begin(0);
		return false;
	}
	Begin(SideOf(Onto));
	return Vehicle.Signal != 0 && Settings.SignalLead <= UE_KINDA_SMALL_NUMBER;
}

double FDreamCityVehicleSim::FreeAtStart(const int32 Track) const
{
	const TPair<int32, int32>* Range = Ranges.Find(Track);
	if (!Range || Range->Value == 0)
	{
		return Graph->GetTrack(Track).Length;
	}
	const FDreamCityVehicle& Last = Vehicles[Order[Range->Key + Range->Value - 1]];
	return Last.Place.Distance - Kinds[Last.Kind].Length;
}

bool FDreamCityVehicleSim::HasRoomOut(const int32 Movement, const double Length) const
{
	const TConstArrayView<int32> Onto = Graph->NextOf(Movement);
	if (Onto.IsEmpty() || Graph->GetTrack(Onto[0]).bLeaves)
	{
		return true;
	}
	// Behind whoever is on the way out, room past the place to keep clear where it begins -- its crossing -- for it not to
	// stand on it, less what is on its way there already. An empty way out it drives on along, however short.
	double Room = FreeAtStart(Onto[0]);
	if (const TPair<int32, int32>* OnIt = Ranges.Find(Onto[0]); OnIt && OnIt->Value > 0)
	{
		Room -= ClearAtStart(Onto[0]);
	}
	for (const int32 Into : Graph->PreviousOf(Onto[0]))
	{
		if (const TPair<int32, int32>* Inside = Ranges.Find(Into))
		{
			for (int32 Index = Inside->Key; Index < Inside->Key + Inside->Value; ++Index)
			{
				Room -= Kinds[Vehicles[Order[Index]].Kind].Length + Settings.MinGap;
			}
		}
	}
	// A way out shorter than it needs with its gap is taken whole: else, empty, it never had room on it.
	return Room >= FMath::Min(Length + Settings.MinGap, Graph->GetTrack(Onto[0]).Length);
}

FDreamCityVehicleSim::FAhead FDreamCityVehicleSim::Ahead(const int32 Slot) const
{
	// A movement through a junction no lights run, whose rule says who gives way.
	const auto Ruled = [this](const int32 Movement) { return Approach.IsValidIndex(Movement) && Approach[Movement] != 0; };
	const FDreamCityVehicle& Vehicle = Vehicles[Slot];
	const FDreamCityTrack& Track = Graph->GetTrack(Vehicle.Place.Track);
	const double Length = Kinds[Vehicle.Kind].Length;
	const double Here = Vehicle.Place.Distance;
	const double ToEnd = Track.Length - Here;

	FAhead Best;
	const auto Consider = [&Best](const double Gap, const double Speed)
	{
		if (Gap < Best.Gap)
		{
			Best.Gap = Gap;
			Best.Speed = Speed;
		}
	};
	// The vehicle at the back of a track: the last of its range.
	const auto Rearmost = [this](const int32 OfTrack) -> const FDreamCityVehicle*
	{
		const TPair<int32, int32>* Range = Ranges.Find(OfTrack);
		return Range && Range->Value > 0 ? &Vehicles[Order[Range->Key + Range->Value - 1]] : nullptr;
	};
	const auto Back = [this](const FDreamCityVehicle& Other) { return Other.Place.Distance - Kinds[Other.Kind].Length; };

	// The vehicle just ahead on the same track.
	const TPair<int32, int32>& Range = Ranges.FindChecked(Vehicle.Place.Track);
	const int32 Rank = Position[Slot] - Range.Key;
	const bool bFront = Rank <= 0;
	if (!bFront)
	{
		// One pulled aside far enough is passed beside it, slowly; the first that is not, followed (Traffic.md, Pulling over).
		for (int32 Up = Rank - 1; Up >= 0; --Up)
		{
			const FDreamCityVehicle& Leader = Vehicles[Order[Range.Key + Up]];
			if (!CanPass(Vehicle, Leader))
			{
				Consider(Back(Leader) - Here, Leader.Speed);
				break;
			}
			Consider(Leader.Place.Distance + DreamCityVehicleSimPrivate::PassClear - Here, FMath::Min(Leader.Speed + DreamCityVehicleSimPrivate::PassSpeed,
				FMath::Max(Leader.Speed, DreamCityVehicleSimPrivate::PassSpeed)));
		}
	}

	// Onto the lane a movement joins: whoever is at its back, and whoever on another movement into it will get there first.
	const auto Joining = [&](const int32 Movement, const double ToJoin)
	{
		const TConstArrayView<int32> Onto = Graph->NextOf(Movement);
		if (Onto.IsEmpty())
		{
			return;
		}
		if (const FDreamCityVehicle* Last = Rearmost(Onto[0]))
		{
			// One with the way goes on onto the lane past one standing pulled over at the back of it, slowly, and goes by it there
			// over the centre -- its side eased nowhere on a movement: held short, it would wait in the junction till that one went.
			if (Vehicle.HasWay() && Last->PullStage == EDreamCityPullStage::Standing && Last->Side > 1.0)
			{
				Consider(ToJoin + Last->Place.Distance + DreamCityVehicleSimPrivate::PassClear, DreamCityVehicleSimPrivate::PassSpeed);
			}
			else
			{
				Consider(ToJoin + Back(*Last), Last->Speed);
			}
		}
		for (const int32 Other : Graph->PreviousOf(Onto[0]))
		{
			const TPair<int32, int32>* Others = Other == Movement ? nullptr : Ranges.Find(Other);
			if (!Others || Others->Value == 0)
			{
				continue;
			}
			const FDreamCityVehicle& First = Vehicles[Order[Others->Key]];
			const double TheirsToJoin = Graph->GetTrack(Other).Length - First.Place.Distance;
			if (TheirsToJoin < ToJoin)
			{
				Consider(ToJoin - TheirsToJoin - Kinds[First.Kind].Length, First.Speed);
			}
		}

		// Merging onto a freeway: wait at the end of its own lane for whoever on it would reach the join first, or soon after --
		// on the movement that carries the freeway on, or still coming along the lane before it.
		if (!Yields.IsValidIndex(Movement) || !Yields[Movement])
		{
			return;
		}
		// One already on its movement is across: it goes on.
		const double Hold = ToJoin - Graph->GetTrack(Movement).Length;
		if (Hold < 0.0)
		{
			return;
		}
		const double OursAt = ToJoin / FMath::Max(Vehicle.Speed, 300.0);
		for (const int32 Other : Graph->PreviousOf(Onto[0]))
		{
			if (Other == Movement || Yields[Other])
			{
				continue;
			}
			double Soonest = TNumericLimits<double>::Max();
			if (const TPair<int32, int32>* Others = Ranges.Find(Other); Others && Others->Value > 0)
			{
				const FDreamCityVehicle& First = Vehicles[Order[Others->Key]];
				Soonest = (Graph->GetTrack(Other).Length - First.Place.Distance) / FMath::Max(First.Speed, 300.0);
			}
			for (const int32 Before : Graph->PreviousOf(Other))
			{
				if (const TPair<int32, int32>* Coming = Ranges.Find(Before); Coming && Coming->Value > 0)
				{
					const FDreamCityVehicle& First = Vehicles[Order[Coming->Key]];
					if (First.NextMovement == Other)
					{
						Soonest = FMath::Min(Soonest, (Graph->GetTrack(Before).Length - First.Place.Distance + Graph->GetTrack(Other).Length) / FMath::Max(First.Speed, 300.0));
					}
				}
			}
			if (Soonest < OursAt + Settings.YieldTime)
			{
				Consider(Hold, 0.0);
			}
		}
	};

	// What is in the lanes besides the traffic: on its own track anything whose front is ahead of its own, and the back of the
	// last one on each track of its way after.
	for (const FDreamCityObstacle& Obstacle : ObstaclesOn(Vehicle.Place.Track))
	{
		if (Obstacle.Distance >= Here)
		{
			Consider(Obstacle.Distance - Obstacle.Length - Here, Obstacle.Speed);
		}
	}
	// And whoever is moving over out of its lane, still half in it.
	if (const TArray<FDreamCityObstacle>* Leaving = Ghosts.Find(Vehicle.Place.Track))
	{
		for (const FDreamCityObstacle& Ghost : *Leaving)
		{
			if (Ghost.Distance >= Here)
			{
				Consider(Ghost.Distance - Ghost.Length - Here, Ghost.Speed);
			}
		}
	}
	{
		TArray<int32, TInlineAllocator<4>> Way;
		WayOf(Vehicle, Way);
		double Offset = ToEnd;
		for (int32 Index = 1; Index < Way.Num(); ++Index)
		{
			const TConstArrayView<FDreamCityObstacle> On = ObstaclesOn(Way[Index]);
			if (!On.IsEmpty())
			{
				Consider(Offset + On.Last().Distance - On.Last().Length, On.Last().Speed);
			}
			Offset += Graph->GetTrack(Way[Index]).Length;
		}
	}

	// Its way moving over to the lane beside: it waits for room short of its lane's end rather than go on without.
	if (Track.IsLane() && Vehicle.Route.Num() >= 2 && Vehicle.Route[0] == Vehicle.Place.Track && IsBeside(Vehicle.Place.Track, Vehicle.Route[1]))
	{
		const double Last = (Track.StopAt >= 0.0 ? Track.StopAt : Track.Length) - 2.0 * DreamCityVehicleSimPrivate::MustChangeBeforeEnd;
		Consider(FMath::Max(Last - Here, 0.0) + Settings.MinGap, 0.0);
	}
	// Told to stop at its goal: as at a stop line, its front there -- along its way, moving over abreast.
	if (Vehicle.TrafficOrders.bStopAtGoal && Vehicle.GoalTrack != INDEX_NONE && !Vehicle.bArrived && !Vehicle.Route.IsEmpty() && Vehicle.Route[0] == Vehicle.Place.Track)
	{
		double Travel = 0.0;
		double At = Here;
		int32 On = Vehicle.Route[0];
		for (int32 Index = 1; Index < Vehicle.Route.Num() && Travel < DreamCityVehicleSimPrivate::GoalLookahead; ++Index)
		{
			const int32 Next = Vehicle.Route[Index];
			if (!IsBeside(On, Next))
			{
				Travel += Graph->GetTrack(On).Length - At;
				At = 0.0;
			}
			On = Next;
		}
		const double ToGoal = Travel + Vehicle.GoalDistance - At;
		if (On == Vehicle.GoalTrack && ToGoal < DreamCityVehicleSimPrivate::GoalLookahead)
		{
			Consider(FMath::Max(ToGoal, 0.0) + Settings.MinGap, 0.0);
		}
	}

	// Pulling over: its front at its place, as at a stop line. Short of it yet, it goes no further on than there.
	double ToStand = TNumericLimits<double>::Max();
	if (Vehicle.PullStage == EDreamCityPullStage::Pulling)
	{
		double ToPlace = 0.0;
		if (DistanceOnWay(Vehicle, Vehicle.Orders.PullOver.Track, Vehicle.Orders.PullOver.Distance, ToPlace))
		{
			Consider(FMath::Max(ToPlace, 0.0) + Settings.MinGap, 0.0);
			ToStand = ToPlace >= 0.0 ? ToPlace : ToStand;
		}
	}

	if (Track.IsLane())
	{
		if (bFront)
		{
			// Whatever is still coming off this lane into the junction, whichever way it went; and on the way it goes, the
			// back of what is on its movement, or beyond it.
			for (const int32 Movement : Graph->NextOf(Vehicle.Place.Track))
			{
				if (const FDreamCityVehicle* Last = Rearmost(Movement))
				{
					if (Movement == Vehicle.NextMovement || Back(*Last) < Settings.MinGap)
					{
						Consider(ToEnd + Back(*Last), Last->Speed);
					}
				}
			}
			if (Vehicle.NextMovement != INDEX_NONE && !Rearmost(Vehicle.NextMovement))
			{
				Joining(Vehicle.NextMovement, ToEnd + Graph->GetTrack(Vehicle.NextMovement).Length);
			}
		}
		// Coming up to a junction one with the way is about to cross its way at: stopped short of it, at the lane's end where
		// no line is drawn -- on a road with the way over the others as on any (Traffic.md, Emergency).
		const bool bAcrossPriority = bFront && HeldForPriority(Vehicle);
		if (Vehicle.NextMovement == INDEX_NONE)
		{
			// A lane that leaves the city is driven off; one that leads nowhere is stopped at.
			if (!Track.bLeaves)
			{
				Consider(ToEnd, 0.0);
			}
		}
		else if (const double Line = Track.StopAt >= 0.0 ? Track.StopAt : Ruled(Vehicle.NextMovement) || bAcrossPriority ? Track.Length : -1.0;
			Line >= 0.0 && (Here <= Line + 1.0 || (bFront && (Ruled(Vehicle.NextMovement) || bAcrossPriority))))
		{
			// Short of a stop line -- or where no lights run the junction and none is drawn, the lane's end: stop at it for a
			// red light, for a yellow one it can stop for, where no lights stand to give way -- the first of the lane even a little
			// past it -- and for a junction whose way out has no room for it.
			const double ToLine = FMath::Max(Line - Here, 0.0);
			const EDreamCitySignal Signal = SignalOf(Vehicle.NextMovement);
			bool bStop = Signal == EDreamCitySignal::Red
				|| (Signal == EDreamCitySignal::Yellow && ToLine > FMath::Square(Vehicle.Speed) / (2.0 * Settings.ComfortableBraking))
				|| (bFront && WaitsForWay(Slot, ToLine));
			// With the way: through a red light, slowly, once nothing is in or coming into the junction across it; and else it is
			// stopped for, green or not, by the first coming up to a way across its own (Traffic.md, Emergency).
			if (Vehicle.Orders.bPriority)
			{
				bStop = PriorityWaits(Slot, ToLine);
			}
			else
			{
				bStop |= bAcrossPriority;
			}
			// With the way, it goes in whatever stands on the way out: those there make way for it, and it passes them beside them
			// or follows them; else it would wait on them as they wait on it.
			if (!bStop && !Vehicle.Orders.bPriority)
			{
				bStop = !HasRoomOut(Vehicle.NextMovement, Length);
			}
			// Pulling over no further on than the line, it stops at its place: to stop for the line as well would hold it short
			// of a place near the line.
			if (bStop && ToStand > ToLine + DreamCityVehicleSimPrivate::StopRounding)
			{
				Consider(ToLine, 0.0);
			}
		}
	}
	else if (bFront)
	{
		Joining(Vehicle.Place.Track, ToEnd);
	}

	// Where what it must stop for stands too near past a place to keep clear -- a crossing -- for it to get over the place: it
	// waits short of it, rather than stand on it. What is ahead and still going slowly is taken to stand where it would,
	// braking as it means to now: gone into the place behind it, one would stand on it once it stopped. Going on faster, what
	// is ahead takes it over. Pulling over short of what is ahead, its place is where it stands: one found off the place to
	// keep clear is off it here.
	if (Best.Gap < TNumericLimits<double>::Max() && Best.Speed < DreamCityVehicleSimPrivate::KeepClearSpeed && !KeepClear.IsEmpty())
	{
		TArray<int32, TInlineAllocator<4>> Way;
		WayOf(Vehicle, Way);
		const double Stopped = Best.Gap + FMath::Square(FMath::Max(Best.Speed, 0.0)) / (2.0 * Settings.ComfortableBraking);
		const bool bAtPlace = ToStand < Stopped;
		const double Stand = bAtPlace ? ToStand : Stopped;
		const double Rounding = bAtPlace ? DreamCityVehicleSimPrivate::StopRounding : 0.0;
		double Short = TNumericLimits<double>::Max();
		double Offset = -Here;
		for (int32 Index = 0; Index < Way.Num() && Offset < Stopped; ++Index)
		{
			if (const TArray<TPair<double, double>>* On = KeepClear.Find(Way[Index]))
			{
				for (const TPair<double, double>& Span : *On)
				{
					const double From = Offset + Span.Key;
					const double To = Offset + Span.Value;
					// Ahead of its front, and it would stand on it: its front past where the place begins, its back short of its end.
					if (From > 0.0 && DreamCityVehicleSimPrivate::StandsOn(Stand, Length, From + Rounding, To - Rounding))
					{
						Short = FMath::Min(Short, From);
					}
				}
			}
			Offset += Graph->GetTrack(Way[Index]).Length;
		}
		if (Short < TNumericLimits<double>::Max())
		{
			Consider(FMath::Max(Short - DreamCityVehicleSimPrivate::KeepClearShort, 0.0), 0.0);
		}
	}
	return Best;
}

void FDreamCityVehicleSim::NoteStop(FDreamCityVehicle& Vehicle) const
{
	using namespace DreamCityVehicleSimPrivate;
	if (!Approach.IsValidIndex(Vehicle.NextMovement) || Approach[Vehicle.NextMovement] == 0)
	{
		return;
	}
	const FDreamCityTrack& Track = Graph->GetTrack(Vehicle.Place.Track);
	// Come to wait at the line of a junction no lights run -- or at the lane's end where none is drawn: when, kept however it
	// creeps on until it leaves the lane.
	const double Line = Track.StopAt >= 0.0 ? Track.StopAt : Track.Length;
	if (Vehicle.WaitingSince < 0.0 && Track.IsLane() && Line - Vehicle.Place.Distance < StopReach && Vehicle.Speed < StandingSpeed)
	{
		Vehicle.WaitingSince = Time;
	}
	if (!Vehicle.bStoppedAtLine && Approach[Vehicle.NextMovement] == 1 + static_cast<uint8>(EDreamCityApproach::Stop) && Track.IsLane() && Track.StopAt >= 0.0
		&& Track.StopAt - Vehicle.Place.Distance < StopReach && Vehicle.Standing >= Settings.StopTime)
	{
		Vehicle.bStoppedAtLine = true;
	}
}

bool FDreamCityVehicleSim::WaitsForWay(const int32 Slot, const double ToLine) const
{
	const FDreamCityVehicle& Vehicle = Vehicles[Slot];
	const int32 Movement = Vehicle.NextMovement;
	if (!Approach.IsValidIndex(Movement) || Approach[Movement] == 0)
	{
		return false;
	}
	const auto Is = [this](const int32 Track, const EDreamCityApproach Kind) { return Approach[Track] == 1 + static_cast<uint8>(Kind); };
	if (Is(Movement, EDreamCityApproach::Stop) && !Vehicle.bStoppedAtLine)
	{
		return true;
	}
	// The way over another: a road on its way over one that is not, however either turns; and of two on their way, not
	// turning across one that does not.
	const auto HasWayOver = [this, &Is](const int32 Track, const int32 Over)
	{
		return Is(Track, EDreamCityApproach::Free) && (!Is(Over, EDreamCityApproach::Free) || !TurnsAcross[Track] || TurnsAcross[Over]);
	};
	const double OursAt = FMath::Max(ToLine, 0.0) / FMath::Max(Vehicle.Speed, 300.0);
	// Waited long enough at its line to be let go; and whether it can still stop comfortably short of its line.
	const auto Patient = [this](const FDreamCityVehicle& Of) { return Of.WaitingSince >= 0.0 && Time - Of.WaitingSince >= Settings.YieldPatience; };
	const bool bCanStop = FMath::Max(ToLine, 0.0) >= FMath::Square(Vehicle.Speed) / (2.0 * Settings.ComfortableBraking);
	for (int32 Index = 0; Index < Conflicts[Movement].Num(); ++Index)
	{
		const int32 Other = Conflicts[Movement][Index];
		// Whoever is in the junction on a way that crosses ours goes first -- on where it is crossed, or coming on to it; not one
		// past it, nor one standing short of it, held there by a jam: else a jammed junction holds every way across it at once.
		if (const TPair<int32, int32>* Inside = Ranges.Find(Other); Inside && Inside->Value > 0)
		{
			const double CrossedAt = ConflictsAt[Movement][Index];
			for (int32 InOrder = Inside->Key; InOrder < Inside->Key + Inside->Value; ++InOrder)
			{
				const FDreamCityVehicle& Across = Vehicles[Order[InOrder]];
				const double Front = Across.Place.Distance;
				const double Back = Front - Kinds[Across.Kind].Length;
				const bool bPast = Back > CrossedAt + DreamCityVehicleSimPrivate::PriorityCrossReach;
				const bool bStoodShort = Front < CrossedAt - DreamCityVehicleSimPrivate::PriorityCrossReach
					&& Across.Speed < DreamCityVehicleSimPrivate::PriorityStoodSpeed && Across.Standing >= DreamCityVehicleSimPrivate::JammedAfter;
				if (!bPast && !bStoodShort)
				{
					return true;
				}
			}
		}
		// Whoever comes up to that way, first of its lane: when it would reach its line.
		const FDreamCityVehicle* Coming = nullptr;
		int32 ComingSlot = INDEX_NONE;
		double TheirsAt = TNumericLimits<double>::Max();
		for (const int32 Before : Graph->PreviousOf(Other))
		{
			const TPair<int32, int32>* OnLane = Ranges.Find(Before);
			if (!OnLane || OnLane->Value == 0)
			{
				continue;
			}
			const int32 FirstSlot = Order[OnLane->Key];
			const FDreamCityVehicle& First = Vehicles[FirstSlot];
			if (First.NextMovement != Other)
			{
				continue;
			}
			const FDreamCityTrack& Lane = Graph->GetTrack(Before);
			const double At = FMath::Max((Lane.StopAt >= 0.0 ? Lane.StopAt : Lane.Length) - First.Place.Distance, 0.0) / FMath::Max(First.Speed, 300.0);
			if (At < TheirsAt)
			{
				TheirsAt = At;
				Coming = &First;
				ComingSlot = FirstSlot;
			}
		}
		// One stopped for a vehicle with the way goes nowhere till that one has come through -- which may be behind this, waiting
		// on it: not waited for.
		if (!Coming || HeldForPriority(*Coming))
		{
			continue;
		}
		const bool bOurs = HasWayOver(Movement, Other);
		const bool bTheirs = HasWayOver(Other, Movement);
		if (bOurs && !bTheirs)
		{
			// The way over one that has waited long enough: let it go, where it can still stop comfortably -- not one with no room
			// on its way out, which would go nowhere let go: the junction would be held for it as long.
			if (Patient(*Coming) && bCanStop && HasRoomOut(Other, Kinds[Coming->Kind].Length))
			{
				return true;
			}
			continue;
		}
		if (bTheirs && !bOurs)
		{
			// Waited long enough, it goes past one with the way over it standing at its line -- letting it go.
			if (Patient(Vehicle) && Coming->WaitingSince >= 0.0 && Coming->Speed < DreamCityVehicleSimPrivate::StandingSpeed)
			{
				continue;
			}
			if (TheirsAt < OursAt + Settings.YieldTime)
			{
				return true;
			}
			continue;
		}
		// As much way as each other: one that has still to stop at its line comes after; else whoever came to wait at its line
		// first -- however it has crept on since -- then whoever is there sooner, then the one the traffic made first. Each
		// compared as it is, without leeway: an order, which none can wait round in a circle in.
		if (Is(Other, EDreamCityApproach::Stop) && !Coming->bStoppedAtLine)
		{
			continue;
		}
		// One that has stood at its line on and on, its turn come, goes nowhere for something else -- no room on its way out, a
		// jam past it --: not waited for, or the junction is held for it as long.
		if (Coming->Speed < DreamCityVehicleSimPrivate::StandingSpeed && Coming->Standing >= DreamCityVehicleSimPrivate::StoodAtLineMost)
		{
			continue;
		}
		const double OursSince = Vehicle.WaitingSince >= 0.0 ? Vehicle.WaitingSince : TNumericLimits<double>::Max();
		const double TheirsSince = Coming->WaitingSince >= 0.0 ? Coming->WaitingSince : TNumericLimits<double>::Max();
		if (TheirsSince < OursSince || (TheirsSince == OursSince && (TheirsAt < OursAt || (TheirsAt == OursAt && Coming->Number < Vehicle.Number))))
		{
			return true;
		}
	}
	return false;
}

double FDreamCityVehicleSim::Accelerate(const FDreamCityVehicle& Vehicle, const FAhead& What) const
{
	const FDreamCityTrack& Track = Graph->GetTrack(Vehicle.Place.Track);
	const double Keen = Vehicle.Keenness * FMath::Max(Vehicle.Orders.SpeedFactor, 0.0);
	double Desired = SpeedLimits[Vehicle.Place.Track] * Keen;
	// Slow enough by the end of a lane to take the turn after it: no faster than could be braked down to the turn's speed by then.
	if (Vehicle.NextMovement != INDEX_NONE)
	{
		const double Turning = SpeedLimits[Vehicle.NextMovement] * Keen;
		Desired = FMath::Min(Desired, FMath::Sqrt(FMath::Square(Turning) + 2.0 * Settings.ComfortableBraking * FMath::Max(Track.Length - Vehicle.Place.Distance, 0.0)));
	}
	// Slow about a scare: no faster there, braked down to it coming up to it.
	if (const TArray<TPair<double, double>>* On = Slow.Find(Vehicle.Place.Track))
	{
		for (const TPair<double, double>& Span : *On)
		{
			if (Span.Value >= Vehicle.Place.Distance)
			{
				const double Ahead = FMath::Max(Span.Key - Vehicle.Place.Distance, 0.0);
				Desired = FMath::Min(Desired, FMath::Sqrt(FMath::Square(SlowSpeed) + 2.0 * Settings.ComfortableBraking * Ahead));
			}
		}
	}
	// Making way: slower; stopped where it comes near behind.
	if (Vehicle.Yield != EDreamCityYield::None)
	{
		Desired = FMath::Min(Desired, DreamCityVehicleSimPrivate::YieldSpeed);
	}
	// With the way against its light: braked down to come to the line slowly, and slowly all through the junction.
	if (Vehicle.Orders.bPriority)
	{
		const int32 Movement = Track.IsLane() ? Vehicle.NextMovement : Vehicle.Place.Track;
		const EDreamCitySignal Light = Movement != INDEX_NONE ? SignalOf(Movement) : EDreamCitySignal::None;
		if (Light == EDreamCitySignal::Red || Light == EDreamCitySignal::Yellow)
		{
			const double ToLine = Track.IsLane() ? FMath::Max((Track.StopAt >= 0.0 ? Track.StopAt : Track.Length) - Vehicle.Place.Distance, 0.0) : 0.0;
			Desired = FMath::Min(Desired, FMath::Sqrt(FMath::Square(DreamCityVehicleSimPrivate::PriorityThroughRed) + 2.0 * Settings.ComfortableBraking * ToLine));
		}
	}
	// Told no faster: a street sweeper, a patrol.
	if (Vehicle.Orders.MaxSpeed > 0.0)
	{
		Desired = FMath::Min(Desired, Vehicle.Orders.MaxSpeed);
	}
	Desired = FMath::Max(Desired, 1.0);
	const double Speed = Vehicle.Speed;
	double Acceleration = Settings.Acceleration * (1.0 - FMath::Pow(Speed / Desired, 4.0));
	if (What.Gap < TNumericLimits<double>::Max())
	{
		if (What.Gap <= 0.0)
		{
			return -Settings.MaxBraking;
		}
		const double Wanted = Settings.MinGap + FMath::Max(0.0, Speed * Settings.Headway * FMath::Max(Vehicle.Orders.HeadwayFactor, 0.0)
			+ Speed * (Speed - What.Speed) / (2.0 * FMath::Sqrt(Settings.Acceleration * Settings.ComfortableBraking)));
		Acceleration -= Settings.Acceleration * FMath::Square(Wanted / What.Gap);
	}
	// Told to stop where it is, or standing pulled over, or waiting for room to go back into its lane: it brakes as it means
	// to, harder only for what is ahead.
	const bool bPulledOver = Vehicle.PullStage == EDreamCityPullStage::Standing || (Vehicle.PullStage == EDreamCityPullStage::Merging && !Vehicle.bMayMerge)
		|| Vehicle.Yield == EDreamCityYield::Stop;
	if (Vehicle.Holds() || bPulledOver)
	{
		Acceleration = FMath::Min(Acceleration, Speed > 0.0 ? -Settings.ComfortableBraking : 0.0);
	}
	return FMath::Clamp(Acceleration, -Settings.MaxBraking, Settings.Acceleration);
}

double FDreamCityVehicleSim::MaxSide(const FDreamCityVehicle& Vehicle) const
{
	using namespace DreamCityVehicleSimPrivate;
	const double Most = MaxSideOf(Vehicle.Place.Track, Vehicle.Kind);
	const FDreamCityTrack* Lane = Graph->GetTracks().IsValidIndex(Vehicle.Place.Track) ? &Graph->GetTrack(Vehicle.Place.Track) : nullptr;
	if (!Vehicle.bExternal || !Lane || !Kinds.IsValidIndex(Vehicle.Kind))
	{
		return Most;
	}
	// A body, pulling in to its place or aside for one with the way: no further than its lane's edge, BodyKerbClear short of it.
	// Its wheels would be on the kerb there, and its front, going over, up against the kerb's face.
	return FMath::Max(FMath::Min(Most, Lane->Width * 0.5 - Kinds[Vehicle.Kind].Width * 0.5 - BodyKerbClear), 0.0);
}

double FDreamCityVehicleSim::MaxCentreSide(const FDreamCityVehicle& Vehicle) const
{
	// Going by one over the centre, as far over as its lane goes -- a row of parking along the kerb keeps it from nothing there.
	if (Vehicle.Orders.bPriority && Vehicle.bByCentre && Graph->GetTracks().IsValidIndex(Vehicle.Place.Track) && Kinds.IsValidIndex(Vehicle.Kind))
	{
		return DreamCityVehicleSimPrivate::CentreRoom(Graph->GetTrack(Vehicle.Place.Track), Kinds[Vehicle.Kind].Width) + Vehicle.ByCentreFar;
	}
	return MaxSideOf(Vehicle.Place.Track, Vehicle.Kind);
}

bool FDreamCityVehicleSim::IsOncomingBeside(const int32 Slot) const
{
	using namespace DreamCityVehicleSimPrivate;
	const FDreamCityVehicle& Priority = Vehicles[Slot];
	if (!Graph->GetTracks().IsValidIndex(Priority.Place.Track) || !Kinds.IsValidIndex(Priority.Kind))
	{
		return false;
	}
	const FDreamCityTrack& On = Graph->GetTrack(Priority.Place.Track);
	FVector Along;
	const FVector Front = PointBehind(Priority.Place, 0.0, &Along);
	const FVector Right = FVector(-Along.Y, Along.X, 0.0).GetSafeNormal(UE_DOUBLE_SMALL_NUMBER, FVector::RightVector);
	const FVector Centre = Right * (Settings.bKeepRight ? -1.0 : 1.0);
	// As far over the centre as it would go: its lane's edge, its gutter and as far again as a body is kept from one, and the
	// room to pass beyond that.
	const double Near = On.Width * 0.5 + KerbOverhang + KerbOverhang + BodyKerbClear + PassRoom;
	const double Behind = Kinds[Priority.Kind].Length;
	bool bFound = false;
	Vehicles.ForEach([&](const int32 OtherSlot, const FDreamCityVehicle& Other)
	{
		if (bFound || OtherSlot == Slot || !Kinds.IsValidIndex(Other.Kind) || !Graph->GetTracks().IsValidIndex(Other.Place.Track))
		{
			return;
		}
		FVector Heading;
		const FVector Middle = PointBehind(Other.Place, Kinds[Other.Kind].Length * 0.5, &Heading);
		if (FVector::DotProduct(Heading, Along) > OncomingFacing)
		{
			return;
		}
		const FVector OtherRight = FVector(-Heading.Y, Heading.X, 0.0).GetSafeNormal(UE_DOUBLE_SMALL_NUMBER, FVector::RightVector);
		const FVector At = Middle + OtherRight * AcrossOf(Other) - Front;
		const double Ahead = FVector::DotProduct(At, Along);
		const double Over = FVector::DotProduct(At, Centre);
		bFound = FMath::Abs(At.Z) <= OncomingHeight && Over > 0.0 && Over - Kinds[Other.Kind].Width * 0.5 < Near
			&& Ahead >= -Behind && Ahead <= OncomingReach + OncomingLook * (Priority.Speed + Other.Speed);
	});
	return bFound;
}

bool FDreamCityVehicleSim::CanPass(const FDreamCityVehicle& Passing, const FDreamCityVehicle& Ahead) const
{
	using namespace DreamCityVehicleSimPrivate;
	const double HalfWidths = 0.5 * (Kinds[Passing.Kind].Width + Kinds[Ahead.Kind].Width);
	const double Room = FMath::Abs(Ahead.Side - Passing.Side) - HalfWidths;
	if (!(Ahead.Side > Passing.Side + 1.0 && Room >= PassRoom))
	{
		return false;
	}
	// A body that has told where it is goes by where it is: told aside, it is not there yet -- a body goes over only as it
	// drives on. Room enough to begin going by, as for any; once beside it, room at all, rather than stand beside it.
	if (!(Passing.bExternal && Passing.bBodyAcross) && !(Ahead.bExternal && Ahead.bBodyAcross))
	{
		return true;
	}
	const double BodyRoom = FMath::Abs(SideNow(Ahead) - SideNow(Passing)) - HalfWidths;
	const bool bBeside = Passing.Place.Distance > Ahead.Place.Distance - Kinds[Ahead.Kind].Length;
	return SideNow(Ahead) > SideNow(Passing) && BodyRoom >= (bBeside ? 0.0 : PassRoom);
}

double FDreamCityVehicleSim::SideNow(const FDreamCityVehicle& Vehicle) const
{
	if (!Vehicle.bExternal || !Vehicle.bBodyAcross)
	{
		return Vehicle.Side;
	}
	const double Kerb = Settings.bKeepRight ? 1.0 : -1.0;
	return Kerb * (Vehicle.BodyAcross - Vehicle.Offset);
}

bool FDreamCityVehicleSim::IsBodyAside(const int32 Slot, const double Within) const
{
	using namespace DreamCityVehicleSimPrivate;
	const FDreamCityVehicle& Vehicle = Vehicles[Slot];
	if (!Vehicle.bExternal || !Vehicle.bBodyAcross)
	{
		return true;
	}
	// Within its share of the room spare of the side it goes for making way (TendSide: as far over as its lane has room, where
	// none beside it keeps it) -- the rest the one with the way's, so that both off by so much still leave it room to go by --
	// or standing still long enough that it would go no further.
	const double Wanted = SideHeldBy(Slot, MaxSide(Vehicle));
	return FMath::Abs(SideNow(Vehicle) - Wanted) <= Within || Vehicle.Standing >= BodyStandWait;
}

bool FDreamCityVehicleSim::DistanceOnWay(const FDreamCityVehicle& Vehicle, const int32 Track, const double Distance, double& OutDistance) const
{
	if (Track == INDEX_NONE)
	{
		return false;
	}
	const double Here = Vehicle.Place.Distance;
	if (Track == Vehicle.Place.Track)
	{
		OutDistance = Distance - Here;
		return true;
	}
	// Along its way, as far as the lookahead for a goal, moving over abreast.
	if (Vehicle.Route.IsEmpty() || Vehicle.Route[0] != Vehicle.Place.Track)
	{
		return false;
	}
	double Travel = 0.0;
	double At = Here;
	int32 On = Vehicle.Route[0];
	for (int32 Index = 1; Index < Vehicle.Route.Num() && Travel < DreamCityVehicleSimPrivate::GoalLookahead; ++Index)
	{
		const int32 Next = Vehicle.Route[Index];
		if (!IsBeside(On, Next))
		{
			Travel += Graph->GetTrack(On).Length - At;
			At = 0.0;
		}
		On = Next;
		if (On == Track)
		{
			OutDistance = Travel + Distance - At;
			return true;
		}
	}
	return false;
}

bool FDreamCityVehicleSim::IsBoundForItsPlacesSide(const FDreamCityVehicle& Vehicle) const
{
	using namespace DreamCityVehicleSimPrivate;
	const FDreamCityPullOver& Told = Vehicle.Orders.PullOver;
	double ToPlace = 0.0;
	if (Vehicle.PullStage == EDreamCityPullStage::Pulling && DistanceOnWay(Vehicle, Told.Track, Told.Distance, ToPlace) && ToPlace < PullInReach)
	{
		// Not while one stands pulled over ahead of it in its lane short of its place: in by the kerb behind it, it could never
		// go by it, and would stand there as long as that one stands. Out in its lane it goes by, and in once past.
		if (const TPair<int32, int32>* Range = Ranges.Find(Vehicle.Place.Track); Range && Told.Track == Vehicle.Place.Track)
		{
			for (int32 Index = Range->Key; Index < Range->Key + Range->Value; ++Index)
			{
				const FDreamCityVehicle& Other = Vehicles[Order[Index]];
				if (&Other != &Vehicle && Other.PullStage == EDreamCityPullStage::Standing && Other.Place.Distance > Vehicle.Place.Distance
					&& Other.Place.Distance < Told.Distance)
				{
					return false;
				}
			}
		}
		return true;
	}
	return Vehicle.PullStage == EDreamCityPullStage::Standing || (Vehicle.PullStage == EDreamCityPullStage::Merging && !Vehicle.bMayMerge);
}

double FDreamCityVehicleSim::SideHeldBy(const int32 Slot, double Wanted) const
{
	const FDreamCityVehicle& Vehicle = Vehicles[Slot];
	// Going over towards the kerb with one beside it in its lane, or just ahead, nearer the kerb than it -- passed, or made way
	// by: kept where it is until that one is behind it or well ahead, never into it.
	if (Wanted > Vehicle.Side)
	{
		if (const TPair<int32, int32>* Range = Ranges.Find(Vehicle.Place.Track))
		{
			const double Length = Kinds[Vehicle.Kind].Length;
			for (int32 Index = Range->Key; Index < Range->Key + Range->Value; ++Index)
			{
				const FDreamCityVehicle& Other = Vehicles[Order[Index]];
				const bool bAbreast = Other.Place.Distance > Vehicle.Place.Distance - Length && Other.Place.Distance - Kinds[Other.Kind].Length < Vehicle.Place.Distance + Length;
				if (Order[Index] != Slot && bAbreast && Other.Side > Vehicle.Side)
				{
					Wanted = Vehicle.Side;
					break;
				}
			}
		}
	}
	return Wanted;
}

double FDreamCityVehicleSim::AcrossOf(const FDreamCityVehicle& Vehicle) const
{
	// Over towards the kerb in its lane: to the right where traffic keeps right.
	const double Kerb = Settings.bKeepRight ? 1.0 : -1.0;
	return Vehicle.Offset + Kerb * Vehicle.Side;
}

bool FDreamCityVehicleSim::StandsWhereTold(const int32 Slot) const
{
	using namespace DreamCityVehicleSimPrivate;
	const FDreamCityVehicle& Vehicle = Vehicles[Slot];
	if (!Vehicle.bExternal || !Vehicle.bBodyAcross)
	{
		return true;
	}
	// Held to the side it goes for (where one beside it keeps it, that is where it is), not to the side drawn now: told to pull
	// over standing, both are where it stands, and it would stand before it had gone over at all. Room for another to pass, the
	// most it may be off; a body standing still goes over no further, so after a while it stands where it is.
	const double Kerb = Settings.bKeepRight ? 1.0 : -1.0;
	const double Most = MaxSide(Vehicle);
	const double Wanted = SideHeldBy(Slot, FMath::Clamp(Vehicle.Orders.PullOver.Side, -Most, Most));
	const double BodySide = Kerb * (Vehicle.BodyAcross - Vehicle.Offset);
	return FMath::Abs(BodySide - Wanted) <= PassRoom || Vehicle.Standing >= BodyStandWait;
}

void FDreamCityVehicleSim::TendSide(const int32 Slot, const double DeltaSeconds)
{
	using namespace DreamCityVehicleSimPrivate;
	FDreamCityVehicle& Vehicle = Vehicles[Slot];
	const FDreamCityPullOver& Told = Vehicle.Orders.PullOver;
	double ToPlace = 0.0;
	const bool bOnWay = DistanceOnWay(Vehicle, Told.Track, Told.Distance, ToPlace);
	switch (Vehicle.PullStage)
	{
	case EDreamCityPullStage::None:
		if (Told.Track != INDEX_NONE && !Vehicle.bPullDone && bOnWay && ToPlace > -PullThere)
		{
			Vehicle.PullStage = EDreamCityPullStage::Pulling;
		}
		break;
	case EDreamCityPullStage::Pulling:
		if (!bOnWay)
		{
			// Its place gone from its way -- turned off, told elsewhere: on as it was.
			Vehicle.PullStage = EDreamCityPullStage::None;
			Vehicle.bPullDone = true;
		}
		else if (ToPlace <= PullThere && Vehicle.Speed < PullStill && StandsWhereTold(Slot))
		{
			Vehicle.PullStage = EDreamCityPullStage::Standing;
			Vehicle.DwellLeft = Told.Dwell;
		}
		break;
	case EDreamCityPullStage::Standing:
		Vehicle.DwellLeft -= DeltaSeconds;
		if (Vehicle.DwellLeft <= 0.0)
		{
			Vehicle.PullStage = EDreamCityPullStage::Merging;
			Vehicle.bMayMerge = false;
		}
		break;
	default:
		break;
	}
	// Back into its lane once whoever comes behind it, in its lane, has room to let it: braking no harder than is safe for them.
	// One standing or creeping behind it -- waiting on it, pulled up close -- it goes ahead of, else each would wait on the other.
	if (Vehicle.PullStage == EDreamCityPullStage::Merging && !Vehicle.bMayMerge)
	{
		const int32 Behind = BehindOn(Vehicle.Place.Track, Vehicle.Place.Distance - 1.0, Slot);
		bool bRoom = true;
		if (Behind != INDEX_NONE && Vehicles[Behind].Speed >= CreepingSpeed)
		{
			const FDreamCityVehicle& Other = Vehicles[Behind];
			FAhead Pulled;
			Pulled.Gap = Vehicle.Place.Distance - Kinds[Vehicle.Kind].Length - Other.Place.Distance;
			Pulled.Speed = Vehicle.Speed;
			bRoom = Pulled.Gap >= Settings.MinGap && Accelerate(Other, Pulled) >= -Settings.SafeBraking;
		}
		Vehicle.bMayMerge = bRoom;
	}
	// Its side eased to where it is to be: to the kerb as it comes up to its place and while it stands or waits there; else as
	// told, as far as its lane has room, and nothing on a movement through a junction.
	const bool bToKerb = IsBoundForItsPlacesSide(Vehicle);
	const double Most = MaxSide(Vehicle);
	const double CentreMost = MaxCentreSide(Vehicle);
	const bool bAside = Vehicle.Yield == EDreamCityYield::Aside || Vehicle.Yield == EDreamCityYield::Stop;
	const double Asked = bToKerb ? Told.Side : bAside ? Most : Vehicle.Orders.bPriority && Vehicle.bByCentre ? -CentreMost : Vehicle.Orders.Side;
	const double Wanted = SideHeldBy(Slot, FMath::Clamp(Asked, -CentreMost, Most));
	// A body pulling in, or aside, eases over towards the kerb no steeper than BodySideSlope for how fast it goes: driven after
	// the side, its front would meet the kerb at an angle it cannot be steered off.
	// Standing, it goes over no further: drawn on over, the body would be taken as knocked off its way, where it only waits.
	const double BodySpeed = Vehicle.Speed < StandingSpeed ? 0.0 : FMath::Max(Vehicle.Speed, BodySideLeastSpeed);
	const double Rate = Vehicle.bExternal && (bToKerb || bAside) && Wanted > Vehicle.Side ? FMath::Min(SideRate, BodySpeed * BodySideSlope) : SideRate;
	Vehicle.PreviousSide = Vehicle.Side;
	Vehicle.Side = Vehicle.Side + FMath::Clamp(Wanted - Vehicle.Side, -Rate * DeltaSeconds, Rate * DeltaSeconds);
	// Back in its lane: the pull over done.
	if (Vehicle.PullStage == EDreamCityPullStage::Merging && Vehicle.bMayMerge && FMath::Abs(Vehicle.Side - Wanted) < 1.0)
	{
		Vehicle.PullStage = EDreamCityPullStage::None;
		Vehicle.bPullDone = true;
	}
}

void FDreamCityVehicleSim::TendYield()
{
	using namespace DreamCityVehicleSimPrivate;
	PriorityMovements.Reset();
	PriorityAheads.Reset();
	// Made way for as long as one with the way comes on behind: gone by, or standing a while, back as it was. One standing a
	// while still goes by those ahead it can, over the centre, once it may: else, held up past YieldLasts -- something coming
	// the other way beside one pulled over -- it would stand behind that one till it went.
	TArray<int32> WithWay;
	Vehicles.ForEach([&WithWay](const int32 Slot, FDreamCityVehicle& Vehicle)
	{
		Vehicle.bByCentre = false;
		Vehicle.ByCentreFar = 0.0;
		Vehicle.Yield = EDreamCityYield::None;
		Vehicle.YieldOnto = INDEX_NONE;
		if (Vehicle.HasWay())
		{
			WithWay.Add(Slot);
		}
	});
	for (const int32 Slot : WithWay)
	{
		FDreamCityVehicle& Priority = Vehicles[Slot];
		const bool bMadeWayFor = Priority.Standing < YieldLasts;
		const FDreamCityTrack& On = Graph->GetTrack(Priority.Place.Track);
		// The junction it comes to, within PriorityAhead -- or is in.
		if (bMadeWayFor && !On.IsLane())
		{
			PriorityMovements.AddUnique(Priority.Place.Track);
		}
		else if (bMadeWayFor && Priority.NextMovement != INDEX_NONE)
		{
			const double ToLine = FMath::Max((On.StopAt >= 0.0 ? On.StopAt : On.Length) - Priority.Place.Distance, 0.0);
			if (ToLine / FMath::Max(Priority.Speed, 300.0) < PriorityAhead)
			{
				PriorityMovements.AddUnique(Priority.NextMovement);
			}
		}
		// Those on its way ahead, as near as YieldReach: in its lane, over to the one by the kerb where there is one, else aside
		// -- and stopped near -- leaving it the centre; beside its way, or in a junction on it, slower.
		TArray<int32, TInlineAllocator<4>> Way;
		WayOf(Priority, Way);
		// Whether something comes the other way beside where it would go over the centre: looked at once, when first asked.
		int8 Oncoming = -1;
		const auto IsOncoming = [&]()
		{
			Oncoming = Oncoming < 0 ? int8(IsOncomingBeside(Slot)) : Oncoming;
			return Oncoming > 0;
		};
		const auto Mark = [&](const int32 Track, const double Offset)
		{
			const TPair<int32, int32>* Range = Ranges.Find(Track);
			if (!Range)
			{
				return;
			}
			const FDreamCityTrack& Lane = Graph->GetTrack(Track);
			const int32 KerbSide = !Lane.IsLane() ? INDEX_NONE : Settings.bKeepRight ? Lane.Right : Lane.Left;
			const bool bOnWay = Way.Contains(Track);
			for (int32 Index = Range->Key; Index < Range->Key + Range->Value; ++Index)
			{
				const int32 OtherSlot = Order[Index];
				FDreamCityVehicle& Other = Vehicles[OtherSlot];
				// Ahead of it, or still beside it as it goes by; not one with the way itself -- but one on duty standing pulled over, its
				// siren off, is gone by as any.
				const double Ahead = Offset + Other.Place.Distance - Kinds[Other.Kind].Length;
				if (OtherSlot == Slot || Other.HasWay() || Offset + Other.Place.Distance <= -Kinds[Priority.Kind].Length || Ahead > YieldReach)
				{
					continue;
				}
				EDreamCityYield How = EDreamCityYield::Slow;
				if (bOnWay && Lane.IsLane())
				{
					// Pulled aside, room beside it for the one with the way to go by -- on the far side, or, going over to where it
					// pulls over, on the side it is to be on there -- else it goes on ahead of it, slowly, rather than stand where it
					// cannot be passed.
					// A body pulled aside keeps off its gutter, its kerb there (MaxSide): the one with the way, going by on the far
					// side, takes that room over the centre instead, as a real one with the way goes by over the line -- unless,
					// not yet beside it, something comes the other way there: then the room beside is that much less, and where
					// that is too little the one ahead goes on, slowly, and is followed till the other is by. Beside it already,
					// it keeps the room it took.
					const bool bFarSide = !IsBoundForItsPlacesSide(Priority);
					double Far = bFarSide && Ahead > 0.0 && MaxSideOf(Track, Other.Kind) > MaxSide(Other) && IsOncoming() ? 0.0
						: MaxSideOf(Track, Other.Kind) - MaxSide(Other);
					double Apart = MaxSide(Other) + CentreRoom(Lane, Kinds[Priority.Kind].Width) + Far;
					if (!bFarSide)
					{
						const double Most = MaxSideOf(Track, Priority.Kind);
						Apart = MaxSide(Other) - SideHeldBy(Slot, FMath::Clamp(Priority.Orders.PullOver.Side, -Most, Most));
					}
					// Bodies are never quite where they go for: what room is spare past the room to pass is shared between the two,
					// each body over within half of it -- and within half the room to pass however much is spare. With too little
					// spare for that, the bodies never have the room to pass between them: as with no room at all, the one ahead
					// goes on and is followed, rather than stand to be waited on.
					const bool bBodies = (Other.bExternal && Other.bBodyAcross) || (Priority.bExternal && Priority.bBodyAcross);
					const double Least = bBodies ? BodySpareLeast : 0.0;
					double Spare = Apart - 0.5 * (Kinds[Other.Kind].Width + Kinds[Priority.Kind].Width) - PassRoom;
					// Too narrow for that still -- a narrow street, cars parked along it -- beside one standing at its call, which
					// cannot go on ahead of it: further over into the other lane, as far as it needs up to OverCentreMost, once
					// nothing comes the other way there; beside it already, it keeps it.
					if (bFarSide && Other.PullStage == EDreamCityPullStage::Standing && Spare < Least && Least - Spare <= OverCentreMost
						&& (Ahead <= 0.0 || !IsOncoming()))
					{
						Far += Least - Spare;
						Spare = Least;
					}
					const bool bPassable = Spare >= Least;
					const double Within = FMath::Min(0.5 * PassRoom, 0.5 * Spare);
					// Stopped only once it comes on behind in the same lane, where it can go by: from a junction, or the lane before,
					// it could not, and the one stopped would stand in its way. One whose body is not over yet keeps going aside,
					// slowly, till it is: a body goes over only as it drives on, and stopped first it would stand in the middle.
					const bool bSameLane = Track == Priority.Place.Track;
					// Nor stopped before the body of the one with the way, going by on the far side, is over too: a body goes over
					// only as it drives on, and behind one stopped it would stand where it is. Going on aside, slowly, the one
					// ahead is followed, and the one with the way gets over as it does.
					const bool bPriorityOver = !bFarSide || !Priority.bExternal || !Priority.bBodyAcross
						|| FMath::Abs(SideNow(Priority) + CentreRoom(Graph->GetTrack(Priority.Place.Track), Kinds[Priority.Kind].Width) + Far) <= Within;
					How = KerbSide != INDEX_NONE && !Graph->GetTrack(KerbSide).bBus ? EDreamCityYield::MoveOver
						: !bPassable ? EDreamCityYield::Slow
						// Nor stopped where it would stand on a place to keep clear -- a crossing: it goes on over it, aside and slowly,
						// and stops past it.
						: Ahead < YieldStopNear && bSameLane && IsBodyAside(OtherSlot, Within) && bPriorityOver && !StopsOnKeepClear(Other) ? EDreamCityYield::Stop
						: EDreamCityYield::Aside;
					const bool bGoesBy = How == EDreamCityYield::Aside || How == EDreamCityYield::Stop;
					Priority.bByCentre |= bGoesBy;
					Priority.ByCentreFar = bGoesBy && bFarSide ? FMath::Max(Priority.ByCentreFar, Far) : Priority.ByCentreFar;
				}
				if (bMadeWayFor)
				{
					Other.Yield = FMath::Max(Other.Yield, How);
					Other.YieldOnto = How == EDreamCityYield::MoveOver ? KerbSide : Other.YieldOnto;
				}
			}
		};
		double Offset = -Priority.Place.Distance;
		for (int32 Index = 0; Index < Way.Num() && bMadeWayFor; ++Index)
		{
			PriorityAheads.FindOrAdd(Way[Index]).Add({ Offset, Priority.Speed, Kinds[Priority.Kind].Length });
			Offset += Graph->GetTrack(Way[Index]).Length;
		}
		Offset = -Priority.Place.Distance;
		for (int32 Index = 0; Index < Way.Num() && Offset < YieldReach; ++Index)
		{
			Mark(Way[Index], Offset);
			// The lanes beside its own, going its way.
			const FDreamCityTrack& Track = Graph->GetTrack(Way[Index]);
			for (const int32 Beside : { Track.Left, Track.Right })
			{
				if (Beside != INDEX_NONE && bMadeWayFor)
				{
					Mark(Beside, Offset);
				}
			}
			Offset += Track.Length;
		}
	}
}

bool FDreamCityVehicleSim::PriorityComing(const int32 Track, const double From, const double To, const double Within) const
{
	using namespace DreamCityVehicleSimPrivate;
	const TArray<FPriorityAhead, TInlineAllocator<1>>* Aheads = PriorityAheads.Find(Track);
	if (!Aheads)
	{
		return false;
	}
	for (const FPriorityAhead& Ahead : *Aheads)
	{
		// Its front still short of the span's far end, its back not yet past it; and there within Within.
		const double ToSpan = Ahead.Start + From;
		const bool bNotGone = Ahead.Start + To + Ahead.Length > 0.0;
		if (bNotGone && FMath::Max(ToSpan, 0.0) / FMath::Max(Ahead.Speed, PriorityComingSpeed) <= Within)
		{
			return true;
		}
	}
	return false;
}

bool FDreamCityVehicleSim::PriorityWaits(const int32 Slot, const double ToLine) const
{
	using namespace DreamCityVehicleSimPrivate;
	const FDreamCityVehicle& Vehicle = Vehicles[Slot];
	const int32 Movement = Vehicle.NextMovement;
	if (!Crossings.IsValidIndex(Movement))
	{
		return false;
	}
	const double OursAt = FMath::Max(ToLine, 0.0) / FMath::Max(Vehicle.Speed, 300.0);
	for (int32 Index = 0; Index < Crossings[Movement].Num(); ++Index)
	{
		const int32 Other = Crossings[Movement][Index];
		// Something in the junction across its way -- on where it is crossed, or coming on to it -- or coming into the junction
		// so soon it could not stop. Not one past it, nor one stood short of it in a queue that holds it there: in a jammed
		// junction those stand on and on, and it would wait on them as long.
		if (const TPair<int32, int32>* Inside = Ranges.Find(Other); Inside && Inside->Value > 0)
		{
			const double CrossedAt = CrossingsAt[Movement][Index];
			for (int32 InOrder = Inside->Key; InOrder < Inside->Key + Inside->Value; ++InOrder)
			{
				const FDreamCityVehicle& Across = Vehicles[Order[InOrder]];
				const double Front = Across.Place.Distance;
				const double Back = Front - Kinds[Across.Kind].Length;
				const bool bPast = Back > CrossedAt + PriorityCrossReach;
				const bool bStoodShort = Front < CrossedAt - PriorityCrossReach && Across.Speed < PriorityStoodSpeed;
				if (!bPast && !bStoodShort)
				{
					return true;
				}
			}
		}
		for (const int32 Before : Graph->PreviousOf(Other))
		{
			const TPair<int32, int32>* OnLane = Ranges.Find(Before);
			if (!OnLane || OnLane->Value == 0)
			{
				continue;
			}
			const FDreamCityVehicle& First = Vehicles[Order[OnLane->Key]];
			const FDreamCityTrack& Lane = Graph->GetTrack(Before);
			const double TheirsAt = FMath::Max((Lane.StopAt >= 0.0 ? Lane.StopAt : Lane.Length) - First.Place.Distance, 0.0) / FMath::Max(First.Speed, 1.0);
			if (First.NextMovement == Other && First.Speed > 100.0 && TheirsAt < OursAt + PriorityClear)
			{
				return true;
			}
		}
	}
	return false;
}

bool FDreamCityVehicleSim::StopsOnKeepClear(const FDreamCityVehicle& Vehicle) const
{
	using namespace DreamCityVehicleSimPrivate;
	if (KeepClear.IsEmpty())
	{
		return false;
	}
	// Where its front would come to stand, braking as it means to from here, and its back.
	const double Front = FMath::Square(Vehicle.Speed) / (2.0 * Settings.ComfortableBraking);
	const double Length = Kinds[Vehicle.Kind].Length;
	TArray<int32, TInlineAllocator<4>> Way;
	WayOf(Vehicle, Way);
	double Offset = -Vehicle.Place.Distance;
	for (int32 Index = 0; Index < Way.Num() && Offset < Front; ++Index)
	{
		if (const TArray<TPair<double, double>>* On = KeepClear.Find(Way[Index]))
		{
			for (const TPair<double, double>& Span : *On)
			{
				if (StandsOn(Front, Length, Offset + Span.Key, Offset + Span.Value))
				{
					return true;
				}
			}
		}
		Offset += Graph->GetTrack(Way[Index]).Length;
	}
	return false;
}

bool FDreamCityVehicleSim::HeldForPriority(const FDreamCityVehicle& Vehicle) const
{
	if (Vehicle.Orders.bPriority || !Crossings.IsValidIndex(Vehicle.NextMovement))
	{
		return false;
	}
	for (const int32 Theirs : PriorityMovements)
	{
		if (Theirs != Vehicle.NextMovement && Crossings[Vehicle.NextMovement].Contains(Theirs))
		{
			return true;
		}
	}
	return false;
}

void FDreamCityVehicleSim::LightLamps(FDreamCityVehicle& Vehicle) const
{
	using namespace DreamCityVehicleSimPrivate;
	namespace Bit = DreamCity::Traffic::VehicleFlags;
	// Brake lights: on as it brakes or stands, and kept on a little, so that a touch of the brakes still shows.
	const double Slowing = -Vehicle.Acceleration;
	if ((Vehicle.Lamps & Bit::Brake) == 0u)
	{
		if (Slowing > BrakeOnSlowing || Vehicle.Speed < BrakeStillSpeed)
		{
			Vehicle.Lamps |= Bit::Brake;
			Vehicle.BrakeSince = Time;
		}
	}
	else if (Slowing < BrakeOffSlowing && Vehicle.Speed > BrakeStillSpeed && Time - Vehicle.BrakeSince >= BrakeHeldFor)
	{
		Vehicle.Lamps &= static_cast<uint16>(~Bit::Brake);
	}

	// Turn signals: for the way it turns at the junction ahead, as it comes up to it, through it, and a little into the lane
	// after. A bend with no other way on shows none; turning back always does.
	constexpr uint16 Signals = Bit::TurnLeft | Bit::TurnRight;
	const FDreamCityTrack& On = Graph->GetTrack(Vehicle.Place.Track);
	uint16 Turn = static_cast<uint16>(Vehicle.Lamps & Signals);
	if (On.IsLane())
	{
		uint16 Ahead = 0;
		if (Vehicle.NextMovement != INDEX_NONE)
		{
			const EDreamCityTurn Way = Graph->GetTrack(Vehicle.NextMovement).Turn;
			const bool bChoice = Way == EDreamCityTurn::UTurn || Graph->NextOf(Vehicle.Place.Track).Num() > 1;
			const double ToLine = (On.StopAt >= 0.0 ? On.StopAt : On.Length) - Vehicle.Place.Distance;
			Ahead = bChoice && ToLine < FMath::Max(SignalAhead, SignalSeconds * Vehicle.Speed) ? DreamCity::Traffic::TurnSignalOf(Way, Settings.bKeepRight) : 0;
		}
		const bool bJustIn = Graph->GetTracks().IsValidIndex(Vehicle.Place.Behind) && !Graph->GetTrack(Vehicle.Place.Behind).IsLane() && Vehicle.Place.Distance < SignalAfter;
		Turn = Ahead != 0 || !bJustIn ? Ahead : Turn;
	}
	else
	{
		// Through the junction: the way it turns, where the lane it came off had another way on.
		const bool bChoice = On.Turn == EDreamCityTurn::UTurn
			|| (Graph->GetTracks().IsValidIndex(Vehicle.Place.Behind) && Graph->NextOf(Vehicle.Place.Behind).Num() > 1);
		Turn = bChoice ? DreamCity::Traffic::TurnSignalOf(On.Turn, Settings.bKeepRight) : 0;
	}
	// Moving over to the lane beside, or about to: that, over the way it turns ahead.
	if (Vehicle.Signal != 0)
	{
		Turn = static_cast<uint16>(Vehicle.Signal < 0 ? Bit::TurnLeft : Bit::TurnRight);
	}
	// Pulling over: to the kerb as it pulls in, away from it before it goes back into its lane; none standing.
	const uint16 ToKerb = Settings.bKeepRight ? Bit::TurnRight : Bit::TurnLeft;
	const uint16 FromKerb = Settings.bKeepRight ? Bit::TurnLeft : Bit::TurnRight;
	if (Vehicle.PullStage == EDreamCityPullStage::Pulling && Vehicle.Side > 1.0)
	{
		Turn = ToKerb;
	}
	else if (Vehicle.PullStage == EDreamCityPullStage::Merging)
	{
		Turn = FromKerb;
	}
	else if (Vehicle.PullStage == EDreamCityPullStage::Standing)
	{
		Turn = 0;
	}
	// Hazard lights over all of that -- told, or standing pulled over where told to; and its extra lamps as told.
	const bool bHazards = Vehicle.Orders.bHazards || (Vehicle.PullStage == EDreamCityPullStage::Standing && Vehicle.Orders.PullOver.bHazards);
	Turn = bHazards ? Signals : Turn;
	Vehicle.Lamps = static_cast<uint16>((Vehicle.Lamps & ~(Signals | Bit::Extra)) | Turn | (Vehicle.Orders.bBeacon ? Bit::Extra : 0u));
}

uint16 DreamCity::Traffic::TurnSignalOf(const EDreamCityTurn Turn, const bool bKeepRight)
{
	switch (Turn)
	{
	case EDreamCityTurn::Left:
		return VehicleFlags::TurnLeft;
	case EDreamCityTurn::Right:
		return VehicleFlags::TurnRight;
	case EDreamCityTurn::UTurn:
		return bKeepRight ? VehicleFlags::TurnLeft : VehicleFlags::TurnRight;
	default:
		return 0;
	}
}

bool FDreamCityVehicleSim::MoveOn(FDreamCityVehicle& Vehicle, double Distance)
{
	FDreamCityVehiclePlace& Place = Vehicle.Place;
	double At = Place.Distance + Distance;
	while (At > Graph->GetTrack(Place.Track).Length)
	{
		const FDreamCityTrack& Track = Graph->GetTrack(Place.Track);
		int32 Onward = INDEX_NONE;
		if (Track.IsLane())
		{
			if (Vehicle.NextMovement != INDEX_NONE)
			{
				Onward = Vehicle.NextMovement;
			}
			else if (Track.bLeaves)
			{
				return false;
			}
		}
		else if (!Graph->NextOf(Place.Track).IsEmpty())
		{
			Onward = Graph->NextOf(Place.Track)[0];
		}
		if (Onward == INDEX_NONE)
		{
			At = Track.Length;
			break;
		}
		// Driven off the end of the lane it was going to, at the end of its way: it came there.
		if (Place.Track == Vehicle.GoalTrack && Vehicle.Route.Num() <= 1)
		{
			Vehicle.bArrived = true;
		}
		At -= Track.Length;
		Place.Behind = Place.Track;
		Place.Track = Onward;
		Vehicle.bStoppedAtLine = false;
		Vehicle.WaitingSince = -1.0;
		if (Vehicle.Route.Num() >= 2 && Vehicle.Route[1] == Onward)
		{
			Vehicle.Route.RemoveAt(0, EAllowShrinking::No);
		}
		Vehicle.NextMovement = Graph->GetTrack(Onward).IsLane() ? ChooseNext(Onward, Vehicle) : INDEX_NONE;
	}
	Place.Distance = At;
	if (Place.Track == Vehicle.GoalTrack && At >= Vehicle.GoalDistance && Vehicle.Route.Num() <= 1)
	{
		Vehicle.bArrived = true;
	}
	return true;
}

void FDreamCityVehicleSim::Step(const double DeltaSeconds, const TConstArrayView<FDreamCityViewer> Viewers)
{
	using namespace DreamCityVehicleSimPrivate;
	if (DeltaSeconds <= 0.0)
	{
		return;
	}
	Sort();
	TendYield();

	// Out of every active area, a vehicle drives once in a few steps, by turns, as far as those steps take it.
	if (!Areas.IsEmpty())
	{
		Vehicles.ForEach([&](const int32, FDreamCityVehicle& Vehicle)
		{
			Vehicle.Every = Vehicle.bExternal ? 1 : DreamCity::Agents::StepEveryAt(Areas, Graph->PointAt(Vehicle.Place.Track, Vehicle.Place.Distance));
		});
	}

	// Every vehicle's speed from where everything was at the step's start, then every one moved: none sees another half-moved.
	TArray<TPair<int32, double>> Accelerations;
	TArray<double> Clearances;
	Accelerations.Reserve(Order.Num());
	Vehicles.ForEach([&](const int32 Slot, const FDreamCityVehicle& Vehicle)
	{
		if (DreamCity::Agents::StepsOn(Steps, Vehicle.Number, Vehicle.Every))
		{
			Accelerations.Emplace(Slot, 0.0);
		}
	});
	Clearances.SetNumUninitialized(Accelerations.Num());
	// Each reads only where everything was, and writes its own: the same on any number of threads.
	ParallelFor(Accelerations.Num(), [&](const int32 Index)
	{
		const int32 Slot = Accelerations[Index].Key;
		const FAhead What = Ahead(Slot);
		Accelerations[Index].Value = Accelerate(Vehicles[Slot], What);
		Clearances[Index] = What.Gap;
	}, Accelerations.Num() < 64 ? EParallelForFlags::ForceSingleThread : EParallelForFlags::None);

	// Lane changes, from where everything was at the step's start, each into room no other moving over took this step.
	TArray<double> BySlot;
	BySlot.Init(0.0, Vehicles.Slots());
	for (const TPair<int32, double>& Acceleration : Accelerations)
	{
		BySlot[Acceleration.Key] = Acceleration.Value;
	}
	struct FClaim
	{
		int32 Track = INDEX_NONE;
		double Front = 0.0;
		double Back = 0.0;
	};
	TArray<FClaim, TInlineAllocator<8>> Claims;
	for (int32 Index = 0; Index < Accelerations.Num(); ++Index)
	{
		const int32 Slot = Accelerations[Index].Key;
		// Out of the active areas, it keeps its lane.
		if (Vehicles[Slot].Every > 1)
		{
			continue;
		}
		double There = 0.0;
		const int32 Onto = ChooseLane(Slot, BySlot, There);
		FDreamCityVehicle& Vehicle = Vehicles[Slot];
		// Signalled first: over only once it has signalled long enough, and still means to.
		if (!SignalOver(Vehicle, Onto))
		{
			continue;
		}
		const double Length = Kinds[Vehicle.Kind].Length;
		if (Claims.ContainsByPredicate([&](const FClaim& Claim)
			{
				return Claim.Track == Onto && Claim.Back < There + Settings.MinGap && Claim.Front > There - Length - Settings.MinGap;
			}))
		{
			continue;
		}
		Claims.Add({ Onto, There, There - Length });
		// Drawn where it was, across from its new lane, and easing over.
		FVector Way;
		const FVector New = Graph->PointAt(Onto, There, &Way);
		const FVector Was = Graph->PointAt(Vehicle.Place.Track, Vehicle.Place.Distance);
		const FVector Right = FVector(-Way.Y, Way.X, 0.0).GetSafeNormal();
		Vehicle.ChangeWidth = FVector::DotProduct(Was - New, Right) + Vehicle.Offset;
		Vehicle.Offset = Vehicle.ChangeWidth;
		Vehicle.ChangeLeft = Settings.LaneChangeTime;
		Vehicle.ChangeDelta = Vehicle.Place.Distance - There;
		Vehicle.ChangedFrom = Vehicle.Place.Track;
		Vehicle.SinceChange = 0.0;
		Vehicle.Place.Track = Onto;
		Vehicle.Place.Distance = There;
		Vehicle.Place.Behind = INDEX_NONE;
		Vehicle.bStoppedAtLine = false;
		Vehicle.WaitingSince = -1.0;
		// Moved over where its way does: on along it. Pulling over, moved over of its own choosing, going by what held it up: its
		// way goes back over into the lane it left.
		const bool bWasPulling = Vehicle.PullStage == EDreamCityPullStage::Pulling
			|| (Vehicle.PullStage == EDreamCityPullStage::None && Vehicle.Orders.PullOver.Track != INDEX_NONE && !Vehicle.bPullDone);
		Vehicle.bPassing = false;
		if (Vehicle.Route.Num() >= 2 && Vehicle.Route[0] == Vehicle.ChangedFrom && Vehicle.Route[1] == Onto)
		{
			Vehicle.Route.RemoveAt(0, EAllowShrinking::No);
		}
		else if (bWasPulling && (Vehicle.Route.IsEmpty() || Vehicle.Route[0] == Vehicle.ChangedFrom))
		{
			// Its place past the lane it left, and no more of that lane than it goes by in: on to it from the lane it is in now,
			// through the junction onto its place's lane or one beside it on that road, and over there.
			const FDreamCityTrack& LeftLane = Graph->GetTrack(Vehicle.ChangedFrom);
			const double LeftEnd = LeftLane.StopAt >= 0.0 ? LeftLane.StopAt : LeftLane.Length;
			const int32 Place = Vehicle.Orders.PullOver.Track;
			const TBitArray<>* const ClosedNow = GetClosed();
			TArray<int32> OnToPlace;
			if (Place != INDEX_NONE && Place != Vehicle.ChangedFrom && LeftEnd - There <= PassFar)
			{
				for (const int32 Through : Graph->NextOf(Onto))
				{
					const TConstArrayView<int32> Out = Graph->NextOf(Through);
					if (Out.IsEmpty() || (ClosedNow && ClosedNow->IsValidIndex(Through) && (*ClosedNow)[Through]))
					{
						continue;
					}
					// Its place's lane, or one beside it towards the road's middle -- and those between, over to it.
					TArray<int32, TInlineAllocator<4>> Over;
					for (int32 Lane = Place; Lane != INDEX_NONE && Over.Num() < 4; Lane = Settings.bKeepRight ? Graph->GetTrack(Lane).Left : Graph->GetTrack(Lane).Right)
					{
						Over.Insert(Lane, 0);
						if (Lane == Out[0])
						{
							OnToPlace = { Onto, Through };
							OnToPlace.Append(Over.GetData(), Over.Num());
							break;
						}
					}
					if (!OnToPlace.IsEmpty())
					{
						break;
					}
				}
			}
			if (OnToPlace.Num() >= 3)
			{
				Vehicle.Route = MoveTemp(OnToPlace);
			}
			else
			{
				// A way of none: its place on the lane it left.
				if (Vehicle.Route.IsEmpty())
				{
					Vehicle.Route.Add(Vehicle.ChangedFrom);
				}
				Vehicle.Route.Insert(Onto, 0);
				Vehicle.bPassing = true;
			}
		}
		Vehicle.NextMovement = ChooseNext(Onto, Vehicle);
		Clearances[Index] = AheadOn(Onto, There, Slot).Gap;
	}

	TArray<FDreamCityAgentHandle> Gone;
	for (int32 Index = 0; Index < Accelerations.Num(); ++Index)
	{
		const int32 Slot = Accelerations[Index].Key;
		FDreamCityVehicle& Vehicle = Vehicles[Slot];
		// The steps since it last drove, out of the active areas; one in them.
		const double Over = DeltaSeconds * Vehicle.Every;
		const double NewSpeed = FMath::Max(Vehicle.Speed + Accelerations[Index].Value * Over, 0.0);
		// Easing over into the lane it moved to.
		Vehicle.PreviousOffset = Vehicle.Offset;
		if (Vehicle.SinceChange < TNumericLimits<double>::Max())
		{
			Vehicle.SinceChange += Over;
		}
		// One with a body, its body left behind: the move waits for it.
		if (Vehicle.ChangeLeft > 0.0 && !(Vehicle.bExternal && Vehicle.bBodyAcross && FMath::Abs(Vehicle.BodyAcross - AcrossOf(Vehicle)) > BodyChangeLead))
		{
			Vehicle.ChangeLeft = FMath::Max(Vehicle.ChangeLeft - Over, 0.0);
			const double Share = Vehicle.ChangeLeft / FMath::Max(Settings.LaneChangeTime, UE_DOUBLE_SMALL_NUMBER);
			Vehicle.Offset = Vehicle.ChangeWidth * Share * Share * (3.0 - 2.0 * Share);
			if (Vehicle.ChangeLeft <= 0.0)
			{
				// Across: its signal goes out.
				Vehicle.ChangedFrom = INDEX_NONE;
				Vehicle.Signal = 0;
				Vehicle.SignalTrack = INDEX_NONE;
			}
		}
		if (Vehicle.bExternal)
		{
			// Where its body is, the traffic is told; what it should go at is the traffic's to say: as fast as it would be
			// going a second from now, so that a driver lagging behind still knows how hard to press.
			Vehicle.Command = Clearances[Index] <= Contact ? 0.0 : FMath::Max(Vehicle.Speed + Accelerations[Index].Value * CommandAhead, 0.0);
			Vehicle.Acceleration = Accelerations[Index].Value;
			Vehicle.Previous = Vehicle.Place;
			Vehicle.Standing = Vehicle.Speed < StandingSpeed ? Vehicle.Standing + Over : 0.0;
			NoteStop(Vehicle);
			// Pulling over, standing, going back into its lane, and how far over it is, the traffic's to say as for any.
			TendSide(Slot, Over);
			continue;
		}
		double Travel = (Vehicle.Speed + NewSpeed) * 0.5 * Over;
		double Speed = NewSpeed;
		// Never into what is ahead, however the step fell: held short, it goes no faster than it got.
		if (Clearances[Index] < TNumericLimits<double>::Max() && Travel > Clearances[Index] - Contact)
		{
			Travel = FMath::Max(Clearances[Index] - Contact, 0.0);
			Speed = FMath::Min(Speed, Travel / Over);
		}
		Vehicle.Previous = Vehicle.Place;
		Vehicle.Acceleration = (Speed - Vehicle.Speed) / Over;
		Vehicle.Speed = Speed;
		Vehicle.Standing = Vehicle.Speed < StandingSpeed ? Vehicle.Standing + Over : 0.0;
		NoteStop(Vehicle);
		if (!MoveOn(Vehicle, Travel))
		{
			Gone.Add(Vehicles.HandleOf(Slot));
			continue;
		}
		TendSide(Slot, Over);
	}
	for (const FDreamCityAgentHandle& Handle : Gone)
	{
		Vehicles.Remove(Handle);
	}
	Time += DeltaSeconds;
	++Steps;
	Vehicles.ForEach([this](const int32, FDreamCityVehicle& Vehicle) { LightLamps(Vehicle); });

	Despawn(Viewers);
	// Dealt again: many a step where none sees, until the lanes are full -- or have taken all they will for a while.
	if (RedealSteps >= 0)
	{
		const int32 Before = Vehicles.Num();
		Spawn(Viewers, RedealSpawnsPerStep, false);
		++RedealSteps;
		if (Vehicles.Num() >= Target || (Vehicles.Num() == Before && RedealSteps > RedealPatience))
		{
			RedealSteps = -1;
		}
	}
	else
	{
		Spawn(Viewers, Settings.SpawnsPerStep, false);
	}
}

void FDreamCityVehicleSim::SetActiveAreas(TArray<FDreamCityActiveArea> InAreas)
{
	if (DreamCity::Agents::SameAreas(InAreas, Areas))
	{
		return;
	}
	Areas = MoveTemp(InAreas);
	if (Areas.IsEmpty())
	{
		Vehicles.ForEach([](const int32, FDreamCityVehicle& Vehicle) { Vehicle.Every = 1; });
	}
}

void FDreamCityVehicleSim::Redeal(const TConstArrayView<FDreamCityViewer> Viewers, const bool bEvenSeen)
{
	TArray<FDreamCityAgentHandle> Gone;
	Vehicles.ForEach([&](const int32 Slot, const FDreamCityVehicle& Vehicle)
	{
		// Not one whose place is told from outside, nor a line's that stays.
		if (Vehicle.bExternal || Vehicle.TrafficOrders.bStay)
		{
			return;
		}
		const double Length = Kinds[Vehicle.Kind].Length;
		if (bEvenSeen || !DreamCity::Agents::IsSeen(PointBehind(Vehicle.Place, Length * 0.5, nullptr), Length * 0.5, Viewers, Settings.ViewDistance))
		{
			Gone.Add(Vehicles.HandleOf(Slot));
		}
	});
	for (const FDreamCityAgentHandle& Handle : Gone)
	{
		Vehicles.Remove(Handle);
	}
	if (bEvenSeen)
	{
		RedealSteps = -1;
		Populate(Viewers);
	}
	else
	{
		RedealSteps = 0;
	}
}

void FDreamCityVehicleSim::Populate(const TConstArrayView<FDreamCityViewer> Viewers)
{
	Spawn(Viewers, Settings.MaxVehicles, true);
}

FVector FDreamCityVehicleSim::PointBehind(const FDreamCityVehiclePlace& Place, const double Back, FVector* OutDirection) const
{
	const double At = Place.Distance - Back;
	if (At < 0.0 && Graph->GetTracks().IsValidIndex(Place.Behind))
	{
		return Graph->PointAt(Place.Behind, Graph->GetTrack(Place.Behind).Length + At, OutDirection);
	}
	return Graph->PointAt(Place.Track, At, OutDirection);
}

FTransform FDreamCityVehicleSim::TransformOf(const int32 Slot, const double Alpha) const
{
	const FDreamCityVehicle& Vehicle = Vehicles[Slot];
	const double Length = Kinds[Vehicle.Kind].Length;
	// Moving over, it heads across as much as it goes over for what it goes along.
	const double Travelled = Vehicle.Previous.Track == Vehicle.Place.Track ? Vehicle.Place.Distance - Vehicle.Previous.Distance : 0.0;
	const double Across = Travelled > 1.0 ? FMath::Atan2(Vehicle.Offset - Vehicle.PreviousOffset, Travelled) : 0.0;
	const auto Stand = [&](const FDreamCityVehiclePlace& Place, const double Offset)
	{
		FVector Along;
		const FVector Front = PointBehind(Place, 0.0, &Along);
		const FVector Middle = PointBehind(Place, Length * 0.5, nullptr);
		const FVector Rear = PointBehind(Place, Length, nullptr);
		const FVector Facing = (Front - Rear).GetSafeNormal(UE_DOUBLE_SMALL_NUMBER, Along);
		const FVector Right = FVector(-Facing.Y, Facing.X, 0.0).GetSafeNormal(UE_DOUBLE_SMALL_NUMBER, FVector::RightVector);
		const FQuat Heading = FQuat(FVector::UpVector, Across) * FRotationMatrix::MakeFromX(Facing).ToQuat();
		// Drawn between its front and its back, as high as its way is half its length back: round a bend that point lies out
		// on the bend's outside, by its length squared over eight times the bend's radius -- a bus's 2 m on a tight corner,
		// into the next lane over. Its back, past the start of the way it came on, lies on along the way that began there,
		// not at its start, as the way runs on before it.
		double TailAt = Place.Distance - Length;
		int32 TailOn = Place.Track;
		if (TailAt < 0.0 && Graph->GetTracks().IsValidIndex(Place.Behind))
		{
			TailOn = Place.Behind;
			TailAt += Graph->GetTrack(TailOn).Length;
		}
		FVector Started = FVector::ZeroVector;
		const FVector Tail = TailAt >= 0.0 ? Rear : Graph->PointAt(TailOn, 0.0, &Started) + Started * TailAt;
		const FVector Drawn(0.5 * (Front.X + Tail.X), 0.5 * (Front.Y + Tail.Y), Middle.Z);
		return FTransform(Heading, Drawn + Right * Offset);
	};
	const FTransform Now = Stand(Vehicle.Place, AcrossOf(Vehicle));
	// Out of the active areas, drawn from where it was over the steps till it drives again.
	const double Drawn = DreamCity::Agents::AlphaOf(Steps, Vehicle.Number, Vehicle.Every, Alpha);
	if (Drawn >= 1.0 || !Graph->GetTracks().IsValidIndex(Vehicle.Previous.Track))
	{
		return Now;
	}
	const double Kerb = Settings.bKeepRight ? 1.0 : -1.0;
	const FTransform Then = Stand(Vehicle.Previous, Vehicle.PreviousOffset + Kerb * Vehicle.PreviousSide);
	FTransform Between;
	Between.Blend(Then, Now, float(FMath::Clamp(Drawn, 0.0, 1.0)));
	return Between;
}

namespace DreamCityVehicleSimPrivate
{
	/** A viewer is by the piece of the tracks of the nearest open within this of them, cm. */
	constexpr double ViewerReach = 5000.0;

	/** Which piece each track is of: joined to those it goes on to; none by one Shut sets, which is INDEX_NONE. Each numbered
	 *  by its smallest track. */
	void PiecesOfTracks(const FDreamCityLaneGraph& Graph, const TBitArray<>* Shut, TArray<int32>& Out)
	{
		const int32 Num = Graph.GetTracks().Num();
		const auto IsShut = [Shut](const int32 Track) { return Shut && Shut->IsValidIndex(Track) && (*Shut)[Track]; };
		TArray<int32> Parent;
		Parent.SetNumUninitialized(Num);
		for (int32 Track = 0; Track < Num; ++Track)
		{
			Parent[Track] = Track;
		}
		const auto Find = [&Parent](int32 Track)
		{
			while (Parent[Track] != Track)
			{
				Parent[Track] = Parent[Parent[Track]];
				Track = Parent[Track];
			}
			return Track;
		};
		for (int32 Track = 0; Track < Num; ++Track)
		{
			if (IsShut(Track))
			{
				continue;
			}
			for (const int32 Next : Graph.NextOf(Track))
			{
				if (!IsShut(Next))
				{
					const int32 RootA = Find(Track);
					const int32 RootB = Find(Next);
					Parent[FMath::Max(RootA, RootB)] = FMath::Min(RootA, RootB);
				}
			}
		}
		Out.SetNumUninitialized(Num);
		for (int32 Track = 0; Track < Num; ++Track)
		{
			Out[Track] = IsShut(Track) ? INDEX_NONE : Find(Track);
		}
	}
}

void FDreamCityVehicleSim::SetShut(TBitArray<> InShut)
{
	using namespace DreamCityVehicleSimPrivate;
	if (InShut.Find(true) == INDEX_NONE)
	{
		InShut.Reset();
	}
	if (InShut == Shut)
	{
		return;
	}
	Shut = MoveTemp(InShut);
	OpenPieces.Reset();
	ViewerWhole.Reset();
	ViewerOpen.Reset();
	if (!Shut.IsEmpty())
	{
		if (WholePieces.IsEmpty())
		{
			PiecesOfTracks(*Graph, nullptr, WholePieces);
		}
		PiecesOfTracks(*Graph, &Shut, OpenPieces);
	}
	// The lanes round the viewers found again.
	GatheredAt.Reset();
}

bool FDreamCityVehicleSim::MayBeOn(const int32 Track) const
{
	// Nothing shut, no viewer by an open track, the track shut itself; or of no piece of the viewers' however it is shut, or of
	// one they reach: on it.
	return ViewerOpen.IsEmpty() || !OpenPieces.IsValidIndex(Track) || OpenPieces[Track] == INDEX_NONE || !ViewerWhole.Contains(WholePieces[Track])
		|| ViewerOpen.Contains(OpenPieces[Track]);
}

void FDreamCityVehicleSim::SetClosed(TBitArray<> InClosed)
{
	if (InClosed.Find(true) == INDEX_NONE)
	{
		InClosed.Reset();
	}
	else
	{
		// A track whose every way on is closed leads nowhere but into them: closed with them, back as far as that holds.
		InClosed.SetNum(Graph->GetTracks().Num(), false);
		TArray<int32> Work;
		for (TConstSetBitIterator<> It(InClosed); It; ++It)
		{
			Work.Add(It.GetIndex());
		}
		while (!Work.IsEmpty())
		{
			const int32 Track = Work.Pop(EAllowShrinking::No);
			for (const int32 Before : Graph->PreviousOf(Track))
			{
				if (!InClosed[Before] && !Algo::AnyOf(Graph->NextOf(Before), [&InClosed](const int32 Next) { return !InClosed[Next]; }))
				{
					InClosed[Before] = true;
					Work.Add(Before);
				}
			}
		}
	}
	if (InClosed == Closed)
	{
		return;
	}
	Closed = MoveTemp(InClosed);
	// The lanes new vehicles come on found again.
	GatheredAt.Reset();
	Vehicles.ForEach([this](const int32, FDreamCityVehicle& Vehicle)
	{
		FindWayRound(Vehicle);
	});
}

bool FDreamCityVehicleSim::GoesIntoClosed(const TConstArrayView<int32> Route) const
{
	if (Closed.IsEmpty())
	{
		return false;
	}
	for (int32 Index = 1; Index < Route.Num(); ++Index)
	{
		if (IsClosed(Route[Index]))
		{
			return true;
		}
	}
	return false;
}

void FDreamCityVehicleSim::FindWayRound(FDreamCityVehicle& Vehicle)
{
	// One whose place is told from outside goes where whoever tells it says.
	if (Vehicle.bExternal || !Graph->GetTracks().IsValidIndex(Vehicle.Place.Track))
	{
		return;
	}
	const int32 On = Vehicle.Place.Track;
	const bool bOnLane = Graph->GetTrack(On).IsLane();
	if (Vehicle.GoalTrack != INDEX_NONE && !Vehicle.bArrived)
	{
		if (!GoesIntoClosed(Vehicle.Route))
		{
			return;
		}
		Vehicle.Route.Reset();
		if (bOnLane)
		{
			Vehicle.NextMovement = ChooseNext(On, Vehicle);
			return;
		}
		// Through a junction: on its way from the lane it comes onto, closed or not -- it is on its way onto it already.
		const TConstArrayView<int32> Onto = Graph->NextOf(On);
		TArray<int32> Way = Onto.IsEmpty() ? TArray<int32>() : Graph->FindRoute(Onto[0], Vehicle.GoalTrack, GetClosed());
		if (Way.IsEmpty())
		{
			Vehicle.GoalTrack = INDEX_NONE;
			return;
		}
		Way.Insert(On, 0);
		Vehicle.Route = MoveTemp(Way);
		return;
	}
	if (bOnLane && Vehicle.NextMovement != INDEX_NONE && IsClosed(Vehicle.NextMovement))
	{
		Vehicle.NextMovement = ChooseNext(On, Vehicle);
	}
}

void FDreamCityVehicleSim::Gather(const TConstArrayView<FDreamCityViewer> Viewers)
{
	using namespace DreamCityVehicleSimPrivate;
	bool bStale = GatheredAt.Num() != Viewers.Num();
	for (int32 Index = 0; !bStale && Index < Viewers.Num(); ++Index)
	{
		bStale = FVector::Dist(GatheredAt[Index], Viewers[Index].Location) > RegatherDistance;
	}
	if (!bStale)
	{
		return;
	}
	GatheredAt.Reset();
	TSet<int32> Near;
	for (const FDreamCityViewer& Viewer : Viewers)
	{
		GatheredAt.Add(Viewer.Location);
		for (const int32 Track : Graph->TracksNear(Viewer.Location, Settings.SpawnRadius))
		{
			Near.Add(Track);
		}
	}
	Candidates.Reset();
	CandidateLengths.Reset();
	// With any shut, the pieces of the tracks the viewers are by: of the nearest open to each.
	ViewerWhole.Reset();
	ViewerOpen.Reset();
	if (!OpenPieces.IsEmpty())
	{
		for (const FDreamCityViewer& Viewer : Viewers)
		{
			// The nearest track; one shut, what it comes from or goes on to, by its nearer end.
			FDreamCityTrackPoint Nearest = Graph->FindNearest(Viewer.Location, ViewerReach, false);
			if (Nearest.IsValid() && OpenPieces[Nearest.Track] == INDEX_NONE)
			{
				const TConstArrayView<int32> Others = Nearest.Distance < Graph->GetTrack(Nearest.Track).Length * 0.5 ? Graph->PreviousOf(Nearest.Track) : Graph->NextOf(Nearest.Track);
				const int32* Open = Others.FindByPredicate([this](const int32 Track) { return OpenPieces[Track] != INDEX_NONE; });
				Nearest.Track = Open ? *Open : INDEX_NONE;
			}
			if (Nearest.Track != INDEX_NONE)
			{
				ViewerWhole.AddUnique(WholePieces[Nearest.Track]);
				ViewerOpen.AddUnique(OpenPieces[Nearest.Track]);
			}
		}
	}
	double Total = 0.0;
	for (const int32 Track : Near)
	{
		// Lanes for all, where the viewers' own lanes reach; none closed.
		if (Graph->GetTrack(Track).IsLane() && Graph->GetTrack(Track).Length > 0.0 && !Graph->GetTrack(Track).bBus && MayBeOn(Track) && !IsClosed(Track))
		{
			Candidates.Add(Track);
		}
	}
	Candidates.Sort();
	for (const int32 Track : Candidates)
	{
		const double Length = Graph->GetTrack(Track).Length * (Density.Scale.IsValidIndex(Track) ? Density.Scale[Track] : 1.0);
		CandidateLengths.Add(Length);
		Total += Length;
	}
	Target = FMath::Min(Settings.MaxVehicles, FMath::RoundToInt32(Settings.Density * Total / 100000.0));
}

void FDreamCityVehicleSim::Despawn(const TConstArrayView<FDreamCityViewer> Viewers)
{
	if (Viewers.IsEmpty())
	{
		return;
	}
	TArray<FDreamCityAgentHandle> Gone;
	Vehicles.ForEach([&](const int32 Slot, const FDreamCityVehicle& Vehicle)
	{
		const double Length = Kinds[Vehicle.Kind].Length;
		const FVector Middle = PointBehind(Vehicle.Place, Length * 0.5, nullptr);
		// One whose place is told from outside goes when whoever tells it says.
		if (Vehicle.bExternal || DreamCity::Agents::IsSeen(Middle, Length * 0.5, Viewers, Settings.ViewDistance))
		{
			return;
		}
		// Standing pulled over, it is not stuck: it stands as long as it was told, and has stood so as it pulls back out. On its
		// way there it may be.
		const bool bStuck = Vehicle.Standing > Settings.StuckTime
			&& (Vehicle.PullStage == EDreamCityPullStage::None || Vehicle.PullStage == EDreamCityPullStage::Pulling);
		// Away from the viewers, stuck, or where their lanes do not reach past what is shut.
		if (Vehicle.Leaves() || (!Vehicle.TrafficOrders.bStay && (DreamCity::Agents::NearestViewer(Middle, Viewers) > Settings.DespawnRadius || bStuck
			|| !MayBeOn(Vehicle.Place.Track))))
		{
			Gone.Add(Vehicles.HandleOf(Slot));
		}
	});
	for (const FDreamCityAgentHandle& Handle : Gone)
	{
		Vehicles.Remove(Handle);
	}
}

void FDreamCityVehicleSim::Spawn(const TConstArrayView<FDreamCityViewer> Viewers, const int32 Most, const bool bSeenToo)
{
	if (Viewers.IsEmpty())
	{
		return;
	}
	Gather(Viewers);
	if (Candidates.IsEmpty())
	{
		return;
	}
	TArray<double, TInlineAllocator<8>> KindWeights;
	for (const FDreamCityVehicleKind& Kind : Kinds)
	{
		KindWeights.Add(Kind.bBus ? 0.0 : Kind.Weight);
	}
	int32 Added = 0;
	for (int32 Tries = Most * 8; Added < Most && Vehicles.Num() < Target && Tries > 0; --Tries)
	{
		const int32 Candidate = Random.Weighted(CandidateLengths);
		if (Candidate == INDEX_NONE)
		{
			break;
		}
		const int32 Track = Candidates[Candidate];
		const int32 Set = Density.Sets.IsValidIndex(Track) ? Density.Sets[Track] : INDEX_NONE;
		const int32 Kind = FMath::Max(Random.Weighted(Density.KindSets.IsValidIndex(Set) ? TArrayView<const double>(Density.KindSets[Set]) : TArrayView<const double>(KindWeights)), 0);
		const FDreamCityTrack& Lane = Graph->GetTrack(Track);
		const double Length = Kinds[Kind].Length;
		if (Lane.Length < Length + Settings.MinGap || Kinds[Kind].bBus)
		{
			continue;
		}
		const double Front = Random.Range(Length, Lane.Length);
		const FVector Middle = Graph->PointAt(Track, Front - Length * 0.5);
		const double Nearest = DreamCity::Agents::NearestViewer(Middle, Viewers);
		if (Nearest > Settings.SpawnRadius || (NoneSpawnAt && NoneSpawnAt(Middle)))
		{
			continue;
		}
		if (!bSeenToo && (Nearest < Settings.MinSpawnDistance || DreamCity::Agents::IsSeen(Middle, Length * 0.5, Viewers, Settings.ViewDistance)))
		{
			continue;
		}
		// Room on the lane: nothing within its length and a gap either side, and how fast the nearest one ahead goes.
		bool bRoom = true;
		double Ahead = TNumericLimits<double>::Max();
		double AheadSpeed = 0.0;
		Vehicles.ForEach([&](const int32, const FDreamCityVehicle& Other)
		{
			if (Other.Place.Track != Track && Other.Place.Behind != Track)
			{
				return;
			}
			const double OtherFront = Other.Place.Track == Track ? Other.Place.Distance : Lane.Length + Other.Place.Distance;
			const double OtherBack = OtherFront - Kinds[Other.Kind].Length;
			if (OtherBack < Front + Settings.MinGap && OtherFront > Front - Length - Settings.MinGap)
			{
				bRoom = false;
			}
			else if (OtherBack >= Front && OtherBack - Front < Ahead)
			{
				Ahead = OtherBack - Front;
				AheadSpeed = Other.Speed;
			}
		});
		for (const FDreamCityObstacle& Obstacle : ObstaclesOn(Track))
		{
			bRoom &= Obstacle.Distance - Obstacle.Length >= Front + Settings.MinGap || Obstacle.Distance <= Front - Length - Settings.MinGap;
		}
		if (!bRoom)
		{
			continue;
		}
		double Speed = SpeedLimits[Track] * 0.7;
		if (Ahead < 3000.0)
		{
			Speed = FMath::Min(Speed, AheadSpeed);
		}
		Add(Track, Front, Speed, Kind);
		++Added;
	}
}

TConstArrayView<FDreamCityObstacle> FDreamCityVehicleSim::ObstaclesOn(const int32 Track) const
{
	const TArray<FDreamCityObstacle>* On = Obstacles.Find(Track);
	return On ? TConstArrayView<FDreamCityObstacle>(*On) : TConstArrayView<FDreamCityObstacle>();
}

void FDreamCityVehicleSim::SetObstacles(TArray<FDreamCityObstacle> InObstacles)
{
	Obstacles.Reset();
	for (FDreamCityObstacle& Obstacle : InObstacles)
	{
		if (Graph->GetTracks().IsValidIndex(Obstacle.Track))
		{
			Obstacles.FindOrAdd(Obstacle.Track).Add(MoveTemp(Obstacle));
		}
	}
	for (TPair<int32, TArray<FDreamCityObstacle>>& On : Obstacles)
	{
		On.Value.Sort([](const FDreamCityObstacle& A, const FDreamCityObstacle& B) { return A.Distance > B.Distance; });
	}
}

void FDreamCityVehicleSim::SetSlowSpans(const TConstArrayView<FDreamCityTrackSpan> Spans, const double Speed)
{
	Slow.Reset();
	SlowSpeed = FMath::Max(Speed, 1.0);
	for (const FDreamCityTrackSpan& Span : Spans)
	{
		if (Graph->GetTracks().IsValidIndex(Span.Track) && Span.To > Span.From)
		{
			Slow.FindOrAdd(Span.Track).Emplace(Span.From, Span.To);
		}
	}
}

bool FDreamCityVehicleSim::IsSlowAt(const int32 Track, const double Distance) const
{
	const TArray<TPair<double, double>>* On = Slow.Find(Track);
	return On && On->ContainsByPredicate([Distance](const TPair<double, double>& Span) { return Distance >= Span.Key && Distance <= Span.Value; });
}

void FDreamCityVehicleSim::SetKeepClear(const TConstArrayView<FDreamCityTrackSpan> Spans)
{
	KeepClear.Reset();
	for (const FDreamCityTrackSpan& Span : Spans)
	{
		if (Graph->GetTracks().IsValidIndex(Span.Track) && Span.To > Span.From)
		{
			KeepClear.FindOrAdd(Span.Track).Emplace(Span.From, Span.To);
		}
	}
	for (TPair<int32, TArray<TPair<double, double>>>& On : KeepClear)
	{
		On.Value.Sort([](const TPair<double, double>& A, const TPair<double, double>& B) { return A.Key < B.Key; });
	}
}

void FDreamCityVehicleSim::SetNoStopping(const TConstArrayView<FDreamCityTrackSpan> Spans)
{
	NoStopping.Reset();
	for (const FDreamCityTrackSpan& Span : Spans)
	{
		if (Graph->GetTracks().IsValidIndex(Span.Track) && Span.To > Span.From)
		{
			NoStopping.FindOrAdd(Span.Track).Emplace(Span.From, Span.To);
		}
	}
}

void FDreamCityVehicleSim::SetNoStoppingLines(const TConstArrayView<FDreamCityTrackSpan> Spans)
{
	NoStoppingLines.Reset();
	for (const FDreamCityTrackSpan& Span : Spans)
	{
		if (Graph->GetTracks().IsValidIndex(Span.Track) && Span.To > Span.From)
		{
			NoStoppingLines.FindOrAdd(Span.Track).Emplace(Span.From, Span.To);
		}
	}
}

int32 FDreamCityVehicleSim::KerbLaneOf(const int32 Track) const
{
	if (!Graph->GetTracks().IsValidIndex(Track) || !Graph->GetTrack(Track).IsLane())
	{
		return INDEX_NONE;
	}
	int32 Lane = Track;
	for (int32 Guard = 0; Guard < 16; ++Guard)
	{
		const FDreamCityTrack& On = Graph->GetTrack(Lane);
		const int32 Next = Settings.bKeepRight ? On.Right : On.Left;
		if (Next == INDEX_NONE)
		{
			break;
		}
		Lane = Next;
	}
	return Lane;
}

bool FDreamCityVehicleSim::FindStoppingPlace(const int32 Track, const double Near, const double Length, const double Reach, double& OutDistance,
	const bool bWhereItMust) const
{
	using namespace DreamCityVehicleSimPrivate;
	if (!Graph->GetTracks().IsValidIndex(Track) || !Graph->GetTrack(Track).IsLane())
	{
		return false;
	}
	const FDreamCityTrack& Lane = Graph->GetTrack(Track);
	const double Last = (Lane.StopAt >= 0.0 ? Lane.StopAt : Lane.Length) - (bWhereItMust ? 0.0 : NoStopBeforeLine);
	const double First = Length + Settings.MinGap;
	// Whether its body from Front back would stand clear of what nobody stops on -- where it must, its back too once it stands
	// as far short of its place as it may (PullThere).
	const auto Clear = [&](const double Front)
	{
		if (Front < First || Front > Last)
		{
			return false;
		}
		// By a kerb's unbroken yellow line, none but one that has to stand there.
		for (const TMap<int32, TArray<TPair<double, double>>>* Of : { &KeepClear, &NoStopping, &NoStoppingLines })
		{
			if (Of == &NoStoppingLines && bWhereItMust)
			{
				continue;
			}
			const double Margin = Of == &KeepClear && !bWhereItMust ? StopClearOf : 0.0;
			const double Behind = bWhereItMust ? PullThere : Margin;
			if (const TArray<TPair<double, double>>* On = Of->Find(Track))
			{
				for (const TPair<double, double>& Span : *On)
				{
					if (StandsOn(Front, Length, Span.Key - Margin, Span.Value + Behind))
					{
						return false;
					}
				}
			}
		}
		return true;
	};
	// Nearest Near first, either way.
	for (double Off = 0.0; Off <= Reach; Off += StopSearchStep)
	{
		for (const double Front : { Near + Off, Near - Off })
		{
			if (Clear(Front))
			{
				OutDistance = Front;
				return true;
			}
		}
	}
	return false;
}

double FDreamCityVehicleSim::ClearAtStart(const int32 Track) const
{
	double Reach = 0.0;
	if (const TArray<TPair<double, double>>* On = KeepClear.Find(Track))
	{
		for (const TPair<double, double>& Span : *On)
		{
			Reach = Span.Key <= DreamCityVehicleSimPrivate::KeepClearAtStart ? FMath::Max(Reach, Span.Value) : Reach;
		}
	}
	return Reach;
}

void FDreamCityVehicleSim::WayOf(const FDreamCityVehicle& Vehicle, TArray<int32, TInlineAllocator<4>>& OutTracks) const
{
	OutTracks.Reset();
	OutTracks.Add(Vehicle.Place.Track);
	if (Graph->GetTrack(Vehicle.Place.Track).IsLane())
	{
		if (Vehicle.NextMovement != INDEX_NONE)
		{
			OutTracks.Add(Vehicle.NextMovement);
			const TConstArrayView<int32> Onto = Graph->NextOf(Vehicle.NextMovement);
			if (!Onto.IsEmpty())
			{
				OutTracks.Add(Onto[0]);
			}
		}
	}
	else if (!Graph->NextOf(Vehicle.Place.Track).IsEmpty())
	{
		OutTracks.Add(Graph->NextOf(Vehicle.Place.Track)[0]);
	}
}

bool FDreamCityVehicleSim::SetOrders(const FDreamCityAgentHandle& Vehicle, const FDreamCityVehicleOrders& Orders)
{
	FDreamCityVehicle* Found = Vehicles.Find(Vehicle);
	if (!Found)
	{
		return false;
	}
	// Told another place to pull over: to be done; told none while pulling in or standing: back into its lane.
	if (!(Found->Orders.PullOver == Orders.PullOver))
	{
		Found->bPullDone = false;
		if (Orders.PullOver.Track == INDEX_NONE && (Found->PullStage == EDreamCityPullStage::Pulling || Found->PullStage == EDreamCityPullStage::Standing))
		{
			Found->PullStage = EDreamCityPullStage::Merging;
		}
	}
	Found->Orders = Orders;
	return true;
}

bool FDreamCityVehicleSim::SetTrafficOrders(const FDreamCityAgentHandle& Vehicle, const FDreamCityTrafficOrders& Orders)
{
	FDreamCityVehicle* Found = Vehicles.Find(Vehicle);
	if (!Found)
	{
		return false;
	}
	Found->TrafficOrders = Orders;
	return true;
}

bool FDreamCityVehicleSim::SetExternal(const FDreamCityAgentHandle& Vehicle, const bool bExternal)
{
	FDreamCityVehicle* Found = Vehicles.Find(Vehicle);
	if (!Found)
	{
		return false;
	}
	Found->bExternal = bExternal;
	Found->Command = Found->Speed;
	Found->bBodyAcross = false;
	return true;
}

bool FDreamCityVehicleSim::TellBody(const FDreamCityAgentHandle& Vehicle, const FVector& BodyMiddle)
{
	FDreamCityVehicle* Found = Vehicles.Find(Vehicle);
	if (!Found || !Found->bExternal)
	{
		return false;
	}
	FVector Along;
	const FVector Middle = PointBehind(Found->Place, Kinds[Found->Kind].Length * 0.5, &Along);
	const FVector Right = FVector(-Along.Y, Along.X, 0.0).GetSafeNormal(UE_DOUBLE_SMALL_NUMBER, FVector::RightVector);
	Found->BodyAcross = FVector::DotProduct(BodyMiddle - Middle, Right);
	Found->bBodyAcross = true;
	return true;
}

FVector FDreamCityVehicleSim::AcrossAt(const FDreamCityAgentHandle& Vehicle) const
{
	const FDreamCityVehicle* Found = Vehicles.Find(Vehicle);
	if (!Found)
	{
		return FVector::ZeroVector;
	}
	FVector Along;
	PointBehind(Found->Place, 0.0, &Along);
	return FVector(-Along.Y, Along.X, 0.0).GetSafeNormal(UE_DOUBLE_SMALL_NUMBER, FVector::RightVector) * AcrossOf(*Found);
}

bool FDreamCityVehicleSim::Measure(const FDreamCityAgentHandle& Vehicle, const FVector& Location, const double Back, const double Reach, double& OutAlong, double& OutOff) const
{
	const FDreamCityVehicle* Found = Vehicles.Find(Vehicle);
	if (!Found)
	{
		return false;
	}
	// The way as spans of tracks, each with where it starts from the vehicle's front: the track it came off, its own, and
	// those it goes on to.
	TArray<int32, TInlineAllocator<4>> Way;
	WayOf(*Found, Way);
	TArray<TPair<int32, double>, TInlineAllocator<5>> Spans;
	if (Graph->GetTracks().IsValidIndex(Found->Place.Behind))
	{
		Spans.Emplace(Found->Place.Behind, -Found->Place.Distance - Graph->GetTrack(Found->Place.Behind).Length);
	}
	double Start = -Found->Place.Distance;
	for (const int32 Track : Way)
	{
		Spans.Emplace(Track, Start);
		Start += Graph->GetTrack(Track).Length;
	}
	double Best = TNumericLimits<double>::Max();
	for (const TPair<int32, double>& Span : Spans)
	{
		const FDreamCityTrack& Track = Graph->GetTrack(Span.Key);
		for (int32 Index = 0; Index + 1 < Track.Points.Num(); ++Index)
		{
			const double From = Span.Value + Track.Distances[Index];
			const double To = Span.Value + Track.Distances[Index + 1];
			if (To < -Back || From > Reach)
			{
				continue;
			}
			const FVector A = Track.Points[Index];
			const FVector AB = Track.Points[Index + 1] - A;
			const double T = AB.SizeSquared() > UE_DOUBLE_SMALL_NUMBER ? FMath::Clamp(FVector::DotProduct(Location - A, AB) / AB.SizeSquared(), 0.0, 1.0) : 0.0;
			const double Off = FVector::Dist(A + AB * T, Location);
			if (Off < Best)
			{
				Best = Off;
				OutAlong = FMath::Clamp(FMath::Lerp(From, To, T), -Back, Reach);
				OutOff = Off;
			}
		}
	}
	return Best < TNumericLimits<double>::Max();
}

bool FDreamCityVehicleSim::Advance(const FDreamCityAgentHandle& Vehicle, const double Distance, const double Speed)
{
	FDreamCityVehicle* Found = Vehicles.Find(Vehicle);
	if (!Found)
	{
		return false;
	}
	Found->Previous = Found->Place;
	Found->Speed = FMath::Max(Speed, 0.0);
	if (Distance < 0.0)
	{
		// Pushed back: no further than the start of its track.
		Found->Place.Distance = FMath::Max(Found->Place.Distance + Distance, 0.0);
		return true;
	}
	if (!MoveOn(*Found, Distance))
	{
		Vehicles.Remove(Vehicle);
		return false;
	}
	return true;
}

void FDreamCityVehicleSim::WayAhead(const FDreamCityAgentHandle& Vehicle, const double Reach, const double Spacing, TArray<FVector>& OutPoints) const
{
	OutPoints.Reset();
	const FDreamCityVehicle* Found = Vehicles.Find(Vehicle);
	if (!Found || Spacing <= 0.0)
	{
		return;
	}
	TArray<int32, TInlineAllocator<4>> Way;
	WayOf(*Found, Way);
	// As far across as it is drawn now, the whole way on: each point to the right of its track as the track runs there.
	const double Across = AcrossOf(*Found);
	int32 Index = 0;
	double Start = -Found->Place.Distance;
	for (double At = 0.0; At <= Reach; At += Spacing)
	{
		while (Index < Way.Num() && At > Start + Graph->GetTrack(Way[Index]).Length)
		{
			Start += Graph->GetTrack(Way[Index]).Length;
			++Index;
		}
		if (Index >= Way.Num())
		{
			break;
		}
		FVector Along = FVector::ForwardVector;
		const FVector Point = Graph->PointAt(Way[Index], At - Start, &Along);
		OutPoints.Add(Point + FVector(-Along.Y, Along.X, 0.0).GetSafeNormal(UE_DOUBLE_SMALL_NUMBER, FVector::RightVector) * Across);
	}
}

uint32 FDreamCityVehicleSim::Digest() const
{
	uint32 Hash = GetTypeHash(Vehicles.Num());
	Vehicles.ForEach([&Hash](const int32 Slot, const FDreamCityVehicle& Vehicle)
	{
		Hash = HashCombine(Hash, GetTypeHash(Slot));
		Hash = HashCombine(Hash, GetTypeHash(Vehicle.Number));
		Hash = HashCombine(Hash, GetTypeHash(Vehicle.Place.Track));
		Hash = HashCombine(Hash, GetTypeHash(FMath::RoundToInt64(Vehicle.Place.Distance * 100.0)));
		Hash = HashCombine(Hash, GetTypeHash(FMath::RoundToInt64(Vehicle.Speed * 100.0)));
		Hash = HashCombine(Hash, GetTypeHash(Vehicle.NextMovement));
		Hash = HashCombine(Hash, GetTypeHash(Vehicle.Kind));
		Hash = HashCombine(Hash, GetTypeHash(Vehicle.Lamps));
		Hash = HashCombine(Hash, GetTypeHash(Vehicle.Signal));
	});
	return Hash;
}

uint32 FDreamCityVehicleSim::Signature() const
{
	uint32 Hash = HashCombine(GetTypeHash(Graph->GetTracks().Num()), GetTypeHash(Kinds.Num()));
	for (const FDreamCityTrack& Track : Graph->GetTracks())
	{
		Hash = HashCombine(Hash, GetTypeHash(FMath::RoundToInt64(Track.Length)));
	}
	return Hash;
}

namespace DreamCityVehicleSimPrivate
{
	/** What a save of the traffic is: as the vehicles are written changes, so does this. */
	constexpr int32 SavedVersion = 5;

	void SerializePlace(FArchive& Ar, FDreamCityVehiclePlace& Place)
	{
		Ar << Place.Track << Place.Distance << Place.Behind;
	}

	void SerializeVehicle(FArchive& Ar, FDreamCityVehicle& Vehicle)
	{
		Ar << Vehicle.Kind;
		SerializePlace(Ar, Vehicle.Place);
		SerializePlace(Ar, Vehicle.Previous);
		Ar << Vehicle.Speed << Vehicle.Keenness << Vehicle.Acceleration << Vehicle.NextMovement << Vehicle.Standing << Vehicle.Number << Vehicle.bExternal << Vehicle.Command;
		Ar << Vehicle.Offset << Vehicle.PreviousOffset << Vehicle.ChangeWidth << Vehicle.ChangeLeft << Vehicle.ChangedFrom << Vehicle.ChangeDelta << Vehicle.SinceChange;
		FDreamCityVehicleOrders& Orders = Vehicle.Orders;
		Ar << Orders.SpeedFactor << Orders.HeadwayFactor << Orders.Politeness << Orders.ChangeLanes << Orders.bHold << Orders.bLeave << Orders.Side;
		Ar << Orders.PullOver.Track << Orders.PullOver.Distance << Orders.PullOver.Side << Orders.PullOver.Dwell << Orders.PullOver.bHazards;
		FDreamCityTrafficOrders& Own = Vehicle.TrafficOrders;
		Ar << Own.bStay << Own.bStopAtGoal << Own.bHold << Own.bLeave << Own.bKeepLane;
		Ar << Vehicle.GoalTrack << Vehicle.GoalDistance << Vehicle.Route << Vehicle.bArrived << Vehicle.bStoppedAtLine << Vehicle.WaitingSince;
		Ar << Vehicle.Lamps << Vehicle.BrakeSince << Vehicle.Signal << Vehicle.SignalSince << Vehicle.SignalTrack;
		uint8 Stage = uint8(Vehicle.PullStage);
		Ar << Vehicle.Side << Vehicle.PreviousSide << Stage << Vehicle.DwellLeft << Vehicle.bMayMerge << Vehicle.bPullDone;
		uint8 Yield = uint8(Vehicle.Yield);
		Ar << Orders.bPriority << Yield << Vehicle.YieldOnto;
		Ar << Orders.bHazards << Orders.bBeacon << Orders.bKerbLane << Orders.MaxSpeed;
		Vehicle.Yield = EDreamCityYield(FMath::Min<uint8>(Yield, uint8(EDreamCityYield::Stop)));
		Vehicle.PullStage = EDreamCityPullStage(FMath::Min<uint8>(Stage, uint8(EDreamCityPullStage::Merging)));
	}
}

bool FDreamCityVehicleSim::Serialize(FArchive& Ar)
{
	using namespace DreamCityVehicleSimPrivate;
	int32 Version = SavedVersion;
	uint32 Written = Signature();
	Ar << Version << Written;
	if (Ar.IsLoading() && (Ar.IsError() || Version != SavedVersion || Written != Signature()))
	{
		return false;
	}
	// Loading, all of it read aside first: none of it taken where any is amiss.
	TDreamCityAgentPool<FDreamCityVehicle> ReadVehicles;
	uint32 ReadMade = Made;
	double ReadTime = Time;
	uint32 State = Random.GetState();
	TArray<int32> ReadCandidates;
	TArray<double> ReadLengths;
	TArray<FVector> ReadGatheredAt;
	int32 ReadTarget = Target;
	const bool bLoading = Ar.IsLoading();
	TDreamCityAgentPool<FDreamCityVehicle>& Pool = bLoading ? ReadVehicles : Vehicles;
	const int32 Tracks = Graph->GetTracks().Num();
	const auto IsTrack = [Tracks](const int32 Track, const bool bNone)
	{
		return (bNone && Track == INDEX_NONE) || (Track >= 0 && Track < Tracks);
	};
	Pool.Serialize(Ar, [&](FArchive& Each, FDreamCityVehicle& Vehicle)
	{
		SerializeVehicle(Each, Vehicle);
		bool bSound = Vehicle.Kind >= 0 && Vehicle.Kind < Kinds.Num() && IsTrack(Vehicle.Place.Track, false) && IsTrack(Vehicle.Previous.Track, true)
			&& IsTrack(Vehicle.Place.Behind, true) && IsTrack(Vehicle.Previous.Behind, true) && IsTrack(Vehicle.NextMovement, true)
			&& IsTrack(Vehicle.ChangedFrom, true) && IsTrack(Vehicle.GoalTrack, true) && IsTrack(Vehicle.SignalTrack, true)
			&& Vehicle.Signal >= -1 && Vehicle.Signal <= 1;
		for (const int32 Track : Vehicle.Route)
		{
			bSound &= IsTrack(Track, false);
		}
		if (!bSound)
		{
			Each.SetError();
		}
	});
	Ar << (bLoading ? ReadMade : Made) << (bLoading ? ReadTime : Time) << State;
	Ar << (bLoading ? ReadCandidates : Candidates) << (bLoading ? ReadLengths : CandidateLengths) << (bLoading ? ReadGatheredAt : GatheredAt) << (bLoading ? ReadTarget : Target);
	if (!bLoading)
	{
		return !Ar.IsError();
	}
	bool bSound = !Ar.IsError() && ReadCandidates.Num() == ReadLengths.Num();
	for (const int32 Track : ReadCandidates)
	{
		bSound &= IsTrack(Track, false);
	}
	if (!bSound)
	{
		return false;
	}
	Vehicles = MoveTemp(ReadVehicles);
	Made = ReadMade;
	Time = ReadTime;
	Random.SetState(State);
	Candidates = MoveTemp(ReadCandidates);
	CandidateLengths = MoveTemp(ReadLengths);
	GatheredAt = MoveTemp(ReadGatheredAt);
	Target = ReadTarget;
	// Each track's vehicles in order, as a step leaves them, for what is asked of the traffic before its next.
	Sort();
	return true;
}
