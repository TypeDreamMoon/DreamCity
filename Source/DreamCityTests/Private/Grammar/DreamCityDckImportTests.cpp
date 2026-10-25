// Copyright DreamMoon. All Rights Reserved.

// Starting a kit from meshes: slot names guessed from mesh names -- prefix, LOD and number parts dropped, PascalCase,
// told apart when they meet -- and the kit written for them, which compiles with the meshes' bounds. Import rules guess
// more of each slot from its mesh's name, each guess said, and the pieces' widths the modulus they share; City Sample's
// building meshes come in as a kit per city and variant.

#include "DreamCityDckCompiler.h"
#include "DreamCityDckImport.h"
#include "DreamCityDckPatch.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityDckImportTests
{
	class FImportedMeshes final : public IDreamCityDckMeshes
	{
	public:
		virtual bool Bounds(const FString& Path, FBox& OutBounds) const override
		{
			// A post 12 cm square and 280 cm tall, a lattice 91 cm wide, both standing on their origin.
			if (Path == TEXT("/Game/Fence/SM_Post"))
			{
				OutBounds = FBox(FVector(-6, -6, 0), FVector(6, 6, 280));
				return true;
			}
			if (Path == TEXT("/Game/Fence/SM_Lattice_01"))
			{
				OutBounds = FBox(FVector(0, -1.5, 0), FVector(91, 1.5, 280));
				return true;
			}
			return false;
		}
	};

	/** Every mesh a box a metre wide, 30 cm deep and 3 m tall, standing on its origin. */
	class FAnyMeshes final : public IDreamCityDckMeshes
	{
	public:
		virtual bool Bounds(const FString& Path, FBox& OutBounds) const override
		{
			OutBounds = FBox(FVector(0, 0, 0), FVector(100, 30, 300));
			return true;
		}
	};

	/** The slot of a kit by name, or null. */
	const FDreamCityKitSlot* SlotOf(const FDreamCityKit& Kit, const TCHAR* Name)
	{
		const int32 Index = Kit.FindSlot(FName(Name));
		return Kit.Slots.IsValidIndex(Index) ? &Kit.Slots[Index] : nullptr;
	}

	/** A category's slots by name, joined. */
	FString CategoryOf(const FDreamCityKit& Kit, const TCHAR* Name)
	{
		const int32 Index = Kit.FindCategory(FName(Name));
		TArray<FString> Slots;
		for (const FName& Slot : Kit.Categories.IsValidIndex(Index) ? Kit.Categories[Index].Slots : TArray<FName>())
		{
			Slots.Add(Slot.ToString());
		}
		return FString::Join(Slots, TEXT(" "));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDckImportNamesTest, "DreamCity.Grammar.Dck.ImportGuessesSlotNamesFromMeshes",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDckImportNamesTest::RunTest(const FString& Parameters)
{
	using DreamCity::Dck::GuessSlotName;
	const TPair<const TCHAR*, const TCHAR*> Guesses[] =
	{
		{ TEXT("SM_Post"), TEXT("Post") },
		{ TEXT("/Game/Kyoto/SM_Wall_Door_01.SM_Wall_Door_01"), TEXT("WallDoor") },
		{ TEXT("/Game/Kyoto/SM_Noren"), TEXT("Noren") },
		{ TEXT("SM_Window_LOD0"), TEXT("Window") },
		{ TEXT("SM_Window_02_LOD1"), TEXT("Window") },
		{ TEXT("SM_Window01"), TEXT("Window") },
		{ TEXT("SM_WallLOD1"), TEXT("Wall") },
		{ TEXT("sm_brick_wall"), TEXT("BrickWall") },
		{ TEXT("Roof-Tile 3"), TEXT("RoofTile") },
		{ TEXT("SM_L00_CornerEx"), TEXT("L00CornerEx") },
		{ TEXT("SM_Corner_L01"), TEXT("CornerL01") },
		{ TEXT("SM_Floor_2x2"), TEXT("Floor2x2") },
		{ TEXT("SM_2x2Floor"), TEXT("Slot2x2Floor") },
		{ TEXT("SM_01"), TEXT("Slot") },
		{ TEXT("Melody"), TEXT("Melody") },
	};
	for (const TPair<const TCHAR*, const TCHAR*>& Guess : Guesses)
	{
		const FString Name = GuessSlotName(Guess.Key);
		TestEqual(FString::Printf(TEXT("%s names a slot %s"), Guess.Key, Guess.Value), Name, FString(Guess.Value));
		TestTrue(FString::Printf(TEXT("%s is a name a .dck reads"), *Name), DreamCity::Dck::IsName(Name));
	}

	// Names that meet, or meet a slot already there, are told apart in order; case does not tell them apart.
	const TArray<FString> Names = DreamCity::Dck::GuessSlotNames({ TEXT("SM_Window_01"), TEXT("SM_Window_02"), TEXT("SM_Post"), TEXT("sm_window_03") }, { TEXT("post") });
	TestEqual(TEXT("told apart"), FString::Join(Names, TEXT(" ")), FString(TEXT("Window Window2 Post2 Window3")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDckImportKitTest, "DreamCity.Grammar.Dck.AnImportedKitCompilesWithItsMeshes",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDckImportKitTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityDckImportTests;
	const FString Text = DreamCity::Dck::WriteImportedKit(TEXT("@game/kits/Fence"), { TEXT("/Game/Fence/SM_Post"), TEXT("/Game/Fence/SM_Lattice_01") }, TEXT("/Game/Fence"), TEXT("\r\n"));
	TestTrue(TEXT("each slot under a doc comment saying its name is a guess, braces aligned"), Text.Contains(TEXT(
		"{\r\n"
		"    /// guessed\r\n"
		"    Post    { Mesh = \"/Game/Fence/SM_Post\"; Size = auto; Pivot = auto; }\r\n"
		"    /// guessed\r\n"
		"    Lattice { Mesh = \"/Game/Fence/SM_Lattice_01\"; Size = auto; Pivot = auto; }\r\n"
		"}\r\n")));
	TestFalse(TEXT("every line break as asked"), Text.Replace(TEXT("\r\n"), TEXT("")).Contains(TEXT("\n")));

	const FImportedMeshes Meshes;
	const FDreamCityDckResult Result = DreamCity::Dck::Compile(Text, &Meshes);
	for (const FDreamCityDiagnostic& Diagnostic : Result.Diagnostics)
	{
		AddError(Diagnostic.ToString());
	}
	const FDreamCityKit* Kit = Result.Find(TEXT("@game/kits/Fence"));
	if (!TestNotNull(TEXT("the kit, by the package given"), Kit) || !TestEqual(TEXT("a slot per mesh"), Kit->Slots.Num(), 2))
	{
		return false;
	}
	TestTrue(TEXT("the post's box from its bounds"), Kit->Slots[0].Size.Equals(FVector(12, 280, 12), 1e-6) && Kit->Slots[0].Pivot.Equals(FVector(6, 0, 6), 1e-6));
	TestTrue(TEXT("the lattice's"), Kit->Slots[1].Size.Equals(FVector(91, 280, 3), 1e-6) && Kit->Slots[1].Mesh == TEXT("/Game/Fence/SM_Lattice_01"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDckImportRulesTest, "DreamCity.Grammar.Dck.ImportRulesGuessCategoriesTilesTagsAndPairs",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDckImportRulesTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityDckImportTests;
	// The plugin's own rules, read whole.
	FString RulesText;
	const FString RulesFile = FPaths::Combine(IPluginManager::Get().FindPlugin(TEXT("DreamCity"))->GetBaseDir(), TEXT("Library"), TEXT("kits"), TEXT("_import-rules.ini"));
	if (!TestTrue(TEXT("the plugin's rules"), FFileHelper::LoadFileToString(RulesText, *RulesFile)))
	{
		return false;
	}
	TArray<FString> Problems;
	const FDreamCityKitImportRules Rules = DreamCity::Dck::ParseImportRules(RulesText, Problems);
	TestEqual(FString::Printf(TEXT("read without a problem (%s)"), *FString::Join(Problems, TEXT("; "))), Problems.Num(), 0);
	TestTrue(TEXT("categories, tiles, tags and pairs"), Rules.Categories.Num() >= 7 && !Rules.Tileable.IsEmpty() && Rules.Tags.Num() >= 2 && !Rules.Pairs.IsEmpty());

	const TArray<FString> Meshes = { TEXT("/Game/K/SM_Wall_01"), TEXT("/Game/K/SM_Wall_02"), TEXT("/Game/K/SM_Window_A"), TEXT("/Game/K/SM_Door_L"),
		TEXT("/Game/K/SM_Door_R"), TEXT("/Game/K/SM_Roof_Tile"), TEXT("/Game/K/SM_Corner_In"), TEXT("/Game/K/SM_Lamp") };
	const TArray<double> Widths = { 200.0, 400.0, 100.0, 100.0, 100.0, 50.0, 30.0, 20.0 };
	const FString Text = DreamCity::Dck::WriteImportedKit(TEXT("@game/kits/K"), Meshes, TEXT("/Game/K"), Rules, Widths, TEXT("\r\n"));
	TestTrue(TEXT("the modulus most pieces are a whole number of"), Text.Contains(TEXT("Modulus = 100cm")));
	TestTrue(TEXT("each guess said above its slot"), Text.Contains(TEXT("/// guessed: name; Windows by Win(dow)?")));

	const FAnyMeshes Any;
	const FDreamCityDckResult Result = DreamCity::Dck::Compile(Text, &Any);
	for (const FDreamCityDiagnostic& Diagnostic : Result.Diagnostics)
	{
		AddError(Diagnostic.ToString());
	}
	const FDreamCityKit* Kit = Result.Find(TEXT("@game/kits/K"));
	if (!TestNotNull(TEXT("the kit compiles"), Kit))
	{
		return false;
	}
	TestEqual(TEXT("the walls"), CategoryOf(*Kit, TEXT("Walls")), FString(TEXT("Wall Wall2")));
	TestEqual(TEXT("the windows"), CategoryOf(*Kit, TEXT("Windows")), FString(TEXT("WindowA")));
	TestEqual(TEXT("the doors"), CategoryOf(*Kit, TEXT("Doors")), FString(TEXT("DoorL DoorR")));
	TestEqual(TEXT("no lamp category"), Kit->Categories.Num(), 5);
	const FDreamCityKitSlot* Left = SlotOf(*Kit, TEXT("DoorL"));
	const FDreamCityKitSlot* Right = SlotOf(*Kit, TEXT("DoorR"));
	TestTrue(TEXT("a pair, each the other's mirror image"), Left && Right && Left->bMirrorable && Right->bMirrorable
		&& Left->Tags.Contains(TEXT("pair:DoorR")) && Right->Tags.Contains(TEXT("pair:DoorL")));
	const FDreamCityKitSlot* Tile = SlotOf(*Kit, TEXT("RoofTile"));
	TestTrue(TEXT("a roof tile tiles"), Tile && Tile->bTileable && CategoryOf(*Kit, TEXT("Roofs")) == TEXT("RoofTile"));
	const FDreamCityKitSlot* Inside = SlotOf(*Kit, TEXT("CornerIn"));
	TestTrue(TEXT("an inside corner tagged so"), Inside && Inside->Tags.Contains(TEXT("inside")) && !Inside->Tags.Contains(TEXT("outside")));
	const FDreamCityKitSlot* Lamp = SlotOf(*Kit, TEXT("Lamp"));
	TestTrue(TEXT("a lamp guessed nothing more"), Lamp && !Lamp->bTileable && !Lamp->bMirrorable && Lamp->Tags.IsEmpty());

	// Too few pieces of one measure: no modulus said.
	TestEqual(TEXT("no common measure"), DreamCity::Dck::GuessModulus({ 70.0, 130.0, 210.0 }), 0.0);
	TestEqual(TEXT("within 2%"), DreamCity::Dck::GuessModulus({ 120.0, 241.0, 359.0, 480.0, 60.0 }), 120.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDckImportCitySampleTest, "DreamCity.Grammar.Dck.CitySampleMeshesComeInAsAKitPerCityAndVariant",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDckImportCitySampleTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityDckImportTests;
	const TArray<FString> Meshes = { TEXT("/Game/Building/NY/SM_BLDG_NY_L0_A_CornerEx_01_N1"), TEXT("/Game/Building/NY/SM_BLDG_NY_L0_A_CornerEx_01_N2"),
		TEXT("/Game/Building/NY/SM_BLDG_NY_L1_A_Wall_02_N1"), TEXT("/Game/Building/SF/SM_BLDG_SF_L0_B_Window_01_N1"), TEXT("/Game/Building/SM_Bench") };
	const TArray<FDreamCityImportedKit> Kits = DreamCity::Dck::WriteCitySampleKits(TEXT("@game/kits/CitySample"), Meshes, TEXT("/Game/Building"), TEXT("\r\n"));
	if (!TestEqual(TEXT("a kit per city and variant"), Kits.Num(), 2))
	{
		return false;
	}
	TestEqual(TEXT("named by them, in order"), Kits[0].Kit + TEXT(" ") + Kits[1].Kit, FString(TEXT("@game/kits/CitySample_NY_A @game/kits/CitySample_SF_B")));
	const FAnyMeshes Any;
	const FDreamCityDckResult Result = DreamCity::Dck::Compile(Kits[0].Text, &Any);
	for (const FDreamCityDiagnostic& Diagnostic : Result.Diagnostics)
	{
		AddError(Diagnostic.ToString());
	}
	const FDreamCityKit* Kit = Result.Find(TEXT("@game/kits/CitySample_NY_A"));
	if (!TestNotNull(TEXT("New York's A compiles"), Kit))
	{
		return false;
	}
	TestEqual(TEXT("its finest meshes only"), Kit->Slots.Num(), 2);
	const FDreamCityKitSlot* Corner = SlotOf(*Kit, TEXT("L0_CornerEx_01"));
	TestTrue(TEXT("a corner named by level, part and number, mirrorable, tagged by city and level"), Corner && Corner->bMirrorable
		&& Corner->Tags.Contains(TEXT("city:NY")) && Corner->Tags.Contains(TEXT("level:0")) && Corner->Mesh == TEXT("/Game/Building/NY/SM_BLDG_NY_L0_A_CornerEx_01_N1"));
	TestEqual(TEXT("a category per part"), CategoryOf(*Kit, TEXT("Walls")), FString(TEXT("L1_Wall_02")));
	TestTrue(TEXT("City Sample's licence said"), Kits[0].Text.Contains(TEXT("Unreal Engine projects only")));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
