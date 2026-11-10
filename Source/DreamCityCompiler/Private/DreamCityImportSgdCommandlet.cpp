// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityImportSgdCommandlet.h"

#include "DreamCityDcgCompiler.h"
#include "DreamCityDckCodes.h"
#include "DreamCityDckCompiler.h"
#include "DreamCityLog.h"
#include "DreamCityProject.h"
#include "DreamCitySgdImport.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

UDreamCityImportSgdCommandlet::UDreamCityImportSgdCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UDreamCityImportSgdCommandlet::Main(const FString& Params)
{
	FString Sgd;
	FString Kit;
	FString Grammar;
	if (!FParse::Value(*Params, TEXT("Sgd="), Sgd) || !FParse::Value(*Params, TEXT("Kit="), Kit) || !FParse::Value(*Params, TEXT("Grammar="), Grammar))
	{
		UE_LOG(LogDreamCity, Error, TEXT("Usage: -run=DreamCityImportSgd -Sgd=<object path, such as /CitySamplePCG/PCG/DataAssets/Buildings/CHA/SGD_CHA_A> -Kit=<package, such as @game/kits/CHA_A> -Grammar=<package, such as @game/grammars/CHA_A> [-Part=Sidewalk|Road] [-Force]"));
		return 1;
	}
	// Which part of a street a road's cross-section dresses: as its slots say unless this says.
	FString PartWord;
	EDreamCitySgdPart Part = EDreamCitySgdPart::Auto;
	if (FParse::Value(*Params, TEXT("Part="), PartWord))
	{
		if (PartWord.Equals(TEXT("Sidewalk"), ESearchCase::IgnoreCase))
		{
			Part = EDreamCitySgdPart::Sidewalk;
		}
		else if (PartWord.Equals(TEXT("Road"), ESearchCase::IgnoreCase))
		{
			Part = EDreamCitySgdPart::Road;
		}
		else
		{
			UE_LOG(LogDreamCity, Error, TEXT("-Part is Sidewalk or Road, not %s"), *PartWord);
			return 1;
		}
	}

	// Where the files go: those their packages name, which are never silently replaced.
	const FDreamCityPackages Packages = FDreamCityPackages::Default();
	FString KitFile;
	FString GrammarFile;
	if (!Packages.Resolve(Kit, TEXT(".dck"), KitFile) || !Packages.Resolve(Grammar, TEXT(".dcg"), GrammarFile))
	{
		UE_LOG(LogDreamCity, Error, TEXT("%s or %s is in no package root: name them @dreamcity/..., @game/... or /Game/..."), *Kit, *Grammar);
		return 1;
	}
	KitFile = FPaths::ConvertRelativePathToFull(KitFile);
	GrammarFile = FPaths::ConvertRelativePathToFull(GrammarFile);
	const bool bForce = FParse::Param(*Params, TEXT("Force"));
	for (const FString& File : { KitFile, GrammarFile })
	{
		if (IFileManager::Get().FileExists(*File) && !bForce)
		{
			UE_LOG(LogDreamCity, Error, TEXT("%s is already there; -Force replaces it"), *File);
			return 1;
		}
	}
	// The grammar is named as its file is.
	const FString GrammarName = FPaths::GetBaseFilename(GrammarFile);

	FDreamCitySgdDefinition Definition;
	FString Error;
	if (!DreamCity::Sgd::Read(Sgd, Definition, Error))
	{
		UE_LOG(LogDreamCity, Error, TEXT("%s"), *Error);
		return 1;
	}
	const FDreamCitySgdImport Import = DreamCity::Sgd::Write(Definition, Kit, GrammarName, LINE_TERMINATOR, Part);
	for (const FString& Each : Import.Errors)
	{
		UE_LOG(LogDreamCity, Error, TEXT("%s"), *Each);
	}
	if (!Import.IsValid())
	{
		UE_LOG(LogDreamCity, Error, TEXT("%s cannot be imported; nothing was written"), *Definition.Path);
		return 1;
	}

	// Compiled before anything is written: the kit with the meshes, a mesh not in the project its only allowed
	// complaint, and the grammar against the kit.
	bool bCompiles = true;
	const FDreamCityDckResult CompiledKit = DreamCity::Dck::Compile(Import.Kit, &DreamCity::Project::AssetMeshes());
	for (const FDreamCityDiagnostic& Diagnostic : CompiledKit.Diagnostics)
	{
		const bool bMissing = Diagnostic.Code == DreamCity::DckCodes::MeshNotFound
			&& Import.MissingMeshes.ContainsByPredicate([&Diagnostic](const FString& Mesh) { return Diagnostic.Message.Contains(Mesh); });
		if (bMissing)
		{
			continue;
		}
		const bool bError = Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error;
		bCompiles &= !bError;
		if (bError)
		{
			UE_LOG(LogDreamCity, Error, TEXT("%s: %s"), *KitFile, *Diagnostic.ToString());
		}
		else
		{
			UE_LOG(LogDreamCity, Warning, TEXT("%s: %s"), *KitFile, *Diagnostic.ToString());
		}
	}
	const FDreamCityKit* Compiled = CompiledKit.Find(Kit);
	const FDreamCityDcgResult CompiledGrammar = DreamCity::Dcg::Compile(Import.Grammar, GrammarFile, Compiled);
	for (const FDreamCityDiagnostic& Diagnostic : CompiledGrammar.Diagnostics)
	{
		const bool bError = Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error;
		bCompiles &= !bError;
		if (bError)
		{
			UE_LOG(LogDreamCity, Error, TEXT("%s"), *Diagnostic.ToString());
		}
		else
		{
			UE_LOG(LogDreamCity, Warning, TEXT("%s"), *Diagnostic.ToString());
		}
	}
	if (!bCompiles || !Compiled || !CompiledGrammar.Find(FName(GrammarName)))
	{
		UE_LOG(LogDreamCity, Error, TEXT("What %s was written as does not compile; nothing was written"), *Definition.Path);
		return 1;
	}

	for (const TPair<FString, FString>& File : { TPair<FString, FString>(KitFile, Import.Kit), TPair<FString, FString>(GrammarFile, Import.Grammar) })
	{
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(File.Key), true);
		if (!FFileHelper::SaveStringToFile(File.Value, *File.Key, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
		{
			UE_LOG(LogDreamCity, Error, TEXT("Could not write %s"), *File.Key);
			return 1;
		}
	}

	for (const FString& Note : Import.LeftOut)
	{
		UE_LOG(LogDreamCity, Display, TEXT("Left out: %s"), *Note);
	}
	if (!Import.MissingMeshes.IsEmpty())
	{
		TArray<FString> First(Import.MissingMeshes.GetData(), FMath::Min(Import.MissingMeshes.Num(), 3));
		UE_LOG(LogDreamCity, Warning, TEXT("%d of the kit's meshes are not in this project, %s%s: their slots are sized from the rules alone, and a city built with the kit reports them (DCK8002) until they are brought in"),
			Import.MissingMeshes.Num(), *FString::Join(First, TEXT(", ")), Import.MissingMeshes.Num() > First.Num() ? TEXT(" and more") : TEXT(""));
	}
	UE_LOG(LogDreamCity, Display, TEXT("Wrote %s: kit %s, %d slots"), *KitFile, *Kit, Import.Slots);
	if (Import.bProfile)
	{
		UE_LOG(LogDreamCity, Display, TEXT("Wrote %s: street profile %s dressing %s, %d slots across it"), *GrammarFile, *GrammarName,
			Import.Part == EDreamCitySgdPart::Sidewalk ? TEXT("each sidewalk") : TEXT("the carriageway"), Import.Levels);
		return 0;
	}
	UE_LOG(LogDreamCity, Display, TEXT("Wrote %s: grammar %s, %d levels; %s's string needs the widest face, %.2f m, and on a narrower face a level places nothing"),
		*GrammarFile, *GrammarName, Import.Levels, *Import.WidestLevel, Import.WidestFace / 100.0);
	return 0;
}
