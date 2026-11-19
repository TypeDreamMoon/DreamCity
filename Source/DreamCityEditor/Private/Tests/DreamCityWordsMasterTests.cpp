// Copyright DreamMoon. All Rights Reserved.

// A city's words read from its atlas (City.md, The atlas of words), as committed: one function reads them, half a texel of the
// mip read in from the cell's edges; the sign letters' master is the master's own code, masked by it, clipped at the glyphs'
// edge, whole with no atlas; the neon letters are its, an ad's words written as triangles are not; and the ads' master
// inks its pictures with it.

#include "DreamCityWords.h"
#include "Engine/Texture2D.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionMaterialFunctionCall.h"
#include "Materials/MaterialExpressionParameter.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialFunction.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityWordsMasterTests
{
	/** Whether Material calls Function, and the texture coordinates it reads. */
	bool Calls(const UMaterial& Material, const UMaterialFunction* Function, TSet<int32>& OutChannels)
	{
		bool bCalls = false;
		for (const UMaterialExpression* Expression : Material.GetExpressions())
		{
			const UMaterialExpressionMaterialFunctionCall* Call = Cast<UMaterialExpressionMaterialFunctionCall>(Expression);
			bCalls |= Call && Call->MaterialFunction == Function;
			if (const UMaterialExpressionTextureCoordinate* Coordinates = Cast<UMaterialExpressionTextureCoordinate>(Expression))
			{
				OutChannels.Add(Coordinates->CoordinateIndex);
			}
		}
		return bCalls;
	}

	/** The texture Material reads its city's atlas of words as, where it reads one. */
	UTexture* AtlasOf(const UMaterialInterface& Material)
	{
		UTexture* Texture = nullptr;
		return Material.GetTextureParameterValue(FHashedMaterialParameterInfo(DreamCity::Words::AtlasParameter), Texture) ? Texture : nullptr;
	}

	/** How much bolder Material draws its words read from far (DreamCity::Words::BoldenParameter), or none where it says not. */
	TOptional<float> BoldenOf(const UMaterialInterface& Material)
	{
		float Value = 0.0f;
		return Material.GetScalarParameterValue(FHashedMaterialParameterInfo(DreamCity::Words::BoldenParameter), Value) ? TOptional<float>(Value) : TOptional<float>();
	}
}

