// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/PrimitiveComponent.h"
#include "DreamCityAgents.h"
#include "DreamCityBlockSnapshot.h"
#include "DreamCityBlockedOpenings.h"
#include "DreamCityDoorLocks.h"
#include "DreamCityKit.h"
#include "DreamCityOccupancy.h"
#include "DreamCityPieceStates.h"
#include "DreamCitySpots.h"
#include "DreamCitySpotUser.h"
#include "GameplayTagContainer.h"
#include "Subsystems/WorldSubsystem.h"
#include "UObject/ObjectKey.h"
#include "DreamCityInteractionSubsystem.generated.h"

class AActor;
class UBoxComponent;
class UDreamCityData;
class UDreamCitySpotComponent;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class USceneComponent;
class UStaticMesh;
struct FDreamCityDrawnCell;
struct FDreamCityInteractionTemplate;
struct FHitResult;

/**
 * Who uses the points of a world's cities and of what is put in it by hand (UDreamCitySpotComponent): one table of who holds each (FDreamCityOccupancy), for every city of the world and
 * everyone in it -- the players, a story's people, a game's characters, the crowds -- so that nobody takes what someone else
 * has. Each city's points come into it as they are first asked after, as their city is at its revision; baked again, what was
 * held of it is lost, and its points come in afresh. A search finds the points nearest first, those its user may use and take;
 * someone takes one by reserving it -- for as long as their walk there takes, half again and ten seconds more, a minute at most
 * -- and then using it, and lets it go. One at a time: taking another, what else they held is let go. What happens is told
 * among the agents' events (DreamCityInteractionEvents.h), and, to code, by OnSpotLost to whoever no longer holds a point.
 * Game thread.
 */
