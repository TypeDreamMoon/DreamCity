// Copyright DreamMoon. All Rights Reserved.

// A city's pieces carried and put away: a piece put away is drawn nowhere, in the way nowhere, its points off, and a save keeps
// it so; put back, it is there again with its points.

#include "DreamCityCarryFixture.h"
#include "DreamCityPieceStates.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace DreamCityTests::Carry;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractStowedStateTest, "DreamCity.Interact.Carry.APiecePutAwayIsDrawnNowhereItsPointsOff",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractStowedStateTest::RunTest(const FString& Parameters)
{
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

#endif
