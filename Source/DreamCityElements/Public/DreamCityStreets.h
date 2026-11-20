// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityDiagnostic.h"
#include "DreamCityJunction.h"
#include "DreamCityLayoutTypes.h"
#include "DreamCityRoadSurface.h"

struct FDreamCityBlock;
struct FDreamCityIdentityRecord;
struct FDreamCityNetwork;

// The streets of a network: every node's junction shaped from the roads that meet there, and every road's surface
// between its two junctions. Widths and sidewalks come from the network; what a road class adds -- lanes, a median,
// how round its corners are, how deep its crossings -- comes from the settings.
//
// A road's length is shared between the junctions at its ends: each first asks for what its corners and its
// crossing need; where both fit, each gets what it asked for, and where they do not, the road is shared in
// proportion and the overlap reported -- those junctions belong merged, or moved apart.

/** What a road class adds to the widths the network carries. */
struct FDreamCityStreetClass
{
	int32 ForwardLanes = 1;
	int32 BackwardLanes = 1;

	/** cm wide; 0 for a painted centre line. */
	double Median = 0;

	/** Kerb fillet radius at this class's corners, cm. */
	double CornerRadius = 600;

	/** Depth of the pedestrian crossing where this class meets a junction of three roads or more, cm. */
	double CrossingDepth = 300;

	/** How far apart the piers of a raised road of this class stand along it, cm at most; 0 for none (DreamCityViaducts.h). */
	double PierSpacing = 3000;

	/** How wide a strip by each kerb cars park in, cm: the carriageway's, its lanes beside it; 0 for none. */
	double Parking = 0;

	/** Higher is more important. Merged junctions stand where their most important roads met. */
	int32 Rank = 1;

	/** A controlled-access road, a freeway: no lights where it runs and nobody crossing it on foot, and a road that meets it
	 *  only merges onto it or leaves it on the kerb's side (Roads.md, What moves along the streets). */
	bool bControlled = false;

	/** A way for people on foot alone: no lanes and no paint, its carriageway paved and walked along its middle, in steps
	 *  where it climbs steeply (Roads.md, A pedestrian way). */
	bool bFoot = false;

	/** The lane by the kerb each way is for buses alone, where that way has two lanes or more (Traffic.md, Bus lanes). */
	bool bBusLane = false;

	/** Its lanes turning across the oncoming are painted with guide lines through the junctions they come into
	 *  (DreamCityGuides.h; Roads.md, Guide lines). */
	bool bGuides = false;

	/** How far apart the crossings over its roads away from their junctions are, cm: one every so far between the crossings at
	 *  its ends, where there is room; 0 for none (Roads.md, Crossings between junctions). */
	double Midblock = 0;

	/** How its traffic comes into a junction (DreamCity::JunctionRules). */
	EDreamCityControl Control = EDreamCityControl::Auto;

	/** Its traffic's speed limit, km/h; 0 takes the limit of its Rank. */
	double Speed = 0;

	/** A way on foot that carries people up it, an escalator: how fast, cm/s; 0 for a way they walk. People stand on it,
	 *  going up it only (Transit.md, Stations' escalators). */
	double Moving = 0;

	/** How its centre line and the lines between its lanes are painted (Roads.md, The paint). */
	EDreamCityCentreLine CentreLine = EDreamCityCentreLine::White;
	EDreamCityLaneLine LaneLine = EDreamCityLaneLine::Solid;

	/** A shoulder by each kerb this wide, a line along its inside, and a lane for bicycles inside that this wide, cm: the
	 *  carriageway's, its lanes beside them; 0 for none (Roads.md, The paint). */
	double Shoulder = 0;
	double BikeLane = 0;

	/** Each lane coming to a crossing is painted with a diamond 38 m and 58 m before it, where there is room (Roads.md, The paint). */
	bool bDiamonds = false;

	/** The faces of the junctions its roads come into are paved in colour (Roads.md, The paint). */
	bool bJunctionPaving = false;

