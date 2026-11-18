// Copyright DreamMoon. All Rights Reserved.

// The library's two wards (@dreamcity/cities/Wards, Wards.dcg), one kept and one let go on the same grid: the ward let go is
// strewn with litter, stained, patched and puddled, its buildings, lamps and benches grimy and its squares littered; the
// kept ward's streets and squares lie clean and its buildings are clean.
// Dressed for autumn, leaves fall in both, the kept ward's streets strewn with nothing else; dressed for winter, their
// gutters are heaped with snow and their trees bare. A walk-up's shop fronts and corner piers stand on its fronts alone, its
// back a plain wall, every piece of a front where it stood when they stood on every face, and nothing of the wards hidden.

#include "DreamCityAudit.h"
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

	/** The files on disk with the library's walk-up as it was: its shop fronts and every storey's corner piers on every face,
	 *  a side or back as a front. Says whether it found the rules it puts that back in place of. */
	class FDressedAllRoundFiles final : public IDreamCityTextFiles
	{
	public:
		virtual bool Read(const FString& File, FString& OutText) const override
		{
			if (!FFileHelper::LoadFileToString(OutText, *File))
			{
				return false;
			}
			if (FPaths::GetCleanFilename(File) == TEXT("Wards.dcg"))
			{
				OutText.ReplaceInline(TEXT("\r\n"), TEXT("\n"), ESearchCase::CaseSensitive);
				const TCHAR* const Ground =
					TEXT("    L00(Size = 480cm) when edge.Front && scope.size.x < 4.2m -> split(X, Fit = Pitch) \"[L00_FC][L00_LC]\"\n")
					TEXT("    L00 when edge.Front -> split(X) \"[L00_FC][L00_FS2]+[L00_LC]\"\n")
					TEXT("    L00 -> mesh(Kit.L06_Window_01, Fit = Tile, Offset = (0, 0, -30cm))\n");
				const TCHAR* const GroundWas =
					TEXT("    L00(Size = 480cm) when scope.size.x < 4.2m -> split(X, Fit = Pitch) \"[L00_FC][L00_LC]\"\n")
					TEXT("    L00 -> split(X) \"[L00_FC][L00_FS2]+[L00_LC]\"\n");
				const TCHAR* const Upper =
					TEXT("    L06(Size = 360cm, Scalable) when edge.Front && scope.size.x < 4.2m -> split(X, Fit = Pitch) \"[L06_FC][L06_LC]\"\n")
					TEXT("    L06 when edge.Front -> split(X) \"[L06_FC][L06_W1]+[L06_LC]\"\n")
					TEXT("    L06 -> mesh(Kit.L06_Window_01, Fit = Tile, Offset = (0, 0, -30cm))\n");
				const TCHAR* const UpperWas =
					TEXT("    L06(Size = 360cm, Scalable) when scope.size.x < 4.2m -> split(X, Fit = Pitch) \"[L06_FC][L06_LC]\"\n")
					TEXT("    L06 -> split(X) \"[L06_FC][L06_W1]+[L06_LC]\"\n");
				const TCHAR* const Back = TEXT("  Back: Blank  Top: Roof }");
				const TCHAR* const BackWas = TEXT("  Back: Wall  Top: Roof }");
				const TCHAR* const Blank = TEXT("    Blank -> poly(Material = \"/DreamCity/Kits/Materials/MI_Wall\")\n");
				bFound = OutText.Contains(Ground, ESearchCase::CaseSensitive) && OutText.Contains(Upper, ESearchCase::CaseSensitive)
					&& OutText.Contains(Back, ESearchCase::CaseSensitive) && OutText.Contains(Blank, ESearchCase::CaseSensitive);
				OutText.ReplaceInline(Ground, GroundWas, ESearchCase::CaseSensitive);
				OutText.ReplaceInline(Upper, UpperWas, ESearchCase::CaseSensitive);
				OutText.ReplaceInline(Back, BackWas, ESearchCase::CaseSensitive);
				OutText.ReplaceInline(Blank, TEXT(""), ESearchCase::CaseSensitive);
			}
			return true;
		}

		mutable bool bFound = false;
	};

	/** The category of the footprint edge a piece on a face of a building on Lot stands over: the edge whose outward normal
	 *  is nearest the way the piece faces out -- a face's piece runs along it in X, up it in Y and out of it in Z. A piece
	 *  that faces up, a roof's, stands over none: TOptional() for it. */
	TOptional<EDreamCityEdgeCategory> FaceOf(const FDreamCityLot& Lot, const FDreamCityGrammarInstance& Piece)
	{
		const FVector Out = Piece.Transform.GetRotation().RotateVector(FVector::ZAxisVector);
		if (FMath::Abs(Out.Z) > 0.5)
		{
			return TOptional<EDreamCityEdgeCategory>();
		}
		const FVector2D Facing = FVector2D(Out.X, Out.Y).GetSafeNormal();
		FVector2D Middle = FVector2D::ZeroVector;
		for (const FVector2D& Corner : Lot.Polygon)
		{
			Middle += Corner / double(FMath::Max(Lot.Polygon.Num(), 1));
		}
		EDreamCityEdgeCategory Category = EDreamCityEdgeCategory::Side;
		double Best = -2.0;
		for (int32 Index = 0; Index < Lot.Polygon.Num() && Index < Lot.Edges.Num(); ++Index)
		{
			const FVector2D A = Lot.Polygon[Index];
			const FVector2D B = Lot.Polygon[(Index + 1) % Lot.Polygon.Num()];
			FVector2D Normal = FVector2D(B.Y - A.Y, A.X - B.X).GetSafeNormal();
			if (FVector2D::DotProduct(Normal, (A + B) * 0.5 - Middle) < 0.0)
			{
				Normal = -Normal;
			}
			const double Along = FVector2D::DotProduct(Normal, Facing);
			if (Along > Best)
			{
				Best = Along;
				Category = Lot.Edges[Index].Category;
			}
		}
		return TOptional<EDreamCityEdgeCategory>(Category);
	}

	/** Whether a piece stands on a front of the building on Lot. */
	bool OnFront(const FDreamCityLot& Lot, const FDreamCityGrammarInstance& Piece)
	{
		const TOptional<EDreamCityEdgeCategory> Face = FaceOf(Lot, Piece);
		return Face.IsSet() && Face.GetValue() == EDreamCityEdgeCategory::Front;
	}

	/** Whether two pieces are one, placed and drawn to the bit alike. */
	bool SamePiece(const FDreamCityGrammarInstance& A, const FDreamCityGrammarInstance& B)
	{
		return A.Slot == B.Slot && A.Asset == B.Asset && A.Rule == B.Rule && A.Scope == B.Scope
			&& A.Transform.GetTranslation() == B.Transform.GetTranslation() && A.Transform.GetRotation() == B.Transform.GetRotation()
			&& A.Transform.GetScale3D() == B.Transform.GetScale3D() && A.Material == B.Material && A.Materials == B.Materials
			&& A.bTinted == B.bTinted && A.Tint == B.Tint && A.Grime == B.Grime && A.Rise == B.Rise && A.Clip == B.Clip;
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLibraryWardsFrontsTest, "DreamCity.Library.Wards.AWalkUpsShopFrontsAreOnItsFrontsAndItsFrontsAsTheyWere",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLibraryWardsFrontsTest::RunTest(const FString& Parameters)
{
	// The wards as the library builds them, and as they were built with the walk-up's shop fronts and piers on every face.
	const FAssetMeshes Meshes;
	FString File;
	FDreamCityPackages::Default().Resolve(TEXT("@dreamcity/cities/Wards"), TEXT(".dct"), File);
	FDreamCityProjectSources Sources;
	Sources.Meshes = &Meshes;
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(File, Sources);
	const FDressedAllRoundFiles AllRound;
	FDreamCityProjectSources WasSources;
	WasSources.Meshes = &Meshes;
	WasSources.Files = &AllRound;
	const FDreamCityCompiledCity WasCity = DreamCity::Project::CompileCity(File, WasSources);
	TestTrue(TEXT("the walk-up's rules for its ground storey are found, to put back as they were"), AllRound.bFound);
	for (const FDreamCityCompiledCity* Each : { &City, &WasCity })
	{
		for (const FDreamCityDiagnostic& Diagnostic : Each->Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				AddError(Diagnostic.ToString());
			}
		}
	}
	if (!TestFalse(TEXT("the wards compile, now and as they were"), City.HasErrors() || WasCity.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityBuiltCity Was = DreamCity::Project::BuildCity(WasCity);
	if (!TestEqual(TEXT("on the same lots"), Built.Layout.Lots.Num(), Was.Layout.Lots.Num()) || Built.Buildings.Num() != Was.Buildings.Num())
	{
		return false;
	}

	// What a front has and a side or back no longer: the ground storey's pier and shop front, an upper storey's corner pier.
	const FName Pier(TEXT("L00_CornerEx"));
	const FName ShopFront(TEXT("L00_Foundation_02"));
	const FName Corner(TEXT("L06_CornerEx"));
	const auto IsFrontPiece = [&](const FDreamCityGrammarInstance& Piece) { return Piece.Slot == Pier || Piece.Slot == ShopFront || Piece.Slot == Corner; };

	// Every piece on a front built now is the piece that stood there, to the bit; none that stood on a front is gone.
	TMap<FDreamCityId, const FDreamCityGrammarInstance*> Now;
	int32 NowOnFronts = 0;
	int32 OnBacks = 0;
	int32 FrontPiecesOnFronts = 0;
	int32 FrontPiecesElsewhere = 0;
	for (int32 Lot = 0; Lot < Built.Buildings.Num(); ++Lot)
	{
		const FDreamCityLot& Footprint = Built.Layout.Lots[Lot];
		for (const FDreamCityGrammarInstance& Piece : Built.Buildings[Lot].Instances)
		{
			Now.Add(Piece.Instance, &Piece);
			const TOptional<EDreamCityEdgeCategory> Face = FaceOf(Footprint, Piece);
			const bool bOnFront = OnFront(Footprint, Piece);
			NowOnFronts += bOnFront ? 1 : 0;
			OnBacks += Face.IsSet() && Face.GetValue() == EDreamCityEdgeCategory::Back ? 1 : 0;
			if (IsFrontPiece(Piece))
			{
				(bOnFront ? FrontPiecesOnFronts : FrontPiecesElsewhere) += 1;
			}
		}
	}
	int32 Fronts = 0;
	int32 FrontsChanged = 0;
	int32 FrontsGone = 0;
	TMap<FName, int32> Taken;
	for (int32 Lot = 0; Lot < Was.Buildings.Num(); ++Lot)
	{
		for (const FDreamCityGrammarInstance& Piece : Was.Buildings[Lot].Instances)
		{
			const FDreamCityGrammarInstance* const* After = Now.Find(Piece.Instance);
			if (OnFront(Was.Layout.Lots[Lot], Piece))
			{
				++Fronts;
				FrontsGone += After ? 0 : 1;
				FrontsChanged += After && !SamePiece(Piece, **After) ? 1 : 0;
			}
			else if (IsFrontPiece(Piece) && !After)
			{
				++Taken.FindOrAdd(Piece.Slot);
			}
		}
	}
	AddInfo(FString::Printf(TEXT("%d pieces on fronts, %d of them shop fronts and piers; taken off sides and backs: %d piers and %d shop fronts on the ground, %d corner piers over it"),
		Fronts, FrontPiecesOnFronts, Taken.FindRef(Pier), Taken.FindRef(ShopFront), Taken.FindRef(Corner)));
	TestTrue(TEXT("the wards have fronts"), Fronts > 1000);
	TestEqual(TEXT("every piece on a front is the piece that stood there, where it stood and as it was"), FrontsChanged, 0);
	TestEqual(TEXT("none that stood on a front is gone"), FrontsGone, 0);
	TestEqual(TEXT("and none is put up on one"), NowOnFronts, Fronts);
	TestTrue(TEXT("the piers and shop fronts of sides and backs are taken off"), Taken.FindRef(Pier) > 0 && Taken.FindRef(ShopFront) > 0 && Taken.FindRef(Corner) > 0);
	TestTrue(TEXT("the shop fronts and piers left all stand on fronts"), FrontPiecesOnFronts > 0 && FrontPiecesElsewhere == 0);
	TestEqual(TEXT("a back is a plain wall, nothing of the kit on it"), OnBacks, 0);

	// Baked, nothing of the wards is shut in a building or sunk under the ground.
	UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient);
	DreamCity::Project::Bake(City, Built, *Data, [](const FString& Mesh) { return true; });
	const FDreamCityAudit Audit = DreamCity::Project::AuditCity(*Data);
	for (int32 Index = 0; Index < Audit.Hidden.Num() && Index < 5; ++Index)
	{
		const FDreamCityAuditHidden& Hidden = Audit.Hidden[Index];
		AddInfo(FString::Printf(TEXT("hidden: %s at (%.0f, %.0f, %.0f)"), *Hidden.Mesh, Hidden.Location.X, Hidden.Location.Y, Hidden.Location.Z));
	}
	TestEqual(TEXT("the audit finds nothing of the wards hidden"), Audit.Hidden.Num(), 0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
