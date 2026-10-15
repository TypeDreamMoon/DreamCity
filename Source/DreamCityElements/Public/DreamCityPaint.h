// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DreamCityPaint.generated.h"

/** One layer of a city's paint: the name a .dct reads it by, paint(Name), the colour the editor shows it in, and a
 *  weight per cell of the grid, 1 to 255 -- a cell not painted is 0. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityPaintLayer
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Dream City")
	FName Name;

	UPROPERTY(EditAnywhere, Category = "Dream City")
	FLinearColor Colour = FLinearColor(0.43f, 0.15f, 0.07f);

	UPROPERTY()
	TMap<FIntPoint, uint8> Cells;
};

/**
 * What a hand painted over a city for its .dct to read: layers of weights on a square grid in the XY plane, cell
 * (i, j) from Origin + (i, j) * CellSize to the next. A layer's weight at a point is its four nearest cells' weights,
 * blended by how near their centres are, from 0 to 1.
 */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityPaint
{
	GENERATED_BODY()

	/** Where cell (0, 0) starts, cm. */
	UPROPERTY()
	FVector2D Origin = FVector2D::ZeroVector;

	/** A cell's side, cm. */
	UPROPERTY(EditAnywhere, Category = "Dream City", meta = (ClampMin = 100))
	double CellSize = 500.0;

	UPROPERTY(EditAnywhere, Category = "Dream City")
	TArray<FDreamCityPaintLayer> Layers;

	int32 FindLayer(FName Name) const;

	FIntPoint CellOf(const FVector2D& Point) const;
	FVector2D CentreOf(const FIntPoint& Cell) const;

	/** The layer's weight at Point, 0 to 1; 0 for a layer it does not have. */
	double Weight(FName Layer, const FVector2D& Point) const;
	double Weight(int32 Layer, const FVector2D& Point) const;

	/**
	 * A dab of the brush: adds Strength, -1 to 1 -- below 0 rubs out -- to each cell of the layer whose centre lies
	 * within Radius of Centre, all of it inside Hardness of the radius, 0 to 1, and less towards the edge. Weights stay
	 * between 0 and 1; a cell rubbed out to 0 is gone. Returns whether a cell changed.
	 */
	bool Dab(int32 Layer, const FVector2D& Centre, double Radius, double Strength, double Hardness = 0.5);

	/** Every cell painted in any layer, as a box in the XY plane; empty when nothing is. */
	FBox2D Bounds() const;
};

/**
 * Paint laid over a city in the level, which its .dct names by outliner folder and label, as it names a spline:
 * city X(Paint = "Island/Zoning"). Its grid moves with the actor. The Dream City Paint editor mode paints it.
 */
UCLASS(ClassGroup = DreamCity, meta = (DisplayName = "Dream City Paint"))
class DREAMCITYELEMENTS_API ADreamCityPaintActor : public AActor
{
	GENERATED_BODY()

public:
	ADreamCityPaintActor();

	/** Its layers, the grid starting where the actor stands. */
	UPROPERTY(EditAnywhere, Category = "Dream City")
	FDreamCityPaint Paint;

	/** The paint where it lies in the world, as a city reads it. */
	FDreamCityPaint InWorld() const;

#if WITH_EDITOR
	virtual void PostEditUndo() override;
	virtual void PostEditUndo(TSharedPtr<ITransactionObjectAnnotation> TransactionAnnotation) override;

private:
	/** After an undo or a redo: says the paint changed. */
	void Undone();
#endif
};
