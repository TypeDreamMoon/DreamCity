// Copyright DreamMoon. All Rights Reserved.

// Bringing an atlas of advertisements' pictures into a project (City.md, Adverts; Tools/Ads): the picture becomes a colour
// texture of the world's group, and beside it the three materials an adverts table of it is drawn in, each of the library's,
// reading it as the cells it is cut into; a picture that is not square is no atlas.

#include "DreamCityAdAtlasCommandlet.h"
#include "Engine/Texture2D.h"
#include "HAL/FileManager.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityAdAtlasTests
{
	/** A picture SizeX by SizeY, written as a PNG where the tests may write; its path. */
	FString Picture(const int32 SizeX, const int32 SizeY, const TCHAR* Name)
	{
		FImage Image(SizeX, SizeY, ERawImageFormat::BGRA8, EGammaSpace::sRGB);
		for (int32 Y = 0; Y < SizeY; ++Y)
		{
			for (int32 X = 0; X < SizeX; ++X)
			{
				Image.AsBGRA8()[Y * SizeX + X] = FColor(static_cast<uint8>(X * 4), static_cast<uint8>(Y * 4), 120, 255);
			}
		}
		const FString Path = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::AutomationTransientDir(), FString(Name) + TEXT(".png")));
		FImageUtils::SaveImageByExtension(*Path, Image);
		return Path;
	}

	/** Takes away what a test saved under Folder. */
	void Clear(const FString& Folder)
	{
		IFileManager::Get().DeleteDirectory(*FPackageName::LongPackageNameToFilename(Folder), false, true);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityAdAtlasTest, "DreamCity.Editor.AdAtlas.AnAtlasComesInWithTheMaterialsItsPicturesAreDrawnIn",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityAdAtlasTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityAdAtlasTests;
	const FString Folder = TEXT("/Game/DreamCityTests/AdAtlas");
	Clear(Folder);
	UDreamCityAdAtlasCommandlet* Commandlet = NewObject<UDreamCityAdAtlasCommandlet>();
	const FString Square = Picture(64, 64, TEXT("DreamCityAdAtlasSquare"));
	const int32 Made = Commandlet->Main(FString::Printf(TEXT("-Png=\"%s\" -Package=%s/T_Ads_Test -Columns=8 -Rows=4 -Pad=2"), *Square, *Folder));
	TestEqual(TEXT("a square picture comes in"), Made, 0);

	const UTexture2D* Atlas = LoadObject<UTexture2D>(nullptr, *(Folder + TEXT("/T_Ads_Test.T_Ads_Test")));
	TestTrue(TEXT("as a colour texture of the world's group, the picture's size"), Atlas && Atlas->SRGB && Atlas->CompressionSettings == TC_Default
		&& Atlas->LODGroup == TEXTUREGROUP_World && Atlas->Source.GetSizeX() == 64 && Atlas->Source.GetSizeY() == 64);
	const TPair<const TCHAR*, const TCHAR*> Looks[] = {
		{ TEXT("Paper"), TEXT("/DreamCity/Kits/Materials/MI_AdPaper.MI_AdPaper") },
		{ TEXT("Back"), TEXT("/DreamCity/Kits/Materials/MI_AdBack.MI_AdBack") },
		{ TEXT("Front"), TEXT("/DreamCity/Kits/Materials/MI_AdFront.MI_AdFront") },
	};
	for (const TPair<const TCHAR*, const TCHAR*>& Look : Looks)
	{
		const FString Path = FString::Printf(TEXT("%s/MI_Ads_Test_%s.MI_Ads_Test_%s"), *Folder, Look.Key, Look.Key);
		const UMaterialInstanceConstant* Instance = LoadObject<UMaterialInstanceConstant>(nullptr, *Path);
		const auto Scalar = [Instance](const TCHAR* Name)
		{
			float Value = -1.0f;
			return Instance && Instance->GetScalarParameterValue(FHashedMaterialParameterInfo(Name), Value) ? Value : -1.0f;
		};
		UTexture* Read = nullptr;
		const bool bReads = Instance && Instance->GetTextureParameterValue(FHashedMaterialParameterInfo(TEXT("Atlas")), Read) && Read == Atlas;
		TestTrue(FString::Printf(TEXT("its %s material, of the library's, reading it as 8 by 4 cells 2 texels in of 64"), Look.Key),
			Instance && Instance->Parent && Instance->Parent->GetPathName() == Look.Value && bReads
			&& Scalar(TEXT("Columns")) == 8.0f && Scalar(TEXT("Rows")) == 4.0f && Scalar(TEXT("Pad")) == 2.0f && Scalar(TEXT("Texels")) == 64.0f);
	}

	// A picture that is not square is none.
	AddExpectedError(TEXT("an atlas of adverts is square"), EAutomationExpectedErrorFlags::Contains, 1);
	const FString Wide = Picture(64, 32, TEXT("DreamCityAdAtlasWide"));
	TestEqual(TEXT("a picture not square is no atlas"), Commandlet->Main(FString::Printf(TEXT("-Png=\"%s\" -Package=%s/T_Ads_Wide -Columns=8 -Rows=4 -Pad=2"), *Wide, *Folder)), 1);
	TestFalse(TEXT("and nothing is made of it"), FPackageName::DoesPackageExist(Folder + TEXT("/T_Ads_Wide")));
	Clear(Folder);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
