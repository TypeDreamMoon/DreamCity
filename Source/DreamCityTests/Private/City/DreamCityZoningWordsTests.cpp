// Copyright DreamMoon. All Rights Reserved.

// What zoning asks of a place beyond where it is: a grid turned to follow a road, fields laid along one, the highest
// and the most central block reserved, and a value drawn either side of another (a +/- b); and how high the ground is
// where the city gives it as an expression, its streets drawn flat.

#include "DreamCityCity.h"
#include "DreamCityDctCompiler.h"
#include "DreamCityRoadNetwork.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityZoningWordsTests
{
	/** A square town an avenue crosses at 30 degrees; its district's fill is given by Fill(). */
	const TCHAR* const CrossedTown = TEXT(R"DCT(city CrossedTown(Seed = 4)
{
    Boundary = rect(Size = (600m, 600m));

    network {
        Diagonal = line((-320m, -184.75m), (320m, 184.75m), Class = Avenue);
        class Avenue { Width = 14m; Sidewalk = 3m; }
        class Lane   { Width = 7m;  Sidewalk = 2m; }
    }

    district All { Fill = %FILL%; Lots = whole; }
}
)DCT");

	/** A town on a slope rising to the north: streets east to west a storey higher each, two climbing it. */
	const TCHAR* const HillTown = TEXT(R"DCT(city Hill(Seed = 5)
{
    Boundary = rect(Size = (420m, 420m));

    network {
        South  = line((-230m, -150m, 0m),  (230m, -150m, 0m),  Class = Street);
        Middle = line((-230m, -50m, 10m),  (230m, -50m, 10m),  Class = Street);
        Upper  = line((-230m, 50m, 20m),   (230m, 50m, 20m),   Class = Street);
        North  = line((-230m, 150m, 30m),  (230m, 150m, 30m),  Class = Street);
        Left   = line((-100m, -230m, 0m),  (-100m, 230m, 30m), Class = Street);
        Right  = line((100m, -230m, 0m),   (100m, 230m, 30m),  Class = Street);
        class Street { Width = 8m; Sidewalk = 2m; }
    }

    district All {
        Fill    = none;
        Lots    = whole;
        Height  = 20m %PM% 5m;
        Reserve = { Castle: 1(Where = highest), Market: 1(Where = center) };
    }
}
)DCT");

	/** The same slope, rising 10 m in 100 m to the north, given as the city's ground: its streets drawn flat, laid on it
	 *  only once the layout is done. Of its two districts, Hill takes the blocks where the ground is high, and the castle
	 *  stands on its highest; Flat the rest. */
	const TCHAR* const SlopeTown = TEXT(R"DCT(city Slope(Seed = 5)
{
    Boundary = rect(Size = (420m, 420m));
    Ground = Height(dist(South) * 0.1);

    network {
        South  = line((-230m, -150m), (230m, -150m), Class = Street);
        Middle = line((-230m, -50m),  (230m, -50m),  Class = Street);
        Upper  = line((-230m, 50m),   (230m, 50m),   Class = Street);
        North  = line((-230m, 150m),  (230m, 150m),  Class = Street);
        Left   = line((-100m, -230m), (-100m, 230m), Class = Street);
        Right  = line((100m, -230m),  (100m, 230m),  Class = Street);
        class Street { Width = 8m; Sidewalk = 2m; }
    }

    district Hill {
        Where   = highest > 0.45;
        Fill    = none;
        Lots    = whole;
        Grammar = HillHouse;
        Reserve = { Castle: 1(Where = highest) };
    }

    district Flat {
        Fill    = none;
        Lots    = whole;
        Grammar = FlatHouse;
    }
}
)DCT");

	bool Build(FAutomationTestBase& Test, const FString& Source, FDreamCityLayout& OutCity)
	{
		const FDreamCityDctResult Compiled = DreamCity::Dct::Compile(Source);
		for (const FDreamCityDiagnostic& Diagnostic : Compiled.Diagnostics)
		{
			Test.AddInfo(Diagnostic.ToString());
		}
		if (!Test.TestFalse(TEXT("it compiles"), Compiled.HasErrors()))
		{
			return false;
		}
		OutCity = DreamCity::BuildCity(Compiled.City);
		return Test.TestFalse(TEXT("it builds"), OutCity.HasErrors());
	}

	/** How far an angle taken round a quarter turn -- a grid's two ways are one -- is from another, degrees. */
	double QuarterOff(const double Angle, const double Want)
	{
		const double Off = FMath::Abs(FMath::Fmod(Angle - Want + 450.0, 90.0));
		return FMath::Min(Off, 90.0 - Off);
	}

	/** Of the length of a class's roads, the share whose segments run within Within degrees of Want, taken round a
	 *  quarter turn; and how much length there is, cm. The network bends a road's end where it would meet another too
	 *  sharply, so not all of it runs along its fill. */
	double ShareAlong(const FDreamCityLayout& City, const FName Class, const double Want, const double Within, double& OutLength)
	{
		double Along = 0;
		OutLength = 0;
		for (const FDreamCitySubEdge& SubEdge : City.Network.SubEdges)
		{
			if (SubEdge.Class != Class)
			{
				continue;
			}
			for (int32 Index = 0; Index + 1 < SubEdge.Points.Num(); ++Index)
			{
				const FVector Segment = SubEdge.Points[Index + 1] - SubEdge.Points[Index];
				const double Length = Segment.Size2D();
				OutLength += Length;
				const double Angle = FMath::RadiansToDegrees(FMath::Atan2(Segment.Y, Segment.X)) + 360.0;
				Along += QuarterOff(Angle, Want) <= Within ? Length : 0.0;
			}
		}
		return OutLength > 0 ? Along / OutLength : 0.0;
	}

	/** As ShareAlong, of a class's roads as their fill laid them: the polylines their parent edges keep, before junctions
	 *  near each other were merged and turned the ends of the roads meeting there. */
	double ShareLaidAlong(const FDreamCityLayout& City, const FName Class, const double Want, const double Within, double& OutLength)
	{
		double Along = 0;
		OutLength = 0;
		for (const FDreamCityParentEdge& Parent : City.Network.ParentEdges)
		{
			if (Parent.Class != Class)
			{
				continue;
			}
			for (int32 Index = 0; Index + 1 < Parent.Points.Num(); ++Index)
			{
				const FVector Segment = Parent.Points[Index + 1] - Parent.Points[Index];
				const double Length = Segment.Size2D();
				OutLength += Length;
				const double Angle = FMath::RadiansToDegrees(FMath::Atan2(Segment.Y, Segment.X)) + 360.0;
				Along += QuarterOff(Angle, Want) <= Within ? Length : 0.0;
			}
		}
		return OutLength > 0 ? Along / OutLength : 0.0;
	}
}

