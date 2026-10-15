// Copyright DreamMoon. All Rights Reserved.

// A plot drawn in the level: its footprint is a box turned with the actor, or a closed spline shaped in the viewport;
// its identity is its own, kept when it moves and not copied; the city it is for is the one it names, else the one in its
// level; and a story finds it from game code.

#include "Components/SplineComponent.h"
#include "DreamCityActor.h"
#include "DreamCityPlotActor.h"
#include "Engine/Engine.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UObject/UnrealType.h"

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

namespace DreamCityPlotActorTests
{
	/** Tells the plot its Shape was edited, as the Details panel does. */
	void SwitchShape(ADreamCityPlotActor& Plot, const EDreamCityPlotShape Shape)
	{
		Plot.Shape = Shape;
		FProperty* Property = FindFProperty<FProperty>(ADreamCityPlotActor::StaticClass(), GET_MEMBER_NAME_CHECKED(ADreamCityPlotActor, Shape));
		FPropertyChangedEvent Event(Property, EPropertyChangeType::ValueSet);
		Plot.PostEditChangeProperty(Event);
	}

	bool Near(const FVector2D& A, const FVector2D& B)
	{
		return FVector2D::Distance(A, B) < 0.5;
	}

	/** Whether Ring has a corner at Point. */
	bool HasCorner(const TArray<FVector2D>& Ring, const FVector2D& Point)
	{
		return Ring.ContainsByPredicate([&Point](const FVector2D& Corner) { return Near(Corner, Point); });
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPlotFootprintTest, "DreamCity.City.Plots.AFootprintIsABoxTurnedWithThePlotOrASplineShapedInTheLevel",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPlotFootprintTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityPlotActorTests;
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	ADreamCityPlotActor* Plot = World->SpawnActor<ADreamCityPlotActor>(FVector(5000, 2000, 300), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("a plot"), Plot))
	{
		return false;
	}

	// A box by default: its extent either side of the plot, wound counter-clockwise, on the ground it stands on.
	TestEqual(TEXT("a box"), Plot->Shape, EDreamCityPlotShape::Box);
	Plot->Extent = FVector2D(1000, 500);
	double BaseZ = 0;
	TArray<FVector2D> Ring = Plot->GetFootprint(BaseZ);
	TestEqual(TEXT("four corners"), Ring.Num(), 4);
	TestTrue(TEXT("the box's corners"), HasCorner(Ring, FVector2D(4000, 1500)) && HasCorner(Ring, FVector2D(6000, 1500)) && HasCorner(Ring, FVector2D(6000, 2500)) && HasCorner(Ring, FVector2D(4000, 2500)));
	double Area = 0;
	for (int32 Index = 0; Index < Ring.Num(); ++Index)
	{
		Area += Ring[Index].X * Ring[(Index + 1) % Ring.Num()].Y - Ring[(Index + 1) % Ring.Num()].X * Ring[Index].Y;
	}
	TestTrue(TEXT("wound counter-clockwise, 20 m by 10 m"), FMath::IsNearlyEqual(Area * 0.5, 2000.0 * 1000.0, 1.0));
	TestEqual(TEXT("on the ground it stands on"), BaseZ, 300.0);

	// Turned with the plot: a quarter turn swaps its sides.
	Plot->SetActorRotation(FRotator(0, 90, 0));
	Ring = Plot->GetFootprint(BaseZ);
	TestTrue(TEXT("turned a quarter, the box is 10 m wide and 20 m deep"), HasCorner(Ring, FVector2D(5500, 1000)) && HasCorner(Ring, FVector2D(5500, 3000)) && HasCorner(Ring, FVector2D(4500, 3000)) && HasCorner(Ring, FVector2D(4500, 1000)));
	Plot->SetActorRotation(FRotator::ZeroRotator);

	// Switched to a spline, it starts as the box was.
	SwitchShape(*Plot, EDreamCityPlotShape::Spline);
	TestEqual(TEXT("the curve starts with the box's four corners"), Plot->Spline->GetNumberOfSplinePoints(), 4);
	Ring = Plot->GetFootprint(BaseZ);
	TestTrue(TEXT("and is the same ground"), Ring.Num() == 4 && HasCorner(Ring, FVector2D(4000, 1500)) && HasCorner(Ring, FVector2D(6000, 2500)));

	// Shaped in the viewport: a corner dragged out, and a point lifted.
	Plot->Spline->SetLocationAtSplinePoint(2, FVector(5000, 2000, 300) + FVector(3000, 800, 120), ESplineCoordinateSpace::World, true);
	Ring = Plot->GetFootprint(BaseZ);
	TestTrue(TEXT("the footprint follows the curve"), HasCorner(Ring, FVector2D(8000, 2800)) && !HasCorner(Ring, FVector2D(6000, 2500)));
	TestEqual(TEXT("the ground is its lowest point"), BaseZ, 300.0);

