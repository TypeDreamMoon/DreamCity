// Copyright DreamMoon. All Rights Reserved.

// A world's cities' pieces put back as they were baked: once unseen long enough, as a new round begins, by their owner, the
// oldest as too many are changed; what a save keeps of them and takes back; and the areas that change as they do.

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "DreamCityActor.h"
#include "DreamCityAgentEvents.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityData.h"
#include "DreamCityFootprintBelow.h"
#include "DreamCityInteraction.h"
#include "DreamCityInteractionSubsystem.h"
#include "DreamCityPieceActor.h"
#include "DreamCityRegionState.h"
#include "DrawDebugHelpers.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"

void UDreamCityInteractionSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	// A new round begun: everything as at the start.
	if (UDreamCityAgentsSubsystem* Agents = Collection.InitializeDependency<UDreamCityAgentsSubsystem>())
	{
		Hearing = Agents->OnAgentEvent.AddWeakLambda(this, [this](const FDreamCityAgentEvent& Event)
		{
			if (Event.Tag == DreamCity::Tags::RoundReset)
			{
				RestoreAll();
			}
		});
	}
	// The world's regions opened or shut: every door asked of again, as a door's rules changed.
	RegionsHearing = DreamCity::Regions::OnChanged().AddWeakLambda(this, [this](const UWorld& World)
	{
		if (&World == GetWorld())
		{
			RegionsChanged();
		}
	});
}

void UDreamCityInteractionSubsystem::DrawPieces() const
{
	static IConsoleVariable* Debug = IConsoleManager::Get().FindConsoleVariable(TEXT("DreamCity.Interact.Debug"));
	static IConsoleVariable* Reach = IConsoleManager::Get().FindConsoleVariable(TEXT("DreamCity.Interact.DebugReach"));
	UWorld* World = GetWorld();
	const UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this);
	if (!Debug || Debug->GetInt() <= 0 || !World || !Agents)
	{
		return;
	}
	const double Far = Reach ? Reach->GetFloat() : 3000.0;
	const TArray<FDreamCityViewer> Viewers = DreamCity::Agents::ViewersOf(*World);
	const auto Near = [&Viewers, Far](const FVector& At) { return DreamCity::Agents::NearestViewer(At, Viewers) <= Far; };
	const FColor MovedColour(108, 128, 152);
	const FColor HiddenColour(140, 140, 140);
	const FColor BodyColour(176, 138, 76);
	const FColor ChangedColour(146, 82, 78);
	for (const TPair<TObjectKey<UDreamCityData>, FCityPieces>& Of : Pieces)
	{
		if (!Of.Value.City.IsValid())
		{
			continue;
		}
		for (const TPair<FDreamCityId, FDreamCityPieceState>& Each : Of.Value.States.GetStates())
		{
			const FDreamCityPieceState& State = Each.Value;
			// Carried, drawn with the bodies below; put away, nowhere.
			if (State.Where == EDreamCityPieceWhere::Held || State.Where == EDreamCityPieceWhere::Stowed)
			{
				continue;
			}
			const FTransform& Where = State.Where == EDreamCityPieceWhere::Moved ? State.Transform : State.Baked;
			const UStaticMesh* Mesh = State.Mesh.Get();
			if (!Mesh || !Near(Where.GetLocation()))
			{
				continue;
			}
			const FBox Box = Mesh->GetBoundingBox();
			const FColor Colour = State.Where == EDreamCityPieceWhere::Hidden ? HiddenColour : State.bReplaced ? ChangedColour : MovedColour;
			DrawDebugBox(World, Where.TransformPosition(Box.GetCenter()), Box.GetExtent() * Where.GetScale3D().GetAbs(), Where.GetRotation(), Colour, false, -1.0f, SDPG_Foreground, 1.5f);
		}
	}
	for (const TPair<FPieceKey, FPromoted>& Each : Promoted)
	{
		const ADreamCityPieceActor* Actor = Each.Value.Actor.Get();
		const UStaticMesh* Mesh = Each.Value.Mesh.Get();
		if (!Actor || !Mesh || !Near(Actor->GetActorLocation()))
		{
			continue;
		}
		const FTransform Where = Actor->PieceTransform();
		const FBox Box = Mesh->GetBoundingBox();
		DrawDebugBox(World, Where.TransformPosition(Box.GetCenter()), Box.GetExtent() * Where.GetScale3D().GetAbs(), Where.GetRotation(), BodyColour, false, -1.0f, SDPG_Foreground, 2.0f);
	}
	DrawDoors(*World, Viewers, Far);
}

