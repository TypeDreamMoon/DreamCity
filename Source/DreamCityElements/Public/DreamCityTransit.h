// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityDiagnostic.h"
#include "DreamCityId.h"
#include "DreamCityTransit.generated.h"

struct FDreamCityDefinition;
struct FDreamCityNetwork;
struct FDreamCityOverhead;

// The city's rail lines and their stations, from what its definition draws: a network of its own that meets no road, laid
// on decks raised over the streets. Baked with the city; what runs on it is the game's.

/** A rail line as laid. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityRail
{
	GENERATED_BODY()

	/** H(Rail, city, its source): the spline it was read from, or the statement drawing it in the text. */
	UPROPERTY()
	FDreamCityId Id;

	UPROPERTY()
	FName Name;

	UPROPERTY()
	FName Class;

	/** Its middle from its start, at the top of its deck; a loop's does not come back to its first point. */
	UPROPERTY()
	TArray<FVector> Points;

	UPROPERTY()
	bool bLoop = false;

	UPROPERTY()
	int32 Layer = 1;

	/** One or two; and between two tracks' middles, and a track's two rails, cm. */
	UPROPERTY()
	int32 Tracks = 2;

	UPROPERTY()
	float Spacing = 400.0f;

	UPROPERTY()
	float Gauge = 143.5f;

	/** The deck's width, edge to edge, and how far apart its piers stand at most, cm; 0 for none. */
	UPROPERTY()
	float Width = 900.0f;

	UPROPERTY()
	float PierSpacing = 3000.0f;

	/** A station's platforms, one along each side of the deck: how long and how wide, cm. */
	UPROPERTY()
	float Platform = 9000.0f;

	UPROPERTY()
	float PlatformWidth = 350.0f;

	/** How fast its trains go at most, cm/s. */
	UPROPERTY()
	float Speed = 1944.4f;

	/** Raised, it passes through the buildings of the blocks it crosses (FDreamCityRailClass::bThrough). */
	UPROPERTY()
	bool bThrough = false;

	/** Raised, how far beside its deck and platforms the ground under it is kept open, cm: RailMargin, or as far as a
	 *  station's stair and the escalator beside it come down through (Transit::MarginOf); 0, as baked before, RailMargin. */
	UPROPERTY()
	float Margin = 0.0f;
};

/** How a station's way out goes between the street and its platform. */
UENUM()
enum class EDreamCityStationExitKind : uint8
{
	Stair,
	Escalator,
	Lift,
};

/** A way out of a station: a stair, an escalator or a lift of its (DreamCity::StationStairs), from its platform to the street. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityStationExit
{
	GENERATED_BODY()

	UPROPERTY()
	EDreamCityStationExitKind Kind = EDreamCityStationExitKind::Stair;

	/** The side of the line whose platform it comes from, +1 the right of the line's way. */
	UPROPERTY()
	int32 Side = 0;

	/** Where it lands on the street -- a lift's door at the street -- and where it leaves the platform, cm. */
	UPROPERTY()
	FVector Ground = FVector::ZeroVector;

	UPROPERTY()
	FVector Top = FVector::ZeroVector;

	/** The way someone coming out of it onto the street faces, level. */
	UPROPERTY()
	FVector Facing = FVector::ForwardVector;

	/** How wide its way is, cm; a lift's, its shaft's. */
	UPROPERTY()
	float Width = 0.0f;
};

/** One of a station's fare gates: a grammar's point("gate") on one of its halls' lots. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityStationGate
{
	GENERATED_BODY()

	/** Where its way through stands, on the floor, and the way through it, level -- out of the hall, as the point faces. */
	UPROPERTY()
	FVector Location = FVector::ZeroVector;

	UPROPERTY()
	FVector Facing = FVector::ForwardVector;

	/** How wide its way through is, cm: the point's Size, or DreamCity::GateWidth where it gives none. */
	UPROPERTY()
	float Width = 0.0f;

	/** The point's identity (FDreamCityPoint::Id), and its hall's lot. */
	UPROPERTY()
	FDreamCityId Point;

	UPROPERTY()
	FDreamCityId Lot;
};

