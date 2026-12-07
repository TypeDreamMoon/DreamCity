// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityTrafficComponent.h"
#include "DreamCityLeaves.h"

#include "DreamCityAgentsSettings.h"
#include "DreamCityAgentsStats.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityDirection.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityHatching.h"
#include "DrawDebugHelpers.h"
#include "DreamCityLife.h"
#include "DreamCityLayout.h"
#include "DreamCityCrossings.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityNight.h"
#include "DreamCityRoadSurface.h"
#include "DreamCityRandom.h"
#include "DreamCityRegionState.h"
#include "DreamCityTrafficTrails.h"
#include "DreamCityTrainsComponent.h"
#include "DreamCityTransit.h"
#include "DreamCityVehicle.h"
#include "DreamCityVehicleBehaviour.h"
#include "DreamCityCity.h"
#include "DreamCityPlaces.h"
#include "DreamCityVehicleLook.h"
#include "DreamCityVehicleSim.h"
#include "Engine/CollisionProfile.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "Misc/ScopeExit.h"
#include "VisualLogger/VisualLogger.h"
#include "GameFramework/Character.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "StateTree.h"

namespace DreamCityTrafficComponentPrivate
{
	/** What the traffic's own part of a save is: as it is written changes, so does this. */
	constexpr int32 MovingVersion = 1;

	/** What a vehicle is drawn with when the traffic names none: the engine's cube, stretched to a car. */
	const TCHAR* const BoxMesh = TEXT("/Engine/BasicShapes/Cube.Cube");
	const FVector BoxSize(450.0, 180.0, 150.0);

	/** The boxes a line runs where no type of its role is named: a bus's size, and a tram's. */
	const FVector BusBoxSize(1100.0, 250.0, 300.0);
	const FVector TramBoxSize(1600.0, 240.0, 340.0);

	/** A line's vehicle has come to its stop where it stands with its front this near it, going no faster, cm and cm/s. */
	constexpr double AtStop = 300.0;
	constexpr double StoppedSpeed = 30.0;

	/** Where an instance drawing nothing waits: far below, too small to see. */
	const FTransform Hidden(FQuat::Identity, FVector(0.0, 0.0, -1.0e7), FVector(0.001));

	/** What a traffic light's lamp lit is drawn with when the traffic names nothing: the street kit's disc, in the plugin's
	 *  lit green, yellow and red. */
	const TCHAR* const LampMesh = TEXT("/DreamCity/Kits/Street/SM_SignalLamp.SM_SignalLamp");
	const TCHAR* const LampMaterials[] = {
		TEXT("/DreamCity/Materials/Streets/MI_SignalGreen.MI_SignalGreen"),
		TEXT("/DreamCity/Materials/Streets/MI_SignalYellow.MI_SignalYellow"),
		TEXT("/DreamCity/Materials/Streets/MI_SignalRed.MI_SignalRed"),
	};

	/** km/h to cm/s. */
	double PerSecond(const double KilometresAnHour)
	{
		return KilometresAnHour / 3.6 * 100.0;
	}

	/** A body slower than this stands, cm/s. */
	constexpr double StandingSpeed = 50.0;

	/** A body this near its way, cm, and facing along it, may be put back on its lane. */
	constexpr double OnItsWay = 60.0;
	constexpr double FacingItsWay = 0.95;

	/** A body turned further than this from its way -- the cosine of the angle -- has lost it. */
	constexpr double TurnedFromItsWay = 0.5;

	/** A body told to go at least this fast, cm/s, given at least this much throttle, and standing, this long, s, is up against
	 *  what the traffic does not know of. */
	constexpr double PressedCommand = 100.0;
	constexpr float PressedThrottle = 0.5f;
	constexpr double PressedTime = 2.0;
	/** Slower than this, cm/s, such a body goes nowhere: one creeping on -- over a kerb, along one -- is still going. */
	constexpr double PressedSpeed = 10.0;
	/** Nor one that only crawls -- slower than this, cm/s, and than this share of what it is told -- this long, s: over a kerb it
	 *  is soon over, scraping along a wall or against another body it would crawl on for ever. */
	constexpr double CrawlSpeed = 30.0;
	constexpr double CrawlShare = 0.25;
	constexpr double CrawlTime = 5.0;

	/** A body slows for a bend it cannot turn at its speed by this, cm/s², and never below BendLeast, cm/s, for one tighter
	 *  than its wheels turn at all. */
	constexpr double BendBraking = 300.0;
	constexpr double BendLeast = 150.0;

	/** How far from a lane something may stand and still be in it: its height above the road and some of the lane's width, cm. */
	constexpr double InALane = 300.0;

	/** What stands in the way is stopped short of as high as this over the road, cm: a lamp's arm higher is driven under. */
	constexpr double VehicleHeight = 400.0;

	/** Parking spots are found by cells of the ground this wide, cm; and gathered again round players that moved this far. */
	constexpr double SpotCell = 5000.0;
	constexpr double RegatherSpots = 2000.0;

	/** How near a parked car what comes up against it is, cm. */
	constexpr double TouchMargin = 20.0;

	/** How often the people about a vehicle with its siren on hear it, s; and how far from where it was sent a vehicle is
	 *  made at most, as a share of its spawn radius more than it, cm. */
	constexpr double SirenHeardEvery = 1.5;
	constexpr double DispatchFarther = 1.5;

	/** Where the library's behaviour for each duty is, None's none (Traffic.md, Duties). */
	const TCHAR* DutyBehaviourPath(const EDreamCityDuty Duty)
	{
		switch (Duty)
		{
		case EDreamCityDuty::Delivery:
			return TEXT("/DreamCity/Behaviours/Duties/ST_Delivery.ST_Delivery");
		case EDreamCityDuty::Sweeper:
			return TEXT("/DreamCity/Behaviours/Duties/ST_Sweeper.ST_Sweeper");
		case EDreamCityDuty::Freight:
			return TEXT("/DreamCity/Behaviours/Duties/ST_Freight.ST_Freight");
		case EDreamCityDuty::Emergency:
			return TEXT("/DreamCity/Behaviours/Duties/ST_Emergency.ST_Emergency");
		case EDreamCityDuty::Patrol:
			return TEXT("/DreamCity/Behaviours/Duties/ST_Patrol.ST_Patrol");
		default:
			return nullptr;
		}
	}

	/** A duty's letter, over its vehicles under DreamCity.Life.Debug. */
	const TCHAR* DutyLetter(const EDreamCityDuty Duty)
	{
		switch (Duty)
		{
		case EDreamCityDuty::Delivery:
			return TEXT("D");
		case EDreamCityDuty::Sweeper:
			return TEXT("S");
		case EDreamCityDuty::Freight:
			return TEXT("F");
		case EDreamCityDuty::Emergency:
			return TEXT("E");
		case EDreamCityDuty::Patrol:
			return TEXT("B");
		default:
			return TEXT("");
		}
	}

	FIntPoint SpotCellOf(const FVector& Location)
	{
		return FIntPoint(FMath::FloorToInt32(Location.X / SpotCell), FMath::FloorToInt32(Location.Y / SpotCell));
	}

	FDreamCityPID SpeedController(const double Response, const double BuildUp)
	{
		FDreamCityPID Out;
		Out.Proportional = Response;
		Out.Integral = BuildUp;
		return Out;
	}

	IDreamCityTrafficVehicle* AsVehicle(AActor* Actor)
	{
		return Cast<IDreamCityTrafficVehicle>(Actor);
	}

	FVector BodyVelocity(AActor* Actor)
	{
		IDreamCityTrafficVehicle* Vehicle = AsVehicle(Actor);
		UPrimitiveComponent* Body = Vehicle ? Vehicle->GetTrafficBody() : nullptr;
		return Body && Body->IsSimulatingPhysics() ? Body->GetPhysicsLinearVelocity() : FVector::ZeroVector;
	}

	/** What the traffic tells a line's bus or tram on its way to its next stop: it stays however far from the players, stops at
	 *  the stop and keeps to its lane but where its way moves over. */
	FDreamCityTrafficOrders LineOrders()
	{
		FDreamCityTrafficOrders Orders;
		Orders.bStay = true;
		Orders.bStopAtGoal = true;
		Orders.bKeepLane = true;
		return Orders;
	}
}

/** What the traffic asks where its vehicles decide, while any has a behaviour: the vehicle's behaviour, where it has a rule
 *  for it; else the game's policy, or the traffic's own. */
class FDreamCityVehicleBehaviourPolicy : public IDreamCityTrafficPolicy
{
public:
	FDreamCityVehicleBehaviourPolicy(UDreamCityTrafficComponent* InOwner, TSharedPtr<IDreamCityTrafficPolicy> InGame)
		: Owner(InOwner)
		, Game(MoveTemp(InGame))
	{
	}

	virtual int32 ChooseTurn(const FDreamCityVehicleSim& Traffic, const FDreamCityTurnChoice& Choice, FDreamCityRandom& Random) override
	{
		if (UDreamCityTrafficComponent* Component = Owner.Get(); Component && Choice.Vehicle)
		{
			const int32 Chosen = Component->ChooseTurnByBehaviour(Traffic, Choice, Random);
			if (Choice.Movements.IsValidIndex(Chosen))
			{
				return Chosen;
			}
		}
		return Game ? Game->ChooseTurn(Traffic, Choice, Random) : Own.ChooseTurn(Traffic, Choice, Random);
	}

private:
	TWeakObjectPtr<UDreamCityTrafficComponent> Owner;
	TSharedPtr<IDreamCityTrafficPolicy> Game;
	FDreamCityTrafficPolicy Own;
};

UDreamCityTrafficComponent::UDreamCityTrafficComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	// Before the physics step, not beside it as a component ticks unless told: all it does to its vehicles -- made bodies, put
	// away, mended, made, gone -- is done before the step starts, for a Chaos vehicle's physics made again is what the engine's
	// vehicle code, driving it on the physics thread, reads as it goes; and the inputs it gives them drive this frame's step.
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
	bTickInEditor = false;

	// Fewer about at night; more by the offices and works as they open and close.
	{
		FDreamCityDensityRule& Rule = DensityRules.AddDefaulted_GetRef();
		Rule.FromHour = 22.0f;
		Rule.ToHour = 6.0f;
		Rule.Uses = {};
		Rule.DensityScale = 0.3f;
	}
	{
		FDreamCityDensityRule& Rule = DensityRules.AddDefaulted_GetRef();
		Rule.FromHour = 7.0f;
		Rule.ToHour = 9.0f;
		Rule.Uses = TArray<FName>{ TEXT("Office"), TEXT("Industry") };
		Rule.DensityScale = 1.4f;
	}
	{
		FDreamCityDensityRule& Rule = DensityRules.AddDefaulted_GetRef();
		Rule.FromHour = 17.0f;
		Rule.ToHour = 19.0f;
		Rule.Uses = TArray<FName>{ TEXT("Office"), TEXT("Industry") };
		Rule.DensityScale = 1.4f;
	}
}

UDreamCityData* UDreamCityTrafficComponent::SourceCity() const
{
	if (City)
	{
		return City;
	}
	const ADreamCityActor* Owner = Cast<ADreamCityActor>(GetOwner());
	return Owner ? Owner->City.Get() : nullptr;
}

int32 UDreamCityTrafficComponent::NumVehicles() const
{
	return Sim ? Sim->GetVehicles().Num() : 0;
}

void UDreamCityTrafficComponent::Restart()
{
	Discard();
}

void UDreamCityTrafficComponent::SetPolicy(TSharedPtr<IDreamCityTrafficPolicy> InPolicy)
{
	Policy = MoveTemp(InPolicy);
	if (Sim)
	{
		InstallPolicy();
	}
}

void UDreamCityTrafficComponent::SetViewers(TArray<FDreamCityViewer> InViewers)
{
	GivenViewers = MoveTemp(InViewers);
}

void UDreamCityTrafficComponent::ClearViewers()
{
	GivenViewers.Reset();
}

void UDreamCityTrafficComponent::SetOtherObstacles(TArray<FDreamCityObstacle> InObstacles)
{
	OtherObstacles = MoveTemp(InObstacles);
}

void UDreamCityTrafficComponent::SetClosedRoads(const UObject* Source, TArray<FDreamCityId> SubEdges)
{
	const TObjectKey<UObject> Key(Source);
	const TArray<FDreamCityId>* Was = ClosedRoads.Find(Key);
	if (SubEdges.IsEmpty() ? !Was : Was && *Was == SubEdges)
	{
		return;
	}
	if (SubEdges.IsEmpty())
	{
		ClosedRoads.Remove(Key);
	}
	else
	{
		ClosedRoads.Add(Key, MoveTemp(SubEdges));
	}
	// Told again, now.
	bShutTold = false;
	TendShut();
}

TArray<FDreamCityId> UDreamCityTrafficComponent::GetClosedRoads() const
{
	TArray<FDreamCityId> Out;
	for (const TPair<TObjectKey<UObject>, TArray<FDreamCityId>>& Each : ClosedRoads)
	{
		for (const FDreamCityId& Road : Each.Value)
		{
			Out.AddUnique(Road);
		}
	}
	return Out;
}

void UDreamCityTrafficComponent::GetMovers(TArray<FDreamCityMover>& Out) const
{
	using namespace DreamCityTrafficComponentPrivate;
	if (!Sim)
	{
		return;
	}
	for (int32 Slot = 0; Slot < Near.Num(); ++Slot)
	{
		const FNear& Body = Near[Slot];
		AActor* Actor = Body.Actor.Get();
		if (!Actor || Body.Mode == EDreamCityVehicleMode::Stored || !Sim->GetVehicles().IsAlive(Slot))
		{
			continue;
		}
		// A body where it is; one the traffic moves where the traffic has it, at its step, whatever the frame.
		FDreamCityMover& Mover = Out.AddDefaulted_GetRef();
		const bool bBody = Body.Mode == EDreamCityVehicleMode::Physics;
		Mover.Actor = Actor;
		Mover.Ground = bBody ? GroundOf(*Actor) : Sim->TransformOf(Slot, 1.0);
		Mover.HalfSize = KindSizes[Body.Kind] * 0.5;
		Mover.Velocity = bBody ? BodyVelocity(Actor) : Mover.Ground.GetUnitAxis(EAxis::X) * Sim->GetVehicles()[Slot].Speed;
	}
	for (const FLoose& Body : Loose)
	{
		if (AActor* Actor = Body.Actor.Get())
		{
			FDreamCityMover& Mover = Out.AddDefaulted_GetRef();
			Mover.Actor = Actor;
			Mover.Ground = GroundOf(*Actor);
			Mover.HalfSize = KindSizes[Body.Kind] * 0.5;
			Mover.Velocity = BodyVelocity(Actor);
		}
	}
	for (const TPair<TWeakObjectPtr<AActor>, int32>& Car : ParkedActors)
	{
		if (AActor* Actor = Car.Key.Get())
		{
			FDreamCityMover& Mover = Out.AddDefaulted_GetRef();
			Mover.Actor = Actor;
			Mover.Ground = SpotFrames[Car.Value];
			Mover.HalfSize = KindSizes[Parked[Car.Value].Kind] * 0.5;
		}
	}
}

void UDreamCityTrafficComponent::Discard()
{
	// The actors made go with the traffic, but for those a player took: those are the player's now.
	TSet<AActor*> Taken;
	for (const FLoose& Body : Loose)
	{
		if (Body.bTaken)
		{
			Taken.Add(Body.Actor.Get());
		}
	}
	for (AActor* Made : MadeActors)
	{
		if (IsValid(Made) && !Taken.Contains(Made))
		{
			Made->Destroy();
		}
	}
	// The behaviours end first: their vehicles are still there as they do.
	Brains.End();
	SlotsByNumber.Reset();
	Unstarted.Reset();
	KindTypes.Reset();
	TrackRanks.Reset();
	SweptAt.Reset();
	LanesWithin.Reset();
	KindDuties.Reset();
	KindZones.Reset();
	DutyBehaviours.Reset();
	DutyRules.Reset();
	Calls.Reset();
	Swept.Reset();
	SpotLanes.Reset();
	SpotAlongs.Reset();
	Slides.Reset();
	Leaving.Reset();
	Parkings.Reset();
	OnDuty.Reset();
	NextEmergency = -1.0;
	CrashCalls.Reset();
	Dispatched = 0;
	LineVehicles.Reset();
	ThinkSteps = 0;
	MadeActors.Reset();
	Near.Reset();
	Loose.Reset();
	Pool.Reset();
	KindMeshes.Reset();
	KindSizes.Reset();
	KindClasses.Reset();
	KindPalettes.Reset();
	KindLiveries.Reset();
	KindLooks.Reset();
	Looks.Reset();
	SentLooks.Reset();
	PaintKept.Reset();
	SpotLooks.Reset();
	bHeadlights = false;
	bHeadlightsChanged = false;
	for (UInstancedStaticMeshComponent* Mesh : Meshes)
	{
		if (IsValid(Mesh))
		{
			Mesh->DestroyComponent();
		}
	}
	Meshes.Reset();
	for (UInstancedStaticMeshComponent* Lamps : LampMeshes)
	{
		if (IsValid(Lamps))
		{
			Lamps->DestroyComponent();
		}
	}
	LampMeshes.Reset();
	SignalHeads.Reset();
	SignalsShown.Reset();
	MeshPlacements.Reset();
	Placed.Reset();
	Drawn.Reset();
	Spare.Reset();
	Sim.Reset();
	PreparedCity.Reset();
	PreparedRevision = INDEX_NONE;
	bPopulated = false;
	bShutTold = false;
	Places.Reset();
	TripsByNumber.Reset();
	NextToSend = 0;
	DensityHeld.Reset();
	bDensityMade = false;
	if (bDensityTask)
	{
		DensityTask.Wait();
		bDensityTask = false;
	}
	DensityHour = -1.0;
	SpotUses.Reset();
	ParkedHour = -1.0;
	Parked.Reset();
	SpotFrames.Reset();
	SpotCells.Reset();
	ParkedNear.Reset();
	ParkedGatheredAt.Reset();
	ParkedActors.Reset();
}

