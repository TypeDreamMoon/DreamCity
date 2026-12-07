// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"
#include "DreamCityKit.h"
#include "GameFramework/Actor.h"
#include "DreamCityCellActor.generated.h"

class UDreamCityLotCollisionComponent;
class UInstancedStaticMeshComponent;
class UStaticMeshComponent;

#if WITH_EDITOR
namespace DreamCity
{
	/** The actor descriptor property a cell or lot actor names its city's path in, so a partitioned world finds one
	 *  city's actors without loading every other city's. Descriptors saved before it existed lack it. */
	DREAMCITYELEMENTS_API FName CityActorDescProperty();

	/** The actor descriptor property a cell actor tells what its city's navigation is built from in
	 *  (ADreamCityCellActor::NavigationFrom), sixteen hexadecimal digits; a cell that has not kept it lacks it. */
	DREAMCITYELEMENTS_API FName NavigationActorDescProperty();
}
#endif

/** The identities of one instanced mesh's pieces, in the order of its instances. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityCellPieces
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> Component;

	/** The mesh as the city names it; empty for slots drawn as boxes. */
	UPROPERTY()
	FString Mesh;

	/** Per material slot of the mesh, the material its pieces are made of; empty keeps the mesh's own. */
	UPROPERTY()
	TArray<FString> Materials;

	UPROPERTY()
	TArray<FDreamCityId> Instances;

	/** The lot each piece was grown on. */
	UPROPERTY()
	TArray<FDreamCityId> Lots;

	/** Where each piece was baked, so a hand edit can be told from the bake. */
	UPROPERTY()
	TArray<FTransform> Baked;

	/** Each piece's tint, linear, once one of them is tinted; empty when none is. */
	UPROPERTY()
	TArray<FVector3f> Tints;

	/** Each piece's grime and how high it stands over its ground, once one of them has grime; empty when none has. */
	UPROPERTY()
	TArray<FVector2f> Grimes;

	/** Each piece's window light, once one of them is a window; empty when none is. */
	UPROPERTY()
	TArray<FVector3f> Lights;

	/** Its pieces are decals: nothing collides with them, and they cast no shadow. */
	UPROPERTY()
	bool bDecal = false;

	/** When its pieces are drawn: by day alone, by night alone, or always (FDreamCityInstanceGroup::Shown). */
	UPROPERTY()
	EDreamCityShown Shown = EDreamCityShown::Always;

	/** The rounds its pieces are drawn in (FDreamCityInstanceGroup::Rounds). */
	UPROPERTY()
	uint8 Rounds = 0;

	/** Its pieces are ones that move -- that react, are carried or are doors -- drawn apart from the rest, movable and no part of
	 *  the navigation (DreamCity::Drawn::ApplyMoving). A cell baked before they were drawn apart has none. */
	UPROPERTY()
	bool bMoves = false;

	/** How its pieces collide, as they were drawn (DreamCity::Collision::FinalModeOf): with bodies of their own, merged into
	 *  their lots' (ADreamCityCellActor::LotCollision) or not at all, its instanced mesh colliding with nothing but for its own.
	 *  Unsaid in a cell baked before lots' pieces were merged: bodies of their own. */
	UPROPERTY()
	EDreamCityCollision Collision = EDreamCityCollision::Unsaid;

	/** How near its pieces are drawn (FDreamCityInstanceGroup::CullDistance), as they were: 0 for any distance. */
	UPROPERTY()
	float CullDistance = 0.0f;
};

/** One piece of a cell that is used (UDreamCityData::Interaction): its identity, and where the cell draws it -- an instanced
 *  mesh among its Pieces, or among its StreetPieces where bStreet, and which of that mesh's instances. Its item is found by its
 *  identity, in the cell of the city's items it stands in. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityCellItem
{
	GENERATED_BODY()

	UPROPERTY()
	FDreamCityId Piece;

	UPROPERTY()
	bool bStreet = false;

	UPROPERTY()
	int32 Group = INDEX_NONE;

	UPROPERTY()
	int32 Instance = INDEX_NONE;

	bool operator==(const FDreamCityCellItem& Other) const
	{
		return Piece == Other.Piece && bStreet == Other.bStreet && Group == Other.Group && Instance == Other.Instance;
	}
};

namespace DreamCity::Interaction
{
	/** The pieces of a cell's -- Pieces, then StreetPieces, each in the order it keeps them -- that are items of ItemOf
	 *  (DreamCity::Interaction::ItemsByPiece), each with where the cell draws it. */
	DREAMCITYELEMENTS_API TArray<FDreamCityCellItem> CellItems(const TMap<FDreamCityId, int32>& ItemOf, TConstArrayView<FDreamCityCellPieces> Pieces,
		TConstArrayView<FDreamCityCellPieces> StreetPieces);
}

