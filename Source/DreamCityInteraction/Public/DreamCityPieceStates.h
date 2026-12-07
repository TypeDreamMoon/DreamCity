// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"
#include "DreamCitySpotUser.h"
#include "UObject/SoftObjectPtr.h"
#include "DreamCityPieceStates.generated.h"

class UMaterialInterface;
class UStaticMesh;

/** Where a piece of a city is, as it differs from where it was baked: there still, moved, hidden -- drawn nowhere -- carried by
 *  someone, or put away. */
UENUM()
enum class EDreamCityPieceWhere : uint8
{
	There,
	Moved,
	Hidden,
	/** In someone's hands: drawn by a body of its own that goes with them (UDreamCityInteractionSubsystem::Carry). */
	Held,
	/** Put away, into a game's keeping: drawn nowhere until it is placed in the world again (UDreamCityInteractionSubsystem::Stow). */
	Stowed,
};

/** Why a piece is moved or changed, the city's own: what its points are put off for (UDreamCityInteractionSubsystem::
 *  SetPieceOff), bits of a game's own above them. */
namespace DreamCity::Interaction::PieceOff
{
	/** Knocked over, fallen as it lies. */
	inline constexpr uint32 Knocked = 1u << 0;
	/** Bent, by something that hit it. */
	inline constexpr uint32 Bent = 1u << 1;
	/** Taken from where it stood: carried, or put away. */
	inline constexpr uint32 Taken = 1u << 2;
	/** Broken, what is left of it drawn where it stood -- or nothing -- its pieces flung; a door broken open. */
	inline constexpr uint32 Broken = 1u << 3;
	/** Not drawn at this hour: set out by day alone and night has fallen, or the other way about (FDreamCityInteractionTemplate::
	 *  Shown). Its points' alone, as the hour says; never a piece's state. */
	inline constexpr uint32 Unshown = 1u << 7;
	/** The first bit a game may use for reasons of its own. */
	inline constexpr uint32 FirstOfGames = 1u << 8;
}

/** When a changed piece is put back as it was baked (Kits.md, react: Restore). */
UENUM()
enum class EDreamCityPieceRestore : uint8
{
	/** As its kind is: knocked, bent or broken, once nobody has seen it for a while; moved or taken, never but by a load or a
	 *  new round. */
	Default,
	/** Never, but by a load or a new round. */
	Never,
	/** As a new round begins (UDreamCityAgentsSubsystem::ResetRound). */
	Round,
	/** Once nobody has seen it for RestoreAfter seconds. */
	Unseen,
	/** When its owner says so (UDreamCityInteractionSubsystem::RestoreOwned), or a new round begins. */
	Owner,
};

/**
 * How a piece of a city stands now where it differs from how it was baked -- moved, knocked over, bent, hidden, drawn with
 * another mesh -- kept by the piece's identity, nothing of it a pointer or an index of the run: what the world's interaction
 * draws a city's pieces by as their cells are drawn, and what a save keeps of them.
 */
USTRUCT()
struct DREAMCITYINTERACTION_API FDreamCityPieceState
{
	GENERATED_BODY()

	UPROPERTY(SaveGame)
	EDreamCityPieceWhere Where = EDreamCityPieceWhere::There;

	/** Where it is, moved; and where it was baked, once it was found drawn. */
	UPROPERTY(SaveGame)
	FTransform Transform;

	UPROPERTY(SaveGame)
	FTransform Baked;

	UPROPERTY(SaveGame)
	bool bBakedKnown = false;

	/** What draws it moved or changed: its mesh and materials -- its own, its bent mesh, or another's in its place -- and its
	 *  instance's custom data, as the city drew it. */
	UPROPERTY(SaveGame)
	TSoftObjectPtr<UStaticMesh> Mesh;

	UPROPERTY(SaveGame)
	TArray<TSoftObjectPtr<UMaterialInterface>> Materials;

	UPROPERTY(SaveGame)
	TArray<float> CustomData;

	/** Drawn with another mesh in its place, where it stands or moved: bent, or so a game or a city line chose. */
	UPROPERTY(SaveGame)
	bool bReplaced = false;

	/** What its points are put off for (DreamCity::Interaction::PieceOff). */
	UPROPERTY(SaveGame)
	uint32 Off = 0;

	/** When it is put back, and who put it as it is for Owner restores. */
	UPROPERTY(SaveGame)
	EDreamCityPieceRestore Restore = EDreamCityPieceRestore::Default;

	UPROPERTY(SaveGame)
	double RestoreAfter = 600.0;

	UPROPERTY(SaveGame)
	FName Owner;

	/** Who carries it, held. Not saved: a save keeps a piece carried as put down where it was (Interaction.md, Carrying). */
	UPROPERTY()
	FDreamCitySpotUser Holder;

	/** A door's: how far it stands open, a part of the way its door block says -- above 0 swung out of its face or slid, below
	 *  0 swung into it -- drawn at Transform; 0, shut. */
	UPROPERTY(SaveGame)
	float DoorOpen = 0.0f;

