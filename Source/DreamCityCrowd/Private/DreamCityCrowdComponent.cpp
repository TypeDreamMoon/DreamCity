// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityCrowdComponent.h"

#include "DreamCityAgentsSubsystem.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityPerson.h"
#include "DreamCityRandom.h"
#include "DreamCityTrafficComponent.h"
#include "DreamCityVehicleSim.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"

namespace DreamCityCrowdComponentPrivate
{
	/** What a person is drawn with when the crowd names none: the engine's cylinder, made a figure. */
	const TCHAR* const FigureMesh = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
	const FVector FigureSize(50.0, 50.0, 175.0);

	/** Where an instance drawing nothing waits: far below, too small to see. */
	const FTransform Hidden(FQuat::Identity, FVector(0.0, 0.0, -1.0e7), FVector(0.001));

	/** How far someone walked, as drawn: kept to this, so a float holds it to the millimetre, cm. */
	constexpr double WalkedWraps = 100000.0;

	/** Someone walking back this near the walkways takes them up again; further off than FindWayWithin, they do not try, cm. */
	constexpr double BackOnTheWay = 30.0;
	constexpr double FindWayWithin = 3000.0;

	/** How near what moves someone must come to touch them, beyond the room they take, cm; and how far above or below they
	 *  can be and still be touched. */
	constexpr double Touch = 5.0;
	constexpr double TouchHeight = 200.0;

	/** How long someone runs from a vehicle; and, hit, before they can be hit again, s. */
	constexpr double DodgeFor = 1.0;
	constexpr double HitAgainAfter = 1.0;

	/** What a game added that moves faster than this was put where it is, not moved there, cm/s. */
	constexpr double Teleported = 10000.0;

	/** How far from a lane someone in the road is in it, cm. */
	constexpr double InALane = 250.0;

	IDreamCityCrowdPerson* AsPerson(AActor* Actor)
	{
		return Cast<IDreamCityCrowdPerson>(Actor);
	}

	FVector Flat(const FVector& Vector)
	{
		return FVector(Vector.X, Vector.Y, 0.0);
	}
}

UDreamCityCrowdComponent::UDreamCityCrowdComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	bTickInEditor = false;
}

UDreamCityData* UDreamCityCrowdComponent::SourceCity() const
{
	if (City)
	{
		return City;
	}
	const ADreamCityActor* Owner = Cast<ADreamCityActor>(GetOwner());
	return Owner ? Owner->City.Get() : nullptr;
}

UDreamCityTrafficComponent* UDreamCityCrowdComponent::FindTraffic() const
{
	if (UDreamCityTrafficComponent* Given = GivenTraffic.Get())
	{
		return Given;
	}
	if (UDreamCityTrafficComponent* Beside = GetOwner() ? GetOwner()->FindComponentByClass<UDreamCityTrafficComponent>() : nullptr)
	{
		return Beside;
	}
	const UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this);
	const UDreamCityData* Data = SourceCity();
	return Agents && Data ? Agents->FindAgents<UDreamCityTrafficComponent>([Data](const UDreamCityTrafficComponent& Traffic) { return Traffic.GetCity() == Data; }) : nullptr;
}

int32 UDreamCityCrowdComponent::NumPeople() const
{
	return Sim ? Sim->GetPeople().Num() : 0;
}

int32 UDreamCityCrowdComponent::NumActors(const EDreamCityPersonMode Mode) const
{
	if (Mode == EDreamCityPersonMode::Stored)
	{
		int32 Kept = 0;
		for (const TArray<TWeakObjectPtr<AActor>>& Kind : Pool)
		{
			Kept += Kind.Num();
		}
		return Kept;
	}
	int32 Count = 0;
	for (const FNear& Person : Near)
	{
		const bool bReacting = Person.State == ENearState::Reacting;
		Count += Person.Actor.IsValid() && bReacting == (Mode == EDreamCityPersonMode::Reacting) ? 1 : 0;
	}
	return Count;
}

AActor* UDreamCityCrowdComponent::GetPersonActor(const int32 Slot) const
{
	return Near.IsValidIndex(Slot) ? Near[Slot].Actor.Get() : nullptr;
}

void UDreamCityCrowdComponent::AddMover(AActor* Actor, const FVector HalfSize)
{
	if (!IsValid(Actor))
	{
		return;
	}
	RemoveMover(Actor);
	FAdded& Mover = Added.AddDefaulted_GetRef();
	Mover.Actor = Actor;
	Mover.HalfSize = HalfSize;
}

