// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityTrafficVehicle.h"
#include "Templates/PimplPtr.h"
#include "WheeledVehiclePawn.h"
#include "DreamCityChaosVehicle.generated.h"

class UChaosVehicleWheel;
class UChaosWheeledVehicleMovementComponent;
class UPhysicsAsset;
class USkeletalMeshComponent;

namespace DreamCity::Traffic::ChaosSteering
{
	class FSteering;
}

/**
 * A wheeled vehicle of the engine's, Chaos, as the traffic's: a kind's Actor. Make a Blueprint of it for each car -- its
 * skeletal mesh and physics asset, its wheels' bones and classes, its engine -- as for any Chaos vehicle. The traffic
 * drives it as a player would, by throttle, brake and steering, with no controller needed; a player possesses it as any
 * vehicle pawn. Its wheels are drawn as Chaos has them (UDreamCityChaosWheels) unless its Blueprint gives its mesh an
 * animation Blueprint of its own. A car made of panels -- City Sample's, its doors, hood and bumpers each a body held to
 * its frame -- is driven as one body of them all, and comes apart only when it is wrecked (Panels).
 *
 * Told what to be, wrecked, mended or destroyed, its physics may be made again, which is not to be done while the physics
 * step runs: the engine's Chaos vehicle code drives it on the physics thread meanwhile, reading what is made again as it
 * goes. Asked to while the step may be running, it does as asked and logs an error saying so (Traffic.md).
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

	/**
	 * A physics asset of a body for each panel, each held to the frame, as City Sample's cars have. Driven, the car is one
	 * body of all their shapes, on its root, made from it as the car is; hit so hard its speed changes by CrashSpeed, it is
	 * wrecked: these bodies, each held as the asset holds it, those whose shapes come within LooseReach of the hit -- where
	 * they are hinged does not matter -- come loose where it changed by LooseSpeed; and the traffic drives it no more. Put
	 * away, it is whole again. Unset, its mesh's physics asset is what it is, and nothing wrecks it.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Panels")
	TObjectPtr<UPhysicsAsset> Panels;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Panels", meta = (Units = "cm/s", ClampMin = "0"))
	float CrashSpeed = 600.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Panels", meta = (Units = "cm/s", ClampMin = "0"))
	float LooseSpeed = 900.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Panels", meta = (Units = "cm", ClampMin = "0"))
	float LooseReach = 150.0f;

	UFUNCTION(BlueprintPure, Category = "Dream City")
	EDreamCityVehicleMode GetMode() const
	{
		return Mode;
	}

	/** Wrecks it now as a hit at Where that changed its speed by Speed does: its panels' bodies, those near Where loose. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Panels")
	void Wreck(const FVector& Where, float Speed);

	/** Whole again, as it was made. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Panels")
	void Mend();

	/** The one body of all its panels' shapes it is driven as; null without Panels. */
	UPhysicsAsset* GetWhole() const
	{
		return Whole;
	}

	UChaosWheeledVehicleMovementComponent* GetWheeledMovement() const;

	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(EEndPlayReason::Type Reason) override;

	virtual void SetTrafficMode(EDreamCityVehicleMode InMode, const FVector& Velocity) override;

	/**
	 * Its front wheels are turned, as the mean of them, by the part Steering says of GetTrafficMaxSteerAngle, as fast as its
	 * input goes and as far as they turn at its speed: what its input's function, its SteeringCurve and its AngleRatio make of
	 * what it is given is taken back first. Not for a car that is not set so it can be -- its input by a curve of its own,
	 * Ackermann, steered by others than two wheels at its front -- which is given Steering as it is, as a player would, and
	 * says so once. What a player gives it goes another way, as it is. How it is set is read as its physics is made of it:
	 * set it before, and not by SetWheelMaxSteerAngle or SetAffectedBySteering, which set its physics alone.
	 */
	virtual void SetDriveInputs(const FDreamCityDriveInputs& Inputs) override;
	virtual UPrimitiveComponent* GetTrafficBody() const override;
	virtual FTransform GetTrafficOffset() const override;
	virtual double GetTrafficWheelBase() const override;

	/** As far as its SteeringCurve lets its front wheels turn at that speed, as the mean of them and to the side they turn
	 *  least to; its full angle where its steering is not worked out (SetDriveInputs). */
	virtual double GetTrafficSteerAngleAt(double Speed) override;
	virtual bool IsWrecked() const override
	{
		return bWrecked;
	}

	/** Driven by the traffic, its brake is a brake, never reverse as the brake held at a standstill otherwise is: the
	 *  traffic stops cars by braking and never backs them. Taken by a player, as its Blueprint has it. */
	virtual void SetTaken(bool bTaken) override;

private:
	/** Hit hard enough, wrecked as the next frame begins: nothing is made or let go of in the physics scene while it tells
	 *  of its hits. */
	UFUNCTION()
	void OnBodyHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComponent, FVector NormalImpulse, const FHitResult& Hit);

	/** Its mesh made of Whole, or of Panels, going on as it went. */
	void Become(UPhysicsAsset* Asset, bool bSimulate);

	/** Whole again, as Mend: for SetTrafficMode, which has said already if it is asked to while the step may be running. */
	void MendNow();

	/** Logs an error if its world's physics step may be running: What, done now, may make its physics again. */
	void SayIfInStep(const TCHAR* What) const;

	/** How it is steered, worked out of how it is set since its physics was last made; null while it is not made. */
	const DreamCity::Traffic::ChaosSteering::FSteering* HowSteered();

	/** What to give its steering for its driver's; why it is not worked out said once of each. */
	float SteeringFor(float Asked);

	EDreamCityVehicleMode Mode = EDreamCityVehicleMode::Kinematic;

	TPimplPtr<DreamCity::Traffic::ChaosSteering::FSteering> Steered;

	/** Its first wheel as Steered was worked out: another once its physics has been made again. */
	TWeakObjectPtr<const UChaosVehicleWheel> SteeredWheel;

	/** A bit for each of why its steering was not worked out (EWhy) said already. */
	uint32 SteeringSaid = 0;

	UPROPERTY(Transient)
	TObjectPtr<UPhysicsAsset> Whole;

	/** Whether the brake held at a standstill reverses it, as its Blueprint has it: a player's, while taken. */
	bool bOwnReverseAsBrake = true;

	bool bWrecked = false;
	bool bWreckWaiting = false;
	FVector WreckAt = FVector::ZeroVector;
	float WreckSpeed = 0.0f;
};
