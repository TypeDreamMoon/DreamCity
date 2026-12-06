// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DreamCityDoorLocks.h"
#include "DreamCityId.h"
#include "DreamCityShop.h"
#include "Engine/StreamableManager.h"
#include "Tasks/Task.h"
#include "DreamCityInteriorComponent.generated.h"

class UDreamCityData;
class UDreamCityRoomDrawing;
class UDreamCitySpotComponent;
class UPointLightComponent;
struct FDreamCityAgentEvent;
struct FDreamCityFurnishing;

/** Where a room near the player is in being drawn: wanted, grown on a worker thread, its pieces laid, shown. */
UENUM(BlueprintType)
enum class EDreamCityRoomStage : uint8
{
	None,
	Growing,
	Placing,
	Shown,
};

/**
 * The shops' rooms of a city near the player, as it runs (City.md, Rooms). Every Interval it finds where the players see from
 * and wants the rooms of shops open now (DreamCity::Life::IsOpen) whose main door is within EnterRadius of one -- at most
 * MaxRooms, the nearest, a room a door asked for or broke open first, open or shut -- keeping each it has until it is beyond
 * LeaveRadius, so one on the edge does not come and go, its shop shutting meanwhile or not. A room
 * wanted is grown on a worker thread as its city's asset keeps it (DreamCity::Rooms::Grow), one grown room a frame taken in and
 * its pieces laid PiecesPerFrame a frame (UDreamCityRoomDrawing); once laid it is shown, one a frame: its shop's front's glass
 * made clear, GlassPerFrame panes a frame (DreamCity::Interiors::
 * ShopGlassMaterial, owned by the room in the world's interaction), a light at its lamp nearest its middle -- as bright as the
 * night says a shop's front is, DayLight of that by day, and dark while its shop is shut -- what is sat on and used in it among
 * the world's points, each point tagged as its shop's (DreamCity::Rooms::PointTagOf), and its
 * coming told (DreamCity.Event.Room.Shown). One no longer wanted is let go at once, all of that undone and its going told --
 * but not while someone holds a point of its, a seat or its till, whom it waits for, nor while a player is in it. A shop shut
 * with a player in its room is held open (UDreamCityShopsSubsystem::HoldOpen) until they leave it. A room no room grammar of its
 * city's furnishes is left empty, said once. While a room wanted is not shown yet, its doors let nobody through (NotReady); the
 * doors of its shop that open behind it, into none of it, let nobody in; its city's other doors it says nothing of. A city's
 * actor is given one by the world's interiors (UDreamCityInteriorsSubsystem).
 */
