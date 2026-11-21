// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityInteractionSubsystem.h"

#include "DreamCityAgentsSubsystem.h"
#include "DreamCityData.h"
#include "DreamCityInteractionEvents.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

namespace DreamCity::Tags
{
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(SpotTaken, "DreamCity.Event.Spot.Taken", "Someone at a point a Dream City's people use, in use.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(SpotFreed, "DreamCity.Event.Spot.Freed", "Someone let go of a point, or their reservation ran out.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(SpotBumped, "DreamCity.Event.Spot.Bumped", "Someone's reservation of a point taken by someone before them.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(SpotLost, "DreamCity.Event.Spot.Lost", "A point gone from under whoever held it.");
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
	Occupancy.Reset();
	Cities.Reset();
	Super::Deinitialize();
}

TStatId UDreamCityInteractionSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UDreamCityInteractionSubsystem, STATGROUP_Tickables);
}

void UDreamCityInteractionSubsystem::Tick(const float DeltaTime)
{
	Super::Tick(DeltaTime);
	// Cities gone, and what was held of them; reservations run out.
	TArray<int32> Gone;
	for (const TPair<int32, FCitySource>& Each : Cities)
	{
		if (!Each.Value.City.IsValid())
		{
			Gone.Add(Each.Key);
		}
	}
	for (const int32 Source : Gone)
	{
		TArray<FDreamCitySpotLost> Lost;
		Occupancy.RemoveSource(Source, Lost);
		Cities.Remove(Source);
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
		}
		return Source;
	}
	const int32 Source = NextSource++;
	FCitySource& Made = Cities.Add(Source);
	Made.City = &City;
	Made.Revision = City.Revision;
	return Source;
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
	return FString::Printf(TEXT("the world's interaction: %d points held of %d cities -- %d reserved, %d in use, %d of them by a crowd's people; %d pieces off; %llu changes"),
		Occupancy.Num(), Cities.Num(), Reserved, Used, People, Occupancy.NumOff(), Occupancy.GetChange());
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

void UDreamCityInteractionSubsystem::FillFound(const int32 Source, const UDreamCityData& City, FDreamCitySpot&& Spot, const FVector& From, FDreamCityFoundSpot& Out) const
{
	Out.Ref = FDreamCitySpotRef(Source, Spot.Item, Spot.Index);
	Out.City = &City;
	Out.Piece = City.Interaction.Items.Pieces.IsValidIndex(Spot.Item) ? City.Interaction.Items.Pieces[Spot.Item] : FDreamCityId();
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
	check(IsInGameThread());
	TArray<FDreamCityFoundSpot> Found;
	FDreamCitySpotQuery Query = Search.Query;
	Query.Max = 0;
	if (Search.City)
	{
		AddCity(*Search.City);
	}
	TArray<int32> Sources;
	Cities.GetKeys(Sources);
	Sources.Sort();
	TArray<FDreamCitySpot> Laid;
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
			FDreamCityFoundSpot Each;
			FillFound(Source, *City, MoveTemp(Spot), Search.Query.Location, Each);
			if (Each.State == EDreamCitySpotState::Off || !CanUse(Search.User, Each))
			{
				continue;
			}
			if (!Search.bTaken)
			{
				const bool bTakeable = Search.User.IsValid() ? Occupancy.CanTake(Each.Ref, BlocksOf(Each.Ref), Search.User) : Each.State == EDreamCitySpotState::Free;
				if (!bTakeable)
				{
					continue;
				}
			}
			Found.Add(MoveTemp(Each));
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

bool UDreamCityInteractionSubsystem::Resolve(const FDreamCitySpotRef& Ref, FDreamCityFoundSpot& Out)
{
	const UDreamCityData* City = Ref.IsValid() ? LiveCity(Ref.Source) : nullptr;
	if (!City)
	{
		return false;
	}
	TArray<FDreamCitySpot> Spots;
	DreamCity::Interaction::SpotsOf(City->Interaction, Ref.Item, Spots);
	if (!Spots.IsValidIndex(Ref.Point))
	{
		return false;
	}
	FillFound(Ref.Source, *City, MoveTemp(Spots[Ref.Point]), Spots[Ref.Point].Transform.GetLocation(), Out);
	Out.Distance = 0.0;
	return true;
}

TArray<FDreamCitySpotRef> UDreamCityInteractionSubsystem::BlocksOf(const FDreamCitySpotRef& Ref)
{
	TArray<FDreamCitySpotRef> Blocks;
	const UDreamCityData* City = Ref.IsValid() ? LiveCity(Ref.Source) : nullptr;
	if (!City)
	{
		return Blocks;
	}
	TArray<FDreamCitySpot> Spots;
	DreamCity::Interaction::SpotsOf(City->Interaction, Ref.Item, Spots);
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
	return User.Kind == EDreamCitySpotUserKind::Person || User.Kind == EDreamCitySpotUserKind::Cast ? EDreamCitySpotClock::City : EDreamCitySpotClock::World;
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
	if (const UDreamCityData* City = CityOf(Ref.Source))
	{
		TArray<FDreamCitySpot> Spots;
		DreamCity::Interaction::SpotsOf(City->Interaction, Ref.Item, Spots);
		if (Spots.IsValidIndex(Ref.Point))
		{
			Payload.Kind = Spots[Ref.Point].Kind;
			Event.Location = Spots[Ref.Point].Transform.GetLocation();
		}
		Payload.Piece = City->Interaction.Items.Pieces.IsValidIndex(Ref.Item) ? City->Interaction.Items.Pieces[Ref.Item] : FDreamCityId();
	}
	if (User.Kind == EDreamCitySpotUserKind::Npc)
	{
		Event.Actor = Cast<AActor>(User.Object.Get());
	}
	Event.Payload = FInstancedStruct::Make(Payload);
	Agents->Tell(MoveTemp(Event));
}
