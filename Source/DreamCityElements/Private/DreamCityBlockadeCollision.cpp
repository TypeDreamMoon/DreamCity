// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityBlockadeCollision.h"

#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityRegions.h"
#include "DreamCityRegionState.h"
#include "Engine/CollisionProfile.h"
#include "Engine/World.h"
#include "PhysicsEngine/BodySetup.h"

UDreamCityBlockadeComponent::UDreamCityBlockadeComponent()
{
	Mobility = EComponentMobility::Movable;
	bCanEverAffectNavigation = false;
	SetGenerateOverlapEvents(false);
	bEnableAutoLODGeneration = false;
	CastShadow = false;
	bVisibleInRayTracing = false;
	bAffectDistanceFieldLighting = false;
	bHiddenInGame = true;
	PrimaryComponentTick.bCanEverTick = false;
	// Its boxes in the world's space, as the blockades' are: wherever it is attached, it stands at the world's origin.
	SetUsingAbsoluteLocation(true);
	SetUsingAbsoluteRotation(true);
	SetUsingAbsoluteScale(true);
}

UDreamCityData* UDreamCityBlockadeComponent::CityOf() const
{
	if (City)
	{
		return City;
	}
	const ADreamCityActor* Owner = Cast<ADreamCityActor>(GetOwner());
	return Owner ? Owner->City.Get() : nullptr;
}

void UDreamCityBlockadeComponent::Refresh()
{
	const UWorld* World = GetWorld();
	const UDreamCityData* Data = CityOf();
	TArray<FKBoxElem> Boxes;
	TArray<FDreamCityId> Now;
	if (World && World->IsGameWorld() && Data)
	{
		for (const FDreamCityBlockade& Blockade : Data->Blockades)
		{
			if (DreamCity::Blockades::HasBox(Blockade) && DreamCity::Regions::IsBlockadeClosed(*World, Blockade.Id))
			{
				Boxes.Add(DreamCity::Blockades::BoxOf(Blockade));
				Now.Add(Blockade.Id);
			}
		}
	}
	if (Now == Boxed && (Body || Now.IsEmpty()))
	{
		return;
	}
	Boxed = MoveTemp(Now);
	if (!Body)
	{
		Body = NewObject<UBodySetup>(this, NAME_None, RF_Transient);
		// Boxes alone: nothing to cook, and they are all it collides as.
		Body->CollisionTraceFlag = CTF_UseSimpleAsComplex;
		Body->bNeverNeedsCookedCollisionData = true;
	}
	Body->AggGeom.EmptyElements();
	Body->AggGeom.BoxElems = MoveTemp(Boxes);
	Body->InvalidatePhysicsData();
	Body->CreatePhysicsMeshes();
	UpdateBounds();
	if (IsRegistered())
	{
		RecreatePhysicsState();
	}
}

UBodySetup* UDreamCityBlockadeComponent::GetBodySetup()
{
	return Body;
}

FBoxSphereBounds UDreamCityBlockadeComponent::CalcBounds(const FTransform& LocalToWorld) const
{
	if (!Body || Body->AggGeom.GetElementCount() == 0)
	{
		return FBoxSphereBounds(LocalToWorld.GetLocation(), FVector::ZeroVector, 0.0);
	}
	return FBoxSphereBounds(Body->AggGeom.CalcAABB(LocalToWorld));
}

bool UDreamCityBlockadeComponent::ShouldCreatePhysicsState() const
{
	return Body && Body->AggGeom.GetElementCount() > 0 && Super::ShouldCreatePhysicsState();
}

void UDreamCityBlockadeComponent::OnRegister()
{
	// Set here, not as it is made: the project's channels are read by then.
	BodyInstance.SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	BodyInstance.SetObjectType(DreamCity::Blockades::Channel());
	BodyInstance.SetResponseToAllChannels(ECR_Ignore);
	BodyInstance.SetResponseToChannel(ECC_Pawn, ECR_Block);
	Super::OnRegister();
	const UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld())
	{
		return;
	}
	Hearing = DreamCity::Regions::OnChanged().AddWeakLambda(this, [this](const UWorld& Changed)
	{
		if (&Changed == GetWorld())
		{
			Refresh();
		}
	});
	Refresh();
}

void UDreamCityBlockadeComponent::OnUnregister()
{
	DreamCity::Regions::OnChanged().Remove(Hearing);
	Hearing.Reset();
	Super::OnUnregister();
}

namespace DreamCity::Blockades
{
	ECollisionChannel Channel()
	{
		const UCollisionProfile* Profile = UCollisionProfile::Get();
		for (int32 Index = ECC_GameTraceChannel1; Profile && Index <= ECC_GameTraceChannel18; ++Index)
		{
			const ECollisionChannel Each = static_cast<ECollisionChannel>(Index);
			if (Profile->ReturnChannelNameFromContainerIndex(Index) == FName(ChannelName) && Profile->ConvertToObjectType(Each) != ObjectTypeQuery_MAX)
			{
				return Each;
			}
		}
		return ECC_WorldDynamic;
	}

	bool HasBox(const FDreamCityBlockade& Blockade)
	{
		return !(Blockade.Kind == EDreamCityBlockadeKind::Gate && !Blockade.Pieces.IsEmpty()) && Blockade.Width > 0.0f
			&& !Blockade.Across.IsNearlyZero() && Blockade.MaxZ > Blockade.MinZ;
	}

	FKBoxElem BoxOf(const FDreamCityBlockade& Blockade)
	{
		FKBoxElem Box(static_cast<float>(Regions::BlockadeDepth), Blockade.Width, Blockade.MaxZ - Blockade.MinZ);
		Box.Center = FVector(Blockade.Location.X, Blockade.Location.Y, (Blockade.MinZ + Blockade.MaxZ) * 0.5);
		Box.Rotation = FRotator(0.0, FMath::RadiansToDegrees(FMath::Atan2(Blockade.Across.Y, Blockade.Across.X)), 0.0);
		return Box;
	}
}
