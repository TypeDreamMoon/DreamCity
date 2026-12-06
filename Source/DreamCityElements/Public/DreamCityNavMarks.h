// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "NavRelevantComponent.h"
#include "Templates/SubclassOf.h"
#include "DreamCityNavMarks.generated.h"

class AActor;
class UDreamCityData;
class UNavAreaBase;
class USceneComponent;
struct FDreamCityCell;
struct FDreamCityLotBody;

/** What a part of a city is on its navigation mesh (Navigation.md, What each part is). */
UENUM()
enum class EDreamCityNavMarkKind : uint8
{
	/** A carriageway, a bus or a bike lane, coloured paving: walked, and dearly. */
	Road,
	/** A crossing over a road: walked as the sidewalks are, over what the road marked. */
	Crossing,
	/** No way at all: a roof, a building's floors over its ground floor, a railway's track. */
	Closed,
	/** A lift between two floors of ways, a link from one end to the other. */
	Lift,
};

/** A convex piece of a part of a city as its navigation mesh marks it: its outline, counter-clockwise, and the heights
 *  between which it marks, world cm. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityNavMark
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FVector2D> Points;

	UPROPERTY()
	double MinZ = 0.0;

	UPROPERTY()
	double MaxZ = 0.0;

	bool operator==(const FDreamCityNavMark& Other) const
	{
		return Points == Other.Points && MinZ == Other.MinZ && MaxZ == Other.MaxZ;
	}
};

/** A lift on the navigation mesh: its two ends, world cm. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityNavLink
{
	GENERATED_BODY()

	UPROPERTY()
	FVector Left = FVector::ZeroVector;

	UPROPERTY()
	FVector Right = FVector::ZeroVector;

	bool operator==(const FDreamCityNavLink& Other) const
	{
		return Left == Other.Left && Right == Other.Right;
	}
};

/** What of a city a cell marks on its navigation mesh: its marks of each kind, and its lifts. */
struct DREAMCITYELEMENTS_API FDreamCityCellNavigation
{
	TArray<FDreamCityNavMark> Marks[4];
	TArray<FDreamCityNavLink> Lifts;

	TArray<FDreamCityNavMark>& Of(const EDreamCityNavMarkKind Kind) { return Marks[static_cast<uint8>(Kind)]; }
	const TArray<FDreamCityNavMark>& Of(const EDreamCityNavMarkKind Kind) const { return Marks[static_cast<uint8>(Kind)]; }
	bool IsEmpty() const;
	int32 Num() const;
};

/**
 * One kind of what a city's cell marks on its navigation mesh (Navigation.md): its marks of Kind, each a convex area of the
 * kind's navigation area -- or, a lift, its links. One a kind, each an element of the mesh of its own, so that the mesh sorts
 * no kind among another's and a tile sees only the marks of the cells it is in. Made by the bake and saved with its cell.
 */
UCLASS(ClassGroup = (DreamCity))
class DREAMCITYELEMENTS_API UDreamCityCellNavComponent : public UNavRelevantComponent
{
	GENERATED_BODY()

public:
	UDreamCityCellNavComponent();

	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	EDreamCityNavMarkKind Kind = EDreamCityNavMarkKind::Road;

	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	TArray<FDreamCityNavMark> Marks;

	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	TArray<FDreamCityNavLink> Links;

	virtual void GetNavigationData(FNavigationRelevantData& Data) const override;
	virtual void CalcAndCacheBounds() const override;
};

// What a city's cells mark on its navigation mesh, as a bake works it out (Navigation.md, What each part is).
namespace DreamCity::Navigation
{
	/** How many marks one element of a cell's navigation -- one kind of mark of it -- holds before it is said (DCF1006): each
	 *  tile the element's bounds reach looks at every one of them as it is made. A first guess, to be measured on a large
	 *  city. */
	inline constexpr int32 MarksBudget = 1024;

	/** How far over and under a road's surface its mark reaches, cm. */
	inline constexpr double Reach = 100.0;

	/** How much a convex piece of a surface may rise across itself, cm: no more, so that no mark reaches a floor of ways
	 *  over or under it. */
	inline constexpr double MostRise = 100.0;

	/** A lot's ground floor kept: closed from its base and this over, cm, to its bodies' top and ClosedOverTop over. */
	inline constexpr double GroundFloor = 250.0;
	inline constexpr double ClosedOverTop = 300.0;

	/** What a way over a lot keeps open of what is closed over it, under it and over it, cm. */
	inline constexpr double UnderWay = 100.0;
	inline constexpr double OverWay = 250.0;

	/** Triangles -- three corners each, world cm -- as few convex pieces, each of them rising no more than MostRise
	 *  across itself: neighbours that share an edge merged while what they make stays convex. Each piece an outline,
	 *  counter-clockwise from above. */
	DREAMCITYELEMENTS_API void ConvexPieces(TConstArrayView<FVector> Corners, TArray<TArray<FVector>>& OutPieces);

	/**
	 * What Cell marks (Navigation.md): its carriageways, bus and bike lanes and coloured paving a road's; its crossings;
	 * closed, its railways' tracks, and of each lot with bodies in it (Bodies, in the space BodiesToWorld takes to the
	 * world), the part of it in the cell from GroundFloor over its base to ClosedOverTop over its bodies' top -- but for
	 * what is kept open round a way that goes over it; and the lifts of City's walkways whose middles are in it. Rect is
	 * the square of the grid the cell is, world cm.
	 */
	DREAMCITYELEMENTS_API FDreamCityCellNavigation MarksOf(const UDreamCityData& City, const FDreamCityCell& Cell, const FBox2D& Rect,
		TConstArrayView<FDreamCityLotBody> Bodies, const FTransform& BodiesToWorld);

	/** Whether Components hold Navigation as it is, a kind each. */
	DREAMCITYELEMENTS_API bool HasMarks(TConstArrayView<TObjectPtr<UDreamCityCellNavComponent>> Components, const FDreamCityCellNavigation& Navigation);

	/** Owner's components of its navigation, under Parent, made again as Navigation is: one a kind it holds, the ones it
	 *  held before taken away. */
	DREAMCITYELEMENTS_API void SetMarks(AActor& Owner, USceneComponent* Parent, TArray<TObjectPtr<UDreamCityCellNavComponent>>& Components,
		const FDreamCityCellNavigation& Navigation);

	/** The navigation areas of a road, a crossing and a lift, given by whatever module has them (DreamCityAgents, as it
	 *  starts); closed is the engine's null area. None given, a kind marks nothing. */
	DREAMCITYELEMENTS_API void SetAreas(TSubclassOf<UNavAreaBase> Road, TSubclassOf<UNavAreaBase> Crossing, TSubclassOf<UNavAreaBase> Lift);
	DREAMCITYELEMENTS_API TSubclassOf<UNavAreaBase> AreaOf(EDreamCityNavMarkKind Kind);
}
