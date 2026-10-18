// Copyright DreamMoon. All Rights Reserved.

// What a whole city's agents cost a frame: the project's Xindu, its traffic, crowd and trains round a player walking a loop of
// its middle, measured frame by frame; and where its streets end in nothing. Named apart from the DreamCity tests, they run
// only when asked for: CityPerf.

#include "DreamCityAgentsSubsystem.h"
#include "DreamCityCrowdComponent.h"
#include "DreamCityData.h"
#include "DreamCityProject.h"
#include "DreamCityRoadNetwork.h"
#include "DreamCityTrafficComponent.h"
#include "DreamCityTrainsComponent.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityCityPerfTests
{
	struct FTimes
	{
		TArray<double> Each;

		void Add(const double Seconds)
		{
			Each.Add(Seconds * 1000.0);
		}

		FString Describe() const
		{
			if (Each.IsEmpty())
			{
				return TEXT("-");
			}
			TArray<double> Sorted = Each;
			Sorted.Sort();
			double Total = 0.0;
			for (const double Value : Each)
			{
				Total += Value;
			}
			return FString::Printf(TEXT("%.2f ms mean, %.2f p95, %.2f max"), Total / Each.Num(), Sorted[FMath::Min(int32(Sorted.Num() * 0.95), Sorted.Num() - 1)], Sorted.Last());
		}
	};
}

