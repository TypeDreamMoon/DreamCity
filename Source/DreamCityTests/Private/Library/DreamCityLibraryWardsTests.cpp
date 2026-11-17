// Copyright DreamMoon. All Rights Reserved.

// The library's two wards (@dreamcity/cities/Wards, Wards.dcg), one kept and one let go on the same grid: the ward let go is
// strewn with litter, stained, patched and puddled, its buildings, lamps and benches grimy and its squares littered; the
// kept ward's streets and squares lie clean and its buildings are clean.
// Dressed for autumn, leaves fall in both, the kept ward's streets strewn with nothing else; dressed for winter, their
// gutters are heaped with snow and their trees bare.

#include "DreamCityData.h"
#include "DreamCityDckCompiler.h"
#include "DreamCityProject.h"
#include "Engine/StaticMesh.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLibraryWardsTests
{
	/** Mesh bounds from the assets, as the commandlet reads them. */
	class FAssetMeshes final : public IDreamCityDckMeshes
	{
	public:
		virtual bool Bounds(const FString& Path, FBox& OutBounds) const override
		{
			const FString Object = Path.Contains(TEXT(".")) ? Path : Path + TEXT(".") + FPackageName::GetShortName(Path);
			const UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Object, nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (Mesh)
			{
				OutBounds = Mesh->GetBoundingBox();
			}
			return Mesh != nullptr;
		}
	};

	/** The files on disk, the library's wards dressed for a season: Season said before their Boundary. */
	class FSeasonedFiles final : public IDreamCityTextFiles
	{
	public:
		explicit FSeasonedFiles(const TCHAR* InSeason)
			: Season(InSeason)
		{
		}

		virtual bool Read(const FString& File, FString& OutText) const override
		{
			if (!FFileHelper::LoadFileToString(OutText, *File))
			{
				return false;
			}
			if (FPaths::GetCleanFilename(File) == TEXT("Wards.dct"))
			{
				OutText = OutText.Replace(TEXT("    Boundary ="), *FString::Printf(TEXT("    Season = %s;\n    Boundary ="), Season), ESearchCase::CaseSensitive);
			}
			return true;
		}

	private:
		const TCHAR* Season;
	};

	/** The wards dressed for Season, built: none for none. */
	FDreamCityBuiltCity BuildWards(const IDreamCityDckMeshes& Meshes, const TCHAR* Season, FDreamCityCompiledCity& OutCity)
	{
		const FSeasonedFiles Files(Season);
		FDreamCityProjectSources Sources;
		Sources.Meshes = &Meshes;
		Sources.Files = &Files;
		FString File;
		FDreamCityPackages::Default().Resolve(TEXT("@dreamcity/cities/Wards"), TEXT(".dct"), File);
		OutCity = DreamCity::Project::CompileCity(File, Sources);
		return OutCity.HasErrors() ? FDreamCityBuiltCity() : DreamCity::Project::BuildCity(OutCity);
	}

	/** How many pieces of a slot lie in the dressing west of X = -15 m and east of 15 m: the ward let go, and the kept one. */
	FIntPoint CountInWards(const FDreamCityBuiltCity& Built, const FName Slot)
	{
		FIntPoint Count(0, 0);
		for (const FDreamCityDressedStreet& Street : Built.Streets)
		{
			for (const FDreamCityGrammarInstance& Instance : Street.Output.Instances)
			{
				const double X = Instance.Transform.GetLocation().X;
				if (Instance.Slot == Slot)
				{
					Count.X += X < -1500.0 ? 1 : 0;
					Count.Y += X > 1500.0 ? 1 : 0;
				}
			}
		}
		return Count;
	}

	/** What lies about a ward, and how grimy what stands in it is. */
	struct FWard
	{
		int32 Litter = 0;
		int32 Oil = 0;
		int32 Patches = 0;
		int32 Puddles = 0;
		int32 SquareLitter = 0;
		int32 Squares = 0;
		int32 Buildings = 0;
		double BuildingGrime = 0.0;
		int32 Furniture = 0;
		double FurnitureGrime = 0.0;
	};
}

using namespace DreamCityLibraryWardsTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLibraryWardsTest, "DreamCity.Library.Wards.AWardLetGoIsStrewnAndGrimyAndAKeptOneLiesClean",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLibraryWardsTest::RunTest(const FString& Parameters)
{
	const FAssetMeshes Meshes;
	FDreamCityProjectSources Sources;
	Sources.Meshes = &Meshes;
	FString File;
	FDreamCityPackages::Default().Resolve(TEXT("@dreamcity/cities/Wards"), TEXT(".dct"), File);
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(File, Sources);
	for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
	{
		if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error || Diagnostic.Code.StartsWith(TEXT("DCK")))
		{
			AddError(Diagnostic.ToString());
		}
	}
	if (!TestFalse(TEXT("the wards compile"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	for (const FDreamCityDiagnostic& Diagnostic : Built.Diagnostics)
	{
		if (FPaths::GetCleanFilename(Diagnostic.File) == TEXT("Wards.dcg"))
		{
			AddError(Diagnostic.ToString());
		}
	}

	// The ward let go lies west of X = 0, the kept one east; what lies within 15 m of the line between is neither's.
	FWard West;
	FWard East;
	const auto WardOf = [&West, &East](const FVector& At) -> FWard*
	{
		return At.X < -1500.0 ? &West : At.X > 1500.0 ? &East : nullptr;
	};
	// What a street drops lies in a gutter, 45 cm in from a kerb at most, or on a sidewalk: never on its lanes.
	int32 OnLanes = 0;
	for (const FDreamCityDressedStreet& Street : Built.Streets)
	{
		if (Street.Source != EDreamCityDressingSource::Street)
		{
			continue;
		}
		const FDreamCityRoadSection& Section = Street.Piece.Section;
		for (int32 Index = 0; Index < Street.Output.Instances.Num() && Index < Street.InstanceAcross.Num(); ++Index)
		{
			const FName Slot = Street.Output.Instances[Index].Slot;
			const double Across = Street.InstanceAcross[Index];
			if ((Slot == TEXT("Leaf") || Slot == TEXT("Paper") || Slot == TEXT("Butt")) && Across > Section.RoadFrom + 46.0 && Across < Section.RoadTo - 46.0)
			{
				if (OnLanes++ == 0)
				{
					AddInfo(FString::Printf(TEXT("a %s on the lanes of %s, %.1f cm across a carriageway from %.1f to %.1f: %s"), *Slot.ToString(), *Street.Profile.ToString(), Across,
						Section.RoadFrom, Section.RoadTo, *Street.Output.Instances[Index].Path));
				}
			}
		}
	}
	TestEqual(TEXT("what the streets drop lies in their gutters and on their sidewalks"), OnLanes, 0);

	for (const FDreamCityDressedStreet& Street : Built.Streets)
	{
		const bool bSquare = Street.Source == EDreamCityDressingSource::Plaza;
		if (bSquare && !Street.Output.Instances.IsEmpty())
		{
			if (FWard* Ward = WardOf(Street.Output.Instances[0].Transform.GetLocation()))
			{
				++Ward->Squares;
			}
		}
		for (const FDreamCityGrammarInstance& Instance : Street.Output.Instances)
		{
			FWard* Ward = WardOf(Instance.Transform.GetLocation());
			if (!Ward)
			{
				continue;
			}
			const FName Slot = Instance.Slot;
			const bool bLitter = Slot == TEXT("Leaf") || Slot == TEXT("Paper") || Slot == TEXT("Butt");
			(bSquare ? Ward->SquareLitter : Ward->Litter) += bLitter ? 1 : 0;
			Ward->Oil += !bSquare && Slot == TEXT("Stain") ? 1 : 0;
			Ward->Patches += Slot == TEXT("Patch") ? 1 : 0;
			Ward->Puddles += Slot == TEXT("Puddle") ? 1 : 0;
			if (Slot == TEXT("Lamp") || Slot == TEXT("Bench"))
			{
				++Ward->Furniture;
				Ward->FurnitureGrime += Instance.Grime;
			}
		}
	}
	for (const FDreamCityGrammarOutput& Building : Built.Buildings)
	{
		for (const FDreamCityGrammarInstance& Instance : Building.Instances)
		{
			if (FWard* Ward = WardOf(Instance.Transform.GetLocation()))
			{
				++Ward->Buildings;
				Ward->BuildingGrime += Instance.Grime;
			}
		}
	}
	AddInfo(FString::Printf(TEXT("let go: %d litter, %d oil, %d patches, %d puddles, %d squares with %d litter; kept: %d litter, %d oil, %d patches, %d puddles, %d squares with %d litter"),
		West.Litter, West.Oil, West.Patches, West.Puddles, West.Squares, West.SquareLitter, East.Litter, East.Oil, East.Patches, East.Puddles, East.Squares, East.SquareLitter));

	TestTrue(TEXT("both wards are built and dressed"), West.Buildings > 1000 && East.Buildings > 1000 && West.Furniture > 20 && East.Furniture > 20);
	TestTrue(TEXT("the gutters of the ward let go are strewn"), West.Litter > 1000);
	TestEqual(TEXT("the kept ward's are clean"), East.Litter, 0);
	TestTrue(TEXT("there is more oil on its lanes"), West.Oil > 2 * East.Oil && East.Oil > 0);
	TestTrue(TEXT("its old asphalt is patched, the kept ward's newer is not"), West.Patches > 10 && East.Patches == 0);
	TestTrue(TEXT("a puddle lies here and there in it, none in the kept ward"), West.Puddles > 0 && East.Puddles == 0);
	TestTrue(TEXT("each ward has a square"), West.Squares > 0 && East.Squares > 0);
	TestTrue(TEXT("the ward let go's squares are littered, the kept ward's not"), West.SquareLitter > 100 && East.SquareLitter == 0);
	// The ward let go is kept to 0.15: what says no grime of its own is 0.85 grimy.
	TestTrue(FString::Printf(TEXT("its buildings are grimy (%.3f)"), West.BuildingGrime / West.Buildings), West.BuildingGrime / West.Buildings > 0.8);
	TestTrue(FString::Printf(TEXT("the kept ward's clean, but for their roofs (%.3f)"), East.BuildingGrime / East.Buildings), East.BuildingGrime / East.Buildings < 0.05);
	TestTrue(TEXT("its lamps and benches are grimy, the kept ward's clean"), FMath::IsNearlyEqual(West.FurnitureGrime / West.Furniture, 0.85, 1e-4) && East.FurnitureGrime == 0.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLibraryWardsSeasonsTest, "DreamCity.Library.Wards.InAutumnLeavesFallInBothWardsAndInWinterSnowLiesHeaped",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLibraryWardsSeasonsTest::RunTest(const FString& Parameters)
{
	const FAssetMeshes Meshes;
	FDreamCityCompiledCity Summer;
	FDreamCityCompiledCity Autumn;
	FDreamCityCompiledCity Winter;
	const FDreamCityBuiltCity InSummer = BuildWards(Meshes, TEXT("Summer"), Summer);
	const FDreamCityBuiltCity InAutumn = BuildWards(Meshes, TEXT("Autumn"), Autumn);
	const FDreamCityBuiltCity InWinter = BuildWards(Meshes, TEXT("Winter"), Winter);
	for (const FDreamCityCompiledCity* City : { &Summer, &Autumn, &Winter })
	{
		for (const FDreamCityDiagnostic& Diagnostic : City->Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error || Diagnostic.Code.StartsWith(TEXT("DCK")))
			{
				AddError(Diagnostic.ToString());
			}
		}
		if (!TestFalse(TEXT("the wards compile dressed for a season"), City->HasErrors()))
		{
			return false;
		}
	}
	const FIntPoint SummerLeaves = CountInWards(InSummer, TEXT("Leaf"));
	const FIntPoint AutumnLeaves = CountInWards(InAutumn, TEXT("Leaf"));
	AddInfo(FString::Printf(TEXT("leaves in summer: %d let go, %d kept; in autumn: %d let go, %d kept"), SummerLeaves.X, SummerLeaves.Y, AutumnLeaves.X, AutumnLeaves.Y));
	TestTrue(TEXT("in autumn more leaves lie in the ward let go"), AutumnLeaves.X > SummerLeaves.X * 2);
	TestTrue(TEXT("and the kept ward's streets, bare in summer, are strewn with them"), SummerLeaves.Y == 0 && AutumnLeaves.Y > 0);
	const FIntPoint KeptPaper = CountInWards(InAutumn, TEXT("Paper")) + CountInWards(InAutumn, TEXT("Butt"));
	TestEqual(TEXT("with nothing but leaves"), KeptPaper.Y, 0);
	const FIntPoint Piles = CountInWards(InWinter, TEXT("SnowPile"));
	AddInfo(FString::Printf(TEXT("snow heaped in winter: %d let go, %d kept"), Piles.X, Piles.Y));
	TestTrue(TEXT("in winter snow lies heaped along the kerbs of both"), Piles.X > 0 && Piles.Y > 0);
	TestEqual(TEXT("and in no other season"), (CountInWards(InAutumn, TEXT("SnowPile")) + CountInWards(InSummer, TEXT("SnowPile"))).X, 0);
	const FDreamCityKit* Street = Winter.Kits.Find(TEXT("@dreamcity/kits/Street"));
	const int32 Tree = Street ? Street->FindSlot(TEXT("Tree")) : INDEX_NONE;
	TestTrue(TEXT("its trees bare in winter"), Tree != INDEX_NONE && Street->Slots[Tree].Mesh == TEXT("/DreamCity/Kits/Street/SM_TreeBare"));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