void UDreamCityCrowdComponent::RemoveMover(AActor* Actor)
{
	Added.RemoveAll([Actor](const FAdded& Mover) { return Mover.Actor.Get() == Actor; });
}

void UDreamCityCrowdComponent::Restart()
{
	Discard();
}

void UDreamCityCrowdComponent::SetViewers(TArray<FDreamCityViewer> InViewers)
{
	GivenViewers = MoveTemp(InViewers);
}

void UDreamCityCrowdComponent::ClearViewers()
{
	GivenViewers.Reset();
}

void UDreamCityCrowdComponent::SetPolicy(TSharedPtr<IDreamCityCrowdPolicy> InPolicy)
{
	Policy = MoveTemp(InPolicy);
	if (Sim)
	{
		Sim->SetPolicy(Policy);
	}
}

void UDreamCityCrowdComponent::SetTraffic(UDreamCityTrafficComponent* InTraffic)
{
	GivenTraffic = InTraffic;
}

void UDreamCityCrowdComponent::Discard()
{
	for (AActor* Made : MadeActors)
	{
		if (IsValid(Made))
		{
			Made->Destroy();
		}
	}
	MadeActors.Reset();
	Near.Reset();
	Pool.Reset();
	KindMeshes.Reset();
	KindClasses.Reset();
	for (UInstancedStaticMeshComponent* Mesh : Meshes)
	{
		if (IsValid(Mesh))
		{
			Mesh->DestroyComponent();
		}
	}
	Meshes.Reset();
	MeshPlacements.Reset();
	Placed.Reset();
	PlacedData.Reset();
	Drawn.Reset();
	Spare.Reset();
	Sim.Reset();
	Lanes.Reset();
	PreparedCity.Reset();
	PreparedRevision = INDEX_NONE;
	bPopulated = false;
}

bool UDreamCityCrowdComponent::Prepare()
{
	using namespace DreamCityCrowdComponentPrivate;
	Discard();
	UDreamCityData* Data = SourceCity();
	if (!Data || Data->Traffic.Walkways.IsEmpty())
	{
		return false;
	}
	const FDreamCityAgentGraphs Graphs = DreamCity::Agents::GraphsOf(*Data);
	Lanes = Graphs.Lanes;

	// The kinds, each stood on its feet by its mesh's bounds, as wide as it is the room it takes; a figure when none is named.
	TArray<FDreamCityPersonKind> Kinds;
	for (const FDreamCityPersonType& Type : People)
	{
		if (!Type.Mesh || Type.Weight <= 0.0f)
		{
			continue;
		}
		const FBox Box = Type.Mesh->GetBoundingBox();
		FDreamCityPersonKind& Kind = Kinds.AddDefaulted_GetRef();
		Kind.Radius = FMath::Clamp(FMath::Max(Box.GetSize().X, Box.GetSize().Y) * 0.5, 15.0, 60.0);
		Kind.Weight = Type.Weight;
		KindMeshes.Add(Type.Mesh);
		KindClasses.Add(Type.Actor && Type.Actor->ImplementsInterface(UDreamCityCrowdPerson::StaticClass()) ? Type.Actor : TSubclassOf<AActor>(ADreamCityPerson::StaticClass()));
		MeshPlacements.Add(FTransform(FQuat::Identity, FVector(-Box.GetCenter().X, -Box.GetCenter().Y, -Box.Min.Z)));
	}
	if (Kinds.IsEmpty())
	{
		UStaticMesh* Figure = LoadObject<UStaticMesh>(nullptr, FigureMesh);
		if (!Figure)
		{
			return false;
		}
		FDreamCityPersonKind& Kind = Kinds.AddDefaulted_GetRef();
		Kind.Radius = FigureSize.X * 0.5;
		KindMeshes.Add(Figure);
		KindClasses.Add(ADreamCityPerson::StaticClass());
		// The cylinder is a metre each way about its middle.
		MeshPlacements.Add(FTransform(FQuat::Identity, FVector(0.0, 0.0, FigureSize.Z * 0.5), FigureSize / 100.0));
	}
	Pool.SetNum(Kinds.Num());

	for (UStaticMesh* KindMesh : KindMeshes)
	{
		UInstancedStaticMeshComponent* Mesh = NewObject<UInstancedStaticMeshComponent>(GetOwner() ? static_cast<UObject*>(GetOwner()) : this, NAME_None, RF_Transient);
		Mesh->SetupAttachment(this);
		// The walkways are in the world's coordinates, wherever the component is.
		Mesh->SetAbsolute(true, true, true);
		Mesh->SetWorldTransform(FTransform::Identity);
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetStaticMesh(KindMesh);
		// How far each has walked and how fast it walks: for a material that animates them.
		Mesh->SetNumCustomDataFloats(2);
		Mesh->RegisterComponent();
		Meshes.Add(Mesh);
	}
	Placed.SetNum(Meshes.Num());
	PlacedData.SetNum(Meshes.Num());
	Spare.SetNum(Meshes.Num());

	Sim = MakeUnique<FDreamCityCrowdSim>(Graphs.Walks.ToSharedRef(), Graphs.Crossings, MoveTemp(Kinds), MakeSettings(*Data),
		DreamCity::SeedFor(Data->SeedRoot, *FString::Printf(TEXT("crowd/%d"), Seed)));
	Sim->SetPolicy(Policy);
	if (const UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this))
	{
		Sim->SetTime(Agents->GetTime());
		PreparedRound = Agents->GetRound();
	}
	Clock = FDreamCityFixedStep();
	Clock.Step = 1.0 / FMath::Clamp(StepRate, 5.0f, 120.0f);
	PreparedCity = Data;
	PreparedRevision = Data->Revision;
	return true;
}

