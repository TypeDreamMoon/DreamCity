// Copyright DreamMoon. All Rights Reserved.

// The city's people by their routines (Life.md, Routines): each resident's routine drawn by who they are, each passer-by's by
// the hour, out as their routine has them -- to work in the morning, to a cafe at lunch, home at night -- to open shops of a
// category alone; a shop's staff at their shop from before it opens to after it shuts, let in at its door then; as many out at
// each hour as their routines have; and each one's day kept over a save.

#include "DreamCityAgents.h"
#include "DreamCityAgentsState.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityCrowdComponent.h"
#include "DreamCityCrowdSim.h"
#include "DreamCityData.h"
#include "DreamCityInteractionSubsystem.h"
#include "DreamCityLife.h"
#include "DreamCityPlaces.h"
#include "DreamCityProject.h"
#include "DreamCityRooms.h"
#include "DreamCitySpotComponent.h"
#include "DreamCityShopsSubsystem.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Interaction/DreamCityDoorFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLifeRoutinesTests
{
	/** A crowd of Data's round a viewer over the middle of the door town, ticked by hand. */
	struct FCrowdWorld
	{
		DreamCityTests::FPhysicsWorld World;
		UDreamCityCrowdComponent* Crowd = nullptr;

		explicit FCrowdWorld(UDreamCityData& Data, const int32 People = 40)
		{
			AActor* Holder = World.Get().SpawnActor<AActor>();
			Crowd = NewObject<UDreamCityCrowdComponent>(Holder);
			Crowd->City = &Data;
			Crowd->bActors = false;
			Crowd->MaxPeople = People;
			Crowd->MinTripDistance = 0.0f;
			FDreamCityViewer Viewer;
			Viewer.Location = FVector(10000.0, 7500.0, 1000.0);
			Viewer.Forward = FVector::UpVector;
			Viewer.HalfFieldOfView = FMath::DegreesToRadians(10.0);
			Crowd->SetViewers({ Viewer });
			Holder->SetRootComponent(Crowd);
			Crowd->RegisterComponent();
		}

		void Run(const double Seconds) const
		{
			for (double Done = 0.0; Done < Seconds; Done += 0.1)
			{
				Crowd->TickComponent(0.1f, LEVELTICK_All, nullptr);
			}
		}

		/** How many of them go somewhere, and how many there are. */
		int32 Going(int32& OutPeople) const
		{
			int32 Count = 0;
			OutPeople = Crowd->GetSim() ? Crowd->GetSim()->GetPeople().Num() : 0;
			if (Crowd->GetSim())
			{
				Crowd->GetSim()->GetPeople().ForEach([&Count](const int32, const FDreamCityPerson& Person) { Count += Person.GoalEdge != INDEX_NONE ? 1 : 0; });
			}
			return Count;
		}
	};

	/** A life of one routine everyone keeps, out all day to Goal, or a shop's staff. */
	FDreamCityLife OneRoutine(const FName Goal, const bool bStaff = false)
	{
		FDreamCityLife Life;
		FDreamCityRoutine& Routine = Life.Routines.AddDefaulted_GetRef();
		Routine.Name = bStaff ? FName(TEXT("Staff")) : FName(TEXT("Luncher"));
		Routine.Share = 1.0f;
		Routine.bStaff = bStaff;
		if (!bStaff)
		{
			FDreamCityRoutineStep& Step = Routine.Day.AddDefaulted_GetRef();
			Step.Activity = EDreamCityActivity::Lunch;
			Step.From = 0.0f;
			Step.To = 24.0f;
			Step.Goals.Add(Goal);
		}
		return Life;
	}
}

namespace DreamCityLifeRoutinesTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeRoutineDrawTest, "DreamCity.Life.Routines.ARoutineIsDrawnByItsSharesAndSaysWhatItsPeopleDoAtEachHour",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeRoutineDrawTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Life;
	const FDreamCityLife& Library = LibraryDefault();
	const auto Named = [&Library](const int32 Index) { return Library.Routines.IsValidIndex(Index) ? Library.Routines[Index].Name : NAME_None; };

	// Drawn by their shares, the library's coming to the whole; visitors none of those living here.
	TMap<FName, int32> Drawn;
	constexpr int32 Count = 20000;
	for (int32 Index = 0; Index < Count; ++Index)
	{
		++Drawn.FindOrAdd(Named(RoutineOf(Library, NAME_None, (Index + 0.5f) / Count)));
	}
	TestEqual(TEXT("workers 45%"), Drawn.FindRef(TEXT("Worker")) / float(Count), 0.45f, 0.01f);
	TestEqual(TEXT("idlers 20%"), Drawn.FindRef(TEXT("Idler")) / float(Count), 0.20f, 0.01f);
	TestEqual(TEXT("no visitor lives here"), Drawn.FindRef(Visitor), 0);

	// A district's own shares over the city's.
	FDreamCityLife Shared = Library;
	FDreamCityLifeDistrict& Old = Shared.Districts.AddDefaulted_GetRef();
	Old.District = TEXT("Old");
	Old.Shares.Add({ TEXT("Worker"), 0.0f });
	TestFalse(TEXT("a district with no workers draws none"), Named(RoutineOf(Shared, TEXT("Old"), 0.1f)) == TEXT("Worker"));
	TestTrue(TEXT("the city's others do"), Named(RoutineOf(Shared, NAME_None, 0.1f)) == TEXT("Worker"));

	// What a worker does: commutes at eight, works at ten, lunches at noon -- out -- home at two in the morning; and some of them
	// out for the night, as their share has it.
	const FDreamCityRoutine* Worker = Library.Routines.FindByPredicate([](const FDreamCityRoutine& Each) { return Each.Name == TEXT("Worker"); });
	if (!TestNotNull(TEXT("the library's worker"), Worker))
	{
		return false;
	}
	const auto Doing = [Worker](const double Hour, const float Random) { const FDreamCityRoutineStep* Step = ActivityAt(*Worker, Hour, Random); return Step ? Step->Activity : EDreamCityActivity::Home; };
	TestEqual(TEXT("commuting at eight"), Doing(8.0, 0.5f), EDreamCityActivity::Commute);
	TestEqual(TEXT("at work at ten"), Doing(10.0, 0.5f), EDreamCityActivity::Work);
	TestEqual(TEXT("at lunch at noon"), Doing(12.5, 0.5f), EDreamCityActivity::Lunch);
	TestEqual(TEXT("home at two in the morning"), Doing(2.0, 0.5f), EDreamCityActivity::Home);
	TestEqual(TEXT("one of the night's share out at nine in the evening"), Doing(21.0, 0.05f), EDreamCityActivity::Night);
	TestEqual(TEXT("the rest home"), Doing(21.0, 0.5f), EDreamCityActivity::Home);
	TestEqual(TEXT("as likely out at nine as the night's share"), OutAt(*Worker, 21.0), 0.15f, 1e-4f);
	TestTrue(TEXT("never out at work"), !IsOut(EDreamCityActivity::Work) && !IsOut(EDreamCityActivity::Home) && IsOut(EDreamCityActivity::Commute));

	// A passer-by at two in the morning is a nightowl or a visitor more than a worker; at eight, a worker going to work.
	TMap<FName, int32> Late;
	TMap<FName, int32> Morning;
	for (int32 Index = 0; Index < 2000; ++Index)
	{
		++Late.FindOrAdd(Named(PasserByOf(Library, NAME_None, 2.0, (Index + 0.5f) / 2000.0f)));
		++Morning.FindOrAdd(Named(PasserByOf(Library, NAME_None, 8.0, (Index + 0.5f) / 2000.0f)));
	}
	TestTrue(TEXT("nightowls out at two, no worker"), Late.FindRef(TEXT("Nightowl")) > 500 && Late.FindRef(TEXT("Worker")) == 0);
	TestTrue(TEXT("workers most of those out at eight"), Morning.FindRef(TEXT("Worker")) > 1000);

	// More out as they go to work and come home than in the small hours.
	TestTrue(TEXT("more out at eight than at three"), StreetShare(Library, NAME_None, 8.0) > 4.0f * StreetShare(Library, NAME_None, 3.0));
	TestTrue(TEXT("the day's mean between"), StreetShareMean(Library, NAME_None) > StreetShare(Library, NAME_None, 3.0)
		&& StreetShareMean(Library, NAME_None) < StreetShare(Library, NAME_None, 8.0));

	// A shop's staff: at their shop from 45 minutes before it opens to 20 after it shuts.
	const FDreamCityRoutine* Staff = Library.Routines.FindByPredicate([](const FDreamCityRoutine& Each) { return Each.bStaff; });
	const uint32 Hours = HoursCode({ { 10.0f, 21.0f } });
	TestTrue(TEXT("the library has staff"), Staff != nullptr);
	if (Staff)
	{
		TestTrue(TEXT("on shift at a quarter past nine"), IsOnShiftAt(*Staff, Hours, 9.3));
		TestFalse(TEXT("not at nine"), IsOnShiftAt(*Staff, Hours, 9.0));
		TestTrue(TEXT("on shift at a quarter past nine in the evening"), IsOnShiftAt(*Staff, Hours, 21.25));
		TestFalse(TEXT("gone at half past"), IsOnShiftAt(*Staff, Hours, 21.5));
		TestFalse(TEXT("no worker is staff"), IsOnShiftAt(*Worker, Hours, 12.0));
	}

	// The parking of homes full at night, emptier by day.
	TestTrue(TEXT("homes' parking fuller at night than at noon"), ParkedShare(Library, TEXT("Home"), 2.0) > 0.8f && ParkedShare(Library, TEXT("Home"), 12.0) < 0.5f);
	TestEqual(TEXT("a use none says, half"), ParkedShare(Library, TEXT("Nowhere"), 12.0), 0.5f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeRoutineCrowdTest, "DreamCity.Life.Routines.PeopleGoToOpenShopsAndAShopsStaffGoesInAtItsDoor",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeRoutineCrowdTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityLifeRoutinesTests;
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	Files.Texts[TEXT("Lib/grammars/Box.dcg")] = DreamCityTests::Doors::Grammar;
	Files.Texts[TEXT("Lib/kits/Box.dck")] = DreamCityTests::Doors::Kit;
	FString& Town = Files.Texts[TEXT("Cities/Small.dct")];
	Town = Town.Replace(TEXT("        Grammar = Box;"), TEXT("        Grammar = Box;\n        Shops = { Cafe: 1 };"));
	const FDreamCityCompiledCity Compiled = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(Files));
	if (!TestFalse(TEXT("the town compiles"), Compiled.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(Compiled);
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(Compiled, Built, *Data, [](const FString&) { return true; });
	if (!TestFalse(TEXT("its cafes"), Data->Shops.IsEmpty()))
	{
		return false;
	}

	// Out to a cafe at every hour: at noon they go, at three in the morning -- every cafe shut -- none does.
	Data->Life = OneRoutine(TEXT("Cafe"));
	int32 Noon = 0;
	int32 Night = 0;
	int32 People = 0;
	{
		FCrowdWorld Streets(*Data);
		UDreamCityAgentsSubsystem::Get(&Streets.World.Get())->SetHourOfDay(12.0f);
		Streets.Run(0.5);
		Noon = Streets.Going(People);
		TestTrue(FString::Printf(TEXT("at noon to the cafes, open: %d of %d"), Noon, People), People > 10 && Noon > People / 2);
		TestEqual(TEXT("each of them their routine"), Streets.Crowd->GetRoutine(0), FName(TEXT("Luncher")));
	}
	{
		FCrowdWorld Streets(*Data);
		UDreamCityAgentsSubsystem::Get(&Streets.World.Get())->SetHourOfDay(3.0f);
		Streets.Run(0.5);
		Night = Streets.Going(People);
		TestEqual(TEXT("at three, every cafe shut: none sent to one"), Night, 0);
	}

	// A shop's staff: on shift before their shop opens, let in at its door then, as nobody else is.
	Data->Life = OneRoutine(NAME_None, /*bStaff*/ true);
	FCrowdWorld Streets(*Data);
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(&Streets.World.Get());
	UDreamCityShopsSubsystem* Shops = UDreamCityShopsSubsystem::Get(&Streets.World.Get());
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(&Streets.World.Get());
	if (!TestTrue(TEXT("a game world's agents, shops and interaction"), Agents && Shops && Interaction))
	{
		return false;
	}
	Agents->SetHourOfDay(12.0f);
	Streets.Run(0.5);
	int32 Number = INDEX_NONE;
	const FDreamCityShop* Theirs = nullptr;
	Streets.Crowd->GetSim()->GetPeople().ForEach([&](const int32, const FDreamCityPerson& Person)
	{
		for (const FDreamCityShop& Shop : Data->Shops)
		{
			if (Number == INDEX_NONE && Streets.Crowd->IsOnShift(int32(Person.Number), Shop.Shop, 12.0))
			{
				Number = int32(Person.Number);
				Theirs = &Shop;
			}
		}
	});
	if (!TestTrue(TEXT("someone of the crowd on shift at their shop at noon"), Number != INDEX_NONE && Theirs != nullptr))
	{
		return false;
	}
	TestEqual(TEXT("their routine a shop's staff"), Streets.Crowd->GetRoutine(Number), FName(TEXT("Staff")));
	const float Opens = DreamCity::Life::SpansOf(Theirs->Hours)[0].X;
	const double Before = Opens - 0.5;
	TestTrue(TEXT("on shift half an hour before it opens"), Shops->IsOnShift(*Data, Theirs->Shop, FDreamCitySpotUser::OfPerson(Streets.Crowd, Number), Before));
	TestFalse(TEXT("not three hours before"), Shops->IsOnShift(*Data, Theirs->Shop, FDreamCitySpotUser::OfPerson(Streets.Crowd, Number), Opens - 3.0));
	TestFalse(TEXT("a player is no staff"), Shops->IsOnShift(*Data, Theirs->Shop, FDreamCitySpotUser::OfPlayer(0), Before));
	const int32 Door = Theirs->Doors.IsEmpty() ? INDEX_NONE : Interaction->DoorItemOf(*Data, Theirs->Doors[0]);
	if (TestTrue(TEXT("its door"), Door != INDEX_NONE))
	{
		Agents->SetHourOfDay(static_cast<float>(Before));
		TestEqual(TEXT("before it opens, its staff let in from outside"), Interaction->IsDoorLocked(*Data, Door, FDreamCitySpotUser::OfPerson(Streets.Crowd, Number)),
			EDreamCityDoorAccess::Open);
		TestEqual(TEXT("a player kept out"), Interaction->IsDoorLocked(*Data, Door, FDreamCitySpotUser::OfPlayer(0)), EDreamCityDoorAccess::Locked);
	}

	// Each one's day over a save: the routine each keeps the same taken back.
	TMap<int32, FName> Before_;
	Streets.Crowd->GetSim()->GetPeople().ForEach([&](const int32, const FDreamCityPerson& Person) { Before_.Add(int32(Person.Number), Streets.Crowd->GetRoutine(int32(Person.Number))); });
	const FDreamCityAgentsState Kept = Agents->CaptureState();
	Agents->RestoreState(Kept);
	Streets.Run(0.2);
	int32 Same = 0;
	int32 Asked = 0;
	for (const TPair<int32, FName>& Each : Before_)
	{
		++Asked;
		Same += Streets.Crowd->GetRoutine(Each.Key) == Each.Value ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("their days taken back as they were (%d of %d)"), Same, Asked), Asked > 0 && Same == Asked);
	return true;
}
}

namespace DreamCityLifeRoutinesTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeStaffCounterTest, "DreamCity.Life.Routines.AShopsStaffStandsBehindItsCounterWhileItsRoomIsDrawn",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeStaffCounterTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityLifeRoutinesTests;
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	Files.Texts[TEXT("Lib/grammars/Box.dcg")] = DreamCityTests::Doors::Grammar;
	Files.Texts[TEXT("Lib/kits/Box.dck")] = DreamCityTests::Doors::Kit;
	FString& Town = Files.Texts[TEXT("Cities/Small.dct")];
	Town = Town.Replace(TEXT("        Grammar = Box;"), TEXT("        Grammar = Box;\n        Shops = { Cafe: 1 };"));
	const FDreamCityCompiledCity Compiled = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(Files));
	if (!TestFalse(TEXT("the town compiles"), Compiled.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(Compiled);
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(Compiled, Built, *Data, [](const FString&) { return true; });
	if (!TestFalse(TEXT("its cafes"), Data->Shops.IsEmpty()))
	{
		return false;
	}
	// A cafe's room drawn: behind its counter a place for its staff, tagged as its shop's -- here, by its door's way out.
	const FDreamCityShop& Shop = Data->Shops[0];
	const FDreamCityConnection& Door = Data->Connections[Shop.Doors[0]];
	const FDreamCityPoint* Way = Data->Points.FindByPredicate([&Door](const FDreamCityPoint& Each) { return Each.Id == Door.Source; });
	if (!TestNotNull(TEXT("its door's point"), Way))
	{
		return false;
	}
	FCrowdWorld Streets(*Data);
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(&Streets.World.Get());
	Agents->SetHourOfDay(12.0f);
	AActor* Room = Streets.World.Get().SpawnActor<AActor>();
	UDreamCitySpotComponent* Counter = NewObject<UDreamCitySpotComponent>(Room, TEXT("Counter"));
	FDreamCitySpotPoint& Behind = Counter->Points.AddDefaulted_GetRef();
	Behind.Kind = TEXT("stand");
	Behind.Tags = { TEXT("staff"), DreamCity::Rooms::PointTagOf(Shop.Shop) };
	Room->SetRootComponent(Counter);
	Counter->SetWorldLocation(Way->Location + Way->Forward * 150.0);
	Counter->RegisterComponent();
	Streets.Run(4.0);
	const TArray<int32> AtNoon = Streets.Crowd->GetStaffAtCounters();
	TestEqual(TEXT("at noon, someone of its staff behind its counter"), AtNoon.Num(), 1);
	if (AtNoon.Num() == 1)
	{
		TestEqual(TEXT("a shop's staff"), Streets.Crowd->GetRoutine(AtNoon[0]), FName(TEXT("Staff")));
		TestTrue(TEXT("at work at this shop"), Streets.Crowd->IsOnShift(AtNoon[0], Shop.Shop, 12.0));
	}
	Streets.Run(2.0);
	TestEqual(TEXT("no more of them than its places"), Streets.Crowd->GetStaffAtCounters().Num(), 1);

	// Its shift over: gone home.
	Agents->SetHourOfDay(23.5f);
	Streets.Run(4.0);
	TestEqual(TEXT("at half past eleven at night, nobody behind its counter"), Streets.Crowd->GetStaffAtCounters().Num(), 0);

	// Back at work, and the room let go: nobody there.
	Agents->SetHourOfDay(12.0f);
	Streets.Run(4.0);
	TestEqual(TEXT("at noon again, someone"), Streets.Crowd->GetStaffAtCounters().Num(), 1);
	Counter->DestroyComponent();
	Streets.Run(4.0);
	TestEqual(TEXT("the room let go, nobody"), Streets.Crowd->GetStaffAtCounters().Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeStaffRoomDoorTest, "DreamCity.Life.Routines.AShopsStaffGoInByTheDoorIntoItsRoomNotOneBehindIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeStaffRoomDoorTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityLifeRoutinesTests;
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	Files.Texts[TEXT("Lib/grammars/Box.dcg")] = DreamCityTests::Doors::Grammar;
	Files.Texts[TEXT("Lib/kits/Box.dck")] = DreamCityTests::Doors::Kit;
	FString& Town = Files.Texts[TEXT("Cities/Small.dct")];
	Town = Town.Replace(TEXT("        Grammar = Box;"), TEXT("        Grammar = Box;\n        Shops = { Cafe: 1 };"));
	const FDreamCityCompiledCity Compiled = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(Files));
	if (!TestFalse(TEXT("the town compiles"), Compiled.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(Compiled);
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(Compiled, Built, *Data, [](const FString&) { return true; });
	if (!TestFalse(TEXT("its cafes"), Data->Shops.IsEmpty()))
	{
		return false;
	}
	Data->Life = OneRoutine(NAME_None, /*bStaff*/ true);
	const FDreamCityAgentGraphs Graphs = DreamCity::Agents::GraphsOf(*Data);
	const TArray<FDreamCityPlace>& Places = Graphs.Places->GetPlaces();
	// Where on the walkways the way in by a connection is reached.
	const auto WayIn = [&](const int32 Connection)
	{
		for (const FDreamCityPlace& Place : Places)
		{
			if (Data->Points.IsValidIndex(Place.Point) && Data->Points[Place.Point].Id == Data->Connections[Connection].Source)
			{
				return TPair<int32, double>(Place.WalkEdge, Place.WalkDistance);
			}
		}
		return TPair<int32, double>(INDEX_NONE, 0.0);
	};
	// The staff on their way in at noon: how many to a way in that opens into their shop's room, and how many by another of
	// its lot's.
	const auto Count = [&](int32& OutInto, int32& OutOther)
	{
		OutInto = 0;
		OutOther = 0;
		FCrowdWorld Streets(*Data, 80);
		UDreamCityAgentsSubsystem::Get(&Streets.World.Get())->SetHourOfDay(12.0f);
		Streets.Run(0.5);
		Streets.Crowd->GetSim()->GetPeople().ForEach([&](const int32, const FDreamCityPerson& Person)
		{
			if (Person.GoalEdge == INDEX_NONE)
			{
				return;
			}
			for (const FDreamCityShop& Shop : Data->Shops)
			{
				if (!Streets.Crowd->IsOnShift(int32(Person.Number), Shop.Shop, 12.0))
				{
					continue;
				}
				const TPair<int32, double> Into = WayIn(Shop.Doors[0]);
				const bool bInto = Person.GoalEdge == Into.Key && FMath::IsNearlyEqual(Person.GoalDistance, Into.Value, 1.0);
				OutInto += bInto ? 1 : 0;
				OutOther += bInto ? 0 : 1;
			}
		});
	};
	int32 Into = 0;
	int32 Other = 0;
	Count(Into, Other);
	AddInfo(FString::Printf(TEXT("every way into its lot into its room: %d to its shop's door, %d by another"), Into, Other));
	TestTrue(TEXT("each way into its lot opening into its room, its staff go in by any of them"), Data->Rooms.Num() > 0 && Into + Other > 0 && Other > 0);

	// Each room opening onto its shop's door alone: its lot's other ways in behind it, into the empty building.
	for (FDreamCityRoom& Room : Data->Rooms)
	{
		if (const FDreamCityShop* Shop = Data->Shops.FindByPredicate([&Room](const FDreamCityShop& Each) { return Each.Shop == Room.Shop; }))
		{
			Room.Doors = { Shop->Doors[0] };
		}
	}
	Count(Into, Other);
	AddInfo(FString::Printf(TEXT("its shop's door alone into its room: %d to it, %d by another"), Into, Other));
	TestTrue(TEXT("its staff go in only by the door into its room"), Into > 0 && Other == 0);
	return true;
}
}

#endif
