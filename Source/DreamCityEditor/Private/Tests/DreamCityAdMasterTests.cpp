// Copyright DreamMoon. All Rights Reserved.

// The advertisements' master and its instances, as committed (Kits.md, The library's meshes): the master reads an ad's cell
// and its random from the second and third texture coordinates its pictures' corners carry, and takes every parameter its
// instances set; the lightbox, the billboard and the printed poster light as the library says, and a shelter's lightbox is
// the master's, showing no picture of its own.

#include "Materials/Material.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityAdMasterTest, "DreamCity.Editor.KitMeshes.TheAdMasterShowsACellOfItsAtlasLitAsTheShopsAre",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityAdMasterTest::RunTest(const FString& Parameters)
{
	const UMaterial* Master = LoadObject<UMaterial>(nullptr, TEXT("/DreamCity/Materials/M_DreamCityAd.M_DreamCityAd"));
	if (!TestNotNull(TEXT("the ads' master is committed"), Master))
	{
		return false;
	}
	// Every parameter an instance sets, by name.
	TArray<FMaterialParameterInfo> Scalars;
	TArray<FGuid> Ids;
	Master->GetAllScalarParameterInfo(Scalars, Ids);
	for (const TCHAR* Name : { TEXT("Columns"), TEXT("Rows"), TEXT("Pad"), TEXT("Texels"), TEXT("Hold"), TEXT("Turn"), TEXT("Mode"), TEXT("Seam"), TEXT("Saturation"),
		TEXT("Day"), TEXT("AtNight"), TEXT("OffFrom"), TEXT("OffTo"), TEXT("Paper"), TEXT("Roughness") })
	{
		TestTrue(FString::Printf(TEXT("it takes %s"), Name), Scalars.ContainsByPredicate([Name](const FMaterialParameterInfo& Info) { return Info.Name == Name; }));
	}
	TArray<FMaterialParameterInfo> Textures;
	Master->GetAllTextureParameterInfo(Textures, Ids);
	TestTrue(TEXT("and its atlas"), Textures.ContainsByPredicate([](const FMaterialParameterInfo& Info) { return Info.Name == TEXT("Atlas"); }));
	// The cell and the random its pictures' corners carry, and the atlas read with the face's own gradients.
	TSet<int32> Channels;
	bool bGradients = false;
	bool bWhole = false;
	for (const UMaterialExpression* Expression : Master->GetExpressions())
	{
		if (const UMaterialExpressionTextureCoordinate* Coordinates = Cast<UMaterialExpressionTextureCoordinate>(Expression))
		{
			Channels.Add(Coordinates->CoordinateIndex);
		}
		if (const UMaterialExpressionCustom* Custom = Cast<UMaterialExpressionCustom>(Expression))
		{
			bGradients |= Custom->Code.Contains(TEXT("Texture2DSampleGrad")) && Custom->Code.Contains(TEXT("ddx(uv)"));
			// A cell read between corners that all carry 16 may come out 15.9999, a row up and a column over -- the cell of the
			// first column a row up, wrapped round -- so the cells and the span are made whole first.
			bWhole |= Custom->Code.Contains(TEXT("round(even ? Cells.x : Cells.y)")) && Custom->Code.Contains(TEXT("round(even ? Cells.y : Cells.x)"))
				&& Custom->Code.Contains(TEXT("round(Span.x)"));
		}
	}
	TestTrue(TEXT("it reads the face's place, its cells and its span and random"), Channels.Contains(0) && Channels.Contains(1) && Channels.Contains(2));
	TestTrue(TEXT("with the face's own gradients"), bGradients);
	TestTrue(TEXT("its cells and its span read whole"), bWhole);

	// Its instances.
	const auto Scalar = [](const UMaterialInstanceConstant* Instance, const TCHAR* Name)
	{
		float Value = -1.0f;
		return Instance && Instance->GetScalarParameterValue(FHashedMaterialParameterInfo(Name), Value) ? Value : -1.0f;
	};
	const UMaterialInstanceConstant* Back = LoadObject<UMaterialInstanceConstant>(nullptr, TEXT("/DreamCity/Kits/Materials/MI_AdBack.MI_AdBack"));
	const UMaterialInstanceConstant* Front = LoadObject<UMaterialInstanceConstant>(nullptr, TEXT("/DreamCity/Kits/Materials/MI_AdFront.MI_AdFront"));
	const UMaterialInstanceConstant* Paper = LoadObject<UMaterialInstanceConstant>(nullptr, TEXT("/DreamCity/Kits/Materials/MI_AdPaper.MI_AdPaper"));
	const UMaterialInstanceConstant* Lightbox = LoadObject<UMaterialInstanceConstant>(nullptr, TEXT("/DreamCity/Kits/Materials/MI_Lightbox.MI_Lightbox"));
	TestTrue(TEXT("a lightbox's lit 0.8 by day and 4 at night, out from one to six"), Back && Back->Parent == Master && Scalar(Back, TEXT("Day")) == 0.8f
		&& Scalar(Back, TEXT("AtNight")) == 4.0f && Scalar(Back, TEXT("OffFrom")) == 1.0f && Scalar(Back, TEXT("OffTo")) == 6.0f);
	TestTrue(TEXT("a billboard's by its lamps at night alone"), Front && Front->Parent == Master && Scalar(Front, TEXT("Day")) == 0.0f && Scalar(Front, TEXT("AtNight")) == 1.5f);
	TestTrue(TEXT("a printed poster's not at all"), Paper && Paper->Parent == Master && Scalar(Paper, TEXT("AtNight")) == 0.0f);
	TestTrue(TEXT("a shelter's lightbox the master's, its panel alone, lit"), Lightbox && Lightbox->Parent == Master && Scalar(Lightbox, TEXT("AtNight")) == 2.5f);
	TestNotNull(TEXT("an ad's printed words"), LoadObject<UMaterialInstanceConstant>(nullptr, TEXT("/DreamCity/Kits/Materials/MI_AdWords.MI_AdWords")));
	TestNotNull(TEXT("and its lit ones"), LoadObject<UMaterialInstanceConstant>(nullptr, TEXT("/DreamCity/Kits/Materials/MI_AdWordsLit.MI_AdWordsLit")));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
