// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityCellActor.h"
#include "DreamCityCellBake.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPreviewGuardTest, "DreamCity.Editor.Preview.ExistingCellsRejectPreviewWithoutChangingThem",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityPreviewGuardTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	if (!TestNotNull(TEXT("a test world"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	const FString CityPath = TEXT("/Game/DreamCity/PreviewGuard");
	FString Error;
	TestTrue(TEXT("a fresh map accepts preview"), DreamCityEditor::CanPreviewCity(*World, CityPath, Error));
	TestTrue(TEXT("no reason to reject a fresh map"), Error.IsEmpty());

	ADreamCityCellActor* Other = World->SpawnActor<ADreamCityCellActor>();
	if (!TestNotNull(TEXT("another city's cell"), Other))
	{
		return false;
	}
	Other->City = CityPath + TEXT("Other");
	TestTrue(TEXT("another city's baked cells do not block preview"), DreamCityEditor::CanPreviewCity(*World, CityPath, Error));

	ADreamCityCellActor* Existing = World->SpawnActor<ADreamCityCellActor>();
	if (!TestNotNull(TEXT("the target city's cell"), Existing))
	{
		return false;
	}
	Existing->City = CityPath;
	Existing->Cell = FIntPoint(3, 5);
	{
		// A partitioned world reads the city from the descriptor, without loading the cell.
		FPropertyPairsMap Properties;
		Existing->GetActorDescProperties(Properties);
		FName Named;
		TestTrue(TEXT("the cell's descriptor names its city"), Properties.GetProperty(DreamCity::CityActorDescProperty(), &Named) && Named.ToString() == CityPath);
		ADreamCityLotActor* Lot = World->SpawnActor<ADreamCityLotActor>();
		if (TestNotNull(TEXT("a detached lot"), Lot))
		{
			Lot->City = CityPath;
			FPropertyPairsMap LotProperties;
			Lot->GetActorDescProperties(LotProperties);
			TestTrue(TEXT("a lot's descriptor names its city too"), LotProperties.GetProperty(DreamCity::CityActorDescProperty(), &Named) && Named.ToString() == CityPath);
		}
	}
	FDreamCityCellPieces& Pieces = Existing->Pieces.AddDefaulted_GetRef();
	Pieces.Instances.Add(FDreamCityId(EDreamCityIdKind::Instance, 7));
	Pieces.Baked.Add(FTransform(FVector(10, 20, 30)));
	Existing->SetActorLocation(FVector(50, 60, 70));
	const TArray<FDreamCityId> BeforeIds = Pieces.Instances;
	const TArray<FTransform> BeforeBaked = Pieces.Baked;
	TestFalse(TEXT("an already baked city cannot switch to preview"), DreamCityEditor::CanPreviewCity(*World, CityPath, Error));
	TestTrue(TEXT("the rejection identifies the target city"), Error.Contains(CityPath));
	TestTrue(TEXT("the rejection explains the baked-cell conflict"), Error.Contains(TEXT("baked cells")));
	TestTrue(TEXT("the cell still exists"), IsValid(Existing) && !Existing->IsActorBeingDestroyed());
	TestEqual(TEXT("its location is unchanged"), Existing->GetActorLocation(), FVector(50, 60, 70));
	TestEqual(TEXT("its cell coordinate is unchanged"), Existing->Cell, FIntPoint(3, 5));
	TestEqual(TEXT("piece identities are unchanged"), Existing->Pieces[0].Instances, BeforeIds);
	TestTrue(TEXT("the saved transforms are unchanged"), Existing->Pieces[0].Baked.Num() == 1 && Existing->Pieces[0].Baked[0].Equals(BeforeBaked[0]));
	TestEqual(TEXT("the other city is unchanged"), Other->City, CityPath + TEXT("Other"));
	TestTrue(TEXT("a different target still accepts preview"), DreamCityEditor::CanPreviewCity(*World, TEXT("/Game/DreamCity/Fresh"), Error));
	TestTrue(TEXT("success clears an earlier error"), Error.IsEmpty());
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
