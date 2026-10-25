// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityImportKitCommandlet.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "DreamCityDckCompiler.h"
#include "DreamCityDckImport.h"
#include "DreamCityLog.h"
#include "DreamCityProject.h"
#include "Engine/StaticMesh.h"
#include "HAL/FileManager.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"

namespace DreamCityImportKitCommandletPrivate
{
	/** Mesh bounds from the assets, to check what is written compiles. */
	class FAssetMeshes final : public IDreamCityDckMeshes
	{
	public:
		virtual bool Bounds(const FString& Path, FBox& OutBounds) const override
		{
			const FString ObjectPath = Path.Contains(TEXT(".")) ? Path : Path + TEXT(".") + FPackageName::GetShortName(Path);
			const UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *ObjectPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (Mesh)
			{
				OutBounds = Mesh->GetBoundingBox();
			}
			return Mesh != nullptr;
		}
	};
}

UDreamCityImportKitCommandlet::UDreamCityImportKitCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UDreamCityImportKitCommandlet::Main(const FString& Params)
{
	using namespace DreamCityImportKitCommandletPrivate;

	FString Folder;
	FString Kit;
	if (!FParse::Value(*Params, TEXT("Folder="), Folder) || !FParse::Value(*Params, TEXT("Kit="), Kit))
	{
		UE_LOG(LogDreamCity, Error, TEXT("Usage: -run=DreamCityImportKit -Folder=/Game/... -Kit=<package, such as @game/kits/Fence> [-Recursive] [-Force] [-Rules=<file.ini>] [-Preset=CitySample]"));
		return 1;
	}
	FString Preset;
	FParse::Value(*Params, TEXT("Preset="), Preset);
	if (!Preset.IsEmpty() && !Preset.Equals(TEXT("CitySample"), ESearchCase::IgnoreCase))
	{
		UE_LOG(LogDreamCity, Error, TEXT("There is no preset %s: -Preset=CitySample writes a kit per city and variant of City Sample's building meshes"), *Preset);
		return 1;
	}
	const bool bCitySample = !Preset.IsEmpty();
	Folder.RemoveFromEnd(TEXT("/"));
	FText Reason;
	if (!FPackageName::IsValidLongPackageName(Folder, false, &Reason))
	{
		UE_LOG(LogDreamCity, Error, TEXT("%s is not a content folder: %s"), *Folder, *Reason.ToString());
		return 1;
	}

	// Where a kit goes: the file its package names, which is never silently replaced.
	const bool bForce = FParse::Param(*Params, TEXT("Force"));
	const auto FileOf = [bForce](const FString& Package, FString& OutFile)
	{
		if (!FDreamCityPackages::Default().Resolve(Package, TEXT(".dck"), OutFile))
		{
			UE_LOG(LogDreamCity, Error, TEXT("%s is in no package root: name it @dreamcity/..., @game/... or /Game/..."), *Package);
			return false;
		}
		OutFile = FPaths::ConvertRelativePathToFull(OutFile);
		if (IFileManager::Get().FileExists(*OutFile) && !bForce)
		{
			UE_LOG(LogDreamCity, Error, TEXT("%s is already there; -Force replaces it"), *OutFile);
			return false;
		}
		return true;
	};
	FString File;
	if (!bCitySample && !FileOf(Kit, File))
	{
		return 1;
	}

	// The folder's static meshes, in a stable order.
	const bool bRecursive = FParse::Param(*Params, TEXT("Recursive"));
	IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
	Registry.ScanPathsSynchronous({ Folder }, true);
	FARFilter Filter;
	Filter.PackagePaths.Add(FName(Folder));
	Filter.bRecursivePaths = bRecursive;
	Filter.ClassPaths.Add(UStaticMesh::StaticClass()->GetClassPathName());
	Filter.bRecursiveClasses = true;
	TArray<FAssetData> Assets;
	Registry.GetAssets(Filter, Assets);
	if (Assets.IsEmpty())
	{
		UE_LOG(LogDreamCity, Error, TEXT("There is no static mesh in %s%s"), *Folder, bRecursive ? TEXT(" or under it") : TEXT(" (-Recursive looks under it too)"));
		return 1;
	}
	TArray<FString> Meshes;
	for (const FAssetData& Asset : Assets)
	{
		Meshes.AddUnique(Asset.PackageName.ToString());
	}
	Meshes.Sort();

	const FAssetMeshes Bounds;

	// City Sample's building meshes: a kit per city and variant, KitPrefix_<City>_<Variant>, each compiled before it is written.
	if (bCitySample)
	{
		const TArray<FDreamCityImportedKit> Kits = DreamCity::Dck::WriteCitySampleKits(Kit, Meshes, Folder, LINE_TERMINATOR);
		if (Kits.IsEmpty())
		{
			UE_LOG(LogDreamCity, Error, TEXT("No mesh in %s is named as City Sample's building meshes are, SM_BLDG_<City>_L<Level>_<Variant>_<Part>_<Index>_N1"), *Folder);
			return 1;
		}
		int32 Written = 0;
		for (const FDreamCityImportedKit& Each : Kits)
		{
			FString EachFile;
			const FDreamCityDckResult Checked = DreamCity::Dck::Compile(Each.Text, &Bounds);
			for (const FDreamCityDiagnostic& Diagnostic : Checked.Diagnostics)
			{
				UE_LOG(LogDreamCity, Warning, TEXT("%s"), *Diagnostic.ToString());
			}
			if (Checked.HasErrors() || !FileOf(Each.Kit, EachFile))
			{
				UE_LOG(LogDreamCity, Error, TEXT("Kit %s was not written"), *Each.Kit);
				continue;
			}
			IFileManager::Get().MakeDirectory(*FPaths::GetPath(EachFile), true);
			if (FFileHelper::SaveStringToFile(Each.Text, *EachFile, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
			{
				++Written;
				UE_LOG(LogDreamCity, Display, TEXT("Wrote %s: kit %s, %d slots"), *EachFile, *Each.Kit, Each.Slots);
			}
		}
		UE_LOG(LogDreamCity, Display, TEXT("Wrote %d of %d kits from %s"), Written, Kits.Num(), *Folder);
		return Written == Kits.Num() ? 0 : 1;
	}

	// The import rules: -Rules, else the project's, else the plugin's own.
	FString RulesFile;
	if (!FParse::Value(*Params, TEXT("Rules="), RulesFile))
	{
		const FString ProjectRules = FPaths::Combine(FPaths::ProjectDir(), TEXT("DCity"), TEXT("kits"), TEXT("_import-rules.ini"));
		const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("DreamCity"));
		RulesFile = IFileManager::Get().FileExists(*ProjectRules) ? ProjectRules
			: Plugin.IsValid() ? FPaths::Combine(Plugin->GetBaseDir(), TEXT("Library"), TEXT("kits"), TEXT("_import-rules.ini")) : FString();
	}
	FDreamCityKitImportRules Rules;
	FString RulesText;
	if (!RulesFile.IsEmpty() && FFileHelper::LoadFileToString(RulesText, *RulesFile))
	{
		TArray<FString> Problems;
		Rules = DreamCity::Dck::ParseImportRules(RulesText, Problems);
		for (const FString& Problem : Problems)
		{
			UE_LOG(LogDreamCity, Warning, TEXT("%s: %s"), *RulesFile, *Problem);
		}
		UE_LOG(LogDreamCity, Display, TEXT("Guessing with the rules of %s"), *RulesFile);
	}

	// The pieces' widths, as their meshes measure them, for the modulus they share.
	TArray<double> Widths;
	{
		const FDreamCityDckResult Measured = DreamCity::Dck::Compile(DreamCity::Dck::WriteImportedKit(Kit, Meshes, Folder, LINE_TERMINATOR), &Bounds);
		if (const FDreamCityKit* Plain = Measured.Find(Kit))
		{
			for (const FDreamCityKitSlot& Slot : Plain->Slots)
			{
				Widths.Add(Slot.Size.X);
			}
		}
	}

	// Written, then compiled with the meshes' bounds before it goes to disk.
	const FString Text = DreamCity::Dck::WriteImportedKit(Kit, Meshes, Folder, Rules, Widths, LINE_TERMINATOR);
	const FDreamCityDckResult Compiled = DreamCity::Dck::Compile(Text, &Bounds);
	for (const FDreamCityDiagnostic& Diagnostic : Compiled.Diagnostics)
	{
		UE_LOG(LogDreamCity, Warning, TEXT("%s"), *Diagnostic.ToString());
	}
	const FDreamCityKit* Imported = Compiled.Find(Kit);
	if (Compiled.HasErrors() || !Imported)
	{
		UE_LOG(LogDreamCity, Error, TEXT("The kit written from %s does not compile; nothing was written"), *Folder);
		return 1;
	}
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true);
	if (!FFileHelper::SaveStringToFile(Text, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		UE_LOG(LogDreamCity, Error, TEXT("Could not write %s"), *File);
		return 1;
	}
	for (int32 Index = 0; Index < Imported->Slots.Num() && Index < Meshes.Num(); ++Index)
	{
		const FDreamCityKitSlot& Slot = Imported->Slots[Index];
		// The pivot is where the mesh's origin sits from its box's minimum corner: which way a piece reaches from it.
		UE_LOG(LogDreamCity, Display, TEXT("%-24s %s  %.1f x %.1f x %.1f cm, pivot (%.1f, %.1f, %.1f)"), *Slot.Name.ToString(), *Meshes[Index],
			Slot.Size.X, Slot.Size.Y, Slot.Size.Z, Slot.Pivot.X, Slot.Pivot.Y, Slot.Pivot.Z);
	}
	UE_LOG(LogDreamCity, Display, TEXT("Wrote %s: kit %s, %d slots; their names are guesses"), *File, *Kit, Imported->Slots.Num());
	return 0;
}
