// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityTrains.h"

#include "Algo/Reverse.h"
#include "DreamCityRandom.h"

namespace DreamCityTrainsPrivate
{
	/** At an open line's ends a train stops with its front this far short of the end, cm. */
	constexpr double EndMargin = 200.0;

	/** Stops closer than this are one, cm. */
	constexpr double SameStop = 1.0;

	/** Along a loop of Length, how far from From to To going the way Direction says. */
	double AheadOnLoop(const double From, const double To, const int32 Direction, const double Length)
	{
		const double Ahead = Direction > 0 ? To - From : From - To;
		const double Wrapped = FMath::Fmod(FMath::Fmod(Ahead, Length) + Length, Length);
		return Wrapped < SameStop ? Length : Wrapped;
	}
}

FDreamCityTrainLine::FDreamCityTrainLine(const FDreamCityTransit& Transit, const int32 LineIndex, const FDreamCityTrainSettings& InSettings, const uint64 Seed)
	: Settings(InSettings)
{
	using namespace DreamCityTrainsPrivate;
	if (!Transit.Lines.IsValidIndex(LineIndex))
	{
		return;
	}
	Line = Transit.Lines[LineIndex];
	Length = DreamCity::Transit::LengthOf(Line);
	const double Train = Settings.TrainLength();
	if (Length <= Train + 2.0 * EndMargin || Line.Speed <= 0.0f)
	{
		return;
	}

	// The stations' middles along the line, from its start.
	TArray<TPair<double, int32>> Stations;
	for (int32 Index = 0; Index < Transit.Stations.Num(); ++Index)
	{
		if (Transit.Stations[Index].Line == LineIndex)
		{
			Stations.Emplace(Transit.Stations[Index].Along, Index);
		}
	}
	Stations.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key != B.Key ? A.Key < B.Key : A.Value < B.Value; });

	const int32 Forward = DreamCity::Transit::ForwardTrack(Transit, Line);
	const int32 Backward = Line.Tracks > 1 ? 1 - Forward : Forward;
	FDreamCityRandom Random(DreamCity::SeedFor(Seed, Line.Id));
	const auto Finish = [this, &Random](FRound& Round, const bool bOneTrain)
	{
		Round.Cycle = 0.0;
		for (const FLeg& Leg : Round.Legs)
		{
			Round.Cycle += Leg.Run + Leg.Dwell;
		}
		Round.Trains = Round.Cycle <= 0.0 ? 0 : bOneTrain ? 1 : FMath::Max(1, FMath::RoundToInt32(Round.Cycle / FMath::Max(Settings.Headway, 1.0)));
		Round.Offset = Random.Fraction() * Round.Cycle;
		if (Round.Trains > 0)
		{
			Rounds.Add(MoveTemp(Round));
		}
	};

	if (Line.bLoop)
	{
		// Round the loop, a way on each track: stopping with the train's middle at each station's.
		for (const int32 Way : { 1, -1 })
		{
			if (Way < 0 && Line.Tracks < 2)
			{
				break;
			}
			FRound Round;
			const int32 Track = Way > 0 ? Forward : Backward;
			if (Stations.IsEmpty())
			{
				Round.bCruise = true;
				Round.Legs.Add({ 0.0, Length, Way, Track, Length / Line.Speed, 0.0, INDEX_NONE });
				Finish(Round, false);
				continue;
			}
			TArray<TPair<double, int32>> Fronts;
			for (const TPair<double, int32>& Station : Stations)
			{
				Fronts.Emplace(FMath::Fmod(FMath::Fmod(Station.Key + Way * Train * 0.5, Length) + Length, Length), Station.Value);
			}
			if (Way < 0)
			{
				Algo::Reverse(Fronts);
			}
			for (int32 Index = 0; Index < Fronts.Num(); ++Index)
			{
				const TPair<double, int32>& From = Fronts[Index];
				const TPair<double, int32>& To = Fronts[(Index + 1) % Fronts.Num()];
				const double Distance = AheadOnLoop(From.Key, To.Key, Way, Length);
				Round.Legs.Add({ From.Key, To.Key, Way, Track, RunTime(Distance), Settings.Dwell, To.Value });
			}
			Finish(Round, false);
		}
		return;
	}

	// An open line: to its end, stopping at each station, then back on the other track, stopping at each again; at each end
	// the train's back is its front from then on.
	const double Start = EndMargin;
	const double End = Length - EndMargin;
	TArray<TPair<double, int32>> Ahead;
	TArray<TPair<double, int32>> Back;
	for (const TPair<double, int32>& Station : Stations)
	{
		Ahead.Emplace(FMath::Clamp(Station.Key + Train * 0.5, Start + Train, End), Station.Value);
		Back.Emplace(FMath::Clamp(Station.Key - Train * 0.5, Start, End - Train), Station.Value);
	}
	Algo::Reverse(Back);
	// Where the trains stop, the ends among them; a station at an end stops them there.
	const auto Stops = [](TArray<TPair<double, int32>>& Along, const double Last)
	{
		if (Along.IsEmpty() || FMath::Abs(Along.Last().Key - Last) > SameStop)
		{
			Along.Emplace(Last, INDEX_NONE);
		}
	};
	Stops(Ahead, End);
	Stops(Back, Start);
	FRound Round;
	const auto Pass = [&](const double Leave, const TArray<TPair<double, int32>>& Along, const int32 Way, const int32 Track)
	{
		double From = Leave;
		for (const TPair<double, int32>& Stop : Along)
		{
			const double Distance = (Stop.Key - From) * Way;
			if (Distance < SameStop)
			{
				continue;
			}
			Round.Legs.Add({ From, Stop.Key, Way, Track, RunTime(Distance), Settings.Dwell, Stop.Value });
			From = Stop.Key;
		}
	};
	Pass(Start + Train, Ahead, 1, Forward);
	Pass(End - Train, Back, -1, Backward);
	// With one track, one train shuttles; with two, as many as the headway asks, each on its own way at a time.
	Finish(Round, Line.Tracks < 2);
}

