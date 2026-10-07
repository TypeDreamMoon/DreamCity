// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityProject.h"

namespace DreamCityTests
{
	/** Text sources by file name. */
	class FFileTable final : public IDreamCityTextFiles
	{
	public:
		TMap<FString, FString> Texts;

		virtual bool Read(const FString& File, FString& OutText) const override;
	};

	/** A town 200 m by 150 m, a main road through it and a grid of local roads, every lot built with Box: a mass of its
	 *  height, a panel stretched over each wall and a roof polygon. */
	extern const TCHAR* const SmallCity;
	extern const TCHAR* const BoxGrammar;
	extern const TCHAR* const BoxKit;

	/** Cities/Small.dct, Lib/grammars/Box.dcg and Lib/kits/Box.dck. */
	FFileTable SmallFiles();

	/** Files read from the table, "dreamcity" rooted at Lib. */
	FDreamCityProjectSources SmallSources(const FFileTable& Files);
}
