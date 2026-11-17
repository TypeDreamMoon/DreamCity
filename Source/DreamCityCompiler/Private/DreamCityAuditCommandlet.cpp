// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityAuditCommandlet.h"

#include "DreamCityAudit.h"
#include "DreamCityData.h"
#include "DreamCityLog.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"

UDreamCityAuditCommandlet::UDreamCityAuditCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UDreamCityAuditCommandlet::Main(const FString& Params)
{
	FString Asset;
	if (!FParse::Value(*Params, TEXT("Asset="), Asset))
	{
		UE_LOG(LogDreamCity, Error, TEXT("Usage: -run=DreamCityAudit -Asset=/Game/.../City [-Out=<folder>] [-Cell=12800] [-Voxel=25] [-NoHidden] [-Top=15]"));
		return 1;
	}
	const FString Object = Asset.Contains(TEXT(".")) ? Asset : Asset + TEXT(".") + FPackageName::GetShortName(Asset);
	const UDreamCityData* Data = LoadObject<UDreamCityData>(nullptr, *Object);
	if (!Data)
	{
		UE_LOG(LogDreamCity, Error, TEXT("No city at %s"), *Asset);
		return 1;
	}
	FDreamCityAuditOptions Options;
	FParse::Value(*Params, TEXT("Cell="), Options.CellSize);
	FParse::Value(*Params, TEXT("Voxel="), Options.Voxel);
	Options.bHidden = !FParse::Param(*Params, TEXT("NoHidden"));
	int32 Top = 15;
	FParse::Value(*Params, TEXT("Top="), Top);
	FString Out = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("DreamCityAudit"));
	FParse::Value(*Params, TEXT("Out="), Out);

	const FDreamCityAudit Audit = DreamCity::Project::AuditCity(*Data, Options);
	const FString Name = FPackageName::GetShortName(Asset);
	const FString Json = FPaths::Combine(Out, Name + TEXT(".json"));
	const FString Text = FPaths::Combine(Out, Name + TEXT(".md"));
	const FString Summary = Audit.Summary(Top);
	const bool bWritten = FFileHelper::SaveStringToFile(Audit.ToJson(), *Json, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)
		&& FFileHelper::SaveStringToFile(TEXT("```text\n") + Summary + TEXT("```\n"), *Text, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	TArray<FString> Lines;
	Summary.ParseIntoArrayLines(Lines, false);
	for (const FString& Line : Lines)
	{
		UE_LOG(LogDreamCity, Display, TEXT("%s"), *Line);
	}
	UE_LOG(LogDreamCity, Display, TEXT("%s %s and %s"), bWritten ? TEXT("Wrote") : TEXT("Could not write"), *Json, *Text);
	return bWritten ? 0 : 1;
}
