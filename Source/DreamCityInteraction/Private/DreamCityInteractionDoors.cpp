// Copyright DreamMoon. All Rights Reserved.

// A world's cities' doors: what each lets through -- what a game set for that door, then the interiors' rule, then the shops',
// then the interaction's own, the first that says anything having its way -- and what is told as that changes.

#include "DreamCityAgentsSubsystem.h"
#include "DreamCityData.h"
#include "DreamCityDoors.h"
#include "DreamCityInteraction.h"
#include "DreamCityInteractionSubsystem.h"

bool UDreamCityInteractionSubsystem::IsDoor(const UDreamCityData& City, const int32 Item) const
{
	const FDreamCityInteractionItems& Items = City.Interaction.Items;
	return Items.Flags.IsValidIndex(Item) && (Items.Flags[Item] & DreamCity::Interaction::ItemFlags::Door) != 0;
}

const UDreamCityInteractionSubsystem::FCityDoors& UDreamCityInteractionSubsystem::DoorsOf(const UDreamCityData& City) const
{
	FCityDoors& Of = Doors.FindOrAdd(TObjectKey<UDreamCityData>(&City));
	if (Of.Revision == City.Revision)
	{
		return Of;
	}
	Of = FCityDoors();
	Of.Revision = City.Revision;
	// The points ways out are made from, and the ways out, by those points' identities.
	TMap<FDreamCityId, int32> Ways;
	for (int32 Index = 0; Index < City.Points.Num(); ++Index)
	{
		const FDreamCityPoint& Point = City.Points[Index];
		if (Point.HasTag(DreamCity::PointTags::Door) || Point.HasTag(DreamCity::PointTags::Entry))
		{
			Ways.Add(Point.Id, Index);
		}
	}
	TMap<FDreamCityId, int32> Connections;
	for (int32 Index = 0; Index < City.Connections.Num(); ++Index)
	{
		Connections.Add(City.Connections[Index].Source, Index);
	}
	const FDreamCityInteractionItems& Items = City.Interaction.Items;
	for (int32 Item = 0; Item < Items.Num(); ++Item)
	{
		if (!IsDoor(City, Item))
		{
			continue;
		}
		FDoorOf& Door = Of.ByItem.Add(Item);
		Door.Lot = Items.Owners[Item];
		// The way out it opens: of the doors and entries its piece links, the nearest -- a door's neighbour's may be near enough
		// to be linked too.
		const FVector At(Items.Locations[Item]);
		double Nearest = TNumericLimits<double>::Max();
		int32 Way = INDEX_NONE;
		const int32 First = Items.FirstLinks.IsValidIndex(Item) ? Items.FirstLinks[Item] : INDEX_NONE;
		for (int32 Link = First; First != INDEX_NONE && Link < First + Items.LinkCounts[Item] && Items.Links.IsValidIndex(Link); ++Link)
		{
			const int32* Found = Ways.Find(Items.Links[Link]);
			const double Distance = Found ? FVector::DistSquared(City.Points[*Found].Location, At) : 0.0;
			if (Found && Distance < Nearest)
			{
				Nearest = Distance;
				Way = *Found;
			}
		}
		if (Way == INDEX_NONE)
		{
			continue;
		}
		const FDreamCityPoint& Point = City.Points[Way];
		Door.DoorPoint = Point.Id;
		if (const int32* Connection = Connections.Find(Point.Id))
		{
			const FDreamCityConnection& Out = City.Connections[*Connection];
			Door.Connection = *Connection;
			Door.Lot = Out.Lot;
			Door.Kind = Out.Door;
			Of.ItemOfConnection.Add(*Connection, Item);
			continue;
		}
		// No way out made of it: what it opens into as its point says, else as its lot is for.
		using namespace DreamCity::PointTags;
		const int32 Lot = City.FindLot(Point.Lot.IsValid() ? Point.Lot : Door.Lot);
		const FName Use = City.Lots.IsValidIndex(Lot) ? City.Lots[Lot].Use : NAME_None;
		Door.Lot = City.Lots.IsValidIndex(Lot) ? City.Lots[Lot].Id : Door.Lot;
		Door.Kind = Point.HasTag(Shop) ? EDreamCityDoorKind::Shop : Point.HasTag(Home) ? EDreamCityDoorKind::Home
			: Use == DreamCity::Doors::ShopUse ? EDreamCityDoorKind::Shop : Use == DreamCity::Doors::HomeUse ? EDreamCityDoorKind::Home : EDreamCityDoorKind::Other;
	}
	return Of;
}

