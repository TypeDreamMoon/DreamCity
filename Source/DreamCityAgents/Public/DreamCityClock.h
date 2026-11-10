// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * The city's clock: the time its agents move by, and the hour of the day. Its time runs at TimeScale of the world's, stands
 * while it is paused, and starts again at 0 with each round. The hour runs from StartHour, a day every DayLength of the
 * clock's time, unless it is held at one: the clock still runs, and the agents with it; only the day stands still.
 */
struct DREAMCITYAGENTS_API FDreamCityClock
{
	/** Seconds since the round began. */
	double Time = 0.0;

	double TimeScale = 1.0;
	bool bPaused = false;

	/** The hour the round begins at, 0 to 24; and how long a day lasts on the clock, s. */
	double StartHour = 8.0;
	double DayLength = 86400.0;

	/** Whether the day stands at HeldHour. */
	bool bHourHeld = false;
	double HeldHour = 12.0;

	/** The clock's time a frame of the world's makes: scaled, and none while it is paused. */
	double Scale(double WorldSeconds) const;

	/** Moves the clock on by a frame of the world's; the clock's time it moved. */
	double Advance(double WorldSeconds);

	/** The hour it is, from 0 up to 24. */
	double HourOfDay() const;

	/** The hour it is at the clock's time At, the day running as it runs now. */
	double HourAt(double At) const;

	/** Makes it Hour now, the clock's time kept: the day runs on from there. */
	void SetHourOfDay(double Hour);
};
