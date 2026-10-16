// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityTransit.h"

// The trains on a city's rail lines, as a timetable: where each one is is a function of the time and nothing else, so it is
// the same in a test as in a game, the same every time for the same seed, and costs nothing to ask of a train no one sees.
// On a loop trains go round, one way on each track; on an open line they go to its end and back, coming back on the other
// track, or on the same one where there is only one. They stop at every station, and at the ends of an open line, for as
// long as Dwell says, and go between at the line's speed, speeding up and slowing down as they can.

/** How the trains run. */
struct FDreamCityTrainSettings
{
	/** cm/s². */
	double Acceleration = 100.0;
	double Braking = 100.0;

	/** How long a train stands at a station, s; and how long, about, between one train and the next, s. */
	double Dwell = 25.0;
	double Headway = 240.0;

	/** Its cars: how many, how long each and the gap between two, cm. */
	int32 Cars = 4;
	double CarLength = 1800.0;
	double CarGap = 100.0;

	double TrainLength() const
	{
		return FMath::Max(Cars, 1) * CarLength + FMath::Max(Cars - 1, 0) * CarGap;
	}
};

/** Where a train is at a moment: its front's distance along its line's middle, which way it goes along it, on which track,
 *  how fast, and the station it stands at, if any. */
struct FDreamCityTrainPlace
{
	double Along = 0.0;
	int32 Direction = 1;
	int32 Track = 0;
	double Speed = 0.0;
	int32 Station = INDEX_NONE;
};

/** The trains of one line. */
class DREAMCITYTRAFFIC_API FDreamCityTrainLine
{
public:
	FDreamCityTrainLine(const FDreamCityTransit& Transit, int32 Line, const FDreamCityTrainSettings& InSettings, uint64 Seed);

	int32 NumTrains() const;

	/** Where a train is at Time, s. */
	FDreamCityTrainPlace PlaceOf(int32 Train, double Time) const;

	/** Where a train's car stands at Time: its middle on its track at the rails' top, facing the way the train goes. */
	FTransform CarAt(int32 Train, int32 Car, double Time) const;

	/** How long one train takes to come round to where it was, s. */
	double CycleOf(int32 Train) const;

	const FDreamCityRail& GetLine() const
	{
		return Line;
	}

	const FDreamCityTrainSettings& GetSettings() const
	{
		return Settings;
	}

private:
	/** One way between two stops: from where the train's front leaves to where it stops, on a track, going one way, and how
	 *  long it stands there. */
	struct FLeg
	{
		double From = 0.0;
		double To = 0.0;
		int32 Direction = 1;
		int32 Track = 0;
		double Run = 0.0;
		double Dwell = 0.0;
		int32 Station = INDEX_NONE;
	};

	/** What trains go round and round: its legs, how long once round, how many trains are on it, and how far into the round
	 *  the first one is at time 0. */
	struct FRound
	{
		TArray<FLeg> Legs;
		double Cycle = 0.0;
		int32 Trains = 0;
		double Offset = 0.0;
		/** Round a loop with no station, at speed all the way. */
		bool bCruise = false;
	};

	/** How long a leg of Distance takes, s; and how far along it the train is after Elapsed, cm, and how fast it goes. */
	double RunTime(double Distance) const;
	double Covered(double Distance, double Elapsed, double& OutSpeed) const;

	/** The round and the train on it that a train is. */
	bool Locate(int32 Train, int32& OutRound, int32& OutIndex) const;

	FDreamCityRail Line;
	double Length = 0.0;
	FDreamCityTrainSettings Settings;
	TArray<FRound> Rounds;
};
