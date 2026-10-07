// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityDctCompiler.h"
#include "DreamCityProject.h"

class UPrimitiveComponent;
class UWorld;

/**
 * The Dream City splines of a world, as a .dct reads them. A spline's path is its outliner folder and its label,
 * "Island/Coast"; spline(path) reads the one actor at that path, splines(path) every actor in that folder or below,
 * ordered by path and then id. Leading and trailing slashes do not count. Points are the curve made a polyline within
 * Tolerance (cm) of it, in world space, height kept.
 */
class DREAMCITYCOMPILER_API FDreamCityLevelSplines final : public IDreamCityDctSplines
{
public:
	explicit FDreamCityLevelSplines(const UWorld& World, double Tolerance = 10.0);

	virtual bool Read(const FString& Path, TArray<FDreamCityDctSpline>& OutSplines) const override;

	/** "Folder/Label", as a .dct names the actor. */
	static FString PathOf(const AActor& Actor);

	int32 Num() const
	{
		return Entries.Num();
	}

private:
	struct FEntry
	{
		FString Path;
		FString Folder;
		FDreamCityDctSpline Spline;
	};

	TArray<FEntry> Entries;
};

/** The ground a city stands on in a level: the actors at a path as splines are named, every collision of theirs
 *  traced straight down, the highest hit taken. */
class DREAMCITYCOMPILER_API FDreamCityLevelGround final : public IDreamCityGround
{
public:
	FDreamCityLevelGround(const UWorld& World, const FString& Path);

	bool IsEmpty() const
	{
		return Components.IsEmpty();
	}

	virtual bool Height(const FVector2D& Point, double& OutZ) const override;

private:
	TArray<TWeakObjectPtr<UPrimitiveComponent>> Components;
	FBox Bounds = FBox(ForceInit);
};