/**
 * One cell of a baked city: its streets, ground and the grammars' polygons as a static mesh of their own, its kit
 * pieces as an instanced mesh per mesh, the lots' and what the street profiles placed apart. Everything is saved with
 * the level, so a partitioned world streams the city
 * cell by cell and HLODs are built from it like any other actor's. A bake updates the cell actors it made before, in
 * place, by city and cell.
 */
UCLASS(NotPlaceable, ClassGroup = DreamCity)
class DREAMCITYELEMENTS_API ADreamCityCellActor : public AActor
{
	GENERATED_BODY()

public:
	ADreamCityCellActor();

#if WITH_EDITOR
	virtual void GetActorDescProperties(FPropertyPairsMap& PropertyPairsMap) const override;
#endif

	/** Its pieces drawn by day or by night alone switched with its world's night while it is in one; loaded, streamed in or
	 *  baked, as it is now. And told to what changes how pieces look (DreamCity::Drawn), drawn and gone. */
	virtual void PostRegisterAllComponents() override;
	virtual void PostUnregisterAllComponents() override;

	/** The city this cell belongs to: the name of its asset's package. */
	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	FString City;

	/** Its city's asset, as City names it, when it is loaded -- as it is with every map its city's actor is in, which is
	 *  always loaded; null when it is not. */
	class UDreamCityData* GetLoadedCity() const;

	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	FIntPoint Cell = FIntPoint::ZeroValue;

	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	TObjectPtr<UStaticMeshComponent> Surfaces;

	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	TArray<FDreamCityCellPieces> Pieces;

	/** What the street profiles placed in the cell, as Pieces are kept; each piece's lot is its road's sub-edge. No hand
	 *  edit is looked for in them: a bake sets them again as the profiles place them. */
	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	TArray<FDreamCityCellPieces> StreetPieces;

	/** Its pieces that are used -- sat on, knocked over, opened -- and where it draws each (DreamCity::Interaction::CellItems):
	 *  what finds a piece's instance from its item without a look through every instance of the cell. None in a cell baked
	 *  before data version 48. */
	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	TArray<FDreamCityCellItem> Items;

	/** The bodies of its lots' pieces that are merged (Runtime.md, A lot's collision): a component a body, of no more shapes than
	 *  a hit tells apart. None in a cell baked before they were merged, whose pieces have bodies of their own. */
	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	TArray<TObjectPtr<UDreamCityLotCollisionComponent>> LotCollision;

	/** What it marks on its city's navigation mesh (Navigation.md, What each part is): a component of each kind of mark it
	 *  holds, an element of the mesh each. None in a cell baked before its marks were made (DCF1004). */
	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	TArray<TObjectPtr<class UDreamCityCellNavComponent>> Navigation;

#if WITH_EDITORONLY_DATA
	/** A fingerprint of what its surfaces' mesh was last baked from, and where: a bake that would write the same mesh
	 *  leaves it be. */
	UPROPERTY()
	uint64 BakedSurfaces = 0;

	/** Where its merged pieces stood as its lots' collision was made of them (MergedFingerprint): a piece of them moved by
	 *  hand since is not where its collision is, until the edit is adopted and the city baked again (DCF1002). */
	UPROPERTY()
	uint64 MergedFrom = 0;

	/** What of it its city's navigation is built from (NavigationFingerprint), as a bake last wrote it: told in its descriptor
	 *  (DreamCity::NavigationActorDescProperty), so that a build of the navigation finds the cells changed since without
	 *  loading them (Navigation.md, Building it). 0 in a cell not written since it was kept. */
	UPROPERTY()
	uint64 NavigationFrom = 0;
#endif

#if WITH_EDITOR
	/** Where its merged pieces stand now, their instanced meshes' instances, as one number. */
	uint64 MergedFingerprint() const;

	/** What of it its city's navigation is built from, as one number: its surfaces as baked; each instanced mesh of its pieces
	 *  that is part of the navigation -- neither decals, nor what moves, nor what collides with nothing -- its mesh, how it
	 *  collides and where each instance stands; and its marks on the navigation mesh. */
	uint64 NavigationFingerprint() const;
#endif
};

/**
 * A lot the city let go of (FDreamCityLotOverride::bDetached): its building as the city last grew it, a static mesh of
 * its polygons and an instanced mesh per mesh, made once and never touched by the city again, for hands to change.
 */
UCLASS(NotPlaceable, ClassGroup = DreamCity)
class DREAMCITYELEMENTS_API ADreamCityLotActor : public AActor
{
	GENERATED_BODY()

public:
	ADreamCityLotActor();

#if WITH_EDITOR
	virtual void GetActorDescProperties(FPropertyPairsMap& PropertyPairsMap) const override;
#endif

	/** The city it came from: its asset's path. */
	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	FString City;

	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	FDreamCityId Lot;

	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	TObjectPtr<UStaticMeshComponent> Surfaces;

	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	TArray<FDreamCityCellPieces> Pieces;
};
