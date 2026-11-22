// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"

class FAutomationTestBase;
struct FDreamCityAddress;
struct FDreamCityLayout;

namespace DreamCityTests::Addresses
{
	extern const TCHAR* const CityFile;

	/**
	 * A road along X, Y = 0, from x = -110 m to 110 m -- its ends as far from the origin, so it starts at its west end and its
	 * left is north -- 10 m of carriageway and 3 m of sidewalk each side; lots both sides, each building set back 5 m with a
	 * door in the middle of each face on a street (grammar Doors; Blind has none; Plated a number plate 1.8 m over each door too);
	 * the street named from table Plain, whose
	 * Numbers are Numbers. Roads more, Lots, Grammar and Names the city's own where given; Says among its own properties.
	 */
	FFileTable Files(const TCHAR* Numbers, const TCHAR* Roads = TEXT(""), const TCHAR* Lots = TEXT("subdivide(Frontage = 18m .. 22m, MaxDepth = 25m)"),
		const TCHAR* Grammar = TEXT("Doors"), const TCHAR* Names = TEXT("Names = Plain;"), const TCHAR* Says = TEXT(""));

	struct FNumbered
	{
		FDreamCityCompiledCity City;
		FDreamCityBuiltCity Built;
	};

	/** Files compiled, errors said into Test, and built where it compiles. */
	FNumbered Build(FAutomationTestBase& Test, const FFileTable& Table);

	/** The street of the main road: the one starting on Y = 0, west of the origin; INDEX_NONE for none. */
	int32 MainStreet(const FDreamCityLayout& Layout);

	/** The streets, for a message: their classes, names, starts and lengths. */
	FString StreetsOf(const FDreamCityLayout& Layout);

	/** An address as it is written for a message: 12, or 12-1. */
	FString Written(const FDreamCityAddress& Address);

	/** The addresses of doors on Street, in order along it. */
	TArray<const FDreamCityAddress*> DoorsAlong(const FDreamCityLayout& Layout, int32 Street);
}
