// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityCompileCommandlet.h"

#include "DreamCityActor.h"
#include "DreamCityCellBake.h"
#include "DreamCityData.h"
#include "DreamCityLog.h"
#include "DreamCityOverrides.h"
#include "DreamCityProject.h"
#include "DreamCityWorldCompile.h"
#include "EditorWorldUtils.h"
#include "EngineUtils.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

namespace DreamCityCompileCommandletPrivate
{
	/** How many warnings are printed before the rest are only counted. */
	constexpr int32 WarningsShown = 20;

	bool SaveAsset(UObject& Asset)
	{
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		UPackage* Package = Asset.GetOutermost();
		const FString Filename = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
		const bool bSaved = UPackage::SavePackage(Package, &Asset, *Filename, Args);
		UE_LOG(LogDreamCity, Display, TEXT("%s %s"), bSaved ? TEXT("Saved") : TEXT("Could not save"), *Filename);
		return bSaved;
	}

	/**
	 * What a compile said, for tools to read: the city, its counts, and every diagnostic with its file, line and column,
	 * as JSON at Path. Built is null when the city did not compile.
	 */
	bool WriteReport(const FString& Path, const FString& City, const FString& File, const TConstArrayView<FDreamCityDiagnostic> Diagnostics, const FDreamCityBuiltCity* Built)
	{
		const TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
		Root->SetStringField(TEXT("city"), City);
		Root->SetStringField(TEXT("file"), File);
		Root->SetBoolField(TEXT("compiled"), Built != nullptr);
		int32 Errors = 0;
		int32 Warnings = 0;
		TArray<TSharedPtr<FJsonValue>> Said;
		for (const FDreamCityDiagnostic& Diagnostic : Diagnostics)
		{
			const bool bError = Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error;
			const bool bWarning = Diagnostic.Severity == EDreamCityDiagnosticSeverity::Warning;
			Errors += bError ? 1 : 0;
			Warnings += bWarning ? 1 : 0;
			const TSharedRef<FJsonObject> Entry = MakeShared<FJsonObject>();
			Entry->SetStringField(TEXT("code"), Diagnostic.Code);
			Entry->SetStringField(TEXT("severity"), bError ? TEXT("error") : bWarning ? TEXT("warning") : TEXT("info"));
			Entry->SetStringField(TEXT("message"), Diagnostic.Message);
			Entry->SetStringField(TEXT("file"), Diagnostic.File);
			Entry->SetNumberField(TEXT("line"), Diagnostic.Line);
			Entry->SetNumberField(TEXT("column"), Diagnostic.Column);
			Entry->SetNumberField(TEXT("count"), Diagnostic.Count);
			TArray<TSharedPtr<FJsonValue>> Ids;
			for (const FDreamCityId& Id : Diagnostic.Ids)
			{
				Ids.Add(MakeShared<FJsonValueString>(Id.ToString()));
			}
			Entry->SetArrayField(TEXT("ids"), Ids);
			Said.Add(MakeShared<FJsonValueObject>(Entry));
		}
		Root->SetNumberField(TEXT("errors"), Errors);
		Root->SetNumberField(TEXT("warnings"), Warnings);
		if (Built)
		{
			Root->SetNumberField(TEXT("blocks"), Built->Layout.Blocks.Num());
			Root->SetNumberField(TEXT("lots"), Built->Layout.Lots.Num());
			int32 Pieces = 0;
			for (const FDreamCityGrammarOutput& Building : Built->Buildings)
			{
				Pieces += Building.Instances.Num();
			}
			Root->SetNumberField(TEXT("pieces"), Pieces);
			int32 StreetPieces = 0;
			for (const FDreamCityDressedStreet& Street : Built->Streets)
			{
				StreetPieces += Street.Output.Instances.Num();
			}
			Root->SetNumberField(TEXT("streetPieces"), StreetPieces);
		}
		Root->SetArrayField(TEXT("diagnostics"), Said);
		FString Text;
		const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Text);
		FJsonSerializer::Serialize(Root, Writer);
		const bool bWritten = FFileHelper::SaveStringToFile(Text, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		UE_LOG(LogDreamCity, Display, TEXT("%s %s"), bWritten ? TEXT("Reported to") : TEXT("Could not report to"), *Path);
		return bWritten;
	}

