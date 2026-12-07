// Copyright DreamMoon. All Rights Reserved.

// Where the body of a vehicle near a player is across its lane (Traffic.md, Near the players): the way it drives lies as far
// over as the traffic has it, and it is driven there -- pulling over, it stands by the kerb as the traffic says, as one
// moved along its lane does. The body is the plugin's own, a box in the physics scene driven by forces: a car on wheels of
// its own is the game's.

#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityProject.h"
#include "DreamCityTraffic.h"
#include "DreamCityTrafficComponent.h"
#include "DreamCityTrafficVehicle.h"
#include "DreamCityVehicleSim.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityAgentFixture.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityBodySideTests
{
	constexpr float Frame = 1.0f / 60.0f;

	/** How far from where the traffic has it across its lane a body may be, cm: half the room one is gone by with. */
	constexpr double Near = 15.0;

	/** How far past its lane's edge a vehicle may be, over a gutter, cm. */
	constexpr double Overhang = 40.0;

	/** How far short of its lane's edge a body pulling in to its place keeps, the kerb's face there, cm. */
	constexpr double BodyKerbClear = 10.0;

	/** A straight road, one lane each way 3.5 m wide, nothing on it. */
	const TCHAR* const StraightCity = TEXT(R"DCT(city Bodies(Seed = 17)
{
    Boundary = rect(Size = (500m, 300m));

    network {
        Main = line((-260m, 0m), (260m, 0m), Class = Road);
        class Road { Width = 7m; Sidewalk = 2m; Lanes = (1, 1); Crossing = 3m; }
    }

    district Town {
        Fill = none;
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
    }
}
)DCT");

	FDreamCityCompiledCity CompileStraight(FAutomationTestBase& Test)
	{
		DreamCityTests::FFileTable Files;
		Files.Texts.Add(TEXT("Cities/Bodies.dct"), StraightCity);
		FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Bodies.dct"), DreamCityTests::SmallSources(Files));
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		return City;
	}

	/** The lane east, nothing at its end for 100 m past its middle. */
	int32 LaneEast(FAutomationTestBase& Test, const FDreamCityLaneGraph& Graph)
	{
		int32 Lane = INDEX_NONE;
		for (int32 Track = 0; Track < Graph.NumLanes(); ++Track)
		{
			FVector Along;
			Graph.PointAt(Track, Graph.GetTrack(Track).Length * 0.5, &Along);
			Lane = Along.X > 0.9 ? Track : Lane;
		}
		const bool bFit = Lane != INDEX_NONE && Graph.GetTrack(Lane).StopAt < 0.0 && Graph.GetTrack(Lane).Length > 20000.0
			&& FMath::IsNearlyEqual(double(Graph.GetTrack(Lane).Width), 350.0, 1.0);
		return Test.TestTrue(TEXT("a lane east 3.5 m wide, nothing at its end"), bFit) ? Lane : INDEX_NONE;
	}

	/** What one pulling over in the physics world did: all along a body, or moved along; where it stood, by the traffic and as
	 *  its actor was, over to the kerb; and how far off the actor ever was. */
	struct FPulled
	{
		bool bAsMeant = true;
		bool bLost = false;
		bool bStood = false;
		double Side = 0.0;
		double Off = 0.0;
		double Driven = 0.0;
		double Most = 0.0;
	};

	FPulled PullOver(FAutomationTestBase& Test, const bool bBodies)
	{
		FPulled Out;
		const FDreamCityCompiledCity Compiled = CompileStraight(Test);
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(Compiled);
		const TStrongObjectPtr<UDreamCityData> City(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
		DreamCity::Project::Bake(Compiled, Built, *City, [](const FString&) { return false; });
		DreamCityTests::FPhysicsWorld World;
		AActor* Holder = World.Get().SpawnActor<AActor>();
		UDreamCityTrafficComponent* Traffic = NewObject<UDreamCityTrafficComponent>(Holder);
		Traffic->City = City.Get();
		Traffic->MaxVehicles = 10;
		Traffic->Density = 0.0f;
		Traffic->TripShare = 0.0f;
		Traffic->EmergencyEvery = 0.0f;
		Traffic->ParkedShare = 0.0f;
		Traffic->DespawnRadius = 60000.0f;
		if (!bBodies)
		{
			Traffic->PhysicsRadius = 0.0f;
			Traffic->MaxBodies = 0;
		}
		FDreamCityVehicleType Car;
		Car.Mesh = DreamCityTests::MakeCarMesh();
		Traffic->Vehicles = { Car };
		Holder->SetRootComponent(Traffic);
		const auto See = [Traffic](const FVector& At)
		{
			FDreamCityViewer Viewer;
			Viewer.Location = At + FVector(0.0, -800.0, 400.0);
			Viewer.Forward = (At - Viewer.Location).GetSafeNormal();
			Viewer.HalfFieldOfView = 1.0;
			Traffic->SetViewers({ Viewer });
		};
		See(FVector::ZeroVector);
		Traffic->RegisterComponent();
		Traffic->TickComponent(Frame, LEVELTICK_All, nullptr);
		FDreamCityVehicleSim* Sim = const_cast<FDreamCityVehicleSim*>(Traffic->GetSim());
		const int32 Lane = Sim ? LaneEast(Test, Sim->GetGraph()) : INDEX_NONE;
		if (!Test.TestTrue(TEXT("the traffic and its lane"), Lane != INDEX_NONE))
		{
			return Out;
		}
		const double Place = Sim->GetGraph().GetTrack(Lane).Length * 0.5;
		const FDreamCityAgentHandle Handle = Sim->Add(Lane, Place - 7000.0, 800.0, 0);
		FDreamCityVehicleOrders Orders;
		Orders.ChangeLanes = -1;
		Orders.PullOver.Track = Lane;
		Orders.PullOver.Distance = Place;
		Orders.PullOver.Dwell = 1000.0;
		Sim->SetOrders(Handle, Orders);
		const double Kerb = Sim->GetSettings().bKeepRight ? 1.0 : -1.0;
		FVector At = Sim->GetGraph().PointAt(Lane, Place - 7000.0);
		for (int32 Index = 0; Index < 60 * 60 && !Out.bStood; ++Index)
		{
			See(At);
			Traffic->TickComponent(Frame, LEVELTICK_All, nullptr);
			World.Tick(Frame);
			const FDreamCityVehicle* Vehicle = Sim->GetVehicles().Find(Handle);
			int32 Slot = INDEX_NONE;
			Sim->GetVehicles().ForEach([&](const int32 Each, const FDreamCityVehicle& Other) { Slot = &Other == Vehicle ? Each : Slot; });
			if (Slot == INDEX_NONE)
			{
				Out.bLost = true;
				break;
			}
			const AActor* Actor = Traffic->GetVehicleActor(Slot);
			const IDreamCityTrafficVehicle* AsTraffic = Cast<IDreamCityTrafficVehicle>(Actor);
			// From the second step on: made an actor on the first.
			Out.bAsMeant &= Index < 4 || (AsTraffic && Traffic->GetVehicleMode(Slot) == (bBodies ? EDreamCityVehicleMode::Physics : EDreamCityVehicleMode::Kinematic));
			if (!AsTraffic)
			{
				continue;
			}
			const FVector Ground = (AsTraffic->GetTrafficOffset().Inverse() * Actor->GetActorTransform()).GetLocation();
			Out.Driven += FVector::Dist2D(Ground, At);
			At = Ground;
			const FTransform Told = Sim->TransformOf(Slot, 1.0);
			const FVector Right = Told.GetUnitAxis(EAxis::Y);
			const double Off = FVector::DotProduct(Ground - Told.GetLocation(), Right) * Kerb;
			Out.Most = FMath::Max(Out.Most, FMath::Abs(Off));
			Out.bStood = Vehicle->PullStage == EDreamCityPullStage::Standing;
			Out.Side = Vehicle->Side;
			Out.Off = Off;
		}
		Test.AddInfo(FString::Printf(TEXT("%s: stood %d, let go of %d; %.1f over by the traffic, its actor %.1f from there, at most %.1f from where it was told to be; driven %.0f cm"),
			bBodies ? TEXT("a body") : TEXT("moved along"), Out.bStood, Out.bLost, Out.Side, Out.Off, Out.Most, Out.Driven));
		return Out;
	}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBodySideWayTest, "DreamCity.Traffic.Near.TheWayABodyIsDrivenAlongLiesAsFarOverAsTheTrafficHasIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBodySideWayTest::RunTest(const FString& Parameters)
{
	const FDreamCityTraffic Traffic = DreamCity::BuildCity(CompileStraight(*this).Definition).Traffic;
	FDreamCityVehicleKind Car;
	Car.Length = 500.0;
	Car.Width = 185.0;
	FDreamCityTrafficSettings Settings;
	Settings.MaxVehicles = 10;
	Settings.Density = 0.0;
	Settings.DespawnRadius = 60000.0;
	FDreamCityVehicleSim Sim(MakeShared<const FDreamCityLaneGraph>(Traffic), {}, { Car }, Settings, 5);
	const FDreamCityLaneGraph& Graph = Sim.GetGraph();
	const int32 Lane = LaneEast(*this, Graph);
	if (Lane == INDEX_NONE)
	{
		return true;
	}
	const FDreamCityAgentHandle Handle = Sim.Add(Lane, 5000.0, 800.0, 0);
	FDreamCityViewer Viewer;
	Viewer.Location = Graph.PointAt(Lane, 5000.0) + FVector(0.0, 0.0, 400.0);
	Viewer.HalfFieldOfView = 1.0;
	// How far over to the kerb the points of its way lie from the lane's middle, the least and the most.
	const double Kerb = Sim.GetSettings().bKeepRight ? 1.0 : -1.0;
	const auto Over = [&](double& OutLeast, double& OutMost)
	{
		TArray<FVector> Way;
		Sim.WayAhead(Handle, 1500.0, 100.0, Way);
		OutLeast = TNumericLimits<double>::Max();
		OutMost = TNumericLimits<double>::Lowest();
		for (const FVector& Point : Way)
		{
			const FDreamCityTrackPoint On = Graph.FindNearest(Point, 1000.0, /*bLanesOnly*/ true);
			if (On.Track != Lane)
			{
				return false;
			}
			FVector Along = FVector::ForwardVector;
			const FVector Middle = Graph.PointAt(Lane, On.Distance, &Along);
			const double Aside = FVector::DotProduct(Point - Middle, FVector(-Along.Y, Along.X, 0.0).GetSafeNormal()) * Kerb;
			OutLeast = FMath::Min(OutLeast, Aside);
			OutMost = FMath::Max(OutMost, Aside);
		}
		return Way.Num() > 10;
	};
	double Least = 0.0;
	double Most = 0.0;
	TestTrue(TEXT("a way ahead"), Over(Least, Most));
	TestTrue(FString::Printf(TEXT("not over, down the middle of its lane: %.2f to %.2f"), Least, Most), FMath::Abs(Least) < 0.1 && FMath::Abs(Most) < 0.1);

	FDreamCityVehicleOrders Orders;
	Orders.ChangeLanes = -1;
	Orders.Side = 1000.0;
	Sim.SetOrders(Handle, Orders);
	for (int32 Index = 0; Index < 60; ++Index)
	{
		Sim.Step(1.0 / 30.0, { Viewer });
	}
	const FDreamCityVehicle* Vehicle = Sim.GetVehicles().Find(Handle);
	const double Side = 350.0 * 0.5 - 185.0 * 0.5 + Overhang;
	if (TestTrue(FString::Printf(TEXT("over as far as its lane has room, by the traffic: %.2f"), Vehicle ? Vehicle->Side : -1.0), Vehicle && FMath::Abs(Vehicle->Side - Side) < 0.1))
	{
		TestTrue(TEXT("a way ahead still"), Over(Least, Most));
		TestTrue(FString::Printf(TEXT("its way as far over as that: %.2f to %.2f of %.2f"), Least, Most, Side), FMath::Abs(Least - Side) < 0.1 && FMath::Abs(Most - Side) < 0.1);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBodySidePullOverTest, "DreamCity.Traffic.Near.ABodyPullingOverStandsByTheKerbAsTheTrafficHasIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBodySidePullOverTest::RunTest(const FString& Parameters)
{
	for (const bool bBodies : { false, true })
	{
		// Moved along, into the gutter; a body, short of the kerb's face.
		const double Side = 350.0 * 0.5 - 185.0 * 0.5 + (bBodies ? -BodyKerbClear : Overhang);
		const TCHAR* const What = bBodies ? TEXT("a body") : TEXT("moved along");
		const FPulled Out = PullOver(*this, bBodies);
		TestTrue(FString::Printf(TEXT("%s: that all along"), What), Out.bAsMeant);
		TestFalse(FString::Printf(TEXT("%s: never let go of"), What), Out.bLost);
		TestTrue(FString::Printf(TEXT("%s: driven there, 50 m at least: %.0f cm"), What, Out.Driven), Out.Driven >= 5000.0);
		if (TestTrue(FString::Printf(TEXT("%s: it stands within a minute"), What), Out.bStood))
		{
			TestTrue(FString::Printf(TEXT("%s: over to the kerb by the traffic: %.1f of %.1f"), What, Out.Side, Side), FMath::Abs(Out.Side - Side) < 1.0);
			TestTrue(FString::Printf(TEXT("%s: there itself, %.1f cm off"), What, Out.Off), FMath::Abs(Out.Off) <= Near);
		}
	}
	return true;
}
}

#endif
