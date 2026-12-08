// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityExpr.h"
#include "DreamCityFit.h"
#include "DreamCityKit.h"
#include "DreamCityGrammarIR.generated.h"

/**
 * The compiled grammar: what the .dcg front end produces and the interpreter runs. It is plain USTRUCT data -- the
 * grammar asset will hold it as UPROPERTYs and serialize it by tagged properties, and cache keys can be derived from
 * it by reflection -- with no pointers: everything refers to everything else by index.
 *
 * Lengths are centimetres, areas square centimetres, angles degrees, ratios plain numbers (10% is 0.1).
 */

namespace DreamCity::GrammarIR
{
	/** Bumped whenever the meaning of the data below changes, so a stale compiled grammar is rebuilt, not misread. */
	inline constexpr int32 FormatVersion = 2;

	/** Scopes nest at most this deep; recursion past it stops with a diagnostic. */
	inline constexpr int32 DefaultMaxDepth = 64;

	/** How wide a walk() is to stay clear at the least where it says not, and how far apart along it it is looked across, cm. */
	inline constexpr double WalkMin = 120.0;
	inline constexpr double WalkStep = 50.0;

	/** How high an interior()'s room is and how thick its walls where it says not, cm: as high as a shop's front (a window
	 *  lower is a shop's, DreamCity::Windows::ShopFront), its walls behind the facade's pieces. And what it may say. */
	inline constexpr double RoomHeight = 450.0;
	inline constexpr double RoomWall = 25.0;
	inline constexpr double LowestRoom = 200.0;
	inline constexpr double HighestRoom = 1000.0;
	inline constexpr double ThickestWall = 100.0;

	/** What keep keeps clear where it says not, cm: before each door of a room, and the aisle from its main door to its
	 *  middle; and the most it may say. */
	inline constexpr double KeepDoor = 140.0;
	inline constexpr double KeepAisle = 90.0;
	inline constexpr double KeepMost = 500.0;

	/** How much wider than its door's hole the ground before a door keep keeps is, to either side; what a piece lying wholly
	 *  below the first over the floor -- a rug -- or wholly above the second -- a lamp -- does not keep off; and how far into
	 *  kept ground a piece may reach before it is kept off it, cm. */
	inline constexpr double KeepBeside = 30.0;
	inline constexpr double KeepFloor = 2.0;
	inline constexpr double KeepHeight = 210.0;
	inline constexpr double KeepSlack = 1.0;
}

/** What a face of a mass is, for comp(Faces): the footprint edge categories, plus a mass's top and bottom; and on a
 *  roof, its ridges and hips, which are lines. */
UENUM()
enum class EDreamCityFaceCategory : uint8
{
	Front,
	Side,
	Back,
	Party,
	Top,
	Bottom,
	Ridge,
	Hip,
	Valley,
};

UENUM()
enum class EDreamCityAxis : uint8
{
	X,
	Y,
	Z,
};

UENUM()
enum class EDreamCityOpKind : uint8
{
	/** Args: Street, Sides, Rear. Moves each footprint edge in by the distance for its category, evaluated per edge. */
	Setback,
	/** Args: Distance. Moves every edge out by the distance (in when negative). */
	Offset,
	/** Args: Height. A footprint or face becomes a mass along its normal. */
	Extrude,
	/** Args: X, Y, Z. Moves the scope along its own axes. */
	Translate,
	/** Args: X, Y, Z. Sets the scope's size; Flags bit i marks axis i as a factor rather than a length. */
	Size,
	/** Args: Top. The top of a mass shrinks about its centroid by the factor. */
	Taper,
	/** Args: Angle; Flags: the EDreamCityAxis. Turns the scope about its centre. */
	Rotate,
	/** Args: Pitch, Overhang, each evaluated per edge; Flags: the gable categories, bit per EDreamCityFaceCategory. */
	Roof,
	/** Args: Radius. Rounds each convex corner of a footprint or a mass to an arc, each half of it its edge's. */
	Fillet,
	/** Args: Door, Aisle. In a room grammar: keeps clear, of every piece laid under it, the ground before each door of the
	 *  room Door deep and an aisle Aisle wide from its main door to its middle; and keeps each within the room's walls. */
	Keep,
};

/** An operator applied to the scope before the rule's successors run. */
USTRUCT()
struct DREAMCITYGRAMMAR_API FDreamCityGrammarOp
{
	GENERATED_BODY()

	UPROPERTY()
	EDreamCityOpKind Kind = EDreamCityOpKind::Translate;

	/** Expression roots in the order EDreamCityOpKind lists; INDEX_NONE where the source left one out. */
	UPROPERTY()
	TArray<int32> Args;

	UPROPERTY()
	int32 Flags = 0;

	UPROPERTY()
	int32 Line = 0;

	UPROPERTY()
	int32 Column = 0;
};

/** split(Axis, Override = { ... }, Fit = ...) "<fit string>". */
USTRUCT()
struct DREAMCITYGRAMMAR_API FDreamCityGrammarSplit
{
	GENERATED_BODY()

	UPROPERTY()
	EDreamCityAxis Axis = EDreamCityAxis::X;

	/** Only when bFitGiven; otherwise a split runs from the bottom when its axis points up, and is centred when not. */
	UPROPERTY()
	EDreamCityFitMode Fit = EDreamCityFitMode::Center;

	UPROPERTY()
	bool bFitGiven = false;

	UPROPERTY()
	FDreamCityFitString Pattern;

	/** Per pattern symbol: the grammar symbol it names. */
	UPROPERTY()
	TArray<int32> Symbols;

