// Copyright DreamMoon. All Rights Reserved.

// Two raised roads parting meet at a nose, not round a street's corner: off the ground no kerb is walked round, and a
// fillet as round as a street's would leave a hole in the decks between them.

#include "DreamCityCity.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityRaisedCornerTests
{
	using namespace DreamCityTests;

	// Three roads meeting at the origin, a trunk from the west and two branches parting square to each other to the east; on
	// Level, 10 m up where it is 1.
	FString PartingCity(const int32 Level)
	{
		const FString Height = Level > 0 ? TEXT(", 10m") : TEXT("");
		return FString::Printf(TEXT(R"DCT(city Part(Seed = 43)
{
    Boundary = rect(Size = (600m, 300m));

    network {
        Trunk = line((-250m, 0m%s), (0m, 0m%s), Class = Way, Level = %d);
        North = line((0m, 0m%s), (200m, 200m%s), Class = Way, Level = %d);
        South = line((0m, 0m%s), (200m, -200m%s), Class = Way, Level = %d);
        class Way { Width = 8m; Sidewalk = 0m; Lanes = (1, 1); }
    }

    district Town {
        Fill = none;
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
    }
}
)DCT"), *Height, *Height, Level, *Height, *Height, Level, *Height, *Height, Level);
	}

	FDreamCityBuiltCity Build(FAutomationTestBase& Test, const FString& Name, const FString& Text, FDreamCityCompiledCity& OutCity)
	{
		FFileTable Files = SmallFiles();
		const FString Path = FString::Printf(TEXT("Cities/%s.dct"), *Name);
		Files.Texts.Add(Path, Text);
		OutCity = DreamCity::Project::CompileCity(Path, SmallSources(Files));
		for (const FDreamCityDiagnostic& Diagnostic : OutCity.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		return DreamCity::Project::BuildCity(OutCity);
	}

}

using namespace DreamCityRaisedCornerTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPartingDecksTest, "DreamCity.Streets.Overpass.RaisedRoadsPartingMeetAtANoseNotRoundACorner",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPartingDecksTest::RunTest(const FString& Parameters)
{
	// The longest kerb round the node: round the corner where the two branches part, on the ground.
	const auto Gore = [this](const int32 Level)
	{
		FDreamCityCompiledCity City;
		const FDreamCityBuiltCity Built = Build(*this, FString::Printf(TEXT("Part%d"), Level), PartingCity(Level), City);
		const FDreamCityLayout& Layout = Built.Layout;
		double Longest = 0;
		for (int32 Node = 0; Node < Layout.Network.Nodes.Num() && Node < Layout.Streets.Junctions.Num(); ++Node)
		{
			if (Layout.Network.Nodes[Node].Links.Num() != 3)
			{
				continue;
			}
			for (const TArray<FVector2D>& Kerb : Layout.Streets.Junctions[Node].Kerbs)
			{
				double Length = 0;
				for (int32 Index = 1; Index < Kerb.Num(); ++Index)
				{
					Length += FVector2D::Distance(Kerb[Index - 1], Kerb[Index]);
				}
				Longest = FMath::Max(Longest, Length);
			}
		}
		return Longest;
	};
	const double OnTheGround = Gore(0);
	const double OffIt = Gore(1);
	TestTrue(FString::Printf(TEXT("on the ground the branches part round a street's corner (a kerb %.0f cm long)"), OnTheGround), OnTheGround > 800.0);
	TestTrue(FString::Printf(TEXT("off it, at a nose (%.0f cm)"), OffIt), OffIt > 0.0 && OffIt < 0.5 * OnTheGround);
	return true;
}

#endif
