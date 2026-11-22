// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * The ways the crowd looked for over the navigation and found none, kept a little while (Crowd.md, Navigation): from one
 * small square of the city to another, no way, for KeepSeconds. A search for where it cannot reach opens every node it may,
 * so asking again soon, from about the same place for about the same place, is not asked: the answer is known. Forgotten
 * round where the navigation changes -- a cell drawn or gone, what it marks made again -- as far as the crowd's ways reach
 * (Forget), and in time.
 */
struct DREAMCITYCROWD_API FDreamCityNoWays
{
	/** How large a square two ways are the same within, cm: across, and up. */
	static constexpr double Across = 500.0;
	static constexpr double Up = 300.0;

	/** How long a way not found stays not found, s. */
	static constexpr double KeepSeconds = 5.0;

	/** Whether no way from From to To was found since Now - KeepSeconds, and the navigation round it has not changed. */
	bool Knows(const FVector& From, const FVector& To, double Now) const;

	/** No way found from From to To at Now. */
	void Remember(const FVector& From, const FVector& To, double Now);

	/** The navigation changed in Where: every way not found that starts or ends within Reach of it forgotten. */
	void Forget(const FBox& Where, double Reach);

	/** How many are kept, those gone stale with them until they are next looked at. */
	int32 Num() const { return Until.Num(); }

private:
	using FKey = TPair<FIntVector, FIntVector>;

	static FIntVector SquareOf(const FVector& At);

	TMap<FKey, double> Until;
};
