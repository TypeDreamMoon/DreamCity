// Copyright DreamMoon. All Rights Reserved.

// The city on the navigation mesh: it marks its carriageways as roads, dear to walk, and its crossings over them as walked as
// the sidewalks, every one within the city, the roads before the crossings that mark over them; a lane's middle is under a
// road's mark; and with no city it marks nothing.

#include "DreamCityData.h"
#include "DreamCityNavigation.h"
#include "Fixtures/DreamCityAgentFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNavigationAreasTest, "DreamCity.Agents.Navigation.TheCityMarksItsRoadsDearAndItsCrossingsOverThemOnTheNavigationMesh",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityNavigationAreasTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(DreamCityTests::BakeAgentGrid(*this));
	UDreamCityNavigationComponent* Navigation = NewObject<UDreamCityNavigationComponent>(GetTransientPackage());
	TArray<FAreaNavModifier> None;
	Navigation->GatherAreas(None);
	TestEqual(TEXT("with no city, nothing marked"), None.Num(), 0);

	Navigation->City = City.Get();
	TArray<FAreaNavModifier> Areas;
	Navigation->GatherAreas(Areas);
	FBox Streets(ForceInit);
	for (const FDreamCitySurfaceMesh& Surface : City->Surfaces)
	{
		for (const FVector3f& Position : Surface.Positions)
		{
			Streets += FVector(Position);
		}
	}
	Streets = Streets.ExpandBy(FVector(10.0, 10.0, Navigation->Reach + 10.0));
	int32 Roads = 0;
	int32 Crossings = 0;
	int32 Outside = 0;
	int32 RoadAfterCrossing = 0;
	for (const FAreaNavModifier& Area : Areas)
	{
		const bool bRoad = Area.GetAreaClass() == UDreamCityNavAreaRoad::StaticClass() && !Area.GetAreaClassToReplace();
		const bool bCrossing = Area.GetAreaClass() == UDreamCityNavAreaCrossing::StaticClass() && Area.GetAreaClassToReplace() == UDreamCityNavAreaRoad::StaticClass();
		RoadAfterCrossing += bRoad && Crossings > 0 ? 1 : 0;
		Roads += bRoad ? 1 : 0;
		Crossings += bCrossing ? 1 : 0;
		Outside += Streets.IsInside(Area.GetBounds()) ? 0 : 1;
	}
	TestTrue(FString::Printf(TEXT("its roads marked dear: %d"), Roads), Roads > 20);
	TestTrue(FString::Printf(TEXT("its crossings marked over them: %d"), Crossings), Crossings > 4);
	TestEqual(TEXT("and nothing else"), Roads + Crossings, Areas.Num());
	TestEqual(TEXT("the roads before the crossings"), RoadAfterCrossing, 0);
	TestEqual(TEXT("all within the city"), Outside, 0);

	// The middle of a lane is under a road's mark.
	const FDreamCityLane& Lane = City->Traffic.Lanes[0];
	const FVector Middle = (Lane.Points[0] + Lane.Points.Last()) * 0.5;
	TestTrue(TEXT("a lane's middle is under a road's mark"), Areas.ContainsByPredicate([&](const FAreaNavModifier& Area)
	{
		return Area.GetAreaClass() == UDreamCityNavAreaRoad::StaticClass() && Area.GetBounds().IsInsideOrOn(Middle);
	}));
	TestTrue(TEXT("its bounds take them all in"), [&]
	{
		Navigation->Refresh();
		const FBox Bounds = Navigation->GetNavigationBounds();
		return Bounds.IsValid && !Areas.ContainsByPredicate([&](const FAreaNavModifier& Area) { return !Bounds.IsInsideOrOn(Area.GetBounds().Min) || !Bounds.IsInsideOrOn(Area.GetBounds().Max); });
	}());
	return true;
}

#endif
