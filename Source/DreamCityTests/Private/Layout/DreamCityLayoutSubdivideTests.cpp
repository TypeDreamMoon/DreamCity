// Copyright DreamMoon. All Rights Reserved.

// What subdivide does with the land no frontage reaches -- inner lots, a courtyard, or frontage lots grown into it --
// with lots too large for MaxArea, halved, and with inner lots given a pole to a street: flag lots.

#include "DreamCityLayout.h"
#include "Fixtures/DreamCityLayoutFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLayoutSubdivideTests
{
	using namespace DreamCityTests;

	TSet<FDreamCityId> FrontageLots(const FDreamCityLayout& Layout)
	{
		TSet<FDreamCityId> Ids;
		for (const FDreamCityLot& Lot : Layout.Lots)
		{
			if (!Lot.bInner)
			{
				Ids.Add(Lot.Id);
			}
		}
		return Ids;
	}

	int32 InnerLots(const FDreamCityLayout& Layout)
	{
		return Layout.Lots.FilterByPredicate([](const FDreamCityLot& Lot) { return Lot.bInner; }).Num();
	}

	double Area(const FDreamCityLot& Lot)
	{
		return Lot.Values.FindRef(DreamCity::LotValues::Area);
	}

	double TotalArea(const FDreamCityLayout& Layout)
	{
		double Sum = 0;
		for (const FDreamCityLot& Lot : Layout.Lots)
		{
			Sum += Area(Lot);
		}
		return Sum;
	}

	bool FacesAStreet(const FDreamCityLot& Lot)
	{
		return Lot.Edges.ContainsByPredicate([](const FDreamCityLotEdge& Edge) { return Edge.Category == EDreamCityEdgeCategory::Front; });
	}
}

namespace DreamCityLayoutSubdivideTests
{
	using namespace DreamCityTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySubdivideInnerTest, "DreamCity.Layout.Subdivide.InnerLandIsLotsACourtyardOrTheFrontageLotsOwn",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySubdivideInnerTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout Lots = RunLayout(*this, TownInput());
	const TSet<FDreamCityId> Fronts = FrontageLots(Lots);
	if (!TestTrue(FString::Printf(TEXT("the town has inner lots to begin with (%d)"), InnerLots(Lots)), InnerLots(Lots) > 0))
	{
		return false;
	}

	FDreamCityLayoutInput Input = TownInput();
	Input.Lots.Inner = EDreamCityInnerLand::Courtyard;
	const FDreamCityLayout Courtyards = RunLayout(*this, Input);
	TestEqual(TEXT("courtyards: no inner lots"), InnerLots(Courtyards), 0);
	TestTrue(TEXT("and the same frontage lots"), FrontageLots(Courtyards).Num() == Fronts.Num() && FrontageLots(Courtyards).Includes(Fronts));
	TestTrue(TEXT("less land in lots"), TotalArea(Courtyards) < TotalArea(Lots));

	Input.Lots.Inner = EDreamCityInnerLand::Merge;
	const FDreamCityLayout Merged = RunLayout(*this, Input);
	TestEqual(TEXT("merged: no inner lots"), InnerLots(Merged), 0);
	TestTrue(TEXT("and the same frontage lots"), FrontageLots(Merged).Num() == Fronts.Num() && FrontageLots(Merged).Includes(Fronts));
	double Deeper = 0;
	for (const FDreamCityLot& Lot : Merged.Lots)
	{
		const int32 Was = Lots.FindLot(Lot.Id);
		Deeper += Was != INDEX_NONE && Area(Lot) > Area(Lots.Lots[Was]) + 1.0e4 ? 1 : 0;
	}
	AddInfo(FString::Printf(TEXT("%d of %d frontage lots reach further into their blocks merged"), static_cast<int32>(Deeper), Merged.Lots.Num()));
	TestTrue(TEXT("lots reach into what was inner land"), Deeper > 0);
	TestTrue(FString::Printf(TEXT("and no less land is in lots (%.0f m2 against %.0f m2)"), TotalArea(Merged) / 1.0e4, TotalArea(Lots) / 1.0e4),
		TotalArea(Merged) >= TotalArea(Lots) * 0.99);
	DrawLayout(*this, TEXT("Subdivide_Courtyard"), Courtyards);
	DrawLayout(*this, TEXT("Subdivide_Merge"), Merged);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySubdivideMaxAreaTest, "DreamCity.Layout.Subdivide.LotsLargerThanMaxAreaAreHalved",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySubdivideMaxAreaTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout Before = RunLayout(*this, TownInput());
	FDreamCityLayoutInput Input = TownInput();
	Input.Lots.MaxArea = 250.0 * 1.0e4;
	const FDreamCityLayout After = RunLayout(*this, Input);

