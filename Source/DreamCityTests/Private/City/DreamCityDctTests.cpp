// Copyright DreamMoon. All Rights Reserved.

// The .dct front end: the twin towns written as text compile to the city the fixture builds by hand, to the bit;
// shapes, classes and splines become what they say; tensor fills and the network's pipeline become what they say,
// and a city of tensor fills builds; the circular city of the syntax proposal compiles and builds; and every problem
// is reported where it is, under its code.

#include "DreamCityDctCompiler.h"
#include "Fixtures/DreamCityCityFixture.h"
#include "Fixtures/DreamCityLayoutFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityDctTests
{
	using namespace DreamCityTests;

	void LogDiagnostics(FAutomationTestBase& Test, const FDreamCityDctResult& Result)
	{
		for (const FDreamCityDiagnostic& Diagnostic : Result.Diagnostics)
		{
			Test.AddInfo(Diagnostic.ToString());
		}
	}

	bool SameLotRules(const FDreamCityLotRules& A, const FDreamCityLotRules& B)
	{
		return A.FrontageMin == B.FrontageMin && A.FrontageMax == B.FrontageMax && A.FrontageSkew == B.FrontageSkew && A.Wide == B.Wide && A.WideFactor == B.WideFactor
			&& A.MaxDepth == B.MaxDepth && A.Angle == B.Angle && A.MinArea == B.MinArea && A.bPartyWalls == B.bPartyWalls && A.bWhole == B.bWhole;
	}

	bool SameFill(const FDreamCityFillRules& A, const FDreamCityFillRules& B)
	{
		if (A.Kind != B.Kind)
		{
			return false;
		}
		switch (A.Kind)
		{
		case EDreamCityFillKind::Grid:
			return A.Grid.Cell == B.Grid.Cell && A.Grid.Turn == B.Grid.Turn && A.Grid.Jitter == B.Grid.Jitter && A.Grid.Merge == B.Grid.Merge && A.Grid.MinGap == B.Grid.MinGap && A.Grid.Class == B.Grid.Class;
		case EDreamCityFillKind::Patchwork:
			return A.Patchwork.Spacing == B.Patchwork.Spacing && A.Patchwork.Jitter == B.Patchwork.Jitter && A.Patchwork.MinRoad == B.Patchwork.MinRoad && A.Patchwork.Class == B.Patchwork.Class;
		case EDreamCityFillKind::Organic:
			return A.Organic.Spacing == B.Organic.Spacing && A.Organic.Jitter == B.Organic.Jitter && A.Organic.Drop == B.Organic.Drop && A.Organic.MinRoad == B.Organic.MinRoad && A.Organic.Class == B.Organic.Class;
		case EDreamCityFillKind::Tensor:
			return A.Tensor.Spacing == B.Tensor.Spacing && A.Tensor.Field == B.Tensor.Field && A.Tensor.MinGap == B.Tensor.MinGap && A.Tensor.MinRoad == B.Tensor.MinRoad && A.Tensor.Class == B.Tensor.Class;
		default:
			return true;
		}
	}

	/** Everything but the expressions, which are compared by what they build. */
	void CompareDefinitions(FAutomationTestBase& Test, const FDreamCityDefinition& Got, const FDreamCityDefinition& Want)
	{
		Test.TestEqual(TEXT("city"), Got.City, Want.City);
		Test.TestEqual(TEXT("seed"), Got.Seed, Want.Seed);
		Test.TestEqual(TEXT("keep right"), Got.bKeepRight, Want.bKeepRight);
		Test.TestEqual(TEXT("fuse tolerance"), Got.FuseTolerance, Want.FuseTolerance);
		if (Test.TestEqual(TEXT("roads"), Got.Roads.Num(), Want.Roads.Num()))
		{
			for (int32 Index = 0; Index < Got.Roads.Num(); ++Index)
			{
				const FDreamCityRoad& A = Got.Roads[Index];
				const FDreamCityRoad& B = Want.Roads[Index];
				Test.TestTrue(FString::Printf(TEXT("road %d"), Index), A.Source == B.Source && A.Points == B.Points && A.bClosed == B.bClosed && A.Class == B.Class
					&& A.Width == B.Width && A.Sidewalk == B.Sidewalk && A.Layer == B.Layer && A.Kind == B.Kind);
			}
		}
		if (Test.TestEqual(TEXT("classes"), Got.Classes.Num(), Want.Classes.Num()))
		{
			for (int32 Index = 0; Index < Got.Classes.Num(); ++Index)
			{
				const FDreamCityRoadClass& A = Got.Classes[Index];
				const FDreamCityRoadClass& B = Want.Classes[Index];
				Test.TestTrue(FString::Printf(TEXT("class %s"), *B.Name.ToString()), A.Name == B.Name && A.Width == B.Width && A.Sidewalk == B.Sidewalk
					&& A.Street.ForwardLanes == B.Street.ForwardLanes && A.Street.BackwardLanes == B.Street.BackwardLanes && A.Street.Median == B.Street.Median
					&& A.Street.CornerRadius == B.Street.CornerRadius && A.Street.CrossingDepth == B.Street.CrossingDepth && A.Street.Rank == B.Street.Rank
					&& A.Street.Parking == B.Street.Parking);
			}
		}
		Test.TestTrue(TEXT("areas"), Got.Areas.OrderIndependentCompareEqual(Want.Areas));
		if (Test.TestEqual(TEXT("districts"), Got.Districts.Num(), Want.Districts.Num()))
		{
			for (int32 Index = 0; Index < Got.Districts.Num(); ++Index)
			{
				const FDreamCityDistrictRules& A = Got.Districts[Index];
				const FDreamCityDistrictRules& B = Want.Districts[Index];
				const FString Name = B.Name.ToString();
				Test.TestEqual(FString::Printf(TEXT("district %d's name"), Index), A.Name, B.Name);
				Test.TestEqual(Name + TEXT(" is the else district or not"), A.Where == INDEX_NONE, B.Where == INDEX_NONE);
				Test.TestTrue(Name + TEXT("'s fill"), SameFill(A.Fill, B.Fill));
				Test.TestEqual(Name + TEXT("'s patches"), A.PatchDistricts, B.PatchDistricts);
				Test.TestTrue(Name + TEXT("'s lot rules"), SameLotRules(A.Lots, B.Lots));
				Test.TestEqual(Name + TEXT(" has a height or not"), A.Height == INDEX_NONE, B.Height == INDEX_NONE);
				Test.TestTrue(Name + TEXT("'s grammars"), A.Grammars == B.Grammars);
				bool bSameReserve = A.Reserve.Num() == B.Reserve.Num() && A.ReserveScores.Num() == B.ReserveScores.Num();
				for (int32 Reserved = 0; bSameReserve && Reserved < A.Reserve.Num(); ++Reserved)
				{
					const FDreamCityReservation& X = A.Reserve[Reserved];
					const FDreamCityReservation& Y = B.Reserve[Reserved];
					bSameReserve = X.Name == Y.Name && X.Share == Y.Share && X.Count == Y.Count && X.MinArea == Y.MinArea && X.MaxArea == Y.MaxArea
						&& (A.ReserveScores[Reserved] == INDEX_NONE) == (B.ReserveScores[Reserved] == INDEX_NONE);
				}
				Test.TestTrue(Name + TEXT("'s reservations"), bSameReserve);
			}
		}
	}

	/** Two splines across a kilometre: one wandering west to east, one south to north. */
	FDctSplineTable DemoSplines()
	{
		FDctSplineTable Table;
		TArray<FVector> WestEast;
		TArray<FVector> SouthNorth;
		for (int32 Step = 0; Step <= 26; ++Step)
		{
			const double T = -52000.0 + Step * 4000.0;
			WestEast.Emplace(T, 6000.0 * FMath::Sin(T / 30000.0), 0.0);
			SouthNorth.Emplace(-8000.0 + 5000.0 * FMath::Sin(T / 22000.0), T, 0.0);
		}
		Table.Add(TEXT("/Game/City/Arterials"), FGuid(1, 2, 3, 4), WestEast);
		Table.Add(TEXT("/Game/City/Arterials"), FGuid(5, 6, 7, 8), SouthNorth);
		Table.Add(TEXT("/Game/City/MainTower"), FGuid(9, 9, 9, 9), { FVector(12000, 15000, 0), FVector(15000, 15000, 0), FVector(15000, 18000, 0), FVector(12000, 18000, 0) }, true);
		return Table;
	}

	/** The circular city of the syntax proposal, as it is written there. */
	const TCHAR* DemoCircularSource()
	{
		return TEXT(R"DCT(// DCity/Cities/Demo_Circular1km.dct
import "@dreamcity/grammars/NY_Imported.dcg";
import "@dreamcity/grammars/Kyoto.dcg";

city Demo_Circular1km(Seed = 1337)
{
    Ground   = Flat;
    Boundary = circle(Radius = 500m);

    network {
        Arterials = splines("/Game/City/Arterials", Class = Arterial);

        class Arterial  { Width = 24m; Lanes = 4; Sidewalk = 4m; Median = 1m; Priority = 3; }
        class Collector { Width = 16m; Lanes = 2; Sidewalk = 3m; Priority = 2; }
        class Local     { Width = 10m; Lanes = 2; Sidewalk = 2m; Priority = 1; }

        pipeline {
            Fuse(Tolerance = 50cm, MinAngle = 15deg);
            RemoveLeaves(MinLength = 40m, Recursive = true);
            Straighten(MaxTurn = 12deg, Damping = 0.5);
            JunctionSpacing(Min = 25m);
        }
    }

    // The arterials and the boundary close four great blocks. Each is a patchwork of quarters, and the quarters near
    // an arterial are the core: Where is asked of a block the arterials close, or of a patch.
    district City {
        Where = else;
        Fill  = patchwork(Size = 240m, Jitter = 0.5, Class = Collector);

        patch Core {
            Where   = dist(Arterial) < 60m;
            Fill    = grid(Cell = (60m, 90m), Jitter = 0.15, Class = Collector);
            Lots    = subdivide(MinArea = 400m2, MaxArea = 1200m2, Frontage = 16m .. 24m, MaxDepth = 40m, Inner = Merge);
            Height  = 30m .. 90m;
            Grammar = { NY_Tower: 3, NY_Slab: 1 };
            Reserve = { Plaza: 10% };
        }

        patch Fringe {
            Where   = else;
            Fill    = grid(Cell = (90m, 130m), Jitter = 0.25, Class = Local);
            Lots    = subdivide(MinArea = 180m2, MaxArea = 400m2, Frontage = 6m, Flag = Allow, Inner = Courtyard);
            Height  = 6m .. 12m;
            Grammar = Kyoto;
            Reserve = { Park: 5% };
        }
    }

    landmark MainTower {
        Footprint = spline("/Game/City/MainTower");
        Grammar   = NY_Tower;
        Height    = 240m;
    }
}
)DCT");
	}

	struct FProblem
	{
		const TCHAR* Source;
		const TCHAR* Code;
		int32 Line;
		int32 Column;
		EDreamCityDiagnosticSeverity Severity;
	};
}

