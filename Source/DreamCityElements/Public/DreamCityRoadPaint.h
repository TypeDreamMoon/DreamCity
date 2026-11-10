// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityData.h"

struct FDreamCityBakeCache;

/**
 * The paint on the streets: lines, arrows and words, crossings, coloured lanes, a flush median and hatched zones. The
 * plugin draws it with decals (/DreamCity/Materials/M_Paint), which colour the carriageway under them and cast no shadow
 * of their own. Each surface of paint is made where it is painted, at the height of what it is painted on; laid, it is
 * cut where the triangles under it meet, each piece placed on the plane of the one under it, Lift above; and where one
 * coat lies over another, the one under is cut away there, so the paint shows in its order whatever order it is drawn in.
 */
namespace DreamCity::RoadPaint
{
	/** How far paint lies over what it is painted on, cm: enough that a decal passes its depth test, and that a city's own
	 *  paint drawn opaque does not flicker with the carriageway. */
	constexpr double Lift = 1.0;

	/** How far above or below the height paint was made at what it is painted on may lie, cm: the carriageway it is on, not
	 *  a road passing over or under it. */
	constexpr double Reach = 50.0;

	/** Which coat a surface is, bottom first -- 0, coloured lanes and a flush median; 1, white paint and crossings; 2, yellow
	 *  paint and hatched zones -- or INDEX_NONE for a surface that is not paint: a hump stands on the carriageway. */
	DREAMCITYELEMENTS_API int32 CoatOf(EDreamCitySurfaceKind Kind);

	/** Whether paint is painted on a surface of this kind: the carriageway, and a junction paved in colour. */
	DREAMCITYELEMENTS_API bool IsPaintedOn(EDreamCitySurfaceKind Kind);

	/** What laying the paint did: its triangles before and after, how many of them were cut where the paint was laid on the
	 *  triangles under it, and how many were cut away under a coat over them. */
	struct FLaid
	{
		int32 Before = 0;
		int32 After = 0;
		int32 Draped = 0;
		int32 Covered = 0;
	};

	/**
	 * Lays every surface of paint in Surfaces on what it is painted on there, and cuts each coat away under the coats
	 * over it. Paint over nothing it is painted on keeps the height it was made at, Lift above. A surface of paint left
	 * with nothing is taken away. It is laid square by square of the world's grid, 64 m, each square the triangles whose
	 * middles lie in it, reading what lies under them and the coats over them; a Cache keeps what each square laid, and
	 * a square whose triangles and all it reads are as they were is taken as it was, to the bit.
	 */
	DREAMCITYELEMENTS_API FLaid Lay(TArray<FDreamCitySurfaceMesh>& Surfaces, FDreamCityBakeCache* Cache = nullptr);
}
