// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"
#include "NativeGameplayTags.h"
#include "DreamCityRoomEvents.generated.h"

class UDreamCityData;

namespace DreamCity::Tags
{
	/** A shop's room near the player drawn, furnished, and its shop's front shown through; and let go again (City.md, Rooms).
	 *  Each told once a time, with an FDreamCityRoomEvent as its payload, at the room's middle. */
	DREAMCITYINTERIORS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(RoomShown);
	DREAMCITYINTERIORS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(RoomGone);
}

/** A piece of a room someone walking cannot go through, as the navigation marks it: its outline seen from above, convex and
 *  counter-clockwise -- a piece's turned box, as it stands -- and the heights it takes up between, world cm. The same three as
 *  the navigation's own marks (FDreamCityNavMark), which it is copied into as it is. */
USTRUCT(BlueprintType)
struct DREAMCITYINTERIORS_API FDreamCityRoomBlock
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	TArray<FVector2D> Points;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	double MinZ = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	double MaxZ = 0.0;
};

/** What a room's coming and going says (DreamCity.Event.Room.*): which room of which city, on which lot, where its floor is
 *  inside its walls, how high it stands and is, the ways out that open into it, and what stands in it someone walking cannot go
 *  through -- its furniture and its walls' lining, of each the part from 2 cm to 2.1 m over its floor -- world space. */
USTRUCT(BlueprintType)
struct DREAMCITYINTERIORS_API FDreamCityRoomEvent
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	TWeakObjectPtr<const UDreamCityData> City;

	UPROPERTY()
	FDreamCityId Room;

	UPROPERTY()
	FDreamCityId Lot;

	/** Counter-clockwise seen from above. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	TArray<FVector2D> Polygon;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	double Base = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	double Height = 0.0;

	/** Indices into UDreamCityData::Connections, its main door first. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	TArray<int32> Doors;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	TArray<FDreamCityRoomBlock> Blocking;
};

namespace DreamCity::Interiors
{
	/** The glass a shop's front is shown through while its room is drawn: the library's clear glass, a thin translucent pane. */
	inline const TCHAR* const ShopGlassMaterial = TEXT("/DreamCity/Kits/Materials/MI_ShopGlassClear");

	/** What owns a room's changes to its city's pieces in the world's interaction (UDreamCityInteractionSubsystem::ReskinPiece):
	 *  Room.<its identity>. */
	DREAMCITYINTERIORS_API FName OwnerOf(const FDreamCityId& Room);
}