UCLASS()
class DREAMCITYINTERACTION_API UDreamCityInteractionSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	/** How long a reservation lasts beyond the walk there, and at most, s. */
	static constexpr double ReserveSlack = 10.0;
	static constexpr double MaxReserve = 60.0;

	/** The subsystem of the world Context is in; null in a world that has none, as the editor's own. */
	static UDreamCityInteractionSubsystem* Get(const UObject* Context);

	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** The number City's points go by (FDreamCitySpotRef::Source), its points come in as they are now: as it was baked last
	 *  time, the same; baked again, a new one, and what was held of it before lost. */
	int32 AddCity(const UDreamCityData& City);

	/** The city of a source; null for a component's, or one gone. */
	const UDreamCityData* CityOf(int32 Source) const;

	/** The source City's points go by, where they have come in; 0 where not. */
	int32 FindCity(const UDreamCityData& City) const;

	/** How many points are held and how, of how many sources, and how many pieces are off (DreamCity.Interact.Report). */
	FString Report() const;

	/** One of City's points, by its item and which of its points. */
	FDreamCitySpotRef RefOf(const UDreamCityData& City, int32 Item, int32 Point);

	/** A point component's points come in, as it registers, made from what it says (UDreamCitySpotComponent::Rebuild); and
	 *  go as it does -- whoever held one told it is lost. Where it stands now, as it moves; and off for a reason, or on. */
	void AddComponent(UDreamCitySpotComponent& Component);
	void RemoveComponent(UDreamCitySpotComponent& Component);
	void MoveComponent(UDreamCitySpotComponent& Component);
	void SetComponentOff(UDreamCitySpotComponent& Component, uint32 Reason, bool bOff);

	/** Whether a component's key is its own: of two with one key, the one registered later is not kept (DCI1006). */
	void CheckKey(UDreamCitySpotComponent& Component);

	/** The point component of a source; null for a city's, or one gone. */
	UDreamCitySpotComponent* ComponentOf(int32 Source) const;

	/** The point components whose points have come in, in the order of their sources. */
	void GetComponents(TArray<UDreamCitySpotComponent*>& Out) const;

	/** Counts each time a point component comes in, goes or moves: whoever keeps where their points are -- a crowd going to
	 *  them as to its city's -- looks again as it changes. */
	int32 GetComponentsRevision() const
	{
		return ComponentsRevision;
	}

	/** A kit's slot as one of the world's cities keeps it, for a component that names it: of the cities whose points have come in,
	 *  then of the world's city actors. Null for none. */
	const FDreamCityInteractionTemplate* FindKitSlot(const FString& Kit, FName Slot) const;

	/** The points Search asks for, nearest first -- across the ground, then up and down; ties by source, item and point. Of
	 *  every city of the world where Search names none: each city actor's points come in as it is first searched. */
	void FindSpots(const FDreamCitySpotSearch& Search, TArray<FDreamCityFoundSpot>& Out);

	/** One point as it is now; false where its source is gone, or it has no such point. */
	bool Resolve(const FDreamCitySpotRef& Ref, FDreamCityFoundSpot& Out);

	/** The other points of its piece a point takes with it (FDreamCityKitPoint::Blocks). */
	TArray<FDreamCitySpotRef> BlocksOf(const FDreamCitySpotRef& Ref);

	/** Whether User may use and take a point now. */
	bool CanTake(const FDreamCitySpotRef& Ref, const FDreamCitySpotUser& User);

	/**
	 * Reserves a point for User, who reaches it in WalkSeconds: until then half again and ReserveSlack more, MaxReserve at most,
	 * on the city's clock for its people -- a crowd's, its cast -- and on the world's for the players and a game's characters.
	 * What else they held let go. False where they may not have it.
	 */
	bool Reserve(const FDreamCitySpotRef& Ref, const FDreamCitySpotUser& User, double WalkSeconds);

	/** Puts off when User's reservation runs out, as Reserve would from now. */
	bool Renew(const FDreamCitySpotRef& Ref, const FDreamCitySpotUser& User, double WalkSeconds);

	/** A point in use by User: what they reserved, or taken straight away. False where they may not have it. */
	bool Occupy(const FDreamCitySpotRef& Ref, const FDreamCitySpotUser& User);

	/** Lets go what User holds of a point; false where it is not theirs. */
	bool Release(const FDreamCitySpotRef& Ref, const FDreamCitySpotUser& User);

	/** Lets go all those Which takes hold, untold: a crowd made again, someone of it gone. */
	int32 ReleaseWhere(TFunctionRef<bool(const FDreamCitySpotUser&)> Which);

	/** Lets go each point Which takes, untold: what a save takes the place of. */
	int32 ReleaseIf(TFunctionRef<bool(const FDreamCitySpotRef&, const FDreamCitySpotUser&)> Which);

	/** Holds a point for User as a save had it, untold: in use, or reserved for SecondsLeft more; what else they hold kept. False
	 *  where they may not have it now. */
	bool Hold(const FDreamCitySpotRef& Ref, const FDreamCitySpotUser& User, bool bUsed, double SecondsLeft);

	/** Puts a piece of City's off for Reason, or on again: whoever is at it put out. */
	void SetPieceOff(const UDreamCityData& City, int32 Item, uint32 Reason, bool bOff);

	/** How a point stands, and who holds it. */
	EDreamCitySpotState StateOf(const FDreamCitySpotRef& Ref) const
	{
		return Occupancy.StateOf(Ref);
	}

	const FDreamCityOccupant* FindHolder(const FDreamCitySpotRef& Ref) const
	{
		return Occupancy.Find(Ref);
	}

	/** The point User holds; an invalid one for none. */
	FDreamCitySpotRef HeldBy(const FDreamCitySpotUser& User) const;

	const FDreamCityOccupancy& GetOccupancy() const
	{
		return Occupancy;
	}

	/** Who may use what, from now on (IDreamCityInteractionPolicy); none puts back the points' own Users. */
	void SetPolicy(TSharedPtr<IDreamCityInteractionPolicy> InPolicy);

	/** Whether an item of City is a door (its template has a door block). */
	bool IsDoor(const UDreamCityData& City, int32 Item) const;

	/** A door's door block (FDreamCityKitDoor): how it opens, how long it takes, when it shuts; null for no door. */
	const FDreamCityKitDoor* DoorBlockOf(const UDreamCityData& City, int32 Item) const;

	/** A door's way through, where it stands (FDreamCityDoorWay): what someone going in walks through to Depth past it, cm,
	 *  and someone coming out walks out of. False where the item is no door. */
	bool DoorWay(const UDreamCityData& City, int32 Item, FDreamCityDoorWay& Out, double Depth = 120.0) const;

	/** The door of City that opens the way out made of a point of its (UDreamCityData::Points: a door's, an entry's); INDEX_NONE
	 *  where none does -- a way out the bake made, or one with no door to it. */
	int32 DoorOfPoint(const UDreamCityData& City, const FDreamCityId& Point) const;

	/** The door of City that opens a way out of its (UDreamCityData::Connections, by index); INDEX_NONE where none does: what a
	 *  rule that speaks of ways out -- a shop's, an interior's -- finds the doors of them by. */
	int32 DoorItemOf(const UDreamCityData& City, int32 Connection) const;

	/** A door of City asked about: its piece, the way out it opens and what that opens into, the hour now; who would go through
	 *  and from where left as they are. False where the item is no door. */
	bool QueryDoor(const UDreamCityData& City, int32 Item, FDreamCityDoorQuery& Out) const;

	/**
	 * Whether a door of City lets User through from Side now -- none for nobody in particular, as the navigation asks -- and
	 * which layer said so (EDreamCityDoorLayer): what a game set for that door, then the interiors' rule, then the shops' rule,
	 * then the interaction's own. Locked, and said (DCI1013), where the item is no door. Game thread.
	 */
	EDreamCityDoorAccess IsDoorLocked(const UDreamCityData& City, int32 Item, const FDreamCitySpotUser& User = FDreamCitySpotUser(),
		EDreamCityDoorSide Side = EDreamCityDoorSide::Outside, EDreamCityDoorLayer* OutSaidBy = nullptr) const;

	/** The rule of a layer between a game's and the interaction's own -- Interior or Shop -- from now on; none takes it away. Every
	 *  city's doors told changed. */
	void SetDoorRule(EDreamCityDoorLayer Layer, TSharedPtr<IDreamCityDoorRule> Rule);

	/** Who lives where, asked by the interaction's own rule of a home's door from outside it before anyone's crowd, from now on;
	 *  none takes it away. Every city's doors told changed. */
	void SetHomeRule(TSharedPtr<IDreamCityHomeRule> Rule);

	/** What a door of City lets through, as a game says for it alone -- unset, as its rules say again -- kept with how it stands
	 *  until Owner restores what it owns (RestoreOwned), or a new round begins. False, and said (DCI1013), for no door. */
	bool SetDoorAccess(const UDreamCityData& City, int32 Item, TOptional<EDreamCityDoorAccess> Access, FName Owner = NAME_None);

	/** What a layer's rule says changed: of every door of City -- of every city's, City null -- as a clock is set or a save taken
	 *  back; or of the doors of those ways out alone (UDreamCityData::Connections), as shops open and close. Told on. */
	void DoorRulesChanged(const UDreamCityData* City = nullptr);
	void DoorRulesChanged(const UDreamCityData& City, TConstArrayView<int32> Connections);

	/** Told as what a door of City lets through may have changed, or it opened or shut: its items; none for every door of City,
	 *  City null for every city's. What the navigation marks doorways again by. */
	TMulticastDelegate<void(const UDreamCityData* City, TConstArrayView<int32> Items)> OnDoorAccessChanged;

	/** The interaction's own rule: a shop's door opens from outside from this hour of the city's clock until that. */
	static constexpr double ShopOpens = 10.0;
	static constexpr double ShopCloses = 22.0;

	/**
	 * Opens a door of City for User coming from Side, By the actor they are where they are one -- none of it blocks the door --
	 * as its door block says: swung away from them, or out or in as it says it swings; slid towards its start; a curtain gone
	 * through, not moved. Not where its lock does not let them through: Refused told, with why and which layer said so --
	 * unless bForce, which opens it whatever its lock says, this once. Opened told as it begins to open; it stands open as it is
	 * kept, its cell drawn again and over a save, and shuts of itself its Close seconds after it is open, nobody in its way.
	 * False, and said (DCI1013), for no door.
	 */
	bool OpenDoor(const UDreamCityData& City, int32 Item, const FDreamCitySpotUser& User, EDreamCityDoorSide Side, bool bForce = false, AActor* By = nullptr);

	/** Shuts a door of City, swung or slid back: Closed told as it is shut. False where it stands shut. */
	bool CloseDoor(const UDreamCityData& City, int32 Item, const FDreamCitySpotUser& User = FDreamCitySpotUser(), AActor* By = nullptr);

	/** How far a door of City stands open now: 0 shut, towards 1 swung out of its face or slid, towards -1 swung into it. */
	float DoorOpenOf(const UDreamCityData& City, int32 Item) const;

	/** Whether a door of City is swinging or sliding now. */
	bool IsDoorMoving(const UDreamCityData& City, int32 Item) const;

	/** Which side of a door of City one of its points is on: its first way through, in front of its face, outside; its second
	 *  inside. A point of no door's, outside. */
	EDreamCityDoorSide DoorSideOf(const UDreamCityData& City, int32 Item, int32 Point) const;

	/** Where a door of City is drawn standing Open open (DoorOpenOf): turned on its hinge, up through it, or slid along its face;
	 *  false where it is no door, or its block says too little of where its hinge is. */
	bool DoorTransformAt(const UDreamCityData& City, int32 Item, float Open, FTransform& Out) const;

	/** How many doors swing or slide at once at most -- the rest are put open or shut at once (DCI1014) -- and how long one
	 *  with someone in its way waits before it tries again, s. */
	static constexpr int32 MaxMovingDoors = 8;
	static constexpr double DoorWaits = 0.5;

	/** Now, on the clock a user's reservations run out by. */
	double NowFor(const FDreamCitySpotUser& User) const;
	static EDreamCitySpotClock ClockOf(const FDreamCitySpotUser& User);

	/** Told to code as someone holds a point no more but for letting it go themselves: put off, the point lost, run out. */
	TMulticastDelegate<void(const FDreamCitySpotLost&)> OnSpotLost;

	/** A cell a city draws now, drawn or drawn again, and gone (DreamCity::Drawn): what the drawers tell, through the hooks
	 *  the module sets. */
	void CellDrawn(const FDreamCityDrawnCell& Cell);
	void CellGone(const UObject& Owner, const FIntPoint& Cell);

	/** Told on as a cell is drawn or drawn again, once the interaction has taken it in, with the box its pieces are drawn in;
	 *  and as it is gone. What code that keeps something of each drawn cell -- the navigation's doorways and obstacles --
	 *  follows, the drawers' own hooks being the interaction's alone. A cell gone is told by its drawer's key, as its drawer
	 *  may be gone before it is. */
	TMulticastDelegate<void(const FDreamCityDrawnCell& Cell, const FBox& Bounds)> OnCellDrawn;
	TMulticastDelegate<void(FObjectKey Owner, const FIntPoint& Cell)> OnCellGone;

	/** Where a piece of City is drawn now -- any piece, by its instance's identity -- the instanced mesh and which of its
	 *  instances; false where no cell drawn now draws it, or it is drawn as triangles of a bend or a cut, no instance. */
	bool FindDrawn(const UDreamCityData& City, const FDreamCityId& Piece, UInstancedStaticMeshComponent*& OutComponent, int32& OutInstance);

	/** The piece of a city's a hit is on -- a ray's, a sweep's, a collision's -- its city and identity, and whether it moves
	 *  (it reacts, is carried or is a door): on an instanced mesh of pieces, or on a lot's merged collision, the piece where it
	 *  was hit (UDreamCityLotCollisionComponent::PieceAt), which never moves. False for a hit on nothing of a city's pieces. */
	bool ResolveHit(const FHitResult& Hit, const UDreamCityData*& OutCity, FDreamCityId& OutPiece, bool* bOutMoves = nullptr) const;

	/** How many cells are drawn now, of every city; and of those, how many have which of their pieces is where found already. */
	int32 NumDrawnCells() const
	{
		return DrawnCells.Num();
	}

	int32 NumIndexedCells() const;

	/** How a piece of City stands now where it differs from how it was baked; null where it does not. And all of City's that
	 *  differ; null for a city none of whose do. */
	const FDreamCityPieceState* PieceStateOf(const UDreamCityData& City, const FDreamCityId& Piece) const;
	const FDreamCityPieceStates* PieceStatesOf(const UDreamCityData& City) const;

	/**
	 * Sets how a piece of City stands -- moved, knocked over, bent, hidden, drawn with another mesh -- or, There and not
	 * replaced, puts it back as it was baked: its original instance hidden or shown again where its cell is drawn now, and as
	 * its cell is drawn later; what draws it moved or changed made, moved or taken away. What the interaction's reactions do,
	 * and a save gives back.
	 */
	void SetPieceState(const UDreamCityData& City, const FDreamCityId& Piece, const FDreamCityPieceState& State);

	/**
	 * Hides any piece of City, by its instance's identity -- drawn nowhere, nothing to hit -- or draws Mesh made of Materials
	 * in its place, the original's custom data and all (Materials empty, the mesh's own); either until Owner restores what it
	 * owns (RestoreOwned), the piece is restored, or a new round begins. False, and said (DCI1011), where City has no such
	 * piece, or draws it as the triangles of a bend or a cut. What another part of a game -- a shop's room, its window --
	 * changes a city's pieces by (Interaction.md, Pieces changed).
	 */
	bool HidePiece(const UDreamCityData& City, const FDreamCityId& Piece, FName Owner);
	bool ReskinPiece(const UDreamCityData& City, const FDreamCityId& Piece, UStaticMesh* Mesh, TConstArrayView<UMaterialInterface*> Materials, FName Owner);

	/**
	 * Withholds pieces of City from being drawn, by their instances' identities, or draws them again: each drawn as nothing
	 * where its cell is drawn, now or later, nothing of it to hit -- as a rule says, not as the piece changed: a blockade's props
	 * while it is open (UDreamCityBlockadePropsSubsystem). Nothing of it kept, saved or counted among the pieces changed; a new
	 * round, a load, its blocks put back leave it withheld. A piece hidden by a state of its own stays so as that is let go of
	 * while it is withheld; one changed otherwise -- knocked over, drawn with another mesh -- by none who holds to it
	 * (FDreamCityPieceStates::IsHeldTo) is put back as it was baked as it is withheld.
	 */
	void SetPiecesWithheld(const UDreamCityData& City, TConstArrayView<FDreamCityId> Pieces, bool bWithheld);
	bool IsPieceWithheld(const UDreamCityData& City, const FDreamCityId& Piece) const;
	int32 NumWithheld(const UDreamCityData& City) const;

	/**
	 * A game's own flags of a piece of City -- a switch on or off, a machine sold out -- those of Mask set as Flags says, the rest
	 * kept: kept with how the piece stands and saved with it, put back as a new round begins where nothing else of it says
	 * otherwise. They mean nothing to the city. False for an invalid identity.
	 */
	bool SetPieceFlags(const UDreamCityData& City, const FDreamCityId& Piece, uint32 Flags, uint32 Mask = ~0u);
	uint32 GetPieceFlags(const UDreamCityData& City, const FDreamCityId& Piece) const;

	/** Puts a piece of City back as it was baked, however it was changed; false where it stood so already. Kept over rounds, it
	 *  is kept so still. */
	bool RestorePiece(const UDreamCityData& City, const FDreamCityId& Piece);

	/**
	 * Keeps a piece of City as it is over rounds, or no longer: a story's piece -- a kiosk broken that stays broken. A new round,
	 * a block put back as baked (ResetBlocks) and nobody having seen it for a while leave it as it is, however it is changed
	 * since; RestorePiece and a snapshot taken back set how it stands, kept still. Saved with it. False for an invalid identity.
	 */
	bool SetPieceKept(const UDreamCityData& City, const FDreamCityId& Piece, bool bKept);
	bool IsPieceKept(const UDreamCityData& City, const FDreamCityId& Piece) const;

	/**
	 * A gate a story opens and shuts (Interaction.md, A story's pieces): opened, the lock Owner set on it let go and it opened as if forced, by
	 * Owner; shut, it shut and locked by Owner, so that nobody opens it -- the player, a game's characters, the crowd, the
	 * navigation -- until Owner opens it. Owner's lock is let go as a new round begins, as any game's: set it each round. False,
	 * and said (DCI1013), where Item is no door.
	 */
	bool SetGateOpen(const UDreamCityData& City, int32 Item, bool bOpen, FName Owner = TEXT("Story"));

	/** Puts back every piece Owner hid or drew another in place of, of every city; how many. */
	int32 RestoreOwned(FName Owner);

	/** Puts back every piece of every city, its body put away: as a new round begins. */
	void RestoreAll();

	/** What of City's pieces stands other than baked, for a save -- one set going, where it is now; and taken back: those the
	 *  save has as it had them, what City draws no instance of now said (DCI1008) and let go, the rest put back. */
	void CapturePieces(const UDreamCityData& City, TArray<FDreamCityPieceStateSaved>& Out) const;
	void RestorePieces(const UDreamCityData& City, TConstArrayView<FDreamCityPieceStateSaved> Saved);

	/**
	 * How the pieces of some of City's blocks stand, taken into memory: those that stand other than baked -- knocked over,
	 * broken, moved, carried (as put down where they are), going (where they are now), a door open, a game's flags -- by the
	 * block each was baked in, and each block's print. Not what an owner hid or drew another in place of, nor a door's lock.
	 * Blocks empty, every block's and what stands on none (Interaction.md, Snapshots).
	 */
	FDreamCityBlockSnapshot CaptureBlocks(const UDreamCityData& City, TConstArrayView<FDreamCityId> Blocks);

	/**
	 * Takes a snapshot back, all of it in this frame, or over frames as the spread says (SetBlockSpread): each of its blocks the
	 * city has -- by identity, else found again by its print -- as the snapshot had it, its pieces that stand otherwise and the
	 * snapshot had not put back; every other block left as it is. A piece of the snapshot the city has no longer is found again
	 * by its slot and where it was baked, within FollowPieceWithin, in its block; else lost. What an owner hid or drew another in
	 * place of, and a door's lock, left as they are. Said in a line (DCI1025) as all is set, a warning where anything was lost.
	 * Spread, the report's PutBack is how many are to be put back, the line how many were.
	 */
	FDreamCityBlockRestoreReport RestoreBlocks(const UDreamCityData& City, const FDreamCityBlockSnapshot& Snapshot);

	/** Puts back as baked every piece of City's blocks given that stands otherwise -- every block's and what stands on none,
	 *  Blocks empty -- but what an owner hid or drew another in place of, and a door's lock, in this frame or over frames as the
	 *  spread says; how many, or spread, how many are to be. */
	int32 ResetBlocks(const UDreamCityData& City, TConstArrayView<FDreamCityId> Blocks);

	/** Whether blocks taken back or put back are set over frames, and how much a frame; off unless set. */
	void SetBlockSpread(const FDreamCityBlockSpread& Spread);
	const FDreamCityBlockSpread& GetBlockSpread() const
	{
		return BlockSpread;
	}

	/** Whether blocks taken back or put back over frames are being set still. */
	bool IsSettingBlocks() const
	{
		return BlockJob.IsSet();
	}

	/** What is left of blocks being set over frames set now, and told. Done of itself before blocks are taken, taken back or put
	 *  back again, a city's pieces taken or taken back for a save, or a new round begun. */
	void FinishBlocks();

	/** How the last blocks taken back or put back were set. */
	const FDreamCityBlockSpreadStats& GetBlockSpreadStats() const
	{
		return BlockSpreadStats;
	}

	/** Told as blocks taken back or put back are all set -- at once, or over frames as the last is. */
	TMulticastDelegate<void(const UDreamCityData& City)> OnBlocksSet;

	/** How many of the pieces baked in Block stand other than baked now -- what an owner changed not counted. */
	int32 NumChangedIn(const UDreamCityData& City, const FDreamCityId& Block);

	/** The block a piece of City was baked in -- by where it was baked, on its road's side -- or none. */
	FDreamCityId BlockOfPiece(const UDreamCityData& City, const FDreamCityId& Piece);

	/** How far from where a piece a snapshot had was baked one of its slot is found again, cm. */
	static constexpr double FollowPieceWithin = 100.0;

	/** Told as a piece of a city stands other than it did, the box it stood in before and the box it stands in now -- either
	 *  empty where it stood or stands nowhere: what the navigation is made again round. Not a door's: its opening and lock are
	 *  told by OnDoorAccessChanged. Blocks taken back or put back as baked are told once as all their pieces are set: each
	 *  place where pieces changed as one box, Before, After empty. */
	TMulticastDelegate<void(const UDreamCityData& City, const FBox& Before, const FBox& After)> OnAreaChanged;

	/** Said once after the places of such pieces have each been told (OnAreaChanged): a listener that makes something again
	 *  round each may gather them while IsTellingAreas and make each thing again once, here. */
	TMulticastDelegate<void()> OnAreasTold;

	bool IsTellingAreas() const { return bTellingAreas; }

	/**
	 * What of City's pieces that move stands in the way within Where now, each piece once and the box it stands in, in the
	 * world: of those that react or may be carried -- no door, nothing a grammar marked -- one where it was baked, as it was
	 * baked or drawn there with another mesh, its body made ready or not; one moved -- knocked over and come to rest, put down,
	 * thrown and come to rest, placed -- where it is now. Not one carried, going, put away or hidden. What the navigation's
	 * obstacles are made of, round what OnAreaChanged says. Do changes no piece. Game thread.
	 */
	void ForEachObstacle(const UDreamCityData& City, const FBox& Where, TFunctionRef<void(const FDreamCityId& Piece, const FBox& Box)> Do);

	/**
	 * What of a piece standing in Box (ForEachObstacle) takes the ground under Headroom over its lowest, into Out: what its mesh
	 * takes where it stands now (DreamCity::Agents::FootprintBelow) -- a lamp's post, not its arm over the road; all of one
	 * knocked over and lying -- or, with no mesh to read, the box as high, and false: one drawn by a cell not drawn now, say.
	 * Game thread.
	 */
	bool GroundOf(const UDreamCityData& City, const FDreamCityId& Piece, const FBox& Box, double Headroom, TArray<FBox>& Out);

	/** How often what is put back once unseen is looked at, s; and how far off the players must all be, besides seeing neither
	 *  where it is nor where it was, cm. */
	static constexpr double RestoreEvery = 1.0;
	static constexpr double UnseenFrom = 6000.0;

	/** How many pieces are drawn moved or changed, of every city. */
	int32 NumMovedDrawn() const
	{
		return MovedAt.Num();
	}

	/**
	 * A piece of City hit by something coming at Velocity, cm/s -- a vehicle, anything fast -- as its react says (Knock): too
	 * slow for its Speed, Fixed or saying none, nothing; Bend, drawn with its bent mesh where it stands; Tip, Fly or Slide,
	 * given a body and set going, its points put off, to come to rest where it falls and be drawn there. Told among the agents'
	 * events (DreamCity.Event.Piece.Knocked, .Bent). False where it does not move.
	 *
	 * Mass, kg, is what hit it's: of how fast it came, the piece feels as much as a thing so much heavier or lighter gives one
	 * of its own as the two bounce apart, all of it at most, and is set going as fast as the two would go on together. A thing
	 * far lighter knocks over nothing heavy however fast it comes; a car sets a lamp going a little slower than it came. 0 --
	 * or a piece of no mass -- for all of it, as of a thing far heavier.
	 */
	bool Knock(const UDreamCityData& City, const FDreamCityId& Piece, const FVector& Velocity, AActor* By = nullptr, double Mass = 0.0);

	/** The same for a piece kicked or pushed by someone on foot, going at Velocity, as its react's Kick says -- its Knock where
	 *  it says none (DreamCity.Event.Piece.Kicked). */
	bool Kick(const UDreamCityData& City, const FDreamCityId& Piece, const FVector& Velocity, AActor* By = nullptr);

	/** How many pieces have a body of their own now, loose or made ready; and the one of a piece, null for none. */
	int32 NumPromoted() const
	{
		return Promoted.Num();
	}
	class ADreamCityPieceActor* FindPromoted(const UDreamCityData& City, const FDreamCityId& Piece) const;

	/** How many pieces flung from pieces broken there are now: with bodies of their own, or drawn where they lie. */
	int32 NumFragments() const;

	/** Where each of the pieces flung from a piece broken is now: its body where it has one, else drawn where it came to rest.
	 *  None where it is not broken, or what flew from it is gone. */
	void FragmentsOf(const UDreamCityData& City, const FDreamCityId& Piece, TArray<FTransform>& Out) const;

	/** At most so many pieces have a body of their own at once; what is made ready is looked at so often, s; one loose and at
	 *  rest so long, with nothing fast near, is drawn where it lies, s. */
	static constexpr int32 MaxPromoted = 64;
	static constexpr double ReadyEvery = 0.25;
	static constexpr double RestFor = 2.0;

	/**
	 * Carrying (Interaction.md, Carrying). A piece of City its kit says may be carried (carry { }) -- where it was baked or
	 * moved, not going, carried or put away -- taken up into Hand by User: a body of its own goes with Hand, its grip at
	 * Socket, in nobody's way and pushing nothing; its original hidden, its points off; what stood on it, where it reacts, let
	 * fall. Kept so until a new round, as a piece moved is. Told among the agents' events (DreamCity.Event.Piece.Taken). False,
	 * said (DCI1015), where it may not be; false where no body is to be had (DCI1010) or it is drawn nowhere now.
	 */
	bool Carry(const UDreamCityData& City, const FDreamCityId& Piece, const FDreamCitySpotUser& User, USceneComponent* Hand, FName Socket = NAME_None, AActor* By = nullptr);

	/** A piece carried put down at Where -- on the ground, as the game finds it -- drawn there, moved, its points with it
	 *  (DreamCity.Event.Piece.Moved). False, said (DCI1015), where nobody carries it. */
	bool Drop(const UDreamCityData& City, const FDreamCityId& Piece, const FTransform& Where, AActor* By = nullptr);

	/** A piece carried thrown, going at Velocity, cm/s, where its carry says it may be (Throw): let go to fly, and drawn where it
	 *  comes to rest, as a piece knocked over is (DreamCity.Event.Piece.Moved as it does). False, said (DCI1015), otherwise. */
	bool Throw(const UDreamCityData& City, const FDreamCityId& Piece, const FVector& Velocity, AActor* By = nullptr);

	/** A piece carried, or one that may be standing where it is, put away into a game's keeping: drawn nowhere, its points off,
	 *  until it is placed (DreamCity.Event.Piece.Taken, put away). The game keeps which piece of which city it has. */
	bool Stow(const UDreamCityData& City, const FDreamCityId& Piece, AActor* By = nullptr);

	/** A piece put away placed in the world again at Where, anywhere (DreamCity.Event.Piece.Moved). */
	bool Place(const UDreamCityData& City, const FDreamCityId& Piece, const FTransform& Where, AActor* By = nullptr);

	/** Whether a piece is carried now, and by whom; what someone carries, of every city. */
	bool IsCarried(const UDreamCityData& City, const FDreamCityId& Piece, FDreamCitySpotUser* OutHolder = nullptr) const;
	void CarriedBy(const FDreamCitySpotUser& User, TArray<TPair<const UDreamCityData*, FDreamCityId>>& Out) const;

	/** Where a piece carried, or going, would lie put down where it is now: upright, turned as it faces, on what is below it. */
	FTransform DownWhereItIs(const UDreamCityData& City, const FDreamCityId& Piece) const;

	/** What a piece is carried as, from its kit's carry block -- its grip in its own frame; null where it may not be. */
	const FDreamCityKitCarry* CarryOf(const UDreamCityData& City, int32 Item) const;

	/** A piece that may be carried, on the ground now: of which city, which item and piece, and where it stands -- moved, or
	 *  where it was baked. */
	struct FCarriable
	{
		const UDreamCityData* City = nullptr;
		int32 Item = INDEX_NONE;
		FDreamCityId Piece;
		FTransform Transform;
	};

	/** The pieces of every city of the world that may be carried and are on the ground now -- none carried, going, put away or
	 *  hidden -- within Radius of Location across the ground, from Below it to Above it: nearest first, in all three -- of two
	 *  stacked, the lower to someone standing by them. */
	void FindCarriable(const FVector& Location, double Radius, double Below, double Above, TArray<FCarriable>& Out);

	/** Where a piece would stand put down at Location, turned Yaw about its up: upright, its foot on what is below Location --
	 *  neither Ignore nor its own body hit -- at Location's height where nothing is. */
	FTransform DownAt(const UDreamCityData& City, const FDreamCityId& Piece, const FVector& Location, double Yaw, const AActor* Ignore = nullptr);

	/** Told as a piece carried is taken from whoever carries it otherwise than by their putting it down, throwing it or putting
	 *  it away: put back as baked, a new round, a save taken back, or whoever carried it gone -- put down where it was. */
	TMulticastDelegate<void(const UDreamCityData& City, const FDreamCityId& Piece, const FDreamCitySpotUser& Holder)> OnCarryLost;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	/** A city whose points come in, as it was baked when they did. */
	struct FCitySource
	{
		TWeakObjectPtr<const UDreamCityData> City;
		int32 Revision = INDEX_NONE;

		/** Its items drawn by day or by night alone (FDreamCityInteractionTemplate::Shown), once looked for: their points put
		 *  off while they are not drawn, and on again as they are; and whether it was night as they last were. */
		TArray<int32> TimedItems;
		bool bTimedFound = false;
		bool bTimedNight = false;
		/** And the round they last were in (FDreamCityInteractionTemplate::Rounds). */
		EDreamCityRound TimedRound = EDreamCityRound::R1;
	};

	/** Whether it is night as what the world sets out by day and packs away by night says (UDreamCityShownSubsystem). */
	bool IsNightNow() const;

	/** The game's round as the world shows it (UDreamCityShownSubsystem::SetRound). */
	EDreamCityRound RoundNow() const;

	/** Puts the points of a city's pieces drawn by day or night alone off while they are not drawn, and on as they are:
	 *  whoever held one put out, told (Spot.Lost). As a city's points come in, and as the night falls and lifts. */
	void TendTimed(int32 Source, FCitySource& City);

	/** A source's city, at its revision still; null where it is gone or baked again -- what was held of it then lost. */
	const UDreamCityData* LiveCity(int32 Source);

	/** The points of a source's item, where they are now: a city's item's, or a component's own; false for a source gone. */
	bool SpotsOfSource(int32 Source, int32 Item, TArray<FDreamCitySpot>& Out);

	/** What a city's points let go of before tells. */
	void TellLost(TConstArrayView<FDreamCitySpotLost> Lost);

	/** Tells an event of the points among the agents': of a point of the kind use taken into use, Used besides. */
	void Tell(const FGameplayTag& Tag, const FDreamCitySpotRef& Ref, const FDreamCitySpotUser& User, EDreamCitySpotLoss Why);

	/** The Events of points that name no registered tag, said once each (DCI1012). */
	TSet<FString> SaidEvents;

	/** The rules of the Interior and Shop layers; and who lives where, for a home's. */
	TSharedPtr<IDreamCityDoorRule> DoorRules[2];
	TSharedPtr<IDreamCityHomeRule> HomeRule;

	/** Each city's doors as they are first asked after: of each door's item, the point of the way out it opens -- of those its
	 *  piece links, the nearest -- the way out, its lot and what it opens into; and the door of each way out. */
	struct FDoorOf
	{
		FDreamCityId DoorPoint;
		FDreamCityId Lot;
		int32 Connection = INDEX_NONE;
		EDreamCityDoorKind Kind = EDreamCityDoorKind::Other;
	};
	struct FCityDoors
	{
		int32 Revision = INDEX_NONE;
		TMap<int32, FDoorOf> ByItem;
		TMap<int32, int32> ItemOfConnection;
		TMap<FDreamCityId, int32> ItemOfPoint;
	};
	mutable TMap<TObjectKey<UDreamCityData>, FCityDoors> Doors;
	const FCityDoors& DoorsOf(const UDreamCityData& City) const;

	/** The interaction's own rule (EDreamCityDoorLayer::Default). */
	EDreamCityDoorAccess DefaultDoorAccess(const FDreamCityDoorQuery& Query) const;

	/** The region a lot of City is of (FDreamCityLot::Region); None for one of none. */
	FName RegionOfLot(const UDreamCityData& City, const FDreamCityId& Lot) const;

	/** Whether the door Query asks of is locked to its user by the region its lot is of, shut, or by a closed blockade it is a
	 *  piece of (EDreamCityDoorLayer::Region). */
	bool IsShutByRegion(const UDreamCityData& City, const FDreamCityDoorQuery& Query) const;

	/** Whether the door Query asks of is a piece of a blockade of City closed now (FDreamCityBlockade::Pieces,
	 *  DreamCity::Regions::IsBlockadeClosed): a station's gates, its Gate blockade closed. */
	bool IsShutByBlockade(const UDreamCityData& City, const FDreamCityDoorQuery& Query) const;

	/** Each city's blockades by the pieces of them, made as a door of it is first asked of; Blockades its blockades' number
	 *  then. */
	struct FPieceBlockades
	{
		int32 Blockades = INDEX_NONE;
		TMap<FDreamCityId, TArray<FDreamCityId>> Of;
	};
	mutable TMap<TObjectKey<UDreamCityData>, FPieceBlockades> PieceBlockades;

	/** Each city's lots' regions, by lot, made as a door of it is first asked of; Lots its lots' number then. */
	struct FLotRegions
	{
		int32 Lots = INDEX_NONE;
		TMap<FDreamCityId, FName> Of;
	};
	mutable TMap<TObjectKey<UDreamCityData>, FLotRegions> LotRegions;

	/** Hearing of the world's regions opening and shutting (DreamCity::Regions::OnChanged). */
	FDelegateHandle RegionsHearing;

	/** The world's regions opened or shut: every door asked of again, the openings stopped up made again, told. */
	void RegionsChanged();

	/** The ways out of the lots of a region shut, facing a region open, that nothing of the city closes (BlockedOpenings), and
	 *  their boxes (MakeOpeningBoxes). */
	void StopUpOpenings();
	void MakeOpeningBoxes();

	TArray<FDreamCityBlockedOpening> BlockedOpenings;
	TWeakObjectPtr<AActor> OpeningsHolder;
	TArray<TWeakObjectPtr<UBoxComponent>> OpeningBoxes;

	/** The cities whose openings were looked at as the regions last changed: one drawn after, looked at as it is. */
	TSet<TObjectKey<UDreamCityData>> OpeningCities;

