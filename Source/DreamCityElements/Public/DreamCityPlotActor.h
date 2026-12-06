// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"
#include "GameFramework/Actor.h"
#include "DreamCityPlotActor.generated.h"

class ADreamCityActor;
class UDreamCityData;
class USplineComponent;
class UDreamCityPlotComponent;

/** What a plot's footprint is. */
UENUM(BlueprintType)
enum class EDreamCityPlotShape : uint8
{
	/** A rectangle, Extent either side of the actor's place, turned and tilted with the actor. */
	Box,
	/** A closed spline, shaped in the viewport. */
	Spline,
};

/** How a plot that claims a generated lot stands with it, as the city was last made. */
UENUM(BlueprintType)
enum class EDreamCityLotState : uint8
{
	/** The city makes the lot and has it claimed: the plot stands on it. */
	Claimed,
	/** The city no longer makes the lot: a remake cut its block another way. The plot stays where the lot was. */
	Gone,
	/** The city makes the lot but it is no longer claimed, and grows a building on it again. The plot stays where it was. */
	Released,
};

/**
 * Ground for a building made by hand, drawn in the level: the places in a generated city where the building is a
 * story location, an apartment or a landmark, and the rest of the city is made round it. A city that reads the level
 * takes each plot as a landmark of its own (FDreamCityLandmark): roads that fills lay and lots keep Setback away from its
 * footprint, no other lot takes its land, and the footprint is a lot with no district, left empty for a building made by
 * hand or grown by Grammar as a stand-in until there is one.
 *
 * What is attached to the plot -- child actors, static meshes, a Blueprint -- is the hands': the city never touches it, so
 * moving the plot moves the building it holds and the city is made again round it.
 *
 * Its identity is PlotId, not its name or its place: moving, reshaping or renaming the plot keeps every lot that hangs off
 * it. A copy of the plot is a new plot, drawn, as for a spline (ADreamCitySplineActor): pasted, duplicated or duplicated by
 * code, it takes neither the identity nor a claim along. A copy of the map keeps both, as play-in-editor does. Drawn in the
 * editor as an outline, a light fill and its name; hidden in a game.
 *
 * A plot can also stand for a lot the city generated, claimed for a building made by hand (ClaimedLot; the claim itself is
 * in the city's overrides, FDreamCityLotOverride::bClaimed). It is no landmark then: the city keeps the lot where
 * generation put it and grows nothing on it, and the plot follows the lot whenever the city is made again, to the lot's
 * centre turned along its front, its outline the lot's. What is attached to it follows too.
 */
UCLASS(ClassGroup = DreamCity, meta = (DisplayName = "Dream City Plot"))
class DREAMCITYELEMENTS_API ADreamCityPlotActor : public AActor
{
	GENERATED_BODY()

public:
	ADreamCityPlotActor();

	/** The footprint's curve when Shape is Spline, in the actor's space; no points otherwise. The root, so what is attached
	 *  to the actor moves with it. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dream City")
	TObjectPtr<USplineComponent> Spline;

	/** A box by default; a closed spline once it is switched to one, which starts as the box was. Switching back to a box
	 *  forgets the curve. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	EDreamCityPlotShape Shape = EDreamCityPlotShape::Box;

	/** Half the box's width (X) and depth (Y), cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City", meta = (EditCondition = "Shape == EDreamCityPlotShape::Box", EditConditionHides, ClampMin = 50, Units = "cm"))
	FVector2D Extent = FVector2D(1000.0, 800.0);

	/** Open ground kept round the footprint: roads a fill lays and other lots stay this far away, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City", meta = (ClampMin = 0, Units = "cm"))
	double Setback = 0.0;

	/** A grammar the city imports, to grow a stand-in building on the plot until the real one is made; none leaves the lot
	 *  empty. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	FName Grammar;

	/** How tall the stand-in building is, cm: lot.height. Read only where Grammar names one. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City", meta = (ClampMin = 0, Units = "cm"))
	double Height = 1500.0;

	/** What the place is for -- Home, Shop, Station... -- for the people and vehicles that go to it (FDreamCityLot::Use);
	 *  none says nothing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	FName Use;

	/** What the place is for in the story, such as home: shown in the plot's label, and found from game code with
	 *  FindByStory. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	FName Story;

	/** The city this plot is for; none is the city actor in the plot's level. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	TSoftObjectPtr<ADreamCityActor> City;

	/** Its identity, kept by the city's lot: given when the plot is first placed, and not copied. */
	UPROPERTY(VisibleAnywhere, TextExportTransient, Category = "Dream City")
	FGuid PlotId;

