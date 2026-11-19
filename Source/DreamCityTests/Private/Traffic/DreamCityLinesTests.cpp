// Copyright DreamMoon. All Rights Reserved.

// The bus and tram lines: each stop by the kerb lane of the road the .dct draws it on, by the kerb it is drawn by where a
// round runs so; drawn on no road, of the road near it that makes the round shortest; the way from each stop to the next
// along the lanes and through the junctions, a bus moving over where it must and a tram never; and what is said where a stop
// is near no road, stands elsewhere than it is drawn, or a line has no way round.

#include "DreamCityCity.h"
#include "DreamCityCrowdComponent.h"
#include "DreamCityData.h"
#include "DreamCityDctCompiler.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityLayout.h"
#include "DreamCityLines.h"
#include "DreamCityProject.h"
#include "DreamCityStreetProfiles.h"
#include "DreamCityTrafficComponent.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLinesTests
{
	using namespace DreamCityTests;

	/** Four avenues round a square 200 m across, three lanes each way, the outermost a bus lane; a line round inside it, a
	 *  stop on each side, turning to the kerb's side at each corner. */
	const TCHAR* const Town = TEXT(R"DCT(city Lines(Seed = 8)
{
    Boundary = rect(Size = (330m, 330m), Center = (100m, 100m));
    network {
        South = line((-70m, 0m), (270m, 0m), Class = Avenue);
        North = line((-70m, 200m), (270m, 200m), Class = Avenue);
        West = line((0m, -70m), (0m, 270m), Class = Avenue);
        East = line((200m, -70m), (200m, 270m), Class = Avenue);
        class Avenue { Width = 22m; Sidewalk = 4m; Lanes = (3, 3); BusLane = true; Crossing = 3m; }
        transit {
            bus Loop {
                Title = "01";
                Vehicles = 3;
                stop Westside = (12m, 100m);
                stop Southside = (100m, 12m);
                stop Eastside = (188m, 100m);
                stop Northside = (100m, 188m);
            }
        }
    }
    district Town { Fill = none; Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m); }
}
)DCT");

	/** The town, its line round the other way: its stops drawn by the avenues' outer kerbs, whose lanes run that way round. */
	FString OtherWayRound()
	{
		return FString(Town).Replace(TEXT("stop Westside = (12m, 100m);\n                stop Southside = (100m, 12m);\n                stop Eastside = (188m, 100m);\n                stop Northside = (100m, 188m);"),
			TEXT("stop Westside = (-12m, 100m);\n                stop Northside = (100m, 212m);\n                stop Eastside = (212m, 100m);\n                stop Southside = (100m, -12m);"));
	}

	/**
	 * An avenue east and west, one lane each way, and another across it; a street across it 44 m west of that and 52 m east,
	 * and a street behind it either side 60 m off: its stretches between junctions short of the 45 m a stop wants. A bus line
	 * of two stops drawn on its south sidewalk, one either side of the avenue across, East where {East} says -- as the A+D
	 * blocks draw theirs.
	 */
	const TCHAR* const Blocks = TEXT(R"DCT(city Blocks(Seed = 8)
{
    Boundary = rect(Size = (260m, 140m), Center = (0m, 0m));
    network {
        Main      = line((-120m, 0m), (120m, 0m), Class = Avenue);
        Cross     = line((0m, -60m), (0m, 60m), Class = Avenue);
        WestSide  = line((-44m, -60m), (-44m, 60m), Class = Street);
        EastSide  = {EastSide};
        SouthBack = line((-120m, -60m), (120m, -60m), Class = Street);
        NorthBack = line((-120m, 60m), (120m, 60m), Class = Street);
        class Avenue { Width = 12m; Sidewalk = 5m; Lanes = 2; Priority = 2; Corner = 6m; Crossing = 3m; }
        class Street { Width = 9m; Sidewalk = 3.5m; Priority = 1; Corner = 4.5m; Crossing = 2.5m; }
        class OneWay { Width = 6m; Sidewalk = 3m; Lanes = 1; Priority = 1; Corner = 4.5m; Crossing = 2.5m; }
        transit {
            bus Line1 { stop West = (-24m, -8.5m); stop East = {East}; }
        }
    }
    district Town { Fill = none; Lots = whole; }
}
)DCT");

	/** The blocks, the street across the avenue east of the other one as Way says, the east stop at East. */
	FString BlocksWith(const TCHAR* East, const TCHAR* Way = TEXT("line((52m, -60m), (52m, 60m), Class = Street)"))
	{
		return FString(Blocks).Replace(TEXT("{EastSide}"), Way).Replace(TEXT("{East}"), East);
	}

	/** Each DCT5706 said, by the stop it names. */
	TMap<FName, FString> StopsSaid(const TArray<FDreamCityDiagnostic>& Diagnostics)
	{
		TMap<FName, FString> Said;
		for (const FDreamCityDiagnostic& Diagnostic : Diagnostics)
		{
			FString Name;
			if (Diagnostic.Code == TEXT("DCT5706") && Diagnostic.Message.Split(TEXT(": stop "), nullptr, &Name) && Name.Split(TEXT(","), &Name, nullptr))
			{
				Said.Add(FName(*Name), Diagnostic.Message);
			}
		}
		return Said;
	}

	/** Where a DCT5706 says to draw its stop. */
	bool DrawItAt(const FString& Message, FVector2D& Out)
	{
		FString Rest;
		FString X;
		FString Y;
		if (!Message.Split(TEXT("about ("), nullptr, &Rest) || !Rest.Split(TEXT(" m, "), &X, &Rest) || !Rest.Split(TEXT(" m)"), &Y, nullptr))
		{
			return false;
		}
		Out = FVector2D(FCString::Atod(*X), FCString::Atod(*Y)) * 100.0;
		return true;
	}

	FDreamCityCompiledCity Compile(FAutomationTestBase& Test, const FString& Text, const bool bErrorsAreFine = false)
	{
		FFileTable Files = SmallFiles();
		Files.Texts.Add(TEXT("Cities/Lines.dct"), Text);
		FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Lines.dct"), SmallSources(Files));
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error && !bErrorsAreFine)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		return City;
	}

	double Off(const FDreamCityLane& Lane, const FVector2D& Point)
	{
		double Best = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index + 1 < Lane.Points.Num(); ++Index)
		{
			const FVector2D A(Lane.Points[Index]);
			const FVector2D Ab = FVector2D(Lane.Points[Index + 1]) - A;
			const double T = Ab.SizeSquared() > 0.0 ? FMath::Clamp(FVector2D::DotProduct(Point - A, Ab) / Ab.SizeSquared(), 0.0, 1.0) : 0.0;
			Best = FMath::Min(Best, FVector2D::Distance(Point, A + Ab * T));
		}
		return Best;
	}

	bool InRing(const FVector2D& Point, TConstArrayView<FVector2D> Ring)
	{
		bool bInside = false;
		for (int32 Index = 0, Previous = Ring.Num() - 1; Index < Ring.Num(); Previous = Index++)
		{
			const FVector2D& A = Ring[Previous];
			const FVector2D& B = Ring[Index];
			if ((A.Y > Point.Y) != (B.Y > Point.Y) && Point.X < A.X + (Point.Y - A.Y) * (B.X - A.X) / (B.Y - A.Y))
			{
				bInside = !bInside;
			}
		}
		return bInside;
	}

	/** Whether a leg's tracks follow on, one from the last: through a junction, or moving over to the lane beside. */
	bool FollowsOn(const FDreamCityLaneGraph& Graph, TConstArrayView<int32> Tracks, const bool bMovingOver, int32& OutMovedOver)
	{
		OutMovedOver = 0;
		for (int32 Index = 0; Index + 1 < Tracks.Num(); ++Index)
		{
			const FDreamCityTrack& Track = Graph.GetTrack(Tracks[Index]);
			if (Graph.NextOf(Tracks[Index]).Contains(Tracks[Index + 1]))
			{
				continue;
			}
			if (bMovingOver && Track.IsLane() && (Track.Left == Tracks[Index + 1] || Track.Right == Tracks[Index + 1]))
			{
				++OutMovedOver;
				continue;
			}
			return false;
		}
		return true;
	}
}

