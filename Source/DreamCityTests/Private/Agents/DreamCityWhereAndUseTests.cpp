// Copyright DreamMoon. All Rights Reserved.

// What a behaviour asks of where an agent is and of the places it goes to: the district and the use of the lots along the
// way it is on (District, LotUse); a place someone holds for themselves while their state is active (Person.Use); and where
// someone gets on a line and off it (Person.Board).

#include "DreamCityAgentNodes.h"
#include "DreamCityAgents.h"
#include "DreamCityCity.h"
#include "DreamCityCrowdComponent.h"
#include "DreamCityData.h"
#include "DreamCityKit.h"
#include "DreamCityLayout.h"
#include "DreamCityPersonBehaviour.h"
#include "DreamCityPlaces.h"
#include "DreamCityProject.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityRandom.h"
#include "DreamCityTrafficComponent.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityLifeFixture.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "StateTree.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityWhereAndUseTests
{
	/** A square of streets, its lots shops, a bus round it with a stop on each side. */
	const TCHAR* const Town = TEXT(R"DCT(city Where(Seed = 12)
{
    Boundary = rect(Size = (330m, 330m), Center = (100m, 100m));
    network {
        South = line((-70m, 0m), (270m, 0m), Class = Avenue);
        North = line((-70m, 200m), (270m, 200m), Class = Avenue);
        West = line((0m, -70m), (0m, 270m), Class = Avenue);
        East = line((200m, -70m), (200m, 270m), Class = Avenue);
        class Avenue { Width = 14m; Sidewalk = 4m; Lanes = (1, 1); Crossing = 3m; }
        transit {
            bus Loop {
                stop Westside = (8m, 100m);
                stop Southside = (100m, 8m);
                stop Eastside = (192m, 100m);
                stop Northside = (100m, 192m);
            }
        }
    }
    district Market {
        Fill = none;
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
        Use = Shop;
    }
}
)DCT");

	/** The town, its avenues dressed by the library's street profile -- its benches seats -- and its stops by its bus stop,
	 *  where bLibrary. */
	UDreamCityData* Bake(FAutomationTestBase& Test, const bool bLibrary = false)
	{
		DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
		FString Text = Town;
		if (bLibrary)
		{
			const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("DreamCity"));
			for (const TCHAR* Library : { TEXT("grammars/Streets.dcg"), TEXT("kits/Street.dck") })
			{
				FString Read;
				Test.TestTrue(FString::Printf(TEXT("the library's %s"), Library), Plugin.IsValid() && FFileHelper::LoadFileToString(Read, *FPaths::Combine(Plugin->GetBaseDir(), TEXT("Library"), Library)));
				Files.Texts.Add(FString(TEXT("Lib/")) + Library, Read);
			}
			Text = FString(TEXT("import \"@dreamcity/grammars/Streets.dcg\";\n")) + Text
				.Replace(TEXT("Crossing = 3m; }"), TEXT("Crossing = 3m; Profile = Street; }"))
				.Replace(TEXT("bus Loop {"), TEXT("bus Loop {\n                Stop = BusStop;\n                Vehicles = 2;"));
		}
		Files.Texts.Add(TEXT("Cities/Where.dct"), Text);
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Where.dct"), DreamCityTests::SmallSources(Files));
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
		UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient);
		DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
		return Data;
	}
}

namespace DreamCityWhereAndUseTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWhereIsTest, "DreamCity.Agents.Behaviour.WhereAnAgentIs",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityWhereIsTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(Bake(*this));
	const FDreamCityId Market = DreamCity::DistrictId(DreamCity::CityId(Data->City), TEXT("Market"));
	// Someone on the inner sidewalk of the south avenue, and a car in its lane: both by the market's shops.
	const FDreamCityWhere Walking = DreamCity::Agents::WhereIs(*Data, EDreamCityAgentKind::Person, FVector(10000.0, 1000.0, 15.0));
	TestTrue(TEXT("someone on a walkway"), Walking.Way != INDEX_NONE);
	TestEqual(TEXT("by the shops"), Walking.Use, FName(TEXT("Shop")));
	TestEqual(TEXT("in the market"), Walking.District, Market);
	const FDreamCityWhere Driving = DreamCity::Agents::WhereIs(*Data, EDreamCityAgentKind::Vehicle, FVector(10000.0, 200.0, 0.0));
	TestTrue(TEXT("a car in a lane"), Driving.Way != INDEX_NONE);
	TestEqual(TEXT("by the shops too"), Driving.Use, FName(TEXT("Shop")));
	TestEqual(TEXT("in the market too"), Driving.District, Market);
	// Far from every way, nowhere; a train on no such way.
	const FDreamCityWhere Lost = DreamCity::Agents::WhereIs(*Data, EDreamCityAgentKind::Person, FVector(10000.0, 10000.0, 15.0) + FVector(0.0, 0.0, 50000.0));
	TestTrue(TEXT("nowhere far from every way"), Lost.Way == INDEX_NONE && Lost.Use.IsNone() && !Lost.District.IsValid());
	TestTrue(TEXT("a train on no such way"), DreamCity::Agents::WhereIs(*Data, EDreamCityAgentKind::Train, FVector(10000.0, 1000.0, 15.0)).Way == INDEX_NONE);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityUseAndBoardTest, "DreamCity.Agents.Behaviour.HoldingAPlaceAndGettingOnALine",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityUseAndBoardTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(Bake(*this, /*bLibrary*/ true));
	if (!TestEqual(TEXT("the bus line"), Data->Traffic.Lines.Num(), 1))
	{
		return false;
	}
	DreamCityTests::FPhysicsWorld World;
	AActor* Holder = World.Get().SpawnActor<AActor>();
	UDreamCityCrowdComponent* Crowd = NewObject<UDreamCityCrowdComponent>(Holder);
	Crowd->City = Data.Get();
	Crowd->bActors = false;
	FDreamCityViewer Viewer;
	Viewer.Location = FVector(10000.0, 10000.0, 1000.0);
	Viewer.Forward = FVector::UpVector;
	Viewer.HalfFieldOfView = FMath::DegreesToRadians(10.0);
	Crowd->SetViewers({ Viewer });
	Holder->SetRootComponent(Crowd);
	Crowd->RegisterComponent();
	Crowd->TickComponent(0.1f, LEVELTICK_All, nullptr);
	if (!TestNotNull(TEXT("the crowd's places"), Crowd->GetPlaces()))
	{
		return false;
	}

	// Two at the same spot each hold the nearest seat free of the other -- held in the world's interaction; let go, it is the
	// next one's.
	const FVector At = Data->Traffic.Lines[0].Stops[1].Waiting;
	const FDreamCityPlaces& Places = *Crowd->GetPlaces();
	int32 Nearest = INDEX_NONE;
	for (const int32 Seat : Places.WithTag(DreamCity::Interaction::Seat))
	{
		if (Places.GetPlaces()[Seat].WalkEdge != INDEX_NONE && (Nearest == INDEX_NONE || FVector::Dist(Places.GetPlaces()[Seat].Location, At) < FVector::Dist(Places.GetPlaces()[Nearest].Location, At)))
		{
			Nearest = Seat;
		}
	}
	FDreamCityRandom Random(7);
	const int32 First = Crowd->TakePlace(DreamCity::Interaction::Seat, At, Random, 100000.0, 1);
	const int32 Second = Crowd->TakePlace(DreamCity::Interaction::Seat, At, Random, 100000.0, 2);
	TestTrue(TEXT("each a seat"), First != INDEX_NONE && Second != INDEX_NONE);
	TestNotEqual(TEXT("not the same one"), First, Second);
	TestEqual(TEXT("the first the nearest"), First, Nearest);
	TestEqual(TEXT("held by the first"), Crowd->HolderOf(First), 1);
	TestTrue(TEXT("held in the world's interaction"), Crowd->SpotOfPlace(First).IsValid() && Crowd->StillHolds(First, 1) && !Crowd->StillHolds(First, 2));
	TestEqual(TEXT("the same again for the one who holds it"), Crowd->TakePlace(DreamCity::Interaction::Seat, At, Random, 100000.0, 1), First);
	Crowd->FreePlace(First, 2);
	TestEqual(TEXT("let go only by who holds it"), Crowd->HolderOf(First), 1);
	Crowd->FreePlace(First, 1);
	TestEqual(TEXT("let go"), Crowd->HolderOf(First), INDEX_NONE);
	TestEqual(TEXT("the next one's"), Crowd->TakePlace(DreamCity::Interaction::Seat, At, Random, 100000.0, 3), First);

	// A stop, no point someone uses, is everyone's: the nearest for both, held by nobody.
	const int32 StopFirst = Crowd->TakePlace(DreamCity::PointTags::Stop, At, Random, 100000.0, 4);
	const int32 StopSecond = Crowd->TakePlace(DreamCity::PointTags::Stop, At, Random, 100000.0, 5);
	TestTrue(TEXT("the nearest stop"), StopFirst != INDEX_NONE && FVector::Dist(Places.GetPlaces()[StopFirst].Location, At) < 100.0);
	TestEqual(TEXT("the same stop for both"), StopSecond, StopFirst);
	TestEqual(TEXT("held by nobody"), Crowd->HolderOf(StopFirst), INDEX_NONE);

	// Getting on: at the nearest stop of the line, off at the one named; at one drawn where none is; no line of a name, nowhere.
	FDreamCityBoardRule Rule;
	Rule.Agent.Kind = EDreamCityAgentKind::Person;
	Rule.Agent.Location = At;
	Rule.To = TEXT("Northside");
	TestTrue(TEXT("a way on"), Crowd->PlanBoarding(Rule, Random));
	TestTrue(TEXT("by road, the bus line"), Rule.bByRoad && Rule.Along == 0);
	TestEqual(TEXT("on at the nearest stop"), Rule.From, 1);
	TestEqual(TEXT("off at the one named"), Rule.Off, Data->Traffic.Lines[0].Stops.IndexOfByPredicate([](const FDreamCityLineStop& Stop) { return Stop.Name == TEXT("Northside"); }));
	TestTrue(TEXT("walking to where people wait for it"), Rule.Place == StopFirst);
	FDreamCityBoardRule Anywhere;
	Anywhere.Agent = Rule.Agent;
	Anywhere.Line = TEXT("Loop");
	TestTrue(TEXT("the line named"), Crowd->PlanBoarding(Anywhere, Random) && Anywhere.Off != INDEX_NONE && Anywhere.Off != Anywhere.From);
	FDreamCityBoardRule Nowhere;
	Nowhere.Agent = Rule.Agent;
	Nowhere.Line = TEXT("NoSuchLine");
	TestFalse(TEXT("no line of that name"), Crowd->PlanBoarding(Nowhere, Random));
	FDreamCityBoardRule NoStop;
	NoStop.Agent = Rule.Agent;
	NoStop.To = TEXT("NoSuchStop");
	TestFalse(TEXT("no stop of that name"), Crowd->PlanBoarding(NoStop, Random));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWaitSeatedTest, "DreamCity.Agents.Trips.WaitingForABusOnItsShelterSeat",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityWaitSeatedTest::RunTest(const FString& Parameters)
{
	// The crowd's own trips to the stops: those come to wait sit under its shelter, one to a seat, and get on as a bus comes.
	const TStrongObjectPtr<UDreamCityData> Data(Bake(*this, /*bLibrary*/ true));
	if (!TestEqual(TEXT("the bus line"), Data->Traffic.Lines.Num(), 1))
	{
		return false;
	}
	DreamCityTests::FPhysicsWorld World;
	AActor* Holder = World.Get().SpawnActor<AActor>();
	UDreamCityTrafficComponent* Traffic = NewObject<UDreamCityTrafficComponent>(Holder);
	Traffic->City = Data.Get();
	Traffic->bActors = false;
	Traffic->MaxVehicles = 10;
	Traffic->Density = 4.0f;
	Traffic->StopDwell = 15.0f;
	UDreamCityCrowdComponent* Crowd = NewObject<UDreamCityCrowdComponent>(Holder);
	Crowd->City = Data.Get();
	Crowd->bActors = false;
	Crowd->MaxPeople = 60;
	Crowd->MinTripDistance = 0.0f;
	Data->Life = DreamCityTests::Life::Going(DreamCity::PointTags::Stop);
	FDreamCityViewer Viewer;
	Viewer.Location = FVector(10000.0, 10000.0, 1000.0);
	Viewer.Forward = FVector::UpVector;
	Viewer.HalfFieldOfView = FMath::DegreesToRadians(10.0);
	Traffic->SetViewers({ Viewer });
	Crowd->SetViewers({ Viewer });
	Holder->SetRootComponent(Traffic);
	Traffic->RegisterComponent();
	Crowd->RegisterComponent();
	Crowd->TickComponent(0.1f, LEVELTICK_All, nullptr);
	const FDreamCityPlaces& Places = *Crowd->GetPlaces();
	TArray<int32> Shelter;
	for (const int32 Seat : Places.WithTag(DreamCity::Interaction::Seat))
	{
		if (Places.GetPlaces()[Seat].Tags.Contains(TEXT("sheltered")))
		{
			Shelter.Add(Seat);
		}
	}
	TestTrue(FString::Printf(TEXT("the shelters' seats (%d)"), Shelter.Num()), Shelter.Num() >= 4);
	int32 MostSat = 0;
	TSet<int32> Rode;
	for (int32 Frame = 0; Frame < 10 * 240; ++Frame)
	{
		Traffic->TickComponent(0.1f, LEVELTICK_All, nullptr);
		Crowd->TickComponent(0.1f, LEVELTICK_All, nullptr);
		for (const FDreamCityLineVehicle& Running : Traffic->GetLineVehicles())
		{
			for (const FDreamCityPassenger& Rider : Running.Riders)
			{
				Rode.Add(Rider.Id);
			}
		}
		int32 Sat = 0;
		Crowd->GetSim()->GetPeople().ForEach([&](const int32, const FDreamCityPerson& Person)
		{
			if (Person.AtSpot.Stage == EDreamCityAtSpot::There && Person.AtSpot.Pose == 1)
			{
				const int32 Place = Shelter.IndexOfByPredicate([&](const int32 Seat) { return Crowd->HolderOf(Seat) == int32(Person.Number); });
				Sat += Place != INDEX_NONE && FVector::Dist2D(Places.GetPlaces()[Shelter[Place]].Location, Person.AtSpot.Point.GetLocation()) < 1.0 ? 1 : 0;
			}
		});
		MostSat = FMath::Max(MostSat, Sat);
	}
	TestTrue(FString::Printf(TEXT("some wait sat under a shelter (%d at most)"), MostSat), MostSat > 0);
	TestTrue(FString::Printf(TEXT("and get on (%d rode)"), Rode.Num()), Rode.Num() > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCommuterTest, "DreamCity.Agents.Behaviour.TheCommuterRidesInTheMorningAndSitsByDay",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCommuterTest::RunTest(const FString& Parameters)
{
	// The plugin's commuter, with nothing of the crowd's own trips: in the morning they walk to the nearest stop and get on the
	// bus that stands there; by day some take a seat each -- a bench by the road, the shelter's -- nobody sharing one.
	const TStrongObjectPtr<UDreamCityData> Data(Bake(*this, /*bLibrary*/ true));
	UStateTree* Commuter = LoadObject<UStateTree>(nullptr, TEXT("/DreamCity/Behaviours/Examples/ST_Commuter.ST_Commuter"));
	if (!TestNotNull(TEXT("the commuter"), Commuter) || !TestEqual(TEXT("the bus line"), Data->Traffic.Lines.Num(), 1))
	{
		return false;
	}
	const FDreamCityAgentGraphs Graphs = DreamCity::Agents::GraphsOf(*Data);
	const TConstArrayView<int32> Seats = Graphs.Places->WithTag(TEXT("seat"));
	TestTrue(FString::Printf(TEXT("the benches and the shelters seats (%d)"), Seats.Num()), Seats.Num() >= 8);
	for (const float Hour : { 8.0f, 12.0f })
	{
		DreamCityTests::FPhysicsWorld World;
		AActor* Holder = World.Get().SpawnActor<AActor>();
		UDreamCityTrafficComponent* Traffic = NewObject<UDreamCityTrafficComponent>(Holder);
		Traffic->City = Data.Get();
		Traffic->bActors = false;
		Traffic->MaxVehicles = 10;
		Traffic->Density = 4.0f;
		Traffic->StopDwell = 15.0f;
		UDreamCityCrowdComponent* Crowd = NewObject<UDreamCityCrowdComponent>(Holder);
		Crowd->City = Data.Get();
		Crowd->bActors = false;
		Crowd->MaxPeople = 50;
		Data->Life = DreamCityTests::Life::Wandering();
		Crowd->Behaviour.SetStateTree(Commuter);
		FDreamCityViewer Viewer;
		Viewer.Location = FVector(10000.0, 10000.0, 1000.0);
		Viewer.Forward = FVector::UpVector;
		Viewer.HalfFieldOfView = FMath::DegreesToRadians(10.0);
		Traffic->SetViewers({ Viewer });
		Crowd->SetViewers({ Viewer });
		Holder->SetRootComponent(Traffic);
		Traffic->RegisterComponent();
		Crowd->RegisterComponent();
		if (UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(Crowd))
		{
			Agents->SetHourOfDay(Hour);
		}
		TSet<int32> Rode;
		int32 MostHeld = 0;
		int32 Shared = 0;
		for (int32 Frame = 0; Frame < 10 * 240; ++Frame)
		{
			Traffic->TickComponent(0.1f, LEVELTICK_All, nullptr);
			Crowd->TickComponent(0.1f, LEVELTICK_All, nullptr);
			for (const FDreamCityLineVehicle& Running : Traffic->GetLineVehicles())
			{
				for (const FDreamCityPassenger& Rider : Running.Riders)
				{
					Rode.Add(Rider.Id);
				}
			}
			int32 Held = 0;
			TSet<int32> Holders;
			for (const int32 Seat : Seats)
			{
				const int32 Who = Crowd->HolderOf(Seat);
				Held += Who != INDEX_NONE ? 1 : 0;
				Shared += Who != INDEX_NONE && Holders.Contains(Who) ? 1 : 0;
				Holders.Add(Who);
			}
			MostHeld = FMath::Max(MostHeld, Held);
		}
		if (Hour < 10.0f)
		{
			TestTrue(FString::Printf(TEXT("in the morning they ride: %d"), Rode.Num()), Rode.Num() > 0);
			TestEqual(TEXT("and sit nowhere"), MostHeld, 0);
		}
		else
		{
			TestEqual(TEXT("by day nobody rides"), Rode.Num(), 0);
			TestTrue(FString::Printf(TEXT("by day some sit: %d seats held at most"), MostHeld), MostHeld > 0);
			TestEqual(TEXT("each their own seat"), Shared, 0);
		}
	}
	return true;
}
}

#endif
