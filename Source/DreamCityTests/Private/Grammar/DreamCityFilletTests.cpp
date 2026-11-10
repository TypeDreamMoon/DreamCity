// Copyright DreamMoon. All Rights Reserved.

// fillet(Radius): a footprint's convex corners rounded to arcs in steps of 10 degrees, each half of an arc its edge's, so
// comp(Faces) runs a face on round its half of each corner -- a curved facade -- and a corner too close to the next to
// take the whole radius takes half of the edge between.

#include "DreamCityDcgCompiler.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityFilletTests
{
	using namespace DreamCityTests::Grammar;

	const TCHAR* const FilletSource = TEXT(R"DCG(grammar Rounded
{
    Lot  -> fillet(3m) extrude(lot.height) Mass
    Mass -> comp(Faces) { Front: F  Side: S  Back: B  Top: T }
    F -> poly(Material = "front")
    S -> poly(Material = "side")
    B -> poly(Material = "back")
    T -> poly(Material = "top")
}

grammar Round
{
    Lot  -> fillet(100m) extrude(lot.height) Mass
    Mass -> comp(Faces) { Top: T }
    T -> poly(Material = "top")
}
)DCG");

	double Area(const TArray<FVector>& Ring)
	{
		double Twice = 0.0;
		for (int32 Index = 0; Index < Ring.Num(); ++Index)
		{
			Twice += FVector2D::CrossProduct(FVector2D(Ring[Index]), FVector2D(Ring[(Index + 1) % Ring.Num()]));
		}
		return FMath::Abs(Twice) * 0.5;
	}
}

using namespace DreamCityFilletTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFilletTest, "DreamCity.Grammar.Fillet.RoundedCornersBendAFaceRoundEachHalf",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFilletTest::RunTest(const FString& Parameters)
{
	FDreamCityGrammarIR Rounded;
	FDreamCityGrammarIR Round;
	if (!CompileGrammar(*this, FilletSource, TEXT("Rounded"), Rounded) || !CompileGrammar(*this, FilletSource, TEXT("Round"), Round))
	{
		return false;
	}
	const FDreamCityKit NoKit;
	const FDreamCityLot Lot = MakeRectLot(TEXT("Corner"), FVector2D(0, 0), 0.0, 2000.0, 1200.0, 900.0);
	const FDreamCityGrammarOutput Out = ExpandForTest(Lot, Rounded, NoKit);

	// The top: each corner an arc of nine steps, the area a rectangle's less (4 - pi) r2.
	const FDreamCityGrammarPolygon* Top = Out.Polygons.FindByPredicate([](const FDreamCityGrammarPolygon& Polygon) { return Polygon.Material == TEXT("top"); });
	if (!TestNotNull(TEXT("a top"), Top))
	{
		return false;
	}
	TestEqual(TEXT("four corners of nine steps"), Top->Points.Num(), 40);
	const double Expected = 2000.0 * 1200.0 - (4.0 - UE_DOUBLE_PI) * 300.0 * 300.0;
	TestTrue(FString::Printf(TEXT("its area a rounded rectangle's (%.0f, %.0f cm2)"), Area(Top->Points), Expected), FMath::Abs(Area(Top->Points) - Expected) < Expected * 0.002);

	// One face to a side, each running round its half of the two corners at its ends: a front, two sides, a back.
	TSet<FString> Faces;
	for (const FDreamCityGrammarPolygon& Polygon : Out.Polygons)
	{
		if (Polygon.Material == TEXT("top"))
		{
			continue;
		}
		// The face's selector in the path: [front.0], [side.1] and so on.
		for (const TCHAR* Category : { TEXT("[front."), TEXT("[side."), TEXT("[back.") })
		{
			const int32 Open = Polygon.Path.Find(Category);
			if (Open != INDEX_NONE)
			{
				Faces.Add(Polygon.Path.Mid(Open, Polygon.Path.Find(TEXT("]"), ESearchCase::CaseSensitive, ESearchDir::FromStart, Open) - Open + 1));
			}
		}
	}
	TestTrue(FString::Printf(TEXT("a face to each side, round its corners (%s)"), *FString::Join(Faces.Array(), TEXT(" "))),
		Faces.Num() == 4 && Faces.Contains(TEXT("[front.0]")) && Faces.Contains(TEXT("[side.0]")) && Faces.Contains(TEXT("[side.1]")) && Faces.Contains(TEXT("[back.0]")));

	// A radius larger than the lot: each corner takes half of its shorter edge, the ends of the short sides arcs meeting.
	const FDreamCityGrammarOutput Big = ExpandForTest(Lot, Round, NoKit);
	const FDreamCityGrammarPolygon* Disc = Big.Polygons.FindByPredicate([](const FDreamCityGrammarPolygon& Polygon) { return Polygon.Material == TEXT("top"); });
	if (TestNotNull(TEXT("a rounded top"), Disc))
	{
		bool bNoRepeat = true;
		for (int32 Index = 0; Index < Disc->Points.Num(); ++Index)
		{
			bNoRepeat &= FVector::Dist2D(Disc->Points[Index], Disc->Points[(Index + 1) % Disc->Points.Num()]) > 1.0;
		}
		TestTrue(TEXT("no point twice where two arcs meet"), bNoRepeat);
		const double Stadium = 800.0 * 1200.0 + UE_DOUBLE_PI * 600.0 * 600.0;
		TestTrue(FString::Printf(TEXT("a stadium's area (%.0f, %.0f cm2)"), Area(Disc->Points), Stadium), FMath::Abs(Area(Disc->Points) - Stadium) < Stadium * 0.005);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
