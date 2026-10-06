// Copyright DreamMoon. All Rights Reserved.

#include "Grammar/DreamCityGrammarTestUtils.h"

#include "DreamCityDcgCompiler.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace DreamCityTests::Grammar
{
	FString GrammarDirectory()
	{
		const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("DreamCity"));
		return Plugin.IsValid() ? FPaths::Combine(Plugin->GetBaseDir(), TEXT("Tests"), TEXT("Grammar")) : FString();
	}

	bool LoadSource(FAutomationTestBase& Test, const FString& FileName, FString& OutSource)
	{
		const FString Path = FPaths::Combine(GrammarDirectory(), FileName);
		if (!FFileHelper::LoadFileToString(OutSource, *Path))
		{
			Test.AddError(FString::Printf(TEXT("Could not read %s"), *Path));
			return false;
		}
		return true;
	}

	bool CompileGrammar(FAutomationTestBase& Test, const FString& Source, const FName Grammar, FDreamCityGrammarIR& OutGrammar, const FDreamCityKit* Kit)
	{
		const FDreamCityDcgResult Result = DreamCity::Dcg::Compile(Source, Grammar.ToString(), Kit);
		if (Result.HasErrors())
		{
			Test.AddError(FString::Printf(TEXT("%s does not compile:\n%s"), *Grammar.ToString(), *DescribeDiagnostics(Result.Diagnostics)));
			return false;
		}
		const FDreamCityGrammarIR* Found = Result.Find(Grammar);
		if (!Found)
		{
			Test.AddError(FString::Printf(TEXT("The source has no grammar %s"), *Grammar.ToString()));
			return false;
		}
		OutGrammar = *Found;
		return true;
	}

	FDreamCityKit KyotoKit()
	{
		FDreamCityKit Kit;
		Kit.Name = TEXT("Kyoto_A");
		// Posts are modelled with their origin at the foot of their centre line.
		Kit.AddSlot(TEXT("Post"), FVector(12, 280, 12), FVector(6, 0, 6));
		Kit.AddSlot(TEXT("NorenDoor"), FVector(182, 220, 6));
		Kit.AddSlot(TEXT("ShojiPanel"), FVector(91, 220, 4));
		Kit.AddSlot(TEXT("KoshiWindow"), FVector(91, 280, 8));
		Kit.AddSlot(TEXT("RoofTile"), FVector(91, 91, 6));
		return Kit;
	}

	FDreamCityKit NyKit()
	{
		FDreamCityKit Kit;
		Kit.Name = TEXT("CitySample_CHA");
		Kit.AddSlot(TEXT("L00_CornerEx"), FVector(60, 480, 40));
		Kit.AddSlot(TEXT("L00_Foundation_02"), FVector(300, 480, 30));
		Kit.AddSlot(TEXT("L01_CornerEx"), FVector(60, 420, 40));
		Kit.AddSlot(TEXT("L01_WindowSmall_01"), FVector(150, 420, 30));
		Kit.AddSlot(TEXT("L01_Window_01"), FVector(300, 420, 30));
		for (int32 Level = 2; Level <= 9; ++Level)
		{
			Kit.AddSlot(*FString::Printf(TEXT("L%02d_CornerEx"), Level), FVector(60, 360, 40));
			Kit.AddSlot(*FString::Printf(TEXT("L%02d_Window_01"), Level), FVector(300, 360, 30));
		}
		Kit.AddSlot(TEXT("L02_Pilaster"), FVector(40, 360, 35));
		Kit.AddSlot(TEXT("L03_Window_02"), FVector(450, 360, 30));
		Kit.AddSlot(TEXT("L05_Window_02"), FVector(200, 360, 30));
		Kit.AddSlot(TEXT("L10_Cornice"), FVector(250, 300, 60));
		Kit.AddSlot(TEXT("L20_Parapet"), FVector(200, 120, 25));
		Kit.AddSlot(TEXT("RoofDeck"), FVector(400, 400, 10));
		return Kit;
	}

	bool HasDiagnostic(const TArray<FDreamCityDiagnostic>& Diagnostics, const TCHAR* Code, const int32 Line, const int32 Column)
	{
		for (const FDreamCityDiagnostic& Diagnostic : Diagnostics)
		{
			if (Diagnostic.Code == Code && (Line == 0 || Diagnostic.Line == Line) && (Column == 0 || Diagnostic.Column == Column))
			{
				return true;
			}
		}
		return false;
	}

	FString DescribeDiagnostics(const TArray<FDreamCityDiagnostic>& Diagnostics)
	{
		TArray<FString> Lines;
		for (const FDreamCityDiagnostic& Diagnostic : Diagnostics)
		{
			Lines.Add(Diagnostic.ToString());
		}
		return Lines.IsEmpty() ? FString(TEXT("(no diagnostics)")) : FString::Join(Lines, TEXT("\n"));
	}
}
