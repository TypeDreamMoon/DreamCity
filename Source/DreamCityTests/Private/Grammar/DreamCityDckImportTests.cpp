// Copyright DreamMoon. All Rights Reserved.

// Starting a kit from meshes: slot names guessed from mesh names -- prefix, LOD and number parts dropped, PascalCase,
// told apart when they meet -- and the kit written for them, which compiles with the meshes' bounds.

#include "DreamCityDckCompiler.h"
#include "DreamCityDckImport.h"
#include "DreamCityDckPatch.h"
#include "Misc/AutomationTest.h"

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

#endif // WITH_DEV_AUTOMATION_TESTS
