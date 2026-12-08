// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "DreamCityAgents.h"
#include "DreamCityAgentsState.h"
#include "DreamCityBehaviour.h"
#include "DreamCityDriving.h"
#include "DreamCityPlaces.h"
#include "DreamCityRiders.h"
#include "DreamCityTrafficVehicle.h"
#include "DreamCityVehicleLook.h"
#include "Tasks/Task.h"
#include "GameplayTagContainer.h"
#include "StateTreeReference.h"
#include "DreamCitySignalLamps.h"
#include "DreamCityVehicleSim.h"
#include "DreamCityTrafficComponent.generated.h"

class FDreamCityRandom;
class UDreamCityData;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UPrimitiveComponent;
class UStaticMesh;
struct FHitResult;
struct FDreamCityTurnRule;
struct FDreamCityStopAtRule;

/** What a kind of vehicle is to the traffic. */
UENUM(BlueprintType)
enum class EDreamCityVehicleRole : uint8
{
	/** Made where the traffic wants a vehicle, by its weight. */
	Car,

	/** Runs the city's bus lines, and drives its bus lanes; made for them alone. */
	Bus,

	/** Runs the city's tram lines; made for them alone. */
	Tram,
};

/** What a kind of vehicle is out on the roads for (Traffic.md, Duties): each but None with a behaviour of the library's to
 *  start from, where its type gives none of its own. */
UENUM(BlueprintType)
enum class EDreamCityDuty : uint8
{
	/** A car of the city's people's: as the traffic drives. */
	None,

	/** To the shops' doors, standing there a while with its hazard lights on. */
	Delivery,

	/** Along the lanes by the kerb, slowly, early in the morning and late at night: a street sweeper. */
	Sweeper,

	/** Between the factories and the edge of the city, on the main roads by day. */
	Freight,

	/** Sent: where the game says, or now and then of its own, its siren on and the way made for it. Never made otherwise. */
	Emergency,

	/** Round its zone, slowly, standing at its gates: kept, as many as its type says, however far from the players. */
	Patrol,
};

/** What a vehicle on duty tells with its events (DreamCity.Event.Vehicle.Siren, .Delivering, .Swept): which vehicle, whether
 *  what it tells of is over, the lane, and the lot it stands at. */
USTRUCT(BlueprintType)
struct DREAMCITYTRAFFIC_API FDreamCityDutyEvent
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	int32 Number = INDEX_NONE;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	bool bEnd = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	int32 Track = INDEX_NONE;

	UPROPERTY(EditAnywhere, Category = "Dream City")
	FDreamCityId Lot;
};

/** How a kind of vehicle is painted (DreamCityVehicleLook.h): from a palette, or in its own livery. */
UENUM(BlueprintType)
enum class EDreamCityVehiclePaintRule : uint8
{
	/** A car from a palette, a bus or a tram in its livery. */
	Auto,

	/** From a palette: its own Paints, else the traffic's. */
	Palette,

	/** In its own livery, as its materials have it: a taxi's, a bus company's. */
	Livery,
};

/** Whether a kind of vehicle carries the traffic's look (DreamCityVehicleLook.h): its paint and lights, the floats its
 *  materials read. */
UENUM(BlueprintType)
enum class EDreamCityVehicleLookRule : uint8
{
	/** As its mesh's materials are: the look where any of them reads it, drawing with MF_DreamCityVehicle; else none. */
	Auto,

	/** Its instances and actors carry the look, for MF_DreamCityVehicle to read. */
	DreamCity,

	/** Not a float of it: its materials keep their own ways, reading what they read of their instances for something else. Its
	 *  instances have no custom data, its actors' components none written. */
	None,
};

/** A kind of vehicle the traffic is made of. */
USTRUCT(BlueprintType)
struct DREAMCITYTRAFFIC_API FDreamCityVehicleType
{
	GENERATED_BODY()

	/** What it looks like: one mesh, its front along +X. Its size is the mesh's, its wheels on the bottom of its bounds. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	TObjectPtr<UStaticMesh> Mesh;

	/** What it is out for (Traffic.md, Duties): with no Behaviour of its own, the library's for its duty. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	EDreamCityDuty Duty = EDreamCityDuty::None;

	/** A patrol's zone: the district it keeps within, and how many of it are about, made where they are none and kept. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City", meta = (EditCondition = "Duty == EDreamCityDuty::Patrol"))
	FName Zone;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City", meta = (ClampMin = "0", EditCondition = "Duty == EDreamCityDuty::Patrol"))
	int32 Stay = 1;

	/** How often it comes among the others. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City", meta = (ClampMin = "0"))
	float Weight = 1.0f;

	/** A car, or a bus or a tram that runs the city's lines (Transit.md, Buses and trams): each line takes the types of its
	 *  role in turn, whatever their weight. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	EDreamCityVehicleRole Role = EDreamCityVehicleRole::Car;

	/** What it is near the players: an actor that is an IDreamCityTrafficVehicle, a game's own car to drive. Unset, a Dream
	 *  City Vehicle wearing Mesh. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City", meta = (MustImplement = "/Script/DreamCityTraffic.DreamCityTrafficVehicle"))
	TSubclassOf<AActor> Actor;

	/** What each of them does -- a vehicle's StateTree, with what its parameters are for this type -- over the traffic's
	 *  Behaviour. Unset, the traffic's. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City", meta = (Schema = "/Script/DreamCityTraffic.DreamCityVehicleSchema"))
	FStateTreeReference Behaviour;

	/** Whether it carries the traffic's look at all (Traffic.md, Paint and lights): as its mesh's materials are, unless told --
	 *  None for a vehicle whose materials have a way of their own with what they read of their instances, and then Paint and
	 *  Paints are nothing to it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	EDreamCityVehicleLookRule Look = EDreamCityVehicleLookRule::Auto;

	/** How it is painted: from a palette or in its livery (Traffic.md, Paint and lights). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	EDreamCityVehiclePaintRule Paint = EDreamCityVehiclePaintRule::Auto;

	/** Its own palette, over the traffic's: a van in white and silver alone, say. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	TArray<FDreamCityVehiclePaint> Paints;
};

/** What a traffic keeps over a save: the car parked in each of the city's spots, by kind, INDEX_NONE for none; and whether it
 *  is gone, knocked away or taken. And what moves, written as it is. */
USTRUCT()
struct DREAMCITYTRAFFIC_API FDreamCityTrafficSaved
{
	GENERATED_BODY()

	UPROPERTY(SaveGame)
	TArray<int32> Kinds;

	UPROPERTY(SaveGame)
	TArray<bool> Gone;

	/** The vehicles on the roads, where each is going, the buses and trams and who rides them, the cars knocked loose where
	 *  they lie: for the traffic to go on from there. Empty, or written for other roads, they are made again round the players. */
	UPROPERTY(SaveGame)
	TArray<uint8> Moving;
};

/** A bus or tram running one of the city's lines. */
struct FDreamCityLineVehicle
{
	/** Its line, by its index in the traffic's lines, and the stop it last stood at, going on from it to the next. */
	int32 Line = INDEX_NONE;
	int32 Stop = 0;

	/** Its kind, among the traffic's. */
	int32 Kind = INDEX_NONE;

	FDreamCityAgentHandle Handle;

	/** Seconds it still stands at that stop; below 0, on its way. */
	double Standing = -1.0;

