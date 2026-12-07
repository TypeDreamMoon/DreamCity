// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Subsystems/WorldSubsystem.h"
#include "UObject/ObjectKey.h"
#include "DreamCityDirection.generated.h"

struct FDreamCityStimulus;

// What a game directs of a city's people and vehicles (Life.md, Profiles): how they take stimuli and the player, how they walk,
// where none is to be, and who is to fade from sight. A world's, every city in it reads it; a crowd may be given a profile of its
// own over the world's (UDreamCityCrowdComponent::SetProfile). As v3 unless said.

/** How the city's people take a player who walks or runs into them. */
UENUM(BlueprintType)
enum class EDreamCityPlayerContact : uint8
{
	/** As v3: knocked into, they stagger, fall or are thrown by how fast; they dodge what comes at them. */
	AsV3,
	/** Going their way round the player seen from afar, as round anyone coming: no stagger, no dodge, no event of it, not
	 *  turning to look -- too near to go round, a step's halt; and nothing of them stops the player. */
	StepAround,
};

/** How a city's people behave. */
USTRUCT(BlueprintType)
struct DREAMCITYAGENTS_API FDreamCityCrowdProfile
{
	GENERATED_BODY()

	/** Whether stimuli -- gunshots, blasts, things smashed -- move them: off, none looks, runs, gathers, calls; what comes while
	 *  off is never taken, nor after. The stimuli stand in the world as ever, for the game's own to read. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Profile")
	bool bReactToStimuli = true;

	/** Of the stimuli, those not taken whatever bReactToStimuli, by their tags. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Profile")
	FGameplayTagQuery IgnoredStimuli;

	/** Whether the traffic slows by stimuli (the world's profile only: the traffic is the world's). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Profile")
	bool bTrafficReacts = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Profile")
	EDreamCityPlayerContact PlayerContact = EDreamCityPlayerContact::AsV3;

	/** Everyone at one pace, their legs together: SyncedPace for all (orders that hurry or slow them still do), and the walk
	 *  cycle of all on one clock (UDreamCityCrowdComponent: the far people's walked distance, the near bodies' walk). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Profile")
	bool bSyncedGait = false;

	/** Their pace synced, cm/s. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Profile", meta = (ClampMin = "1"))
	float SyncedPace = 135.0f;

	/** Over 0, now and then someone seen drops frames -- as seen only: stands as they were, then is where they are -- about once
	 *  this many seconds over all seen, however many (UDreamCityDirectionSubsystem::GlitchEveryAt for where). 0, never. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Profile", meta = (ClampMin = "0"))
	float GlitchEvery = 0.0f;

	/** How many frames, at 30 a second, one drop lasts. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Profile")
	FInt32Interval GlitchFrames = FInt32Interval(3, 6);

	/** 0 or over, the share of people who cross away from the crossings over the crowd's own (JaywalkShare): 0, none. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Profile")
	float JaywalkShare = -1.0f;
};

/** Of a stimulus, whether a profile has it taken: by its tags only (IgnoredStimuli). */
DREAMCITYAGENTS_API bool DreamCityProfileTakes(const FDreamCityCrowdProfile& Profile, const FDreamCityStimulus& Stimulus);

/** Where a game has none of a city's people come (UDreamCityDirectionSubsystem::SetNoCrowdArea). */
USTRUCT(BlueprintType)
struct DREAMCITYAGENTS_API FDreamCityNoCrowdArea
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "No crowd")
	FName Id;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "No crowd")
	FVector Center = FVector::ZeroVector;

	/** cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "No crowd", meta = (ClampMin = "0"))
	float Radius = 3000.0f;

	/** None walks into it either: its walk edges shut to them, those in it leave it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "No crowd")
	bool bKeepOut = true;

	/** Those in it fade from sight as it stands, as a fade-out has them (FDreamCityFadeOut, half a second). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "No crowd")
	bool bClearNow = false;
};

UENUM(BlueprintType)
enum class EDreamCityFadeShape : uint8
{
	/** Within Radius of Center. */
	Sphere,
	/** Within a box of HalfSize about Center, turned by Yaw. */
	Box,
	/** Beyond Radius of Center, across the ground: a sweep closing in. */
	OutsideCircle,
};

