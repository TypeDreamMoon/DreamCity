// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityTrainsComponent.h"

#include "DreamCityAgentsStats.h"
#include "DreamCityAgentsSubsystem.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityRandom.h"
#include "DreamCityStationStairs.h"
#include "DreamCityTrainBehaviour.h"
#include "DreamCityTransit.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

namespace DreamCityTrainsComponentPrivate
{
	/** What the trains' own part of a save is: as it is written changes, so does this. */
	constexpr int32 MovingVersion = 1;

	/** What a car is drawn with when none is named: the engine's cube, made a railcar. */
	const TCHAR* const BoxMesh = TEXT("/Engine/BasicShapes/Cube.Cube");
	const FVector BoxSize(1800.0, 290.0, 360.0);

	/** Where an instance drawing nothing waits: far below, too small to see. */
	const FTransform Hidden(FQuat::Identity, FVector(0.0, 0.0, -1.0e7), FVector(0.001));

	/** What a crossing's gates are drawn in, and its lamps lit. */
	const TCHAR* const GateMaterial = TEXT("/DreamCity/Kits/Materials/MI_SignRed.MI_SignRed");
	const TCHAR* const GateLampMaterial = TEXT("/DreamCity/Kits/Materials/MI_NeonRed.MI_NeonRed");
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
	Runs.Reset(Lines, Time);
	RunClock.Pending = 0.0;
}

void UDreamCityTrainsComponent::SetStatic(const bool bInStatic)
{
	if (bStatic == bInStatic)
	{
		return;
	}
	bStatic = bInStatic;
	// Made again as they are next ticked, at the clock's time as it is.
	if (!Lines.IsEmpty())
	{
		ResumeAt = Time;
		Discard();
	}
}

int32 UDreamCityTrainsComponent::StationOf(const UDreamCityData& Data, const FDreamCityTrainStand& Stand)
{
	const FDreamCityTransit& Transit = Data.Transit;
	for (int32 Index = 0; Index < Transit.Stations.Num(); ++Index)
	{
		const FDreamCityStation& Station = Transit.Stations[Index];
		if (Station.Name == Stand.Station && (Stand.Line.IsNone() || (Transit.Lines.IsValidIndex(Station.Line) && Transit.Lines[Station.Line].Name == Stand.Line)))
		{
			return Index;
		}
	}
	return INDEX_NONE;
}

void UDreamCityTrainsComponent::StandStill(const UDreamCityData& Data)
{
	TArray<TArray<FDreamCityTrainPlace>> Places;
	Places.SetNum(Lines.Num());
	for (const FDreamCityTrainStand& Stand : StandAt)
	{
		const int32 Station = StationOf(Data, Stand);
		const int32 Line = Station == INDEX_NONE ? INDEX_NONE : Data.Transit.Stations[Station].Line;
		FDreamCityTrainPlace Place;
		if (!Lines.IsValidIndex(Line) || !Lines[Line].StandingPlace(Data.Transit, Station, Stand.Track, Place))
		{
			UE_LOG(LogDreamCityAgents, Warning, TEXT("DCL1018: %s stands no train at station %s%s on track %d: %s"), *GetPathName(), *Stand.Station.ToString(),
				Stand.Line.IsNone() ? TEXT("") : *FString::Printf(TEXT(" of line %s"), *Stand.Line.ToString()), Stand.Track,
				Station == INDEX_NONE ? TEXT("the city has no station so named") : TEXT("its line has no such track, or is too short for a train"));
			continue;
		}
		Places[Line].Add(Place);
	}
	for (int32 Line = 0; Line < Lines.Num(); ++Line)
	{
		Lines[Line].Stand(MoveTemp(Places[Line]));
	}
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
	if (IsValid(Gates))
	{
		Gates->DestroyComponent();
	}
	Gates = nullptr;
	if (IsValid(Lamps))
	{
		Lamps->DestroyComponent();
	}
	Lamps = nullptr;
	LampsLit.Reset();
	LampPhase = INDEX_NONE;
	BoomsUp.Reset();
	BoomsDown.Reset();
	BoomCrossings.Reset();
	CrossingsClosed.Reset();
	CarLook = nullptr;
	for (const TPair<TObjectPtr<UStaticMesh>, TObjectPtr<UInstancedStaticMeshComponent>>& Riders : RiderMeshes)
	{
		if (IsValid(Riders.Value))
		{
			Riders.Value->DestroyComponent();
		}
	}
	RiderMeshes.Reset();
	Passengers.Reset();
	// The behaviours end first: their trains are still there as they do.
	Brains.End();
	Standing.Reset();
	Runs = FDreamCityTrainRuns();
	ThinkSteps = 0;
	Lines.Reset();
	Time = 0.0;
	PreparedCity.Reset();
	WalkedPlatforms.Reset();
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
	if (bStatic)
	{
		StandStill(*Data);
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
	MakeGates(*Data);
	PreparedCity = Data;
	PreparedRevision = Data->Revision;
	// The platforms whose stairs are walked: those the walkways go along.
	TSet<FDreamCityId> Walked;
	for (const FDreamCityWalkway& Walkway : Data->Traffic.Walkways)
	{
		Walked.Add(Walkway.SubEdge);
	}
	for (int32 Station = 0; Station < Data->Transit.Stations.Num(); ++Station)
	{
		for (const int32 Side : { 1, -1 })
		{
			if (Walked.Contains(DreamCity::PlatformId(Data->Transit.Stations[Station], Side)))
			{
				WalkedPlatforms.Add({ Station, Side });
			}
		}
	}
	// On the city's clock: where the timetable has the trains is where they are in its round.
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this);
	if (Agents)
	{
		Time = Agents->GetTime();
		PreparedRound = Agents->GetRound();
	}
	// Stood still or set going again: at the clock's time as it was.
	if (ResumeAt.IsSet())
	{
		Time = *ResumeAt;
		ResumeAt.Reset();
	}
	Runs.Reset(Lines, Time);
	// Standing still, none of what a save gave back is of these trains.
	if (bStatic)
	{
		Restoring.Reset();
	}
	if (Restoring.IsSet())
	{
		for (int32 Number = 0; Number < Runs.Num() && Number < Restoring->Delays.Num() && Number < Restoring->Rates.Num(); ++Number)
		{
			Runs.SetRun(Number, Restoring->Delays[Number], Restoring->Rates[Number]);
		}
	}
	RunClock = FDreamCityFixedStep();
	RunClock.Step = 1.0 / 30.0;
	// Who went by train, going on from where they were.
	if (Restoring.IsSet() && !Restoring->Moving.IsEmpty())
	{
		FMemoryReader Ar(Restoring->Moving);
		SerializeMoving(Ar);
	}
	Restoring.Reset();
	if (HasBehaviours() && !bStatic)
	{
		Brains.Begin(*this, EDreamCityAgentKind::Train, Data, Agents, Root);
	}
	return true;
}

