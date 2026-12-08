// Copyright DreamMoon. All Rights Reserved.

// What of a city's points is kept over a save: what the players, a story's people and a game's characters hold, by the
// identities of the pieces -- not what a crowd's people hold, made again as the save is taken back; and what a city baked
// again no longer has said and let go.

#include "DreamCityAgentsSubsystem.h"
#include "DreamCityInteractionComponent.h"
#include "DreamCityInteractionFixture.h"
#include "DreamCityInteractionSubsystem.h"
#include "DreamCitySpotUser.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "UObject/Class.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractSaveTest, "DreamCity.Interact.Save.WhatPlayersAndStoriesHoldIsKept",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractSaveTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this));
	if (!Data)
	{
		return false;
	}
	DreamCityTests::FPhysicsWorld World;
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(&World.Get());
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(&World.Get());
	if (!TestNotNull(TEXT("the world's interaction"), Interaction) || !TestNotNull(TEXT("its agents"), Agents))
	{
		return false;
	}
	AActor* Holder = World.Get().SpawnActor<AActor>();
	UDreamCityInteractionComponent* Component = NewObject<UDreamCityInteractionComponent>(Holder, TEXT("Interaction"));
	Component->City = Data.Get();
	Component->RegisterComponent();
	const int32 Source = Interaction->FindCity(*Data);
	TestTrue(TEXT("its city's points come in"), Source != 0);

	// Four seats: a player sat on one, someone of the story on their way to another, someone of the crowd to a third.
	FDreamCitySpotSearch Search;
	Search.City = Data.Get();
	Search.Query.Location = FVector::ZeroVector;
	Search.Query.Radius = 1e7;
	Search.Query.Kinds = { DreamCity::Interaction::Seat };
	TArray<FDreamCityFoundSpot> Seats;
	Interaction->FindSpots(Search, Seats);
	if (!TestTrue(TEXT("seats"), Seats.Num() >= 4))
	{
		return false;
	}
	const FDreamCitySpotUser Player = FDreamCitySpotUser::OfPlayer(0);
	const FDreamCitySpotUser Aiko = FDreamCitySpotUser::OfCast(TEXT("Aiko"));
	const FDreamCitySpotUser Anna = FDreamCitySpotUser::OfPerson(GetTransientPackage(), 1);
	Interaction->Occupy(Seats[0].Ref, Player);
	Interaction->Reserve(Seats[1].Ref, Aiko, 5.0);
	Interaction->Reserve(Seats[2].Ref, Anna, 5.0);
	const FDreamCityAgentsState State = Agents->CaptureState();
	const FDreamCityAgentsPart* Part = State.Parts.FindByPredicate([&](const FDreamCityAgentsPart& Each) { return Each.Key == Agents->KeyOf(*Component); });
	const FDreamCityInteractionSaved* Saved = Part ? Part->State.GetPtr<FDreamCityInteractionSaved>() : nullptr;
	if (!TestNotNull(TEXT("the city's interaction saved"), Saved))
	{
		return false;
	}
	TestEqual(TEXT("the player's and the story's kept, not the crowd's"), Saved->Held.Num(), 2);
	TestTrue(TEXT("by the pieces"), Saved->Held.ContainsByPredicate([&](const FDreamCityHeldSpotSaved& Each)
	{
		return Each.Piece == Seats[0].Piece && Each.Point == Seats[0].Ref.Point && Each.Kind == EDreamCitySpotUserKind::Player && Each.bUsed;
	}));
	TestTrue(TEXT("a reservation with what was left of it"), Saved->Held.ContainsByPredicate([&](const FDreamCityHeldSpotSaved& Each)
	{
		return Each.Kind == EDreamCitySpotUserKind::CastMember && Each.Name == TEXT("Aiko") && !Each.bUsed && FMath::IsNearlyEqual(Each.Left, 17.5, 0.01);
	}));

	// Things move on: all let go, someone of the crowd sat where the player was. Taken back, as it was saved -- the crowd's to
	// take their points again.
	Interaction->ReleaseIf([](const FDreamCitySpotRef&, const FDreamCitySpotUser&) { return true; });
	Interaction->Occupy(Seats[0].Ref, Anna);
	Agents->RestoreState(State);
	const FDreamCityOccupant* Sat = Interaction->FindHolder(Seats[0].Ref);
	TestTrue(TEXT("the player sat where they were"), Sat && Sat->User == Player && Sat->State == EDreamCitySpotState::Used);
	const FDreamCityOccupant* Coming = Interaction->FindHolder(Seats[1].Ref);
	TestTrue(TEXT("the story's on their way still"), Coming && Coming->User == Aiko && Coming->State == EDreamCitySpotState::Reserved);
	TestTrue(TEXT("the crowd's as nobody's"), Interaction->StateOf(Seats[2].Ref) == EDreamCitySpotState::Free);

	// A piece the city no longer has: said, and the rest taken back.
	FDreamCityAgentsState Changed = State;
	FDreamCityAgentsPart* ChangedPart = Changed.Parts.FindByPredicate([&](const FDreamCityAgentsPart& Each) { return Each.Key == Agents->KeyOf(*Component); });
	FDreamCityInteractionSaved* Edited = ChangedPart ? ChangedPart->State.GetMutablePtr<FDreamCityInteractionSaved>() : nullptr;
	if (!TestNotNull(TEXT("the save to change"), Edited))
	{
		return false;
	}
	Edited->Held[0].Piece = FDreamCityId(Edited->Held[0].Piece.Kind, Edited->Held[0].Piece.Value ^ 0x5a5a5a5aull);
	AddExpectedMessage(TEXT("DCI1003"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1, false);
	Agents->RestoreState(Changed);
	TestEqual(TEXT("the rest taken back"), Interaction->GetOccupancy().Num(), 1);
	Component->DestroyComponent();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractSaveOldKindTest, "DreamCity.Interact.Save.OldCastKindStillReads",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractSaveOldKindTest::RunTest(const FString& Parameters)
{
	// A save keeps a user's kind by its name: one written while a cast member was still Cast reads as CastMember.
	const UEnum* Kind = StaticEnum<EDreamCitySpotUserKind>();
	const int64 CastMember = static_cast<int64>(EDreamCitySpotUserKind::CastMember);
	TestEqual(TEXT("the old short name"), Kind->GetValueByNameString(TEXT("Cast")), CastMember);
	TestEqual(TEXT("the old full name"), Kind->GetValueByName(FName(TEXT("EDreamCitySpotUserKind::Cast"))), CastMember);
	return true;
}

#endif
