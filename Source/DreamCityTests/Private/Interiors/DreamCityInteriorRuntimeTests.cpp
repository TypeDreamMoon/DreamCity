// Copyright DreamMoon. All Rights Reserved.

// The shops' rooms near the player as the city runs (City.md, Rooms; UDreamCityInteriorComponent): a room grown and drawn as a
// viewer comes within 30 m of its door, kept to 45 m and let go past it, at most so many at once, a few pieces a frame, the same
// every time; its doors not ready while it is made; its coming and going told; its shop's front made clear and put back; a
// light and its seats while it is shown; and every room let go as a new round begins. A shut shop's room not grown, and one
// shown going dark as its shop shuts; held open while a player is in it; and the doors of a shop behind its room locked.

#include "Algo/Count.h"
#include "Components/PointLightComponent.h"
#include "DreamCityActor.h"
#include "DreamCityAgentEvents.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityCrowdComponent.h"
#include "DreamCityData.h"
#include "DreamCityFurnishing.h"
#include "DreamCityInteractionEvents.h"
#include "DreamCityInteractionSubsystem.h"
#include "DreamCityInteriorComponent.h"
#include "DreamCityInteriorsSubsystem.h"
#include "DreamCityLife.h"
#include "DreamCityPolygon.h"
#include "DreamCityProject.h"
#include "DreamCityRoomDrawing.h"
#include "DreamCityRoomEvents.h"
#include "DreamCityRooms.h"
#include "DreamCityShopsSubsystem.h"
#include "DreamCitySpotComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Misc/AutomationTest.h"
#include "StructUtils/InstancedStruct.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityInteriorRuntimeTests
{
	/** The library's island baked, once a run: its rooms, its lots, its ways out and what grows them. */
	UDreamCityData* Island(FAutomationTestBase& Test)
	{
		static TStrongObjectPtr<UDreamCityData> Baked;
		if (Baked)
		{
			return Baked.Get();
		}
		FString File;
		FDreamCityPackages::Default().Resolve(TEXT("@dreamcity/cities/Island"), TEXT(".dct"), File);
		FDreamCityProjectSources Sources;
		Sources.Meshes = &DreamCity::Project::AssetMeshes();
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(File, Sources);
		if (City.HasErrors())
		{
			Test.AddError(TEXT("the island does not compile"));
			return nullptr;
		}
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
		UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient);
		DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return true; });
		Baked.Reset(Data);
		return Data;
	}

	/** A room of the island furnished by Grammar, with a way out and seats or tills: its index. */
	int32 RoomOf(const UDreamCityData& Data, const FName Grammar)
	{
		for (int32 Room = 0; Room < Data.Rooms.Num(); ++Room)
		{
			if (Data.Rooms[Room].Grammar == Grammar && !Data.Rooms[Room].Doors.IsEmpty() && Data.Connections.IsValidIndex(Data.Rooms[Room].Doors[0]))
			{
				return Room;
			}
		}
		return INDEX_NONE;
	}

	/** A point on the ground Distance from a room's main door, away from the room. */
	FVector Away(const UDreamCityData& Data, const int32 Room, const double Distance)
	{
		const FDreamCityConnection& Door = Data.Connections[Data.Rooms[Room].Doors[0]];
		const FVector2D Out = FVector2D(Door.Facing).GetSafeNormal();
		return Door.From + FVector(Out * Distance, 0.0);
	}

	/** A world of the island's city actor, drawn, and a room component on it, begun. */
	struct FRoomWorld
	{
		DreamCityTests::FPhysicsWorld World;
		ADreamCityActor* Actor = nullptr;
		UDreamCityInteriorComponent* Rooms = nullptr;

		explicit FRoomWorld(UDreamCityData& Data, const bool bDraw = false)
		{
			// Noon, the clock held: every shop of the island open.
			if (UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(&World.Get()))
			{
				Agents->HoldHourOfDay(12.0f);
			}
			Actor = World.Get().SpawnActor<ADreamCityActor>();
			Actor->City = &Data;
			if (bDraw)
			{
				Actor->Redraw();
			}
			Rooms = NewObject<UDreamCityInteriorComponent>(Actor);
			Rooms->City = &Data;
			Rooms->RegisterComponent();
			Rooms->Start();
		}

		/** Holds the city's clock at Hour. */
		void HourIs(const float Hour)
		{
			if (UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(&World.Get()))
			{
				Agents->HoldHourOfDay(Hour);
			}
		}

		/** Looks from At, then grows and lays what that wants, to the end. */
		void SettleAt(const FVector& At)
		{
			Rooms->SetViewPoints({ At });
			Rooms->Update();
			for (int32 Frame = 0; Frame < 10000 && !Rooms->IsSettled(); ++Frame)
			{
				Rooms->WaitForGrowth();
				Rooms->Step();
			}
		}
	};
}

namespace DreamCityInteriorRuntimeTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteriorStreamTest, "DreamCity.Interior.Runtime.ARoomComesWithin30mOfItsDoorAndGoesPast45m",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteriorStreamTest::RunTest(const FString& Parameters)
{
	UDreamCityData* Data = Island(*this);
	const int32 Room = Data ? RoomOf(*Data, TEXT("Cafe")) : INDEX_NONE;
	if (!TestTrue(TEXT("a cafe of the island's"), Room != INDEX_NONE))
	{
		return false;
	}
	FRoomWorld World(*Data);
	UDreamCityInteriorComponent& Rooms = *World.Rooms;
	Rooms.PiecesPerFrame = 10;

	// Far off: nothing.
	World.SettleAt(Away(*Data, Room, 6000.0));
	TestEqual(TEXT("nothing drawn 60 m off"), Rooms.StageOf(Room), EDreamCityRoomStage::None);

	// 20 m off: wanted, grown, its pieces laid ten a frame, then shown -- as Grow furnishes it.
	Rooms.SetViewPoints({ Away(*Data, Room, 2000.0) });
	Rooms.Update();
	TestEqual(TEXT("wanted 20 m off, growing"), Rooms.StageOf(Room), EDreamCityRoomStage::Growing);
	Rooms.WaitForGrowth();
	Rooms.Step();
	const UDreamCityRoomDrawing* Drawing = Rooms.DrawingOf(Room);
	TestTrue(TEXT("its first frame lays ten pieces at most"), Drawing && Drawing->LaidCount() <= 10 && Drawing->LaidCount() > 0);
	World.SettleAt(Away(*Data, Room, 2000.0));
	TestEqual(TEXT("then shown"), Rooms.StageOf(Room), EDreamCityRoomStage::Shown);
	const FDreamCityRoom& Of = Data->Rooms[Room];
	const FDreamCityLot* Shop = Data->Lots.FindByPredicate([&Of](const FDreamCityLot& Lot) { return Lot.Id == Of.Shop.Lot; });
	const FDreamCityFurnishing Furnished = DreamCity::Rooms::Grow(Of, *Shop, Data->Expansion);
	Drawing = Rooms.DrawingOf(Room);
	TestTrue(*FString::Printf(TEXT("every piece Grow furnishes it with laid (%d of %d)"), Drawing ? Drawing->LaidCount() : 0, Furnished.Pieces.Num()),
		Drawing && Drawing->LaidCount() == Furnished.Pieces.Num() && Drawing->PendingCount() == 0);
	const TArray<FBox> First = Drawing ? Drawing->PieceBoxes() : TArray<FBox>();

	// Kept to 45 m, let go past it; not wanted again till within 30 m; then the same again.
	World.SettleAt(Away(*Data, Room, 4000.0));
	TestEqual(TEXT("kept 40 m off"), Rooms.StageOf(Room), EDreamCityRoomStage::Shown);
	// Its neighbours come and go by their own doors: what was shown and is not now is what was let go, each once.
	const TArray<int32> Kept = Rooms.RoomsAt(EDreamCityRoomStage::Shown);
	const int32 Before = Rooms.NumReleased();
	World.SettleAt(Away(*Data, Room, 5000.0));
	TestEqual(TEXT("let go 50 m off"), Rooms.StageOf(Room), EDreamCityRoomStage::None);
	const TArray<int32> Still = Rooms.RoomsAt(EDreamCityRoomStage::Shown);
	const int32 Gone = Algo::CountIf(Kept, [&Still](const int32 Each) { return !Still.Contains(Each); });
	TestEqual(TEXT("each let go once"), Rooms.NumReleased() - Before, Gone);
	World.SettleAt(Away(*Data, Room, 4000.0));
	TestEqual(TEXT("not wanted again 40 m off"), Rooms.StageOf(Room), EDreamCityRoomStage::None);
	World.SettleAt(Away(*Data, Room, 2000.0));
	Drawing = Rooms.DrawingOf(Room);
	TestTrue(TEXT("drawn again within 30 m, piece for piece where it was"), Drawing && Drawing->PieceBoxes() == First);

