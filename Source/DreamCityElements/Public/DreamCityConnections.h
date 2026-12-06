// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityDiagnostic.h"
#include "DreamCityId.h"
#include "DreamCityConnections.generated.h"

struct FDreamCityLayout;
struct FDreamCityNetwork;
struct FDreamCityRoadClass;
struct FDreamCityFieldStamp;
class UDreamCityData;

// How a building's ways out meet the streets: a garage's door, marked point("drive") by its grammar, by a driveway across
// the sidewalk to the nearest carriageway it can reach; a door, point("door"), by a path to the nearest street line. The
// grammar says where the way out is and which way it faces -- the city never guesses it from a mesh -- and the connection
// is made once the buildings have grown and before the streets are dressed, so what stands on the sidewalk makes way.

UENUM()
enum class EDreamCityConnectionKind : uint8
{
	/** Cars: from a garage's door across the sidewalk, the kerb dropped, onto the carriageway. */
	Vehicle,
	/** People: from a door to the street line, onto the sidewalk. */
	Foot,
};

/** What a door opens into, for counting the doors along a street (DreamCity::Doors): a shop -- its point tagged `shop`, else
 *  its lot's Use is Shop -- a home -- tagged `home`, else its lot's Use is Home -- or anything else. A garage's is Other. */
UENUM()
enum class EDreamCityDoorKind : uint8
{
	Other,
	Shop,
	Home,
};

/** One way out of a building and where it meets the street. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityConnection
{
	GENERATED_BODY()

	/** H(Node, the point, "connection"): what follows it from one bake to the next. */
	UPROPERTY()
	FDreamCityId Id;

	/** The point its grammar marked, and the lot it stands on. */
	UPROPERTY()
	FDreamCityId Source;

	UPROPERTY()
	FDreamCityId Lot;

	UPROPERTY()
	EDreamCityConnectionKind Kind = EDreamCityConnectionKind::Vehicle;

	/** A door's: what it opens into. */
	UPROPERTY()
	EDreamCityDoorKind Door = EDreamCityDoorKind::Other;

	/** Whether it meets a street; Reason says why not. */
	UPROPERTY()
	bool bConnected = false;

	UPROPERTY()
	FString Reason;

	/** The road it meets (its sub-edge), the side -- the road's right as it runs from its start node, or its left -- and how
	 *  far along its centreline from that start, cm. */
	UPROPERTY()
	FDreamCityId Road;

	UPROPERTY()
	bool bRight = false;

	UPROPERTY()
	double Along = 0;

	/** Where it starts, at the building; where it crosses the street line; and where it ends: the carriageway's edge for a
	 *  vehicle, the street line for people. World space. */
	UPROPERTY()
	FVector From = FVector::ZeroVector;

	UPROPERTY()
	FVector StreetLine = FVector::ZeroVector;

	UPROPERTY()
	FVector To = FVector::ZeroVector;

	/** How wide the way is, cm. */
	UPROPERTY()
	double Width = 0;

	/** The way its way out faces, level: out of the building, whether or not it meets a street. */
	UPROPERTY()
	FVector Facing = FVector::ForwardVector;
};

/** A way out a grammar marked, as connecting takes it. */
struct FDreamCityConnectionAnchor
{
	FDreamCityId Source;
	FDreamCityId Lot;
	EDreamCityConnectionKind Kind = EDreamCityConnectionKind::Vehicle;
	EDreamCityDoorKind Door = EDreamCityDoorKind::Other;
	FVector Location = FVector::ZeroVector;

	/** The way it faces, level. */
	FVector Facing = FVector::ForwardVector;
};

namespace DreamCity::Connections
{
	/** How far a driveway reaches for a carriageway, and a path for a street line, cm. */
	constexpr double VehicleReach = 3000.0;
	constexpr double FootReach = 2000.0;

	/** How wide a driveway and a path are, cm. */
	constexpr double VehicleWidth = 300.0;
	constexpr double FootWidth = 150.0;

	/** How far from where the way out faces it may turn to meet its street, degrees. */
	constexpr double MostTurn = 60.0;

	/** How far a driveway keeps from either end of its road's own stretch -- the crossings and the junction -- cm. */
	constexpr double KeepFromEnds = 300.0;

	/** Shorter than this, a way out stands on its street already and lays nothing, cm. */
	constexpr double LeastLength = 20.0;

	/** The field a way out stamps open where it crosses: what a street profile's rail or hedge reads to make way. */
	inline const FName OpeningField = TEXT("Opening");