	/** Who rides it. */
	TArray<FDreamCityPassenger> Riders;
};

/**
 * A city's traffic, kept going round the players. Add it to a city's actor (its City is then the actor's), or to any actor
 * with City set. Vehicles drive the city's lanes a fixed step at a time, through junctions run by lights; they come where no
 * player sees them and go where none does. Far off each kind is drawn by instances of its mesh, between one step and the
 * next. Within ActorRadius of a player a vehicle is an actor, moved along its lane; within PhysicsRadius, or hit, or with a
 * player at its side, a body in the physics scene, driven along its lane. A body that loses its way -- knocked off it,
 * turned round, on its side -- drives no more; once it stands still it takes up its lane again where it can, and is put
 * away where no player sees it. A vehicle of a type with a behaviour runs it (DreamCityBehaviour.h, DreamCityVehicleBehaviour.h):
 * which way it turns, how it drives, when it stops or leaves are its behaviour's to say.
 *
 * It ticks before the physics step, so what it does to its vehicles is done before the step starts. So is to be what a game
 * does with them -- TakeVehicle, Restart, a vehicle's own SetTrafficMode: each may make a Chaos vehicle's physics again,
 * which the engine's vehicle code, driving it on the physics thread while the step runs, reads as it goes (Traffic.md).
 */
UCLASS(ClassGroup = "Dream City", meta = (BlueprintSpawnableComponent, DisplayName = "Dream City Traffic"))
class DREAMCITYTRAFFIC_API UDreamCityTrafficComponent : public USceneComponent, public IDreamCityBehaviourHost, public IDreamCityAgentsSaved
{
	GENERATED_BODY()

	friend class FDreamCityVehicleBehaviourPolicy;

public:
	UDreamCityTrafficComponent();

	/** The baked city whose lanes are driven; when unset, the city actor's this is on. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	TObjectPtr<UDreamCityData> City;

	/** The vehicles it is made of; with none, boxes the size of a car. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Vehicles")
	TArray<FDreamCityVehicleType> Vehicles;

	/** The palette its vehicles are painted from, where a kind gives none of its own: quiet colours, as many of each as a
	 *  street has (DreamCity::Traffic::DefaultPalette). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Vehicles")
	TArray<FDreamCityVehiclePaint> Paints = DreamCity::Traffic::DefaultPalette();

	/** How long a bus or tram stands at each of its stops, s. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Lines", meta = (Units = "s", ClampMin = "0"))
	float StopDwell = 20.0f;

	/** How many ride a bus or tram at most; and how long it stands for someone getting on after it would have gone, s. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Lines", meta = (ClampMin = "1"))
	int32 LineCapacity = 40;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Lines", meta = (Units = "s", ClampMin = "0"))
	float BoardTime = 2.0f;

	/** How many vehicles there may be at once, round all players together. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Vehicles", meta = (ClampMin = "0"))
	int32 MaxVehicles = 250;

	/** Vehicles to a kilometre of lane round the players. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Vehicles", meta = (ClampMin = "0"))
	float Density = 12.0f;

	/** New vehicles come between MinSpawnDistance and SpawnRadius of a player, where no player sees them, and go beyond
	 *  DespawnRadius of every player, where none sees them. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Vehicles", meta = (Units = "cm", ClampMin = "0"))
	float SpawnRadius = 30000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Vehicles", meta = (Units = "cm", ClampMin = "0"))
	float MinSpawnDistance = 6000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Vehicles", meta = (Units = "cm", ClampMin = "0"))
	float DespawnRadius = 36000.0f;

	/** How far a player sees a vehicle: one nearer, in view, neither comes nor goes. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Vehicles", meta = (Units = "cm", ClampMin = "0"))
	float ViewDistance = 40000.0f;

	/** New vehicles a step at most: more fills the lanes round a player who moves fast sooner. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Vehicles", meta = (ClampMin = "1"))
	int32 SpawnsPerStep = 2;

	/** A vehicle stood still this long where no player sees it is taken away: what is stuck does not stay stuck. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Vehicles", meta = (Units = "s", ClampMin = "1"))
	float StuckTime = 60.0f;

	/** New vehicles come only on the lanes the players' own reach, none past a closed blockade (Traffic.md, Where vehicles
	 *  come), and one left beyond it out of sight is taken away: whatever the crowd's people may go through. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Vehicles")
	bool bTrafficReachOnly = true;

	/** Vehicles find their way round a closed blockade (Traffic.md, Roads closed): the lanes its line crosses closed to them,
	 *  as to what SetClosedRoads closes; off, they drive through it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Vehicles")
	bool bRouteRoundBlockades = true;

	/** The limit on a road, km/h, by the rank of its class: the first for rank 0 and 1, the next for 2, and so on; the last
	 *  for every rank beyond. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Driving")
	TArray<float> SpeedLimits = { 30.0f, 30.0f, 40.0f, 50.0f, 60.0f };

	/** How long each road into a junction with lights has green, then yellow; and how long every road waits between one
	 *  road's yellow and the next one's green, s. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Driving", meta = (Units = "s", ClampMin = "1"))
	float Green = 15.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Driving", meta = (Units = "s", ClampMin = "0"))
	float Yellow = 3.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Driving", meta = (Units = "s", ClampMin = "0"))
	float AllRed = 2.0f;

	/** Whether the lamps of the city's traffic lights are lit as their junctions' lights change: the lamp each shows drawn over
	 *  the lens a corner profile marked (DreamCitySignalLamps.h). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Signals")
	bool bSignalLamps = true;

	/** What a lamp lit is drawn with, facing +X about its middle; unset, the plugin's disc. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Signals")
	TObjectPtr<UStaticMesh> SignalLamp;

	/** What it is lit in for green, yellow and red; unset, the plugin's. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Signals")
	TObjectPtr<UMaterialInterface> GreenLamp;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Signals")
	TObjectPtr<UMaterialInterface> YellowLamp;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Signals")
	TObjectPtr<UMaterialInterface> RedLamp;

	/** How far apart a head's lamps are, middle to middle: the plugin's traffic lights' 32 cm. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Signals", meta = (Units = "cm", ClampMin = "0"))
	float SignalLampSpacing = 32.0f;

	/** Merging onto a freeway, a vehicle gives way to whoever on it would reach where it joins before it, or within this long
	 *  after; and so where no lights stand, to whoever has the way over it (Traffic.md, Junctions without lights). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Driving", meta = (Units = "s", ClampMin = "0"))
	float YieldTime = 3.0f;

	/** Where no lights stand, one that has waited at its line this long is let go by those with the way over it: a stream of
	 *  traffic never keeps one turning across it, or one on a side street, waiting for ever (Traffic.md, Junctions without
	 *  lights). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Driving", meta = (Units = "s", ClampMin = "0"))
	float YieldPatience = 12.0f;

	/** At a stop sign, how long a vehicle stands at the line before it goes on when the way is clear. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Driving", meta = (Units = "s", ClampMin = "0"))
	float StopTime = 1.0f;

	/** How fast vehicles take a turn through a junction, and turn back at a dead end. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Driving", meta = (Units = "km/h", ClampMin = "1"))
	float TurnSpeed = 25.2f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Driving", meta = (Units = "km/h", ClampMin = "1"))
	float UTurnSpeed = 10.8f;

	/** How fast a vehicle speeds up with nothing in its way. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Driving", meta = (Units = "cm/s^2", ClampMin = "1"))
	float Acceleration = 200.0f;

	/** How hard a vehicle brakes when it means to, and at most, when it must. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Driving", meta = (Units = "cm/s^2", ClampMin = "1"))
	float ComfortableBraking = 300.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Driving", meta = (Units = "cm/s^2", ClampMin = "1"))
	float MaxBraking = 900.0f;

	/** The gap a vehicle keeps standing behind the one ahead; and the time it keeps behind it moving. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Driving", meta = (Units = "cm", ClampMin = "0"))
	float MinGap = 200.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Driving", meta = (Units = "s", ClampMin = "0"))
	float Headway = 1.4f;

	/** How much faster or slower than the limit drivers like to go, as a share of it either way. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Driving", meta = (ClampMin = "0", ClampMax = "0.5"))
	float SpeedSpread = 0.1f;

	/** Whether vehicles move over to a lane beside their own going the same way, to pass what is slow or standing: where they
	 *  would speed up more there by ChangeGain, counting at Politeness what it costs the vehicle they pull in ahead of, which
	 *  need brake no harder than SafeBraking; leaning by KerbBias to the lane by the kerb. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Lane Changes")
	bool bChangeLanes = true;

	/** How long moving over takes; and how long after one it is before the next. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Lane Changes", meta = (Units = "s", ClampMin = "0.5"))
	float LaneChangeTime = 3.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Lane Changes", meta = (Units = "s", ClampMin = "0"))
	float ChangeCooldown = 5.0f;

	/** How long a vehicle signals before it moves over of its own choosing: it moves then only where there is still room, and
	 *  else gives up. One whose way moves over signals as soon as its way says, and moves as soon as there is room. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Lane Changes", meta = (Units = "s", ClampMin = "0"))
	float SignalLead = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Lane Changes", meta = (Units = "cm/s^2", ClampMin = "0"))
	float ChangeGain = 20.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Lane Changes", meta = (ClampMin = "0", ClampMax = "1"))
	float Politeness = 0.3f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Lane Changes", meta = (Units = "cm/s^2", ClampMin = "1"))
	float SafeBraking = 400.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Lane Changes", meta = (Units = "cm/s^2"))
	float KerbBias = 30.0f;

	/** No vehicle moves over this near the end of its lane. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Lane Changes", meta = (Units = "cm", ClampMin = "0"))
	float NoChangeBeforeEnd = 3000.0f;

	/** What the traffic's randomness is drawn from, with the city's seed; the same seed and players make the same traffic. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	int32 Seed = 0;

	/** Steps a second the traffic is moved at. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, AdvancedDisplay, Category = "Dream City", meta = (ClampMin = "5", ClampMax = "120"))
	float StepRate = 30.0f;

	/** Whether vehicles near the players are actors that can be hit and driven; without, they are only ever drawn. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Near")
	bool bActors = true;

	/** Within this of a player a vehicle is an actor, at most MaxActors of them, the nearest. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Near", meta = (Units = "cm", ClampMin = "0"))
	float ActorRadius = 12000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Near", meta = (ClampMin = "0"))
	int32 MaxActors = 40;

	/** Within this of a player a vehicle is a body in the physics scene, at most MaxBodies of them, the nearest; so is one hit
	 *  by something moving, and one with a player at its side, whatever their number. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Near", meta = (Units = "cm", ClampMin = "0"))
	float PhysicsRadius = 2500.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Near", meta = (ClampMin = "0"))
	int32 MaxBodies = 12;

	/** A body further than this off its way has lost it, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Near", meta = (Units = "cm", ClampMin = "0"))
	float LoseDistance = 300.0f;

	/** How long a body that lost its way stands still before it takes up its lane again, s. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Near", meta = (Units = "s", ClampMin = "0"))
	float RejoinTime = 3.0f;

	/** How long a vehicle hit by something moving stays a body, whatever its distance. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Near", meta = (Units = "s", ClampMin = "0"))
	float HitTime = 10.0f;

	/** How fast a vehicle near the players has to come together with another, or with what does not move, for it to be a
	 *  crash (DreamCity.Event.Vehicle.Crashed; Life.md, Reactions), and how long after one the same vehicle crashes again, s. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Near", meta = (Units = "cm/s", ClampMin = "0"))
	float CrashSpeed = 600.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Near", meta = (Units = "s", ClampMin = "0"))
	float CrashTime = 2.0f;

	/** Whether two things moving at Mine and Theirs, cm/s, touching across Normal, come together as fast as Speed or faster. */
	static bool IsCrash(const FVector& Mine, const FVector& Theirs, const FVector& Normal, double Speed);

