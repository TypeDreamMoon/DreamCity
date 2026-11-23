// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityInteriorComponent.h"

#include "Components/PointLightComponent.h"
#include "DreamCityActor.h"
#include "DreamCityAgentEvents.h"
#include "DreamCityAgents.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityBuildings.h"
#include "DreamCityData.h"
#include "DreamCityFurnishing.h"
#include "DreamCityGrammarVM.h"
#include "DreamCityInteractionEvents.h"
#include "DreamCityInteractionSubsystem.h"
#include "DreamCityInteriorsSubsystem.h"
#include "DreamCityLife.h"
#include "DreamCityLog.h"
#include "DreamCityNight.h"
#include "DreamCityPolygon.h"
#include "DreamCityRoomDrawing.h"
#include "DreamCityRoomEvents.h"
#include "DreamCityRooms.h"
#include "DreamCityShopsSubsystem.h"
#include "DreamCitySpotComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "MaterialShared.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "StructUtils/InstancedStruct.h"
#include "Tasks/Task.h"

namespace DreamCity::Tags
{
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(RoomShown, "DreamCity.Event.Room.Shown", "A shop's room near the player drawn, furnished and its shop's front shown through.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(RoomGone, "DreamCity.Event.Room.Gone", "A shop's room near the player let go.");
}

namespace DreamCity::Interiors
{
	FName OwnerOf(const FDreamCityId& Room)
	{
		return FName(*(TEXT("Room.") + Room.ToString()));
	}
}

namespace DreamCityInteriorComponentPrivate
{
	/** What a room keeps out of someone's way, over its floor: from just over it, a rug's height, to a door's. */
	constexpr double BlockingLow = 2.0;
	constexpr double BlockingHigh = 210.0;

	/** How far from a front wall of its room a piece of its shop's front may stand and still be one of it, cm: the facade's depth
	 *  and the room's 2 cm in from it. */
	constexpr double OnFront = 100.0;

	/** How far below its floor a player's pawn may stand and still be in a room, cm: its middle is some 90 cm over its feet. */
	constexpr double InBelow = 50.0;

	/** The hour a city's clock is at where its world has none. */
	constexpr double NoonHour = 12.0;

	/** Whether a material slot of a shop's front is its glass: its slot or its material called so, or a translucent one. */
	bool IsGlass(const FName SlotName, const UMaterialInterface* Material)
	{
		if (SlotName.ToString().Contains(TEXT("glass"), ESearchCase::IgnoreCase))
		{
			return true;
		}
		if (Material && (Material->GetName().Contains(TEXT("glass"), ESearchCase::IgnoreCase) || IsTranslucentBlendMode(Material->GetBlendMode())))
		{
			return true;
		}
		return false;
	}

	/** The outline of Points seen from above, convex and counter-clockwise. */
	TArray<FVector2D> HullOf(TArray<FVector2D> Points)
	{
		Points.Sort([](const FVector2D& A, const FVector2D& B) { return A.X < B.X || (A.X == B.X && A.Y < B.Y); });
		TArray<FVector2D> Hull;
		const auto Turn = [](const FVector2D& O, const FVector2D& A, const FVector2D& B) { return FVector2D::CrossProduct(A - O, B - O); };
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			const int32 Start = Hull.Num();
			for (int32 Index = 0; Index < Points.Num(); ++Index)
			{
				const FVector2D& Point = Points[Pass == 0 ? Index : Points.Num() - 1 - Index];
				while (Hull.Num() >= Start + 2 && Turn(Hull[Hull.Num() - 2], Hull.Last(), Point) <= 1e-6)
				{
					Hull.Pop();
				}
				Hull.Add(Point);
			}
			Hull.Pop();
		}
		return Hull;
	}

	UMaterialInterface* LoadMaterial(const FString& Path)
	{
		if (Path.IsEmpty())
		{
			return nullptr;
		}
		const FString Object = Path.Contains(TEXT(".")) ? Path : Path + TEXT(".") + FPackageName::GetShortName(Path);
		return LoadObject<UMaterialInterface>(nullptr, *Object, nullptr, LOAD_NoWarn | LOAD_Quiet);
	}

	/** Whether Point stands before one of Room's front walls -- its outline Outline's edges -- within OnFront of it and between
	 *  its ends. */
	bool BeforeFront(const FDreamCityRoom& Room, const TConstArrayView<FVector2D> Outline, const FVector2D& Point)
	{
		const int32 Count = Outline.Num();
		for (int32 Wall = 0; Wall < Count; ++Wall)
		{
			if (!Room.Walls.IsValidIndex(Wall) || Room.Walls[Wall] != EDreamCityRoomWall::Front)
			{
				continue;
			}
			const FVector2D Start = Outline[Wall];
			const FVector2D End = Outline[(Wall + 1) % Count];
			const double Length = FVector2D::Distance(Start, End);
			if (Length <= 1.0)
			{
				continue;
			}
			const FVector2D Way = (End - Start) / Length;
			const double Along = FVector2D::DotProduct(Point - Start, Way);
			const double Out = FVector2D::CrossProduct(Way, Point - Start);
			// Out of the room is to the right of a counter-clockwise outline's edge.
			if (Along >= -1.0 && Along <= Length + 1.0 && FMath::Abs(Out) <= OnFront)
			{
				return true;
			}
		}
		return false;
	}
}

UDreamCityInteriorComponent::UDreamCityInteriorComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
}

void UDreamCityInteriorComponent::SetViewPoints(TArray<FVector> Points)
{
	ViewPoints = MoveTemp(Points);
}

