// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityTrafficComponent.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityRandom.h"
#include "DreamCityVehicleSim.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"

namespace DreamCityTrafficComponentPrivate
{
	/** What a vehicle is drawn with when the traffic names none: the engine's cube, stretched to a car. */
	const TCHAR* const BoxMesh = TEXT("/Engine/BasicShapes/Cube.Cube");
	const FVector BoxSize(450.0, 180.0, 150.0);

	/** Where an instance drawing nothing waits: far below, too small to see. */
	const FTransform Hidden(FQuat::Identity, FVector(0.0, 0.0, -1.0e7), FVector(0.001));

	/** km/h to cm/s. */
	double PerSecond(const double KilometresAnHour)
	{
		return KilometresAnHour / 3.6 * 100.0;
	}
}

UDreamCityTrafficComponent::UDreamCityTrafficComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	bTickInEditor = false;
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

void UDreamCityTrafficComponent::SetViewers(TArray<FDreamCityViewer> InViewers)
{
	GivenViewers = MoveTemp(InViewers);
}

void UDreamCityTrafficComponent::ClearViewers()
{
	GivenViewers.Reset();
}

void UDreamCityTrafficComponent::Discard()
{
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
	Drawn.Reset();
	Spare.Reset();
	Sim.Reset();
	PreparedCity.Reset();
	PreparedRevision = INDEX_NONE;
	bPopulated = false;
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
	for (int32 Track = 0; Track < Graph.NumLanes(); ++Track)
	{
		const int32 SubEdge = Data->Network.FindSubEdge(Data->Traffic.Lanes[Track].SubEdge);
		const FDreamCityBakedRoadClass* Class = SubEdge == INDEX_NONE ? nullptr : Data->FindRoadClass(Data->Network.SubEdges[SubEdge].Class);
		Limits[Track] = LimitOfRank(Class ? Class->Rank : 1);
	}
	for (int32 Track = Graph.NumLanes(); Track < Graph.GetTracks().Num(); ++Track)
	{
		const TConstArrayView<int32> From = Graph.PreviousOf(Track);
		const TConstArrayView<int32> To = Graph.NextOf(Track);
		Limits[Track] = From.IsEmpty() || To.IsEmpty() ? LimitOfRank(1) : FMath::Min(Limits[From[0]], Limits[To[0]]);
	}

	// The kinds, each sized and stood on the road by its mesh's bounds; a box when none is named.
	TArray<FDreamCityVehicleKind> Kinds;
	TArray<UStaticMesh*> KindMeshes;
	for (const FDreamCityVehicleType& Type : Vehicles)
	{
		if (!Type.Mesh || Type.Weight <= 0.0f)
		{
			continue;
		}
		const FBox Box = Type.Mesh->GetBoundingBox();
		FDreamCityVehicleKind& Kind = Kinds.AddDefaulted_GetRef();
		Kind.Length = FMath::Max(Box.GetSize().X, 50.0);
		Kind.Width = FMath::Max(Box.GetSize().Y, 50.0);
		Kind.Weight = Type.Weight;
		KindMeshes.Add(Type.Mesh);
		MeshPlacements.Add(FTransform(FQuat::Identity, FVector(-Box.GetCenter().X, -Box.GetCenter().Y, -Box.Min.Z)));
	}
	if (Kinds.IsEmpty())
	{
		UStaticMesh* Box = LoadObject<UStaticMesh>(nullptr, BoxMesh);
		if (!Box)
		{
			return false;
		}
		FDreamCityVehicleKind& Kind = Kinds.AddDefaulted_GetRef();
		Kind.Length = BoxSize.X;
		Kind.Width = BoxSize.Y;
		KindMeshes.Add(Box);
		// The cube is a metre each way about its middle.
		MeshPlacements.Add(FTransform(FQuat::Identity, FVector(0.0, 0.0, BoxSize.Z * 0.5), BoxSize / 100.0));
	}

	for (UStaticMesh* KindMesh : KindMeshes)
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
		Mesh->SetStaticMesh(KindMesh);
		Mesh->RegisterComponent();
		Meshes.Add(Mesh);
	}
	Placed.SetNum(Meshes.Num());
	Spare.SetNum(Meshes.Num());

	FDreamCityTrafficSettings Settings;
	Settings.MaxVehicles = MaxVehicles;
	Settings.Density = Density;
	Settings.SpawnRadius = SpawnRadius;
	Settings.MinSpawnDistance = MinSpawnDistance;
	Settings.DespawnRadius = FMath::Max(DespawnRadius, SpawnRadius);
	Settings.ViewDistance = ViewDistance;
	Settings.Green = Green;
	Settings.Yellow = Yellow;
	Settings.AllRed = AllRed;
	Sim = MakeUnique<FDreamCityVehicleSim>(Graphs.Lanes.ToSharedRef(), MoveTemp(Limits), MoveTemp(Kinds), Settings,
		DreamCity::SeedFor(Data->SeedRoot, *FString::Printf(TEXT("traffic/%d"), Seed)));
	Clock = FDreamCityFixedStep();
	Clock.Step = 1.0 / FMath::Clamp(StepRate, 5.0f, 120.0f);
	PreparedCity = Data;
	PreparedRevision = Data->Revision;
	++TimesMade;
	return true;
}

