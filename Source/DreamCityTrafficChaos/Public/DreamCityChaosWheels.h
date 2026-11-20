// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "VehicleAnimationInstance.h"
#include "DreamCityChaosWheels.generated.h"

/** Each wheel's bone drawn as its wheel is: turned, steered and moved on its suspension, over the mesh's reference pose. */
USTRUCT()
struct DREAMCITYTRAFFICCHAOS_API FDreamCityChaosWheelsProxy : public FVehicleAnimationInstanceProxy
{
	GENERATED_BODY()

	FDreamCityChaosWheelsProxy() = default;

	explicit FDreamCityChaosWheelsProxy(UAnimInstance* Instance)
		: FVehicleAnimationInstanceProxy(Instance)
	{
	}

	virtual bool Evaluate(FPoseContext& Output) override;
};

/**
 * What draws a wheeled vehicle's wheels with no animation Blueprint of its own: its wheels' bones as Chaos has its wheels
 * -- turned as they have turned, the front ones steered, each moved up and down on its suspension -- as the engine's wheel
 * controller would in a Blueprint. A Dream City Chaos vehicle's mesh draws with it unless its Blueprint gives it another.
 */
UCLASS(transient)
class DREAMCITYTRAFFICCHAOS_API UDreamCityChaosWheels : public UVehicleAnimationInstance
{
	GENERATED_BODY()

protected:
	virtual void NativeInitializeAnimation() override;
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override;

private:
	FDreamCityChaosWheelsProxy Proxy;
};
