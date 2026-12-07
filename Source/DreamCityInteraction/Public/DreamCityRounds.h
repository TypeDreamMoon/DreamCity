// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityKit.h"
#include "DreamCityRoundLook.h"
#include "Engine/DataAsset.h"
#include "Subsystems/WorldSubsystem.h"
#include "DreamCityRounds.generated.h"

class UMaterialParameterCollection;
struct FDreamCityRuntimeNavMark;

/** How each of a game's rounds looks (Runtime.md, Rounds): the city's collection's values in each. */
UCLASS(BlueprintType)
class DREAMCITYINTERACTION_API UDreamCityRoundSet : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rounds")
	FDreamCityRoundLook R1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rounds")
	FDreamCityRoundLook R2 = DreamCity::RoundLook::Default(EDreamCityRound::R2);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rounds")
	FDreamCityRoundLook R3 = DreamCity::RoundLook::Default(EDreamCityRound::R3);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rounds")
	FDreamCityRoundLook Final = DreamCity::RoundLook::Default(EDreamCityRound::Final);

	const FDreamCityRoundLook& LookOf(EDreamCityRound Round) const;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FDreamCityRoundChanged, EDreamCityRound, Round);

/**
 * A game's rounds over one city baked once (Runtime.md, Rounds). SetRound shows what the city draws in that round alone and
 * hides what it draws in others -- the pieces a grammar gives Rounds, a lot's variant -- with their collision, and sets the
 * city's collection to the round's look (the set's, or DreamCity::RoundLook::Default). What it shows is no part of the
 * navigation baked: each piece shown is marked on it where it stands, as a mover is, and so is what is shown as cells are
 * drawn. The first round till a game says another. Game and play-in-editor worlds.
 */
UCLASS()
class DREAMCITYINTERACTION_API UDreamCityRoundSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDreamCityRoundSubsystem* Get(const UObject* Context);

	UFUNCTION(BlueprintCallable, Category = "Dream City|Rounds")
	void SetRound(EDreamCityRound Round);

	UFUNCTION(BlueprintPure, Category = "Dream City|Rounds")
	EDreamCityRound GetRound() const;

	/** How the rounds look; none, as DreamCity::RoundLook::Default says. Sets the look of the round now. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Rounds")
	void SetRoundSet(UDreamCityRoundSet* Set);

	/** The look of a round, as the set says or the default. */
	UFUNCTION(BlueprintPure, Category = "Dream City|Rounds")
	FDreamCityRoundLook LookOf(EDreamCityRound Round) const;

	/** Told the round after it changed. */
	UPROPERTY(BlueprintAssignable, Category = "Dream City|Rounds")
	FDreamCityRoundChanged OnRoundChanged;

	/** The navigation's marks for what is shown in some rounds alone and shown now: one a piece. */
	int32 MarksNow() const { return Marked; }

	/** Marks the navigation again now, if what is shown changed (as a tick does). */
	void Remark();

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	void ApplyLook() const;

	UPROPERTY(Transient)
	TObjectPtr<UDreamCityRoundSet> RoundSet;

	uint32 MarkedRevision = 0;
	bool bMarkedOnce = false;
	int32 Marked = 0;
};
