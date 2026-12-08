// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "DreamCityShotTour.generated.h"

class ACameraActor;
class UDreamCityTrafficComponent;
class UMaterialInterface;
class UStaticMeshComponent;

/**
 * A tour of a map for pictures of it. With -DreamCityShots=<file> on the command line, the game's first player stops
 * playing -- its pawn goes, and what it had on the screen -- and its view is put, in turn, at each place the file lists,
 * one a line:
 *
 *     name X Y Z Pitch Yaw [FieldOfView] [h=<hour>] [at=<s>]
 *
 * in centimetres and degrees, # starting a comment; h= holds the city's clock at that hour (UDreamCityAgentsSubsystem::
 * HoldHourOfDay) from that place on -- its shops open or shut, its lights, its people as that hour has them. At each it waits until the world's cells round it have streamed in
 * and then Settle seconds more (-DreamCityShotSettle=, 4 by default), for meshes, shaders and exposure to settle, and
 * saves what it sees to Saved/DreamCityShots/<name>.png; after the last the game quits. Without the switch it is never made.
 *
 * -DreamCityShotSun=<degrees> stands the level's sun that high above the horizon -- below it for a night -- before the
 * first picture, the sky's light caught again at each place; -DreamCityShotExposure=<EV100> fixes the camera's exposure
 * there, where the eye's adapting to the dark would light a night as day.
 *
 * -DreamCityShotMove=<frames>,<cm/s>[,<frames a second>] moves the camera, once it has settled at each place, straight ahead
 * along the ground at that speed for that many frames, the game stepped a fixed time each frame (30 a second unless said)
 * from the start, saving every frame to <name>_m<frame>.png in place of the one picture: for what a renderer carries from
 * frame to frame -- a smear, noise -- as the view moves. -DreamCityShotEvery=<n> saves only every n-th of them, and the last.
 *
 * A car_sent_<k>_* shot is aimed at the vehicle the k-th entry of -DreamCityShotDispatch sent (from 1), once it is sent,
 * wherever it is, and with -DreamCityShotMove the camera keeps high behind it all through the frames, looking on down
 * its way: how it goes by what is in its way, round corners and to where it stands.
 *
 * A city whose clock is held -- -DreamCityHour, the first place's h= -- or follows a time source is dealt again for that
 * hour once its first place has streamed in, before its first picture (UDreamCityAgentsSubsystem::RedealCity, the people
 * seen too), the first place's h= held again first -- the city's night sets the clock to its sun's hour the first time it
 * looks, after the tour held it: the hour was set as the game began, before the shops looked at their doors and the crowds
 * had anyone to deal, and they would show it only at the next place. The first picture then waits 2 s more, and until the city's people have
 * held their number half a second -- 15 s at most.
 *
 * -DreamCityShotWalk=<X>,<Y>;<X>,<Y>;... keeps the player's pawn, seen and on the ground -- a test player in its place where
 * the game gives the player no character to walk -- and as the first place has settled, the ground under the walk streamed in,
 * stands it at the first point facing the second and -- the first place's picture taken as it sets off -- walks it from point to point
 * at -DreamCityShotWalkSpeed= cm/s (150 unless said), stopping at the last: what it treads on is trodden as a player treads
 * (DreamCityTrails.h). A shot with at=<s> among its words waits as well until it has walked that long, so pictures of the
 * same place tell what a walk left there and how it springs back: before, as it goes, and seconds after.
 *
 * -DreamCityShotRooms=<cm> shows the rooms of the shops whose door is within that of a place the tour goes, as the city's
 * room component (UDreamCityInteriorComponent) shows one near a player -- furnished, its shop's front made clear, a light in
 * it, its seats -- every place looked from at once and every such room laid before the first picture.
 *
 * -DreamCityShotSpawn=<mesh>@<X>,<Y>,<Z>,<Yaw>;... stands a static or skeletal mesh at each place before the first picture:
 * for a mesh of a pack to be seen in a city's light and weather without a map of its own.
 *
 * -DreamCityShotVehicles=<mesh>[@<actor class>][*<weight>][!<paint>],... with -DreamCityShotAgents: the cars of the traffic
 * the tour gives a city, in place of the host's own (the bus stays), each the actor it is near the players, how often it
 * comes among the others and how it is painted -- Auto, Palette or Livery, as a kind's Paint -- where given. A car_* shot is aimed at the nearest of them; -DreamCityShotCarClass=<part of a class's
 * name> aims it only at a vehicle drawn as an actor whose class's name holds it -- one kind's, not the bus's;
 * -DreamCityShotLamps=<bits> puts on those of its lights as well, DreamCity::Traffic::VehicleFlags, whatever the traffic has
 * on: its brake lights, turn signals, reversing and extra lamps, which the traffic lights none of; and
 * -DreamCityShotPlate=<material> gives its plates -- the slot named Plate of each of its meshes -- that material: a picture
 * that is not the same mirrored, to tell from car_plate_front_* and car_plate_rear_* whether they read the right way round.
 *
 * A pose_far_<kind>_* shot -- seat, lean or lie -- is aimed, once someone of the crowd is settled so, at the one nearest
 * its place, from before them a little to their side (lying, from beside them), every person drawn as from far off; a
 * pose_near_<kind>_* shot after it frames the same one, if still there, as the actor they are near (-DreamCityCrowdActors);
 * a pose_distant_<kind>_* one, 70 m off the first clear way round. What the far poses of a population's people are drawn
 * by, and whether they agree with its near ones.
 */
