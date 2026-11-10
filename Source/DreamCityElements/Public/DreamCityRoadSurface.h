// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityJunction.h"

// A road's own surface between the junctions at its ends: the carriageway from cut to cut, the sidewalks either
// side out to the street lines, the crossings at its ends, a median, and the paint.
//
// Everything paved is a strip -- pairs of points abreast, from the road's start towards its end -- whose texture
// coordinates do not depend on where the road was cut: U is the distance along the centreline from the start node
// and V the distance right of the centreline, both in centimetres. A material tiles them at whatever size it
// likes, and a road re-cut by a moved junction keeps its texture where it was. Junction faces take their X and Y
// as texture coordinates instead, so no seam has to agree with any road's.
//
// Left and right are a driver's, from the start node towards the end, as in junction shaping. The strips' ends
// are the junctions' cut points exactly, so a road and the junctions it joins share their vertices.

/** How the line between a road's two directions is painted, where no median divides them. */
enum class EDreamCityCentreLine : uint8
{
	/** One white line, unbroken: the paint a road has unless its class says. */
	White,

	/** One yellow line: nobody overtakes across it. */
	Yellow,

	/** Two yellow lines side by side. */
	DoubleYellow,

	/** One white line broken into dashes: overtaking allowed. */
	Dashed,
};

/** How the lines between lanes going the same way are painted. */
enum class EDreamCityLaneLine : uint8
{
	/** Unbroken all along: the paint a road has unless its class says. */
	Solid,

	/** Broken into dashes, and unbroken over the last stretch before a stop line its lanes come to, where nobody changes lanes. */
	Dashed,
};

/** A yellow line along each kerb with no parking beside it: nobody parks or stands there. */
enum class EDreamCityNoParking : uint8
{
	/** No line: the paint a road has unless its class says. */
	None,

	/** Unbroken: nobody stops there at all. */
	Solid,

	/** Broken into dashes: nobody stays there long. */
	Dashed,
};

struct FDreamCityRoadProfile
{
	/** Centreline to kerb on each side, cm. */
	double LeftHalfWidth = 0;
	double RightHalfWidth = 0;

	/** Kerb to street line on each side, cm; 0 for none. */
	double LeftSidewalk = 0;
	double RightSidewalk = 0;

	/** Lanes travelling towards the end node, and towards the start node. A one-way road has none one way. */
	int32 ForwardLanes = 1;
	int32 BackwardLanes = 1;

	/** A raised strip on the centreline between the two directions, cm wide; 0 for a painted centre line. */
	double Median = 0;

	/** How wide a strip of the carriageway by each kerb cars park in, cm; 0 for none. Each lane beside it keeps 2 m at least. */
	double LeftParking = 0;
	double RightParking = 0;

	/** Traffic keeps to the right; false for the left. */
	bool bKeepRight = true;

	/** The lane by the kerb each way is for buses alone, where that way has two lanes or more. */
	bool bBusLanes = false;

	/** A crossing over the road every so far between the crossings at its ends, cm, each MidblockDepth deep; 0 for none. */
	double Midblock = 0;
	double MidblockDepth = 0;

	/** How its centre line and the lines between its lanes are painted. */
	EDreamCityCentreLine CentreLine = EDreamCityCentreLine::White;
	EDreamCityLaneLine LaneLine = EDreamCityLaneLine::Solid;

	/** By each kerb, outward of any parking: a shoulder this wide, a line along its inside, and a lane for bicycles this wide
	 *  inside that, painted, cm; 0 for none. With the parking they leave each lane 2 m. */
	double Shoulder = 0;
	double BikeLane = 0;

	/** Each lane coming to a crossing is painted with a diamond 38 m and 58 m before it, where there is room: a crossing ahead. */
	bool bDiamonds = false;

	/** Tactile paving on each sidewalk: a guiding strip this far in from the kerb, cm, and at each crossing tiles warning of it by
	 *  the kerb; 0 for none. */
	double Tactile = 0;

	/** A hump across the carriageway a little before each stop line, kerb to kerb: traffic slows coming out of the street. */
	bool bHumps = false;

	/** A yellow line along each kerb with no parking beside it, a little in from it, from crossing to crossing. */
	EDreamCityNoParking NoParking = EDreamCityNoParking::None;
};

/** One end of the road, where a junction cut it. */
struct FDreamCityRoadEnd
{
	/** The junction's cut of this road, as junction shaping gave it: seen from that junction's node. */
	FDreamCityJunctionCut Cut;