void UDreamCityInteractionSubsystem::DrawDoors(UWorld& World, const TConstArrayView<FDreamCityViewer> Viewers, const double Far) const
{
	const FColor SweepColour(120, 150, 110);
	const FColor NowColour(200, 190, 140);
	const FColor OpenColour(150, 180, 150);
	const FColor LockedColour(180, 110, 100);
	const FColor NotReadyColour(170, 150, 100);
	TSet<TPair<const UDreamCityData*, int32>> Drawn;
	TArray<int32> Near;
	// Every city of the world -- its city actors' -- whether or not its points have come in yet, and those whose have.
	TArray<const UDreamCityData*> Of;
	for (TActorIterator<ADreamCityActor> It(&World); It; ++It)
	{
		if (const UDreamCityData* City = It->City.Get())
		{
			Of.AddUnique(City);
		}
	}
	for (const TPair<int32, FCitySource>& Source : Cities)
	{
		if (const UDreamCityData* City = Source.Value.City.Get())
		{
			Of.AddUnique(City);
		}
	}
	for (const UDreamCityData* City : Of)
	{
		for (const FDreamCityViewer& Viewer : Viewers)
		{
			Near.Reset();
			DreamCity::Interaction::FindItems(City->Interaction, Viewer.Location, Far, 2000.0, 2000.0,
				[City](const int32 Item) { return (City->Interaction.Items.Flags[Item] & DreamCity::Interaction::ItemFlags::Door) != 0; }, 64, Near);
			for (const int32 Item : Near)
			{
				const FDreamCityKitDoor* Door = DoorBlockOf(*City, Item);
				FTransform Shut;
				bool bDrawnAlready = false;
				Drawn.Add(TPair<const UDreamCityData*, int32>(City, Item), &bDrawnAlready);
				if (bDrawnAlready || !Door || !DoorTransformAt(*City, Item, 0.0f, Shut))
				{
					continue;
				}
				const FBox& Box = City->Interaction.Templates[City->Interaction.Items.Templates[Item]].Box;
				const FVector Middle = Box.IsValid ? Box.GetCenter() : FVector::ZeroVector;
				// The middle of its leaf as it opens, each way it may, a little over its foot: the sweep it takes.
				const double Foot = DreamCity::Interaction::WorldBox(City->Interaction, Item).Min.Z + 15.0;
				const auto LeafAt = [&](const float Open)
				{
					FTransform At = Shut;
					DoorTransformAt(*City, Item, Open, At);
					const FVector Leaf = At.TransformPosition(Middle);
					return FVector(Leaf.X, Leaf.Y, Foot);
				};
				if (Door->Kind != EDreamCityDoorOpening::Pass)
				{
					const bool bOut = Door->Kind == EDreamCityDoorOpening::Slide || Door->Swing != EDreamCityDoorSwing::In;
					const bool bIn = Door->Kind != EDreamCityDoorOpening::Slide && Door->Swing != EDreamCityDoorSwing::Out;
					for (const float Way : { 1.0f, -1.0f })
					{
						if ((Way > 0.0f && !bOut) || (Way < 0.0f && !bIn))
						{
							continue;
						}
						FVector Last = LeafAt(0.0f);
						for (int32 Step = 1; Step <= 12; ++Step)
						{
							const FVector Next = LeafAt(Way * Step / 12.0f);
							DrawDebugLine(&World, Last, Next, SweepColour, false, -1.0f, SDPG_Foreground, 1.0f);
							Last = Next;
						}
					}
					const float Open = DoorOpenOf(*City, Item);
					if (Open != 0.0f)
					{
						DrawDebugLine(&World, LeafAt(0.0f), LeafAt(Open), NowColour, false, -1.0f, SDPG_Foreground, 2.0f);
					}
				}
				// Whether it lets nobody in particular in from its street, and which of its rules says so.
				EDreamCityDoorLayer SaidBy = EDreamCityDoorLayer::Default;
				const EDreamCityDoorAccess Access = IsDoorLocked(*City, Item, FDreamCitySpotUser(), EDreamCityDoorSide::Outside, &SaidBy);
				const TCHAR* const Layer = SaidBy == EDreamCityDoorLayer::Game ? TEXT("game") : SaidBy == EDreamCityDoorLayer::Interior ? TEXT("interior")
					: SaidBy == EDreamCityDoorLayer::Shop ? TEXT("shop") : TEXT("default");
				const TCHAR* const Says = Access == EDreamCityDoorAccess::Open ? TEXT("open") : Access == EDreamCityDoorAccess::Locked ? TEXT("locked") : TEXT("not ready");
				DrawDebugString(&World, Shut.TransformPosition(Middle) + FVector(0.0, 0.0, 120.0), FString::Printf(TEXT("%s (%s)"), Says, Layer), nullptr,
					Access == EDreamCityDoorAccess::Open ? OpenColour : Access == EDreamCityDoorAccess::Locked ? LockedColour : NotReadyColour, 0.0f, true, 0.9f);
			}
		}
	}
}

