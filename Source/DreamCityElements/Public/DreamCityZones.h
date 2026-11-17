// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityZones.generated.h"

class FDreamCityRandom;

/** What a zone does with the blocks it covers that a district would reserve: nothing, or all of a block for open ground. */
UENUM(BlueprintType)
enum class EDreamCityZoneReserve : uint8
{
	/** Not reserved: the district's reservations leave the blocks in the zone alone. */
	None,
	Park,
	Plaza,
	Square,
};

/** Whether the lots of the blocks a zone covers are built against each other. */
UENUM(BlueprintType)
enum class EDreamCityZoneParty : uint8
{
	/** Lots are built against each other, the edges between them shared walls. */
	Shared,
	/** Every building stands on its own. */
	None,
};

/** A span of lengths, cm, from which each lot draws its own. */
USTRUCT(BlueprintType)
struct DREAMCITYELEMENTS_API FDreamCityZoneLength
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone", meta = (Units = "cm", ClampMin = "0"))
	double Min = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone", meta = (Units = "cm", ClampMin = "0"))
	double Max = 0;

	/** A length from Min to Max (whichever is the lower first) from Random. */
	double Draw(FDreamCityRandom& Random) const;
};

/** A span of shares, percent of a lot, from which each lot draws its own. */
USTRUCT(BlueprintType)
struct DREAMCITYELEMENTS_API FDreamCityZoneShare
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone", meta = (Units = "Percent", ClampMin = "0", ClampMax = "100"))
	double Min = 50;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone", meta = (Units = "Percent", ClampMin = "0", ClampMax = "100"))
	double Max = 70;

	/** A share from Min to Max, from 0 to 1, from Random. */
	double Draw(FDreamCityRandom& Random) const;
};

/** How far a building stands back from its lot's street edges, its open sides and its back. */
USTRUCT(BlueprintType)
struct DREAMCITYELEMENTS_API FDreamCityZoneSetback
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone")
	FDreamCityZoneLength Street;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone")
	FDreamCityZoneLength Sides;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone")
	FDreamCityZoneLength Rear;
};

/** A grammar a zone's lots may draw, and its share of them. */
USTRUCT(BlueprintType)
struct DREAMCITYELEMENTS_API FDreamCityZoneGrammar
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone")
	FName Name;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone", meta = (ClampMin = "0"))
	double Weight = 1.0;
};

/** What a zone's lots may be for, and its share of them. */
USTRUCT(BlueprintType)
struct DREAMCITYELEMENTS_API FDreamCityZoneUse
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone")
	FName Name;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone", meta = (ClampMin = "0"))
	double Weight = 1.0;
};

/**
 * What a zone says over the district it lies in, each rule only where its box is ticked. The block rules -- District,
 * Reserve, Party -- are asked of a block by its centroid, the lot rules -- Height, Setback, Coverage, Grammar, Use, Yard --
 * of a lot by its centroid, and a lot rule replaces the district's own for the lots it covers; Yard is asked of a block
 * too, for its land no lot holds (Docs/City.md, Zones).
 */
USTRUCT(BlueprintType)
struct DREAMCITYELEMENTS_API FDreamCityZoneRules
{
	GENERATED_BODY()

	/** A district of the city: the blocks in the zone take its Fill, its Lots and every rule of its own that the zone
	 *  does not say. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone", meta = (InlineEditConditionToggle))
	bool bDistrict = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone", meta = (EditCondition = "bDistrict"))
	FName District;

	/** How high the buildings are: each lot draws its own from this span. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone", meta = (InlineEditConditionToggle))
	bool bHeight = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone", meta = (EditCondition = "bHeight"))
	FDreamCityZoneLength Height = { 900, 2400 };

	/** How far buildings stand back from their lots' lines, each lot drawing its own. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone", meta = (InlineEditConditionToggle))
	bool bSetback = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone", meta = (EditCondition = "bSetback"))
	FDreamCityZoneSetback Setback;

	/** The most of its lot a building covers, each lot drawing its own limit. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone", meta = (InlineEditConditionToggle))
	bool bCoverage = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone", meta = (EditCondition = "bCoverage"))
	FDreamCityZoneShare Coverage;

	/** The grammars the lots draw from, by weight; with none ticked in, the lots are left without a building. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone", meta = (InlineEditConditionToggle))
	bool bGrammar = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone", meta = (EditCondition = "bGrammar"))
	TArray<FDreamCityZoneGrammar> Grammars;

	/** What the lots are for, by weight, each lot drawing its own: Home, Shop, Office... */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone", meta = (InlineEditConditionToggle))
	bool bUse = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone", meta = (EditCondition = "bUse"))
	TArray<FDreamCityZoneUse> Uses;

	/** The yard grammar the ground round the lots' buildings is dressed with -- and a block's land no lot holds, where the
	 *  zone covers the block; ticked in and none, that ground is left as it is. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone", meta = (InlineEditConditionToggle))
	bool bYard = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone", meta = (EditCondition = "bYard"))
	FName Yard;

	/** Blocks in the zone are reserved whole as open ground of this kind. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone", meta = (InlineEditConditionToggle))
	bool bReserve = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone", meta = (EditCondition = "bReserve"))
	EDreamCityZoneReserve Reserve = EDreamCityZoneReserve::Park;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone", meta = (InlineEditConditionToggle))
	bool bParty = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone", meta = (EditCondition = "bParty"))
	EDreamCityZoneParty Party = EDreamCityZoneParty::Shared;

	bool IsEmpty() const
	{
		return !bDistrict && !bHeight && !bSetback && !bCoverage && !bGrammar && !bUse && !bYard && !bReserve && !bParty;
	}
};

/**
 * A zone as a city reads it: the area it covers and the rules it says. Zones are read from the level, so they are in no
 * .dct: the project compile gathers those that are for the city and keeps them in its definition.
 */
struct DREAMCITYELEMENTS_API FDreamCityZone
{
	/** Where it was read from, for messages: the actor's outliner folder and label. */
	FString Path;

	/** The actor's full name: tells two zones apart that share a path. */
	FString Object;

	/** Overlapping zones say each rule in turn: the one with the higher priority is heard. */
	int32 Priority = 0;

	/** What it covers, a closed ring in the plane, cm; the first point is not repeated. */
	TArray<FVector2D> Ring;

	FDreamCityZoneRules Rules;

	/** Whether the ring takes Point in (even-odd, so a ring that crosses itself leaves the crossed part out). */
	bool Contains(const FVector2D& Point) const;

	/** Whether this zone is heard over Other where they overlap: the higher Priority; of equal priority the later by
	 *  Path, then by Object. */
	bool Outranks(const FDreamCityZone& Other) const;
};
