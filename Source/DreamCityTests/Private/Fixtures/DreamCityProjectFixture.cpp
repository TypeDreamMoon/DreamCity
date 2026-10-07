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

	const TCHAR* const StreetsGrammar = TEXT(R"DCG(profile Walks(Kit = "@dreamcity/kits/Street")
{
    Section -> split(X) "[Walk][Road][Walk]"
    Road(Size = road.width, Scalable) -> nil
    Walk(Size = road.sidewalk) -> split(Y) "[Gap, Post]*[Gap]"
    Gap(Size = 8m, Scalable) -> nil
    Post(Size = auto) -> mesh(Kit.Post, Fit = Center, Place = 0.5)
}
)DCG");

	const TCHAR* const StreetKit = TEXT(R"DCK(kit "@dreamcity/kits/Street"
{
    palette Paint = { "/Game/Street/MI_Green", "/Game/Street/MI_Black" };

    Post { Mesh = "/Game/Street/SM_Post"; Size = (30cm, 30cm, 100cm); Materials = (Paint, "/Game/Street/MI_Cap"); }
}
)DCK");

	const TCHAR* const PostMesh = TEXT("/Game/Street/SM_Post");

	FFileTable DressedFiles()
	{
		FFileTable Files = SmallFiles();
		FString& City = Files.Texts[TEXT("Cities/Small.dct")];
		City = City.Replace(TEXT("import \"@dreamcity/grammars/Box.dcg\";"), TEXT("import \"@dreamcity/grammars/Box.dcg\";\nimport \"@dreamcity/grammars/Streets.dcg\";"));
		City = City.Replace(TEXT("class Road { Width = 10m; Sidewalk = 2m; }"), TEXT("class Road { Width = 10m; Sidewalk = 2m; Profile = Walks; }"));
		Files.Texts.Add(TEXT("Lib/grammars/Streets.dcg"), StreetsGrammar);
		Files.Texts.Add(TEXT("Lib/kits/Street.dck"), StreetKit);
		return Files;
	}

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
