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
	if (bStanding)
	{
		return Standing.Num();
	}
	int32 Count = 0;
	for (const FRound& Round : Rounds)
	{
		Count += Round.Trains;
	}
	return Count;
}

bool FDreamCityTrainLine::StandingPlace(const FDreamCityTransit& Transit, const int32 StationIndex, const int32 Track, FDreamCityTrainPlace& OutPlace) const
{
	using namespace DreamCityTrainsPrivate;
	if (!Transit.Stations.IsValidIndex(StationIndex))
	{
		return false;
	}
	const FDreamCityStation& Station = Transit.Stations[StationIndex];
	const double Train = Settings.TrainLength();
	if (!Transit.Lines.IsValidIndex(Station.Line) || Transit.Lines[Station.Line].Id != Line.Id || Track < 0 || Track >= FMath::Max(Line.Tracks, 1)
		|| Length <= Train + 2.0 * EndMargin)
	{
		return false;
	}
	// Trains go the way the line is drawn on its forward track, back on the other; a single track's as it is drawn. Their
	// front is half a train past the station's middle, held off an open line's ends as the timetable holds them.
	const int32 Direction = Line.Tracks < 2 || Track == DreamCity::Transit::ForwardTrack(Transit, Line) ? 1 : -1;
	const double Front = Station.Along + Direction * Train * 0.5;
	OutPlace = FDreamCityTrainPlace();
	OutPlace.Along = Line.bLoop ? FMath::Fmod(FMath::Fmod(Front, Length) + Length, Length)
		: Direction > 0 ? FMath::Clamp(Front, EndMargin + Train, Length - EndMargin) : FMath::Clamp(Front, EndMargin, Length - EndMargin - Train);
	OutPlace.Direction = Direction;
	OutPlace.Track = Track;
	OutPlace.Speed = 0.0;
	OutPlace.Station = StationIndex;
	return true;
}

