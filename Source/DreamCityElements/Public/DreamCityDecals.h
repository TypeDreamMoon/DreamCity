// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityData.h"

/** Whether a kind of street surface is to take the decals a game lays over the ground -- frost, puddles, tracks: as DBuffer
 *  decals, which are drawn on what answers them (a material's MaterialDecalResponse). */
enum class EDreamCityDecalTaking : uint8
{
	/** What is walked and driven on: decals fall on it. Its material's master answers DBuffer decals. */
	Takes,
	/** A face standing up from the ground or hanging over it -- a kerb's, a deck's edge, a pier, a tunnel's wall: a decal laid
	 *  over the ground would run down it. Its material's master answers none. */
	Refuses,
	/** Neither: glass, lamps, wires, water, the rails, a town wall's top and faces in one. */
	Either,
};

namespace DreamCity::Decals
{
	/** Which a kind is. The streets' paint is a decal itself, drawn as a mesh decal before any decal of a game's in the same
	 *  pass, so under it: a city's own material for a kind of paint that is not a decal is a surface, and takes them. */
	DREAMCITYELEMENTS_API EDreamCityDecalTaking OfKind(EDreamCitySurfaceKind Kind);
}
