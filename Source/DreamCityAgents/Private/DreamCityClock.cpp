// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityClock.h"

namespace DreamCityClockPrivate
{
	double Wrapped(const double Hour)
	{
		const double Wrapped = FMath::Fmod(Hour, 24.0);
		return Wrapped < 0.0 ? Wrapped + 24.0 : Wrapped;
	}
}

double FDreamCityClock::Scale(const double WorldSeconds) const
{
	return bPaused ? 0.0 : FMath::Max(WorldSeconds, 0.0) * FMath::Max(TimeScale, 0.0);
}

double FDreamCityClock::Advance(const double WorldSeconds)
{
	const double Moved = Scale(WorldSeconds);
	Time += Moved;
	return Moved;
}

double FDreamCityClock::HourOfDay() const
{
	return HourAt(Time);
}

double FDreamCityClock::HourAt(const double At) const
{
	if (bHourHeld)
	{
		return DreamCityClockPrivate::Wrapped(HeldHour);
	}
	return DreamCityClockPrivate::Wrapped(StartHour + At / FMath::Max(DayLength, 1.0) * 24.0);
}

void FDreamCityClock::SetHourOfDay(const double Hour)
{
	StartHour = DreamCityClockPrivate::Wrapped(Hour - Time / FMath::Max(DayLength, 1.0) * 24.0);
}