void UDreamCityTrainsComponent::TickComponent(const float DeltaTime, const ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	DREAMCITY_SCOPE(STAT_DreamCityTrains);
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
	// Standing still: where they stand, the nearest as actors; no step, no behaviour, nobody on them, the crossings open.
	if (bStatic)
	{
		Place(Viewers, bTeleport);
		TendGates();
		return;
	}
	// Off their timetables a fixed step at a time, as they are told; on them, where the clock says.
	for (int32 Steps = RunClock.Advance(Moved); Steps > 0; --Steps)
	{
		Runs.Step(Lines, RunClock.Step, [this](const int32 Number, const int32 Station) { return ArriveByBehaviour(Number, Station); });
		Think(Viewers, RunClock.Step);
	}
	TendPassengers();
	INC_DWORD_STAT_BY(STAT_DreamCityPassengers, Passengers.Num());
	INC_DWORD_STAT_BY(STAT_DreamCityBrains, Brains.Num());
	Place(Viewers, bTeleport);
	DrawPassengers(Viewers);
	TellStations();
	TendGates();
}

bool UDreamCityTrainsComponent::IsCrossingClosed(const int32 Index) const
{
	const UDreamCityData* Data = PreparedCity.Get();
	if (bStatic || !Data || !Data->Transit.Crossings.IsValidIndex(Index))
	{
		return false;
	}
	const FDreamCityLevelCrossing& Crossing = Data->Transit.Crossings[Index];
	if (!Lines.IsValidIndex(Crossing.Line) || !Data->Transit.Lines.IsValidIndex(Crossing.Line))
	{
		return false;
	}
	// The trains are counted over every line's, in order.
	int32 Number = 0;
	for (int32 Line = 0; Line < Crossing.Line; ++Line)
	{
		Number += Lines[Line].NumTrains();
	}
	const FDreamCityTrainLine& Trains = Lines[Crossing.Line];
	const FDreamCityRail& Rail = Data->Transit.Lines[Crossing.Line];
	for (int32 Train = 0; Train < Trains.NumTrains(); ++Train)
	{
		FDreamCityTrainPlace Place;
		int32 LineOf = INDEX_NONE;
		int32 TrainOf = INDEX_NONE;
		// As fast as its line lets it, for how far short it closes: one standing nearby will be off soon.
		if (PlaceOfTrain(Number + Train, Place, LineOf, TrainOf)
			&& DreamCity::Transit::CrossingClosed(Rail, Crossing, Place.Along, Place.Direction, Trains.GetSettings().TrainLength(), FMath::Max<double>(Place.Speed, Rail.Speed), CrossingWarning))
		{
			return true;
		}
	}
	return false;
}

