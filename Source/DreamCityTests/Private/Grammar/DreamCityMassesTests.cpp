// Copyright DreamMoon. All Rights Reserved.

// The masses a building is built of, as a city's far view draws them (FDreamCityGrammarOutput::Masses): a podium and the
// tower set back on it split from one, each where it stands and as high; a pitched roof over the tower; a mass lifted off
// the ground; no cornice's gear; none of the building's faces' own; and one two rules comp, once.

#include "DreamCityGrammarOutput.h"
#include "DreamCityLayout.h"
#include "DreamCityPolygon.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityMassesTests
{
	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityMassesTest, "DreamCity.Grammar.Masses.EachMassABuildingIsBuiltOfWhereItStandsAndHowHigh",
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

	bool FDreamCityMassesTest::RunTest(const FString& Parameters)
	{
		DreamCityTests::FFileTable Table = DreamCityTests::SmallFiles();
		Table.Texts[TEXT("Lib/grammars/Box.dcg")] = TEXT(R"DCG(grammar Box(Kit = "@dreamcity/kits/Box")
{
    Lot      -> Body Lifted
    Body     -> setback(Street = 2m, Sides = 1m, Rear = 3m) extrude(30m) Split
    Split    -> split(Z) "[Podium][Tower]"
    Podium(Size = 8m) -> comp(Faces) { Front: Wall  Side: Wall  Back: Wall  Top: Flat }
    Tower(Size = 1cm, Scalable) -> offset(-2m) TowerMass
    TowerMass -> comp(Faces) { Front: Balcony  Side: Wall  Back: Wall  Top: RoofBase }
    Balcony  -> extrude(1m) BalconyMass
    BalconyMass -> comp(Faces) { Front: Wall  Side: Wall }
    RoofBase -> roof(Type = Gable, Pitch = 30deg) Roof
    Roof     -> comp(Faces) { Top: Tiles }
    Tiles    -> poly(Material = "/Game/M_Roof")
    Wall     -> mesh(Kit.Panel, Fit = Stretch)
    Flat     -> poly(Material = "/Game/M_Roof")
    Lifted   -> extrude(3m) translate(0, 0, 4m) Floating
    Floating -> mesh(Kit.Panel)
}
)DCG");
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(Table));
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
		int32 Looked = 0;
		int32 Towers = 0;
		for (int32 Index = 0; Index < Built.Layout.Lots.Num() && Index < Built.Buildings.Num(); ++Index)
		{
			const FDreamCityGrammarOutput& Building = Built.Buildings[Index];
			if (Building.Instances.IsEmpty())
			{
				continue;
			}
			++Looked;
			const double Ground = Built.Layout.Lots[Index].BaseZ;
			// The podium, the tower on it where the podium holds one, and what floats: none of the balconies off the tower's faces.
			const TArray<FDreamCityGrammarMass>& Masses = Building.Masses;
			if (!TestTrue(TEXT("the podium and what floats, and the tower where it stands"), Masses.Num() == 2 || Masses.Num() == 3))
			{
				continue;
			}
			const FDreamCityGrammarMass& Podium = Masses[0];
			const FDreamCityGrammarMass& Floating = Masses.Last();
			TestTrue(TEXT("the podium on the ground, 8 m high"), FMath::IsNearlyEqual(Podium.Base, Ground, 1.0) && FMath::IsNearlyEqual(Podium.Height, 800.0, 1.0));
			TestEqual(TEXT("the podium flat-topped"), Podium.Roof, EDreamCityGrammarRoof::Flat);
			TestTrue(TEXT("what floats, off the ground"), FMath::IsNearlyEqual(Floating.Base, Ground + 400.0, 1.0) && FMath::IsNearlyEqual(Floating.Height, 300.0, 1.0));
			TestTrue(TEXT("its bottom counter-clockwise, in the world"), DreamCity::Polygon::SignedArea(Podium.Points) > 0.0
				&& DreamCity::Polygon::Contains(Built.Layout.Lots[Index].Polygon, DreamCity::Polygon::Centroid(Podium.Points)));
			if (Masses.Num() == 3)
			{
				++Towers;
				const FDreamCityGrammarMass& Tower = Masses[1];
				TestTrue(TEXT("the tower on the podium, as high as the rest"), FMath::IsNearlyEqual(Tower.Base, Ground + 800.0, 1.0) && FMath::IsNearlyEqual(Tower.Height, 2200.0, 1.0));
				const double PodiumArea = FMath::Abs(DreamCity::Polygon::SignedArea(Podium.Points));
				const double TowerArea = FMath::Abs(DreamCity::Polygon::SignedArea(Tower.Points));
				TestTrue(FString::Printf(TEXT("the tower set back on it (%.0f of %.0f cm2)"), TowerArea, PodiumArea), TowerArea > 0.0 && TowerArea < PodiumArea);
				TestTrue(TEXT("the tower under a pitched roof"), Tower.Roof == EDreamCityGrammarRoof::Pitched && Tower.RoofHeight > 1.0);
			}
		}
		TestTrue(TEXT("towers looked at"), Towers >= 5);
		TestTrue(TEXT("buildings looked at"), Looked >= 10);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityMassesOnceTest, "DreamCity.Grammar.Masses.TwoRulesThatEachCompOneMassNoteItOnce",
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

	/** One mass two rules comp -- its signs laid on its faces, then its storeys -- as a shop's grammar writes it: the far view
	 *  draws it once, and the roof the second lays tops it. */
	bool FDreamCityMassesOnceTest::RunTest(const FString& Parameters)
	{
		DreamCityTests::FFileTable Table = DreamCityTests::SmallFiles();
		Table.Texts[TEXT("Lib/grammars/Box.dcg")] = TEXT(R"DCG(grammar Box(Kit = "@dreamcity/kits/Box")
{
    Lot      -> setback(Street = 2m, Sides = 1m, Rear = 3m) extrude(12m) Signs Mass
    Signs    -> comp(Faces) { Front: Sign }
    Sign     -> mesh(Kit.Panel)
    Mass     -> comp(Faces) { Front: Wall  Side: Wall  Back: Wall  Top: RoofBase }
    RoofBase -> roof(Type = Gable, Pitch = 30deg) Roof
    Roof     -> comp(Faces) { Top: Tiles }
    Tiles    -> poly(Material = "/Game/M_Roof")
    Wall     -> mesh(Kit.Panel, Fit = Stretch)
}
)DCG");
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(Table));
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
		int32 Looked = 0;
		for (int32 Index = 0; Index < Built.Layout.Lots.Num() && Index < Built.Buildings.Num(); ++Index)
		{
			const FDreamCityGrammarOutput& Building = Built.Buildings[Index];
			if (Building.Instances.IsEmpty())
			{
				continue;
			}
			++Looked;
			if (!TestEqual(TEXT("the box noted once"), Building.Masses.Num(), 1))
			{
				continue;
			}
			const FDreamCityGrammarMass& Mass = Building.Masses[0];
			TestTrue(TEXT("on the ground, 12 m high"), FMath::IsNearlyEqual(Mass.Base, Built.Layout.Lots[Index].BaseZ, 1.0) && FMath::IsNearlyEqual(Mass.Height, 1200.0, 1.0));
			TestTrue(TEXT("under the roof the second rule laid"), Mass.Roof == EDreamCityGrammarRoof::Pitched && Mass.RoofHeight > 1.0);
		}
		TestTrue(TEXT("buildings looked at"), Looked >= 10);
		return true;
	}
}

#endif
