// Copyright DreamMoon. All Rights Reserved.

// Words printed on a sign or over an ad's picture (DreamCity::Words::PrintMaterial), as committed: the sign letters' master's,
// so they read their city's atlas, unlit -- one lit with a lightbox -- and casting no shadow, they and a city's own children of
// them, where the neon casts one; and chalk on a board (ChalkMaterial) the same, but light whatever ink its corners carry.

#include "DreamCityBuildings.h"
#include "DreamCityWords.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPrintMaterialTest, "DreamCity.Editor.KitMeshes.PrintedWordsAreOfTheWordsMasterAndCastNoShadow",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityPrintMaterialTest::RunTest(const FString& Parameters)
{
	const auto Load = [](const FString& Package)
	{
		return LoadObject<UMaterialInstanceConstant>(nullptr, *(Package + TEXT(".") + FPackageName::GetShortName(Package)));
	};
	UMaterialInstanceConstant* Print = Load(DreamCity::Words::PrintMaterial);
	UMaterialInstanceConstant* PrintLit = Load(DreamCity::Words::PrintLitMaterial);
	UMaterialInstanceConstant* Chalk = Load(DreamCity::Words::ChalkMaterial);
	UMaterialInstanceConstant* Neon = Load(DreamCity::BrandLettersMaterial);
	if (!TestTrue(TEXT("the three made, and the brands' neon"), Print && PrintLit && Chalk && Neon))
	{
		return false;
	}
	const UMaterial* Words = LoadObject<UMaterial>(nullptr, TEXT("/DreamCity/Materials/M_DreamCityWords.M_DreamCityWords"));
	TestTrue(TEXT("the three the sign letters' master's, which reads their atlas"), Words && Print->GetMaterial() == Words && PrintLit->GetMaterial() == Words
		&& Chalk->GetMaterial() == Words);
	TestTrue(TEXT("printed, lit with a lightbox and chalked cast no shadow; the neon casts one"), DreamCity::Words::CastsNoShadow(Print)
		&& DreamCity::Words::CastsNoShadow(PrintLit) && DreamCity::Words::CastsNoShadow(Chalk) && !DreamCity::Words::CastsNoShadow(Neon)
		&& !DreamCity::Words::CastsNoShadow(nullptr));
	// Printed words take all their corners' ink; chalk none, light as it is whatever its sign is inked.
	const auto InkOf = [](const UMaterialInstanceConstant& Material)
	{
		float Value = -1.0f;
		return Material.GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("Ink")), Value) ? Value : -1.0f;
	};
	TestTrue(TEXT("printed words in all of their ink, chalk in none of it"), InkOf(*Print) == 1.0f && InkOf(*PrintLit) == 1.0f && InkOf(*Chalk) == 0.0f);
	FLinearColor ChalkColour;
	TestTrue(TEXT("chalk light"), Chalk->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("BaseColor")), ChalkColour) && ChalkColour.GetLuminance() > 0.7f);
	// A city's own child of one, as its bake makes them.
	UMaterialInstanceConstant* Child = NewObject<UMaterialInstanceConstant>(GetTransientPackage());
	Child->SetParentEditorOnly(Print);
	TestTrue(TEXT("a city's own child of one too"), DreamCity::Words::CastsNoShadow(Child));
	return true;
}

#endif