	/** A player this near a vehicle's side, beyond half its length, has it made a body. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Near", meta = (Units = "cm", ClampMin = "0"))
	float SideReach = 300.0f;

	/** How a body drives itself along its lane: steering for the point of it SteerLookAhead ahead in time, but no nearer than
	 *  MinSteerLookAhead -- further is steadier, nearer cuts a bend less; and throttle and brake by ThrottleResponse to how far
	 *  off its speed it is, and by ThrottleBuildUp to how long it has been. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, AdvancedDisplay, Category = "Dream City|Near", meta = (Units = "s", ClampMin = "0"))
	float SteerLookAhead = 0.6f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, AdvancedDisplay, Category = "Dream City|Near", meta = (Units = "cm", ClampMin = "0"))
	float MinSteerLookAhead = 450.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, AdvancedDisplay, Category = "Dream City|Near", meta = (ClampMin = "0"))
	float ThrottleResponse = 0.003f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, AdvancedDisplay, Category = "Dream City|Near", meta = (ClampMin = "0"))
	float ThrottleBuildUp = 0.001f;

	/** What every vehicle does whose type has no behaviour of its own: a vehicle's StateTree, with its parameters. Unset, and
	 *  none of the types', vehicles do what the traffic does. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Behaviour", meta = (Schema = "/Script/DreamCityTraffic.DreamCityVehicleSchema"))
	FStateTreeReference Behaviour;

	/** How many times a second the behaviour of a vehicle far off runs; near the players it runs every step. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Behaviour", meta = (Units = "Hz", ClampMin = "0"))
	float FarThinkRate = 1.0f;

	/** Of the vehicles the traffic makes, how many drive somewhere -- an office, a shop, home -- by the shortest way, and park
	 *  there, rather than wander: a share. Where to is the city's people's routines' at the hour (Life.md, Routines): to work
	 *  in the morning, home in the evening. Those whose behaviour sends them somewhere, or turns them, go as it says. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Trips", meta = (ClampMin = "0", ClampMax = "1"))
	float TripShare = 0.5f;

	/** Whether how many vehicles are about follows the tide of the city's routines by the hour (DreamCity::Life::TideAt): fewer
	 *  at night, more as people go to work and come home -- a factor of Density. Off, as many at any hour as the density rules say. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Vehicles")
	bool bLifeDensity = true;

	/** Whether how many spots are taken by the hour follows the city's life (DreamCity::Life::ParkedShare): by the use of the lots
	 *  beside each spot, homes' full at night and empty by day, shops' and offices' the other way about -- dealt again, as the
	 *  hour goes on, only where no player is near. Off, ParkedShare at any hour. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Parked")
	bool bLifeParking = true;

	/** How many vehicles come where and when, and of what types: by what the lots along the way are for, their districts and the
	 *  hour of the city's clock, each a factor of Density and of the types' weights; every rule that holds counts. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Vehicles")
	TArray<FDreamCityDensityRule> DensityRules;

	/** Whether how often each duty's vehicles come follows the hour (Traffic.md, Duties): deliveries most in the morning and
	 *  few at night, street sweepers early and late alone, freight more at night -- over DensityRules. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Duties")
	bool bDutyDensity = true;

	/** How often, on the city's clock, an emergency vehicle of the traffic's comes by within EmergencyReach of a player of its
	 *  own, its siren on: about once in this, s; 0 never. Only of a type whose duty is Emergency. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Duties", meta = (Units = "s", ClampMin = "0"))
	float EmergencyEvery = 600.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Duties", meta = (Units = "cm", ClampMin = "0"))
	float EmergencyReach = 30000.0f;

	/** Whether an emergency vehicle is sent to a crash near the players (DreamCity.Event.Vehicle.Crashed), or to someone thrown,
	 *  between MinDispatchDelay and MaxDispatchDelay after it, s. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Duties")
	bool bDispatchOnCrash = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Duties", meta = (Units = "s", ClampMin = "0"))
	float MinDispatchDelay = 60.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Duties", meta = (Units = "s", ClampMin = "0"))
	float MaxDispatchDelay = 120.0f;

	/**
	 * Sends a vehicle of a type whose duty is Duty to To (Traffic.md, Duties): made where no player sees it, as far off as
	 * vehicles come, it drives there -- its behaviour as it says, the library's emergency one with its siren on -- pulls over
	 * nearest it, stands Dwell seconds and goes. Its number, or INDEX_NONE where there is no such type, or no way there.
	 */
	UFUNCTION(BlueprintCallable, Category = "Dream City")
	int32 Dispatch(EDreamCityDuty Duty, FVector To, float Dwell = 90.0f);

