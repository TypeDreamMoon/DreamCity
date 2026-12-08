// Copyright DreamMoon. All Rights Reserved.

// A world's cities' pieces that move, as something hits or kicks them: given a body of their own to go as their react says,
// drawn where they come to rest; made ready -- a body, still -- before something fast reaches them; and heard hit unawares.

#include "Components/InstancedStaticMeshComponent.h"
#include "DreamCityAgentEvents.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityData.h"
#include "DreamCityInteraction.h"
#include "DreamCityInteractionEvents.h"
#include "DreamCityInteractionSubsystem.h"
#include "DreamCityPieceActor.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInterface.h"
#include "PhysicsEngine/BodySetup.h"
#include "StructUtils/InstancedStruct.h"

namespace DreamCityInteractionMovingPrivate
{
	/** How a piece hit at Velocity goes: as fast, a little up off the ground. */
	FVector GoingAt(const FVector& Velocity)
	{
		return Velocity + FVector(0.0, 0.0, Velocity.Size() * 0.15);
	}

	/** A piece leaning further than this lies fallen: its points put off. */
	constexpr double FallenAt = 30.0;
}

int32 UDreamCityInteractionSubsystem::ItemOf(const UDreamCityData& City, const FDreamCityId& Piece)
{
	TMap<FDreamCityId, int32>* Items = ItemsOf.Find(TObjectKey<UDreamCityData>(&City));
	if (!Items)
	{
		Items = &ItemsOf.Add(TObjectKey<UDreamCityData>(&City), DreamCity::Interaction::ItemsByPiece(City.Interaction));
	}
	const int32* Found = Items->Find(Piece);
	return Found ? *Found : INDEX_NONE;
}

const FDreamCityKitReact* UDreamCityInteractionSubsystem::ReactOf(const UDreamCityData& City, const int32 Item) const
{
	const FDreamCityInteractionItems& Items = City.Interaction.Items;
	if (!Items.Templates.IsValidIndex(Item) || !City.Interaction.Templates.IsValidIndex(Items.Templates[Item]))
	{
		return nullptr;
	}
	const FDreamCityKitReact& React = City.Interaction.Templates[Items.Templates[Item]].Interaction.React;
	return React.bSaid ? &React : nullptr;
}

ADreamCityPieceActor* UDreamCityInteractionSubsystem::FindPromoted(const UDreamCityData& City, const FDreamCityId& Piece) const
{
	const FPromoted* Found = Promoted.Find({ TObjectKey<UDreamCityData>(&City), Piece });
	return Found ? Found->Actor.Get() : nullptr;
}

ADreamCityPieceActor* UDreamCityInteractionSubsystem::Promote(const UDreamCityData& City, const FDreamCityId& Piece)
{
	const FPieceKey Key(TObjectKey<UDreamCityData>(&City), Piece);
	if (FPromoted* Was = Promoted.Find(Key); Was && Was->Actor.IsValid())
	{
		return Was->Actor.Get();
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}
	// What draws it now: drawn moved or changed by the interaction, else its city's instance.
	FPromoted Made;
	Made.City = &City;
	Made.Item = ItemOf(City, Piece);
	UInstancedStaticMeshComponent* Original = nullptr;
	int32 Instance = INDEX_NONE;
	const FDreamCityPieceState* State = PieceStateOf(City, Piece);
	if (State && State->IsDrawnElsewhere() && !State->Mesh.IsNull())
	{
		Made.Mesh = State->Mesh;
		Made.Materials = State->Materials;
		Made.CustomData = State->CustomData;
		Made.From = State->Where == EDreamCityPieceWhere::Moved ? State->Transform : State->Baked;
	}
	else if ((!State || !State->HidesOriginal()) && FindDrawn(City, Piece, Original, Instance) && Instance < Original->GetInstanceCount())
	{
		Original->GetInstanceTransform(Instance, Made.From, /*bWorldSpace*/ true);
		Made.bFromOriginal = true;
		Made.Mesh = Original->GetStaticMesh();
		for (int32 Slot = 0; Slot < Original->GetNumMaterials(); ++Slot)
		{
			Made.Materials.Add(Original->GetMaterial(Slot));
		}
		const int32 Floats = Original->NumCustomDataFloats;
		Made.CustomData = TArray<float>(Original->PerInstanceSMCustomData.GetData() + Instance * Floats, Floats);
	}
	else
	{
		return nullptr;
	}
	UStaticMesh* Mesh = Made.Mesh.LoadSynchronous();
	if (!Mesh)
	{
		return nullptr;
	}
	const FDreamCityKitReact* React = ReactOf(City, Made.Item);
	const bool bFromOriginal = Made.bFromOriginal;
	const FTransform From = Made.From;
	ADreamCityPieceActor* Actor = TakeBody(Key, MoveTemp(Made), *Mesh, React ? React->Mass : 0.0);
	// What drew it hidden: its original, its instance taken from the interaction's.
	if (Actor && bFromOriginal)
	{
		Redraw(*Original, Instance, FTransform(From.GetRotation(), From.GetLocation(), FVector::ZeroVector));
	}
	return Actor;
}

