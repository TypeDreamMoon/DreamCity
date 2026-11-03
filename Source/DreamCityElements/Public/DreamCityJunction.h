// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"

// Junction shaping: a node and the roads that leave it go in; the junction's paved face, its corners' kerbs and
// street lines, and the place on each road where the road's own surface begins, come out.
//
// Left and right are a driver's, leaving the node, in Unreal's world: a road running along +X has +Y on its
// right. Counter-clockwise means a positive signed area in X/Y terms, as everywhere in DreamCity; the editor's
// top view shows it clockwise, and drawings with Y up show left and right swapped.
//
// The face follows the kerbs. Going counter-clockwise round the node it crosses each road at that road's cut,
// runs back along the road's right kerb to the corner it shares with the next road, rounds that corner with a
// fillet, and runs out along the next road's left kerb to that road's cut. It is deliberately not a convex
// hull: a hull's chord cuts across the inner corners and paves over the lots behind them. Where two roads turn
// away from each other by more than a straight line -- the outside of a bend -- the face wraps round the node;
// where they carry straight on, the kerb runs straight across.
//
// Each road is cut as far out as its two corners need (the fillets' tangent points), but no further than the
// length the road has before the next junction's share of it begins. A road that had to be cut short is
// reported: it means two junctions overlap and belong merged, or moved apart, before they are shaped.
//
// Where a roundabout's ring runs through the node (FDreamCityJunctionLeg::Ring), its two legs are no straight roads:
// the face follows the ring's kerbs round its circle, from one ring leg's cut to the other's along the island and
// round to each road coming in along the outer kerb, a fillet between that and the road's kerb.

/** One road leaving the junction. Left and right are as seen driving away from the node. */
struct FDreamCityJunctionLeg
{
	/** The sub-edge the road leaves along; it identifies the leg in the output. */
	FDreamCityId SubEdge;

	/** Away from the node. Normalized on the way in; a zero direction is reported and the leg ignored. */
	FVector2D Direction = FVector2D::ZeroVector;

	/** Centreline to kerb on each side, cm. */
	double LeftHalfWidth = 0;
	double RightHalfWidth = 0;

	/** How far from the node this road's cut may go, cm: the road's length up to the next junction's share. */
	double Available = TNumericLimits<double>::Max();

	/** Kerb fillet radius at this road's corners, cm. A corner uses the smaller radius of its two roads. */
	double CornerRadius = 0;

	/** Depth of a pedestrian crossing between the cut and the road's own surface, cm; 0 for none. */
	double CrossingDepth = 0;

	/** Kerb to street line on each side, cm: the sidewalk the corners carry round to the next road. */
	double LeftSidewalk = 0;
	double RightSidewalk = 0;

	/** The road is a freeway: where it carries straight on through a node and every other road there meets it at an acute
	 *  angle -- ramps merging onto it or leaving it, one each side at most -- the node is no junction but tapers
	 *  (FDreamCityJunction::bMerge). */
	bool bControlled = false;

	/** Where the road runs round a roundabout's ring (FDreamCityRoad::bRoundabout), as one other leg at the node does, every
	 *  other road there coming in from outside it: its centreline from the node, points on the circle round RingCenter.
	 *  Empty for any other road. The junction is then shaped for the ring's curve: its kerbs follow the circle, the roads
	 *  coming in meet its outer kerb round fillets, and the ring is cut at one of these points, square to it as the ring's
	 *  surface lies there -- the mitre of the stretches either side, as a road's surface turns at a bend. */
	TArray<FVector2D> Ring;
	FVector2D RingCenter = FVector2D::ZeroVector;
};

struct FDreamCityJunctionInput
{
	FDreamCityId Node;

	FVector2D Center = FVector2D::ZeroVector;

	TArray<FDreamCityJunctionLeg> Legs;

	/** Two roads within this of a straight line carry straight on. Radians. */
	double StraightTolerance = FMath::DegreesToRadians(10.0);

	/** Two neighbouring roads closer than this are an acute approach, which is reported. Radians. */
	double AcuteAngle = FMath::DegreesToRadians(30.0);

	/** The kerb between two roads at an acute approach -- the nose of a Y -- is rounded at no more than this, cm: the
	 *  roads' own corner radius there would push the junction far down both of them. Between AcuteAngle and twice it,
	 *  the radius grows evenly from this to the roads' own. */
	double NoseRadius = 50.0;

	/** Where a ramp meets a freeway (FDreamCityJunction::bMerge), how far past the node the lane of its own runs beside the
	 *  freeway, and over how much more it eases into the freeway's kerb, cm. */
	double AuxiliaryLength = 6000.0;
	double AuxiliaryTaper = 3000.0;

	/** Width changes at a degree-two node smaller than this need no face, cm. */
	double WidthTolerance = 10.0;

	/** A degree-two node that changes width tapers over this many times the change. */
	double TaperRatio = 4.0;

	/** Polyline points per quarter turn of a fillet or a wrap. */
	int32 ArcPointsPerQuarter = 6;