	/** Per pattern symbol: an Override size expression, or INDEX_NONE to use the symbol's own Size. */
	UPROPERTY()
	TArray<int32> Overrides;
};

/**
 * scatter(Spacing, Density, Margin) Symbol: the symbol on places strewn over a level or upright scope, no two nearer than
 * Spacing, each Margin at least in from the scope's outline, as many of them kept as Density says where each is
 * (DreamCity::Scatter). The symbol is the rule's one successor.
 */
USTRUCT()
struct DREAMCITYGRAMMAR_API FDreamCityGrammarScatter
{
	GENERATED_BODY()

	/** A length, evaluated in the scope scattered over. */
	UPROPERTY()
	int32 Spacing = INDEX_NONE;

	/** From 0 to 1, evaluated in each place's own scope; INDEX_NONE keeps every place. */
	UPROPERTY()
	int32 Density = INDEX_NONE;

	/** A length, evaluated in the scope scattered over; INDEX_NONE for none. */
	UPROPERTY()
	int32 Margin = INDEX_NONE;
};

/** comp(Faces) { Front: A  Side: B ... }, or comp(Edges) { Front: A ... }. */
USTRUCT()
struct DREAMCITYGRAMMAR_API FDreamCityGrammarComp
{
	GENERATED_BODY()

	/** Per EDreamCityFaceCategory: the successor symbol, or INDEX_NONE where the source says nil or says nothing. */
	UPROPERTY()
	TArray<int32> Successors;

	/** An unmentioned Party is built as Side by both lots; a mentioned one follows the shared-wall rules. */
	UPROPERTY()
	bool bPartyMentioned = false;

	/** comp(Edges): a footprint's edges, or a mass's round its top, each a line in its edge's category -- Front, Side,
	 *  Back or Party, which only a Party entry builds -- instead of its faces. */
	UPROPERTY()
	bool bEdges = false;

	/** comp(Faces, Bend = a): an expression, degrees, or INDEX_NONE for the default. Neighbouring edges of a footprint
	 *  that turn by no more than it at their corner, of one category and facing the same road or neighbour, are one
	 *  face round the bend; 0 makes a face of every edge. */
	UPROPERTY()
	int32 Bend = INDEX_NONE;

	/** comp(Faces, Wrap = d): an expression, cm, or INDEX_NONE for none. Where a side face turns a convex corner onto
	 *  another side face that is built, it is carried on past the corner by d, so pieces standing that far out of the
	 *  face close the corner instead of leaving a notch in it. */
	UPROPERTY()
	int32 Wrap = INDEX_NONE;
};

UENUM()
enum class EDreamCityTerminalKind : uint8
{
	Mesh,
	Poly,
	/** A place people go to, marked with tags: a door, a seat, a stop. */
	Point,
	/** A way along the scope people walk, to be kept clear as the city settles its dressing: nothing is drawn. */
	Walk,
	/** A room the level scope's polygon is the floor of -- a shop's -- kept for the city to cut and furnish: nothing is drawn. */
	Interior,
};

UENUM()
enum class EDreamCityMeshFit : uint8
{
	/** Scaled to fill the scope on every axis it has extent along; a face's depth keeps the piece's own. */
	Stretch,
	/** The piece's own size, at the scope's origin. */
	None,
	/** The piece's own size, centred in the scope. */
	Center,
	/** Equal division along the scope's X and Y: n = max(1, round(length / piece)) pieces each way. */
	Tile,
	/** Stretch, and where the scope is bent -- a facade round a bend of its footprint, a street profile on a curved road
	 *  -- the piece's mesh itself bent along the curve, not laid on a chord. In a straight scope it is Stretch. */
	Deform,
};

/**
 * When a piece of dressing is placed as the city settles what its streets and its open ground hold (DreamCity::Settle):
 * what is placed later makes way for what is placed sooner. Posts, lamps, signals, stops and hydrants first; then fixtures;
 * then trees, benches and bins; then clutter; and last what lies on the ground and takes no room.
 */
UENUM()
enum class EDreamCitySettleStage : uint8
{
	Anchor,
	Fixture,
	Filler,
	Clutter,
	/** Lies on the ground: makes way for nothing and keeps nothing away. */
	Decal,
	/** Not said: the settle table's word for its tags, else Filler. */
	Unset = 255 UMETA(Hidden),
};

/** Which pictures an ad's face shows (point("ad", Ad = ...)): any of the city's, those of its lot's brand, or one brand's. */
UENUM()
enum class EDreamCityAdChoice : uint8
{
	Any,
	Shop,
	Brand,
};

/** How an ad's face is lit (point("ad", Lit = ...)): not at all, a printed picture; from behind, a lightbox's; or from the
 *  front, a billboard's lamps. */
UENUM()
enum class EDreamCityAdLit : uint8
{
	None,
	Back,
	Front,
};

/** How a light point("light") marks shines at night (point("light", Shine = ...)): down in a cone, as a street light's lamp
 *  does, or all round, as a column of light does. */
UENUM()
enum class EDreamCityShine : uint8
{
	Down,
	Round,
};

/**
 * How a light a rule marks with point("light") shines at night (UDreamCityNightComponent): as the night's street lights do
 * where its rule said nothing of it; otherwise down in its cone or all round, as far, as bright and from a source as big as
 * it said, what it did not say the night's.
 */
USTRUCT()
struct DREAMCITYGRAMMAR_API FDreamCityLampLight
{
	GENERATED_BODY()