	/** Whether the vehicle of Number was sent somewhere and is not done there yet; and how many lanes it has swept. */
	bool HasCall(int32 Number) const
	{
		return Calls.Contains(uint32(Number));
	}
	int32 GetSwept(int32 Number) const
	{
		const int32* Count = Swept.Find(uint32(Number));
		return Count ? *Count : 0;
	}

	/** What a kind of vehicle is out for, and a patrol's zone, as the traffic was made. */
	EDreamCityDuty GetDuty(int32 Kind) const
	{
		return KindDuties.IsValidIndex(Kind) ? KindDuties[Kind] : EDreamCityDuty::None;
	}
	FName GetZone(int32 Kind) const
	{
		return KindZones.IsValidIndex(Kind) ? KindZones[Kind] : NAME_None;
	}

	/** Where a Stop At pulls its vehicle over (DreamCityVehicleBehaviour.h): its place, lane and distance along it filled in.
	 *  False where there is none. */
	bool ChooseStoppingPlace(FDreamCityStopAtRule& Rule, FDreamCityRandom& Random) const;

	/** The lanes along a district, by name, and those starting within Margin of one of them; empty where there is no such
	 *  district. Worked out once for each. */
	const TBitArray<>& GetLanesWithin(FName District, float Margin);

	/** How far a vehicle goes at most, and at least, in a straight line. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Trips", meta = (Units = "cm", ClampMin = "0"))
	float TripDistance = 150000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Trips", meta = (Units = "cm", ClampMin = "0"))
	float MinTripDistance = 10000.0f;

	/** Come where it was going, a vehicle parks in a free spot this near, where no player is near; else it drives on until no
	 *  player sees it, and goes. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Trips", meta = (Units = "cm", ClampMin = "0"))
	float ParkReach = 6000.0f;

	/** Of the city's parking spots, the share a car stands parked in; which ones, and what car, the seed says. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Parked", meta = (ClampMin = "0", ClampMax = "1"))
	float ParkedShare = 0.6f;

	/** Within ActorRadius of a player at most this many parked cars are actors, the nearest; standing, they push what they
	 *  meet and are not pushed, until something moving hits one, or a player takes it: a body from then on. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Parked", meta = (ClampMin = "0"))
	int32 MaxParkedActors = 30;

	/** What comes up against a parked car faster than this makes it a body. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Parked", meta = (Units = "cm/s", ClampMin = "0"))
	float UnparkSpeed = 100.0f;

	/** How long a car takes to slide into a spot by the road from beside it, or out of one, where a player sees it, s
	 *  (Traffic.md, Parking). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Parked", meta = (Units = "s", ClampMin = "0.1"))
	float SlideTime = 3.0f;

	/**
	 * The vehicle of Number parks in a free spot by the road within ParkReach of Where, on its way: it signals, pulls over
	 * beside it and slides in, a parked car from then on -- where a player sees it as where none does. False where there is
	 * no such spot, or no such vehicle.
	 */
	UFUNCTION(BlueprintCallable, Category = "Dream City")
	bool ParkVehicle(int32 Number, FVector Where);

	/** The car parked in a spot, by its index in the city's parking, drives off: once the lane beside it has room -- whoever comes
	 *  behind able to stop short of it -- it slides out beside it, signalling, the lane's traffic stopping for it, and goes back
	 *  into it once there is room. False where none stands there, or its spot is by no lane. */
	UFUNCTION(BlueprintCallable, Category = "Dream City")
	bool LeaveSpot(int32 Spot);

	/** Whether a car slides into or out of a spot now; and where the car parked in it stands as it does, or stands. */
	bool IsSliding(int32 Spot) const
	{
		return Slides.Contains(Spot);
	}
	FTransform ParkedFrameOf(int32 Spot) const;

	/** The lane by each spot -- INDEX_NONE where none goes its way beside it -- and how far along it its middle is, cm. */
	int32 GetSpotLane(int32 Spot) const
	{
		return SpotLanes.IsValidIndex(Spot) ? SpotLanes[Spot] : INDEX_NONE;
	}
	double GetSpotAlong(int32 Spot) const
	{
		return SpotAlongs.IsValidIndex(Spot) ? SpotAlongs[Spot] : 0.0;
	}

	/** How many parked cars stand where the players are: drawn, or actors. */
	UFUNCTION(BlueprintCallable, Category = "Dream City")
	int32 NumParked() const;

	/** How many parked cars are actors. */
	UFUNCTION(BlueprintCallable, Category = "Dream City")
	int32 NumParkedActors() const;

	/** How many vehicles there are. */
	UFUNCTION(BlueprintCallable, Category = "Dream City")
	int32 NumVehicles() const;

	/** How many vehicles have faded from sight in a fade-out and are gone (UDreamCityDirectionSubsystem::FadeOut), and how many
	 *  fade now. */
	int32 GetFadedAway() const
	{
		return FadedAway;
	}

	int32 NumFading() const
	{
		return Fading.Num();
	}

	/** Whether it slows vehicles near a stimulus now (Life.md, Reactions). */
	bool IsSlowing() const
	{
		return bSlowing;
	}
	/** How many of the traffic's actors are what Mode says; Stored, how many are put away. */
	UFUNCTION(BlueprintCallable, Category = "Dream City")
	int32 NumActors(EDreamCityVehicleMode Mode) const;

	/** The traffic's vehicle actor nearest Location, no further than Radius, that no player has taken; null when none. */
	UFUNCTION(BlueprintCallable, Category = "Dream City")
	AActor* FindVehicleNear(FVector Location, float Radius) const;

	/**
	 * Takes a vehicle from the traffic for a player: it is a body in the physics scene from now on, the traffic drives it no
	 * more and never puts it away, and stops behind it while it is in a lane. False when it is not one of the traffic's.
	 */
	UFUNCTION(BlueprintCallable, Category = "Dream City")
	bool TakeVehicle(AActor* Vehicle);

	/** Gives back a vehicle taken: left where it is, the traffic takes up its lane with it once it stands still, or puts it
	 *  away where no player sees it. */
	UFUNCTION(BlueprintCallable, Category = "Dream City")
	void ReleaseVehicle(AActor* Vehicle);

	/** The actor a vehicle is, by its slot in the traffic, and what it is; null and Stored when it is drawn. */
	AActor* GetVehicleActor(int32 Slot) const;
	EDreamCityVehicleMode GetVehicleMode(int32 Slot) const;

	/** The car parked in a spot, by its index in the city's parking, when it is an actor; null otherwise. Whether a car
	 *  stands there at all, drawn or an actor. */
	AActor* GetParkedActor(int32 Spot) const;
	bool IsParked(int32 Spot) const;

