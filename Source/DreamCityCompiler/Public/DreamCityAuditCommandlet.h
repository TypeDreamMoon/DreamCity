// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "DreamCityAuditCommandlet.generated.h"

/**
 * Audits a baked city (DreamCity::Project::AuditCity): what it holds and what of it no one can see.
 *
 *   -run=DreamCityAudit -Asset=/Game/.../City [-Out=<folder>] [-Cell=12800] [-Voxel=25] [-NoHidden] [-Top=15]
 *
 * writes <City>.json and <City>.md into Out -- the project's Saved/DreamCityAudit unless it says -- and the summary to the log.
 */
UCLASS()
class UDreamCityAuditCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UDreamCityAuditCommandlet();

	virtual int32 Main(const FString& Params) override;
};
