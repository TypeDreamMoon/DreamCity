// Copyright DreamMoon. All Rights Reserved.

// The lamps of a city's traffic lights, lit as the traffic runs: the library's corner profile stands a traffic light by each
// corner the traffic comes in by, its middle lens over the lanes coming in, facing them, and the bake keeps the lens with
// its junction and its road; the traffic finds every one, lights the lamp its road's light shows -- red nearest the road's
// middle, on whichever side traffic keeps to -- and nothing else, and lights the next as the light changes.

#include "DreamCityAgentsSubsystem.h"
#include "DreamCityData.h"
#include "DreamCityProject.h"
#include "DreamCitySignalLamps.h"
#include "DreamCityTrafficComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCitySignalLampsTests
{
	/** Two avenues crossing at the origin, a lane each way, their corners dressed by the library's corner profile. */
	const TCHAR* const Crossing = TEXT(R"DCT(import "@dreamcity/grammars/Streets.dcg";

city Lit(Seed = 3)
{
    Drive = {Drive};
    Boundary = rect(Size = (300m, 300m));
    network {
        Main  = line((-160m, 0m), (160m, 0m), Class = Avenue);
        Cross = line((0m, -160m), (0m, 160m), Class = Avenue);
        class Avenue { Width = 12m; Sidewalk = 4m; Lanes = (1, 1); Corner = 6m; Crossing = 4m; Corners = {Corners}; }
    }
    district All { Fill = none; }
}
)DCT");

	UDreamCityData* Bake(FAutomationTestBase& Test, const TCHAR* Drive, const TCHAR* Corners = TEXT("StreetCorner"))
	{
		DreamCityTests::FFileTable Files;
		Files.Texts.Add(TEXT("Cities/Lit.dct"), FString(Crossing).Replace(TEXT("{Drive}"), Drive, ESearchCase::CaseSensitive).Replace(TEXT("{Corners}"), Corners, ESearchCase::CaseSensitive));
		const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("DreamCity"));
		for (const TCHAR* Library : { TEXT("grammars/Streets.dcg"), TEXT("kits/Street.dck") })
		{
			FString Text;
			Test.TestTrue(FString::Printf(TEXT("the library's %s"), Library), Plugin.IsValid() && FFileHelper::LoadFileToString(Text, *FPaths::Combine(Plugin->GetBaseDir(), TEXT("Library"), Library)));
			Files.Texts.Add(FString(TEXT("Lib/")) + Library, Text);
		}
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Lit.dct"), DreamCityTests::SmallSources(Files));
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
		for (const FDreamCityDiagnostic& Diagnostic : Built.Diagnostics)
		{
			if (FPaths::GetCleanFilename(Diagnostic.File) == TEXT("Streets.dcg"))
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient);
		DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
		return Data;
	}

	/** How far a point is from a polyline, in plan. */
	double DistanceTo(TConstArrayView<FVector> Line, const FVector& Point)
	{
		double Nearest = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index + 1 < Line.Num(); ++Index)
		{
			const FVector2D A(Line[Index]);
			const FVector2D Along = FVector2D(Line[Index + 1]) - A;
			const double T = Along.SizeSquared() > 0 ? FMath::Clamp(FVector2D::DotProduct(FVector2D(Point) - A, Along) / Along.SizeSquared(), 0.0, 1.0) : 0.0;
			Nearest = FMath::Min(Nearest, FVector2D::Distance(FVector2D(Point), A + Along * T));
		}
		return Nearest;
	}

	/** The traffic lights' lenses as the bake keeps them: each above the lanes coming in by its road, facing them. */
	void CheckLenses(FAutomationTestBase& Test, const UDreamCityData& Data, const TCHAR* Drive)
	{
		const FDreamCityNetwork& Network = Data.Network;
		int32 Lenses = 0;
		int32 AtTheCrossing = 0;
		int32 OverTheLane = 0;
		int32 Facing = 0;
		int32 Up = 0;
		for (const FDreamCityPoint& Point : Data.Points)
		{
			if (!Point.HasTag(DreamCity::Signals::Signal))
			{
				continue;
			}
			++Lenses;
			const int32 Node = Network.FindNode(Point.Junction);
			AtTheCrossing += Node != INDEX_NONE && FVector2D(Network.Nodes[Node].Position).IsNearlyZero(100.0) ? 1 : 0;
			for (const FDreamCityLane& Lane : Data.Traffic.Lanes)
			{
				if (Lane.SubEdge == Point.Road && Lane.ToNode == Node && Lane.Points.Num() >= 2)
				{
					const FVector Way = (Lane.Points.Last() - Lane.Points[Lane.Points.Num() - 2]).GetSafeNormal2D();
					OverTheLane += DistanceTo(Lane.Points, Point.Location) < 150.0 ? 1 : 0;
					Facing += FVector::DotProduct(Point.Forward, Way) < -0.95 ? 1 : 0;
				}
			}
			Up += Point.Location.Z > 500.0 && Point.Location.Z < 600.0 ? 1 : 0;
		}
		Test.TestEqual(FString::Printf(TEXT("driving %s, a traffic light by each corner the traffic comes in by"), Drive), Lenses, 4);
		Test.TestEqual(TEXT("each at the crossing"), AtTheCrossing, Lenses);
		Test.TestEqual(TEXT("each over the lane coming in by its road"), OverTheLane, Lenses);
		Test.TestEqual(TEXT("facing the traffic in it"), Facing, Lenses);
		Test.TestEqual(TEXT("5.4 m up"), Up, Lenses);
	}

	struct FRunning
	{
		DreamCityTests::FPhysicsWorld World;
		UDreamCityTrafficComponent* Traffic = nullptr;

		explicit FRunning(UDreamCityData& City)
		{
			AActor* Holder = World.Get().SpawnActor<AActor>();
			Traffic = NewObject<UDreamCityTrafficComponent>(Holder);
			Traffic->City = &City;
			Traffic->bActors = false;
			Traffic->Density = 0.0f;
			FDreamCityViewer Viewer;
			Viewer.Location = FVector(0.0, 0.0, 1000.0);
			Viewer.Forward = FVector::ForwardVector;
			Viewer.HalfFieldOfView = FMath::DegreesToRadians(45.0);
			Traffic->SetViewers({ Viewer });
			Holder->SetRootComponent(Traffic);
			Traffic->RegisterComponent();
		}
	};

	/** The lamp each head has lit, by colour, INDEX_NONE where none or more than one is: 0 green, 1 yellow, 2 red. */
	TArray<int32> LitLamps(const UDreamCityTrafficComponent& Traffic)
	{
		TArray<int32> Lit;
		for (int32 Head = 0; Head < Traffic.GetSignalHeads().Num(); ++Head)
		{
			int32 Colour = INDEX_NONE;
			int32 Count = 0;
			for (int32 Each = 0; Each < Traffic.GetSignalLamps().Num(); ++Each)
			{
				FTransform Lamp;
				if (Traffic.GetSignalLamps()[Each]->GetInstanceTransform(Head, Lamp, true) && Lamp.GetLocation().Z > -1.0e6)
				{
					Colour = Each;
					++Count;
				}
			}
			Lit.Add(Count == 1 ? Colour : INDEX_NONE);
		}
		return Lit;
	}
}

