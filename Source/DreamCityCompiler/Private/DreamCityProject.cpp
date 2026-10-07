// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityProject.h"

#include "Async/ParallelFor.h"
#include "DreamCityDcgCompiler.h"
#include "DreamCityGrammarVM.h"
#include "Hash/xxhash.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace DreamCityProjectPrivate
{
	class FDiskFiles final : public IDreamCityTextFiles
	{
	public:
		virtual bool Read(const FString& File, FString& OutText) const override
		{
			return FFileHelper::LoadFileToString(OutText, *File);
		}
	};

	/** Adds diagnostics, those that name no file of their own said to be about File. */
	void Attribute(TArray<FDreamCityDiagnostic>& Into, TArray<FDreamCityDiagnostic> From, const FString& File)
	{
		for (FDreamCityDiagnostic& Diagnostic : From)
		{
			if (Diagnostic.File.IsEmpty())
			{
				Diagnostic.File = File;
			}
			Into.Add(MoveTemp(Diagnostic));
		}
	}

	void Report(TArray<FDreamCityDiagnostic>& Into, const TCHAR* Code, const EDreamCityDiagnosticSeverity Severity, const FString& File, const FString& Message)
	{
		FDreamCityDiagnostic& Diagnostic = Into.AddDefaulted_GetRef();
		Diagnostic.Code = Code;
		Diagnostic.Severity = Severity;
		Diagnostic.File = File;
		Diagnostic.Message = Message;
	}

	/** Reads the file a package names; false, reported against From, when it cannot. */
	bool ReadPackage(const FDreamCityProjectSources& Sources, const IDreamCityTextFiles& Files, const FString& Package, const TCHAR* Extension, const FString& From,
		FString& OutFile, FString& OutText, FDreamCityCompiledCity& Out)
	{
		using namespace DreamCity::DctCodes;
		if (!Sources.Packages.Resolve(Package, Extension, OutFile))
		{
			Report(Out.Diagnostics, PackageNotFound, EDreamCityDiagnosticSeverity::Error, From, FString::Printf(TEXT("%s is in no package root the compile knows"), *Package));
			return false;
		}
		if (!Files.Read(OutFile, OutText))
		{
			Report(Out.Diagnostics, FileNotFound, EDreamCityDiagnosticSeverity::Error, From, FString::Printf(TEXT("%s names %s, and there is no such file"), *Package, *OutFile));
			return false;
		}
		Out.Sources.Add(OutFile, DreamCity::Project::Fingerprint(OutText));
		return true;
	}
}

bool FDreamCityPackages::Resolve(const FStringView Package, const FStringView Extension, FString& OutFile) const
{
	FString Scope;
	FString Rest;
	if (Package.StartsWith(TEXT('@')))
	{
		int32 Slash = INDEX_NONE;
		if (!Package.FindChar(TEXT('/'), Slash))
		{
			return false;
		}
		Scope = FString(Package.Mid(1, Slash - 1));
		Rest = FString(Package.Mid(Slash + 1));
	}
	else if (Package.StartsWith(TEXT("/Game/")))
	{
		Scope = TEXT("Game");
		Rest = FString(Package.Mid(6));
	}
	else
	{
		return false;
	}
	const FString* Root = Roots.Find(Scope);
	if (!Root || Rest.IsEmpty())
	{
		return false;
	}
	OutFile = FPaths::Combine(*Root, Rest);
	if (FPaths::GetExtension(OutFile).IsEmpty())
	{
		OutFile += Extension;
	}
	return true;
}

FDreamCityPackages FDreamCityPackages::Default()
{
	FDreamCityPackages Packages;
	if (const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("DreamCity")))
	{
		Packages.Roots.Add(TEXT("dreamcity"), FPaths::Combine(Plugin->GetBaseDir(), TEXT("Library")));
	}
	Packages.Roots.Add(TEXT("Game"), FPaths::Combine(FPaths::ProjectDir(), TEXT("DCity")));
	return Packages;
}

bool FDreamCityCompiledCity::HasErrors() const
{
	return Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error; });
}

namespace DreamCity::Project
{
	using namespace DreamCityProjectPrivate;

	FString Fingerprint(const FStringView Text)
	{
		const FTCHARToUTF8 Utf8(Text.GetData(), Text.Len());
		return FString::Printf(TEXT("%016llx"), FXxHash64::HashBuffer(Utf8.Get(), Utf8.Length()).Hash);
	}

