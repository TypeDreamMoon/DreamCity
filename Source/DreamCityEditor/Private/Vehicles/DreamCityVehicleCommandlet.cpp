// Copyright DreamMoon. All Rights Reserved.

#include "Vehicles/DreamCityVehicleCommandlet.h"

#include "DreamCityLog.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Texture.h"
#include "Misc/PackageName.h"
#include "Vehicles/DreamCityVehicleImport.h"

UDreamCityVehicleCommandlet::UDreamCityVehicleCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UDreamCityVehicleCommandlet::Main(const FString& Params)
{
	using namespace DreamCity::Vehicles;
	FString Fbx;
	FString MeshPath;
	FString Folder;
	FParse::Value(*Params, TEXT("Fbx="), Fbx);
	FParse::Value(*Params, TEXT("Mesh="), MeshPath);
	FParse::Value(*Params, TEXT("Folder="), Folder);
	const bool bCheck = FParse::Param(*Params, TEXT("Check"));
	FOptions Options;
	FParse::Value(*Params, TEXT("Mass="), Options.Mass);
	FParse::Value(*Params, TEXT("FarTriangles="), Options.FarTriangles);
	Options.bNanite = FParse::Param(*Params, TEXT("Nanite"));
	FString Drive;
	if (FParse::Value(*Params, TEXT("Drive="), Drive))
	{
		Options.Drive = Drive == TEXT("Front") ? EDrive::Front : Drive == TEXT("All") ? EDrive::All : EDrive::Rear;
	}
	FString Role;
	if (FParse::Value(*Params, TEXT("Role="), Role))
	{
		Options.Role = Role == TEXT("Bus") ? EDreamCityVehicleRole::Bus : Role == TEXT("Tram") ? EDreamCityVehicleRole::Tram : EDreamCityVehicleRole::Car;
	}
	FString Class;
	if (FParse::Value(*Params, TEXT("Class="), Class))
	{
		EVehicleClass Kind = EVehicleClass::Car;
		if (!ClassOf(Class, Kind))
		{
			UE_LOG(LogDreamCity, Error, TEXT("DreamCityVehicle: -Class=%s is none of Compact, Car, Van, Truck and Bus"), *Class);
			return 1;
		}
		Options.Class = Kind;
	}
	FString Livery;
	if (FParse::Value(*Params, TEXT("Livery="), Livery))
	{
		const FString Object = Livery.Contains(TEXT(".")) ? Livery : Livery + TEXT(".") + FPackageName::GetShortName(Livery);
		Options.LiveryTexture = LoadObject<UTexture>(nullptr, *Object);
		if (!Options.LiveryTexture)
		{
			UE_LOG(LogDreamCity, Error, TEXT("DreamCityVehicle: -Livery=%s is no texture"), *Livery);
			return 1;
		}
		Options.bLivery = true;
	}
	Options.bLivery |= FParse::Param(*Params, TEXT("Livery"));
	FString Extra;
	if (FParse::Value(*Params, TEXT("ExtraColour="), Extra, false) && !ColourOf(Extra, Options.ExtraColour))
	{
		UE_LOG(LogDreamCity, Error, TEXT("DreamCityVehicle: -ExtraColour=%s is not R,G,B, each 0 to 255"), *Extra);
		return 1;
	}
	if (Fbx.IsEmpty() == MeshPath.IsEmpty() || (!Fbx.IsEmpty() && Folder.IsEmpty() && !bCheck))
	{
		UE_LOG(LogDreamCity, Error, TEXT("DreamCityVehicle: -Fbx=<file> -Folder=/Game/<folder>, or -Mesh=<skeletal mesh>"));
		return 1;
	}

	TArray<FDreamCityDiagnostic> Diagnostics;
	TArray<UObject*> Imported;
	USkeletalMesh* Mesh = nullptr;
	if (!Fbx.IsEmpty())
	{
		// Checked alone, it comes in where nothing is saved.
		Mesh = Import(FPaths::ConvertRelativePathToFull(Fbx), bCheck ? FString(TEXT("/Temp/DreamCityVehicleCheck")) : Folder, Imported, Diagnostics);
	}
	else
	{
		const FString Object = MeshPath.Contains(TEXT(".")) ? MeshPath : MeshPath + TEXT(".") + FPackageName::GetShortName(MeshPath);
		Mesh = LoadObject<USkeletalMesh>(nullptr, *Object);
		if (!Mesh)
		{
			UE_LOG(LogDreamCity, Error, TEXT("DreamCityVehicle: no skeletal mesh %s"), *Object);
			return 1;
		}
	}

	bool bMade = Mesh != nullptr;
	FMade Made;
	if (Mesh && bCheck)
	{
		FShape Shape;
		bMade = Read(*Mesh, Shape, Diagnostics, Options.Class);
	}
	else if (Mesh)
	{
		bMade = Make(*Mesh, Options, Made, Diagnostics);
	}
	for (const FDreamCityDiagnostic& Diagnostic : Diagnostics)
	{
		if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
		{
			UE_LOG(LogDreamCity, Error, TEXT("%s"), *Diagnostic.ToString());
		}
		else if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Warning)
		{
			UE_LOG(LogDreamCity, Warning, TEXT("%s"), *Diagnostic.ToString());
		}
		else
		{
			UE_LOG(LogDreamCity, Display, TEXT("%s"), *Diagnostic.ToString());
		}
	}
	for (const FString& Line : Made.Lines)
	{
		UE_LOG(LogDreamCity, Display, TEXT("%s"), *Line);
	}
	if (bMade && !bCheck && Options.bSave)
	{
		TArray<UObject*> All = Imported;
		for (UObject* Asset : Made.Assets)
		{
			All.AddUnique(Asset);
		}
		bMade &= Save(All);
	}
	UE_LOG(LogDreamCity, Display, TEXT("DreamCityVehicle: %s"), bMade ? (bCheck ? TEXT("made as the standard says") : TEXT("made")) : TEXT("failed"));
	return bMade ? 0 : 1;
}