void FDreamCityTrainLine::Stand(TArray<FDreamCityTrainPlace> Places)
{
	Rounds.Reset();
	Standing = MoveTemp(Places);
	bStanding = true;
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

double FDreamCityTrainLine::RoundTime(const FRound& Round, const int32 Index, const double Time) const
{
	double T = FMath::Fmod(Time + Round.Offset + Index * Round.Cycle / Round.Trains, Round.Cycle);
	return T < 0.0 ? T + Round.Cycle : T;
}

double FDreamCityTrainLine::DistanceOf(const FLeg& Leg) const
{
	return Line.bLoop ? DreamCityTrainsPrivate::AheadOnLoop(Leg.From, Leg.To, Leg.Direction, Length) : FMath::Abs(Leg.To - Leg.From);
}

double FDreamCityTrainLine::RouteAt(const int32 Train, const double Time, int32* OutRound, double* OutLength) const
{
	int32 RoundIndex = 0;
	int32 Index = 0;
	if (!Locate(Train, RoundIndex, Index))
	{
		return 0.0;
	}
	const FRound& Round = Rounds[RoundIndex];
	double Route = 0.0;
	double Whole = 0.0;
	for (const FLeg& Leg : Round.Legs)
	{
		Whole += DistanceOf(Leg);
	}
	if (OutRound)
	{
		*OutRound = RoundIndex;
	}
	if (OutLength)
	{
		*OutLength = Whole;
	}
	double T = RoundTime(Round, Index, Time);
	for (const FLeg& Leg : Round.Legs)
	{
		const double Distance = DistanceOf(Leg);
		if (T < Leg.Run)
		{
			double Speed = 0.0;
			return Route + (Round.bCruise ? Line.Speed * T : Covered(Distance, T, Speed));
		}
		T -= Leg.Run;
		Route += Distance;
		if (T < Leg.Dwell)
		{
			return Route;
		}
		T -= Leg.Dwell;
	}
	return Route;
}

double FDreamCityTrainLine::DwellLeft(const int32 Train, const double Time) const
{
	int32 RoundIndex = 0;
	int32 Index = 0;
	if (!Locate(Train, RoundIndex, Index))
	{
		return 0.0;
	}
	const FRound& Round = Rounds[RoundIndex];
	double T = RoundTime(Round, Index, Time);
	for (const FLeg& Leg : Round.Legs)
	{
		if (T < Leg.Run)
		{
			return 0.0;
		}
		T -= Leg.Run;
		if (T < Leg.Dwell)
		{
			return Leg.Dwell - T;
		}
		T -= Leg.Dwell;
	}
	return 0.0;
}

FDreamCityTrainPlace FDreamCityTrainLine::PlaceOf(const int32 Train, const double Time) const
{
	FDreamCityTrainPlace Place;
	if (bStanding)
	{
		return Standing.IsValidIndex(Train) ? Standing[Train] : Place;
	}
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

void FDreamCityTrainRuns::Reset(const TConstArrayView<FDreamCityTrainLine> Lines, const double Time)
{
	Runs.Reset();
	StepTime = Time;
	for (int32 Line = 0; Line < Lines.Num(); ++Line)
	{
		for (int32 Train = 0; Train < Lines[Line].NumTrains(); ++Train)
		{
			FDreamCityTrainRun& Run = Runs.AddDefaulted_GetRef();
			Run.Line = Line;
			Run.Train = Train;
		}
	}
}

double FDreamCityTrainRuns::TimetableOf(const int32 Number, const double Time) const
{
	if (!Runs.IsValidIndex(Number))
	{
		return Time;
	}
	const FDreamCityTrainRun& Run = Runs[Number];
	// On time and told nothing, the clock's own time to the instant.
	if (Run.Delay == 0.0 && Run.Rate == 1.0)
	{
		return Time;
	}
	return StepTime - Run.Delay + (Time - StepTime) * Run.Rate;
}

bool FDreamCityTrainRuns::SetRun(const int32 Number, const double Delay, const double Rate)
{
	if (!Runs.IsValidIndex(Number))
	{
		return false;
	}
	Runs[Number].Delay = Delay;
	Runs[Number].Rate = FMath::Clamp(Rate, 0.0, 1.0);
	return true;
}

bool FDreamCityTrainRuns::SetOrders(const int32 Number, const FDreamCityTrainOrders& Orders)
{
	if (!Runs.IsValidIndex(Number))
	{
		return false;
	}
	Runs[Number].Orders = Orders;
	return true;
}

void FDreamCityTrainRuns::Step(const TConstArrayView<FDreamCityTrainLine> Lines, const double DeltaSeconds, const TFunctionRef<FDreamCityStationStop(int32 Number, int32 Station)> Arrive)
{
	if (DeltaSeconds <= 0.0)
	{
		return;
	}
	const double Before = StepTime;
	StepTime += DeltaSeconds;

	// Where each was at the step's start: on its timetable, and along its round, for the distance to the one ahead.
	struct FAt
	{
		FDreamCityTrainPlace Place;
		double Route = 0.0;
		double Length = 0.0;
		int32 Round = INDEX_NONE;
	};
	TArray<FAt> At;
	At.SetNum(Runs.Num());
	for (int32 Number = 0; Number < Runs.Num(); ++Number)
	{
		const FDreamCityTrainRun& Run = Runs[Number];
		const FDreamCityTrainLine& Line = Lines[Run.Line];
		const double Timetable = Before - Run.Delay;
		At[Number].Place = Line.PlaceOf(Run.Train, Timetable);
		At[Number].Route = Line.RouteAt(Run.Train, Timetable, &At[Number].Round, &At[Number].Length);
	}

	for (int32 Number = 0; Number < Runs.Num(); ++Number)
	{
		FDreamCityTrainRun& Run = Runs[Number];
		const FDreamCityTrainLine& Line = Lines[Run.Line];
		const FAt& Here = At[Number];
		const bool bStanding = Here.Place.Station != INDEX_NONE;
		double Target = 1.0;
		if (bStanding && (Run.HeldFor > 0.0 || Run.Orders.bHold))
		{
			Target = 0.0;
		}
		if (!bStanding)
		{
			Target = FMath::Min(Target, FMath::Max(Run.Orders.SlowFactor, 0.0));
		}
		if (Run.Orders.bHalt)
		{
			Target = 0.0;
		}

		// The one ahead on its round. Later than this one, it is nearer than the timetable keeps them: this one slows for it
		// within the distance it would brake in, and stands MinGap behind it.
		int32 Leader = INDEX_NONE;
		double Gap = TNumericLimits<double>::Max();
		for (int32 Other = 0; Other < Runs.Num(); ++Other)
		{
			if (Other == Number || Runs[Other].Line != Run.Line || At[Other].Round != Here.Round || Here.Length <= 0.0)
			{
				continue;
			}
			const double Ahead = FMath::Fmod(At[Other].Route - Here.Route + Here.Length, Here.Length);
			if (Ahead > 0.0 && Ahead - Line.GetSettings().TrainLength() < Gap)
			{
				Gap = Ahead - Line.GetSettings().TrainLength();
				Leader = Other;
			}
		}
		const bool bCatchingUp = Leader != INDEX_NONE && Runs[Leader].Delay > Run.Delay + UE_DOUBLE_KINDA_SMALL_NUMBER;
		const double Speed = FMath::Max(double(Line.GetLine().Speed), 1.0);
		const double Slowing = MinGap + Speed * Speed / (2.0 * FMath::Max(Line.GetSettings().Braking, 1.0));
		if (bCatchingUp && Gap < Slowing)
		{
			Target = FMath::Min(Target, FMath::Clamp((Gap - MinGap) / FMath::Max(Slowing - MinGap, 1.0), 0.0, 1.0));
		}

		// Standing, it goes or waits at once; moving, it speeds up and slows down as a train can, but never into the one ahead.
		if (bStanding)
		{
			Run.Rate = Target;
		}
		else
		{
			const double Most = DeltaSeconds / RampTime;
			Run.Rate = FMath::Clamp(Run.Rate + FMath::Clamp(Target - Run.Rate, -Most, Most), 0.0, 1.0);
		}
		if (bCatchingUp && Gap <= MinGap)
		{
			Run.Rate = 0.0;
		}
		Run.Delay += DeltaSeconds * (1.0 - Run.Rate);
		if (bStanding && Run.HeldFor > 0.0)
		{
			Run.HeldFor = FMath::Max(Run.HeldFor - DeltaSeconds, 0.0);
		}

		// Come to a station this step: what it does there.
		const double Now = StepTime - Run.Delay;
		const FDreamCityTrainPlace There = Line.PlaceOf(Run.Train, Now);
		if (!bStanding && There.Station != INDEX_NONE)
		{
			const FDreamCityStationStop Answer = Arrive(Number, There.Station);
			Run.HeldFor += FMath::Max(Answer.ExtraDwell, 0.0);
			if (Answer.bSkip)
			{
				Run.Delay -= Line.DwellLeft(Run.Train, Now);
			}
		}
		// Back on time, it is on its clock exactly again.
		if (FMath::Abs(Run.Delay) < UE_DOUBLE_KINDA_SMALL_NUMBER && Run.Rate == 1.0)
		{
			Run.Delay = 0.0;
		}
	}
}
