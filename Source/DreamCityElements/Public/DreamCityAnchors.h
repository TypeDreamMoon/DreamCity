// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"
#include "UObject/SoftObjectPath.h"
#include "DreamCityAnchors.generated.h"

class UDreamCityData;
struct FDreamCityLot;

/** What a named anchor is bound to (City.md, Anchors). */
UENUM()
enum class EDreamCityAnchorKind : uint8
{
	/** The lot a point given falls in, or the lot fronting the street the point is on: At = (x, y). */
	Lot,
	/** A landmark's lot: Landmark = <name>. */
	Landmark,
	/** The lot another anchor is bound to: Lot = <anchor>. */
	Shared,
	/** The lot fronting a street where a point given comes nearest it: Street = <name>; Near = (x, y). */
	Street,
	/** The gatehouse lot of a gate in a wall: Gate = <wall>; Near = (x, y), the one nearest it -- else the wall's first. */
	Gate,
};

/**
 * A place named in a .dct for a game to find (anchor <Id> { ... }; City.md, Anchors): bound to a lot by its identity, where in
 * the lot's own frame, and where in the world as the bake put it. The lot's frame (DreamCity::Anchors::LotFrame) has its origin
 * at the middle of the lot's first edge -- its front, where it fronts a street -- X along that edge, Y into the lot, Z up from
 * its ground: a lot cut again a little differently keeps its anchors against its front.
 */
USTRUCT(BlueprintType)
struct DREAMCITYELEMENTS_API FDreamCityAnchor
{
	GENERATED_BODY()

	/** Its name in the .dct, as a game asks for it. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FName Id;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	EDreamCityAnchorKind Kind = EDreamCityAnchorKind::Lot;

	/** The lot it is bound to. */
	UPROPERTY()
	FDreamCityId Lot;

	/** Where it is in the lot's frame, and which way it faces there. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FTransform InLot;

	/** Where it is in the world, and which way it faces, as the bake put it: the lot's frame then, times InLot -- facing its
	 *  FacingTarget where it has one. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FTransform World;

	/** The anchor it faces, where Facing = toward(<anchor>): its yaw turned to face where that one stands, each bake. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FName FacingTarget;

	/** What a game finds it by besides its name (Tags = ...). */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	TArray<FName> Tags;

	/** How far it may stand from where the bake before put it, cm: farther, the compile says so as an error (DCT6102). */
	UPROPERTY()
	double Tolerance = 200.0;

	/** What its statement in the .dct says, as one number: another, it was written anew, and stands where it says now without
	 *  being held to where it stood. */
	UPROPERTY()
	uint64 Definition = 0;
};

/**
 * A piece the bake drew on an anchor's lot with a tag -- its slot's or its grammar's -- for a game's story to find by the anchor
 * and the tag (City.md, Story pieces; DreamCity::Story::FindPieces): a kiosk to keep, a window to write on, a gate to open.
 */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityStoryPiece
{
	GENERATED_BODY()

	/** The anchor's lot. */
	UPROPERTY()
	FDreamCityId Lot;

	/** The piece's identity, as the interaction knows it. */
	UPROPERTY()
	FDreamCityId Piece;

	/** Its slot's tags and its grammar's, lower case. */
	UPROPERTY()
	TArray<FName> Tags;

	/** Where it stands in the world. */
	UPROPERTY()
	FVector Location = FVector::ZeroVector;
};

/**
 * A lot a .dct reserves for a level made by hand (reserve <Id> { ... }; City.md, Reserves): the lot an anchor is bound to,
 * nothing grown on it, and the level instance standing on it where the bake puts it.
 */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityReserve
{
	GENERATED_BODY()

	/** Its name in the .dct: what its level instance in the city's map is found by. */
	UPROPERTY()
	FName Id;

	/** The lot, its anchor's. */
	UPROPERTY()
	FDreamCityId Lot;

	/** The level made by hand, and where its level instance stands in the world: the lot's frame, times its Offset and
	 *  Facing. */
	UPROPERTY()
	FSoftObjectPath Level;

	UPROPERTY()
	FTransform Transform;

	/** How tall what stands there is, cm, as the lots beside it and the far view take it. */
	UPROPERTY()
	double Height = 0.0;
};

namespace DreamCity::Anchors
{
	/** The anchor named Id in a city's asset, or null. */
	DREAMCITYELEMENTS_API const FDreamCityAnchor* Find(const UDreamCityData& Data, FName Id);

	/** The anchor named Id among some, or null. */
	DREAMCITYELEMENTS_API const FDreamCityAnchor* Find(TConstArrayView<FDreamCityAnchor> Anchors, FName Id);

	/** A lot's own frame: origin at the middle of its first edge on its ground, X along that edge, Y into the lot, Z up. */
	DREAMCITYELEMENTS_API FTransform LotFrame(const FDreamCityLot& Lot);
}
