// Copyright DreamMoon. All Rights Reserved.

// What a city's doors let through: what each opens into, as its way out says; the layers asked in turn -- a game's say for one
// door, the interiors', the shops', the interaction's own -- the first that says anything having its way; the interaction's
// own rule by the hour and the side; and each change told.

#include "DreamCityAgentsSubsystem.h"
#include "DreamCityDoorFixture.h"
#include "DreamCityInteractionSubsystem.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityInteractionDoorLockTests
{
	/** A layer that says Said of the doors of one kind, nothing of the rest. */
	class FKindRule final : public IDreamCityDoorRule
	{
	public:
		FKindRule(const EDreamCityDoorKind InKind, const EDreamCityDoorAccess InSaid)
			: Kind(InKind)
			, Said(InSaid)
		{
		}

		virtual TOptional<EDreamCityDoorAccess> Access(const FDreamCityDoorQuery& Query) const override
		{
			return Query.Kind == Kind ? TOptional<EDreamCityDoorAccess>(Said) : TOptional<EDreamCityDoorAccess>();
		}

	private:
		EDreamCityDoorKind Kind;
		EDreamCityDoorAccess Said;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractDoorLockTest, "DreamCity.Interact.Doors.EachLayerIsAskedInTurnTheFirstToSayHasItsWay",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractDoorLockTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityInteractionDoorLockTests;
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Doors::BakeDoorTown(*this));
	if (!Data)
	{
		return false;
	}
	DreamCityTests::FPhysicsWorld World;
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(&World.Get());
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(&World.Get());
	const TArray<int32> Shops = DreamCityTests::Doors::ItemsOf(*Data, TEXT("Door"));
	const TArray<int32> Homes = DreamCityTests::Doors::ItemsOf(*Data, TEXT("Gate"));
	const TArray<int32> Sliders = DreamCityTests::Doors::ItemsOf(*Data, TEXT("Slider"));
	const TArray<int32> Machines = DreamCityTests::Doors::ItemsOf(*Data, TEXT("Machine"));
	if (!TestTrue(TEXT("the doors and a machine, the world's interaction"), Interaction && Agents && !Shops.IsEmpty() && !Homes.IsEmpty() && !Sliders.IsEmpty()
		&& !Machines.IsEmpty()))
	{
		return false;
	}
	const int32 Shop = Shops[0];
	const int32 Home = Homes[0];

	// What each opens into, as its way out says.
	FDreamCityDoorQuery Query;
	TestTrue(TEXT("a shop's door, opening a way out of its lot"), Interaction->QueryDoor(*Data, Shop, Query) && Query.Kind == EDreamCityDoorKind::Shop
		&& Data->Connections.IsValidIndex(Query.Connection) && Data->Connections[Query.Connection].Source == Query.DoorPoint
		&& Query.Lot == Data->Connections[Query.Connection].Lot && Query.Piece == Data->Interaction.Items.Pieces[Shop]);
	const int32 ShopWay = Query.Connection;
	TestEqual(TEXT("found again by the way out it opens"), Interaction->DoorItemOf(*Data, ShopWay), Shop);
	TestEqual(TEXT("no door of a way out there is not"), Interaction->DoorItemOf(*Data, Data->Connections.Num()), int32(INDEX_NONE));
	TestTrue(TEXT("a home's gate"), Interaction->QueryDoor(*Data, Home, Query) && Query.Kind == EDreamCityDoorKind::Home);
	TestTrue(TEXT("a sliding door into something else"), Interaction->QueryDoor(*Data, Sliders[0], Query) && Query.Kind == EDreamCityDoorKind::Other);
	TestFalse(TEXT("a machine is no door"), Interaction->IsDoor(*Data, Machines[0]) || Interaction->QueryDoor(*Data, Machines[0], Query));

	// A door's ways through, in front of it and behind, are points a search finds, as a machine's is.
	FDreamCitySpotSearch Search;
	Search.City = Data.Get();
	Search.Query.Location = Data->Interaction.Items.TransformOf(Shop).GetLocation();
	Search.Query.Radius = 120.0;
	Search.Query.Below = 300.0;
	Search.Query.Above = 300.0;
	TArray<FDreamCityFoundSpot> Near;
	Interaction->FindSpots(Search, Near);
	TestEqual(TEXT("its two ways through found"), Near.FilterByPredicate([Shop](const FDreamCityFoundSpot& Each) { return Each.Ref.Item == Shop; }).Num(), 2);

	// The interaction's own rule: a shop open by day from outside, shut at night but from inside; a home the player's not.
	const FDreamCitySpotUser Player = FDreamCitySpotUser::OfPlayer(0);
	EDreamCityDoorLayer SaidBy = EDreamCityDoorLayer::Game;
	Agents->SetHourOfDay(12.0f);
	TestTrue(TEXT("a shop at noon"), Interaction->IsDoorLocked(*Data, Shop, Player, EDreamCityDoorSide::Outside, &SaidBy) == EDreamCityDoorAccess::Open
		&& SaidBy == EDreamCityDoorLayer::Default);
	Agents->SetHourOfDay(23.0f);
	TestEqual(TEXT("a shop at night, from outside"), Interaction->IsDoorLocked(*Data, Shop, Player), EDreamCityDoorAccess::Locked);
	TestEqual(TEXT("from inside, out"), Interaction->IsDoorLocked(*Data, Shop, Player, EDreamCityDoorSide::Inside), EDreamCityDoorAccess::Open);
	TestEqual(TEXT("a home, to the player"), Interaction->IsDoorLocked(*Data, Home, Player), EDreamCityDoorAccess::Locked);
	TestEqual(TEXT("a home, to nobody in particular"), Interaction->IsDoorLocked(*Data, Home), EDreamCityDoorAccess::Locked);
	TestEqual(TEXT("a home, to a game's character"), Interaction->IsDoorLocked(*Data, Home, FDreamCitySpotUser::OfNpc(TEXT("Guard"))), EDreamCityDoorAccess::Open);
	TestEqual(TEXT("a door into something else"), Interaction->IsDoorLocked(*Data, Sliders[0], Player), EDreamCityDoorAccess::Open);

	// Every change told, of the doors it is of.
	TArray<TPair<const UDreamCityData*, TArray<int32>>> Told;
	const FDelegateHandle Hearing = Interaction->OnDoorAccessChanged.AddLambda([&Told](const UDreamCityData* City, const TConstArrayView<int32> Items)
	{
		Told.Emplace(City, TArray<int32>(Items));
	});
	ON_SCOPE_EXIT
	{
		Interaction->OnDoorAccessChanged.Remove(Hearing);
	};

	// The shops' layer over the interaction's own, the interiors' over the shops'.
	Agents->SetHourOfDay(12.0f);
	Interaction->SetDoorRule(EDreamCityDoorLayer::Shop, MakeShared<FKindRule>(EDreamCityDoorKind::Shop, EDreamCityDoorAccess::Locked));
	TestTrue(TEXT("a shop's rule: locked at noon"), Interaction->IsDoorLocked(*Data, Shop, Player, EDreamCityDoorSide::Outside, &SaidBy) == EDreamCityDoorAccess::Locked
		&& SaidBy == EDreamCityDoorLayer::Shop);
	TestTrue(TEXT("saying nothing of a home"), Interaction->IsDoorLocked(*Data, Home, Player, EDreamCityDoorSide::Outside, &SaidBy) == EDreamCityDoorAccess::Locked
		&& SaidBy == EDreamCityDoorLayer::Default);
	Interaction->SetDoorRule(EDreamCityDoorLayer::Interior, MakeShared<FKindRule>(EDreamCityDoorKind::Shop, EDreamCityDoorAccess::NotReady));
	TestTrue(TEXT("its room not ready, over the shop's hours"), Interaction->IsDoorLocked(*Data, Shop, Player, EDreamCityDoorSide::Outside, &SaidBy) == EDreamCityDoorAccess::NotReady
		&& SaidBy == EDreamCityDoorLayer::Interior);
	TestTrue(TEXT("each rule set: every city's doors told"), Told.Num() == 2 && !Told[1].Key && Told[1].Value.IsEmpty());

	// A game's say for one door over everything, until its owner restores what it owns.
	Told.Reset();
	TestTrue(TEXT("the shop's door let open by a game"), Interaction->SetDoorAccess(*Data, Shop, EDreamCityDoorAccess::Open, TEXT("Room.1")));
	TestTrue(TEXT("open, a game saying so"), Interaction->IsDoorLocked(*Data, Shop, Player, EDreamCityDoorSide::Outside, &SaidBy) == EDreamCityDoorAccess::Open
		&& SaidBy == EDreamCityDoorLayer::Game);
	TestTrue(TEXT("told of that door"), Told.Num() == 1 && Told[0].Key == Data.Get() && Told[0].Value == TArray<int32>{ Shop });
	TestEqual(TEXT("its owner's put back"), Interaction->RestoreOwned(TEXT("Room.1")), 1);
	TestEqual(TEXT("as its rules say again"), Interaction->IsDoorLocked(*Data, Shop, Player), EDreamCityDoorAccess::NotReady);
	TestTrue(TEXT("told again"), Told.Num() == 2 && Told[1].Value == TArray<int32>{ Shop });
	TestNull(TEXT("nothing of it kept"), Interaction->PieceStateOf(*Data, Data->Interaction.Items.Pieces[Shop]));

	// Its rules changed: of every door, or of the doors of some ways out.
	Told.Reset();
	Interaction->DoorRulesChanged(Data.Get());
	const int32 Ways[] = { ShopWay, -7 };
	Interaction->DoorRulesChanged(*Data, Ways);
	TestTrue(TEXT("every door of the city, then the shop's door alone"), Told.Num() == 2 && Told[0].Key == Data.Get() && Told[0].Value.IsEmpty()
		&& Told[1].Value == TArray<int32>{ Shop });
	const int32 None[] = { -7 };
	Interaction->DoorRulesChanged(*Data, None);
	TestEqual(TEXT("a way out with no door: nothing told"), Told.Num(), 2);
	Interaction->SetDoorRule(EDreamCityDoorLayer::Interior, nullptr);
	Interaction->SetDoorRule(EDreamCityDoorLayer::Shop, nullptr);
	TestEqual(TEXT("the rules taken away: as the interaction's own"), Interaction->IsDoorLocked(*Data, Shop, Player), EDreamCityDoorAccess::Open);

	// No door: said, and locked.
	AddExpectedMessage(TEXT("DCI1013"), EAutomationExpectedMessageFlags::Contains, 2);
	TestEqual(TEXT("a machine's lock"), Interaction->IsDoorLocked(*Data, Machines[0], Player), EDreamCityDoorAccess::Locked);
	TestFalse(TEXT("a machine's lock set"), Interaction->SetDoorAccess(*Data, Machines[0], EDreamCityDoorAccess::Open));
	return true;
}