FDreamCityCrowdSettings UDreamCityCrowdComponent::MakeSettings(const UDreamCityData& Data) const
{
	FDreamCityCrowdSettings Settings;
	Settings.WalkSpeed = WalkSpeed;
	Settings.SpeedSpread = SpeedSpread;
	Settings.Acceleration = Acceleration;
	Settings.Deceleration = Deceleration;
	Settings.LookAhead = LookAhead;
	Settings.Gap = Gap;
	Settings.SideSpeed = SideSpeed;
	Settings.bKeepRight = Data.bKeepRight;
	Settings.AlongWeight = AlongWeight;
	Settings.CornerWeight = CornerWeight;
	Settings.CrossingWeight = CrossingWeight;
	Settings.CrossingMargin = CrossingMargin;
	Settings.CrossingHurry = CrossingHurry;
	Settings.MaxPeople = MaxPeople;
	Settings.Density = Density;
	Settings.SpawnRadius = SpawnRadius;
	Settings.MinSpawnDistance = MinSpawnDistance;
	Settings.DespawnRadius = FMath::Max(DespawnRadius, SpawnRadius);
	Settings.ViewDistance = ViewDistance;
	Settings.SpawnsPerStep = SpawnsPerStep;
	Settings.StuckTime = StuckTime;
	return Settings;
}

void UDreamCityCrowdComponent::TickComponent(const float DeltaTime, const ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	using namespace DreamCityCrowdComponentPrivate;
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this);
	const UDreamCityData* Data = SourceCity();
	// A new round makes the crowd afresh, as at the start.
	if (!Sim || PreparedCity.Get() != Data || (Data && Data->Revision != PreparedRevision) || (Agents && Agents->GetRound() != PreparedRound))
	{
		if (!Prepare())
		{
			return;
		}
	}
	const UWorld* World = GetWorld();
	const TArray<FDreamCityViewer> Viewers = GivenViewers ? *GivenViewers : Agents ? Agents->GetViewers() : World ? DreamCity::Agents::ViewersOf(*World) : TArray<FDreamCityViewer>();
	if (!bPopulated && !Viewers.IsEmpty())
	{
		Sim->Populate(Viewers);
		bPopulated = true;
	}

	// The traffic, where it runs on the same lanes the crowd's crossings know.
	UDreamCityTrafficComponent* Traffic = FindTraffic();
	const FDreamCityVehicleSim* Vehicles = Traffic && Traffic->GetSim() && &Traffic->GetSim()->GetGraph() == Lanes.Get() ? Traffic->GetSim() : nullptr;

	for (FAdded& Mover : Added)
	{
		if (const AActor* Actor = Mover.Actor.Get())
		{
			const FVector Here = Actor->GetActorLocation();
			Mover.Velocity = Mover.bSeen && DeltaTime > 0.0f ? (Here - Mover.Last) / DeltaTime : FVector::ZeroVector;
			// Put somewhere, not moved there: it goes nowhere.
			if (Mover.Velocity.Size() > Teleported)
			{
				Mover.Velocity = FVector::ZeroVector;
			}
			Mover.Last = Here;
			Mover.bSeen = true;
		}
	}
	Added.RemoveAll([](const FAdded& Mover) { return !Mover.Actor.IsValid(); });

	// On the city's clock: as it runs faster or slower than the world, or stands.
	for (int32 Steps = Clock.Advance(Agents ? Agents->CityDelta(DeltaTime) : DeltaTime); Steps > 0; --Steps)
	{
		Sim->Step(Clock.Step, Viewers, Vehicles);
	}
	if (bActors)
	{
		UpdateTiers(Viewers);
		Tend(Viewers, Clock.Alpha(), DeltaTime);
	}
	if (Vehicles)
	{
		Traffic->SetOtherObstacles(GatherObstacles());
	}
	Draw(Clock.Alpha());
}

