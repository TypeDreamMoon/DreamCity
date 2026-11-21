// Copyright DreamMoon. All Rights Reserved.

// Who uses a point: told apart by what their kind is known by, and which of two comes first.

#include "DreamCitySpotUser.h"
#include "Misc/AutomationTest.h"
#include "UObject/Package.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractUsersTest, "DreamCity.Interact.Users.WhoIsWhoAndWhoComesFirst",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractUsersTest::RunTest(const FString& Parameters)
{
	UObject* Crowd = GetTransientPackage();
	UObject* Other = UPackage::StaticClass()->GetDefaultObject();

	// Each known by what their kind says.
	TestTrue(TEXT("a player by their index"), FDreamCitySpotUser::OfPlayer(0) == FDreamCitySpotUser::OfPlayer(0));
	TestFalse(TEXT("another player"), FDreamCitySpotUser::OfPlayer(0) == FDreamCitySpotUser::OfPlayer(1));
	TestTrue(TEXT("someone of a cast by their name"), FDreamCitySpotUser::OfCast(TEXT("Aiko")) == FDreamCitySpotUser::OfCast(TEXT("Aiko")));
	TestTrue(TEXT("a person by their crowd and number"), FDreamCitySpotUser::OfPerson(Crowd, 4) == FDreamCitySpotUser::OfPerson(Crowd, 4));
	TestFalse(TEXT("the same number of another crowd"), FDreamCitySpotUser::OfPerson(Crowd, 4) == FDreamCitySpotUser::OfPerson(Other, 4));
	TestFalse(TEXT("a player is no person"), FDreamCitySpotUser::OfPlayer(4) == FDreamCitySpotUser::OfPerson(Crowd, 4));
	TestTrue(TEXT("a character by its id, its actor or not"), FDreamCitySpotUser::OfNpc(TEXT("Guard"), Crowd) == FDreamCitySpotUser::OfNpc(TEXT("Guard")));
	TestEqual(TEXT("and hashed alike"), GetTypeHash(FDreamCitySpotUser::OfNpc(TEXT("Guard"), Crowd)), GetTypeHash(FDreamCitySpotUser::OfNpc(TEXT("Guard"))));
	TestTrue(TEXT("one with no id by its actor"), FDreamCitySpotUser::OfNpc(NAME_None, Crowd) == FDreamCitySpotUser::OfNpc(NAME_None, Crowd));
	TestFalse(TEXT("another actor"), FDreamCitySpotUser::OfNpc(NAME_None, Crowd) == FDreamCitySpotUser::OfNpc(NAME_None, Other));

	// A player before someone of a story, before a game's character, before someone of a crowd.
	TestTrue(TEXT("a player first"), FDreamCitySpotUser::OfPlayer(0).Priority() > FDreamCitySpotUser::OfCast(TEXT("Aiko")).Priority());
	TestTrue(TEXT("a story's before a game's"), FDreamCitySpotUser::OfCast(TEXT("Aiko")).Priority() > FDreamCitySpotUser::OfNpc(TEXT("Guard")).Priority());
	TestTrue(TEXT("a game's before a crowd's"), FDreamCitySpotUser::OfNpc(TEXT("Guard")).Priority() > FDreamCitySpotUser::OfPerson(Crowd, 1).Priority());

	// Kept over a save: all but the crowd's, and a character's that has no id.
	TestTrue(TEXT("a player's kept"), FDreamCitySpotUser::OfPlayer(0).IsKept());
	TestTrue(TEXT("a cast's kept"), FDreamCitySpotUser::OfCast(TEXT("Aiko")).IsKept());
	TestTrue(TEXT("a character's with an id kept"), FDreamCitySpotUser::OfNpc(TEXT("Guard")).IsKept());
	TestFalse(TEXT("one's with none not"), FDreamCitySpotUser::OfNpc(NAME_None, Crowd).IsKept());
	TestFalse(TEXT("a crowd's not"), FDreamCitySpotUser::OfPerson(Crowd, 1).IsKept());

	// A point by its source, item and point.
	TestTrue(TEXT("no point"), !FDreamCitySpotRef().IsValid());
	TestTrue(TEXT("a point"), FDreamCitySpotRef(1, 0, 2).IsValid());
	TestTrue(TEXT("ordered by source, item, point"), FDreamCitySpotRef(1, 5, 9) < FDreamCitySpotRef(1, 6, 0) && FDreamCitySpotRef(1, 6, 0) < FDreamCitySpotRef(2, 0, 0));
	return true;
}

#endif