ADreamCityPieceActor* UDreamCityInteractionSubsystem::TakeBody(const FPieceKey& Key, FPromoted&& Made, UStaticMesh& Mesh, const double Mass)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}
	// A body from the pool, or one more while there are fewer than may be.
	ADreamCityPieceActor* Actor = nullptr;
	for (ADreamCityPieceActor* Each : Pool)
	{
		if (Each && !Each->IsTakenUp())
		{
			Actor = Each;
			break;
		}
	}
	if (!Actor)
	{
		if (Pool.Num() >= MaxPromoted)
		{
			if (World->GetTimeSeconds() - SaidPoolFull >= 1.0)
			{
				SaidPoolFull = World->GetTimeSeconds();
				const UDreamCityData* Of = Made.City.Get();
				UE_LOG(LogDreamCityInteraction, Display, TEXT("DCI1010: %d pieces have bodies of their own already: %s of %s is not given one now"), MaxPromoted, *Key.Value.ToString(),
					Of ? *Of->City : TEXT("a city gone"));
			}
			return nullptr;
		}
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Actor = World->SpawnActor<ADreamCityPieceActor>(Params);
		if (!Actor)
		{
			return nullptr;
		}
		Actor->OnHit = [this](ADreamCityPieceActor& Hit, UPrimitiveComponent* Other, const FVector& NormalImpulse, const FHitResult& Result)
		{
			PieceHit(Hit, Other, NormalImpulse, Result);
		};
		Pool.Add(Actor);
	}
	TArray<UMaterialInterface*> Materials;
	for (const TSoftObjectPtr<UMaterialInterface>& Material : Made.Materials)
	{
		Materials.Add(Material.LoadSynchronous());
	}
	Actor->TakeUp(&Mesh, Materials, Made.CustomData, Made.From, Mass);
	Made.Actor = Actor;
	Made.WantedAt = World->GetTimeSeconds();
	Promoted.Add(Key, MoveTemp(Made));
	UndrawMoved(Key);
	return Actor;
}

