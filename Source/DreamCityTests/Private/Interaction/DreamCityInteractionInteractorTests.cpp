// Copyright DreamMoon. All Rights Reserved.

// What a player is before: the seat in front of them, from their side, none behind -- of a city whose points nothing else has
// brought in yet; reserved for them as they interact, in use as they sit, and told gone as its bench is knocked over.

#include "Components/SceneComponent.h"
#include "DreamCityActor.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityDoorFixture.h"
#include "DreamCityInteractionFixture.h"
#include "DreamCityInteractionSubsystem.h"
#include "DreamCityInteractorComponent.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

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

#endif
