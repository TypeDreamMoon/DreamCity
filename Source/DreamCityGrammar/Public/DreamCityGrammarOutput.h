// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityDeform.h"
#include "DreamCityGrammarCodes.h"
#include "DreamCityGrammarIR.h"
#include "DreamCityId.h"
#include "DreamCityRoof.h"
#include "DreamCityGrammarOutput.generated.h"

/**
 * What bends the mesh of a piece laid with Fit = Deform where its scope is bent: the curve it is bent along -- the
 * stretches of the bend's edges or of the road that the piece stands on -- and the piece placed in the space the curve
 * measures, X along it, Y to its right, Z up, as the instance's Transform places it in the world, so that Curve.Map takes
 * each point of the piece to where the curve puts it. Almost no piece is bent: the output keeps these in a table, and an
 * instance that is bent holds the index of its own.
 */
USTRUCT()
struct DREAMCITYGRAMMAR_API FDreamCityGrammarDeform
{
	GENERATED_BODY()

	UPROPERTY()
	FTransform Straight;

	UPROPERTY()
	FDreamCityDeformCurve Curve;
};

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

	/** Of a piece laid with Fit = Deform where its scope is bent, and not on a stretch that runs straight and level: which
	 *  of the output's Deforms bends its mesh. INDEX_NONE for every other piece, which is nearly all of them, and costs
	 *  this number -- held here, in the room the slot's name leaves before the asset's text. Transform stays the chord the
	 *  piece lies on, for whatever cannot bend a mesh. */
	UPROPERTY()
	int32 Deform = INDEX_NONE;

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

	/** When it is drawn: by day alone, by night alone, or always (mesh's Shown, a pack's piece's own). */
	UPROPERTY()
	EDreamCityShown Shown = EDreamCityShown::Always;

	/** The rounds it is shown in, a bit each (mesh's Rounds; DreamCity::Rounds): none, every round. */
	UPROPERTY()
	uint8 Rounds = 0;

	UPROPERTY()
	FLinearColor Tint = FLinearColor::White;

	/** How grimy it is, from 0, clean, to 1 (mesh(..., Grime)), and how high its origin stands over the ground it stands on,
	 *  cm -- a building's lot's base, a street's carriageway or sidewalk: what a material reads as the instance's custom data
	 *  3 and 4 to dirty its foot and its ledges (Kits.md, Grime). */
	UPROPERTY()
	float Grime = 0.0f;

	UPROPERTY()
	float Rise = 0.0f;

	/** A building's window -- its kit slot or its rule tagged window -- as it is lit at night: what a material reads as the
	 *  instance's custom data 5 to 7 (Kits.md, Lit windows) -- what that part of its building is for (DreamCity::Windows), a
	 *  random of its building's and one of its own, each 0 to 1. Zero for anything that is no window. */
	UPROPERTY()
	FVector3f Light = FVector3f::ZeroVector;

	/** World space, empty for a whole piece: of a piece laid offline in a cell its tiling's polygon cuts, the part of
	 *  the cell inside the polygon, in the scope's plane. Only what of the piece lies over it is drawn. */
	UPROPERTY()
	TArray<FVector> Clip;

	/** The scope path; filled only when the expansion was asked to record paths. */
	UPROPERTY()
	FString Path;
};

namespace DreamCity::Grammar
{
	/** The point a rule marks a sign's face with: words of its city are written there, as big as its Size
	 *  (DreamCity::LetterSigns), and it is no place to go to. */
	inline const FName SignTag(TEXT("sign"));

	/** The point a corner profile marks a direction sign's face with: which way leads where is drawn there, as big as its Size
	 *  (DreamCity::Directions), for the traffic coming in by the road the point stands nearer the end of. */
	inline const FName DirectionsTag(TEXT("directions"));

	/** The point a rule marks a door's number plate with: the number of the door of its building nearest it, within NumberReach,
	 *  is written there as its street's numbering writes a plate, as big as its Size (DreamCity::LetterSigns), and it is no place
	 *  to go to. */
	inline const FName NumberTag(TEXT("number"));

	/** How near a door a number plate is that door's, cm. */
	inline constexpr double NumberReach = 300.0;

	/** The point a rule marks an advertisement's face with: a picture of the city's adverts tables is shown there, as big as its
	 *  Size, its brand's words written over it (DreamCity::Adverts), and it is no place to go to. */
	inline const FName AdTag(TEXT("ad"));

