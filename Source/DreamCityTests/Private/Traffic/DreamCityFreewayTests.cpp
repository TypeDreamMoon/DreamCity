// Copyright DreamMoon. All Rights Reserved.

// Freeways: a class with controlled access. Ramps leave and join a raised freeway on the kerb's side only, nothing turns
// across it or back on it, no junction it runs through has lights or a crossing, a ramp merging onto it gives way to its
// traffic, and the bake keeps which classes are freeways and their limits.

#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "DreamCityVehicleSim.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityFreewayTests
{
	using namespace DreamCityTests;

	// A freeway 8 m up, two lanes each way, over a street, Below; an off-ramp that leaves its eastbound side west of the middle and
	// comes down to the street, and an on-ramp from the street that joins it east of the middle. Traffic keeps right: the
	// eastbound lanes are on +Y.
	const TCHAR* const FreewayCity = TEXT(R"DCT(city Freeway(Seed = 13)
{
    Boundary = rect(Size = (800m, 300m));

    network {
        Way    = line((-410m, 0m, 8m), (410m, 0m, 8m), Class = Freeway, Level = 1);
        Below  = line((-410m, 100m), (410m, 100m), Class = Street);
        Off    = line((-200m, 0m, 8m), (-140m, 30m, 6m), (-80m, 80m, 2m), (-60m, 100m, 0m), Class = Ramp, Level = 2);
        On     = line((60m, 100m, 0m), (80m, 80m, 2m), (140m, 30m, 6m), (200m, 0m, 8m), Class = Ramp, Level = 2);
        class Freeway { Width = 20m; Sidewalk = 0m; Lanes = (2, 2); Median = 2m; Priority = 5; Access = Controlled; Speed = 100; }
        class Ramp    { Width = 5m; Sidewalk = 0m; Lanes = 1; Priority = 3; Speed = 60; }
        class Street  { Width = 8m; Sidewalk = 2m; Lanes = (1, 1); Crossing = 3m; }
    }

    district Town {
        Fill = none;
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
    }
}
)DCT");

	// The same freeway on the ground, a street crossing it at grade.
	const TCHAR* const GradeCity = TEXT(R"DCT(city Grade(Seed = 14)
{
    Boundary = rect(Size = (400m, 200m));

    network {
        Way   = line((-210m, 0m), (210m, 0m), Class = Freeway);
        Cross = line((0m, -110m), (0m, 110m), Class = Street);
        class Freeway { Width = 20m; Sidewalk = 0m; Lanes = (2, 2); Median = 2m; Priority = 5; Access = Controlled; }
        class Street  { Width = 8m; Sidewalk = 2m; Lanes = (1, 1); Crossing = 3m; }
    }

    district Town {
        Fill = none;
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
    }
}
)DCT");

	FDreamCityCompiledCity Compile(FAutomationTestBase& Test, const TCHAR* const Path, const TCHAR* const Text)
	{
		FFileTable Files = SmallFiles();
		Files.Texts.Add(Path, Text);
		FDreamCityCompiledCity City = DreamCity::Project::CompileCity(Path, SmallSources(Files));
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		return City;
	}

	FName ClassOfLane(const FDreamCityLayout& Layout, const int32 Lane)
	{
		const int32 SubEdge = Layout.Network.FindSubEdge(Layout.Traffic.Lanes[Lane].SubEdge);
		return SubEdge == INDEX_NONE ? NAME_None : Layout.Network.SubEdges[SubEdge].Class;
	}

	/** Which way a lane runs along X: +1 east, -1 west. */
	double EastOf(const FDreamCityLayout& Layout, const int32 Lane)
	{
		const TArray<FVector>& Points = Layout.Traffic.Lanes[Lane].Points;
		return FMath::Sign(Points.Last().X - Points[0].X);
	}

	const FName Freeway(TEXT("Freeway"));
	const FName Ramp(TEXT("Ramp"));

	/** Whether a movement turns back at a road's loose end, or where it leaves the city: every lane does there, a freeway's too. */
	bool AtAnEnd(const FDreamCityLayout& Layout, const FDreamCityMovement& Movement)
	{
		int32 Roads = 0;
		for (const FDreamCityNodeLink& Link : Layout.Network.Nodes[Movement.Node].Links)
		{
			const FDreamCitySubEdge& Edge = Layout.Network.SubEdges[Link.SubEdge];
			Roads += Layout.Network.ParentEdges[Edge.ParentIndex].Kind == EDreamCityRoadKind::Road ? 1 : 0;
		}
		return Roads <= 1;
	}
}

