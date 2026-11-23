// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"
#include "DreamCityShop.h"
#include "DreamCityLife.generated.h"

class UDreamCityData;
class UWorld;
struct FDreamCityGrammarInstance;

/** What someone of the city does at an hour of the day, as their routine says (Life.md, Routines). */
UENUM()
enum class EDreamCityActivity : uint8
{
	/** Indoors at home: not on the streets. */
	Home,
	/** On the way somewhere: to work, to school, home. */
	Commute,
	/** At work, indoors. */
	Work,
	Lunch,
	/** An errand, some shopping. */
	Errand,
	/** A park, a square, a seat, a view. */
	Leisure,
	/** A bar, a late meal. */
	Night,
	/** Walking about, going nowhere in particular. */
	Wander,
};

/** When the shops of a category are open: one span or two, each From up to To in hours of the day -- To past 24, or before
 *  From, for one that closes after midnight. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityOpenHours
{
	GENERATED_BODY()

	UPROPERTY()
	FName Category;

	/** X from, Y to. */
	UPROPERTY()
	TArray<FVector2f> Spans;
};

/** A stretch of a routine's day: an activity from an hour to an hour, where to, and for what share of those it is the routine
 *  of -- the rest do what the routine's other stretches of those hours say, else stay home. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityRoutineStep
{
	GENERATED_BODY()

	UPROPERTY()
	EDreamCityActivity Activity = EDreamCityActivity::Home;

	UPROPERTY()
	float From = 0.0f;

	UPROPERTY()
	float To = 0.0f;

	UPROPERTY()
	float Share = 1.0f;

	/** Where to: lots by use, or shops by category. */
	UPROPERTY()
	TArray<FName> Goals;

	/** Seats tagged so, to sit at. */
	UPROPERTY()
	TArray<FString> Seats;
};

/** A sort of person's day: how many of those living somewhere are of it, how far their hours shift one to the next, and what
 *  they do at each hour -- or, a shop's staff, the hours of their shop. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityRoutine
{
	GENERATED_BODY()

	UPROPERTY()
	FName Name;

	UPROPERTY()
	float Share = 0.0f;

	/** How far one person's hours may shift from another's, either way, min. */
	UPROPERTY()
	float Jitter = 0.0f;

	UPROPERTY()
	TArray<FDreamCityRoutineStep> Day;

	/** A shop's staff: at work from BeforeOpen minutes before their shop opens until AfterClose minutes after it shuts. */
	UPROPERTY()
	bool bStaff = false;

	UPROPERTY()
	float BeforeOpen = 45.0f;

	UPROPERTY()
	float AfterClose = 20.0f;
};

/** How full the parking spots beside lots of a use are by day and by night, 0 to 1. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityParkingShare
{
	GENERATED_BODY()

	UPROPERTY()
	FName Use;

	UPROPERTY()
	float Day = 0.0f;

	UPROPERTY()
	float Night = 0.0f;
};

/** How a share of a routine is given otherwise in a district. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityRoutineShare
{
	GENERATED_BODY()

	UPROPERTY()
	FName Routine;

	UPROPERTY()
	float Share = 0.0f;
};

/** What a district of the city has otherwise than the city: its shops' hours, its routines' shares. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityLifeDistrict
{
	GENERATED_BODY()

	UPROPERTY()
	FName District;

	UPROPERTY()
	TArray<FDreamCityOpenHours> Hours;

	UPROPERTY()
	TArray<FDreamCityRoutineShare> Shares;
};

/** A city's life (a .dct's life block over the library's): when its shops open, the routines of its people, how full its
 *  parking spots are by the hour, and what its districts have otherwise. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityLife
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FDreamCityOpenHours> Hours;

	UPROPERTY()
	TArray<FDreamCityRoutine> Routines;

	UPROPERTY()
	TArray<FDreamCityParkingShare> Parking;

	UPROPERTY()
	TArray<FDreamCityLifeDistrict> Districts;
};

/** A shop of the city: its lot's, its own random seed, what it sells, when it is open (DreamCity::Life::HoursCode) and its
 *  doors -- indices into UDreamCityData::Connections, the main door first (DreamCity::MainDoor). */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityShop
{
	GENERATED_BODY()

	UPROPERTY()
	FDreamCityShopId Shop;

	UPROPERTY()
	uint64 Seed = 0;

	UPROPERTY()
	FName Category;

	UPROPERTY()
	uint32 Hours = 0;

	UPROPERTY()
	TArray<int32> Doors;
};

/** A city's shops found by lot and by door, made the first time they are asked after each bake or read; and, for a city baked
 *  before shops were, the shops made up from its lots. */
struct FDreamCityShopsIndex
{
	TArray<FDreamCityShop> MadeUp;
	TMap<FDreamCityId, int32> ByLot;
	TMap<int32, int32> ByDoor;
	int32 Revision = INDEX_NONE;
	int32 Count = INDEX_NONE;
};

/** What a game says of a shop over its hours (UDreamCityShopsSubsystem::SetShopState): open, shut, or as its hours say. */
UENUM(BlueprintType)
enum class EDreamCityShopState : uint8
{
	Auto,
	Open,
	Closed,
};

/** A world's shops as a game has them over their hours: what DreamCity::Life::IsOpen asks before the hours (the city's life,
 *  UDreamCityShopsSubsystem, where the world has one). */
class IDreamCityShopStates
{
public:
	virtual ~IDreamCityShopStates() = default;

	/** Open or shut as a game set it; unset where it goes by its hours. */
	virtual TOptional<bool> StateOf(const UDreamCityData& City, const FDreamCityShopId& Shop) const = 0;

	/** Held open by a room a player is still in after hours: its shutter up and its light on, though it is shut. */
	virtual bool IsHeldOpen(const FDreamCityShopId& Shop) const
	{
		return false;
	}
};

