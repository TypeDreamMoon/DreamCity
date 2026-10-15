// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Debug/DebugDrawComponent.h"
#include "DreamCityTrafficDrawingComponent.generated.h"

/**
 * What moves along a city's streets is to move on, drawn in the editor over the city: each lane the way traffic runs on it, the
 * movements through the junctions, and the walkways. An editor-only component of ADreamCityActor, drawn while its Show Traffic
 * is ticked; hidden in a game and not in a cooked one.
 */
UCLASS(ClassGroup = DreamCity, NotBlueprintable, meta = (BlueprintSpawnableComponent = false))
class DREAMCITYELEMENTS_API UDreamCityTrafficDrawingComponent : public UDebugDrawComponent
{
	GENERATED_BODY()

public:
	UDreamCityTrafficDrawingComponent();

	/** Draws it again: the city was made again, or Show Traffic changed. */
	void Refresh();

	virtual FBoxSphereBounds CalcBounds(const FTransform& LocalToWorld) const override;

protected:
	virtual FDebugRenderSceneProxy* CreateDebugSceneProxy() override;
};
