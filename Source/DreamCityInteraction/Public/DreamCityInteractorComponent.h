// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DreamCityOccupancy.h"
#include "DreamCitySpotUser.h"
#include "DreamCityInteractorComponent.generated.h"

/** A point someone uses as a player has it before them: which, of what kind, where it is and where it is come to from, how high
 *  above the ground, and its words for a game. */
USTRUCT(BlueprintType)
struct DREAMCITYINTERACTION_API FDreamCitySpotFocus
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FDreamCitySpotRef Spot;

	/** seat, lean, lie, use, stand, or a game's. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FName Kind;

	/** Where someone is at it: the point's reference, X the way they face there -- for someone lying, the way their head is. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FTransform Point;

	/** Where they step onto it from, on the ground the player stands on, facing it: the side of it nearest the player. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FTransform Entry;

	/** How far the point is above that ground, cm: a seat's height. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	float Height = 0.0f;

	/** Its word for the animation (Press, Insert, Drop, Pull); none for its kind's own. Its tags. Its event, a gameplay tag's
	 *  name, where it tells a game one. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FName Anim;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	TArray<FString> Tags;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FString Event;

	bool IsValid() const
	{
		return Spot.IsValid();
	}
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FDreamCityFocusSignature, bool, bHasFocus, const FDreamCitySpotFocus&, Focus);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FDreamCityHeldLostSignature, const FDreamCitySpotFocus&, Held, EDreamCitySpotLoss, Why);

/**
 * What a player is before -- the point someone uses within Reach in front of them, that they may use and come to from their
 * side, the nearest -- told as it changes; and the one they hold. Put it on the player's pawn. Interact reserves the point in
 * focus for the player in the world's interaction, a player before any of the city's people, and gives where to step onto it
 * from and where to be at it: how the character gets there, plays what and stops moving is the game's. Occupy takes it into
 * use once they are at it; Release lets it go. Put off it or it lost -- its piece knocked over -- OnLost says so. Binds no
 * input: the game calls these as its controls say.
 */
UCLASS(ClassGroup = "Dream City", meta = (BlueprintSpawnableComponent, DisplayName = "Dream City Interactor"))
class DREAMCITYINTERACTION_API UDreamCityInteractorComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDreamCityInteractorComponent();

	/** How far in front of the player across the ground a point may be, and how far round from straight ahead, either way. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City", meta = (Units = "cm", ClampMin = "0"))
	float Reach = 200.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City", meta = (Units = "deg", ClampMin = "0", ClampMax = "180"))
	float HalfAngle = 70.0f;

	/** Of these kinds alone; any where none. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	TArray<FName> Kinds;

	/** Which local player this is, where its pawn has no player controller to say. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City", meta = (ClampMin = "0"))
	int32 PlayerIndex = 0;

	/** How often the point in focus is looked for, s. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category = "Dream City", meta = (Units = "s", ClampMin = "0"))
	float LookEvery = 0.1f;

	/** The point in focus changed: none now, or this one. */
	UPROPERTY(BlueprintAssignable, Category = "Dream City")
	FDreamCityFocusSignature OnFocusChanged;

	/** The point held is no more the player's, and why. */
	UPROPERTY(BlueprintAssignable, Category = "Dream City")
	FDreamCityHeldLostSignature OnLost;

	UFUNCTION(BlueprintCallable, Category = "Dream City")
	bool GetFocus(FDreamCitySpotFocus& OutFocus) const;

	/** The point the player holds, reserved or in use. */
	UFUNCTION(BlueprintCallable, Category = "Dream City")
	bool GetHeld(FDreamCitySpotFocus& OutHeld) const;

	/** Reserves the point in focus for the player, walking there the time its distance takes: where to step onto it from,
	 *  and where to be at it. False where there is none, or it is not theirs to have. A door's way through is not held: the
	 *  door is opened from the player's side of it, or shut where it stands open -- false where its lock keeps it shut. */
	UFUNCTION(BlueprintCallable, Category = "Dream City")
	bool Interact(FTransform& OutEntry, FTransform& OutPoint);

	/** The point held in use: they are at it. */
	UFUNCTION(BlueprintCallable, Category = "Dream City")
	bool Occupy();

	/** Lets go of the point held. */
	UFUNCTION(BlueprintCallable, Category = "Dream City")
	void Release();

	/** Who the player is to the world's interaction. */
	FDreamCitySpotUser GetUser() const;

	/** Looks again for the point in focus now. */
	void LookForFocus();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void OnRegister() override;
	virtual void OnUnregister() override;

private:
	/** A point as the player sees it from where they stand: its way in on their side, on their ground. */
	bool Describe(const struct FDreamCityFoundSpot& Spot, const FVector& Feet, FDreamCitySpotFocus& Out) const;

	void HearLost(const FDreamCitySpotLost& Lost);

	FDreamCitySpotFocus Focus;
	FDreamCitySpotFocus Held;
	double Looked = 0.0;
	FDelegateHandle Hearing;
};
