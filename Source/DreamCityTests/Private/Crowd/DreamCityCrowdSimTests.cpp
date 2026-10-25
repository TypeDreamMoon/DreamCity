// Copyright DreamMoon. All Rights Reserved.

// The city's people as numbers: they walk the walkways, round corners and over roads, keep to their side and never walk
// into each other along a walkway, nor for long where walkways meet, nor two coming at each other round a sharp corner; over a road at lights they start only on red for it, and the traffic never drives onto a crossing anyone
// is on; the same seed, viewers and traffic make the same people, another seed others; people come round the viewers where
// none sees them and go where none does; someone whose place is told from outside is left where they are, and walks on
// once put back; and a policy chooses which way people go on and whether they cross.

#include "DreamCityCrossings.h"
#include "DreamCityCrowdSim.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityVehicleSim.h"
#include "Fixtures/DreamCityAgentFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityCrowdSimTests
{
	constexpr double Step = 1.0 / 30.0;

	/** Busier than a game's, for a city 400 m by 300 m. */
	FDreamCityCrowdSettings Settings()
	{
		FDreamCityCrowdSettings Out;
		Out.MaxPeople = 150;
		Out.Density = 120.0;
		Out.SpawnRadius = 15000.0;
		Out.MinSpawnDistance = 3000.0;
		Out.DespawnRadius = 18000.0;
		Out.ViewDistance = 20000.0;
		return Out;
	}

	FDreamCityTrafficSettings TrafficSettings()
	{
		FDreamCityTrafficSettings Out;
		Out.MaxVehicles = 60;
		Out.Density = 30.0;
		Out.SpawnRadius = 15000.0;
		Out.MinSpawnDistance = 3000.0;
		Out.DespawnRadius = 18000.0;
		Out.ViewDistance = 20000.0;
		return Out;
	}

	/** A viewer at a point, looking along +X, 90 degrees across. */
	FDreamCityViewer ViewerAt(const FVector& Where)
	{
		FDreamCityViewer Viewer;
		Viewer.Location = Where;
		Viewer.Forward = FVector::ForwardVector;
		Viewer.HalfFieldOfView = FMath::DegreesToRadians(45.0);
		return Viewer;
	}

	/** The grid's graphs. */
	struct FGraphs
	{
		TSharedPtr<const FDreamCityLaneGraph> Lanes;
		TSharedPtr<const FDreamCityWalkGraph> Walks;
		TSharedPtr<const FDreamCityCrossings> Crossings;

		explicit FGraphs(const FDreamCityLayout& Layout)
			: Lanes(MakeShared<const FDreamCityLaneGraph>(Layout.Traffic))
			, Walks(MakeShared<const FDreamCityWalkGraph>(Layout.Traffic))
			, Crossings(MakeShared<const FDreamCityCrossings>(Layout.Traffic, *Lanes, *Walks))
		{
		}
	};

	/** People on the grid, and traffic on it where bTraffic, stepped together: the people's crossings stopping the traffic. */
	struct FStreets
	{
		FGraphs Graphs;
		FDreamCityCrowdSim Crowd;
		TOptional<FDreamCityVehicleSim> Traffic;

		FStreets(const FDreamCityLayout& Layout, const uint64 Seed, const bool bTraffic, const FDreamCityCrowdSettings& People = Settings())
			: Graphs(Layout)
			, Crowd(Graphs.Walks.ToSharedRef(), Graphs.Crossings, {}, People, Seed)
		{
			if (bTraffic)
			{
				Traffic.Emplace(Graphs.Lanes.ToSharedRef(), TArray<double>(), TArray<FDreamCityVehicleKind>(), TrafficSettings(), Seed);
			}
		}

		void Populate(TConstArrayView<FDreamCityViewer> Viewers)
		{
			Crowd.Populate(Viewers);
			if (Traffic)
			{
				Traffic->Populate(Viewers);
			}
		}

		void Step(TConstArrayView<FDreamCityViewer> Viewers)
		{
			Crowd.Step(DreamCityCrowdSimTests::Step, Viewers, Traffic.GetPtrOrNull());
			if (Traffic)
			{
				TArray<FDreamCityObstacle> Obstacles;
				Crowd.GatherObstacles(Obstacles);
				Traffic->SetObstacles(MoveTemp(Obstacles));
				Traffic->Step(DreamCityCrowdSimTests::Step, Viewers);
			}
		}
	};
}

