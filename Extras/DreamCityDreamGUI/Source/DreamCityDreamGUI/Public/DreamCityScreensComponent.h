// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "DreamCityScreensComponent.generated.h"

class UDreamUserWidget;
class UDreamWorldWidgetComponent;

/**
 * Live pages over a city's screens: at each of the MaxScreens screens nearest the view and turned to it (a grammar's or a
 * profile's point("screen", Size = ...), kept by the bake with its size: FDreamCityPoint::Size), a DreamGUI world widget a
 * centimetre before its face, as big as it, drawn by DreamUI's renderer behind what stands before it, fading out to the kit's
 * own screen beneath it as it goes farther off (DreamCity::Screens::Choose). A screen that is an ad's face too shows its
 * ad's brand's page of BrandWidgets, or none -- the bake's picture alone; any other, one of Widgets by H(its identity), so a
 * screen shows the same one every time (DreamCity::Screens::PageFor). Nothing is changed in the city's materials. Put it on
 * a city's actor, or let UDreamCityScreensSubsystem put one on each as the project's settings say.
 */
UCLASS(ClassGroup = "Dream City", meta = (BlueprintSpawnableComponent))
class DREAMCITYDREAMGUI_API UDreamCityScreensComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UDreamCityScreensComponent();

	/** What the screens that are no ad's face show: one of these each, by its identity. None, nothing is shown there. */
	UPROPERTY(EditAnywhere, Category = "Dream City|Screens")
	TArray<TSubclassOf<UDreamUserWidget>> Widgets;

	/** What a screen that is an ad's face too shows, by the name of its ad's brand in the city's brands table; a brand of none
	 *  shows the picture the bake drew there alone. */
	UPROPERTY(EditAnywhere, Category = "Dream City|Screens")
	TMap<FName, TSubclassOf<UDreamUserWidget>> BrandWidgets;

	/** What a board shows, by the anchor naming it: its screen the one marked a board nearest the anchor
	 *  (DreamCity::Boards::FindScreen), given this page and no other; the page draws the board's lines itself
	 *  (UDreamCityBoardsSubsystem::RegisterContent). */
	UPROPERTY(EditAnywhere, Category = "Dream City|Screens")
	TMap<FName, TSubclassOf<UDreamUserWidget>> BoardWidgets;

	/** How many screens show a page at once (the console's DreamCity.Screens.Max, where it is 0 or more, instead). */
	UPROPERTY(EditAnywhere, Category = "Dream City|Screens", meta = (ClampMin = 0, ClampMax = 64))
	int32 MaxScreens = 6;

	/** How far off a screen shows a page, cm, fading out from FadeFrom (the console's DreamCity.Screens.Reach, where it is 0 or
	 *  more, instead, FadeFrom as far into it). */
	UPROPERTY(EditAnywhere, Category = "Dream City|Screens", meta = (ClampMin = 0, Units = "cm"))
	float Reach = 4000.0f;

	UPROPERTY(EditAnywhere, Category = "Dream City|Screens", meta = (ClampMin = 0, Units = "cm"))
	float FadeFrom = 2500.0f;

	/** How many of a page's units to a centimetre of its screen. */
	UPROPERTY(EditAnywhere, Category = "Dream City|Screens", meta = (ClampMin = 0.25, ClampMax = 64))
	float Density = 4.0f;

	/** How often the pages are given to the screens again, seconds; 0, every frame. */
	UPROPERTY(EditAnywhere, AdvancedDisplay, Category = "Dream City|Screens", meta = (ClampMin = 0))
	float Interval = 0.0f;

	/** Gives the pages to the screens nearest View, looking along Facing (none, every way alike), both in the world. */
	void Refresh(const FVector& View, const FVector& Facing = FVector::ZeroVector);

	/** The pages shown now. */
	int32 ScreensShown() const { return Shown; }

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void OnUnregister() override;

private:
	/** The world widgets, and the screen each shows (an index into the city's points), INDEX_NONE for none. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UDreamWorldWidgetComponent>> Pool;

	TArray<int32> Showing;
	float SinceRefresh = 0.0f;
	int32 Shown = 0;
};
