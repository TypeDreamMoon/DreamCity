// Copyright DreamMoon. All Rights Reserved.

// The pattern a scatter lays (DreamCityScatter.h): no two of its places nearer than the spacing, across the tiles too; the
// places a density keeps every place less density kept, and more of them in proportion; the same places every time; and
// where they lie fixed in the plane, so what is laid over more of it lays the same places where both reach.

#include "DreamCityScatter.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityScatterPatternTests
{
	using namespace DreamCity::Scatter;

	/** The least distance between two of Places, found by squares Cell across. */
	double LeastApart(const TArray<FPlace>& Places, const double Cell)
	{
		TMap<FIntPoint, TArray<int32>> Squares;
		for (int32 Index = 0; Index < Places.Num(); ++Index)
		{
			Squares.FindOrAdd(FIntPoint(FMath::FloorToInt32(Places[Index].At.X / Cell), FMath::FloorToInt32(Places[Index].At.Y / Cell))).Add(Index);
		}
		double Least = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index < Places.Num(); ++Index)
		{
			const FIntPoint Here(FMath::FloorToInt32(Places[Index].At.X / Cell), FMath::FloorToInt32(Places[Index].At.Y / Cell));
			for (int32 DY = -1; DY <= 1; ++DY)
			{
				for (int32 DX = -1; DX <= 1; ++DX)
				{
					for (const int32 Other : Squares.FindRef(Here + FIntPoint(DX, DY)))
					{
						if (Other != Index)
						{
							Least = FMath::Min(Least, FVector2D::Distance(Places[Index].At, Places[Other].At));
						}
					}
				}
			}
		}
		return Least;
	}
}

using namespace DreamCityScatterPatternTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityScatterPatternTest, "DreamCity.Grammar.Scatter.ThePatternKeepsItsSpacingAndThinsInOrder",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityScatterPatternTest::RunTest(const FString& Parameters)
{
	const FPattern& Laid = Pattern();
	TestTrue(FString::Printf(TEXT("about the pattern's points (%d)"), Laid.Points.Num()), Laid.Points.Num() > PatternPoints * 3 / 4 && Laid.Points.Num() < PatternPoints * 5 / 4);
	// Filled: its nearest two four-fifths as far apart as a square grid of as many points has them.
	TestTrue(FString::Printf(TEXT("its points spread (least %.4f of the tile)"), Laid.Least), Laid.Least > 0.75 / FMath::Sqrt(static_cast<double>(Laid.Points.Num())));
	bool bRanked = true;
	for (int32 Index = 0; Index < Laid.Points.Num(); ++Index)
	{
		bRanked &= FMath::IsNearlyEqual(Laid.Points[Index].Rank, (Index + 0.5) / Laid.Points.Num());
	}
	TestTrue(TEXT("ranked in order"), bRanked);
	// Ranked as they spread: the first tenth lie further apart than the whole.
	double FirstApart = TNumericLimits<double>::Max();
	for (int32 A = 0; A < Laid.Points.Num() / 10; ++A)
	{
		for (int32 B = A + 1; B < Laid.Points.Num() / 10; ++B)
		{
			FVector2D D = (Laid.Points[A].At - Laid.Points[B].At).GetAbs();
			D = FVector2D(FMath::Min(D.X, 1.0 - D.X), FMath::Min(D.Y, 1.0 - D.Y));
			FirstApart = FMath::Min(FirstApart, D.Size());
		}
	}
	TestTrue(FString::Printf(TEXT("the first tenth spread wider (%.4f)"), FirstApart), FirstApart > 2.0 * Laid.Least);

	// Laid over 30 m by 20 m, 40 cm apart at least, across the tiles too.
	const FBox2D Bounds(FVector2D(-1234.5, -321.0), FVector2D(1765.5, 1679.0));
	TArray<FPlace> Places;
	if (!TestTrue(TEXT("places laid"), DreamCity::Scatter::Places(Bounds, 40.0, 7, 1 << 20, Places)))
	{
		return false;
	}
	// A filled pattern holds some three-fifths of the points packed as tight as they go: 7.2 a square metre at 40 cm.
	TestTrue(FString::Printf(TEXT("they fill the bounds (%d)"), Places.Num()), Places.Num() > 2000 && Places.Num() < 3200);
	TestTrue(TEXT("each in the bounds"), !Places.ContainsByPredicate([&Bounds](const FPlace& Place) { return !Bounds.IsInsideOrOn(Place.At); }));
	TestTrue(FString::Printf(TEXT("no two nearer than the spacing (%.3f cm)"), LeastApart(Places, 40.0)), LeastApart(Places, 40.0) >= 40.0 - 1e-6);

	// A density keeps the places whose rank is under it: more of it keeps what less did, and as many more as it is more.
	int32 Before = 0;
	bool bInProportion = true;
	for (const double Density : { 0.1, 0.25, 0.5, 0.75, 1.0 })
	{
		const int32 Kept = Places.FilterByPredicate([Density](const FPlace& Place) { return Place.Rank < Density; }).Num();
		bInProportion &= Kept > Before && FMath::Abs(Kept - Density * Places.Num()) < 0.05 * Places.Num();
		Before = Kept;
	}
	TestTrue(TEXT("thinned in proportion, each density keeping more"), bInProportion);

	// The same every time; and over a part of the bounds, the same places where both reach.
	TArray<FPlace> Again;
	DreamCity::Scatter::Places(Bounds, 40.0, 7, 1 << 20, Again);
	bool bSame = Again.Num() == Places.Num();
	for (int32 Index = 0; bSame && Index < Places.Num(); ++Index)
	{
		bSame = Again[Index].Tile == Places[Index].Tile && Again[Index].Index == Places[Index].Index && Again[Index].At == Places[Index].At && Again[Index].Rank == Places[Index].Rank;
	}
	TestTrue(TEXT("the same places, to the bit"), bSame);
	const FBox2D Part(FVector2D(0.0, 0.0), FVector2D(800.0, 600.0));
	TArray<FPlace> Within;
	DreamCity::Scatter::Places(Part, 40.0, 7, 1 << 20, Within);
	int32 Found = 0;
	for (const FPlace& Place : Within)
	{
		Found += Places.ContainsByPredicate([&Place](const FPlace& Each) { return Each.Tile == Place.Tile && Each.Index == Place.Index && Each.At == Place.At && Each.Rank == Place.Rank; }) ? 1 : 0;
	}
	TestTrue(TEXT("over part of it, the very places the whole has there"), Within.Num() > 0 && Found == Within.Num());

	// Another seed, other ranks; past the limit, none.
	TArray<FPlace> Other;
	DreamCity::Scatter::Places(Part, 40.0, 8, 1 << 20, Other);
	TestTrue(TEXT("another seed thins otherwise"), Other.Num() == Within.Num() && Other.ContainsByPredicate([&Within](const FPlace& Place) { return Place.Rank != Within[0].Rank; }));
	TArray<FPlace> Over;
	TestFalse(TEXT("too many places are none"), DreamCity::Scatter::Places(Bounds, 40.0, 7, 1000, Over) || !Over.IsEmpty());
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
