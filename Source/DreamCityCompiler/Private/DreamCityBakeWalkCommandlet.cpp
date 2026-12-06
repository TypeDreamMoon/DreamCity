// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityBakeWalkCommandlet.h"

#include "Animation/AnimSequence.h"
#include "DreamCityLog.h"
#include "DreamCityWalkBake.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

UDreamCityBakeWalkCommandlet::UDreamCityBakeWalkCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UDreamCityBakeWalkCommandlet::Main(const FString& Params)
{
	FString BodyPath;
	FString WalkPath;
	FString IdlePath;
	FString Out;
	if (!FParse::Value(*Params, TEXT("Body="), BodyPath) || !FParse::Value(*Params, TEXT("Walk="), WalkPath) || !FParse::Value(*Params, TEXT("Out="), Out))
	{
		UE_LOG(LogDreamCity, Error, TEXT("Usage: -run=DreamCityBakeWalk -Body=<skeletal mesh> -Walk=<animation> [-Idle=<animation>] [-Sit=<animation>] [-Lean=<animation>] [-Lie=<animation>] [-Cower=<animation>] [-Phone=<animation>] [-Run=<animation>] -Out=/Game/... [-Name=] [-Frames=] [-RunFrames=] [-LOD=] [-Speed=] [-RunSpeed=] [-Facing=]"));
		return 1;
	}
	FParse::Value(*Params, TEXT("Idle="), IdlePath);
	USkeletalMesh* Body = LoadObject<USkeletalMesh>(nullptr, *BodyPath);
	UAnimSequence* Walk = LoadObject<UAnimSequence>(nullptr, *WalkPath);
	UAnimSequence* Idle = IdlePath.IsEmpty() ? nullptr : LoadObject<UAnimSequence>(nullptr, *IdlePath);
	if (!Body || !Walk || (!IdlePath.IsEmpty() && !Idle))
	{
		UE_LOG(LogDreamCity, Error, TEXT("No %s"), !Body ? *BodyPath : !Walk ? *WalkPath : *IdlePath);
		return 1;
	}
	FString Name = Body->GetName().Replace(TEXT("SKM_"), TEXT("")).Replace(TEXT("SK_"), TEXT("")) + TEXT("_Walk");
	FParse::Value(*Params, TEXT("Name="), Name);
	FDreamCityWalkBakeSettings Settings;
	FParse::Value(*Params, TEXT("Frames="), Settings.Frames);
	FParse::Value(*Params, TEXT("LOD="), Settings.LOD);
	FParse::Value(*Params, TEXT("Speed="), Settings.Speed);
	FParse::Value(*Params, TEXT("Facing="), Settings.Facing);
	FParse::Value(*Params, TEXT("RunFrames="), Settings.RunFrames);
	FParse::Value(*Params, TEXT("RunSpeed="), Settings.RunSpeed);
	FString RunPath;
	Settings.Run = FParse::Value(*Params, TEXT("Run="), RunPath) ? LoadObject<UAnimSequence>(nullptr, *RunPath) : nullptr;
	if (!RunPath.IsEmpty() && !Settings.Run)
	{
		UE_LOG(LogDreamCity, Error, TEXT("No %s"), *RunPath);
		return 1;
	}
	// Sitting, leaning and lying, a frame each; the fourth, running's, standing; cowering and a phone up -- as far as the last given.
	for (const TCHAR* Way : { TEXT("Sit="), TEXT("Lean="), TEXT("Lie="), TEXT("-Standing-"), TEXT("Cower="), TEXT("Phone=") })
	{
		FString PosePath;
		UAnimSequence* Pose = FParse::Value(*Params, Way, PosePath) ? LoadObject<UAnimSequence>(nullptr, *PosePath) : nullptr;
		if (!PosePath.IsEmpty() && !Pose)
		{
			UE_LOG(LogDreamCity, Error, TEXT("No %s"), *PosePath);
			return 1;
		}
		Settings.Poses.Add(Pose);
	}

	FDreamCityBakedWalk Baked;
	FString Error;
	if (!DreamCity::Crowd::BakeWalk(*Body, *Walk, Idle, Settings, Out, Name, Baked, Error))
	{
		UE_LOG(LogDreamCity, Error, TEXT("%s"), *Error);
		return 1;
	}
	int32 Failed = 0;
	for (UObject* Asset : { static_cast<UObject*>(Baked.Offsets), static_cast<UObject*>(Baked.Material), static_cast<UObject*>(Baked.Mesh) })
	{
		UPackage* Package = Asset->GetOutermost();
		Package->MarkPackageDirty();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		const FString Filename = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
		const bool bSaved = UPackage::SavePackage(Package, Asset, *Filename, Args);
		UE_LOG(LogDreamCity, Display, TEXT("%s %s"), bSaved ? TEXT("Saved") : TEXT("Could not save"), *Filename);
		Failed += bSaved ? 0 : 1;
	}
	UE_LOG(LogDreamCity, Display, TEXT("%s: %d vertices, %d frames, %d poses and %d of running, %d by %d, a stride of %.0f cm, running %.0f"), *Name, Baked.Vertices,
		Baked.Frames, Baked.Poses, Baked.RunFrames, Baked.Width, Baked.Rows * (Baked.Frames + 1 + Baked.Poses + Baked.RunFrames), Baked.Stride, Baked.RunStride);
	return Failed;
}