/** A station: where its middle is along its line. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityStation
{
	GENERATED_BODY()

	/** H(Station, city, its name). */
	UPROPERTY()
	FDreamCityId Id;

	UPROPERTY()
	FName Name;

	/** Index into the lines. */
	UPROPERTY()
	int32 Line = INDEX_NONE;

	/** How far along its line's middle from its start, cm. */
	UPROPERTY()
	float Along = 0.0f;

	/** What it is called: the .dct's title for it, else as the names table of the city says (DreamCity::StreetNames::NameStops),
	 *  else its name. */
	UPROPERTY()
	FString Title;

	/** The lots of its halls (DreamCity::StationHalls), in their order along the line; none for a station with no hall. */
	UPROPERTY()
	TArray<FDreamCityId> HallLots;

	/** Its ways out to the street, as the layout laid them. */
	UPROPERTY()
	TArray<FDreamCityStationExit> Exits;

	/** Its fare gates, as its halls' buildings mark them: filled when baked. */
	UPROPERTY()
	TArray<FDreamCityStationGate> Gates;
};

/** Where a road on the ground crosses a rail line on the ground: a level crossing. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityLevelCrossing
{
	GENERATED_BODY()

	/** The line, an index into the lines; how far along its middle the road's middle crosses it, and where along it the road's
	 *  street lines do, cm. */
	UPROPERTY()
	int32 Line = INDEX_NONE;

	UPROPERTY()
	float Along = 0.0f;

	UPROPERTY()
	float From = 0.0f;

	UPROPERTY()
	float To = 0.0f;

	/** The road's sub-edge, and where its middle meets the line's. */
	UPROPERTY()
	FDreamCityId Road;

	UPROPERTY()
	FVector Point = FVector::ZeroVector;
};

/** The rail lines and their stations, the stations in the order the definition gives them. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityTransit
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FDreamCityRail> Lines;

	UPROPERTY()
	TArray<FDreamCityStation> Stations;

	/** Trains keep to the right, running the way a line is drawn on the track to the right of its middle. */
	UPROPERTY()
	bool bKeepRight = true;

	/** Where the lines on the ground cross the roads on the ground, by line, then along it (DreamCity::Transit::LevelCrossings). */
	UPROPERTY()
	TArray<FDreamCityLevelCrossing> Crossings;

	int32 FindStation(const FDreamCityId& Id) const;
};

struct FDreamCityTransitResult
{
	FDreamCityTransit Transit;

	/** DCT5701 to DCT5704. */
	TArray<FDreamCityDiagnostic> Diagnostics;
};

namespace DreamCity
{
	/** How far above a deck's top a train's wheels run: the bed, the sleepers and the rails, cm. */
	inline constexpr double RailTop = 40.0;

	/** How far either side of a deck the ground under it is kept open for its piers, cm. */
	inline constexpr double RailMargin = 300.0;

	/** A line on the ground runs between walls this high and this thick, outside its platforms' reach, broken where a road
	 *  crosses it; and the lots keep this far off them, cm. */
	inline constexpr double CorridorWallHeight = 120.0;
	inline constexpr double CorridorWallThickness = 20.0;
	inline constexpr double CorridorMargin = 100.0;

	/** The rail lines and stations a definition draws: each line from its class, each station where it says, its platforms
	 *  on its line and kept apart from the others'. A pure function of its inputs. */
	DREAMCITYELEMENTS_API FDreamCityTransitResult BuildTransit(const FDreamCityDefinition& Definition, const FDreamCityId& City);

	namespace Transit
	{
		/** How long a line's middle is, a loop's way back to its start included, cm. */
		DREAMCITYELEMENTS_API double LengthOf(const FDreamCityRail& Line);

		/** The point Along a line's middle -- held to its ends, round and round a loop -- and the way it runs there. */
		DREAMCITYELEMENTS_API FVector PointAt(const FDreamCityRail& Line, double Along, FVector* OutDirection = nullptr);

		/** How far along a line's middle the point of it nearest Point is, on the ground. */
		DREAMCITYELEMENTS_API double AlongNearest(const FDreamCityRail& Line, const FVector2D& Point);

		/** A point Across to the right of a line's middle, Along it: off its mitred sides, so that a point to one side goes round
		 *  a bend, not jumping across it. */
		DREAMCITYELEMENTS_API FVector OffsetAt(const FDreamCityRail& Line, double Along, double Across, FVector* OutDirection = nullptr);

		/** How far to the right of its line's middle a track's middle is: track 0 to the right, 1 to the left; a single track
		 *  down the middle. */
		DREAMCITYELEMENTS_API double TrackOffset(const FDreamCityRail& Line, int32 Track);

		/** The track trains running the way a line is drawn take: the right one where they keep right. */
		DREAMCITYELEMENTS_API int32 ForwardTrack(const FDreamCityTransit& Transit, const FDreamCityRail& Line);