void UDreamCityTrainsComponent::MakeGates(const UDreamCityData& Data)
{
	using namespace DreamCity::Transit;
	if (Data.Transit.Crossings.IsEmpty())
	{
		return;
	}
	// The post with the lamps at its top, the boom turning on it lower down.
	constexpr double PostHeight = 220.0;
	constexpr double PostWidth = 16.0;
	constexpr double BoomHeight = 110.0;
	constexpr double BoomThickness = 10.0;
	constexpr double LampHeight = 190.0;
	constexpr double LampSize = 22.0;
	constexpr double LampApart = 50.0;
	TArray<FTransform> Posts;
	for (int32 Index = 0; Index < Data.Transit.Crossings.Num(); ++Index)
	{
		const FDreamCityLevelCrossing& Crossing = Data.Transit.Crossings[Index];
		const int32 SubEdge = Data.Network.FindSubEdge(Crossing.Road);
		if (SubEdge == INDEX_NONE || !Data.Transit.Lines.IsValidIndex(Crossing.Line))
		{
			continue;
		}
		const FDreamCitySubEdge& Road = Data.Network.SubEdges[SubEdge];
		// The road's way at the crossing, and the line's.
		FVector2D RoadWay = FVector2D::UnitX();
		double Nearest = TNumericLimits<double>::Max();
		for (int32 Point = 0; Point + 1 < Road.Points.Num(); ++Point)
		{
			const FVector Closest = FMath::ClosestPointOnSegment(Crossing.Point, Road.Points[Point], Road.Points[Point + 1]);
			if (FVector::DistSquared2D(Closest, Crossing.Point) < Nearest)
			{
				Nearest = FVector::DistSquared2D(Closest, Crossing.Point);
				RoadWay = FVector2D(Road.Points[Point + 1] - Road.Points[Point]).GetSafeNormal();
			}
		}
		FVector LineWay;
		PointAt(Data.Transit.Lines[Crossing.Line], Crossing.Along, &LineWay);
		const double Sine = FMath::Max(FMath::Abs(FVector2D::CrossProduct(RoadWay, FVector2D(LineWay).GetSafeNormal())), FMath::Sin(UE_DOUBLE_PI / 8.0));
		const double Out = (CorridorHalfWidth(Data.Transit.Lines[Crossing.Line]) + 150.0) / Sine;
		const double Half = Road.Width * 0.5;
		// Either side of the line, a gate for the lanes coming up to it there, on their kerb's side.
		for (const double Side : { -1.0, 1.0 })
		{
			const FVector2D Coming = RoadWay * -Side;
			const FVector2D Right(-Coming.Y, Coming.X);
			const FVector2D Kerb = Data.bKeepRight ? Right : -Right;
			const FVector2D Foot = FVector2D(Crossing.Point) + RoadWay * Side * Out + Kerb * (Half + 40.0);
			const FVector Top(Foot, Crossing.Point.Z + BoomHeight);
			Posts.Add(FTransform(FQuat::Identity, FVector(Foot, Crossing.Point.Z + PostHeight * 0.5), FVector(PostWidth, PostWidth, PostHeight) / 100.0));
			const FQuat Facing = FRotationMatrix::MakeFromX(FVector(-Coming, 0.0)).ToQuat();
			for (const double Each : { -0.5, 0.5 })
			{
				const FVector2D At = Foot + Kerb * (Each * LampApart) - Coming * (PostWidth * 0.5 + LampSize * 0.5);
				LampsLit.Add(FTransform(Facing, FVector(At, Crossing.Point.Z + LampHeight), FVector(LampSize * 0.5, LampSize, LampSize) / 100.0));
			}
			// From the post to just short of the road's middle.
			const double Length = FMath::Max(Half + 10.0, 100.0);
			const FQuat Across = FRotationMatrix::MakeFromX(FVector(-Kerb, 0.0)).ToQuat();
			BoomsDown.Add(FTransform(Across, Top + FVector(-Kerb * Length * 0.5, 0.0), FVector(Length, BoomThickness, BoomThickness) / 100.0));
			BoomsUp.Add(FTransform(FRotationMatrix::MakeFromX(FVector::UpVector).ToQuat(), Top + FVector(0.0, 0.0, Length * 0.5), FVector(Length, BoomThickness, BoomThickness) / 100.0));
			BoomCrossings.Add(Index);
		}
	}
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, DreamCityTrainsComponentPrivate::BoxMesh);
	Gates = NewObject<UInstancedStaticMeshComponent>(GetOwner() ? static_cast<UObject*>(GetOwner()) : this, NAME_None, RF_Transient);
	Gates->SetupAttachment(this);
	Gates->SetAbsolute(true, true, true);
	Gates->SetWorldTransform(FTransform::Identity);
	Gates->SetMobility(EComponentMobility::Movable);
	Gates->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Gates->SetCanEverAffectNavigation(false);
	Gates->SetStaticMesh(Cube);
	if (UMaterialInterface* Red = LoadObject<UMaterialInterface>(nullptr, DreamCityTrainsComponentPrivate::GateMaterial))
	{
		Gates->SetMaterial(0, Red);
	}
	Gates->RegisterComponent();
	Gates->AddInstances(Posts, /*bShouldReturnIndices=*/false, /*bWorldSpace=*/true);
	FirstBoom = Posts.Num();
	Gates->AddInstances(BoomsUp, /*bShouldReturnIndices=*/false, /*bWorldSpace=*/true);
	Lamps = NewObject<UInstancedStaticMeshComponent>(GetOwner() ? static_cast<UObject*>(GetOwner()) : this, NAME_None, RF_Transient);
	Lamps->SetupAttachment(this);
	Lamps->SetAbsolute(true, true, true);
	Lamps->SetWorldTransform(FTransform::Identity);
	Lamps->SetMobility(EComponentMobility::Movable);
	Lamps->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Lamps->SetCanEverAffectNavigation(false);
	Lamps->SetCastShadow(false);
	Lamps->SetStaticMesh(Cube);
	if (UMaterialInterface* Lit = LoadObject<UMaterialInterface>(nullptr, DreamCityTrainsComponentPrivate::GateLampMaterial))
	{
		Lamps->SetMaterial(0, Lit);
	}
	Lamps->RegisterComponent();
	// Dark until a crossing closes.
	TArray<FTransform> Dark = LampsLit;
	for (FTransform& Lamp : Dark)
	{
		Lamp.SetScale3D(FVector::ZeroVector);
	}
	Lamps->AddInstances(Dark, /*bShouldReturnIndices=*/false, /*bWorldSpace=*/true);
	CrossingsClosed.Init(false, Data.Transit.Crossings.Num());
}