using namespace DreamCityWordsMasterTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWordsMasterTest, "DreamCity.Editor.KitMeshes.TheLettersMasterMasksASignsQuadByItsWordsGlyphs",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityWordsMasterTest::RunTest(const FString& Parameters)
{
	const UMaterialFunction* Words = LoadObject<UMaterialFunction>(nullptr, TEXT("/DreamCity/Materials/MF_DreamCityWords.MF_DreamCityWords"));
	const UMaterial* Letters = LoadObject<UMaterial>(nullptr, TEXT("/DreamCity/Materials/M_DreamCityWords.M_DreamCityWords"));
	const UMaterial* Surface = LoadObject<UMaterial>(nullptr, TEXT("/DreamCity/Materials/M_Surface.M_Surface"));
	const UMaterial* Ads = LoadObject<UMaterial>(nullptr, TEXT("/DreamCity/Materials/M_DreamCityAd.M_DreamCityAd"));
	const UTexture2D* None = LoadObject<UTexture2D>(nullptr, TEXT("/DreamCity/Materials/T_NoWords.T_NoWords"));
	if (!TestTrue(TEXT("the function, the letters' master, the master, the ads' master and the atlas of no words are committed"), Words && Letters && Surface && Ads && None))
	{
		return false;
	}

	// The function: no atlas of its own, or no cell, what it is without words; else the distance read inside the cell, half a
	// texel of the mip read in from its edges, with the point's own gradients.
	bool bRead = false;
	for (const UMaterialExpression* Expression : Words->GetExpressions())
	{
		if (const UMaterialExpressionCustom* Custom = Cast<UMaterialExpressionCustom>(Expression))
		{
			bRead |= Custom->Code.Contains(TEXT("Atlas.GetDimensions(w, h)")) && Custom->Code.Contains(TEXT("return Solid;"))
				&& Custom->Code.Contains(TEXT("clamp(uv, Origin + inset, Origin + Size - inset)")) && Custom->Code.Contains(TEXT("Texture2DSampleGrad(Atlas, AtlasSampler, at, gx, gy)"));
		}
	}
	TestTrue(TEXT("one function reads a word, inside its cell at every mip"), bRead);
	// Read from far, at a coarser mip than the atlas's own, its glyphs' edge moved out, so a stroke thinner than a texel of
	// that mip is kept; by the materials' WordsBolden, the library's default unless an instance says.
	bool bBolder = false;
	for (const UMaterialExpression* Expression : Words->GetExpressions())
	{
		if (const UMaterialExpressionCustom* Custom = Cast<UMaterialExpressionCustom>(Expression))
		{
			bBolder |= Custom->Code.Contains(TEXT("min(length(gx * texels), length(gy * texels))")) && Custom->Code.Contains(TEXT("float cut = 0.5 - min(max(Bolden, 0.0) * (exp2(across) - 1.0)"))
				&& Custom->Code.Contains(TEXT("smoothstep(cut - edge, cut + edge, d)"))
				&& Custom->Inputs.ContainsByPredicate([](const FCustomInput& Input) { return Input.InputName == TEXT("Bolden") && Input.Input.Expression; });
		}
	}
	TestTrue(TEXT("its glyphs bolder read from far, by its Bolden"), bBolder);
	for (const UMaterial* Reading : { Letters, Ads })
	{
		const TOptional<float> Bolden = BoldenOf(*Reading);
		TestTrue(FString::Printf(TEXT("%s says how much bolder, the library's %.2f (%s)"), *Reading->GetName(), DreamCity::Words::Bolden,
			Bolden.IsSet() ? *FString::Printf(TEXT("%.2f"), Bolden.GetValue()) : TEXT("none")), Bolden.IsSet() && Bolden.GetValue() == DreamCity::Words::Bolden);
	}
	TestTrue(TEXT("the atlas of no words a few texels, kept as a city's is"), None->Source.GetSizeX() <= 8 && None->CompressionSettings == (DreamCity::Words::bAtlasBC4 ? TC_Alpha : TC_Grayscale));

	// The letters' master: masked by the function at its first three texture coordinates, clipped at 0.5; else the master,
	// by the same code -- every parameter of the master's its own, but those it gives the season, which a sign's letters
	// do not follow.
	TSet<int32> Channels;
	TestTrue(TEXT("the letters' master reads its words at its first three coordinates"), Calls(*Letters, Words, Channels) && Channels.Contains(0) && Channels.Contains(1) && Channels.Contains(2));
	TestTrue(TEXT("masked, clipped at the glyphs' edge"), Letters->BlendMode == BLEND_Masked && Letters->OpacityMaskClipValue == 0.5f);
	TestTrue(TEXT("its city's atlas none until a city's own child says"), AtlasOf(*Letters) == None);
	TArray<FMaterialParameterInfo> Theirs;
	TArray<FMaterialParameterInfo> Its;
	TArray<FGuid> Ids;
	Surface->GetAllScalarParameterInfo(Theirs, Ids);
	Letters->GetAllScalarParameterInfo(Its, Ids);
	TSet<FName> Seasons;
	const UMaterialFunction* Season = LoadObject<UMaterialFunction>(nullptr, TEXT("/DreamCity/Materials/MF_DreamCitySeason.MF_DreamCitySeason"));
	for (const UMaterialExpression* Expression : Surface->GetExpressions())
	{
		const UMaterialExpressionMaterialFunctionCall* Call = Cast<UMaterialExpressionMaterialFunctionCall>(Expression);
		for (const FFunctionExpressionInput& Input : (Call && Season && Call->MaterialFunction == Season) ? Call->FunctionInputs : TArray<FFunctionExpressionInput>())
		{
			if (const UMaterialExpressionParameter* Parameter = Cast<UMaterialExpressionParameter>(Input.Input.Expression))
			{
				Seasons.Add(Parameter->ParameterName);
			}
		}
	}
	TestTrue(TEXT("the master gives the season parameters of its own"), !Seasons.IsEmpty());
	TestTrue(TEXT("every parameter of the master's its own"), !Theirs.IsEmpty() && !Theirs.ContainsByPredicate([&Its, &Seasons](const FMaterialParameterInfo& Each)
	{
		return !Seasons.Contains(Each.Name) && !Its.ContainsByPredicate([&Each](const FMaterialParameterInfo& Other) { return Other.Name == Each.Name; });
	}));
	TestTrue(TEXT("the master no atlas, nor masked"), !AtlasOf(*Surface) && Surface->BlendMode == BLEND_Opaque);

	// The neon letters the letters' master's; an ad's words written as triangles the master's.
	for (const TCHAR* Name : { TEXT("MI_NeonRed"), TEXT("MI_NeonAmber"), TEXT("MI_NeonTeal"), TEXT("MI_NeonPink"), TEXT("MI_NeonWhite"), TEXT("MI_NeonBrand") })
	{
		const UMaterialInstanceConstant* Neon = LoadObject<UMaterialInstanceConstant>(nullptr, *FString::Printf(TEXT("/DreamCity/Kits/Materials/%s.%s"), Name, Name));
		TestTrue(FString::Printf(TEXT("%s the letters' master's"), Name), Neon && Neon->Parent == Letters);
	}
	for (const TCHAR* Name : { TEXT("MI_AdWords"), TEXT("MI_AdWordsLit") })
	{
		const UMaterialInstanceConstant* Printed = LoadObject<UMaterialInstanceConstant>(nullptr, *FString::Printf(TEXT("/DreamCity/Kits/Materials/%s.%s"), Name, Name));
		TestTrue(FString::Printf(TEXT("%s the master's"), Name), Printed && Printed->Parent == Surface);
	}

	// The ads' master inks its pictures with the function, at their fourth to sixth coordinates.
	TSet<int32> AdChannels;
	TestTrue(TEXT("the ads' master reads its words at its fourth to sixth coordinates"), Calls(*Ads, Words, AdChannels) && AdChannels.Contains(3) && AdChannels.Contains(4)
		&& AdChannels.Contains(5) && AtlasOf(*Ads) == None);
	return true;
}

#endif
