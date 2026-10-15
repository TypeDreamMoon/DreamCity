// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Debug/DebugDrawComponent.h"
#include "DreamCityPlotComponent.generated.h"

/**
 * What a plot looks like in the editor: its outline, a light fill over its footprint, the open ground its Setback keeps
 * clear, and its name and story above it. An editor-only component of ADreamCityPlotActor, hidden in a game and not in a
 * cooked one; it holds nothing the plot is made from.
 */
UCLASS(ClassGroup = DreamCity, NotBlueprintable, meta = (BlueprintSpawnableComponent = false))
class DREAMCITYELEMENTS_API UDreamCityPlotComponent : public UDebugDrawComponent
{
	GENERATED_BODY()

public:
	UDreamCityPlotComponent();

	/** Draws the plot again from the actor that holds this: its shape, its place, its label or its state changed. */
	void Refresh();

	virtual FBoxSphereBounds CalcBounds(const FTransform& LocalToWorld) const override;

	/** What it draws is in the world, so it is drawn again wherever the plot goes. */
	virtual bool ShouldRecreateProxyOnUpdateTransform() const override
	{
		return true;
	}

protected:
	virtual FDebugRenderSceneProxy* CreateDebugSceneProxy() override;
};
