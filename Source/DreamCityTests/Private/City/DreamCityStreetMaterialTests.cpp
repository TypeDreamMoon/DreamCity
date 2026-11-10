// Copyright DreamMoon. All Rights Reserved.

// A city's own street materials: a surfaces block names a material per kind of street surface, the bake draws those
// kinds with them, their texture coordinates in repeats of the material's tile, and leaves the others to the plugin's.

#include "DreamCityData.h"
#include "DreamCityDctCompiler.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityStreetMaterialTests
{
	using namespace DreamCityTests;

	struct FSurfaceProblem
	{
		const TCHAR* Source;
		const TCHAR* Code;
		int32 Line;
		int32 Column;
	};

	const FDreamCitySurfaceMesh* FindKind(const UDreamCityData& Data, const EDreamCitySurfaceKind Kind)
	{
		return Data.Surfaces.FindByPredicate([Kind](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == Kind; });
	}
}

using namespace DreamCityStreetMaterialTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStreetMaterialsTest, "DreamCity.City.Surfaces.TheCityDrawsItsStreetsWithItsOwnMaterials",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStreetMaterialsTest::RunTest(const FString& Parameters)
{
	const FString Surfaces = TEXT("{\n    surfaces { Carriageway = material(\"/Game/City/MI_Asphalt\", Tile = 4m); Sidewalk = \"/Game/City/MI_Paving\"; }\n");
	FFileTable Files = SmallFiles();
	FString Text = SmallCity;
	const int32 Open = Text.Find(TEXT("{"));
	Text = Text.Left(Open) + Surfaces + Text.Mid(Open + 1);
	Files.Texts.Add(TEXT("Cities/Small.dct"), Text);
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), SmallSources(Files));
	if (!TestFalse(TEXT("it compiles"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityStreetMaterial* Asphalt = City.Definition.StreetMaterials.Find(TEXT("Carriageway"));
	const FDreamCityStreetMaterial* Paving = City.Definition.StreetMaterials.Find(TEXT("Sidewalk"));
	if (!TestTrue(TEXT("two kinds given"), City.Definition.StreetMaterials.Num() == 2 && Asphalt && Paving))
	{
		return false;
	}
	TestTrue(TEXT("the asphalt repeats every 4 m"), Asphalt->Material == TEXT("/Game/City/MI_Asphalt") && Asphalt->Tile == 400.0);
	TestTrue(TEXT("the paving every metre"), Paving->Material == TEXT("/Game/City/MI_Paving") && Paving->Tile == 100.0);

	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	UDreamCityData* Plain = NewObject<UDreamCityData>(GetTransientPackage());
	FDreamCityCompiledCity Bare = City;
	Bare.Definition.StreetMaterials.Reset();
	DreamCity::Project::Bake(Bare, Built, *Plain, [](const FString&) { return false; });
	UDreamCityData* Dressed = NewObject<UDreamCityData>(GetTransientPackage());
	DreamCity::Project::Bake(City, Built, *Dressed, [](const FString&) { return false; });

	const FDreamCitySurfaceMesh* Road = FindKind(*Dressed, EDreamCitySurfaceKind::Carriageway);
	const FDreamCitySurfaceMesh* PlainRoad = FindKind(*Plain, EDreamCitySurfaceKind::Carriageway);
	const FDreamCitySurfaceMesh* Walk = FindKind(*Dressed, EDreamCitySurfaceKind::Sidewalk);
	const FDreamCitySurfaceMesh* Crossing = FindKind(*Dressed, EDreamCitySurfaceKind::Crossing);
	if (!TestTrue(TEXT("carriageways and sidewalks both ways"), Road && PlainRoad && Walk && Road->UVs.Num() == PlainRoad->UVs.Num() && !Road->UVs.IsEmpty()))
	{
		return false;
	}
	TestEqual(TEXT("the carriageway asks for the city's asphalt"), DreamCity::SurfaceMaterialPath(*Road), FString(TEXT("/Game/City/MI_Asphalt")));
	TestEqual(TEXT("the sidewalk for its paving"), DreamCity::SurfaceMaterialPath(*Walk), FString(TEXT("/Game/City/MI_Paving")));
	if (Crossing)
	{
		TestEqual(TEXT("a kind not given keeps the plugin's"), DreamCity::SurfaceMaterialPath(*Crossing), FString(TEXT("/DreamCity/Materials/Streets/MI_Crossing")));
	}
	bool bScaled = true;
	for (int32 Index = 0; Index < Road->UVs.Num(); ++Index)
	{
		bScaled &= (Road->UVs[Index] * 4.0f).Equals(PlainRoad->UVs[Index], 0.05f);
	}
	TestTrue(TEXT("its texture coordinates, drawn in metres, are in repeats of 4 m"), bScaled);
	TestTrue(TEXT("its triangles are the same"), Road->Positions == PlainRoad->Positions && Road->Indices == PlainRoad->Indices);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityOpenGroundMaterialsTest, "DreamCity.City.Surfaces.PlazasAndParksHaveTheirOwnMaterials",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityOpenGroundMaterialsTest::RunTest(const FString& Parameters)
{
	const FDreamCityDctResult Result = DreamCity::Dct::Compile(TEXT("city A {\n  surfaces { Plaza = \"/Game/City/MI_Setts\"; Park = material(\"/Game/City/MI_Lawn\", Tile = 2m); }\n}"));
	TestFalse(TEXT("a plaza and a park are kinds of surface"), Result.HasErrors());
	const FDreamCityStreetMaterial* Setts = Result.City.StreetMaterials.Find(TEXT("Plaza"));
	const FDreamCityStreetMaterial* Lawn = Result.City.StreetMaterials.Find(TEXT("Park"));
	if (TestTrue(TEXT("both given"), Setts && Lawn))
	{
		TestTrue(TEXT("each with its material and tile"), Setts->Material == TEXT("/Game/City/MI_Setts") && Setts->Tile == 100.0 && Lawn->Material == TEXT("/Game/City/MI_Lawn") && Lawn->Tile == 200.0);
	}

	// Left to the plugin's, each has one of its own.
	for (const EDreamCitySurfaceKind Kind : { EDreamCitySurfaceKind::Plaza, EDreamCitySurfaceKind::Park })
	{
		FDreamCitySurfaceMesh Surface;
		Surface.Kind = Kind;
		TestEqual(TEXT("the plugin's material for the kind"), DreamCity::SurfaceMaterialPath(Surface),
			FString::Printf(TEXT("/DreamCity/Materials/Streets/MI_%s"), *StaticEnum<EDreamCitySurfaceKind>()->GetNameStringByValue(static_cast<int64>(Kind))));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStreetMaterialProblemsTest, "DreamCity.City.Surfaces.ProblemsAreReportedWhereTheyAre",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStreetMaterialProblemsTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::DctCodes;
	const FSurfaceProblem Problems[] =
	{
		{ TEXT("city A {\n  surfaces { Roof = \"/Game/M\"; }\n}"), UnknownArgument, 2, 14 },
		{ TEXT("city A {\n  surfaces { Building = \"/Game/M\"; }\n}"), UnknownArgument, 2, 14 },
		{ TEXT("city A {\n  surfaces { StreetPiece = \"/Game/M\"; }\n}"), UnknownArgument, 2, 14 },
		{ TEXT("city A {\n  surfaces { Sidewalk = Brick; }\n}"), WrongArgument, 2, 25 },
		{ TEXT("city A {\n  surfaces { Sidewalk = \"Game/M\"; }\n}"), WrongArgument, 2, 25 },
		{ TEXT("city A {\n  surfaces { Sidewalk = material(\"/Game/M\", Tile = 0m); }\n}"), WrongArgument, 2, 45 },
		{ TEXT("city A {\n  surfaces { Sidewalk = material(Tile = 2m); }\n}"), MissingArgument, 2, 25 },
		{ TEXT("city A {\n  surfaces { Sidewalk = \"/Game/M\"; Sidewalk = \"/Game/M\"; }\n}"), DuplicateArgument, 2, 36 },
		{ TEXT("city A {\n  surfaces { }\n  surfaces { }\n}"), DuplicateName, 3, 3 },
	};
	for (const FSurfaceProblem& Problem : Problems)
	{
		const FDreamCityDctResult Result = DreamCity::Dct::Compile(Problem.Source);
		const FDreamCityDiagnostic* Found = Result.Diagnostics.FindByPredicate([&Problem](const FDreamCityDiagnostic& Diagnostic)
		{
			return Diagnostic.Code == Problem.Code && Diagnostic.Line == Problem.Line && Diagnostic.Column == Problem.Column;
		});
		if (!TestNotNull(FString::Printf(TEXT("%s at %d:%d in: %s"), Problem.Code, Problem.Line, Problem.Column, *FString(Problem.Source).Replace(TEXT("\n"), TEXT(" | "))), Found))
		{
			for (const FDreamCityDiagnostic& Diagnostic : Result.Diagnostics)
			{
				AddInfo(Diagnostic.ToString());
			}
		}
	}
	// What is not a kind says every kind there is, the newest too, and not a building's nor a street piece's.
	const FDreamCityDctResult Unknown = DreamCity::Dct::Compile(TEXT("city A {\n  surfaces { Roof = \"/Game/M\"; }\n}"));
	const FDreamCityDiagnostic* Said = Unknown.Diagnostics.FindByPredicate([](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Code == UnknownArgument; });
	if (TestNotNull(TEXT("a kind that is not"), Said))
	{
		TestTrue(FString::Printf(TEXT("names every kind: %s"), *Said->Message), Said->Message.Contains(TEXT("Ground, Carriageway")) && Said->Message.Contains(TEXT("Cable"))
			&& Said->Message.Contains(TEXT("Kerb")) && Said->Message.Contains(TEXT("BusLane, "))
			&& Said->Message.EndsWith(TEXT(" or ") + StaticEnum<EDreamCitySurfaceKind>()->GetNameStringByIndex(StaticEnum<EDreamCitySurfaceKind>()->NumEnums() - 2)) && !Said->Message.Contains(TEXT("Building")) && !Said->Message.Contains(TEXT("StreetPiece")));
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
