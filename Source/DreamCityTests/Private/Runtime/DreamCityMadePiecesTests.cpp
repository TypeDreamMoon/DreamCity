// Copyright DreamMoon. All Rights Reserved.

// Lots whose fronts follow a curved road, faced with a pane bent along them (Fit = Deform): the bake makes those panes of
// triangles and keeps them, piece by piece, in the asset; the lots grown again from the asset alone draw them so, and the
// whole is the bake's buildings to the bit -- where, not given them, a lot grown again lays each pane on its chord.

#include "DreamCityBuildings.h"
#include "DreamCityData.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityBakedTown.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityMadePiecesTests
{
	using namespace DreamCityTests;

	FFileTable BentFiles(const FString& Mesh)
	{
		TArray<FString> Points;
		for (int32 Step = 0; Step <= 24; ++Step)
		{
			const double Angle = FMath::DegreesToRadians(-10.0 + 110.0 * Step / 24.0);
			Points.Add(FString::Printf(TEXT("(%.2fm, %.2fm)"), 80.0 * FMath::Cos(Angle), 80.0 * FMath::Sin(Angle)));
		}
		FFileTable Files;
		Files.Texts.Add(TEXT("Cities/Bent.dct"), FString::Printf(TEXT(R"DCT(import "@dreamcity/grammars/Bent.dcg";

city Bent(Seed = 4)
{
    Boundary = rect(Size = (240m, 240m), Center = (0m, 0m));
    network {
        Bend = line(%s, Class = Road);
        class Road { Width = 12m; Sidewalk = 4m; }
    }
    district All {
        Fill    = none;
        Lots    = subdivide(Frontage = 30m .. 40m, MaxDepth = 25m);
        Grammar = Bent;
    }
}
)DCT"), *FString::Join(Points, TEXT(", "))));
		Files.Texts.Add(TEXT("Lib/grammars/Bent.dcg"), TEXT(R"DCG(grammar Bent(Kit = "@dreamcity/kits/Bent")
{
    Lot   -> extrude(9m) Mass
    Mass  -> comp(Faces) { Front: Front  Side: Wall  Back: Wall  Top: Roof }
    Front -> mesh(Kit.Pane, Fit = Deform)
    Wall  -> nil
    Roof  -> poly(Material = "/Game/M_Roof")
}
)DCG"));
		Files.Texts.Add(TEXT("Lib/kits/Bent.dck"), FString::Printf(TEXT(R"DCK(kit "@dreamcity/kits/Bent"
{
    Pane { Mesh = "%s"; Size = (100cm, 30cm, 20cm); Materials = ("/Game/Test/M_Pane"); }
}
)DCK"), *Mesh));
		return Files;
	}
}

using namespace DreamCityTests;
using namespace DreamCityMadePiecesTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityMadePiecesTest, "DreamCity.Runtime.Expand.APieceTheBakeBentGrowsBentFromTheAsset",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityMadePiecesTest::RunTest(const FString& Parameters)
{
	const DreamCityTests::Grammar::FTestBoxMesh Box;
	if (!TestTrue(TEXT("a mesh to bend"), Box.IsValid()))
	{
		return false;
	}
	FFileTable Files = BentFiles(Box.Path());
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Bent.dct"), SmallSources(Files));
	for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
	{
		AddInfo(Diagnostic.ToString());
	}
	if (!TestFalse(TEXT("the city compiles"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage());
	const FString Path = Box.Path();
	DreamCity::Project::Bake(City, Built, *Data, [&Path](const FString& Mesh) { return Mesh == Path; });
	if (!TestTrue(FString::Printf(TEXT("the bake made some panes of triangles (%d)"), Data->MadePieces.Num()), Data->MadePieces.Num() > 0))
	{
		return false;
	}
	bool bSorted = true;
	for (int32 Index = 1; Index < Data->MadePieces.Num(); ++Index)
	{
		bSorted &= Data->MadePieces[Index - 1].Instance < Data->MadePieces[Index].Instance;
	}
	TestTrue(TEXT("kept by identity"), bSorted);
	TestTrue(TEXT("each with triangles"), !Data->MadePieces.ContainsByPredicate([](const FDreamCityMadePiece& Piece) { return Piece.Surfaces.IsEmpty() || Piece.Surfaces[0].Indices.IsEmpty(); }));

	// Every lot grown again from the asset alone, gathered as the bake gathers: given what the bake made, the bake's
	// buildings to the bit; not given it, each bent pane on its chord.
	const auto Grow = [&Data](const bool bMade, TArray<FDreamCitySurfaceMesh>& Surfaces, TArray<FDreamCityInstanceGroup>& Instances)
	{
		FDreamCityBuildingTarget Whole(Surfaces, Instances);
		if (bMade)
		{
			Whole.MadeOf = [&Data](const FDreamCityId& Instance) { return Data->FindMadePiece(Instance); };
		}
		for (const FDreamCityLot& Lot : Data->Lots)
		{
			if (!Data->IsDetached(Lot.Id))
			{
				Whole.Add(DreamCity::GrowBuilding(Lot, Data->Expansion));
			}
		}
	};
	const TArray<FDreamCitySurfaceMesh> Baked = Data->Surfaces.FilterByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Building; });
	TArray<FDreamCitySurfaceMesh> Surfaces;
	TArray<FDreamCityInstanceGroup> Instances;
	Grow(true, Surfaces, Instances);
	TestTrue(TEXT("grown with what the bake made: its pieces"), SameGroups(Instances, Data->Instances));
	TestTrue(TEXT("and its surfaces, triangle for triangle"), SameSurfaces(Surfaces, Baked));
	TArray<FDreamCitySurfaceMesh> Chorded;
	TArray<FDreamCityInstanceGroup> OnChords;
	Grow(false, Chorded, OnChords);
	TestFalse(TEXT("grown without it, the panes lie on their chords"), SameGroups(OnChords, Data->Instances));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityMadePiecesTintTest, "DreamCity.Runtime.Expand.APieceTheBakeBentCarriesItsTintInItsColours",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityMadePiecesTintTest::RunTest(const FString& Parameters)
{
	const DreamCityTests::Grammar::FTestBoxMesh Box;
	if (!TestTrue(TEXT("a mesh to bend"), Box.IsValid()))
	{
		return false;
	}
	const FString Path = Box.Path();
	// The same panes, bent, once plain and once tinted rust.
	const auto Baked = [this, &Path](const bool bTinted)
	{
		FFileTable Files = BentFiles(Path);
		if (bTinted)
		{
			FString& Grammar = Files.Texts[TEXT("Lib/grammars/Bent.dcg")];
			Grammar = Grammar.Replace(TEXT("mesh(Kit.Pane, Fit = Deform)"), TEXT("mesh(Kit.Pane, Fit = Deform, Tint = Rust)"));
			FString& Kit = Files.Texts[TEXT("Lib/kits/Bent.dck")];
			Kit = Kit.Replace(TEXT("{\n    Pane"), TEXT("{\n    color Rust = \"#B7552A\";\n    Pane"));
		}
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Bent.dct"), SmallSources(Files));
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			AddInfo(Diagnostic.ToString());
		}
		UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage());
		if (!City.HasErrors())
		{
			DreamCity::Project::Bake(City, DreamCity::Project::BuildCity(City), *Data, [&Path](const FString& Mesh) { return Mesh == Path; });
		}
		return Data;
	};
	const UDreamCityData* Plain = Baked(false);
	const UDreamCityData* Tinted = Baked(true);
	if (!TestTrue(TEXT("both bent their panes, alike"), Plain->MadePieces.Num() > 0 && Plain->MadePieces.Num() == Tinted->MadePieces.Num()))
	{
		return false;
	}
	// Each corner's colour the plain one's times the tint, in linear terms; its alpha as it was.
	const FLinearColor Rust = FLinearColor::FromSRGBColor(FColor(0xB7, 0x55, 0x2A));
	int32 Corners = 0;
	int32 Wrong = 0;
	for (int32 Piece = 0; Piece < Plain->MadePieces.Num(); ++Piece)
	{
		const TArray<FDreamCitySurfaceMesh>& Before = Plain->MadePieces[Piece].Surfaces;
		const TArray<FDreamCitySurfaceMesh>& After = Tinted->MadePieces[Piece].Surfaces;
		for (int32 Surface = 0; Surface < Before.Num() && Surface < After.Num(); ++Surface)
		{
			for (int32 Corner = 0; Corner < After[Surface].Positions.Num(); ++Corner)
			{
				++Corners;
				const FLinearColor Was = Before[Surface].Colors.IsValidIndex(Corner) ? FLinearColor::FromSRGBColor(Before[Surface].Colors[Corner]) : FLinearColor::White;
				const FLinearColor Now = After[Surface].Colors.IsValidIndex(Corner) ? FLinearColor::FromSRGBColor(After[Surface].Colors[Corner]) : FLinearColor::White;
				Wrong += FMath::IsNearlyEqual(Now.R, Was.R * Rust.R, 0.02f) && FMath::IsNearlyEqual(Now.G, Was.G * Rust.G, 0.02f) && FMath::IsNearlyEqual(Now.B, Was.B * Rust.B, 0.02f)
					&& FMath::IsNearlyEqual(Now.A, Was.A, 0.02f) ? 0 : 1;
			}
		}
	}
	TestTrue(FString::Printf(TEXT("corners of bent panes (%d)"), Corners), Corners > 0);
	TestEqual(TEXT("each tinted as an instance would be"), Wrong, 0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
