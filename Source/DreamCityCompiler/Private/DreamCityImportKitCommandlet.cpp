// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityImportKitCommandlet.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "DreamCityDckCompiler.h"
#include "DreamCityDckImport.h"
#include "DreamCityLog.h"
#include "DreamCityProject.h"
#include "Engine/StaticMesh.h"
#include "StaticMeshResources.h"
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

	/**
	 * How high over its foot, up the slot's Y as Turn turns the mesh into its axes, what faces up at the middle of a mesh stands --
	 * a seat, a ledge's top -- cm: the highest of its triangles facing up within 45 degrees under the line straight through the
	 * middle of its bounds, or, where that line meets none, under one of four lines a fifth of the way out from it; 0 for none.
	 */
	double MeasureRest(const UStaticMesh& Mesh, const FQuat& Turn)
	{
		const FStaticMeshRenderData* Render = Mesh.GetRenderData();
		if (!Render || Render->LODResources.IsEmpty())
		{
			return 0.0;
		}
		const FStaticMeshLODResources& Lod = Render->LODResources[0];
		const FPositionVertexBuffer& Positions = Lod.VertexBuffers.PositionVertexBuffer;
		const FIndexArrayView Indices = Lod.IndexBuffer.GetArrayView();
		const FVector Up = Turn.Inverse().RotateVector(FVector::YAxisVector);
		const FVector Abs = Up.GetAbs();
		const int32 Axis = Abs.X >= Abs.Y && Abs.X >= Abs.Z ? 0 : (Abs.Y >= Abs.Z ? 1 : 2);
		const double Sign = Up[Axis] >= 0.0 ? 1.0 : -1.0;
		const int32 A = (Axis + 1) % 3;
		const int32 B = (Axis + 2) % 3;
		const FBox Box = Mesh.GetBoundingBox();
		const FVector Middle = Box.GetCenter();
		const FVector Extent = Box.GetExtent();
		// The highest of the triangles facing up under a line through (U, V) across the up axis.
		const auto Highest = [&](const double U, const double V)
		{
			double Best = -TNumericLimits<double>::Max();
			for (int32 Index = 0; Index + 2 < Indices.Num(); Index += 3)
			{
				const FVector P0(Positions.VertexPosition(Indices[Index]));
				const FVector P1(Positions.VertexPosition(Indices[Index + 1]));
				const FVector P2(Positions.VertexPosition(Indices[Index + 2]));
				const FVector Normal = FVector::CrossProduct(P1 - P0, P2 - P0).GetSafeNormal();
				if (FMath::Abs(Normal[Axis]) < 0.7071)
				{
					continue;
				}
				// Where the line meets the triangle across the up axis, if it does.
				const double D = (P1[A] - P0[A]) * (P2[B] - P0[B]) - (P2[A] - P0[A]) * (P1[B] - P0[B]);
				if (FMath::Abs(D) < 1e-9)
				{
					continue;
				}
				const double L1 = ((U - P0[A]) * (P2[B] - P0[B]) - (P2[A] - P0[A]) * (V - P0[B])) / D;
				const double L2 = ((P1[A] - P0[A]) * (V - P0[B]) - (U - P0[A]) * (P1[B] - P0[B])) / D;
				if (L1 < 0.0 || L2 < 0.0 || L1 + L2 > 1.0)
				{
					continue;
				}
				// Facing up the slot's Y, as the mesh stands.
				if (Normal[Axis] * Sign <= 0.0)
				{
					continue;
				}
				const double Height = (P0[Axis] + L1 * (P1[Axis] - P0[Axis]) + L2 * (P2[Axis] - P0[Axis])) * Sign;
				Best = FMath::Max(Best, Height);
			}
			return Best;
		};
		double Best = Highest(Middle[A], Middle[B]);
		if (Best == -TNumericLimits<double>::Max())
		{
			for (const FVector2D& Out : { FVector2D(0.4, 0.0), FVector2D(-0.4, 0.0), FVector2D(0.0, 0.4), FVector2D(0.0, -0.4) })
			{
				Best = FMath::Max(Best, Highest(Middle[A] + Out.X * Extent[A], Middle[B] + Out.Y * Extent[B]));
			}
		}
		if (Best == -TNumericLimits<double>::Max())
		{
			return 0.0;
		}
		const double Foot = Sign > 0.0 ? Box.Min[Axis] : -Box.Max[Axis];
		return FMath::Max(Best - Foot, 0.0);
	}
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

	// The pieces' widths, as their meshes measure them, for the modulus they share; and their boxes, and what faces up at their
	// middles, for the points the rules guess.
	TArray<double> Widths;
	TArray<FDreamCityKitImportShape> Shapes;
	{
		const FDreamCityDckResult Measured = DreamCity::Dck::Compile(DreamCity::Dck::WriteImportedKit(Kit, Meshes, Folder, LINE_TERMINATOR), &Bounds);
		if (const FDreamCityKit* Plain = Measured.Find(Kit))
		{
			for (int32 Index = 0; Index < Plain->Slots.Num(); ++Index)
			{
				const FDreamCityKitSlot& Slot = Plain->Slots[Index];
				Widths.Add(Slot.Size.X);
				FDreamCityKitImportShape& Shape = Shapes.AddDefaulted_GetRef();
				Shape.Size = Slot.Size;
				const UStaticMesh* Mesh = Rules.Points.IsEmpty() || !Meshes.IsValidIndex(Index) ? nullptr
					: LoadObject<UStaticMesh>(nullptr, *(Meshes[Index] + TEXT(".") + FPackageName::GetShortName(Meshes[Index])), nullptr, LOAD_NoWarn | LOAD_Quiet);
				Shape.Rest = Mesh ? MeasureRest(*Mesh, Slot.MeshRotation) : 0.0;
			}
		}
	}

	// Written, then compiled with the meshes' bounds before it goes to disk.
	const FString Text = DreamCity::Dck::WriteImportedKit(Kit, Meshes, Folder, Rules, Widths, LINE_TERMINATOR, Shapes);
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
