// Copyright DreamMoon. All Rights Reserved.

// Where people come with ways shut (Crowd.md, Where people come): only where the viewers can walk to, and as far past what
// is shut as is in sight of it; as many where they can walk as before, more where they were too few to go round; those left
// beyond out of sight taken away.

#include "DreamCityCrossings.h"
#include "DreamCityCrowdSim.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityVehicleSim.h"
#include "Fixtures/DreamCityAgentFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityCrowdReachTests
{
	constexpr double Step = 1.0 / 30.0;

	/** How far past the line people may stand, by the crow's flight: in sight past it along the walkways, and across them. */
	constexpr double Slack = 500.0;

	/**
	 * The test grid -- its streets west and east at x = -100 m and 100 m, south and north at y = -60 m and 60 m -- and a line
	 * at x = 0 that parts it: the south and north streets' walkways shut where they cross it, ways over the roads too.
	 */
	struct FTown
	{
		FDreamCityLayout Layout;
		TSharedPtr<const FDreamCityWalkGraph> Walks;
		TSharedPtr<const FDreamCityCrossings> Crossings;
		TArray<FDreamCityShutEdge> Line;
		double Z = 0.0;

		explicit FTown(FAutomationTestBase& Test)
			: Layout(DreamCityTests::LayAgentGrid(Test))
		{
			Walks = MakeShared<const FDreamCityWalkGraph>(Layout.Traffic);
			const FDreamCityLaneGraph Lanes(Layout.Traffic);
			Crossings = MakeShared<const FDreamCityCrossings>(Layout.Traffic, Lanes, *Walks);
			Z = Walks->GetNodes().IsEmpty() ? 0.0 : Walks->GetNodes()[0].Z;
			Line = Walks->EdgesAcross(FVector(0.0, 0.0, Z), FVector(1.0, 0.0, 0.0), 34000.0, Z - 500.0, Z + 500.0);
		}

		/** A viewer near the line, west of it by the south street: one who sees no one. */
		TArray<FDreamCityViewer> Viewers() const
		{
			FDreamCityViewer Viewer;
			Viewer.Location = FVector(-3000.0, -6000.0, Z + 200.0);
			return { Viewer };
		}
	};

	FDreamCityCrowdSettings Settings(const int32 MaxPeople, const double Density, const double Past = 8000.0)
	{
		FDreamCityCrowdSettings Settings;
		Settings.MaxPeople = MaxPeople;
		Settings.Density = Density;
		Settings.SpawnRadius = 20000.0;
		Settings.DespawnRadius = 1.0e6;
		Settings.SpawnsPerStep = 8;
		Settings.SeenPastBlockade = Past;
		return Settings;
	}

	/** What a crowd had in it, counted each second. */
	struct FCount
	{
		double West = 0.0;
		int32 Seconds = 0;
		int32 EastNear = 0;
		/** East of the line further than it is in sight past it: on any second, and at the most. */
		int32 EastFar = 0;
		int32 MostEastFar = 0;
		/** Anyone where the crowd says no one is to be. */
		int32 Misplaced = 0;

		double MeanWest() const
		{
			return Seconds > 0 ? West / Seconds : 0.0;
		}
	};

	/** Steps the crowd on for Seconds, counting from From seconds on. */
	void Run(FDreamCityCrowdSim& Crowd, const TArray<FDreamCityViewer>& Viewers, const int32 Seconds, const int32 From, FCount& Count, const double Past)
	{
		for (int32 Second = 0; Second < Seconds; ++Second)
		{
			for (int32 Round = 0; Round < 30; ++Round)
			{
				Crowd.Step(Step, Viewers, nullptr);
			}
			if (Second < From)
			{
				continue;
			}
			int32 West = 0;
			int32 Far = 0;
			Crowd.GetPeople().ForEach([&](const int32, const FDreamCityPerson& Person)
			{
				const FVector Where = Crowd.LocationOf(Person.Place);
				West += Where.X < 0.0;
				Count.EastNear += Where.X >= 0.0 && Where.X <= Past + Slack;
				Far += Where.X > Past + Slack;
				Count.Misplaced += !Crowd.MayBeAt(Person.Place.Edge, Person.Place.Distance);
			});
			Count.West += West;
			Count.EastFar += Far;
			Count.MostEastFar = FMath::Max(Count.MostEastFar, Far);
			++Count.Seconds;
		}
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCrowdReachComeTest, "DreamCity.Crowd.Reach.PeopleComeOnlyWhereTheViewersCanWalkToOrInSightPastAWayShut",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityCrowdReachComeTest::RunTest(const FString& Parameters)
	{
		const FTown Town(*this);
		if (!TestTrue(TEXT("the line shuts the walkways of the south and north streets"), Town.Line.Num() >= 4))
		{
			return false;
		}
		// Nothing shut: people either side of the line, far beyond it too.
		FCount Open;
		{
			FDreamCityCrowdSim Crowd(Town.Walks.ToSharedRef(), Town.Crossings, {}, Settings(400, 40.0), 21);
			Run(Crowd, Town.Viewers(), 120, 60, Open, 8000.0);
		}
		TestTrue(FString::Printf(TEXT("with nothing shut, people far east of the line (%d)"), Open.MostEastFar), Open.MostEastFar > 0);
		// Shut from the start: west of it as many as before, east only within sight of it.
		FCount Shut;
		{
			FDreamCityCrowdSim Crowd(Town.Walks.ToSharedRef(), Town.Crossings, {}, Settings(400, 40.0), 21);
			Crowd.SetShut(Town.Line);
			Run(Crowd, Town.Viewers(), 120, 0, Shut, 8000.0);
			FCount Late;
			Run(Crowd, Town.Viewers(), 60, 0, Late, 8000.0);
			Shut.West = Late.West;
			Shut.Seconds = Late.Seconds;
			Shut.EastFar += Late.EastFar;
			Shut.EastNear += Late.EastNear;
			Shut.Misplaced += Late.Misplaced;
		}
		TestEqual(TEXT("none further east than is in sight past it"), Shut.EastFar, 0);
		TestTrue(FString::Printf(TEXT("some in sight past it (%d over the seconds)"), Shut.EastNear), Shut.EastNear > 0);
		TestEqual(TEXT("none where the crowd says none is to be"), Shut.Misplaced, 0);
		const double Ratio = Open.MeanWest() > 0.0 ? Shut.MeanWest() / Open.MeanWest() : 0.0;
		TestTrue(FString::Printf(TEXT("west of it as many as with nothing shut, within 15%% (%.1f against %.1f)"), Shut.MeanWest(), Open.MeanWest()),
			FMath::Abs(Ratio - 1.0) <= 0.15);
		AddInfo(FString::Printf(TEXT("west %.1f open, %.1f shut; east within sight %d"), Open.MeanWest(), Shut.MeanWest(), Shut.EastNear));
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCrowdReachShareTest, "DreamCity.Crowd.Reach.AsManyAsMayBeGoWhereTheViewersCanWalkAndNoneBeyond",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityCrowdReachShareTest::RunTest(const FString& Parameters)
	{
		const FTown Town(*this);
		// Fewer may be than the walkways would have: with nothing shut they go round all of them.
		FCount Open;
		FCount Shut;
		{
			FDreamCityCrowdSim Crowd(Town.Walks.ToSharedRef(), Town.Crossings, {}, Settings(40, 200.0), 23);
			Run(Crowd, Town.Viewers(), 120, 60, Open, 8000.0);
		}
		{
			FDreamCityCrowdSim Crowd(Town.Walks.ToSharedRef(), Town.Crossings, {}, Settings(40, 200.0), 23);
			Crowd.SetShut(Town.Line);
			Run(Crowd, Town.Viewers(), 120, 60, Shut, 8000.0);
		}
		TestTrue(FString::Printf(TEXT("more west of it with the far side shut (%.1f against %.1f)"), Shut.MeanWest(), Open.MeanWest()),
			Shut.MeanWest() >= Open.MeanWest() * 1.2);
		TestEqual(TEXT("none further east than is in sight past it"), Shut.EastFar, 0);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCrowdReachLeftTest, "DreamCity.Crowd.Reach.ThoseLeftBeyondAWayShutOutOfSightAreTakenAway",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityCrowdReachLeftTest::RunTest(const FString& Parameters)
	{
		const FTown Town(*this);
		for (const double Past : { 8000.0, 0.0 })
		{
			FDreamCityCrowdSim Crowd(Town.Walks.ToSharedRef(), Town.Crossings, {}, Settings(400, 40.0, Past), 25);
			FCount Before;
			Run(Crowd, Town.Viewers(), 60, 59, Before, Past);
			TestTrue(FString::Printf(TEXT("%.0f m: people far east of the line before it is shut (%d)"), Past / 100.0, Before.EastFar), Before.EastFar > 0);
			// Shut: those beyond, all out of sight, gone at the next step; none come there after.
			Crowd.SetShut(Town.Line);
			FCount After;
			Run(Crowd, Town.Viewers(), 30, 0, After, Past);
			TestEqual(FString::Printf(TEXT("%.0f m: none further east than is in sight past it"), Past / 100.0), After.EastFar, 0);
			TestEqual(FString::Printf(TEXT("%.0f m: none where the crowd says none is to be"), Past / 100.0), After.Misplaced, 0);
			// Opened again: they come there again.
			Crowd.SetShut({});
			FCount Opened;
			Run(Crowd, Town.Viewers(), 90, 60, Opened, Past);
			TestTrue(FString::Printf(TEXT("%.0f m: far east of it again once it opens (%d)"), Past / 100.0, Opened.MostEastFar), Opened.MostEastFar > 0);
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrafficReachTest, "DreamCity.Crowd.Reach.NoVehicleComesPastAClosedBlockadeAndOneLeftThereOutOfSightGoes",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityTrafficReachTest::RunTest(const FString& Parameters)
	{
		const FTown Town(*this);
		const TSharedRef<const FDreamCityLaneGraph> Lanes = MakeShared<const FDreamCityLaneGraph>(Town.Layout.Traffic);
		TBitArray<> Line(false, Lanes->GetTracks().Num());
		for (const int32 Track : Lanes->TracksAcross(FVector(0.0, 0.0, Town.Z), FVector(1.0, 0.0, 0.0), 34000.0, Town.Z - 500.0, Town.Z + 500.0))
		{
			Line[Track] = true;
		}
		if (!TestTrue(TEXT("the line crosses the south and north streets' lanes"), Line.CountSetBits() >= 3))
		{
			return false;
		}
		FDreamCityTrafficSettings Settings;
		Settings.Density = 40.0;
		Settings.MaxVehicles = 200;
		Settings.SpawnRadius = 30000.0;
		Settings.DespawnRadius = 1.0e6;
		FDreamCityVehicleSim Traffic(Lanes, {}, {}, Settings, 31);
		const TArray<FDreamCityViewer> Viewers = Town.Viewers();
		// East of the line, on a lane it does not cross, each second; and at the most.
		const auto Run = [&](const int32 Seconds, int32& OutEast, int32& OutWest)
		{
			OutEast = 0;
			OutWest = 0;
			for (int32 Second = 0; Second < Seconds; ++Second)
			{
				for (int32 Round = 0; Round < 30; ++Round)
				{
					Traffic.Step(Step, Viewers);
				}
				Traffic.GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& Vehicle)
				{
					const FVector Where = Lanes->PointAt(Vehicle.Place.Track, Vehicle.Place.Distance);
					OutEast += Where.X > Slack && !Line[Vehicle.Place.Track];
					OutWest += Where.X < 0.0;
				});
			}
		};
		int32 East = 0;
		int32 West = 0;
		Run(60, East, West);
		TestTrue(FString::Printf(TEXT("with nothing shut, vehicles east of the line (%d over the seconds)"), East), East > 0);
		// Shut: those east out of sight gone, none come there; west as ever.
		Traffic.SetShut(Line);
		Run(60, East, West);
		TestEqual(TEXT("none east of the line but on a lane it crosses"), East, 0);
		TestTrue(FString::Printf(TEXT("vehicles west of it still (%d over the seconds)"), West), West > 0);
		// Opened: they come there again.
		Traffic.SetShut(TBitArray<>());
		Run(90, East, West);
		TestTrue(FString::Printf(TEXT("east of it again once it opens (%d)"), East), East > 0);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCrowdReachSameTest, "DreamCity.Crowd.Reach.TheSameSeedAndWaysShutMakeTheSameCrowd",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityCrowdReachSameTest::RunTest(const FString& Parameters)
	{
		const FTown Town(*this);
		uint32 Digests[2] = {};
		for (uint32& Digest : Digests)
		{
			FDreamCityCrowdSim Crowd(Town.Walks.ToSharedRef(), Town.Crossings, {}, Settings(400, 40.0), 27);
			FCount Count;
			Run(Crowd, Town.Viewers(), 20, 20, Count, 8000.0);
			Crowd.SetShut(Town.Line);
			Run(Crowd, Town.Viewers(), 20, 20, Count, 8000.0);
			Digest = Crowd.Digest();
		}
		TestEqual(TEXT("the same"), Digests[0], Digests[1]);
		return true;
	}
}

#endif