bool UDreamCityTrafficComponent::Prepare()
{
	using namespace DreamCityTrafficComponentPrivate;
	Discard();
	UDreamCityData* Data = SourceCity();
	if (!Data || Data->Traffic.Lanes.IsEmpty())
	{
		return false;
	}
	const FDreamCityAgentGraphs Graphs = DreamCity::Agents::GraphsOf(*Data);
	const FDreamCityLaneGraph& Graph = *Graphs.Lanes;

	// Each lane's limit by its road's class; a movement's, the slower of the lanes it joins.
	const auto LimitOfRank = [this](const int32 Rank)
	{
		return SpeedLimits.IsEmpty() ? PerSecond(50.0) : PerSecond(SpeedLimits[FMath::Clamp(Rank, 0, SpeedLimits.Num() - 1)]);
	};
	TArray<double> Limits;
	Limits.Init(0.0, Graph.GetTracks().Num());
	TrackRanks.Init(1, Graph.GetTracks().Num());
	TArray<bool> Controlled;
	Controlled.Init(false, Graph.NumLanes());
	// And how each comes into a junction, for the junctions no lights run.
	TArray<FDreamCityLaneRule> LaneRules;
	LaneRules.SetNum(Graph.NumLanes());
	for (int32 Track = 0; Track < Graph.NumLanes(); ++Track)
	{
		const int32 SubEdge = Data->Network.FindSubEdge(Data->Traffic.Lanes[Track].SubEdge);
		const FDreamCityBakedRoadClass* Class = SubEdge == INDEX_NONE ? nullptr : Data->FindRoadClass(Data->Network.SubEdges[SubEdge].Class);
		TrackRanks[Track] = Class ? Class->Rank : 1;
		// A class's own limit, a freeway's, over its rank's.
		Limits[Track] = Class && Class->Speed > 0.0 ? PerSecond(Class->Speed) : LimitOfRank(TrackRanks[Track]);
		Controlled[Track] = Class && Class->bControlled;
		LaneRules[Track].bFreeway = Controlled[Track];
		LaneRules[Track].Control = Class ? Class->Control : EDreamCityControl::Auto;
		LaneRules[Track].Rank = TrackRanks[Track];
		LaneRules[Track].bRing = SubEdge != INDEX_NONE && Data->Network.SubEdges[SubEdge].bRoundabout;
	}
	for (int32 Track = Graph.NumLanes(); Track < Graph.GetTracks().Num(); ++Track)
	{
		const TConstArrayView<int32> From = Graph.PreviousOf(Track);
		const TConstArrayView<int32> To = Graph.NextOf(Track);
		Limits[Track] = From.IsEmpty() || To.IsEmpty() ? LimitOfRank(1) : FMath::Min(Limits[From[0]], Limits[To[0]]);
		TrackRanks[Track] = From.IsEmpty() ? 1 : TrackRanks[From[0]];
	}

	// The kinds, each sized and stood on the road by its mesh's bounds: the cars by their weights, and the buses and trams for
	// the lines alone; a box when none of a role is named.
	TArray<FDreamCityVehicleKind> Kinds;
	TArray<int32> BusKinds;
	TArray<int32> TramKinds;
	for (int32 TypeIndex = 0; TypeIndex < Vehicles.Num(); ++TypeIndex)
	{
		const FDreamCityVehicleType& Type = Vehicles[TypeIndex];
		// One sent, or kept as many as it says, comes whatever its weight; and never of the traffic's own choosing.
		const bool bMadeAside = Type.Role == EDreamCityVehicleRole::Car && (Type.Duty == EDreamCityDuty::Emergency || Type.Duty == EDreamCityDuty::Patrol);
		if (!Type.Mesh || (Type.Weight <= 0.0f && Type.Role == EDreamCityVehicleRole::Car && !bMadeAside))
		{
			continue;
		}
		KindTypes.Add(TypeIndex);
		const FBox Box = Type.Mesh->GetBoundingBox();
		FDreamCityVehicleKind& Kind = Kinds.AddDefaulted_GetRef();
		Kind.Length = FMath::Max(Box.GetSize().X, 50.0);
		Kind.Width = FMath::Max(Box.GetSize().Y, 50.0);
		Kind.Weight = bMadeAside ? 0.0 : Type.Weight;
		Kind.bBus = Type.Role != EDreamCityVehicleRole::Car;
		if (Kind.bBus)
		{
			(Type.Role == EDreamCityVehicleRole::Bus ? BusKinds : TramKinds).Add(Kinds.Num() - 1);
		}
		KindMeshes.Add(Type.Mesh);
		KindSizes.Add(FVector(Kind.Length, Kind.Width, FMath::Max(Box.GetSize().Z, 50.0)));
		KindClasses.Add(Type.Actor && Type.Actor->ImplementsInterface(UDreamCityTrafficVehicle::StaticClass()) ? Type.Actor : TSubclassOf<AActor>(ADreamCityVehicle::StaticClass()));
		MeshPlacements.Add(FTransform(FQuat::Identity, FVector(-Box.GetCenter().X, -Box.GetCenter().Y, -Box.Min.Z)));
	}
	const auto AddBox = [&](const FVector& Size, const bool bBus)
	{
		UStaticMesh* Box = LoadObject<UStaticMesh>(nullptr, BoxMesh);
		if (!Box)
		{
			return false;
		}
		FDreamCityVehicleKind& Kind = Kinds.AddDefaulted_GetRef();
		Kind.Length = Size.X;
		Kind.Width = Size.Y;
		Kind.bBus = bBus;
		KindTypes.Add(INDEX_NONE);
		KindMeshes.Add(Box);
		KindSizes.Add(Size);
		KindClasses.Add(ADreamCityVehicle::StaticClass());
		// The cube is a metre each way about its middle.
		MeshPlacements.Add(FTransform(FQuat::Identity, FVector(0.0, 0.0, Size.Z * 0.5), Size / 100.0));
		return true;
	};
	if (!Kinds.ContainsByPredicate([](const FDreamCityVehicleKind& Kind) { return !Kind.bBus; }) && !AddBox(BoxSize, false))
	{
		return false;
	}
	for (const bool bTram : { false, true })
	{
		TArray<int32>& Of = bTram ? TramKinds : BusKinds;
		if (Of.IsEmpty() && Data->Traffic.Lines.ContainsByPredicate([bTram](const FDreamCityLine& Line) { return Line.bTram == bTram; }) && AddBox(bTram ? TramBoxSize : BusBoxSize, true))
		{
			Of.Add(Kinds.Num() - 1);
		}
	}
	// Each line's, of its role's kinds in turn.
	TArray<int32> LineKinds;
	for (int32 Line = 0; Line < Data->Traffic.Lines.Num(); ++Line)
	{
		const TArray<int32>& Of = Data->Traffic.Lines[Line].bTram ? TramKinds : BusKinds;
		LineKinds.Add(Of.IsEmpty() ? INDEX_NONE : Of[Line % Of.Num()]);
	}
	Pool.SetNum(Kinds.Num());

	// Each kind's duty and zone, and the library's behaviour for its duty where its type gives none (Traffic.md, Duties).
	for (int32 Kind = 0; Kind < Kinds.Num(); ++Kind)
	{
		const FDreamCityVehicleType* Type = KindTypes.IsValidIndex(Kind) && Vehicles.IsValidIndex(KindTypes[Kind]) ? &Vehicles[KindTypes[Kind]] : nullptr;
		const EDreamCityDuty Duty = Type && Type->Role == EDreamCityVehicleRole::Car ? Type->Duty : EDreamCityDuty::None;
		KindDuties.Add(Duty);
		KindZones.Add(Type && Duty == EDreamCityDuty::Patrol ? Type->Zone : NAME_None);
		FStateTreeReference& Default = DutyBehaviours.AddDefaulted_GetRef();
		if (const TCHAR* Path = DutyBehaviourPath(Duty); Path && !(Type && Type->Behaviour.IsValid()))
		{
			if (UStateTree* Tree = LoadObject<UStateTree>(nullptr, Path))
			{
				Default.SetStateTree(Tree);
			}
			else
			{
				UE_LOG(LogDreamCityAgents, Warning, TEXT("DCL1016: %s has no behaviour for its duty at %s; its vehicles drive as the traffic does"), *GetPathName(), Path);
			}
		}
	}
	// How often each duty comes by the hour, a factor of its type's weight (Traffic.md, Duties).
	DutyRules.Reset();
	if (bDutyDensity)
	{
		const auto AddRule = [this](const float From, const float To, const TMap<EDreamCityDuty, float>& Factors)
		{
			FDreamCityDensityRule Rule;
			Rule.FromHour = From;
			Rule.ToHour = To;
			Rule.TypeWeights.Init(1.0f, Vehicles.Num());
			bool bAny = false;
			for (int32 TypeIndex = 0; TypeIndex < Vehicles.Num(); ++TypeIndex)
			{
				if (const float* Factor = Factors.Find(Vehicles[TypeIndex].Duty); Factor && Vehicles[TypeIndex].Role == EDreamCityVehicleRole::Car)
				{
					Rule.TypeWeights[TypeIndex] = *Factor;
					bAny = true;
				}
			}
			if (bAny)
			{
				DutyRules.Add(MoveTemp(Rule));
			}
		};
		AddRule(6.0f, 11.0f, { { EDreamCityDuty::Delivery, 2.0f } });
		AddRule(22.0f, 6.0f, { { EDreamCityDuty::Delivery, 0.3f }, { EDreamCityDuty::Freight, 1.5f } });
		AddRule(7.0f, 22.0f, { { EDreamCityDuty::Sweeper, 0.02f } });
	}
	DutySeed = DreamCity::SeedFor(DreamCity::SeedFor(uint64(Seed), TEXT("traffic")), TEXT("duties"));

	// Each vehicle carries its look (DreamCityVehicleLook.h), an instance as its custom data: painted from its kind's palette
	// -- its own, else the traffic's -- or in its livery, a bus's and a tram's unless it says, the box's from the traffic's.
	// But a vehicle of a kind that carries none, whose materials read their instances their own way -- told so, or left to its
	// mesh's materials, none of which draws with the vehicle function.
	for (int32 Kind = 0; Kind < KindMeshes.Num(); ++Kind)
	{
		const FDreamCityVehicleType* Type = KindTypes.IsValidIndex(Kind) && Vehicles.IsValidIndex(KindTypes[Kind]) ? &Vehicles[KindTypes[Kind]] : nullptr;
		const EDreamCityVehiclePaintRule Rule = Type ? Type->Paint : EDreamCityVehiclePaintRule::Auto;
		const bool bLine = Type && Type->Role != EDreamCityVehicleRole::Car;
		KindLiveries.Add(Rule == EDreamCityVehiclePaintRule::Livery || (Rule == EDreamCityVehiclePaintRule::Auto && bLine));
		KindPalettes.Add(Type && !Type->Paints.IsEmpty() ? Type->Paints : Paints);
		const EDreamCityVehicleLookRule Look = Type ? Type->Look : EDreamCityVehicleLookRule::DreamCity;
		KindLooks.Add(Look == EDreamCityVehicleLookRule::DreamCity
			|| (Look == EDreamCityVehicleLookRule::Auto && KindMeshes[Kind] && DreamCity::Traffic::ReadsVehicleLook(*KindMeshes[Kind])));
	}
	for (int32 Kind = 0; Kind < KindMeshes.Num(); ++Kind)
	{
		UInstancedStaticMeshComponent* Mesh = NewObject<UInstancedStaticMeshComponent>(GetOwner() ? static_cast<UObject*>(GetOwner()) : this, NAME_None, RF_Transient);
		Mesh->SetupAttachment(this);
		// The lanes are in the world's coordinates, wherever the component is.
		Mesh->SetAbsolute(true, true, true);
		Mesh->SetWorldTransform(FTransform::Identity);
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetStaticMesh(KindMeshes[Kind]);
		Mesh->SetNumCustomDataFloats(CarriesLook(Kind) ? DreamCity::Traffic::VehicleLookFloats : 0);
		Mesh->RegisterComponent();
		Meshes.Add(Mesh);
	}
	Placed.SetNum(Meshes.Num());
	Sent.Reset();
	Spare.SetNum(Meshes.Num());
	Looks.SetNum(Meshes.Num());
	SentLooks.SetNum(Meshes.Num());

	const uint64 TrafficSeed = DreamCity::SeedFor(Data->SeedRoot, *FString::Printf(TEXT("traffic/%d"), Seed));
	PaintSeed = DreamCity::SeedFor(TrafficSeed, TEXT("paint"));
	Sim = MakeUnique<FDreamCityVehicleSim>(Graphs.Lanes.ToSharedRef(), MoveTemp(Limits), MoveTemp(Kinds), MakeSettings(*Data), TrafficSeed, MoveTemp(Controlled),
		MoveTemp(LaneRules), Data->JunctionControls);
	// The crossings' places, kept clear for their people, whether a crowd walks them or not.
	if (Graphs.Crossings && Graphs.Walks)
	{
		Sim->SetKeepClear(Graphs.Crossings->KeepClear(*Graphs.Walks));
	}
	// Where nobody pulls over besides: at each stop of the lines', its box -- or a bus's length back from where its front stands.
	{
		TArray<FDreamCityTrackSpan> NoStop;
		for (const FDreamCityLine& Line : Data->Traffic.Lines)
		{
			for (const FDreamCityLineStop& Stop : Line.Stops)
			{
				if (Graphs.Lanes->GetTracks().IsValidIndex(Stop.Lane))
				{
					NoStop.Add({ Stop.Lane, Stop.Distance - FMath::Max(double(Line.StopBox), 1200.0), Stop.Distance + DreamCity::Hatching::StopBoxAhead });
				}
			}
		}
		Sim->SetNoStopping(NoStop);
		// And by an unbroken yellow line along the kerb, the whole of each lane of a road whose class paints one: by a broken one
		// people stop, if not for long.
		TArray<FDreamCityTrackSpan> Lines;
		for (int32 Track = 0; Track < Graphs.Lanes->NumLanes(); ++Track)
		{
			const int32 SubEdge = Data->Network.FindSubEdge(Data->Traffic.Lanes[Track].SubEdge);
			const FDreamCityBakedRoadClass* Class = SubEdge == INDEX_NONE ? nullptr : Data->FindRoadClass(Data->Network.SubEdges[SubEdge].Class);
			if (Class && Class->NoParking == uint8(EDreamCityNoParking::Solid))
			{
				Lines.Add({ Track, 0.0, Graphs.Lanes->GetTrack(Track).Length });
			}
		}
		Sim->SetNoStoppingLines(Lines);
	}
	// The lines' buses and trams, there before any car is.
	PlaceLines(*Data, LineKinds);

	// Where each lane of a road crosses a rail line on the ground, the line it stops at while the crossing is closed: a metre
	// short of the corridor's near wall, as far along the lane as the angle between them makes that. What is past it when
	// the crossing closes goes on over.
	CrossingStops.Reset();
	for (int32 Index = 0; Index < Data->Transit.Crossings.Num(); ++Index)
	{
		const FDreamCityLevelCrossing& Crossing = Data->Transit.Crossings[Index];
		if (!Data->Transit.Lines.IsValidIndex(Crossing.Line))
		{
			continue;
		}
		const FDreamCityRail& Rail = Data->Transit.Lines[Crossing.Line];
		FVector LineWay;
		DreamCity::Transit::PointAt(Rail, Crossing.Along, &LineWay);
		for (int32 Track = 0; Track < Graph.NumLanes(); ++Track)
		{
			if (Data->Traffic.Lanes[Track].SubEdge != Crossing.Road)
			{
				continue;
			}
			const FDreamCityTrack& Lane = Graph.GetTrack(Track);
			double Best = TNumericLimits<double>::Max();
			double At = 0.0;
			FVector2D Way = FVector2D::UnitX();
			for (int32 Point = 0; Point + 1 < Lane.Points.Num(); ++Point)
			{
				const FVector Closest = FMath::ClosestPointOnSegment(Crossing.Point, Lane.Points[Point], Lane.Points[Point + 1]);
				if (FVector::DistSquared2D(Closest, Crossing.Point) < Best)
				{
					Best = FVector::DistSquared2D(Closest, Crossing.Point);
					At = Lane.Distances[Point] + FVector::Dist(Lane.Points[Point], Closest);
					Way = FVector2D(Lane.Points[Point + 1] - Lane.Points[Point]).GetSafeNormal();
				}
			}
			const double Sine = FMath::Max(FMath::Abs(FVector2D::CrossProduct(Way, FVector2D(LineWay).GetSafeNormal())), FMath::Sin(UE_DOUBLE_PI / 8.0));
			const double Half = DreamCity::Transit::CorridorHalfWidth(Rail) / Sine;
			FCrossingStop& Stop = CrossingStops.AddDefaulted_GetRef();
			Stop.Crossing = Index;
			Stop.Track = Track;
			Stop.Distance = At - Half - 100.0;
			Stop.Length = 10.0;
		}
	}
	Places = Graphs.Places;
	TripSeed = DreamCity::SeedFor(TrafficSeed, TEXT("trips"));
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this);
	if (Agents)
	{
		Sim->SetTime(Agents->GetTime());
		PreparedRound = Agents->GetRound();
		SeenJump = Agents->GetTimeJump().Serial;
	}
	if (HasBehaviours())
	{
		Brains.Begin(*this, EDreamCityAgentKind::Vehicle, Data, Agents, TrafficSeed);
	}
	InstallPolicy();
	Clock = FDreamCityFixedStep();
	Clock.Step = 1.0 / FMath::Clamp(StepRate, 5.0f, 120.0f);
	PreparedCity = Data;
	PreparedRevision = Data->Revision;
	PrepareParked(*Data);
	PrepareSignals(*Data);
	if (Restoring.IsSet())
	{
		if (Restoring->Kinds.Num() == Parked.Num() && Restoring->Gone.Num() == Parked.Num())
		{
			for (int32 Spot = 0; Spot < Parked.Num(); ++Spot)
			{
				Parked[Spot].Kind = Restoring->Kinds[Spot] < Sim->GetKinds().Num() ? Restoring->Kinds[Spot] : INDEX_NONE;
				Parked[Spot].bGone = Restoring->Gone[Spot];
			}
		}
		// What moved, going on from where it was; else made again round the players.
		if (!Restoring->Moving.IsEmpty())
		{
			FMemoryReader Ar(Restoring->Moving);
			bPopulated = SerializeMoving(Ar);
		}
		Restoring.Reset();
	}
	++TimesMade;
	return true;
}

bool UDreamCityTrafficComponent::DescribeAgent(const AActor& Actor, TArray<FString>& OutLines, TArray<FVector>& OutWay) const
{
	const FNear* Found = Sim ? Near.FindByPredicate([&Actor](const FNear& Each) { return Each.Actor.Get() == &Actor; }) : nullptr;
	if (!Found)
	{
		return false;
	}
	const FDreamCityVehicle* Vehicle = nullptr;
	Sim->GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& Each)
	{
		Vehicle = Each.Number == Found->Number ? &Each : Vehicle;
	});
	if (!Vehicle)
	{
		return false;
	}
	OutLines.Add(FString::Printf(TEXT("{white}Vehicle {yellow}%u{white}, kind %d, %.0f km/h, %s"), Vehicle->Number, Vehicle->Kind, Vehicle->Speed * 0.036,
		*UEnum::GetDisplayValueAsText(Found->Mode).ToString()));
	// Its lamps the traffic has on, and why its signal is: moving over, or about to, or the way it turns ahead.
	{
		namespace Bit = DreamCity::Traffic::VehicleFlags;
		TArray<FString> Lit;
		if ((Vehicle->Lamps & Bit::Brake) != 0u)
		{
			Lit.Add(TEXT("brake lights"));
		}
		const bool bLeft = (Vehicle->Lamps & Bit::TurnLeft) != 0u;
		const bool bRight = (Vehicle->Lamps & Bit::TurnRight) != 0u;
		if (bLeft || bRight)
		{
			const TCHAR* Way = bLeft && bRight ? TEXT("hazard lights") : bLeft ? TEXT("left signal") : TEXT("right signal");
			const TCHAR* Why = Vehicle->Signal == 0 ? TEXT(", turning ahead") : Vehicle->ChangeLeft > 0.0 ? TEXT(", moving over") : TEXT(", about to move over");
			Lit.Add(FString::Printf(TEXT("%s%s"), Way, Why));
		}
		OutLines.Add(FString::Printf(TEXT("{white}Lamps: {yellow}%s"), Lit.IsEmpty() ? TEXT("none but its position lights") : *FString::Join(Lit, TEXT(", "))));
	}
	const FTrip* Trip = TripsByNumber.Find(Vehicle->Number);
	if (Trip && Places && Places->GetPlaces().IsValidIndex(Trip->Place))
	{
		const FDreamCityPlace& Place = Places->GetPlaces()[Trip->Place];
		OutLines.Add(FString::Printf(TEXT("{white}Driving to {yellow}%s{white}%s%s"), Place.Use.IsNone() ? TEXT("a place") : *Place.Use.ToString(),
			Trip->bByBehaviour ? TEXT(", as its behaviour says") : TEXT(""), Trip->bPark ? TEXT(", to park") : TEXT("")));
	}
	if (Vehicle->GoalTrack != INDEX_NONE)
	{
		// The way there: from its front, by the ends of the tracks it goes on by.
		const FDreamCityLaneGraph& Graph = Sim->GetGraph();
		OutWay.Add(Graph.PointAt(Vehicle->Place.Track, Vehicle->Place.Distance));
		for (int32 Index = 1; Index < Vehicle->Route.Num(); ++Index)
		{
			OutWay.Add(Graph.PointAt(Vehicle->Route[Index], 0.0));
		}
		OutWay.Add(Graph.PointAt(Vehicle->GoalTrack, Vehicle->GoalDistance));
		OutLines.Add(FString::Printf(TEXT("{white}%d tracks on to go"), FMath::Max(Vehicle->Route.Num() - 1, 0)));
	}
	return true;
}

FInstancedStruct UDreamCityTrafficComponent::CaptureAgents() const
{
	// Given back and not yet made: what was given, as it was.
	if (Restoring.IsSet())
	{
		return FInstancedStruct::Make(*Restoring);
	}
	FDreamCityTrafficSaved Saved;
	for (const FParked& Car : Parked)
	{
		Saved.Kinds.Add(Car.Kind);
		Saved.Gone.Add(Car.bGone);
	}
	if (Sim)
	{
		// Writing changes nothing.
		FMemoryWriter Ar(Saved.Moving);
		if (!const_cast<UDreamCityTrafficComponent*>(this)->SerializeMoving(Ar))
		{
			Saved.Moving.Reset();
		}
	}
	return FInstancedStruct::Make(Saved);
}

bool UDreamCityTrafficComponent::SerializeMoving(FArchive& Ar)
{
	using namespace DreamCityTrafficComponentPrivate;
	const UDreamCityData* Data = PreparedCity.Get();
	if (!Sim || !Data)
	{
		return false;
	}
	const UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this);
	const bool bLoading = Ar.IsLoading();
	// What it was written for: as many places and lines as the city has.
	int32 Version = MovingVersion;
	int32 NumPlaces = Places ? Places->GetPlaces().Num() : 0;
	int32 NumLines = Data->Traffic.Lines.Num();
	Ar << Version << NumPlaces << NumLines;
	if (bLoading && (Ar.IsError() || Version != MovingVersion || NumPlaces != (Places ? Places->GetPlaces().Num() : 0) || NumLines != Data->Traffic.Lines.Num()))
	{
		return false;
	}

	// Loading, all of it read aside first, the vehicles last: none of it taken where any is amiss.
	double Pending = Clock.Pending;
	int64 Taken = Clock.Taken;
	Ar << Pending << Taken;
	TArray<uint32> Numbers;
	TripsByNumber.GetKeys(Numbers);
	Numbers.Sort();
	int32 NumTrips = Numbers.Num();
	Ar << NumTrips;
	TMap<uint32, FTrip> TripsRead;
	for (int32 Index = 0; Index < NumTrips && !Ar.IsError(); ++Index)
	{
		uint32 Number = bLoading ? 0 : Numbers[Index];
		FTrip Trip = bLoading ? FTrip() : TripsByNumber[Number];
		Ar << Number << Trip.Place << Trip.bByBehaviour << Trip.bPark << Trip.bTold << Trip.Leg;
		if (bLoading && Trip.Place != INDEX_NONE && !(Places && Places->GetPlaces().IsValidIndex(Trip.Place)))
		{
			Ar.SetError();
		}
		TripsRead.Add(Number, Trip);
	}
	uint32 Next = NextToSend;
	int64 Steps = ThinkSteps;
	int32 Rider = NextRider;
	int32 Done = Carried;
	Ar << Next << Steps << Rider << Done;

	TArray<FDreamCityLineVehicle> Running = bLoading ? TArray<FDreamCityLineVehicle>() : LineVehicles;
	int32 NumRunning = Running.Num();
	Ar << NumRunning;
	if (bLoading)
	{
		Running.SetNum(NumRunning < 0 || NumRunning > 4096 ? 0 : NumRunning);
		if (Running.Num() != NumRunning)
		{
			Ar.SetError();
		}
	}
	for (FDreamCityLineVehicle& Each : Running)
	{
		if (Ar.IsError())
		{
			break;
		}
		Ar << Each.Line << Each.Stop << Each.Kind << Each.Handle.Index << Each.Handle.Serial << Each.Standing;
		int32 NumRiders = Each.Riders.Num();
		Ar << NumRiders;
		if (bLoading)
		{
			if (NumRiders < 0 || NumRiders > 4096 || !Data->Traffic.Lines.IsValidIndex(Each.Line) || !Data->Traffic.Lines[Each.Line].Stops.IsValidIndex(Each.Stop)
				|| !Sim->GetKinds().IsValidIndex(Each.Kind))
			{
				Ar.SetError();
				break;
			}
			Each.Riders.SetNum(NumRiders);
		}
		for (FDreamCityPassenger& Passenger : Each.Riders)
		{
			DreamCity::Riders::Serialize(Ar, Passenger, Agents);
		}
	}

	// What else is in the lanes, as last told: the crowd's people on its crossings, a game's own.
	TArray<FDreamCityObstacle> Others = bLoading ? TArray<FDreamCityObstacle>() : OtherObstacles;
	int32 NumOthers = Others.Num();
	Ar << NumOthers;
	if (bLoading)
	{
		Others.SetNum(NumOthers < 0 || NumOthers > 65536 ? 0 : NumOthers);
	}
	for (FDreamCityObstacle& Other : Others)
	{
		Ar << Other.Track << Other.Distance << Other.Length << Other.Speed;
	}

	// The cars knocked loose where they lie; those a player took are the game's to keep.
	TArray<TPair<int32, FTransform>> Lying;
	if (!bLoading)
	{
		for (const FLoose& Body : Loose)
		{
			if (!Body.bTaken && Body.Actor.IsValid())
			{
				Lying.Emplace(Body.Kind, Body.Actor->GetActorTransform());
			}
		}
	}
	int32 NumLying = Lying.Num();
	Ar << NumLying;
	if (bLoading)
	{
		Lying.SetNum(NumLying < 0 || NumLying > 4096 ? 0 : NumLying);
	}
	for (TPair<int32, FTransform>& Body : Lying)
	{
		Ar << Body.Key << Body.Value;
	}

	// The vehicles themselves.
	if (!bLoading)
	{
		return Sim->Serialize(Ar) && !Ar.IsError();
	}
	if (Ar.IsError() || NumOthers != Others.Num() || NumLying != Lying.Num() || !Sim->Serialize(Ar))
	{
		return false;
	}
	Clock.Pending = Pending;
	Clock.Taken = Taken;
	TripsByNumber = MoveTemp(TripsRead);
	NextToSend = Next;
	ThinkSteps = Steps;
	NextRider = Rider;
	Carried = Done;
	LineVehicles = MoveTemp(Running);
	OtherObstacles = MoveTemp(Others);
	// None is a body yet: each is the traffic's to move until it is made one again near the players.
	TArray<FDreamCityAgentHandle> Bodies;
	Sim->GetVehicles().ForEach([&](const int32 Slot, const FDreamCityVehicle& Vehicle)
	{
		if (Vehicle.bExternal)
		{
			Bodies.Add(Sim->GetVehicles().HandleOf(Slot));
		}
	});
	for (const FDreamCityAgentHandle& Body : Bodies)
	{
		Sim->SetExternal(Body, false);
	}
	for (const TPair<int32, FTransform>& Body : Lying)
	{
		if (!bActors || !Pool.IsValidIndex(Body.Key))
		{
			continue;
		}
		AActor* Actor = Acquire(Body.Key);
		IDreamCityTrafficVehicle* Vehicle = AsVehicle(Actor);
		if (!Vehicle)
		{
			continue;
		}
		Actor->SetActorTransform(Body.Value, false, nullptr, ETeleportType::TeleportPhysics);
		Vehicle->SetTrafficMode(EDreamCityVehicleMode::Physics, FVector::ZeroVector);
		FDreamCityDriveInputs Stop;
		Stop.Brake = 1.0f;
		Vehicle->SetDriveInputs(Stop);
		FLoose& Let = Loose.AddDefaulted_GetRef();
		Let.Actor = Actor;
		Let.Kind = Body.Key;
		ShowHazards(*Actor, Body.Key);
	}
	return true;
}

void UDreamCityTrafficComponent::RestoreAgents(const FInstancedStruct& State)
{
	if (const FDreamCityTrafficSaved* Saved = State.GetPtr<FDreamCityTrafficSaved>())
	{
		Restoring = *Saved;
	}
	PreparedRound = INDEX_NONE;
}

FDreamCityTrafficSettings UDreamCityTrafficComponent::MakeSettings(const UDreamCityData& Data) const
{
	using namespace DreamCityTrafficComponentPrivate;
	FDreamCityTrafficSettings Settings;
	Settings.Acceleration = Acceleration;
	Settings.ComfortableBraking = ComfortableBraking;
	Settings.MaxBraking = FMath::Max(MaxBraking, ComfortableBraking);
	Settings.MinGap = MinGap;
	Settings.Headway = Headway;
	Settings.SpeedSpread = SpeedSpread;
	Settings.TurnSpeed = PerSecond(TurnSpeed);
	Settings.UTurnSpeed = PerSecond(UTurnSpeed);
	Settings.bChangeLanes = bChangeLanes;
	Settings.LaneChangeTime = LaneChangeTime;
	Settings.ChangeCooldown = ChangeCooldown;
	Settings.SignalLead = SignalLead;
	Settings.ChangeGain = ChangeGain;
	Settings.Politeness = Politeness;
	Settings.SafeBraking = SafeBraking;
	Settings.KerbBias = KerbBias;
	Settings.NoChangeBeforeEnd = NoChangeBeforeEnd;
	Settings.bKeepRight = Data.bKeepRight;
	Settings.Green = Green;
	Settings.Yellow = Yellow;
	Settings.AllRed = AllRed;
	Settings.YieldTime = YieldTime;
	Settings.YieldPatience = YieldPatience;
	Settings.StopTime = StopTime;
	Settings.MaxVehicles = MaxVehicles;
	Settings.Density = Density;
	Settings.SpawnRadius = SpawnRadius;
	Settings.MinSpawnDistance = MinSpawnDistance;
	Settings.DespawnRadius = FMath::Max(DespawnRadius, SpawnRadius);
	Settings.ViewDistance = ViewDistance;
	Settings.SpawnsPerStep = SpawnsPerStep;
	Settings.StuckTime = StuckTime;
	return Settings;
}

void UDreamCityTrafficComponent::PrepareParked(const UDreamCityData& Data)
{
	using namespace DreamCityTrafficComponentPrivate;
	const TArray<FDreamCityParkingSpot>& Spots = Data.Traffic.Parking;
	// The use of the lots beside each spot: of the walkway nearest it.
	SpotUses.Init(NAME_None, Spots.Num());
	const FDreamCityAgentGraphs Graphs = DreamCity::Agents::GraphsOf(Data);
	for (int32 Spot = 0; Graphs.IsValid() && Spot < Spots.Num(); ++Spot)
	{
		int32 Edge = INDEX_NONE;
		double Along = 0.0;
		if (FDreamCityPlaces::FindWalk(*Graphs.Walks, Spots[Spot].Location, FDreamCityPlaces::WalkReach, Edge, Along))
		{
			SpotUses[Spot] = Graphs.Places->UseAlongWalk(Edge);
		}
	}
	ParkedHour = HourNow();
	Parked.SetNum(Spots.Num());
	SpotFrames.SetNum(Spots.Num());
	// The lane beside each spot going its way, nearest it, and how far along it the spot's middle is.
	SpotLanes.Init(INDEX_NONE, Spots.Num());
	SpotAlongs.Init(0.0, Spots.Num());
	TMap<int32, double> KerbRooms;
	const FDreamCityLaneGraph& LaneGraph = Sim->GetGraph();
	for (int32 Spot = 0; Spot < Spots.Num(); ++Spot)
	{
		double Nearest = 1200.0;
		for (const int32 Track : LaneGraph.TracksNear(Spots[Spot].Location, 1200.0))
		{
			const FDreamCityTrack& Lane = LaneGraph.GetTrack(Track);
			if (!Lane.IsLane() || Lane.bBus)
			{
				continue;
			}
			const double Along = Sim->AlongTrack(Track, Spots[Spot].Location);
			FVector Direction;
			const FVector On = LaneGraph.PointAt(Track, Along, &Direction);
			const double Away = FVector::Dist2D(On, Spots[Spot].Location);
			if (FVector::DotProduct(Direction.GetSafeNormal2D(), Spots[Spot].Direction.GetSafeNormal2D()) > 0.8 && Away < Nearest && Along > 0.0 && Along < Lane.Length)
			{
				Nearest = Away;
				SpotLanes[Spot] = Track;
				SpotAlongs[Spot] = Along;
			}
		}
	}
	// The room on each lane towards the row of parking beside it: as far as its nearest spot's near edge.
	for (int32 Spot = 0; Spot < Spots.Num(); ++Spot)
	{
		if (SpotLanes[Spot] != INDEX_NONE)
		{
			const double Away = FVector::Dist2D(LaneGraph.PointAt(SpotLanes[Spot], SpotAlongs[Spot]), Spots[Spot].Location) - Spots[Spot].Width * 0.5;
			double& Room = KerbRooms.FindOrAdd(SpotLanes[Spot], Away);
			Room = FMath::Min(Room, Away);
		}
	}
	Sim->SetKerbRooms(MoveTemp(KerbRooms));
	SpotLooks.Init(DreamCity::Traffic::FDreamCityVehicleLook(), Spots.Num());
	// A kind longer than a spot parks in none.
	const uint64 Root = DreamCity::SeedFor(Data.SeedRoot, *FString::Printf(TEXT("parked/%d"), Seed));
	for (int32 Spot = 0; Spot < Spots.Num(); ++Spot)
	{
		const FDreamCityParkingSpot& At = Spots[Spot];
		SpotFrames[Spot] = FTransform(FRotationMatrix::MakeFromX(At.Direction).ToQuat(), At.Location);
		SpotCells.FindOrAdd(SpotCellOf(At.Location)).Add(Spot);
		TArray<double, TInlineAllocator<8>> Weights;
		for (int32 Kind = 0; Kind < KindSizes.Num(); ++Kind)
		{
			Weights.Add(KindSizes[Kind].X <= At.Length ? Sim->GetKinds()[Kind].Weight : 0.0);
		}
		const uint64 SpotSeed = DreamCity::SeedFor(Root, At.Id);
		FDreamCityRandom Random(SpotSeed);
		if (Random.Fraction() < ParkedShareAt(Spot, HourNow()))
		{
			Parked[Spot].Kind = Random.Weighted(Weights);
		}
		// Its car's paint is its spot's, whatever draws it and however often it is streamed in; no light on.
		if (KindPalettes.IsValidIndex(Parked[Spot].Kind) && CarriesLook(Parked[Spot].Kind))
		{
			const int32 Kind = Parked[Spot].Kind;
			SpotLooks[Spot] = DreamCity::Traffic::PaintFor(DreamCity::SeedFor(SpotSeed, TEXT("paint")), KindPalettes[Kind], KindLiveries[Kind]);
		}
	}
}

