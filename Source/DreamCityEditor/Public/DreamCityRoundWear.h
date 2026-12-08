// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class UMaterial;
class UMaterialExpression;
class UMaterialParameterCollection;
class UObject;
class UTexture;
class UTexture2D;
struct FExpressionInput;

// How a surface wears as a game's rounds go on (Runtime.md, Rounds; Kits.md, Rounds): its skin peeled to what lies under it
// in patches fixed over the world, cracks running through it, all of it greyed and dimmed by the damage, as the city's
// collection's RoundPeel, RoundCracks and RoundDamage say (DreamCityRoundLook.h). The library's masters wear so, and a
// pack's own master is given the same wear by AddRoundWear -- the same nodes, the same parameters.

namespace DreamCity::RoundWear
{
	/** The noise the wear reads, one tile of it over Tile cm of the world: R where the skin peels first, G a crack where it
	 *  crosses 0.5, B where cracks run, A how much more or less the damage tells. */
	inline constexpr const TCHAR* NoisePath = TEXT("/DreamCity/Materials/T_DreamCityWearNoise");
	inline constexpr double Tile = 2048.0;

	/** A material's parameters of the wear: how much of it it takes (0 none, glass and screens, the ground); how much of that
	 *  what faces up takes (a road, a pavement, a roof's top: none); what the bare layer under the skin is -- its own colour
	 *  greyed by BareDesaturate and darkened by BareDarken, or BareColour as BareOverride says. */
	inline const FName Amount = TEXT("RoundWear");
	inline const FName FacingUp = TEXT("RoundWearUp");
	inline const FName BareDarken = TEXT("BareDarken");
	inline const FName BareDesaturate = TEXT("BareDesaturate");
	inline const FName BareColour = TEXT("BareColour");
	inline const FName BareOverride = TEXT("BareOverride");

	/** The noise, made in code: the same every time. */
	DREAMCITYEDITOR_API UTexture2D* CreateNoise(UObject* Outer, FName Name);

	/** What the wear makes of a colour and a roughness: the worn colour and the worn roughness, nodes of the material. */
	struct FWorn
	{
		UMaterialExpression* Colour = nullptr;
		UMaterialExpression* Roughness = nullptr;
	};

	/**
	 * The wear's nodes in Material over Colour and Roughness (what would go into Base Color and Roughness), reading Parameters'
	 * round and Noise. Each node's Desc is Tag, so what has the wear can be told. Nothing is read of the noise while the
	 * round wears nothing or the material takes none of it.
	 */
	DREAMCITYEDITOR_API FWorn Add(UMaterial& Material, const FExpressionInput& Colour, const FExpressionInput& Roughness, UMaterialParameterCollection& Parameters,
		UTexture& Noise);
	inline constexpr const TCHAR* Tag = TEXT("DreamCity round wear");

	/**
	 * A pack's own master given the wear: what goes into its Base Color and Roughness through Add, of the city's collection
	 * and the noise as they are. False, and the material as it was, if it has the wear already, nothing going into Base Color,
	 * or the collection or the noise is not there.
	 */
	DREAMCITYEDITOR_API bool AddToMaster(UMaterial& Material);
}
