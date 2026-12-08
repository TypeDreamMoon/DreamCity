// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityCrowdPerson.h"
#include "GameFramework/Actor.h"
#include "DreamCityPerson.generated.h"

class UAnimSequenceBase;
class UCapsuleComponent;
class USkeletalMeshComponent;
class UStaticMeshComponent;

/** What a Dream City Person is doing. */
UENUM(BlueprintType)
enum class EDreamCityPersonState : uint8
{
	Walking,

	/** Standing at a kerb, for the road to be clear. */
	Waiting,

	/** Brushed by something, staggering back from it. */
	Staggering,

	/** Knocked down: falling, then lying a moment. */
	Down,

	/** Thrown, limp, until they stop. */
	Limp,

	GettingUp,

	/** Hit, standing where it is, for its behaviour to say how it reacts. */
	Held,
};

/**
 * A person of the crowd, near the players: a capsule players bump into, and a skinned body or the crowd's mesh for its kind.
 * Walking, it is put where the crowd says and plays its walk or idle animation, at the rate its speed asks -- or its body's
 * own animation Blueprint, which reads its state and speed. Hit, it reacts on its own: staggers back; is knocked down and
 * lies a moment; or, thrown, goes limp in the physics scene with its body's physics asset until it stops. Then it gets up,
 * face up or face down, and the crowd walks it back to the walkways. A behaviour can take each of these steps itself
 * (React), and play an animation of its own while it stands (SetCrowdAnimation).
 */
UCLASS(Blueprintable, ClassGroup = "Dream City")
class DREAMCITYCROWD_API ADreamCityPerson : public AActor, public IDreamCityCrowdPerson
{
	GENERATED_BODY()

public:
	ADreamCityPerson();

	/** What players bump into, its bottom at the person's feet. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dream City")
	TObjectPtr<UCapsuleComponent> Capsule;

	/** A skinned body: it walks by its animations and goes limp, thrown, by its physics asset. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dream City")
	TObjectPtr<USkeletalMeshComponent> Body;

	/**
	 * What it wears, following the body's pose, for people like City Sample's whose body is a bare skeleton, dressed by
	 * other meshes: with a mesh here the body is not drawn, only moved. Any other skinned mesh on the actor follows the
	 * body's pose too.
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dream City")
	TObjectPtr<USkeletalMeshComponent> Outfit;

	/** With no skinned body, the crowd's mesh for its kind, as it is drawn far off. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dream City")
	TObjectPtr<UStaticMeshComponent> Look;

	/** Played on the body when it has no animation Blueprint: walking, at the rate its speed asks, and standing. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Animation")
	TObjectPtr<UAnimSequenceBase> WalkAnimation;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Animation")
	TObjectPtr<UAnimSequenceBase> IdleAnimation;

	/** How fast the walk animation walks, cm/s. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Animation", meta = (Units = "cm/s", ClampMin = "1"))
	float WalkAnimationSpeed = 150.0f;

	/** Played as it staggers, as it falls, and as it gets up face up and face down. Without a fall, knocked down it goes limp
	 *  as thrown; without a way to get up, it is on its feet at once. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Animation")
	TObjectPtr<UAnimSequenceBase> StaggerAnimation;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Animation")
	TObjectPtr<UAnimSequenceBase> FallAnimation;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Animation")
	TObjectPtr<UAnimSequenceBase> GetUpFaceUpAnimation;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Animation")
	TObjectPtr<UAnimSequenceBase> GetUpFaceDownAnimation;

	/** How long it staggers, and how long it lies once down, s. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Reactions", meta = (Units = "s", ClampMin = "0"))
	float StaggerTime = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Reactions", meta = (Units = "s", ClampMin = "0"))
	float LieTime = 2.5f;

	/** How fast a limp body is sent, as a share of what hit it; knocked down with no fall, half that. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Reactions", meta = (ClampMin = "0"))
	float ThrowShare = 0.7f;

	/** The longest it stays limp before it gets up, still or not, s. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Reactions", meta = (Units = "s", ClampMin = "0"))
	float MaxLimpTime = 8.0f;

	/** How fast a stagger pushes it back, and how soon that dies away. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Reactions", meta = (Units = "cm/s", ClampMin = "0"))
	float StaggerPush = 150.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Reactions", meta = (Units = "s", ClampMin = "0.01"))
	float PushFades = 0.3f;

	/** A thrown body goes up this much of how fast it was hit, as well as along. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Reactions", meta = (ClampMin = "0"))
	float ThrowLift = 0.15f;

	UFUNCTION(BlueprintPure, Category = "Dream City")
	EDreamCityPersonState GetState() const
	{
		return State;
	}

	/** How fast it walks, cm/s. */
	UFUNCTION(BlueprintPure, Category = "Dream City")
	float GetSpeed() const
	{
		return Speed;
	}

	/** Down or limp, whether it lies face up: which way it gets up. */
	UFUNCTION(BlueprintPure, Category = "Dream City")
	bool IsFaceUp() const
	{
		return bFaceUp;
	}