double UDreamCityTrafficComponent::HourNow() const
{
	const UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this);
	return Agents ? Agents->GetHourOfDay() : 12.0;
}

float UDreamCityTrafficComponent::ParkedShareAt(const int32 Spot, const double Hour) const
{
	const UDreamCityData* Data = SourceCity();
	if (!bLifeParking || !Data || !SpotUses.IsValidIndex(Spot) || SpotUses[Spot].IsNone())
	{
		return ParkedShare;
	}
	return DreamCity::Life::ParkedShare(DreamCity::Life::LifeOf(*Data), SpotUses[Spot], Hour);
}

void UDreamCityTrafficComponent::TendParkedHours()
{
	using namespace DreamCityTrafficComponentPrivate;
	const UDreamCityData* Data = PreparedCity.Get();
	const double Hour = HourNow();
	double Since = Hour - ParkedHour;
	Since = Since < 0.0 ? Since + 24.0 : Since;
	if (!bLifeParking || !Data || ParkedHour < 0.0 || Since < 1.0 / 6.0 || Data->Traffic.Parking.Num() != Parked.Num())
	{
		return;
	}
	ParkedHour = Hour;
	// Each spot no player is near -- drawn nowhere, no actor, none gone from it -- dealt again for the hour, by the same random
	// it was dealt by: as the share rises, more of them taken, the same ones first.
	const TSet<int32> Seen(ParkedNear);
	const uint64 Root = DreamCity::SeedFor(Data->SeedRoot, *FString::Printf(TEXT("parked/%d"), Seed));
	for (int32 Spot = 0; Spot < Parked.Num(); ++Spot)
	{
		FParked& Car = Parked[Spot];
		if (Car.bGone || Car.bComing || Slides.Contains(Spot))
		{
			continue;
		}
		const FDreamCityParkingSpot& At = Data->Traffic.Parking[Spot];
		TArray<double, TInlineAllocator<8>> Weights;
		for (int32 Kind = 0; Kind < KindSizes.Num(); ++Kind)
		{
			Weights.Add(KindSizes[Kind].X <= At.Length ? Sim->GetKinds()[Kind].Weight : 0.0);
		}
		FDreamCityRandom Random(DreamCity::SeedFor(Root, At.Id));
		const int32 Dealt = Random.Fraction() < ParkedShareAt(Spot, Hour) ? Random.Weighted(Weights) : INDEX_NONE;
		// Where a player is near: none dealt in out of nowhere; one dealt away drives off, sliding out where it can.
		if (Seen.Contains(Spot) || Car.Actor.IsValid() || Car.Instance != INDEX_NONE)
		{
			if (Car.Kind != INDEX_NONE && Dealt == INDEX_NONE)
			{
				LeaveSpot(Spot);
			}
			continue;
		}
		Car.Kind = Dealt;
	}
}

void UDreamCityTrafficComponent::TendParked(const TConstArrayView<FDreamCityViewer> Viewers)
{
	using namespace DreamCityTrafficComponentPrivate;
	if (Parked.IsEmpty() || Viewers.IsEmpty())
	{
		return;
	}
	// The spots round the players, again once they moved.
	bool bStale = ParkedGatheredAt.Num() != Viewers.Num();
	for (int32 Index = 0; !bStale && Index < Viewers.Num(); ++Index)
	{
		bStale = FVector::Dist(ParkedGatheredAt[Index], Viewers[Index].Location) > RegatherSpots;
	}
	if (bStale)
	{
		ParkedGatheredAt.Reset();
		TSet<int32> Close;
		for (const FDreamCityViewer& Viewer : Viewers)
		{
			ParkedGatheredAt.Add(Viewer.Location);
			const FIntPoint From = SpotCellOf(Viewer.Location - FVector(SpawnRadius));
			const FIntPoint To = SpotCellOf(Viewer.Location + FVector(SpawnRadius));
			for (int32 Y = From.Y; Y <= To.Y; ++Y)
			{
				for (int32 X = From.X; X <= To.X; ++X)
				{
					if (const TArray<int32>* InCell = SpotCells.Find(FIntPoint(X, Y)))
					{
						for (const int32 Spot : *InCell)
						{
							if (FVector::Dist2D(SpotFrames[Spot].GetLocation(), Viewer.Location) <= SpawnRadius)
							{
								Close.Add(Spot);
							}
						}
					}
				}
			}
		}
		ParkedNear = Close.Array();
		ParkedNear.Sort();
	}
	if (!bActors)
	{
		return;
	}

	// The nearest within ActorRadius are actors, within their budget; those gone out of reach are put away.
	TArray<TPair<double, int32>> Wanted;
	for (const int32 Spot : ParkedNear)
	{
		const FParked& Car = Parked[Spot];
		if (Car.Kind == INDEX_NONE || Car.bGone)
		{
			continue;
		}
		const double Distance = DreamCity::Agents::NearestViewer(SpotFrames[Spot].GetLocation(), Viewers);
		if (Distance < ActorRadius || (Car.Actor.IsValid() && Distance < ActorRadius * 1.15))
		{
			Wanted.Emplace(Distance, Spot);
		}
	}
	Wanted.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key != B.Key ? A.Key < B.Key : A.Value < B.Value; });
	if (Wanted.Num() > MaxParkedActors)
	{
		Wanted.SetNum(FMath::Max(MaxParkedActors, 0));
	}
	TSet<int32> Keep;
	for (const TPair<double, int32>& Spot : Wanted)
	{
		Keep.Add(Spot.Value);
	}
	for (auto It = ParkedActors.CreateIterator(); It; ++It)
	{
		if (!Keep.Contains(It.Value()))
		{
			if (AActor* Actor = It.Key().Get())
			{
				Store(Actor, Parked[It.Value()].Kind);
			}
			Parked[It.Value()].Actor = nullptr;
			It.RemoveCurrent();
		}
	}
	for (const TPair<double, int32>& Spot : Wanted)
	{
		FParked& Car = Parked[Spot.Value];
		if (Car.Actor.IsValid())
		{
			continue;
		}
		AActor* Actor = Acquire(Car.Kind);
		IDreamCityTrafficVehicle* Vehicle = AsVehicle(Actor);
		if (!Vehicle)
		{
			continue;
		}
		Vehicle->SetTrafficMode(EDreamCityVehicleMode::Kinematic, FVector::ZeroVector);
		Actor->SetActorTransform(Vehicle->GetTrafficOffset() * ParkedFrameOf(Spot.Value), false, nullptr, ETeleportType::TeleportPhysics);
		Car.Actor = Actor;
		ParkedActors.Add(Actor, Spot.Value);
		ApplyLook(*Actor, Car.Kind, SpotLooks[Spot.Value]);
	}

	// Something moving that touches a parked car makes it a body.
	UWorld* World = GetWorld();
	TArray<int32> Touched;
	FCollisionObjectQueryParams Moving;
	Moving.AddObjectTypesToQuery(ECC_PhysicsBody);
	Moving.AddObjectTypesToQuery(ECC_Vehicle);
	Moving.AddObjectTypesToQuery(ECC_Pawn);
	Moving.AddObjectTypesToQuery(ECC_WorldDynamic);
	for (const TPair<TWeakObjectPtr<AActor>, int32>& Entry : ParkedActors)
	{
		AActor* Actor = Entry.Key.Get();
		if (!World || !Actor)
		{
			continue;
		}
		const FVector Half = KindSizes[Parked[Entry.Value].Kind] * 0.5 + FVector(TouchMargin);
		const FTransform& Frame = SpotFrames[Entry.Value];
		TArray<FOverlapResult> Overlaps;
		const FCollisionQueryParams Query(SCENE_QUERY_STAT(DreamCityParkedTouch), false, Actor);
		World->OverlapMultiByObjectType(Overlaps, Frame.GetLocation() + FVector(0.0, 0.0, Half.Z), Frame.GetRotation(), Moving, FCollisionShape::MakeBox(Half), Query);
		for (const FOverlapResult& Overlap : Overlaps)
		{
			const UPrimitiveComponent* Other = Overlap.GetComponent();
			const AActor* By = Overlap.GetActor();
			const FVector Velocity = Other && Other->IsSimulatingPhysics() ? Other->GetPhysicsLinearVelocity() : By ? By->GetVelocity() : FVector::ZeroVector;
			if (Velocity.Size() > UnparkSpeed)
			{
				Touched.Add(Entry.Value);
				break;
			}
		}
	}
	for (const int32 Spot : Touched)
	{
		Unpark(Spot, false);
	}
}

void UDreamCityTrafficComponent::Unpark(const int32 Spot, const bool bTaken)
{
	using namespace DreamCityTrafficComponentPrivate;
	Slides.Remove(Spot);
	Leaving.Remove(Spot);
	FParked& Car = Parked[Spot];
	AActor* Actor = Car.Actor.Get();
	ParkedActors.Remove(Car.Actor);
	Car.Actor = nullptr;
	Car.bGone = true;
	IDreamCityTrafficVehicle* Vehicle = AsVehicle(Actor);
	if (!Vehicle)
	{
		return;
	}
	Vehicle->SetTrafficMode(EDreamCityVehicleMode::Physics, FVector::ZeroVector);
	FDreamCityDriveInputs Hold;
	Hold.Brake = bTaken ? 0.0f : 1.0f;
	Hold.bHandbrake = !bTaken;
	Vehicle->SetDriveInputs(Hold);
	FLoose& Let = Loose.AddDefaulted_GetRef();
	Let.Actor = Actor;
	Let.Kind = Car.Kind;
	Let.bTaken = bTaken;
	if (!bTaken)
	{
		ShowHazards(*Actor, Car.Kind);
	}
}

int32 UDreamCityTrafficComponent::NumParked() const
{
	int32 Count = 0;
	for (const int32 Spot : ParkedNear)
	{
		Count += Parked[Spot].Kind != INDEX_NONE && !Parked[Spot].bGone ? 1 : 0;
	}
	return Count;
}

int32 UDreamCityTrafficComponent::NumParkedActors() const
{
	return ParkedActors.Num();
}

AActor* UDreamCityTrafficComponent::GetParkedActor(const int32 Spot) const
{
	return Parked.IsValidIndex(Spot) ? Parked[Spot].Actor.Get() : nullptr;
}

bool UDreamCityTrafficComponent::IsParked(const int32 Spot) const
{
	return Parked.IsValidIndex(Spot) && Parked[Spot].Kind != INDEX_NONE && !Parked[Spot].bGone;
}

void UDreamCityTrafficComponent::TickComponent(const float DeltaTime, const ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	DREAMCITY_SCOPE(STAT_DreamCityTraffic);
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this);
	const UDreamCityData* Data = SourceCity();
	// A new round makes the traffic afresh, as at the start.
	if (!Sim || PreparedCity.Get() != Data || (Data && Data->Revision != PreparedRevision) || (Agents && Agents->GetRound() != PreparedRound))
	{
		if (!Prepare())
		{
			return;
		}
	}
	const UWorld* World = GetWorld();
	const TArray<FDreamCityViewer> Viewers = GivenViewers ? *GivenViewers : Agents ? Agents->GetViewers() : World ? DreamCity::Agents::ViewersOf(*World) : TArray<FDreamCityViewer>();
	// As many as the hour and the place say, from the first of them on.
	TendDensity();
	TendShut();
	if (!bPopulated && !Viewers.IsEmpty())
	{
		Sim->Populate(Viewers);
		bPopulated = true;
	}
	// The time jumped far, or the city is dealt again: the vehicles no player sees dealt again for the hour it is now.
	if (Agents && Agents->GetTimeJump().Serial != SeenJump)
	{
		const FDreamCityTimeJump& Jump = Agents->GetTimeJump();
		SeenJump = Jump.Serial;
		if (bPopulated && (Jump.bRedeal || Jump.Hours >= GetDefault<UDreamCityAgentsSettings>()->CatchUpHours))
		{
			Sim->Redeal(Viewers, Jump.bEvenSeen);
		}
	}
	if (Sim->GetRedealSteps() == 300)
	{
		UE_LOG(LogDreamCityAgents, Log, TEXT("DCL1010: %s still deals its lanes again 300 steps after the time jumped"), *GetPathName());
	}
	TArray<FDreamCityObstacle> Obstacles;
	if (bActors)
	{
		SyncBodies();
		Obstacles = GatherObstacles();
	}
	Obstacles.Append(OtherObstacles);
	Obstacles.Append(CrossingObstacles());
	Obstacles.Append(SlideObstacles());
	Obstacles.Append(BlockerObstacles(Agents));
	Sim->SetObstacles(MoveTemp(Obstacles));
	// Out of the world's active areas, its vehicles drive once in a few steps (Agents.md, Active areas).
	Sim->SetActiveAreas(Agents ? Agents->GetActiveAreas() : TArray<FDreamCityActiveArea>());
	// On the city's clock: as it runs faster or slower than the world, or stands.
	const double CityDelta = Agents ? Agents->CityDelta(DeltaTime) : DeltaTime;
	for (int32 Steps = Clock.Advance(CityDelta); Steps > 0; --Steps)
	{
		{
			DREAMCITY_SCOPE(STAT_DreamCityTrafficSteps);
			Sim->Step(Clock.Step, Viewers);
		}
		Think(Viewers);
		TendTrips(Viewers);
		TendLines(Viewers);
		TendDuties(Viewers);
		TendSlides();
		// Those near the players on the same steps -- which are actors, which bodies, how each drives -- so that what they do
		// is the same whatever the frame rate.
		if (bActors)
		{
			UpdateTiers(Viewers);
			TendLoose(Viewers);
			DriveBodies();
		}
	}
	// With the city's clock standing, the players still meet what is near them.
	if (bActors && CityDelta <= 0.0)
	{
		UpdateTiers(Viewers);
	}
	TendParked(Viewers);
	TendParkedHours();
	TendSlowSpans();
	TendFades();
	INC_DWORD_STAT_BY(STAT_DreamCityVehicles, NumVehicles());
	INC_DWORD_STAT_BY(STAT_DreamCityBrains, Brains.Num());
#if ENABLE_VISUAL_LOG
	// Under the Visual Logger, the way each near the players goes.
	if (FVisualLogger::IsRecording())
	{
		for (const FNear& Each : Near)
		{
			const AActor* Actor = Each.Actor.Get();
			TArray<FString> Lines;
			TArray<FVector> Way;
			if (Actor && DescribeAgent(*Actor, Lines, Way) && Way.Num() > 1)
			{
				for (int32 Index = 0; Index + 1 < Way.Num(); ++Index)
				{
					UE_VLOG_SEGMENT(this, LogDreamCityAgents, Log, Way[Index], Way[Index + 1], FColor(200, 170, 90), TEXT("%s"), Index == 0 ? *Lines[0] : TEXT(""));
				}
			}
		}
	}
#endif

	if (bActors)
	{
		PlaceNear(Clock.Alpha());
	}
	// Its vehicles near the players, for what is made ready before they hit it.
	if (Agents)
	{
		TArray<FDreamCityMover> Mine;
		GetMovers(Mine);
		Agents->SetMovers(this, MoveTemp(Mine));
	}
	Draw(Clock.Alpha());
	DrawSignals();
	// DreamCity.Life.Debug 1: those pulled over, a P over them; and the way ahead of each with the way, a dark red line as far as
	// those on it make way (Traffic.md, Emergency).
	static IConsoleVariable* const LifeDebug = IConsoleManager::Get().FindConsoleVariable(TEXT("DreamCity.Life.Debug"));
	if (LifeDebug && LifeDebug->GetInt() > 0 && GetWorld())
	{
		const FDreamCityLaneGraph& Graph = Sim->GetGraph();
		Sim->GetVehicles().ForEach([&](const int32 Slot, const FDreamCityVehicle& Vehicle)
		{
			const FVector At = Sim->TransformOf(Slot, Clock.Alpha()).GetLocation();
			const TCHAR* Letter = DreamCityTrafficComponentPrivate::DutyLetter(GetDuty(Vehicle.Kind));
			if (Vehicle.PullStage != EDreamCityPullStage::None || *Letter)
			{
				DrawDebugString(GetWorld(), At + FVector(0.0, 0.0, 250.0), FString(Letter) + (Vehicle.PullStage != EDreamCityPullStage::None ? TEXT(" P") : TEXT("")), nullptr,
					FColor::White, 0.0f, true, 1.2f);
			}
			if (!Vehicle.Orders.bPriority)
			{
				return;
			}
			double Left = 12000.0;
			double From = Vehicle.Place.Distance;
			TArray<int32, TInlineAllocator<4>> Way;
			Sim->WayOf(Vehicle, Way);
			for (const int32 Track : Way)
			{
				const double To = FMath::Min(Graph.GetTrack(Track).Length, From + Left);
				for (double D = From; D < To; D += 500.0)
				{
					DrawDebugLine(GetWorld(), Graph.PointAt(Track, D) + FVector(0.0, 0.0, 40.0), Graph.PointAt(Track, FMath::Min(D + 500.0, To)) + FVector(0.0, 0.0, 40.0),
						FColor(140, 45, 40), false, -1.0f, 0, 6.0f);
				}
				Left -= To - From;
				From = 0.0;
				if (Left <= 0.0)
				{
					break;
				}
			}
		});
	}
}

void UDreamCityTrafficComponent::PrepareSignals(const UDreamCityData& Data)
{
	using namespace DreamCityTrafficComponentPrivate;
	bKeepRight = Data.bKeepRight;
	if (!bSignalLamps || !Sim)
	{
		return;
	}
	SignalHeads = DreamCity::Signals::HeadsOf(Data, *Sim);
	UStaticMesh* Lamp = SignalLamp ? SignalLamp.Get() : LoadObject<UStaticMesh>(nullptr, LampMesh);
	if (SignalHeads.IsEmpty() || !Lamp)
	{
		SignalHeads.Reset();
		return;
	}
	// A lamp of each colour for every head, all hidden until its head shows it.
	TArray<FTransform> AllHidden;
	AllHidden.Init(Hidden, SignalHeads.Num());
	const TCHAR* const* Path = LampMaterials;
	for (UMaterialInterface* Given : { GreenLamp.Get(), YellowLamp.Get(), RedLamp.Get() })
	{
		UMaterialInterface* Material = Given ? Given : LoadObject<UMaterialInterface>(nullptr, *Path);
		++Path;
		UInstancedStaticMeshComponent* Lamps = NewObject<UInstancedStaticMeshComponent>(GetOwner() ? static_cast<UObject*>(GetOwner()) : this, NAME_None, RF_Transient);
		Lamps->SetupAttachment(this);
		Lamps->SetAbsolute(true, true, true);
		Lamps->SetWorldTransform(FTransform::Identity);
		Lamps->SetMobility(EComponentMobility::Movable);
		Lamps->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Lamps->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
		Lamps->SetCanEverAffectNavigation(false);
		Lamps->SetCastShadow(false);
		Lamps->SetStaticMesh(Lamp);
		if (Material)
		{
			Lamps->SetMaterial(0, Material);
		}
		Lamps->RegisterComponent();
		Lamps->AddInstances(AllHidden, false, true);
		LampMeshes.Add(Lamps);
	}
	SignalsShown.Init(EDreamCitySignal::None, SignalHeads.Num());
	DrawSignals();
}

void UDreamCityTrafficComponent::DrawSignals()
{
	using namespace DreamCityTrafficComponentPrivate;
	if (!Sim || LampMeshes.Num() != 3 || SignalsShown.Num() != SignalHeads.Num())
	{
		return;
	}
	// Only the heads whose light changed: a lamp hidden, another lit.
	TArray<bool> Changed;
	Changed.Init(false, LampMeshes.Num());
	const auto Put = [this, &Changed](const EDreamCitySignal Signal, const int32 Head, const FTransform& Where)
	{
		const int32 Colour = static_cast<int32>(Signal) - 1;
		if (LampMeshes.IsValidIndex(Colour) && IsValid(LampMeshes[Colour]))
		{
			LampMeshes[Colour]->UpdateInstanceTransform(Head, Where, true, false, true);
			Changed[Colour] = true;
		}
	};
	for (int32 Head = 0; Head < SignalHeads.Num(); ++Head)
	{
		const FDreamCitySignalHead& Each = SignalHeads[Head];
		EDreamCitySignal Signal = EDreamCitySignal::None;
		double For = 0.0;
		if (!Sim->LightOf(Each.Node, Each.Road, Signal, For) || Signal == SignalsShown[Head])
		{
			continue;
		}
		Put(SignalsShown[Head], Head, Hidden);
		Put(Signal, Head, DreamCity::Signals::LampOf(Each, Signal, SignalLampSpacing, bKeepRight));
		SignalsShown[Head] = Signal;
	}
	for (int32 Colour = 0; Colour < LampMeshes.Num(); ++Colour)
	{
		if (Changed[Colour] && IsValid(LampMeshes[Colour]))
		{
			LampMeshes[Colour]->MarkRenderStateDirty();
		}
	}
}

FTransform UDreamCityTrafficComponent::GroundOf(const AActor& Actor)
{
	const IDreamCityTrafficVehicle* Vehicle = Cast<IDreamCityTrafficVehicle>(&Actor);
	return Vehicle ? Vehicle->GetTrafficOffset().Inverse() * Actor.GetActorTransform() : Actor.GetActorTransform();
}

bool UDreamCityTrafficComponent::HasGroundUnder(const FVector& Place, const AActor* Itself) const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	FCollisionObjectQueryParams Ground;
	Ground.AddObjectTypesToQuery(ECC_WorldStatic);
	Ground.AddObjectTypesToQuery(ECC_WorldDynamic);
	const FCollisionQueryParams Query(TEXT("DreamCityTrafficGround"), false, Itself);
	FHitResult Hit;
	return World->LineTraceSingleByObjectType(Hit, Place + FVector(0.0, 0.0, 150.0), Place - FVector(0.0, 0.0, 250.0), Ground, Query);
}

TArray<APawn*> UDreamCityTrafficComponent::PlayerPawns() const
{
	TArray<APawn*> Pawns;
	if (const UWorld* World = GetWorld())
	{
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			// Not one that collides with nothing -- hidden, a spectator's, a camera's stand-in: the traffic goes through it.
			const APlayerController* Controller = It->Get();
			if (Controller && Controller->IsLocalController() && Controller->GetPawn() && Controller->GetPawn()->GetActorEnableCollision())
			{
				Pawns.Add(Controller->GetPawn());
			}
		}
	}
	return Pawns;
}

AActor* UDreamCityTrafficComponent::Acquire(const int32 Kind)
{
	TArray<TWeakObjectPtr<AActor>>& Kept = Pool[Kind];
	while (!Kept.IsEmpty())
	{
		if (AActor* Actor = Kept.Pop(EAllowShrinking::No).Get(); IsValid(Actor))
		{
			return Actor;
		}
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}
	FActorSpawnParameters Parameters;
	Parameters.Owner = GetOwner();
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Parameters.ObjectFlags |= RF_Transient;
	AActor* Actor = World->SpawnActor<AActor>(KindClasses[Kind], FTransform::Identity, Parameters);
	IDreamCityTrafficVehicle* Vehicle = DreamCityTrafficComponentPrivate::AsVehicle(Actor);
	if (!Vehicle)
	{
		if (Actor)
		{
			Actor->Destroy();
		}
		return nullptr;
	}
	Vehicle->SetTrafficLook(KindMeshes[Kind], MeshPlacements[Kind], KindSizes[Kind]);
	if (UPrimitiveComponent* Body = Vehicle->GetTrafficBody())
	{
		Body->OnComponentHit.AddUniqueDynamic(this, &UDreamCityTrafficComponent::OnVehicleHit);
	}
	MadeActors.Add(Actor);
	return Actor;
}

void UDreamCityTrafficComponent::Store(AActor* Actor, const int32 Kind)
{
	if (IDreamCityTrafficVehicle* Vehicle = DreamCityTrafficComponentPrivate::AsVehicle(Actor))
	{
		Vehicle->SetTrafficMode(EDreamCityVehicleMode::Stored, FVector::ZeroVector);
		Pool[Kind].Add(Actor);
	}
}

void UDreamCityTrafficComponent::Lose(const int32 Slot, const bool bStuck)
{
	FNear& Body = Near[Slot];
	const FDreamCityAgentHandle Handle = Sim->GetVehicles().HandleOf(Slot);
	if (AActor* Actor = Body.Actor.Get())
	{
		FLoose& Let = Loose.AddDefaulted_GetRef();
		Let.Actor = Actor;
		Let.Kind = Body.Kind;
		Let.bStuck = bStuck;
		if (IDreamCityTrafficVehicle* Vehicle = DreamCityTrafficComponentPrivate::AsVehicle(Actor))
		{
			FDreamCityDriveInputs Stop;
			Stop.Brake = 1.0f;
			Vehicle->SetDriveInputs(Stop);
		}
		ShowHazards(*Actor, Body.Kind);
	}
	Sim->Remove(Handle);
	Body = FNear();
}