bool UDreamCityInteractionSubsystem::QueryDoor(const UDreamCityData& City, const int32 Item, FDreamCityDoorQuery& Out) const
{
	if (!IsDoor(City, Item))
	{
		return false;
	}
	Out.City = &City;
	Out.Item = Item;
	Out.Piece = City.Interaction.Items.Pieces[Item];
	if (const FDoorOf* Door = DoorsOf(City).ByItem.Find(Item))
	{
		Out.DoorPoint = Door->DoorPoint;
		Out.Lot = Door->Lot;
		Out.Connection = Door->Connection;
		Out.Kind = Door->Kind;
	}
	const UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this);
	Out.Hour = Agents ? Agents->GetHourOfDay() : 12.0;
	return true;
}

EDreamCityDoorAccess UDreamCityInteractionSubsystem::IsDoorLocked(const UDreamCityData& City, const int32 Item, const FDreamCitySpotUser& User, const EDreamCityDoorSide Side,
	EDreamCityDoorLayer* OutSaidBy) const
{
	check(IsInGameThread());
	const auto Said = [OutSaidBy](const EDreamCityDoorLayer Layer, const EDreamCityDoorAccess Access)
	{
		if (OutSaidBy)
		{
			*OutSaidBy = Layer;
		}
		return Access;
	};
	FDreamCityDoorQuery Query;
	if (!QueryDoor(City, Item, Query))
	{
		UE_LOG(LogDreamCityInteraction, Warning, TEXT("DCI1013: %s has no door at item %d to ask the lock of"), *City.City, Item);
		return Said(EDreamCityDoorLayer::Default, EDreamCityDoorAccess::Locked);
	}
	Query.User = User;
	Query.Side = Side;
	// What a game set for this door alone, over everything else.
	if (const FDreamCityPieceState* State = PieceStateOf(City, Query.Piece); State && State->DoorAccess != 0)
	{
		return Said(EDreamCityDoorLayer::Game, static_cast<EDreamCityDoorAccess>(State->DoorAccess - 1));
	}
	for (const EDreamCityDoorLayer Layer : { EDreamCityDoorLayer::Interior, EDreamCityDoorLayer::Shop })
	{
		const TSharedPtr<IDreamCityDoorRule>& Rule = DoorRules[Layer == EDreamCityDoorLayer::Interior ? 0 : 1];
		if (const TOptional<EDreamCityDoorAccess> Access = Rule ? Rule->Access(Query) : TOptional<EDreamCityDoorAccess>(); Access.IsSet())
		{
			return Said(Layer, Access.GetValue());
		}
	}
	return Said(EDreamCityDoorLayer::Default, DefaultDoorAccess(Query));
}

