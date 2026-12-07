// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityRounds.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "DreamCityNavigationRuntime.h"
#include "DreamCityNight.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialParameterCollection.h"

const FDreamCityRoundLook& UDreamCityRoundSet::LookOf(const EDreamCityRound Round) const
{
	switch (Round)
	{
	case EDreamCityRound::R2:
		return R2;
	case EDreamCityRound::R3:
		return R3;
	case EDreamCityRound::Final:
		return Final;
	default:
		return R1;
	}
}

UDreamCityRoundSubsystem* UDreamCityRoundSubsystem::Get(const UObject* Context)
{
	const UWorld* World = Context ? Context->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UDreamCityRoundSubsystem>() : nullptr;
}

bool UDreamCityRoundSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UDreamCityRoundSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UDreamCityRoundSubsystem, STATGROUP_Tickables);
}

EDreamCityRound UDreamCityRoundSubsystem::GetRound() const
{
	const UWorld* World = GetWorld();
	const UDreamCityShownSubsystem* Shown = World ? World->GetSubsystem<UDreamCityShownSubsystem>() : nullptr;
	return Shown ? Shown->GetRound() : EDreamCityRound::R1;
}

void UDreamCityRoundSubsystem::SetRound(const EDreamCityRound Round)
{
	UWorld* World = GetWorld();
	UDreamCityShownSubsystem* Shown = World ? World->GetSubsystem<UDreamCityShownSubsystem>() : nullptr;
	if (!Shown)
	{
		return;
	}
	const bool bChanged = Shown->GetRound() != Round;
	Shown->SetRound(Round);
	ApplyLook();
	// The navigation marked at once, not a frame later: a game moving its people on as the round changes finds the ways they
	// have now.
	Remark();
	if (bChanged)
	{
		OnRoundChanged.Broadcast(Round);
	}
}

void UDreamCityRoundSubsystem::SetRoundSet(UDreamCityRoundSet* Set)
{
	RoundSet = Set;
	ApplyLook();
}

FDreamCityRoundLook UDreamCityRoundSubsystem::LookOf(const EDreamCityRound Round) const
{
	return RoundSet ? RoundSet->LookOf(Round) : DreamCity::RoundLook::Default(Round);
}

void UDreamCityRoundSubsystem::ApplyLook() const
{
	UWorld* World = GetWorld();
	UMaterialParameterCollection* Collection = World ? LoadObject<UMaterialParameterCollection>(nullptr, DreamCity::Night::CollectionPath) : nullptr;
	if (!Collection)
	{
		return;
	}
	const FDreamCityRoundLook Look = LookOf(GetRound());
	const TPair<FName, float> Values[] = {
		{ DreamCity::RoundLook::Peel, Look.Peel },
		{ DreamCity::RoundLook::Cracks, Look.Cracks },
		{ DreamCity::RoundLook::Glitch, Look.Glitch },
		{ DreamCity::RoundLook::Damage, Look.Damage },
	};
	for (const TPair<FName, float>& Each : Values)
	{
		// A collection made before the rounds has none of them: nothing to set.
		if (Collection->GetScalarParameterByName(Each.Key))
		{
			UKismetMaterialLibrary::SetScalarParameterValue(World, Collection, Each.Key, Each.Value);
		}
	}
}

void UDreamCityRoundSubsystem::Remark()
{
	UWorld* World = GetWorld();
	const UDreamCityShownSubsystem* Shown = World ? World->GetSubsystem<UDreamCityShownSubsystem>() : nullptr;
	UDreamCityNavigationSubsystem* Navigation = UDreamCityNavigationSubsystem::Get(this);
	if (!Shown || !Navigation || (bMarkedOnce && Shown->RoundsRevision() == MarkedRevision))
	{
		return;
	}
	bMarkedOnce = true;
	MarkedRevision = Shown->RoundsRevision();
	// Each piece shown that something collides with, where it stands: what hangs higher than a mover's head marks nothing.
	TArray<FDreamCityRuntimeNavMark> Marks;
	Shown->ForEachInRounds([&Marks](UPrimitiveComponent& Component, uint8, const bool bShown)
	{
		const UInstancedStaticMeshComponent* Pieces = Cast<UInstancedStaticMeshComponent>(&Component);
		const UStaticMesh* Mesh = Pieces ? Pieces->GetStaticMesh() : nullptr;
		if (!bShown || !Mesh || Component.GetCollisionEnabled() == ECollisionEnabled::NoCollision)
		{
			return;
		}
		const FBox Local = Mesh->GetBoundingBox();
		for (int32 Index = 0; Index < Pieces->GetInstanceCount(); ++Index)
		{
			FTransform Transform;
			if (Pieces->GetInstanceTransform(Index, Transform, true))
			{
				Marks.Add(DreamCity::Navigation::ObstacleMark(Local.TransformBy(Transform)));
			}
		}
	});
	Marked = Marks.Num();
	Navigation->SetShutMarks(this, MoveTemp(Marks));
}

void UDreamCityRoundSubsystem::Tick(const float DeltaTime)
{
	Remark();
}
