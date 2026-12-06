// Copyright DreamMoon. All Rights Reserved.

// A city's pieces that break (Kits.md, react: Break), as they are hit: a bench broken is drawn with what is left of it where
// it stood, its seats put off -- whoever sat on one put out -- told broken, its pieces flung, each a body of its own and then
// drawn where it lies; broken once, it breaks no more; put back, what flew from it gone. Over a save what is left of it is
// kept, what flew not. A door broken open stands open whatever its lock, told opened and forced, and shuts as it is put
// back. An asset baked before pieces broke so, its piece put away whole, said.

#include "DreamCityActor.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityData.h"
#include "DreamCityDoorFixture.h"
#include "DreamCityInteraction.h"
#include "DreamCityInteractionEvents.h"
#include "DreamCityInteractionFixture.h"
#include "DreamCityInteractionSubsystem.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityInteractionBreakTests
{
	/** The used town's kit, its bench breaking: a cylinder left, three of the engine's shapes flung. */
	FString BreakingKit()
	{
		FString Text = DreamCityTests::Interaction::Kit;
		Text.ReplaceInline(TEXT("react { Knock = Tip; Mass = 45kg; }"),
			TEXT("react { Knock = Break; Mass = 45kg; Broken = \"/Engine/BasicShapes/Cylinder\"; Pieces = (\"/Engine/BasicShapes/Cube\", \"/Engine/BasicShapes/Sphere\", \"/Engine/BasicShapes/Cone\"); }"));
		return Text;
	}

	/** A world with a town drawn by a preview, its pieces as boxes, and the pieces' and doors' events told among its agents. */
	struct FTown
	{
		DreamCityTests::FPhysicsWorld World;
		UDreamCityInteractionSubsystem* Interaction = nullptr;
		UDreamCityAgentsSubsystem* Agents = nullptr;
		ADreamCityActor* CityActor = nullptr;
		TArray<FDreamCityAgentEvent> Told;
		FDelegateHandle Hearing;

		explicit FTown(UDreamCityData& Data)
		{
			Interaction = UDreamCityInteractionSubsystem::Get(&World.Get());
			Agents = UDreamCityAgentsSubsystem::Get(&World.Get());
			CityActor = World.Get().SpawnActor<ADreamCityActor>();
			CityActor->City = &Data;
			CityActor->Redraw();
			if (Agents)
			{
				Agents->SetHourOfDay(12.0f);
				Hearing = Agents->OnAgentEvent.AddLambda([this](const FDreamCityAgentEvent& Event) { Told.Add(Event); });
			}
			Tick(0.1);
		}

		~FTown()
		{
			if (Agents)
			{
				Agents->OnAgentEvent.Remove(Hearing);
			}
		}

		void Tick(const double Seconds)
		{
			for (double Done = 0.0; Done < Seconds; Done += 1.0 / 60.0)
			{
				World.Tick(1.0f / 60.0f);
			}
		}

		const FDreamCityAgentEvent* Last(const FGameplayTag& Tag) const
		{
			for (int32 Index = Told.Num() - 1; Index >= 0; --Index)
			{
				if (Told[Index].Tag == Tag)
				{
					return &Told[Index];
				}
			}
			return nullptr;
		}
	};

	int32 FirstOf(const UDreamCityData& City, const FName Slot)
	{
		const FDreamCityInteractionData& Used = City.Interaction;
		for (int32 Item = 0; Item < Used.Items.Num(); ++Item)
		{
			if (Used.Templates[Used.Items.Templates[Item]].Slot == Slot)
			{
				return Item;
			}
		}
		return INDEX_NONE;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractBreakTest, "DreamCity.Interact.Break.ABenchBrokenLeavesWhatIsLeftAndFlingsItsPieces",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityInteractBreakTest::RunTest(const FString& Parameters)
	{
		const FString Kit = BreakingKit();
		const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this, /*bBoxes*/ true, nullptr, *Kit));
		const int32 Bench = Data ? FirstOf(*Data, TEXT("Bench")) : INDEX_NONE;
		if (!TestTrue(TEXT("a bench of the town's that breaks"), Bench != INDEX_NONE && Data->Interaction.Templates[Data->Interaction.Items.Templates[Bench]].Interaction.React.Fragments.Num() == 3))
		{
			return false;
		}
		FTown Town(*Data);
		const FDreamCityId Piece = Data->Interaction.Items.Pieces[Bench];
		const FDreamCitySpotRef Seat = Town.Interaction->RefOf(*Data, Bench, 0);
		const FDreamCitySpotUser Anna = FDreamCitySpotUser::OfPerson(GetTransientPackage(), 1);
		TestTrue(TEXT("sat on"), Town.Interaction->Reserve(Seat, Anna, 10.0) && Town.Interaction->Occupy(Seat, Anna));

		// Broken: what is left of it where it stood, its seats off and Anna put out, told; three pieces flung, bodies each.
		TestTrue(TEXT("broken at 10 m/s"), Town.Interaction->Knock(*Data, Piece, FVector(0.0, 1000.0, 0.0)));
		const FDreamCityPieceState* State = Town.Interaction->PieceStateOf(*Data, Piece);
		TestTrue(TEXT("broken, drawn with what is left of it where it stood"), State && (State->Off & DreamCity::Interaction::PieceOff::Broken) && State->bReplaced
			&& State->Mesh.ToSoftObjectPath().ToString() == TEXT("/Engine/BasicShapes/Cylinder.Cylinder") && State->Where != EDreamCityPieceWhere::Moved);
		TestEqual(TEXT("its seats put off"), Town.Interaction->StateOf(Seat), EDreamCitySpotState::Off);
		TestFalse(TEXT("Anna put out"), Town.Interaction->HeldBy(Anna).IsValid());
		const FDreamCityAgentEvent* Broken = Town.Last(DreamCity::Tags::PieceBroken);
		const FDreamCityPieceEvent* Said = Broken ? Broken->Payload.GetPtr<FDreamCityPieceEvent>() : nullptr;
		TestTrue(TEXT("told broken, three pieces flung"), Said && Said->Piece == Piece && Said->Flung == 3 && Said->Reaction == EDreamCityPieceReaction::Break);
		TestEqual(TEXT("three pieces flung"), Town.Interaction->NumFragments(), 3);
		TestEqual(TEXT("each a body of its own"), Town.Interaction->NumPromoted(), 3);
		TestFalse(TEXT("broken once, it breaks no more"), Town.Interaction->Knock(*Data, Piece, FVector(0.0, 1000.0, 0.0)));
		TestTrue(TEXT("put back as it is unseen, by default"), State && State->Restore == EDreamCityPieceRestore::Unseen && State->RestoreAfter == 600.0);
		// In the way as what is left of it, the box of its broken mesh where it stood; what flies, nobody's.
		{
			const FTransform Stood = Data->Interaction.Items.TransformOf(Bench);
			const UStaticMesh* Left = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
			const FBox Expected = Left ? Left->GetBoundingBox().TransformBy(Stood) : FBox(ForceInit);
			TMap<FDreamCityId, FBox> Out;
			Town.Interaction->ForEachObstacle(*Data, FBox::BuildAABB(Stood.GetLocation(), FVector(600.0)), [&Out](const FDreamCityId& Each, const FBox& Box) { Out.Add(Each, Box); });
			const FBox* Got = Out.Find(Piece);
			TestTrue(TEXT("in the way as what is left of it"), Got && Expected.IsValid && Got->Min.Equals(Expected.Min, 1.0) && Got->Max.Equals(Expected.Max, 1.0));
		}

		// Come to rest: drawn where they lie, their bodies put away, with what is left of it.
		Town.Tick(8.0);
		TestEqual(TEXT("come to rest, their bodies put away"), Town.Interaction->NumPromoted(), 0);
		TestEqual(TEXT("still three"), Town.Interaction->NumFragments(), 3);
		TestEqual(TEXT("drawn where they lie, with what is left of it"), Town.Interaction->NumMovedDrawn(), 4);

		// Put back: whole again, what flew gone, its seats free.
		TestTrue(TEXT("put back"), Town.Interaction->RestorePiece(*Data, Piece));
		TestEqual(TEXT("what flew from it gone"), Town.Interaction->NumFragments(), 0);
		TestEqual(TEXT("nothing drawn apart"), Town.Interaction->NumMovedDrawn(), 0);
		TestEqual(TEXT("its seats free again"), Town.Interaction->StateOf(Seat), EDreamCitySpotState::Free);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractBreakFlingTest, "DreamCity.Interact.Break.WhatFliesFromAPieceBrokenGoesTheWayItWasHit",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityInteractBreakFlingTest::RunTest(const FString& Parameters)
	{
		// The street kit's own: a rail's span broken, its sill left, its top rail in three lengths -- none of them overlapping
		// another, as a kit's pieces are modelled -- flung by what goes at 10 m/s along +Y.
		FString Kit = DreamCityTests::Interaction::Kit;
		Kit.ReplaceInline(TEXT("react { Knock = Tip; Mass = 45kg; }"), TEXT("react { Knock = Break; Mass = 20kg; Broken = \"/DreamCity/Kits/Street/SM_Rail_Broken\"; ")
			TEXT("Pieces = (\"/DreamCity/Kits/Street/SM_Rail_Piece1\", \"/DreamCity/Kits/Street/SM_Rail_Piece2\", \"/DreamCity/Kits/Street/SM_Rail_Piece3\"); }"));
		const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this, /*bBoxes*/ true, nullptr, *Kit));
		const int32 Bench = Data ? FirstOf(*Data, TEXT("Bench")) : INDEX_NONE;
		if (!TestTrue(TEXT("a piece of the town's that breaks as a rail does"), Bench != INDEX_NONE))
		{
			return false;
		}
		FTown Town(*Data);
		const FDreamCityId Piece = Data->Interaction.Items.Pieces[Bench];
		const FVector Stood = Data->Interaction.Items.TransformOf(Bench).GetLocation();
		TestTrue(TEXT("broken at 10 m/s"), Town.Interaction->Knock(*Data, Piece, FVector(0.0, 1000.0, 0.0)));
		Town.Tick(0.5);
		TArray<FTransform> Flying;
		Town.Interaction->FragmentsOf(*Data, Piece, Flying);
		int32 Gone = 0;
		for (const FTransform& Each : Flying)
		{
			Gone += Each.GetLocation().Y - Stood.Y > 50.0 ? 1 : 0;
		}
		TestTrue(FString::Printf(TEXT("half a second on, each of the three half a metre or more the way it was hit: %d of %d"), Gone, Flying.Num()), Flying.Num() == 3 && Gone == 3);
		// Come to rest: drawn where they lie, not where it stood.
		Town.Tick(8.0);
		Town.Interaction->FragmentsOf(*Data, Piece, Flying);
		int32 Away = 0;
		for (const FTransform& Each : Flying)
		{
			Away += FVector::Dist2D(Each.GetLocation(), Stood) > 50.0 ? 1 : 0;
		}
		TestTrue(FString::Printf(TEXT("drawn where they came to rest, away from where it stood: %d of %d"), Away, Flying.Num()), Flying.Num() == 3 && Away == 3);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractBreakSaveTest, "DreamCity.Interact.Break.OverASaveWhatIsLeftIsKeptAndWhatFlewIsNot",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityInteractBreakSaveTest::RunTest(const FString& Parameters)
	{
		const FString Kit = BreakingKit();
		const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this, /*bBoxes*/ true, nullptr, *Kit));
		const int32 Bench = Data ? FirstOf(*Data, TEXT("Bench")) : INDEX_NONE;
		if (!TestTrue(TEXT("a bench that breaks"), Bench != INDEX_NONE))
		{
			return false;
		}
		FTown Town(*Data);
		const FDreamCityId Piece = Data->Interaction.Items.Pieces[Bench];
		Town.Interaction->Knock(*Data, Piece, FVector(0.0, 1000.0, 0.0));
		Town.Tick(8.0);
		TArray<FDreamCityPieceStateSaved> Saved;
		Town.Interaction->CapturePieces(*Data, Saved);
		TestTrue(TEXT("what is left of it kept by a save, and nothing that flew"), Saved.Num() == 1 && Saved[0].Piece == Piece
			&& (Saved[0].State.Off & DreamCity::Interaction::PieceOff::Broken) && Saved[0].State.bReplaced);
		// The save taken back: what is left of it again, nothing that flew; its seats off.
		Town.Interaction->RestorePieces(*Data, Saved);
		const FDreamCityPieceState* Back = Town.Interaction->PieceStateOf(*Data, Piece);
		TestTrue(TEXT("broken again as the save had it"), Back && (Back->Off & DreamCity::Interaction::PieceOff::Broken) && Back->bReplaced);
		TestEqual(TEXT("nothing that flew"), Town.Interaction->NumFragments(), 0);
		TestEqual(TEXT("what is left alone drawn apart"), Town.Interaction->NumMovedDrawn(), 1);
		TestEqual(TEXT("its seats off"), Town.Interaction->StateOf(Town.Interaction->RefOf(*Data, Bench, 0)), EDreamCitySpotState::Off);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractForcedDoorTest, "DreamCity.Interact.Break.ADoorBrokenOpenStandsOpenWhateverItsLock",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityInteractForcedDoorTest::RunTest(const FString& Parameters)
	{
		FString Kit = DreamCityTests::Doors::Kit;
		Kit.ReplaceInline(TEXT("door { Hinge = Start; Swing = Both; Close = 2s; Time = 0.5s; } }"), TEXT("door { Hinge = Start; Swing = Both; Close = 2s; Time = 0.5s; } react { Knock = Break; Speed = 10km/h; } }"));
		Kit.ReplaceInline(TEXT("Noren   { Size = (160cm, 200cm, 6cm); door { Kind = Pass; } }"), TEXT("Noren   { Size = (160cm, 200cm, 6cm); door { Kind = Pass; } react { Knock = Break; } }"));
		const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Doors::BakeDoorTown(*this, *Kit));
		const TArray<int32> Shops = Data ? DreamCityTests::Doors::ItemsOf(*Data, TEXT("Door")) : TArray<int32>();
		const TArray<int32> Curtains = Data ? DreamCityTests::Doors::ItemsOf(*Data, TEXT("Noren")) : TArray<int32>();
		if (!TestTrue(TEXT("a shop's door that breaks open, and a curtain"), !Shops.IsEmpty() && !Curtains.IsEmpty()))
		{
			return false;
		}
		FTown Town(*Data);
		const int32 Shop = Shops[0];
		const FDreamCityId Piece = Data->Interaction.Items.Pieces[Shop];
		FDreamCityDoorWay Way;
		TestTrue(TEXT("its way through"), Town.Interaction->DoorWay(*Data, Shop, Way));
		// At night, locked: broken open from its street all the same, told opened and forced, from outside.
		Town.Agents->SetHourOfDay(23.0f);
		TestTrue(TEXT("too slow, nothing"), !Town.Interaction->Knock(*Data, Piece, Way.In * 100.0));
		TestTrue(TEXT("broken open, going in at 5 m/s"), Town.Interaction->Knock(*Data, Piece, Way.In * 500.0));
		const FDreamCityAgentEvent* Opened = Town.Last(DreamCity::Tags::DoorOpened);
		const FDreamCityDoorEvent* Said = Opened ? Opened->Payload.GetPtr<FDreamCityDoorEvent>() : nullptr;
		TestTrue(TEXT("told opened, forced, from outside"), Said && Said->bForced && Said->Item == Shop && Said->Side == EDreamCityDoorSide::Outside);
		Town.Tick(1.0);
		TestEqual(TEXT("swung into its face, the way it was hit"), Town.Interaction->DoorOpenOf(*Data, Shop), -1.0f);
		TestEqual(TEXT("its lock as it was"), Town.Interaction->IsDoorLocked(*Data, Shop), EDreamCityDoorAccess::Locked);
		Town.Tick(4.0);
		TestEqual(TEXT("left open, not shut of itself"), Town.Interaction->DoorOpenOf(*Data, Shop), -1.0f);
		TestFalse(TEXT("broken open once"), Town.Interaction->Knock(*Data, Piece, Way.In * 500.0));
		// A curtain is gone through: nothing to break open.
		TestFalse(TEXT("a curtain, nothing"), Town.Interaction->Knock(*Data, Data->Interaction.Items.Pieces[Curtains[0]], FVector(500.0, 0.0, 0.0)));
		// Put back: shut, told.
		TestTrue(TEXT("put back"), Town.Interaction->RestorePiece(*Data, Piece));
		Town.Tick(1.0);
		TestEqual(TEXT("shut"), Town.Interaction->DoorOpenOf(*Data, Shop), 0.0f);
		TestTrue(TEXT("told shut"), Town.Last(DreamCity::Tags::DoorClosed) != nullptr);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractBreakOldTest, "DreamCity.Interact.Break.AGeometryCollectionNothingBreaksPutsThePieceAwayWhole",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityInteractBreakOldTest::RunTest(const FString& Parameters)
	{
		// What a kit gave before pieces broke as DreamCity breaks them, a geometry collection, with nothing here to break one.
		FString Kit = DreamCityTests::Interaction::Kit;
		Kit.ReplaceInline(TEXT("react { Knock = Tip; Mass = 45kg; }"), TEXT("react { Knock = Break; Pieces = \"/Game/Kit/GC_Bench\"; }"));
		const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this, /*bBoxes*/ true, nullptr, *Kit));
		const int32 Bench = Data ? FirstOf(*Data, TEXT("Bench")) : INDEX_NONE;
		if (!TestTrue(TEXT("a bench that breaks into a geometry collection"), Bench != INDEX_NONE))
		{
			return false;
		}
		FTown Town(*Data);
		const FDreamCityId Piece = Data->Interaction.Items.Pieces[Bench];
		AddExpectedMessage(TEXT("DCI1018"), EAutomationExpectedMessageFlags::Contains, 1);
		TestTrue(TEXT("broken"), Town.Interaction->Knock(*Data, Piece, FVector(0.0, 1000.0, 0.0)));
		const FDreamCityPieceState* State = Town.Interaction->PieceStateOf(*Data, Piece);
		TestTrue(TEXT("put away whole"), State && State->Where == EDreamCityPieceWhere::Hidden && (State->Off & DreamCity::Interaction::PieceOff::Broken));
		TestEqual(TEXT("nothing flung"), Town.Interaction->NumFragments(), 0);
		// Said once of its kind, however many break.
		const int32 Other = [&]()
		{
			for (int32 Item = Bench + 1; Item < Data->Interaction.Items.Num(); ++Item)
			{
				if (Data->Interaction.Items.Templates[Item] == Data->Interaction.Items.Templates[Bench])
				{
					return Item;
				}
			}
			return int32(INDEX_NONE);
		}();
		TestTrue(TEXT("another broken, said no more"), Other != INDEX_NONE && Town.Interaction->Knock(*Data, Data->Interaction.Items.Pieces[Other], FVector(0.0, 1000.0, 0.0)));
		return true;
	}
}

#endif