	/** Whether its rule said how it shines: a light that said nothing is the night's street light, all of it. */
	UPROPERTY()
	bool bSaid = false;

	UPROPERTY()
	EDreamCityShine Shine = EDreamCityShine::Down;

	/** Down: its cone's half angles, degrees, inner within outer, outer 80 at most; 0 for the night's. */
	UPROPERTY()
	float InnerCone = 0.0f;

	UPROPERTY()
	float OuterCone = 0.0f;

	/** How far it reaches, cm; 0 for the night's Radius. */
	UPROPERTY()
	float Reach = 0.0f;

	/** How bright it is, of the night's street light's Intensity. */
	UPROPERTY()
	float Bright = 1.0f;

	/** How far its source is round, cm: a larger one softens its light near it. */
	UPROPERTY()
	float Source = 0.0f;

	bool operator==(const FDreamCityLampLight& Other) const = default;
};

/** mesh(...), poly(...), point(...) or walk(...). */
USTRUCT()
struct DREAMCITYGRAMMAR_API FDreamCityGrammarTerminal
{
	GENERATED_BODY()

	UPROPERTY()
	EDreamCityTerminalKind Kind = EDreamCityTerminalKind::Mesh;

	/** Mesh: a kit slot or a kit category (Kit.<Name>). */
	UPROPERTY()
	FName Slot;

	/** Mesh: an asset path given instead of a kit slot; it has no size, so it is placed unscaled. */
	UPROPERTY()
	FString Asset;

	UPROPERTY()
	EDreamCityMeshFit Fit = EDreamCityMeshFit::Stretch;

	/** Mesh: a boolean expression; mirrored pieces are flipped along the scope's X. INDEX_NONE is false. */
	UPROPERTY()
	int32 Mirror = INDEX_NONE;

	UPROPERTY()
	FName Material;

	/** Mesh: the kit's colours its pieces are tinted with, each piece drawing one by weight from a stream of its own
	 *  identity; none leaves them untinted. */
	UPROPERTY()
	TArray<FName> Tints;

	/** Per colour; missing entries weigh 1. */
	UPROPERTY()
	TArray<double> TintWeights;

	/** Mesh: where the piece stands across the scope, an expression from 0, at its start, to 1, flush with its end; the
	 *  piece keeps its own size along X. INDEX_NONE where the source gives none. */
	UPROPERTY()
	int32 Place = INDEX_NONE;

	/** Mesh and point: three expressions, X, Y and Z, moving the placed piece or the point along the scope's axes; empty
	 *  where the source gives none. */
	UPROPERTY()
	TArray<int32> Offset;

	/** Mesh: an expression, how much bigger the piece is made, the same along every axis, about its own origin once it is
	 *  placed; INDEX_NONE leaves it as placed. */
	UPROPERTY()
	int32 Scale = INDEX_NONE;

	/** Mesh: an expression, how grimy the piece is, from 0 to 1 (Kits.md, Grime); INDEX_NONE for as grimy as its place is
	 *  let go, 1 - field.Upkeep, and clean where the city has no field Upkeep. */
	UPROPERTY()
	int32 Grime = INDEX_NONE;

	/** Point: what it is, as words -- door, seat, stop. Mesh: what the piece is besides what its kit slot's Tags say, as
	 *  the city settles its dressing -- tree, bench. */
	UPROPERTY()
	TArray<FName> Tags;

	/** Mesh and point: two expressions, how much ground the piece or the point takes along the scope's X and Y, centred on
	 *  where it stands; empty where the source gives none -- a piece then takes its slot's box, a point none. */
	UPROPERTY()
	TArray<int32> Footprint;

	/** Mesh and point: when it is placed as the city settles its dressing; Unset where the source says not. */
	UPROPERTY()
	EDreamCitySettleStage Stage = EDreamCitySettleStage::Unset;

	/** Mesh and point: an expression, how far along the row it stands in it may move to make room; INDEX_NONE where the
	 *  source gives none. */
	UPROPERTY()
	int32 Slide = INDEX_NONE;

	/** Mesh and point: the limits of the city's settle table it counts against; none where the source names none. */
	UPROPERTY()
	TArray<FName> Limits;

	/** Mesh and point: the classes whose one piece standing on its ground where it was laid it takes the place of -- left out
	 *  -- where what it stands in finds no room within its Slide; none where the source names none. */
	UPROPERTY()
	TArray<FName> Takes;

	/** Mesh and point: an expression, how early of its stage it is placed, the higher the earlier; INDEX_NONE where the
	 *  source gives none. */
	UPROPERTY()
	int32 Rank = INDEX_NONE;

	/** Mesh: when what it lays is drawn, by day, by night or always. */
	UPROPERTY()
	EDreamCityShown Shown = EDreamCityShown::Always;

	/** Mesh: the rounds what it lays is shown in, a bit each (DreamCity::Rounds); none, every round. */
	UPROPERTY()
	uint8 Rounds = 0;

	/** Point: three expressions, the way it faces along the scope's axes; empty faces out of a side face, along Y on a level
	 *  scope. */
	UPROPERTY()
	TArray<int32> Facing;

	/** Point: two expressions, how wide and how high the words written there run, its middle at the point (a sign's face,
	 *  DreamCity::LetterSigns); empty where the source gives none. */
	UPROPERTY()
	TArray<int32> Size;

	/** Point: an expression, which of its city's words a sign is written with: the signs of a building that give one number
	 *  say one word. INDEX_NONE is 0. */
	UPROPERTY()
	int32 Word = INDEX_NONE;

