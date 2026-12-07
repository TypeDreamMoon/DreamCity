// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityKit.generated.h"

/** When a piece is drawn (Grammar.md, Terminals: Shown): always, by day alone -- set out, a cafe's tables -- or by night
 *  alone -- packed away, its chairs stacked; or while the shop of its lot is shut -- a shutter, rolled up as it opens -- or
 *  while it is open, by a material that keeps its shop's hours (Life.md, Shutters). */
UENUM()
enum class EDreamCityShown : uint8
{
	Always,
	Day,
	Night,
	Closed,
	Open,
};

namespace DreamCity
{
	/** What a group of pieces shown so is told apart by: none for Always. */
	inline const TCHAR* ShownKey(const EDreamCityShown Shown)
	{
		switch (Shown)
		{
		case EDreamCityShown::Day:
			return TEXT("|day");
		case EDreamCityShown::Night:
			return TEXT("|night");
		case EDreamCityShown::Closed:
			return TEXT("|closed");
		case EDreamCityShown::Open:
			return TEXT("|open");
		default:
			return TEXT("");
		}
	}

	/** Whether a piece shown so is drawn by the hour of the day -- by day or by night alone -- not by its shop's hours. */
	inline bool IsShownByDay(const EDreamCityShown Shown)
	{
		return Shown == EDreamCityShown::Day || Shown == EDreamCityShown::Night;
	}
}

/** A round of a game played over one city baked once (Runtime.md, Rounds): the first three and the last. */
UENUM(BlueprintType)
enum class EDreamCityRound : uint8
{
	R1,
	R2,
	R3,
	Final,
};

namespace DreamCity::Rounds
{
	/** A piece's rounds (Grammar.md, Terminals: Rounds), a bit for each round it is shown in: none, every round. */
	constexpr uint8 Every = 0;
	constexpr uint8 All = 0xF;

	inline uint8 Bit(const EDreamCityRound Round)
	{
		return static_cast<uint8>(1u << static_cast<uint8>(Round));
	}

	/** Shown in no round at all: a piece of a lot whose variant takes every round it had. */
	constexpr uint8 Never = 0x10;

	/** The same rounds, every round as none. */
	inline uint8 Normal(const uint8 Rounds)
	{
		return (Rounds & All) == All ? Every : Rounds;
	}

	inline bool ShownIn(const uint8 Rounds, const EDreamCityRound Round)
	{
		return Normal(Rounds) == Every || (Rounds & Bit(Round)) != 0;
	}

	/** What a group of pieces shown in these rounds alone is told apart by: none for every round. */
	inline FString Key(const uint8 Rounds)
	{
		const uint8 Said = Normal(Rounds);
		return Said == Every ? FString() : FString::Printf(TEXT("|rounds%d"), Said);
	}

	/** Of a piece shown in Rounds on a lot whose variant (City.md, Variants) is shown in Variant: shown in its rounds the
	 *  variant leaves the lot, if it is the lot's own, or in its rounds of the variant's, if it is the variant's. */
	inline uint8 Within(const uint8 Rounds, const uint8 Variant, const bool bOfVariant)
	{
		const uint8 Own = Normal(Rounds) == Every ? All : static_cast<uint8>(Rounds & All);
		const uint8 Of = bOfVariant ? static_cast<uint8>(Variant & All) : static_cast<uint8>(~Variant & All);
		const uint8 Left = static_cast<uint8>(Own & Of);
		return Left == 0 ? Never : Normal(Left);
	}
}

/** How a piece collides (Kits.md, Collision): as its slot says, or, where it says nothing, as where it stands says
 *  (DreamCity::Collision::ModeOf). */
