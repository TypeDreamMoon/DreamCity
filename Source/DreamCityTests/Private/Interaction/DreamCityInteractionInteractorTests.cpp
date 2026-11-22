// Copyright DreamMoon. All Rights Reserved.

// What a player is before: the seat in front of them, from their side, none behind -- of a city whose points nothing else has
// brought in yet; reserved for them as they interact, in use as they sit, and told gone as its bench is knocked over. What
// they may carry in front of them, picked up, put down before them and thrown.

#include "Components/SceneComponent.h"
#include "DreamCityActor.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityCarryFixture.h"
#include "DreamCityDoorFixture.h"
#include "DreamCityInteractionFixture.h"
#include "DreamCityInteractionSubsystem.h"
#include "DreamCityInteractorComponent.h"
#include "DreamCityPieceActor.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityInteractionInteractorTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractInteractorTest, "DreamCity.Interact.Interactor.APlayerSitsWhereTheyFaceAndIsToldWhenItGoes",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractInteractorTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this));
	if (!Data)
	{
		return false;
	}
	DreamCityTests::FPhysicsWorld World;
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(&World.Get());
	if (!TestNotNull(TEXT("the world's interaction"), Interaction))
	{
		return false;
	}
	// Only a city actor of the world: its points come in as the player first looks, no crowd nor interaction component of its.
	ADreamCityActor* CityActor = World.Get().SpawnActor<ADreamCityActor>();
	CityActor->City = Data.Get();

	// A bench of the city's as made, and its first seat: the player 1.2 m in front of it, on the ground, facing it.
	const FDreamCityInteractionData& Used = Data->Interaction;
	const int32 BenchTemplate = Used.Templates.IndexOfByPredicate([](const FDreamCityInteractionTemplate& Each) { return Each.Slot == TEXT("Bench"); });
	int32 Bench = INDEX_NONE;
	for (int32 Item = 0; Item < Used.Items.Num() && BenchTemplate != INDEX_NONE && Bench == INDEX_NONE; ++Item)
	{
		Bench = Used.Items.Templates[Item] == BenchTemplate && FVector(Used.Items.Scales[Item]).Equals(FVector::OneVector, 1e-3) ? Item : INDEX_NONE;
	}
	if (!TestTrue(TEXT("a bench"), Bench != INDEX_NONE))
	{
		return false;
	}
	const FDreamCitySpot Seat = DreamCityTests::Interaction::SpotsOf(*Data, Bench)[0];
	const FVector Front = Seat.Enter[0].GetSafeNormal2D();
	const FVector Ground = Seat.Transform.GetLocation() - FVector(0.0, 0.0, 46.0);
	AActor* Player = World.Get().SpawnActor<AActor>();
	USceneComponent* Root = NewObject<USceneComponent>(Player, TEXT("Root"));
	Player->SetRootComponent(Root);
	Root->RegisterComponent();
	Player->SetActorLocationAndRotation(Ground + Front * 120.0, FRotationMatrix::MakeFromX(-Front).Rotator());
	UDreamCityInteractorComponent* Interactor = NewObject<UDreamCityInteractorComponent>(Player, TEXT("Interactor"));
	Interactor->RegisterComponent();

	Interactor->LookForFocus();
	FDreamCitySpotFocus Focus;
	TestTrue(TEXT("a seat in focus"), Interactor->GetFocus(Focus) && Focus.Kind == DreamCity::Interaction::Seat);
	TestTrue(TEXT("the one in front"), Focus.Point.GetLocation().Equals(Seat.Transform.GetLocation(), 1.0));
	TestTrue(TEXT("come to from the player's side, on their ground, facing it"), Focus.Entry.GetLocation().Equals(Ground + Front * 72.5, 1.0)
		&& FVector::DotProduct(Focus.Entry.GetRotation().GetForwardVector(), -Front) > 0.99);
	TestTrue(FString::Printf(TEXT("its height (%.1f)"), Focus.Height), FMath::IsNearlyEqual(Focus.Height, 46.0f, 1.0f));

	// Turned away, nothing in focus; back, the seat again.
	Player->SetActorRotation(FRotationMatrix::MakeFromX(Front).Rotator());
	Interactor->LookForFocus();
	TestFalse(TEXT("none behind"), Interactor->GetFocus(Focus));
	Player->SetActorRotation(FRotationMatrix::MakeFromX(-Front).Rotator());
	Interactor->LookForFocus();

	// Interacting reserves it for the player, where to step and where to sit given; sat, in use.
	FTransform Entry;
	FTransform Point;
	TestTrue(TEXT("reserved"), Interactor->Interact(Entry, Point));
	TestTrue(TEXT("where to sit"), Point.GetLocation().Equals(Seat.Transform.GetLocation(), 1.0));
	FDreamCitySpotFocus Held;
	TestTrue(TEXT("held"), Interactor->GetHeld(Held));
	const FDreamCityOccupant* Holder = Interaction->FindHolder(Held.Spot);
	TestTrue(TEXT("by the player"), Holder && Holder->User == FDreamCitySpotUser::OfPlayer(0) && Holder->State == EDreamCitySpotState::Reserved);
	TestTrue(TEXT("sat"), Interactor->Occupy() && Interaction->StateOf(Held.Spot) == EDreamCitySpotState::Used);
	Interactor->LookForFocus();
	TestTrue(TEXT("their own seat still in focus"), Interactor->GetFocus(Focus) && Focus.Spot == Held.Spot);

	// The bench knocked over: no longer theirs, and nothing in focus there.
	Interaction->SetPieceOff(*Data, Bench, 1, true);
	TestFalse(TEXT("held no more"), Interactor->GetHeld(Held));
	Interactor->LookForFocus();
	TestFalse(TEXT("none of a bench knocked over"), Interactor->GetFocus(Focus) && Focus.Spot.Item == Bench);
	Interaction->SetPieceOff(*Data, Bench, 1, false);

	// Let go.
	Interactor->LookForFocus();
	Interactor->Interact(Entry, Point);
	Interactor->Release();
	TestTrue(TEXT("let go"), !Interactor->GetHeld(Held) && Interaction->GetOccupancy().Num() == 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractInteractorDoorTest, "DreamCity.Interact.Interactor.APlayerOpensTheDoorBeforeThemAndShutsItAgain",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractInteractorDoorTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Doors::BakeDoorTown(*this));
	if (!Data)
	{
		return false;
	}
	DreamCityTests::FPhysicsWorld World;
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(&World.Get());
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(&World.Get());
	const TArray<int32> Shops = DreamCityTests::Doors::ItemsOf(*Data, TEXT("Door"));
	const TArray<int32> Gates = DreamCityTests::Doors::ItemsOf(*Data, TEXT("Gate"));
	if (!TestTrue(TEXT("its doors, the world's interaction"), Interaction && Agents && !Shops.IsEmpty() && !Gates.IsEmpty()))
	{
		return false;
	}
	ADreamCityActor* CityActor = World.Get().SpawnActor<ADreamCityActor>();
	CityActor->City = Data.Get();
	CityActor->Redraw();
	Agents->SetHourOfDay(12.0f);

	// The player before a shop's door, outside it, facing it.
	const auto Before = [&](const int32 Item)
	{
		const TArray<FDreamCitySpot> Spots = DreamCityTests::Interaction::SpotsOf(*Data, Item);
		const FDreamCitySpot* Way = Spots.FindByPredicate([](const FDreamCitySpot& Spot) { return Spot.Point && Spot.Point->Tags.Contains(TEXT("door")); });
		return Way ? *Way : FDreamCitySpot();
	};
	const FDreamCitySpot Way = Before(Shops[0]);
	if (!TestTrue(TEXT("its way through outside"), Way.Item == Shops[0]))
	{
		return false;
	}
	const FVector Facing = Way.Transform.GetUnitAxis(EAxis::X).GetSafeNormal2D();
	AActor* Player = World.Get().SpawnActor<AActor>();
	USceneComponent* Root = NewObject<USceneComponent>(Player, TEXT("Root"));
	Player->SetRootComponent(Root);
	Root->RegisterComponent();
	Player->SetActorLocationAndRotation(Way.Transform.GetLocation() - Facing * 30.0, FRotationMatrix::MakeFromX(Facing).Rotator());
	UDreamCityInteractorComponent* Interactor = NewObject<UDreamCityInteractorComponent>(Player, TEXT("Interactor"));
	Interactor->RegisterComponent();
	Interactor->LookForFocus();
	FDreamCitySpotFocus Focus;
	TestTrue(TEXT("its way through in focus"), Interactor->GetFocus(Focus) && Focus.Spot.Item == Shops[0] && Focus.Tags.Contains(TEXT("door")));
	TestEqual(TEXT("outside"), Interaction->DoorSideOf(*Data, Focus.Spot.Item, Focus.Spot.Point), EDreamCityDoorSide::Outside);

	// Interacting opens it away from them, holding nothing; again, shuts it.
	FTransform Entry;
	FTransform Point;
	TestTrue(TEXT("opened"), Interactor->Interact(Entry, Point));
	FDreamCitySpotFocus Held;
	TestTrue(TEXT("nothing held"), !Interactor->GetHeld(Held) && Interaction->GetOccupancy().Num() == 0);
	for (int32 Step = 0; Step < 20; ++Step)
	{
		World.Tick(0.05f);
	}
	TestEqual(TEXT("open into its face, away from them"), Interaction->DoorOpenOf(*Data, Shops[0]), -1.0f);
	Interactor->LookForFocus();
	TestTrue(TEXT("shut again"), Interactor->Interact(Entry, Point));
	for (int32 Step = 0; Step < 20; ++Step)
	{
		World.Tick(0.05f);
	}
	TestEqual(TEXT("shut"), Interaction->DoorOpenOf(*Data, Shops[0]), 0.0f);

	// A home's gate kept shut to them: false.
	const FDreamCitySpot Gate = Before(Gates[0]);
	const FVector GateFacing = Gate.Transform.GetUnitAxis(EAxis::X).GetSafeNormal2D();
	Player->SetActorLocationAndRotation(Gate.Transform.GetLocation() - GateFacing * 30.0, FRotationMatrix::MakeFromX(GateFacing).Rotator());
	Interactor->LookForFocus();
	TestTrue(TEXT("the gate in focus"), Interactor->GetFocus(Focus) && Focus.Spot.Item == Gates[0]);
	TestFalse(TEXT("kept shut to them"), Interactor->Interact(Entry, Point));
	TestEqual(TEXT("shut still"), Interaction->DoorOpenOf(*Data, Gates[0]), 0.0f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractInteractorCarryTest, "DreamCity.Interact.Interactor.APlayerPicksUpWhatIsBeforeThemPutsItDownAndThrowsIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractInteractorCarryTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests::Carry;
	const TStrongObjectPtr<UDreamCityData> Data(BakeCarryTown(*this));
	const TArray<int32> Cartons = Data ? LoneCartons(*Data) : TArray<int32>();
	if (!TestTrue(TEXT("a carton of the town's"), !Cartons.IsEmpty()))
	{
		return false;
	}
	FTown Town(*Data);
	const FDreamCityInteractionItems& Items = Data->Interaction.Items;
	const int32 Carton = Cartons[0];
	const FDreamCityId Piece = Items.Pieces[Carton];
	const FVector Middle = Items.TransformOf(Carton).GetLocation();
	// The row the things of the walk stand in, and across it: the player a metre to the side of the carton, on the ground it
	// stands on, facing it.
	int32 Next = INDEX_NONE;
	for (int32 Item = 0; Item < Items.Num(); ++Item)
	{
		if (Item != Carton && (Next == INDEX_NONE || FVector::DistSquared2D(FVector(Items.Locations[Item]), Middle) < FVector::DistSquared2D(FVector(Items.Locations[Next]), Middle)))
		{
			Next = Item;
		}
	}
	const FVector Along = (FVector(Items.Locations[Next]) - Middle).GetSafeNormal2D();
	const FVector Side = FVector::CrossProduct(Along, FVector::UpVector).GetSafeNormal();
	const FVector Ground = Middle - FVector(0.0, 0.0, 20.0);
	AActor* Player = Town.World.Get().SpawnActor<AActor>();
	USceneComponent* Root = NewObject<USceneComponent>(Player, TEXT("Root"));
	Player->SetRootComponent(Root);
	Root->RegisterComponent();
	Player->SetActorLocationAndRotation(Ground + Side * 100.0, FRotationMatrix::MakeFromX(-Side).Rotator());
	UDreamCityInteractorComponent* Interactor = NewObject<UDreamCityInteractorComponent>(Player, TEXT("Interactor"));
	Interactor->RegisterComponent();

	// The carton in focus, carried in both hands; none turned away.
	Interactor->LookForFocus();
	FDreamCityPieceFocus Focus;
	TestTrue(TEXT("the carton before them in focus, in both hands"), Interactor->GetPieceFocus(Focus) && Focus.Piece == Piece && Focus.Hands == 2);
	Player->SetActorRotation(FRotationMatrix::MakeFromX(Side).Rotator());
	Interactor->LookForFocus();
	TestFalse(TEXT("none behind"), Interactor->GetPieceFocus(Focus));
	Player->SetActorRotation(FRotationMatrix::MakeFromX(-Side).Rotator());
	Interactor->LookForFocus();

	// Picked up: held in front of them, a metre up; nothing else used with both hands full.
	TestTrue(TEXT("picked up"), Interactor->PickUp());
	FDreamCityPieceFocus Carried;
	TestTrue(TEXT("carried by the player"), Interactor->GetCarried(Carried) && Carried.Piece == Piece && Town.Interaction->IsCarried(*Data, Piece));
	const ADreamCityPieceActor* Body = Town.Interaction->FindPromoted(*Data, Piece);
	const FVector Held = Ground + Side * 100.0 - Side * 45.0 + FVector(0.0, 0.0, 100.0);
	TestTrue(TEXT("held in front of them, a metre up"), Body && FVector::Dist(Body->GetActorLocation(), Held) < 1.0);
	FTransform Entry;
	FTransform Point;
	TestFalse(TEXT("both hands full, nothing else used"), Interactor->Interact(Entry, Point));

	// Put down before them on the ground, turned as they face.
	TestTrue(TEXT("put down"), Interactor->PutDown());
	const FDreamCityPieceState* State = Town.Interaction->PieceStateOf(*Data, Piece);
	const FVector Before = Ground + Side * 100.0 - Side * 60.0;
	TestTrue(TEXT("on the ground before them"), State && State->Where == EDreamCityPieceWhere::Moved && FVector::Dist2D(State->Transform.GetLocation(), Before) < 1.0
		&& FMath::Abs(State->Transform.GetLocation().Z - Middle.Z) < 3.0);
	TestTrue(TEXT("turned as they face"), State && FMath::IsNearlyEqual(FRotator::NormalizeAxis(State->Transform.Rotator().Yaw - Player->GetActorRotation().Yaw), 0.0, 0.5));
	TestFalse(TEXT("carrying nothing"), Interactor->GetCarried(Carried));

	// Where it was put, in focus again; picked up and thrown ahead, it comes to rest where it falls.
	Interactor->LookForFocus();
	TestTrue(TEXT("in focus where it was put"), Interactor->GetPieceFocus(Focus) && Focus.Piece == Piece);
	TestTrue(TEXT("picked up again"), Interactor->PickUp());
	const ADreamCityPieceActor* Thrown = Town.Interaction->FindPromoted(*Data, Piece);
	const FVector From = Thrown ? Thrown->GetActorLocation() : FVector::ZeroVector;
	TestTrue(TEXT("thrown"), Interactor->ThrowCarried() && !Town.Interaction->IsCarried(*Data, Piece));
	Town.Tick(0.1);
	TestTrue(TEXT("flying ahead of them"), Thrown && FVector::DotProduct(Thrown->GetActorLocation() - From, -Side) > 30.0);
	Town.Tick(8.0);
	State = Town.Interaction->PieceStateOf(*Data, Piece);
	TestTrue(TEXT("come to rest, drawn where it lies"), State && State->Where == EDreamCityPieceWhere::Moved && Town.Interaction->NumPromoted() == 0);
	return true;
}
}

#endif
