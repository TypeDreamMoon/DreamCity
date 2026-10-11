// Copyright DreamMoon. All Rights Reserved.

#include "DreamCitySmokeRun.h"

#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityRuntimeComponent.h"
#include "Dom/JsonObject.h"
#include "DynamicRHI.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformMemory.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "RenderTimer.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "UnrealClient.h"

namespace DreamCitySmokeRunPrivate
{
	/** The value below which a share of the samples lie, Share from 0 to 1. */
	double Percentile(TArray<float> Samples, const double Share)
	{
		if (Samples.IsEmpty())
		{
			return 0.0;
		}
		Samples.Sort();
		const int32 Index = FMath::Clamp(FMath::CeilToInt32(Share * Samples.Num()) - 1, 0, Samples.Num() - 1);
		return Samples[Index];
	}

	double Mean(const TArray<float>& Samples)
	{
		double Sum = 0.0;
		for (const float Sample : Samples)
		{
			Sum += Sample;
		}
		return Samples.IsEmpty() ? 0.0 : Sum / Samples.Num();
	}

	TSharedRef<FJsonObject> Summary(const TArray<float>& Samples)
	{
		TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
		Out->SetNumberField(TEXT("mean"), Mean(Samples));
		Out->SetNumberField(TEXT("p50"), Percentile(Samples, 0.50));
		Out->SetNumberField(TEXT("p95"), Percentile(Samples, 0.95));
		Out->SetNumberField(TEXT("p99"), Percentile(Samples, 0.99));
		Out->SetNumberField(TEXT("max"), Percentile(Samples, 1.0));
		return Out;
	}

	double UsedMB()
	{
		return static_cast<double>(FPlatformMemory::GetStats().UsedPhysical) / (1024.0 * 1024.0);
	}
}

bool UDreamCitySmokeRun::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	double Seconds = 0.0;
	return Super::ShouldCreateSubsystem(Outer) && World && World->IsGameWorld() && FParse::Value(FCommandLine::Get(), TEXT("DreamCitySmoke="), Seconds) && Seconds > 0.0;
}

void UDreamCitySmokeRun::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	// The map asked for, opened from the one the game started in; this world is not measured.
	FString Map;
	if (FParse::Value(FCommandLine::Get(), TEXT("DreamCitySmokeMap="), Map) && FPackageName::ObjectPathToPackageName(Map) != InWorld.GetOutermost()->GetName())
	{
		bDone = true;
		GEngine->OnTravelFailure().AddUObject(this, &UDreamCitySmokeRun::TravelFailed);
		UGameplayStatics::OpenLevel(&InWorld, FName(*Map));
		return;
	}
	FParse::Value(FCommandLine::Get(), TEXT("DreamCitySmoke="), Duration);
	FParse::Value(FCommandLine::Get(), TEXT("DreamCitySmokeWarmup="), Warmup);
	Mode = TEXT("baked");
	for (TActorIterator<ADreamCityActor> It(&InWorld); It; ++It)
	{
		UDreamCityData* City = It->City;
		if (!City)
		{
			continue;
		}
		if (City->Bounds.IsValid)
		{
			Centre = City->Bounds.GetCenter();
			Radius = FMath::Max(City->Bounds.GetExtent().X, City->Bounds.GetExtent().Y);
			Height = City->Bounds.Min.Z + 6000.0;
		}
		if (FParse::Param(FCommandLine::Get(), TEXT("DreamCityGrow")))
		{
			UDreamCityRuntimeComponent* Grower = NewObject<UDreamCityRuntimeComponent>(*It, TEXT("DreamCitySmokeRuntime"));
			Grower->City = City;
			It->AddInstanceComponent(Grower);
			Grower->RegisterComponent();
			Runtime = Grower;
			Mode = TEXT("grown");
		}
		break;
	}
	UE_LOG(LogTemp, Display, TEXT("DreamCity smoke run: %s, %.0f s after %.0f s of warm-up, circling %.0f m round (%.0f, %.0f)"),
		*Mode, Duration, Warmup, Radius / 100.0, Centre.X / 100.0, Centre.Y / 100.0);
}

