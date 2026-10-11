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
 */
UCLASS()
class UDreamCitySmokeRun final : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

private:
	/** How long the run measures, and how long it flies before it starts to, seconds. */
	double Duration = 0.0;
	double Warmup = 20.0;

	double Elapsed = 0.0;
	double NextMemorySample = 0.0;
	int32 Screenshots = 0;
	bool bWarm = false;
	bool bDone = false;

	/** What it flies over: the city's bounds, or the map's origin when it finds no city. */
	FVector Centre = FVector::ZeroVector;
	double Radius = 50000.0;
	double Height = 6000.0;

	FString Mode;
	TWeakObjectPtr<UDreamCityRuntimeComponent> Runtime;

	/** Per frame once warm, milliseconds; and the memory in use once a second, megabytes. */
	TArray<float> FrameMs;
	TArray<float> GpuMs;
	TArray<float> GameMs;
	TArray<float> RenderMs;
	TArray<double> MemoryMB;

	/** Opening the map asked for failed: says why and quits. */
	void TravelFailed(UWorld* InWorld, ETravelFailure::Type Failure, const FString& Error);

	void Finish();
};
