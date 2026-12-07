// Copyright DreamMoon. All Rights Reserved.

// One on duty, told to pull over at a place far on, coming up behind another standing at its own delivery in the lane by the
// kerb, the lane beside free: it goes by in the lane beside, back into the lane by the kerb, and stands at its own place long
// before the other is done -- siren or none, on a wide avenue and a narrow one.

#include "DreamCityCity.h"
#include "DreamCityCrossings.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityProject.h"
#include "DreamCityTraffic.h"
#include "DreamCityVehicleSim.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityBehindDeliveryTests
{
	constexpr double Step = 1.0 / 30.0;
	constexpr double Dwell = 165.0;

	const TCHAR* const Town = TEXT(R"DCT(city Behind(Seed = 13)
{
    Boundary = rect(Size = (400m, 200m));

    network {
        Main = line((-210m, 0m), (210m, 0m), Class = Avenue);
        West = line((-130m, -110m), (-130m, 110m), Class = Street);
        East = line((130m, -110m), (130m, 110m), Class = Street);
        class Avenue { Width = WIDEm; Sidewalk = 6.5m; Lanes = (2, 2); Corner = 5m; Crossing = 4m; }
        class Street { Width = 7m; Sidewalk = 2m; Lanes = (1, 1); Corner = 2.5m; Crossing = 2.5m; }
    }

    district Town {
        Fill = none;
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
    }
}
)DCT");

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBehindDeliveryTest, "DreamCity.Life.Traffic.Duties.OneOnDutyGoesByAnotherStandingAtItsDeliveryToItsOwnPlaceFarOn",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBehindDeliveryTest::RunTest(const FString& Parameters)
{
	for (const int32 Wide : { 18, 14 })
	{
		DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
		Files.Texts.Add(TEXT("Cities/Behind.dct"), FString(Town).Replace(TEXT("WIDE"), *FString::FromInt(Wide)));
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Behind.dct"), DreamCityTests::SmallSources(Files));
		const FDreamCityLayout Layout = DreamCity::BuildCity(City.Definition);
		const TSharedRef<const FDreamCityLaneGraph> Graph = MakeShared<const FDreamCityLaneGraph>(Layout.Traffic);
		const FDreamCityWalkGraph Walks(Layout.Traffic);
		const TArray<FDreamCityTrackSpan> Crossings = FDreamCityCrossings(Layout.Traffic, *Graph, Walks).KeepClear(Walks);
		// The avenue's eastbound lane by the kerb between the two streets; the avenue going on through them.
		int32 Lane = INDEX_NONE;
		TArray<FDreamCityLaneRule> Rules;
		Rules.SetNum(Graph->NumLanes());
		for (int32 Track = 0; Track < Graph->NumLanes(); ++Track)
		{
			const FDreamCityTrack& Of = Graph->GetTrack(Track);
			FVector Along;
			const FVector Middle = Graph->PointAt(Track, Of.Length * 0.5, &Along);
			Lane = Along.X > 0.9 && Of.Left != INDEX_NONE && Of.Right == INDEX_NONE && FMath::Abs(Middle.X) < 500.0 ? Track : Lane;
			const bool bAvenue = FMath::Abs(Along.X) > 0.7;
			Rules[Track].Rank = bAvenue ? 3 : 1;
			Rules[Track].Control = bAvenue ? EDreamCityControl::Auto : EDreamCityControl::Stop;
		}
		if (!TestTrue(TEXT("the avenue's lane by the kerb"), Lane != INDEX_NONE))
		{
			return true;
		}
		FDreamCityVehicleKind Van;
		Van.Length = 500.0;
		Van.Width = 185.0;
		for (const bool bSiren : { false, true })
		{
			FDreamCityTrafficSettings Settings;
			Settings.MaxVehicles = 10;
			Settings.Density = 0.0;
			Settings.SpawnRadius = 15000.0;
			Settings.MinSpawnDistance = 3000.0;
			Settings.DespawnRadius = 60000.0;
			Settings.ViewDistance = 60000.0;
			FDreamCityVehicleSim Sim(Graph, TArray<double>(), TArray<FDreamCityVehicleKind>{ Van }, Settings, 5, TArray<bool>(), Rules);
			Sim.SetKeepClear(Crossings);
			FDreamCityViewer Viewer;
			Viewer.Location = FVector(0.0, 0.0, 1000.0);
			Viewer.Forward = FVector::ForwardVector;
			// The one ahead at its delivery; the other, once it stands, 60 m behind it, its own place 140 m past where it would
			// stop behind it.
			const double First = 7500.0;
			const double Queued = First - Van.Length - Settings.MinGap;
			double At = 0.0;
			if (!TestTrue(TEXT("a place 140 m on"), Sim.FindStoppingPlace(Lane, Queued + 14000.0, Van.Length, 100.0, At)))
			{
				return true;
			}
			const FDreamCityAgentHandle A = Sim.Add(Lane, First - 800.0, 300.0, 0);
			FDreamCityVehicleOrders Orders;
			Orders.PullOver.Track = Lane;
			Orders.PullOver.Distance = First;
			Orders.PullOver.Side = 1000.0;
			Orders.PullOver.Dwell = Dwell;
			Orders.PullOver.bHazards = true;
			Sim.SetOrders(A, Orders);
			Sim.SetGoal(A, Lane, First);
			FDreamCityAgentHandle B;
			double Began = -1.0;
			double Passed = -1.0;
			double Arrived = -1.0;
			bool bOver = false;
			bool bAheadGone = false;
			for (int32 Round = 0; Round < 30 * 300 && Arrived < 0.0; ++Round)
			{
				Sim.Step(Step, { Viewer });
				const double Now = Sim.GetTime();
				const FDreamCityVehicle* Ahead = Sim.GetVehicles().Find(A);
				const bool bStanding = Ahead && Ahead->PullStage == EDreamCityPullStage::Standing;
				if (bStanding && Began < 0.0)
				{
					Began = Now;
					B = Sim.Add(Lane, Queued - 6000.0 + 200.0, 800.0, 0);
					FDreamCityVehicleOrders Its = Orders;
					Its.bPriority = bSiren;
					Its.PullOver.Distance = At;
					Its.PullOver.Dwell = 1000.0;
					Sim.SetOrders(B, Its);
					Sim.SetGoal(B, Lane, At);
					continue;
				}
				const FDreamCityVehicle* Behind = Began >= 0.0 ? Sim.GetVehicles().Find(B) : nullptr;
				if (!Behind)
				{
					continue;
				}
				bAheadGone |= !bStanding;
				bOver |= Behind->Place.Track != Lane;
				if (Behind->PullStage == EDreamCityPullStage::Standing)
				{
					Arrived = Now - Began;
					TestTrue(FString::Printf(TEXT("%d m, siren %d: it stands at its own place in its lane, %.0f of %.0f"), Wide, bSiren, Behind->Place.Distance, At),
						Behind->Place.Track == Lane && FMath::Abs(Behind->Place.Distance - At) < 100.0);
				}
				else if (bStanding && Behind->Place.Distance > Ahead->Place.Distance && Passed < 0.0 && Behind->Place.Track == Lane)
				{
					Passed = Now - Began;
				}
				else if (bStanding && Passed < 0.0 && Behind->Place.Track != Lane)
				{
					// Beside it, east along the straight avenue: by where the fronts are.
					const double Its = Graph->PointAt(Behind->Place.Track, Behind->Place.Distance).X;
					Passed = Its > Graph->PointAt(Lane, Ahead->Place.Distance).X ? Now - Began : Passed;
				}
			}
			AddInfo(FString::Printf(TEXT("%d m, siren %d: went by at %.1f s, in the lane beside %d, stood at its place at %.1f s; the one ahead stood %.0f s"),
				Wide, bSiren, Passed, bOver, Arrived, Dwell));
			if (!TestTrue(FString::Printf(TEXT("%d m, siren %d: the one ahead stands at its delivery"), Wide, bSiren), Began >= 0.0))
			{
				continue;
			}
			TestTrue(FString::Printf(TEXT("%d m, siren %d: it goes by the one standing at its delivery"), Wide, bSiren), Passed >= 0.0);
			TestTrue(FString::Printf(TEXT("%d m, siren %d: it stands at its own place long before the other is done: %.1f s"), Wide, bSiren, Arrived),
				Arrived >= 0.0 && Arrived < 60.0 && !bAheadGone);
		}
	}
	return true;
}

	// The avenue cut short by a third street: the one at its delivery stands on a stretch 60 m long, the other's place past the
	// junction at its end.
	const TCHAR* const ShortTown = TEXT(R"DCT(city BehindShort(Seed = 13)
{
    Boundary = rect(Size = (400m, 200m));

    network {
        Main = line((-210m, 0m), (210m, 0m), Class = Avenue);
        West = line((-130m, -110m), (-130m, 110m), Class = Street);
        Mid  = line((-70m, -110m), (-70m, 110m), Class = Street);
        East = line((130m, -110m), (130m, 110m), Class = Street);
        class Avenue { Width = 18m; Sidewalk = 6.5m; Lanes = (2, 2); Corner = 5m; Crossing = 4m; }
        class Street { Width = 7m; Sidewalk = 2m; Lanes = (1, 1); Corner = 2.5m; Crossing = 2.5m; }
    }

    district Town {
        Fill = none;
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
    }
}
)DCT");

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBehindDeliveryShortTest, "DreamCity.Life.Traffic.Duties.OneOnDutyGoesByAnotherStandingOnAShortStretchToItsPlacePastTheJunction",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBehindDeliveryShortTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	Files.Texts.Add(TEXT("Cities/BehindShort.dct"), ShortTown);
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/BehindShort.dct"), DreamCityTests::SmallSources(Files));
	const FDreamCityLayout Layout = DreamCity::BuildCity(City.Definition);
	const TSharedRef<const FDreamCityLaneGraph> Graph = MakeShared<const FDreamCityLaneGraph>(Layout.Traffic);
	const FDreamCityWalkGraph Walks(Layout.Traffic);
	const TArray<FDreamCityTrackSpan> Crossings = FDreamCityCrossings(Layout.Traffic, *Graph, Walks).KeepClear(Walks);
	// The avenue's eastbound lanes by the kerb: before the short stretch, on it, and past it.
	int32 Before = INDEX_NONE;
	int32 Short = INDEX_NONE;
	int32 Past = INDEX_NONE;
	TArray<FDreamCityLaneRule> Rules;
	Rules.SetNum(Graph->NumLanes());
	for (int32 Track = 0; Track < Graph->NumLanes(); ++Track)
	{
		const FDreamCityTrack& Of = Graph->GetTrack(Track);
		FVector Along;
		const FVector Middle = Graph->PointAt(Track, Of.Length * 0.5, &Along);
		if (Along.X > 0.9 && Of.Left != INDEX_NONE && Of.Right == INDEX_NONE)
		{
			Before = Middle.X < -13000.0 ? Track : Before;
			Short = Middle.X > -13000.0 && Middle.X < -7000.0 ? Track : Short;
			Past = Middle.X > -7000.0 && Middle.X < 13000.0 ? Track : Past;
		}
		const bool bAvenue = FMath::Abs(Along.X) > 0.7;
		Rules[Track].Rank = bAvenue ? 3 : 1;
		Rules[Track].Control = bAvenue ? EDreamCityControl::Auto : EDreamCityControl::Stop;
	}
	if (!TestTrue(TEXT("the avenue's lanes by the kerb before, on and past the short stretch"), Before != INDEX_NONE && Short != INDEX_NONE && Past != INDEX_NONE))
	{
		return true;
	}
	const double ShortLength = Graph->GetTrack(Short).Length;
	AddInfo(FString::Printf(TEXT("the short stretch's lane is %.0f m long"), ShortLength / 100.0));
	FDreamCityVehicleKind Van;
	Van.Length = 500.0;
	Van.Width = 185.0;
	for (const bool bSiren : { false, true })
	{
		FDreamCityTrafficSettings Settings;
		Settings.MaxVehicles = 10;
		Settings.Density = 0.0;
		Settings.SpawnRadius = 15000.0;
		Settings.MinSpawnDistance = 3000.0;
		Settings.DespawnRadius = 60000.0;
		Settings.ViewDistance = 60000.0;
		FDreamCityVehicleSim Sim(Graph, TArray<double>(), TArray<FDreamCityVehicleKind>{ Van }, Settings, 5, TArray<bool>(), Rules);
		Sim.SetKeepClear(Crossings);
		FDreamCityViewer Viewer;
		Viewer.Location = FVector(0.0, 0.0, 1000.0);
		Viewer.Forward = FVector::ForwardVector;
		// The one ahead at its delivery near the middle of the short stretch; the other's place 40 m into the stretch past it.
		double First = 0.0;
		double At = 0.0;
		if (!TestTrue(TEXT("a place on the short stretch"), Sim.FindStoppingPlace(Short, ShortLength * 0.5, Van.Length, 100.0, First))
			|| !TestTrue(TEXT("a place past the junction"), Sim.FindStoppingPlace(Past, 4000.0, Van.Length, 100.0, At)))
		{
			return true;
		}
		const FDreamCityAgentHandle A = Sim.Add(Short, 600.0, 300.0, 0);
		FDreamCityVehicleOrders Orders;
		Orders.PullOver.Track = Short;
		Orders.PullOver.Distance = First;
		Orders.PullOver.Side = 1000.0;
		Orders.PullOver.Dwell = Dwell;
		Orders.PullOver.bHazards = true;
		Sim.SetOrders(A, Orders);
		Sim.SetGoal(A, Short, First);
		FDreamCityAgentHandle B;
		double Began = -1.0;
		double Passed = -1.0;
		double Arrived = -1.0;
		bool bOver = false;
		bool bAheadGone = false;
		for (int32 Round = 0; Round < 30 * 300 && Arrived < 0.0; ++Round)
		{
			Sim.Step(Step, { Viewer });
			const double Now = Sim.GetTime();
			const FDreamCityVehicle* Ahead = Sim.GetVehicles().Find(A);
			const bool bStanding = Ahead && Ahead->PullStage == EDreamCityPullStage::Standing;
			if (bStanding && Began < 0.0)
			{
				Began = Now;
				B = Sim.Add(Before, Graph->GetTrack(Before).Length * 0.3, 800.0, 0);
				FDreamCityVehicleOrders Its = Orders;
				Its.bPriority = bSiren;
				Its.PullOver.Track = Past;
				Its.PullOver.Distance = At;
				Its.PullOver.Dwell = 1000.0;
				Sim.SetOrders(B, Its);
				Sim.SetGoal(B, Past, At);
				continue;
			}
			const FDreamCityVehicle* Behind = Began >= 0.0 ? Sim.GetVehicles().Find(B) : nullptr;
			if (!Behind)
			{
				continue;
			}
			bAheadGone |= !bStanding;
			FVector Going;
			const FVector Its = Graph->PointAt(Behind->Place.Track, Behind->Place.Distance, &Going);
			// In an eastbound lane of the avenue other than the one by the kerb.
			const FDreamCityTrack& In = Graph->GetTrack(Behind->Place.Track);
			bOver |= In.Lane != INDEX_NONE && In.Right != INDEX_NONE && Going.X > 0.9 && FMath::Abs(Its.Y) < 900.0;
			if (Behind->PullStage == EDreamCityPullStage::Standing)
			{
				Arrived = Now - Began;
				TestTrue(FString::Printf(TEXT("siren %d: it stands at its own place in its lane, %.0f of %.0f"), bSiren, Behind->Place.Distance, At),
					Behind->Place.Track == Past && FMath::Abs(Behind->Place.Distance - At) < 100.0);
			}
			else if (bStanding && Passed < 0.0 && Its.X > Graph->PointAt(Short, Ahead->Place.Distance).X)
			{
				Passed = Now - Began;
			}
		}
		AddInfo(FString::Printf(TEXT("siren %d: went by at %.1f s, in the lane beside %d, stood at its place at %.1f s; the one ahead stood %.0f s"),
			bSiren, Passed, bOver, Arrived, Dwell));
		if (const FDreamCityVehicle* Behind = Began >= 0.0 ? Sim.GetVehicles().Find(B) : nullptr)
		{
			FString WayText;
			for (const int32 Track : Behind->Route)
			{
				WayText += FString::Printf(TEXT(" %d"), Track);
			}
			AddInfo(FString::Printf(TEXT("siren %d: it ends on track %d at %.0f (before %d, short %d, past %d, its place at %.0f), stage %d, %.0f cm/s, way%s"),
				bSiren, Behind->Place.Track, Behind->Place.Distance, Before, Short, Past, At, static_cast<int32>(Behind->PullStage), Behind->Speed, *WayText));
		}
		if (!TestTrue(FString::Printf(TEXT("siren %d: the one ahead stands at its delivery"), bSiren), Began >= 0.0))
		{
			continue;
		}
		// With the way it goes by over the centre line as well as in the lane beside: either, so long as it goes by.
		TestTrue(FString::Printf(TEXT("siren %d: it goes by the one standing at its delivery"), bSiren), Passed >= 0.0 && (bOver || bSiren));
		TestTrue(FString::Printf(TEXT("siren %d: it stands at its own place long before the other is done: %.1f s"), bSiren, Arrived),
			Arrived >= 0.0 && Arrived < 60.0 && !bAheadGone);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBehindAmbulanceTest, "DreamCity.Life.Traffic.Duties.OneWithItsSirenOnGoesByAnotherOnDutyStandingPulledOverOnANarrowStreet",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBehindAmbulanceTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	Files.Texts.Add(TEXT("Cities/BehindShort.dct"), ShortTown);
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/BehindShort.dct"), DreamCityTests::SmallSources(Files));
	const FDreamCityLayout Layout = DreamCity::BuildCity(City.Definition);
	const TSharedRef<const FDreamCityLaneGraph> Graph = MakeShared<const FDreamCityLaneGraph>(Layout.Traffic);
	// The middle street's northbound lane south of the avenue: a lane each way, none beside it going its way.
	int32 Street = INDEX_NONE;
	for (int32 Track = 0; Track < Graph->NumLanes(); ++Track)
	{
		FVector Along;
		const FVector Middle = Graph->PointAt(Track, Graph->GetTrack(Track).Length * 0.5, &Along);
		Street = Along.Y > 0.9 && FMath::Abs(Middle.X + 7000.0) < 500.0 && Middle.Y < 0.0 ? Track : Street;
	}
	if (!TestTrue(TEXT("the middle street's northbound lane"), Street != INDEX_NONE))
	{
		return true;
	}
	const double Length = Graph->GetTrack(Street).Length;
	AddInfo(FString::Printf(TEXT("the street's lane is %.0f m long"), Length / 100.0));
	FDreamCityVehicleKind Ambulance;
	Ambulance.Length = 570.0;
	Ambulance.Width = 200.0;
	FDreamCityTrafficSettings Settings;
	Settings.MaxVehicles = 10;
	Settings.Density = 0.0;
	Settings.SpawnRadius = 15000.0;
	Settings.MinSpawnDistance = 3000.0;
	Settings.DespawnRadius = 60000.0;
	Settings.ViewDistance = 60000.0;
	FDreamCityVehicleSim Sim(Graph, TArray<double>(), TArray<FDreamCityVehicleKind>{ Ambulance }, Settings, 5, TArray<bool>(), TArray<FDreamCityLaneRule>());
	FDreamCityViewer Viewer;
	Viewer.Location = FVector(0.0, 0.0, 1000.0);
	Viewer.Forward = FVector::ForwardVector;
	// The one ahead, sent, at its call halfway along, its siren off as it stands; the other, sent too, its place 30 m past it.
	double First = 0.0;
	double At = 0.0;
	if (!TestTrue(TEXT("a place halfway"), Sim.FindStoppingPlace(Street, Length * 0.5, Ambulance.Length, 100.0, First))
		|| !TestTrue(TEXT("a place past it"), Sim.FindStoppingPlace(Street, First + 3000.0, Ambulance.Length, 100.0, At)))
	{
		return true;
	}
	FDreamCityVehicleOrders Orders;
	Orders.bPriority = true;
	Orders.PullOver.Track = Street;
	Orders.PullOver.Distance = First;
	Orders.PullOver.Side = 1000.0;
	Orders.PullOver.Dwell = Dwell;
	Orders.PullOver.bHazards = true;
	const FDreamCityAgentHandle A = Sim.Add(Street, 600.0, 300.0, 0);
	Sim.SetOrders(A, Orders);
	Sim.SetGoal(A, Street, First);
	FDreamCityAgentHandle B;
	double Began = -1.0;
	double Passed = -1.0;
	double Arrived = -1.0;
	for (int32 Round = 0; Round < 30 * 200 && Arrived < 0.0; ++Round)
	{
		Sim.Step(Step, { Viewer });
		const FDreamCityVehicle* Ahead = Sim.GetVehicles().Find(A);
		const bool bStanding = Ahead && Ahead->PullStage == EDreamCityPullStage::Standing;
		if (bStanding && Began < 0.0)
		{
			Began = Sim.GetTime();
			B = Sim.Add(Street, 300.0, 800.0, 0);
			FDreamCityVehicleOrders Its = Orders;
			Its.PullOver.Distance = At;
			Sim.SetOrders(B, Its);
			Sim.SetGoal(B, Street, At);
			continue;
		}
		const FDreamCityVehicle* Behind = Began >= 0.0 ? Sim.GetVehicles().Find(B) : nullptr;
		if (!Behind || !Ahead)
		{
			continue;
		}
		if (Passed < 0.0 && Behind->Place.Track == Street && Behind->Place.Distance > Ahead->Place.Distance)
		{
			Passed = Sim.GetTime() - Began;
		}
		if (Behind->PullStage == EDreamCityPullStage::Standing)
		{
			Arrived = Sim.GetTime() - Began;
		}
	}
	AddInfo(FString::Printf(TEXT("went by at %.1f s, stood at its place at %.1f s; the one ahead stands %.0f s"), Passed, Arrived, Dwell));
	TestTrue(TEXT("the one ahead stands at its call"), Began >= 0.0);
	TestTrue(FString::Printf(TEXT("it goes by the one standing, over the centre: %.1f s"), Passed), Passed >= 0.0 && Passed < 40.0);
	TestTrue(FString::Printf(TEXT("it stands at its own place long before the other is done: %.1f s"), Arrived), Arrived >= 0.0 && Arrived < 60.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBehindJunctionTest, "DreamCity.Life.Traffic.Duties.OneWithItsSirenOnGoesThroughAJunctionByAnotherStandingPulledOverJustPastIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBehindJunctionTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	Files.Texts.Add(TEXT("Cities/BehindShort.dct"), ShortTown);
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/BehindShort.dct"), DreamCityTests::SmallSources(Files));
	const FDreamCityLayout Layout = DreamCity::BuildCity(City.Definition);
	const TSharedRef<const FDreamCityLaneGraph> Graph = MakeShared<const FDreamCityLaneGraph>(Layout.Traffic);
	// The middle street's northbound lanes either side of the avenue, and the way straight on from the one to the other.
	int32 South = INDEX_NONE;
	int32 North = INDEX_NONE;
	for (int32 Track = 0; Track < Graph->NumLanes(); ++Track)
	{
		FVector Along;
		const FVector Middle = Graph->PointAt(Track, Graph->GetTrack(Track).Length * 0.5, &Along);
		if (Along.Y > 0.9 && FMath::Abs(Middle.X + 7000.0) < 500.0)
		{
			(Middle.Y < 0.0 ? South : North) = Track;
		}
	}
	int32 Across = INDEX_NONE;
	for (const int32 Movement : North != INDEX_NONE ? Graph->PreviousOf(North) : TConstArrayView<int32>())
	{
		Across = Graph->PreviousOf(Movement).Contains(South) ? Movement : Across;
	}
	if (!TestTrue(TEXT("the street's lanes either side of the avenue, and the way across"), South != INDEX_NONE && Across != INDEX_NONE))
	{
		return true;
	}
	FDreamCityVehicleKind Van;
	Van.Length = 570.0;
	Van.Width = 200.0;
	FDreamCityTrafficSettings Settings;
	Settings.MaxVehicles = 10;
	Settings.Density = 0.0;
	Settings.SpawnRadius = 15000.0;
	Settings.MinSpawnDistance = 3000.0;
	Settings.DespawnRadius = 60000.0;
	Settings.ViewDistance = 60000.0;
	FDreamCityVehicleSim Sim(Graph, TArray<double>(), TArray<FDreamCityVehicleKind>{ Van }, Settings, 5, TArray<bool>(), TArray<FDreamCityLaneRule>());
	FDreamCityViewer Viewer;
	Viewer.Location = FVector(0.0, 0.0, 1000.0);
	Viewer.Forward = FVector::ForwardVector;
	// A van pulled over just past the junction -- its back a few metres past the crossing, too near for another's length to
	// stand between -- for a long call; then one with its siren on comes up the street, through the junction, on north: it
	// goes on onto the lane past the van and by it over the centre, not waiting in the junction for its call to end.
	const double Place = 1100.0;
	FDreamCityVehicleOrders Delivery;
	Delivery.PullOver.Track = North;
	Delivery.PullOver.Distance = Place;
	Delivery.PullOver.Side = 1000.0;
	Delivery.PullOver.Dwell = Dwell;
	Delivery.PullOver.bHazards = true;
	const FDreamCityAgentHandle Standing = Sim.Add(North, 600.0, 200.0, 0);
	Sim.SetOrders(Standing, Delivery);
	FDreamCityAgentHandle Coming;
	double Began = -1.0;
	double Passed = -1.0;
	for (int32 Round = 0; Round < 30 * 120 && Passed < 0.0; ++Round)
	{
		Sim.Step(Step, { Viewer });
		const FDreamCityVehicle* Ahead = Sim.GetVehicles().Find(Standing);
		if (Began < 0.0 && Ahead && Ahead->PullStage == EDreamCityPullStage::Standing)
		{
			Began = Sim.GetTime();
			const double From = FMath::Max(Graph->GetTrack(South).Length - 3000.0, 0.0);
			Coming = Sim.Add(South, From, 800.0, 0);
			FDreamCityVehicleOrders Siren;
			Siren.bPriority = true;
			Sim.SetOrders(Coming, Siren);
			Sim.SetGoal(Coming, North, Graph->GetTrack(North).Length - 1000.0);
			continue;
		}
		const FDreamCityVehicle* Its = Began >= 0.0 ? Sim.GetVehicles().Find(Coming) : nullptr;
		if (Its && Ahead && Its->Place.Track == North && Its->Place.Distance > Ahead->Place.Distance)
		{
			Passed = Sim.GetTime() - Began;
		}
	}
	AddInfo(FString::Printf(TEXT("the van stood at %.1f s; the one with its siren on went by it %.1f s after it came"), Began, Passed));
	TestTrue(TEXT("the van stands at its call"), Began >= 0.0);
	TestTrue(FString::Printf(TEXT("it goes through and by the van, not waiting in the junction for its call to end: %.1f s"), Passed), Passed >= 0.0 && Passed < 40.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBehindNarrowTest, "DreamCity.Life.Traffic.Duties.OneWithItsSirenOnGoesByOneStandingPulledOverOnAStreetTooNarrowToWithinItsLane",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBehindNarrowTest::RunTest(const FString& Parameters)
{
	// The streets a metre narrower: a lane each way 3 m wide, a van pulled over leaving too little beside it for another to go
	// by within its own lane's gutter on the far side.
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	Files.Texts.Add(TEXT("Cities/BehindShort.dct"), FString(ShortTown).Replace(TEXT("class Street { Width = 7m;"), TEXT("class Street { Width = 6m;")));
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/BehindShort.dct"), DreamCityTests::SmallSources(Files));
	const FDreamCityLayout Layout = DreamCity::BuildCity(City.Definition);
	const TSharedRef<const FDreamCityLaneGraph> Graph = MakeShared<const FDreamCityLaneGraph>(Layout.Traffic);
	int32 Street = INDEX_NONE;
	for (int32 Track = 0; Track < Graph->NumLanes(); ++Track)
	{
		FVector Along;
		const FVector Middle = Graph->PointAt(Track, Graph->GetTrack(Track).Length * 0.5, &Along);
		Street = Along.Y > 0.9 && FMath::Abs(Middle.X + 7000.0) < 500.0 && Middle.Y > 0.0 ? Track : Street;
	}
	if (!TestTrue(TEXT("the middle street's northbound lane north of the avenue"), Street != INDEX_NONE))
	{
		return true;
	}
	AddInfo(FString::Printf(TEXT("the lane is %.0f cm wide"), Graph->GetTrack(Street).Width));
	FDreamCityVehicleKind Van;
	Van.Length = 570.0;
	Van.Width = 200.0;
	FDreamCityTrafficSettings Settings;
	Settings.MaxVehicles = 10;
	Settings.Density = 0.0;
	Settings.SpawnRadius = 15000.0;
	Settings.MinSpawnDistance = 3000.0;
	Settings.DespawnRadius = 60000.0;
	Settings.ViewDistance = 60000.0;
	FDreamCityVehicleSim Sim(Graph, TArray<double>(), TArray<FDreamCityVehicleKind>{ Van }, Settings, 5, TArray<bool>(), TArray<FDreamCityLaneRule>());
	FDreamCityViewer Viewer;
	Viewer.Location = FVector(0.0, 0.0, 1000.0);
	Viewer.Forward = FVector::ForwardVector;
	// A van pulled over halfway along for a long call; then one with its siren on comes up behind it, nothing coming the other
	// way: it goes by over the centre, further into the other lane, not waiting for the call to end.
	const double Place = Graph->GetTrack(Street).Length * 0.5;
	FDreamCityVehicleOrders Delivery;
	Delivery.PullOver.Track = Street;
	Delivery.PullOver.Distance = Place;
	Delivery.PullOver.Side = 1000.0;
	Delivery.PullOver.Dwell = Dwell;
	Delivery.PullOver.bHazards = true;
	const FDreamCityAgentHandle Standing = Sim.Add(Street, Place - 1500.0, 300.0, 0);
	Sim.SetOrders(Standing, Delivery);
	FDreamCityAgentHandle Coming;
	double Began = -1.0;
	double Passed = -1.0;
	double MostOver = 0.0;
	for (int32 Round = 0; Round < 30 * 120 && Passed < 0.0; ++Round)
	{
		Sim.Step(Step, { Viewer });
		const FDreamCityVehicle* Ahead = Sim.GetVehicles().Find(Standing);
		if (Began < 0.0 && Ahead && Ahead->PullStage == EDreamCityPullStage::Standing)
		{
			Began = Sim.GetTime();
			Coming = Sim.Add(Street, 600.0, 800.0, 0);
			FDreamCityVehicleOrders Siren;
			Siren.bPriority = true;
			Sim.SetOrders(Coming, Siren);
			Sim.SetGoal(Coming, Street, Graph->GetTrack(Street).Length - 500.0);
			continue;
		}
		const FDreamCityVehicle* Its = Began >= 0.0 ? Sim.GetVehicles().Find(Coming) : nullptr;
		MostOver = Its ? FMath::Min(MostOver, Its->Side) : MostOver;
		if (Its && Ahead && Its->Place.Track == Street && Its->Place.Distance > Ahead->Place.Distance)
		{
			Passed = Sim.GetTime() - Began;
		}
	}
	AddInfo(FString::Printf(TEXT("the van stood at %.1f s; the one with its siren on went by it %.1f s after it came, %.0f cm over"), Began, Passed, -MostOver));
	TestTrue(TEXT("the van stands at its call"), Began >= 0.0);
	TestTrue(FString::Printf(TEXT("it goes by the van, not waiting behind it for its call to end: %.1f s"), Passed), Passed >= 0.0 && Passed < 40.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBehindCallPastTest, "DreamCity.Life.Traffic.Duties.OneWithItsSirenOnCalledJustPastOneStandingPulledOverGoesByAndStandsThere",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBehindCallPastTest::RunTest(const FString& Parameters)
{
	// As on the narrow street: a van pulled over for a long call, a lane each way 3 m wide.
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	Files.Texts.Add(TEXT("Cities/BehindShort.dct"), FString(ShortTown).Replace(TEXT("class Street { Width = 7m;"), TEXT("class Street { Width = 6m;")));
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/BehindShort.dct"), DreamCityTests::SmallSources(Files));
	const FDreamCityLayout Layout = DreamCity::BuildCity(City.Definition);
	const TSharedRef<const FDreamCityLaneGraph> Graph = MakeShared<const FDreamCityLaneGraph>(Layout.Traffic);
	int32 Street = INDEX_NONE;
	for (int32 Track = 0; Track < Graph->NumLanes(); ++Track)
	{
		FVector Along;
		const FVector Middle = Graph->PointAt(Track, Graph->GetTrack(Track).Length * 0.5, &Along);
		Street = Along.Y > 0.9 && FMath::Abs(Middle.X + 7000.0) < 500.0 && Middle.Y > 0.0 ? Track : Street;
	}
	if (!TestTrue(TEXT("the middle street's northbound lane north of the avenue"), Street != INDEX_NONE))
	{
		return true;
	}
	FDreamCityVehicleKind Van;
	Van.Length = 570.0;
	Van.Width = 200.0;
	FDreamCityTrafficSettings Settings;
	Settings.MaxVehicles = 10;
	Settings.Density = 0.0;
	Settings.SpawnRadius = 15000.0;
	Settings.MinSpawnDistance = 3000.0;
	Settings.DespawnRadius = 60000.0;
	Settings.ViewDistance = 60000.0;
	FDreamCityVehicleSim Sim(Graph, TArray<double>(), TArray<FDreamCityVehicleKind>{ Van }, Settings, 5, TArray<bool>(), TArray<FDreamCityLaneRule>());
	FDreamCityViewer Viewer;
	Viewer.Location = FVector(0.0, 0.0, 1000.0);
	Viewer.Forward = FVector::ForwardVector;
	// Then one with its siren on is called 15 m past the van, nothing coming the other way: from behind the van, nearer its own
	// call than it would begin to pull in from, it goes by the van over the centre and pulls in at its call, not standing
	// behind the van until the van's call ends.
	const double Place = Graph->GetTrack(Street).Length * 0.5;
	FDreamCityVehicleOrders Delivery;
	Delivery.PullOver.Track = Street;
	Delivery.PullOver.Distance = Place;
	Delivery.PullOver.Side = 1000.0;
	Delivery.PullOver.Dwell = Dwell;
	Delivery.PullOver.bHazards = true;
	const FDreamCityAgentHandle Standing = Sim.Add(Street, Place - 1500.0, 300.0, 0);
	Sim.SetOrders(Standing, Delivery);
	FDreamCityAgentHandle Coming;
	double Began = -1.0;
	double Stood = -1.0;
	double StoodAt = 0.0;
	for (int32 Round = 0; Round < 30 * 120 && Stood < 0.0; ++Round)
	{
		Sim.Step(Step, { Viewer });
		const FDreamCityVehicle* Ahead = Sim.GetVehicles().Find(Standing);
		if (Began < 0.0 && Ahead && Ahead->PullStage == EDreamCityPullStage::Standing)
		{
			Began = Sim.GetTime();
			Coming = Sim.Add(Street, Place - 2500.0, 800.0, 0);
			FDreamCityVehicleOrders Called;
			Called.bPriority = true;
			Called.PullOver.Track = Street;
			Called.PullOver.Distance = Place + 1500.0;
			Called.PullOver.Side = 1000.0;
			Called.PullOver.Dwell = Dwell;
			Sim.SetOrders(Coming, Called);
			continue;
		}
		const FDreamCityVehicle* Its = Began >= 0.0 ? Sim.GetVehicles().Find(Coming) : nullptr;
		if (Its && Its->PullStage == EDreamCityPullStage::Standing)
		{
			Stood = Sim.GetTime() - Began;
			StoodAt = Its->Place.Distance - Place;
		}
	}
	AddInfo(FString::Printf(TEXT("the van stood at %.1f s; the one called past it stood %.1f s after it came, %.0f cm past the van's front"), Began, Stood, StoodAt));
	TestTrue(TEXT("the van stands at its call"), Began >= 0.0);
	TestTrue(FString::Printf(TEXT("it stands at its own call past the van, not behind it for the van's call: %.1f s, %.0f cm past"), Stood, StoodAt),
		Stood >= 0.0 && Stood < 40.0 && StoodAt > 1000.0);
	return true;
}
}

#endif