	/** Point: an ad's face (point("ad")): which pictures it shows, the brand where it names one, and how it is lit. */
	UPROPERTY()
	EDreamCityAdChoice Ad = EDreamCityAdChoice::Any;

	UPROPERTY()
	FName AdBrand;

	UPROPERTY()
	EDreamCityAdLit Lit = EDreamCityAdLit::None;

	/** Point, a light's (point("light")): whether its source said how it shines -- else it shines as the night's street lights
	 *  do -- and how: Shine, and expressions, its cone's inner and outer half angles (two, Down's alone; empty for the
	 *  night's), how far it reaches, how bright it is of the night's street light, and how far its source is round; INDEX_NONE
	 *  where the source gives none. */
	UPROPERTY()
	bool bShines = false;

	UPROPERTY()
	EDreamCityShine Shine = EDreamCityShine::Down;

	UPROPERTY()
	TArray<int32> Cone;

	UPROPERTY()
	int32 Reach = INDEX_NONE;

	UPROPERTY()
	int32 Bright = INDEX_NONE;

	UPROPERTY()
	int32 Source = INDEX_NONE;

	/** Point: the only shape of picture an ad's face shows, width to height (Shape = (3, 1)); zero for any near its own. */
	UPROPERTY()
	FVector2f AdShape = FVector2f::ZeroVector;

	/** Point, a sign's (Raised = 4cm, Bevel = (1cm, 2)): how far out of its face its letters stand where its lot raises its signs,
	 *  cm, 0 for flat; how far in their front's edge is bevelled, cm, -1 for a quarter of how far they stand; in how many steps. */
	UPROPERTY()
	float Raised = 0.0f;

	UPROPERTY()
	float Bevel = -1.0f;

	UPROPERTY()
	int32 BevelSteps = 2;

	/** Point, one someone uses (a seat, a lean, a lie, a use or a stand; Kits.md, Interaction): the sides it is come to from,
	 *  three expressions each along the scope's axes; empty for its kind's own. */
	UPROPERTY()
	TArray<int32> Enter;

	/** Point used: expressions -- laid again every Every along the scope's X, half a step in from each end; how much room it
	 *  takes across; how long someone lying there lies -- INDEX_NONE where the source gives none. */
	UPROPERTY()
	int32 Every = INDEX_NONE;

	UPROPERTY()
	int32 Width = INDEX_NONE;

	UPROPERTY()
	int32 Length = INDEX_NONE;

	/** Point used: three expressions, where a hand touches what is used, from the point along the scope's axes; empty for none. */
	UPROPERTY()
	TArray<int32> Touch;

	/** Point used: who may use it, what using it tells a game, and the word a game chooses an animation by. */
	UPROPERTY()
	EDreamCityPointUsers Users = EDreamCityPointUsers::All;

	UPROPERTY()
	FString Event;

	UPROPERTY()
	FName Anim;

	/** Walk: an expression, how wide the way is to stay clear at the least; INDEX_NONE for DreamCity::GrammarIR::WalkMin. */
	UPROPERTY()
	int32 Min = INDEX_NONE;

	/** Interior: what the room is a room of, a word -- "shop" -- and expressions, how high it is and how thick its walls;
	 *  INDEX_NONE for DreamCity::GrammarIR::RoomHeight and RoomWall. */
	UPROPERTY()
	FName RoomKind;

	UPROPERTY()
	int32 RoomHeight = INDEX_NONE;

	UPROPERTY()
	int32 RoomWall = INDEX_NONE;
};

UENUM()
enum class EDreamCityRuleTail : uint8
{
	/** The operators run and nothing follows: the scope builds nothing. */
	None,
	/** One or more symbols, each continuing from the same scope. */
	Successors,
	/** One symbol drawn by weight from the scope's random stream. */
	Weighted,
	Comp,
	Split,
	Terminal,
	/** nil: nothing. */
	Nil,
	/** The one successor on places strewn over the scope. */
	Scatter,
	/** The one successor on ground an occupant holds: the scope's, or a street's either side of its doors. */
	Occupy,
	/** The one successor on each piece of a room's wall no hole in it leaves open: its lining. */
	Lining,
};

/** Whose ground occupy holds (Grammar.md, Occupying). */
UENUM()
enum class EDreamCityOccupyOf : uint8
{
	/** The scope's own, held by the scope. */
	Scope,
	/** Along a street, either side of each way out on foot: of a door into anything, a shop's, a home's. */
	Door,
	Shop,
	Home,
};

/** occupy(Of, Reach). */
USTRUCT()
struct DREAMCITYGRAMMAR_API FDreamCityGrammarOccupy
{
	GENERATED_BODY()

	UPROPERTY()
	EDreamCityOccupyOf Of = EDreamCityOccupyOf::Scope;

	/** An expression: how far along the street a door's ground reaches either side of it at most, cm; INDEX_NONE for 6 m. */
	UPROPERTY()
	int32 Reach = INDEX_NONE;
};

USTRUCT()
struct DREAMCITYGRAMMAR_API FDreamCityGrammarSuccessor
{
	GENERATED_BODY()

	/** INDEX_NONE for nil in a weighted set. */
	UPROPERTY()
	int32 Symbol = INDEX_NONE;

	/** Weighted: the weight expression. */
	UPROPERTY()
	int32 Weight = INDEX_NONE;
};

/** Symbol [(attributes)] [when Condition] -> operators tail. */
USTRUCT()
struct DREAMCITYGRAMMAR_API FDreamCityGrammarRule
{
	GENERATED_BODY()

