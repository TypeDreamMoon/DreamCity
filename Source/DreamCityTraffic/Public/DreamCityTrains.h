// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityTransit.h"

// The trains on a city's rail lines, as a timetable: where each one is is a function of the time and nothing else, so it is
// the same in a test as in a game, the same every time for the same seed, and costs nothing to ask of a train no one sees.
// A train held, slowed or stopped falls behind its timetable (FDreamCityTrainRuns): where it is is then where its timetable
// has it at a time of its own, behind the clock by how late it is.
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

	/** How far along its round a train is at Time, cm, from where the round starts; its round, whose trains follow one
	 *  another, and how long the round is, cm. */
	double RouteAt(int32 Train, double Time, int32* OutRound = nullptr, double* OutLength = nullptr) const;

	/** How long more a train stands at the station it stands at at Time, s; 0 between stations. */
	double DwellLeft(int32 Train, double Time) const;

	const FDreamCityRail& GetLine() const
	{
		return Line;
	}

	const FDreamCityTrainSettings& GetSettings() const
	{
		return Settings;
	}

	/** Where a train standing still at Station -- of Transit's, on this line -- on Track would stand: its middle at the
	 *  station's, as the timetable stops it, facing the way trains go on that track. False where the station is not of this
	 *  line, the line has no such track, or it is too short for a train. */
	bool StandingPlace(const FDreamCityTransit& Transit, int32 Station, int32 Track, FDreamCityTrainPlace& OutPlace) const;

	/** Stands the line's trains still from now on, one at each of Places: what PlaceOf gives of them at any time, none of its
	 *  timetable's left. */
	void Stand(TArray<FDreamCityTrainPlace> Places);

	bool IsStanding() const
	{
		return bStanding;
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

	/** How far into its round a train is at Time, s. */
	double RoundTime(const FRound& Round, int32 Index, double Time) const;

	/** How long a leg runs, cm. */
	double DistanceOf(const FLeg& Leg) const;

	FDreamCityRail Line;
	double Length = 0.0;
	FDreamCityTrainSettings Settings;
	TArray<FRound> Rounds;

	/** The trains standing still, where Stand put them. */
	TArray<FDreamCityTrainPlace> Standing;
	bool bStanding = false;
};

/** What a train is told, over its timetable: by its behaviour, say. */
struct FDreamCityTrainOrders
{
	/** It stands at the station it stands at, or at the next it comes to, until told otherwise. */
	bool bHold = false;

	/** It stops where it is, as soon as it can, and stands. */
	bool bHalt = false;

	/** Between stations it goes this share of its timetable's speed. */
	double SlowFactor = 1.0;

	bool operator==(const FDreamCityTrainOrders& Other) const = default;
};

/** What a train does at a station it comes to: stands ExtraDwell longer than its timetable says, s, or does not stand. */
struct FDreamCityStationStop
{
	double ExtraDwell = 0.0;
	bool bSkip = false;
};

/** A train as it runs: its line and which of the line's trains it is, how late it is, how fast it goes through its timetable
 *  -- 1 on time, 0 standing --, how long it is still held at its station, and what it is told. */
struct FDreamCityTrainRun
{
	int32 Line = INDEX_NONE;
	int32 Train = INDEX_NONE;

	/** s behind its timetable, as of the last step; below 0, ahead of it. */
	double Delay = 0.0;

	double Rate = 1.0;
	double HeldFor = 0.0;
	FDreamCityTrainOrders Orders;
};

/**
 * The trains of a city's lines as they run, by Number -- over every line's trains, in order -- a fixed step at a time. Each
 * goes by its timetable but for what it is told: held at a station, slowed, stopped where it is, standing longer at a station
 * or not at all. A train late keeps its distance from the one ahead of it on its round: slowing as it comes within the
 * distance it would brake in, standing MinGap behind it. A train told nothing is on its timetable to the instant; the same
 * steps make the same trains.
 */
class DREAMCITYTRAFFIC_API FDreamCityTrainRuns
{
public:
	/** The least gap a train keeps behind the one ahead, cm; and how long it takes to come to a stand from its timetable's
	 *  speed, or up to it again, s. */
	static constexpr double MinGap = 3000.0;
	static constexpr double RampTime = 6.0;

	/** Every train of Lines on its timetable at Time, told nothing. */
	void Reset(TConstArrayView<FDreamCityTrainLine> Lines, double Time);

	/** One step of DeltaSeconds. Arrive is asked, for each train come to a station, what it does there: by its Number and
	 *  the station. */
	void Step(TConstArrayView<FDreamCityTrainLine> Lines, double DeltaSeconds, TFunctionRef<FDreamCityStationStop(int32 Number, int32 Station)> Arrive);

	/** A train's own time on its timetable when the clock is at Time, between one step and the next. */
	double TimetableOf(int32 Number, double Time) const;

	/** How late a train is when the clock is at Time, s. */
	double DelayOf(int32 Number, double Time) const
	{
		return Time - TimetableOf(Number, Time);
	}

	/** Tells a train, from the next step on. False when there is none of that Number. */
	bool SetOrders(int32 Number, const FDreamCityTrainOrders& Orders);

	/** Puts a train Delay behind its timetable, going through it at Rate: one taken back from a save. */
	bool SetRun(int32 Number, double Delay, double Rate);

	int32 Num() const
	{
		return Runs.Num();
	}

	const FDreamCityTrainRun& operator[](const int32 Number) const
	{
		return Runs[Number];
	}

	/** The clock's time at the last step, s. */
	double GetStepTime() const
	{
		return StepTime;
	}

private:
	TArray<FDreamCityTrainRun> Runs;
	double StepTime = 0.0;
};
