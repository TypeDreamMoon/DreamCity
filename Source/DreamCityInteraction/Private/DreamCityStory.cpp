// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityStory.h"

#include "DreamCityAnchors.h"
#include "DreamCityData.h"
#include "DreamCityDoorLocks.h"
#include "DreamCityInteraction.h"
#include "DreamCityInteractionSubsystem.h"
#include "DreamCityQuerySubsystem.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"

namespace DreamCityStoryPrivate
{
	UWorld* WorldOf(const UObject* WorldContext)
	{
		return GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::LogAndReturnNull) : nullptr;
	}

	/** The city of the world's cities that names Anchor. */
	const UDreamCityData* CityOf(UWorld* World, const FName Anchor)
	{
		const UDreamCityQuerySubsystem* Query = World ? World->GetSubsystem<UDreamCityQuerySubsystem>() : nullptr;
		const UDreamCityData* City = nullptr;
		return Query && Query->FindAnchor(Anchor, &City) ? City : nullptr;
	}

	const FName GateTag(TEXT("gate"));
}

namespace DreamCity::Story
{
	TArray<FDreamCityId> FindPieces(const UDreamCityData& City, const FName Anchor, const FName Tag)
	{
		TArray<FDreamCityId> Out;
		const FDreamCityAnchor* Bound = DreamCity::Anchors::Find(City, Anchor);
		if (!Bound)
		{
			return Out;
		}
		const FVector At = Bound->World.GetLocation();
		TArray<TPair<double, FDreamCityId>> Found;
		for (const FDreamCityStoryPiece& Piece : City.StoryPieces)
		{
			if (Piece.Lot == Bound->Lot && Piece.Tags.Contains(Tag))
			{
				Found.Add({ FVector::DistSquared(Piece.Location, At), Piece.Piece });
			}
		}
		Found.StableSort([](const TPair<double, FDreamCityId>& A, const TPair<double, FDreamCityId>& B) { return A.Key < B.Key; });
		Out.Reserve(Found.Num());
		for (const TPair<double, FDreamCityId>& Each : Found)
		{
			Out.Add(Each.Value);
		}
		return Out;
	}

	FDreamCityId FindPiece(const UDreamCityData& City, const FName Anchor, const FName Tag)
	{
		const TArray<FDreamCityId> Found = FindPieces(City, Anchor, Tag);
		return Found.IsEmpty() ? FDreamCityId() : Found[0];
	}

	int32 SetGateOpen(UDreamCityInteractionSubsystem& Interaction, const UDreamCityData& City, const FName Gate, const bool bOpen)
	{
		int32 Moved = 0;
		const TMap<FDreamCityId, int32> Items = DreamCity::Interaction::ItemsByPiece(City.Interaction);
		for (const FDreamCityId& Piece : FindPieces(City, Gate, DreamCityStoryPrivate::GateTag))
		{
			const int32* Item = Items.Find(Piece);
			if (!Item || !Interaction.IsDoor(City, *Item))
			{
				continue;
			}
			// The story's from now on: kept as it leaves it, not put back as the city's other changed pieces are -- a busy city
			// changes as many pieces as it keeps in a minute or so, the oldest put back as it goes.
			Interaction.SetPieceKept(City, Piece, true);
			Moved += Interaction.SetGateOpen(City, *Item, bOpen, Owner) ? 1 : 0;
		}
		return Moved;
	}
}

bool UDreamCityStoryLibrary::FindStoryPiece(const UObject* WorldContext, const FName Anchor, const FName Tag, FString& Piece)
{
	const UDreamCityData* City = DreamCityStoryPrivate::CityOf(DreamCityStoryPrivate::WorldOf(WorldContext), Anchor);
	const FDreamCityId Found = City ? DreamCity::Story::FindPiece(*City, Anchor, Tag) : FDreamCityId();
	Piece = Found.IsValid() ? Found.ToString() : FString();
	return Found.IsValid();
}

bool UDreamCityStoryLibrary::ReskinStoryPiece(const UObject* WorldContext, const FName Anchor, const FName Tag, UStaticMesh* Mesh, const TArray<UMaterialInterface*>& Materials)
{
	UWorld* World = DreamCityStoryPrivate::WorldOf(WorldContext);
	UDreamCityInteractionSubsystem* Interaction = World ? World->GetSubsystem<UDreamCityInteractionSubsystem>() : nullptr;
	const UDreamCityData* City = DreamCityStoryPrivate::CityOf(World, Anchor);
	const FDreamCityId Found = City ? DreamCity::Story::FindPiece(*City, Anchor, Tag) : FDreamCityId();
	return Interaction && Found.IsValid() && Interaction->ReskinPiece(*City, Found, Mesh, Materials, DreamCity::Story::Owner);
}

bool UDreamCityStoryLibrary::KeepStoryPiece(const UObject* WorldContext, const FName Anchor, const FName Tag, const bool bKept)
{
	UWorld* World = DreamCityStoryPrivate::WorldOf(WorldContext);
	UDreamCityInteractionSubsystem* Interaction = World ? World->GetSubsystem<UDreamCityInteractionSubsystem>() : nullptr;
	const UDreamCityData* City = DreamCityStoryPrivate::CityOf(World, Anchor);
	const FDreamCityId Found = City ? DreamCity::Story::FindPiece(*City, Anchor, Tag) : FDreamCityId();
	return Interaction && Found.IsValid() && Interaction->SetPieceKept(*City, Found, bKept);
}

int32 UDreamCityStoryLibrary::SetGateOpen(const UObject* WorldContext, const FName Gate, const bool bOpen)
{
	UWorld* World = DreamCityStoryPrivate::WorldOf(WorldContext);
	UDreamCityInteractionSubsystem* Interaction = World ? World->GetSubsystem<UDreamCityInteractionSubsystem>() : nullptr;
	const UDreamCityData* City = DreamCityStoryPrivate::CityOf(World, Gate);
	return Interaction && City ? DreamCity::Story::SetGateOpen(*Interaction, *City, Gate, bOpen) : 0;
}