void UDreamCityInteractionSubsystem::RestoreAll()
{
	FinishBlocks();
	// Those carried taken from whoever carries them, told once all is as it was.
	TArray<TTuple<const UDreamCityData*, FDreamCityId, FDreamCitySpotUser>> Lost;
	TArray<FPieceKey> Bodies;
	Promoted.GetKeys(Bodies);
	for (const FPieceKey& Key : Bodies)
	{
		const FPromoted& Body = Promoted.FindChecked(Key);
		if (Body.bHeld && Body.City.IsValid())
		{
			Lost.Emplace(Body.City.Get(), Key.Value, Body.Holder);
		}
		Demote(Key, false);
	}
	ON_SCOPE_EXIT
	{
		for (const TTuple<const UDreamCityData*, FDreamCityId, FDreamCitySpotUser>& Each : Lost)
		{
			OnCarryLost.Broadcast(*Each.Get<0>(), Each.Get<1>(), Each.Get<2>());
		}
	};
	TArray<TPair<const UDreamCityData*, FDreamCityId>> All;
	for (const TPair<TObjectKey<UDreamCityData>, FCityPieces>& Of : Pieces)
	{
		if (const UDreamCityData* City = Of.Value.City.Get())
		{
			for (const TPair<FDreamCityId, FDreamCityPieceState>& Each : Of.Value.States.GetStates())
			{
				// Kept over rounds: left as it is.
				if (!Each.Value.bKept)
				{
					All.Emplace(City, Each.Key);
				}
			}
		}
	}
	for (const TPair<const UDreamCityData*, FDreamCityId>& Each : All)
	{
		RestorePiece(*Each.Key, Each.Value);
	}
}

FBox UDreamCityInteractionSubsystem::BoxOf(const UDreamCityData& City, const FDreamCityId& Piece, const FDreamCityPieceState* State)
{
	// Hidden, carried or put away: in the way nowhere -- one carried goes with whoever carries it, no part of the ground.
	if (State && (State->Where == EDreamCityPieceWhere::Hidden || State->Where == EDreamCityPieceWhere::Held || State->Where == EDreamCityPieceWhere::Stowed))
	{
		return FBox(ForceInit);
	}
	const UStaticMesh* Mesh = nullptr;
	FTransform Where;
	if (MeshPlaceOf(City, Piece, State, Mesh, Where))
	{
		return Mesh->GetBoundingBox().TransformBy(Where);
	}
	const int32 Item = ItemOf(City, Piece);
	return Item != INDEX_NONE ? DreamCity::Interaction::WorldBox(City.Interaction, Item) : FBox(ForceInit);
}

