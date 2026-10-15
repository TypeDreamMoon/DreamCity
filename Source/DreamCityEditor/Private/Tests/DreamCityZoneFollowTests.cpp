// Copyright DreamMoon. All Rights Reserved.

#include "Components/SplineComponent.h"
#include "DreamCityActor.h"
#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityLayout.h"
#include "DreamCityLevelWatch.h"
#include "DreamCityReevaluation.h"
#include "DreamCityWorldCompile.h"
#include "DreamCityZoneActor.h"
#include "Editor.h"
#include "HAL/FileManager.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "UObject/UnrealType.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityZoneFollowTests
{
	/** What a property edit sends: the object and the property of it that changed, interactive while a slider or a point is dragged. */
	void Edit(UObject& Object, const FName Property, const EPropertyChangeType::Type Type = EPropertyChangeType::ValueSet)
	{
		const FProperty* Changed = FindFProperty<FProperty>(Object.GetClass(), Property);
		FPropertyChangedEvent Event(const_cast<FProperty*>(Changed), Type);
		FCoreUObjectDelegates::OnObjectPropertyChanged.Broadcast(&Object, Event);
	}

	/** Four quarters, a grid in each; Old, which no Where ever chooses, lays no street and builds low. */
	const TCHAR* const QuartersTown = TEXT(R"DCT(city Zoned(Seed = 5)
{
    Boundary = rect(Size = (400m, 300m));

    network {
        Main  = line((-210m, 0m), (210m, 0m), Class = Lane);
        Cross = line((0m, -160m), (0m, 160m), Class = Lane);
        class Lane { Width = 8m; Sidewalk = 2m; }
    }

    district Old {
        Where   = block.x > 500000m;
        Fill    = none;
        Lots    = subdivide(Frontage = 6m .. 9m, MaxDepth = 14m);
        Height  = 6m .. 8m;
    }

    district Town {
        Fill    = grid(Cell = (60m, 40m), Class = Lane);
        Lots    = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
        Height  = 10m .. 14m;
    }
}
)DCT");

	/** How many of a compiled city's lots are in the district. */
	int32 LotsIn(const UDreamCityData& Data, const TCHAR* District)
	{
		const FDreamCityId Id = DreamCity::DistrictId(DreamCity::CityId(Data.City), District);
		int32 Count = 0;
		for (const FDreamCityLot& Lot : Data.Lots)
		{
			Count += Lot.District == Id ? 1 : 0;
		}
		return Count;
	}
}