UENUM()
enum class EDreamCityCollision : uint8
{
	/** Nothing said. */
	Unsaid,
	/** A body of its own, as every piece once had: what is hidden or changed alone, what must collide as its mesh does. */
	Own,
	/** Its mesh's simple shapes merged into its lot's body with the rest of the lot's pieces that are merged. */
	Merged,
	/** Nothing collides with it: what nobody stands on or bumps into. */
	None,
	/** Merged as Merged is, but its shapes never made one with another piece's nor left out within one: what is hidden or
	 *  changed alone -- a shop's front a room opens -- has its collision go with it, in its lot's body still. */
	Apart,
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

/** Who may use a point (Kits.md, Interaction): anyone, the players alone, or the city's people and a game's alone. */
UENUM()
enum class EDreamCityPointUsers : uint8
{
	All,
	Players,
	People,
};

/** What a piece does when something hits it or kicks it (react { Knock = ...; Kick = ...; }): Unsaid where its block says
 *  nothing of it -- it then does nothing -- else stays put, tips over, flies, slides, bends or breaks. */
UENUM()
enum class EDreamCityPieceReaction : uint8
{
	Unsaid,
	Fixed,
	Tip,
	Fly,
	Slide,
	Bend,
	Break,
};

/** When a piece moved, knocked over or broken is put back as it was: as its kind is by default; never; at the next round
 *  (a load, or the city's round begun again); or once nobody has seen it for a while (Restore = Unseen(10min)). */
UENUM()
enum class EDreamCityRestore : uint8
{
	Default,
	Never,
	Round,
	Unseen,
};

/** How a door opens: swung on its hinge, slid along its face, or a curtain gone through (a noren), which does not move. */
UENUM()
enum class EDreamCityDoorOpening : uint8
{
	Swing,
	Slide,
	Pass,
};

/** Which way a swinging door opens: out of its face, into it, or either way, away from whoever opens it. */
UENUM()
enum class EDreamCityDoorSwing : uint8
{
	Both,
	Out,
	In,
};

/**
 * Where someone uses a piece (a .dck's point <Kind> { ... }; Kits.md, Interaction): sits on it, leans on it, lies on it, uses
 * it, stands by it, or does what a game's word says. In the slot's axes -- X along its face, Y up it, Z out of it -- from the
 * box's minimum corner, as Pivot is; it goes wherever the piece goes, stretched, mirrored or bent onto a road with it.
 */
USTRUCT()
struct DREAMCITYGRAMMAR_API FDreamCityKitPoint
{
	GENERATED_BODY()

	/** Seat, Lean, Lie, Use, Stand, or a word of a game's own. */
	UPROPERTY()
	FName Kind;

	/** The point of reference: where someone sitting sits, on the seat; the back of someone leaning, where it touches; the
	 *  middle of someone lying; the feet of someone using it or standing by it. */
	UPROPERTY()
	FVector At = FVector::ZeroVector;

	/** The way they face, a unit vector; for someone lying, the way their head is. */
	UPROPERTY()
	FVector Facing = FVector(1.0, 0.0, 0.0);

	/** The sides they may come to it from and leave it by, unit vectors; empty for its kind's own -- the way it faces for a
	 *  seat, a lean, a use and a stand, its sides for a lie. */
	UPROPERTY()
	TArray<FVector> Enter;

	/** How much room it takes across, cm; 0 for its kind's own (DreamCity::Interaction::WidthOf). */
	UPROPERTY()
	double Width = 0.0;

	/** How long someone lying there lies, cm; 0 for DreamCity::Interaction::LieLength. */
	UPROPERTY()
	double Length = 0.0;

	/** Where a hand touches it in using it, in the same axes, where bTouch: for a game's hands to reach for. */
	UPROPERTY()
	bool bTouch = false;

	UPROPERTY()
	FVector Touch = FVector::ZeroVector;

	/** Words a game or the city's people choose it by: cafe, shade, view, sheltered. */
	UPROPERTY()
	TArray<FString> Tags;

	UPROPERTY()
	EDreamCityPointUsers Users = EDreamCityPointUsers::All;

	/** The other points of the piece someone here takes too, by their kinds -- a bench lain on takes its seats. */
	UPROPERTY()
	TArray<FName> Blocks;

	/** What using it tells a game besides the city's own event, a gameplay tag's name; empty for nothing more. */
	UPROPERTY()
	FString Event;

	/** A word a game chooses an animation by: Press, Insert, Drop, Pull; none for its kind's own. */
	UPROPERTY()
	FName Anim;

