// Copyright DreamMoon. All Rights Reserved.

// Splines drawn in the level: a .dct reads them by outliner folder and label and gets the same city it gets from a
// table of the same splines; a road's identity is its actor's SourceId, which a copy gives up to the original and
// which two actors loaded from disk may still share -- the compile says so.

#include "Components/SplineComponent.h"
#include "DreamCityDctCompiler.h"
#include "DreamCityLevelSplines.h"
#include "DreamCitySplineActor.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityCityFixture.h"
#include "Fixtures/DreamCityRoadFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLevelSplineTests
{
	/** A transient editor world, gone with the scope. */
	struct FScratchWorld
	{
		UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);

		~FScratchWorld()
		{
			World->DestroyWorld(false);
		}
	};

	ADreamCitySplineActor* Draw(UWorld& World, const FString& Path, const FDreamCityDctSpline& Spline)
	{
		ADreamCitySplineActor* Actor = World.SpawnActor<ADreamCitySplineActor>();
		FString Folder;
		FString Label = Path;
		Path.Split(TEXT("/"), &Folder, &Label, ESearchCase::CaseSensitive, ESearchDir::FromEnd);
		Actor->SetActorLabel(Label);
		Actor->SetFolderPath(*Folder);
		Actor->Spline->ClearSplinePoints(false);
		for (const FVector& Point : Spline.Points)
		{
			Actor->Spline->AddSplinePoint(Point, ESplineCoordinateSpace::World, false);
		}
		for (int32 Index = 0; Index < Spline.Points.Num(); ++Index)
		{
			Actor->Spline->SetSplinePointType(Index, ESplinePointType::Linear, false);
		}
		Actor->Spline->SetClosedLoop(Spline.bClosed, false);
		Actor->Spline->UpdateSpline();
		Actor->SourceId = Spline.Guid;
		return Actor;
	}

	bool SamePoints(const TArray<FVector>& A, const TArray<FVector>& B)
	{
		if (A.Num() != B.Num())
		{
			return false;
		}
		for (int32 Index = 0; Index < A.Num(); ++Index)
		{
			if (!A[Index].Equals(B[Index], 1e-3))
			{
				return false;
			}
		}
		return true;
	}

	const TCHAR* const TwoRoads = TEXT(R"DCT(city Shared(Seed = 1)
{
    Boundary = rect(Size = (400m, 400m), Center = (0m, 0m));

    network {
        A = spline("Island/A", Class = Road);
        B = spline("Island/B", Class = Road);
        class Road { Width = 10m; Sidewalk = 2m; }
    }

    district All {
        Fill = none;
        Lots = whole;
    }
}
)DCT");
}

