// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class FDreamCityLaneGraph;
class FDreamCityWalkGraph;
struct FDreamCityTraffic;

/** Where a crossing's people and a track's traffic meet: how far along the track, and how far over the crossing from its
 *  Start, cm. */
struct FDreamCityConflict
{
	int32 Track = INDEX_NONE;
	double AlongTrack = 0;
	double AlongCrossing = 0;
};

/** A crossing over a road at a junction, or a way over one away from its crossings, and the traffic that goes over it. */
struct FDreamCityCrossing
{
	/** Its walk edge. */
	int32 Edge = INDEX_NONE;

	/**
	 * The junction it is at, and the junction at the other end of the road it crosses: indices into the network's nodes.
	 * Where the junction has lights, the road's -- the lanes coming in from Road -- are the ones its people wait for. None for
	 * a way over the road away from its crossings.
	 */
	int32 Node = INDEX_NONE;
	int32 Road = INDEX_NONE;

	/** Every track that goes over it, by track: the road's lanes, and the movements through the junction that do. */
	TArray<FDreamCityConflict> Conflicts;

	/** How many of them are lanes. */
	int32 Lanes = 0;
};

/** A stretch of a track, From to To cm along it. */
struct FDreamCityTrackSpan
{
	int32 Track = INDEX_NONE;
	double From = 0.0;
	double To = 0.0;
};

/**
 * A city's crossings and the traffic over each, by walk edge: where people wait for the lights, and where the traffic must
 * wait for people -- on the ways over the roads away from their crossings too. Built once for a baked city's graphs and only
 * read after: share it.
 */
class DREAMCITYAGENTS_API FDreamCityCrossings
{
public:
	FDreamCityCrossings(const FDreamCityTraffic& Traffic, const FDreamCityLaneGraph& Lanes, const FDreamCityWalkGraph& Walks);

	FDreamCityCrossings(const FDreamCityCrossings&) = delete;
	FDreamCityCrossings& operator=(const FDreamCityCrossings&) = delete;

	/** In walk edge order: the crossings, then the ways over the roads away from them. */
	const TArray<FDreamCityCrossing>& GetCrossings() const
	{
		return Crossings;
	}

	/** The crossing walk edge Edge is; null when it is none. */
	const FDreamCityCrossing* Find(int32 Edge) const;

	/** A crossing's place on a track, which the traffic keeps clear of while anyone is on it, reaches this far beyond the
	 *  crossing's edges, cm. */
	static constexpr double Spill = 50.0;

	/**
	 * Each crossing's place on each track that goes over it -- a crossing at a junction, not a way over the road away from
	 * one -- as wide as the crossing and Spill beyond either edge: where no vehicle stops, so that people may cross (Traffic.md,
	 * Driving). Walks is the walk graph these were made from.
	 */
	TArray<FDreamCityTrackSpan> KeepClear(const FDreamCityWalkGraph& Walks) const;

private:
	TArray<FDreamCityCrossing> Crossings;

	/** By walk edge, its crossing's index, or INDEX_NONE. */
	TArray<int32> OfEdge;
};
