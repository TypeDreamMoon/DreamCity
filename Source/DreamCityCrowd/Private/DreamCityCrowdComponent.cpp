// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityCrowdComponent.h"
#include "DreamCityCrowdTrails.h"
#include "DreamCityLeaves.h"
#include "DreamCityAgentsSettings.h"
#include "DreamCityAgentsStats.h"
#include "DreamCityCast.h"

#include "DreamCityAgentsSubsystem.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "DreamCityActor.h"
#include "DreamCityAmbience.h"
#include "DreamCityData.h"
#include "DreamCityLife.h"
#include "DreamCityRooms.h"
#include "DreamCityInteractionSubsystem.h"
#include "DrawDebugHelpers.h"
#include "DreamCityCity.h"
#include "DreamCityLayout.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityNavigation.h"
#include "DreamCityNavigationRuntime.h"
#include "DreamCityReachSubsystem.h"
#include "DreamCityRegionState.h"
#include "DreamCityZonesSubsystem.h"
#include "DreamCityPerson.h"
#include "DreamCityPersonBehaviour.h"
#include "DreamCityPopulation.h"
#include "DreamCityRandom.h"
#include "DreamCitySpotComponent.h"
#include "DreamCityTrafficComponent.h"
#include "DreamCityTransit.h"
#include "DreamCityTrainsComponent.h"
#include "DreamCityVehicleSim.h"
#include "Engine/CollisionProfile.h"
#include "Engine/DataAsset.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "VisualLogger/VisualLogger.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

namespace DreamCityCrowdComponentPrivate
{
	/** DreamCity.Life.Debug 1: each person within DebugReach of a player with their routine and what it has them do over their
	 *  head (Life.md, Routines), and a letter for what they do about a stimulus (Life.md, Reactions); and each stimulus a ring
	 *  as far as it is felt, by how strong it is at its middle: a pale grey noticed, a dark amber scaring, a dark red panicking. */
	TAutoConsoleVariable<int32> CVarLifeDebug(TEXT("DreamCity.Life.Debug"), 0,
		TEXT("1: each person near a player shows their routine, what it has them do and how they react over their head; each stimulus a ring as far as it is felt."), ECVF_Cheat);
	constexpr double DebugReach = 3000.0;

	/** The letter a reaction is shown by over someone's head. */
	const TCHAR* ReactionLetter(const EDreamCityStimulusReaction Reaction)
	{
		switch (Reaction)
		{
		case EDreamCityStimulusReaction::Look:
			return TEXT(" [L]");
		case EDreamCityStimulusReaction::Avoid:
			return TEXT(" [A]");
		case EDreamCityStimulusReaction::Run:
			return TEXT(" [R]");
		case EDreamCityStimulusReaction::Cower:
			return TEXT(" [C]");
		case EDreamCityStimulusReaction::Gawk:
			return TEXT(" [G]");
		case EDreamCityStimulusReaction::Call:
			return TEXT(" [P]");
		case EDreamCityStimulusReaction::Hurry:
			return TEXT(" [H]");
		default:
			return TEXT("");
		}
	}

	/** What stands in the way is stepped round as high as this over the ground, cm -- a lamp's arm higher is walked under --
	 *  in discs about BlockStep across. */
	constexpr double PersonHeight = 210.0;
	constexpr double BlockStep = 60.0;

	/** A mesh's box as it was built: its bounds less what they are stretched by to be drawn wherever its vertices go -- a baked
	 *  walk's, its poses reaching beyond it -- which is what its person stands on and takes room by. */
	FBox BuiltBox(const UStaticMesh& Mesh)
	{
		const FBox Box = Mesh.GetBoundingBox();
		return FBox(Box.Min + Mesh.GetNegativeBoundsExtension(), Box.Max - Mesh.GetPositiveBoundsExtension());
	}

	/** What the crowd's own part of a save is: as it is written changes, so does this. */
	constexpr int32 MovingVersion = 3;

	/** What its people carry in the rain unless it says otherwise: the library's, the street kit's (DreamCityKitMeshes). */
	const TCHAR* const UmbrellaMesh = TEXT("/DreamCity/Kits/Street/SM_Umbrella.SM_Umbrella");

	/** Where an umbrella is held from someone's feet, facing the way they do: before them and a little to the right, as high as
	 *  this of how tall they are -- its canopy over their head. */
	const FVector UmbrellaHeld(14.0, 16.0, 0.0);
	constexpr double UmbrellaHeight = 0.6;

	/** What a person is drawn with when the crowd names none: the engine's cylinder, made a figure. */
	const TCHAR* const FigureMesh = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");

	/** The tag of a seat under a shelter, where someone waiting for a bus or tram sits. */
	const FName Sheltered(TEXT("sheltered"));
	const FVector FigureSize(50.0, 50.0, 175.0);

	/** Where an instance drawing nothing waits: far below, too small to see. */
	const FTransform Hidden(FQuat::Identity, FVector(0.0, 0.0, -1.0e7), FVector(0.001));

	/** How far someone walked, as drawn: kept to this, so a float holds it to the millimetre, cm. */
	constexpr double WalkedWraps = 100000.0;

	/** What someone under an umbrella has added to their pose, the instance's third custom data float (FDreamCityPersonType::Mesh). */
	constexpr uint8 UmbrellaPoseCode = 8;

	/** The custom data floats of each instance: how far they have walked, how fast, and how they are (FDreamCityPersonType::Mesh);
	 *  how white and how faded they are, and whether they drop frames (Life.md, Profiles). */
	constexpr int32 CustomFloats = 6;

	/** The scalar of a far mesh's material that says how many poses it has frames for: as a baked walk's master names it
	 *  (DreamCity::Crowd::WalkParameters::Poses). */
	const FName PosesParameter(TEXT("Poses"));

	/** Someone walking back this near the walkways takes them up again; further off than FindWayWithin, with no way back to
	 *  be found, they do not try, cm. */
	constexpr double BackOnTheWay = 30.0;
	constexpr double FindWayWithin = 3000.0;

	/** Going back by a way found: they head for its next point once this near the last, cm; and find it afresh every so
	 *  often, s, or where the walkway they head for has moved this far, cm. */
	constexpr double WayPointReached = 60.0;
	constexpr double WayAgain = 3.0;
	constexpr double WayMoved = 300.0;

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

/** What the crowd asks where its people decide, while anyone has a behaviour: their behaviour, where it has a rule for it;
 *  else the game's policy, or the crowd's own. */
class FDreamCityPersonBehaviourPolicy : public IDreamCityCrowdPolicy
{
public:
	FDreamCityPersonBehaviourPolicy(UDreamCityCrowdComponent* InOwner, TSharedPtr<IDreamCityCrowdPolicy> InGame)
		: Owner(InOwner)
		, Game(MoveTemp(InGame))
	{
	}

	virtual int32 ChooseWay(const FDreamCityCrowdSim& Crowd, const FDreamCityWayChoice& Choice, FDreamCityRandom& Random) override
	{
		int32 Way = INDEX_NONE;
		if (UDreamCityCrowdComponent* Component = Owner.Get(); Component && Component->ChooseWayByBehaviour(Crowd, Choice, Random, Way))
		{
			return Way;
		}
		return Fallback().ChooseWay(Crowd, Choice, Random);
	}

	virtual bool Cross(const FDreamCityCrowdSim& Crowd, const FDreamCityCrossChoice& Choice) override
	{
		bool bCross = false;
		if (UDreamCityCrowdComponent* Component = Owner.Get(); Component && Component->CrossByBehaviour(Crowd, Choice, bCross))
		{
			return bCross;
		}
		return Fallback().Cross(Crowd, Choice);
	}

	virtual TOptional<EDreamCityHit> TakeHit(const FDreamCityHitChoice& Choice) override
	{
		TOptional<EDreamCityHit> Hit;
		if (UDreamCityCrowdComponent* Component = Owner.Get(); Component && Component->TakeHitByBehaviour(Choice, Hit))
		{
			return Hit;
		}
		return Fallback().TakeHit(Choice);
	}

	virtual bool Dodge(const FDreamCityDodgeChoice& Choice) override
	{
		bool bDodge = false;
		if (UDreamCityCrowdComponent* Component = Owner.Get(); Component && Component->DodgeByBehaviour(Choice, bDodge))
		{
			return bDodge;
		}
		return Fallback().Dodge(Choice);
	}

	virtual EDreamCityStimulusReaction ChooseReaction(const FDreamCityReactionChoice& Choice) override
	{
		EDreamCityStimulusReaction Reaction = EDreamCityStimulusReaction::None;
		if (UDreamCityCrowdComponent* Component = Owner.Get(); Component && Component->ChooseReactionByBehaviour(Choice, Reaction))
		{
			return Reaction;
		}
		return Fallback().ChooseReaction(Choice);
	}

private:
	IDreamCityCrowdPolicy& Fallback()
	{
		return Game ? *Game : static_cast<IDreamCityCrowdPolicy&>(Own);
	}

	TWeakObjectPtr<UDreamCityCrowdComponent> Owner;
	TSharedPtr<IDreamCityCrowdPolicy> Game;
	FDreamCityCrowdPolicy Own;
};

UDreamCityCrowdComponent::UDreamCityCrowdComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	bTickInEditor = false;
	Umbrella = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(DreamCityCrowdComponentPrivate::UmbrellaMesh));

	// Fewer about at night. More by the shops and offices by day, fewer among the homes, and fewer by works at any hour.
	{
		FDreamCityDensityRule& Rule = DensityRules.AddDefaulted_GetRef();
		Rule.FromHour = 22.0f;
		Rule.ToHour = 6.0f;
		Rule.Uses = {};
		Rule.DensityScale = 0.35f;
	}
	{
		FDreamCityDensityRule& Rule = DensityRules.AddDefaulted_GetRef();
		Rule.FromHour = 9.0f;
		Rule.ToHour = 19.0f;
		Rule.Uses = TArray<FName>{ TEXT("Shop"), TEXT("Office") };
		Rule.DensityScale = 1.6f;
	}
	{
		FDreamCityDensityRule& Rule = DensityRules.AddDefaulted_GetRef();
		Rule.FromHour = 9.0f;
		Rule.ToHour = 17.0f;
		Rule.Uses = TArray<FName>{ TEXT("Home") };
		Rule.DensityScale = 0.7f;
	}
	{
		FDreamCityDensityRule& Rule = DensityRules.AddDefaulted_GetRef();
		Rule.FromHour = 0.0f;
		Rule.ToHour = 24.0f;
		Rule.Uses = TArray<FName>{ TEXT("Industry") };
		Rule.DensityScale = 0.5f;
	}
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

TArray<FDreamCityPersonType> UDreamCityCrowdComponent::PersonTypes() const
{
	TArray<FDreamCityPersonType> All = People;
	if (Population)
	{
		TArray<FString> Said;
		All.Append(DreamCity::ReadPopulation(Population, Platform, &Said));
		for (const FString& Each : Said)
		{
			UE_LOG(LogTemp, Warning, TEXT("Dream City Crowd %s: %s"), *GetPathName(), *Each);
		}
	}
	return All;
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
		InstallPolicy();
	}
}

void UDreamCityCrowdComponent::SetClosedWalkEdges(const UObject* Source, TArray<FDreamCityShutEdge> Edges)
{
	if (Edges.IsEmpty())
	{
		if (ShutBySource.Remove(Source) == 0)
		{
			return;
		}
	}
	else
	{
		ShutBySource.Add(Source, MoveTemp(Edges));
	}
	ApplyShut();
	OnClosedWalkEdgesChanged.Broadcast();
}

void UDreamCityCrowdComponent::ShutBlockades()
{
	UDreamCityZonesSubsystem* Zones = UDreamCityZonesSubsystem::Get(this);
	const UDreamCityData* Prepared = PreparedCity.Get();
	if (!Zones || !Sim || !Prepared)
	{
		return;
	}
	// Each closed blockade of its city, the walk edges across its line shut where they cross it: unless the project lets the
	// city's people go through what stops the player.
	TArray<FDreamCityShutEdge> Edges;
	if (GetDefault<UDreamCityRegionSettings>()->bBlockadesStopCrowd)
	{
		const FDreamCityWalkGraph& Walks = Sim->GetWalks();
		Zones->ForEachClosedBlockade(*Prepared, [&Edges, &Walks](const FDreamCityBlockade& Blockade)
		{
			Edges.Append(Walks.EdgesAcross(Blockade.Location, FVector(Blockade.Across, 0.0), Blockade.Width, Blockade.MinZ, Blockade.MaxZ));
		});
	}
	SetClosedWalkEdges(Zones, MoveTemp(Edges));
}

void UDreamCityCrowdComponent::ApplyShut()
{
	TArray<FDreamCityShutEdge> All;
	int32 Most = 0;
	for (const TPair<TObjectKey<UObject>, TArray<FDreamCityShutEdge>>& Each : ShutBySource)
	{
		All.Append(Each.Value);
		for (const FDreamCityShutEdge& Edge : Each.Value)
		{
			Most = FMath::Max(Most, Edge.Edge + 1);
		}
	}
	ShutNow.Init(false, Most);
	for (const FDreamCityShutEdge& Edge : All)
	{
		if (Edge.Edge >= 0)
		{
			ShutNow[Edge.Edge] = true;
		}
	}
	if (Sim)
	{
		Sim->SetShut(All);
	}
}

void UDreamCityCrowdComponent::SetTraffic(UDreamCityTrafficComponent* InTraffic)
{
	GivenTraffic = InTraffic;
}

void UDreamCityCrowdComponent::Discard()
{
	// The behaviours end first: their people are still there as they do. Then what they held of the world's points.
	Brains.End();
	if (UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this))
	{
		for (const TPair<uint32, FHeldSpot>& Each : Holding)
		{
			Interaction->Release(Each.Value.Spot, Each.Value.User);
		}
	}
	Holding.Reset();
	SlotsByNumber.Reset();
	Unstarted.Reset();
	KindTypes.Reset();
	Types.Reset();
	ThinkSteps = 0;
	// The players told to move through them no longer.
	TendPassingThrough({});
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
	for (UInstancedStaticMeshComponent* Mesh : UmbrellaMeshes)
	{
		if (IsValid(Mesh))
		{
			Mesh->DestroyComponent();
		}
	}
	UmbrellaMeshes.Reset();
	UmbrellaPlaced.Reset();
	UmbrellaSent.Reset();
	UmbrellaSpare.Reset();
	KindUmbrellas.Reset();
	KindUmbrellaSockets.Reset();
	KindUmbrellaPoses.Reset();
	bRaining = false;
	Rain = 0.0f;
	RainPacedFrom = 0;
	MeshPlacements.Reset();
	MeshHeights.Reset();
	MeshPoses.Reset();
	Placed.Reset();
	PlacedData.Reset();
	Drawn.Reset();
	Spare.Reset();
	Sim.Reset();
	Lanes.Reset();
	Places.Reset();
	TripsByNumber.Reset();
	DaysByNumber.Reset();
	Reactions.Reset();
	LookedAt.Reset();
	BehaviourOrders.Reset();
	TurnsKept.Reset();
	FacingToward.Reset();
	GatheringSaid.Reset();
	StaffAt.Reset();
	Fetches.Reset();
	FetchCalls.Reset();
	ShopsByTag.Reset();
	CategoryPlaces.Reset();
	LotPlaces.Reset();
	RoomDoorPlaces.Reset();
	LifeMean = -1.0f;
	Seated.Reset();
	SaidNoPose.Reset();
	ShelterSeats.Reset();
	StandPoints.Reset();
	SpotPlaces.Reset();
	SpotPlacesByTag.Reset();
	SpotPlacesRevision = INDEX_NONE;
	BlocksRevision = INDEX_NONE;
	NextToSend = 0;
	CastStates.Reset();
	CastNumbers.Reset();
	DensityHeld.Reset();
	bDensityMade = false;
	// A density worked out ahead for the crowd as it was is for none now.
	if (bDensityTask)
	{
		DensityTask.Wait();
		bDensityTask = false;
	}
	DensityHour = -1.0;
	ResidentsByNumber.Reset();
	ResidentsOut.Reset();
	TripSteps = 0;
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
	Places = Graphs.Places;
	// Where someone waiting at a stop may sit or stand.
	for (const int32 Place : Places->WithTag(DreamCity::Interaction::Seat))
	{
		if (Places->GetPlaces()[Place].Tags.Contains(DreamCityCrowdComponentPrivate::Sheltered))
		{
			ShelterSeats.Add(Place);
		}
	}
	StandPoints = TArray<int32>(Places->WithTag(DreamCity::Interaction::Stand));

	// The kinds, each stood on its feet by its mesh's bounds as built, as wide as it is the room it takes; a figure when none is
	// named.
	TArray<FDreamCityPersonKind> Kinds;
	Types = PersonTypes();
	for (int32 TypeIndex = 0; TypeIndex < Types.Num(); ++TypeIndex)
	{
		const FDreamCityPersonType& Type = Types[TypeIndex];
		if (!Type.Mesh || Type.Weight <= 0.0f)
		{
			continue;
		}
		KindTypes.Add(TypeIndex);
		const FBox Box = BuiltBox(*Type.Mesh);
		FDreamCityPersonKind& Kind = Kinds.AddDefaulted_GetRef();
		Kind.Radius = FMath::Clamp(FMath::Max(Box.GetSize().X, Box.GetSize().Y) * 0.5, 15.0, 60.0);
		Kind.Weight = Type.Weight;
		KindMeshes.Add(Type.Mesh);
		MeshHeights.Add(FMath::Max(Box.GetSize().Z, 1.0));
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
		KindTypes.Add(INDEX_NONE);
		KindMeshes.Add(Figure);
		MeshHeights.Add(FigureSize.Z);
		KindClasses.Add(ADreamCityPerson::StaticClass());
		// The cylinder is a metre each way about its middle.
		MeshPlacements.Add(FTransform(FQuat::Identity, FVector(0.0, 0.0, FigureSize.Z * 0.5), FigureSize / 100.0));
	}
	Pool.SetNum(Kinds.Num());

	// How many of the ways of being at a point each kind's material has frames for.
	for (UStaticMesh* KindMesh : KindMeshes)
	{
		float PoseFrames = 0.0f;
		const UMaterialInterface* Material = KindMesh ? KindMesh->GetMaterial(0) : nullptr;
		MeshPoses.Add(Material && Material->GetScalarParameterValue(FHashedMaterialParameterInfo(PosesParameter), PoseFrames) ? FMath::RoundToInt32(PoseFrames) : 0);
	}
	const auto MakeInstances = [this](UStaticMesh* Of, const int32 Floats)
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
		Mesh->SetStaticMesh(Of);
		Mesh->SetNumCustomDataFloats(Floats);
		Mesh->RegisterComponent();
		return Mesh;
	};
	for (UStaticMesh* KindMesh : KindMeshes)
	{
		// How far each has walked and how fast it walks: for a material that animates them.
		Meshes.Add(MakeInstances(KindMesh, CustomFloats));
	}
	// What each kind carries in the rain (Life.md, Rain): its type's umbrella, else the crowd's -- one instanced mesh for each.
	UStaticMesh* CrowdUmbrella = Umbrella.LoadSynchronous();
	if (!Umbrella.IsNull() && !CrowdUmbrella)
	{
		UE_LOG(LogDreamCityAgents, Warning, TEXT("DCL1015: %s's umbrella %s does not load: its people carry none of their own in the rain"), *GetPathName(), *Umbrella.ToString());
	}
	for (int32 Kind = 0; Kind < KindMeshes.Num(); ++Kind)
	{
		const FDreamCityPersonType* Type = Types.IsValidIndex(KindTypes[Kind]) ? &Types[KindTypes[Kind]] : nullptr;
		UStaticMesh* Carried = Type && Type->Umbrella ? Type->Umbrella.Get() : CrowdUmbrella;
		KindUmbrellaSockets.Add(Type && !Type->UmbrellaSocket.IsNone() ? Type->UmbrellaSocket : UmbrellaSocket);
		KindUmbrellaPoses.Add(Type && Type->UmbrellaPose ? Type->UmbrellaPose.Get() : UmbrellaPose.Get());
		int32 Index = !Carried ? INDEX_NONE : UmbrellaMeshes.IndexOfByPredicate([Carried](const UInstancedStaticMeshComponent* Each) { return Each->GetStaticMesh() == Carried; });
		if (Carried && Index == INDEX_NONE)
		{
			Index = UmbrellaMeshes.Add(MakeInstances(Carried, 0));
		}
		KindUmbrellas.Add(Index);
	}
	UmbrellaPlaced.SetNum(UmbrellaMeshes.Num());
	UmbrellaSent.SetNum(UmbrellaMeshes.Num());
	UmbrellaSpare.SetNum(UmbrellaMeshes.Num());
	Placed.SetNum(Meshes.Num());
	PlacedData.SetNum(Meshes.Num());
	Sent.Reset();
	SentData.Reset();
	Spare.SetNum(Meshes.Num());

	const uint64 CrowdSeed = DreamCity::SeedFor(Data->SeedRoot, *FString::Printf(TEXT("crowd/%d"), Seed));
	Sim = MakeUnique<FDreamCityCrowdSim>(Graphs.Walks.ToSharedRef(), Graphs.Crossings, MoveTemp(Kinds), MakeSettings(*Data), CrowdSeed);
	TripSeed = DreamCity::SeedFor(CrowdSeed, TEXT("trips"));
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this);
	if (Agents)
	{
		Sim->SetTime(Agents->GetTime());
		PreparedRound = Agents->GetRound();
		SeenJump = Agents->GetTimeJump().Serial;
	}
	if (HasBehaviours())
	{
		Brains.Begin(*this, EDreamCityAgentKind::Person, Data, Agents, CrowdSeed);
	}
	InstallPolicy();
	if (!ShutBySource.IsEmpty())
	{
		ApplyShut();
	}
	Clock = FDreamCityFixedStep();
	Clock.Step = 1.0 / FMath::Clamp(StepRate, 5.0f, 120.0f);
	PreparedCity = Data;
	PreparedRevision = Data->Revision;
	ShutBlockades();
	// What moved, going on from where it was; else made again round the players.
	TMap<FName, FCastState> Moved;
	if (Restoring.IsSet() && !Restoring->Moving.IsEmpty())
	{
		FMemoryReader Ar(Restoring->Moving);
		bPopulated = SerializeMoving(Ar, Moved);
	}
	PlaceCast(Moved);
	// After the traffic, every frame: people cross by where its vehicles are now, as they do in the tests -- and, the traffic
	// just given back by a save, by where they were given back.
	if (UDreamCityTrafficComponent* Traffic = FindTraffic())
	{
		AddTickPrerequisiteComponent(Traffic);
	}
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
	Settings.OpenWeight = OpenWeight;
	Settings.CrossingMargin = CrossingMargin;
	Settings.CrossingHurry = CrossingHurry;
	Settings.SirenLead = SirenLead;
	Settings.JaywalkShare = JaywalkShare;
	Settings.JaywalkGap = JaywalkGap;
	Settings.JaywalkMaxLanes = JaywalkMaxLanes;
	Settings.MaxPeople = MaxPeople;
	Settings.Density = Density;
	Settings.SpawnRadius = SpawnRadius;
	Settings.MinSpawnDistance = MinSpawnDistance;
	Settings.DespawnRadius = FMath::Max(DespawnRadius, SpawnRadius);
	Settings.ViewDistance = ViewDistance;
	Settings.SpawnsPerStep = SpawnsPerStep;
	Settings.StuckTime = StuckTime;
	Settings.SeenPastBlockade = SeenPastBlockade;
	return Settings;
}

