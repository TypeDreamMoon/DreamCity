// Copyright DreamMoon. All Rights Reserved.

// A vehicle's lamps, as the traffic lights them: its brake lights as it brakes and while it stands, kept on a little after a
// touch of the brakes.

#include "DreamCityLaneGraph.h"
#include "DreamCityVehicleLook.h"
#include "DreamCityVehicleSim.h"
#include "Fixtures/DreamCityAgentFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLifeLampsTests
{
	namespace Bit = DreamCity::Traffic::VehicleFlags;

	constexpr double Step = 1.0 / 30.0;

	FDreamCityTrafficSettings Settings()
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

	FDreamCityViewer ViewerAt(const FVector& Where)
	{
		FDreamCityViewer Viewer;
		Viewer.Location = Where;
		Viewer.Forward = FVector::ForwardVector;
		Viewer.HalfFieldOfView = FMath::DegreesToRadians(45.0);
		return Viewer;
	}

	bool Braking(const FDreamCityVehicle& Vehicle)
	{
		return (Vehicle.Lamps & Bit::Brake) != 0u;
	}
}

using namespace DreamCityLifeLampsTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeLampsBrakeTest, "DreamCity.Life.Lamps.ABrakingVehicleShowsItsBrakeLights",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeLampsBrakeTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout Layout = DreamCityTests::LayAgentGrid(*this);
	FDreamCityVehicleSim Sim(MakeShared<const FDreamCityLaneGraph>(Layout.Traffic), {}, {}, Settings(), 11);
	const TArray<FDreamCityViewer> Viewers = { ViewerAt(FVector(0.0, 0.0, 1000.0)) };
	Sim.Populate(Viewers);
	if (!TestTrue(TEXT("the lanes round the viewer fill with traffic"), Sim.GetVehicles().Num() > 10))
	{
		return true;
	}
	int32 Slowing = 0;
	int32 SlowingDark = 0;
	int32 Standing = 0;
	int32 StandingDark = 0;
	int32 AtRed = 0;
	int32 Going = 0;
	int32 GoingLit = 0;
	int32 Touches = 0;
	int32 Short = 0;
	// When each vehicle's brake lights came on, by its number; and whether it was there at the start.
	TMap<uint32, double> LitAt;
	for (int32 Round = 0; Round < 30 * 90; ++Round)
	{
		TMap<uint32, bool> Was;
		Sim.GetVehicles().ForEach([&Was](const int32, const FDreamCityVehicle& Vehicle) { Was.Add(Vehicle.Number, Braking(Vehicle)); });
		Sim.Step(Step, Viewers);
		const double Now = Sim.GetTime();
		Sim.GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& Vehicle)
		{
			const bool* Before = Was.Find(Vehicle.Number);
			if (!Before)
			{
				return;
			}
			const bool bLit = Braking(Vehicle);
			// Slowing hard or standing, lit.
			if (Vehicle.Acceleration < -100.0)
			{
				++Slowing;
				SlowingDark += bLit ? 0 : 1;
			}
			if (Vehicle.Speed < 10.0)
			{
				++Standing;
				StandingDark += bLit ? 0 : 1;
				const FDreamCityTrack& On = Sim.GetGraph().GetTrack(Vehicle.Place.Track);
				const bool bByLine = On.IsLane() && On.StopAt >= 0.0 && Vehicle.Place.Distance > On.StopAt - 600.0;
				AtRed += bByLine && Vehicle.NextMovement != INDEX_NONE && Sim.SignalOf(Vehicle.NextMovement) == EDreamCitySignal::Red && bLit ? 1 : 0;
			}
			// Going on well, no longer slowing and lit long enough: dark again.
			if (Vehicle.Speed > 300.0 && Vehicle.Acceleration > -10.0 && bLit && Now - Vehicle.BrakeSince > 0.4 + Step)
			{
				++GoingLit;
			}
			Going += Vehicle.Speed > 300.0 ? 1 : 0;
			// Every time they come on, they stay on 0.4 s at least.
			if (bLit && !*Before)
			{
				LitAt.Add(Vehicle.Number, Now);
				++Touches;
			}
			else if (!bLit && *Before)
			{
				const double* Since = LitAt.Find(Vehicle.Number);
				Short += Since && Now - *Since < 0.4 - UE_KINDA_SMALL_NUMBER ? 1 : 0;
			}
		});
	}
	TestTrue(FString::Printf(TEXT("vehicles slow hard (%d steps)"), Slowing), Slowing > 100);
	TestEqual(TEXT("and every one slowing hard shows its brake lights"), SlowingDark, 0);
	TestTrue(FString::Printf(TEXT("vehicles stand (%d steps)"), Standing), Standing > 100);
	TestEqual(TEXT("and every one standing shows them"), StandingDark, 0);
	TestTrue(FString::Printf(TEXT("some stand at the line of a red light, lit (%d steps)"), AtRed), AtRed > 30);
	TestTrue(FString::Printf(TEXT("vehicles go on (%d steps)"), Going), Going > 1000);
	TestEqual(TEXT("going on, no longer slowing, their brake lights go out"), GoingLit, 0);
	TestTrue(FString::Printf(TEXT("brake lights come on again and again (%d times)"), Touches), Touches > 20);
	TestEqual(TEXT("and stay on 0.4 s at least each time"), Short, 0);
	return true;
}

#endif
