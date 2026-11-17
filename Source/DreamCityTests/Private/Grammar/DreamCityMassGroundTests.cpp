// Copyright DreamMoon. All Rights Reserved.

// The ground a building stands on (Grammar.md): the bottoms of the masses it is built of that stand upright on its lot's
// ground -- its body set back on its lot -- and not a cornice over its roof, nor a mass lifted off the ground.

#include "DreamCityGrammarOutput.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityFootprintTests
{
	double AreaOf(const TArray<FVector2D>& Ring)
	{
		double Twice = 0.0;
		for (int32 Index = 0; Index < Ring.Num(); ++Index)
		{
			Twice += FVector2D::CrossProduct(Ring[Index], Ring[(Index + 1) % Ring.Num()]);
		}
		return Twice * 0.5;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFootprintTest, "DreamCity.Grammar.Footprints.ABuildingStandsOnTheBottomsOfItsMassesOnTheGround",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FDreamCityFootprintTest::RunTest(const FString& Parameters)
{
	using DreamCityFootprintTests::AreaOf;
	DreamCityTests::FFileTable Table = DreamCityTests::SmallFiles();
	Table.Texts[TEXT("Lib/grammars/Box.dcg")] = TEXT(R"DCG(grammar Box(Kit = "@dreamcity/kits/Box")
{
    Lot      -> Body Cornice Lifted Awning
    Body     -> setback(Street = 2m, Sides = 1m, Rear = 3m) extrude(lot.height) Mass
    Mass     -> comp(Faces) { Front: Wall  Side: Wall  Back: Wall  Top: Roof }
    Wall     -> mesh(Kit.Panel, Fit = Stretch)
    Roof     -> poly(Material = "/Game/M_Roof")
    Cornice  -> setback(Street = -50cm, Sides = -50cm, Rear = -50cm) extrude(40cm) translate(0, 0, lot.height) Ledge
    Ledge    -> comp(Faces) { Front: Wall  Side: Wall  Back: Wall  Top: Roof }
    Lifted   -> extrude(3m) translate(0, 0, 4m) Floating
    Floating -> mesh(Kit.Panel)
    Awning   -> nil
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
		TestEqual(TEXT("one mass stands on the ground: the body, not the cornice nor what floats"), Building.Footprints.Num(), 1);
		if (Building.Footprints.Num() == 1)
		{
			const double Ground = AreaOf(Building.Footprints[0].Points);
			const double Lot = AreaOf(Built.Layout.Lots[Index].Polygon);
			TestTrue(FString::Printf(TEXT("the body's ground is the lot less its setbacks (%.0f of %.0f cm2)"), Ground, Lot), Ground > 0.0 && Ground < Lot);
		}
	}
	TestTrue(TEXT("buildings looked at"), Looked >= 10);
	return true;
}

#endif