using namespace DreamCitySignalLampsTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySignalLensesTest, "DreamCity.Traffic.Signals.ACornersTrafficLightStandsOverTheLaneComingInFacingIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySignalLensesTest::RunTest(const FString& Parameters)
{
	// The library's two corner profiles stand their traffic lights alike, with kerb stones round the corner or without.
	for (const TCHAR* Corners : { TEXT("StreetCorner"), TEXT("CornerSignals") })
	{
		for (const TCHAR* Drive : { TEXT("Right"), TEXT("Left") })
		{
			const TStrongObjectPtr<UDreamCityData> City(Bake(*this, Drive, Corners));
			CheckLenses(*this, *City, Drive);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySignalLampsTest, "DreamCity.Traffic.Signals.EachHeadLightsTheLampItsRoadsLightShows",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySignalLampsTest::RunTest(const FString& Parameters)
{
	for (const TCHAR* Drive : { TEXT("Right"), TEXT("Left") })
	{
		const TStrongObjectPtr<UDreamCityData> City(Bake(*this, Drive));
		FRunning Running(*City);
		UDreamCityTrafficComponent& Traffic = *Running.Traffic;
		Traffic.TickComponent(0.1f, LEVELTICK_All, nullptr);
		const TArray<FDreamCitySignalHead>& Heads = Traffic.GetSignalHeads();
		if (!TestEqual(FString::Printf(TEXT("driving %s, the traffic finds the four traffic lights"), Drive), Heads.Num(), 4)
			|| !TestEqual(TEXT("with a lamp of each colour"), Traffic.GetSignalLamps().Num(), 3))
		{
			continue;
		}
		const FDreamCityVehicleSim& Sim = *Traffic.GetSim();

		// Red nearest the road's middle: the head hangs over the lane coming in, its row of lamps across it.
		int32 RedInside = 0;
		for (const FDreamCitySignalHead& Head : Heads)
		{
			const FDreamCityNetwork& Network = City->Network;
			const FDreamCityLane* Lane = City->Traffic.Lanes.FindByPredicate([&Head](const FDreamCityLane& Each) { return Each.FromNode == Head.Road && Each.ToNode == Head.Node; });
			const int32 SubEdge = Lane ? Network.FindSubEdge(Lane->SubEdge) : INDEX_NONE;
			if (SubEdge != INDEX_NONE)
			{
				const TArray<FVector>& Middle = Network.SubEdges[SubEdge].Points;
				const double Red = DistanceTo(Middle, DreamCity::Signals::LampOf(Head, EDreamCitySignal::Red, 32.0, City->bKeepRight).GetLocation());
				const double Green = DistanceTo(Middle, DreamCity::Signals::LampOf(Head, EDreamCitySignal::Green, 32.0, City->bKeepRight).GetLocation());
				RedInside += Red + 40.0 < Green ? 1 : 0;
			}
		}
		TestEqual(TEXT("each head's red lamp nearest the road's middle"), RedInside, Heads.Num());

		// As the traffic runs, each head shows its road's light, one lamp lit, where it should be; one road at a time is green,
		// and every head goes through green, yellow and red.
		int32 Wrong = 0;
		int32 Misplaced = 0;
		int32 TwoGreen = 0;
		TArray<TSet<int32>> Seen;
		Seen.SetNum(Heads.Num());
		for (int32 Frame = 0; Frame < 900; ++Frame)
		{
			Traffic.TickComponent(0.1f, LEVELTICK_All, nullptr);
			const TArray<int32> Lit = LitLamps(Traffic);
			TSet<int32> GreenRoads;
			for (int32 Head = 0; Head < Heads.Num(); ++Head)
			{
				EDreamCitySignal Signal = EDreamCitySignal::None;
				double For = 0.0;
				Sim.LightOf(Heads[Head].Node, Heads[Head].Road, Signal, For);
				const int32 Expected = static_cast<int32>(Signal) - 1;
				Wrong += Lit[Head] == Expected ? 0 : 1;
				if (Lit[Head] != INDEX_NONE)
				{
					FTransform Lamp;
					Traffic.GetSignalLamps()[Lit[Head]]->GetInstanceTransform(Head, Lamp, true);
					Misplaced += Lamp.GetLocation().Equals(DreamCity::Signals::LampOf(Heads[Head], Signal, Traffic.SignalLampSpacing, City->bKeepRight).GetLocation(), 0.01) ? 0 : 1;
					Seen[Head].Add(Lit[Head]);
				}
				if (Signal == EDreamCitySignal::Green)
				{
					GreenRoads.Add(Heads[Head].Road);
				}
			}
			TwoGreen += GreenRoads.Num() > 1 ? 1 : 0;
		}
		TestEqual(TEXT("each head lights the lamp its road's light shows, and that alone"), Wrong, 0);
		TestEqual(TEXT("where its head says"), Misplaced, 0);
		TestEqual(TEXT("one road green at a time"), TwoGreen, 0);
		int32 AllThree = 0;
		for (const TSet<int32>& Colours : Seen)
		{
			AllThree += Colours.Num() == 3 ? 1 : 0;
		}
		TestEqual(TEXT("every head goes through green, yellow and red in a cycle"), AllThree, Heads.Num());
	}
	return true;
}

#endif
