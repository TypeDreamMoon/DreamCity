// Copyright DreamMoon. All Rights Reserved.

// No more scraps of land left between a block's lots that no lot holds than today, in the library's cities: what a host's
// own cities are differs from host to host. The open ground a block keeps lies along a street or open ground (a corner at a
// junction, a yard, a square), or is a courtyard lots stand round, as big as a lot at least. A scrap with a lot across every
// edge, the street reached at a point at most, smaller than a lot could be or too narrow to stand in, is land cutting the
// block lost: two neighbours each build a wall of their own beside it instead of the one they share. Some are left today --
// a tip trimmed across between lots, a scrap no lot could take and keep its shape, a hairline of the arithmetic -- and each
// city may have no more of them than it has now: one more is a new gap, named where it lies.

#include "DreamCityFootprint.h"
#include "DreamCityLayout.h"
#include "DreamCityLots.h"
#include "DreamCityProject.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityOpenLandBetweenLotsTests
{
	/** Enclosed open ground smaller than this is no courtyard: none is cut smaller than the least a lot may be, cm2. */
	constexpr double LeastCourtyard = 20.0e4;

	/** Enclosed open ground narrower than this somewhere is no courtyard either, cm. */
	constexpr double NarrowestCourtyard = 200.0;

	struct FCity
	{
		const TCHAR* Name;

		/** How many scraps it leaves between its lots today, at most. */
		int32 Ceiling;
	};

	/** The library's cities. Lower a ceiling when a city leaves fewer. */
	const FCity Cities[] = {
		{ TEXT("@dreamcity/cities/Island"), 7 },
		{ TEXT("@dreamcity/cities/Medieval"), 25 },
		{ TEXT("@dreamcity/cities/Night"), 0 },
		{ TEXT("@dreamcity/cities/Wards"), 0 },
	};

	/** Each scrap of land a layout leaves between its lots: where it lies, how big and how wide. */
	TArray<FString> ScrapsOf(const FDreamCityLayout& Layout)
	{
		TArray<FString> Scraps;
		for (const FDreamCityOpenLand& Open : Layout.OpenLand)
		{
			const bool bAmongLots = !Open.Edges.IsEmpty() && !Open.Edges.ContainsByPredicate([](const FDreamCityLotEdge& Edge)
			{
				return Edge.Category == EDreamCityEdgeCategory::Front || !Edge.Neighbor.IsValid();
			});
			if (!bAmongLots)
			{
				continue;
			}
			double Twice = 0;
			FVector2D Middle = FVector2D::ZeroVector;
			for (int32 Index = 0; Index < Open.Ring.Num(); ++Index)
			{
				Twice += FVector2D::CrossProduct(Open.Ring[Index], Open.Ring[(Index + 1) % Open.Ring.Num()]);
				Middle += Open.Ring[Index] / Open.Ring.Num();
			}
			const double Area = FMath::Abs(Twice) * 0.5;
			const double Width = DreamCity::FootprintWidth(Open.Ring);
			if (Area < LeastCourtyard || Width < NarrowestCourtyard)
			{
				Scraps.Add(FString::Printf(TEXT("%.2f m2, %.0f cm across, about (%.0f, %.0f)"), Area / 1.0e4, Width, Middle.X, Middle.Y));
			}
		}
		return Scraps;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityOpenLandBetweenLotsTest, "DreamCity.Lots.Quality.NoMoreScrapsOfLandAreLeftBetweenLotsThanToday",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityOpenLandBetweenLotsTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityOpenLandBetweenLotsTests;
	for (const FCity& Each : Cities)
	{
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(DreamCity::Project::ResolveCity(Each.Name));
		if (!TestFalse(FString::Printf(TEXT("%s compiles"), Each.Name), City.HasErrors()))
		{
			continue;
		}
		const FDreamCityBuiltCity Town = DreamCity::Project::BuildCity(City);
		const TArray<FString> Scraps = ScrapsOf(Town.Layout);
		AddInfo(FString::Printf(TEXT("%s: %d lots, %d pieces of open ground, %d scraps between lots (at most %d)"), Each.Name, Town.Layout.Lots.Num(),
			Town.Layout.OpenLand.Num(), Scraps.Num(), Each.Ceiling));
		if (Scraps.Num() < Each.Ceiling)
		{
			AddInfo(FString::Printf(TEXT("%s leaves fewer scraps than its ceiling: lower it to %d"), Each.Name, Scraps.Num()));
		}
		TestTrue(FString::Printf(TEXT("%s leaves no more scraps of land between its lots than today, %d (%d): %s"), Each.Name, Each.Ceiling, Scraps.Num(),
			Scraps.Num() > Each.Ceiling ? *FString::Join(Scraps, TEXT("; ")) : TEXT("so")), Scraps.Num() <= Each.Ceiling);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
