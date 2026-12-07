// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "ChaosWheeledVehicleMovementComponent.h"
#include "CoreMinimal.h"

/**
 * What to give a Chaos vehicle's steering for its front wheels to be turned as its driver asks. The engine turns them by its
 * input through a function -- squared, as a Chaos vehicle is at first -- times a share by how fast it goes, and one of them by
 * less than the other; this takes all three back.
 *
 * For the plugin's own modules and its tests: no part of what a game may call, and as likely as not to change.
 */
namespace DreamCity::Traffic::ChaosSteering
{
	/** Why what is asked is given as it is, or not at all. */
	enum class EWhy : uint8
	{
		/** It is worked out. */
		None,

		/** Its settings: none of what is asked of it is worked out. */
		InputCurve,
		SteeringType,
		AngleRatio,
		Wheels,
		WheelAngle,
		FullAngle,
		SpeedCurve,

		/** What it is now: not worked out this once. */
		Speed,
		Share,

		/** No number is asked: it is given 0. */
		Asked,
	};

	/** Said of the car after its name: why, and what it is given. */
	DREAMCITYTRAFFICCHAOS_API const TCHAR* Say(EWhy Why);

	/** A wheel as the engine makes it. */
	struct FWheel
	{
		bool bSteered = false;

		/** The furthest it turns, degrees. */
		float Most = 0.0f;

		/** Where it stands at rest: X ahead, Y to the right. */
		FVector At = FVector::ZeroVector;
	};

	/** How one car is steered, worked out of how it is set as its physics is made. */
	class FSteering
	{
	public:
		/** Full is the angle, degrees, that a steering of 1 asks for. */
		DREAMCITYTRAFFICCHAOS_API FSteering(const FVehicleInputRateConfig& Input, const FVehicleSteeringConfig& Steering, TConstArrayView<FWheel> Wheels, double Full);

		/** Why none of what is asked of it is worked out; None where it is. */
		EWhy GetWhy() const
		{
			return Why;
		}

		/**
		 * What to give it for the mean of its front wheels to be turned by Asked, -1 to 1, of the full angle -- or as far as
		 * they turn at that speed -- going at Speed along itself, cm/s. As asked, where it cannot be worked out, OutWhy why.
		 */
		DREAMCITYTRAFFICCHAOS_API float Give(float Asked, double Speed, EWhy& OutWhy) const;

		/** The furthest the mean of its front wheels turns, degrees, going at Speed, cm/s, to the side it turns least to: no
		 *  more than Full. Fallback where what is asked of it is not worked out. */
		DREAMCITYTRAFFICCHAOS_API double MostAt(double Speed, double Fallback) const;

	private:
		EWhy Why = EWhy::None;
		bool bSquared = false;
		double Full = 0.0;

		/** The mean of its front wheels' angles, all its steering given to the right and to the left, and no share of it taken. */
		double Right = 0.0;
		double Left = 0.0;

		/** Its share by speed, mph, as the engine has it: sampled along its curve, and straight between those. */
		Chaos::FGraph Shares;
	};
}
