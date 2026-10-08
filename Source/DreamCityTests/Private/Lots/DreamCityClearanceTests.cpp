// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityLots.h"
#include "DreamCityRoadNetwork.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySidewalkClearanceTest, "DreamCity.Lots.Clearance.AnElevatedSidewalkSheltersLotsBeyondTheCarriageway",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySidewalkClearanceTest::RunTest(const FString& Parameters)
{
	FDreamCityNetwork Network;
	FDreamCitySubEdge& Bridge = Network.SubEdges.AddDefaulted_GetRef();
	Bridge.Layer = 1;
	Bridge.Points = { FVector(-10000, 0, 800), FVector(10000, 0, 800) };
	Bridge.Width = 800;
	Bridge.Sidewalk = 300;
	TArray<FDreamCityLot> Lots;
	for (const double Y : { 100.0, 500.0, -600.0, 800.0 })
	{
		FDreamCityLot& Lot = Lots.AddDefaulted_GetRef();
		Lot.Polygon = { FVector2D(-500, Y), FVector2D(500, Y), FVector2D(500, Y + 100), FVector2D(-500, Y + 100) };
		Lot.BaseZ = 50;
	}
	DreamCity::WriteClearances(Network, Lots);
	for (int32 Index = 0; Index < 3; ++Index)
	{
		const double* Clearance = Lots[Index].Values.Find(DreamCity::LotValues::Clearance);
		if (TestNotNull(TEXT("carriageway and both sidewalks give a clearance"), Clearance))
		{
			TestEqual(TEXT("height is relative to the lot base"), *Clearance, 750.0, 1e-6);
		}
	}
	TestFalse(TEXT("a lot outside the whole deck gets no clearance"), Lots[3].Values.Contains(DreamCity::LotValues::Clearance));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