void UDreamCityCrowdComponent::TickComponent(const float DeltaTime, const ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	DREAMCITY_SCOPE(STAT_DreamCityCrowd);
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
	// As many as the hour and the place say, from the first of them on; as the game directs them (Life.md, Profiles).
	TendDensity();
	TendDirection();
	if (!bPopulated && !Viewers.IsEmpty())
	{
		Sim->Populate(Viewers);
		bPopulated = true;
	}
	// The time jumped far, or the city is dealt again: the people no player sees dealt again for the hour it is now.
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
		UE_LOG(LogDreamCityAgents, Log, TEXT("DCL1010: %s still deals its walkways again 300 steps after the time jumped"), *GetPathName());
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

	// Out of the world's active areas, its people walk once in a few steps (Agents.md, Active areas).
	Sim->SetActiveAreas(Agents ? Agents->GetActiveAreas() : TArray<FDreamCityActiveArea>());
	// On the city's clock: as it runs faster or slower than the world, or stands.
	const double CityDelta = Agents ? Agents->CityDelta(DeltaTime) : DeltaTime;
	for (int32 Steps = Clock.Advance(CityDelta); Steps > 0; --Steps)
	{
		TendPlayersMet();
		{
			DREAMCITY_SCOPE(STAT_DreamCityCrowdSteps);
			Sim->Step(Clock.Step, Viewers, Vehicles);
		}
		TendSpotPlaces();
		TendBlocks();
		Think(Viewers);
		TendReactions();
		TendFades();
		TendGlitches(Viewers);
		TendRain();
		TendTrips();
		TendStaff();
		TendFetches(Viewers);
		TendCast();
		TendSeated();
		// Those near the players on the same steps, so that what they do is the same whatever the frame rate.
		if (bActors)
		{
			UpdateTiers(Viewers);
			TendNear(Viewers);
		}
	}
	if (bActors)
	{
		// With the city's clock standing, the players still meet who is near them.
		if (CityDelta <= 0.0)
		{
			UpdateTiers(Viewers);
		}
		PlaceNear(Clock.Alpha());
	}
	if (Vehicles)
	{
		Traffic->SetOtherObstacles(GatherObstacles());
	}
	Draw(Clock.Alpha());
	// Their days over their heads, those near a player, and how they react; the stimuli as far as they are felt.
	if (DreamCityCrowdComponentPrivate::CVarLifeDebug.GetValueOnGameThread() > 0 && World)
	{
		Sim->GetPeople().ForEach([&](const int32 Slot, const FDreamCityPerson& Person)
		{
			const FVector At = Sim->TransformOf(Slot, Clock.Alpha()).GetLocation();
			if (DreamCity::Agents::NearestViewer(At, Viewers) < DreamCityCrowdComponentPrivate::DebugReach)
			{
				const FString Said = FString::Printf(TEXT("%s: %s%s"), *GetRoutine(int32(Person.Number)).ToString(), *UEnum::GetDisplayValueAsText(GetActivity(int32(Person.Number))).ToString(),
					DreamCityCrowdComponentPrivate::ReactionLetter(GetReaction(int32(Person.Number))));
				DrawDebugString(World, At + FVector(0.0, 0.0, 210.0), Said, nullptr, FColor::White, 0.0f, true, 1.0f);
			}
		});
		if (Agents)
		{
			for (const FDreamCityStimulus& Stimulus : Agents->GetStimuli())
			{
				const EDreamCityReactionTier Tier = DreamCity::Stimuli::TierOf(Stimulus.Strength);
				const FColor Colour = Tier == EDreamCityReactionTier::Panic ? FColor(140, 45, 40) : Tier == EDreamCityReactionTier::Scare ? FColor(160, 115, 45) : FColor(175, 175, 170);
				DrawDebugCircle(World, Stimulus.Location + FVector(0.0, 0.0, 30.0), Stimulus.Radius, 48, Colour, false, -1.0f, 0, 4.0f, FVector::XAxisVector, FVector::YAxisVector, false);
			}
		}
	}
	// The next step begun now, on other threads, while the rest of the frame goes on.
	if (bStepAhead)
	{
		Sim->BeginStep();
	}
	INC_DWORD_STAT_BY(STAT_DreamCityPeople, NumPeople());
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
	const FDreamCityWalkGraph& Walks = Sim->GetWalks();
	// People off the walkways -- knocked down, running, walking back -- in a lane: the traffic stops for them.
	for (const FNear& Person : Near)
	{
		IDreamCityCrowdPerson* AsCrowd = AsPerson(Person.Actor.Get());
		if (!AsCrowd || Person.State == ENearState::Walking)
		{
			continue;
		}
		const FVector Where = Person.State == ENearState::Reacting ? AsCrowd->GetCrowdFeet().GetLocation() : Person.At;
		// Back on a walkway beside the road -- a corner a turn sweeps close by, say -- not in a lane, however near one: stopped
		// for there, by one that sees them stand there as long as it stands, neither would ever go.
		if (const FDreamCityWalkPoint On = Walks.FindNearest(Where, InALane); On.IsValid())
		{
			const FDreamCityWalkEdge& Edge = Walks.GetEdges()[On.Edge];
			const bool bBeside = Edge.Kind != EDreamCityWalkwayKind::Crossing && Edge.Kind != EDreamCityWalkwayKind::Jaywalk;
			if (bBeside && FVector::Dist2D(On.Location, Where) <= Edge.Width * 0.5)
			{
				continue;
			}
		}
		const FDreamCityTrackPoint Found = Lanes->FindNearest(Where, InALane, /*bLanesOnly*/ false);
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
	if (const int32 Type = KindTypes.IsValidIndex(Kind) ? KindTypes[Kind] : INDEX_NONE; Types.IsValidIndex(Type))
	{
		Person->SetCrowdBody(Types[Type].Body, Types[Type].PhysicsAsset, Types[Type].WalkAnimation, Types[Type].IdleAnimation);
	}
	Person->SetCrowdLook(KindMeshes[Kind], MeshPlacements[Kind]);
	MadeActors.Add(Actor);
	return Actor;
}

void UDreamCityCrowdComponent::Store(AActor* Actor, const int32 Kind)
{
	if (IDreamCityCrowdPerson* Person = DreamCityCrowdComponentPrivate::AsPerson(Actor))
	{
		Person->SetCrowdPose(nullptr, false);
		Person->SetCrowdUmbrella(nullptr, NAME_None, nullptr);
		Person->SetCrowdMode(EDreamCityPersonMode::Stored);
		Pool[Kind].Add(Actor);
	}
}

void UDreamCityCrowdComponent::UpdateTiers(const TConstArrayView<FDreamCityViewer> Viewers)
{
	DREAMCITY_SCOPE(STAT_DreamCityCrowdNear);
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
		// On the walkways where the crowd has them; off them where their own steps took them, or where they fell.
		const FVector Where = !Person.bExternal || !AsCrowd ? Sim->TransformOf(Slot, 1.0).GetLocation()
			: Actor.State == ENearState::Reacting ? AsCrowd->GetCrowdFeet().GetLocation() : Actor.At;
		Tiers[Slot] = Actor.Actor.IsValid() ? 1 : 0;
		// Off the walkways, it stays an actor until it is back on them.
		Forced[Slot] = Actor.Actor.IsValid() && Actor.State != ENearState::Walking ? 1 : 0;
		// Out of the active areas (Agents.md, Active areas), none an actor but one off the walkways.
		Distances[Slot] = Person.Every > 1 && !Forced[Slot] ? TNumericLimits<double>::Max() : DreamCity::Agents::NearestViewer(Where, Viewers);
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
		PlaceWalking(Slot, *AsCrowd, 1.0);
	});
}

void UDreamCityCrowdComponent::TendNear(const TConstArrayView<FDreamCityViewer> Viewers)
{
	DREAMCITY_SCOPE(STAT_DreamCityCrowdNear);
	using namespace DreamCityCrowdComponentPrivate;
	const double DeltaTime = Clock.Step;
	TArray<FDreamCityMover> Movers = GatherMovers();
	// The players on foot, stepped round in the sim, not run into nor dodged here (Life.md, Profiles); driving, as ever.
	if (ProfileNow.PlayerContact == EDreamCityPlayerContact::StepAround)
	{
		Movers.RemoveAll([](const FDreamCityMover& Mover)
		{
			const ACharacter* OnFoot = Cast<ACharacter>(Mover.Actor.Get());
			return OnFoot && OnFoot->IsPlayerControlled();
		});
	}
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
		// Where they stand at this step: on the walkway where the crowd has them, off it where their own steps took them,
		// where they fell where they were hit.
		const FTransform Feet = Entry.State == ENearState::Walking ? Sim->TransformOf(Slot, 1.0)
			: Entry.State == ENearState::Reacting ? AsCrowd->GetCrowdFeet() : FTransform(Entry.Facing, Entry.At);
		const FVector Here = Feet.GetLocation();
		Entry.Was = Entry.At;
		Entry.Untouchable -= DeltaTime;

		// How fast they go, as they go now.
		FVector Going = FVector::ZeroVector;
		if (Entry.State == ENearState::Walking)
		{
			Going = Feet.GetUnitAxis(EAxis::X) * Person.Speed;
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
				Choice.StaggerSpeed = StaggerSpeed;
				Choice.KnockDownSpeed = KnockDownSpeed;
				Choice.ThrowSpeed = ThrowSpeed;
				// Someone on foot only ever knocks into them.
				Choice.bOnFoot = Cast<ACharacter>(Mover.Actor.Get()) != nullptr;
				if (Choice.bOnFoot)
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
				// Held for their behaviour to have them react, step by step; or of their own.
				FDreamCityReaction Held;
				Held.Velocity = Mover.Velocity;
				if (ReactsOfTheirOwn(Person) || !AsCrowd->React(Held))
				{
					AsCrowd->ReactToHit(Hit, Mover.Velocity);
				}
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
				Choice.Speed = Velocity.Size();
				Choice.Passes = FMath::Max(Passes.Size() - Mover.HalfSize.Y - Radius, 0.0);
				if (!Sim->GetPolicy().Dodge(Choice))
				{
					continue;
				}
				Entry.Away = Choice.Away;
				Tell(DreamCity::Tags::PersonDodged, Actor, Mover.Actor.Get(), Velocity.Size());
				Entry.Left = DodgeFor;
				Entry.Was = Here;
				Entry.At = Here;
				Entry.State = ENearState::Dodging;
				Sim->SetExternal(Handle, true);
				break;
			}
		}

		switch (Entry.State)
		{
		case ENearState::Walking:
			break;

		case ENearState::Dodging:
			Entry.At = Entry.At + Entry.Away * DodgeSpeed * DeltaTime;
			Entry.Facing = Entry.Away.Rotation();
			Entry.Pace = DodgeSpeed;
			Entry.Left -= DeltaTime;
			if (Entry.Left <= 0.0)
			{
				Entry.State = ENearState::Returning;
			}
			break;

		case ENearState::Reacting:
			if (!AsCrowd->IsReacting())
			{
				// Up again, where they got up: on their own feet from there.
				AsCrowd->SetCrowdMode(EDreamCityPersonMode::Walking);
				Entry.State = ENearState::Returning;
				Entry.Was = Here;
				Entry.At = Here;
				Entry.Facing = Feet.Rotator();
				Entry.Pace = 0.0f;
			}
			break;

		case ENearState::Returning:
		{
			// Back to the nearest walkway, to the side of it they come from, as far as there is room: by a way found, where one
			// can be, from as far as WayBackReach; else straight there from near enough.
			const bool bWays = CanFindWays();
			const FDreamCityWalkPoint Found = Walks.FindNearest(Here, bWays ? FMath::Max(double(WayBackReach), FindWayWithin) : FindWayWithin);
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
			FVector Toward = Target;
			if (bWays)
			{
				Entry.WayAge += DeltaTime;
				if (Entry.WayBack.IsEmpty() || Entry.WayAge > WayAgain || FVector::Dist(Entry.WayTo, Target) > WayMoved)
				{
					Entry.WayBack.Reset();
					Entry.WayStep = 0;
					Entry.WayAge = 0.0;
					Entry.WayTo = Target;
					if (!FindWay(Here, Target, Entry.WayBack, IsKeyholder(Person.Number)))
					{
						Entry.WayBack.Reset();
					}
				}
				// On past the points of it come to; its last done with, straight to the walkway.
				while (Entry.WayBack.IsValidIndex(Entry.WayStep) && FVector::Dist2D(Here, Entry.WayBack[Entry.WayStep]) < WayPointReached)
				{
					++Entry.WayStep;
				}
				if (Entry.WayBack.IsValidIndex(Entry.WayStep))
				{
					Toward = Entry.WayBack[Entry.WayStep];
				}
				else if (Entry.WayBack.IsEmpty() && ToTarget.Size2D() > FindWayWithin)
				{
					// No way back from this far: they stay, and go once nobody sees them.
					Entry.Pace = 0.0f;
					if (!DreamCity::Agents::IsSeen(Here, Radius, Viewers, ViewDistance) && DreamCity::Agents::NearestViewer(Here, Viewers) > ActorRadius * 1.2)
					{
						Gone.Add(Slot);
					}
					break;
				}
			}
			const FVector ToToward = Toward - Here;
			const FVector Step = ToToward.GetSafeNormal2D() * FMath::Min(double(WalkSpeed) * DeltaTime, ToToward.Size2D());
			Entry.At = Here + Step + FVector(0.0, 0.0, ToToward.Z * FMath::Min(Step.Size() / FMath::Max(ToToward.Size2D(), 1.0), 1.0));
			Entry.Facing = ToToward.GetSafeNormal2D().Rotation();
			Entry.Pace = WalkSpeed;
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

void UDreamCityCrowdComponent::PlaceNear(const double Alpha)
{
	using namespace DreamCityCrowdComponentPrivate;
	const TDreamCityAgentPool<FDreamCityPerson>& Crowd = Sim->GetPeople();
	for (int32 Slot = 0; Slot < Near.Num(); ++Slot)
	{
		const FNear& Entry = Near[Slot];
		IDreamCityCrowdPerson* AsCrowd = AsPerson(Entry.Actor.Get());
		if (!AsCrowd || !Crowd.IsAlive(Slot) || Entry.State == ENearState::Reacting)
		{
			continue;
		}
		// Fading, dropping frames -- drawn as they stood, not moved -- and in step with everyone (Life.md, Profiles).
		const FVector2f Faded = FadeOf(Entry.Number);
		AsCrowd->SetCrowdFade(Faded.X, Faded.Y);
		const bool bGlitch = Glitching.Contains(Entry.Number);
		AsCrowd->SetCrowdGlitch(bGlitch);
		if (bGlitch)
		{
			continue;
		}
		AsCrowd->SetCrowdGait(GaitDistance());
		if (Entry.State == ENearState::Walking)
		{
			PlaceWalking(Slot, *AsCrowd, Alpha);
			continue;
		}
		AsCrowd->SetCrowdWalk(FTransform(Entry.Facing, FMath::Lerp(Entry.Was, Entry.At, Alpha)), Entry.Pace, false);
	}
}

void UDreamCityCrowdComponent::PlaceWalking(const int32 Slot, IDreamCityCrowdPerson& AsCrowd, const double Alpha)
{
	const FDreamCityPerson& Person = Sim->GetPeople()[Slot];
	const EDreamCityAtSpot Stage = Person.AtSpot.Stage;
	const FSeat* At = Stage == EDreamCityAtSpot::Settling || Stage == EDreamCityAtSpot::There || Stage == EDreamCityAtSpot::Rising ? Seated.Find(Person.Number) : nullptr;
	const FDreamCityPersonPose* Pose = At ? PoseOf(Person.Kind, At->Kind) : nullptr;
	const uint8 ReactionPose = ReactionPoseOf(Person.Number);
	// In the rain, their umbrella open in their hand where they carry one (Life.md, Rain).
	const int32 Carried = KindUmbrellas.IsValidIndex(Person.Kind) ? KindUmbrellas[Person.Kind] : INDEX_NONE;
	UStaticMesh* Held = Carried != INDEX_NONE && IsValid(UmbrellaMeshes[Carried]) && CarriesUmbrella(Person, At ? 0 : ReactionPose) ? UmbrellaMeshes[Carried]->GetStaticMesh() : nullptr;
	AsCrowd.SetCrowdUmbrella(Held, KindUmbrellaSockets.IsValidIndex(Person.Kind) ? KindUmbrellaSockets[Person.Kind] : NAME_None,
		KindUmbrellaPoses.IsValidIndex(Person.Kind) ? KindUmbrellaPoses[Person.Kind].Get() : nullptr);
	// Standing, facing what their behaviour has them look at, or what they look on at or call in.
	const double Speed = Sim->WalkingSpeedOf(Person);
	FTransform Feet = Sim->TransformOf(Slot, Alpha);
	const FVector* Toward = FacingToward.Find(Person.Number);
	Toward = Toward ? Toward : ReactionLookedAt(Person.Number);
	if (Toward && Speed < 1.0)
	{
		const FVector Way = (*Toward - Feet.GetLocation()).GetSafeNormal2D();
		Feet.SetRotation(Way.IsNearlyZero() ? Feet.GetRotation() : Way.ToOrientationQuat());
	}
	// At no point, reacting to a stimulus: their kind's pose for it, running, cowering or a phone up (Life.md, Reactions).
	const FName Reacting = At ? NAME_None : ReactionPoseKind(ReactionPose);
	if (!Reacting.IsNone())
	{
		const FDreamCityPersonPose* As = PoseOf(Person.Kind, Reacting);
		AsCrowd.SetCrowdPose(As ? As->Loop.Get() : nullptr, true);
		const bool bRuns = Reacting == TEXT("run");
		AsCrowd.SetCrowdWalk(Feet, bRuns ? float(Speed) : 0.0f, !bRuns);
		return;
	}
	UAnimSequenceBase* Play = !Pose ? nullptr : Stage == EDreamCityAtSpot::Settling && Pose->Enter ? Pose->Enter.Get()
		: Stage == EDreamCityAtSpot::Rising && Pose->Leave ? Pose->Leave.Get() : Pose->Loop.Get();
	AsCrowd.SetCrowdPose(Play, Play && Play == Pose->Loop.Get());
	if (At && !Play)
	{
		// No way to be there: stood by it, where they step onto it, facing as it does.
		AsCrowd.SetCrowdWalk(FTransform(Person.AtSpot.Point.GetRotation(), Person.AtSpot.Way), 0.0f, false);
		return;
	}
	AsCrowd.SetCrowdWalk(Feet, float(Speed), Person.bWaiting);
}

bool UDreamCityCrowdComponent::CanFindWays() const
{
	if (FindWayBack)
	{
		return true;
	}
	UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	return Navigation && Navigation->GetDefaultNavDataInstance(FNavigationSystem::DontCreate) != nullptr;
}

bool UDreamCityCrowdComponent::FindWay(const FVector& From, const FVector& To, TArray<FVector>& OutWay, const bool bKeyholder) const
{
	if (FindWayBack)
	{
		return FindWayBack(From, To, OutWay) && !OutWay.IsEmpty();
	}
	UWorld* World = GetWorld();
	UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	if (!Navigation || !World)
	{
		return false;
	}
	// No way found from about here to about there a moment ago, and the navigation round it as it was: none still.
	if (!MarksFrom.IsValid())
	{
		if (UDreamCityNavigationSubsystem* Marking = UDreamCityNavigationSubsystem::Get(this))
		{
			MarksFrom = Marking;
			MarksHearing = Marking->OnMarksChanged.AddWeakLambda(this, [this](const FBox& Where) { NoWays.Forget(Where, WayBackReach); });
		}
	}
	const double Now = World->GetTimeSeconds();
	if (NoWays.Knows(From, To, Now))
	{
		return false;
	}
	// Of pieces of the mesh no way joins: none, nothing searched (Navigation.md, What reaches what).
	if (const UDreamCityReachSubsystem* Reach = UDreamCityReachSubsystem::Get(this); Reach && !Reach->MayReach(From, To))
	{
		NoWays.Remember(From, To, Now);
		return false;
	}
	// As the public walks: through no locked door (Navigation.md, Doors), but a keyholder's -- a shop's staff at work; a short
	// search, of the crowd's own budget.
	const UNavigationPath* Path = Navigation->FindPathToLocationSynchronously(World, From, To, nullptr, DreamCity::Navigation::FilterFor(bKeyholder, /*bCrowd*/ true));
	if (!Path || !Path->IsValid() || Path->IsPartial() || Path->PathPoints.Num() < 2)
	{
		NoWays.Remember(From, To, Now);
		return false;
	}
	OutWay = Path->PathPoints;
	return true;
}

void UDreamCityCrowdComponent::Draw(const double Alpha)
{
	DREAMCITY_SCOPE(STAT_DreamCityCrowdDraw);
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
			PutUmbrellaAway(Instance);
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
				PlacedData[Person.Kind].AddZeroed(CustomFloats);
			}
			else
			{
				Instance.Instance = Spare[Person.Kind].Pop(EAllowShrinking::No);
			}
		}
		// Dropping frames: drawn as they stood as it began, and said to (Life.md, Profiles).
		float* Data = PlacedData[Instance.Kind].GetData() + Instance.Instance * CustomFloats;
		if (Glitching.Contains(Person.Number) && Placed[Instance.Kind][Instance.Instance].GetLocation().Z > Hidden.GetLocation().Z * 0.5)
		{
			Data[5] = 1.0f;
			return;
		}
		const FVector2f Faded = FadeOf(Person.Number);
		Data[3] = Faded.X;
		Data[4] = Faded.Y;
		Data[5] = 0.0f;
		// At a point, sitting, leaning or lying: at it, as its material's frame for that has the body, else made to look so.
		// Reacting to a stimulus and at no point: as they react -- running, cowering, a phone up (Life.md, Reactions).
		const uint8 AtPose = FDreamCityCrowdSim::PoseOf(Person);
		const uint8 Pose = AtPose > 0 ? AtPose : ReactionPoseOf(Person.Number);
		const bool bMoving = Pose == 0 || ReactionPoseKind(Pose) == TEXT("run");
		const FTransform At = Sim->TransformOf(Slot, Alpha);
		Placed[Instance.Kind][Instance.Instance] = Pose > MeshPoses[Instance.Kind] ? PlaceholderPose(Instance.Kind, Pose, At, Person) : MeshPlacements[Instance.Kind] * At;
		// In the rain, their umbrella held up with them, and their pose said to be under it (Life.md, Rain).
		const bool bUmbrella = CarriesUmbrella(Person, Pose);
		// How far they walked, for the walk their material plays; with the gait synced, by the crowd's one walk clock.
		const double Gait = GaitDistance();
		Data[0] = float(FMath::Fmod(Gait >= 0.0 ? Gait : Person.Walked, WalkedWraps));
		Data[1] = bMoving ? float(Sim->WalkingSpeedOf(Person)) : 0.0f;
		Data[2] = float(Pose + (bUmbrella ? UmbrellaPoseCode : 0));
		if (!bUmbrella)
		{
			PutUmbrellaAway(Instance);
			return;
		}
		const int32 Carried = KindUmbrellas[Instance.Kind];
		if (Instance.Umbrella == INDEX_NONE)
		{
			Instance.Umbrella = UmbrellaSpare[Carried].IsEmpty() ? UmbrellaPlaced[Carried].Add(Hidden) : UmbrellaSpare[Carried].Pop(EAllowShrinking::No);
		}
		UmbrellaPlaced[Carried][Instance.Umbrella] = FTransform(UmbrellaHeld + FVector(0.0, 0.0, MeshHeights[Instance.Kind] * UmbrellaHeight)) * At;
	});
	for (int32 Carried = 0; Carried < UmbrellaMeshes.Num(); ++Carried)
	{
		UInstancedStaticMeshComponent* Mesh = UmbrellaMeshes[Carried];
		if (!IsValid(Mesh))
		{
			continue;
		}
		while (Mesh->GetInstanceCount() < UmbrellaPlaced[Carried].Num())
		{
			Mesh->AddInstance(Hidden, /*bWorldSpace*/ true);
		}
		int32 First = INDEX_NONE;
		int32 Last = INDEX_NONE;
		if (DreamCity::Agents::ChangedRange(UmbrellaPlaced[Carried], UmbrellaSent[Carried], First, Last))
		{
			Mesh->BatchUpdateInstancesTransforms(First, TArrayView<const FTransform>(UmbrellaPlaced[Carried].GetData() + First, Last - First + 1), /*bWorldSpace*/ true,
				/*bMarkRenderStateDirty*/ true, /*bTeleport*/ false);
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
		SentData.SetNum(PlacedData.Num());
		int32 First = INDEX_NONE;
		int32 Last = INDEX_NONE;
		const bool bMoved = DreamCity::Agents::ChangedRange(Placed[Kind], Sent[Kind], First, Last);
		if (bMoved)
		{
			Mesh->BatchUpdateInstancesTransforms(First, TArrayView<const FTransform>(Placed[Kind].GetData() + First, Last - First + 1), /*bWorldSpace*/ true,
				/*bMarkRenderStateDirty*/ false, /*bTeleport*/ false);
		}
		int32 DataFirst = INDEX_NONE;
		int32 DataLast = INDEX_NONE;
		if (DreamCity::Agents::ChangedRange(PlacedData[Kind], SentData[Kind], CustomFloats, DataFirst, DataLast))
		{
			Mesh->SetCustomData(DataFirst, DataLast, TConstArrayView<float>(PlacedData[Kind].GetData() + DataFirst * CustomFloats, (DataLast - DataFirst + 1) * CustomFloats),
				/*bMarkRenderStateDirty*/ true);
		}
		else if (bMoved)
		{
			Mesh->MarkRenderStateDirty();
		}
	}
}