using namespace DreamCityLinesTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLinesRoundTest, "DreamCity.Traffic.Lines.StopByStopAndRoundAgain",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLinesRoundTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = Compile(*this, Town);
	if (City.HasErrors() || !TestEqual(TEXT("one line"), City.Definition.Routes.Num(), 1))
	{
		return false;
	}
	const FDreamCityLineDefinition& Drawn = City.Definition.Routes[0];
	TestEqual(TEXT("its title"), Drawn.Title, FString(TEXT("01")));
	TestEqual(TEXT("its vehicles"), Drawn.Vehicles, 3);
	TestEqual(TEXT("its stops"), Drawn.Stops.Num(), 4);
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityLayout& Layout = Built.Layout;
	if (!TestEqual(TEXT("the line planned"), Layout.Traffic.Lines.Num(), 1))
	{
		for (const FDreamCityDiagnostic& Diagnostic : Layout.Diagnostics)
		{
			AddInfo(Diagnostic.ToString());
		}
		return false;
	}
	const FDreamCityLine& Line = Layout.Traffic.Lines[0];
	TestEqual(TEXT("its title kept"), Line.Title, FString(TEXT("01")));
	TestFalse(TEXT("a bus line"), Line.bTram);
	if (!TestEqual(TEXT("a stop each"), Line.Stops.Num(), 4) || !TestEqual(TEXT("a leg each"), Line.Legs.Num(), 4))
	{
		return false;
	}
	const FDreamCityLaneGraph Graph(Layout.Traffic);
	double Round = 0.0;
	for (int32 S = 0; S < 4; ++S)
	{
		const FDreamCityLineStop& Stop = Line.Stops[S];
		const FDreamCityLane& Lane = Layout.Traffic.Lanes[Stop.Lane];
		const FVector2D Where = Drawn.Stops[S].At;
		TestEqual(TEXT("named as drawn"), Stop.Name, Drawn.Stops[S].Name);
		TestEqual(TEXT("its identity"), Stop.Id, DreamCity::Lines::StopId(DreamCity::CityId(City.Definition.City), Line.Name, Stop.Name));
		// By the kerb: here, a bus lane; near where it was drawn, and held off the lane's ends.
		TestTrue(FString::Printf(TEXT("stop %d on a bus lane"), S), Lane.bBus && Lane.Right == INDEX_NONE);
		TestTrue(FString::Printf(TEXT("stop %d near where it was drawn (%.0f cm)"), S, Off(Lane, Where)), Off(Lane, Where) <= DreamCity::Lines::StopReach);
		const double Length = Graph.GetTrack(Stop.Lane).Length;
		TestTrue(FString::Printf(TEXT("stop %d off the lane's ends (%.0f of %.0f)"), S, Stop.Distance, Length), Stop.Distance >= DreamCity::Lines::StopFromStart - 1.0
			&& Stop.Distance <= Length - FMath::Max<double>(Lane.StopBack, 0.0) - DreamCity::Lines::StopBeforeEnd + 1.0);
		// Abreast of where it was drawn, along the lane.
		const FVector At = Graph.PointAt(Stop.Lane, Stop.Distance);
		TestTrue(FString::Printf(TEXT("stop %d abreast of where it was drawn (%s)"), S, *At.ToString()), FMath::Abs(FVector2D::DotProduct(FVector2D(At) - Where, FVector2D(Stop.Direction).GetSafeNormal())) < 100.0);
		// People wait on the sidewalk, a kerb up, a little in from it.
		TestTrue(FString::Printf(TEXT("stop %d waited at on the sidewalk (%s)"), S, *Stop.Waiting.ToString()), Off(Lane, FVector2D(Stop.Waiting)) > Lane.Width * 0.5 + 50.0
			&& Off(Lane, FVector2D(Stop.Waiting)) < Lane.Width * 0.5 + 400.0 && FMath::Abs(Stop.Waiting.Z - Stop.Kerb.Z - City.Definition.Kerb) < 1.0);
		// The way on to the next: from this stop's lane to the next's, through junctions and moving over.
		const FDreamCityLineLeg& Leg = Line.Legs[S];
		int32 MovedOver = 0;
		TestTrue(FString::Printf(TEXT("leg %d from its stop's lane to the next's"), S), !Leg.Tracks.IsEmpty() && Leg.Tracks[0] == Stop.Lane && Leg.Tracks.Last() == Line.Stops[(S + 1) % 4].Lane);
		TestTrue(FString::Printf(TEXT("leg %d follows on"), S), FollowsOn(Graph, Leg.Tracks, true, MovedOver));
		Round += Leg.Length;
	}
	// Round inside the square, turning to the kerb's side at each corner: as long as its sides, near enough.
	TestTrue(FString::Printf(TEXT("round the square (%.0f m)"), Round / 100.0), Round > 60000.0 && Round < 85000.0);

	// Baked with the traffic.
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	TestTrue(TEXT("baked"), Data->Traffic.Lines.Num() == 1 && Data->Traffic.Lines[0].Stops.Num() == 4 && Data->Traffic.Lines[0].Legs[2].Tracks == Line.Legs[2].Tracks);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLinesTramTest, "DreamCity.Traffic.Lines.ATramNeverMovesOver",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLinesTramTest::RunTest(const FString& Parameters)
{
	// The same round as a bus, and round the other way, its stops by the outer kerbs, turning across at each corner: a bus
	// moves over to turn so, a tram keeps to its lane and goes the way round its lane takes it.
	const FString Reversed = OtherWayRound();
	for (const bool bTram : { false, true })
	{
		for (const bool bReversed : { false, true })
		{
			FString Text = bReversed ? Reversed : FString(Town);
			if (bTram)
			{
				Text = Text.Replace(TEXT("bus Loop"), TEXT("tram Loop"));
			}
			const FDreamCityCompiledCity City = Compile(*this, Text);
			if (City.HasErrors())
			{
				return false;
			}
			const FDreamCityLayout Layout = DreamCity::BuildCity(City.Definition);
			const FString Case = FString::Printf(TEXT("%s%s"), bTram ? TEXT("tram") : TEXT("bus"), bReversed ? TEXT(", the other way round") : TEXT(""));
			if (!TestEqual(*FString::Printf(TEXT("the line planned (%s)"), *Case), Layout.Traffic.Lines.Num(), 1))
			{
				continue;
			}
			const FDreamCityLine& Line = Layout.Traffic.Lines[0];
			TestEqual(*FString::Printf(TEXT("a tram's or a bus's (%s)"), *Case), Line.bTram, bTram);
			const FDreamCityLaneGraph Graph(Layout.Traffic);
			int32 MovedOver = 0;
			for (const FDreamCityLineLeg& Leg : Line.Legs)
			{
				int32 Here = 0;
				TestTrue(*FString::Printf(TEXT("follows on (%s)"), *Case), FollowsOn(Graph, Leg.Tracks, !bTram, Here));
				MovedOver += Here;
			}
			if (bTram)
			{
				TestEqual(*FString::Printf(TEXT("a tram never moves over (%s)"), *Case), MovedOver, 0);
			}
			else
			{
				TestEqual(*FString::Printf(TEXT("a bus moves over only to turn across (%s)"), *Case), MovedOver > 0, bReversed);
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLinesSaidTest, "DreamCity.Traffic.Lines.WhatIsSaid",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLinesSaidTest::RunTest(const FString& Parameters)
{
	const auto Has = [](const TArray<FDreamCityDiagnostic>& Diagnostics, const TCHAR* Code)
	{
		return Diagnostics.ContainsByPredicate([Code](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Code == Code; });
	};
	// A stop in the middle of the square, near no road: said, and left out; the line runs between the others.
	{
		const FDreamCityCompiledCity City = Compile(*this, FString(Town).Replace(TEXT("stop Eastside = (188m, 100m);"), TEXT("stop Eastside = (188m, 100m);\n                stop Nowhere = (100m, 100m);")));
		const FDreamCityLayout Layout = DreamCity::BuildCity(City.Definition);
		TestTrue(TEXT("a stop near no road said"), Has(Layout.Diagnostics, TEXT("DCT5510")));
		TestTrue(TEXT("the line runs between the others"), Layout.Traffic.Lines.Num() == 1 && Layout.Traffic.Lines[0].Stops.Num() == 4);
	}
	// Two stops, one near no road: a line of one stop is no line.
	{
		const FDreamCityCompiledCity City = Compile(*this, FString(Town).Replace(TEXT("stop Southside = (100m, 12m);\n                stop Eastside = (188m, 100m);\n                stop Northside = (100m, 188m);"),
			TEXT("stop Nowhere = (100m, 100m);")));
		const FDreamCityLayout Layout = DreamCity::BuildCity(City.Definition);
		TestTrue(TEXT("a line of fewer than two stops said"), Has(Layout.Diagnostics, TEXT("DCT5511")));
		TestEqual(TEXT("and left out"), Layout.Traffic.Lines.Num(), 0);
	}
	// What the .dct cannot say.
	const TPair<const TCHAR*, const TCHAR*> Wrong[] = {
		{ TEXT("stop Southside = (100m, 12m);\n                stop Eastside = (188m, 100m);\n                stop Northside = (100m, 188m);"), TEXT("") },
		{ TEXT("Vehicles = 3;"), TEXT("Vehicles = 0;") },
		{ TEXT("Vehicles = 3;"), TEXT("Speed = 3;") },
		{ TEXT("Title = \"01\";"), TEXT("Title = 01;") },
		{ TEXT("stop Westside = (12m, 100m);"), TEXT("stop Westside = 12m;") },
		{ TEXT("bus Loop {"), TEXT("bus Loop {\n                station X { }") },
	};
	for (const TPair<const TCHAR*, const TCHAR*>& Each : Wrong)
	{
		const FString Text = FString(Town).Replace(Each.Key, Each.Value);
		TestTrue(*FString::Printf(TEXT("said: %s"), Each.Value), Text != Town && Compile(*this, Text, /*bErrorsAreFine*/ true).HasErrors());
	}
	const FString Twice = FString(Town).Replace(TEXT("        }\n    }\n    district"), TEXT("            tram Loop { stop A = (0m, 50m); stop B = (0m, 150m); }\n        }\n    }\n    district"));
	TestTrue(TEXT("a line's name said twice"), Twice != Town && Compile(*this, Twice, true).HasErrors());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLinesMovedTest, "DreamCity.Traffic.Lines.AStopStandingFarFromWhereItIsDrawnIsSaid",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLinesMovedTest::RunTest(const FString& Parameters)
{
	const auto Moved = [](const TArray<FDreamCityDiagnostic>& Diagnostics)
	{
		TArray<FString> Said;
		for (const FDreamCityDiagnostic& Diagnostic : Diagnostics)
		{
			if (Diagnostic.Code == TEXT("DCT5706"))
			{
				Said.Add(Diagnostic.Message);
			}
		}
		return Said;
	};
	// Each stop in the middle of a side, a long way from either corner: each stands where it is drawn, and nothing is said.
	{
		const FDreamCityLayout Layout = DreamCity::BuildCity(Compile(*this, Town).Definition);
		const TArray<FString> Said = Moved(Layout.Diagnostics);
		TestEqual(TEXT("stops where they are drawn: nothing said"), Said.Num(), 0);
	}
	// The south side's stop drawn 15 m short of the east avenue: its lane ends, the junction's cut and crossing before it,
	// before that, and its vehicle stands at least 20 m short of the lane's end -- said, how far it stands, why, where, by
	// which side of which road, and where to draw it.
	{
		const FDreamCityCompiledCity City = Compile(*this, FString(Town).Replace(TEXT("stop Southside = (100m, 12m);"), TEXT("stop Southside = (185m, 12m);")));
		const FDreamCityLayout Layout = DreamCity::BuildCity(City.Definition);
		const TArray<FString> Said = Moved(Layout.Diagnostics);
		for (const FString& Each : Said)
		{
			AddInfo(Each);
		}
		TestEqual(TEXT("a stop drawn by a corner: said once"), Said.Num(), 1);
		if (Said.Num() == 1)
		{
			TestTrue(TEXT("naming the stop and where it is drawn"), Said[0].Contains(TEXT("stop Southside, drawn at (185 m, 12 m)")));
			TestTrue(TEXT("why: drawn within 20 m of its lane's end, or past it"), Said[0].Contains(TEXT("within 20 m of its lane's end")) || Said[0].Contains(TEXT("past its lane's end")));
			TestTrue(TEXT("and where its vehicle's front stands"), Said[0].Contains(TEXT("a vehicle's front at (")));
			TestTrue(TEXT("by the south avenue's north kerb, where it is drawn"), Said[0].Contains(TEXT("by its road's north kerb")) && Said[0].Contains(TEXT("drawn as South")));
			FVector2D There = FVector2D::ZeroVector;
			TestTrue(TEXT("and where to draw it: on that sidewalk, abreast of where the front stands"), DrawItAt(Said[0], There) && There.Y > 1100.0 && There.Y < 1500.0);
		}
		TestTrue(TEXT("the line still runs, the stop with it"), Layout.Traffic.Lines.Num() == 1 && Layout.Traffic.Lines[0].Stops.Num() == 4);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStopPiecesTest, "DreamCity.Traffic.Lines.AStopsStretchOfSidewalk",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStopPiecesTest::RunTest(const FString& Parameters)
{
	// Kept right, a stop's piece runs with the traffic, its vehicles' fronts at its end; kept left, against it, their fronts at
	// its start. Its section runs from the street line to the kerb, a sidewalk wide, a bus long.
	for (const bool bKeepRight : { true, false })
	{
		const FDreamCityCompiledCity City = Compile(*this, bKeepRight ? FString(Town) : FString(Town).Replace(TEXT("Boundary = rect("), TEXT("Drive = Left;\n    Boundary = rect(")));
		if (City.HasErrors())
		{
			return false;
		}
		TestEqual(TEXT("which side traffic keeps to"), City.Definition.bKeepRight, bKeepRight);
		const FDreamCityLayout Layout = DreamCity::BuildCity(City.Definition);
		if (!TestEqual(TEXT("the line planned"), Layout.Traffic.Lines.Num(), 1))
		{
			return false;
		}
		const FDreamCityLine& Line = Layout.Traffic.Lines[0];
		for (int32 S = 0; S < Line.Stops.Num(); ++S)
		{
			const FDreamCityLineStop& Stop = Line.Stops[S];
			const FDreamCityLane& Lane = Layout.Traffic.Lanes[Stop.Lane];
			FDreamCityStreetPiece Piece;
			if (!TestTrue(FString::Printf(TEXT("stop %d has its stretch of sidewalk"), S), DreamCity::StopPiece(Layout, 0, S, bKeepRight, Piece)))
			{
				continue;
			}
			const FDreamCityRoadSection& Section = Piece.Section;
			TestEqual(TEXT("its identity the stop's"), Section.Id, Stop.Id);
			TestTrue(FString::Printf(TEXT("a sidewalk wide (%.0f)"), Section.Width), FMath::IsNearlyEqual(Section.Width, 400.0, 1.0) && FMath::IsNearlyEqual(Piece.Right, 400.0, 1.0));
			TestTrue(FString::Printf(TEXT("a bus long (%.0f)"), Section.Length), FMath::Abs(Section.Length - DreamCity::Lines::StopLength) < 50.0);
			TestEqual(TEXT("which end its vehicles' fronts are at"), Section.Values.FindRef(DreamCity::RoadValues::Forward), bKeepRight ? 1.0 : 0.0);
			TestTrue(TEXT("a kerb up"), FMath::IsNearlyEqual(Section.Kerb, City.Definition.Kerb, 0.5));
			// Along the kerb beside the lane, the way traffic runs where it keeps right.
			const FVector2D Along = FVector2D(Piece.Points.Last() - Piece.Points[0]).GetSafeNormal();
			TestTrue(TEXT("with the traffic or against it"), FVector2D::DotProduct(Along, FVector2D(Stop.Direction).GetSafeNormal()) * (bKeepRight ? 1.0 : -1.0) > 0.95);
			for (const FVector& Point : Piece.Points)
			{
				TestTrue(TEXT("on the kerb beside the lane"), FMath::Abs(Off(Lane, FVector2D(Point)) - Lane.Width * 0.5) < 20.0);
			}
			// The front's end abreast of where a vehicle's front stands.
			const FVector Front = bKeepRight ? Piece.Points.Last() : Piece.Points[0];
			TestTrue(TEXT("its front abreast of the vehicle's"), FMath::Abs(FVector2D::DotProduct(FVector2D(Front - Stop.Kerb), FVector2D(Stop.Direction).GetSafeNormal()) - 300.0) < 30.0);
			// The ground it takes: the sidewalk there.
			const TArray<FVector2D> Ground = DreamCity::StopGround(Piece);
			double Area = 0.0;
			for (int32 Index = 0; Index < Ground.Num(); ++Index)
			{
				Area += FVector2D::CrossProduct(Ground[Index], Ground[(Index + 1) % Ground.Num()]) * 0.5;
			}
			TestTrue(FString::Printf(TEXT("the ground it takes (%.1f m2)"), FMath::Abs(Area) / 10000.0), FMath::Abs(FMath::Abs(Area) - Section.Length * Section.Width) < 2000.0);
			for (const FVector2D& Corner : Ground)
			{
				TestTrue(TEXT("on the sidewalk"), Off(Lane, Corner) > Lane.Width * 0.5 - 20.0 && Off(Lane, Corner) < Lane.Width * 0.5 + 420.0);
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStopsDressedTest, "DreamCity.Traffic.Lines.TheLibrarysStopsAreSignedTimetabledAndSheltered",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStopsDressedTest::RunTest(const FString& Parameters)
{
	// The avenues dressed by the library's boulevard, the stops by its bus stop.
	FFileTable Files = SmallFiles();
	const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("DreamCity"));
	for (const TCHAR* Library : { TEXT("grammars/Streets.dcg"), TEXT("kits/Street.dck") })
	{
		FString Text;
		TestTrue(FString::Printf(TEXT("the library's %s"), Library), Plugin.IsValid() && FFileHelper::LoadFileToString(Text, *FPaths::Combine(Plugin->GetBaseDir(), TEXT("Library"), Library)));
		Files.Texts.Add(FString(TEXT("Lib/")) + Library, Text);
	}
	Files.Texts.Add(TEXT("Cities/Lines.dct"), FString(TEXT("import \"@dreamcity/grammars/Streets.dcg\";\n")) + FString(Town)
		.Replace(TEXT("BusLane = true; Crossing = 3m; }"), TEXT("BusLane = true; Crossing = 3m; Profile = Boulevard; }"))
		.Replace(TEXT("Vehicles = 3;"), TEXT("Vehicles = 3;\n                Stop = BusStop;"))
		// One stop written as a block, with what the timetables call it.
		.Replace(TEXT("stop Eastside = (188m, 100m);"), TEXT("stop Eastside { At = (188m, 100m); Title = \"\u4E1C\u95E8\"; }")));
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Lines.dct"), SmallSources(Files));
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
	if (!TestEqual(TEXT("the line planned"), Layout.Traffic.Lines.Num(), 1))
	{
		return false;
	}
	const FDreamCityLine& Line = Layout.Traffic.Lines[0];
	// Each stop called by its title on the timetables, else by its name.
	TArray<FString> Called;
	for (const FDreamCityLineStop& Stop : Line.Stops)
	{
		Called.Add(Stop.Title);
	}
	TestEqual(TEXT("the stops' titles"), FString::Join(Called, TEXT(",")), FString(TEXT("Westside,Southside,\u4E1C\u95E8,Northside")));
	TArray<TArray<FVector2D>> Grounds;
	for (int32 S = 0; S < Line.Stops.Num(); ++S)
	{
		FDreamCityStreetPiece Piece;
		if (DreamCity::StopPiece(Layout, 0, S, true, Piece))
		{
			Grounds.Add(DreamCity::StopGround(Piece));
		}
	}
	int32 Dressed = 0;
	int32 Signs = 0;
	int32 Shelters = 0;
	int32 Titles = 0;
	int32 Timetables = 0;
	int32 Screens = 0;
	int32 BackToBack = 0;
	int32 Wide = 0;
	int32 InTheWay = 0;
	int32 RoadPieces = 0;
	for (const FDreamCityDressedStreet& Street : Built.Streets)
	{
		if (Street.IsStop())
		{
			++Dressed;
			const FDreamCityLineStop& Stop = Line.Stops[Street.Stop];
			for (const FDreamCityGrammarInstance& Instance : Street.Output.Instances)
			{
				const FVector At = Instance.Transform.GetLocation();
				if (Instance.Slot == TEXT("BusSign"))
				{
					++Signs;
					// By the kerb, a little behind where the vehicle's front stands, on the sidewalk.
					const FVector2D Way = FVector2D(Stop.Direction).GetSafeNormal();
					const double Ahead = FVector2D::DotProduct(FVector2D(At - Stop.Kerb), Way);
					TestTrue(FString::Printf(TEXT("the sign by the vehicle's front (%.0f cm on from its doors)"), Ahead), Ahead > 150.0 && Ahead < 300.0);
					TestTrue(FString::Printf(TEXT("the sign by the kerb (%.0f cm in)"), FVector2D::Distance(FVector2D(At), FVector2D(Stop.Kerb) + Way * Ahead)),
						FVector2D::Distance(FVector2D(At), FVector2D(Stop.Kerb) + Way * Ahead) < 60.0);
					TestTrue(TEXT("on the sidewalk"), FMath::Abs(At.Z - Stop.Kerb.Z - City.Definition.Kerb) < 1.0);
				}
				if (Instance.Slot == TEXT("BusShelter"))
				{
					++Shelters;
					// By the kerb, in the street's furniture: open to the road 1.07 m back from it, 1.5 m deep -- its middle
					// 1.82 m from the kerb -- and facing the road.
					const FVector2D Way = FVector2D(Stop.Direction).GetSafeNormal();
					const FVector2D Off = FVector2D(At - Stop.Kerb) - Way * FVector2D::DotProduct(FVector2D(At - Stop.Kerb), Way);
					TestEqual(TEXT("the shelter's middle 1.82 m back from the kerb"), Off.Size(), 182.0, 2.0);
					const FVector2D Open = FVector2D(Instance.Transform.GetRotation().RotateVector(FVector::XAxisVector)).GetSafeNormal();
					TestTrue(TEXT("open to the road"), FVector2D::DotProduct(Open, -Off.GetSafeNormal()) > 0.99);
				}
			}
			TArray<const FDreamCityGrammarPoint*> Faces;
			for (const FDreamCityGrammarPoint& Point : Street.Output.Points)
			{
				Titles += Point.Tags.Contains(DreamCity::PointTags::Title) ? 1 : 0;
				Timetables += Point.Tags.Contains(DreamCity::PointTags::Timetable) && Point.Size.X > 0.0 && Point.Size.Y > 0.0 ? 1 : 0;
				if (Point.Tags.Contains(DreamCity::PointTags::Screen))
				{
					Faces.Add(&Point);
				}
			}
			// Each face of the shelter's advertisements a screen as big as it, 1.25 m up: each lightbox's two faces back to back,
			// 7 mm apart, facing away from each other.
			for (const FDreamCityGrammarPoint* Face : Faces)
			{
				const FVector At = Face->Transform.GetLocation();
				const FVector Out = Face->Transform.GetRotation().GetForwardVector();
				Screens += FMath::Abs(At.Z - Stop.Kerb.Z - City.Definition.Kerb - 125.0) < 1.0 && FMath::Abs(Out.Z) < 1e-3 ? 1 : 0;
				for (const FDreamCityGrammarPoint* Other : Faces)
				{
					const FVector Apart = Other->Transform.GetLocation() - At;
					BackToBack += Other != Face && Other->Size.Equals(Face->Size) && Other->Transform.GetRotation().GetForwardVector().Equals(-Out, 1e-3)
						&& FMath::IsNearlyEqual(FVector::DotProduct(Apart, Out), -7.0, 0.1) && (Apart - Out * FVector::DotProduct(Apart, Out)).Size() < 0.1 ? 1 : 0;
				}
				Wide += Face->Size.Equals(FVector2D(116.0, 198.0)) ? 1 : Face->Size.Equals(FVector2D(82.0, 198.0)) ? 100 : 0;
			}
			continue;
		}
		// Nothing of the boulevard's stands where a stop is.
		for (const FDreamCityGrammarInstance& Instance : Street.Output.Instances)
		{
			++RoadPieces;
			for (const TArray<FVector2D>& Ground : Grounds)
			{
				InTheWay += InRing(FVector2D(Instance.Transform.GetLocation()), Ground) ? 1 : 0;
			}
		}
	}
	TestEqual(TEXT("every stop dressed"), Dressed, 4);
	TestEqual(TEXT("a sign at each"), Signs, 4);
	TestEqual(TEXT("a shelter at each, the sidewalk 4 m wide"), Shelters, 4);
	TestEqual(TEXT("both faces of each plate marked"), Titles, 8);
	TestEqual(TEXT("both faces of each timetable marked"), Timetables, 8);
	TestEqual(TEXT("each face of each shelter's advertisements a screen, 1.25 m up and upright"), Screens, 16);
	TestEqual(TEXT("each lightbox's two faces back to back"), BackToBack, 16);
	TestEqual(TEXT("two faces of each shelter its back's lightbox's size and two its end's"), Wide, 4 * (2 + 200));
	TestTrue(TEXT("the boulevard dressed"), RoadPieces > 20);
	TestEqual(TEXT("nothing of the boulevard's where a stop is"), InTheWay, 0);

	// Baked: the line's title on the plates, and a place to wait at each stop.
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString& Path) { return Path.Contains(TEXT("SM_Bus")); });
	const FDreamCitySurfaceMesh* Lettering = Data->Surfaces.FindByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Lettering; });
	int32 OnPlates = 0;
	int32 OnTimetables = 0;
	if (TestNotNull(TEXT("lettered"), Lettering))
	{
		for (const FVector3f& Corner : Lettering->Positions)
		{
			for (const FDreamCityLineStop& Stop : Line.Stops)
			{
				OnPlates += FVector::Dist2D(FVector(Corner), Stop.Kerb) < 800.0 && FMath::Abs(Corner.Z - (Stop.Kerb.Z + City.Definition.Kerb + 245.0)) < 20.0 ? 1 : 0;
				OnTimetables += FVector::Dist2D(FVector(Corner), Stop.Kerb) < 800.0 && FMath::Abs(Corner.Z - (Stop.Kerb.Z + City.Definition.Kerb + 137.5)) < 40.0 ? 1 : 0;
			}
		}
	}
	TestTrue(TEXT("the title on the plates"), OnPlates > 0);
	TestTrue(FString::Printf(TEXT("the stops on the timetables (%d corners, %d on the plates)"), OnTimetables, OnPlates), OnTimetables > OnPlates);
	int32 Places = 0;
	for (const FDreamCityPoint& Point : Data->Points)
	{
		if (!Point.HasTag(DreamCity::PointTags::Stop))
		{
			continue;
		}
		const FDreamCityLineStop* Stop = Line.Stops.FindByPredicate([&Point](const FDreamCityLineStop& Each) { return Each.Id == Point.Id; });
		TestTrue(TEXT("a stop's place where its people wait"), Stop && FVector::Dist(Point.Location, Stop->Waiting) < 1.0);
		TestTrue(TEXT("facing the road"), Stop && FVector2D::DotProduct(FVector2D(Point.Forward), FVector2D(Stop->Kerb - Stop->Waiting).GetSafeNormal()) > 0.95);
		Places += Stop ? 1 : 0;
	}
	TestEqual(TEXT("a place at each stop"), Places, 4);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLineVehiclesTest, "DreamCity.Traffic.Lines.TheirVehiclesRunThemStopByStop",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLineVehiclesTest::RunTest(const FString& Parameters)
{
	// Round the square each way, by bus and by tram -- the other way by the outer kerbs: each of the line's vehicles there from
	// the start, spread round it, standing at each stop it comes to, its front where the stop is, the stops in turn; never taken
	// away; a tram never moving over, and no car ever in a bus lane.
	const FString Reversed = OtherWayRound();
	struct FCase
	{
		const TCHAR* Name;
		bool bTram;
		bool bReversed;
	};
	for (const FCase& Case : { FCase{ TEXT("bus"), false, false }, FCase{ TEXT("bus, the other way round"), false, true }, FCase{ TEXT("tram"), true, false } })
	{
		FString Text = Case.bReversed ? Reversed : FString(Town);
		if (Case.bTram)
		{
			Text = Text.Replace(TEXT("bus Loop"), TEXT("tram Loop"));
		}
		const FDreamCityCompiledCity City = Compile(*this, Text);
		if (City.HasErrors())
		{
			return false;
		}
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
		const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
		DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
		if (!TestEqual(*FString::Printf(TEXT("the line baked (%s)"), Case.Name), Data->Traffic.Lines.Num(), 1))
		{
			continue;
		}
		const FDreamCityLine& Line = Data->Traffic.Lines[0];

		DreamCityTests::FPhysicsWorld World;
		FDreamCityViewer Viewer;
		Viewer.Location = FVector(10000.0, 10000.0, 20000.0);
		Viewer.Forward = FVector::UpVector;
		Viewer.HalfFieldOfView = FMath::DegreesToRadians(10.0);
		AActor* ForTraffic = World.Get().SpawnActor<AActor>();
		UDreamCityTrafficComponent* Traffic = NewObject<UDreamCityTrafficComponent>(ForTraffic);
		Traffic->City = Data.Get();
		Traffic->bActors = false;
		Traffic->MaxVehicles = 40;
		Traffic->Density = 20.0f;
		Traffic->SpawnRadius = 25000.0f;
		Traffic->MinSpawnDistance = 1000.0f;
		Traffic->DespawnRadius = 30000.0f;
		Traffic->StopDwell = 10.0f;
		Traffic->SetViewers({ Viewer });
		ForTraffic->SetRootComponent(Traffic);
		Traffic->RegisterComponent();
		constexpr float Frame = 1.0f / 30.0f;
		Traffic->TickComponent(Frame, LEVELTICK_All, nullptr);
		const FDreamCityVehicleSim* Sim = Traffic->GetSim();
		if (!TestNotNull(TEXT("the traffic made"), Sim) || !TestEqual(*FString::Printf(TEXT("the line's vehicles there from the start (%s)"), Case.Name), Traffic->GetLineVehicles().Num(), 3))
		{
			continue;
		}
		const FDreamCityLaneGraph& Graph = Sim->GetGraph();
		const int32 Count = Line.Stops.Num();
		TArray<int32> Arrivals;
		Arrivals.Init(0, 3);
		TArray<int32> LastStop;
		TArray<double> WasStanding;
		TArray<int32> WasOn;
		for (const FDreamCityLineVehicle& Running : Traffic->GetLineVehicles())
		{
			LastStop.Add(Running.Stop);
			WasStanding.Add(Running.Standing);
			WasOn.Add(INDEX_NONE);
			TestTrue(TEXT("a line's kind"), Sim->GetKinds()[Running.Kind].bBus);
		}
		int32 OutOfTurn = 0;
		int32 OffTheStop = 0;
		int32 Gone = 0;
		int32 MovedOver = 0;
		int32 CarsInBusLanes = 0;
		int32 Cars = 0;
		// Five minutes; turning across at each corner, each a wait for that road's green, eight.
		const int32 Minutes = Case.bReversed ? 8 : 5;
		for (int32 Round = 0; Round < 30 * 60 * Minutes; ++Round)
		{
			Traffic->TickComponent(Frame, LEVELTICK_All, nullptr);
			const TArray<FDreamCityLineVehicle>& Running = Traffic->GetLineVehicles();
			for (int32 Index = 0; Index < Running.Num(); ++Index)
			{
				const FDreamCityVehicle* Vehicle = Sim->GetVehicles().Find(Running[Index].Handle);
				if (!Vehicle)
				{
					++Gone;
					continue;
				}
				// Come to a stop: the next, its front where the stop is.
				if (Running[Index].Standing >= 0.0 && WasStanding[Index] < 0.0)
				{
					++Arrivals[Index];
					OutOfTurn += Running[Index].Stop == (LastStop[Index] + 1) % Count ? 0 : 1;
					const FDreamCityLineStop& Stop = Line.Stops[Running[Index].Stop];
					OffTheStop += Vehicle->Place.Track == Stop.Lane && FMath::Abs(Vehicle->Place.Distance - Stop.Distance) < 300.0 ? 0 : 1;
					LastStop[Index] = Running[Index].Stop;
				}
				WasStanding[Index] = Running[Index].Standing;
				if (WasOn[Index] != INDEX_NONE && WasOn[Index] != Vehicle->Place.Track && Graph.GetTrack(WasOn[Index]).IsLane()
					&& (Graph.GetTrack(WasOn[Index]).Left == Vehicle->Place.Track || Graph.GetTrack(WasOn[Index]).Right == Vehicle->Place.Track))
				{
					++MovedOver;
				}
				WasOn[Index] = Vehicle->Place.Track;
			}
			Sim->GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& Vehicle)
			{
				if (!Sim->GetKinds()[Vehicle.Kind].bBus)
				{
					++Cars;
					CarsInBusLanes += Graph.GetTrack(Vehicle.Place.Track).bBus ? 1 : 0;
				}
			});
		}
		for (int32 Index = 0; Index < 3; ++Index)
		{
			TestTrue(*FString::Printf(TEXT("vehicle %d came to its stops in %d minutes (%d, %s)"), Index, Minutes, Arrivals[Index], Case.Name), Arrivals[Index] >= 4);
		}
		TestEqual(*FString::Printf(TEXT("the stops in turn (%s)"), Case.Name), OutOfTurn, 0);
		TestEqual(*FString::Printf(TEXT("its front where the stop is (%s)"), Case.Name), OffTheStop, 0);
		TestEqual(*FString::Printf(TEXT("never taken away (%s)"), Case.Name), Gone, 0);
		TestTrue(*FString::Printf(TEXT("cars about (%s)"), Case.Name), Cars > 0);
		TestEqual(*FString::Printf(TEXT("no car in a bus lane (%s)"), Case.Name), CarsInBusLanes, 0);
		if (Case.bTram)
		{
			TestEqual(TEXT("a tram never moves over"), MovedOver, 0);
		}
		else if (Case.bReversed)
		{
			TestTrue(*FString::Printf(TEXT("a bus moves over to turn across (%d)"), MovedOver), MovedOver > 0);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLineRidersTest, "DreamCity.Traffic.Lines.PeopleRideThemFromStopToStop",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLineRidersTest::RunTest(const FString& Parameters)
{
	// People sent to the stops wait there, get on the bus that stands there, and get off at another stop of the line, back to
	// their crowd.
	const FDreamCityCompiledCity City = Compile(*this, Town);
	if (City.HasErrors())
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	DreamCityTests::FPhysicsWorld World;
	FDreamCityViewer Viewer;
	// Low over the middle of the square, looking up: the crowd comes round it, and nobody is seen coming.
	Viewer.Location = FVector(10000.0, 10000.0, 1000.0);
	Viewer.Forward = FVector::UpVector;
	Viewer.HalfFieldOfView = FMath::DegreesToRadians(10.0);
	AActor* Holder = World.Get().SpawnActor<AActor>();
	UDreamCityTrafficComponent* Traffic = NewObject<UDreamCityTrafficComponent>(Holder);
	Traffic->City = Data.Get();
	Traffic->bActors = false;
	Traffic->MaxVehicles = 20;
	Traffic->Density = 8.0f;
	Traffic->StopDwell = 15.0f;
	UDreamCityCrowdComponent* Crowd = NewObject<UDreamCityCrowdComponent>(Holder);
	Crowd->City = Data.Get();
	Crowd->bActors = false;
	Crowd->MaxPeople = 60;
	Crowd->TripShare = 1.0f;
	Crowd->MinTripDistance = 0.0f;
	Crowd->LineWait = 600.0f;
	Crowd->Trips.Reset();
	Crowd->Trips.AddDefaulted_GetRef().Goals.Add(DreamCity::PointTags::Stop, 1.0f);
	Traffic->SetViewers({ Viewer });
	Crowd->SetViewers({ Viewer });
	Holder->SetRootComponent(Traffic);
	Traffic->RegisterComponent();
	Crowd->RegisterComponent();

	TSet<int32> Rode;
	int32 Elsewhere = 0;
	int32 Most = 0;
	for (int32 Frame = 0; Frame < 10 * 480; ++Frame)
	{
		Traffic->TickComponent(0.1f, LEVELTICK_All, nullptr);
		Crowd->TickComponent(0.1f, LEVELTICK_All, nullptr);
		int32 Aboard = 0;
		for (const FDreamCityLineVehicle& Running : Traffic->GetLineVehicles())
		{
			Aboard += Running.Riders.Num();
			for (const FDreamCityPassenger& Rider : Running.Riders)
			{
				Rode.Add(Rider.Id);
				Elsewhere += Rider.Line == Running.Line && Rider.Destination != Rider.Station && Rider.State == EDreamCityPassengerState::Riding ? 0 : 1;
			}
		}
		Most = FMath::Max(Most, Aboard);
	}
	TestTrue(FString::Printf(TEXT("people got on: %d rode, %d aboard at most"), Rode.Num(), Most), Rode.Num() > 0);
	TestEqual(TEXT("each riding to another stop of the line"), Elsewhere, 0);
	TestTrue(FString::Printf(TEXT("and got off at their stops: %d"), Traffic->NumCarried()), Traffic->NumCarried() > 0);
	TestFalse(TEXT("a stop of no line takes nobody"), Traffic->Board(Crowd, 0, NAME_None, FDreamCityId(), 1));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTramRailsTest, "DreamCity.Traffic.Lines.ATramsRailsAreLaidAlongItsWay",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTramRailsTest::RunTest(const FString& Parameters)
{
	// A tram line's rails along every lane and every way through a junction it takes, a gauge apart either side of the middle,
	// just over the carriageway; a bus line's none.
	for (const bool bTram : { true, false })
	{
		const FDreamCityCompiledCity City = Compile(*this, bTram ? FString(Town).Replace(TEXT("bus Loop"), TEXT("tram Loop")) : FString(Town));
		if (City.HasErrors())
		{
			return false;
		}
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
		const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
		DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
		const FDreamCitySurfaceMesh* Rails = Data->Surfaces.FindByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Rail; });
		if (!bTram)
		{
			TestNull(TEXT("a bus line lays no rails"), Rails);
			continue;
		}
		if (!TestNotNull(TEXT("a tram line's rails"), Rails) || !TestEqual(TEXT("the line baked"), Data->Traffic.Lines.Num(), 1))
		{
			return false;
		}
		TestEqual(TEXT("in the plugin's rail"), DreamCity::SurfaceMaterialPath(*Rails), FString(TEXT("/DreamCity/Materials/Streets/MI_Rail")));
		// Every point of them a rail's half head off a gauge's half from the middle of a track of its way, a little over it.
		const FDreamCityLaneGraph Graph(Data->Traffic);
		TArray<int32> Tracks;
		for (const FDreamCityLineLeg& Leg : Data->Traffic.Lines[0].Legs)
		{
			for (const int32 Track : Leg.Tracks)
			{
				Tracks.AddUnique(Track);
			}
		}
		int32 Off = 0;
		for (const FVector3f& Corner : Rails->Positions)
		{
			double Nearest = TNumericLimits<double>::Max();
			double Height = 0.0;
			for (const int32 Track : Tracks)
			{
				const TArray<FVector>& Points = Graph.GetTrack(Track).Points;
				for (int32 Index = 0; Index + 1 < Points.Num(); ++Index)
				{
					const FVector2D Ab = FVector2D(Points[Index + 1] - Points[Index]);
					const double T = Ab.SizeSquared() > 0.0 ? FMath::Clamp(FVector2D::DotProduct(FVector2D(FVector(Corner) - Points[Index]), Ab) / Ab.SizeSquared(), 0.0, 1.0) : 0.0;
					const FVector Closest = FMath::Lerp(Points[Index], Points[Index + 1], T);
					const double Gap = FVector::Dist2D(Closest, FVector(Corner));
					if (Gap < Nearest)
					{
						Nearest = Gap;
						Height = Closest.Z;
					}
				}
			}
			Off += FMath::Abs(Nearest - DreamCity::Lines::TramGauge * 0.5) <= DreamCity::Lines::RailHead * 0.5 + 8.0 && FMath::Abs(Corner.Z - Height - DreamCity::Lines::RailLift) < 5.0 ? 0 : 1;
		}
		TestEqual(FString::Printf(TEXT("the rails along its way (%d points)"), Rails->Positions.Num()), Off, 0);
		TestTrue(TEXT("round the square"), Rails->Indices.Num() / 3 > 4 * 2 * 150);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLinesKeepToTheirRoadsTest, "DreamCity.Traffic.Lines.AStopKeepsToItsLinesRoad",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLinesKeepToTheirRoadsTest::RunTest(const FString& Parameters)
{
	// A side street off the south avenue into the square, a dead end. The south stop drawn on the avenue's sidewalk beside it,
	// within 30 m of its lanes: the stop keeps to the avenue it is drawn on, and the round turns into no side street. Drawn on
	// the side street's sidewalk, it stands by the side street, by the kerb it is drawn by, the round turning in and back for
	// it, and nothing is said: it stands where it is drawn.
	for (const bool bOnTheSpur : { false, true })
	{
		const FString Case = bOnTheSpur ? TEXT("drawn on the side street") : TEXT("drawn on the avenue by it");
		const FString Text = FString(Town)
			.Replace(TEXT("        class Avenue {"), TEXT("        Spur = line((70m, 0m), (70m, 64m), Class = Avenue);\n        class Avenue {"))
			.Replace(TEXT("stop Southside = (100m, 12m);"), bOnTheSpur ? TEXT("stop Southside = (83m, 40m);") : TEXT("stop Southside = (95m, 12m);"));
		const FDreamCityCompiledCity City = Compile(*this, Text);
		if (City.HasErrors())
		{
			return false;
		}
		const FDreamCityLayout Layout = DreamCity::BuildCity(City.Definition);
		if (!TestEqual(*FString::Printf(TEXT("the line planned (%s)"), *Case), Layout.Traffic.Lines.Num(), 1))
		{
			continue;
		}
		const FDreamCityLine& Line = Layout.Traffic.Lines[0];
		const auto RoadOf = [&Layout](const int32 Lane)
		{
			const int32 SubEdge = Layout.Network.FindSubEdge(Layout.Traffic.Lanes[Lane].SubEdge);
			return SubEdge == INDEX_NONE ? INDEX_NONE : Layout.Network.SubEdges[SubEdge].ParentIndex;
		};
		// The spur, the road whose lanes run north and south at its x.
		int32 Spur = INDEX_NONE;
		for (int32 Lane = 0; Lane < Layout.Traffic.Lanes.Num(); ++Lane)
		{
			const FDreamCityLane& Each = Layout.Traffic.Lanes[Lane];
			const FVector2D Way = FVector2D(Each.Points.Last() - Each.Points[0]).GetSafeNormal();
			if (FMath::Abs(Way.Y) > 0.99 && FMath::Abs(Each.Points[0].X - 7000.0) < 1000.0)
			{
				Spur = RoadOf(Lane);
			}
		}
		TestTrue(TEXT("the spur laid"), Spur != INDEX_NONE);
		for (const FDreamCityLineStop& Stop : Line.Stops)
		{
			const bool bSouth = Stop.Name == TEXT("Southside");
			TestEqual(FString::Printf(TEXT("stop %s by the road it is drawn on (%s)"), *Stop.Name.ToString(), *Case), RoadOf(Stop.Lane) == Spur, bSouth && bOnTheSpur);
			if (bSouth && bOnTheSpur)
			{
				TestTrue(FString::Printf(TEXT("by the side street's east kerb, where it is drawn (%s)"), *Stop.Kerb.ToString()), Stop.Kerb.X > 7000.0);
			}
		}
		int32 IntoTheSpur = 0;
		for (const FDreamCityLineLeg& Leg : Line.Legs)
		{
			for (const int32 Track : Leg.Tracks)
			{
				IntoTheSpur += Track < Layout.Traffic.Lanes.Num() && RoadOf(Track) == Spur ? 1 : 0;
			}
		}
		TestEqual(*FString::Printf(TEXT("the round turns into the side street only for a stop drawn on it (%s)"), *Case), IntoTheSpur > 0, bOnTheSpur);
		// Drawn on the avenue within 25 m of its lane's start, the junction with the side street, it is said standing further on
		// along the avenue; drawn on the side street, nothing is said.
		const TMap<FName, FString> Said = StopsSaid(Layout.Diagnostics);
		for (const TPair<FName, FString>& Each : Said)
		{
			AddInfo(Each.Value);
		}
		if (bOnTheSpur)
		{
			TestEqual(*FString::Printf(TEXT("nothing said (%s)"), *Case), Said.Num(), 0);
		}
		else
		{
			const FString* South = Said.Find(TEXT("Southside"));
			TestTrue(*FString::Printf(TEXT("said, if at all, standing on along the avenue (%s)"), *Case), Said.Num() <= 1 && (Said.IsEmpty() || (South && South->Contains(TEXT("drawn as South")))));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLinesDrawnOnARoadTest, "DreamCity.Traffic.Lines.AStopDrawnOnARoadStandsByItAndByTheKerbItIsDrawnBy",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLinesDrawnOnARoadTest::RunTest(const FString& Parameters)
{
	// The blocks' line, its east stop drawn on the avenue's south sidewalk at a few places along it -- some within 30 m of the
	// end of a lane of the avenue across, whose round would be shorter: each stop stands by the avenue it is drawn on, by its
	// south kerb, whatever the round. Its vehicle's front more than 6 m along from where it is drawn is said, by the avenue's
	// south kerb, naming the avenue, and drawn where that says, it stands there and nothing is said.
	struct FPlaced
	{
		bool bOnMain = false;
		bool bSouth = false;
		int32 Lane = INDEX_NONE;
		double Distance = 0.0;
		double Along = 0.0;
	};
	const auto Place = [this](const FString& Text, TMap<FName, FPlaced>& OutPlaced, TMap<FName, FString>& OutSaid)
	{
		const FDreamCityCompiledCity City = Compile(*this, Text);
		const FDreamCityLayout Layout = DreamCity::BuildCity(City.Definition);
		OutSaid = StopsSaid(Layout.Diagnostics);
		if (City.HasErrors() || !TestEqual(TEXT("the line planned"), Layout.Traffic.Lines.Num(), 1))
		{
			return false;
		}
		const FDreamCityLaneGraph Graph(Layout.Traffic);
		for (const FDreamCityLineStop& Stop : Layout.Traffic.Lines[0].Stops)
		{
			const FDreamCityLane& Lane = Layout.Traffic.Lanes[Stop.Lane];
			const FVector2D Way = FVector2D(Lane.Points.Last() - Lane.Points[0]).GetSafeNormal();
			const FDreamCityLineStopDefinition* Drawn = City.Definition.Routes[0].Stops.FindByPredicate([&Stop](const FDreamCityLineStopDefinition& Each) { return Each.Name == Stop.Name; });
			FPlaced& Placed = OutPlaced.Add(Stop.Name);
			Placed.bOnMain = FMath::Abs(Way.X) > 0.99 && FMath::Abs(Lane.Points[0].Y) < 1000.0;
			Placed.bSouth = Stop.Kerb.Y < 0.0;
			Placed.Lane = Stop.Lane;
			Placed.Distance = Stop.Distance;
			Placed.Along = Drawn ? FMath::Abs(FVector2D::DotProduct(Drawn->At - FVector2D(Graph.PointAt(Stop.Lane, Stop.Distance)), FVector2D(Stop.Direction).GetSafeNormal())) : 0.0;
		}
		return true;
	};
	for (const TCHAR* East : { TEXT("(20m, -8.5m)"), TEXT("(27.5m, -8.5m)"), TEXT("(30.5m, -8.5m)"), TEXT("(40m, -8.5m)") })
	{
		TMap<FName, FPlaced> Placed;
		TMap<FName, FString> Said;
		if (!Place(BlocksWith(East), Placed, Said))
		{
			continue;
		}
		for (const TPair<FName, FPlaced>& Each : Placed)
		{
			const FString Case = FString::Printf(TEXT("stop %s, the east one at %s"), *Each.Key.ToString(), East);
			const FString* Message = Said.Find(Each.Key);
			if (Message)
			{
				AddInfo(*Message);
			}
			TestTrue(FString::Printf(TEXT("%s: by the avenue it is drawn on"), *Case), Each.Value.bOnMain);
			TestTrue(FString::Printf(TEXT("%s: by its south kerb, where it is drawn"), *Case), Each.Value.bSouth);
			TestEqual(FString::Printf(TEXT("%s: said where its front stands more than 6 m along from where it is drawn (%.1f m)"), *Case, Each.Value.Along / 100.0),
				Message != nullptr, Each.Value.Along > DreamCity::Lines::StopMovedSaid);
			FVector2D There = FVector2D::ZeroVector;
			if (!Message || !TestTrue(FString::Printf(TEXT("%s: said by the avenue's south kerb, naming it, and where to draw it"), *Case),
				Message->Contains(TEXT("by its road's south kerb")) && Message->Contains(TEXT("drawn as Main")) && DrawItAt(*Message, There)))
			{
				continue;
			}
			TMap<FName, FPlaced> Again;
			TMap<FName, FString> SaidAgain;
			const FString Redrawn = FString::Printf(TEXT("(%.1fm, %.1fm)"), There.X / 100.0, There.Y / 100.0);
			if (Place(Each.Key == TEXT("East") ? BlocksWith(*Redrawn) : BlocksWith(East).Replace(TEXT("stop West = (-24m, -8.5m)"), *(TEXT("stop West = ") + Redrawn)), Again, SaidAgain))
			{
				const FPlaced* Now = Again.Find(Each.Key);
				TestTrue(FString::Printf(TEXT("%s: drawn where it says, %s, it stands there"), *Case, *Redrawn), Now && Now->Lane == Each.Value.Lane && FMath::Abs(Now->Distance - Each.Value.Distance) < 100.0);
				TestFalse(FString::Printf(TEXT("%s: and nothing is said"), *Case), SaidAgain.Contains(Each.Key));
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLinesNoRoadTest, "DreamCity.Traffic.Lines.AStopDrawnOnNoRoadStandsWhereItsVehiclesFrontIsNearest",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLinesNoRoadTest::RunTest(const FString& Parameters)
{
	// The square's south stop drawn in the south-east junction, on neither avenue's sidewalk beside a lane of it, as near the end
	// of the south avenue's lane coming in as the start of the east avenue's going out -- the junction is the same either way
	// of its diagonal -- the round the same whichever it stands by: it stands by the one its vehicle's front stands nearer,
	// 20 m before the lane's stop line, not 25 m past the other's start; said, how far from where it is drawn it stands.
	const FDreamCityCompiledCity City = Compile(*this, FString(Town).Replace(TEXT("stop Southside = (100m, 12m);"), TEXT("stop Southside = (184m, 16m);")));
	const FDreamCityLayout Layout = DreamCity::BuildCity(City.Definition);
	if (City.HasErrors() || !TestEqual(TEXT("the line planned"), Layout.Traffic.Lines.Num(), 1))
	{
		return false;
	}
	const FDreamCityLineStop* South = Layout.Traffic.Lines[0].Stops.FindByPredicate([](const FDreamCityLineStop& Stop) { return Stop.Name == TEXT("Southside"); });
	if (!TestNotNull(TEXT("the south stop"), South))
	{
		return false;
	}
	const FDreamCityLane& Lane = Layout.Traffic.Lanes[South->Lane];
	TestTrue(FString::Printf(TEXT("by the south avenue's lane coming in (%s)"), *South->Kerb.ToString()), FMath::Abs(Lane.Points[0].Y - Lane.Points.Last().Y) < 1.0 && South->Kerb.Y > 0.0);
	const FDreamCityLaneGraph Graph(Layout.Traffic);
	const double Stands = FVector2D::Distance(FVector2D(18400.0, 1600.0), FVector2D(Graph.PointAt(South->Lane, South->Distance)));
	const FString* Said = StopsSaid(Layout.Diagnostics).Find(TEXT("Southside"));
	TestTrue(FString::Printf(TEXT("said, drawn on no road, %.0f m from where its front stands"), Stands / 100.0), Said && Said->Contains(TEXT("drawn on no road"))
		&& Said->Contains(FString::Printf(TEXT("stands %.0f m from there"), Stands / 100.0)) && Said->Contains(TEXT("drawn as South")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLinesOwnKerbTest, "DreamCity.Traffic.Lines.AStopKeepsTheKerbItIsDrawnByThoughTheRoundBeLonger",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLinesOwnKerbTest::RunTest(const FString& Parameters)
{
	// The square's line listed the other way round, its stops still drawn by the inner kerbs, whose lanes run the first way:
	// each stands by the kerb it is drawn by, its round the longer for it, and nothing is said -- each stands where it is drawn.
	const FString Text = FString(Town).Replace(TEXT("stop Southside = (100m, 12m);\n                stop Eastside = (188m, 100m);\n                stop Northside = (100m, 188m);"),
		TEXT("stop Northside = (100m, 188m);\n                stop Eastside = (188m, 100m);\n                stop Southside = (100m, 12m);"));
	const FDreamCityCompiledCity City = Compile(*this, Text);
	const FDreamCityLayout Layout = DreamCity::BuildCity(City.Definition);
	if (City.HasErrors() || !TestEqual(TEXT("the line planned"), Layout.Traffic.Lines.Num(), 1))
	{
		return false;
	}
	const FDreamCityLine& Line = Layout.Traffic.Lines[0];
	double Round = 0.0;
	for (const FDreamCityLineLeg& Leg : Line.Legs)
	{
		Round += Leg.Length;
	}
	for (const FDreamCityLineStop& Stop : Line.Stops)
	{
		// The inner kerbs: inside the square, 11 m from each avenue's middle.
		const bool bInside = Stop.Kerb.X > 500.0 && Stop.Kerb.X < 19500.0 && Stop.Kerb.Y > 500.0 && Stop.Kerb.Y < 19500.0;
		TestTrue(FString::Printf(TEXT("stop %s by the inner kerb it is drawn by (%s)"), *Stop.Name.ToString(), *Stop.Kerb.ToString()), bInside);
	}
	TestTrue(FString::Printf(TEXT("round the square more than once to come to each in turn (%.0f m)"), Round / 100.0), Round > 100000.0);
	TestEqual(TEXT("nothing said"), StopsSaid(Layout.Diagnostics).Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLinesOtherKerbTest, "DreamCity.Traffic.Lines.AStopStandsByTheOtherKerbOnlyWhereItsOwnHasNoLaneAndSaysSo",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLinesOtherKerbTest::RunTest(const FString& Parameters)
{
	// The blocks, the street across the avenue east of the other one a one-way street south, its lane by its east kerb, the
	// east stop drawn on its west sidewalk: it stands by the east kerb, said, why and where to draw it; the west stop, by its
	// avenue's south kerb as drawn, is said nothing.
	const FDreamCityCompiledCity City = Compile(*this, BlocksWith(TEXT("(47.5m, -30m)"), TEXT("line((52m, 60m), (52m, -60m), Class = OneWay)")));
	const FDreamCityLayout Layout = DreamCity::BuildCity(City.Definition);
	const TMap<FName, FString> Said = StopsSaid(Layout.Diagnostics);
	for (const TPair<FName, FString>& Each : Said)
	{
		AddInfo(Each.Value);
	}
	if (City.HasErrors() || !TestEqual(TEXT("the line planned"), Layout.Traffic.Lines.Num(), 1))
	{
		return false;
	}
	const FDreamCityLineStop* East = Layout.Traffic.Lines[0].Stops.FindByPredicate([](const FDreamCityLineStop& Stop) { return Stop.Name == TEXT("East"); });
	if (!TestNotNull(TEXT("the east stop"), East))
	{
		return false;
	}
	const FDreamCityLane& Lane = Layout.Traffic.Lanes[East->Lane];
	TestTrue(TEXT("the east stop by the one-way street"), FMath::Abs(Lane.Points[0].X - 5200.0) < 600.0 && FMath::Abs(Lane.Points.Last().X - 5200.0) < 600.0);
	TestTrue(FString::Printf(TEXT("by its east kerb (%s)"), *East->Kerb.ToString()), East->Kerb.X > 5200.0);
	const FString* Message = Said.Find(TEXT("East"));
	TestTrue(TEXT("said: drawn by its west kerb, its traffic one way by its east kerb, naming it, and where to draw it"), Message
		&& Message->Contains(TEXT("by its road's east kerb")) && Message->Contains(TEXT("drawn by its road's west kerb, and its road's traffic runs one way, by its east kerb"))
		&& Message->Contains(TEXT("drawn as EastSide")) && Message->Contains(TEXT("about (")));
	TestFalse(TEXT("the west stop said nothing"), Said.Contains(TEXT("West")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLinesRoundTheBlockTest, "DreamCity.Traffic.Lines.FromItsLastStopALineGoesRoundTheBlockNeverBackAlongTheLane",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLinesRoundTheBlockTest::RunTest(const FString& Parameters)
{
	// A block 160 m by 100 m, four roads round it and none on past its corners, an avenue of two lanes each way along its
	// south side, a bus moving over from one to the other where it must; a line of three stops 40 m apart by the avenue's
	// kerb on the block's side. From the last back to the
	// first it goes on round the block, turning by the kerb at each corner -- not over to the lane beside and back again,
	// back along the avenue -- so its round is once round the block along the lanes' middles: the rectangle they make,
	// 2 x (155 m + 91.5 m) as the classes lay their lanes, less what the corners round off.
	const TCHAR* const Block = TEXT(R"DCT(city Block(Seed = 8)
{
    Boundary = rect(Size = (240m, 180m), Center = (0m, 40m));
    network {
        Main     = line((-80m, 0m), (80m, 0m), Class = Avenue);
        EastSide = line((80m, 0m), (80m, 100m), Class = Street);
        Back     = line((80m, 100m), (-80m, 100m), Class = Street);
        WestSide = line((-80m, 100m), (-80m, 0m), Class = Street);
        class Avenue { Width = 16m; Sidewalk = 4m; Lanes = 4; Priority = 2; Corner = 6m; Crossing = 3m; }
        class Street { Width = 10m; Sidewalk = 3m; Priority = 1; Corner = 5m; Crossing = 3m; }
        transit {
            bus Round { stop A = (-40m, 10.5m); stop B = (0m, 10.5m); stop C = (40m, 10.5m); }
        }
    }
    district Town { Fill = none; Lots = whole; }
}
)DCT");
	const FDreamCityCompiledCity City = Compile(*this, Block);
	const FDreamCityLayout Layout = DreamCity::BuildCity(City.Definition);
	if (City.HasErrors() || !TestEqual(TEXT("the line planned"), Layout.Traffic.Lines.Num(), 1))
	{
		return false;
	}
	const FDreamCityLine& Line = Layout.Traffic.Lines[0];
	if (!TestEqual(TEXT("three stops"), Line.Stops.Num(), 3) || !TestEqual(TEXT("three legs"), Line.Legs.Num(), 3))
	{
		return false;
	}
	const FDreamCityLaneGraph Graph(Layout.Traffic);
	const FDreamCityLane& Avenue = Layout.Traffic.Lanes[Line.Stops[0].Lane];
	TestTrue(TEXT("each stop by the avenue's lane by the kerb, the bus able to move over from it"), Line.Stops[1].Lane == Line.Stops[0].Lane && Line.Stops[2].Lane == Line.Stops[0].Lane
		&& (Avenue.Left != INDEX_NONE || Avenue.Right != INDEX_NONE) && Graph.GetTrack(Line.Stops[0].Lane).Length >= DreamCity::Lines::MoveOverLength);
	TestEqual(TEXT("40 m from the first stop to the second"), static_cast<double>(Line.Legs[0].Length), 4000.0, 1.0);
	TestEqual(TEXT("40 m from the second to the third"), static_cast<double>(Line.Legs[1].Length), 4000.0, 1.0);

	// The last leg: on round the block through its four corners, back to the avenue's lane; every track it takes once but that.
	const FDreamCityLineLeg& Back = Line.Legs[2];
	int32 Corners = 0;
	double Loop = 0.0;
	TSet<int32> Taken;
	for (const int32 Track : Back.Tracks)
	{
		Corners += Graph.GetTrack(Track).IsLane() ? 0 : 1;
		if (!Taken.Contains(Track))
		{
			Taken.Add(Track);
			Loop += Graph.GetTrack(Track).Length;
		}
	}
	TestEqual(TEXT("round the block's four corners"), Corners, 4);
	TestTrue(TEXT("from the avenue's lane back to it"), Back.Tracks.Num() >= 2 && Back.Tracks[0] == Line.Stops[2].Lane && Back.Tracks.Last() == Line.Stops[0].Lane);
	double Round = 0.0;
	for (const FDreamCityLineLeg& Leg : Line.Legs)
	{
		Round += Leg.Length;
	}
	// Each leg's length kept as a float: to a few centimetres.
	TestEqual(TEXT("the round once round the block: every lane and turn of it, each once"), Round, Loop, 5.0);

	// By hand: the rectangle the lanes' middles round the block make, as they lie -- the avenue's lane by the kerb, the side
	// streets' and the back street's -- each corner a turn of 15 m round at most, rounding off 2 - pi/2 of that.
	double West = 0.0;
	double East = 0.0;
	double North = 0.0;
	for (const FDreamCityLineLeg& Leg : Line.Legs)
	{
		for (const int32 Track : Leg.Tracks)
		{
			const FDreamCityTrack& Each = Graph.GetTrack(Track);
			if (!Each.IsLane() || Each.Points.Num() < 2)
			{
				continue;
			}
			const FVector2D Way = FVector2D(Each.Points.Last() - Each.Points[0]).GetSafeNormal();
			if (FMath::Abs(Way.Y) > 0.99)
			{
				(Each.Points[0].X < 0.0 ? West : East) = Each.Points[0].X;
			}
			else if (FMath::Abs(Way.X) > 0.99 && Each.Points[0].Y > 5000.0)
			{
				North = Each.Points[0].Y;
			}
		}
	}
	const double Rectangle = 2.0 * ((East - West) + (North - Avenue.Points[0].Y));
	AddInfo(FString::Printf(TEXT("round %.1f m; the lanes' rectangle %.1f by %.1f m, %.1f m round"), Round / 100.0, (East - West) / 100.0, (North - Avenue.Points[0].Y) / 100.0, Rectangle / 100.0));
	TestEqual(TEXT("the lanes' rectangle as the classes lay them: 155 m by 91.5 m"), Rectangle, 2.0 * (15500.0 + 9150.0), 10.0);
	TestTrue(TEXT("the round that, less what its four corners round off"), Round <= Rectangle && Round >= Rectangle - 4.0 * (2.0 - UE_DOUBLE_HALF_PI) * 1500.0);
	return true;
}

#endif
