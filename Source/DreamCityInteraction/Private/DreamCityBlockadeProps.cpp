// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityBlockadeProps.h"

#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityInteractionSubsystem.h"
#include "DreamCityPieceStates.h"
#include "DreamCityRegions.h"
#include "DreamCityRegionState.h"
#include "Engine/World.h"
#include "EngineUtils.h"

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
}

void UDreamCityBlockadePropsSubsystem::Deinitialize()
{
	DreamCity::Regions::OnChanged().Remove(RegionsHearing);
	RegionsHearing.Reset();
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
		TArray<FDreamCityId> Shown;
		TArray<FDreamCityId> Withheld;
		for (const TPair<FDreamCityId, TArray<FDreamCityId>>& Each : PropsOf(*City))
		{
			(DreamCity::Regions::IsBlockadeClosed(*World, Each.Key) ? Shown : Withheld).Append(Each.Value);
		}
		// Each as one: the cells drawn now gone through once for all of them.
		Interaction->SetPiecesWithheld(*City, Shown, false);
		Interaction->SetPiecesWithheld(*City, Withheld, true);
		// What it once hid as a state of the piece's own, as a save from then may have it, let go of.
		if (const FDreamCityPieceStates* States = Interaction->PieceStatesOf(*City); States && States->NumHeldTo() > 0)
		{
			TArray<FDreamCityId> Hid;
			for (const TPair<FDreamCityId, FDreamCityPieceState>& Each : States->GetStates())
			{
				if (Each.Value.Owner == Owner && Each.Value.Restore == EDreamCityPieceRestore::Owner)
				{
					Hid.Add(Each.Key);
				}
			}
			for (const FDreamCityId& Piece : Hid)
			{
				Interaction->RestorePiece(*City, Piece);
			}
		}
	}
}
