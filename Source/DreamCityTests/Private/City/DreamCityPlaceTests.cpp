// Copyright DreamMoon. All Rights Reserved.

// What zoning asks of a place about the city's lines and areas: which side of a river or a ring road it lies on,
// whether it is within a closed road or outside it, and how near a line it is. A town split by a river and a cross
// street, with a ring road hung from the cross street by two lanes in its south-west quarter, takes a district for
// each quarter by those questions alone.

#include "DreamCityCity.h"
#include "DreamCityDctCompiler.h"
#include "Fixtures/DreamCityLayoutFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityPlaceTests
{
	const TCHAR* const SidesTown = TEXT(R"DCT(city Sides(Seed = 4)
{
    Boundary = rect(Size = (400m, 300m));

    network {
        River = water(line((0m, -200m), (12m, 0m), (0m, 200m)), Width = 20m, Bank = 5m, Bridges = Main);
        Cross = line((-220m, 0m), (220m, 0m), Class = Main);
        Ring  = polygon((-190m, -100m), (-120m, -100m), (-120m, -40m), (-190m, -40m), Class = Lane);
        Left  = line((-190m, -40m), (-190m, 0m), Class = Lane);
        Right = line((-120m, -40m), (-120m, 0m), Class = Lane);
        class Main { Width = 12m; Sidewalk = 2m; }
        class Lane { Width = 6m;  Sidewalk = 1m; }
    }

    district Walled    { Where = inside(Ring); Fill = none; Lots = whole; }
    district North     { Where = west(River) && block.y > 0m; Fill = grid(Cell = (40m, 30m), Class = Lane); }
    district Riverside { Where = near(River, 120m) && east(River) && block.y > 0m; Fill = grid(Cell = (40m, 30m), Class = Lane); }
    district Beside    { Where = east(Ring) && east(River) && outside(Ring); Fill = grid(Cell = (40m, 30m), Class = Lane); }
    district Rest      { Where = else; Fill = none; Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m, MinArea = 60m2); }
}
)DCT");

	/** Inside the ring road, 2 m in from its centreline: lots within it lie 4 m in, lots round it 4 m out. */
	const FBox2D WithinRing(FVector2D(-18800, -9800), FVector2D(-12200, -4200));
}