bool UDreamCityInteractionSubsystem::MeshPlaceOf(const UDreamCityData& City, const FDreamCityId& Piece, const FDreamCityPieceState* State, const UStaticMesh*& OutMesh,
	FTransform& OutWhere, const bool bMover)
{
	const UStaticMesh* Mesh = State ? State->Mesh.Get() : nullptr;
	FTransform Where;
	bool bWhere = false;
	if (State && State->Where == EDreamCityPieceWhere::Moved)
	{
		Where = State->Transform;
		bWhere = true;
	}
	else if (State && State->bBakedKnown)
	{
		Where = State->Baked;
		bWhere = true;
	}
	// As it was baked, from what draws it: of a piece that moves, where its cell drew it; else as an index finds it.
	UInstancedStaticMeshComponent* Component = nullptr;
	int32 Instance = INDEX_NONE;
	const FMoverDrawn* Mover = !Mesh || !bWhere ? MoversDrawn.Find(FPieceKey(TObjectKey<UDreamCityData>(&City), Piece)) : nullptr;
	if (Mover && Mover->Component.IsValid())
	{
		Component = Mover->Component.Get();
		Instance = Mover->Instance;
	}
	if ((!Mesh || !bWhere) && (Component || (!bMover && FindDrawn(City, Piece, Component, Instance))) && Component->IsValidInstance(Instance))
	{
		Mesh = Mesh ? Mesh : Component->GetStaticMesh();
		if (!bWhere)
		{
			Component->GetInstanceTransform(Instance, Where, /*bWorldSpace*/ true);
			bWhere = !Where.GetScale3D().IsNearlyZero();
		}
	}
	OutMesh = Mesh;
	OutWhere = Where;
	return Mesh && bWhere;
}

bool UDreamCityInteractionSubsystem::GroundOf(const UDreamCityData& City, const FDreamCityId& Piece, const FBox& Box, const double Headroom, TArray<FBox>& Out)
{
	if (!Box.IsValid)
	{
		return true;
	}
	// What its mesh takes where it stands; with no mesh to read, its box, as high.
	const UStaticMesh* Mesh = nullptr;
	FTransform Where;
	if (MeshPlaceOf(City, Piece, PieceStateOf(City, Piece), Mesh, Where, /*bMover*/ true))
	{
		DreamCity::Agents::FootprintBelow(*Mesh, Where, Headroom, Out);
		return true;
	}
	Out.Add(FBox(Box.Min, FVector(Box.Max.X, Box.Max.Y, FMath::Min(Box.Max.Z, Box.Min.Z + Headroom))));
	return false;
}

void UDreamCityInteractionSubsystem::TendRestore()
{
	UWorld* World = GetWorld();
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this);
	if (!World || !Agents)
	{
		return;
	}
	const double Now = World->GetTimeSeconds();
	const TArray<FDreamCityViewer>& Viewers = Agents->GetViewers();
	// Seen, or near anyone, where it is or where it was: not yet.
	const auto Watched = [&Viewers](const FVector& At)
	{
		return DreamCity::Agents::IsSeen(At, 300.0, Viewers, TNumericLimits<double>::Max()) || DreamCity::Agents::NearestViewer(At, Viewers) < UnseenFrom;
	};
	TArray<TPair<const UDreamCityData*, FDreamCityId>> Due;
	for (TPair<TObjectKey<UDreamCityData>, FCityPieces>& Of : Pieces)
	{
		const UDreamCityData* City = Of.Value.City.Get();
		if (!City)
		{
			continue;
		}
		TArray<FDreamCityId> Ids;
		Of.Value.States.GetStates().GetKeys(Ids);
		for (const FDreamCityId& Piece : Ids)
		{
			FDreamCityPieceState* State = Of.Value.States.FindToLearn(Piece);
			if (State->Restore != EDreamCityPieceRestore::Unseen || State->bKept)
			{
				continue;
			}
			const int32 Item = ItemOf(*City, Piece);
			const FVector Was = State->bBakedKnown ? State->Baked.GetLocation() : Item != INDEX_NONE ? FVector(City->Interaction.Items.Locations[Item]) : State->Transform.GetLocation();
			const FVector Is = State->Where == EDreamCityPieceWhere::Moved ? State->Transform.GetLocation() : Was;
			if (Watched(Is) || Watched(Was))
			{
				State->SeenAt = Now;
				continue;
			}
			if (Now - FMath::Max(State->ChangedAt, State->SeenAt) >= State->RestoreAfter)
			{
				Due.Emplace(City, Piece);
			}
		}
	}
	for (const TPair<const UDreamCityData*, FDreamCityId>& Each : Due)
	{
		RestorePiece(*Each.Key, Each.Value);
	}
}

