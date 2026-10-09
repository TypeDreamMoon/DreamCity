// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityCellActor.h"

#include "Components/StaticMeshComponent.h"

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