namespace DreamCityLevelSplineTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLevelSplineReadTest, "DreamCity.City.LevelSplines.TheIslandDrawnInTheLevelIsTheIsland",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLevelSplineReadTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests;
	const FDctSplineTable Table = IslandSplines();
	FScratchWorld Scratch;
	for (const TPair<FString, TArray<FDreamCityDctSpline>>& Entry : Table.Paths)
	{
		Draw(*Scratch.World, Entry.Key, Entry.Value[0]);
	}
	const FDreamCityLevelSplines Level(*Scratch.World);
	TestEqual(TEXT("three splines in the level"), Level.Num(), 3);

	TArray<FDreamCityDctSpline> Read;
	TestTrue(TEXT("one by its folder and label"), Level.Read(TEXT("Island/Coast"), Read) && Read.Num() == 1);
	if (Read.Num() == 1)
	{
		TestTrue(TEXT("closed"), Read[0].bClosed);
		TestEqual(TEXT("its identity is the actor's"), Read[0].Guid, NameGuid(TEXT("Coast")));
		TestTrue(TEXT("its points are the ones drawn"), SamePoints(Read[0].Points, Table.Paths[TEXT("Island/Coast")][0].Points));
		TestFalse(TEXT("and it says where it came from"), Read[0].Source.IsEmpty());
	}
	TestTrue(TEXT("slashes round a path do not count"), Level.Read(TEXT("/Island/A/"), Read) && Read.Num() == 1 && Read[0].Guid == NameGuid(TEXT("A")));
	TestTrue(TEXT("a folder reads every spline in it, by path"), Level.Read(TEXT("Island"), Read) && Read.Num() == 3
		&& Read[0].Guid == NameGuid(TEXT("A")) && Read[1].Guid == NameGuid(TEXT("B")) && Read[2].Guid == NameGuid(TEXT("Coast")));
	TestFalse(TEXT("nothing at a path no actor is at"), Level.Read(TEXT("Mainland/Coast"), Read));

	FString Source;
	if (!LoadCitySource(*this, TEXT("Island.dct"), Source))
	{
		return false;
	}
	const FDreamCityDctResult FromTable = DreamCity::Dct::Compile(Source, &Table);
	const FDreamCityDctResult FromLevel = DreamCity::Dct::Compile(Source, &Level);
	for (const FDreamCityDiagnostic& Diagnostic : FromLevel.Diagnostics)
	{
		AddInfo(Diagnostic.ToString());
	}
	TestFalse(TEXT("the island compiles from the level"), FromLevel.HasErrors());
	if (TestEqual(TEXT("with the same roads"), FromLevel.City.Roads.Num(), FromTable.City.Roads.Num()))
	{
		for (int32 Index = 0; Index < FromTable.City.Roads.Num(); ++Index)
		{
			const FDreamCityRoad& Want = FromTable.City.Roads[Index];
			const FDreamCityRoad& Got = FromLevel.City.Roads[Index];
			TestTrue(FString::Printf(TEXT("road %d is the same road"), Index), Got.Source == Want.Source && SamePoints(Got.Points, Want.Points));
		}
	}
	TestTrue(TEXT("and the same coast"), FromLevel.City.Areas.Contains(TEXT("Coast")) && FromLevel.City.Areas[TEXT("Coast")].Num() == FromTable.City.Areas[TEXT("Coast")].Num());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLevelSplineIdentityTest, "DreamCity.City.LevelSplines.ACopyIsANewRoad",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLevelSplineIdentityTest::RunTest(const FString& Parameters)
{
	FScratchWorld Scratch;
	UWorld& World = *Scratch.World;
	UDreamCitySourceRegistry* Registry = World.GetSubsystem<UDreamCitySourceRegistry>();
	if (!TestNotNull(TEXT("the world keeps a registry"), Registry))
	{
		return false;
	}
	const auto Holding = [Registry](ADreamCitySplineActor& Actor, const FGuid& Id)
	{
		Registry->Unregister(Actor);
		Actor.SourceId = Id;
		Registry->Register(Actor);
	};

	ADreamCitySplineActor* First = World.SpawnActor<ADreamCitySplineActor>();
	TestTrue(TEXT("a new spline is given an id"), First->SourceId.IsValid());

	ADreamCitySplineActor* Copy = World.SpawnActor<ADreamCitySplineActor>();
	Holding(*Copy, First->SourceId);
	TestNotEqual(TEXT("a copy that arrives with another's id is given its own"), Copy->SourceId, First->SourceId);
	TestTrue(TEXT("and the original keeps it"), Registry->Find(First->SourceId) == TArray<ADreamCitySplineActor*>{ First });

	// Of two that share an id, the one made in this session gives way to the one loaded from disk, whichever came first.
	const FGuid Shared = FGuid::NewGuid();
	ADreamCitySplineActor* Made = World.SpawnActor<ADreamCitySplineActor>();
	Holding(*Made, Shared);
	ADreamCitySplineActor* Loaded = World.SpawnActor<ADreamCitySplineActor>();
	Loaded->SetFlags(RF_WasLoaded);
	Holding(*Loaded, Shared);
	TestEqual(TEXT("the one from disk keeps its id"), Loaded->SourceId, Shared);
	TestNotEqual(TEXT("the one made here is given another"), Made->SourceId, Shared);

	// Two from disk keep theirs; the compile reports them.
	ADreamCitySplineActor* Other = World.SpawnActor<ADreamCitySplineActor>();
	Other->SetFlags(RF_WasLoaded);
	Holding(*Other, Shared);
	TestEqual(TEXT("two from disk keep the id they share"), Registry->Find(Shared).Num(), 2);

	Loaded->SetActorLabel(TEXT("A"));
	Loaded->SetFolderPath(TEXT("Island"));
	Other->SetActorLabel(TEXT("B"));
	Other->SetFolderPath(TEXT("Island"));
	const FDreamCityLevelSplines Level(World);
	const FDreamCityDctResult Result = DreamCity::Dct::Compile(TwoRoads, &Level);
	const FDreamCityDiagnostic* Found = Result.Diagnostics.FindByPredicate([](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Code == DreamCity::DctCodes::SplineIdShared; });
	TestTrue(TEXT("DCT8004 names both, as the outliner does"), Found && Found->Message.Contains(TEXT("Island/A")) && Found->Message.Contains(TEXT("Island/B")));
	TestTrue(TEXT("and not by the map they are in, which a copy of the map changes"), Found && !Found->Message.Contains(World.GetPackage()->GetName()));
	Loaded->ClearFlags(RF_WasLoaded);
	Other->ClearFlags(RF_WasLoaded);
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
