// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityLevelWatch.h"
#include "DreamCityPlotActor.h"
#include "DreamCityReevaluation.h"
#include "Editor.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UObject/UnrealType.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPlotWatchTest, "DreamCity.Editor.Plots.ACityIsMadeAgainWhenAPlotItIsForChanges",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityPlotWatchTest::RunTest(const FString& Parameters)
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
	const auto Town = [World](const bool bPreview)
	{
		ADreamCityActor* City = World->SpawnActor<ADreamCityActor>();
		City->City = NewObject<UDreamCityData>();
		City->bPreview = bPreview;
		return City;
	};
	ADreamCityActor* Previewed = Town(true);
	ADreamCityActor* Baked = Town(false);
	ADreamCityActor* Unfollowing = Town(true);
	Unfollowing->bRemakeWhenLevelChanges = false;
	ADreamCityActor* Uncompiled = World->SpawnActor<ADreamCityActor>();
	ADreamCityPlotActor* Plot = World->SpawnActor<ADreamCityPlotActor>();

	TArray<ADreamCityActor*> Made;
	TFunction<void(ADreamCityActor&)> Previous = SetHandler([&Made](ADreamCityActor& Actor) { Made.Add(&Actor); });
	ON_SCOPE_EXIT { Flush(); SetHandler(MoveTemp(Previous)); };
	Flush();
	Made.Reset();
	const auto Settle = [&Made]()
	{
		Flush();
		TArray<ADreamCityActor*> Taken = MoveTemp(Made);
		Made.Reset();
		return Taken;
	};

	// Dragged, only the cities drawn as previews follow it; the drag's end remakes the baked one too. A city that does not
	// follow its level, or was never compiled, is left alone.
	GEngine->OnActorMoving().Broadcast(Plot);
	TArray<ADreamCityActor*> Taken = Settle();
	TestTrue(TEXT("a plot dragged remakes the city drawn as a preview"), Taken.Num() == 1 && Taken[0] == Previewed);
	GEngine->OnActorMoved().Broadcast(Plot);
	Taken = Settle();
	TestTrue(TEXT("and the drag's end the baked one as well, not the one that does not follow its level, nor the one never compiled"),
		Taken.Num() == 2 && Taken.Contains(Previewed) && Taken.Contains(Baked) && !Taken.Contains(Unfollowing) && !Taken.Contains(Uncompiled));

	// A property of the plot edited, the plot renamed, deleted and added.
	FProperty* Extent = FindFProperty<FProperty>(ADreamCityPlotActor::StaticClass(), GET_MEMBER_NAME_CHECKED(ADreamCityPlotActor, Extent));
	FPropertyChangedEvent Edited(Extent, EPropertyChangeType::ValueSet);
	FCoreUObjectDelegates::OnObjectPropertyChanged.Broadcast(Plot, Edited);
	TestEqual(TEXT("a property edited remakes the cities"), Settle().Num(), 2);
	Plot->SetActorLabel(TEXT("Apartment"));
	TestEqual(TEXT("a plot renamed does"), Settle().Num(), 2);
	GEngine->OnLevelActorDeleted().Broadcast(Plot);
	TestEqual(TEXT("so does one deleted"), Settle().Num(), 2);
	GEngine->OnLevelActorAdded().Broadcast(Plot);
	TestEqual(TEXT("and one added"), Settle().Num(), 2);

	// A plot for one city remakes that city alone; given another city, it remakes the one it left as well.
	Plot->City = Previewed;
	GEngine->OnActorMoved().Broadcast(Plot);
	Taken = Settle();
	TestTrue(TEXT("a plot for a city remakes that city alone"), Taken.Num() == 2 && Taken.Contains(Previewed));
	Taken.Reset();
	Plot->City = Baked;
	GEngine->OnActorMoved().Broadcast(Plot);
	Taken = Settle();
	TestTrue(TEXT("given another city, it remakes the city it left and the one it is for"), Taken.Num() == 2 && Taken.Contains(Previewed) && Taken.Contains(Baked));
	GEngine->OnActorMoved().Broadcast(Plot);
	Taken = Settle();
	TestTrue(TEXT("and then that one alone"), Taken.Num() == 1 && Taken[0] == Baked);

	// A plot is no spline: it is read by no path.
	Plot->City = nullptr;
	Previewed->City->LevelPaths = { TEXT("Somewhere/Else") };
	GEngine->OnActorMoved().Broadcast(Plot);
	TestEqual(TEXT("a plot is followed whatever paths the city reads"), Settle().Num(), 2);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