void UDreamCityInteriorComponent::ClearViewPoints()
{
	ViewPoints.Reset();
}

void UDreamCityInteriorComponent::SetPlayerPoints(TArray<FVector> Points)
{
	PlayerPoints = MoveTemp(Points);
}

void UDreamCityInteriorComponent::ClearPlayerPoints()
{
	PlayerPoints.Reset();
}

bool UDreamCityInteriorComponent::Prepare()
{
	if (Prepared == City)
	{
		return City != nullptr;
	}
	Prepared = City;
	LotOf.Reset();
	Furnishable.Reset();
	Outlines.Reset();
	DoorAt.Reset();
	ByConnection.Reset();
	SlotOfMesh.Reset();
	BackDoors.Reset();
	if (!City)
	{
		return false;
	}
	TMap<FDreamCityId, int32> Lots;
	for (int32 Index = 0; Index < City->Lots.Num(); ++Index)
	{
		Lots.Add(City->Lots[Index].Id, Index);
	}
	TSet<FString> Kits;
	int32 Unfurnished = 0;
	for (int32 Index = 0; Index < City->Rooms.Num(); ++Index)
	{
		const FDreamCityRoom& Room = City->Rooms[Index];
		const int32* Lot = Lots.Find(Room.Shop.Lot);
		LotOf.Add(Lot ? *Lot : INDEX_NONE);
		const FDreamCityGrammarIR* Furnisher = Room.Grammar.IsNone() ? nullptr : City->Expansion.FindGrammar(Room.Grammar);
		Furnishable.Add(Furnisher != nullptr && Lot != nullptr);
		Unfurnished += Furnishable.Last() ? 0 : 1;
		const int32 Main = Room.Doors.IsEmpty() ? INDEX_NONE : Room.Doors[0];
		Outlines.Add(Room.Outline());
		DoorAt.Add(City->Connections.IsValidIndex(Main) ? City->Connections[Main].From : FVector(DreamCity::Polygon::Centroid(Outlines.Last()), Room.Base));
		for (const int32 Door : Room.Doors)
		{
			ByConnection.Add(Door, Index);
		}
		// Its shop's other doors, behind it: into none of it, but the empty building round it.
		if (const FDreamCityShop* Shop = DreamCity::Life::FindShop(*City, Room.Shop))
		{
			for (const int32 Door : Shop->Doors)
			{
				if (!Room.Doors.Contains(Door))
				{
					BackDoors.Add(Door, Room.Shop);
				}
			}
		}
		if (Furnisher)
		{
			Kits.Add(Furnisher->Kit);
		}
	}
	if (Unfurnished > 0)
	{
		// Said once a city: a room no grammar of the city's furnishes -- none named, or the one named not with the asset -- stays empty.
		UE_LOG(LogDreamCity, Log, TEXT("%s: %d of its %d rooms have no room grammar of the city's to furnish them by, and are left empty"), *City->City, Unfurnished,
			City->Rooms.Num());
	}
	for (const FString& Name : Kits)
	{
		if (const FDreamCityKit* Kit = City->Expansion.FindKit(Name))
		{
			for (int32 Slot = 0; Slot < Kit->Slots.Num(); ++Slot)
			{
				if (!Kit->Slots[Slot].Mesh.IsEmpty() && !Kit->Slots[Slot].Interaction.Points.IsEmpty())
				{
					SlotOfMesh.Add(Kit->Slots[Slot].Mesh, Slot);
				}
			}
		}
	}
	return true;
}

void UDreamCityInteriorComponent::Start()
{
	if (bStarted || !Prepare())
	{
		return;
	}
	bStarted = true;
	StartPreload();
	if (UDreamCityInteriorsSubsystem* Interiors = UDreamCityInteriorsSubsystem::Get(this))
	{
		Interiors->Add(*this);
	}
	if (UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this))
	{
		Hearing = Agents->OnAgentEvent.AddUObject(this, &UDreamCityInteriorComponent::OnAgentEvent);
	}
	// A save keeps what the world's interaction changed for rooms drawn then, which are not now.
	if (UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this))
	{
		for (const FDreamCityRoom& Room : City->Rooms)
		{
			Interaction->RestoreOwned(DreamCity::Interiors::OwnerOf(Room.Id));
		}
	}
}

void UDreamCityInteriorComponent::StartPreload()
{
	// Every mesh and material of the kits its rooms' grammars are written against, what those grammars name by path, and the
	// clear glass -- those there: a missing one is not asked for, so loading says nothing of it.
	Preloading.Reset();
	const auto Add = [this](const FString& Path)
	{
		if (!Path.StartsWith(TEXT("/")))
		{
			return;
		}
		const FString Object = DreamCity::MeshObjectPath(Path);
		if (FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(Object)))
		{
			Preloading.AddUnique(FSoftObjectPath(Object));
		}
	};
	TSet<FName> Grammars;
	for (int32 Room = 0; Room < City->Rooms.Num(); ++Room)
	{
		if (Furnishable[Room])
		{
			Grammars.Add(City->Rooms[Room].Grammar);
		}
	}
	TSet<FString> Kits;
	for (const FName Name : Grammars)
	{
		const FDreamCityGrammarIR* Grammar = City->Expansion.FindGrammar(Name);
		if (!Grammar)
		{
			continue;
		}
		Kits.Add(Grammar->Kit);
		for (const FDreamCityGrammarRule& Rule : Grammar->Rules)
		{
			if (Rule.Tail == EDreamCityRuleTail::Terminal)
			{
				Add(Rule.Terminal.Asset);
				Add(Rule.Terminal.Material.ToString());
			}
		}
	}
	for (const FString& Name : Kits)
	{
		const FDreamCityKit* Kit = City->Expansion.FindKit(Name);
		if (!Kit)
		{
			continue;
		}
		for (const FDreamCityKitSlot& Slot : Kit->Slots)
		{
			Add(Slot.Mesh);
			for (const FString& Material : Slot.Materials)
			{
				Add(Material);
			}
		}
		for (const FDreamCityKitPalette& Palette : Kit->Palettes)
		{
			for (const FString& Material : Palette.Materials)
			{
				Add(Material);
			}
		}
	}
	Add(DreamCity::Interiors::ShopGlassMaterial);
	if (!Preloading.IsEmpty() && UAssetManager::IsInitialized())
	{
		Preload = UAssetManager::GetStreamableManager().RequestAsyncLoad(Preloading);
	}
}