using namespace DreamCityZoneFollowTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityZoneFollowTest, "DreamCity.Editor.LevelEdits.AZoneMarksTheCitiesItBelongsToAndTheyAreMadeOncePerFrame",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityZoneFollowTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Reevaluation;
	const bool bInstalledWatch = DreamCityEditor::RegisterLevelWatch();
	ON_SCOPE_EXIT { if (bInstalledWatch) { DreamCityEditor::UnregisterLevelWatch(); } };
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	if (!TestNotNull(TEXT("an editor world"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	TArray<ADreamCityActor*> Made;
	TFunction<void(ADreamCityActor&)> Previous = SetHandler([&Made](ADreamCityActor& Actor) { Made.Add(&Actor); });
	ON_SCOPE_EXIT { Flush(); SetHandler(MoveTemp(Previous)); };

	// Cities that have been compiled -- one drawn as a preview, one baked into cells, one that does not follow its level --
	// and one never compiled.
	const auto Compiled = []() { return NewObject<UDreamCityData>(); };
	ADreamCityActor* Alpha = World->SpawnActor<ADreamCityActor>();
	Alpha->City = Compiled();
	ADreamCityActor* Baked = World->SpawnActor<ADreamCityActor>();
	Baked->City = Compiled();
	Baked->bPreview = false;
	ADreamCityActor* Still = World->SpawnActor<ADreamCityActor>();
	Still->City = Compiled();
	Still->bRemakeWhenLevelChanges = false;
	ADreamCityActor* Beta = World->SpawnActor<ADreamCityActor>();
	Beta->City = Compiled();
	ADreamCityActor* Unbuilt = World->SpawnActor<ADreamCityActor>();
	Flush();
	Made.Reset();
	const auto Remade = [&Made]()
	{
		const int32 Count = Flush();
		TSet<ADreamCityActor*> Set(Made);
		Made.Reset();
		return TPair<int32, TSet<ADreamCityActor*>>(Count, Set);
	};

	// Drawn, a zone names no city, and so is for the city actors of its own level: every one that follows it and has been compiled.
	ADreamCityZoneActor* Zone = World->SpawnActor<ADreamCityZoneActor>();
	TPair<int32, TSet<ADreamCityActor*>> Result = Remade();
	TestTrue(TEXT("a zone drawn marks every city of its level that follows it"), Result.Key == 3 && Result.Value.Contains(Alpha) && Result.Value.Contains(Baked) && Result.Value.Contains(Beta));
	TestFalse(TEXT("not the one that follows nothing, nor the one never compiled"), Result.Value.Contains(Still) || Result.Value.Contains(Unbuilt));

	// Given a city, it is for that one alone; the cities it was for are made again once more, as they have lost a zone.
	Zone->City = Alpha;
	Edit(*Zone, GET_MEMBER_NAME_CHECKED(ADreamCityZoneActor, City));
	Result = Remade();
	TestTrue(TEXT("given another city, it makes the ones it leaves as well"), Result.Key == 3 && Result.Value.Contains(Beta) && Result.Value.Contains(Baked) && Result.Value.Contains(Alpha));
	Edit(*Zone, GET_MEMBER_NAME_CHECKED(ADreamCityZoneActor, Priority));
	Result = Remade();
	TestTrue(TEXT("and after that, the one it is for alone"), Result.Key == 1 && Result.Value.Contains(Alpha));

	// Moved, reshaped, ruled differently: the same, while a drag marks only a city drawn as a preview.
	Zone->SetActorLocation(FVector(500.0, 0.0, 0.0));
	GEngine->OnActorMoving().Broadcast(Zone);
	Result = Remade();
	TestTrue(TEXT("a zone being dragged marks the previewed city it is for"), Result.Key == 1 && Result.Value.Contains(Alpha));
	GEngine->OnActorMoved().Broadcast(Zone);
	TestEqual(TEXT("dropped, it marks it again"), Remade().Key, 1);

	Edit(*Zone->Spline, GET_MEMBER_NAME_CHECKED(USplineComponent, bDrawDebug), EPropertyChangeType::Interactive);
	TestEqual(TEXT("a point of its spline dragged"), Remade().Key, 1);
	Edit(*Zone->Spline, GET_MEMBER_NAME_CHECKED(USplineComponent, bDrawDebug));
	TestEqual(TEXT("a point let go of"), Remade().Key, 1);
	Edit(*Zone, GET_MEMBER_NAME_CHECKED(ADreamCityZoneActor, Rules), EPropertyChangeType::Interactive);
	TestEqual(TEXT("a rule dragged on a slider"), Remade().Key, 1);
	Edit(*Zone, GET_MEMBER_NAME_CHECKED(ADreamCityZoneActor, Priority));
	TestEqual(TEXT("a priority changed"), Remade().Key, 1);

	// However many edits one frame holds, a city is made once.
	for (int32 Each = 0; Each < 5; ++Each)
	{
		Edit(*Zone, GET_MEMBER_NAME_CHECKED(ADreamCityZoneActor, Rules), EPropertyChangeType::Interactive);
		GEngine->OnActorMoving().Broadcast(Zone);
	}
	TestEqual(TEXT("five edits in a frame make one city once"), NumDirty(), 1);
	TestEqual(TEXT("made once at the end of it"), Remade().Key, 1);

	// Its label is its place in the order of two zones of one priority.
	Zone->SetActorLabel(TEXT("Renamed"));
	TestEqual(TEXT("renamed"), Remade().Key, 1);

	// An undo or a redo may put anything back.
	Zone->PostEditUndo();
	TestEqual(TEXT("undone"), Remade().Key, 1);
	Zone->PostEditUndo(TSharedPtr<ITransactionObjectAnnotation>());
	TestEqual(TEXT("undone the way an actor with an annotation is"), Remade().Key, 1);

	// A city baked into cells waits for the end of a drag.
	Zone->City = Baked;
	Edit(*Zone, GET_MEMBER_NAME_CHECKED(ADreamCityZoneActor, City));
	Result = Remade();
	TestTrue(TEXT("given the baked city, the previewed one it leaves is made again as well"), Result.Key == 2 && Result.Value.Contains(Baked) && Result.Value.Contains(Alpha));
	GEngine->OnActorMoving().Broadcast(Zone);
	TestEqual(TEXT("a zone for it dragged marks nothing"), Remade().Key, 0);
	GEngine->OnActorMoved().Broadcast(Zone);
	Result = Remade();
	TestTrue(TEXT("dropped, it marks the baked city"), Result.Key == 1 && Result.Value.Contains(Baked));

	// Taken away, it marks the city it was for.
	GEngine->OnLevelActorDeleted().Broadcast(Zone);
	World->DestroyActor(Zone);
	Result = Remade();
	TestTrue(TEXT("deleted: the city it was for"), Result.Key == 1 && Result.Value.Contains(Baked));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityZoneRemakeTest, "DreamCity.Editor.LevelEdits.ACityDrawnAsAPreviewFollowsAZoneDrawnReshapedAndDeleted",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityZoneRemakeTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Reevaluation;
	const bool bInstalledWatch = DreamCityEditor::RegisterLevelWatch();
	ON_SCOPE_EXIT { if (bInstalledWatch) { DreamCityEditor::UnregisterLevelWatch(); } };
	const FString File = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("DreamCity/Tests/ZoneFollow.dct"));
	ON_SCOPE_EXIT { IFileManager::Get().Delete(*File); };
	if (!TestTrue(TEXT("the city is written"), FFileHelper::SaveStringToFile(FString(QuartersTown), *File)))
	{
		return false;
	}
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	if (!TestNotNull(TEXT("an editor world"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT { Flush(); World->DestroyWorld(false); };

	// The editor module's own handler makes the city again: compiled quietly, as when a spline is dragged.
	ADreamCityActor* City = World->SpawnActor<ADreamCityActor>();
	City->Source = File;
	Flush();
	if (!TestTrue(TEXT("the city compiles"), DreamCityEditor::CompileActor(*City, true)) || !TestNotNull(TEXT("and has its asset"), City->City.Get()))
	{
		return false;
	}
	const int32 Revision = City->City->Revision;
	const int32 Lots = City->City->Lots.Num();
	TestEqual(TEXT("no lot is Old's without a zone"), LotsIn(*City->City, TEXT("Old")), 0);

	// Drawn and ruled in one frame, a zone makes the city again once, with its rules.
	ADreamCityZoneActor* Zone = World->SpawnActor<ADreamCityZoneActor>();
	Zone->Spline->ClearSplinePoints(false);
	for (const FVector& Corner : { FVector(200, 200, 0), FVector(20500, 200, 0), FVector(20500, 15500, 0), FVector(200, 15500, 0) })
	{
		Zone->Spline->AddSplinePoint(Corner, ESplineCoordinateSpace::World, false);
	}
	for (int32 Index = 0; Index < 4; ++Index)
	{
		Zone->Spline->SetSplinePointType(Index, ESplinePointType::Linear, false);
	}
	Zone->Spline->UpdateSpline();
	Zone->Rules.bDistrict = true;
	Zone->Rules.District = TEXT("Old");
	Edit(*Zone, GET_MEMBER_NAME_CHECKED(ADreamCityZoneActor, Rules));
	TestEqual(TEXT("one city to make"), NumDirty(), 1);
	TestEqual(TEXT("made at the end of the frame"), Flush(), 1);
	TestEqual(TEXT("baked once more"), City->City->Revision, Revision + 1);
	TestTrue(TEXT("the zone can pick its district from the ones the compile found, in the order the .dct declares them"),
		DreamCityEditor::DistrictsFor(*Zone) == TArray<FName>{ TEXT("Old"), TEXT("Town") });
	const int32 InZone = LotsIn(*City->City, TEXT("Old"));
	TestTrue(FString::Printf(TEXT("the lots of the quarter are Old's now (%d of %d)"), InZone, City->City->Lots.Num()), InZone > 0 && InZone < City->City->Lots.Num());

	// A corner dragged in from the quarter's edge takes blocks out of the zone: the city follows each frame of the drag.
	Zone->Spline->SetLocationAtSplinePoint(2, FVector(8000.0, 8000.0, 0.0), ESplineCoordinateSpace::World, true);
	Edit(*Zone->Spline, GET_MEMBER_NAME_CHECKED(USplineComponent, bDrawDebug), EPropertyChangeType::Interactive);
	TestEqual(TEXT("a point dragged: the previewed city is made"), Flush(), 1);
	TestTrue(TEXT("and its lots are not the ones it had"), LotsIn(*City->City, TEXT("Old")) != InZone);

	// Deleted, the zone leaves the city as it was.
	GEngine->OnLevelActorDeleted().Broadcast(Zone);
	World->DestroyActor(Zone);
	TestEqual(TEXT("deleted: made again"), Flush(), 1);
	TestEqual(TEXT("no lot is Old's again"), LotsIn(*City->City, TEXT("Old")), 0);
	TestEqual(TEXT("and the city has the lots it had"), City->City->Lots.Num(), Lots);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
