// Copyright DreamMoon. All Rights Reserved.

// The transit: a .dct's rail classes, lines and stations compile to its definition, a line's name measured from as a road's
// is; laid out, each line takes its class's tracks, and each station stands where it says -- a share of its line, a
// distance along it, the point nearest a point -- its platforms held on an open line and said where they meet another's;
// no lot stands under a raised line's deck; baked, a raised line is a deck on piers with each track's bed and rails on
// it and its stations' platforms along it, and the asset keeps the lines and stations; an underground line runs in a tunnel
// on no piers, its stations' platforms in halls; and a station moved by hand stands where the hand put it, an override of a
// station the city no longer has said.

#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityOverrides.h"
#include "DreamCityProject.h"
#include "DreamCityTransit.h"
#include "DreamCityViaducts.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityTransitTests
{
	/** A loop of 150 m round the middle, 12 m up, and a straight spur 10 m up along the south, over two avenues crossing. */
	const TCHAR* const MetroText = TEXT(R"DCT(city Metro(Seed = 5)
{
    Boundary = rect(Size = (600m, 400m));

    network {
        Across = line((-310m, 0m), (310m, 0m), Class = Avenue);
        Along  = line((0m, -210m), (0m, 210m), Class = Avenue);
        class Avenue { Width = 12m; Sidewalk = 3m; Lanes = (1, 1); Crossing = 3m; }

        transit {
            class Metro { Tracks = 2; Spacing = 4m; Width = 9m; Piers = 30m; Platform = 90m; PlatformWidth = 3.5m; Speed = 70; }
            Loop = circle(Radius = 150m, Center = (0m, 0m, 12m), Class = Metro, Level = 1);
            Spur = line((-280m, -150m, 10m), (280m, -150m, 10m), Class = Metro, Level = 1);
            station North { Line = Loop; At = 25%; }
            station East  { Line = Loop; Near = (160m, 10m); }
            station West  { Line = Spur; At = 50m; }
            station End   { Line = Spur; At = 100%; }
            EXTRA
        }
    }

    district Town {
        Where = dist(Loop) < 1000m;
        Fill = grid(Cell = (60m, 60m), Class = Avenue);
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
    }
}
)DCT");

	FDreamCityCompiledCity Compile(FAutomationTestBase& Test, const FString& Extra = TEXT(""), const bool bErrorsAreTheTests = true)
	{
		DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
		Files.Texts.Add(TEXT("Cities/Metro.dct"), FString(MetroText).Replace(TEXT("EXTRA"), *Extra));
		FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Metro.dct"), DreamCityTests::SmallSources(Files));
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			if (bErrorsAreTheTests && Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		return City;
	}

	const FDreamCityStation* StationNamed(const FDreamCityTransit& Transit, const TCHAR* Name)
	{
		return Transit.Stations.FindByPredicate([Name](const FDreamCityStation& Station) { return Station.Name == FName(Name); });
	}

	/** Whether a point lies inside a ring, by the crossings of a ray from it. */
	bool Inside(const FVector2D& Point, const TArray<FVector2D>& Ring)
	{
		bool bIn = false;
		for (int32 Index = 0, Previous = Ring.Num() - 1; Index < Ring.Num(); Previous = Index++)
		{
			const FVector2D& A = Ring[Index];
			const FVector2D& B = Ring[Previous];
			if ((A.Y > Point.Y) != (B.Y > Point.Y) && Point.X < (B.X - A.X) * (Point.Y - A.Y) / (B.Y - A.Y) + A.X)
			{
				bIn = !bIn;
			}
		}
		return bIn;
	}

	bool Says(const TArray<FDreamCityDiagnostic>& Diagnostics, const TCHAR* Code)
	{
		return Diagnostics.ContainsByPredicate([Code](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Code == Code; });
	}
}

using namespace DreamCityTransitTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTransitDefinitionTest, "DreamCity.Transit.ALinesClassesAndStationsCompileToTheDefinition",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTransitDefinitionTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = Compile(*this);
	const FDreamCityDefinition& Definition = City.Definition;
	if (!TestEqual(TEXT("one rail class"), Definition.RailClasses.Num(), 1) || !TestEqual(TEXT("two lines"), Definition.Rails.Num(), 2)
		|| !TestEqual(TEXT("four stations"), Definition.Stations.Num(), 4))
	{
		return true;
	}
	const FDreamCityRailClass& Metro = Definition.RailClasses[0];
	TestTrue(TEXT("its tracks, deck, piers and platforms"), Metro.Tracks == 2 && Metro.Spacing == 400.0 && Metro.Width == 900.0 && Metro.PierSpacing == 3000.0
		&& Metro.Platform == 9000.0 && Metro.PlatformWidth == 350.0);
	TestTrue(TEXT("its speed, km/h"), FMath::IsNearlyEqual(Metro.Speed, 70.0 / 3.6 * 100.0, 0.01));
	const FDreamCityRailLine& Loop = Definition.Rails[0];
	TestTrue(TEXT("the loop closes, 12 m up, on level 1"), Loop.bClosed && Loop.Layer == 1 && Loop.Points.Num() == 64 && Loop.Points[0].Z == 1200.0 && Loop.Class == FName(TEXT("Metro")));
	TestTrue(TEXT("the spur is open"), !Definition.Rails[1].bClosed && Definition.Rails[1].Points.Num() == 2);
	TestTrue(TEXT("a station at a share"), Definition.Stations[0].Line == FName(TEXT("Loop")) && Definition.Stations[0].Share == 0.25);
	TestTrue(TEXT("near a point"), Definition.Stations[1].bNear && Definition.Stations[1].Near == FVector2D(16000.0, 1000.0));
	TestTrue(TEXT("a distance along"), Definition.Stations[2].Along == 5000.0 && Definition.Stations[2].Share < 0.0);
	TestTrue(TEXT("a line is measured from as a road is"), Definition.Lines.Contains(FName(TEXT("Loop"))));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTransitLayoutTest, "DreamCity.Transit.StationsStandWhereTheySayAndNoLotStandsUnderTheDeck",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTransitLayoutTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = Compile(*this);
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityTransit& Transit = Built.Layout.Transit;
	if (!TestEqual(TEXT("two lines laid"), Transit.Lines.Num(), 2) || !TestEqual(TEXT("four stations"), Transit.Stations.Num(), 4))
	{
		return true;
	}
	const FDreamCityRail& Loop = Transit.Lines[0];
	const FDreamCityRail& Spur = Transit.Lines[1];
	const double LoopLength = DreamCity::Transit::LengthOf(Loop);
	const double SpurLength = DreamCity::Transit::LengthOf(Spur);
	TestTrue(TEXT("each line takes its class's tracks"), Loop.Tracks == 2 && Loop.Spacing == 400.0f && Loop.bLoop && !Spur.bLoop);
	TestTrue(FString::Printf(TEXT("the loop is its circle round: %.0f cm"), LoopLength), FMath::IsNearlyEqual(LoopLength, 2.0 * UE_DOUBLE_PI * 15000.0, 50.0));

	const FDreamCityStation* North = StationNamed(Transit, TEXT("North"));
	const FDreamCityStation* East = StationNamed(Transit, TEXT("East"));
	const FDreamCityStation* West = StationNamed(Transit, TEXT("West"));
	const FDreamCityStation* End = StationNamed(Transit, TEXT("End"));
	TestTrue(TEXT("a quarter of the way round the loop"), North && FMath::IsNearlyEqual(North->Along, LoopLength * 0.25, 1.0));
	// The circle's point nearest (160 m, 10 m) is a little round from its start.
	const double Round = FMath::Atan2(10.0, 160.0) * 15000.0;
	TestTrue(FString::Printf(TEXT("the point of the loop nearest a point: %.0f cm along"), East ? East->Along : -1.0), East && FMath::Abs(East->Along - Round) < 100.0);
	TestTrue(TEXT("50 m along the spur, its platforms on it"), West && FMath::IsNearlyEqual(West->Along, 5000.0, 1.0));
	TestTrue(TEXT("at the end of the spur, held half a platform in"), End && FMath::IsNearlyEqual(End->Along, SpurLength - 4500.0, 1.0));
	TestTrue(TEXT("and said"), Says(Built.Diagnostics, TEXT("DCT5701")));
	TestTrue(TEXT("each station named for itself"), North && East && North->Id != East->Id && North->Id.Kind == EDreamCityIdKind::Station);

	// The tracks lie either side of the line's middle, round its bends.
	const FVector Middle = DreamCity::Transit::PointAt(Loop, LoopLength * 0.1);
	const FVector Right = DreamCity::Transit::OffsetAt(Loop, LoopLength * 0.1, DreamCity::Transit::TrackOffset(Loop, 0));
	TestTrue(FString::Printf(TEXT("a track 2 m to the side: %.1f cm"), FVector::Dist2D(Middle, Right)), FMath::Abs(FVector::Dist2D(Middle, Right) - 200.0) < 5.0);

	// No lot under a deck: every lot keeps clear of each line's middle by half its deck.
	int32 Under = 0;
	for (const FDreamCityRail& Line : Transit.Lines)
	{
		const double Length = DreamCity::Transit::LengthOf(Line);
		for (double Along = 0.0; Along < Length; Along += 500.0)
		{
			const FVector2D At(DreamCity::Transit::PointAt(Line, Along));
			for (const FDreamCityLot& Lot : Built.Layout.Lots)
			{
				Under += Inside(At, Lot.Polygon) ? 1 : 0;
			}
		}
	}
	TestTrue(TEXT("the city has lots"), Built.Layout.Lots.Num() > 20);
	TestEqual(TEXT("and none stands under a deck"), Under, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTransitSaidTest, "DreamCity.Transit.StationsWhosePlatformsMeetOrFarFromTheirLineAreSaid",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTransitSaidTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = Compile(*this, TEXT("station Close { Line = Loop; At = 26%; } station Far { Line = Loop; Near = (900m, 0m); }"));
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	TestTrue(TEXT("two stations whose platforms meet are said"), Says(Built.Diagnostics, TEXT("DCT5702")));
	TestTrue(TEXT("and one asked for far from its line"), Says(Built.Diagnostics, TEXT("DCT5703")));
	const FDreamCityDiagnostic* Meet = Built.Diagnostics.FindByPredicate([](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Code == TEXT("DCT5702"); });
	TestTrue(TEXT("said where the .dct writes the station"), Meet && Meet->Line > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTransitBakedTest, "DreamCity.Transit.ABakedLineIsADeckOnPiersWithItsTracksAndPlatforms",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTransitBakedTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = Compile(*this);
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	TestTrue(TEXT("the asset keeps the lines and stations"), Data->Transit.Lines.Num() == 2 && Data->Transit.Stations.Num() == 4);

	const auto Highest = [&Data](const EDreamCitySurfaceKind Kind, int32& OutTriangles)
	{
		double Top = -TNumericLimits<double>::Max();
		OutTriangles = 0;
		for (const FDreamCitySurfaceMesh& Surface : Data->Surfaces)
		{
			if (Surface.Kind == Kind)
			{
				OutTriangles += Surface.Indices.Num() / 3;
				for (const FVector3f& Position : Surface.Positions)
				{
					Top = FMath::Max(Top, double(Position.Z));
				}
			}
		}
		return Top;
	};
	int32 Beds = 0;
	int32 Rails = 0;
	int32 Viaducts = 0;
	const double BedTop = Highest(EDreamCitySurfaceKind::Trackbed, Beds);
	const double RailTop = Highest(EDreamCitySurfaceKind::Rail, Rails);
	Highest(EDreamCitySurfaceKind::Viaduct, Viaducts);
	TestTrue(FString::Printf(TEXT("each track's bed: %d triangles, its top %.0f cm up"), Beds, BedTop), Beds > 0 && BedTop > 1200.0 && BedTop < 1200.0 + DreamCity::RailTop);
	TestTrue(FString::Printf(TEXT("its rails' tops 12 m and a little up: %.0f cm"), RailTop), Rails > 0 && FMath::IsNearlyEqual(RailTop, 1200.0 + DreamCity::RailTop, 0.5));
	TestTrue(TEXT("a deck under them"), Viaducts > 0);

	// Piers along the loop, 30 m apart at most, one more each side of a road under it, and along the spur.
	const TArray<FDreamCityPier> Piers = DreamCity::PlaceRailPiers(Built.Layout);
	const int32 OnLoop = Piers.FilterByPredicate([&Built](const FDreamCityPier& Pier) { return Pier.SubEdge == Built.Layout.Transit.Lines[0].Id; }).Num();
	const int32 Wanted = FMath::CeilToInt32(DreamCity::Transit::LengthOf(Built.Layout.Transit.Lines[0]) / 3000.0);
	TestTrue(FString::Printf(TEXT("at least as many piers round the loop as its spacing asks (%d of %d)"), OnLoop, Wanted), OnLoop >= Wanted && OnLoop <= Wanted * 2);
	TestTrue(TEXT("each from the ground up to the deck's underside"), Piers.ContainsByPredicate([](const FDreamCityPier& Pier) { return Pier.Foot.Z < 100.0 && Pier.Top > 1000.0; }));

	// The platforms: paved, above the deck, at the north station.
	const FDreamCityStation* North = StationNamed(Built.Layout.Transit, TEXT("North"));
	const FVector2D At(DreamCity::Transit::OffsetAt(Built.Layout.Transit.Lines[0], North->Along, 600.0));
	bool bPaved = false;
	for (const FDreamCitySurfaceMesh& Surface : Data->Surfaces)
	{
		if (Surface.Kind != EDreamCitySurfaceKind::Sidewalk)
		{
			continue;
		}
		for (const FVector3f& Position : Surface.Positions)
		{
			bPaved |= FVector2D::Distance(FVector2D(Position.X, Position.Y), At) < 3000.0 && FMath::IsNearlyEqual(double(Position.Z), 1200.0 + 110.0, 1.0);
		}
	}
	TestTrue(TEXT("a platform at the station, a little above the deck"), bPaved);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTransitUndergroundTest, "DreamCity.Transit.AnUndergroundLineRunsInATunnelItsStationsInHalls",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTransitUndergroundTest::RunTest(const FString& Parameters)
{
	// A line 15 m down along the north, a station at its middle.
	const FDreamCityCompiledCity City = Compile(*this, TEXT("Deep = line((-280m, 150m, -15m), (280m, 150m, -15m), Class = Metro, Level = -1); station Below { Line = Deep; At = 50%; }"));
	if (!TestFalse(TEXT("an underground line compiles"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const int32 Deep = Built.Layout.Transit.Lines.IndexOfByPredicate([](const FDreamCityRail& Line) { return Line.Name == TEXT("Deep"); });
	if (!TestTrue(TEXT("laid, below the ground"), Deep != INDEX_NONE && Built.Layout.Transit.Lines[Deep].Layer < 0))
	{
		return false;
	}
	const FDreamCityId DeepId = Built.Layout.Transit.Lines[Deep].Id;
	TestFalse(TEXT("on no piers"), DreamCity::PlaceRailPiers(Built.Layout).ContainsByPredicate([&DeepId](const FDreamCityPier& Pier) { return Pier.SubEdge == DeepId; }));

	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	// What is drawn along it, in a band 20 m either side of its middle: its tunnel's floor and roof, its lamps, its rails and the
	// station's platforms.
	int32 Floor = 0;
	int32 Roof = 0;
	int32 Lamps = 0;
	int32 Rails = 0;
	int32 Platforms = 0;
	double Widest = 0.0;
	for (const FDreamCitySurfaceMesh& Surface : Data->Surfaces)
	{
		for (const FVector3f& Position : Surface.Positions)
		{
			if (FMath::Abs(Position.Y - 15000.0f) > 2000.0f || Position.Z > 0.0f)
			{
				continue;
			}
			const double Z = Position.Z;
			Floor += Surface.Kind == EDreamCitySurfaceKind::Tunnel && FMath::IsNearlyEqual(Z, -1500.0, 1.0) ? 1 : 0;
			Roof += Surface.Kind == EDreamCitySurfaceKind::Tunnel && FMath::IsNearlyEqual(Z, -1500.0 + DreamCity::TunnelHeadroom, 1.0) ? 1 : 0;
			Lamps += Surface.Kind == EDreamCitySurfaceKind::Lamp && Z < -800.0 ? 1 : 0;
			Rails += Surface.Kind == EDreamCitySurfaceKind::Rail && FMath::IsNearlyEqual(Z, -1500.0 + DreamCity::RailTop, 0.5) ? 1 : 0;
			Platforms += Surface.Kind == EDreamCitySurfaceKind::Sidewalk && FMath::IsNearlyEqual(Z, -1500.0 + 110.0, 1.0) ? 1 : 0;
			if (Surface.Kind == EDreamCitySurfaceKind::Tunnel)
			{
				Widest = FMath::Max(Widest, FMath::Abs(double(Position.Y) - 15000.0));
			}
		}
	}
	TestTrue(FString::Printf(TEXT("a tunnel round it, floor (%d) and roof (%d)"), Floor, Roof), Floor > 0 && Roof > 0);
	TestTrue(FString::Printf(TEXT("lamps along its roof (%d)"), Lamps), Lamps > 0);
	TestTrue(FString::Printf(TEXT("its rails on its floor (%d)"), Rails), Rails > 0);
	TestTrue(FString::Printf(TEXT("a platform at its station (%d)"), Platforms), Platforms > 0);
	const FDreamCityRail& Line = Built.Layout.Transit.Lines[Deep];
	TestTrue(FString::Printf(TEXT("the tunnel widened into a hall round the platforms: %.0f cm out"), Widest), Widest > Line.Width * 0.5 + Line.PlatformWidth - 1.0);

	// A line on the ground is laid too (DreamCityGroundRailTests.cpp).
	TestFalse(TEXT("a line on the ground is taken"), Compile(*this, TEXT("Flat = line((-280m, 120m), (280m, 120m), Class = Metro, Level = 0);"), false).HasErrors());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTransitMovedTest, "DreamCity.Transit.AStationMovedByHandStandsWhereTheHandPutIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTransitMovedTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = Compile(*this);
	const FDreamCityBuiltCity Before = DreamCity::Project::BuildCity(City);
	const FDreamCityStation* North = StationNamed(Before.Layout.Transit, TEXT("North"));
	if (!TestNotNull(TEXT("the north station"), North))
	{
		return true;
	}
	const TStrongObjectPtr<UDreamCityOverrides> Overrides(NewObject<UDreamCityOverrides>());
	Overrides->FindOrAddStation(North->Id).Share = 0.6f;
	FDreamCityId Gone = North->Id;
	Gone.Value ^= 0x5A5A;
	Overrides->FindOrAddStation(Gone).Share = 0.1f;
	const FDreamCityBuiltCity After = DreamCity::Project::BuildCity(City, nullptr, nullptr, Overrides.Get());
	const FDreamCityStation* Moved = StationNamed(After.Layout.Transit, TEXT("North"));
	const double Length = DreamCity::Transit::LengthOf(After.Layout.Transit.Lines[0]);
	TestTrue(FString::Printf(TEXT("moved to 60%% of its line: %.0f of %.0f cm"), Moved ? Moved->Along : -1.0, Length), Moved && FMath::IsNearlyEqual(Moved->Along, Length * 0.6, 1.0));
	TestTrue(TEXT("the others where they were"), StationNamed(After.Layout.Transit, TEXT("West"))->Along == StationNamed(Before.Layout.Transit, TEXT("West"))->Along);
	TestTrue(TEXT("a station the city no longer has is said"), Says(After.Diagnostics, TEXT("DCT6004")));
	return true;
}

#endif
