// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "DreamCityCrowdPerson.h"
#include "DreamCityId.h"
#include "Subsystems/WorldSubsystem.h"
#include "DreamCityTestPlayer.generated.h"

class UAnimSequence;
class UDreamCityInteractorComponent;
struct FDreamCityPersonPose;

/**
 * The host's placeholder of what a game does with what a player sits on (UDreamCityInteractorComponent): a mannequin that,
 * told to (E, possessed; Sit, not), takes the seat, rail or bench before it -- stepping to where it is come to from and
 * 0.3 s onto it, by the host's poses made by code (DreamCityTestPoses.h) -- and gets up again. With a piece that may be
 * carried before it nearer than any point, E picks it up into the interactor's hold, and again puts it down before it;
 * T throws what it carries. Carrying, it is posed so by the host's poses: in both hands before its chest, where its
 * interactor holds it; in one hand at its side, held at the hand itself. To see that it is where it should be, not to look
 * like anyone sitting.
 */
UCLASS()
class ADreamCityTestPlayer : public ACharacter
{
	GENERATED_BODY()

public:
	ADreamCityTestPlayer();

	/** Takes what is before it, if anything is; false where nothing is, or it is not to be had. */
	bool Sit();

	/** Picks up the piece before it that may be carried, posed and holding it as its hands are -- both, or one; false where
	 *  there is none, or it is not to be had. */
	bool PickUpBefore();

	/** Gets up from what it holds. */
	void Stand();

	void ToggleSit();

	/** Kicks what is before its feet, a city's piece that moves (UDreamCityInteractionSubsystem::Kick): F. */
	void KickAhead();

	/** Throws what it carries ahead (UDreamCityInteractorComponent::ThrowCarried): T. */
	void ThrowCarried();

	/** Its feet put there, turned so, its capsule over them. */
	void PutFeet(const FTransform& Feet);

	bool IsSat() const
	{
		return bSat;
	}

	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	TObjectPtr<UDreamCityInteractorComponent> Interactor;

	virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void BeginPlay() override;

private:
	/** What it carried put down, thrown or taken from it: stood as it stands, its hands free. */
	UFUNCTION()
	void HearLetGo(const FDreamCityPieceFocus& Piece);
	/** What it sat on lost to it -- its piece knocked over or broken: stood up at once where it came on to it from. */
	UFUNCTION()
	void HearLost(const FDreamCitySpotFocus& Held, EDreamCitySpotLoss Why);
	/** Moved over 0.3 s from From to To, its feet there; and what it plays there. */
	void MoveTo(const FTransform& Feet, UAnimSequence* Play);

	FTransform From;
	FTransform To;
	double Moving = -1.0;
	bool bSat = false;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> Pose;
};

/**
 * The host's poses at work, with -DreamCityPoses or -DreamCitySitDemo on the command line: as a game world begins, every crowd
 * of it whose people have none for a kind of point is given the host's, made by code for the mannequins' skeleton; and with
 * -DreamCitySitDemo=<X>,<Y>,<Z>,<Yaw>[,<kind>];... a placeholder player stands at each place, facing that way, and two seconds
 * on sits on what is before it -- of that kind alone, where given -- each a player of its own, for a tour of pictures to see. Without either it is never made: what a
 * test observes comes from the plugins under test.
 */
UCLASS()
class UDreamCityTestSitDemo final : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** The pose the host has for a kind of point; null for none. */
	static UAnimSequence* PoseFor(const UObject* Context, FName Kind);

private:
	UPROPERTY(Transient)
	TArray<TObjectPtr<UAnimSequence>> Poses;

	UPROPERTY(Transient)
	TArray<TObjectPtr<ADreamCityTestPlayer>> Players;

	/** The poses given every crowd whose people have none; and the crowds given them. */
	TArray<FDreamCityPersonPose> Given;
	TSet<TWeakObjectPtr<class UDreamCityCrowdComponent>> Tended;

	/** Each crowd of the world as it comes: the poses; and, as the switches say, its people actors near the players
	 *  (-DreamCityCrowdActors), so near a player they are (-DreamCityCrowdActorRadius=<cm>, 1 for none), more of them to the
	 *  seats, the stops and the shops' doors near them (-DreamCitySeats=<weight>, -DreamCityStops=<weight>,
	 *  -DreamCityShops=<weight>) or to points of other kinds or tags (-DreamCityGoals=lean:<weight>,lie:<weight>,...), and one
	 *  kind of person, a baked walk's mesh far off and the mannequin near (-DreamCityCrowdBody=<static mesh>), or the people
	 *  of a population (-DreamCityCrowdPopulation=<data asset>, DreamVEd's). */
	void TendCrowds();

	/** What the switches throw and kick, once, ThrowAt seconds in: -DreamCityKnock=x,y,z,vx,vy,vz[,kg];... a box the size of a
	 *  small car, 1200 kg where it says none, thrown from there at that speed -- what a car does to what it hits, without one;
	 *  -DreamCityKick=x,y,z,vx,vy,vz;... the piece that reacts nearest x,y,z, within 3 m, kicked going at that speed;
	 *  -DreamCityBreak=x,y,z,vx,vy,vz;... the same hit by what goes at that speed -- broken, where its react says Break, how
	 *  many of its pieces flung said as it is told broken;
	 *  -DreamCityOpenDoor=x,y,z[,inside][,force];... the door nearest x,y,z, within 3 m, opened by the first player, from inside
	 *  where inside is 1, whatever its lock says where force is; -DreamCityStand=x,y,z,seconds;... someone standing there, in
	 *  the way as a player's capsule is, for so many seconds. And said in the log, besides what the doors and points used tell: what each box hits, how the first piece
	 *  it hit stands 8 s later -- once it lies still, 30 s at most --, and with -DreamCityWatch=x,y,z the points within 2.5 m of there and their state as it throws
	 *  and every 2 s after for 10 s. -DreamCityHour=<h> holds the city's clock at that hour from the start. */
	void TendThrows();

	/** What the first placeholder player carries, as the switches say, each once, so many seconds in: -DreamCityCarry=x,y,z,s --
	 *  stood beside the piece that may be carried nearest there, within 3 m, facing it, it picks it up;
	 *  -DreamCityCarryTo=x,y,z,yaw,s -- its feet there, turned so, it puts what it carries down before it;
	 *  -DreamCityThrowCarried=s -- it throws what it carries; -DreamCitySaveLoad=s -- the agents' state taken, a new round
	 *  begun -- every piece put back -- and the state given back, a save and a load, each city given the interaction component
	 *  a game keeps its pieces with as the world begins. Said in the log, with what the pieces' carrying tells; and with -DreamCityTellCells, every
	 *  second, how many cells the world's interaction is told drawn and how many pieces it draws moved: what streams out and
	 *  in. */
	void TendCarry();
	TSet<FString> CarryDone;
	double CellsToldAt = -10.0;
	bool bThrown = false;

	/** What a box thrown hits, said, the first few times: what it hit, the piece of a city that is, and how fast it came. */
	UFUNCTION()
	void BoxHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit);
	int32 BoxHits = 0;

	/** The first piece of a city a box hit, and how it stands 8 s later, or once it lies still, said once. */
	TWeakObjectPtr<const class UDreamCityData> HitCity;
	FDreamCityId HitPiece;
	bool bToldHit = false;

	/** How many times the points where -DreamCityWatch= says have been said. */
	int32 Watched = 0;

	double Waited = 0.0;
	bool bSat = false;
};
