// Copyright DreamMoon. All Rights Reserved.

#include "Fixtures/DreamCityAgentFixture.h"

#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"

namespace DreamCityTests
{
	const TCHAR* const AgentGridCity = TEXT(R"DCT(city Grid(Seed = 11)
{
    Boundary = rect(Size = (400m, 300m));

    network {
        West  = line((-100m, -160m), (-100m, 160m), Class = Street);
        East  = line((100m, -160m), (100m, 160m), Class = Street);
        South = line((-210m, -60m), (210m, -60m), Class = Street);
        North = line((-210m, 60m), (210m, 60m), Class = Oneway);
        class Street { Width = 8m; Sidewalk = 2m; Lanes = (1, 1); Crossing = 3m; }
        class Oneway { Width = 6m; Sidewalk = 2m; Lanes = (1, 0); Crossing = 3m; }
    }

    district Town {
        Fill = none;
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
    }
}
)DCT");

	namespace
	{
		FDreamCityCompiledCity CompileAgentGrid(FAutomationTestBase& Test)
		{
			FFileTable Files = SmallFiles();
			Files.Texts.Add(TEXT("Cities/Grid.dct"), AgentGridCity);
			FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Grid.dct"), SmallSources(Files));
			for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
			{
				if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
				{
					Test.AddError(Diagnostic.ToString());
				}
			}
			return City;
		}
	}

	FDreamCityLayout LayAgentGrid(FAutomationTestBase& Test)
	{
		return DreamCity::BuildCity(CompileAgentGrid(Test).Definition);
	}

	UDreamCityData* BakeAgentGrid(FAutomationTestBase& Test)
	{
		const FDreamCityCompiledCity City = CompileAgentGrid(Test);
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
		UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient);
		DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
		return Data;
	}
}
