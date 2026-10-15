// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityZones.h"
#include "GameFramework/Actor.h"
#include "DreamCityZoneActor.generated.h"

class ADreamCityActor;
class UDreamCityZoneShadeComponent;
class USplineComponent;
class UTextRenderComponent;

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
 * In the editor it draws its outline in a colour of its own -- a muted one for each district, another for each kind of
 * open ground -- over a light, translucent fill, and writes its name and what it says on the ground. A zone says nothing
 * to a game: it is for the editor and the compile, hidden in game, and cooked builds do not carry it.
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

	/** The city this zone is for; none is the city actor in the zone's level. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	TSoftObjectPtr<ADreamCityActor> City;

	/** Of two zones that cover a place and say the same rule, the one with the higher priority is heard; of equal
	 *  priority, the later by outliner folder and label. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	int32 Priority = 0;

	/** What it says of the blocks and lots it covers. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City", meta = (ShowOnlyInnerProperties))
	FDreamCityZoneRules Rules;

	/** Whether the zone is for Candidate: the city it names, else the city actor in the zone's own level. Null is any city, as
	 *  when a compile is not about one actor. The same question a plot asks (ADreamCityPlotActor::Serves). */
	bool Serves(const ADreamCityActor* Candidate) const;

	/** What its outline encloses, flat: the curve made a polyline within Tolerance (cm) of it, in world X and Y. The first
	 *  point is not repeated at the end. */
	TArray<FVector2D> Outline(double Tolerance = 10.0) const;

	/** The colour it is drawn in, opaque: the kind of open ground it reserves, else a muted one drawn from the name of
	 *  its district (the same every time, in every session), else a neutral one. */
	FLinearColor Tint() const;

	/** What it says, in a line: its district or reservation first, then the other rules it ticks in. Empty for a zone
	 *  that says nothing. */
	FString Describe() const;

	virtual void PostRegisterAllComponents() override;
	virtual void UnregisterAllComponents(bool bForReregister = false) override;
#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
	virtual void PostEditUndo() override;
	virtual void PostEditUndo(TSharedPtr<ITransactionObjectAnnotation> TransactionAnnotation) override;

	/** Draws the fill, the outline's colour and the name again from the shape and the rules as they are. */
	void RefreshShade();

	/** Says that the last compile of a city the zone is for left it out: Why under its name, in a warm colour, and Message
	 *  in its details. Both empty, it was taken. What the editor sets after each compile. */
	void SetLeftOut(const FString& Why, const FString& Message);

	/** Why the last compile left the zone out, and all it said; empty when it was taken. */
	const FString& GetLeftOutWhy() const
	{
		return LeftOutWhy;
	}

	const FString& GetLeftOutMessage() const
	{
		return LeftOutMessage;
	}
#endif

#if WITH_EDITORONLY_DATA
	/** The fill over the area. */
	UPROPERTY()
	TObjectPtr<UDreamCityZoneShadeComponent> Shade;

	/** The zone's name and what it says, lying on the ground at the middle of the area. */
	UPROPERTY()
	TObjectPtr<UTextRenderComponent> Label;
#endif

#if WITH_EDITOR
private:
	/** A property of the spline edited -- a point dragged, a point type or the loop changed -- keeps the outline closed
	 *  and draws the zone again. */
	void PropertyChanged(UObject* Object, FPropertyChangedEvent& Event);

	void LabelChanged(AActor* Changed);

	/** After an undo or a redo: draws the zone again and says it changed. */
	void Undone();

	FString LeftOutWhy;
	FString LeftOutMessage;
#endif
};
