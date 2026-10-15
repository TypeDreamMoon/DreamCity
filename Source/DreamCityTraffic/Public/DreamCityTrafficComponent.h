// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "DreamCityAgents.h"
#include "DreamCityVehicleSim.h"
#include "DreamCityTrafficComponent.generated.h"

class UDreamCityData;
class UInstancedStaticMeshComponent;
class UStaticMesh;

/** A kind of vehicle the traffic is made of. */
USTRUCT(BlueprintType)
struct DREAMCITYTRAFFIC_API FDreamCityVehicleType
{
	GENERATED_BODY()

	/** What it looks like: one mesh, its front along +X. Its size is the mesh's, its wheels on the bottom of its bounds. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	TObjectPtr<UStaticMesh> Mesh;

	/** How often it comes among the others. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City", meta = (ClampMin = "0"))
	float Weight = 1.0f;
};

/**
 * A city's traffic, kept going round the players. Add it to a city's actor (its City is then the actor's), or to any actor
 * with City set. Vehicles drive the city's lanes a fixed step at a time, through junctions run by lights; they come where no
 * player sees them and go where none does; and each kind is drawn by instances of its mesh, between one step and the next.
 */
UCLASS(ClassGroup = "Dream City", meta = (BlueprintSpawnableComponent, DisplayName = "Dream City Traffic"))
class DREAMCITYTRAFFIC_API UDreamCityTrafficComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UDreamCityTrafficComponent();

	/** The baked city whose lanes are driven; when unset, the city actor's this is on. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	TObjectPtr<UDreamCityData> City;

	/** The vehicles it is made of; with none, boxes the size of a car. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Vehicles")
	TArray<FDreamCityVehicleType> Vehicles;

	/** How many vehicles there may be at once, round all players together. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Vehicles", meta = (ClampMin = "0"))
	int32 MaxVehicles = 250;

	/** Vehicles to a kilometre of lane round the players. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Vehicles", meta = (ClampMin = "0"))
	float Density = 12.0f;

	/** New vehicles come between MinSpawnDistance and SpawnRadius of a player, where no player sees them, and go beyond
	 *  DespawnRadius of every player, where none sees them. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Vehicles", meta = (Units = "cm", ClampMin = "0"))
	float SpawnRadius = 30000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Vehicles", meta = (Units = "cm", ClampMin = "0"))
	float MinSpawnDistance = 6000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Vehicles", meta = (Units = "cm", ClampMin = "0"))
	float DespawnRadius = 36000.0f;

	/** How far a player sees a vehicle: one nearer, in view, neither comes nor goes. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Vehicles", meta = (Units = "cm", ClampMin = "0"))
	float ViewDistance = 40000.0f;

	/** The limit on a road, km/h, by the rank of its class: the first for rank 0 and 1, the next for 2, and so on; the last
	 *  for every rank beyond. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Driving")
	TArray<float> SpeedLimits = { 30.0f, 30.0f, 40.0f, 50.0f, 60.0f };

	/** How long each road into a junction with lights has green, then yellow; and how long every road waits between one
	 *  road's yellow and the next one's green, s. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Driving", meta = (Units = "s", ClampMin = "1"))
	float Green = 15.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Driving", meta = (Units = "s", ClampMin = "0"))
	float Yellow = 3.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Driving", meta = (Units = "s", ClampMin = "0"))
	float AllRed = 2.0f;

	/** What the traffic's randomness is drawn from, with the city's seed; the same seed and players make the same traffic. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	int32 Seed = 0;

	/** Steps a second the traffic is moved at. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, AdvancedDisplay, Category = "Dream City", meta = (ClampMin = "5", ClampMax = "120"))
	float StepRate = 30.0f;

	/** How many vehicles there are. */
	UFUNCTION(BlueprintCallable, Category = "Dream City")
	int32 NumVehicles() const;

	/** Throws the traffic away; it is made again, filled round the players at once, on the next tick. */
	UFUNCTION(BlueprintCallable, Category = "Dream City")
	void Restart();

	/** Points of view to keep the traffic round instead of the players': a camera with no player, or a test. */
	void SetViewers(TArray<FDreamCityViewer> InViewers);
	void ClearViewers();

	/** The traffic as numbers; null until it is made. */
	const FDreamCityVehicleSim* GetSim() const
	{
		return Sim.Get();
	}

	/** How many times the traffic was made: once at first, and again for every bake of the city and every restart. */
	int32 GetTimesMade() const
	{
		return TimesMade;
	}

	/** The instances each kind of vehicle is drawn with, by kind. */
	const TArray<TObjectPtr<UInstancedStaticMeshComponent>>& GetMeshes() const
	{
		return Meshes;
	}

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void OnUnregister() override;

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
#endif

private:
	UDreamCityData* SourceCity() const;

	/** Makes the traffic for the city as it is now. False when there is no city, or it has no lanes. */
	bool Prepare();

	/** Puts every vehicle's instance where it stands, Alpha of the way into the next step. */
	void Draw(double Alpha);

	void Discard();

	/** The instances there are, all taken away. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> Meshes;

	TUniquePtr<FDreamCityVehicleSim> Sim;
	int32 TimesMade = 0;
	FDreamCityFixedStep Clock;
	bool bPopulated = false;

	/** The city and revision the traffic was made for. */
	TWeakObjectPtr<UDreamCityData> PreparedCity;
	int32 PreparedRevision = INDEX_NONE;

	/** How each kind's mesh is put on a vehicle's place: moved and scaled to stand its bounds on the road, centred. */
	TArray<FTransform> MeshPlacements;

	/** Each slot's instance: the vehicle it was drawn for, by number, and its kind and instance. */
	struct FDrawn
	{
		uint32 Number = MAX_uint32;
		int32 Kind = INDEX_NONE;
		int32 Instance = INDEX_NONE;
	};
	TArray<FDrawn> Drawn;

	/** Instances not drawing anything, by kind: hidden, to be used again. */
	TArray<TArray<int32>> Spare;

	/** Where each kind's instances stand, as last drawn, by instance. */
	TArray<TArray<FTransform>> Placed;

	TOptional<TArray<FDreamCityViewer>> GivenViewers;
};
