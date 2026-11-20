// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "DreamCityImportMeshesCommandlet.generated.h"

/**
 * Imports a folder of FBX files as static meshes, for a kit modelled outside the engine:
 *
 *   UnrealEditor-Cmd <project> -run=DreamCityImportMeshes -Source=<folder> -Dest=/Game/DreamCity/Kits/AD [-Only=SM_A,SM_B] [-Fresh]
 *
 * Each <Name>.fbx becomes <Dest>/<Name>, replacing what is there: one mesh, its geometry's own normals, no collision, no
 * lightmap UVs, no materials or textures made -- its material slots take the names and order the file gives its
 * materials, and a kit dresses them. Imported again over itself, a mesh keeps the slot names it had where the file's
 * slots line up with them by place; -Fresh deletes what is there first, so a renamed slot takes its new name. Every mesh imported is then written to the log as one line: its bounds in centimetres, its triangles
 * and its slots' names in order. -Only imports those names alone. Fails when a file does not import.
 */
UCLASS()
class UDreamCityImportMeshesCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UDreamCityImportMeshesCommandlet();

	virtual int32 Main(const FString& Params) override;
};