	/** Depth of the pedestrian crossing at this end, cm; 0 for none. The junction was shaped with the same. */
	double Crossing = 0;

	/** Traffic arriving at this end stops there: a stop line across its lanes. */
	bool bStop = false;
};

struct FDreamCityRoadSurfaceInput
{
	FDreamCityId SubEdge;

	/** From the start node to the end node, cm, heights kept. The strips lie flat across it. */
	TArray<FVector> Centerline;

	FDreamCityRoadProfile Profile;

	FDreamCityRoadEnd Start;
	FDreamCityRoadEnd End;

	/** Paint keeps this far from the crossings, cm. */
	double MarkingGap = 100.0;

	/** At a bend, an offset point moves out at most this many times its offset. */
	double MiterLimit = 4.0;

	/** A cut point further than this from where the centreline puts it is not snapped to, but reported, cm. */
	double SnapTolerance = 10.0;
};

/** Pairs of points abreast, from the road's start towards its end. */
struct FDreamCityRoadStrip
{
	TArray<FVector> Left;
	TArray<FVector> Right;

	/** U along the centreline from the start node, V right of the centreline, cm. */
	TArray<FVector2D> LeftUV;
	TArray<FVector2D> RightUV;

	bool IsEmpty() const { return Left.IsEmpty(); }
};

enum class EDreamCityRoadMarking : uint8
{
	/** Between the two directions, where no median divides them. */
	Centre,

	/** Between two lanes going the same way. */
	Lane,

	/** Across the lanes arriving at a junction. */
	Stop,

	/** Between the lanes and where cars park by the kerb. */
	Parking,

	/** Along the inside of a shoulder or a bicycle lane by the kerb. */
	Edge,

	/** A side of a diamond in the middle of a lane: a crossing ahead (FDreamCityRoadProfile::bDiamonds). */
	Diamond,

	/** Along a kerb, yellow: nobody parks there (FDreamCityRoadProfile::NoParking). */
	NoParking,
};

/** A line of paint; a broken line is a marking for each dash. */
struct FDreamCityRoadMarking
{
	EDreamCityRoadMarking Kind = EDreamCityRoadMarking::Lane;
	TArray<FVector> Points;

	/** Painted yellow, not white. */
	bool bYellow = false;
};

enum class EDreamCityRoadIssue : uint8
{
	/** The centreline has fewer than two distinct points. */
	Degenerate,

	/** The junctions' cuts meet or pass each other: no surface is left between them. */
	NoRoom,

	/** A junction's cut is not where the centreline puts it; the surface was not joined to it. */
	CutOffCentreline,
};

struct FDreamCityRoadIssue
{
	EDreamCityRoadIssue Kind = EDreamCityRoadIssue::NoRoom;
	FString Message;
};

/** One lane traffic drives along: the middle of it from cut to cut, the way traffic runs on it. */
struct FDreamCityRoadLane
{
	/** It runs towards the road's end node; otherwise towards its start. */
	bool bForward = true;

	/** Counted from the lane beside the middle of the road outwards -- on a one-way road, from the side traffic does not keep
	 *  to -- so a lane added at the kerb leaves the others' ordinals as they were. */
	int32 Ordinal = 0;

	/** cm. */
	double Width = 0;

	/** The way traffic runs, from the junction it leaves to the one it reaches; its ends on their cuts where the road was
	 *  joined to them. */
	TArray<FVector> Points;

	/** How far before its end traffic arriving stops -- the crossing there and the gap before it -- cm; -1 where it does not stop. */
	double StopBack = -1;

	/** For buses alone: the lane by the kerb, where the profile says so and its way has two lanes or more. */
	bool bBus = false;
};

struct FDreamCityRoadSurface
{
	FDreamCityId SubEdge;

	/** Every lane, the backward ones first, each way from the middle of the road outwards; the markings divide them. */
	TArray<FDreamCityRoadLane> Lanes;

	/** Kerb to kerb, cut to cut. */
	FDreamCityRoadStrip Carriageway;

	/** Street line to kerb, and kerb to street line; empty where there is no sidewalk. */
	FDreamCityRoadStrip LeftSidewalk;
	FDreamCityRoadStrip RightSidewalk;

	/** Kerb to kerb over each crossing's depth; empty where there is none. They lie on the carriageway. */
	FDreamCityRoadStrip StartCrossing;
	FDreamCityRoadStrip EndCrossing;