void UDreamCityTrainsComponent::TendGates()
{
	if (!IsValid(Gates) || CrossingsClosed.IsEmpty())
	{
		return;
	}
	bool bChanged = false;
	for (int32 Index = 0; Index < CrossingsClosed.Num(); ++Index)
	{
		const bool bClosed = IsCrossingClosed(Index);
		if (bClosed == CrossingsClosed[Index])
		{
			continue;
		}
		CrossingsClosed[Index] = bClosed;
		for (int32 Boom = 0; Boom < BoomCrossings.Num(); ++Boom)
		{
			if (BoomCrossings[Boom] == Index)
			{
				Gates->UpdateInstanceTransform(FirstBoom + Boom, bClosed ? BoomsDown[Boom] : BoomsUp[Boom], /*bWorldSpace=*/true, /*bMarkRenderStateDirty=*/false);
				bChanged = true;
			}
		}
	}
	if (bChanged)
	{
		Gates->MarkRenderStateDirty();
	}
	// The lamps of a closed crossing lit one of each pair at a time, by turns every half second.
	const int32 Phase = FMath::FloorToInt(Time * 2.0) & 1;
	if (!IsValid(Lamps) || (!bChanged && (Phase == LampPhase || !CrossingsClosed.Contains(true))))
	{
		return;
	}
	LampPhase = Phase;
	for (int32 Lamp = 0; Lamp < LampsLit.Num(); ++Lamp)
	{
		const bool bLit = CrossingsClosed[BoomCrossings[Lamp / 2]] && (Lamp & 1) == Phase;
		FTransform Shown = LampsLit[Lamp];
		Shown.SetScale3D(bLit ? Shown.GetScale3D() : FVector::ZeroVector);
		Lamps->UpdateInstanceTransform(Lamp, Shown, /*bWorldSpace=*/true, /*bMarkRenderStateDirty=*/false);
	}
	Lamps->MarkRenderStateDirty();
}

double UDreamCityTrainsComponent::DescentOf(const int32 Station, const int32 Side) const
{
	return WalkedPlatforms.Contains({ Station, Side }) ? 0.0 : ClimbTime;
}

bool UDreamCityTrainsComponent::Board(UObject* From, const int32 Kind, const FName Who, const int32 Station, const int32 Destination, const int32 OnSide)
{
	const UDreamCityData* Data = PreparedCity.Get();
	if (bStatic || !Data || Station == Destination ||!Data->Transit.Stations.IsValidIndex(Station) || !Data->Transit.Stations.IsValidIndex(Destination))
	{
		return false;
	}
	const FDreamCityStation& Here = Data->Transit.Stations[Station];
	const FDreamCityStation& There = Data->Transit.Stations[Destination];
	if (Here.Line != There.Line || !Data->Transit.Lines.IsValidIndex(Here.Line))
	{
		return false;
	}
	const FDreamCityRail& Rail = Data->Transit.Lines[Here.Line];
	if (!Lines.ContainsByPredicate([&Rail](const FDreamCityTrainLine& Line) { return Line.NumTrains() > 0 && Line.GetLine().Id == Rail.Id; }))
	{
		return false;
	}
	// The shorter way round a loop; on an open line, towards it. Trains going the way the line is drawn take its forward track.
	const double Length = DreamCity::Transit::LengthOf(Rail);
	const double Ahead = There.Along - Here.Along;
	const bool bForward = Rail.bLoop ? FMath::Fmod(Ahead + Length, Length) <= Length * 0.5 : Ahead > 0.0;
	const int32 Forward = DreamCity::Transit::ForwardTrack(Data->Transit, Rail);
	FDreamCityPassenger& Passenger = Passengers.AddDefaulted_GetRef();
	Passenger.Id = PassengersMade++;
	Passenger.From = From;
	Passenger.Kind = Kind;
	Passenger.Who = Who;
	Passenger.Station = Station;
	Passenger.Destination = Destination;
	Passenger.Track = Rail.Tracks < 2 ? 0 : bForward ? Forward : 1 - Forward;
	Passenger.Side = Passenger.Track == 0 ? 1 : -1;
	// On a platform already: a single track's trains stand by both; round a loop the trains beside it go there too.
	if (OnSide != 0 && Rail.Tracks < 2)
	{
		Passenger.Side = OnSide;
	}
	else if (OnSide != 0 && Rail.bLoop)
	{
		Passenger.Track = OnSide > 0 ? 0 : 1;
		Passenger.Side = OnSide;
	}
	const bool bThere = OnSide != 0 && Passenger.Side == OnSide;
	Passenger.State = bThere ? EDreamCityPassengerState::Waiting : EDreamCityPassengerState::Climbing;
	Passenger.Until = Time + (bThere ? MaxWait : ClimbTime);
	return true;
}

