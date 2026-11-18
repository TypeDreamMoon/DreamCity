// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityKit.generated.h"

/** When a piece is drawn (Grammar.md, Terminals: Shown): always, by day alone -- set out, a cafe's tables -- or by night
 *  alone -- packed away, its chairs stacked. */
UENUM()
enum class EDreamCityShown : uint8
{
	Always,
	Day,
	Night,
};

/**
 * One piece of a pack (a .dck's `pack`): a slot of the kit, or a mesh by its path, and where it stands in the pack -- its
 * slot's pivot At, cm; turned by Rotation; scaled by Scale -- in the pack's axes, which are the scope's it is laid in, as a
 * slot's box is given.
 */
USTRUCT()
struct DREAMCITYGRAMMAR_API FDreamCityKitPackMember
{
	GENERATED_BODY()

	/** The slot it is, or none where Mesh names the mesh itself. */
	UPROPERTY()
	FName Slot;

	UPROPERTY()
	FString Mesh;

	UPROPERTY()
	FVector At = FVector::ZeroVector;

	/** As written, kept so: a hand placed Rotation is read back as it was set. */
	UPROPERTY()
	FRotator Rotation = FRotator::ZeroRotator;

	UPROPERTY()
	FVector Scale = FVector::OneVector;

	/** When it is drawn, whatever the rule laying the pack says: Always takes the rule's. */
	UPROPERTY()
	EDreamCityShown Shown = EDreamCityShown::Always;

	/** Where it stands in the pack, as a piece laid in a scope stands in it. */
	FTransform Transform() const
	{
		return FTransform(Rotation, At, Scale);
	}
};

/**
 * How a slot is drawn in one of the city's seasons (Kits.md, Seasons): another mesh, other materials, another Flat, each
 * where it says one -- never what places the piece, so a city dressed for another season lays every piece where it lay.
 */
USTRUCT()
struct DREAMCITYGRAMMAR_API FDreamCityKitSeason
{
	GENERATED_BODY()

	/** Spring, Summer, Autumn or Winter (DreamCity::Seasons). */
	UPROPERTY()
	FName Season;

	/** The mesh drawn then; empty for the slot's own. */
	UPROPERTY()
	FString Mesh;

	/** The materials drawn then, as FDreamCityKitSlot::Materials, where bMaterials. */
	UPROPERTY()
	TArray<FString> Materials;

	UPROPERTY()
	bool bMaterials = false;

	/** What a surface tiled with it is drawn in then; empty for the slot's own. */
	UPROPERTY()
	FString Flat;
};

/**
 * One piece of a kit, as the grammar sees it: a name and a box.
 *
 * The box is given in the frame of the scope the piece is placed in -- X along the face, Y up the face, Z out of it
 * -- so `Kit.Wall.Size.y` is a wall panel's height whatever axis its mesh was modelled along. Turning a mesh's own
 * axes into these is the kit importer's job, not the grammar's.
 */
USTRUCT()
struct DREAMCITYGRAMMAR_API FDreamCityKitSlot
{
	GENERATED_BODY()

	UPROPERTY()
	FName Name;

	/** The piece's box, cm. A split reads its `Size = auto` from the component along the split axis. */
	UPROPERTY()
	FVector Size = FVector::ZeroVector;

	/** Where the mesh's own origin sits relative to the box's minimum corner, cm, in the same axes. */
	UPROPERTY()
	FVector Pivot = FVector::ZeroVector;

	/** The asset the slot stands for. The grammar only passes it through. */
	UPROPERTY()
	FString Mesh;

	/** Turns the mesh's own axes into the scope's: a bake rotates the mesh by it before placing it. The grammar
	 *  ignores it. */
	UPROPERTY()
	FQuat MeshRotation = FQuat::Identity;

	/** Per material slot of the mesh: a material's path, the name of one of the kit's palettes, or empty to keep the
	 *  mesh's own. */
	UPROPERTY()
	TArray<FString> Materials;

	/** A material's path, one of the kit's palettes, or empty: what a surface tiled with the piece is drawn in instead,
	 *  as one polygon at the piece's depth, unless the city is built for an offline render, which lays the pieces
	 *  themselves. */
	UPROPERTY()
	FString Flat;

	/** The piece may stretch or shrink to take up what a fit leaves over: a symbol sized from the slot -- `Size = auto`,
	 *  or `Size = Kit.<Slot>.Size.x` -- is Scalable unless its rule says `Scalable = false`. */
	UPROPERTY()
	bool bScalable = false;

	/** What the kit says of the piece for tools to read: it tiles a surface, it may be placed mirrored, and its tags. The
	 *  grammar does not read them. */
	UPROPERTY()
	bool bTileable = false;

	UPROPERTY()
	bool bMirrorable = false;

	/** The piece is a decal: flat, drawn over the ground it lies on in a decal material, nothing collides with it and it
	 *  casts no shadow. A grammar lays it on level ground only (DCG5061); whatever settles what the streets place takes it
	 *  last. */
	UPROPERTY()
	bool bDecal = false;

	UPROPERTY()
	TArray<FString> Tags;