void UDreamCityInteractionSubsystem::Demote(const FPieceKey& Key, const bool bMoved)
{
	using namespace DreamCityInteractionMovingPrivate;
	FPromoted Was;
	if (!Promoted.RemoveAndCopyValue(Key, Was))
	{
		return;
	}
	ADreamCityPieceActor* Actor = Was.Actor.Get();
	const UDreamCityData* City = Was.City.Get();
	if (!City)
	{
		if (Actor)
		{
			Actor->PutAway();
		}
		return;
	}
	// A piece flung from one broken: drawn where it came to rest, nobody's piece, kept no more than the one it came from.
	if (Was.FragmentOf.IsValid())
	{
		if (Actor && bMoved)
		{
			FDreamCityPieceState Lies;
			Lies.Where = EDreamCityPieceWhere::Moved;
			Lies.Transform = Actor->PieceTransform();
			Lies.Mesh = Was.Mesh;
			Lies.Materials = Was.Materials;
			Actor->PutAway();
			DrawMoved(Key, Lies);
		}
		else if (Actor)
		{
			Actor->PutAway();
		}
		return;
	}
	if (!bMoved || !Actor)
	{
		// Made ready and let be: drawn as it was before.
		if (Actor)
		{
			Actor->PutAway();
		}
		const FDreamCityPieceState* State = PieceStateOf(*City, Key.Value);
		if (State && State->IsDrawnElsewhere())
		{
			DrawMoved(Key, *State);
		}
		else if (Was.bFromOriginal && (!State || !State->HidesOriginal()))
		{
			UInstancedStaticMeshComponent* Original = nullptr;
			int32 Instance = INDEX_NONE;
			if (FindDrawn(*City, Key.Value, Original, Instance))
			{
				Redraw(*Original, Instance, Was.From);
			}
		}
		return;
	}
	// Come to rest: moved to where it lies, fallen where it leans far, as long as its react says.
	FDreamCityPieceState State;
	if (const FDreamCityPieceState* Before = PieceStateOf(*City, Key.Value))
	{
		State = *Before;
	}
	if (Was.bFromOriginal && !State.bBakedKnown)
	{
		State.Baked = Was.From;
		State.bBakedKnown = true;
	}
	State.Where = EDreamCityPieceWhere::Moved;
	State.Transform = Actor->PieceTransform();
	State.Mesh = Was.Mesh;
	State.Materials = Was.Materials;
	State.CustomData = Was.CustomData;
	const bool bFallen = Actor->LeanDegrees() > FallenAt;
	State.Off = bFallen ? State.Off | DreamCity::Interaction::PieceOff::Knocked : State.Off & ~DreamCity::Interaction::PieceOff::Knocked;
	if (const FDreamCityKitReact* React = ReactOf(*City, Was.Item); React && State.Owner.IsNone())
	{
		switch (React->Restore)
		{
		case EDreamCityRestore::Never:
			State.Restore = EDreamCityPieceRestore::Never;
			break;
		case EDreamCityRestore::Round:
			State.Restore = EDreamCityPieceRestore::Round;
			break;
		default:
			State.Restore = EDreamCityPieceRestore::Unseen;
			State.RestoreAfter = React->Restore == EDreamCityRestore::Unseen && React->RestoreAfter > 0.0 ? React->RestoreAfter : 600.0;
			break;
		}
	}
	// Thrown, or let fall as what it stood on was taken: kept where it lies until a new round, as a piece moved is.
	if ((Was.bCarried || Was.bKeep) && State.Owner.IsNone())
	{
		State.Restore = EDreamCityPieceRestore::Round;
	}
	State.Off &= ~DreamCity::Interaction::PieceOff::Taken;
	State.Holder = FDreamCitySpotUser();
	const FVector Rested = Actor->GetActorLocation();
	Actor->PutAway();
	SetPieceState(*City, Key.Value, State);
	if (Was.Item != INDEX_NONE && !bFallen)
	{
		SetPieceOff(*City, Was.Item, DreamCity::Interaction::PieceOff::Knocked, false);
	}
	if (Was.bCarried)
	{
		TellCarried(DreamCity::Tags::PieceMoved, *City, Key.Value, Was.Item, nullptr, FDreamCitySpotUser(), false, Rested);
	}
}

bool UDreamCityInteractionSubsystem::Knock(const UDreamCityData& City, const FDreamCityId& Piece, const FVector& Velocity, AActor* By, const double Mass)
{
	return KnockGoing(City, Piece, Velocity, Velocity, By, Mass);
}

bool UDreamCityInteractionSubsystem::KnockGoing(const UDreamCityData& City, const FDreamCityId& Piece, const FVector& Came, const FVector& Going, AActor* By,
	const double Mass)
{
	const int32 Item = ItemOf(City, Piece);
	const FDreamCityKitReact* React = ReactOf(City, Item);
	if (!React)
	{
		return false;
	}
	// Of what came, what the piece feels -- two bouncing apart, at most all -- and goes at, the two going on together.
	const double Own = Mass > 0.0 ? MassOfPiece(City, Piece, Item) : 0.0;
	const double Felt = Own > 0.0 ? FMath::Min(1.0, 2.0 * Mass / (Mass + Own)) : 1.0;
	const double Given = Own > 0.0 ? Mass / (Mass + Own) : 1.0;
	if (Came.Size() * Felt < React->Speed)
	{
		return false;
	}
	return SetGoing(City, Piece, React->Knock, Going * Given, By, false);
}