using namespace DreamCityPlaceTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPlaceSidesTest, "DreamCity.City.Places.ABlockKnowsItsSideOfALineAndWhetherItIsWithin",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPlaceSidesTest::RunTest(const FString& Parameters)
{
	const FDreamCityDctResult Compiled = DreamCity::Dct::Compile(SidesTown);
	for (const FDreamCityDiagnostic& Diagnostic : Compiled.Diagnostics)
	{
		AddInfo(Diagnostic.ToString());
	}
	TestEqual(TEXT("nothing to say"), Compiled.Diagnostics.Num(), 0);
	if (Compiled.HasErrors())
	{
		return false;
	}
	TestTrue(TEXT("the network's names are lines to measure from"), Compiled.City.Lines.Contains(TEXT("River")) && Compiled.City.Lines.Contains(TEXT("Cross"))
		&& Compiled.City.Lines.Contains(TEXT("Ring")));
	const TArray<FVector2D>& Ring = Compiled.City.Lines[TEXT("Ring")][0];
	TestTrue(TEXT("the ring closes on itself"), Ring.Num() == 5 && Ring[0] == Ring.Last());

	const FDreamCityLayout City = DreamCity::BuildCity(Compiled.City);
	TestFalse(TEXT("it builds"), City.HasErrors());
	const FDreamCityId Id = DreamCity::CityId(TEXT("Sides"));
	TMap<FName, int32> Count;
	TArray<FString> Misplaced;
	for (const FDreamCityLot& Lot : City.Lots)
	{
		FVector2D At = FVector2D::ZeroVector;
		for (const FVector2D& Point : Lot.Polygon)
		{
			At += Point / Lot.Polygon.Num();
		}
		const bool bInRing = !Lot.Polygon.ContainsByPredicate([](const FVector2D& Point) { return !WithinRing.IsInside(Point); });
		const bool bByRing = Lot.Polygon.ContainsByPredicate([](const FVector2D& Point) { return WithinRing.IsInside(Point); });
		for (const FDreamCityDistrictRules& Rules : Compiled.City.Districts)
		{
			if (Lot.District != DreamCity::DistrictId(Id, Rules.Name))
			{
				continue;
			}
			++Count.FindOrAdd(Rules.Name);
			const FString Name = Rules.Name.ToString();
			const bool bWhere = Name == TEXT("Walled") ? bInRing
				: Name == TEXT("North") ? At.X < 0 && At.Y > 0
				: Name == TEXT("Riverside") ? At.X > 0 && At.Y > 0
				: Name == TEXT("Beside") ? At.X > 0 && At.Y < 0
				: At.X < 0 && At.Y < 0 && !bByRing;
			if (!bWhere)
			{
				Misplaced.Add(FString::Printf(TEXT("%s at %s"), *Name, *FString::JoinBy(Lot.Polygon, TEXT(" "), [](const FVector2D& P) { return FString::Printf(TEXT("(%.0f,%.0f)"), P.X, P.Y); })));
			}
		}
	}
	TestTrue(FString::Printf(TEXT("lots in every district (walled %d, north %d, riverside %d, beside %d, rest %d)"), Count.FindRef(TEXT("Walled")), Count.FindRef(TEXT("North")),
		Count.FindRef(TEXT("Riverside")), Count.FindRef(TEXT("Beside")), Count.FindRef(TEXT("Rest"))),
		Count.FindRef(TEXT("Walled")) >= 1 && Count.FindRef(TEXT("North")) > 0 && Count.FindRef(TEXT("Riverside")) > 0 && Count.FindRef(TEXT("Beside")) > 0 && Count.FindRef(TEXT("Rest")) > 0);
	TestTrue(FString::Printf(TEXT("each where its Where says (%s)"), *FString::Join(Misplaced, TEXT("; "))), Misplaced.IsEmpty());
	DreamCityTests::DrawLayout(*this, TEXT("City_Sides"), City);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPlaceProblemsTest, "DreamCity.City.Places.QuestionsAboutPlacesNameWhatTheCityDeclares",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPlaceProblemsTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::DctCodes;
	const auto Says = [this](const FString& Where, const TCHAR* Code, const int32 Column, const TCHAR* What)
	{
		const FString Source = FString(SidesTown).Replace(TEXT("Where = inside(Ring);"), *FString::Printf(TEXT("Where = %s;"), *Where));
		const FDreamCityDctResult Result = DreamCity::Dct::Compile(Source);
		const bool bFound = Result.Diagnostics.ContainsByPredicate([Code, Column](const FDreamCityDiagnostic& Diagnostic)
		{
			return Diagnostic.Code == Code && Diagnostic.Line == 15 && Diagnostic.Column == Column;
		});
		TestTrue(FString::Printf(TEXT("%s: %s"), What, *Where), bFound);
		if (!bFound)
		{
			for (const FDreamCityDiagnostic& Diagnostic : Result.Diagnostics)
			{
				AddInfo(Diagnostic.ToString());
			}
		}
	};
	// "    district Walled    { Where = " is 33 characters: the expression starts at column 34.
	Says(TEXT("inside(River)"), WrongArgument, 41, TEXT("an open line has no inside"));
	Says(TEXT("near(River)"), MissingArgument, 34, TEXT("near() needs a distance"));
	Says(TEXT("near(Canal, 5m)"), UnknownName, 39, TEXT("near() of nothing the city declares"));
	Says(TEXT("east(Main)"), UnknownName, 39, TEXT("east() of a class, not a line"));
	Says(TEXT("near(River, 5)"), Dimension, 46, TEXT("near()'s distance is a length"));
	Says(TEXT("west(River) > 0m"), Dimension, 46, TEXT("west() is a condition"));

	const FDreamCityDctResult Clash = DreamCity::Dct::Compile(FString(SidesTown).Replace(TEXT("Cross = line"), TEXT("Main = line")));
	TestTrue(TEXT("a road named as a class is two things for dist()"), Clash.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic)
	{
		return Diagnostic.Code == DuplicateName && Diagnostic.Line == 7;
	}));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
