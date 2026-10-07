// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityBlocks.h"
#include "DreamCityLot.h"
#include "DreamCityRoadNetwork.h"
#include "DreamCityData.generated.h"

struct FDreamCityLayout;

// A compiled city, as an asset: its layout -- network, blocks, lots, each with its identity -- and what a bake made of
// it: the streets and the grammars' polygons as triangles, the kit pieces as instances grouped by mesh. Plain arrays,
// no PCG data, so it serializes as long as the structs do. ADreamCityActor draws it.

UENUM()
enum class EDreamCitySurfaceKind : uint8
{
	/** A block's land under its lots and open ground. */
	Ground,
	/** Kerb to kerb: roads and junction faces. */
	Carriageway,
	Sidewalk,
	Crossing,
	Median,
	/** Lane, centre and stop lines. */
	Marking,
	/** A grammar's poly(...), of the material it names. */
	Building,
};

/** Triangles of one kind and material, world space, cm; texture coordinates in cm. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCitySurfaceMesh
{
	GENERATED_BODY()

	UPROPERTY()
	EDreamCitySurfaceKind Kind = EDreamCitySurfaceKind::Ground;

	/** Building surfaces: the material the grammar named. */
	UPROPERTY()
	FString Material;

	UPROPERTY()
	TArray<FVector3f> Positions;

	UPROPERTY()
	TArray<FVector2f> UVs;

	/** Three per triangle, wound so (b - a) x (c - a) faces out: up for the ground and the streets. */
	UPROPERTY()
	TArray<int32> Indices;

	/** Adds a flat polygon facing Normal, triangulated; its texture coordinates run along its plane, cm. */
	void AddPolygon(TConstArrayView<FVector> Points, const FVector& Normal);
};

/** Every instance of one mesh. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityInstanceGroup
{
	GENERATED_BODY()

	/** The mesh; empty for kit slots without one, whose instances are the engine's unit cube made the slot's box. */
	UPROPERTY()
	FString Mesh;

	UPROPERTY()
	TArray<FTransform> Transforms;

	/** Each instance's identity, H(Instance, scope): what an instance-level hand edit is kept under. */
	UPROPERTY()
	TArray<FDreamCityId> Instances;
};

UCLASS(BlueprintType)
class DREAMCITYELEMENTS_API UDreamCityData : public UObject
{
	GENERATED_BODY()

public:
	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	FString City;

	UPROPERTY()
	FDreamCityNetwork Network;

	UPROPERTY()
	TArray<FDreamCityBlock> Blocks;

	UPROPERTY()
	TArray<FDreamCityLot> Lots;

	UPROPERTY()
	TArray<FDreamCitySurfaceMesh> Surfaces;

	UPROPERTY()
	TArray<FDreamCityInstanceGroup> Instances;

	/** Every source file read, with the fingerprint of its text when it was compiled. */
	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	TMap<FString, FString> Sources;

	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	int32 Errors = 0;

	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	int32 Warnings = 0;

	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	FBox Bounds = FBox(ForceInit);

	/** Bumped by every bake, so an actor knows to draw again. */
	UPROPERTY()
	int32 Revision = 0;

	int32 InstanceCount() const;
};

namespace DreamCity
{
	/**
	 * The layout's ground and streets as triangles: each block's land a little below the streets; carriageways,
	 * sidewalks, crossings, medians and junction faces from the shaped streets, each road's strips keeping their
	 * texture coordinates; paint as thin strips a little above.
	 */
	DREAMCITYELEMENTS_API void BakeStreets(const FDreamCityLayout& Layout, TArray<FDreamCitySurfaceMesh>& OutSurfaces);
}
