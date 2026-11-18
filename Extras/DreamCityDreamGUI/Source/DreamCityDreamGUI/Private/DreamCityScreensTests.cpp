// Copyright DreamMoon. All Rights Reserved.

// The screens that show a page, and how much of it: those turned to the view and before it first, nearest first; each gone by
// the reach, or by the nearest screen left out; and where each page lies over its screen.

#include "Core/DreamTextUserWidget.h"
#include "Core/DreamUserWidget.h"
#include "DreamCityData.h"
#include "DreamCityScreens.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityScreensTests
{
	/** Screens along a street every 5 m, from 5 m on, each facing back down it to the view at 0, or the other way where Away. */
	void Street(const int32 Count, const TArray<int32>& Away, TArray<FVector>& Faces, TArray<FVector>& Outs)
	{
		for (int32 Index = 0; Index < Count; ++Index)
		{
			Faces.Add(FVector(500.0 * (Index + 1), 300.0, 125.0));
			Outs.Add(Away.Contains(Index) ? FVector(1.0, 0.0, 0.0) : FVector(-1.0, 0.0, 0.0));
		}
	}

	TArray<int32> ScreensOf(const TArray<DreamCity::Screens::FShown>& Shown)
	{
		TArray<int32> Out;
		for (const DreamCity::Screens::FShown& Each : Shown)
		{
			Out.Add(Each.Screen);
		}
		return Out;
	}
}