	/** The point a rule marks a light with: at night a light of its own stands there, as the point says it shines
	 *  (FDreamCityLampLight; UDreamCityNightComponent). */
	inline const FName LightTag(TEXT("light"));
}

/**
 * A place a rule marks with point(...): a door, a seat, a stop -- where people go. It stands on the ground of its scope's
 * box, upright, facing the way the terminal says; its scope is the terminal's own (path ".../point[n]"), and its identity
 * H(Instance, scope).
 */
USTRUCT()
struct DREAMCITYGRAMMAR_API FDreamCityGrammarPoint
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FName> Tags;

	/** World space: where it stands, X the way it faces, level, and Z up -- but where bLeans. */
	UPROPERTY()
	FTransform Transform;

	/** A sign's or an ad's face whose Facing leans up or down out of its scope's level (Grammar.md, Points): its Transform keeps
	 *  the lean, X the way the face looks and Z up it -- the world's up as it lies on the face -- and what is written or shown
	 *  there lies on the face as it leans (DreamCity::Lettering::Stand). False for every other point, which stands level. */
	UPROPERTY()
	bool bLeans = false;

	UPROPERTY()
	FDreamCityId Scope;

	UPROPERTY()
	FDreamCityId Instance;

	UPROPERTY()
	FName Rule;

	/** The scope path; filled only when the expansion was asked to record paths. */
	UPROPERTY()
	FString Path;

	/** How wide and how high words written there run, cm, their middle at the point; zero where the rule gave no Size. */
	UPROPERTY()
	FVector2D Size = FVector2D::ZeroVector;

	/** Which of the city's words a sign there is written with: one number, one word, on one building. */
	UPROPERTY()
	int32 Word = 0;

	/** What its words are drawn in, a material's path -- a palette its rule named, drawn for the building; none where the
	 *  rule named none. */
	UPROPERTY()
	FName Material;

	/** An ad's face (AdTag): which pictures it shows, the brand where its rule named one, and how it is lit. */
	UPROPERTY()
	EDreamCityAdChoice Ad = EDreamCityAdChoice::Any;

	UPROPERTY()
	FName AdBrand;

	UPROPERTY()
	EDreamCityAdLit Lit = EDreamCityAdLit::None;

	/** A light's (point("light")): how it shines at night. */
	UPROPERTY()
	FDreamCityLampLight Light;

	/** The only shape of picture it shows, width to height, where its rule said one; zero for any near its own. */
	UPROPERTY()
	FVector2f AdShape = FVector2f::ZeroVector;

	/** A sign's raised letters as its rule said (Raised, Bevel): how far out of its face they stand, cm, 0 for flat; how far in
	 *  their front's edge is bevelled, cm, -1 for a quarter of that; in how many steps (DreamCity::Raised). */
	UPROPERTY()
	float Raised = 0.0f;

	UPROPERTY()
	float Bevel = -1.0f;

	UPROPERTY()
	int32 BevelSteps = 2;

	/** A point someone uses (Kits.md, Interaction) -- its tags name a seat, a lean, a lie, a use or a stand -- as its rule said:
	 *  the sides it is come to from, world space and level (empty for its kind's own); how much room it takes across and how
	 *  long someone lying there lies, cm (0 for its kind's own); where a hand touches, world space, where bTouch; who may use
	 *  it; what using it tells a game; the word a game chooses an animation by. */
	UPROPERTY()
	TArray<FVector> Enter;

	UPROPERTY()
	float Width = 0.0f;

	UPROPERTY()
	float Length = 0.0f;

	UPROPERTY()
	bool bTouch = false;

	UPROPERTY()
	FVector Touch = FVector::ZeroVector;

	UPROPERTY()
	EDreamCityPointUsers Users = EDreamCityPointUsers::All;

	UPROPERTY()
	FString Event;

	UPROPERTY()
	FName Anim;
};

/**
 * What a rule said of a piece or a point it laid for the city to settle its dressing by (DreamCity::Settle): its mesh's
 * Tags, its Footprint, Stage, Slide, Limit, Rank and Takes. Only a terminal that says one of them makes one, so the output
 * keeps them in a table, each naming the piece or the point it is of by its identity -- which holds while others are left
 * out round it.
 */
