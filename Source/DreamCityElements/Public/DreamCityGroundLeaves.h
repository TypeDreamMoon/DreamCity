// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

struct FDreamCityLot;
struct FDreamCitySurfaceMesh;
enum class EDreamCitySurfaceKind : uint8;

// Where fallen leaves lie on a city's ground and how high it is there, as its leaves' particles read it near the camera, the
// materials drawing them farther off (Environment.md, Fallen leaves near): a map a cell of the bake's 128 m grid, a metre a
// pixel, made from the streets' surfaces as the bake lays them -- the topmost where one lies over another, no roof, no wall --
// and kept with the city apart from the rest of it, read a cell at a time when asked for (UDreamCityData::GroundLeaves).

/** One cell's map: its pixels row by row from the cell's smallest corner, X fastest. */
struct DREAMCITYELEMENTS_API FDreamCityGroundLeavesMap
{
	FIntPoint Cell = FIntPoint::ZeroValue;

	/** The height of the lowest pixel leaves gather at, cm, and how far apart two heights are: a pixel's height is Base and
	 *  Step times its number. */
	float Base = 0.0f;
	float Step = 1.0f;

	/** Each pixel's height's number, 0 to 65535: of the lowest of what leaves gather on in it, so where a kerb steps down to
	 *  a gutter the gutter's; 0 where none gather. */
	TArray<uint16> Heights;

	/** How many of the fallen leaves gather at each pixel, 0 to 255 for 0 to 2: 0 where none do. */
	TArray<uint8> Litter;

	float HeightAt(const int32 Pixel) const { return Base + Step * Heights[Pixel]; }
	float LitterAt(const int32 Pixel) const { return Litter[Pixel] / 127.5f; }

	/** Its pixels as they are kept: each row's heights as the difference from the one before it, low byte first, then the
	 *  litter -- most of a flat street's differences 0, as the file is packed. */
	TArray<uint8> Encode() const;

	/** Its pixels from what Encode made; false, and nothing set, where Bytes are not a whole map's. */
	bool Decode(TConstArrayView<uint8> Bytes);
};

namespace DreamCity::GroundLeaves
{
	/** The cells' side, cm: the bake's grid's. */
	inline constexpr double CellSize = 12800.0;

	/** A cell's pixels a side, and a pixel's side, cm. */
	inline constexpr int32 Pixels = 128;
	inline constexpr double PixelSize = CellSize / Pixels;

	/** How many of the fallen leaves a surface of a kind gathers, 0 to 1, as the ground: a sidewalk's, a lawn's, a median's
	 *  all of them, a plaza's fewer; a road's -- its carriageway, the paint on it -- only where a kerb is within a pixel, its
	 *  traffic sweeping the rest away; a crossing's, a track's, water's none; and below 0 for what is no ground leaves
	 *  gather on or under -- a building, a wall, a deck's piers, a tunnel -- left out of the maps. */
	DREAMCITYELEMENTS_API float LitterOf(EDreamCitySurfaceKind Kind);

	/** Whether a surface of a kind is a road's, its leaves along its kerbs alone. */
	DREAMCITYELEMENTS_API bool IsRoad(EDreamCitySurfaceKind Kind);

	/** The cell a point lies in. */
	DREAMCITYELEMENTS_API FIntPoint CellOf(const FVector2D& Point);

	/**
	 * The maps of a city's ground, of every cell with any pixel fallen leaves gather at, by cell: each pixel how many of the
	 * leaves gather there, its 16 samples' ground's together -- each the topmost of the surfaces that face up within 30
	 * degrees over it, as LitterOf says, a road's only within a pixel of a kerb -- half again as many within a pixel of a
	 * lot's edge, at a wall's foot or a yard's; and how high the lowest of them is.
	 */
	DREAMCITYELEMENTS_API TArray<FDreamCityGroundLeavesMap> Make(TConstArrayView<FDreamCitySurfaceMesh> Surfaces, TConstArrayView<FDreamCityLot> Lots);
}