	UPROPERTY()
	int32 Symbol = INDEX_NONE;

	/** A boolean expression, or INDEX_NONE for a rule that always applies. */
	UPROPERTY()
	int32 Condition = INDEX_NONE;

	UPROPERTY()
	TArray<FDreamCityGrammarOp> Ops;

	UPROPERTY()
	EDreamCityRuleTail Tail = EDreamCityRuleTail::None;

	/** Successors and Weighted; Scatter's one symbol. */
	UPROPERTY()
	TArray<FDreamCityGrammarSuccessor> Successors;

	/** Scatter only. */
	UPROPERTY()
	FDreamCityGrammarScatter Scatter;

	/** Occupy only. */
	UPROPERTY()
	FDreamCityGrammarOccupy Occupy;

	/** Comp only. */
	UPROPERTY()
	FDreamCityGrammarComp Comp;

	/** Split only. */
	UPROPERTY()
	FDreamCityGrammarSplit Split;

	/** Terminal only. */
	UPROPERTY()
	FDreamCityGrammarTerminal Terminal;

	UPROPERTY()
	int32 Line = 0;

	UPROPERTY()
	int32 Column = 0;

	/** Where the tail (comp, split, mesh, poly, the successors) starts, for diagnostics about it. */
	UPROPERTY()
	int32 TailLine = 0;

	UPROPERTY()
	int32 TailColumn = 0;
};

/** A rule symbol. Its size and scalability belong to the symbol, not to one of its rules, since a split fits a
 *  symbol before it knows which of its rules will apply. */
USTRUCT()
struct DREAMCITYGRAMMAR_API FDreamCityGrammarSymbol
{
	GENERATED_BODY()

	UPROPERTY()
	FName Name;

	/** Size = <expression>, evaluated in the scope being split; INDEX_NONE if not given. */
	UPROPERTY()
	int32 Size = INDEX_NONE;

	/** Size = auto: the size of AutoSlot along the split axis. */
	UPROPERTY()
	bool bSizeAuto = false;

	UPROPERTY()
	FName AutoSlot;

	UPROPERTY()
	bool bScalable = false;

	/** A rule gave Scalable, true or false. Without one, a symbol sized from a kit slot that is Scalable is Scalable. */
	UPROPERTY()
	bool bScalableGiven = false;

	/** Indices into FDreamCityGrammarIR::Rules, in declaration order. */
	UPROPERTY()
	TArray<int32> Rules;

	UPROPERTY()
	int32 Line = 0;

	UPROPERTY()
	int32 Column = 0;
};

/** const Name = <expression>: constant per kit, evaluated once per expansion in declaration order. */
USTRUCT()
struct DREAMCITYGRAMMAR_API FDreamCityGrammarConst
{
	GENERATED_BODY()

	UPROPERTY()
	FName Name;

	UPROPERTY()
	int32 Value = INDEX_NONE;
};

/** Where a profile's strips stand across a road they do not fill: the Fit of every split(X) that gives none. */
UENUM()
enum class EDreamCityProfileAlign : uint8
{
	Center,
	/** Against the street line on a driver's left, where the section's X ends. */
	Left,
	/** Against the street line on a driver's right, where the section's X starts. */
	Right,
};

/** The ground a settle table keeps clear, each of a kind the city knows how to find (Docs/Grammar.md, Settling). */
UENUM()
enum class EDreamCitySettleZone : uint8
{
	/** Each way on foot out of a building: from where its path crosses the street line, across the sidewalk to the kerb. */
	Door,
	/** Each driveway: from the street line across the sidewalk to the carriageway. */
	Drive,
	/** Each crossing, at a junction or between two, carried on across both sidewalks it comes to. */
	Crossing,
	/** Each corner's sidewalk round its junction, and Reach of each road's sidewalk back from it. */
	Corner,
	/** At each corner, the triangle a driver coming in sees across: from where the street lines meet to the kerb Reach back
	 *  along each road; only what stands higher than Height is kept out of it. */
	Sight,
	/** The stretch of sidewalk each bus or tram stop takes. */
	Stop,
	/** Wherever a field of the city reads more than Above. */
	Painted,
	/** The ground each occupant holds (occupy), as it is settled: kept clear for its occupant's pieces alone. */
	Territory,
};

/** What a zone does with an anchor standing in it. */
UENUM()
enum class EDreamCitySettleAnchors : uint8
{
	/** It stands where it was laid all the same, and is said. */
	Keep,
	/** It is kept out as anything else is: moved along its row out of the zone as far as it may slide, else left out. */
	Clear,
};

/** Of what a limit counts its pieces. */
UENUM()
enum class EDreamCitySettlePer : uint8
{
	City,
	District,
	Block,
	/** A road as drawn, every piece of it between its junctions. */
	Road,
	/** One piece of road from junction to junction. */
	Street,
};

/** How far a class keeps from another. */
USTRUCT()
struct DREAMCITYGRAMMAR_API FDreamCitySettleKeep
{
	GENERATED_BODY()

	UPROPERTY()
	FName Of;

	/** cm, edge to edge. */
	UPROPERTY()
	double Clear = 0;
};

/** One class of a settle table: what is tagged so, and how it stands. */
USTRUCT()
struct DREAMCITYGRAMMAR_API FDreamCitySettleClass
{
	GENERATED_BODY()

	UPROPERTY()
	FName Tag;

	/** How far it keeps from any other class of the table, cm, edge to edge; negative, the table's Default. */
	UPROPERTY()
	double Clear = -1;