	FDreamCityCompiledCity CompileCity(const FString& File, const FDreamCityProjectSources& Sources)
	{
		using namespace DreamCity::DctCodes;
		const FDiskFiles Disk;
		const IDreamCityTextFiles& Files = Sources.Files ? *Sources.Files : static_cast<const IDreamCityTextFiles&>(Disk);
		FDreamCityCompiledCity Out;

		FString Text;
		if (!Files.Read(File, Text))
		{
			Report(Out.Diagnostics, FileNotFound, EDreamCityDiagnosticSeverity::Error, File, TEXT("there is no such file"));
			return Out;
		}
		Out.Sources.Add(File, Fingerprint(Text));
		FDreamCityDctResult City = Dct::Compile(Text, Sources.Splines);
		// The imports are resolved here, so the front end's word that they are not is moot.
		City.Diagnostics.RemoveAll([](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Code == ImportNotResolved; });
		Attribute(Out.Diagnostics, MoveTemp(City.Diagnostics), File);
		Out.Definition = MoveTemp(City.City);

		// The grammars it imports.
		for (const FString& Import : City.Imports)
		{
			FString GrammarFile;
			FString GrammarText;
			if (!ReadPackage(Sources, Files, Import, TEXT(".dcg"), File, GrammarFile, GrammarText, Out))
			{
				continue;
			}
			FDreamCityDcgResult Grammars = Dcg::Compile(GrammarText, GrammarFile);
			Attribute(Out.Diagnostics, MoveTemp(Grammars.Diagnostics), GrammarFile);
			for (FDreamCityGrammarIR& Grammar : Grammars.Grammars)
			{
				if (Out.Grammars.Contains(Grammar.Name))
				{
					Report(Out.Diagnostics, DuplicateName, EDreamCityDiagnosticSeverity::Error, GrammarFile,
						FString::Printf(TEXT("grammar %s comes from two imports"), *Grammar.Name.ToString()));
					continue;
				}
				Out.Grammars.Add(Grammar.Name, MoveTemp(Grammar));
			}
		}

		// The kits those grammars are built from.
		TArray<FName> Names;
		Out.Grammars.GetKeys(Names);
		Names.Sort(FNameLexicalLess());
		for (const FName Name : Names)
		{
			const FDreamCityGrammarIR& Grammar = Out.Grammars[Name];
			if (Grammar.Kit.IsEmpty() || Out.Kits.Contains(Grammar.Kit))
			{
				continue;
			}
			FString KitFile;
			FString KitText;
			if (!ReadPackage(Sources, Files, Grammar.Kit, TEXT(".dck"), Grammar.SourceFile, KitFile, KitText, Out))
			{
				continue;
			}
			FDreamCityDckResult Kits = Dck::Compile(KitText, Sources.Meshes);
			Attribute(Out.Diagnostics, MoveTemp(Kits.Diagnostics), KitFile);
			for (FDreamCityKit& Kit : Kits.Kits)
			{
				const FString KitName = Kit.Name;
				Out.Kits.FindOrAdd(KitName) = MoveTemp(Kit);
			}
			if (!Out.Kits.Contains(Grammar.Kit))
			{
				Report(Out.Diagnostics, PackageNotFound, EDreamCityDiagnosticSeverity::Error, KitFile, FString::Printf(TEXT("there is no kit %s here"), *Grammar.Kit));
			}
		}

		// Grammars the city names that no import holds.
		TArray<FName> Named;
		for (const FDreamCityDistrictRules& District : Out.Definition.Districts)
		{
			for (const TPair<FName, double>& Grammar : District.Grammars)
			{
				Named.AddUnique(Grammar.Key);
			}
		}
		for (const FDreamCityLandmark& Landmark : Out.Definition.Landmarks)
		{
			for (const TPair<FName, double>& Grammar : Landmark.Grammars)
			{
				Named.AddUnique(Grammar.Key);
			}
		}
		for (const FName Name : Named)
		{
			if (!Out.Grammars.Contains(Name))
			{
				Report(Out.Diagnostics, GrammarNotFound, EDreamCityDiagnosticSeverity::Warning, File,
					FString::Printf(TEXT("no import holds grammar %s: its lots are left open"), *Name.ToString()));
			}
		}
		return Out;
	}

	FDreamCityBuiltCity BuildCity(const FDreamCityCompiledCity& City, FDreamCityPCGRunner* Runner)
	{
		FDreamCityBuiltCity Out;
		Out.Layout = DreamCity::BuildCity(City.Definition, Runner);
		Out.Diagnostics = Out.Layout.Diagnostics;

		// Every lot whose grammar the city holds, each a pure function of the lot, the grammar and the kit.
		static const FDreamCityKit NoKit;
		const TArray<FDreamCityLot>& Lots = Out.Layout.Lots;
		Out.Buildings.SetNum(Lots.Num());
		ParallelFor(Lots.Num(), [&City, &Lots, &Out](const int32 Index)
		{
			const FDreamCityGrammarIR* Grammar = City.Grammars.Find(Lots[Index].Grammar);
			if (Grammar)
			{
				const FDreamCityKit* Kit = City.Kits.Find(Grammar->Kit);
				Out.Buildings[Index] = Grammar::Expand(Lots[Index], *Grammar, Kit ? *Kit : NoKit);
			}
		});
		for (int32 Index = 0; Index < Lots.Num(); ++Index)
		{
			const FDreamCityGrammarIR* Grammar = City.Grammars.Find(Lots[Index].Grammar);
			for (FDreamCityDiagnostic Diagnostic : Out.Buildings[Index].Diagnostics)
			{
				Diagnostic.Ids.AddUnique(Lots[Index].Id);
				Diagnostic.File = Grammar ? Grammar->SourceFile : FString();
				Out.Diagnostics.Add(MoveTemp(Diagnostic));
			}
		}
		return Out;
	}
}
