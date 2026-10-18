// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityDiagnostic.h"
#include "DreamCityId.h"
#include "DreamCityLayoutTypes.generated.h"

UENUM()
enum class EDreamCityRoadKind : uint8
{
	/** A street: it carries traffic, has a surface and gives the lots beside it their frontage. */
	Road = 0,

	/** The city's boundary: a parent edge of the blocks it closes, with no surface and no frontage. Blocks
	 *  outside it are not blocks. Always on the ground layer. */
	Boundary,

	/** The shore of a river or a lake, its bank included: closed, it closes blocks as the boundary does, with no
	 *  surface and no street frontage, and what lies inside it is water, not blocks. The lots along it face it as open
	 *  ground. Always on the ground layer. */
	Water,

	/** A face of a town wall: closed, it closes blocks as a shore does, with no surface and no frontage. A wall's
	 *  outer faces are wound counter-clockwise and its inner faces clockwise; what lies between them is wall, not
	 *  blocks, and lots along it are tagged "wall". Always on the ground layer. */
	Wall,
};

/**
 * What a road drawn as a spline says of itself over what its .dct statement and its class give it, each value only
 * where its box is ticked: set on the spline (ADreamCitySplineActor::Road), read where the city reads the spline as a
 * road -- spline("...") or splines("...") in its network -- and nowhere else. Values, never identity: changing one
 * compiles the city again and keeps every block and lot that hangs off the road.
 */
USTRUCT(BlueprintType)
struct DREAMCITYELEMENTS_API FDreamCityRoadOverrides
{
	GENERATED_BODY()

	/** Another class the city declares, for everything a class gives: its widths, lanes, median, corners, crossings,
	 *  rank and profile, and what it passes as at a river or a wall. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Road", meta = (InlineEditConditionToggle))
	bool bClass = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Road", meta = (EditCondition = "bClass"))
	FName Class;

	/** The carriageway, kerb to kerb. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Road", meta = (InlineEditConditionToggle))
	bool bWidth = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Road", meta = (EditCondition = "bWidth", Units = "cm", ClampMin = "0"))
	double Width = 1000;

	/** The sidewalk on each side; the lots start beyond it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Road", meta = (InlineEditConditionToggle))
	bool bSidewalk = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Road", meta = (EditCondition = "bSidewalk", Units = "cm", ClampMin = "0"))
	double Sidewalk = 200;

	/** The lanes painted towards the road's end, and towards its start. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Road")
	bool bLanes = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Road", meta = (EditCondition = "bLanes", ClampMin = "0", ClampMax = "16"))
	int32 ForwardLanes = 1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Road", meta = (EditCondition = "bLanes", ClampMin = "0", ClampMax = "16"))
	int32 BackwardLanes = 1;

	/** The raised strip between the two ways; 0 for a painted line. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Road", meta = (InlineEditConditionToggle))
	bool bMedian = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Road", meta = (EditCondition = "bMedian", Units = "cm", ClampMin = "0"))
	double Median = 0;

	/** The layer it runs on: 0 the ground, above it a raised road, below it a sunken one. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Road", meta = (InlineEditConditionToggle))
	bool bLevel = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Road", meta = (EditCondition = "bLevel"))
	int32 Level = 0;

	bool IsEmpty() const
	{
		return !bClass && !bWidth && !bSidewalk && !bLanes && !bMedian && !bLevel;
	}
};

/**
 * One authored road: the source of a parent edge. The polyline is in centimetres, world space, heights kept;
 * fusing and splitting happen later and never change it.
 */
/** Why a road a fill laid stops short at one of its ends. */
UENUM()
enum class EDreamCityRoadCut : uint8
{
	/** It is not cut there. */
	None,

	/** Short of a landmark's ground: the dead end it leaves reaches the landmark, and stays. */
	Kept,

	/** Short of what it may not cross and nobody goes to -- a road too low over it to pass under: the dead end it leaves goes,
	 *  back to where it meets the rest. */
	Trimmed,
};

USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityRoad
{
	GENERATED_BODY()

	/** The GUID of the road's source identity (H(Source, guid)), stored on the spline it was drawn with. */
	UPROPERTY()
	FGuid Source;

	/** A road a fill laid has no source: it carries the parent edge identity the fill gave it, and its recipe when
	 *  recipes are recorded. An authored road leaves this invalid and its parent edge is H(Edge, source). */
	UPROPERTY()
	FDreamCityId ParentEdge;

	UPROPERTY()
	FString ParentRecipe;

	UPROPERTY()
	TArray<FVector> Points;

	UPROPERTY()
	bool bClosed = false;

	UPROPERTY()
	FName Class;

	/** Full width of the carriageway, cm. */
	UPROPERTY()
	double Width = 0;

	/** Width of the sidewalk on each side, cm. Lots start beyond it. */
	UPROPERTY()
	double Sidewalk = 0;

	/** The widths above given by hand (FDreamCityRoadOverrides), kept over the class's when the city is laid out. */
	UPROPERTY()
	bool bOwnWidth = false;

	UPROPERTY()
	bool bOwnSidewalk = false;

	/** Lanes each way and the median given by hand; negative takes the class's. */
	UPROPERTY()
	int32 ForwardLanes = -1;

	UPROPERTY()
	int32 BackwardLanes = -1;

	UPROPERTY()
	double Median = -1;

	/** 0 for the ground, positive for elevated levels, negative for underground. A value, never part of an
	 *  identity: roads on different layers never meet, except that a road of another layer joins the ground at an end
	 *  that has come down to a ground road (DreamCity::BuildRoadNetwork); and only the ground layer closes blocks. */
	UPROPERTY()
	int32 Layer = 0;

	UPROPERTY()
	EDreamCityRoadKind Kind = EDreamCityRoadKind::Road;

	/** A road a fill laid, cut short at its start or its end of something it may not cross: it meets nothing there. A piece
	 *  that so meets nothing at all goes, and so does the dead end a Trimmed cut leaves (DreamCity::RefineNetwork). */
	UPROPERTY()
	EDreamCityRoadCut CutStart = EDreamCityRoadCut::None;

	UPROPERTY()
	EDreamCityRoadCut CutEnd = EDreamCityRoadCut::None;
};

/** One line of the identity sidecar: how an identity was made. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityIdentityRecord
{
	GENERATED_BODY()

	UPROPERTY()
	FDreamCityId Id;

	/** The recipe as FDreamCityIdBuilder records it; empty unless recipes were asked for. */
	UPROPERTY()
	FString Recipe;

	/** The identity fell back on a quantised position to break a tie, and may change when geometry moves. */
	UPROPERTY()
	bool bPositionAnchored = false;

	/** What the entity belongs to, for navigation: a parent edge's source, a sub-edge's parent edge, a lot's
	 *  block. Invalid for nodes, blocks and shared walls, which belong to no single thing. */
	UPROPERTY()
	FDreamCityId Parent;
};

/** A closed ring of points, cm, world X and Y. Not repeated at the end. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityRing
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FVector2D> Points;
};

/** A polygon with holes: the outer ring wound counter-clockwise (positive signed area with X right and Y up),
 *  holes clockwise. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityArea
{
	GENERATED_BODY()

	UPROPERTY()
	FDreamCityRing Outer;

	UPROPERTY()
	TArray<FDreamCityRing> Holes;
};
