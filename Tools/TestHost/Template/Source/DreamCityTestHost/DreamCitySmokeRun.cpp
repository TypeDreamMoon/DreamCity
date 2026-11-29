// Copyright DreamMoon. All Rights Reserved.

#include "DreamCitySmokeRun.h"

#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityRuntimeComponent.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "DynamicRHI.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformMemory.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "ProfilingDebugging/CsvProfiler.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "RenderTimer.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "UObject/UObjectArray.h"
#include "UObject/UObjectGlobals.h"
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
		// The data version the city was made at, and what an older one lacks of this build's (UDreamCityData::LackingSince).
		CityVersion = City->MadeVersion();
		CityLacking = CityVersion < UDreamCityData::LatestVersion() ? City->LackingSince(CityVersion) : TArray<FString>();
		UE_LOG(LogTemp, Display, TEXT("DreamCity smoke run: %s made at data version %d of %d%s%s"), *City->GetName(), CityVersion, UDreamCityData::LatestVersion(),
			CityLacking.IsEmpty() ? TEXT("") : TEXT(", lacking: "), *FString::Join(CityLacking, TEXT("; ")));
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
	FString WalkFile;
	if (FParse::Value(FCommandLine::Get(), TEXT("DreamCitySmokeWalk="), WalkFile))
	{
		TArray<FString> Lines;
		FFileHelper::LoadFileToStringArray(Lines, *WalkFile);
		for (const FString& Line : Lines)
		{
			TArray<FString> Numbers;
			if (Line.ParseIntoArrayWS(Numbers) >= 3)
			{
				Walk.Add(FVector(FCString::Atod(*Numbers[0]), FCString::Atod(*Numbers[1]), FCString::Atod(*Numbers[2])));
				WalkAlong.Add(WalkAlong.IsEmpty() ? 0.0 : WalkAlong.Last() + FVector::Dist(Walk[Walk.Num() - 2], Walk.Last()));
			}
		}
		FParse::Value(FCommandLine::Get(), TEXT("DreamCitySmokeWalkSpeed="), WalkSpeed);
		if (!Walk.IsEmpty())
		{
			Mode = TEXT("walk");
			UE_LOG(LogTemp, Display, TEXT("DreamCity smoke run: walking %d points, %.0f m, at %.0f cm/s"), Walk.Num(), WalkAlong.Last() / 100.0, WalkSpeed);
		}
		else
		{
			UE_LOG(LogTemp, Error, TEXT("DreamCity smoke run: no points to walk in %s"), *WalkFile);
		}
	}
	UE_LOG(LogTemp, Display, TEXT("DreamCity smoke run: %s, %.0f s after %.0f s of warm-up, circling %.0f m round (%.0f, %.0f)"),
		*Mode, Duration, Warmup, Radius / 100.0, Centre.X / 100.0, Centre.Y / 100.0);

	// What happens between frames, for the frames that stall.
	PreCollectHandle = FCoreUObjectDelegates::GetPreGarbageCollectDelegate().AddWeakLambda(this, [this]() { CollectStarted = FPlatformTime::Seconds(); });
	PostCollectHandle = FCoreUObjectDelegates::GetPostGarbageCollect().AddWeakLambda(this, [this]()
	{
		++Collections;
		CollectingSeconds += CollectStarted > 0.0 ? FPlatformTime::Seconds() - CollectStarted : 0.0;
		CollectStarted = 0.0;
	});
	LevelAddedHandle = FWorldDelegates::LevelAddedToWorld.AddWeakLambda(this, [this](ULevel*, UWorld*) { ++LevelsAdded; });
	LevelRemovedHandle = FWorldDelegates::LevelRemovedFromWorld.AddWeakLambda(this, [this](ULevel*, UWorld*) { ++LevelsRemoved; });
}

void UDreamCitySmokeRun::Deinitialize()
{
	FCoreUObjectDelegates::GetPreGarbageCollectDelegate().Remove(PreCollectHandle);
	FCoreUObjectDelegates::GetPostGarbageCollect().Remove(PostCollectHandle);
	FWorldDelegates::LevelAddedToWorld.Remove(LevelAddedHandle);
	FWorldDelegates::LevelRemovedFromWorld.Remove(LevelRemovedHandle);
	Super::Deinitialize();
}

