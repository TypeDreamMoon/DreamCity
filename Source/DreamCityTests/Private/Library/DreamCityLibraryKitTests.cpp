// Copyright DreamMoon. All Rights Reserved.

// The library's kits against the meshes made for them (-run=DreamCityKitMeshes, in the plugin's content): every slot
// names a mesh that is there, each mesh fills exactly the box its slot gives, and the island compiles with them read
// from the assets, its polygons' materials and every street surface's there too.

#include "DreamCityData.h"
#include "DreamCityDckCompiler.h"
#include "DreamCityProject.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"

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

using namespace DreamCityLibraryKitTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLibraryKitMeshesTest, "DreamCity.Library.KitsCompileAgainstTheirMeshes",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLibraryKitMeshesTest::RunTest(const FString& Parameters)
{
	const FAssetMeshes Meshes;
	for (const TCHAR* Package : { TEXT("@dreamcity/kits/Tower"), TEXT("@dreamcity/kits/Kyoto_A"), TEXT("@dreamcity/kits/Medieval") })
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
		for (const FDreamCityKitSlot& Slot : Kit->Slots)
		{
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
			TestTrue(*FString::Printf(TEXT("%s fills its box: %s about %s, the mesh %s"), *What, *Slot.Size.ToString(), *Slot.Pivot.ToString(), *Box.ToString()),
				Box.GetSize().Equals(Slot.Size, 0.01) && Box.Min.Equals(-Slot.Pivot, 0.01));

			// Drawn with the library's materials, and as Nanite, which keeps the faces of mirrored pieces out.
			for (const FStaticMaterial& Material : Mesh->GetStaticMaterials())
			{
				TestTrue(*FString::Printf(TEXT("%s's %s is a library material"), *What, *Material.MaterialSlotName.ToString()),
					Material.MaterialInterface && Material.MaterialInterface->GetPathName().StartsWith(TEXT("/DreamCity/")));
			}
#if WITH_EDITORONLY_DATA
			TestTrue(*FString::Printf(TEXT("%s is Nanite"), *What), Mesh->GetNaniteSettings().bEnabled);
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
	TestEqual(TEXT("with both kits"), City.Kits.Num(), 2);

	// Every slot has its mesh, and every material the grammars' polygons name is there.
	for (const TPair<FString, FDreamCityKit>& Kit : City.Kits)
	{
		for (const FDreamCityKitSlot& Slot : Kit.Value.Slots)
		{
			TestTrue(*FString::Printf(TEXT("%s.%s has a mesh"), *Kit.Key, *Slot.Name.ToString()), !Slot.Mesh.IsEmpty() && LoadMesh(Slot.Mesh) != nullptr);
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

	// And every kind of street surface has the material the actor asks for.
	const UEnum* Kinds = StaticEnum<EDreamCitySurfaceKind>();
	for (int32 Index = 0; Index < Kinds->NumEnums() - 1; ++Index)
	{
		if (Kinds->GetValueByIndex(Index) == static_cast<int64>(EDreamCitySurfaceKind::Building))
		{
			continue;
		}
		const FString Material = FString::Printf(TEXT("/DreamCity/Materials/Streets/MI_%s"), *Kinds->GetNameStringByIndex(Index));
		TestNotNull(*FString::Printf(TEXT("%s is there"), *Material), LoadObject<UMaterialInterface>(nullptr, *ObjectPathOf(Material), nullptr, LOAD_NoWarn | LOAD_Quiet));
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
