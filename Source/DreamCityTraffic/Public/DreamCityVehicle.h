// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityTrafficVehicle.h"
#include "GameFramework/Pawn.h"
#include "DreamCityVehicle.generated.h"

class UBoxComponent;
class UPhysicalMaterial;
class UStaticMeshComponent;

/**
 * A vehicle that needs nothing but a mesh: a box the size of it in the physics scene, gliding on the ground and driven by
 * forces -- speeding up and braking along it, gripping the road across it, turning as its wheels' angle and its speed say.
 * Hit hard enough, it slides and spins; on its side, it is driven no more. A player drives it as the traffic does, by
 * SetInputs. A game wanting wheels and suspension brings its own vehicles (IDreamCityTrafficVehicle).
 */
UCLASS(Blueprintable, ClassGroup = "Dream City")
class DREAMCITYTRAFFIC_API ADreamCityVehicle : public APawn, public IDreamCityTrafficVehicle
{
	GENERATED_BODY()

public:
	ADreamCityVehicle();

	/** What it collides as: a box its size, its middle half its height up from the road. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dream City")
	TObjectPtr<UBoxComponent> Body;

	/** What it looks like. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dream City")
	TObjectPtr<UStaticMeshComponent> Look;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Driving", meta = (Units = "kg", ClampMin = "1"))
	float Mass = 1300.0f;

	/** How fast it speeds up at full throttle, and slows at full brake, cm/s². */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Driving", meta = (ClampMin = "0"))
	float Acceleration = 450.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Driving", meta = (ClampMin = "0"))
	float Braking = 900.0f;

	/** The most the road holds it across the way it faces, cm/s²; with the handbrake, a third of it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Driving", meta = (ClampMin = "0"))
	float Grip = 900.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Driving", meta = (Units = "cm", ClampMin = "1"))
	float WheelBase = 270.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Driving", meta = (Units = "deg", ClampMin = "1", ClampMax = "60"))
	float MaxSteerAngle = 35.0f;

	/** How quickly the way it turns follows its wheels, 1/s. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Driving", meta = (ClampMin = "0"))
	float SteerResponse = 6.0f;

	/** The share of its speed it loses a second with nothing pressed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Driving", meta = (ClampMin = "0", ClampMax = "1"))
	float RollingResistance = 0.03f;

	/** The fastest its turning may change, radians a second each second. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Driving", meta = (ClampMin = "0"))
	float MaxTurnChange = 6.0f;

	/** How fast it is pushed out of what it lies in when it begins to move on its own -- bumped while a car's body overlaps
	 *  it, taken in a crossing's paint -- cm/s: slowly, not thrown. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Driving", meta = (Units = "cm/s", ClampMin = "0"))
	float MaxPushOut = 150.0f;

	/** The share of its speed it loses a second off its wheels -- on its side, on its roof, in the air -- where no road
	 *  holds it: it comes to rest instead of sliding on as on ice. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Driving", meta = (ClampMin = "0"))
	float OffWheelsDamping = 1.5f;

	/** What its driver does with it: a player's controller, or the traffic's. */
	UFUNCTION(BlueprintCallable, Category = "Dream City")
	void SetInputs(const FDreamCityDriveInputs& InInputs);

	UFUNCTION(BlueprintPure, Category = "Dream City")
	FDreamCityDriveInputs GetInputs() const
	{
		return Inputs;
	}

	/** Whether it stands on its wheels on something: upright, and the road under it. */
	UFUNCTION(BlueprintPure, Category = "Dream City")
	bool IsOnItsWheels() const;

	UFUNCTION(BlueprintPure, Category = "Dream City")
	EDreamCityVehicleMode GetMode() const
	{
		return Mode;
	}

	/** Moves it as a body for DeltaSeconds by its inputs: what its tick does. */
	void Drive(float DeltaSeconds);

	virtual void Tick(float DeltaSeconds) override;

	virtual void SetTrafficMode(EDreamCityVehicleMode InMode, const FVector& Velocity) override;
	virtual void SetDriveInputs(const FDreamCityDriveInputs& InInputs) override;
	virtual UPrimitiveComponent* GetTrafficBody() const override;
	virtual FTransform GetTrafficOffset() const override;
	virtual void SetTrafficLook(UStaticMesh* Mesh, const FTransform& Placement, const FVector& Size) override;
	virtual double GetTrafficWheelBase() const override;
	virtual double GetTrafficMaxSteerAngle() const override;

private:
	FDreamCityDriveInputs Inputs;
	EDreamCityVehicleMode Mode = EDreamCityVehicleMode::Kinematic;

	/** The body slides on the road: what holds it is its grip, not the road's friction. */
	UPROPERTY(Transient)
	TObjectPtr<UPhysicalMaterial> Slippery;
};