EDreamCityDoorAccess UDreamCityInteractionSubsystem::DefaultDoorAccess(const FDreamCityDoorQuery& Query) const
{
	// From inside, always out.
	if (Query.Side == EDreamCityDoorSide::Inside)
	{
		return EDreamCityDoorAccess::Open;
	}
	switch (Query.Kind)
	{
	case EDreamCityDoorKind::Shop:
		return Query.Hour >= ShopOpens && Query.Hour < ShopCloses ? EDreamCityDoorAccess::Open : EDreamCityDoorAccess::Locked;
	case EDreamCityDoorKind::Home:
		switch (Query.User.Kind)
		{
		case EDreamCitySpotUserKind::Person:
		{
			// Someone of a crowd who lives there, as their crowd says.
			const IDreamCityResidents* Residents = Cast<IDreamCityResidents>(Query.User.Object.Get());
			return Residents && Residents->LivesIn(Query.User.Number, Query.Lot) ? EDreamCityDoorAccess::Open : EDreamCityDoorAccess::Locked;
		}
		case EDreamCitySpotUserKind::Npc:
		case EDreamCitySpotUserKind::Cast:
			// A game's characters and a story's people go where the game has them.
			return EDreamCityDoorAccess::Open;
		default:
			// A player, or nobody in particular.
			return EDreamCityDoorAccess::Locked;
		}
	default:
		return EDreamCityDoorAccess::Open;
	}
}

void UDreamCityInteractionSubsystem::SetDoorRule(const EDreamCityDoorLayer Layer, TSharedPtr<IDreamCityDoorRule> Rule)
{
	check(IsInGameThread());
	if (!ensureMsgf(Layer == EDreamCityDoorLayer::Interior || Layer == EDreamCityDoorLayer::Shop, TEXT("only the Interior and Shop layers take a rule")))
	{
		return;
	}
	DoorRules[Layer == EDreamCityDoorLayer::Interior ? 0 : 1] = MoveTemp(Rule);
	DoorRulesChanged(nullptr);
}

bool UDreamCityInteractionSubsystem::SetDoorAccess(const UDreamCityData& City, const int32 Item, const TOptional<EDreamCityDoorAccess> Access, const FName Owner)
{
	check(IsInGameThread());
	if (!IsDoor(City, Item))
	{
		UE_LOG(LogDreamCityInteraction, Warning, TEXT("DCI1013: %s has no door at item %d to set the lock of"), *City.City, Item);
		return false;
	}
	const FDreamCityId Piece = City.Interaction.Items.Pieces[Item];
	FDreamCityPieceState State;
	const FDreamCityPieceState* Was = PieceStateOf(City, Piece);
	if (Was)
	{
		State = *Was;
	}
	State.DoorAccess = Access.IsSet() ? static_cast<uint8>(Access.GetValue()) + 1 : 0;
	if (Owner != NAME_None)
	{
		State.Restore = EDreamCityPieceRestore::Owner;
		State.Owner = Owner;
	}
	else if (!Was)
	{
		State.Restore = EDreamCityPieceRestore::Round;
	}
	SetPieceState(City, Piece, State);
	return true;
}

void UDreamCityInteractionSubsystem::TellDoorChanged(const UDreamCityData& City, const FDreamCityId& Piece, const FDreamCityPieceState& Was, const FDreamCityPieceState& Is)
{
	// Its lock set or let go, or it now open where it was shut or shut where it was open -- not as it swings between.
	if (Was.DoorAccess == Is.DoorAccess && (Was.DoorOpen != 0.0f) == (Is.DoorOpen != 0.0f))
	{
		return;
	}
	const int32 Items[] = { ItemOf(City, Piece) };
	if (Items[0] != INDEX_NONE)
	{
		OnDoorAccessChanged.Broadcast(&City, Items);
	}
}

void UDreamCityInteractionSubsystem::DoorRulesChanged(const UDreamCityData* City)
{
	OnDoorAccessChanged.Broadcast(City, TConstArrayView<int32>());
}

void UDreamCityInteractionSubsystem::DoorRulesChanged(const UDreamCityData& City, const TConstArrayView<int32> Connections)
{
	const FCityDoors& Of = DoorsOf(City);
	TArray<int32> Items;
	for (const int32 Connection : Connections)
	{
		if (const int32* Item = Of.ItemOfConnection.Find(Connection))
		{
			Items.AddUnique(*Item);
		}
	}
	if (!Items.IsEmpty())
	{
		OnDoorAccessChanged.Broadcast(&City, Items);
	}
}
