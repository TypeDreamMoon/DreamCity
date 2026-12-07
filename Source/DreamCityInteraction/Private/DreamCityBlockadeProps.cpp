// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityBlockadeProps.h"

#include "DreamCityActor.h"
#include "DreamCityAgentEvents.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityData.h"
#include "DreamCityInteractionSubsystem.h"
#include "DreamCityPieceStates.h"
#include "DreamCityRegions.h"
#include "DreamCityRegionState.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "TimerManager.h"

const FName UDreamCityBlockadePropsSubsystem::Owner(TEXT("DreamCity.Blockades"));

UDreamCityBlockadePropsSubsystem* UDreamCityBlockadePropsSubsystem::Get(const UObject* Context)
{
	const UWorld* World = Context ? Context->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UDreamCityBlockadePropsSubsystem>() : nullptr;
}

bool UDreamCityBlockadePropsSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UDreamCityBlockadePropsSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Collection.InitializeDependency<UDreamCityInteractionSubsystem>();
	RegionsHearing = DreamCity::Regions::OnChanged().AddWeakLambda(this, [this](const UWorld& Changed)
	{
		if (&Changed == GetWorld())
		{
			Refresh();
		}
	});
	// A new round puts every piece back, these too -- after this is told of it, the world's interaction is told it later -- so
	// they are hidden again the frame after.
	if (UDreamCityAgentsSubsystem* Agents = Collection.InitializeDependency<UDreamCityAgentsSubsystem>())
	{
		AgentsHearing = Agents->OnAgentEvent.AddWeakLambda(this, [this](const FDreamCityAgentEvent& Event)
		{
			UWorld* World = GetWorld();
			if (Event.Tag == DreamCity::Tags::RoundReset && World)
			{
				World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]() { Refresh(); }));
			}
		});
	}
}

void UDreamCityBlockadePropsSubsystem::Deinitialize()
{
	DreamCity::Regions::OnChanged().Remove(RegionsHearing);
	RegionsHearing.Reset();
	if (UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this))
	{
		Agents->OnAgentEvent.Remove(AgentsHearing);
	}
	AgentsHearing.Reset();
	Props.Reset();
	Super::Deinitialize();
}

void UDreamCityBlockadePropsSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	Refresh();
}

const TMap<FDreamCityId, TArray<FDreamCityId>>& UDreamCityBlockadePropsSubsystem::PropsOf(const UDreamCityData& City)
{
	if (const TMap<FDreamCityId, TArray<FDreamCityId>>* Found = Props.Find(&City))
	{
		return *Found;
	}
	TMap<FDreamCityId, TArray<FDreamCityId>>& Of = Props.Add(&City);
	if (City.Blockades.IsEmpty())
	{
		return Of;
	}
	TSet<FDreamCityId> Blockades;
	for (const FDreamCityBlockade& Blockade : City.Blockades)
	{
		Blockades.Add(Blockade.Id);
	}
	// The street pieces a blockade owns, as the bake laid them: what its profile dressed it with.
	for (const FDreamCityInstanceGroup& Group : City.StreetPieces)
	{
		for (int32 Index = 0; Index < Group.Instances.Num() && Index < Group.Lots.Num(); ++Index)
		{
			if (Blockades.Contains(Group.Lots[Index]))
			{
				Of.FindOrAdd(Group.Lots[Index]).Add(Group.Instances[Index]);
			}
		}
	}
	return Of;
}

void UDreamCityBlockadePropsSubsystem::Refresh()
{
	UWorld* World = GetWorld();
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this);
	if (!World || !Interaction)
	{
		return;
	}
	TArray<const UDreamCityData*> Cities;
	for (TActorIterator<ADreamCityActor> It(World); It; ++It)
	{
		if (const UDreamCityData* City = It->City)
		{
			Cities.AddUnique(City);
		}
	}
	for (const UDreamCityData* City : Cities)
	{
		const TMap<FDreamCityId, TArray<FDreamCityId>>& Of = PropsOf(*City);
		for (const TPair<FDreamCityId, TArray<FDreamCityId>>& Each : Of)
		{
			const bool bShown = DreamCity::Regions::IsBlockadeClosed(*World, Each.Key);
			for (const FDreamCityId& Piece : Each.Value)
			{
				// What it hid put back; what another hid left to it.
				const FDreamCityPieceState* State = Interaction->PieceStateOf(*City, Piece);
				const bool bHidden = State && State->Where == EDreamCityPieceWhere::Hidden;
				if (bShown && bHidden && State->Owner == Owner)
				{
					Interaction->RestorePiece(*City, Piece);
				}
				else if (!bShown && !bHidden)
				{
					Interaction->HidePiece(*City, Piece, Owner);
				}
			}
		}
	}
}
