// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityInteractionSubsystem.h"

#include "DreamCityAgentsStats.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityBrands.h"
#include "DreamCityData.h"
#include "DreamCityActor.h"
#include "DreamCityInteractionEvents.h"
#include "DreamCityNight.h"
#include "DreamCityRegionState.h"
#include "DreamCitySpotComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"

namespace DreamCity::Tags
{
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(SpotTaken, "DreamCity.Event.Spot.Taken", "Someone at a point a Dream City's people use, in use.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(SpotFreed, "DreamCity.Event.Spot.Freed", "Someone let go of a point, or their reservation ran out.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(SpotBumped, "DreamCity.Event.Spot.Bumped", "Someone's reservation of a point taken by someone before them.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(SpotLost, "DreamCity.Event.Spot.Lost", "A point gone from under whoever held it.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(SpotUsed, "DreamCity.Event.Spot.Used", "Someone at a point a Dream City's people use -- a machine, a bin, a door's -- in use.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(PieceKnocked, "DreamCity.Event.Piece.Knocked", "A piece of a Dream City hit hard enough to move, and set going.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(PieceKicked, "DreamCity.Event.Piece.Kicked", "A piece of a Dream City kicked or pushed by someone on foot.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(PieceBent, "DreamCity.Event.Piece.Bent", "A piece of a Dream City bent by what hit it.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(PieceBroken, "DreamCity.Event.Piece.Broken", "A piece of a Dream City broken by what hit it, its pieces flung.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(PieceTaken, "DreamCity.Event.Piece.Taken", "A piece of a Dream City taken up to be carried, or put away.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(PieceMoved, "DreamCity.Event.Piece.Moved", "A piece of a Dream City put down, come to rest thrown, or placed again.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(DoorOpened, "DreamCity.Event.Door.Opened", "A door of a Dream City beginning to open, or a curtain gone through.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(DoorClosed, "DreamCity.Event.Door.Closed", "A door of a Dream City shut.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(DoorRefused, "DreamCity.Event.Door.Refused", "A door of a Dream City kept shut to whoever would have opened it, its lock saying no.");
}

bool IDreamCityInteractionPolicy::CanUse(const FDreamCitySpotUser& User, const FDreamCityFoundSpot& Spot) const
{
	switch (Spot.Spot.Users)
	{
	case EDreamCityPointUsers::Players:
		return User.Kind == EDreamCitySpotUserKind::Player;
	case EDreamCityPointUsers::People:
		return User.Kind != EDreamCitySpotUserKind::Player;
	default:
		return true;
	}
}

UDreamCityInteractionSubsystem* UDreamCityInteractionSubsystem::Get(const UObject* Context)
{
	const UWorld* World = Context ? Context->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UDreamCityInteractionSubsystem>() : nullptr;
}

bool UDreamCityInteractionSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UDreamCityInteractionSubsystem::Deinitialize()
{
	// Blocks being set over frames let go of with the world: what is left of them is never set, nor told.
	BlockJob.Reset();
	BlockReportOut = nullptr;
	BlockPutOut = nullptr;
	TellingHeld = 0;
	bBlockersOwed = false;
	HeldAreas.Reset();
	DreamCity::Regions::OnChanged().Remove(RegionsHearing);
	Occupancy.Reset();
	Cities.Reset();
	for (const TPair<int32, TWeakObjectPtr<UDreamCitySpotComponent>>& Each : Components)
	{
		if (UDreamCitySpotComponent* Component = Each.Value.Get())
		{
			Component->Source = 0;
		}
	}
	Components.Reset();
	ComponentCells.Reset();
	ComponentCellBySource.Reset();
	DrawnCells.Reset();
	DrawnGroups.Reset();
	Pieces.Reset();
	MovedGroups.Reset();
	MovedAt.Reset();
	MovedHolder.Reset();
	Promoted.Reset();
	Fragments.Reset();
	SaidNoBreaker.Reset();
	Pool.Reset();
	ItemsOf.Reset();
	if (UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this))
	{
		Agents->OnAgentEvent.Remove(Hearing);
	}
	Hearing.Reset();
	Super::Deinitialize();
}

TStatId UDreamCityInteractionSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UDreamCityInteractionSubsystem, STATGROUP_Tickables);
}

void UDreamCityInteractionSubsystem::Tick(const float DeltaTime)
{
	DREAMCITY_SCOPE(STAT_DreamCityInteraction);
	Super::Tick(DeltaTime);
	INC_DWORD_STAT_BY(STAT_DreamCitySpotsHeld, Occupancy.Num());
	// The cells of what drew them gone without a word, forgotten; one of those drawn indexed ahead of what looks for its pieces.
	ForgetGoneDrawers();
	IndexAhead();
	// The pieces that move: those carried by someone gone put down, those at rest drawn where they lie, those ahead of something
	// fast made ready; the doors swinging.
	TendCarried();
	TendPromoted(DeltaTime);
	TendDoors(DeltaTime);
	// Blocks being set over frames: a share more, but not in the frame they were begun.
	if (BlockJob && BlockJob->StartedFrame != GFrameCounter)
	{
		TendBlocks(/*bAll*/ false);
	}
	// What is set out by day alone or night alone, its points off and on as the night falls and lifts: of each city whose points
	// were last put so by the other. By source, whoever is told one is put out free to bring in another city as they look again.
	const bool bNight = IsNightNow();
	TArray<int32> Sources;
	const EDreamCityRound Round = RoundNow();
	for (const TPair<int32, FCitySource>& Each : Cities)
	{
		if (!Each.Value.TimedItems.IsEmpty() && (Each.Value.bTimedNight != bNight || Each.Value.TimedRound != Round))
		{
			Sources.Add(Each.Key);
		}
	}
	Sources.Sort();
	for (const int32 Source : Sources)
	{
		if (FCitySource* City = Cities.Find(Source))
		{
			TendTimed(Source, *City);
		}
	}
	ReadyClock += DeltaTime;
	if (ReadyClock >= ReadyEvery)
	{
		DREAMCITY_SCOPE(STAT_DreamCityInteractionReady);
		ReadyClock = 0.0;
		TendReady();
	}
	// Those changed and unseen long enough put back.
	RestoreClock += DeltaTime;
	if (RestoreClock >= RestoreEvery)
	{
		DREAMCITY_SCOPE(STAT_DreamCityInteractionRestore);
		RestoreClock = 0.0;
		TendRestore();
	}
	int32 Changed = 0;
	for (const TPair<TObjectKey<UDreamCityData>, FCityPieces>& Of : Pieces)
	{
		Changed += Of.Value.States.Num();
	}
	INC_DWORD_STAT_BY(STAT_DreamCityPiecesChanged, Changed);
	INC_DWORD_STAT_BY(STAT_DreamCityPiecesPromoted, Promoted.Num());
	INC_DWORD_STAT_BY(STAT_DreamCityDoorsMoving, MovingDoors.Num());
	DrawPieces();
	// Cities gone, and what was held of them; reservations run out.
	TArray<int32> Gone;
	for (const TPair<int32, FCitySource>& Each : Cities)
	{
		if (!Each.Value.City.IsValid())
		{
			Gone.Add(Each.Key);
		}
	}
	for (const TPair<int32, TWeakObjectPtr<UDreamCitySpotComponent>>& Each : Components)
	{
		if (!Each.Value.IsValid())
		{
			Gone.Add(Each.Key);
		}
	}
	// Cells whose drawer went without saying so: an actor destroyed with its world.
	for (auto It = DrawnCells.CreateIterator(); It; ++It)
	{
		if (!It.Value().Owner.IsValid())
		{
			for (const FDrawnGroup& Group : It.Value().Groups)
			{
				DrawnGroups.Remove(Group.Component.Get());
			}
			It.RemoveCurrent();
		}
	}
	for (const int32 Source : Gone)
	{
		TArray<FDreamCitySpotLost> Lost;
		Occupancy.RemoveSource(Source, Lost);
		Cities.Remove(Source);
		ComponentsRevision += Components.Remove(Source);
		if (const FIntPoint* Cell = ComponentCellBySource.Find(Source))
		{
			if (TArray<int32>* In = ComponentCells.Find(*Cell))
			{
				In->Remove(Source);
			}
			ComponentCellBySource.Remove(Source);
		}
		TellLost(Lost);
	}
	if (Occupancy.Num() > 0)
	{
		TArray<FDreamCitySpotLost> Lost;
		const UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this);
		const UWorld* World = GetWorld();
		Occupancy.Expire(Agents ? Agents->GetTime() : 0.0, World ? World->GetTimeSeconds() : 0.0, Lost);
		TellLost(Lost);
	}
}

int32 UDreamCityInteractionSubsystem::AddCity(const UDreamCityData& City)
{
	for (TPair<int32, FCitySource>& Each : Cities)
	{
		if (Each.Value.City.Get() != &City)
		{
			continue;
		}
		const int32 Source = Each.Key;
		if (Each.Value.Revision != City.Revision)
		{
			// Baked again: its items are others now.
			Each.Value.Revision = City.Revision;
			TArray<FDreamCitySpotLost> Lost;
			Occupancy.RemoveSource(Source, Lost);
			TellLost(Lost);
			Each.Value.bTimedFound = false;
			TendTimed(Source, Each.Value);
		}
		return Source;
	}
	const int32 Source = NextSource++;
	FCitySource& Made = Cities.Add(Source);
	Made.City = &City;
	Made.Revision = City.Revision;
	TendTimed(Source, Made);
	return Source;
}

bool UDreamCityInteractionSubsystem::IsNightNow() const
{
	const UWorld* World = GetWorld();
	const UDreamCityShownSubsystem* Shown = World ? World->GetSubsystem<UDreamCityShownSubsystem>() : nullptr;
	return Shown && Shown->IsNight();
}

EDreamCityRound UDreamCityInteractionSubsystem::RoundNow() const
{
	const UWorld* World = GetWorld();
	const UDreamCityShownSubsystem* Shown = World ? World->GetSubsystem<UDreamCityShownSubsystem>() : nullptr;
	return Shown ? Shown->GetRound() : EDreamCityRound::R1;
}

void UDreamCityInteractionSubsystem::TendTimed(const int32 Source, FCitySource& City)
{
	const UDreamCityData* Data = City.City.Get();
	if (!Data)
	{
		return;
	}
	const FDreamCityInteractionData& Used = Data->Interaction;
	if (!City.bTimedFound)
	{
		City.bTimedFound = true;
		City.TimedItems.Reset();
		TBitArray<> Timed(false, Used.Templates.Num());
		bool bAny = false;
		for (int32 Template = 0; Template < Used.Templates.Num(); ++Template)
		{
			if ((Used.Templates[Template].Shown != EDreamCityShown::Always || DreamCity::Rounds::Normal(Used.Templates[Template].Rounds) != DreamCity::Rounds::Every)
				&& !Used.Templates[Template].Interaction.Points.IsEmpty())
			{
				Timed[Template] = true;
				bAny = true;
			}
		}
		for (int32 Item = 0; bAny && Item < Used.Items.Num(); ++Item)
		{
			if (Timed.IsValidIndex(Used.Items.Templates[Item]) && Timed[Used.Items.Templates[Item]])
			{
				City.TimedItems.Add(Item);
			}
		}
	}
	if (City.TimedItems.IsEmpty())
	{
		return;
	}
	const bool bNight = IsNightNow();
	City.bTimedNight = bNight;
	const EDreamCityRound Round = RoundNow();
	City.TimedRound = Round;
	TArray<int32> Off;
	TArray<int32> On;
	for (const int32 Item : City.TimedItems)
	{
		(DreamCity::Interaction::IsShown(Used.Templates[Used.Items.Templates[Item]].Shown, Used.Templates[Used.Items.Templates[Item]].Rounds, bNight, Round) ? On : Off).Add(Item);
	}
	TArray<FDreamCitySpotLost> Lost;
	Occupancy.SetOff(Source, On, DreamCity::Interaction::PieceOff::Unshown, false, Lost);
	Occupancy.SetOff(Source, Off, DreamCity::Interaction::PieceOff::Unshown, true, Lost);
	TellLost(Lost);
}

const UDreamCityData* UDreamCityInteractionSubsystem::CityOf(const int32 Source) const
{
	const FCitySource* Found = Cities.Find(Source);
	return Found ? Found->City.Get() : nullptr;
}

int32 UDreamCityInteractionSubsystem::FindCity(const UDreamCityData& City) const
{
	for (const TPair<int32, FCitySource>& Each : Cities)
	{
		if (Each.Value.City.Get() == &City)
		{
			return Each.Key;
		}
	}
	return 0;
}

FString UDreamCityInteractionSubsystem::Report() const
{
	int32 Reserved = 0;
	int32 Used = 0;
	int32 People = 0;
	Occupancy.ForEach([&](const FDreamCitySpotRef&, const FDreamCityOccupant& Holder)
	{
		(Holder.State == EDreamCitySpotState::Used ? Used : Reserved) += 1;
		People += Holder.User.Kind == EDreamCitySpotUserKind::Person ? 1 : 0;
	});
	// And the pieces changed: moved, hidden, drawn with another mesh; those with a body of their own.
	int32 Moved = 0;
	int32 Hidden = 0;
	int32 Replaced = 0;
	for (const TPair<TObjectKey<UDreamCityData>, FCityPieces>& Of : Pieces)
	{
		for (const TPair<FDreamCityId, FDreamCityPieceState>& Each : Of.Value.States.GetStates())
		{
			Moved += Each.Value.Where == EDreamCityPieceWhere::Moved ? 1 : 0;
			Hidden += Each.Value.Where == EDreamCityPieceWhere::Hidden ? 1 : 0;
			Replaced += Each.Value.bReplaced ? 1 : 0;
		}
	}
	return FString::Printf(TEXT("the world's interaction: %d points held of %d cities -- %d reserved, %d in use, %d of them by a crowd's people; %d pieces off; %llu changes; ")
		TEXT("pieces changed: %d moved, %d hidden, %d drawn with another mesh, %d drawn moved or changed, %d with a body of their own"),
		Occupancy.Num(), Cities.Num(), Reserved, Used, People, Occupancy.NumOff(), Occupancy.GetChange(), Moved, Hidden, Replaced, MovedAt.Num(), Promoted.Num());
}

const UDreamCityData* UDreamCityInteractionSubsystem::LiveCity(const int32 Source)
{
	const FCitySource* Found = Cities.Find(Source);
	const UDreamCityData* City = Found ? Found->City.Get() : nullptr;
	if (!City)
	{
		return nullptr;
	}
	if (City->Revision != Found->Revision)
	{
		AddCity(*City);
		return nullptr;
	}
	return City;
}

FDreamCitySpotRef UDreamCityInteractionSubsystem::RefOf(const UDreamCityData& City, const int32 Item, const int32 Point)
{
	return FDreamCitySpotRef(AddCity(City), Item, Point);
}

void UDreamCityInteractionSubsystem::FillFound(const FDreamCitySpotRef& Ref, const UDreamCityData* City, UDreamCitySpotComponent* Component, FDreamCitySpot&& Spot,
	const FVector& From, FDreamCityFoundSpot& Out) const
{
	Out.Ref = Ref;
	Out.City = City;
	Out.Component = Component;
	Out.Piece = City && City->Interaction.Items.Pieces.IsValidIndex(Spot.Item) ? City->Interaction.Items.Pieces[Spot.Item] : FDreamCityId();
	Out.Distance = FVector::Dist2D(Spot.Transform.GetLocation(), From);
	Out.Spot = MoveTemp(Spot);
	Out.State = Occupancy.StateOf(Out.Ref);
	const FDreamCityOccupant* Holder = Occupancy.Find(Out.Ref);
	Out.Holder = Holder ? Holder->User : FDreamCitySpotUser();
}

bool UDreamCityInteractionSubsystem::CanUse(const FDreamCitySpotUser& User, const FDreamCityFoundSpot& Spot) const
{
	if (!User.IsValid())
	{
		return true;
	}
	return Policy ? Policy->CanUse(User, Spot) : IDreamCityInteractionPolicy().CanUse(User, Spot);
}

void UDreamCityInteractionSubsystem::FindSpots(const FDreamCitySpotSearch& Search, TArray<FDreamCityFoundSpot>& Out)
{
	DREAMCITY_SCOPE(STAT_DreamCityInteractionFind);
	check(IsInGameThread());
	TArray<FDreamCityFoundSpot> Found;
	FDreamCitySpotQuery Query = Search.Query;
	Query.Max = 0;
	if (Search.City)
	{
		AddCity(*Search.City);
	}
	else if (const UWorld* World = GetWorld())
	{
		// Every city of the world, its points in whatever asks after them first: a player's search too, where no crowd or
		// interaction component of the city's has brought them in.
		for (TActorIterator<ADreamCityActor> It(World); It; ++It)
		{
			if (const UDreamCityData* City = It->City.Get())
			{
				AddCity(*City);
			}
		}
	}
	TArray<int32> Sources;
	Cities.GetKeys(Sources);
	Sources.Sort();
	TArray<FDreamCitySpot> Laid;
	// Of those found, those its user may use and, unless asked for those taken too, take now; never one off.
	const auto Keep = [&](FDreamCityFoundSpot&& Each)
	{
		if (Each.State == EDreamCitySpotState::Off || !CanUse(Search.User, Each))
		{
			return;
		}
		if (!Search.bTaken)
		{
			const bool bTakeable = Search.User.IsValid() ? Occupancy.CanTake(Each.Ref, BlocksOf(Each.Ref), Search.User) : Each.State == EDreamCitySpotState::Free;
			if (!bTakeable)
			{
				return;
			}
		}
		Found.Add(MoveTemp(Each));
	};
	for (const int32 Source : Sources)
	{
		const UDreamCityData* City = LiveCity(Source);
		if (!City || (Search.City && City != Search.City))
		{
			continue;
		}
		Laid.Reset();
		DreamCity::Interaction::FindSpots(City->Interaction, Query, Laid);
		for (FDreamCitySpot& Spot : Laid)
		{
			if (Pieces.Contains(TObjectKey<UDreamCityData>(City)))
			{
				TArray<FDreamCitySpot> One = { Spot };
				MoveSpots(*City, Spot.Item, One);
				Spot = MoveTemp(One[0]);
			}
			FDreamCityFoundSpot Each;
			const FDreamCitySpotRef Ref(Source, Spot.Item, Spot.Index);
			FillFound(Ref, City, nullptr, MoveTemp(Spot), Search.Query.Location, Each);
			Keep(MoveTemp(Each));
		}
	}
	// The components' near the search, as their points stand.
	if (!Search.City && Search.bComponents && !Components.IsEmpty())
	{
		const double Reach = Search.Query.Radius + ComponentReach;
		const FIntPoint Low = ComponentCellOf(Search.Query.Location - FVector(Reach, Reach, 0.0));
		const FIntPoint High = ComponentCellOf(Search.Query.Location + FVector(Reach, Reach, 0.0));
		TArray<int32> Near;
		for (int32 Y = Low.Y; Y <= High.Y; ++Y)
		{
			for (int32 X = Low.X; X <= High.X; ++X)
			{
				if (const TArray<int32>* In = ComponentCells.Find(FIntPoint(X, Y)))
				{
					Near.Append(*In);
				}
			}
		}
		Near.Sort();
		const double RadiusSquared = Search.Query.Radius * Search.Query.Radius;
		for (const int32 Source : Near)
		{
			UDreamCitySpotComponent* Component = ComponentOf(Source);
			if (!Component)
			{
				continue;
			}
			Laid.Reset();
			Component->LaySpots(Laid);
			for (FDreamCitySpot& Spot : Laid)
			{
				const FVector At = Spot.Transform.GetLocation();
				if (FVector::DistSquaredXY(At, Search.Query.Location) > RadiusSquared || At.Z < Search.Query.Location.Z - Search.Query.Below
					|| At.Z > Search.Query.Location.Z + Search.Query.Above || (!Search.Query.Kinds.IsEmpty() && !Search.Query.Kinds.Contains(Spot.Kind))
					|| Search.Query.Tags.ContainsByPredicate([&Spot](const FString& Tag) { return !Spot.Point->Tags.Contains(Tag); }))
				{
					continue;
				}
				if (Search.Query.bForPlayers.IsSet() && Spot.Users != EDreamCityPointUsers::All && (Spot.Users == EDreamCityPointUsers::Players) != Search.Query.bForPlayers.GetValue())
				{
					continue;
				}
				FDreamCityFoundSpot Each;
				const FDreamCitySpotRef Ref(Source, 0, Spot.Index);
				FillFound(Ref, nullptr, Component, MoveTemp(Spot), Search.Query.Location, Each);
				Keep(MoveTemp(Each));
			}
		}
	}
	const FVector& From = Search.Query.Location;
	Found.Sort([&From](const FDreamCityFoundSpot& A, const FDreamCityFoundSpot& B)
	{
		if (A.Distance != B.Distance)
		{
			return A.Distance < B.Distance;
		}
		const double UpA = FMath::Abs(A.Spot.Transform.GetLocation().Z - From.Z);
		const double UpB = FMath::Abs(B.Spot.Transform.GetLocation().Z - From.Z);
		return UpA != UpB ? UpA < UpB : A.Ref < B.Ref;
	});
	if (Search.Query.Max > 0 && Found.Num() > Search.Query.Max)
	{
		Found.SetNum(Search.Query.Max);
	}
	Out.Append(MoveTemp(Found));
}

bool UDreamCityInteractionSubsystem::SpotsOfSource(const int32 Source, const int32 Item, TArray<FDreamCitySpot>& Out)
{
	if (const UDreamCityData* City = LiveCity(Source))
	{
		DreamCity::Interaction::SpotsOf(City->Interaction, Item, Out);
		MoveSpots(*City, Item, Out);
		return true;
	}
	if (const UDreamCitySpotComponent* Component = ComponentOf(Source); Component && Item == 0)
	{
		Component->LaySpots(Out);
		return true;
	}
	return false;
}

bool UDreamCityInteractionSubsystem::Resolve(const FDreamCitySpotRef& Ref, FDreamCityFoundSpot& Out)
{
	TArray<FDreamCitySpot> Spots;
	if (!Ref.IsValid() || !SpotsOfSource(Ref.Source, Ref.Item, Spots) || !Spots.IsValidIndex(Ref.Point))
	{
		return false;
	}
	const FVector At = Spots[Ref.Point].Transform.GetLocation();
	FillFound(Ref, CityOf(Ref.Source), ComponentOf(Ref.Source), MoveTemp(Spots[Ref.Point]), At, Out);
	Out.Distance = 0.0;
	return true;
}

TArray<FDreamCitySpotRef> UDreamCityInteractionSubsystem::BlocksOf(const FDreamCitySpotRef& Ref)
{
	TArray<FDreamCitySpotRef> Blocks;
	TArray<FDreamCitySpot> Spots;
	if (!Ref.IsValid() || !SpotsOfSource(Ref.Source, Ref.Item, Spots))
	{
		return Blocks;
	}
	if (!Spots.IsValidIndex(Ref.Point) || !Spots[Ref.Point].Point || Spots[Ref.Point].Point->Blocks.IsEmpty())
	{
		return Blocks;
	}
	const TArray<FName>& Kinds = Spots[Ref.Point].Point->Blocks;
	for (const FDreamCitySpot& Other : Spots)
	{
		if (Other.Index != Ref.Point && Kinds.Contains(Other.Kind))
		{
			Blocks.Add(FDreamCitySpotRef(Ref.Source, Ref.Item, Other.Index));
		}
	}
	return Blocks;
}

bool UDreamCityInteractionSubsystem::CanTake(const FDreamCitySpotRef& Ref, const FDreamCitySpotUser& User)
{
	FDreamCityFoundSpot Spot;
	return Resolve(Ref, Spot) && CanUse(User, Spot) && Occupancy.CanTake(Ref, BlocksOf(Ref), User);
}

EDreamCitySpotClock UDreamCityInteractionSubsystem::ClockOf(const FDreamCitySpotUser& User)
{
	return User.Kind == EDreamCitySpotUserKind::Person || User.Kind == EDreamCitySpotUserKind::CastMember ? EDreamCitySpotClock::City : EDreamCitySpotClock::World;
}

double UDreamCityInteractionSubsystem::NowFor(const FDreamCitySpotUser& User) const
{
	if (ClockOf(User) == EDreamCitySpotClock::City)
	{
		const UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this);
		return Agents ? Agents->GetTime() : 0.0;
	}
	const UWorld* World = GetWorld();
	return World ? World->GetTimeSeconds() : 0.0;
}

bool UDreamCityInteractionSubsystem::Take(const FDreamCitySpotRef& Ref, const FDreamCitySpotUser& User, const double Until, const bool bUse)
{
	check(IsInGameThread());
	FDreamCityFoundSpot Spot;
	if (!Resolve(Ref, Spot) || !CanUse(User, Spot))
	{
		return false;
	}
	const TArray<FDreamCitySpotRef> Blocks = BlocksOf(Ref);
	if (!Occupancy.CanTake(Ref, Blocks, User))
	{
		return false;
	}
	// One at a time: what else they held let go.
	for (const FDreamCitySpotRef& Other : Occupancy.HeldBy(User))
	{
		if (Other != Ref && Occupancy.Release(Other, User))
		{
			Tell(DreamCity::Tags::SpotFreed, Other, User, EDreamCitySpotLoss::Released);
		}
	}
	const bool bWasUsed = Occupancy.StateOf(Ref) == EDreamCitySpotState::Used && Occupancy.Find(Ref) && Occupancy.Find(Ref)->User == User;
	TArray<FDreamCitySpotLost> Lost;
	const double Now = NowFor(User);
	const bool bTaken = bUse ? Occupancy.Occupy(Ref, Blocks, User, Now, ClockOf(User), Lost) : Occupancy.Reserve(Ref, Blocks, User, Now, Until, ClockOf(User), Lost);
	TellLost(Lost);
	if (bTaken && bUse && !bWasUsed)
	{
		Tell(DreamCity::Tags::SpotTaken, Ref, User, EDreamCitySpotLoss::Released);
	}
	return bTaken;
}

bool UDreamCityInteractionSubsystem::Reserve(const FDreamCitySpotRef& Ref, const FDreamCitySpotUser& User, const double WalkSeconds)
{
	return Take(Ref, User, NowFor(User) + FMath::Min(FMath::Max(WalkSeconds, 0.0) * 1.5 + ReserveSlack, MaxReserve), false);
}

bool UDreamCityInteractionSubsystem::Renew(const FDreamCitySpotRef& Ref, const FDreamCitySpotUser& User, const double WalkSeconds)
{
	return Occupancy.Renew(Ref, User, NowFor(User) + FMath::Min(FMath::Max(WalkSeconds, 0.0) * 1.5 + ReserveSlack, MaxReserve));
}

bool UDreamCityInteractionSubsystem::Occupy(const FDreamCitySpotRef& Ref, const FDreamCitySpotUser& User)
{
	return Take(Ref, User, 0.0, true);
}

bool UDreamCityInteractionSubsystem::Release(const FDreamCitySpotRef& Ref, const FDreamCitySpotUser& User)
{
	check(IsInGameThread());
	if (!Occupancy.Release(Ref, User))
	{
		return false;
	}
	Tell(DreamCity::Tags::SpotFreed, Ref, User, EDreamCitySpotLoss::Released);
	return true;
}

int32 UDreamCityInteractionSubsystem::ReleaseWhere(const TFunctionRef<bool(const FDreamCitySpotUser&)> Which)
{
	check(IsInGameThread());
	return Occupancy.ReleaseWhere(Which);
}

int32 UDreamCityInteractionSubsystem::ReleaseIf(const TFunctionRef<bool(const FDreamCitySpotRef&, const FDreamCitySpotUser&)> Which)
{
	check(IsInGameThread());
	return Occupancy.ReleaseIf([&Which](const FDreamCitySpotRef& Spot, const FDreamCityOccupant& Holder) { return Which(Spot, Holder.User); });
}

bool UDreamCityInteractionSubsystem::Hold(const FDreamCitySpotRef& Ref, const FDreamCitySpotUser& User, const bool bUsed, const double SecondsLeft)
{
	check(IsInGameThread());
	FDreamCityFoundSpot Spot;
	if (!User.IsValid() || !Resolve(Ref, Spot))
	{
		return false;
	}
	TArray<FDreamCitySpotLost> Lost;
	const double Now = NowFor(User);
	const TArray<FDreamCitySpotRef> Blocks = BlocksOf(Ref);
	const bool bHeld = bUsed ? Occupancy.Occupy(Ref, Blocks, User, Now, ClockOf(User), Lost)
		: Occupancy.Reserve(Ref, Blocks, User, Now, Now + FMath::Max(SecondsLeft, 0.0), ClockOf(User), Lost);
	TellLost(Lost);
	return bHeld;
}

void UDreamCityInteractionSubsystem::SetPieceOff(const UDreamCityData& City, const int32 Item, const uint32 Reason, const bool bOff)
{
	check(IsInGameThread());
	TArray<FDreamCitySpotLost> Lost;
	Occupancy.SetOff(AddCity(City), Item, Reason, bOff, Lost);
	TellLost(Lost);
}

FDreamCitySpotRef UDreamCityInteractionSubsystem::HeldBy(const FDreamCitySpotUser& User) const
{
	const TArray<FDreamCitySpotRef> Held = Occupancy.HeldBy(User);
	return Held.IsEmpty() ? FDreamCitySpotRef() : Held[0];
}

void UDreamCityInteractionSubsystem::SetPolicy(TSharedPtr<IDreamCityInteractionPolicy> InPolicy)
{
	Policy = MoveTemp(InPolicy);
}

void UDreamCityInteractionSubsystem::TellLost(const TConstArrayView<FDreamCitySpotLost> Lost)
{
	for (const FDreamCitySpotLost& Each : Lost)
	{
		OnSpotLost.Broadcast(Each);
		const FGameplayTag& Tag = Each.Why == EDreamCitySpotLoss::Bumped ? DreamCity::Tags::SpotBumped
			: Each.Why == EDreamCitySpotLoss::Expired ? DreamCity::Tags::SpotFreed : DreamCity::Tags::SpotLost;
		Tell(Tag, Each.Spot, Each.User, Each.Why);
	}
}

void UDreamCityInteractionSubsystem::Tell(const FGameplayTag& Tag, const FDreamCitySpotRef& Ref, const FDreamCitySpotUser& User, const EDreamCitySpotLoss Why)
{
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this);
	if (!Agents)
	{
		return;
	}
	FDreamCitySpotEvent Payload;
	Payload.Spot = Ref;
	Payload.User = User;
	Payload.Why = Why;
	FDreamCityAgentEvent Event;
	Event.Tag = Tag;
	TArray<FDreamCitySpot> Spots;
	if (const UDreamCityData* City = CityOf(Ref.Source))
	{
		DreamCity::Interaction::SpotsOf(City->Interaction, Ref.Item, Spots);
		Payload.Piece = City->Interaction.Items.Pieces.IsValidIndex(Ref.Item) ? City->Interaction.Items.Pieces[Ref.Item] : FDreamCityId();
	}
	else if (UDreamCitySpotComponent* Component = ComponentOf(Ref.Source))
	{
		Component->LaySpots(Spots);
		Payload.Component = Component;
	}
	if (Spots.IsValidIndex(Ref.Point))
	{
		Payload.Kind = Spots[Ref.Point].Kind;
		Event.Location = Spots[Ref.Point].Transform.GetLocation();
	}
	if (User.Kind == EDreamCitySpotUserKind::Npc)
	{
		Event.Actor = Cast<AActor>(User.Object.Get());
	}
	// A point of the kind use taken into use: used, said with what it is and where, and under its own event's tag besides.
	const bool bUsed = Tag == DreamCity::Tags::SpotTaken && Payload.Kind == DreamCity::Interaction::Use && Spots.IsValidIndex(Ref.Point);
	FDreamCityAgentEvent Used;
	if (bUsed)
	{
		const FDreamCityKitPoint* Point = Spots[Ref.Point].Point;
		for (const FString& Each : Point ? Point->Tags : TArray<FString>())
		{
			Payload.Tags.Add(FName(Each));
		}
		if (Point && !Point->Event.IsEmpty())
		{
			Payload.Event = FGameplayTag::RequestGameplayTag(FName(Point->Event), /*ErrorIfNotFound*/ false);
			bool bSaid = false;
			if (!Payload.Event.IsValid() && (SaidEvents.Add(Point->Event, &bSaid), !bSaid))
			{
				UE_LOG(LogDreamCityInteraction, Warning, TEXT("DCI1012: a point's Event names %s, no gameplay tag registered: used is told without it"), *Point->Event);
			}
		}
		if (const UDreamCityData* City = CityOf(Ref.Source); City && City->Interaction.Items.Owners.IsValidIndex(Ref.Item))
		{
			const int32 Lot = City->FindLot(City->Interaction.Items.Owners[Ref.Item]);
			if (City->Lots.IsValidIndex(Lot))
			{
				Payload.Lot = City->Lots[Lot].Id;
				Payload.Use = City->Lots[Lot].Use;
				const FDreamCityBrand* Brand = DreamCity::Brands::BrandOf(City->Lots[Lot], City->Expansion.Brands);
				Payload.Brand = Brand ? Brand->Name : NAME_None;
			}
		}
		Used = Event;
		Used.Tag = DreamCity::Tags::SpotUsed;
		Used.Payload = FInstancedStruct::Make(Payload);
	}
	Event.Payload = FInstancedStruct::Make(Payload);
	Agents->Tell(MoveTemp(Event));
	if (bUsed)
	{
		const FGameplayTag Own = Payload.Event;
		Agents->Tell(FDreamCityAgentEvent(Used));
		if (Own.IsValid())
		{
			Used.Tag = Own;
			Agents->Tell(MoveTemp(Used));
		}
	}
}

FIntPoint UDreamCityInteractionSubsystem::ComponentCellOf(const FVector& Location) const
{
	return FIntPoint(FMath::FloorToInt32(Location.X / ComponentCell), FMath::FloorToInt32(Location.Y / ComponentCell));
}

UDreamCitySpotComponent* UDreamCityInteractionSubsystem::ComponentOf(const int32 Source) const
{
	const TWeakObjectPtr<UDreamCitySpotComponent>* Found = Components.Find(Source);
	return Found ? Found->Get() : nullptr;
}

void UDreamCityInteractionSubsystem::GetComponents(TArray<UDreamCitySpotComponent*>& Out) const
{
	Out.Reset();
	TArray<int32> Sources;
	Components.GetKeys(Sources);
	Sources.Sort();
	for (const int32 Source : Sources)
	{
		if (UDreamCitySpotComponent* Component = ComponentOf(Source))
		{
			Out.Add(Component);
		}
	}
}

const FDreamCityInteractionTemplate* UDreamCityInteractionSubsystem::FindKitSlot(const FString& Kit, const FName Slot) const
{
	const auto Of = [&Kit, Slot](const UDreamCityData* City) -> const FDreamCityInteractionTemplate*
	{
		return City ? DreamCity::Interaction::SlotTemplate(City->Interaction, Kit, Slot) : nullptr;
	};
	TArray<int32> Sources;
	Cities.GetKeys(Sources);
	Sources.Sort();
	for (const int32 Source : Sources)
	{
		if (const FDreamCityInteractionTemplate* Found = Of(CityOf(Source)))
		{
			return Found;
		}
	}
	if (const UWorld* World = GetWorld())
	{
		for (TActorIterator<ADreamCityActor> It(World); It; ++It)
		{
			if (const FDreamCityInteractionTemplate* Found = Of(It->City.Get()))
			{
				return Found;
			}
		}
	}
	return nullptr;
}

void UDreamCityInteractionSubsystem::AddComponent(UDreamCitySpotComponent& Component)
{
	check(IsInGameThread());
	if (Component.Source != 0 && ComponentOf(Component.Source) == &Component)
	{
		return;
	}
	Component.Rebuild([this](const FString& Kit, const FName Slot) { return FindKitSlot(Kit, Slot); });
	const int32 Source = NextSource++;
	Component.Source = Source;
	Components.Add(Source, &Component);
	++ComponentsRevision;
	ComponentReach = FMath::Max(ComponentReach, Component.GetReach());
	const FIntPoint Cell = ComponentCellOf(Component.GetComponentLocation());
	ComponentCells.FindOrAdd(Cell).Add(Source);
	ComponentCellBySource.Add(Source, Cell);
	CheckKey(Component);
}

void UDreamCityInteractionSubsystem::RemoveComponent(UDreamCitySpotComponent& Component)
{
	check(IsInGameThread());
	const int32 Source = Component.Source;
	if (Source == 0 || ComponentOf(Source) != &Component)
	{
		return;
	}
	Component.Source = 0;
	Components.Remove(Source);
	++ComponentsRevision;
	if (const FIntPoint* Cell = ComponentCellBySource.Find(Source))
	{
		if (TArray<int32>* In = ComponentCells.Find(*Cell))
		{
			In->Remove(Source);
		}
		ComponentCellBySource.Remove(Source);
	}
	TArray<FDreamCitySpotLost> Lost;
	Occupancy.RemoveSource(Source, Lost);
	TellLost(Lost);
	// Its key another's again, where another had it too.
	for (const TPair<int32, TWeakObjectPtr<UDreamCitySpotComponent>>& Each : Components)
	{
		if (UDreamCitySpotComponent* Other = Each.Value.Get(); Other && Other->bKeyTaken && Other->Key == Component.Key)
		{
			CheckKey(*Other);
		}
	}
}

void UDreamCityInteractionSubsystem::MoveComponent(UDreamCitySpotComponent& Component)
{
	const int32 Source = Component.Source;
	FIntPoint* Was = ComponentCellBySource.Find(Source);
	if (!Was)
	{
		return;
	}
	++ComponentsRevision;
	const FIntPoint Cell = ComponentCellOf(Component.GetComponentLocation());
	if (Cell != *Was)
	{
		if (TArray<int32>* In = ComponentCells.Find(*Was))
		{
			In->Remove(Source);
		}
		ComponentCells.FindOrAdd(Cell).Add(Source);
		*Was = Cell;
	}
}

void UDreamCityInteractionSubsystem::SetComponentOff(UDreamCitySpotComponent& Component, const uint32 Reason, const bool bOff)
{
	check(IsInGameThread());
	if (Component.Source == 0)
	{
		return;
	}
	TArray<FDreamCitySpotLost> Lost;
	Occupancy.SetOff(Component.Source, 0, Reason, bOff, Lost);
	TellLost(Lost);
}

void UDreamCityInteractionSubsystem::CheckKey(UDreamCitySpotComponent& Component)
{
	Component.bKeyTaken = false;
	if (Component.Key.IsEmpty())
	{
		return;
	}
	TArray<int32> Sources;
	Components.GetKeys(Sources);
	Sources.Sort();
	for (const int32 Source : Sources)
	{
		const UDreamCitySpotComponent* Other = ComponentOf(Source);
		if (!Other || Other == &Component || Source > Component.Source)
		{
			continue;
		}
		if (Other->Key == Component.Key && !Other->bKeyTaken)
		{
			Component.bKeyTaken = true;
			UE_LOG(LogDreamCityInteraction, Warning, TEXT("DCI1006: %s has the key %s, which %s has already: what is held of its points is not kept over a save"),
				*Component.GetPathName(), *Component.Key, *Other->GetPathName());
			return;
		}
	}
}