	/** Between the crossings, in pieces as the paint is, in order along the road; empty where there is none. It lies on the
	 *  carriageway. */
	TArray<FDreamCityRoadStrip> Median;

	/** Kerb to kerb over each crossing between its junctions, in order along it (FDreamCityRoadProfile::Midblock); the paint
	 *  -- its lines, the median, the bus and bicycle lanes -- stops short of each, and the parking runs on. */
	TArray<FDreamCityRoadStrip> MidCrossings;

	/** Kerb to lanes on each side, where cars park, between the crossings and as far from them as the paint keeps; empty
	 *  where there is none. They lie on the carriageway. */
	FDreamCityRoadStrip LeftParking;
	FDreamCityRoadStrip RightParking;

	/** The bus lanes, painted, between the crossings in pieces as the paint is, in order along the road; empty where there is
	 *  none. They lie on the carriageway. */
	TArray<FDreamCityRoadStrip> LeftBusLane;
	TArray<FDreamCityRoadStrip> RightBusLane;

	/** The lanes for bicycles by each kerb, inside any shoulder, painted between the crossings in pieces as the paint is, in
	 *  order along the road; empty where there is none. They lie on the carriageway. */
	TArray<FDreamCityRoadStrip> LeftBikeLane;
	TArray<FDreamCityRoadStrip> RightBikeLane;

	/** The tactile paving on each sidewalk (FDreamCityRoadProfile::Tactile): the guiding strip along it from crossing to crossing,
	 *  at each crossing the tiles warning of it by the kerb, as wide as the crossing, and a guiding piece between them. They lie
	 *  on the sidewalk, the strips' heights the carriageway's. */
	TArray<FDreamCityRoadStrip> LeftTactile;
	TArray<FDreamCityRoadStrip> RightTactile;

	/** The humps across the carriageway before its stop lines (FDreamCityRoadProfile::bHumps), each from kerb to kerb and as deep
	 *  as a hump, its heights the carriageway's. */
	TArray<FDreamCityRoadStrip> Humps;

	TArray<FDreamCityRoadMarking> Markings;

	TArray<FDreamCityRoadIssue> Issues;

	/** On a raised road, how far apart its piers stand, from its class; 0 for none, and on the ground. */
	double PierSpacing = 0;

	/** A way for people on foot alone: its carriageway is paving, in steps where it climbs steeply; it has no lanes and no
	 *  paint, and people walk along its middle. */
	bool bFoot = false;

	/** Its lanes turning across the oncoming are painted with guide lines through the junctions they come into
	 *  (FDreamCityStreetClass::bGuides). */
	bool bGuides = false;

	/** What no traffic crosses of the faces of the junctions it comes into is hatched (FDreamCityStreetClass::bChannelize). */
	bool bChannelize = false;

	/** A way on foot that carries people up it, an escalator: how fast, cm/s; 0 for one they walk. Paved in steps as a stair
	 *  is; its sides its profile's, no parapet (FDreamCityStreetClass::Moving). */
	double Moving = 0;

	/** Each of the strips it is made of, once: what is raised or set on the ground where the road is, so that nothing laid on
	 *  it is left where it was. Its lines and lanes are not strips. */
	template <typename FVisit>
	void ForEachStrip(FVisit&& Visit)
	{
		EachStrip(*this, Visit);
	}

	template <typename FVisit>
	void ForEachStrip(FVisit&& Visit) const
	{
		EachStrip(*this, Visit);
	}

private:
	template <typename FSurface, typename FVisit>
	static void EachStrip(FSurface& Surface, FVisit& Visit)
	{
		for (auto* Strip : { &Surface.Carriageway, &Surface.LeftSidewalk, &Surface.RightSidewalk, &Surface.StartCrossing, &Surface.EndCrossing,
			&Surface.LeftParking, &Surface.RightParking })
		{
			Visit(*Strip);
		}
		for (auto* Strips : { &Surface.Median, &Surface.MidCrossings, &Surface.LeftBusLane, &Surface.RightBusLane, &Surface.LeftBikeLane,
			&Surface.RightBikeLane, &Surface.LeftTactile, &Surface.RightTactile, &Surface.Humps })
		{
			for (auto& Strip : *Strips)
			{
				Visit(Strip);
			}
		}
	}
};

/** Builds one road's surface. A pure function of its input. */
DREAMCITYELEMENTS_API FDreamCityRoadSurface BuildRoadSurface(const FDreamCityRoadSurfaceInput& Input);
