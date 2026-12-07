// Copyright DreamMoon. All Rights Reserved.

// The library's kits against the meshes made for them (-run=DreamCityKitMeshes, in the plugin's content): every slot
// names a mesh that is there, each mesh fills exactly the box its slot gives, every material a slot or a palette names
// is there, and the island compiles with them read from the assets, its polygons' materials and every street surface's
// there too; its arterials and collectors are dressed by the library's street profiles, and their junctions' corners by
// its corner profile.

#include "DreamCityData.h"
#include "DreamCityDcgCompiler.h"
#include "DreamCityDckCompiler.h"
#include "DreamCityProject.h"
#include "Engine/StaticMesh.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "MaterialShared.h"
#include "Materials/MaterialInterface.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLibraryKitTests
{
	/** "/DreamCity/Kits/Tower/SM_Wall" names the asset "/DreamCity/Kits/Tower/SM_Wall.SM_Wall". */
	FString ObjectPathOf(const FString& Path)
	{
		return Path.Contains(TEXT(".")) ? Path : Path + TEXT(".") + FPackageName::GetShortName(Path);
	}

	UStaticMesh* LoadMesh(const FString& Path)
	{
		return LoadObject<UStaticMesh>(nullptr, *ObjectPathOf(Path), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}

	/** Mesh bounds from the assets, as the commandlet reads them. */
	class FAssetMeshes final : public IDreamCityDckMeshes
	{
	public:
		virtual bool Bounds(const FString& Path, FBox& OutBounds) const override
		{
			const UStaticMesh* Mesh = LoadMesh(Path);
			if (Mesh)
			{
				OutBounds = Mesh->GetBoundingBox();
			}
			return Mesh != nullptr;
		}
	};

	FString LibraryFile(const TCHAR* Package, const TCHAR* Extension)
	{
		FString File;
		FDreamCityPackages::Default().Resolve(Package, Extension, File);
		return File;
	}
}

namespace DreamCityLibraryKitTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLibraryKitMeshesTest, "DreamCity.Library.KitsCompileAgainstTheirMeshes",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLibraryKitMeshesTest::RunTest(const FString& Parameters)
{
	const FAssetMeshes Meshes;
	for (const TCHAR* Package : { TEXT("@dreamcity/kits/Tower"), TEXT("@dreamcity/kits/Kyoto_A"), TEXT("@dreamcity/kits/Medieval"), TEXT("@dreamcity/kits/Street"),
		TEXT("@dreamcity/kits/Interior"), TEXT("@dreamcity/kits/Transit") })
	{
		FString Source;
		if (!TestTrue(FString::Printf(TEXT("%s is in the library"), Package), FFileHelper::LoadFileToString(Source, *LibraryFile(Package, TEXT(".dck")))))
		{
			continue;
		}
		const FDreamCityDckResult Result = DreamCity::Dck::Compile(Source, &Meshes);
		for (const FDreamCityDiagnostic& Diagnostic : Result.Diagnostics)
		{
			AddError(FString::Printf(TEXT("%s: %s"), Package, *Diagnostic.ToString()));
		}
		const FDreamCityKit* Kit = Result.Find(Package);
		if (!TestNotNull(FString::Printf(TEXT("%s compiles"), Package), Kit))
		{
			continue;
		}
		for (const FDreamCityKitPalette& Palette : Kit->Palettes)
		{
			for (const FString& Material : Palette.Materials)
			{
				TestNotNull(*FString::Printf(TEXT("%s's palette %s has %s"), Package, *Palette.Name.ToString(), *Material),
					LoadObject<UMaterialInterface>(nullptr, *ObjectPathOf(Material), nullptr, LOAD_NoWarn | LOAD_Quiet));
			}
		}
		for (const FDreamCityKitSlot& Slot : Kit->Slots)
		{
			// A pack lays its pieces, each of a slot of its own: it has no mesh.
			if (Slot.IsPack())
			{
				continue;
			}
			const FString What = FString::Printf(TEXT("%s.%s"), Package, *Slot.Name.ToString());
			const UStaticMesh* Mesh = Slot.Mesh.IsEmpty() ? nullptr : LoadMesh(Slot.Mesh);
			if (!TestNotNull(*FString::Printf(TEXT("%s has its mesh (%s)"), *What, *Slot.Mesh), Mesh))
			{
				continue;
			}

			// The mesh's bounds, turned into the scope's axes, are the slot's box about its pivot.
			const FBox Bounds = Mesh->GetBoundingBox();
			FBox Box(ForceInit);
			for (int32 Corner = 0; Corner < 8; ++Corner)
			{
				Box += Slot.MeshRotation.RotateVector(FVector((Corner & 1) ? Bounds.Max.X : Bounds.Min.X, (Corner & 2) ? Bounds.Max.Y : Bounds.Min.Y, (Corner & 4) ? Bounds.Max.Z : Bounds.Min.Z));
			}
			// A decal is a flat piece facing up out of its box's top.
			if (Slot.bDecal)
			{
				TestTrue(*FString::Printf(TEXT("%s lies flat on its box's top: %s about %s, the mesh %s"), *What, *Slot.Size.ToString(), *Slot.Pivot.ToString(), *Box.ToString()),
					FMath::IsNearlyEqual(Box.GetSize().X, Slot.Size.X, 0.01) && FMath::IsNearlyEqual(Box.GetSize().Y, Slot.Size.Y, 0.01) && Box.GetSize().Z < 0.01
					&& FVector2D(Box.Min).Equals(-FVector2D(Slot.Pivot), 0.01) && FMath::IsNearlyEqual(Box.Min.Z, Slot.Size.Z - Slot.Pivot.Z, 0.01));
			}
			else
			{
				TestTrue(*FString::Printf(TEXT("%s fills its box: %s about %s, the mesh %s"), *What, *Slot.Size.ToString(), *Slot.Pivot.ToString(), *Box.ToString()),
					Box.GetSize().Equals(Slot.Size, 0.01) && Box.Min.Equals(-Slot.Pivot, 0.01));
			}

			// Drawn with the library's materials, and as Nanite, which keeps the faces of mirrored pieces out -- but a decal, and
			// light alone (a hologram's), which Nanite does not draw.
			bool bLightOnly = !Mesh->GetStaticMaterials().IsEmpty();
			for (const FStaticMaterial& Material : Mesh->GetStaticMaterials())
			{
				TestTrue(*FString::Printf(TEXT("%s's %s is a library material"), *What, *Material.MaterialSlotName.ToString()),
					Material.MaterialInterface && Material.MaterialInterface->GetPathName().StartsWith(TEXT("/DreamCity/")));
				bLightOnly &= Material.MaterialInterface && IsTranslucentBlendMode(Material.MaterialInterface->GetBlendMode());
			}
#if WITH_EDITORONLY_DATA
			TestTrue(*FString::Printf(TEXT("%s is Nanite but for a decal or light alone"), *What), Mesh->GetNaniteSettings().bEnabled != (Slot.bDecal || bLightOnly));
#endif
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLibraryIslandMeshesTest, "DreamCity.Library.TheIslandCompilesWithTheLibraryMeshes",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLibraryIslandMeshesTest::RunTest(const FString& Parameters)
{
	const FAssetMeshes Meshes;
	FDreamCityProjectSources Sources;
	Sources.Meshes = &Meshes;
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(LibraryFile(TEXT("@dreamcity/cities/Island"), TEXT(".dct")), Sources);
	for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
	{
		if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error || Diagnostic.Code.StartsWith(TEXT("DCK")))
		{
			AddError(Diagnostic.ToString());
		}
	}
	TestFalse(TEXT("the island compiles"), City.HasErrors());
	TestEqual(TEXT("with its five kits"), City.Kits.Num(), 5);

	// Every slot has its mesh -- but the yard kit's boxes, which stand in for meshes not yet made, and a pack, which lays slots
	// of their own -- and every material the grammars' polygons name is there.
	for (const TPair<FString, FDreamCityKit>& Kit : City.Kits)
	{
		for (const FDreamCityKitSlot& Slot : Kit.Value.Slots)
		{
			TestTrue(*FString::Printf(TEXT("%s.%s has a mesh"), *Kit.Key, *Slot.Name.ToString()),
				Slot.Mesh.IsEmpty() ? Kit.Key == TEXT("@dreamcity/kits/Yard") || Slot.IsPack() : LoadMesh(Slot.Mesh) != nullptr);
		}
	}
	for (const TPair<FName, FDreamCityGrammarIR>& Grammar : City.Grammars)
	{
		for (const FDreamCityGrammarRule& Rule : Grammar.Value.Rules)
		{
			if (Rule.Terminal.Kind == EDreamCityTerminalKind::Poly && !Rule.Terminal.Material.IsNone())
			{
				const FString Material = Rule.Terminal.Material.ToString();
				TestNotNull(*FString::Printf(TEXT("%s's %s"), *Grammar.Key.ToString(), *Material),
					LoadObject<UMaterialInterface>(nullptr, *ObjectPathOf(Material), nullptr, LOAD_NoWarn | LOAD_Quiet));
			}
		}
	}

	// And every kind of street surface has the material the actor asks for: not a building's, nor a street piece's, which
	// are drawn in the material of what made them.
	const UEnum* Kinds = StaticEnum<EDreamCitySurfaceKind>();
	for (int32 Index = 0; Index < Kinds->NumEnums() - 1; ++Index)
	{
		if (Kinds->GetValueByIndex(Index) == static_cast<int64>(EDreamCitySurfaceKind::Building) || Kinds->GetValueByIndex(Index) == static_cast<int64>(EDreamCitySurfaceKind::StreetPiece))
		{
			continue;
		}
		const FString Material = FString::Printf(TEXT("/DreamCity/Materials/Streets/MI_%s"), *Kinds->GetNameStringByIndex(Index));
		TestNotNull(*FString::Printf(TEXT("%s is there"), *Material), LoadObject<UMaterialInterface>(nullptr, *ObjectPathOf(Material), nullptr, LOAD_NoWarn | LOAD_Quiet));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLibraryIslandStreetsTest, "DreamCity.Library.TheIslandsArterialsAndCollectorsAreDressed",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLibraryIslandStreetsTest::RunTest(const FString& Parameters)
{
	const FAssetMeshes Meshes;
	FDreamCityProjectSources Sources;
	Sources.Meshes = &Meshes;
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(LibraryFile(TEXT("@dreamcity/cities/Island"), TEXT(".dct")), Sources);
	if (!TestFalse(TEXT("the island compiles"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);

	// Every arterial a boulevard and every collector a street, the locals left bare; and nothing the profiles say.
	TMap<FName, FName> ProfileOf;
	ProfileOf.Add(TEXT("Arterial"), TEXT("Boulevard"));
	ProfileOf.Add(TEXT("Collector"), TEXT("Street"));
	TMap<FName, int32> Roads;
	TMap<FName, int32> Dressed;
	TMap<FName, int32> Slots;
	int32 Wrong = 0;
	// The roads with a piece of street left between their junctions' crossings.
	for (int32 SubEdge = 0; SubEdge < Built.Layout.Network.SubEdges.Num(); ++SubEdge)
	{
		const FName Class = Built.Layout.Network.SubEdges[SubEdge].Class;
		const FDreamCityRoadClass* RoadClass = City.Definition.Classes.FindByPredicate([Class](const FDreamCityRoadClass& Each) { return Each.Name == Class; });
		FDreamCityStreetPiece Piece;
		Roads.FindOrAdd(Class) += RoadClass && DreamCity::StreetPiece(Built.Layout, SubEdge, *RoadClass, false, Piece) ? 1 : 0;
	}
	int32 Corners = 0;
	int32 CornersWrong = 0;
	int32 Signals = 0;
	int32 SignalPoints = 0;
	for (const FDreamCityDressedStreet& Street : Built.Streets)
	{
		// The ground's dressing -- the homes' yards -- is not the streets'.
		if (Street.IsGround())
		{
			continue;
		}
		// The corners of their junctions, by the library's corner profile: a traffic light, its middle lens marked, where
		// the junction has lights.
		if (Street.IsCorner())
		{
			++Corners;
			CornersWrong += Street.Profile == TEXT("StreetCorner") ? 0 : 1;
			for (const FDreamCityGrammarInstance& Instance : Street.Output.Instances)
			{
				Signals += Instance.Slot == TEXT("SignalStart") || Instance.Slot == TEXT("SignalEnd") ? 1 : 0;
			}
			for (const FDreamCityGrammarPoint& Point : Street.Output.Points)
			{
				SignalPoints += Point.Tags.Contains(TEXT("signal")) ? 1 : 0;
			}
			continue;
		}
		const FName Class = Built.Layout.Network.SubEdges[Street.SubEdge].Class;
		const FName* Expected = ProfileOf.Find(Class);
		Wrong += Expected && *Expected == Street.Profile ? 0 : 1;
		++Dressed.FindOrAdd(Class);
		for (const FDreamCityGrammarInstance& Instance : Street.Output.Instances)
		{
			++Slots.FindOrAdd(Instance.Slot);
		}
	}
	TestEqual(TEXT("each road dressed by its class's profile"), Wrong, 0);
	for (const TPair<FName, FName>& Class : ProfileOf)
	{
		TestTrue(FString::Printf(TEXT("every %s with a piece of street is dressed (%d of %d)"), *Class.Key.ToString(), Dressed.FindRef(Class.Key), Roads.FindRef(Class.Key)),
			Roads.FindRef(Class.Key) > 0 && Dressed.FindRef(Class.Key) == Roads.FindRef(Class.Key));
	}
	TestEqual(TEXT("no local is"), Dressed.FindRef(TEXT("Local")), 0);
	TestTrue(FString::Printf(TEXT("their junctions' corners are dressed (%d)"), Corners), Corners > 0);
	TestEqual(TEXT("each by the library's corner profile"), CornersWrong, 0);
	TestTrue(FString::Printf(TEXT("traffic lights stand at the corners (%d)"), Signals), Signals > 0);
	TestEqual(TEXT("each with its middle lens marked"), SignalPoints, Signals);
	for (const TCHAR* Slot : { TEXT("Lamp"), TEXT("Tree"), TEXT("Bollard"), TEXT("Bench") })
	{
		TestTrue(FString::Printf(TEXT("%ss stand along them (%d)"), Slot, Slots.FindRef(Slot)), Slots.FindRef(Slot) > 0);
	}
	for (const FDreamCityDiagnostic& Diagnostic : Built.Diagnostics)
	{
		if (FPaths::GetCleanFilename(Diagnostic.File) == TEXT("Streets.dcg"))
		{
			AddError(Diagnostic.ToString());
		}
	}
	AddInfo(FString::Printf(TEXT("%d arterials and %d collectors dressed: %d lamps, %d trees, %d bollards, %d benches"), Dressed.FindRef(TEXT("Arterial")),
		Dressed.FindRef(TEXT("Collector")), Slots.FindRef(TEXT("Lamp")), Slots.FindRef(TEXT("Tree")), Slots.FindRef(TEXT("Bollard")), Slots.FindRef(TEXT("Bench"))));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLibraryMedievalGrammarsTest, "DreamCity.Library.TheMedievalGrammarsBuildOnTheirKit",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLibraryMedievalGrammarsTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests::Grammar;
	FString KitSource;
	FString GrammarSource;
	if (!TestTrue(TEXT("the kit and the grammars are in the library"), FFileHelper::LoadFileToString(KitSource, *LibraryFile(TEXT("@dreamcity/kits/Medieval"), TEXT(".dck")))
		&& FFileHelper::LoadFileToString(GrammarSource, *LibraryFile(TEXT("@dreamcity/grammars/Medieval"), TEXT(".dcg")))))
	{
		return false;
	}
	const FAssetMeshes Meshes;
	const FDreamCityDckResult Kits = DreamCity::Dck::Compile(KitSource, &Meshes);
	const FDreamCityKit* Kit = Kits.Find(TEXT("@dreamcity/kits/Medieval"));
	if (!TestNotNull(TEXT("the kit compiles"), Kit))
	{
		return false;
	}
	const FDreamCityDcgResult Grammars = DreamCity::Dcg::Compile(GrammarSource, TEXT("Medieval.dcg"), Kit);
	for (const FDreamCityDiagnostic& Diagnostic : Grammars.Diagnostics)
	{
		AddError(Diagnostic.ToString());
	}
	TestEqual(TEXT("six grammars"), Grammars.Grammars.Num(), 6);

	// Each grammar on a lot of the kind it is written for, built without a word to say and with kit pieces.
	struct FCase
	{
		const TCHAR* Grammar;
		FDreamCityLot Lot;
		int32 Pieces = 10;
	};
	TArray<FCase> Cases;
	Cases.Add({ TEXT("Medieval"), MakeRectLot(TEXT("House"), FVector2D(0, 0), 10.0, 700, 1400, 1050) });
	FDreamCityLot Stretch = MakeRectLot(TEXT("Stretch"), FVector2D(0, 0), 0.0, 3000, 400, 900, { EDreamCityEdgeCategory::Front, EDreamCityEdgeCategory::Side,
		EDreamCityEdgeCategory::Back, EDreamCityEdgeCategory::Side });
	Stretch.Values.Add(DreamCity::LotValues::Wall, 1.0);
	Stretch.Values.Add(DreamCity::LotValues::Gate, 0.0);
	Cases.Add({ TEXT("TownWall"), Stretch });
	FDreamCityLot Gatehouse = MakeRectLot(TEXT("Gatehouse"), FVector2D(0, 0), 0.0, 2200, 400, 900);
	Gatehouse.Values.Add(DreamCity::LotValues::Wall, 0.0);
	Gatehouse.Values.Add(DreamCity::LotValues::Gate, 1.0);
	Gatehouse.Values.Add(DreamCity::LotValues::Opening, 1000.0);
	Cases.Add({ TEXT("TownWall"), Gatehouse });
	Cases.Add({ TEXT("Castle"), MakeRectLot(TEXT("Castle"), FVector2D(0, 0), 0.0, 6000, 5000, 1000) });
	Cases.Add({ TEXT("Cathedral"), MakeRectLot(TEXT("Cathedral"), FVector2D(0, 0), 0.0, 4000, 7000, 1800) });
	// The market is paving and its one cross.
	Cases.Add({ TEXT("Market"), MakeRectLot(TEXT("Market"), FVector2D(0, 0), 0.0, 3000, 2500, 0), 1 });
	FDreamCityLot Field = MakeRectLot(TEXT("Field"), FVector2D(0, 0), 0.0, 9000, 6000, 0);
	Field.Values.Add(DreamCity::LotValues::Field, 1.0);
	Field.Values.Add(DreamCity::LotValues::Hedge, 200.0);
	Cases.Add({ TEXT("Field"), Field });
	for (const FCase& Case : Cases)
	{
		const FDreamCityGrammarIR* Grammar = Grammars.Find(Case.Grammar);
		if (!TestNotNull(FString::Printf(TEXT("grammar %s"), Case.Grammar), Grammar))
		{
			continue;
		}
		const FDreamCityGrammarOutput Output = ExpandForTest(Case.Lot, *Grammar, *Kit);
		TestTrue(FString::Printf(TEXT("%s builds its lot with pieces (%d) (%s)"), Case.Grammar, Output.Instances.Num(), *DescribeDiagnostics(Output.Diagnostics)),
			Output.Instances.Num() >= Case.Pieces && Output.Diagnostics.IsEmpty());
	}
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
