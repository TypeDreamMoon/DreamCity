// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityNamesCommandlet.h"

#include "DreamCityLog.h"
#include "DreamCityNamedStreets.h"
#include "DreamCityProject.h"
#include "DreamCityStreetNames.h"
#include "Misc/FileHelper.h"

UDreamCityNamesCommandlet::UDreamCityNamesCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UDreamCityNamesCommandlet::Main(const FString& Params)
{
	FString CityArg;
	if (!FParse::Value(*Params, TEXT("City="), CityArg) || CityArg.IsEmpty())
	{
		UE_LOG(LogDreamCity, Error, TEXT("-run=DreamCityNames names a city: -City=@game/cities/Harbour"));
		return 1;
	}
	const bool bFreeze = FParse::Param(*Params, TEXT("Freeze"));
	const FString File = DreamCity::Project::ResolveCity(CityArg);
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(File);
	if (City.HasErrors())
	{
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				UE_LOG(LogDreamCity, Error, TEXT("%s"), *Diagnostic.ToString());
			}
		}
		return 1;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	int32 Named = 0;
	for (const FDreamCityNamedStreet& Street : Built.Layout.NamedStreets)
	{
		const TCHAR* const Sources[] = { TEXT("none"), TEXT("written"), TEXT("pinned"), TEXT("auto") };
		UE_LOG(LogDreamCity, Display, TEXT("%s %-10s %-7s %s"), *Street.Id.ToString(), *Street.Class.ToString(), Sources[static_cast<int32>(Street.NameSource)], *Street.Name);
		Named += Street.Name.IsEmpty() ? 0 : 1;
	}
	UE_LOG(LogDreamCity, Display, TEXT("%s: %d streets, %d named"), *File, Built.Layout.NamedStreets.Num(), Named);
	if (!bFreeze)
	{
		return 0;
	}
	FString Source;
	if (!FFileHelper::LoadFileToString(Source, *City.File))
	{
		UE_LOG(LogDreamCity, Error, TEXT("could not read %s"), *City.File);
		return 1;
	}
	int32 Written = 0;
	const FDreamCityDctEdit Edit = DreamCity::StreetNames::Freeze(Source, City, Built.Layout, Written);
	if (!Edit.Succeeded())
	{
		UE_LOG(LogDreamCity, Error, TEXT("could not freeze the names of %s: %s"), *City.File, *Edit.Error);
		return 1;
	}
	if (Written > 0 && !FFileHelper::SaveStringToFile(Edit.Text, *City.File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		UE_LOG(LogDreamCity, Error, TEXT("could not write %s"), *City.File);
		return 1;
	}
	UE_LOG(LogDreamCity, Display, TEXT("froze the stems of %d streets into %s"), Written, *City.File);
	return 0;
}
