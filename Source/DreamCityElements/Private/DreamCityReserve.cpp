// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityReserve.h"

#include "DreamCityRandom.h"

TArray<FName> ReserveBlocks(const TConstArrayView<FDreamCityReserveCandidate> Candidates, const TConstArrayView<FDreamCityReservation> Reservations, const uint64 Seed)
{
	TArray<FName> Reserved;
	Reserved.Init(NAME_None, Candidates.Num());

	double DistrictArea = 0;
	for (const FDreamCityReserveCandidate& Candidate : Candidates)
	{
		DistrictArea += FMath::Max(Candidate.Area, 0.0);
	}

	int32 Scored = 0;
	for (const FDreamCityReservation& Reservation : Reservations)
	{
		const auto Fits = [&Reservation, &Candidates, &Reserved](const int32 Index)
		{
			const double Area = Candidates[Index].Area;
			return Reserved[Index].IsNone() && Area >= Reservation.MinArea && Area <= Reservation.MaxArea;
		};

		if (Reservation.Count > 0)
		{
			// The best by score; a tie goes to the smaller identity.
			const int32 Score = Scored++;
			TArray<int32> Order;
			for (int32 Index = 0; Index < Candidates.Num(); ++Index)
			{
				const TArray<double>& Scores = Candidates[Index].Scores;
				if (Fits(Index) && Scores.IsValidIndex(Score) && FMath::IsFinite(Scores[Score]))
				{
					Order.Add(Index);
				}
			}
			Order.Sort([&Candidates, Score](const int32 A, const int32 B)
			{
				const double ScoreA = Candidates[A].Scores[Score];
				const double ScoreB = Candidates[B].Scores[Score];
				return ScoreA != ScoreB ? ScoreA > ScoreB : Candidates[A].Block < Candidates[B].Block;
			});
			for (int32 Taken = 0; Taken < FMath::Min(Reservation.Count, Order.Num()); ++Taken)
			{
				Reserved[Order[Taken]] = Reservation.Name;
			}
			continue;
		}

		// A share: each block draws a place in this reservation's queue from its own identity.
		const uint64 Draw = DreamCity::SeedFor(Seed, FString(TEXT("reserve/")) + Reservation.Name.ToString());
		TArray<TPair<uint64, int32>> Queue;
		for (int32 Index = 0; Index < Candidates.Num(); ++Index)
		{
			if (Fits(Index))
			{
				Queue.Emplace(DreamCity::SeedFor(Draw, Candidates[Index].Block), Index);
			}
		}
		Queue.Sort([&Candidates](const TPair<uint64, int32>& A, const TPair<uint64, int32>& B)
		{
			return A.Key != B.Key ? A.Key < B.Key : Candidates[A.Value].Block < Candidates[B.Value].Block;
		});
		const double Target = FMath::Max(Reservation.Share, 0.0) * DistrictArea;
		double Taken = 0;
		int32 Took = 0;
		for (const TPair<uint64, int32>& Entry : Queue)
		{
			const double Area = FMath::Max(Candidates[Entry.Value].Area, 0.0);
			// Take the block if that lands nearer the share than leaving it; pass over one that would carry it further past
			// than it is short, for one after it that fits.
			if (Taken + Area - Target >= Target - Taken)
			{
				continue;
			}
			Reserved[Entry.Value] = Reservation.Name;
			Taken += Area;
			++Took;
		}
		// A share of something in a district with a block it may take has one: of those each carry it past, the one that carries
		// it least far -- the smallest, the first drawn of those.
		if (Took == 0 && Target > 0)
		{
			const TPair<uint64, int32>* Least = nullptr;
			for (const TPair<uint64, int32>& Entry : Queue)
			{
				if (!Least || Candidates[Entry.Value].Area < Candidates[Least->Value].Area)
				{
					Least = &Entry;
				}
			}
			if (Least)
			{
				Reserved[Least->Value] = Reservation.Name;
			}
		}
	}
	return Reserved;
}
