// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityLandscapeCommandlet.h"

#include "DreamCityActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/App.h"
#include "Misc/PackageName.h"
#include "RenderingThread.h"
#if WITH_EDITOR
#include "EditorWorldUtils.h"
#include "FileHelpers.h"
#include "Landscape.h"
#include "LandscapeDataAccess.h"
#include "LandscapeEdit.h"
#include "LandscapeInfo.h"
#include "LandscapeProxy.h"
#endif

UDreamCityLandscapeCommandlet::UDreamCityLandscapeCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

#if WITH_EDITOR
namespace DreamCityLandscapeCommandlet
{
	/** Has the landscape's edit layers put together, as the editor does on the GPU, and waits at most two minutes for it:
	 *  whether they were. */
	bool PutTogether(ALandscape& Landscape)
	{
		Landscape.ForceLayersFullUpdate();
		const double Until = FPlatformTime::Seconds() + 120.0;
		while (!Landscape.IsUpToDate())
		{
			if (FPlatformTime::Seconds() > Until)
			{
				return false;
			}
			FlushRenderingCommands();
			Landscape.ForceUpdateLayersContent();
			FPlatformProcess::Sleep(0.02f);
		}
		return true;
	}

	/** The landscape's height, m over Middle, every 15 m along Along through Middle + Off, as its collision has it. */
	FString Heights(const ALandscape& Landscape, const FVector& Middle, const FVector& Along, const FVector& Off)
	{
		FString Line;
		for (int32 Metres = -210; Metres <= 210; Metres += 15)
		{
			const TOptional<float> Height = Landscape.GetHeightAtLocation(Middle + Off + Along * (Metres * 100.0), EHeightfieldSource::Editor);
			Line += Height.IsSet() ? FString::Printf(TEXT(" %.1f"), (Height.GetValue() - Middle.Z) / 100.0) : FString(TEXT(" -"));
		}
		return Line;
	}
}
#endif