	/** The look a vehicle is drawn with (DreamCityVehicleLook.h): its paint from its identity -- a palette's, or its livery --
	 *  its position lights on and its headlights with the night, its brake lights and turn signals as the traffic has them on
	 *  (FDreamCityVehicle::Lamps); none where none lives, or of a kind that carries none. */
	DreamCity::Traffic::FDreamCityVehicleLook GetVehicleLook(int32 Slot) const;

	/** How many times a vehicle's look was written again for its lamps alone -- an instance's or an actor's, only when they
	 *  changed. */
	int32 GetLampWrites() const { return LampWrites; }

	/** The look the car parked in a spot is drawn with: its paint from its spot, no light on; none where none stands, or of a
	 *  kind that carries none. */
	DreamCity::Traffic::FDreamCityVehicleLook GetParkedLook(int32 Spot) const;

	/** The kind and the instance of it a vehicle, or the car parked in a spot, is drawn as; false where it is an actor, or not
	 *  drawn. */
	bool GetDrawnInstance(int32 Slot, int32& OutKind, int32& OutInstance) const;
	bool GetParkedInstance(int32 Spot, int32& OutKind, int32& OutInstance) const;

	/** Throws the traffic away; it is made again, filled round the players at once, on the next tick. */
	UFUNCTION(BlueprintCallable, Category = "Dream City")
	void Restart();

	/** Points of view to keep the traffic round instead of the players': a camera with no player, or a test. */
	void SetViewers(TArray<FDreamCityViewer> InViewers);
	void ClearViewers();

	/** What else is in the lanes, for the traffic to stop behind, until told again: people on a crossing, say. */
	void SetOtherObstacles(TArray<FDreamCityObstacle> InObstacles);

	/**
	 * Roads closed to the traffic (Traffic.md, Roads closed), by who closes them, until it says again: each a road of the
	 * city by its sub-edge (FDreamCityLane::SubEdge), its lanes both ways and the movements onto them. Every source's
	 * together, and with them the closed blockades (bRouteRoundBlockades): no vehicle's way goes into them, each whose way
	 * did finds another, one that has none goes nowhere in particular; one on them already drives off. None, cleared.
	 */
	void SetClosedRoads(const UObject* Source, TArray<FDreamCityId> SubEdges);

	/** What each source closes (SetClosedRoads), together, by sub-edge. */
	TArray<FDreamCityId> GetClosedRoads() const;

	/** The traffic's vehicles that are actors, and those it let go of or a player took: where each is, its size, how fast
	 *  it goes. */
	void GetMovers(TArray<FDreamCityMover>& Out) const;

	/** The baked city its vehicles drive: City, or the city actor's this is on. */
	UDreamCityData* GetCity() const
	{
		return SourceCity();
	}

	/** Who answers for its vehicles where they decide -- which way at a junction -- from the next decision on
	 *  (DreamCityTrafficPolicy.h); none puts back the traffic's own. Kept when the traffic is made again. */
	void SetPolicy(TSharedPtr<IDreamCityTrafficPolicy> InPolicy);

	/** The traffic as numbers; null until it is made. */
	/**
	 * A place for a vehicle at From to drive to, of the city's (FDreamCityPlaces): the way into the lot whose story is Story,
	 * where Story is given; else one of the nearest few for Goal -- a lot's use or a place's tag -- within MaxDistance, drawn
	 * from Random. INDEX_NONE for none, or none reached by road.
	 */
	int32 ChoosePlace(FName Goal, FName Story, const FVector& From, FDreamCityRandom& Random, double MaxDistance) const;

	virtual bool DescribeAgent(const AActor& Actor, TArray<FString>& OutLines, TArray<FVector>& OutWay) const override;
	virtual FInstancedStruct CaptureAgents() const override;
	virtual void RestoreAgents(const FInstancedStruct& State) override;

	/** The city's places, as the traffic was made; null before. */
	const FDreamCityPlaces* GetPlaces() const
	{
		return Places.Get();
	}

	const FDreamCityVehicleSim* GetSim() const
	{
		return Sim.Get();
	}

	/** The buses and trams running the city's lines, line by line, as the traffic was made. */
	const TArray<FDreamCityLineVehicle>& GetLineVehicles() const
	{
		return LineVehicles;
	}

	/** Whether one of the city's lines stops at the stop of identity Stop (FDreamCityLineStop::Id). */
	bool ServesStop(const FDreamCityId& Stop) const;

	/**
	 * Someone of From -- a crowd, an IDreamCityRiders -- of its Kind, Who where they are someone, getting on the bus or tram that
	 * stands at the stop of identity Stop now with room aboard: to Off, another stop of its line by its index, or, where Off is
	 * none or that stop itself, one drawn from Draw, where they are taken back (IDreamCityRiders::TakeBack). False where
	 * nothing stands there with room.
	 */
	bool Board(UObject* From, int32 Kind, FName Who, const FDreamCityId& Stop, uint64 Draw, int32 Off = INDEX_NONE);

	/** Whether a bus or tram stands at the stop of identity Stop now with room aboard: what Board would get someone on. */
	bool HasRoomAt(const FDreamCityId& Stop) const
	{
		return VehicleWithRoomAt(Stop) != INDEX_NONE;
	}

	/** How many have got off a bus or tram since the traffic was made. */
	int32 NumCarried() const
	{
		return Carried;
	}

	/** The vehicle of Number, as its behaviours last ran; null when it is gone, or behaviours do not run. */
	const FDreamCityVehicle* FindVehicle(int32 Number) const;

	/** The rank of the class of a track's road: a lane's road's, a movement's the lane it comes from's. */
	int32 GetRoadRank(int32 Track) const;

	virtual EDreamCityAgentKind GetAgentKind() const override
	{
		return EDreamCityAgentKind::Vehicle;
	}

	virtual UDreamCityData* GetAgentsCity() const override
	{
		return SourceCity();
	}

	virtual bool SendToAgent(int32 Number, FGameplayTag Tag, FConstStructView Payload) override;
	virtual void SendToAll(FGameplayTag Tag, FConstStructView Payload) override;

	virtual const FDreamCityBrains* GetBrains() const override
	{
		return &Brains;
	}

	/** How many times the traffic was made: once at first, and again for every bake of the city and every restart. */
	int32 GetTimesMade() const
	{
		return TimesMade;
	}

	/** The instances each kind of vehicle is drawn with, by kind. */
	const TArray<TObjectPtr<UInstancedStaticMeshComponent>>& GetMeshes() const
	{
		return Meshes;
	}

	/** The city's traffic lights the traffic lights the lamps of; and the lamps lit, green, yellow and red, an instance of each
	 *  per head, by head: the one a head shows where it is, the others hidden. Empty without bSignalLamps, or lights. */
	const TArray<FDreamCitySignalHead>& GetSignalHeads() const
	{
		return SignalHeads;
	}

	const TArray<TObjectPtr<UInstancedStaticMeshComponent>>& GetSignalLamps() const
	{
		return LampMeshes;
	}

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void OnRegister() override;
	virtual void OnUnregister() override;

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
#endif

private:
	/** The line vehicle standing at the stop of identity Stop now with room aboard; INDEX_NONE for none. */
	int32 VehicleWithRoomAt(const FDreamCityId& Stop) const;

	UDreamCityData* SourceCity() const;

	/** Makes the traffic for the city as it is now. False when there is no city, or it has no lanes. */
	bool Prepare();

	/** The settings the traffic runs by, as the component says. */
	FDreamCityTrafficSettings MakeSettings(const UDreamCityData& Data) const;

