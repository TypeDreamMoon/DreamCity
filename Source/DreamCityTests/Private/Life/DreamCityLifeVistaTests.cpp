// Copyright DreamMoon. All Rights Reserved.

// How conspicuous a place is (vista): the frontage across a T, seen down the street that ends there, reads the length of
// that street's straight run; a street's side, and across a junction a street goes straight on through,
// nothing; a corner of a junction half the longest run that comes to it. A grammar of open ground or of yards reads vista and
// near.* where its scope stands; a building's grammar reads them as nothing near, and the city says why.

#include "DreamCityCity.h"
#include "DreamCityDctCodes.h"
#include "DreamCityGrammarVM.h"
#include "DreamCityNodes.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLifeVistaTests
{
	/** A street west to east with a side street 150 m long ending on it from the north at x = 0, and a street crossing it
	 *  straight at x = 100 m; lots of boxes round them. */
	const TCHAR* const Seen = TEXT(R"DCT(import "@dreamcity/grammars/Box.dcg";

city Seen(Seed = 5)
{
    Boundary = rect(Size = (400m, 400m));

    network {
        Main  = line((-200m, 0m), (200m, 0m), Class = Road);
        Side  = line((0m, 0m), (0m, 150m), Class = Road);
        Cross = line((100m, -200m), (100m, 200m), Class = Road);
        class Road { Width = 10m; Sidewalk = 3m; Lanes = (1, 1); Corner = 4m; }
    }

    district All {
        Lots    = subdivide(Frontage = 10m .. 16m, MaxDepth = 20m, MinArea = 60m2);
        Height  = 9m;
        Grammar = Box;
    }
}
)DCT");

	/** A city whose lots are built with a grammar that reads near.*. */
	const TCHAR* const Reading = TEXT(R"DCT(import "@dreamcity/grammars/Box.dcg";
import "@dreamcity/grammars/Reads.dcg";

city Reading(Seed = 5)
{
    Boundary     = rect(Size = (200m, 150m), Center = (100m, 75m));
    PlazaGrammar = Square;

    network {
        Main = line((-10m, 75m), (210m, 75m), Class = Road);
        class Road { Width = 10m; Sidewalk = 2m; }
    }

    district All {
        Lots    = subdivide(Frontage = 10m .. 16m, MaxDepth = 20m, MinArea = 60m2);
        Height  = 9m;
        Grammar = Reads;
    }
}
)DCT");

	const TCHAR* const Reads = TEXT(R"DCG(grammar Reads(Kit = "@dreamcity/kits/Box")
{
    Lot when near.door < 5m -> extrude(lot.height) Mass
    Lot  -> extrude(lot.height) Mass
    Mass -> comp(Faces) { Front: Wall  Side: Wall  Back: Wall  Top: Roof }
    Wall -> mesh(Kit.Panel, Fit = Stretch)
    Roof -> poly(Material = "/Game/M_Roof")
}

grammar Square(Kit = "@dreamcity/kits/Box")
{
    Lot when near.stop < 30m -> Seat
    Lot  -> nil
    Seat -> mesh(Kit.Panel, Fit = Center)
}
)DCG");

	/** A strip of ground 10 m along X in cells of 2 m, each marked where near.door and vista say. */
	const TCHAR* const Ground = TEXT(R"DCG(
grammar Ground
{
    Lot  -> split(X) "[Cell]*"
    Cell(Size = 2m) -> Near Seen
    Near when near.door < 3m -> point("near")
    Near -> nil
    Seen when vista > 7m -> point("seen")
    Seen -> nil
}
)DCG");

	/** A door at the origin on the ground's layer, and vista its place's X. */
	class FStandIn final : public IDreamCityNodes
	{
	public:
		virtual double Near(const EDreamCityNear What, const FVector& Point, const int32 Layer) const override
		{
			return What == EDreamCityNear::Door && Layer == 0 ? FVector2D(Point).Size() : DreamCity::NearReach;
		}

		virtual double Vista(const FVector& Point, const int32 Layer) const override
		{
			return Layer == 0 ? Point.X : 0.0;
		}
	};

	/** The most vista reads along From to To, every metre. */
	double MostAlong(const FDreamCityNodes& Nodes, const FVector& From, const FVector& To)
	{
		double Most = 0.0;
		const int32 Steps = FMath::CeilToInt32(FVector::Dist(From, To) / 100.0);
		for (int32 Step = 0; Step <= Steps; ++Step)
		{
			Most = FMath::Max(Most, Nodes.Vista(FMath::Lerp(From, To, Steps > 0 ? double(Step) / Steps : 0.0), 0));
		}
		return Most;
	}
}