const FDreamCityPersonPose* UDreamCityCrowdComponent::PoseOf(const int32 Kind, const FName SpotKind) const
{
	const int32 Type = KindTypes.IsValidIndex(Kind) ? KindTypes[Kind] : INDEX_NONE;
	const auto Of = [SpotKind](const TArray<FDreamCityPersonPose>& Given)
	{
		return Given.FindByPredicate([SpotKind](const FDreamCityPersonPose& Each) { return Each.Kind == SpotKind && Each.Loop; });
	};
	// The type's own, else the crowd's.
	const FDreamCityPersonPose* Pose = Types.IsValidIndex(Type) ? Of(Types[Type].Poses) : nullptr;
	Pose = Pose ? Pose : Of(Poses);
	if (!Pose && !SaidNoPose.Contains(TPair<int32, FName>(Kind, SpotKind)))
	{
		SaidNoPose.Add(TPair<int32, FName>(Kind, SpotKind));
		UE_LOG(LogDreamCityAgents, Display, TEXT("DCI1007: %s's people of %s have no pose for a %s near the players: they stand by it"), *GetPathName(),
			Types.IsValidIndex(Type) ? (Types[Type].Name.IsNone() ? *FString::Printf(TEXT("type %d"), Type) : *Types[Type].Name.ToString()) : TEXT("the plain figure"),
			*SpotKind.ToString());
	}
	return Pose;
}

FTransform UDreamCityCrowdComponent::PlaceholderPose(const int32 Kind, const uint8 Pose, const FTransform& At, const FDreamCityPerson& Person) const
{
	const double Height = MeshHeights.IsValidIndex(Kind) ? MeshHeights[Kind] * MeshPlacements[Kind].GetScale3D().Z : 175.0;
	const double Radius = Sim && Sim->GetKinds().IsValidIndex(Kind) ? Sim->GetKinds()[Kind].Radius : 25.0;
	switch (Pose)
	{
	case 1:
		// Sat: a little lower, on the seat.
		return MeshPlacements[Kind] * FTransform(FQuat::Identity, FVector::ZeroVector, FVector(1.0, 1.0, 0.6)) * At;
	case 2:
	{
		// Leant: stood on the ground before what they lean on, their back to it.
		const double Down = At.GetLocation().Z - Person.AtSpot.Way.Z;
		return MeshPlacements[Kind] * FTransform(FVector(Radius, 0.0, -Down)) * At;
	}
	case 3:
		// Lying: laid flat along the way their head is, their middle at the point, on it.
		return MeshPlacements[Kind] * FTransform(FQuat(FVector::YAxisVector, UE_DOUBLE_HALF_PI)) * FTransform(FVector(-Height * 0.5, 0.0, Radius)) * At;
	case 5:
		// Cowering: down low where they stand.
		return MeshPlacements[Kind] * FTransform(FQuat::Identity, FVector::ZeroVector, FVector(1.1, 1.1, 0.55)) * At;
	default:
		return MeshPlacements[Kind] * At;
	}
}

void UDreamCityCrowdComponent::OnRegister()
{
	Super::OnRegister();
	if (UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this))
	{
		Agents->AddAgents(this);
		Hearing = Agents->OnAgentEvent.AddUObject(this, &UDreamCityCrowdComponent::HearEvent);
	}
	// Its people walking stir a few of the fallen leaves at their feet, those within 10 m of the view.
	if (const UWorld* World = GetWorld())
	{
		StirName = FName(*FString::Printf(TEXT("Crowd_%u"), GetUniqueID()));
		const TWeakObjectPtr<UDreamCityCrowdComponent> Weak(this);
		DreamCity::Leaves::AddStirSource(World, StirName, [Weak](const UWorld&, const FVector& View, const double Radius, TArray<FDreamCityStir>& Out)
		{
			const UDreamCityCrowdComponent* Crowd = Weak.Get();
			const FDreamCityCrowdSim* Sim = Crowd ? Crowd->GetSim() : nullptr;
			if (!Sim)
			{
				return;
			}
			const double Near = FMath::Min(Radius, 1000.0);
			const uint64 Of = static_cast<uint64>(Crowd->GetUniqueID()) << 32;
			Sim->GetPeople().ForEach([Sim, &View, Near, &Out, Of](const int32 Slot, const FDreamCityPerson& Person)
			{
				if (Person.Speed <= 10.0)
				{
					return;
				}
				const FTransform Place = Sim->TransformOf(Slot, 1.0);
				if (FVector::DistSquaredXY(Place.GetLocation(), View) > Near * Near)
				{
					return;
				}
				FDreamCityStir& Stir = Out.AddDefaulted_GetRef();
				Stir.At = Place.GetLocation();
				Stir.Velocity = Place.GetUnitAxis(EAxis::X) * Person.Speed;
				Stir.Strength = 1.0f;
				Stir.Kind = EDreamCityStirKind::Person;
				Stir.Key = Of | static_cast<uint32>(Slot);
			});
		});
		// And tread on the ground round the player (DreamCity::Trails), by the same name.
		DreamCity::CrowdTrails::Add(*this, StirName);
	}
	// The blockades kept to as the regions open and shut.
	RegionsHearing = DreamCity::Regions::OnChanged().AddWeakLambda(this, [this](const UWorld& Changed)
	{
		if (&Changed == GetWorld())
		{
			ShutBlockades();
		}
	});
}

void UDreamCityCrowdComponent::OnUnregister()
{
	DreamCity::Leaves::RemoveStirSource(GetWorld(), StirName);
	DreamCity::CrowdTrails::Remove(GetWorld(), StirName);
	DreamCity::Regions::OnChanged().Remove(RegionsHearing);
	RegionsHearing.Reset();
	if (UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this))
	{
		Agents->RemoveAgents(this);
		Agents->OnAgentEvent.Remove(Hearing);
	}
	Hearing.Reset();
	if (UDreamCityInteractionSubsystem* Interaction = SpotLostFrom.Get())
	{
		Interaction->OnSpotLost.Remove(SpotLostHearing);
	}
	SpotLostHearing.Reset();
	SpotLostFrom.Reset();
	if (UDreamCityNavigationSubsystem* Marking = MarksFrom.Get())
	{
		Marking->OnMarksChanged.Remove(MarksHearing);
	}
	MarksHearing.Reset();
	MarksFrom.Reset();
	NoWays = FDreamCityNoWays();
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

bool UDreamCityCrowdComponent::HasBehaviours() const
{
	return Behaviour.IsValid() || People.ContainsByPredicate([](const FDreamCityPersonType& Type) { return Type.Behaviour.IsValid(); });
}

const FStateTreeReference* UDreamCityCrowdComponent::BehaviourOf(const int32 Kind) const
{
	const int32 Type = KindTypes.IsValidIndex(Kind) ? KindTypes[Kind] : INDEX_NONE;
	if (Types.IsValidIndex(Type) && Types[Type].Behaviour.IsValid())
	{
		return &Types[Type].Behaviour;
	}
	return Behaviour.IsValid() ? &Behaviour : nullptr;
}

void UDreamCityCrowdComponent::InstallPolicy()
{
	if (!Sim)
	{
		return;
	}
	if (HasBehaviours())
	{
		Sim->SetPolicy(MakeShared<FDreamCityPersonBehaviourPolicy>(this, Policy));
	}
	else
	{
		Sim->SetPolicy(Policy);
	}
}

const FDreamCityPerson* UDreamCityCrowdComponent::FindPerson(const int32 Number) const
{
	const int32* Slot = SlotsByNumber.Find(Number);
	if (!Slot || !Sim || !Sim->GetPeople().IsAlive(*Slot))
	{
		return nullptr;
	}
	const FDreamCityPerson& Person = Sim->GetPeople()[*Slot];
	return int32(Person.Number) == Number ? &Person : nullptr;
}

EDreamCityWalkPlace UDreamCityCrowdComponent::WalkPlaceOf(const int32 Number) const
{
	const FDreamCityPerson* Person = FindPerson(Number);
	if (!Person || Person->bExternal)
	{
		return EDreamCityWalkPlace::Off;
	}
	if (Person->bWaiting)
	{
		return EDreamCityWalkPlace::Waiting;
	}
	switch (Sim->GetWalks().GetEdges()[Person->Place.Edge].Kind)
	{
	case EDreamCityWalkwayKind::Crossing:
		return EDreamCityWalkPlace::OnCrossing;
	case EDreamCityWalkwayKind::Jaywalk:
		return EDreamCityWalkPlace::Jaywalking;
	default:
		return EDreamCityWalkPlace::OnSidewalk;
	}
}

FDreamCityAgent UDreamCityCrowdComponent::AgentOf(const int32 Slot, const FDreamCityPerson& Person) const
{
	FDreamCityAgent Agent;
	Agent.Kind = EDreamCityAgentKind::Person;
	Agent.Number = int32(Person.Number);
	Agent.Type = KindTypes.IsValidIndex(Person.Kind) ? KindTypes[Person.Kind] : INDEX_NONE;
	Agent.Speed = float(Person.Speed);
	Agent.Standing = float(Person.Standing);
	const FNear* Entry = Near.IsValidIndex(Slot) && Near[Slot].Number == Person.Number && Near[Slot].Actor.IsValid() ? &Near[Slot] : nullptr;
	const IDreamCityCrowdPerson* AsCrowd = Entry ? Cast<IDreamCityCrowdPerson>(Entry->Actor.Get()) : nullptr;
	const FTransform Place = Person.bExternal && AsCrowd ? AsCrowd->GetCrowdFeet() : Sim->TransformOf(Slot, 1.0);
	Agent.Location = Place.GetLocation();
	Agent.Forward = Place.GetUnitAxis(EAxis::X);
	Agent.Tier = !Entry ? EDreamCityTier::Far : Entry->State == ENearState::Reacting ? EDreamCityTier::Body : EDreamCityTier::Near;
	return Agent;
}

AActor* UDreamCityCrowdComponent::ActorOf(const int32 Slot, const FDreamCityPerson& Person) const
{
	return Near.IsValidIndex(Slot) && Near[Slot].Number == Person.Number ? Near[Slot].Actor.Get() : nullptr;
}

FDreamCityBrain* UDreamCityCrowdComponent::BrainFor(const FDreamCityPerson& Person)
{
	const int32 Number = int32(Person.Number);
	if (FDreamCityBrain* Found = Brains.Find(Number))
	{
		return Found;
	}
	const FStateTreeReference* Of = BehaviourOf(Person.Kind);
	if (!Of || !Sim || Unstarted.Contains(Number))
	{
		return nullptr;
	}
	// One just made, or come to the end of a walkway before their behaviour ran: as they are on it.
	FDreamCityAgent Agent;
	Agent.Number = Number;
	Agent.Type = KindTypes.IsValidIndex(Person.Kind) ? KindTypes[Person.Kind] : INDEX_NONE;
	FVector Facing = FVector::ForwardVector;
	Agent.Location = Sim->LocationOf(Person.Place, &Facing);
	Agent.Forward = Facing;
	Agent.Speed = float(Person.Speed);
	FDreamCityBrain* Started = Brains.Start(Agent, nullptr, *Of, Sim->GetTime());
	if (!Started)
	{
		Unstarted.Add(Number);
	}
	return Started;
}

bool UDreamCityCrowdComponent::ChooseWayByBehaviour(const FDreamCityCrowdSim& Crowd, const FDreamCityWayChoice& Choice, FDreamCityRandom& Random, int32& OutWay)
{
	// Running from a stimulus, or keeping out of its way: away from it, whatever else would have them go.
	if (ReactionWayAway(Choice, OutWay))
	{
		return true;
	}
	FDreamCityBrain* Brain = Choice.Person ? BrainFor(*Choice.Person) : nullptr;
	if (!Brain)
	{
		return false;
	}
	FVector From;
	if (DreamCity::Crowd::FleesFrom(Brain->Mind, From))
	{
		OutWay = DreamCity::Crowd::ChooseWayAway(Crowd, Choice, From);
		return true;
	}
	const FDreamCityWayRule* Rule = Brain->Mind.FindRule<FDreamCityWayRule>();
	if (!Rule)
	{
		return false;
	}
	if (Rule->Mode != EDreamCityWayMode::Ask)
	{
		return DreamCity::Crowd::ChooseWay(Crowd, Choice, Random, *Rule, OutWay);
	}
	const FInstancedStruct Answer = Brains.Ask(*Brain, DreamCity::Tags::DecideWay, FConstStructView::Make(DreamCity::Crowd::MakeQuestion(Crowd, Choice)), Crowd.GetTime());
	const FDreamCityWayAnswer* Given = Answer.GetPtr<FDreamCityWayAnswer>();
	if (!Given)
	{
		return false;
	}
	OutWay = DreamCity::Crowd::WayOfAnswer(Crowd, Choice, *Given);
	return true;
}

bool UDreamCityCrowdComponent::CrossByBehaviour(const FDreamCityCrowdSim& Crowd, const FDreamCityCrossChoice& Choice, bool& bOutCross)
{
	FDreamCityBrain* Brain = Choice.Person ? BrainFor(*Choice.Person) : nullptr;
	const FDreamCityCrossRule* Rule = Brain ? Brain->Mind.FindRule<FDreamCityCrossRule>() : nullptr;
	if (!Rule)
	{
		return false;
	}
	if (Rule->When != EDreamCityCrossWhen::Ask)
	{
		return DreamCity::Crowd::Cross(Choice, *Rule, bOutCross);
	}
	const FInstancedStruct Answer = Brains.Ask(*Brain, DreamCity::Tags::DecideCross, FConstStructView::Make(DreamCity::Crowd::MakeQuestion(Choice)), Crowd.GetTime());
	const FDreamCityCrossAnswer* Given = Answer.GetPtr<FDreamCityCrossAnswer>();
	if (!Given)
	{
		return false;
	}
	bOutCross = Given->bCross;
	return true;
}

bool UDreamCityCrowdComponent::TakeHitByBehaviour(const FDreamCityHitChoice& Choice, TOptional<EDreamCityHit>& OutHit)
{
	FDreamCityBrain* Brain = Choice.Person ? Brains.Find(int32(Choice.Person->Number)) : nullptr;
	const FDreamCityHitRule* Rule = Brain ? Brain->Mind.FindRule<FDreamCityHitRule>() : nullptr;
	if (!Rule)
	{
		return false;
	}
	if (Rule->Response != EDreamCityHitResponse::Ask)
	{
		return DreamCity::Crowd::TakeHit(Choice, *Rule, OutHit);
	}
	const FInstancedStruct Answer = Brains.Ask(*Brain, DreamCity::Tags::DecideTakeHit, FConstStructView::Make(DreamCity::Crowd::MakeQuestion(Choice)), Sim ? Sim->GetTime() : 0.0);
	const FDreamCityTakeHitAnswer* Given = Answer.GetPtr<FDreamCityTakeHitAnswer>();
	if (!Given)
	{
		return false;
	}
	OutHit = Given->bIgnore ? TOptional<EDreamCityHit>() : TOptional<EDreamCityHit>(Given->Grade);
	return true;
}

bool UDreamCityCrowdComponent::DodgeByBehaviour(const FDreamCityDodgeChoice& Choice, bool& bOutDodge)
{
	FDreamCityBrain* Brain = Choice.Person ? Brains.Find(int32(Choice.Person->Number)) : nullptr;
	const FDreamCityDodgeRule* Rule = Brain ? Brain->Mind.FindRule<FDreamCityDodgeRule>() : nullptr;
	if (!Rule)
	{
		return false;
	}
	if (Rule->Dodge != EDreamCityDodgeWhen::Ask)
	{
		return DreamCity::Crowd::Dodge(Choice, *Rule, bOutDodge);
	}
	const FInstancedStruct Answer = Brains.Ask(*Brain, DreamCity::Tags::DecideDodge, FConstStructView::Make(DreamCity::Crowd::MakeQuestion(Choice)), Sim ? Sim->GetTime() : 0.0);
	const FDreamCityDodgeAnswer* Given = Answer.GetPtr<FDreamCityDodgeAnswer>();
	if (!Given)
	{
		return false;
	}
	bOutDodge = Given->bDodge;
	return true;
}

bool UDreamCityCrowdComponent::ChooseReactionByBehaviour(const FDreamCityReactionChoice& Choice, EDreamCityStimulusReaction& OutReaction)
{
	FDreamCityBrain* Brain = Choice.Person ? Brains.Find(int32(Choice.Person->Number)) : nullptr;
	const FDreamCityReactRule* Rule = Brain ? Brain->Mind.FindRule<FDreamCityReactRule>() : nullptr;
	if (!Rule || Rule->Response != EDreamCityStimulusResponse::Ask || !Choice.Stimulus)
	{
		return false;
	}
	FDreamCityReactQuestion Question;
	Question.Stimulus = Choice.Stimulus->Tag;
	Question.Incident = Choice.Stimulus->Incident;
	Question.Origin = Choice.Stimulus->Origin;
	Question.Tier = Choice.Tier;
	Question.Felt = Choice.Felt;
	Question.Distance = float(Choice.Distance);
	Question.Reaction = Choice.Reaction;
	const FInstancedStruct Answer = Brains.Ask(*Brain, DreamCity::Tags::DecideReact, FConstStructView::Make(Question), Sim ? Sim->GetTime() : 0.0);
	const FDreamCityReactAnswer* Given = Answer.GetPtr<FDreamCityReactAnswer>();
	if (!Given)
	{
		return false;
	}
	OutReaction = Given->Reaction;
	return true;
}