bool UDreamCityInteriorComponent::IsPreloaded() const
{
	return !Preload.IsValid() || Preload->HasLoadCompleted();
}

void UDreamCityInteriorComponent::WaitForPreload()
{
	if (Preload.IsValid())
	{
		Preload->WaitUntilComplete();
	}
}

void UDreamCityInteriorComponent::CountCold(const FString& Path)
{
	if (Path.StartsWith(TEXT("/")) && !FSoftObjectPath(DreamCity::MeshObjectPath(Path)).ResolveObject())
	{
		++ColdLoads;
	}
}

void UDreamCityInteriorComponent::BeginPlay()
{
	Super::BeginPlay();
	Start();
}

void UDreamCityInteriorComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ReleaseAll();
	Super::EndPlay(EndPlayReason);
}

void UDreamCityInteriorComponent::OnUnregister()
{
	ReleaseAll();
	if (bStarted)
	{
		if (UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this))
		{
			Agents->OnAgentEvent.Remove(Hearing);
		}
		if (UDreamCityInteriorsSubsystem* Interiors = UDreamCityInteriorsSubsystem::Get(this))
		{
			Interiors->Remove(*this);
		}
		bStarted = false;
	}
	// What it asked for let go of: kept in memory by nothing else of its, unloaded as the engine collects.
	if (Preload.IsValid())
	{
		Preload->ReleaseHandle();
		Preload.Reset();
	}
	Super::OnUnregister();
}

TArray<FVector> UDreamCityInteriorComponent::Viewers() const
{
	if (ViewPoints.IsSet())
	{
		return ViewPoints.GetValue();
	}
	TArray<FVector> Out;
	if (UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this))
	{
		for (const FDreamCityViewer& Viewer : Agents->GetViewers())
		{
			Out.Add(Viewer.Location);
		}
	}
	return Out;
}

double UDreamCityInteriorComponent::DistanceTo(const int32 Room, const TConstArrayView<FVector> From) const
{
	double Nearest = TNumericLimits<double>::Max();
	for (const FVector& Point : From)
	{
		Nearest = FMath::Min(Nearest, FVector::Dist2D(Point, DoorAt[Room]));
	}
	return Nearest;
}

int32 UDreamCityInteriorComponent::RoomOfConnection(const int32 Connection) const
{
	const int32* Found = ByConnection.Find(Connection);
	return Found ? *Found : INDEX_NONE;
}

EDreamCityRoomStage UDreamCityInteriorComponent::StageOf(const int32 Room) const
{
	const FRoomAt* At = Rooms.Find(Room);
	return At ? At->Stage : EDreamCityRoomStage::None;
}

TArray<int32> UDreamCityInteriorComponent::RoomsAt(const EDreamCityRoomStage Stage) const
{
	TArray<int32> Out;
	for (const TPair<int32, FRoomAt>& Each : Rooms)
	{
		if (Each.Value.Stage == Stage)
		{
			Out.Add(Each.Key);
		}
	}
	Out.Sort();
	return Out;
}

const UDreamCityRoomDrawing* UDreamCityInteriorComponent::DrawingOf(const int32 Room) const
{
	const FRoomAt* At = Rooms.Find(Room);
	return At ? At->Drawing.Get() : nullptr;
}

const UPointLightComponent* UDreamCityInteriorComponent::LightOf(const int32 Room) const
{
	const FRoomAt* At = Rooms.Find(Room);
	return At ? At->Light.Get() : nullptr;
}

TArray<const UDreamCitySpotComponent*> UDreamCityInteriorComponent::SpotsOf(const int32 Room) const
{
	TArray<const UDreamCitySpotComponent*> Out;
	if (const FRoomAt* At = Rooms.Find(Room))
	{
		for (const TWeakObjectPtr<UDreamCitySpotComponent>& Spot : At->Spots)
		{
			if (const UDreamCitySpotComponent* Each = Spot.Get())
			{
				Out.Add(Each);
			}
		}
	}
	return Out;
}

TArray<FDreamCityId> UDreamCityInteriorComponent::GlassOf(const int32 Room) const
{
	const FRoomAt* At = Rooms.Find(Room);
	return At ? At->Glass : TArray<FDreamCityId>();
}