using namespace DreamCityCityPerfTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityXinduPerfTest, "CityPerf.Xindu.WhatTheCityAgentsCostAFrame",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityXinduPerfTest::RunTest(const FString& Parameters)
{
	// The city, as the project has it on disk.
	const FString File = FPaths::Combine(FPaths::ProjectDir(), TEXT("DCity/cities/XinduTokyo.dct"));
	double Started = FPlatformTime::Seconds();
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(File);
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	const double Baked = FPlatformTime::Seconds() - Started;
	if (!TestTrue(TEXT("the city is baked"), Data->Lots.Num() > 0))
	{
		return true;
	}

	TArray<FString> Lines;
	Lines.Add(TEXT("# Xindu: what the city agents cost a frame"));
	Lines.Add(FString::Printf(TEXT("- city: %d lots, %d places, %d lanes, %d walkways, %d stations; compiled, built and baked in %.1f s"), Data->Lots.Num(), Data->Points.Num(),
		Data->Traffic.Lanes.Num(), Data->Traffic.Walkways.Num(), Data->Transit.Stations.Num(), Baked));
	// The city's agents round a player walking a loop 250 m round the middle at 10 m/s, looking the way they go, for two minutes at
	// 30 frames a second: as the components come, and busier.
	const auto Measure = [&](const TCHAR* Name, const int32 MaxPeople, const float PeopleDensity, const int32 MaxVehicles, const float VehicleDensity)
	{
		DreamCityTests::FPhysicsWorld World;
		AActor* Holder = World.Get().SpawnActor<AActor>();
		UDreamCityTrafficComponent* Traffic = NewObject<UDreamCityTrafficComponent>(Holder, TEXT("Traffic"));
		UDreamCityCrowdComponent* Crowd = NewObject<UDreamCityCrowdComponent>(Holder, TEXT("Crowd"));
		UDreamCityTrainsComponent* Trains = NewObject<UDreamCityTrainsComponent>(Holder, TEXT("Trains"));
		Traffic->City = Data.Get();
		Crowd->City = Data.Get();
		Trains->City = Data.Get();
		Traffic->bActors = false;
		Crowd->bActors = false;
		Trains->bActors = false;
		Crowd->MaxPeople = MaxPeople;
		Crowd->Density = PeopleDensity;
		Traffic->MaxVehicles = MaxVehicles;
		Traffic->Density = VehicleDensity;
		Holder->SetRootComponent(Traffic);
		Traffic->RegisterComponent();
		Crowd->RegisterComponent();
		Trains->RegisterComponent();
		if (UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(Crowd))
		{
			Agents->SetHourOfDay(12.0f);
		}
		constexpr float Frame = 1.0f / 30.0f;
		constexpr int32 Frames = 30 * 120;
		FTimes TrafficTimes;
		FTimes CrowdTimes;
		FTimes TrainsTimes;
		FTimes All;
		int32 MostVehicles = 0;
		int32 MostPeople = 0;
		int32 MostPassengers = 0;
		int32 Worst = INDEX_NONE;
		double WorstTime = 0.0;
		for (int32 Index = 0; Index < Frames; ++Index)
		{
			const double Angle = Index * Frame * 1000.0 / 25000.0;
			FDreamCityViewer Viewer;
			Viewer.Location = FVector(25000.0 * FMath::Cos(Angle), 25000.0 * FMath::Sin(Angle), 180.0);
			Viewer.Forward = FVector(-FMath::Sin(Angle), FMath::Cos(Angle), 0.0);
			Viewer.HalfFieldOfView = FMath::DegreesToRadians(45.0);
			Traffic->SetViewers({ Viewer });
			Crowd->SetViewers({ Viewer });
			Trains->SetViewers({ Viewer });
			const double Begin = FPlatformTime::Seconds();
			Traffic->TickComponent(Frame, LEVELTICK_All, nullptr);
			const double AfterTraffic = FPlatformTime::Seconds();
			Crowd->TickComponent(Frame, LEVELTICK_All, nullptr);
			const double AfterCrowd = FPlatformTime::Seconds();
			Trains->TickComponent(Frame, LEVELTICK_All, nullptr);
			const double End = FPlatformTime::Seconds();
			// The first second fills the city: not what a frame costs after.
			if (Index >= 30)
			{
				TrafficTimes.Add(AfterTraffic - Begin);
				CrowdTimes.Add(AfterCrowd - AfterTraffic);
				TrainsTimes.Add(End - AfterCrowd);
				All.Add(End - Begin);
				if (End - Begin > WorstTime)
				{
					WorstTime = End - Begin;
					Worst = Index;
				}
			}
			MostVehicles = FMath::Max(MostVehicles, Traffic->NumVehicles());
			MostPeople = FMath::Max(MostPeople, Crowd->NumPeople());
			MostPassengers = FMath::Max(MostPassengers, Trains->GetPassengers().Num());
		}
		Lines.Add(FString::Printf(TEXT("## %s"), Name));
		Lines.Add(FString::Printf(TEXT("- at most %d vehicles, %d people, %d passengers, %d trains; %d parked"), MostVehicles, MostPeople, MostPassengers, Trains->NumTrains(), Traffic->NumParked()));
		Lines.Add(FString::Printf(TEXT("- traffic: %s"), *TrafficTimes.Describe()));
		Lines.Add(FString::Printf(TEXT("- crowd: %s"), *CrowdTimes.Describe()));
		Lines.Add(FString::Printf(TEXT("- trains: %s"), *TrainsTimes.Describe()));
		Lines.Add(FString::Printf(TEXT("- all: %s; the worst at frame %d"), *All.Describe(), Worst));
		TestTrue(FString::Printf(TEXT("%s: the city has its agents"), Name), MostVehicles > 0 && MostPeople > 0);
	};
	Measure(TEXT("As the components come"), 300, 40.0f, 250, 12.0f);
	Measure(TEXT("Busy"), 1500, 150.0f, 700, 40.0f);
	for (const FString& Line : Lines)
	{
		AddInfo(Line);
	}
	const FString Report = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("DreamCityPerf"), TEXT("Xindu.md"));
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Report), true);
	FFileHelper::SaveStringArrayToFile(Lines, *Report, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityXinduDeadEndsTest, "CityPerf.Xindu.WhereTheStreetsEndInNothing",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityXinduDeadEndsTest::RunTest(const FString& Parameters)
{
	// The city as the project has it on disk, laid out and built.
	const FString File = FPaths::Combine(FPaths::ProjectDir(), TEXT("DCity/cities/XinduTokyo.dct"));
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(File);
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityNetwork& Network = Built.Layout.Network;
	if (!TestTrue(TEXT("the city is laid out"), Network.Nodes.Num() > 0))
	{
		return true;
	}

	// A street ends in nothing where one street alone reaches a node of the ground: loose, or against the boundary, a shore
	// or a wall, which carry no traffic on.
	const auto KindOf = [&](const int32 SubEdge)
	{
		const FDreamCitySubEdge& Edge = Network.SubEdges[SubEdge];
		return Network.ParentEdges.IsValidIndex(Edge.ParentIndex) ? Network.ParentEdges[Edge.ParentIndex].Kind : EDreamCityRoadKind::Road;
	};
	TMap<FString, int32> ByWhere;
	TMap<FName, int32> ByClass;
	TArray<FString> Each;
	int32 Total = 0;
	for (const FDreamCityNode& Node : Network.Nodes)
	{
		if (Node.Layer != 0)
		{
			continue;
		}
		int32 Streets = 0;
		int32 Street = INDEX_NONE;
		const TCHAR* Against = TEXT("loose");
		for (const FDreamCityNodeLink& Link : Node.Links)
		{
			switch (KindOf(Link.SubEdge))
			{
			case EDreamCityRoadKind::Road:
				++Streets;
				Street = Link.SubEdge;
				break;
			case EDreamCityRoadKind::Boundary:
				Against = TEXT("the boundary");
				break;
			case EDreamCityRoadKind::Water:
				Against = TEXT("a shore");
				break;
			case EDreamCityRoadKind::Wall:
				Against = TEXT("a wall");
				break;
			}
		}
		if (Streets != 1)
		{
			continue;
		}
		++Total;
		const FDreamCitySubEdge& Edge = Network.SubEdges[Street];
		double Length = 0.0;
		for (int32 Index = 1; Index < Edge.Points.Num(); ++Index)
		{
			Length += FVector::Dist2D(Edge.Points[Index - 1], Edge.Points[Index]);
		}
		ByWhere.FindOrAdd(Against)++;
		ByClass.FindOrAdd(Edge.Class)++;
		Each.Add(FString::Printf(TEXT("- (%.0f m, %.0f m): %s, %s, %.0f m to the next node"), Node.Position.X / 100.0, Node.Position.Y / 100.0, *Edge.Class.ToString(), Against,
			Length / 100.0));
	}

	TArray<FString> Lines;
	Lines.Add(TEXT("# Xindu: where the streets end in nothing"));
	Lines.Add(FString::Printf(TEXT("- %d nodes, %d streets' pieces, %d lots; %d ends"), Network.Nodes.Num(), Network.SubEdges.Num(), Built.Layout.Lots.Num(), Total));
	for (const TPair<FString, int32>& Where : ByWhere)
	{
		Lines.Add(FString::Printf(TEXT("- against %s: %d"), *Where.Key, Where.Value));
	}
	for (const TPair<FName, int32>& Class : ByClass)
	{
		Lines.Add(FString::Printf(TEXT("- %s: %d"), *Class.Key.ToString(), Class.Value));
	}
	Lines.Add(TEXT("## Each"));
	Lines.Append(Each);
	for (int32 Index = 0; Index < FMath::Min(Lines.Num(), 12); ++Index)
	{
		AddInfo(Lines[Index]);
	}
	const FString Report = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("DreamCityPerf"), TEXT("XinduDeadEnds.md"));
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Report), true);
	FFileHelper::SaveStringArrayToFile(Lines, *Report, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	return true;
}

#endif