void UDreamCityTrafficComponent::TickComponent(const float DeltaTime, const ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const UDreamCityData* Data = SourceCity();
	if (!Sim || PreparedCity.Get() != Data || (Data && Data->Revision != PreparedRevision))
	{
		if (!Prepare())
		{
			return;
		}
	}
	const UWorld* World = GetWorld();
	const TArray<FDreamCityViewer> Viewers = GivenViewers ? *GivenViewers : World ? DreamCity::Agents::ViewersOf(*World) : TArray<FDreamCityViewer>();
	if (!bPopulated && !Viewers.IsEmpty())
	{
		Sim->Populate(Viewers);
		bPopulated = true;
	}
	for (int32 Steps = Clock.Advance(DeltaTime); Steps > 0; --Steps)
	{
		Sim->Step(Clock.Step, Viewers);
	}
	Draw(Clock.Alpha());
}

void UDreamCityTrafficComponent::Draw(const double Alpha)
{
	using namespace DreamCityTrafficComponentPrivate;
	const TDreamCityAgentPool<FDreamCityVehicle>& Traffic = Sim->GetVehicles();
	if (Drawn.Num() < Traffic.Slots())
	{
		Drawn.SetNum(Traffic.Slots());
	}
	// An instance drawing a vehicle that went, or whose slot another took, is hidden and kept for the next.
	for (int32 Slot = 0; Slot < Drawn.Num(); ++Slot)
	{
		FDrawn& Instance = Drawn[Slot];
		if (Instance.Instance != INDEX_NONE && (!Traffic.IsAlive(Slot) || Traffic[Slot].Number != Instance.Number))
		{
			Placed[Instance.Kind][Instance.Instance] = Hidden;
			Spare[Instance.Kind].Add(Instance.Instance);
			Instance = FDrawn();
		}
	}
	Traffic.ForEach([&](const int32 Slot, const FDreamCityVehicle& Vehicle)
	{
		FDrawn& Instance = Drawn[Slot];
		if (Instance.Instance == INDEX_NONE)
		{
			Instance.Number = Vehicle.Number;
			Instance.Kind = Vehicle.Kind;
			Instance.Instance = Spare[Vehicle.Kind].IsEmpty() ? Placed[Vehicle.Kind].Add(Hidden) : Spare[Vehicle.Kind].Pop(EAllowShrinking::No);
		}
		Placed[Instance.Kind][Instance.Instance] = MeshPlacements[Instance.Kind] * Sim->TransformOf(Slot, Alpha);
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
			Mesh->BatchUpdateInstancesTransforms(0, Placed[Kind], /*bWorldSpace*/ true, /*bMarkRenderStateDirty*/ true, /*bTeleport*/ false);
		}
	}
}

void UDreamCityTrafficComponent::OnUnregister()
{
	Discard();
	Super::OnUnregister();
}

#if WITH_EDITOR
void UDreamCityTrafficComponent::PostEditChangeProperty(FPropertyChangedEvent& Event)
{
	Super::PostEditChangeProperty(Event);
	// Made again, as it now says, on the next tick.
	Discard();
}
#endif
