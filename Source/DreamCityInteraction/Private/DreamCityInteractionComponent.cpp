// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityInteractionComponent.h"

#include "DreamCityActor.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityBlockQuery.h"
#include "DreamCityData.h"
#include "DreamCityInteraction.h"
#include "DreamCityInteractionSubsystem.h"
#include "Serialization/ObjectAndNameAsStringProxyArchive.h"

UDreamCityData* UDreamCityInteractionComponent::SourceCity() const
{
	if (City)
	{
		return City;
	}
	const ADreamCityActor* Owner = Cast<ADreamCityActor>(GetOwner());
	return Owner ? Owner->City.Get() : nullptr;
}

void UDreamCityInteractionComponent::OnRegister()
{
	Super::OnRegister();
	if (UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this))
	{
		Agents->AddAgents(this);
	}
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this);
	if (const UDreamCityData* Data = SourceCity(); Interaction && Data)
	{
		Interaction->AddCity(*Data);
	}
}

void UDreamCityInteractionComponent::OnUnregister()
{
	if (UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this))
	{
		Agents->RemoveAgents(this);
	}
	Super::OnUnregister();
}

FInstancedStruct UDreamCityInteractionComponent::CaptureAgents() const
{
	FDreamCityInteractionSaved Saved;
	// Blocks being set over frames set first: a save has them as they end.
	if (UDreamCityInteractionSubsystem* Setting = UDreamCityInteractionSubsystem::Get(this))
	{
		Setting->FinishBlocks();
	}
	const UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this);
	const UDreamCityData* Data = SourceCity();
	const int32 Source = Interaction && Data ? Interaction->FindCity(*Data) : 0;
	if (Source == 0)
	{
		return FInstancedStruct::Make(Saved);
	}
	const TArray<FDreamCityId>& Pieces = Data->Interaction.Items.Pieces;
	Interaction->GetOccupancy().ForEach([&](const FDreamCitySpotRef& Spot, const FDreamCityOccupant& Holder)
	{
		if (Spot.Source != Source || !Holder.User.IsKept() || !Pieces.IsValidIndex(Spot.Item))
		{
			return;
		}
		FDreamCityHeldSpotSaved& Kept = Saved.Held.AddDefaulted_GetRef();
		Kept.Piece = Pieces[Spot.Item];
		Kept.Point = Spot.Point;
		Kept.Kind = Holder.User.Kind;
		Kept.Number = Holder.User.Number;
		Kept.Name = Holder.User.Name;
		Kept.bUsed = Holder.State == EDreamCitySpotState::Used;
		Kept.Left = Kept.bUsed ? 0.0 : FMath::Max(Holder.Until - Interaction->NowFor(Holder.User), 0.0);
	});
	// In the order of the pieces, whatever order they were taken in: two saves of the same alike.
	Saved.Held.Sort([](const FDreamCityHeldSpotSaved& A, const FDreamCityHeldSpotSaved& B)
	{
		return A.Piece != B.Piece ? A.Piece < B.Piece : A.Point < B.Point;
	});
	Interaction->CapturePieces(*Data, Saved.Pieces);
	return FInstancedStruct::Make(Saved);
}

bool UDreamCityInteractionComponent::SaveState(FArchive& Ar) const
{
	FInstancedStruct Kept = CaptureAgents();
	FDreamCityInteractionSaved* Saved = Kept.GetMutablePtr<FDreamCityInteractionSaved>();
	if (!Saved)
	{
		return false;
	}
	// Its meshes and materials by their names, whatever archive a game writes with.
	FObjectAndNameAsStringProxyArchive Names(Ar, /*bInLoadIfFindFails*/ true);
	Names.ArIsSaveGame = true;
	FDreamCityInteractionSaved::StaticStruct()->SerializeItem(Names, Saved, nullptr);
	return !Ar.IsError();
}

bool UDreamCityInteractionComponent::LoadState(FArchive& Ar)
{
	FDreamCityInteractionSaved Saved;
	FObjectAndNameAsStringProxyArchive Names(Ar, /*bInLoadIfFindFails*/ true);
	Names.ArIsSaveGame = true;
	FDreamCityInteractionSaved::StaticStruct()->SerializeItem(Names, &Saved, nullptr);
	if (Ar.IsError())
	{
		return false;
	}
	RestoreAgents(FInstancedStruct::Make(Saved));
	return true;
}

uint64 UDreamCityInteractionComponent::ChangesSince(const uint64 Serial, TArray<TPair<FDreamCityId, FDreamCityPieceState>>& OutChanged, TArray<FDreamCityId>& OutPutBack) const
{
	OutChanged.Reset();
	OutPutBack.Reset();
	const UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this);
	const UDreamCityData* Data = SourceCity();
	const FDreamCityPieceStates* States = Interaction && Data ? Interaction->PieceStatesOf(*Data) : nullptr;
	if (!States)
	{
		return 0;
	}
	States->ChangedSince(Serial, OutChanged, OutPutBack);
	return States->GetSerial();
}

