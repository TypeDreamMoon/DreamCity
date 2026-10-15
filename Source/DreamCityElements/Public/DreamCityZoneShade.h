// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/PrimitiveComponent.h"
#include "DreamCityZoneShade.generated.h"

/**
 * What a Dream City Zone draws over the ground it covers in the editor: its area as a light, translucent fill. It holds
 * the area in the zone's own space, so moving the zone moves it, and it draws nothing in a game: it is a visualization,
 * left out of cooked builds, hidden in game, with no collision and nothing to select.
 */
UCLASS(ClassGroup = DreamCity, NotBlueprintable, HideCategories = (Collision, Navigation, Physics, Lighting, Rendering, HLOD, Cooking))
class DREAMCITYELEMENTS_API UDreamCityZoneShadeComponent : public UPrimitiveComponent
{
	GENERATED_BODY()

public:
	UDreamCityZoneShadeComponent();

	/** Covers the area Ring encloses -- world X and Y, a simple polygon -- in the plane Height up, in Colour, alpha its
	 *  opacity. An area with fewer than three points covers nothing. */
	void SetShape(const TArray<FVector2D>& Ring, double Height, const FLinearColor& Colour);

	/** The triangles of the fill in the component's space, three indices each. */
	const TArray<FVector>& GetVertices() const
	{
		return Vertices;
	}

	const TArray<int32>& GetIndices() const
	{
		return Indices;
	}

	const FLinearColor& GetColour() const
	{
		return Colour;
	}

	virtual FPrimitiveSceneProxy* CreateSceneProxy() override;
	virtual FBoxSphereBounds CalcBounds(const FTransform& LocalToWorld) const override;

private:
	TArray<FVector> Vertices;
	TArray<int32> Indices;
	FLinearColor Colour = FLinearColor::Transparent;
};
