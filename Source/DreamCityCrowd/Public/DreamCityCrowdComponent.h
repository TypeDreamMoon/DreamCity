// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "DreamCityAgents.h"
#include "DreamCityAgentsState.h"
#include "DreamCityBehaviour.h"
#include "DreamCityCrowdPerson.h"
#include "DreamCityCrowdSim.h"
#include "DreamCityDirection.h"
#include "DreamCityDoorLocks.h"
#include "DreamCityNoWays.h"
#include "DreamCityOccupancy.h"
#include "DreamCityLife.h"
#include "DreamCityShop.h"
#include "DreamCityStimuli.h"
#include "DreamCityPlaces.h"
#include "DreamCityRiders.h"
#include "DreamCitySpotUser.h"
#include "GameplayTagContainer.h"
#include "StateTreeReference.h"
#include "Tasks/Task.h"
#include "DreamCityCrowdComponent.generated.h"

struct FDreamCityBoardRule;

class APawn;
class FDreamCityRandom;
class FDreamCityLaneGraph;
class UDreamCityData;
class UDreamCityInteractionSubsystem;
class UDreamCityTrafficComponent;
struct FDreamCityObstacle;
enum class EDreamCityWalkPlace : uint8;
class UInstancedStaticMeshComponent;
class UStaticMesh;
class USkeletalMesh;
class UPhysicsAsset;
class UAnimSequenceBase;
class UDataAsset;
class UDreamCityCast;
class UDreamCitySpotComponent;

/** The point someone uses someone of a crowd holds, as their behaviour reads it (UDreamCityCrowdComponent::DescribeHeldSpot). */
struct FDreamCityHeldSpot
{
	FName Kind;
	FVector Location = FVector::ZeroVector;
	bool bInUse = false;
	bool bThere = false;
	TArray<FString> Tags;
};

/** A kind of person the crowd is made of. */
USTRUCT(BlueprintType)
struct DREAMCITYCROWD_API FDreamCityPersonType
{
	GENERATED_BODY()

	/**
	 * What they look like far off: one mesh, facing +X, standing on the bottom of its bounds; its width is the room they
	 * take. Drawn by instances, each with six custom data floats -- how far they have walked, cm; how fast they walk, cm/s,
	 * 0 sitting, leaning or lying; and how they are, 0 walking or standing, 1 sitting, 2 leaning, 3 lying (4 to 6 and 8 on
	 * kept for other ways of being); then whitened, faded and dropping frames, a game's (Life.md, Profiles) -- for a material that animates the mesh in step with them. At a point someone uses,
	 * sitting, leaning or lying, an instance stands at the point, the point's reference its origin: a material's frame of
	 * that pose is the body so, its root there. A material that says it has fewer pose frames than that -- its scalar Poses,
	 * as a baked walk's does -- has the mesh made to look so: a little lower sat, laid flat lying.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	TObjectPtr<UStaticMesh> Mesh;

	/** How often they come among the others. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City", meta = (ClampMin = "0"))
	float Weight = 1.0f;

	/** What they are near the players: an actor that is an IDreamCityCrowdPerson. Unset, a Dream City Person wearing Mesh. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City", meta = (MustImplement = "/Script/DreamCityCrowd.DreamCityCrowdPerson"))
	TSubclassOf<AActor> Actor;

	/** What each of them does -- a person's StateTree, with what its parameters are for this type -- over the crowd's
	 *  Behaviour. Unset, the crowd's. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City", meta = (Schema = "/Script/DreamCityCrowd.DreamCityPersonSchema"))
	FStateTreeReference Behaviour;

	/** What they are called, for what is said of them: a population's variant's id. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Body")
	FName Name;

	/** Their skinned body near the players, which a Dream City Person wears: walking by WalkAnimation and IdleAnimation,
	 *  limp by PhysicsAsset. Unset, the person's own; each of the others unset, the person's, or the body's own. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Body")
	TObjectPtr<USkeletalMesh> Body;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Body")
	TObjectPtr<UPhysicsAsset> PhysicsAsset;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Body")
	TObjectPtr<UAnimSequenceBase> WalkAnimation;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Body")
	TObjectPtr<UAnimSequenceBase> IdleAnimation;

	/** How they are at each kind of point someone uses, near the players: sat on a seat, leaning, lying, by an animation each.
	 *  At a kind of point none is given for they stand by it, holding it all the same (DCI1007). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Body")
	TArray<FDreamCityPersonPose> Poses;

	/** What they carry open in the rain, at which socket of their body, and what they play under it near the players (the
	 *  crowd's Umbrella): each unset, the crowd's. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Rain")
	TObjectPtr<UStaticMesh> Umbrella;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Rain")
	FName UmbrellaSocket;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Rain")
	TObjectPtr<UAnimSequenceBase> UmbrellaPose;
};

/** Where someone of the cast was, kept over a save: in a place (FDreamCityPlaces), or out walking at Location. */
USTRUCT()
struct DREAMCITYCROWD_API FDreamCityCastSaved
{
	GENERATED_BODY()

	UPROPERTY(SaveGame)
	FName Name;

	UPROPERTY(SaveGame)
	bool bInside = true;

	UPROPERTY(SaveGame)
	int32 Place = INDEX_NONE;

	UPROPERTY(SaveGame)
	FVector Location = FVector::ZeroVector;
};

/** What a crowd keeps over a save: where its cast are. And what moves, written as it is. */
USTRUCT()
struct DREAMCITYCROWD_API FDreamCityCrowdSaved
{
	GENERATED_BODY()

	UPROPERTY(SaveGame)
	TArray<FDreamCityCastSaved> Cast;

