// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "DreamCityBakeWalkCommandlet.generated.h"

/**
 * Bakes a body's walk for the crowd's far-off people (DreamCity::Crowd::BakeWalk) and saves it:
 *
 *   -run=DreamCityBakeWalk -Body=/Game/.../SKM_Body -Walk=/Game/.../Walk [-Idle=/Game/.../Idle] -Out=/Game/Crowd/Walks
 *       [-Name=Body] [-Frames=24] [-LOD=n] [-Speed=150] [-Facing=-90]
 *
 * writes SM_<Name>, T_<Name> and MI_<Name> under Out: the mesh is a person type's far-off Mesh.
 */
UCLASS()
class UDreamCityBakeWalkCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UDreamCityBakeWalkCommandlet();

	virtual int32 Main(const FString& Params) override;
};
