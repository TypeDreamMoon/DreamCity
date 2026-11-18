// Copyright DreamMoon. All Rights Reserved.

// How many come where and when: density rules make each walkway and lane busier or quieter by what the lots along it are for
// and the hour, and its people and vehicles more or less of each type; a crowd and a traffic are fewer at night.

#include "DreamCityAgents.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityCrowdComponent.h"
#include "DreamCityData.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityLayout.h"
#include "DreamCityPlaces.h"
#include "DreamCityProject.h"
#include "DreamCityTrafficComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityDensityTests
{
	const TCHAR* const DensityTown = TEXT(R"DCT(city Density(Seed = 9)
{
    Boundary = rect(Size = (400m, 300m));

    network {
        West  = line((-100m, -160m), (-100m, 160m), Class = Street);
        East  = line((100m, -160m), (100m, 160m), Class = Street);
        South = line((-210m, -60m), (210m, -60m), Class = Street);
        North = line((-210m, 60m), (210m, 60m), Class = Street);
        class Street { Width = 12m; Sidewalk = 2m; Lanes = (1, 1); Crossing = 3m; }
    }

    district Town {
        Fill = none;
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
        Use  = { Home: 3, Shop: 1, Office: 1 };
    }
}
)DCT");

	UDreamCityData* BakeTown(FAutomationTestBase& Test)
	{
		DreamCityTests::FFileTable Files;
		Files.Texts.Add(TEXT("Cities/Density.dct"), DensityTown);
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Density.dct"), DreamCityTests::SmallSources(Files));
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

	FDreamCityViewer ViewerAt(const FVector& Where)
	{
		FDreamCityViewer Viewer;
		Viewer.Location = Where;
		Viewer.Forward = FVector::ForwardVector;
		Viewer.HalfFieldOfView = FMath::DegreesToRadians(45.0);
		return Viewer;
	}

	/** How many a crowd or a traffic of the town has, filled round a viewer at Hour; Set says the rest. */
	template <typename TComponent>
	int32 CountAt(UDreamCityData& City, const float Hour, TFunctionRef<void(TComponent&)> Set, TFunctionRef<int32(const TComponent&)> Count)
	{
		DreamCityTests::FPhysicsWorld World;
		AActor* Holder = World.Get().SpawnActor<AActor>();
		TComponent* Component = NewObject<TComponent>(Holder);
		Component->City = &City;
		Component->bActors = false;
		Set(*Component);
		Component->SetViewers({ ViewerAt(FVector(0.0, 0.0, 1000.0)) });
		Holder->SetRootComponent(Component);
		Component->RegisterComponent();
		if (UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(Component))
		{
			Agents->SetHourOfDay(Hour);
		}
		for (int32 Frame = 0; Frame < 20; ++Frame)
		{
			Component->TickComponent(0.1f, LEVELTICK_All, nullptr);
		}
		return Count(*Component);
	}
}

using namespace DreamCityDensityTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDensityRulesTest, "DreamCity.Agents.Density.RulesMakeEachWayBusierOrQuieterByWhatItRunsAlongAndTheHour",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDensityRulesTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(BakeTown(*this));
	const FDreamCityAgentGraphs Graphs = DreamCity::Agents::GraphsOf(*City);
	const FDreamCityPlaces& Places = *Graphs.Places;
	TArray<FDreamCityDensityRule> Rules;
	FDreamCityDensityRule& Shops = Rules.AddDefaulted_GetRef();
	Shops.Uses = { TEXT("Shop") };
	Shops.DensityScale = 2.0f;
	FDreamCityDensityRule& Night = Rules.AddDefaulted_GetRef();
	Night.FromHour = 22.0f;
	Night.ToHour = 6.0f;
	Night.DensityScale = 0.5f;
	FDreamCityDensityRule& Homes = Rules.AddDefaulted_GetRef();
	Homes.Uses = { TEXT("Home") };
	Homes.TypeWeights = { 0.0f, 3.0f };
	FDreamCityDensityRule& Elsewhere = Rules.AddDefaulted_GetRef();
	Elsewhere.Districts = { TEXT("Nowhere") };
	Elsewhere.DensityScale = 0.0f;
	const TArray<double> Kinds = { 1.0, 1.0 };
	const TArray<int32> Types = { 0, 1 };
	const FDreamCityId Id = DreamCity::CityId(City->City);

	const FDreamCityDensity Noon = Places.Density(Rules, 12.0, false, Kinds, Types, Id);
	const FDreamCityDensity Midnight = Places.Density(Rules, 23.0, false, Kinds, Types, Id);
	// Each way's own share of a crowd at the hour, the rules over it (DreamCity::CrowdLevels).
	const FDreamCityDensity OwnNoon = Places.Density({}, 12.0, false, Kinds, Types, Id);
	const FDreamCityDensity OwnMidnight = Places.Density({}, 23.0, false, Kinds, Types, Id);
	if (!TestEqual(TEXT("a factor for every walk edge"), Noon.Scale.Num(), Graphs.Walks->GetEdges().Num()))
	{
		return true;
	}
	int32 Wrong = 0;
	int32 ShopWays = 0;
	int32 HomeWays = 0;
	for (int32 Edge = 0; Edge < Noon.Scale.Num(); ++Edge)
	{
		const FName Use = Places.UseAlongWalk(Edge);
		const double Day = Use == TEXT("Shop") ? 2.0 : 1.0;
		Wrong += FMath::IsNearlyEqual(Noon.Scale[Edge], Day * OwnNoon.Scale[Edge], 1e-4f) && FMath::IsNearlyEqual(Midnight.Scale[Edge], Day * 0.5 * OwnMidnight.Scale[Edge], 1e-4f) ? 0 : 1;
		ShopWays += Use == TEXT("Shop") ? 1 : 0;
		if (Use == TEXT("Home"))
		{
			++HomeWays;
			const int32 Set = Noon.Sets[Edge];
			Wrong += Noon.KindSets.IsValidIndex(Set) && Noon.KindSets[Set] == TArray<double>({ 0.0, 3.0 }) ? 0 : 1;
		}
		else
		{
			Wrong += Noon.Sets[Edge] == INDEX_NONE ? 0 : 1;
		}
	}
	TestTrue(FString::Printf(TEXT("ways along shops, %d, and homes, %d"), ShopWays, HomeWays), ShopWays > 0 && HomeWays > 0);
	TestEqual(TEXT("each as busy, and of what types, as the rules that hold there say; a district the city has not, nowhere"), Wrong, 0);
	TestTrue(TEXT("with no rule holding, each sidewalk its own share and the kinds their own"), OwnNoon.Scale.Num() == Noon.Scale.Num()
		&& !OwnNoon.Sets.ContainsByPredicate([](const int32 Set) { return Set != INDEX_NONE; }));
	TestTrue(TEXT("and of the lanes nothing is said"), Places.Density({}, 12.0, true, Kinds, Types, Id).IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDensityNightTest, "DreamCity.Agents.Density.ACrowdAndATrafficAreFewerAtNightAndOfTheTypesTheRulesSay",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDensityNightTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(BakeTown(*this));
	const auto People = [](const UDreamCityCrowdComponent& Crowd) { return Crowd.NumPeople(); };
	const auto Vehicles = [](const UDreamCityTrafficComponent& Traffic) { return Traffic.NumVehicles(); };
	const auto Busy = [](UDreamCityCrowdComponent& Crowd) { Crowd.MaxPeople = 1000; Crowd.Density = 120.0f; };
	const auto Roads = [](UDreamCityTrafficComponent& Traffic) { Traffic.MaxVehicles = 1000; Traffic.Density = 40.0f; };
	const int32 DayPeople = CountAt<UDreamCityCrowdComponent>(*City, 12.0f, Busy, People);
	const int32 NightPeople = CountAt<UDreamCityCrowdComponent>(*City, 23.0f, Busy, People);
	TestTrue(FString::Printf(TEXT("fewer people about at night: %d at noon, %d at eleven"), DayPeople, NightPeople), DayPeople > 20 && NightPeople < DayPeople * 0.6);
	const int32 DayVehicles = CountAt<UDreamCityTrafficComponent>(*City, 12.0f, Roads, Vehicles);
	const int32 NightVehicles = CountAt<UDreamCityTrafficComponent>(*City, 23.0f, Roads, Vehicles);
	TestTrue(FString::Printf(TEXT("fewer vehicles at night: %d at noon, %d at eleven"), DayVehicles, NightVehicles), DayVehicles > 5 && NightVehicles < DayVehicles * 0.6);

	// Two types of person, the first never about where the rule says.
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (!TestTrue(TEXT("the engine's shapes"), Cube && Cylinder))
	{
		return true;
	}
	int32 FirstType = -1;
	CountAt<UDreamCityCrowdComponent>(*City, 12.0f, [&](UDreamCityCrowdComponent& Crowd)
	{
		Busy(Crowd);
		Crowd.People.SetNum(2);
		Crowd.People[0].Mesh = Cube;
		Crowd.People[1].Mesh = Cylinder;
		Crowd.DensityRules.Reset();
		FDreamCityDensityRule& Only = Crowd.DensityRules.AddDefaulted_GetRef();
		Only.TypeWeights = { 0.0f, 1.0f };
	}, [&FirstType](const UDreamCityCrowdComponent& Crowd)
	{
		FirstType = 0;
		Crowd.GetSim()->GetPeople().ForEach([&FirstType](const int32, const FDreamCityPerson& Person) { FirstType += Person.Kind == 0 ? 1 : 0; });
		return Crowd.NumPeople();
	});
	TestEqual(TEXT("a type a rule weighs nothing never comes"), FirstType, 0);
	return true;
}

#endif