TOptional<EDreamCityDoorAccess> UDreamCityInteriorComponent::AccessOf(const FDreamCityDoorQuery& Query) const
{
	if (!City || Query.City != City)
	{
		return {};
	}
	const FRoomAt* At = Rooms.Find(RoomOfConnection(Query.Connection));
	if (At && At->Stage != EDreamCityRoomStage::None && At->Stage != EDreamCityRoomStage::Shown)
	{
		return EDreamCityDoorAccess::NotReady;
	}
	// A door of its shop's behind a room lets nobody in, open or shut; from inside, whoever is there out.
	if (const FDreamCityShopId* Shop = Query.Side == EDreamCityDoorSide::Outside ? BackDoors.Find(Query.Connection) : nullptr)
	{
		// Its staff at work come and go by it: what lets them in is their shop's layer's to say.
		const UDreamCityShopsSubsystem* Shops = UDreamCityShopsSubsystem::Get(this);
		if (Shops && Shops->IsOnShift(*City, *Shop, Query.User, Query.Hour))
		{
			return {};
		}
		return EDreamCityDoorAccess::Locked;
	}
	return {};
}

bool UDreamCityInteriorComponent::IsLit(const int32 Room) const
{
	const FRoomAt* At = Rooms.Find(Room);
	return At && At->Stage == EDreamCityRoomStage::Shown && At->bLit;
}

bool UDreamCityInteriorComponent::IsHolding(const int32 Room) const
{
	const FRoomAt* At = Rooms.Find(Room);
	return At && At->bHolding;
}

void UDreamCityInteriorComponent::DoorsChanged(const int32 Room)
{
	if (City && City->Rooms.IsValidIndex(Room))
	{
		for (const int32 Door : City->Rooms[Room].Doors)
		{
			Changed.AddUnique(Door);
		}
	}
}

bool UDreamCityInteriorComponent::AskFor(const int32 Connection)
{
	if (!Prepare())
	{
		return false;
	}
	const int32 Room = RoomOfConnection(Connection);
	if (Room == INDEX_NONE || !Furnishable[Room])
	{
		return false;
	}
	FRoomAt& At = Rooms.FindOrAdd(Room);
	if (At.Stage != EDreamCityRoomStage::Shown)
	{
		At.bAsked = true;
	}
	Update();
	return true;
}

void UDreamCityInteriorComponent::OnAgentEvent(const FDreamCityAgentEvent& Event)
{
	if (Event.Tag == DreamCity::Tags::RoundReset)
	{
		ReleaseAll();
		return;
	}
	const FDreamCityDoorEvent* Door = Event.Payload.GetPtr<FDreamCityDoorEvent>();
	if (!Door || Door->City != City)
	{
		return;
	}
	// A door its room was not ready for, as this layer said; or one broken open, whatever its lock said (DCI1019).
	const bool bRefused = Event.Tag == DreamCity::Tags::DoorRefused && Door->SaidBy == EDreamCityDoorLayer::Interior && Door->Access == EDreamCityDoorAccess::NotReady;
	const bool bBroken = Event.Tag == DreamCity::Tags::DoorOpened && Door->bForced;
	if (bRefused || bBroken)
	{
		AskFor(Door->Connection);
	}
}

void UDreamCityInteriorComponent::Update()
{
	SinceUpdate = 0.0;
	if (!Prepare())
	{
		return;
	}
	const TArray<FVector> From = Viewers();
	const TArray<FVector> In = Players();
	// What it would draw: those asked for first, then the nearest -- those it has kept to LeaveRadius, open or shut, the others
	// to EnterRadius while their shops are open.
	struct FCandidate
	{
		int32 Room = INDEX_NONE;
		bool bAsked = false;
		double Distance = 0.0;
	};
	TArray<FCandidate> Candidates;
	for (int32 Room = 0; Room < City->Rooms.Num(); ++Room)
	{
		if (!Furnishable[Room])
		{
			continue;
		}
		const FRoomAt* At = Rooms.Find(Room);
		const bool bAsked = At && At->bAsked;
		const bool bHeld = At && At->Stage != EDreamCityRoomStage::None;
		const double Distance = DistanceTo(Room, From);
		if (bAsked || (bHeld && Distance <= LeaveRadius) || (!bHeld && Distance <= EnterRadius && IsOpenNow(Room)))
		{
			Candidates.Add({ Room, bAsked, Distance });
		}
	}
	Candidates.Sort([](const FCandidate& A, const FCandidate& B)
	{
		if (A.bAsked != B.bAsked)
		{
			return A.bAsked;
		}
		return A.Distance != B.Distance ? A.Distance < B.Distance : A.Room < B.Room;
	});
	TSet<int32> Keep;
	for (int32 Index = 0; Index < Candidates.Num() && Index < MaxRooms; ++Index)
	{
		Keep.Add(Candidates[Index].Room);
	}

	// Each shown: lit while its shop is open, held open while a player is in it after hours, and lit then too.
	TArray<int32> Held;
	Rooms.GetKeys(Held);
	Held.Sort();
	for (const int32 Room : Held)
	{
		FRoomAt& At = Rooms[Room];
		if (At.Stage != EDreamCityRoomStage::Shown)
		{
			continue;
		}
		const bool bOpen = IsOpenNow(Room);
		SetHolding(Room, At, !bOpen && HasPlayerIn(Room, In));
		const bool bWasLit = At.bLit;
		At.bLit = bOpen || At.bHolding;
		UPointLightComponent* Light = At.Light.Get();
		if (Light && At.bLit != bWasLit)
		{
			Light->SetIntensity(At.bLit ? LightNow() : 0.0f);
			Light->SetVisibility(At.bLit);
		}
	}

	// Those no longer kept go now -- but one shown whose point someone holds, which waits for them, or with a player in it, past
	// MaxRooms if it must; those newly kept begin to grow.
	for (const int32 Room : Held)
	{
		const FRoomAt& At = Rooms[Room];
		if (!Keep.Contains(Room) && !InUse(At) && !(At.Stage == EDreamCityRoomStage::Shown && HasPlayerIn(Room, In)))
		{
			Release(Room);
		}
	}
	TArray<int32> Kept = Keep.Array();
	Kept.Sort();
	for (const int32 Room : Kept)
	{
		FRoomAt& At = Rooms.FindOrAdd(Room);
		if (At.Stage == EDreamCityRoomStage::None)
		{
			Begin(Room);
		}
	}
}

