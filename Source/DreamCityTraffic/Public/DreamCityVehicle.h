// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityTrafficVehicle.h"
#include "GameFramework/Pawn.h"
#include "DreamCityVehicle.generated.h"

class UBoxComponent;
class UPhysicalMaterial;
class UStaticMeshComponent;

/** How a vehicle of the city's own drives as a body: what each step of the physics scene reads, on whichever thread it runs. */
struct FDreamCityBodyDriving
{
	/** cm/s² at full throttle and full brake; the most the road holds it across, cm/s². */
	double Acceleration = 450.0;
	double Braking = 900.0;
	double Grip = 900.0;

	/** cm, and radians. */
	double WheelBase = 270.0;
	double MaxSteerAngle = 0.6;

	/** 1/s; the share of its speed lost a second; radians a second each second. */
	double SteerResponse = 6.0;
	double RollingResistance = 0.03;
	double MaxTurnChange = 6.0;

	/**
	 * What driving by Inputs for Seconds does to a body on its wheels that faces as Frame does, moves at Velocity and turns at
	 * Turning, radians a second: how much faster it goes, cm/s², and turns, radians/s², each second of it -- speeding up and
	 * braking along it, never past standing still; gripping the road across it; turning about its up as its wheels' angle and
	 * its speed say, the way a car on four wheels turns about its rear axle.
	 */
	void Push(const FDreamCityDriveInputs& Inputs, const FTransform& Frame, const FVector& Velocity, const FVector& Turning, double Seconds,
		FVector& OutLinear, FVector& OutAngular) const;
};

/**
 * A vehicle that needs nothing but a mesh: a box the size of it in the physics scene, gliding on the ground and driven by
 * forces -- speeding up and braking along it, gripping the road across it, turning as its wheels' angle and its speed say.
 * Hit hard enough, it slides and spins; on its side, it is driven no more. A player drives it as the traffic does, by
 * SetInputs. As a body it is driven each step of the physics scene, by its inputs as the frame before that step left them
 * (UDreamCityDrivingSubsystem): with physics stepped at a fixed rate, the same however fast the frames come. A game wanting
 * wheels and suspension brings its own vehicles (IDreamCityTrafficVehicle).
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

	/** How it drives as a body, as its settings say. */
	FDreamCityBodyDriving GetBodyDriving() const;

	/** Whether it is driven now, made ready for the next step of the physics scene: a body, slowed as off its wheels where it is
	 *  not on them. False where it is no body, or not on its wheels. */
	bool PrepareToDrive();

	virtual void EndPlay(EEndPlayReason::Type Reason) override;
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
