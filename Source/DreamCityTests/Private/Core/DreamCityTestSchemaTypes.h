// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityTestSchemaTypes.generated.h"

// Two versions of the same structs, for the tests of reading binary written by a build whose structs differed
// (DreamCityBinarySchema.h): the old as it was written, the new as it is read -- fields moved, added, gone and of
// another kind.

UENUM()
enum class EDreamCityTestShade : uint8
{
	Light,
	Dark,
};

USTRUCT()
struct FDreamCityTestInnerOld
{
	GENERATED_BODY()

	UPROPERTY()
	int32 Count = 0;

	UPROPERTY()
	FString Label;

	UPROPERTY()
	double Gone = 0.0;
};

USTRUCT()
struct FDreamCityTestInnerNew
{
	GENERATED_BODY()

	UPROPERTY()
	FString Label;

	/** Added since: keeps its default. */
	UPROPERTY()
	int32 Added = 7;

	/** An integer then, a floating point now. */
	UPROPERTY()
	double Count = 0.0;
};

USTRUCT()
struct FDreamCityTestOld
{
	GENERATED_BODY()

	UPROPERTY()
	FName Name;

	UPROPERTY()
	TArray<FDreamCityTestInnerOld> Inner;

	UPROPERTY()
	TMap<FName, double> Values;

	UPROPERTY()
	EDreamCityTestShade Shade = EDreamCityTestShade::Light;

	UPROPERTY()
	FVector Where = FVector::ZeroVector;

	UPROPERTY()
	bool bFlag = false;

	UPROPERTY()
	TArray<int32> Numbers;

	UPROPERTY()
	FString Dropped;
};

USTRUCT()
struct FDreamCityTestNew
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<int32> Numbers;

	UPROPERTY()
	bool bFlag = false;

	UPROPERTY()
	FVector Where = FVector::ZeroVector;

	UPROPERTY()
	TArray<FDreamCityTestInnerNew> Inner;

	/** A name then, a string now. */
	UPROPERTY()
	FString Name;

	UPROPERTY()
	TMap<FName, double> Values;

	UPROPERTY()
	EDreamCityTestShade Shade = EDreamCityTestShade::Light;

	UPROPERTY()
	int32 Fresh = 42;
};
