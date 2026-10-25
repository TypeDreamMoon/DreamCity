// Copyright DreamMoon. All Rights Reserved.

// What a behaviour asks of where an agent is: the district and the use of the lots along the way it is on (District,
// LotUse).

#include "DreamCityAgentNodes.h"
#include "DreamCityAgents.h"
#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityLayout.h"
#include "DreamCityPlaces.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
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

	UDreamCityData* Bake(FAutomationTestBase& Test)
	{
		DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
		Files.Texts.Add(TEXT("Cities/Where.dct"), Town);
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

using namespace DreamCityWhereAndUseTests;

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

#endif
