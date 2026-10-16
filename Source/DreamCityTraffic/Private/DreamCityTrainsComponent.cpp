// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityTrainsComponent.h"

#include "DreamCityAgentsSubsystem.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityRandom.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"

namespace DreamCityTrainsComponentPrivate
{
	/** What a car is drawn with when none is named: the engine's cube, made a railcar. */
	const TCHAR* const BoxMesh = TEXT("/Engine/BasicShapes/Cube.Cube");
	const FVector BoxSize(1800.0, 290.0, 360.0);

	/** Where an instance drawing nothing waits: far below, too small to see. */
	const FTransform Hidden(FQuat::Identity, FVector(0.0, 0.0, -1.0e7), FVector(0.001));
}

ADreamCityTrainCar::ADreamCityTrainCar()
{
	PrimaryActorTick.bCanEverTick = false;
	Look = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Look"));
	Look->SetMobility(EComponentMobility::Movable);
	Look->SetCollisionProfileName(UCollisionProfile::BlockAllDynamic_ProfileName);
	Look->SetCanEverAffectNavigation(false);
	RootComponent = Look;
}

UDreamCityTrainsComponent::UDreamCityTrainsComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	bTickInEditor = false;
}

UDreamCityData* UDreamCityTrainsComponent::SourceCity() const
{
	if (City)
	{
		return City;
	}
	const ADreamCityActor* Owner = Cast<ADreamCityActor>(GetOwner());
	return Owner ? Owner->City.Get() : nullptr;
}

int32 UDreamCityTrainsComponent::NumTrains() const
{
	int32 Count = 0;
	for (const FDreamCityTrainLine& Line : Lines)
	{
		Count += Line.NumTrains();
	}
	return Count;
}

int32 UDreamCityTrainsComponent::NumCarActors() const
{
	return Actors.Num();
}

void UDreamCityTrainsComponent::SetTime(const double InTime)
{
	Time = InTime;
}

void UDreamCityTrainsComponent::SetViewers(TArray<FDreamCityViewer> InViewers)
{
	GivenViewers = MoveTemp(InViewers);
}

void UDreamCityTrainsComponent::ClearViewers()
{
	GivenViewers.Reset();
}

void UDreamCityTrainsComponent::Discard()
{
	for (ADreamCityTrainCar* Made : MadeActors)
	{
		if (IsValid(Made))
		{
			Made->Destroy();
		}
	}
	MadeActors.Reset();
	Actors.Reset();
	Pool.Reset();
	if (IsValid(Mesh))
	{
		Mesh->DestroyComponent();
	}
	Mesh = nullptr;
	CarLook = nullptr;
	// The behaviours end first: their trains are still there as they do.
	Brains.End();
	Standing.Reset();
	Lines.Reset();
	Time = 0.0;
	PreparedCity.Reset();
	PreparedRevision = INDEX_NONE;
	StoodAt.Reset();
}

bool UDreamCityTrainsComponent::Prepare()
{
	using namespace DreamCityTrainsComponentPrivate;
	Discard();
	UDreamCityData* Data = SourceCity();
	if (!Data || Data->Transit.Lines.IsEmpty())
	{
		return false;
	}
	// The car: its length its mesh's, its wheels on the bottom of its bounds; a box when none is named.
	double CarLength = BoxSize.X;
	if (CarMesh)
	{
		const FBox Box = CarMesh->GetBoundingBox();
		CarLook = CarMesh;
		CarLength = FMath::Max(Box.GetSize().X, 100.0);
		CarPlacement = FTransform(FQuat::Identity, FVector(-Box.GetCenter().X, -Box.GetCenter().Y, -Box.Min.Z));
	}
	else
	{
		CarLook = LoadObject<UStaticMesh>(nullptr, BoxMesh);
		if (!CarLook)
		{
			return false;
		}
		// The cube is a metre each way about its middle.
		CarPlacement = FTransform(FQuat::Identity, FVector(0.0, 0.0, BoxSize.Z * 0.5), BoxSize / 100.0);
	}
	FDreamCityTrainSettings Settings;
	Settings.Acceleration = Acceleration;
	Settings.Braking = Braking;
	Settings.Dwell = Dwell;
	Settings.Headway = Headway;
	Settings.Cars = Cars;
	Settings.CarLength = CarLength;
	Settings.CarGap = CarGap;
	const uint64 Root = DreamCity::SeedFor(Data->SeedRoot, *FString::Printf(TEXT("trains/%d"), Seed));
	for (int32 Line = 0; Line < Data->Transit.Lines.Num(); ++Line)
	{
		Lines.Emplace(Data->Transit, Line, Settings, Root);
	}

	Mesh = NewObject<UInstancedStaticMeshComponent>(GetOwner() ? static_cast<UObject*>(GetOwner()) : this, NAME_None, RF_Transient);
	Mesh->SetupAttachment(this);
	// The lines are in the world's coordinates, wherever the component is.
	Mesh->SetAbsolute(true, true, true);
	Mesh->SetWorldTransform(FTransform::Identity);
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetStaticMesh(CarLook);
	Mesh->RegisterComponent();
	PreparedCity = Data;
	PreparedRevision = Data->Revision;
	// On the city's clock: where the timetable has the trains is where they are in its round.
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this);
	if (Agents)
	{
		Time = Agents->GetTime();
		PreparedRound = Agents->GetRound();
	}
	if (HasBehaviours())
	{
		Brains.Begin(*this, EDreamCityAgentKind::Train, Data, Agents, Root);
	}
	return true;
}

