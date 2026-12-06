// Copyright DreamMoon. All Rights Reserved.

// A world's regions shut (DreamCity::Regions): the doors of a shut region's lots locked to the player, a game's characters and
// the navigation, to the city's crowd as the project says (UDreamCityRegionSettings::bBlockadesStopCrowd), a game's word for
// a door over it; the ways out that nothing closes -- a curtain gone through -- of its lots facing an open region stopped up
// with a box a pawn does not get through, told; and all of it undone as the region opens.

#include "Components/BoxComponent.h"
#include "DreamCityActor.h"
#include "DreamCityBlockedOpenings.h"
#include "DreamCityData.h"
#include "DreamCityDoorFixture.h"
#include "DreamCityDoorLocks.h"
#include "DreamCityInteraction.h"
#include "DreamCityInteractionSubsystem.h"
#include "DreamCityRegionState.h"
#include "DreamCityRegions.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityInteractionRegionTests
{
	/** The regions open and the blockades closed, as a game's zones would say. */
	struct FRegions final : public IDreamCityRegionState
	{
		TSet<FName> Open;
		TSet<FDreamCityId> Closed;
		uint32 Version = 0;

		virtual bool IsRegionOpen(const FName Region) const override
		{
			return Open.Contains(Region);
		}

		virtual uint32 GetRegionsVersion() const override
		{
			return Version;
		}

		virtual bool IsBlockadeClosed(const FDreamCityId& Blockade) const override
		{
			return Closed.Contains(Blockade);
		}
	};

	const FName Inner(TEXT("Inner"));
	const FName Outer(TEXT("Outer"));
}

namespace DreamCityInteractionRegionTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractRegionDoorsTest, "DreamCity.Interact.Doors.AShutRegionsDoorsAreLockedAndItsWaysOutStoppedUp",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractRegionDoorsTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Doors::BakeDoorTown(*this));
	if (!Data)
	{
		return false;
	}
	// Every other lot of the town Inner, facing Outer; the rest Outer.
	TSet<FDreamCityId> InnerLots;
	for (int32 Index = 0; Index < Data->Lots.Num(); ++Index)
	{
		FDreamCityLot& Lot = Data->Lots[Index];
		Lot.Region = Index % 2 == 0 ? Inner : Outer;
		Lot.FacesRegions = { Outer };
		if (Lot.Region == Inner)
		{
			InnerLots.Add(Lot.Id);
		}
	}
	DreamCityTests::FPhysicsWorld World;
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(&World.Get());
	ADreamCityActor* CityActor = World.Get().SpawnActor<ADreamCityActor>();
	CityActor->City = Data.Get();
	CityActor->Redraw();
	// A shop's door of each region, and the houses of Inner that have a curtain.
	const FDreamCityInteractionItems& Items = Data->Interaction.Items;
	int32 InnerShop = INDEX_NONE;
	int32 OuterShop = INDEX_NONE;
	for (const int32 Item : DreamCityTests::Doors::ItemsOf(*Data, TEXT("Door")))
	{
		int32& Shop = InnerLots.Contains(Items.Owners[Item]) ? InnerShop : OuterShop;
		Shop = Shop == INDEX_NONE ? Item : Shop;
	}
	// Inner's curtains: a house on a corner fronts two streets, a curtain each.
	int32 Curtained = 0;
	for (const int32 Item : DreamCityTests::Doors::ItemsOf(*Data, TEXT("Noren")))
	{
		Curtained += InnerLots.Contains(Items.Owners[Item]) ? 1 : 0;
	}
	if (!TestTrue(TEXT("the town, its interaction, a shop's door of each region, curtains in Inner"), Interaction && InnerShop != INDEX_NONE && OuterShop != INDEX_NONE && Curtained > 0))
	{
		return false;
	}
	int32 Told = 0;
	const FDelegateHandle Hearing = DreamCity::Interaction::OnBlockedOpeningsChanged().AddLambda([&Told](const UWorld&) { ++Told; });
	FRegions Regions;
	Regions.Open = { Outer };
	DreamCity::Regions::SetState(World.Get(), &Regions);
	UDreamCityRegionSettings* Settings = GetMutableDefault<UDreamCityRegionSettings>();
	const bool bWas = Settings->bBlockadesStopCrowd;
	ON_SCOPE_EXIT
	{
		Settings->bBlockadesStopCrowd = bWas;
		DreamCity::Interaction::OnBlockedOpeningsChanged().Remove(Hearing);
		DreamCity::Regions::SetState(World.Get(), nullptr);
	};
	const auto LockedBy = [&](const int32 Item, const FDreamCitySpotUser& User)
	{
		EDreamCityDoorLayer By = EDreamCityDoorLayer::Default;
		const EDreamCityDoorAccess Access = Interaction->IsDoorLocked(*Data, Item, User, EDreamCityDoorSide::Outside, &By);
		return Access == EDreamCityDoorAccess::Locked && By == EDreamCityDoorLayer::Region;
	};

	// Shut: Inner's doors locked by their region to the player, a game's character and the navigation, Outer's not.
	TestTrue(TEXT("Inner's door locked to the player by its region"), LockedBy(InnerShop, FDreamCitySpotUser::OfPlayer(0)));
	TestTrue(TEXT("to a game's character"), LockedBy(InnerShop, FDreamCitySpotUser::OfNpc(TEXT("Guard"))));
	TestTrue(TEXT("to the navigation, asking for nobody in particular"), LockedBy(InnerShop, FDreamCitySpotUser()));
	TestFalse(TEXT("Outer's not"), LockedBy(OuterShop, FDreamCitySpotUser::OfPlayer(0)));
	// The city's crowd as the project says.
	Settings->bBlockadesStopCrowd = true;
	TestTrue(TEXT("to the crowd too, blockades stopping it"), LockedBy(InnerShop, FDreamCitySpotUser::OfPerson(nullptr, 1)));
	Settings->bBlockadesStopCrowd = false;
	TestFalse(TEXT("not to the crowd, blockades letting it by"), LockedBy(InnerShop, FDreamCitySpotUser::OfPerson(nullptr, 1)));
	Settings->bBlockadesStopCrowd = true;
	// A game's word for the door over its region's.
	Interaction->SetDoorAccess(*Data, InnerShop, EDreamCityDoorAccess::Open);
	EDreamCityDoorLayer By = EDreamCityDoorLayer::Default;
	TestTrue(TEXT("a game's word for a door over its region's"),
		Interaction->IsDoorLocked(*Data, InnerShop, FDreamCitySpotUser::OfPlayer(0), EDreamCityDoorSide::Outside, &By) == EDreamCityDoorAccess::Open && By == EDreamCityDoorLayer::Game);
	Interaction->SetDoorAccess(*Data, InnerShop, TOptional<EDreamCityDoorAccess>());

	// Its ways out that nothing closes stopped up: a curtain's, one a house of Inner, as wide as the curtain.
	TArray<FDreamCityBlockedOpening> Openings;
	DreamCity::Interaction::ForEachBlockedOpening(World.Get(), [&Openings](const FDreamCityBlockedOpening& Opening) { Openings.Add(Opening); });
	TestTrue(TEXT("told as they were stopped up"), Told >= 1);
	TestTrue(TEXT("each of Inner, as high as a door"), !Openings.ContainsByPredicate([&](const FDreamCityBlockedOpening& Opening)
		{ return !InnerLots.Contains(Opening.Lot) || Opening.Height <= 0.0; }));
	// A curtain's each, as wide as a curtain; the rest the town's door points with no door at all.
	const int32 Curtains = Openings.FilterByPredicate([](const FDreamCityBlockedOpening& Opening) { return FMath::IsNearlyEqual(Opening.Width, 160.0, 1.0); }).Num();
	TestEqual(TEXT("each of Inner's curtains stopped up"), Curtains, Curtained);
	int32 Doored = 0;
	for (const FDreamCityBlockedOpening& Opening : Openings)
	{
		if (FMath::IsNearlyEqual(Opening.Width, 160.0, 1.0))
		{
			continue;
		}
		for (int32 Item = 0; Item < Items.Num(); ++Item)
		{
			Doored += (Items.Flags[Item] & DreamCity::Interaction::ItemFlags::Door) && FVector::Dist2D(FVector(Items.Locations[Item]), Opening.Location) < 150.0 ? 1 : 0;
		}
	}
	TestEqual(FString::Printf(TEXT("the rest (%d) door points with no door of their own"), Openings.Num() - Curtains), Doored, 0);
	// A pawn walked into one meets its box.
	const auto Stopped = [&World](const FDreamCityBlockedOpening& Opening)
	{
		FHitResult Hit;
		const FVector Up(0.0, 0.0, 100.0);
		const bool bHit = World.Get().SweepSingleByChannel(Hit, Opening.Location + Opening.Facing * 120.0 + Up, Opening.Location - Opening.Facing * 60.0 + Up, FQuat::Identity, ECC_Pawn,
			FCollisionShape::MakeCapsule(34.0f, 88.0f));
		return bHit && Cast<UBoxComponent>(Hit.GetComponent()) != nullptr;
	};
	if (!Openings.IsEmpty())
	{
		TestTrue(TEXT("a pawn walking into a way out stopped up meets its box"), Stopped(Openings[0]));
	}

	// Opened: no door locked by its region, nothing stopped up, told.
	const int32 ToldShut = Told;
	Regions.Open.Add(Inner);
	++Regions.Version;
	DreamCity::Regions::TellChanged(World.Get());
	TestFalse(TEXT("opened: Inner's door locked by its region no more"), LockedBy(InnerShop, FDreamCitySpotUser::OfPlayer(0)));
	int32 Left = 0;
	DreamCity::Interaction::ForEachBlockedOpening(World.Get(), [&Left](const FDreamCityBlockedOpening&) { ++Left; });
	TestEqual(TEXT("nothing stopped up"), Left, 0);
	TestTrue(TEXT("told"), Told > ToldShut);
	if (!Openings.IsEmpty())
	{
		TestFalse(TEXT("and a pawn walks through where its box was"), Stopped(Openings[0]));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractGateBlockadeTest, "DreamCity.Interact.Doors.AStationsGatesAreLockedWhileItsGateBlockadeIsClosed",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractGateBlockadeTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Doors::BakeDoorTown(*this));
	if (!Data)
	{
		return false;
	}
	// Two of the town's doors as a station's gates, a third beside them not of its blockade; every region open, the lots of
	// none.
	const FDreamCityInteractionItems& Items = Data->Interaction.Items;
	const TArray<int32> Doors = DreamCityTests::Doors::ItemsOf(*Data, TEXT("Door"));
	if (!TestTrue(TEXT("three doors in the town"), Doors.Num() >= 3))
	{
		return false;
	}
	const int32 Gate = Doors[0];
	const int32 OtherGate = Doors[1];
	const int32 NotAGate = Doors[2];
	FDreamCityBlockade& Blockade = Data->Blockades.AddDefaulted_GetRef();
	Blockade.Id = FDreamCityId(EDreamCityIdKind::Station, 0x6A7E);
	Blockade.Kind = EDreamCityBlockadeKind::Gate;
	Blockade.Pieces = { Items.Pieces[Gate], Items.Pieces[OtherGate] };
	const FDreamCityId Closing = Blockade.Id;

	DreamCityTests::FPhysicsWorld World;
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(&World.Get());
	ADreamCityActor* CityActor = World.Get().SpawnActor<ADreamCityActor>();
	CityActor->City = Data.Get();
	CityActor->Redraw();
	if (!TestNotNull(TEXT("the world's interaction"), Interaction))
	{
		return false;
	}
	const auto LockedBy = [&](const int32 Item, const FDreamCitySpotUser& User)
	{
		EDreamCityDoorLayer By = EDreamCityDoorLayer::Default;
		const EDreamCityDoorAccess Access = Interaction->IsDoorLocked(*Data, Item, User, EDreamCityDoorSide::Outside, &By);
		return Access == EDreamCityDoorAccess::Locked && By == EDreamCityDoorLayer::Region;
	};
	// With no region state, nothing closed.
	TestFalse(TEXT("no state: the gates let through"), LockedBy(Gate, FDreamCitySpotUser::OfPlayer(0)));

	int32 Told = 0;
	const FDelegateHandle Hearing = Interaction->OnDoorAccessChanged.AddLambda([&Told](const UDreamCityData*, TConstArrayView<int32>) { ++Told; });
	FRegions Regions;
	DreamCity::Regions::SetState(World.Get(), &Regions);
	UDreamCityRegionSettings* Settings = GetMutableDefault<UDreamCityRegionSettings>();
	const bool bWas = Settings->bBlockadesStopCrowd;
	ON_SCOPE_EXIT
	{
		Settings->bBlockadesStopCrowd = bWas;
		Interaction->OnDoorAccessChanged.Remove(Hearing);
		DreamCity::Regions::SetState(World.Get(), nullptr);
	};
	TestFalse(TEXT("its blockade open: the gates let through"), LockedBy(Gate, FDreamCitySpotUser::OfPlayer(0)));

	// Closed: its gates locked by it to the player, a game's character and the navigation; the door beside them not.
	const int32 ToldOpen = Told;
	Regions.Closed.Add(Closing);
	++Regions.Version;
	DreamCity::Regions::TellChanged(World.Get());
	TestTrue(TEXT("told as it closes"), Told > ToldOpen);
	TestTrue(TEXT("closed: a gate locked to the player"), LockedBy(Gate, FDreamCitySpotUser::OfPlayer(0)));
	TestTrue(TEXT("and the other gate"), LockedBy(OtherGate, FDreamCitySpotUser::OfPlayer(0)));
	TestTrue(TEXT("to a game's character"), LockedBy(Gate, FDreamCitySpotUser::OfNpc(TEXT("Guard"))));
	TestTrue(TEXT("to the navigation, asking for nobody in particular"), LockedBy(Gate, FDreamCitySpotUser()));
	TestFalse(TEXT("a door not of its blockade, not"), LockedBy(NotAGate, FDreamCitySpotUser::OfPlayer(0)));
	// The city's crowd as the project says.
	Settings->bBlockadesStopCrowd = true;
	TestTrue(TEXT("to the crowd, blockades stopping it"), LockedBy(Gate, FDreamCitySpotUser::OfPerson(nullptr, 1)));
	Settings->bBlockadesStopCrowd = false;
	TestFalse(TEXT("not to the crowd, blockades letting it by"), LockedBy(Gate, FDreamCitySpotUser::OfPerson(nullptr, 1)));
	Settings->bBlockadesStopCrowd = true;
	// A game's word for a gate over its blockade's.
	Interaction->SetDoorAccess(*Data, Gate, EDreamCityDoorAccess::Open);
	EDreamCityDoorLayer By = EDreamCityDoorLayer::Default;
	TestTrue(TEXT("a game's word for a gate over its blockade's"),
		Interaction->IsDoorLocked(*Data, Gate, FDreamCitySpotUser::OfPlayer(0), EDreamCityDoorSide::Outside, &By) == EDreamCityDoorAccess::Open && By == EDreamCityDoorLayer::Game);
	Interaction->SetDoorAccess(*Data, Gate, TOptional<EDreamCityDoorAccess>());
	TestTrue(TEXT("its word taken back, locked again"), LockedBy(Gate, FDreamCitySpotUser::OfPlayer(0)));

	// Opened again: the gates let through, told.
	const int32 ToldClosed = Told;
	Regions.Closed.Reset();
	++Regions.Version;
	DreamCity::Regions::TellChanged(World.Get());
	TestTrue(TEXT("told as it opens"), Told > ToldClosed);
	TestFalse(TEXT("opened: the gate locked by it no more"), LockedBy(Gate, FDreamCitySpotUser::OfPlayer(0)));
	TestFalse(TEXT("nor the other"), LockedBy(OtherGate, FDreamCitySpotUser::OfPlayer(0)));
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
