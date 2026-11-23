// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * What a baked city's far view costs (Far.md, What it costs, How it is measured): its budgets at each quality, and the GPU
 * time it was measured to take -- `DreamCity.Far.Measure <plan> [report] [quit]`, in a game, not in a shipping build -- each
 * thing measured against what it is without, in turns, against how much the same thing measured against itself moves.
 */
namespace DreamCity::Far
{
	/** What it is drawn in, a group or more each. */
	enum class EFarLayer : uint8
	{
		Buildings,
		Ground,
		Lights,
		Traffic,
	};
	inline constexpr int32 FarLayers = 4;

	/** Of a layer: how many instances it draws, and the memory it holds, bytes -- its instances, meshes and textures. */
	struct FFarLayerCost
	{
		int32 Instances = 0;
		int64 Bytes = 0;
	};

	/** What a quality may cost (distant-v1 10.2; RTX 4070 Ti SUPER, 1080p): its GPU time seen from in its city and from out of
	 *  it, ms; its memory, bytes; its game thread's time a frame, ms. */
	struct FFarBudget
	{
		double CityMs = 0.0;
		double OutsideMs = 0.0;
		int64 Bytes = 0;
		double GameThreadMs = 0.0;
	};
	DREAMCITYELEMENTS_API FFarBudget BudgetOf(int32 Quality);

	namespace Measure
	{
		/** A place to look from: its name; where, cm, and which way, degrees; its field of view, degrees. */
		struct FPlace
		{
			FString Name;
			FVector Location = FVector::ZeroVector;
			FRotator Rotation = FRotator::ZeroRotator;
			float Fov = 90.0f;
		};

		/** Two states measured against each other: the console's commands making each. B is left as it is after, so B should
		 *  be as the game is (the far view's switches on). */
		struct FCompare
		{
			FString Name;
			TArray<FString> A;
			TArray<FString> B;
		};

		/**
		 * What to measure (a plan's text, a line each, '#' to its end a remark):
		 * - `place <name> <x> <y> <z> <pitch> <yaw> [fov]`
		 * - `hour <h>`: each place at each hour (DreamCity.Hour); none, as the clock is;
		 * - `compare <name> : <commands of A> | <commands of B>`, commands parted by ',';
		 * - `rounds <n>`, `frames <n>`, `discard <n>`, `selfrounds <n>`, `settle <s>`: as FPlan has them.
		 */
		struct FPlan
		{
			TArray<FPlace> Places;
			TArray<float> Hours;
			TArray<FCompare> Compares;
			/** Turns of each comparison, A then B or B then A by turns (Schedule); frames thrown away after each change and
			 *  frames kept; turns of A against A, how much it moves of itself; how long it waits to settle at most, s. */
			int32 Rounds = 8;
			int32 Frames = 120;
			int32 Discard = 30;
			int32 SelfRounds = 4;
			double Settle = 90.0;
		};
		DREAMCITYELEMENTS_API bool ParsePlan(const FString& Text, FPlan& Out, FString& Error);

		/** Which state each segment of Rounds turns is, 0 A and 1 B: A B, B A, A B ... -- a slow drift falls on both alike. */
		DREAMCITYELEMENTS_API TArray<int32> Schedule(int32 Rounds);

		/** The middle of some values, and where P of them lie below (straight between the two about it); 0 of none. */
		DREAMCITYELEMENTS_API double Median(TArray<double> Values);
		DREAMCITYELEMENTS_API double Quantile(TArray<double> Values, double P);

		/** What B costs over A: the middle of the turns' differences, how far apart their middle half lies, and how much the
		 *  same state moves against itself (Floor); trusted where the spread is under MostSpread and the cost more than twice
		 *  the floor; under twice the floor (bBelowFloor) where the spread is small but the cost is not. */
		inline constexpr double MostSpread = 0.2;
		struct FVerdict
		{
			double Cost = 0.0;
			double Spread = 0.0;
			double Floor = 0.0;
			bool bTrusted = false;
			bool bBelowFloor = false;
		};
		DREAMCITYELEMENTS_API FVerdict VerdictOf(TConstArrayView<double> RoundDifferences, double Floor);
		/** How much a state moves against itself: the middle of its turns' differences, each made positive. */
		DREAMCITYELEMENTS_API double FloorOf(TConstArrayView<double> SelfDifferences);

		/** Where in each segment's frames, from the quickest, its least time is taken: a frame the GPU was held up in -- by
		 *  another program, its clock coming down -- only ever slower, the quickest few are what the work itself takes. */
		inline constexpr double LeastShare = 0.1;

		/** A comparison measured: where, at what hour (under 0 as the clock was), its GPU frame time's verdicts -- of each
		 *  segment's least time (LeastShare, what the work takes) and of its middle (a frame as it comes) -- and its states'
		 *  least, middle and 90th percentile, ms; why it is not to be trusted however it came out, if it is not. */
		struct FResult
		{
			FString Place;
			float Hour = -1.0f;
			FString Compare;
			FVerdict Least;
			FVerdict Frame;
			double LeastA = 0.0;
			double LeastB = 0.0;
			double MedianA = 0.0;
			double MedianB = 0.0;
			double P90A = 0.0;
			double P90B = 0.0;
			FString Spoilt;
			FDateTime When;
		};
		/** The comparisons measured this run of the game, the last last. */
		DREAMCITYELEMENTS_API TArray<FResult>& Results();
	}
}