namespace DreamCityDctTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDctTwinTest, "DreamCity.City.Dct.TheTwinTownsWrittenAsTextAreTheTwinTowns",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDctTwinTest::RunTest(const FString& Parameters)
{
	const FDreamCityDctResult Result = DreamCity::Dct::Compile(TwinTownsSource());
	LogDiagnostics(*this, Result);
	TestEqual(TEXT("nothing to say"), Result.Diagnostics.Num(), 0);
	if (Result.HasErrors())
	{
		return false;
	}

	FDreamCityDefinition Want = TwinTowns();
	Want.Roads[0].Source = DreamCity::Dct::InlineGuid(TEXT("Boundary"));
	CompareDefinitions(*this, Result.City, Want);

	// The expressions by what they build: the same city, to the bit.
	const FDreamCityLayout Got = DreamCity::BuildCity(Result.City);
	const FDreamCityLayout Built = DreamCity::BuildCity(Want);
	TestFalse(TEXT("the compiled city builds"), Got.HasErrors());
	bool bSame = Got.Lots.Num() == Built.Lots.Num() && Got.Blocks.Num() == Built.Blocks.Num();
	for (int32 Index = 0; bSame && Index < Got.Lots.Num(); ++Index)
	{
		const FDreamCityLot& A = Got.Lots[Index];
		const FDreamCityLot& B = Built.Lots[Index];
		bSame = A.Id == B.Id && A.District == B.District && A.Polygon == B.Polygon && A.Grammar == B.Grammar && A.Values.OrderIndependentCompareEqual(B.Values);
	}
	TestTrue(FString::Printf(TEXT("the same %d lots in %d blocks, with the same districts, heights, grammars and reservations"), Built.Lots.Num(), Built.Blocks.Num()), bSame);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDctShapesTest, "DreamCity.City.Dct.ShapesClassesAndSplinesBecomeWhatTheySay",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDctShapesTest::RunTest(const FString& Parameters)
{
	FDctSplineTable Table;
	Table.Add(TEXT("/Game/Ring/Avenues"), FGuid(1, 1, 1, 1), { FVector(-15000, 500, 0), FVector(15000, 500, 0) });
	Table.Add(TEXT("/Game/Ring/Avenues"), FGuid(2, 2, 2, 2), { FVector(500, -15000, 0), FVector(500, 15000, 0) });
	const TCHAR* Source = TEXT(R"DCT(
city Ring(Seed = -3)
{
    Boundary = circle(Radius = 100m, Center = (10m, 20m), Segments = 8);
    Drive = Left;
    area Square = rect(Size = (40m, 20m));

    network {
        Avenues = splines("/Game/Ring/Avenues", Class = Avenue);
        Viaduct = line((-120m, 0m, 8m), (120m, 0m, 8m), Class = Avenue, Level = 1);
        Loop    = polygon((-30m, -30m), (30m, -30m), (30m, 30m), Class = Oneway);

        class Avenue { Width = 20m; Sidewalk = 3m; Lanes = 3; Median = 1m; Corner = 8m; Crossing = 4m; Priority = 4; Parking = 2.4m; }
        class Oneway { Lanes = (1, 0); }

        pipeline { Fuse(Tolerance = 30cm); }
    }

    landmark Gate {
        Footprint = polygon((60m, -5m, 2m), (70m, -5m, 1m), (70m, 5m, 1m), (60m, 5m, 1m));
        Grammar   = { Arch: 2, Tower: 1 };
        Height    = lot.area / 4m;
        Setback   = 3m;
    }

    district All {
        Fill  = none;
        Lots  = whole;
        Party = Shared;
    }
}
)DCT");
	const FDreamCityDctResult Result = DreamCity::Dct::Compile(Source, &Table);
	LogDiagnostics(*this, Result);
	TestEqual(TEXT("nothing to say"), Result.Diagnostics.Num(), 0);
	const FDreamCityDefinition& City = Result.City;
	TestEqual(TEXT("a negative seed"), City.Seed, static_cast<int64>(-3));
	TestFalse(TEXT("traffic keeps left"), City.bKeepRight);
	TestEqual(TEXT("fuse tolerance"), City.FuseTolerance, 30.0);
	if (!TestEqual(TEXT("the boundary, two avenues, the viaduct and the loop"), City.Roads.Num(), 5))
	{
		return false;
	}

	const FDreamCityRoad& Boundary = City.Roads[0];
	TestEqual(TEXT("the boundary is one"), Boundary.Kind, EDreamCityRoadKind::Boundary);
	TestTrue(TEXT("closed"), Boundary.bClosed);
	TestEqual(TEXT("eight segments"), Boundary.Points.Num(), 8);
	TestTrue(TEXT("starting east of the centre"), Boundary.Points[0].Equals(FVector(11000, 2000, 0), 1e-6));
	TestTrue(TEXT("and turning counter-clockwise"), Boundary.Points[2].Equals(FVector(1000, 12000, 0), 1e-6));
	TestEqual(TEXT("its source is its name's"), Boundary.Source, DreamCity::Dct::InlineGuid(TEXT("Boundary")));

	TestEqual(TEXT("the first avenue keeps its spline's GUID"), City.Roads[1].Source, FGuid(1, 1, 1, 1));
	TestEqual(TEXT("so does the second"), City.Roads[2].Source, FGuid(2, 2, 2, 2));
	TestEqual(TEXT("an avenue's width from its class"), City.Roads[1].Width, 2000.0);
	TestEqual(TEXT("and its sidewalk"), City.Roads[1].Sidewalk, 300.0);

	const FDreamCityRoad& Viaduct = City.Roads[3];
	TestEqual(TEXT("the viaduct's source is its name's"), Viaduct.Source, DreamCity::Dct::InlineGuid(TEXT("Viaduct")));
	TestEqual(TEXT("one level up"), Viaduct.Layer, 1);
	TestTrue(TEXT("eight metres high"), Viaduct.Points.Num() == 2 && Viaduct.Points[0].Z == 800.0);
	TestTrue(TEXT("the loop is closed"), City.Roads[4].bClosed && City.Roads[4].Points.Num() == 3);

	const TArray<FVector2D>* Square = City.Areas.Find(TEXT("Square"));
	TestTrue(TEXT("the square, counter-clockwise from its south-west corner"), Square && *Square == TArray<FVector2D>{ FVector2D(-2000, -1000), FVector2D(2000, -1000), FVector2D(2000, 1000), FVector2D(-2000, 1000) });

	if (TestEqual(TEXT("two classes"), City.Classes.Num(), 2))
	{
		const FDreamCityRoadClass& Avenue = City.Classes[0];
		TestTrue(TEXT("three lanes, the odd one forward"), Avenue.Street.ForwardLanes == 2 && Avenue.Street.BackwardLanes == 1);
		TestTrue(TEXT("median, corner, crossing and priority"), Avenue.Street.Median == 100 && Avenue.Street.CornerRadius == 800 && Avenue.Street.CrossingDepth == 400 && Avenue.Street.Rank == 4);
		TestEqual(TEXT("parking by the kerbs"), Avenue.Street.Parking, 240.0);
		TestEqual(TEXT("none where it is not said"), City.Classes[1].Street.Parking, 0.0);
		TestTrue(TEXT("one way"), City.Classes[1].Street.ForwardLanes == 1 && City.Classes[1].Street.BackwardLanes == 0);
	}
	if (TestEqual(TEXT("one landmark"), City.Landmarks.Num(), 1))
	{
		const FDreamCityLandmark& Gate = City.Landmarks[0];
		TestEqual(TEXT("its name"), Gate.Name, FName(TEXT("Gate")));
		TestTrue(TEXT("its footprint"), Gate.Footprint.Num() == 4 && Gate.Footprint[0] == FVector2D(6000, -500));
		TestEqual(TEXT("standing on its lowest point"), Gate.BaseZ, 100.0);
		TestEqual(TEXT("its setback"), Gate.Setback, 300.0);
		TestTrue(TEXT("its grammars"), Gate.Grammars.Num() == 2 && Gate.Grammars[0] == TPair<FName, double>(TEXT("Arch"), 2.0));
		TestTrue(TEXT("a height from its lot"), Gate.Height != INDEX_NONE);
	}
	if (TestEqual(TEXT("one district"), City.Districts.Num(), 1))
	{
		const FDreamCityDistrictRules& All = City.Districts[0];
		TestTrue(TEXT("no Where: the else district"), All.Where == INDEX_NONE);
		TestEqual(TEXT("no fill"), All.Fill.Kind, EDreamCityFillKind::None);
		TestTrue(TEXT("whole blocks, built against each other"), All.Lots.bWhole && All.Lots.bPartyWalls);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDctRoadOverridesTest, "DreamCity.City.Dct.ASplineSaysWhatItIsOverItsClass",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDctRoadOverridesTest::RunTest(const FString& Parameters)
{
	// Four streets read from one folder: the first gives itself everything, the second only another class, the third
	// nothing, the fourth only a level.
	FDctSplineTable Table;
	Table.Add(TEXT("Town/Streets"), FGuid(1, 1, 1, 1), { FVector(-10000, 0, 0), FVector(10000, 0, 0) });
	Table.Add(TEXT("Town/Streets"), FGuid(2, 2, 2, 2), { FVector(0, -10000, 0), FVector(0, 10000, 0) });
	Table.Add(TEXT("Town/Streets"), FGuid(3, 3, 3, 3), { FVector(-10000, 5000, 0), FVector(10000, 5000, 0) });
	Table.Add(TEXT("Town/Streets"), FGuid(4, 4, 4, 4), { FVector(-10000, -6000, 900), FVector(10000, -6000, 900) });
	TArray<FDreamCityDctSpline>& Streets = Table.Paths[TEXT("Town/Streets")];
	FDreamCityRoadOverrides& All = Streets[0].Road;
	All.bClass = true;
	All.Class = TEXT("Avenue");
	All.bWidth = true;
	All.Width = 1600;
	All.bSidewalk = true;
	All.Sidewalk = 450;
	All.bLanes = true;
	All.ForwardLanes = 2;
	All.BackwardLanes = 1;
	All.bMedian = true;
	All.Median = 120;
	Streets[1].Road.bClass = true;
	Streets[1].Road.Class = TEXT("Avenue");
	Streets[3].Road.bLevel = true;
	Streets[3].Road.Level = 1;
	const TCHAR* Source = TEXT(R"DCT(
city Town
{
    Boundary = rect(Size = (180m, 180m));

    network {
        Streets = splines("Town/Streets", Class = Street);

        class Street { Width = 7m;  Sidewalk = 2m; Lanes = 2; }
        class Avenue { Width = 14m; Sidewalk = 4m; Lanes = 4; Median = 2m; }
    }

    district All { Fill = none; Lots = whole; }
}
)DCT");
	const FDreamCityDctResult Result = DreamCity::Dct::Compile(Source, &Table);
	LogDiagnostics(*this, Result);
	TestEqual(TEXT("nothing to say"), Result.Diagnostics.Num(), 0);
	const FDreamCityDefinition& City = Result.City;
	if (!TestEqual(TEXT("the boundary and four streets"), City.Roads.Num(), 5))
	{
		return false;
	}
	const FDreamCityRoad& Own = City.Roads[1];
	TestEqual(TEXT("a spline's class over its statement's"), Own.Class, FName(TEXT("Avenue")));
	TestTrue(TEXT("and its own widths over the class's"), Own.Width == 1600.0 && Own.Sidewalk == 450.0 && Own.bOwnWidth && Own.bOwnSidewalk);
	TestTrue(TEXT("its own lanes and median"), Own.ForwardLanes == 2 && Own.BackwardLanes == 1 && Own.Median == 120.0);
	const FDreamCityRoad& Swapped = City.Roads[2];
	TestTrue(TEXT("another class brings its widths"), Swapped.Class == FName(TEXT("Avenue")) && Swapped.Width == 1400.0 && Swapped.Sidewalk == 400.0 && !Swapped.bOwnWidth);
	TestTrue(TEXT("and leaves lanes and median to it"), Swapped.ForwardLanes < 0 && Swapped.BackwardLanes < 0 && Swapped.Median < 0);
	const FDreamCityRoad& Plain = City.Roads[3];
	TestTrue(TEXT("a spline that says nothing is its statement's"), Plain.Class == FName(TEXT("Street")) && Plain.Width == 700.0 && Plain.Layer == 0 && Plain.ForwardLanes < 0);
	TestEqual(TEXT("a level of its own"), City.Roads[4].Layer, 1);

	// Laid out, the roads keep what they said: their widths over their class's, their lanes and median on every piece.
	const FDreamCityLayout Layout = DreamCity::BuildCity(City);
	int32 Pieces = 0;
	for (const FDreamCitySubEdge& SubEdge : Layout.Network.SubEdges)
	{
		// The first street is the only road 16 m wide, and the only one with lanes of its own.
		if (SubEdge.Width != 1600.0)
		{
			TestTrue(TEXT("no other road takes the first street's lanes"), SubEdge.ForwardLanes < 0 && SubEdge.Median < 0);
			continue;
		}
		++Pieces;
		TestTrue(TEXT("a piece of the first street keeps its sidewalk and class"), SubEdge.Sidewalk == 450.0 && SubEdge.Class == FName(TEXT("Avenue")));
		TestTrue(TEXT("and its lanes and median"), SubEdge.ForwardLanes == 2 && SubEdge.BackwardLanes == 1 && SubEdge.Median == 120.0);
	}
	TestTrue(TEXT("the first street is laid, in pieces"), Pieces >= 2);

	// A class the city does not declare is said where the spline is read.
	Streets[1].Road.Class = TEXT("Tram");
	const FDreamCityDctResult Unknown = DreamCity::Dct::Compile(Source, &Table);
	TestTrue(TEXT("an unknown class is an error at the statement reading the spline"), Unknown.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic)
	{
		return Diagnostic.Code == DreamCity::DctCodes::UnknownName && Diagnostic.Line == 7 && Diagnostic.Message.Contains(TEXT("Tram"));
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDctTensorFormsTest, "DreamCity.City.Dct.TensorFillsAndThePipelineBecomeWhatTheySay",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDctTensorFormsTest::RunTest(const FString& Parameters)
{
	FDctSplineTable Table;
	Table.Add(TEXT("/Game/River"), FGuid(3, 1, 4, 1), { FVector(-20000, 9000, 0), FVector(0, 11000, 0), FVector(20000, 9000, 0) });
	// The districts come first: a field may name a road the network declares after them.
	const TCHAR* Source = TEXT(R"DCT(
city Forms(Seed = 2)
{
    Boundary = rect(Size = (400m, 300m));
    area Park = polygon((10m, 10m), (60m, 10m), (60m, 60m));

    district Along { Where = block.x < 0m;   Fill = tensor(Field = Avenue, Spacing = 50m, Class = Lane); }
    district Round { Where = block.y < 0m;   Fill = tensor(Field = Park, Class = Lane); }
    district Coast { Where = block.x > 100m; Fill = tensor(Field = Boundary, Class = Lane); }
    district Bank  { Where = block.y > 100m; Fill = tensor(Field = spline("/Game/River"), Class = Lane); }
    district Shore { Where = block.y < -100m; Fill = tensor(Field = Canal, Class = Lane); }
    district Own   { Fill = tensor(Class = Lane); }

    network {
        Avenue = line((-200m, 0m), (200m, 0m), Class = Lane);
        Canal  = water(line((-200m, -120m), (200m, -140m)), Width = 20m);
        class Lane { Width = 8m; }
        pipeline {
            Fuse(Tolerance = 40cm, MinAngle = 12deg);
            RemoveLeaves(MinLength = 30m, Recursive = true);
            Spanning(Keep = { Lane });
            Thin(Method = Gabriel);
            Straighten(MaxTurn = 8deg, Damping = 0.25);
            Smooth(Iterations = 3, Strength = 0.4);
            JunctionSpacing(Min = 20m);
        }
    }
}
)DCT");
	const FDreamCityDctResult Result = DreamCity::Dct::Compile(Source, &Table);
	LogDiagnostics(*this, Result);
	TestEqual(TEXT("nothing to say"), Result.Diagnostics.Num(), 0);
	const FDreamCityDefinition& City = Result.City;
	if (!TestEqual(TEXT("six districts"), City.Districts.Num(), 6))
	{
		return false;
	}
	bool bTensors = true;
	for (const FDreamCityDistrictRules& District : City.Districts)
	{
		bTensors &= District.Fill.Kind == EDreamCityFillKind::Tensor && District.Fill.Tensor.Class == TEXT("Lane");
	}
	TestTrue(TEXT("every district lays a tensor fill of lanes"), bTensors);
	const FDreamCityTensorSettings& Along = City.Districts[0].Fill.Tensor;
	TestEqual(TEXT("its spacing"), Along.Spacing, 5000.0);
	TestTrue(TEXT("a field along the avenue, declared after it"), Along.Field == TArray<TArray<FVector2D>>{ { FVector2D(-20000, 0), FVector2D(20000, 0) } });
	TestEqual(TEXT("the spacing it is given unless one is named"), City.Districts[1].Fill.Tensor.Spacing, FDreamCityTensorSettings().Spacing);
	TestTrue(TEXT("a field round the park, closed"), City.Districts[1].Fill.Tensor.Field.Num() == 1 && City.Districts[1].Fill.Tensor.Field[0].Num() == 4
		&& City.Districts[1].Fill.Tensor.Field[0][0] == City.Districts[1].Fill.Tensor.Field[0].Last());
	TestTrue(TEXT("a field along the boundary, closed"), City.Districts[2].Fill.Tensor.Field.Num() == 1 && City.Districts[2].Fill.Tensor.Field[0].Num() == 5);
	TestTrue(TEXT("a field along the river's spline"), City.Districts[3].Fill.Tensor.Field == TArray<TArray<FVector2D>>{ { FVector2D(-20000, 9000), FVector2D(0, 11000), FVector2D(20000, 9000) } });
	TestTrue(TEXT("a field along the canal's middle"), City.Districts[4].Fill.Tensor.Field == TArray<TArray<FVector2D>>{ { FVector2D(-20000, -12000), FVector2D(20000, -14000) } });
	TestTrue(TEXT("no field named: the block's own roads"), City.Districts[5].Fill.Tensor.Field.IsEmpty());

	TestEqual(TEXT("fuse tolerance"), City.FuseTolerance, 40.0);
	const TArray<FDreamCityPipelineStep>& Steps = City.Pipeline.Steps;
	if (!TestEqual(TEXT("seven operators"), Steps.Num(), 7))
	{
		return false;
	}
	TestTrue(TEXT("Fuse's MinAngle, where Fuse stands"), Steps[0].Op == EDreamCityPipelineOp::MinAngle && FMath::IsNearlyEqual(Steps[0].MinAngle, FMath::DegreesToRadians(12.0)));
	TestTrue(TEXT("RemoveLeaves"), Steps[1].Op == EDreamCityPipelineOp::RemoveLeaves && Steps[1].MinLength == 3000.0 && Steps[1].bRecursive);
	TestTrue(TEXT("Spanning, keeping lanes"), Steps[2].Op == EDreamCityPipelineOp::Spanning && Steps[2].Keep == TArray<FName>{ TEXT("Lane") });
	TestTrue(TEXT("Thin"), Steps[3].Op == EDreamCityPipelineOp::Thin);
	TestTrue(TEXT("Straighten"), Steps[4].Op == EDreamCityPipelineOp::Straighten && FMath::IsNearlyEqual(Steps[4].MaxTurn, FMath::DegreesToRadians(8.0)) && Steps[4].Damping == 0.25);
	TestTrue(TEXT("Smooth"), Steps[5].Op == EDreamCityPipelineOp::Smooth && Steps[5].Iterations == 3 && Steps[5].Strength == 0.4);
	TestTrue(TEXT("JunctionSpacing"), Steps[6].Op == EDreamCityPipelineOp::JunctionSpacing && Steps[6].MinSpacing == 2000.0);
	return true;
}
}

namespace DreamCityDctTests
{
	/** A city with nothing in it but a pipeline of the steps given. */
	FDreamCityDctResult CompilePipeline(const TCHAR* Steps)
	{
		const FString Source = FString::Printf(TEXT(R"DCT(
city Fit(Seed = 1)
{
    Boundary = rect(Size = (200m, 200m));
    network {
        class Lane { Width = 6m; }
        pipeline { %s }
    }
    district All { Fill = grid(Cell = (40m, 30m), Class = Lane); }
}
)DCT"), Steps);
		return DreamCity::Dct::Compile(Source);
	}
}

namespace DreamCityDctTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDctJunctionRoomTest, "DreamCity.City.Dct.JunctionRoomBecomesWhatItSays",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDctJunctionRoomTest::RunTest(const FString& Parameters)
{
	const FDreamCityDctResult Given = CompilePipeline(TEXT("JunctionRoom(Slack = 30cm);"));
	LogDiagnostics(*this, Given);
	TestEqual(TEXT("nothing to say"), Given.Diagnostics.Num(), 0);
	if (TestEqual(TEXT("one operator"), Given.City.Pipeline.Steps.Num(), 1))
	{
		TestTrue(TEXT("JunctionRoom, as given"), Given.City.Pipeline.Steps[0].Op == EDreamCityPipelineOp::JunctionRoom && Given.City.Pipeline.Steps[0].Slack == 30.0);
	}

	// Left out, its Slack is the one a step has without being told, and it leaves roads drawn by hand as they are.
	const FDreamCityDctResult Plain = CompilePipeline(TEXT("JunctionRoom();"));
	if (TestEqual(TEXT("one operator, with nothing said"), Plain.City.Pipeline.Steps.Num(), 1))
	{
		TestEqual(TEXT("its Slack"), Plain.City.Pipeline.Steps[0].Slack, FDreamCityPipelineStep().Slack);
		TestFalse(TEXT("not told Hand"), Plain.City.Pipeline.Steps[0].bHand);
	}

	// Told Hand, it and the two others that may be tidy roads drawn by hand too.
	const FDreamCityDctResult Hand = CompilePipeline(TEXT("Realign(MinAngle = 30deg, Hand = true); JunctionSpacing(Min = 25m, Hand = true); JunctionRoom(Hand = true);"));
	LogDiagnostics(*this, Hand);
	if (TestEqual(TEXT("three operators told Hand"), Hand.City.Pipeline.Steps.Num(), 3))
	{
		TestTrue(TEXT("Realign"), Hand.City.Pipeline.Steps[0].Op == EDreamCityPipelineOp::Realign && Hand.City.Pipeline.Steps[0].bHand);
		TestTrue(TEXT("JunctionSpacing"), Hand.City.Pipeline.Steps[1].Op == EDreamCityPipelineOp::JunctionSpacing && Hand.City.Pipeline.Steps[1].bHand
			&& Hand.City.Pipeline.Steps[1].MinSpacing == 2500.0);
		TestTrue(TEXT("JunctionRoom"), Hand.City.Pipeline.Steps[2].Op == EDreamCityPipelineOp::JunctionRoom && Hand.City.Pipeline.Steps[2].bHand);
	}
	TestTrue(TEXT("Hand is a yes or a no"), CompilePipeline(TEXT("JunctionRoom(Hand = 3m);")).HasErrors());

	const FDreamCityDctResult Wrong = CompilePipeline(TEXT("JunctionRoom(Reach = 5m);"));
	TestEqual(TEXT("an argument it does not take is an error"), Wrong.Diagnostics.Num(), 1);
	TestTrue(TEXT("and the operator is not made"), Wrong.City.Pipeline.Steps.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDctPatchworkRoomTest, "DreamCity.City.Dct.APatchworkKeepsRoomByItsRoadsUnlessItSaysNot",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDctPatchworkRoomTest::RunTest(const FString& Parameters)
{
	// A patchwork keeps the room its roads need beside the block's own (Fills.md, Patchwork) whether it says so or not, and
	// draws its borders as it always did only told Room = false.
	const auto Room = [this](const TCHAR* Arguments, bool& bOutRoom)
	{
		const FDreamCityDctResult Compiled = DreamCity::Dct::Compile(FString::Printf(TEXT(R"DCT(city Quarters(Seed = 1)
{
    Boundary = rect(Size = (400m, 400m));
    network { class Collector { Width = 12m; Sidewalk = 3m; } }
    district Quarter { Fill = patchwork(Size = 150m, Class = Collector%s); }
}
)DCT"), Arguments));
		LogDiagnostics(*this, Compiled);
		if (Compiled.HasErrors() || Compiled.City.Districts.IsEmpty())
		{
			return false;
		}
		bOutRoom = Compiled.City.Districts[0].Fill.Patchwork.bRoom;
		return true;
	};
	bool bUnsaid = false;
	bool bTold = false;
	bool bNot = true;
	TestTrue(TEXT("said nothing of, it keeps room"), Room(TEXT(""), bUnsaid) && bUnsaid);
	TestTrue(TEXT("told to, it keeps room"), Room(TEXT(", Room = true"), bTold) && bTold);
	TestTrue(TEXT("told Room = false, it does not"), Room(TEXT(", Room = false"), bNot) && !bNot);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDctConformTest, "DreamCity.City.Dct.ConformBecomesWhatItSays",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDctConformTest::RunTest(const FString& Parameters)
{
	const FDreamCityDctResult Given = CompilePipeline(TEXT("Conform(MinAngle = 35deg, MaxTurn = 5deg, Reach = 25m, Clearance = 12m, Stub = 4m);"));
	LogDiagnostics(*this, Given);
	TestEqual(TEXT("nothing to say"), Given.Diagnostics.Num(), 0);
	if (!TestEqual(TEXT("one operator"), Given.City.Pipeline.Steps.Num(), 1))
	{
		return false;
	}
	const FDreamCityPipelineStep& Conform = Given.City.Pipeline.Steps[0];
	TestTrue(TEXT("Conform, as given"), Conform.Op == EDreamCityPipelineOp::Conform && FMath::IsNearlyEqual(Conform.MinAngle, FMath::DegreesToRadians(35.0))
		&& FMath::IsNearlyEqual(Conform.MaxTurn, FMath::DegreesToRadians(5.0)) && Conform.Reach == 2500.0 && Conform.Clearance == 1200.0 && Conform.MinLength == 400.0);

	// Left out, each takes what the step that runs unless a city names it has.
	const FDreamCityDctResult Plain = CompilePipeline(TEXT("Conform();"));
	if (TestEqual(TEXT("one operator, with nothing said"), Plain.City.Pipeline.Steps.Num(), 1))
	{
		const FDreamCityPipelineStep Defaults = DreamCity::DefaultConform();
		const FDreamCityPipelineStep& Said = Plain.City.Pipeline.Steps[0];
		TestTrue(TEXT("it has the defaults"), Said.MinAngle == Defaults.MinAngle && Said.MaxTurn == Defaults.MaxTurn && Said.Reach == Defaults.Reach && Said.Clearance == Defaults.Clearance
			&& Said.MinLength == Defaults.MinLength);
	}

	const FDreamCityDctResult Wrong = CompilePipeline(TEXT("Conform(MinAngle = 120deg);"));
	TestEqual(TEXT("an angle past 90 degrees is an error"), Wrong.Diagnostics.Num(), 1);
	TestTrue(TEXT("and the operator is not made"), Wrong.City.Pipeline.Steps.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDctTensorCityTest, "DreamCity.City.Dct.ACityOfTensorFillsBuildsTheSameEveryTime",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDctTensorCityTest::RunTest(const FString& Parameters)
{
	// A ring avenue joined to the boundary east and west; every block laid out along the ring, then refined.
	const TCHAR* Source = TEXT(R"DCT(
city Bend(Seed = 5)
{
    Boundary = polygon((-250m, -250m), (250m, -250m), (250m, 250m), (-250m, 250m));

    network {
        Ring = circle(Radius = 120m, Segments = 48, Class = Avenue);
        East = line((120m, 0m), (260m, 0m), Class = Avenue);
        West = line((-260m, 0m), (-120m, 0m), Class = Avenue);
        class Avenue { Width = 16m; Sidewalk = 3m; Priority = 3; }
        class Lane   { Width = 7m;  Sidewalk = 2m; Priority = 1; }
        pipeline {
            Fuse(MinAngle = 15deg);
            JunctionSpacing(Min = 12m);
            RemoveLeaves(MinLength = 30m, Recursive = true);
            Straighten(MaxTurn = 10deg, Damping = 0.5);
        }
    }

    district Town {
        Fill    = tensor(Field = Ring, Spacing = 45m, Class = Lane);
        Lots    = subdivide(Frontage = 10m .. 16m, MaxDepth = 25m);
        Height  = 10m;
        Grammar = House;
    }
}
)DCT");
	FDreamCityDctResult Result = DreamCity::Dct::Compile(Source);
	LogDiagnostics(*this, Result);
	TestEqual(TEXT("nothing to say"), Result.Diagnostics.Num(), 0);
	if (Result.HasErrors())
	{
		return false;
	}
	Result.City.bRecordRecipes = true;
	const FDreamCityLayout City = DreamCity::BuildCity(Result.City);
	TestFalse(TEXT("it builds"), City.HasErrors());
	for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
	{
		AddInfo(Diagnostic.ToString());
	}
	int32 Streets = 0;
	for (const FDreamCityParentEdge& Parent : City.Network.ParentEdges)
	{
		const FDreamCityIdentityRecord* Record = City.Identities.FindByPredicate([&Parent](const FDreamCityIdentityRecord& Each) { return Each.Id == Parent.Id; });
		Streets += Record && Record->Recipe.Contains(TEXT("tensor")) ? 1 : 0;
	}
	AddInfo(FString::Printf(TEXT("%d tensor streets, %d blocks, %d lots"), Streets, City.Blocks.Num(), City.Lots.Num()));
	TestTrue(FString::Printf(TEXT("the tensor fill lays streets (%d)"), Streets), Streets >= 10);
	TestTrue(FString::Printf(TEXT("and the blocks they close are cut into lots (%d)"), City.Lots.Num()), City.Lots.Num() >= 40);
	const FString First = LayoutToJson(City, 0);
	const FString Again = LayoutToJson(DreamCity::BuildCity(Result.City), 0);
	TestTrue(FString::Printf(TEXT("the same to the bit every time (%s)"), *FirstDifference(First, Again)), First == Again);
	DrawLayout(*this, TEXT("City_Tensor"), City);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDctDemoTest, "DreamCity.City.Dct.TheProposalsCircularCityCompilesAndBuilds",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDctDemoTest::RunTest(const FString& Parameters)
{
	const FDctSplineTable Table = DemoSplines();
	const FDreamCityDctResult Result = DreamCity::Dct::Compile(DemoCircularSource(), &Table);
	LogDiagnostics(*this, Result);
	TestFalse(TEXT("no errors"), Result.HasErrors());
	TestEqual(TEXT("two imports recorded"), Result.Imports.Num(), 2);
	TestTrue(FString::Printf(TEXT("what it says that is not built yet is left out, with a warning each (%d)"), Result.Diagnostics.Num()),
		Result.Diagnostics.Num() == 2 && !Result.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic)
	{
		return Diagnostic.Code != DreamCity::DctCodes::NotSupported && Diagnostic.Code != DreamCity::DctCodes::ImportNotResolved;
	}));
	const FDreamCityDistrictRules* CoreRules = Result.City.Districts.FindByPredicate([](const FDreamCityDistrictRules& District) { return District.Name == TEXT("Core"); });
	const FDreamCityDistrictRules* FringeRules = Result.City.Districts.FindByPredicate([](const FDreamCityDistrictRules& District) { return District.Name == TEXT("Fringe"); });
	if (TestNotNull(TEXT("the core's rules"), CoreRules) && TestNotNull(TEXT("the fringe's rules"), FringeRules))
	{
		TestTrue(TEXT("the core's lots: at most 1200 m2, inner land merged"), CoreRules->Lots.MaxArea == 1200.0 * 10000.0 && CoreRules->Lots.Inner == EDreamCityInnerLand::Merge);
		TestTrue(TEXT("the fringe's: at most 400 m2, flag lots 3 m wide, courtyards"), FringeRules->Lots.MaxArea == 400.0 * 10000.0 && FringeRules->Lots.Flag == 300.0
			&& FringeRules->Lots.Inner == EDreamCityInnerLand::Courtyard);
	}
	TestEqual(TEXT("its pipeline: MinAngle, RemoveLeaves, Straighten, JunctionSpacing"), Result.City.Pipeline.Steps.Num(), 4);
	if (Result.HasErrors())
	{
		return false;
	}

	const FDreamCityLayout City = DreamCity::BuildCity(Result.City);
	TestFalse(TEXT("it builds"), City.HasErrors());
	const FDreamCityId Id = DreamCity::CityId(TEXT("Demo_Circular1km"));
	int32 Core = 0;
	int32 Fringe = 0;
	int32 Plazas = 0;
	int32 Parks = 0;
	int32 CoreFar = 0;
	for (const FDreamCityLot& Lot : City.Lots)
	{
		const bool bReserved = Lot.Values.FindRef(DreamCity::LotValues::Reserved) == 1.0;
		if (Lot.District == DreamCity::DistrictId(Id, TEXT("Core")))
		{
			++Core;
			Plazas += bReserved && Lot.Grammar == TEXT("Plaza") ? 1 : 0;
			// A core quarter's site lies within 60 m of an arterial; its lots stay within a quarter's reach of that.
			FVector2D Centre = FVector2D::ZeroVector;
			for (const FVector2D& Point : Lot.Polygon)
			{
				Centre += Point / Lot.Polygon.Num();
			}
			CoreFar += FMath::Min(FMath::Abs(Centre.Y - 6000.0 * FMath::Sin(Centre.X / 30000.0)), FMath::Abs(Centre.X + 8000.0 - 5000.0 * FMath::Sin(Centre.Y / 22000.0))) > 6000.0 + 12000.0 ? 1 : 0;
		}
		else if (Lot.District == DreamCity::DistrictId(Id, TEXT("Fringe")))
		{
			++Fringe;
			Parks += bReserved && Lot.Grammar == TEXT("Park") ? 1 : 0;
		}
	}
	AddInfo(FString::Printf(TEXT("%d lots: %d in the core, %d in the fringe"), City.Lots.Num(), Core, Fringe));
	// How many lots its few core blocks are cut into turns on where the fills' streets fall, to the micron: 45 of them since
	// the city is laid out from its points to a micron, 64 before.
	TestTrue(FString::Printf(TEXT("the core has lots (%d) and plazas (%d)"), Core, Plazas), Core > 30 && Plazas > 0);
	TestTrue(FString::Printf(TEXT("the fringe has lots (%d) and parks (%d)"), Fringe, Parks), Fringe > 100 && Parks > 0);
	// A block that two quarters' streets no longer part -- a street a fill laid leaves along an arterial or at a sharp angle goes --
	// takes the district of the nearer site, so a few core lots reach a little past a quarter.
	TestTrue(FString::Printf(TEXT("hardly a core lot far from the arterials (%d of %d)"), CoreFar, Core), CoreFar * 20 <= Core);
	const int32 Tower = City.FindLot(DreamCity::LandmarkId(Id, TEXT("MainTower")));
	TestTrue(TEXT("the main tower stands on its lot, 240 m high"), Tower != INDEX_NONE && City.Lots[Tower].Grammar == TEXT("NY_Tower")
		&& City.Lots[Tower].Values.FindRef(DreamCity::LotValues::Height) == 24000.0);
	DrawLayout(*this, TEXT("City_DemoCircular"), City);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDctProfileTest, "DreamCity.City.Dct.AClassKeepsTheProfileItNames",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDctProfileTest::RunTest(const FString& Parameters)
{
	const FDreamCityDctResult Result = DreamCity::Dct::Compile(TEXT(R"DCT(
city Profiled
{
    Boundary = rect(Size = (200m, 200m));
    network {
        Main = line((-120m, 0m), (120m, 0m), Class = Avenue);
        class Avenue { Width = 20m; Sidewalk = 3m; Profile = Road_City; }
        class Lane   { Width = 6m; }
    }
    district All { Fill = grid(Cell = (50m, 40m), Class = Lane); }
}
)DCT"));
	LogDiagnostics(*this, Result);
	TestEqual(TEXT("nothing to say: the profile is read, not left out"), Result.Diagnostics.Num(), 0);
	if (!TestEqual(TEXT("two classes"), Result.City.Classes.Num(), 2))
	{
		return false;
	}
	TestEqual(TEXT("the avenue keeps the profile it names"), Result.City.Classes[0].Profile, FName(TEXT("Road_City")));
	TestTrue(TEXT("and its widths"), Result.City.Classes[0].Width == 2000.0 && Result.City.Classes[0].Sidewalk == 300.0);
	TestTrue(TEXT("the lane names none"), Result.City.Classes[1].Profile.IsNone());

	// The roads are drawn from the widths as before: a profile dresses them, and changes nothing in the layout.
	FDreamCityDefinition Bare = Result.City;
	Bare.Classes[0].Profile = NAME_None;
	const FString With = LayoutToJson(DreamCity::BuildCity(Result.City), 0);
	const FString Without = LayoutToJson(DreamCity::BuildCity(Bare), 0);
	TestTrue(FString::Printf(TEXT("the same layout with or without it (%s)"), *FirstDifference(With, Without)), With == Without);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDctProblemsTest, "DreamCity.City.Dct.ProblemsAreReportedWhereTheyAre",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDctProblemsTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::DctCodes;
	constexpr EDreamCityDiagnosticSeverity Error = EDreamCityDiagnosticSeverity::Error;
	constexpr EDreamCityDiagnosticSeverity Warning = EDreamCityDiagnosticSeverity::Warning;
	const FProblem Problems[] =
	{
		{ TEXT("city A {\n}\n$"), UnknownCharacter, 3, 1, Error },
		{ TEXT("city A(Seed = 3km) {}"), BadNumber, 1, 16, Error },
		{ TEXT("city A {\n  Ground = Flat\n}"), Expected, 3, 1, Error },
		{ TEXT("// nothing\n"), NoCity, 1, 1, Error },
		{ TEXT("city A {}\ncity B {}"), NoCity, 2, 1, Error },
		{ TEXT("city A {\n  Weather = Rain;\n}"), UnknownArgument, 2, 3, Error },
		{ TEXT("city A {\n  Ground = Flat;\n  Ground = Flat;\n}"), DuplicateArgument, 3, 3, Error },
		{ TEXT("city A {\n  district D { }\n  district D { }\n}"), DuplicateName, 3, 12, Error },
		{ TEXT("city A {\n  network { class Road { } }\n  district D { Fill = grid(Class = Street); }\n}"), UnknownName, 3, 36, Error },
		{ TEXT("city A {\n  network { class T { Width = 8m; Lanes = (1, 1); Parking = 3m; } }\n}"), WrongArgument, 2, 61, Error },
		{ TEXT("city A {\n  network { class T { Parking = -1m; } }\n}"), WrongArgument, 2, 33, Error },
		{ TEXT("city A {\n  district D { Fill = grid(Cell = (60m, 90m)); }\n}"), MissingArgument, 2, 23, Error },
		{ TEXT("city A {\n  district D { Where = block.area > 30m; }\n}"), Dimension, 2, 35, Error },
		{ TEXT("city A {\n  district D { Where = block.area; }\n}"), Dimension, 2, 24, Error },
		{ TEXT("city A {\n  district D { Where = lot.area > 30m2; }\n}"), NotHere, 2, 24, Error },
		{ TEXT("city A {\n  district D { Height = block.x > 3m; }\n}"), Dimension, 2, 33, Error },
		{ TEXT("city A {\n  network { class R { Width = noise(10m); } }\n}"), NotHere, 2, 31, Error },
		{ TEXT("city A {\n  district D { Reserve = { Park: 0.5 }; }\n}"), WrongArgument, 2, 34, Error },
		{ TEXT("city A {\n  district D { Where = else && block.x > 0; }\n}"), WrongArgument, 2, 24, Error },
		{ TEXT("city A {\n  district D { Where = dist(Canal) < 10m; }\n}"), UnknownName, 2, 29, Error },
		{ TEXT("city A {\n  Boundary = spline(\"/Game/Edge\");\n}"), SplineNotFound, 2, 21, Error },
		{ TEXT("city A {\n  area Q = polygon((0m, 0m), (1m, 0m));\n}"), BadShape, 2, 12, Error },
		{ TEXT("city A {\n  district D { Where = else; }\n  district E { }\n}"), Unreachable, 3, 3, Warning },
		{ TEXT("city A {\n  landmark T { Grammar = X; }\n}"), MissingArgument, 2, 3, Error },
		{ TEXT("city A {\n  landmark T { Footprint = rect(Size = (10m, 10m)); Color = Red; }\n}"), UnknownArgument, 2, 53, Error },
		{ TEXT("city A {\n  landmark T { Footprint = line((0m, 0m), (9m, 0m)); }\n}"), BadShape, 2, 28, Error },
		{ TEXT("city A {\n  district D { Fill = tensor(Spacing = 60m); }\n}"), MissingArgument, 2, 23, Error },
		{ TEXT("city A {\n  district D { Fill = fields(Size = 40m); }\n}"), MissingArgument, 2, 23, Error },
		{ TEXT("city A {\n  network { class T { } }\n  district D { Fill = fields(Size = 5m, Class = T); }\n}"), WrongArgument, 3, 30, Error },
		{ TEXT("city A {\n  network { class T { } }\n  district D { Fill = fields(Class = T); Lots = whole; }\n}"), NotHere, 3, 42, Warning },
		{ TEXT("city A {\n  district D { Where = follow(X) > 0deg; }\n}"), NotHere, 2, 24, Error },
		{ TEXT("city A {\n  district D { Where = highest() > 0.5; }\n}"), WrongArgument, 2, 24, Error },
		{ TEXT("city A {\n  network { class L { } }\n  district D { Fill = grid(Turn = follow(Nowhere), Class = L); }\n}"), UnknownName, 3, 42, Error },
		{ TEXT("city A {\n  district D { Height = every(3m); }\n}"), WrongArgument, 2, 25, Error },
		{ TEXT("city A {\n  district D { Height = palette(A); }\n}"), WrongArgument, 2, 25, Error },
		{ TEXT("city A {\n  network { class L { } }\n  district D { Fill = tensor(Field = Canal, Class = L); }\n}"), UnknownName, 3, 38, Error },
		{ TEXT("city A {\n  network { class L { } }\n  district D { Fill = tensor(Field = 3m, Class = L); }\n}"), WrongArgument, 3, 38, Error },
		{ TEXT("city A {\n  network { class L { } }\n  district D { Fill = tensor(Field = Boundary, Class = L); }\n}"), UnknownName, 3, 38, Error },
		{ TEXT("city A {\n  network { class L { } }\n  district D { Fill = tensor(Spacing = 2m, Class = L); }\n}"), WrongArgument, 3, 30, Error },
		{ TEXT("city A {\n  network { pipeline { RemoveLeaves(Recursive = 3); } }\n}"), WrongArgument, 2, 49, Error },
		{ TEXT("city A {\n  network { pipeline { Thin(Method = Delaunay); } }\n}"), WrongArgument, 2, 29, Error },
		{ TEXT("city A {\n  network { pipeline { JunctionSpacing(); } }\n}"), MissingArgument, 2, 24, Error },
		{ TEXT("city A {\n  network { class L { } pipeline { Spanning(Keep = Street); } }\n}"), UnknownName, 2, 52, Error },
		{ TEXT("city A {\n  network { class L { } pipeline { Spanning(Keep = { L: 2 }); } }\n}"), WrongArgument, 2, 54, Error },
		{ TEXT("city A {\n  network { class L { } pipeline { Spanning(Keep = 3m); } }\n}"), WrongArgument, 2, 52, Error },
		{ TEXT("city A {\n  network { pipeline { Smooth(Iterations = 0); } }\n}"), WrongArgument, 2, 44, Error },
		{ TEXT("city A {\n  network { pipeline { Straighten(MaxTurn = 60deg); } }\n}"), WrongArgument, 2, 35, Error },
		{ TEXT("city A {\n  network { pipeline { Fuse(MinAngle = 3m); } }\n}"), Dimension, 2, 40, Error },
		{ TEXT("city A {\n  network { class L { Profile = 3m; } }\n}"), WrongArgument, 2, 33, Error },
		{ TEXT("city A {\n  network { transit { class M { } L = splines(\"Rails\", Class = M); } }\n}"), WrongArgument, 2, 39, Error },
		{ TEXT("city A {\n  network { transit { L = circle(Radius = 50m, Class = Q, Level = 1); } }\n}"), UnknownName, 2, 56, Error },
		{ TEXT("city A {\n  network { transit { class M { Width = 2m; } } }\n}"), WrongArgument, 2, 29, Error },
		{ TEXT("city A {\n  network { transit { class M { Tracks = 3; } } }\n}"), WrongArgument, 2, 42, Error },
		{ TEXT("city A {\n  network { transit { class M { Wheels = 2; } } }\n}"), UnknownArgument, 2, 33, Error },
		{ TEXT("city A {\n  network { transit { class M { } L = circle(Radius = 50m, Class = M, Level = 1); station S { At = 10%; } } }\n}"), MissingArgument, 2, 83, Error },
		{ TEXT("city A {\n  network { transit { class M { } L = circle(Radius = 50m, Class = M, Level = 1); station S { Line = L; At = 10%; Near = (1m, 2m); } } }\n}"), WrongArgument, 2, 83, Error },
		{ TEXT("city A {\n  network { transit { class M { } L = circle(Radius = 50m, Class = M, Level = 1); station S { Line = L; At = 150%; } } }\n}"), WrongArgument, 2, 110, Error },
		{ TEXT("city A {\n  network { transit { class M { } L = circle(Radius = 50m, Class = M, Level = 1); station S { Line = X; At = 10%; } } }\n}"), UnknownName, 2, 102, Error },
		{ TEXT("city A {\n  network { transit { } transit { } }\n}"), DuplicateName, 2, 25, Error },
	};
	for (const FProblem& Problem : Problems)
	{
		const FDreamCityDctResult Result = DreamCity::Dct::Compile(Problem.Source);
		const FDreamCityDiagnostic* Found = Result.Diagnostics.FindByPredicate([&Problem](const FDreamCityDiagnostic& Diagnostic)
		{
			return Diagnostic.Code == Problem.Code && Diagnostic.Line == Problem.Line && Diagnostic.Column == Problem.Column;
		});
		const FString Source = FString(Problem.Source).Replace(TEXT("\n"), TEXT(" | "));
		if (!TestNotNull(FString::Printf(TEXT("%s at %d:%d in: %s"), Problem.Code, Problem.Line, Problem.Column, *Source), Found))
		{
			LogDiagnostics(*this, Result);
			continue;
		}
		TestEqual(FString::Printf(TEXT("%s's severity in: %s (%s)"), Problem.Code, *Source, *Found->Message), Found->Severity, Problem.Severity);
	}
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