	/**
	 * Each way out connected to the street it meets: of the roads on the ground -- for a vehicle, not a way on foot nor a
	 * freeway -- the nearest edge, the carriageway's for a vehicle and the street line for people, within reach, no more than
	 * MostTurn from the way it faces, reached in a straight line that crosses no other lot, no other road and no junction's
	 * face -- not a ring's island kerb past the face of the junction beside it -- and for a
	 * vehicle not by either end of the road; nearest first, then the road of the higher priority. For people the street line
	 * round a junction's corner is one too (FDreamCityJunction::StreetLines), behind the sidewalk the corner carries from one
	 * road to the next: a door by a corner meets it, as the nearer of its two roads' -- Road that road, bRight its side, Along
	 * its end there. One that meets none is kept, unconnected, with why; a vehicle's is said (DCT5801). Ordered as the anchors
	 * are.
	 */
	DREAMCITYELEMENTS_API TArray<FDreamCityConnection> Connect(const FDreamCityLayout& Layout, TConstArrayView<FDreamCityRoadClass> Classes,
		TConstArrayView<FDreamCityConnectionAnchor> Anchors, TArray<FDreamCityDiagnostic>& OutDiagnostics);

	/** The plan of a connection's way from A to B, Width across, counter-clockwise; Past more at each end. */
	DREAMCITYELEMENTS_API TArray<FVector2D> Strip(const FVector& A, const FVector& B, double Width, double Past = 0.0);

	/** What the connections open: an Opening stamp over each -- a driveway's from the street line to past the kerb, a path's
	 *  up to just past the street line -- a little wider than the way, for the pieces either side to end clear of it. */
	DREAMCITYELEMENTS_API TArray<FDreamCityFieldStamp> OpeningStamps(TConstArrayView<FDreamCityConnection> Connections);

	/** What the crossings between junctions open: an Opening stamp over each sidewalk a crossing comes to, from the kerb out past
	 *  the street line and half a metre wider each way than the crossing, so that a rail or a hedge by the kerb ends clear of it.
	 *  The crossings at a road's ends need none: a street's profile runs between them. */
	DREAMCITYELEMENTS_API TArray<FDreamCityFieldStamp> CrossingStamps(const FDreamCityLayout& Layout);

	/** Where nothing a street profile stands may be: each driveway across the sidewalk, street line to kerb. */
	DREAMCITYELEMENTS_API TArray<TArray<FVector2D>> Driveways(TConstArrayView<FDreamCityConnection> Connections);

	/** Where a way on foot out of a building comes to the kerb: from where it crosses the street line, across the sidewalk to
	 *  the nearest edge of its road's carriageway, or of the kerb round a corner of the junction at either end of it -- a door
	 *  by a corner comes to the corner's; its end, at the street line, where its road has none. */
	DREAMCITYELEMENTS_API FVector Kerb(const FDreamCityLayout& Layout, const FDreamCityConnection& Connection);
}

namespace DreamCity
{
	/**
	 * A lot's doors, as indices into Connections, in the order its doors are numbered by (City.md, Addresses) and its shops'
	 * doors are listed in: its doors for people alone -- a garage's way out is no door -- those that meet a street first, by
	 * the identity of the parent edge of the road each meets, the smallest first, and along that edge the way it is drawn;
	 * then those that meet none, the westmost first, then the southmost. They are ordered by where they are, not by their
	 * points' identities: a grammar whose rules are put in another order marks its points afresh, where they stood. Network
	 * is the one the connections were made on.
	 */
	DREAMCITYELEMENTS_API TArray<int32> DoorsOf(const FDreamCityNetwork& Network, TConstArrayView<FDreamCityConnection> Connections, const FDreamCityId& Lot);

	/** A baked city's lot's doors, in that order. */
	DREAMCITYELEMENTS_API TArray<int32> DoorsOf(const UDreamCityData& City, const FDreamCityId& Lot);

	/** Every lot's doors, each lot's in that order: what DoorsOf gives each, at once. */
	DREAMCITYELEMENTS_API TMap<FDreamCityId, TArray<int32>> DoorsByLot(const FDreamCityNetwork& Network, TConstArrayView<FDreamCityConnection> Connections);

	/** Of a lot's doors in that order, its main door: the first that opens into a shop, else the first into a home, else the
	 *  first; INDEX_NONE for a lot with none. An index into Connections. */
	DREAMCITYELEMENTS_API int32 MainDoor(TConstArrayView<FDreamCityConnection> Connections, TConstArrayView<int32> Doors);
}