using namespace DreamCityScreensTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityScreensChooseTest, "DreamCity.Screens.TheScreensTurnedToTheViewShowFirstNearestFirst",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityScreensChooseTest::RunTest(const FString& Parameters)
{
	using DreamCity::Screens::Choose;
	TArray<FVector> Faces;
	TArray<FVector> Outs;
	Street(8, { 1, 2 }, Faces, Outs);
	const FVector View(0.0, 0.0, 170.0);
	const FVector Along(1.0, 0.0, 0.0);
	TestTrue(TEXT("those turned to the view first, nearest first"), ScreensOf(Choose(Faces, Outs, View, Along, 3, 10000.0, 6000.0)) == TArray<int32>({ 0, 3, 4 }));
	TestTrue(TEXT("those turned away only while there are pages to spare"), ScreensOf(Choose(Faces, Outs, View, Along, 8, 10000.0, 6000.0)) == TArray<int32>({ 0, 3, 4, 5, 6, 7, 1, 2 }));
	TestTrue(TEXT("none farther than the reach"), ScreensOf(Choose(Faces, Outs, View, Along, 8, 2200.0, 1500.0)) == TArray<int32>({ 0, 3, 1, 2 }));
	TestTrue(TEXT("looking back up the street, all behind the view"), ScreensOf(Choose(Faces, Outs, View, -Along, 2, 10000.0, 6000.0)) == TArray<int32>({ 0, 1 }));
	TestEqual(TEXT("none asked, none"), Choose(Faces, Outs, View, Along, 0, 10000.0, 6000.0).Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityScreensFadeTest, "DreamCity.Screens.APageIsGoneByTheEdgeOfWhatIsShown",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityScreensFadeTest::RunTest(const FString& Parameters)
{
	using DreamCity::Screens::Choose;
	TArray<FVector> Faces;
	TArray<FVector> Outs;
	Street(8, {}, Faces, Outs);
	const FVector View(0.0, 0.0, 125.0);
	const auto Opacity = [](const TArray<DreamCity::Screens::FShown>& Shown, const int32 Screen)
	{
		const DreamCity::Screens::FShown* Found = Shown.FindByPredicate([Screen](const DreamCity::Screens::FShown& Each) { return Each.Screen == Screen; });
		return Found ? Found->Opacity : -1.0f;
	};
	// All shown that can be: whole up to FadeFrom, gone by the reach.
	const TArray<DreamCity::Screens::FShown> All = Choose(Faces, Outs, View, FVector::ZeroVector, 8, 4000.0, 2500.0);
	TestEqual(TEXT("whole within FadeFrom"), Opacity(All, 3), 1.0f, 1e-3f);
	const double Far = FVector::Dist(View, Faces[6]);
	TestEqual(FString::Printf(TEXT("fading past it (%.0f cm off)"), Far), Opacity(All, 6), static_cast<float>((4000.0 - Far) / 1500.0), 1e-3f);
	TestEqual(TEXT("none beyond the reach"), Opacity(All, 7), -1.0f);
	// Fewer shown than are turned to the view: each gone by the nearest left out, so that leaving it out is not seen.
	const TArray<DreamCity::Screens::FShown> Four = Choose(Faces, Outs, View, FVector::ZeroVector, 4, 4000.0, 2500.0);
	const double Edge = FVector::Dist(View, Faces[4]);
	TestEqual(TEXT("the nearest whole"), Opacity(Four, 0), 1.0f, 1e-3f);
	TestEqual(TEXT("the last shown faded as far as it is towards the first left out"), Opacity(Four, 3),
		static_cast<float>((Edge - FVector::Dist(View, Faces[3])) / (Edge * 1500.0 / 4000.0)), 1e-3f);
	// As the screens left out and shown come level, the last shown is gone.
	TArray<FVector> Level = Faces;
	Level[4] = Level[3] + FVector(0.0, 1.0, 0.0);
	TestTrue(TEXT("level with the first left out, the last shown is all but gone"), Opacity(Choose(Level, Outs, View, FVector::ZeroVector, 4, 4000.0, 2500.0), 3) < 0.01f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityScreensPlacementTest, "DreamCity.Screens.APageLiesJustBeforeItsScreenFacingOut",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityScreensPlacementTest::RunTest(const FString& Parameters)
{
	const FVector Face(1000.0, 200.0, 125.0);
	const FTransform Placed = DreamCity::Screens::Placement(Face, FVector(0.0, 1.0, 0.0), 0.25);
	TestTrue(TEXT("a centimetre before the face"), Placed.GetLocation().Equals(Face + FVector(0.0, 1.0, 0.0), 1e-6));
	// A DreamGUI panel's face looks along its -X; its right along +Y, up along +Z, as one standing before it sees it.
	TestTrue(TEXT("its face turned out"), (-Placed.GetRotation().GetForwardVector()).Equals(FVector(0.0, 1.0, 0.0), 1e-6));
	TestTrue(TEXT("upright"), Placed.GetRotation().GetUpVector().Equals(FVector(0.0, 0.0, 1.0), 1e-6));
	TestTrue(TEXT("its right the right of one standing before it"), Placed.GetRotation().GetRightVector().Equals(FVector(1.0, 0.0, 0.0), 1e-6));
	TestTrue(TEXT("a unit of it a quarter of a centimetre"), Placed.GetScale3D().Equals(FVector(0.25), 1e-9));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityScreensBrandTest, "DreamCity.Screens.AnAdsScreenShowsItsBrandsPageOrNoneAndAnyOtherOneOfTheWidgets",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityScreensBrandTest::RunTest(const FString& Parameters)
{
	using DreamCity::Screens::PageFor;
	// Two brands, one table of three ads: Lumen's, Hana's, and one of a brand the city has not.
	FDreamCityExpansion Expansion;
	Expansion.Brands.AddDefaulted_GetRef().Name = TEXT("Lumen");
	Expansion.Brands.AddDefaulted_GetRef().Name = TEXT("Hana");
	FDreamCityAdverts& Table = Expansion.Adverts.AddDefaulted_GetRef();
	Table.Ads.AddDefaulted_GetRef().Brand = TEXT("Lumen");
	Table.Ads.AddDefaulted_GetRef().Brand = TEXT("Hana");
	Table.Ads.AddDefaulted_GetRef().Brand = TEXT("Nobody");
	const TSubclassOf<UDreamUserWidget> Plain = UDreamUserWidget::StaticClass();
	const TSubclassOf<UDreamUserWidget> LumenPage = UDreamTextUserWidget::StaticClass();
	const TArray<TSubclassOf<UDreamUserWidget>> Widgets = { Plain };
	const TMap<FName, TSubclassOf<UDreamUserWidget>> BrandWidgets = { { TEXT("Lumen"), LumenPage } };
	const auto Screen = [](const int32 Ad, const uint64 Id)
	{
		FDreamCityPoint Point;
		Point.Id = FDreamCityId(EDreamCityIdKind::Instance, Id);
		Point.Tags = { DreamCity::PointTags::Screen };
		Point.Size = FVector2D(116.0, 198.0);
		Point.AdTable = Ad == INDEX_NONE ? INDEX_NONE : 0;
		Point.Ad = Ad;
		return Point;
	};
	TestTrue(TEXT("an ad's screen of a brand with a page, its brand's page"), PageFor(Screen(0, 7), Expansion, Widgets, BrandWidgets) == LumenPage);
	TestTrue(TEXT("one of a brand with none, none: the bake's picture alone"), PageFor(Screen(1, 7), Expansion, Widgets, BrandWidgets) == nullptr);
	TestTrue(TEXT("one of a brand the city has not, none"), PageFor(Screen(2, 7), Expansion, Widgets, BrandWidgets) == nullptr);
	TestTrue(TEXT("no other screen's page over a picture, whatever Widgets there are"), PageFor(Screen(1, 7), Expansion, { LumenPage, Plain }, {}) == nullptr);
	TestTrue(TEXT("a screen that is no ad's face, one of the widgets"), PageFor(Screen(INDEX_NONE, 7), Expansion, Widgets, BrandWidgets) == Plain);
	// By its identity, as ever: the same screen the same page; the screens between them showing each.
	const TArray<TSubclassOf<UDreamUserWidget>> Two = { Plain, LumenPage };
	TSet<UClass*> Seen;
	for (uint64 Id = 1; Id <= 16; ++Id)
	{
		Seen.Add(PageFor(Screen(INDEX_NONE, Id), Expansion, Two, {}));
		TestTrue(TEXT("the same screen, the same page"), PageFor(Screen(INDEX_NONE, Id), Expansion, Two, {}) == PageFor(Screen(INDEX_NONE, Id), Expansion, Two, BrandWidgets));
	}
	TestEqual(TEXT("both of two widgets shown among sixteen screens"), Seen.Num(), 2);
	TestTrue(TEXT("no widgets, nothing for a screen that is no ad's face"), PageFor(Screen(INDEX_NONE, 7), Expansion, {}, BrandWidgets) == nullptr);
	return true;
}

#endif
