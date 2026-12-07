// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityWorldCompile.h"

#include "AssetCompilingManager.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "DreamCityActor.h"
#include "DreamCityCellBake.h"
#include "DreamCityData.h"
#include "DreamCityDctCodes.h"
#include "DreamCityLog.h"
#include "DreamCityOverrides.h"
#include "DreamCityReserves.h"
#include "DreamCityProject.h"
#include "DreamCityZoneActor.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/Level.h"
#include "Engine/SkyLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FileHelpers.h"
#include "Dom/JsonObject.h"
#include "Hash/xxhash.h"
#include "Logging/MessageLog.h"
#include "Logging/TokenizedMessage.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/Optional.h"
#include "Misc/ScopedSlowTask.h"
#include "UObject/ObjectKey.h"
#include "Serialization/JsonSerializer.h"

#define LOCTEXT_NAMESPACE "DreamCityWorldCompile"

namespace DreamCityWorldCompilePrivate
{
	TMap<TObjectKey<ADreamCityActor>, FDreamCityCompileRecord> Records;
	FOnDreamCityCompiled Compiled;

	/** What each city's builds keep for the next: compiled again as its level or sources change, it does again only
	 *  what changed. A compile asked for by hand starts afresh. */
	TMap<TObjectKey<ADreamCityActor>, TUniquePtr<FDreamCityBuildCache>> Caches;

	/** The level instances of each city's reserves a partitioned map loaded to stand them where the bake puts them: kept loaded
	 *  till the next compile, so that they are saved as moved. */
	TMap<TObjectKey<ADreamCityActor>, TArray<FWorldPartitionReference>> ReservesLoaded;

	/** How many warnings the message log lists before it only counts them. */
	constexpr int32 WarningsListed = 500;

	EMessageSeverity::Type SeverityOf(const EDreamCityDiagnosticSeverity Severity)
	{
		switch (Severity)
		{
		case EDreamCityDiagnosticSeverity::Error:
			return EMessageSeverity::Error;
		case EDreamCityDiagnosticSeverity::Warning:
			return EMessageSeverity::Warning;
		default:
			return EMessageSeverity::Info;
		}
	}

	void ToMessageLog(FMessageLog& Log, TConstArrayView<FDreamCityDiagnostic> Diagnostics)
	{
		int32 Warnings = 0;
		for (const FDreamCityDiagnostic& Diagnostic : Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Warning && Warnings++ >= WarningsListed)
			{
				continue;
			}
			const TSharedRef<FTokenizedMessage> Message = FTokenizedMessage::Create(SeverityOf(Diagnostic.Severity));
			// What it is about in the level, first: a link that selects it.
			if (const AActor* Actor = Diagnostic.Object.IsEmpty() ? nullptr : FindObject<AActor>(nullptr, *Diagnostic.Object))
			{
				Message->AddToken(FActorToken::Create(Actor->GetPathName(), Actor->GetActorGuid(), FText::FromString(Actor->GetActorNameOrLabel())));
			}
			Message->AddToken(FTextToken::Create(FText::FromString(Diagnostic.ToString())));
			Log.AddMessage(Message);
		}
		if (Warnings > WarningsListed)
		{
			Log.Info(FText::Format(LOCTEXT("MoreWarnings", "... and {0} more warnings"), Warnings - WarningsListed));
		}
	}

	/** What a zone shows under its name when its city's compile left it out, from what was said of it. */
	FString WhyLeftOut(const ADreamCityZoneActor& Zone, const FDreamCityDiagnostic& Said)
	{
		using namespace DreamCity::DctCodes;
		if (Said.Code == ZoneDistrictNotFound)
		{
			return FString::Printf(TEXT("the city has no district %s"), *Zone.Rules.District.ToString());
		}
		if (Said.Code == ZoneGrammarNotFound)
		{
			return TEXT("a grammar the city does not import");
		}
		if (Said.Code == ZoneYardNotFound)
		{
			return FString::Printf(TEXT("the city imports no yard grammar %s"), *Zone.Rules.Yard.ToString());
		}
		if (Said.Code == ZoneWithoutArea)
		{
			return TEXT("it covers no ground");
		}
		return Said.Code;
	}

	/** Says on each zone for City whether its compile left it out: every compile, the quiet ones after an edit among them,
	 *  which say nothing to the message log. */
	void TellZones(ADreamCityActor& City, const TConstArrayView<FDreamCityDiagnostic> Diagnostics)
	{
		UWorld* World = City.GetWorld();
		if (!World)
		{
			return;
		}
		for (TActorIterator<ADreamCityZoneActor> It(World); It; ++It)
		{
			ADreamCityZoneActor* Zone = *It;
			if (!Zone->Serves(&City))
			{
				continue;
			}
			const FString Path = Zone->GetPathName();
			const FDreamCityDiagnostic* Said = Diagnostics.FindByPredicate([&Path](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Object == Path; });
			Zone->SetLeftOut(Said ? WhyLeftOut(*Zone, *Said) : FString(), Said ? Said->Message : FString());
		}
	}
}

