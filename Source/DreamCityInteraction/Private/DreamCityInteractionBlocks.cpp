// Copyright DreamMoon. All Rights Reserved.

// A city's pieces by the blocks they were baked in: how those of some blocks stand taken into memory and taken back -- found
// again by their prints and their slots once the city is baked anew -- and put back as baked, block by block.

#include "DreamCityBlockQuery.h"
#include "DreamCityBlocks.h"
#include "DreamCityData.h"
#include "DreamCityInteraction.h"
#include "DreamCityInteractionSubsystem.h"
#include "DreamCityPieceActor.h"
#include "Engine/World.h"
#include "Misc/ScopeExit.h"

namespace DreamCityInteractionBlocksPrivate
{
	/** What an owner changed of a piece -- hid it, drew another in its place -- its to put back, nothing of a snapshot's. */
	bool IsOwnersChange(const FDreamCityPieceState& State)
	{
		return State.Restore == EDreamCityPieceRestore::Owner && !State.Owner.IsNone() && (State.Where == EDreamCityPieceWhere::Hidden || State.bReplaced);
	}

	/** A piece's state without what a game sets of it as it goes -- its door's lock, its being kept over rounds -- never a
	 *  snapshot's. */
	void WithoutGames(FDreamCityPieceState& State)
	{
		State.bKept = false;
		if (State.DoorAccess == 0)
		{
			return;
		}
		State.DoorAccess = 0;
		if (State.Restore == EDreamCityPieceRestore::Owner)
		{
			State.Restore = EDreamCityPieceRestore::Round;
			State.Owner = NAME_None;
		}
	}

	/** State given what a game set of Now: its lock and who set it, its being kept. */
	void WithGamesOf(FDreamCityPieceState& State, const FDreamCityPieceState* Now)
	{
		State.bKept = Now && Now->bKept;
		if (Now && Now->DoorAccess != 0)
		{
			State.DoorAccess = Now->DoorAccess;
			State.Restore = Now->Restore;
			State.Owner = Now->Owner;
		}
	}
}

bool UDreamCityInteractionSubsystem::BakedPlaceOf(const UDreamCityData& City, const FDreamCityId& Piece, FTransform& Out)
{
	// An item's place first: the same however the piece was learnt of since.
	if (const int32 Item = ItemOf(City, Piece); Item != INDEX_NONE)
	{
		Out = City.Interaction.Items.TransformOf(Item);
		return true;
	}
	if (const FDreamCityPieceState* State = PieceStateOf(City, Piece); State && State->bBakedKnown)
	{
		Out = State->Baked;
		return true;
	}
	if (const FPromoted* Body = Promoted.Find(FPieceKey(TObjectKey<UDreamCityData>(&City), Piece)); Body && Body->bFromOriginal)
	{
		Out = Body->From;
		return true;
	}
	for (const TArray<FDreamCityInstanceGroup>* Groups : { &City.Instances, &City.StreetPieces })
	{
		for (const FDreamCityInstanceGroup& Group : *Groups)
		{
			if (const int32 Index = Group.Instances.Find(Piece); Index != INDEX_NONE && Group.Transforms.IsValidIndex(Index))
			{
				Out = Group.Transforms[Index];
				return true;
			}
		}
	}
	return false;
}

FDreamCityId UDreamCityInteractionSubsystem::BlockOfPiece(const UDreamCityData& City, const FDreamCityId& Piece)
{
	FTransform Baked;
	return BakedPlaceOf(City, Piece, Baked) ? DreamCity::Blocks::BlockAt(City, FVector2D(Baked.GetLocation())) : FDreamCityId();
}

void UDreamCityInteractionSubsystem::ChangedOfBlocks(const UDreamCityData& City, const TSet<FDreamCityId>* Blocks, TArray<FDreamCityId>& Out)
{
	using namespace DreamCityInteractionBlocksPrivate;
	Out.Reset();
	const TObjectKey<UDreamCityData> Key(&City);
	TSet<FDreamCityId> Seen;
	const auto Consider = [&](const FDreamCityId& Piece)
	{
		bool bSeen = false;
		Seen.Add(Piece, &bSeen);
		if (!bSeen && (!Blocks || Blocks->Contains(BlockOfPiece(City, Piece))))
		{
			Out.Add(Piece);
		}
	};
	if (const FCityPieces* Of = Pieces.Find(Key))
	{
		for (const TPair<FDreamCityId, FDreamCityPieceState>& Each : Of->States.GetStates())
		{
			if (!IsOwnersChange(Each.Value))
			{
				Consider(Each.Key);
			}
		}
	}
	// One going or carried, nothing of it kept yet; one with pieces flung from it. Not one made ready alone, standing as it was.
	for (const TPair<FPieceKey, FPromoted>& Each : Promoted)
	{
		const ADreamCityPieceActor* Actor = Each.Value.Actor.Get();
		if (Each.Key.Key == Key && !Each.Value.FragmentOf.IsValid() && (Each.Value.bHeld || (Actor && Actor->IsLoose())))
		{
			Consider(Each.Key.Value);
		}
	}
	for (const TPair<FPieceKey, TArray<FPieceKey>>& Each : Fragments)
	{
		if (Each.Key.Key == Key)
		{
			Consider(Each.Key.Value);
		}
	}
	Out.Sort();
}

