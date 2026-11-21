// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityLot.h"

struct FPCGContext;
class UPCGPolygon2DData;

// Lots as the engine's PCG polygons, and back, so PCG's own polygon nodes can work on lots and hand them on.
//
// A lot becomes one Polygon2D data: its footprint is the polygon, vertex for vertex and in the same order, placed
// at the lot's base height. The lot's fields are attributes on the data domain, each footprint edge's fields are
// attributes on the vertex the edge starts at, and the lot's values are data attributes named DC/Lot/<name>.
// Identities are int64 attributes holding the identity's bits; an attribute's kind is fixed by its name, except
// an edge's neighbour, which is a road for a Front edge and a lot for any other; zero is no identity.
//
// Reading back gives the same lot, field for field, so a lot can leave for PCG and return without losing its
// identity, its edges' categories or its shared walls.

namespace DreamCity::LotAttributes
{
	// The data domain.
	inline const FName LotId = TEXT("DC/LotId");
	inline const FName FaceId = TEXT("DC/FaceId");
	inline const FName DistrictId = TEXT("DC/DistrictId");
	inline const FName FrontageEdgeId = TEXT("DC/FrontageEdgeId");
	inline const FName Ordinal = TEXT("DC/Ordinal");
	inline const FName Inner = TEXT("DC/Inner");
	inline const FName PositionAnchored = TEXT("DC/PositionAnchored");
	inline const FName Seed = TEXT("DC/Seed");
	inline const FName BuildingId = TEXT("DC/BuildingId");
	inline const FName Grammar = TEXT("DC/Grammar");
	/** Its address, an index into its city's (FDreamCityLot::Address): none where the polygon carries none. */
	inline const FName Address = TEXT("DC/Address");
	inline const TCHAR* const ValuePrefix = TEXT("DC/Lot/");

	// The vertex domain: the edge starting at the vertex.
	inline const FName EdgeCategory = TEXT("DC/EdgeCategory");
	inline const FName NeighborId = TEXT("DC/NeighborId");
	inline const FName PartyId = TEXT("DC/PartyId");
	inline const FName PartySeed = TEXT("DC/PartySeed");
	inline const FName OwnsParty = TEXT("DC/OwnsParty");
	inline const FName PartyBottom = TEXT("DC/PartyBottom");
	inline const FName PartyTop = TEXT("DC/PartyTop");
	inline const FName EdgeTags = TEXT("DC/EdgeTags");
}

namespace DreamCity
{
	/** The lot as a new Polygon2D data. Context may be null on the game thread. */
	DREAMCITYELEMENTS_API UPCGPolygon2DData* LotToPolygon(const FDreamCityLot& Lot, FPCGContext* Context = nullptr);

	/** The lot a Polygon2D data holds. False, with the reason, when it holds no lot: no lot identity, holes, or
	 *  too few vertices. Attributes a lot does not know are ignored. */
	DREAMCITYELEMENTS_API bool PolygonToLot(const UPCGPolygon2DData& Data, FDreamCityLot& OutLot, FString* OutError = nullptr);
}
