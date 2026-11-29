// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityCrowdComponent.h"

// People another tool made, read from its asset by its properties' names, so neither depends on the other: DreamVEd's
// population (UDreamVEdPopulation, DA_<crowd>), whose names are a contract between the two. Of the asset: Variants, each
// with Id, SkeletalMesh, FarMesh, Weight and OverBudgetPlatforms; and PhysicsAsset, WalkAnimation, IdleAnimation, Poses,
// Umbrella, UmbrellaSocket and UmbrellaPose, all its variants'. A reference may be hard or soft; a soft one is loaded as it is read. What the asset has not is unset.

namespace DreamCity
{
	/**
	 * The person types a population makes: each of its Variants with a far mesh, by its Weight -- its FarMesh far off, its
	 * SkeletalMesh the body a Dream City Person wears near the players, limp by the population's PhysicsAsset, walking by its
	 * WalkAnimation and IdleAnimation -- named by its Id. A variant whose OverBudgetPlatforms names Platform is left out, and
	 * so is one with no far mesh, which the crowd draws its people by, and one whose SkeletalMesh does not load or cannot be
	 * moved, which worn would stand in its bind pose: it has no skeleton, or runs an anim blueprint after its animation that
	 * has none (it could not be compiled). What is left out, and why, is said in OutSaid, once for each variant.
	 */
	DREAMCITYCROWD_API TArray<FDreamCityPersonType> ReadPopulation(const UObject* Population, FName Platform, TArray<FString>* OutSaid = nullptr);
}
