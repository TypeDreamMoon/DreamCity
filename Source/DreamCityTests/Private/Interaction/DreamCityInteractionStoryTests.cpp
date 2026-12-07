// Copyright DreamMoon. All Rights Reserved.

// A story's pieces: one kept as it is over rounds -- a kiosk broken that stays broken -- whatever a new round, nobody having
// seen it or its block put back as baked would do, a snapshot taken back setting how it stands, kept still; and a gate the
// story shuts that nobody opens until the story does.

#include "DreamCityActor.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityBlockSnapshot.h"
#include "DreamCityData.h"
#include "DreamCityDoorFixture.h"
#include "DreamCityDoorLocks.h"
#include "DreamCityInteraction.h"
#include "DreamCityInteractionFixture.h"
#include "DreamCityInteractionSubsystem.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityInteractionStoryTests
{
	/** A town drawn by a preview, its pieces as boxes, at noon by its clock. */
	struct FTown
	{
		DreamCityTests::FPhysicsWorld World;
		UDreamCityInteractionSubsystem* Interaction = nullptr;

		explicit FTown(UDreamCityData& Data)
		{
			Interaction = UDreamCityInteractionSubsystem::Get(&World.Get());
			ADreamCityActor* CityActor = World.Get().SpawnActor<ADreamCityActor>();
			CityActor->City = &Data;
			CityActor->Redraw();
			if (UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(&World.Get()))
			{
				Agents->SetHourOfDay(12.0f);
			}
		}

		void Tick(const double Seconds)
		{
			for (double Done = 0.0; Done < Seconds; Done += 0.05)
			{
				World.Tick(0.05f);
			}
		}
	};

	FDreamCityPieceState Broken()
	{
		FDreamCityPieceState State;
		State.Where = EDreamCityPieceWhere::Hidden;
		State.Off = DreamCity::Interaction::PieceOff::Broken;
		State.Restore = EDreamCityPieceRestore::Round;
		return State;
	}

	bool IsBroken(const UDreamCityInteractionSubsystem& Interaction, const UDreamCityData& Data, const FDreamCityId& Piece)
	{
		const FDreamCityPieceState* State = Interaction.PieceStateOf(Data, Piece);
		return State && (State->Off & DreamCity::Interaction::PieceOff::Broken) != 0;
	}

	/** Two benches of the used town baked in the same block, the kiosk and its neighbour. */
	bool TwoOfABlock(UDreamCityInteractionSubsystem& Interaction, const UDreamCityData& Data, FDreamCityId& OutBlock, FDreamCityId& OutKiosk, FDreamCityId& OutOther)
	{
		TMap<FDreamCityId, TArray<FDreamCityId>> By;
		const FDreamCityInteractionItems& Items = Data.Interaction.Items;
		for (int32 Item = 0; Item < Items.Num(); ++Item)
		{
			if (Data.Interaction.Templates[Items.Templates[Item]].Slot != TEXT("Bench"))
			{
				continue;
			}
			const FDreamCityId Block = Interaction.BlockOfPiece(Data, Items.Pieces[Item]);
			if (Block.IsValid())
			{
				By.FindOrAdd(Block).Add(Items.Pieces[Item]);
			}
		}
		for (const TPair<FDreamCityId, TArray<FDreamCityId>>& Each : By)
		{
			if (Each.Value.Num() >= 2)
			{
				OutBlock = Each.Key;
				OutKiosk = Each.Value[0];
				OutOther = Each.Value[1];
				return true;
			}
		}
		return false;
	}
}

namespace DreamCityInteractionStoryTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStoryKeptRoundTest, "DreamCity.Interact.Story.AKeptPieceStaysBrokenWhenANewRoundBegins",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStoryKeptRoundTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this, /*bBoxes*/ true));
	if (!Data)
	{
		return false;
	}
	FTown Town(*Data);
	FDreamCityId Block;
	FDreamCityId Kiosk;
	FDreamCityId Other;
	if (!TestNotNull(TEXT("the world's interaction"), Town.Interaction) || !TestTrue(TEXT("two benches of a block"), TwoOfABlock(*Town.Interaction, *Data, Block, Kiosk, Other)))
	{
		return false;
	}
	UDreamCityInteractionSubsystem& Interaction = *Town.Interaction;

	// Kept while it stands as baked, then broken: kept still, however it was changed.
	TestTrue(TEXT("kept"), Interaction.SetPieceKept(*Data, Kiosk, true) && Interaction.IsPieceKept(*Data, Kiosk));
	TestEqual(TEXT("kept as baked is no change"), Interaction.NumChangedIn(*Data, Block), 0);
	Interaction.SetPieceState(*Data, Kiosk, Broken());
	Interaction.SetPieceState(*Data, Other, Broken());
	TestTrue(TEXT("kept once broken"), Interaction.IsPieceKept(*Data, Kiosk));

	// A new round: the other put back, the kept one broken still.
	Interaction.RestoreAll();
	TestTrue(TEXT("a new round: broken still"), IsBroken(Interaction, *Data, Kiosk));
	TestNull(TEXT("the other put back"), Interaction.PieceStateOf(*Data, Other));

	// Nobody having seen it for a while: as it is.
	FDreamCityPieceState Unseen = Broken();
	Unseen.Restore = EDreamCityPieceRestore::Unseen;
	Unseen.RestoreAfter = 1.0;
	Interaction.SetPieceState(*Data, Kiosk, Unseen);
	Town.Tick(3.0);
	TestTrue(TEXT("unseen a while: broken still"), IsBroken(Interaction, *Data, Kiosk));

	// Put back by name, it stands whole, kept still; let go, a new round leaves nothing of it.
	TestTrue(TEXT("put back by name"), Interaction.RestorePiece(*Data, Kiosk));
	TestTrue(TEXT("whole, and kept still"), !IsBroken(Interaction, *Data, Kiosk) && Interaction.IsPieceKept(*Data, Kiosk));
	Interaction.SetPieceState(*Data, Kiosk, Broken());
	Interaction.SetPieceKept(*Data, Kiosk, false);
	TestTrue(TEXT("let go, broken as it was"), IsBroken(Interaction, *Data, Kiosk) && !Interaction.IsPieceKept(*Data, Kiosk));
	Interaction.RestoreAll();
	TestNull(TEXT("a new round after: put back"), Interaction.PieceStateOf(*Data, Kiosk));

	// Kept and whole, let go: nothing of it left.
	Interaction.SetPieceKept(*Data, Kiosk, true);
	Interaction.SetPieceKept(*Data, Kiosk, false);
	TestNull(TEXT("kept and let go, whole: nothing kept of it"), Interaction.PieceStateOf(*Data, Kiosk));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStoryKeptBlockTest, "DreamCity.Interact.Story.AKeptPieceIsLeftAsItIsByItsBlockPutBackAndSetByASnapshot",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStoryKeptBlockTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this, /*bBoxes*/ true));
	if (!Data)
	{
		return false;
	}
	FTown Town(*Data);
	FDreamCityId Block;
	FDreamCityId Kiosk;
	FDreamCityId Other;
	if (!TestNotNull(TEXT("the world's interaction"), Town.Interaction) || !TestTrue(TEXT("two benches of a block"), TwoOfABlock(*Town.Interaction, *Data, Block, Kiosk, Other)))
	{
		return false;
	}
	UDreamCityInteractionSubsystem& Interaction = *Town.Interaction;
	const FDreamCityId Blocks[] = { Block };

	// Its block put back as baked: the other put back, the kept one broken still.
	Interaction.SetPieceKept(*Data, Kiosk, true);
	Interaction.SetPieceState(*Data, Kiosk, Broken());
	Interaction.SetPieceState(*Data, Other, Broken());
	TestEqual(TEXT("one put back"), Interaction.ResetBlocks(*Data, Blocks), 1);
	TestTrue(TEXT("the kept one broken still"), IsBroken(Interaction, *Data, Kiosk));
	TestNull(TEXT("the other as baked"), Interaction.PieceStateOf(*Data, Other));

	// A snapshot taken while it was whole sets it whole again, kept still; one taken broken, broken.
	Interaction.RestorePiece(*Data, Kiosk);
	const FDreamCityBlockSnapshot Whole = Interaction.CaptureBlocks(*Data, Blocks);
	TestEqual(TEXT("kept and whole, nothing to take"), Whole.Pieces.Num(), 0);
	Interaction.SetPieceState(*Data, Kiosk, Broken());
	const FDreamCityBlockSnapshot Broke = Interaction.CaptureBlocks(*Data, Blocks);
	TestTrue(TEXT("broken, taken, without its being kept"), Broke.Pieces.Num() == 1 && !Broke.Pieces[0].Saved.State.bKept);
	Interaction.RestoreBlocks(*Data, Whole);
	TestTrue(TEXT("taken back whole, kept still"), !IsBroken(Interaction, *Data, Kiosk) && Interaction.IsPieceKept(*Data, Kiosk));
	Interaction.RestoreBlocks(*Data, Broke);
	TestTrue(TEXT("taken back broken, kept still"), IsBroken(Interaction, *Data, Kiosk) && Interaction.IsPieceKept(*Data, Kiosk));

	// Over a save: kept as the save had it.
	TArray<FDreamCityPieceStateSaved> Saved;
	Interaction.CapturePieces(*Data, Saved);
	Interaction.SetPieceKept(*Data, Kiosk, false);
	Interaction.RestorePieces(*Data, Saved);
	TestTrue(TEXT("a save taken back: kept, broken"), IsBroken(Interaction, *Data, Kiosk) && Interaction.IsPieceKept(*Data, Kiosk));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStoryGateTest, "DreamCity.Interact.Story.AGateTheStoryShutsStaysShutUntilItOpensIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStoryGateTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Doors::BakeDoorTown(*this));
	if (!Data)
	{
		return false;
	}
	FTown Town(*Data);
	const TArray<int32> Gates = DreamCityTests::Doors::ItemsOf(*Data, TEXT("Slider"));
	if (!TestNotNull(TEXT("the world's interaction"), Town.Interaction) || !TestTrue(TEXT("a sliding gate"), !Gates.IsEmpty()))
	{
		return false;
	}
	UDreamCityInteractionSubsystem& Interaction = *Town.Interaction;
	const int32 Gate = Gates[0];
	const FDreamCitySpotUser Player = FDreamCitySpotUser::OfPlayer(0);
	const FDreamCitySpotUser Npc = FDreamCitySpotUser::OfNpc(TEXT("Guard"));
	const auto LockedTo = [&](const FDreamCitySpotUser& User)
	{
		EDreamCityDoorLayer By = EDreamCityDoorLayer::Default;
		return Interaction.IsDoorLocked(*Data, Gate, User, EDreamCityDoorSide::Outside, &By) == EDreamCityDoorAccess::Locked && By == EDreamCityDoorLayer::Game;
	};

	// Opened by the player, then shut by the story: shut, and locked to the player, a game's character and the crowd.
	TestTrue(TEXT("the player opens it"), Interaction.OpenDoor(*Data, Gate, Player, EDreamCityDoorSide::Outside));
	Town.Tick(1.0);
	TestTrue(TEXT("open"), Interaction.DoorOpenOf(*Data, Gate) != 0.0f);
	TestTrue(TEXT("the story shuts it"), Interaction.SetGateOpen(*Data, Gate, false));
	Town.Tick(1.0);
	TestEqual(TEXT("shut"), Interaction.DoorOpenOf(*Data, Gate), 0.0f);
	TestTrue(TEXT("locked to the player"), LockedTo(Player));
	TestTrue(TEXT("to a game's character"), LockedTo(Npc));
	TestTrue(TEXT("to the crowd"), LockedTo(FDreamCitySpotUser::OfPerson(GetTransientPackage(), 3)));
	TestFalse(TEXT("the player opens it no more"), Interaction.OpenDoor(*Data, Gate, Player, EDreamCityDoorSide::Outside));
	Town.Tick(1.0);
	TestEqual(TEXT("shut still"), Interaction.DoorOpenOf(*Data, Gate), 0.0f);
	const FDreamCityPieceState* Shut = Interaction.PieceStateOf(*Data, Data->Interaction.Items.Pieces[Gate]);
	TestTrue(TEXT("the story's lock"), Shut && Shut->Owner == TEXT("Story"));

	// Opened by the story: open, nobody's lock on it.
	TestTrue(TEXT("the story opens it"), Interaction.SetGateOpen(*Data, Gate, true));
	Town.Tick(1.0);
	TestTrue(TEXT("open"), Interaction.DoorOpenOf(*Data, Gate) != 0.0f);
	TestFalse(TEXT("locked to nobody"), LockedTo(Player));

	// No door: said.
	AddExpectedMessage(TEXT("DCI1013"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1, false);
	TestFalse(TEXT("no door, no gate"), Interaction.SetGateOpen(*Data, INDEX_NONE, true));
	return true;
}
}

#endif