UCLASS(ClassGroup = "Dream City", meta = (BlueprintSpawnableComponent))
class DREAMCITYINTERIORS_API UDreamCityInteriorComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDreamCityInteriorComponent();

	/** The city whose rooms it draws. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	TObjectPtr<UDreamCityData> City;

	/** How near a viewer a room's main door is wanted, and how far it is kept to, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Rooms", meta = (ClampMin = 0, Units = "cm"))
	float EnterRadius = 3000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Rooms", meta = (ClampMin = 0, Units = "cm"))
	float LeaveRadius = 4500.0f;

	/** How many rooms it draws at once, at most. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Rooms", meta = (ClampMin = 0))
	int32 MaxRooms = 4;

	/** How many pieces it lays a frame, at most: some 5 to 6 microseconds of the game thread each, so 80 near half a millisecond. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Rooms", meta = (ClampMin = 1))
	int32 PiecesPerFrame = 80;

	/** How many panes of shown rooms' shops' fronts it makes clear a frame, at most: some 0.1 ms of the game thread each, more
	 *  for the first of a mesh and its materials. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Rooms", meta = (ClampMin = 1))
	int32 GlassPerFrame = 4;

	/** How often it looks where the players are, s. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Rooms", meta = (ClampMin = 0, Units = "s"))
	float Interval = 0.25f;

	/** How bright a room's light is by day, of its brightness at night. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Rooms", meta = (ClampMin = 0, ClampMax = 1))
	float DayLight = 0.15f;

	/** Where it looks from instead of where the players see from, until ClearViewPoints: for a test, or a tool. */
	void SetViewPoints(TArray<FVector> Points);
	void ClearViewPoints();

	/** Where the players stand instead of where their pawns are, until ClearPlayerPoints: for a test, or a tool. */
	void SetPlayerPoints(TArray<FVector> Points);
	void ClearPlayerPoints();

	/** Begins: says it answers for its city's rooms' doors, hears its doors and a new round, and puts back what a save kept of
	 *  rooms drawn then. Done as it begins play; again does nothing. */
	void Start();

	/** Looks where the viewers are, wants and lets go rooms, and begins growing those wanted: what it does every Interval. */
	void Update();

	/** What it does every frame: takes in one room grown, lays up to PiecesPerFrame pieces, shows one room laid, and lights them. */
	void Step();

	/** Grows the room of a way out first, and shows it however far it is: a door asked of while it was not ready, or broken open
	 *  (DCI1019). False for a way out into none of its rooms. */
	bool AskFor(int32 Connection);

	/** Lets every room go now. */
	void ReleaseAll();

	/** Whether nothing is growing or being laid. */
	bool IsSettled() const;

	/** Blocks until what is growing has grown, and takes it in: for a test. */
	void WaitForGrowth();

	/** What its rooms are drawn with -- the meshes and materials of the kits its city's room grammars are written against,
	 *  and the clear glass of a shop's front -- asked for as it starts, loaded off the game thread, so the first room shown
	 *  does not stop the game to load them; what is not there by then is loaded where it is wanted. */
	const TArray<FSoftObjectPath>& PreloadPaths() const
	{
		return Preloading;
	}

	bool IsPreloaded() const;

	/** Blocks until what it asked for as it started is loaded: for a test. */
	void WaitForPreload();

	/** How many meshes and materials a room shown has had to load on the game thread, not loaded by then. */
	int32 NumColdLoads() const
	{
		return ColdLoads;
	}

	/** Its room of a way out (an index into UDreamCityData::Rooms), and where each room is in being drawn. */
	int32 RoomOfConnection(int32 Connection) const;
	EDreamCityRoomStage StageOf(int32 Room) const;
	TArray<int32> RoomsAt(EDreamCityRoomStage Stage) const;

	/** What a room shown draws: its drawing, its light, its points' components, and the pieces of its shop's front it made clear. */
	const UDreamCityRoomDrawing* DrawingOf(int32 Room) const;
	const UPointLightComponent* LightOf(int32 Room) const;
	TArray<const UDreamCitySpotComponent*> SpotsOf(int32 Room) const;
	TArray<FDreamCityId> GlassOf(int32 Room) const;

	/** Whether a room shown is lit -- its shop open, or held open for a player in it -- and holds its shop open. */
	bool IsLit(int32 Room) const;
	bool IsHolding(int32 Room) const;

	/** What it says of a door (EDreamCityDoorLayer::Interior): NotReady where it opens into a room wanted and not shown yet;
	 *  Locked, from outside, where it is a door of a shop with a room that opens behind the room, into none of it -- but to
	 *  its shop's staff at work (UDreamCityShopsSubsystem::IsOnShift), of whom it says nothing, as their shop's layer lets them
	 *  in; nothing of any other door, nor from inside. */
	TOptional<EDreamCityDoorAccess> AccessOf(const FDreamCityDoorQuery& Query) const;

	/** How many rooms it has shown and let go since it began, and the pieces of shops' fronts it could not make clear. */
	int32 NumShown() const
	{
		return Shown;
	}

	int32 NumReleased() const
	{
		return Released;
	}

	int32 NumGlassMissed() const
	{
		return GlassMissed;
	}

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnUnregister() override;

