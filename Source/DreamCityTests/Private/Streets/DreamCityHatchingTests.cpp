// Copyright DreamMoon. All Rights Reserved.

// The zones hatched in yellow: where a road whose class says Channelize comes into a junction, what no traffic crosses of its
// face that reaches its edge -- here the ground before each median's nose, which the turns across sweep in front of, not the
// middle they ring round -- each piece clear of every way through it and of the kerbs, and none where no class says so; and a
// box on the lane at each stop of a line that says StopBox, as long as it says, reaching a metre past where a vehicle's front
// stands, within the lane, a metre clear of the crossings; and where a road whose class says KeepClear comes into a junction,
// a rectangle in the middle of its face square to its roads, a metre clear of its edge and of what else is hatched there,
// crossed by a grid or an X. The bake paints them all.

#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityHatching.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "DreamCityStreets.h"
#include "DreamCityTraffic.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityHatchingTests
{
	/** Two avenues crossing at the origin, two lanes each way either side of a 4 m median. */
	const TCHAR* const Crossroads = TEXT(R"DCT(city Hatched(Seed = 6)
{
    Boundary = rect(Size = (300m, 300m));
    network {
        Main  = line((-160m, 0m), (160m, 0m), Class = Avenue);
        Cross = line((0m, -160m), (0m, 160m), Class = Avenue);
        class Avenue { Width = 18m; Sidewalk = 3m; Lanes = (2, 2); Median = 4m; Corner = 8m; Crossing = 4m; Priority = 2; Channelize = {Channelize}; }
    }
    district All { Fill = none; }
}
)DCT");

	/** Four avenues round a square 200 m across, a bus line round inside it with a stop on each side. */
	const TCHAR* const Loop = TEXT(R"DCT(city Boxed(Seed = 8)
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
                {StopBox}
                stop Westside = (12m, 100m);
                stop Southside = (100m, 12m);
                stop Eastside = (188m, 100m);
                stop Northside = (100m, 188m);
            }
        }
    }
    district Town { Fill = none; }
}
)DCT");

	/** Two avenues crossing at the origin with no median, and a street ending on one of them 80 m east: a T. */
	const TCHAR* const Boxed = TEXT(R"DCT(city Boxed(Seed = 5)
{
    Boundary = rect(Size = (300m, 300m));
    network {
        Main  = line((-140m, 0m), (140m, 0m), Class = Avenue);
        Cross = line((0m, -140m), (0m, 140m), Class = Avenue);
        Side  = line((80m, 0m), (80m, 70m), Class = Street);
        class Avenue { Width = 14m; Sidewalk = 3m; Lanes = (2, 2); Corner = 6m; Crossing = 4m; Priority = 2; KeepClear = {KeepClear}; }
        class Street { Width = 8m; Sidewalk = 2m; Corner = 4m; Crossing = 3m; }
    }
    district All { Fill = none; }
}
)DCT");

	/** How far a point lies from a ring's edge. */
	double FromEdge(const FVector2D& Point, TConstArrayView<FVector2D> Ring)
	{
		double Nearest = TNumericLimits<double>::Max();
		for (int32 Index = 0, Previous = Ring.Num() - 1; Index < Ring.Num(); Previous = Index++)
		{
			const FVector2D Side = Ring[Index] - Ring[Previous];
			const double T = Side.SizeSquared() > 0.0 ? FMath::Clamp(FVector2D::DotProduct(Point - Ring[Previous], Side) / Side.SizeSquared(), 0.0, 1.0) : 0.0;
			Nearest = FMath::Min(Nearest, FVector2D::Distance(Point, Ring[Previous] + Side * T));
		}
		return Nearest;
	}

	FDreamCityBuiltCity Build(FAutomationTestBase& Test, const FString& Text)
	{
		DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
		Files.Texts.Add(TEXT("Cities/Hatched.dct"), Text);
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Hatched.dct"), DreamCityTests::SmallSources(Files));
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		return DreamCity::Project::BuildCity(City);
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

	double AreaOf(TConstArrayView<FVector2D> Ring)
	{
		double Twice = 0.0;
		for (int32 Index = 0, Previous = Ring.Num() - 1; Index < Ring.Num(); Previous = Index++)
		{
			Twice += FVector2D::CrossProduct(Ring[Previous], Ring[Index]);
		}
		return FMath::Abs(Twice) * 0.5;
	}

	double LengthOf(TConstArrayView<FVector> Points)
	{
		double Length = 0.0;
		for (int32 Index = 0; Index + 1 < Points.Num(); ++Index)
		{
			Length += FVector::Dist2D(Points[Index], Points[Index + 1]);
		}
		return Length;
	}

	/** How far a point lies from a lane's middle, and how far along the lane its nearest point is. */
	double Off(const FDreamCityLane& Lane, const FVector2D& Point, double& OutAlong)
	{
		double Best = TNumericLimits<double>::Max();
		double Start = 0.0;
		for (int32 Index = 0; Index + 1 < Lane.Points.Num(); ++Index)
		{
			const FVector2D A(Lane.Points[Index]);
			const FVector2D Ab = FVector2D(Lane.Points[Index + 1]) - A;
			const double T = Ab.SizeSquared() > 0.0 ? FMath::Clamp(FVector2D::DotProduct(Point - A, Ab) / Ab.SizeSquared(), 0.0, 1.0) : 0.0;
			const double Distance = FVector2D::Distance(Point, A + Ab * T);
			if (Distance < Best)
			{
				Best = Distance;
				OutAlong = Start + Ab.Size() * T;
			}
			Start += Ab.Size();
		}
		return Best;
	}

	int32 YellowTriangles(const FDreamCityLayout& Layout)
	{
		TArray<FDreamCitySurfaceMesh> Surfaces;
		DreamCity::BakeStreets(Layout, Surfaces);
		const FDreamCitySurfaceMesh* Yellow = Surfaces.FindByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::MarkingYellow; });
		return Yellow ? Yellow->Indices.Num() / 3 : 0;
	}
}