void UDreamCityTrafficComponent::SyncBodies()
{
	using namespace DreamCityTrafficComponentPrivate;
	for (int32 Slot = 0; Slot < Near.Num(); ++Slot)
	{
		FNear& Body = Near[Slot];
		AActor* Actor = Body.Actor.Get();
		if (Body.Mode != EDreamCityVehicleMode::Physics || !Actor || !Sim->GetVehicles().IsAlive(Slot) || Sim->GetVehicles()[Slot].Number != Body.Number)
		{
			continue;
		}
		const FDreamCityVehicle& Vehicle = Sim->GetVehicles()[Slot];
		const double Length = Sim->GetKinds()[Vehicle.Kind].Length;
		const FTransform Ground = GroundOf(*Actor);
		const FVector Forward = Ground.GetUnitAxis(EAxis::X);
		const FDreamCityAgentHandle Handle = Sim->GetVehicles().HandleOf(Slot);
		const IDreamCityTrafficVehicle* AsTraffic = AsVehicle(Actor);
		// How far along its way, by its lane's middle; how far off it, by where the traffic draws it -- over towards the kerb, or
		// still moving over from the lane it left -- so that one only now a body, half across, is not taken as knocked off it.
		// Off it by its rear axle, which its driver steers along its way: a long car's front swings out of a tight corner by
		// more than it is ever let go for, as it should.
		const FVector Front = Ground.GetLocation() + Forward * (Length * 0.5);
		const FVector Rear = Ground.GetLocation() - Forward * (AsTraffic ? AsTraffic->GetTrafficWheelBase() * 0.5 : 0.0);
		double Along = 0.0;
		double Off = 0.0;
		double Ignored = 0.0;
		if ((AsTraffic && AsTraffic->IsWrecked()) || !Sim->Measure(Handle, Front, Length + 500.0, 1500.0, Along, Ignored)
			|| !Sim->Measure(Handle, Rear - Sim->AcrossAt(Handle), Length + 500.0, 1500.0, Ignored, Off)
			|| Off > LoseDistance || Ground.GetUnitAxis(EAxis::Z).Z < 0.7)
		{
			UE_LOG(LogDreamCityAgents, Log, TEXT("%s let go of vehicle %u: wrecked, off its way (%.0f cm) or not upright (%.2f)"), *GetName(), Vehicle.Number, Off,
				Ground.GetUnitAxis(EAxis::Z).Z);
			Lose(Slot);
			continue;
		}
		if (!Sim->Advance(Handle, Along, FMath::Max(FVector::DotProduct(BodyVelocity(Actor), Forward), 0.0)))
		{
			// Driven off the edge of the city: the body goes with its vehicle.
			UE_LOG(LogDreamCityAgents, Log, TEXT("%s put away vehicle %u: its body drove off its way's end"), *GetName(), Vehicle.Number);
			Store(Actor, Body.Kind);
			Body = FNear();
			continue;
		}
		Sim->TellBody(Handle, Ground.GetLocation());
		if (FVector::DotProduct(Sim->TransformOf(Slot, 1.0).GetUnitAxis(EAxis::X), Forward) < TurnedFromItsWay)
		{
			UE_LOG(LogDreamCityAgents, Log, TEXT("%s let go of vehicle %u: turned from its way"), *GetName(), Vehicle.Number);
			Lose(Slot);
			continue;
		}
	}
}

TArray<FDreamCityObstacle> UDreamCityTrafficComponent::CrossingObstacles() const
{
	TArray<FDreamCityObstacle> Out;
	if (CrossingStops.IsEmpty())
	{
		return Out;
	}
	const UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this);
	const UDreamCityData* Data = SourceCity();
	const UDreamCityTrainsComponent* Trains = Agents && Data ? Agents->FindAgents<UDreamCityTrainsComponent>([Data](const UDreamCityTrainsComponent& Each) { return Each.GetAgentsCity() == Data; }) : nullptr;
	if (!Trains)
	{
		return Out;
	}
	TMap<int32, bool> Closed;
	for (const FCrossingStop& Stop : CrossingStops)
	{
		bool* Known = Closed.Find(Stop.Crossing);
		const bool bClosed = Known ? *Known : Closed.Add(Stop.Crossing, Trains->IsCrossingClosed(Stop.Crossing));
		if (bClosed)
		{
			FDreamCityObstacle& Obstacle = Out.AddDefaulted_GetRef();
			Obstacle.Track = Stop.Track;
			Obstacle.Distance = Stop.Distance;
			Obstacle.Length = Stop.Length;
			Obstacle.Speed = 0.0;
		}
	}
	return Out;
}

const TArray<FDreamCityObstacle>& UDreamCityTrafficComponent::BlockerObstacles(const UDreamCityAgentsSubsystem* Agents)
{
	using namespace DreamCityTrafficComponentPrivate;
	if (!Agents || !Sim)
	{
		Blocked.Reset();
		return Blocked;
	}
	if (Agents->GetBlockersRevision() == BlockedRevision && BlockedSim == Sim.Get())
	{
		return Blocked;
	}
	BlockedRevision = Agents->GetBlockersRevision();
	BlockedSim = Sim.Get();
	Blocked.Reset();
	TArray<FDreamCityBlocker> Blockers;
	Agents->GetBlockers(Blockers);
	const FDreamCityLaneGraph& Graph = Sim->GetGraph();
	TArray<FDreamCityBlockedGround> Ground;
	for (const FDreamCityBlocker& Blocker : Blockers)
	{
		// What of it takes the ground under a vehicle's height, about every metre -- a standing lamp's post, not its arm over
		// the road -- each lane that lies across once: as long as it lies along that lane, from where it begins on it.
		Ground.Reset();
		DreamCity::Agents::BlockedGround(Blocker, VehicleHeight, 100.0, Ground);
		TMap<int32, FVector2D> Spans;
		for (const FDreamCityBlockedGround& Each : Ground)
		{
			const FDreamCityTrackPoint Found = Graph.FindNearest(Each.At, InALane, /*bLanesOnly*/ true);
			// On the lane, not beside it: within half a lane of its middle, as far as it reaches.
			if (!Found.IsValid() || FVector::Dist2D(Each.At, Graph.PointAt(Found.Track, Found.Distance)) > 180.0 + Each.Radius)
			{
				continue;
			}
			FVector2D& Span = Spans.FindOrAdd(Found.Track, FVector2D(TNumericLimits<double>::Max(), TNumericLimits<double>::Lowest()));
			Span.X = FMath::Min(Span.X, Found.Distance - Each.Radius);
			Span.Y = FMath::Max(Span.Y, Found.Distance + Each.Radius);
		}
		for (const TPair<int32, FVector2D>& Span : Spans)
		{
			FDreamCityObstacle& Obstacle = Blocked.AddDefaulted_GetRef();
			Obstacle.Track = Span.Key;
			Obstacle.Distance = Span.Value.Y;
			Obstacle.Length = FMath::Max(Span.Value.Y - Span.Value.X, 50.0);
			Obstacle.Speed = 0.0;
		}
	}
	return Blocked;
}

TArray<FDreamCityObstacle> UDreamCityTrafficComponent::GatherObstacles() const
{
	using namespace DreamCityTrafficComponentPrivate;
	TArray<FDreamCityObstacle> Obstacles;
	const FDreamCityLaneGraph& Graph = Sim->GetGraph();
	// In the way of the lane or movement nearest it: on a lane only as far as it reaches into it -- not one standing in the row
	// of parking beside it, or on the pavement.
	const auto Add = [&](const FVector& Where, const double Length, const double HalfWidth, const FVector& Velocity)
	{
		const FDreamCityTrackPoint Found = Graph.FindNearest(Where, InALane, /*bLanesOnly*/ false);
		if (!Found.IsValid())
		{
			return;
		}
		FVector Along;
		const FVector On = Graph.PointAt(Found.Track, Found.Distance, &Along);
		const FDreamCityTrack& Track = Graph.GetTrack(Found.Track);
		if (Track.IsLane() && Track.Width > 0.0 && FVector::Dist2D(Where, On) - HalfWidth > Track.Width * 0.5)
		{
			return;
		}
		FDreamCityObstacle& Obstacle = Obstacles.AddDefaulted_GetRef();
		Obstacle.Track = Found.Track;
		Obstacle.Distance = Found.Distance + Length * 0.5;
		Obstacle.Length = Length;
		Obstacle.Speed = FMath::Max(FVector::DotProduct(Velocity, Along), 0.0);
	};
	for (const FLoose& Body : Loose)
	{
		if (AActor* Actor = Body.Actor.Get())
		{
			Add(GroundOf(*Actor).GetLocation(), KindSizes[Body.Kind].X, KindSizes[Body.Kind].Y * 0.5, BodyVelocity(Actor));
		}
	}
	for (APawn* Pawn : PlayerPawns())
	{
		// A player in a car the traffic let go of is in Loose already.
		if (Loose.ContainsByPredicate([Pawn](const FLoose& Body) { return Body.Actor.Get() == Pawn; }))
		{
			continue;
		}
		const FBox Extent = Pawn->GetComponentsBoundingBox();
		const double Length = Extent.IsValid ? FMath::Clamp(FMath::Max(Extent.GetSize().X, Extent.GetSize().Y), 80.0, 1500.0) : 100.0;
		Add(Pawn->GetActorLocation(), Length, Length * 0.5, Pawn->GetVelocity());
	}
	return Obstacles;
}

void UDreamCityTrafficComponent::UpdateTiers(const TConstArrayView<FDreamCityViewer> Viewers)
{
	DREAMCITY_SCOPE(STAT_DreamCityTrafficNear);
	using namespace DreamCityTrafficComponentPrivate;
	const TDreamCityAgentPool<FDreamCityVehicle>& Traffic = Sim->GetVehicles();
	if (Near.Num() < Traffic.Slots())
	{
		Near.SetNum(Traffic.Slots());
	}
	// Actors whose vehicle went, or whose slot another took, are put away.
	for (int32 Slot = 0; Slot < Near.Num(); ++Slot)
	{
		FNear& Body = Near[Slot];
		if (Body.Actor.IsValid() && (!Traffic.IsAlive(Slot) || Traffic[Slot].Number != Body.Number))
		{
			Store(Body.Actor.Get(), Body.Kind);
			Body = FNear();
		}
	}

	const TArray<APawn*> Pawns = PlayerPawns();
	const double Now = Sim->GetTime();
	TArray<double> Distances;
	TArray<uint8> Forced;
	TArray<uint8> Tiers;
	Distances.Init(TNumericLimits<double>::Max(), Traffic.Slots());
	Forced.Init(0, Traffic.Slots());
	Tiers.Init(0, Traffic.Slots());
	Traffic.ForEach([&](const int32 Slot, const FDreamCityVehicle& Vehicle)
	{
		const FVector Middle = Sim->TransformOf(Slot, 1.0).GetLocation();
		Distances[Slot] = DreamCity::Agents::NearestViewer(Middle, Viewers);
		const FNear& Body = Near[Slot];
		Tiers[Slot] = Body.Mode == EDreamCityVehicleMode::Physics ? 2 : Body.Mode == EDreamCityVehicleMode::Kinematic ? 1 : 0;
		bool bTouched = Body.ForcedUntil > Now;
		for (const APawn* Pawn : Pawns)
		{
			bTouched |= FVector::Dist2D(Pawn->GetActorLocation(), Middle) < Sim->GetKinds()[Vehicle.Kind].Length * 0.5 + SideReach;
		}
		Forced[Slot] = bTouched ? 2 : 0;
	});
	const TArray<FDreamCityTierRule> Rules = { { ActorRadius, ActorRadius * 1.15, MaxActors }, { PhysicsRadius, PhysicsRadius * 1.3, MaxBodies } };
	DreamCity::Agents::AssignTiers(Distances, Rules, Forced, Tiers);

	Traffic.ForEach([&](const int32 Slot, const FDreamCityVehicle& Vehicle)
	{
		FNear& Body = Near[Slot];
		const FDreamCityAgentHandle Handle = Traffic.HandleOf(Slot);
		AActor* Actor = Body.Actor.Get();
		IDreamCityTrafficVehicle* AsTraffic = AsVehicle(Actor);
		const double Length = Sim->GetKinds()[Vehicle.Kind].Length;
		int32 Tier = Tiers[Slot];
		const FTransform Place = Sim->TransformOf(Slot, 1.0);
		// A body is put back on its lane, or away, only where it is on its way and facing along it, and away only unseen:
		// nothing jumps where a player is looking.
		if (Body.Mode == EDreamCityVehicleMode::Physics && Tier < 2 && Actor)
		{
			const FTransform Ground = GroundOf(*Actor);
			const bool bOnItsWay = FVector::Dist(Ground.GetLocation(), Place.GetLocation()) < OnItsWay
				&& FVector::DotProduct(Ground.GetUnitAxis(EAxis::X), Place.GetUnitAxis(EAxis::X)) > FacingItsWay;
			const bool bSeen = DreamCity::Agents::IsSeen(Ground.GetLocation(), Length * 0.5, Viewers, ViewDistance);
			if (!bOnItsWay || (Tier == 0 && bSeen))
			{
				Tier = 2;
			}
		}
		if (Tier == 0)
		{
			if (Actor)
			{
				Sim->SetExternal(Handle, false);
				Store(Actor, Vehicle.Kind);
				Body = FNear();
			}
			return;
		}
		EDreamCityVehicleMode Wanted = Tier == 2 ? EDreamCityVehicleMode::Physics : EDreamCityVehicleMode::Kinematic;
		// A body falls only onto ground there is: where the cell under it has not come in yet, it goes on its lane till it has,
		// or it drops through and is let go as off its way.
		if (Wanted == EDreamCityVehicleMode::Physics && Body.Mode != EDreamCityVehicleMode::Physics && !HasGroundUnder(Place.GetLocation(), Actor))
		{
			Wanted = EDreamCityVehicleMode::Kinematic;
		}
		if (!Actor)
		{
			Actor = Acquire(Vehicle.Kind);
			AsTraffic = AsVehicle(Actor);
			if (!AsTraffic)
			{
				return;
			}
			Body.Actor = Actor;
			Body.Number = Vehicle.Number;
			Body.Kind = Vehicle.Kind;
			Body.Mode = EDreamCityVehicleMode::Stored;
			Actor->SetActorTransform(AsTraffic->GetTrafficOffset() * Place, false, nullptr, ETeleportType::TeleportPhysics);
			ApplyLook(*Actor, Vehicle.Kind, LookOf(Vehicle.Number, Vehicle.Kind, Vehicle.Lamps));
			Body.Lamps = Vehicle.Lamps;
		}
		if (Body.Mode != Wanted)
		{
			AsTraffic->SetTrafficMode(Wanted, Place.GetUnitAxis(EAxis::X) * Vehicle.Speed);
			Sim->SetExternal(Handle, Wanted == EDreamCityVehicleMode::Physics);
			Body.Mode = Wanted;
			Body.Speed = SpeedController(ThrottleResponse, ThrottleBuildUp);
		}
	});
}

void UDreamCityTrafficComponent::PlaceNear(const double Alpha)
{
	using namespace DreamCityTrafficComponentPrivate;
	for (int32 Slot = 0; Slot < Near.Num(); ++Slot)
	{
		const FNear& Body = Near[Slot];
		AActor* Actor = Body.Actor.Get();
		IDreamCityTrafficVehicle* Vehicle = AsVehicle(Actor);
		if (Vehicle && Body.Mode == EDreamCityVehicleMode::Kinematic && Sim->GetVehicles().IsAlive(Slot))
		{
			// Moved, not put: what it meets on the way it pushes.
			Actor->SetActorTransform(Vehicle->GetTrafficOffset() * Sim->TransformOf(Slot, Alpha), false, nullptr, ETeleportType::None);
		}
	}
}

void UDreamCityTrafficComponent::DriveBodies()
{
	using namespace DreamCityTrafficComponentPrivate;
	TArray<FVector> Way;
	for (int32 Slot = 0; Slot < Near.Num(); ++Slot)
	{
		FNear& Body = Near[Slot];
		AActor* Actor = Body.Actor.Get();
		IDreamCityTrafficVehicle* Vehicle = AsVehicle(Actor);
		if (!Vehicle || !Sim->GetVehicles().IsAlive(Slot))
		{
			continue;
		}
		if (Body.Mode == EDreamCityVehicleMode::Physics)
		{
			const FDreamCityVehicle& State = Sim->GetVehicles()[Slot];
			// Told to go on and going nowhere a while: up against what the traffic does not know of -- a post, a wall. Driven on
			// into it, it would only turn on it till it lost its way; let go of, it stands there, not taken up again. Its driver
			// giving it throttle, not holding it back behind another body or easing it over to the kerb; timed on the traffic's
			// steps, as it is driven.
			const bool bPushed = State.Command >= PressedCommand && Body.Throttle >= PressedThrottle;
			const double BodySpeed = BodyVelocity(Actor).Size2D();
			Body.Pressed = bPushed && BodySpeed < PressedSpeed ? Body.Pressed + Clock.Step : 0.0;
			Body.Crawled = bPushed && BodySpeed < FMath::Min(CrawlSpeed, State.Command * CrawlShare) ? Body.Crawled + Clock.Step : 0.0;
			if (Body.Pressed >= PressedTime || Body.Crawled >= CrawlTime)
			{
				UE_LOG(LogDreamCityAgents, Log, TEXT("%s let go of vehicle %u: told on at %.0f cm/s, throttle %.2f, standing %.1f s, crawling %.1f s at %.0f cm/s"), *GetName(),
					State.Number, State.Command, Body.Throttle, Body.Pressed, Body.Crawled, BodySpeed);
				Lose(Slot, /*bStuck*/ true);
				continue;
			}
			Sim->WayAhead(Sim->GetVehicles().HandleOf(Slot), FMath::Max(1500.0, State.Speed * 2.5), 100.0, Way);
			FDreamCityDriverSettings Settings;
			Settings.WheelBase = Vehicle->GetTrafficWheelBase();
			Settings.MaxSteerAngle = Vehicle->GetTrafficMaxSteerAngle();
			Settings.LookAheadTime = SteerLookAhead;
			Settings.MinLookAhead = MinSteerLookAhead;
			const FTransform Ground = GroundOf(*Actor);
			const FVector Velocity = BodyVelocity(Actor);
			// No faster into a bend than it can turn: the traffic's speed for one is for how hard it is thrown out of it, and a
			// car whose steering is taken back as it goes faster runs wide of a tight corner at that. Held so until all of it is
			// round -- the way ahead is from its front on.
			const double Now = Sim->GetTime();
			const double Bend = DreamCity::Traffic::BendSpeed(Way, Settings.WheelBase, [Vehicle](const double Speed) { return Vehicle->GetTrafficSteerAngleAt(Speed); },
				BendBraking, BendLeast, FMath::Max(State.Command, BendLeast));
			if (Bend < State.Command)
			{
				Body.BendHeld = Now < Body.BendHeldUntil ? FMath::Min(Body.BendHeld, Bend) : Bend;
				Body.BendHeldUntil = Now + Sim->GetKinds()[State.Kind].Length / FMath::Max(Bend, BendLeast);
			}
			const double Target = FMath::Min3(State.Command, Bend, Now < Body.BendHeldUntil ? Body.BendHeld : State.Command);
			const FDreamCityDriveInputs Inputs = DreamCity::Traffic::Drive(Ground, Velocity, Way, Target, Settings, Body.Speed, Clock.Step);
			Body.Throttle = Inputs.Throttle;
			Vehicle->SetDriveInputs(Inputs);
		}
	}
}

void UDreamCityTrafficComponent::TendLoose(const TConstArrayView<FDreamCityViewer> Viewers)
{
	const double DeltaTime = Clock.Step;
	using namespace DreamCityTrafficComponentPrivate;
	const FDreamCityLaneGraph& Graph = Sim->GetGraph();
	for (int32 Index = Loose.Num() - 1; Index >= 0; --Index)
	{
		FLoose& Body = Loose[Index];
		AActor* Actor = Body.Actor.Get();
		if (!IsValid(Actor))
		{
			Loose.RemoveAt(Index);
			continue;
		}
		if (Body.bTaken)
		{
			continue;
		}
		const FTransform Ground = GroundOf(*Actor);
		const double Length = KindSizes[Body.Kind].X;
		Body.Settled = BodyVelocity(Actor).Size() < StandingSpeed ? Body.Settled + DeltaTime : 0.0;
		const bool bSeen = DreamCity::Agents::IsSeen(Ground.GetLocation(), Length * 0.5, Viewers, ViewDistance);
		if (!bSeen && DreamCity::Agents::NearestViewer(Ground.GetLocation(), Viewers) > ActorRadius * 1.2)
		{
			Store(Actor, Body.Kind);
			Loose.RemoveAt(Index);
			continue;
		}
		// Wrecked, it is no car to drive again: it waits to be put away. Nor is one let go of up against what the traffic does
		// not know of: driven again, it would drive into it again.
		const IDreamCityTrafficVehicle* AsTraffic = AsVehicle(Actor);
		if (Body.bStuck || Body.Settled < RejoinTime || Ground.GetUnitAxis(EAxis::Z).Z < 0.7 || (AsTraffic && AsTraffic->IsWrecked()))
		{
			continue;
		}
		// Standing still, upright, in a lane and facing along it: it takes up the lane again, where there is room.
		const FDreamCityTrackPoint Found = Graph.FindNearest(Ground.GetLocation(), 150.0);
		if (!Found.IsValid())
		{
			continue;
		}
		FVector Along;
		Graph.PointAt(Found.Track, Found.Distance, &Along);
		if (FVector::DotProduct(Along, Ground.GetUnitAxis(EAxis::X)) < FMath::Cos(FMath::DegreesToRadians(30.0)))
		{
			continue;
		}
		const double Front = FMath::Clamp(Found.Distance + Length * 0.5, Length, Graph.GetTrack(Found.Track).Length);
		bool bRoom = true;
		Sim->GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& Other)
		{
			if (Other.Place.Track == Found.Track)
			{
				const double OtherBack = Other.Place.Distance - Sim->GetKinds()[Other.Kind].Length;
				bRoom &= OtherBack > Front + 100.0 || Other.Place.Distance < Front - Length - 100.0;
			}
		});
		if (!bRoom)
		{
			continue;
		}
		const FDreamCityAgentHandle Handle = Sim->Add(Found.Track, Front, 0.0, Body.Kind);
		if (!Handle.IsValid())
		{
			continue;
		}
		Sim->SetExternal(Handle, true);
		if (Near.Num() <= Handle.Index)
		{
			Near.SetNum(Handle.Index + 1);
		}
		FNear& Rejoined = Near[Handle.Index];
		Rejoined = FNear();
		Rejoined.Number = Sim->GetVehicles()[Handle.Index].Number;
		Rejoined.Kind = Body.Kind;
		Rejoined.Actor = Actor;
		Rejoined.Mode = EDreamCityVehicleMode::Physics;
		Rejoined.ForcedUntil = Sim->GetTime() + RejoinTime;
		Rejoined.Speed = SpeedController(ThrottleResponse, ThrottleBuildUp);
		// The traffic's vehicle it is now keeps the paint the car had, its lights those of the traffic's.
		if (CarriesLook(Body.Kind))
		{
			PaintKept.Add(Rejoined.Number, DreamCity::Traffic::VehicleLookOn(*Actor));
		}
		Rejoined.Lamps = Sim->GetVehicles()[Handle.Index].Lamps;
		ApplyLook(*Actor, Body.Kind, LookOf(Rejoined.Number, Body.Kind, Rejoined.Lamps));
		Loose.RemoveAt(Index);
	}
}

void UDreamCityTrafficComponent::TendSlowSpans()
{
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this);
	if (!Sim || !Agents || Sim->GetTime() < SlowAt)
	{
		return;
	}
	SlowAt = Sim->GetTime() + 0.5;
	TArray<FDreamCityTrackSpan> Spans;
	const FDreamCityLaneGraph& Graph = Sim->GetGraph();
	// None taken while the world has the traffic take none, nor what came meanwhile after (Life.md, Profiles).
	const UDreamCityDirectionSubsystem* Direction = UDreamCityDirectionSubsystem::Get(this);
	const bool bTakes = !Direction || Direction->TrafficTakesStimuli();
	TSet<int32> Standing;
	for (const FDreamCityStimulus& Stimulus : Agents->GetStimuli())
	{
		Standing.Add(Stimulus.Incident);
		if (!bTakes)
		{
			Untaken.Add(Stimulus.Incident);
		}
		if (Untaken.Contains(Stimulus.Incident) || (Direction && !DreamCityProfileTakes(Direction->GetCrowdProfile(), Stimulus))
			|| DreamCity::Stimuli::TierOf(Stimulus.Strength) < EDreamCityReactionTier::Scare)
		{
			continue;
		}
		// Of each lane near it, the stretch within reach of it, a step of 2 m at a time.
		for (const int32 Track : Graph.TracksNear(Stimulus.Location, SlowReach))
		{
			const FDreamCityTrack& Of = Graph.GetTrack(Track);
			double From = -1.0;
			double To = -1.0;
			for (double Along = 0.0; Along <= Of.Length; Along += 200.0)
			{
				if (FVector::DistSquared2D(Graph.PointAt(Track, Along), Stimulus.Location) <= FMath::Square(double(SlowReach)))
				{
					From = From < 0.0 ? Along : From;
					To = Along;
				}
			}
			if (From >= 0.0)
			{
				Spans.Add({ Track, From, FMath::Min(To + 200.0, Of.Length) });
			}
		}
	}
	for (auto It = Untaken.CreateIterator(); It; ++It)
	{
		if (!Standing.Contains(*It))
		{
			It.RemoveCurrent();
		}
	}
	if (Spans.IsEmpty() && !bSlowing)
	{
		return;
	}
	bSlowing = !Spans.IsEmpty();
	Sim->SetSlowSpans(Spans, SlowSpeed / 0.036);
}

void UDreamCityTrafficComponent::TendShut()
{
	const UWorld* World = GetWorld();
	const UDreamCityData* Data = PreparedCity.Get();
	const IDreamCityRegionState* State = World && (bTrafficReachOnly || bRouteRoundBlockades) ? DreamCity::Regions::StateOf(*World) : nullptr;
	const uint32 Version = State ? State->GetRegionsVersion() : 0;
	if (!Sim || !Data || (bShutTold && State == ShutState && Version == ShutVersion))
	{
		return;
	}
	bShutTold = true;
	ShutState = State;
	ShutVersion = Version;
	// Each lane each closed blockade of the city crosses; none where the regions are not kept, or vehicles go anywhere.
	const FDreamCityLaneGraph& Graph = Sim->GetGraph();
	TBitArray<> Shut(false, Graph.GetTracks().Num());
	if (State)
	{
		for (const FDreamCityBlockade& Blockade : Data->Blockades)
		{
			if (State->IsBlockadeClosed(Blockade.Id))
			{
				for (const int32 Track : Graph.TracksAcross(Blockade.Location, FVector(Blockade.Across, 0.0), Blockade.Width, Blockade.MinZ, Blockade.MaxZ))
				{
					Shut[Track] = true;
				}
			}
		}
	}
	// Closed to the vehicles' ways: the blockades', and each road closed, its lanes and the movements onto them.
	TBitArray<> Closed = bRouteRoundBlockades ? Shut : TBitArray<>(false, Graph.GetTracks().Num());
	if (!ClosedRoads.IsEmpty())
	{
		const TArray<FDreamCityId> Roads = GetClosedRoads();
		const int32 Lanes = FMath::Min(Graph.NumLanes(), Data->Traffic.Lanes.Num());
		for (int32 Lane = 0; Lane < Lanes; ++Lane)
		{
			if (Roads.Contains(Data->Traffic.Lanes[Lane].SubEdge))
			{
				Closed[Lane] = true;
				for (const int32 Movement : Graph.PreviousOf(Lane))
				{
					Closed[Movement] = true;
				}
			}
		}
	}
	Sim->SetClosed(MoveTemp(Closed));
	Sim->SetShut(bTrafficReachOnly ? MoveTemp(Shut) : TBitArray<>());
}

