// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityKit.h"
#include "GameFramework/Actor.h"
#include "DreamCityPieceActor.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInterface;

namespace DreamCity::Interaction
{
	/** Whether a mesh drawn with these materials in place of its own may be drawn by Nanite: none of them translucent or
	 *  otherwise neither opaque nor masked -- what Nanite cannot draw, the engine says so each time. */
	DREAMCITYINTERACTION_API bool DrawsWithNanite(TConstArrayView<UMaterialInterface*> Materials);
}
class UPhysicsConstraintComponent;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * A piece of a city given a body of its own as it moves (Interaction.md, Knocked over): a hidden body of its mesh's own
 * collision, and on it one instance of an instanced mesh drawing the piece as the city drew it, custom data and all -- so that
 * nothing of how it looks changes as it is taken up. Taken up it is still, in the way as the piece was; let go, it goes as its
 * reaction says. The world's interaction keeps a few, and puts each away as its piece comes to rest.
 */
UCLASS(NotPlaceable, Transient)
class DREAMCITYINTERACTION_API ADreamCityPieceActor : public AActor
{
	GENERATED_BODY()

public:
	ADreamCityPieceActor();

	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	TObjectPtr<UStaticMeshComponent> Body;

	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	TObjectPtr<UInstancedStaticMeshComponent> Drawn;

	/** Takes up a piece where it stands -- its mesh, materials and the custom data the city drew it with, Mass kg or its body's
	 *  own where 0 -- still and in the way. */
	void TakeUp(UStaticMesh* Mesh, TConstArrayView<UMaterialInterface*> Materials, TConstArrayView<float> CustomData, const FTransform& Where, double Mass);

	/**
	 * Lets it go as Reaction says, set going at Velocity, cm/s: Fly free; Tip falling over about its foot, which holds until it
	 * leans past 60 degrees; Slide along the ground upright, turning only about its up. Any other, nothing. bDebris, slowed as
	 * it goes and rolls, as what is broken off a thing is: come to rest soon, whatever its shape.
	 */
	void LetGo(EDreamCityPieceReaction Reaction, const FVector& Velocity, bool bDebris = false);

	/** Put away: drawn nowhere, nothing to hit, ready to take up another. */
	void PutAway();

	/**
	 * Held in Hand: going with it, Grip -- a point in the piece's own frame -- at Socket, turned to Hand as it is now. Still, in
	 * nobody's way and pushing nothing -- no pawn, body or vehicle blocked by it -- but there to be looked at. Taken up first.
	 */
	void Hold(USceneComponent* Hand, FName Socket, const FVector& Grip);

	/** Out of the hand where it is now, in the way again as a piece taken up is. */
	void LetGoOfHand();

	bool IsHeld() const
	{
		return bHeld;
	}

	bool IsTakenUp() const
	{
		return bTakenUp;
	}

	bool IsLoose() const
	{
		return bLoose;
	}

	/** Loose and at rest: its body asleep. */
	bool IsAtRest() const;

	/** How far it leans from upright, degrees. */
	double LeanDegrees() const;

	/** Where the piece stands now, as the city places it. */
	FTransform PieceTransform() const;

	/** Lets its foot go once it leans far enough. Each frame it is loose. */
	void TendFoot();

	/** Told as something hits its body, and the hit's impulse: the world's interaction, which decides whether that moves it. */
	TFunction<void(ADreamCityPieceActor& Piece, UPrimitiveComponent* Other, const FVector& NormalImpulse, const FHitResult& Hit)> OnHit;

private:
	UFUNCTION()
	void BodyHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit);

	UPROPERTY()
	TObjectPtr<UPhysicsConstraintComponent> Foot;

	bool bTakenUp = false;
	bool bLoose = false;
	bool bHeld = false;
};
