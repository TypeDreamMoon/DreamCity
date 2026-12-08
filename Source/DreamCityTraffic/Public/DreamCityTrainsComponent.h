// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "DreamCityAgents.h"
#include "DreamCityBehaviour.h"
#include "DreamCityAgentsState.h"
#include "DreamCityRiders.h"
#include "DreamCityTrains.h"
#include "GameFramework/Actor.h"
#include "StateTreeReference.h"
#include "DreamCityTrainsComponent.generated.h"

class UDreamCityData;
class UInstancedStaticMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;

/** A train's car near the players: its mesh, which collides, moved along its track; it pushes what it meets and is not pushed. */
UCLASS(NotPlaceable, ClassGroup = "Dream City")
class DREAMCITYTRAFFIC_API ADreamCityTrainCar : public AActor
{
	GENERATED_BODY()

public:
	ADreamCityTrainCar();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dream City")
	TObjectPtr<UStaticMeshComponent> Look;
};

/** What the trains of one of a city's rail lines do, by its name: a train's StateTree, with what its parameters are for
 *  the line. */
USTRUCT(BlueprintType)
struct DREAMCITYTRAFFIC_API FDreamCityLineBehaviour
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	FName Line;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City", meta = (Schema = "/Script/DreamCityTraffic.DreamCityTrainSchema"))
	FStateTreeReference Behaviour;
};

/** A train standing still at a station's platform (UDreamCityTrainsComponent::bStatic): at the station of the city named
 *  Station -- of the line named Line, or of the first line with one so named where Line is None -- on Track, 0 or 1 (0 to the
 *  right of the line as it is drawn, 1 to the left; a single track's is 0), facing the way trains go on it. */
USTRUCT(BlueprintType)
struct DREAMCITYTRAFFIC_API FDreamCityTrainStand
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	FName Station;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City", meta = (ClampMin = "0", ClampMax = "1"))
	int32 Track = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	FName Line;
};

/** What trains keep over a save: how late each runs, and how fast through its timetable, by Number. And who goes by them. */
USTRUCT()
struct DREAMCITYTRAFFIC_API FDreamCityTrainsSaved
{
	GENERATED_BODY()

	UPROPERTY(SaveGame)
	TArray<double> Delays;

	UPROPERTY(SaveGame)
	TArray<double> Rates;

	/** The people going by train -- on the stairs, on the platforms, in the cars -- and how long each train has stood where it
	 *  stands: for the trains to go on from there. Empty, or written for other lines, none are on them. */
	UPROPERTY(SaveGame)
	TArray<uint8> Moving;
};

/**
 * The trains on a city's rail lines (DreamCityTrains.h). Add it to a city's actor (its City is then the actor's), or to any
 * actor with City set. Each line has as many trains as its round and the headway ask, each of Cars cars of CarMesh, going
 * by the timetable from the moment the trains are made. Far off a car is an instance of its mesh; within ActorRadius of a
 * player, at most MaxActors of them, the nearest, it is an actor that collides. A train of a line with a behaviour runs it
 * (DreamCityBehaviour.h, DreamCityTrainBehaviour.h), hears it come to stations and leave them, and says what it does off its
 * timetable: stands longer at a station or not at all, is held, slowed or stopped (FDreamCityTrainRuns); one late keeps its
 * distance from the one ahead.
 */
UCLASS(ClassGroup = "Dream City", meta = (BlueprintSpawnableComponent, DisplayName = "Dream City Trains"))
class DREAMCITYTRAFFIC_API UDreamCityTrainsComponent : public USceneComponent, public IDreamCityBehaviourHost, public IDreamCityAgentsSaved
{
	GENERATED_BODY()

public:
	UDreamCityTrainsComponent();