	/** The generated lot this plot stands for, when it was made by claiming one; none for a plot drawn. Not copied: a copy
	 *  of a claimed plot is a plot drawn. */
	UPROPERTY(VisibleAnywhere, TextExportTransient, Category = "Dream City")
	FDreamCityId ClaimedLot;

	/** How the claimed lot stands with the city, as it was last made. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, TextExportTransient, Category = "Dream City")
	EDreamCityLotState LotState = EDreamCityLotState::Claimed;

	/** The claimed lot's footprint in the plot's own space, as the city last made it: what is drawn, and what GetFootprint
	 *  gives. */
	UPROPERTY(VisibleAnywhere, TextExportTransient, Category = "Dream City")
	TArray<FVector2D> LotOutline;

	/** A claim that reshapes its lot rather than empty it: the city grows the lot as ever -- its identity, its grammar --
	 *  on the plot's own footprint, its spline shaped in the viewport, and the lots beside it give way
	 *  (FDreamCityLotOverride::Outline). The plot stays where it is put. Not copied. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, TextExportTransient, Category = "Dream City")
	bool bReshapes = false;

	/** Whether the plot stands for a generated lot, claimed, and not for ground of its own. */
	bool IsClaimed() const
	{
		return ClaimedLot.IsValid();
	}

	/** Whether it reshapes the lot it claims: what the hand draws is the lot's outline. */
	bool IsReshaping() const
	{
		return IsClaimed() && bReshapes;
	}

	/** Puts a claimed plot where its lot is in the city Data baked: at the lot's centre, turned along its front, with its
	 *  outline, and says what became of the lot. A lot no longer made leaves the plot where it was. Changes nothing, and
	 *  makes nothing dirty, when the lot is where the plot already says. Data baked before the lot was claimed has it
	 *  unclaimed: bClaimedNow takes it for claimed all the same, as a plot just made on it does. */
	void FollowLot(const UDreamCityData& Data, bool bClaimedNow = false);

	/** The plot that has Story in World, the first by name when several do; null when none does. */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Dream City", meta = (WorldContext = "WorldContextObject"))
	static ADreamCityPlotActor* FindByStory(const UObject* WorldContextObject, FName InStory);

	/** The footprint in the world, X and Y in cm, and the height of the ground under it: its lowest point. A box is wound
	 *  counter-clockwise; empty for a spline of fewer than three points, and for a claimed plot before its lot is followed.
	 *  A claimed plot's is its lot's. */
	TArray<FVector2D> GetFootprint(double& OutBaseZ) const;

	/** The name its landmark goes by, which hangs its lot's identity: made from PlotId. */
	FName GetLandmarkName() const;

	/** What the plot is called to a person: its label, and its story. */
	FString GetCaption() const;

	/** Whether the plot is for City: the one it names, else the city actor in the plot's own level. Null is any city, as when
	 *  a compile is not about one actor. */
	bool Serves(const ADreamCityActor* Candidate) const;

	virtual void PostRegisterAllComponents() override;
	virtual void PostDuplicate(EDuplicateMode::Type DuplicateMode) override;

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
	virtual void PostEditImport() override;

	/** Draws the plot again: its shape, its place or its label changed. */
	void RefreshDrawing() const;
#endif

private:
#if WITH_EDITORONLY_DATA
	UPROPERTY(Transient)
	TObjectPtr<UDreamCityPlotComponent> Outline;
#endif

	/** Gives the plot an identity of its own if it has none, or has one another plot of the world holds and was made in this
	 *  session. */
	void EnsureOwnId();

#if WITH_EDITOR
	/** A shape just switched to: a curve starts as the box was, a box has no curve. */
	void ShapeChanged();
#endif
};