void UDreamCityTrainsComponent::TickComponent(const float DeltaTime, const ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this);
	const UDreamCityData* Data = SourceCity();
	bool bTeleport = false;
	double Moved = 0.0;
	// A new round makes the trains afresh, as at the start.
	if (Lines.IsEmpty() || PreparedCity.Get() != Data || (Data && Data->Revision != PreparedRevision) || (Agents && Agents->GetRound() != PreparedRound))
	{
		if (!Prepare())
		{
			return;
		}
		bTeleport = true;
	}
	else
	{
		Moved = Agents ? Agents->CityDelta(DeltaTime) : FMath::Max(DeltaTime, 0.0f);
		Time += Moved;
	}
	const UWorld* World = GetWorld();
	const TArray<FDreamCityViewer> Viewers = GivenViewers ? *GivenViewers : Agents ? Agents->GetViewers() : World ? DreamCity::Agents::ViewersOf(*World) : TArray<FDreamCityViewer>();
	Place(Viewers, bTeleport);
	TellStations();
	Think(Viewers, Moved);
}

void UDreamCityTrainsComponent::Place(const TConstArrayView<FDreamCityViewer> Viewers, const bool bTeleport)
{
	using namespace DreamCityTrainsComponentPrivate;
	TArray<FTransform> Placed;
	TArray<TPair<double, int32>> Near;
	for (const FDreamCityTrainLine& Line : Lines)
	{
		for (int32 Train = 0; Train < Line.NumTrains(); ++Train)
		{
			for (int32 Car = 0; Car < Line.GetSettings().Cars; ++Car)
			{
				const FTransform Where = Line.CarAt(Train, Car, Time);
				const double Distance = DreamCity::Agents::NearestViewer(Where.GetLocation(), Viewers);
				const int32 Number = Placed.Add(CarPlacement * Where);
				const bool bHas = Actors.Contains(Number);
				if (bActors && (Distance < ActorRadius || (bHas && Distance < ActorRadius * 1.15)))
				{
					Near.Emplace(Distance, Number);
				}
			}
		}
	}
	// The nearest cars are actors, within their budget; those gone out of reach are put away.
	Near.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key != B.Key ? A.Key < B.Key : A.Value < B.Value; });
	if (Near.Num() > MaxActors)
	{
		Near.SetNum(FMath::Max(MaxActors, 0));
	}
	TSet<int32> Wanted;
	for (const TPair<double, int32>& Car : Near)
	{
		Wanted.Add(Car.Value);
	}
	for (auto It = Actors.CreateIterator(); It; ++It)
	{
		if (!Wanted.Contains(It.Key()))
		{
			if (ADreamCityTrainCar* Actor = It.Value().Get())
			{
				Actor->SetActorHiddenInGame(true);
				Actor->SetActorEnableCollision(false);
				Pool.Add(Actor);
			}
			It.RemoveCurrent();
		}
	}
	UWorld* World = GetWorld();
	for (const int32 Number : Wanted)
	{
		ADreamCityTrainCar* Actor = Actors.FindRef(Number).Get();
		const bool bNew = !Actor;
		while (!Actor && !Pool.IsEmpty())
		{
			Actor = Pool.Pop(EAllowShrinking::No).Get();
		}
		if (!Actor && World)
		{
			FActorSpawnParameters Parameters;
			Parameters.Owner = GetOwner();
			Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Parameters.ObjectFlags |= RF_Transient;
			Actor = World->SpawnActor<ADreamCityTrainCar>(ADreamCityTrainCar::StaticClass(), Placed[Number], Parameters);
			if (Actor)
			{
				Actor->Look->SetStaticMesh(CarLook);
				MadeActors.Add(Actor);
			}
		}
		if (!Actor)
		{
			continue;
		}
		if (bNew)
		{
			Actor->SetActorHiddenInGame(false);
			Actor->SetActorEnableCollision(true);
		}
		// Moved, not put, but where it first comes: what it meets on the way it pushes.
		Actor->SetActorTransform(Placed[Number], false, nullptr, bNew || bTeleport ? ETeleportType::TeleportPhysics : ETeleportType::None);
		Actors.Add(Number, Actor);
		Placed[Number] = Hidden;
	}
	if (!IsValid(Mesh))
	{
		return;
	}
	while (Mesh->GetInstanceCount() < Placed.Num())
	{
		Mesh->AddInstance(Hidden, /*bWorldSpace*/ true);
	}
	while (Mesh->GetInstanceCount() > Placed.Num())
	{
		Mesh->RemoveInstance(Mesh->GetInstanceCount() - 1);
	}
	if (!Placed.IsEmpty())
	{
		Mesh->BatchUpdateInstancesTransforms(0, Placed, /*bWorldSpace*/ true, /*bMarkRenderStateDirty*/ true, /*bTeleport*/ bTeleport);
	}
}

