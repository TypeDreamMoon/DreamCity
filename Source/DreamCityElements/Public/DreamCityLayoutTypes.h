// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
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
};

/**
 * One authored road: the source of a parent edge. The polyline is in centimetres, world space, heights kept;
 * fusing and splitting happen later and never change it.
 */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityRoad
{
	GENERATED_BODY()

	/** The GUID of the road's source identity (H(Source, guid)), stored on the spline it was drawn with. */
	UPROPERTY()
	FGuid Source;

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

	/** 0 for the ground, positive for elevated levels, negative for underground. A value, never part of an
	 *  identity: roads on different layers never meet, and only the ground layer closes blocks. */
	UPROPERTY()
	int32 Layer = 0;

	UPROPERTY()
	EDreamCityRoadKind Kind = EDreamCityRoadKind::Road;
};

UENUM()
enum class EDreamCityDiagnosticSeverity : uint8
{
	Info = 0,
	Warning,
	Error,
};

/** Something the layout wants a person to know about, with the identities it concerns. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityDiagnostic
{
	GENERATED_BODY()

	UPROPERTY()
	EDreamCityDiagnosticSeverity Severity = EDreamCityDiagnosticSeverity::Info;

	/** "DCT5101" and the like; Docs/Layout.md lists them. */
	UPROPERTY()
	FString Code;

	UPROPERTY()
	FString Message;

	UPROPERTY()
	TArray<FDreamCityId> Ids;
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