	UWorld::InitializationValues WorldValues()
	{
		UWorld::InitializationValues Values;
		Values.RequiresHitProxies(false);
		Values.ShouldSimulatePhysics(false);
		Values.EnableTraceCollision(true);
		Values.CreateNavigation(false);
		Values.CreateAISystem(false);
		Values.AllowAudioPlayback(false);
		Values.CreatePhysicsScene(true);
		return Values;
	}

	/** A new partitioned map, with a sun and a sky. */
	UWorld* CreateMap(const FString& Path, const UDreamCityData& Data)
	{
		UPackage* Package = CreatePackage(*Path);
		UWorld::InitializationValues Values = WorldValues();
		Values.CreateWorldPartition(true);
		Values.EnableWorldPartitionStreaming(true);
		UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false, FName(FPackageName::GetShortName(Path)), Package, true, ERHIFeatureLevel::Num, &Values);
		World->SetFlags(RF_Public | RF_Standalone);
		DreamCityEditor::FurnishNewMap(*World, Data);
		// What a partitioned world makes for itself -- its data layers, its minimap -- lives in packages of its own that
		// nothing marks dirty; unsaved, a game would have to make them again on load, which only the editor can.
		for (AActor* Actor : World->PersistentLevel->Actors)
		{
			if (Actor && Actor->IsPackageExternal())
			{
				Actor->MarkPackageDirty();
			}
		}
		return World;
	}
}

