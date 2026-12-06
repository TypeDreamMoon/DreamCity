// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "DreamCityCrowdPerson.generated.h"

class UAnimSequenceBase;
class UPhysicsAsset;
class USkeletalMesh;
class UStaticMesh;

/** What a person actor is to the crowd at a moment. */
UENUM(BlueprintType)
enum class EDreamCityPersonMode : uint8
{
	/** Put away: hidden, colliding with nothing, waiting to be used again. */
	Stored,

	/** Walking, or standing, where the crowd puts it each frame. */
	Walking,

	/** Moving on its own, the crowd no longer putting it anywhere: knocked about, down, getting up. */
	Reacting,
};

/** How hard someone is hit, by how fast what hit them was going. */
UENUM(BlueprintType)
enum class EDreamCityHit : uint8
{
	/** Brushed: a stagger, and on again. */
	Stagger,

	/** Knocked down, to lie a moment and get up. */
	KnockDown,

	/** Thrown, limp, to get up once they stop. */
	Thrown,
};

/** One step of how someone reacts, as a behaviour has them: what a hit sets going of its own, step by step. */
UENUM(BlueprintType)
enum class EDreamCityReaction : uint8
{
	/** Standing where they are, for the behaviour to say what next; on their own again when it is over. */
	Hold,

	/** Staggering back from what brushed them. */
	Stagger,

	/** Knocked down, to lie a while and get up. */
	Fall,

	/** Thrown, limp, to get up once they stop. */
	Limp,

	/** Up from lying, now. */
	GetUp,
};

/** How a kind of person is at a kind of point someone uses near the players (FDreamCityPersonType::Poses): there, looping,
 *  its root at the point's reference and facing +X; and, where given, sitting down onto it and getting up from it. */
USTRUCT(BlueprintType)
struct DREAMCITYCROWD_API FDreamCityPersonPose
{
	GENERATED_BODY()

	/** The kind of point: seat, lean, lie, use, stand, or a game's. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	FName Kind;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	TObjectPtr<UAnimSequenceBase> Loop;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	TObjectPtr<UAnimSequenceBase> Enter;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	TObjectPtr<UAnimSequenceBase> Leave;
};

/** A step of a reaction: which, what it is from -- the velocity of what hit them -- and how long it lasts, s; its own
 *  length where it is 0. */
struct FDreamCityReaction
{
	EDreamCityReaction Step = EDreamCityReaction::Hold;
	FVector Velocity = FVector::ZeroVector;
	float Duration = 0.0f;
};

UINTERFACE(MinimalAPI, meta = (CannotImplementInterfaceInBlueprint))
class UDreamCityCrowdPerson : public UInterface
{
	GENERATED_BODY()
};

/**
 * What the crowd asks of a person actor near the players. ADreamCityPerson is one, needing nothing but a mesh, or a skinned
 * mesh and its animations; a game's own people are drawn into the crowd by implementing it.
 */
class DREAMCITYCROWD_API IDreamCityCrowdPerson
{
	GENERATED_BODY()

public:
	/** Becomes what Mode says. */
	virtual void SetCrowdMode(EDreamCityPersonMode Mode) = 0;

	/** Walking: where its feet are, facing the way it walks; how fast it walks, cm/s; and whether it waits to cross a road. */
	virtual void SetCrowdWalk(const FTransform& Feet, float Speed, bool bWaiting) = 0;

	/** Hit as Hit says, by something going at Velocity, cm/s: it reacts on its own, and is Reacting until on its feet. */
	virtual void ReactToHit(EDreamCityHit Hit, const FVector& Velocity) = 0;

	/** Whether it is still reacting: knocked about, down, or getting up. */
	virtual bool IsReacting() const = 0;

	/** Where its feet are, facing the way it faces. */
	virtual FTransform GetCrowdFeet() const = 0;

	/** Looks like a kind of the crowd's people: Mesh drawn with Placement from its feet. One that draws itself has nothing to do. */
	virtual void SetCrowdLook(UStaticMesh* Mesh, const FTransform& Placement)
	{
	}

	/** Wears the skinned body of a kind of the crowd's people, before its look: Body, limp by Physics, walking by Walk and
	 *  standing by Idle; any of them none, its own. One with a body of its own has nothing to do. */
	virtual void SetCrowdBody(USkeletalMesh* Body, UPhysicsAsset* Physics, UAnimSequenceBase* Walk, UAnimSequenceBase* Idle)
	{
	}

	/** Takes one step of a reaction, as a behaviour says: it is Reacting while the step lasts, and while one follows. False
	 *  where it cannot, as one that has nothing but ReactToHit. */
	virtual bool React(const FDreamCityReaction& Reaction)
	{
		return false;
	}

	/** Plays Animation while it stands, instead of standing as it would; none for its own again. */
	virtual void SetCrowdAnimation(UAnimSequenceBase* Animation, bool bLoop)
	{
	}

	/**
	 * At a point someone uses: Animation played for how it is there -- sitting down, sat, getting up -- over whatever it was
	 * told to play standing, looping where bLoop; none to walk and stand as it would again. The crowd puts its feet
	 * (SetCrowdWalk) where the point's reference is, the animation's root there. By default, as SetCrowdAnimation says.
	 */
	virtual void SetCrowdPose(UAnimSequenceBase* Animation, bool bLoop)
	{
		SetCrowdAnimation(Animation, bLoop);
	}

	/** In the rain: Mesh held open at Socket of its body, Pose played over its walk under it where it can; none, put away. Told
	 *  every step it is near; one that draws no umbrella has nothing to do. */
	virtual void SetCrowdUmbrella(UStaticMesh* Mesh, FName Socket, UAnimSequenceBase* Pose)
	{
	}

	/** With the crowd's gait synced (FDreamCityCrowdProfile::bSyncedGait), how far anyone walking has walked by the crowd's
	 *  shared walk clock, cm, told every step it is near; under 0, its own walk. Walking, it walks as far into its cycle as that
	 *  says, in step with everyone (an animation blueprint reads it, as ADreamCityPerson::GetGaitPhase). */
	virtual void SetCrowdGait(double Distance)
	{
	}

	/** How white and how faded it is drawn, 0 to 1 each, fading from sight (Life.md, Profiles); told every step it is near.
	 *  ADreamCityPerson gives it its materials as custom primitive data (DreamCity::Crowd::WhitenData, FadeData). */
	virtual void SetCrowdFade(float Whiten, float Fade)
	{
	}

	/** Whether it drops frames now (FDreamCityCrowdProfile::GlitchEvery): it stands as it was drawn, not moved, until told
	 *  otherwise. */
	virtual void SetCrowdGlitch(bool bGlitch)
	{
	}
};

namespace DreamCity::Crowd
{
	/** Of a person drawn near, the custom primitive data its materials read how white and how faded it is, and whether it drops
	 *  frames, 0 or 1; of one drawn far, the instance's custom data at 3, 4 and 5. */
	inline constexpr int32 WhitenData = 28;
	inline constexpr int32 FadeData = 29;
	inline constexpr int32 GlitchData = 30;
}
