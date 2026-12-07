// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityData.h"
#include "DreamCityId.h"
#include "DreamCityKit.h"

struct FDreamCityRail;

/**
 * What a city's far view draws as it is rather than as boxes (Far.md, Landmarks and raised lines): what is seen from all over
 * it and is more than a box. Its landmarks -- its buildings standing LandmarkHeight or more, the lots its anchors name as
 * landmarks and its stations' halls -- by their own pieces and faces (a grammar's poly); and its raised lines -- their
 * decks, the piers under them, their beds, rails and platforms -- by their own surfaces. Each split by cell as the cells are
 * (UDreamCityData::SplitIntoCells), hidden where its cell is drawn near; the far ground leaves the raised lines out, and the
 * landmarks have no boxes.
 */
namespace DreamCity::Far
{
	/** How high a building's box stands to its top, cm, for its lot to be drawn far off by its own pieces. */
	inline constexpr double LandmarkHeight = 4000.0;

	/** How far past its deck's or its platforms' outer edges a raised line holds what is of it, cm. */
	inline constexpr double RaisedSlack = 100.0;

	/** The raised lines of a city, found by where they run: whether a triangle of a surface is of one. Asked on any thread. */
	class DREAMCITYELEMENTS_API FRaisedLines
	{
	public:
		explicit FRaisedLines(TConstArrayView<FDreamCityRail> Lines);

		bool IsEmpty() const
		{
			return Segments.IsEmpty();
		}

		/**
		 * Whether a triangle of a surface of Kind, its middle at Middle, is of a raised line: of a viaduct, a bed or a rail
		 * within its reach -- its deck, the piers under it, its tracks -- or a pavement there no lower than its deck's
		 * underside -- its platforms.
		 */
		bool Holds(EDreamCitySurfaceKind Kind, const FVector& Middle) const;

	private:
		struct FSegment
		{
			FVector A;
			FVector B;
			double Reach = 0.0;
		};
		TArray<FSegment> Segments;
		TMap<FIntPoint, TArray<int32>> In;
	};

	/** A group's pieces in one cell. */
	struct FResidentPieces
	{
		/** The group of the city's (UDreamCityData::Instances) they are of; their cell; theirs of the group, in order. */
		int32 Group = INDEX_NONE;
		FIntPoint Cell = FIntPoint::ZeroValue;
		TArray<int32> Indices;
	};

	/** A raised line's surfaces in one cell. */
	struct FResidentSurfaces
	{
		FIntPoint Cell = FIntPoint::ZeroValue;
		TArray<FDreamCitySurfaceMesh> Surfaces;
	};

	struct FResident
	{
		/** Its landmarks' lots, sorted: none of them has a box. */
		TArray<FDreamCityId> Lots;
		TArray<FResidentPieces> Pieces;
		TArray<FResidentSurfaces> Raised;

		bool IsEmpty() const
		{
			return Pieces.IsEmpty() && Raised.IsEmpty();
		}
	};

	/** A city's landmarks' lots, sorted: those of its boxes Height or more to their tops, those its anchors of kind Landmark
	 *  are bound to and its stations' halls. */
	DREAMCITYELEMENTS_API TArray<FDreamCityId> LandmarkLotsOf(const UDreamCityData& City, double Height = LandmarkHeight);

	/** What of a city its far view draws as it is, by cells CellSize across: its landmarks' pieces -- those shown in Round
	 *  (FDreamCityInstanceGroup::Rounds) -- and own faces, and its raised lines' surfaces. Done on any thread. */
	DREAMCITYELEMENTS_API FResident ResidentOf(const UDreamCityData& City, double CellSize, double Height = LandmarkHeight, EDreamCityRound Round = EDreamCityRound::R1);
}
