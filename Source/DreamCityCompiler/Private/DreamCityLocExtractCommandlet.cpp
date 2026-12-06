// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityLocExtractCommandlet.h"

#include "DreamCityDcgCompiler.h"
#include "DreamCityLoc.h"
#include "DreamCityLog.h"
#include "HAL/FileManager.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

UDreamCityLocExtractCommandlet::UDreamCityLocExtractCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UDreamCityLocExtractCommandlet::Main(const FString& Params)
{
	TArray<FString> Roots = { FPaths::Combine(FPaths::ProjectDir(), TEXT("DCity")) };
	if (const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("DreamCity")))
	{
		Roots.Add(FPaths::Combine(Plugin->GetBaseDir(), TEXT("Library")));
	}
	int32 Files = 0;
	int32 Written = 0;
	int32 Failed = 0;
	for (const FString& Root : Roots)
	{
		TArray<FString> Found;
		IFileManager::Get().FindFilesRecursive(Found, *Root, TEXT("*.dcg"), /*Files=*/true, /*Directories=*/false);
		Found.Sort();
		for (const FString& File : Found)
		{
			FString Text;
			if (!FFileHelper::LoadFileToString(Text, *File))
			{
				continue;
			}
			const FDreamCityDcgResult Compiled = DreamCity::Dcg::Compile(Text, File);
			TArray<const FDreamCityGrammarIR*> Tables;
			for (const FDreamCityGrammarIR& Each : Compiled.Grammars)
			{
				if (Each.bBrands || Each.bAdverts || Each.bNames)
				{
					Tables.Add(&Each);
				}
			}
			if (Tables.IsEmpty())
			{
				continue;
			}
			++Files;
			bool bWritten = false;
			if (!DreamCity::Loc::WriteList(File, Tables, &bWritten))
			{
				++Failed;
				continue;
			}
			Written += bWritten ? 1 : 0;
		}
	}
	UE_LOG(LogDreamCity, Display, TEXT("Extraction lists: %d file(s) of brands, adverts or names, %d written anew, %d not written"), Files, Written, Failed);
	return Failed > 0 ? 1 : 0;
}