namespace DreamCity::Life
{
	/** The category a shop goes by when the city gives its own none hours. */
	inline const FName Retail = TEXT("Retail");

	/** The library's life: the hours of the common categories, seven routines and how full parking is by use (Life.md). */
	DREAMCITYELEMENTS_API const FDreamCityLife& LibraryDefault();

	/** Given over Into: hours by category, routines and parking by name, districts by name and within them each by name. */
	DREAMCITYELEMENTS_API void Over(FDreamCityLife& Into, const FDreamCityLife& Given);

	/** The hours a category's shops keep in District (none for the city's own): the district's, else the city's, else Retail's;
	 *  null where not even Retail has any. */
	DREAMCITYELEMENTS_API const FDreamCityOpenHours* HoursOf(const FDreamCityLife& Life, FName Category, FName District = NAME_None);

	/** A shop's seed: H(its lot's identity, "life/shop/<Index>"). */
	DREAMCITYELEMENTS_API uint64 ShopSeed(const FDreamCityShopId& Shop);

	/** How many quarters of an hour a shop of Seed keeps its hours late: 0 to 2, so that not all of a street opens and shuts in
	 *  the same minute. */
	DREAMCITYELEMENTS_API int32 LateQuarters(uint64 Seed);

	/**
	 * Hours as one whole number of 24 bits, for a material to read as a float to the bit: two spans, each its opening in
	 * quarters of an hour (7 bits) and how long it lasts in half hours (5 bits; 31 the whole day), the first in the low bits.
	 * Spans shift Late quarters later; one longer than 15 hours takes both. 0 is no hours: never open, or no shop.
	 */
	DREAMCITYELEMENTS_API uint32 HoursCode(TConstArrayView<FVector2f> Spans, int32 Late = 0);

	/** The spans a code holds, each from and to in hours, To past 24 where it closes after midnight. */
	DREAMCITYELEMENTS_API TArray<FVector2f, TInlineAllocator<2>> SpansOf(uint32 Code);

	/** Whether hours of Code have the shop open at Hour, 0 to 24. */
	DREAMCITYELEMENTS_API bool IsOpenAt(uint32 Code, double Hour);

	/** The same as material code, for a Custom node: inputs Code (the float) and Hour; returns 1 open, 0 shut. */
	DREAMCITYELEMENTS_API FString IsOpenCode();

	/**
	 * Gives a lot's shop's Hours to what among a lot's Instances keeps them, for the materials to show them by (Life.md, Windows
	 * and signs; Shutters): the windows of its front -- their light a shop's (DreamCity::Windows::Shop) -- as their light's Z;
	 * and a piece shown while it is shut or while it is open (EDreamCityShown::Closed, Open) its light (DreamCity::Windows::
	 * WhileShut or WhileOpen, its lot's random, Hours). Nothing for no hours.
	 */
	DREAMCITYELEMENTS_API void StampHours(TArrayView<FDreamCityGrammarInstance> Instances, uint32 Hours, const FDreamCityId& Lot);

	/** How long a shutter takes to roll up as its shop opens, and down before it shuts, h: three minutes. */
	inline constexpr double RollHours = 0.05;

	/** How much of a piece of Light (FDreamCityGrammarInstance::Light) is shown at Hour, 0 to 1: one shown while its shop is
	 *  shut rolled up over RollHours as it opens and down over the last RollHours before it shuts, one shown while it is open
	 *  the other way about; of no shop's hours, one shown while shut none and one shown while open all; all of any other piece. */
	DREAMCITYELEMENTS_API float ShownAt(const FVector3f& Light, double Hour);

	/** The same as material code, for a Custom node: inputs Light (float3) and Hour; returns how much is shown. */
	DREAMCITYELEMENTS_API FString ShownCode();

	/** A shop's sign's random, of its lot: which of the shut shops' signs stay lit all night. */
	DREAMCITYELEMENTS_API float SignRandom(const FDreamCityId& Lot);

	/** The shop of a lot, of a door (an index into UDreamCityData::Connections), and by identity: null for none. A city baked
	 *  before shops were (DreamCity::Life::ShopsOf) has them made up from its lots, of Retail's hours. */
	DREAMCITYELEMENTS_API const FDreamCityShop* ShopOf(const UDreamCityData& City, const FDreamCityId& Lot);
	DREAMCITYELEMENTS_API const FDreamCityShop* ShopOfDoor(const UDreamCityData& City, int32 Connection);
	DREAMCITYELEMENTS_API const FDreamCityShop* FindShop(const UDreamCityData& City, const FDreamCityShopId& Shop);

	/** Every shop of a city: its own, or for a city baked before shops were, made up once from its lots with shops. */
	DREAMCITYELEMENTS_API TConstArrayView<FDreamCityShop> ShopsOf(const UDreamCityData& City);

	/** A city's life: its own, or the library's for one baked before it had one. */
	DREAMCITYELEMENTS_API const FDreamCityLife& LifeOf(const UDreamCityData& City);

	/** Whether a shop is open at Hour: as a game set it in World (IDreamCityShopStates), else as its hours say. The one answer
	 *  the doors, the lights, the crowd and the rooms all take. A shop the city has not is never open. */
	DREAMCITYELEMENTS_API bool IsOpen(const UWorld* World, const UDreamCityData& City, const FDreamCityShopId& Shop, double Hour);

	/** The shop states of a world, and setting them: the city's life sets itself as its world's. */
	DREAMCITYELEMENTS_API IDreamCityShopStates* ShopStatesOf(const UWorld* World);
	DREAMCITYELEMENTS_API void SetShopStates(const UWorld* World, IDreamCityShopStates* States);
}