bool UDreamCityInteractionSubsystem::PutAsSaved(const UDreamCityData& City, const FDreamCityId& Piece, const FDreamCityPieceStateSaved* Saved,
	TArray<TPair<FDreamCityId, FDreamCitySpotUser>>& Lost)
{
	using namespace DreamCityInteractionBlocksPrivate;
	const FPieceKey Key(TObjectKey<UDreamCityData>(&City), Piece);
	const FDreamCityPieceState* Now = PieceStateOf(City, Piece);
	if (Now && IsOwnersChange(*Now))
	{
		return false;
	}
	FDreamCityPieceState Target = Saved ? Saved->State : FDreamCityPieceState();
	Target.Holder = FDreamCitySpotUser();
	WithoutGames(Target);
	WithGamesOf(Target, Now);
	const FPromoted* Body = Promoted.Find(Key);
	const bool bBody = Body && (Body->bHeld || (Body->Actor.IsValid() && Body->Actor->IsLoose()));
	if (!Saved && !bBody && !Fragments.Contains(Key))
	{
		// Nothing of it but what a game set of it: as it should be.
		FDreamCityPieceState Bare = Now ? *Now : FDreamCityPieceState();
		WithoutGames(Bare);
		if (Bare.IsAsBaked())
		{
			return false;
		}
	}
	if (Target.IsAsBaked())
	{
		return RestorePiece(City, Piece);
	}
	if (Body)
	{
		if (Body->bHeld)
		{
			Lost.Emplace(Piece, Body->Holder);
		}
		Demote(Key, false);
	}
	ClearFragments(Key);
	SetPieceStateAs(City, Piece, Target, /*bCarryKept*/ false);
	const double Time = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	if (FCityPieces* Of = Pieces.Find(Key.Key))
	{
		if (FDreamCityPieceState* Set = Of->States.FindToLearn(Piece); Set && Saved)
		{
			Set->ChangedAt = Time - Saved->Age;
			Set->SeenAt = Time - Saved->Unseen;
		}
	}
	// A door it had open shuts of itself its time after, as one opened now would.
	const int32 Item = Target.DoorOpen != 0.0f ? ItemOf(City, Piece) : INDEX_NONE;
	const FDreamCityKitDoor* Door = Item != INDEX_NONE ? DoorBlockOf(City, Item) : nullptr;
	if (Door && Door->Close > 0.0 && !(Target.Off & DreamCity::Interaction::PieceOff::Broken))
	{
		ShutsAt.Add(Key, Time + Door->Close);
	}
	return true;
}