TArray<APawn*> UDreamCityCrowdComponent::PlayerPawns() const
{
	TArray<APawn*> Pawns;
	if (const UWorld* World = GetWorld())
	{
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			const APlayerController* Controller = It->Get();
			if (Controller && Controller->IsLocalController() && Controller->GetPawn())
			{
				Pawns.Add(Controller->GetPawn());
			}
		}
	}
	return Pawns;
}

TArray<FDreamCityMover> UDreamCityCrowdComponent::GatherMovers() const
{
	TArray<FDreamCityMover> Movers;
	if (const UDreamCityTrafficComponent* Traffic = FindTraffic())
	{
		Traffic->GetMovers(Movers);
	}
	const auto Known = [&Movers](const AActor* Actor) { return Movers.ContainsByPredicate([Actor](const FDreamCityMover& Mover) { return Mover.Actor.Get() == Actor; }); };
	for (APawn* Pawn : PlayerPawns())
	{
		if (Known(Pawn))
		{
			continue;
		}
		const FBox Extent = Pawn->GetComponentsBoundingBox();
		if (!Extent.IsValid)
		{
			continue;
		}
		FDreamCityMover& Mover = Movers.AddDefaulted_GetRef();
		Mover.Actor = Pawn;
		Mover.Ground = FTransform(FRotator(0.0, Pawn->GetActorRotation().Yaw, 0.0), FVector(Extent.GetCenter().X, Extent.GetCenter().Y, Extent.Min.Z));
		Mover.HalfSize = Extent.GetExtent();
		Mover.Velocity = Pawn->GetVelocity();
	}
	for (const FAdded& Extra : Added)
	{
		AActor* Actor = Extra.Actor.Get();
		if (!Actor || Known(Actor))
		{
			continue;
		}
		FDreamCityMover& Mover = Movers.AddDefaulted_GetRef();
		Mover.Actor = Actor;
		Mover.Ground = FTransform(FRotator(0.0, Actor->GetActorRotation().Yaw, 0.0), Actor->GetActorLocation() - FVector(0.0, 0.0, Extra.HalfSize.Z));
		Mover.HalfSize = Extra.HalfSize;
		Mover.Velocity = Extra.Velocity;
	}
	return Movers;
}

TArray<FDreamCityObstacle> UDreamCityCrowdComponent::GatherObstacles() const
{
	using namespace DreamCityCrowdComponentPrivate;
	TArray<FDreamCityObstacle> Obstacles;
	Sim->GatherObstacles(Obstacles);
	if (!Lanes)
	{
		return Obstacles;
	}
	// People off the walkways -- knocked down, running, walking back -- in a lane: the traffic stops for them.
	for (const FNear& Person : Near)
	{
		IDreamCityCrowdPerson* AsCrowd = AsPerson(Person.Actor.Get());
		if (!AsCrowd || Person.State == ENearState::Walking)
		{
			continue;
		}
		const FDreamCityTrackPoint Found = Lanes->FindNearest(AsCrowd->GetCrowdFeet().GetLocation(), InALane, /*bLanesOnly*/ false);
		if (Found.IsValid())
		{
			FDreamCityObstacle& Obstacle = Obstacles.AddDefaulted_GetRef();
			Obstacle.Track = Found.Track;
			Obstacle.Distance = Found.Distance + 60.0;
			Obstacle.Length = 120.0;
		}
	}
	return Obstacles;
}