USTRUCT()
struct DREAMCITYGRAMMAR_API FDreamCityGrammarSettle
{
	GENERATED_BODY()

	/** The instance identity of the piece or the point it is of, and which of the two. */
	UPROPERTY()
	FDreamCityId Of;

	UPROPERTY()
	bool bPoint = false;

	/** A piece's: what it is besides what its slot's Tags say. A point is what its own tags say. */
	UPROPERTY()
	TArray<FName> Tags;

	/** How much ground it takes, cm, along Across and the way square to it, centred on where it stands: (0, 0) none;
	 *  negative where the rule gave none -- a piece then takes its slot's box, a point none. */
	UPROPERTY()
	FVector2D Footprint = FVector2D(-1.0, -1.0);

	/** The way its footprint's first size runs, in the output's frame: its scope's X there. */
	UPROPERTY()
	FVector Across = FVector::XAxisVector;

	UPROPERTY()
	EDreamCitySettleStage Stage = EDreamCitySettleStage::Unset;

	/** How far along its row it may move to make room, cm; and that row's way in the output's frame: the axis of the split
	 *  whose cell it stands in -- along the road in a street profile's split(Y) -- or its scope's X in none. */
	UPROPERTY()
	double Slide = 0.0;

	UPROPERTY()
	FVector Along = FVector::ZeroVector;

	/** The limits of the city's settle table it counts against; none where its rule names none. */
	UPROPERTY()
	TArray<FName> Limits;

	/** The classes whose one piece standing on its ground where it was laid it takes the place of, where what it stands in
	 *  finds no room within its slide; none where its rule names none. */
	UPROPERTY()
	TArray<FName> Takes;

	/** How early of its stage it is placed: of one stage the higher first; 0 where its rule gives none. */
	UPROPERTY()
	double Rank = 0.0;

	/** The ground an occupant holds that it was laid in, by its index in the output's Territories; INDEX_NONE in none. */
	UPROPERTY()
	int32 Territory = INDEX_NONE;
};

/** Whose ground a territory is: a scope's own, or a street's by a door. */
UENUM()
enum class EDreamCityTerritoryKind : uint8
{
	Ground,
	Door,
};

/**
 * Ground an occupant holds (Grammar.md, Occupying): who holds it -- the scope, or the door it lies by -- and its outline in
 * the output's frame, along a road bent on with the rest. What is laid in it says so (FDreamCityGrammarSettle::Territory),
 * and the city settles it there.
 */
USTRUCT()
struct DREAMCITYGRAMMAR_API FDreamCityGrammarTerritory
{
	GENERATED_BODY()

	UPROPERTY()
	FDreamCityId Owner;

	UPROPERTY()
	EDreamCityTerritoryKind Kind = EDreamCityTerritoryKind::Ground;

	UPROPERTY()
	TArray<FVector> Ring;
};

/** A way a walk() marks along its scope (Grammar.md, Walks): across it every WalkStep along its Y, from where its X starts
 *  to where it ends, at its foot; looked across once the city's dressing is settled. */
USTRUCT()
struct DREAMCITYGRAMMAR_API FDreamCityGrammarWalk
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FVector> From;

	UPROPERTY()
	TArray<FVector> To;

	/** How wide it is to stay clear at the least, cm. */
	UPROPERTY()
	double Min = 0.0;

	/** Where the walk() that marked it is written, for what is said of it. */
	UPROPERTY()
	int32 Line = 0;

	UPROPERTY()
	int32 Column = 0;
};

/** A room an interior() marks on a level scope (Grammar.md, Interiors): the floor its polygon is, how high it is and how thick
 *  its walls -- what the city cuts a shop's room from (City.md, Rooms). Nothing of it is drawn. */
USTRUCT()
struct DREAMCITYGRAMMAR_API FDreamCityGrammarRoom
{
	GENERATED_BODY()

	/** What it is a room of: "shop". */
	UPROPERTY()
	FName Kind;

	/** Its floor's outline, world space, counter-clockwise seen from above; and how high the floor stands. */
	UPROPERTY()
	TArray<FVector2D> Polygon;

	UPROPERTY()
	double Base = 0.0;

	/** How high it is, and how far in from its outline its walls stand, cm. */
	UPROPERTY()
	double Height = 0.0;