	/** Rounds the street lines' corners, cm. 0, the default, keeps them sharp, as property lines usually are: the
	 *  kerb is rounded, the sidewalk widens round it, and the lots on the corner keep a square corner. */
	double StreetCornerRadius = 0;
};

enum class EDreamCityJunctionIssue : uint8
{
	/** Two neighbouring roads meet at less than the acute angle. */
	AcuteApproach,

	/** A road needed a longer cut than it had room for. */
	Clamped,

	/** A road had no direction. */
	DegenerateLeg,

	/** The face crosses itself: the roads are too wide for the room between them. */
	SelfIntersecting,
};

struct FDreamCityJunctionIssue
{
	EDreamCityJunctionIssue Kind = EDreamCityJunctionIssue::Clamped;

	/** The input leg concerned, or INDEX_NONE. */
	int32 Leg = INDEX_NONE;

	FString Message;
};

/** Where one road's surface begins. */
struct FDreamCityJunctionCut
{
	FDreamCityId SubEdge;

	/** Distance from the node, along the road, where the junction face ends, cm. A crossing, if the road has
	 *  one, lies between here and Setback + CrossingDepth; the road's own surface starts after it. */
	double Setback = 0;

	/** What the road's corners asked for; more than Setback when the road was cut short. */
	double Needed = 0;

	bool bClamped = false;

	/** The cut's ends on the left and right kerbs. */
	FVector2D Left = FVector2D::ZeroVector;
	FVector2D Right = FVector2D::ZeroVector;

	/** The cut carried on across the sidewalks to the street lines. */
	FVector2D StreetLeft = FVector2D::ZeroVector;
	FVector2D StreetRight = FVector2D::ZeroVector;
};

/** How the box in the middle of a junction nobody stops in is painted, in yellow within a line round it. In order of how much
 *  paint: where the roads meeting there say two, the more. */
enum class EDreamCityKeepClear : uint8
{
	/** No box. */
	None,

	/** Its two diagonals, an X across it. */
	Cross,

	/** A grid of lines across it at 45 degrees to its sides. */
	Grid,
};

struct FDreamCityJunction
{
	FDreamCityId Node;

	/** The paved face, counter-clockwise (positive signed area in X/Y terms). Empty where the node needs none:
	 *  a dead end, or a road carrying straight on at the same width. */
	TArray<FVector2D> Polygon;

	/** Ramps meeting a freeway they run along: the freeway carries straight on, cut at the node, and has no face; each ramp
	 *  is cut at its nose, where its kerb nearer the freeway meets the freeway's kerb, and paved from its nose by a taper
	 *  beside the freeway's kerb, counter-clockwise: on past the node as a lane of its own as wide as the ramp, AuxiliaryLength
	 *  along the freeway, then easing into its kerb over AuxiliaryTaper -- the lane a ramp merging on speeds up in, or one
	 *  leaving slows down in; or, where the freeway beyond has no room for that, as far as where the ramp's other kerb meets
	 *  the freeway's. */
	bool bMerge = false;
	TArray<TArray<FVector2D>> Tapers;

	/** The heights of each taper's corners, cm, one per corner: the freeway's where it lies, so that a taper lies level with
	 *  the freeway beside it whatever its grade (DreamCity::FitMerges, which also gives each taper a corner beside each of
	 *  the freeway's rows, so that it bends where the freeway's grade does). Empty until fitted. */
	TArray<TArray<double>> TaperHeights;

	/** How the face leans, cm up per cm along X and along Y, through its node's height at its node: on ground of the city's
	 *  own with the main road that runs straight on through it, or gently with the ground where none does; level elsewhere. */
	FVector2D Tilt = FVector2D::ZeroVector;

	/** One per input leg, in input order. */
	TArray<FDreamCityJunctionCut> Cuts;

	/** The kerb between each pair of neighbouring roads, counter-clockwise from one road's right cut end to the
	 *  next road's left cut end. Both ends are exactly the cuts' points, even where they coincide. */
	TArray<TArray<FVector2D>> Kerbs;

	/** Alongside each kerb, the street line behind its sidewalk -- where the lots begin -- from the one road's
	 *  StreetRight to the next road's StreetLeft: its corner where the two meet within the cuts, straight across
	 *  from cut to cut where they would meet beyond them. */
	TArray<TArray<FVector2D>> StreetLines;

	TArray<FDreamCityJunctionIssue> Issues;

	/** Its face is paved in colour: a road meeting it is of a class that says so (FDreamCityStreetClass::bJunctionPaving). Set
	 *  by the streets, not by shaping. */
	bool bPaved = false;

	/** The middle of its face is a box nobody stops in: a road meeting it is of a class that says so, the most any says
	 *  (FDreamCityStreetClass::KeepClear). Set by the streets, not by shaping. */
	EDreamCityKeepClear KeepClear = EDreamCityKeepClear::None;
};

/** Shapes one junction. A pure function of its input: legs in any order give the same face. */
DREAMCITYELEMENTS_API FDreamCityJunction ShapeJunction(const FDreamCityJunctionInput& Input);
