// Copyright DreamMoon. All Rights Reserved.

// Trains standing still (UDreamCityTrainsComponent::bStatic): only those it names, each with its middle at its station's on
// its track, facing the way trains go there; the clock runs on and none of them moves, no level crossing closes and nobody
// boards. Set going, they go by their timetable from the clock's time.

#include "DreamCityData.h"
#include "DreamCityProject.h"
#include "DreamCityTrains.h"
#include "DreamCityTrainsComponent.h"
#include "DreamCityTransit.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityStaticTrainsTests
{
	/** An avenue across a tram line on the ground, north to south at x = -60 m, with a station either side of it. */
	const TCHAR* const Town = TEXT(R"DCT(import "@dreamcity/grammars/Box.dcg";

city Halt(Seed = 41)
{
    Boundary = rect(Size = (300m, 300m));
    network {
        Cross = line((-160m, 0m), (160m, 0m), Class = Avenue);
        transit {
            class Tram { Tracks = 2; Spacing = 4m; Width = 8m; Platform = 40m; PlatformWidth = 3m; Speed = 40; }
            Line = line((-60m, -140m, 0m), (-60m, 140m, 0m), Class = Tram, Level = 0);
            station Low  { Line = Line; At = 25%; }
            station High { Line = Line; At = 75%; }
        }
        class Avenue { Width = 12m; Sidewalk = 3m; Lanes = (1, 1); Crossing = 3m; }
    }
    district Town { Fill = none; Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m); Height = 10m; Grammar = Box; }
}
)DCT");

	UDreamCityData* BakeTown(FAutomationTestBase& Test)
	{
		DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
		Files.Texts.Add(TEXT("Cities/Halt.dct"), Town);
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Halt.dct"), DreamCityTests::SmallSources(Files));
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
		UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient);
		DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
		return Data;
	}

	FDreamCityTrainStand StandOf(const TCHAR* Station, const int32 Track)
	{
		FDreamCityTrainStand Stand;
		Stand.Station = Station;
		Stand.Track = Track;
		return Stand;
	}

	/** Where every car is drawn now: the instances', and the actors' shown. */
	TArray<FVector> CarsNow(UWorld& World, const UDreamCityTrainsComponent& Trains)
	{
		TArray<FVector> Out;
		if (const UInstancedStaticMeshComponent* Mesh = Trains.GetMesh())
		{
			for (int32 Instance = 0; Instance < Mesh->GetInstanceCount(); ++Instance)
			{
				FTransform Where;
				Mesh->GetInstanceTransform(Instance, Where, /*bWorldSpace*/ true);
				Out.Add(Where.GetLocation());
			}
		}
		for (TActorIterator<ADreamCityTrainCar> It(&World); It; ++It)
		{
			if (!It->IsHidden())
			{
				Out.Add(It->GetActorLocation());
			}
		}
		return Out;
	}
}

namespace DreamCityStaticTrainsTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStaticTrainsTest, "DreamCity.Traffic.Trains.TrainsStandStillAtTheirPlatformsUntilSetGoing",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStaticTrainsTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(BakeTown(*this));
	if (!TestEqual(TEXT("a line and its two stations"), Data->Transit.Stations.Num(), 2) || !TestTrue(TEXT("crossed by the avenue at a level crossing"), Data->Transit.Crossings.Num() > 0))
	{
		return false;
	}
	const FDreamCityRail& Rail = Data->Transit.Lines[0];
	const int32 Forward = DreamCity::Transit::ForwardTrack(Data->Transit, Rail);

	DreamCityTests::FPhysicsWorld World;
	AActor* Holder = World.Get().SpawnActor<AActor>();
	UDreamCityTrainsComponent* Trains = NewObject<UDreamCityTrainsComponent>(Holder);
	Trains->City = Data.Get();
	Trains->Cars = 2;
	Trains->Headway = 40.0f;
	Trains->Dwell = 5.0f;
	Trains->bStatic = true;
	Trains->StandAt = { StandOf(TEXT("Low"), 0), StandOf(TEXT("High"), 1), StandOf(TEXT("Nowhere"), 0) };
	// Beside the line between the stations, 70 m from each: their cars near enough to be actors.
	FDreamCityViewer Viewer;
	Viewer.Location = FVector(-3000.0, 0.0, 500.0);
	Viewer.Forward = FVector::ForwardVector;
	Viewer.HalfFieldOfView = FMath::DegreesToRadians(60.0);
	Trains->SetViewers({ Viewer });
	Holder->SetRootComponent(Trains);
	Trains->RegisterComponent();
	// The station the city has none of: warned of and passed by.
	AddExpectedMessage(TEXT("DCL1018"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);

	constexpr float Frame = 0.1f;
	Trains->TickComponent(Frame, LEVELTICK_All, nullptr);
	World.Tick(Frame);
	if (!TestEqual(TEXT("the trains StandAt names at stations the city has, and no other"), Trains->NumTrains(), 2))
	{
		return false;
	}

	// Each with its middle at its station's on its track, facing the way trains go on it.
	TSet<TPair<FName, int32>> Stood;
	TArray<double> Along;
	for (int32 Number = 0; Number < 2; ++Number)
	{
		FDreamCityTrainPlace Place;
		int32 Line = INDEX_NONE;
		int32 Train = INDEX_NONE;
		if (!TestTrue(TEXT("a train there"), Trains->PlaceOfTrain(Number, Place, Line, Train)) || !TestTrue(TEXT("at a station"), Data->Transit.Stations.IsValidIndex(Place.Station)))
		{
			return false;
		}
		Along.Add(Place.Along);
		Stood.Add({ Data->Transit.Stations[Place.Station].Name, Place.Track });
		const FDreamCityTrainLine& Trainline = Trains->GetLines()[Line];
		const FTransform First = Trainline.CarAt(Train, 0, Trains->GetTime());
		const FTransform Last = Trainline.CarAt(Train, Trains->Cars - 1, Trains->GetTime());
		const FVector Middle = (First.GetLocation() + Last.GetLocation()) * 0.5;
		const FVector Platform = DreamCity::Transit::OffsetAt(Rail, Data->Transit.Stations[Place.Station].Along, DreamCity::Transit::TrackOffset(Rail, Place.Track));
		const double Off = FVector::Dist2D(Middle, Platform);
		TestTrue(FString::Printf(TEXT("train %d stands with its middle at %s's on track %d: %.2f cm off"), Number, *Data->Transit.Stations[Place.Station].Name.ToString(), Place.Track, Off), Off < 5.0);
		TestEqual(TEXT("standing"), Place.Speed, 0.0);
		TestEqual(TEXT("facing the way trains go on its track"), Place.Direction, Place.Track == Forward ? 1 : -1);
		TestTrue(TEXT("its front car ahead of its last, the way it faces"), FVector::DotProduct(First.GetUnitAxis(EAxis::X), (First.GetLocation() - Last.GetLocation()).GetSafeNormal()) > 0.99);
	}
	TestTrue(TEXT("at Low on track 0 and at High on track 1"), Stood.Contains({ TEXT("Low"), 0 }) && Stood.Contains({ TEXT("High"), 1 }));
	TestTrue(FString::Printf(TEXT("their cars near the viewer are actors: %d"), Trains->NumCarActors()), Trains->NumCarActors() > 0);

	// Ten minutes: the clock runs on, nothing moves, no crossing closes.
	const TArray<FVector> Before = CarsNow(World.Get(), *Trains);
	const double StartedAt = Trains->GetTime();
	double MostMoved = 0.0;
	int32 ClosedFrames = 0;
	for (int32 Step = 0; Step < 6000; ++Step)
	{
		Trains->TickComponent(Frame, LEVELTICK_All, nullptr);
		World.Tick(Frame);
		for (int32 Number = 0; Number < Trains->NumTrains(); ++Number)
		{
			FDreamCityTrainPlace Place;
			int32 Line = INDEX_NONE;
			int32 Train = INDEX_NONE;
			if (Trains->PlaceOfTrain(Number, Place, Line, Train) && Along.IsValidIndex(Number))
			{
				MostMoved = FMath::Max(MostMoved, FMath::Abs(Place.Along - Along[Number]));
			}
		}
		for (int32 Index = 0; Index < Data->Transit.Crossings.Num(); ++Index)
		{
			ClosedFrames += Trains->IsCrossingClosed(Index) ? 1 : 0;
		}
	}
	const TArray<FVector> After = CarsNow(World.Get(), *Trains);
	double CarsMoved = 0.0;
	for (int32 Car = 0; Car < FMath::Min(Before.Num(), After.Num()); ++Car)
	{
		CarsMoved = FMath::Max(CarsMoved, FVector::Dist(Before[Car], After[Car]));
	}
	TestTrue(FString::Printf(TEXT("the clock runs on: %.1f s to %.1f s"), StartedAt, Trains->GetTime()), Trains->GetTime() > StartedAt);
	TestEqual(TEXT("still two trains"), Trains->NumTrains(), 2);
	TestTrue(FString::Printf(TEXT("none of them moves along the line: %.3f cm at most"), MostMoved), MostMoved < 0.01);
	TestEqual(TEXT("as many cars drawn"), After.Num(), Before.Num());
	TestTrue(FString::Printf(TEXT("none of their cars moves: %.3f cm at most"), CarsMoved), CarsMoved < 0.1);
	TestEqual(TEXT("no crossing closes"), ClosedFrames, 0);
	TestFalse(TEXT("nobody boards them"), Trains->Board(Holder, 0, NAME_None, 0, 1));
	TestEqual(TEXT("nobody on them"), Trains->GetPassengers().Num(), 0);

	// Set going: by the timetable, from the clock's time on.
	const double SetGoingAt = Trains->GetTime();
	Trains->SetStatic(false);
	Trains->TickComponent(Frame, LEVELTICK_All, nullptr);
	World.Tick(Frame);
	TestTrue(FString::Printf(TEXT("going on from the clock's time: %.1f s, set going at %.1f s"), Trains->GetTime(), SetGoingAt), Trains->GetTime() >= SetGoingAt);
	TestFalse(TEXT("its line on its timetable again"), Trains->GetLines()[0].IsStanding());
	TArray<double> GoingFrom;
	for (int32 Number = 0; Number < Trains->NumTrains(); ++Number)
	{
		FDreamCityTrainPlace Place;
		int32 Line = INDEX_NONE;
		int32 Train = INDEX_NONE;
		GoingFrom.Add(Trains->PlaceOfTrain(Number, Place, Line, Train) ? Place.Along : 0.0);
	}
	double MostGone = 0.0;
	int32 ClosedAfter = 0;
	for (int32 Step = 0; Step < 1200; ++Step)
	{
		Trains->TickComponent(Frame, LEVELTICK_All, nullptr);
		World.Tick(Frame);
		for (int32 Number = 0; Number < Trains->NumTrains() && Number < GoingFrom.Num(); ++Number)
		{
			FDreamCityTrainPlace Place;
			int32 Line = INDEX_NONE;
			int32 Train = INDEX_NONE;
			if (Trains->PlaceOfTrain(Number, Place, Line, Train))
			{
				MostGone = FMath::Max(MostGone, FMath::Abs(Place.Along - GoingFrom[Number]));
			}
		}
		for (int32 Index = 0; Index < Data->Transit.Crossings.Num(); ++Index)
		{
			ClosedAfter += Trains->IsCrossingClosed(Index) ? 1 : 0;
		}
	}
	TestTrue(FString::Printf(TEXT("%d trains, going: %.0f cm at most from where they were"), Trains->NumTrains(), MostGone), Trains->NumTrains() > 0 && MostGone > 1000.0);
	TestTrue(FString::Printf(TEXT("and closing the crossing as they come: %d frames"), ClosedAfter), ClosedAfter > 0);
	return true;
}
}

#endif
