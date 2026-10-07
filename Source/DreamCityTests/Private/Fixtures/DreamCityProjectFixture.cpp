// Copyright DreamMoon. All Rights Reserved.

#include "Fixtures/DreamCityProjectFixture.h"

namespace DreamCityTests
{
	bool FFileTable::Read(const FString& File, FString& OutText) const
	{
		const FString* Found = Texts.Find(File);
		if (Found)
		{
			OutText = *Found;
		}
		return Found != nullptr;
	}

	const TCHAR* const SmallCity = TEXT(R"DCT(import "@dreamcity/grammars/Box.dcg";

city Small(Seed = 3)
{
    Boundary = rect(Size = (200m, 150m), Center = (100m, 75m));

    network {
        Main = line((-10m, 75m), (210m, 75m), Class = Road);
        class Road { Width = 10m; Sidewalk = 2m; }
    }

    district All {
        Fill    = grid(Cell = (60m, 40m), Class = Road);
        Lots    = subdivide(Frontage = 10m .. 16m, MaxDepth = 20m, MinArea = 60m2);
        Height  = 9m .. 15m;
        Grammar = Box;
    }
}
)DCT");

	const TCHAR* const BoxGrammar = TEXT(R"DCG(grammar Box(Kit = "@dreamcity/kits/Box")
{
    Lot  -> extrude(lot.height) Mass
    Mass -> comp(Faces) { Front: Wall  Side: Wall  Back: Wall  Top: Roof }
    Wall -> mesh(Kit.Panel, Fit = Stretch)
    Roof -> poly(Material = "/Game/M_Roof")
}
)DCG");

	const TCHAR* const BoxKit = TEXT(R"DCK(kit "@dreamcity/kits/Box"
{
    Panel { Size = (3m, 3m, 20cm); }
}
)DCK");

	FFileTable SmallFiles()
	{
		FFileTable Files;
		Files.Texts.Add(TEXT("Cities/Small.dct"), SmallCity);
		Files.Texts.Add(TEXT("Lib/grammars/Box.dcg"), BoxGrammar);
		Files.Texts.Add(TEXT("Lib/kits/Box.dck"), BoxKit);
		return Files;
	}

	FDreamCityProjectSources SmallSources(const FFileTable& Files)
	{
		FDreamCityProjectSources Sources;
		Sources.Files = &Files;
		Sources.Packages.Roots = { { TEXT("dreamcity"), TEXT("Lib") } };
		return Sources;
	}
}
