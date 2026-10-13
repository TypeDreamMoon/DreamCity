// Copyright DreamMoon. All Rights Reserved.

#include "Components/PrimitiveComponent.h"
#include "DreamCityActor.h"
#include "DreamCityCellActor.h"
#include "DreamCityCellBake.h"
#include "DreamCityData.h"
#include "DreamCityPreviewGuard.h"
#include "Engine/World.h"
#include "IMessageLogListing.h"
#include "MessageLogModule.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPreviewDetailsTest, "DreamCity.Editor.Preview.TickingPreviewInTheDetailsPanelIsRefusedForABakedCity",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityPreviewDetailsTest::RunTest(const FString& Parameters)
{
	const bool bInstalledGuard = DreamCityEditor::RegisterPreviewGuard();
	ON_SCOPE_EXIT { if (bInstalledGuard) { DreamCityEditor::UnregisterPreviewGuard(); } };
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	if (!TestNotNull(TEXT("a test world"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT { World->DestroyWorld(false); };

	const TStrongObjectPtr<UDreamCityData> Baked(NewObject<UDreamCityData>(CreatePackage(TEXT("/Temp/DreamCity/PreviewGuard/Baked")), TEXT("Baked"), RF_Transient));
	const TStrongObjectPtr<UDreamCityData> Fresh(NewObject<UDreamCityData>(CreatePackage(TEXT("/Temp/DreamCity/PreviewGuard/Fresh")), TEXT("Fresh"), RF_Transient));
	// Something to draw: a preview draws squares of what the city holds, and an empty city holds none.
	FDreamCitySurfaceMesh& Ground = Fresh->Surfaces.AddDefaulted_GetRef();
	Ground.Positions = { FVector3f(0, 0, 0), FVector3f(1000, 0, 0), FVector3f(0, 1000, 0) };
	Ground.UVs = { FVector2f::ZeroVector, FVector2f(1000, 0), FVector2f(0, 1000) };
	Ground.Indices = { 0, 1, 2 };
	ADreamCityCellActor* Cell = World->SpawnActor<ADreamCityCellActor>();
	if (!TestNotNull(TEXT("the baked city's cell"), Cell))
	{
		return false;
	}
	Cell->City = Baked->GetOutermost()->GetName();

	ADreamCityActor* Actor = World->SpawnActor<ADreamCityActor>();
	if (!TestNotNull(TEXT("a city actor"), Actor))
	{
		return false;
	}
	Actor->bPreview = false;
	IMessageLogListing& Log = *FModuleManager::LoadModuleChecked<FMessageLogModule>(TEXT("MessageLog")).GetLogListing(TEXT("DreamCity"));
	FProperty* const Preview = FindFProperty<FProperty>(ADreamCityActor::StaticClass(), GET_MEMBER_NAME_CHECKED(ADreamCityActor, bPreview));
	FProperty* const CityProperty = FindFProperty<FProperty>(ADreamCityActor::StaticClass(), GET_MEMBER_NAME_CHECKED(ADreamCityActor, City));
	if (!TestTrue(TEXT("the properties"), Preview && CityProperty))
	{
		return false;
	}

	// What the Details panel does to a checkbox: PreEditChange, the new value, PostEditChangeProperty.
	const auto Tick = [Actor, Preview]()
	{
		Actor->PreEditChange(Preview);
		Actor->bPreview = true;
		FPropertyChangedEvent Event(Preview);
		Actor->PostEditChangeProperty(Event);
	};
	const auto Assign = [Actor, CityProperty](UDreamCityData* Data)
	{
		Actor->PreEditChange(CityProperty);
		Actor->City = Data;
		FPropertyChangedEvent Event(CityProperty);
		Actor->PostEditChangeProperty(Event);
	};

	// A city with baked cells in the level is not drawn on top of them.
	Log.ClearMessages();
	Actor->City = Baked.Get();
	Tick();
	TestFalse(TEXT("the preview is turned off again"), Actor->bPreview);
	TInlineComponentArray<UPrimitiveComponent*> Drawn;
	Actor->GetComponents(Drawn);
	TestEqual(TEXT("and nothing is drawn"), Drawn.Num(), 0);
	const FString Said = Log.GetAllMessagesAsString();
	TestTrue(TEXT("the Dream City log says why"), Said.Contains(TEXT("baked cells")) && Said.Contains(Cell->City));
	TestTrue(TEXT("the cell is as it was"), IsValid(Cell) && Cell->City == Baked->GetOutermost()->GetName());

	// Another city's cells do not block it, and it is not told off.
	Log.ClearMessages();
	Actor->City = Fresh.Get();
	Tick();
	TestTrue(TEXT("a city without cells is previewed"), Actor->bPreview);
	Actor->GetComponents(Drawn);
	TestTrue(TEXT("and drawn"), Drawn.Num() > 0);
	TestTrue(TEXT("with nothing said"), Log.GetAllMessagesAsString().IsEmpty());

	// Giving a previewing actor a baked city turns the preview off the same way.
	Assign(Baked.Get());
	TestFalse(TEXT("a baked city assigned to a previewing actor is not drawn"), Actor->bPreview);
	TestTrue(TEXT("and the log says why"), Log.GetAllMessagesAsString().Contains(TEXT("baked cells")));

	// An edit of something else leaves the preview as it was.
	Actor->City = Fresh.Get();
	Tick();
	FPropertyChangedEvent Other(FindFProperty<FProperty>(ADreamCityActor::StaticClass(), GET_MEMBER_NAME_CHECKED(ADreamCityActor, bRemakeWhenSourcesChange)));
	Actor->PostEditChangeProperty(Other);
	TestTrue(TEXT("other properties are not looked at"), Actor->bPreview);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