AActor* UDreamCityCrowdComponent::Acquire(const int32 Kind)
{
	using namespace DreamCityCrowdComponentPrivate;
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
	IDreamCityCrowdPerson* Person = AsPerson(Actor);
	if (!Person)
	{
		if (Actor)
		{
			Actor->Destroy();
		}
		return nullptr;
	}
	Person->SetCrowdLook(KindMeshes[Kind], MeshPlacements[Kind]);
	MadeActors.Add(Actor);
	return Actor;
}

void UDreamCityCrowdComponent::Store(AActor* Actor, const int32 Kind)
{
	if (IDreamCityCrowdPerson* Person = DreamCityCrowdComponentPrivate::AsPerson(Actor))
	{
		Person->SetCrowdMode(EDreamCityPersonMode::Stored);
		Pool[Kind].Add(Actor);
	}
}

void UDreamCityCrowdComponent::UpdateTiers(const TConstArrayView<FDreamCityViewer> Viewers)
{
	using namespace DreamCityCrowdComponentPrivate;
	const TDreamCityAgentPool<FDreamCityPerson>& Crowd = Sim->GetPeople();
	if (Near.Num() < Crowd.Slots())
	{
		Near.SetNum(Crowd.Slots());
	}
	// Actors whose person went, or whose slot another took, are put away.
	for (int32 Slot = 0; Slot < Near.Num(); ++Slot)
	{
		FNear& Person = Near[Slot];
		if (Person.Actor.IsValid() && (!Crowd.IsAlive(Slot) || Crowd[Slot].Number != Person.Number))
		{
			Store(Person.Actor.Get(), Person.Kind);
			Person = FNear();
		}
	}

	TArray<double> Distances;
	TArray<uint8> Forced;
	TArray<uint8> Tiers;
	Distances.Init(TNumericLimits<double>::Max(), Crowd.Slots());
	Forced.Init(0, Crowd.Slots());
	Tiers.Init(0, Crowd.Slots());
	Crowd.ForEach([&](const int32 Slot, const FDreamCityPerson& Person)
	{
		const FNear& Actor = Near[Slot];
		const IDreamCityCrowdPerson* AsCrowd = AsPerson(Actor.Actor.Get());
		const FVector Where = Person.bExternal && AsCrowd ? AsCrowd->GetCrowdFeet().GetLocation() : Sim->TransformOf(Slot, 1.0).GetLocation();
		Distances[Slot] = DreamCity::Agents::NearestViewer(Where, Viewers);
		Tiers[Slot] = Actor.Actor.IsValid() ? 1 : 0;
		// Off the walkways, it stays an actor until it is back on them.
		Forced[Slot] = Actor.Actor.IsValid() && Actor.State != ENearState::Walking ? 1 : 0;
	});
	const TArray<FDreamCityTierRule> Rules = { { ActorRadius, ActorRadius * 1.15, MaxActors } };
	DreamCity::Agents::AssignTiers(Distances, Rules, Forced, Tiers);

	Crowd.ForEach([&](const int32 Slot, const FDreamCityPerson& Person)
	{
		FNear& Entry = Near[Slot];
		AActor* Actor = Entry.Actor.Get();
		if (Tiers[Slot] == 0)
		{
			if (Actor)
			{
				Store(Actor, Entry.Kind);
				Entry = FNear();
			}
			// Told from outside by an actor no longer there: the crowd's again.
			if (Person.bExternal)
			{
				Sim->SetExternal(Crowd.HandleOf(Slot), false);
			}
			return;
		}
		if (Actor)
		{
			return;
		}
		Actor = Acquire(Person.Kind);
		IDreamCityCrowdPerson* AsCrowd = AsPerson(Actor);
		if (!AsCrowd)
		{
			return;
		}
		Entry.Actor = Actor;
		Entry.Number = Person.Number;
		Entry.Kind = Person.Kind;
		Entry.State = ENearState::Walking;
		AsCrowd->SetCrowdMode(EDreamCityPersonMode::Walking);
		AsCrowd->SetCrowdWalk(Sim->TransformOf(Slot, 1.0), float(Person.Speed), Person.bWaiting);
	});
}

