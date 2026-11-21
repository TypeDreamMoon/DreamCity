// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityCellActor.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DreamCityData.h"
#include "DreamCityDrawnCells.h"
#include "DreamCityNight.h"
#include "Engine/World.h"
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
