// Copyright DreamMoon. All Rights Reserved.

// Interchanges: the ramps of a diamond and a cloverleaf start and end on the roads they leave and join, at their heights,
// each on a level of its own; laid out, every ramp's lane is reached and leads on, onto and off the freeways on the kerb's
// side; and what cannot be built is said.

#include "DreamCityCity.h"
#include "DreamCityInterchanges.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityInterchangeTests
{
	using namespace DreamCityTests;

	const TCHAR* const DiamondCity = TEXT(R"DCT(city Diamond(Seed = 15)
{
    Boundary = rect(Size = (1400m, 800m));

    network {
        Way    = line((-690m, 0m, 8m), (690m, 0m, 8m), Class = Freeway, Level = 1);
        Avenue = line((0m, -390m), (0m, 390m), Class = Street);
        interchange Junction9 { Over = Way; Under = Avenue; Type = Diamond; Class = Ramp; Reach = 220m; Spread = 60m; }
        class Freeway { Width = 20m; Sidewalk = 0m; Lanes = (2, 2); Median = 2m; Priority = 5; Access = Controlled; Speed = 100; }
        class Ramp    { Width = 5m; Sidewalk = 0m; Lanes = 1; Priority = 3; Speed = 60; }
        class Street  { Width = 10m; Sidewalk = 2m; Lanes = (1, 1); Crossing = 3m; }
    }

    district Town {
        Fill = none;
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
    }
}
)DCT");

	const TCHAR* const CloverleafCity = TEXT(R"DCT(city Clover(Seed = 16)
{
    Boundary = rect(Size = (1600m, 1600m));

    network {
        EastWest   = line((-790m, 0m, 8m), (790m, 0m, 8m), Class = Freeway, Level = 1);
        NorthSouth = line((0m, -790m, 16m), (0m, 790m, 16m), Class = Freeway, Level = 2);
        interchange Clover { Over = NorthSouth; Under = EastWest; Type = Cloverleaf; Class = Ramp; Radius = 45m; }
        class Freeway { Width = 20m; Sidewalk = 0m; Lanes = (2, 2); Median = 2m; Priority = 5; Access = Controlled; Speed = 100; }
        class Ramp    { Width = 5m; Sidewalk = 0m; Lanes = 1; Priority = 3; Speed = 60; }
    }

    district Town {
        Fill = none;
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
    }
}
)DCT");

	FDreamCityCompiledCity Compile(FAutomationTestBase& Test, const TCHAR* const Path, const FString& Text, const bool bQuiet = false)
	{
		FFileTable Files = SmallFiles();
		Files.Texts.Add(Path, Text);
		FDreamCityCompiledCity City = DreamCity::Project::CompileCity(Path, SmallSources(Files));
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			if (!bQuiet && Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		return City;
	}

	FName ClassOfLane(const FDreamCityLayout& Layout, const int32 Lane)
	{
		const int32 SubEdge = Layout.Network.FindSubEdge(Layout.Traffic.Lanes[Lane].SubEdge);
		return SubEdge == INDEX_NONE ? NAME_None : Layout.Network.SubEdges[SubEdge].Class;
	}

	/** Of the ramps' lanes, how many lead nowhere or are reached by nothing, and how many movements onto or off a freeway turn
	 *  across it. */
	void Count(const FDreamCityLayout& Layout, int32& OutRampLanes, int32& OutStranded, int32& OutAcross)
	{
		const FName Ramp(TEXT("Ramp"));
		const FName Freeway(TEXT("Freeway"));
		TArray<int32> Reached;
		Reached.Init(0, Layout.Traffic.Lanes.Num());
		OutAcross = 0;
		for (const FDreamCityMovement& Movement : Layout.Traffic.Movements)
		{
			++Reached[Movement.To];
			const bool bOntoOrOff = (ClassOfLane(Layout, Movement.From) == Freeway) != (ClassOfLane(Layout, Movement.To) == Freeway);
			OutAcross += bOntoOrOff && Movement.Turn != EDreamCityTurn::Right && (ClassOfLane(Layout, Movement.From) == Freeway || ClassOfLane(Layout, Movement.To) == Freeway) ? 1 : 0;
		}
		OutRampLanes = 0;
		OutStranded = 0;
		for (int32 Lane = 0; Lane < Layout.Traffic.Lanes.Num(); ++Lane)
		{
			if (ClassOfLane(Layout, Lane) == Ramp)
			{
				++OutRampLanes;
				OutStranded += Layout.Traffic.Lanes[Lane].NumMovements == 0 || Reached[Lane] == 0 ? 1 : 0;
			}
		}
	}
}

using namespace DreamCityInterchangeTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInterchangeLinesTest, "DreamCity.Layout.Interchange.RampsStartAndEndOnTheRoadsAtTheirHeights",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInterchangeLinesTest::RunTest(const FString& Parameters)
{
	const TArray<FVector> Over = { FVector(-60000, 0, 800), FVector(60000, 0, 800) };
	const TArray<FVector> Under = { FVector(0, -40000, 0), FVector(0, 40000, 0) };
	const auto OnLine = [](const TArray<FVector>& Line, const FVector& Point)
	{
		const FVector2D A(Line[0]);
		const FVector2D B(Line.Last());
		const FVector2D P(Point);
		const FVector2D Closest = A + (B - A) * FMath::Clamp(FVector2D::DotProduct(P - A, B - A) / (B - A).SizeSquared(), 0.0, 1.0);
		return FVector2D::Distance(Closest, P) < 1.0 && FMath::Abs(Point.Z - Line[0].Z) < 1.0;
	};

	FDreamCityInterchangeSpec Spec;
	TArray<FDreamCityRampLine> Ramps;
	FString Why;
	TestTrue(TEXT("a diamond is made"), DreamCity::MakeInterchange(Over, Under, Spec, Ramps, Why));
	if (TestEqual(TEXT("of four ramps"), Ramps.Num(), 4))
	{
		for (const FDreamCityRampLine& Ramp : Ramps)
		{
			const TArray<FVector>& From = Ramp.bFromOver ? Over : Under;
			const TArray<FVector>& To = Ramp.bFromOver ? Under : Over;
			TestTrue(FString::Printf(TEXT("%s starts on the road it leaves, at its height"), *Ramp.Label), OnLine(From, Ramp.Points[0]));
			TestTrue(FString::Printf(TEXT("%s ends on the road it joins, at its height"), *Ramp.Label), OnLine(To, Ramp.Points.Last()));
			// Traffic keeps right: going east along Over the ramps are on its right, +Y.
			const bool bEast = Ramp.Label.StartsWith(TEXT("Over+"));
			TestTrue(FString::Printf(TEXT("%s keeps to the kerb's side"), *Ramp.Label), Ramp.Points[Ramp.Points.Num() / 2].Y * (bEast ? 1.0 : -1.0) > 0.0);
		}
	}

	Spec.Type = EDreamCityInterchangeType::Cloverleaf;
	TArray<FVector> High = Under;
	for (FVector& Point : High)
	{
		Point.Z = 1600.0;
	}
	TestTrue(TEXT("a cloverleaf is made"), DreamCity::MakeInterchange(High, Over, Spec, Ramps, Why));
	if (TestEqual(TEXT("of eight ramps"), Ramps.Num(), 8))
	{
		for (const FDreamCityRampLine& Ramp : Ramps)
		{
			const TArray<FVector>& From = Ramp.bFromOver ? High : Over;
			const TArray<FVector>& To = Ramp.bFromOver ? Over : High;
			TestTrue(FString::Printf(TEXT("%s starts and ends on its roads, at their heights"), *Ramp.Label), OnLine(From, Ramp.Points[0]) && OnLine(To, Ramp.Points.Last()));
			// A loop leaves its road and joins the other less than 30 degrees off their ways, tapers both, and turns more than
			// half round between them.
			if (Ramp.Label.EndsWith(TEXT(".Left")))
			{
				const FVector2D Leaving = FVector2D(Ramp.Points[1] - Ramp.Points[0]).GetSafeNormal();
				const FVector2D Joining = FVector2D(Ramp.Points.Last() - Ramp.Points[Ramp.Points.Num() - 2]).GetSafeNormal();
				const FVector2D FromWay = FVector2D(From.Last() - From[0]).GetSafeNormal();
				const FVector2D ToWay = FVector2D(To.Last() - To[0]).GetSafeNormal();
				TestTrue(FString::Printf(TEXT("%s leaves its road at a taper"), *Ramp.Label), FMath::Abs(FVector2D::DotProduct(Leaving, FromWay)) > FMath::Cos(FMath::DegreesToRadians(30.0)));
				TestTrue(FString::Printf(TEXT("%s joins the other at a taper"), *Ramp.Label), FMath::Abs(FVector2D::DotProduct(Joining, ToWay)) > FMath::Cos(FMath::DegreesToRadians(30.0)));
				double Turned = 0.0;
				for (int32 Index = 1; Index + 1 < Ramp.Points.Num(); ++Index)
				{
					const FVector2D A = FVector2D(Ramp.Points[Index] - Ramp.Points[Index - 1]).GetSafeNormal();
					const FVector2D B = FVector2D(Ramp.Points[Index + 1] - Ramp.Points[Index]).GetSafeNormal();
					Turned += FMath::Atan2(FVector2D::CrossProduct(A, B), FVector2D::DotProduct(A, B));
				}
				TestTrue(FString::Printf(TEXT("%s turns more than half round (%.0f degrees)"), *Ramp.Label, FMath::RadiansToDegrees(Turned)), FMath::Abs(Turned) > UE_DOUBLE_PI);
			}
		}
	}

	TestFalse(TEXT("roads that do not cross make none"), DreamCity::MakeInterchange(Over, { FVector(0, 1000, 0), FVector(0, 40000, 0) }, Spec, Ramps, Why));
	TestTrue(TEXT("and say so"), Why.Contains(TEXT("do not cross")));
	TArray<FVector> Low = Over;
	Low[0].Z = Low[1].Z = 300.0;
	TestFalse(TEXT("a road over too little above makes none"), DreamCity::MakeInterchange(Low, Under, FDreamCityInterchangeSpec(), Ramps, Why));
	TestTrue(TEXT("and says how high"), Why.Contains(TEXT("5 m")));
	FDreamCityInterchangeSpec Far;
	Far.Reach = 90000.0;
	TestFalse(TEXT("ramps beyond a road's end make none"), DreamCity::MakeInterchange(Over, Under, Far, Ramps, Why));
	TestTrue(TEXT("and say so"), Why.Contains(TEXT("beyond its end")));
	// Outer ramps would run into loops that reach further out than they pass.
	FDreamCityInterchangeSpec Crowded;
	Crowded.Type = EDreamCityInterchangeType::Cloverleaf;
	Crowded.Outer = 15000.0;
	TestFalse(TEXT("outer ramps too near the loops make none"), DreamCity::MakeInterchange(High, Over, Crowded, Ramps, Why));
	TestTrue(FString::Printf(TEXT("and say how far out they have to be (%s)"), *Why), Why.Contains(TEXT("Outer has to be")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInterchangeDiamondTest, "DreamCity.Layout.Interchange.ADiamondsRampsAreRoadsOfTheirOwnLevelsThatTrafficTakes",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInterchangeDiamondTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = Compile(*this, TEXT("Cities/Diamond.dct"), DiamondCity);
	TArray<int32> Levels;
	for (const FDreamCityRoad& Road : City.Definition.Roads)
	{
		if (Road.Class == FName(TEXT("Ramp")))
		{
			Levels.AddUnique(Road.Layer);
		}
	}
	TestEqual(TEXT("four ramps, each on a level of its own above the freeway"), Levels.Num(), 4);
	TestTrue(TEXT("above it"), !Levels.ContainsByPredicate([](const int32 Level) { return Level <= 1; }));

	const FDreamCityLayout Layout = DreamCity::BuildCity(City.Definition);
	int32 Joins = 0;
	for (const FDreamCityNode& Node : Layout.Network.Nodes)
	{
		Joins += Node.Links.Num() >= 3 ? 1 : 0;
	}
	TestEqual(TEXT("two ramps meet the freeway at each of two places, and the street at each of two"), Joins, 4);
	int32 RampLanes = 0;
	int32 Stranded = 0;
	int32 Across = 0;
	Count(Layout, RampLanes, Stranded, Across);
	TestEqual(TEXT("a lane for each ramp"), RampLanes, 4);
	TestEqual(TEXT("every ramp's lane is reached and leads on"), Stranded, 0);
	TestEqual(TEXT("onto and off the freeway only on the kerb's side"), Across, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInterchangeCloverleafTest, "DreamCity.Layout.Interchange.ACloverleafTakesEveryWayOntoTheOtherOnTheKerbsSide",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInterchangeCloverleafTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = Compile(*this, TEXT("Cities/Clover.dct"), CloverleafCity);
	const FDreamCityLayout Layout = DreamCity::BuildCity(City.Definition);
	int32 RampLanes = 0;
	int32 Stranded = 0;
	int32 Across = 0;
	Count(Layout, RampLanes, Stranded, Across);
	TestEqual(TEXT("eight ramps, a lane each"), RampLanes, 8);
	TestEqual(TEXT("every ramp's lane is reached and leads on"), Stranded, 0);
	TestEqual(TEXT("onto and off the freeways only on the kerb's side"), Across, 0);
	// Each ramp, loops too, leaves and joins a freeway by a taper, never at a junction with a face across the freeway.
	int32 Meets = 0;
	int32 Tapers = 0;
	for (int32 Node = 0; Node < Layout.Network.Nodes.Num() && Node < Layout.Streets.Junctions.Num(); ++Node)
	{
		if (Layout.Network.Nodes[Node].Links.Num() >= 3)
		{
			++Meets;
			Tapers += Layout.Streets.Junctions[Node].bMerge ? 1 : 0;
		}
	}
	TestTrue(FString::Printf(TEXT("the ramps meet the freeways (%d places)"), Meets), Meets >= 8);
	TestEqual(TEXT("everywhere by a taper"), Tapers, Meets);
	// Between two of those places on a freeway, the lanes their ramps speed up and slow down in share it: no taper reaches
	// into another's.
	const auto Inside = [](const FVector2D& Point, const TArray<FVector2D>& Ring)
	{
		bool bIn = false;
		for (int32 Index = 0, Previous = Ring.Num() - 1; Index < Ring.Num(); Previous = Index++)
		{
			const FVector2D& A = Ring[Previous];
			const FVector2D& B = Ring[Index];
			if ((A.Y > Point.Y) != (B.Y > Point.Y) && Point.X < A.X + (Point.Y - A.Y) * (B.X - A.X) / (B.Y - A.Y))
			{
				bIn = !bIn;
			}
		}
		return bIn;
	};
	int32 Overlaps = 0;
	for (int32 First = 0; First < Layout.Streets.Junctions.Num(); ++First)
	{
		for (int32 Second = 0; Second < Layout.Streets.Junctions.Num(); ++Second)
		{
			if (First == Second)
			{
				continue;
			}
			for (const TArray<FVector2D>& Taper : Layout.Streets.Junctions[First].Tapers)
			{
				for (const TArray<FVector2D>& Other : Layout.Streets.Junctions[Second].Tapers)
				{
					// The middle of each edge of the one, a little in: in the other, it overlaps.
					for (int32 Corner = 0; Corner < Taper.Num(); ++Corner)
					{
						const FVector2D Middle = (Taper[Corner] + Taper[(Corner + 1) % Taper.Num()]) * 0.5;
						FVector2D Centre = FVector2D::ZeroVector;
						for (const FVector2D& Point : Taper)
						{
							Centre += Point / Taper.Num();
						}
						Overlaps += Inside(FMath::Lerp(Middle, Centre, 0.05), Other) ? 1 : 0;
					}
				}
			}
		}
	}
	TestEqual(TEXT("no taper lies over another"), Overlaps, 0);

	// What cannot be built is said: two roads on one level, a ramp class not declared, a road not drawn.
	const FString OneLevel = FString(CloverleafCity).Replace(TEXT("Class = Freeway, Level = 2"), TEXT("Class = Freeway, Level = 1"));
	const FDreamCityCompiledCity Flat = Compile(*this, TEXT("Cities/Flat.dct"), OneLevel, true);
	TestTrue(TEXT("roads on one level"), Flat.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& D) { return D.Message.Contains(TEXT("on one level")); }));
	const FDreamCityCompiledCity NoClass = Compile(*this, TEXT("Cities/NoClass.dct"), FString(CloverleafCity).Replace(TEXT("Class = Ramp; Radius"), TEXT("Class = Slip; Radius")), true);
	TestTrue(TEXT("a ramp class not declared"), NoClass.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& D) { return D.Message.Contains(TEXT("no class Slip")); }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInterchangeTightLoopsTest, "DreamCity.Layout.Interchange.ATightLoopMeetsItsJunctionsWhereTheyCutIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInterchangeTightLoopsTest::RunTest(const FString& Parameters)
{
	// A loop bends hard before the junction's cut where it meets a freeway at a shallow angle: its surface runs straight from
	// the node as far as the cut and a run-out past it, so it meets the junction where the junction cut it, with no gap
	// between them and no parapet across it.
	const FString Tight = FString(CloverleafCity).Replace(TEXT("Radius = 45m;"), TEXT("Radius = 30m; Outer = 210m;"))
		.Replace(TEXT("class Freeway { Width = 20m;"), TEXT("class Freeway { Width = 22m;")).Replace(TEXT("class Ramp    { Width = 5m;"), TEXT("class Ramp    { Width = 5.5m;"));
	const FDreamCityCompiledCity City = Compile(*this, TEXT("Cities/Tight.dct"), Tight);
	const FDreamCityLayout Layout = DreamCity::BuildCity(City.Definition);
	int32 CutOff = 0;
	for (const FDreamCityDiagnostic& Diagnostic : Layout.Diagnostics)
	{
		if (Diagnostic.Code == TEXT("DCT5206"))
		{
			++CutOff;
			AddInfo(Diagnostic.ToString());
		}
	}
	TestEqual(TEXT("no road cut off its centreline"), CutOff, 0);
	int32 RampLanes = 0;
	int32 Stranded = 0;
	int32 Across = 0;
	Count(Layout, RampLanes, Stranded, Across);
	TestEqual(TEXT("eight ramps, a lane each"), RampLanes, 8);
	TestEqual(TEXT("every ramp's lane is reached and leads on"), Stranded, 0);
	return true;
}

#endif