bool UDreamCityInteriorComponent::InUse(const FRoomAt& At) const
{
	const UDreamCityInteractionSubsystem* Interaction = At.Stage == EDreamCityRoomStage::Shown ? UDreamCityInteractionSubsystem::Get(this) : nullptr;
	for (int32 Spot = 0; Interaction && Spot < At.Spots.Num(); ++Spot)
	{
		const UDreamCitySpotComponent* Each = At.Spots[Spot].Get();
		for (int32 Point = 0; Each && Point < Each->Points.Num(); ++Point)
		{
			const EDreamCitySpotState State = Interaction->StateOf(FDreamCitySpotRef(Each->GetSource(), 0, Point));
			if (State == EDreamCitySpotState::Reserved || State == EDreamCitySpotState::Used)
			{
				return true;
			}
		}
	}
	return false;
}

void UDreamCityInteriorComponent::Begin(const int32 Room)
{
	FRoomAt& At = Rooms.FindOrAdd(Room);
	At.Stage = EDreamCityRoomStage::Growing;
	DoorsChanged(Room);
	const UDreamCityData* Data = City;
	const int32 Lot = LotOf[Room];
	TArray<FVector2D> Outline = Outlines[Room];
	// On a worker thread, from what the asset keeps alone: the room furnished, and its shop's front's pieces, its building grown
	// again to find them.
	At.Task = UE::Tasks::Launch(UE_SOURCE_LOCATION, [Data, Room, Lot, Outline = MoveTemp(Outline)]()
	{
		TSharedPtr<FGrown> Grown = MakeShared<FGrown>();
		const FDreamCityRoom& Of = Data->Rooms[Room];
		const FDreamCityLot& Shop = Data->Lots[Lot];
		Grown->Furnished = MakeShared<FDreamCityFurnishing>(DreamCity::Rooms::Grow(Of, Shop, Data->Expansion));
		const FDreamCityBuilding Building = DreamCity::GrowBuilding(Shop, Data->Expansion);
		for (const FDreamCityPlacedPiece& Piece : Building.Pieces)
		{
			if (FMath::IsNearlyEqual(Piece.Light.X, DreamCity::Windows::Shop) && !Piece.Mesh.IsEmpty()
				&& DreamCityInteriorComponentPrivate::BeforeFront(Of, Outline, FVector2D(Piece.Transform.GetLocation())))
			{
				Grown->Glass.Add(Piece.Instance);
				Grown->GlassMeshes.Add(Piece.Mesh);
				Grown->GlassMaterials.Add(Piece.Materials);
			}
		}
		return Grown;
	});
}

void UDreamCityInteriorComponent::Release(const int32 Room)
{
	FRoomAt* At = Rooms.Find(Room);
	if (!At)
	{
		return;
	}
	if (At->Stage == EDreamCityRoomStage::Growing && At->Task.IsValid())
	{
		// What it grows is nobody's once it has: the task holds only what it was given.
		At->Task = {};
	}
	const bool bWasShown = At->Stage == EDreamCityRoomStage::Shown;
	SetHolding(Room, *At, false);
	if (UDreamCityRoomDrawing* Drawing = At->Drawing.Get())
	{
		Drawing->DestroyComponent();
	}
	if (UPointLightComponent* Light = At->Light.Get())
	{
		Light->DestroyComponent();
	}
	for (const TWeakObjectPtr<UDreamCitySpotComponent>& Spot : At->Spots)
	{
		if (UDreamCitySpotComponent* Each = Spot.Get())
		{
			Each->DestroyComponent();
		}
	}
	if (UDreamCityInteractionSubsystem* Interaction = City ? UDreamCityInteractionSubsystem::Get(this) : nullptr)
	{
		Interaction->RestoreOwned(DreamCity::Interiors::OwnerOf(City->Rooms[Room].Id));
	}
	const bool bWasWanted = At->Stage != EDreamCityRoomStage::None;
	Rooms.Remove(Room);
	if (bWasWanted)
	{
		DoorsChanged(Room);
	}
	if (bWasShown)
	{
		++Released;
		Tell(Room, false);
	}
}

void UDreamCityInteriorComponent::ReleaseAll()
{
	TArray<int32> Held;
	Rooms.GetKeys(Held);
	Held.Sort();
	for (const int32 Room : Held)
	{
		Release(Room);
	}
	if (!Changed.IsEmpty() && City)
	{
		if (UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this))
		{
			Interaction->DoorRulesChanged(*City, Changed);
		}
	}
	Changed.Reset();
}

