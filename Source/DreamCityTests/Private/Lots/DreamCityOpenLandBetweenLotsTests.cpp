// Copyright DreamMoon. All Rights Reserved.

// No more scraps of land left between a block's lots that no lot holds than today, in the library's cities: what a host's
// own cities are differs from host to host. The open ground a block keeps lies along a street or open ground (a corner at a
// junction, a yard, a square), or is a courtyard lots stand round, as big as a lot at least. A scrap with a lot across every
// edge, the street reached at a point at most, smaller than a lot could be or too narrow to stand in, is land cutting the
// block lost: two neighbours each build a wall of their own beside it instead of the one they share. Some are left today --
// a tip trimmed across between lots, a scrap no lot could take and keep its shape, a hairline of the arithmetic -- and each
// city may have no more of them than it has now: one more is a new gap, named where it lies. Those left are marked gaps, and
// so are the gaps between houses that open onto their street: the lots beside each say so on their edges along it.

#include "DreamCityData.h"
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

		/** How many of them are hairlines, at most. */
		int32 Hairlines;
	};

	/** The library's cities. Lower a ceiling when a city leaves fewer. Of the medieval town's hairlines one is what is left of a
	 *  tip cut across between two lots once the lots are cut, and one no lot beside it takes without a worse shape. */
	const FCity Cities[] = {
		{ TEXT("@dreamcity/cities/Island"), 7, 0 },
		{ TEXT("@dreamcity/cities/Medieval"), 13, 2 },
		{ TEXT("@dreamcity/cities/Night"), 0, 0 },
		{ TEXT("@dreamcity/cities/Wards"), 0, 0 },
	};

	/** A scrap smaller than this is a hairline: what the cutting's arithmetic left, never land a lot was cut round, cm2. */
	constexpr double Hairline = 0.25e4;

	/** Each scrap of land a layout leaves between its lots, or only its hairlines: where it lies, how big and how wide. */
	TArray<FString> ScrapsOf(const FDreamCityLayout& Layout, const bool bOnlyHairlines = false)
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
			if ((Area < LeastCourtyard || Width < NarrowestCourtyard) && (!bOnlyHairlines || Area < Hairline))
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityHairlinesBetweenLotsTest, "DreamCity.Lots.Quality.AHairlineOfLandBetweenLotsGoesToALotBesideIt",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityHairlinesBetweenLotsTest::RunTest(const FString& Parameters)
{
	// A scrap smaller than a quarter of a square metre with lots all round it is what the mesh of a block's lots pinched off a
	// lot's ring where two of its corners came within a centimetre of each other: no land anyone cut, so not left open but
	// given to the lot it shares the most boundary with.
	using namespace DreamCityOpenLandBetweenLotsTests;
	for (const FCity& Each : Cities)
	{
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(DreamCity::Project::ResolveCity(Each.Name));
		if (!TestFalse(FString::Printf(TEXT("%s compiles"), Each.Name), City.HasErrors()))
		{
			continue;
		}
		const TArray<FString> Hairlines = ScrapsOf(DreamCity::Project::BuildCity(City).Layout, /*bOnlyHairlines=*/true);
		TestTrue(FString::Printf(TEXT("%s leaves no more than %d hairlines between its lots (%d): %s"), Each.Name, Each.Hairlines, Hairlines.Num(),
			Hairlines.IsEmpty() ? TEXT("none") : *FString::Join(Hairlines, TEXT("; "))), Hairlines.Num() <= Each.Hairlines);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityGapsMarkedTest, "DreamCity.Lots.AGapLeftBetweenLotsIsMarkedOnTheLandAndOnTheLotsBesideIt",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityGapsMarkedTest::RunTest(const FString& Parameters)
{
	// The medieval town leaves scraps among its lots, and gaps between its houses that open onto a street: each is marked a gap
	// (EDreamCityOpenLandWhy::Gap), and each edge of a lot along one is tagged so (DreamCity::LotEdgeTags::Gap). Land the lots
	// leave otherwise is not, nor any other edge.
	using namespace DreamCityOpenLandBetweenLotsTests;
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(DreamCity::Project::ResolveCity(TEXT("@dreamcity/cities/Medieval")));
	if (!TestFalse(TEXT("the medieval town compiles"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityLayout Layout = DreamCity::Project::BuildCity(City).Layout;
	TMap<FDreamCityId, const FDreamCityLot*> LotsById;
	int32 TaggedEdges = 0;
	for (const FDreamCityLot& Lot : Layout.Lots)
	{
		LotsById.Add(Lot.Id, &Lot);
		for (const FDreamCityLotEdge& Edge : Lot.Edges)
		{
			TaggedEdges += Edge.Tags.Contains(DreamCity::LotEdgeTags::Gap) ? 1 : 0;
		}
	}
	int32 Scraps = 0;
	int32 Marked = 0;
	int32 OpenAtAnEnd = 0;
	int32 Wrong = 0;
	int32 Edges = 0;
	int32 Tagged = 0;
	TArray<FString> Said;
	for (const FDreamCityOpenLand& Open : Layout.OpenLand)
	{
		const int32 Count = Open.Ring.Num();
		const bool bAmongLots = !Open.Edges.IsEmpty() && !Open.Edges.ContainsByPredicate([](const FDreamCityLotEdge& Edge)
		{
			return Edge.Category == EDreamCityEdgeCategory::Front || !Edge.Neighbor.IsValid();
		});
		double Twice = 0;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			Twice += FVector2D::CrossProduct(Open.Ring[Index], Open.Ring[(Index + 1) % Count]);
		}
		const double Area = FMath::Abs(Twice) * 0.5;
		const double Width = DreamCity::FootprintWidth(Open.Ring);
		const bool bGap = Open.Why == EDreamCityOpenLandWhy::Gap;
		if (bAmongLots && (Area < LeastCourtyard || Width < NarrowestCourtyard))
		{
			++Scraps;
			Marked += bGap ? 1 : 0;
		}
		else if (bGap)
		{
			// Open at an end, and narrower than a person stands in.
			++OpenAtAnEnd;
			if (bAmongLots || Width >= NarrowestCourtyard)
			{
				++Wrong;
				Said.Add(FString::Printf(TEXT("%.2f m2, %.0f cm across"), Area / 1.0e4, Width));
			}
		}
		if (!bGap)
		{
			continue;
		}
		// Each edge along a lot: the lot's edge the other way along it is tagged.
		for (int32 Index = 0; Index < Count && Index < Open.Edges.Num(); ++Index)
		{
			const FDreamCityLot* const* Lot = Open.Edges[Index].Category == EDreamCityEdgeCategory::Front ? nullptr : LotsById.Find(Open.Edges[Index].Neighbor);
			if (!Lot)
			{
				continue;
			}
			++Edges;
			const FVector2D& A = Open.Ring[Index];
			const FVector2D& B = Open.Ring[(Index + 1) % Count];
			const TArray<FVector2D>& Polygon = (*Lot)->Polygon;
			for (int32 Edge = 0; Edge < Polygon.Num() && Edge < (*Lot)->Edges.Num(); ++Edge)
			{
				if (Polygon[Edge].Equals(B, 1.0) && Polygon[(Edge + 1) % Polygon.Num()].Equals(A, 1.0))
				{
					Tagged += (*Lot)->Edges[Edge].Tags.Contains(DreamCity::LotEdgeTags::Gap) ? 1 : 0;
					break;
				}
			}
		}
	}
	AddInfo(FString::Printf(TEXT("%d scraps among lots, %d gaps open at an end, %d lots' edges along them"), Scraps, OpenAtAnEnd, Edges));
	TestTrue(FString::Printf(TEXT("every scrap among the lots marked a gap (%d of %d)"), Marked, Scraps), Scraps > 0 && Marked == Scraps);
	TestTrue(FString::Printf(TEXT("gaps between houses open onto a street marked too (%d), none wider than 2 m (%s)"), OpenAtAnEnd, Said.IsEmpty() ? TEXT("so") : *FString::Join(Said, TEXT("; "))),
		OpenAtAnEnd > 0 && Wrong == 0);
	TestTrue(FString::Printf(TEXT("every lot's edge along a gap tagged so (%d of %d), and no other (%d tagged)"), Tagged, Edges, TaggedEdges), Edges > 0 && Tagged == Edges && TaggedEdges == Edges);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLotsMadeBeforeTest, "DreamCity.Lots.ACityMadeBeforeItsLotsWereCutAsNowSaysItLacksThem",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityLotsMadeBeforeTest::RunTest(const FString& Parameters)
{
	// Its lots cut otherwise before data version 50 (TownLots): a city with lots made before says it lacks them, so the editor
	// says to bake it again; one made at 50, or with no lots, does not.
	const TCHAR* const Lacking = TEXT("its lots as they are cut now, and the gaps between them marked and walled");
	UDreamCityData* City = NewObject<UDreamCityData>();
	TestFalse(TEXT("a city of no lots lacks nothing of them"), City->LackingSince(49).Contains(Lacking));
	City->Lots.AddDefaulted();
	TestTrue(TEXT("one with lots made at 49 lacks them"), City->LackingSince(49).Contains(Lacking));
	TestFalse(TEXT("made at 50, it does not"), City->LackingSince(50).Contains(Lacking));
	TestTrue(TEXT("this build makes 50 or later"), UDreamCityData::LatestVersion() >= 50);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
