// Copyright DreamMoon. All Rights Reserved.

// Interchanges: the ramps of a diamond, a cloverleaf, a stack and a trumpet start and end on the roads they leave and join,
// at their heights, each on a level of its own; a stack's flyovers pass 5 m clear of the roads and of one another where they
// cross, climbing no more steeply than they may; a trumpet's loop and the ramp round it split from its stem's end and lie
// over nothing; laid out, every ramp's lane is reached and leads on, onto and off the freeways on the kerb's side; and what
// cannot be built is said.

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

	const TCHAR* const StackCity = TEXT(R"DCT(city Stack(Seed = 18)
{
    Boundary = rect(Size = (1600m, 1600m));

    network {
        EastWest   = line((-790m, 0m, 8m), (790m, 0m, 8m), Class = Freeway, Level = 1);
        NorthSouth = line((0m, -790m, 16m), (0m, 790m, 16m), Class = Freeway, Level = 2);
        interchange Stack { Over = NorthSouth; Under = EastWest; Type = Stack; Class = Ramp; }
        class Freeway { Width = 20m; Sidewalk = 0m; Lanes = (2, 2); Median = 2m; Priority = 5; Access = Controlled; Speed = 100; }
        class Ramp    { Width = 5m; Sidewalk = 0m; Lanes = 1; Priority = 3; Speed = 60; }
    }

    district Town {
        Fill = none;
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
    }
}
)DCT");

	const TCHAR* const TrumpetCity = TEXT(R"DCT(city Trumpet(Seed = 19)
{
    Boundary = rect(Size = (1600m, 1600m));

    network {
        EastWest = line((-790m, 0m, 8m), (790m, 0m, 8m), Class = Freeway, Level = 1);
        Spur     = line((0m, -790m, 16m), (0m, 60m, 16m), Class = Freeway, Level = 2);
        interchange Bell { Over = Spur; Under = EastWest; Type = Trumpet; Class = Ramp; }
        class Freeway { Width = 20m; Sidewalk = 0m; Lanes = (2, 2); Median = 2m; Priority = 5; Access = Controlled; Speed = 100; }
        class Ramp    { Width = 5m; Sidewalk = 0m; Lanes = 1; Priority = 3; Speed = 60; }
    }

    district Town {
        Fill = none;
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
    }
}
)DCT");

	/** Points along a line no further apart than Step, heights kept. */
	TArray<FVector> Dense(const TArray<FVector>& Line, const double Step)
	{
		TArray<FVector> Out;
		for (int32 Index = 0; Index + 1 < Line.Num(); ++Index)
		{
			const int32 Count = FMath::Max(1, FMath::CeilToInt32(FVector2D::Distance(FVector2D(Line[Index]), FVector2D(Line[Index + 1])) / Step));
			for (int32 Part = 0; Part < Count; ++Part)
			{
				Out.Add(FMath::Lerp(Line[Index], Line[Index + 1], double(Part) / Count));
			}
		}
		Out.Add(Line.Last());
		return Out;
	}

	/** Where two lines, each a deck HalfA and HalfB wide either side, lie over one another in plan less than Least apart in
	 *  height, away from Ends (cm) of either's ends: how many such places, and the nearest in height of them. */
	int32 TooClose(const TArray<FVector>& A, const double HalfA, const TArray<FVector>& B, const double HalfB, const double Least, const double Ends, double& OutNearest)
	{
		const TArray<FVector> PointsA = Dense(A, 100.0);
		const TArray<FVector> PointsB = Dense(B, 100.0);
		const FVector2D EndsOf[4] = { FVector2D(A[0]), FVector2D(A.Last()), FVector2D(B[0]), FVector2D(B.Last()) };
		int32 Found = 0;
		for (const FVector& Point : PointsA)
		{
			const FVector2D Plan(Point);
			bool bNearEnd = false;
			for (const FVector2D& End : EndsOf)
			{
				bNearEnd |= FVector2D::Distance(Plan, End) < Ends;
			}
			if (bNearEnd)
			{
				continue;
			}
			for (const FVector& Other : PointsB)
			{
				if (FVector2D::Distance(Plan, FVector2D(Other)) < HalfA + HalfB && FMath::Abs(Point.Z - Other.Z) < Least)
				{
					++Found;
					OutNearest = FMath::Min(OutNearest, FMath::Abs(Point.Z - Other.Z));
					break;
				}
			}
		}
		return Found;
	}

	FName ClassOfLane(const FDreamCityLayout& Layout, const int32 Lane)
	{
		const int32 SubEdge = Layout.Network.FindSubEdge(Layout.Traffic.Lanes[Lane].SubEdge);
		return SubEdge == INDEX_NONE ? NAME_None : Layout.Network.SubEdges[SubEdge].Class;
	}

	/** How many movements from one ramp's lane into another's turn back, more than a right angle. */
	int32 TurnedBack(const FDreamCityLayout& Layout)
	{
		const FName Ramp(TEXT("Ramp"));
		int32 Back = 0;
		for (const FDreamCityMovement& Movement : Layout.Traffic.Movements)
		{
			if (ClassOfLane(Layout, Movement.From) != Ramp || ClassOfLane(Layout, Movement.To) != Ramp)
			{
				continue;
			}
			const TArray<FVector>& From = Layout.Traffic.Lanes[Movement.From].Points;
			const TArray<FVector>& To = Layout.Traffic.Lanes[Movement.To].Points;
			const FVector2D In = FVector2D(From.Last() - From[From.Num() - 2]).GetSafeNormal();
			const FVector2D Out = FVector2D(To[1] - To[0]).GetSafeNormal();
			Back += FVector2D::DotProduct(In, Out) < 0.0 ? 1 : 0;
		}
		return Back;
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

	// Crossing nothing, a cloverleaf's ramps ease evenly between their ends' heights.
	for (const FDreamCityRampLine& Ramp : Ramps)
	{
		double Run = 0.0;
		double Length = 0.0;
		for (int32 Index = 1; Index < Ramp.Points.Num(); ++Index)
		{
			Length += FVector2D::Distance(FVector2D(Ramp.Points[Index - 1]), FVector2D(Ramp.Points[Index]));
		}
		double Off = 0.0;
		for (int32 Index = 0; Index < Ramp.Points.Num(); ++Index)
		{
			Run += Index > 0 ? FVector2D::Distance(FVector2D(Ramp.Points[Index - 1]), FVector2D(Ramp.Points[Index])) : 0.0;
			const double U = Run / Length;
			Off = FMath::Max(Off, FMath::Abs(Ramp.Points[Index].Z - FMath::Lerp(Ramp.Points[0].Z, Ramp.Points.Last().Z, U * U * (3.0 - 2.0 * U))));
		}
		TestTrue(FString::Printf(TEXT("%s eases evenly (%.2f cm off)"), *Ramp.Label, Off), Off < 0.01);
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInterchangeStackLinesTest, "DreamCity.Layout.Interchange.AStacksFlyoversPassClearOfTheRoadsAndOfOneAnother",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInterchangeStackLinesTest::RunTest(const FString& Parameters)
{
	// A road 16 m up along Y over one 8 m up along X.
	const TArray<FVector> High = { FVector(0, -90000, 1600), FVector(0, 90000, 1600) };
	const TArray<FVector> Low = { FVector(-90000, 0, 800), FVector(90000, 0, 800) };
	FDreamCityInterchangeSpec Spec;
	Spec.Type = EDreamCityInterchangeType::Stack;
	Spec.Reach = 40000.0;
	TArray<FDreamCityRampLine> Ramps;
	FString Why;
	if (!TestTrue(FString::Printf(TEXT("a stack is made (%s)"), *Why), DreamCity::MakeInterchange(High, Low, Spec, Ramps, Why)) || !TestEqual(TEXT("of eight ramps"), Ramps.Num(), 8))
	{
		return true;
	}
	for (const FDreamCityRampLine& Ramp : Ramps)
	{
		const TArray<FVector>& From = Ramp.bFromOver ? High : Low;
		const TArray<FVector>& To = Ramp.bFromOver ? Low : High;
		TestTrue(FString::Printf(TEXT("%s starts and ends on its roads, at their heights"), *Ramp.Label),
			FMath::Abs(Ramp.Points[0].Z - From[0].Z) < 1.0 && FMath::Abs(Ramp.Points.Last().Z - To[0].Z) < 1.0
			&& FMath::Abs(FVector2D(Ramp.Points[0]).X * (Ramp.bFromOver ? 1.0 : 0.0) + FVector2D(Ramp.Points[0]).Y * (Ramp.bFromOver ? 0.0 : 1.0)) < 1.0);
		// It climbs and falls no more steeply than it may.
		double Steepest = 0.0;
		for (int32 Index = 1; Index < Ramp.Points.Num(); ++Index)
		{
			const double Run = FVector2D::Distance(FVector2D(Ramp.Points[Index - 1]), FVector2D(Ramp.Points[Index]));
			Steepest = Run > 1.0 ? FMath::Max(Steepest, FMath::Abs(Ramp.Points[Index].Z - Ramp.Points[Index - 1].Z) / Run) : Steepest;
		}
		TestTrue(FString::Printf(TEXT("%s climbs at %.1f%% at most"), *Ramp.Label, Steepest * 100.0), Steepest <= Spec.Grade + 0.001);
		// A flyover passes over both roads close by the crossing; an outer ramp keeps round the outside of the flyovers.
		double Nearest = TNumericLimits<double>::Max();
		for (const FVector& Point : Ramp.Points)
		{
			Nearest = FMath::Min(Nearest, FVector2D(Point).Size());
		}
		if (Ramp.Label.EndsWith(TEXT(".Left")))
		{
			TestTrue(FString::Printf(TEXT("%s sweeps close by the crossing (%.0f m)"), *Ramp.Label, Nearest / 100.0), Nearest < 0.2 * Spec.Reach);
		}
		else
		{
			TestTrue(FString::Printf(TEXT("%s keeps out (%.0f m)"), *Ramp.Label, Nearest / 100.0), Nearest > 0.4 * Spec.Reach);
		}
	}
	// Wherever a ramp lies over a road or another ramp, away from where it leaves and joins, it is 5 m above or below it.
	const double Ends = 8000.0;
	double Nearest = TNumericLimits<double>::Max();
	int32 Close = 0;
	for (int32 First = 0; First < Ramps.Num(); ++First)
	{
		Close += TooClose(Ramps[First].Points, Spec.RampHalfWidth, High, Spec.OverHalfWidth, 500.0, Ends, Nearest);
		Close += TooClose(Ramps[First].Points, Spec.RampHalfWidth, Low, Spec.UnderHalfWidth, 500.0, Ends, Nearest);
		for (int32 Second = First + 1; Second < Ramps.Num(); ++Second)
		{
			Close += TooClose(Ramps[First].Points, Spec.RampHalfWidth, Ramps[Second].Points, Spec.RampHalfWidth, 500.0, Ends, Nearest);
		}
	}
	TestEqual(FString::Printf(TEXT("no deck within 5 m over or under another (nearest %.0f cm)"), Close ? Nearest : 0.0), Close, 0);
	// The four flyovers cross one another, two tiers of them.
	int32 Crossings = 0;
	for (int32 First = 0; First < Ramps.Num(); ++First)
	{
		for (int32 Second = First + 1; Second < Ramps.Num(); ++Second)
		{
			double Unused = TNumericLimits<double>::Max();
			Crossings += Ramps[First].Label.EndsWith(TEXT(".Left")) && Ramps[Second].Label.EndsWith(TEXT(".Left"))
				&& TooClose(Ramps[First].Points, Spec.RampHalfWidth, Ramps[Second].Points, Spec.RampHalfWidth, 100000.0, Ends, Unused) > 0 ? 1 : 0;
		}
	}
	TestEqual(TEXT("each flyover over or under the two of the other tier"), Crossings, 4);

	// What cannot be built is said: outer ramps among the flyovers, flyovers too short to climb over one another.
	FDreamCityInterchangeSpec Crowded = Spec;
	Crowded.Outer = Spec.Reach;
	TestFalse(TEXT("outer ramps among the flyovers make none"), DreamCity::MakeInterchange(High, Low, Crowded, Ramps, Why));
	TestTrue(FString::Printf(TEXT("and say how far out they have to be (%s)"), *Why), Why.Contains(TEXT("Outer has to be")));
	FDreamCityInterchangeSpec Short = Spec;
	Short.Reach = 8000.0;
	Short.Outer = 20000.0;
	TestFalse(TEXT("flyovers too short to climb make none"), DreamCity::MakeInterchange(High, Low, Short, Ramps, Why));
	TestTrue(FString::Printf(TEXT("and say so (%s)"), *Why), Why.Contains(TEXT("cannot pass")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInterchangeStackTest, "DreamCity.Layout.Interchange.AStackTakesEveryWayOntoTheOtherOnTheKerbsSide",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInterchangeStackTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = Compile(*this, TEXT("Cities/Stack.dct"), StackCity);
	const FDreamCityLayout Layout = DreamCity::BuildCity(City.Definition);
	int32 RampLanes = 0;
	int32 Stranded = 0;
	int32 Across = 0;
	Count(Layout, RampLanes, Stranded, Across);
	TestEqual(TEXT("eight ramps, a lane each"), RampLanes, 8);
	TestEqual(TEXT("every ramp's lane is reached and leads on"), Stranded, 0);
	TestEqual(TEXT("onto and off the freeways only on the kerb's side"), Across, 0);
	TestEqual(TEXT("no ramp turns back into another across the freeway between them"), TurnedBack(Layout), 0);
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
	int32 CutOff = 0;
	for (const FDreamCityDiagnostic& Diagnostic : Layout.Diagnostics)
	{
		AddInfo(Diagnostic.ToString());
		CutOff += Diagnostic.Code == TEXT("DCT5206") ? 1 : 0;
	}
	TestEqual(TEXT("no road cut off its centreline"), CutOff, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInterchangeTrumpetLinesTest, "DreamCity.Layout.Interchange.ATrumpetsStemSplitsIntoALoopAndARampRoundIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInterchangeTrumpetLinesTest::RunTest(const FString& Parameters)
{
	// A stem 16 m up along Y, ending 60 m past a through road 8 m up along X.
	const TArray<FVector> Stem = { FVector(0, -90000, 1600), FVector(0, 6000, 1600) };
	const TArray<FVector> Through = { FVector(-90000, 0, 800), FVector(90000, 0, 800) };
	FDreamCityInterchangeSpec Spec;
	Spec.Type = EDreamCityInterchangeType::Trumpet;
	TArray<FDreamCityRampLine> Ramps;
	FString Why;
	if (!TestTrue(FString::Printf(TEXT("a trumpet is made (%s)"), *Why), DreamCity::MakeInterchange(Stem, Through, Spec, Ramps, Why)) || !TestEqual(TEXT("of four ramps"), Ramps.Num(), 4))
	{
		return true;
	}
	const FVector2D End(Stem.Last());
	int32 AtEnd = 0;
	for (const FDreamCityRampLine& Ramp : Ramps)
	{
		const TArray<FVector>& From = Ramp.bFromOver ? Stem : Through;
		const TArray<FVector>& To = Ramp.bFromOver ? Through : Stem;
		TestTrue(FString::Printf(TEXT("%s starts and ends at its roads' heights"), *Ramp.Label),
			FMath::Abs(Ramp.Points[0].Z - From[0].Z) < 1.0 && FMath::Abs(Ramp.Points.Last().Z - To[0].Z) < 1.0);
		const bool bAtEnd = FVector2D::Distance(FVector2D(Ramp.Points[0]), End) < 1.0 || FVector2D::Distance(FVector2D(Ramp.Points.Last()), End) < 1.0;
		AtEnd += bAtEnd ? 1 : 0;
		// Every ramp keeps to one side of the through road, the stem's end's for the two at its end, the other for the rest.
		bool bOneSide = true;
		for (int32 Index = 1; Index + 1 < Ramp.Points.Num(); ++Index)
		{
			bOneSide &= Ramp.Points[Index].Y * (bAtEnd ? 1.0 : -1.0) > -1.0;
		}
		TestTrue(FString::Printf(TEXT("%s keeps to its side of the through road"), *Ramp.Label), bOneSide);
		double Turned = 0.0;
		for (int32 Index = 1; Index + 1 < Ramp.Points.Num(); ++Index)
		{
			const FVector2D A = FVector2D(Ramp.Points[Index] - Ramp.Points[Index - 1]).GetSafeNormal();
			const FVector2D B = FVector2D(Ramp.Points[Index + 1] - Ramp.Points[Index]).GetSafeNormal();
			Turned += FMath::Atan2(FVector2D::CrossProduct(A, B), FVector2D::DotProduct(A, B));
		}
		if (Ramp.Label.EndsWith(TEXT(".Left")) && Ramp.bFromOver == false)
		{
			TestTrue(FString::Printf(TEXT("the loop %s turns round three quarters (%.0f degrees)"), *Ramp.Label, FMath::RadiansToDegrees(Turned)), FMath::Abs(Turned) > UE_DOUBLE_PI * 1.15);
		}
	}
	TestEqual(TEXT("the loop and the ramp round it start and end at the stem's end"), AtEnd, 2);
	// No ramp lies over another or over a road, away from where it leaves and joins.
	const double Ends = 8000.0;
	double Nearest = TNumericLimits<double>::Max();
	int32 Over = 0;
	for (int32 First = 0; First < Ramps.Num(); ++First)
	{
		Over += TooClose(Ramps[First].Points, Spec.RampHalfWidth, Through, Spec.UnderHalfWidth, 1e6, Ends, Nearest);
		Over += TooClose(Ramps[First].Points, Spec.RampHalfWidth, Stem, Spec.OverHalfWidth, 1e6, Ends, Nearest);
		for (int32 Second = First + 1; Second < Ramps.Num(); ++Second)
		{
			Over += TooClose(Ramps[First].Points, Spec.RampHalfWidth, Ramps[Second].Points, Spec.RampHalfWidth, 1e6, Ends, Nearest);
		}
	}
	TestEqual(TEXT("no ramp over another or over a road"), Over, 0);

	// What cannot be built is said: a stem ending too near the through road for a loop, and one ending far past it.
	TArray<FVector> Near = Stem;
	Near.Last().Y = 1500.0;
	TestFalse(TEXT("a stem ending too near makes none"), DreamCity::MakeInterchange(Near, Through, Spec, Ramps, Why));
	TestTrue(FString::Printf(TEXT("and says how far past it has to end (%s)"), *Why), Why.Contains(TEXT("has to end")));
	TArray<FVector> Far = Stem;
	Far.Last().Y = 60000.0;
	TestFalse(TEXT("a stem ending far past makes none"), DreamCity::MakeInterchange(Far, Through, Spec, Ramps, Why));
	TestTrue(FString::Printf(TEXT("and says so (%s)"), *Why), Why.Contains(TEXT("ends just past")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInterchangeTrumpetTest, "DreamCity.Layout.Interchange.ATrumpetTakesEveryWayOntoTheOtherOnTheKerbsSide",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInterchangeTrumpetTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = Compile(*this, TEXT("Cities/Trumpet.dct"), TrumpetCity);
	const FDreamCityLayout Layout = DreamCity::BuildCity(City.Definition);
	int32 RampLanes = 0;
	int32 Stranded = 0;
	int32 Across = 0;
	Count(Layout, RampLanes, Stranded, Across);
	TestEqual(TEXT("four ramps, a lane each"), RampLanes, 4);
	TestEqual(TEXT("every ramp's lane is reached and leads on"), Stranded, 0);
	TestEqual(TEXT("onto and off the freeways only on the kerb's side"), Across, 0);
	TestEqual(TEXT("no ramp turns back into another"), TurnedBack(Layout), 0);
	// Every place a ramp meets a freeway is a taper but the stem's end, where it splits into the loop and the ramp round it.
	int32 Meets = 0;
	int32 Tapers = 0;
	int32 Splits = 0;
	for (int32 Node = 0; Node < Layout.Network.Nodes.Num() && Node < Layout.Streets.Junctions.Num(); ++Node)
	{
		if (Layout.Network.Nodes[Node].Links.Num() >= 3)
		{
			++Meets;
			Tapers += Layout.Streets.Junctions[Node].bMerge ? 1 : 0;
			Splits += Layout.Network.Nodes[Node].Links.Num() == 3 && FVector2D::Distance(FVector2D(Layout.Network.Nodes[Node].Position), FVector2D(0.0, 6000.0)) < 100.0 ? 1 : 0;
		}
	}
	TestEqual(TEXT("the stem splits at its end"), Splits, 1);
	TestEqual(FString::Printf(TEXT("everywhere else by a taper (%d places)"), Meets), Tapers, Meets - 1);
	int32 CutOff = 0;
	for (const FDreamCityDiagnostic& Diagnostic : Layout.Diagnostics)
	{
		AddInfo(Diagnostic.ToString());
		CutOff += Diagnostic.Code == TEXT("DCT5206") ? 1 : 0;
	}
	TestEqual(TEXT("no road cut off its centreline"), CutOff, 0);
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
	TestEqual(TEXT("no ramp turns back into another across the freeway between them"), TurnedBack(Layout), 0);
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
