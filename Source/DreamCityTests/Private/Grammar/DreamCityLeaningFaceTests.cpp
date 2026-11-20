// Copyright DreamMoon. All Rights Reserved.

// A sign's or an ad's face whose Facing leans up or down out of its scope's level keeps the lean -- X the way it looks, Z the
// world's up as it lies on the face -- and the words written there lie on it, its top and its foot alike; a door, and a face
// that looks level, stand level as they always did.

#include "DreamCityBuildings.h"
#include "DreamCityLettering.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLeaningFaceTests
{
	/** How far each corner of a sign's words stands out of the plane through its point square to the way it looks, least
	 *  and most. */
	FVector2D OutOfFace(const TArray<FDreamCityLetters>& Letters, const FDreamCityGrammarPoint& Point)
	{
		const FVector At = Point.Transform.GetLocation();
		const FVector Way = Point.Transform.GetUnitAxis(EAxis::X);
		FVector2D Range(TNumericLimits<double>::Max(), TNumericLimits<double>::Lowest());
		for (const FDreamCityLetters& Each : Letters)
		{
			for (const FVector& Corner : Each.Corners)
			{
				const double Out = FVector::DotProduct(Corner - At, Way);
				Range.X = FMath::Min(Range.X, Out);
				Range.Y = FMath::Max(Range.Y, Out);
			}
		}
		return Range;
	}
}

using namespace DreamCityLeaningFaceTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLeaningFaceTest, "DreamCity.Grammar.Signs.ASignsOrAnAdsFaceThatLeansKeepsItsLeanAndItsWordsLieOnIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLeaningFaceTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests::Grammar;
	const FString Source = TEXT(R"DCG(grammar Lean(Kit = "@dreamcity/kits/Box")
{
    Lot    -> Board Advert Door Level Walls
    Board  -> point("sign", Size = (50cm, 70cm), Offset = (0, 0, 1m), Facing = (0, 0.978148, 0.207912))
    Advert -> point("ad", Size = (60cm, 90cm), Offset = (1m, 0, 1m), Facing = (0, -0.978148, 0.207912))
    Door   -> point("door", Offset = (2m, 0, 0), Facing = (0, 0.978148, 0.207912))
    Level  -> point("sign", Size = (50cm, 70cm), Offset = (-1m, 0, 1m), Facing = (0, 1, 0))
    Walls  -> extrude(3m) comp(Faces) { Front: Front }
    Front  -> point("sign", Size = (1m, 40cm), Offset = (0, 2m, 5cm), Facing = (0, 0.5, 0.866025))
}
)DCG");
	FDreamCityGrammarIR Grammar;
	if (!CompileGrammar(*this, Source, TEXT("Lean"), Grammar))
	{
		return false;
	}
	const FDreamCityKit Kit;
	const FDreamCityLot Lot = MakeRectLot(TEXT("Lean"), FVector2D(0.0, 0.0), 20.0, 1200.0, 1000.0, 300.0);
	const FDreamCityGrammarOutput Output = ExpandForTest(Lot, Grammar, Kit);
	if (!TestEqual(TEXT("five points"), Output.Points.Num(), 5))
	{
		return false;
	}
	const auto Find = [&Output](const FName Tag, const double Width) -> const FDreamCityGrammarPoint*
	{
		return Output.Points.FindByPredicate([&](const FDreamCityGrammarPoint& Point) { return Point.Tags.Contains(Tag) && FMath::IsNearlyEqual(Point.Size.X, Width); });
	};
	const FDreamCityGrammarPoint* Board = Output.Points.FindByPredicate([](const FDreamCityGrammarPoint& Point) { return Point.Rule == TEXT("Board"); });
	const FDreamCityGrammarPoint* Level = Output.Points.FindByPredicate([](const FDreamCityGrammarPoint& Point) { return Point.Rule == TEXT("Level"); });
	const FDreamCityGrammarPoint* Advert = Find(DreamCity::Grammar::AdTag, 60.0);
	const FDreamCityGrammarPoint* Door = Output.Points.FindByPredicate([](const FDreamCityGrammarPoint& Point) { return Point.Tags.Contains(TEXT("door")); });
	const FDreamCityGrammarPoint* Front = Find(DreamCity::Grammar::SignTag, 100.0);
	if (!Board || !Level || !Advert || !Door || !Front)
	{
		AddError(TEXT("a point is missing"));
		return false;
	}
	const auto Up = [](const FDreamCityGrammarPoint& Point) { return Point.Transform.GetUnitAxis(EAxis::X).Z; };
	TestTrue(FString::Printf(TEXT("a sign's face on the ground leans 12 degrees back (%.4f)"), Up(*Board)), Board->bLeans && FMath::IsNearlyEqual(Up(*Board), 0.207912, 1e-4));
	TestTrue(FString::Printf(TEXT("an ad's too (%.4f)"), Up(*Advert)), Advert->bLeans && FMath::IsNearlyEqual(Up(*Advert), 0.207912, 1e-4));
	TestTrue(FString::Printf(TEXT("and one on a wall that looks up 30 degrees (%.4f)"), Up(*Front)), Front->bLeans && FMath::IsNearlyEqual(Up(*Front), 0.5, 1e-4));
	TestTrue(TEXT("a door does not: it stands level"), !Door->bLeans && Up(*Door) == 0.0);
	TestTrue(TEXT("nor a face that looks level"), !Level->bLeans && Up(*Level) == 0.0);
	// Its top the world's up as it lies on the face: square to the way it looks, its right level.
	const FVector BoardUp = Board->Transform.GetUnitAxis(EAxis::Z);
	TestTrue(TEXT("its top square to its way, up the face"), FMath::Abs(FVector::DotProduct(BoardUp, Board->Transform.GetUnitAxis(EAxis::X))) < 1e-6 && BoardUp.Z > 0.97);
	TestTrue(TEXT("its right level"), FMath::Abs(Board->Transform.GetUnitAxis(EAxis::Y).Z) < 1e-6);

	// The words on each face lie on it, its top and its foot alike, as far out as words stand off a sign.
	for (const FDreamCityGrammarPoint* Face : { Board, Front })
	{
		const TArray<FDreamCityLetters> Letters = DreamCity::LetterSigns(Lot, MakeArrayView(Face, 1), { TEXT("Lean") }, {});
		const FVector2D Out = OutOfFace(Letters, *Face);
		TestTrue(FString::Printf(TEXT("%s's words lie on it (%.3f to %.3f cm out)"), *Face->Rule.ToString(), Out.X, Out.Y),
			!Letters.IsEmpty() && FMath::IsNearlyEqual(Out.X, DreamCity::Lettering::SignWordsLift, 0.01) && FMath::IsNearlyEqual(Out.Y, DreamCity::Lettering::SignWordsLift, 0.01));
	}
	// And stood level, as a face that leans was before, the same words stand off the board by as much as the lean puts its
	// foot and its top apart: centimetres.
	FDreamCityGrammarPoint Stood = *Board;
	Stood.bLeans = false;
	const FVector2D Upright = OutOfFace(DreamCity::LetterSigns(Lot, MakeArrayView(&Stood, 1), { TEXT("Lean") }, {}), *Board);
	TestTrue(FString::Printf(TEXT("stood level, they would not (%.2f to %.2f cm out)"), Upright.X, Upright.Y), Upright.Y - Upright.X > 1.0);

	// Stand itself: a face that leans lays its corners on it; one that looks level, as it always did.
	const FVector2D Quad[] = { { -10.0, -20.0 }, { 10.0, -20.0 }, { 10.0, 20.0 } };
	const FVector Way = FVector(0.0, 0.978148, 0.207912);
	TArray<FVector> Corners;
	TArray<FVector2D> Flats;
	TestTrue(TEXT("stood leaning"), DreamCity::Lettering::Stand(Quad, FVector::ZeroVector, Way, 0.5, Corners, Flats, true));
	bool bOnFace = Corners.Num() == 3;
	for (const FVector& Corner : Corners)
	{
		bOnFace &= FMath::IsNearlyEqual(FVector::DotProduct(Corner, Way.GetSafeNormal()), 0.5, 1e-6);
	}
	TestTrue(TEXT("its corners on the face"), bOnFace);
	TArray<FVector> Level0;
	TArray<FVector> Level1;
	TArray<FVector2D> Unused;
	DreamCity::Lettering::Stand(Quad, FVector(5.0, 6.0, 7.0), FVector(0.3, 0.9, 0.0), 0.5, Level0, Unused);
	DreamCity::Lettering::Stand(Quad, FVector(5.0, 6.0, 7.0), FVector(0.3, 0.9, 0.0), 0.5, Level1, Unused, false);
	TestTrue(TEXT("a level face as ever"), Level0 == Level1);
	return true;
}

#endif
