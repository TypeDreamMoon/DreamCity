// Copyright DreamMoon. All Rights Reserved.

// A world's cities' doors: what each lets through -- what a game set for that door, then the interiors' rule, then the shops',
// then the interaction's own, the first that says anything having its way -- and what is told as that changes.

#include "DreamCityAgentsSubsystem.h"
#include "DreamCityData.h"
#include "DreamCityDoors.h"
#include "DreamCityInteraction.h"
#include "DreamCityInteractionEvents.h"
#include "DreamCityInteractionSubsystem.h"

#include "DreamCityLot.h"
#include "DreamCityRegionState.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/World.h"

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
		Of.ItemOfPoint.Add(Point.Id, Item);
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

int32 UDreamCityInteractionSubsystem::DoorOfPoint(const UDreamCityData& City, const FDreamCityId& Point) const
{
	const int32* Item = DoorsOf(City).ItemOfPoint.Find(Point);
	return Item ? *Item : INDEX_NONE;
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
	// The region its lot is of, shut, or a blockade it is a piece of closed -- a station's gates: locked to the player, a
	// game's characters and the navigation, to the city's crowd too where the project keeps it out.
	if (IsShutByRegion(City, Query))
	{
		return Said(EDreamCityDoorLayer::Region, EDreamCityDoorAccess::Locked);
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

FName UDreamCityInteractionSubsystem::RegionOfLot(const UDreamCityData& City, const FDreamCityId& Lot) const
{
	if (!Lot.IsValid())
	{
		return NAME_None;
	}
	FLotRegions& Regions = LotRegions.FindOrAdd(TObjectKey<UDreamCityData>(&City));
	if (Regions.Lots != City.Lots.Num())
	{
		Regions.Lots = City.Lots.Num();
		Regions.Of.Reset();
		for (const FDreamCityLot& Each : City.Lots)
		{
			if (!Each.Region.IsNone())
			{
				Regions.Of.Add(Each.Id, Each.Region);
			}
		}
	}
	const FName* Region = Regions.Of.Find(Lot);
	return Region ? *Region : NAME_None;
}

bool UDreamCityInteractionSubsystem::IsShutByRegion(const UDreamCityData& City, const FDreamCityDoorQuery& Query) const
{
	const UWorld* World = GetWorld();
	if (!World || !DreamCity::Regions::StateOf(*World))
	{
		return false;
	}
	if (Query.User.Kind == EDreamCitySpotUserKind::Person && !GetDefault<UDreamCityRegionSettings>()->bBlockadesStopCrowd)
	{
		return false;
	}
	const FName Region = RegionOfLot(City, Query.Lot);
	return (!Region.IsNone() && !DreamCity::Regions::IsOpen(*World, Region)) || IsShutByBlockade(City, Query);
}

bool UDreamCityInteractionSubsystem::IsShutByBlockade(const UDreamCityData& City, const FDreamCityDoorQuery& Query) const
{
	const UWorld* World = GetWorld();
	if (!World || City.Blockades.IsEmpty() || !Query.Piece.IsValid())
	{
		return false;
	}
	FPieceBlockades& Lookup = PieceBlockades.FindOrAdd(TObjectKey<UDreamCityData>(&City));
	if (Lookup.Blockades != City.Blockades.Num())
	{
		Lookup.Blockades = City.Blockades.Num();
		Lookup.Of.Reset();
		for (const FDreamCityBlockade& Blockade : City.Blockades)
		{
			for (const FDreamCityId& Piece : Blockade.Pieces)
			{
				Lookup.Of.FindOrAdd(Piece).AddUnique(Blockade.Id);
			}
		}
	}
	const TArray<FDreamCityId>* Blockades = Lookup.Of.Find(Query.Piece);
	return Blockades && Blockades->ContainsByPredicate([World](const FDreamCityId& Blockade) { return DreamCity::Regions::IsBlockadeClosed(*World, Blockade); });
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
		// Who lives there as the city's life says, where it says.
		if (const TOptional<bool> Lives = HomeRule ? HomeRule->LivesIn(Query) : TOptional<bool>(); Lives.IsSet())
		{
			return Lives.GetValue() ? EDreamCityDoorAccess::Open : EDreamCityDoorAccess::Locked;
		}
		switch (Query.User.Kind)
		{
		case EDreamCitySpotUserKind::Person:
		{
			// Someone of a crowd who lives there, as their crowd says.
			const IDreamCityResidents* Residents = Cast<IDreamCityResidents>(Query.User.Object.Get());
			return Residents && Residents->LivesIn(Query.User.Number, Query.Lot) ? EDreamCityDoorAccess::Open : EDreamCityDoorAccess::Locked;
		}
		case EDreamCitySpotUserKind::Npc:
		case EDreamCitySpotUserKind::CastMember:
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

void UDreamCityInteractionSubsystem::SetHomeRule(TSharedPtr<IDreamCityHomeRule> Rule)
{
	check(IsInGameThread());
	HomeRule = MoveTemp(Rule);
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

bool UDreamCityInteractionSubsystem::SetGateOpen(const UDreamCityData& City, const int32 Item, const bool bOpen, const FName Owner)
{
	check(IsInGameThread());
	if (!IsDoor(City, Item))
	{
		UE_LOG(LogDreamCityInteraction, Warning, TEXT("DCI1013: %s has no door at item %d to open or shut as a gate"), *City.City, Item);
		return false;
	}
	const FDreamCitySpotUser By = FDreamCitySpotUser::OfCast(Owner);
	if (bOpen)
	{
		SetDoorAccess(City, Item, TOptional<EDreamCityDoorAccess>(), Owner);
		OpenDoor(City, Item, By, EDreamCityDoorSide::Outside, /*bForce*/ true);
		return true;
	}
	CloseDoor(City, Item, By);
	SetDoorAccess(City, Item, EDreamCityDoorAccess::Locked, Owner);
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

int32 UDreamCityInteractionSubsystem::DoorItemOf(const UDreamCityData& City, const int32 Connection) const
{
	const int32* Item = DoorsOf(City).ItemOfConnection.Find(Connection);
	return Item ? *Item : INDEX_NONE;
}

void UDreamCityInteractionSubsystem::DoorRulesChanged(const UDreamCityData& City, const TConstArrayView<int32> Connections)
{
	TArray<int32> Items;
	for (const int32 Connection : Connections)
	{
		if (const int32 Item = DoorItemOf(City, Connection); Item != INDEX_NONE)
		{
			Items.AddUnique(Item);
		}
	}
	if (!Items.IsEmpty())
	{
		OnDoorAccessChanged.Broadcast(&City, Items);
	}
}

const FDreamCityKitDoor* UDreamCityInteractionSubsystem::DoorBlockOf(const UDreamCityData& City, const int32 Item) const
{
	if (!IsDoor(City, Item) || !City.Interaction.Templates.IsValidIndex(City.Interaction.Items.Templates[Item]))
	{
		return nullptr;
	}
	const FDreamCityKitDoor& Door = City.Interaction.Templates[City.Interaction.Items.Templates[Item]].Interaction.Door;
	return Door.bSaid ? &Door : nullptr;
}

bool UDreamCityInteractionSubsystem::DoorWay(const UDreamCityData& City, const int32 Item, FDreamCityDoorWay& Out, const double Depth) const
{
	if (!DoorBlockOf(City, Item))
	{
		return false;
	}
	// Its two ways through, before it and behind it, the last two of its points (DreamCity::Interaction::TemplateOf).
	const FDreamCityInteractionData& Used = City.Interaction;
	TArray<FDreamCitySpot> Spots;
	DreamCity::Interaction::SpotsOf(Used, Item, Spots);
	Spots.RemoveAll([](const FDreamCitySpot& Spot) { return Spot.Kind != DreamCity::Interaction::Use || !Spot.Point || !Spot.Point->Tags.Contains(TEXT("door")); });
	if (Spots.Num() < 2)
	{
		return false;
	}
	const FVector Outside = Spots[Spots.Num() - 2].Transform.GetLocation();
	const FVector Inside = Spots.Last().Transform.GetLocation();
	const FVector In = (Inside - Outside).GetSafeNormal2D();
	if (In.IsNearlyZero())
	{
		return false;
	}
	Out.Outside = Outside;
	Out.Inside = Inside;
	Out.In = In;
	Out.Beyond = 0.5 * (Outside + Inside) + In * Depth;
	// As wide as its box is across the way in.
	const FBox& Box = Used.Templates[Used.Items.Templates[Item]].Box;
	const FTransform Transform = Used.Items.TransformOf(Item);
	const FVector Across = FVector::CrossProduct(FVector::UpVector, In);
	double Low = TNumericLimits<double>::Max();
	double High = TNumericLimits<double>::Lowest();
	for (int32 Corner = 0; Box.IsValid && Corner < 8; ++Corner)
	{
		const FVector Local((Corner & 1) ? Box.Max.X : Box.Min.X, (Corner & 2) ? Box.Max.Y : Box.Min.Y, (Corner & 4) ? Box.Max.Z : Box.Min.Z);
		const double Along = FVector::DotProduct(Transform.TransformPosition(Local), Across);
		Low = FMath::Min(Low, Along);
		High = FMath::Max(High, Along);
	}
	Out.Width = Box.IsValid ? High - Low : 0.0;
	return true;
}

bool UDreamCityInteractionSubsystem::DoorTransformAt(const UDreamCityData& City, const int32 Item, const float Open, FTransform& Out) const
{
	const FDreamCityKitDoor* Door = DoorBlockOf(City, Item);
	if (!Door)
	{
		return false;
	}
	const FDreamCityInteractionItems& Items = City.Interaction.Items;
	const FDreamCityInteractionTemplate& Template = City.Interaction.Templates[Items.Templates[Item]];
	const FTransform Drawn = Items.TransformOf(Item);
	if (Door->Kind == EDreamCityDoorOpening::Pass || Open == 0.0f)
	{
		Out = Drawn;
		return true;
	}
	// Its two ways through, in front of its face and behind it, in its template's frame: the way out of its face between them,
	// and the middle of its foot halfway.
	const FDreamCityKitPoint* Front = nullptr;
	const FDreamCityKitPoint* Behind = nullptr;
	for (const FDreamCityKitPoint& Point : Template.Interaction.Points)
	{
		if (Point.Kind == DreamCity::Interaction::Use && Point.Tags.Contains(TEXT("door")))
		{
			(Front ? Behind : Front) = &Point;
		}
	}
	if (!Front || !Behind)
	{
		return false;
	}
	const FVector OutOfFace = (Front->At - Behind->At).GetSafeNormal();
	const FVector Middle = 0.5 * (Front->At + Behind->At);
	// Its slot's up, as the piece stands up in the world, and along its face from its start: up crossed with out of its face.
	const FVector Up = Drawn.InverseTransformVector(FVector::UpVector).GetSafeNormal();
	const FVector Along = FVector::CrossProduct(Up, OutOfFace).GetSafeNormal();
	if (OutOfFace.IsNearlyZero() || Along.IsNearlyZero())
	{
		return false;
	}
	const double HalfWidth = FMath::Abs(FVector::DotProduct(Template.Box.GetExtent(), Along.GetAbs()));
	const FVector Hinge = Drawn.TransformPosition(Middle + Along * (Door->bHingeAtEnd ? HalfWidth : -HalfWidth));
	const FVector Free = Drawn.TransformPosition(Middle + Along * (Door->bHingeAtEnd ? -HalfWidth : HalfWidth));
	if (Door->Kind == EDreamCityDoorOpening::Slide)
	{
		// Slid towards its start, as wide as it is.
		const FVector Start = Drawn.TransformPosition(Middle - Along * HalfWidth);
		const FVector End = Drawn.TransformPosition(Middle + Along * HalfWidth);
		Out = Drawn * FTransform((Start - End) * FMath::Abs(Open));
		return true;
	}
	// Swung on its hinge, up through it: the way that takes its free edge out of its face, for Open above 0.
	const FVector Edge = (Free - Hinge).GetSafeNormal2D();
	const FVector Out2D = Drawn.TransformVector(OutOfFace).GetSafeNormal2D();
	const double OutWay = FVector::DotProduct(FVector::CrossProduct(FVector::UpVector, Edge), Out2D) >= 0.0 ? 1.0 : -1.0;
	const FQuat Turn(FVector::UpVector, FMath::DegreesToRadians(Door->Angle * Open * OutWay));
	Out = Drawn * FTransform(-Hinge) * FTransform(Turn) * FTransform(Hinge);
	return true;
}

bool UDreamCityInteractionSubsystem::IsDoorBlocked(const UDreamCityData& City, const int32 Item, const FTransform& Where, const AActor* By) const
{
	const UWorld* World = GetWorld();
	const FDreamCityInteractionItems& Items = City.Interaction.Items;
	if (!World || !Items.Templates.IsValidIndex(Item) || !City.Interaction.Templates.IsValidIndex(Items.Templates[Item]))
	{
		return false;
	}
	// Its box where it would be, a little thinner than it is, against whoever stands there.
	const FBox Box = City.Interaction.Templates[Items.Templates[Item]].Box;
	const FVector Extent = (Box.GetExtent() * Where.GetScale3D().GetAbs()).ComponentMax(FVector(1.0)) * 0.95;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(DreamCityDoorBlocked), /*bTraceComplex*/ false);
	if (By)
	{
		Params.AddIgnoredActor(By);
	}
	return World->OverlapAnyTestByObjectType(Where.TransformPosition(Box.GetCenter()), Where.GetRotation(), FCollisionObjectQueryParams(ECC_Pawn),
		FCollisionShape::MakeBox(Extent), Params);
}

float UDreamCityInteractionSubsystem::DoorOpenOf(const UDreamCityData& City, const int32 Item) const
{
	const FDreamCityPieceState* State = City.Interaction.Items.Pieces.IsValidIndex(Item) ? PieceStateOf(City, City.Interaction.Items.Pieces[Item]) : nullptr;
	return State ? State->DoorOpen : 0.0f;
}

EDreamCityDoorSide UDreamCityInteractionSubsystem::DoorSideOf(const UDreamCityData& City, const int32 Item, const int32 Point) const
{
	if (!IsDoor(City, Item))
	{
		return EDreamCityDoorSide::Outside;
	}
	TArray<FDreamCitySpot> Spots;
	DreamCity::Interaction::SpotsOf(City.Interaction, Item, Spots);
	const int32 Front = Spots.IndexOfByPredicate([](const FDreamCitySpot& Spot) { return Spot.Point && Spot.Point->Tags.Contains(TEXT("door")); });
	return Front == INDEX_NONE || Point == Front ? EDreamCityDoorSide::Outside : EDreamCityDoorSide::Inside;
}

bool UDreamCityInteractionSubsystem::IsDoorMoving(const UDreamCityData& City, const int32 Item) const
{
	return MovingDoors.ContainsByPredicate([&City, Item](const FMovingDoor& Each) { return Each.City.Get() == &City && Each.Item == Item; });
}

bool UDreamCityInteractionSubsystem::OpenDoor(const UDreamCityData& City, const int32 Item, const FDreamCitySpotUser& User, const EDreamCityDoorSide Side, const bool bForce,
	AActor* By)
{
	check(IsInGameThread());
	FDreamCityDoorQuery Query;
	const FDreamCityKitDoor* Door = DoorBlockOf(City, Item);
	if (!Door || !QueryDoor(City, Item, Query))
	{
		UE_LOG(LogDreamCityInteraction, Warning, TEXT("DCI1013: %s has no door at item %d to open"), *City.City, Item);
		return false;
	}
	// The side whoever opens it stands on, where it is given who: theirs, whichever way through they meant -- a player before
	// it reaching through to the one behind it is still before it. In its doorway, as they say.
	EDreamCityDoorSide From = Side;
	FDreamCityDoorWay Way;
	if (By && DoorWay(City, Item, Way))
	{
		const double Past = FVector::DotProduct(By->GetActorLocation() - 0.5 * (Way.Outside + Way.Inside), Way.In);
		From = Past > 10.0 ? EDreamCityDoorSide::Inside : Past < -10.0 ? EDreamCityDoorSide::Outside : Side;
	}
	if (!bForce)
	{
		EDreamCityDoorLayer SaidBy = EDreamCityDoorLayer::Default;
		const EDreamCityDoorAccess Access = IsDoorLocked(City, Item, User, From, &SaidBy);
		if (Access != EDreamCityDoorAccess::Open)
		{
			TellDoor(DreamCity::Tags::DoorRefused, Query, User, From, false, Access, SaidBy, By);
			return false;
		}
	}
	TellDoor(DreamCity::Tags::DoorOpened, Query, User, From, bForce, EDreamCityDoorAccess::Open, EDreamCityDoorLayer::Default, By);
	// A curtain is gone through, not moved.
	if (Door->Kind == EDreamCityDoorOpening::Pass)
	{
		return true;
	}
	// Away from whoever opens it, or as it swings; a sliding door slides.
	const float To = Door->Kind == EDreamCityDoorOpening::Slide || Door->Swing == EDreamCityDoorSwing::Out ? 1.0f
		: Door->Swing == EDreamCityDoorSwing::In ? -1.0f : From == EDreamCityDoorSide::Outside ? -1.0f : 1.0f;
	const TPair<TObjectKey<UDreamCityData>, FDreamCityId> Key(TObjectKey<UDreamCityData>(&City), Query.Piece);
	const FMovingDoor* Moving = MovingDoors.FindByPredicate([&City, Item](const FMovingDoor& Each) { return Each.City.Get() == &City && Each.Item == Item; });
	if (Moving ? Moving->To == To : DoorOpenOf(City, Item) == To)
	{
		// Open that way already, or opening so: it stands open its full time again from now.
		if (ShutsAt.Contains(Key))
		{
			ShutsAt[Key] = (GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0) + Door->Close;
		}
		return true;
	}
	ShutsAt.Remove(Key);
	MoveDoor(City, Item, To, User, By);
	return true;
}

bool UDreamCityInteractionSubsystem::CloseDoor(const UDreamCityData& City, const int32 Item, const FDreamCitySpotUser& User, AActor* By)
{
	check(IsInGameThread());
	FDreamCityDoorQuery Query;
	const FDreamCityKitDoor* Door = DoorBlockOf(City, Item);
	if (!Door || !QueryDoor(City, Item, Query))
	{
		UE_LOG(LogDreamCityInteraction, Warning, TEXT("DCI1013: %s has no door at item %d to shut"), *City.City, Item);
		return false;
	}
	if (Door->Kind == EDreamCityDoorOpening::Pass)
	{
		TellDoor(DreamCity::Tags::DoorClosed, Query, User, EDreamCityDoorSide::Outside, false, EDreamCityDoorAccess::Open, EDreamCityDoorLayer::Default, By);
		return true;
	}
	const FMovingDoor* Moving = MovingDoors.FindByPredicate([&City, Item](const FMovingDoor& Each) { return Each.City.Get() == &City && Each.Item == Item; });
	if (Moving ? Moving->To == 0.0f : DoorOpenOf(City, Item) == 0.0f)
	{
		return false;
	}
	ShutsAt.Remove(TPair<TObjectKey<UDreamCityData>, FDreamCityId>(TObjectKey<UDreamCityData>(&City), Query.Piece));
	MoveDoor(City, Item, 0.0f, User, By);
	return true;
}

void UDreamCityInteractionSubsystem::MoveDoor(const UDreamCityData& City, const int32 Item, const float To, const FDreamCitySpotUser& By, AActor* ByActor)
{
	const FDreamCityId Piece = City.Interaction.Items.Pieces[Item];
	const float From = DoorOpenOf(City, Item);
	// Drawn apart from its cell from where it stands, its state said so; kept until a new round, where nothing else says when.
	FDreamCityPieceState State;
	const FDreamCityPieceState* Was = PieceStateOf(City, Piece);
	if (Was)
	{
		State = *Was;
	}
	FTransform At;
	if (!DoorTransformAt(City, Item, From, At))
	{
		return;
	}
	if (!Was)
	{
		State.Restore = EDreamCityPieceRestore::Round;
	}
	State.Where = EDreamCityPieceWhere::Moved;
	State.Transform = At;
	State.DoorOpen = From;
	SetPieceState(City, Piece, State);
	MovingDoors.RemoveAll([&City, Item](const FMovingDoor& Each) { return Each.City.Get() == &City && Each.Item == Item; });
	const UWorld* World = GetWorld();
	if (MovingDoors.Num() >= MaxMovingDoors)
	{
		const double Now = World ? World->GetTimeSeconds() : 0.0;
		if (Now - SaidDoorsFull >= 10.0)
		{
			SaidDoorsFull = Now;
			UE_LOG(LogDreamCityInteraction, Display, TEXT("DCI1014: %d doors swing or slide at once, as many as may: %s's put where it goes at once"), MaxMovingDoors, *City.City);
		}
		DoorMoved(City, Item, To);
		return;
	}
	FMovingDoor& Moving = MovingDoors.AddDefaulted_GetRef();
	Moving.City = &City;
	Moving.Item = Item;
	Moving.Piece = Piece;
	Moving.From = From;
	Moving.To = To;
	Moving.By = By;
	Moving.ByActor = ByActor;
}

void UDreamCityInteractionSubsystem::DrawDoorAt(const UDreamCityData& City, const FDreamCityId& Piece, const FTransform& Where, const float Open)
{
	const FPieceKey Key(TObjectKey<UDreamCityData>(&City), Piece);
	if (FCityPieces* Of = Pieces.Find(Key.Key))
	{
		if (FDreamCityPieceState* State = Of->States.FindToLearn(Piece))
		{
			State->Transform = Where;
			State->DoorOpen = Open;
		}
	}
	const FString* GroupKey = MovedAt.Find(Key);
	FMovedGroup* Group = GroupKey ? MovedGroups.Find(*GroupKey) : nullptr;
	UInstancedStaticMeshComponent* Component = Group ? Group->Component.Get() : nullptr;
	const int32 Instance = Group ? Group->Pieces.IndexOfByKey(Key) : INDEX_NONE;
	if (Component && Instance != INDEX_NONE)
	{
		Component->UpdateInstanceTransform(Instance, Where, /*bWorldSpace*/ true, /*bMarkRenderStateDirty*/ true, /*bTeleport*/ true);
	}
}

void UDreamCityInteractionSubsystem::DoorMoved(const UDreamCityData& City, const int32 Item, const float Open)
{
	const FDreamCityId Piece = City.Interaction.Items.Pieces[Item];
	const FDreamCityPieceState* Was = PieceStateOf(City, Piece);
	FDreamCityPieceState State;
	if (Was)
	{
		State = *Was;
	}
	FDreamCityDoorQuery Query;
	QueryDoor(City, Item, Query);
	const TPair<TObjectKey<UDreamCityData>, FDreamCityId> Key(TObjectKey<UDreamCityData>(&City), Piece);
	if (Open == 0.0f)
	{
		// Shut: drawn by its cell again, its state let go of where nothing else of it is kept.
		State.Where = EDreamCityPieceWhere::There;
		State.DoorOpen = 0.0f;
		SetPieceState(City, Piece, State);
		ShutsAt.Remove(Key);
		TellDoor(DreamCity::Tags::DoorClosed, Query, FDreamCitySpotUser(), EDreamCityDoorSide::Outside, false, EDreamCityDoorAccess::Open, EDreamCityDoorLayer::Default, nullptr);
		return;
	}
	FTransform At;
	DoorTransformAt(City, Item, Open, At);
	const bool bWasOpen = Was && Was->DoorOpen != 0.0f;
	State.Where = EDreamCityPieceWhere::Moved;
	State.Transform = At;
	State.DoorOpen = Open;
	SetPieceState(City, Piece, State);
	// Open now: told, where its state was said open as it swung -- a door put open at once is told by how it stands.
	if (bWasOpen)
	{
		const int32 Items[] = { Item };
		OnDoorAccessChanged.Broadcast(&City, Items);
	}
	// Shut of itself in time -- not one broken open, left so until it is put back.
	const FDreamCityKitDoor* Door = DoorBlockOf(City, Item);
	if (Door && Door->Close > 0.0 && !(State.Off & DreamCity::Interaction::PieceOff::Broken))
	{
		ShutsAt.Add(Key, (GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0) + Door->Close);
	}
}

void UDreamCityInteractionSubsystem::TendDoors(const float DeltaTime)
{
	const UWorld* World = GetWorld();
	const double Now = World ? World->GetTimeSeconds() : 0.0;
	for (int32 Index = MovingDoors.Num() - 1; Index >= 0; --Index)
	{
		FMovingDoor& Moving = MovingDoors[Index];
		const UDreamCityData* City = Moving.City.Get();
		const FDreamCityPieceState* State = City ? PieceStateOf(*City, Moving.Piece) : nullptr;
		const FDreamCityKitDoor* Door = City ? DoorBlockOf(*City, Moving.Item) : nullptr;
		// Put back meanwhile -- a new round, its owner -- or its city gone: moving no more.
		if (!State || !Door || State->Where != EDreamCityPieceWhere::Moved)
		{
			MovingDoors.RemoveAt(Index);
			continue;
		}
		if (Now < Moving.WaitUntil)
		{
			continue;
		}
		const double Done = FMath::Min(Moving.Done + DeltaTime / FMath::Max(Door->Time, 0.01), 1.0);
		const float Open = FMath::Lerp(Moving.From, Moving.To, float(Done));
		FTransform At;
		if (!DoorTransformAt(*City, Moving.Item, Open, At))
		{
			MovingDoors.RemoveAt(Index);
			continue;
		}
		// Someone in its way: it stops, and tries again a little later.
		if (IsDoorBlocked(*City, Moving.Item, At, Moving.ByActor.Get()))
		{
			Moving.WaitUntil = Now + DoorWaits;
			continue;
		}
		Moving.Done = Done;
		if (Done < 1.0)
		{
			DrawDoorAt(*City, Moving.Piece, At, Open);
			continue;
		}
		const FMovingDoor Arrived = Moving;
		MovingDoors.RemoveAt(Index);
		DoorMoved(*City, Arrived.Item, Arrived.To);
	}
	// Those open long enough shut of themselves, nobody left to hold them.
	TArray<TPair<TObjectKey<UDreamCityData>, FDreamCityId>> Due;
	for (const TPair<TPair<TObjectKey<UDreamCityData>, FDreamCityId>, double>& Each : ShutsAt)
	{
		if (Each.Value <= Now)
		{
			Due.Add(Each.Key);
		}
	}
	for (const TPair<TObjectKey<UDreamCityData>, FDreamCityId>& Key : Due)
	{
		ShutsAt.Remove(Key);
		const FCityPieces* Of = Pieces.Find(Key.Key);
		const UDreamCityData* City = Of ? Of->City.Get() : nullptr;
		const int32 Item = City ? ItemOf(*City, Key.Value) : INDEX_NONE;
		if (City && Item != INDEX_NONE && DoorOpenOf(*City, Item) != 0.0f && !IsDoorMoving(*City, Item))
		{
			MoveDoor(*City, Item, 0.0f, FDreamCitySpotUser(), nullptr);
		}
	}
}

void UDreamCityInteractionSubsystem::TellDoor(const FGameplayTag& Tag, const FDreamCityDoorQuery& Query, const FDreamCitySpotUser& User, const EDreamCityDoorSide Side,
	const bool bForced, const EDreamCityDoorAccess Access, const EDreamCityDoorLayer SaidBy, AActor* By)
{
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this);
	if (!Agents || !Query.City)
	{
		return;
	}
	FDreamCityDoorEvent Payload;
	Payload.City = Query.City;
	Payload.Piece = Query.Piece;
	Payload.Item = Query.Item;
	Payload.DoorPoint = Query.DoorPoint;
	Payload.Connection = Query.Connection;
	Payload.Lot = Query.Lot;
	Payload.Kind = Query.Kind;
	Payload.User = User;
	Payload.Side = Side;
	Payload.bForced = bForced;
	Payload.Access = Access;
	Payload.SaidBy = SaidBy;
	FDreamCityAgentEvent Event;
	Event.Tag = Tag;
	Event.Location = Query.City->Interaction.Items.TransformOf(Query.Item).GetLocation();
	Event.Actor = By;
	Event.Payload = FInstancedStruct::Make(Payload);
	Agents->Tell(MoveTemp(Event));
}