namespace DreamCityInteractionDoorLockTests
{
	/** Who lives where, as a city's life says: the seventh of a crowd on one lot, a game's characters nowhere; nothing of anyone
	 *  else. */
	class FLives final : public IDreamCityHomeRule
	{
	public:
		explicit FLives(const FDreamCityId& InLot)
			: Lot(InLot)
		{
		}

		virtual TOptional<bool> LivesIn(const FDreamCityDoorQuery& Query) const override
		{
			if (Query.User.Kind == EDreamCitySpotUserKind::Person && Query.User.Number == 7)
			{
				return Query.Lot == Lot;
			}
			return Query.User.Kind == EDreamCitySpotUserKind::Npc ? TOptional<bool>(false) : TOptional<bool>();
		}

	private:
		FDreamCityId Lot;
	};

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractHomeRuleTest, "DreamCity.Interact.Doors.AHomesDoorAsksTheCitysLifeWhoLivesThereBeforeTheirCrowd",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityInteractHomeRuleTest::RunTest(const FString& Parameters)
	{
		const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Doors::BakeDoorTown(*this));
		if (!Data)
		{
			return false;
		}
		DreamCityTests::FPhysicsWorld World;
		UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(&World.Get());
		const TArray<int32> Homes = DreamCityTests::Doors::ItemsOf(*Data, TEXT("Gate"));
		FDreamCityDoorQuery Query;
		FDreamCityDoorQuery Other;
		if (!TestTrue(TEXT("two homes' gates of two lots, the world's interaction"), Interaction && Homes.Num() > 1 && Interaction->QueryDoor(*Data, Homes[0], Query)
			&& Interaction->QueryDoor(*Data, Homes.Last(), Other) && Query.Kind == EDreamCityDoorKind::Home && Query.Lot.IsValid() && Other.Lot != Query.Lot))
		{
			return false;
		}
		const int32 Home = Homes[0];
		int32 Told = 0;
		const FDelegateHandle Hearing = Interaction->OnDoorAccessChanged.AddLambda([&Told](const UDreamCityData*, TConstArrayView<int32>) { ++Told; });
		ON_SCOPE_EXIT
		{
			Interaction->OnDoorAccessChanged.Remove(Hearing);
			Interaction->SetHomeRule(nullptr);
		};
		// Of a crowd that says nothing of who lives where: nobody of it lets in. A game's characters go where the game has them.
		const FDreamCitySpotUser Seventh = FDreamCitySpotUser::OfPerson(GetTransientPackage(), 7);
		const FDreamCitySpotUser Eighth = FDreamCitySpotUser::OfPerson(GetTransientPackage(), 8);
		const FDreamCitySpotUser Character = FDreamCitySpotUser::OfNpc(TEXT("Guest"));
		TestEqual(TEXT("before, kept out"), Interaction->IsDoorLocked(*Data, Home, Seventh), EDreamCityDoorAccess::Locked);
		TestEqual(TEXT("before, a game's character let in"), Interaction->IsDoorLocked(*Data, Home, Character), EDreamCityDoorAccess::Open);