UAnimSequenceBase* UDreamCityCrowdComponent::ReactionPoseAnimation(const int32 Number, const FName Kind) const
{
	const FDreamCityPerson* Person = FindPerson(Number);
	const FDreamCityPersonPose* Pose = Person ? PoseOf(Person->Kind, Kind) : nullptr;
	return Pose ? Pose->Loop.Get() : nullptr;
}

void UDreamCityCrowdComponent::FaceToward(const int32 Number, const TOptional<FVector>& Where)
{
	if (Where.IsSet())
	{
		FacingToward.Add(uint32(Number), Where.GetValue());
	}
	else
	{
		FacingToward.Remove(uint32(Number));
	}
}

bool UDreamCityCrowdComponent::ReactsOfTheirOwn(const FDreamCityPerson& Person)
{
	const FDreamCityBrain* Brain = Brains.Find(int32(Person.Number));
	const FDreamCityHitRule* Rule = Brain ? Brain->Mind.FindRule<FDreamCityHitRule>() : nullptr;
	return !Rule || Rule->bReactOfTheirOwn;
}

void UDreamCityCrowdComponent::Think(const TConstArrayView<FDreamCityViewer> Viewers)
{
	DREAMCITY_SCOPE(STAT_DreamCityBehaviours);
	if (!Sim || (Brains.Num() == 0 && !HasBehaviours()))
	{
		return;
	}
	++ThinkSteps;
	const double Now = Sim->GetTime();
	const TDreamCityAgentPool<FDreamCityPerson>& Crowd = Sim->GetPeople();
	SlotsByNumber.Reset();
	Crowd.ForEach([this](const int32 Slot, const FDreamCityPerson& Person) { SlotsByNumber.Add(int32(Person.Number), Slot); });
	// The behaviours of those who went end; a newcomer's starts; each runs when its turn comes.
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
	Crowd.ForEach([&](const int32 Slot, const FDreamCityPerson& Person)
	{
		FDreamCityBrain* Brain = BrainFor(Person);
		if (!Brain)
		{
			return;
		}
		const FDreamCityAgent Agent = AgentOf(Slot, Person);
		Brain->Agent.Location = Agent.Location;
		Brain->Agent.Forward = Agent.Forward;
		Brain->Agent.Speed = Agent.Speed;
		Brain->Agent.Tier = Agent.Tier;
		Brain->Agent.Standing = Agent.Standing;
		Brain->Actor = ActorOf(Slot, Person);
		// Out of the active areas, as many times less often again as they walk.
		const int32 Every = Person.Every > 1 ? (FarEvery >= MAX_int32 / Person.Every ? MAX_int32 : FarEvery * Person.Every) : FarEvery;
		if (FDreamCityBrains::IsTurnOf(*Brain, ThinkSteps, Every))
		{
			Brains.Think(*Brain, Now);
		}
	});
	// What their rules say, from the next step on; told once all are read, as telling may ask them again.
	TArray<TPair<FDreamCityAgentHandle, FDreamCityPersonOrders>> Orders;
	struct FGoal
	{
		FDreamCityAgentHandle Handle;
		uint32 Number = 0;
		int32 Place = INDEX_NONE;
		bool bEnter = false;
	};
	TArray<FGoal> Goals;
	Brains.ForEach([&](FDreamCityBrain& Brain)
	{
		const int32* Slot = SlotsByNumber.Find(Brain.Agent.Number);
		if (!Slot || !Brain.TakeChanges())
		{
			return;
		}
		FDreamCityPersonOrders Told = DreamCity::Crowd::OrdersOf(Brain.Mind);
		if (Brain.Mind.HasOrder<FDreamCityTurnBackOrder>())
		{
			Told.TurnBack = ++TurnBacks == 0 ? ++TurnBacks : TurnBacks;
		}
		Brain.Mind.Once.Reset();
		Orders.Emplace(Crowd.HandleOf(*Slot), Told);
		// Following their routine, any goal of their behaviour's set aside: their day sends them (TendTrips).
		const FDreamCityGoalRule* Goal = Brain.Mind.FindRule<FDreamCityFollowRoutineRule>() ? nullptr : Brain.Mind.FindRule<FDreamCityGoalRule>();
		Goals.Add({ Crowd.HandleOf(*Slot), uint32(Brain.Agent.Number), Goal ? Goal->Place : INDEX_NONE, Goal && Goal->bEnter });
	});
	for (const TPair<FDreamCityAgentHandle, FDreamCityPersonOrders>& Each : Orders)
	{
		// What their behaviour orders, a reaction's laid over it (Life.md, Reactions).
		const FDreamCityPerson* Ordered = Sim->GetPeople().Find(Each.Key);
		if (!Ordered)
		{
			continue;
		}
		if (const FDreamCityPersonOrders* Was = BehaviourOrders.Find(Ordered->Number); Was && Was->TurnBack != Each.Value.TurnBack)
		{
			TurnsKept.Remove(Ordered->Number);
		}
		BehaviourOrders.Add(Ordered->Number, Each.Value);
		Sim->SetOrders(Each.Key, OrdersWith(Ordered->Number, Each.Value));
	}
	// Where their rules send them: on their way there as the rule is set, and back to walking on, or to the crowd's own trips,
	// as it is taken away.
	for (const FGoal& Each : Goals)
	{
		FTrip* Trip = TripsByNumber.Find(Each.Number);
		if (!FindPlace(Each.Place))
		{
			if (Trip && Trip->bByBehaviour)
			{
				Sim->ClearGoal(Each.Handle);
				TripsByNumber.Remove(Each.Number);
				LetGoOf(Each.Number);
			}
			continue;
		}
		if (Trip && Trip->bByBehaviour && Trip->Place == Each.Place)
		{
			continue;
		}
		const FDreamCityPlace& Place = PlaceAt(Each.Place);
		if (const FHeldSpot* Held = Holding.Find(Each.Number); Held && Held->Place != Each.Place)
		{
			LetGoOf(Each.Number);
		}
		FTrip& Made = TripsByNumber.Add(Each.Number);
		Made.Place = Each.Place;
		Made.bByBehaviour = true;
		Made.bEnter = Each.bEnter;
		Sim->SetGoal(Each.Handle, Place.WalkEdge, Place.WalkDistance);
	}
	TGuardValue<bool> Telling(bFlushing, true);
	Brains.Flush();
}

double UDreamCityCrowdComponent::HourNow() const
{
	const UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this);
	return Agents ? Agents->GetHourOfDay() : 12.0;
}

int32 UDreamCityCrowdComponent::ChoosePlace(const FName Goal, const FName Story, const FVector& From, FDreamCityRandom& Random, const double MaxDistance) const
{
	if (!Places)
	{
		return INDEX_NONE;
	}
	if (!Story.IsNone())
	{
		return Places->Choose(Places->OfStory(Story), From, Random, false, 0.0, TNumericLimits<double>::Max(), 1);
	}
	TArray<int32> Candidates;
	PlacesForGoal(Goal, Candidates);
	return ChooseAmong(Candidates, From, Random, 0.0, MaxDistance, 8);
}

const FDreamCityPlace* UDreamCityCrowdComponent::FindPlace(const int32 Place) const
{
	if (!Places || Place < 0)
	{
		return nullptr;
	}
	const int32 Base = Places->GetPlaces().Num();
	if (Place < Base)
	{
		return &Places->GetPlaces()[Place];
	}
	return SpotPlaces.IsValidIndex(Place - Base) ? &SpotPlaces[Place - Base].Place : nullptr;
}

bool UDreamCityCrowdComponent::IsSpotPlace(const int32 Place) const
{
	return Places && Place >= Places->GetPlaces().Num() && SpotPlaces.IsValidIndex(Place - Places->GetPlaces().Num());
}

void UDreamCityCrowdComponent::PlacesForGoal(const FName Goal, TArray<int32>& Out) const
{
	Out.Reset();
	if (!Places)
	{
		return;
	}
	Out.Append(Places->OfGoal(Goal));
	// A lot's use is the lots' alone: a component's points are on none.
	if (const TArray<int32>* Theirs = SpotPlacesByTag.Find(Goal); Theirs && Places->OfUse(Goal).IsEmpty())
	{
		Out.Append(*Theirs);
	}
}

int32 UDreamCityCrowdComponent::ChooseAmong(const TConstArrayView<int32> Candidates, const FVector& From, FDreamCityRandom& Random, const double MinDistance,
	const double MaxDistance, const int32 Nearest) const
{
	return FDreamCityPlaces::ChooseAmong(Candidates, [this](const int32 Place) { return FindPlace(Place); }, From, Random, false, MinDistance, MaxDistance, Nearest);
}

void UDreamCityCrowdComponent::TendBlocks()
{
	const UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this);
	if (!Sim || !Agents || Agents->GetBlockersRevision() == BlocksRevision)
	{
		return;
	}
	BlocksRevision = Agents->GetBlockersRevision();
	TArray<FDreamCityBlocker> Blockers;
	Agents->GetBlockers(Blockers);
	TArray<FDreamCityWalkBlock> Blocks;
	// Discs over what of each takes the ground under a person's height -- a standing lamp's post, not its arm over the walk.
	TArray<FDreamCityBlockedGround> Ground;
	for (const FDreamCityBlocker& Blocker : Blockers)
	{
		Ground.Reset();
		DreamCity::Agents::BlockedGround(Blocker, DreamCityCrowdComponentPrivate::PersonHeight, DreamCityCrowdComponentPrivate::BlockStep, Ground);
		for (const FDreamCityBlockedGround& Each : Ground)
		{
			Blocks.Add({ Each.At, FMath::Max(Each.Radius, 10.0) });
		}
	}
	Sim->SetBlocks(MoveTemp(Blocks));
}

void UDreamCityCrowdComponent::TendSpotPlaces()
{
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this);
	if (!Places || !Sim || !Interaction || Interaction->GetComponentsRevision() == SpotPlacesRevision)
	{
		return;
	}
	SpotPlacesRevision = Interaction->GetComponentsRevision();
	const int32 Base = Places->GetPlaces().Num();
	// Each point where it was numbered before, by its component and which of its points.
	TMap<TPair<const UDreamCitySpotComponent*, int32>, int32> Numbered;
	for (int32 Index = 0; Index < SpotPlaces.Num(); ++Index)
	{
		FSpotPlace& Each = SpotPlaces[Index];
		if (const UDreamCitySpotComponent* Component = Each.Component.Get())
		{
			Numbered.Add({ Component, Each.Spot.Point }, Index);
		}
		// Reached by none, unless still there.
		Each.Place.WalkEdge = INDEX_NONE;
		Each.Place.WalkDistance = 0.0;
	}
	TSet<int32> Live;
	TArray<UDreamCitySpotComponent*> Components;
	Interaction->GetComponents(Components);
	TArray<FDreamCitySpot> Spots;
	for (UDreamCitySpotComponent* Component : Components)
	{
		Spots.Reset();
		Component->LaySpots(Spots);
		for (const FDreamCitySpot& Spot : Spots)
		{
			const FVector Location = Spot.Transform.GetLocation();
			int32 Edge = INDEX_NONE;
			double Along = 0.0;
			const bool bStaff = Spot.Point && Spot.Point->Tags.Contains(TEXT("staff"));
			if (Spot.Users == EDreamCityPointUsers::Players || !FDreamCityPlaces::FindWalk(Sim->GetWalks(), Location, bStaff ? StaffReach : SpotReach, Edge, Along))
			{
				continue;
			}
			const int32* Was = Numbered.Find({ Component, Spot.Index });
			const int32 Index = Was ? *Was : SpotPlaces.AddDefaulted();
			FSpotPlace& Each = SpotPlaces[Index];
			Each.Component = Component;
			// A component's points are all of one item of its own (UDreamCityInteractionSubsystem::FindSpots).
			Each.Spot = FDreamCitySpotRef(Component->GetSource(), 0, Spot.Index);
			FDreamCityPlace& Place = Each.Place;
			Place.Item = 0;
			Place.Spot = Spot.Index;
			Place.Location = Location;
			Place.Forward = Spot.Transform.GetUnitAxis(EAxis::X);
			Place.Tags = { Spot.Kind };
			if (Spot.Point)
			{
				for (const FString& Tag : Spot.Point->Tags)
				{
					Place.Tags.AddUnique(FName(Tag));
				}
			}
			Place.WalkEdge = Edge;
			Place.WalkDistance = Along;
			Live.Add(Index);
		}
	}
	SpotPlacesByTag.Reset();
	for (int32 Index = 0; Index < SpotPlaces.Num(); ++Index)
	{
		if (Live.Contains(Index))
		{
			for (const FName Tag : SpotPlaces[Index].Place.Tags)
			{
				SpotPlacesByTag.FindOrAdd(Tag).Add(Base + Index);
			}
		}
	}
}

void UDreamCityCrowdComponent::TendDensity()
{
	const UDreamCityData* Data = SourceCity();
	if (!Sim || !Places || !Data)
	{
		return;
	}
	const double Hour = HourNow();
	TArray<int32> Held;
	for (int32 Index = 0; Index < DensityRules.Num(); ++Index)
	{
		if (FDreamCityPlaces::HoldsHour(DensityRules[Index].FromHour, DensityRules[Index].ToHour, Hour))
		{
			Held.Add(Index);
		}
	}
	TArray<double> Weights;
	for (const FDreamCityPersonKind& Kind : Sim->GetKinds())
	{
		Weights.Add(Kind.Weight);
	}
	// Worked out ahead as the shops open and shut, ten minutes of the day at a time, off the game thread: taken as it is done.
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
		if (!bDensityTask && Since >= 1.0 / 6.0)
		{
			DensityHour = Hour;
			bDensityTask = true;
			DensityTask = UE::Tasks::Launch(UE_SOURCE_LOCATION,
				[Places = Places, Rules = DensityRules, Hour, Weights, Types = KindTypes, City = DreamCity::CityId(Data->City), Out = LifeDensityAt(Hour) * RainDensityAt(Hour)]
				{
					FDreamCityDensity Density = Places->Density(Rules, Hour, false, Weights, Types, City);
					for (float& Scale : Density.Scale)
					{
						Scale *= Out;
					}
					return Density;
				});
		}
		return;
	}
	// Another set of rules holds: at once.
	DensityHeld = MoveTemp(Held);
	bDensityMade = true;
	DensityHour = Hour;
	FDreamCityDensity Made = Places->Density(DensityRules, Hour, false, Weights, KindTypes, DreamCity::CityId(Data->City));
	const float Out = LifeDensityAt(Hour) * RainDensityAt(Hour);
	for (float& Scale : Made.Scale)
	{
		Scale *= Out;
	}
	Sim->SetDensity(MoveTemp(Made));
}

float UDreamCityCrowdComponent::LifeDensityAt(const double Hour) const
{
	const UDreamCityData* Data = SourceCity();
	if (!bLifeDensity || !Data)
	{
		return 1.0f;
	}
	const FDreamCityLife& Life = DreamCity::Life::LifeOf(*Data);
	if (LifeMean < 0.0f)
	{
		LifeMean = DreamCity::Life::StreetShareMean(Life, NAME_None);
	}
	// As many out as their routines have, to the day's mean: a few still at the emptiest hour, twice at most at the busiest.
	return LifeMean > 0.0f ? FMath::Clamp(DreamCity::Life::StreetShare(Life, NAME_None, Hour) / LifeMean, 0.1f, 2.0f) : 1.0f;
}

int32 UDreamCityCrowdComponent::KindOfType(const int32 Type) const
{
	const int32 Kind = KindTypes.IndexOfByKey(Type);
	return Kind != INDEX_NONE ? Kind : 0;
}

void UDreamCityCrowdComponent::MakeResident(const FDreamCityAgentHandle& Handle, const FDreamCityPerson& Person)
{
	const UDreamCityData* Data = SourceCity();
	const int32 Lot = Places && Data ? Places->LotAlongWalk(Person.Place.Edge) : INDEX_NONE;
	IndexLifePlaces();
	if (Lot == INDEX_NONE || !Data->Lots.IsValidIndex(Lot) || Data->Lots[Lot].Use != TEXT("Home"))
	{
		return;
	}
	// As many as its floors hold: a household to 40 m2 of them.
	const FDreamCityLot& Home = Data->Lots[Lot];
	const double Area = Home.Values.FindRef(DreamCity::LotValues::Area) / 10000.0;
	const double Floors = FMath::Max(Home.Values.FindRef(DreamCity::LotValues::Height) / 300.0, 1.0);
	const int32 Count = FMath::Clamp(FMath::RoundToInt32(Area * Floors / 40.0), 1, 60);
	const uint64 Of = DreamCity::SeedFor(DreamCity::SeedFor(TripSeed, TEXT("residents")), Home.Id);
	FDreamCityRandom Pick(DreamCity::SeedFor(Of, *FString::Printf(TEXT("out/%u"), Person.Number)));
	const int32 First = FMath::Min(int32(Pick.Fraction() * Count), Count - 1);
	for (int32 Each = 0; Each < Count; ++Each)
	{
		const int32 Resident = (First + Each) % Count;
		if (ResidentsOut.Contains(TPair<int32, int32>(Lot, Resident)))
		{
			continue;
		}
		// Their looks and their gait, from who they are.
		FDreamCityRandom Who(DreamCity::SeedFor(Of, *FString::Printf(TEXT("%d"), Resident)));
		const int32 Kind = FMath::Max(Who.Weighted(Sim->KindWeightsAt(Person.Place.Edge)), 0);
		const FDreamCityCrowdSettings& Settings = Sim->GetSettings();
			Sim->Restyle(Handle, Kind, Settings.WalkSpeed * (1.0 + Who.Range(-Settings.SpeedSpread, Settings.SpeedSpread)));
		ResidentsOut.Add(TPair<int32, int32>(Lot, Resident));
		ResidentsByNumber.Add(Person.Number, TPair<int32, int32>(Lot, Resident));
		// Out of their own door as their day takes them out of it, half of them, out of sight there as anywhere: the rest
		// come along the walkway as anyone does.
		const FDay& Day = DayOf(Person);
		const FDreamCityLife& Life = DreamCity::Life::LifeOf(*Data);
		const TArray<int32>* Doors = LotPlaces.Find(Lot);
		if (Doors && !Doors->IsEmpty() && Life.Routines.IsValidIndex(Day.Routine) && Who.Fraction() < 0.5f)
		{
			const FDreamCityRoutineStep* Step = DreamCity::Life::ActivityAt(Life.Routines[Day.Routine], HourNow() + Day.Jitter, Day.Share);
			const FDreamCityPlace& Door = PlaceAt((*Doors)[0]);
			if (Step && Step->Activity == EDreamCityActivity::Commute && Door.WalkEdge != INDEX_NONE)
			{
				FDreamCityPersonPlace AtDoor;
				AtDoor.Edge = Door.WalkEdge;
				AtDoor.Distance = Door.WalkDistance;
				Sim->SetPlace(Handle, AtDoor);
			}
		}
		return;
	}
}

bool UDreamCityCrowdComponent::GetResident(const int32 Number, FDreamCityId& OutLot, int32& OutResident) const
{
	const TPair<int32, int32>* Found = ResidentsByNumber.Find(uint32(Number));
	const UDreamCityData* Data = SourceCity();
	if (!Found || !Data || !Data->Lots.IsValidIndex(Found->Key))
	{
		return false;
	}
	OutLot = Data->Lots[Found->Key].Id;
	OutResident = Found->Value;
	return true;
}

bool UDreamCityCrowdComponent::LivesIn(const int32 Number, const FDreamCityId& Lot) const
{
	FDreamCityId Home;
	int32 Resident = INDEX_NONE;
	if (Lot.IsValid() && GetResident(Number, Home, Resident) && Home == Lot)
	{
		return true;
	}
	// A passer-by going home to a home of their day's.
	const FDay* Day = DaysByNumber.Find(uint32(Number));
	const UDreamCityData* Data = SourceCity();
	return Lot.IsValid() && Day && Data && Data->Lots.IsValidIndex(Day->Home) && Data->Lots[Day->Home].Id == Lot;
}

const UDreamCityCrowdComponent::FDay& UDreamCityCrowdComponent::DayOf(const FDreamCityPerson& Person)
{
	if (const FDay* Known = DaysByNumber.Find(Person.Number))
	{
		return *Known;
	}
	FDay& Day = DaysByNumber.Add(Person.Number);
	const UDreamCityData* Data = SourceCity();
	if (!Data)
	{
		return Day;
	}
	const FDreamCityLife& Life = DreamCity::Life::LifeOf(*Data);
	// A resident by who they are, the same each time they come out; a passer-by by the hour and where they are.
	const TPair<int32, int32>* Resident = ResidentsByNumber.Find(Person.Number);
	const int32 Edge = Person.Place.Edge;
	const int32 Lot = Resident ? Resident->Key : Places ? Places->LotAlongWalk(Edge) : INDEX_NONE;
	// Of the districts the city's life gives shares of, the one the lot is in.
	FName District;
	if (Data->Lots.IsValidIndex(Lot))
	{
		const FDreamCityId Its = DreamCity::CityId(Data->City);
		for (const FDreamCityLifeDistrict& Each : Life.Districts)
		{
			District = DreamCity::DistrictId(Its, Each.District) == Data->Lots[Lot].District ? Each.District : District;
		}
	}
	const uint64 DaySeed = Resident ? DreamCity::SeedFor(DreamCity::SeedFor(TripSeed, TEXT("days")), *FString::Printf(TEXT("%d/%d"), Resident->Key, Resident->Value))
		: DreamCity::SeedFor(TripSeed, *FString::Printf(TEXT("day/%u"), Person.Number));
	FDreamCityRandom Random(DaySeed);
	Day.Routine = Resident ? DreamCity::Life::RoutineOf(Life, District, Random.Fraction()) : DreamCity::Life::PasserByOf(Life, District, HourNow(), Random.Fraction());
	Day.Share = Random.Fraction();
	const float Jitter = Life.Routines.IsValidIndex(Day.Routine) ? Life.Routines[Day.Routine].Jitter / 60.0f : 0.0f;
	Day.Jitter = Random.Range(-Jitter, Jitter);
	Day.Home = Resident ? Resident->Key : INDEX_NONE;
	// A shop's staff: at a shop of the city's, drawn.
	const TConstArrayView<FDreamCityShop> Shops = DreamCity::Life::ShopsOf(*Data);
	if (Life.Routines.IsValidIndex(Day.Routine) && Life.Routines[Day.Routine].bStaff && !Shops.IsEmpty())
	{
		Day.Shop = FMath::Min(int32(Random.Fraction() * Shops.Num()), Shops.Num() - 1);
	}
	return Day;
}

