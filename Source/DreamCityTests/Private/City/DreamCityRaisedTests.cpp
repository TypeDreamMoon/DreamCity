// Copyright DreamMoon. All Rights Reserved.

// Raised signs (City.md, Raised signs): a word's glyphs filled as their font fills them, and the bevel round their front's
// edge -- each shape's rings moved in vertex for vertex, step by step along a quarter round, and a shape whose stroke is too
// thin for the bevel left flat rather than crossed.

#include "DreamCityLettering.h"
#include "DreamCityRaised.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityRaisedTests
{
	using namespace DreamCity::Raised;

	double Area(const TConstArrayView<FVector2D> Ring)
	{
		double Twice = 0.0;
		for (int32 Index = 0; Index < Ring.Num(); ++Index)
		{
			Twice += FVector2D::CrossProduct(Ring[Index], Ring[(Index + 1) % Ring.Num()]);
		}
		return Twice * 0.5;
	}

	/** Whether two segments cross or touch, worked out apart from what the bevel works it out with. */
	bool Cross(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FVector2D& D)
	{
		const FVector2D R = B - A;
		const FVector2D S = D - C;
		const double Denominator = FVector2D::CrossProduct(R, S);
		if (FMath::IsNearlyZero(Denominator))
		{
			return false;
		}
		const double T = FVector2D::CrossProduct(C - A, S) / Denominator;
		const double U = FVector2D::CrossProduct(C - A, R) / Denominator;
		return T >= 0.0 && T <= 1.0 && U >= 0.0 && U <= 1.0;
	}

	/** Whether rings are simple and apart: no segment crossing another but its neighbours. */
	bool Apart(const TConstArrayView<TArray<FVector2D>> Rings)
	{
		for (int32 R1 = 0; R1 < Rings.Num(); ++R1)
		{
			for (int32 E1 = 0; E1 < Rings[R1].Num(); ++E1)
			{
				for (int32 R2 = R1; R2 < Rings.Num(); ++R2)
				{
					for (int32 E2 = R2 == R1 ? E1 + 1 : 0; E2 < Rings[R2].Num(); ++E2)
					{
						const int32 Count = Rings[R1].Num();
						if (R2 == R1 && (E2 - E1 <= 1 || E2 - E1 == Count - 1))
						{
							continue;
						}
						if (Cross(Rings[R1][E1], Rings[R1][(E1 + 1) % Count], Rings[R2][E2], Rings[R2][(E2 + 1) % Rings[R2].Num()]))
						{
							return false;
						}
					}
				}
			}
		}
		return true;
	}

	/** A word's shapes bevelled: how many, how many bevelled, and whether every bevelled one's steps are simple, apart and turned
	 *  as its rings are. */
	struct FChecked
	{
		int32 Shapes = 0;
		int32 Bevelled = 0;
		int32 Holes = 0;
		bool bSound = true;
	};

	FChecked Check(const FString& Text, const double Width)
	{
		FChecked Out;
		TArray<TArray<TArray<FVector2D>>> Shapes;
		if (!DreamCity::Lettering::ShapeSignFilled(Text, DreamCity::Lettering::DefaultFont(), 512.0, 128.0, Shapes))
		{
			Out.bSound = false;
			return Out;
		}
		for (const FBevelledShape& Shape : Bevel(Shapes, Width, 2))
		{
			++Out.Shapes;
			Out.Holes += Shape.Rings.Num() - 1;
			Out.bSound &= Area(Shape.Rings[0]) > 0.0;
			for (int32 Hole = 1; Hole < Shape.Rings.Num(); ++Hole)
			{
				Out.bSound &= Area(Shape.Rings[Hole]) < 0.0;
			}
			if (!Shape.IsBevelled())
			{
				continue;
			}
			++Out.Bevelled;
			for (const TArray<TArray<FVector2D>>& Step : Shape.Steps)
			{
				Out.bSound &= Step.Num() == Shape.Rings.Num() && Apart(Step);
				for (int32 Ring = 0; Ring < Step.Num(); ++Ring)
				{
					Out.bSound &= Step[Ring].Num() == Shape.Rings[Ring].Num() && (Area(Step[Ring]) > 0.0) == (Area(Shape.Rings[Ring]) > 0.0);
				}
			}
		}
		return Out;
	}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRaisedBevelTest, "DreamCity.Signs.Raised.AWordsBevelStepsInVertexForVertexWhereItsStrokesHoldIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRaisedBevelTest::RunTest(const FString& Parameters)
{
	// A square moved in: a square, corner for corner; a hole moved in grows, as the shape round it shrinks.
	const TArray<FVector2D> Square = { { 0, 0 }, { 10, 0 }, { 10, 10 }, { 0, 10 } };
	const TArray<FVector2D> In = Inset(Square, 1.0);
	TestTrue(TEXT("a square moved in a unit, corner for corner"), In.Num() == 4 && In[0].Equals({ 1, 1 }, 1e-9) && In[1].Equals({ 9, 1 }, 1e-9) && In[2].Equals({ 9, 9 }, 1e-9)
		&& In[3].Equals({ 1, 9 }, 1e-9));
	const TArray<FVector2D> Hole = { { 3, 3 }, { 3, 7 }, { 7, 7 }, { 7, 3 } };
	TestTrue(TEXT("a hole, clockwise, grows"), Inset(Hole, 1.0)[0].Equals({ 2, 2 }, 1e-9));
	// A sharp corner's mitre is cut off at MostMitre widths.
	const TArray<FVector2D> Spike = { { 0, 0 }, { 100, 1 }, { 0, 2 } };
	TestTrue(TEXT("a spike's corner moved in no more than MostMitre widths"), FVector2D::Distance(Inset(Spike, 1.0)[1], Spike[1]) <= MostMitre + 1e-9);

	// Its bevel: two steps along a quarter round, in Width (1 - cos) and up sin of 45 and 90 degrees.
	const TArray<FBevelledShape> Bevelled = Bevel({ { Square, Hole } }, 1.0, 2);
	TestTrue(TEXT("a square with a hole, bevelled"), Bevelled.Num() == 1 && Bevelled[0].IsBevelled() && Bevelled[0].Steps.Num() == 2);
	if (Bevelled.Num() == 1 && Bevelled[0].Steps.Num() == 2)
	{
		TestTrue(TEXT("along a quarter round"), FMath::IsNearlyEqual(Bevelled[0].Insets[0], 1.0 - FMath::Cos(UE_DOUBLE_HALF_PI * 0.5), 1e-9) && FMath::IsNearlyEqual(Bevelled[0].Insets[1], 1.0, 1e-9)
			&& FMath::IsNearlyEqual(Bevelled[0].Rises[0], FMath::Sin(UE_DOUBLE_HALF_PI * 0.5), 1e-9) && FMath::IsNearlyEqual(Bevelled[0].Rises[1], 1.0, 1e-9));
		TestTrue(TEXT("its last step its rings moved in the whole width"), Bevelled[0].Steps[1][0][0].Equals({ 1, 1 }, 1e-9) && Bevelled[0].Steps[1][1][0].Equals({ 2, 2 }, 1e-9));
	}
	// A stroke thinner than twice the bevel, or a hole wider than the space round it, is left flat, never crossed.
	const TArray<FVector2D> Thin = { { 0, 0 }, { 10, 0 }, { 10, 1 }, { 0, 1 } };
	TestFalse(TEXT("a stroke too thin for the bevel left flat"), Bevel({ { Thin } }, 1.0, 2)[0].IsBevelled());
	const TArray<FVector2D> WideHole = { { 0.5, 0.5 }, { 0.5, 9.5 }, { 9.5, 9.5 }, { 9.5, 0.5 } };
	TestFalse(TEXT("a wall too thin round its hole left flat"), Bevel({ { Square, WideHole } }, 1.0, 2)[0].IsBevelled());
	TestFalse(TEXT("no width, no bevel"), Bevel({ { Square } }, 0.0, 2)[0].IsBevelled());

	// A word's glyphs, filled: a shape a letter or so, the holes of its o's and e's; each bevelled sound, those whose strokes
	// hold it bevelled; and the densest characters, left flat where they must be, never crossed.
	const FChecked Latin = Check(TEXT("Boulangerie"), 1.5);
	TestTrue(FString::Printf(TEXT("a Latin word filled and bevelled (%d shapes, %d holes, %d bevelled)"), Latin.Shapes, Latin.Holes, Latin.Bevelled),
		Latin.bSound && Latin.Shapes >= 11 && Latin.Holes >= 6 && Latin.Bevelled * 10 >= Latin.Shapes * 8);
	// Some of the densest characters there are, and a shop street's.
	const TCHAR DenseChars[] = { 0x9B31, 0x9F8D, 0x9A6A, 0x9F49, 0x5546, 0x5E97, 0x8857, 0 };
	const FChecked Dense = Check(DenseChars, 2.0);
	TestTrue(FString::Printf(TEXT("dense characters, sound where bevelled (%d shapes, %d bevelled)"), Dense.Shapes, Dense.Bevelled), Dense.bSound && Dense.Shapes > 0);
	const FChecked Wide = Check(FString(DenseChars).Left(4), 6.0);
	TestTrue(FString::Printf(TEXT("and with a wide bevel, flat where it does not hold (%d of %d bevelled)"), Wide.Bevelled, Wide.Shapes), Wide.bSound && Wide.Bevelled < Wide.Shapes);
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