FInstancedStruct UDreamCityTrainsComponent::CaptureAgents() const
{
	// Given back and not yet made: what was given, as it was.
	if (Restoring.IsSet())
	{
		return FInstancedStruct::Make(*Restoring);
	}
	FDreamCityTrainsSaved Saved;
	for (int32 Number = 0; Number < Runs.Num(); ++Number)
	{
		Saved.Delays.Add(Runs[Number].Delay);
		Saved.Rates.Add(Runs[Number].Rate);
	}
	if (PreparedCity.IsValid())
	{
		// Writing changes nothing.
		FMemoryWriter Ar(Saved.Moving);
		if (!const_cast<UDreamCityTrainsComponent*>(this)->SerializeMoving(Ar))
		{
			Saved.Moving.Reset();
		}
	}
	return FInstancedStruct::Make(Saved);
}

bool UDreamCityTrainsComponent::SerializeMoving(FArchive& Ar)
{
	const UDreamCityData* Data = PreparedCity.Get();
	if (!Data)
	{
		return false;
	}
	const UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this);
	const bool bLoading = Ar.IsLoading();
	// What it was written for: as many trains and stations as there are.
	int32 Version = DreamCityTrainsComponentPrivate::MovingVersion;
	int32 NumTrains = Runs.Num();
	int32 NumStations = Data->Transit.Stations.Num();
	Ar << Version << NumTrains << NumStations;
	if (bLoading && (Ar.IsError() || Version != DreamCityTrainsComponentPrivate::MovingVersion || NumTrains != Runs.Num() || NumStations != Data->Transit.Stations.Num()))
	{
		return false;
	}
	double Pending = RunClock.Pending;
	int64 Taken = RunClock.Taken;
	int32 Made = PassengersMade;
	TArray<double> Stood = Standing;
	TArray<int32> At = StoodAt;
	Ar << Pending << Taken << Made << Stood << At;
	TArray<FDreamCityPassenger> Going = bLoading ? TArray<FDreamCityPassenger>() : Passengers;
	int32 NumGoing = Going.Num();
	Ar << NumGoing;
	if (bLoading)
	{
		Going.SetNum(NumGoing < 0 || NumGoing > 65536 ? 0 : NumGoing);
		if (Going.Num() != NumGoing)
		{
			Ar.SetError();
		}
	}
	const auto IsStation = [NumStations](const int32 Station)
	{
		return Station == INDEX_NONE || (Station >= 0 && Station < NumStations);
	};
	for (FDreamCityPassenger& Passenger : Going)
	{
		DreamCity::Riders::Serialize(Ar, Passenger, Agents);
		if (bLoading && (!IsStation(Passenger.Station) || !IsStation(Passenger.Destination) || Passenger.Train >= NumTrains || Passenger.Line != INDEX_NONE))
		{
			Ar.SetError();
		}
	}
	if (!bLoading)
	{
		return !Ar.IsError();
	}
	if (Ar.IsError() || Stood.Num() > NumTrains || At.Num() > NumTrains)
	{
		return false;
	}
	RunClock.Pending = Pending;
	RunClock.Taken = Taken;
	PassengersMade = Made;
	Standing = MoveTemp(Stood);
	StoodAt = MoveTemp(At);
	Passengers = MoveTemp(Going);
	return true;
}

void UDreamCityTrainsComponent::RestoreAgents(const FInstancedStruct& State)
{
	if (const FDreamCityTrainsSaved* Saved = State.GetPtr<FDreamCityTrainsSaved>())
	{
		Restoring = *Saved;
	}
	PreparedRound = INDEX_NONE;
}

int32 UDreamCityTrainsComponent::NumPassengers(const EDreamCityPassengerState State) const
{
	int32 Count = 0;
	for (const FDreamCityPassenger& Passenger : Passengers)
	{
		Count += Passenger.State == State ? 1 : 0;
	}
	return Count;
}