namespace DreamCityEditor
{
	ADreamCityActor& PlaceCity(UWorld& World, UDreamCityData& Data, const FString& City)
	{
		ADreamCityActor* Found = nullptr;
		for (TActorIterator<ADreamCityActor> It(&World); It && !Found; ++It)
		{
			if (It->City == &Data || (!City.IsEmpty() && It->Source == City))
			{
				Found = *It;
			}
		}
		if (!Found)
		{
			Found = World.SpawnActor<ADreamCityActor>(FVector::ZeroVector, FRotator::ZeroRotator);
#if WITH_EDITOR
			Found->SetActorLabel(Data.City.IsEmpty() ? TEXT("City") : Data.City);
#endif
		}
		Found->Modify();
		Found->City = &Data;
		Found->Source = City;
		Found->MarkPackageDirty();
		return *Found;
	}

	void FurnishNewMap(UWorld& World, const UDreamCityData& Data)
	{
		// Everything movable, so nothing waits on a lighting build.
		ADirectionalLight* Sun = World.SpawnActor<ADirectionalLight>(FVector(0, 0, 10000), FRotator(-38, -50, 0));
		Sun->GetRootComponent()->SetMobility(EComponentMobility::Movable);
		Sun->GetComponent()->SetAtmosphereSunLight(true);
		ASkyLight* Sky = World.SpawnActor<ASkyLight>(FVector(0, 0, 10000), FRotator::ZeroRotator);
		Sky->GetLightComponent()->SetMobility(EComponentMobility::Movable);
		Sky->GetLightComponent()->bRealTimeCapture = true;
		AActor* Atmosphere = World.SpawnActor<ASkyAtmosphere>(FVector::ZeroVector, FRotator::ZeroRotator);
		AActor* Fog = World.SpawnActor<AExponentialHeightFog>(FVector::ZeroVector, FRotator::ZeroRotator);
#if WITH_EDITOR
		// Sky and sun belong to the whole world, not a cell of it.
		for (AActor* Actor : TArray<AActor*>{ Sun, Sky, Atmosphere, Fog })
		{
			Actor->SetIsSpatiallyLoaded(false);
		}
#endif

#if WITH_EDITORONLY_DATA
		// The editor opens the map looking down over the whole city from its south-west.
		constexpr int32 PerspectiveView = 3; // ELevelViewportType::LVT_Perspective, an editor type
		if (Data.Bounds.IsValid && World.EditorViews.IsValidIndex(PerspectiveView))
		{
			const FVector Centre = Data.Bounds.GetCenter();
			const double Span = FMath::Max(Data.Bounds.GetSize().X, Data.Bounds.GetSize().Y);
			const FVector Eye = Centre + FVector(-0.55, -0.55, 0.45) * Span;
			World.EditorViews[PerspectiveView] = FLevelViewportInfo(Eye, (Centre - Eye).Rotation(), World.EditorViews[PerspectiveView].CamOrthoZoom);
		}
#endif
	}

	UDreamCityOverrides* OverridesOf(ADreamCityActor& City)
	{
		if (!City.Overrides && City.City)
		{
			const FString Path = City.City->GetOutermost()->GetName() + TEXT("_Overrides");
			const bool bNew = !FPackageName::DoesPackageExist(Path);
			City.Modify();
			City.Overrides = DreamCity::Project::LoadOrCreateOverrides(Path);
			if (bNew)
			{
				FAssetRegistryModule::AssetCreated(City.Overrides);
			}
			City.Overrides->MarkPackageDirty();
		}
		return City.Overrides;
	}

