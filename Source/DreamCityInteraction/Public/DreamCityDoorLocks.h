// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityConnections.h"
#include "DreamCityId.h"
#include "DreamCitySpotUser.h"
#include "UObject/Interface.h"
#include "UObject/ObjectPtr.h"
#include "DreamCityDoorLocks.generated.h"

class UDreamCityData;

/** Whether a door lets someone through now (Interaction.md, Doors): it does; it is locked; or what is behind it is not ready
 *  yet -- a shop's room not made. */
UENUM(BlueprintType)
enum class EDreamCityDoorAccess : uint8
{
	Open,
	Locked,
	NotReady,
};

/** Which side of a door someone is on: the side its face looks out of -- its slot's Z, the street's -- or the other. */
UENUM(BlueprintType)
enum class EDreamCityDoorSide : uint8
{
	Outside,
	Inside,
};

/**
 * Who says whether a door lets someone through, in the order they are asked, the first that says anything having its way: a
 * game for one door (UDreamCityInteractionSubsystem::SetDoorAccess); the region its lot is of, shut, or a blockade it is a
 * piece of, closed -- a station's gates (DreamCity::Regions); a shop's room, as the interiors say; a shop's hours, as the
 * city's life says; and the interaction's own rule.
 */
UENUM(BlueprintType)
enum class EDreamCityDoorLayer : uint8
{
	Game,
	Region,
	Interior,
	Shop,
	Default,
};

/** A door and who would go through it, from which side and when: what each layer of a door's rules is asked about. */
struct FDreamCityDoorQuery
{
	/** The door: its city and item (FDreamCityInteractionItems), its piece's identity, the point of the way out it opens
	 *  (FDreamCityConnection::Source) and the lot that is on; the way out (UDreamCityData::Connections), INDEX_NONE where it
	 *  opens none; and what it opens into. */
	const UDreamCityData* City = nullptr;
	int32 Item = INDEX_NONE;
	FDreamCityId Piece;
	FDreamCityId DoorPoint;
	FDreamCityId Lot;
	int32 Connection = INDEX_NONE;
	EDreamCityDoorKind Kind = EDreamCityDoorKind::Other;

	/** Who would go through, from which side; none for nobody in particular -- what the navigation asks. */
	FDreamCitySpotUser User;
	EDreamCityDoorSide Side = EDreamCityDoorSide::Outside;

	/** The hour of the city's clock now (UDreamCityAgentsSubsystem::GetHourOfDay). */
	double Hour = 12.0;
};

/** One layer of what says whether a door lets someone through (EDreamCityDoorLayer): registered with the world's interaction
 *  by whoever keeps it. Game thread. */
class IDreamCityDoorRule
{
public:
	virtual ~IDreamCityDoorRule() = default;

	/** Whether the door lets the query's user through from its side now; unset where this rule has nothing to say of it, and
	 *  the next layer is asked. */
	virtual TOptional<EDreamCityDoorAccess> Access(const FDreamCityDoorQuery& Query) const = 0;
};

/** Who lives where, as the interaction's own rule asks it of a home's door before anyone's crowd (IDreamCityResidents):
 *  registered with the world's interaction by whoever keeps a city's life. Game thread. */
class IDreamCityHomeRule
{
public:
	virtual ~IDreamCityHomeRule() = default;

	/** Whether the query's user lives on its lot -- a home's door's, asked of from outside it; unset where it has nothing to say
	 *  of them, and their crowd is asked. */
	virtual TOptional<bool> LivesIn(const FDreamCityDoorQuery& Query) const = 0;
};

UINTERFACE(MinimalAPI, meta = (CannotImplementInterfaceInBlueprint))
class UDreamCityResidents : public UInterface
{
	GENERATED_BODY()
};

/** Who lives where, as whoever keeps a city's people says -- a crowd, the Object of its people as users: what the
 *  interaction's own rule lets through a home's door by. */
class IDreamCityResidents
{
	GENERATED_BODY()

public:
	/** Whether its person of that Number lives on Lot. */
	virtual bool LivesIn(int32 Number, const FDreamCityId& Lot) const = 0;
};

/** A door's way through, where the door stands (UDreamCityInteractionSubsystem::DoorWay): before it on its street's side and
 *  behind it, its ways through; the way in, level, from the one to the other; where someone going in is out of sight, Depth
 *  past the middle of the door, and someone coming out comes from; and how wide it opens. */
USTRUCT(BlueprintType)
struct DREAMCITYINTERACTION_API FDreamCityDoorWay
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FVector Outside = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FVector Inside = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FVector In = FVector::ForwardVector;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FVector Beyond = FVector::ZeroVector;

	/** cm, across the way in. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	double Width = 0.0;
};

/** What a door's events say (DreamCity.Event.Door.*). */
USTRUCT(BlueprintType)
struct DREAMCITYINTERACTION_API FDreamCityDoorEvent
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	TObjectPtr<const UDreamCityData> City;

	/** Its piece's identity, its item, the point of the way out it opens, the way out, the lot and what it opens into
	 *  (FDreamCityDoorQuery). */
	UPROPERTY()
	FDreamCityId Piece;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	int32 Item = INDEX_NONE;

	UPROPERTY()
	FDreamCityId DoorPoint;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	int32 Connection = INDEX_NONE;

	UPROPERTY()
	FDreamCityId Lot;

	UPROPERTY()
	EDreamCityDoorKind Kind = EDreamCityDoorKind::Other;

	/** Who opened it, or would have, from which side; and whether it was opened whatever its lock said. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FDreamCitySpotUser User;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	EDreamCityDoorSide Side = EDreamCityDoorSide::Outside;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	bool bForced = false;

	/** For Refused: why, and which layer said so. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	EDreamCityDoorAccess Access = EDreamCityDoorAccess::Open;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	EDreamCityDoorLayer SaidBy = EDreamCityDoorLayer::Default;
};

namespace DreamCity::Interaction::StationGates
{
	/** The pieces a station hall's fare gates are of, by their names in a kit: a cabinet that stands, and a flap, a door that
	 *  slides shut by itself, locked while a Gate blockade it is a piece of is closed (FDreamCityBlockade::Pieces). Names a
	 *  grammar lays the gates with as long as the kit they are in is not settled. */
	inline constexpr const TCHAR* Cabinet = TEXT("FareGateCabinet");
	inline constexpr const TCHAR* Flap = TEXT("FareGateFlap");
}