	/** Puts every vehicle's instance where it stands, Alpha of the way into the next step. */
	void Draw(double Alpha);

	/** Finds the city's traffic lights and makes their lamps, all hidden; and lights each head's lamp for what it shows now,
	 *  where that changed. */
	void PrepareSignals(const UDreamCityData& Data);
	void DrawSignals();

	void Discard();

	/** Bodies tell the traffic where they are along their way; one that lost it is let go. */
	void SyncBodies();

	/** What is in the lanes besides the traffic: the players, and the bodies the traffic let go of or a player took. */
	TArray<FDreamCityObstacle> GatherObstacles() const;

	/** What stands in the way in its lanes as the world's agents say (UDreamCityAgentsSubsystem::GetBlockers): each lane a blocker lies
	 *  across, as long as it lies along it; made again as they change. */
	const TArray<FDreamCityObstacle>& BlockerObstacles(const class UDreamCityAgentsSubsystem* Agents);
	TArray<FDreamCityObstacle> Blocked;
	int32 BlockedRevision = INDEX_NONE;
	const FDreamCityVehicleSim* BlockedSim = nullptr;

	/** Where each lane of a road crosses a rail line on the ground, the line a closed crossing holds it at: the crossing, the
	 *  lane, how far along it the line is, and how thick, cm. */
	struct FCrossingStop
	{
		int32 Crossing = INDEX_NONE;
		int32 Track = INDEX_NONE;
		double Distance = 0.0;
		double Length = 0.0;
	};
	TArray<FCrossingStop> CrossingStops;

	/** The level crossings the trains have closed, as obstacles in the lanes that cross them. */
	TArray<FDreamCityObstacle> CrossingObstacles() const;

	/** Each vehicle made what its tier says: drawn, an actor, a body. */
	void UpdateTiers(TConstArrayView<FDreamCityViewer> Viewers);

	/** Actors put where the traffic has them, Alpha of the way into the next step. */
	void PlaceNear(double Alpha);

	/** Bodies told how to drive along their way, for a step of the traffic's. */
	void DriveBodies();

	/** Bodies let go of: back into a lane once they stand still, or put away where no player sees them. A step's worth. */
	void TendLoose(TConstArrayView<FDreamCityViewer> Viewers);

	/** Which spots a car stands parked in, and what car, from the seed. */
	void PrepareParked(const UDreamCityData& Data);

	/** Parked cars near the players made actors, within their budget, and put away beyond; one something moving touches
	 *  is a body. */
	void TendParked(TConstArrayView<FDreamCityViewer> Viewers);

	/** A parked car made a body: let go of, its handbrake on, or a player's. Its spot stands empty from then on. */
	void Unpark(int32 Spot, bool bTaken);

	/** An actor of a kind, put away before or made now; null when the kind's class is no traffic vehicle. */
	AActor* Acquire(int32 Kind);
	void Store(AActor* Actor, int32 Kind);

	/** Lets go of a slot's body: the traffic drives it no more. Stuck, up against what the traffic does not know of, it is not
	 *  taken up again. */
	void Lose(int32 Slot, bool bStuck = false);

	/** The pawns the local players control that collide: one that collides with nothing the traffic goes through. */
	TArray<APawn*> PlayerPawns() const;

	/** The frame the traffic places a vehicle in -- its middle on the road, facing its way -- of an actor. */
	static FTransform GroundOf(const AActor& Actor);

	/** Whether there is ground to stand on -- static or moving, not a vehicle -- under a place on the road, its own body aside. */
	bool HasGroundUnder(const FVector& Place, const AActor* Itself) const;

	UFUNCTION()
	void OnVehicleHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComponent, FVector NormalImpulse, const FHitResult& Hit);

	/** The instances there are, all taken away. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> Meshes;

	/** The traffic lights, the lamps lit -- green, yellow, red -- and what each head shows, as last drawn. */
	TArray<FDreamCitySignalHead> SignalHeads;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> LampMeshes;

	TArray<EDreamCitySignal> SignalsShown;
	bool bKeepRight = true;

	TUniquePtr<FDreamCityVehicleSim> Sim;
	TSharedPtr<IDreamCityTrafficPolicy> Policy;
	int32 TimesMade = 0;
	FDreamCityFixedStep Clock;
	bool bPopulated = false;

	/** The city and revision the traffic was made for. */
	TWeakObjectPtr<UDreamCityData> PreparedCity;
	int32 PreparedRevision = INDEX_NONE;

	/** The round of the city's clock the traffic was made in. */
	int32 PreparedRound = INDEX_NONE;

	/** The jump of the city's time last caught up with (FDreamCityTimeJump::Serial). */
	int32 SeenJump = 0;

	/** Tells the city's agents what happened. */
	void Tell(const FGameplayTag& Tag, AActor* Actor, AActor* Other, double Speed) const;

	/** Whether any vehicle has a behaviour; the behaviour a kind of vehicle runs, null when none. */
	bool HasBehaviours() const;
	const FStateTreeReference* BehaviourOf(int32 Kind) const;

	/** The traffic asks the vehicles' behaviours where they decide, the game's policy -- or its own -- where they do not. */
	void InstallPolicy();

	/** Runs the vehicles' behaviours that are to run this step, made for vehicles that came, ended for those that went; and
	 *  tells the traffic what their rules say. */
	void Think(TConstArrayView<FDreamCityViewer> Viewers);

	/** A vehicle as its behaviour sees it, by its slot. */
	FDreamCityAgent AgentOf(int32 Slot, const FDreamCityVehicle& Vehicle) const;
	AActor* ActorOf(int32 Slot, const FDreamCityVehicle& Vehicle) const;

	/** A vehicle's behaviour, started when it has none yet: one just made, choosing its way. */
	FDreamCityBrain* BrainFor(const FDreamCityVehicle& Vehicle);

	/** The movement a vehicle's behaviour takes, by its index in the choice; INDEX_NONE where it leaves it to the traffic. */
	int32 ChooseTurnByBehaviour(const FDreamCityVehicleSim& Traffic, const FDreamCityTurnChoice& Choice, FDreamCityRandom& Random);

public:
	/** Which of Choice's movements a turn rule takes, by its index, with what the traffic knows of its roads: Sweep by when its
	 *  sweepers last went along each lane, Within by the districts along them, MinRank by their roads' ranks; any other mode as
	 *  DreamCity::Traffic::ChooseTurn has it. */
	int32 ChooseTurnByRule(const FDreamCityTurnChoice& Choice, FDreamCityRandom& Random, const FDreamCityTurnRule& Rule);

private:
	/** When a sweeper last turned onto each lane, the sim's time; below 0 never. And the lanes along each district or within
	 *  some way of it, by the district's name and that way, worked out as first asked. */
	TArray<double> SweptAt;
	TMap<TPair<FName, int32>, TBitArray<>> LanesWithin;

	/** Each kind's duty and zone, the library's behaviours for the duties of kinds that have none of their own, and the density
	 *  rules of the duties by the hour (bDutyDensity), as the traffic was made. */
	TArray<EDreamCityDuty> KindDuties;
	TArray<FName> KindZones;
	UPROPERTY(Transient)
	TArray<FStateTreeReference> DutyBehaviours;
	TArray<FDreamCityDensityRule> DutyRules;

	/** The rules of how many come where and when: DensityRules, and the duties'. */
	TArray<FDreamCityDensityRule> AllDensityRules() const;