	/** The people on the walkways, where each is going, the cast and the residents among them: for the crowd to go on from
	 *  there. Empty, or written for other walkways, they are made again round the players, the cast where Cast has them. */
	UPROPERTY(SaveGame)
	TArray<uint8> Moving;
};

/**
 * A city's people, kept walking round the players. Add it to a city's actor (its City is then the actor's), or to any actor
 * with City set; with a Dream City Traffic on the same actor, people cross its roads by its lights and gaps, and its traffic
 * stops for them. Far off each kind is drawn by instances of its mesh. Within ActorRadius of a player a person is an actor,
 * walked along the walkways. Hit by a vehicle, or a player, an actor reacts by how fast it was hit: staggers, is knocked
 * down, or is thrown; once up, it walks back to the walkways. People get out of the way of a vehicle coming at them. Someone
 * of a type with a behaviour runs it (DreamCityBehaviour.h, DreamCityPersonBehaviour.h): where they go, when they cross,
 * how they take a hit, how they walk are its to say.
 */
UCLASS(ClassGroup = "Dream City", meta = (BlueprintSpawnableComponent, DisplayName = "Dream City Crowd"))
class DREAMCITYCROWD_API UDreamCityCrowdComponent : public USceneComponent, public IDreamCityBehaviourHost, public IDreamCityRiders, public IDreamCityAgentsSaved,
	public IDreamCityResidents
{
	GENERATED_BODY()

	friend class FDreamCityPersonBehaviourPolicy;

public:
	UDreamCityCrowdComponent();

	/** The baked city whose walkways are walked; when unset, the city actor's this is on. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	TObjectPtr<UDreamCityData> City;

	/** The people it is made of; with none, and no Population, plain figures. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|People")
	TArray<FDreamCityPersonType> People;

	/** People made by another tool, after People: a population asset -- DreamVEd's DA_<crowd> -- whose Variants each become a
	 *  type, read by its properties' names, so neither depends on the other (DreamCityPopulation.h). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|People")
	TObjectPtr<UDataAsset> Population;

	/** The platform the game runs on, as the population names them -- PC_High, PC_Low: a variant whose meshes are over its
	 *  budget there is left out. None leaves none out. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|People")
	FName Platform;

	/** Its people's types: People, then what Population makes, on Platform -- what is left out of the population said in the
	 *  log. A kind of the crowd's names its type by its index here. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|People")
	TArray<FDreamCityPersonType> PersonTypes() const;

	/** How the people of a type with no Poses of its own for a kind of point are at it near the players: a game's poses for
	 *  every body of one skeleton, say. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|People")
	TArray<FDreamCityPersonPose> Poses;

	/**
	 * What its people carry open in the rain (Life.md, Rain), a type's own first: a mesh whose origin is its grip's foot, +Z
	 * up its shaft, its canopy a metre across about 90 cm up. Far off, one instance of it held up with each who carries one;
	 * near, held at UmbrellaSocket of their body, UmbrellaPose played over their walk where it is given and they can
	 * (IDreamCityCrowdPerson::SetCrowdUmbrella). Unset, none is drawn; by default, the library's.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Rain")
	TSoftObjectPtr<UStaticMesh> Umbrella;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Rain")
	FName UmbrellaSocket = TEXT("hand_r");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Rain")
	TObjectPtr<UAnimSequenceBase> UmbrellaPose;

	/** How many of its people have an umbrella, each by who they are; the rest go faster in the rain, RainPace of their pace. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Rain", meta = (ClampMin = "0", ClampMax = "1"))
	float UmbrellaShare = 0.6f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Rain", meta = (ClampMin = "1", ClampMax = "3"))
	float RainPace = 1.3f;

	/** Of those out at leisure or walking about, how many the rain keeps in, as hard as it rains: half this in a rain of 0.5. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Rain", meta = (ClampMin = "0", ClampMax = "1"))
	float RainStayIn = 0.5f;

	/** Whether one of its people, by their Number, carries their umbrella open now. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Rain")
	bool IsUnderUmbrella(int32 Number) const;

	/** How many people it keeps to, now, of what Density and its rules have: as many as the city's life has out at this hour
	 *  (bLifeDensity), fewer in the rain (RainStayIn). */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Rain")
	float GetLifeDensityNow() const;

	/** How many people there may be at once, round all players together. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|People", meta = (ClampMin = "0"))
	int32 MaxPeople = 300;

	/** People to a kilometre of walkway round the players. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|People", meta = (ClampMin = "0"))
	float Density = 40.0f;

	/** New people come between MinSpawnDistance and SpawnRadius of a player, where no player sees them, and go beyond
	 *  DespawnRadius of every player, where none sees them. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|People", meta = (Units = "cm", ClampMin = "0"))
	float SpawnRadius = 15000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|People", meta = (Units = "cm", ClampMin = "0"))
	float MinSpawnDistance = 4000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|People", meta = (Units = "cm", ClampMin = "0"))
	float DespawnRadius = 18000.0f;

	/** How far a player sees a person: one nearer, in view, neither comes nor goes. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|People", meta = (Units = "cm", ClampMin = "0"))
	float ViewDistance = 20000.0f;

	/** New people a step at most: more fills the walkways round a player who moves fast sooner. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|People", meta = (ClampMin = "1"))
	int32 SpawnsPerStep = 4;

	/** Someone stood still this long where no player sees them is taken away. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|People", meta = (Units = "s", ClampMin = "1"))
	float StuckTime = 120.0f;

	/** People come only where the players can walk to, past a way shut -- a closed blockade's, a stage kept clear (Crowd.md,
	 *  Where people come) -- but this far along the walkways beyond it, in sight of it: 0 for none. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|People", meta = (Units = "cm", ClampMin = "0"))
	float SeenPastBlockade = 8000.0f;

	/** How fast people like to walk. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Walking", meta = (Units = "cm/s", ClampMin = "10"))
	float WalkSpeed = 135.0f;

	/** How much faster or slower than WalkSpeed each walks, as a share of it either way. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Walking", meta = (ClampMin = "0", ClampMax = "0.5"))
	float SpeedSpread = 0.15f;

	/** How fast people get up to speed, and how hard they slow down. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Walking", meta = (Units = "cm/s^2", ClampMin = "1"))
	float Acceleration = 200.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Walking", meta = (Units = "cm/s^2", ClampMin = "1"))
	float Deceleration = 500.0f;

	/** How far ahead people look for someone in their way, and the gap they keep behind someone. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Walking", meta = (Units = "cm", ClampMin = "0"))
	float LookAhead = 400.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Walking", meta = (Units = "cm", ClampMin = "0"))
	float Gap = 30.0f;

	/** How fast people step aside. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Walking", meta = (Units = "cm/s", ClampMin = "0"))
	float SideSpeed = 70.0f;

	/** At the end of a walkway each goes on one of the ways from there, drawn by these weights: along the next stretch of
	 *  sidewalk, round a corner, over a road, across open ground -- a park, a plaza, a square. 0 for a way never taken where
	 *  there is another. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Walking", meta = (ClampMin = "0"))
	float AlongWeight = 2.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Walking", meta = (ClampMin = "0"))
	float CornerWeight = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Walking", meta = (ClampMin = "0"))
	float CrossingWeight = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Walking", meta = (ClampMin = "0"))
	float OpenWeight = 1.0f;

	/** Over a crossing with lights people start only on red for the road, with this long to spare beyond what crossing takes
	 *  them; and they cross this much faster than they walk. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Walking", meta = (Units = "s", ClampMin = "0"))
	float CrossingMargin = 2.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Walking", meta = (ClampMin = "1", ClampMax = "3"))
	float CrossingHurry = 1.15f;

	/** Nobody steps onto a crossing a vehicle with its siren on comes over within this long, green or not (Traffic.md,
	 *  Duties); those on it go on over. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Walking", meta = (Units = "s", ClampMin = "0"))
	float SirenLead = 8.0f;

	/** Away from its crossings people now and then cross a road straight over: going somewhere, where that saves them going
	 *  round by a crossing; going nowhere in particular, from a stretch of sidewalk along the way. How likely they are to,
	 *  from each stretch of sidewalk they come onto; 0 never. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Walking", meta = (ClampMin = "0", ClampMax = "1"))
	float JaywalkShare = 0.1f;

	/** Only into a gap in the traffic: nothing on the road reaching where they cross a lane until this long after they are
	 *  over it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Walking", meta = (Units = "s", ClampMin = "0"))
	float JaywalkGap = 3.0f;

	/** Never a road of more lanes than this. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Walking", meta = (ClampMin = "0"))
	int32 JaywalkMaxLanes = 4;

	/** What the crowd's randomness is drawn from, with the city's seed; the same seed, players and traffic make the same people. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	int32 Seed = 0;

	/** Steps a second the crowd is moved at. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, AdvancedDisplay, Category = "Dream City", meta = (ClampMin = "5", ClampMax = "120"))
	float StepRate = 30.0f;

	/** Whether the crowd's next step is begun as its tick ends, on other threads while the rest of the frame goes on: how fast
	 *  each walks and where, worked out ahead, the same people either way. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, AdvancedDisplay, Category = "Dream City")
	bool bStepAhead = true;

	/** How far off the walkways someone near the players looks for the way back to them, where a way can be found
	 *  (FindWayBack): further off, or with no way found, they stay where they are, and go once nobody sees them. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Near", meta = (Units = "cm", ClampMin = "0"))
	float WayBackReach = 15000.0f;

	/** Whether people near the players are actors that can be hit; without, they are only ever drawn. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Near")
	bool bActors = true;

	/** Within this of a player a person is an actor, at most MaxActors of them, the nearest. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Near", meta = (Units = "cm", ClampMin = "0"))
	float ActorRadius = 5000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Near", meta = (ClampMin = "0"))
	int32 MaxActors = 60;

	/** Hit slower than StaggerSpeed, someone is only nudged; then staggers, below KnockDownSpeed; is knocked down, below
	 *  ThrowSpeed; and is thrown beyond. By how fast what hit them came at them. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Near", meta = (Units = "cm/s", ClampMin = "0"))
	float StaggerSpeed = 80.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Near", meta = (Units = "cm/s", ClampMin = "0"))
	float KnockDownSpeed = 400.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Near", meta = (Units = "cm/s", ClampMin = "0"))
	float ThrowSpeed = 900.0f;

	/** A vehicle that would reach someone within this long gets them out of its way, running, at DodgeSpeed. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Near", meta = (Units = "s", ClampMin = "0"))
	float DodgeTime = 1.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Near", meta = (Units = "cm/s", ClampMin = "0"))
	float DodgeSpeed = 450.0f;

	/** What moves slower than this sends nobody running; and someone runs from what would pass this near them, beyond its
	 *  half width and their room. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Near", meta = (Units = "cm/s", ClampMin = "0"))
	float DodgeFromSpeed = 300.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Near", meta = (Units = "cm", ClampMin = "0"))
	float DodgeClearance = 100.0f;

	/** What everyone does whose type has no behaviour of its own: a person's StateTree, with its parameters. Unset, and none
	 *  of the types', people do what the crowd does. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Behaviour", meta = (Schema = "/Script/DreamCityCrowd.DreamCityPersonSchema"))
	FStateTreeReference Behaviour;

	/** How many times a second the behaviour of someone far off runs; near the players it runs every step. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Behaviour", meta = (Units = "Hz", ClampMin = "0"))
	float FarThinkRate = 1.0f;

	/** How many people come where and when, and of what types: by what the lots along the way are for, their districts and the
	 *  hour of the city's clock, each a factor of Density and of the types' weights; every rule that holds counts. Where they
	 *  go is their routines' (Life.md, Routines): each resident's and passer-by's day, by the city's life. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|People")
	TArray<FDreamCityDensityRule> DensityRules;

	/** Whether how many are out follows the city's people's routines by the hour (DreamCity::Life::StreetShare): fewer at
	 *  night, more as they go to work and come home -- a factor of Density, to the day's mean. Off, as many at any hour as the
	 *  density rules say. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|People")
	bool bLifeDensity = true;

	/** How far someone goes at most, and at least, in a straight line. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Trips", meta = (Units = "cm", ClampMin = "0"))
	float TripDistance = 60000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Trips", meta = (Units = "cm", ClampMin = "0"))
	float MinTripDistance = 3000.0f;

	/** Whether the crowd's own trips to a home's door ask its lock, as to any other door: who lives there in -- a resident at
	 *  their own, a passer-by at the home their day drew them (Life.md, Routines) -- anyone else kept out (Door.Refused near the
	 *  players) and sent somewhere else. Off, they go in at any home's door as they once did (Interaction.md, Doors). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Trips")
	bool bAskHomeDoors = true;

	/** How long someone stays at a place they come to and do not go into -- a seat, a park, a stop -- at least and at most,
	 *  before they go on somewhere else. Into a door they go, and are gone. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Trips", meta = (Units = "s", ClampMin = "0"))
	float MinStay = 20.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Trips", meta = (Units = "s", ClampMin = "0"))
	float MaxStay = 90.0f;

	/** How long someone stays at a point of the kind use they come to -- a machine, a cash point, a bin -- at least and at most. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Trips", meta = (Units = "s", ClampMin = "0"))
	float MinUseStay = 3.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Trips", meta = (Units = "s", ClampMin = "0"))
	float MaxUseStay = 8.0f;

	/** What someone on a trip of the crowd's own uses on their way, now and then: a free point of the kind use with one of these
	 *  tags -- a bin, a machine -- within PassUseReach of them, each time they are looked at (every couple of seconds or so)
	 *  with PassUseChance; used a while, then on where they were going. None, or no chance, none. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Trips")
	TArray<FName> PassUseTags;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Trips", meta = (ClampMin = "0", ClampMax = "1"))
	float PassUseChance = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Trips", meta = (Units = "cm", ClampMin = "0"))
	float PassUseReach = 400.0f;

	/** How long someone come to a bus or tram stop waits there for one before going on on foot, s. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Trips", meta = (Units = "s", ClampMin = "0"))
	float LineWait = 900.0f;

	/** A delivery van standing at a shop's door this near a player (DreamCity.Event.Vehicle.Delivering; Traffic.md, Duties):
	 *  someone comes out of the shop's door, walks to it, stands by it FetchStand seconds and goes back in. 0 for nobody. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Trips", meta = (Units = "cm", ClampMin = "0"))
	float FetchReach = 3000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Trips", meta = (Units = "s", ClampMin = "0"))
	float FetchStand = 8.0f;

	/** How many have come out to a van and not gone back in yet. */
	int32 NumFetching() const
	{
		return Fetches.Num();
	}

	/** The people of a story the crowd keeps: always somewhere -- at home, wherever their day has them, walking between --
	 *  near the players or not, never taken away (DreamCityCast.h). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Cast")
	TObjectPtr<UDreamCityCast> Characters;

	/** Where someone of the cast is now: in a place -- at home, in a shop -- or walking, and their actor near the players. False
	 *  when the cast has no one of that name. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Cast")
	bool FindCastMember(FName Name, FVector& OutLocation, bool& bOutInside, AActor*& OutActor) const;

	/** The resident someone is, by Number: the lot they live on, of the city's, and which of its residents; false for someone
	 *  no lot is home to. */
	bool GetResident(int32 Number, FDreamCityId& OutLot, int32& OutResident) const;

	/** IDreamCityResidents: whether someone lives on Lot, as GetResident says, or goes home there as their day has it -- what
	 *  lets them through its home's door. */
	virtual bool LivesIn(int32 Number, const FDreamCityId& Lot) const override;

	/** The routine someone keeps, by Number (Life.md, Routines): its name in the city's life; none for someone not yet seen. And
	 *  what it has them do now: at home for someone not yet seen, and a shop's staff at work through their shift. */
	FName GetRoutine(int32 Number) const;
	EDreamCityActivity GetActivity(int32 Number) const;

	/** Whether the city's shops of Category are open now, by its hours for them (DreamCity::Life::HoursOf): the city's, else the
	 *  library's, a shop's own lateness aside. */
	bool AreShopsOpen(FName Category) const;

	/** Whether someone, by Number, is a shop's staff at their shop now -- Shop -- by its hours at Hour (DreamCity::Life::
	 *  IsOnShiftAt): what lets them through its door from outside, and finds them their way through locked ones. */
	bool IsOnShift(int32 Number, const FDreamCityShopId& Shop, double Hour) const;

	/** Who of the crowd stands behind the counters of the rooms drawn now, a shop's staff at work (Life.md, Routines): their
	 *  Numbers. */
	TArray<int32> GetStaffAtCounters() const;

	/** What someone, by Number, does about a stimulus now (Life.md, Reactions), and how strongly they felt it; None for someone
	 *  reacting to none. And how many react now, and to an incident. */
	EDreamCityStimulusReaction GetReaction(int32 Number) const;
	EDreamCityReactionTier GetReactionTier(int32 Number) const;
	int32 NumReacting() const;

	/** The incident someone, by Number, last reacted to, while they react to it and cool after; 0 for none. */
	int32 GetReactionIncident(int32 Number) const;

	/** How long working out the crowd's reactions has taken since it began, s: what they cost, for measuring. */
	double GetReactionsTime() const
	{
		return ReactionsTime;
	}
	int32 NumReactingTo(int32 Incident, EDreamCityStimulusReaction Reaction = EDreamCityStimulusReaction::None) const;

	/** Someone's temper, by Number, as who they are has it, the same each time (Life.md, Reactions): timid, curious, or neither. */
	enum class ETemper : uint8
	{
		Plain,
		Timid,
		Curious,
	};
	ETemper TemperOf(uint32 Number) const;

	/** How many people there are. */
	UFUNCTION(BlueprintCallable, Category = "Dream City")
	int32 NumPeople() const;

	/** How many of the crowd's actors are what Mode says; Stored, how many are put away. */
	UFUNCTION(BlueprintCallable, Category = "Dream City")
	int32 NumActors(EDreamCityPersonMode Mode) const;

	/** Something of a game's own that people keep out of the way of and are hit by, as long as it is there: a vehicle of
	 *  its own, say. HalfSize is half its length, width and height about its middle. The traffic's vehicles and the players
	 *  count already. */
	UFUNCTION(BlueprintCallable, Category = "Dream City")
	void AddMover(AActor* Actor, FVector HalfSize);

	UFUNCTION(BlueprintCallable, Category = "Dream City")
	void RemoveMover(AActor* Actor);

	/** Throws the crowd away; it is made again, filled round the players at once, on the next tick. */
	UFUNCTION(BlueprintCallable, Category = "Dream City")
	void Restart();

	/** Points of view to keep the crowd round instead of the players': a camera with no player, or a test. */
	void SetViewers(TArray<FDreamCityViewer> InViewers);
	void ClearViewers();

	/** The traffic whose lights and gaps people cross by, and which stops for them; when unset, the one on the same actor,
	 *  else the first in the world driving the same city. */
	void SetTraffic(UDreamCityTrafficComponent* InTraffic);

	/** The traffic people cross by now: given, on the same actor, or the world's for the same city; null when none. */
	UDreamCityTrafficComponent* GetTraffic() const
	{
		return FindTraffic();
	}

	/** Who answers for its people where they decide -- which way on, when to cross, how to take a hit, whether to get out
	 *  of the way -- from the next decision on (DreamCityCrowdPolicy.h); none puts back the crowd's own. Kept when the
	 *  crowd is made again. */
	void SetPolicy(TSharedPtr<IDreamCityCrowdPolicy> InPolicy);

	/**
	 * Shuts these walk edges -- of its city's walk graph as it is baked -- to its people for Source, in place of what Source shut
	 * before (Crowd.md, Ways shut): a blockade's, a stage kept clear. What any source shuts is shut; none given, Source's opened.
	 * Kept when the crowd is made again; a source tells its own again after a bake, whose edges are others.
	 */
	void SetClosedWalkEdges(const UObject* Source, TArray<FDreamCityShutEdge> Edges);

	void ClearClosedWalkEdges(const UObject* Source)
	{
		SetClosedWalkEdges(Source, {});
	}

	/** Every walk edge shut now, by any source, by edge. */
	const TBitArray<>& GetClosedWalkEdges() const
	{
		return ShutNow;
	}

	/** Told after the walk edges shut change. */
	FSimpleMulticastDelegate OnClosedWalkEdgesChanged;

	/**
	 * How someone off the walkways near the players -- knocked into a park, run from a car -- finds the way back to the walkway
	 * nearest them: the points of a way from From to To, To last; false where there is none. Unset, the world's navigation
	 * mesh, where it has one; with neither, they walk straight back from no further than 30 m.
	 */
	TFunction<bool(const FVector& From, const FVector& To, TArray<FVector>& OutWay)> FindWayBack;

	/** The crowd as numbers; null until it is made. */
	const FDreamCityCrowdSim* GetSim() const
	{
		return Sim.Get();
	}

	/** The person of Number, as their behaviours last ran; null when gone, or behaviours do not run. */
	const FDreamCityPerson* FindPerson(int32 Number) const;

	/** The animation someone of the crowd plays near the players for a reaction, by the kind of their Poses -- cower, phone, run
	 *  (Life.md, Reactions); null for none. */
	UAnimSequenceBase* ReactionPoseAnimation(int32 Number, FName Kind) const;

	/** Has someone near the players, standing, face Where; unset, as they would again. */
	void FaceToward(int32 Number, const TOptional<FVector>& Where);

	/**
	 * A place for someone at From to go to, of the city's (FDreamCityPlaces): the way into the lot whose story is Story, where
	 * Story is given; else one of the nearest few for Goal -- a lot's use or a place's tag -- within MaxDistance, drawn from
	 * Random. INDEX_NONE for none.
	 */
	int32 ChoosePlace(FName Goal, FName Story, const FVector& From, FDreamCityRandom& Random, double MaxDistance) const;

	/**
	 * Of the places for Goal -- a place's tag or a lot's use -- the nearest within MaxDistance of From the person of Number may
	 * have: one that is a point someone uses (a seat, a rail leant on) reserved for them in the world's interaction until
	 * FreePlace lets it go, nobody else's -- what they held before let go; any other place -- a stop, a park -- everyone's.
	 * INDEX_NONE for none.
	 */
	int32 TakePlace(FName Goal, const FVector& From, FDreamCityRandom& Random, double MaxDistance, int32 Number, TConstArrayView<FName> Tags = {});

	/** The point someone uses the person of Number holds: its kind, where it is, whether in use by them, whether they are at
	 *  it, its tags. False where they hold none. */
	bool DescribeHeldSpot(int32 Number, FDreamCityHeldSpot& Out) const;
	void FreePlace(int32 Place, int32 Number);

	/** Who of the crowd holds a place that is a point someone uses, by their Number; INDEX_NONE for nobody of it. */
	int32 HolderOf(int32 Place) const;

	/** Whether the person of Number still holds a place they were given that is a point someone uses -- not put off it, nor
	 *  the point lost; true of any other place. */
	bool StillHolds(int32 Place, int32 Number) const;

	/** The point someone uses a place is (FDreamCityPlace::Item), in the world's interaction; an invalid one for any other. */
	FDreamCitySpotRef SpotOfPlace(int32 Place) const;

	/** Who the person of Number is to the world's interaction: someone of the cast by their name, else someone of the crowd. */
	FDreamCitySpotUser UserOf(uint32 Number) const;

	/**
	 * Where someone at Rule.Agent's location gets on Rule.Line -- none for any -- and where they get off, To or drawn from Random:
	 * the place they go to first (Rule.Place), the line and the station or stop at each end. False where no line of that name,
	 * or none at all, has a station or stop they can walk to.
	 */
	bool PlanBoarding(FDreamCityBoardRule& Rule, FDreamCityRandom& Random) const;

	/** The city's places, as the crowd was made; null before. */
	const FDreamCityPlaces* GetPlaces() const
	{
		return Places.Get();
	}

	/** A place by its number: the city's (GetPlaces), or, numbered after them, a point of a point component near the walkways
	 *  (UDreamCitySpotComponent), which the crowd's people go to as to the city's points. Null for none. */
	const FDreamCityPlace* FindPlace(int32 Place) const;

	/** How far from the walkways a point component's point may be for the crowd's people to go to it, cm; one behind a shop's
	 *  counter (tagged "staff"), deep in its room, further: its staff are stood at it, not walking there (Life.md, Routines). */
	static constexpr double SpotReach = 1000.0;
	static constexpr double StaffReach = 3000.0;

	virtual bool DescribeAgent(const AActor& Actor, TArray<FString>& OutLines, TArray<FVector>& OutWay) const override;
	virtual void TakeBack(const FDreamCityPassenger& Passenger) override;
	virtual FInstancedStruct CaptureAgents() const override;
	virtual void RestoreAgents(const FInstancedStruct& State) override;
	virtual UStaticMesh* RiderMesh(int32 Kind, FTransform& OutPlacement) const override;

	/** Where on the walkways the person of Number is; Off when gone. */
	EDreamCityWalkPlace WalkPlaceOf(int32 Number) const;

	virtual EDreamCityAgentKind GetAgentKind() const override
	{
		return EDreamCityAgentKind::Person;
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

	/** The actor a person is, by their slot in the crowd; null when they are drawn. */
	AActor* GetPersonActor(int32 Slot) const;

	/** The instances each kind of person is drawn with, by kind. */
	const TArray<TObjectPtr<UInstancedStaticMeshComponent>>& GetMeshes() const
	{
		return Meshes;
	}

	/** This crowd's people as Profile has them, over the world's (UDreamCityDirectionSubsystem::SetCrowdProfile; Life.md,
	 *  Profiles): at once, as the world's would be. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Crowd")
	void SetProfile(const FDreamCityCrowdProfile& Profile);

	/** Back to the world's profile. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Crowd")
	void ClearProfile();

	/** The profile its people go by now: its own, else the world's, else as v3. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Crowd")
	FDreamCityCrowdProfile GetProfile() const;

	/** How many dropped frames have begun since the crowd was made (FDreamCityCrowdProfile::GlitchEvery), and how many of its
	 *  people drop frames now, fade from sight now (UDreamCityDirectionSubsystem::FadeOut), and have faded and are gone. */
	int32 GetGlitchesBegun() const
	{
		return GlitchesBegun;
	}

	int32 NumGlitching() const
	{
		return Glitching.Num();
	}

	int32 NumFading() const
	{
		return Fading.Num();
	}

	int32 GetFadedAway() const
	{
		return FadedAway;
	}

	/** Of someone by Number, how white and how faded they are drawn, 0 to 1 each; 0 for anyone not fading. */
	FVector2f FadeOf(uint32 Number) const;

	/** The shared walk clock with the gait synced: how far anyone walking has walked on it, cm; under 0 otherwise. */
	double GaitDistance() const;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void OnRegister() override;
	virtual void OnUnregister() override;

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
#endif

private:
	/** The profile given this crowd over the world's; what of the world's direction was last taken, by its revision. */
	TOptional<FDreamCityCrowdProfile> OwnProfile;
	int32 DirectionSeen = INDEX_NONE;
	bool bProfileNew = false;

	/** The profile as last taken, and whether the world had stimuli off then; whether the sim has players to go round. */
	FDreamCityCrowdProfile ProfileNow;
	bool bReactionsOff = false;
	bool bPassersTold = false;

	/** Takes the world's direction as it changes: the profile's pace, jaywalking and stimuli; where none is to come, and where
	 *  people fade (TendFades). */
	void TendDirection();

	/** The stimuli's incidents not taken as they came, while the profile or the world had them off: never taken. */
	TSet<int32> Untaken;

	/** Whether the people take stimuli now, the profile's and the world's say. */
	bool TakesStimuli() const;

	/** Where none comes, by walk edge (UDreamCityDirectionSubsystem's areas and fade-outs). */
	TBitArray<> NoneCome;
	bool NoneComesOn(int32 Edge) const
	{
		return NoneCome.IsValidIndex(Edge) && NoneCome[Edge];
	}

	/** The fade-outs as told, and the areas cleared now as fade-outs of their own. */
	TArray<FDreamCityFadeOut> FadeOuts;

	/** Those fading, by number: since when, by the crowd's clock, as which fade-out had them. */
	struct FFading
	{
		double From = 0.0;
		float WhitenTime = 0.0f;
		float FadeTime = 0.5f;
	};
	TMap<uint32, FFading> Fading;
	int32 FadedAway = 0;

	/** Those in a fade-out, fading, and those faded, gone: out of the crowd, nothing told of it. */
	void TendFades();

	/** Dropped frames (FDreamCityCrowdProfile::GlitchEvery): how many are owed, and those dropping now -- till when, by the
	 *  crowd's clock, drawn where they were as they began. */
	double GlitchOwed = 0.0;
	int32 GlitchesBegun = 0;
	struct FGlitch
	{
		double Until = 0.0;
		FTransform At;
	};
	TMap<uint32, FGlitch> Glitching;
	void TendGlitches(TConstArrayView<FDreamCityViewer> Viewers);

	/** The players as things to go round, with the profile's StepAround: told the sim each step. */
	void TendPlayersMet();

	/** With StepAround, the players' characters move through the crowd's actors, ignoring them, and nobody else does: the
	 *  pairs told so, to tell them again once it is not so (APawn::MoveIgnoreActorAdd). */
	TMap<TPair<TObjectKey<APawn>, TObjectKey<AActor>>, TPair<TWeakObjectPtr<APawn>, TWeakObjectPtr<AActor>>> PassingThrough;
	void TendPassingThrough(TConstArrayView<APawn*> Players);

	UDreamCityData* SourceCity() const;
	UDreamCityTrafficComponent* FindTraffic() const;

	/** Makes the crowd for the city as it is now. False when there is no city, or it has no walkways. */
	bool Prepare();

	/** The settings the crowd walks by, as the component says. */
	FDreamCityCrowdSettings MakeSettings(const UDreamCityData& Data) const;

	void Discard();

	/** Puts every person's instance where they stand, Alpha of the way into the next step. */
	void Draw(double Alpha);

	/** Each person made what their tier says: drawn, or an actor. */
	void UpdateTiers(TConstArrayView<FDreamCityViewer> Viewers);

	/** Actors near the players, a step of the crowd's: hit by what moves, out of the way of what comes at them, back to the
	 *  walkways -- each from where it stood at the step, whatever the frame rate. */
	void TendNear(TConstArrayView<FDreamCityViewer> Viewers);

	/** Actors put where the crowd and their own steps have them, Alpha of the way into the next step. */
	void PlaceNear(double Alpha);

	/** Someone walked by the crowd as their actor, where it has them: on the walkway, or at a point as their type's pose has
	 *  them there -- as they become an actor too, so that someone sat far off is sat as they come near. */
	void PlaceWalking(int32 Slot, IDreamCityCrowdPerson& AsCrowd, double Alpha);

	/** What moves among the people: the traffic's vehicles, the players, and what a game added. */
	TArray<FDreamCityMover> GatherMovers() const;

	/** What the traffic must stop for: people on its crossings, and people down, or about, in its lanes. */
	TArray<FDreamCityObstacle> GatherObstacles() const;

	/** An actor of a kind, put away before or made now; null when the kind's class is no crowd person. */
	AActor* Acquire(int32 Kind);
	void Store(AActor* Actor, int32 Kind);

	/** The pawns the local players control. */
	TArray<APawn*> PlayerPawns() const;

	/** The instances there are, all taken away. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> Meshes;

	TUniquePtr<FDreamCityCrowdSim> Sim;

	/** The walk edges each source shuts, and all of them; told to the crowd as it is made, and as they change. */
	TMap<TObjectKey<UObject>, TArray<FDreamCityShutEdge>> ShutBySource;
	TBitArray<> ShutNow;
	void ApplyShut();

	/** Its city's closed blockades' walk edges shut, for the world's zones (UDreamCityZonesSubsystem), as the regions change. */
	void ShutBlockades();
	FDelegateHandle RegionsHearing;
	TSharedPtr<IDreamCityCrowdPolicy> Policy;
	FDreamCityFixedStep Clock;
	bool bPopulated = false;

	/** The city and revision the crowd was made for, and the lane graph its crossings know. */
	TWeakObjectPtr<UDreamCityData> PreparedCity;
	int32 PreparedRevision = INDEX_NONE;

	/** The round of the city's clock the crowd was made in. */
	int32 PreparedRound = INDEX_NONE;

	/** The jump of the city's time last caught up with (FDreamCityTimeJump::Serial). */
	int32 SeenJump = 0;

	/** Tells the city's agents what happened. */
	void Tell(const FGameplayTag& Tag, AActor* Actor, AActor* Other, double Speed) const;

	/** Whether anyone has a behaviour; the behaviour a kind of person runs, null when none. */
	bool HasBehaviours() const;
	const FStateTreeReference* BehaviourOf(int32 Kind) const;

	/** The crowd asks people's behaviours where they decide, the game's policy -- or its own -- where they do not. */
	void InstallPolicy();

	/** Runs the behaviours that are to run this step, made for people who came, ended for those who went; and tells the crowd
	 *  what their rules say. */
	void Think(TConstArrayView<FDreamCityViewer> Viewers);

	/** Someone as their behaviour sees them, by their slot; and their actor, near the players. */
	FDreamCityAgent AgentOf(int32 Slot, const FDreamCityPerson& Person) const;
	AActor* ActorOf(int32 Slot, const FDreamCityPerson& Person) const;

	/** Someone's behaviour, started when they have none yet: one just made, choosing their way. */
	FDreamCityBrain* BrainFor(const FDreamCityPerson& Person);

	/** What someone's behaviour decides; false where it leaves it to the crowd. */
	bool ChooseWayByBehaviour(const FDreamCityCrowdSim& Crowd, const FDreamCityWayChoice& Choice, FDreamCityRandom& Random, int32& OutWay);
	bool CrossByBehaviour(const FDreamCityCrowdSim& Crowd, const FDreamCityCrossChoice& Choice, bool& bOutCross);
	bool TakeHitByBehaviour(const FDreamCityHitChoice& Choice, TOptional<EDreamCityHit>& OutHit);
	bool DodgeByBehaviour(const FDreamCityDodgeChoice& Choice, bool& bOutDodge);
	bool ChooseReactionByBehaviour(const FDreamCityReactionChoice& Choice, EDreamCityStimulusReaction& OutReaction);

	/** Where those near the players a behaviour has face something stand facing, by Number. */
	TMap<uint32, FVector> FacingToward;

	/** Whether someone hit reacts of their own, or stands held for their behaviour to have them react. */
	bool ReactsOfTheirOwn(const FDreamCityPerson& Person);

	/** What happens to the city's agents: what happens to someone near the players their behaviour hears. */
	void HearEvent(const FDreamCityAgentEvent& Event);

	/** Where someone is going, and what they do there: by their behaviour's rule, or a trip of the crowd's own. */
	struct FTrip
	{
		int32 Place = INDEX_NONE;
		bool bByBehaviour = false;
		bool bEnter = false;
		bool bTold = false;

		/** A trip's: when they go on from where they stay, on the crowd's clock; below 0 before they come. */
		double StayUntil = -1.0;

		/** Waiting at a bus or tram stop for whatever comes there, until StayUntil. */
		bool bForLine = false;

		/** How many trips they have set out on. */
		int32 Leg = 0;

		/** Gone out of their way to use something: where they were going, to go on to after. Not kept over a save: taken back,
		 *  they go somewhere else from there. */
		int32 Then = INDEX_NONE;
	};

	/** Someone come to a way in with a door to it: through it, as it opens for them -- those near the players opening it for
	 *  real, and in once it is open -- or kept out by its lock. */
	enum class EDreamCityThroughDoor : uint8
	{
		In,
		Opening,
		KeptOut,
	};
	EDreamCityThroughDoor ThroughDoor(const FDreamCityAgentHandle& Handle, const FDreamCityPerson& Person, const FDreamCityPlace& Place, bool bHomeAsTheyWill);

	/** Those whose way in is opening for them, by Number: when it is open, on the world's clock. And those walking through it
	 *  open, off the walkway, to be out of sight past it (UDreamCityInteractionSubsystem::DoorWay) and in. */
	TMap<uint32, double> Entering;
	TSet<uint32> GoingIn;

	/** Someone walking on a trip of the crowd's own, looked at: a point of the kind use on their way used, as PassUse* says. */
	void TendPassUse(const FDreamCityAgentHandle& Handle, const FDreamCityPerson& Person, FTrip& Trip);

	/** Newcomers sent on their trips, those come where they were going sent on or in, and those off their way put back on it.
	 *  After each step's behaviours. */
	void TendTrips();

	/** Sends someone on a trip of the crowd's own, as the hour says; false where there is nowhere to go. */
	bool SendSomewhere(const FDreamCityAgentHandle& Handle, const FDreamCityPerson& Person, FTrip& Trip);

	/** Whether someone's behaviour leaves where they go to the crowd. */
	bool LeavesTheWay(const FDreamCityPerson& Person) const;

	/** Hands someone come to a station's way up to the city's trains, to ride to another station of its line drawn for them;
	 *  false where there are no trains to take them. */
	bool GoByTrain(const FDreamCityPerson& Person, const FDreamCityPlace& Place, FTrip& Trip);

	/** The trains of the crowd's city; null when none. */
	class UDreamCityTrainsComponent* FindTrains() const;

	/** Hands someone come to where their Board rule sends them to the trains or the traffic; true where they are taken. */
	bool BoardByRule(const FDreamCityPerson& Person, const FDreamCityBoardRule& Rule, const FTrip& Trip);

	/** Reserves for the person of Number the point someone uses a place is, they WalkSeconds from it -- or, bUse, takes it into
	 *  use: false where they may not. True of any other place, and where the world has no interaction. */
	bool HoldPlace(int32 Place, uint32 Number, double WalkSeconds, bool bUse);

	/** Lets go what the person of Number holds of the world's points. */
	void LetGoOf(uint32 Number);

	/** Of Candidates, one Places::Choose draws that User may have -- one that is no point someone uses, or one free for them;
	 *  INDEX_NONE for none. */
	int32 ChooseFree(TConstArrayView<int32> Candidates, const FDreamCitySpotUser& User, const FVector& From, FDreamCityRandom& Random, double MinDistance,
		double MaxDistance, int32 Nearest) const;

	/** Those gone from the walkways let go of what they held; the reservations of those on their way to a point put off, and
	 *  those who lost theirs said in OutLost. Before each step's trips. */
	void TendHolding(TSet<uint32>& OutLost);

	/** Someone come to a point someone uses they hold, off the walkway onto it: walking to its way in on the ground nearest
	 *  them, then sitting, leaning or lying there, as its kind is. False where it is no such point, or not theirs. */
	bool SitAt(const FDreamCityAgentHandle& Handle, const FDreamCityPerson& Person, int32 Place);

	/** Those at a point no longer theirs -- let go, put off it, it lost -- up and back to the walkway. After each step's trips
	 *  and cast. */
	void TendSeated();

	/** Someone of the crowd whose point is lost from under them -- its piece knocked over, taken, packed away -- on their feet
	 *  at once, not got up from it (FDreamCityCrowdSim::GetUp, bAtOnce): as the world's interaction tells it. */
	void HearSpotLost(const FDreamCitySpotLost& Lost);
	FDelegateHandle SpotLostHearing;
	TWeakObjectPtr<UDreamCityInteractionSubsystem> SpotLostFrom;

	/** The ways back found to be none a moment ago (Crowd.md, Navigation), forgotten round where the navigation's marks change
	 *  as the world's navigation subsystem tells it, and in time. */
	mutable FDreamCityNoWays NoWays;
	mutable FDelegateHandle MarksHearing;
	mutable TWeakObjectPtr<class UDreamCityNavigationSubsystem> MarksFrom;

	/** Who is at which point, off the walkway, by Number: the point, and its kind. */
	struct FSeat
	{
		FDreamCitySpotRef Spot;
		FName Kind;
	};
	TMap<uint32, FSeat> Seated;

	/** How someone of a kind is at a kind of point near the players, as their type says; null for none. And the kinds of point
	 *  of the types that have none, said. */
	const FDreamCityPersonPose* PoseOf(int32 Kind, FName SpotKind) const;
	mutable TSet<TPair<int32, FName>> SaidNoPose;

	/** How far from where they wait for a bus or tram someone looks for a seat under its shelter, or a place to stand, cm. */
	static constexpr double StopSeatReach = 800.0;

	/** Someone come to wait at a stop: on the nearest seat under a shelter they may have within StopSeatReach, else at the
	 *  nearest point to stand at; else they stand where they are. */
	void SitToWait(const FDreamCityAgentHandle& Handle, const FDreamCityPerson& Person, const FDreamCityPlace& Stop, const FTrip& Trip);

	/** The city's places that are seats under a shelter, and points to stand at, as the crowd was made. */
	TArray<int32> ShelterSeats;
	TArray<int32> StandPoints;

	/**
	 * The points of the world's point components within SpotReach of the walkways: places of the crowd's own, numbered after the
	 * city's, each where it is reached on foot, tagged its kind and its point's tags, and its point. One whose component has gone,
	 * or moved away from the walkways, is kept, reached by none, so that no number changes while the crowd lasts. Looked at again
	 * as the components change (UDreamCityInteractionSubsystem::GetComponentsRevision), before each step's behaviours.
	 */
	struct FSpotPlace
	{
		TWeakObjectPtr<UDreamCitySpotComponent> Component;
		FDreamCitySpotRef Spot;
		FDreamCityPlace Place;
	};
	TArray<FSpotPlace> SpotPlaces;
	TMap<FName, TArray<int32>> SpotPlacesByTag;
	int32 SpotPlacesRevision = INDEX_NONE;
	void TendSpotPlaces();

	/** What stands in the way as the world's agents say (UDreamCityAgentsSubsystem::GetBlockers), told the crowd as it changes:
	 *  each blocker a row of discs along its length, as wide as it is. */
	int32 BlocksRevision = INDEX_NONE;
	void TendBlocks();

	/** Whether a place is a point component's (SpotPlaces), not the city's. */
	bool IsSpotPlace(int32 Place) const;

	/** A place there is by its number, as FindPlace finds it. */
	const FDreamCityPlace& PlaceAt(const int32 Place) const
	{
		return *FindPlace(Place);
	}

	/** The places for Goal, as FDreamCityPlaces::OfGoal says, and the point components' with it as a tag where it is no lot's
	 *  use. */
	void PlacesForGoal(FName Goal, TArray<int32>& Out) const;

	/** Of Candidates, the city's places or the components', one FDreamCityPlaces::Choose would draw. */
	int32 ChooseAmong(TConstArrayView<int32> Candidates, const FVector& From, FDreamCityRandom& Random, double MinDistance, double MaxDistance, int32 Nearest) const;

	/** What a trip to a point component's point is written as over a save: to nowhere, the components' points numbered afresh as
	 *  the crowd is made again. */
	static constexpr int32 SpotPlaceSaved = -2;

	/** What each holds of the world's points, by Number: the point, and as whom they took it. */
	struct FHeldSpot
	{
		FDreamCitySpotRef Spot;
		FDreamCitySpotUser User;
		int32 Place = INDEX_NONE;
	};
	TMap<uint32, FHeldSpot> Holding;


	/** The bus or tram stop a place is (FDreamCityLineStop::Id); none for any other. */
	FDreamCityId StopOf(const FDreamCityPlace& Place) const;

	/** The hour on the city's clock. */
	double HourNow() const;

	/** Someone of the cast as they are: who, in which place or out walking (their Number), going to which, by which stop of
	 *  their day. */
	struct FCastState
	{
		int32 Member = INDEX_NONE;
		bool bInside = true;
		int32 Place = INDEX_NONE;
		int32 Target = INDEX_NONE;
		uint32 Number = MAX_uint32;
		int32 Stop = -2;
		bool bEnter = true;
	};
	TArray<FCastState> CastStates;
	TSet<uint32> CastNumbers;

	/** The cast where their days have them: out of the places they are in as the hour sends them elsewhere, walking there, and
	 *  in, or standing by it, as they come. After each step's trips. */
	void TendCast();

	/** The cast at home, or as a save gave them back, as the crowd is made: as Moved has them, by name, where it has them. */
	void PlaceCast(const TMap<FName, FCastState>& Moved);

	/** Writes what moves to Ar, as it is; or, the crowd just made, takes it back from one, and the cast as it had them into
	 *  OutCast: false, and the crowd as it was made, where it was written for other walkways or places, or any of it is amiss. */
	bool SerializeMoving(FArchive& Ar, TMap<FName, FCastState>& OutCast);

	/** Someone of the cast out on the walkways at a place, or as near Location as the walkways go; false where none are near. */
	bool PutOut(FCastState& State, const FVector& Location);

	/** The crowd's kind for one of its People types. */
	int32 KindOfType(int32 Type) const;

	/** Someone come to the walkways along a lot that is home to some: one of its residents not out already, their looks and
	 *  gait their own. */
	void MakeResident(const FDreamCityAgentHandle& Handle, const FDreamCityPerson& Person);

	/** Someone's day (Life.md, Routines): the routine they keep, of the city's life; the lot they go home to; a shop's staff's
	 *  shop, of the city's shops; and the random their routine's shared stretches are drawn by. */
	struct FDay
	{
		int32 Routine = INDEX_NONE;
		int32 Home = INDEX_NONE;
		int32 Shop = INDEX_NONE;
		float Share = 0.0f;
		float Jitter = 0.0f;
	};
	TMap<uint32, FDay> DaysByNumber;

	/** Someone's day, made as they are first seen: a resident's by who they are, a passer-by's by the hour and where. */
	const FDay& DayOf(const FDreamCityPerson& Person);

	/** The ways into the shops of each category that are open at Hour and not shutting within a quarter of an hour; and into each
	 *  lot, by its index. */
	void ShopPlacesOf(FName Category, double Hour, TArray<int32>& Out) const;
	TMap<FName, TArray<int32>> CategoryPlaces;
	TMap<int32, TArray<int32>> LotPlaces;
	void IndexLifePlaces();

	/** The ways in that open into a shop's room (FDreamCityRoom::Doors), and that shop: what its staff go in by -- not a door of
	 *  its behind the room, into the empty building round it. */
	TMap<int32, FDreamCityShopId> RoomDoorPlaces;

	/** Whether someone's behaviour has them follow their routine now (FDreamCityFollowRoutineRule). */
	bool FollowsRoutine(uint32 Number) const;

	/** Shops' staff at their places behind their counters, of the rooms drawn near the players (City.md, Rooms; Life.md,
	 *  Routines): each place -- a point tagged "staff" and its shop's -- by who stands at it; and the shops by their points' tag. */
	TMap<int32, uint32> StaffAt;
	TMap<FName, int32> ShopsByTag;

	/** A shop's staff stood at each free place behind a counter whose shop they are at work at now, as the room is drawn; sent
	 *  home from it as their shift is over; let go of as the room is. */
	void TendStaff();

	/** Someone come out of a shop's door to a delivery van: where they came out and where they go to, on the walkways; whether
	 *  they are on their way to it, standing by it until when, the sim's time, or on their way back in. */
	struct FFetch
	{
		uint32 Number = 0;
		int32 DoorEdge = INDEX_NONE;
		double DoorDistance = 0.0;
		int32 VanEdge = INDEX_NONE;
		double VanDistance = 0.0;
		uint8 Stage = 0;
		double Until = 0.0;
	};
	TArray<FFetch> Fetches;

	/** Vans come to stand at a shop's door near the players, heard, for someone to come out to: where, and the shop's lot. */
	TArray<TPair<FVector, FDreamCityId>> FetchCalls;

	/** Those to come out made, those come out on with it: to the van, standing, back, and gone in at the door. */
	void TendFetches(TConstArrayView<FDreamCityViewer> Viewers);

	/** Whether someone finds their way as a keyholder does, through locked doors (Navigation.md, Doors): a shop's staff at work. */
	bool IsKeyholder(uint32 Number) const;

	/**
	 * Someone's reaction to a stimulus (Life.md, Reactions), on the crowd's clock: the incident and how strongly they felt it,
	 * what they do and which part of it -- a cowering one before they run, someone going to look on before they stand there --
	 * until when, and until when only a stronger stimulus takes them; when they spread it on (below 0, not); where the incident
	 * is, how far from it they run, and what they spread on of it.
	 */
	struct FReaction
	{
		int32 Incident = 0;
		EDreamCityReactionTier Tier = EDreamCityReactionTier::None;
		EDreamCityStimulusReaction Kind = EDreamCityStimulusReaction::None;
		uint8 Stage = 0;
		double Until = 0.0;
		double CoolUntil = 0.0;
		double SpreadAt = -1.0;
		FVector Origin = FVector::ZeroVector;
		double Away = 0.0;
		float Felt = 0.0f;
		int32 Hop = 0;
		EDreamCityStimulusSpread Spread = EDreamCityStimulusSpread::None;
		uint32 TurnBack = 0;

		/** Running: the walk edge they were on a step ago, to turn them back where they come onto one towards what they run
		 *  from; not kept over a save. */
		int32 OnEdge = INDEX_NONE;

		/** Looking on: the walkway off the incident they go to, its way there found in a step of its own (GawkRoutesPerStep);
		 *  not kept over a save, as by then it was. */
		FVector Ring = FVector::ZeroVector;
		bool bRouted = true;
	};
	TMap<uint32, FReaction> Reactions;

	/** What each one's behaviour orders, a reaction's laid over it (OrdersWith); and, after someone turned back for a reaction,
	 *  the turn their behaviour's orders had then and the one they turned with, so that it does not turn them again. */
	TMap<uint32, FDreamCityPersonOrders> BehaviourOrders;
	TMap<uint32, TPair<uint32, uint32>> TurnsKept;
	FDreamCityPersonOrders OrdersWith(uint32 Number, const FDreamCityPersonOrders& Base) const;
	void ApplyOrders(const FDreamCityAgentHandle& Handle, uint32 Number);

	/** Each step: who feels the stimuli in the world, and how they react -- as many as ReactionsPerStep, the rest the next --
	 *  what each reacting does next, and spreading what they ran from; those done, back to their way. */
	void TendReactions();
	void React(const FDreamCityAgentHandle& Handle, const FDreamCityPerson& Person, const FDreamCityStimulus& Stimulus, float Felt, double Distance);
	void EndReaction(const FDreamCityAgentHandle& Handle, uint32 Number);
	bool ReactionWayAway(const FDreamCityWayChoice& Choice, int32& OutWay) const;
	int32 GawkersNear(const FVector& Origin) const;
	TMap<int32, double> GatheringSaid;
	int64 ReactionSteps = 0;

	/** Those standing to look on, said to the world's agents as what is in the way (SetBlockers): what was last said. */
	uint32 GawkersSaid = 0;

	/** Whom the stimuli are felt by is looked at again as they change, while some were left over, and else every half a
	 *  second: the stimuli as last looked at, and whether some were left over. */
	int32 FeltRevision = -1;
	bool bFeltLeft = false;

	/** Each stimulus as it was last looked at all through -- where, how far, how strong -- and who about it had not yet taken
	 *  its incident, by its incident, hop and tag: one the same, with the same about it, is passed over till the every half a
	 *  second look. */
	TMap<uint32, uint32> LookedAt;
	double ReactionsTime = 0.0;

	/** The city's people out at Hour to the day's mean, for the density (bLifeDensity). */
	float LifeDensityAt(double Hour) const;

	/** The rain as the crowd last took it (Life.md, Rain): whether it rains, and how hard, 0 to 1. */
	bool bRaining = false;
	float Rain = 0.0f;

	/** Those new since the rain's paces were last laid over their orders: from this Number on. */
	uint32 RainPacedFrom = 0;

	/** Each step: the rain as it is now; as it starts or stops, the crowd's density and paces again, and those sat or stood out
	 *  in it, on their way to such a place, or looking on, gone somewhere dry. */
	void TendRain();

	/** Whether someone has an umbrella, by who they are; whether they carry it open now, as they are drawn at Pose; and whether
	 *  a place is out in the rain: a point someone uses not under a shelter nor a shop's. */
	bool HasUmbrella(uint32 Number) const;
	bool CarriesUmbrella(const FDreamCityPerson& Person, uint8 Pose) const;
	bool IsOpenToRain(int32 Place) const;

	/** How many of the crowd's people are out in the rain to as many as would be dry, at Hour. */
	float RainDensityAt(double Hour) const;

	/** Each kind's umbrella: far off, an index into UmbrellaMeshes, INDEX_NONE for none; near, its socket and pose. And each
	 *  umbrella's instances as placed, as last sent, and free. */
	TArray<int32> KindUmbrellas;
	TArray<FName> KindUmbrellaSockets;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UAnimSequenceBase>> KindUmbrellaPoses;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> UmbrellaMeshes;

	TArray<TArray<FTransform>> UmbrellaPlaced;
	TArray<TArray<FTransform>> UmbrellaSent;
	TArray<TArray<int32>> UmbrellaSpare;
	mutable float LifeMean = -1.0f;

	/** The residents out, by Number, as their lot and which of its residents; and those out, by lot and resident. */
	TMap<uint32, TPair<int32, int32>> ResidentsByNumber;
	TSet<TPair<int32, int32>> ResidentsOut;
	int64 TripSteps = 0;

	/** What a save gave back, for the crowd as it is made next. */
	TOptional<FDreamCityCrowdSaved> Restoring;

	/** What the density rules make of the ways, as the hour last had them: which rules held. */
	TArray<int32> DensityHeld;

	/** The hour the density was last worked out for, and its working out ahead as the shops open and shut. */
	double DensityHour = -1.0;
	UE::Tasks::TTask<FDreamCityDensity> DensityTask;
	bool bDensityTask = false;
	bool bDensityMade = false;

	/** The density rules that hold now, told to the crowd as they change. */
	void TendDensity();

	/** The trips, by people's Numbers; the first Number not yet seen; and what trips are drawn from. */
	TMap<uint32, FTrip> TripsByNumber;
	uint32 NextToSend = 0;
	uint64 TripSeed = 0;
	TSharedPtr<const FDreamCityPlaces> Places;

	/** People's behaviours. */
	UPROPERTY(Transient)
	FDreamCityBrains Brains;

	/** Its people's types as it was prepared (PersonTypes), and each kind's index among them; INDEX_NONE for the figure the
	 *  crowd makes when it names none. */
	UPROPERTY(Transient)
	TArray<FDreamCityPersonType> Types;
	TArray<int32> KindTypes;

	/** Each person's slot, by their Number, as the behaviours last ran; and those whose behaviour would not start. */
	TMap<int32, int32> SlotsByNumber;
	TSet<int32> Unstarted;

	/** Steps the behaviours have run at; and turn backs ordered, each a number of its own. */
	int64 ThinkSteps = 0;
	uint32 TurnBacks = 0;

	/** Telling what the behaviours told: none of it is sent back to them. */
	bool bFlushing = false;

	FDelegateHandle Hearing;

	/** The name its people stir the fallen leaves by (DreamCity::Leaves::AddStirSource). */
	FName StirName;
	TSharedPtr<const FDreamCityLaneGraph> Lanes;

	/** How each kind's mesh is put on a person's feet, and how much room they take; how tall it stands; and how many of the
	 *  ways of being someone at a point is in -- sitting, leaning, lying -- its material has frames for. */
	TArray<FTransform> MeshPlacements;
	TArray<double> MeshHeights;
	TArray<int32> MeshPoses;

	/** Where someone far off at a point is drawn, their kind's mesh with no frame for how they are there: made to look so. */
	FTransform PlaceholderPose(int32 Kind, uint8 Pose, const FTransform& At, const FDreamCityPerson& Person) const;

	/** The pose someone reacting is drawn in far off (Life.md, Reactions): running 4, cowering 5, a phone up 6 -- calling it in,
	 *  or half of those looking on, filming it; 0 for none. And the kind of the Poses near the players play for it. */
	uint8 ReactionPoseOf(uint32 Number) const;
	static FName ReactionPoseKind(uint8 Pose);

	/** Where someone reacting looks, standing: the origin of what they look at, look on at or call in; null for none. */
	const FVector* ReactionLookedAt(uint32 Number) const;

	/** Each slot's instance: the person it was drawn for, by number, and its kind and instance. */
	struct FDrawn
	{
		uint32 Number = MAX_uint32;
		int32 Kind = INDEX_NONE;
		int32 Instance = INDEX_NONE;

		/** The instance of their kind's umbrella held up with them; INDEX_NONE for none. */
		int32 Umbrella = INDEX_NONE;
	};
	TArray<FDrawn> Drawn;
	TArray<TArray<int32>> Spare;

	/** The umbrella drawn with someone, put away: its instance hidden, for the next. */
	void PutUmbrellaAway(FDrawn& Instance);
	TArray<TArray<FTransform>> Placed;

	/** What each kind's instances, and their custom data, were last sent as: only what changed is sent again. */
	TArray<TArray<FTransform>> Sent;
	TArray<TArray<float>> SentData;
	TArray<TArray<float>> PlacedData;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMesh>> KindMeshes;
	TArray<TSubclassOf<AActor>> KindClasses;

	/** What a person near the players is doing, as their actor. */
	enum class ENearState : uint8
	{
		/** Walked by the crowd. */
		Walking,

		/** Running out of a vehicle's way. */
		Dodging,

		/** Hit, reacting on its own. */
		Reacting,

		/** Up again, walking back to the walkways. */
		Returning,
	};

	/** Each slot's actor: the person it is for, by number. */
	struct FNear
	{
		uint32 Number = MAX_uint32;
		int32 Kind = 0;
		TWeakObjectPtr<AActor> Actor;
		ENearState State = ENearState::Walking;

		/** Seconds left dodging; seconds before it can be hit again. */
		double Left = 0.0;
		double Untouchable = 0.0;

		/** Dodging, the way it runs. */
		FVector Away = FVector::ZeroVector;

		/** Going back to the walkways: the way there, the point of it it heads for, where it was found to, and how long ago. */
		TArray<FVector> WayBack;
		int32 WayStep = 0;
		FVector WayTo = FVector::ZeroVector;
		double WayAge = 0.0;

		/** Off the walkways on its own feet -- dodging, going back -- where they were a step ago and are at this one, the way
		 *  it faces and how fast it goes: drawn between the two. */
		FVector Was = FVector::ZeroVector;
		FVector At = FVector::ZeroVector;
		FRotator Facing = FRotator::ZeroRotator;
		float Pace = 0.0f;
	};
	TArray<FNear> Near;

	/** Whether a way back to the walkways can be found, and the points of one from From to To. */
	bool CanFindWays() const;
	bool FindWay(const FVector& From, const FVector& To, TArray<FVector>& OutWay, bool bKeyholder = false) const;

	/** Actors put away, by kind; and every actor the crowd made. */
	TArray<TArray<TWeakObjectPtr<AActor>>> Pool;

	UPROPERTY(Transient)
	TArray<TObjectPtr<AActor>> MadeActors;

	/** What a game added that moves among the people, with half its size, and where it was last frame for its velocity. */
	struct FAdded
	{
		TWeakObjectPtr<AActor> Actor;
		FVector HalfSize = FVector::ZeroVector;
		FVector Last = FVector::ZeroVector;
		FVector Velocity = FVector::ZeroVector;
		bool bSeen = false;
	};
	TArray<FAdded> Added;

	TWeakObjectPtr<UDreamCityTrafficComponent> GivenTraffic;
	TOptional<TArray<FDreamCityViewer>> GivenViewers;
};