double FDreamCityTrainLine::RunTime(const double Distance) const
{
	const double Speed = FMath::Max(double(Line.Speed), 1.0);
	const double A = FMath::Max(Settings.Acceleration, 1.0);
	const double B = FMath::Max(Settings.Braking, 1.0);
	const double SpeedingUp = Speed * Speed / (2.0 * A);
	const double SlowingDown = Speed * Speed / (2.0 * B);
	if (SpeedingUp + SlowingDown <= Distance)
	{
		return Speed / A + Speed / B + (Distance - SpeedingUp - SlowingDown) / Speed;
	}
	const double Peak = FMath::Sqrt(2.0 * Distance * A * B / (A + B));
	return Peak / A + Peak / B;
}

double FDreamCityTrainLine::Covered(const double Distance, const double Elapsed, double& OutSpeed) const
{
	const double Speed = FMath::Max(double(Line.Speed), 1.0);
	const double A = FMath::Max(Settings.Acceleration, 1.0);
	const double B = FMath::Max(Settings.Braking, 1.0);
	const double Total = RunTime(Distance);
	const double T = FMath::Clamp(Elapsed, 0.0, Total);
	const double SpeedingUp = Speed * Speed / (2.0 * A);
	const double SlowingDown = Speed * Speed / (2.0 * B);
	const double Peak = SpeedingUp + SlowingDown <= Distance ? Speed : FMath::Sqrt(2.0 * Distance * A * B / (A + B));
	const double UpFor = Peak / A;
	const double DownFor = Peak / B;
	if (T < UpFor)
	{
		OutSpeed = A * T;
		return 0.5 * A * T * T;
	}
	if (T > Total - DownFor)
	{
		const double Left = Total - T;
		OutSpeed = B * Left;
		return Distance - 0.5 * B * Left * Left;
	}
	OutSpeed = Peak;
	return Peak * Peak / (2.0 * A) + Peak * (T - UpFor);
}

