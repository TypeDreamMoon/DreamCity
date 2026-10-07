// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityCellActor.h"

#include "Components/StaticMeshComponent.h"

ADreamCityCellActor::ADreamCityCellActor()
{
	Surfaces = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Surfaces"));
	Surfaces->SetMobility(EComponentMobility::Static);
	RootComponent = Surfaces;
	PrimaryActorTick.bCanEverTick = false;
}

ADreamCityLotActor::ADreamCityLotActor()
{
	Surfaces = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Surfaces"));
	Surfaces->SetMobility(EComponentMobility::Static);
	RootComponent = Surfaces;
	PrimaryActorTick.bCanEverTick = false;
}
