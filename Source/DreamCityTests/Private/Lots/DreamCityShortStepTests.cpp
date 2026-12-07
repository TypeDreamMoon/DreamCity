// Copyright DreamMoon. All Rights Reserved.

// No more short steps between lots than today, in the test town and the library's cities. A short step is a wall two lots share,
// shorter than a notch, from a corner where a third lot, a street or open ground meets them to another such corner, the outline
// of one of the two turning at both: tidying never moves those corners, so it is there for good -- two cuts that landed a metre
// apart where one corner would have done, or a cut that landed on a step in the back of the lots across. Each city may have no
// more than it has now: one more is a new step, named where it lies.

#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityLayoutFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityShortStepTests
{
	/** A wall shorter than this is a step, cm... */
	constexpr double StepLength = 200.0;

	/** ...and longer than this is not a crack of the arithmetic, cm. */
	constexpr double CrackLength = 5.0;

	/** A corner turning less than this is no corner, degrees. */
	constexpr double CornerTurn = 5.0;

	double TurnAt(const TArray<FVector2D>& Ring, const int32 Index)
	{
		const int32 Count = Ring.Num();
		const FVector2D In = (Ring[Index] - Ring[(Index + Count - 1) % Count]).GetSafeNormal();
		const FVector2D Out = (Ring[(Index + 1) % Count] - Ring[Index]).GetSafeNormal();
		return FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector2D::DotProduct(In, Out), -1.0, 1.0)));
	}

	/** Each short step of a layout, once: where it lies and how long it is. */
	TArray<FString> ShortSteps(const FDreamCityLayout& Layout)
	{
		TArray<FString> Steps;
		TSet<FString> Seen;
		for (const FDreamCityLot& Lot : Layout.Lots)
		{
			const TArray<FVector2D>& Ring = Lot.Polygon;
			const int32 Count = Ring.Num();
			if (Lot.Edges.Num() != Count)
			{
				continue;
			}
			for (int32 Edge = 0; Edge < Count; ++Edge)
			{
				const FDreamCityLotEdge& Here = Lot.Edges[Edge];
				const double Length = FVector2D::Distance(Ring[Edge], Ring[(Edge + 1) % Count]);
				if (Here.Category == EDreamCityEdgeCategory::Front || !Here.Neighbor.IsValid() || Length <= CrackLength || Length >= StepLength)
				{
					continue;
				}
				// What lies across the edges before and after is something else at both ends: a third lot, a street, open ground.
				const FDreamCityLotEdge& Before = Lot.Edges[(Edge + Count - 1) % Count];
				const FDreamCityLotEdge& After = Lot.Edges[(Edge + 1) % Count];
				const auto Same = [&Here](const FDreamCityLotEdge& Other) { return Other.Neighbor == Here.Neighbor && Other.Category == Here.Category; };
				if (Same(Before) || Same(After) || TurnAt(Ring, Edge) < CornerTurn || TurnAt(Ring, (Edge + 1) % Count) < CornerTurn)
				{
					continue;
				}
				const FVector2D Middle = (Ring[Edge] + Ring[(Edge + 1) % Count]) * 0.5;
				const FString Key = FString::Printf(TEXT("%.0f,%.0f"), Middle.X / 10.0, Middle.Y / 10.0);
				bool bAgain = false;
				Seen.Add(Key, &bAgain);
				if (!bAgain)
				{
					Steps.Add(FString::Printf(TEXT("%.2f m about (%.1f, %.1f)"), Length / 100.0, Middle.X / 100.0, Middle.Y / 100.0));
				}
			}
		}
		return Steps;
	}

	struct FCity
	{
		const TCHAR* Name;

		/** How many short steps it has today, at most. */
		int32 Ceiling;
	};

	/** The test town and the library's cities. Lower a ceiling when a city has fewer. Before a cut landing within Notch of a corner
	 *  of land claimed before was turned onto it they had 14, 9, 118, 0 and 0. */
	const FCity Cities[] = {
		{ TEXT("the test town"), 10 },
		{ TEXT("@dreamcity/cities/Island"), 11 },
		{ TEXT("@dreamcity/cities/Medieval"), 99 },
		{ TEXT("@dreamcity/cities/Night"), 0 },
		{ TEXT("@dreamcity/cities/Wards"), 0 },
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityShortStepTest, "DreamCity.Lots.Quality.NoMoreShortStepsAreLeftBetweenLotsThanToday",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityShortStepTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityShortStepTests;
	for (const FCity& Each : Cities)
	{
		FDreamCityLayout Layout;
		if (FCString::Strcmp(Each.Name, TEXT("the test town")) == 0)
		{
			Layout = DreamCityTests::RunLayout(*this, DreamCityTests::MixedInput());
		}
		else
		{
			const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(DreamCity::Project::ResolveCity(Each.Name));
			if (!TestFalse(FString::Printf(TEXT("%s compiles"), Each.Name), City.HasErrors()))
			{
				continue;
			}
			Layout = DreamCity::Project::BuildCity(City).Layout;
		}
		const TArray<FString> Steps = ShortSteps(Layout);
		AddInfo(FString::Printf(TEXT("%s: %d lots, %d short steps (at most %d)"), Each.Name, Layout.Lots.Num(), Steps.Num(), Each.Ceiling));
		if (Steps.Num() < Each.Ceiling)
		{
			AddInfo(FString::Printf(TEXT("%s has fewer short steps than its ceiling: lower it to %d"), Each.Name, Steps.Num()));
		}
		TestTrue(FString::Printf(TEXT("%s has no more short steps between its lots than today, %d (%d): %s"), Each.Name, Each.Ceiling, Steps.Num(),
			Steps.Num() > Each.Ceiling ? *FString::Join(Steps, TEXT("; ")) : TEXT("so")), Steps.Num() <= Each.Ceiling);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