void UDreamCityTrafficComponent::TendFades()
{
	const UDreamCityDirectionSubsystem* Direction = UDreamCityDirectionSubsystem::Get(this);
	TArray<FDreamCityFadeOut> Volumes;
	if (Direction)
	{
		Direction->GetFadeOuts(Volumes);
		Volumes.RemoveAll([](const FDreamCityFadeOut& Each) { return !Each.bVehiclesToo; });
	}
	// None comes where it fades them.
	if (Sim)
	{
		Sim->SetNoneSpawnAt(Volumes.IsEmpty() ? TFunction<bool(const FVector&)>() : TFunction<bool(const FVector&)>([Volumes](const FVector& At)
		{
			return Volumes.ContainsByPredicate([&At](const FDreamCityFadeOut& Volume) { return Volume.Contains(At); });
		}));
	}
	if (!Sim || (Volumes.IsEmpty() && Fading.IsEmpty()))
	{
		return;
	}
	// In one, faded for as long as it says, then gone; any a game drives, the game's.
	const double Now = Sim->GetTime();
	const TDreamCityAgentPool<FDreamCityVehicle>& Traffic = Sim->GetVehicles();
	TSet<uint32> Present;
	TArray<TPair<FDreamCityAgentHandle, uint32>> Gone;
	Traffic.ForEach([&](const int32 Slot, const FDreamCityVehicle& Vehicle)
	{
		if (Vehicle.bExternal)
		{
			return;
		}
		Present.Add(Vehicle.Number);
		TPair<double, double>* Since = Fading.Find(Vehicle.Number);
		if (!Since && !Volumes.IsEmpty())
		{
			const FVector Here = Sim->TransformOf(Slot, 1.0).GetLocation();
			for (const FDreamCityFadeOut& Volume : Volumes)
			{
				if (Volume.Contains(Here))
				{
					Since = &Fading.Add(Vehicle.Number, { Now, double(FMath::Max(Volume.WhitenTime, 0.0f) + FMath::Max(Volume.FadeTime, 0.0f)) });
					break;
				}
			}
		}
		if (Since && Now - Since->Key >= Since->Value)
		{
			Gone.Emplace(Traffic.HandleOf(Slot), Vehicle.Number);
		}
	});
	for (auto It = Fading.CreateIterator(); It; ++It)
	{
		if (!Present.Contains(It.Key()))
		{
			It.RemoveCurrent();
		}
	}
	for (const TPair<FDreamCityAgentHandle, uint32>& Each : Gone)
	{
		Fading.Remove(Each.Value);
		Sim->Remove(Each.Key);
		++FadedAway;
	}
}

bool UDreamCityTrafficComponent::IsCrash(const FVector& Mine, const FVector& Theirs, const FVector& Normal, const double Speed)
{
	const FVector Across = Normal.GetSafeNormal();
	return !Across.IsNearlyZero() && FMath::Abs(FVector::DotProduct(Mine - Theirs, Across)) >= Speed;
}

void UDreamCityTrafficComponent::OnVehicleHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComponent, FVector NormalImpulse, const FHitResult& Hit)
{
	using namespace DreamCityTrafficComponentPrivate;
	// Come together hard with another vehicle, or with what does not move -- not someone, whose being hit is the crowd's to tell:
	// a crash, told once for the two of them a while (Life.md, Reactions).
	if (Sim && HitComponent && HitComponent->GetOwner() && !ParkedActors.Contains(HitComponent->GetOwner()))
	{
		const bool bPerson = OtherActor && OtherActor->IsA<ACharacter>();
		const FVector Mine = HitComponent->IsSimulatingPhysics() ? HitComponent->GetPhysicsLinearVelocity() : HitComponent->GetOwner()->GetVelocity();
		const FVector Theirs = OtherComponent && OtherComponent->IsSimulatingPhysics() ? OtherComponent->GetPhysicsLinearVelocity()
			: OtherActor ? OtherActor->GetVelocity() : FVector::ZeroVector;
		if (!bPerson && IsCrash(Mine, Theirs, Hit.ImpactNormal, CrashSpeed))
		{
			FNear* Mine_ = Near.FindByPredicate([HitComponent](const FNear& Each) { return Each.Actor.Get() == HitComponent->GetOwner(); });
			FNear* Other = OtherActor ? Near.FindByPredicate([OtherActor](const FNear& Each) { return Each.Actor.Get() == OtherActor; }) : nullptr;
			const double Now = Sim->GetTime();
			if (Mine_ && Mine_->CrashedUntil <= Now && (!Other || Other->CrashedUntil <= Now))
			{
				UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this);
				if (Agents)
				{
					FDreamCityAgentEvent Event;
					Event.Tag = DreamCity::Tags::VehicleCrashed;
					Event.Location = Hit.ImpactPoint.IsNearlyZero() ? HitComponent->GetOwner()->GetActorLocation() : FVector(Hit.ImpactPoint);
					Event.Actor = HitComponent->GetOwner();
					Event.Other = OtherActor;
					Event.Speed = float(FMath::Abs(FVector::DotProduct(Mine - Theirs, Hit.ImpactNormal.GetSafeNormal())));
					Agents->Tell(MoveTemp(Event));
				}
			}
			for (FNear* Body : { Mine_, Other })
			{
				if (Body)
				{
					Body->CrashedUntil = Now + CrashTime;
				}
			}
		}
	}
	// Hit by something that moves -- a body, a pawn -- it becomes a body for a while; what stands does not count.
	const bool bMoving = Cast<APawn>(OtherActor) || (OtherComponent && OtherComponent->IsSimulatingPhysics());
	if (!Sim || !HitComponent || !bMoving)
	{
		return;
	}
	const double Speed = OtherComponent && OtherComponent->IsSimulatingPhysics() ? OtherComponent->GetPhysicsLinearVelocity().Size()
		: OtherActor ? OtherActor->GetVelocity().Size() : 0.0;
	if (const int32* Spot = ParkedActors.Find(HitComponent->GetOwner()))
	{
		Unpark(*Spot, false);
		Tell(DreamCity::Tags::VehicleUnparked, HitComponent->GetOwner(), OtherActor, Speed);
		return;
	}
	for (FNear& Body : Near)
	{
		if (Body.Actor.Get() == HitComponent->GetOwner())
		{
			// Told once a while, not at every touch of a long scrape.
			if (Body.ForcedUntil <= Sim->GetTime())
			{
				Tell(DreamCity::Tags::VehicleHit, HitComponent->GetOwner(), OtherActor, Speed);
			}
			Body.ForcedUntil = Sim->GetTime() + HitTime;
			return;
		}
	}
}

int32 UDreamCityTrafficComponent::NumActors(const EDreamCityVehicleMode Mode) const
{
	if (Mode == EDreamCityVehicleMode::Stored)
	{
		int32 Kept = 0;
		for (const TArray<TWeakObjectPtr<AActor>>& Kind : Pool)
		{
			Kept += Kind.Num();
		}
		return Kept;
	}
	int32 Count = 0;
	for (const FNear& Body : Near)
	{
		Count += Body.Actor.IsValid() && Body.Mode == Mode ? 1 : 0;
	}
	return Count;
}

AActor* UDreamCityTrafficComponent::GetVehicleActor(const int32 Slot) const
{
	return Near.IsValidIndex(Slot) ? Near[Slot].Actor.Get() : nullptr;
}

EDreamCityVehicleMode UDreamCityTrafficComponent::GetVehicleMode(const int32 Slot) const
{
	return Near.IsValidIndex(Slot) && Near[Slot].Actor.IsValid() ? Near[Slot].Mode : EDreamCityVehicleMode::Stored;
}

AActor* UDreamCityTrafficComponent::FindVehicleNear(const FVector Location, const float Radius) const
{
	AActor* Best = nullptr;
	double Nearest = Radius;
	const auto Consider = [&](AActor* Actor)
	{
		if (IsValid(Actor) && FVector::Dist(Actor->GetActorLocation(), Location) <= Nearest)
		{
			Nearest = FVector::Dist(Actor->GetActorLocation(), Location);
			Best = Actor;
		}
	};
	for (const FNear& Body : Near)
	{
		Consider(Body.Actor.Get());
	}
	for (const FLoose& Body : Loose)
	{
		if (!Body.bTaken)
		{
			Consider(Body.Actor.Get());
		}
	}
	for (const TPair<TWeakObjectPtr<AActor>, int32>& Car : ParkedActors)
	{
		Consider(Car.Key.Get());
	}
	return Best;
}

bool UDreamCityTrafficComponent::TakeVehicle(AActor* Vehicle)
{
	using namespace DreamCityTrafficComponentPrivate;
	if (!Sim || !IsValid(Vehicle))
	{
		return false;
	}
	// The player's from now on, to drive as its own settings say.
	const auto Hand = [Vehicle]
	{
		if (IDreamCityTrafficVehicle* Taken = AsVehicle(Vehicle))
		{
			Taken->SetTaken(true);
		}
	};
	if (const int32* Spot = ParkedActors.Find(Vehicle))
	{
		Unpark(*Spot, true);
		Hand();
		Tell(DreamCity::Tags::VehicleTaken, Vehicle, nullptr, 0.0);
		return true;
	}
	for (FLoose& Body : Loose)
	{
		if (Body.Actor.Get() == Vehicle)
		{
			Body.bTaken = true;
			Hand();
			Tell(DreamCity::Tags::VehicleTaken, Vehicle, nullptr, 0.0);
			return true;
		}
	}
	for (int32 Slot = 0; Slot < Near.Num(); ++Slot)
	{
		FNear& Body = Near[Slot];
		if (Body.Actor.Get() != Vehicle || !Sim->GetVehicles().IsAlive(Slot))
		{
			continue;
		}
		const FDreamCityVehicle& State = Sim->GetVehicles()[Slot];
		if (Body.Mode != EDreamCityVehicleMode::Physics)
		{
			AsVehicle(Vehicle)->SetTrafficMode(EDreamCityVehicleMode::Physics, Sim->TransformOf(Slot, 1.0).GetUnitAxis(EAxis::X) * State.Speed);
		}
		AsVehicle(Vehicle)->SetDriveInputs(FDreamCityDriveInputs());
		FLoose& Taken = Loose.AddDefaulted_GetRef();
		Taken.Actor = Vehicle;
		Taken.Kind = State.Kind;
		Taken.bTaken = true;
		Hand();
		Tell(DreamCity::Tags::VehicleTaken, Vehicle, nullptr, State.Speed);
		Sim->Remove(Sim->GetVehicles().HandleOf(Slot));
		Body = FNear();
		return true;
	}
	return false;
}

void UDreamCityTrafficComponent::ReleaseVehicle(AActor* Vehicle)
{
	for (FLoose& Body : Loose)
	{
		if (Body.Actor.Get() == Vehicle)
		{
			Body.bTaken = false;
			Body.Settled = 0.0;
			// The traffic's again, to drive as it needs.
			if (IDreamCityTrafficVehicle* Given = DreamCityTrafficComponentPrivate::AsVehicle(Vehicle))
			{
				Given->SetTaken(false);
			}
			if (Vehicle)
			{
				ShowHazards(*Vehicle, Body.Kind);
			}
		}
	}
}

void UDreamCityTrafficComponent::Draw(const double Alpha)
{
	DREAMCITY_SCOPE(STAT_DreamCityTrafficDraw);
	using namespace DreamCityTrafficComponentPrivate;
	const TDreamCityAgentPool<FDreamCityVehicle>& Traffic = Sim->GetVehicles();
	const int32 LampWritesBefore = LampWrites;
	ON_SCOPE_EXIT
	{
		INC_DWORD_STAT_BY(STAT_DreamCityLampWrites, LampWrites - LampWritesBefore);
	};
	if (Drawn.Num() < Traffic.Slots())
	{
		Drawn.SetNum(Traffic.Slots());
	}
	// What each instance carries as its look (DreamCityVehicleLook.h), set as it is given a vehicle; all of the traffic's
	// again once night falls or lifts, their headlights on or off with it.
	const auto SetLook = [this](const int32 Kind, const int32 Instance, const DreamCity::Traffic::FDreamCityVehicleLook& Look)
	{
		if (!CarriesLook(Kind))
		{
			return;
		}
		if (Looks[Kind].Num() <= Instance)
		{
			Looks[Kind].SetNum(Instance + 1);
		}
		Looks[Kind][Instance] = Look;
	};
	if (TendHeadlights())
	{
		for (const FDrawn& Instance : Drawn)
		{
			if (Instance.Instance != INDEX_NONE)
			{
				SetLook(Instance.Kind, Instance.Instance, LookOf(Instance.Number, Instance.Kind, Instance.Lamps));
			}
		}
	}
	// An instance drawing a vehicle that went, or whose slot another took, is hidden and kept for the next.
	for (int32 Slot = 0; Slot < Drawn.Num(); ++Slot)
	{
		FDrawn& Instance = Drawn[Slot];
		const bool bActor = Near.IsValidIndex(Slot) && Near[Slot].Actor.IsValid();
		if (Instance.Instance != INDEX_NONE && (!Traffic.IsAlive(Slot) || Traffic[Slot].Number != Instance.Number || bActor))
		{
			Placed[Instance.Kind][Instance.Instance] = Hidden;
			Spare[Instance.Kind].Add(Instance.Instance);
			Instance = FDrawn();
		}
	}
	Traffic.ForEach([&](const int32 Slot, const FDreamCityVehicle& Vehicle)
	{
		// A vehicle that is an actor draws itself.
		if (Near.IsValidIndex(Slot) && Near[Slot].Actor.IsValid())
		{
			return;
		}
		FDrawn& Instance = Drawn[Slot];
		if (Instance.Instance == INDEX_NONE)
		{
			Instance.Number = Vehicle.Number;
			Instance.Kind = Vehicle.Kind;
			Instance.Instance = Spare[Vehicle.Kind].IsEmpty() ? Placed[Vehicle.Kind].Add(Hidden) : Spare[Vehicle.Kind].Pop(EAllowShrinking::No);
			Instance.Lamps = Vehicle.Lamps;
			SetLook(Instance.Kind, Instance.Instance, LookOf(Vehicle.Number, Vehicle.Kind, Vehicle.Lamps));
		}
		else if (Instance.Lamps != Vehicle.Lamps)
		{
			// Its lamps changed: those of its look alone, sent with the looks that changed.
			Instance.Lamps = Vehicle.Lamps;
			if (CarriesLook(Instance.Kind) && Looks[Instance.Kind].IsValidIndex(Instance.Instance))
			{
				Looks[Instance.Kind][Instance.Instance].Flags = LookOf(Vehicle.Number, Vehicle.Kind, Vehicle.Lamps).Flags;
				++LampWrites;
			}
		}
		Placed[Instance.Kind][Instance.Instance] = MeshPlacements[Instance.Kind] * Sim->TransformOf(Slot, Alpha);
	});
	// Parked cars round the players that are no actors: an instance each.
	TSet<int32> Standing;
	for (const int32 Spot : ParkedNear)
	{
		if (Parked[Spot].Kind != INDEX_NONE && !Parked[Spot].bGone && !Parked[Spot].Actor.IsValid())
		{
			Standing.Add(Spot);
		}
	}
	for (int32 Spot = 0; Spot < Parked.Num(); ++Spot)
	{
		FParked& Car = Parked[Spot];
		if (Car.Instance != INDEX_NONE && !Standing.Contains(Spot))
		{
			Placed[Car.Kind][Car.Instance] = Hidden;
			Spare[Car.Kind].Add(Car.Instance);
			Car.Instance = INDEX_NONE;
		}
	}
	for (const int32 Spot : Standing)
	{
		FParked& Car = Parked[Spot];
		if (Car.Instance == INDEX_NONE)
		{
			Car.Instance = Spare[Car.Kind].IsEmpty() ? Placed[Car.Kind].Add(Hidden) : Spare[Car.Kind].Pop(EAllowShrinking::No);
			SetLook(Car.Kind, Car.Instance, SpotLooks[Spot]);
		}
		Placed[Car.Kind][Car.Instance] = MeshPlacements[Car.Kind] * ParkedFrameOf(Spot);
		// Sliding in or out, signalling the way it goes.
		if (Slides.Contains(Spot))
		{
			DreamCity::Traffic::FDreamCityVehicleLook Look = SpotLooks[Spot];
			const bool bToKerb = Slides[Spot].bIn;
			Look.Flags |= (bToKerb == (Sim->GetSettings().bKeepRight)) ? DreamCity::Traffic::VehicleFlags::TurnRight : DreamCity::Traffic::VehicleFlags::TurnLeft;
			SetLook(Car.Kind, Car.Instance, Look);
		}
	}
	for (int32 Kind = 0; Kind < Meshes.Num(); ++Kind)
	{
		UInstancedStaticMeshComponent* Mesh = Meshes[Kind];
		if (!IsValid(Mesh))
		{
			continue;
		}
		while (Mesh->GetInstanceCount() < Placed[Kind].Num())
		{
			Mesh->AddInstance(Hidden, /*bWorldSpace*/ true);
		}
		Sent.SetNum(Placed.Num());
		int32 First = INDEX_NONE;
		int32 Last = INDEX_NONE;
		if (DreamCity::Agents::ChangedRange(Placed[Kind], Sent[Kind], First, Last))
		{
			Mesh->BatchUpdateInstancesTransforms(First, TArrayView<const FTransform>(Placed[Kind].GetData() + First, Last - First + 1), /*bWorldSpace*/ true,
				/*bMarkRenderStateDirty*/ true, /*bTeleport*/ false);
		}
		// The looks that changed, sent once the instances are there.
		bool bLooked = false;
		SentLooks[Kind].SetNum(Looks[Kind].Num());
		for (int32 Instance = 0; Instance < Looks[Kind].Num() && Instance < Mesh->GetInstanceCount(); ++Instance)
		{
			if (Looks[Kind][Instance] != SentLooks[Kind][Instance])
			{
				const TStaticArray<float, DreamCity::Traffic::VehicleLookFloats> Floats = Looks[Kind][Instance].ToFloats();
				Mesh->SetCustomData(Instance, MakeArrayView(Floats.GetData(), Floats.Num()), /*bMarkRenderStateDirty*/ false);
				SentLooks[Kind][Instance] = Looks[Kind][Instance];
				bLooked = true;
			}
		}
		if (bLooked)
		{
			Mesh->MarkRenderStateDirty();
		}
	}
	// The traffic's actors: their headlights on or off with the night, all of them; their lamps as they drive, each whose lamps
	// changed.
	const bool bAll = bHeadlightsChanged;
	bHeadlightsChanged = false;
	for (int32 Slot = 0; Slot < Near.Num(); ++Slot)
	{
		FNear& Body = Near[Slot];
		AActor* Actor = Body.Actor.Get();
		if (!Actor)
		{
			continue;
		}
		const uint16 Lamps = Traffic.IsAlive(Slot) && Traffic[Slot].Number == Body.Number ? Traffic[Slot].Lamps : Body.Lamps;
		if (bAll || Lamps != Body.Lamps)
		{
			LampWrites += !bAll && CarriesLook(Body.Kind) ? 1 : 0;
			Body.Lamps = Lamps;
			ApplyLook(*Actor, Body.Kind, LookOf(Body.Number, Body.Kind, Lamps));
		}
	}
}

bool UDreamCityTrafficComponent::TendHeadlights()
{
	const UWorld* World = GetWorld();
	const UDreamCityShownSubsystem* Switch = World ? World->GetSubsystem<UDreamCityShownSubsystem>() : nullptr;
	const bool bNight = Switch && Switch->IsNight();
	if (bNight == bHeadlights)
	{
		return false;
	}
	bHeadlights = bNight;
	bHeadlightsChanged = true;
	return true;
}

bool UDreamCityTrafficComponent::CarriesLook(const int32 Kind) const
{
	return KindLooks.IsValidIndex(Kind) && KindLooks[Kind];
}

void UDreamCityTrafficComponent::ApplyLook(AActor& Actor, const int32 Kind, const DreamCity::Traffic::FDreamCityVehicleLook& Look) const
{
	if (CarriesLook(Kind))
	{
		DreamCity::Traffic::ApplyVehicleLook(Actor, Look);
	}
}

void UDreamCityTrafficComponent::ShowHazards(AActor& Actor, const int32 Kind) const
{
	using namespace DreamCity::Traffic;
	if (CarriesLook(Kind))
	{
		FDreamCityVehicleLook Look = VehicleLookOn(Actor);
		Look.Flags |= VehicleFlags::TurnLeft | VehicleFlags::TurnRight;
		ApplyVehicleLook(Actor, Look);
	}
}

DreamCity::Traffic::FDreamCityVehicleLook UDreamCityTrafficComponent::LookOf(const uint32 Number, const int32 Kind, const uint16 Lamps) const
{
	using namespace DreamCity::Traffic;
	FDreamCityVehicleLook Look;
	if (!CarriesLook(Kind))
	{
		return Look;
	}
	if (const FDreamCityVehicleLook* Kept = PaintKept.Find(Number))
	{
		Look = *Kept;
	}
	else if (KindPalettes.IsValidIndex(Kind))
	{
		Look = PaintFor(DreamCity::SeedFor(PaintSeed, *FString::Printf(TEXT("%u"), Number)), KindPalettes[Kind], KindLiveries[Kind]);
	}
	// Its paint as it was given; its lights the traffic's: the position lights on, the headlights with the night, the brake
	// lights and turn signals as it drives.
	constexpr uint32 Driven = VehicleFlags::Brake | VehicleFlags::TurnLeft | VehicleFlags::TurnRight | VehicleFlags::Reversing;
	Look.Flags = (Look.Flags & VehicleFlags::Painted) | VehicleFlags::FrontPosition | VehicleFlags::RearPosition | (bHeadlights ? VehicleFlags::Headlights : 0u)
		| (uint32(Lamps) & Driven);
	return Look;
}

DreamCity::Traffic::FDreamCityVehicleLook UDreamCityTrafficComponent::GetVehicleLook(const int32 Slot) const
{
	if (!Sim || !Sim->GetVehicles().IsAlive(Slot))
	{
		return DreamCity::Traffic::FDreamCityVehicleLook();
	}
	const FDreamCityVehicle& Vehicle = Sim->GetVehicles()[Slot];
	return LookOf(Vehicle.Number, Vehicle.Kind, Vehicle.Lamps);
}

DreamCity::Traffic::FDreamCityVehicleLook UDreamCityTrafficComponent::GetParkedLook(const int32 Spot) const
{
	return Parked.IsValidIndex(Spot) && Parked[Spot].Kind != INDEX_NONE && SpotLooks.IsValidIndex(Spot) ? SpotLooks[Spot] : DreamCity::Traffic::FDreamCityVehicleLook();
}

bool UDreamCityTrafficComponent::GetDrawnInstance(const int32 Slot, int32& OutKind, int32& OutInstance) const
{
	if (!Drawn.IsValidIndex(Slot) || Drawn[Slot].Instance == INDEX_NONE)
	{
		return false;
	}
	OutKind = Drawn[Slot].Kind;
	OutInstance = Drawn[Slot].Instance;
	return true;
}

bool UDreamCityTrafficComponent::GetParkedInstance(const int32 Spot, int32& OutKind, int32& OutInstance) const
{
	if (!Parked.IsValidIndex(Spot) || Parked[Spot].Instance == INDEX_NONE)
	{
		return false;
	}
	OutKind = Parked[Spot].Kind;
	OutInstance = Parked[Spot].Instance;
	return true;
}

void UDreamCityTrafficComponent::OnRegister()
{
	Super::OnRegister();
	if (UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this))
	{
		Agents->AddAgents(this);
		Hearing = Agents->OnAgentEvent.AddUObject(this, &UDreamCityTrafficComponent::HearEvent);
	}
	// Its vehicles going by stir the fallen leaves near the view: each where its middle is, the way it goes and how fast, the
	// harder the faster, as hard as can be at 50 km/h.
	if (const UWorld* World = GetWorld())
	{
		StirName = FName(*FString::Printf(TEXT("Traffic_%u"), GetUniqueID()));
		const TWeakObjectPtr<UDreamCityTrafficComponent> Weak(this);
		DreamCity::Leaves::AddStirSource(World, StirName, [Weak](const UWorld&, const FVector& View, const double Radius, TArray<FDreamCityStir>& Out)
		{
			const UDreamCityTrafficComponent* Traffic = Weak.Get();
			const FDreamCityVehicleSim* Sim = Traffic ? Traffic->GetSim() : nullptr;
			if (!Sim)
			{
				return;
			}
			const uint64 Of = static_cast<uint64>(Traffic->GetUniqueID()) << 32;
			Sim->GetVehicles().ForEach([Sim, &View, Radius, &Out, Of](const int32 Slot, const FDreamCityVehicle& Vehicle)
			{
				if (Vehicle.Speed <= 0.0)
				{
					return;
				}
				const FTransform Place = Sim->TransformOf(Slot, 1.0);
				if (FVector::DistSquaredXY(Place.GetLocation(), View) > Radius * Radius)
				{
					return;
				}
				FDreamCityStir& Stir = Out.AddDefaulted_GetRef();
				Stir.At = Place.GetLocation();
				Stir.Velocity = Place.GetUnitAxis(EAxis::X) * Vehicle.Speed;
				Stir.Strength = static_cast<float>(FMath::Clamp(Vehicle.Speed / (5000.0 / 3.6), 0.0, 1.0));
				Stir.Kind = EDreamCityStirKind::Vehicle;
				Stir.Key = Of | static_cast<uint32>(Slot);
			});
		});
		// And its wheels tread on the ground round the player (DreamCity::Trails), by the same name.
		DreamCity::TrafficTrails::Add(*this, StirName);
	}
}

void UDreamCityTrafficComponent::OnUnregister()
{
	DreamCity::Leaves::RemoveStirSource(GetWorld(), StirName);
	DreamCity::TrafficTrails::Remove(GetWorld(), StirName);
	if (UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this))
	{
		Agents->RemoveAgents(this);
		Agents->OnAgentEvent.Remove(Hearing);
		Agents->SetMovers(this, {});
	}
	Hearing.Reset();
	Discard();
	Super::OnUnregister();
}

void UDreamCityTrafficComponent::Tell(const FGameplayTag& Tag, AActor* Actor, AActor* Other, const double Speed) const
{
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this);
	if (!Agents)
	{
		return;
	}
	FDreamCityAgentEvent Event;
	Event.Tag = Tag;
	Event.Location = Actor ? Actor->GetActorLocation() : FVector::ZeroVector;
	Event.Actor = Actor;
	Event.Other = Other;
	Event.Speed = float(Speed);
	Agents->Tell(MoveTemp(Event));
}