void UDreamCityTrainsComponent::TellStations()
{
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this);
	const bool bFirst = StoodAt.IsEmpty();
	int32 Number = 0;
	for (int32 LineIndex = 0; LineIndex < Lines.Num(); ++LineIndex)
	{
		const FDreamCityTrainLine& Line = Lines[LineIndex];
		for (int32 Train = 0; Train < Line.NumTrains(); ++Train, ++Number)
		{
			const int32 Station = Line.PlaceOf(Train, Time).Station;
			if (!StoodAt.IsValidIndex(Number))
			{
				StoodAt.Add(Station);
				continue;
			}
			const int32 Was = StoodAt[Number];
			StoodAt[Number] = Station;
			FDreamCityBrain* Brain = Brains.Find(Number);
			if (bFirst || Was == Station || (!Agents && !Brain))
			{
				continue;
			}
			FDreamCityAgentEvent Event;
			Event.Location = Line.CarAt(Train, 0, Time).GetLocation();
			Event.Line = LineIndex;
			Event.Train = Train;
			const auto Tell = [&](const FGameplayTag& Tag, const int32 At)
			{
				Event.Tag = Tag;
				Event.Station = At;
				if (Agents)
				{
					Agents->Tell(Event);
				}
				if (Brain)
				{
					Brains.Send(*Brain, Tag, FConstStructView::Make(Event));
				}
			};
			if (Was != INDEX_NONE)
			{
				Tell(DreamCity::Tags::TrainDeparted, Was);
			}
			if (Station != INDEX_NONE)
			{
				Tell(DreamCity::Tags::TrainArrived, Station);
			}
		}
	}
}

void UDreamCityTrainsComponent::OnRegister()
{
	Super::OnRegister();
	if (UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this))
	{
		Agents->AddAgents(this);
	}
}

void UDreamCityTrainsComponent::OnUnregister()
{
	if (UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this))
	{
		Agents->RemoveAgents(this);
	}
	Discard();
	Super::OnUnregister();
}

bool UDreamCityTrainsComponent::HasBehaviours() const
{
	return Behaviour.IsValid() || LineBehaviours.ContainsByPredicate([](const FDreamCityLineBehaviour& Each) { return Each.Behaviour.IsValid(); });
}

const FStateTreeReference* UDreamCityTrainsComponent::BehaviourOf(const int32 Line) const
{
	const FName Name = Lines.IsValidIndex(Line) ? Lines[Line].GetLine().Name : NAME_None;
	const FDreamCityLineBehaviour* Own = LineBehaviours.FindByPredicate([Name](const FDreamCityLineBehaviour& Each) { return Each.Line == Name && Each.Behaviour.IsValid(); });
	return Own ? &Own->Behaviour : Behaviour.IsValid() ? &Behaviour : nullptr;
}