FDreamCityBlockSnapshot UDreamCityInteractionSubsystem::CaptureBlocks(const UDreamCityData& City, const TConstArrayView<FDreamCityId> Blocks)
{
	using namespace DreamCityInteractionBlocksPrivate;
	check(IsInGameThread());
	FinishBlocks();
	FDreamCityBlockSnapshot Snapshot;
	Snapshot.City = TSoftObjectPtr<UDreamCityData>(FSoftObjectPath(&City));
	Snapshot.bWhole = Blocks.IsEmpty();
	TSet<FDreamCityId> Wanted;
	if (Snapshot.bWhole)
	{
		for (const FDreamCityBlock& Block : City.Blocks)
		{
			Snapshot.Prints.Add(DreamCity::Blocks::PrintOf(City, Block));
			Wanted.Add(Block.Id);
		}
	}
	else
	{
		for (const FDreamCityId& Id : Blocks)
		{
			bool bAgain = false;
			Wanted.Add(Id, &bAgain);
			if (bAgain)
			{
				continue;
			}
			if (const FDreamCityBlock* Block = DreamCity::Blocks::FindBlock(City, Id))
			{
				Snapshot.Prints.Add(DreamCity::Blocks::PrintOf(City, *Block));
			}
			else
			{
				UE_LOG(LogDreamCityInteraction, Warning, TEXT("DCI1025: %s has no block %s to take a snapshot of"), *City.City, *Id.ToString());
			}
		}
	}
	Snapshot.Prints.Sort([](const FDreamCityBlockPrint& A, const FDreamCityBlockPrint& B) { return A.Id < B.Id; });
	// As a save takes them -- one going where it is now, one carried put down where it is -- less what is a game's to set.
	TArray<FDreamCityPieceStateSaved> All;
	CapturePieces(City, All);
	for (FDreamCityPieceStateSaved& Each : All)
	{
		if (IsOwnersChange(Each.State))
		{
			continue;
		}
		WithoutGames(Each.State);
		if (Each.State.IsAsBaked())
		{
			continue;
		}
		const FDreamCityId Block = BlockOfPiece(City, Each.Piece);
		if (!Snapshot.bWhole && !Wanted.Contains(Block))
		{
			continue;
		}
		FDreamCityBlockPieceSaved& Kept = Snapshot.Pieces.AddDefaulted_GetRef();
		Kept.Block = Block;
		const int32 Item = ItemOf(City, Each.Piece);
		Kept.Slot = Item != INDEX_NONE ? City.Interaction.Templates[City.Interaction.Items.Templates[Item]].Slot : NAME_None;
		Kept.bBakedKnown = BakedPlaceOf(City, Each.Piece, Kept.Baked);
		Kept.Saved = MoveTemp(Each);
	}
	return Snapshot;
}

FDreamCityBlockRestoreReport UDreamCityInteractionSubsystem::RestoreBlocks(const UDreamCityData& City, const FDreamCityBlockSnapshot& Snapshot)
{
	check(IsInGameThread());
	FinishBlocks();
	FDreamCityBlockRestoreReport Report;
	// Its blocks as the city has them now: by identity, else found again by their prints.
	TMap<FDreamCityId, int32> EntryOf;
	TSet<FDreamCityId> Scope;
	for (const FDreamCityBlockPrint& Print : Snapshot.Prints)
	{
		bool bById = false;
		const FDreamCityBlock* Found = DreamCity::Blocks::Follow(City, Print, &bById);
		FDreamCityBlockRestored& Entry = Report.Blocks.AddDefaulted_GetRef();
		Entry.Block = Print.Id;
		Entry.Now = Found ? Found->Id : FDreamCityId();
		Entry.How = !Found ? EDreamCityBlockRestored::Default : bById ? EDreamCityBlockRestored::Direct : EDreamCityBlockRestored::Followed;
		EntryOf.Add(Print.Id, Report.Blocks.Num() - 1);
		if (Found)
		{
			Scope.Add(Found->Id);
		}
	}
	// Its pieces as the city has them now: by identity, else of their slot nearest where they were baked in their block now.
	TMap<FDreamCityId, const FDreamCityPieceStateSaved*> Wanted;
	const FDreamCityInteractionItems& Items = City.Interaction.Items;
	for (const FDreamCityBlockPieceSaved& Each : Snapshot.Pieces)
	{
		const int32* Entry = EntryOf.Find(Each.Block);
		FDreamCityBlockRestored* Block = Entry ? &Report.Blocks[*Entry] : nullptr;
		const auto Count = [&Report, Block](int32 FDreamCityBlockRestored::* Field, int32 FDreamCityBlockRestoreReport::* Total)
		{
			++(Report.*Total);
			if (Block)
			{
				++(Block->*Field);
			}
		};
		// Of a block not found, as the city has it.
		if (Block && Block->How == EDreamCityBlockRestored::Default)
		{
			Count(&FDreamCityBlockRestored::Lost, &FDreamCityBlockRestoreReport::Lost);
			continue;
		}
		if (ItemOf(City, Each.Saved.Piece) != INDEX_NONE || HasInstance(City, Each.Saved.Piece))
		{
			Wanted.Add(Each.Saved.Piece, &Each.Saved);
			Count(&FDreamCityBlockRestored::Direct, &FDreamCityBlockRestoreReport::Direct);
			continue;
		}
		TArray<int32> Near;
		if (Each.bBakedKnown && !Each.Slot.IsNone())
		{
			const FDreamCityId Now = Block ? Block->Now : FDreamCityId();
			DreamCity::Interaction::FindItems(City.Interaction, Each.Baked.GetLocation(), FollowPieceWithin, FollowPieceWithin, FollowPieceWithin, [&](const int32 Item)
			{
				return City.Interaction.Templates[Items.Templates[Item]].Slot == Each.Slot && !Wanted.Contains(Items.Pieces[Item])
					&& (!Now.IsValid() || BlockOfPiece(City, Items.Pieces[Item]) == Now);
			}, 1, Near);
		}
		if (Near.IsEmpty())
		{
			Count(&FDreamCityBlockRestored::Lost, &FDreamCityBlockRestoreReport::Lost);
			continue;
		}
		Wanted.Add(Items.Pieces[Near[0]], &Each.Saved);
		Count(&FDreamCityBlockRestored::Followed, &FDreamCityBlockRestoreReport::Followed);
	}
	// Set in this order -- those it had not put back, then its own by identity -- now or over frames; where pieces changed told,
	// those carried taken from whoever carries them told and the line said once all is as the snapshot had it.
	FBlockJob Job;
	Job.City = &City;
	Job.bRestore = true;
	TArray<FDreamCityId> Changed;
	ChangedOfBlocks(City, Snapshot.bWhole ? nullptr : &Scope, Changed);
	for (const FDreamCityId& Piece : Changed)
	{
		if (!Wanted.Contains(Piece))
		{
			Job.Steps.AddDefaulted_GetRef().Piece = Piece;
		}
	}
	const int32 ToPutBack = Job.Steps.Num();
	TArray<FDreamCityId> Setting;
	Wanted.GetKeys(Setting);
	Setting.Sort();
	for (const FDreamCityId& Piece : Setting)
	{
		FBlockStep& Step = Job.Steps.AddDefaulted_GetRef();
		Step.Piece = Piece;
		Step.bSaved = true;
		Step.Saved = *Wanted[Piece];
	}
	Job.Report = Report;
	if (BlockSpread.bSpread)
	{
		StartBlockJob(MoveTemp(Job));
		Report.PutBack = ToPutBack;
		return Report;
	}
	FDreamCityBlockRestoreReport Done;
	StartBlockJob(MoveTemp(Job), &Done, nullptr);
	return Done;
}