void UDreamCityInteractionComponent::RestoreAgents(const FInstancedStruct& State)
{
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this);
	const UDreamCityData* Data = SourceCity();
	if (!Interaction || !Data)
	{
		return;
	}
	const int32 Source = Interaction->AddCity(*Data);
	// How its pieces stood, first: what is held of them is of the pieces as they stand.
	const FDreamCityInteractionSaved* Pieces = State.GetPtr<FDreamCityInteractionSaved>();
	Interaction->RestorePieces(*Data, Pieces ? TConstArrayView<FDreamCityPieceStateSaved>(Pieces->Pieces) : TConstArrayView<FDreamCityPieceStateSaved>());
	// What is held of the city now gives way to what the save held: by those it keeps, and by a crowd's people, the crowds
	// being made again as their save is taken back.
	Interaction->ReleaseIf([Source](const FDreamCitySpotRef& Spot, const FDreamCitySpotUser& User)
	{
		return Spot.Source == Source && (User.IsKept() || User.Kind == EDreamCitySpotUserKind::Person);
	});
	const FDreamCityInteractionSaved* Saved = State.GetPtr<FDreamCityInteractionSaved>();
	if (!Saved || Saved->Held.IsEmpty())
	{
		return;
	}
	const TMap<FDreamCityId, int32> Items = DreamCity::Interaction::ItemsByPiece(Data->Interaction);
	TArray<FString> Missing;
	for (const FDreamCityHeldSpotSaved& Kept : Saved->Held)
	{
		const int32* Item = Items.Find(Kept.Piece);
		FDreamCitySpotUser User;
		User.Kind = Kept.Kind;
		User.Number = Kept.Number;
		User.Name = Kept.Name;
		if (!Item || !Interaction->Hold(FDreamCitySpotRef(Source, *Item, Kept.Point), User, Kept.bUsed, Kept.Left))
		{
			Missing.Add(FString::Printf(TEXT("%s point %d (%s, %s)"), *Kept.Piece.ToString(), Kept.Point, *User.ToString(), Kept.bUsed ? TEXT("in use") : TEXT("reserved")));
		}
	}
	if (!Missing.IsEmpty())
	{
		UE_LOG(LogDreamCityInteraction, Warning, TEXT("DCI1003: %s could not take back %d of the %d points held at its pieces as it was saved -- no such piece or point now, or taken (baked again since?): %s"),
			*Data->City, Missing.Num(), Saved->Held.Num(), *FString::Join(Missing, TEXT("; ")));
	}
}

namespace DreamCityInteractionComponentPrivate
{
	/** The blocks Names name, by identity as text; those that are no block's of City said and left out. */
	TArray<FDreamCityId> BlocksNamed(const UDreamCityData& City, const TArray<FString>& Names)
	{
		TArray<FDreamCityId> Out;
		for (const FString& Name : Names)
		{
			FDreamCityId Block;
			if (FDreamCityId::Parse(Name, Block) && DreamCity::Blocks::FindBlock(City, Block))
			{
				Out.AddUnique(Block);
			}
			else
			{
				UE_LOG(LogDreamCityInteraction, Warning, TEXT("DCI1026: %s has no block %s"), *City.City, *Name);
			}
		}
		return Out;
	}
}

FDreamCityBlockSnapshot UDreamCityInteractionComponent::CaptureBlocks(const TArray<FString>& Blocks) const
{
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this);
	const UDreamCityData* Data = SourceCity();
	if (!Interaction || !Data)
	{
		return FDreamCityBlockSnapshot();
	}
	const TArray<FDreamCityId> Named = DreamCityInteractionComponentPrivate::BlocksNamed(*Data, Blocks);
	if (Named.IsEmpty() && !Blocks.IsEmpty())
	{
		FDreamCityBlockSnapshot None;
		None.City = TSoftObjectPtr<UDreamCityData>(FSoftObjectPath(Data));
		return None;
	}
	return Interaction->CaptureBlocks(*Data, Named);
}

FDreamCityBlockRestoreReport UDreamCityInteractionComponent::RestoreBlocks(const FDreamCityBlockSnapshot& Snapshot)
{
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this);
	const UDreamCityData* Data = SourceCity();
	return Interaction && Data ? Interaction->RestoreBlocks(*Data, Snapshot) : FDreamCityBlockRestoreReport();
}

int32 UDreamCityInteractionComponent::ResetBlocks(const TArray<FString>& Blocks)
{
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this);
	const UDreamCityData* Data = SourceCity();
	if (!Interaction || !Data)
	{
		return 0;
	}
	const TArray<FDreamCityId> Named = DreamCityInteractionComponentPrivate::BlocksNamed(*Data, Blocks);
	return Named.IsEmpty() && !Blocks.IsEmpty() ? 0 : Interaction->ResetBlocks(*Data, Named);
}

int32 UDreamCityInteractionComponent::NumChangedIn(const FString& Block) const
{
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this);
	const UDreamCityData* Data = SourceCity();
	FDreamCityId Id;
	return Interaction && Data && FDreamCityId::Parse(Block, Id) ? Interaction->NumChangedIn(*Data, Id) : 0;
}

void UDreamCityInteractionComponent::SetBlockSpread(const FDreamCityBlockSpread& Spread)
{
	if (UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this))
	{
		Interaction->SetBlockSpread(Spread);
	}
}

bool UDreamCityInteractionComponent::IsSettingBlocks() const
{
	const UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this);
	return Interaction && Interaction->IsSettingBlocks();
}

void UDreamCityInteractionComponent::FinishBlocks()
{
	if (UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this))
	{
		Interaction->FinishBlocks();
	}
}

FDreamCityBlockSpreadStats UDreamCityInteractionComponent::GetBlockSpreadStats() const
{
	const UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this);
	return Interaction ? Interaction->GetBlockSpreadStats() : FDreamCityBlockSpreadStats();
}