	/** Where each vehicle sent was sent: the lane and how far along it, how long it stands there, and whether it has stood. */
	struct FCall
	{
		int32 Track = INDEX_NONE;
		double Distance = 0.0;
		double Dwell = 0.0;
		bool bStood = false;
	};
	TMap<uint32, FCall> Calls;

	/** How many lanes each sweeper has swept. */
	TMap<uint32, int32> Swept;

	/** Of each vehicle on duty, as last seen: its siren on, standing pulled over, and when it was last heard near the players. */
	struct FOnDuty
	{
		bool bSiren = false;
		bool bStanding = false;
		double HeardAt = -1.0e9;
	};
	TMap<uint32, FOnDuty> OnDuty;

	/** When an emergency vehicle next comes by of its own, the sim's time; and those to be sent to crashes, when and where. */
	double NextEmergency = -1.0;
	TArray<TPair<double, FVector>> CrashCalls;
	uint64 DutySeed = 0;
	uint32 Dispatched = 0;

	/** A step's worth of duties: sirens told on and off and heard about, standing at a door told, sent vehicles done, patrols
	 *  kept as many as their types say, emergency vehicles sent of their own and to crashes. After the behaviours. */
	void TendDuties(TConstArrayView<FDreamCityViewer> Viewers);

	/** A vehicle of Kind made where no player sees it, on a lane of Lanes -- any where empty -- between Near and Far of From,
	 *  with a way to Toward where that is a track; null handle where there is none. */
	FDreamCityAgentHandle AddUnseen(int32 Kind, const FVector& From, double Near, double Far, const TBitArray<>* Lanes, int32 Toward, TConstArrayView<FDreamCityViewer> Viewers,
		FDreamCityRandom& Random);

	/** What happens to the city's agents: what happens to a vehicle near the players its behaviour hears. */
	void HearEvent(const FDreamCityAgentEvent& Event);

	/** Where a vehicle is going: by its behaviour's rule, or a trip of the traffic's own. */
	struct FTrip
	{
		int32 Place = INDEX_NONE;
		bool bByBehaviour = false;
		bool bPark = true;
		bool bTold = false;
		int32 Leg = 0;

		/** To where a Stop At pulls it over, not a place: done with as it comes. */
		bool bStop = false;
	};

	/** Newcomers sent on their trips, and those come where they were going parked, or left to go. After each step's
	 *  behaviours. */
	void TendTrips(TConstArrayView<FDreamCityViewer> Viewers);

	/** The lines' vehicles, LineKinds[L] the kind of line L's: each line's spread evenly round it, from its first stop on,
	 *  each on its way to the next stop. As the traffic is made. */
	void PlaceLines(const UDreamCityData& Data, TConstArrayView<int32> LineKinds);

	/** Each line's vehicles standing at the stops they come to, StopDwell, and going on to the next; one gone, made again at
	 *  the start of its way where no player sees it. After each step. */
	void TendLines(TConstArrayView<FDreamCityViewer> Viewers);

	/** Sends a line's vehicle from the stop it stands at along its way to the next. */
	void SendOn(FDreamCityLineVehicle& Vehicle);

	TArray<FDreamCityLineVehicle> LineVehicles;

	/** Each line's stop, by its identity: the line and the stop, by their indices. */
	TMap<FDreamCityId, TPair<int32, int32>> StopsById;

	/** The riders taken so far, and those let off. */
	int32 NextRider = 0;
	int32 Carried = 0;

	/** Sends a vehicle on a trip of the traffic's own, as the hour says; false where there is nowhere to go. */
	bool SendSomewhere(const FDreamCityAgentHandle& Handle, const FDreamCityVehicle& Vehicle, FTrip& Trip);

	/** Parks a vehicle in a free spot within ParkReach of Where, where no player is within ActorRadius of it; false where it
	 *  cannot. */
	bool Park(const FDreamCityAgentHandle& Handle, const FVector& Where, TConstArrayView<FDreamCityViewer> Viewers);

	/** Whether a vehicle's behaviour leaves where it goes to the traffic. */
	bool LeavesTheWay(const FDreamCityVehicle& Vehicle) const;

	/** What a save gave back, for the traffic as it is made next. */
	TOptional<FDreamCityTrafficSaved> Restoring;

	/** Writes what moves to Ar, as it is; or, the traffic just made, takes it back from one: false, and the traffic as it was
	 *  made, where it was written for other roads or lines, or any of it is amiss. */
	bool SerializeMoving(FArchive& Ar);

	/** What the density rules make of the ways, as the hour last had them: which rules held; and the hour it was worked out for
	 *  as the tide goes on, its working out ahead. */
	TArray<int32> DensityHeld;
	bool bDensityMade = false;
	double DensityHour = -1.0;
	UE::Tasks::TTask<FDreamCityDensity> DensityTask;
	bool bDensityTask = false;

	/** The use of the lots beside each parking spot, for how full it is by the hour; and the hour the spots no player is near were
	 *  dealt for. */
	TArray<FName> SpotUses;
	double ParkedHour = -1.0;

	/** The hour of the city's clock: noon where the world has none. */
	double HourNow() const;

	/** The share of a spot taken at Hour (bLifeParking), and the spots no player is near dealt again for it. */
	float ParkedShareAt(int32 Spot, double Hour) const;
	void TendParkedHours();

	/** The lanes within SlowReach of a stimulus that scares, or makes panic -- the vehicles there no faster than SlowSpeed
	 *  until it is over (Life.md, Reactions) -- worked out again every half a second while there are any. */
	void TendSlowSpans();
	double SlowAt = -1.0;
	bool bSlowing = false;

	/** The stimuli's incidents not taken as they came, while the world had the traffic take none (Life.md, Profiles): never taken. */
	TSet<int32> Untaken;

	/** The vehicles in a fade-out that has them fade (FDreamCityFadeOut::bVehiclesToo), by number: since when, by the traffic's clock,
	 *  and for how long; and how many faded and are gone. */
	TMap<uint32, TPair<double, double>> Fading;
	int32 FadedAway = 0;
	void TendFades();

	/** The lanes the closed blockades cross, told the vehicles each time the regions change: as shut (bTrafficReachOnly), and
	 *  closed with the roads closed (bRouteRoundBlockades, SetClosedRoads). */
	void TendShut();
	uint32 ShutVersion = 0;
	const void* ShutState = nullptr;
	bool bShutTold = false;

	/** The roads each source closes (SetClosedRoads), by its key. */
	TMap<TObjectKey<UObject>, TArray<FDreamCityId>> ClosedRoads;

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Reactions", meta = (Units = "cm", ClampMin = "0"))
	float SlowReach = 4000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Reactions", meta = (Units = "km/h", ClampMin = "1"))
	float SlowSpeed = 20.0f;

private:

	/** The density rules that hold now, told to the traffic as they change. */
	void TendDensity();

	/** The trips, by vehicles' Numbers; the first Number not yet seen; and what trips are drawn from. */
	TMap<uint32, FTrip> TripsByNumber;
	uint32 NextToSend = 0;
	uint64 TripSeed = 0;
	TSharedPtr<const FDreamCityPlaces> Places;

	/** The vehicles' behaviours. */
	UPROPERTY(Transient)
	FDreamCityBrains Brains;

	/** Each kind's index among Vehicles; INDEX_NONE for the box the traffic makes when it names none. */
	TArray<int32> KindTypes;

	/** Each track's road's rank. */
	TArray<int32> TrackRanks;

	/** Each vehicle's slot, by its Number, as the behaviours last ran; and those whose behaviour would not start. */
	TMap<int32, int32> SlotsByNumber;
	TSet<int32> Unstarted;

	/** Steps the behaviours have run at. */
	int64 ThinkSteps = 0;