	/** What no traffic crosses of the faces of the junctions its roads come into is hatched (Roads.md, Hatched zones). */
	bool bChannelize = false;

	/** Tactile paving on its sidewalks: a guiding strip this far in from the kerb, cm, and tiles warning of each crossing by it; 0 for
	 *  none (Roads.md, Tactile paving). */
	double Tactile = 0;

	/** A hump across its carriageway a little before each stop line (Roads.md, The paint). */
	bool bHumps = false;

	/** Traffic coming into a junction of three roads or more by its roads is shown which way leads where, on a sign a corner
	 *  profile stands before the junction (corner.first_directions; Grammar.md, Direction signs). */
	bool bDirections = false;

	/** A yellow line along each kerb of its roads with no parking beside it (Roads.md, The paint). */
	EDreamCityNoParking NoParking = EDreamCityNoParking::None;

	/** The middle of the junctions of three roads or more its roads come into is a box nobody stops in, painted in yellow
	 *  (Roads.md, Hatched zones). */
	EDreamCityKeepClear KeepClear = EDreamCityKeepClear::None;

	/** A row of short posts stands along the kerb round the corners of the junctions of three roads or more its roads come
	 *  into, where a corner profile says so by corner.posts (Grammar.md, Corner profiles). */
	bool bCornerPosts = false;
};

struct FDreamCityStreetSettings
{
	/** By road class; a class not listed uses Default. */
	TMap<FName, FDreamCityStreetClass> Classes;
	FDreamCityStreetClass Default;

	bool bKeepRight = true;

	/** How high a kerb stands above the carriageway, cm (FDreamCityStreets::Kerb). */
	double Kerb = 0;

	const FDreamCityStreetClass& ClassOf(FName Class) const
	{
		const FDreamCityStreetClass* Found = Classes.Find(Class);
		return Found ? *Found : Default;
	}
};

struct DREAMCITYELEMENTS_API FDreamCityStreets
{
	/** One per network node, in the network's order. Legs are the node's road links in their order; links along
	 *  the city boundary, which is no road, are left out. */
	TArray<FDreamCityJunction> Junctions;

	/** For each junction, the network link each of its legs is. */
	TArray<TArray<int32>> LegLinks;

	/** For each junction, where its node stands. */
	TArray<FVector2D> NodeCenters;

	/** One per sub-edge, in the network's order; empty for the city boundary. */
	TArray<FDreamCityRoadSurface> Roads;

	/** One per sub-edge: how much more of it, cm, the junctions at its two ends asked for than it has (DCT5201); 0 where they fit. */
	TArray<double> Overlaps;

	/** One per sub-edge: how much of it, cm, the junctions at its two ends leave over -- its length less what they ask of it,
	 *  less than 0 where they overlap; 0 for the boundary. */
	TArray<double> Spare;

	/**
	 * How high a kerb stands above the carriageway, cm. A road's strips and a junction's face and kerbs lie at the
	 * carriageway's height; a sidewalk -- a road's, or round a junction's corner -- stands Kerb above it, as does a block
	 * whose roads have sidewalks, with what lies in it: its land, its lots, its alleys, plazas and parks. Where the
	 * carriageway meets what stands above it, a kerb's face. 0: flush from wall to wall.
	 */
	double Kerb = 0;

	/** How high a road's sidewalk on one side stands above its carriageway: Kerb where it has one, else 0. */
	double KerbOf(int32 SubEdge, bool bRight) const;

	/** How high a block stands above its roads: Kerb where a road round it has a sidewalk on its side, else 0. */
	double BlockKerb(const FDreamCityBlock& Block) const;

	/** How high the sidewalks round a node's corners stand above its face: Kerb, but where ways for people on foot alone
	 *  meet, whose face is paved as they are. */
	double CornerKerb(const FDreamCityNetwork& Network, int32 Node) const;

	TArray<FDreamCityDiagnostic> Diagnostics;