	// And back to a box, which forgets the curve.
	SwitchShape(*Plot, EDreamCityPlotShape::Box);
	TestEqual(TEXT("a box has no curve"), Plot->Spline->GetNumberOfSplinePoints(), 0);
	Ring = Plot->GetFootprint(BaseZ);
	TestTrue(TEXT("and its extent is its footprint again"), Ring.Num() == 4 && HasCorner(Ring, FVector2D(6000, 2500)));

	// A spline of fewer than three points is no ground.
	Plot->Shape = EDreamCityPlotShape::Spline;
	TestTrue(TEXT("a curve with no points holds nothing"), Plot->GetFootprint(BaseZ).IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPlotIdentityTest, "DreamCity.City.Plots.APlotKeepsItsIdentityWhenMovedAndACopyIsANewPlot",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPlotIdentityTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	ADreamCityPlotActor* Home = World->SpawnActor<ADreamCityPlotActor>();
	ADreamCityPlotActor* Shop = World->SpawnActor<ADreamCityPlotActor>();
	if (!TestTrue(TEXT("each plot is given an identity when it is placed, its own"), Home->PlotId.IsValid() && Shop->PlotId.IsValid() && Home->PlotId != Shop->PlotId))
	{
		return false;
	}
	const FGuid Placed = Home->PlotId;
	const FName Name = Home->GetLandmarkName();

	// Named by the actor: neither moving, turning, reshaping nor renaming it renames what hangs off it.
	Home->SetActorLocation(FVector(40000, -9000, 0));
	Home->SetActorRotation(FRotator(0, 33, 0));
	Home->Extent = FVector2D(300, 300);
	Home->SetActorLabel(TEXT("Apartment"));
	TestTrue(TEXT("moved, turned, reshaped and renamed, it is the same plot"), Home->PlotId == Placed && Home->GetLandmarkName() == Name);
	TestNotEqual(TEXT("and another plot has another name"), Shop->GetLandmarkName(), Name);

	// A copy that comes with the original's identity, made some other way than the editor copies -- which never takes it
	// along -- is given one of its own once its properties are in.
	ADreamCityPlotActor* Copy = World->SpawnActor<ADreamCityPlotActor>();
	Copy->PlotId = Placed;
	Copy->PostEditImport();
	TestTrue(TEXT("the copy is a new plot, the original keeps its own"), Copy->PlotId.IsValid() && Copy->PlotId != Placed && Home->PlotId == Placed);

	// A plot nothing else holds the identity of keeps it.
	Home->PostEditImport();
	TestEqual(TEXT("it is not given another"), Home->PlotId, Placed);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPlotServesTest, "DreamCity.City.Plots.APlotIsForTheCityItNamesElseTheOneInItsLevel",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPlotServesTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	ADreamCityActor* Town = World->SpawnActor<ADreamCityActor>();
	ADreamCityActor* Other = World->SpawnActor<ADreamCityActor>();
	ADreamCityPlotActor* Plot = World->SpawnActor<ADreamCityPlotActor>();

	TestTrue(TEXT("a plot that names none is for the city in its level"), Plot->Serves(Town) && Plot->Serves(Other));
	TestTrue(TEXT("and for any city when a compile is not about one actor"), Plot->Serves(nullptr));
	Plot->City = Town;
	TestTrue(TEXT("a plot that names a city is for that city alone"), Plot->Serves(Town) && !Plot->Serves(Other));
	TestTrue(TEXT("or any, when a compile is not about one actor"), Plot->Serves(nullptr));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPlotStoryTest, "DreamCity.City.Plots.AStoryFindsItsPlotFromGameCode",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPlotStoryTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	ADreamCityPlotActor* Home = World->SpawnActor<ADreamCityPlotActor>();
	Home->Story = TEXT("home");
	Home->SetActorLabel(TEXT("Apartment"));
	ADreamCityPlotActor* Shop = World->SpawnActor<ADreamCityPlotActor>();
	Shop->Story = TEXT("shop");
	World->SpawnActor<ADreamCityPlotActor>();

	TestTrue(TEXT("the plot of a story"), ADreamCityPlotActor::FindByStory(World, TEXT("home")) == Home && ADreamCityPlotActor::FindByStory(World, TEXT("shop")) == Shop);
	TestNull(TEXT("no plot of a story nobody tells"), ADreamCityPlotActor::FindByStory(World, TEXT("harbour")));
	TestNull(TEXT("and none for no story"), ADreamCityPlotActor::FindByStory(World, NAME_None));
	TestEqual(TEXT("the story is shown in its label"), Home->GetCaption(), FString(TEXT("Apartment [home]")));
	ADreamCityPlotActor* Bare = World->SpawnActor<ADreamCityPlotActor>();
	Bare->SetActorLabel(TEXT("Bare"));
	TestEqual(TEXT("and a plot without one is shown by its label"), Bare->GetCaption(), FString(TEXT("Bare")));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