	/** Laid again every Every along Along, one of the slot's axes, as many as fit along the piece as it stands -- stretched,
	 *  as many more -- half a step in from each end; 0 for one, where At says. */
	UPROPERTY()
	double Every = 0.0;

	UPROPERTY()
	FVector Along = FVector::ZeroVector;
};

/** What a piece does when it is hit or kicked (react { ... }), and when it is put back. */
USTRUCT()
struct DREAMCITYGRAMMAR_API FDreamCityKitReact
{
	GENERATED_BODY()

	/** Whether the slot says a react block at all. */
	UPROPERTY()
	bool bSaid = false;

	/** Hit by a vehicle, or anything fast. */
	UPROPERTY()
	EDreamCityPieceReaction Knock = EDreamCityPieceReaction::Unsaid;

	/** Kicked, or pushed, by someone on foot. */
	UPROPERTY()
	EDreamCityPieceReaction Kick = EDreamCityPieceReaction::Unsaid;

	/** Kilograms; 0 for what its physics says. */
	UPROPERTY()
	double Mass = 0.0;

	/** Slower than this, cm/s, what comes at it moves it not; 0 for any. */
	UPROPERTY()
	double Speed = 0.0;

	/** The mesh a piece that bends is drawn with once bent. */
	UPROPERTY()
	FString Bent;

	/** What a piece that breaks breaks into, given as a geometry collection's path: for what breaks a geometry collection --
	 *  none of DreamCity's own -- to break it so. */
	UPROPERTY()
	FString Pieces;

	/** The mesh a piece that breaks is drawn with once broken, where it stood -- what is left of it; none where nothing is. */
	UPROPERTY()
	FString Broken;

	/** The pieces a piece that breaks breaks into, given as static meshes, flung from where it stood: six at most. */
	UPROPERTY()
	TArray<FString> Fragments;

	UPROPERTY()
	EDreamCityRestore Restore = EDreamCityRestore::Default;

	/** Restore = Unseen(...): how long nobody must have seen it, seconds. */
	UPROPERTY()
	double RestoreAfter = 0.0;
};

/** What a piece that can be picked up says of it (carry { ... }). */
USTRUCT()
struct DREAMCITYGRAMMAR_API FDreamCityKitCarry
{
	GENERATED_BODY()

	UPROPERTY()
	bool bSaid = false;

	/** In one hand or both. */
	UPROPERTY()
	int32 Hands = 1;

	/** Where it is held, in the slot's axes from the box's minimum corner, where bGrip; its middle otherwise. */
	UPROPERTY()
	bool bGrip = false;

	UPROPERTY()
	FVector Grip = FVector::ZeroVector;

	/** Kilograms; 0 for its react block's, or its physics'. */
	UPROPERTY()
	double Mass = 0.0;

	/** Whether it may be thrown. */
	UPROPERTY()
	bool bThrow = true;
};

/** What a door says of how it opens (door { ... }). Its two ways through are points of its own, one each side. */
USTRUCT()
struct DREAMCITYGRAMMAR_API FDreamCityKitDoor
{
	GENERATED_BODY()

	UPROPERTY()
	bool bSaid = false;

	UPROPERTY()
	EDreamCityDoorOpening Kind = EDreamCityDoorOpening::Swing;

	/** Its hinge at the start of the slot's X (false) or at its end; a door that slides slides towards its start. */
	UPROPERTY()
	bool bHingeAtEnd = false;

	UPROPERTY()
	EDreamCityDoorSwing Swing = EDreamCityDoorSwing::Both;

	/** How far it swings open, degrees. */
	UPROPERTY()
	double Angle = 95.0;

	/** How long it takes to open or close, seconds. */
	UPROPERTY()
	double Time = 0.8;

	/** How long it stands open before it closes of itself, seconds; 0 for never. */
	UPROPERTY()
	double Close = 6.0;
};

/** Everything a slot says of how it is used: its points, what it does when hit, whether it is picked up, how it opens. */
USTRUCT()
struct DREAMCITYGRAMMAR_API FDreamCityKitInteraction
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FDreamCityKitPoint> Points;

