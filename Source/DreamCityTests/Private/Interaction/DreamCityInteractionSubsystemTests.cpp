// Copyright DreamMoon. All Rights Reserved.

// The world's one table of who holds a city's points: found nearest first, for whom they may be; reserved, taken over by
// someone before, in use, let go and run out; a bench sat on not lain on; a piece put off putting out whoever is at it; a
// game's rules over who may use what; and each of it told among the agents' events.

#include "DreamCityAgentsSubsystem.h"
#include "DreamCityInteractionEvents.h"
#include "DreamCityInteractionFixture.h"
#include "DreamCityInteractionSubsystem.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityInteractionSubsystemTests
{
	/** A game's rule: nobody of a crowd sits anywhere. */
	class FNoCrowd final : public IDreamCityInteractionPolicy
	{
	public:
		virtual bool CanUse(const FDreamCitySpotUser& User, const FDreamCityFoundSpot& Spot) const override
		{
			return User.Kind != EDreamCitySpotUserKind::Person && IDreamCityInteractionPolicy::CanUse(User, Spot);
		}
	};
}

using namespace DreamCityInteractionSubsystemTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractSubsystemTest, "DreamCity.Interact.Subsystem.FindReserveUseAndTell",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractSubsystemTest::RunTest(const FString& Parameters)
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
	TArray<FGameplayTag> Told;
	TArray<FDreamCitySpotEvent> Said;
	const FDelegateHandle Hearing = Agents->OnAgentEvent.AddLambda([&](const FDreamCityAgentEvent& Event)
	{
		if (const FDreamCitySpotEvent* Spot = Event.Payload.GetPtr<FDreamCitySpotEvent>())
		{
			Told.Add(Event.Tag);
			Said.Add(*Spot);
		}
	});
	UObject* Crowd = GetTransientPackage();
	const FDreamCitySpotUser Anna = FDreamCitySpotUser::OfPerson(Crowd, 1);
	const FDreamCitySpotUser Ben = FDreamCitySpotUser::OfPerson(Crowd, 2);
	const FDreamCitySpotUser Player = FDreamCitySpotUser::OfPlayer(0);

	// A bench's seats, nearest first, all free; and its lie, on the same item.
	int32 First = 0;
	while (First < Data->Interaction.Items.Num() && DreamCityTests::Interaction::CountOf(DreamCityTests::Interaction::SpotsOf(*Data, First), DreamCity::Interaction::Lie) == 0)
	{
		++First;
	}
	if (!TestTrue(TEXT("a bench"), First < Data->Interaction.Items.Num()))
	{
		return false;
	}
	FDreamCitySpotSearch Search;
	Search.City = Data.Get();
	Search.Query.Location = DreamCityTests::Interaction::SpotsOf(*Data, First)[0].Transform.GetLocation();
	Search.Query.Radius = 300.0;
	Search.Query.Kinds = { DreamCity::Interaction::Seat };
	TArray<FDreamCityFoundSpot> Seats;
	Interaction->FindSpots(Search, Seats);
	if (!TestTrue(TEXT("a bench's seats"), Seats.Num() >= 3))
	{
		return false;
	}
	TestTrue(TEXT("nearest first"), Seats[0].Distance <= Seats[1].Distance && Seats[1].Distance <= Seats[2].Distance);
	TestTrue(TEXT("free"), Seats[0].State == EDreamCitySpotState::Free);
	TestTrue(TEXT("of its piece"), Seats[0].Piece == Data->Interaction.Items.Pieces[Seats[0].Ref.Item]);
	const FDreamCitySpotRef Seat = Seats[0].Ref;
	const TArray<FDreamCitySpot> Bench = DreamCityTests::Interaction::SpotsOf(*Data, Seat.Item);
	const int32 LieIndex = Bench.IndexOfByPredicate([](const FDreamCitySpot& Spot) { return Spot.Kind == DreamCity::Interaction::Lie; });
	const FDreamCitySpotRef Lie(Seat.Source, Seat.Item, LieIndex);
	TestTrue(TEXT("the bench's lie takes its seats"), LieIndex != INDEX_NONE && Interaction->BlocksOf(Lie).Contains(Seat));

	// Reserved for one, nobody else of the crowd finds it -- unless asking for those taken too, its holder said.
	TestTrue(TEXT("reserved"), Interaction->Reserve(Seat, Anna, 10.0));
	Search.User = Ben;
	TArray<FDreamCityFoundSpot> ForBen;
	Interaction->FindSpots(Search, ForBen);
	TestFalse(TEXT("not found for another"), ForBen.ContainsByPredicate([&Seat](const FDreamCityFoundSpot& Each) { return Each.Ref == Seat; }));
	Search.bTaken = true;
	ForBen.Reset();
	Interaction->FindSpots(Search, ForBen);
	const FDreamCityFoundSpot* Taken = ForBen.FindByPredicate([&Seat](const FDreamCityFoundSpot& Each) { return Each.Ref == Seat; });
	TestTrue(TEXT("found among those taken, and whose"), Taken && Taken->State == EDreamCitySpotState::Reserved && Taken->Holder == Anna);
	Search.bTaken = false;

	// A player takes it over; the one put off told; in use, and told.
	TestTrue(TEXT("a player takes it"), Interaction->Reserve(Seat, Player, 2.0));
	TestTrue(TEXT("Anna told she is put off"), Told.Num() == 1 && Told[0] == DreamCity::Tags::SpotBumped && Said[0].User == Anna && Said[0].Kind == DreamCity::Interaction::Seat);
	TestTrue(TEXT("in use"), Interaction->Occupy(Seat, Player) && Interaction->StateOf(Seat) == EDreamCitySpotState::Used);
	TestTrue(TEXT("and told"), Told.Num() == 2 && Told[1] == DreamCity::Tags::SpotTaken && Said[1].User == Player && Said[1].Piece.IsValid());
	TestTrue(TEXT("once"), Interaction->Occupy(Seat, Player) && Told.Num() == 2);
	TestFalse(TEXT("sat on, not lain on"), Interaction->CanTake(Lie, Ben));

	// One at a time: Ben's next seat lets go of the one before.
	const FDreamCitySpotRef Other = Seats[1].Ref;
	const FDreamCitySpotRef Third = Seats[2].Ref;
	TestTrue(TEXT("Ben reserves one"), Interaction->Reserve(Other, Ben, 5.0));
	TestTrue(TEXT("and then another"), Interaction->Reserve(Third, Ben, 5.0));
	TestTrue(TEXT("the first let go, told"), Interaction->StateOf(Other) == EDreamCitySpotState::Free && Told.Last(0) == DreamCity::Tags::SpotFreed
		&& Said.Last(0).Spot == Other && Said.Last(0).Why == EDreamCitySpotLoss::Released);
	TestTrue(TEXT("held by Ben"), Interaction->HeldBy(Ben) == Third);

	// Run out on the city's clock: ten seconds beyond a walk of none.
	Interaction->Release(Third, Ben);
	TestTrue(TEXT("reserved with no walk"), Interaction->Reserve(Third, Ben, 0.0));
	Agents->Tick(9.0f);
	Interaction->Tick(0.0f);
	TestTrue(TEXT("not yet"), Interaction->StateOf(Third) == EDreamCitySpotState::Reserved);
	Agents->Tick(2.0f);
	Interaction->Tick(0.0f);
	TestTrue(TEXT("run out, told"), Interaction->StateOf(Third) == EDreamCitySpotState::Free && Told.Last(0) == DreamCity::Tags::SpotFreed && Said.Last(0).Why == EDreamCitySpotLoss::Expired);

	// The piece knocked over: the player put out and told; nobody finds its points until it is up.
	Interaction->SetPieceOff(*Data, Seat.Item, 1, true);
	TestTrue(TEXT("put out, told"), Interaction->StateOf(Seat) == EDreamCitySpotState::Off && Told.Last(0) == DreamCity::Tags::SpotLost && Said.Last(0).User == Player);
	Search.User = Player;
	TArray<FDreamCityFoundSpot> Down;
	Interaction->FindSpots(Search, Down);
	TestFalse(TEXT("none of its points found"), Down.ContainsByPredicate([&Seat](const FDreamCityFoundSpot& Each) { return Each.Ref.Item == Seat.Item; }));
	Interaction->SetPieceOff(*Data, Seat.Item, 1, false);

	// A game's rule over the points' own: nobody of the crowd sits.
	Interaction->SetPolicy(MakeShared<FNoCrowd>());
	Search.User = Anna;
	TArray<FDreamCityFoundSpot> Kept;
	Interaction->FindSpots(Search, Kept);
	TestTrue(TEXT("no seat for the crowd"), Kept.IsEmpty() && !Interaction->Reserve(Seat, Anna, 1.0));
	TestTrue(TEXT("one for a player still"), Interaction->CanTake(Seat, Player));
	Interaction->SetPolicy(nullptr);
	TestTrue(TEXT("the crowd's again"), Interaction->CanTake(Seat, Anna));

	// Baked again: what was held of it lost, its points come in afresh.
	Interaction->Reserve(Seat, Player, 1.0);
	++Data->Revision;
	const int32 Source = Interaction->AddCity(*Data);
	TestTrue(TEXT("the same source"), Source == Seat.Source);
	TestTrue(TEXT("what was held lost"), Interaction->GetOccupancy().Num() == 0 && Told.Last(0) == DreamCity::Tags::SpotLost);
	Agents->OnAgentEvent.Remove(Hearing);
	return true;
}

#endif