	int32 Over = 0;
	for (const FDreamCityLot& Lot : After.Lots)
	{
		Over += Area(Lot) > Input.Lots.MaxArea + 1.0 ? 1 : 0;
		TestTrue(TEXT("a lot that faces no street is inner"), Lot.bInner || FacesAStreet(Lot));
		TestTrue(TEXT("no lot is below MinArea"), Area(Lot) >= Input.Lots.MinArea - 1.0);
	}
	AddInfo(FString::Printf(TEXT("%d lots become %d; %d still over 250 m2"), Before.Lots.Num(), After.Lots.Num(), Over));
	TestTrue(TEXT("more lots"), After.Lots.Num() > Before.Lots.Num());
	TestTrue(FString::Printf(TEXT("hardly any lot over MaxArea (%d)"), Over), Over * 20 <= After.Lots.Num());
	TestTrue(TEXT("the land in lots is about the same"), FMath::IsNearlyEqual(TotalArea(After), TotalArea(Before), TotalArea(Before) * 0.02));
	TSet<FDreamCityId> Ids;
	for (const FDreamCityLot& Lot : After.Lots)
	{
		bool bAgain = false;
		Ids.Add(Lot.Id, &bAgain);
		TestFalse(TEXT("every lot has an identity of its own"), bAgain);
	}

	// The same rules, the same lots.
	const FDreamCityLayout Again = RunLayout(*this, Input);
	bool bSame = Again.Lots.Num() == After.Lots.Num();
	for (int32 Index = 0; bSame && Index < After.Lots.Num(); ++Index)
	{
		bSame = Again.Lots[Index].Id == After.Lots[Index].Id && Again.Lots[Index].Polygon == After.Lots[Index].Polygon;
	}
	TestTrue(TEXT("halving is the same every time"), bSame);
	DrawLayout(*this, TEXT("Subdivide_MaxArea"), After);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySubdivideFlagTest, "DreamCity.Layout.Subdivide.InnerLotsReachAStreetThroughAPole",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySubdivideFlagTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout Before = RunLayout(*this, TownInput());
	FDreamCityLayoutInput Input = TownInput();
	Input.Lots.Flag = 300.0;
	const FDreamCityLayout After = RunLayout(*this, Input);

	int32 Flags = 0;
	for (const FDreamCityLot& Lot : After.Lots)
	{
		if (Lot.Values.FindRef(DreamCity::LotValues::Flag) != 1.0)
		{
			continue;
		}
		++Flags;
		TestTrue(TEXT("a flag lot is an inner lot"), Lot.bInner);
		TestTrue(TEXT("that faces a street"), FacesAStreet(Lot));
		TestEqual(TEXT("through a pole 3 m wide"), Lot.Values.FindRef(DreamCity::LotValues::Frontage), 300.0, 30.0);
		TestTrue(TEXT("and keeps the name it had as an inner lot"), Before.FindLot(Lot.Id) != INDEX_NONE && Before.Lots[Before.FindLot(Lot.Id)].bInner);
	}
	AddInfo(FString::Printf(TEXT("%d of %d inner lots become flag lots"), Flags, InnerLots(After)));
	TestTrue(TEXT("some inner lots get a pole"), Flags > 0);
	TestEqual(TEXT("the same lots"), After.Lots.Num(), Before.Lots.Num());
	TestTrue(TEXT("the same land in lots"), FMath::IsNearlyEqual(TotalArea(After), TotalArea(Before), TotalArea(Before) * 0.001));
	DrawLayout(*this, TEXT("Subdivide_Flag"), After);
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