/** Where those of a city's people -- and vehicles -- in it fade from sight and are gone (UDreamCityDirectionSubsystem::FadeOut). */
USTRUCT(BlueprintType)
struct DREAMCITYAGENTS_API FDreamCityFadeOut
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fade")
	EDreamCityFadeShape Shape = EDreamCityFadeShape::Sphere;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fade")
	FVector Center = FVector::ZeroVector;

	/** cm: of a sphere, or the circle beyond which. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fade", meta = (ClampMin = "0"))
	float Radius = 5000.0f;

	/** cm: of a box. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fade")
	FVector HalfSize = FVector(1000.0f);

	/** Degrees: of a box. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fade")
	float Yaw = 0.0f;

	/** Seconds whitening first (the materials' Whiten, 0 to 1), then FadeTime fading (their Fade, 0 to 1), walking on; then gone. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fade", meta = (ClampMin = "0"))
	float WhitenTime = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fade", meta = (ClampMin = "0"))
	float FadeTime = 0.5f;

	/** The vehicles in it gone too, as long as both take. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fade")
	bool bVehiclesToo = true;

	/** Whether Location is in it. */
	bool Contains(const FVector& Location) const;

	/** Whether any of a sphere of Radius about Location is: of a walk edge's nearest point, to have none come on it. */
	bool Touches(const FVector& Location, double Within) const;
};

/**
 * What a game directs of a world's city people and vehicles (Life.md, Profiles): the world's crowd profile; the stimuli off for
 * a while, by source; where none of them is to come; and where they fade away. The crowds and the traffic read it as they step,
 * by its revision. Not saved: a game sets it again as it loads.
 */
UCLASS()
class DREAMCITYAGENTS_API UDreamCityDirectionSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** The subsystem of the world Context is in; null for none. */
	static UDreamCityDirectionSubsystem* Get(const UObject* Context);

	/** Every city's people of the world as Profile has them, but a crowd given its own; at once: those reacting to what Profile
	 *  has them not take end it and walk on, the pace and the legs as said from the next step. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Direction")
	void SetCrowdProfile(const FDreamCityCrowdProfile& Profile);

	UFUNCTION(BlueprintCallable, Category = "Dream City|Direction")
	const FDreamCityCrowdProfile& GetCrowdProfile() const
	{
		return Profile;
	}

	/** No stimuli taken, by the people nor the traffic, until Source pops it as often as it pushed it, and every other source
	 *  as well: what comes meanwhile is never taken. As a scene of a game's wants the city quiet about it. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Direction")
	void PushReactionsOff(const UObject* Source);

	UFUNCTION(BlueprintCallable, Category = "Dream City|Direction")
	void PopReactionsOff(const UObject* Source);

	UFUNCTION(BlueprintCallable, Category = "Dream City|Direction")
	bool AreReactionsOff() const
	{
		return !Off.IsEmpty();
	}

	/** Whether the traffic takes stimuli now: the world's profile has it, and they are not off. */
	bool TrafficTakesStimuli() const
	{
		return Profile.bTrafficReacts && Off.IsEmpty();
	}

	/** None of the city's people comes in Area, Source's by its Id, in place of any it had by that Id. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Direction")
	void SetNoCrowdArea(const UObject* Source, const FDreamCityNoCrowdArea& Area);

	/** Source's area by Id gone; none, every one of Source's. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Direction", meta = (AdvancedDisplay = "Id"))
	void ClearNoCrowdArea(const UObject* Source, FName Id = NAME_None);

	/** Those of the city's people in Volume fade from sight and are gone, as long as it stands, and none comes in it: Source's,
	 *  in place of any it had. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Direction")
	void FadeOut(const UObject* Source, const FDreamCityFadeOut& Volume);

	UFUNCTION(BlueprintCallable, Category = "Dream City|Direction")
	void StopFadeOut(const UObject* Source);

	/** Every area, every fade-out, by source. */
	void GetNoCrowdAreas(TArray<FDreamCityNoCrowdArea>& Out) const;
	void GetFadeOuts(TArray<FDreamCityFadeOut>& Out) const;

	/** Changed as the profile, the areas or the fade-outs change. */
	int32 GetRevision() const
	{
		return Revision;
	}

	/** Of a glitch at Location, how many seconds apart over all seen there, where a game says (the profile's GlitchEvery
	 *  scaled): unbound, GlitchEvery everywhere. */
	TDelegate<float(const FVector& Location, float GlitchEvery)> GlitchEveryAt;

	float GlitchEveryOf(const FVector& Location) const
	{
		return GlitchEveryAt.IsBound() ? GlitchEveryAt.Execute(Location, Profile.GlitchEvery) : Profile.GlitchEvery;
	}

private:
	FDreamCityCrowdProfile Profile;
	TMap<TObjectKey<UObject>, int32> Off;
	TMap<TObjectKey<UObject>, TArray<FDreamCityNoCrowdArea>> Areas;
	TMap<TObjectKey<UObject>, FDreamCityFadeOut> Fades;
	int32 Revision = 0;
};
