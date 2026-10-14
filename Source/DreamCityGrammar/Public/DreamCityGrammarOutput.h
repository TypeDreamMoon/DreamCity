// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityDeform.h"
#include "DreamCityGrammarCodes.h"
#include "DreamCityId.h"
#include "DreamCityRoof.h"
#include "DreamCityGrammarOutput.generated.h"

/**
 * One placed kit piece. Its scope is the terminal's own scope (path ".../mesh[n]"), and its instance identity is
 * H(Instance, scope): the key an instance-level hand edit is stored under.
 */
USTRUCT()
struct DREAMCITYGRAMMAR_API FDreamCityGrammarInstance
{
	GENERATED_BODY()

	/** The kit slot placed; none when the rule named an asset path instead. */
	UPROPERTY()
	FName Slot;

	UPROPERTY()
	FString Asset;

	/** Places the piece's own origin; a mirrored piece has a negative X scale. */
	UPROPERTY()
	FTransform Transform;

	UPROPERTY()
	FDreamCityId Scope;

	UPROPERTY()
	FDreamCityId Instance;

	/** The symbol whose rule emitted it: the key of a rule-level hand edit. */
	UPROPERTY()
	FName Rule;

	UPROPERTY()
	FName Material;

	/** Per material slot of its mesh, the material it is made of: the slot's materials with each palette drawn for the
	 *  building, the rule's Material over the first; none keeps the mesh's own. Empty when nothing is changed. */
	UPROPERTY()
	TArray<FName> Materials;

	/** Whether its rule tints it, and with what, linear: what a material reads as the instance's custom data 0 to 2. */
	UPROPERTY()
	bool bTinted = false;

	UPROPERTY()
	FLinearColor Tint = FLinearColor::White;

	/** World space, empty for a whole piece: of a piece laid offline in a cell its tiling's polygon cuts, the part of
	 *  the cell inside the polygon, in the scope's plane. Only what of the piece lies over it is drawn. */
	UPROPERTY()
	TArray<FVector> Clip;

	/** Of a piece laid with Fit = Deform where its scope is bent, what its mesh is bent along: the curve of the bend
	 *  or of the road, the stretches the piece stands on. Empty for every other piece, and for one that stands on a
	 *  straight stretch. Transform stays the chord the piece lies on, for whatever cannot bend a mesh. */
	UPROPERTY()
	FDreamCityDeformCurve Curve;

	/** With a Curve: the piece placed as Transform places it, but in the space the curve measures -- X along it, Y to
	 *  its right, Z up -- so that Curve.Map takes each point of the piece to where the curve puts it. */
	UPROPERTY()
	FTransform Straight;

	/** The scope path; filled only when the expansion was asked to record paths. */
	UPROPERTY()
	FString Path;
};

/** One procedural polygon, from poly(...), or a tiling drawn flat or cut at its polygon's edge. */
USTRUCT()
struct DREAMCITYGRAMMAR_API FDreamCityGrammarPolygon
{
	GENERATED_BODY()

	/** World space, counter-clockwise seen from outside. */
	UPROPERTY()
	TArray<FVector> Points;

	UPROPERTY()
	FVector Normal = FVector::UpVector;

	UPROPERTY()
	FName Material;

	/** With no Material: the mesh whose first material draws it -- the cut edge of a tiling, drawn as its pieces are. */
	UPROPERTY()
	FString Mesh;

	/** World space: its texture coordinate at a point P is (UAxis . (P - UVOrigin), VAxis . (P - UVOrigin)) + UVOffset,
	 *  cm (drawn a metre to a unit) -- along its scope's X and Y, so a pattern runs along a roof's eaves and up its
	 *  slope, or as its kit piece's texture lies across the piece's top. Zero axes leave them to the plane. */
	UPROPERTY()
	FVector UAxis = FVector::ZeroVector;

	UPROPERTY()
	FVector VAxis = FVector::ZeroVector;

	UPROPERTY()
	FVector UVOrigin = FVector::ZeroVector;

	UPROPERTY()
	FVector2D UVOffset = FVector2D::ZeroVector;

	UPROPERTY()
	FDreamCityId Scope;

	UPROPERTY()
	FDreamCityId Instance;

	UPROPERTY()
	FName Rule;

	UPROPERTY()
	FString Path;
};

/** A ridge or hip of a roof, in world space, kept for ridge tiles and finials laid along it later. */
USTRUCT()
struct DREAMCITYGRAMMAR_API FDreamCityGrammarRoofLine
{
	GENERATED_BODY()

	UPROPERTY()
	FVector A = FVector::ZeroVector;

	UPROPERTY()
	FVector B = FVector::ZeroVector;

	UPROPERTY()
	EDreamCityRoofLineKind Kind = EDreamCityRoofLineKind::Ridge;

	/** The scope the roof operator ran in. */
	UPROPERTY()
	FDreamCityId Scope;
};

/** One expanded scope, recorded only on request: the identity sidecar and the tests read these. */
USTRUCT()
struct DREAMCITYGRAMMAR_API FDreamCityGrammarScopeRecord
{
	GENERATED_BODY()

	UPROPERTY()
	FDreamCityId Id;

	UPROPERTY()
	FString Path;

	UPROPERTY()
	FName Symbol;

	/** The record of the scope this one came from; INDEX_NONE for the lot's own. */
	UPROPERTY()
	int32 Parent = INDEX_NONE;
};

/** Everything one lot expands to, in a fixed order: depth first, children in the order their operator makes them. */
USTRUCT()
struct DREAMCITYGRAMMAR_API FDreamCityGrammarOutput
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FDreamCityGrammarInstance> Instances;

	UPROPERTY()
	TArray<FDreamCityGrammarPolygon> Polygons;

	UPROPERTY()
	TArray<FDreamCityGrammarRoofLine> RoofLines;

	UPROPERTY()
	TArray<FDreamCityDiagnostic> Diagnostics;

	UPROPERTY()
	TArray<FDreamCityGrammarScopeRecord> Scopes;

	/** How many scopes ran a rule. */
	UPROPERTY()
	int32 ScopeCount = 0;

	bool HasErrors() const;
};