	UPROPERTY()
	EDreamCitySettleStage Stage = EDreamCitySettleStage::Unset;

	/** How far it keeps from these, in place of Clear. */
	UPROPERTY()
	TArray<FDreamCitySettleKeep> Keep;
};

/** One kind of ground a table keeps clear, and what may stand on it all the same. */
USTRUCT()
struct DREAMCITYGRAMMAR_API FDreamCitySettleZoneRule
{
	GENERATED_BODY()

	UPROPERTY()
	EDreamCitySettleZone Zone = EDreamCitySettleZone::Door;

	/** Door, Drive, Crossing, Stop: how much wider than the way, the crossing or the stop's ground on either side, cm. */
	UPROPERTY()
	double Margin = 0;

	/** Corner, Sight: how far back along each road from the corner, cm. */
	UPROPERTY()
	double Reach = 0;

	/** Sight: what stands no higher than this may stand in it, cm. */
	UPROPERTY()
	double Height = 0;

	/** Painted: the field, and how much of it keeps the ground clear. */
	UPROPERTY()
	FName Field;

	UPROPERTY()
	double Above = 0.5;

	/** The classes that may stand in it. */
	UPROPERTY()
	TArray<FName> Allow;

	/** What it does with an anchor that stands in it, a class it does not allow. */
	UPROPERTY()
	EDreamCitySettleAnchors Anchors = EDreamCitySettleAnchors::Keep;
};

/** At most Count pieces of one limit in each city, district, block, road or street. */
USTRUCT()
struct DREAMCITYGRAMMAR_API FDreamCitySettleLimit
{
	GENERATED_BODY()

	UPROPERTY()
	FName Name;

	UPROPERTY()
	int32 Count = 1;

	UPROPERTY()
	EDreamCitySettlePer Per = EDreamCitySettlePer::City;
};

/** The face of the letters a brand's signs are written in: the engine's Roboto -- regular, bold, bold condensed, light,
 *  black, italic -- its Droid Sans Mono, or its Droid Sans Fallback, which writes Chinese and Japanese. */
UENUM()
enum class EDreamCityBrandFont : uint8
{
	Sans,
	Bold,
	Condensed,
	Light,
	Black,
	Italic,
	Mono,
	CJK,
};

/**
 * A shop's brand, as a brands table says (brands Name { brand Lumen { ... } }): what its signs say, in what colour and face;
 * what it sells, for a district's Shops to choose it by; and whether it is a chain, as many of its shops standing as its
 * Limit -- a limit of the city's settle table -- lets.
 */
USTRUCT()
struct DREAMCITYGRAMMAR_API FDreamCityBrand
{
	GENERATED_BODY()

	UPROPERTY()
	FName Name;

	/** What its signs say: its name unless it says, in any script its face writes. */
	UPROPERTY()
	FString Word;

	UPROPERTY()
	FName Category;

	/** Its colour, sRGB: the letters' paint by day and the colour their light is tinted by night. */
	UPROPERTY()
	FColor Colour = FColor::White;

	UPROPERTY()
	EDreamCityBrandFont Font = EDreamCityBrandFont::Sans;

	/** A face of a file in place of Font, as the table writes it -- "@game/Fonts/A.otf" -- or none
	 *  (DreamCity::Lettering::IsFileFace). */
	UPROPERTY()
	FString FontPath;

	UPROPERTY()
	bool bChain = false;

	/** A chain's limit in the city's settle table; none for no more than one shop to a street side's neighbours. */
	UPROPERTY()
	FName Limit;
};

/** Where a text's lines stand in its box, along the way they run: from its start -- the left, the top -- in its middle, or
 *  to its end. */
UENUM()
enum class EDreamCityTextAlign : uint8
{
	Start,
	Centre,
	End,
};

/** Which side of a text a rule is drawn along: none; below or above its lines; before -- right of -- or after its upright
 *  columns. */
UENUM()
enum class EDreamCityTextRule : uint8
{
	None,
	Below,
	Above,
	Before,
	After,
};

/**
 * One block of words an ad writes over its picture (ad Lumen { text Head { ... } }): in its Box, as fractions of the picture
 * from its top left, its lines -- or its brand's word -- all at one size, the largest its box holds, in its face, its ink and
 * its way; and a thin rule along one side of them where it says.
 */
USTRUCT()
struct DREAMCITYGRAMMAR_API FDreamCityAdText
{
	GENERATED_BODY()

	/** What the ad's texts call it, for a localization's key (DCG5072). */
	UPROPERTY()
	FName Name;

	/** Where its words stand over the picture: x, y, width and height as fractions of it from its top left. */
	UPROPERTY()
	FVector4f Box = FVector4f(0.0f, 0.0f, 1.0f, 1.0f);

	/** Its lines, from the first; none where it writes its brand's word (bBrand). */
	UPROPERTY()
	TArray<FString> Lines;

	UPROPERTY()
	bool bBrand = false;

	/** Its face, as written -- a file face, "@game/...", or an engine face's file -- or none, its brand's. */
	UPROPERTY()
	FString Font;

	/** Its ink, sRGB, where it says one; else its ad's. */
	UPROPERTY()
	bool bInk = false;

	UPROPERTY()
	FColor Ink = FColor::Black;

	UPROPERTY()
	EDreamCityTextAlign Align = EDreamCityTextAlign::Centre;

	/** Written upright: a line a column, the columns from the right. */
	UPROPERTY()
	bool bUpright = false;

	/** How far one line stands from the next, in its em. */
	UPROPERTY()
	float Leading = 1.3f;