public:
	/** The world's openings stopped up now (DreamCity::Interaction::ForEachBlockedOpening). */
	const TArray<FDreamCityBlockedOpening>& GetBlockedOpenings() const
	{
		return BlockedOpenings;
	}

private:

	/** A door told changed (OnDoorAccessChanged) as its state goes from Was to Is: its lock set or let go, or it open where it
	 *  was shut or shut where it was open. */
	void TellDoorChanged(const UDreamCityData& City, const FDreamCityId& Piece, const FDreamCityPieceState& Was, const FDreamCityPieceState& Is);

	/** Whether anyone -- a player's pawn, someone of a crowd near the players -- stands where a door of City would be drawn at
	 *  Where, but By. */
	bool IsDoorBlocked(const UDreamCityData& City, int32 Item, const FTransform& Where, const AActor* By) const;

	/** The doors swinging or sliding: of what piece, from how open to how open, how far between, who moves it, and until when it
	 *  waits for someone in its way; and those open, when each shuts of itself. */
	struct FMovingDoor
	{
		TWeakObjectPtr<const UDreamCityData> City;
		int32 Item = INDEX_NONE;
		FDreamCityId Piece;
		float From = 0.0f;
		float To = 0.0f;
		double Done = 0.0;
		FDreamCitySpotUser By;
		TWeakObjectPtr<AActor> ByActor;
		double WaitUntil = 0.0;
	};
	TArray<FMovingDoor> MovingDoors;
	TMap<TPair<TObjectKey<UDreamCityData>, FDreamCityId>, double> ShutsAt;
	double SaidDoorsFull = -1.0e9;

	/** Sets a door of City moving from where it stands to To, drawn apart from its cell as it moves; put there at once where too
	 *  many move. */
	void MoveDoor(const UDreamCityData& City, int32 Item, float To, const FDreamCitySpotUser& By, AActor* ByActor);

	/** A door come to where it was moving: open, kept so and set to shut of itself; or shut, drawn by its cell again. */
	void DoorMoved(const UDreamCityData& City, int32 Item, float Open);

	/** Those moving moved on a step, those waiting tried again; those open long enough shut. */
	void TendDoors(float DeltaTime);

	/** A door of City drawn where it is moving through: its instance apart from its cell moved, how it stands said so. */
	void DrawDoorAt(const UDreamCityData& City, const FDreamCityId& Piece, const FTransform& Where, float Open);

	/** Tells a door's event among the agents'. */
	void TellDoor(const FGameplayTag& Tag, const FDreamCityDoorQuery& Query, const FDreamCitySpotUser& User, EDreamCityDoorSide Side, bool bForced,
		EDreamCityDoorAccess Access, EDreamCityDoorLayer SaidBy, AActor* By);


	/** What a found point is made from: a city's spot, or a component's. */
	void FillFound(const FDreamCitySpotRef& Ref, const UDreamCityData* City, UDreamCitySpotComponent* Component, FDreamCitySpot&& Spot, const FVector& From,
		FDreamCityFoundSpot& Out) const;

	/** The cell, of ComponentCell across, a component stands in. */
	FIntPoint ComponentCellOf(const FVector& Location) const;

	bool CanUse(const FDreamCitySpotUser& User, const FDreamCityFoundSpot& Spot) const;

	/** Takes a point for User: reserved until Until, or in use. */
	bool Take(const FDreamCitySpotRef& Ref, const FDreamCitySpotUser& User, double Until, bool bUse);

	FDreamCityOccupancy Occupancy;
	TMap<int32, FCitySource> Cities;
	int32 NextSource = 1;
	TSharedPtr<IDreamCityInteractionPolicy> Policy;

	/** The point components, by source; the cells they stand in, a few hundred at most in a world, each source with the cell
	 *  it was put in; and how far any of their points reaches from where it stands. */
	static constexpr double ComponentCell = 1600.0;
	TMap<int32, TWeakObjectPtr<UDreamCitySpotComponent>> Components;
	TMap<FIntPoint, TArray<int32>> ComponentCells;
	TMap<int32, FIntPoint> ComponentCellBySource;
	double ComponentReach = 0.0;
	int32 ComponentsRevision = 0;

	/** A cell a city draws now, as its drawer told it (FDreamCityDrawnCell): its groups, the box they stand in, and -- once
	 *  something is looked for in it -- where in them each of its pieces is, by identity: a group, and which of its instances. */
	struct FDrawnGroup
	{
		TWeakObjectPtr<UInstancedStaticMeshComponent> Component;
		const TArray<FDreamCityId>* Pieces = nullptr;
		bool bMoves = false;
	};
	struct FDrawnCell
	{
		TWeakObjectPtr<const UDreamCityData> City;
		TWeakObjectPtr<const UObject> Owner;
		/** Its drawer's key, kept as it was drawn: what it is told gone by, its drawer perhaps gone before it. */
		FObjectKey OwnerKey;
		FIntPoint Cell = FIntPoint::ZeroValue;
		TArray<FDrawnGroup> Groups;
		FBox Bounds = FBox(ForceInit);
		TMap<FDreamCityId, FIntPoint> Index;
		bool bIndexed = false;
		/** Its pieces that move, as MoversDrawn keeps them. */
		TArray<FDreamCityId> Movers;
	};
	using FDrawnKey = TPair<const UObject*, FIntPoint>;
	TMap<FDrawnKey, FDrawnCell> DrawnCells;

	/** Which drawn cell and group an instanced mesh is, of those drawn now. */
	TMap<const UInstancedStaticMeshComponent*, TPair<FDrawnKey, int32>> DrawnGroups;

	/** A cell drawn no more: its drawer told it gone, or is gone itself. */
	void ForgetCell(const FDrawnKey& Key);

	/** The cells of drawers gone without telling them gone -- destroyed with nothing said -- forgotten. */
	void ForgetGoneDrawers();

	/** Where in a drawn cell a piece is: its group and instance; false where it is not in it. */
	bool FindIn(FDrawnCell& Cell, const FDreamCityId& Piece, int32& OutGroup, int32& OutInstance);

	/** Which of a drawn cell's pieces is where, found once. */
	static void IndexCell(FDrawnCell& Cell);

	/** One drawn cell a frame indexed, the nearest a player sees from first, before anything is looked for in it: the first piece
	 *  changed in a frame -- a shop's window as its room is shown -- not looked for through every cell drawn, each indexed then. */
	void IndexAhead();

	/** Each city's pieces that differ from how they were baked. */
	struct FCityPieces
	{
		TWeakObjectPtr<const UDreamCityData> City;
		FDreamCityPieceStates States;
		/** Withheld from being drawn (SetPiecesWithheld): each with its instance as it was drawn before, once hidden. */
		TMap<FDreamCityId, FTransform> Withheld;
	};
	TMap<TObjectKey<UDreamCityData>, FCityPieces> Pieces;

	/** Whether a piece of a city is withheld from being drawn. */
	bool IsWithheld(const FCityPieces* Of, const FDreamCityId& Piece) const
	{
		return Of && !Of->Withheld.IsEmpty() && Of->Withheld.Contains(Piece);
	}

	/** Of Which's pieces a drawn cell draws -- those of Only, where given -- each hidden or drawn again where Which says it was
	 *  drawn, its share of its lot's collision with it; none a state of its own hides. Hidden, what it was drawn as learnt into
	 *  Which; told gone from the ground or come back as telling is held. */
	void DrawWithheld(FDrawnCell& Cell, TMap<FDreamCityId, FTransform>& Which, const TSet<FDreamCityId>* Only, bool bHide);

	/** A piece's state shown where it is drawn now: its original instance hidden or put back, what it was baked as and drawn
	 *  with learnt from it once. State null, put back. */
	void ApplyToOriginal(const UDreamCityData& City, const FDreamCityId& Piece, FDreamCityPieceState* State, const FDreamCityPieceState* Was);
	void ApplyToCell(FDrawnCell& Cell);

	/** Whether City has a piece of that identity drawn as an instance, drawn now or not; said once where it has not. */
	bool HasInstance(const UDreamCityData& City, const FDreamCityId& Piece) const;

	/** What draws the pieces moved or changed of every city: an instanced mesh per mesh, materials and number of custom
	 *  floats, on an actor of the interaction's own, each with its pieces in the order of its instances. */
	using FPieceKey = TPair<TObjectKey<UDreamCityData>, FDreamCityId>;
	struct FMovedGroup
	{
		TWeakObjectPtr<UInstancedStaticMeshComponent> Component;
		TArray<FPieceKey> Pieces;
	};
	TMap<FString, FMovedGroup> MovedGroups;

	/** Where each piece that moves of the cells drawn now is drawn, as its cell was drawn: its instanced mesh and which of its
	 *  instances. A few a cell, kept as each is drawn, so that what asks where one is -- the navigation, of what stands in its
	 *  way -- wants no cell indexed (FindDrawn) before its turn. */
	struct FMoverDrawn
	{
		TWeakObjectPtr<UInstancedStaticMeshComponent> Component;
		int32 Instance = INDEX_NONE;
		FDrawnKey Cell;
	};
	TMap<FPieceKey, FMoverDrawn> MoversDrawn;

	/** A drawn cell's pieces that move, MoversDrawn as it drew them, forgotten. */
	void ForgetMovers(const FDrawnCell& Cell, const FDrawnKey& Key);
	TMap<FPieceKey, FString> MovedAt;
	TWeakObjectPtr<AActor> MovedHolder;

	/** The pieces moved of every city told to the world's agents as what stands in the way (UDreamCityAgentsSubsystem::
	 *  SetBlockers): each as the box of its mesh where it lies, and the mesh. */
	void TellBlockers();

	/**
	 * Many pieces set at once -- blocks taken back or put back as baked: while held, where pieces stand changed and what stands
	 * in the way are gathered rather than told; as the last hold is let go, told once -- the boxes that overlap, or come within
	 * HeldAreaGap of each other, as one (OnAreaChanged) -- so that the navigation is made again round each place once and not
	 * once for each piece there.
	 */
	void HoldTelling();
	void LetGoTelling();
	void TellAreaChanged(const UDreamCityData& City, const FBox& Before, const FBox& After);
	static constexpr double HeldAreaGap = 200.0;
	int32 TellingHeld = 0;
	bool bBlockersOwed = false;
	/** Whether the places held are being told (IsTellingAreas). */
	bool bTellingAreas = false;
	TMap<TObjectKey<UDreamCityData>, TArray<FBox>> HeldAreas;

	/** Blocks being taken back or put back: each piece to set, as a snapshot had it or as baked, in order. */
	struct FBlockStep
	{
		FDreamCityId Piece;
		bool bSaved = false;
		FDreamCityPieceStateSaved Saved;
	};
	struct FBlockJob
	{
		TWeakObjectPtr<const UDreamCityData> City;
		TArray<FBlockStep> Steps;
		int32 Next = 0;
		uint64 StartedFrame = 0;
		/** A snapshot taken back, with its report; else blocks put back as baked. */
		bool bRestore = false;
		FDreamCityBlockRestoreReport Report;
		int32 Put = 0;
		TArray<TPair<FDreamCityId, FDreamCitySpotUser>> Lost;
	};
	FDreamCityBlockSpread BlockSpread;
	FDreamCityBlockSpreadStats BlockSpreadStats;
	TOptional<FBlockJob> BlockJob;

	/** Begins setting Job: all of it now with the spread off -- what it did into OutReport or OutPut -- else its first share. */
	void StartBlockJob(FBlockJob&& Job, FDreamCityBlockRestoreReport* OutReport = nullptr, int32* OutPut = nullptr);
	FDreamCityBlockRestoreReport* BlockReportOut = nullptr;
	int32* BlockPutOut = nullptr;
	/** Sets the steps of the job begun up to a frame's share, or all; told and ended as its last is set. */
	void TendBlocks(bool bAll);

	/** An item's own lights (its Links that are lights) put off at the city's night, or on again; whether it has any. */
	bool SetLightsOff(const UDreamCityData& City, int32 Item, bool bOff);

	/** A piece's points put off, or on again, as the city's own reasons its state gives (PieceOff, below a game's) change from
	 *  Was to Is: what a piece put back, or taken back from a save, has its points as its state says by. */
	void TellOff(const UDreamCityData& City, const FDreamCityId& Piece, uint32 Was, uint32 Is);

	/** Those changed long enough ago, seen by nobody since and far from everyone, put back as their Restore says; and each's
	 *  last seen kept. */
	void TendRestore();
	double RestoreClock = 0.0;
	double SaidFull = -1.0e9;

	/** The box a piece stands in as State has it, or as it was baked where State is null; empty where it stands nowhere. */
	FBox BoxOf(const UDreamCityData& City, const FDreamCityId& Piece, const FDreamCityPieceState* State);

	/** The mesh a piece is drawn with as State has it, or as it was baked where State is null, and where it is drawn, its
	 *  mesh's own frame; false where it has none or stands nowhere. Of a piece that moves, bMover, where its cell drew it
	 *  alone (MoversDrawn), no cell indexed to find it. */
	bool MeshPlaceOf(const UDreamCityData& City, const FDreamCityId& Piece, const FDreamCityPieceState* State, const UStaticMesh*& OutMesh, FTransform& OutWhere,
		bool bMover = false);

	/** A new round begun among the agents: everything put back. */
	FDelegateHandle Hearing;

	/** Under DreamCity.Interact.Debug, the pieces moved or changed and those with a body near the view, as boxes: moved a muted
	 *  blue, hidden grey, with a body amber, bent or drawn with another mesh a muted red. */
	void DrawPieces() const;

	/** Under DreamCity.Interact.Debug, the doors near the view: the way each swings or slides open, as far as it does, and
	 *  where it stands now; and whether it lets nobody in particular in from its street, and which of its rules says so. */
	void DrawDoors(UWorld& World, TConstArrayView<FDreamCityViewer> Viewers, double Far) const;

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	/** An item's points as its piece stands now: moved and upright, where it was moved to. */
	void MoveSpots(const UDreamCityData& City, int32 Item, TArray<FDreamCitySpot>& Spots) const;

	/** A piece drawn as its state says, moved or changed -- made, moved or taken away -- or drawn there no more. */
	void DrawMoved(const FPieceKey& Key, const FDreamCityPieceState& State);
	void UndrawMoved(const FPieceKey& Key);

	/** The pieces with a body of their own: its actor, what drew it and where it was taken up from, whether it is loose and
	 *  how long it has lain at rest, and when it was last wanted ready. */
	struct FPromoted
	{
		TWeakObjectPtr<class ADreamCityPieceActor> Actor;
		TWeakObjectPtr<const UDreamCityData> City;
		int32 Item = INDEX_NONE;
		TSoftObjectPtr<UStaticMesh> Mesh;
		TArray<TSoftObjectPtr<UMaterialInterface>> Materials;
		TArray<float> CustomData;
		FTransform From;
		bool bFromOriginal = false;
		double RestingFor = 0.0;
		double WantedAt = 0.0;
		bool bKicked = false;
		EDreamCityPieceReaction Reaction = EDreamCityPieceReaction::Unsaid;
		/** Carried now: by whom, in what and at which socket of it. Carried once -- thrown since -- told moved as it comes to
		 *  rest; carried, or let fall as what it stood on was taken, kept where it comes to rest until a new round. */
		bool bHeld = false;
		FDreamCitySpotUser Holder;
		TWeakObjectPtr<USceneComponent> Hand;
		FName Socket;
		bool bCarried = false;
		bool bKeep = false;
		/** A piece flung from the piece of this identity broken (Fling): drawn where it comes to rest as nobody's piece, and gone
		 *  as that one is put back. */
		FDreamCityId FragmentOf;
	};
	TMap<FPieceKey, FPromoted> Promoted;

	/** Of each piece broken, the pieces flung from it: with bodies of their own, or drawn where they came to rest (DrawMoved). */
	TMap<FPieceKey, TArray<FPieceKey>> Fragments;

	/** The geometry collections pieces break into that nothing here breaks, said once each (DCI1018). */
	TSet<FString> SaidNoBreaker;

	/** A body from the pool, or one more while there are fewer than may be, taken up as Made says -- its mesh, where it is --
	 *  and kept under Key; null where the pool is full (DCI1010) or no body can be made. */
	class ADreamCityPieceActor* TakeBody(const FPieceKey& Key, FPromoted&& Made, UStaticMesh& Mesh, double Mass);

	/** A piece broken as its react says (Kits.md, react: Break): what is left of it drawn where it stood, or it put away, its
	 *  points off, its lights out, its pieces flung, told; a door broken open. False for one broken already. */
	bool BreakPiece(const UDreamCityData& City, const FDreamCityId& Piece, int32 Item, const FDreamCityKitReact& Kit, const FVector& Velocity, AActor* By);

	/** The pieces a piece broken breaks into, each a body of its own made where it stood and sent the way it was hit, spread as
	 *  its identity says; how many. As many as bodies may be had (DCI1017). */
	int32 Fling(const UDreamCityData& City, const FDreamCityId& Piece, int32 Item, const FDreamCityKitReact& Kit, const FTransform& Stood, const FVector& Velocity,
		const class UInstancedStaticMeshComponent* Drawn, TConstArrayView<float> Paint);

	/** The pieces flung from a piece broken, gone: as it is put back. */
	void ClearFragments(const FPieceKey& Owner);

	/** A door broken open (Kits.md, react: Break on a door): swung open the way it was hit, or slid, and left so whatever its lock
	 *  says until it is put back -- told opened, forced; its leaf flung where it breaks into pieces. */
	bool ForceDoor(const UDreamCityData& City, const FDreamCityId& Piece, int32 Item, const FDreamCityKitReact& Kit, const FVector& Velocity, AActor* By);

	/** Told broken (DreamCity.Event.Piece.Broken), with how many of its pieces were flung. */
	void TellBroken(const UDreamCityData& City, const FDreamCityId& Piece, int32 Item, AActor* By, const FVector& Velocity, int32 Flung, const FVector& Location);

	UPROPERTY(Transient)
	TArray<TObjectPtr<class ADreamCityPieceActor>> Pool;
	double ReadyClock = 0.0;
	double SaidPoolFull = -1.0e9;

	/** Each city's items by their pieces, as asked. */
	TMap<TObjectKey<UDreamCityData>, TMap<FDreamCityId, int32>> ItemsOf;
	int32 ItemOf(const UDreamCityData& City, const FDreamCityId& Piece);
	const FDreamCityKitReact* ReactOf(const UDreamCityData& City, int32 Item) const;

	/** SetPieceState, the piece kept over rounds kept so as bCarryKept, else as State says. */
	void SetPieceStateAs(const UDreamCityData& City, const FDreamCityId& Piece, const FDreamCityPieceState& State, bool bCarryKept);

	/** Where a piece of City was baked, as known: its state's, its item's, its body's, its instance's. False where none is. */
	bool BakedPlaceOf(const UDreamCityData& City, const FDreamCityId& Piece, FTransform& Out);

	/** The pieces of City that stand other than baked or have a body of their own -- none flung from one broken -- of the blocks
	 *  given, by the block each was baked in; of every block and none, Blocks null. Sorted. */
	void ChangedOfBlocks(const UDreamCityData& City, const TSet<FDreamCityId>* Blocks, TArray<FDreamCityId>& Out);

	/** A piece of City put as Saved has it -- as baked, Saved null -- what its owner changed of it and a door's lock as they
	 *  are: its body put away, what was carried taken from whoever carried it (told, into Lost), what was flung from it gone.
	 *  Whether it was changed. */
	bool PutAsSaved(const UDreamCityData& City, const FDreamCityId& Piece, const FDreamCityPieceStateSaved* Saved, TArray<TPair<FDreamCityId, FDreamCitySpotUser>>& Lost);

	/** A piece given a body of its own where it stands, still and in the way; what drew it there hidden. Null where none can be
	 *  had, or it is drawn nowhere now. */
	class ADreamCityPieceActor* Promote(const UDreamCityData& City, const FDreamCityId& Piece);

	/** A piece's body put away: drawn where it came to rest, bMoved, or as it was before it was made ready. */
	void Demote(const FPieceKey& Key, bool bMoved);

	/** Sets a piece going as Reaction says. */
	bool SetGoing(const UDreamCityData& City, const FDreamCityId& Piece, EDreamCityPieceReaction Reaction, const FVector& Velocity, AActor* By, bool bKick);

	/** Those loose and at rest drawn where they lie; those made ready and no longer wanted put back. */
	void TendPromoted(float DeltaTime);
	void TendReady();

	/** Something hit a piece that moves -- drawn with the city's, or moved -- or a piece's body made ready. */
	UFUNCTION()
	void OnMovingHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit);
	void PieceHit(class ADreamCityPieceActor& Piece, UPrimitiveComponent* Other, const FVector& NormalImpulse, const FHitResult& Hit);

	/**
	 * A drawn group of pieces that move heard hit, as its bodies are made: registered for its hits with the world's physics
	 * now, and each time its bodies are made again. A cell streamed in has them made on another thread, and the engine then
	 * leaves it registered for nothing: every hit on its pieces unheard, nothing of it knocked over.
	 */
	void HearHits(UPrimitiveComponent& Component) const;

	/** An instance of a cell's group of pieces drawn moved, or hidden -- shrunk to nothing -- and the group heard hit still:
	 *  the engine, letting an instance's body go, lets go of every hit on the group. */
	void Redraw(UInstancedStaticMeshComponent& Component, int32 Instance, const FTransform& Where) const;
	UFUNCTION()
	void MovingBodiesChanged(UPrimitiveComponent* Component, EComponentPhysicsStateChange Change);

	/** Whether Actor is the body of a city's piece -- knocked over, kicked, flung as one broke, in a hand or thrown from one:
	 *  none of them knocks over another of its pieces, nor does one fall on the next and down the street they go. */
	bool IsCityPiece(const AActor* Actor) const;

	/** What came at a piece, cm/s: as it goes now. */
	static FVector VelocityOf(const AActor* Other, const UPrimitiveComponent* OtherComp);

	/**
	 * How fast what hit a piece at At came at it, cm/s, the hit's NormalImpulse on either of them: a body as it goes now, less
	 * what the hit gave it -- as it was before the hit, whatever the frame's length made of its bounce -- or as it goes now
	 * where that is more, or where it is no body.
	 */
	static FVector ApproachOf(const AActor* Other, const UPrimitiveComponent* OtherComp, const FVector& NormalImpulse, const FVector& At);

	/**
	 * A piece hit by Other: knocked as fast as it came (ApproachOf), by its mass where it is a body. Set going as fast as one
	 * of the city's movers -- a car of its traffic, a player -- says it goes; another thing no faster than it goes now or, where
	 * that is slower, than knocks the piece over: the impulse a hit says has in it what the solver adds to push the two apart,
	 * and would fling the piece far.
	 */
	void HitBy(const UDreamCityData& City, const FDreamCityId& Piece, AActor* Other, const UPrimitiveComponent* OtherComp, const FVector& NormalImpulse, const FVector& At);

	/** Knock, felt coming at Came and set going at Going. */
	bool KnockGoing(const UDreamCityData& City, const FDreamCityId& Piece, const FVector& Came, const FVector& Going, AActor* By, double Mass);

	/** A piece's mass, kg: its react's, else its body's, else its mesh's as drawn; 0 where none says. */
	double MassOfPiece(const UDreamCityData& City, const FDreamCityId& Piece, int32 Item);

	void TellPiece(const FGameplayTag& Tag, const UDreamCityData& City, const FDreamCityId& Piece, int32 Item, AActor* By, const FVector& Velocity,
		EDreamCityPieceReaction Reaction, const FVector& Location);

	/** A piece with a body of its own put down at Where: drawn there, moved, kept until a new round, its body put away; told. */
	void PutDown(const FPieceKey& Key, const FTransform& Where, AActor* By);

	/** Those carried whose holder is gone put down where they are. Each frame. */
	void TendCarried();

	/** Where a body would lie put down where it is: upright, turned as it faces, its foot on what is below it -- Ignore, and
	 *  the body, not hit. */
	FTransform DownWhere(const class ADreamCityPieceActor& Actor, const AActor* Ignore) const;

	/** What stands on an item -- its foot on the item's top, over it -- that reacts, let go to fall as the item is taken away. */
	void LetFallWhatStandsOn(const UDreamCityData& City, int32 Item);

	/** Tells a piece carried, put away or placed among the agents' events (Taken, Moved). */
	void TellCarried(const FGameplayTag& Tag, const UDreamCityData& City, const FDreamCityId& Piece, int32 Item, AActor* By, const FDreamCitySpotUser& Holder,
		bool bStowed, const FVector& Location);
};
