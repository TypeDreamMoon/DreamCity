// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.generated.h"

/**
 * What an identity names. Each kind is a namespace of its own: identities of different kinds never compare
 * equal, and collisions are only looked for within a kind.
 *
 * Seed is not an identity. It marks the hashes that derive random seeds from identities, so seeds use the same
 * encoding without sharing a namespace with anything that is one.
 */
UENUM()
enum class EDreamCityIdKind : uint8
{
	None = 0,
	City,
	Source,
	Edge,
	Node,
	Face,
	Lot,
	Building,
	Scope,
	Instance,
	District,
	Class,
	Grammar,
	Rule,
	KitSlot,
	Party,
	Seed,

	// Kept for traffic, after Seed so that no kind before them changes its byte: a lane of a road, made from its sub-edge, its
	// direction and its ordinal counted out from the road's middle; and a movement through a junction, from one lane to another.
	Lane,
	Movement,

	// Kept for the transit: a rail line, made from its source, and a station on one, from its name.
	Rail,
	Station,

	// Each written with its byte from here on, so that kinds added on branches merged in any order keep theirs: a street, the
	// parent edges a name runs along, made from the one it is known by (DreamCityNamedStreets.h). 22 is taken and not used.
	Street = 21,

	// A shop's room: made from its lot and which of the lot's shops it is (DreamCityRooms.h).
	Room = 23,

	// An address: a door's, made from its lot and its place among the lot's doors, or a lot's own (DreamCityAddresses.h).
	Address = 25,
	// Where a way crosses from one region of a city into another, stopped up while a game keeps one shut: made from the way,
	// the two regions and where along the way (DreamCityRegions.h).
	Blockade = 30,
};

/**
 * A stable identity: the 64-bit hash of a recipe made only of names, GUIDs, topology and canonical ordinals --
 * never of coordinates or the city's seed -- so the same thing gets the same identity after a rebuild. Built with
 * FDreamCityIdBuilder.
 */
USTRUCT()
struct DREAMCITYCORE_API FDreamCityId
{
	GENERATED_BODY()

	/** Kept by a game's save too, wherever an identity is: what a save finds its things by. */
	UPROPERTY(SaveGame)
	uint64 Value = 0;

	UPROPERTY(SaveGame)
	EDreamCityIdKind Kind = EDreamCityIdKind::None;

	FDreamCityId() = default;

	FDreamCityId(const EDreamCityIdKind InKind, const uint64 InValue)
		: Value(InValue)
		, Kind(InKind)
	{
	}

	bool IsValid() const
	{
		return Kind != EDreamCityIdKind::None;
	}

	bool operator==(const FDreamCityId& Other) const
	{
		return Value == Other.Value && Kind == Other.Kind;
	}

	bool operator!=(const FDreamCityId& Other) const
	{
		return !(*this == Other);
	}

	/** Kind first, then value: within one kind this is the "smaller identity" every ownership rule uses. */
	bool operator<(const FDreamCityId& Other) const
	{
		return Kind != Other.Kind ? Kind < Other.Kind : Value < Other.Value;
	}

	/** "DC:face:0123456789abcdef" -- the form logs, override files and the identity sidecar use. */
	FString ToString() const;

	/** Reads what ToString writes. */
	static bool Parse(FStringView Text, FDreamCityId& OutId);

	/** The lower-case name used in the string form ("face", "lot", ...). */
	static const TCHAR* KindName(EDreamCityIdKind Kind);

	/** For in-memory maps only. Never persisted: persisted identities are Value and Kind themselves. */
	friend uint32 GetTypeHash(const FDreamCityId& Id)
	{
		return HashCombineFast(::GetTypeHash(Id.Value), ::GetTypeHash(static_cast<uint8>(Id.Kind)));
	}
};

/**
 * Builds an identity from its recipe.
 *
 * The bytes hashed are: the kind (1 byte), the parent's value (8 bytes, little-endian; zero without a parent),
 * then each field in order --
 *   - an integer: 8 bytes, little-endian;
 *   - an identity: its kind (1 byte) and value (8 bytes, little-endian);
 *   - a string: its UTF-8 length (8 bytes, little-endian), then the UTF-8 bytes;
 *   - a GUID: its four 32-bit parts A, B, C, D, each 4 bytes little-endian;
 *   - a set of identities: the count (8 bytes), then the identities sorted, each as above.
 * The identity is xxHash64 over those bytes. GetTypeHash and FString hashes are never used: they are not stable
 * across engine versions.
 *
 * The encoding is part of every identity ever saved. Changing it renames everything, and the tests pin it with
 * known values.
 */
class DREAMCITYCORE_API FDreamCityIdBuilder
{
public:
	/** bRecordRecipe keeps a readable copy of the recipe for the identity sidecar; the compiler asks for it, the
	 *  runtime does not. */
	explicit FDreamCityIdBuilder(EDreamCityIdKind InKind, const FDreamCityId& Parent = FDreamCityId(), bool bInRecordRecipe = false);

	FDreamCityIdBuilder& Int(int64 Value);
	FDreamCityIdBuilder& Id(const FDreamCityId& Value);
	FDreamCityIdBuilder& Text(FStringView Value);
	FDreamCityIdBuilder& Guid(const FGuid& Value);
	FDreamCityIdBuilder& IdSet(TArrayView<const FDreamCityId> Values);

	FDreamCityId Build() const;

	/** "face(DC:edge:3a1f..., DC:edge:77c0...)"; empty unless recording was asked for. */
	FString Recipe() const
	{
		return bRecordRecipe ? RecipeText + TEXT(")") : FString();
	}

private:
	void WriteBytes(const void* Data, int32 Size);
	void WriteUInt64(uint64 Value);
	void WriteIdBytes(const FDreamCityId& Value);
	void AppendRecipe(const FString& Part);

	EDreamCityIdKind Kind;
	TArray<uint8> Bytes;
	bool bRecordRecipe = false;
	FString RecipeText;
	int32 RecipeFields = 0;
};
