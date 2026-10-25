// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "DreamCityRiders.generated.h"

class UStaticMesh;

/** Where someone going by train is. */
UENUM(BlueprintType)
enum class EDreamCityPassengerState : uint8
{
	/** Up the stairs from the street to a platform. */
	Climbing,

	/** On a platform, for a train going their way. */
	Waiting,

	/** On a train. */
	Riding,

	/** Down the stairs from a platform to the street. */
	Descending,
};

/** Someone of a crowd going by train: handed to the trains at a station's way up, taken back at the way down at the other end;
 *  or by bus or tram, handed to the traffic at a stop and taken back at another. */
USTRUCT(BlueprintType)
struct DREAMCITYTRAFFIC_API FDreamCityPassenger
{
	GENERATED_BODY()

	/** Which passenger this is, counted from the first the trains took. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dream City")
	int32 Id = 0;

	/** The crowd they came from and go back to, the kind of person they are in it, and who they are, where they are someone. */
	TWeakObjectPtr<UObject> From;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dream City")
	int32 Kind = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dream City")
	FName Who;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dream City")
	EDreamCityPassengerState State = EDreamCityPassengerState::Climbing;

	/** Going by bus or tram: its line (FDreamCityTraffic::Lines), Station and Destination being the stops of it they get on at
	 *  and off at; INDEX_NONE going by train. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dream City")
	int32 Line = INDEX_NONE;

	/** The station they are at -- climbing, waiting, descending -- and the one they go to (FDreamCityTransit::Stations). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dream City")
	int32 Station = INDEX_NONE;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dream City")
	int32 Destination = INDEX_NONE;

	/** The track whose trains go their way, and the side of the line its platform is on: +1 the right of the line's way. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dream City")
	int32 Track = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dream City")
	int32 Side = 1;

	/** Riding: the train, by its Number over every line's trains, and the car; by bus or tram, the vehicle, by its index in
	 *  the traffic's line vehicles. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dream City")
	int32 Train = INDEX_NONE;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dream City")
	int32 Car = 0;

	/** Climbing or descending, when they are up or down; waiting, when they give up and go back down; on the trains' clock, s. */
	double Until = 0.0;
};

class UDreamCityAgentsSubsystem;

namespace DreamCity::Riders
{
	/** Writes someone going by train, bus or tram to Ar, the crowd they came from by what a save calls it; or reads them back,
	 *  that crowd found again among Agents'. */
	DREAMCITYTRAFFIC_API void Serialize(FArchive& Ar, FDreamCityPassenger& Passenger, const UDreamCityAgentsSubsystem* Agents);
}

UINTERFACE(MinimalAPI)
class UDreamCityRiders : public UInterface
{
	GENERATED_BODY()
};

/** Who hands people to the trains and takes them back: a crowd. */
class DREAMCITYTRAFFIC_API IDreamCityRiders
{
	GENERATED_BODY()

public:
	/** Someone come down a station's stairs to the street: back on the walkways, at its way down on their side, going on; or
	 *  off a bus or tram at their stop. */
	virtual void TakeBack(const FDreamCityPassenger& Passenger) = 0;

	/** What a kind of person is drawn with, and how it stands on its feet; null for none. */
	virtual UStaticMesh* RiderMesh(int32 Kind, FTransform& OutPlacement) const = 0;
};
