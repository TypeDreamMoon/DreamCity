// Copyright DreamMoon. All Rights Reserved.

// Who holds which points, as plain numbers: reserved, in use, let go and run out; one before another taking what the other
// only reserved; a bench lain on taking its seats; a piece gone off putting out whoever is at it; and the changes counted.

#include "DreamCityOccupancy.h"
#include "Misc/AutomationTest.h"
#include "UObject/Package.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityInteractionOccupancyTests
{
	/** A bench of item 7 of source 1: three seats, and a lie that takes them. */
	const FDreamCitySpotRef Seat0(1, 7, 0);
	const FDreamCitySpotRef Seat1(1, 7, 1);
	const FDreamCitySpotRef Seat2(1, 7, 2);
	const FDreamCitySpotRef Lie(1, 7, 3);
	const TArray<FDreamCitySpotRef> Seats = { Seat0, Seat1, Seat2 };
}

using namespace DreamCityInteractionOccupancyTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractOccupancyTest, "DreamCity.Interact.Occupancy.ReservedUsedLetGoAndRunOut",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractOccupancyTest::RunTest(const FString& Parameters)
{
	UObject* Crowd = GetTransientPackage();
	const FDreamCitySpotUser Anna = FDreamCitySpotUser::OfPerson(Crowd, 1);
	const FDreamCitySpotUser Ben = FDreamCitySpotUser::OfPerson(Crowd, 2);
	FDreamCityOccupancy Table;
	TArray<FDreamCitySpotLost> Lost;

	// Reserved, nobody else's; in use; let go only by whoever holds it.
	TestTrue(TEXT("free to start with"), Table.StateOf(Seat0) == EDreamCitySpotState::Free && Table.Num() == 0);
	TestTrue(TEXT("reserved"), Table.Reserve(Seat0, {}, Anna, 0.0, 30.0, EDreamCitySpotClock::City, Lost));
	TestTrue(TEXT("as reserved"), Table.StateOf(Seat0) == EDreamCitySpotState::Reserved);
	TestFalse(TEXT("not for another of the same standing"), Table.CanTake(Seat0, {}, Ben) || Table.Reserve(Seat0, {}, Ben, 0.0, 30.0, EDreamCitySpotClock::City, Lost));
	TestTrue(TEXT("again for the one who holds it"), Table.Reserve(Seat0, {}, Anna, 1.0, 31.0, EDreamCitySpotClock::City, Lost));
	TestTrue(TEXT("in use"), Table.Occupy(Seat0, {}, Anna, 5.0, EDreamCitySpotClock::City, Lost));
	TestTrue(TEXT("as in use"), Table.StateOf(Seat0) == EDreamCitySpotState::Used && Table.Find(Seat0) && Table.Find(Seat0)->User == Anna);
	TestFalse(TEXT("let go only by who holds it"), Table.Release(Seat0, Ben));
	TestTrue(TEXT("let go"), Table.Release(Seat0, Anna) && Table.StateOf(Seat0) == EDreamCitySpotState::Free);
	TestTrue(TEXT("and taken straight into use"), Table.Occupy(Seat0, {}, Ben, 6.0, EDreamCitySpotClock::City, Lost) && Table.HeldBy(Ben) == TArray<FDreamCitySpotRef>{ Seat0 });
	TestTrue(TEXT("nothing put out so far"), Lost.IsEmpty());
	Table.Release(Seat0, Ben);

	// Run out on its own clock: the city's for a person, the world's for a player, whatever the other says.
	const FDreamCitySpotUser Player = FDreamCitySpotUser::OfPlayer(0);
	Table.Reserve(Seat0, {}, Anna, 0.0, 30.0, EDreamCitySpotClock::City, Lost);
	Table.Reserve(Seat1, {}, Player, 0.0, 30.0, EDreamCitySpotClock::World, Lost);
	Table.Reserve(Seat2, {}, Ben, 0.0, 30.0, EDreamCitySpotClock::City, Lost);
	Table.Occupy(Seat2, {}, Ben, 0.0, EDreamCitySpotClock::City, Lost);
	TestTrue(TEXT("renewed"), Table.Renew(Seat0, Anna, 50.0));
	TestFalse(TEXT("not what is in use"), Table.Renew(Seat2, Ben, 50.0));
	Table.Expire(40.0, 10.0, Lost);
	TestTrue(TEXT("the city's runs on"), Lost.IsEmpty() && Table.StateOf(Seat0) == EDreamCitySpotState::Reserved);
	Table.Expire(60.0, 10.0, Lost);
	TestTrue(TEXT("and out"), Lost.Num() == 1 && Lost[0].Spot == Seat0 && Lost[0].User == Anna && Lost[0].Why == EDreamCitySpotLoss::Expired && !Lost[0].bUsed);
	TestTrue(TEXT("the world's not yet"), Table.StateOf(Seat1) == EDreamCitySpotState::Reserved);
	Lost.Reset();
	Table.Expire(60.0, 30.0, Lost);
	TestTrue(TEXT("the world's out in its turn"), Lost.Num() == 1 && Lost[0].Spot == Seat1 && Lost[0].User == Player);
	TestTrue(TEXT("what is in use never"), Table.StateOf(Seat2) == EDreamCitySpotState::Used);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractOccupancyOrderTest, "DreamCity.Interact.Occupancy.WhoComesFirstAndWhatTakesWhat",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractOccupancyOrderTest::RunTest(const FString& Parameters)
{
	UObject* Crowd = GetTransientPackage();
	const FDreamCitySpotUser Anna = FDreamCitySpotUser::OfPerson(Crowd, 1);
	const FDreamCitySpotUser Ben = FDreamCitySpotUser::OfPerson(Crowd, 2);
	const FDreamCitySpotUser Player = FDreamCitySpotUser::OfPlayer(0);
	const FDreamCitySpotUser Aiko = FDreamCitySpotUser::OfCast(TEXT("Aiko"));
	FDreamCityOccupancy Table;
	TArray<FDreamCitySpotLost> Lost;

	// A player takes what someone of the crowd reserved, and they are told; not what they sit on.
	Table.Reserve(Seat0, {}, Anna, 0.0, 30.0, EDreamCitySpotClock::City, Lost);
	TestTrue(TEXT("a player may"), Table.CanTake(Seat0, {}, Player));
	TestTrue(TEXT("and does"), Table.Reserve(Seat0, {}, Player, 1.0, 20.0, EDreamCitySpotClock::World, Lost));
	TestTrue(TEXT("the one put off told"), Lost.Num() == 1 && Lost[0].User == Anna && Lost[0].Why == EDreamCitySpotLoss::Bumped);
	TestTrue(TEXT("the player's now"), Table.Find(Seat0) && Table.Find(Seat0)->User == Player);
	TestFalse(TEXT("someone of the story not over the player"), Table.CanTake(Seat0, {}, Aiko));
	Lost.Reset();
	Table.Occupy(Seat1, {}, Ben, 0.0, EDreamCitySpotClock::City, Lost);
	TestFalse(TEXT("not what someone sits on"), Table.CanTake(Seat1, {}, Player) || Table.Occupy(Seat1, {}, Player, 1.0, EDreamCitySpotClock::World, Lost));
	TestTrue(TEXT("nobody put off"), Lost.IsEmpty() && Table.Find(Seat1)->User == Ben);
	Table.Reset();

	// A bench lain on takes its seats; with someone sat on it, nobody lies on it.
	TestTrue(TEXT("lain on"), Table.Occupy(Lie, Seats, Anna, 0.0, EDreamCitySpotClock::City, Lost));
	TestTrue(TEXT("its seats taken with it"), Table.StateOf(Seat0) == EDreamCitySpotState::Blocked && Table.StateOf(Seat2) == EDreamCitySpotState::Blocked);
	TestFalse(TEXT("nobody sits by them"), Table.CanTake(Seat1, {}, Ben) || Table.CanTake(Seat1, {}, Player));
	TestEqual(TEXT("one held, not three"), Table.Num(), 1);
	Table.Release(Lie, Anna);
	TestTrue(TEXT("the seats free again"), Table.StateOf(Seat1) == EDreamCitySpotState::Free);
	Table.Occupy(Seat1, {}, Ben, 0.0, EDreamCitySpotClock::City, Lost);
	TestFalse(TEXT("sat on, nobody lies on it"), Table.CanTake(Lie, Seats, Anna) || Table.CanTake(Lie, Seats, Player));
	Table.Release(Seat1, Ben);
	// Someone reserved to lie on it put off by a player sitting there.
	Table.Reserve(Lie, Seats, Anna, 0.0, 30.0, EDreamCitySpotClock::City, Lost);
	TestTrue(TEXT("a player sits where someone meant to lie"), Table.Reserve(Seat2, {}, Player, 0.0, 30.0, EDreamCitySpotClock::World, Lost));
	TestTrue(TEXT("the one who meant to lie told"), Lost.Num() == 1 && Lost[0].Spot == Lie && Lost[0].User == Anna && Lost[0].Why == EDreamCitySpotLoss::Bumped);
	TestTrue(TEXT("the others free"), Table.StateOf(Seat0) == EDreamCitySpotState::Free);
	Lost.Reset();
	Table.Reset();

	// Of two after one point, the first who asks has it: the same every time they ask in the same order.
	TestTrue(TEXT("the first"), Table.Reserve(Seat0, {}, Anna, 0.0, 30.0, EDreamCitySpotClock::City, Lost));
	TestFalse(TEXT("not the second"), Table.Reserve(Seat0, {}, Ben, 0.0, 30.0, EDreamCitySpotClock::City, Lost));
	Table.Reset();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractOccupancyOffTest, "DreamCity.Interact.Occupancy.PiecesOffPeopleGoneAndChanges",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractOccupancyOffTest::RunTest(const FString& Parameters)
{
	UObject* Crowd = GetTransientPackage();
	const FDreamCitySpotUser Anna = FDreamCitySpotUser::OfPerson(Crowd, 1);
	const FDreamCitySpotUser Ben = FDreamCitySpotUser::OfPerson(Crowd, 2);
	const FDreamCitySpotUser Player = FDreamCitySpotUser::OfPlayer(0);
	FDreamCityOccupancy Table;
	TArray<FDreamCitySpotLost> Lost;

	// A piece knocked over puts out whoever is at it, and is nobody's until it is up again -- for every reason it was off for.
	Table.Occupy(Seat0, {}, Anna, 0.0, EDreamCitySpotClock::City, Lost);
	Table.Reserve(Seat1, {}, Player, 0.0, 30.0, EDreamCitySpotClock::World, Lost);
	Table.Occupy(FDreamCitySpotRef(1, 8, 0), {}, Ben, 0.0, EDreamCitySpotClock::City, Lost);
	Table.SetOff(1, 7, 1u << 0, true, Lost);
	TestEqual(TEXT("both at it put out"), Lost.Num(), 2);
	TestTrue(TEXT("each told it is lost"), Lost.Num() == 2 && Lost[0].Spot == Seat0 && Lost[0].bUsed && Lost[1].Spot == Seat1 && !Lost[1].bUsed
		&& Lost[0].Why == EDreamCitySpotLoss::Lost && Lost[1].Why == EDreamCitySpotLoss::Lost);
	TestTrue(TEXT("the piece beside it as it was"), Table.StateOf(FDreamCitySpotRef(1, 8, 0)) == EDreamCitySpotState::Used);
	TestTrue(TEXT("off"), Table.StateOf(Seat2) == EDreamCitySpotState::Off && !Table.CanTake(Seat2, {}, Player));
	Table.SetOff(1, 7, 1u << 3, true, Lost);
	Table.SetOff(1, 7, 1u << 0, false, Lost);
	TestTrue(TEXT("still off for the other reason"), Table.OffReasons(1, 7) == (1u << 3) && !Table.CanTake(Seat2, {}, Player));
	Table.SetOff(1, 7, 1u << 3, false, Lost);
	TestTrue(TEXT("on again"), Table.OffReasons(1, 7) == 0 && Table.CanTake(Seat2, {}, Player));
	Lost.Reset();

	// Someone gone lets go of all they had; a source gone puts out all at its points.
	Table.Reserve(Seat2, {}, Ben, 0.0, 30.0, EDreamCitySpotClock::City, Lost);
	TestEqual(TEXT("all Ben had let go"), Table.ReleaseWhere([&Ben](const FDreamCitySpotUser& User) { return User == Ben; }), 2);
	TestEqual(TEXT("nothing left"), Table.Num(), 0);
	Table.Occupy(FDreamCitySpotRef(2, 0, 1), {}, Player, 0.0, EDreamCitySpotClock::World, Lost);
	Table.Occupy(Seat0, {}, Anna, 0.0, EDreamCitySpotClock::City, Lost);
	Table.RemoveSource(2, Lost);
	TestTrue(TEXT("the player at the source gone told"), Lost.Num() == 1 && Lost[0].User == Player && Lost[0].Why == EDreamCitySpotLoss::Lost);
	TestTrue(TEXT("the other source's as it was"), Table.Num() == 1 && Table.StateOf(Seat0) == EDreamCitySpotState::Used);
	Lost.Reset();

	// Each change counted, and what changed since one told: held or let go.
	const uint64 Before = Table.GetChange();
	Table.Reserve(Seat1, {}, Ben, 0.0, 30.0, EDreamCitySpotClock::City, Lost);
	Table.Release(Seat0, Anna);
	TestEqual(TEXT("two changes"), Table.GetChange(), Before + 2);
	TestTrue(TEXT("what changed"), Table.ChangedSince(Before) == TArray<FDreamCitySpotRef>{ Seat0, Seat1 });
	TestTrue(TEXT("nothing since now"), Table.ChangedSince(Table.GetChange()).IsEmpty());
	return true;
}

#endif