bool UDreamCityTrainsComponent::PlaceOfTrain(const int32 Number, FDreamCityTrainPlace& OutPlace, int32& OutLine, int32& OutTrain) const
{
	int32 First = 0;
	for (int32 LineIndex = 0; LineIndex < Lines.Num(); ++LineIndex)
	{
		const int32 Trains = Lines[LineIndex].NumTrains();
		if (Number >= First && Number < First + Trains)
		{
			OutLine = LineIndex;
			OutTrain = Number - First;
			OutPlace = Lines[LineIndex].PlaceOf(OutTrain, Time);
			return true;
		}
		First += Trains;
	}
	return false;
}

void UDreamCityTrainsComponent::Think(const TConstArrayView<FDreamCityViewer> Viewers, const double DeltaTime)
{
	if (Brains.Num() == 0 && !HasBehaviours())
	{
		return;
	}
	Brains.SetViewers(Viewers);
	int32 Number = 0;
	for (int32 LineIndex = 0; LineIndex < Lines.Num(); ++LineIndex)
	{
		const FDreamCityTrainLine& Line = Lines[LineIndex];
		const FStateTreeReference* Of = BehaviourOf(LineIndex);
		const int32 CarsOf = FMath::Max(Line.GetSettings().Cars, 1);
		for (int32 Train = 0; Train < Line.NumTrains(); ++Train, ++Number)
		{
			const FDreamCityTrainPlace Place = Line.PlaceOf(Train, Time);
			if (Standing.Num() <= Number)
			{
				Standing.SetNumZeroed(Number + 1);
			}
			Standing[Number] = Place.Station != INDEX_NONE ? Standing[Number] + DeltaTime : 0.0;
			if (!Of)
			{
				continue;
			}
			// Near the players while any of its cars is an actor; the first of them is its actor.
			AActor* Actor = nullptr;
			for (int32 Car = 0; Car < CarsOf && !Actor; ++Car)
			{
				Actor = Actors.FindRef(Number * CarsOf + Car).Get();
			}
			const FTransform Front = Line.CarAt(Train, 0, Time);
			FDreamCityAgent Agent;
			Agent.Number = Number;
			Agent.Type = LineIndex;
			Agent.Location = Front.GetLocation();
			Agent.Forward = Front.GetUnitAxis(EAxis::X);
			Agent.Speed = float(Place.Speed);
			Agent.Tier = Actor ? EDreamCityTier::Near : EDreamCityTier::Far;
			Agent.Standing = float(Standing[Number]);
			FDreamCityBrain* Brain = Brains.Find(Number);
			if (!Brain)
			{
				Brain = Brains.Start(Agent, Actor, *Of, Time);
				if (!Brain)
				{
					continue;
				}
			}
			Brain->Agent.Location = Agent.Location;
			Brain->Agent.Forward = Agent.Forward;
			Brain->Agent.Speed = Agent.Speed;
			Brain->Agent.Tier = Agent.Tier;
			Brain->Agent.Standing = Agent.Standing;
			Brain->Actor = Actor;
			// Far off at its rate, each train at a moment of its own in the second.
			const double Phase = FarThinkRate > 0.0f ? double(Number % 16) / 16.0 / FarThinkRate : 0.0;
			const bool bTurn = Agent.Tier != EDreamCityTier::Far || Brain->bWoken
				|| (FarThinkRate > 0.0f && FMath::FloorToInt64((Time + Phase) * FarThinkRate) != FMath::FloorToInt64((Brain->Thought + Phase) * FarThinkRate));
			if (bTurn)
			{
				Brains.Think(*Brain, Time);
			}
		}
	}
	Brains.Flush();
}

bool UDreamCityTrainsComponent::SendToAgent(const int32 Number, const FGameplayTag Tag, const FConstStructView Payload)
{
	FDreamCityBrain* Brain = Brains.Find(Number);
	if (!Brain)
	{
		return false;
	}
	Brains.Send(*Brain, Tag, Payload);
	return true;
}

void UDreamCityTrainsComponent::SendToAll(const FGameplayTag Tag, const FConstStructView Payload)
{
	Brains.ForEach([this, Tag, Payload](FDreamCityBrain& Brain) { Brains.Send(Brain, Tag, Payload); });
}

#if WITH_EDITOR
void UDreamCityTrainsComponent::PostEditChangeProperty(FPropertyChangedEvent& Event)
{
	Super::PostEditChangeProperty(Event);
	// Made again, as it now says, on the next tick.
	Discard();
}
#endif