int32 UDreamCityLandscapeCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
	using namespace DreamCityLandscapeCommandlet;
	FString MapPath;
	FParse::Value(*Params, TEXT("Map="), MapPath);
	if (MapPath.IsEmpty() || !FPackageName::DoesPackageExist(MapPath))
	{
		UE_LOG(LogTemp, Error, TEXT("DreamCityLandscape needs -Map= naming a map that is there"));
		return 1;
	}
	if (!FApp::CanEverRender())
	{
		UE_LOG(LogTemp, Error, TEXT("DreamCityLandscape puts a landscape's layers together by rendering them: run it with -AllowCommandletRendering"));
		return 1;
	}
	double Hills = 0.0;
	bool bHills = FParse::Value(*Params, TEXT("Hills="), Hills);
	if (!bHills && FParse::Param(*Params, TEXT("Hills")))
	{
		bHills = true;
		Hills = 8.0;
	}
	const bool bWrite = FParse::Param(*Params, TEXT("Write"));

	UWorld::InitializationValues Values;
	Values.RequiresHitProxies(false);
	Values.ShouldSimulatePhysics(false);
	Values.CreateNavigation(false);
	Values.CreateAISystem(false);
	Values.AllowAudioPlayback(false);
	FScopedEditorWorld Scoped(MapPath, Values);
	UWorld* World = Scoped.GetWorld();
	if (!World)
	{
		UE_LOG(LogTemp, Error, TEXT("Could not load %s"), *MapPath);
		return 1;
	}
	ADreamCityActor* City = nullptr;
	for (TActorIterator<ADreamCityActor> It(World); It && !City; ++It)
	{
		City = *It;
	}
	if (!City)
	{
		UE_LOG(LogTemp, Error, TEXT("%s has no city actor"), *MapPath);
		return 1;
	}
	const FVector Middle = City->GetActorLocation();

	ALandscape* Landscape = Cast<ALandscape>(City->Landscape.Get());
	if (bHills && !Landscape)
	{
		// 8 by 8 components of 63 quads, a quad a metre: 32768 is the actor's height, 128 a metre on a scale of 100.
		constexpr int32 Quads = 504;
		constexpr int32 ComponentQuads = 63;
		Landscape = World->SpawnActor<ALandscape>(Middle - FVector(Quads * 50.0, Quads * 50.0, 0.0), FRotator::ZeroRotator);
		if (!Landscape)
		{
			UE_LOG(LogTemp, Error, TEXT("Could not lay a landscape in %s"), *MapPath);
			return 1;
		}
		Landscape->SetActorRelativeScale3D(FVector(100.0));
		Landscape->SetActorLabel(TEXT("DreamCityHills"));
		Landscape->SetIsSpatiallyLoaded(false);
		TArray<uint16> Heights;
		Heights.SetNumUninitialized((Quads + 1) * (Quads + 1));
		for (int32 Row = 0; Row <= Quads; ++Row)
		{
			for (int32 Column = 0; Column <= Quads; ++Column)
			{
				const double X = Column - Quads / 2;
				const double Y = Row - Quads / 2;
				const double Up = Hills * (0.55 * FMath::Sin(UE_TWO_PI * X / 180.0 + 0.7) * FMath::Cos(UE_TWO_PI * Y / 230.0) + 0.45 * FMath::Sin(UE_TWO_PI * (X + 0.6 * Y) / 310.0 + 1.3));
				Heights[Row * (Quads + 1) + Column] = static_cast<uint16>(FMath::Clamp(FMath::RoundToInt32(LandscapeDataAccess::MidValue + Up * 128.0), 0, 65535));
			}
		}
		TMap<FGuid, TArray<uint16>> HeightsOfLayers;
		HeightsOfLayers.Add(FGuid(), MoveTemp(Heights));
		TMap<FGuid, TArray<FLandscapeImportLayerInfo>> PaintLayers;
		PaintLayers.Add(FGuid(), {});
		Landscape->Import(FGuid::NewGuid(), 0, 0, Quads, Quads, 1, ComponentQuads, HeightsOfLayers, TEXT(""), PaintLayers, ELandscapeImportAlphamapType::Additive, TArrayView<const FLandscapeLayer>());
		City->Modify();
		City->Landscape = Landscape;
		City->MarkPackageDirty();
		UE_LOG(LogTemp, Display, TEXT("Hills laid under %s: %.0f m square, up to %.1f m over and under it"), *City->GetActorLabel(), Quads * 1.0, Hills);
	}
	if (!Landscape)
	{
		UE_LOG(LogTemp, Error, TEXT("%s has no landscape to write into: -Hills lays one"), *City->GetActorLabel());
		return 1;
	}

	if (bWrite)
	{
		if (!ADreamCityActor::LandscapeHandler)
		{
			UE_LOG(LogTemp, Error, TEXT("Nothing writes a city into a landscape: DreamCity's editor module is not loaded"));
			return 1;
		}
		City->WriteToLandscape();
		if (Landscape->GetLayerIndex(City->LandscapeWrite.EditLayer) == INDEX_NONE)
		{
			UE_LOG(LogTemp, Error, TEXT("The write left %s no edit layer %s: the Dream City message log says why"), *Landscape->GetActorLabel(), *City->LandscapeWrite.EditLayer.ToString());
			return 1;
		}
		UE_LOG(LogTemp, Display, TEXT("%s written into %s, in its layer %s"), *City->GetActorLabel(), *Landscape->GetActorLabel(), *City->LandscapeWrite.EditLayer.ToString());
	}

	const double Started = FPlatformTime::Seconds();
	if (!PutTogether(*Landscape))
	{
		UE_LOG(LogTemp, Error, TEXT("%s's layers were not put together within two minutes"), *Landscape->GetActorLabel());
		return 1;
	}
	UE_LOG(LogTemp, Display, TEXT("%s's %d layers put together in %.1f s"), *Landscape->GetActorLabel(), Landscape->GetEditLayers().Num(), FPlatformTime::Seconds() - Started);
	UE_LOG(LogTemp, Display, TEXT("Heights along Y, m, every 15 m from -210:%s"), *Heights(*Landscape, Middle, FVector::YAxisVector, FVector::ZeroVector));
	UE_LOG(LogTemp, Display, TEXT("Heights along X 30 m off, m, every 15 m from -210:%s"), *Heights(*Landscape, Middle, FVector::XAxisVector, FVector(0.0, 3000.0, 0.0)));

	TArray<UPackage*> Dirty;
	FEditorFileUtils::GetDirtyWorldPackages(Dirty);
	const bool bSaved = UEditorLoadingAndSavingUtils::SavePackages(Dirty, true);
	UE_LOG(LogTemp, Display, TEXT("%s %d packages"), bSaved ? TEXT("Saved") : TEXT("Could not save all of"), Dirty.Num());
	return bSaved ? 0 : 1;
#else
	return 1;
#endif
}