UDreamCityCompileCommandlet::UDreamCityCompileCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UDreamCityCompileCommandlet::Main(const FString& Params)
{
	using namespace DreamCityCompileCommandletPrivate;

	FString CityArgument;
	if (!FParse::Value(*Params, TEXT("City="), CityArgument))
	{
		UE_LOG(LogDreamCity, Error, TEXT("Usage: -run=DreamCityCompile -City=<file.dct | @scope/package> [-Asset=/Game/...] [-Map=/Game/...] [-NoMap | -Preview] [-CellSize=<cm>] [-DiscardHandEdits] [-Verify] [-Report=<file.json>] [-Grammar=<name>]"));
		return 1;
	}
	// -Verify compiles and builds, with the map's splines and ground if it names one, and writes nothing.
	const bool bVerify = FParse::Param(*Params, TEXT("Verify"));
	FString ReportPath;
	FParse::Value(*Params, TEXT("Report="), ReportPath);
	const FString File = DreamCity::Project::ResolveCity(CityArgument);
	const FString Name = FPaths::GetBaseFilename(File);
	FString AssetPath = FString::Printf(TEXT("/Game/DreamCity/%s"), *Name);
	FParse::Value(*Params, TEXT("Asset="), AssetPath);
	FString MapPath = AssetPath + TEXT("_Map");
	FParse::Value(*Params, TEXT("Map="), MapPath);
	const bool bMap = !FParse::Param(*Params, TEXT("NoMap"));
	FText Reason;
	if (!FPackageName::IsValidLongPackageName(AssetPath, false, &Reason) || !FPackageName::IsValidLongPackageName(MapPath, false, &Reason))
	{
		UE_LOG(LogDreamCity, Error, TEXT("%s"), *Reason.ToString());
		return 1;
	}

	// -Status says whether the asset is still what its sources compile to, and writes nothing: exit 0 when it is, 2
	// when a source changed or went since the bake.
	if (FParse::Param(*Params, TEXT("Status")))
	{
		const UDreamCityData* Data = FPackageName::DoesPackageExist(AssetPath)
			? LoadObject<UDreamCityData>(nullptr, *(AssetPath + TEXT(".") + FPackageName::GetShortName(AssetPath)))
			: nullptr;
		if (!Data)
		{
			UE_LOG(LogDreamCity, Error, TEXT("%s has not been baked into %s"), *CityArgument, *AssetPath);
			return 1;
		}
		const TArray<FDreamCitySourceChange> Changes = DreamCity::Project::ChangedSources(Data->Sources);
		for (const FDreamCitySourceChange& Change : Changes)
		{
			UE_LOG(LogDreamCity, Display, TEXT("%s: %s since the bake"), *Change.Source, Change.bMissing ? TEXT("gone") : TEXT("changed"));
		}
		UE_LOG(LogDreamCity, Display, TEXT("%s is %s"), *AssetPath, Changes.IsEmpty()
			? TEXT("up to date with its sources")
			: *FString::Printf(TEXT("out of date: %d of its %d sources changed since the bake"), Changes.Num(), Data->Sources.Num()));
		return Changes.IsEmpty() ? 0 : 2;
	}

	// A map that is already there is read from -- its splines -- and drawn into.
	TUniquePtr<FScopedEditorWorld> Existing;
	if (bMap && FPackageName::DoesPackageExist(MapPath))
	{
		Existing = MakeUnique<FScopedEditorWorld>(MapPath, WorldValues());
		if (!Existing->GetWorld())
		{
			UE_LOG(LogDreamCity, Error, TEXT("Could not load %s"), *MapPath);
			return 1;
		}
	}
	UWorld* World = Existing ? Existing->GetWorld() : nullptr;

	// What hands changed: the city actor's overrides in the map, else the ones beside the asset.
	UDreamCityOverrides* Overrides = nullptr;
	if (World)
	{
		for (TActorIterator<ADreamCityActor> It(World); It && !Overrides; ++It)
		{
			if (It->Source == CityArgument && It->Overrides)
			{
				Overrides = It->Overrides;
			}
		}
	}
	if (!Overrides && FPackageName::DoesPackageExist(AssetPath + TEXT("_Overrides")))
	{
		Overrides = LoadObject<UDreamCityOverrides>(nullptr, *(AssetPath + TEXT("_Overrides.") + FPackageName::GetShortName(AssetPath) + TEXT("_Overrides")));
	}

	// Compile and build.
	UE_LOG(LogDreamCity, Display, TEXT("Compiling %s%s"), *File, World ? *FString::Printf(TEXT(" with the splines of %s"), *MapPath) : TEXT(""));
	const double Started = FPlatformTime::Seconds();
	FDreamCityCompiledCity City;
	FDreamCityBuiltCity Built;
	if (!DreamCity::Project::CompileAndBuild(File, World, Overrides, City, Built))
	{
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			UE_LOG(LogDreamCity, Error, TEXT("%s"), *Diagnostic.ToString());
		}
		if (!ReportPath.IsEmpty())
		{
			WriteReport(ReportPath, CityArgument, File, City.Diagnostics, nullptr);
		}
		return 1;
	}

	// -Grammar grows every lot a grammar builds with that one instead -- the same lots in another style -- through
	// overrides that live only as long as this run; reserved lots and landmarks keep theirs.
	FString Style;
	if (FParse::Value(*Params, TEXT("Grammar="), Style))
	{
		const FName StyleName(*Style);
		const FDreamCityGrammarIR* StyleGrammar = City.Grammars.Find(StyleName);
		if (!StyleGrammar || StyleGrammar->bProfile)
		{
			UE_LOG(LogDreamCity, Error, TEXT("%s imports no grammar %s: import it to grow the city in it"), *File, *Style);
			return 1;
		}
		UDreamCityOverrides* Styled = NewObject<UDreamCityOverrides>(GetTransientPackage());
		for (const FDreamCityLot& Lot : Built.Layout.Lots)
		{
			if (City.Grammars.Contains(Lot.Grammar) && Lot.Values.FindRef(DreamCity::LotValues::Landmark) != 1.0)
			{
				Styled->FindOrAddLot(Lot.Id).Grammar = StyleName;
			}
		}
		if (!DreamCity::Project::CompileAndBuild(File, World, Styled, City, Built))
		{
			return 1;
		}
		Overrides = Styled;
		UE_LOG(LogDreamCity, Display, TEXT("Grown in %s: %d lots"), *Style, Styled->Lots.Num());
	}
	UE_LOG(LogDreamCity, Display, TEXT("Built %d blocks and %d lots in %.1f s"), Built.Layout.Blocks.Num(), Built.Layout.Lots.Num(), FPlatformTime::Seconds() - Started);
	TArray<FDreamCityDiagnostic> Diagnostics = City.Diagnostics;
	Diagnostics.Append(Built.Diagnostics);
	DreamCityEditor::LogDiagnostics(Diagnostics, WarningsShown);
	if (!ReportPath.IsEmpty() && !WriteReport(ReportPath, CityArgument, File, Diagnostics, &Built))
	{
		return 1;
	}
	if (bVerify)
	{
		const bool bErrors = Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error; });
		UE_LOG(LogDreamCity, Display, TEXT("Verified %s: %s"), *File, bErrors ? TEXT("it has errors") : TEXT("it builds"));
		return bErrors ? 1 : 0;
	}

	// Bake into the asset, and draw it in the map.
	UDreamCityData* Data = DreamCity::Project::LoadOrCreateData(AssetPath);
	if (Data->Revision > 0)
	{
		UE_LOG(LogDreamCity, Display, TEXT("Since the last bake: %s"), *DreamCity::Project::Survival(*Data, Built, Overrides).ToString());
	}
	DreamCity::Project::Bake(City, Built, *Data, [](const FString& Mesh) { return DreamCity::Project::MeshExists(Mesh); }, Overrides);
	int32 Triangles = 0;
	for (const FDreamCitySurfaceMesh& Surface : Data->Surfaces)
	{
		Triangles += Surface.Indices.Num() / 3;
	}
	UE_LOG(LogDreamCity, Display, TEXT("Baked %d triangles in %d surfaces, %d pieces of %d meshes, %d pieces along the streets; %d errors, %d warnings"),
		Triangles, Data->Surfaces.Num(), Data->InstanceCount(), Data->Instances.Num(), Data->StreetPieceCount(), Data->Errors, Data->Warnings);
	Data->MarkPackageDirty();
	if (!SaveAsset(*Data))
	{
		return 1;
	}
	if (!bMap)
	{
		return 0;
	}

	// Into the map: baked into cells, or, with -Preview, only drawn by the city actor.
	UWorld* NewWorld = World ? nullptr : CreateMap(MapPath, *Data);
	UWorld& Target = World ? *World : *NewWorld;
	ADreamCityActor& Actor = DreamCityEditor::PlaceCity(Target, *Data, CityArgument);
	FDreamCityBakeResult Baked;
	if (FParse::Param(*Params, TEXT("Preview")))
	{
		Actor.bPreview = true;
	}
	else
	{
		FDreamCityBakeOptions Options;
		FParse::Value(*Params, TEXT("CellSize="), Options.CellSize);
		Options.bDiscardHandEdits = FParse::Param(*Params, TEXT("DiscardHandEdits"));
		DreamCityEditor::BakeCells(Target, *Data, Options, Baked);
		if (Baked.HandEdits > 0 && !Options.bDiscardHandEdits)
		{
			UE_LOG(LogDreamCity, Error, TEXT("The cells of %s hold %d hand edits: adopt, revert or let go of them in the editor (Dream City Hand Edits), or pass -DiscardHandEdits"),
				*MapPath, Baked.HandEdits);
			if (NewWorld)
			{
				NewWorld->DestroyWorld(false);
			}
			return 1;
		}
	}
	// A map never saved has no file to save to yet: written first, by hand, then everything else.
	bool bSaved = true;
	if (NewWorld)
	{
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		const FString Filename = FPackageName::LongPackageNameToFilename(MapPath, FPackageName::GetMapPackageExtension());
		bSaved = UPackage::SavePackage(NewWorld->GetPackage(), NewWorld, *Filename, Args);
		UE_LOG(LogDreamCity, Display, TEXT("%s %s"), bSaved ? TEXT("Saved") : TEXT("Could not save"), *Filename);
	}
	bSaved = DreamCityEditor::SaveAll() && bSaved;
	Baked.Loaded.Empty();
	if (NewWorld)
	{
		NewWorld->DestroyWorld(false);
	}
	return bSaved ? 0 : 1;
}