int32 UDreamCityInteriorComponent::ClearGlass(const int32 Room, FRoomAt& At, const int32 Budget)
{
	using namespace DreamCityInteriorComponentPrivate;
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this);
	UMaterialInterface* Clear = LoadMaterial(DreamCity::Interiors::ShopGlassMaterial);
	if (!Interaction || !Clear || !At.Grown || At.Stage != EDreamCityRoomStage::Shown)
	{
		return 0;
	}
	// Each piece's glass slots alone, as the room's.
	const FName Owner = DreamCity::Interiors::OwnerOf(City->Rooms[Room].Id);
	int32 Taken = 0;
	for (; Taken < Budget && At.GlassNext < At.Grown->Glass.Num(); ++At.GlassNext)
	{
		const int32 Index = At.GlassNext;
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *DreamCity::MeshObjectPath(At.Grown->GlassMeshes[Index]), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Mesh)
		{
			++GlassMissed;
			continue;
		}
		const TArray<FStaticMaterial>& Slots = Mesh->GetStaticMaterials();
		TArray<UMaterialInterface*> Materials;
		bool bGlass = false;
		for (int32 Slot = 0; Slot < Slots.Num(); ++Slot)
		{
			const TArray<FString>& Given = At.Grown->GlassMaterials[Index];
			UMaterialInterface* Material = Given.IsValidIndex(Slot) && !Given[Slot].IsEmpty() ? LoadMaterial(Given[Slot]) : nullptr;
			Material = Material ? Material : Slots[Slot].MaterialInterface.Get();
			const bool bThis = IsGlass(Slots[Slot].MaterialSlotName, Material);
			bGlass |= bThis;
			Materials.Add(bThis ? Clear : Material);
		}
		if (!bGlass)
		{
			continue;
		}
		++Taken;
		if (Interaction->ReskinPiece(*City, At.Grown->Glass[Index], Mesh, Materials, Owner))
		{
			At.Glass.Add(At.Grown->Glass[Index]);
		}
		else
		{
			++GlassMissed;
		}
	}
	return Taken;
}

void UDreamCityInteriorComponent::Show(const int32 Room, FRoomAt& At)
{
	using namespace DreamCityInteriorComponentPrivate;
	At.Stage = EDreamCityRoomStage::Shown;
	At.bAsked = false;
	++Shown;
	const FDreamCityRoom& Of = City->Rooms[Room];
	AActor* Actor = GetOwner();

	// Its shop's front's glass made clear a few panes a frame from now (ClearGlass) -- none where there is no clear glass to give
	// it, and said so.
	At.GlassNext = 0;
	CountCold(DreamCity::Interiors::ShopGlassMaterial);
	if (At.Grown && !At.Grown->Glass.IsEmpty() && !LoadMaterial(DreamCity::Interiors::ShopGlassMaterial))
	{
		UE_LOG(LogDreamCity, Warning, TEXT("%s is missing; a room's shop front is left as it was."), DreamCity::Interiors::ShopGlassMaterial);
		GlassMissed += At.Grown->Glass.Num();
		At.GlassNext = At.Grown->Glass.Num();
	}

	// A light at its lamp nearest its middle: on while its shop is open -- a shop shut, broken into, shows its room dark.
	At.bLit = IsOpenNow(Room) || At.bHolding;
	const FVector2D Middle = DreamCity::Polygon::Centroid(Outlines[Room]);
	const FDreamCityGrammarPoint* Lamp = nullptr;
	for (const FDreamCityGrammarPoint& Point : At.Grown->Furnished->Points)
	{
		if (Point.Tags.Contains(DreamCity::PointTags::Light)
			&& (!Lamp || FVector2D::Distance(FVector2D(Point.Transform.GetLocation()), Middle) < FVector2D::Distance(FVector2D(Lamp->Transform.GetLocation()), Middle)))
		{
			Lamp = &Point;
		}
	}
	if (Lamp && Actor)
	{
		UPointLightComponent* Light = NewObject<UPointLightComponent>(Actor, NAME_None, RF_Transient);
		Light->SetupAttachment(Actor->GetRootComponent());
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetAbsolute(true, true, true);
		Light->SetWorldLocation(Lamp->Transform.GetLocation());
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetCastShadows(false);
		const UDreamCityNightComponent* Night = Cast<ADreamCityActor>(Actor) ? Cast<ADreamCityActor>(Actor)->Night.Get() : nullptr;
		Light->SetLightColor(Night ? Night->ShopLightColour : FLinearColor(1.0f, 0.70f, 0.42f));
		Light->SetAttenuationRadius(FMath::Max(Night ? Night->ShopRadius : 1000.0f, static_cast<float>(FMath::Sqrt(FMath::Abs(DreamCity::Polygon::SignedArea(Outlines[Room]))))));
		Light->SetIntensity(At.bLit ? LightNow() : 0.0f);
		Light->SetVisibility(At.bLit);
		Light->RegisterComponent();
		At.Light = Light;
	}

	// What is sat on and used in it, among the world's points: each piece of a slot with points, its points where it stands, each
	// tagged as its shop's -- its staff's place behind its counter found by that.
	const FString ShopTag = DreamCity::Rooms::PointTagOf(Of.Shop);
	const FDreamCityGrammarIR* Grammar = City->Expansion.FindGrammar(Of.Grammar);
	const FDreamCityKit* Kit = Grammar ? City->Expansion.FindKit(Grammar->Kit) : nullptr;
	for (const FDreamCityPlacedPiece& Piece : At.Grown->Furnished->Pieces)
	{
		const int32* SlotIndex = Kit && Actor ? SlotOfMesh.Find(Piece.Mesh) : nullptr;
		if (!SlotIndex || !Kit->Slots.IsValidIndex(*SlotIndex))
		{
			continue;
		}
		const FDreamCityKitSlot& Slot = Kit->Slots[*SlotIndex];
		// The piece's own frame, its slot's axes from its pivot, as the grammar placed it: its mesh turned back.
		const FQuat Turn = Slot.MeshRotation;
		const FQuat Rotation = Piece.Transform.GetRotation() * Turn.Inverse();
		const FVector Scale = Turn.RotateVector(Piece.Transform.GetScale3D()).GetAbs();
		UDreamCitySpotComponent* Spot = NewObject<UDreamCitySpotComponent>(Actor, NAME_None, RF_Transient);
		for (const FDreamCityKitPoint& Point : Slot.Interaction.Points)
		{
			FDreamCitySpotPoint& Into = Spot->Points.AddDefaulted_GetRef();
			Into.Kind = Point.Kind;
			Into.At = (Point.At - Slot.Pivot) * Scale;
			Into.Facing = Point.Facing;
			Into.Enter = Point.Enter;
			Into.Width = static_cast<float>(Point.Width);
			Into.Length = static_cast<float>(Point.Length);
			Into.bTouch = Point.bTouch;
			Into.Touch = (Point.Touch - Slot.Pivot) * Scale;
			Into.Tags = Point.Tags;
			Into.Tags.AddUnique(ShopTag);
			Into.Users = Point.Users;
			Into.Blocks = Point.Blocks;
			Into.Event = Point.Event;
			Into.Anim = Point.Anim;
		}
		Spot->SetupAttachment(Actor->GetRootComponent());
		Spot->SetAbsolute(true, true, true);
		Spot->SetWorldTransform(FTransform(Rotation, Piece.Transform.GetLocation()));
		Spot->RegisterComponent();
		At.Spots.Add(Spot);
	}

	DoorsChanged(Room);
	Tell(Room, true);
}

