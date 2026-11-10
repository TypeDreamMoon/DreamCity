// Copyright DreamMoon. All Rights Reserved.

// A kit slot that names no mesh is a box by design, drawn in the material its slot gives it; a box standing in for a mesh that
// is not there is drawn as it is, in the box's own.

#include "DreamCityData.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBoxPieceMaterialTest, "DreamCity.Grammar.Box.ASlotWithNoMeshIsABoxInItsMaterial",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBoxPieceMaterialTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	Files.Texts[TEXT("Lib/grammars/Box.dcg")] = TEXT(R"DCG(grammar Box(Kit = "@dreamcity/kits/Box")
{
    Lot  -> extrude(lot.height) Mass
    Mass -> comp(Faces) { Front: Front  Side: Gone  Back: Gone  Top: Roof }
    Front -> mesh(Kit.Panel, Fit = Stretch)
    Gone  -> mesh(Kit.Missing, Fit = Stretch)
    Roof -> poly(Material = "/Game/M_Roof")
}
)DCG");
	Files.Texts[TEXT("Lib/kits/Box.dck")] = TEXT(R"DCK(kit "@dreamcity/kits/Box"
{
    palette Paint = { "/Game/Box/MI_Red" };

    Panel   { Size = (3m, 3m, 20cm); Material = Paint; }
    Missing { Mesh = "/Game/Box/SM_NotThere"; Size = (3m, 3m, 20cm); Material = "/Game/Box/MI_Blue"; }
}
)DCK");
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(Files));
	if (!TestFalse(TEXT("compiles"), City.HasErrors()))
	{
		return false;
	}
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>());
	DreamCity::Project::Bake(City, DreamCity::Project::BuildCity(City), *Data, [](const FString&) { return false; });
	const FDreamCityInstanceGroup* Painted = Data->Instances.FindByPredicate([](const FDreamCityInstanceGroup& Group)
	{
		return Group.Mesh.IsEmpty() && Group.Materials == TArray<FString>({ TEXT("/Game/Box/MI_Red") });
	});
	TestTrue(TEXT("the boxes by design, in their slot's material"), Painted && !Painted->Transforms.IsEmpty());
	const FDreamCityInstanceGroup* Plain = Data->Instances.FindByPredicate([](const FDreamCityInstanceGroup& Group) { return Group.Mesh.IsEmpty() && Group.Materials.IsEmpty(); });
	TestTrue(TEXT("the boxes standing in for a mesh not there, as they are"), Plain && !Plain->Transforms.IsEmpty());
	TestFalse(TEXT("no box in the missing mesh's material"), Data->Instances.ContainsByPredicate([](const FDreamCityInstanceGroup& Group)
	{
		return Group.Materials.Contains(TEXT("/Game/Box/MI_Blue"));
	}));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