	/** The baked city whose lines the trains run on; when unset, the city actor's this is on. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	TObjectPtr<UDreamCityData> City;

	/** A car: its front along +X, its wheels on the bottom of its bounds, its length its bounds'. With none, a box the size of
	 *  a railcar. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Trains")
	TObjectPtr<UStaticMesh> CarMesh;

	/** How many cars a train has, and the gap between two. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Trains", meta = (ClampMin = "1", ClampMax = "16"))
	int32 Cars = 4;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Trains", meta = (Units = "cm", ClampMin = "0"))
	float CarGap = 100.0f;

	/** About how long between one train and the next, and how long a train stands at a station. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Trains", meta = (Units = "s", ClampMin = "10"))
	float Headway = 240.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Trains", meta = (Units = "s", ClampMin = "0"))
	float Dwell = 25.0f;

	/** How long before a train reaches a level crossing its gates are down, s: 30 m short of it at the least, and until its
	 *  tail is past (DreamCity::Transit::CrossingClosed). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Crossings", meta = (Units = "s", ClampMin = "0"))
	float CrossingWarning = 20.0f;

	/** Whether the level crossing of Index in the city's crossings is closed now: a train coming up to it or over it. */
	bool IsCrossingClosed(int32 Index) const;

	/** How fast trains speed up and slow down, cm/s²; how fast they go at most is their line's class's. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Trains", meta = (ClampMin = "1"))
	float Acceleration = 100.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Trains", meta = (ClampMin = "1"))
	float Braking = 100.0f;

	/** Where in their rounds the trains start, with the city's seed. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	int32 Seed = 0;

	/** Whether cars near the players are actors that collide; within ActorRadius, at most MaxActors of them, the nearest. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Near")
	bool bActors = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Near", meta = (Units = "cm", ClampMin = "0"))
	float ActorRadius = 15000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Near", meta = (ClampMin = "0"))
	int32 MaxActors = 40;

	/** What every train does whose line has no behaviour of its own in LineBehaviours: a train's StateTree. Unset, and none
	 *  of the lines', trains do nothing but keep their timetable. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Behaviour", meta = (Schema = "/Script/DreamCityTraffic.DreamCityTrainSchema"))
	FStateTreeReference Behaviour;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Behaviour")
	TArray<FDreamCityLineBehaviour> LineBehaviours;

	/** How many times a second the behaviour of a train far off runs; one with a car near the players runs every tick. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Behaviour", meta = (Units = "Hz", ClampMin = "0"))
	float FarThinkRate = 1.0f;

	/** How long people take up or down a station's stairs; how long they wait on a platform for a train going their way before
	 *  they give up and go back down; and within how far of a player those on platforms and in cars are drawn. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Passengers", meta = (Units = "s", ClampMin = "0"))
	float ClimbTime = 20.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Passengers", meta = (Units = "s", ClampMin = "0"))
	float MaxWait = 900.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Passengers", meta = (Units = "cm", ClampMin = "0"))
	float RiderRadius = 20000.0f;

	/**
	 * Whether the trains stand still: only those StandAt names, each at its station's platform with its middle at the
	 * station's, as long as it is set. None of them goes, none of their behaviours runs, no level crossing closes and nobody
	 * boards (Board says no); their cars near the players are actors that collide all the same. The clock runs on: set back
	 * (SetStatic), the trains are where their timetable has them at its time, and go on by it. A setting, not kept over a save.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Static")
	bool bStatic = false;

	/** The trains standing still while bStatic is: a station named that no line of the city has is warned of and passed by. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Static")
	TArray<FDreamCityTrainStand> StandAt;

	/** Stands the trains still at StandAt, or sets them going by their timetable again from the clock's time: made again as
	 *  they are next ticked. */
	UFUNCTION(BlueprintCallable, Category = "Dream City")
	void SetStatic(bool bInStatic);

	/** How many trains there are, on every line. */
	UFUNCTION(BlueprintCallable, Category = "Dream City")
	int32 NumTrains() const;

	/** How many cars are actors. */
	UFUNCTION(BlueprintCallable, Category = "Dream City")
	int32 NumCarActors() const;

	/** Seconds since the trains were made: where each is follows from it, and from how late each is. */
	UFUNCTION(BlueprintCallable, Category = "Dream City")
	double GetTime() const
	{
		return Time;
	}

