// Copyright DreamMoon. All Rights Reserved.

#include "Fixtures/DreamCityAgentFixture.h"

#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityProject.h"
#include "Engine/StaticMesh.h"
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

	const TCHAR* const AgentAvenueCity = TEXT(R"DCT(city Avenue(Seed = 12)
{
    Boundary = rect(Size = (400m, 200m));

    network {
        Main  = line((-210m, 0m), (210m, 0m), Class = Avenue);
        Cross = line((0m, -110m), (0m, 110m), Class = Street);
        class Avenue { Width = 18m; Sidewalk = 3m; Lanes = (2, 2); Crossing = 3m; Parking = 2.5m; }
        class Street { Width = 8m; Sidewalk = 2m; Lanes = (1, 1); Crossing = 3m; }
    }

    district Town {
        Fill = none;
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
    }
}
)DCT");

	namespace
	{
		FDreamCityCompiledCity CompileAgentCity(FAutomationTestBase& Test, const TCHAR* const Path, const TCHAR* const Text)
		{
			FFileTable Files = SmallFiles();
			Files.Texts.Add(Path, Text);
			FDreamCityCompiledCity City = DreamCity::Project::CompileCity(Path, SmallSources(Files));
			for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
			{
				if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
				{
					Test.AddError(Diagnostic.ToString());
				}
			}
			return City;
		}

		FDreamCityCompiledCity CompileAgentGrid(FAutomationTestBase& Test)
		{
			return CompileAgentCity(Test, TEXT("Cities/Grid.dct"), AgentGridCity);
		}
	}

	FDreamCityLayout LayAgentGrid(FAutomationTestBase& Test)
	{
		return DreamCity::BuildCity(CompileAgentGrid(Test).Definition);
	}

	FDreamCityLayout LayAgentAvenue(FAutomationTestBase& Test)
	{
		return DreamCity::BuildCity(CompileAgentCity(Test, TEXT("Cities/Avenue.dct"), AgentAvenueCity).Definition);
	}

	namespace
	{
		UDreamCityData* Bake(const FDreamCityCompiledCity& City)
		{
			const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
			UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient);
			DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
			return Data;
		}
	}

	UDreamCityData* BakeAgentGrid(FAutomationTestBase& Test)
	{
		return Bake(CompileAgentGrid(Test));
	}

	UDreamCityData* BakeAgentAvenue(FAutomationTestBase& Test)
	{
		return Bake(CompileAgentCity(Test, TEXT("Cities/Avenue.dct"), AgentAvenueCity));
	}

	UStaticMesh* MakeCarMesh()
	{
		return MakeCarMesh(500.0, 185.0);
	}

	UStaticMesh* MakeCarMesh(const double Length, const double Width)
	{
		UStaticMesh* Mesh = DuplicateObject<UStaticMesh>(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")), GetTransientPackage());
		// The cube is a metre each way: as much more either side as makes it as long and wide as asked.
		const FVector More((Length - 100.0) * 0.5, (Width - 100.0) * 0.5, 0.0);
		Mesh->SetNegativeBoundsExtension(More);
		Mesh->SetPositiveBoundsExtension(More);
		Mesh->CalculateExtendedBounds();
		return Mesh;
	}
}