FName UDreamCityCrowdComponent::GetRoutine(const int32 Number) const
{
	const FDay* Day = DaysByNumber.Find(uint32(Number));
	const UDreamCityData* Data = SourceCity();
	const FDreamCityLife* Life = Data ? &DreamCity::Life::LifeOf(*Data) : nullptr;
	return Day && Life && Life->Routines.IsValidIndex(Day->Routine) ? Life->Routines[Day->Routine].Name : NAME_None;
}

EDreamCityActivity UDreamCityCrowdComponent::GetActivity(const int32 Number) const
{
	const FDay* Day = DaysByNumber.Find(uint32(Number));
	const UDreamCityData* Data = SourceCity();
	if (!Day || !Data)
	{
		return EDreamCityActivity::Home;
	}
	const FDreamCityLife& Life = DreamCity::Life::LifeOf(*Data);
	if (!Life.Routines.IsValidIndex(Day->Routine))
	{
		return EDreamCityActivity::Home;
	}
	const FDreamCityRoutine& Routine = Life.Routines[Day->Routine];
	if (Routine.bStaff)
	{
		const TConstArrayView<FDreamCityShop> Shops = DreamCity::Life::ShopsOf(*Data);
		return Shops.IsValidIndex(Day->Shop) && IsOnShift(Number, Shops[Day->Shop].Shop, HourNow()) ? EDreamCityActivity::Work : EDreamCityActivity::Home;
	}
	const FDreamCityRoutineStep* Step = DreamCity::Life::ActivityAt(Routine, HourNow() + Day->Jitter, Day->Share);
	return Step ? Step->Activity : EDreamCityActivity::Home;
}

bool UDreamCityCrowdComponent::AreShopsOpen(const FName Category) const
{
	const UDreamCityData* Data = SourceCity();
	const FDreamCityOpenHours* Hours = Data ? DreamCity::Life::HoursOf(DreamCity::Life::LifeOf(*Data), Category) : nullptr;
	return Hours && (DreamCity::Ambience::ShopsAlwaysOpen(GetWorld()) || DreamCity::Life::IsOpenAt(DreamCity::Life::HoursCode(Hours->Spans), HourNow()));
}

bool UDreamCityCrowdComponent::IsOnShift(const int32 Number, const FDreamCityShopId& Shop, const double Hour) const
{
	const FDay* Day = DaysByNumber.Find(uint32(Number));
	const UDreamCityData* Data = SourceCity();
	if (!Day || !Data)
	{
		return false;
	}
	const FDreamCityLife& Life = DreamCity::Life::LifeOf(*Data);
	const TConstArrayView<FDreamCityShop> Shops = DreamCity::Life::ShopsOf(*Data);
	return Life.Routines.IsValidIndex(Day->Routine) && Shops.IsValidIndex(Day->Shop) && Shops[Day->Shop].Shop == Shop
		&& DreamCity::Life::IsOnShiftAt(Life.Routines[Day->Routine], Shops[Day->Shop].Hours, Hour + Day->Jitter);
}

TArray<int32> UDreamCityCrowdComponent::GetStaffAtCounters() const
{
	TArray<int32> Numbers;
	for (const TPair<int32, uint32>& Each : StaffAt)
	{
		Numbers.Add(int32(Each.Value));
	}
	return Numbers;
}

void UDreamCityCrowdComponent::TendStaff()
{
	const UDreamCityData* Data = SourceCity();
	const TArray<int32>* Places_ = SpotPlacesByTag.Find(TEXT("staff"));
	if (!Data || !Sim || (TripSteps % 30) != 0 || ((!Places_ || Places_->IsEmpty()) && StaffAt.IsEmpty()))
	{
		return;
	}
	const FDreamCityLife& Life = DreamCity::Life::LifeOf(*Data);
	const int32 Staff = Life.Routines.IndexOfByPredicate([](const FDreamCityRoutine& Each) { return Each.bStaff; });
	const TConstArrayView<FDreamCityShop> Shops = DreamCity::Life::ShopsOf(*Data);
	if (ShopsByTag.IsEmpty())
	{
		for (int32 Index = 0; Index < Shops.Num(); ++Index)
		{
			ShopsByTag.Add(FName(*DreamCity::Rooms::PointTagOf(Shops[Index].Shop)), Index);
		}
	}
	const double Hour = HourNow();
	TMap<uint32, FDreamCityAgentHandle> Handles;
	Sim->GetPeople().ForEach([&](const int32 Slot, const FDreamCityPerson& Person) { Handles.Add(Person.Number, Sim->GetPeople().HandleOf(Slot)); });
	const auto ShopOfPlace = [&](const int32 Place)
	{
		if (!Places->GetPlaces().IsValidIndex(Place) && !IsSpotPlace(Place))
		{
			return int32(INDEX_NONE);
		}
		for (const FName& Tag : PlaceAt(Place).Tags)
		{
			if (const int32* Shop = ShopsByTag.Find(Tag))
			{
				return *Shop;
			}
		}
		return int32(INDEX_NONE);
	};
	// Those standing there: gone, or their place gone with its room, forgotten; their shift over, home.
	for (auto It = StaffAt.CreateIterator(); It; ++It)
	{
		const FDreamCityAgentHandle* Handle = Handles.Find(It.Value());
		const FDreamCityPerson* Person = Handle ? Sim->GetPeople().Find(*Handle) : nullptr;
		const int32 Shop = ShopOfPlace(It.Key());
		if (!Person || !StillHolds(It.Key(), int32(It.Value())) || Shop == INDEX_NONE)
		{
			It.RemoveCurrent();
			continue;
		}
		if (Life.Routines.IsValidIndex(Staff) && !DreamCity::Life::IsOnShiftAt(Life.Routines[Staff], Shops[Shop].Hours, Hour))
		{
			FTrip& Trip = TripsByNumber.FindOrAdd(It.Value());
			Sim->GetUp(*Handle);
			Seated.Remove(It.Value());
			LetGoOf(It.Value());
			if (!SendSomewhere(*Handle, *Person, Trip))
			{
				TripsByNumber.Remove(It.Value());
			}
			It.RemoveCurrent();
		}
	}
	if (!Places_ || !Life.Routines.IsValidIndex(Staff))
	{
		return;
	}
	// A free place behind the counter of a shop at work now: someone of its staff stood there, as though there all along.
	for (const int32 Place : *Places_)
	{
		const int32 Shop = ShopOfPlace(Place);
		if (Shop == INDEX_NONE || StaffAt.Contains(Place) || !DreamCity::Life::IsOnShiftAt(Life.Routines[Staff], Shops[Shop].Hours, Hour))
		{
			continue;
		}
		const FDreamCityPlace& At = PlaceAt(Place);
		if (At.WalkEdge == INDEX_NONE || NoneComesOn(At.WalkEdge))
		{
			continue;
		}
		FDreamCityPersonPlace Out;
		Out.Edge = At.WalkEdge;
		Out.Distance = At.WalkDistance;
		const FDreamCityAgentHandle Handle = Sim->Add(Out, 0);
		const FDreamCityPerson* Person = Sim->GetPeople().Find(Handle);
		if (!Person)
		{
			continue;
		}
		const uint32 Number = Person->Number;
		if (!HoldPlace(Place, Number, 0.0, false))
		{
			Sim->Remove(Handle);
			continue;
		}
		// Theirs a shop's staff's day, at this shop; seen as one already, nobody else's to send or make a resident of.
		FDay& Day = DaysByNumber.Add(Number);
		Day.Routine = Staff;
		Day.Shop = Shop;
		NextToSend = FMath::Max(NextToSend, Number + 1);
		FTrip& Trip = TripsByNumber.Add(Number);
		Trip.Place = Place;
		Trip.StayUntil = TNumericLimits<double>::Max();
		StaffAt.Add(Place, Number);
		// Come where they were going -- their place -- and stood at it.
		Sim->SetGoal(Handle, At.WalkEdge, At.WalkDistance);
		const FDreamCitySpotRef Spot = SpotOfPlace(Place);
		FDreamCityFoundSpot Found;
		UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this);
		if (Interaction && Interaction->Resolve(Spot, Found))
		{
			const FTransform Point(Found.Spot.Transform.GetRotation(), Found.Spot.Transform.GetLocation());
			if (Sim->SitDown(Handle, Point, Point.GetLocation(), /*Pose*/ 0, /*bThere*/ true))
			{
				Seated.Add(Number, FSeat{ Spot, Found.Spot.Kind });
			}
		}
	}
}

void UDreamCityCrowdComponent::TendFetches(const TConstArrayView<FDreamCityViewer> Viewers)
{
	const UDreamCityData* Data = SourceCity();
	if (!Sim || !Data || (FetchCalls.IsEmpty() && Fetches.IsEmpty()))
	{
		return;
	}
	const FDreamCityWalkGraph& Walks = Sim->GetWalks();
	// Out of the shop's door, near the players, to the van: on the walkway at the door, to the walkway by the van.
	for (const TPair<FVector, FDreamCityId>& Call : FetchCalls)
	{
		const FDreamCityShop* Shop = DreamCity::Life::ShopOf(*Data, Call.Value);
		if (!Shop || Shop->Doors.IsEmpty() || Viewers.IsEmpty() || DreamCity::Agents::NearestViewer(Call.Key, Viewers) > FetchReach || !Data->Connections.IsValidIndex(Shop->Doors[0]))
		{
			continue;
		}
		const FDreamCityConnection& Door = Data->Connections[Shop->Doors[0]];
		const FDreamCityPoint* Way = Data->Points.FindByPredicate([&Door](const FDreamCityPoint& Each) { return Each.Id == Door.Source; });
		FFetch Fetch;
		if (!Way || !FDreamCityPlaces::FindWalk(Walks, Way->Location, 1000.0, Fetch.DoorEdge, Fetch.DoorDistance)
			|| !FDreamCityPlaces::FindWalk(Walks, Call.Key, 1500.0, Fetch.VanEdge, Fetch.VanDistance) || NoneComesOn(Fetch.DoorEdge))
		{
			continue;
		}
		FDreamCityPersonPlace Out;
		Out.Edge = Fetch.DoorEdge;
		Out.Distance = Fetch.DoorDistance;
		const FDreamCityAgentHandle Handle = Sim->Add(Out, 0);
		const FDreamCityPerson* Person = Sim->GetPeople().Find(Handle);
		if (!Person)
		{
			continue;
		}
		// Theirs is no day of their own: nobody else's to send, nor a resident.
		Fetch.Number = Person->Number;
		NextToSend = FMath::Max(NextToSend, Fetch.Number + 1);
		Sim->SetGoal(Handle, Fetch.VanEdge, Fetch.VanDistance);
		Fetches.Add(Fetch);
	}
	FetchCalls.Reset();
	TMap<uint32, FDreamCityAgentHandle> Handles;
	Sim->GetPeople().ForEach([&](const int32 Slot, const FDreamCityPerson& Person) { Handles.Add(Person.Number, Sim->GetPeople().HandleOf(Slot)); });
	const double Now = Sim->GetTime();
	for (int32 Index = Fetches.Num() - 1; Index >= 0; --Index)
	{
		FFetch& Fetch = Fetches[Index];
		const FDreamCityAgentHandle* Handle = Handles.Find(Fetch.Number);
		const FDreamCityPerson* Person = Handle ? Sim->GetPeople().Find(*Handle) : nullptr;
		if (!Person)
		{
			Fetches.RemoveAt(Index);
			continue;
		}
		if (Fetch.Stage == 0 && Person->bArrived)
		{
			Fetch.Stage = 1;
			Fetch.Until = Now + FetchStand;
		}
		else if (Fetch.Stage == 1 && Now >= Fetch.Until)
		{
			Fetch.Stage = 2;
			Sim->SetGoal(*Handle, Fetch.DoorEdge, Fetch.DoorDistance);
		}
		else if (Fetch.Stage == 2 && Person->bArrived)
		{
			// Back at the door: in.
			Sim->Remove(*Handle);
			Fetches.RemoveAt(Index);
		}
	}
}

bool UDreamCityCrowdComponent::FollowsRoutine(const uint32 Number) const
{
	const FDreamCityBrain* Brain = Brains.Find(int32(Number));
	return Brain && Brain->Mind.FindRule<FDreamCityFollowRoutineRule>() != nullptr;
}

bool UDreamCityCrowdComponent::IsKeyholder(const uint32 Number) const
{
	const FDay* Day = DaysByNumber.Find(Number);
	const UDreamCityData* Data = SourceCity();
	if (!Day || !Data || Day->Shop == INDEX_NONE)
	{
		return false;
	}
	const TConstArrayView<FDreamCityShop> Shops = DreamCity::Life::ShopsOf(*Data);
	return Shops.IsValidIndex(Day->Shop) && IsOnShift(int32(Number), Shops[Day->Shop].Shop, HourNow());
}

void UDreamCityCrowdComponent::IndexLifePlaces()
{
	const UDreamCityData* Data = SourceCity();
	if (!Places || !Data || !LotPlaces.IsEmpty() || !CategoryPlaces.IsEmpty())
	{
		return;
	}
	const TArray<FDreamCityPlace>& All = Places->GetPlaces();
	for (int32 Index = 0; Index < All.Num(); ++Index)
	{
		const FDreamCityPlace& Place = All[Index];
		if (!Data->Lots.IsValidIndex(Place.Lot) || !Place.Tags.Contains(DreamCity::PointTags::Door))
		{
			continue;
		}
		LotPlaces.FindOrAdd(Place.Lot).Add(Index);
		if (const FDreamCityShop* Shop = DreamCity::Life::ShopOf(*Data, Data->Lots[Place.Lot].Id))
		{
			CategoryPlaces.FindOrAdd(Shop->Category).Add(Index);
		}
	}
	// The ways into the shops' rooms, by the points they are marked at.
	TMap<FDreamCityId, int32> ConnectionOfPoint;
	for (int32 Index = 0; Index < Data->Connections.Num(); ++Index)
	{
		ConnectionOfPoint.Add(Data->Connections[Index].Source, Index);
	}
	TMap<int32, FDreamCityShopId> RoomOfConnection;
	for (const FDreamCityRoom& Room : Data->Rooms)
	{
		for (const int32 Door : Room.Doors)
		{
			RoomOfConnection.Add(Door, Room.Shop);
		}
	}
	for (const TPair<int32, TArray<int32>>& Lot : LotPlaces)
	{
		for (const int32 Index : Lot.Value)
		{
			const FDreamCityPlace& Place = All[Index];
			const int32* Connection = Data->Points.IsValidIndex(Place.Point) ? ConnectionOfPoint.Find(Data->Points[Place.Point].Id) : nullptr;
			if (const FDreamCityShopId* Shop = Connection ? RoomOfConnection.Find(*Connection) : nullptr)
			{
				RoomDoorPlaces.Add(Index, *Shop);
			}
		}
	}
}

void UDreamCityCrowdComponent::ShopPlacesOf(const FName Category, const double Hour, TArray<int32>& Out) const
{
	Out.Reset();
	const UDreamCityData* Data = SourceCity();
	const TArray<int32>* Of = CategoryPlaces.Find(Category);
	if (!Data || !Of)
	{
		return;
	}
	for (const int32 Place : *Of)
	{
		const FDreamCityShop* Shop = DreamCity::Life::ShopOf(*Data, Data->Lots[PlaceAt(Place).Lot].Id);
		// Open, and not shutting within a quarter of an hour: none sent who would come to a shut door.
		if (Shop && DreamCity::Life::IsOpen(GetWorld(), *Data, Shop->Shop, Hour) && DreamCity::Life::IsOpen(GetWorld(), *Data, Shop->Shop, Hour + 0.25))
		{
			Out.Add(Place);
		}
	}
}

bool UDreamCityCrowdComponent::PutOut(FCastState& State, const FVector& Location)
{
	if (!Sim || !Places || !Characters || !Characters->Members.IsValidIndex(State.Member))
	{
		return false;
	}
	FDreamCityPersonPlace Out;
	if (Places->GetPlaces().IsValidIndex(State.Place) && Places->GetPlaces()[State.Place].WalkEdge != INDEX_NONE)
	{
		Out.Edge = Places->GetPlaces()[State.Place].WalkEdge;
		Out.Distance = Places->GetPlaces()[State.Place].WalkDistance;
	}
	else
	{
		const FDreamCityWalkPoint Nearest = Sim->GetWalks().FindNearest(Location, 10000.0);
		if (!Nearest.IsValid())
		{
			return false;
		}
		Out.Edge = Nearest.Edge;
		Out.Distance = Nearest.Distance;
	}
	const FDreamCityAgentHandle Handle = Sim->Add(Out, KindOfType(Characters->Members[State.Member].PersonType));
	const FDreamCityPerson* Person = Sim->GetPeople().Find(Handle);
	if (!Person)
	{
		return false;
	}
	Sim->SetKept(Handle, true);
	State.bInside = false;
	State.Number = Person->Number;
	CastNumbers.Add(Person->Number);
	return true;
}

void UDreamCityCrowdComponent::PlaceCast(const TMap<FName, FCastState>& Moved)
{
	CastStates.Reset();
	CastNumbers.Reset();
	if (!Characters || !Places)
	{
		Restoring.Reset();
		return;
	}
	for (int32 Member = 0; Member < Characters->Members.Num(); ++Member)
	{
		const FDreamCityCastMember& Who = Characters->Members[Member];
		FCastState& State = CastStates.AddDefaulted_GetRef();
		State.Member = Member;
		const TConstArrayView<int32> Home = Places->OfStory(Who.Home);
		State.Place = Home.IsEmpty() ? INDEX_NONE : Home[0];
		State.bInside = true;
		if (const FCastState* Was = Moved.Find(Who.Name))
		{
			State = *Was;
			State.Member = Member;
			if (!State.bInside && State.Number != MAX_uint32)
			{
				CastNumbers.Add(State.Number);
			}
			continue;
		}
		const FDreamCityCastSaved* Saved = Restoring.IsSet() ? Restoring->Cast.FindByPredicate([&Who](const FDreamCityCastSaved& Each) { return Each.Name == Who.Name; }) : nullptr;
		if (Saved)
		{
			State.Place = Places->GetPlaces().IsValidIndex(Saved->Place) ? Saved->Place : State.Place;
			if (!Saved->bInside)
			{
				State.Place = INDEX_NONE;
				PutOut(State, Saved->Location);
			}
		}
	}
	Restoring.Reset();
}

void UDreamCityCrowdComponent::TendCast()
{
	if (!Characters || !Sim || !Places || CastStates.IsEmpty())
	{
		return;
	}
	const double Hour = HourNow();
	// Someone of the crowd by their Number, and their handle; null when gone.
	const auto ByNumber = [this](const uint32 Number, FDreamCityAgentHandle& OutHandle) -> const FDreamCityPerson*
	{
		const FDreamCityPerson* Found = nullptr;
		Sim->GetPeople().ForEach([&](const int32 Slot, const FDreamCityPerson& Each)
		{
			if (!Found && Each.Number == Number)
			{
				Found = &Each;
				OutHandle = Sim->GetPeople().HandleOf(Slot);
			}
		});
		return Found;
	};
	for (FCastState& State : CastStates)
	{
		if (!Characters->Members.IsValidIndex(State.Member))
		{
			continue;
		}
		const FDreamCityCastMember& Who = Characters->Members[State.Member];
		// Which stop of their day the hour says, and the place it sends them to: chosen as the stop begins, from where they are.
		int32 Stop = INDEX_NONE;
		for (int32 Index = 0; Index < Who.Day.Num(); ++Index)
		{
			const FDreamCityCastStop& Each = Who.Day[Index];
			const bool bHolds = Each.FromHour <= Each.ToHour ? Hour >= Each.FromHour && Hour < Each.ToHour : Hour >= Each.FromHour || Hour < Each.ToHour;
			if (bHolds)
			{
				Stop = Index;
				break;
			}
		}
		FDreamCityAgentHandle Handle;
		const FDreamCityPerson* Person = State.bInside ? nullptr : ByNumber(State.Number, Handle);
		const FVector Here = Person ? Sim->LocationOf(Person->Place) : Places->GetPlaces().IsValidIndex(State.Place) ? Places->GetPlaces()[State.Place].Location : FVector::ZeroVector;
		if (Stop != State.Stop)
		{
			State.Stop = Stop;
			const FName Story = Stop == INDEX_NONE ? Who.Home : Who.Day[Stop].Story;
			const FName Goal = Stop == INDEX_NONE ? NAME_None : Who.Day[Stop].Goal;
			State.bEnter = Stop == INDEX_NONE || Who.Day[Stop].bEnter;
			FDreamCityRandom Random(DreamCity::SeedFor(TripSeed, *FString::Printf(TEXT("cast/%s/%d"), *Who.Name.ToString(), Stop)));
			if (State.Number != MAX_uint32)
			{
				LetGoOf(State.Number);
			}
			State.Target = Story.IsNone() && !Goal.IsNone()
				? ChooseFree(Places->OfGoal(Goal), FDreamCitySpotUser::OfCast(Who.Name), Here, Random, 0.0, TNumericLimits<double>::Max(), 8)
				: ChoosePlace(Goal, Story, Here, Random, TNumericLimits<double>::Max());
			if (State.Target == INDEX_NONE && Stop != INDEX_NONE)
			{
				const TConstArrayView<int32> Home = Places->OfStory(Who.Home);
				State.Target = Home.IsEmpty() ? INDEX_NONE : Home[0];
				State.bEnter = true;
			}
			if (Person && State.Target != INDEX_NONE)
			{
				Sim->SetGoal(Handle, Places->GetPlaces()[State.Target].WalkEdge, Places->GetPlaces()[State.Target].WalkDistance);
				HoldPlace(State.Target, State.Number, FVector::Dist(Here, Places->GetPlaces()[State.Target].Location) / FMath::Max(Person->Pace, 50.0), false);
			}
		}
		if (State.Target == INDEX_NONE)
		{
			continue;
		}
		if (State.bInside)
		{
			// Out of where they are, for where the hour sends them.
			if (State.Place != State.Target && PutOut(State, Here))
			{
				if (const FDreamCityPerson* Out = ByNumber(State.Number, Handle))
				{
					Sim->SetGoal(Handle, Places->GetPlaces()[State.Target].WalkEdge, Places->GetPlaces()[State.Target].WalkDistance);
					HoldPlace(State.Target, State.Number, FVector::Dist(Here, Places->GetPlaces()[State.Target].Location) / FMath::Max(Out->Pace, 50.0), false);
				}
			}
			continue;
		}
		if (!Person)
		{
			// Gone from the walkways some other way: where they were going.
			State.bInside = true;
			State.Place = State.Target;
			continue;
		}
		if (Person->GoalEdge == INDEX_NONE && !Person->bExternal)
		{
			Sim->SetGoal(Handle, Places->GetPlaces()[State.Target].WalkEdge, Places->GetPlaces()[State.Target].WalkDistance);
		}
		else if (Person->bArrived && State.bEnter)
		{
			LetGoOf(State.Number);
			State.bInside = true;
			State.Place = State.Target;
			CastNumbers.Remove(State.Number);
			Sim->Remove(Handle);
		}
		else if (Person->bArrived && !Seated.Contains(State.Number) && SpotOfPlace(State.Target).IsValid())
		{
			// Come to the point of their day: in use, theirs -- where nobody sits on it -- and on it.
			if (HoldPlace(State.Target, State.Number, 0.0, true))
			{
				SitAt(Handle, *Person, State.Target);
			}
		}
	}
}

