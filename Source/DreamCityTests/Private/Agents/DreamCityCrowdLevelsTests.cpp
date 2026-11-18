// Copyright DreamMoon. All Rights Reserved.

// How busy a city's sidewalks are, one to the next (FDreamCityCrowdLevels, DreamCity::CrowdLevels): a main street busier than
// a side street, more doors onto a street busier still, a station's way up and a crossing busier near them, and a shopping
// street emptying as its shops shut -- as the city says (Crowd = crowd(...)), and as its places share a crowd out.

#include "DreamCityAgents.h"
#include "DreamCityCrowdLevels.h"
#include "DreamCityData.h"
#include "DreamCityDctCodes.h"
#include "DreamCityDctCompiler.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityPlaces.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityCrowdLevelsTests
{
	using namespace DreamCity::CrowdLevels;

	/** Far from any station or crossing. */
	constexpr double Far = 1.0e7;

	/** The small town baked, its district's lots shops where Shops says; the length of its sidewalks to their share of a crowd at
	 *  Hour, summed. */
	double Busy(FAutomationTestBase& Test, const bool bShops, const double Hour)
	{
		// Its fronts each with a door, met to the street.
		DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
		Files.Texts[TEXT("Lib/grammars/Box.dcg")] = TEXT(R"DCG(grammar Box(Kit = "@dreamcity/kits/Box")
{
    Lot   -> extrude(lot.height) Mass
    Mass  -> comp(Faces) { Front: Front  Side: Wall  Back: Wall  Top: Roof }
    Front -> Wall Way
    Wall  -> mesh(Kit.Panel, Fit = Stretch)
    Way   -> point("door")
    Roof  -> poly(Material = "/Game/M_Roof")
}
)DCG");
		if (bShops)
		{
			FString& City = Files.Texts[TEXT("Cities/Small.dct")];
			City = City.Replace(TEXT("        Grammar = Box;"), TEXT("        Grammar = Box;\n        Shops = Cafe;"));
		}
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(Files));
		if (City.HasErrors())
		{
			Test.AddError(TEXT("the town compiles"));
			return 0.0;
		}
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
		const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>());
		DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
		const FDreamCityAgentGraphs Graphs = DreamCity::Agents::GraphsOf(*Data);
		if (!Graphs.IsValid())
		{
			Test.AddError(TEXT("the town has its graphs"));
			return 0.0;
		}
		const FDreamCityDensity Density = Graphs.Places->Density({}, Hour, false, {}, {}, FDreamCityId());
		double Sum = 0.0;
		const TArray<FDreamCityWalkEdge>& Edges = Graphs.Walks->GetEdges();
		for (int32 Edge = 0; Edge < Edges.Num(); ++Edge)
		{
			if (Edges[Edge].Kind == EDreamCityWalkwayKind::Sidewalk)
			{
				Sum += Edges[Edge].Length * (Density.Scale.IsValidIndex(Edge) ? Density.Scale[Edge] : 1.0);
			}
		}
		return Sum;
	}
}

using namespace DreamCityCrowdLevelsTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCrowdLevelsClassTest, "DreamCity.Crowd.Density.AStreetOfAHigherClassIsBusier",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCrowdLevelsClassTest::RunTest(const FString& Parameters)
{
	const FDreamCityCrowdLevels Levels;
	TestEqual(TEXT("a side street of two lanes, nothing near, 1"), Base(Levels, 2, 0.0, 0.0, Far, Far), 1.0);
	TestTrue(TEXT("busier with every lane up to four"), Base(Levels, 3, 0.0, 0.0, Far, Far) > Base(Levels, 2, 0.0, 0.0, Far, Far)
		&& Base(Levels, 4, 0.0, 0.0, Far, Far) > Base(Levels, 3, 0.0, 0.0, Far, Far));
	TestEqual(TEXT("a main street twice as busy"), Base(Levels, 4, 0.0, 0.0, Far, Far), 2.0);
	TestEqual(TEXT("and no busier for more lanes"), Base(Levels, 6, 0.0, 0.0, Far, Far), 2.0);
	TestEqual(TEXT("a lane or none, as two"), Base(Levels, 1, 0.0, 0.0, Far, Far), 1.0);

	// As the city says.
	const FDreamCityDctResult Said = DreamCity::Dct::Compile(TEXT("city A {\n  Crowd = crowd(Main = 3, Night = 0.5);\n}"));
	FDreamCityCrowdLevels Expected;
	Expected.Main = 3.0f;
	Expected.Night = 0.5f;
	TestTrue(TEXT("what it says, the rest as it was"), Said.City.Crowd == Expected);
	const auto Errors = [](const TCHAR* Source, const TCHAR* Code)
	{
		return DreamCity::Dct::Compile(Source).Diagnostics.FilterByPredicate([Code](const FDreamCityDiagnostic& Each) { return Each.Code == Code; }).Num();
	};
	TestEqual(TEXT("no more of a crowd to go than all of it"), Errors(TEXT("city A {\n  Crowd = crowd(Night = 2);\n}"), DreamCity::DctCodes::WrongArgument), 1);
	TestEqual(TEXT("nothing less than none"), Errors(TEXT("city A {\n  Crowd = crowd(Main = -1);\n}"), DreamCity::DctCodes::WrongArgument), 1);
	TestEqual(TEXT("nothing else"), Errors(TEXT("city A {\n  Crowd = crowd(Rush = 1);\n}"), DreamCity::DctCodes::UnknownArgument), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCrowdLevelsDoorsTest, "DreamCity.Crowd.Density.MoreShopDoorsMakeAStreetBusier",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCrowdLevelsDoorsTest::RunTest(const FString& Parameters)
{
	const FDreamCityCrowdLevels Levels;
	TestTrue(TEXT("busier with every shop's door"), Base(Levels, 2, 10.0, 0.0, Far, Far) > Base(Levels, 2, 5.0, 0.0, Far, Far)
		&& Base(Levels, 2, 5.0, 0.0, Far, Far) > Base(Levels, 2, 0.0, 0.0, Far, Far));
	TestTrue(TEXT("a shop's door busier than a home's"), Base(Levels, 2, 5.0, 0.0, Far, Far) > Base(Levels, 2, 0.0, 5.0, Far, Far)
		&& Base(Levels, 2, 0.0, 5.0, Far, Far) > 1.0);

	// The town with shops on its streets, shared out busier than the town without.
	const double Shops = Busy(*this, true, 12.0);
	const double Homes = Busy(*this, false, 12.0);
	TestTrue(FString::Printf(TEXT("the town of shops busier (%.0f, %.0f)"), Shops, Homes), Shops > Homes && Homes > 0.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCrowdLevelsNightTest, "DreamCity.Crowd.Density.AtNightAShoppingStreetEmptiesAsItsShopsClose",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCrowdLevelsNightTest::RunTest(const FString& Parameters)
{
	const FDreamCityCrowdLevels Levels;
	TestEqual(TEXT("the shops open by day"), ShopsOpen(12.0), 1.0);
	TestTrue(TEXT("few at midnight"), ShopsOpen(0.0) < 0.1);
	TestEqual(TEXT("a shopping street all its crowd by day"), AtHour(Levels, 6, 12.0), 1.0, 1e-9);
	TestTrue(TEXT("less than half at midnight"), AtHour(Levels, 6, 0.0) < 0.5 && AtHour(Levels, 6, 0.0) >= 1.0 - Levels.Night);
	TestEqual(TEXT("a street of no shops as it was"), AtHour(Levels, 0, 0.0), 1.0);

	// The town of shops at midnight emptier than at noon; the town without as it was.
	TestTrue(TEXT("the town of shops emptier at midnight"), Busy(*this, true, 0.0) < Busy(*this, true, 12.0));
	TestEqual(TEXT("the town without as busy"), Busy(*this, false, 0.0), Busy(*this, false, 12.0), 1e-6);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCrowdLevelsStationTest, "DreamCity.Crowd.Density.NearAStationItIsBusier",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCrowdLevelsStationTest::RunTest(const FString& Parameters)
{
	const FDreamCityCrowdLevels Levels;
	TestEqual(TEXT("at a station's way up, its factor more"), Base(Levels, 2, 0.0, 0.0, 0.0, Far), 1.0 + Levels.Station, 1e-6);
	TestTrue(TEXT("less farther off"), Base(Levels, 2, 0.0, 0.0, StationReach * 0.5, Far) < Base(Levels, 2, 0.0, 0.0, 0.0, Far)
		&& Base(Levels, 2, 0.0, 0.0, StationReach * 0.5, Far) > 1.0);
	TestEqual(TEXT("none past its reach"), Base(Levels, 2, 0.0, 0.0, StationReach, Far), 1.0);
	TestEqual(TEXT("and a crossing, a little"), Base(Levels, 2, 0.0, 0.0, Far, 0.0), 1.0 + Levels.Crossing, 1e-6);
	TestEqual(TEXT("none past its"), Base(Levels, 2, 0.0, 0.0, Far, CrossingReach), 1.0);
	return true;
}

#endif