double UDreamCityInteractionSubsystem::MassOfPiece(const UDreamCityData& City, const FDreamCityId& Piece, const int32 Item)
{
	if (const FDreamCityKitReact* React = ReactOf(City, Item); React && React->Mass > 0.0)
	{
		return React->Mass;
	}
	if (const ADreamCityPieceActor* Actor = FindPromoted(City, Piece); Actor && Actor->Body && Actor->Body->IsPhysicsStateCreated())
	{
		return Actor->Body->GetMass();
	}
	UInstancedStaticMeshComponent* Drawn = nullptr;
	int32 Instance = INDEX_NONE;
	const UStaticMesh* Mesh = FindDrawn(City, Piece, Drawn, Instance) ? Drawn->GetStaticMesh() : nullptr;
	UBodySetup* Setup = Mesh ? Mesh->GetBodySetup() : nullptr;
	return Setup ? Setup->CalculateMass(Drawn) : 0.0;
}

void UDreamCityInteractionSubsystem::HitBy(const UDreamCityData& City, const FDreamCityId& Piece, AActor* Other, const UPrimitiveComponent* OtherComp,
	const FVector& NormalImpulse, const FVector& At)
{
	const FVector Now = VelocityOf(Other, OtherComp);
	FVector Came = ApproachOf(Other, OtherComp, NormalImpulse, At);
	FVector Going = Came;
	TArray<FDreamCityMover> Movers;
	if (const UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this); Agents && Other)
	{
		Agents->GetMovers(Movers);
	}
	if (const FDreamCityMover* Mover = Movers.FindByPredicate([Other](const FDreamCityMover& Each) { return Other && Each.Actor.Get() == Other; }))
	{
		Going = Mover->Velocity;
		Came = Mover->Velocity.SizeSquared() > Came.SizeSquared() ? Mover->Velocity : Came;
	}
	else if (const FDreamCityKitReact* React = ReactOf(City, ItemOf(City, Piece)))
	{
		Going = Came.GetClampedToMaxSize(FMath::Max(Now.Size(), React->Speed));
	}
	const double Mass = OtherComp && OtherComp->IsSimulatingPhysics() ? double(OtherComp->GetMass()) : 0.0;
	KnockGoing(City, Piece, Came, Going, Other, Mass);
}

bool UDreamCityInteractionSubsystem::Kick(const UDreamCityData& City, const FDreamCityId& Piece, const FVector& Velocity, AActor* By)
{
	const int32 Item = ItemOf(City, Piece);
	const FDreamCityKitReact* React = ReactOf(City, Item);
	if (!React || Velocity.Size() < React->Speed)
	{
		return false;
	}
	return SetGoing(City, Piece, React->Kick != EDreamCityPieceReaction::Unsaid ? React->Kick : React->Knock, Velocity, By, true);
}

