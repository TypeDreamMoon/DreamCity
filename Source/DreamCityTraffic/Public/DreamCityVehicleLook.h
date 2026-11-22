// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityVehicleLook.generated.h"

class AActor;
class UStaticMesh;

// How a vehicle looks, as DreamCity's vehicles are made to be drawn (Traffic.md, Paint and lights): its paint and which of its
// lights are on, seven floats each vehicle carries -- an instance's custom data 0 to 6, every component of an actor its custom
// primitive data 0 to 6 -- for the library's vehicle function (MF_DreamCityVehicle) to read. Its lamps are told apart on the
// mesh by the red of their vertex colour, in bands. The function's paths, for a vehicle's own materials to call it, and its
// masters', and the names of what a vehicle's own instance of them sets.

namespace DreamCity::Traffic
{
	inline constexpr const TCHAR* VehicleFunctionPath = TEXT("/DreamCity/Materials/MF_DreamCityVehicle");
	inline constexpr const TCHAR* VehiclePaintMasterPath = TEXT("/DreamCity/Materials/M_DreamCityVehiclePaint");
	inline constexpr const TCHAR* VehicleLampsMasterPath = TEXT("/DreamCity/Materials/M_DreamCityVehicleLamps");
	inline constexpr const TCHAR* VehicleGlassMasterPath = TEXT("/DreamCity/Materials/M_DreamCityVehicleGlass");
	inline constexpr const TCHAR* VehicleGlassFarMasterPath = TEXT("/DreamCity/Materials/M_DreamCityVehicleGlassFar");

	/** The paint master's: the body's own colour, linear; the static switch that lays its livery's picture over the paint;
	 *  and the picture, its alpha how much of it covers. */
	inline constexpr const TCHAR* BodyColourName = TEXT("BodyColour");
	inline constexpr const TCHAR* LiveryName = TEXT("Livery");
	inline constexpr const TCHAR* LiveryTextureName = TEXT("LiveryTexture");

	/** The lamps master's, and the vehicle function's input of the same name: the colour the vehicle's extra lamps shine, its
	 *  own, linear -- white unless given. */
	inline constexpr const TCHAR* ExtraColourName = TEXT("ExtraColour");
}

/** A paint of a palette vehicles are painted from: its colour, how often it comes among the others, and its finish. */
USTRUCT(BlueprintType)
struct DREAMCITYTRAFFIC_API FDreamCityVehiclePaint
{
	GENERATED_BODY()

	/** Its colour, linear. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	FLinearColor Colour = FLinearColor(0.8f, 0.8f, 0.78f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City", meta = (ClampMin = "0"))
	float Weight = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City", meta = (ClampMin = "0", ClampMax = "1"))
	float Metallic = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City", meta = (ClampMin = "0", ClampMax = "1"))
	float Roughness = 0.3f;
};

namespace DreamCity::Traffic
{
	/** How many floats a vehicle's look is, and where each is among them. */
	constexpr int32 VehicleLookFloats = 7;
	constexpr int32 PaintRedFloat = 0;
	constexpr int32 PaintGreenFloat = 1;
	constexpr int32 PaintBlueFloat = 2;
	constexpr int32 MetallicFloat = 3;
	constexpr int32 RoughnessFloat = 4;
	constexpr int32 RandomFloat = 5;
	constexpr int32 FlagsFloat = 6;

	/** What Flags holds, a whole number kept as a float: which lights are on, and whether the body is painted from a palette
	 *  -- else it keeps its own livery. */
	namespace VehicleFlags
	{
		constexpr uint32 FrontPosition = 1u << 0;
		constexpr uint32 RearPosition = 1u << 1;
		constexpr uint32 Headlights = 1u << 2;
		constexpr uint32 Brake = 1u << 3;
		constexpr uint32 TurnLeft = 1u << 4;
		constexpr uint32 TurnRight = 1u << 5;
		constexpr uint32 Reversing = 1u << 6;
		constexpr uint32 Extra = 1u << 7;
		constexpr uint32 Painted = 1u << 8;
	}

	/** A lamp's band: the red of its vertex colour, 0 to 255, the middle of each of eight -- a lamp is the band nearest. */
	namespace LampBand
	{
		constexpr uint8 Housing = 16;
		constexpr uint8 Position = 48;
		constexpr uint8 Headlight = 80;
		constexpr uint8 Tail = 112;
		constexpr uint8 TurnLeft = 144;
		constexpr uint8 TurnRight = 176;
		constexpr uint8 Reversing = 208;
		constexpr uint8 Extra = 240;
	}

	/** The band a red, 0 to 255, is nearest: 0 to 7. */
	DREAMCITYTRAFFIC_API int32 LampBandOf(int32 Red);

	/** How brightly each kind of lamp shines while it is on, its light's colour times this: the vehicle function's inputs of
	 *  the same names with Intensity after them (HeadlightIntensity and so on), these their defaults. */
	struct FLampIntensities
	{
		float Headlight = 60.0f;
		/** A front position lamp, and a headlight lit by the front position lights alone. */
		float Position = 4.0f;
		/** A tail lamp lit by the rear position lights. */
		float Tail = 6.0f;
		/** A tail lamp braking. */
		float Brake = 30.0f;
		/** A turn signal. */
		float Indicator = 30.0f;
		float Reversing = 25.0f;
		/** An extra lamp: a taxi's sign, a beacon. */
		float Extra = 15.0f;
	};