void UDreamCitySmokeRun::Tick(const float DeltaTime)
{
	using namespace DreamCitySmokeRunPrivate;
	UWorld* World = GetWorld();
	if (bDone || !World || !World->HasBegunPlay())
	{
		return;
	}
	Elapsed += DeltaTime;

	// Round the city at 25 m/s, the circle widening from a sixth of the city's half-width to past its edge and back
	// every minute: into its middle and out over the open, again and again.
	const double Breath = 0.5 + 0.5 * FMath::Sin(Elapsed * UE_DOUBLE_TWO_PI / 60.0);
	const double Round = Radius * (0.15 + 1.05 * Breath);
	const double Angle = Elapsed * 2500.0 / FMath::Max(Radius, 1000.0);
	const FVector Where = Centre + FVector(FMath::Cos(Angle) * Round, FMath::Sin(Angle) * Round, 0.0);
	if (APlayerController* Player = World->GetFirstPlayerController())
	{
		const FRotator Facing(-15.0, FMath::RadiansToDegrees(Angle) + 90.0, 0.0);
		if (APawn* Pawn = Player->GetPawn())
		{
			Pawn->SetActorLocation(FVector(Where.X, Where.Y, Height), false, nullptr, ETeleportType::TeleportPhysics);
		}
		Player->SetControlRotation(Facing);
	}

	if (Elapsed < Warmup)
	{
		return;
	}
	// Once warm, the runtime's own counts start again: preparing the city and loading its meshes are not frames played.
	if (!bWarm)
	{
		bWarm = true;
		if (UDreamCityRuntimeComponent* Grower = Runtime.Get())
		{
			Grower->ResetStats();
		}
	}
	FrameMs.Add(DeltaTime * 1000.0f);
	GpuMs.Add(static_cast<float>(FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles())));
	GameMs.Add(static_cast<float>(FPlatformTime::ToMilliseconds(GGameThreadTime)));
	RenderMs.Add(static_cast<float>(FPlatformTime::ToMilliseconds(GRenderThreadTime)));
	if (Elapsed >= NextMemorySample)
	{
		MemoryMB.Add(UsedMB());
		NextMemorySample = Elapsed + 1.0;
	}
	// What the game showed, a quarter, half and three quarters of the way, to look at for what went missing.
	if (Screenshots < 3 && Elapsed >= Warmup + Duration * (Screenshots + 1) / 4.0)
	{
		++Screenshots;
		FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("DreamCitySmoke") / FString::Printf(TEXT("%s_%s_%d.png"), *World->GetMapName(), *Mode, Screenshots), false, false);
	}
	if (Elapsed >= Warmup + Duration)
	{
		Finish();
	}
}

void UDreamCitySmokeRun::TravelFailed(UWorld* InWorld, const ETravelFailure::Type Failure, const FString& Error)
{
	const FString Path = FPaths::ProjectSavedDir() / TEXT("DreamCitySmoke") / TEXT("travel_failure.txt");
	FFileHelper::SaveStringToFile(FString::Printf(TEXT("%s: %s"), ETravelFailure::ToString(Failure), *Error), *Path);
	FPlatformMisc::RequestExit(false, TEXT("DreamCitySmokeRun"));
}

TStatId UDreamCitySmokeRun::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UDreamCitySmokeRun, STATGROUP_Tickables);
}

