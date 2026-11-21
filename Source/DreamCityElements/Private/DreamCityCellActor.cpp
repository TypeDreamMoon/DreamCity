// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityCellActor.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DreamCityCollision.h"
#include "DreamCityData.h"
#include "DreamCityDrawnCells.h"
#include "DreamCityLog.h"
#include "DreamCityNight.h"
#include "Engine/World.h"
#include "Hash/xxhash.h"
#include "UObject/Package.h"
#include "UObject/UObjectHash.h"

#if WITH_EDITOR
FName DreamCity::CityActorDescProperty()
{
	static const FName Name(TEXT("DreamCityCity"));
	return Name;
}

namespace DreamCityCellActorPrivate
{
	void AddCity(FPropertyPairsMap& Properties, const FString& City)
	{
		// Paths compare without case, as FNames do.
		Properties.AddProperty(DreamCity::CityActorDescProperty(), City.IsEmpty() ? NAME_None : FName(*City));
	}
}
#endif

#if WITH_EDITOR
uint64 ADreamCityCellActor::MergedFingerprint() const
{
	FXxHash64Builder Hash;
	for (const TArray<FDreamCityCellPieces>* Groups : { &Pieces, &StreetPieces })
	{
		for (const FDreamCityCellPieces& Each : *Groups)
		{
			if (!DreamCity::Collision::IsMerged(Each.Collision) || !Each.Component)
			{
				continue;
			}
			const int32 Count = Each.Component->GetInstanceCount();
			Hash.Update(&Count, sizeof(Count));
			for (int32 Index = 0; Index < Count; ++Index)
			{
				FTransform Where;
				Each.Component->GetInstanceTransform(Index, Where, /*bWorldSpace=*/true);
				const FVector Location = Where.GetLocation();
				const FQuat Rotation = Where.GetRotation();
				const FVector Scale = Where.GetScale3D();
				Hash.Update(&Location, sizeof(Location));
				Hash.Update(&Rotation, sizeof(Rotation));
				Hash.Update(&Scale, sizeof(Scale));
			}
		}
	}
	return Hash.Finalize().Hash;
}
#endif

ADreamCityCellActor::ADreamCityCellActor()
{
	Surfaces = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Surfaces"));
	Surfaces->SetMobility(EComponentMobility::Static);
	RootComponent = Surfaces;
	PrimaryActorTick.bCanEverTick = false;
}

void ADreamCityCellActor::PostRegisterAllComponents()
{
	Super::PostRegisterAllComponents();
	for (const TArray<FDreamCityCellPieces>* Groups : { &Pieces, &StreetPieces })
	{
		for (const FDreamCityCellPieces& Each : *Groups)
		{
			if (Each.Component)
			{
				DreamCity::ApplyShown(*Each.Component, Each.Shown);
			}
		}
	}
	// Its city as it is loaded, the cell's actor loaded with the level its city's actor is in.
	UWorld* World = GetWorld();
#if WITH_EDITOR
	// Played in the editor, a merged piece moved by hand since the bake: its collision is where the bake left it.
	if (World && World->WorldType == EWorldType::PIE && MergedFrom != 0 && MergedFingerprint() != MergedFrom)
	{
		UE_LOG(LogDreamCity, Warning, TEXT("DCF1002: cell %s of %s has merged pieces moved by hand since it was baked; their lots' collision stands where the bake left them until the edits are adopted and the city is baked again"),
			*Cell.ToString(), *City);
	}
#endif
	if (World && World->IsGameWorld() && !City.IsEmpty())
	{
		FDreamCityDrawnCell Drawn;
		Drawn.City = GetLoadedCity();
		Drawn.Owner = this;
		Drawn.Cell = Cell;
		DreamCity::Drawn::GroupsOf(Pieces, StreetPieces, Drawn.Groups);
		DreamCity::Drawn::TellDrawn(Drawn);
	}
}

UDreamCityData* ADreamCityCellActor::GetLoadedCity() const
{
	// City names a package, not an object: the city asset in it, if it is loaded.
	const UPackage* Package = City.IsEmpty() ? nullptr : FindPackage(nullptr, *City);
	UDreamCityData* Found = nullptr;
	if (Package)
	{
		ForEachObjectWithPackage(Package, [&Found](UObject* Each)
		{
			Found = Cast<UDreamCityData>(Each);
			return Found == nullptr;
		}, /*bIncludeNestedObjects*/ false);
	}
	return Found;
}

void ADreamCityCellActor::PostUnregisterAllComponents()
{
	DreamCity::Drawn::TellGone(*this, Cell);
	UWorld* World = GetWorld();
	if (UDreamCityShownSubsystem* Switch = World ? World->GetSubsystem<UDreamCityShownSubsystem>() : nullptr)
	{
		for (const TArray<FDreamCityCellPieces>* Groups : { &Pieces, &StreetPieces })
		{
			for (const FDreamCityCellPieces& Each : *Groups)
			{
				Switch->Remove(Each.Component);
			}
		}
	}
	Super::PostUnregisterAllComponents();
}

#if WITH_EDITOR
void ADreamCityCellActor::GetActorDescProperties(FPropertyPairsMap& PropertyPairsMap) const
{
	Super::GetActorDescProperties(PropertyPairsMap);
	DreamCityCellActorPrivate::AddCity(PropertyPairsMap, City);
}

void ADreamCityLotActor::GetActorDescProperties(FPropertyPairsMap& PropertyPairsMap) const
{
	Super::GetActorDescProperties(PropertyPairsMap);
	DreamCityCellActorPrivate::AddCity(PropertyPairsMap, City);
}
#endif

ADreamCityLotActor::ADreamCityLotActor()
{
	Surfaces = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Surfaces"));
	Surfaces->SetMobility(EComponentMobility::Static);
	RootComponent = Surfaces;
	PrimaryActorTick.bCanEverTick = false;
}
