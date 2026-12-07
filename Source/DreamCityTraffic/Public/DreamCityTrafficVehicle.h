// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityDriving.h"
#include "UObject/Interface.h"
#include "DreamCityTrafficVehicle.generated.h"

class UPrimitiveComponent;
class UStaticMesh;

/** What a vehicle actor is to the traffic at a moment. */
UENUM(BlueprintType)
enum class EDreamCityVehicleMode : uint8
{
	/** Put away: hidden, colliding with nothing, waiting to be used again. */
	Stored,

	/** Where the traffic puts it each frame, moved along its lane; its body in the physics scene is kinematic: it pushes what
	 *  it meets and is not pushed. */
	Kinematic,

	/** A body of its own in the physics scene, driven by its inputs: by the traffic's driver, or a player. */
	Physics,
};

UINTERFACE(MinimalAPI, meta = (CannotImplementInterfaceInBlueprint))
class UDreamCityTrafficVehicle : public UInterface
{
	GENERATED_BODY()
};

/**
 * What the traffic asks of a vehicle actor near the players. ADreamCityVehicle is one, needing nothing but a mesh; a game's
 * own vehicles -- wheeled, with suspension, a player's to drive -- are drawn into the traffic by implementing it.
 */
class DREAMCITYTRAFFIC_API IDreamCityTrafficVehicle
{
	GENERATED_BODY()

public:
	/** Becomes what Mode says; becoming a body, it goes at Velocity. */
	virtual void SetTrafficMode(EDreamCityVehicleMode Mode, const FVector& Velocity) = 0;

	/** What its driver does with it, while it is a body. Steering asks for its front wheels to be turned by that part of
	 *  GetTrafficMaxSteerAngle, the mean of them where they turn by different angles, as near as it can: the driver steers by
	 *  that angle and its wheelbase. One that gives its own physics something else is to work that out of it. */
	virtual void SetDriveInputs(const FDreamCityDriveInputs& Inputs) = 0;

	/** The body its hits are told by, and whose velocity is the vehicle's. */
	virtual UPrimitiveComponent* GetTrafficBody() const = 0;

	/**
	 * Where the actor stands in the frame the traffic places a vehicle in: its middle, on the road, facing the way it drives.
	 * The traffic puts the actor at this from that frame.
	 */
	virtual FTransform GetTrafficOffset() const
	{
		return FTransform::Identity;
	}

	/** Looks like a kind of the traffic's vehicles: Size its length, width and height, and Mesh drawn with Placement in the
	 *  traffic's frame. A vehicle that draws itself has nothing to do. */
	virtual void SetTrafficLook(UStaticMesh* Mesh, const FTransform& Placement, const FVector& Size)
	{
	}

	/** Between its axles, cm, for steering. */
	virtual double GetTrafficWheelBase() const
	{
		return 270.0;
	}

	/** The furthest its wheels turn, degrees, for steering: the driver's full lock. */
	virtual double GetTrafficMaxSteerAngle() const
	{
		return 35.0;
	}

	/** The furthest its wheels turn, degrees, going at Speed, cm/s: less than GetTrafficMaxSteerAngle for a car whose steering
	 *  is taken back as it goes faster. The traffic slows it for a bend to where it can turn it. */
	virtual double GetTrafficSteerAngleAt(const double Speed)
	{
		return GetTrafficMaxSteerAngle();
	}

	/** Whether it is wrecked, no car to drive: the traffic lets go of it, and never takes it up again until it is put away. */
	virtual bool IsWrecked() const
	{
		return false;
	}

	/** Taken by a player, or given back (UDreamCityTrafficComponent::TakeVehicle, ReleaseVehicle): while taken, the player
	 *  drives it as its own settings say, not as the traffic needs it driven. */
	virtual void SetTaken(const bool bTaken)
	{
	}
};