void UDreamCityCrowdComponent::Tend(const TConstArrayView<FDreamCityViewer> Viewers, const double Alpha, const float DeltaTime)
{
	using namespace DreamCityCrowdComponentPrivate;
	const TArray<FDreamCityMover> Movers = GatherMovers();
	const TDreamCityAgentPool<FDreamCityPerson>& Crowd = Sim->GetPeople();
	const FDreamCityWalkGraph& Walks = Sim->GetWalks();
	TArray<int32> Gone;
	for (int32 Slot = 0; Slot < Near.Num(); ++Slot)
	{
		FNear& Entry = Near[Slot];
		AActor* Actor = Entry.Actor.Get();
		IDreamCityCrowdPerson* AsCrowd = AsPerson(Actor);
		if (!AsCrowd || !Crowd.IsAlive(Slot))
		{
			continue;
		}
		const FDreamCityPerson& Person = Crowd[Slot];
		const FDreamCityAgentHandle Handle = Crowd.HandleOf(Slot);
		const double Radius = Sim->GetKinds()[Person.Kind].Radius;
		const FTransform Feet = AsCrowd->GetCrowdFeet();
		const FVector Here = Feet.GetLocation();
		Entry.Untouchable -= DeltaTime;

		// How fast they go, as they go now.
		FVector Going = FVector::ZeroVector;
		if (Entry.State == ENearState::Walking)
		{
			Going = Sim->TransformOf(Slot, 1.0).GetUnitAxis(EAxis::X) * Person.Speed;
		}
		else if (Entry.State == ENearState::Dodging)
		{
			Going = Entry.Away * DodgeSpeed;
		}

		// Hit by what moves: by how fast it came at them, what they did not walk into themselves.
		if (Entry.State != ENearState::Reacting && Entry.Untouchable <= 0.0)
		{
			for (const FDreamCityMover& Mover : Movers)
			{
				if (Mover.Actor.Get() == Actor)
				{
					continue;
				}
				const FVector Local = Mover.Ground.InverseTransformPosition(Here);
				const double OutX = FMath::Max(FMath::Abs(Local.X) - Mover.HalfSize.X, 0.0);
				const double OutY = FMath::Max(FMath::Abs(Local.Y) - Mover.HalfSize.Y, 0.0);
				if (FMath::Sqrt(OutX * OutX + OutY * OutY) > Radius + Touch || FMath::Abs(Local.Z) > TouchHeight + Mover.HalfSize.Z)
				{
					continue;
				}
				const FVector Towards = Flat(Here - Mover.Ground.GetLocation()).GetSafeNormal(UE_DOUBLE_SMALL_NUMBER, Mover.Ground.GetUnitAxis(EAxis::X));
				const double Speed = FMath::Max(FVector::DotProduct(Flat(Mover.Velocity - Going), Towards), 0.0);
				if (Speed < StaggerSpeed)
				{
					continue;
				}
				FDreamCityHitChoice Choice;
				Choice.Person = &Person;
				Choice.PersonActor = Actor;
				Choice.By = Mover.Actor.Get();
				Choice.Speed = Speed;
				Choice.Hit = Speed < KnockDownSpeed ? EDreamCityHit::Stagger : Speed < ThrowSpeed ? EDreamCityHit::KnockDown : EDreamCityHit::Thrown;
				// Someone on foot only ever knocks into them.
				if (Cast<ACharacter>(Mover.Actor.Get()))
				{
					Choice.Hit = EDreamCityHit::Stagger;
				}
				const TOptional<EDreamCityHit> Taken = Sim->GetPolicy().TakeHit(Choice);
				if (!Taken)
				{
					continue;
				}
				const EDreamCityHit Hit = *Taken;
				AsCrowd->SetCrowdMode(EDreamCityPersonMode::Reacting);
				AsCrowd->ReactToHit(Hit, Mover.Velocity);
				Tell(Hit == EDreamCityHit::Stagger ? DreamCity::Tags::PersonHitStagger : Hit == EDreamCityHit::KnockDown ? DreamCity::Tags::PersonHitKnockDown
					: DreamCity::Tags::PersonHitThrown, Actor, Mover.Actor.Get(), Speed);
				Sim->SetExternal(Handle, true);
				Entry.State = ENearState::Reacting;
				Entry.Untouchable = HitAgainAfter;
				break;
			}
		}

		// Out of the way of what is coming at them.
		if (Entry.State == ENearState::Walking || Entry.State == ENearState::Returning)
		{
			for (const FDreamCityMover& Mover : Movers)
			{
				const FVector Velocity = Flat(Mover.Velocity);
				if (Mover.Actor.Get() == Actor || Velocity.Size() < DodgeFromSpeed || Cast<ACharacter>(Mover.Actor.Get()))
				{
					continue;
				}
				// When it passes nearest them, and how near.
				const FVector From = Flat(Here - Mover.Ground.GetLocation());
				const double When = FVector::DotProduct(From, Velocity) / Velocity.SizeSquared();
				const FVector Passes = From - Velocity * When;
				if (When <= 0.0 || When > DodgeTime || Passes.Size() > Mover.HalfSize.Y + Radius + DodgeClearance)
				{
					continue;
				}
				// Away from its path, on the side of it they are on.
				const FVector Across = FVector(-Velocity.Y, Velocity.X, 0.0).GetSafeNormal();
				FDreamCityDodgeChoice Choice;
				Choice.Person = &Person;
				Choice.PersonActor = Actor;
				Choice.From = Mover.Actor.Get();
				Choice.When = When;
				Choice.Away = FVector::DotProduct(Passes, Across) >= 0.0 ? Across : -Across;
				if (!Sim->GetPolicy().Dodge(Choice))
				{
					continue;
				}
				Entry.Away = Choice.Away;
				Tell(DreamCity::Tags::PersonDodged, Actor, Mover.Actor.Get(), Velocity.Size());
				Entry.Left = DodgeFor;
				Entry.State = ENearState::Dodging;
				Sim->SetExternal(Handle, true);
				break;
			}
		}

		switch (Entry.State)
		{
		case ENearState::Walking:
			AsCrowd->SetCrowdWalk(Sim->TransformOf(Slot, Alpha), float(Person.Speed), Person.bWaiting);
			break;

		case ENearState::Dodging:
			AsCrowd->SetCrowdWalk(FTransform(Entry.Away.Rotation(), Here + Entry.Away * DodgeSpeed * DeltaTime), DodgeSpeed, false);
			Entry.Left -= DeltaTime;
			if (Entry.Left <= 0.0)
			{
				Entry.State = ENearState::Returning;
			}
			break;

		case ENearState::Reacting:
			if (!AsCrowd->IsReacting())
			{
				AsCrowd->SetCrowdMode(EDreamCityPersonMode::Walking);
				Entry.State = ENearState::Returning;
			}
			break;

		case ENearState::Returning:
		{
			// Back to the nearest walkway, to the side of it they come from, as far as there is room.
			const FDreamCityWalkPoint Found = Walks.FindNearest(Here, FindWayWithin);
			if (!Found.IsValid())
			{
				// Nowhere near a walkway: they go once nobody sees them.
				if (!DreamCity::Agents::IsSeen(Here, Radius, Viewers, ViewDistance) && DreamCity::Agents::NearestViewer(Here, Viewers) > ActorRadius * 1.2)
				{
					Gone.Add(Slot);
				}
				break;
			}
			const FDreamCityWalkEdge& Edge = Walks.GetEdges()[Found.Edge];
			FVector Along;
			Walks.PointAt(Found.Edge, Found.Distance, &Along);
			const FVector Right = FVector(-Along.Y, Along.X, 0.0).GetSafeNormal();
			FDreamCityPersonPlace Place;
			Place.Edge = Found.Edge;
			Place.Distance = Found.Distance;
			Place.bForward = FVector::DotProduct(Feet.GetUnitAxis(EAxis::X), Along) >= 0.0;
			const double Room = FMath::Max(Edge.Width * 0.5 - Radius - 10.0, 0.0);
			Place.Side = FMath::Clamp(FVector::DotProduct(Here - Found.Location, Right), -Room, Room);
			const FVector Target = Sim->LocationOf(Place);
			const FVector ToTarget = Target - Here;
			if (ToTarget.Size2D() <= BackOnTheWay)
			{
				Sim->SetPlace(Handle, Place, WalkSpeed * 0.5);
				Sim->SetExternal(Handle, false);
				Entry.State = ENearState::Walking;
				break;
			}
			const FVector Step = ToTarget.GetSafeNormal2D() * FMath::Min(double(WalkSpeed) * DeltaTime, ToTarget.Size2D());
			const FVector To = Here + Step + FVector(0.0, 0.0, ToTarget.Z * FMath::Min(Step.Size() / FMath::Max(ToTarget.Size2D(), 1.0), 1.0));
			AsCrowd->SetCrowdWalk(FTransform(ToTarget.GetSafeNormal2D().Rotation(), To), WalkSpeed, false);
			break;
		}
		}
	}
	for (const int32 Slot : Gone)
	{
		Store(Near[Slot].Actor.Get(), Near[Slot].Kind);
		Near[Slot] = FNear();
		Sim->Remove(Crowd.HandleOf(Slot));
	}
}