int32 UDreamCityInteractionSubsystem::ResetBlocks(const UDreamCityData& City, const TConstArrayView<FDreamCityId> Blocks)
{
	check(IsInGameThread());
	FinishBlocks();
	const TSet<FDreamCityId> Scope(Blocks);
	TArray<FDreamCityId> Changed;
	ChangedOfBlocks(City, Blocks.IsEmpty() ? nullptr : &Scope, Changed);
	FBlockJob Job;
	Job.City = &City;
	for (const FDreamCityId& Piece : Changed)
	{
		// One kept over rounds left as it is.
		if (!IsPieceKept(City, Piece))
		{
			Job.Steps.AddDefaulted_GetRef().Piece = Piece;
		}
	}
	const int32 ToPut = Job.Steps.Num();
	if (BlockSpread.bSpread)
	{
		StartBlockJob(MoveTemp(Job));
		return ToPut;
	}
	int32 Put = 0;
	StartBlockJob(MoveTemp(Job), nullptr, &Put);
	return Put;
}

int32 UDreamCityInteractionSubsystem::NumChangedIn(const UDreamCityData& City, const FDreamCityId& Block)
{
	using namespace DreamCityInteractionBlocksPrivate;
	const TSet<FDreamCityId> Scope({ Block });
	TArray<FDreamCityId> Changed;
	ChangedOfBlocks(City, &Scope, Changed);
	return Changed.FilterByPredicate([&](const FDreamCityId& Piece)
	{
		const FDreamCityPieceState* State = PieceStateOf(City, Piece);
		FDreamCityPieceState Bare = State ? *State : FDreamCityPieceState();
		WithoutGames(Bare);
		return !Bare.IsAsBaked() || Promoted.Contains(FPieceKey(TObjectKey<UDreamCityData>(&City), Piece)) || Fragments.Contains(FPieceKey(TObjectKey<UDreamCityData>(&City), Piece));
	}).Num();
}

void UDreamCityInteractionSubsystem::SetBlockSpread(const FDreamCityBlockSpread& Spread)
{
	BlockSpread = Spread;
	BlockSpread.PiecesPerFrame = FMath::Max(1, BlockSpread.PiecesPerFrame);
	BlockSpread.MillisecondsPerFrame = FMath::Max(0.0f, BlockSpread.MillisecondsPerFrame);
	if (!BlockSpread.bSpread)
	{
		FinishBlocks();
	}
}