	bool SaveAll(const FString& Root)
	{
		// Saved as gathered here. The editor's own Save All collects garbage before it gathers, and outside a transaction
		// nothing holds the empty package of a cell a bake removed: it would go, and its file would stay on disk, the
		// cell coming back each time the map is opened. The cells' meshes build in the background; each is saved built, its
		// distance field with it.
		FAssetCompilingManager::Get().FinishAllCompilation();
		TArray<UPackage*> Dirty;
		FEditorFileUtils::GetDirtyWorldPackages(Dirty);
		FEditorFileUtils::GetDirtyContentPackages(Dirty);
		if (!Root.IsEmpty())
		{
			Dirty.RemoveAll([&Root](const UPackage* Package) { return !Package->GetName().StartsWith(Root); });
		}
		const bool bSaved = UEditorLoadingAndSavingUtils::SavePackages(Dirty, true);
		UE_LOG(LogDreamCity, Display, TEXT("%s %d packages"), bSaved ? TEXT("Saved") : TEXT("Could not save all of"), Dirty.Num());
		return bSaved;
	}

	void LogDiagnostics(const TConstArrayView<FDreamCityDiagnostic> Diagnostics, const int32 WarningsShown)
	{
		int32 Warnings = 0;
		for (const FDreamCityDiagnostic& Diagnostic : Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				UE_LOG(LogDreamCity, Warning, TEXT("%s"), *Diagnostic.ToString());
			}
			else if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Warning && Warnings++ < WarningsShown)
			{
				UE_LOG(LogDreamCity, Display, TEXT("%s"), *Diagnostic.ToString());
			}
		}
		if (Warnings > WarningsShown)
		{
			UE_LOG(LogDreamCity, Display, TEXT("... and %d more warnings"), Warnings - WarningsShown);
		}
	}

	bool WriteReport(const FString& Path, const FString& City, const FString& File, const TMap<FString, FString>& Sources,
		const TConstArrayView<FDreamCityDiagnostic> Diagnostics, const FDreamCityBuiltCity* Built)
	{
		const TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
		Root->SetStringField(TEXT("city"), City);
		Root->SetStringField(TEXT("file"), File.IsEmpty() ? FString() : FPaths::ConvertRelativePathToFull(File));
		Root->SetBoolField(TEXT("compiled"), Built != nullptr);
		Root->SetStringField(TEXT("time"), FDateTime::UtcNow().ToIso8601());
		const TSharedRef<FJsonObject> Read = MakeShared<FJsonObject>();
		for (const TPair<FString, FString>& Source : Sources)
		{
			Read->SetStringField(Source.Key, Source.Value);
		}
		Root->SetObjectField(TEXT("sources"), Read);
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
			Entry->SetStringField(TEXT("file"), Diagnostic.File.IsEmpty() ? FString() : FPaths::ConvertRelativePathToFull(Diagnostic.File));
			Entry->SetNumberField(TEXT("line"), Diagnostic.Line);
			Entry->SetNumberField(TEXT("column"), Diagnostic.Column);
			Entry->SetNumberField(TEXT("count"), Diagnostic.Count);
			TArray<TSharedPtr<FJsonValue>> Ids;
			for (const FDreamCityId& Id : Diagnostic.Ids)
			{
				Ids.Add(MakeShared<FJsonValueString>(Id.ToString()));
			}
			Entry->SetArrayField(TEXT("ids"), Ids);
			if (!Diagnostic.Object.IsEmpty())
			{
				Entry->SetStringField(TEXT("object"), Diagnostic.Object);
			}
			Said.Add(MakeShared<FJsonValueObject>(Entry));
		}
		Root->SetNumberField(TEXT("errors"), Errors);
		Root->SetNumberField(TEXT("warnings"), Warnings);
		if (Built)
		{
			Root->SetNumberField(TEXT("blocks"), Built->Layout.Blocks.Num());
			Root->SetNumberField(TEXT("lots"), Built->Layout.Lots.Num());
			// Which lots, as one hash of their identities in order: two builds with as many lots may still not have the same.
			FXxHash64Builder LotIds;
			for (const FDreamCityLot& Lot : Built->Layout.Lots)
			{
				const FString Id = Lot.Id.ToString();
				LotIds.Update(*Id, Id.Len() * sizeof(TCHAR));
			}
			Root->SetStringField(TEXT("lotIds"), FString::Printf(TEXT("%016llx"), LotIds.Finalize().Hash));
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
			// Where each anchor stands, m, and which way it faces, degrees: what a tool shows by the statement naming it.
			TArray<TSharedPtr<FJsonValue>> Anchors;
			for (const FDreamCityAnchor& Anchor : Built->Anchors)
			{
				const TSharedRef<FJsonObject> Entry = MakeShared<FJsonObject>();
				Entry->SetStringField(TEXT("id"), Anchor.Id.ToString());
				Entry->SetStringField(TEXT("lot"), Anchor.Lot.ToString());
				const FVector At = Anchor.World.GetLocation() / 100.0;
				Entry->SetArrayField(TEXT("at"), { MakeShared<FJsonValueNumber>(At.X), MakeShared<FJsonValueNumber>(At.Y), MakeShared<FJsonValueNumber>(At.Z) });
				Entry->SetNumberField(TEXT("yaw"), Anchor.World.Rotator().Yaw);
				Anchors.Add(MakeShared<FJsonValueObject>(Entry));
			}
			if (!Anchors.IsEmpty())
			{
				Root->SetArrayField(TEXT("anchors"), Anchors);
			}
		}
		Root->SetArrayField(TEXT("diagnostics"), Said);
		FString Text;
		const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Text);
		FJsonSerializer::Serialize(Root, Writer);
		const bool bWritten = FFileHelper::SaveStringToFile(Text, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		UE_LOG(LogDreamCity, Display, TEXT("%s %s"), bWritten ? TEXT("Reported to") : TEXT("Could not report to"), *Path);
		return bWritten;
	}

	FString ReportPathOf(const FString& Source)
	{
		FString Name = Source;
		Name.RemoveFromStart(TEXT("@"));
		for (const TCHAR Separator : { TEXT('/'), TEXT('\\'), TEXT(':') })
		{
			Name.ReplaceCharInline(Separator, TEXT('_'));
		}
		return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("DreamCity/Diagnostics"), Name + TEXT(".json"));
	}

	TArray<FString> WhyToBakeAgain(const UDreamCityData& Data)
	{
		TArray<FString> Why;
		for (const FDreamCitySourceChange& Change : DreamCity::Project::ChangedSources(Data.Sources))
		{
			Why.Add(FString::Printf(TEXT("%s %s since the bake"), *Change.Source, Change.bMissing ? TEXT("gone") : TEXT("changed")));
		}
		if (Data.Expansion.bUnreadable)
		{
			Why.Add(TEXT("its grammars were baked in a form this build no longer reads"));
		}
		// Made by an older DreamCity: only what a bake now would add makes it out of date.
		const int32 Made = Data.MadeVersion();
		const TArray<FString> Lacking = Made < UDreamCityData::LatestVersion() ? Data.LackingSince(Made) : TArray<FString>();
		if (!Lacking.IsEmpty())
		{
			Why.Add(FString::Printf(TEXT("saved by an older DreamCity (data version %d, now %d), which did not bake %s"), Made, UDreamCityData::LatestVersion(),
				*FString::Join(Lacking, TEXT(", "))));
		}
		return Why;
	}

	const FDreamCityCompileRecord* LastCompile(const ADreamCityActor& Actor)
	{
		using namespace DreamCityWorldCompilePrivate;
		return Records.Find(&Actor);
	}

	TArray<FName> DistrictsFor(const ADreamCityZoneActor& Zone)
	{
		using namespace DreamCityWorldCompilePrivate;
		TArray<FName> Districts;
		UWorld* World = Zone.GetWorld();
		if (!World)
		{
			return Districts;
		}
		for (TActorIterator<ADreamCityActor> It(World); It; ++It)
		{
			const FDreamCityCompileRecord* Record = Zone.Serves(*It) ? Records.Find(*It) : nullptr;
			if (Record)
			{
				for (const FName District : Record->Districts)
				{
					Districts.AddUnique(District);
				}
			}
		}
		return Districts;
	}

	FOnDreamCityCompiled& OnCityCompiled()
	{
		using namespace DreamCityWorldCompilePrivate;
		return Compiled;
	}

	bool CompileActor(ADreamCityActor& Actor, const bool bQuiet)
	{
		using namespace DreamCityWorldCompilePrivate;
		FMessageLog Log(TEXT("DreamCity"));
		if (Actor.Source.IsEmpty())
		{
			if (!bQuiet)
			{
				Log.Error(FText::Format(LOCTEXT("NoSource", "{0} has no Source: name the .dct it is compiled from"), FText::FromString(Actor.GetActorNameOrLabel())));
				Log.Open(EMessageSeverity::Error);
			}
			return false;
		}
		TOptional<FScopedSlowTask> Task;
		if (!bQuiet)
		{
			Task.Emplace(2, FText::Format(LOCTEXT("Compiling", "Compiling {0}"), FText::FromString(Actor.Source)));
			Task->MakeDialog();
			Task->EnterProgressFrame(1);
		}

		const FString File = DreamCity::Project::ResolveCity(Actor.Source);
		FDreamCityCompiledCity City;
		FDreamCityBuiltCity Built;
		const double Started = FPlatformTime::Seconds();
		for (auto It = Caches.CreateIterator(); It; ++It)
		{
			if (!It.Key().ResolveObjectPtr())
			{
				It.RemoveCurrent();
			}
		}
		TUniquePtr<FDreamCityBuildCache>& Cache = Caches.FindOrAdd(&Actor);
		if (!Cache || !bQuiet)
		{
			Cache = MakeUnique<FDreamCityBuildCache>();
		}
		bool bBuilt = DreamCity::Project::CompileAndBuild(File, Actor.GetWorld(), Actor.Overrides, City, Built, Actor.bOffline, Cache.Get(), &Actor, Actor.City);
		// Anchors that moved too far or are bound to nothing stop it, the city left as it was, unless the actor accepts them.
		if (bBuilt && Actor.bAcceptAnchorMoves)
		{
			DreamCity::Project::AcceptAnchorMoves(Built);
		}
		const bool bAnchorsStop = bBuilt && DreamCity::Project::AnchorsStopTheBake(Built);
		if (!bQuiet)
		{
			Log.NewPage(FText::Format(LOCTEXT("Page", "{0}"), FText::FromString(Actor.Source)));
			ToMessageLog(Log, City.Diagnostics);
		}
		// What tools read, a text editor's among them: every compile in the editor says what it found.
		FDreamCityCompileRecord& Record = Records.FindOrAdd(&Actor);
		Record.Source = Actor.Source;
		Record.File = File;
		Record.bBuilt = bBuilt;
		Record.When = FDateTime::Now();
		Record.Diagnostics = City.Diagnostics;
		Record.Districts.Reset();
		for (const FDreamCityDistrictRules& District : City.Definition.Districts)
		{
			Record.Districts.Add(District.Name);
		}
		if (bBuilt)
		{
			Record.Diagnostics.Append(Built.Diagnostics);
		}
		TellZones(Actor, Record.Diagnostics);
		WriteReport(ReportPathOf(Actor.Source), Actor.Source, File, City.Sources, Record.Diagnostics, bBuilt ? &Built : nullptr);
		if (bAnchorsStop)
		{
			if (!bQuiet)
			{
				ToMessageLog(Log, Built.Diagnostics);
				Log.Error(LOCTEXT("AnchorsStop", "Not baked: its anchors moved farther than their Tolerance or are bound to no lot, as said above. To bake them where they stand now, tick Accept Anchor Moves on the city actor and compile again."));
			}
			for (const FDreamCityDiagnostic& Diagnostic : Built.Diagnostics)
			{
				if (bQuiet && Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
				{
					UE_LOG(LogDreamCity, Error, TEXT("%s: %s"), *Diagnostic.Code, *Diagnostic.Message);
				}
			}
			bBuilt = false;
			Record.bBuilt = false;
		}
		if (!bBuilt)
		{
			Record.Seconds = FPlatformTime::Seconds() - Started;
			if (bQuiet)
			{
				UE_LOG(LogDreamCity, Warning, TEXT("%s does not compile any more; Dream City lists what it found"), *Actor.Source);
			}
			else
			{
				Log.Open(EMessageSeverity::Error);
			}
			Compiled.Broadcast(Actor);
			return false;
		}
		if (!bQuiet)
		{
			ToMessageLog(Log, Built.Diagnostics);
			Task->EnterProgressFrame(1);
		}
		UDreamCityData* Data = Actor.City;
		if (!Data)
		{
			const FString Name = City.Definition.City.IsEmpty() ? FPaths::GetBaseFilename(File) : City.Definition.City;
			Data = DreamCity::Project::LoadOrCreateData(FString::Printf(TEXT("/Game/DreamCity/%s"), *Name));
			FAssetRegistryModule::AssetCreated(Data);
		}
		if (Data->Revision > 0 && !bQuiet)
		{
			Log.Info(FText::Format(LOCTEXT("Survival", "Since the last bake: {0}"), FText::FromString(DreamCity::Project::Survival(*Data, Built, Actor.Overrides).ToString())));
		}
		DreamCity::Project::Bake(City, Built, *Data, [](const FString& Mesh) { return DreamCity::Project::MeshExists(Mesh); }, Actor.Overrides, Cache.Get());
		Data->MarkPackageDirty();
		// Where each override's lot or piece now stands, for a later compile that no longer makes it to find one like it there.
		if (Actor.Overrides && DreamCity::Project::AnchorOverrides(Built, *Actor.Overrides) > 0)
		{
			Actor.Overrides->MarkPackageDirty();
		}
		// The level instances of the lots it reserves, where the bake puts them.
		if (UWorld* World = Actor.GetWorld())
		{
			FDreamCityReservesPlaced Reserves = PlaceReserves(*World, *Data);
			ReservesLoaded.FindOrAdd(&Actor) = MoveTemp(Reserves.Loaded);
			if (!bQuiet && Reserves.Placed + Reserves.Moved > 0)
			{
				Log.Info(FText::Format(LOCTEXT("Reserves", "Level instances of its reserves: {0} put in, {1} moved"), Reserves.Placed, Reserves.Moved));
			}
		}
		Actor.Modify();
		Actor.City = Data;
		// Only what changed is drawn again: a spline dragged redraws the squares round it.
		Actor.Redraw();
		// What it kept for its words and no longer uses, where nothing else refers to it.
		DropUnusedWords(*Data);
		Record.Seconds = FPlatformTime::Seconds() - Started;
		Compiled.Broadcast(Actor);

		if (bQuiet)
		{
			UE_LOG(LogDreamCity, Log, TEXT("Compiled %s again in %.2f s"), *Data->City, Record.Seconds);
			return true;
		}
		Log.Info(FText::Format(LOCTEXT("Done", "{0}: {1} blocks, {2} lots, {3} pieces in {4} s; {5} errors, {6} warnings"),
			FText::FromString(Data->City), Built.Layout.Blocks.Num(), Built.Layout.Lots.Num(), Data->InstanceCount(),
			FText::AsNumber(FMath::RoundToInt(Record.Seconds * 10.0) / 10.0), Data->Errors, Data->Warnings));
		Log.Notify(FText::Format(LOCTEXT("Compiled", "Compiled {0}"), FText::FromString(Data->City)), Data->Errors > 0 ? EMessageSeverity::Warning : EMessageSeverity::Info, true);
		return true;
	}

	void BakeActor(ADreamCityActor& Actor, const bool bQuiet)
	{
		static FDreamCityBakeResult LastBake;
		UWorld* World = Actor.GetWorld();
		if (!World || !CompileActor(Actor, bQuiet) || !Actor.City)
		{
			return;
		}
		LastBake = FDreamCityBakeResult();
		BakeCells(*World, *Actor.City, FDreamCityBakeOptions(), LastBake);
		if (LastBake.HandEdits > 0)
		{
			FMessageLog Log(TEXT("DreamCity"));
			Log.Error(FText::Format(LOCTEXT("HandEdits", "{0}'s cells hold {1} hand edits: adopt, revert or let go of them in Dream City Hand Edits, then bake again"),
				FText::FromString(Actor.City->City), LastBake.HandEdits));
			Log.Open(EMessageSeverity::Error);
			OpenHandEdits();
			return;
		}
		// The cells' meshes now read what it uses for its words: what it no longer uses, nothing else refers to.
		DropUnusedWords(*Actor.City);
		if (bQuiet)
		{
			UE_LOG(LogDreamCity, Log, TEXT("Baked %s again into %d cells (%d new, %d removed, %d unchanged)"), *Actor.City->City, LastBake.Cells, LastBake.Added, LastBake.Removed, LastBake.Unchanged);
			return;
		}
		FMessageLog(TEXT("DreamCity")).Info(FText::Format(LOCTEXT("Baked", "{0} baked into {1} cells ({2} new, {3} removed): save the level to keep them"),
			FText::FromString(Actor.City->City), LastBake.Cells, LastBake.Added, LastBake.Removed));
	}
}

#undef LOCTEXT_NAMESPACE
