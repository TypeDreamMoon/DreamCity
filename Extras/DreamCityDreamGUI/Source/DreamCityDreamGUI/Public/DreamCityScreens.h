// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Subsystems/WorldSubsystem.h"
#include "Templates/SubclassOf.h"
#include "DreamCityScreens.generated.h"

class UDreamUserWidget;
struct FDreamCityExpansion;
struct FDreamCityPoint;

namespace DreamCity::Screens
{
	/** A screen given a picture, and how much of it shows over the kit's own. */
	struct FShown
	{
		int32 Screen = INDEX_NONE;
		float Opacity = 0.0f;
	};

	/**
	 * Which of the screens -- each a face at Faces[i] looking out along Outs[i] -- show a picture to a view at View looking along
	 * Facing (none, every way alike): no more than Count, none farther than Reach; those turned to the view and before it first,
	 * nearest first, then the rest while there are pictures to spare. Each shows wholly up to FadeFrom of the reach and fades out
	 * beyond it, to nothing at Reach -- or, where more screens are turned to the view than are shown, at the nearest of them
	 * left out, so that a screen given a picture or left to the kit's own is never seen to change.
	 */
	DREAMCITYDREAMGUI_API TArray<FShown> Choose(TConstArrayView<FVector> Faces, TConstArrayView<FVector> Outs, const FVector& View, const FVector& Facing,
		int32 Count, double Reach, double FadeFrom);

	/** Where a picture lies over a screen's face at Face looking out along Out: a centimetre before it, its own face (a DreamGUI
	 *  panel's looks along its -X) turned out, upright, a unit of it Scale centimetres. */
	DREAMCITYDREAMGUI_API FTransform Placement(const FVector& Face, const FVector& Out, double Scale);

	/**
	 * The page a city's screen shows: where the screen is the face of an ad too and shows its picture (FDreamCityPoint::AdTable,
	 * Ad), the page BrandWidgets gives the ad's brand (DreamCity::Adverts::BrandOf, by its name in the city's brands table), so
	 * the page and the picture beneath it are of one brand -- none for a brand it gives none, the picture the bake drew there
	 * shown alone; any other screen, one of Widgets by H(its identity), as ever. None for none.
	 */
	DREAMCITYDREAMGUI_API TSubclassOf<UDreamUserWidget> PageFor(const FDreamCityPoint& Point, const FDreamCityExpansion& Expansion,
		TConstArrayView<TSubclassOf<UDreamUserWidget>> Widgets, const TMap<FName, TSubclassOf<UDreamUserWidget>>& BrandWidgets);
}

/** What the screens of every Dream City show near the view, where the city's actor has no UDreamCityScreensComponent of its own. */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Dream City Screens"))
class DREAMCITYDREAMGUI_API UDreamCityScreensSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Plugins"); }

	/** The pages the screens show, one each by its identity -- those that are no ad's face. None, they are the kit's alone. */
	UPROPERTY(Config, EditAnywhere, Category = "Screens")
	TArray<TSoftClassPtr<UDreamUserWidget>> Widgets;

	/** The page a screen that is an ad's face too shows, by the name of the ad's brand in the city's brands table: a brand of
	 *  none shows the picture the bake drew there alone. */
	UPROPERTY(Config, EditAnywhere, Category = "Screens")
	TMap<FName, TSoftClassPtr<UDreamUserWidget>> BrandWidgets;

	/** The page a board shows, by the anchor naming it (PLAZA_BOARD, AD_STREET): its screen the one marked a board nearest the
	 *  anchor (DreamCity::Boards::FindScreen). The page draws the board's lines itself, registering for them with
	 *  UDreamCityBoardsSubsystem; it is shown before any other page, its screen given no other. */
	UPROPERTY(Config, EditAnywhere, Category = "Screens")
	TMap<FName, TSoftClassPtr<UDreamUserWidget>> BoardWidgets;

	/** How many screens show a page at once: each is a DreamGUI canvas and a draw of its own. */
	UPROPERTY(Config, EditAnywhere, Category = "Screens", meta = (ClampMin = 0, ClampMax = 64))
	int32 MaxScreens = 6;

	/** How far off a screen shows a page, cm, fading out from FadeFrom. */
	UPROPERTY(Config, EditAnywhere, Category = "Screens", meta = (ClampMin = 0, Units = "cm"))
	float Reach = 4000.0f;

	UPROPERTY(Config, EditAnywhere, Category = "Screens", meta = (ClampMin = 0, Units = "cm"))
	float FadeFrom = 2500.0f;

	/** How many of a page's units to a centimetre of its screen: a 116 by 198 cm face is a page 464 by 792 at 4. */
	UPROPERTY(Config, EditAnywhere, Category = "Screens", meta = (ClampMin = 0.25, ClampMax = 64))
	float Density = 4.0f;
};

/** Puts a UDreamCityScreensComponent, as the settings say, on each city's actor in a game world that has none. */
UCLASS()
class DREAMCITYDREAMGUI_API UDreamCityScreensSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

private:
	void Dress(AActor* Actor);

	UPROPERTY(Transient)
	TArray<TSubclassOf<UDreamUserWidget>> Widgets;

	UPROPERTY(Transient)
	TMap<FName, TSubclassOf<UDreamUserWidget>> BrandWidgets;

	UPROPERTY(Transient)
	TMap<FName, TSubclassOf<UDreamUserWidget>> BoardWidgets;

	FDelegateHandle Spawned;
};