	/** Puts the trains where the timetable has them at Time, every one on time and told nothing. */
	UFUNCTION(BlueprintCallable, Category = "Dream City")
	void SetTime(double InTime);

	/** Points of view to keep the cars near as actors instead of the players': a camera with no player, or a test. */
	void SetViewers(TArray<FDreamCityViewer> InViewers);
	void ClearViewers();

	/** The baked city its trains run on: City, or the city actor's this is on. */
	UDreamCityData* GetCity() const
	{
		return SourceCity();
	}

	/** Each line's trains, in the city's order of lines; empty until they are made. */
	const TArray<FDreamCityTrainLine>& GetLines() const
	{
		return Lines;
	}

	/** The instances the cars are drawn with. */
	UInstancedStaticMeshComponent* GetMesh() const
	{
		return Mesh;
	}

	/** Where the train of Number -- counted over every line's trains, in order -- is now, and its line and which of the line's
	 *  trains it is. False when there is none such. */
	bool PlaceOfTrain(int32 Number, FDreamCityTrainPlace& OutPlace, int32& OutLine, int32& OutTrain) const;

	/** How late the train of Number is now, s; 0 when there is none such. */
	double GetDelay(int32 Number) const;

	/**
	 * Takes someone of a crowd, From, at a station's way up, to ride to Destination, a station of the same line: up the stairs
	 * to the platform of the track whose trains go there the shorter way, onto the first of them that stands there, and down at
	 * the other end, handed back to From (IDreamCityRiders). One already on the platform on OnSide (+1 or -1, its stairs walked)
	 * waits there -- for the trains beside it round a loop, and crossing to the other platform out of sight on an open line
	 * where they go the other way; and one who gets off where stairs come up to the platform is handed back on it at once.
	 * False where the two are not stations of one line with trains.
	 */
	bool Board(UObject* From, int32 Kind, FName Who, int32 Station, int32 Destination, int32 OnSide = 0);

	/** The people going by train, as they are now. */
	const TArray<FDreamCityPassenger>& GetPassengers() const
	{
		return Passengers;
	}

	virtual FInstancedStruct CaptureAgents() const override;
	virtual void RestoreAgents(const FInstancedStruct& State) override;

	/** How many people going by train are in State. */
	UFUNCTION(BlueprintCallable, Category = "Dream City")
	int32 NumPassengers(EDreamCityPassengerState State) const;

	/** The trains as they run, off their timetables or on them. */
	const FDreamCityTrainRuns& GetRuns() const
	{
		return Runs;
	}

