// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityLife.h"

#if WITH_DEV_AUTOMATION_TESTS

/** A city's life for a test of where its crowd goes (Life.md, Routines): one routine everyone keeps, all day. */
namespace DreamCityTests::Life
{
	/** Everyone out all day to Goal -- a lot's use, a place's tag, a seat's -- and on to it again after each stay. */
	inline FDreamCityLife Going(const FName Goal)
	{
		FDreamCityLife Life;
		FDreamCityRoutine& Routine = Life.Routines.AddDefaulted_GetRef();
		Routine.Name = TEXT("Test");
		Routine.Share = 1.0f;
		FDreamCityRoutineStep& Step = Routine.Day.AddDefaulted_GetRef();
		Step.Activity = EDreamCityActivity::Leisure;
		Step.From = 0.0f;
		Step.To = 24.0f;
		Step.Goals.Add(Goal);
		return Life;
	}

	/** Everyone walking about all day, going nowhere in particular. */
	inline FDreamCityLife Wandering()
	{
		FDreamCityLife Life = Going(NAME_None);
		Life.Routines[0].Day[0].Activity = EDreamCityActivity::Wander;
		Life.Routines[0].Day[0].Goals.Reset();
		return Life;
	}
}

#endif