using namespace DreamCityZoningWordsTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFollowGridTest, "DreamCity.City.Zoning.AGridTurnsToFollowARoad",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFollowGridTest::RunTest(const FString& Parameters)
{
	const struct
	{
		const TCHAR* Turn;
		double Want;
		double Spread;
	} Cases[] =
	{
		{ TEXT("follow(Avenue)"), 30.0, 0.0 },
		{ TEXT("follow(Diagonal) + 45deg"), 75.0, 0.0 },
		{ TEXT("follow(Avenue) \u00B1 10deg"), 30.0, 10.0 },
	};
	for (const auto& Case : Cases)
	{
		FDreamCityLayout City;
		const FString Fill = FString::Printf(TEXT("grid(Cell = (60m, 40m), Turn = %s, Class = Lane)"), Case.Turn);
		if (!Build(*this, FString(CrossedTown).Replace(TEXT("%FILL%"), *Fill), City))
		{
			return false;
		}
		double Length = 0;
		const double Share = ShareAlong(City, TEXT("Lane"), Case.Want, Case.Spread + 1.0, Length);
		TestTrue(FString::Printf(TEXT("Turn = %s: %.0f m of lanes, %.1f%% of it within %g degrees of %g"), Case.Turn, Length / 100.0, Share * 100.0, Case.Spread + 1.0, Case.Want),
			Length > 100000.0 && Share >= 0.9);
		if (Case.Spread == 0.0)
		{
			// Turned some other way, little of it would be.
			TestTrue(FString::Printf(TEXT("Turn = %s: and not along %g"), Case.Turn, Case.Want + 20.0), ShareAlong(City, TEXT("Lane"), Case.Want + 20.0, 1.0, Length) < 0.2);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFollowFieldsTest, "DreamCity.City.Zoning.FieldsAreLaidAlongARoad",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFollowFieldsTest::RunTest(const FString& Parameters)
{
	// Fields part their land with short tracks, and tracks either side of one often meet it a few metres apart: those
	// junctions are merged, which turns the ends of the tracks meeting there. The fill's orientation is what is asked, so
	// the tracks are measured as it laid them.
	const struct
	{
		const TCHAR* Orient;
		double Want;
	} Cases[] =
	{
		{ TEXT("follow(Avenue)"), 30.0 },
		{ TEXT("follow(Avenue) + 15deg"), 45.0 },
	};
	for (const auto& Case : Cases)
	{
		FDreamCityLayout City;
		const FString Fill = FString::Printf(TEXT("fields(Size = 50m .. 90m, Orient = %s, Class = Lane)"), Case.Orient);
		if (!Build(*this, FString(CrossedTown).Replace(TEXT("%FILL%"), *Fill), City))
		{
			return false;
		}
		double Length = 0;
		const double Share = ShareLaidAlong(City, TEXT("Lane"), Case.Want, 3.0, Length);
		TestTrue(FString::Printf(TEXT("Orient = %s: %.0f m of tracks, %.1f%% of it laid within 3 degrees of %g"), Case.Orient, Length / 100.0, Share * 100.0, Case.Want),
			Length > 100000.0 && Share >= 0.85);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityHighestCenterTest, "DreamCity.City.Zoning.TheHighestAndTheMostCentralBlockAreReserved",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityHighestCenterTest::RunTest(const FString& Parameters)
{
	FDreamCityLayout City;
	if (!Build(*this, FString(HillTown).Replace(TEXT("%PM%"), TEXT("\u00B1")), City))
	{
		return false;
	}
	const FDreamCityLot* Castle = City.Lots.FindByPredicate([](const FDreamCityLot& Lot) { return Lot.Grammar == TEXT("Castle"); });
	const FDreamCityLot* Market = City.Lots.FindByPredicate([](const FDreamCityLot& Lot) { return Lot.Grammar == TEXT("Market"); });
	if (!TestTrue(TEXT("a castle and a market"), Castle && Market))
	{
		return false;
	}
	const auto CentreOf = [](const FDreamCityLot& Lot)
	{
		FVector2D Sum = FVector2D::ZeroVector;
		for (const FVector2D& Point : Lot.Polygon)
		{
			Sum += Point;
		}
		return Sum / FMath::Max(1, Lot.Polygon.Num());
	};
	TestTrue(FString::Printf(TEXT("the castle on the top row of the slope (%s)"), *CentreOf(*Castle).ToString()), CentreOf(*Castle).Y > 15000.0);
	TestTrue(FString::Printf(TEXT("the market in the middle (%s)"), *CentreOf(*Market).ToString()), FMath::Abs(CentreOf(*Market).X) < 10000.0 && FMath::Abs(CentreOf(*Market).Y) < 5000.0);

	// Height = 20m +/- 5m: each lot draws its own, all between 15 and 25 m.
	double Lowest = TNumericLimits<double>::Max();
	double Highest = 0;
	for (const FDreamCityLot& Lot : City.Lots)
	{
		const double Height = Lot.Values.FindRef(DreamCity::LotValues::Height);
		Lowest = FMath::Min(Lowest, Height);
		Highest = FMath::Max(Highest, Height);
	}
	TestTrue(FString::Printf(TEXT("heights drawn between 15 m and 25 m, not all one (%.0f to %.0f cm)"), Lowest, Highest), Lowest >= 1500.0 && Highest <= 2500.0 && Highest - Lowest > 100.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityHighestGroundTest, "DreamCity.City.Zoning.HighestStandsOnTheGroundTheCityGives",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityHighestGroundTest::RunTest(const FString& Parameters)
{
	// The streets drawn flat on a slope the city gives as its ground, 30 m high at the north street and none at the south:
	// highest asks the ground they are laid on. Each block is Hill where the street nearest it stands high enough -- every
	// block north of the north street, none south of the middle one, the rows between as their nearer street says -- and
	// the castle stands north of the upper street; nothing is left unchosen.
	FDreamCityLayout City;
	if (!Build(*this, SlopeTown, City))
	{
		return false;
	}
	const auto CentreOf = [](const FDreamCityLot& Lot)
	{
		FVector2D Sum = FVector2D::ZeroVector;
		for (const FVector2D& Point : Lot.Polygon)
		{
			Sum += Point;
		}
		return Sum / FMath::Max(1, Lot.Polygon.Num());
	};
	int32 Hill = 0;
	int32 FlatOnTop = 0;
	int32 HillBelow = 0;
	const FDreamCityLot* Castle = nullptr;
	for (const FDreamCityLot& Lot : City.Lots)
	{
		const double Y = CentreOf(Lot).Y;
		Hill += Lot.Grammar == TEXT("HillHouse") ? 1 : 0;
		FlatOnTop += Lot.Grammar == TEXT("FlatHouse") && Y > 15000.0 ? 1 : 0;
		HillBelow += (Lot.Grammar == TEXT("HillHouse") || Lot.Grammar == TEXT("Castle")) && Y < -5000.0 ? 1 : 0;
		Castle = Lot.Grammar == TEXT("Castle") ? &Lot : Castle;
	}
	TestTrue(FString::Printf(TEXT("the high blocks are Hill's (%d lots)"), Hill), Hill > 0);
	TestEqual(TEXT("every block north of the north street"), FlatOnTop, 0);
	TestEqual(TEXT("and none south of the middle street"), HillBelow, 0);
	TestTrue(FString::Printf(TEXT("the castle north of the upper street (%s)"), Castle ? *CentreOf(*Castle).ToString() : TEXT("none")), Castle && CentreOf(*Castle).Y > 5000.0);
	const bool bUnchosen = City.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Each) { return Each.Code == TEXT("DCT2020"); });
	TestFalse(TEXT("no district left unchosen"), bUnchosen);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
