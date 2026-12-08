// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityQueryLibrary.h"

#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

namespace DreamCityQueryLibraryPrivate
{
	APawn* PlayerPawnOf(const UObject* WorldContext)
	{
		const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
		const APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
		return Player ? Player->GetPawn() : nullptr;
	}
}

FDreamCityPlaceInfo UDreamCityQueryLibrary::WhereIs(const UObject* WorldContext, const FVector Location)
{
	UDreamCityQuerySubsystem* Query = UDreamCityQuerySubsystem::Get(WorldContext);
	return Query ? Query->WhereIs(Location) : FDreamCityPlaceInfo();
}

FDreamCityPlaceInfo UDreamCityQueryLibrary::WhereAmI(const UObject* WorldContext)
{
	const APawn* Pawn = DreamCityQueryLibraryPrivate::PlayerPawnOf(WorldContext);
	return Pawn ? WhereIs(WorldContext, Pawn->GetActorLocation() - FVector(0.0, 0.0, Pawn->GetSimpleCollisionHalfHeight())) : FDreamCityPlaceInfo();
}

FString UDreamCityQueryLibrary::PlaceToString(const FDreamCityPlaceInfo& Place)
{
	return Place.ToString();
}

bool UDreamCityQueryLibrary::AnchorTransform(const UObject* WorldContext, const FName Id, FTransform& Transform)
{
	const UDreamCityQuerySubsystem* Query = UDreamCityQuerySubsystem::Get(WorldContext);
	const FDreamCityAnchor* Anchor = Query ? Query->FindAnchor(Id) : nullptr;
	Transform = Anchor ? Anchor->World : FTransform::Identity;
	return Anchor != nullptr;
}

TArray<FDreamCityAnchor> UDreamCityQueryLibrary::AnchorsTagged(const UObject* WorldContext, const FName Tag)
{
	const UDreamCityQuerySubsystem* Query = UDreamCityQuerySubsystem::Get(WorldContext);
	return Query ? Query->AnchorsTagged(Tag) : TArray<FDreamCityAnchor>();
}

bool UDreamCityQueryLibrary::TeleportToAnchor(const UObject* WorldContext, const FName Id)
{
	APawn* Pawn = DreamCityQueryLibraryPrivate::PlayerPawnOf(WorldContext);
	return Pawn && DreamCity::Debug::TeleportPawnToAnchor(*Pawn, Id);
}

bool UDreamCityQueryLibrary::TeleportTo(const UObject* WorldContext, const FVector2D Place)
{
	APawn* Pawn = DreamCityQueryLibraryPrivate::PlayerPawnOf(WorldContext);
	return Pawn && DreamCity::Debug::TeleportPawn(*Pawn, Place * 100.0);
}

float UDreamCityQueryLibrary::WalkDistance(const UObject* WorldContext, const FVector From, const FVector To, const bool bHonourBlockades)
{
	UDreamCityQuerySubsystem* Query = UDreamCityQuerySubsystem::Get(WorldContext);
	return Query ? static_cast<float>(Query->WalkDistance(From, To, bHonourBlockades)) : -1.0f;
}

float UDreamCityQueryLibrary::AnchorWalkDistance(const UObject* WorldContext, const FName From, const FName To, const bool bHonourBlockades)
{
	UDreamCityQuerySubsystem* Query = UDreamCityQuerySubsystem::Get(WorldContext);
	return Query ? static_cast<float>(Query->AnchorWalkDistance(From, To, bHonourBlockades)) : -1.0f;
}

float UDreamCityQueryLibrary::NavPathLength(const UObject* WorldContext, const FVector From, const FVector To)
{
	const UDreamCityQuerySubsystem* Query = UDreamCityQuerySubsystem::Get(WorldContext);
	return Query ? static_cast<float>(Query->NavPathLength(From, To)) : -1.0f;
}

TArray<FDreamCityStationInfo> UDreamCityQueryLibrary::Stations(const UObject* WorldContext)
{
	const UDreamCityQuerySubsystem* Query = UDreamCityQuerySubsystem::Get(WorldContext);
	return Query ? Query->Stations() : TArray<FDreamCityStationInfo>();
}

bool UDreamCityQueryLibrary::NearestStation(const UObject* WorldContext, const FVector From, FDreamCityStationInfo& Station, float& Distance, int32& Exit)
{
	UDreamCityQuerySubsystem* Query = UDreamCityQuerySubsystem::Get(WorldContext);
	double Found = -1.0;
	Exit = INDEX_NONE;
	const bool bFound = Query && Query->NearestStation(From, Station, Found, Exit);
	Distance = static_cast<float>(Found);
	return bFound;
}

TArray<FDreamCityMarkedPoint> UDreamCityQueryLibrary::PointsTagged(const UObject* WorldContext, const FName Tag, const FVector Center, const float Radius, const bool bOpenOnly)
{
	UDreamCityQuerySubsystem* Query = UDreamCityQuerySubsystem::Get(WorldContext);
	return Query ? Query->PointsTagged(Tag, Center, Radius, bOpenOnly) : TArray<FDreamCityMarkedPoint>();
}

TArray<FDreamCitySweepPoint> UDreamCityQueryLibrary::SweepPoints(const UObject* WorldContext, const FVector Center, const float Inner, const float Outer, const FDreamCitySweepFilter& Filter)
{
	UDreamCityQuerySubsystem* Query = UDreamCityQuerySubsystem::Get(WorldContext);
	return Query ? Query->SweepPoints(Center, Inner, Outer, Filter) : TArray<FDreamCitySweepPoint>();
}