bool UDreamCityTrafficComponent::HasBehaviours() const
{
	return Behaviour.IsValid() || Vehicles.ContainsByPredicate([](const FDreamCityVehicleType& Type)
	{
		return Type.Behaviour.IsValid() || (Type.Duty != EDreamCityDuty::None && Type.Role == EDreamCityVehicleRole::Car);
	});
}

const FStateTreeReference* UDreamCityTrafficComponent::BehaviourOf(const int32 Kind) const
{
	// A line's bus or tram runs its line, and nothing else.
	if (Sim && Sim->GetKinds().IsValidIndex(Kind) && Sim->GetKinds()[Kind].bBus)
	{
		return nullptr;
	}
	const int32 Type = KindTypes.IsValidIndex(Kind) ? KindTypes[Kind] : INDEX_NONE;
	if (Vehicles.IsValidIndex(Type) && Vehicles[Type].Behaviour.IsValid())
	{
		return &Vehicles[Type].Behaviour;
	}
	// On duty: the library's for it.
	if (DutyBehaviours.IsValidIndex(Kind) && DutyBehaviours[Kind].IsValid())
	{
		return &DutyBehaviours[Kind];
	}
	return Behaviour.IsValid() ? &Behaviour : nullptr;
}

void UDreamCityTrafficComponent::InstallPolicy()
{
	if (!Sim)
	{
		return;
	}
	if (HasBehaviours())
	{
		Sim->SetPolicy(MakeShared<FDreamCityVehicleBehaviourPolicy>(this, Policy));
	}
	else
	{
		Sim->SetPolicy(Policy);
	}
}

const FDreamCityVehicle* UDreamCityTrafficComponent::FindVehicle(const int32 Number) const
{
	const int32* Slot = SlotsByNumber.Find(Number);
	if (!Slot || !Sim || !Sim->GetVehicles().IsAlive(*Slot))
	{
		return nullptr;
	}
	const FDreamCityVehicle& Vehicle = Sim->GetVehicles()[*Slot];
	return int32(Vehicle.Number) == Number ? &Vehicle : nullptr;
}

int32 UDreamCityTrafficComponent::GetRoadRank(const int32 Track) const
{
	return TrackRanks.IsValidIndex(Track) ? TrackRanks[Track] : INDEX_NONE;
}

FDreamCityAgent UDreamCityTrafficComponent::AgentOf(const int32 Slot, const FDreamCityVehicle& Vehicle) const
{
	FDreamCityAgent Agent;
	Agent.Kind = EDreamCityAgentKind::Vehicle;
	Agent.Number = int32(Vehicle.Number);
	Agent.Type = KindTypes.IsValidIndex(Vehicle.Kind) ? KindTypes[Vehicle.Kind] : INDEX_NONE;
	const FTransform Place = Sim->TransformOf(Slot, 1.0);
	Agent.Location = Place.GetLocation();
	Agent.Forward = Place.GetUnitAxis(EAxis::X);
	Agent.Speed = float(Vehicle.Speed);
	Agent.Standing = float(Vehicle.Standing);
	const FNear* Body = Near.IsValidIndex(Slot) && Near[Slot].Number == Vehicle.Number && Near[Slot].Actor.IsValid() ? &Near[Slot] : nullptr;
	Agent.Tier = !Body ? EDreamCityTier::Far : Body->Mode == EDreamCityVehicleMode::Physics ? EDreamCityTier::Body
		: Body->Mode == EDreamCityVehicleMode::Kinematic ? EDreamCityTier::Near : EDreamCityTier::Far;
	return Agent;
}

AActor* UDreamCityTrafficComponent::ActorOf(const int32 Slot, const FDreamCityVehicle& Vehicle) const
{
	return Near.IsValidIndex(Slot) && Near[Slot].Number == Vehicle.Number && Near[Slot].Mode != EDreamCityVehicleMode::Stored ? Near[Slot].Actor.Get() : nullptr;
}

FDreamCityBrain* UDreamCityTrafficComponent::BrainFor(const FDreamCityVehicle& Vehicle)
{
	const int32 Number = int32(Vehicle.Number);
	if (FDreamCityBrain* Found = Brains.Find(Number))
	{
		return Found;
	}
	const FStateTreeReference* Of = BehaviourOf(Vehicle.Kind);
	if (!Of || !Sim || Unstarted.Contains(Number))
	{
		return nullptr;
	}
	// One just made, or come onto a lane before its behaviour ran: as it is on its track.
	FDreamCityAgent Agent;
	Agent.Number = Number;
	Agent.Type = KindTypes.IsValidIndex(Vehicle.Kind) ? KindTypes[Vehicle.Kind] : INDEX_NONE;
	FVector Forward = FVector::ForwardVector;
	Agent.Location = Sim->GetGraph().PointAt(Vehicle.Place.Track, Vehicle.Place.Distance, &Forward);
	Agent.Forward = Forward;
	Agent.Speed = float(Vehicle.Speed);
	FDreamCityBrain* Started = Brains.Start(Agent, nullptr, *Of, Sim->GetTime());
	if (!Started)
	{
		Unstarted.Add(Number);
	}
	return Started;
}

int32 UDreamCityTrafficComponent::ChooseTurnByBehaviour(const FDreamCityVehicleSim& Traffic, const FDreamCityTurnChoice& Choice, FDreamCityRandom& Random)
{
	FDreamCityBrain* Brain = BrainFor(*Choice.Vehicle);
	const FDreamCityTurnRule* Rule = Brain ? Brain->Mind.FindRule<FDreamCityTurnRule>() : nullptr;
	if (!Rule)
	{
		return INDEX_NONE;
	}
	if (Rule->Mode == EDreamCityTurnMode::Sweep || Rule->Mode == EDreamCityTurnMode::Within || Rule->Mode == EDreamCityTurnMode::MinRank)
	{
		return ChooseTurnByRule(Choice, Random, *Rule);
	}
	if (Rule->Mode != EDreamCityTurnMode::Ask)
	{
		return DreamCity::Traffic::ChooseTurn(Traffic, Choice, Random, *Rule);
	}
	const FDreamCityTurnQuestion Question = DreamCity::Traffic::MakeQuestion(Traffic, Choice);
	const FInstancedStruct Answer = Brains.Ask(*Brain, DreamCity::Tags::DecideTurn, FConstStructView::Make(Question), Traffic.GetTime());
	const FDreamCityTurnAnswer* Given = Answer.GetPtr<FDreamCityTurnAnswer>();
	return Given ? DreamCity::Traffic::TurnOfAnswer(Traffic, Choice, *Given) : INDEX_NONE;
}

int32 UDreamCityTrafficComponent::ChooseTurnByRule(const FDreamCityTurnChoice& Choice, FDreamCityRandom& Random, const FDreamCityTurnRule& Rule)
{
	if (!Sim || Choice.Movements.IsEmpty())
	{
		return INDEX_NONE;
	}
	// Within no district named: its type's zone, a patrol's.
	if (Rule.Mode == EDreamCityTurnMode::Within && Rule.District.IsNone() && Choice.Vehicle && !GetZone(Choice.Vehicle->Kind).IsNone())
	{
		FDreamCityTurnRule Zoned = Rule;
		Zoned.District = GetZone(Choice.Vehicle->Kind);
		return ChooseTurnByRule(Choice, Random, Zoned);
	}
	const FDreamCityLaneGraph& Graph = Sim->GetGraph();
	const auto Onto = [&Graph](const int32 Movement)
	{
		const TConstArrayView<int32> Next = Graph.NextOf(Movement);
		return Next.IsEmpty() ? INDEX_NONE : Next[0];
	};
	const auto Weighted = [&]()
	{
		FDreamCityTurnRule As = Rule;
		As.Mode = EDreamCityTurnMode::Weighted;
		return DreamCity::Traffic::ChooseTurn(*Sim, Choice, Random, As);
	};
	// Of the ways that lead somewhere -- all of them, where none does -- those the rule allows.
	TArray<int32, TInlineAllocator<8>> Ways;
	for (int32 Index = 0; Index < Choice.Movements.Num(); ++Index)
	{
		const int32 Lane = Onto(Choice.Movements[Index]);
		const bool bNowhere = Lane != INDEX_NONE && Graph.NextOf(Lane).IsEmpty() && !Graph.GetTrack(Lane).bLeaves;
		if (!Rule.bAvoidDeadEnds || !bNowhere)
		{
			Ways.Add(Index);
		}
	}
	if (Ways.IsEmpty())
	{
		for (int32 Index = 0; Index < Choice.Movements.Num(); ++Index)
		{
			Ways.Add(Index);
		}
	}
	switch (Rule.Mode)
	{
	case EDreamCityTurnMode::Sweep:
	{
		// The lane swept longest ago -- never before all else -- the first of those as long ago; swept from now.
		if (SweptAt.Num() != Graph.GetTracks().Num())
		{
			SweptAt.Init(-1.0, Graph.GetTracks().Num());
		}
		int32 Best = INDEX_NONE;
		double Oldest = TNumericLimits<double>::Max();
		for (const int32 Index : Ways)
		{
			const int32 Lane = Onto(Choice.Movements[Index]);
			const double At = Lane == INDEX_NONE ? TNumericLimits<double>::Max() - 1.0 : SweptAt[Lane];
			if (At < Oldest)
			{
				Oldest = At;
				Best = Index;
			}
		}
		if (Best != INDEX_NONE && Onto(Choice.Movements[Best]) != INDEX_NONE)
		{
			SweptAt[Onto(Choice.Movements[Best])] = Sim->GetTime();
		}
		// The lane it comes off swept: counted, and told.
		if (Best != INDEX_NONE && Choice.Vehicle)
		{
			++Swept.FindOrAdd(Choice.Vehicle->Number);
			if (UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this); Agents && Graph.GetTracks().IsValidIndex(Choice.Lane))
			{
				FDreamCityDutyEvent Payload;
				Payload.Number = int32(Choice.Vehicle->Number);
				Payload.Track = Choice.Lane;
				FDreamCityAgentEvent Event;
				Event.Tag = DreamCity::Tags::VehicleSwept;
				Event.Location = Graph.GetTrack(Choice.Lane).Points.Last();
				Event.Payload = FInstancedStruct::Make(Payload);
				Agents->Tell(MoveTemp(Event));
			}
		}
		return Best;
	}
	case EDreamCityTurnMode::MinRank:
	{
		TArray<int32, TInlineAllocator<8>> High;
		for (const int32 Index : Ways)
		{
			const int32 Lane = Onto(Choice.Movements[Index]);
			if (Lane != INDEX_NONE && GetRoadRank(Lane) >= Rule.Rank)
			{
				High.Add(Index);
			}
		}
		if (High.IsEmpty())
		{
			return Weighted();
		}
		TArray<double, TInlineAllocator<8>> Weights;
		for (const int32 Index : High)
		{
			Weights.Add(Choice.Weights.IsValidIndex(Index) ? Choice.Weights[Index] : 1.0);
		}
		const int32 Picked = Random.Weighted(Weights);
		return High.IsValidIndex(Picked) ? High[Picked] : High[0];
	}
	case EDreamCityTurnMode::Within:
	{
		if (!SourceCity() || !Places || Rule.District.IsNone())
		{
			return Weighted();
		}
		const TBitArray<>* Allowed = &GetLanesWithin(Rule.District, Rule.Margin);
		TArray<int32, TInlineAllocator<8>> Inside;
		for (const int32 Index : Ways)
		{
			const int32 Lane = Onto(Choice.Movements[Index]);
			if (Lane != INDEX_NONE && Allowed->IsValidIndex(Lane) && (*Allowed)[Lane])
			{
				Inside.Add(Index);
			}
		}
		if (Inside.IsEmpty())
		{
			// Out of it: back towards it, by the way whose lane ends nearest one of the district's own.
			const TBitArray<>* Along = &GetLanesWithin(Rule.District, 0.0f);
			Allowed = &GetLanesWithin(Rule.District, Rule.Margin);
			int32 Best = INDEX_NONE;
			double Nearest = TNumericLimits<double>::Max();
			for (const int32 Index : Ways)
			{
				const int32 Lane = Onto(Choice.Movements[Index]);
				if (Lane == INDEX_NONE)
				{
					continue;
				}
				const FVector End = Graph.GetTrack(Lane).Points.Last();
				for (int32 Other = 0; Other < Along->Num(); ++Other)
				{
					if ((*Along)[Other])
					{
						const double Far = FVector::DistSquared2D(End, Graph.GetTrack(Other).Points[0]);
						if (Far < Nearest)
						{
							Nearest = Far;
							Best = Index;
						}
					}
				}
			}
			return Best != INDEX_NONE ? Best : Weighted();
		}
		TArray<double, TInlineAllocator<8>> Weights;
		for (const int32 Index : Inside)
		{
			Weights.Add(Choice.Weights.IsValidIndex(Index) ? Choice.Weights[Index] : 1.0);
		}
		const int32 Picked = Random.Weighted(Weights);
		return Inside.IsValidIndex(Picked) ? Inside[Picked] : Inside[0];
	}
	default:
		return DreamCity::Traffic::ChooseTurn(*Sim, Choice, Random, Rule);
	}
}

const TBitArray<>& UDreamCityTrafficComponent::GetLanesWithin(const FName District, const float Margin)
{
	// The lanes along the district, and those with both ends within Margin of one of theirs: worked out once for each.
	const TPair<FName, int32> Key(District, FMath::RoundToInt32(Margin));
	if (const TBitArray<>* Found = LanesWithin.Find(Key))
	{
		return *Found;
	}
	const UDreamCityData* Data = SourceCity();
	if (!Sim || !Places || !Data)
	{
		static const TBitArray<> None;
		return None;
	}
	const FDreamCityLaneGraph& Graph = Sim->GetGraph();
	const FDreamCityId Id = DreamCity::DistrictId(DreamCity::CityId(Data->City), District);
	TBitArray<> In(false, Graph.NumLanes());
	TArray<FVector> Ends;
	for (int32 Lane = 0; Lane < Graph.NumLanes(); ++Lane)
	{
		if (Places->DistrictAlongLane(Lane) == Id)
		{
			In[Lane] = true;
			Ends.Add(Graph.GetTrack(Lane).Points[0]);
			Ends.Add(Graph.GetTrack(Lane).Points.Last());
		}
	}
	TBitArray<> Within = In;
	const auto IsNear = [&Ends, Margin](const FVector& Point)
	{
		return Ends.ContainsByPredicate([&](const FVector& End) { return FVector::DistSquared2D(End, Point) < FMath::Square(double(Margin)); });
	};
	for (int32 Lane = 0; Lane < Graph.NumLanes() && Margin > 0.0f && !Ends.IsEmpty(); ++Lane)
	{
		Within[Lane] = Within[Lane] || (IsNear(Graph.GetTrack(Lane).Points[0]) && IsNear(Graph.GetTrack(Lane).Points.Last()));
	}
	// Of those out of it, only the ones a way goes on from within them: none that leads only out, to be left at its end.
	for (bool bChanged = true; bChanged;)
	{
		bChanged = false;
		for (int32 Lane = 0; Lane < Graph.NumLanes(); ++Lane)
		{
			if (!Within[Lane] || In[Lane])
			{
				continue;
			}
			bool bOn = false;
			for (const int32 Movement : Graph.NextOf(Lane))
			{
				for (const int32 Next : Graph.NextOf(Movement))
				{
					bOn |= Next < Graph.NumLanes() && Within[Next];
				}
			}
			if (!bOn)
			{
				Within[Lane] = false;
				bChanged = true;
			}
		}
	}
	return LanesWithin.Add(Key, MoveTemp(Within));
}

void UDreamCityTrafficComponent::Think(const TConstArrayView<FDreamCityViewer> Viewers)
{
	DREAMCITY_SCOPE(STAT_DreamCityBehaviours);
	if (!Sim || (Brains.Num() == 0 && !HasBehaviours()))
	{
		return;
	}
	++ThinkSteps;
	const double Now = Sim->GetTime();
	const TDreamCityAgentPool<FDreamCityVehicle>& Traffic = Sim->GetVehicles();
	SlotsByNumber.Reset();
	Traffic.ForEach([this](const int32 Slot, const FDreamCityVehicle& Vehicle) { SlotsByNumber.Add(int32(Vehicle.Number), Slot); });
	// The behaviours of the vehicles that went end; a new vehicle's starts; each runs when its turn comes.
	Brains.StopAllBut([this](const int32 Number) { return SlotsByNumber.Contains(Number); });
	for (auto It = Unstarted.CreateIterator(); It; ++It)
	{
		if (!SlotsByNumber.Contains(*It))
		{
			It.RemoveCurrent();
		}
	}
	Brains.SetViewers(Viewers);
	const int32 FarEvery = DreamCity::Behaviour::FarEvery(1.0 / FMath::Max(Clock.Step, UE_DOUBLE_SMALL_NUMBER), FarThinkRate);
	Traffic.ForEach([&](const int32 Slot, const FDreamCityVehicle& Vehicle)
	{
		FDreamCityBrain* Brain = BrainFor(Vehicle);
		if (!Brain)
		{
			return;
		}
		const FDreamCityAgent Agent = AgentOf(Slot, Vehicle);
		Brain->Agent.Location = Agent.Location;
		Brain->Agent.Forward = Agent.Forward;
		Brain->Agent.Speed = Agent.Speed;
		Brain->Agent.Tier = Agent.Tier;
		Brain->Agent.Standing = Agent.Standing;
		Brain->Actor = ActorOf(Slot, Vehicle);
		if (FDreamCityBrains::IsTurnOf(*Brain, ThinkSteps, FarEvery))
		{
			Brains.Think(*Brain, Now);
		}
	});
	// What their rules say, from the next step on: how they drive, and where they go.
	struct FGoal
	{
		FDreamCityAgentHandle Handle;
		uint32 Number = 0;
		int32 Place = INDEX_NONE;
		bool bPark = false;
		int32 StopTrack = INDEX_NONE;
		double StopDistance = 0.0;
	};
	TArray<FGoal> Goals;
	Brains.ForEach([this, &Traffic, &Goals](FDreamCityBrain& Brain)
	{
		const int32* Slot = SlotsByNumber.Find(Brain.Agent.Number);
		if (Slot && Brain.TakeChanges())
		{
			Sim->SetOrders(Traffic.HandleOf(*Slot), DreamCity::Traffic::OrdersOf(Brain.Mind));
			const FDreamCityDriveToRule* Goal = Brain.Mind.FindRule<FDreamCityDriveToRule>();
			const FDreamCityStopAtRule* Stop = Brain.Mind.FindRule<FDreamCityStopAtRule>();
			Goals.Add({ Traffic.HandleOf(*Slot), uint32(Brain.Agent.Number), Goal ? Goal->Place : INDEX_NONE, Goal && Goal->bPark,
				Stop ? Stop->Track : INDEX_NONE, Stop ? double(Stop->Distance) : 0.0 });
		}
	});
	for (const FGoal& Each : Goals)
	{
		FTrip* Trip = TripsByNumber.Find(Each.Number);
		// Pulling over somewhere: driven there by the shortest way, as to a place.
		if (Each.StopTrack != INDEX_NONE)
		{
			if (!Trip || !Trip->bStop)
			{
				FTrip& Made = TripsByNumber.Add(Each.Number);
				Made.bByBehaviour = true;
				Made.bStop = true;
				Made.bPark = false;
				Sim->SetGoal(Each.Handle, Each.StopTrack, Each.StopDistance);
			}
			continue;
		}
		if (Each.Place == INDEX_NONE || !Places || !Places->GetPlaces().IsValidIndex(Each.Place))
		{
			if (Trip && Trip->bByBehaviour)
			{
				Sim->ClearGoal(Each.Handle);
				TripsByNumber.Remove(Each.Number);
			}
			continue;
		}
		if (Trip && Trip->bByBehaviour && Trip->Place == Each.Place)
		{
			continue;
		}
		const FDreamCityPlace& Place = Places->GetPlaces()[Each.Place];
		FTrip& Made = TripsByNumber.Add(Each.Number);
		Made.Place = Each.Place;
		Made.bByBehaviour = true;
		Made.bPark = Each.bPark;
		Sim->SetGoal(Each.Handle, Place.Lane, Place.LaneDistance);
	}
	TGuardValue<bool> Telling(bFlushing, true);
	Brains.Flush();
}

void UDreamCityTrafficComponent::TendDensity()
{
	const UDreamCityData* Data = SourceCity();
	if (!Sim || !Places || !Data)
	{
		return;
	}
	const UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this);
	const double Hour = Agents ? Agents->GetHourOfDay() : 12.0;
	const TArray<FDreamCityDensityRule> Rules = AllDensityRules();
	TArray<int32> Held;
	for (int32 Index = 0; Index < Rules.Num(); ++Index)
	{
		if (FDreamCityPlaces::HoldsHour(Rules[Index].FromHour, Rules[Index].ToHour, Hour))
		{
			Held.Add(Index);
		}
	}
	TArray<double> Weights;
	for (const FDreamCityVehicleKind& Kind : Sim->GetKinds())
	{
		Weights.Add(Kind.Weight);
	}
	const float Tide = bLifeDensity ? DreamCity::Life::TideAt(DreamCity::Life::LifeOf(*Data), NAME_None, Hour) : 1.0f;
	// The tide worked out ahead, ten minutes of the day at a time, off the game thread: taken as it is done.
	if (bDensityTask && DensityTask.IsCompleted())
	{
		bDensityTask = false;
		if (Held == DensityHeld)
		{
			Sim->SetDensity(DensityTask.GetResult());
		}
	}
	double Since = Hour - DensityHour;
	Since = Since < 0.0 ? Since + 24.0 : Since;
	if (bDensityMade && Held == DensityHeld)
	{
		if (bLifeDensity && !bDensityTask && Since >= 1.0 / 6.0)
		{
			DensityHour = Hour;
			bDensityTask = true;
			DensityTask = UE::Tasks::Launch(UE_SOURCE_LOCATION,
				[Places = Places, Rules, Hour, Weights, Types = KindTypes, City = DreamCity::CityId(Data->City), Tide]
				{
					FDreamCityDensity Made = Places->Density(Rules, Hour, true, Weights, Types, City);
					for (float& Scale : Made.Scale)
					{
						Scale *= Tide;
					}
					return Made;
				});
		}
		return;
	}
	DensityHeld = MoveTemp(Held);
	bDensityMade = true;
	DensityHour = Hour;
	FDreamCityDensity Made = Places->Density(Rules, Hour, true, Weights, KindTypes, DreamCity::CityId(Data->City));
	for (float& Scale : Made.Scale)
	{
		Scale *= Tide;
	}
	Sim->SetDensity(MoveTemp(Made));
}

TArray<FDreamCityDensityRule> UDreamCityTrafficComponent::AllDensityRules() const
{
	TArray<FDreamCityDensityRule> Rules = DensityRules;
	Rules.Append(DutyRules);
	return Rules;
}

int32 UDreamCityTrafficComponent::ChoosePlace(const FName Goal, const FName Story, const FVector& From, FDreamCityRandom& Random, const double MaxDistance) const
{
	if (!Places)
	{
		return INDEX_NONE;
	}
	if (!Story.IsNone())
	{
		return Places->Choose(Places->OfStory(Story), From, Random, true, 0.0, TNumericLimits<double>::Max(), 1);
	}
	return Places->Choose(Places->OfGoal(Goal), From, Random, true, 0.0, MaxDistance);
}

bool UDreamCityTrafficComponent::LeavesTheWay(const FDreamCityVehicle& Vehicle) const
{
	const FDreamCityBrain* Brain = Brains.Find(int32(Vehicle.Number));
	if (!Brain)
	{
		return true;
	}
	const FDreamCityTurnRule* Turn = Brain->Mind.FindRule<FDreamCityTurnRule>();
	return !Brain->Mind.FindRule<FDreamCityDriveToRule>() && (!Turn || Turn->Mode == EDreamCityTurnMode::Weighted);
}

bool UDreamCityTrafficComponent::SendSomewhere(const FDreamCityAgentHandle& Handle, const FDreamCityVehicle& Vehicle, FTrip& Trip)
{
	const UDreamCityData* Data = SourceCity();
	if (!Places || !Sim || !Data)
	{
		return false;
	}
	FDreamCityRandom Random(DreamCity::SeedFor(TripSeed, *FString::Printf(TEXT("%u/%d"), Vehicle.Number, Trip.Leg++)));
	// Whose car it is, and where their routine takes them now (Life.md, Routines): to work in the morning, home in the evening,
	// to the shops between; walking about, nowhere in particular.
	const double Hour = HourNow();
	const FDreamCityLife& Life = DreamCity::Life::LifeOf(*Data);
	const int32 Whose = DreamCity::Life::PasserByOf(Life, NAME_None, Hour, Random.Fraction());
	const FDreamCityRoutine* Routine = Life.Routines.IsValidIndex(Whose) ? &Life.Routines[Whose] : nullptr;
	const FDreamCityRoutineStep* Step = Routine && !Routine->bStaff ? DreamCity::Life::ActivityAt(*Routine, Hour, Random.Fraction()) : nullptr;
	if (Step && Step->Activity == EDreamCityActivity::Wander)
	{
		return false;
	}
	FName Goal = !Step || Step->Activity == EDreamCityActivity::Home ? FName(TEXT("Home")) : Step->Activity == EDreamCityActivity::Work ? FName(TEXT("Office")) : NAME_None;
	// Of where its stretch goes, one drawn that the city has lots for; a category of shop, or a seat, none of them: the shops.
	TArray<FName> Goals = Step && Goal.IsNone() ? Step->Goals : TArray<FName>();
	while (Goal.IsNone() && !Goals.IsEmpty())
	{
		const int32 Pick = FMath::Min(int32(Random.Fraction() * Goals.Num()), Goals.Num() - 1);
		Goal = Places->OfGoal(Goals[Pick]).IsEmpty() ? NAME_None : Goals[Pick];
		Goals.RemoveAt(Pick);
	}
	if (Goal.IsNone() || Places->OfGoal(Goal).IsEmpty())
	{
		Goal = TEXT("Shop");
	}
	const FVector Here = Sim->GetGraph().PointAt(Vehicle.Place.Track, Vehicle.Place.Distance);
	const int32 Place = Goal.IsNone() ? INDEX_NONE : Places->Choose(Places->OfGoal(Goal), Here, Random, true, MinTripDistance, TripDistance);
	if (Place == INDEX_NONE || !Sim->SetGoal(Handle, Places->GetPlaces()[Place].Lane, Places->GetPlaces()[Place].LaneDistance))
	{
		return false;
	}
	Trip.Place = Place;
	return true;
}

