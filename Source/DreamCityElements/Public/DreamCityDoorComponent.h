// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ArrowComponent.h"
#include "DreamCityDoorComponent.generated.h"

/**
 * A way out of a building made by hand: a door people walk through, or a garage's that cars come out of. Put it where the way
 * out meets the ground, its arrow pointing out of the building, on a Dream City Plot or on anything attached to one. A city
 * reads it with the plot, as a grammar's point("door") or point("drive") is read (City.md, Ways out): the way out is met to the
 * street it faces and paved to it, and people go in and out there. Only the editor and a compile see it.
 */
UCLASS(ClassGroup = DreamCity, meta = (BlueprintSpawnableComponent, DisplayName = "Dream City Door"))
class DREAMCITYELEMENTS_API UDreamCityDoorComponent : public UArrowComponent
{
	GENERATED_BODY()

public:
	UDreamCityDoorComponent();

	/** A garage's: cars come out of the building here, and its driveway drops the kerb. Otherwise a door people walk through. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	bool bGarage = false;

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
#endif

private:
	/** A door's arrow green, a garage's amber. */
	void Colour();
};
