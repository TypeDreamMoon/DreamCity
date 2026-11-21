// Copyright DreamMoon. All Rights Reserved.

// A lot runs along its street only as far as the land behind it is deep enough to build on. Here a loop lane's turn comes
// within 20 cm of the lots along an avenue, as one of a residential district's lanes did once the loop lanes kept their
// distance from the junctions they leave. The lot along the avenue used to run on to where the lane all but met it -- a tail,
// thinner and thinner, that no building fills -- and, its depth taken in the middle of a frontage run on so, near the lane, it
// was cut only 4.5 m deep and left a scrap open between itself, the corner lot of the street and the lane: a gap.

#include "DreamCityLayout.h"
#include "DreamCityLot.h"
#include "DreamCityLots.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLotTailTests
{
	const TCHAR* const CityFile = TEXT("Cities/LanePinch.dct");

	/** Main is the avenue, Church the street it meets at the block's corner, Close the loop lane that turns towards Main. The
	 *  names are what they are for the order the lots are cut in: the lane's first, then the avenue's, then the street's. */
	const TCHAR* const CityText = TEXT(R"DCT(city LanePinch(Seed = 3)
{
    Boundary = rect(Size = (220m, 220m), Center = (10m, 10m));
    network {
        Main = line((71.33m, -46.11m), (36.00m, 15.09m), (5.60m, 67.74m), (-27.66m, 125.33m), Class = Arterial);
        Church = line((36.00m, 15.09m), (-6.50m, -70.20m), (-16.67m, -89.70m), Class = Street);
        West = line((5.60m, 67.74m), (-9.39m, 36.01m), (-17.08m, 21.27m), (-42.14m, -26.80m), (-52.31m, -46.31m), (-62.48m, -65.82m), Class = Street);
        South = line((-104.50m, -19.10m), (-52.31m, -46.31m), (-6.50m, -70.20m), (45.38m, -97.24m), Class = Street);
        East = line((36.00m, 15.09m), (126.93m, 12.83m), Class = Street);
        North = line((36.00m, 15.09m), (58.50m, 66.78m), Class = Street);
        Top = line((5.60m, 67.74m), (58.50m, 66.78m), Class = Street);
        Close = line((-9.39m, 36.01m), (8.57m, 26.65m), (10.39m, 25.18m), (11.52m, 23.13m), (11.77m, 20.80m), (11.11m, 18.55m), (-16.09m, -33.62m),
            (-17.55m, -35.44m), (-19.61m, -36.57m), (-21.93m, -36.82m), (-24.18m, -36.17m), (-42.14m, -26.80m), Class = Lane);
        class Arterial { Width = 18m; Sidewalk = 4m; Lanes = 4; Median = 2m; Priority = 3; Corner = 9m; Crossing = 4m; }
        class Street   { Width = 10m; Sidewalk = 3m; Priority = 1; Corner = 4.5m; Crossing = 2.5m; }
        class Lane     { Width = 5m;  Sidewalk = 1.5m; Priority = 1; Corner = 3m; }
    }
    district Homes {
        Fill = none;
        Lots = subdivide(Frontage = 12m .. 18m ~ skew(1.4), MaxDepth = 26m, MinArea = 60m2, Inner = Courtyard);
    }
}
)DCT");

	/** The lots' MinWidth, cm: 4 m, the least it is (a quarter of the 12 m narrowest frontage is less). */
	constexpr double MinWidth = 400.0;

	/** A point of the block between Main, Church and Close, cm: the street's corner lot holds it. */
	const FVector2D InBlock(2000.0, 500.0);

	/** Where the lane's turn comes nearest the land along Main, cm, and how far about it the block's lots and open land are
	 *  looked at: the lane's lots elsewhere in the block are cut otherwise once its land is drawn in here, and at its other
	 *  turn they leave a scrap among three lots of a kind the cutting leaves elsewhere too (a gap, walled either side). */
	const FVector2D Pinch(1540.0, 2470.0);
	constexpr double Near = 2000.0;

	bool IsNear(const TArray<FVector2D>& Ring)
	{
		return Ring.ContainsByPredicate([](const FVector2D& Point) { return FVector2D::Distance(Point, Pinch) < Near; });
	}

	/** Frontage is looked along this far apart, cm... */
	constexpr double Step = 25.0;

	/** ...but not this near either end of an edge, past what an acute corner there keeps thin by its angle alone, cm. */
	constexpr double EndSlack = 60.0;

	bool Inside(const TArray<FVector2D>& Ring, const FVector2D& Point)
	{
		bool bInside = false;
		for (int32 Index = 0, Last = Ring.Num() - 1; Index < Ring.Num(); Last = Index++)
		{
			const FVector2D& A = Ring[Index];
			const FVector2D& B = Ring[Last];
			if ((A.Y > Point.Y) != (B.Y > Point.Y) && Point.X < (B.X - A.X) * (Point.Y - A.Y) / (B.Y - A.Y) + A.X)
			{
				bInside = !bInside;
			}
		}
		return bInside;
	}

	/** How far a ray from inside a ring goes before it leaves it. */
	double ToEdge(const TArray<FVector2D>& Ring, const FVector2D& From, const FVector2D& Direction)
	{
		double Nearest = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index < Ring.Num(); ++Index)
		{
			const FVector2D A = Ring[Index];
			const FVector2D Edge = Ring[(Index + 1) % Ring.Num()] - A;
			const double Denominator = FVector2D::CrossProduct(Direction, Edge);
			if (FMath::Abs(Denominator) < UE_DOUBLE_SMALL_NUMBER)
			{
				continue;
			}
			const double T = FVector2D::CrossProduct(A - From, Edge) / Denominator;
			const double U = FVector2D::CrossProduct(A - From, Direction) / Denominator;
			if (T > 0.0 && U >= 0.0 && U <= 1.0)
			{
				Nearest = FMath::Min(Nearest, T);
			}
		}
		return Nearest;
	}

	/** The corner a counter-clockwise ring makes at its vertex Index, degrees. */
	double CornerAt(const TArray<FVector2D>& Ring, const int32 Index)
	{
		const FVector2D& Before = Ring[(Index + Ring.Num() - 1) % Ring.Num()];
		const FVector2D& At = Ring[Index];
		const FVector2D& After = Ring[(Index + 1) % Ring.Num()];
		const FVector2D In = (At - Before).GetSafeNormal();
		const FVector2D Out = (After - At).GetSafeNormal();
		return 180.0 - FMath::RadiansToDegrees(FMath::Atan2(FVector2D::CrossProduct(In, Out), FVector2D::DotProduct(In, Out)));
	}

	/** Where along a lot's frontage it is thinner than MinWidth square behind it: about where, how deep. None for a lot whose
	 *  land is that deep behind all its frontage, save at its acute corners. */
	TArray<FString> ThinFrontage(const FDreamCityLot& Lot)
	{
		TArray<FString> Thin;
		const TArray<FVector2D>& Ring = Lot.Polygon;
		for (int32 Index = 0; Index < Ring.Num() && Index < Lot.Edges.Num(); ++Index)
		{
			if (Lot.Edges[Index].Category != EDreamCityEdgeCategory::Front)
			{
				continue;
			}
			const FVector2D A = Ring[Index];
			const FVector2D B = Ring[(Index + 1) % Ring.Num()];
			const double Length = FVector2D::Distance(A, B);
			const FVector2D Along = (B - A) / FMath::Max(Length, UE_DOUBLE_SMALL_NUMBER);
			const FVector2D Inward(-Along.Y, Along.X);
			const auto Keep = [](const double Corner)
			{
				return (Corner < 90.0 ? MinWidth / FMath::Tan(FMath::DegreesToRadians(FMath::Max(Corner, 1.0))) : 0.0) + EndSlack;
			};
			const double From = Keep(CornerAt(Ring, Index));
			const double To = Length - Keep(CornerAt(Ring, (Index + 1) % Ring.Num()));
			double Least = TNumericLimits<double>::Max();
			FVector2D Where = FVector2D::ZeroVector;
			for (double S = From; S <= To; S += Step)
			{
				const FVector2D Point = A + Along * S + Inward;
				const double Depth = ToEdge(Ring, Point, Inward) + 1.0;
				if (Depth < Least)
				{
					Least = Depth;
					Where = Point;
				}
			}
			if (Least < MinWidth - 1.0)
			{
				Thin.Add(FString::Printf(TEXT("%s %.2f m deep about (%.1f, %.1f) m"), *Lot.Id.ToString(), Least / 100.0, Where.X / 100.0, Where.Y / 100.0));
			}
		}
		return Thin;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLotTailTest, "DreamCity.Lots.ALotRunsAlongItsStreetOnlyWhereTheLandBehindItIsDeepEnoughToBuildOn",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityLotTailTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityLotTailTests;
	DreamCityTests::FFileTable Files;
	Files.Texts.Add(CityFile, CityText);
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(CityFile, DreamCityTests::SmallSources(Files));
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
	const FDreamCityLayout Layout = DreamCity::Project::BuildCity(City).Layout;
	const FDreamCityLot* Corner = Layout.Lots.FindByPredicate([](const FDreamCityLot& Lot) { return Inside(Lot.Polygon, InBlock); });
	if (!TestNotNull(TEXT("a lot holds the corner of the street"), Corner))
	{
		return false;
	}
	int32 Lots = 0;
	int32 Looked = 0;
	TArray<FString> Thin;
	for (const FDreamCityLot& Lot : Layout.Lots)
	{
		if (Lot.Face == Corner->Face)
		{
			++Lots;
			if (IsNear(Lot.Polygon))
			{
				++Looked;
				Thin.Append(ThinFrontage(Lot));
			}
		}
	}
	TArray<FString> Gaps;
	for (const FDreamCityOpenLand& Open : Layout.OpenLand)
	{
		if (Open.Block == Corner->Face && Open.Why == EDreamCityOpenLandWhy::Gap && IsNear(Open.Ring))
		{
			FVector2D Middle = FVector2D::ZeroVector;
			for (const FVector2D& Point : Open.Ring)
			{
				Middle += Point / Open.Ring.Num();
			}
			Gaps.Add(FString::Printf(TEXT("about (%.1f, %.1f) m"), Middle.X / 100.0, Middle.Y / 100.0));
		}
	}
	AddInfo(FString::Printf(TEXT("the block has %d lots, %d of them within 20 m of where the lane comes nearest Main"), Lots, Looked));
	TestTrue(TEXT("the block has its lots, and some near the lane's turn"), Lots >= 8 && Looked >= 2);
	TestTrue(FString::Printf(TEXT("no lot there runs on along its street where the land behind it is thinner than 4 m (%s)"),
		Thin.IsEmpty() ? TEXT("none does") : *FString::Join(Thin, TEXT("; "))), Thin.IsEmpty());
	TestTrue(FString::Printf(TEXT("no gap is left there between the lots (%s)"), Gaps.IsEmpty() ? TEXT("none is") : *FString::Join(Gaps, TEXT("; "))), Gaps.IsEmpty());
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