void UDreamCityTrainsComponent::TendPassengers()
{
	if (Passengers.IsEmpty())
	{
		return;
	}
	// Where each train stands now: the station, on which track, and how long it stands there still.
	struct FStop
	{
		int32 Station = INDEX_NONE;
		int32 Track = 0;
		double Left = 0.0;
	};
	TArray<FStop> Stops;
	int32 Number = 0;
	for (const FDreamCityTrainLine& Line : Lines)
	{
		for (int32 Train = 0; Train < Line.NumTrains(); ++Train, ++Number)
		{
			const double OnTimetable = TimetableOf(Number);
			const FDreamCityTrainPlace Place = Line.PlaceOf(Train, OnTimetable);
			Stops.Add({ Place.Station, Place.Track, Place.Station != INDEX_NONE ? Line.DwellLeft(Train, OnTimetable) : 0.0 });
		}
	}
	const int32 CarCount = FMath::Max(Cars, 1);
	TArray<FDreamCityPassenger> Down;
	for (int32 Index = 0; Index < Passengers.Num(); ++Index)
	{
		FDreamCityPassenger& Passenger = Passengers[Index];
		switch (Passenger.State)
		{
		case EDreamCityPassengerState::Climbing:
			if (Time >= Passenger.Until)
			{
				Passenger.State = EDreamCityPassengerState::Waiting;
				Passenger.Until = Time + MaxWait;
			}
			break;
		case EDreamCityPassengerState::Waiting:
		{
			const int32 Train = Stops.IndexOfByPredicate([&Passenger](const FStop& Stop) { return Stop.Station == Passenger.Station && Stop.Track == Passenger.Track && Stop.Left > 0.5; });
			if (Train != INDEX_NONE)
			{
				Passenger.State = EDreamCityPassengerState::Riding;
				Passenger.Train = Train;
				Passenger.Car = Passenger.Id % CarCount;
			}
			else if (Time >= Passenger.Until)
			{
				// No train came: back down where they are.
				Passenger.State = EDreamCityPassengerState::Descending;
				Passenger.Destination = Passenger.Station;
				Passenger.Until = Time + DescentOf(Passenger.Station, Passenger.Side);
			}
			break;
		}
		case EDreamCityPassengerState::Riding:
			if (!Stops.IsValidIndex(Passenger.Train))
			{
				Passenger.State = EDreamCityPassengerState::Descending;
				Passenger.Until = Time + ClimbTime;
			}
			else if (Stops[Passenger.Train].Station == Passenger.Destination)
			{
				Passenger.State = EDreamCityPassengerState::Descending;
				Passenger.Station = Passenger.Destination;
				Passenger.Side = Stops[Passenger.Train].Track == 0 ? 1 : -1;
				Passenger.Train = INDEX_NONE;
				Passenger.Until = Time + DescentOf(Passenger.Station, Passenger.Side);
			}
			break;
		case EDreamCityPassengerState::Descending:
			if (Time >= Passenger.Until)
			{
				Down.Add(Passenger);
				Passengers.RemoveAt(Index--, EAllowShrinking::No);
			}
			break;
		}
	}
	for (const FDreamCityPassenger& Passenger : Down)
	{
		if (IDreamCityRiders* Riders = Cast<IDreamCityRiders>(Passenger.From.Get()))
		{
			Riders->TakeBack(Passenger);
		}
	}
}

FTransform UDreamCityTrainsComponent::PlatformSpot(const FDreamCityPassenger& Passenger) const
{
	const UDreamCityData* Data = PreparedCity.Get();
	if (!Data || !Data->Transit.Stations.IsValidIndex(Passenger.Station))
	{
		return FTransform::Identity;
	}
	const FDreamCityStation& Station = Data->Transit.Stations[Passenger.Station];
	const FDreamCityRail& Line = Data->Transit.Lines[Station.Line];
	// Spread along the platform and across it, each where their number puts them.
	FRandomStream Spread(int32(Passenger.Id * 2654435761u));
	const double Inner = FMath::Abs(DreamCity::Transit::TrackOffset(Line, 0)) + 160.0;
	const double Across = Inner + Line.PlatformWidth * Spread.FRandRange(0.25, 0.75);
	FVector Direction = FVector::ForwardVector;
	const FVector Where = DreamCity::Transit::OffsetAt(Line, Station.Along + Line.Platform * Spread.FRandRange(-0.4, 0.4), Passenger.Side * Across, &Direction)
		+ FVector(0.0, 0.0, 110.0);
	const FVector Facing = FVector(-Passenger.Side * Direction.Y, Passenger.Side * Direction.X, 0.0).GetSafeNormal(UE_DOUBLE_SMALL_NUMBER, FVector::ForwardVector);
	return FTransform(FRotationMatrix::MakeFromXZ(Facing, FVector::UpVector).ToQuat(), Where);
}