bool UDreamCityInteractionSubsystem::SetGoing(const UDreamCityData& City, const FDreamCityId& Piece, const EDreamCityPieceReaction Reaction, const FVector& Velocity, AActor* By,
	const bool bKick)
{
	using namespace DreamCityInteractionMovingPrivate;
	const int32 Item = ItemOf(City, Piece);
	const FDreamCityKitReact* Kit = ReactOf(City, Item);
	if (!Kit || Item == INDEX_NONE)
	{
		return false;
	}
	// In someone's hands: it goes as they do.
	if (const FPromoted* Body = Promoted.Find(FPieceKey(TObjectKey<UDreamCityData>(&City), Piece)); Body && Body->bHeld)
	{
		return false;
	}
	const FVector Where = FVector(City.Interaction.Items.Locations[Item]);
	switch (Reaction)
	{
	case EDreamCityPieceReaction::Tip:
	case EDreamCityPieceReaction::Fly:
	case EDreamCityPieceReaction::Slide:
	{
		ADreamCityPieceActor* Actor = Promote(City, Piece);
		if (!Actor)
		{
			return false;
		}
		FPromoted& Made = Promoted.FindChecked(FPieceKey(TObjectKey<UDreamCityData>(&City), Piece));
		if (Actor->IsLoose())
		{
			// Going already: hit again, set going again.
			Actor->Body->SetPhysicsLinearVelocity(GoingAt(Velocity));
			return true;
		}
		Made.bKicked = bKick;
		Made.Reaction = Reaction;
		Actor->LetGo(Reaction, bKick ? Velocity : GoingAt(Velocity));
		SetPieceOff(City, Item, DreamCity::Interaction::PieceOff::Knocked, true);
		// A lamp knocked over shines no more, nor glows.
		if (SetLightsOff(City, Item, true) && Made.CustomData.Num() >= 8)
		{
			for (int32 Float = 5; Float < 8; ++Float)
			{
				Made.CustomData[Float] = 0.0f;
			}
			Actor->Drawn->SetCustomData(0, Made.CustomData, /*bMarkRenderStateDirty*/ true);
		}
		TellPiece(bKick ? DreamCity::Tags::PieceKicked : DreamCity::Tags::PieceKnocked, City, Piece, Item, By, Velocity, Reaction, Actor->GetActorLocation());
		return true;
	}
	case EDreamCityPieceReaction::Break:
		return BreakPiece(City, Piece, Item, *Kit, Velocity, By);
	case EDreamCityPieceReaction::Bend:
	{
		UStaticMesh* Bent = Kit->Bent.IsEmpty() ? nullptr : LoadObject<UStaticMesh>(nullptr, *Kit->Bent, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Bent)
		{
			return false;
		}
		const FPieceKey Key(TObjectKey<UDreamCityData>(&City), Piece);
		if (Promoted.Contains(Key))
		{
			Demote(Key, false);
		}
		FDreamCityPieceState State;
		if (const FDreamCityPieceState* Before = PieceStateOf(City, Piece))
		{
			State = *Before;
		}
		if (State.Off & DreamCity::Interaction::PieceOff::Bent)
		{
			return false;
		}
		State.bReplaced = true;
		State.Mesh = Bent;
		State.Materials.Reset();
		State.Off |= DreamCity::Interaction::PieceOff::Bent;
		State.Restore = Kit->Restore == EDreamCityRestore::Never ? EDreamCityPieceRestore::Never : Kit->Restore == EDreamCityRestore::Round ? EDreamCityPieceRestore::Round
			: EDreamCityPieceRestore::Unseen;
		State.RestoreAfter = Kit->Restore == EDreamCityRestore::Unseen && Kit->RestoreAfter > 0.0 ? Kit->RestoreAfter : 600.0;
		SetPieceState(City, Piece, State);
		SetPieceOff(City, Item, DreamCity::Interaction::PieceOff::Bent, true);
		TellPiece(DreamCity::Tags::PieceBent, City, Piece, Item, By, Velocity, Reaction, Where);
		return true;
	}
	default:
		return false;
	}
}

void UDreamCityInteractionSubsystem::TendPromoted(const float DeltaTime)
{
	const UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this);
	TArray<FDreamCityMover> Movers;
	if (Agents)
	{
		Agents->GetMovers(Movers);
	}
	TArray<FPieceKey> Rested;
	for (TPair<FPieceKey, FPromoted>& Each : Promoted)
	{
		ADreamCityPieceActor* Actor = Each.Value.Actor.Get();
		if (!Actor || !Actor->IsLoose())
		{
			continue;
		}
		Actor->TendFoot();
		Each.Value.RestingFor = Actor->IsAtRest() ? Each.Value.RestingFor + DeltaTime : 0.0;
		// At rest a while, nothing fast near to set it going again: drawn where it lies. Fallen out of the world: the same.
		const FVector At = Actor->GetActorLocation();
		const bool bNear = Movers.ContainsByPredicate([&At](const FDreamCityMover& Mover)
		{
			return Mover.Velocity.SizeSquared() > FMath::Square(150.0) && FVector::DistSquared(Mover.Ground.GetLocation(), At) < FMath::Square(1000.0);
		});
		if ((Each.Value.RestingFor >= RestFor && !bNear) || At.Z < -100000.0)
		{
			Rested.Add(Each.Key);
		}
	}
	for (const FPieceKey& Key : Rested)
	{
		Demote(Key, true);
	}
}