		/**
		 * Where the lines cross the roads on the ground at the ground: every meeting of the middle of a line on the ground --
		 * or of an underground line where it has come up onto the ground, no more than LeastCutDepth below GroundAt -- with the
		 * middle of a road's sub-edge, the road's street lines along the line as far from it as the angle between the two makes
		 * them, no further than a quarter of a right angle would. By line, then along it.
		 */
		DREAMCITYELEMENTS_API TArray<FDreamCityLevelCrossing> LevelCrossings(const FDreamCityTransit& Transit, const FDreamCityNetwork& Network,
			TFunctionRef<double(const FVector2D&)> GroundAt);

		/** How far a line on the ground keeps out from its middle to the outside of its walls: its deck's half width, its
		 *  platforms' and a wall's. */
		DREAMCITYELEMENTS_API double CorridorHalfWidth(const FDreamCityRail& Line);

		/** How far beside a raised line's deck and platforms the ground is kept open, cm (FDreamCityRail::Margin). */
		DREAMCITYELEMENTS_API double MarginOf(const FDreamCityRail& Line);

		/** How far short of a level crossing a train closes it at the least, and how far past it its tail is before it opens, cm. */
		inline constexpr double CrossingLeastWarning = 3000.0;
		inline constexpr double CrossingClearance = 300.0;

		/**
		 * Whether a level crossing is closed for a train whose front is Along its line, running Direction (1 the way the line
		 * is drawn, -1 the other), TrainLength long, at Speed, cm/s: from WarnTime short of the crossing at that speed --
		 * CrossingLeastWarning at the least -- until its tail is CrossingClearance past it; round a loop, coming round to it.
		 */
		DREAMCITYELEMENTS_API bool CrossingClosed(const FDreamCityRail& Line, const FDreamCityLevelCrossing& Crossing, double Along, int32 Direction,
			double TrainLength, double Speed, double WarnTime);

		/** How high a platform's top stands over its line, and how far its edge keeps from the middle of the track beside it, cm. */
		inline constexpr double PlatformHeight = 110.0;
		inline constexpr double PlatformEdge = 160.0;

		/** How far out from its line's middle a station's platforms reach on either side: from their edges by the tracks to
		 *  their outer edges, cm. */
		DREAMCITYELEMENTS_API void PlatformReach(const FDreamCityRail& Line, double& OutInner, double& OutOuter);

		/** H(Station, city, its name): a station's identity. */
		DREAMCITYELEMENTS_API FDreamCityId StationId(const FDreamCityId& City, FName Name);

		/** Puts a station at Along its line, its platforms held on an open line's ends. True when that is where it was asked. */
		DREAMCITYELEMENTS_API bool PlaceStation(const FDreamCityTransit& Transit, FDreamCityStation& Station, double Along);

		/**
		 * The platforms of the stations not roofed over -- on the ground, or in a cutting: each as the index of its line and
		 * its middle's points along it, a platform long, at most SunkenRowStep apart. No street a fill lays crosses them.
		 */
		DREAMCITYELEMENTS_API TArray<TPair<int32, TArray<FVector>>> OpenPlatforms(const FDreamCityTransit& Transit, TFunctionRef<double(const FVector2D&)> GroundAt);

		/** A road crossing a station's platforms on the ground, at each of the level crossings that does (DCT5705). */
		DREAMCITYELEMENTS_API TArray<FDreamCityDiagnostic> CrossingsAtStations(const FDreamCityTransit& Transit);

		/** Which of a line's stretches open to the sky: in a cutting, on the ground, or either. */
		enum class EOpen : uint8
		{
			Cutting = 1,
			Ground = 2,
			Any = Cutting | Ground,
		};
		ENUM_CLASS_FLAGS(EOpen)

		/**
		 * The stretches of a line open to the sky, each as its middle's points: all of a line on the ground; of an underground
		 * line, where it is less than a tunnel's headroom and roof below the ground (GroundAt) -- out of a portal into a cutting,
		 * below the ground by more than LeastCutDepth at either end of a stretch, then on the ground; none of a raised line. Those
		 * Which asks for, measured at its points and at most SunkenRowStep apart between.
		 */
		DREAMCITYELEMENTS_API TArray<TArray<FVector>> OpenStretches(const FDreamCityRail& Line, TFunctionRef<double(const FVector2D&)> GroundAt, EOpen Which = EOpen::Any);

		/** What the lots keep from: the decks of the raised lines, and the open stretches of the others out to their walls. */
		DREAMCITYELEMENTS_API TArray<FDreamCityOverhead> OverheadOf(const FDreamCityTransit& Transit, TFunctionRef<double(const FVector2D&)> GroundAt);
	}
}
