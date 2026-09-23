// Copyright DreamMoon. All Rights Reserved.

#include "Baseline/DreamCityBaselineGolden.h"

#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace DreamCityTests
{
	bool CheckAgainstGolden(FAutomationTestBase& Test, const FString& Name, const FBaselineResult& Result, const double Tolerance)
	{
		const FString Directory = BaselineDirectory();
		if (Directory.IsEmpty())
		{
			Test.AddError(TEXT("The DreamCity plugin directory is unknown, so there is nowhere to look for goldens."));
			return false;
		}
		const FString GoldenPath = FPaths::Combine(Directory, Name + TEXT(".json"));
		const FString ActualPath = GoldenPath + TEXT(".actual");

		const auto WriteActual = [&Result, &ActualPath]()
		{
			IFileManager::Get().MakeDirectory(*FPaths::GetPath(ActualPath), /*Tree=*/true);
			FFileHelper::SaveStringToFile(ToJson(Result), *ActualPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		};

		FString GoldenText;
		if (!FFileHelper::LoadFileToString(GoldenText, *GoldenPath))
		{
			WriteActual();
			Test.AddError(FString::Printf(TEXT("No golden at %s. Wrote %s: review it and rename it over the golden."), *GoldenPath, *ActualPath));
			return false;
		}

		FBaselineResult Golden;
		FString Error;
		if (!FromJson(GoldenText, Golden, Error))
		{
			Test.AddError(FString::Printf(TEXT("%s is not a baseline golden: %s"), *GoldenPath, *Error));
			return false;
		}

		FString Difference;
		if (!AreWithinTolerance(Golden, Result, Tolerance, Difference))
		{
			WriteActual();
			Test.AddError(FString::Printf(TEXT("%s differs from its golden: %s. Wrote %s."), *Name, *Difference, *ActualPath));
			return false;
		}

		IFileManager::Get().Delete(*ActualPath, /*RequireExists=*/false, /*EvenReadOnly=*/false, /*Quiet=*/true);
		return true;
	}
}