	/** Everything paved or walked on at a node: its face, as a fan of pieces round the node, and the sidewalk
	 *  round each of its corners, each counter-clockwise. The pieces overlap; their union is the surface. */
	TArray<TArray<FVector2D>> NodeSurface(int32 Node) const;

	/** NodeSurface's pieces at their heights: a face's on its plane through Z, its node's height (FaceHeight); a taper's
	 *  corners at the freeway's. */
	TArray<TArray<FVector>> NodeRings(int32 Node, double Z) const;

	/** The height of a node's face at a point: on the plane through Z, its node's height, at the node, leaning by its Tilt. */
	double FaceHeight(int32 Node, double Z, const FVector2D& Point) const;

	/** Everything paved or walked on along a sub-edge between its junctions: the carriageway and its sidewalks,
	 *  each counter-clockwise. */
	TArray<TArray<FVector2D>> RoadSurface(int32 SubEdge) const;
};

/**
 * Two roads that do not meet lying on each other on one layer (DCT5209): a road's sidewalk or carriageway on another's
 * carriageway, or on the face of a junction it does not end at -- a road laid too near beside another, a road ending in
 * another's carriageway with no junction there.
 */
struct FDreamCityRoadsOverlap
{
	/** The road, by its sub-edge; the other, by its sub-edge, or INDEX_NONE where the road lies on a junction's face. */
	int32 Road = INDEX_NONE;
	int32 Other = INDEX_NONE;

	/** The junction, by its node, whose face the road lies on; INDEX_NONE where it lies on another road. */
	int32 Node = INDEX_NONE;

	/** How much of a carriageway or a face lies under what should not be on it, cm2: of two roads, each one's carriageway
	 *  under the other's carriageway and sidewalks, what of their carriageways lies under both counted once. */
	double Area = 0;

	/** About where: the middle of the largest piece of it. */
	FVector2D At = FVector2D::ZeroVector;
};

namespace DreamCity
{
	/** Shapes every junction and every road of the network. A pure function of its inputs. */
	DREAMCITYELEMENTS_API FDreamCityStreets ShapeStreets(const FDreamCityNetwork& Network, const FDreamCityStreetSettings& Settings);

	/**
	 * Where ramps meet a freeway (FDreamCityJunction::bMerge): brings each ramp to the freeway's height at its nose, easing
	 * back to its own by its far end -- its surface, its paint and its lanes with it -- and sets the tapers' corners at the
	 * freeway's heights where they lie. A ramp's heights are drawn from its far end to the node, and its nose lies far short of
	 * the node, so without it the ramp meets the freeway below it or above. ShapeStreets runs it; run it again whenever the
	 * roads' heights change after.
	 */
	DREAMCITYELEMENTS_API void FitMerges(const FDreamCityNetwork& Network, FDreamCityStreets& Streets);

	/**
	 * Where a raised or sunken road meets a junction, brings it to the junction face's height where it is cut, easing back to
	 * its own by its far end -- its surface, its paint and its lanes with it. A road's heights run to its node, but it is cut
	 * short of it, the more so the more sharply it meets the others: a ramp coming down to a street was still metres up where
	 * the junction began, and the face and its corners were graded steeply up to meet it. Roads on the ground meet their
	 * faces as their ground sets them; a merge's ramps meet their freeway as FitMerges brings them. ShapeStreets runs it; run
	 * it again whenever the heights change after.
	 */
	DREAMCITYELEMENTS_API void FitLandings(const FDreamCityNetwork& Network, FDreamCityStreets& Streets);

	/**
	 * Merges junctions too near each other to be shaped apart, as PlanJunctionMerges plans: each group becomes one
	 * node at the group's centre, H(Node, {every parent edge meeting there}); the roads between its members go, and
	 * the roads that reached them now end at it, renamed by their new ends. Overlaps that may not be merged are
	 * reported. Returns how many junctions were made; the identities made are added to OutIdentities.
	 */
	DREAMCITYELEMENTS_API int32 MergeNearJunctions(FDreamCityNetwork& Network, const FDreamCityStreetSettings& Settings, bool bRecordRecipes,
		TArray<FDreamCityDiagnostic>& OutDiagnostics, TArray<FDreamCityIdentityRecord>& OutIdentities);