void UDreamCityCrowdComponent::Draw(const double Alpha)
{
	using namespace DreamCityCrowdComponentPrivate;
	const TDreamCityAgentPool<FDreamCityPerson>& Crowd = Sim->GetPeople();
	if (Drawn.Num() < Crowd.Slots())
	{
		Drawn.SetNum(Crowd.Slots());
	}
	// An instance drawing a person who went, or whose slot another took, or who is an actor, is hidden and kept for the next.
	for (int32 Slot = 0; Slot < Drawn.Num(); ++Slot)
	{
		FDrawn& Instance = Drawn[Slot];
		const bool bActor = Near.IsValidIndex(Slot) && Near[Slot].Actor.IsValid();
		if (Instance.Instance != INDEX_NONE && (!Crowd.IsAlive(Slot) || Crowd[Slot].Number != Instance.Number || bActor))
		{
			Placed[Instance.Kind][Instance.Instance] = Hidden;
			Spare[Instance.Kind].Add(Instance.Instance);
			Instance = FDrawn();
		}
	}
	Crowd.ForEach([&](const int32 Slot, const FDreamCityPerson& Person)
	{
		if ((Near.IsValidIndex(Slot) && Near[Slot].Actor.IsValid()) || Person.bExternal)
		{
			return;
		}
		FDrawn& Instance = Drawn[Slot];
		if (Instance.Instance == INDEX_NONE)
		{
			Instance.Number = Person.Number;
			Instance.Kind = Person.Kind;
			if (Spare[Person.Kind].IsEmpty())
			{
				Instance.Instance = Placed[Person.Kind].Add(Hidden);
				PlacedData[Person.Kind].AddZeroed(2);
			}
			else
			{
				Instance.Instance = Spare[Person.Kind].Pop(EAllowShrinking::No);
			}
		}
		Placed[Instance.Kind][Instance.Instance] = MeshPlacements[Instance.Kind] * Sim->TransformOf(Slot, Alpha);
		PlacedData[Instance.Kind][Instance.Instance * 2] = float(FMath::Fmod(Person.Walked, WalkedWraps));
		PlacedData[Instance.Kind][Instance.Instance * 2 + 1] = float(Person.Speed);
	});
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
		if (!Placed[Kind].IsEmpty())
		{
			Mesh->BatchUpdateInstancesTransforms(0, Placed[Kind], /*bWorldSpace*/ true, /*bMarkRenderStateDirty*/ false, /*bTeleport*/ false);
			Mesh->SetCustomData(0, Placed[Kind].Num() - 1, PlacedData[Kind], /*bMarkRenderStateDirty*/ true);
		}
	}
}