bool UDreamCityTrafficComponent::Park(const FDreamCityAgentHandle& Handle, const FVector& Where, const TConstArrayView<FDreamCityViewer> Viewers)
{
	const FDreamCityVehicle* Vehicle = Sim ? Sim->GetVehicles().Find(Handle) : nullptr;
	if (!Vehicle || Vehicle->bExternal || Parked.IsEmpty())
	{
		return false;
	}
	const FVector At = Sim->GetGraph().PointAt(Vehicle->Place.Track, Vehicle->Place.Distance);
	if (DreamCity::Agents::NearestViewer(At, Viewers) < ActorRadius)
	{
		return false;
	}
	const UDreamCityData* Data = PreparedCity.Get();
	if (!Data || Data->Traffic.Parking.Num() != Parked.Num())
	{
		return false;
	}
	int32 Best = INDEX_NONE;
	double Least = ParkReach;
	for (int32 Spot = 0; Spot < Parked.Num(); ++Spot)
	{
		const bool bFree = (Parked[Spot].Kind == INDEX_NONE || Parked[Spot].bGone) && !Parked[Spot].bComing && !Slides.Contains(Spot);
		const double Distance = FVector::Dist(SpotFrames[Spot].GetLocation(), Where);
		if (bFree && Distance <= Least && KindSizes.IsValidIndex(Vehicle->Kind) && KindSizes[Vehicle->Kind].X <= Data->Traffic.Parking[Spot].Length
			&& DreamCity::Agents::NearestViewer(SpotFrames[Spot].GetLocation(), Viewers) >= ActorRadius)
		{
			Least = Distance;
			Best = Spot;
		}
	}
	if (Best == INDEX_NONE)
	{
		return false;
	}
	FParked& Car = Parked[Best];
	if (Car.Instance != INDEX_NONE && Car.Kind != INDEX_NONE)
	{
		Placed[Car.Kind][Car.Instance] = DreamCityTrafficComponentPrivate::Hidden;
		Spare[Car.Kind].Add(Car.Instance);
	}
	Car = FParked();
	Car.Kind = Vehicle->Kind;
	Sim->Remove(Handle);
	return true;
}

namespace DreamCityTrafficComponentPrivate
{
	/** Along a leg's tracks from where a stop's vehicle stands, To on: the track it is then on, from the first, and how far
	 *  along it; moving over to a lane beside abreast. False where the leg is shorter. */
	bool AlongLeg(const FDreamCityLaneGraph& Graph, const FDreamCityLineLeg& Leg, const double From, const double End, const double To, int32& OutIndex, double& OutDistance)
	{
		double Travelled = 0.0;
		double At = From;
		for (int32 Index = 0; Index < Leg.Tracks.Num(); ++Index)
		{
			const int32 Track = Leg.Tracks[Index];
			if (!Graph.GetTracks().IsValidIndex(Track))
			{
				return false;
			}
			const bool bLast = Index + 1 == Leg.Tracks.Num();
			const int32 Next = bLast ? INDEX_NONE : Leg.Tracks[Index + 1];
			const FDreamCityTrack& Here = Graph.GetTrack(Track);
			if (Next != INDEX_NONE && Here.IsLane() && (Here.Left == Next || Here.Right == Next))
			{
				continue;
			}
			const double Until = bLast ? End : Here.Length;
			if (Travelled + (Until - At) >= To || bLast)
			{
				OutIndex = Index;
				OutDistance = FMath::Clamp(At + (To - Travelled), 0.0, Here.Length);
				return Travelled + (Until - At) >= To;
			}
			Travelled += Until - At;
			At = 0.0;
		}
		return false;
	}

	/** How far a leg runs, from a stop's vehicle's place to the next's, moving over abreast. */
	double LegLength(const FDreamCityLaneGraph& Graph, const FDreamCityLineLeg& Leg, const double From, const double End)
	{
		double Travelled = 0.0;
		double At = From;
		for (int32 Index = 0; Index < Leg.Tracks.Num(); ++Index)
		{
			const int32 Track = Leg.Tracks[Index];
			if (!Graph.GetTracks().IsValidIndex(Track))
			{
				return 0.0;
			}
			const FDreamCityTrack& Here = Graph.GetTrack(Track);
			if (Index + 1 == Leg.Tracks.Num())
			{
				return Travelled + FMath::Max(End - At, 0.0);
			}
			const int32 Next = Leg.Tracks[Index + 1];
			if (Here.IsLane() && (Here.Left == Next || Here.Right == Next))
			{
				continue;
			}
			Travelled += Here.Length - At;
			At = 0.0;
		}
		return Travelled;
	}
}

void UDreamCityTrafficComponent::PlaceLines(const UDreamCityData& Data, const TConstArrayView<int32> LineKinds)
{
	using namespace DreamCityTrafficComponentPrivate;
	LineVehicles.Reset();
	StopsById.Reset();
	NextRider = 0;
	Carried = 0;
	for (int32 LineIndex = 0; LineIndex < Data.Traffic.Lines.Num(); ++LineIndex)
	{
		for (int32 Stop = 0; Stop < Data.Traffic.Lines[LineIndex].Stops.Num(); ++Stop)
		{
			StopsById.Add(Data.Traffic.Lines[LineIndex].Stops[Stop].Id, { LineIndex, Stop });
		}
	}
	if (!Sim)
	{
		return;
	}
	const FDreamCityLaneGraph& Graph = Sim->GetGraph();
	for (int32 LineIndex = 0; LineIndex < Data.Traffic.Lines.Num(); ++LineIndex)
	{
		const FDreamCityLine& Line = Data.Traffic.Lines[LineIndex];
		const int32 Count = Line.Stops.Num();
		if (Count < 2 || Line.Legs.Num() != Count || !LineKinds.IsValidIndex(LineIndex) || LineKinds[LineIndex] == INDEX_NONE)
		{
			continue;
		}
		// The round, leg by leg; its vehicles spread evenly round it from the first stop.
		TArray<double> Lengths;
		double Round = 0.0;
		for (int32 Stop = 0; Stop < Count; ++Stop)
		{
			Lengths.Add(LegLength(Graph, Line.Legs[Stop], Line.Stops[Stop].Distance, Line.Stops[(Stop + 1) % Count].Distance));
			Round += Lengths.Last();
		}
		for (int32 Each = 0; Each < Line.Vehicles && Round > 0.0; ++Each)
		{
			double Left = Round * Each / Line.Vehicles;
			int32 Stop = 0;
			while (Stop + 1 < Count && Left >= Lengths[Stop])
			{
				Left -= Lengths[Stop];
				++Stop;
			}
			const FDreamCityLineLeg& Leg = Line.Legs[Stop];
			int32 Index = 0;
			double Distance = 0.0;
			AlongLeg(Graph, Leg, Line.Stops[Stop].Distance, Line.Stops[(Stop + 1) % Count].Distance, Left, Index, Distance);
			const FDreamCityAgentHandle Handle = Sim->Add(Leg.Tracks[Index], Distance, 0.0, LineKinds[LineIndex]);
			if (!Handle.IsValid())
			{
				continue;
			}
			Sim->SetTrafficOrders(Handle, DreamCityTrafficComponentPrivate::LineOrders());
			Sim->SetWay(Handle, TConstArrayView<int32>(Leg.Tracks).RightChop(Index), Line.Stops[(Stop + 1) % Count].Distance);
			FDreamCityLineVehicle& Running = LineVehicles.AddDefaulted_GetRef();
			Running.Line = LineIndex;
			Running.Kind = LineKinds[LineIndex];
			Running.Stop = Stop;
			Running.Handle = Handle;
		}
	}
}

bool UDreamCityTrafficComponent::ServesStop(const FDreamCityId& Stop) const
{
	return StopsById.Contains(Stop);
}

int32 UDreamCityTrafficComponent::VehicleWithRoomAt(const FDreamCityId& Stop) const
{
	const UDreamCityData* Data = PreparedCity.Get();
	const TPair<int32, int32>* At = StopsById.Find(Stop);
	if (!Data || !At || !Data->Traffic.Lines.IsValidIndex(At->Key) || Data->Traffic.Lines[At->Key].Stops.Num() < 2)
	{
		return INDEX_NONE;
	}
	for (int32 Index = 0; Index < LineVehicles.Num(); ++Index)
	{
		const FDreamCityLineVehicle& Running = LineVehicles[Index];
		if (Running.Line == At->Key && Running.Stop == At->Value && Running.Standing >= 0.0 && Running.Riders.Num() < LineCapacity)
		{
			return Index;
		}
	}
	return INDEX_NONE;
}

bool UDreamCityTrafficComponent::Board(UObject* From, const int32 Kind, const FName Who, const FDreamCityId& Stop, const uint64 Draw, const int32 Off)
{
	const UDreamCityData* Data = PreparedCity.Get();
	const TPair<int32, int32>* At = StopsById.Find(Stop);
	const int32 Index = VehicleWithRoomAt(Stop);
	if (Index == INDEX_NONE)
	{
		return false;
	}
	const int32 Count = Data->Traffic.Lines[At->Key].Stops.Num();
	FDreamCityLineVehicle& Running = LineVehicles[Index];
	// Off at another stop of the line, drawn for them.
	FDreamCityRandom Random(Draw);
	FDreamCityPassenger& Rider = Running.Riders.AddDefaulted_GetRef();
	Rider.Id = NextRider++;
	Rider.From = From;
	Rider.Kind = Kind;
	Rider.Who = Who;
	Rider.State = EDreamCityPassengerState::Riding;
	Rider.Line = At->Key;
	Rider.Station = At->Value;
	Rider.Destination = Off >= 0 && Off < Count && Off != At->Value ? Off : (At->Value + Random.RangeInt(1, Count - 1)) % Count;
	Rider.Train = Index;
	Running.Standing = FMath::Max(Running.Standing, double(BoardTime));
	return true;
}

void UDreamCityTrafficComponent::SendOn(FDreamCityLineVehicle& Running)
{
	const UDreamCityData* Data = PreparedCity.Get();
	if (!Sim || !Data || !Data->Traffic.Lines.IsValidIndex(Running.Line))
	{
		return;
	}
	const FDreamCityLine& Line = Data->Traffic.Lines[Running.Line];
	const int32 Next = (Running.Stop + 1) % Line.Stops.Num();
	// On from the stop: held no longer.
	Sim->SetTrafficOrders(Running.Handle, DreamCityTrafficComponentPrivate::LineOrders());
	if (!Sim->SetWay(Running.Handle, Line.Legs[Running.Stop].Tracks, Line.Stops[Next].Distance))
	{
		// Off its way: there by the shortest.
		Sim->SetGoal(Running.Handle, Line.Stops[Next].Lane, Line.Stops[Next].Distance);
	}
	Running.Standing = -1.0;
}

void UDreamCityTrafficComponent::TendLines(const TConstArrayView<FDreamCityViewer> Viewers)
{
	using namespace DreamCityTrafficComponentPrivate;
	const UDreamCityData* Data = PreparedCity.Get();
	if (!Sim || !Data || LineVehicles.IsEmpty())
	{
		return;
	}
	for (FDreamCityLineVehicle& Running : LineVehicles)
	{
		if (!Data->Traffic.Lines.IsValidIndex(Running.Line))
		{
			continue;
		}
		const FDreamCityLine& Line = Data->Traffic.Lines[Running.Line];
		const int32 Count = Line.Stops.Num();
		const FDreamCityVehicle* Vehicle = Sim->GetVehicles().Find(Running.Handle);
		if (!Vehicle)
		{
			// Gone -- taken out of the traffic, knocked away -- it comes again where its way starts, where no player sees it.
			const FDreamCityLineStop& From = Line.Stops[Running.Stop];
			const FVector At = Sim->GetGraph().PointAt(From.Lane, From.Distance);
			if (!Viewers.IsEmpty() && DreamCity::Agents::IsSeen(At, 800.0, Viewers, ViewDistance))
			{
				continue;
			}
			Running.Handle = Sim->Add(From.Lane, From.Distance, 0.0, Running.Kind);
			if (Running.Handle.IsValid())
			{
				SendOn(Running);
			}
			continue;
		}
		if (Running.Standing >= 0.0)
		{
			// Standing at its stop; then on.
			Running.Standing -= Clock.Step;
			if (Running.Standing < 0.0)
			{
				SendOn(Running);
			}
			continue;
		}
		// Come to the next stop: its front there, at the end of its way, all but stopped.
		const int32 Next = (Running.Stop + 1) % Count;
		const FDreamCityLineStop& Stop = Line.Stops[Next];
		if (Vehicle->Place.Track == Stop.Lane && Vehicle->Route.Num() <= 1 && FMath::Abs(Vehicle->Place.Distance - Stop.Distance) < AtStop && Vehicle->Speed < StoppedSpeed)
		{
			Running.Stop = Next;
			Running.Standing = StopDwell;
			// Off, those whose stop it is: back to their crowd there.
			for (int32 Rider = Running.Riders.Num() - 1; Rider >= 0; --Rider)
			{
				if (Running.Riders[Rider].Destination != Next)
				{
					continue;
				}
				if (IDreamCityRiders* To = Cast<IDreamCityRiders>(Running.Riders[Rider].From.Get()))
				{
					To->TakeBack(Running.Riders[Rider]);
				}
				Running.Riders.RemoveAt(Rider);
				++Carried;
			}
			FDreamCityTrafficOrders Orders = Vehicle->TrafficOrders;
			Orders.bHold = true;
			Sim->SetTrafficOrders(Running.Handle, Orders);
		}
		else if (Vehicle->GoalTrack == INDEX_NONE)
		{
			// Lost its way: there by the shortest.
			Sim->SetGoal(Running.Handle, Stop.Lane, Stop.Distance);
		}
	}
}

void UDreamCityTrafficComponent::TendTrips(const TConstArrayView<FDreamCityViewer> Viewers)
{
	DREAMCITY_SCOPE(STAT_DreamCityTrips);
	if (!Sim || !Places || Places->GetPlaces().IsEmpty())
	{
		return;
	}
	const TDreamCityAgentPool<FDreamCityVehicle>& Traffic = Sim->GetVehicles();
	enum class EDo : uint8
	{
		Send,
		Arrive,
		Forget,
	};
	TArray<TTuple<FDreamCityAgentHandle, uint32, EDo>> Doing;
	uint32 Newest = NextToSend;
	Traffic.ForEach([&](const int32 Slot, const FDreamCityVehicle& Vehicle)
	{
		const FDreamCityAgentHandle Handle = Traffic.HandleOf(Slot);
		const FTrip* Trip = TripsByNumber.Find(Vehicle.Number);
		if (Vehicle.Number >= NextToSend)
		{
			Newest = FMath::Max(Newest, Vehicle.Number + 1);
			if (!Trip && TripShare > 0.0f && !Sim->GetKinds()[Vehicle.Kind].bBus && GetDuty(Vehicle.Kind) == EDreamCityDuty::None && LeavesTheWay(Vehicle))
			{
				FDreamCityRandom Draw(DreamCity::SeedFor(TripSeed, *FString::Printf(TEXT("%u"), Vehicle.Number)));
				if (Draw.Fraction() < TripShare)
				{
					Doing.Emplace(Handle, Vehicle.Number, EDo::Send);
				}
			}
			return;
		}
		if (!Trip)
		{
			return;
		}
		if (Vehicle.bArrived)
		{
			Doing.Emplace(Handle, Vehicle.Number, EDo::Arrive);
		}
		else if (Vehicle.GoalTrack == INDEX_NONE)
		{
			Doing.Emplace(Handle, Vehicle.Number, EDo::Forget);
		}
	});
	NextToSend = Newest;

	for (const TTuple<FDreamCityAgentHandle, uint32, EDo>& Each : Doing)
	{
		const FDreamCityAgentHandle& Handle = Each.Get<0>();
		const uint32 Number = Each.Get<1>();
		const FDreamCityVehicle* Vehicle = Traffic.Find(Handle);
		if (!Vehicle)
		{
			continue;
		}
		switch (Each.Get<2>())
		{
		case EDo::Send:
		{
			FTrip Trip;
			if (SendSomewhere(Handle, *Vehicle, Trip))
			{
				TripsByNumber.Add(Number, Trip);
			}
			break;
		}
		case EDo::Forget:
			TripsByNumber.Remove(Number);
			break;
		case EDo::Arrive:
		{
			FTrip& Trip = TripsByNumber[Number];
			// Come up to where it pulls over: it does that itself.
			if (Trip.bStop)
			{
				TripsByNumber.Remove(Number);
				break;
			}
			const FDreamCityPlace& Place = Places->GetPlaces()[Trip.Place];
			if (Trip.bByBehaviour)
			{
				if (Trip.bTold)
				{
					break;
				}
				Trip.bTold = true;
				if (FDreamCityBrain* Brain = Brains.Find(int32(Number)))
				{
					++Brain->Mind.Arrivals;
					Brain->bWoken = true;
				}
				if (UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this))
				{
					FDreamCityAgentEvent Event;
					Event.Tag = DreamCity::Tags::VehicleArrived;
					Event.Location = Place.Location;
					Agents->Tell(MoveTemp(Event));
				}
				if (Trip.bPark && Park(Handle, Place.Location, Viewers))
				{
					TripsByNumber.Remove(Number);
				}
				break;
			}
			// Parked near, where it can be -- in a spot no player sees, or one beside its way, sliding in; else on until no one sees
			// it, and gone. Out of the active areas (Agents.md, Active areas) no spot is looked for: on, and gone.
			if (Vehicle->Every > 1 || (!Park(Handle, Place.Location, Viewers) && !ParkVehicle(int32(Number), Place.Location)))
			{
				Sim->ClearGoal(Handle);
				if (!Brains.Find(int32(Number)))
				{
					FDreamCityTrafficOrders Leave = Vehicle->TrafficOrders;
					Leave.bLeave = true;
					Sim->SetTrafficOrders(Handle, Leave);
				}
			}
			TripsByNumber.Remove(Number);
			break;
		}
		}
	}
	if (TripsByNumber.Num() > Traffic.Num() * 2)
	{
		TSet<uint32> Here;
		Traffic.ForEach([&Here](const int32, const FDreamCityVehicle& Vehicle) { Here.Add(Vehicle.Number); });
		for (auto It = TripsByNumber.CreateIterator(); It; ++It)
		{
			if (!Here.Contains(It.Key()))
			{
				It.RemoveCurrent();
			}
		}
	}
}

FTransform UDreamCityTrafficComponent::BesideSpot(const int32 Spot, const int32 Kind) const
{
	const int32 Lane = GetSpotLane(Spot);
	if (!Sim || Lane == INDEX_NONE)
	{
		return SpotFrames.IsValidIndex(Spot) ? SpotFrames[Spot] : FTransform::Identity;
	}
	FVector Direction;
	const FVector On = Sim->GetGraph().PointAt(Lane, SpotAlongs[Spot], &Direction);
	const FVector Ahead = Direction.GetSafeNormal2D();
	// Over towards the kerb, as the traffic draws one pulled over: to the right where traffic keeps right.
	const FVector Kerb = FVector::CrossProduct(FVector::UpVector, Ahead) * (Sim->GetSettings().bKeepRight ? 1.0 : -1.0);
	return FTransform(FRotationMatrix::MakeFromX(Ahead).ToQuat(), On + Kerb * Sim->MaxSideOf(Lane, Kind));
}

FTransform UDreamCityTrafficComponent::ParkedFrameOf(const int32 Spot) const
{
	const FSlide* Slide = Slides.Find(Spot);
	if (!Slide || !Sim || !SpotFrames.IsValidIndex(Spot))
	{
		return SpotFrames.IsValidIndex(Spot) ? SpotFrames[Spot] : FTransform::Identity;
	}
	const double Done = FMath::Clamp((Sim->GetTime() + Clock.Alpha() * Clock.Step - Slide->Start) / FMath::Max(double(SlideTime), 0.1), 0.0, 1.0);
	const double Eased = FMath::SmoothStep(0.0, 1.0, Done);
	const FTransform& From = Slide->bIn ? Slide->Lane : SpotFrames[Spot];
	const FTransform& To = Slide->bIn ? SpotFrames[Spot] : Slide->Lane;
	return FTransform(FQuat::Slerp(From.GetRotation(), To.GetRotation(), Eased), FMath::Lerp(From.GetLocation(), To.GetLocation(), Eased));
}

bool UDreamCityTrafficComponent::ParkVehicle(const int32 Number, const FVector Where)
{
	const FDreamCityVehicle* Vehicle = nullptr;
	FDreamCityAgentHandle Handle;
	if (Sim)
	{
		Sim->GetVehicles().ForEach([&](const int32 Slot, const FDreamCityVehicle& Each)
		{
			if (int32(Each.Number) == Number)
			{
				Vehicle = &Each;
				Handle = Sim->GetVehicles().HandleOf(Slot);
			}
		});
	}
	const UDreamCityData* Data = PreparedCity.Get();
	if (!Vehicle || Sim->GetKinds()[Vehicle->Kind].bBus || !Data || Data->Traffic.Parking.Num() != Parked.Num() || Parkings.Contains(Vehicle->Number))
	{
		return false;
	}
	// A free spot near Where, by a lane of its way or one it can get to, room enough before it on that lane to pull in.
	const double Length = Sim->GetKinds()[Vehicle->Kind].Length;
	int32 Best = INDEX_NONE;
	double Least = ParkReach;
	for (int32 Spot = 0; Spot < Parked.Num(); ++Spot)
	{
		const FParked& Car = Parked[Spot];
		const int32 Lane = GetSpotLane(Spot);
		const double Distance = FVector::Dist(SpotFrames[Spot].GetLocation(), Where);
		if (Lane == INDEX_NONE || (Car.Kind != INDEX_NONE && !Car.bGone) || Car.bComing || Slides.Contains(Spot) || Distance > Least
			|| !KindSizes.IsValidIndex(Vehicle->Kind) || KindSizes[Vehicle->Kind].X > Data->Traffic.Parking[Spot].Length
			|| (Lane == Vehicle->Place.Track && SpotAlongs[Spot] - Vehicle->Place.Distance < Length + 1500.0)
			|| (Lane != Vehicle->Place.Track && Sim->GetGraph().FindRoute(Vehicle->Place.Track, Lane, Sim->GetClosed()).IsEmpty()))
		{
			continue;
		}
		Least = Distance;
		Best = Spot;
	}
	if (Best == INDEX_NONE)
	{
		return false;
	}
	// There by the shortest way, pulled over beside it with its front at the spot's front.
	FDreamCityVehicleOrders Orders = Vehicle->Orders;
	Orders.PullOver.Track = SpotLanes[Best];
	Orders.PullOver.Distance = SpotAlongs[Best] + Length * 0.5;
	Orders.PullOver.Side = 1000.0;
	Orders.PullOver.Dwell = 0.5;
	Sim->SetOrders(Handle, Orders);
	Sim->SetGoal(Handle, SpotLanes[Best], FMath::Min(SpotAlongs[Best] + Length * 0.5, Sim->GetGraph().GetTrack(SpotLanes[Best]).Length));
	Parked[Best].bComing = true;
	Parkings.Add(Vehicle->Number, Best);
	TripsByNumber.Remove(Vehicle->Number);
	return true;
}

bool UDreamCityTrafficComponent::LeaveSpot(const int32 Spot)
{
	if (!Sim || !Parked.IsValidIndex(Spot) || Parked[Spot].Kind == INDEX_NONE || Parked[Spot].bGone || Slides.Contains(Spot) || GetSpotLane(Spot) == INDEX_NONE)
	{
		return false;
	}
	// Out at once where the lane has room; else as soon as it has.
	const double Length = Sim->GetKinds()[Parked[Spot].Kind].Length;
	if (Sim->HasRoomToPullOut(SpotLanes[Spot], SpotAlongs[Spot] + Length * 0.5, Length))
	{
		StartLeaving(Spot);
	}
	else
	{
		Leaving.Add(Spot);
	}
	return true;
}

void UDreamCityTrafficComponent::StartLeaving(const int32 Spot)
{
	FSlide& Slide = Slides.Add(Spot);
	Slide.Lane = BesideSpot(Spot, Parked[Spot].Kind);
	Slide.Start = Sim->GetTime();
	Slide.bIn = false;
}

TArray<FDreamCityObstacle> UDreamCityTrafficComponent::SlideObstacles() const
{
	TArray<FDreamCityObstacle> Out;
	for (const TPair<int32, FSlide>& Slide : Slides)
	{
		if (!Slide.Value.bIn && Parked.IsValidIndex(Slide.Key) && Parked[Slide.Key].Kind != INDEX_NONE && SpotLanes.IsValidIndex(Slide.Key))
		{
			const double Length = Sim->GetKinds()[Parked[Slide.Key].Kind].Length;
			FDreamCityObstacle& Obstacle = Out.AddDefaulted_GetRef();
			Obstacle.Track = SpotLanes[Slide.Key];
			Obstacle.Distance = SpotAlongs[Slide.Key] + Length * 0.5;
			Obstacle.Length = Length;
			Obstacle.Speed = 0.0;
		}
	}
	return Out;
}

