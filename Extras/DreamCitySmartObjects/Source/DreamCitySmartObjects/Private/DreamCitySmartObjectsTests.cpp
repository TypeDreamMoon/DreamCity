// Copyright DreamMoon. All Rights Reserved.

// A city's points near the view as Smart Objects: those within reach found, MaxPerFrame made a frame; a claim through them
// held in Dream City's table, kept as long as the claim, let go of with it; what the table holds shown claimed, and whoever
// the table puts before a claim through them put out; one held through them kept out of reach; one gone off made again, its
// holder told; one moved going with its piece; and each point of a kind a definition of a slot of its activity.

#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityInteraction.h"
#include "DreamCityInteractionSubsystem.h"
#include "DreamCityKit.h"
#include "DreamCityPieceStates.h"
#include "DreamCitySmartObjects.h"
#include "DreamCitySmartObjectsSubsystem.h"
#include "Annotations/SmartObjectSlotEntranceAnnotation.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/AutomationTest.h"
#include "SmartObjectDefinition.h"
#include "SmartObjectRequestTypes.h"
#include "SmartObjectSubsystem.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCitySmartObjectsTests
{
	/** A world played, as a game's: its Smart Objects running. */
	struct FPlayed
	{
		UWorld* World = nullptr;
		uint64 FrameCounter = 0;

		FPlayed()
		{
			FrameCounter = GFrameCounter;
			World = UWorld::CreateWorld(EWorldType::Game, false);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
			if (!World->HasBegunPlay() && World->GetWorldSettings())
			{
				World->GetWorldSettings()->NotifyBeginPlay();
			}
		}

		~FPlayed()
		{
			World->BeginTearingDown();
			World->EndPlay(EEndPlayReason::Quit);
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
			GFrameCounter = FrameCounter;
		}
	};

	/** Count benches along X every Step cm from the origin, each with two points of Kind 40 cm either side of its middle, both
	 *  facing +X and come to from there. */
	UDreamCityData* Benches(const int32 Count, const double Step, const FName Kind = TEXT("Seat"))
	{
		UDreamCityData* City = NewObject<UDreamCityData>(GetTransientPackage());
		City->City = TEXT("Benches");
		City->Revision = 1;
		FDreamCityInteractionTemplate& Template = City->Interaction.Templates.AddDefaulted_GetRef();
		Template.Kit = TEXT("TestKit");
		Template.Slot = TEXT("Bench");
		Template.Box = FBox(FVector(-30.0, -100.0, 0.0), FVector(30.0, 100.0, 50.0));
		for (const double Side : { -40.0, 40.0 })
		{
			FDreamCityKitPoint& Point = Template.Interaction.Points.AddDefaulted_GetRef();
			Point.Kind = Kind;
			Point.At = FVector(0.0, Side, 45.0);
			Point.Facing = FVector(1.0, 0.0, 0.0);
			Point.Enter.Add(FVector(1.0, 0.0, 0.0));
		}
		FDreamCityInteractionItems& Items = City->Interaction.Items;
		Items.CellSize = 1600.0;
		Items.Reach = 100.0;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const FVector At(Step * Index, 0.0, 0.0);
			Items.Pieces.Add(FDreamCityId(EDreamCityIdKind::Instance, 1000 + Index));
			Items.Locations.Add(FVector3f(At));
			Items.Rotations.Add(FQuat4f::Identity);
			Items.Scales.Add(FVector3f::OneVector);
			Items.Templates.Add(0);
			Items.Flags.Add(DreamCity::Interaction::ItemFlags::Points);
			Items.Owners.Add(FDreamCityId());
			Items.FirstLinks.Add(INDEX_NONE);
			Items.LinkCounts.Add(0);
			// Along X at Y 0: by cell, then identity, as they are laid.
			const FIntPoint Cell = UDreamCityData::CellOf(At, Items.CellSize);
			if (Items.Cells.IsEmpty() || Items.Cells.Last() != Cell)
			{
				Items.Cells.Add(Cell);
				Items.CellStarts.Add(Index);
			}
		}
		Items.CellStarts.Add(Count);
		return City;
	}

	/** A played world with the benches' city in it, their points' definitions, and the view at the origin. */
	struct FScene
	{
		FPlayed Played;
		TStrongObjectPtr<UDreamCityData> City;
		TStrongObjectPtr<UDreamCitySmartObjectDefinitions> Library;
		UDreamCitySmartObjectsSubsystem* Objects = nullptr;
		USmartObjectSubsystem* Engine = nullptr;
		UDreamCityInteractionSubsystem* Table = nullptr;

		FScene(const int32 Count, const double Step)
			: City(Benches(Count, Step))
			, Library(NewObject<UDreamCitySmartObjectDefinitions>(GetTransientPackage()))
		{
			ADreamCityActor* Actor = Played.World->SpawnActor<ADreamCityActor>();
			Actor->City = City.Get();
			DreamCity::SmartObjects::ForEachPoint(*City, [this](const FDreamCityInteractionTemplate& Template, const int32 Point, const FString& Key)
			{
				Library->Definitions.Add(Key, DreamCity::SmartObjects::MakeDefinition(Template, Point, Library.Get(), NAME_None));
			});
			Objects = UDreamCitySmartObjectsSubsystem::Get(Played.World);
			Engine = Played.World->GetSubsystem<USmartObjectSubsystem>();
			Table = UDreamCityInteractionSubsystem::Get(Played.World);
			if (Objects)
			{
				Objects->SetDefinitions(Library.Get());
				Objects->SetViewers(TArray<FVector>({ FVector(0.0, 0.0, 100.0) }));
				Objects->Radius = 4000.0;
				Objects->MaxPerFrame = 50;
			}
		}

		bool IsReady() const
		{
			return Objects && Engine && Table;
		}

		void Tick(const double Seconds)
		{
			for (double Done = 0.0; Done < Seconds; Done += 1.0 / 60.0)
			{
				Played.World->Tick(LEVELTICK_All, 1.0f / 60.0f);
			}
		}

		FDreamCitySpotRef Ref(const int32 Item, const int32 Point) const
		{
			return Table->RefOf(*City, Item, Point);
		}

		/** How many of its points stand within Radius of the view at the origin, across the ground. */
		int32 NumWithin(const double Radius) const
		{
			int32 Within = 0;
			TArray<FDreamCitySpot> Spots;
			for (int32 Item = 0; Item < City->Interaction.Items.Num(); ++Item)
			{
				Spots.Reset();
				DreamCity::Interaction::SpotsOf(City->Interaction, Item, Spots);
				for (const FDreamCitySpot& Spot : Spots)
				{
					Within += FVector2D(Spot.Transform.GetLocation()).Size() <= Radius ? 1 : 0;
				}
			}
			return Within;
		}
	};

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySmartObjectsFoundTest, "DreamCity.SmartObjects.ThePointsWithinReachAreFoundAsSmartObjects",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCitySmartObjectsFoundTest::RunTest(const FString& Parameters)
	{
		FScene Scene(30, 500.0);
		if (!TestTrue(TEXT("a world with its Smart Objects and Dream City's"), Scene.IsReady()))
		{
			return false;
		}
		// MaxPerFrame a frame, the nearest first; the rest the frames after.
		Scene.Objects->MaxPerFrame = 5;
		Scene.Tick(1.0 / 60.0);
		TestEqual(TEXT("five the first frame"), Scene.Objects->Num(), 5);
		TestTrue(TEXT("the nearest of them"), Scene.Objects->HandleOf(Scene.Ref(0, 0)).IsValid() && Scene.Objects->HandleOf(Scene.Ref(0, 1)).IsValid());
		Scene.Tick(0.5);
		const int32 Within = Scene.NumWithin(4000.0);
		TestTrue(TEXT("some beyond reach"), Within > 0 && Within < 60);
		TestEqual(TEXT("every point within reach, no other"), Scene.Objects->Num(), Within);
		TestFalse(TEXT("the furthest none"), Scene.Objects->HandleOf(Scene.Ref(29, 0)).IsValid());

		// Found by the engine's own search, of their activity, each what it is of.
		FSmartObjectRequestFilter Filter;
		Filter.ActivityRequirements = FGameplayTagQuery::MakeQuery_MatchTag(DreamCity::SmartObjects::Tags::Seat);
		TArray<FSmartObjectRequestResult> Results;
		Scene.Engine->FindSmartObjects(FSmartObjectRequest(FBox(FVector(-250.0, -250.0, -300.0), FVector(250.0, 250.0, 300.0)), Filter), Results, FConstStructView());
		TestEqual(TEXT("the first bench's two seats found there"), Results.Num(), 2);
		bool bOwned = !Results.IsEmpty();
		for (const FSmartObjectRequestResult& Each : Results)
		{
			const FConstStructView Owner = Scene.Engine->GetOwnerData(Each.SmartObjectHandle);
			const FDreamCitySmartObjectOwner* Of = Owner.GetPtr<const FDreamCitySmartObjectOwner>();
			bOwned &= Of && Of->City == Scene.City.Get() && Of->Spot == Scene.Objects->SpotOf(Each.SmartObjectHandle) && Of->Piece == Scene.City->Interaction.Items.Pieces[Of->Spot.Item];
		}
		TestTrue(TEXT("each of its city, point and piece"), bOwned);

		// A bench moved 3 m along Y: its points' objects with it.
		const FDreamCitySpotRef First = Scene.Ref(0, 0);
		const TOptional<FTransform> Before = Scene.Engine->GetSlotTransform(Scene.Objects->SlotOf(First));
		FDreamCityPieceState Moved;
		Moved.Where = EDreamCityPieceWhere::Moved;
		Moved.Transform = FTransform(FVector(0.0, 300.0, 0.0));
		Scene.Table->SetPieceState(*Scene.City, Scene.City->Interaction.Items.Pieces[0], Moved);
		Scene.Tick(0.5);
		const TOptional<FTransform> After = Scene.Engine->GetSlotTransform(Scene.Objects->SlotOf(First));
		TestTrue(TEXT("moved with its piece"), Before.IsSet() && After.IsSet() && FMath::IsNearlyEqual(After->GetLocation().Y - Before->GetLocation().Y, 300.0, 1.0));
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySmartObjectsClaimTest, "DreamCity.SmartObjects.AClaimThroughThemIsHeldInTheTable",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCitySmartObjectsClaimTest::RunTest(const FString& Parameters)
	{
		FScene Scene(10, 500.0);
		if (!TestTrue(TEXT("a world with its Smart Objects and Dream City's"), Scene.IsReady()))
		{
			return false;
		}
		Scene.Tick(0.5);
		// Claimed for player 0: reserved for them, as long as the claim -- longer than a reservation lasts by itself.
		const FDreamCitySpotRef Seat = Scene.Ref(0, 0);
		FDreamCitySmartObjectUser Player;
		Player.User = FDreamCitySpotUser::OfPlayer(0);
		const FSmartObjectClaimHandle Claim = Scene.Engine->MarkSlotAsClaimed(Scene.Objects->SlotOf(Seat), ESmartObjectClaimPriority::Normal, FConstStructView::Make(Player));
		if (!TestTrue(TEXT("claimed"), Claim.IsValid()))
		{
			return false;
		}
		const FDreamCityOccupant* Holder = Scene.Table->FindHolder(Seat);
		TestTrue(TEXT("reserved for them in the table"), Scene.Table->StateOf(Seat) == EDreamCitySpotState::Reserved && Holder && Holder->User == Player.User);
		Scene.Tick(UDreamCityInteractionSubsystem::ReserveSlack + 3.0);
		TestTrue(TEXT("still, long after a reservation alone would run out"), Scene.Table->StateOf(Seat) == EDreamCitySpotState::Reserved);
		// In use, then let go.
		TestNotNull(TEXT("taken into use as a seat of Dream City's"), Scene.Engine->MarkSlotAsOccupied<UDreamCitySmartObjectBehavior>(Claim));
		TestTrue(TEXT("in use in the table"), Scene.Table->StateOf(Seat) == EDreamCitySpotState::Used);
		TestTrue(TEXT("let go"), Scene.Engine->MarkSlotAsFree(Claim));
		TestTrue(TEXT("free in the table"), Scene.Table->StateOf(Seat) == EDreamCitySpotState::Free);
		TestFalse(TEXT("held by nobody through them"), Scene.Objects->UserOf(Seat).IsValid());

		// Claimed with an actor's user data: a game's character of that actor.
		AActor* Someone = Scene.Played.World->SpawnActor<AActor>();
		const FDreamCitySpotRef Other = Scene.Ref(1, 0);
		const FSmartObjectClaimHandle Theirs = Scene.Engine->MarkSlotAsClaimed(Scene.Objects->SlotOf(Other), ESmartObjectClaimPriority::Normal,
			FConstStructView::Make(FSmartObjectActorUserData(Someone)));
		const FDreamCityOccupant* Npc = Scene.Table->FindHolder(Other);
		TestTrue(TEXT("theirs as a game's character of the actor"), Theirs.IsValid() && Npc && Npc->User == FDreamCitySpotUser::OfNpc(NAME_None, Someone));
		Scene.Engine->MarkSlotAsFree(Theirs);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySmartObjectsShownTest, "DreamCity.SmartObjects.WhatTheTableHoldsIsShownClaimed",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCitySmartObjectsShownTest::RunTest(const FString& Parameters)
	{
		FScene Scene(10, 500.0);
		if (!TestTrue(TEXT("a world with its Smart Objects and Dream City's"), Scene.IsReady()))
		{
			return false;
		}
		Scene.Tick(0.5);
		// Reserved for someone of a crowd: claimed, and nobody claims it through them, however they come before others.
		const FDreamCitySpotRef Seat = Scene.Ref(1, 0);
		const FDreamCitySpotUser Person = FDreamCitySpotUser::OfPerson(Scene.City.Get(), 3);
		TestTrue(TEXT("reserved for someone of a crowd"), Scene.Table->Reserve(Seat, Person, 5.0));
		Scene.Tick(1.0 / 60.0);
		TestTrue(TEXT("shown claimed"), Scene.Engine->GetSlotState(Scene.Objects->SlotOf(Seat)) == ESmartObjectSlotState::Claimed);
		FDreamCitySmartObjectUser Player;
		Player.User = FDreamCitySpotUser::OfPlayer(0);
		TestFalse(TEXT("claimed by nobody through them"), Scene.Engine->MarkSlotAsClaimed(Scene.Objects->SlotOf(Seat), ESmartObjectClaimPriority::High, FConstStructView::Make(Player)).IsValid());
		TestTrue(TEXT("let go of in the table"), Scene.Table->Release(Seat, Person));
		Scene.Tick(1.0 / 60.0);
		TestTrue(TEXT("free again"), Scene.Engine->GetSlotState(Scene.Objects->SlotOf(Seat)) == ESmartObjectSlotState::Free);

		// Claimed through them by a game's character; a player before them in the table: theirs no more, their claim lost, the
		// slot shown claimed for the player.
		const FDreamCitySpotRef Taken = Scene.Ref(2, 0);
		AActor* Someone = Scene.Played.World->SpawnActor<AActor>();
		const FSmartObjectClaimHandle Claim = Scene.Engine->MarkSlotAsClaimed(Scene.Objects->SlotOf(Taken), ESmartObjectClaimPriority::Normal,
			FConstStructView::Make(FSmartObjectActorUserData(Someone)));
		bool bLost = false;
		Scene.Engine->RegisterSlotInvalidationCallback(Claim, FOnSlotInvalidated::CreateLambda([&bLost](const FSmartObjectClaimHandle&, ESmartObjectSlotState) { bLost = true; }));
		TestTrue(TEXT("the player reserves it before them"), Scene.Table->Reserve(Taken, FDreamCitySpotUser::OfPlayer(0), 5.0));
		Scene.Tick(0.5);
		TestTrue(TEXT("their claim lost"), bLost);
		TestFalse(TEXT("theirs no more"), Scene.Objects->UserOf(Taken).IsValid());
		TestTrue(TEXT("shown claimed for the player"), Scene.Engine->GetSlotState(Scene.Objects->SlotOf(Taken)) == ESmartObjectSlotState::Claimed);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySmartObjectsPinnedTest, "DreamCity.SmartObjects.OneHeldThroughThemStaysOutOfReach",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCitySmartObjectsPinnedTest::RunTest(const FString& Parameters)
	{
		FScene Scene(10, 500.0);
		if (!TestTrue(TEXT("a world with its Smart Objects and Dream City's"), Scene.IsReady()))
		{
			return false;
		}
		Scene.Tick(0.5);
		const FDreamCitySpotRef Seat = Scene.Ref(0, 0);
		FDreamCitySmartObjectUser Player;
		Player.User = FDreamCitySpotUser::OfPlayer(0);
		const FSmartObjectClaimHandle Claim = Scene.Engine->MarkSlotAsClaimed(Scene.Objects->SlotOf(Seat), ESmartObjectClaimPriority::Normal, FConstStructView::Make(Player));
		// The view gone 200 m off: all the others let go of, the one held kept.
		Scene.Objects->SetViewers(TArray<FVector>({ FVector(0.0, 20000.0, 100.0) }));
		Scene.Tick(0.5);
		TestEqual(TEXT("one left"), Scene.Objects->Num(), 1);
		TestTrue(TEXT("the one held"), Scene.Objects->HandleOf(Seat).IsValid() && Scene.Engine->GetSlotState(Scene.Objects->SlotOf(Seat)) == ESmartObjectSlotState::Claimed);
		// Let go, and gone.
		Scene.Engine->MarkSlotAsFree(Claim);
		Scene.Tick(0.5);
		TestEqual(TEXT("none left"), Scene.Objects->Num(), 0);
		TestTrue(TEXT("and free in the table"), Scene.Table->StateOf(Seat) == EDreamCitySpotState::Free);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySmartObjectsOffTest, "DreamCity.SmartObjects.APointGoneOffPutsItsHolderOut",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCitySmartObjectsOffTest::RunTest(const FString& Parameters)
	{
		FScene Scene(10, 500.0);
		if (!TestTrue(TEXT("a world with its Smart Objects and Dream City's"), Scene.IsReady()))
		{
			return false;
		}
		Scene.Tick(0.5);
		const FDreamCitySpotRef Seat = Scene.Ref(0, 0);
		AActor* Someone = Scene.Played.World->SpawnActor<AActor>();
		const FSmartObjectClaimHandle Claim = Scene.Engine->MarkSlotAsClaimed(Scene.Objects->SlotOf(Seat), ESmartObjectClaimPriority::Normal,
			FConstStructView::Make(FSmartObjectActorUserData(Someone)));
		bool bLost = false;
		Scene.Engine->RegisterSlotInvalidationCallback(Claim, FOnSlotInvalidated::CreateLambda([&bLost](const FSmartObjectClaimHandle&, ESmartObjectSlotState) { bLost = true; }));
		// Its bench knocked over: they are put out, and it is no Smart Object while it lies.
		Scene.Table->SetPieceOff(*Scene.City, 0, DreamCity::Interaction::PieceOff::Knocked, true);
		Scene.Tick(0.5);
		TestTrue(TEXT("put out"), bLost);
		TestFalse(TEXT("none while it lies"), Scene.Objects->HandleOf(Seat).IsValid() || Scene.Objects->HandleOf(Scene.Ref(0, 1)).IsValid());
		// Stood up again: made again, free.
		Scene.Table->SetPieceOff(*Scene.City, 0, DreamCity::Interaction::PieceOff::Knocked, false);
		Scene.Tick(0.5);
		TestTrue(TEXT("made again, free"), Scene.Objects->HandleOf(Seat).IsValid() && Scene.Engine->GetSlotState(Scene.Objects->SlotOf(Seat)) == ESmartObjectSlotState::Free);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySmartObjectsDefinitionTest, "DreamCity.SmartObjects.EachPointOfAKindIsADefinitionOfItsActivity",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCitySmartObjectsDefinitionTest::RunTest(const FString& Parameters)
	{
		const TStrongObjectPtr<UDreamCityData> City(Benches(3, 500.0));
		TArray<FString> Keys;
		DreamCity::SmartObjects::ForEachPoint(*City, [&Keys](const FDreamCityInteractionTemplate&, int32, const FString& Key) { Keys.Add(Key); });
		TestTrue(TEXT("a key each point of the kind, once"), Keys == TArray<FString>({ TEXT("TestKit|Bench|0|seat"), TEXT("TestKit|Bench|1|seat") }));
		const FDreamCityInteractionTemplate& Template = City->Interaction.Templates[0];
		const USmartObjectDefinition* Definition = DreamCity::SmartObjects::MakeDefinition(Template, 1, nullptr, NAME_None);
		if (!TestNotNull(TEXT("a definition"), Definition) || !TestEqual(TEXT("of one slot"), Definition->GetSlots().Num(), 1))
		{
			return false;
		}
		const FSmartObjectSlotDefinition& Slot = Definition->GetSlots()[0];
		TestTrue(TEXT("its slot's conditions of the definition's schema"), Slot.SelectionPreconditions.GetSchemaClass().Get() != nullptr
			&& Slot.SelectionPreconditions.GetSchemaClass() == Definition->GetWorldConditionSchemaClass());
		TestTrue(TEXT("a seat's"), Slot.ActivityTags.HasTagExact(DreamCity::SmartObjects::Tags::Seat) && Definition->GetActivityTags().HasTagExact(DreamCity::SmartObjects::Tags::Seat));
		const UDreamCitySmartObjectBehavior* Behavior = Slot.BehaviorDefinitions.IsEmpty() ? nullptr : Cast<UDreamCitySmartObjectBehavior>(Slot.BehaviorDefinitions[0]);
		TestTrue(TEXT("used as a seat"), Behavior && Behavior->Kind == TEXT("Seat"));
		const FSmartObjectSlotEntranceAnnotation* Way = nullptr;
		for (const FSmartObjectDefinitionDataProxy& Each : Slot.DefinitionData)
		{
			Way = Way ? Way : Each.Data.GetPtr<const FSmartObjectSlotEntranceAnnotation>();
		}
		TestTrue(TEXT("come to 60 cm before it, from the way it faces"), Way && FVector(Way->Offset).Equals(FVector(60.0, 0.0, 0.0), 0.1) && Way->bIsEntry);
		// A kind the project has no tag of: the slot of DreamCity.Spot, and said so.
		const TStrongObjectPtr<UDreamCityData> Odd(Benches(1, 500.0, TEXT("Ponder")));
		AddExpectedMessage(TEXT("DCI1020"), EAutomationExpectedMessageFlags::Contains, 1);
		const USmartObjectDefinition* OfOdd = DreamCity::SmartObjects::MakeDefinition(Odd->Interaction.Templates[0], 0, nullptr, NAME_None);
		TestTrue(TEXT("of DreamCity.Spot"), OfOdd && OfOdd->GetSlots()[0].ActivityTags.HasTagExact(DreamCity::SmartObjects::Tags::Spot));
		return true;
	}
}

#endif