private:
	/** What a room grows into on a worker thread: its furnishing, and its shop's front's pieces with their meshes and materials. */
	struct FGrown
	{
		TSharedPtr<FDreamCityFurnishing> Furnished;
		TArray<FDreamCityId> Glass;
		TArray<FString> GlassMeshes;
		TArray<TArray<FString>> GlassMaterials;
	};

	struct FRoomAt
	{
		EDreamCityRoomStage Stage = EDreamCityRoomStage::None;
		/** Asked for by a door, first and however far, until shown. */
		bool bAsked = false;
		UE::Tasks::TTask<TSharedPtr<FGrown>> Task;
		TSharedPtr<FGrown> Grown;
		TWeakObjectPtr<UDreamCityRoomDrawing> Drawing;
		TWeakObjectPtr<UPointLightComponent> Light;
		TArray<TWeakObjectPtr<UDreamCitySpotComponent>> Spots;
		TArray<FDreamCityId> Glass;
		/** Of its shop's front's panes (FGrown::Glass), the next to make clear once shown. */
		int32 GlassNext = 0;
		/** Its light on: its shop open, or held open. */
		bool bLit = true;
		/** Holding its shop open for a player in it after hours. */
		bool bHolding = false;
	};

	/** Readies what it looks rooms up by, once its city is set. */
	bool Prepare();
	void Begin(int32 Room);
	void Show(int32 Room, FRoomAt& At);
	/** Makes up to Budget more of a shown room's panes clear; how many it took up. */
	int32 ClearGlass(int32 Room, FRoomAt& At, int32 Budget);
	void Release(int32 Room);
	void Tell(int32 Room, bool bShown) const;
	void DoorsChanged(int32 Room);
	void OnAgentEvent(const FDreamCityAgentEvent& Event);
	TArray<FVector> Viewers() const;
	double DistanceTo(int32 Room, TConstArrayView<FVector> From) const;
	/** Whether someone holds a point of a shown room's -- sits, stands at its till, is on the way to: it is not let go then. */
	bool InUse(const FRoomAt& At) const;
	float LightNow() const;
	/** The hour of the city's clock now, and whether a room's shop is open at it. */
	double HourNow() const;
	bool IsOpenNow(int32 Room) const;
	/** Where the players stand: their pawns, else what SetPlayerPoints gave; and whether any of them is in a room. */
	TArray<FVector> Players() const;
	bool HasPlayerIn(int32 Room, TConstArrayView<FVector> Points) const;
	/** Holds a room's shop open, or lets it go. */
	void SetHolding(int32 Room, FRoomAt& At, bool bHold);

	TMap<int32, FRoomAt> Rooms;
	TOptional<TArray<FVector>> ViewPoints;
	TOptional<TArray<FVector>> PlayerPoints;
	/** The ways out of its shops with rooms that open behind the rooms, into none of them, and the shop of each. */
	TMap<int32, FDreamCityShopId> BackDoors;
	/** Each room's lot's index in its city's lots, its main door's place, and the room of each way out. */
	TArray<int32> LotOf;
	/** Each room's: whether it has a room grammar the city has to furnish it by; and its floor's outline as doubles. */
	TArray<bool> Furnishable;
	TArray<TArray<FVector2D>> Outlines;
	TArray<FVector> DoorAt;
	TMap<int32, int32> ByConnection;
	/** Each mesh's slot in the kit its rooms' grammars are written against, for the points a piece of it is used at. */
	TMap<FString, int32> SlotOfMesh;
	const UDreamCityData* Prepared = nullptr;
	TArray<int32> Changed;
	double SinceUpdate = 0.0;
	bool bStarted = false;
	FDelegateHandle Hearing;
	int32 Shown = 0;
	int32 Released = 0;
	int32 GlassMissed = 0;
	int32 ColdLoads = 0;
	TArray<FSoftObjectPath> Preloading;
	TSharedPtr<FStreamableHandle> Preload;

	void StartPreload();
	void CountCold(const FString& Path);
};