	UPROPERTY()
	EDreamCityTextRule Rule = EDreamCityTextRule::None;

	/** The rule's ink, sRGB, where it says one; else the text's. */
	UPROPERTY()
	bool bRuleInk = false;

	UPROPERTY()
	FColor RuleInk = FColor::Black;

	/** How long the rule is, as a fraction of the picture along it; 0 for as long as its longest line. */
	UPROPERTY()
	float RuleLength = 0.0f;

	/** How thick the rule is and how far from its lines it is drawn, in their em. */
	UPROPERTY()
	float RuleWeight = 0.04f;

	UPROPERTY()
	float RuleGap = 0.45f;
};

/**
 * One brand's pictures in an adverts table (adverts Name { ad Lumen { ... } }): the versions of one picture, each in its own
 * cell of the table's atlas, alike in their shape, where their words go and the ink they are written in, so a face may turn
 * from one to the next while its words stand.
 */
USTRUCT()
struct DREAMCITYGRAMMAR_API FDreamCityAd
{
	GENERATED_BODY()

	/** The brand of the table's brands table the pictures are of. */
	UPROPERTY()
	FName Brand;

	/** Each version's cell, its top left one where it spans several, counted along the rows of the table's grid from the top. */
	UPROPERTY()
	TArray<int32> Cells;

	/** How many cells across and down each version takes. */
	UPROPERTY()
	FIntPoint Span = FIntPoint(1, 1);

	/** The picture's own proportions, width to height -- (2, 3) a poster, (2, 1) a billboard -- however its cells hold it;
	 *  zero where the table says none: its cells' own. */
	UPROPERTY()
	FVector2f Shape = FVector2f::ZeroVector;

	/** Where its words are written over the picture, as fractions of it from its top left: x, y, width, height. */
	UPROPERTY()
	FVector4f Words = FVector4f(0.08f, 0.05f, 0.84f, 0.2f);

	/** What its words are written in, sRGB: dark on a light picture, light on a dark one. */
	UPROPERTY()
	FColor Ink = FColor::Black;

	/** What its texts' localization keys know it by: its Id where it says one, else its brand (DreamCity::Adverts::KeyOf). */
	UPROPERTY()
	FName Id;

	/** The blocks of words it writes over its picture in place of its brand's word in Words: none for that alone. */
	UPROPERTY()
	TArray<FDreamCityAdText> Texts;
};

/**
 * An adverts table (adverts Name { ... }): the pictures of one atlas, each of a brand of one brands table, which a city shows on
 * the faces its grammars and profiles mark point("ad") (City.md, Adverts).
 */
USTRUCT()
struct DREAMCITYGRAMMAR_API FDreamCityAdverts
{
	GENERATED_BODY()

	/** The brands table its pictures' brands are of. */
	UPROPERTY()
	FName Brands;

	/** The atlas texture its pictures are cells of; its materials stand beside it (DreamCity::Adverts::MaterialOf). */
	UPROPERTY()
	FString Atlas;

	/** How many cells across and down the atlas holds. */
	UPROPERTY()
	FIntPoint Grid = FIntPoint(1, 1);

	/** How far in from each edge of a cell its picture starts, texels: the picture's own edge stretched out to it. */
	UPROPERTY()
	int32 Pad = 0;

	UPROPERTY()
	TArray<FDreamCityAd> Ads;
};

/** At most Count pieces of these classes in any Within of one side of a street. */
USTRUCT()
struct DREAMCITYGRAMMAR_API FDreamCitySettleCap
{
	GENERATED_BODY()

	UPROPERTY()
	FName Name;

	UPROPERTY()
	TArray<FName> Of;

	UPROPERTY()
	int32 Count = 1;

	/** cm. */
	UPROPERTY()
	double Within = 0;
};

/** A settle table (Docs/Grammar.md, Settling): how the dressing of a city keeps apart and clear, as a city names it with
 *  Settle = Name. */
USTRUCT()
struct DREAMCITYGRAMMAR_API FDreamCitySettleRules
{
	GENERATED_BODY()

	/** How far two classes of the table keep apart where neither says, cm. */
	UPROPERTY()
	double Default = 152.0;

	/** What of a piece hangs this much higher than its lowest part takes no ground, cm. */
	UPROPERTY()
	double Headroom = 210.0;

	UPROPERTY()
	TArray<FDreamCitySettleClass> Classes;

	UPROPERTY()
	TArray<FDreamCitySettleZoneRule> Zones;

	UPROPERTY()
	TArray<FDreamCitySettleLimit> Limits;

	UPROPERTY()
	TArray<FDreamCitySettleCap> Caps;

	const FDreamCitySettleClass* FindClass(FName Tag) const;
	const FDreamCitySettleZoneRule* FindZone(EDreamCitySettleZone Zone) const;
	const FDreamCitySettleLimit* FindLimit(FName Name) const;
};

/** One compiled grammar, or a street profile: the same rules, run by the same interpreter, over a piece of road; or a
 *  settle table, which has no rules. */
/**
 * A names table (names X { ... }; City.md, Streets and names): the stems a city's streets are named from, how the streets of
 * each class of road are named from a stem, how their doors are numbered, and the classes left unnamed. Kept by the compiler:
 * no property of it is a grammar's, so an asset's grammars do not carry it.
 */
struct FDreamCityNameTable
{
	/** As written, in order, none twice. */
	TArray<FString> Stems;