void UDreamCityInteractionSubsystem::TendReady()
{
	using namespace DreamCity::Interaction::ItemFlags;
	UWorld* World = GetWorld();
	const UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this);
	if (!World || !Agents)
	{
		return;
	}
	const double Now = World->GetTimeSeconds();
	TArray<FDreamCityMover> Movers;
	Agents->GetMovers(Movers);
	// The cities drawn now.
	TMap<TObjectKey<UDreamCityData>, const UDreamCityData*> Drawing;
	for (const TPair<FDrawnKey, FDrawnCell>& Each : DrawnCells)
	{
		if (const UDreamCityData* City = Each.Value.City.Get())
		{
			Drawing.Add(TObjectKey<UDreamCityData>(City), City);
		}
	}
	// Ahead of each that moves fast -- a player a second's way, a vehicle half a second's, as wide as it is and a little more --
	// the pieces that react, nearest it first.
	TMap<FPieceKey, double> Wanted;
	for (const FDreamCityMover& Mover : Movers)
	{
		const double Speed = Mover.Velocity.Size2D();
		if (Speed < 150.0)
		{
			continue;
		}
		const APawn* Pawn = Cast<APawn>(Mover.Actor.Get());
		const bool bPlayer = Pawn && Pawn->IsPlayerControlled();
		const double Ahead = Speed * (bPlayer ? 1.0 : 0.5);
		const double Half = bPlayer ? 150.0 : Mover.HalfSize.Y + 50.0;
		const FVector From = Mover.Ground.GetLocation();
		const FVector Way = FVector(Mover.Velocity.X, Mover.Velocity.Y, 0.0).GetSafeNormal();
		const FVector Middle = From + Way * (Ahead * 0.5);
		for (const TPair<TObjectKey<UDreamCityData>, const UDreamCityData*>& Of : Drawing)
		{
			const UDreamCityData* City = Of.Value;
			TArray<int32> Items;
			const FDreamCityInteractionItems& Its = City->Interaction.Items;
			DreamCity::Interaction::FindItems(City->Interaction, Middle, Ahead * 0.5 + Half + 300.0, 300.0, 600.0,
				[&Its](const int32 Item) { return (Its.Flags[Item] & Reacts) && !(Its.Flags[Item] & Marked); }, 0, Items);
			for (const int32 Item : Items)
			{
				const FVector At = FVector(Its.Locations[Item]);
				const double Along = FVector::DotProduct(At - From, Way);
				const FVector Side = At - From - Way * Along;
				const FBox Box = DreamCity::Interaction::WorldBox(City->Interaction, Item);
				const double Radius = Box.IsValid ? Box.GetExtent().Size2D() : 50.0;
				if (Along < -Radius || Along > Ahead + Radius || Side.Size2D() > Half + Radius)
				{
					continue;
				}
				const FDreamCityKitReact* React = ReactOf(*City, Item);
				if (!React || (React->Knock == EDreamCityPieceReaction::Fixed && React->Kick == EDreamCityPieceReaction::Fixed) || React->Knock == EDreamCityPieceReaction::Bend)
				{
					continue;
				}
				const FPieceKey Key(TObjectKey<UDreamCityData>(City), Its.Pieces[Item]);
				double& Least = Wanted.FindOrAdd(Key, TNumericLimits<double>::Max());
				Least = FMath::Min(Least, FMath::Max(Along, 0.0));
			}
		}
	}
	for (TPair<FPieceKey, FPromoted>& Each : Promoted)
	{
		if (Wanted.Contains(Each.Key))
		{
			Each.Value.WantedAt = Now;
		}
	}
	// The nearest made ready, as many as there are bodies left for.
	Wanted.ValueSort([](const double A, const double B) { return A < B; });
	for (const TPair<FPieceKey, double>& Each : Wanted)
	{
		if (Promoted.Contains(Each.Key))
		{
			continue;
		}
		if (Promoted.Num() >= MaxPromoted)
		{
			break;
		}
		if (const UDreamCityData* const* City = Drawing.Find(Each.Key.Key))
		{
			Promote(**City, Each.Key.Value);
		}
	}
	// Those made ready and wanted no more for a second, put back as they were: none carried.
	TArray<FPieceKey> Unwanted;
	for (const TPair<FPieceKey, FPromoted>& Each : Promoted)
	{
		const ADreamCityPieceActor* Actor = Each.Value.Actor.Get();
		if (Actor && !Actor->IsLoose() && !Each.Value.bHeld && Now - Each.Value.WantedAt > 1.0)
		{
			Unwanted.Add(Each.Key);
		}
	}
	for (const FPieceKey& Key : Unwanted)
	{
		Demote(Key, false);
	}
}

