// Copyright DreamMoon. All Rights Reserved.

// Paint: a hand paints layers of weights over a city, and its .dct reads them where it is evaluated -- paint(Layer),
// 0 to 1 -- to choose districts, heights, grammars. A brush adds weight inside its radius and less towards its edge,
// and rubs it out again; a layer's weight between cells is blended from the four nearest.

#include "DreamCityCity.h"
#include "DreamCityDctCodes.h"
#include "DreamCityDctCompiler.h"
#include "DreamCityLot.h"
#include "DreamCityPaint.h"
#include "Fixtures/DreamCityCityFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityPaintTests
{
	/** A town 300 m square, its blocks 50 m, each block one lot; Shops where the Shops layer is painted, else Homes,
	 *  whose height rises with the Tall layer. */
	const TCHAR* const PaintedTown = TEXT(R"DCT(city Painted(Seed = 3, Paint = "Town/Zoning")
{
    Boundary = rect(Size = (300m, 300m), Center = (0m, 0m));

    network {
        class Street { Width = 8m; Sidewalk = 2m; }
    }

    district Shops {
        Where  = paint(Shops) > 0.5;
        Fill   = grid(Cell = (50m, 50m), Class = Street);
        Lots   = whole;
        Height = 40m;
    }

    district Homes {
        Where  = else;
        Fill   = grid(Cell = (50m, 50m), Class = Street);
        Lots   = whole;
        Height = 10m + paint(Tall) * 30m;
    }
}
)DCT");

	FVector2D CentreOf(const FDreamCityLot& Lot)
	{
		FVector2D Sum = FVector2D::ZeroVector;
		for (const FVector2D& Corner : Lot.Polygon)
		{
			Sum += Corner;
		}
		return Lot.Polygon.IsEmpty() ? Sum : Sum / Lot.Polygon.Num();
	}

	/** Paint with the layers named, nothing painted yet. */
	FDreamCityPaint Layers(std::initializer_list<const TCHAR*> Names)
	{
		FDreamCityPaint Paint;
		Paint.CellSize = 500.0;
		Paint.Origin = FVector2D(-20000.0, -20000.0);
		for (const TCHAR* Name : Names)
		{
			Paint.Layers.AddDefaulted_GetRef().Name = Name;
		}
		return Paint;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPaintBrushTest, "DreamCity.City.Paint.ABrushPaintsAndRubsOut",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPaintBrushTest::RunTest(const FString& Parameters)
{
	FDreamCityPaint Paint = DreamCityPaintTests::Layers({ TEXT("Shops") });
	TestTrue(TEXT("a dab of full strength paints"), Paint.Dab(0, FVector2D(0, 0), 2000.0, 1.0, 1.0));
	TestEqual(TEXT("all of it where the brush stood"), Paint.Weight(TEXT("Shops"), FVector2D(0, 0)), 1.0, 1e-6);
	TestEqual(TEXT("nothing beyond its reach"), Paint.Weight(TEXT("Shops"), FVector2D(4000, 0)), 0.0);
	TestEqual(TEXT("nothing in a layer it has not"), Paint.Weight(TEXT("Parks"), FVector2D(0, 0)), 0.0);

	// Between the centre of a painted cell and that of a cell left alone, half way: half.
	FDreamCityPaint Edge = DreamCityPaintTests::Layers({ TEXT("Shops") });
	Edge.Layers[0].Cells.Add(FIntPoint(40, 40), 255);
	const FVector2D Painted = Edge.CentreOf(FIntPoint(40, 40));
	const FVector2D Beside = Edge.CentreOf(FIntPoint(41, 40));
	TestEqual(TEXT("blended between cells"), Edge.Weight(0, (Painted + Beside) * 0.5), 0.5, 1e-6);

	// A soft brush paints less towards its edge.
	FDreamCityPaint Soft = DreamCityPaintTests::Layers({ TEXT("Shops") });
	Soft.Dab(0, FVector2D(0, 0), 4000.0, 0.5, 0.0);
	TestTrue(TEXT("a soft brush, half strength: most at its centre, less towards its edge"),
		Soft.Weight(0, FVector2D(0, 0)) > Soft.Weight(0, FVector2D(2500, 0)) && Soft.Weight(0, FVector2D(2500, 0)) > 0.0 && Soft.Weight(0, FVector2D(0, 0)) <= 0.51);

	// Rubbing out takes the cells away.
	TestTrue(TEXT("rubbing out changes it"), Paint.Dab(0, FVector2D(0, 0), 5000.0, -1.0, 1.0));
	TestTrue(TEXT("and leaves nothing"), Paint.Layers[0].Cells.IsEmpty() && !Paint.Bounds().bIsValid);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPaintDistrictTest, "DreamCity.City.Paint.ACityIsMadeAsItIsPainted",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPaintDistrictTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityPaintTests;

	// Tall painted over the east half: homes there are 40 m, in the west 10 m.
	DreamCityTests::FDctSplineTable Level;
	FDreamCityPaint Zoning = Layers({ TEXT("Shops"), TEXT("Tall") });
	for (double Y = -16000.0; Y <= 16000.0; Y += 1000.0)
	{
		for (double X = 2500.0; X <= 16000.0; X += 1000.0)
		{
			Zoning.Dab(1, FVector2D(X, Y), 1200.0, 1.0, 1.0);
		}
	}
	Level.Paints.Add(TEXT("Town/Zoning"), Zoning);
	const FDreamCityDctResult Homes = DreamCity::Dct::Compile(PaintedTown, &Level);
	for (const FDreamCityDiagnostic& Diagnostic : Homes.Diagnostics)
	{
		AddInfo(Diagnostic.ToString());
	}
	if (!TestFalse(TEXT("the town compiles with its paint"), Homes.HasErrors()))
	{
		return false;
	}
	const FDreamCityLayout Built = DreamCity::BuildCity(Homes.City);
	int32 East = 0;
	int32 West = 0;
	bool bAsPainted = !Built.Lots.IsEmpty();
	for (const FDreamCityLot& Lot : Built.Lots)
	{
		const double Height = Lot.Values.FindRef(DreamCity::LotValues::Height);
		const FVector2D Centre = CentreOf(Lot);
		if (Centre.X > 5000.0)
		{
			++East;
			bAsPainted &= FMath::IsNearlyEqual(Height, 4000.0, 1.0);
		}
		else if (Centre.X < -2000.0)
		{
			++West;
			bAsPainted &= FMath::IsNearlyEqual(Height, 1000.0, 1.0);
		}
	}
	AddInfo(FString::Printf(TEXT("%d lots, %d east, %d west"), Built.Lots.Num(), East, West));
	TestTrue(TEXT("homes tall where Tall is painted, low where it is not"), bAsPainted && East > 0 && West > 0);

	// Shops painted over the whole town: every block is a shop's, 40 m.
	for (double Y = -16000.0; Y <= 16000.0; Y += 1000.0)
	{
		for (double X = -16000.0; X <= 16000.0; X += 1000.0)
		{
			Zoning.Dab(0, FVector2D(X, Y), 1200.0, 1.0, 1.0);
		}
	}
	Level.Paints.Add(TEXT("Town/Zoning"), Zoning);
	const FDreamCityLayout Shops = DreamCity::BuildCity(DreamCity::Dct::Compile(PaintedTown, &Level).City);
	TestTrue(TEXT("painted all over with Shops, it is all shops"), !Shops.Lots.IsEmpty()
		&& !Shops.Lots.ContainsByPredicate([](const FDreamCityLot& Lot) { return !FMath::IsNearlyEqual(Lot.Values.FindRef(DreamCity::LotValues::Height), 4000.0, 1.0); }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPaintProblemsTest, "DreamCity.City.Paint.ProblemsAreReportedWhereTheyAre",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPaintProblemsTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::DctCodes;
	DreamCityTests::FDctSplineTable Level;
	Level.Paints.Add(TEXT("Town/Zoning"), DreamCityPaintTests::Layers({ TEXT("Shops") }));
	struct FProblem
	{
		const TCHAR* Source;
		const TCHAR* Code;
		int32 Line;
		int32 Column;
		bool bLevel;
	};
	const FProblem Problems[] =
	{
		{ TEXT("city A {\n  district D { Height = paint(Shops) * 10m; }\n}"), NotHere, 2, 25, true },
		{ TEXT("city A(Paint = \"Town/Nowhere\") {\n  district D { }\n}"), PaintNotFound, 1, 0, true },
		{ TEXT("city A(Paint = \"Town/Zoning\") {\n  district D { }\n}"), PaintNotFound, 1, 0, false },
		{ TEXT("city A(Paint = \"Town/Zoning\") {\n  district D { Height = paint(Parks) * 10m; }\n}"), UnknownName, 2, 31, true },
		{ TEXT("city A(Paint = \"Town/Zoning\") {\n  district D { Height = paint(\"Shops\") * 10m; }\n}"), WrongArgument, 2, 31, true },
	};
	for (const FProblem& Problem : Problems)
	{
		const FDreamCityDctResult Result = DreamCity::Dct::Compile(Problem.Source, Problem.bLevel ? &Level : nullptr);
		const bool bFound = Result.Diagnostics.ContainsByPredicate([&Problem](const FDreamCityDiagnostic& Diagnostic)
		{
			return Diagnostic.Code == Problem.Code && Diagnostic.Line == Problem.Line && (Problem.Column == 0 || Diagnostic.Column == Problem.Column);
		});
		if (!TestTrue(FString::Printf(TEXT("%s at %d:%d in: %s"), Problem.Code, Problem.Line, Problem.Column, *FString(Problem.Source).Replace(TEXT("\n"), TEXT(" | "))), bFound))
		{
			for (const FDreamCityDiagnostic& Diagnostic : Result.Diagnostics)
			{
				AddInfo(Diagnostic.ToString());
			}
		}
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