	/** How the mesh's texture lies across its top, where it could be read: at (x, y) in the slot's axes from the box's
	 *  minimum corner, cm, the texture coordinate is (TopU . (x, y), TopV . (x, y)) + TopOrigin. A part of the piece
	 *  drawn flat -- a tiling's cut edge, the surface a Flat slot draws -- is textured so, as the piece would be. */
	UPROPERTY()
	bool bTopTexture = false;

	UPROPERTY()
	FVector2D TopU = FVector2D::ZeroVector;

	UPROPERTY()
	FVector2D TopV = FVector2D::ZeroVector;

	UPROPERTY()
	FVector2D TopOrigin = FVector2D::ZeroVector;

	/** How it is drawn in the seasons that say (FDreamCityKitSeason); a city dressed for one draws it so
	 *  (DreamCity::Kit::InSeason), and keeps the kit as it draws it, with none of these left. */
	UPROPERTY()
	TArray<FDreamCityKitSeason> Seasons;

	/** A pack's: the pieces it lays together, each where it stands in it -- its box theirs, its Pivot where the pack's own
	 *  origin sits, and no Mesh of its own. Empty for a slot of one mesh. */
	UPROPERTY()
	TArray<FDreamCityKitPackMember> Members;

	bool IsPack() const
	{
		return !Members.IsEmpty();
	}
};

/** A weighted set of materials a building draws one of, once: every piece of it whose slot names the palette is made of
 *  the same material. */
USTRUCT()
struct DREAMCITYGRAMMAR_API FDreamCityKitPalette
{
	GENERATED_BODY()

	UPROPERTY()
	FName Name;

	/** Materials' paths. */
	UPROPERTY()
	TArray<FString> Materials;

	/** Per material; missing entries weigh 1. */
	UPROPERTY()
	TArray<double> Weights;
};

/** A colour a grammar tints pieces with, by name: mesh(..., Tint = Name). */
USTRUCT()
struct DREAMCITYGRAMMAR_API FDreamCityKitColor
{
	GENERATED_BODY()

	UPROPERTY()
	FName Name;

	/** Linear; a .dck writes it as sRGB, "#RRGGBB". */
	UPROPERTY()
	FLinearColor Color = FLinearColor::White;
};

/** A named group of slots that `mesh(Kit.<Category>)` draws one of, by weight, from the scope's random stream. */
USTRUCT()
struct DREAMCITYGRAMMAR_API FDreamCityKitCategory
{
	GENERATED_BODY()

	UPROPERTY()
	FName Name;

	UPROPERTY()
	TArray<FName> Slots;

	/** Per slot; missing entries weigh 1. */
	UPROPERTY()
	TArray<double> Weights;
};

/**
 * What the grammar needs to know about a kit: slot sizes and pivots, and categories. A kit asset imported from a
 * .dck will produce one of these; tests build them in code. Slots are looked up by name, in declaration order, so a
 * kit with two slots of one name uses the first.
 */
USTRUCT()
struct DREAMCITYGRAMMAR_API FDreamCityKit
{
	GENERATED_BODY()

	UPROPERTY()
	FString Name;

	UPROPERTY()
	TArray<FDreamCityKitSlot> Slots;

	UPROPERTY()
	TArray<FDreamCityKitCategory> Categories;

	UPROPERTY()
	TArray<FDreamCityKitPalette> Palettes;

	UPROPERTY()
	TArray<FDreamCityKitColor> Colors;

	int32 FindSlot(FName SlotName) const;
	int32 FindCategory(FName CategoryName) const;
	int32 FindPalette(FName PaletteName) const;
	int32 FindColor(FName ColorName) const;

	/** Adds a slot and returns it, for kits built in code. */
	FDreamCityKitSlot& AddSlot(FName SlotName, const FVector& Size, const FVector& Pivot = FVector::ZeroVector);
};

namespace DreamCity::Kit
{
	/** The tag a decal's slot carries (FDreamCityKitSlot::bDecal). */
	inline const TCHAR* const DecalTag = TEXT("decal");

	/** The kit as it is drawn in Season: each slot that says how it is drawn then drawn so -- its mesh, its materials, its
	 *  Flat -- and no slot saying any more of seasons. A season a slot does not name, or none, leaves the slot as it is. */
	DREAMCITYGRAMMAR_API void InSeason(FDreamCityKit& Kit, FName Season);
}

/** The seasons a city is dressed for (City.md, Seasons), by the names a city, a grammar and a kit write them with. */
namespace DreamCity::Seasons
{
	inline const FName Spring(TEXT("Spring"));
	inline const FName Summer(TEXT("Summer"));
	inline const FName Autumn(TEXT("Autumn"));
	inline const FName Winter(TEXT("Winter"));

	/** Whether Name is one of them, written as they are. */
	DREAMCITYGRAMMAR_API bool IsSeason(FStringView Name);

	/** The field a grammar reads a season as, season.<Season>: 1 in a city dressed for it, 0 in any other. */
	DREAMCITYGRAMMAR_API FName FieldOf(FName Season);
}