	/**
	 * The sub-edges a fill laid whose leaving out clears the overlaps that MergeNearJunctions would be refused: for each
	 * pair of junctions that need more of the road between them than it has, by more than Slack, and may not be merged,
	 * one road at either end -- the road between them if a fill laid it, else the lowest class there, the one that meets
	 * the road between them at the sharpest angle, the shorter, the larger identity. Where one road serves a pair, its
	 * neighbours' pairs are left to the next round. So too two roads ending on the town's edge, where no junction is shaped
	 * nor merged, nearer than they take of it: each its half width and sidewalk over the sine of the angle it meets it at,
	 * where it leans toward the other, else its half width and sidewalk. Roads drawn by hand are never named. Indices into
	 * the network's sub-edges, ascending.
	 */
	DREAMCITYELEMENTS_API TArray<int32> JunctionsToPart(const FDreamCityNetwork& Network, const FDreamCityStreetSettings& Settings, double Slack);

	/** What the junction at Node asks of each of its roads, with the crossing, by sub-edge: as ShapeStreets asks, before any
	 *  road is aimed -- what JunctionsToPart and the merging of junctions measure. */
	DREAMCITYELEMENTS_API TMap<int32, double> JunctionAsks(const FDreamCityNetwork& Network, const FDreamCityStreetSettings& Settings, int32 Node);

	/** A road of a class as it runs through or into a junction: its class, its width and its sidewalk, cm. */
	struct FDreamCityJunctionRoad
	{
		FName Class;
		double Width = 0;
		double Sidewalk = 0;
	};

	/**
	 * How much of Through a junction where Joining meets it takes from it, cm -- the cut its shape makes on Through, and the
	 * crossing beyond it -- the more of the two ways along Through: what two junctions on one road ask of the road between
	 * them, as JunctionsToPart and the merging of junctions measure it (JunctionAsks), of a junction not yet made. Joining
	 * leaves the junction along Way, Through along Along and against it; the junction is shaped as the streets would shape it.
	 */
	DREAMCITYELEMENTS_API double JunctionNeed(const FDreamCityStreetSettings& Settings, const FDreamCityJunctionRoad& Through, const FVector2D& Along,
		const FDreamCityJunctionRoad& Joining, const FVector2D& Way);

	/**
	 * The same for the overlaps ShapeStreets found (FDreamCityStreets::Overlaps): where a road's junctions ask more of it than it
	 * has, by more than Slack, once they are merged and every road is aimed, the road a fill laid that JunctionsToPart would name
	 * for that pair.
	 */
	DREAMCITYELEMENTS_API TArray<int32> OverlapsToPart(const FDreamCityNetwork& Network, const FDreamCityStreetSettings& Settings, const FDreamCityStreets& Streets, double Slack);

	/** Less than this of a carriageway or a face under what should not be on it, cm2, is the arithmetic's: a square metre. */
	inline constexpr double RoadsOverlapLeast = 10000.0;

	/** Where two roads that do not meet lie on each other, RoadsOverlapLeast and more of it, as the streets are shaped: by
	 *  road, then the other road, then the junction. */
	DREAMCITYELEMENTS_API TArray<FDreamCityRoadsOverlap> RoadsLyingOnEachOther(const FDreamCityNetwork& Network, const FDreamCityStreets& Streets);

	/** Says each of RoadsLyingOnEachOther as DCT5209, a warning: the two roads, or the road and the junction, how much and
	 *  about where. */
	DREAMCITYELEMENTS_API void SayRoadsLyingOnEachOther(const FDreamCityNetwork& Network, const FDreamCityStreets& Streets, TArray<FDreamCityDiagnostic>& OutDiagnostics);
}
