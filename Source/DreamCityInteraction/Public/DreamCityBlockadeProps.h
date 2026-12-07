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
 * the world's region state says (DreamCity::Regions::IsBlockadeClosed), told as the regions open and shut and as the world
 * begins. The props are what a blockade's profile dressed it with -- the street pieces it owns -- not the fare gates of a
 * station's row, which its gates' locks keep.
 *
 * It withholds them from being drawn (UDreamCityInteractionSubsystem::SetPiecesWithheld), not as a change of the piece: hidden
 * in any cell drawn of them, now or later, colliding with nothing, nothing of them saved or counted among the pieces changed,
 * and so through a new round or a load. A barrier knocked over and then withheld stands again as it was baked as its blockade
 * closes; a piece another has hidden is left to it. What it once hid as a state of the piece's own (owner Owner), as a save
 * from then may have it, it lets go of. Game thread.
 */
UCLASS()
class DREAMCITYINTERACTION_API UDreamCityBlockadePropsSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** The owner it once hid props as, its states let go of. */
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
};