using namespace DreamCityCrowdSimTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCrowdSimWalkTest, "DreamCity.Crowd.Sim.PeopleWalkTheWalkwaysKeepToTheirSideAndNeverWalkIntoEachOther",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCrowdSimWalkTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout Layout = DreamCityTests::LayAgentGrid(*this);
	FStreets Streets(Layout, 7, /*bTraffic*/ false);
	const FDreamCityCrowdSim& Crowd = Streets.Crowd;
	const TArray<FDreamCityViewer> Viewers = { ViewerAt(FVector(0.0, 0.0, 1000.0)) };
	Streets.Populate(Viewers);
	if (!TestTrue(FString::Printf(TEXT("the walkways round the viewer fill with people: %d"), Crowd.GetPeople().Num()), Crowd.GetPeople().Num() > 40))
	{
		return true;
	}
	const TArray<FDreamCityWalkEdge>& Edges = Crowd.GetWalks().GetEdges();

	int32 Off = 0;
	int32 Overlaps = 0;
	int32 Longest = 0;
	TMap<TPair<uint32, uint32>, int32> Touched;
	int32 Speeding = 0;
	int32 Walking = 0;
	int32 OnTheirSide = 0;
	TMap<EDreamCityWalkwayKind, int32> Entered;
	double Walked = 0.0;
	for (int32 Round = 0; Round < 30 * 90; ++Round)
	{
		Streets.Step(Viewers);
		TMap<int32, TArray<int32>> ByEdge;
		Crowd.GetPeople().ForEach([&](const int32 Slot, const FDreamCityPerson& Person)
		{
			const FDreamCityWalkEdge& Edge = Edges[Person.Place.Edge];
			const double Room = Edge.Width * 0.5 - Crowd.GetKinds()[Person.Kind].Radius;
			Off += Person.Place.Distance < -0.01 || Person.Place.Distance > Edge.Length + 0.01 || FMath::Abs(Person.Place.Side) > Room ? 1 : 0;
			Speeding += Person.Speed > Person.Pace * Crowd.GetSettings().CrossingHurry + 0.01 ? 1 : 0;
			Walked += Person.Speed * Step;
			if (Person.Previous.Edge != Person.Place.Edge)
			{
				++Entered.FindOrAdd(Edge.Kind);
			}
			if (Person.Speed > 30.0 && Edge.Kind == EDreamCityWalkwayKind::Sidewalk)
			{
				++Walking;
				OnTheirSide += (Person.Place.bForward ? Person.Place.Side : -Person.Place.Side) > 0.0 ? 1 : 0;
			}
			ByEdge.FindOrAdd(Person.Place.Edge).Add(Slot);
		});
		// No two on a walkway closer than the room they take; where walkways meet, never for long.
		TMap<TPair<uint32, uint32>, int32> Touching;
		for (const TPair<int32, TArray<int32>>& On : ByEdge)
		{
			const double Length = Edges[On.Key].Length;
			for (int32 A = 0; A < On.Value.Num(); ++A)
			{
				for (int32 B = A + 1; B < On.Value.Num(); ++B)
				{
					const FDreamCityPerson& PA = Crowd.GetPeople()[On.Value[A]];
					const FDreamCityPerson& PB = Crowd.GetPeople()[On.Value[B]];
					const double Both = Crowd.GetKinds()[PA.Kind].Radius + Crowd.GetKinds()[PB.Kind].Radius;
					if (FVector::Dist2D(Crowd.LocationOf(PA.Place), Crowd.LocationOf(PB.Place)) >= Both - 2.0)
					{
						continue;
					}
					const auto AtEnd = [Length, Both](const FDreamCityPersonPlace& Place) { return Place.Distance < Both * 2.0 || Length - Place.Distance < Both * 2.0; };
					if (!AtEnd(PA.Place) && !AtEnd(PB.Place))
					{
						++Overlaps;
					}
					const TPair<uint32, uint32> Pair(FMath::Min(PA.Number, PB.Number), FMath::Max(PA.Number, PB.Number));
					Touching.Add(Pair, Touched.FindRef(Pair) + 1);
				}
			}
		}
		for (const TPair<TPair<uint32, uint32>, int32>& Pair : Touching)
		{
			Longest = FMath::Max(Longest, Pair.Value);
		}
		Touched = MoveTemp(Touching);
	}
	TestEqual(TEXT("everyone stays on their walkway"), Off, 0);
	TestEqual(TEXT("no faster than they like to walk"), Speeding, 0);
	TestEqual(TEXT("nobody walks into anybody along a walkway"), Overlaps, 0);
	TestTrue(FString::Printf(TEXT("nor where walkways meet for long: %.2f s at most"), Longest * Step), Longest * Step <= 1.0);
	TestTrue(FString::Printf(TEXT("they walk: %.0f m in all"), Walked / 100.0), Walked > 100000.0);
	TestTrue(FString::Printf(TEXT("along sidewalks, round corners and over roads: %d, %d, %d"), Entered.FindRef(EDreamCityWalkwayKind::Sidewalk),
		Entered.FindRef(EDreamCityWalkwayKind::Corner), Entered.FindRef(EDreamCityWalkwayKind::Crossing)),
		Entered.FindRef(EDreamCityWalkwayKind::Sidewalk) > 10 && Entered.FindRef(EDreamCityWalkwayKind::Corner) > 10 && Entered.FindRef(EDreamCityWalkwayKind::Crossing) > 10);
	TestTrue(FString::Printf(TEXT("keeping to their right: %d of %d"), OnTheirSide, Walking), Walking > 0 && OnTheirSide > Walking * 9 / 10);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCrowdSimRoundTheCornerTest, "DreamCity.Crowd.Sim.TwoComingAtEachOtherRoundASharpCornerKeepClear",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCrowdSimRoundTheCornerTest::RunTest(const FString& Parameters)
{
	// Round a corner drawn in a few points the walkway bends sharply: two coming at each other along it, on its two arms,
	// face across each other where they stand, as though their ways crossed. Two at a time, one from each end, each with a
	// side of their own to keep, on every such corner.
	const FDreamCityLayout Layout = DreamCityTests::LayAgentGrid(*this);
	const FDreamCityWalkGraph Probe(Layout.Traffic);
	TArray<int32> Corners;
	for (int32 Edge = 0; Edge < Layout.Traffic.Walkways.Num(); ++Edge)
	{
		const FDreamCityWalkEdge& Way = Probe.GetEdges()[Edge];
		if (Way.Kind == EDreamCityWalkwayKind::Corner && Way.Points.Num() >= 3 && Way.Length > 500.0
			&& FVector::DotProduct((Way.Points[1] - Way.Points[0]).GetSafeNormal2D(), (Way.Points.Last() - Way.Points[Way.Points.Num() - 2]).GetSafeNormal2D()) < 0.5)
		{
			Corners.Add(Edge);
		}
	}
	if (!TestTrue(FString::Printf(TEXT("sharp corners: %d"), Corners.Num()), Corners.Num() > 0))
	{
		return true;
	}
	int32 Met = 0;
	int32 Into = 0;
	// Each seed gives the two the sides they keep: some near the middle, where only stepping aside keeps them clear.
	for (uint64 Seed = 1; Seed <= 24; ++Seed)
	{
		for (const int32 Edge : Corners)
		{
			for (const bool bStartFirst : { true, false })
			{
				FDreamCityCrowdSettings People = Settings();
				People.MaxPeople = 0;
				FStreets Streets(Layout, Seed, /*bTraffic*/ false, People);
				FDreamCityCrowdSim& Crowd = Streets.Crowd;
				const double Length = Crowd.GetWalks().GetEdges()[Edge].Length;
				FDreamCityPersonPlace From;
				From.Edge = Edge;
				From.Distance = 50.0;
				From.bForward = true;
				FDreamCityPersonPlace To = From;
				To.Distance = Length - 50.0;
				To.bForward = false;
				// Whoever is made first is let by where ways cross: either of them.
				const FDreamCityAgentHandle First = Crowd.Add(bStartFirst ? From : To);
				const FDreamCityAgentHandle Second = Crowd.Add(bStartFirst ? To : From);
				const FDreamCityAgentHandle A = bStartFirst ? First : Second;
				const FDreamCityAgentHandle B = bStartFirst ? Second : First;
				bool bPassed = false;
				for (int32 Round = 0; Round < 30 * 10; ++Round)
				{
					Streets.Step({});
					const FDreamCityPerson* PA = Crowd.GetPeople().Find(A);
					const FDreamCityPerson* PB = Crowd.GetPeople().Find(B);
					if (!PA || !PB || PA->Place.Edge != Edge || PB->Place.Edge != Edge)
					{
						break;
					}
					const double Both = Crowd.GetKinds()[PA->Kind].Radius + Crowd.GetKinds()[PB->Kind].Radius;
					Into += FVector::Dist2D(Crowd.LocationOf(PA->Place), Crowd.LocationOf(PB->Place)) < Both - 2.0 ? 1 : 0;
					bPassed |= PA->Place.Distance > PB->Place.Distance;
				}
				Met += bPassed ? 1 : 0;
			}
		}
	}
	TestTrue(FString::Printf(TEXT("they pass each other on it: %d times"), Met), Met >= Corners.Num() * 24);
	TestEqual(TEXT("and never walk into each other"), Into, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCrowdSimCrossingTest, "DreamCity.Crowd.Sim.PeopleCrossOnRedAndTrafficNeverDrivesOntoThem",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCrowdSimCrossingTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout Layout = DreamCityTests::LayAgentGrid(*this);
	FStreets Streets(Layout, 3, /*bTraffic*/ true);
	const FDreamCityCrowdSim& Crowd = Streets.Crowd;
	const FDreamCityVehicleSim& Traffic = *Streets.Traffic;
	const FDreamCityCrossings& Crossings = *Streets.Graphs.Crossings;
	const TArray<FDreamCityWalkEdge>& Edges = Crowd.GetWalks().GetEdges();
	const TArray<FDreamCityViewer> Viewers = { ViewerAt(FVector(0.0, 0.0, 1000.0)) };
	Streets.Populate(Viewers);

	int32 Crossed = 0;
	int32 NotOnRed = 0;
	int32 DroveOn = 0;
	int32 Stopped = 0;
	for (int32 Round = 0; Round < 30 * 180; ++Round)
	{
		// The lights, and who is on which crossing, as the step starts.
		TMap<int32, EDreamCitySignal> Lights;
		TSet<int32> Taken;
		for (const FDreamCityCrossing& Crossing : Crossings.GetCrossings())
		{
			EDreamCitySignal Signal = EDreamCitySignal::None;
			double For = 0.0;
			if (Traffic.LightOf(Crossing.Node, Crossing.Road, Signal, For))
			{
				Lights.Add(Crossing.Edge, Signal);
			}
		}
		Crowd.GetPeople().ForEach([&](const int32, const FDreamCityPerson& Person)
		{
			if (Edges[Person.Place.Edge].Kind == EDreamCityWalkwayKind::Crossing)
			{
				Taken.Add(Person.Place.Edge);
			}
		});

		Streets.Step(Viewers);

		Crowd.GetPeople().ForEach([&](const int32, const FDreamCityPerson& Person)
		{
			if (Person.Previous.Edge != Person.Place.Edge && Edges[Person.Place.Edge].Kind == EDreamCityWalkwayKind::Crossing)
			{
				++Crossed;
				const EDreamCitySignal* Light = Lights.Find(Person.Place.Edge);
				NotOnRed += Light && *Light != EDreamCitySignal::Red ? 1 : 0;
			}
		});
		// Over a crossing someone was on: no vehicle's front came onto its place this step.
		for (const int32 Edge : Taken)
		{
			const double Half = Edges[Edge].Width * 0.5 + 50.0;
			for (const FDreamCityConflict& Conflict : Crossings.Find(Edge)->Conflicts)
			{
				const double ZoneStart = Conflict.AlongTrack - Half;
				Traffic.GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& Vehicle)
				{
					if (Vehicle.Place.Track != Conflict.Track)
					{
						return;
					}
					const bool bWasShort = Vehicle.Previous.Track != Conflict.Track || Vehicle.Previous.Distance <= ZoneStart + 0.01;
					if (bWasShort && Vehicle.Place.Distance > ZoneStart + 0.01)
					{
						++DroveOn;
					}
					else if (bWasShort && Vehicle.Speed < 10.0 && ZoneStart - Vehicle.Place.Distance < 300.0)
					{
						++Stopped;
					}
				});
			}
		}
	}
	TestTrue(FString::Printf(TEXT("people cross the roads: %d times"), Crossed), Crossed > 20);
	TestEqual(TEXT("at lights, only on red for the road"), NotOnRed, 0);
	TestEqual(TEXT("and no vehicle drives onto a crossing anyone is on"), DroveOn, 0);
	TestTrue(FString::Printf(TEXT("vehicles wait for them: %d vehicle-steps"), Stopped), Stopped > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCrowdSimSameTest, "DreamCity.Crowd.Sim.TheSameSeedViewersAndTrafficMakeTheSamePeople",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCrowdSimSameTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout Layout = DreamCityTests::LayAgentGrid(*this);
	const auto Run = [&](const uint64 Seed)
	{
		FStreets Streets(Layout, Seed, /*bTraffic*/ true);
		TArray<FDreamCityViewer> Viewers = { ViewerAt(FVector(-15000.0, 0.0, 1000.0)) };
		Streets.Populate(Viewers);
		for (int32 Round = 0; Round < 1800; ++Round)
		{
			// A viewer walking east across the city, turning to look about as it goes.
			Viewers[0].Location.X += 30000.0 / 1800.0;
			Viewers[0].Forward = FRotator(0.0, Round * 0.5, 0.0).Vector();
			Streets.Step(Viewers);
		}
		return HashCombine(Streets.Crowd.Digest(), Streets.Traffic->Digest());
	};
	const uint32 First = Run(5);
	TestEqual(TEXT("two runs with the same seed and viewers end the same"), Run(5), First);
	TestNotEqual(TEXT("another seed, other people"), Run(6), First);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCrowdSimPopulationTest, "DreamCity.Crowd.Sim.PeopleComeAndGoWhereNoViewerSeesThem",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCrowdSimPopulationTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout Layout = DreamCityTests::LayAgentGrid(*this);
	const FDreamCityCrowdSettings Rules = Settings();
	FStreets Streets(Layout, 9, /*bTraffic*/ false);
	FDreamCityCrowdSim& Crowd = Streets.Crowd;
	TArray<FDreamCityViewer> Viewers = { ViewerAt(FVector(0.0, 0.0, 1000.0)) };

	Streets.Step({});
	TestEqual(TEXT("with no viewer nobody comes"), Crowd.GetPeople().Num(), 0);

	Streets.Populate(Viewers);
	TestTrue(FString::Printf(TEXT("filled at once round a viewer: %d of %d asked for"), Crowd.GetPeople().Num(), Crowd.GetTarget()),
		Crowd.GetTarget() > 0 && Crowd.GetPeople().Num() >= Crowd.GetTarget() * 3 / 4 && Crowd.GetPeople().Num() <= Crowd.GetTarget());
	bool bOnSidewalks = true;
	Crowd.GetPeople().ForEach([&](const int32, const FDreamCityPerson& Person)
	{
		bOnSidewalks &= Crowd.GetWalks().GetEdges()[Person.Place.Edge].Kind != EDreamCityWalkwayKind::Crossing;
	});
	TestTrue(TEXT("on sidewalks and corners, not halfway over a road"), bOnSidewalks);

	// The viewer goes far off: everyone it no longer sees, out of reach, goes.
	Viewers[0].Location = FVector(200000.0, 0.0, 1000.0);
	for (int32 Round = 0; Round < 30; ++Round)
	{
		Streets.Step(Viewers);
	}
	TestEqual(TEXT("with the viewer far off, the people go"), Crowd.GetPeople().Num(), 0);

	// And back: new people come, a few a step, never where it looks nor right by it.
	Viewers[0].Location = FVector(0.0, 0.0, 1000.0);
	int32 SeenComing = 0;
	int32 Near = 0;
	uint32 Known = 0;
	for (int32 Round = 0; Round < 300; ++Round)
	{
		Streets.Step(Viewers);
		Crowd.GetPeople().ForEach([&](const int32 Slot, const FDreamCityPerson& Person)
		{
			if (Person.Number >= Known)
			{
				const FVector Where = Crowd.TransformOf(Slot, 1.0).GetLocation();
				SeenComing += DreamCity::Agents::IsSeen(Where, 0.0, Viewers, Rules.ViewDistance) ? 1 : 0;
				Near += FVector::Dist(Where, Viewers[0].Location) < Rules.MinSpawnDistance - 500.0 ? 1 : 0;
			}
		});
		Crowd.GetPeople().ForEach([&Known](const int32, const FDreamCityPerson& Person) { Known = FMath::Max(Known, Person.Number + 1); });
	}
	TestTrue(FString::Printf(TEXT("people come back round the viewer: %d"), Crowd.GetPeople().Num()), Crowd.GetPeople().Num() > 20);
	TestEqual(TEXT("nobody comes where the viewer looks"), SeenComing, 0);
	TestEqual(TEXT("nor right by it"), Near, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCrowdSimExternalTest, "DreamCity.Crowd.Sim.SomeoneToldFromOutsideIsLeftWhereTheyAreAndWalksOnOncePutBack",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCrowdSimExternalTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout Layout = DreamCityTests::LayAgentGrid(*this);
	FStreets Streets(Layout, 4, /*bTraffic*/ false);
	FDreamCityCrowdSim& Crowd = Streets.Crowd;
	const TArray<FDreamCityWalkEdge>& Edges = Crowd.GetWalks().GetEdges();
	int32 Sidewalk = INDEX_NONE;
	for (int32 Edge = 0; Edge < Edges.Num() && Sidewalk == INDEX_NONE; ++Edge)
	{
		Sidewalk = Edges[Edge].Kind == EDreamCityWalkwayKind::Sidewalk && Edges[Edge].Length > 5000.0 ? Edge : INDEX_NONE;
	}
	if (!TestTrue(TEXT("a long sidewalk"), Sidewalk != INDEX_NONE))
	{
		return true;
	}
	FDreamCityPersonPlace Place;
	Place.Edge = Sidewalk;
	Place.Distance = 1000.0;
	const FDreamCityAgentHandle Person = Crowd.Add(Place);
	TestTrue(TEXT("added"), Crowd.GetPeople().IsAlive(Person));

	// Told from outside -- knocked down, say -- they stay put, and are not taken away, however far the viewer.
	Crowd.SetExternal(Person, true);
	const TArray<FDreamCityViewer> Far = { ViewerAt(FVector(200000.0, 0.0, 1000.0)) };
	for (int32 Round = 0; Round < 60; ++Round)
	{
		Streets.Step(Far);
	}
	TestTrue(TEXT("left where they are"), Crowd.GetPeople().IsAlive(Person) && Crowd.GetPeople().Find(Person)->Place.Distance == 1000.0);

	// Put back further along, the crowd's again: they walk on.
	Place.Distance = 2500.0;
	Place.bForward = true;
	TestTrue(TEXT("put back"), Crowd.SetPlace(Person, Place));
	Crowd.SetExternal(Person, false);
	const TArray<FDreamCityViewer> Here = { ViewerAt(Crowd.LocationOf(Place) + FVector(0.0, 0.0, 1000.0)) };
	for (int32 Round = 0; Round < 60; ++Round)
	{
		Streets.Step(Here);
	}
	const FDreamCityPerson* Found = Crowd.GetPeople().Find(Person);
	TestTrue(TEXT("and walk on from there"), Found && Found->Place.Edge == Sidewalk && Found->Place.Distance > 2500.0 + 100.0);
	return true;
}

namespace DreamCityCrowdSimTests
{
	/** Over the road wherever there is one, but never let over it. */
	class FToTheKerb final : public IDreamCityCrowdPolicy
	{
	public:
		int32 AskedWay = 0;
		int32 AskedCross = 0;
		const FDreamCityWalkGraph* Walks = nullptr;

		virtual int32 ChooseWay(const FDreamCityCrowdSim& Crowd, const FDreamCityWayChoice& Choice, FDreamCityRandom& Random) override
		{
			++AskedWay;
			const int32 Crossing = Choice.Ways.IndexOfByPredicate([this](const int32 Way) { return Walks->GetEdges()[Way].Kind == EDreamCityWalkwayKind::Crossing; });
			return Crossing != INDEX_NONE ? Crossing : 0;
		}

		virtual bool Cross(const FDreamCityCrowdSim& Crowd, const FDreamCityCrossChoice& Choice) override
		{
			++AskedCross;
			return false;
		}

		virtual TOptional<EDreamCityHit> TakeHit(const FDreamCityHitChoice& Choice) override
		{
			return Choice.Hit;
		}

		virtual bool Dodge(const FDreamCityDodgeChoice& Choice) override
		{
			return true;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCrowdSimPolicyTest, "DreamCity.Crowd.Sim.APolicyChoosesWhichWayPeopleGoAndWhetherTheyCross",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCrowdSimPolicyTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout Layout = DreamCityTests::LayAgentGrid(*this);
	FStreets Streets(Layout, 3, /*bTraffic*/ false);
	const TSharedRef<FToTheKerb> Policy = MakeShared<FToTheKerb>();
	Policy->Walks = &Streets.Crowd.GetWalks();
	Streets.Crowd.SetPolicy(Policy);
	const TArray<FDreamCityViewer> Viewers = { ViewerAt(FVector(0.0, 0.0, 1000.0)) };
	Streets.Populate(Viewers);

	const TArray<FDreamCityWalkEdge>& Edges = Streets.Crowd.GetWalks().GetEdges();
	int32 OnACrossing = 0;
	int32 MostWaiting = 0;
	for (int32 Round = 0; Round < 30 * 60; ++Round)
	{
		Streets.Step(Viewers);
		int32 Waiting = 0;
		Streets.Crowd.GetPeople().ForEach([&](const int32, const FDreamCityPerson& Person)
		{
			OnACrossing += Edges[Person.Place.Edge].Kind == EDreamCityWalkwayKind::Crossing ? 1 : 0;
			Waiting += Person.bWaiting ? 1 : 0;
		});
		MostWaiting = FMath::Max(MostWaiting, Waiting);
	}
	TestTrue(FString::Printf(TEXT("asked which way on, and whether to cross: %d, %d"), Policy->AskedWay, Policy->AskedCross), Policy->AskedWay > 0 && Policy->AskedCross > 0);
	TestEqual(TEXT("never let over, nobody is ever on a crossing"), OnACrossing, 0);
	TestTrue(FString::Printf(TEXT("they wait at the kerbs instead: %d at most at once"), MostWaiting), MostWaiting > 5);

	// Taken away, the crowd's own choices come back, and people cross again.
	Streets.Crowd.SetPolicy(nullptr);
	int32 Crossed = 0;
	for (int32 Round = 0; Round < 30 * 60; ++Round)
	{
		Streets.Step(Viewers);
		Streets.Crowd.GetPeople().ForEach([&](const int32, const FDreamCityPerson& Person)
		{
			Crossed += Edges[Person.Place.Edge].Kind == EDreamCityWalkwayKind::Crossing ? 1 : 0;
		});
	}
	TestTrue(TEXT("its own again, people cross"), Crossed > 0);
	return true;
}

#endif
