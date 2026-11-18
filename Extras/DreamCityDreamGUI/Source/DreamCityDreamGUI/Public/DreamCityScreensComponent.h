// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "DreamCityScreensComponent.generated.h"

class UDreamUserWidget;
class UDreamWorldWidgetComponent;

/**
 * Live pictures over a city's screens: at each of the MaxScreens screens nearest the view (a grammar's or a profile's
 * point("screen", Size = ...), kept by the bake with its size: FDreamCityPoint::Size), a DreamGUI world widget a centimetre in
 * front of its face, as big as it, drawn by DreamUI's renderer behind what stands before it, fading out between FadeFrom and
 * Reach. Which of Widgets a screen shows is H(its identity), so a screen shows one every time. The screens farther off are
 * the kit's own, as they were: nothing is changed in the city's materials. Put it on a city's actor.
 */
UCLASS(ClassGroup = "Dream City", meta = (BlueprintSpawnableComponent))
class DREAMCITYDREAMGUI_API UDreamCityScreensComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UDreamCityScreensComponent();

	/** What the screens show: one of these each, by its identity. None, nothing is shown. */
	UPROPERTY(EditAnywhere, Category = "Dream City|Screens")
	TArray<TSubclassOf<UDreamUserWidget>> Widgets;

	/** How many of the screens nearest the view show a picture at once: each is a canvas and a draw of its own. */
	UPROPERTY(EditAnywhere, Category = "Dream City|Screens", meta = (ClampMin = 0, ClampMax = 32))
	int32 MaxScreens = 6;

	/** How far off a screen shows a picture, cm, fading out from FadeFrom. */
	UPROPERTY(EditAnywhere, Category = "Dream City|Screens", meta = (ClampMin = 0, Units = "cm"))
	float Reach = 4000.0f;

	UPROPERTY(EditAnywhere, Category = "Dream City|Screens", meta = (ClampMin = 0, Units = "cm"))
	float FadeFrom = 2500.0f;

	/** How often the widgets are moved to the screens nearest the view, seconds. */
	UPROPERTY(EditAnywhere, AdvancedDisplay, Category = "Dream City|Screens", meta = (ClampMin = 0.05))
	float Interval = 0.25f;

	/** Moves the widgets to the screens nearest View, in the world. */
	void Refresh(const FVector& View);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void OnUnregister() override;

private:
	UPROPERTY(Transient)
	TArray<TObjectPtr<UDreamWorldWidgetComponent>> Pool;

	float SinceRefresh = 0.0f;
};
