// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityCompileCommandlet.h"

#include "DreamCityActor.h"
#include "DreamCityCellBake.h"
#include "DreamCityData.h"
#include "DreamCityLog.h"
#include "DreamCityLayout.h"
#include "DreamCityNavigationBuilder.h"
#include "DreamCityNavigationWorld.h"
#include "DreamCityOverrides.h"
#include "DreamCityPolygon.h"
#include "DreamCityProject.h"
#include "DreamCityReserves.h"
#include "DreamCityWorldCompile.h"
#include "EditorWorldUtils.h"
#include "EngineUtils.h"
#include "Engine/Level.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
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

	/** Says what lot has its middle nearest Point, cm -- where a diagnostic says it was met: its identity, grammar and base,
	 *  each value, and its footprint, each corner with the category and tags of the edge leaving it. */
	void SayLotAt(const FDreamCityLayout& Layout, const FVector2D& Point)
	{
		const FDreamCityLot* Found = nullptr;
		double Nearest = TNumericLimits<double>::Max();
		for (const FDreamCityLot& Lot : Layout.Lots)
		{
			if (Lot.Polygon.Num() < 3)
			{
				continue;
			}
			const double Distance = FVector2D::Distance(DreamCity::Polygon::Centroid(Lot.Polygon), Point);
			if (Distance < Nearest)
			{
				Nearest = Distance;
				Found = &Lot;
			}
		}
		if (!Found)
		{
			UE_LOG(LogDreamCity, Display, TEXT("No lot at (%.0f m, %.0f m)"), Point.X / 100.0, Point.Y / 100.0);
			return;
		}
		UE_LOG(LogDreamCity, Display, TEXT("Lot %s at (%.0f m, %.0f m): grammar %s, base %.1f cm"), *Found->Id.ToString(), Point.X / 100.0, Point.Y / 100.0, *Found->Grammar.ToString(), Found->BaseZ);
		TArray<FName> Keys;
		Found->Values.GetKeys(Keys);
		Keys.Sort(FNameLexicalLess());
		for (const FName& Key : Keys)
		{
			UE_LOG(LogDreamCity, Display, TEXT("  lot.%s = %g"), *Key.ToString(), Found->Values.FindRef(Key));
		}
		for (int32 Index = 0; Index < Found->Polygon.Num(); ++Index)
		{
			const FDreamCityLotEdge* Edge = Found->Edges.IsValidIndex(Index) ? &Found->Edges[Index] : nullptr;
			TArray<FString> Tags;
			for (const FName& Tag : Edge ? Edge->Tags : TArray<FName>())
			{
				Tags.Add(Tag.ToString());
			}
			UE_LOG(LogDreamCity, Display, TEXT("  (%.2f, %.2f) %s %s"), Found->Polygon[Index].X, Found->Polygon[Index].Y,
				Edge ? *StaticEnum<EDreamCityEdgeCategory>()->GetNameStringByValue(static_cast<int64>(Edge->Category)) : TEXT("?"), *FString::Join(Tags, TEXT(" ")));
		}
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

	/** Every city asset in the project and why each should be baked again, if it should: exit 0 when none should, 2
	 *  when one should. Writes nothing. */
	int32 StatusOfAll()
	{
		IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
		Registry.SearchAllAssets(true);
		TArray<FAssetData> Assets;
		Registry.GetAssetsByClass(UDreamCityData::StaticClass()->GetClassPathName(), Assets);
		Assets.Sort([](const FAssetData& A, const FAssetData& B) { return A.PackageName.LexicalLess(B.PackageName); });
		int32 Stale = 0;
		for (const FAssetData& Asset : Assets)
		{
			const UDreamCityData* Data = Cast<UDreamCityData>(Asset.GetAsset());
			if (!Data)
			{
				UE_LOG(LogDreamCity, Error, TEXT("%s: could not be loaded"), *Asset.PackageName.ToString());
				++Stale;
				continue;
			}
			const TArray<FString> Why = DreamCityEditor::WhyToBakeAgain(*Data);
			if (Why.IsEmpty())
			{
				UE_LOG(LogDreamCity, Display, TEXT("%s: up to date"), *Asset.PackageName.ToString());
				continue;
			}
			++Stale;
			UE_LOG(LogDreamCity, Display, TEXT("%s: bake it again: %s"), *Asset.PackageName.ToString(), *FString::Join(Why, TEXT("; ")));
		}
		UE_LOG(LogDreamCity, Display, TEXT("%d of %d city assets should be baked again"), Stale, Assets.Num());
		return Stale > 0 ? 2 : 0;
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

	// -Status -All says, of every city asset in the project, whether it should be baked again: after an upgrade of
	// DreamCity, or of the sources, the one place to find them all.
	if (FParse::Param(*Params, TEXT("Status")) && FParse::Param(*Params, TEXT("All")))
	{
		return StatusOfAll();
	}

	FString CityArgument;
	if (!FParse::Value(*Params, TEXT("City="), CityArgument))
	{
		UE_LOG(LogDreamCity, Error, TEXT("Usage: -run=DreamCityCompile -City=<file.dct | @scope/package> [-Asset=/Game/...] [-Map=/Game/...] [-NoMap | -Preview] [-Offline] [-CellSize=<cm>] [-NavMesh] [-DiscardHandEdits] [-Verify] [-Report=<file.json>] [-Grammar=<name>] [-At=<x>,<y>], or -Status -All"));
		return 1;
	}
	// -Verify compiles and builds, with the map's splines and ground if it names one, and writes nothing.
	const bool bVerify = FParse::Param(*Params, TEXT("Verify"));
	// A compile reports where one in the editor would, for the editor and a text editor to read, unless told where.
	FString ReportPath;
	if (!FParse::Value(*Params, TEXT("Report="), ReportPath) && !bVerify)
	{
		ReportPath = DreamCityEditor::ReportPathOf(CityArgument);
	}
	const FString File = DreamCity::Project::ResolveCity(CityArgument);
	const FString Name = FPaths::GetBaseFilename(File);
	FString AssetPath = FString::Printf(TEXT("/Game/DreamCity/%s"), *Name);
	FParse::Value(*Params, TEXT("Asset="), AssetPath);
	FString MapPath = AssetPath + TEXT("_Map");
	FParse::Value(*Params, TEXT("Map="), MapPath);
	const bool bMap = !FParse::Param(*Params, TEXT("NoMap"));
	const bool bPreview = FParse::Param(*Params, TEXT("Preview"));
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
		const TArray<FString> Why = DreamCityEditor::WhyToBakeAgain(*Data);
		for (const FString& Each : Why)
		{
			UE_LOG(LogDreamCity, Display, TEXT("%s"), *Each);
		}
		UE_LOG(LogDreamCity, Display, TEXT("%s is %s"), *AssetPath, Why.IsEmpty() ? TEXT("up to date with its sources") : TEXT("out of date: bake it again"));
		return Why.IsEmpty() ? 0 : 2;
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
	// Reject this transition before compiling or saving the shared asset: old cells would otherwise remain beside
	// the new preview. Verification does not change the map and needs no transition.
	if (World && bPreview && !bVerify)
	{
		FString Error;
		if (!DreamCityEditor::CanPreviewCity(*World, AssetPath, Error))
		{
			UE_LOG(LogDreamCity, Error, TEXT("%s Use a fresh map for -Preview or compile this map without -Preview."), *Error);
			return 1;
		}
	}

	// What hands changed: the city actor's overrides in the map, else the ones beside the asset. The city actor is also whom
	// the map's plots are for.
	UDreamCityOverrides* Overrides = nullptr;
	const ADreamCityActor* Placed = nullptr;
	if (World)
	{
		for (TActorIterator<ADreamCityActor> It(World); It && (!Overrides || !Placed); ++It)
		{
			if (It->Source != CityArgument)
			{
				continue;
			}
			Placed = Placed ? Placed : *It;
			Overrides = Overrides ? Overrides : It->Overrides.Get();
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
	const bool bOffline = FParse::Param(*Params, TEXT("Offline"));
	// -NoWordAtlas writes its words as triangles, as a city baked before atlases (DreamCity.WordAtlas): to set the two side by side.
	if (FParse::Param(*Params, TEXT("NoWordAtlas")))
	{
		if (IConsoleVariable* Atlas = IConsoleManager::Get().FindConsoleVariable(TEXT("DreamCity.WordAtlas")))
		{
			Atlas->Set(false);
		}
	}
	// The bake before, for its anchors to be held to where it put them.
	const UDreamCityData* Before = FPackageName::DoesPackageExist(AssetPath) ? DreamCity::Project::LoadOrCreateData(AssetPath) : nullptr;
	if (!DreamCity::Project::CompileAndBuild(File, World, Overrides, City, Built, bOffline, nullptr, Placed, Before))
	{
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			UE_LOG(LogDreamCity, Error, TEXT("%s"), *Diagnostic.ToString());
		}
		if (!ReportPath.IsEmpty())
		{
			DreamCityEditor::WriteReport(ReportPath, CityArgument, File, City.Sources, City.Diagnostics, nullptr);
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
		if (!DreamCity::Project::CompileAndBuild(File, World, Styled, City, Built, bOffline, nullptr, Placed, Before))
		{
			return 1;
		}
		Overrides = Styled;
		UE_LOG(LogDreamCity, Display, TEXT("Grown in %s: %d lots"), *Style, Styled->Lots.Num());
	}
	UE_LOG(LogDreamCity, Display, TEXT("Built %d blocks and %d lots in %.1f s: laid out in %.1f s, buildings grown in %.1f s, streets dressed in %.1f s"),
		Built.Layout.Blocks.Num(), Built.Layout.Lots.Num(), FPlatformTime::Seconds() - Started, Built.LayoutSeconds, Built.BuildingsSeconds, Built.StreetsSeconds);
	// -AcceptAnchorMoves: anchors that moved farther than their Tolerance, or are bound to no lot, baked where they stand now,
	// said as warnings; without it they are errors and nothing is written.
	if (FParse::Param(*Params, TEXT("AcceptAnchorMoves")))
	{
		DreamCity::Project::AcceptAnchorMoves(Built);
	}
	TArray<FDreamCityDiagnostic> Diagnostics = City.Diagnostics;
	Diagnostics.Append(Built.Diagnostics);
	DreamCityEditor::LogDiagnostics(Diagnostics, WarningsShown);
	// -At=x,y says what lot has its middle there, in metres: where a diagnostic says it was met, to look at.
	FString At;
	FString AtX;
	FString AtY;
	if (FParse::Value(*Params, TEXT("At="), At, /*bShouldStopOnSeparator=*/ false) && At.Split(TEXT(","), &AtX, &AtY))
	{
		SayLotAt(Built.Layout, FVector2D(FCString::Atod(*AtX), FCString::Atod(*AtY)) * 100.0);
	}
	if (!ReportPath.IsEmpty() && !DreamCityEditor::WriteReport(ReportPath, CityArgument, File, City.Sources, Diagnostics, &Built))
	{
		return 1;
	}
	if (bVerify)
	{
		const bool bErrors = Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error; });
		UE_LOG(LogDreamCity, Display, TEXT("Verified %s: %s"), *File, bErrors ? TEXT("it has errors") : TEXT("it builds"));
		return bErrors ? 1 : 0;
	}

	if (DreamCity::Project::AnchorsStopTheBake(Built))
	{
		UE_LOG(LogDreamCity, Error, TEXT("Not baked, nothing written: its anchors moved farther than their Tolerance or are bound to no lot, as said above. Pass -AcceptAnchorMoves to bake them where they stand now."));
		return 1;
	}

	// Bake into the asset, and draw it in the map.
	UDreamCityData* Data = DreamCity::Project::LoadOrCreateData(AssetPath);
	if (Data->Revision > 0)
	{
		UE_LOG(LogDreamCity, Display, TEXT("Since the last bake: %s"), *DreamCity::Project::Survival(*Data, Built, Overrides).ToString());
	}
	const double BakeStarted = FPlatformTime::Seconds();
	DreamCity::Project::Bake(City, Built, *Data, [](const FString& Mesh) { return DreamCity::Project::MeshExists(Mesh); }, Overrides);
	const double BakeSeconds = FPlatformTime::Seconds() - BakeStarted;
	int32 Triangles = 0;
	for (const FDreamCitySurfaceMesh& Surface : Data->Surfaces)
	{
		Triangles += Surface.Indices.Num() / 3;
	}
	UE_LOG(LogDreamCity, Display, TEXT("Baked %d triangles in %d surfaces, %d pieces of %d meshes, %d pieces along the streets in %.1f s; %d errors, %d warnings"),
		Triangles, Data->Surfaces.Num(), Data->InstanceCount(), Data->Instances.Num(), Data->StreetPieceCount(), BakeSeconds, Data->Errors, Data->Warnings);
	Data->MarkPackageDirty();
	if (!SaveAsset(*Data))
	{
		return 1;
	}
	// And its atlas of words beside it, where the bake drew it again, and its own children of the materials its words are
	// drawn in; what it no longer uses of them taken away, where nothing else refers to it.
	// And its atlas of plates and theirs.
	for (const TSoftObjectPtr<UTexture2D>* Kept : { &Data->WordAtlas, &Data->PlateAtlas })
	{
		if (UTexture2D* Atlas = Kept->Get(); Atlas && Atlas->GetOutermost()->IsDirty() && !SaveAsset(*Atlas))
		{
			return 1;
		}
	}
	// And its raised words' meshes, those it made.
	for (const FDreamCityRaisedWord& Word : Data->Expansion.RaisedWords)
	{
		UObject* Mesh = Word.Mesh.IsEmpty() ? nullptr : FindObject<UObject>(nullptr, *(Word.Mesh + TEXT(".") + FPackageName::GetShortName(Word.Mesh)));
		if (Mesh && Mesh->GetOutermost()->IsDirty() && !SaveAsset(*Mesh))
		{
			return 1;
		}
	}
	for (const TArray<FDreamCityWordMaterial>* Materials : { &Data->Expansion.WordMaterials, &Data->Expansion.PlateMaterials })
	{
		for (const FDreamCityWordMaterial& Each : *Materials)
		{
			UObject* Child = FindObject<UObject>(nullptr, *(Each.Words + TEXT(".") + FPackageName::GetShortName(Each.Words)));
			if (Child && Child->GetOutermost()->IsDirty() && !SaveAsset(*Child))
			{
				return 1;
			}
		}
	}
	DreamCityEditor::DropUnusedWords(*Data);
	// Where each override's lot or piece now stands, for a later compile that no longer makes it to find one like it there.
	if (Overrides && Overrides->GetOutermost() != GetTransientPackage() && DreamCity::Project::AnchorOverrides(Built, *Overrides) > 0)
	{
		Overrides->MarkPackageDirty();
		SaveAsset(*Overrides);
	}
	if (!bMap)
	{
		return 0;
	}

	// Into the map: baked into cells, or, with -Preview, only drawn by the city actor.
	UWorld* NewWorld = World ? nullptr : CreateMap(MapPath, *Data);
	UWorld& Target = World ? *World : *NewWorld;
	ADreamCityActor& Actor = DreamCityEditor::PlaceCity(Target, *Data, CityArgument);
	// The level instances of the lots it reserves, where the bake puts them: held loaded till the map is saved.
	const FDreamCityReservesPlaced Reserves = DreamCityEditor::PlaceReserves(Target, *Data);
	if (Reserves.Placed + Reserves.Moved > 0)
	{
		UE_LOG(LogDreamCity, Display, TEXT("Level instances of its reserves: %d put in, %d moved"), Reserves.Placed, Reserves.Moved);
	}
	Actor.bOffline = bOffline;
	FDreamCityBakeResult Baked;
	if (bPreview)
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
		DreamCityEditor::DropUnusedWords(*Data);
		// -NavMesh: the map made ready for the city's navigation, its chunks a cell each (Navigation.md).
		if (FParse::Param(*Params, TEXT("NavMesh")))
		{
			DreamCityEditor::Navigation::Furnish(Target, *Data, Options.CellSize);
		}
		// Without it, a map whose navigation is built is told where the bake left it behind.
		else if (const int32 Stale = DreamCityEditor::Navigation::StaleChunks(Target); Stale > 0)
		{
			UE_LOG(LogDreamCity, Warning, TEXT("DCF1005: %d of the navigation's chunks in %s are older than the cells they hold: build its navigation again (dcc.ps1 compile -NavMesh, or Build Navigation on the city's actor)"),
				Stale, *MapPath);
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