bool UDreamCityCrowdComponent::FindCastMember(const FName Name, FVector& OutLocation, bool& bOutInside, AActor*& OutActor) const
{
	OutActor = nullptr;
	if (!Characters || !Sim || !Places)
	{
		return false;
	}
	for (const FCastState& State : CastStates)
	{
		if (!Characters->Members.IsValidIndex(State.Member) || Characters->Members[State.Member].Name != Name)
		{
			continue;
		}
		bOutInside = State.bInside;
		if (State.bInside)
		{
			OutLocation = Places->GetPlaces().IsValidIndex(State.Place) ? Places->GetPlaces()[State.Place].Location : FVector::ZeroVector;
			return true;
		}
		bool bFound = false;
		Sim->GetPeople().ForEach([&](const int32 Slot, const FDreamCityPerson& Person)
		{
			if (Person.Number == State.Number)
			{
				OutLocation = Sim->LocationOf(Person.Place);
				OutActor = ActorOf(Slot, Person);
				bFound = true;
			}
		});
		return bFound;
	}
	return false;
}

bool UDreamCityCrowdComponent::DescribeAgent(const AActor& Actor, TArray<FString>& OutLines, TArray<FVector>& OutWay) const
{
	const FNear* Found = Sim ? Near.FindByPredicate([&Actor](const FNear& Each) { return Each.Actor.Get() == &Actor; }) : nullptr;
	if (!Found)
	{
		return false;
	}
	const FDreamCityPerson* Person = nullptr;
	Sim->GetPeople().ForEach([&](const int32, const FDreamCityPerson& Each)
	{
		Person = Each.Number == Found->Number ? &Each : Person;
	});
	if (!Person)
	{
		return false;
	}
	OutLines.Add(FString::Printf(TEXT("{white}Person {yellow}%u{white}, kind %d, %.1f m/s%s"), Person->Number, Person->Kind, Person->Speed / 100.0,
		Person->bKept ? TEXT(", {yellow}kept") : TEXT("")));
	for (const FCastState& State : CastStates)
	{
		if (!State.bInside && State.Number == Person->Number && Characters && Characters->Members.IsValidIndex(State.Member))
		{
			OutLines.Add(FString::Printf(TEXT("{white}Of the cast: {yellow}%s"), *Characters->Members[State.Member].Name.ToString()));
		}
	}
	FDreamCityId Lot;
	int32 Resident = INDEX_NONE;
	if (GetResident(int32(Person->Number), Lot, Resident))
	{
		OutLines.Add(FString::Printf(TEXT("{white}Lives at {yellow}%s{white}, resident %d"), *Lot.ToString(), Resident));
	}
	const FTrip* Trip = TripsByNumber.Find(Person->Number);
	if (Trip && FindPlace(Trip->Place))
	{
		const FDreamCityPlace& Place = PlaceAt(Trip->Place);
		const FString What = Place.Use.IsNone() ? FString::JoinBy(Place.Tags, TEXT(", "), [](const FName Tag) { return Tag.ToString(); }) : Place.Use.ToString();
		OutLines.Add(FString::Printf(TEXT("{white}Going to {yellow}%s{white}%s%s"), *What, Trip->bByBehaviour ? TEXT(", as their behaviour says") : TEXT(""),
			Person->bArrived ? TEXT(", {green}come there") : TEXT("")));
	}
	if (Person->GoalEdge != INDEX_NONE)
	{
		// The way there: from where they stand, by the ends of the walkways they go on by.
		const FDreamCityWalkGraph& Walks = Sim->GetWalks();
		OutWay.Add(Sim->LocationOf(Person->Place));
		const FDreamCityWalkEdge& On = Walks.GetEdges()[Person->Place.Edge];
		int32 Node = Person->Place.bForward ? On.End : On.Start;
		// Over a road away from its crossings there is no way on until they are over.
		for (int32 Index = 0; Index < Person->Route.Num() && Node != INDEX_NONE; ++Index)
		{
			OutWay.Add(Walks.GetNodes()[Node]);
			Node = Walks.OtherEnd(Person->Route[Index], Node);
		}
		OutWay.Add(Walks.PointAt(Person->GoalEdge, Person->GoalDistance));
		OutLines.Add(FString::Printf(TEXT("{white}%d walkways on to go"), Person->Route.Num()));
	}
	return true;
}

FInstancedStruct UDreamCityCrowdComponent::CaptureAgents() const
{
	// Given back and not yet made: what was given, as it was.
	if (Restoring.IsSet())
	{
		return FInstancedStruct::Make(*Restoring);
	}
	FDreamCityCrowdSaved Saved;
	if (Characters)
	{
		for (const FCastState& State : CastStates)
		{
			if (!Characters->Members.IsValidIndex(State.Member))
			{
				continue;
			}
			FDreamCityCastSaved& Each = Saved.Cast.AddDefaulted_GetRef();
			Each.Name = Characters->Members[State.Member].Name;
			bool bInside = true;
			AActor* Actor = nullptr;
			FindCastMember(Each.Name, Each.Location, bInside, Actor);
			Each.bInside = State.bInside;
			Each.Place = State.bInside ? State.Place : State.Target;
		}
	}
	if (Sim)
	{
		// Writing changes nothing but a step begun ahead, let go of and worked out again.
		FMemoryWriter Ar(Saved.Moving);
		TMap<FName, FCastState> Unused;
		if (!const_cast<UDreamCityCrowdComponent*>(this)->SerializeMoving(Ar, Unused))
		{
			Saved.Moving.Reset();
		}
	}
	return FInstancedStruct::Make(Saved);
}

bool UDreamCityCrowdComponent::SerializeMoving(FArchive& Ar, TMap<FName, FCastState>& OutCast)
{
	using namespace DreamCityCrowdComponentPrivate;
	if (!Sim || !Places)
	{
		return false;
	}
	const bool bLoading = Ar.IsLoading();
	const TArray<FDreamCityPlace>& All = Places->GetPlaces();
	const auto IsPlace = [&All](const int32 Place)
	{
		return Place == INDEX_NONE || All.IsValidIndex(Place);
	};
	// What it was written for: as many places as the city has.
	int32 Version = MovingVersion;
	int32 NumPlaces = All.Num();
	Ar << Version << NumPlaces;
	if (bLoading && (Ar.IsError() || Version != MovingVersion || NumPlaces != All.Num()))
	{
		return false;
	}

	// Loading, all of it read aside first, the people last: none of it taken where any is amiss.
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
		if (!bLoading && IsSpotPlace(Trip.Place))
		{
			Trip.Place = SpotPlaceSaved;
		}
		Ar << Number << Trip.Place << Trip.bByBehaviour << Trip.bEnter << Trip.bTold << Trip.StayUntil << Trip.bForLine << Trip.Leg;
		if (bLoading && !IsPlace(Trip.Place) && Trip.Place != SpotPlaceSaved)
		{
			Ar.SetError();
		}
		TripsRead.Add(Number, Trip);
	}
	uint32 Next = NextToSend;
	int64 StepsTripped = TripSteps;
	int64 StepsThought = ThinkSteps;
	uint32 Turns = TurnBacks;
	Ar << Next << StepsTripped << StepsThought << Turns;

	// The cast, by name: in a place, or out walking as someone of the crowd.
	int32 NumCast = Characters ? CastStates.Num() : 0;
	Ar << NumCast;
	if (bLoading && (NumCast < 0 || NumCast > 65536))
	{
		Ar.SetError();
	}
	TMap<FName, FCastState> CastAsWas;
	for (int32 Index = 0; Index < NumCast && !Ar.IsError(); ++Index)
	{
		FCastState State = bLoading ? FCastState() : CastStates[Index];
		FString Name = bLoading || !Characters->Members.IsValidIndex(State.Member) ? FString() : Characters->Members[State.Member].Name.ToString();
		Ar << Name << State.bInside << State.Place << State.Target << State.Number << State.Stop << State.bEnter;
		if (bLoading && (!IsPlace(State.Place) || !IsPlace(State.Target)))
		{
			Ar.SetError();
		}
		if (!Name.IsEmpty())
		{
			CastAsWas.Add(FName(*Name), State);
		}
	}

	// The residents out, by Number: their lot, and which of its residents.
	TArray<uint32> Out;
	ResidentsByNumber.GetKeys(Out);
	Out.Sort();
	int32 NumOut = Out.Num();
	Ar << NumOut;
	TMap<uint32, TPair<int32, int32>> Residents;
	for (int32 Index = 0; Index < NumOut && !Ar.IsError(); ++Index)
	{
		uint32 Number = bLoading ? 0 : Out[Index];
		TPair<int32, int32> Who = bLoading ? TPair<int32, int32>(INDEX_NONE, INDEX_NONE) : ResidentsByNumber[Number];
		Ar << Number << Who.Key << Who.Value;
		Residents.Add(Number, Who);
	}

	// Their days, by Number: the routine each keeps, their home, a staff's shop.
	TArray<uint32> WithDays;
	DaysByNumber.GetKeys(WithDays);
	WithDays.Sort();
	int32 NumDays = WithDays.Num();
	Ar << NumDays;
	TMap<uint32, FDay> DaysRead;
	for (int32 Index = 0; Index < NumDays && !Ar.IsError(); ++Index)
	{
		uint32 Number = bLoading ? 0 : WithDays[Index];
		FDay Day = bLoading ? FDay() : DaysByNumber[Number];
		Ar << Number << Day.Routine << Day.Home << Day.Shop << Day.Share << Day.Jitter;
		DaysRead.Add(Number, Day);
	}

	// Their reactions, by Number (Life.md, Reactions): the stimuli are over a load, what each was doing about one is not.
	TArray<uint32> Reacting;
	Reactions.GetKeys(Reacting);
	Reacting.Sort();
	int32 NumReactions = Reacting.Num();
	Ar << NumReactions;
	TMap<uint32, FReaction> ReactionsRead;
	for (int32 Index = 0; Index < NumReactions && !Ar.IsError(); ++Index)
	{
		uint32 Number = bLoading ? 0 : Reacting[Index];
		FReaction Reaction = bLoading ? FReaction() : Reactions[Number];
		uint8 Tier = uint8(Reaction.Tier);
		uint8 Kind = uint8(Reaction.Kind);
		uint8 Spread = uint8(Reaction.Spread);
		Ar << Number << Reaction.Incident << Tier << Kind << Reaction.Stage << Reaction.Until << Reaction.CoolUntil << Reaction.SpreadAt << Reaction.Origin
			<< Reaction.Away << Reaction.Felt << Reaction.Hop << Spread << Reaction.TurnBack;
		Reaction.Tier = EDreamCityReactionTier(FMath::Min<uint8>(Tier, uint8(EDreamCityReactionTier::Panic)));
		Reaction.Kind = EDreamCityStimulusReaction(FMath::Min<uint8>(Kind, uint8(EDreamCityStimulusReaction::Hurry)));
		Reaction.Spread = EDreamCityStimulusSpread(FMath::Min<uint8>(Spread, uint8(EDreamCityStimulusSpread::Full)));
		ReactionsRead.Add(Number, Reaction);
	}
	// What their behaviours order, under a reaction's.
	TArray<uint32> Ordered;
	BehaviourOrders.GetKeys(Ordered);
	Ordered.Sort();
	int32 NumOrdered = Ordered.Num();
	Ar << NumOrdered;
	TMap<uint32, FDreamCityPersonOrders> OrdersRead;
	for (int32 Index = 0; Index < NumOrdered && !Ar.IsError(); ++Index)
	{
		uint32 Number = bLoading ? 0 : Ordered[Index];
		FDreamCityPersonOrders Orders = bLoading ? FDreamCityPersonOrders() : BehaviourOrders[Number];
		Ar << Number << Orders.PaceFactor << Orders.bStand << Orders.TurnBack << Orders.JaywalkShare << Orders.JaywalkGap << Orders.JaywalkMaxLanes;
		OrdersRead.Add(Number, Orders);
	}

	// The people themselves.
	if (!bLoading)
	{
		return Sim->Serialize(Ar) && !Ar.IsError();
	}
	if (Ar.IsError() || !Sim->Serialize(Ar))
	{
		return false;
	}
	Clock.Pending = Pending;
	Clock.Taken = Taken;
	TripsByNumber = MoveTemp(TripsRead);
	NextToSend = Next;
	TripSteps = StepsTripped;
	ThinkSteps = StepsThought;
	TurnBacks = Turns;
	ResidentsByNumber = MoveTemp(Residents);
	DaysByNumber = MoveTemp(DaysRead);
	Reactions = MoveTemp(ReactionsRead);
	BehaviourOrders = MoveTemp(OrdersRead);
	TurnsKept.Reset();
	GatheringSaid.Reset();
	ResidentsOut.Reset();
	for (const TPair<uint32, TPair<int32, int32>>& Each : ResidentsByNumber)
	{
		ResidentsOut.Add(Each.Value);
	}
	OutCast = MoveTemp(CastAsWas);
	// None is an actor yet: each is the crowd's to move until made one again near the players, back on their feet.
	TArray<FDreamCityAgentHandle> Held;
	Sim->GetPeople().ForEach([&](const int32 Slot, const FDreamCityPerson& Person)
	{
		if (Person.bExternal)
		{
			Held.Add(Sim->GetPeople().HandleOf(Slot));
		}
	});
	for (const FDreamCityAgentHandle& Person : Held)
	{
		Sim->SetExternal(Person, false);
	}
	// Those going to a point of a point component's: its points numbered afresh, on their way no more, walking on.
	TSet<uint32> ToNowhere;
	for (const TPair<uint32, FTrip>& Each : TripsByNumber)
	{
		if (Each.Value.Place == SpotPlaceSaved)
		{
			ToNowhere.Add(Each.Key);
		}
	}
	if (!ToNowhere.IsEmpty())
	{
		TArray<FDreamCityAgentHandle> Going;
		Sim->GetPeople().ForEach([&](const int32 Slot, const FDreamCityPerson& Person)
		{
			if (ToNowhere.Contains(Person.Number))
			{
				Going.Add(Sim->GetPeople().HandleOf(Slot));
			}
		});
		for (const FDreamCityAgentHandle& Person : Going)
		{
			Sim->ClearGoal(Person);
		}
		for (const uint32 Number : ToNowhere)
		{
			TripsByNumber.Remove(Number);
		}
	}
	return true;
}

void UDreamCityCrowdComponent::RestoreAgents(const FInstancedStruct& State)
{
	if (const FDreamCityCrowdSaved* Saved = State.GetPtr<FDreamCityCrowdSaved>())
	{
		Restoring = *Saved;
	}
	PreparedRound = INDEX_NONE;
}

UDreamCityTrainsComponent* UDreamCityCrowdComponent::FindTrains() const
{
	const UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this);
	const UDreamCityData* Data = SourceCity();
	return Agents && Data ? Agents->FindAgents<UDreamCityTrainsComponent>([Data](const UDreamCityTrainsComponent& Trains) { return Trains.GetAgentsCity() == Data; }) : nullptr;
}

FDreamCitySpotRef UDreamCityCrowdComponent::SpotOfPlace(const int32 Place) const
{
	if (IsSpotPlace(Place))
	{
		return SpotPlaces[Place - Places->GetPlaces().Num()].Spot;
	}
	const UDreamCityData* Data = SourceCity();
	if (!Places || !Data || !Places->GetPlaces().IsValidIndex(Place) || Places->GetPlaces()[Place].Item == INDEX_NONE)
	{
		return FDreamCitySpotRef();
	}
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this);
	const FDreamCityPlace& At = Places->GetPlaces()[Place];
	return Interaction ? Interaction->RefOf(*Data, At.Item, At.Spot) : FDreamCitySpotRef();
}

FDreamCitySpotUser UDreamCityCrowdComponent::UserOf(const uint32 Number) const
{
	if (Characters && CastNumbers.Contains(Number))
	{
		if (const FCastState* State = CastStates.FindByPredicate([Number](const FCastState& Each) { return Each.Number == Number; });
			State && Characters->Members.IsValidIndex(State->Member))
		{
			return FDreamCitySpotUser::OfCast(Characters->Members[State->Member].Name);
		}
	}
	return FDreamCitySpotUser::OfPerson(this, int32(Number));
}

int32 UDreamCityCrowdComponent::ChooseFree(const TConstArrayView<int32> Candidates, const FDreamCitySpotUser& User, const FVector& From, FDreamCityRandom& Random,
	const double MinDistance, const double MaxDistance, const int32 Nearest) const
{
	if (!Places)
	{
		return INDEX_NONE;
	}
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this);
	TArray<int32> Left(Candidates);
	// Drawn as Choose draws, those someone else has put aside: the same draws again for the same table.
	for (int32 Tries = 0; Tries < 16; ++Tries)
	{
		const int32 Place = ChooseAmong(Left, From, Random, MinDistance, MaxDistance, Nearest);
		if (Place == INDEX_NONE)
		{
			return INDEX_NONE;
		}
		const FDreamCitySpotRef Spot = SpotOfPlace(Place);
		if (!Spot.IsValid() || !Interaction || Interaction->CanTake(Spot, User))
		{
			return Place;
		}
		Left.RemoveSingle(Place);
	}
	return INDEX_NONE;
}

bool UDreamCityCrowdComponent::HoldPlace(const int32 Place, const uint32 Number, const double WalkSeconds, const bool bUse)
{
	const FDreamCitySpotRef Spot = SpotOfPlace(Place);
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this);
	if (!Spot.IsValid() || !Interaction)
	{
		// Everyone's: what they held before let go.
		LetGoOf(Number);
		return true;
	}
	const FDreamCitySpotUser User = UserOf(Number);
	if (const FHeldSpot* Held = Holding.Find(Number); Held && !(Held->User == User))
	{
		LetGoOf(Number);
	}
	if (!(bUse ? Interaction->Occupy(Spot, User) : Interaction->Reserve(Spot, User, WalkSeconds)))
	{
		return false;
	}
	FHeldSpot& Held = Holding.FindOrAdd(Number);
	Held.Spot = Spot;
	Held.User = User;
	Held.Place = Place;
	return true;
}

void UDreamCityCrowdComponent::LetGoOf(const uint32 Number)
{
	FHeldSpot Held;
	if (!Holding.RemoveAndCopyValue(Number, Held))
	{
		return;
	}
	if (UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this))
	{
		Interaction->Release(Held.Spot, Held.User);
	}
}

void UDreamCityCrowdComponent::TendHolding(TSet<uint32>& OutLost)
{
	if (Holding.IsEmpty() || !Sim)
	{
		return;
	}
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this);
	TMap<uint32, int32> Here;
	const TDreamCityAgentPool<FDreamCityPerson>& Crowd = Sim->GetPeople();
	Crowd.ForEach([this, &Here](const int32 Slot, const FDreamCityPerson& Person)
	{
		if (Holding.Contains(Person.Number))
		{
			Here.Add(Person.Number, Slot);
		}
	});
	TArray<uint32> Numbers;
	Holding.GetKeys(Numbers);
	Numbers.Sort();
	const bool bRenew = TripSteps % 30 == 0;
	for (const uint32 Number : Numbers)
	{
		const FHeldSpot Held = Holding[Number];
		const int32* Slot = Here.Find(Number);
		if (!Slot)
		{
			// Gone from the walkways: what they held let go.
			LetGoOf(Number);
			continue;
		}
		const FDreamCityOccupant* Holder = Interaction ? Interaction->FindHolder(Held.Spot) : nullptr;
		if (!Holder || !(Holder->User == Held.User))
		{
			// Put off it, or it lost, or their reservation run out.
			Holding.Remove(Number);
			OutLost.Add(Number);
			continue;
		}
		if (bRenew && Holder->State == EDreamCitySpotState::Reserved && FindPlace(Held.Place))
		{
			const FDreamCityPerson& Person = *Crowd.Find(Crowd.HandleOf(*Slot));
			const double Far = FVector::Dist(Sim->LocationOf(Person.Place), PlaceAt(Held.Place).Location);
			Interaction->Renew(Held.Spot, Held.User, Far / FMath::Max(Person.Pace, 50.0));
		}
	}
}

