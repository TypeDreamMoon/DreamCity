// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityLayoutTypes.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "DreamCitySplineActor.generated.h"

class USplineComponent;

/**
 * A road, a coast or an area drawn in the level for a city to read. A .dct names it by its outliner folder and label,
 * spline("Island/Coast"); splines("Island/Arterials") reads every one in a folder. Its identity is SourceId, not its
 * name or its points: renaming, moving or reshaping it keeps every block and lot that hangs off it.
 *
 * A copy of the road is a new road. Pasted or duplicated -- Ctrl+D and an Alt drag copy and paste too -- it comes
 * without the id, which copying as text leaves out (TextExportTransient), and so does one duplicated alone by code
 * (PostDuplicate clears it); it is issued its own, and a copy that arrives with one anyway, made some other way, is
 * issued a new one when it registers. Either way the editor says so. A copy of the map -- duplicated, or saved under
 * another name -- and play-in-editor keep the id: the road there stands for the same road, and a city reads the same
 * blocks and lots from it.
 *
 * Read as a road, it can say what it is over what the .dct gives every road it reads (Road): another class, its own
 * widths, lanes, median or level, each only where its box is ticked.
 */
UCLASS(ClassGroup = DreamCity, meta = (DisplayName = "Dream City Spline"))
class DREAMCITYELEMENTS_API ADreamCitySplineActor : public AActor
{
	GENERATED_BODY()

public:
	ADreamCitySplineActor();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dream City")
	TObjectPtr<USplineComponent> Spline;

	UPROPERTY(VisibleAnywhere, TextExportTransient, Category = "Dream City")
	FGuid SourceId;

	/** What this road says of itself over its .dct statement and its class, where a city reads it as a road. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City", meta = (ShowOnlyInnerProperties))
	FDreamCityRoadOverrides Road;

#if WITH_EDITOR
	/** Gives the road an identity of its own, as a new road: what hangs off it -- its blocks, lots and buildings -- is
	 *  new. For two roads that share one, which a compile reports (DCT8004). Undoable. */
	UFUNCTION(CallInEditor, Category = "Dream City")
	void IssueNewIdentity();

	/** Takes From's identity, and gives From a new one: this road stands for From from now on, and what hung off From
	 *  hangs off it -- a road drawn again to replace an old one keeps the old one's blocks and lots. Undoable. */
	void TakeIdentityFrom(ADreamCitySplineActor& From);
#endif

	virtual void PostRegisterAllComponents() override;
	virtual void UnregisterAllComponents(bool bForReregister = false) override;
	virtual void PostDuplicate(EDuplicateMode::Type DuplicateMode) override;
#if WITH_EDITOR
	virtual void PostEditUndo() override;
	virtual void PostEditUndo(TSharedPtr<ITransactionObjectAnnotation> TransactionAnnotation) override;
	virtual void PostEditImport() override;
#endif

private:
	friend class UDreamCitySourceRegistry;

	/** Made as a copy of another road in this session and not yet given an identity: what it is given is said. */
	bool bCopied = false;

#if WITH_EDITOR
	/** Says that SourceId changed, so what follows the road -- a city that reads it -- follows. */
	void IdentityChanged();

	/** After an undo or a redo: indexes the roads again and says the road changed. */
	void Undone();
#endif
};

DECLARE_MULTICAST_DELEGATE_TwoParams(FOnDreamCitySourceIssued, ADreamCitySplineActor& /*Actor*/, const FGuid& /*Before*/);

/**
 * Every Dream City spline in a world, by id. An actor that registers without an id, or with one another actor
 * already has, is issued a new one -- unless it was loaded from disk and the other was not, in which case the other
 * is: of two roads that share an id, the one made in this session gives way, so which keeps it never depends on the
 * order things load in. Two loaded from disk keep theirs; the compile reports them (DCT8004).
 */
UCLASS()
class DREAMCITYELEMENTS_API UDreamCitySourceRegistry : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	void Register(ADreamCitySplineActor& Actor);
	void Unregister(const ADreamCitySplineActor& Actor);

	/** The actors holding Id. */
	TArray<ADreamCitySplineActor*> Find(const FGuid& Id) const;

	/** Gives Actor a new id; what it held is gone from it. */
	void Reissue(ADreamCitySplineActor& Actor);

	/** Holds every Dream City spline of the world under the id it has now, issuing none: after an undo or a redo put
	 *  ids back, as they were when they were held. */
	void Reindex();

	/** Broadcast when a copy of a road is given an identity of its own: one duplicated or pasted, which comes with none,
	 *  or one that came with the original's, with the id it held then. Not for a road placed new, nor one given a new id
	 *  by hand. */
	static FOnDreamCitySourceIssued OnIssued;

private:
	TMap<FGuid, TArray<TWeakObjectPtr<ADreamCitySplineActor>>> Actors;

	void Issue(ADreamCitySplineActor& Actor);
};
