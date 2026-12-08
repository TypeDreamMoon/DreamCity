// Copyright DreamMoon. All Rights Reserved.

// What a station keeps for what runs in it (Transit.md, Stations' halls): the lots of its halls, its ways out -- where each
// leaves the platform and lands on the street -- and its fare gates, the points its halls' buildings mark "gate".

#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "DreamCityStationHalls.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityStationDataTests
{
	/** Two avenues north to south, 200 m apart, and a metro 12 m up across both along y = 30 m, a station halfway between --
	 *  its platforms crossing nothing -- and another over the east avenue, with a stair and an escalator each side. */
	const TCHAR* const StationTown = TEXT(R"DCT(city Stations(Seed = 41)
{
    Boundary = rect(Size = (620m, 300m), Center = (150m, 0m));
    network {
        West = line((0m, -140m), (0m, 140m), Class = Avenue);
        East = line((200m, -140m), (200m, 140m), Class = Avenue);
        transit {
            class Metro { Tracks = 2; Spacing = 4m; Width = 9m; Platform = 90m; PlatformWidth = 3.5m; Stairs = StationStair; Escalator = StationEscalator; Hall = HALL_GRAMMAR; }
            Line = line((-150m, 30m, 12m), (450m, 30m, 12m), Class = Metro, Level = 1);
            station Middle { Line = Line; At = 100m; }
            station Over { Line = Line; At = 350m; }
        }
        class Avenue           { Width = 12m; Sidewalk = 4m; Lanes = (1, 1); Crossing = 3m; }
        class StationStair     { Width = 2.4m; Sidewalk = 0m; Foot = true; }
        class StationEscalator { Width = 1.2m; Sidewalk = 0m; Foot = true; Moving = 0.5; }
    }
    district Town { Fill = none; }
}
)DCT");

	/** A hall whose every face marks a gate at its foot, 90 cm wide. */
	const TCHAR* const GateHall = TEXT(R"DCG(grammar GateHall
{
    Lot  -> extrude(lot.height) comp(Faces) { Front: Gate  Side: Gate  Back: Gate  Party: Gate  Top: Roof }
    Gate -> point("gate", Size = (90cm, 1m))
    Roof -> poly(Material = "hall")
}
)DCG");

	struct FStations
	{
		FDreamCityBuiltCity Built;
		TStrongObjectPtr<UDreamCityData> Data;
	};

	/** The town, its halls drawn by GateHall, or by the library's StationHall where bLibrary; built and baked. */
	bool Make(FAutomationTestBase& Test, const bool bLibrary, FStations& Out)
	{
		DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
		FString Import;
		if (bLibrary)
		{
			const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("DreamCity"));
			for (const TCHAR* Library : { TEXT("grammars/Stations.dcg"), TEXT("kits/Transit.dck") })
			{
				FString Read;
				if (!Test.TestTrue(FString::Printf(TEXT("the library's %s"), Library), Plugin.IsValid()
					&& FFileHelper::LoadFileToString(Read, *FPaths::Combine(Plugin->GetBaseDir(), TEXT("Library"), Library))))
				{
					return false;
				}
				Files.Texts.Add(FString(TEXT("Lib/")) + Library, Read);
			}
			Import = TEXT("import \"@dreamcity/grammars/Stations.dcg\";\n");
		}
		else
		{
			Files.Texts.Add(TEXT("Lib/grammars/GateHall.dcg"), GateHall);
			Import = TEXT("import \"@dreamcity/grammars/GateHall.dcg\";\n");
		}
		FString Town = FString(StationTown).Replace(TEXT("HALL_GRAMMAR"), bLibrary ? TEXT("StationHall") : TEXT("GateHall"));
		if (bLibrary)
		{
			// One region over it all: its stations shut at their gates.
			Town.ReplaceInline(TEXT("district Town { Fill = none; }"),
				TEXT("district Town { Fill = none; }\n    region Here { Outline = polygon((-400m, -400m), (700m, -400m), (700m, 400m), (-400m, 400m)); }"));
		}
		Files.Texts.Add(TEXT("Cities/Stations.dct"), Import + Town);
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Stations.dct"), DreamCityTests::SmallSources(Files));
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		if (City.HasErrors())
		{
			return false;
		}
		Out.Built = DreamCity::Project::BuildCity(City);
		Out.Data.Reset(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
		DreamCity::Project::Bake(City, Out.Built, *Out.Data, [](const FString&) { return false; });
		return Test.TestEqual(TEXT("two stations"), Out.Data->Transit.Stations.Num(), 2);
	}

	const FDreamCityLot* FindLot(const FDreamCityLayout& Layout, const FDreamCityId& Id)
	{
		return Layout.Lots.FindByPredicate([&Id](const FDreamCityLot& Lot) { return Lot.Id == Id; });
	}
}

