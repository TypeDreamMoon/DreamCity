// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityKit.h"
#include "DreamCityRoundLook.generated.h"

/**
 * How a round looks on the library's masters (Runtime.md, Rounds; Kits.md, Rounds): what the city's material parameter
 * collection (DreamCity::Night::CollectionPath) says each, 0 to 1, as a game's round sets them (UDreamCityRoundSubsystem).
 */
USTRUCT(BlueprintType)
struct DREAMCITYELEMENTS_API FDreamCityRoundLook
{
	GENERATED_BODY()

	/** How much of the city's skin is peeled away, its bare layer under it showing in patches the world's place picks. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round", meta = (ClampMin = "0", ClampMax = "1"))
	float Peel = 0.0f;

	/** How far cracks of neon light run through what is peeled, and how brightly. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round", meta = (ClampMin = "0", ClampMax = "1"))
	float Cracks = 0.0f;

	/** How often a band of colour slips across a face, as a picture that glitches. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round", meta = (ClampMin = "0", ClampMax = "1"))
	float Glitch = 0.0f;

	/** How worn and dark it all is, the grime and soot of a city falling apart. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round", meta = (ClampMin = "0", ClampMax = "1"))
	float Damage = 0.0f;

	bool operator==(const FDreamCityRoundLook& Other) const = default;
};

namespace DreamCity::RoundLook
{
	/** The collection's parameters, each of the same identity every time it is made. */
	inline const FName Peel = TEXT("RoundPeel");
	inline const FName Cracks = TEXT("RoundCracks");
	inline const FName Glitch = TEXT("RoundGlitch");
	inline const FName Damage = TEXT("RoundDamage");

	inline FGuid ParameterId(const FName Parameter)
	{
		const uint32 Which = Parameter == Peel ? 1u : Parameter == Cracks ? 2u : Parameter == Glitch ? 3u : Parameter == Damage ? 4u : 0u;
		return FGuid(0x526F756E, 0x644C6F6F, 0x6B447265, 0x616D0000u + Which);
	}

	/** The look of each round where a game gives none: none in the first, more of each round by round to the last. */
	inline FDreamCityRoundLook Default(const EDreamCityRound Round)
	{
		FDreamCityRoundLook Look;
		switch (Round)
		{
		case EDreamCityRound::R2:
			Look.Peel = 0.25f;
			Look.Cracks = 0.2f;
			Look.Glitch = 0.1f;
			Look.Damage = 0.25f;
			break;
		case EDreamCityRound::R3:
			Look.Peel = 0.5f;
			Look.Cracks = 0.5f;
			Look.Glitch = 0.3f;
			Look.Damage = 0.5f;
			break;
		case EDreamCityRound::Final:
			Look.Peel = 0.8f;
			Look.Cracks = 0.8f;
			Look.Glitch = 0.6f;
			Look.Damage = 0.8f;
			break;
		default:
			break;
		}
		return Look;
	}
}