void UDreamCityInteriorComponent::Tell(const int32 Room, const bool bShown) const
{
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this);
	if (!Agents || !City)
	{
		return;
	}
	using namespace DreamCityInteriorComponentPrivate;
	const FDreamCityRoom& Of = City->Rooms[Room];
	FDreamCityRoomEvent Said;
	Said.City = City;
	Said.Room = Of.Id;
	Said.Lot = Of.Shop.Lot;
	Said.Polygon = Outlines[Room];
	Said.Base = Of.Base;
	Said.Height = Of.Height;
	Said.Doors = Of.Doors;
	if (const FRoomAt* At = Rooms.Find(Room))
	{
		if (const UDreamCityRoomDrawing* Drawing = At->Drawing.Get())
		{
			// Each piece as its turned box stands, the part of it between just over the floor and a door's height.
			for (const TPair<FBox, FTransform>& Placed : Drawing->PiecePlacements())
			{
				TArray<FVector2D> Corners;
				double Low = TNumericLimits<double>::Max();
				double High = TNumericLimits<double>::Lowest();
				for (int32 Corner = 0; Corner < 8; ++Corner)
				{
					const FBox& Box = Placed.Key;
					const FVector World = Placed.Value.TransformPosition(FVector(Corner & 1 ? Box.Max.X : Box.Min.X, Corner & 2 ? Box.Max.Y : Box.Min.Y, Corner & 4 ? Box.Max.Z : Box.Min.Z));
					Corners.Add(FVector2D(World));
					Low = FMath::Min(Low, World.Z);
					High = FMath::Max(High, World.Z);
				}
				if (High <= Of.Base + BlockingLow || Low >= Of.Base + BlockingHigh)
				{
					continue;
				}
				FDreamCityNavMark& Block = Said.Blocking.AddDefaulted_GetRef();
				Block.Points = HullOf(MoveTemp(Corners));
				Block.MinZ = FMath::Max(Low, Of.Base + BlockingLow);
				Block.MaxZ = FMath::Min(High, Of.Base + BlockingHigh);
			}
		}
	}
	FDreamCityAgentEvent Event;
	Event.Tag = bShown ? DreamCity::Tags::RoomShown : DreamCity::Tags::RoomGone;
	Event.Location = FVector(DreamCity::Polygon::Centroid(Outlines[Room]), Of.Base);
	Event.Payload = FInstancedStruct::Make(Said);
	Agents->Tell(MoveTemp(Event));
}

float UDreamCityInteriorComponent::LightNow() const
{
	const ADreamCityActor* Actor = Cast<ADreamCityActor>(GetOwner());
	const UDreamCityNightComponent* Night = Actor ? Actor->Night.Get() : nullptr;
	const float Dark = Night ? Night->Night : 1.0f;
	const float Intensity = Night ? Night->ShopIntensity : 1500.0f;
	return Intensity * FMath::Lerp(DayLight, 1.0f, FMath::Clamp(Dark, 0.0f, 1.0f));
}

double UDreamCityInteriorComponent::HourNow() const
{
	const UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this);
	return Agents ? Agents->GetHourOfDay() : DreamCityInteriorComponentPrivate::NoonHour;
}

bool UDreamCityInteriorComponent::IsOpenNow(const int32 Room) const
{
	return City && City->Rooms.IsValidIndex(Room) && DreamCity::Life::IsOpen(GetWorld(), *City, City->Rooms[Room].Shop, HourNow());
}

TArray<FVector> UDreamCityInteriorComponent::Players() const
{
	if (PlayerPoints.IsSet())
	{
		return PlayerPoints.GetValue();
	}
	TArray<FVector> Out;
	if (const UWorld* World = GetWorld())
	{
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			const APlayerController* Controller = It->Get();
			if (const APawn* Pawn = Controller ? Controller->GetPawn() : nullptr)
			{
				Out.Add(Pawn->GetActorLocation());
			}
		}
	}
	return Out;
}

bool UDreamCityInteriorComponent::HasPlayerIn(const int32 Room, const TConstArrayView<FVector> Points) const
{
	const FDreamCityRoom& Of = City->Rooms[Room];
	for (const FVector& Point : Points)
	{
		if (Point.Z >= Of.Base - DreamCityInteriorComponentPrivate::InBelow && Point.Z <= Of.Base + Of.Height
			&& DreamCity::Polygon::Contains(Outlines[Room], FVector2D(Point)))
		{
			return true;
		}
	}
	return false;
}