void UDreamCitySmokeRun::Tick(const float DeltaTime)
{
	using namespace DreamCitySmokeRunPrivate;
	UWorld* World = GetWorld();
	// Done, its CSV asked to stop: quits once it is written.
	if (bDone && bCsv)
	{
#if CSV_PROFILER
		const FCsvProfiler* Csv = FCsvProfiler::Get();
		if (Csv && (Csv->IsCapturing() || Csv->IsWritingFile()))
		{
			return;
		}
#endif
		bCsv = false;
		FPlatformMisc::RequestExit(false, TEXT("DreamCitySmokeRun"));
		return;
	}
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
	if (APlayerController* Walker = World->GetFirstPlayerController(); Walker && !Walk.IsEmpty())
	{
		// Walking: as far along the points as it has walked since the warm-up, at an eye's height, looking the way it goes.
		const double Along = FMath::Clamp((Elapsed - Warmup) * WalkSpeed, 0.0, WalkAlong.Last());
		int32 Leg = 0;
		while (Leg + 2 < Walk.Num() && WalkAlong[Leg + 1] < Along)
		{
			++Leg;
		}
		const int32 Next = FMath::Min(Leg + 1, Walk.Num() - 1);
		const double Span = WalkAlong[Next] - WalkAlong[Leg];
		const FVector Foot = Span > 0.0 ? FMath::Lerp(Walk[Leg], Walk[Next], (Along - WalkAlong[Leg]) / Span) : Walk[Leg];
		WalkedTo = Foot;
		const FVector Way = Walk[Next] - Walk[Leg];
		if (APawn* Pawn = Walker->GetPawn())
		{
			Pawn->SetActorLocation(Foot + FVector(0.0, 0.0, EyeHeight - Pawn->BaseEyeHeight), false, nullptr, ETeleportType::TeleportPhysics);
		}
		Walker->SetControlRotation(FRotator(-3.0, Way.IsNearlyZero() ? Walker->GetControlRotation().Yaw : Way.Rotation().Yaw, 0.0));
	}
	else if (APlayerController* Player = World->GetFirstPlayerController())
	{
		const FRotator Facing(-15.0, FMath::RadiansToDegrees(Angle) + 90.0, 0.0);
		if (APawn* Pawn = Player->GetPawn())
		{
			Pawn->SetActorLocation(FVector(Where.X, Where.Y, Height), false, nullptr, ETeleportType::TeleportPhysics);
		}
		Player->SetControlRotation(Facing);
	}

	// What came since the last tick, and the runtime's time so far.
	const int32 CollectionsNow = Collections;
	const double CollectingNow = CollectingSeconds;
	const int32 AddedNow = LevelsAdded;
	const int32 RemovedNow = LevelsRemoved;
	Collections = 0;
	CollectingSeconds = 0.0;
	LevelsAdded = 0;
	LevelsRemoved = 0;
	const UDreamCityRuntimeComponent* Growing = Runtime.Get();
	const double RuntimeSeconds = Growing ? Growing->GetStats().TotalSeconds : 0.0;
	const double RuntimeNow = RuntimeSeconds - RuntimeSecondsBefore;
	RuntimeSecondsBefore = RuntimeSeconds;

	if (Elapsed < Warmup)
	{
		return;
	}
	// Once warm, the runtime's own counts start again: preparing the city and loading its meshes are not frames played.
	if (!bWarm)
	{
		bWarm = true;
		// -DreamCitySmokeCsv: the frames measured captured to a CSV as well, for what each GPU pass costs -- each pass's own with
		// r.GPUCsvStatsEnabled 1. Without the navigation's categories: the engine names their stats after its navigation data,
		// and a name that ends in a number stops the profile with an assertion (CsvProfiler.cpp, FNameOrIndexMask).
#if CSV_PROFILER
		if (FParse::Param(FCommandLine::Get(), TEXT("DreamCitySmokeCsv")) && GEngine)
		{
			for (const TCHAR* Category : { TEXT("NavTasks"), TEXT("NavTasksDelays"), TEXT("NavInvokers") })
			{
				const int32 Index = FCsvProfiler::GetCategoryIndex(Category);
				if (Index >= 0)
				{
					FCsvProfiler::Get()->EnableCategoryByIndex(Index, false);
				}
			}
			GEngine->Exec(World, TEXT("csvprofile start"));
			bCsv = true;
		}
#endif
		if (UDreamCityRuntimeComponent* Grower = Runtime.Get())
		{
			Grower->ResetStats();
		}
		RuntimeSecondsBefore = 0.0;
		return;
	}
	// The frames a screenshot is read back in are the run's own doing, not the game's: left out.
	if (ScreenshotFrames > 0)
	{
		--ScreenshotFrames;
		++FramesLeftOut;
		return;
	}
	const float Frame = DeltaTime * 1000.0f;
	const float Gpu = static_cast<float>(FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()));
	const float Game = static_cast<float>(FPlatformTime::ToMilliseconds(GGameThreadTime));
	const float Render = static_cast<float>(FPlatformTime::ToMilliseconds(GRenderThreadTime));
	FrameMs.Add(Frame);
	GpuMs.Add(Gpu);
	GameMs.Add(Game);
	RenderMs.Add(Render);
	if (Frame > 50.0f)
	{
		TSharedRef<FJsonObject> Hitch = MakeShared<FJsonObject>();
		Hitch->SetNumberField(TEXT("atSeconds"), Elapsed - Warmup);
		Hitch->SetNumberField(TEXT("frameMs"), Frame);
		Hitch->SetNumberField(TEXT("gameThreadMs"), Game);
		Hitch->SetNumberField(TEXT("renderThreadMs"), Render);
		Hitch->SetNumberField(TEXT("gpuMs"), Gpu);
		Hitch->SetNumberField(TEXT("runtimeMs"), RuntimeNow * 1000.0);
		Hitch->SetNumberField(TEXT("collections"), CollectionsNow);
		Hitch->SetNumberField(TEXT("collectingMs"), CollectingNow * 1000.0);
		Hitch->SetNumberField(TEXT("levelsAdded"), AddedNow);
		Hitch->SetNumberField(TEXT("levelsRemoved"), RemovedNow);
		Hitch->SetNumberField(TEXT("objects"), GUObjectArray.GetObjectArrayNumMinusAvailable());
		Hitch->SetNumberField(TEXT("x"), (Walk.IsEmpty() ? Where : WalkedTo).X);
		Hitch->SetNumberField(TEXT("y"), (Walk.IsEmpty() ? Where : WalkedTo).Y);
		Hitches.Add(MakeShared<FJsonValueObject>(Hitch));
	}
	if (Elapsed >= NextMemorySample)
	{
		MemoryMB.Add(UsedMB());
		NextMemorySample = Elapsed + 1.0;
	}
	// What the game showed, a quarter, half and three quarters of the way, to look at for what went missing.
	if (Screenshots < 3 && Elapsed >= Warmup + Duration * (Screenshots + 1) / 4.0)
	{
		++Screenshots;
		ScreenshotFrames = 3;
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
	Report->SetNumberField(TEXT("dataVersion"), CityVersion);
	Report->SetNumberField(TEXT("latestDataVersion"), UDreamCityData::LatestVersion());
	TArray<TSharedPtr<FJsonValue>> Lacking;
	for (const FString& Each : CityLacking)
	{
		Lacking.Add(MakeShared<FJsonValueString>(Each));
	}
	Report->SetArrayField(TEXT("lacking"), Lacking);
	Report->SetStringField(TEXT("configuration"), LexToString(FApp::GetBuildConfiguration()));
	Report->SetStringField(TEXT("rhi"), GDynamicRHI ? FString(GDynamicRHI->GetName()) : FString());
	Report->SetStringField(TEXT("adapter"), GRHIAdapterName);
	Report->SetNumberField(TEXT("seconds"), Duration);
	Report->SetNumberField(TEXT("warmupSeconds"), Warmup);
	Report->SetNumberField(TEXT("frames"), FrameMs.Num());
	Report->SetNumberField(TEXT("framesLeftOutForScreenshots"), FramesLeftOut);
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
	Report->SetArrayField(TEXT("hitches"), Hitches);

	if (const UDreamCityRuntimeComponent* Grower = Runtime.Get())
	{
		const FDreamCityRuntimeStats& Stats = Grower->GetStats();
		TSharedRef<FJsonObject> Grown = MakeShared<FJsonObject>();
		Grown->SetNumberField(TEXT("updates"), Stats.Updates);
		Grown->SetNumberField(TEXT("lotsPlaced"), Stats.LotsPlaced);
		Grown->SetNumberField(TEXT("dearestUpdateMs"), Stats.PeakSeconds * 1000.0);
		Grown->SetNumberField(TEXT("dearestUpdateLots"), Stats.PeakLots);
		Grown->SetBoolField(TEXT("dearestUpdateDrewStreets"), Stats.bPeakStreets);
		TSharedRef<FJsonObject> Phases = MakeShared<FJsonObject>();
		Phases->SetNumberField(TEXT("drop"), Stats.PeakPhases.Drop * 1000.0);
		Phases->SetNumberField(TEXT("queue"), Stats.PeakPhases.Queue * 1000.0);
		Phases->SetNumberField(TEXT("streets"), Stats.PeakPhases.Streets * 1000.0);
		Phases->SetNumberField(TEXT("grow"), Stats.PeakPhases.Grow * 1000.0);
		Phases->SetNumberField(TEXT("place"), Stats.PeakPhases.Place * 1000.0);
		Phases->SetNumberField(TEXT("placeGather"), Stats.PeakPhases.Gather * 1000.0);
		Phases->SetNumberField(TEXT("placePieces"), Stats.PeakPhases.Pieces * 1000.0);
		Phases->SetNumberField(TEXT("placeSurfaces"), Stats.PeakPhases.Surfaces * 1000.0);
		Phases->SetNumberField(TEXT("newComponents"), Stats.PeakPhases.NewComponents);
		Phases->SetNumberField(TEXT("add"), Stats.PeakPhases.Add * 1000.0);
		Phases->SetNumberField(TEXT("piecesAdded"), Stats.PeakPhases.Added);
		Phases->SetNumberField(TEXT("remove"), Stats.PeakPhases.Remove * 1000.0);
		Phases->SetNumberField(TEXT("piecesRemoved"), Stats.PeakPhases.Removed);
		Grown->SetObjectField(TEXT("dearestUpdatePhasesMs"), Phases);
		Grown->SetNumberField(TEXT("busyUpdates"), Stats.Busy);
		Grown->SetNumberField(TEXT("mostPiecesInAnUpdate"), Stats.MostPieces);
		Grown->SetNumberField(TEXT("cells"), Grower->GetCells().Num());
		Report->SetObjectField(TEXT("runtime"), Grown);
	}

	FString Text;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Text);
	FJsonSerializer::Serialize(Report, Writer);
	const FString Path = FPaths::ProjectSavedDir() / TEXT("DreamCitySmoke") / FString::Printf(TEXT("%s_%s.json"), *Map, *Mode);
	FFileHelper::SaveStringToFile(Text, *Path);
	UE_LOG(LogTemp, Display, TEXT("DreamCity smoke run written to %s"), *Path);
	// -DreamCitySmokeMemReport: what memory holds as the run ends (Saved/Profiling/MemReports), after it is measured.
	if (FParse::Param(FCommandLine::Get(), TEXT("DreamCitySmokeMemReport")) && GEngine)
	{
		GEngine->Exec(GetWorld(), TEXT("memreport -full"));
	}
	if (bCsv && GEngine)
	{
		// Quits once the CSV is written (Tick), not before.
		GEngine->Exec(GetWorld(), TEXT("csvprofile stop"));
		return;
	}
	FPlatformMisc::RequestExit(false, TEXT("DreamCitySmokeRun"));
}
