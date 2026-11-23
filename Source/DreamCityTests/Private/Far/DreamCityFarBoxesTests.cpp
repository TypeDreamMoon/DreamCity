// Copyright DreamMoon. All Rights Reserved.

// A building's footprint as the boxes its far view draws it with (DreamCity::Far::BoxesOf): a rectangle one box, as it is
// turned; an L or a sliver of a lot a few, none standing out of it more than two metres, all of it inside them; and the cells
// each lies in.

#include "Algo/Reverse.h"
#include "DreamCityFar.h"
#include "DreamCityPolygon.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityFarBoxesTests
{
	/** A polygon's points turned by Yaw degrees about the origin and moved by Offset. */
	TArray<FVector2D> Placed(TConstArrayView<FVector2D> Points, const double Yaw, const FVector2D& Offset)
	{
		TArray<FVector2D> Out;
		const double Radians = FMath::DegreesToRadians(Yaw);
		const double C = FMath::Cos(Radians);
		const double S = FMath::Sin(Radians);
		for (const FVector2D& Point : Points)
		{
			Out.Add(FVector2D(Point.X * C - Point.Y * S, Point.X * S + Point.Y * C) + Offset);
		}
		return Out;
	}

	/** Whether every point of a polygon -- its corners and a grid over it -- lies in one of the boxes, to Tolerance cm. */
	bool Covered(TConstArrayView<FVector2D> Polygon, TConstArrayView<DreamCity::Far::FFootprintBox> Boxes, const double Tolerance = 1.0)
	{
		FBox2D Bounds(ForceInit);
		for (const FVector2D& Point : Polygon)
		{
			Bounds += Point;
		}
		const auto InSome = [&Boxes, Tolerance](const FVector2D& Point)
		{
			for (const DreamCity::Far::FFootprintBox& Box : Boxes)
			{
				const double Radians = FMath::DegreesToRadians(Box.Yaw);
				const FVector2D X(FMath::Cos(Radians), FMath::Sin(Radians));
				const FVector2D Y(-X.Y, X.X);
				const FVector2D Local(FVector2D::DotProduct(Point - Box.Center, X), FVector2D::DotProduct(Point - Box.Center, Y));
				if (FMath::Abs(Local.X) <= Box.Half.X + Tolerance && FMath::Abs(Local.Y) <= Box.Half.Y + Tolerance)
				{
					return true;
				}
			}
			return false;
		};
		for (const FVector2D& Point : Polygon)
		{
			if (!InSome(Point))
			{
				return false;
			}
		}
		const FVector2D Step = Bounds.GetSize() / 24.0;
		for (int32 I = 0; I <= 24; ++I)
		{
			for (int32 J = 0; J <= 24; ++J)
			{
				const FVector2D Point = Bounds.Min + FVector2D(Step.X * I, Step.Y * J);
				if (DreamCity::Polygon::Contains(Polygon, Point) && !InSome(Point))
				{
					return false;
				}
			}
		}
		return true;
	}

	double WorstOvershoot(TConstArrayView<DreamCity::Far::FFootprintBox> Boxes, TConstArrayView<FVector2D> Polygon)
	{
		double Most = 0.0;
		for (const DreamCity::Far::FFootprintBox& Box : Boxes)
		{
			Most = FMath::Max(Most, DreamCity::Far::Overshoot(Box, Polygon));
		}
		return Most;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFarBoxesTest, "DreamCity.Far.Boxes.AFootprintIsDrawnAsFewBoxesThatHoldItAndStandOutLittle",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityFarBoxesTest::RunTest(const FString& Parameters)
	{
		using namespace DreamCity::Far;
		// A rectangle, 30 by 12 m, turned 37 degrees: one box, its size and turn, standing out of nothing.
		const TArray<FVector2D> Rectangle = Placed({ { -1500.0, -600.0 }, { 1500.0, -600.0 }, { 1500.0, 600.0 }, { -1500.0, 600.0 } }, 37.0, { 51200.0, -9000.0 });
		const TArray<FFootprintBox> One = BoxesOf(Rectangle);
		if (TestEqual(TEXT("a rectangle: one box"), One.Num(), 1))
		{
			const double Long = FMath::Max(One[0].Half.X, One[0].Half.Y);
			const double Short = FMath::Min(One[0].Half.X, One[0].Half.Y);
			TestTrue(TEXT("as large as it"), FMath::IsNearlyEqual(Long, 1500.0, 1.0) && FMath::IsNearlyEqual(Short, 600.0, 1.0));
			TestTrue(TEXT("where it is"), One[0].Center.Equals(FVector2D(51200.0, -9000.0), 1.0));
			// A box's turn is its sides', whichever is called X: the same to a quarter turn.
			const double Off = FMath::Fmod(One[0].Yaw - 37.0 + 720.0, 90.0);
			TestTrue(TEXT("turned as it is"), Off < 0.01 || Off > 89.99);
			TestTrue(TEXT("standing out of nothing"), Overshoot(One[0], Rectangle) < 1.0);
		}
		// Clockwise, the same.
		TArray<FVector2D> Clockwise = Rectangle;
		Algo::Reverse(Clockwise);
		TestEqual(TEXT("either way round"), BoxesOf(Clockwise).Num(), 1);

		// A quadrilateral a little off square: one box still, standing out under two metres.
		const TArray<FVector2D> Skewed = { { 0.0, 0.0 }, { 2400.0, 0.0 }, { 2480.0, 1600.0 }, { 60.0, 1650.0 } };
		const TArray<FFootprintBox> Near = BoxesOf(Skewed);
		TestEqual(TEXT("a lot a little off square: one box"), Near.Num(), 1);
		TestTrue(TEXT("holding it"), Covered(Skewed, Near));

		// An L, 40 by 40 m with a 25 by 25 m bite: more than one box, none standing out over two metres, all of it inside.
		const TArray<FVector2D> L = Placed({ { 0.0, 0.0 }, { 4000.0, 0.0 }, { 4000.0, 1500.0 }, { 1500.0, 1500.0 }, { 1500.0, 4000.0 }, { 0.0, 4000.0 } }, -12.0, { -3000.0, 7000.0 });
		const TArray<FFootprintBox> Ls = BoxesOf(L);
		TestTrue(TEXT("an L: two boxes or more, four at most"), Ls.Num() >= 2 && Ls.Num() <= MostBoxes);
		TestTrue(TEXT("none standing out over two metres"), WorstOvershoot(Ls, L) <= MostOvershoot + 1.0);
		TestTrue(TEXT("all of it inside them"), Covered(L, Ls));

		// A triangle, and a sliver along a curve: four boxes at most, all of each inside them.
		const TArray<FVector2D> Triangle = { { 0.0, 0.0 }, { 5000.0, 0.0 }, { 0.0, 3000.0 } };
		const TArray<FFootprintBox> Ts = BoxesOf(Triangle);
		TestTrue(TEXT("a triangle: four boxes at most"), Ts.Num() >= 1 && Ts.Num() <= MostBoxes);
		TestTrue(TEXT("a triangle inside them"), Covered(Triangle, Ts));
		TArray<FVector2D> Sliver;
		for (int32 Step = 0; Step <= 8; ++Step)
		{
			const double A = FMath::DegreesToRadians(Step * 10.0);
			Sliver.Add(FVector2D(FMath::Cos(A), FMath::Sin(A)) * 6000.0);
		}
		for (int32 Step = 8; Step >= 0; --Step)
		{
			const double A = FMath::DegreesToRadians(Step * 10.0);
			Sliver.Add(FVector2D(FMath::Cos(A), FMath::Sin(A)) * 5200.0);
		}
		const TArray<FFootprintBox> Ss = BoxesOf(Sliver);
		TestTrue(TEXT("a sliver along a curve: four boxes at most"), Ss.Num() >= 2 && Ss.Num() <= MostBoxes);
		TestTrue(TEXT("a sliver inside them"), Covered(Sliver, Ss));

		// The cells: within one, across a line, and over more than four.
		FIntPoint Cell;
		FIntPoint Span;
		FFootprintBox Box;
		Box.Center = FVector2D(6400.0, 6400.0);
		Box.Half = FVector2D(1000.0, 500.0);
		TestTrue(TEXT("in one cell"), CellsOf(Box, 12800.0, Cell, Span) && Cell == FIntPoint(0, 0) && Span == FIntPoint(0, 0));
		Box.Center = FVector2D(12800.0, -100.0);
		TestTrue(TEXT("across both lines"), CellsOf(Box, 12800.0, Cell, Span) && Cell == FIntPoint(0, -1) && Span == FIntPoint(1, 1));
		Box.Center = FVector2D(0.0, 0.0);
		Box.Half = FVector2D(40000.0, 100.0);
		TestFalse(TEXT("over more than four: said"), CellsOf(Box, 12800.0, Cell, Span));
		TestEqual(TEXT("its span cut to the most"), Span.X, MostSpan);
		return true;
	}
}

#endif
