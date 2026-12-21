// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "DreamCityExportLayoutCommandlet.generated.h"

class UDreamCityData;

namespace DreamCity::Project
{
	/** Layout schema 1, in world centimetres. Lots are legal parcels before setbacks. No source files or map needed. */
	DREAMCITYCOMPILER_API bool ExportLayoutJson(const UDreamCityData& City, FString& OutJson);
}

/** -run=DreamCityExportLayout -Asset=/Game/.../City -Out=<new file.json> */
UCLASS()
class UDreamCityExportLayoutCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UDreamCityExportLayoutCommandlet();
	virtual int32 Main(const FString& Params) override;
};
