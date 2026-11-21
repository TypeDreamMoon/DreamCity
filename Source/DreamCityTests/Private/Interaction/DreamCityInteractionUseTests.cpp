// Copyright DreamMoon. All Rights Reserved.

// What a point someone uses says as it is taken into use: Used after Taken, with its tags, the lot its piece stands on and
// its shop's brand, and again under the tag its own Event names -- said once, where that names no tag registered.

#include "DreamCityAgentsSubsystem.h"
#include "DreamCityDoorFixture.h"
#include "DreamCityInteractionEvents.h"
#include "DreamCityInteractionSubsystem.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "NativeGameplayTags.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityInteractionUseTests
{
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TestUseVending, "DreamCity.Test.Use.Vending");
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractUsedTest, "DreamCity.Interact.Use.APointUsedSaysWhatItIsAndWhere",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractUsedTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityInteractionUseTests;
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Doors::BakeDoorTown(*this));
	if (!Data)
	{
		return false;
	}
	const TArray<int32> Machines = DreamCityTests::Doors::ItemsOf(*Data, TEXT("Machine"));
	const TArray<int32> Bins = DreamCityTests::Doors::ItemsOf(*Data, TEXT("Bin"));
	DreamCityTests::FPhysicsWorld World;
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(&World.Get());
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(&World.Get());
	if (!TestTrue(TEXT("a machine and a bin, the world's interaction"), !Machines.IsEmpty() && !Bins.IsEmpty() && Interaction && Agents))
	{
		return false;
	}
	TArray<FDreamCityAgentEvent> Told;
	const FDelegateHandle Hearing = Agents->OnAgentEvent.AddLambda([&Told](const FDreamCityAgentEvent& Event) { Told.Add(Event); });
	ON_SCOPE_EXIT
	{
		Agents->OnAgentEvent.Remove(Hearing);
	};

	// The machine in use: taken, used, and its own event, in that order.
	const FDreamCitySpotRef Machine = Interaction->RefOf(*Data, Machines[0], 0);
	TestTrue(TEXT("the machine in use"), Interaction->Occupy(Machine, FDreamCitySpotUser::OfPlayer(0)));
	if (!TestEqual(TEXT("told three times"), Told.Num(), 3))
	{
		return false;
	}
	TestTrue(TEXT("taken, then used, then its own event"), Told[0].Tag == DreamCity::Tags::SpotTaken && Told[1].Tag == DreamCity::Tags::SpotUsed
		&& Told[2].Tag == TestUseVending.GetTag());
	const FDreamCitySpotEvent* Used = Told[1].Payload.GetPtr<FDreamCitySpotEvent>();
	const int32 Lot = Used ? Data->FindLot(Used->Lot) : INDEX_NONE;
	TestTrue(TEXT("used: of the kind use, tagged vending, saying its event"), Used && Used->Kind == DreamCity::Interaction::Use
		&& Used->Tags.Contains(TEXT("vending")) && Used->Event == TestUseVending.GetTag());
	TestTrue(TEXT("on the lot its house stands on, as that lot is for"), Data->Lots.IsValidIndex(Lot) && Used->Use == Data->Lots[Lot].Use
		&& Used->Lot == Data->Interaction.Items.Owners[Machines[0]]);
	TestTrue(TEXT("its own event says the same"), Told[2].Payload.GetPtr<FDreamCitySpotEvent>() && Told[2].Payload.GetPtr<FDreamCitySpotEvent>()->Spot == Machine);

	// The bin names a tag none registered: used told all the same, without it, and said once.
	Told.Reset();
	AddExpectedMessage(TEXT("DCI1012"), EAutomationExpectedMessageFlags::Contains, 1);
	const FDreamCitySpotRef Bin = Interaction->RefOf(*Data, Bins[0], 0);
	TestTrue(TEXT("the bin in use"), Interaction->Occupy(Bin, FDreamCitySpotUser::OfPlayer(1)));
	TestTrue(TEXT("let go"), Interaction->Release(Bin, FDreamCitySpotUser::OfPlayer(1)));
	TestTrue(TEXT("in use again"), Interaction->Occupy(Bin, FDreamCitySpotUser::OfPlayer(1)));
	const int32 Usings = Told.FilterByPredicate([](const FDreamCityAgentEvent& Event) { return Event.Tag == DreamCity::Tags::SpotUsed; }).Num();
	TestEqual(TEXT("used each time it was taken"), Usings, 2);
	const FDreamCityAgentEvent* Last = Told.FindLastByPredicate([](const FDreamCityAgentEvent& Event) { return Event.Tag == DreamCity::Tags::SpotUsed; }) != INDEX_NONE
		? &Told[Told.FindLastByPredicate([](const FDreamCityAgentEvent& Event) { return Event.Tag == DreamCity::Tags::SpotUsed; })] : nullptr;
	TestTrue(TEXT("without the tag it names"), Last && Last->Payload.GetPtr<FDreamCitySpotEvent>() && !Last->Payload.GetPtr<FDreamCitySpotEvent>()->Event.IsValid());
	TestEqual(TEXT("taken, freed, taken and used twice: nothing more"), Told.Num(), 5);
	return true;
}

#endif
