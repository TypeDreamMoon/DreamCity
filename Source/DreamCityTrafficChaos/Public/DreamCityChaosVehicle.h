// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityTrafficVehicle.h"
#include "WheeledVehiclePawn.h"
#include "DreamCityChaosVehicle.generated.h"

class UChaosWheeledVehicleMovementComponent;
class USkeletalMeshComponent;

/**
 * A wheeled vehicle of the engine's, Chaos, as the traffic's: a kind's Actor. Make a Blueprint of it for each car -- its
 * skeletal mesh and physics asset, its wheels' bones and classes, its engine -- as for any Chaos vehicle. The traffic
 * drives it as a player would, by throttle, brake and steering, with no controller needed; a player possesses it as any
 * vehicle pawn.
 */
UCLASS(Blueprintable, ClassGroup = "Dream City")
class DREAMCITYTRAFFICCHAOS_API ADreamCityChaosVehicle : public AWheeledVehiclePawn, public IDreamCityTrafficVehicle
{
	GENERATED_BODY()

public:
	ADreamCityChaosVehicle(const FObjectInitializer& ObjectInitializer);

	/** What it looks like, following the pose of the body's mesh: City Sample's cars drive a skeleton with nothing on it and
	 *  dress it with an exterior. With none set, the body's mesh is what is seen. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dream City")
	TObjectPtr<USkeletalMeshComponent> Exterior;

	/** Where the actor stands from the vehicle's middle on the road, in its frame, cm: for a mesh whose origin is elsewhere. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	FVector RoadOffset = FVector::ZeroVector;

	/** Between its axles, cm, for the traffic's steering. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City", meta = (Units = "cm", ClampMin = "1"))
	float WheelBase = 270.0f;

	UFUNCTION(BlueprintPure, Category = "Dream City")
	EDreamCityVehicleMode GetMode() const
	{
		return Mode;
	}

	UChaosWheeledVehicleMovementComponent* GetWheeledMovement() const;

	virtual void PostInitializeComponents() override;

	virtual void SetTrafficMode(EDreamCityVehicleMode InMode, const FVector& Velocity) override;
	virtual void SetDriveInputs(const FDreamCityDriveInputs& Inputs) override;
	virtual UPrimitiveComponent* GetTrafficBody() const override;
	virtual FTransform GetTrafficOffset() const override;
	virtual double GetTrafficWheelBase() const override;

private:
	EDreamCityVehicleMode Mode = EDreamCityVehicleMode::Kinematic;
};