void UDreamCityTrainsComponent::DrawPassengers(const TConstArrayView<FDreamCityViewer> Viewers)
{
	TMap<UStaticMesh*, TArray<FTransform>> Shown;
	const double CarLength = Lines.IsEmpty() ? 1800.0 : Lines[0].GetSettings().CarLength;
	for (const FDreamCityPassenger& Passenger : Passengers)
	{
		if (Passenger.State != EDreamCityPassengerState::Waiting && Passenger.State != EDreamCityPassengerState::Riding)
		{
			continue;
		}
		const IDreamCityRiders* Riders = Cast<IDreamCityRiders>(Passenger.From.Get());
		FTransform Placement;
		UStaticMesh* Look = Riders ? Riders->RiderMesh(Passenger.Kind, Placement) : nullptr;
		if (!Look)
		{
			continue;
		}
		FTransform Where;
		if (Passenger.State == EDreamCityPassengerState::Waiting)
		{
			Where = PlatformSpot(Passenger);
		}
		else
		{
			FDreamCityTrainPlace Place;
			int32 Line = INDEX_NONE;
			int32 Train = INDEX_NONE;
			if (!PlaceOfTrain(Passenger.Train, Place, Line, Train))
			{
				continue;
			}
			FRandomStream Spread(int32(Passenger.Id * 2654435761u));
			const FTransform Car = Lines[Line].CarAt(Train, Passenger.Car, TimetableOf(Passenger.Train));
			const FVector Inside(Spread.FRandRange(-0.35, 0.35) * CarLength, Spread.FRandRange(-60.0, 60.0), 80.0);
			Where = FTransform(Car.GetRotation(), Car.TransformPositionNoScale(Inside));
		}
		if (DreamCity::Agents::NearestViewer(Where.GetLocation(), Viewers) <= RiderRadius)
		{
			Shown.FindOrAdd(Look).Add(Placement * Where);
		}
	}
	for (const TPair<UStaticMesh*, TArray<FTransform>>& Each : Shown)
	{
		TObjectPtr<UInstancedStaticMeshComponent>& Riders = RiderMeshes.FindOrAdd(Each.Key);
		if (!IsValid(Riders))
		{
			Riders = NewObject<UInstancedStaticMeshComponent>(GetOwner() ? static_cast<UObject*>(GetOwner()) : this, NAME_None, RF_Transient);
			Riders->SetupAttachment(this);
			Riders->SetAbsolute(true, true, true);
			Riders->SetWorldTransform(FTransform::Identity);
			Riders->SetMobility(EComponentMobility::Movable);
			Riders->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Riders->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
			Riders->SetCanEverAffectNavigation(false);
			Riders->SetStaticMesh(Each.Key);
			Riders->RegisterComponent();
		}
	}
	for (const TPair<TObjectPtr<UStaticMesh>, TObjectPtr<UInstancedStaticMeshComponent>>& Each : RiderMeshes)
	{
		UInstancedStaticMeshComponent* Riders = Each.Value;
		if (!IsValid(Riders))
		{
			continue;
		}
		const TArray<FTransform>* Wanted = Shown.Find(Each.Key.Get());
		const int32 Count = Wanted ? Wanted->Num() : 0;
		while (Riders->GetInstanceCount() > Count)
		{
			Riders->RemoveInstance(Riders->GetInstanceCount() - 1);
		}
		while (Riders->GetInstanceCount() < Count)
		{
			Riders->AddInstance(FTransform::Identity, /*bWorldSpace*/ true);
		}
		if (Count > 0)
		{
			Riders->BatchUpdateInstancesTransforms(0, *Wanted, /*bWorldSpace*/ true, /*bMarkRenderStateDirty*/ true, /*bTeleport*/ true);
		}
	}
}

