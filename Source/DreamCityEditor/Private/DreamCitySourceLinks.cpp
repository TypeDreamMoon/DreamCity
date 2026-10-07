// Copyright DreamMoon. All Rights Reserved.

#include "DreamCitySourceLinks.h"

#include "DreamCityLog.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformProcess.h"
#include "Misc/Paths.h"

namespace DreamCityEditor
{
	FString FindVSCode()
	{
#if PLATFORM_WINDOWS
		const TCHAR* const Command = TEXT("code.cmd");
		TArray<FString> Candidates;
		const FString LocalAppData = FPlatformMisc::GetEnvironmentVariable(TEXT("LOCALAPPDATA"));
		const FString ProgramFiles = FPlatformMisc::GetEnvironmentVariable(TEXT("ProgramFiles"));
		if (!LocalAppData.IsEmpty())
		{
			Candidates.Add(FPaths::Combine(LocalAppData, TEXT("Programs/Microsoft VS Code/bin"), Command));
		}
		if (!ProgramFiles.IsEmpty())
		{
			Candidates.Add(FPaths::Combine(ProgramFiles, TEXT("Microsoft VS Code/bin"), Command));
		}
		const TCHAR Separator = TEXT(';');
#else
		const TCHAR* const Command = TEXT("code");
		TArray<FString> Candidates = { TEXT("/usr/local/bin/code"), TEXT("/usr/bin/code"), TEXT("/Applications/Visual Studio Code.app/Contents/Resources/app/bin/code") };
		const TCHAR Separator = TEXT(':');
#endif
		// The PATH first: whichever VS Code the person put there is the one they use.
		TArray<FString> Directories;
		FPlatformMisc::GetEnvironmentVariable(TEXT("PATH")).ParseIntoArray(Directories, &Separator, true);
		for (int32 Index = Directories.Num() - 1; Index >= 0; --Index)
		{
			Candidates.Insert(FPaths::Combine(Directories[Index].TrimQuotes(), Command), 0);
		}
		for (const FString& Candidate : Candidates)
		{
			if (FPaths::FileExists(Candidate))
			{
				return FPaths::ConvertRelativePathToFull(Candidate);
			}
		}
		return FString();
	}

	bool OpenSource(const FString& File, const int32 Line, const int32 Column)
	{
		const FString Full = FPaths::ConvertRelativePathToFull(File);
		if (!FPaths::FileExists(Full))
		{
			UE_LOG(LogDreamCity, Warning, TEXT("%s is not there to open"), *Full);
			return false;
		}
		FString Native = Full;
		FPaths::MakePlatformFilename(Native);
		const FString Code = FindVSCode();
		if (!Code.IsEmpty())
		{
			const FString Target = Line > 0
				? FString::Printf(TEXT("\"%s:%d:%d\""), *Native, Line, FMath::Max(Column, 1))
				: FString::Printf(TEXT("\"%s\""), *Native);
#if PLATFORM_WINDOWS
			// code.cmd is a batch file: it runs through the command interpreter, without a window of its own.
			const FString Executable = TEXT("cmd.exe");
			const FString Arguments = FString::Printf(TEXT("/c \"\"%s\" --goto %s\""), *Code, *Target);
#else
			const FString Executable = Code;
			const FString Arguments = FString::Printf(TEXT("--goto %s"), *Target);
#endif
			FProcHandle Process = FPlatformProcess::CreateProc(*Executable, *Arguments, true, true, true, nullptr, 0, nullptr, nullptr);
			if (Process.IsValid())
			{
				FPlatformProcess::CloseProc(Process);
				return true;
			}
			UE_LOG(LogDreamCity, Warning, TEXT("Could not run %s; opening %s with what the system opens it with"), *Code, *Native);
		}
		FPlatformProcess::LaunchFileInDefaultExternalApplication(*Native, nullptr, ELaunchVerb::Edit, false);
		return true;
	}
}
