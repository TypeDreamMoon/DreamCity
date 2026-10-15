// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityZones.h"
#include "GameFramework/Actor.h"
#include "DreamCityZoneActor.generated.h"

class USplineComponent;

/**
 * An area drawn in the level that gives the city under it rules of its own: which district its blocks are, whether
 * they are reserved as a park, a plaza or a square, whether their lots are built against each other, and the height,
 * setbacks, coverage and grammar of its lots, each only where its box is ticked (FDreamCityZoneRules). It is how a
 * person divides a city into areas by hand, without a Where in the .dct: a city compiled in a level reads the zones it
 * holds, as it reads its splines, and follows them as they are moved, reshaped or ruled differently.
 *
 * Its shape is a closed spline, edited in the viewport as a Dream City spline is. It is read flat: heights are ignored,
 * and the area is what the curve encloses in X and Y. Zones that overlap are heard rule by rule, the higher Priority
 * first (Docs/City.md, Zones).
 *
 * A zone says nothing to a game: it is for the editor and the compile, and cooked builds do not carry it.
 */
UCLASS(ClassGroup = DreamCity, meta = (DisplayName = "Dream City Zone"))
class DREAMCITYELEMENTS_API ADreamCityZoneActor : public AActor
{
	GENERATED_BODY()

public:
	ADreamCityZoneActor();

	/** Its outline: a closed loop, however it is edited. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dream City")
	TObjectPtr<USplineComponent> Spline;

	/** The city it belongs to, as its .dct names it; empty for every city a level holds. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	FName City;

	/** Of two zones that cover a place and say the same rule, the one with the higher priority is heard; of equal
	 *  priority, the later by outliner folder and label. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	int32 Priority = 0;

	/** What it says of the blocks and lots it covers. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City", meta = (ShowOnlyInnerProperties))
	FDreamCityZoneRules Rules;

	/** What its outline encloses, flat: the curve made a polyline within Tolerance (cm) of it, in world X and Y. The first
	 *  point is not repeated at the end. */
	TArray<FVector2D> Outline(double Tolerance = 10.0) const;

	virtual void PostRegisterAllComponents() override;
	virtual void UnregisterAllComponents(bool bForReregister = false) override;
#if WITH_EDITOR
	virtual void PostEditUndo() override;
#endif

private:
	/** Keeps the outline closed when the spline changes. */
	void SplineChanged();
};
