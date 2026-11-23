// Copyright DreamMoon. All Rights Reserved.

// A building's windows as they are lit at night (Kits.md, Lit windows): each piece whose kit slot or rule is tagged window
// carries what its part of its building is for -- a shop's front low on a building that has shops, else what its lot is for --
// its building's random and its own -- a home's its household's -- from their identities alone; nothing else carries any. The bake keeps it beside each
// window's rise, and an instanced mesh is given it as custom data 5 to 7.

#include "Components/InstancedStaticMeshComponent.h"
#include "DreamCityBuildings.h"
#include "DreamCityData.h"
#include "DreamCityGrammarVM.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityWindowLightTests
{
	using namespace DreamCityTests::Grammar;

	/** Four storeys of 3 m bays, each a window and a wall panel; and a piece of the wall's kit slot its rule says is a window. */
	const TCHAR* const Source = TEXT(R"DCG(grammar Lit(Kit = "Lit")
{
    Lot    -> extrude(12m) comp(Faces) { Front: Facade }
    Facade -> Floors Sill
    Floors -> split(Y) "[Floor]*"
    Floor(Size = 3m) -> split(X) "[Bay]*"
    Bay(Size = 3m) -> Glass Wall
    Glass  -> mesh(Kit.Window, Fit = Stretch)
    Wall   -> mesh(Kit.Panel, Fit = Stretch)
    Sill   -> mesh(Kit.Panel, Fit = Center, Tags = "window")
}
)DCG");

	FDreamCityKit MakeKit()
	{
		FDreamCityKit Kit;
		Kit.Name = TEXT("Lit");
		Kit.AddSlot(TEXT("Window"), FVector(300, 300, 10)).Tags.Add(TEXT("window"));
		Kit.AddSlot(TEXT("Panel"), FVector(300, 300, 10));
		return Kit;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWindowLightTest, "DreamCity.Night.Windows.AWindowCarriesWhatItsBuildingIsForAndRandomsOfItsOwn",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityWindowLightTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityWindowLightTests;
	const FDreamCityKit Kit = MakeKit();
	FDreamCityGrammarIR Grammar;
	if (!CompileGrammar(*this, Source, TEXT("Lit"), Grammar, &Kit))
	{
		return false;
	}
	struct FCase
	{
		const TCHAR* Use;
		float Low;
		float High;
	};
	// A shop's two lower storeys are its front, the two over them homes; an office's and a home's all theirs; a lot for
	// anything else, or nothing, other.
	const FCase Cases[] = {
		{ TEXT("Shop"), DreamCity::Windows::Shop, DreamCity::Windows::Home },
		{ TEXT("Office"), DreamCity::Windows::Office, DreamCity::Windows::Office },
		{ TEXT("Home"), DreamCity::Windows::Home, DreamCity::Windows::Home },
		{ TEXT("Station"), DreamCity::Windows::Other, DreamCity::Windows::Other },
	};
	TSet<float> Buildings;
	for (const FCase& Case : Cases)
	{
		FDreamCityLot Lot = MakeRectLot(Case.Use, FVector2D::ZeroVector, 0.0, 1200.0, 1000.0, 1200.0);
		Lot.Use = Case.Use;
		const FDreamCityGrammarOutput Output = DreamCity::Grammar::Expand(Lot, Grammar, Kit);
		int32 Windows = 0;
		int32 Wrong = 0;
		int32 Unlit = 0;
		TSet<float> Randoms;
		TSet<float> Building;
		TMap<FIntVector, float> Households;
		int32 Homes = 0;
		int32 Shared = 0;
		for (const FDreamCityGrammarInstance& Instance : Output.Instances)
		{
			const bool bWindow = Instance.Slot == TEXT("Window") || Instance.Rule == TEXT("Sill");
			if (!bWindow)
			{
				Unlit += Instance.Light == FVector3f::ZeroVector ? 0 : 1;
				continue;
			}
			++Windows;
			const float Expected = Instance.Rise < DreamCity::Windows::ShopFront ? Case.Low : Case.High;
			Wrong += Instance.Light.X == Expected ? 0 : 1;
			Building.Add(Instance.Light.Y);
			// A home's of its household -- its floor, and which 8 m of the city's plan -- every other window's its own.
			if (Instance.Light.X == DreamCity::Windows::Home)
			{
				++Homes;
				const FVector At = Instance.Transform.GetLocation();
				const FIntVector Household(FMath::FloorToInt32(At.X / DreamCity::Windows::HouseholdWidth), FMath::FloorToInt32(At.Y / DreamCity::Windows::HouseholdWidth),
					FMath::FloorToInt32(Instance.Rise / DreamCity::Windows::HouseholdStorey));
				if (const float* Was = Households.Find(Household))
				{
					Shared += *Was == Instance.Light.Z ? 0 : 1;
				}
				Households.Add(Household, Instance.Light.Z);
			}
			else
			{
				Randoms.Add(Instance.Light.Z);
			}
			Wrong += Instance.Light.Y >= 0.0f && Instance.Light.Y < 1.0f && Instance.Light.Z >= 0.0f && Instance.Light.Z < 1.0f ? 0 : 1;
		}
		TestEqual(FString::Printf(TEXT("%s: four storeys of four windows, and the piece its rule says is one"), Case.Use), Windows, 17);
		TestEqual(FString::Printf(TEXT("%s: each for what its part of the building is"), Case.Use), Wrong, 0);
		TestEqual(FString::Printf(TEXT("%s: a wall is no window"), Case.Use), Unlit, 0);
		TestEqual(FString::Printf(TEXT("%s: one random for the building"), Case.Use), Building.Num(), 1);
		TestTrue(FString::Printf(TEXT("%s: one of its own for each window but a home's (%d of %d)"), Case.Use, Randoms.Num(), 17 - Homes), Randoms.Num() >= 16 - Homes);
		TestEqual(FString::Printf(TEXT("%s: a home's windows its household's (%d households of %d windows)"), Case.Use, Households.Num(), Homes), Shared, 0);
		TestTrue(FString::Printf(TEXT("%s: households many, not one"), Case.Use), Homes == 0 || (Households.Num() > 1 && Households.Num() < Homes));
		Buildings.Append(Building);

		// The same lot grown again lights the same windows, to the bit.
		const FDreamCityGrammarOutput Again = DreamCity::Grammar::Expand(Lot, Grammar, Kit);
		bool bSame = Again.Instances.Num() == Output.Instances.Num();
		for (int32 Index = 0; bSame && Index < Output.Instances.Num(); ++Index)
		{
			bSame = Again.Instances[Index].Light == Output.Instances[Index].Light;
		}
		TestTrue(FString::Printf(TEXT("%s: the same every time"), Case.Use), bSame);
	}
	TestEqual(TEXT("each building a random of its own"), Buildings.Num(), 4);

	// A lot that says it has shops, whatever its Use, has a shop's front low on it.
	FDreamCityLot Mixed = MakeRectLot(TEXT("Mixed"), FVector2D::ZeroVector, 0.0, 1200.0, 1000.0, 1200.0);
	Mixed.Use = TEXT("Office");
	Mixed.Values.Add(DreamCity::LotValues::Shops, 1.0);
	int32 Fronts = 0;
	for (const FDreamCityGrammarInstance& Instance : DreamCity::Grammar::Expand(Mixed, Grammar, Kit).Instances)
	{
		Fronts += Instance.Slot == TEXT("Window") && Instance.Light.X == DreamCity::Windows::Shop ? 1 : 0;
	}
	TestEqual(TEXT("an office with shops: its two lower storeys' windows a shop's front"), Fronts, 8);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWindowBakeTest, "DreamCity.Night.Windows.TheBakeKeepsEachWindowsLightAndRiseForItsMaterial",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityWindowBakeTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FFileTable Files;
	Files.Texts.Add(TEXT("Cities/Lit.dct"), TEXT(R"DCT(import "@dreamcity/grammars/Lit.dcg";

city Lit(Seed = 3)
{
    Boundary = rect(Size = (100m, 80m), Center = (0m, 0m));
    network {
        Main = line((-60m, 0m), (60m, 0m), Class = Road);
        class Road { Width = 10m; Sidewalk = 3m; }
    }
    district All {
        Fill    = none;
        Lots    = subdivide(Frontage = 14m .. 16m, MaxDepth = 20m);
        Grammar = Lit;
        Use     = Shop;
    }
}
)DCT"));
	Files.Texts.Add(TEXT("Lib/grammars/Lit.dcg"), FString(DreamCityWindowLightTests::Source).Replace(TEXT("Kit = \"Lit\""), TEXT("Kit = \"@dreamcity/kits/Lit\"")));
	Files.Texts.Add(TEXT("Lib/kits/Lit.dck"), TEXT(R"DCK(kit "@dreamcity/kits/Lit"
{
    Window { Size = (300cm, 300cm, 10cm); Tags = "window"; }
    Panel  { Size = (300cm, 300cm, 10cm); }
}
)DCK"));
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Lit.dct"), DreamCityTests::SmallSources(Files));
	if (!TestFalse(TEXT("the city compiles"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	int32 Windows = 0;
	int32 Fronts = 0;
	int32 Risen = 0;
	const FDreamCityInstanceGroup* Lit = nullptr;
	for (const FDreamCityInstanceGroup& Group : Data->Instances)
	{
		for (int32 Index = 0; Index < Group.Lights.Num(); ++Index)
		{
			if (Group.Lights[Index].X > 0.0f)
			{
				++Windows;
				Fronts += Group.Lights[Index].X == DreamCity::Windows::Shop ? 1 : 0;
				Risen += Group.Grimes.IsValidIndex(Index) && Group.Grimes[Index].Y > 1.0f ? 1 : 0;
				Lit = &Group;
			}
		}
	}
	TestTrue(FString::Printf(TEXT("the bake keeps each window's light (%d)"), Windows), Windows >= 40);
	TestTrue(FString::Printf(TEXT("the shops' fronts among them (%d)"), Fronts), Fronts > 0 && Fronts < Windows);
	TestTrue(FString::Printf(TEXT("and the rise of each above the ground floor, grime or none (%d)"), Risen), Risen > 0 && Risen < Windows);
	if (!TestNotNull(TEXT("a group of windows"), Lit))
	{
		return false;
	}
	// An instanced mesh given a group's pieces carries eight floats of custom data, the window's light last.
	UInstancedStaticMeshComponent* Component = NewObject<UInstancedStaticMeshComponent>(GetTransientPackage());
	Component->AddInstances(Lit->Transforms, false);
	DreamCity::ApplyCustomData(*Component, 0, Lit->Tints, Lit->Grimes, Lit->Lights);
	TestEqual(TEXT("eight floats of custom data"), Component->NumCustomDataFloats, 8);
	int32 Carried = 0;
	for (int32 Index = 0; Index < Lit->Lights.Num(); ++Index)
	{
		const int32 At = Index * 8;
		Carried += Component->PerInstanceSMCustomData.IsValidIndex(At + 7) && Component->PerInstanceSMCustomData[At + 5] == Lit->Lights[Index].X
			&& Component->PerInstanceSMCustomData[At + 6] == Lit->Lights[Index].Y && Component->PerInstanceSMCustomData[At + 7] == Lit->Lights[Index].Z ? 1 : 0;
	}
	TestEqual(TEXT("each piece's light as custom data 5 to 7"), Carried, Lit->Lights.Num());
	return true;
}

#endif