		// The city's life says first: in at their own home, out of another; who it says nothing of asked of their crowd; a game's
		// character kept out where it says so; out from inside, always; said by the interaction's own rule.
		Interaction->SetHomeRule(MakeShared<FLives>(Query.Lot));
		TestEqual(TEXT("every door told changed"), Told, 1);
		EDreamCityDoorLayer SaidBy = EDreamCityDoorLayer::Game;
		TestEqual(TEXT("in at their own home"), Interaction->IsDoorLocked(*Data, Home, Seventh, EDreamCityDoorSide::Outside, &SaidBy), EDreamCityDoorAccess::Open);
		TestTrue(TEXT("as the interaction's own rule says"), SaidBy == EDreamCityDoorLayer::Default);
		TestEqual(TEXT("out of another's"), Interaction->IsDoorLocked(*Data, Homes.Last(), Seventh), EDreamCityDoorAccess::Locked);
		TestEqual(TEXT("one it says nothing of, as their crowd says"), Interaction->IsDoorLocked(*Data, Home, Eighth), EDreamCityDoorAccess::Locked);
		TestEqual(TEXT("a game's character kept out"), Interaction->IsDoorLocked(*Data, Home, Character), EDreamCityDoorAccess::Locked);
		TestEqual(TEXT("out from inside"), Interaction->IsDoorLocked(*Data, Home, Character, EDreamCityDoorSide::Inside), EDreamCityDoorAccess::Open);

		// Taken away: as before.
		Interaction->SetHomeRule(nullptr);
		TestEqual(TEXT("told again"), Told, 2);
		TestEqual(TEXT("as before"), Interaction->IsDoorLocked(*Data, Home, Seventh), EDreamCityDoorAccess::Locked);
		return true;
	}
}

#endif