using namespace DreamCityFreewayTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFreewayMovementsTest, "DreamCity.Traffic.Freeway.RampsLeaveAndJoinOnTheKerbsSideOnly",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFreewayMovementsTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = Compile(*this, TEXT("Cities/Freeway.dct"), FreewayCity);
	const FDreamCityLayout Layout = DreamCity::BuildCity(City.Definition);
	if (!TestTrue(TEXT("the freeway has lanes"), !Layout.Traffic.Lanes.IsEmpty()))
	{
		return true;
	}
	int32 Off = 0;
	int32 On = 0;
	int32 Wrong = 0;
	for (const FDreamCityMovement& Movement : Layout.Traffic.Movements)
	{
		const FName From = ClassOfLane(Layout, Movement.From);
		const FName To = ClassOfLane(Layout, Movement.To);
		if (From == Freeway && To == Ramp)
		{
			// Off the eastbound side, from its lane by the kerb, turning to the kerb's side.
			const bool bRight = Movement.Turn == EDreamCityTurn::Right && EastOf(Layout, Movement.From) > 0 && Layout.Traffic.Lanes[Movement.From].Right == INDEX_NONE;
			Off += bRight ? 1 : 0;
			Wrong += bRight ? 0 : 1;
		}
		else if (From == Ramp && To == Freeway)
		{
			const bool bRight = Movement.Turn == EDreamCityTurn::Right && EastOf(Layout, Movement.To) > 0;
			On += bRight ? 1 : 0;
			Wrong += bRight ? 0 : 1;
		}
		else if (From == Freeway && To == Freeway && !AtAnEnd(Layout, Movement))
		{
			Wrong += Movement.Turn == EDreamCityTurn::Straight ? 0 : 1;
		}
	}
	TestEqual(TEXT("one way off: the eastbound lane by the kerb onto the off-ramp"), Off, 1);
	TestEqual(TEXT("one way on: the on-ramp onto the eastbound lane by the kerb"), On, 1);
	TestEqual(TEXT("nothing turns across the freeway, or back on it"), Wrong, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFreewayGradeTest, "DreamCity.Traffic.Freeway.AtGradeNobodyCrossesItAndNothingTurnsAcross",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFreewayGradeTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = Compile(*this, TEXT("Cities/Grade.dct"), GradeCity);
	const FDreamCityLayout Layout = DreamCity::BuildCity(City.Definition);
	int32 Crossings = 0;
	for (const FDreamCityWalkway& Walkway : Layout.Traffic.Walkways)
	{
		Crossings += Walkway.Kind == EDreamCityWalkwayKind::Crossing ? 1 : 0;
	}
	TestEqual(TEXT("no crossing is paved where the freeway runs"), Crossings, 0);
	int32 Across = 0;
	int32 Kerb = 0;
	for (const FDreamCityMovement& Movement : Layout.Traffic.Movements)
	{
		const bool bInvolved = ClassOfLane(Layout, Movement.From) == Freeway || ClassOfLane(Layout, Movement.To) == Freeway;
		Across += bInvolved && !AtAnEnd(Layout, Movement) && (Movement.Turn == EDreamCityTurn::Left || Movement.Turn == EDreamCityTurn::UTurn) ? 1 : 0;
		Kerb += bInvolved && Movement.Turn == EDreamCityTurn::Right ? 1 : 0;
	}
	TestEqual(TEXT("nothing turns across it"), Across, 0);
	TestTrue(TEXT("onto it and off it to the kerb's side"), Kerb >= 4);

	// The sim: no light where it runs.
	TArray<bool> Controlled;
	for (int32 Lane = 0; Lane < Layout.Traffic.Lanes.Num(); ++Lane)
	{
		Controlled.Add(ClassOfLane(Layout, Lane) == Freeway);
	}
	FDreamCityTrafficSettings Settings;
	Settings.Density = 0.0;
	const FDreamCityVehicleSim Sim(MakeShared<const FDreamCityLaneGraph>(Layout.Traffic), {}, {}, Settings, 3, Controlled);
	TestEqual(TEXT("no junction the freeway runs through has lights"), Sim.GetSignalled().Num(), 0);
	const FDreamCityVehicleSim Plain(MakeShared<const FDreamCityLaneGraph>(Layout.Traffic), {}, {}, Settings, 3);
	TestEqual(TEXT("told nothing of it, the sim would light the crossing"), Plain.GetSignalled().Num(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFreewayYieldTest, "DreamCity.Traffic.Freeway.ARampMergingOnGivesWayToItsTraffic",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFreewayYieldTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = Compile(*this, TEXT("Cities/Freeway.dct"), FreewayCity);
	const FDreamCityLayout Layout = DreamCity::BuildCity(City.Definition);
	TArray<bool> Controlled;
	int32 OnRamp = INDEX_NONE;
	int32 Kerb = INDEX_NONE;
	for (int32 Lane = 0; Lane < Layout.Traffic.Lanes.Num(); ++Lane)
	{
		const FDreamCityLane& Of = Layout.Traffic.Lanes[Lane];
		Controlled.Add(ClassOfLane(Layout, Lane) == Freeway);
		// The on-ramp's lane, and the eastbound lane by the kerb that comes to where it joins.
		if (ClassOfLane(Layout, Lane) == Ramp && Of.Points[0].X > 0)
		{
			OnRamp = Lane;
		}
		const bool bToJoin = Layout.Network.Nodes.IsValidIndex(Of.ToNode) && FMath::Abs(Layout.Network.Nodes[Of.ToNode].Position.X - 20000.0) < 100.0;
		if (Controlled.Last() && EastOf(Layout, Lane) > 0 && Of.Right == INDEX_NONE && bToJoin)
		{
			Kerb = Lane;
		}
	}
	if (!TestTrue(TEXT("the on-ramp and the lane it joins"), OnRamp != INDEX_NONE && Kerb != INDEX_NONE))
	{
		return true;
	}

	FDreamCityTrafficSettings Settings;
	Settings.Density = 0.0;
	Settings.bChangeLanes = false;
	const auto Run = [&](const bool bTold, double& OutRampAtArrival)
	{
		FDreamCityVehicleSim Sim(MakeShared<const FDreamCityLaneGraph>(Layout.Traffic), {}, {}, Settings, 5, bTold ? Controlled : TArray<bool>());
		const FDreamCityLaneGraph& Graph = Sim.GetGraph();
		// The ramp's vehicle 25 m from its end at 12 m/s; the freeway's 60 m from the join at 25 m/s: it would reach the join
		// first, by a little.
		const FDreamCityAgentHandle Merging = Sim.Add(OnRamp, Graph.GetTrack(OnRamp).Length - 2500.0, 1200.0);
		const FDreamCityAgentHandle Through = Sim.Add(Kerb, Graph.GetTrack(Kerb).Length - 6000.0, 2500.0);
		OutRampAtArrival = TNumericLimits<double>::Max();
		// Somebody watching, so nothing is taken away for being far from everyone.
		FDreamCityViewer Viewer;
		Viewer.Location = FVector(15000.0, 3000.0, 2000.0);
		Viewer.Forward = FVector::ForwardVector;
		Viewer.HalfFieldOfView = FMath::DegreesToRadians(45.0);
		for (int32 Round = 0; Round < 30 * 15; ++Round)
		{
			Sim.Step(1.0 / 30.0, { Viewer });
			const FDreamCityVehicle* Car = Sim.GetVehicles().Find(Through);
			const FDreamCityVehicle* Ramped = Sim.GetVehicles().Find(Merging);
			if (Car && Ramped && Car->Place.Track != Kerb && OutRampAtArrival == TNumericLimits<double>::Max())
			{
				// Where the ramp's vehicle was when the freeway's left the lane for the join.
				OutRampAtArrival = Ramped->Place.Track == OnRamp ? Graph.GetTrack(OnRamp).Length - Ramped->Place.Distance : -1.0;
			}
		}
		// On the freeway by the end, past the join.
		const FDreamCityVehicle* Ramped = Sim.GetVehicles().Find(Merging);
		return Ramped && Controlled.IsValidIndex(Ramped->Place.Track) && Controlled[Ramped->Place.Track] ? 1 : 0;
	};
	double Waited = 0.0;
	const int32 Merged = Run(true, Waited);
	TestTrue(FString::Printf(TEXT("it waited on its ramp while the freeway's went by (%.0f cm short of its end)"), Waited), Waited >= 0.0);
	TestEqual(TEXT("and then merged"), Merged, 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFreewayBakeTest, "DreamCity.Traffic.Freeway.TheBakeKeepsWhichClassesAreFreewaysAndTheirLimits",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFreewayBakeTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = Compile(*this, TEXT("Cities/Freeway.dct"), FreewayCity);
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	const FDreamCityBakedRoadClass* Kept = Data->FindRoadClass(Freeway);
	if (TestNotNull(TEXT("the freeway's class is kept"), Kept))
	{
		TestTrue(TEXT("a freeway's"), Kept->bControlled);
		TestEqual(TEXT("with its limit"), Kept->Speed, 100.0);
	}
	const FDreamCityBakedRoadClass* Slip = Data->FindRoadClass(Ramp);
	if (TestNotNull(TEXT("the ramp's class is kept"), Slip))
	{
		TestFalse(TEXT("no freeway"), Slip->bControlled);
		TestEqual(TEXT("with its limit"), Slip->Speed, 60.0);
	}

	// A word that is no access is said.
	FFileTable Files = SmallFiles();
	Files.Texts.Add(TEXT("Cities/Bad.dct"), FString(FreewayCity).Replace(TEXT("Access = Controlled"), TEXT("Access = Closed")));
	const FDreamCityCompiledCity Bad = DreamCity::Project::CompileCity(TEXT("Cities/Bad.dct"), SmallSources(Files));
	TestTrue(TEXT("Access is Controlled or Open"), Bad.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic)
	{
		return Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error && Diagnostic.Message.Contains(TEXT("Access"));
	}));
	return true;
}

#endif
