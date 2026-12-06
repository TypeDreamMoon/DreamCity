// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"

class UDreamCityData;

// A baked city's far lights (Far.md, Its lights): its street lights, its shops' lights and its signs as points of light out
// past the cells drawn now, lit as they are near -- worked out from what its bake kept, nothing more.

namespace DreamCity::Far
{
	/** The master the far view draws its lights with (made by the kit meshes commandlet). */
	inline constexpr const TCHAR* LightsMasterPath = TEXT("/DreamCity/Materials/M_DreamCityFarLights.M_DreamCityFarLights");

	/** What a far light is: a street light, a shop's light, a sign -- raised letters, by their shop's hours, or flat, lit all
	 *  night -- a tall building's aviation light. */
	enum class EFarLightKind : uint8
	{
		Lamp,
		Shop,
		Sign,
		Aviation,
	};

	inline constexpr int32 FarLightKinds = 4;

	/** How high a building's top stands over its foot at least to carry aviation lights, cm (Japan's Civil Aeronautics Act,
	 *  article 51). */
	inline constexpr double AviationHeight = 6000.0;

	/** How far apart a building's aviation lights stand along its top's edges at most, cm: its corners and, along an edge
	 *  longer, as many more as share it evenly (ICAO Annex 14, chapter 6). */
	inline constexpr double AviationSpacing = 4500.0;

	/** How high a building stands at least to carry levels of them under its top too, cm, and how far apart its levels are at
	 *  most, its top and its foot shared evenly. */
	inline constexpr double AviationLevelsFrom = 15000.0;
	inline constexpr double AviationLevel = 5200.0;

	/** How near a building stands at most, cm, to one lit already as high or higher for its own to be left dark, shielded by
	 *  it: a cluster of tall ones lit at its tallest (Annex 14's shielding). What the project and the game do not say
	 *  otherwise (UDreamCityFarSettings::AviationShield, DreamCity.Far.AviationShield); 0 lights every one. */
	inline constexpr double AviationShield = 20000.0;

	/** How large an aviation light is, cm, and how long it shines of each blink, of a second's. */
	inline constexpr float AviationSize = 60.0f;
	inline constexpr float AviationShine = 0.3f;

	/** A far light: where it is, what, in what colour, how large, cm, how bright (of a street light), its shop's hours' code
	 *  (0, none: lit all night), a random of its own, and the lot it is on -- a shop's light's, a raised sign's, an aviation
	 *  light's; none of a street light or a flat sign. */
	struct FFarLight
	{
		FVector Location = FVector::ZeroVector;
		EFarLightKind Kind = EFarLightKind::Lamp;
		FLinearColor Colour = FLinearColor::White;
		float Size = 0.0f;
		float Bright = 1.0f;
		float Hours = 0.0f;
		float Random = 0.0f;
		FDreamCityId Lot;
	};

	/** How near a sign's letters stand to one another, cm: those nearer, of one shop, are one sign. */
	inline constexpr double SignReach = 150.0;

	/** How large a light is drawn on screen, pixels, at least and at most. */
	inline constexpr float LeastPixels = 1.5f;
	inline constexpr float MostPixels = 6.0f;

	/** What each light tells the far lights' master of itself, by index. */
	namespace LightData
	{
		enum : int32
		{
			/** Its cell, from the grid's first; -1 never hidden. */
			CellX,
			CellY,
			Kind,
			Red,
			Green,
			Blue,
			Size,
			Bright,
			Hours,
			Random,
			Count
		};
	}

	/**
	 * A city's far lights, from what its bake kept: each street light's point (a light's no lot holds) and each shop's
	 * light's (one a lot holds) -- its shop's hours -- shining as its point said; each sign of raised letters (a group drawn
	 * as near, DreamCity::RaiseSigns), its letters of one shop within SignReach of one another one light at their middle, as
	 * large as they reach, in their tints, by their shop's hours; each sign of flat letters (a surface of letters, no street
	 * name's plate), its glyphs within SignReach of one another one light, in its vertices' colour or, of none, what InkOf
	 * says of its material, lit all night (Hours 0); and the red aviation lights of each lot whose highest box's top stands
	 * AviationHeight over the lowest bottom of its boxes, its foot, and no nearer than Shield to one lit already as high or
	 * higher -- round its highest box's top, at its corners and along its edges no more than AviationSpacing apart, and, of
	 * one AviationLevelsFrom high, at the corners of the box standing at each of its levels under it, no more than
	 * AviationLevel apart. In that order, the aviation lights by their lots'. Colour of a street or shop light white: the
	 * night's (UDreamCityNightComponent) is the far view's to give. Reads City and nothing else, on any thread.
	 */
	DREAMCITYELEMENTS_API TArray<FFarLight> LightsOf(const UDreamCityData& City, TFunctionRef<FLinearColor(const FString& Material)> InkOf, double Shield = AviationShield);
	DREAMCITYELEMENTS_API TArray<FFarLight> LightsOf(const UDreamCityData& City, double Shield = AviationShield);

	/** How near a building leaves its aviation lights to a taller one lit, cm: what the game says (DreamCity.Far.AviationShield,
	 *  m, under 0 to follow on), else what the project does (UDreamCityFarSettings::AviationShield, m); 0 or less, none. */
	DREAMCITYELEMENTS_API double AviationShieldOf(float Game, float Project);

	/** How lit a far light is at an hour, 0 to 1, before the night and the city's glows: a street light all of it; a shop's
	 *  as its shop is open (DreamCity::Life::ShownAt, rolling up and down with its shutters); a sign as a raised sign's
	 *  letters are (DreamCity::Night::WindowLit), of no hours all night; an aviation light as it blinks at Seconds, a second
	 *  apart, its own random its phase. */
	DREAMCITYELEMENTS_API float LightLit(const FFarLight& Light, double Hour, double Seconds = 0.0);

	/**
	 * The far lights' material code, as LightLit and the night light them: inputs Kind, Colour (float3), Bright, Hours,
	 * Random, Hour, Seconds (the game's time), Night, LampGlow, ShopGlow, ShopOpen (DreamCity::Life::ShownCode of (WhileOpen,
	 * 0, Hours)), Glow and Uv (the quad's, -0.5 to 0.5); returns its emissive colour, round and fading to its edge.
	 */
	DREAMCITYELEMENTS_API FString LightsCode();

	/**
	 * The far lights' vertex code: inputs Local (the quad's corner, cm, in X and Y), Pos (its place, world, before it is
	 * moved), Right and Up (the view's, world), CameraPos, TanHalfFov and ViewSize, Size, and Hidden (1 where its cell is
	 * drawn); returns how far to move it -- to face the view, as large as Size, LeastPixels to MostPixels on screen -- or into
	 * its middle where it is hidden.
	 */
	DREAMCITYELEMENTS_API FString LightsFacingCode();
}