void UDreamCityCrowdComponent::SitToWait(const FDreamCityAgentHandle& Handle, const FDreamCityPerson& Person, const FDreamCityPlace& Stop, const FTrip& Trip)
{
	if (!Places)
	{
		return;
	}
	// The city's, and the point components' near the stop -- a bench put down by hand under its shelter.
	TArray<int32> Seats(ShelterSeats);
	TArray<int32> Stands(StandPoints);
	if (const TArray<int32>* Theirs = SpotPlacesByTag.Find(DreamCity::Interaction::Seat))
	{
		Seats.Append(Theirs->FilterByPredicate([this](const int32 Place) { return PlaceAt(Place).Tags.Contains(DreamCityCrowdComponentPrivate::Sheltered); }));
	}
	if (const TArray<int32>* Theirs = SpotPlacesByTag.Find(DreamCity::Interaction::Stand))
	{
		Stands.Append(*Theirs);
	}
	// In the rain, standing under a shelter only (Life.md, Rain).
	if (bRaining)
	{
		Stands.RemoveAll([this](const int32 Place) { return IsOpenToRain(Place); });
	}
	if (Seats.IsEmpty() && Stands.IsEmpty())
	{
		return;
	}
	FDreamCityRandom Random(DreamCity::SeedFor(TripSeed, *FString::Printf(TEXT("%u/%d/wait"), Person.Number, Trip.Leg)));
	const FDreamCitySpotUser User = UserOf(Person.Number);
	for (const TArray<int32>* Candidates : { &Seats, &Stands })
	{
		const int32 Place = ChooseFree(*Candidates, User, Stop.Location, Random, 0.0, StopSeatReach, 1);
		if (Place != INDEX_NONE && HoldPlace(Place, Person.Number, 0.0, true))
		{
			SitAt(Handle, Person, Place);
			return;
		}
	}
}

bool UDreamCityCrowdComponent::SitAt(const FDreamCityAgentHandle& Handle, const FDreamCityPerson& Person, const int32 Place)
{
	const FDreamCitySpotRef Spot = SpotOfPlace(Place);
	UDreamCityInteractionSubsystem* Interaction = Spot.IsValid() ? UDreamCityInteractionSubsystem::Get(this) : nullptr;
	FDreamCityFoundSpot Found;
	if (!Interaction || !Sim || !Interaction->Resolve(Spot, Found))
	{
		return false;
	}
	// Its way in nearest them, on the ground where they stand: out from it by half its room and a step.
	const FVector Here = Sim->LocationOf(Person.Place);
	const FDreamCitySpot& At = Found.Spot;
	const FVector Point = At.Transform.GetLocation();
	const double Out = (At.Kind == DreamCity::Interaction::Lie ? 25.0 : At.Width * 0.5) + 45.0;
	FVector Way(Point.X, Point.Y, Here.Z);
	double Best = TNumericLimits<double>::Max();
	for (const FVector& Side : At.Enter)
	{
		const FVector Each = FVector(Point.X, Point.Y, Here.Z) + Side.GetSafeNormal2D() * Out;
		if (const double Far = FVector::DistSquared2D(Each, Here); Far < Best)
		{
			Best = Far;
			Way = Each;
		}
	}
	const uint8 Pose = At.Kind == DreamCity::Interaction::Seat ? 1 : At.Kind == DreamCity::Interaction::Lean ? 2 : At.Kind == DreamCity::Interaction::Lie ? 3 : 0;
	if (!Sim->SitDown(Handle, FTransform(At.Transform.GetRotation(), Point), Way, Pose))
	{
		return false;
	}
	Seated.Add(Person.Number, FSeat{ Spot, At.Kind });
	return true;
}

void UDreamCityCrowdComponent::HearSpotLost(const FDreamCitySpotLost& Lost)
{
	if (!Sim || Lost.Why != EDreamCitySpotLoss::Lost || Lost.User.Kind != EDreamCitySpotUserKind::Person || Lost.User.Object.Get() != this)
	{
		return;
	}
	const uint32 Number = uint32(Lost.User.Number);
	const FSeat* At = Seated.Find(Number);
	if (!At || At->Spot != Lost.Spot)
	{
		return;
	}
	FDreamCityAgentHandle Handle;
	const TDreamCityAgentPool<FDreamCityPerson>& Crowd = Sim->GetPeople();
	Crowd.ForEach([&](const int32 Slot, const FDreamCityPerson& Person)
	{
		Handle = !Handle.IsValid() && Person.Number == Number ? Crowd.HandleOf(Slot) : Handle;
	});
	if (!Handle.IsValid())
	{
		return;
	}
	// What they held let go as the next step's trips find it so; up now.
	Seated.Remove(Number);
	Sim->GetUp(Handle, /*bAtOnce*/ true);
}

void UDreamCityCrowdComponent::TendSeated()
{
	// Everyone looked at, whoever is held or not: a save taken back has people at points and nothing of theirs held.
	if (!Sim)
	{
		return;
	}
	// Told as a point is lost from under someone, to be on their feet at once.
	if (!SpotLostHearing.IsValid())
	{
		if (UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this))
		{
			SpotLostHearing = Interaction->OnSpotLost.AddUObject(this, &UDreamCityCrowdComponent::HearSpotLost);
			SpotLostFrom = Interaction;
		}
	}
	TArray<FDreamCityAgentHandle> Rising;
	TSet<uint32> Here;
	const TDreamCityAgentPool<FDreamCityPerson>& Crowd = Sim->GetPeople();
	Crowd.ForEach([&](const int32 Slot, const FDreamCityPerson& Person)
	{
		const EDreamCityAtSpot Stage = Person.AtSpot.Stage;
		const FSeat* At = Seated.Find(Person.Number);
		// Walking in through a door, at no point anyone holds.
		if (Stage == EDreamCityAtSpot::None || GoingIn.Contains(Person.Number))
		{
			return;
		}
		Here.Add(Person.Number);
		if (Stage == EDreamCityAtSpot::Rising || Stage == EDreamCityAtSpot::Leaving)
		{
			return;
		}
		// At a point no longer theirs: up.
		const FHeldSpot* Held = Holding.Find(Person.Number);
		if (!At || !Held || Held->Spot != At->Spot || !StillHolds(Held->Place, int32(Person.Number)))
		{
			Rising.Add(Crowd.HandleOf(Slot));
		}
	});
	for (const FDreamCityAgentHandle& Handle : Rising)
	{
		if (const FDreamCityPerson* Person = Crowd.Find(Handle))
		{
			Seated.Remove(Person->Number);
		}
		Sim->GetUp(Handle);
	}
	// Those back on the walkway, or gone, at none.
	for (auto It = Seated.CreateIterator(); It; ++It)
	{
		if (!Here.Contains(It.Key()))
		{
			It.RemoveCurrent();
		}
	}
}

int32 UDreamCityCrowdComponent::TakePlace(const FName Goal, const FVector& From, FDreamCityRandom& Random, const double MaxDistance, const int32 Number,
	const TConstArrayView<FName> Tags)
{
	if (!Places)
	{
		return INDEX_NONE;
	}
	TArray<int32> Candidates;
	PlacesForGoal(Goal, Candidates);
	if (!Tags.IsEmpty())
	{
		Candidates.RemoveAll([this, &Tags](const int32 Place)
		{
			const TArray<FName>& Has = PlaceAt(Place).Tags;
			return Tags.ContainsByPredicate([&Has](const FName Tag) { return !Has.Contains(Tag); });
		});
	}
	const int32 Place = ChooseFree(Candidates, UserOf(uint32(Number)), From, Random, 0.0, MaxDistance, 1);
	if (Place == INDEX_NONE)
	{
		return INDEX_NONE;
	}
	const double Far = FVector::Dist(From, PlaceAt(Place).Location);
	return HoldPlace(Place, uint32(Number), Far / FMath::Max(double(WalkSpeed), 50.0), false) ? Place : INDEX_NONE;
}

bool UDreamCityCrowdComponent::DescribeHeldSpot(const int32 Number, FDreamCityHeldSpot& Out) const
{
	Out = FDreamCityHeldSpot();
	const FHeldSpot* Held = Holding.Find(uint32(Number));
	UDreamCityInteractionSubsystem* Interaction = Held ? UDreamCityInteractionSubsystem::Get(this) : nullptr;
	FDreamCityFoundSpot Found;
	if (!Interaction || !Interaction->Resolve(Held->Spot, Found) || !(Found.Holder == Held->User))
	{
		return false;
	}
	Out.Kind = Found.Spot.Kind;
	Out.Location = Found.Spot.Transform.GetLocation();
	Out.bInUse = Found.State == EDreamCitySpotState::Used;
	// As the behaviours last ran; else looked for, where none run.
	const FDreamCityPerson* Person = FindPerson(Number);
	if (!Person && Sim)
	{
		Sim->GetPeople().ForEach([&Person, Number](const int32, const FDreamCityPerson& Each)
		{
			Person = !Person && int32(Each.Number) == Number ? &Each : Person;
		});
	}
	Out.bThere = Seated.Contains(uint32(Number)) && Person && Person->AtSpot.Stage == EDreamCityAtSpot::There;
	Out.Tags = Found.Spot.Point ? Found.Spot.Point->Tags : TArray<FString>();
	return true;
}

void UDreamCityCrowdComponent::FreePlace(const int32 Place, const int32 Number)
{
	if (const FHeldSpot* Held = Holding.Find(uint32(Number)); Held && Held->Place == Place)
	{
		LetGoOf(uint32(Number));
	}
}

int32 UDreamCityCrowdComponent::HolderOf(const int32 Place) const
{
	const FDreamCitySpotRef Spot = SpotOfPlace(Place);
	const UDreamCityInteractionSubsystem* Interaction = Spot.IsValid() ? UDreamCityInteractionSubsystem::Get(this) : nullptr;
	const FDreamCityOccupant* Holder = Interaction ? Interaction->FindHolder(Spot) : nullptr;
	if (!Holder)
	{
		return INDEX_NONE;
	}
	for (const TPair<uint32, FHeldSpot>& Each : Holding)
	{
		if (Each.Value.Spot == Spot && Each.Value.User == Holder->User)
		{
			return int32(Each.Key);
		}
	}
	return INDEX_NONE;
}

bool UDreamCityCrowdComponent::StillHolds(const int32 Place, const int32 Number) const
{
	const FDreamCitySpotRef Spot = SpotOfPlace(Place);
	const UDreamCityInteractionSubsystem* Interaction = Spot.IsValid() ? UDreamCityInteractionSubsystem::Get(this) : nullptr;
	if (!Interaction)
	{
		return true;
	}
	const FDreamCityOccupant* Holder = Interaction->FindHolder(Spot);
	const FHeldSpot* Held = Holding.Find(uint32(Number));
	return Holder && Held && Held->Spot == Spot && Holder->User == Held->User;
}

bool UDreamCityCrowdComponent::PlanBoarding(FDreamCityBoardRule& Rule, FDreamCityRandom& Random) const
{
	const UDreamCityData* Data = SourceCity();
	if (!Data || !Places)
	{
		return false;
	}
	const FVector From = Rule.Agent.Location;
	double Best = TNumericLimits<double>::Max();
	const auto Consider = [&](const int32 Place, const bool bByRoad, const int32 Along, const int32 At)
	{
		if (!Places->GetPlaces().IsValidIndex(Place) || Places->GetPlaces()[Place].WalkEdge == INDEX_NONE)
		{
			return;
		}
		const double Distance = FVector::Dist(Places->GetPlaces()[Place].Location, From);
		if (Distance < Best && Distance <= Rule.MaxDistance)
		{
			Best = Distance;
			Rule.Place = Place;
			Rule.bByRoad = bByRoad;
			Rule.Along = Along;
			Rule.From = At;
		}
	};
	// The bus and tram lines' stops, each where people wait for it.
	for (int32 Line = 0; Line < Data->Traffic.Lines.Num(); ++Line)
	{
		const FDreamCityLine& Each = Data->Traffic.Lines[Line];
		if (!Rule.Line.IsNone() && Each.Name != Rule.Line)
		{
			continue;
		}
		for (const int32 Place : Places->WithTag(DreamCity::PointTags::Stop))
		{
			const FDreamCityId Stop = StopOf(Places->GetPlaces()[Place]);
			const int32 At = Each.Stops.IndexOfByPredicate([&Stop](const FDreamCityLineStop& Of) { return Of.Id == Stop; });
			if (At != INDEX_NONE)
			{
				Consider(Place, true, Line, At);
			}
		}
	}
	// The rail lines' stations, by their ways up.
	for (int32 Station = 0; Station < Data->Transit.Stations.Num(); ++Station)
	{
		const int32 Line = Data->Transit.Stations[Station].Line;
		if (!Data->Transit.Lines.IsValidIndex(Line) || (!Rule.Line.IsNone() && Data->Transit.Lines[Line].Name != Rule.Line))
		{
			continue;
		}
		for (const int32 Side : { 1, -1 })
		{
			Consider(Places->StationAccess(Station, Side, /*bEither*/ false), false, Line, Station);
		}
	}
	if (Rule.Place == INDEX_NONE)
	{
		return false;
	}
	// Off at To, by name, or at another drawn for them.
	TArray<int32> Others;
	if (Rule.bByRoad)
	{
		const FDreamCityLine& Line = Data->Traffic.Lines[Rule.Along];
		for (int32 Stop = 0; Stop < Line.Stops.Num(); ++Stop)
		{
			if (Stop != Rule.From && (Rule.To.IsNone() || Line.Stops[Stop].Name == Rule.To))
			{
				Others.Add(Stop);
			}
		}
	}
	else
	{
		for (int32 Station = 0; Station < Data->Transit.Stations.Num(); ++Station)
		{
			if (Station != Rule.From && Data->Transit.Stations[Station].Line == Rule.Along && (Rule.To.IsNone() || Data->Transit.Stations[Station].Name == Rule.To))
			{
				Others.Add(Station);
			}
		}
	}
	if (Others.IsEmpty())
	{
		return false;
	}
	Rule.Off = Others[FMath::Min(int32(Random.Fraction() * Others.Num()), Others.Num() - 1)];
	return true;
}

bool UDreamCityCrowdComponent::BoardByRule(const FDreamCityPerson& Person, const FDreamCityBoardRule& Rule, const FTrip& Trip)
{
	const UDreamCityData* Data = SourceCity();
	if (!Data || !Places || !Places->GetPlaces().IsValidIndex(Rule.Place))
	{
		return false;
	}
	if (Rule.bByRoad)
	{
		UDreamCityTrafficComponent* Lines = FindTraffic();
		const FDreamCityId Stop = StopOf(Places->GetPlaces()[Rule.Place]);
		return Lines && Lines->Board(this, Person.Kind, NAME_None, Stop, DreamCity::SeedFor(TripSeed, *FString::Printf(TEXT("%u/%d/ride"), Person.Number, Trip.Leg)), Rule.Off);
	}
	UDreamCityTrainsComponent* Trains = FindTrains();
	const FDreamCityPlace& Place = Places->GetPlaces()[Rule.Place];
	return Trains && Trains->Board(this, Person.Kind, NAME_None, Rule.From, Rule.Off, Place.bOnPlatform ? Place.Side : 0);
}

FDreamCityId UDreamCityCrowdComponent::StopOf(const FDreamCityPlace& Place) const
{
	const UDreamCityData* Data = SourceCity();
	return Data && Place.Tags.Contains(DreamCity::PointTags::Stop) && Data->Points.IsValidIndex(Place.Point) ? Data->Points[Place.Point].Id : FDreamCityId();
}

bool UDreamCityCrowdComponent::GoByTrain(const FDreamCityPerson& Person, const FDreamCityPlace& Place, FTrip& Trip)
{
	UDreamCityTrainsComponent* Trains = FindTrains();
	const UDreamCityData* Data = SourceCity();
	if (!Trains || !Data || !Data->Transit.Stations.IsValidIndex(Place.Station))
	{
		return false;
	}
	// Another station of the line, drawn for them.
	const int32 Line = Data->Transit.Stations[Place.Station].Line;
	TArray<int32> Others;
	for (int32 Station = 0; Station < Data->Transit.Stations.Num(); ++Station)
	{
		if (Station != Place.Station && Data->Transit.Stations[Station].Line == Line)
		{
			Others.Add(Station);
		}
	}
	if (Others.IsEmpty())
	{
		return false;
	}
	FDreamCityRandom Random(DreamCity::SeedFor(TripSeed, *FString::Printf(TEXT("%u/%d/ride"), Person.Number, Trip.Leg)));
	const int32 Destination = Others[FMath::Min(int32(Random.Fraction() * Others.Num()), Others.Num() - 1)];
	return Trains->Board(this, Person.Kind, NAME_None, Place.Station, Destination, Place.bOnPlatform ? Place.Side : 0);
}

void UDreamCityCrowdComponent::TakeBack(const FDreamCityPassenger& Passenger)
{
	if (!Sim || !Places)
	{
		return;
	}
	int32 Access = INDEX_NONE;
	if (Passenger.Line != INDEX_NONE)
	{
		// Off a bus or tram: at their stop.
		const UDreamCityData* Data = SourceCity();
		const FDreamCityLine* Line = Data && Data->Traffic.Lines.IsValidIndex(Passenger.Line) ? &Data->Traffic.Lines[Passenger.Line] : nullptr;
		const FDreamCityId Stop = Line && Line->Stops.IsValidIndex(Passenger.Destination) ? Line->Stops[Passenger.Destination].Id : FDreamCityId();
		for (const int32 Candidate : Places->WithTag(DreamCity::PointTags::Stop))
		{
			Access = Access == INDEX_NONE && Stop.IsValid() && StopOf(Places->GetPlaces()[Candidate]) == Stop ? Candidate : Access;
		}
	}
	else
	{
		Access = Places->StationAccess(Passenger.Station, Passenger.Side);
	}
	if (Access == INDEX_NONE)
	{
		return;
	}
	const FDreamCityPlace& Place = Places->GetPlaces()[Access];
	FDreamCityPersonPlace Back;
	Back.Edge = Place.WalkEdge;
	Back.Distance = Place.WalkDistance;
	const FDreamCityAgentHandle Handle = Sim->Add(Back, Passenger.Kind);
	const FDreamCityPerson* Person = Sim->GetPeople().Find(Handle);
	if (!Person)
	{
		return;
	}
	// Off the train, on somewhere the hour says.
	FTrip Trip;
	Trip.Leg = 1;
	if (SendSomewhere(Handle, *Person, Trip))
	{
		TripsByNumber.Add(Person->Number, Trip);
	}
	else
	{
		TripsByNumber.Add(Person->Number, FTrip());
		Sim->ClearGoal(Handle);
	}
}

UStaticMesh* UDreamCityCrowdComponent::RiderMesh(const int32 Kind, FTransform& OutPlacement) const
{
	if (!KindMeshes.IsValidIndex(Kind) || !MeshPlacements.IsValidIndex(Kind))
	{
		return nullptr;
	}
	OutPlacement = MeshPlacements[Kind];
	return KindMeshes[Kind];
}

bool UDreamCityCrowdComponent::LeavesTheWay(const FDreamCityPerson& Person) const
{
	const FDreamCityBrain* Brain = Brains.Find(int32(Person.Number));
	if (!Brain || Brain->Mind.FindRule<FDreamCityFollowRoutineRule>())
	{
		return true;
	}
	const FDreamCityWayRule* Way = Brain->Mind.FindRule<FDreamCityWayRule>();
	return !Brain->Mind.FindRule<FDreamCityGoalRule>() && (!Way || Way->Mode == EDreamCityWayMode::Weighted);
}

bool UDreamCityCrowdComponent::SendSomewhere(const FDreamCityAgentHandle& Handle, const FDreamCityPerson& Person, FTrip& Trip)
{
	const UDreamCityData* Data = SourceCity();
	if (!Places || !Sim || !Data)
	{
		return false;
	}
	IndexLifePlaces();
	FDreamCityRandom Random(DreamCity::SeedFor(TripSeed, *FString::Printf(TEXT("%u/%d"), Person.Number, Trip.Leg++)));
	const FDay Day = DayOf(Person);
	const FDreamCityLife& Life = DreamCity::Life::LifeOf(*Data);
	const double Hour = HourNow() + Day.Jitter;
	const FVector From = Sim->LocationOf(Person.Place);
	// What their day has them do now (Life.md, Routines), and where: a shop's staff to their shop through its hours, home after.
	TArray<int32> Candidates;
	bool bHome = false;
	bool bRainedOff = false;
	double Least = MinTripDistance;
	const FDreamCityRoutine* Routine = Life.Routines.IsValidIndex(Day.Routine) ? &Life.Routines[Day.Routine] : nullptr;
	const TConstArrayView<FDreamCityShop> Shops = DreamCity::Life::ShopsOf(*Data);
	if (Routine && Routine->bStaff)
	{
		if (Shops.IsValidIndex(Day.Shop) && DreamCity::Life::IsOnShiftAt(*Routine, Shops[Day.Shop].Hours, Hour))
		{
			const int32 Lot = Data->Lots.IndexOfByPredicate([&](const FDreamCityLot& Each) { return Each.Id == Shops[Day.Shop].Shop.Lot; });
			if (const TArray<int32>* Doors = LotPlaces.Find(Lot))
			{
				Candidates = *Doors;
				Least = 0.0;
				// Into their shop's room where it has one: never by a door of its behind the room, into the empty building.
				const FDreamCityShopId Theirs = Shops[Day.Shop].Shop;
				TArray<int32> IntoRoom = Candidates.FilterByPredicate([this, &Theirs](const int32 Place)
				{
					const FDreamCityShopId* Of = RoomDoorPlaces.Find(Place);
					return Of && *Of == Theirs;
				});
				if (!IntoRoom.IsEmpty())
				{
					Candidates = MoveTemp(IntoRoom);
				}
			}
		}
		else
		{
			bHome = true;
		}
	}
	else if (const FDreamCityRoutineStep* Step = Routine ? DreamCity::Life::ActivityAt(*Routine, Hour, Day.Share) : nullptr)
	{
		// Walking about, going nowhere in particular.
		if (Step->Activity == EDreamCityActivity::Wander)
		{
			return false;
		}
		bHome = Step->Activity == EDreamCityActivity::Home;
		// Of where it goes, one drawn that there are places for: open shops of a category, lots of a use, places of a tag, seats.
		TArray<FName> Goals = Step->Goals;
		for (const FString& Seat : Step->Seats)
		{
			Goals.Add(FName(*Seat));
		}
		if (Goals.IsEmpty() && Step->Activity == EDreamCityActivity::Work)
		{
			Goals.Add(TEXT("Office"));
		}
		for (int32 Tries = Goals.Num(); !bHome && Candidates.IsEmpty() && Tries > 0; --Tries)
		{
			const int32 Pick = FMath::Min(int32(Random.Fraction() * Goals.Num()), Goals.Num() - 1);
			const FName Goal = Goals[Pick];
			Goals.RemoveAt(Pick);
			if (CategoryPlaces.Contains(Goal))
			{
				ShopPlacesOf(Goal, Hour, Candidates);
			}
			else
			{
				PlacesForGoal(Goal, Candidates);
			}
			// In the rain, nowhere out in it (Life.md, Rain).
			bRainedOff |= bRaining && Candidates.RemoveAll([this](const int32 Place) { return IsOpenToRain(Place); }) > 0;
		}
		// Nowhere dry to go: home out of it.
		bHome = bHome || (bRainedOff && Candidates.IsEmpty());
	}
	else
	{
		bHome = true;
	}
	// Home: a resident to their own door, a passer-by to a home of their day's, theirs from then on.
	if (bHome)
	{
		if (const TArray<int32>* Doors = Data->Lots.IsValidIndex(Day.Home) ? LotPlaces.Find(Day.Home) : nullptr)
		{
			Candidates = *Doors;
			Least = 0.0;
		}
		else
		{
			PlacesForGoal(TEXT("Home"), Candidates);
		}
	}
	const int32 Place = Candidates.IsEmpty() ? INDEX_NONE : ChooseFree(Candidates, UserOf(Person.Number), From, Random, Least, TripDistance, 8);
	if (bHome && Place != INDEX_NONE && Day.Home == INDEX_NONE)
	{
		DaysByNumber.FindOrAdd(Person.Number).Home = PlaceAt(Place).Lot;
	}
	if (Place == INDEX_NONE || !Sim->SetGoal(Handle, PlaceAt(Place).WalkEdge, PlaceAt(Place).WalkDistance))
	{
		LetGoOf(Person.Number);
		return false;
	}
	// The point someone uses it is held for them on their way: what they held before let go.
	if (!HoldPlace(Place, Person.Number, FVector::Dist(From, PlaceAt(Place).Location) / FMath::Max(Person.Pace, 50.0), false))
	{
		LetGoOf(Person.Number);
	}
	Trip.Place = Place;
	Trip.StayUntil = -1.0;
	Trip.Then = INDEX_NONE;
	return true;
}

