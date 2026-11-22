// Copyright DreamMoon. All Rights Reserved.

#include "Addresses/DreamCityAddressFixture.h"

#include "DreamCityAddresses.h"
#include "DreamCityLayout.h"
#include "Misc/AutomationTest.h"

namespace DreamCityTests::Addresses
{
	const TCHAR* const CityFile = TEXT("Cities/Numbered.dct");

	FFileTable Files(const TCHAR* Numbers, const TCHAR* Roads, const TCHAR* Lots, const TCHAR* Grammar, const TCHAR* Names, const TCHAR* Says)
	{
		FFileTable Files;
		Files.Texts.Add(CityFile, FString::Printf(TEXT(R"DCT(import "@dreamcity/grammars/Doors.dcg";

city Numbered(Seed = 3)
{
    %s
    %s
    Boundary = rect(Size = (200m, 80m), Center = (0m, 0m));
    network {
        Main = line((-110m, 0m), (110m, 0m), Class = Road);
        %s
        class Road { Width = 10m; Sidewalk = 3m; }
    }
    district All {
        Fill    = none;
        Lots    = %s;
        Grammar = %s;
    }
}
)DCT"), Names, Says, Roads, Lots, Grammar));
		Files.Texts.Add(TEXT("Lib/grammars/Doors.dcg"), FString::Printf(TEXT(R"DCG(grammar Doors(Kit = "@dreamcity/kits/Doors")
{
    Lot   -> setback(5m, 1m, 1m) extrude(6m) comp(Faces) { Front: Front }
    Front -> point("door", Place = 0.5)
}

grammar Blind(Kit = "@dreamcity/kits/Doors")
{
    Lot   -> setback(5m, 1m, 1m) extrude(6m)
}

grammar Plated(Kit = "@dreamcity/kits/Doors")
{
    Lot   -> setback(5m, 1m, 1m) extrude(6m) comp(Faces) { Front: Front }
    Front -> Way Plate
    Way   -> point("door", Place = 0.5)
    Plate -> point("number", Size = (40cm, 20cm), Place = 0.5, Offset = (0, 180cm, 5cm))
}

names Plain
{
    Stems = { "Main", "Cross" };
    Formats { Road = "{stem} Road"; }
    Numbers { %s }
}
)DCG"), Numbers));
		Files.Texts.Add(TEXT("Lib/kits/Doors.dck"), TEXT(R"DCK(kit "@dreamcity/kits/Doors"
{
    Post { Size = (20cm, 20cm, 100cm); }
}
)DCK"));
		return Files;
	}

	FNumbered Build(FAutomationTestBase& Test, const FFileTable& Table)
	{
		FNumbered Out;
		Out.City = DreamCity::Project::CompileCity(CityFile, SmallSources(Table));
		for (const FDreamCityDiagnostic& Diagnostic : Out.City.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		if (!Out.City.HasErrors())
		{
			Out.Built = DreamCity::Project::BuildCity(Out.City);
		}
		return Out;
	}

	int32 MainStreet(const FDreamCityLayout& Layout)
	{
		for (int32 Index = 0; Index < Layout.NamedStreets.Num(); ++Index)
		{
			const FDreamCityNamedStreet& Street = Layout.NamedStreets[Index];
			if (FMath::Abs(Street.Start.Y) < 1.0 && Street.Start.X < -5000.0)
			{
				return Index;
			}
		}
		return INDEX_NONE;
	}

	FString StreetsOf(const FDreamCityLayout& Layout)
	{
		return FString::JoinBy(Layout.NamedStreets, TEXT("; "), [](const FDreamCityNamedStreet& Each)
		{
			return FString::Printf(TEXT("%s \"%s\" from (%.1f, %.1f) m, %.1f m"), *Each.Class.ToString(), *Each.Name, Each.Start.X / 100.0, Each.Start.Y / 100.0, Each.Length / 100.0);
		});
	}

	FString Written(const FDreamCityAddress& Address)
	{
		return Address.Sub > 0 ? FString::Printf(TEXT("%d-%d"), Address.Number, Address.Sub) : FString::FromInt(Address.Number);
	}

	TArray<const FDreamCityAddress*> DoorsAlong(const FDreamCityLayout& Layout, const int32 Street)
	{
		TArray<const FDreamCityAddress*> Out;
		for (const FDreamCityAddress& Address : Layout.Addresses)
		{
			if (Address.Street == Street && Address.Connection != INDEX_NONE)
			{
				Out.Add(&Address);
			}
		}
		Out.Sort([](const FDreamCityAddress& A, const FDreamCityAddress& B) { return A.Along < B.Along; });
		return Out;
	}
}
