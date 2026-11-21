// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "DreamCityAgentsState.h"
#include "DreamCityInteraction.h"
#include "DreamCityKit.h"
#include "DreamCitySpotComponent.generated.h"

/** A point someone uses, written on a component as a kit's point block writes it (Kits.md, Interaction), in the component's
 *  axes: where, which way, from which sides, how much room, and what it is to whoever uses it. */
USTRUCT(BlueprintType)
struct DREAMCITYINTERACTION_API FDreamCitySpotPoint
{
	GENERATED_BODY()

	/** Seat, Lean, Lie, Use, Stand, or a word of a game's own. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	FName Kind = TEXT("seat");

	/** The point of reference: where someone sitting sits, on the seat; the back of someone leaning, where it touches; the
	 *  middle of someone lying; the feet of someone using it or standing by it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City", meta = (MakeEditWidget))
	FVector At = FVector::ZeroVector;

	/** The way they face; for someone lying, the way their head is. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	FVector Facing = FVector::ForwardVector;

	/** The sides they come to it from and leave it by; none for its kind's own. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	TArray<FVector> Enter;

	/** How much room it takes across, and how long someone lying lies; 0 for its kind's own. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City", meta = (Units = "cm", ClampMin = "0"))
	float Width = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City", meta = (Units = "cm", ClampMin = "0"))
	float Length = 0.0f;

	/** Where a hand touches it in using it. Named apart for scripts, which would call it as Touch is. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City", meta = (ScriptName = "HasTouch"))
	bool bTouch = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City", meta = (EditCondition = "bTouch"))
	FVector Touch = FVector::ZeroVector;

	/** Words a game or the city's people choose it by: cafe, shade, view, sheltered. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	TArray<FString> Tags;

	/** Who may use it: anyone, the players alone, or the city's people and a game's alone. */
	UPROPERTY(EditAnywhere, Category = "Dream City")
	EDreamCityPointUsers Users = EDreamCityPointUsers::All;

	/** The other points of the component someone here takes too, by their kinds: a bench lain on, its seats. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	TArray<FName> Blocks;

	/** What using it tells a game besides the city's own event, a gameplay tag's name. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	FString Event;

	/** A word a game chooses an animation by: Press, Insert, Drop, Pull. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	FName Anim;

	/** As a kit's point block says it. */
	FDreamCityKitPoint ToKitPoint() const;
};

/**
 * Points someone uses on whatever it is put on: a bench, a chair, a ledge put in a level by hand, none of a city's. Its points
 * are Points, in its own axes, and those of a kit's slot, Kit and Slot -- a hand-placed Street bench is sat on as the city's
 * benches are, the component where the bench's mesh has its origin. They come into the world's interaction as it registers
 * (UDreamCityInteractionSubsystem) and go as it does -- whoever held one told it is lost -- and go where it goes. A crowd's
 * people sit on them as on a city's, within reach of their walkways; the players and a game's characters as anywhere. What
 * the players, a story's people and a game's characters hold of them is kept over a save with the city's agents: by its path
 * for one put in a level, by Key for one a game makes as it runs -- with none, not kept (DCI1005).
 */
UCLASS(ClassGroup = "Dream City", meta = (BlueprintSpawnableComponent, DisplayName = "Dream City Spot"))
class DREAMCITYINTERACTION_API UDreamCitySpotComponent : public USceneComponent, public IDreamCityAgentsSaved
{
	GENERATED_BODY()

public:
	UDreamCitySpotComponent();

	/** Its own points, in its axes. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	TArray<FDreamCitySpotPoint> Points;

	/** A kit's slot whose points it has too, as the kit writes them: the kit by its name ("@dreamcity/kits/Street"), the slot
	 *  by its own (Bench). Found as the editor last read the kit, else among the world's cities' kinds of piece (DCI1004). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	FString Kit;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	FName Slot;

	/** What a save calls it, for one a game makes as it runs: the same every run, and none other's (DCI1006). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, AdvancedDisplay, Category = "Dream City")
	FString Key;

	/** Kit's Slot as the editor last read it, its points in the frame of the slot's mesh. */
	UPROPERTY()
	FDreamCityInteractionTemplate KitTemplate;

	/** Gives it a key now: kept by it over a save from now on, and taken back where a save had it. */
	UFUNCTION(BlueprintCallable, Category = "Dream City")
	void SetKey(const FString& InKey);

	/** Puts its points off for Reason -- a bit of a game's own, 0 to 31 -- or on again for it: off for any, nobody uses them, and
	 *  whoever did is told they are lost. */
	UFUNCTION(BlueprintCallable, Category = "Dream City")
	void SetEnabled(int32 Reason, bool bEnabled);

	/** Its points where they are now, in order: its own, then its slot's. */
	void LaySpots(TArray<FDreamCitySpot>& Out) const;

	/** How far from where it stands any of its points is, across the ground, cm. */
	double GetReach() const
	{
		return Reach;
	}

	/** The number its points go by in the world's interaction; 0 before it registers. */
	int32 GetSource() const
	{
		return Source;
	}

	/** Whether a save keeps what is held of it: one put in a level, or given a key, the only one of that key. */
	bool IsKept() const;

	/** Its points made again from what it says: its own, and its slot's -- Found, where none was read in the editor. False,
	 *  said, where it names a slot it cannot find, or one with no points (DCI1004). */
	bool Rebuild(TFunctionRef<const FDreamCityInteractionTemplate*(const FString& Kit, FName Slot)> Found);

	/** What reads a kit's slot in the editor, as Kit or Slot changes: the editor module's. */
	static TFunction<bool(const FString& Kit, FName Slot, FDreamCityInteractionTemplate& Out)> ReadKitInEditor;

	virtual FInstancedStruct CaptureAgents() const override;
	virtual void RestoreAgents(const FInstancedStruct& State) override;
	virtual FString GetAgentsKey() const override
	{
		return Key;
	}

	virtual void OnRegister() override;
	virtual void OnUnregister() override;
	virtual void BeginPlay() override;

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
#endif

protected:
	virtual void OnUpdateTransform(EUpdateTransformFlags UpdateTransformFlags, ETeleportType Teleport) override;

private:
	/** Its points as items of its own: its own, then its slot's, each where it stands. */
	FDreamCityInteractionData Data;
	double Reach = 0.0;
	int32 Source = 0;

	/** Another has its key: nothing of it kept. */
	bool bKeyTaken = false;

	friend class UDreamCityInteractionSubsystem;
};
