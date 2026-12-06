// Copyright DreamMoon. All Rights Reserved.

// A city's doors opened and shut: swung away from whoever opens them, stopped by someone in their way, standing open as their
// cells are drawn again and over a save, shut of themselves in time; slid, or a curtain gone through; kept shut to whoever
// their lock says no to, unless forced; and told each time.

#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "DreamCityActor.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityDoorFixture.h"
#include "DreamCityDrawnCells.h"
#include "DreamCityInteractionEvents.h"
#include "DreamCityInteractionSubsystem.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityInteractionDoorTests
{
	/** The door town drawn by a preview, its pieces as boxes; noon by its clock; what is told among its agents. */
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
			for (double Done = 0.0; Done < Seconds; Done += 0.05)
			{
				World.Tick(0.05f);
			}
		}

		int32 CountOf(const FGameplayTag& Tag) const
		{
			return Told.FilterByPredicate([&Tag](const FDreamCityAgentEvent& Event) { return Event.Tag == Tag; }).Num();
		}

		/** Whether the door's own instance, as its cell draws it, is hidden. */
		bool IsOriginalHidden(const UDreamCityData& Data, const int32 Item) const
		{
			UInstancedStaticMeshComponent* Component = nullptr;
			int32 Instance = INDEX_NONE;
			FTransform Drawn;
			return Interaction->FindDrawn(Data, Data.Interaction.Items.Pieces[Item], Component, Instance) && Component->GetInstanceTransform(Instance, Drawn, true)
				&& Drawn.GetScale3D().IsNearlyZero();
		}
	};

	/** How far round a door stands from its item, degrees, across the ground. */
	double TurnedBy(const UDreamCityData& Data, const UDreamCityInteractionSubsystem& Interaction, const int32 Item)
	{
		const FDreamCityPieceState* State = Interaction.PieceStateOf(Data, Data.Interaction.Items.Pieces[Item]);
		const FVector Was = Data.Interaction.Items.TransformOf(Item).GetUnitAxis(EAxis::X).GetSafeNormal2D();
		const FVector Is = State ? State->Transform.GetUnitAxis(EAxis::X).GetSafeNormal2D() : Was;
		return FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Was, Is), -1.0, 1.0)));
	}
}

namespace DreamCityInteractionDoorTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractDoorSwingTest, "DreamCity.Interact.Doors.ADoorSwingsAwayStaysOpenAndShutsOfItself",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractDoorSwingTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Doors::BakeDoorTown(*this));
	if (!Data)
	{
		return false;
	}
	FTown Town(*Data);
	const TArray<int32> Shops = DreamCityTests::Doors::ItemsOf(*Data, TEXT("Door"));
	if (!TestTrue(TEXT("the town's shop doors, its interaction"), Town.Interaction && Town.Agents && Shops.Num() > 1))
	{
		return false;
	}
	const int32 Shop = Shops[0];
	int32 Changed = 0;
	const FDelegateHandle Hearing = Town.Interaction->OnDoorAccessChanged.AddLambda([&Changed](const UDreamCityData*, TConstArrayView<int32>) { ++Changed; });
	// No area of the ground changes as a door opens and shuts: it is told by its access.
	int32 Areas = 0;
	const FDelegateHandle AreaHearing = Town.Interaction->OnAreaChanged.AddLambda([&Areas](const UDreamCityData&, const FBox&, const FBox&) { ++Areas; });
	ON_SCOPE_EXIT
	{
		Town.Interaction->OnDoorAccessChanged.Remove(Hearing);
		Town.Interaction->OnAreaChanged.Remove(AreaHearing);
	};

	// Opened from outside: told as it begins, swung away -- into its face -- its own instance hidden, told open once open.
	TestTrue(TEXT("opened"), Town.Interaction->OpenDoor(*Data, Shop, FDreamCitySpotUser::OfPlayer(0), EDreamCityDoorSide::Outside));
	TestEqual(TEXT("told opened"), Town.CountOf(DreamCity::Tags::DoorOpened), 1);
	TestTrue(TEXT("swinging"), Town.Interaction->IsDoorMoving(*Data, Shop));
	TestTrue(TEXT("its own instance hidden"), Town.IsOriginalHidden(*Data, Shop));
	TestEqual(TEXT("not told open while it swings"), Changed, 0);
	Town.Tick(0.3);
	const float Half = Town.Interaction->DoorOpenOf(*Data, Shop);
	TestTrue(TEXT("halfway, into its face"), Half < 0.0f && Half > -1.0f);
	Town.Tick(0.4);
	TestEqual(TEXT("open into its face, away from who opened it"), Town.Interaction->DoorOpenOf(*Data, Shop), -1.0f);
	TestEqual(TEXT("turned as far as its block says"), TurnedBy(*Data, *Town.Interaction, Shop), 95.0, 1.0);
	TestEqual(TEXT("told open once open"), Changed, 1);
	TestEqual(TEXT("one piece drawn apart: the door"), Town.Interaction->NumMovedDrawn(), 1);

	// Its cell drawn again: open still.
	Town.CityActor->Rebuild();
	TestTrue(TEXT("open as its cell is drawn again"), Town.IsOriginalHidden(*Data, Shop) && Town.Interaction->DoorOpenOf(*Data, Shop) == -1.0f);

	// Two seconds on: shut of itself, told shut, drawn by its cell again, nothing of it kept.
	Town.Tick(2.8);
	TestEqual(TEXT("shut of itself"), Town.Interaction->DoorOpenOf(*Data, Shop), 0.0f);
	TestEqual(TEXT("told shut"), Town.CountOf(DreamCity::Tags::DoorClosed), 1);
	TestTrue(TEXT("drawn by its cell again, nothing of it kept"), !Town.IsOriginalHidden(*Data, Shop) && !Town.Interaction->PieceStateOf(*Data, Data->Interaction.Items.Pieces[Shop]));
	TestEqual(TEXT("told shut once shut"), Changed, 2);
	TestEqual(TEXT("no area of the ground told changed as it opened and shut"), Areas, 0);

	// Someone in its way, from inside it swings out: it stops, and goes on once they are gone.
	FTransform Halfway;
	TestTrue(TEXT("where it stands half open"), Town.Interaction->DoorTransformAt(*Data, Shop, 0.5f, Halfway));
	const FDreamCityInteractionTemplate& Template = Data->Interaction.Templates[Data->Interaction.Items.Templates[Shop]];
	AActor* Someone = Town.World.Get().SpawnActor<AActor>();
	UCapsuleComponent* Body = NewObject<UCapsuleComponent>(Someone, TEXT("Body"));
	Body->InitCapsuleSize(20.0f, 90.0f);
	Body->SetCollisionObjectType(ECC_Pawn);
	Body->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Someone->SetRootComponent(Body);
	Body->RegisterComponent();
	Someone->SetActorLocation(Halfway.TransformPosition(Template.Box.GetCenter()));
	TestTrue(TEXT("opened from inside"), Town.Interaction->OpenDoor(*Data, Shop, FDreamCitySpotUser::OfPlayer(0), EDreamCityDoorSide::Inside));
	Town.Tick(1.5);
	const float Stopped = Town.Interaction->DoorOpenOf(*Data, Shop);
	TestTrue(TEXT("stopped short of them, out of its face"), Stopped >= 0.0f && Stopped < 0.5f && Town.Interaction->IsDoorMoving(*Data, Shop));
	Someone->Destroy();
	Town.Tick(1.0);
	TestEqual(TEXT("open out of its face once they are gone"), Town.Interaction->DoorOpenOf(*Data, Shop), 1.0f);

	// Shut by hand: shut, told.
	TestTrue(TEXT("shut by hand"), Town.Interaction->CloseDoor(*Data, Shop));
	Town.Tick(0.7);
	TestEqual(TEXT("shut"), Town.Interaction->DoorOpenOf(*Data, Shop), 0.0f);
	TestFalse(TEXT("shut again: it stands shut"), Town.Interaction->CloseDoor(*Data, Shop));

	// More moving at once than may: the rest put open at once, said.
	const int32 Many = FMath::Min(Shops.Num(), UDreamCityInteractionSubsystem::MaxMovingDoors + 1);
	for (int32 Index = 0; Index < Many; ++Index)
	{
		Town.Interaction->OpenDoor(*Data, Shops[Index], FDreamCitySpotUser::OfPlayer(1), EDreamCityDoorSide::Outside);
	}
	if (Many > UDreamCityInteractionSubsystem::MaxMovingDoors)
	{
		TestEqual(TEXT("the one more than may move put open at once"), Town.Interaction->DoorOpenOf(*Data, Shops[Many - 1]), -1.0f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractDoorKindsTest, "DreamCity.Interact.Doors.SlidOrGoneThroughLockedOrForcedAndKeptOverASave",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractDoorKindsTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Doors::BakeDoorTown(*this));
	if (!Data)
	{
		return false;
	}
	FTown Town(*Data);
	const TArray<int32> Sliders = DreamCityTests::Doors::ItemsOf(*Data, TEXT("Slider"));
	const TArray<int32> Curtains = DreamCityTests::Doors::ItemsOf(*Data, TEXT("Noren"));
	const TArray<int32> Gates = DreamCityTests::Doors::ItemsOf(*Data, TEXT("Gate"));
	if (!TestTrue(TEXT("its doors, its interaction"), Town.Interaction && Town.Agents && !Sliders.IsEmpty() && !Curtains.IsEmpty() && !Gates.IsEmpty()))
	{
		return false;
	}
	const FDreamCitySpotUser Player = FDreamCitySpotUser::OfPlayer(0);

	// Slid towards its start, as wide as it is; it stays open, saying no Close.
	const int32 Slider = Sliders[0];
	TestTrue(TEXT("a sliding door opened"), Town.Interaction->OpenDoor(*Data, Slider, Player, EDreamCityDoorSide::Outside));
	Town.Tick(3.0);
	const FDreamCityPieceState* Slid = Town.Interaction->PieceStateOf(*Data, Data->Interaction.Items.Pieces[Slider]);
	const FVector From = Data->Interaction.Items.TransformOf(Slider).GetLocation();
	TestTrue(TEXT("slid open as wide as it is, and open still"), Slid && Slid->DoorOpen == 1.0f
		&& FMath::IsNearlyEqual(FVector::Dist(Slid->Transform.GetLocation(), From), 160.0, 2.0) && FMath::IsNearlyZero(TurnedBy(*Data, *Town.Interaction, Slider), 0.5));

	// Kept over a save: open as it was.
	TArray<FDreamCityPieceStateSaved> Saved;
	Town.Interaction->CapturePieces(*Data, Saved);
	Town.Interaction->RestoreAll();
	TestEqual(TEXT("shut as everything is put back"), Town.Interaction->DoorOpenOf(*Data, Slider), 0.0f);
	Town.Interaction->RestorePieces(*Data, Saved);
	TestTrue(TEXT("open again as the save had it"), Town.Interaction->DoorOpenOf(*Data, Slider) == 1.0f && Town.IsOriginalHidden(*Data, Slider));

	// A curtain is gone through: told, nothing moved.
	Town.Told.Reset();
	TestTrue(TEXT("a curtain gone through"), Town.Interaction->OpenDoor(*Data, Curtains[0], Player, EDreamCityDoorSide::Outside));
	TestTrue(TEXT("told opened, nothing moved, nothing kept"), Town.CountOf(DreamCity::Tags::DoorOpened) == 1 && !Town.Interaction->IsDoorMoving(*Data, Curtains[0])
		&& !Town.Interaction->PieceStateOf(*Data, Data->Interaction.Items.Pieces[Curtains[0]]));
	// Never moving, it is drawn with what stands still -- in the way and in the navigation -- as a door that opens is not.
	const TSet<FDreamCityId> Moving = DreamCity::Drawn::MovingPieces(Data->Interaction);
	TestTrue(TEXT("a curtain drawn with what stands still, a sliding door with what moves"), !Moving.Contains(Data->Interaction.Items.Pieces[Curtains[0]])
		&& Moving.Contains(Data->Interaction.Items.Pieces[Slider]));

	// A home's gate kept shut to the player: refused, with why and who said so; forced, opened out as it swings, told forced.
	Town.Told.Reset();
	const int32 Gate = Gates[0];
	TestFalse(TEXT("a home's gate, to the player"), Town.Interaction->OpenDoor(*Data, Gate, Player, EDreamCityDoorSide::Outside));
	const FDreamCityDoorEvent* Refused = Town.Told.Num() == 1 && Town.Told[0].Tag == DreamCity::Tags::DoorRefused ? Town.Told[0].Payload.GetPtr<FDreamCityDoorEvent>() : nullptr;
	TestTrue(TEXT("refused: locked, by the interaction's own rule, of that gate"), Refused && Refused->Access == EDreamCityDoorAccess::Locked
		&& Refused->SaidBy == EDreamCityDoorLayer::Default && Refused->Item == Gate && Refused->Kind == EDreamCityDoorKind::Home
		&& Data->Connections.IsValidIndex(Refused->Connection) && Refused->User == Player);
	TestEqual(TEXT("shut still"), Town.Interaction->DoorOpenOf(*Data, Gate), 0.0f);
	TestTrue(TEXT("forced"), Town.Interaction->OpenDoor(*Data, Gate, Player, EDreamCityDoorSide::Outside, /*bForce*/ true));
	const FDreamCityDoorEvent* Forced = Town.Told.Num() == 2 ? Town.Told[1].Payload.GetPtr<FDreamCityDoorEvent>() : nullptr;
	TestTrue(TEXT("told opened, forced"), Forced && Town.Told[1].Tag == DreamCity::Tags::DoorOpened && Forced->bForced);
	Town.Tick(1.0);
	TestEqual(TEXT("open out, as it swings"), Town.Interaction->DoorOpenOf(*Data, Gate), 1.0f);
	TestEqual(TEXT("its lock as it was"), Town.Interaction->IsDoorLocked(*Data, Gate, Player), EDreamCityDoorAccess::Locked);

	// An open door is in nobody's way.
	TArray<FDreamCityBlocker> Blockers;
	Town.Agents->GetBlockers(Blockers);
	TestEqual(TEXT("no door told as in the way"), Blockers.Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractDoorOpenerTest, "DreamCity.Interact.Doors.ADoorOpensAsWhoeverOpensItStandsNotAsTheyMeant",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractDoorOpenerTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Doors::BakeDoorTown(*this));
	if (!Data)
	{
		return false;
	}
	FTown Town(*Data);
	const TArray<int32> Shops = DreamCityTests::Doors::ItemsOf(*Data, TEXT("Door"));
	if (!TestTrue(TEXT("the town's shop doors, its interaction"), Town.Interaction && Town.Agents && Shops.Num() > 1))
	{
		return false;
	}
	const int32 Shop = Shops[0];
	// Its way through: before it, behind it, a door's width across.
	FDreamCityDoorWay Way;
	if (!TestTrue(TEXT("a shop door's way through"), Town.Interaction->DoorWay(*Data, Shop, Way)))
	{
		return false;
	}
	const FVector Middle = 0.5 * (Way.Outside + Way.Inside);
	TestTrue(FString::Printf(TEXT("a door's width (%.0f)"), Way.Width), FMath::IsNearlyEqual(Way.Width, 100.0, 2.0));
	TestTrue(TEXT("before it and behind it, 45 cm off its face each"), FVector::DotProduct(Way.Inside - Way.Outside, Way.In) > 90.0);
	TestTrue(TEXT("out of sight 120 cm past its middle"), FMath::IsNearlyEqual(FVector::DotProduct(Way.Beyond - Middle, Way.In), 120.0, 0.5));
	AActor* Opener = Town.World.Get().SpawnActor<AActor>();
	USceneComponent* Root = NewObject<USceneComponent>(Opener);
	Opener->SetRootComponent(Root);
	Root->RegisterComponent();
	const auto Said = [&Town]()
	{
		for (int32 Index = Town.Told.Num() - 1; Index >= 0; --Index)
		{
			if (const FDreamCityDoorEvent* Door = Town.Told[Index].Payload.GetPtr<FDreamCityDoorEvent>())
			{
				return Door->Side;
			}
		}
		return EDreamCityDoorSide::Outside;
	};

	// Standing behind it, though they name the way before it: swung away from them, out of its face, and told so.
	Opener->SetActorLocation(Way.Inside + Way.In * 30.0);
	TestTrue(TEXT("opened from behind it"), Town.Interaction->OpenDoor(*Data, Shop, FDreamCitySpotUser::OfPlayer(0), EDreamCityDoorSide::Outside, false, Opener));
	TestTrue(TEXT("told from behind it"), Said() == EDreamCityDoorSide::Inside);
	Town.Tick(0.7);
	TestEqual(TEXT("out of its face, away from where they stand"), Town.Interaction->DoorOpenOf(*Data, Shop), 1.0f);
	Town.Tick(3.0);
	TestEqual(TEXT("shut of itself"), Town.Interaction->DoorOpenOf(*Data, Shop), 0.0f);

	// At night, standing before it and reaching through to the way behind it: before it still, kept out as the street is.
	Town.Agents->SetHourOfDay(23.0f);
	Opener->SetActorLocation(Way.Outside - Way.In * 30.0);
	TestFalse(TEXT("kept out, reaching through"), Town.Interaction->OpenDoor(*Data, Shop, FDreamCitySpotUser::OfPlayer(0), EDreamCityDoorSide::Inside, false, Opener));
	TestTrue(TEXT("told refused before it"), Town.Told.Num() > 0 && Town.Told.Last().Tag == DreamCity::Tags::DoorRefused && Said() == EDreamCityDoorSide::Outside);
	// Nobody standing anywhere in particular: as they say.
	TestTrue(TEXT("from behind it as they say, with nobody standing"), Town.Interaction->OpenDoor(*Data, Shop, FDreamCitySpotUser::OfPlayer(0), EDreamCityDoorSide::Inside));
	Opener->Destroy();
	return true;
}
}

#endif