	virtual void SetCrowdMode(EDreamCityPersonMode Mode) override;
	virtual void SetCrowdWalk(const FTransform& Feet, float InSpeed, bool bWaiting) override;
	virtual void ReactToHit(EDreamCityHit Hit, const FVector& Velocity) override;
	virtual bool IsReacting() const override;
	virtual FTransform GetCrowdFeet() const override;
	virtual void SetCrowdLook(UStaticMesh* Mesh, const FTransform& Placement) override;
	virtual void SetCrowdBody(USkeletalMesh* InBody, UPhysicsAsset* Physics, UAnimSequenceBase* Walk, UAnimSequenceBase* Idle) override;
	virtual bool React(const FDreamCityReaction& Reaction) override;
	virtual void SetCrowdAnimation(UAnimSequenceBase* Animation, bool bLoop) override;
	virtual void SetCrowdPose(UAnimSequenceBase* Animation, bool bLoop) override;
	virtual void SetCrowdUmbrella(UStaticMesh* Mesh, FName Socket, UAnimSequenceBase* Pose) override;

	/** What it plays over its walk under its umbrella, while it carries one open: for an animation Blueprint to layer over the
	 *  walk, the umbrella in its hand at the socket; none for none. A body with no animation Blueprint plays the walk as it does,
	 *  the umbrella held up over it as the crowd holds one far off. */
	UFUNCTION(BlueprintPure, Category = "Dream City")
	UAnimSequenceBase* GetUmbrellaPose() const;

	virtual void SetCrowdGait(double Distance) override;
	virtual void SetCrowdFade(float Whiten, float Fade) override;
	virtual void SetCrowdGlitch(bool bGlitch) override;

	/** With the crowd's gait synced, how far anyone walking has walked by its shared clock, cm; under 0 otherwise. */
	UFUNCTION(BlueprintPure, Category = "Dream City")
	float GetGaitDistance() const
	{
		return float(GaitDistance);
	}

	/** With the crowd's gait synced, how far into a walk cycle CycleLength cm long anyone walking is, 0 to 1, all of them the
	 *  same: for an animation blueprint to play its walk at; under 0 otherwise. */
	UFUNCTION(BlueprintPure, Category = "Dream City")
	float GetGaitPhase(float CycleLength = 150.0f) const;

	virtual void PostInitializeComponents() override;
	virtual void Tick(float DeltaSeconds) override;

protected:
	/** Hit: for a Blueprint to add what it will, a cry, a sound. */
	UFUNCTION(BlueprintImplementableEvent, Category = "Dream City")
	void OnHit(EDreamCityHit Hit, FVector Velocity);

private:
	bool HasBody() const;
	bool CanGoLimp() const;
	bool DrivesItsAnimation() const;

	/** Plays Animation on the body, unless it plays already. */
	void Play(UAnimSequenceBase* Animation, bool bLoop, float Rate = 1.0f);

	/** Each step of a reaction: staggered back from Velocity for Duration; knocked down, to lie LieFor; thrown limp, at most
	 *  MaxTime; standing where it is for Duration. */
	void Stagger(const FVector& Velocity, double Duration);
	void Fall(const FVector& Velocity, double LieFor);
	void Throw(const FVector& Velocity, double MaxTime);
	void Hold(double Duration);

	void GoLimp(const FVector& Velocity, double MaxTime);

	/** Back on its feet where the limp body lies, getting up. */
	void GetUp();

	/** Up from lying, however it lies. */
	void GetUpNow();

	void Become(EDreamCityPersonState InState, double For);

	EDreamCityPersonState State = EDreamCityPersonState::Walking;
	EDreamCityPersonMode Mode = EDreamCityPersonMode::Walking;

	/** Seconds left of what it is doing; how long a limp body has been still, has been limp, and may be at most. */
	double Left = 0.0;
	double Still = 0.0;
	double LimpFor = 0.0;
	double LimpLimit = 0.0;

	float Speed = 0.0f;
	bool bFaceUp = true;

	/** Staggering, how fast it is pushed back. */
	FVector Push = FVector::ZeroVector;

	/** Where the body and the look sit on the capsule, standing. */
	FTransform BodyOnCapsule;
	FTransform LookOnCapsule;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequenceBase> Playing;

	/** What its behaviour has it play standing; none for its own idle. */
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequenceBase> Standing;

	bool bStandingLoops = true;

	/** Its umbrella, made as it first carries one; and what it plays under it. */
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> UmbrellaHeld;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequenceBase> UmbrellaPlays;

	FName UmbrellaSocket;

	/** How it is at a point someone uses, over what it plays standing; none walking. */
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequenceBase> Posed;

	bool bPosedLoops = true;

	/** The crowd's shared walk clock, cm, under 0 for none (SetCrowdGait); how white and faded it is drawn; whether it drops
	 *  frames. */
	double GaitDistance = -1.0;
	FVector2f Faded = FVector2f::ZeroVector;
	bool bGlitch = false;

	/** Its meshes' custom primitive data at Index, Value. */
	void SetDrawnData(int32 Index, float Value);
};
