// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "DreamCityWeather.generated.h"

// The weather a city is drawn in. The library's materials read it from the collection they read the night from
// (DreamCity::Night::CollectionPath): how wet everything is, how much snow lies, how far the puddles have spread -- each 0 to 1,
// and 0, dry and clear, unless something sets it. DreamCity sets none of it of its own: a game's weather sets the collection's
// parameters by these names, as SetWeather does (Environment.md, Weather).

namespace DreamCity::Weather
{
	inline const FName Wetness(TEXT("Wetness"));
	inline const FName Snow(TEXT("Snow"));
	inline const FName Puddles(TEXT("Puddles"));

	/** The parameter's identity in the collection, by its name, the same every time the collection is made -- the masters read
	 *  it by its identity, as they read Night's -- and none for a name that is no weather's. */
	DREAMCITYELEMENTS_API FGuid ParameterId(FName Parameter);
}

/** How wet, snowy and flooded a city is drawn, each 0 to 1. */
USTRUCT(BlueprintType)
struct DREAMCITYELEMENTS_API FDreamCityWeather
{
	GENERATED_BODY()

	/** How wet what lies open to the sky is: darker, and glossy where it faces up. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Weather", meta = (ClampMin = 0, ClampMax = 1))
	float Wetness = 0.0f;

	/** How much snow lies on what faces up: the flattest first, and at the foot of what stands on the ground. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Weather", meta = (ClampMin = 0, ClampMax = 1))
	float Snow = 0.0f;

	/** How far each puddle has spread, from its deepest part out to the edge of the piece laid for it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Weather", meta = (ClampMin = 0, ClampMax = 1))
	float Puddles = 0.0f;
};

/** Sets and reads the weather the library's materials draw a world's city in. */
UCLASS()
class DREAMCITYELEMENTS_API UDreamCityWeatherLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Sets the collection's weather in the world, each value held to 0 to 1. Console: DreamCity.Weather Wetness Snow Puddles. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Weather", meta = (WorldContext = "WorldContext"))
	static void SetWeather(const UObject* WorldContext, const FDreamCityWeather& Weather);

	/** The weather the collection holds in the world: all 0 where nothing has set it. */
	UFUNCTION(BlueprintPure, Category = "Dream City|Weather", meta = (WorldContext = "WorldContext"))
	static FDreamCityWeather GetWeather(const UObject* WorldContext);
};