	UPROPERTY()
	double Wall = 0.0;

	/** The scope that marked it. */
	UPROPERTY()
	FDreamCityId Scope;

	/** Where the interior() that marked it is written, for what is said of it. */
	UPROPERTY()
	int32 Line = 0;

	UPROPERTY()
	int32 Column = 0;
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

/**
 * The ground a building stands on: the bottom of a mass something is built of -- comp(Faces) or a mesh or poly terminal on
 * it -- that stands upright on the lot's ground, within a centimetre of its base. What stands out of a wall, or starts in the
 * air, is no part of it. World X and Y, counter-clockwise.
 */
USTRUCT()
struct DREAMCITYGRAMMAR_API FDreamCityGrammarFootprint
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FVector2D> Points;
};

/** What tops a mass, as a roof on its top says: nothing but its top, or slopes up to a ridge. */
UENUM()
enum class EDreamCityGrammarRoof : uint8
{
	Flat,
	Pitched,
};

/**
 * A mass the building is built of, as a city's far view draws it (Far.md): one comp(Faces), a mesh or a poly terminal
 * builds of, upright, wherever it stands -- on the ground, on another, set back -- but for one round a bend of its
 * footprint, whose frame is in the bend's straightened space and which is left to the building's pieces. Its bottom world X
 * and Y, counter-clockwise; its base and height, cm; its top its bottom scaled by Taper about TaperCenter (world X and Y);
 * and the roof a roof on its top made of it, a pitched one as high as RoofHeight over its top. None of a room's grammar.
 */
USTRUCT()
struct DREAMCITYGRAMMAR_API FDreamCityGrammarMass
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FVector2D> Points;

	UPROPERTY()
	double Base = 0.0;

	UPROPERTY()
	double Height = 0.0;

	UPROPERTY()
	double Taper = 1.0;

	UPROPERTY()
	FVector2D TaperCenter = FVector2D::ZeroVector;

	UPROPERTY()
	EDreamCityGrammarRoof Roof = EDreamCityGrammarRoof::Flat;

	UPROPERTY()
	double RoofHeight = 0.0;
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

	/** What bends the meshes of the instances that ask (FDreamCityGrammarInstance::Deform), in the order they were laid. */
	UPROPERTY()
	TArray<FDreamCityGrammarDeform> Deforms;

	UPROPERTY()
	TArray<FDreamCityGrammarPolygon> Polygons;

	UPROPERTY()
	TArray<FDreamCityGrammarRoofLine> RoofLines;

	/** The places the rules marked, in the order they were marked. */
	UPROPERTY()
	TArray<FDreamCityGrammarPoint> Points;

	/** What the rules said of the pieces and the points they laid for settling the city's dressing, in the order they were
	 *  laid; only those whose rule said any of it. */
	UPROPERTY()
	TArray<FDreamCityGrammarSettle> Settles;

	/** The ways walk() marked, to be kept clear. */
	UPROPERTY()
	TArray<FDreamCityGrammarWalk> Walks;

	/** The rooms interior() marked, one of a kind: what the city cuts its shops' rooms from. */
	UPROPERTY()
	TArray<FDreamCityGrammarRoom> Rooms;

	/** The ground occupy held, each for its occupant. */
	UPROPERTY()
	TArray<FDreamCityGrammarTerritory> Territories;

	/** The bottoms of the masses the building stands on, in the order they were built: what of its lot it covers, and so
	 *  what is left for its yards. A lot's only: a street profile's is empty. */
	UPROPERTY()
	TArray<FDreamCityGrammarFootprint> Footprints;

	/** The masses the building is built of, in the order they were built (FDreamCityGrammarMass): what its far view draws.
	 *  A lot's only: a street profile's and a room's are empty. */
	UPROPERTY()
	TArray<FDreamCityGrammarMass> Masses;

	UPROPERTY()
	TArray<FDreamCityDiagnostic> Diagnostics;

	UPROPERTY()
	TArray<FDreamCityGrammarScopeRecord> Scopes;

	/** How many scopes ran a rule. */
	UPROPERTY()
	int32 ScopeCount = 0;

	/** A room's: how many pieces its keep kept off the ground before its doors and its aisle. */
	UPROPERTY()
	int32 KeptOff = 0;

	bool HasErrors() const;
};
