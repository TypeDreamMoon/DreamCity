// Copyright DreamMoon. All Rights Reserved.

// Turn arrows on the lanes coming into a junction: on a road of two lanes each way the inner lane's arrow points on and
// across, the outer's on and to the kerb's side -- the other way round where traffic keeps left -- a little before the stop
// line and again further back, lying on the lane; a road of one lane each way has none; and the bake paints them.

#include "DreamCityArrows.h"
#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityDctCompiler.h"
#include "DreamCityRoadPaint.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityTurnArrowTests
{
	/** An avenue of two lanes each way crossing a street of one, at the origin; the avenue 300 m long. */
	const TCHAR* const Town = TEXT(R"DCT(city Arrows(Seed = 6)
{
    Drive = {Drive};
    Boundary = rect(Size = (300m, 300m));
    network {
        Main  = line((-160m, 0m), (160m, 0m), Class = Avenue);
        Cross = line((0m, -160m), (0m, 160m), Class = Street);
        class Avenue { Width = 14m; Sidewalk = 3m; Lanes = (2, 2); Corner = 6m; Crossing = 4m; Priority = 2; }
        class Street { Width = 8m; Sidewalk = 2m; Lanes = (1, 1); Corner = 5m; Crossing = 3m; }
    }
    district All { Fill = none; }
}
)DCT");

	FString TownFor(const TCHAR* Drive)
	{
		return FString(Town).Replace(TEXT("{Drive}"), Drive, ESearchCase::CaseSensitive);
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
}

using namespace DreamCityTurnArrowTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTurnArrowLanesTest, "DreamCity.Streets.Arrows.EachLaneComingInSaysWhichWaysItGoesOn",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTurnArrowLanesTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Arrows;
	for (const TCHAR* Drive : { TEXT("Right"), TEXT("Left") })
	{
		const FDreamCityDctResult Compiled = DreamCity::Dct::Compile(TownFor(Drive));
		for (const FDreamCityDiagnostic& Diagnostic : Compiled.Diagnostics)
		{
			AddInfo(Diagnostic.ToString());
		}
		if (!TestFalse(FString::Printf(TEXT("driving %s, the town compiles"), Drive), Compiled.HasErrors()))
		{
			continue;
		}
		const FDreamCityLayout Layout = DreamCity::BuildCity(Compiled.City);
		const FDreamCityTraffic& Traffic = Layout.Traffic;
		const TArray<FDreamCityTurnArrow> Arrows = TurnArrows(Layout);
		const bool bKeepRight = Compiled.City.bKeepRight;

		int32 OnStreet = 0;
		int32 Inner = 0;
		int32 Outer = 0;
		int32 Placed = 0;
		int32 SidesRight = 0;
		TMap<int32, int32> PerLane;
		for (const FDreamCityTurnArrow& Arrow : Arrows)
		{
			const FDreamCityLane& Lane = Traffic.Lanes[Arrow.Lane];
			const FDreamCitySubEdge& Road = Layout.Network.SubEdges[Layout.Network.FindSubEdge(Lane.SubEdge)];
			OnStreet += Road.Class == TEXT("Street") ? 1 : 0;
			++PerLane.FindOrAdd(Arrow.Lane);
			// The inner lane goes on and across, the outer on and to the kerb's side: left and right where traffic keeps
			// right, right and left where it keeps left.
			const bool bAcross = bKeepRight ? Arrow.bLeft && !Arrow.bRight : Arrow.bRight && !Arrow.bLeft;
			const bool bKerb = bKeepRight ? Arrow.bRight && !Arrow.bLeft : Arrow.bLeft && !Arrow.bRight;
			Inner += Lane.Ordinal == 0 && Arrow.bStraight && bAcross ? 1 : 0;
			Outer += Lane.Ordinal == 1 && Arrow.bStraight && bKerb ? 1 : 0;
			// Its tip a little before the stop line, or 30 m before it, its tail on the lane.
			const double Stop = LengthOf(Lane.Points) - Lane.StopBack;
			const double Tip = Arrow.Tail + Length;
			Placed += Arrow.Tail >= 0.0 && (FMath::IsNearlyEqual(Stop - Tip, BeforeStop, 1.0) || FMath::IsNearlyEqual(Stop - Tip, SecondAt, 1.0)) ? 1 : 0;
			// A head pointing left lies on the driver's left of the lane's middle.
			FVector2D Ahead = FVector2D(OnLane(Lane, Arrow.Tail + 290.0, 0.0) - OnLane(Lane, Arrow.Tail + 270.0, 0.0)).GetSafeNormal();
			const FVector2D Middle(OnLane(Lane, Arrow.Tail + 280.0, 0.0));
			const double Side = Arrow.bLeft ? -1.0 : 1.0;
			const FVector2D Head(OnLane(Lane, Arrow.Tail + 280.0, Side * 120.0 * Arrow.Squeeze));
			// Right of the way on, in the world's axes, is (-y, x).
			const double Rightwards = FVector2D::DotProduct(Head - Middle, FVector2D(-Ahead.Y, Ahead.X));
			SidesRight += (Side > 0.0) == (Rightwards > 0.0) ? 1 : 0;
		}
		TestEqual(FString::Printf(TEXT("driving %s, none on the street of one lane each way"), Drive), OnStreet, 0);
		// The avenue's four lanes into the crossing, each with two arrows: its pieces each side of it are 150 m long.
		TestEqual(TEXT("two arrows on each of the avenue's four lanes in"), Arrows.Num(), 8);
		TestEqual(TEXT("the inner lanes on and across"), Inner, 4);
		TestEqual(TEXT("the outer lanes on and to the kerb's side"), Outer, 4);
		TestEqual(TEXT("each a little before the stop line, or 30 m before it"), Placed, Arrows.Num());
		TestEqual(TEXT("each turn's head on its side of the lane"), SidesRight, Arrows.Num());
		for (const TPair<int32, int32>& Lane : PerLane)
		{
			TestEqual(TEXT("two on a lane"), Lane.Value, 2);
		}
	}

	// The glyph: a straight arrow is 5 m long, a left turn reaches left, and neither leaves a 3.5 m lane.
	const auto Bounds = [](const TArray<TArray<FVector2D>>& Rings)
	{
		FBox2D Box(ForceInit);
		for (const TArray<FVector2D>& Ring : Rings)
		{
			for (const FVector2D& Point : Ring)
			{
				Box += Point;
			}
		}
		return Box;
	};
	const FBox2D Straight = Bounds(Glyph(true, false, false));
	TestTrue(TEXT("a straight arrow 5 m long"), FMath::IsNearlyEqual(Straight.Min.X, 0.0) && FMath::IsNearlyEqual(Straight.Max.X, Length));
	const FBox2D Left = Bounds(Glyph(false, true, false));
	TestTrue(TEXT("a left turn reaches left, not right"), Left.Min.Y < -100.0 && Left.Max.Y < 20.0);
	const FBox2D Both = Bounds(Glyph(true, true, true));
	TestTrue(TEXT("one that turns both ways stays in a 3.5 m lane"), Both.Min.Y > -175.0 && Both.Max.Y < 175.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTurnArrowBakeTest, "DreamCity.Streets.Arrows.TheBakePaintsThemOnTheirLanes",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTurnArrowBakeTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	Files.Texts.Add(TEXT("Cities/Arrows.dct"), TownFor(TEXT("Right")));
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Arrows.dct"), DreamCityTests::SmallSources(Files));
	if (!TestFalse(TEXT("the town compiles"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	const FDreamCitySurfaceMesh* Marking = Data->Surfaces.FindByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Marking; });
	if (!TestNotNull(TEXT("paint"), Marking))
	{
		return false;
	}
	// Each arrow's tip and the corners of its head are painted, on the lane, the paint's lift above it.
	int32 Painted = 0;
	const TArray<FDreamCityTurnArrow> Arrows = DreamCity::Arrows::TurnArrows(Built.Layout);
	for (const FDreamCityTurnArrow& Arrow : Arrows)
	{
		const FDreamCityLane& Lane = Built.Layout.Traffic.Lanes[Arrow.Lane];
		const FVector Tip = DreamCity::Arrows::OnLane(Lane, Arrow.Tail + DreamCity::Arrows::Length, 0.0);
		Painted += Marking->Positions.ContainsByPredicate([&Tip](const FVector3f& Position)
		{
			return FVector(Position).Equals(Tip + FVector(0.0, 0.0, DreamCity::RoadPaint::Lift), 0.5);
		}) ? 1 : 0;
	}
	TestTrue(TEXT("arrows to paint"), !Arrows.IsEmpty());
	TestEqual(TEXT("each painted with its tip on its lane"), Painted, Arrows.Num());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTurnArrowShortTest, "DreamCity.Streets.Arrows.NoneLiesOverACrossing",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTurnArrowShortTest::RunTest(const FString& Parameters)
{
	// A second street 26 m from the first across the avenue: the piece of avenue between them is too short for an arrow clear of
	// the crossing its lanes start by, and has none; the long pieces keep theirs.
	const FString Text = TownFor(TEXT("Right")).Replace(TEXT("Cross = line((0m, -160m), (0m, 160m), Class = Street);"),
		TEXT("Cross = line((0m, -160m), (0m, 160m), Class = Street);\n        Near = line((26m, -160m), (26m, 160m), Class = Street);"));
	const FDreamCityDctResult Compiled = DreamCity::Dct::Compile(Text);
	if (!TestFalse(TEXT("the town compiles"), Compiled.HasErrors()))
	{
		return false;
	}
	const FDreamCityLayout Layout = DreamCity::BuildCity(Compiled.City);
	const TArray<FDreamCityTurnArrow> Arrows = DreamCity::Arrows::TurnArrows(Layout);
	// Whether a place lies on a strip, row by row.
	const auto Over = [](const FDreamCityRoadStrip& Strip, const FVector2D& Place)
	{
		TArray<FVector2D> Ring;
		for (const FVector& Point : Strip.Left)
		{
			Ring.Add(FVector2D(Point));
		}
		for (int32 Index = Strip.Right.Num() - 1; Index >= 0; --Index)
		{
			Ring.Add(FVector2D(Strip.Right[Index]));
		}
		bool bInside = false;
		for (int32 Index = 0, Previous = Ring.Num() - 1; Index < Ring.Num(); Previous = Index++)
		{
			const FVector2D& P = Ring[Index];
			const FVector2D& Q = Ring[Previous];
			bInside ^= (P.Y > Place.Y) != (Q.Y > Place.Y) && Place.X < (Q.X - P.X) * (Place.Y - P.Y) / (Q.Y - P.Y) + P.X;
		}
		return Ring.Num() >= 3 && bInside;
	};
	int32 OnCrossing = 0;
	for (const FDreamCityTurnArrow& Arrow : Arrows)
	{
		const FDreamCityLane& Lane = Layout.Traffic.Lanes[Arrow.Lane];
		for (const double Along : { Arrow.Tail, Arrow.Tail + DreamCity::Arrows::Length })
		{
			const FVector2D Place(DreamCity::Arrows::OnLane(Lane, Along, 0.0));
			for (const FDreamCityRoadSurface& Road : Layout.Streets.Roads)
			{
				OnCrossing += Over(Road.StartCrossing, Place) || Over(Road.EndCrossing, Place) ? 1 : 0;
			}
		}
	}
	TestTrue(TEXT("arrows on the long pieces"), Arrows.Num() >= 4);
	TestEqual(TEXT("none with its tail or tip on a crossing"), OnCrossing, 0);
	return true;
}

#endif
