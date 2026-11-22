// Copyright DreamMoon. All Rights Reserved.

// What of a city moves, marked on its navigation as the game runs: for each cell drawn, the pieces standing in the way where
// they stand, and the doorways of its swinging and sliding doors by what each lets the public through -- a locked door's as
// locked, an open door's not at all, a curtain's never -- made again as a door is told changed, and gone with its cell.

#include "Components/SceneComponent.h"
#include "DreamCityActor.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityDoorLocks.h"
#include "DreamCityInteraction.h"
#include "DreamCityInteractionSubsystem.h"
#include "DreamCityNavigation.h"
#include "DreamCityNavigationRuntime.h"
#include "DreamCityNoWays.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Interaction/DreamCityCarryFixture.h"
#include "Interaction/DreamCityDoorFixture.h"
#include "Misc/AutomationTest.h"
#include "NavAreas/NavArea_Null.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UObjectIterator.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityNavRuntimeTests
{
	/** The marks of the world's drawn cells. */
	TArray<FDreamCityRuntimeNavMark> MarksIn(const UWorld& World)
	{
		TArray<FDreamCityRuntimeNavMark> Out;
		for (const UDreamCityRuntimeNavComponent* Component : TObjectRange<UDreamCityRuntimeNavComponent>())
		{
			if (Component->GetWorld() == &World && Component->IsRegistered())
			{
				Out.Append(Component->Marks);
			}
		}
		return Out;
	}

	/** Whether each element of the world's drawn cells marks with one area alone, and is part of the navigation only where it
	 *  marks anything. */
	bool OneAreaEach(const UWorld& World)
	{
		for (const UDreamCityRuntimeNavComponent* Component : TObjectRange<UDreamCityRuntimeNavComponent>())
		{
			if (Component->GetWorld() != &World || !Component->IsRegistered())
			{
				continue;
			}
			if (Component->IsNavigationRelevant() == Component->Marks.IsEmpty())
			{
				return false;
			}
			for (const FDreamCityRuntimeNavMark& Mark : Component->Marks)
			{
				if (Mark.Area != Component->Marks[0].Area)
				{
					return false;
				}
			}
		}
		return true;
	}

	int32 CountOf(TConstArrayView<FDreamCityRuntimeNavMark> Marks, const UClass* Area)
	{
		int32 Count = 0;
		for (const FDreamCityRuntimeNavMark& Mark : Marks)
		{
			Count += Mark.Area.Get() == Area ? 1 : 0;
		}
		return Count;
	}

	/** Whether a mark of Area covers the middle of a door's way through. */
	bool Covers(TConstArrayView<FDreamCityRuntimeNavMark> Marks, const UClass* Area, const FDreamCityDoorWay& Way)
	{
		const FVector Middle = (Way.Outside + Way.Inside) * 0.5;
		for (const FDreamCityRuntimeNavMark& Mark : Marks)
		{
			FBox2D Box(ForceInit);
			for (const FVector2D& Point : Mark.Points)
			{
				Box += Point;
			}
			if (Mark.Area.Get() == Area && Box.ExpandBy(1.0).IsInside(FVector2D(Middle)) && Middle.Z >= Mark.MinZ && Middle.Z <= Mark.MaxZ)
			{
				return true;
			}
		}
		return false;
	}

	void Tick(DreamCityTests::FPhysicsWorld& World, const double Seconds)
	{
		for (double Done = 0.0; Done < Seconds; Done += 0.05)
		{
			World.Tick(0.05f);
		}
	}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNavRuntimeDoorsTest, "DreamCity.Navigation.Runtime.EachDrawnCellMarksItsObstaclesAndItsDoorwaysByTheirDoors",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityNavRuntimeDoorsTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Doors::BakeDoorTown(*this));
	if (!Data)
	{
		return false;
	}
	DreamCityTests::FPhysicsWorld World;
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(&World.Get());
	UDreamCityNavigationSubsystem* Navigation = UDreamCityNavigationSubsystem::Get(&World.Get());
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(&World.Get());
	if (!TestTrue(TEXT("the world's interaction and navigation"), Interaction && Navigation && Agents))
	{
		return false;
	}
	Agents->SetHourOfDay(12.0f);
	ADreamCityActor* CityActor = World.Get().SpawnActor<ADreamCityActor>();
	CityActor->City = Data.Get();
	CityActor->Redraw();

	const TArray<int32> Shops = DreamCityTests::Doors::ItemsOf(*Data, TEXT("Door"));
	const TArray<int32> Curtains = DreamCityTests::Doors::ItemsOf(*Data, TEXT("Noren"));
	TArray<int32> Doors = Shops;
	Doors.Append(DreamCityTests::Doors::ItemsOf(*Data, TEXT("Gate")));
	Doors.Append(DreamCityTests::Doors::ItemsOf(*Data, TEXT("Slider")));
	if (!TestTrue(TEXT("the town's doors and curtains"), !Shops.IsEmpty() && !Curtains.IsEmpty()))
	{
		return false;
	}
	const UClass* DoorArea = UDreamCityNavAreaDoor::StaticClass();
	const UClass* LockedArea = UDreamCityNavAreaDoorLocked::StaticClass();
	const UClass* NullArea = UNavArea_Null::StaticClass();

	// Each door by what it lets the public through now; a curtain none.
	int32 Open = 0;
	int32 Locked = 0;
	int32 NotReady = 0;
	for (const int32 Door : Doors)
	{
		const EDreamCityDoorAccess Access = Interaction->IsDoorLocked(*Data, Door);
		Open += Access == EDreamCityDoorAccess::Open ? 1 : 0;
		Locked += Access == EDreamCityDoorAccess::Locked ? 1 : 0;
		NotReady += Access == EDreamCityDoorAccess::NotReady ? 1 : 0;
	}
	// Each door once, by the cell that draws it; nothing of the town -- its machines and bins neither react nor are carried
	// -- in the way.
	TArray<FDreamCityRuntimeNavMark> Marks = MarksIn(World.Get());
	TestEqual(TEXT("an open door's doorway as a door"), CountOf(Marks, DoorArea), Open);
	TestEqual(TEXT("a locked door's as locked"), CountOf(Marks, LockedArea), Locked);
	TestEqual(TEXT("a door not ready by nothing"), CountOf(Marks, NullArea), NotReady);
	TestTrue(TEXT("some door open to the public at noon"), Open > 0);
	TestEqual(TEXT("no doorway marked for a curtain"), Marks.Num(), Open + Locked + NotReady);
	TestTrue(TEXT("an element an area, as the engine orders them"), OneAreaEach(World.Get()));

	// A shop's door locked by a game: its doorway marked locked once the navigation asks again, a frame on.
	const int32 Shop = Shops[0];
	FDreamCityDoorWay Way;
	if (!TestTrue(TEXT("the shop door's way through"), Interaction->DoorWay(*Data, Shop, Way) && Interaction->IsDoorLocked(*Data, Shop) == EDreamCityDoorAccess::Open))
	{
		return false;
	}
	TestTrue(TEXT("its doorway a door's"), Covers(Marks, DoorArea, Way));
	TestTrue(TEXT("locked by a game"), Interaction->SetDoorAccess(*Data, Shop, EDreamCityDoorAccess::Locked, TEXT("Test")));
	TestTrue(TEXT("waiting to be asked"), Navigation->DoorsWaiting() > 0);
	Tick(World, 0.05);
	Marks = MarksIn(World.Get());
	TestEqual(TEXT("asked within a frame"), Navigation->DoorsWaiting(), 0);
	TestTrue(TEXT("its doorway locked"), Covers(Marks, LockedArea, Way) && !Covers(Marks, DoorArea, Way));
	TestEqual(TEXT("one door fewer open"), CountOf(Marks, DoorArea), Open - 1);
	TestTrue(TEXT("a locked door's doorway in an element of locked doors"), OneAreaEach(World.Get()));
	TestTrue(TEXT("let be again"), Interaction->SetDoorAccess(*Data, Shop, TOptional<EDreamCityDoorAccess>(), TEXT("Test")));
	Tick(World, 0.05);
	TestTrue(TEXT("a door's again"), Covers(MarksIn(World.Get()), DoorArea, Way));

	// Opened: its doorway marked by nothing once it stands open, a door's again once it shuts of itself.
	TestTrue(TEXT("opened"), Interaction->OpenDoor(*Data, Shop, FDreamCitySpotUser::OfPlayer(0), EDreamCityDoorSide::Outside));
	Tick(World, 0.8);
	Marks = MarksIn(World.Get());
	TestTrue(TEXT("open, its doorway unmarked"), !Covers(Marks, DoorArea, Way) && !Covers(Marks, LockedArea, Way));
	TestEqual(TEXT("the rest as they were"), CountOf(Marks, DoorArea), Open - 1);
	Tick(World, 3.0);
	TestEqual(TEXT("shut of itself"), Interaction->DoorOpenOf(*Data, Shop), 0.0f);
	TestTrue(TEXT("shut, a door's again"), Covers(MarksIn(World.Get()), DoorArea, Way));

	// Its cells gone with the city's drawing.
	CityActor->City = nullptr;
	CityActor->Redraw();
	TestEqual(TEXT("nothing marked once nothing is drawn"), MarksIn(World.Get()).Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNavRuntimeObstaclesTest, "DreamCity.Navigation.Runtime.APieceInTheWayIsMarkedWhereItStandsAndNotWhileCarried",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityNavRuntimeObstaclesTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests::Carry;
	const TStrongObjectPtr<UDreamCityData> Data(BakeCarryTown(*this));
	const TArray<int32> Cartons = Data ? LoneCartons(*Data) : TArray<int32>();
	if (!TestTrue(TEXT("a carton of the town's"), !Cartons.IsEmpty()))
	{
		return false;
	}
	FTown Town(*Data);
	const UClass* NullArea = UNavArea_Null::StaticClass();
	const FDreamCityInteractionItems& Items = Data->Interaction.Items;
	const FDreamCityId Carton = Items.Pieces[Cartons[0]];
	const FTransform Baked = Items.TransformOf(Cartons[0]);
	const FBox Box = DreamCity::Interaction::WorldBox(Data->Interaction, Cartons[0]);
	// Whether a mark of nothing stands over a place, from above the ground to the top of the box there.
	const auto MarkedAt = [&](const FVector& At)
	{
		for (const FDreamCityRuntimeNavMark& Mark : MarksIn(Town.World.Get()))
		{
			FBox2D Plan(ForceInit);
			for (const FVector2D& Point : Mark.Points)
			{
				Plan += Point;
			}
			if (Mark.Area.Get() == NullArea && Plan.IsInside(FVector2D(At)) && Mark.MinZ <= At.Z && Mark.MaxZ >= At.Z)
			{
				return true;
			}
		}
		return false;
	};

	// Every piece in the way marked, a carton among them, grown round its box and down to the ground.
	int32 Obstacles = 0;
	Town.Interaction->ForEachObstacle(*Data, FBox(FVector(-1.0e6), FVector(1.0e6)), [&Obstacles](const FDreamCityId&, const FBox&) { ++Obstacles; });
	const TArray<FDreamCityRuntimeNavMark> Marks = MarksIn(Town.World.Get());
	TestTrue(TEXT("pieces in the way"), Obstacles > 0);
	// Where two cells' bounds overlap, a piece by both may be marked by each: the same nothing twice.
	TestTrue(TEXT("each marked by nothing"), CountOf(Marks, NullArea) >= Obstacles);
	TestTrue(TEXT("the carton where it was baked"), MarkedAt(Baked.GetLocation()));
	TestTrue(TEXT("past its side, by half an agent"), MarkedAt(FVector(Box.Max.X + DreamCity::Navigation::ObstacleGrow - 1.0, Box.GetCenter().Y, Box.Min.Z)));
	TestTrue(TEXT("under it, to the ground"), MarkedAt(FVector(Box.GetCenter().X, Box.GetCenter().Y, Box.Min.Z - DreamCity::Navigation::ObstacleDown + 1.0)));

	// Carried: in the way nowhere, at once; put down elsewhere, marked there and not where it was.
	USceneComponent* Hand = MakeHand(Town.World.Get(), Baked.GetLocation() + FVector(0.0, 0.0, 150.0));
	TestTrue(TEXT("carried"), Town.Interaction->Carry(*Data, Carton, FDreamCitySpotUser::OfPlayer(0), Hand));
	TestFalse(TEXT("carried, not marked where it was"), MarkedAt(Baked.GetLocation()));
	const FTransform Down(Baked.GetRotation(), Baked.GetLocation() + FVector(0.0, 400.0, 0.0));
	TestTrue(TEXT("put down"), Town.Interaction->Drop(*Data, Carton, Down));
	TestTrue(TEXT("put down, marked where it was put"), MarkedAt(Down.GetLocation()) && !MarkedAt(Baked.GetLocation()));
	TestTrue(TEXT("an element an area"), OneAreaEach(Town.World.Get()));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNavNoWaysTest, "DreamCity.Navigation.NoWays.AWayNotFoundIsKeptAWhileAndForgottenWhereTheNavigationChanges",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityNavNoWaysTest::RunTest(const FString& Parameters)
{
	// Each in the middle of its square.
	const FVector From(1250.0, 2250.0, 150.0);
	const FVector To(9250.0, 2250.0, 150.0);
	FDreamCityNoWays NoWays;
	TestFalse(TEXT("nothing known at first"), NoWays.Knows(From, To, 0.0));
	NoWays.Remember(From, To, 10.0);
	TestTrue(TEXT("known at once"), NoWays.Knows(From, To, 10.0));
	TestTrue(TEXT("from about the same place, for about the same place"), NoWays.Knows(From + FVector(20.0, -20.0, 10.0), To + FVector(-20.0, 20.0, 0.0), 11.0));
	TestFalse(TEXT("not the other way"), NoWays.Knows(To, From, 11.0));
	TestFalse(TEXT("not from a floor over it"), NoWays.Knows(From + FVector(0.0, 0.0, FDreamCityNoWays::Up * 2.0), To, 11.0));
	TestFalse(TEXT("forgotten in time"), NoWays.Knows(From, To, 10.0 + FDreamCityNoWays::KeepSeconds + 0.1));

	// The navigation changing far off forgets nothing; changing near either end, forgets it.
	NoWays.Remember(From, To, 20.0);
	NoWays.Forget(FBox::BuildAABB(FVector(80000.0, 2000.0, 100.0), FVector(200.0)), 15000.0);
	TestTrue(TEXT("kept as the navigation changes far off"), NoWays.Knows(From, To, 21.0));
	NoWays.Forget(FBox::BuildAABB(To + FVector(3000.0, 0.0, 0.0), FVector(200.0)), 15000.0);
	TestFalse(TEXT("forgotten as it changes near where it went"), NoWays.Knows(From, To, 21.0));

	// In a town: a piece moved as the game runs, its navigation's marks made again, and what was not found round it forgotten.
	using namespace DreamCityTests::Carry;
	const TStrongObjectPtr<UDreamCityData> Data(BakeCarryTown(*this));
	const TArray<int32> Cartons = Data ? LoneCartons(*Data) : TArray<int32>();
	if (!TestTrue(TEXT("a carton of the town's"), !Cartons.IsEmpty()))
	{
		return false;
	}
	FTown Town(*Data);
	UDreamCityNavigationSubsystem* Navigation = UDreamCityNavigationSubsystem::Get(&Town.World.Get());
	if (!TestNotNull(TEXT("the world's navigation"), Navigation))
	{
		return false;
	}
	const FDreamCityId Carton = Data->Interaction.Items.Pieces[Cartons[0]];
	const FVector At = FVector(Data->Interaction.Items.Locations[Cartons[0]]);
	FDreamCityNoWays Near;
	int32 Told = 0;
	const FDelegateHandle Hearing = Navigation->OnMarksChanged.AddLambda([&Near, &Told](const FBox& Where)
	{
		++Told;
		Near.Forget(Where, 1000.0);
	});
	Near.Remember(At + FVector(300.0, 0.0, 0.0), At + FVector(8000.0, 0.0, 0.0), 0.0);
	USceneComponent* Hand = MakeHand(Town.World.Get(), At + FVector(0.0, 0.0, 150.0));
	TestTrue(TEXT("carried"), Town.Interaction->Carry(*Data, Carton, FDreamCitySpotUser::OfPlayer(0), Hand));
	Navigation->OnMarksChanged.Remove(Hearing);
	TestTrue(TEXT("told where the marks changed"), Told > 0);
	TestFalse(TEXT("the way not found near it forgotten"), Near.Knows(At + FVector(300.0, 0.0, 0.0), At + FVector(8000.0, 0.0, 0.0), 0.5));
	return true;
}
}

#endif
