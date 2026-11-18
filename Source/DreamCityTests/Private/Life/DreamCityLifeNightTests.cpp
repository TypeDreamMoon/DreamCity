// Copyright DreamMoon. All Rights Reserved.

// What a city sets out by day and packs away by night: pieces laid Shown = Day or Night baked apart from the rest, and drawn
// by day or by night alone as the night component's hour brings the night and takes it away -- a dusk between switching
// nothing back -- the pieces shown by day the same again once day comes back; and where the level sets the collection's
// Night itself, as it says. What switches is kept out of HLODs, and collides with nothing while it is hidden.

#include "Components/InstancedStaticMeshComponent.h"
#include "DreamCityData.h"
#include "DreamCityNight.h"
#include "DreamCityProject.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "GameFramework/Actor.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialParameterCollection.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLifeNightTests
{
	/** Along each sidewalk a set every 6 m: a table set out by day, its chairs stacked at night, and a post always. */
	const TCHAR* const Shifts = TEXT(R"DCG(profile Shifts(Kit = "@dreamcity/kits/Box")
{
    Section -> split(X) "[Walk][Road][Walk]"
    Road(Size = road.width, Scalable) -> nil
    Walk(Size = road.sidewalk) -> split(Y) "[Gap, Set]*[Gap]"
    Gap(Size = 6m, Scalable) -> nil
    Set(Size = 1m) -> Out In Post
    Out  -> mesh(Kit.Panel, Fit = Center, Shown = Day)
    In   -> mesh(Kit.Panel, Fit = Center, Shown = Night, Scale = 0.5)
    Post -> mesh(Kit.Panel, Fit = Center, Offset = (0, 0, 3m))
}
)DCG");

	const TCHAR* const City = TEXT(R"DCT(import "@dreamcity/grammars/Shifts.dcg";

city Shifted(Seed = 4)
{
    Boundary = rect(Size = (200m, 100m));

    network {
        Main = line((-100m, 0m), (100m, 0m), Class = Road);
        class Road { Width = 10m; Sidewalk = 3m; Lanes = (1, 1); Profile = Shifts; }
    }
}
)DCT");
}