	virtual EDreamCityAgentKind GetAgentKind() const override
	{
		return EDreamCityAgentKind::Train;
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

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void OnRegister() override;
	virtual void OnUnregister() override;

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
#endif

private:
	UDreamCityData* SourceCity() const;
	bool Prepare();
	void Discard();

	/** Stands each line's trains still where StandAt says, warning of those it cannot (bStatic). */
	void StandStill(const UDreamCityData& Data);

	/** Of Data's stations, the one Stand names; INDEX_NONE where none is. */
	static int32 StationOf(const UDreamCityData& Data, const FDreamCityTrainStand& Stand);

	/** The clock's time the trains are made again at, set going or stood still (SetStatic). */
	TOptional<double> ResumeAt;

	/** Every car where the timetable has it now: an instance, or an actor near the players. */
	void Place(TConstArrayView<FDreamCityViewer> Viewers, bool bTeleport);

	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> Mesh;

	/** The level crossings' gates: a post on each side of each road where it comes up to the line, and a boom from it over the
	 *  lanes coming up there -- up, or across them while the crossing is closed; two red lamps on each post, facing the lanes,
	 *  lit by turns while it is closed; and which are closed. */
	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> Gates;
	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> Lamps;
	TArray<FTransform> BoomsUp;
	TArray<FTransform> BoomsDown;
	TArray<int32> BoomCrossings;
	int32 FirstBoom = 0;
	TArray<FTransform> LampsLit;
	int32 LampPhase = INDEX_NONE;
	TArray<bool> CrossingsClosed;

	/** Makes the gates; and every tick, closes and opens them. */
	void MakeGates(const UDreamCityData& Data);
	void TendGates();

	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> CarLook;

	/** How the car's mesh stands on its place: moved and scaled to stand its bounds on the rails, centred. */
	FTransform CarPlacement;

	TArray<FDreamCityTrainLine> Lines;
	double Time = 0.0;

	/** The city and revision the trains were made for. */
	TWeakObjectPtr<UDreamCityData> PreparedCity;

	/** The platforms, by station and side, whose stairs the crowd walks: no climbing out of sight to or from them. */
	TSet<TPair<int32, int32>> WalkedPlatforms;

	/** How long getting down from a station's platform on Side takes out of sight: none where its stairs are walked. */
	double DescentOf(int32 Station, int32 Side) const;
	int32 PreparedRevision = INDEX_NONE;

	/** The round of the city's clock the trains were made in. */
	int32 PreparedRound = INDEX_NONE;

	/** The station each train stood at last tick, by its number over every line and train; INDEX_NONE between stations. */
	TArray<int32> StoodAt;

	/** Tells the city's agents of the trains that came to a station since last tick, and those that left one, and the trains'
	 *  behaviours. */
	void TellStations();

	/** Whether any line's trains have a behaviour; the behaviour a line's trains run, null when none. */
	bool HasBehaviours() const;
	const FStateTreeReference* BehaviourOf(int32 Line) const;

	/** Runs the trains' behaviours that are to run this step -- those with a car near the players every step, those far off at
	 *  their rate, each at a step of its own -- and tells the trains what their rules say. */
	void Think(TConstArrayView<FDreamCityViewer> Viewers, double DeltaTime);

	/** What a train does at the station it comes to, as its behaviour says; as the timetable says without one. */
	FDreamCityStationStop ArriveByBehaviour(int32 Number, int32 Station);

	/** Where a train is on its timetable now: at the clock's time, behind it by how late it is. */
	double TimetableOf(int32 Number) const
	{
		return Runs.TimetableOf(Number, Time);
	}

	/** The trains as they run, stepped a fixed step at a time; steps their behaviours have run at. */
	FDreamCityTrainRuns Runs;
	FDreamCityFixedStep RunClock;
	int64 ThinkSteps = 0;

	/** The trains' behaviours, by the trains' Numbers. */
	UPROPERTY(Transient)
	FDreamCityBrains Brains;

	/** How long each train has stood at its station, by Number. */
	TArray<double> Standing;

	/** What a save gave back, for the trains as they are made next. */
	TOptional<FDreamCityTrainsSaved> Restoring;

	/** Writes who goes by train to Ar, as they are; or, the trains just made, takes them back from one: false, and none on
	 *  them, where it was written for other lines or stations, or any of it is amiss. */
	bool SerializeMoving(FArchive& Ar);

	/** The people going by train, and how many the trains have taken. */
	TArray<FDreamCityPassenger> Passengers;
	int32 PassengersMade = 0;

	/** Up and down the stairs, onto the trains going their way and off at their stations, back to their crowds at the street. */
	void TendPassengers();

	/** Those on platforms and in cars near the players, drawn as their crowds draw them. */
	void DrawPassengers(TConstArrayView<FDreamCityViewer> Viewers);

	/** Where someone waiting stands on a station's platform, facing the track. */
	FTransform PlatformSpot(const FDreamCityPassenger& Passenger) const;

	/** The instances people going by train are drawn with, by mesh. */
	UPROPERTY(Transient)
	TMap<TObjectPtr<UStaticMesh>, TObjectPtr<UInstancedStaticMeshComponent>> RiderMeshes;

	/** The cars that are actors, by their number counted over every line, train and car; and those put away. */
	TMap<int32, TWeakObjectPtr<ADreamCityTrainCar>> Actors;
	TArray<TWeakObjectPtr<ADreamCityTrainCar>> Pool;

	UPROPERTY(Transient)
	TArray<TObjectPtr<ADreamCityTrainCar>> MadeActors;

	TOptional<TArray<FDreamCityViewer>> GivenViewers;
};