void UDreamCityTrafficComponent::TendSlides()
{
	if (!Sim || (Parkings.IsEmpty() && Slides.IsEmpty() && Leaving.IsEmpty()))
	{
		return;
	}
	const double Now = Sim->GetTime();
	// Those to leave: out once the lane beside them has room; the spot gone meanwhile, never.
	for (auto It = Leaving.CreateIterator(); It; ++It)
	{
		const int32 Spot = *It;
		if (!Parked.IsValidIndex(Spot) || Parked[Spot].Kind == INDEX_NONE || Parked[Spot].bGone || Slides.Contains(Spot))
		{
			It.RemoveCurrent();
			continue;
		}
		const double Length = Sim->GetKinds()[Parked[Spot].Kind].Length;
		if (Sim->HasRoomToPullOut(SpotLanes[Spot], SpotAlongs[Spot] + Length * 0.5, Length))
		{
			It.RemoveCurrent();
			StartLeaving(Spot);
		}
	}
	// Those come to stand beside their spot: out of the road, sliding in, the same car in its own paint.
	TMap<uint32, TPair<int32, FDreamCityAgentHandle>> Here;
	Sim->GetVehicles().ForEach([&](const int32 Slot, const FDreamCityVehicle& Vehicle) { Here.Add(Vehicle.Number, { Slot, Sim->GetVehicles().HandleOf(Slot) }); });
	for (auto It = Parkings.CreateIterator(); It; ++It)
	{
		const TPair<int32, FDreamCityAgentHandle>* Found = Here.Find(It.Key());
		const FDreamCityVehicle* Vehicle = Found ? Sim->GetVehicles().Find(Found->Value) : nullptr;
		FParked& Car = Parked[It.Value()];
		// Gone, or gone past it: the spot free again.
		if (!Vehicle || (Vehicle->bPullDone && Vehicle->PullStage == EDreamCityPullStage::None) || Vehicle->Orders.PullOver.Track != SpotLanes[It.Value()])
		{
			Car.bComing = false;
			It.RemoveCurrent();
			continue;
		}
		if (Vehicle->PullStage != EDreamCityPullStage::Standing)
		{
			continue;
		}
		const int32 Spot = It.Value();
		SpotLooks[Spot] = LookOf(Vehicle->Number, Vehicle->Kind, 0);
		SpotLooks[Spot].Flags &= ~(DreamCity::Traffic::VehicleFlags::TurnLeft | DreamCity::Traffic::VehicleFlags::TurnRight | DreamCity::Traffic::VehicleFlags::Brake);
		FSlide& Slide = Slides.Add(Spot);
		Slide.Lane = Sim->TransformOf(Found->Key, 1.0);
		// A body slides in from where it stands -- its place on the ground and the way it faces, level -- not from where the
		// traffic draws it, which it may not have come to.
		const FNear* Body = Near.IsValidIndex(Found->Key) ? &Near[Found->Key] : nullptr;
		if (const AActor* Actor = Body && Body->Mode == EDreamCityVehicleMode::Physics && Body->Number == Vehicle->Number ? Body->Actor.Get() : nullptr)
		{
			const FTransform Ground = GroundOf(*Actor);
			const FVector At = Ground.GetLocation();
			Slide.Lane = FTransform(FRotator(0.0, Ground.Rotator().Yaw, 0.0), FVector(At.X, At.Y, Slide.Lane.GetLocation().Z));
		}
		Slide.Start = Now;
		Slide.bIn = true;
		Car = FParked();
		Car.Kind = Vehicle->Kind;
		Sim->Remove(Found->Value);
		It.RemoveCurrent();
	}
	// Slid in: parked. Slid out: on the road again, pulled over beside its lane, back into it once there is room.
	for (auto It = Slides.CreateIterator(); It; ++It)
	{
		if (Now - It.Value().Start < SlideTime)
		{
			continue;
		}
		const int32 Spot = It.Key();
		if (!It.Value().bIn)
		{
			const int32 Kind = Parked[Spot].Kind;
			const FDreamCityAgentHandle Handle = Sim->AddPulledOver(SpotLanes[Spot], SpotAlongs[Spot] + Sim->GetKinds()[Kind].Length * 0.5, Kind);
			if (const FDreamCityVehicle* Made = Sim->GetVehicles().Find(Handle))
			{
				PaintKept.Add(Made->Number, SpotLooks[Spot]);
				NextToSend = FMath::Max(NextToSend, Made->Number);
			}
			if (AActor* Actor = Parked[Spot].Actor.Get())
			{
				Store(Actor, Kind);
				ParkedActors.Remove(Actor);
			}
			if (Parked[Spot].Instance != INDEX_NONE)
			{
				Placed[Kind][Parked[Spot].Instance] = DreamCityTrafficComponentPrivate::Hidden;
				Spare[Kind].Add(Parked[Spot].Instance);
			}
			Parked[Spot] = FParked();
		}
		It.RemoveCurrent();
	}
	// The actors of those sliding moved with them.
	for (const TPair<TWeakObjectPtr<AActor>, int32>& Entry : ParkedActors)
	{
		AActor* Actor = Entry.Key.Get();
		IDreamCityTrafficVehicle* AsCar = Actor ? Cast<IDreamCityTrafficVehicle>(Actor) : nullptr;
		if (AsCar && Slides.Contains(Entry.Value))
		{
			Actor->SetActorTransform(AsCar->GetTrafficOffset() * ParkedFrameOf(Entry.Value), false, nullptr, ETeleportType::TeleportPhysics);
		}
	}
}

bool UDreamCityTrafficComponent::ChooseStoppingPlace(FDreamCityStopAtRule& Rule, FDreamCityRandom& Random) const
{
	using namespace DreamCityTrafficComponentPrivate;
	Rule.Place = INDEX_NONE;
	Rule.Track = INDEX_NONE;
	const FDreamCityVehicle* Vehicle = FindVehicle(Rule.Agent.Number);
	if (!Sim || !Vehicle)
	{
		return false;
	}
	const FDreamCityLaneGraph& Graph = Sim->GetGraph();
	// Where it comes to: where it was sent, or the way into a place's lot.
	int32 Lane = INDEX_NONE;
	double Door = 0.0;
	if (Rule.bCall)
	{
		const FCall* Call = Calls.Find(Vehicle->Number);
		if (!Call)
		{
			return false;
		}
		Lane = Call->Track;
		Door = Call->Distance;
		Rule.Drawn = float(Call->Dwell);
	}
	else if (Places)
	{
		TArray<int32> Candidates(Rule.Story.IsNone() ? Places->OfGoal(Rule.Goal) : Places->OfStory(Rule.Story));
		// Of shops, those open now or within the hour, as their hours and the game's word on them say.
		const UDreamCityData* Data = SourceCity();
		if (Rule.bOpenShops && Data)
		{
			const double Hour = HourNow();
			Candidates.RemoveAll([&](const int32 Index)
			{
				const FDreamCityPlace& Place = Places->GetPlaces()[Index];
				const FDreamCityShop* Shop = Data->Lots.IsValidIndex(Place.Lot) ? DreamCity::Life::ShopOf(*Data, Data->Lots[Place.Lot].Id) : nullptr;
				return !Shop || !(DreamCity::Life::IsOpen(GetWorld(), *Data, Shop->Shop, Hour) || DreamCity::Life::IsOpen(GetWorld(), *Data, Shop->Shop, FMath::Fmod(Hour + 1.0, 24.0)));
			});
		}
		Rule.Place = Places->Choose(Candidates, Rule.Agent.Location, Random, true, 0.0, Rule.MaxDistance);
		if (Rule.Place == INDEX_NONE)
		{
			return false;
		}
		Lane = Places->GetPlaces()[Rule.Place].Lane;
		Door = Places->GetPlaces()[Rule.Place].LaneDistance;
	}
	if (!Graph.GetTracks().IsValidIndex(Lane))
	{
		return false;
	}
	// By the kerb of that road, its way, as near as it may stop: in the lane beside where the kerb's is no lane for cars.
	const auto StoppingLaneOf = [&](const int32 Of)
	{
		const int32 Kerb = Sim->KerbLaneOf(Of);
		return Kerb != INDEX_NONE && !Graph.GetTrack(Kerb).bBus ? Kerb : Of;
	};
	const int32 On = StoppingLaneOf(Lane);
	const double Length = Sim->GetKinds()[Vehicle->Kind].Length;
	double At = 0.0;
	// One sent there that finds no room as the others leave it -- a short stretch between a crossing and a junction, say --
	// stands where it must, only off the crossings and short of the line.
	if (Sim->FindStoppingPlace(On, Door, Length, Rule.Reach, At) || (Rule.bCall && Sim->FindStoppingPlace(On, Door, Length, Rule.Reach, At, true)))
	{
		Rule.Track = On;
		Rule.Distance = float(At);
		return true;
	}
	// Nowhere there at all -- the lane's stop's box, say: the nearest place within twice Reach on another kerb lane going the
	// same way, across the crossing or the junction, that it can get to.
	FVector Way;
	const FVector Point = Graph.PointAt(On, Door, &Way);
	double Least = Rule.Reach * 2.0;
	for (const int32 Track : Graph.TracksNear(Point, Least))
	{
		if (Track == On || Track >= Graph.NumLanes() || StoppingLaneOf(Track) != Track || Graph.GetTrack(Track).bBus)
		{
			continue;
		}
		const double Along = Sim->AlongTrack(Track, Point);
		FVector Its;
		Graph.PointAt(Track, Along, &Its);
		double Here = 0.0;
		if (FVector::DotProduct(Its.GetSafeNormal2D(), Way.GetSafeNormal2D()) < 0.8 || !Sim->FindStoppingPlace(Track, Along, Length, Rule.Reach, Here))
		{
			continue;
		}
		const double Far = FVector::Dist2D(Graph.PointAt(Track, Here), Point);
		if (Far <= Least && (Track == Vehicle->Place.Track || !Graph.FindRoute(Vehicle->Place.Track, Track, Sim->GetClosed()).IsEmpty()))
		{
			Least = Far;
			Rule.Track = Track;
			Rule.Distance = float(Here);
		}
	}
	return Rule.Track != INDEX_NONE;
}

FDreamCityAgentHandle UDreamCityTrafficComponent::AddUnseen(const int32 Kind, const FVector& From, const double Nearest, const double Farthest, const TBitArray<>* Lanes,
	const int32 Toward, const TConstArrayView<FDreamCityViewer> Viewers, FDreamCityRandom& Random)
{
	if (!Sim || !Sim->GetKinds().IsValidIndex(Kind))
	{
		return FDreamCityAgentHandle();
	}
	const FDreamCityLaneGraph& Graph = Sim->GetGraph();
	const double Length = Sim->GetKinds()[Kind].Length;
	TArray<int32> Candidates;
	TArray<int32> Around;
	if (Lanes)
	{
		for (TConstSetBitIterator<> It(*Lanes); It; ++It)
		{
			Around.Add(It.GetIndex());
		}
	}
	else
	{
		Around = Graph.TracksNear(From, Farthest);
	}
	for (const int32 Track : Around)
	{
		const FDreamCityTrack& Lane = Graph.GetTrack(Track);
		if (Track < Graph.NumLanes() && !Lane.bBus && Lane.Length > Length * 2.0)
		{
			Candidates.Add(Track);
		}
	}
	Candidates.Sort();
	for (int32 Tries = 0; Tries < 24 && !Candidates.IsEmpty(); ++Tries)
	{
		const int32 Track = Candidates[Random.RangeInt(0, Candidates.Num() - 1)];
		const double Distance = Length + Random.Fraction() * (Graph.GetTrack(Track).Length - Length * 2.0);
		const FVector Point = Graph.PointAt(Track, Distance);
		const double Away = FVector::Dist2D(Point, From);
		const bool bSeen = DreamCity::Agents::IsSeen(Point, Length, Viewers, ViewDistance);
		const bool bNear = !Viewers.IsEmpty() && DreamCity::Agents::NearestViewer(Point, Viewers) < MinSpawnDistance;
		if (Away < Nearest || Away > Farthest || bSeen || bNear || (Toward != INDEX_NONE && Track != Toward && Graph.FindRoute(Track, Toward, Sim->GetClosed()).IsEmpty()))
		{
			continue;
		}
		return Sim->Add(Track, Distance, 0.0, Kind);
	}
	return FDreamCityAgentHandle();
}

int32 UDreamCityTrafficComponent::Dispatch(const EDreamCityDuty Duty, const FVector To, const float Dwell)
{
	using namespace DreamCityTrafficComponentPrivate;
	if (!Sim)
	{
		return INDEX_NONE;
	}
	const int32 Kind = KindDuties.IndexOfByKey(Duty);
	const FDreamCityLaneGraph& Graph = Sim->GetGraph();
	const FDreamCityTrackPoint There = Graph.FindNearest(To, 5000.0, true, true);
	if (Kind == INDEX_NONE || There.Track == INDEX_NONE)
	{
		UE_LOG(LogDreamCityAgents, Warning, TEXT("DCL1017: %s sends no vehicle to %s: %s"), *GetPathName(), *To.ToCompactString(),
			Kind == INDEX_NONE ? TEXT("no type of its has that duty") : TEXT("no lane is near there"));
		return INDEX_NONE;
	}
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this);
	const UWorld* World = GetWorld();
	const TArray<FDreamCityViewer> Viewers = GivenViewers ? *GivenViewers : Agents ? Agents->GetViewers() : World ? DreamCity::Agents::ViewersOf(*World) : TArray<FDreamCityViewer>();
	FDreamCityRandom Random(DreamCity::SeedFor(DutySeed, *FString::Printf(TEXT("dispatch/%u"), Dispatched++)));
	// From as far off as vehicles come, where no player sees it, with a way there.
	const FDreamCityAgentHandle Handle = AddUnseen(Kind, There.Location, SpawnRadius * 0.6, SpawnRadius * DispatchFarther, nullptr, There.Track, Viewers, Random);
	const FDreamCityVehicle* Made = Sim->GetVehicles().Find(Handle);
	if (!Made)
	{
		UE_LOG(LogDreamCityAgents, Warning, TEXT("DCL1017: %s sends no vehicle to %s: nowhere out of sight with a way there"), *GetPathName(), *To.ToCompactString());
		return INDEX_NONE;
	}
	FDreamCityTrafficOrders Kept = Made->TrafficOrders;
	Kept.bStay = true;
	Sim->SetTrafficOrders(Handle, Kept);
	FCall& Call = Calls.Add(Made->Number);
	Call.Track = There.Track;
	Call.Distance = There.Distance;
	Call.Dwell = FMath::Max(double(Dwell), 0.0);
	// Its behaviour, started as it was made, starts again knowing where it was sent.
	const int32 Number = int32(Made->Number);
	Brains.Stop(Number);
	Unstarted.Remove(Number);
	return Number;
}

void UDreamCityTrafficComponent::TendDuties(const TConstArrayView<FDreamCityViewer> Viewers)
{
	using namespace DreamCityTrafficComponentPrivate;
	if (!Sim || KindDuties.IsEmpty())
	{
		return;
	}
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this);
	const TDreamCityAgentPool<FDreamCityVehicle>& Traffic = Sim->GetVehicles();
	const double Now = Sim->GetTime();
	const auto TellOf = [&](const FGameplayTag& Tag, const FDreamCityVehicle& Vehicle, const int32 Slot, const bool bEnd, const FDreamCityId& Lot)
	{
		if (!Agents || !Tag.IsValid())
		{
			return;
		}
		FDreamCityDutyEvent Payload;
		Payload.Number = int32(Vehicle.Number);
		Payload.bEnd = bEnd;
		Payload.Track = Vehicle.Place.Track;
		Payload.Lot = Lot;
		FDreamCityAgentEvent Event;
		Event.Tag = Tag;
		Event.Location = Sim->TransformOf(Slot, 1.0).GetLocation();
		Event.Actor = GetVehicleActor(Slot);
		Event.Payload = FInstancedStruct::Make(Payload);
		Agents->Tell(MoveTemp(Event));
	};
	// Sirens on and off, and heard near the players; standing at a door told; those sent done there once they stood and went.
	TSet<uint32> Here;
	TMap<int32, int32> Kept;
	Traffic.ForEach([&](const int32 Slot, const FDreamCityVehicle& Vehicle)
	{
		Here.Add(Vehicle.Number);
		const EDreamCityDuty Duty = GetDuty(Vehicle.Kind);
		if (Duty == EDreamCityDuty::Patrol)
		{
			++Kept.FindOrAdd(Vehicle.Kind);
		}
		const bool bSiren = Vehicle.HasWay();
		const bool bStanding = Vehicle.PullStage == EDreamCityPullStage::Standing;
		FOnDuty* Was = OnDuty.Find(Vehicle.Number);
		if (!Was && !bSiren && !bStanding)
		{
			return;
		}
		FOnDuty& Duties = Was ? *Was : OnDuty.Add(Vehicle.Number);
		if (bSiren != Duties.bSiren)
		{
			TellOf(DreamCity::Tags::VehicleSiren, Vehicle, Slot, !bSiren, FDreamCityId());
		}
		const FVector At = Sim->TransformOf(Slot, 1.0).GetLocation();
		if (bSiren && Agents && Now - Duties.HeardAt >= SirenHeardEvery && !Viewers.IsEmpty() && DreamCity::Agents::NearestViewer(At, Viewers) < ViewDistance)
		{
			Duties.HeardAt = Now;
			Agents->ReportStimulus(DreamCity::Tags::StimulusSiren, At, GetVehicleActor(Slot));
		}
		if (bStanding != Duties.bStanding)
		{
			const FDreamCityBrain* Brain = Brains.Find(int32(Vehicle.Number));
			const FDreamCityStopAtRule* Stop = Brain ? Brain->Mind.FindRule<FDreamCityStopAtRule>() : nullptr;
			const UDreamCityData* Data = SourceCity();
			const FDreamCityPlace* Place = Stop && Places && Places->GetPlaces().IsValidIndex(Stop->Place) ? &Places->GetPlaces()[Stop->Place] : nullptr;
			const FDreamCityId Lot = Place && Data && Data->Lots.IsValidIndex(Place->Lot) ? Data->Lots[Place->Lot].Id : FDreamCityId();
			TellOf(Stop ? Stop->Tag : FGameplayTag(), Vehicle, Slot, !bStanding, Lot);
			if (FCall* Call = Calls.Find(Vehicle.Number); Call && bStanding)
			{
				Call->bStood = true;
			}
		}
		Duties.bSiren = bSiren;
		Duties.bStanding = bStanding;
		if (const FCall* Call = Calls.Find(Vehicle.Number); Call && Call->bStood && Vehicle.bPullDone && Vehicle.PullStage == EDreamCityPullStage::None)
		{
			Calls.Remove(Vehicle.Number);
		}
	});
	for (auto It = OnDuty.CreateIterator(); It; ++It)
	{
		if (!Here.Contains(It.Key()))
		{
			It.RemoveCurrent();
		}
	}
	for (auto It = Calls.CreateIterator(); It; ++It)
	{
		if (!Here.Contains(It.Key()))
		{
			It.RemoveCurrent();
		}
	}
	for (auto It = Swept.CreateIterator(); It; ++It)
	{
		if (!Here.Contains(It.Key()))
		{
			It.RemoveCurrent();
		}
	}
	if (Viewers.IsEmpty())
	{
		return;
	}
	// Patrols kept as many as their types say, made within their zones where no player sees them.
	for (int32 Kind = 0; Kind < KindDuties.Num(); ++Kind)
	{
		const FDreamCityVehicleType* Type = KindTypes.IsValidIndex(Kind) && Vehicles.IsValidIndex(KindTypes[Kind]) ? &Vehicles[KindTypes[Kind]] : nullptr;
		if (KindDuties[Kind] != EDreamCityDuty::Patrol || !Type || Kept.FindRef(Kind) >= Type->Stay)
		{
			continue;
		}
		const TBitArray<>& Zone = GetLanesWithin(KindZones[Kind], 0.0f);
		if (!Zone.Contains(true))
		{
			continue;
		}
		FDreamCityRandom Random(DreamCity::SeedFor(DutySeed, *FString::Printf(TEXT("patrol/%d/%u"), Kind, Dispatched++)));
		const FDreamCityAgentHandle Handle = AddUnseen(Kind, Viewers[0].Location, 0.0, TNumericLimits<double>::Max(), &Zone, INDEX_NONE, Viewers, Random);
		if (const FDreamCityVehicle* Made = Sim->GetVehicles().Find(Handle))
		{
			FDreamCityTrafficOrders Stay = Made->TrafficOrders;
			Stay.bStay = true;
			Sim->SetTrafficOrders(Handle, Stay);
		}
	}
	// Now and then an emergency vehicle by of its own: from out of sight on one side of a player to out of sight on the other.
	if (EmergencyEvery > 0.0f && KindDuties.Contains(EDreamCityDuty::Emergency))
	{
		FDreamCityRandom Random(DreamCity::SeedFor(DutySeed, *FString::Printf(TEXT("emergency/%u"), Dispatched)));
		if (NextEmergency < 0.0)
		{
			NextEmergency = Now + EmergencyEvery * Random.Range(0.5, 1.5);
		}
		else if (Now >= NextEmergency)
		{
			NextEmergency = Now + EmergencyEvery * Random.Range(0.5, 1.5);
			const double Angle = Random.Range(0.0, UE_DOUBLE_TWO_PI);
			Dispatch(EDreamCityDuty::Emergency, Viewers[0].Location + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.0) * double(EmergencyReach), 0.0f);
		}
	}
	// Those sent to crashes, when their time comes.
	for (int32 Index = CrashCalls.Num() - 1; Index >= 0; --Index)
	{
		if (Now >= CrashCalls[Index].Key)
		{
			const FVector Where = CrashCalls[Index].Value;
			CrashCalls.RemoveAt(Index);
			Dispatch(EDreamCityDuty::Emergency, Where, 90.0f);
		}
	}
}

void UDreamCityTrafficComponent::HearEvent(const FDreamCityAgentEvent& Event)
{
	// A crash near the players, or someone thrown: an emergency vehicle sent there a while after, where told to.
	if (bDispatchOnCrash && Sim && (Event.Tag == DreamCity::Tags::VehicleCrashed || Event.Tag == DreamCity::Tags::PersonHitThrown))
	{
		FDreamCityRandom Delay(DreamCity::SeedFor(DutySeed, *FString::Printf(TEXT("crash/%d"), CrashCalls.Num() + int32(Dispatched))));
		CrashCalls.Emplace(Sim->GetTime() + Delay.Range(double(MinDispatchDelay), double(FMath::Max(MinDispatchDelay, MaxDispatchDelay))), Event.Location);
	}
	if (bFlushing || Brains.Num() == 0)
	{
		return;
	}
	for (const FNear& Body : Near)
	{
		const AActor* Actor = Body.Actor.Get();
		if (!Actor || (Event.Actor.Get() != Actor && Event.Other.Get() != Actor))
		{
			continue;
		}
		if (FDreamCityBrain* Brain = Brains.Find(int32(Body.Number)))
		{
			Brains.Send(*Brain, Event.Tag, FConstStructView::Make(Event));
		}
	}
}

bool UDreamCityTrafficComponent::SendToAgent(const int32 Number, const FGameplayTag Tag, const FConstStructView Payload)
{
	FDreamCityBrain* Brain = Brains.Find(Number);
	if (!Brain)
	{
		return false;
	}
	Brains.Send(*Brain, Tag, Payload);
	return true;
}

void UDreamCityTrafficComponent::SendToAll(const FGameplayTag Tag, const FConstStructView Payload)
{
	Brains.ForEach([this, Tag, Payload](FDreamCityBrain& Brain) { Brains.Send(Brain, Tag, Payload); });
}

#if WITH_EDITOR
void UDreamCityTrafficComponent::PostEditChangeProperty(FPropertyChangedEvent& Event)
{
	Super::PostEditChangeProperty(Event);
	// What only changes how the vehicles there are drive and come and go, or what is near the players, is taken on at once,
	// in a game too; anything else makes the traffic again, as it now says, on the next tick.
	static const TSet<FName> AtOnce = {
		GET_MEMBER_NAME_CHECKED(UDreamCityTrafficComponent, MaxVehicles), GET_MEMBER_NAME_CHECKED(UDreamCityTrafficComponent, Density),
		GET_MEMBER_NAME_CHECKED(UDreamCityTrafficComponent, SpawnRadius), GET_MEMBER_NAME_CHECKED(UDreamCityTrafficComponent, MinSpawnDistance),
		GET_MEMBER_NAME_CHECKED(UDreamCityTrafficComponent, DespawnRadius), GET_MEMBER_NAME_CHECKED(UDreamCityTrafficComponent, ViewDistance),
		GET_MEMBER_NAME_CHECKED(UDreamCityTrafficComponent, SpawnsPerStep), GET_MEMBER_NAME_CHECKED(UDreamCityTrafficComponent, StuckTime),
		GET_MEMBER_NAME_CHECKED(UDreamCityTrafficComponent, Acceleration), GET_MEMBER_NAME_CHECKED(UDreamCityTrafficComponent, ComfortableBraking),
		GET_MEMBER_NAME_CHECKED(UDreamCityTrafficComponent, MaxBraking), GET_MEMBER_NAME_CHECKED(UDreamCityTrafficComponent, MinGap),
		GET_MEMBER_NAME_CHECKED(UDreamCityTrafficComponent, Headway), GET_MEMBER_NAME_CHECKED(UDreamCityTrafficComponent, SpeedSpread),
		GET_MEMBER_NAME_CHECKED(UDreamCityTrafficComponent, bChangeLanes), GET_MEMBER_NAME_CHECKED(UDreamCityTrafficComponent, LaneChangeTime),
		GET_MEMBER_NAME_CHECKED(UDreamCityTrafficComponent, ChangeCooldown), GET_MEMBER_NAME_CHECKED(UDreamCityTrafficComponent, SignalLead),
		GET_MEMBER_NAME_CHECKED(UDreamCityTrafficComponent, ChangeGain),
		GET_MEMBER_NAME_CHECKED(UDreamCityTrafficComponent, Politeness), GET_MEMBER_NAME_CHECKED(UDreamCityTrafficComponent, SafeBraking),
		GET_MEMBER_NAME_CHECKED(UDreamCityTrafficComponent, KerbBias), GET_MEMBER_NAME_CHECKED(UDreamCityTrafficComponent, NoChangeBeforeEnd),
		GET_MEMBER_NAME_CHECKED(UDreamCityTrafficComponent, bActors), GET_MEMBER_NAME_CHECKED(UDreamCityTrafficComponent, ActorRadius),
		GET_MEMBER_NAME_CHECKED(UDreamCityTrafficComponent, MaxActors), GET_MEMBER_NAME_CHECKED(UDreamCityTrafficComponent, PhysicsRadius),
		GET_MEMBER_NAME_CHECKED(UDreamCityTrafficComponent, MaxBodies), GET_MEMBER_NAME_CHECKED(UDreamCityTrafficComponent, LoseDistance),
		GET_MEMBER_NAME_CHECKED(UDreamCityTrafficComponent, RejoinTime), GET_MEMBER_NAME_CHECKED(UDreamCityTrafficComponent, HitTime),
		GET_MEMBER_NAME_CHECKED(UDreamCityTrafficComponent, SideReach), GET_MEMBER_NAME_CHECKED(UDreamCityTrafficComponent, SteerLookAhead),
		GET_MEMBER_NAME_CHECKED(UDreamCityTrafficComponent, MinSteerLookAhead), GET_MEMBER_NAME_CHECKED(UDreamCityTrafficComponent, ThrottleResponse),
		GET_MEMBER_NAME_CHECKED(UDreamCityTrafficComponent, ThrottleBuildUp), GET_MEMBER_NAME_CHECKED(UDreamCityTrafficComponent, MaxParkedActors),
		GET_MEMBER_NAME_CHECKED(UDreamCityTrafficComponent, UnparkSpeed), GET_MEMBER_NAME_CHECKED(UDreamCityTrafficComponent, FarThinkRate),
	};
	const UDreamCityData* Data = SourceCity();
	if (Sim && Data && AtOnce.Contains(Event.GetMemberPropertyName()))
	{
		Sim->SetSettings(MakeSettings(*Data));
		return;
	}
	Discard();
}
#endif

namespace DreamCity::Traffic
{
	void NameSignalAssets(const TFunctionRef<void(const FString& Path)> Name)
	{
		Name(DreamCityTrafficComponentPrivate::LampMesh);
		for (const TCHAR* Material : DreamCityTrafficComponentPrivate::LampMaterials)
		{
			Name(Material);
		}
	}
}