using namespace DreamCityLifeNightTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNightTest, "DreamCity.Life.Night.ByNightWhatIsPackedAwayShowsAndByDayAsItWas",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityNightTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	Files.Texts.Add(TEXT("Lib/grammars/Shifts.dcg"), Shifts);
	Files.Texts.Add(TEXT("Cities/Shifted.dct"), City);
	const FDreamCityCompiledCity Compiled = DreamCity::Project::CompileCity(TEXT("Cities/Shifted.dct"), DreamCityTests::SmallSources(Files));
	if (!TestFalse(TEXT("the city compiles"), Compiled.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(Compiled);
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(Compiled, Built, *Data, [](const FString&) { return false; });

	// Baked apart: one mesh, one material, three groups by when they are drawn.
	int32 Counts[3] = { 0, 0, 0 };
	for (const FDreamCityInstanceGroup& Group : Data->StreetPieces)
	{
		Counts[static_cast<int32>(Group.Shown)] += Group.Transforms.Num();
	}
	if (!TestTrue(FString::Printf(TEXT("as many set out by day as packed away by night, and posts always (%d, %d, %d)"), Counts[1], Counts[2], Counts[0]),
		Counts[1] > 4 && Counts[1] == Counts[2] && Counts[0] == Counts[1]))
	{
		return false;
	}

	// Drawn in a world as a city grown at run time draws them, a night component on it.
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	if (!TestNotNull(TEXT("a world"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
	};
	AActor* Owner = World->SpawnActor<AActor>();
	USceneComponent* Root = NewObject<USceneComponent>(Owner);
	Owner->SetRootComponent(Root);
	Root->RegisterComponent();
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	TArray<TPair<UInstancedStaticMeshComponent*, const FDreamCityInstanceGroup*>> Drawn;
	for (const FDreamCityInstanceGroup& Group : Data->StreetPieces)
	{
		UInstancedStaticMeshComponent* Component = NewObject<UInstancedStaticMeshComponent>(Owner);
		Component->SetupAttachment(Root);
		Component->SetStaticMesh(Cube);
		Component->RegisterComponent();
		Component->AddInstances(Group.Transforms, false, true);
		DreamCity::ApplyShown(*Component, Group.Shown);
		Drawn.Add({ Component, &Group });
	}
	UDreamCityNightComponent* Night = NewObject<UDreamCityNightComponent>(Owner);
	Night->bFollowSun = false;
	Night->bFollowClock = false;
	Night->MaxLights = 0;
	Night->SetupAttachment(Root);
	Night->RegisterComponent();
	const auto Shown = [&Drawn]()
	{
		TSet<FDreamCityId> Out;
		for (const TPair<UInstancedStaticMeshComponent*, const FDreamCityInstanceGroup*>& Each : Drawn)
		{
			if (Each.Key->IsVisible())
			{
				Out.Append(Each.Value->Instances);
			}
		}
		return Out;
	};
	// The one place the test sets the time of day: the hour, its night as dark as that hour is. Noon, ten at night, and a dusk
	// between the night's falling and its lifting.
	const auto At = [Night](const float Hour)
	{
		Night->Hour = Hour;
		Night->Refresh(FVector::ZeroVector);
	};
	const float DuskHour = 18.0f + 4.0f / 60.0f;
	const double DuskNight = DreamCity::Night::FromHour(DuskHour);
	TestTrue(FString::Printf(TEXT("dusk is between the night's lifting and its falling (%.2f)"), DuskNight),
		DuskNight > UDreamCityShownSubsystem::DayFrom && DuskNight < UDreamCityShownSubsystem::NightFrom);
	At(12.0f);
	const TSet<FDreamCityId> Day = Shown();
	At(22.0f);
	const TSet<FDreamCityId> Dark = Shown();
	At(DuskHour);
	const TSet<FDreamCityId> Dusk = Shown();
	At(12.0f);
	const TSet<FDreamCityId> Again = Shown();
	TestEqual(TEXT("by day, what is set out and the posts"), Day.Num(), Counts[1] + Counts[0]);
	TestEqual(TEXT("at night, what is packed away and the posts"), Dark.Num(), Counts[2] + Counts[0]);
	TestTrue(TEXT("day and night show different pieces"), Day.Difference(Dark).Num() == Counts[1] && Dark.Difference(Day).Num() == Counts[2]);
	TestTrue(TEXT("a dusk between switches nothing back"), Dusk.Num() == Dark.Num() && Dusk.Difference(Dark).IsEmpty());
	TestTrue(TEXT("day again shows what day showed, to the piece"), Again.Num() == Day.Num() && Again.Difference(Day).IsEmpty());
	bool bOutOfHlods = true;
	bool bHiddenCollideNot = true;
	for (const TPair<UInstancedStaticMeshComponent*, const FDreamCityInstanceGroup*>& Each : Drawn)
	{
		bOutOfHlods &= (Each.Value->Shown == EDreamCityShown::Always) == Each.Key->bEnableAutoLODGeneration;
		bHiddenCollideNot &= Each.Key->IsVisible() || Each.Key->GetCollisionEnabled() == ECollisionEnabled::NoCollision;
	}
	TestTrue(TEXT("what switches is kept out of HLODs"), bOutOfHlods);
	TestTrue(TEXT("what is hidden collides with nothing"), bHiddenCollideNot);

	// A level that sets the collection's Night itself: as the collection says.
	UMaterialParameterCollection* Collection = LoadObject<UMaterialParameterCollection>(nullptr, DreamCity::Night::CollectionPath);
	if (TestNotNull(TEXT("the library's collection"), Collection))
	{
		Night->bSetMaterials = false;
		Night->Hour = 12.0f;
		UKismetMaterialLibrary::SetScalarParameterValue(World, Collection, DreamCity::Night::Parameter, 1.0f);
		Night->Refresh(FVector::ZeroVector);
		TestTrue(TEXT("the collection's night packs away"), Shown().Num() == Dark.Num() && World->GetSubsystem<UDreamCityShownSubsystem>()->IsNight());
		UKismetMaterialLibrary::SetScalarParameterValue(World, Collection, DreamCity::Night::Parameter, 0.0f);
		Night->Refresh(FVector::ZeroVector);
		TestTrue(TEXT("and its day sets out again"), Shown().Num() == Day.Num());
	}
	return true;
}

#endif
