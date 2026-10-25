// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCitySeams.h"

class ADreamCityActor;

namespace DreamCityEditor
{
	/** How many squares of seams the message log lists; the rest are counted. */
	constexpr int32 SeamSquaresListed = 60;

	/**
	 * What a city actor's FindSeams does: looks for seams in its baked city inside its boundary, every metre, a step being a
	 * drop of more than 40 cm (DreamCity::FindSeams), and lists them in the Dream City message log by the 20 m squares they
	 * lie in, each with a link that moves the editor's views there. Returns the squares, the most seams first; none, with
	 * the reason in the log, for a city not compiled or without a boundary.
	 */
	TArray<FDreamCitySeamSquare> ReportSeams(const ADreamCityActor& Actor);
}
