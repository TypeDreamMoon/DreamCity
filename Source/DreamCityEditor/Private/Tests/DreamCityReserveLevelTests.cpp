// Copyright DreamMoon. All Rights Reserved.

// A city's reserves stood in its map as level instances (City.md, Reserves): put in once, found again by their tag and only
// moved, never deleted -- one whose reserve is gone is left standing and said -- and none for a level that is not there.

#include "DreamCityReserves.h"

#include "DreamCityData.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "LevelInstance/LevelInstanceActor.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityReserveLevelTests
{
	TArray<ALevelInstance*> Instances(UWorld& World)
	{
		TArray<ALevelInstance*> Result;
		for (TActorIterator<ALevelInstance> It(&World); It; ++It)
		{
			Result.Add(*It);
		}
		return Result;
	}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityReserveLevelTest, "DreamCity.Editor.Reserves.ALevelInstanceStandsOnEachReservedLotAndIsOnlyEverMoved",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityReserveLevelTest::RunTest(const FString& Parameters)
{
	const FString Token = FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(CreatePackage(*(TEXT("/Temp/DreamCityReserves_") + Token + TEXT("/City"))), TEXT("City"), RF_Transient));
	Data->City = TEXT("Reserved");
	FDreamCityReserve& Home = Data->Reserves.AddDefaulted_GetRef();
	Home.Id = TEXT("HOME");
	Home.Level = FSoftObjectPath(TEXT("/Engine/Maps/Entry.Entry"));
	Home.Transform = FTransform(FRotator(0.0, 30.0, 0.0), FVector(1000.0, 2000.0, 50.0));

	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false, TEXT("ReserveMap"), CreatePackage(*(TEXT("/Temp/DreamCityReserves_") + Token + TEXT("/Map"))));
	GEngine->CreateNewWorldContext(EWorldType::Editor).SetCurrentWorld(World);
	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
		World->GetOutermost()->SetDirtyFlag(false);
	};

	FDreamCityReservesPlaced Placed = DreamCityEditor::PlaceReserves(*World, *Data);
	TestEqual(TEXT("one put in"), Placed.Placed, 1);
	TArray<ALevelInstance*> Standing = Instances(*World);
	if (!TestEqual(TEXT("one level instance"), Standing.Num(), 1))
	{
		return false;
	}
	ALevelInstance* Instance = Standing[0];
	TestTrue(TEXT("tagged for its reserve"), Instance->Tags.Contains(DreamCityEditor::ReserveTag(*Data, TEXT("HOME"))));
	TestTrue(TEXT("where the bake puts it"), Instance->GetActorTransform().Equals(Home.Transform, 0.01));
	TestEqual(TEXT("an instance of its level"), Instance->GetWorldAsset().ToSoftObjectPath(), Home.Level);

	// Again, as it is: nothing done.
	Placed = DreamCityEditor::PlaceReserves(*World, *Data);
	TestTrue(TEXT("again, nothing put in or moved"), Placed.Placed == 0 && Placed.Moved == 0 && Instances(*World).Num() == 1);

	// Its lot moved: the same one moved there.
	Home.Transform = FTransform(FRotator(0.0, 120.0, 0.0), FVector(1500.0, 2500.0, 80.0));
	Placed = DreamCityEditor::PlaceReserves(*World, *Data);
	Standing = Instances(*World);
	TestTrue(TEXT("its lot moved, the same one moved"), Placed.Moved == 1 && Placed.Placed == 0 && Standing.Num() == 1 && Standing[0] == Instance);
	TestTrue(TEXT("to where its lot puts it now"), Instance->GetActorTransform().Equals(Home.Transform, 0.01));

	// A reserve whose level is not there: none stands for it.
	FDreamCityReserve& Lost = Data->Reserves.AddDefaulted_GetRef();
	Lost.Id = TEXT("LOST");
	Lost.Level = FSoftObjectPath(TEXT("/Game/NoSuchLevel_") + Token + TEXT(".NoSuchLevel"));
	Placed = DreamCityEditor::PlaceReserves(*World, *Data);
	TestTrue(TEXT("none for a level not there, said"), Placed.Missing.Contains(TEXT("LOST")) && Instances(*World).Num() == 1);

	// The reserve gone from the city: its level instance stays, said.
	Data->Reserves.Reset();
	Placed = DreamCityEditor::PlaceReserves(*World, *Data);
	TestTrue(TEXT("its reserve gone, it stays where it stands, said"), Placed.Gone.Contains(TEXT("HOME")) && Instances(*World).Num() == 1 && IsValid(Instance)
		&& Instance->GetActorTransform().Equals(Home.Transform, 0.01));
	return true;
}
}

#endif
