// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "DreamCityCast.generated.h"

/** Where someone of the cast is at some hours of the city's clock: at the lot whose story is Story, or at the place for Goal --
 *  a lot's use, a place's tag -- nearest them as they set out; in there, bEnter, or standing by it. */
USTRUCT(BlueprintType)
struct DREAMCITYCROWD_API FDreamCityCastStop
{
	GENERATED_BODY()

	/** From this hour to that one, past midnight where To is the smaller. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City", meta = (ClampMin = "0", ClampMax = "24"))
	float FromHour = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City", meta = (ClampMin = "0", ClampMax = "24"))
	float ToHour = 24.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	FName Story;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	FName Goal;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	bool bEnter = true;
};

/** Someone of a story the city keeps: who they are, what they look like, where they live, and where they are through the day. */
USTRUCT(BlueprintType)
struct DREAMCITYCROWD_API FDreamCityCastMember
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	FName Name;

	/** Which of the crowd's People they look like; the first where it has none such. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City", meta = (ClampMin = "0"))
	int32 PersonType = 0;

	/** The story of the lot they live in: a plot's Story, such as home. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	FName Home;

	/** Where they are through the day: the first that holds the hour; at home, in it, where none does. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	TArray<FDreamCityCastStop> Day;
};

/**
 * The people of a story a crowd keeps (UDreamCityCrowdComponent::Cast): always somewhere, near the players or not -- in their
 * home, or wherever their day has them, or walking between -- and still there when a player comes back.
 */
UCLASS(BlueprintType)
class DREAMCITYCROWD_API UDreamCityCast : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	TArray<FDreamCityCastMember> Members;
};