void UDreamCityInteractionSubsystem::CapturePieces(const UDreamCityData& City, TArray<FDreamCityPieceStateSaved>& Out) const
{
	Out.Reset();
	const UWorld* World = GetWorld();
	const double Now = World ? World->GetTimeSeconds() : 0.0;
	const TObjectKey<UDreamCityData> Key(&City);
	if (const FCityPieces* Of = Pieces.Find(Key))
	{
		for (const TPair<FDreamCityId, FDreamCityPieceState>& Each : Of->States.GetStates())
		{
			Out.Add({ Each.Key, Each.Value, Now - Each.Value.ChangedAt, Now - FMath::Max(Each.Value.ChangedAt, Each.Value.SeenAt) });
		}
	}
	// One going as the save is taken: moved to where it is now. One carried: put down where it is, nobody carrying it as the
	// save is taken back. What flies from one broken is nobody's piece, kept by no save.
	for (const TPair<FPieceKey, FPromoted>& Each : Promoted)
	{
		const ADreamCityPieceActor* Actor = Each.Value.Actor.Get();
		if (Each.Key.Key != Key || !Actor || Each.Value.FragmentOf.IsValid() || (!Actor->IsLoose() && !Each.Value.bHeld))
		{
			continue;
		}
		FDreamCityPieceStateSaved* Saved = Out.FindByPredicate([&Each](const FDreamCityPieceStateSaved& Kept) { return Kept.Piece == Each.Key.Value; });
		if (!Saved)
		{
			Saved = &Out.AddDefaulted_GetRef();
			Saved->Piece = Each.Key.Value;
		}
		FDreamCityPieceState& State = Saved->State;
		if (Each.Value.bFromOriginal && !State.bBakedKnown)
		{
			State.Baked = Each.Value.From;
			State.bBakedKnown = true;
		}
		State.Where = EDreamCityPieceWhere::Moved;
		State.Transform = Each.Value.bHeld ? DownWhere(*Actor, Each.Value.Hand.IsValid() ? Each.Value.Hand->GetOwner() : nullptr) : Actor->PieceTransform();
		State.Mesh = Each.Value.Mesh;
		State.Materials = Each.Value.Materials;
		State.CustomData = Each.Value.CustomData;
		State.Holder = FDreamCitySpotUser();
		State.Off &= ~DreamCity::Interaction::PieceOff::Taken;
		State.Off |= !Each.Value.bHeld && Actor->LeanDegrees() > 30.0 ? DreamCity::Interaction::PieceOff::Knocked : 0u;
		if (State.Owner.IsNone())
		{
			State.Restore = Each.Value.bCarried || Each.Value.bKeep ? EDreamCityPieceRestore::Round : EDreamCityPieceRestore::Unseen;
		}
		Saved->Age = 0.0;
		Saved->Unseen = 0.0;
	}
	Out.Sort([](const FDreamCityPieceStateSaved& A, const FDreamCityPieceStateSaved& B) { return A.Piece < B.Piece; });
}