int32 FDreamCityTrainLine::NumTrains() const
{
	int32 Count = 0;
	for (const FRound& Round : Rounds)
	{
		Count += Round.Trains;
	}
	return Count;
}

bool FDreamCityTrainLine::Locate(const int32 Train, int32& OutRound, int32& OutIndex) const
{
	int32 Left = Train;
	for (int32 Round = 0; Round < Rounds.Num(); ++Round)
	{
		if (Left < Rounds[Round].Trains)
		{
			OutRound = Round;
			OutIndex = Left;
			return true;
		}
		Left -= Rounds[Round].Trains;
	}
	return false;
}

double FDreamCityTrainLine::CycleOf(const int32 Train) const
{
	int32 Round = 0;
	int32 Index = 0;
	return Locate(Train, Round, Index) ? Rounds[Round].Cycle : 0.0;
}

FDreamCityTrainPlace FDreamCityTrainLine::PlaceOf(const int32 Train, const double Time) const
{
	FDreamCityTrainPlace Place;
	int32 RoundIndex = 0;
	int32 Index = 0;
	if (!Locate(Train, RoundIndex, Index))
	{
		return Place;
	}
	const FRound& Round = Rounds[RoundIndex];
	// The trains of a round go round it evenly apart.
	double T = FMath::Fmod(Time + Round.Offset + Index * Round.Cycle / Round.Trains, Round.Cycle);
	if (T < 0.0)
	{
		T += Round.Cycle;
	}
	const auto Along = [this](const double From, const double Covered, const int32 Way)
	{
		const double At = From + Way * Covered;
		return Line.bLoop ? FMath::Fmod(FMath::Fmod(At, Length) + Length, Length) : FMath::Clamp(At, 0.0, Length);
	};
	for (const FLeg& Leg : Round.Legs)
	{
		Place.Direction = Leg.Direction;
		Place.Track = Leg.Track;
		if (T < Leg.Run)
		{
			const double Distance = Line.bLoop ? DreamCityTrainsPrivate::AheadOnLoop(Leg.From, Leg.To, Leg.Direction, Length) : FMath::Abs(Leg.To - Leg.From);
			double Speed = Line.Speed;
			const double Covered = Round.bCruise ? Line.Speed * T : this->Covered(Distance, T, Speed);
			Place.Along = Along(Leg.From, Covered, Leg.Direction);
			Place.Speed = Speed;
			return Place;
		}
		T -= Leg.Run;
		if (T < Leg.Dwell)
		{
			Place.Along = Along(Leg.To, 0.0, 1);
			Place.Station = Leg.Station;
			Place.Speed = 0.0;
			return Place;
		}
		T -= Leg.Dwell;
	}
	const FLeg& Last = Round.Legs.Last();
	Place.Along = Along(Last.To, 0.0, 1);
	Place.Station = Last.Station;
	return Place;
}

FTransform FDreamCityTrainLine::CarAt(const int32 Train, const int32 Car, const double Time) const
{
	using namespace DreamCity::Transit;
	const FDreamCityTrainPlace Place = PlaceOf(Train, Time);
	const double Front = Place.Along - Place.Direction * Car * (Settings.CarLength + Settings.CarGap);
	const double Back = Front - Place.Direction * Settings.CarLength;
	const double Across = TrackOffset(Line, Place.Track);
	const FVector Ahead = OffsetAt(Line, Front, Across);
	const FVector Behind = OffsetAt(Line, Back, Across);
	const FVector Facing = (Ahead - Behind).GetSafeNormal(UE_DOUBLE_SMALL_NUMBER, FVector::ForwardVector);
	return FTransform(FRotationMatrix::MakeFromX(Facing).ToQuat(), (Ahead + Behind) * 0.5 + FVector(0.0, 0.0, DreamCity::RailTop));
}
