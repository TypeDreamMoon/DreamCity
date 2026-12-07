// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "WorldPartition/WorldPartitionStreamingSource.h"
#include "DreamCityRideStreaming.generated.h"

class ADreamCityActor;
struct FDreamCityRail;

namespace DreamCity::Far
{
	/** How long ahead of a train its line's cells are loaded, s, where the game does not say (DreamCity.Far.RideLead): enough at
	 *  90 km/h for a cell to load and draw before it is seen from the window. */
	inline constexpr float RideLead = 8.0f;

	/** How far round each point ahead of a train cells are loaded, m, where the game does not say (DreamCity.Far.RideRange). */
	inline constexpr float RideRange = 256.0f;

	/** How long a ride the game stops telling of is kept, s. */
	inline constexpr double RideStale = 1.0;

	/**
	 * Where along a line to load round, ahead of a train Along it, cm, running Direction (1 the way the line is drawn, -1 the
	 * other) at Speed, cm/s: from where it is to Lead seconds on -- round a loop, coming round; on an open line, to its end --
	 * a point every Spacing, cm, or nearer so that they reach it evenly. The first is where it is.
	 */
	DREAMCITYELEMENTS_API TArray<FVector> RideAheadOf(const FDreamCityRail& Line, double Along, int32 Direction, double Speed, double Lead, double Spacing);
}

/**
 * The rides along a city's lines (Far.md, Riding a line): where the game says a train is -- the city does not run its trains
 * -- a streaming source round each of points along its line ahead of it, as far as it runs in DreamCity.Far.RideLead seconds,
 * so that its world partition loads the cells the windows will see before they are seen. Each ride is told every frame it
 * runs; one not told for DreamCity::Far::RideStale seconds is dropped, and a ride's points behind the train go as it passes.
 * Play worlds alone.
 */
UCLASS()
class DREAMCITYELEMENTS_API UDreamCityRideStreaming : public UWorldSubsystem, public IWorldPartitionStreamingSourceProvider
{
	GENERATED_BODY()

public:
	/** A train Along a line of a city, cm, running Direction (1 the way the line is drawn, -1 the other) at Speed, cm/s: told
	 *  each frame, by a name of the game's. False where the city has no line so named. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Far View")
	bool SetRide(FName Ride, const ADreamCityActor* City, FName Line, float Along, float Speed, int32 Direction = 1);

	/** A ride over: its sources dropped now. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Far View")
	void EndRide(FName Ride);

	/** How many rides it holds now, and the points it loads round, in order, for each. */
	int32 NumRides() const { return Rides.Num(); }
	void SourcesNow(TArray<FWorldPartitionStreamingSource>& Sources) const;

	virtual void OnWorldBeginPlay(UWorld& World) override;
	virtual void Deinitialize() override;

	virtual bool GetStreamingSources(TArray<FWorldPartitionStreamingSource>& Sources) const override;
	virtual const UObject* GetStreamingSourceOwner() const override { return this; }

protected:
	virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;

private:
	struct FRide
	{
		TArray<FVector> Ahead;
		FRotator Facing = FRotator::ZeroRotator;
		double Told = 0.0;
	};
	TMap<FName, FRide> Rides;
	bool bRegistered = false;
	mutable bool bToldNoPartition = false;

	double Now() const;
};
