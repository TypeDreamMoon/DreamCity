// Copyright DreamMoon. All Rights Reserved.

// A city's pieces put back as they were baked: one changed, once nobody has seen it long enough; every one as a new round
// begins. What a save keeps of how they stand, taken back as it was -- one the city has no longer said and let go -- and
// written and read by a game's own; each change told as the area it was in and is in.

#include "Components/InstancedStaticMeshComponent.h"
#include "DreamCityActor.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityData.h"
#include "DreamCityDrawnCells.h"
#include "DreamCityInteractionComponent.h"
#include "DreamCityInteractionFixture.h"
#include "DreamCityInteractionSubsystem.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Misc/AutomationTest.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityInteractionRestoreTests
{
	/** The used town drawn by a preview, its pieces as boxes, with its interaction component; its first bench and post. */
	struct FTown
	{
		DreamCityTests::FPhysicsWorld World;
		UDreamCityInteractionSubsystem* Interaction = nullptr;
		UDreamCityAgentsSubsystem* Agents = nullptr;
		UDreamCityInteractionComponent* Keeper = nullptr;
		int32 Bench = INDEX_NONE;
		FDreamCityId BenchPiece;
		FDreamCityId Post;

		explicit FTown(UDreamCityData& Data)
		{
			Interaction = UDreamCityInteractionSubsystem::Get(&World.Get());
			Agents = UDreamCityAgentsSubsystem::Get(&World.Get());
			ADreamCityActor* CityActor = World.Get().SpawnActor<ADreamCityActor>();
			CityActor->City = &Data;
			Keeper = NewObject<UDreamCityInteractionComponent>(CityActor, TEXT("Interaction"));
			Keeper->RegisterComponent();
			CityActor->Redraw();
			const FDreamCityInteractionData& Used = Data.Interaction;
			for (int32 Item = 0; Item < Used.Items.Num() && Bench == INDEX_NONE; ++Item)
			{
				Bench = Used.Templates[Used.Items.Templates[Item]].Slot == TEXT("Bench") ? Item : INDEX_NONE;
			}
			BenchPiece = Bench != INDEX_NONE ? Used.Items.Pieces[Bench] : FDreamCityId();
			const TSet<FDreamCityId> Moving = DreamCity::Drawn::MovingPieces(Used);
			for (const FDreamCityInstanceGroup& Group : Data.StreetPieces)
			{
				for (const FDreamCityId& Piece : Group.Instances)
				{
					Post = !Post.IsValid() && !Moving.Contains(Piece) ? Piece : Post;
				}
			}
		}

		bool IsValid() const
		{
			return Interaction && Agents && Bench != INDEX_NONE && Post.IsValid();
		}

		void Tick(const double Seconds)
		{
			for (double Done = 0.0; Done < Seconds; Done += 0.1)
			{
				World.Tick(0.1f);
			}
		}

		/** The bench moved a metre across the walk and fallen there, put back once unseen After seconds. */
		FDreamCityPieceState Knocked(const UDreamCityData& Data, const double After) const
		{
			FDreamCityPieceState State;
			State.Where = EDreamCityPieceWhere::Moved;
			State.Transform = Data.Interaction.Items.TransformOf(Bench) * FTransform(FVector(0.0, 100.0, 0.0));
			State.Off = DreamCity::Interaction::PieceOff::Knocked;
			State.Restore = EDreamCityPieceRestore::Unseen;
			State.RestoreAfter = After;
			return State;
		}
	};
}

using namespace DreamCityInteractionRestoreTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractUnseenTest, "DreamCity.Interact.Restore.AKnockedPieceIsPutBackOnceNobodyHasSeenIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractUnseenTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this, /*bBoxes*/ true));
	if (!Data)
	{
		return false;
	}
	FTown Town(*Data);
	if (!TestTrue(TEXT("the town, its bench and post"), Town.IsValid()))
	{
		return false;
	}
	// Nobody in this world sees anything: put back once its time has come, not before.
	Town.Interaction->SetPieceState(*Data, Town.BenchPiece, Town.Knocked(*Data, 3.0));
	Town.Tick(1.5);
	TestNotNull(TEXT("knocked still before its time"), Town.Interaction->PieceStateOf(*Data, Town.BenchPiece));
	Town.Tick(3.0);
	TestNull(TEXT("put back once unseen long enough"), Town.Interaction->PieceStateOf(*Data, Town.BenchPiece));
	TestEqual(TEXT("drawn as it was"), Town.Interaction->NumMovedDrawn(), 0);
	TestEqual(TEXT("its seats on again"), Town.Interaction->StateOf(Town.Interaction->RefOf(*Data, Town.Bench, 0)), EDreamCitySpotState::Free);
	// Its owner's is never put back so.
	Town.Interaction->HidePiece(*Data, Town.Post, TEXT("Room.1"));
	Town.Tick(3.0);
	TestNotNull(TEXT("its owner's kept"), Town.Interaction->PieceStateOf(*Data, Town.Post));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractRoundTest, "DreamCity.Interact.Restore.ANewRoundPutsEveryPieceBack",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractRoundTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this, /*bBoxes*/ true));
	if (!Data)
	{
		return false;
	}
	FTown Town(*Data);
	if (!TestTrue(TEXT("the town, its bench and post"), Town.IsValid()))
	{
		return false;
	}
	Town.Interaction->SetPieceState(*Data, Town.BenchPiece, Town.Knocked(*Data, 600.0));
	Town.Interaction->HidePiece(*Data, Town.Post, TEXT("Room.1"));
	// A game's switch on another piece, nothing else of it changed: kept until a new round.
	const FDreamCityId Switch = Data->Interaction.Items.Pieces[Town.Bench == 0 ? 1 : 0];
	TestTrue(TEXT("a game's flag set"), Town.Interaction->SetPieceFlags(*Data, Switch, 0x3u) && Town.Interaction->GetPieceFlags(*Data, Switch) == 0x3u);
	const FDreamCityPieceState* Flagged = Town.Interaction->PieceStateOf(*Data, Switch);
	TestTrue(TEXT("kept until a new round, drawn as it was"), Flagged && Flagged->Restore == EDreamCityPieceRestore::Round && !Flagged->HidesOriginal());
	TestTrue(TEXT("one of them cleared, the other kept"), Town.Interaction->SetPieceFlags(*Data, Switch, 0u, 0x1u) && Town.Interaction->GetPieceFlags(*Data, Switch) == 0x2u);
	Town.Agents->ResetRound();
	TestTrue(TEXT("every piece put back, its owner's too"), !Town.Interaction->PieceStateOf(*Data, Town.BenchPiece) && !Town.Interaction->PieceStateOf(*Data, Town.Post));
	TestEqual(TEXT("a game's flags too"), Town.Interaction->GetPieceFlags(*Data, Switch), 0u);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractPiecesSaveTest, "DreamCity.Interact.Restore.ASaveKeepsHowACitysPiecesStand",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractPiecesSaveTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this, /*bBoxes*/ true));
	if (!Data)
	{
		return false;
	}
	FTown Town(*Data);
	if (!TestTrue(TEXT("the town, its bench and post"), Town.IsValid()))
	{
		return false;
	}
	const FDreamCityPieceState Fallen = Town.Knocked(*Data, 600.0);
	Town.Interaction->SetPieceState(*Data, Town.BenchPiece, Fallen);
	Town.Interaction->HidePiece(*Data, Town.Post, TEXT("Room.1"));
	Town.Interaction->SetPieceFlags(*Data, Town.Post, 0x5u);
	const FDreamCityAgentsState Kept = Town.Agents->CaptureState();

	// Later, otherwise: the bench put back, the post too. Taken back: as they were.
	Town.Interaction->RestoreAll();
	TestNull(TEXT("put back meanwhile"), Town.Interaction->PieceStateOf(*Data, Town.BenchPiece));
	Town.Agents->RestoreState(Kept);
	Town.Tick(0.2);
	const FDreamCityPieceState* Bench = Town.Interaction->PieceStateOf(*Data, Town.BenchPiece);
	const FDreamCityPieceState* Post = Town.Interaction->PieceStateOf(*Data, Town.Post);
	TestTrue(TEXT("the bench where it lay, fallen"), Bench && Bench->Where == EDreamCityPieceWhere::Moved && Bench->Transform.Equals(Fallen.Transform, 0.1)
		&& (Bench->Off & DreamCity::Interaction::PieceOff::Knocked));
	TestTrue(TEXT("the post hidden, its owner's"), Post && Post->Where == EDreamCityPieceWhere::Hidden && Post->Owner == TEXT("Room.1"));
	TestTrue(TEXT("a game's flags of it kept"), Post && Post->Flags == 0x5u);
	TestEqual(TEXT("the bench drawn where it lay"), Town.Interaction->NumMovedDrawn(), 1);

	// Written and read by a game's own: the same.
	TArray<uint8> Bytes;
	FMemoryWriter Writer(Bytes);
	TestTrue(TEXT("written"), Town.Keeper->SaveState(Writer));
	Town.Interaction->RestoreAll();
	FMemoryReader Reader(Bytes);
	TestTrue(TEXT("read"), Town.Keeper->LoadState(Reader));
	TestTrue(TEXT("as written"), Town.Interaction->PieceStateOf(*Data, Town.BenchPiece) && Town.Interaction->PieceStateOf(*Data, Town.Post));
	TestEqual(TEXT("a game's flags as written"), Town.Interaction->GetPieceFlags(*Data, Town.Post), 0x5u);

	// What changed since a change: the one changed after it.
	TArray<TPair<FDreamCityId, FDreamCityPieceState>> Changed;
	TArray<FDreamCityId> PutBack;
	const uint64 Now = Town.Keeper->ChangesSince(0, Changed, PutBack);
	Town.Interaction->RestorePiece(*Data, Town.Post);
	Town.Keeper->ChangesSince(Now, Changed, PutBack);
	TestTrue(TEXT("since then, the post put back alone"), Changed.IsEmpty() && PutBack == TArray<FDreamCityId>{ Town.Post });

	// A save of a piece the city has no longer: said, and let go.
	FDreamCityInteractionSaved Gone;
	FDreamCityPieceStateSaved& Lost = Gone.Pieces.AddDefaulted_GetRef();
	Lost.Piece = FDreamCityId(EDreamCityIdKind::Instance, 4242);
	Lost.State.Where = EDreamCityPieceWhere::Hidden;
	AddExpectedMessage(TEXT("DCI1008"), EAutomationExpectedMessageFlags::Contains, 2);
	Town.Keeper->RestoreAgents(FInstancedStruct::Make(Gone));
	TestNull(TEXT("let go"), Town.Interaction->PieceStateOf(*Data, Lost.Piece));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractAreaTest, "DreamCity.Interact.Restore.EachChangeIsToldAsTheAreaItWasInAndIsIn",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractAreaTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this, /*bBoxes*/ true));
	if (!Data)
	{
		return false;
	}
	FTown Town(*Data);
	if (!TestTrue(TEXT("the town, its bench and post"), Town.IsValid()))
	{
		return false;
	}
	TArray<TPair<FBox, FBox>> Told;
	Town.Interaction->OnAreaChanged.AddLambda([&Told](const UDreamCityData&, const FBox& Before, const FBox& After) { Told.Emplace(Before, After); });
	const FDreamCityPieceState Fallen = Town.Knocked(*Data, 600.0);
	Town.Interaction->SetPieceState(*Data, Town.BenchPiece, Fallen);
	const FVector Baked = Data->Interaction.Items.TransformOf(Town.Bench).GetLocation();
	TestTrue(TEXT("moved: told where it stood and where it lies"), Told.Num() == 1 && Told[0].Key.IsValid && Told[0].Value.IsValid
		&& Told[0].Key.ExpandBy(1.0).IsInsideOrOn(Baked) && Told[0].Value.ExpandBy(1.0).IsInsideOrOn(Fallen.Transform.GetLocation()));
	Town.Interaction->RestorePiece(*Data, Town.BenchPiece);
	TestTrue(TEXT("put back: told again"), Told.Num() == 2 && Told[1].Value.ExpandBy(1.0).IsInsideOrOn(Baked));
	Town.Interaction->HidePiece(*Data, Town.Post, TEXT("Room.1"));
	TestTrue(TEXT("hidden: stands nowhere now"), Told.Num() == 3 && Told[2].Key.IsValid && !Told[2].Value.IsValid);
	Town.Interaction->SetPieceFlags(*Data, Town.BenchPiece, 0x1u);
	TestEqual(TEXT("a game's flag set: where it stands is the same, not told"), Told.Num(), 3);
	return true;
}

#endif
