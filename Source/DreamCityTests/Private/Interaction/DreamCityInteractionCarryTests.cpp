// Copyright DreamMoon. All Rights Reserved.

// A city's pieces carried and put away: a piece put away is drawn nowhere, in the way nowhere, its points off, and a save keeps
// it so; put back, it is there again with its points. A carton carried goes with the hand, held by its grip, and is put down
// where it is set; a crate carried puts whoever sat on it off, and is not thrown; a cone thrown lies where it comes to rest; a
// piece put away is placed again anywhere; one carried by someone gone is put down where it is; one put down elsewhere stays
// there as cells come and go; a new round puts back what is carried, a save keeping it put down; and a carton taken from
// under another lets it fall; and what stands in the way is listed where it is now, nothing carried, going or put away.

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DreamCityCarryFixture.h"
#include "DreamCityPieceActor.h"
#include "DreamCityPieceStates.h"
#include "DreamCityRuntimeComponent.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityInteractionCarryTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractStowedStateTest, "DreamCity.Interact.Carry.APiecePutAwayIsDrawnNowhereItsPointsOff",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractStowedStateTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests::Carry;
	const TStrongObjectPtr<UDreamCityData> Data(BakeCarryTown(*this));
	const TArray<int32> Crates = Data ? ItemsOf(*Data, TEXT("Crate")) : TArray<int32>();
	if (!TestTrue(TEXT("a crate of the town's"), !Crates.IsEmpty()))
	{
		return false;
	}
	FTown Town(*Data);
	const int32 Crate = Crates[0];
	const FDreamCityId Piece = Data->Interaction.Items.Pieces[Crate];
	const FDreamCitySpotRef Seat = Town.Interaction->RefOf(*Data, Crate, 0);
	TArray<TPair<FBox, FBox>> Areas;
	Town.Interaction->OnAreaChanged.AddLambda([&Areas](const UDreamCityData&, const FBox& Before, const FBox& After) { Areas.Add({ Before, After }); });
	TestEqual(TEXT("its seat free"), Town.Interaction->StateOf(Seat), EDreamCitySpotState::Free);

	// Put away: drawn nowhere -- its instance hidden, nothing drawn moved -- in the way nowhere, its seat off.
	FDreamCityPieceState Stowed;
	Stowed.Where = EDreamCityPieceWhere::Stowed;
	Stowed.Off = DreamCity::Interaction::PieceOff::Taken;
	Stowed.Restore = EDreamCityPieceRestore::Round;
	Town.Interaction->SetPieceState(*Data, Piece, Stowed);
	TestTrue(TEXT("its instance hidden"), Town.IsHidden(*Data, Piece));
	TestEqual(TEXT("drawn nowhere else"), Town.Interaction->NumMovedDrawn(), 0);
	TestEqual(TEXT("its seat off"), Town.Interaction->StateOf(Seat), EDreamCitySpotState::Off);
	TestTrue(TEXT("told it stands nowhere now"), Areas.Num() == 1 && Areas[0].Key.IsValid && !Areas[0].Value.IsValid);

	// Kept by a save; put back, there again, its seat free; the save taken back, put away again.
	TArray<FDreamCityPieceStateSaved> Saved;
	Town.Interaction->CapturePieces(*Data, Saved);
	TestTrue(TEXT("kept put away by a save"), Saved.Num() == 1 && Saved[0].Piece == Piece && Saved[0].State.Where == EDreamCityPieceWhere::Stowed);
	TestTrue(TEXT("put back"), Town.Interaction->RestorePiece(*Data, Piece));
	TestFalse(TEXT("there again"), Town.IsHidden(*Data, Piece));
	TestEqual(TEXT("its seat free again"), Town.Interaction->StateOf(Seat), EDreamCitySpotState::Free);
	Town.Interaction->RestorePieces(*Data, Saved);
	const FDreamCityPieceState* Back = Town.Interaction->PieceStateOf(*Data, Piece);
	TestTrue(TEXT("put away again as the save had it"), Back && Back->Where == EDreamCityPieceWhere::Stowed && Town.IsHidden(*Data, Piece));
	TestEqual(TEXT("its seat off again as the save had it"), Town.Interaction->StateOf(Seat), EDreamCitySpotState::Off);

	// Carried, as a state says: in the way nowhere either.
	FDreamCityPieceState Held;
	Held.Where = EDreamCityPieceWhere::Held;
	Held.Holder = FDreamCitySpotUser::OfPlayer(0);
	Areas.Reset();
	const TArray<int32> Cartons = ItemsOf(*Data, TEXT("Carton"));
	if (!TestTrue(TEXT("a carton of the town's"), !Cartons.IsEmpty()))
	{
		return false;
	}
	Town.Interaction->SetPieceState(*Data, Data->Interaction.Items.Pieces[Cartons[0]], Held);
	TestTrue(TEXT("carried: told it stands nowhere on the ground"), Areas.Num() == 1 && Areas[0].Key.IsValid && !Areas[0].Value.IsValid);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractCarryTest, "DreamCity.Interact.Carry.ACartonCarriedGoesWithTheHandAndIsPutDownWhereSet",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractCarryTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests::Carry;
	const TStrongObjectPtr<UDreamCityData> Data(BakeCarryTown(*this));
	const TArray<int32> Cartons = Data ? LoneCartons(*Data) : TArray<int32>();
	const TArray<int32> Posts = Data ? ItemsOf(*Data, TEXT("Post")) : TArray<int32>();
	if (!TestTrue(TEXT("cartons and a post of the town's"), Cartons.Num() >= 2 && !Posts.IsEmpty()))
	{
		return false;
	}
	FTown Town(*Data);
	const FDreamCityInteractionItems& Items = Data->Interaction.Items;
	const int32 Carton = Cartons[0];
	const FDreamCityId Piece = Items.Pieces[Carton];
	const FTransform Baked = Items.TransformOf(Carton);
	const FDreamCitySpotUser Player = FDreamCitySpotUser::OfPlayer(0);
	TArray<TPair<FBox, FBox>> Areas;
	Town.Interaction->OnAreaChanged.AddLambda([&Areas](const UDreamCityData&, const FBox& Before, const FBox& After) { Areas.Add({ Before, After }); });
	USceneComponent* Hand = MakeHand(Town.World.Get(), Baked.GetLocation() + FVector(80.0, 0.0, 110.0));

	// Taken up: a body in the hand, its grip there; its original hidden, in the way nowhere, carried by the player.
	TestTrue(TEXT("carried"), Town.Interaction->Carry(*Data, Piece, Player, Hand));
	const FDreamCityPieceState* State = Town.Interaction->PieceStateOf(*Data, Piece);
	TestTrue(TEXT("held by the player"), State && State->Where == EDreamCityPieceWhere::Held && State->Holder == Player);
	TestTrue(TEXT("its original hidden"), Town.IsHidden(*Data, Piece));
	ADreamCityPieceActor* Body = Town.Interaction->FindPromoted(*Data, Piece);
	TestTrue(TEXT("a body of its own, in the hand"), Body && Body->IsHeld() && !Body->IsLoose());
	TestEqual(TEXT("told taken"), Town.CountOf(DreamCity::Tags::PieceTaken), 1);
	TestTrue(TEXT("told it stands nowhere on the ground"), Areas.Num() == 1 && Areas[0].Key.IsValid && !Areas[0].Value.IsValid);
	FDreamCitySpotUser Who;
	TestTrue(TEXT("said carried, by the player"), Town.Interaction->IsCarried(*Data, Piece, &Who) && Who == Player);
	TArray<TPair<const UDreamCityData*, FDreamCityId>> Carried;
	Town.Interaction->CarriedBy(Player, Carried);
	TestTrue(TEXT("what the player carries"), Carried.Num() == 1 && Carried[0].Value == Piece);
	const FDreamCityKitCarry* Carrying = Town.Interaction->CarryOf(*Data, Carton);
	const auto GripApart = [&]() { return Body && Carrying ? FVector::Dist(Body->GetActorTransform().TransformPosition(Carrying->Grip), Hand->GetComponentLocation()) : 1.0e9; };
	TestTrue(TEXT("held by its middle, at the hand"), GripApart() < 0.5);

	// Going with the hand, carried as long as it is -- not put back as a body wanted no more.
	Hand->GetOwner()->SetActorLocation(Hand->GetComponentLocation() + FVector(300.0, 200.0, 0.0));
	Town.Tick(3.0);
	TestTrue(TEXT("gone with the hand"), GripApart() < 0.5);
	TestTrue(TEXT("carried still"), Town.Interaction->NumPromoted() == 1 && Town.Interaction->IsCarried(*Data, Piece));

	// Put down where set: drawn there, moved, kept until a new round; told.
	const FTransform Down(FRotator(0.0, 30.0, 0.0), Baked.GetLocation() + FVector(0.0, 400.0, 0.0));
	TestTrue(TEXT("put down"), Town.Interaction->Drop(*Data, Piece, Down));
	State = Town.Interaction->PieceStateOf(*Data, Piece);
	TestTrue(TEXT("moved to where it was set"), State && State->Where == EDreamCityPieceWhere::Moved && State->Transform.Equals(Down, 0.01)
		&& State->Restore == EDreamCityPieceRestore::Round && !(State->Off & DreamCity::Interaction::PieceOff::Taken));
	TestTrue(TEXT("drawn there, its body put away"), Town.Interaction->NumPromoted() == 0 && Town.Interaction->NumMovedDrawn() == 1);
	TestEqual(TEXT("told moved"), Town.CountOf(DreamCity::Tags::PieceMoved), 1);
	TestTrue(TEXT("told it stands where it was set"), Areas.Num() == 2 && !Areas[1].Key.IsValid && Areas[1].Value.IsInsideOrOn(Down.GetLocation() + FVector(0.0, 0.0, 10.0)));
	TestFalse(TEXT("carried no more"), Town.Interaction->IsCarried(*Data, Piece));

	// Not carried: a post, which its kit says is not; one nobody carries put down; one the player carries taken by another.
	AddExpectedMessage(TEXT("DCI1015"), EAutomationExpectedMessageFlags::Contains, 3);
	TestFalse(TEXT("a post is not carried"), Town.Interaction->Carry(*Data, Items.Pieces[Posts[0]], Player, Hand));
	TestFalse(TEXT("nobody carries it to put down"), Town.Interaction->Drop(*Data, Piece, Down));
	const FDreamCityId Other = Items.Pieces[Cartons[1]];
	TestTrue(TEXT("another carried"), Town.Interaction->Carry(*Data, Other, Player, Hand));
	TestFalse(TEXT("not by a second player too"), Town.Interaction->Carry(*Data, Other, FDreamCitySpotUser::OfPlayer(1), Hand));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractCarryCrateTest, "DreamCity.Interact.Carry.ACrateCarriedPutsItsSitterOffAndIsNotThrown",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractCarryCrateTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests::Carry;
	const TStrongObjectPtr<UDreamCityData> Data(BakeCarryTown(*this));
	const TArray<int32> Crates = Data ? ItemsOf(*Data, TEXT("Crate")) : TArray<int32>();
	if (!TestTrue(TEXT("a crate of the town's"), !Crates.IsEmpty()))
	{
		return false;
	}
	FTown Town(*Data);
	const int32 Crate = Crates[0];
	const FDreamCityId Piece = Data->Interaction.Items.Pieces[Crate];
	const FTransform Baked = Data->Interaction.Items.TransformOf(Crate);
	const FDreamCitySpotRef Seat = Town.Interaction->RefOf(*Data, Crate, 0);
	const FDreamCitySpotUser Anna = FDreamCitySpotUser::OfPerson(GetTransientPackage(), 7);
	TArray<FDreamCitySpotLost> Lost;
	Town.Interaction->OnSpotLost.AddLambda([&Lost](const FDreamCitySpotLost& Each) { Lost.Add(Each); });
	TestTrue(TEXT("someone sat on it"), Town.Interaction->Occupy(Seat, Anna));
	USceneComponent* Hand = MakeHand(Town.World.Get(), Baked.GetLocation() + FVector(80.0, 0.0, 110.0));
	TestTrue(TEXT("carried"), Town.Interaction->Carry(*Data, Piece, FDreamCitySpotUser::OfPlayer(0), Hand));
	TestTrue(TEXT("who sat on it told so"), Lost.Num() == 1 && Lost[0].Spot == Seat && Lost[0].User == Anna && Lost[0].Why == EDreamCitySpotLoss::Lost);
	TestEqual(TEXT("its seat off"), Town.Interaction->StateOf(Seat), EDreamCitySpotState::Off);
	AddExpectedMessage(TEXT("DCI1015"), EAutomationExpectedMessageFlags::Contains, 1);
	TestFalse(TEXT("not thrown, as its carry says"), Town.Interaction->Throw(*Data, Piece, FVector(500.0, 0.0, 300.0)));
	TestTrue(TEXT("in the hand still"), Town.Interaction->IsCarried(*Data, Piece));
	const FTransform Down(Baked.GetRotation(), Baked.GetLocation() + FVector(0.0, 300.0, 0.0));
	TestTrue(TEXT("put down"), Town.Interaction->Drop(*Data, Piece, Down));
	TestEqual(TEXT("its seat free again"), Town.Interaction->StateOf(Seat), EDreamCitySpotState::Free);
	FDreamCityFoundSpot Found;
	TestTrue(TEXT("its seat where it was put down"), Town.Interaction->Resolve(Seat, Found) && FVector::Dist2D(Found.Spot.Transform.GetLocation(), Down.GetLocation()) < 5.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractThrowTest, "DreamCity.Interact.Carry.AConeThrownLiesWhereItComesToRest",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractThrowTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests::Carry;
	const TStrongObjectPtr<UDreamCityData> Data(BakeCarryTown(*this));
	const TArray<int32> Cones = Data ? ItemsOf(*Data, TEXT("Cone")) : TArray<int32>();
	if (!TestTrue(TEXT("a cone of the town's"), !Cones.IsEmpty()))
	{
		return false;
	}
	FTown Town(*Data);
	const FDreamCityId Piece = Data->Interaction.Items.Pieces[Cones[0]];
	const FTransform Baked = Data->Interaction.Items.TransformOf(Cones[0]);
	USceneComponent* Hand = MakeHand(Town.World.Get(), Baked.GetLocation() + FVector(0.0, 0.0, 150.0));
	TestTrue(TEXT("carried"), Town.Interaction->Carry(*Data, Piece, FDreamCitySpotUser::OfPlayer(0), Hand));
	const FDreamCityKitCarry* Carrying = Town.Interaction->CarryOf(*Data, Cones[0]);
	ADreamCityPieceActor* Body = Town.Interaction->FindPromoted(*Data, Piece);
	const FVector Grip = Body && Carrying ? Body->GetActorTransform().TransformPosition(Carrying->Grip) : FVector::ZeroVector;
	TestTrue(TEXT("held by its top, where its carry says"), Body && Carrying && FVector::Dist(Grip, Hand->GetComponentLocation()) < 0.5
		&& Grip.Z > Body->Body->Bounds.Origin.Z + 20.0);
	// Thrown up and away: going as fast as it was thrown, a moment after.
	const FVector Way(0.0, 600.0, 300.0);
	const FVector From = Body ? Body->GetActorLocation() : FVector::ZeroVector;
	TestTrue(TEXT("thrown"), Town.Interaction->Throw(*Data, Piece, Way));
	TestTrue(TEXT("going, out of the hand"), Body && Body->IsLoose() && !Body->IsHeld() && !Town.Interaction->IsCarried(*Data, Piece));
	Town.Tick(0.15);
	TestTrue(TEXT("flying the way it was thrown"), Body && FVector::DotProduct(Body->GetActorLocation() - From, Way.GetSafeNormal2D()) > 50.0);
	Town.Tick(10.0);
	const FDreamCityPieceState* State = Town.Interaction->PieceStateOf(*Data, Piece);
	TestTrue(TEXT("come to rest, drawn where it lies"), Town.Interaction->NumPromoted() == 0 && State && State->Where == EDreamCityPieceWhere::Moved
		&& Town.Interaction->NumMovedDrawn() == 1);
	TestTrue(TEXT("kept until a new round, its points on"), State && State->Restore == EDreamCityPieceRestore::Round && !(State->Off & DreamCity::Interaction::PieceOff::Taken));
	TestEqual(TEXT("told moved as it came to rest"), Town.CountOf(DreamCity::Tags::PieceMoved), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractStowTest, "DreamCity.Interact.Carry.APiecePutAwayIsPlacedAgainAnywhere",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractStowTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests::Carry;
	const TStrongObjectPtr<UDreamCityData> Data(BakeCarryTown(*this));
	const TArray<int32> Cartons = Data ? LoneCartons(*Data) : TArray<int32>();
	if (!TestTrue(TEXT("cartons of the town's"), Cartons.Num() >= 3))
	{
		return false;
	}
	FTown Town(*Data);
	const FDreamCityInteractionItems& Items = Data->Interaction.Items;
	const FDreamCityId Carried = Items.Pieces[Cartons[0]];
	const FDreamCityId Lying = Items.Pieces[Cartons[1]];
	const FTransform Baked = Items.TransformOf(Cartons[0]);
	USceneComponent* Hand = MakeHand(Town.World.Get(), Baked.GetLocation() + FVector(80.0, 0.0, 110.0));

	// Carried, then put away: drawn nowhere, its body put away; told taken twice, the second time put away.
	TestTrue(TEXT("carried"), Town.Interaction->Carry(*Data, Carried, FDreamCitySpotUser::OfPlayer(0), Hand));
	TestTrue(TEXT("put away"), Town.Interaction->Stow(*Data, Carried));
	const FDreamCityPieceState* State = Town.Interaction->PieceStateOf(*Data, Carried);
	TestTrue(TEXT("put away, drawn nowhere"), State && State->Where == EDreamCityPieceWhere::Stowed && Town.IsHidden(*Data, Carried)
		&& Town.Interaction->NumPromoted() == 0 && Town.Interaction->NumMovedDrawn() == 0);
	TestTrue(TEXT("told taken, then put away"), Town.Told.Num() == 2 && Town.CountOf(DreamCity::Tags::PieceTaken) == 2 && !Town.PutAway[0] && Town.PutAway[1]);

	// Placed again somewhere else: drawn there; told moved.
	const FTransform There(FRotator(0.0, 90.0, 0.0), Baked.GetLocation() + FVector(0.0, -500.0, 0.0));
	TestTrue(TEXT("placed"), Town.Interaction->Place(*Data, Carried, There));
	State = Town.Interaction->PieceStateOf(*Data, Carried);
	TestTrue(TEXT("drawn where it was placed"), State && State->Where == EDreamCityPieceWhere::Moved && State->Transform.Equals(There, 0.01) && Town.Interaction->NumMovedDrawn() == 1);
	TestEqual(TEXT("told moved"), Town.CountOf(DreamCity::Tags::PieceMoved), 1);

	// One lying where it stands put away as it is; not twice, nor carried put away, nor one not put away placed.
	TestTrue(TEXT("one standing put away"), Town.Interaction->Stow(*Data, Lying) && Town.IsHidden(*Data, Lying));
	AddExpectedMessage(TEXT("DCI1015"), EAutomationExpectedMessageFlags::Contains, 3);
	TestFalse(TEXT("not put away twice"), Town.Interaction->Stow(*Data, Lying));
	TestFalse(TEXT("not carried put away"), Town.Interaction->Carry(*Data, Lying, FDreamCitySpotUser::OfPlayer(0), Hand));
	TestFalse(TEXT("one not put away is not placed"), Town.Interaction->Place(*Data, Items.Pieces[Cartons[2]], There));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractHolderGoneTest, "DreamCity.Interact.Carry.APieceCarriedIsPutDownWhereItIsAsItsHolderGoes",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractHolderGoneTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests::Carry;
	const TStrongObjectPtr<UDreamCityData> Data(BakeCarryTown(*this));
	const TArray<int32> Cartons = Data ? LoneCartons(*Data) : TArray<int32>();
	if (!TestTrue(TEXT("a carton of the town's"), !Cartons.IsEmpty()))
	{
		return false;
	}
	FTown Town(*Data);
	const FDreamCityId Piece = Data->Interaction.Items.Pieces[Cartons[0]];
	const FTransform Baked = Data->Interaction.Items.TransformOf(Cartons[0]);
	USceneComponent* Hand = MakeHand(Town.World.Get(), Baked.GetLocation() + FVector(0.0, 0.0, 110.0));
	const FVector HandAt = Hand->GetComponentLocation();
	TArray<FDreamCitySpotUser> Lost;
	Town.Interaction->OnCarryLost.AddLambda([&Lost](const UDreamCityData&, const FDreamCityId&, const FDreamCitySpotUser& Holder) { Lost.Add(Holder); });
	TestTrue(TEXT("carried"), Town.Interaction->Carry(*Data, Piece, FDreamCitySpotUser::OfPlayer(0), Hand));
	Hand->GetOwner()->Destroy();
	Town.Tick(0.1);
	const FDreamCityPieceState* State = Town.Interaction->PieceStateOf(*Data, Piece);
	TestTrue(TEXT("put down, its body put away"), State && State->Where == EDreamCityPieceWhere::Moved && Town.Interaction->NumPromoted() == 0);
	TestTrue(TEXT("on what is below where it was carried, upright"), State && FVector::Dist2D(State->Transform.GetLocation(), HandAt) < 60.0
		&& State->Transform.GetLocation().Z < HandAt.Z - 80.0 && FMath::Abs(State->Transform.Rotator().Pitch) < 0.1 && FMath::Abs(State->Transform.Rotator().Roll) < 0.1);
	TestTrue(TEXT("whoever carried it told"), Lost.Num() == 1 && Lost[0] == FDreamCitySpotUser::OfPlayer(0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractCarryCellsTest, "DreamCity.Interact.Carry.APiecePutDownElsewhereStaysAsItsCellsComeAndGo",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractCarryCellsTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests::Carry;
	const TStrongObjectPtr<UDreamCityData> Data(BakeCarryTown(*this));
	const TArray<int32> Cartons = Data ? LoneCartons(*Data) : TArray<int32>();
	if (!TestTrue(TEXT("a carton of the town's"), !Cartons.IsEmpty()))
	{
		return false;
	}
	const FDreamCityId Piece = Data->Interaction.Items.Pieces[Cartons[0]];
	const FTransform Baked = Data->Interaction.Items.TransformOf(Cartons[0]);
	const FTransform Far(Baked.GetRotation(), Baked.GetLocation() + FVector(0.0, 2500.0, 0.0));
	{
		// Drawn by a preview: carried far and put down; every cell drawn again, its original hidden still, drawn where it was put.
		FTown Town(*Data);
		USceneComponent* Hand = MakeHand(Town.World.Get(), Baked.GetLocation() + FVector(80.0, 0.0, 110.0));
		TestTrue(TEXT("carried"), Town.Interaction->Carry(*Data, Piece, FDreamCitySpotUser::OfPlayer(0), Hand));
		TestTrue(TEXT("put down far off"), Town.Interaction->Drop(*Data, Piece, Far));
		Town.CityActor->Rebuild();
		TestTrue(TEXT("its original hidden as its cell is drawn again"), Town.IsHidden(*Data, Piece));
		TestEqual(TEXT("drawn where it was put"), Town.Interaction->NumMovedDrawn(), 1);
	}
	{
		// Grown as the game runs: carried away and put down; its cell gone, it is drawn still where it was put; its cell grown
		// again, its original hidden as it is.
		DreamCityTests::FPhysicsWorld World;
		UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(&World.Get());
		AActor* Holder = World.Get().SpawnActor<AActor>();
		UDreamCityRuntimeComponent* Runtime = NewObject<UDreamCityRuntimeComponent>(Holder);
		Runtime->City = Data.Get();
		Runtime->CellSize = 2000.0;
		Holder->SetRootComponent(Runtime);
		Runtime->RegisterComponent();
		const auto Grow = [&](const FVector& At, const double Range)
		{
			Runtime->LoadingRange = Range;
			Runtime->SetSources({ At });
			Runtime->Update();
			Runtime->WaitForAssets();
			const double Started = FPlatformTime::Seconds();
			Runtime->Update();
			while (!Runtime->IsSettled() && FPlatformTime::Seconds() - Started < 60.0)
			{
				FPlatformProcess::Sleep(0.0005f);
				Runtime->Update();
			}
		};
		Grow(Baked.GetLocation(), 1.0e6);
		USceneComponent* Hand = MakeHand(World.Get(), Baked.GetLocation() + FVector(80.0, 0.0, 110.0));
		TestTrue(TEXT("carried where it grew"), Interaction->Carry(*Data, Piece, FDreamCitySpotUser::OfPlayer(0), Hand));
		TestTrue(TEXT("put down far off"), Interaction->Drop(*Data, Piece, Far));
		Grow(Far.GetLocation(), 500.0);
		TestEqual(TEXT("drawn where it was put, its own cell gone"), Interaction->NumMovedDrawn(), 1);
		Grow(Baked.GetLocation(), 1.0e6);
		UInstancedStaticMeshComponent* Component = nullptr;
		int32 Instance = INDEX_NONE;
		FTransform Drawn;
		TestTrue(TEXT("its original hidden as its cell grows again"), Interaction->FindDrawn(*Data, Piece, Component, Instance)
			&& Component->GetInstanceTransform(Instance, Drawn, true) && Drawn.GetScale3D().IsNearlyZero());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractCarryRestoreTest, "DreamCity.Interact.Carry.APieceCarriedIsPutBackByANewRoundAndSavedPutDown",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractCarryRestoreTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests::Carry;
	const TStrongObjectPtr<UDreamCityData> Data(BakeCarryTown(*this));
	const TArray<int32> Cartons = Data ? LoneCartons(*Data) : TArray<int32>();
	if (!TestTrue(TEXT("a carton of the town's"), !Cartons.IsEmpty()))
	{
		return false;
	}
	FTown Town(*Data);
	const FDreamCityId Piece = Data->Interaction.Items.Pieces[Cartons[0]];
	const FTransform Baked = Data->Interaction.Items.TransformOf(Cartons[0]);
	USceneComponent* Hand = MakeHand(Town.World.Get(), Baked.GetLocation() + FVector(0.0, 0.0, 110.0));
	const FDreamCitySpotUser Player = FDreamCitySpotUser::OfPlayer(0);
	int32 Lost = 0;
	Town.Interaction->OnCarryLost.AddLambda([&Lost](const UDreamCityData&, const FDreamCityId&, const FDreamCitySpotUser&) { ++Lost; });

	// A new round: taken from the hand, back where it was baked; whoever carried it told.
	TestTrue(TEXT("carried"), Town.Interaction->Carry(*Data, Piece, Player, Hand));
	Town.Interaction->RestoreAll();
	TestTrue(TEXT("back where it was baked, nothing of it kept"), !Town.IsHidden(*Data, Piece) && !Town.Interaction->PieceStateOf(*Data, Piece)
		&& Town.Interaction->NumPromoted() == 0);
	TestEqual(TEXT("whoever carried it told"), Lost, 1);

	// Saved carried: kept put down where it was, on the ground below the hand, nobody carrying it; taken back so, out of the hand.
	TestTrue(TEXT("carried again"), Town.Interaction->Carry(*Data, Piece, Player, Hand));
	TArray<FDreamCityPieceStateSaved> Saved;
	Town.Interaction->CapturePieces(*Data, Saved);
	const FDreamCityPieceState* Kept = Saved.Num() == 1 ? &Saved[0].State : nullptr;
	TestTrue(TEXT("kept put down below the hand"), Kept && Kept->Where == EDreamCityPieceWhere::Moved && !Kept->Holder.IsValid()
		&& Kept->Transform.GetLocation().Z < Hand->GetComponentLocation().Z - 80.0 && FVector::Dist2D(Kept->Transform.GetLocation(), Hand->GetComponentLocation()) < 60.0);
	TestTrue(TEXT("kept until a new round, its points on"), Kept && Kept->Restore == EDreamCityPieceRestore::Round && !(Kept->Off & DreamCity::Interaction::PieceOff::Taken));
	Town.Interaction->RestorePieces(*Data, Saved);
	const FDreamCityPieceState* State = Town.Interaction->PieceStateOf(*Data, Piece);
	TestTrue(TEXT("taken back put down, out of the hand"), State && State->Where == EDreamCityPieceWhere::Moved && !Town.Interaction->IsCarried(*Data, Piece)
		&& Town.Interaction->NumPromoted() == 0 && Town.Interaction->NumMovedDrawn() == 1);
	TestEqual(TEXT("whoever carried it told again"), Lost, 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractCarryStackTest, "DreamCity.Interact.Carry.ACartonTakenFromUnderAnotherLetsItFall",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractCarryStackTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests::Carry;
	const TStrongObjectPtr<UDreamCityData> Data(BakeCarryTown(*this));
	int32 Low = INDEX_NONE;
	int32 High = INDEX_NONE;
	if (!Data || !TestTrue(TEXT("two cartons of the town's, one on the other"), StackOf(*Data, Low, High)))
	{
		return false;
	}
	FTown Town(*Data);
	const FDreamCityInteractionItems& Items = Data->Interaction.Items;
	const FTransform Baked = Items.TransformOf(High);
	// Of the two, the lower nearest to someone standing by them.
	TArray<UDreamCityInteractionSubsystem::FCarriable> Found;
	Town.Interaction->FindCarriable(Items.TransformOf(Low).GetLocation() - FVector(0.0, 0.0, 20.0), 150.0, 100.0, 250.0, Found);
	TestTrue(TEXT("the lower found first"), Found.Num() >= 2 && Found[0].Piece == Items.Pieces[Low]);
	USceneComponent* Hand = MakeHand(Town.World.Get(), Items.TransformOf(Low).GetLocation() + FVector(0.0, 0.0, 200.0));
	// The lower taken up: the one on it let go, falling; come to rest where the lower stood, kept there until a new round.
	TestTrue(TEXT("the lower carried"), Town.Interaction->Carry(*Data, Items.Pieces[Low], FDreamCitySpotUser::OfPlayer(0), Hand));
	ADreamCityPieceActor* Falling = Town.Interaction->FindPromoted(*Data, Items.Pieces[High]);
	TestTrue(TEXT("the one on it let go"), Falling && Falling->IsLoose());
	Town.Tick(6.0);
	const FDreamCityPieceState* State = Town.Interaction->PieceStateOf(*Data, Items.Pieces[High]);
	TestTrue(TEXT("come to rest lower down, drawn there"), State && State->Where == EDreamCityPieceWhere::Moved && State->Transform.GetLocation().Z < Baked.GetLocation().Z - 30.0);
	TestTrue(TEXT("kept there until a new round"), State && State->Restore == EDreamCityPieceRestore::Round);
	TestTrue(TEXT("the lower carried still, the only body"), Town.Interaction->IsCarried(*Data, Items.Pieces[Low]) && Town.Interaction->NumPromoted() == 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractObstacleTest, "DreamCity.Interact.Carry.WhatStandsInTheWayIsListedWhereItIsNow",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractObstacleTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests::Carry;
	const TStrongObjectPtr<UDreamCityData> Data(BakeCarryTown(*this));
	const TArray<int32> Cartons = Data ? LoneCartons(*Data) : TArray<int32>();
	const TArray<int32> Posts = Data ? ItemsOf(*Data, TEXT("Post")) : TArray<int32>();
	const TArray<int32> Cones = Data ? ItemsOf(*Data, TEXT("Cone")) : TArray<int32>();
	if (!TestTrue(TEXT("a carton, a post and a cone of the town's"), !Cartons.IsEmpty() && !Posts.IsEmpty() && !Cones.IsEmpty()))
	{
		return false;
	}
	FTown Town(*Data);
	const FDreamCityInteractionItems& Items = Data->Interaction.Items;
	const FDreamCityId Carton = Items.Pieces[Cartons[0]];
	const FTransform Baked = Items.TransformOf(Cartons[0]);
	// What is listed round a place, by piece.
	const auto Listed = [&](const FVector& At)
	{
		TMap<FDreamCityId, FBox> Out;
		Town.Interaction->ForEachObstacle(*Data, FBox::BuildAABB(At, FVector(150.0)), [&Out](const FDreamCityId& Piece, const FBox& Box) { Out.Add(Piece, Box); });
		return Out;
	};
	TestTrue(TEXT("the carton where it was baked, as big as its box"), Listed(Baked.GetLocation()).Contains(Carton)
		&& Listed(Baked.GetLocation())[Carton].Equals(DreamCity::Interaction::WorldBox(Data->Interaction, Cartons[0]), 0.1));
	TestFalse(TEXT("not a post, which neither reacts nor is carried"), Listed(FVector(Items.Locations[Posts[0]])).Contains(Items.Pieces[Posts[0]]));

	// Carried: in the way nowhere; put down elsewhere, there and not where it was.
	USceneComponent* Hand = MakeHand(Town.World.Get(), Baked.GetLocation() + FVector(0.0, 0.0, 150.0));
	TestTrue(TEXT("carried"), Town.Interaction->Carry(*Data, Carton, FDreamCitySpotUser::OfPlayer(0), Hand));
	TestFalse(TEXT("carried, in the way nowhere"), Listed(Baked.GetLocation()).Contains(Carton) || Listed(Hand->GetComponentLocation()).Contains(Carton));
	const FTransform Down(Baked.GetRotation(), Baked.GetLocation() + FVector(0.0, 400.0, 0.0));
	TestTrue(TEXT("put down"), Town.Interaction->Drop(*Data, Carton, Down));
	TestTrue(TEXT("put down, in the way where it was put"), Listed(Down.GetLocation()).Contains(Carton) && !Listed(Baked.GetLocation()).Contains(Carton));

	// Thrown: in the way nowhere as it goes; come to rest, where it lies.
	const FDreamCityId Cone = Items.Pieces[Cones[0]];
	USceneComponent* Other = MakeHand(Town.World.Get(), FVector(Items.Locations[Cones[0]]) + FVector(0.0, 0.0, 150.0));
	TestTrue(TEXT("a cone carried"), Town.Interaction->Carry(*Data, Cone, FDreamCitySpotUser::OfPlayer(1), Other));
	TestTrue(TEXT("thrown"), Town.Interaction->Throw(*Data, Cone, FVector(0.0, 300.0, 300.0)));
	const ADreamCityPieceActor* Going = Town.Interaction->FindPromoted(*Data, Cone);
	TestFalse(TEXT("going, in the way nowhere"), Going && Listed(Going->GetActorLocation()).Contains(Cone));
	Town.Tick(8.0);
	const FDreamCityPieceState* State = Town.Interaction->PieceStateOf(*Data, Cone);
	TestTrue(TEXT("come to rest, in the way where it lies"), State && State->Where == EDreamCityPieceWhere::Moved && Listed(State->Transform.GetLocation()).Contains(Cone));

	// Put away: in the way nowhere.
	TestTrue(TEXT("put away"), Town.Interaction->Stow(*Data, Carton));
	TestFalse(TEXT("put away, in the way nowhere"), Listed(Down.GetLocation()).Contains(Carton) || Listed(Baked.GetLocation()).Contains(Carton));
	return true;
}

}

#endif