void UDreamCityInteriorComponent::SetHolding(const int32 Room, FRoomAt& At, const bool bHold)
{
	if (At.bHolding == bHold)
	{
		return;
	}
	At.bHolding = bHold;
	if (UDreamCityShopsSubsystem* Shops = City ? UDreamCityShopsSubsystem::Get(this) : nullptr)
	{
		Shops->HoldOpen(*City, City->Rooms[Room].Shop, bHold);
	}
}

void UDreamCityInteriorComponent::Step()
{
	if (!Prepare())
	{
		return;
	}
	// Those asked for first, then in order.
	TArray<int32> Held;
	Rooms.GetKeys(Held);
	Held.Sort([this](const int32 A, const int32 B)
	{
		const bool bA = Rooms.FindChecked(A).bAsked;
		const bool bB = Rooms.FindChecked(B).bAsked;
		return bA != bB ? bA : A < B;
	});

	// One room grown a frame taken in -- drawn, its surfaces made and its pieces to be laid -- so rooms grown together do not
	// all land on one frame.
	for (const int32 Room : Held)
	{
		FRoomAt& At = Rooms.FindChecked(Room);
		if (At.Stage != EDreamCityRoomStage::Growing || !At.Task.IsValid() || !At.Task.IsCompleted())
		{
			continue;
		}
		At.Grown = At.Task.GetResult();
		At.Task = {};
		AActor* Actor = GetOwner();
		if (!At.Grown || !At.Grown->Furnished || !Actor)
		{
			continue;
		}
		for (const FDreamCityDiagnostic& Said : At.Grown->Furnished->Diagnostics)
		{
			if (Said.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				UE_LOG(LogDreamCity, Warning, TEXT("%s: %s"), *City->Rooms[Room].Id.ToString(), *Said.ToString());
			}
		}
		// What it is drawn with, loaded by now unless the game has outrun what was asked for as it started.
		TSet<FString> Used;
		for (const FDreamCityPlacedPiece& Piece : At.Grown->Furnished->Pieces)
		{
			Used.Add(Piece.Mesh);
			Used.Append(Piece.Materials);
		}
		for (const FString& Path : Used)
		{
			CountCold(Path);
		}
		UDreamCityRoomDrawing* Drawing = NewObject<UDreamCityRoomDrawing>(Actor, NAME_None, RF_Transient);
		Drawing->SetupAttachment(Actor->GetRootComponent());
		Drawing->RegisterComponent();
		Drawing->Draw(*At.Grown->Furnished, City->Rooms[Room].Shop.Lot);
		At.Drawing = Drawing;
		At.Stage = EDreamCityRoomStage::Placing;
		break;
	}

	// Laid a few at a time, and one room laid a frame shown: its glass, its light, its points.
	int32 Budget = PiecesPerFrame;
	bool bShowed = false;
	for (const int32 Room : Held)
	{
		FRoomAt* At = Rooms.Find(Room);
		if (!At || At->Stage != EDreamCityRoomStage::Placing)
		{
			continue;
		}
		UDreamCityRoomDrawing* Drawing = At->Drawing.Get();
		if (Drawing && Budget > 0)
		{
			Budget -= Drawing->AddPending(Budget);
		}
		if (!bShowed && (!Drawing || Drawing->IsDrawn()))
		{
			Show(Room, *At);
			bShowed = true;
		}
	}

	// Its shops' fronts' panes made clear a few a frame, those asked for first.
	int32 Panes = GlassPerFrame;
	for (const int32 Room : Held)
	{
		if (Panes <= 0)
		{
			break;
		}
		if (FRoomAt* At = Rooms.Find(Room))
		{
			Panes -= ClearGlass(Room, *At, Panes);
		}
	}

	// Its lights as bright as the hour has them.
	const float Bright = LightNow();
	for (TPair<int32, FRoomAt>& Each : Rooms)
	{
		if (UPointLightComponent* Light = Each.Value.Light.Get())
		{
			const float Wanted = Each.Value.bLit ? Bright : 0.0f;
			if (!FMath::IsNearlyEqual(Light->Intensity, Wanted, 0.5f))
			{
				Light->SetIntensity(Wanted);
			}
			if (Light->IsVisible() != Each.Value.bLit)
			{
				Light->SetVisibility(Each.Value.bLit);
			}
		}
	}

	if (!Changed.IsEmpty() && City)
	{
		if (UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this))
		{
			Interaction->DoorRulesChanged(*City, Changed);
		}
		Changed.Reset();
	}
}

bool UDreamCityInteriorComponent::IsSettled() const
{
	for (const TPair<int32, FRoomAt>& Each : Rooms)
	{
		const FRoomAt& At = Each.Value;
		if (At.Stage == EDreamCityRoomStage::Growing || At.Stage == EDreamCityRoomStage::Placing
			|| (At.Stage == EDreamCityRoomStage::Shown && At.Grown && At.GlassNext < At.Grown->Glass.Num()))
		{
			return false;
		}
	}
	return true;
}

void UDreamCityInteriorComponent::WaitForGrowth()
{
	for (TPair<int32, FRoomAt>& Each : Rooms)
	{
		if (Each.Value.Task.IsValid())
		{
			Each.Value.Task.Wait();
		}
	}
}

void UDreamCityInteriorComponent::TickComponent(const float DeltaTime, const ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!bStarted)
	{
		return;
	}
	SinceUpdate += DeltaTime;
	if (SinceUpdate >= Interval)
	{
		Update();
	}
	Step();
}