void UDreamCityCrowdComponent::OnRegister()
{
	Super::OnRegister();
	if (UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this))
	{
		Agents->AddAgents(this);
	}
}

void UDreamCityCrowdComponent::OnUnregister()
{
	if (UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this))
	{
		Agents->RemoveAgents(this);
	}
	Discard();
	Super::OnUnregister();
}

void UDreamCityCrowdComponent::Tell(const FGameplayTag& Tag, AActor* Actor, AActor* Other, const double Speed) const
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

#if WITH_EDITOR
void UDreamCityCrowdComponent::PostEditChangeProperty(FPropertyChangedEvent& Event)
{
	Super::PostEditChangeProperty(Event);
	// What only changes how the people there walk and come and go, or what is near the players, is taken on at once, in a
	// game too; anything else makes the crowd again, as it now says, on the next tick.
	static const TSet<FName> AtOnce = {
		GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, MaxPeople), GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, Density),
		GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, SpawnRadius), GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, MinSpawnDistance),
		GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, DespawnRadius), GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, ViewDistance),
		GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, SpawnsPerStep), GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, StuckTime),
		GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, WalkSpeed), GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, SpeedSpread),
		GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, Acceleration), GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, Deceleration),
		GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, LookAhead), GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, Gap),
		GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, SideSpeed), GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, AlongWeight),
		GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, CornerWeight), GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, CrossingWeight),
		GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, CrossingMargin), GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, CrossingHurry),
		GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, bActors), GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, ActorRadius),
		GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, MaxActors), GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, StaggerSpeed),
		GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, KnockDownSpeed), GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, ThrowSpeed),
		GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, DodgeTime), GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, DodgeSpeed),
		GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, DodgeFromSpeed), GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, DodgeClearance),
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
