// Copyright DreamMoon. All Rights Reserved.

// Riding a city's line (UDreamCityRideStreaming, Far.md): the points ahead of a train loaded round -- from where it is, as far
// as it runs in the lead, evenly; round a loop coming round, on an open line to its end, either way along it -- and a world's
// rides, each a source a point, dropped when ended or no longer told of.

#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityRideStreaming.h"
#include "DreamCityTransit.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityRideStreamingTests
{
	/** A square line 1 km a side, a loop or not. */
	FDreamCityRail Square(const bool bLoop)
	{
		FDreamCityRail Line;
		Line.Name = TEXT("Ring");
		Line.Layer = 1;
		Line.bLoop = bLoop;
		Line.Points = { FVector(0.0, 0.0, 1200.0), FVector(100000.0, 0.0, 1200.0), FVector(100000.0, 100000.0, 1200.0), FVector(0.0, 100000.0, 1200.0) };
		return Line;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRideAheadTest, "DreamCity.Far.Ride.ThePointsAheadOfATrainFromWhereItIsAsFarAsItRunsInTheLead",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityRideAheadTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityRideStreamingTests;
	const FDreamCityRail Loop = Square(true);
	const double Length = DreamCity::Transit::LengthOf(Loop);
	TestEqual(TEXT("round the square"), Length, 400000.0);
	// 25 m/s for 8 s: 200 m ahead, a point every 25.6 m or nearer.
	const TArray<FVector> Ahead = DreamCity::Far::RideAheadOf(Loop, 10000.0, 1, 2500.0, 8.0, 2560.0);
	TestEqual(TEXT("from where it is, evenly to 200 m on"), Ahead.Num(), 9);
	TestTrue(TEXT("the first where it is"), FVector::Dist(Ahead[0], FVector(10000.0, 0.0, 1200.0)) < 1.0);
	TestTrue(TEXT("the last 200 m on"), FVector::Dist(Ahead.Last(), FVector(30000.0, 0.0, 1200.0)) < 1.0);
	// Near where the loop closes: on past it, round again.
	const TArray<FVector> Round = DreamCity::Far::RideAheadOf(Loop, Length - 5000.0, 1, 2500.0, 8.0, 5000.0);
	TestTrue(TEXT("round a loop, coming round"), FVector::Dist(Round.Last(), FVector(15000.0, 0.0, 1200.0)) < 1.0);
	// The other way.
	const TArray<FVector> Back = DreamCity::Far::RideAheadOf(Loop, 10000.0, -1, 2500.0, 8.0, 5000.0);
	TestTrue(TEXT("the other way along it"), FVector::Dist(Back.Last(), FVector(0.0, 10000.0, 1200.0)) < 1.0);
	// An open line: no further than its end.
	const FDreamCityRail Open = Square(false);
	const TArray<FVector> End = DreamCity::Far::RideAheadOf(Open, DreamCity::Transit::LengthOf(Open) - 5000.0, 1, 2500.0, 8.0, 2000.0);
	TestTrue(TEXT("an open line, to its end"), FVector::Dist(End.Last(), FVector(0.0, 100000.0, 1200.0)) < 1.0);
	TestEqual(TEXT("in as few points as reach it"), End.Num(), 4);
	TestEqual(TEXT("standing still, where it is alone"), DreamCity::Far::RideAheadOf(Loop, 10000.0, 1, 0.0, 8.0, 2560.0).Num(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRideStreamingTest, "DreamCity.Far.Ride.AWorldsRidesASourceAPointDroppedWhenEndedOrNoLongerToldOf",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRideStreamingTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityRideStreamingTests;
	DreamCityTests::FPhysicsWorld World(/*bPlayed*/ true);
	UDreamCityRideStreaming* Rides = World.Get().GetSubsystem<UDreamCityRideStreaming>();
	if (!TestNotNull(TEXT("a play world's rides"), Rides))
	{
		return false;
	}
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	Data->Transit.Lines.Add(Square(true));
	ADreamCityActor* City = World.Get().SpawnActor<ADreamCityActor>();
	City->City = Data.Get();
	TestFalse(TEXT("no line so named, no ride"), Rides->SetRide(TEXT("Train"), City, TEXT("Elsewhere"), 0.0f, 2500.0f));
	TestTrue(TEXT("a ride along its line"), Rides->SetRide(TEXT("Train"), City, TEXT("Ring"), 10000.0f, 2500.0f));
	TArray<FWorldPartitionStreamingSource> Sources;
	Rides->SourcesNow(Sources);
	TestTrue(TEXT("a source a point ahead"), Sources.Num() >= 2);
	TestTrue(TEXT("round the train first"), !Sources.IsEmpty() && FVector::Dist(Sources[0].Location, FVector(10000.0, 0.0, 1200.0)) < 1.0);
	TestTrue(TEXT("each a sphere of the range"), !Sources.IsEmpty() && Sources[0].Shapes.Num() == 1 && FMath::IsNearlyEqual(Sources[0].Shapes[0].Radius, DreamCity::Far::RideRange * 100.0f));
	Rides->EndRide(TEXT("Train"));
	Sources.Reset();
	Rides->SourcesNow(Sources);
	TestEqual(TEXT("ended, none"), Sources.Num(), 0);
	// Told of no more: dropped after a moment.
	Rides->SetRide(TEXT("Train"), City, TEXT("Ring"), 10000.0f, 2500.0f);
	FPlatformProcess::Sleep(static_cast<float>(DreamCity::Far::RideStale) + 0.3f);
	Sources.Reset();
	Rides->SourcesNow(Sources);
	TestEqual(TEXT("no longer told of, none"), Sources.Num(), 0);
	return true;
}

#endif