	/** A door's lock as a game set it for that door alone (UDreamCityInteractionSubsystem::SetDoorAccess): 0 for none, else one
	 *  more than its EDreamCityDoorAccess. */
	UPROPERTY(SaveGame)
	uint8 DoorAccess = 0;

	/** A game's own flags of the piece -- a switch on or off -- kept and saved with it, meaning nothing to the city. */
	UPROPERTY(SaveGame)
	uint32 Flags = 0;

	/** Kept as it is over rounds, a game's to put back (UDreamCityInteractionSubsystem::SetPieceKept): a new round, a block put
	 *  back as baked and nobody having seen it leave it as it is. Kept even as it stands as baked. */
	UPROPERTY(SaveGame)
	bool bKept = false;

	/** On the world's clock: when it last changed, and when it was last seen -- by any player -- so far as the interaction
	 *  looked. */
	double ChangedAt = 0.0;
	double SeenAt = 0.0;

	/** Its change's number, counting each change of its city's pieces (FDreamCityPieceStates::ChangedSince). */
	UPROPERTY(SaveGame)
	uint64 Serial = 0;

	/** Whether it is drawn other than where and as it was baked. */
	bool IsDrawnElsewhere() const
	{
		return Where == EDreamCityPieceWhere::Moved || (Where == EDreamCityPieceWhere::There && bReplaced);
	}

	/** Whether its original instance is hidden. */
	bool HidesOriginal() const
	{
		return Where != EDreamCityPieceWhere::There || bReplaced;
	}

	/** Whether it says nothing other than as the piece was baked: shown where it was, nothing of it off, no game's flags, no
	 *  door's lock or opening of its own, not kept over rounds -- a state let go of. */
	bool IsAsBaked() const
	{
		return !HidesOriginal() && Off == 0 && Flags == 0 && DoorAccess == 0 && DoorOpen == 0.0f && !bKept;
	}
};

/** A piece's state as a save keeps it: by its identity, and how long ago it changed and was last seen, s. */
USTRUCT()
struct DREAMCITYINTERACTION_API FDreamCityPieceStateSaved
{
	GENERATED_BODY()

	UPROPERTY(SaveGame)
	FDreamCityId Piece;

	UPROPERTY(SaveGame)
	FDreamCityPieceState State;

	UPROPERTY(SaveGame)
	double Age = 0.0;

	UPROPERTY(SaveGame)
	double Unseen = 0.0;
};

/**
 * The pieces of one city that stand other than as they were baked, by identity, each change numbered: at most Capacity of
 * them that may be put back, besides those that may not (IsHeldTo) -- as many as their owners keep. Pure: what is drawn of
 * them is the world's interaction's. Game thread.
 */
class DREAMCITYINTERACTION_API FDreamCityPieceStates
{
public:
	static constexpr int32 Capacity = 4096;

	/** Whether a state is held to, never put back to make room: its owner's to put back, kept over rounds, or in someone's hands. */
	static bool IsHeldTo(const FDreamCityPieceState& State)
	{
		return State.Restore == EDreamCityPieceRestore::Owner || State.bKept || State.Where == EDreamCityPieceWhere::Held;
	}

	/** How many of them are held to (IsHeldTo), and how many may be put back. */
	int32 NumHeldTo() const
	{
		return HeldTo;
	}

	int32 NumMayGo() const
	{
		return States.Num() - HeldTo;
	}

	/** The piece's state; null where it stands as it was baked. */
	const FDreamCityPieceState* Find(const FDreamCityId& Piece) const
	{
		return States.Find(Piece);
	}

	/** The piece's state to learn more of -- where it was baked, what drew it -- as it is found drawn: no change of it. */
	FDreamCityPieceState* FindToLearn(const FDreamCityId& Piece)
	{
		return States.Find(Piece);
	}

	/** Sets the piece's state, numbering the change. */
	FDreamCityPieceState& Set(const FDreamCityId& Piece, const FDreamCityPieceState& State);

	/** Puts the piece back as it was baked; false where it stood so already. The change is numbered all the same. */
	bool Remove(const FDreamCityId& Piece, FDreamCityPieceState* OutWas = nullptr);

	/** The pieces changed after Serial, in the order of their changes, and those put back since -- what a game sends on of
	 *  them (Interaction.md, Over a save). */
	void ChangedSince(uint64 Serial, TArray<TPair<FDreamCityId, FDreamCityPieceState>>& OutChanged, TArray<FDreamCityId>& OutRemoved) const;

	/** The number of the latest change. */
	uint64 GetSerial() const
	{
		return Serial;
	}

	int32 Num() const
	{
		return States.Num();
	}

	const TMap<FDreamCityId, FDreamCityPieceState>& GetStates() const
	{
		return States;
	}

	/** Of those Which takes, the one changed longest ago; an invalid identity for none. */
	FDreamCityId Oldest(TFunctionRef<bool(const FDreamCityId&, const FDreamCityPieceState&)> Which) const;

	void Reset();

private:
	TMap<FDreamCityId, FDreamCityPieceState> States;

	/** Put back, by when: the serial of the change that put each back, for ChangedSince. */
	TMap<FDreamCityId, uint64> Removed;
	uint64 Serial = 0;
	int32 HeldTo = 0;
};