using namespace DreamCityHatchingTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityChannelsTest, "DreamCity.Streets.Hatching.WhatNoTrafficCrossesOfAJunctionIsHatched",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityChannelsTest::RunTest(const FString& Parameters)
{
	const FDreamCityBuiltCity Built = Build(*this, FString(Crossroads).Replace(TEXT("{Channelize}"), TEXT("true")));
	const FDreamCityLayout& Layout = Built.Layout;
	const int32 Node = Layout.Network.Nodes.IndexOfByPredicate([](const FDreamCityNode& Each) { return Each.Links.Num() == 4; });
	if (!TestTrue(TEXT("the avenues cross"), Node != INDEX_NONE))
	{
		return false;
	}
	const TArray<FDreamCityHatch> Hatches = DreamCity::Hatching::Channels(Layout);
	// Before each median's nose, where the turns across sweep in front of it; not the middle the turns across ring round.
	TestEqual(TEXT("a zone before each of the four medians' noses, none in the middle"), Hatches.Num(), 4);
	const FDreamCityJunction& Junction = Layout.Streets.Junctions[Node];
	for (const FDreamCityHatch& Hatch : Hatches)
	{
		TestEqual(TEXT("on the crossroads' face"), Hatch.Node, Node);
		TestTrue(FString::Printf(TEXT("big enough to read (%.1f m2)"), AreaOf(Hatch.Outline) / 10000.0), AreaOf(Hatch.Outline) >= DreamCity::Hatching::LeastArea - 1.0);
		FVector2D Middle = FVector2D::ZeroVector;
		for (const FVector2D& Corner : Hatch.Outline)
		{
			Middle += Corner / Hatch.Outline.Num();
		}
		TestTrue(TEXT("within the face"), InRing(Middle, Junction.Polygon));
		AddInfo(FString::Printf(TEXT("zone at %s, %.1f m2, %d corners, bars %s"), *Middle.ToString(), AreaOf(Hatch.Outline) / 10000.0, Hatch.Outline.Num(), *Hatch.Bars.ToString()));
		TestTrue(FString::Printf(TEXT("bars at 45 degrees, not along the way (%s)"), *Hatch.Bars.ToString()), FMath::Abs(FMath::Abs(Hatch.Bars.X) - FMath::Abs(Hatch.Bars.Y)) < 0.3);
		// No way through the junction crosses it: each keeps half its lane's width clear of it.
		int32 Crossed = 0;
		for (const FDreamCityMovement& Movement : Layout.Traffic.Movements)
		{
			if (Movement.Node != Node)
			{
				continue;
			}
			for (const FVector& Point : Layout.Traffic.PathOf(Movement, 33))
			{
				Crossed += InRing(FVector2D(Point), Hatch.Outline) ? 1 : 0;
			}
		}
		TestEqual(TEXT("no way through it"), Crossed, 0);
	}
	const int32 Painted = YellowTriangles(Layout);

	// A class that says nothing has none, and less yellow paint.
	const FDreamCityBuiltCity Plain = Build(*this, FString(Crossroads).Replace(TEXT("{Channelize}"), TEXT("false")));
	TestEqual(TEXT("none where no class says Channelize"), DreamCity::Hatching::Channels(Plain.Layout).Num(), 0);
	TestTrue(FString::Printf(TEXT("the bake paints them yellow (%d triangles, %d without)"), Painted, YellowTriangles(Plain.Layout)), Painted > YellowTriangles(Plain.Layout));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStopBoxesTest, "DreamCity.Streets.Hatching.ALineSaysHowLongTheBoxAtEachOfItsStopsIs",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStopBoxesTest::RunTest(const FString& Parameters)
{
	const FDreamCityBuiltCity Built = Build(*this, FString(Loop).Replace(TEXT("{StopBox}"), TEXT("StopBox = 18m;")));
	const FDreamCityTraffic& Traffic = Built.Layout.Traffic;
	if (!TestEqual(TEXT("the line"), Traffic.Lines.Num(), 1) || !TestEqual(TEXT("its four stops"), Traffic.Lines[0].Stops.Num(), 4))
	{
		return false;
	}
	TestEqual(TEXT("18 m"), Traffic.Lines[0].StopBox, 1800.0f);
	const TArray<FDreamCityHatch> Boxes = DreamCity::Hatching::StopBoxes(Built.Layout);
	TestEqual(TEXT("a box at each stop"), Boxes.Num(), 4);
	for (const FDreamCityHatch& Box : Boxes)
	{
		if (!TestTrue(TEXT("a stop's"), Box.Line == 0 && Traffic.Lines[0].Stops.IsValidIndex(Box.Stop) && Box.Node == INDEX_NONE))
		{
			continue;
		}
		const FDreamCityLineStop& Stop = Traffic.Lines[0].Stops[Box.Stop];
		const FDreamCityLane& Lane = Traffic.Lanes[Stop.Lane];
		TestTrue(FString::Printf(TEXT("as long as the line says (%.0f cm)"), LengthOf(Box.Along)), FMath::IsNearlyEqual(LengthOf(Box.Along), 1800.0, 1.0));
		double Along = 0.0;
		const double Aside = DreamCityHatchingTests::Off(Lane, FVector2D(Box.Along.Last()), Along);
		TestTrue(FString::Printf(TEXT("on the stop's lane, reaching a metre past a vehicle's front (%.0f cm along, the front %.0f)"), Along, Stop.Distance),
			Aside < 1.0 && FMath::IsNearlyEqual(Along, Stop.Distance + DreamCity::Hatching::StopBoxAhead, 1.0));
		// Within the lane's edges, clear of the lines between lanes.
		double Widest = 0.0;
		for (const FVector2D& Corner : Box.Outline)
		{
			double Ignored = 0.0;
			Widest = FMath::Max(Widest, DreamCityHatchingTests::Off(Lane, Corner, Ignored));
		}
		TestTrue(FString::Printf(TEXT("within the lane (%.0f cm off its middle, the lane %.0f wide)"), Widest, Lane.Width),
			FMath::IsNearlyEqual(Widest, Lane.Width * 0.5 - DreamCity::Hatching::StopBoxInset, 1.0));
		TestTrue(TEXT("at the lane's height"), FMath::IsNearlyEqual(Box.HeightAlong(FVector2D(Box.Along[1])), Box.Along[1].Z, 0.1));
	}
	const int32 Painted = YellowTriangles(Built.Layout);

	// A box long enough to reach back to its lane's start is cut a metre clear of the crossing there.
	{
		const FDreamCityBuiltCity Long = Build(*this, FString(Loop).Replace(TEXT("{StopBox}"), TEXT("StopBox = 150m;")));
		const TArray<FDreamCityHatch> LongBoxes = DreamCity::Hatching::StopBoxes(Long.Layout);
		TestEqual(TEXT("a long box at each stop"), LongBoxes.Num(), 4);
		for (const FDreamCityHatch& Box : LongBoxes)
		{
			const FDreamCityLane& Lane = Long.Layout.Traffic.Lanes[Long.Layout.Traffic.Lines[0].Stops[Box.Stop].Lane];
			const FDreamCityRoadSurface& Road = Long.Layout.Streets.Roads[Long.Layout.Network.FindSubEdge(Lane.SubEdge)];
			double Nearest = TNumericLimits<double>::Max();
			for (const FDreamCityRoadStrip* Strip : { &Road.StartCrossing, &Road.EndCrossing })
			{
				TArray<FVector2D> Over;
				for (const FVector& Point : Strip->Left)
				{
					Over.Add(FVector2D(Point));
				}
				for (int32 Index = Strip->Right.Num() - 1; Index >= 0; --Index)
				{
					Over.Add(FVector2D(Strip->Right[Index]));
				}
				for (const FVector2D& Corner : Box.Outline)
				{
					for (int32 Index = 0, Previous = Over.Num() - 1; Index < Over.Num(); Previous = Index++)
					{
						const FVector2D Side = Over[Index] - Over[Previous];
						const double T = Side.SizeSquared() > 0.0 ? FMath::Clamp(FVector2D::DotProduct(Corner - Over[Previous], Side) / Side.SizeSquared(), 0.0, 1.0) : 0.0;
						Nearest = FMath::Min(Nearest, InRing(Corner, Over) ? 0.0 : FVector2D::Distance(Corner, Over[Previous] + Side * T));
					}
				}
			}
			TestTrue(FString::Printf(TEXT("a metre clear of its road's crossings (%.0f cm)"), Nearest), Nearest >= DreamCity::Hatching::CrossingClear - 2.0);
		}
	}

	// A line that says nothing has none.
	const FDreamCityBuiltCity Plain = Build(*this, FString(Loop).Replace(TEXT("{StopBox}"), TEXT("")));
	TestEqual(TEXT("none where the line says nothing"), DreamCity::Hatching::StopBoxes(Plain.Layout).Num(), 0);
	TestTrue(FString::Printf(TEXT("the bake paints them yellow (%d triangles, %d without)"), Painted, YellowTriangles(Plain.Layout)), Painted > YellowTriangles(Plain.Layout));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityKeepClearTest, "DreamCity.Streets.Hatching.TheMiddleOfAJunctionIsABoxNobodyStopsIn",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityKeepClearTest::RunTest(const FString& Parameters)
{
	const FDreamCityBuiltCity Built = Build(*this, FString(Boxed).Replace(TEXT("{KeepClear}"), TEXT("Grid")));
	const FDreamCityLayout& Layout = Built.Layout;
	const int32 CrossNode = Layout.Network.Nodes.IndexOfByPredicate([](const FDreamCityNode& Each) { return Each.Links.Num() == 4; });
	const int32 Tee = Layout.Network.Nodes.IndexOfByPredicate([](const FDreamCityNode& Each) { return Each.Links.Num() == 3; });
	if (!TestTrue(TEXT("the avenues cross, and the street ends on one"), CrossNode != INDEX_NONE && Tee != INDEX_NONE))
	{
		return false;
	}
	const TArray<FDreamCityHatch> Boxes = DreamCity::Hatching::KeepClear(Layout, {});
	TestEqual(TEXT("a box in the crossroads and in the T, the avenue saying so for both"), Boxes.Num(), 2);
	for (const FDreamCityHatch& Box : Boxes)
	{
		if (!TestTrue(TEXT("a rectangle on a junction's face, crossed by a grid"), Layout.Streets.Junctions.IsValidIndex(Box.Node) && Box.Outline.Num() == 4
			&& Box.Pattern == EDreamCityHatchPattern::Grid))
		{
			continue;
		}
		const FDreamCityJunction& Junction = Layout.Streets.Junctions[Box.Node];
		const FVector2D First = Box.Outline[1] - Box.Outline[0];
		const FVector2D Second = Box.Outline[2] - Box.Outline[1];
		AddInfo(FString::Printf(TEXT("box at node %d: %.0f by %.0f cm, from %s"), Box.Node, First.Size(), Second.Size(), *Box.Outline[0].ToString()));
		TestTrue(TEXT("square at its corners"), FMath::Abs(FVector2D::DotProduct(First.GetSafeNormal(), Second.GetSafeNormal())) < 0.01);
		TestTrue(TEXT("square to the avenues"), FMath::Abs(First.X) < 1.0 || FMath::Abs(First.Y) < 1.0);
		TestTrue(TEXT("no side too short"), First.Size() >= DreamCity::Hatching::KeepClearLeast && Second.Size() >= DreamCity::Hatching::KeepClearLeast);
		TestTrue(TEXT("its grid at 45 degrees to its sides"), FMath::IsNearlyEqual(FMath::Abs(FVector2D::DotProduct(Box.Bars, First.GetSafeNormal())), UE_HALF_SQRT_2, 0.01));
		// On the face, a metre clear of its edge -- the crossings and the kerbs -- at its corners and along its sides.
		double Nearest = TNumericLimits<double>::Max();
		bool bOn = true;
		for (int32 Corner = 0; Corner < 4; ++Corner)
		{
			for (const double T : { 0.0, 0.25, 0.5, 0.75 })
			{
				const FVector2D Point = FMath::Lerp(Box.Outline[Corner], Box.Outline[(Corner + 1) % 4], T);
				bOn &= InRing(Point, Junction.Polygon);
				Nearest = FMath::Min(Nearest, FromEdge(Point, Junction.Polygon));
			}
		}
		TestTrue(FString::Printf(TEXT("on the face, a metre clear of its edge (%.0f cm)"), Nearest), bOn && Nearest >= DreamCity::Hatching::KeepClearInset - 2.0);
		if (Box.Node == CrossNode)
		{
			// Over the middle where the avenues' lanes cross: the square between their kerbs, less the margin, at least.
			TestTrue(FString::Printf(TEXT("the crossroads' box covers its middle (%.0f by %.0f)"), First.Size(), Second.Size()), First.Size() >= 1190.0 && Second.Size() >= 1190.0);
			const FVector2D Middle = (Box.Outline[0] + Box.Outline[2]) * 0.5;
			TestTrue(FString::Printf(TEXT("and stands square on it, the avenues alike (its middle at %s)"), *Middle.ToString()), Middle.Equals(Layout.Streets.NodeCenters[CrossNode], 10.0));
		}
	}
	const int32 GridPaint = YellowTriangles(Layout);

	// An X across it instead of a grid; less paint.
	const FDreamCityBuiltCity Crossed = Build(*this, FString(Boxed).Replace(TEXT("{KeepClear}"), TEXT("Cross")));
	const TArray<FDreamCityHatch> Xs = DreamCity::Hatching::KeepClear(Crossed.Layout, {});
	TestTrue(TEXT("crossed: an X in each"), Xs.Num() == 2 && !Xs.ContainsByPredicate([](const FDreamCityHatch& Each) { return Each.Pattern != EDreamCityHatchPattern::Cross; }));
	const int32 CrossPaint = YellowTriangles(Crossed.Layout);

	// A class that says nothing has none.
	const FDreamCityBuiltCity Plain = Build(*this, FString(Boxed).Replace(TEXT("{KeepClear}"), TEXT("None")));
	TestEqual(TEXT("none where no class says KeepClear"), DreamCity::Hatching::KeepClear(Plain.Layout, {}).Num(), 0);
	const int32 NoPaint = YellowTriangles(Plain.Layout);
	TestTrue(FString::Printf(TEXT("the bake paints them yellow, a grid more than an X (%d, %d, %d without)"), GridPaint, CrossPaint, NoPaint), GridPaint > CrossPaint && CrossPaint > NoPaint);

	// Where what no traffic crosses is hatched on the same face, the box keeps clear of it.
	const FDreamCityBuiltCity Both = Build(*this, FString(Crossroads).Replace(TEXT("{Channelize}"), TEXT("true; KeepClear = Grid")));
	const TArray<FDreamCityHatch> Channels = DreamCity::Hatching::Channels(Both.Layout);
	const TArray<FDreamCityHatch> Kept = DreamCity::Hatching::KeepClear(Both.Layout, Channels);
	TestTrue(TEXT("both on the crossroads with medians"), !Channels.IsEmpty() && Kept.Num() == 1);
	for (const FDreamCityHatch& Box : Kept)
	{
		int32 Over = 0;
		for (const FDreamCityHatch& Channel : Channels)
		{
			for (const FVector2D& Corner : Channel.Outline)
			{
				Over += InRing(Corner, Box.Outline) ? 1 : 0;
			}
			for (const FVector2D& Corner : Box.Outline)
			{
				Over += InRing(Corner, Channel.Outline) ? 1 : 0;
			}
		}
		TestEqual(TEXT("the box and what is hatched apart"), Over, 0);
	}
	return true;
}

#endif
