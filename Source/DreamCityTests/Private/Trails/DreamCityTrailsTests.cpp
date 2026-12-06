// Copyright DreamMoon. All Rights Reserved.

// The trodden ground's map as its passes draw it, on the CPU (DreamCity::Trails): a foot stamps the cells it covers with the
// time and the way it went; an age stays exact however long the game runs, the map only ever moved and stamped; a reset is
// nothing trodden on; moved by whole cells the trails stay where they were on the ground; a fast walker's trail is unbroken;
// and the writers' pieces are taken nearest the player first.

#include "DreamCityNight.h"
#include "DreamCityTrails.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialParameterCollection.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityTrailsTests
{
	/** A small map, 32 cells of 12.5 cm, round the world's origin. */
	DreamCity::Trails::FGrid SmallGrid(const FVector2D& View = FVector2D::ZeroVector)
	{
		return DreamCity::Trails::GridAt(View, 32, 400.0);
	}

	FDreamCityTrailStamp Foot(const FVector2D& From, const FVector2D& To, const float Radius = 20.0f, const float Weight = 0.5f)
	{
		FDreamCityTrailStamp Stamp;
		Stamp.From = From;
		Stamp.To = To;
		Stamp.Radius = Radius;
		Stamp.Weight = Weight;
		Stamp.Direction = (To - From).IsNearlyZero() ? FVector2D(1.0, 0.0) : (To - From).GetSafeNormal();
		return Stamp;
	}

	/** The cell of Grid a point is in. */
	FIntPoint CellOf(const DreamCity::Trails::FGrid& Grid, const FVector2D& At)
	{
		const FVector2D Corner = Grid.Centre() - FVector2D(Grid.Extent() * 0.5);
		return FIntPoint(FMath::FloorToInt((At.X - Corner.X) / Grid.CellSize), FMath::FloorToInt((At.Y - Corner.Y) / Grid.CellSize));
	}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrailsStampTest, "DreamCity.Trails.Step.AFootStampsTheCellsItCoversWithNowAndTheWayItWent",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTrailsStampTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Trails;
	const FGrid Grid = SmallGrid();
	FMap Map;
	Reset(Map, Grid, 10.0f, DefaultMaxAge);
	TestEqual(TEXT("nothing is trodden on at first"), AgeAt(*Map.At(FIntPoint(16, 16)), 10.0f), DefaultMaxAge);

	const FDreamCityTrailStamp Walk = Foot(FVector2D(-50.0, 0.0), FVector2D(50.0, 0.0), 20.0f, 0.5f);
	Step(Map, Grid, { Walk }, 11.0f, DefaultMaxAge);
	const FDreamCityTrailCell* OnPath = Map.At(CellOf(Grid, FVector2D(0.0, 3.0)));
	const FDreamCityTrailCell* Beside = Map.At(CellOf(Grid, FVector2D(0.0, 60.0)));
	if (!TestNotNull(TEXT("a cell on the path"), OnPath) || !TestNotNull(TEXT("a cell beside it"), Beside))
	{
		return false;
	}
	TestEqual(TEXT("a cell on the path was trodden on now"), AgeAt(*OnPath, 11.0f), 0.0f);
	TestTrue(TEXT("pushed the way the foot went, as heavily as it trod"), FMath::IsNearlyEqual(OnPath->Push.X, 0.5f, 0.01f) && FMath::IsNearlyZero(OnPath->Push.Y, 0.01f));
	TestEqual(TEXT("a cell beyond its radius was not"), AgeAt(*Beside, 11.0f), DefaultMaxAge);
	TestTrue(TEXT("within half its radius all of it is on a point, beyond its radius none"),
		Coverage(FVector2D(0.0, 9.0), Walk) == 1.0f && Coverage(FVector2D(0.0, 21.0), Walk) == 0.0f && Coverage(FVector2D(0.0, 15.0), Walk) > 0.0f);
	TestTrue(TEXT("its ends are round"), Coverage(FVector2D(-65.0, 0.0), Walk) > 0.0f && Coverage(FVector2D(-65.0, 15.0), Walk) == 0.0f);

	// Standing still it presses the ground the way it faces.
	FDreamCityTrailStamp Standing = Foot(FVector2D(100.0, 100.0), FVector2D(100.0, 100.0), 20.0f, 1.0f);
	Standing.Direction = FVector2D(0.0, -1.0);
	Step(Map, Grid, { Standing }, 12.0f, DefaultMaxAge);
	const FDreamCityTrailCell* Under = Map.At(CellOf(Grid, FVector2D(100.0, 100.0)));
	TestTrue(TEXT("standing still, it presses the ground the way it faces"), Under && Under->T == 12.0f && FMath::IsNearlyEqual(Under->Push.Y, -1.0f, 0.01f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrailsAgeTest, "DreamCity.Trails.Step.AnAgeIsExactAfterTwoMinutesAtSixtyFrames",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTrailsAgeTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Trails;
	const FGrid Grid = SmallGrid();
	FMap Map;
	// Late in a long game, where a float's step is coarsest: ten hours in.
	const double Start = 36000.0;
	Reset(Map, Grid, static_cast<float>(Start), DefaultMaxAge);
	Step(Map, Grid, { Foot(FVector2D(-30.0, 0.0), FVector2D(30.0, 0.0)) }, static_cast<float>(Start), DefaultMaxAge);
	const FIntPoint Cell = CellOf(Grid, FVector2D::ZeroVector);
	float Worst = 0.0f;
	bool bLeft = false;
	for (int32 Frame = 1; Frame <= 130 * 60; ++Frame)
	{
		const double Elapsed = Frame / 60.0;
		const float Now = static_cast<float>(Start + Elapsed);
		Step(Map, Grid, {}, Now, DefaultMaxAge);
		const float Age = AgeAt(*Map.At(Cell), Now);
		if (Elapsed <= DefaultMaxAge)
		{
			Worst = FMath::Max(Worst, FMath::Abs(Age - static_cast<float>(Elapsed)));
		}
		else
		{
			bLeft |= Age >= DefaultMaxAge - 0.01f;
		}
	}
	TestTrue(FString::Printf(TEXT("after two minutes at sixty frames a second the age is right to a hundredth of a second (off by %.4f s at worst)"), Worst), Worst <= 0.01f);
	TestTrue(TEXT("and after MaxAge it is as if never trodden on"), bLeft);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrailsResetTest, "DreamCity.Trails.Step.AResetIsNothingTroddenOn",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTrailsResetTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Trails;
	const FGrid Grid = SmallGrid();
	FMap Map;
	Reset(Map, Grid, 5.0f, DefaultMaxAge);
	Step(Map, Grid, { Foot(FVector2D(-30.0, 0.0), FVector2D(30.0, 0.0)) }, 6.0f, DefaultMaxAge);
	Reset(Map, Grid, 1.0f, DefaultMaxAge);
	bool bNone = Map.Cells.Num() == Grid.Size * Grid.Size;
	for (const FDreamCityTrailCell& Cell : Map.Cells)
	{
		bNone &= AgeAt(Cell, 1.0f) == DefaultMaxAge && Cell.Push.IsZero();
	}
	TestTrue(TEXT("a game loaded, its time earlier: nothing is trodden on"), bNone);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrailsMoveTest, "DreamCity.Trails.Step.MovedByWholeCellsATrailStaysWhereItWasOnTheGround",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTrailsMoveTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Trails;
	const FGrid Here = SmallGrid();
	FMap Map;
	Reset(Map, Here, 0.0f, DefaultMaxAge);
	const FVector2D Trodden(50.0, -40.0);
	Step(Map, Here, { Foot(Trodden, Trodden + FVector2D(1.0, 0.0), 10.0f) }, 1.0f, DefaultMaxAge);

	// The player walks 1.3 m on: the map moves by whole cells, its centre on a cell's corner.
	const FGrid There = SmallGrid(FVector2D(130.0, 20.0));
	TestTrue(TEXT("the map moved by whole cells"), There.Origin != Here.Origin && There.Centre().Equals(FVector2D(There.Origin) * There.CellSize));
	Step(Map, There, {}, 2.0f, DefaultMaxAge);
	const FDreamCityTrailCell* Kept = Map.At(CellOf(There, Trodden));
	TestTrue(TEXT("the trail is where it was on the ground, as old as it is"), Kept && AgeAt(*Kept, 2.0f) == 1.0f);
	bool bNewNever = true;
	for (int32 Y = 0; Y < There.Size; ++Y)
	{
		// What came into the map on its far side was never trodden on.
		const FDreamCityTrailCell* Edge = Map.At(FIntPoint(There.Size - 1, Y));
		bNewNever &= Edge && AgeAt(*Edge, 2.0f) == DefaultMaxAge;
	}
	TestTrue(TEXT("what came into the map was never trodden on"), bNewNever);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrailsFastTest, "DreamCity.Trails.Step.AFastWalkersTrailIsUnbroken",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTrailsFastTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Trails;
	const FGrid Grid = SmallGrid();
	FMap Map;
	Reset(Map, Grid, 0.0f, DefaultMaxAge);
	// 9 m/s at 30 frames a second: 30 cm a frame, more than its 20 cm radius across.
	for (int32 Frame = 0; Frame < 6; ++Frame)
	{
		const FVector2D From(-180.0 + 30.0 * Frame, 0.0);
		Step(Map, Grid, { Foot(From, From + FVector2D(30.0, 0.0)) }, Frame / 30.0f, DefaultMaxAge);
	}
	bool bUnbroken = true;
	for (double X = -175.0; X <= -5.0; X += Grid.CellSize)
	{
		const FDreamCityTrailCell* Cell = Map.At(CellOf(Grid, FVector2D(X, 0.0)));
		bUnbroken &= Cell && AgeAt(*Cell, 5.0f / 30.0f) < 1.0f;
	}
	TestTrue(TEXT("between two frames' places the ground is trodden on all along"), bUnbroken);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrailsWritersTest, "DreamCity.Trails.Writers.TheMostStampsAreTakenNearestThePlayerFirst",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTrailsWritersTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Trails;
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT { RemoveWriter(World, TEXT("Far")); RemoveWriter(World, TEXT("Near")); World->DestroyWorld(false); };
	AddWriter(World, TEXT("Far"), [](const UWorld&, const FVector2D&, double, TArray<FDreamCityTrailStamp>& Out)
	{
		for (int32 Index = 0; Index < 5; ++Index)
		{
			Out.Add(Foot(FVector2D(2000.0 + Index, 0.0), FVector2D(2000.0 + Index, 0.0)));
		}
	});
	AddWriter(World, TEXT("Near"), [](const UWorld&, const FVector2D&, double, TArray<FDreamCityTrailStamp>& Out)
	{
		Out.Add(Foot(FVector2D(10.0, 0.0), FVector2D(10.0, 0.0)));
		Out.Add(Foot(FVector2D(20.0, 0.0), FVector2D(20.0, 0.0)));
	});
	TArray<FDreamCityTrailStamp> Stamps;
	TArray<TPair<FName, int32>> By;
	StampsNear(*World, FVector2D::ZeroVector, 6400.0, 3, Stamps, &By);
	TestEqual(TEXT("no more than the most"), Stamps.Num(), 3);
	const TPair<FName, int32>* Near = By.FindByPredicate([](const TPair<FName, int32>& Each) { return Each.Key == TEXT("Near"); });
	TestTrue(TEXT("the nearest first: both of the near writer's"), Near && Near->Value == 2);
	RemoveWriter(World, TEXT("Near"));
	Stamps.Reset();
	StampsNear(*World, FVector2D::ZeroVector, 6400.0, 10, Stamps);
	TestEqual(TEXT("a writer removed writes no more"), Stamps.Num(), 5);
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrailsOffTest, "DreamCity.Trails.Writers.OffNothingIsTroddenAndTheMaterialsDrawAsWithNone",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTrailsOffTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Trails;
	UMaterialParameterCollection* Collection = LoadObject<UMaterialParameterCollection>(nullptr, DreamCity::Night::CollectionPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	IConsoleVariable* On = IConsoleManager::Get().FindConsoleVariable(TEXT("DreamCity.Trails"));
	if (!TestNotNull(TEXT("the collection"), Collection) || !TestNotNull(TEXT("DreamCity.Trails"), On))
	{
		return false;
	}
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	const int32 Was = On->GetInt();
	ON_SCOPE_EXIT { On->Set(Was, ECVF_SetByCode); World->DestroyWorld(false); };
	UDreamCityTrailsSubsystem* Trails = World->GetSubsystem<UDreamCityTrailsSubsystem>();
	if (!TestNotNull(TEXT("a game's world has the trodden ground"), Trails))
	{
		return false;
	}
	int32 Asked = 0;
	AddWriter(World, TEXT("Counted"), [&Asked](const UWorld&, const FVector2D&, double, TArray<FDreamCityTrailStamp>&) { ++Asked; });
	ON_SCOPE_EXIT { RemoveWriter(World, TEXT("Counted")); };
	UKismetMaterialLibrary::SetVectorParameterValue(World, Collection, Parameter, FLinearColor(0.0f, 0.0f, 6400.0f, 1.0f));
	On->Set(0, ECVF_SetByCode);
	Trails->OnWorldBeginPlay(*World);
	Trails->Tick(1.0f / 60.0f);
	TestEqual(TEXT("off, no writer is asked what treads"), Asked, 0);
	TestEqual(TEXT("and the collection says the map is off, so every material draws as with none"),
		UKismetMaterialLibrary::GetVectorParameterValue(World, Collection, Parameter).A, 0.0f);
	UWorld* Editing = UWorld::CreateWorld(EWorldType::Editor, false);
	TestTrue(TEXT("an editor's world has none: only a game's draws it"), !Editing->GetSubsystem<UDreamCityTrailsSubsystem>());
	Editing->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrailsUntroddenTest, "DreamCity.Trails.Materials.UntroddenTheGroundAndThePlantsAreAsTheyWere",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTrailsUntroddenTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Trails;
	// Beyond the map or with the trails off a point's weight is 0 (Weight times Inside): nothing it draws changes, to the bit.
	bool bLeaves = true;
	bool bLawn = true;
	bool bPlant = true;
	for (const float Age : { 0.0f, 0.5f, 7.0f, 59.0f, 1.0e6f })
	{
		const float Now = Fresh(Age, 0.0f, 60.0f);
		bLeaves &= Now == 0.0f;
		for (const float Cover : { 0.0f, 0.13f, 0.5f, 0.87f, 1.0f })
		{
			bLeaves &= TroddenCover(Cover, Now, 0.35f) == Cover;
		}
		bLawn &= Trampled(Now, 0.3f) == 1.0f;
		bPlant &= Bend(Age, 0.0f, 4.0f, 0.1f, 0.0f) == 0.0f && Bend(Age, 0.0f, 4.0f, 0.1f, 3.0f) == 0.0f;
	}
	TestTrue(TEXT("the fallen leaves lie as they did"), bLeaves);
	TestTrue(TEXT("a lawn is as dark as it was"), bLawn);
	TestTrue(TEXT("and a plant stands as it did"), bPlant);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrailsTroddenTest, "DreamCity.Trails.Materials.TroddenTheLeavesArePushedAsideAndThePlantsBendAndSpringBack",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTrailsTroddenTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Trails;
	TestEqual(TEXT("trodden just now by a wheel, the path is clear of leaves"), TroddenCover(0.8f, Fresh(0.0f, 1.0f, 60.0f), 0.35f), 0.0f);
	TestTrue(TEXT("along its edge, faintly trodden, they pile up"), TroddenCover(0.6f, 0.15f, 0.5f) > 0.6f);
	TestTrue(TEXT("and they drift back over it"), Fresh(30.0f, 1.0f, 60.0f) > 0.0f && Fresh(30.0f, 1.0f, 60.0f) < 1.0f && Fresh(60.0f, 1.0f, 60.0f) == 0.0f);
	TestTrue(TEXT("a lawn trodden on just now is darker, and springs back"), Trampled(Fresh(0.0f, 0.5f, 20.0f), 0.3f) < 1.0f && Trampled(Fresh(20.0f, 0.5f, 20.0f), 0.3f) == 1.0f);
	TestEqual(TEXT("a plant trodden on just now bends as far as its weight"), Bend(0.0f, 0.5f, 4.0f, 0.1f, 0.0f), 0.5f);
	TestTrue(TEXT("swings past upright on its way back"), Bend(3.8f, 1.0f, 4.0f, 0.1f, 0.0f) < 0.0f);
	TestTrue(TEXT("and stands again after its rebound"), FMath::Abs(Bend(4.0f, 1.0f, 4.0f, 0.1f, 0.0f)) < 1.0e-6f);
	const float Stepped = Bend(1.0f, 1.0f, 4.0f, 0.0f, 3.0f);
	TestTrue(TEXT("in steps for a toon look"), FMath::IsNearlyEqual(Stepped * 3.0f, FMath::RoundToFloat(Stepped * 3.0f)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrailsSeamTest, "DreamCity.Trails.Step.TheMapWrapsRoundAndAPieceAcrossItsSeamIsWhole",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTrailsSeamTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Trails;
	// A window whose corner is no multiple of its size: the texels' seam (texel Size - 1 beside texel 0) falls inside it.
	const FGrid Grid = SmallGrid(FVector2D(130.0, -70.0));
	const FIntPoint Start = Grid.WindowStart();
	int32 SeamIndex = INDEX_NONE;
	for (int32 X = 0; X < Grid.Size - 1; ++X)
	{
		SeamIndex = DreamCityTrailsRules::DreamCityTrailsTexel(Start.X + X, Grid.Size) == Grid.Size - 1 ? X : SeamIndex;
	}
	if (!TestTrue(TEXT("the seam falls inside the window"), SeamIndex > 2 && SeamIndex < Grid.Size - 3))
	{
		return false;
	}
	FMap Map;
	Reset(Map, Grid, 0.0f, DefaultMaxAge);
	// A piece across the seam, along the row: the cells either side of it stamped alike, though their texels are a map apart.
	const FVector2D Left = Grid.CellCentre(FIntPoint(SeamIndex - 2, 16));
	const FVector2D Right = Grid.CellCentre(FIntPoint(SeamIndex + 3, 16));
	Step(Map, Grid, { Foot(Left, Right, 10.0f, 1.0f) }, 1.0f, DefaultMaxAge);
	bool bWhole = true;
	for (int32 X = SeamIndex - 2; X <= SeamIndex + 3; ++X)
	{
		const FDreamCityTrailCell* Cell = Map.At(FIntPoint(X, 16));
		bWhole &= Cell && Cell->T == 1.0f && FMath::IsNearlyEqual(Cell->Push.X, 1.0f, 1e-5f);
	}
	TestTrue(TEXT("a piece across the seam is stamped all along it"), bWhole);
	const int32 Texel = DreamCityTrailsRules::DreamCityTrailsTexel(Start.X + SeamIndex, Grid.Size);
	TestTrue(TEXT("its two sides lie at the map's two edges, texels Size - 1 and 0"), Texel == Grid.Size - 1
		&& Map.Cells[DreamCityTrailsRules::DreamCityTrailsTexel(Start.Y + 16, Grid.Size) * Grid.Size + 0].T == 1.0f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrailsSweepTest, "DreamCity.Trails.Step.InEightFramesEveryRowIsRaisedToTheFloor",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTrailsSweepTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Trails;
	const FGrid Grid = SmallGrid();
	FMap Map;
	Reset(Map, Grid, 0.0f, DefaultMaxAge);
	for (FDreamCityTrailCell& Cell : Map.Cells)
	{
		Cell.T = -100000.0f;
	}
	const float Now = 500.0f;
	int32 Raised = 0;
	for (int32 Sweep = 0; Sweep < DreamCity::TrailsShaders::SweepBands; ++Sweep)
	{
		Step(Map, Grid, {}, Now, DefaultMaxAge, Sweep);
		if (Sweep == 0)
		{
			for (const FDreamCityTrailCell& Cell : Map.Cells)
			{
				Raised += Cell.T == Now - DefaultMaxAge ? 1 : 0;
			}
		}
	}
	TestEqual(TEXT("a frame raises one band of the rows in eight"), Raised, Grid.Size * Grid.Size / DreamCity::TrailsShaders::SweepBands);
	bool bAll = true;
	for (const FDreamCityTrailCell& Cell : Map.Cells)
	{
		bAll &= Cell.T == Now - DefaultMaxAge;
	}
	TestTrue(TEXT("and in eight frames every row is raised to the floor"), bAll);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrailsHeavierTest, "DreamCity.Trails.Step.AFootPassingOverACellLeavesItsWeightNotItsTrailingEdge",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTrailsHeavierTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Trails;
	const FGrid Grid = SmallGrid();
	FMap Map;
	Reset(Map, Grid, 0.0f, DefaultMaxAge);
	// Walking along X at 150 cm/s, 60 frames a second: each cell on its line trodden several frames running, the last of them
	// by the foot's trailing edge alone.
	float Now = 1.0f;
	for (int32 Frame = 0; Frame < 60; ++Frame)
	{
		const FVector2D From(-75.0 + Frame * 2.5, 0.0);
		Step(Map, Grid, { Foot(From, From + FVector2D(2.5, 0.0), 20.0f, 0.5f) }, Now, DefaultMaxAge);
		Now += 1.0f / 60.0f;
	}
	float Least = 1.0f;
	for (int32 X = -40; X <= 40; X += 10)
	{
		const FDreamCityTrailCell* Cell = Map.At(CellOf(Grid, FVector2D(X, 0.0)));
		Least = FMath::Min(Least, Cell ? static_cast<float>(Cell->Push.Size()) : 0.0f);
	}
	TestTrue(FString::Printf(TEXT("each cell on its line keeps the foot's weight, 0.5 (the least %.3f)"), Least), Least >= 0.45f);
	// The same cells trodden again lightly two seconds on: past the hold, what they keep is the new tread.
	Now += 2.0f;
	Step(Map, Grid, { Foot(FVector2D(-60.0, 0.0), FVector2D(60.0, 0.0), 20.0f, 0.1f) }, Now, DefaultMaxAge);
	const FDreamCityTrailCell* Again = Map.At(CellOf(Grid, FVector2D(0.0, 0.0)));
	TestTrue(TEXT("trodden again after the hold, it keeps the new, lighter tread, now"), Again && Again->T == Now && FMath::IsNearlyEqual(Again->Push.Size(), 0.1f, 1.0e-4f));
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