FVector UDreamCityInteractionSubsystem::VelocityOf(const AActor* Other, const UPrimitiveComponent* OtherComp)
{
	if (OtherComp && OtherComp->IsSimulatingPhysics())
	{
		return OtherComp->GetPhysicsLinearVelocity();
	}
	return Other ? Other->GetVelocity() : FVector::ZeroVector;
}

bool UDreamCityInteractionSubsystem::IsCityPiece(const AActor* Actor) const
{
	for (const TPair<FPieceKey, FPromoted>& Each : Promoted)
	{
		if (Actor && Each.Value.Actor.Get() == Actor)
		{
			return true;
		}
	}
	return false;
}

FVector UDreamCityInteractionSubsystem::ApproachOf(const AActor* Other, const UPrimitiveComponent* OtherComp, const FVector& NormalImpulse, const FVector& At)
{
	const FVector Now = VelocityOf(Other, OtherComp);
	if (!OtherComp || !OtherComp->IsSimulatingPhysics() || NormalImpulse.IsNearlyZero())
	{
		return Now;
	}
	// What the hit gave it -- the engine says the impulse on either of the two -- pushes it away from where it hit, toward its
	// own middle: taken off how it goes now, how it came.
	const double Mass = FMath::Max(double(OtherComp->GetMass()), 1.0);
	const FVector Given = FVector::DotProduct(NormalImpulse, OtherComp->GetComponentLocation() - At) >= 0.0 ? NormalImpulse : -NormalImpulse;
	const FVector Came = Now - Given / Mass;
	return Came.SizeSquared() > Now.SizeSquared() ? Came : Now;
}

void UDreamCityInteractionSubsystem::OnMovingHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit)
{
	// The hit as it was on the city's instance, whichever of the two the engine says was hit.
	FHitResult OnPiece = Hit;
	if (Hit.GetComponent() != HitComponent)
	{
		OnPiece.Component = HitComponent;
		OnPiece.Item = Hit.MyItem != INDEX_NONE ? Hit.MyItem : Hit.Item;
	}
	const UDreamCityData* City = nullptr;
	FDreamCityId Piece;
	if (!ResolveHit(OnPiece, City, Piece) || !City)
	{
		return;
	}
	// None of the city's pieces knocks over another. Else how fast it came, not how it bounced: a heavy thing thrown back off
	// a piece still in the way came at it faster than it goes now, by as much as the frame's length had it bounce.
	if (!IsCityPiece(OtherActor))
	{
		HitBy(*City, Piece, OtherActor, OtherComp, NormalImpulse, FVector(Hit.ImpactPoint));
	}
}

void UDreamCityInteractionSubsystem::PieceHit(ADreamCityPieceActor& Piece, UPrimitiveComponent* Other, const FVector& NormalImpulse, const FHitResult& Hit)
{
	if (Piece.IsLoose())
	{
		return;
	}
	for (const TPair<FPieceKey, FPromoted>& Each : Promoted)
	{
		if (Each.Value.Actor.Get() == &Piece)
		{
			if (const UDreamCityData* City = Each.Value.City.Get(); City && !IsCityPiece(Other ? Other->GetOwner() : nullptr))
			{
				// Made ready and hit, as hit standing where it was baked: by how fast it came.
				const FPieceKey Key = Each.Key;
				AActor* By = Other ? Other->GetOwner() : nullptr;
				HitBy(*City, Key.Value, By, Other, NormalImpulse, FVector(Hit.ImpactPoint));
			}
			return;
		}
	}
}

void UDreamCityInteractionSubsystem::TellPiece(const FGameplayTag& Tag, const UDreamCityData& City, const FDreamCityId& Piece, const int32 Item, AActor* By,
	const FVector& Velocity, const EDreamCityPieceReaction Reaction, const FVector& Location)
{
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this);
	if (!Agents)
	{
		return;
	}
	FDreamCityPieceEvent Payload;
	Payload.City = &City;
	Payload.Piece = Piece;
	Payload.Item = Item;
	Payload.By = By;
	Payload.Velocity = Velocity;
	Payload.Reaction = Reaction;
	FDreamCityAgentEvent Event;
	Event.Tag = Tag;
	Event.Location = Location;
	Event.Other = By;
	Event.Speed = float(Velocity.Size());
	Event.Payload = FInstancedStruct::Make(Payload);
	Agents->Tell(MoveTemp(Event));
}