void UDreamCityInteractionSubsystem::RestorePieces(const UDreamCityData& City, const TConstArrayView<FDreamCityPieceStateSaved> Saved)
{
	FinishBlocks();
	UWorld* World = GetWorld();
	const double Now = World ? World->GetTimeSeconds() : 0.0;
	const TObjectKey<UDreamCityData> Key(&City);
	// What has a body now put away -- what is carried taken from whoever carries it, told -- and what stands otherwise and the
	// save has not, put back.
	TArray<TPair<FDreamCityId, FDreamCitySpotUser>> Lost;
	TArray<FPieceKey> Bodies;
	Promoted.GetKeys(Bodies);
	for (const FPieceKey& Each : Bodies)
	{
		if (Each.Key == Key)
		{
			if (const FPromoted& Body = Promoted.FindChecked(Each); Body.bHeld)
			{
				Lost.Emplace(Each.Value, Body.Holder);
			}
			Demote(Each, false);
		}
	}
	ON_SCOPE_EXIT
	{
		for (const TPair<FDreamCityId, FDreamCitySpotUser>& Each : Lost)
		{
			OnCarryLost.Broadcast(City, Each.Key, Each.Value);
		}
	};
	// What was flung from what broke is kept by no save: gone, the pieces broken left as the save has them.
	TArray<FPieceKey> Broken;
	Fragments.GetKeys(Broken);
	for (const FPieceKey& Each : Broken)
	{
		if (Each.Key == Key)
		{
			ClearFragments(Each);
		}
	}
	TSet<FDreamCityId> Kept;
	for (const FDreamCityPieceStateSaved& Each : Saved)
	{
		Kept.Add(Each.Piece);
	}
	TArray<FDreamCityId> Changed;
	if (const FCityPieces* Of = Pieces.Find(Key))
	{
		Of->States.GetStates().GetKeys(Changed);
	}
	for (const FDreamCityId& Piece : Changed)
	{
		if (!Kept.Contains(Piece))
		{
			// Kept over rounds as the save was not: kept no longer.
			RestorePiece(City, Piece);
			if (PieceStateOf(City, Piece))
			{
				SetPieceStateAs(City, Piece, FDreamCityPieceState(), /*bCarryKept*/ false);
			}
		}
	}
	TArray<FString> Missing;
	for (const FDreamCityPieceStateSaved& Each : Saved)
	{
		UInstancedStaticMeshComponent* Component = nullptr;
		int32 Instance = INDEX_NONE;
		if (!FindDrawn(City, Each.Piece, Component, Instance) && !HasInstance(City, Each.Piece))
		{
			Missing.Add(FString::Printf(TEXT("%s (%s%s)"), *Each.Piece.ToString(), *UEnum::GetValueAsString(Each.State.Where), Each.State.bReplaced ? TEXT(", drawn with another mesh") : TEXT("")));
			continue;
		}
		SetPieceStateAs(City, Each.Piece, Each.State, /*bCarryKept*/ false);
		if (FCityPieces* Of = Pieces.Find(Key))
		{
			if (FDreamCityPieceState* State = Of->States.FindToLearn(Each.Piece))
			{
				State->ChangedAt = Now - Each.Age;
				State->SeenAt = Now - Each.Unseen;
			}
		}
		// A door the save had open shuts of itself its time after, as one opened now would.
		const int32 Item = Each.State.DoorOpen != 0.0f ? ItemOf(City, Each.Piece) : INDEX_NONE;
		const FDreamCityKitDoor* Door = Item != INDEX_NONE ? DoorBlockOf(City, Item) : nullptr;
		if (Door && Door->Close > 0.0 && !(Each.State.Off & DreamCity::Interaction::PieceOff::Broken))
		{
			ShutsAt.Add(FPieceKey(Key, Each.Piece), Now + Door->Close);
		}
	}
	for (const FString& Piece : Missing)
	{
		UE_LOG(LogDreamCityInteraction, Warning, TEXT("DCI1008: %s has no piece %s a save had changed: let go"), *City.City, *Piece);
	}
	if (!Missing.IsEmpty())
	{
		UE_LOG(LogDreamCityInteraction, Warning, TEXT("DCI1008: %s let go of %d of the %d pieces a save had changed (baked again since?)"), *City.City, Missing.Num(), Saved.Num());
	}
}
