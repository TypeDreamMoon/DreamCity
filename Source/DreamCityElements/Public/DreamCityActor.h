// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DreamCityActor.generated.h"

class UDreamCityData;
class UDynamicMeshComponent;
class UHierarchicalInstancedStaticMeshComponent;
class UMaterialInterface;

/**
 * Draws a compiled city: its ground, streets and the grammars' polygons as one dynamic mesh, a material per kind; its
 * kit pieces as an instanced mesh per mesh, boxes where a slot has none. What it draws is made from the asset when the
 * actor is registered and whenever the asset is baked again; none of it is saved with the level.
 */
UCLASS()
class DREAMCITYELEMENTS_API ADreamCityActor : public AActor
{
	GENERATED_BODY()

public:
	ADreamCityActor();

	UPROPERTY(EditAnywhere, Category = "Dream City")
	TObjectPtr<UDreamCityData> City;

	/** The .dct the city is compiled from: a file relative to the project, or a package, "@dreamcity/cities/Island". */
	UPROPERTY(EditAnywhere, Category = "Dream City")
	FString Source;

	/** Draws the city again from its asset. */
	UFUNCTION(CallInEditor, BlueprintCallable, Category = "Dream City")
	void Rebuild();

#if WITH_EDITOR
	/** Compiles Source with this level's splines, bakes it into City -- a new asset under /Game/DreamCity when there is
	 *  none -- and draws it. What is said goes to the Dream City message log. */
	UFUNCTION(CallInEditor, Category = "Dream City")
	void Compile();

	/** What Compile does; the editor module sets it. */
	static TFunction<void(ADreamCityActor&)> CompileHandler;
#endif

	virtual void PostRegisterAllComponents() override;

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
#endif

private:
	UPROPERTY(Transient)
	TObjectPtr<UDynamicMeshComponent> Surfaces;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> Pieces;

	/** What was drawn last: the asset and its revision. */
	UPROPERTY(Transient)
	TObjectPtr<UDreamCityData> Drawn;

	int32 DrawnRevision = INDEX_NONE;

	void Clear();
	UMaterialInterface* MaterialFor(uint8 Kind, const FString& Material) const;
};
