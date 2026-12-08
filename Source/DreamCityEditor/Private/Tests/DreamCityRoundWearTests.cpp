// Copyright DreamMoon. All Rights Reserved.

// How a surface wears as the rounds go on (DreamCityRoundWear.h): the library's masters and a pack's own the same nodes, the
// noise they read the one committed.

#include "DreamCityRoundWear.h"
#include "Engine/Texture2D.h"
#include "KitMeshes/DreamCityKitMaterials.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionConstant3Vector.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionParameter.h"
#include "Materials/MaterialExpressionTextureObject.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityRoundWearTests
{
	UTexture* CommittedNoise()
	{
		const FString Path = DreamCity::RoundWear::NoisePath;
		return LoadObject<UTexture>(nullptr, *FString::Printf(TEXT("%s.%s"), *Path, *FPackageName::GetShortName(Path)));
	}

	/** The wear's node of a material: its Custom reading the noise; none if it has none. */
	const UMaterialExpressionCustom* WearOf(const UMaterial& Material)
	{
		for (const UMaterialExpression* Each : Material.GetExpressions())
		{
			const UMaterialExpressionCustom* Custom = Cast<UMaterialExpressionCustom>(Each);
			if (Custom && Custom->Desc == DreamCity::RoundWear::Tag && Custom->OutputType == CMOT_Float4)
			{
				return Custom;
			}
		}
		return nullptr;
	}

	/** The texture a wear's node reads its noise from. */
	const UTexture* NoiseOf(const UMaterialExpressionCustom& Wear)
	{
		for (const FCustomInput& Input : Wear.Inputs)
		{
			if (Input.InputName == TEXT("WearNoise"))
			{
				const UMaterialExpressionTextureObject* Read = Cast<UMaterialExpressionTextureObject>(Input.Input.Expression);
				return Read ? Read->Texture.Get() : nullptr;
			}
		}
		return nullptr;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoundWearPackMasterTest, "DreamCity.Editor.RoundWear.APacksMasterWearsAsTheLibrarysDoAndOnlyOnce",
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

	bool FDreamCityRoundWearPackMasterTest::RunTest(const FString& Parameters)
	{
		UTexture* Noise = CommittedNoise();
		if (!TestNotNull(TEXT("the noise is committed"), Noise))
		{
			return false;
		}
		UMaterial* Material = NewObject<UMaterial>(GetTransientPackage(), NAME_None, RF_Transient);
		UMaterialExpressionConstant3Vector* Colour = CastChecked<UMaterialExpressionConstant3Vector>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionConstant3Vector::StaticClass()));
		Colour->Constant = FLinearColor(0.6f, 0.5f, 0.4f);
		Material->GetEditorOnlyData()->BaseColor.Connect(0, Colour);

		TestTrue(TEXT("a master of a pack is given the wear"), DreamCity::RoundWear::AddToMaster(*Material));
		const UMaterialExpressionCustom* Wear = WearOf(*Material);
		if (!TestNotNull(TEXT("its wear's node"), Wear))
		{
			return false;
		}
		TestTrue(TEXT("Base Color comes through the wear"), Material->GetEditorOnlyData()->BaseColor.Expression && Material->GetEditorOnlyData()->BaseColor.Expression->Desc == DreamCity::RoundWear::Tag);
		TestTrue(TEXT("Roughness too, though nothing went into it"), Material->GetEditorOnlyData()->Roughness.Expression && Material->GetEditorOnlyData()->Roughness.Expression->Desc == DreamCity::RoundWear::Tag);
		TestTrue(TEXT("its colour is what went into Base Color"), Wear->Inputs.Num() > 0 && Wear->Inputs[0].Input.Expression == Colour);
		TestEqual(TEXT("it reads the committed noise"), NoiseOf(*Wear), static_cast<const UTexture*>(Noise));
		TSet<FName> Named;
		for (const UMaterialExpression* Each : Material->GetExpressions())
		{
			if (const UMaterialExpressionParameter* Parameter = Cast<UMaterialExpressionParameter>(Each))
			{
				Named.Add(Parameter->ParameterName);
			}
		}
		for (const FName Name : { DreamCity::RoundWear::Amount, DreamCity::RoundWear::FacingUp, DreamCity::RoundWear::BareDarken, DreamCity::RoundWear::BareDesaturate,
			DreamCity::RoundWear::BareColour, DreamCity::RoundWear::BareOverride })
		{
			TestTrue(FString::Printf(TEXT("an instance may set %s"), *Name.ToString()), Named.Contains(Name));
		}
		const int32 Count = Material->GetExpressions().Num();
		TestFalse(TEXT("a master that wears is not given it again"), DreamCity::RoundWear::AddToMaster(*Material));
		TestEqual(TEXT("nothing is added"), Material->GetExpressions().Num(), Count);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoundWearNoiseTest, "DreamCity.Editor.RoundWear.TheCommittedNoiseIsTheOneTheCodeMakes",
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

	bool FDreamCityRoundWearNoiseTest::RunTest(const FString& Parameters)
	{
		// The noise is made in code, the same every time: what is committed is what the code makes now, so the masters read
		// what their code says they read.
		const UTexture* Committed = CommittedNoise();
		if (!TestNotNull(TEXT("the noise is committed"), Committed))
		{
			return false;
		}
		UTexture2D* Made = DreamCity::RoundWear::CreateNoise(GetTransientPackage(), MakeUniqueObjectName(GetTransientPackage(), UTexture2D::StaticClass(), TEXT("Noise")));
		UTexture2D* Again = DreamCity::RoundWear::CreateNoise(GetTransientPackage(), MakeUniqueObjectName(GetTransientPackage(), UTexture2D::StaticClass(), TEXT("Noise")));
		TArray64<uint8> MadePixels;
		TArray64<uint8> AgainPixels;
		TArray64<uint8> CommittedPixels;
		Made->Source.GetMipData(MadePixels, 0);
		Again->Source.GetMipData(AgainPixels, 0);
		const_cast<UTexture*>(Committed)->Source.GetMipData(CommittedPixels, 0);
		TestTrue(TEXT("made twice, the same"), MadePixels == AgainPixels);
		TestTrue(TEXT("and the same as committed"), MadePixels == CommittedPixels);
		const UTexture2D* Committed2D = Cast<UTexture2D>(Committed);
		TestTrue(TEXT("it tiles: wrapped both ways"), Committed2D && Committed2D->AddressX == TA_Wrap && Committed2D->AddressY == TA_Wrap);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoundWearKitMastersTest, "DreamCity.Editor.RoundWear.TheLibrarysMastersThatWearReadTheNoise",
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

	bool FDreamCityRoundWearKitMastersTest::RunTest(const FString& Parameters)
	{
		using namespace DreamCity::KitMeshes;
		const UTexture* Noise = CommittedNoise();
		for (const TCHAR* Path : { MasterPath, FacesMasterPath, RoofMasterPath, RoofFacesMasterPath })
		{
			const UMaterial* Master = LoadObject<UMaterial>(nullptr, *FString::Printf(TEXT("%s.%s"), Path, *FPackageName::GetShortName(Path)));
			const UMaterialExpressionCustom* Wear = Master ? WearOf(*Master) : nullptr;
			TestTrue(FString::Printf(TEXT("%s wears as the rounds go on, reading the committed noise"), Path), Wear && Noise && NoiseOf(*Wear) == Noise);
		}
		return true;
	}
}

#endif
