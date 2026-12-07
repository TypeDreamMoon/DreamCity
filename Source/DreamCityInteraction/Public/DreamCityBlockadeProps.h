// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"
#include "Subsystems/WorldSubsystem.h"
#include "UObject/ObjectKey.h"
#include "DreamCityBlockadeProps.generated.h"

class UDreamCityData;

/**
 * A world's cities' blockades' props (City.md, Regions), shown while their blockade is closed and hidden while it is open: as
 * the world's region state says (DreamCity::Regions::IsBlockadeClosed), told as the regions open and shut, as the world begins,
 * and again after a new round puts every piece back. The props are what a blockade's profile dressed it with -- the street
 * pieces it owns -- not the fare gates of a station's row, which its gates' locks keep.
 *
 * It hides them as the world's interaction hides a piece (UDreamCityInteractionSubsystem::HidePiece, owner Owner): hidden in
 * any cell drawn of them, now or later, and colliding with nothing. It puts back only what it hid, as it was baked -- a barrier
 * knocked over and then hidden stands again as its blockade closes -- and leaves a piece another has hidden to it. Game thread.
 */
UCLASS()
class DREAMCITYINTERACTION_API UDreamCityBlockadePropsSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** The owner it hides props as. */
	static const FName Owner;

	static UDreamCityBlockadePropsSubsystem* Get(const UObject* Context);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

	/** Each prop of the world's cities' blockades shown or hidden as its blockade is closed or open now. */
	void Refresh();

	/** The props of City's blockades, by blockade: the street pieces each owns. */
	const TMap<FDreamCityId, TArray<FDreamCityId>>& PropsOf(const UDreamCityData& City);

protected:
	virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;

private:
	TMap<TObjectKey<UDreamCityData>, TMap<FDreamCityId, TArray<FDreamCityId>>> Props;
	FDelegateHandle RegionsHearing;
	FDelegateHandle AgentsHearing;
};