void UDreamCitySmokeRun::Finish()
{
	using namespace DreamCitySmokeRunPrivate;
	bDone = true;
	const UWorld* World = GetWorld();
	const FString Map = World ? World->GetMapName() : FString(TEXT("Unknown"));

	TSharedRef<FJsonObject> Report = MakeShared<FJsonObject>();
	Report->SetStringField(TEXT("map"), Map);
	Report->SetStringField(TEXT("mode"), Mode);
	Report->SetStringField(TEXT("configuration"), LexToString(FApp::GetBuildConfiguration()));
	Report->SetStringField(TEXT("rhi"), GDynamicRHI ? FString(GDynamicRHI->GetName()) : FString());
	Report->SetStringField(TEXT("adapter"), GRHIAdapterName);
	Report->SetNumberField(TEXT("seconds"), Duration);
	Report->SetNumberField(TEXT("warmupSeconds"), Warmup);
	Report->SetNumberField(TEXT("frames"), FrameMs.Num());
	Report->SetObjectField(TEXT("frameMs"), Summary(FrameMs));
	Report->SetObjectField(TEXT("gpuMs"), Summary(GpuMs));
	Report->SetObjectField(TEXT("gameThreadMs"), Summary(GameMs));
	Report->SetObjectField(TEXT("renderThreadMs"), Summary(RenderMs));
	int32 Over33 = 0;
	int32 Over50 = 0;
	int32 Over100 = 0;
	for (const float Ms : FrameMs)
	{
		Over33 += Ms > 33.4f ? 1 : 0;
		Over50 += Ms > 50.0f ? 1 : 0;
		Over100 += Ms > 100.0f ? 1 : 0;
	}
	Report->SetNumberField(TEXT("framesOver33ms"), Over33);
	Report->SetNumberField(TEXT("framesOver50ms"), Over50);
	Report->SetNumberField(TEXT("framesOver100ms"), Over100);

	// Memory: where it stood once warm, where it ended, its peak, and its trend over the run's second half, megabytes
	// per minute -- a steady climb there is a leak, the growing of a city in the first half is not.
	TSharedRef<FJsonObject> Memory = MakeShared<FJsonObject>();
	if (!MemoryMB.IsEmpty())
	{
		double Peak = 0.0;
		for (const double Sample : MemoryMB)
		{
			Peak = FMath::Max(Peak, Sample);
		}
		const int32 Half = MemoryMB.Num() / 2;
		const double Trend = MemoryMB.Num() - Half > 1 ? (MemoryMB.Last() - MemoryMB[Half]) / ((MemoryMB.Num() - 1 - Half) / 60.0) : 0.0;
		Memory->SetNumberField(TEXT("startMB"), MemoryMB[0]);
		Memory->SetNumberField(TEXT("endMB"), MemoryMB.Last());
		Memory->SetNumberField(TEXT("peakMB"), Peak);
		Memory->SetNumberField(TEXT("secondHalfMBPerMinute"), Trend);
	}
	Report->SetObjectField(TEXT("memory"), Memory);

	if (const UDreamCityRuntimeComponent* Grower = Runtime.Get())
	{
		const FDreamCityRuntimeStats& Stats = Grower->GetStats();
		TSharedRef<FJsonObject> Grown = MakeShared<FJsonObject>();
		Grown->SetNumberField(TEXT("updates"), Stats.Updates);
		Grown->SetNumberField(TEXT("lotsPlaced"), Stats.LotsPlaced);
		Grown->SetNumberField(TEXT("dearestUpdateMs"), Stats.PeakSeconds * 1000.0);
		Grown->SetNumberField(TEXT("cells"), Grower->GetCells().Num());
		Report->SetObjectField(TEXT("runtime"), Grown);
	}

	FString Text;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Text);
	FJsonSerializer::Serialize(Report, Writer);
	const FString Path = FPaths::ProjectSavedDir() / TEXT("DreamCitySmoke") / FString::Printf(TEXT("%s_%s.json"), *Map, *Mode);
	FFileHelper::SaveStringToFile(Text, *Path);
	UE_LOG(LogTemp, Display, TEXT("DreamCity smoke run written to %s"), *Path);
	FPlatformMisc::RequestExit(false, TEXT("DreamCitySmokeRun"));
}
