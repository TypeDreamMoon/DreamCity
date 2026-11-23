// Copyright DreamMoon. All Rights Reserved.

// A drawn road's identity through each way the editor copies it. Pasted (Ctrl+C, Ctrl+V), duplicated (Ctrl+D, an Alt
// drag -- both copy and paste text) or duplicated by code, a road is a new road; in a map duplicated or saved under
// another name, and in play-in-editor, it is the same road, so what a city hangs off it is the same, and so is what the
// city calls it.

#include "Components/SplineComponent.h"
#include "DreamCityDctCompiler.h"
#include "DreamCityLevelSplines.h"
#include "DreamCitySplineActor.h"
#include "Editor.h"
#include "Editor/UnrealEdEngine.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UnrealEdGlobals.h"
#include "UObject/Package.h"
#include "UObject/UnrealType.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityRoadCopyTests
{
	const TCHAR* const OneRoad = TEXT(R"DCT(city Copied(Seed = 1)
{
    Boundary = rect(Size = (400m, 400m), Center = (0m, 0m));

    network {
        A = spline("Island/A", Class = Road);
        class Road { Width = 10m; Sidewalk = 2m; }
    }

    district All {
        Fill = none;
        Lots = whole;
    }
}
)DCT");

	ADreamCitySplineActor* DrawRoad(UWorld& World)
	{
		ADreamCitySplineActor* Road = World.SpawnActor<ADreamCitySplineActor>();
		Road->SetActorLabel(TEXT("A"));
		Road->SetFolderPath(TEXT("Island"));
		Road->Spline->ClearSplinePoints(false);
		Road->Spline->AddSplinePoint(FVector(-15000.0, 0.0, 0.0), ESplineCoordinateSpace::World, false);
		Road->Spline->AddSplinePoint(FVector(15000.0, 0.0, 0.0), ESplineCoordinateSpace::World, false);
		Road->Spline->SetSplinePointType(0, ESplinePointType::Linear, false);
		Road->Spline->SetSplinePointType(1, ESplinePointType::Linear, false);
		Road->Spline->UpdateSpline();
		return Road;
	}

	TArray<ADreamCitySplineActor*> RoadsOf(const UWorld& World)
	{
		TArray<ADreamCitySplineActor*> Roads;
		for (AActor* Actor : World.PersistentLevel->Actors)
		{
			if (ADreamCitySplineActor* Road = Cast<ADreamCitySplineActor>(Actor); Road && IsValid(Road))
			{
				Roads.Add(Road);
			}
		}
		return Roads;
	}

	/** The sources of what a city draws from the world -- the boundary and the road -- what its blocks and lots hang off;
	 *  none where it does not compile. */
	TArray<FGuid> SourcesIn(FAutomationTestBase& Test, const UWorld& World)
	{
		const FDreamCityLevelSplines Level(World);
		const FDreamCityDctResult Result = DreamCity::Dct::Compile(OneRoad, &Level);
		for (const FDreamCityDiagnostic& Diagnostic : Result.Diagnostics)
		{
			Test.AddInfo(Diagnostic.ToString());
		}
		TArray<FGuid> Sources;
		for (const FDreamCityRoad& Road : Result.HasErrors() ? TArray<FDreamCityRoad>() : Result.City.Roads)
		{
			Sources.Add(Road.Source);
		}
		return Sources;
	}

	/** What a city calls what it draws from the world, as messages and tools name them. */
	TArray<FString> NamesIn(const UWorld& World)
	{
		const FDreamCityLevelSplines Level(World);
		const FDreamCityDctResult Result = DreamCity::Dct::Compile(OneRoad, &Level);
		TArray<FString> Names;
		Result.City.DrawnNames.GenerateValueArray(Names);
		Names.Sort();
		return Names;
	}

	/** Gets rid of an actor made by a duplicate that put it in no level's list. */
	void Discard(ADreamCitySplineActor& Actor)
	{
		if (UDreamCitySourceRegistry* Registry = Actor.GetWorld() ? Actor.GetWorld()->GetSubsystem<UDreamCitySourceRegistry>() : nullptr)
		{
			Registry->Unregister(Actor);
		}
		Actor.MarkAsGarbage();
	}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoadPasteTest, "DreamCity.Editor.RoadCopies.APastedOrDuplicatedRoadIsANewRoad",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoadPasteTest::RunTest(const FString& Parameters)
{
	if (!TestNotNull(TEXT("the editor copies and pastes"), GUnrealEd))
	{
		return false;
	}
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	ON_SCOPE_EXIT { GEditor->SelectNone(false, true); World->DestroyWorld(false); };
	UDreamCitySourceRegistry* Registry = World->GetSubsystem<UDreamCitySourceRegistry>();
	ADreamCitySplineActor* Road = DrawRoad(*World);
	const FGuid Id = Road->SourceId;
	if (!TestTrue(TEXT("a road drawn is given an id"), Id.IsValid()) || !TestNotNull(TEXT("the world keeps a registry"), Registry))
	{
		return false;
	}

	FString Copied;
	GUnrealEd->CopyActors({ Road }, World, &Copied);
	TestTrue(TEXT("Ctrl+C copies the road"), Copied.Contains(ADreamCitySplineActor::StaticClass()->GetName()));
	TestFalse(TEXT("but not its id"), Copied.Contains(GET_MEMBER_NAME_STRING_CHECKED(ADreamCitySplineActor, SourceId)));

	// Ctrl+V pastes; Ctrl+D and an Alt drag copy and paste the same way, as a "move".
	for (const bool bDuplicate : { false, true })
	{
		const TCHAR* const How = bDuplicate ? TEXT("duplicated (Ctrl+D, Alt drag)") : TEXT("pasted (Ctrl+V)");
		TArray<AActor*> Pasted;
		GUnrealEd->PasteActors(Pasted, World, FVector(0.0, 1000.0, 0.0), bDuplicate, /*bWarnIfHidden*/ false, &Copied);
		ADreamCitySplineActor* Copy = Pasted.Num() == 1 ? Cast<ADreamCitySplineActor>(Pasted[0]) : nullptr;
		if (!TestNotNull(FString::Printf(TEXT("a road %s"), How), Copy))
		{
			continue;
		}
		TestTrue(FString::Printf(TEXT("a road %s is given an id"), How), Copy->SourceId.IsValid());
		TestNotEqual(FString::Printf(TEXT("a road %s is a new road"), How), Copy->SourceId, Id);
		TestTrue(FString::Printf(TEXT("and once a road is %s, the original keeps its id"), How), Road->SourceId == Id && Registry->Find(Id) == TArray<ADreamCitySplineActor*>{ Road });
		World->DestroyActor(Copy);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoadDuplicateTest, "DreamCity.Editor.RoadCopies.ARoadDuplicatedByCodeIsANewRoadAndInPlayTheSameRoad",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoadDuplicateTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	UDreamCitySourceRegistry* Registry = World->GetSubsystem<UDreamCitySourceRegistry>();
	ADreamCitySplineActor* Road = DrawRoad(*World);
	const FGuid Id = Road->SourceId;
	if (!TestNotNull(TEXT("the world keeps a registry"), Registry))
	{
		return false;
	}
	int32 Said = 0;
	const FDelegateHandle Listening = UDreamCitySourceRegistry::OnIssued.AddLambda([&Said](ADreamCitySplineActor&, const FGuid&) { ++Said; });
	ON_SCOPE_EXIT { UDreamCitySourceRegistry::OnIssued.Remove(Listening); };

	// An actor duplicated by code, as a tool might.
	ADreamCitySplineActor* Copy = Cast<ADreamCitySplineActor>(StaticDuplicateObject(Road, Road->GetLevel()));
	if (TestNotNull(TEXT("a road duplicated by code"), Copy))
	{
		TestFalse(TEXT("a road duplicated by code comes without the id"), Copy->SourceId.IsValid());
		Registry->Register(*Copy);
		TestTrue(TEXT("and is given its own when it registers"), Copy->SourceId.IsValid() && Copy->SourceId != Id);
		TestEqual(TEXT("which is said, as for any copy"), Said, 1);
		Discard(*Copy);
	}

	// Play-in-editor duplicates the world for play: a road there stands for the same road.
	FObjectDuplicationParameters ForPlay = InitStaticDuplicateObjectParams(Road, Road->GetLevel(), NAME_None, RF_AllFlags, nullptr, EDuplicateMode::PIE);
	ForPlay.PortFlags |= PPF_DuplicateForPIE;
	ADreamCitySplineActor* Played = Cast<ADreamCitySplineActor>(StaticDuplicateObjectEx(ForPlay));
	if (TestNotNull(TEXT("a road duplicated for play"), Played))
	{
		TestEqual(TEXT("a road duplicated for play keeps the id"), Played->SourceId, Id);
		Discard(*Played);
	}
	TestTrue(TEXT("and the original keeps it all along"), Road->SourceId == Id && Registry->Find(Id) == TArray<ADreamCitySplineActor*>{ Road });

	// Saved with the map: only copying the road as text leaves it out.
	const FProperty* Property = FindFProperty<FProperty>(ADreamCitySplineActor::StaticClass(), GET_MEMBER_NAME_CHECKED(ADreamCitySplineActor, SourceId));
	if (TestNotNull(TEXT("the id is a property"), Property))
	{
		TestFalse(TEXT("which is saved with the map"), Property->HasAnyPropertyFlags(CPF_Transient));
		TestFalse(TEXT("and duplicated with it"), Property->HasAnyPropertyFlags(CPF_DuplicateTransient | CPF_NonPIEDuplicateTransient));
		TestFalse(TEXT("but not copied as text"), Property->ShouldPort(PPF_Copy));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityMapCopyTest, "DreamCity.Editor.RoadCopies.AMapDuplicatedOrSavedAsKeepsItsRoads",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityMapCopyTest::RunTest(const FString& Parameters)
{
	UPackage* Package = CreatePackage(TEXT("/Temp/DreamCityRoadCopies/Original_Map"));
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false, TEXT("Original_Map"), Package);
	ON_SCOPE_EXIT { World->DestroyWorld(false); Package->MarkAsGarbage(); };
	ADreamCitySplineActor* Road = DrawRoad(*World);
	const FGuid Id = Road->SourceId;
	const TArray<FGuid> Sources = SourcesIn(*this, *World);
	if (!TestTrue(TEXT("a city reads the road"), Sources.Contains(Id)))
	{
		return false;
	}

	// What the content browser's Duplicate and Save As do (ObjectTools::DuplicateSingleObject): a world duplicate.
	UPackage* CopyPackage = CreatePackage(TEXT("/Temp/DreamCityRoadCopies/Copy_Map"));
	FObjectDuplicationParameters Duplicate = InitStaticDuplicateObjectParams(World, CopyPackage, TEXT("Copy_Map"), RF_AllFlags, nullptr, EDuplicateMode::World);
	UWorld* Copy = Cast<UWorld>(StaticDuplicateObjectEx(Duplicate));
	if (!TestNotNull(TEXT("the map is duplicated"), Copy))
	{
		CopyPackage->MarkAsGarbage();
		return false;
	}
	const TArray<ADreamCitySplineActor*> Roads = RoadsOf(*Copy);
	TestTrue(TEXT("the copy's road has the original's id"), Roads.Num() == 1 && Roads[0]->SourceId == Id);

	// Opened, the copy's road keeps the id: no road in the copy holds it.
	Copy->WorldType = EWorldType::Editor;
	Copy->InitWorld(UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(false).RequiresHitProxies(false)
		.CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false).SetTransactional(false));
	Copy->UpdateWorldComponents(true, false);
	ON_SCOPE_EXIT { Copy->DestroyWorld(false); CopyPackage->MarkAsGarbage(); };
	TestTrue(TEXT("opened, it keeps it"), Roads.Num() == 1 && Roads[0]->SourceId == Id);
	TestTrue(TEXT("so a city reads the same road from the copy, and hangs the same blocks and lots off it"), SourcesIn(*this, *Copy) == Sources);
	TestEqual(TEXT("and the original keeps it too"), Road->SourceId, Id);
	const TArray<FString> Names = NamesIn(*World);
	TestTrue(TEXT("the road is named by its outliner folder and label"), Names.Contains(TEXT("A (Island/A)")));
	TestTrue(TEXT("so the copy names it as the map does"), NamesIn(*Copy) == Names);
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
