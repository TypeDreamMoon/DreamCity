// Copyright DreamMoon. All Rights Reserved.

// A baked cell keeps where it draws each of its pieces that is used (ADreamCityCellActor::Items): each found by its identity
// among the city's items, at the instance that draws it; and a cell whose pieces are as they were is baked again where its
// pieces are used otherwise now.

#include "DreamCityCellActor.h"
#include "DreamCityCellBake.h"
#include "DreamCityData.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "DreamCityFixtureFiles.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "PackageTools.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UObjectIterator.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityCellItemsTests
{
	ADreamCityCellActor* CellAt(UWorld& World, const FIntPoint& At)
	{
		for (TActorIterator<ADreamCityCellActor> It(&World); It; ++It)
		{
			if (It->Cell == At)
			{
				return *It;
			}
		}
		return nullptr;
	}

	/** The city's items: Used of its boxes, each where it is drawn, by cell. */
	void Use(UDreamCityData& Data, const TConstArrayView<int32> Used)
	{
		Data.Interaction.Reset();
		FDreamCityInteractionTemplate& Template = Data.Interaction.Templates.AddDefaulted_GetRef();
		Template.Interaction.React.bSaid = true;
		const FDreamCityInstanceGroup& Boxes = Data.Instances[0];
		FDreamCityInteractionItems& Items = Data.Interaction.Items;
		for (const int32 Index : Used)
		{
			Items.Pieces.Add(Boxes.Instances[Index]);
			Items.Locations.Add(FVector3f(Boxes.Transforms[Index].GetLocation()));
			Items.Rotations.Add(FQuat4f::Identity);
			Items.Scales.Add(FVector3f::OneVector);
			Items.Templates.Add(0);
			Items.Flags.Add(DreamCity::Interaction::ItemFlags::Reacts);
			Items.Owners.Add(Boxes.Lots[Index]);
			Items.FirstLinks.Add(INDEX_NONE);
			Items.LinkCounts.Add(0);
		}
		DreamCity::Interaction::SortIntoCells(Items);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCellItemsTest, "DreamCity.Interact.Cells.ACellKeepsWhereItDrawsEachOfItsPiecesThatIsUsed",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityCellItemsTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityCellItemsTests;
	const FString Token = FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const FString Mount = TEXT("/DreamCityCellItems_") + Token + TEXT("/");
	const FString Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DreamCityTests/CellItems") / Token) + TEXT("/");
	IFileManager::Get().MakeDirectory(*Directory, true);
	FPackageName::RegisterMountPoint(Mount, Directory);
	TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(CreatePackage(*(Mount + TEXT("City"))), TEXT("City"), RF_Public | RF_Standalone));
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false, TEXT("Map"), CreatePackage(*(Mount + TEXT("Map"))));
	GEngine->CreateNewWorldContext(EWorldType::Editor).SetCurrentWorld(World);
	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
		World->GetOutermost()->SetDirtyFlag(false);
		Data.Reset();
		TArray<UPackage*> Packages;
		for (TObjectIterator<UPackage> It; It; ++It)
		{
			if (It->GetName().StartsWith(Mount))
			{
				It->SetDirtyFlag(false);
				Packages.Add(*It);
			}
		}
		UPackageTools::FUnloadPackageParams Unload(Packages);
		Unload.bUnloadDirtyPackages = true;
		Unload.bResetTransBuffer = false;
		UPackageTools::UnloadPackages(Unload);
		FPackageName::UnRegisterMountPoint(Mount, Directory);
		TestTrue(TEXT("removed the exact private fixture directory"), DreamCityEditorTests::DeleteFixtureDirectory(Directory));
	};

	// Two cells of 10 m: two boxes in the first, the first of them used; one in the second, used.
	Data->City = TEXT("CellItems");
	FDreamCityInstanceGroup& Boxes = Data->Instances.AddDefaulted_GetRef();
	Boxes.Transforms = { FTransform(FVector(300, 600, 0)), FTransform(FVector(600, 600, 0)), FTransform(FVector(1500, 600, 0)) };
	Boxes.Instances = { FDreamCityId(EDreamCityIdKind::Instance, 1), FDreamCityId(EDreamCityIdKind::Instance, 2), FDreamCityId(EDreamCityIdKind::Instance, 3) };
	Boxes.Lots = { FDreamCityId(EDreamCityIdKind::Lot, 1), FDreamCityId(EDreamCityIdKind::Lot, 1), FDreamCityId(EDreamCityIdKind::Lot, 2) };
	Use(*Data, { 0, 2 });
	FDreamCityBakeOptions Options;
	Options.CellSize = 1000.0;
	const auto Bake = [&World, &Data, &Options]()
	{
		FDreamCityBakeResult Result;
		DreamCityEditor::BakeCells(*World, *Data, Options, Result);
		return Result;
	};
	Bake();
	ADreamCityCellActor* Left = CellAt(*World, FIntPoint(0, 0));
	ADreamCityCellActor* Right = CellAt(*World, FIntPoint(1, 0));
	if (!TestNotNull(TEXT("the first cell"), Left) || !TestNotNull(TEXT("the second cell"), Right))
	{
		return false;
	}
	// Each cell finds its city by the name it keeps of it -- what it tells the interaction it draws for, in a game.
	TestTrue(TEXT("the first cell finds its city loaded"), Left->GetLoadedCity() == Data.Get());
	TestTrue(TEXT("the second cell finds its city loaded"), Right->GetLoadedCity() == Data.Get());
	// Each cell's used pieces where it draws them: found by identity, drawn by the instance at the item's transform.
	const TMap<FDreamCityId, int32> ItemOf = DreamCity::Interaction::ItemsByPiece(Data->Interaction);
	for (const ADreamCityCellActor* Cell : { Left, Right })
	{
		TestEqual(FString::Printf(TEXT("cell %s keeps one used piece"), *Cell->Cell.ToString()), Cell->Items.Num(), 1);
		for (const FDreamCityCellItem& Used : Cell->Items)
		{
			const TArray<FDreamCityCellPieces>& Groups = Used.bStreet ? Cell->StreetPieces : Cell->Pieces;
			const int32* Item = ItemOf.Find(Used.Piece);
			if (!TestNotNull(TEXT("an item of the city's"), Item) || !TestTrue(TEXT("drawn where it says"), Groups.IsValidIndex(Used.Group)
				&& Groups[Used.Group].Instances.IsValidIndex(Used.Instance) && Groups[Used.Group].Component))
			{
				continue;
			}
			TestEqual(TEXT("by the piece it is"), Groups[Used.Group].Instances[Used.Instance], Used.Piece);
			FTransform Drawn;
			Groups[Used.Group].Component->GetInstanceTransform(Used.Instance, Drawn, /*bWorldSpace=*/true);
			TestTrue(TEXT("at the instance that draws it, where the item stands"), Drawn.GetLocation().Equals(FVector(Data->Interaction.Items.Locations[*Item]), 0.01));
		}
	}
	TestTrue(TEXT("the first cell's used piece is its first box"), Left->Items.Num() == 1 && Left->Items[0].Piece == FDreamCityId(EDreamCityIdKind::Instance, 1));

	// The second box used instead of the third: the pieces as they were, the cells baked again for what is used of them.
	Use(*Data, { 1 });
	const FDreamCityBakeResult Again = Bake();
	TestEqual(TEXT("both cells baked again for what of them is used"), Again.Unchanged, 0);
	// It reacts: drawn apart from the box beside it, the one instance of a mesh of pieces that move.
	TestTrue(TEXT("the first cell's used piece is now its second box"), Left->Items.Num() == 1 && Left->Items[0].Piece == FDreamCityId(EDreamCityIdKind::Instance, 2)
		&& Left->Pieces.IsValidIndex(Left->Items[0].Group) && Left->Pieces[Left->Items[0].Group].bMoves && Left->Items[0].Instance == 0);
	TestTrue(TEXT("drawn apart, movable and no part of the navigation"), Left->Pieces.IsValidIndex(Left->Items[0].Group)
		&& Left->Pieces[Left->Items[0].Group].Component->Mobility == EComponentMobility::Movable
		&& !Left->Pieces[Left->Items[0].Group].Component->CanEverAffectNavigation());
	TestTrue(TEXT("the box beside it with the rest, as it was"), Left->Pieces.ContainsByPredicate([](const FDreamCityCellPieces& Each)
	{
		return !Each.bMoves && Each.Instances == TArray<FDreamCityId>{ FDreamCityId(EDreamCityIdKind::Instance, 1) } && Each.Component->Mobility == EComponentMobility::Static;
	}));
	TestEqual(TEXT("the second cell's none"), Right->Items.Num(), 0);
	const FDreamCityBakeResult Same = Bake();
	TestEqual(TEXT("baked the same again, both left alone"), Same.Unchanged, 2);
	return true;
}

#endif