using namespace DreamCityLifeVistaTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVistaTest, "DreamCity.Life.Vista.TheEndOfAStreetIsSeenAndItsSidesAreNot",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityVistaTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	Files.Texts.Add(TEXT("Cities/Seen.dct"), Seen);
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Seen.dct"), DreamCityTests::SmallSources(Files));
	if (!TestFalse(TEXT("the city compiles"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	TestTrue(FString::Printf(TEXT("it has lots (%d)"), Built.Layout.Lots.Num()), Built.Layout.Lots.Num() > 20);
	const FDreamCityNodes Ends(Built.Layout, City.Definition.bKeepRight);
	// The side street's whole length looks south across the T.
	const double AcrossTheT = MostAlong(Ends, FVector(0.0, -500.0, 0.0), FVector(0.0, -6000.0, 0.0));
	TestTrue(FString::Printf(TEXT("across the T, the side street's run (%.0f cm)"), AcrossTheT), FMath::IsNearlyEqual(AcrossTheT, 15000.0, 1.0));
	// The main street's side away from the junctions, and across the junction the cross street goes straight on through.
	TestEqual(TEXT("along the main street's side, nothing"), MostAlong(Ends, FVector(-17000.0, -900.0, 0.0), FVector(-3000.0, -900.0, 0.0)), 0.0);
	TestEqual(TEXT("on through the crossing, nothing"), MostAlong(Ends, FVector(10000.0, -2000.0, 0.0), FVector(10000.0, -8000.0, 0.0)), 0.0);
	// With its classes, the corners too: each junction's, half the longest run that comes to it.
	const FDreamCityNodes Corners(Built.Layout, City.Definition.bKeepRight, City.Definition.Classes);
	const double Corner = MostAlong(Corners, FVector(9000.0, -1500.0, 0.0), FVector(9000.0, -500.0, 0.0));
	TestTrue(FString::Printf(TEXT("a corner of the crossing is seen across it (%.0f cm)"), Corner), Corner > 0.0 && Corner <= FDreamCityNodes::VistaRun * 0.5);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVistaGroundTest, "DreamCity.Life.Vista.AGrammarOfGroundReadsNearAndVistaWhereItStands",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityVistaGroundTest::RunTest(const FString& Parameters)
{
	FDreamCityKit Kit;
	Kit.Name = TEXT("Ground");
	FDreamCityGrammarIR Grammar;
	if (!DreamCityTests::Grammar::CompileGrammar(*this, Ground, TEXT("Ground"), Grammar, &Kit))
	{
		return false;
	}
	// Cells whose middles stand 1, 3, 5, 7 and 9 m along X, 2 m in: within 3 m of the door the first alone, more than 7 m
	// along the last alone.
	const FDreamCityLot Lot = DreamCityTests::Grammar::MakeRectLot(TEXT("Ground"), FVector2D(0.0, 0.0), 0.0, 1000.0, 400.0, 0.0);
	const FStandIn StandIn;
	FDreamCityExpandOptions Options;
	Options.Nodes = &StandIn;
	const FDreamCityGrammarOutput Output = DreamCity::Grammar::Expand(Lot, Grammar, Kit, Options);
	const auto Marked = [&Output](const TCHAR* Tag)
	{
		TArray<double> Along;
		for (const FDreamCityGrammarPoint& Point : Output.Points)
		{
			if (Point.Tags.Contains(FName(Tag)))
			{
				Along.Add(Point.Transform.GetLocation().X);
			}
		}
		return Along;
	};
	TestTrue(TEXT("near the door, the first cell"), Marked(TEXT("near")) == TArray<double>{ 100.0 });
	TestTrue(TEXT("seen, the last"), Marked(TEXT("seen")) == TArray<double>{ 900.0 });
	// Built as a building is, before the city knows its ways out: nothing near, nothing seen.
	const FDreamCityGrammarOutput Unknowing = DreamCity::Grammar::Expand(Lot, Grammar, Kit, FDreamCityExpandOptions());
	TestEqual(TEXT("with nothing to read, no mark"), Unknowing.Points.Num(), 0);

	// A grammar a district builds lots with that reads near.* is told why it reads nothing; the plaza's, which dresses open
	// ground, is not.
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	Files.Texts.Add(TEXT("Cities/Reading.dct"), Reading);
	Files.Texts.Add(TEXT("Lib/grammars/Reads.dcg"), Reads);
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Reading.dct"), DreamCityTests::SmallSources(Files));
	TArray<FString> Told;
	for (const FDreamCityDiagnostic& Each : City.Diagnostics)
	{
		if (Each.Code == DreamCity::DctCodes::BuildingReadsNodes && Each.Severity == EDreamCityDiagnosticSeverity::Warning)
		{
			Told.Add(Each.Message);
		}
	}
	TestTrue(FString::Printf(TEXT("a building's grammar reading near.* is said, a warning, and the plaza's not (%s)"), *FString::Join(Told, TEXT(" | "))),
		Told.Num() == 1 && Told[0].StartsWith(TEXT("Reads ")));
	return true;
}

#endif