	// At most MaxRooms at once, the nearest.
	Rooms.EnterRadius = 1.0e7f;
	Rooms.LeaveRadius = 1.0e7f;
	World.SettleAt(Away(*Data, Room, 2000.0));
	TestEqual(TEXT("four rooms at most"), Rooms.RoomsAt(EDreamCityRoomStage::Shown).Num(), FMath::Min(4, Data->Rooms.Num()));
	TestTrue(TEXT("the nearest among them"), Rooms.StageOf(Room) == EDreamCityRoomStage::Shown);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteriorDoorsTest, "DreamCity.Interior.Runtime.ARoomsDoorsAreNotReadyWhileItIsMade",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteriorDoorsTest::RunTest(const FString& Parameters)
{
	UDreamCityData* Data = Island(*this);
	const int32 Room = Data ? RoomOf(*Data, TEXT("Cafe")) : INDEX_NONE;
	const int32 Other = Data ? RoomOf(*Data, TEXT("Convenience")) : INDEX_NONE;
	if (!TestTrue(TEXT("a cafe and a convenience store of the island's"), Room != INDEX_NONE && Other != INDEX_NONE))
	{
		return false;
	}
	FRoomWorld World(*Data);
	UDreamCityInteriorComponent& Rooms = *World.Rooms;
	UDreamCityInteriorsSubsystem* Interiors = UDreamCityInteriorsSubsystem::Get(&World.World.Get());
	const auto Ask = [&](const int32 Of)
	{
		FDreamCityDoorQuery Query;
		Query.City = Data;
		Query.Connection = Data->Rooms[Of].Doors[0];
		return Interiors ? Interiors->AccessOf(Query) : Rooms.AccessOf(Query);
	};
	TestNotNull(TEXT("the world's interiors"), Interiors);

	World.SettleAt(Away(*Data, Room, 6000.0));
	TestFalse(TEXT("a door of a room not wanted: nothing said"), Ask(Room).IsSet());
	Rooms.SetViewPoints({ Away(*Data, Room, 2000.0) });
	Rooms.Update();
	TestTrue(TEXT("a room wanted and not shown: not ready"), Ask(Room) == TOptional<EDreamCityDoorAccess>(EDreamCityDoorAccess::NotReady));
	TestFalse(TEXT("another, far off: nothing said"), Ask(Other).IsSet());
	World.SettleAt(Away(*Data, Room, 2000.0));
	TestFalse(TEXT("shown: nothing said"), Ask(Room).IsSet());

	// A door asked of while not ready, or broken open, grows its room however far it is.
	TestTrue(TEXT("a far room asked for"), Rooms.AskFor(Data->Rooms[Other].Doors[0]));
	TestEqual(TEXT("growing however far"), Rooms.StageOf(Other), EDreamCityRoomStage::Growing);
	World.SettleAt(Away(*Data, Room, 2000.0));
	TestEqual(TEXT("and shown"), Rooms.StageOf(Other), EDreamCityRoomStage::Shown);
	World.SettleAt(Away(*Data, Room, 1.0e6));
	TestEqual(TEXT("let go once it is far and shown"), Rooms.StageOf(Other), EDreamCityRoomStage::None);
	if (UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(&World.World.Get()))
	{
		FDreamCityDoorEvent Broken;
		Broken.City = Data;
		Broken.Connection = Data->Rooms[Other].Doors[0];
		Broken.bForced = true;
		FDreamCityAgentEvent Event;
		Event.Tag = DreamCity::Tags::DoorOpened;
		Event.Payload = FInstancedStruct::Make(Broken);
		Agents->Tell(Event);
		TestEqual(TEXT("its door broken open: growing"), Rooms.StageOf(Other), EDreamCityRoomStage::Growing);
	}
	TestFalse(TEXT("no room of a way out there is not"), Rooms.AskFor(Data->Connections.Num() + 5));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteriorToldTest, "DreamCity.Interior.Runtime.ARoomsComingAndGoingIsTold",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteriorToldTest::RunTest(const FString& Parameters)
{
	UDreamCityData* Data = Island(*this);
	const int32 Room = Data ? RoomOf(*Data, TEXT("Cafe")) : INDEX_NONE;
	if (!TestTrue(TEXT("a cafe of the island's"), Room != INDEX_NONE))
	{
		return false;
	}
	FRoomWorld World(*Data);
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(&World.World.Get());
	if (!TestNotNull(TEXT("the world's agents"), Agents))
	{
		return false;
	}
	TArray<TPair<FGameplayTag, FDreamCityRoomEvent>> Told;
	// Its neighbours are told of too, by their own doors: the cafe's alone heard here.
	const FDreamCityRoom& Of = Data->Rooms[Room];
	const FDelegateHandle Hearing = Agents->OnAgentEvent.AddLambda([&Told, &Of](const FDreamCityAgentEvent& Event)
	{
		const FDreamCityRoomEvent* Said = Event.Payload.GetPtr<FDreamCityRoomEvent>();
		if (Said && Said->Room == Of.Id)
		{
			Told.Emplace(Event.Tag, *Said);
		}
	});
	World.SettleAt(Away(*Data, Room, 2000.0));
	World.SettleAt(Away(*Data, Room, 1.0e6));
	Agents->OnAgentEvent.Remove(Hearing);

	if (TestEqual(TEXT("shown and gone, told once each"), Told.Num(), 2))
	{
		TestTrue(TEXT("shown first, then gone"), Told[0].Key == DreamCity::Tags::RoomShown && Told[1].Key == DreamCity::Tags::RoomGone);
		const FDreamCityRoomEvent& Said = Told[0].Value;
		TestTrue(TEXT("its city, room, lot, floor and doors"), Said.City == Data && Said.Room == Of.Id && Said.Lot == Of.Shop.Lot && Said.Polygon == Of.Outline()
			&& Said.Base == Of.Base && Said.Height == Of.Height && Said.Doors == Of.Doors);
		bool bBetween = !Said.Blocking.IsEmpty();
		bool bConvex = true;
		for (const FDreamCityNavMark& Block : Said.Blocking)
		{
			bBetween &= Block.MinZ >= Of.Base + 2.0 - 1e-6 && Block.MaxZ <= Of.Base + 210.0 + 1e-6 && Block.MaxZ > Block.MinZ;
			bConvex &= Block.Points.Num() >= 3;
			for (int32 Index = 0; bConvex && Index < Block.Points.Num(); ++Index)
			{
				const FVector2D& A = Block.Points[Index];
				const FVector2D& B = Block.Points[(Index + 1) % Block.Points.Num()];
				const FVector2D& C = Block.Points[(Index + 2) % Block.Points.Num()];
				bConvex &= FVector2D::CrossProduct(B - A, C - B) > 0.0;
			}
		}
		TestTrue(*FString::Printf(TEXT("what stands in it in someone's way, the part 2 cm to 2.1 m over its floor (%d blocks)"), Said.Blocking.Num()), bBetween);
		TestTrue(TEXT("each a convex outline, counter-clockwise, as its piece is turned"), bConvex);
		TestTrue(TEXT("gone, the same room"), Told[1].Value.Room == Of.Id);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteriorShownTest, "DreamCity.Interior.Runtime.AShownRoomHasItsFrontClearALightAndItsSeats",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteriorShownTest::RunTest(const FString& Parameters)
{
	UDreamCityData* Data = Island(*this);
	const int32 Room = Data ? RoomOf(*Data, TEXT("Cafe")) : INDEX_NONE;
	if (!TestTrue(TEXT("a cafe of the island's"), Room != INDEX_NONE))
	{
		return false;
	}
	FRoomWorld World(*Data, /*bDraw*/ true);
	UDreamCityInteriorComponent& Rooms = *World.Rooms;
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(&World.World.Get());
	if (!TestNotNull(TEXT("the world's interaction"), Interaction))
	{
		return false;
	}
	const FName Owner = DreamCity::Interiors::OwnerOf(Data->Rooms[Room].Id);

	// Its panes made clear a few a frame, from the frame it is shown.
	Rooms.GlassPerFrame = 2;
	Rooms.SetViewPoints({ Away(*Data, Room, 2000.0) });
	Rooms.Update();
	for (int32 Frame = 0; Frame < 1000 && Rooms.StageOf(Room) != EDreamCityRoomStage::Shown; ++Frame)
	{
		Rooms.WaitForGrowth();
		Rooms.Step();
	}
	TestTrue(*FString::Printf(TEXT("two panes made clear the frame it is shown (%d)"), Rooms.GlassOf(Room).Num()), Rooms.GlassOf(Room).Num() <= 2);
	TestFalse(TEXT("the rest still to come"), Rooms.IsSettled());
	World.SettleAt(Away(*Data, Room, 2000.0));

	// Its shop's front's glass clear, as the room's.
	const TArray<FDreamCityId> Glass = Rooms.GlassOf(Room);
	TestTrue(*FString::Printf(TEXT("its shop's front's glass made clear (%d pieces, %d missed)"), Glass.Num(), Rooms.NumGlassMissed()), !Glass.IsEmpty() && Rooms.NumGlassMissed() == 0);
	bool bOwned = true;
	for (const FDreamCityId& Piece : Glass)
	{
		const FDreamCityPieceState* State = Interaction->PieceStateOf(*Data, Piece);
		bOwned &= State && State->Owner == Owner;
	}
	TestTrue(TEXT("each as the room's"), bOwned);

	// A light at its lamp, and its seats and tills among the world's points.
	const UPointLightComponent* Light = Rooms.LightOf(Room);
	TestTrue(TEXT("a light in it"), Light && Light->IsRegistered());
	const TArray<const UDreamCitySpotComponent*> Spots = Rooms.SpotsOf(Room);
	bool bIn = !Spots.IsEmpty();
	for (const UDreamCitySpotComponent* Spot : Spots)
	{
		bIn &= Spot->GetSource() != 0 && !Spot->Points.IsEmpty();
	}
	TestTrue(*FString::Printf(TEXT("its seats and tills among the world's points (%d)"), Spots.Num()), bIn);

	// Its staff's place behind its counter, found as its shop's: every point tagged so.
	const FString ShopTag = DreamCity::Rooms::PointTagOf(Data->Rooms[Room].Shop);
	bool bStaff = false;
	bool bTagged = !Spots.IsEmpty();
	for (const UDreamCitySpotComponent* Spot : Spots)
	{
		for (const FDreamCitySpotPoint& Point : Spot->Points)
		{
			bTagged &= Point.Tags.Contains(ShopTag);
			bStaff |= Point.Kind == FName(TEXT("stand")) && Point.Tags.Contains(TEXT("staff"));
		}
	}
	TestTrue(TEXT("its staff's place among them"), bStaff);
	TestTrue(*FString::Printf(TEXT("each of them its shop's (%s)"), *ShopTag), bTagged);

	// Someone sat in it: kept for them however far the player goes, let go once they stand up.
	if (!Spots.IsEmpty())
	{
		const FDreamCitySpotRef Seat(Spots[0]->GetSource(), 0, 0);
		const FDreamCitySpotUser Anna = FDreamCitySpotUser::OfPerson(GetTransientPackage(), 1);
		TestTrue(TEXT("sat on"), Interaction->Reserve(Seat, Anna, 10.0) && Interaction->Occupy(Seat, Anna));
		World.SettleAt(Away(*Data, Room, 1.0e6));
		TestEqual(TEXT("kept while someone sits in it"), Rooms.StageOf(Room), EDreamCityRoomStage::Shown);
		Interaction->Release(Seat, Anna);
	}

	// Let go: all of it undone.
	World.SettleAt(Away(*Data, Room, 1.0e6));
	bool bBack = true;
	for (const FDreamCityId& Piece : Glass)
	{
		bBack &= Interaction->PieceStateOf(*Data, Piece) == nullptr;
	}
	TestTrue(TEXT("its shop's front as it was"), bBack);
	TestTrue(TEXT("no light, no points"), Rooms.LightOf(Room) == nullptr && Rooms.SpotsOf(Room).IsEmpty());

	// What a save kept of a room drawn then is put back as a room component begins.
	if (!Glass.IsEmpty())
	{
		UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		TestTrue(TEXT("a piece changed as a room's"), Cube && Interaction->ReskinPiece(*Data, Glass[0], Cube, {}, Owner));
		UDreamCityInteriorComponent* Again = NewObject<UDreamCityInteriorComponent>(World.Actor);
		Again->City = Data;
		Again->RegisterComponent();
		Again->Start();
		TestNull(TEXT("put back as a room component begins"), Interaction->PieceStateOf(*Data, Glass[0]));
		Again->DestroyComponent();
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteriorPreloadTest, "DreamCity.Interior.Runtime.WhatARoomIsDrawnWithIsOnItsWayAsItStarts",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteriorPreloadTest::RunTest(const FString& Parameters)
{
	UDreamCityData* Data = Island(*this);
	const int32 Room = Data ? RoomOf(*Data, TEXT("Cafe")) : INDEX_NONE;
	const int32 Other = Data ? RoomOf(*Data, TEXT("Convenience")) : INDEX_NONE;
	if (!TestTrue(TEXT("a cafe and a convenience store of the island's"), Room != INDEX_NONE && Other != INDEX_NONE))
	{
		return false;
	}
	FRoomWorld World(*Data);
	UDreamCityInteriorComponent& Rooms = *World.Rooms;

	// Asked for as it starts: every mesh and material a room of its is drawn with, and the clear glass.
	const TArray<FSoftObjectPath>& Asked = Rooms.PreloadPaths();
	const auto IsAsked = [&Asked](const FString& Path)
	{
		return !Path.StartsWith(TEXT("/")) || Asked.Contains(FSoftObjectPath(DreamCity::MeshObjectPath(Path)));
	};
	TArray<FString> Missing;
	for (const int32 Each : { Room, Other })
	{
		const FDreamCityRoom& Of = Data->Rooms[Each];
		const FDreamCityLot* Shop = Data->Lots.FindByPredicate([&Of](const FDreamCityLot& Lot) { return Lot.Id == Of.Shop.Lot; });
		const FDreamCityFurnishing Furnished = DreamCity::Rooms::Grow(Of, *Shop, Data->Expansion);
		for (const FDreamCityPlacedPiece& Piece : Furnished.Pieces)
		{
			if (!IsAsked(Piece.Mesh))
			{
				Missing.AddUnique(Piece.Mesh);
			}
			for (const FString& Material : Piece.Materials)
			{
				if (!IsAsked(Material))
				{
					Missing.AddUnique(Material);
				}
			}
		}
	}
	TestTrue(*FString::Printf(TEXT("what its rooms are drawn with asked for as it starts (%d asked; not: %s)"), Asked.Num(), *FString::Join(Missing, TEXT(", "))), Missing.IsEmpty());
	TestTrue(TEXT("and the clear glass"), IsAsked(DreamCity::Interiors::ShopGlassMaterial));

	// Once it has come: a room shown loads nothing on the game thread.
	Rooms.WaitForPreload();
	TestTrue(TEXT("loaded"), Rooms.IsPreloaded());
	World.SettleAt(Away(*Data, Room, 2000.0));
	TestEqual(TEXT("shown"), Rooms.StageOf(Room), EDreamCityRoomStage::Shown);
	TestEqual(TEXT("nothing loaded on the game thread as it is shown"), Rooms.NumColdLoads(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteriorShutTest, "DreamCity.Interior.Runtime.AShutShopsRoomIsNotGrownAndAShownOneGoesDarkTillLeftBehind",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteriorShutTest::RunTest(const FString& Parameters)
{
	UDreamCityData* Data = Island(*this);
	const int32 Room = Data ? RoomOf(*Data, TEXT("Cafe")) : INDEX_NONE;
	if (!TestTrue(TEXT("a cafe of the island's"), Room != INDEX_NONE))
	{
		return false;
	}
	FRoomWorld World(*Data);
	UDreamCityInteriorComponent& Rooms = *World.Rooms;
	UDreamCityShopsSubsystem* Shops = UDreamCityShopsSubsystem::Get(&World.World.Get());
	if (!TestNotNull(TEXT("the world's shops"), Shops))
	{
		return false;
	}
	const FDreamCityShopId Shop = Data->Rooms[Room].Shop;

	// Half past eleven at night: the cafe shut, its room not grown however near.
	World.HourIs(23.5f);
	TestFalse(TEXT("the cafe shut"), Shops->IsOpenNow(*Data, Shop));
	World.SettleAt(Away(*Data, Room, 2000.0));
	TestEqual(TEXT("a shut shop's room not grown 20 m off"), Rooms.StageOf(Room), EDreamCityRoomStage::None);

	// Set open by a game: grown and lit.
	Shops->SetShopState(*Data, Shop, EDreamCityShopState::Open);
	World.SettleAt(Away(*Data, Room, 2000.0));
	TestEqual(TEXT("set open: grown"), Rooms.StageOf(Room), EDreamCityRoomStage::Shown);
	TestTrue(TEXT("and lit"), Rooms.IsLit(Room) && Rooms.LightOf(Room) && Rooms.LightOf(Room)->IsVisible());

	// Shut again with nobody in it: kept, dark, till left behind; not grown again while shut.
	Shops->SetShopState(*Data, Shop, EDreamCityShopState::Auto);
	World.SettleAt(Away(*Data, Room, 2000.0));
	TestEqual(TEXT("shut again: kept where it is near"), Rooms.StageOf(Room), EDreamCityRoomStage::Shown);
	TestFalse(TEXT("but dark"), Rooms.IsLit(Room) || (Rooms.LightOf(Room) && Rooms.LightOf(Room)->IsVisible()));
	TestFalse(TEXT("not held open: nobody in it"), Shops->IsHeldOpen(Shop));
	World.SettleAt(Away(*Data, Room, 5000.0));
	TestEqual(TEXT("let go past 45 m"), Rooms.StageOf(Room), EDreamCityRoomStage::None);
	World.SettleAt(Away(*Data, Room, 2000.0));
	TestEqual(TEXT("not grown again while shut"), Rooms.StageOf(Room), EDreamCityRoomStage::None);

	// Broken into while shut: grown however shut, and dark.
	TestTrue(TEXT("its door broken open"), Rooms.AskFor(Data->Rooms[Room].Doors[0]));
	World.SettleAt(Away(*Data, Room, 2000.0));
	TestEqual(TEXT("broken into: grown"), Rooms.StageOf(Room), EDreamCityRoomStage::Shown);
	TestFalse(TEXT("and dark"), Rooms.IsLit(Room));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteriorHoldTest, "DreamCity.Interior.Runtime.AShopShutWithAPlayerInItsRoomIsHeldOpenTillTheyLeave",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteriorHoldTest::RunTest(const FString& Parameters)
{
	UDreamCityData* Data = Island(*this);
	const int32 Room = Data ? RoomOf(*Data, TEXT("Cafe")) : INDEX_NONE;
	if (!TestTrue(TEXT("a cafe of the island's"), Room != INDEX_NONE))
	{
		return false;
	}
	FRoomWorld World(*Data);
	UDreamCityInteriorComponent& Rooms = *World.Rooms;
	UDreamCityShopsSubsystem* Shops = UDreamCityShopsSubsystem::Get(&World.World.Get());
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(&World.World.Get());
	if (!TestNotNull(TEXT("the world's shops"), Shops) || !TestNotNull(TEXT("the world's interaction"), Interaction))
	{
		return false;
	}
	const FDreamCityRoom& Of = Data->Rooms[Room];
	const FVector Inside(DreamCity::Polygon::Centroid(Of.Outline()), Of.Base + 90.0);

	// A player in the cafe at noon; then it shuts.
	World.SettleAt(Away(*Data, Room, 2000.0));
	Rooms.SetPlayerPoints({ Inside });
	Rooms.Update();
	TestFalse(TEXT("open: not held"), Shops->IsHeldOpen(Of.Shop));
	World.HourIs(23.5f);
	Rooms.Update();
	TestTrue(TEXT("shut with a player in it: held open"), Rooms.IsHolding(Room) && Shops->IsHeldOpen(Of.Shop));
	TestTrue(TEXT("and lit"), Rooms.IsLit(Room));

	// Its door: locked from outside, open from inside, as the layers have it together.
	const int32 Item = Interaction->DoorItemOf(*Data, Of.Doors[0]);
	if (Item != INDEX_NONE)
	{
		const FDreamCitySpotUser Player = FDreamCitySpotUser::OfPlayer(0);
		TestEqual(TEXT("its door locked from outside"), Interaction->IsDoorLocked(*Data, Item, Player, EDreamCityDoorSide::Outside), EDreamCityDoorAccess::Locked);
		TestEqual(TEXT("and open from inside"), Interaction->IsDoorLocked(*Data, Item, Player, EDreamCityDoorSide::Inside), EDreamCityDoorAccess::Open);
	}
	else
	{
		AddInfo(TEXT("the cafe's door is no door of the interaction's: its locks not asked"));
	}

	// Kept while the player is in it, however far the viewers look from; let go once they leave.
	World.SettleAt(Away(*Data, Room, 1.0e6));
	TestEqual(TEXT("kept with a player in it"), Rooms.StageOf(Room), EDreamCityRoomStage::Shown);
	Rooms.SetPlayerPoints({});
	World.SettleAt(Away(*Data, Room, 1.0e6));
	TestFalse(TEXT("they left: let go of"), Shops->IsHeldOpen(Of.Shop));
	TestEqual(TEXT("and the room let go"), Rooms.StageOf(Room), EDreamCityRoomStage::None);

	// Held again, then a new round: let go of.
	Shops->SetShopState(*Data, Of.Shop, EDreamCityShopState::Open);
	World.SettleAt(Away(*Data, Room, 2000.0));
	Shops->SetShopState(*Data, Of.Shop, EDreamCityShopState::Auto);
	Rooms.SetPlayerPoints({ Inside });
	Rooms.Update();
	TestTrue(TEXT("held again"), Shops->IsHeldOpen(Of.Shop));
	if (UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(&World.World.Get()))
	{
		FDreamCityAgentEvent Event;
		Event.Tag = DreamCity::Tags::RoundReset;
		Agents->Tell(Event);
		TestFalse(TEXT("a new round: let go of"), Shops->IsHeldOpen(Of.Shop));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteriorBackDoorTest, "DreamCity.Interior.Runtime.AShopsDoorsBehindItsRoomLetNobodyIn",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteriorBackDoorTest::RunTest(const FString& Parameters)
{
	UDreamCityData* Data = Island(*this);
	if (!Data)
	{
		return false;
	}
	// A room of the island's with a door of its shop's behind it.
	int32 Room = INDEX_NONE;
	int32 Behind = INDEX_NONE;
	for (int32 Each = 0; Each < Data->Rooms.Num() && Behind == INDEX_NONE; ++Each)
	{
		const FDreamCityShop* Shop = DreamCity::Life::FindShop(*Data, Data->Rooms[Each].Shop);
		for (int32 Door = 0; Shop && Door < Shop->Doors.Num() && Behind == INDEX_NONE; ++Door)
		{
			if (!Data->Rooms[Each].Doors.Contains(Shop->Doors[Door]))
			{
				Room = Each;
				Behind = Shop->Doors[Door];
			}
		}
	}
	if (!TestTrue(TEXT("a shop of the island's with a door behind its room"), Behind != INDEX_NONE))
	{
		return false;
	}
	FRoomWorld World(*Data);
	UDreamCityInteriorComponent& Rooms = *World.Rooms;
	const auto Ask = [&](const int32 Connection, const EDreamCityDoorSide Side, const FDreamCitySpotUser& User = FDreamCitySpotUser())
	{
		FDreamCityDoorQuery Query;
		Query.City = Data;
		Query.Connection = Connection;
		Query.Kind = EDreamCityDoorKind::Shop;
		Query.Side = Side;
		Query.User = User;
		return Rooms.AccessOf(Query);
	};
	TestTrue(TEXT("the door behind it locked from outside"), Ask(Behind, EDreamCityDoorSide::Outside) == TOptional<EDreamCityDoorAccess>(EDreamCityDoorAccess::Locked));
	// To a player, and to someone of no crowd's -- no shop's staff at work: locked still.
	TestTrue(TEXT("to a player"), Ask(Behind, EDreamCityDoorSide::Outside, FDreamCitySpotUser::OfPlayer(0)) == TOptional<EDreamCityDoorAccess>(EDreamCityDoorAccess::Locked));
	TestTrue(TEXT("to someone not at work there"), Ask(Behind, EDreamCityDoorSide::Outside, FDreamCitySpotUser::OfPerson(GetTransientPackage(), 1)) == TOptional<EDreamCityDoorAccess>(EDreamCityDoorAccess::Locked));
	TestFalse(TEXT("nothing said from inside"), Ask(Behind, EDreamCityDoorSide::Inside).IsSet());
	TestFalse(TEXT("nothing said of its room's own door"), Ask(Data->Rooms[Room].Doors[0], EDreamCityDoorSide::Outside).IsSet());
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(&World.World.Get());
	const int32 Item = Interaction ? Interaction->DoorItemOf(*Data, Behind) : INDEX_NONE;
	if (Item != INDEX_NONE)
	{
		EDreamCityDoorLayer SaidBy = EDreamCityDoorLayer::Default;
		TestEqual(TEXT("locked, as the layers have it together"), Interaction->IsDoorLocked(*Data, Item, FDreamCitySpotUser(), EDreamCityDoorSide::Outside, &SaidBy), EDreamCityDoorAccess::Locked);
		TestEqual(TEXT("said by the interiors"), SaidBy, EDreamCityDoorLayer::Interior);
	}

	// Its staff at work (UDreamCityShopsSubsystem::IsOnShift), as a crowd stands them behind its counter with its room drawn:
	// nothing said to them, and let in as the layers have it together.
	World.SettleAt(Away(*Data, Room, 2000.0));
	AActor* Holder = World.World.Get().SpawnActor<AActor>();
	UDreamCityCrowdComponent* Crowd = NewObject<UDreamCityCrowdComponent>(Holder);
	Crowd->City = Data;
	Crowd->bActors = false;
	Crowd->MaxPeople = 20;
	FDreamCityViewer Viewer;
	Viewer.Location = Away(*Data, Room, 2000.0) + FVector(0.0, 0.0, 170.0);
	Viewer.Forward = FVector::ForwardVector;
	Viewer.HalfFieldOfView = FMath::DegreesToRadians(45.0);
	Crowd->SetViewers({ Viewer });
	Holder->SetRootComponent(Crowd);
	Crowd->RegisterComponent();
	for (int32 Frame = 0; Frame < 100; ++Frame)
	{
		Crowd->TickComponent(0.1f, LEVELTICK_All, nullptr);
	}
	const FDreamCityShopId& Shop = Data->Rooms[Room].Shop;
	const TArray<int32> Staff = Crowd->GetStaffAtCounters();
	const int32* AtWork = Staff.FindByPredicate([Crowd, &Shop](const int32 Number) { return Crowd->IsOnShift(Number, Shop, 12.0); });
	if (TestNotNull(*FString::Printf(TEXT("someone of its staff behind its counter (%d there)"), Staff.Num()), AtWork))
	{
		const FDreamCitySpotUser Them = FDreamCitySpotUser::OfPerson(Crowd, *AtWork);
		TestFalse(TEXT("nothing said to its staff at work from outside"), Ask(Behind, EDreamCityDoorSide::Outside, Them).IsSet());
		if (Item != INDEX_NONE)
		{
			TestNotEqual(TEXT("not locked to them, as the layers have it together"), Interaction->IsDoorLocked(*Data, Item, Them, EDreamCityDoorSide::Outside), EDreamCityDoorAccess::Locked);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteriorRoundTest, "DreamCity.Interior.Runtime.ANewRoundLetsEveryRoomGo",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteriorRoundTest::RunTest(const FString& Parameters)
{
	UDreamCityData* Data = Island(*this);
	const int32 Room = Data ? RoomOf(*Data, TEXT("Cafe")) : INDEX_NONE;
	if (!TestTrue(TEXT("a cafe of the island's"), Room != INDEX_NONE))
	{
		return false;
	}
	FRoomWorld World(*Data);
	UDreamCityInteriorComponent& Rooms = *World.Rooms;
	Rooms.EnterRadius = 1.0e7f;
	Rooms.LeaveRadius = 1.0e7f;
	World.SettleAt(Away(*Data, Room, 2000.0));
	TestTrue(TEXT("rooms shown"), !Rooms.RoomsAt(EDreamCityRoomStage::Shown).IsEmpty());
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(&World.World.Get());
	if (TestNotNull(TEXT("the world's agents"), Agents))
	{
		FDreamCityAgentEvent Event;
		Event.Tag = DreamCity::Tags::RoundReset;
		Agents->Tell(Event);
		TestTrue(TEXT("every room let go"), Rooms.RoomsAt(EDreamCityRoomStage::Shown).IsEmpty() && Rooms.RoomsAt(EDreamCityRoomStage::Growing).IsEmpty());
	}
	return true;
}
}

#endif
