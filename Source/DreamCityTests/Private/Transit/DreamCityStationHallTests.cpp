// Copyright DreamMoon. All Rights Reserved.

// A raised station's hall: on the ground under its platforms, clear of the street crossing under them, standing up to the
// line's deck less a gap, drawn by the grammar its class names.

#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "DreamCityStationHalls.h"
#include "DreamCityViaducts.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityStationHallTests
{
	/** Two avenues north to south, 200 m apart, and a metro 12 m up across both along y = 30 m, a station halfway between --
	 *  its platforms crossing nothing -- and another over the east avenue. */
	const TCHAR* const Town = TEXT(R"DCT(city Raised(Seed = 41)
{
    Boundary = rect(Size = (620m, 300m), Center = (150m, 0m));
    network {
        West = line((0m, -140m), (0m, 140m), Class = Avenue);
        East = line((200m, -140m), (200m, 140m), Class = Avenue);
        transit {
            class Metro { Tracks = 2; Spacing = 4m; Width = 9m; Platform = 90m; PlatformWidth = 3.5m; Stairs = StationStair; Hall = Hall; }
            Line = line((-150m, 30m, 12m), (450m, 30m, 12m), Class = Metro, Level = 1);
            station Middle { Line = Line; At = 100m; }
            station Over { Line = Line; At = 350m; }
        }
        class Avenue       { Width = 12m; Sidewalk = 4m; Lanes = (1, 1); Crossing = 3m; }
        class StationStair { Width = 2.4m; Sidewalk = 0m; Foot = true; }
    }
    district Town { Fill = none; }
}
)DCT");

	const TCHAR* const HallGrammar = TEXT(R"DCG(grammar Hall
{
    Lot -> extrude(lot.height) poly(Material = "hall")
}
)DCG");

	/** The town, its halls' grammar imported where bImport. */
	FDreamCityCompiledCity Compile(const bool bImport = true)
	{
		DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
		Files.Texts.Add(TEXT("Lib/grammars/Hall.dcg"), HallGrammar);
		Files.Texts.Add(TEXT("Cities/Raised.dct"), (bImport ? TEXT("import \"@dreamcity/grammars/Hall.dcg\";\n") : TEXT("")) + FString(Town));
		return DreamCity::Project::CompileCity(TEXT("Cities/Raised.dct"), DreamCityTests::SmallSources(Files));
	}
}

using namespace DreamCityStationHallTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStationHallTest, "DreamCity.Transit.Halls.ARaisedStationStandsOverAHallClearOfTheStreetUnderIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStationHallTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = Compile();
	for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
	{
		if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
		{
			AddError(Diagnostic.ToString());
		}
	}
	if (City.HasErrors())
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityLayout& Layout = Built.Layout;
	TArray<const FDreamCityLot*> Halls;
	for (const FDreamCityLot& Lot : Layout.Lots)
	{
		if (Lot.Grammar == TEXT("Hall"))
		{
			Halls.Add(&Lot);
		}
	}
	// Middle's platforms cross nothing: one hall. Over's cross the east avenue: one either side of it.
	if (!TestEqual(TEXT("a hall under the one station, two under the other"), Halls.Num(), 3))
	{
		return true;
	}
	const double Deck = 1200.0;
	for (const FDreamCityLot* Hall : Halls)
	{
		const FBox2D Box(Hall->Polygon);
		TestTrue(FString::Printf(TEXT("under the line, no wider than its platforms (%s)"), *Box.ToString()), Box.Min.Y > 3000.0 - 900.0 && Box.Max.Y < 3000.0 + 900.0);
		// Each avenue 12 m wide with 4 m sidewalks: 10 m either side of its middle, and the gap past that.
		const double Keep = 1000.0 + DreamCity::HallStreetGap - 1.0;
		for (const double Avenue : { 0.0, 20000.0 })
		{
			TestTrue(FString::Printf(TEXT("clear of the avenue at %.0f and its sidewalks (%s)"), Avenue, *Box.ToString()), Box.Max.X <= Avenue - Keep || Box.Min.X >= Avenue + Keep);
		}
		const double* Height = Hall->Values.Find(DreamCity::LotValues::Height);
		TestTrue(FString::Printf(TEXT("standing up to the deck's underside less the gap (%.0f cm)"), Height ? *Height : -1.0),
			Height && FMath::IsNearlyEqual(*Height, Deck - Hall->BaseZ - DreamCity::DeckThickness - DreamCity::HallUnderDeck, 5.0));
	}
	// Drawn by its grammar when baked.
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	TestTrue(TEXT("the halls built"), Data->Surfaces.ContainsByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Material == TEXT("hall") && Surface.Indices.Num() > 0; }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStationHallWordsTest, "DreamCity.Transit.Halls.TheDctSaysWhereAHallsGrammarIsMissing",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStationHallWordsTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = Compile(false);
	TestTrue(TEXT("a hall no import holds"), City.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Message.Contains(TEXT("no import holds grammar Hall")); }));
	return true;
}

#endif