void UDreamCityInteractionSubsystem::FinishBlocks()
{
	if (BlockJob)
	{
		TendBlocks(/*bAll*/ true);
	}
}

void UDreamCityInteractionSubsystem::StartBlockJob(FBlockJob&& Job, FDreamCityBlockRestoreReport* OutReport, int32* OutPut)
{
	check(IsInGameThread());
	FinishBlocks();
	BlockSpreadStats = FDreamCityBlockSpreadStats();
	// The navigation made again round where its pieces changed once, as all are set.
	HoldTelling();
	BlockJob.Emplace(MoveTemp(Job));
	BlockJob->StartedFrame = GFrameCounter;
	BlockReportOut = OutReport;
	BlockPutOut = OutPut;
	TendBlocks(/*bAll*/ !BlockSpread.bSpread);
}

void UDreamCityInteractionSubsystem::TendBlocks(const bool bAll)
{
	if (!BlockJob)
	{
		return;
	}
	const double Began = FPlatformTime::Seconds();
	FBlockJob& Job = *BlockJob;
	const UDreamCityData* City = Job.City.Get();
	const int32 Most = bAll ? MAX_int32 : FMath::Max(1, BlockSpread.PiecesPerFrame);
	const double Within = bAll ? 0.0 : BlockSpread.MillisecondsPerFrame / 1000.0;
	int32 Done = 0;
	while (Job.Next < Job.Steps.Num() && Done < Most && (Done == 0 || Within <= 0.0 || FPlatformTime::Seconds() - Began < Within))
	{
		const FBlockStep& Step = Job.Steps[Job.Next++];
		++Done;
		if (!City)
		{
			continue;
		}
		const bool bSet = PutAsSaved(*City, Step.Piece, Step.bSaved ? &Step.Saved : nullptr, Job.Lost);
		if (bSet && !Step.bSaved)
		{
			++(Job.bRestore ? Job.Report.PutBack : Job.Put);
		}
	}
	++BlockSpreadStats.Frames;
	BlockSpreadStats.Pieces += Done;
	const auto Spent = [this, Began]()
	{
		const float Ms = static_cast<float>((FPlatformTime::Seconds() - Began) * 1000.0);
		BlockSpreadStats.WorstMilliseconds = FMath::Max(BlockSpreadStats.WorstMilliseconds, Ms);
		BlockSpreadStats.TotalMilliseconds += Ms;
	};
	if (Job.Next < Job.Steps.Num())
	{
		Spent();
		return;
	}
	// All set: the line said, those carried taken from whoever carries them told, where pieces changed told.
	FBlockJob Ended = MoveTemp(Job);
	BlockJob.Reset();
	if (City && Ended.bRestore)
	{
		const FDreamCityBlockRestoreReport& Report = Ended.Report;
		const int32 NotFound = Report.NumBlocks(EDreamCityBlockRestored::Default);
		const FString Line = FString::Printf(TEXT("DCI1025: %s took back a snapshot of %d blocks -- %d by identity, %d found again, %d not found -- its pieces %d set, %d found again, %d lost; %d others put back"),
			*City->City, Report.Blocks.Num(), Report.NumBlocks(EDreamCityBlockRestored::Direct), Report.NumBlocks(EDreamCityBlockRestored::Followed), NotFound, Report.Direct,
			Report.Followed, Report.Lost, Report.PutBack);
		if (Report.Lost > 0 || NotFound > 0)
		{
			UE_LOG(LogDreamCityInteraction, Warning, TEXT("%s"), *Line);
		}
		else
		{
			UE_LOG(LogDreamCityInteraction, Log, TEXT("%s"), *Line);
		}
	}
	if (BlockReportOut)
	{
		*BlockReportOut = Ended.Report;
	}
	if (BlockPutOut)
	{
		*BlockPutOut = Ended.Put;
	}
	BlockReportOut = nullptr;
	BlockPutOut = nullptr;
	const double Telling = FPlatformTime::Seconds();
	if (City)
	{
		for (const TPair<FDreamCityId, FDreamCitySpotUser>& Each : Ended.Lost)
		{
			OnCarryLost.Broadcast(*City, Each.Key, Each.Value);
		}
	}
	LetGoTelling();
	BlockSpreadStats.TellMilliseconds = static_cast<float>((FPlatformTime::Seconds() - Telling) * 1000.0);
	Spent();
	if (City)
	{
		OnBlocksSet.Broadcast(*City);
	}
}