	/** Telling what the behaviours told: none of it is sent back to them. */
	bool bFlushing = false;

	FDelegateHandle Hearing;

	/** The name its vehicles stir the fallen leaves by (DreamCity::Leaves::AddStirSource). */
	FName StirName;

	/** How each kind's mesh is put on a vehicle's place: moved and scaled to stand its bounds on the road, centred. */
	TArray<FTransform> MeshPlacements;

	/** Each slot's instance: the vehicle it was drawn for, by number, and its kind and instance. */
	struct FDrawn
	{
		uint32 Number = MAX_uint32;
		int32 Kind = INDEX_NONE;
		int32 Instance = INDEX_NONE;

		/** The lamps its instance was last given. */
		uint16 Lamps = 0;
	};
	TArray<FDrawn> Drawn;

	/** Instances not drawing anything, by kind: hidden, to be used again. */
	TArray<TArray<int32>> Spare;

	/** Where each kind's instances stand, as last drawn, by instance. */
	TArray<TArray<FTransform>> Placed;

	/** What each kind's instances were last sent as: only what changed is sent again. */
	TArray<TArray<FTransform>> Sent;

	/** Each kind's mesh, size -- length, width, height -- and actor class. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMesh>> KindMeshes;
	TArray<FVector> KindSizes;
	TArray<TSubclassOf<AActor>> KindClasses;

	/** Each kind's palette, its own or the traffic's, and whether it keeps its livery instead; and whether it carries the look at
	 *  all (EDreamCityVehicleLookRule). */
	TArray<TArray<FDreamCityVehiclePaint>> KindPalettes;
	TArray<bool> KindLiveries;
	TArray<bool> KindLooks;

	/** The look each kind's instances should carry, by instance, and what they were last sent with: only what changed is sent. */
	TArray<TArray<DreamCity::Traffic::FDreamCityVehicleLook>> Looks;
	TArray<TArray<DreamCity::Traffic::FDreamCityVehicleLook>> SentLooks;

	/** What a vehicle's paint is drawn from, with its Number; and the paint a car that took up a lane again as another vehicle
	 *  kept, by the Number it took. */
	uint64 PaintSeed = 0;
	TMap<uint32, DreamCity::Traffic::FDreamCityVehicleLook> PaintKept;

	/** Each parking spot's car's look, from the spot. */
	TArray<DreamCity::Traffic::FDreamCityVehicleLook> SpotLooks;

	/** Whether the traffic's headlights are on, as the city's night last had it (UDreamCityShownSubsystem::IsNight); and that
	 *  they changed, for the actors to be given them. */
	bool bHeadlights = false;
	bool bHeadlightsChanged = false;

	/** Turns the headlights on or off with the night; true when it did. */
	bool TendHeadlights();

	/** The look of the traffic's vehicle Number, of Kind, its Lamps (FDreamCityVehicle::Lamps) on: none where its kind carries none. */
	DreamCity::Traffic::FDreamCityVehicleLook LookOf(uint32 Number, int32 Kind, uint16 Lamps = 0) const;

	/** How many times a vehicle's look was written again for its lamps alone: an instance's or an actor's whose lamps changed. */
	int32 LampWrites = 0;

	/** Whether vehicles of Kind carry the look (EDreamCityVehicleLookRule); and an actor of Kind given Look, where they do. */
	bool CarriesLook(int32 Kind) const;
	void ApplyLook(AActor& Actor, int32 Kind, const DreamCity::Traffic::FDreamCityVehicleLook& Look) const;

	/** A body the traffic lets go of, none taking it, its hazard lights on: both turn signals, over the look it had. */
	void ShowHazards(AActor& Actor, int32 Kind) const;

	/** Each slot's actor: the vehicle it is for, by number, and what it is. */
	struct FNear
	{
		uint32 Number = MAX_uint32;
		int32 Kind = 0;
		TWeakObjectPtr<AActor> Actor;
		EDreamCityVehicleMode Mode = EDreamCityVehicleMode::Stored;

		/** Until when, in the traffic's time, it stays a body whatever its distance; and until when it crashes no more. */
		double ForcedUntil = -1.0;
		double CrashedUntil = -1.0;

		FDreamCityPID Speed;

		/** The lamps its actor was last given. */
		uint16 Lamps = 0;

		/** Seconds its body has been told to go on and gone nowhere. */
		double Pressed = 0.0;

		/** Seconds its body has been told to go on and only crawled. */
		double Crawled = 0.0;

		/** The throttle its body was last given. */
		float Throttle = 0.0f;

		/** The speed a bend held its body to, cm/s, and until when in the traffic's time: until all of it is round, not its
		 *  front alone. */
		double BendHeld = 0.0;
		double BendHeldUntil = -1.0;
	};
	TArray<FNear> Near;

	/** Bodies the traffic let go of, or a player took. */
	struct FLoose
	{
		TWeakObjectPtr<AActor> Actor;
		int32 Kind = 0;

		/** Seconds it has stood still. */
		double Settled = 0.0;

		bool bTaken = false;

		/** Let go of up against what the traffic does not know of: not taken up again. */
		bool bStuck = false;
	};
	TArray<FLoose> Loose;

	/** Actors put away, by kind. */
	TArray<TArray<TWeakObjectPtr<AActor>>> Pool;

	/** Every actor the traffic made. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<AActor>> MadeActors;

	TOptional<TArray<FDreamCityViewer>> GivenViewers;
	TArray<FDreamCityObstacle> OtherObstacles;

	/** Each parking spot's car, by spot: its kind, or INDEX_NONE where none stands; whether it went; its actor and instance. */
	struct FParked
	{
		int32 Kind = INDEX_NONE;
		bool bGone = false;
		TWeakObjectPtr<AActor> Actor;
		int32 Instance = INDEX_NONE;

		/** Kept for a car coming to park in it. */
		bool bComing = false;
	};

	/** The lane by each spot and how far along it its middle is, as the traffic was made (ParkVehicle, LeaveSpot). */
	TArray<int32> SpotLanes;
	TArray<double> SpotAlongs;

	/** A car sliding into a spot or out of it: where it stands beside its lane, since when, the sim's time, and which way. */
	struct FSlide
	{
		FTransform Lane;
		double Start = 0.0;
		bool bIn = true;
	};
	TMap<int32, FSlide> Slides;

	/** Spots whose cars are to leave as soon as the lane beside them has room; starting one's slide out. */
	TSet<int32> Leaving;
	void StartLeaving(int32 Spot);

	/** The cars sliding out of their spots, as obstacles where they come out onto their lanes. */
	TArray<FDreamCityObstacle> SlideObstacles() const;

	/** Vehicles on their way to park in a spot: who, and the spot. */
	TMap<uint32, int32> Parkings;

	/** Where a vehicle of Kind stands pulled over beside a spot's lane at its middle, as the traffic draws it. */
	FTransform BesideSpot(int32 Spot, int32 Kind) const;

	/** A step's worth of parking where the players are: those come to stand beside their spot sliding in, those slid out put
	 *  back on the road, and the lamps of those sliding. */
	void TendSlides();
	TArray<FParked> Parked;

	/** Where a car parked in each spot stands, as the traffic places a vehicle. */
	TArray<FTransform> SpotFrames;

	/** The spots by cell of the ground, and those with a car within SpawnRadius of a player, as last gathered. */
	TMap<FIntPoint, TArray<int32>> SpotCells;
	TArray<int32> ParkedNear;
	TArray<FVector> ParkedGatheredAt;

	/** Parked cars that are actors, by actor. */
	TMap<TWeakObjectPtr<AActor>, int32> ParkedActors;
};
