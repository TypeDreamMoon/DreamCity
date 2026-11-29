// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineBaseTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "DreamCitySmokeRun.generated.h"

class UDreamCityRuntimeComponent;

/**
 * A smoke run of the game over a city. With -DreamCitySmoke=<seconds> on the command line, the first player's view
 * flies circles over the map's city -- in towards its middle and out past its edge, and back -- for that long after a
 * warm-up, taking a screenshot a quarter, half and three quarters of the way; then what the frames cost and how memory
 * went are written to Saved/DreamCitySmoke/<map>_<mode>.json, the screenshots beside it, and the game quits. With
 * -DreamCityGrow too, the city is grown at run time: a Dream City Runtime component is put on its actor. Without the
 * switch it is never made.
 *
 * -DreamCitySmokeMap=/Game/... opens that map first, from whatever map the game started in: a shipping game logs
 * nothing, so a map that cannot be opened is said in Saved/DreamCitySmoke/travel_failure.txt before the game quits.
 *
 * -DreamCitySmokeWalk=<file> walks the view along the file's points instead -- a point a line, "X Y Z" in cm, on the ground:
 * a way on foot, as a city's walk graph finds one -- at -DreamCitySmokeWalkSpeed= cm/s (500, a run) once warm, at an
 * eye's height, looking the way it goes: the report's mode is then "walk", and its long frames say where the walker was.
 * -DreamCitySmokeCsv captures the frames measured to a CSV profile as well (Saved/Profiling/CSV), the navigation's categories
 * left out, and quits once it is written; -DreamCitySmokeMemReport writes a memreport -full as the run ends.
 *
 * The frames a screenshot is read back in are left out of what is measured, and counted.
 *
 * Every frame over 50 ms once warm is written down with what came between it and the frame before: garbage
 * collections and how long they took, levels added to and removed from the world -- a partitioned world's cells
 * streaming -- the runtime component's own time, how many objects there were, and where the view was.
 */
UCLASS()
class UDreamCitySmokeRun final : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

private:
	/** How long the run measures, and how long it flies before it starts to, seconds. */
	double Duration = 0.0;
	double Warmup = 20.0;

	double Elapsed = 0.0;
	double NextMemorySample = 0.0;
	int32 Screenshots = 0;

	/** Frames still to leave out after a screenshot was asked for, and how many were. */
	int32 ScreenshotFrames = 0;
	int32 FramesLeftOut = 0;
	bool bWarm = false;
	bool bDone = false;

	/** What it flies over: the city's bounds, or the map's origin when it finds no city. */
	FVector Centre = FVector::ZeroVector;
	double Radius = 50000.0;
	double Height = 6000.0;

	FString Mode;
	TWeakObjectPtr<UDreamCityRuntimeComponent> Runtime;

	/** With -DreamCitySmokeWalk=<file> -- a point a line, "X Y Z" in cm, on the ground -- the view walks those points at
	 *  -DreamCitySmokeWalkSpeed= cm/s (500, a run) once warm, at an eye's height over them, looking the way it goes; standing
	 *  at the first through the warm-up, at the last once there. */
	TArray<FVector> Walk;
	TArray<double> WalkAlong;
	double WalkSpeed = 500.0;
	static constexpr double EyeHeight = 170.0;
	FVector WalkedTo = FVector::ZeroVector;

	/** Capturing a CSV of the frames measured (-DreamCitySmokeCsv), until it is written. */
	bool bCsv = false;

	/** The data version the city was made at, and what it lacks of this build's for being older. */
	int32 CityVersion = 0;
	TArray<FString> CityLacking;

	/** Per frame once warm, milliseconds; and the memory in use once a second, megabytes. */
	TArray<float> FrameMs;
	TArray<float> GpuMs;
	TArray<float> GameMs;
	TArray<float> RenderMs;
	TArray<double> MemoryMB;

	/** Since the last tick: garbage collections and the time they took, levels added and removed, the runtime's time. */
	int32 Collections = 0;
	double CollectingSeconds = 0.0;
	double CollectStarted = 0.0;
	int32 LevelsAdded = 0;
	int32 LevelsRemoved = 0;
	double RuntimeSecondsBefore = 0.0;

	/** Each frame over 50 ms once warm. */
	TArray<TSharedPtr<class FJsonValue>> Hitches;

	FDelegateHandle PreCollectHandle;
	FDelegateHandle PostCollectHandle;
	FDelegateHandle LevelAddedHandle;
	FDelegateHandle LevelRemovedHandle;

	/** Opening the map asked for failed: says why and quits. */
	void TravelFailed(UWorld* InWorld, ETravelFailure::Type Failure, const FString& Error);

	void Finish();
};
