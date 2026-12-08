// Copyright DreamMoon. All Rights Reserved.

// A city's pieces by its blocks: where a point, a circle and a polygon fall among the blocks by their shapes; a block found
// again by its print; how the pieces of some blocks stand taken and taken back, the rest left as they are; a block put back as
// baked but for what is a game's -- a door's lock, what an owner hid; and a snapshot taken back into a city baked anew whose
// identities moved.

#include "Algo/AllOf.h"
#include "DreamCityActor.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityBlockQuery.h"
#include "DreamCityBlockSnapshot.h"
#include "DreamCityBlocks.h"
#include "DreamCityBlocksLibrary.h"
#include "DreamCityData.h"
#include "DreamCityDoorFixture.h"
#include "DreamCityDrawnCells.h"
#include "DreamCityInteraction.h"
#include "DreamCityInteractionComponent.h"
#include "DreamCityInteractionFixture.h"
#include "DreamCityInteractionSubsystem.h"
#include "DreamCityRoadNetwork.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityInteractionBlocksTests
{
	FDreamCityBlock MakeBlock(const uint64 Id, const TArray<FVector2D>& Ring, const FName Region, const TArray<uint64>& Parents)
	{
		FDreamCityBlock Block;
		Block.Id = FDreamCityId(EDreamCityIdKind::Face, Id);
		FDreamCityArea& Area = Block.Shape.AddDefaulted_GetRef();
		Area.Outer.Points = Ring;
		double Twice = 0.0;
		FVector2D Sum = FVector2D::ZeroVector;
		for (int32 Index = 0; Index < Ring.Num(); ++Index)
		{
			const FVector2D& A = Ring[Index];
			const FVector2D& B = Ring[(Index + 1) % Ring.Num()];
			const double Cross = A.X * B.Y - B.X * A.Y;
			Twice += Cross;
			Sum += (A + B) * Cross;
		}
		Block.Area = Twice * 0.5;
		Block.Centroid = Sum / (3.0 * Twice);
		Block.Region = Region;
		for (const uint64 Parent : Parents)
		{
			Block.Parents.Add(FDreamCityId(EDreamCityIdKind::Edge, Parent));
		}
		Block.Parents.Sort();
		return Block;
	}

	/** A town drawn by a preview, its pieces as boxes, at noon by its clock. */
	struct FTown
	{
		DreamCityTests::FPhysicsWorld World;
		UDreamCityInteractionSubsystem* Interaction = nullptr;
		UDreamCityAgentsSubsystem* Agents = nullptr;
		UDreamCityInteractionComponent* Keeper = nullptr;

		/** With bKeeper, the city's actor with its interaction component. */
		explicit FTown(UDreamCityData& Data, const bool bKeeper = false)
		{
			Interaction = UDreamCityInteractionSubsystem::Get(&World.Get());
			Agents = UDreamCityAgentsSubsystem::Get(&World.Get());
			ADreamCityActor* CityActor = World.Get().SpawnActor<ADreamCityActor>();
			CityActor->City = &Data;
			if (bKeeper)
			{
				Keeper = NewObject<UDreamCityInteractionComponent>(CityActor, TEXT("Interaction"));
				Keeper->RegisterComponent();
			}
			CityActor->Redraw();
			if (Agents)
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

		/** The items of the town by the blocks they were baked in, those of no block left out. */
		TMap<FDreamCityId, TArray<int32>> ItemsByBlock(const UDreamCityData& Data, const FName Slot = NAME_None) const
		{
			TMap<FDreamCityId, TArray<int32>> Out;
			const FDreamCityInteractionData& Used = Data.Interaction;
			for (int32 Item = 0; Item < Used.Items.Num(); ++Item)
			{
				if (!Slot.IsNone() && Used.Templates[Used.Items.Templates[Item]].Slot != Slot)
				{
					continue;
				}
				const FDreamCityId Block = Interaction->BlockOfPiece(Data, Used.Items.Pieces[Item]);
				if (Block.IsValid())
				{
					Out.FindOrAdd(Block).Add(Item);
				}
			}
			return Out;
		}
	};

	/** An item moved half a metre aside and fallen there, put back once nobody has seen it for ten minutes. */
	FDreamCityPieceState Knocked(const UDreamCityData& Data, const int32 Item, const double Aside = 50.0)
	{
		FDreamCityPieceState State;
		State.Where = EDreamCityPieceWhere::Moved;
		State.Transform = FTransform(FVector(0.0, Aside, 0.0)) * Data.Interaction.Items.TransformOf(Item);
		State.Off = DreamCity::Interaction::PieceOff::Knocked;
		State.Restore = EDreamCityPieceRestore::Unseen;
		State.RestoreAfter = 600.0;
		return State;
	}

	/** An item broken, nothing of it left where it stood, until a new round. */
	FDreamCityPieceState Broken()
	{
		FDreamCityPieceState State;
		State.Where = EDreamCityPieceWhere::Hidden;
		State.Off = DreamCity::Interaction::PieceOff::Broken;
		State.Restore = EDreamCityPieceRestore::Round;
		return State;
	}

	/** Two blocks of the town's, A and B, A with at least Need items and B with at least two; false where it has no such. */
	bool TwoBlocks(const TMap<FDreamCityId, TArray<int32>>& By, const int32 Need, FDreamCityId& OutA, FDreamCityId& OutB)
	{
		TArray<FDreamCityId> Ids;
		By.GetKeys(Ids);
		Ids.Sort();
		for (const FDreamCityId& Id : Ids)
		{
			if (!OutA.IsValid() && By[Id].Num() >= Need)
			{
				OutA = Id;
			}
			else if (!OutB.IsValid() && By[Id].Num() >= 2)
			{
				OutB = Id;
			}
		}
		return OutA.IsValid() && OutB.IsValid();
	}
}

namespace DreamCityInteractionBlocksTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBlocksQueryTest, "DreamCity.Interact.Blocks.APointCircleOrPolygonFallsAmongTheBlocksByTheirShapes",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBlocksQueryTest::RunTest(const FString& Parameters)
{
	// An L of a block, 20 m by 20 m less its top right quarter, and a 20 m square beside it sharing the L's lower right edge.
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	const FName Inner(TEXT("Inner"));
	Data->Blocks.Add(MakeBlock(0xB10C2, { FVector2D(2000, 0), FVector2D(4000, 0), FVector2D(4000, 2000), FVector2D(2000, 2000) }, Inner, { 3, 4, 5 }));
	Data->Blocks.Add(MakeBlock(0xB10C1, { FVector2D(0, 0), FVector2D(2000, 0), FVector2D(2000, 1000), FVector2D(1000, 1000), FVector2D(1000, 2000), FVector2D(0, 2000) },
		Inner, { 1, 2, 3 }));
	const FDreamCityId L = Data->Blocks[1].Id;
	const FDreamCityId Square = Data->Blocks[0].Id;

	TestEqual(TEXT("a point in the L"), DreamCity::Blocks::BlockAt(*Data, FVector2D(500, 500)), L);
	TestEqual(TEXT("a point in the square"), DreamCity::Blocks::BlockAt(*Data, FVector2D(3000, 500)), Square);
	TestFalse(TEXT("one in the L's bounds, not its shape: in none"), DreamCity::Blocks::BlockAt(*Data, FVector2D(1500, 1500)).IsValid());
	TestFalse(TEXT("one outside the city: in none"), DreamCity::Blocks::BlockAt(*Data, FVector2D(9000, 9000)).IsValid());

	TArray<FDreamCityId> Found;
	DreamCity::Blocks::BlocksWithin(*Data, FVector2D(1600, 1600), 300.0, Found);
	TestEqual(TEXT("a circle in the L's notch meets neither"), Found.Num(), 0);
	DreamCity::Blocks::BlocksWithin(*Data, FVector2D(1600, 1600), 450.0, Found);
	TestTrue(TEXT("grown to the square's edge, the square alone"), Found.Num() == 1 && Found[0] == Square);
	DreamCity::Blocks::BlocksWithin(*Data, FVector2D(1600, 1600), 700.0, Found);
	TestTrue(TEXT("grown to the L's too, both, by identity"), Found.Num() == 2 && Found[0] == L && Found[1] == Square);
	DreamCity::Blocks::BlocksWithin(*Data, FVector2D(500, 500), 10.0, Found);
	TestTrue(TEXT("a small circle inside the L, the L"), Found.Num() == 1 && Found[0] == L);

	const FVector2D InNotch[] = { FVector2D(1200, 1200), FVector2D(1800, 1200), FVector2D(1800, 1800) };
	DreamCity::Blocks::BlocksIn(*Data, InNotch, Found);
	TestEqual(TEXT("a polygon in the notch meets neither"), Found.Num(), 0);
	const FVector2D Across[] = { FVector2D(500, 500), FVector2D(2500, 500), FVector2D(2500, 600) };
	DreamCity::Blocks::BlocksIn(*Data, Across, Found);
	TestTrue(TEXT("one across both, both"), Found.Num() == 2 && Found[0] == L && Found[1] == Square);
	const FVector2D Round[] = { FVector2D(-100, -100), FVector2D(5000, -100), FVector2D(5000, 3000), FVector2D(-100, 3000) };
	DreamCity::Blocks::BlocksIn(*Data, Round, Found);
	TestEqual(TEXT("one round the city, both"), Found.Num(), 2);
	TestEqual(TEXT("a block's region"), DreamCity::Blocks::RegionOf(*Data, L), Inner);

	// Found again by its print: by identity; with another, the same where it is; not where too far, too unlike or of another
	// region.
	FDreamCityBlockPrint Print = DreamCity::Blocks::PrintOf(*Data, Data->Blocks[1]);
	bool bById = false;
	TestTrue(TEXT("by its identity"), DreamCity::Blocks::Follow(*Data, Print, &bById) == &Data->Blocks[1] && bById);
	Print.Id = FDreamCityId(EDreamCityIdKind::Face, 0xDEAD);
	TestTrue(TEXT("baked anew, by where it is"), DreamCity::Blocks::Follow(*Data, Print, &bById) == &Data->Blocks[1] && !bById);
	FDreamCityBlockPrint Moved = Print;
	Moved.Centroid += FVector2D(700.0, 0.0);
	TestTrue(TEXT("its middle 7 m off, still"), DreamCity::Blocks::Follow(*Data, Moved) == &Data->Blocks[1]);
	Moved.Centroid = Print.Centroid + FVector2D(0.0, -900.0);
	TestNull(TEXT("9 m off, not"), DreamCity::Blocks::Follow(*Data, Moved));
	FDreamCityBlockPrint Larger = Print;
	Larger.Area *= 3.0;
	TestNull(TEXT("a third the size it was, not"), DreamCity::Blocks::Follow(*Data, Larger));
	FDreamCityBlockPrint Elsewhere = Print;
	Elsewhere.Region = TEXT("Outer");
	TestNull(TEXT("of another region, not"), DreamCity::Blocks::Follow(*Data, Elsewhere));

	// Baked anew, its index made again.
	Data->Blocks[1].Id = FDreamCityId(EDreamCityIdKind::Face, 0xB10C3);
	TestEqual(TEXT("asked again, the block as it is now"), DreamCity::Blocks::BlockAt(*Data, FVector2D(500, 500)), Data->Blocks[1].Id);

	// Asked by a blueprint, identities as text.
	FString Named;
	TestTrue(TEXT("a blueprint's point in the L"), UDreamCityBlocksLibrary::BlockAt(Data.Get(), FVector2D(500, 500), Named) && Named == Data->Blocks[1].Id.ToString());
	TestFalse(TEXT("its point in none"), UDreamCityBlocksLibrary::BlockAt(Data.Get(), FVector2D(9000, 9000), Named) || !Named.IsEmpty());
	TestFalse(TEXT("of no city, none"), UDreamCityBlocksLibrary::BlockAt(nullptr, FVector2D(500, 500), Named));
	const TArray<FString> Near = UDreamCityBlocksLibrary::BlocksWithin(Data.Get(), FVector2D(1600, 1600), 700.0);
	TestTrue(TEXT("its circle, both, as text"), Near.Num() == 2 && Near.Contains(Data->Blocks[1].Id.ToString()) && Near.Contains(Square.ToString()));
	const TArray<FString> Over = UDreamCityBlocksLibrary::BlocksIn(Data.Get(), TArray<FVector2D>(Across, UE_ARRAY_COUNT(Across)));
	TestEqual(TEXT("its polygon, both"), Over.Num(), 2);
	FVector2D Centroid;
	double Area = 0.0;
	FName Region;
	TestTrue(TEXT("its block found"), UDreamCityBlocksLibrary::FindBlock(Data.Get(), Square.ToString(), Centroid, Area, Region)
		&& Centroid.Equals(FVector2D(3000, 1000), 0.1) && FMath::IsNearlyEqual(Area, 4000000.0) && Region == Inner);
	TestFalse(TEXT("a block of no such identity, none"), UDreamCityBlocksLibrary::FindBlock(Data.Get(), TEXT("no block"), Centroid, Area, Region));
	TestEqual(TEXT("its block's region"), UDreamCityBlocksLibrary::RegionOfBlock(Data.Get(), Square.ToString()), Inner);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBlocksCornersTest, "DreamCity.Interact.Blocks.OfTwoBlocksByTheSameRoadsThePrintFindsTheOneOfItsCorners",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBlocksCornersTest::RunTest(const FString& Parameters)
{
	// Two blocks 2 m apart round by the same roads, as large, of the same region: P turning from road 1 to road 2 at node 1, Q
	// from road 3 to road 4 at node 4.
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	FDreamCityNetwork& Network = Data->Network;
	Network.Nodes.SetNum(6);
	const auto AddSubEdge = [&Network](const uint64 Parent, const int32 Start, const int32 End)
	{
		FDreamCitySubEdge& SubEdge = Network.SubEdges.AddDefaulted_GetRef();
		SubEdge.Parent = FDreamCityId(EDreamCityIdKind::Edge, Parent);
		SubEdge.StartNode = Start;
		SubEdge.EndNode = End;
		SubEdge.StartParam = 0.0;
		SubEdge.EndParam = 1.0;
		return Network.SubEdges.Num() - 1;
	};
	const FName Region(TEXT("Inner"));
	FDreamCityBlock P = MakeBlock(0xC0A1, { FVector2D(0, 0), FVector2D(2000, 0), FVector2D(2000, 2000), FVector2D(0, 2000) }, Region, { 9 });
	FDreamCityBlock Q = MakeBlock(0xC0A2, { FVector2D(200, 0), FVector2D(2200, 0), FVector2D(2200, 2000), FVector2D(200, 2000) }, Region, { 9 });
	for (const TPair<int32, int32>& Roads : { TPair<int32, int32>(1, 2), TPair<int32, int32>(3, 4) })
	{
		FDreamCityBlock& Block = Roads.Key == 1 ? P : Q;
		const int32 First = Roads.Key == 1 ? 0 : 3;
		for (const int32 SubEdge : { AddSubEdge(Roads.Key, First, First + 1), AddSubEdge(Roads.Value, First + 1, First + 2) })
		{
			FDreamCityBlockSide& Side = Block.Sides.AddDefaulted_GetRef();
			Side.SubEdge = SubEdge;
			Side.bRight = true;
		}
	}
	Data->Blocks = { P, Q };

	const FDreamCityBlockPrint OfP = DreamCity::Blocks::PrintOf(*Data, Data->Blocks[0]);
	const FDreamCityBlockPrint OfQ = DreamCity::Blocks::PrintOf(*Data, Data->Blocks[1]);
	TestTrue(TEXT("a corner each, not the same"), OfP.Corners.Num() == 1 && OfQ.Corners.Num() == 1 && OfP.Corners[0] != OfQ.Corners[0]);

	// Baked anew, P's print set where Q's middle is: P by its corner, though Q is nearer; with no corners, Q.
	FDreamCityBlockPrint Print = OfP;
	Print.Id = FDreamCityId(EDreamCityIdKind::Face, 0xDEAD);
	Print.Centroid = Data->Blocks[1].Centroid;
	TestTrue(TEXT("P, by its corner"), DreamCity::Blocks::Follow(*Data, Print) == &Data->Blocks[0]);
	Print.Corners.Reset();
	TestTrue(TEXT("with none kept, the nearer"), DreamCity::Blocks::Follow(*Data, Print) == &Data->Blocks[1]);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBlocksSnapshotTest, "DreamCity.Interact.Blocks.ASnapshotPutsItsBlocksBackAndLeavesTheRest",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBlocksSnapshotTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this, /*bBoxes*/ true));
	if (!Data)
	{
		return false;
	}
	FTown Town(*Data);
	if (!TestNotNull(TEXT("the world's interaction"), Town.Interaction))
	{
		return false;
	}
	UDreamCityInteractionSubsystem& Interaction = *Town.Interaction;
	const TMap<FDreamCityId, TArray<int32>> By = Town.ItemsByBlock(*Data);
	FDreamCityId A;
	FDreamCityId B;
	if (!TestTrue(TEXT("two blocks of the town with its pieces"), TwoBlocks(By, 4, A, B)))
	{
		return false;
	}
	const FDreamCityInteractionItems& Items = Data->Interaction.Items;
	const TArray<int32>& InA = By[A];
	const TArray<int32>& InB = By[B];
	const FDreamCityId A0 = Items.Pieces[InA[0]];
	const FDreamCityId A1 = Items.Pieces[InA[1]];
	const FDreamCityId A2 = Items.Pieces[InA[2]];
	const FDreamCityId A3 = Items.Pieces[InA[3]];
	const FDreamCityId B0 = Items.Pieces[InB[0]];
	const FDreamCityId B1 = Items.Pieces[InB[1]];
	// A piece of A's that is no item, hidden by a shop's room.
	const TSet<FDreamCityId> Moving = DreamCity::Drawn::MovingPieces(Data->Interaction);
	FDreamCityId Owned;
	for (const FDreamCityInstanceGroup& Group : Data->StreetPieces)
	{
		for (const FDreamCityId& Piece : Group.Instances)
		{
			if (!Owned.IsValid() && !Moving.Contains(Piece) && Interaction.BlockOfPiece(*Data, Piece) == A)
			{
				Owned = Piece;
			}
		}
	}

	// In A, one knocked over, one broken, a game's flags on a third, what the room hid; in B, one knocked over.
	const FDreamCityPieceState KnockedA0 = Knocked(*Data, InA[0]);
	Interaction.SetPieceState(*Data, A0, KnockedA0);
	Interaction.SetPieceState(*Data, A1, Broken());
	Interaction.SetPieceFlags(*Data, A2, 0x3u);
	if (Owned.IsValid())
	{
		Interaction.HidePiece(*Data, Owned, TEXT("Room.1"));
	}
	Interaction.SetPieceState(*Data, B0, Knocked(*Data, InB[0]));
	TestEqual(TEXT("three of A's changed, not what its owner hid"), Interaction.NumChangedIn(*Data, A), 3);

	const FDreamCityId Taken[] = { A };
	const FDreamCityBlockSnapshot Snapshot = Interaction.CaptureBlocks(*Data, Taken);
	TestTrue(TEXT("A's print"), Snapshot.Prints.Num() == 1 && Snapshot.Prints[0].Id == A && !Snapshot.bWhole);
	TestEqual(TEXT("A's three pieces kept, the room's not"), Snapshot.Pieces.Num(), 3);
	TestTrue(TEXT("each kept by its block and where it was baked"), Snapshot.Pieces.Num() == 3 && Algo::AllOf(Snapshot.Pieces, [&A](const FDreamCityBlockPieceSaved& Each)
	{
		return Each.Block == A && Each.bBakedKnown;
	}));

	// Things go on: A's knocked one put back, its broken one too, another knocked over, the flags changed, the room's let go;
	// B's other knocked over too.
	Interaction.RestorePiece(*Data, A0);
	Interaction.RestorePiece(*Data, A1);
	Interaction.SetPieceState(*Data, A3, Knocked(*Data, InA[3]));
	Interaction.SetPieceFlags(*Data, A2, 0x5u);
	if (Owned.IsValid())
	{
		Interaction.RestoreOwned(TEXT("Room.1"));
	}
	Interaction.SetPieceState(*Data, B1, Knocked(*Data, InB[1]));

	const FDreamCityBlockRestoreReport Report = Interaction.RestoreBlocks(*Data, Snapshot);
	TestTrue(TEXT("its block by identity"), Report.Blocks.Num() == 1 && Report.Blocks[0].How == EDreamCityBlockRestored::Direct && Report.Blocks[0].Now == A);
	TestTrue(TEXT("its three set, none lost, one other put back"), Report.Direct == 3 && Report.Followed == 0 && Report.Lost == 0 && Report.PutBack == 1);
	const FDreamCityPieceState* IsA0 = Interaction.PieceStateOf(*Data, A0);
	TestTrue(TEXT("A's first knocked over where it was"), IsA0 && IsA0->Where == EDreamCityPieceWhere::Moved && IsA0->Transform.Equals(KnockedA0.Transform, 0.1)
		&& (IsA0->Off & DreamCity::Interaction::PieceOff::Knocked));
	const FDreamCityPieceState* IsA1 = Interaction.PieceStateOf(*Data, A1);
	TestTrue(TEXT("its second broken"), IsA1 && (IsA1->Off & DreamCity::Interaction::PieceOff::Broken) && IsA1->Where == EDreamCityPieceWhere::Hidden);
	TestEqual(TEXT("its third's flags as they were"), Interaction.GetPieceFlags(*Data, A2), 0x3u);
	TestNull(TEXT("its fourth as baked"), Interaction.PieceStateOf(*Data, A3));
	if (Owned.IsValid())
	{
		TestNull(TEXT("what its room let go of left as it is"), Interaction.PieceStateOf(*Data, Owned));
	}
	TestNotNull(TEXT("B's first knocked over still"), Interaction.PieceStateOf(*Data, B0));
	TestNotNull(TEXT("B's second too: no part of the snapshot"), Interaction.PieceStateOf(*Data, B1));

	// What an owner hid as the snapshot is taken back is left hidden.
	if (Owned.IsValid())
	{
		Interaction.HidePiece(*Data, Owned, TEXT("Room.1"));
		Interaction.RestoreBlocks(*Data, Snapshot);
		const FDreamCityPieceState* Hid = Interaction.PieceStateOf(*Data, Owned);
		TestTrue(TEXT("what its room hides hidden still"), Hid && Hid->Where == EDreamCityPieceWhere::Hidden && Hid->Owner == TEXT("Room.1"));
	}

	// The whole city's: every block, and B's two as they are.
	const FDreamCityBlockSnapshot Whole = Interaction.CaptureBlocks(*Data, {});
	TestTrue(TEXT("of the whole city, every block's print"), Whole.bWhole && Whole.Prints.Num() == Data->Blocks.Num());
	Interaction.RestoreAll();
	const FDreamCityBlockRestoreReport All = Interaction.RestoreBlocks(*Data, Whole);
	TestTrue(TEXT("taken back, B's two knocked over again"), Interaction.PieceStateOf(*Data, B0) && Interaction.PieceStateOf(*Data, B1) && All.Lost == 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBlocksResetTest, "DreamCity.Interact.Blocks.ABlockPutBackAsBakedKeepsItsDoorsLocksAsAGameSetThem",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBlocksResetTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Doors::BakeDoorTown(*this));
	if (!Data)
	{
		return false;
	}
	FTown Town(*Data);
	if (!TestNotNull(TEXT("the world's interaction"), Town.Interaction))
	{
		return false;
	}
	UDreamCityInteractionSubsystem& Interaction = *Town.Interaction;
	// Two gates of a block -- they stay open once opened -- and its machine.
	const TMap<FDreamCityId, TArray<int32>> Gates = Town.ItemsByBlock(*Data, TEXT("Gate"));
	FDreamCityId Block;
	for (const TPair<FDreamCityId, TArray<int32>>& Each : Gates)
	{
		Block = !Block.IsValid() && Each.Value.Num() >= 2 ? Each.Key : Block;
	}
	if (!TestTrue(TEXT("a block with two gates"), Block.IsValid()))
	{
		return false;
	}
	const int32 Locked = Gates[Block][0];
	const int32 Open = Gates[Block][1];
	const TArray<int32> Machines = Town.ItemsByBlock(*Data, TEXT("Machine")).FindRef(Block);
	if (!TestTrue(TEXT("a machine of the block"), !Machines.IsEmpty()))
	{
		return false;
	}
	const FDreamCityId Machine = Data->Interaction.Items.Pieces[Machines[0]];
	const FDreamCitySpotUser Player = FDreamCitySpotUser::OfPlayer(0);

	// The story's lock on one, the other opened, a game's flags on the machine.
	TestTrue(TEXT("the story locks a gate"), Interaction.SetDoorAccess(*Data, Locked, EDreamCityDoorAccess::Locked, TEXT("Story")));
	TestTrue(TEXT("the other opened"), Interaction.OpenDoor(*Data, Open, Player, EDreamCityDoorSide::Outside, /*bForce*/ true));
	Town.Tick(1.0);
	TestTrue(TEXT("open"), Interaction.DoorOpenOf(*Data, Open) != 0.0f);
	Interaction.SetPieceFlags(*Data, Machine, 0x1u);

	// Taken: the gate open and the machine's flags, not the lock.
	const FDreamCityId Of[] = { Block };
	const FDreamCityBlockSnapshot Snapshot = Interaction.CaptureBlocks(*Data, Of);
	TestFalse(TEXT("no lock kept"), Snapshot.Pieces.ContainsByPredicate([](const FDreamCityBlockPieceSaved& Each) { return Each.Saved.State.DoorAccess != 0; }));
	TestFalse(TEXT("nor the locked gate, nothing else of it changed"), Snapshot.Pieces.ContainsByPredicate([&](const FDreamCityBlockPieceSaved& Each)
	{
		return Each.Saved.Piece == Data->Interaction.Items.Pieces[Locked];
	}));

	// Put back as baked: the gate shut, the flags gone, the lock the story's still.
	const int32 Put = Interaction.ResetBlocks(*Data, Of);
	TestEqual(TEXT("two put back"), Put, 2);
	TestEqual(TEXT("the gate shut"), Interaction.DoorOpenOf(*Data, Open), 0.0f);
	TestEqual(TEXT("the machine's flags gone"), Interaction.GetPieceFlags(*Data, Machine), 0u);
	const FDreamCityPieceState* Lock = Interaction.PieceStateOf(*Data, Data->Interaction.Items.Pieces[Locked]);
	TestTrue(TEXT("the story's lock kept"), Lock && Lock->DoorAccess != 0 && Lock->Owner == TEXT("Story"));
	TestEqual(TEXT("nothing of the block changed now"), Interaction.NumChangedIn(*Data, Block), 0);

	// The story lets it go; the snapshot taken back: the gate open again, the flags, and still no lock.
	Interaction.SetDoorAccess(*Data, Locked, {}, TEXT("Story"));
	const FDreamCityBlockRestoreReport Report = Interaction.RestoreBlocks(*Data, Snapshot);
	TestTrue(TEXT("taken back"), Report.Direct == 2 && Report.Lost == 0);
	TestTrue(TEXT("the gate open again"), Interaction.DoorOpenOf(*Data, Open) != 0.0f);
	TestEqual(TEXT("the flags again"), Interaction.GetPieceFlags(*Data, Machine), 0x1u);
	const FDreamCityPieceState* Unlocked = Interaction.PieceStateOf(*Data, Data->Interaction.Items.Pieces[Locked]);
	TestTrue(TEXT("no lock come back with it"), !Unlocked || Unlocked->DoorAccess == 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBlocksFollowTest, "DreamCity.Interact.Blocks.ASnapshotFollowsItsBlocksIntoACityBakedAnew",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBlocksFollowTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this, /*bBoxes*/ true));
	const TStrongObjectPtr<UDreamCityData> Again(DreamCityTests::Interaction::BakeUsedTown(*this, /*bBoxes*/ true));
	if (!Data || !Again)
	{
		return false;
	}
	FDreamCityBlockSnapshot Snapshot;
	FDreamCityId A;
	FDreamCityId B;
	TArray<FDreamCityId> InA;
	TArray<FDreamCityId> InB;
	{
		FTown Town(*Data);
		if (!TestNotNull(TEXT("the world's interaction"), Town.Interaction))
		{
			return false;
		}
		const TMap<FDreamCityId, TArray<int32>> By = Town.ItemsByBlock(*Data, TEXT("Bench"));
		if (!TestTrue(TEXT("two blocks of the town with its benches"), TwoBlocks(By, 3, A, B)))
		{
			return false;
		}
		for (int32 Index = 0; Index < 3; ++Index)
		{
			InA.Add(Data->Interaction.Items.Pieces[By[A][Index]]);
			Town.Interaction->SetPieceState(*Data, InA.Last(), Knocked(*Data, By[A][Index]));
		}
		InB.Add(Data->Interaction.Items.Pieces[By[B][0]]);
		Town.Interaction->SetPieceState(*Data, InB[0], Knocked(*Data, By[B][0]));
		const FDreamCityId Taken[] = { A, B };
		Snapshot = Town.Interaction->CaptureBlocks(*Data, Taken);
		TestEqual(TEXT("four pieces kept"), Snapshot.Pieces.Num(), 4);
	}

	// Baked anew: A's identity another and one of its pieces' too, the rest where they were; B's another and of another region.
	const FDreamCityId NewA(EDreamCityIdKind::Face, A.Value ^ 0xA5A5A5A5ull);
	const FDreamCityId NewPiece(InA[2].Kind, InA[2].Value ^ 0x5A5A5A5Aull);
	for (FDreamCityBlock& Block : Again->Blocks)
	{
		if (Block.Id == B)
		{
			Block.Id = FDreamCityId(EDreamCityIdKind::Face, B.Value ^ 0xA5A5A5A5ull);
			Block.Region = TEXT("Elsewhere");
		}
		Block.Id = Block.Id == A ? NewA : Block.Id;
	}
	FDreamCityInteractionItems& Items = Again->Interaction.Items;
	for (FDreamCityId& Piece : Items.Pieces)
	{
		Piece = Piece == InA[2] ? NewPiece : Piece;
	}
	for (FDreamCityInstanceGroup& Group : Again->StreetPieces)
	{
		for (FDreamCityId& Piece : Group.Instances)
		{
			Piece = Piece == InA[2] ? NewPiece : Piece;
		}
	}

	FTown Town(*Again);
	AddExpectedMessage(TEXT("DCI1025"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1, false);
	const FDreamCityBlockRestoreReport Report = Town.Interaction->RestoreBlocks(*Again, Snapshot);
	const FDreamCityBlockRestored* OfA = Report.Blocks.FindByPredicate([&A](const FDreamCityBlockRestored& Each) { return Each.Block == A; });
	const FDreamCityBlockRestored* OfB = Report.Blocks.FindByPredicate([&B](const FDreamCityBlockRestored& Each) { return Each.Block == B; });
	TestTrue(TEXT("A found again by its print"), OfA && OfA->How == EDreamCityBlockRestored::Followed && OfA->Now == NewA);
	TestTrue(TEXT("two of its pieces by identity, one found again by its slot and place"), OfA && OfA->Direct == 2 && OfA->Followed == 1 && OfA->Lost == 0);
	TestTrue(TEXT("B, of another region, not found: its piece lost"), OfB && OfB->How == EDreamCityBlockRestored::Default && OfB->Lost == 1);
	const FDreamCityPieceState* Followed = Town.Interaction->PieceStateOf(*Again, NewPiece);
	TestTrue(TEXT("the piece found again knocked over"), Followed && Followed->Where == EDreamCityPieceWhere::Moved);
	TestNotNull(TEXT("the others by identity knocked over"), Town.Interaction->PieceStateOf(*Again, InA[0]));
	TestNull(TEXT("B's as baked"), Town.Interaction->PieceStateOf(*Again, InB[0]));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBlocksBlueprintTest, "DreamCity.Interact.Blocks.ABlueprintTakesAndPutsBackBlocksByTheirNames",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBlocksBlueprintTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this, /*bBoxes*/ true));
	if (!Data)
	{
		return false;
	}
	FTown Town(*Data, /*bKeeper*/ true);
	if (!TestNotNull(TEXT("the world's interaction"), Town.Interaction) || !TestNotNull(TEXT("the city's interaction component"), Town.Keeper))
	{
		return false;
	}
	UDreamCityInteractionSubsystem& Interaction = *Town.Interaction;
	UDreamCityInteractionComponent& Keeper = *Town.Keeper;
	const TMap<FDreamCityId, TArray<int32>> By = Town.ItemsByBlock(*Data, TEXT("Bench"));
	FDreamCityId A;
	FDreamCityId B;
	if (!TestTrue(TEXT("two blocks of the town with benches"), TwoBlocks(By, 2, A, B)))
	{
		return false;
	}
	const FDreamCityInteractionItems& Items = Data->Interaction.Items;
	const int32 ItemA = By[A][0];
	const int32 ItemB = By[B][0];
	const FDreamCityId PieceA = Items.Pieces[ItemA];
	const FDreamCityId PieceB = Items.Pieces[ItemB];
	Interaction.SetPieceState(*Data, PieceA, Knocked(*Data, ItemA));
	Interaction.SetPieceState(*Data, PieceB, Knocked(*Data, ItemB));
	TestEqual(TEXT("A's one changed, asked by name"), Keeper.NumChangedIn(A.ToString()), 1);
	TestEqual(TEXT("a name of no block, none"), Keeper.NumChangedIn(TEXT("no block")), 0);

	// Taken of A by name, a name of no block among them said and left out.
	AddExpectedMessage(TEXT("DCI1026"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 2, false);
	const FDreamCityBlockSnapshot Snapshot = Keeper.CaptureBlocks({ A.ToString(), TEXT("no block") });
	TestTrue(TEXT("of A alone"), Snapshot.Prints.Num() == 1 && Snapshot.Prints[0].Id == A && Snapshot.Pieces.Num() == 1 && !Snapshot.bWhole);
	const FDreamCityBlockSnapshot Nothing = Keeper.CaptureBlocks({ TEXT("no block") });
	TestTrue(TEXT("of names of no block, nothing -- not the whole city"), Nothing.Prints.IsEmpty() && Nothing.Pieces.IsEmpty() && !Nothing.bWhole);

	// Both put back as baked; A taken back.
	TestEqual(TEXT("A and B put back by name"), Keeper.ResetBlocks({ A.ToString(), B.ToString() }), 2);
	const FDreamCityBlockRestoreReport Report = Keeper.RestoreBlocks(Snapshot);
	TestTrue(TEXT("its one set, by identity"), Report.Direct == 1 && Report.Lost == 0 && Report.BlocksFollowed == 0 && Report.BlocksNotFound == 0);
	TestNotNull(TEXT("A's knocked over again"), Interaction.PieceStateOf(*Data, PieceA));
	TestNull(TEXT("B's as baked"), Interaction.PieceStateOf(*Data, PieceB));

	// None named, the whole city.
	const FDreamCityBlockSnapshot Whole = Keeper.CaptureBlocks({});
	TestTrue(TEXT("none named, the whole city"), Whole.bWhole && Whole.Prints.Num() == Data->Blocks.Num());
	TestEqual(TEXT("none named, the whole city put back"), Keeper.ResetBlocks({}), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBlocksSpreadTest, "DreamCity.Interact.Blocks.SpreadOverFramesBlocksComeOutAsSetAllAtOnce",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBlocksSpreadTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this, /*bBoxes*/ true));
	if (!Data)
	{
		return false;
	}
	FTown Town(*Data);
	if (!TestNotNull(TEXT("the world's interaction"), Town.Interaction))
	{
		return false;
	}
	UDreamCityInteractionSubsystem& Interaction = *Town.Interaction;
	const FDreamCityInteractionData& Used = Data->Interaction;

	// The pieces of a slot of the town's first three blocks: half knocked over, half broken, as taken; all knocked further
	// over before each taking back.
	const TMap<FDreamCityId, TArray<int32>> By = Town.ItemsByBlock(*Data);
	TArray<FDreamCityId> Blocks;
	By.GetKeys(Blocks);
	Blocks.Sort();
	Blocks.SetNum(FMath::Min(Blocks.Num(), 3));
	TArray<int32> Chosen;
	for (const FDreamCityId& Block : Blocks)
	{
		for (const int32 Item : By[Block])
		{
			if (!Used.Templates[Used.Items.Templates[Item]].Slot.IsNone())
			{
				Chosen.Add(Item);
			}
		}
	}
	if (!TestTrue(TEXT("pieces enough to spread"), Chosen.Num() >= 20))
	{
		return false;
	}
	for (int32 Each = 0; Each < Chosen.Num(); ++Each)
	{
		Interaction.SetPieceState(*Data, Used.Items.Pieces[Chosen[Each]], Each % 2 == 0 ? Knocked(*Data, Chosen[Each]) : Broken());
	}
	const FDreamCityBlockSnapshot Snapshot = Interaction.CaptureBlocks(*Data, Blocks);
	const auto Mess = [&]()
	{
		Interaction.RestoreAll();
		for (const int32 Item : Chosen)
		{
			Interaction.SetPieceState(*Data, Used.Items.Pieces[Item], Knocked(*Data, Item, 120.0));
		}
	};
	// How every piece of the town stands, but when it changed.
	const auto Standing = [&]()
	{
		TArray<FString> Out;
		for (int32 Item = 0; Item < Used.Items.Num(); ++Item)
		{
			const FDreamCityId& Piece = Used.Items.Pieces[Item];
			const FDreamCityPieceState* State = Interaction.PieceStateOf(*Data, Piece);
			Out.Add(!State ? FString(TEXT("-")) : FString::Printf(TEXT("%d %u %u %s"), static_cast<int32>(State->Where), State->Off, Interaction.GetPieceFlags(*Data, Piece),
				*State->Transform.GetLocation().ToString()));
		}
		return Out;
	};

	// All at once.
	Mess();
	const FDreamCityBlockRestoreReport AtOnce = Interaction.RestoreBlocks(*Data, Snapshot);
	TestFalse(TEXT("all at once, done as asked"), Interaction.IsSettingBlocks());
	TestEqual(TEXT("in a frame"), Interaction.GetBlockSpreadStats().Frames, 1);
	const TArray<FString> Once = Standing();

	// Spread, five a frame (the world ticked a frame at a time, as a game's): done over frames, the same; where pieces changed told only as the last is set.
	Mess();
	int32 Areas = 0;
	int32 Set = 0;
	const FDelegateHandle Hearing = Interaction.OnAreaChanged.AddLambda([&Areas](const UDreamCityData&, const FBox&, const FBox&) { ++Areas; });
	const FDelegateHandle SetHearing = Interaction.OnBlocksSet.AddLambda([&Set](const UDreamCityData&) { ++Set; });
	FDreamCityBlockSpread Spread;
	Spread.bSpread = true;
	Spread.PiecesPerFrame = 5;
	Interaction.SetBlockSpread(Spread);
	const FDreamCityBlockRestoreReport Spreading = Interaction.RestoreBlocks(*Data, Snapshot);
	TestTrue(TEXT("spread, being set still"), Interaction.IsSettingBlocks());
	TestTrue(TEXT("its report as all at once but what is to be put back"), Spreading.Direct == AtOnce.Direct && Spreading.Lost == AtOnce.Lost && Spreading.PutBack >= AtOnce.PutBack);
	int32 Frames = 1;
	bool bToldEarly = false;
	while (Interaction.IsSettingBlocks() && Frames < 1000)
	{
		bToldEarly |= Areas > 0 || Set > 0;
		++GFrameCounter;
		Town.World.Tick(0.05f);
		++Frames;
	}
	TestFalse(TEXT("nothing told as it was set"), bToldEarly);
	TestTrue(TEXT("told as it was all set"), Areas > 0 && Set == 1);
	const int32 Steps = Interaction.GetBlockSpreadStats().Pieces;
	TestTrue(TEXT("over as many frames as five a frame takes"), Frames > 1 && Frames == (Steps + 4) / 5 && Interaction.GetBlockSpreadStats().Frames == Frames);
	TestTrue(TEXT("every piece of the town as all at once"), Standing() == Once);

	// Put back as baked, spread: none of its blocks changed as it is done.
	const int32 ToPut = Interaction.ResetBlocks(*Data, Blocks);
	TestTrue(TEXT("put back over frames"), ToPut > 5 && Interaction.IsSettingBlocks());
	for (int32 Frame = 0; Interaction.IsSettingBlocks() && Frame < 1000; ++Frame)
	{
		++GFrameCounter;
		Town.World.Tick(0.05f);
	}
	int32 Left = 0;
	for (const FDreamCityId& Block : Blocks)
	{
		Left += Interaction.NumChangedIn(*Data, Block);
	}
	TestEqual(TEXT("its blocks as baked"), Left, 0);

	// Finished at once when asked, and before blocks are taken again.
	Mess();
	Interaction.RestoreBlocks(*Data, Snapshot);
	Interaction.FinishBlocks();
	TestTrue(TEXT("finished when asked, the same"), !Interaction.IsSettingBlocks() && Standing() == Once);
	Mess();
	Interaction.RestoreBlocks(*Data, Snapshot);
	const FDreamCityBlockSnapshot Again = Interaction.CaptureBlocks(*Data, Blocks);
	TestTrue(TEXT("taken again, finished first"), !Interaction.IsSettingBlocks() && Again.Pieces.Num() == Snapshot.Pieces.Num());

	// Off again: all at once as before.
	Interaction.SetBlockSpread(FDreamCityBlockSpread());
	Mess();
	Interaction.RestoreBlocks(*Data, Snapshot);
	TestTrue(TEXT("off, all at once again"), !Interaction.IsSettingBlocks() && Standing() == Once);
	Interaction.OnAreaChanged.Remove(Hearing);
	Interaction.OnBlocksSet.Remove(SetHearing);
	return true;
}
}

namespace DreamCityInteractionBlocksTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBlocksTimingTest, "CityPerf.Interact.Blocks.RestoringTwoHundredPiecesTakesAMillisecond",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBlocksTimingTest::RunTest(const FString& Parameters)
{
	constexpr int32 Wanted = 200;
	constexpr int32 Rounds = 15;
	constexpr double BudgetMs = 1.0;
	// The test town's sidewalks dressed closer, for as many pieces.
	const FString Closer = FString(DreamCityTests::Interaction::Profiles).Replace(TEXT("Gap(Size = 6m, Scalable)"), TEXT("Gap(Size = 1m, Scalable)"));
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this, /*bBoxes*/ true, *Closer));
	if (!Data)
	{
		return false;
	}
	FTown Town(*Data);
	if (!TestNotNull(TEXT("the world's interaction"), Town.Interaction))
	{
		return false;
	}
	UDreamCityInteractionSubsystem& Interaction = *Town.Interaction;
	const FDreamCityInteractionData& Used = Data->Interaction;

	// Up to 200 pieces of the town's blocks, those of a slot, block by block; every other one knocked over, the rest broken.
	const TMap<FDreamCityId, TArray<int32>> By = Town.ItemsByBlock(*Data);
	TArray<FDreamCityId> Blocks;
	By.GetKeys(Blocks);
	Blocks.Sort();
	TArray<int32> Chosen;
	TArray<FDreamCityId> Taken;
	for (const FDreamCityId& Block : Blocks)
	{
		const int32 Before = Chosen.Num();
		for (const int32 Item : By[Block])
		{
			if (Chosen.Num() < Wanted && !Used.Templates[Used.Items.Templates[Item]].Slot.IsNone())
			{
				Chosen.Add(Item);
			}
		}
		if (Chosen.Num() > Before)
		{
			Taken.Add(Block);
		}
	}
	if (Chosen.Num() < Wanted)
	{
		AddWarning(FString::Printf(TEXT("the town has %d pieces of a slot in its blocks, not %d: timed with those"), Chosen.Num(), Wanted));
	}
	const auto Mess = [&](const double Aside)
	{
		for (int32 Each = 0; Each < Chosen.Num(); ++Each)
		{
			Interaction.SetPieceState(*Data, Used.Items.Pieces[Chosen[Each]], Each % 2 == 0 ? Knocked(*Data, Chosen[Each], Aside) : Broken());
		}
	};
	Mess(50.0);

	double Started = FPlatformTime::Seconds();
	const FDreamCityBlockSnapshot Snapshot = Interaction.CaptureBlocks(*Data, Taken);
	const double CaptureMs = (FPlatformTime::Seconds() - Started) * 1000.0;
	TestEqual(TEXT("every chosen piece in the snapshot"), Snapshot.Pieces.Num(), Chosen.Num());

	// Taken back over the town as baked, and over the same pieces changed otherwise; and put back as baked.
	TArray<double> FromBaked;
	TArray<double> FromChanged;
	TArray<double> Reset;
	int32 Set = 0;
	for (int32 Round = 0; Round < Rounds; ++Round)
	{
		Interaction.RestoreAll();
		Started = FPlatformTime::Seconds();
		Set = Interaction.RestoreBlocks(*Data, Snapshot).Direct;
		FromBaked.Add((FPlatformTime::Seconds() - Started) * 1000.0);

		Mess(120.0);
		Started = FPlatformTime::Seconds();
		Interaction.RestoreBlocks(*Data, Snapshot);
		FromChanged.Add((FPlatformTime::Seconds() - Started) * 1000.0);

		Started = FPlatformTime::Seconds();
		Interaction.ResetBlocks(*Data, Taken);
		Reset.Add((FPlatformTime::Seconds() - Started) * 1000.0);
	}
	TestEqual(TEXT("every chosen piece set"), Set, Chosen.Num());

	const auto Median = [](TArray<double> Times)
	{
		Times.Sort();
		return Times.IsEmpty() ? 0.0 : Times[Times.Num() / 2];
	};
	const auto Worst = [](const TArray<double>& Times)
	{
		double Most = 0.0;
		for (const double Time : Times)
		{
			Most = FMath::Max(Most, Time);
		}
		return Most;
	};
	AddInfo(FString::Printf(TEXT("%d pieces in %d blocks, %d rounds; ms, median / worst"), Chosen.Num(), Taken.Num(), Rounds));
	AddInfo(FString::Printf(TEXT("capture: %.3f"), CaptureMs));
	AddInfo(FString::Printf(TEXT("restore over the town as baked: %.3f / %.3f"), Median(FromBaked), Worst(FromBaked)));
	AddInfo(FString::Printf(TEXT("restore over the pieces changed otherwise: %.3f / %.3f"), Median(FromChanged), Worst(FromChanged)));
	AddInfo(FString::Printf(TEXT("reset as baked: %.3f / %.3f"), Median(Reset), Worst(Reset)));

	// Spread, as many a frame or so long a frame: the longest frame's share, the last's with where pieces changed told.
	const auto SpreadRounds = [&](const FDreamCityBlockSpread& Spread, const TCHAR* Name)
	{
		Interaction.SetBlockSpread(Spread);
		TArray<double> Worsts;
		TArray<double> Tells;
		TArray<double> Totals;
		TArray<double> ResetWorsts;
		TArray<double> Asked;
		int32 Frames = 0;
		const auto Run = [&]()
		{
			for (int32 Frame = 0; Interaction.IsSettingBlocks() && Frame < 10000; ++Frame)
			{
				++GFrameCounter;
				Town.World.Tick(0.05f);
			}
		};
		for (int32 Round = 0; Round < Rounds; ++Round)
		{
			Mess(120.0);
			const double Asking = FPlatformTime::Seconds();
			Interaction.RestoreBlocks(*Data, Snapshot);
			Asked.Add((FPlatformTime::Seconds() - Asking) * 1000.0);
			Run();
			const FDreamCityBlockSpreadStats Stats = Interaction.GetBlockSpreadStats();
			Worsts.Add(Stats.WorstMilliseconds);
			Tells.Add(Stats.TellMilliseconds);
			Totals.Add(Stats.TotalMilliseconds);
			Frames = Stats.Frames;
			Interaction.ResetBlocks(*Data, Taken);
			Run();
			ResetWorsts.Add(Interaction.GetBlockSpreadStats().WorstMilliseconds);
			Interaction.RestoreBlocks(*Data, Snapshot);
			Run();
		}
		Interaction.SetBlockSpread(FDreamCityBlockSpread());
		AddInfo(FString::Printf(TEXT("spread %s: %d frames; the frame asked, working out and its share, %.3f / %.3f; worst frame %.3f / %.3f, of it telling %.3f; all frames %.3f; reset's worst frame %.3f / %.3f"), Name, Frames,
			Median(Asked), Worst(Asked), Median(Worsts), Worst(Worsts), Median(Tells), Median(Totals), Median(ResetWorsts), Worst(ResetWorsts)));
		return Median(Worsts);
	};
	FDreamCityBlockSpread Fifty;
	Fifty.bSpread = true;
	Fifty.PiecesPerFrame = 50;
	SpreadRounds(Fifty, TEXT("50 a frame"));
	FDreamCityBlockSpread Twenty = Fifty;
	Twenty.PiecesPerFrame = 20;
	SpreadRounds(Twenty, TEXT("20 a frame"));
	FDreamCityBlockSpread HalfMs = Fifty;
	HalfMs.PiecesPerFrame = 1000;
	HalfMs.MillisecondsPerFrame = 0.5f;
	SpreadRounds(HalfMs, TEXT("0.5 ms a frame"));
	if (Median(FromBaked) > BudgetMs || Median(FromChanged) > BudgetMs)
	{
		AddWarning(FString::Printf(TEXT("restoring %d pieces takes over %.1f ms"), Chosen.Num(), BudgetMs));
	}
	return true;
}
}

#endif