namespace DreamCityStationDataTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStationDataTest, "DreamCity.Transit.Stations.EachStationKeepsItsHallsLotsItsWaysOutAndItsGates",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStationDataTest::RunTest(const FString& Parameters)
{
	FStations Made;
	if (!Make(*this, /*bLibrary*/ false, Made))
	{
		return false;
	}
	const FDreamCityLayout& Layout = Made.Built.Layout;
	const FDreamCityTransit& Transit = Made.Data->Transit;

	// Middle's platforms cross nothing: one hall. Over's cross the east avenue: one either side of it.
	const int32 HallsOf[] = { 1, 2 };
	int32 HallLots = 0;
	for (const FDreamCityLot& Lot : Layout.Lots)
	{
		HallLots += Lot.Grammar == TEXT("GateHall") ? 1 : 0;
	}
	TestEqual(TEXT("as many hall lots kept as there are halls"), Transit.Stations[0].HallLots.Num() + Transit.Stations[1].HallLots.Num(), HallLots);
	for (int32 Index = 0; Index < Transit.Stations.Num(); ++Index)
	{
		const FDreamCityStation& Station = Transit.Stations[Index];
		const FString Name = Station.Name.ToString();
		TestEqual(FString::Printf(TEXT("%s's halls"), *Name), Station.HallLots.Num(), HallsOf[Index]);
		for (const FDreamCityId& Hall : Station.HallLots)
		{
			const FDreamCityLot* Lot = FindLot(Layout, Hall);
			TestTrue(FString::Printf(TEXT("%s's hall lot %s is a lot of its hall's grammar"), *Name, *Hall.ToString()), Lot && Lot->Grammar == TEXT("GateHall"));
		}

		// A stair and an escalator each side, from the platform 12 m up down to the street.
		int32 Stairs = 0;
		int32 Escalators = 0;
		TSet<int32> Sides;
		for (const FDreamCityStationExit& Exit : Station.Exits)
		{
			Stairs += Exit.Kind == EDreamCityStationExitKind::Stair ? 1 : 0;
			Escalators += Exit.Kind == EDreamCityStationExitKind::Escalator ? 1 : 0;
			Sides.Add(Exit.Side);
			TestTrue(FString::Printf(TEXT("%s's way out leaves the platform up by the deck (%s)"), *Name, *Exit.Top.ToString()), Exit.Top.Z > 1000.0);
			TestTrue(FString::Printf(TEXT("%s's way out lands on the street (%s)"), *Name, *Exit.Ground.ToString()), FMath::Abs(Exit.Ground.Z) < 100.0);
			TestTrue(FString::Printf(TEXT("%s's way out faces level onto the street (%s)"), *Name, *Exit.Facing.ToString()),
				Exit.Facing.IsNormalized() && FMath::IsNearlyZero(Exit.Facing.Z));
		}
		TestEqual(FString::Printf(TEXT("%s's stairs"), *Name), Stairs, 2);
		TestEqual(FString::Printf(TEXT("%s's escalators"), *Name), Escalators, 2);
		TestTrue(FString::Printf(TEXT("%s has ways out on both sides"), *Name), Sides.Contains(1) && Sides.Contains(-1));

		// Its gates: the points marked "gate" on its halls' lots, and only those.
		int32 Marked = 0;
		for (const FDreamCityPoint& Point : Made.Data->Points)
		{
			Marked += Point.HasTag(DreamCity::PointTags::Gate) && Station.HallLots.Contains(Point.Lot) ? 1 : 0;
		}
		TestTrue(FString::Printf(TEXT("%s has gates"), *Name), Station.Gates.Num() > 0);
		TestEqual(FString::Printf(TEXT("%s keeps every gate its halls mark"), *Name), Station.Gates.Num(), Marked);
		for (const FDreamCityStationGate& Gate : Station.Gates)
		{
			const FDreamCityLot* Lot = FindLot(Layout, Gate.Lot);
			TestTrue(FString::Printf(TEXT("%s's gate is on its hall"), *Name), Station.HallLots.Contains(Gate.Lot) && Lot != nullptr);
			TestEqual(FString::Printf(TEXT("%s's gate as wide as its point says"), *Name), Gate.Width, 90.0f);
			TestTrue(FString::Printf(TEXT("%s's gate's way through is level (%s)"), *Name, *Gate.Facing.ToString()), Gate.Facing.IsNormalized() && FMath::IsNearlyZero(Gate.Facing.Z));
			TestTrue(FString::Printf(TEXT("%s's gate stands on its hall's floor (%s)"), *Name, *Gate.Location.ToString()), Lot && FMath::Abs(Gate.Location.Z - Lot->BaseZ) < 10.0);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLibraryHallGatesTest, "DreamCity.Transit.Stations.TheLibrarysHallLaysARowOfFareGatesInsideItsFronts",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLibraryHallGatesTest::RunTest(const FString& Parameters)
{
	FStations Made;
	if (!Make(*this, /*bLibrary*/ true, Made))
	{
		return false;
	}
	const FDreamCityLayout& Layout = Made.Built.Layout;
	int32 Gates = 0;
	for (const FDreamCityStation& Station : Made.Data->Transit.Stations)
	{
		const FString Name = Station.Name.ToString();
		TestTrue(FString::Printf(TEXT("%s keeps its halls"), *Name), Station.HallLots.Num() > 0);
		// Four ways through to a row.
		TestEqual(FString::Printf(TEXT("%s's gates come in rows of four"), *Name), Station.Gates.Num() % 4, 0);
		Gates += Station.Gates.Num();
		for (const FDreamCityStationGate& Gate : Station.Gates)
		{
			const FDreamCityLot* Lot = FindLot(Layout, Gate.Lot);
			TestEqual(FString::Printf(TEXT("%s's gate as wide as its flap"), *Name), Gate.Width, 60.0f);
			if (!Lot)
			{
				AddError(FString::Printf(TEXT("%s's gate on no lot"), *Name));
				continue;
			}
			// Inside the hall, its way through square to the front it stands behind: 4 m in from the nearest edge.
			const FVector2D At(Gate.Location);
			double Nearest = TNumericLimits<double>::Max();
			for (int32 Corner = 0; Corner < Lot->Polygon.Num(); ++Corner)
			{
				const FVector2D A = Lot->Polygon[Corner];
				const FVector2D B = Lot->Polygon[(Corner + 1) % Lot->Polygon.Num()];
				const FVector2D Along = B - A;
				const double T = FMath::Clamp(FVector2D::DotProduct(At - A, Along) / FMath::Max(Along.SizeSquared(), 1.0), 0.0, 1.0);
				Nearest = FMath::Min(Nearest, FVector2D::Distance(At, A + Along * T));
			}
			TestTrue(FString::Printf(TEXT("%s's gate stands 4 m inside its hall (%.0f cm)"), *Name, Nearest), FMath::IsNearlyEqual(Nearest, 400.0, 30.0));
			TestTrue(FString::Printf(TEXT("%s's gate stands on its hall's floor (%s)"), *Name, *Gate.Location.ToString()), FMath::Abs(Gate.Location.Z - Lot->BaseZ) < 10.0);
		}
	}
	TestTrue(TEXT("the halls have gates"), Gates > 0);

	// The gates' pieces: a cabinet more than the ways through in each row, and a flap in each way.
	int32 Cabinets = 0;
	int32 Flaps = 0;
	for (const FDreamCityGrammarOutput& Building : Made.Built.Buildings)
	{
		for (const FDreamCityGrammarInstance& Instance : Building.Instances)
		{
			Cabinets += Instance.Slot == TEXT("FareGateCabinet") ? 1 : 0;
			Flaps += Instance.Slot == TEXT("FareGateFlap") ? 1 : 0;
		}
	}
	TestEqual(TEXT("a flap in each way through"), Flaps, Gates);
	TestEqual(TEXT("a cabinet more than the ways through in each row"), Cabinets, Gates + Gates / 4);

	// In a city with regions, each row shut by a Gate blockade holding the flap of each of its ways through.
	TSet<FDreamCityId> FlapIds;
	for (const FDreamCityGrammarOutput& Building : Made.Built.Buildings)
	{
		for (const FDreamCityGrammarInstance& Instance : Building.Instances)
		{
			if (Instance.Slot == TEXT("FareGateFlap"))
			{
				FlapIds.Add(Instance.Instance);
			}
		}
	}
	for (const FDreamCityStation& Station : Made.Data->Transit.Stations)
	{
		const FString Name = Station.Name.ToString();
		int32 Rows = 0;
		TSet<FDreamCityId> Held;
		for (const FDreamCityBlockade& Blockade : Made.Data->Blockades)
		{
			if (Blockade.Way != Station.Id)
			{
				continue;
			}
			++Rows;
			TestEqual(FString::Printf(TEXT("%s's blockade is a gate"), *Name), Blockade.Kind, EDreamCityBlockadeKind::Gate);
			TestEqual(FString::Printf(TEXT("%s's gates are in the region"), *Name), Blockade.Inside, FName(TEXT("Here")));
			TestEqual(FString::Printf(TEXT("%s's row holds a flap of each way through"), *Name), Blockade.Pieces.Num(), 4);
			TestTrue(FString::Printf(TEXT("%s's row is as wide as its ways through (%.0f)"), *Name, Blockade.Width), Blockade.Width >= 4 * 60.0f);
			for (const FDreamCityId& Piece : Blockade.Pieces)
			{
				TestTrue(FString::Printf(TEXT("%s's row holds flaps (%s)"), *Name, *Piece.ToString()), FlapIds.Contains(Piece));
				Held.Add(Piece);
			}
		}
		TestEqual(FString::Printf(TEXT("%s: a blockade to a row of four"), *Name), Rows, Station.Gates.Num() / 4);
		TestEqual(FString::Printf(TEXT("%s's flaps, each held once"), *Name), Held.Num(), Station.Gates.Num());
	}
	return true;
}
}

#endif