void UDreamCityCrowdComponent::TendPassUse(const FDreamCityAgentHandle& Handle, const FDreamCityPerson& Person, FTrip& Trip)
{
	FDreamCityRandom Random(DreamCity::SeedFor(TripSeed, *FString::Printf(TEXT("%u/%d/pass/%d"), Person.Number, Trip.Leg, TripSteps)));
	if (!Sim || !Places || Random.Fraction() >= PassUseChance)
	{
		return;
	}
	// A free point of the kind use with one of its tags near them, not the one they go to.
	TArray<int32> Candidates;
	for (const FName& Tag : PassUseTags)
	{
		TArray<int32> Tagged;
		PlacesForGoal(Tag, Tagged);
		for (const int32 Each : Tagged)
		{
			if (Each != Trip.Place && PlaceAt(Each).Tags.Contains(DreamCity::Interaction::Use))
			{
				Candidates.AddUnique(Each);
			}
		}
	}
	if (bRaining)
	{
		Candidates.RemoveAll([this](const int32 Place) { return IsOpenToRain(Place); });
	}
	const FVector From = Sim->LocationOf(Person.Place);
	const int32 Place = ChooseFree(Candidates, UserOf(Person.Number), From, Random, 0.0, PassUseReach, 4);
	if (Place == INDEX_NONE || !HoldPlace(Place, Person.Number, FVector::Dist(From, PlaceAt(Place).Location) / FMath::Max(Person.Pace, 50.0), false))
	{
		return;
	}
	if (!Sim->SetGoal(Handle, PlaceAt(Place).WalkEdge, PlaceAt(Place).WalkDistance))
	{
		// Nowhere to walk to it from here: on as they were.
		LetGoOf(Person.Number);
		Sim->SetGoal(Handle, PlaceAt(Trip.Place).WalkEdge, PlaceAt(Trip.Place).WalkDistance);
		return;
	}
	Trip.Then = Trip.Place;
	Trip.Place = Place;
	Trip.StayUntil = -1.0;
}

UDreamCityCrowdComponent::EDreamCityThroughDoor UDreamCityCrowdComponent::ThroughDoor(const FDreamCityAgentHandle& Handle, const FDreamCityPerson& Person,
	const FDreamCityPlace& Place, const bool bHomeAsTheyWill)
{
	const UDreamCityData* Data = SourceCity();
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this);
	const int32 Door = Interaction && Data && Data->Points.IsValidIndex(Place.Point) ? Interaction->DoorOfPoint(*Data, Data->Points[Place.Point].Id) : INDEX_NONE;
	// A way in with no door to open -- one the bake made, a gap in a wall: in.
	if (Door == INDEX_NONE)
	{
		return EDreamCityThroughDoor::In;
	}
	const UWorld* World = GetWorld();
	const double Now = World ? World->GetTimeSeconds() : 0.0;
	if (const double* Goes = Entering.Find(Person.Number))
	{
		if (Now < *Goes)
		{
			return EDreamCityThroughDoor::Opening;
		}
		// Open: through it and a little past it, out of sight, then in -- the door shutting behind them of itself.
		if (!GoingIn.Contains(Person.Number))
		{
			FDreamCityDoorWay Way;
			if (Interaction->DoorWay(*Data, Door, Way) && Sim->SitDown(Handle, FTransform(FRotationMatrix::MakeFromX(Way.In).ToQuat(), Way.Beyond), Way.Beyond, /*Pose*/ 0))
			{
				GoingIn.Add(Person.Number);
				return EDreamCityThroughDoor::Opening;
			}
		}
		else if (Person.AtSpot.Stage == EDreamCityAtSpot::Going)
		{
			return EDreamCityThroughDoor::Opening;
		}
		Entering.Remove(Person.Number);
		GoingIn.Remove(Person.Number);
		return EDreamCityThroughDoor::In;
	}
	// A home's door: the crowd's own trips go home as they always have, until the city's life sends its residents each to their
	// own and has them asked (bAskHomeDoors).
	FDreamCityDoorQuery Query;
	if (bHomeAsTheyWill && !bAskHomeDoors && Interaction->QueryDoor(*Data, Door, Query) && Query.Kind == EDreamCityDoorKind::Home)
	{
		return EDreamCityThroughDoor::In;
	}
	const FDreamCitySpotUser User = UserOf(Person.Number);
	AActor* Actor = ActorOf(Handle.Index, Person);
	// Far from the players: in, or kept out, as its lock says, nothing opened.
	if (!Actor)
	{
		return Interaction->IsDoorLocked(*Data, Door, User) == EDreamCityDoorAccess::Open ? EDreamCityThroughDoor::In : EDreamCityThroughDoor::KeptOut;
	}
	// Near them: the door opened for real, and in once it is open.
	if (!Interaction->OpenDoor(*Data, Door, User, EDreamCityDoorSide::Outside, /*bForce*/ false, Actor))
	{
		return EDreamCityThroughDoor::KeptOut;
	}
	const FDreamCityKitDoor* Block = Interaction->DoorBlockOf(*Data, Door);
	Entering.Add(Person.Number, Now + (Block && Block->Kind != EDreamCityDoorOpening::Pass ? Block->Time : 0.3));
	return EDreamCityThroughDoor::Opening;
}

void UDreamCityCrowdComponent::TendTrips()
{
	DREAMCITY_SCOPE(STAT_DreamCityTrips);
	if (!Sim || !Places || Places->GetPlaces().IsEmpty())
	{
		return;
	}
	const double Now = Sim->GetTime();
	const TDreamCityAgentPool<FDreamCityPerson>& Crowd = Sim->GetPeople();
	enum class EDo : uint8
	{
		Send,
		Arrive,
		Reroute,
		Forget,
		Resend,
		PassUse,
	};
	const bool bPassUse = PassUseChance > 0.0f && !PassUseTags.IsEmpty();
	TArray<TTuple<FDreamCityAgentHandle, uint32, EDo>> Doing;
	TSet<uint32> Lost;
	TendHolding(Lost);
	uint32 Newest = NextToSend;
	Crowd.ForEach([&](const int32 Slot, const FDreamCityPerson& Person)
	{
		const FDreamCityAgentHandle Handle = Crowd.HandleOf(Slot);
		const FTrip* Trip = TripsByNumber.Find(Person.Number);
		// Reacting to a stimulus: theirs to do until it is done, their day after (Life.md, Reactions).
		if (const FReaction* Reacting = Reactions.Find(Person.Number); Reacting && Reacting->Kind != EDreamCityStimulusReaction::None)
		{
			return;
		}
		if (Person.Number >= NextToSend)
		{
			Newest = FMath::Max(Newest, Person.Number + 1);
			if (CastNumbers.Contains(Person.Number))
			{
				return;
			}
			if (!ResidentsByNumber.Contains(Person.Number))
			{
				MakeResident(Handle, Person);
			}
			if (!Trip && LeavesTheWay(Person))
			{
				Doing.Emplace(Handle, Person.Number, EDo::Send);
			}
			return;
		}
		// Following their routine as their behaviour has them: sent as their day has them, a trip of their behaviour's given up,
		// and looked at again now and then while their day has them nowhere to go.
		if (!Person.bExternal && (!Trip || Trip->bByBehaviour) && (TripSteps + Person.Number) % 20 == 0 && FollowsRoutine(Person.Number))
		{
			Doing.Emplace(Handle, Person.Number, EDo::Send);
			return;
		}
		if (!Trip || Person.bExternal)
		{
			return;
		}
		if (Lost.Contains(Person.Number) && !Trip->bByBehaviour && SpotOfPlace(Trip->Place).IsValid())
		{
			// Put off the point they went to, or it lost: somewhere else. A behaviour's own sees it of itself.
			Doing.Emplace(Handle, Person.Number, EDo::Resend);
		}
		else if (Person.bArrived)
		{
			Doing.Emplace(Handle, Person.Number, EDo::Arrive);
		}
		else if (Person.GoalEdge == INDEX_NONE)
		{
			Doing.Emplace(Handle, Person.Number, EDo::Forget);
		}
		else if (!Person.Route.IsEmpty() && Person.NextEdge != Person.Route[0])
		{
			Doing.Emplace(Handle, Person.Number, EDo::Reroute);
		}
		else if (bPassUse && !Trip->bByBehaviour && Trip->Then == INDEX_NONE && (TripSteps + Person.Number) % 20 == 0)
		{
			// Walking on, looked at now and then: something to use on their way.
			Doing.Emplace(Handle, Person.Number, EDo::PassUse);
		}
	});
	NextToSend = Newest;

	TArray<FDreamCityAgentHandle> Gone;
	for (const TTuple<FDreamCityAgentHandle, uint32, EDo>& Each : Doing)
	{
		const FDreamCityAgentHandle& Handle = Each.Get<0>();
		const uint32 Number = Each.Get<1>();
		const FDreamCityPerson* Person = Crowd.Find(Handle);
		if (!Person)
		{
			continue;
		}
		switch (Each.Get<2>())
		{
		case EDo::Send:
		{
			FTrip Trip;
			if (SendSomewhere(Handle, *Person, Trip))
			{
				TripsByNumber.Add(Number, Trip);
			}
			break;
		}
		case EDo::Forget:
			TripsByNumber.Remove(Number);
			Entering.Remove(Number);
			GoingIn.Remove(Number);
			LetGoOf(Number);
			break;
		case EDo::PassUse:
			TendPassUse(Handle, *Person, TripsByNumber[Number]);
			break;
		case EDo::Resend:
		{
			FTrip& Trip = TripsByNumber[Number];
			if (!SendSomewhere(Handle, *Person, Trip))
			{
				Sim->ClearGoal(Handle);
				TripsByNumber.Remove(Number);
			}
			break;
		}
		case EDo::Reroute:
		{
			const FTrip& Trip = TripsByNumber[Number];
			const FDreamCityPlace& Place = PlaceAt(Trip.Place);
			if (!Sim->SetGoal(Handle, Place.WalkEdge, Place.WalkDistance))
			{
				Sim->ClearGoal(Handle);
				TripsByNumber.Remove(Number);
				LetGoOf(Number);
			}
			break;
		}
		case EDo::Arrive:
		{
			FTrip& Trip = TripsByNumber[Number];
			const FDreamCityPlace& Place = PlaceAt(Trip.Place);
			// Come to a point someone uses: in use, theirs. Taken from under them meanwhile, the crowd's own trips go elsewhere.
			if (Trip.StayUntil < 0.0 && !Trip.bTold && SpotOfPlace(Trip.Place).IsValid() && !HoldPlace(Trip.Place, Number, 0.0, true) && !Trip.bByBehaviour)
			{
				if (!SendSomewhere(Handle, *Person, Trip))
				{
					Sim->ClearGoal(Handle);
					TripsByNumber.Remove(Number);
				}
				break;
			}
			if (Person->AtSpot.Stage == EDreamCityAtSpot::None && !Seated.Contains(Number) && StillHolds(Trip.Place, int32(Number)) && SpotOfPlace(Trip.Place).IsValid())
			{
				SitAt(Handle, *Person, Trip.Place);
			}
			if (Trip.bByBehaviour)
			{
				// Their behaviour sees them come, and the city hears it; in, where it said so.
				// Come where their Board rule sends them: on what comes there.
				if (const FDreamCityBrain* Riding = Brains.Find(int32(Number)))
				{
					if (const FDreamCityBoardRule* Board = Riding->Mind.FindRule<FDreamCityBoardRule>(); Board && Board->Place == Trip.Place && BoardByRule(*Person, *Board, Trip))
					{
						Gone.Add(Handle);
						break;
					}
				}
				if (!Trip.bTold)
				{
					Trip.bTold = true;
					if (FDreamCityBrain* Brain = Brains.Find(int32(Number)))
					{
						++Brain->Mind.Arrivals;
						Brain->bWoken = true;
					}
					UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this);
					if (Agents)
					{
						FDreamCityAgentEvent Event;
						Event.Tag = DreamCity::Tags::PersonArrived;
						Event.Location = Place.Location;
						Agents->Tell(MoveTemp(Event));
					}
				}
				// In, where it said so: through its door as it opens; kept out by its lock, they stand there as their behaviour has them.
				if (Trip.bEnter)
				{
					const EDreamCityThroughDoor Through = ThroughDoor(Handle, *Person, Place, /*bHomeAsTheyWill*/ false);
					if (Through == EDreamCityThroughDoor::In)
					{
						Gone.Add(Handle);
					}
					else if (Through == EDreamCityThroughDoor::KeptOut)
					{
						Trip.bEnter = false;
					}
				}
				break;
			}
			const bool bOpen = Place.Tags.Contains(DreamCity::PointTags::Entry) || Place.Use == TEXT("Park") || Place.Use == TEXT("Plaza") || Place.Use == TEXT("Square");
			// At a bus or tram stop: waiting there for whatever comes, a while, and on it as it does.
			UDreamCityTrafficComponent* Lines = Trip.bForLine || (Trip.StayUntil < 0.0 && Place.Tags.Contains(DreamCity::PointTags::Stop)) ? FindTraffic() : nullptr;
			const FDreamCityId Stop = Lines ? StopOf(Place) : FDreamCityId();
			if (Lines && Stop.IsValid() && Lines->ServesStop(Stop))
			{
				if (!Trip.bForLine)
				{
					Trip.bForLine = true;
					Trip.StayUntil = Now + LineWait;
					SitToWait(Handle, *Person, Place, Trip);
				}
				else if (Seated.Contains(Number) || Person->AtSpot.Stage != EDreamCityAtSpot::None)
				{
					// Sat waiting: up as one comes with room, and on it once back where they wait.
					if (Lines->HasRoomAt(Stop))
					{
						LetGoOf(Number);
					}
				}
				else if (Lines->Board(this, Person->Kind, NAME_None, Stop, DreamCity::SeedFor(TripSeed, *FString::Printf(TEXT("%u/%d/ride"), Number, Trip.Leg))))
				{
					Gone.Add(Handle);
				}
				else if (Now >= Trip.StayUntil)
				{
					Trip.bForLine = false;
					if (!SendSomewhere(Handle, *Person, Trip))
					{
						Sim->ClearGoal(Handle);
						TripsByNumber.Remove(Number);
					}
				}
			}
			else if (Place.Station != INDEX_NONE && Trip.StayUntil < 0.0 && GoByTrain(*Person, Place, Trip))
			{
				Gone.Add(Handle);
			}
			else if (Place.Tags.Contains(DreamCity::PointTags::Door) && !bOpen)
			{
				// Through its door as it opens for them; kept out by its lock, somewhere else.
				const EDreamCityThroughDoor Through = ThroughDoor(Handle, *Person, Place, /*bHomeAsTheyWill*/ true);
				if (Through == EDreamCityThroughDoor::In)
				{
					Gone.Add(Handle);
				}
				else if (Through == EDreamCityThroughDoor::KeptOut && !SendSomewhere(Handle, *Person, Trip))
				{
					Sim->ClearGoal(Handle);
					TripsByNumber.Remove(Number);
					LetGoOf(Number);
				}
			}
			else if (Trip.StayUntil < 0.0)
			{
				// A while, or at a point of the kind use -- a machine, a bin -- a moment.
				FDreamCityRandom Random(DreamCity::SeedFor(TripSeed, *FString::Printf(TEXT("%u/%d/stay"), Number, Trip.Leg)));
				const bool bUse = Place.Tags.Contains(DreamCity::Interaction::Use);
				const float Least = bUse ? MinUseStay : MinStay;
				const float Most = bUse ? MaxUseStay : MaxStay;
				Trip.StayUntil = Now + Random.Range(FMath::Min(Least, Most), FMath::Max(Least, Most));
			}
			else if (Now >= Trip.StayUntil)
			{
				// Used on their way: on where they were going. Else somewhere else.
				const int32 Then = Trip.Then;
				Trip.Then = INDEX_NONE;
				if (Then != INDEX_NONE && Places->GetPlaces().IsValidIndex(Then) && Sim->SetGoal(Handle, PlaceAt(Then).WalkEdge, PlaceAt(Then).WalkDistance))
				{
					LetGoOf(Number);
					Trip.Place = Then;
					Trip.StayUntil = -1.0;
				}
				else if (!SendSomewhere(Handle, *Person, Trip))
				{
					Sim->ClearGoal(Handle);
					TripsByNumber.Remove(Number);
					LetGoOf(Number);
				}
			}
			break;
		}
		}
	}
	for (const FDreamCityAgentHandle& Handle : Gone)
	{
		if (const FDreamCityPerson* Person = Crowd.Find(Handle))
		{
			TripsByNumber.Remove(Person->Number);
			Entering.Remove(Person->Number);
			GoingIn.Remove(Person->Number);
			LetGoOf(Person->Number);
		}
		Sim->Remove(Handle);
	}
	// Now and then, the trips of those gone some other way, and the residents back home.
	if (++TripSteps % 150 == 0 || TripsByNumber.Num() > Crowd.Num() * 2)
	{
		TSet<uint32> Here;
		Crowd.ForEach([&Here](const int32, const FDreamCityPerson& Person) { Here.Add(Person.Number); });
		for (auto It = TripsByNumber.CreateIterator(); It; ++It)
		{
			if (!Here.Contains(It.Key()))
			{
				It.RemoveCurrent();
			}
		}
		for (auto It = DaysByNumber.CreateIterator(); It; ++It)
		{
			if (!Here.Contains(It.Key()))
			{
				It.RemoveCurrent();
			}
		}
		for (auto It = ResidentsByNumber.CreateIterator(); It; ++It)
		{
			if (!Here.Contains(It.Key()))
			{
				ResidentsOut.Remove(It.Value());
				It.RemoveCurrent();
			}
		}
	}
}

void UDreamCityCrowdComponent::HearEvent(const FDreamCityAgentEvent& Event)
{
	// A delivery van come to stand at a shop's door: someone to come out to it, as the crowd next steps.
	if (Event.Tag == DreamCity::Tags::VehicleDelivering && FetchReach > 0.0f)
	{
		const FDreamCityDutyEvent* Told = Event.Payload.GetPtr<FDreamCityDutyEvent>();
		if (Told && !Told->bEnd && Told->Lot.IsValid())
		{
			FetchCalls.Emplace(Event.Location, Told->Lot);
		}
	}
	if (bFlushing || Brains.Num() == 0)
	{
		return;
	}
	for (const FNear& Entry : Near)
	{
		const AActor* Actor = Entry.Actor.Get();
		if (!Actor || (Event.Actor.Get() != Actor && Event.Other.Get() != Actor))
		{
			continue;
		}
		if (FDreamCityBrain* Brain = Brains.Find(int32(Entry.Number)))
		{
			Brains.Send(*Brain, Event.Tag, FConstStructView::Make(Event));
		}
	}
}

bool UDreamCityCrowdComponent::SendToAgent(const int32 Number, const FGameplayTag Tag, const FConstStructView Payload)
{
	FDreamCityBrain* Brain = Brains.Find(Number);
	if (!Brain)
	{
		return false;
	}
	Brains.Send(*Brain, Tag, Payload);
	return true;
}

void UDreamCityCrowdComponent::SendToAll(const FGameplayTag Tag, const FConstStructView Payload)
{
	Brains.ForEach([this, Tag, Payload](FDreamCityBrain& Brain) { Brains.Send(Brain, Tag, Payload); });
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
		GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, SeenPastBlockade),
		GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, WalkSpeed), GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, SpeedSpread),
		GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, Acceleration), GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, Deceleration),
		GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, LookAhead), GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, Gap),
		GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, SideSpeed), GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, AlongWeight),
		GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, CornerWeight), GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, CrossingWeight),
		GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, OpenWeight),
		GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, CrossingMargin), GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, CrossingHurry),
		GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, SirenLead),
		GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, JaywalkShare), GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, JaywalkGap),
		GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, JaywalkMaxLanes),
		GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, bActors), GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, ActorRadius),
		GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, MaxActors), GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, StaggerSpeed),
		GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, KnockDownSpeed), GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, ThrowSpeed),
		GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, DodgeTime), GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, DodgeSpeed),
		GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, DodgeFromSpeed), GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, DodgeClearance),
		GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, FarThinkRate),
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

namespace DreamCity::Crowd
{
	void NameFigureAssets(const TFunctionRef<void(const FString& Path)> Name)
	{
		Name(DreamCityCrowdComponentPrivate::FigureMesh);
	}
}