	UPROPERTY()
	FDreamCityKitReact React;

	UPROPERTY()
	FDreamCityKitCarry Carry;

	UPROPERTY()
	FDreamCityKitDoor Door;

	bool IsEmpty() const
	{
		return Points.IsEmpty() && !React.bSaid && !Carry.bSaid && !Door.bSaid;
	}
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

	/** The ground the piece takes as the city's dressing is settled, cm along X and Y, centred on the mesh's origin -- a
	 *  tree's trunk, not its crown -- where a terminal placing it gives none (Kits.md, Slots); (0, 0) takes none, and
	 *  under nothing, as it is unless the kit says, its box's base. The grammar does not read it. */
	UPROPERTY()
	FVector2D Footprint = FVector2D(-1.0, -1.0);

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

	/** How the piece collides, where its slot says (Kits.md, Collision); Unsaid, as where it stands says. The grammar does not
	 *  read it. */
	UPROPERTY()
	EDreamCityCollision Collision = EDreamCityCollision::Unsaid;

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

	/** A window's glass (a slot whose Tags say "window"): the box of what of its mesh is glass -- its sections whose material
	 *  slot or material is called so, or is translucent -- in the slot's axes from the box's minimum corner, cm, as the top's
	 *  texture is; what a shop's room leaves open behind it (City.md, Rooms). Unset where no window is it or its mesh shows no
	 *  glass, and the whole piece is taken for its glass. */
	UPROPERTY()
	bool bGlass = false;

	UPROPERTY()
	FVector GlassMin = FVector::ZeroVector;

	UPROPERTY()
	FVector GlassMax = FVector::ZeroVector;

	/** How it is drawn in the seasons that say (FDreamCityKitSeason); a city dressed for one draws it so
	 *  (DreamCity::Kit::InSeason), and keeps the kit as it draws it, with none of these left. */
	UPROPERTY()
	TArray<FDreamCityKitSeason> Seasons;

	/** A pack's: the pieces it lays together, each where it stands in it -- its box theirs, its Pivot where the pack's own
	 *  origin sits, and no Mesh of its own. Empty for a slot of one mesh. */
	UPROPERTY()
	TArray<FDreamCityKitPackMember> Members;

	/** How the piece is used (Kits.md, Interaction): its points, what it does when hit, whether it is picked up, how it opens;
	 *  empty for a piece that is only seen. A pack has none of its own: its pieces are used as their slots say. */
	UPROPERTY()
	FDreamCityKitInteraction Interaction;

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

/** The kinds of point the city knows (Kits.md, Interaction), and what each takes where its point says nothing. A kind is
 *  compared without case, so a kit's point Seat and a grammar's point("seat") are one kind. */
namespace DreamCity::Interaction
{
	inline const FName Seat(TEXT("seat"));
	inline const FName Lean(TEXT("lean"));
	inline const FName Lie(TEXT("lie"));
	inline const FName Use(TEXT("use"));
	inline const FName Stand(TEXT("stand"));

	/** How long someone lying lies, cm, where the point says no Length. */
	inline constexpr double LieLength = 180.0;

	/** Whether Kind is one of the city's own, or a game's word. */
	DREAMCITYGRAMMAR_API bool IsKnownKind(FName Kind);

	/** How much room a point of Kind takes across where it says no Width, cm: a seat 55, a lean 60, a use 70, a stand 60;
	 *  someone lying, LieLength; a game's kind, 60. */
	DREAMCITYGRAMMAR_API double WidthOf(FName Kind);

	/** The sides a point of Kind facing Facing is come to from where it says none, level: a seat's and a lean's front, the way
	 *  someone there faces, away from what they sit or lean on; a lie's two sides, across the way the head is; a use's, a
	 *  stand's and a game's kind's back, someone there facing what they use. Unit vectors, Facing made level first. */
	DREAMCITYGRAMMAR_API TArray<FVector> EnterOf(FName Kind, const FVector& Facing);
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
