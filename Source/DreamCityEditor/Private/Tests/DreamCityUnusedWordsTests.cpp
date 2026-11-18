// Copyright DreamMoon. All Rights Reserved.

// What a city's bake keeps beside its asset for its words (City.md, The atlas of words): its atlas, "<city>_Words", and its own
// child of each material its words are drawn in, "<city>_Words_<material>", which reads it; baked again with other words, only
// what it now uses is left beside it -- what something else refers to kept until nothing does.

#include "DreamCityBuildings.h"
#include "DreamCityData.h"
#include "DreamCityProject.h"
#include "DreamCityWorldCompile.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityUnusedWordsTests
{
	class FTexts final : public IDreamCityTextFiles
	{
	public:
		TMap<FString, FString> Texts;

		virtual bool Read(const FString& File, FString& OutText) const override
		{
			const FString* Found = Texts.Find(File);
			if (Found)
			{
				OutText = *Found;
			}
			return Found != nullptr;
		}
	};

	/** A small town of boxes, each front a sign; its city saying Lines, and its district Shops. */
	FTexts Town(const TCHAR* Lines, const TCHAR* Shops)
	{
		FTexts Files;
		Files.Texts.Add(TEXT("Cities/Small.dct"), FString::Printf(TEXT(R"DCT(import "@dreamcity/grammars/Box.dcg";
import "@dreamcity/grammars/Town.dcg";

city Small(Seed = 3)
{
%s
    Boundary = rect(Size = (120m, 80m), Center = (60m, 40m));

    network {
        Main = line((-10m, 40m), (130m, 40m), Class = Road);
        class Road { Width = 10m; Sidewalk = 2m; }
    }

    district All {
        Fill    = grid(Cell = (60m, 40m), Class = Road);
        Lots    = subdivide(Frontage = 10m .. 16m, MaxDepth = 20m, MinArea = 60m2);
        Height  = 9m .. 12m;
        Grammar = Box;
%s
    }
}
)DCT"), Lines, Shops));
		Files.Texts.Add(TEXT("Lib/grammars/Box.dcg"), TEXT(R"DCG(grammar Box(Kit = "@dreamcity/kits/Box")
{
    Lot   -> extrude(lot.height) Mass
    Mass  -> comp(Faces) { Front: Front  Side: Wall  Back: Wall  Top: Roof }
    Front -> Wall Sign
    Sign  -> point("sign", Size = (3m, 60cm), Offset = (0, 3m, 5cm))
    Wall  -> mesh(Kit.Panel, Fit = Stretch)
    Roof  -> poly(Material = "/Game/M_Roof")
}
)DCG"));
		Files.Texts.Add(TEXT("Lib/grammars/Town.dcg"), TEXT("brands Town { brand Lumen { Category = Cafe; Colour = \"#A88452\"; Font = Bold; } }"));
		Files.Texts.Add(TEXT("Lib/kits/Box.dck"), TEXT("kit \"@dreamcity/kits/Box\" { Panel { Size = (3m, 3m, 20cm); } }"));
		return Files;
	}

	/** Compiles the town its city saying Lines, and bakes it into Data. False where it does not compile. */
	bool Bake(FAutomationTestBase& Test, UDreamCityData& Data, const TCHAR* Lines, const TCHAR* Shops = TEXT(""))
	{
		const FTexts Files = Town(Lines, Shops);
		FDreamCityProjectSources Sources;
		Sources.Files = &Files;
		Sources.Packages.Roots = { { TEXT("dreamcity"), TEXT("Lib") } };
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), Sources);
		if (!Test.TestFalse(FString::Printf(TEXT("compiles, saying %s"), Lines), City.HasErrors()))
		{
			return false;
		}
		DreamCity::Project::Bake(City, DreamCity::Project::BuildCity(City), Data, [](const FString&) { return false; });
		return true;
	}

	UObject* Beside(const FString& Package)
	{
		return FindObject<UObject>(nullptr, *(Package + TEXT(".") + FPackageName::GetShortName(Package)));
	}
}

using namespace DreamCityUnusedWordsTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityUnusedWordsTest, "DreamCity.Editor.Words.ACityBakedAgainWithOtherWordsKeepsBesideItOnlyWhatItUses",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityUnusedWordsTest::RunTest(const FString& Parameters)
{
	const FString City = TEXT("/Temp/DreamCityWords_") + FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT("/Small");
	UDreamCityData* Data = NewObject<UDreamCityData>(CreatePackage(*City), TEXT("Small"), RF_Public | RF_Standalone);
	const TStrongObjectPtr<UDreamCityData> Held(Data);
	const FString Brand = City + TEXT("_Words_MI_NeonBrand");
	const FString White = City + TEXT("_Words_MI_NeonWhite");

	// Its shops of a brand: their signs' quads in its own child of the brand's neon, reading its atlas.
	if (!Bake(*this, *Data, TEXT("    Brands = Town;"), TEXT("        Shops   = { Cafe: 1 };")))
	{
		return false;
	}
	UMaterialInstanceConstant* BrandChild = Cast<UMaterialInstanceConstant>(Beside(Brand));
	UTexture* Reads = nullptr;
	TestTrue(TEXT("its atlas beside it"), Data->WordAtlas.Get() && Data->WordAtlas.Get()->GetOutermost()->GetName() == City + TEXT("_Words"));
	TestTrue(TEXT("one child, of the brand's neon, reading its atlas"), Data->Expansion.WordMaterials.Num() == 1 && Data->Expansion.WordMaterials[0].Words == Brand
		&& BrandChild && BrandChild->Parent && BrandChild->Parent->GetPathName().StartsWith(DreamCity::BrandLettersMaterial)
		&& BrandChild->GetTextureParameterValue(FHashedMaterialParameterInfo(DreamCity::Words::AtlasParameter), Reads, true) && Reads == Data->WordAtlas.Get());
	TestTrue(TEXT("its signs' quads drawn in it"), Data->Surfaces.ContainsByPredicate([&Brand](const FDreamCitySurfaceMesh& Surface) { return Surface.Material == Brand; })
		&& !Data->Surfaces.ContainsByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Material == DreamCity::BrandLettersMaterial; }));
	TestEqual(TEXT("nothing to take away"), DreamCityEditor::DropUnusedWords(*Data).Num(), 0);

	// Something else made of the brand's child keeps it, though the city, baked again with words and no brands, no longer
	// uses it: its signs in white neon now.
	UMaterialInstanceConstant* Other = NewObject<UMaterialInstanceConstant>(CreatePackage(*(City + TEXT("Other"))), TEXT("SmallOther"), RF_Public | RF_Standalone);
	Other->SetParentEditorOnly(BrandChild);
	if (!Bake(*this, *Data, TEXT("    SignWords = (\"Inn\", \"Books\");")))
	{
		return false;
	}
	TestTrue(TEXT("baked again, one child, of the white neon"), Data->Expansion.WordMaterials.Num() == 1 && Data->Expansion.WordMaterials[0].Words == White && Beside(White) != nullptr);
	TestEqual(TEXT("the brand's, referred to, kept"), DreamCityEditor::DropUnusedWords(*Data).Num(), 0);
	TestNotNull(TEXT("still beside it"), Beside(Brand));
	// Nothing referring to it any more, it is taken away; the white one stays.
	Other->SetParentEditorOnly(nullptr);
	Other->MarkAsGarbage();
	const TArray<FString> Dropped = DreamCityEditor::DropUnusedWords(*Data);
	TestTrue(FString::Printf(TEXT("the brand's taken away (%s)"), *FString::Join(Dropped, TEXT(", "))), Dropped.Num() == 1 && Dropped[0] == Brand && !Beside(Brand));
	TestNotNull(TEXT("the white one beside it"), Beside(White));

	// Baked with no words at all: its atlas and its child taken away too.
	if (!Bake(*this, *Data, TEXT("")))
	{
		return false;
	}
	TestTrue(TEXT("no words, none kept"), Data->WordAtlas.IsNull() && Data->Expansion.WordMaterials.IsEmpty());
	const TArray<FString> Rest = DreamCityEditor::DropUnusedWords(*Data);
	TestTrue(FString::Printf(TEXT("its atlas and its child taken away (%s)"), *FString::Join(Rest, TEXT(", "))), Rest == TArray<FString>({ City + TEXT("_Words"), White })
		&& !Beside(City + TEXT("_Words")) && !Beside(White));
	return true;
}

#endif