UCLASS()
class UDreamCityShotTour final : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

private:
	struct FShot
	{
		FString Name;
		FVector Location = FVector::ZeroVector;
		FRotator Rotation = FRotator::ZeroRotator;
		float FieldOfView = 90.0f;

		/** The hour the city's clock is held at for it, h=21.5 among its words; none, as it runs. */
		TOptional<float> Hour;

		/** at=<s>: not taken before the walk (-DreamCityShotWalk) has gone on that long. */
		TOptional<double> At;

		/** round=<1..4>, gates=<anchor>[,...], knock=<anchor>:<tag>@VX,VY,VZ[;...]: as -DreamCityShotRound, -DreamCityShotGates
		 *  and -DreamCityShotKnock do, done as the tour comes to the shot -- so one run takes every round's pictures. */
		int32 Round = 0;
		FString Gates;
		FString Knock;

		/** look=<peel>,<cracks>,<glitch>,<damage>: every round looks so, from a round set made for it; look=<path>: the round
		 *  set asset at path; look=default: none, as DreamCity::RoundLook::Default says. Stays so for the shots after it. */
		FString Look;
	};

	TArray<FShot> Shots;
	int32 Current = INDEX_NONE;

	/** -DreamCityShotStimulus=<Tag>@X,Y,Z,T;...: each a stimulus reported there T s into the tour (Life.md, Reactions) -- its
	 *  tag whole or under DreamCity.Stimulus. -- and -DreamCityShotRain=<0 to 1>, the rain set as the tour begins (Life.md,
	 *  Rain). And how long the tour has gone on, s. */
	struct FStimulusAt
	{
		FString Tag;
		FVector Location = FVector::ZeroVector;
		double At = 0.0;
		bool bReported = false;
	};
	TArray<FStimulusAt> Stimuli;
	double TourTime = 0.0;

	/** -DreamCityShotDispatch=<Duty>@X,Y,Z,Seconds[,Dwell];...: vehicles of a duty sent somewhere so far into the tour
	 *  (UDreamCityTrafficComponent::Dispatch), standing there Dwell seconds; and the numbers of those sent, to tell of.
	 *  <Duty>@sent<k>+<cm>,Seconds[,Dwell] sends it, once the vehicle the k-th entry sent stands, that far on along its lane,
	 *  short of the lane's end: one sent there comes along the lane past it. <Duty>@mid<X>,Y,Z,... sends it 30 m along the longest
	 *  lane within 150 m of there (a third of the way along one shorter than 90 m). */
	struct FDispatchAt
	{
		FString Duty;
		FVector Location = FVector::ZeroVector;
		int32 AfterSent = INDEX_NONE;
		double Ahead = 0.0;
		int32 Number = INDEX_NONE;
		bool bMidLane = false;
		double At = 0.0;
		double Dwell = 90.0;
		bool bSent = false;
	};
	TArray<FDispatchAt> Dispatches;
	TArray<int32> Dispatched;
	/** The move frame the last was sent on: each frame told of for a while after. */
	int32 SentOnFrame = INDEX_NONE;

	/** -DreamCityShotPark=<In|Out>@X,Y,Z,Seconds;...: so far into the tour, the nearest vehicle coming to a free spot by its
	 *  lane near there parks in it, or the car parked in the spot nearest there leaves it (UDreamCityTrafficComponent::
	 *  ParkVehicle, LeaveSpot) -- both sliding where the camera sees them. */
	struct FParkAt
	{
		bool bIn = true;
		FVector Location = FVector::ZeroVector;
		double At = 0.0;
		bool bDone = false;
	};
	TArray<FParkAt> Parks;
	void TendStimuli(UWorld& World, float DeltaTime);

	/** Seconds at the current place, and since its cells all streamed in; frames since a picture was asked for. */
	double Waited = 0.0;
	double Streamed = 0.0;
	int32 Asked = INDEX_NONE;

	double Settle = 4.0;
	bool bSetUp = false;

	/** Where the tour stands the sun, degrees above the horizon, and the camera's exposure, EV100, if it does. */
	TOptional<double> Sun;
	TOptional<double> Exposure;
	bool bDone = false;

	/** Whether the tour gives a city actor with none of its own traffic and trains, and the trains' headway, s, if it says. */
	bool bAgents = false;
	double Headway = 0.0;

	/** How likely the shot crowd's people are to cross away from the crossings; below 0, as the component has it. */
	double Jaywalk = -1.0;

	/** -DreamCityShotLamps: the lights of the car aimed at put on as well, DreamCity::Traffic::VehicleFlags bits; none unless said. */
	uint32 LampsOn = 0;

	/** -DreamCityShotPlate: what the plates of the car aimed at are given; none unless said. */
	UPROPERTY()
	TObjectPtr<UMaterialInterface> PlateMaterial;

	/** A shot named near_*: the camera moved, as it settles, to behind whoever of the crowd is nearest where it stands. */
	bool bAimed = false;

	/** A shot named pose_far_<kind>_* or pose_near_<kind>_* -- seat, lean, lie: the one of the crowd last framed so, framed
	 *  again by a pose_near_ shot of the same kind while they are still there. */
	TWeakObjectPtr<class UDreamCityCrowdComponent> PoseCrowd;
	int32 PoseSlot = INDEX_NONE;
	uint8 PoseKind = 0;

	/** A navigation mesh built round the camera, the city marked on it; and a way over it found from Path's first point to
	 *  its second at each shot, told point by point with the area each is in. */
	bool bNavMesh = false;
	TArray<FVector> Path;

	/** -DreamCityShotMove: how many frames the camera moves at each place, how fast, cm/s, and the frames it is in now. */
	int32 MoveFrames = 0;
	double MoveSpeed = 0.0;

	/** -DreamCityShotEvery: of the frames moved, every this many saved -- and the last. */
	int32 SaveEvery = 1;
	int32 Moved = INDEX_NONE;

	/** -DreamCityShotReactingNear: how near the camera those reacting to a stimulus are counted apart, cm -- the ones its
	 *  pictures show (20 m). */
	double ReactingNear = 2000.0;

	/** -DreamCityShotWalk: the points the player's pawn walks through, how fast, cm/s, the one it walks to now, and how long,
	 *  s, it has walked -- below 0 before it sets off. */
	TArray<FVector2D> Walk;
	double WalkSpeed = 150.0;
	int32 WalkNext = INDEX_NONE;
	double Walked = -1.0;

	/** A character for the player to walk, its own pawn if it is one, else a test player it is given; stood at the walk's
	 *  first point; and walked a frame on. */
	class ACharacter* WalkerOf(APlayerController& Player) const;
	void StandWalker(APawn& Pawn) const;
	void TendWalk(UWorld& World, float DeltaTime);

	/** Whether the city is dealt and settled for its held hour, or follows none, before the first picture: dealt again
	 *  once, then waited for. */
	bool HourReady(UWorld& World, float DeltaTime);
	bool bHourReady = false;
	bool bRedealt = false;
	double HourWaited = 0.0;
	int32 PeopleWas = INDEX_NONE;
	double PeopleSteady = 0.0;

	UPROPERTY()
	TObjectPtr<ACameraActor> Camera;

	/** The car a car_* shot is aimed at: its traffic, its slot there and its number; and how long, s, the camera is still
	 *  to keep beside it before the frames begin, as a car made a body near the camera settles on its wheels. */
	TWeakObjectPtr<UDreamCityTrafficComponent> AimedTraffic;
	int32 AimedSlot = INDEX_NONE;
	uint32 AimedNumber = 0;
	double AimWait = 0.0;

	/** Its actor as last seen: a wreck the traffic has let go of is still told of. */
	TWeakObjectPtr<AActor> AimedActor;

	/** Where the aimed car was at the last picture, to tell how fast it went between. */
	TOptional<FVector> AimedWasAt;

	/** Bars put on the aimed car's wheel bones, so its pictures show whether they turn and steer. */
	TArray<TWeakObjectPtr<UStaticMeshComponent>> WheelMarks;

	/** Where the aimed car is now, and its actor if it has one; false when it is gone. */
	bool AimedCarNow(FTransform& Them, AActor*& Actor) const;

	/** The camera by the aimed car as the shot's name says, never behind a wall. */
	void PlaceByCar(UWorld& World, const FTransform& Them, const AActor* Actor);

	/** Bars on each wheel bone of the aimed car, once it is a wheeled body. */
	void MarkWheels(AActor* Actor);

	/** A block in the aimed car's way, the car pushed at it, the camera on them. */
	void Crash(UWorld& World, const FTransform& Them, AActor* Actor);

	/** A hit on the pushed car: how much it changed its speed, and how far its panels' bones are from it. */
	UFUNCTION()
	void OnCrashHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComponent, FVector NormalImpulse, const FHitResult& Hit);

	/** Takes the first player off the game and onto the tour's camera; false until there is a player. */
	bool SetUp(UWorld& World);

	/** Puts the camera at the shot. */
	void Place(const FShot& Shot);
};