	/** The colour a clear lens is unlit -- a headlight's, a position lamp's, a reversing lamp's, an extra one's: the vehicle
	 *  function's LampColour unless given. Linear. */
	inline const FLinearColor DefaultLampColour(0.8f, 0.8f, 0.8f);

	/** How far toward the vehicle's side a position lamp's face is to turn to be a side marker, lit amber: the Y of its normal
	 *  in the vehicle's own frame, either way, at least this -- within 45 degrees of facing straight out of its side. */
	inline constexpr float SideMarkerFacing = 0.7f;

	/**
	 * How a lamp of the band Red is nearest shines, its vehicle's Flags as they are, Seconds into the game: its light's colour
	 * times how brightly (Intensities) -- a headlight at Headlight with Headlights on, at Position with the front position
	 * lights alone; a position lamp at Position with them, white, amber where its face is bSideways, a side marker's
	 * (SideMarkerFacing); a tail lamp at Tail with the rear position lights, at Brake braking; a turn signal amber, on for the
	 * first half of every 0.7 s while it is on, Random (the vehicle's own, 0 to 1) of the way into it, so that no two vehicles
	 * blink as one; a reversing lamp white while on, an extra one ExtraColour, the vehicle's own -- a beacon's blue, white
	 * unless given; a housing never. The vehicle function gives the same, from LampGlowCode.
	 */
	DREAMCITYTRAFFIC_API FLinearColor LampGlow(int32 Red, uint32 Flags, double Seconds, const FLampIntensities& Intensities = FLampIntensities(),
		const FLinearColor& ExtraColour = FLinearColor::White, bool bSideways = false, double Random = 0.0);

	/** The colour of a lamp's lens unlit: Clear for a clear one, an extra lamp's Clear times ExtraColour; red for a tail lamp,
	 *  amber for a turn signal and for a position lamp's face bSideways; a housing dark. */
	DREAMCITYTRAFFIC_API FLinearColor LampLens(int32 Red, const FLinearColor& Clear = DefaultLampColour, const FLinearColor& ExtraColour = FLinearColor::White,
		bool bSideways = false);

	/** LampGlow and LampLens as material code, for a Custom node. LampGlowCode's inputs: Red (the vertex colour's, 0 to 1),
	 *  Flags, Seconds, Random (the vehicle's, 0 to 1), each of LampIntensityInputs, ExtraColour and Sideways, 1 where the face
	 *  is a side marker's and else 0;
	 *  it returns the glow. LampLensCode's: Red, LampColour, the clear lens's colour, ExtraColour and Sideways; it returns the
	 *  lens's. */
	DREAMCITYTRAFFIC_API FString LampGlowCode();
	DREAMCITYTRAFFIC_API FString LampLensCode();

	/** The names of LampGlowCode's intensity inputs, HeadlightIntensity to ExtraIntensity, each with how brightly Intensities
	 *  has it. */
	DREAMCITYTRAFFIC_API TArray<TPair<FName, float>> LampIntensityInputs(const FLampIntensities& Intensities = FLampIntensities());

	/** A vehicle's look. */
	struct DREAMCITYTRAFFIC_API FDreamCityVehicleLook
	{
		FLinearColor Paint = FLinearColor::Black;
		float Metallic = 0.0f;
		float Roughness = 0.0f;
		float Random = 0.0f;
		uint32 Flags = 0;

		/** As the floats it is carried as, and back. */
		TStaticArray<float, VehicleLookFloats> ToFloats() const;
		static FDreamCityVehicleLook FromFloats(TConstArrayView<float> Floats);

		bool operator==(const FDreamCityVehicleLook& Other) const;
		bool operator!=(const FDreamCityVehicleLook& Other) const
		{
			return !(*this == Other);
		}
	};

	/** Gives every primitive component of Actor, and of its child actors, Look as its custom primitive data 0 to 6: a vehicle
	 *  drawn as an actor, its body, its panels and its exterior alike. */
	DREAMCITYTRAFFIC_API void ApplyVehicleLook(AActor& Actor, const FDreamCityVehicleLook& Look);

	/** The look Actor's components carry: the first's with all seven floats; none where none has. */
	DREAMCITYTRAFFIC_API FDreamCityVehicleLook VehicleLookOn(const AActor& Actor);

	/** Whether a mesh's materials read a vehicle's look: any of them draws with the vehicle function (VehicleFunctionPath),
	 *  as the functions each depends on say -- which a cooked game keeps too. */
	DREAMCITYTRAFFIC_API bool ReadsVehicleLook(const UStaticMesh& Mesh);

	/** A vehicle's paint from its identity's Seed: a paint of Palette by their weights, its random with it; painted unless
	 *  bLivery, or the palette is empty. No light on. */
	DREAMCITYTRAFFIC_API FDreamCityVehicleLook PaintFor(uint64 Seed, TConstArrayView<FDreamCityVehiclePaint> Palette, bool bLivery);

	/** The palette vehicles are painted from where none is given: quiet colours, as many of each as a street has. */
	DREAMCITYTRAFFIC_API TArray<FDreamCityVehiclePaint> DefaultPalette();
}
