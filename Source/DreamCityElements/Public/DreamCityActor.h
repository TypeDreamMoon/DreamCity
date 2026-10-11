// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DreamCityActor.generated.h"

class UDreamCityData;
class UDreamCityOverrides;
class UDynamicMeshComponent;
class UHierarchicalInstancedStaticMeshComponent;

/**
 * A compiled city in a level: the .dct it comes from, its asset, and -- until it is baked into cells -- a preview of
 * it: the ground, streets and the grammars' polygons as one dynamic mesh, a material per kind, the kit pieces -- the
 * lots' and what the street profiles placed along the roads -- as an instanced mesh per mesh, boxes where a slot has
 * none. The preview is made from the asset when the actor is registered
 * and whenever the asset is baked again; none of it is saved with the level. Baked into cells (ADreamCityCellActor),
 * the city is in the level for good and the preview is turned off. Given a UDreamCityRuntimeComponent, the city grows
 * at run time instead, cell by cell, and a game draws no preview.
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

	/** What hands changed, kept by identity across compiles; made when a hand edit is first adopted. */
	UPROPERTY(EditAnywhere, Category = "Dream City")
	TObjectPtr<UDreamCityOverrides> Overrides;

	/** Draws the city from its asset; turned off when the city is baked into cells. */
	UPROPERTY(EditAnywhere, Category = "Dream City")
	bool bPreview = true;

	/** Compiles the city again -- and bakes it into cells again where it was -- when its overrides change: edited,
	 *  adopted, undone or redone. At most once a frame, however many change. */
	UPROPERTY(EditAnywhere, Category = "Dream City")
	bool bRemakeWhenOverridesChange = true;

	/** Compiles the city again when what it reads of its level changes -- a spline moved, reshaped, renamed, added or
	 *  deleted where it reads them, its ground moved -- at most once a frame while it is dragged. A city baked into
	 *  cells is baked again once the drag ends. */
	UPROPERTY(EditAnywhere, Category = "Dream City")
	bool bRemakeWhenLevelChanges = true;

	/** Compiles the city again as soon as one of its sources -- its .dct, a grammar, a kit -- is written, while it is
	 *  drawn as a preview: what is saved in a text editor shows in the level. A city baked into cells is only said to
	 *  be out of date. */
	UPROPERTY(EditAnywhere, Category = "Dream City")
	bool bRemakeWhenSourcesChange = true;

	/** Compiles and bakes the city for an offline render rather than a game: a surface tiled with a kit piece that names
	 *  a Flat material lays the pieces themselves, and those at its edge are cut out of their meshes. Grown at run time,
	 *  the city is a game's still. */
	UPROPERTY(EditAnywhere, Category = "Dream City")
	bool bOffline = false;

	/** Draws the city again from its asset. */
	UFUNCTION(CallInEditor, BlueprintCallable, Category = "Dream City")
	void Rebuild();

#if WITH_EDITOR
	/** Compiles Source with this level's splines, bakes it into City -- a new asset under /Game/DreamCity when there is
	 *  none -- and draws it. What is said goes to the Dream City message log. */
	UFUNCTION(CallInEditor, Category = "Dream City")
	void Compile();

	/** Compiles the city as Compile does, then bakes it into cell actors in this level for good and turns the preview
	 *  off; save the level to keep them. */
	UFUNCTION(CallInEditor, Category = "Dream City")
	void BakeIntoCells();

	/** What Compile and BakeIntoCells do; the editor module sets them. */
	static TFunction<void(ADreamCityActor&)> CompileHandler;
	static TFunction<void(ADreamCityActor&)> BakeHandler;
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
};