void UDreamCityTrainsComponent::Place(const TConstArrayView<FDreamCityViewer> Viewers, const bool bTeleport)
{
	using namespace DreamCityTrainsComponentPrivate;
	TArray<FTransform> Placed;
	TArray<TPair<double, int32>> Near;
	int32 TrainNumber = 0;
	for (const FDreamCityTrainLine& Line : Lines)
	{
		for (int32 Train = 0; Train < Line.NumTrains(); ++Train, ++TrainNumber)
		{
			const double OnTimetable = TimetableOf(TrainNumber);
			for (int32 Car = 0; Car < Line.GetSettings().Cars; ++Car)
			{
				const FTransform Where = Line.CarAt(Train, Car, OnTimetable);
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
			const double OnTimetable = TimetableOf(Number);
			const int32 Station = Line.PlaceOf(Train, OnTimetable).Station;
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
			Event.Location = Line.CarAt(Train, 0, OnTimetable).GetLocation();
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
			OutPlace = Lines[LineIndex].PlaceOf(OutTrain, TimetableOf(Number));
			// As fast as it goes through its timetable: slowed, stopped.
			OutPlace.Speed *= Number < Runs.Num() ? Runs[Number].Rate : 1.0;
			return true;
		}
		First += Trains;
	}
	return false;
}

double UDreamCityTrainsComponent::GetDelay(const int32 Number) const
{
	return Number >= 0 && Number < Runs.Num() ? Runs.DelayOf(Number, Time) : 0.0;
}

FDreamCityStationStop UDreamCityTrainsComponent::ArriveByBehaviour(const int32 Number, const int32 Station)
{
	FDreamCityStationStop Stop;
	FDreamCityBrain* Brain = Brains.Find(Number);
	const FDreamCityStopRule* Rule = Brain ? Brain->Mind.FindRule<FDreamCityStopRule>() : nullptr;
	if (!Rule)
	{
		return Stop;
	}
	if (Rule->Mode != EDreamCityStopMode::Ask)
	{
		Stop.ExtraDwell = Rule->Mode == EDreamCityStopMode::Stop ? Rule->ExtraDwell : 0.0;
		Stop.bSkip = Rule->Mode == EDreamCityStopMode::Skip;
		return Stop;
	}
	FDreamCityStopQuestion Question;
	Question.Station = Station;
	Question.Dwell = Lines.IsValidIndex(Brain->Agent.Type) ? float(Lines[Brain->Agent.Type].GetSettings().Dwell) : 0.0f;
	Question.Delay = float(Runs.DelayOf(Number, Runs.GetStepTime()));
	const FInstancedStruct Answer = Brains.Ask(*Brain, DreamCity::Tags::DecideStop, FConstStructView::Make(Question), Runs.GetStepTime());
	if (const FDreamCityStopAnswer* Given = Answer.GetPtr<FDreamCityStopAnswer>())
	{
		Stop.ExtraDwell = Given->ExtraDwell;
		Stop.bSkip = Given->bSkip;
	}
	return Stop;
}

void UDreamCityTrainsComponent::Think(const TConstArrayView<FDreamCityViewer> Viewers, const double DeltaTime)
{
	DREAMCITY_SCOPE(STAT_DreamCityBehaviours);
	if (Brains.Num() == 0 && !HasBehaviours())
	{
		return;
	}
	++ThinkSteps;
	const double Now = Runs.GetStepTime();
	const int32 FarEvery = DreamCity::Behaviour::FarEvery(1.0 / FMath::Max(RunClock.Step, UE_DOUBLE_SMALL_NUMBER), FarThinkRate);
	Brains.SetViewers(Viewers);
	int32 Number = 0;
	for (int32 LineIndex = 0; LineIndex < Lines.Num(); ++LineIndex)
	{
		const FDreamCityTrainLine& Line = Lines[LineIndex];
		const FStateTreeReference* Of = BehaviourOf(LineIndex);
		const int32 CarsOf = FMath::Max(Line.GetSettings().Cars, 1);
		for (int32 Train = 0; Train < Line.NumTrains(); ++Train, ++Number)
		{
			const double OnTimetable = Runs.TimetableOf(Number, Now);
			const FDreamCityTrainPlace Place = Line.PlaceOf(Train, OnTimetable);
			if (Standing.Num() <= Number)
			{
				Standing.SetNumZeroed(Number + 1);
			}
			Standing[Number] = Place.Station != INDEX_NONE || Runs[Number].Rate == 0.0 ? Standing[Number] + DeltaTime : 0.0;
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
			const FTransform Front = Line.CarAt(Train, 0, OnTimetable);
			FDreamCityAgent Agent;
			Agent.Number = Number;
			Agent.Type = LineIndex;
			Agent.Location = Front.GetLocation();
			Agent.Forward = Front.GetUnitAxis(EAxis::X);
			Agent.Speed = float(Place.Speed * Runs[Number].Rate);
			Agent.Tier = Actor ? EDreamCityTier::Near : EDreamCityTier::Far;
			Agent.Standing = float(Standing[Number]);
			FDreamCityBrain* Brain = Brains.Find(Number);
			if (!Brain)
			{
				Brain = Brains.Start(Agent, Actor, *Of, Now);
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
			if (FDreamCityBrains::IsTurnOf(*Brain, ThinkSteps, FarEvery))
			{
				Brains.Think(*Brain, Now);
			}
		}
	}
	// What their rules say, from the next step on.
	Brains.ForEach([this](FDreamCityBrain& Brain)
	{
		if (Brain.TakeChanges())
		{
			Runs.SetOrders(Brain.Agent.Number, DreamCity::Trains::OrdersOf(Brain.Mind));
		}
	});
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
	// A station to stand a train at that the city has none of, told now.
	if (const UDreamCityData* Data = bStatic ? SourceCity() : nullptr)
	{
		for (const FDreamCityTrainStand& Stand : StandAt)
		{
			if (!Stand.Station.IsNone() && StationOf(*Data, Stand) == INDEX_NONE)
			{
				UE_LOG(LogDreamCityAgents, Warning, TEXT("DCL1018: %s stands no train at station %s: the city has no station so named"), *GetPathName(), *Stand.Station.ToString());
			}
		}
	}
}
#endif

namespace DreamCity::Traffic
{
	void NameTrainAssets(const TFunctionRef<void(const FString& Path)> Name)
	{
		Name(DreamCityTrainsComponentPrivate::GateMaterial);
		Name(DreamCityTrainsComponentPrivate::GateLampMaterial);
	}
}