	/** By road class, in the order written: how a street of the class is named, with {stem}, {parent}, {n} and {seq} in it. */
	TArray<TPair<FName, FString>> Formats;

	/** How a door's address is written, with {street} and {n} in it; a second door's number, with {n} and {sub}. */
	FString NumberFormat = TEXT("{street}{n}");
	FString SubFormat = TEXT("{n}-{sub}");

	/** What the plate by a door says, with {n} in it -- its number, a number shared as SubFormat writes it: the number alone
	 *  unless it says, its street's name on the street's own plates. */
	FString PlateFormat = TEXT("{n}");

	/** The odd numbers are on the left, looking along a street from where it starts; else on its right. */
	bool bOddLeft = true;

	/** How far along a street one pair of numbers runs, cm. */
	double Step = 1000.0;

	/** The classes of road whose streets are given no name. */
	TArray<FName> Skip;

	/** How a bus or tram stop the city gives no title is called: by a street that crosses its own near it, with {street} and
	 *  {cross} in it; else along its own street, with {street}. Empty: such stops keep their names. */
	FString StopCross;
	FString StopAlong;

	/** How a rail station the city gives no title is called, with {district} -- the title of the district it stands in, else
	 *  {street} -- and {street}, the named street nearest it. Empty: such stations keep their names. */
	FString StopStation;

	/** How a street of Class is named; null where the table says nothing of the class. */
	const FString* FormatOf(const FName Class) const
	{
		const TPair<FName, FString>* Found = Formats.FindByPredicate([Class](const TPair<FName, FString>& Each) { return Each.Key == Class; });
		return Found ? &Found->Value : nullptr;
	}
};

USTRUCT()
struct DREAMCITYGRAMMAR_API FDreamCityGrammarIR
{
	GENERATED_BODY()

	UPROPERTY()
	int32 Version = DreamCity::GrammarIR::FormatVersion;

	UPROPERTY()
	FName Name;

	/** A profile: it dresses pieces of road, starting from Section, and reads road.* where a grammar reads lot.*. */
	UPROPERTY()
	bool bProfile = false;

	/** Profiles: the Fit of a split(X) that gives none. */
	UPROPERTY()
	EDreamCityProfileAlign Align = EDreamCityProfileAlign::Center;

	/** Profiles: a road narrower than this from street line to street line is skipped (0: no limit). */
	UPROPERTY()
	double MinWidth = 0;

	/** Profiles: run from the road's end node towards its start, so the section's right is a driver's left. */
	UPROPERTY()
	bool bReverse = false;

	/** Profiles: it dresses the corners of junctions, the sidewalk round each from one road to the next, and reads corner.*
	 *  where a street profile reads road.*. */
	UPROPERTY()
	bool bCorner = false;

	/** Profiles: it dresses the gores where roads part (FDreamCityGore), the wedge between them out to its nose, and reads
	 *  gore.* where a street profile reads road.*. */
	UPROPERTY()
	bool bGore = false;

	/** A settle table (Settle) rather than a grammar or a profile: it has no rules, and a city names it with Settle. */
	UPROPERTY()
	bool bSettle = false;

	UPROPERTY()
	FDreamCitySettleRules Settle;

	/** A brands table (Brands) rather than a grammar: it has no rules, and a city names it with Brands. */
	UPROPERTY()
	bool bBrands = false;

	UPROPERTY()
	TArray<FDreamCityBrand> Brands;

	/** An adverts table (Adverts) rather than a grammar: it has no rules, and a city names it with Adverts. */
	UPROPERTY()
	bool bAdverts = false;

	UPROPERTY()
	FDreamCityAdverts Adverts;

	/** A names table (Names) rather than a grammar: a city's or a district's Names names it. Neither is a property: the compiler
	 *  alone reads it, and the asset's grammars do not carry it. */
	bool bNames = false;
	FDreamCityNameTable Names;

	/** A grammar that dresses the ground round buildings instead of building on lots (Yard = true): each yard, way out and
	 *  piece of open land starts as the symbol of its kind (DreamCity::YardStarts) -- Start is none -- and reads yard.* as
	 *  well as lot.*; no district's setbacks or coverage shape its scope. */
	UPROPERTY()
	bool bYard = false;

	/** A grammar that furnishes a shop's room instead of building on a lot (Room = true): the room starts as Room, a level
	 *  scope of its floor whose edges are its walls -- Front, Back, Side -- and reads room.* as well as its shop's lot.*;
	 *  lining and keep are its own. */
	UPROPERTY()
	bool bRoom = false;

	/** The kit the grammar is written against, as the header names it. Expansion takes the kit itself as input. */
	UPROPERTY()
	FString Kit;

	UPROPERTY()
	double Modulus = 0;

	/** Lots narrower than this at the front are skipped (0: no limit). */
	UPROPERTY()
	double MinFrontage = 0;

	UPROPERTY()
	FString Palette;

	UPROPERTY()
	FString SourceFile;

	/** The symbol a lot starts as, Lot; a profile's piece of road, Section. */
	UPROPERTY()
	int32 Start = INDEX_NONE;

	UPROPERTY()
	int32 MaxDepth = DreamCity::GrammarIR::DefaultMaxDepth;

	UPROPERTY()
	TArray<FDreamCityGrammarConst> Consts;

	UPROPERTY()
	TArray<FDreamCityGrammarSymbol> Symbols;

	UPROPERTY()
	TArray<FDreamCityGrammarRule> Rules;

	UPROPERTY()
	TArray<FDreamCityExprNode> Expressions;

	int32 FindSymbol(FName SymbolName) const;
};
