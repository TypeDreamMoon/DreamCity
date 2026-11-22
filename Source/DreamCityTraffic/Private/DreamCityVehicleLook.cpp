// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityVehicleLook.h"

#include "Components/PrimitiveComponent.h"
#include "DreamCityRandom.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "MaterialCachedData.h"
#include "Materials/MaterialFunctionInterface.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"

namespace DreamCityVehicleLookPrivate
{
	using DreamCity::Traffic::FLampIntensities;

	/** What a lens is unlit. */
	enum class ELens : uint8
	{
		Dark,
		Clear,
		Red,
		Amber,
	};

	/** By band: the light's colour, linear; the flag that lights it and how brightly; the flag that lights it less, if any,
	 *  and how brightly then; whether it blinks; its lens; whether its light and its lens are tinted the vehicle's own extra
	 *  colour; and whether a face of it turned to the vehicle's side is a side marker, its light and its lens amber. */
	struct FLamp
	{
		FLinearColor Light;
		uint32 Full;
		float FLampIntensities::* FullIntensity;
		uint32 Faint;
		float FLampIntensities::* FaintIntensity;
		bool bBlinks;
		ELens Lens;
		bool bExtraColoured;
		bool bSideMarker;
	};

	namespace Bit = DreamCity::Traffic::VehicleFlags;

	/** A turn signal's light, and a side marker's. */
	const FLinearColor AmberLight(1.0f, 0.45f, 0.05f);

	const FLamp Lamps[8] = {
		{ FLinearColor(0.0f, 0.0f, 0.0f), 0u, nullptr, 0u, nullptr, false, ELens::Dark, false, false },
		{ FLinearColor(1.0f, 0.95f, 0.85f), Bit::FrontPosition, &FLampIntensities::Position, 0u, nullptr, false, ELens::Clear, false, true },
		{ FLinearColor(1.0f, 0.97f, 0.92f), Bit::Headlights, &FLampIntensities::Headlight, Bit::FrontPosition, &FLampIntensities::Position, false, ELens::Clear, false, false },
		{ FLinearColor(1.0f, 0.04f, 0.02f), Bit::Brake, &FLampIntensities::Brake, Bit::RearPosition, &FLampIntensities::Tail, false, ELens::Red, false, false },
		{ AmberLight, Bit::TurnLeft, &FLampIntensities::Indicator, 0u, nullptr, true, ELens::Amber, false, false },
		{ AmberLight, Bit::TurnRight, &FLampIntensities::Indicator, 0u, nullptr, true, ELens::Amber, false, false },
		{ FLinearColor(1.0f, 0.97f, 0.92f), Bit::Reversing, &FLampIntensities::Reversing, 0u, nullptr, false, ELens::Clear, false, false },
		{ FLinearColor(1.0f, 1.0f, 1.0f), Bit::Extra, &FLampIntensities::Extra, 0u, nullptr, false, ELens::Clear, true, false },
	};

	/** The intensities by their inputs' names, in the order LampIntensityInputs gives them. */
	const TPair<const TCHAR*, float FLampIntensities::*> IntensityInputs[] = {
		{ TEXT("HeadlightIntensity"), &FLampIntensities::Headlight },
		{ TEXT("PositionIntensity"), &FLampIntensities::Position },
		{ TEXT("TailIntensity"), &FLampIntensities::Tail },
		{ TEXT("BrakeIntensity"), &FLampIntensities::Brake },
		{ TEXT("IndicatorIntensity"), &FLampIntensities::Indicator },
		{ TEXT("ReversingIntensity"), &FLampIntensities::Reversing },
		{ TEXT("ExtraIntensity"), &FLampIntensities::Extra },
	};

	const TCHAR* InputOf(float FLampIntensities::* Intensity)
	{
		for (const TPair<const TCHAR*, float FLampIntensities::*>& Each : IntensityInputs)
		{
			if (Each.Value == Intensity)
			{
				return Each.Key;
			}
		}
		return TEXT("0.0");
	}

	/** The red and amber lenses, linear. */
	const FLinearColor RedLens(0.5f, 0.02f, 0.02f);
	const FLinearColor AmberLens(0.6f, 0.3f, 0.02f);
	const FLinearColor DarkLens(0.04f, 0.04f, 0.04f);

	/** How long a turn signal's blink is, s; it is on for the first half of it. */
	constexpr double BlinkSeconds = 0.7;

	FString Float3(const FLinearColor& Colour)
	{
		return FString::Printf(TEXT("float3(%.6f, %.6f, %.6f)"), Colour.R, Colour.G, Colour.B);
	}

	/** The band, as LampBandOf has it, from the vertex colour's red, 0 to 1. */
	const TCHAR* BandCode = TEXT("int Band = clamp(int(floor(saturate(Red) * 255.0 + 0.5)) / 32, 0, 7);\n");
}

namespace DreamCity::Traffic
{
	int32 LampBandOf(const int32 Red)
	{
		using namespace DreamCityVehicleLookPrivate;
		return FMath::Clamp(Red / 32, 0, 7);
	}

	FLinearColor LampGlow(const int32 Red, const uint32 Flags, const double Seconds, const FLampIntensities& Intensities, const FLinearColor& ExtraColour, const bool bSideways,
		const double Random)
	{
		using namespace DreamCityVehicleLookPrivate;
		const FLamp& Lamp = Lamps[LampBandOf(Red)];
		const bool bBlinkOn = !Lamp.bBlinks || FMath::Frac(Seconds / BlinkSeconds + Random) < 0.5;
		const float Brightness = (Flags & Lamp.Full) != 0u && bBlinkOn ? Intensities.*Lamp.FullIntensity
			: (Flags & Lamp.Faint) != 0u ? Intensities.*Lamp.FaintIntensity : 0.0f;
		const FLinearColor Light = Lamp.bSideMarker && bSideways ? AmberLight : Lamp.bExtraColoured ? Lamp.Light * ExtraColour : Lamp.Light;
		return Light * Brightness;
	}

	FLinearColor LampLens(const int32 Red, const FLinearColor& Clear, const FLinearColor& ExtraColour, const bool bSideways)
	{
		using namespace DreamCityVehicleLookPrivate;
		const FLamp& Lamp = Lamps[LampBandOf(Red)];
		if (Lamp.bSideMarker && bSideways)
		{
			return AmberLens;
		}
		switch (Lamp.Lens)
		{
		case ELens::Clear:
			return Lamp.bExtraColoured ? Clear * ExtraColour : Clear;
		case ELens::Red:
			return RedLens;
		case ELens::Amber:
			return AmberLens;
		default:
			return DarkLens;
		}
	}

	FString LampGlowCode()
	{
		using namespace DreamCityVehicleLookPrivate;
		// As LampGlow, row by row of the same table: the flags a whole number, its bits as LampGlow reads them.
		FString Code = FString(BandCode) + TEXT("uint Bits = uint(max(Flags, 0.0) + 0.5);\nfloat3 Glow = 0;\n");
		for (int32 Band = 1; Band < 8; ++Band)
		{
			const FLamp& Lamp = Lamps[Band];
			const FString BlinkOn = Lamp.bBlinks ? FString::Printf(TEXT("frac(Seconds / %.6f + Random) < 0.5"), BlinkSeconds) : FString(TEXT("true"));
			FString Light = Lamp.bExtraColoured ? Float3(Lamp.Light) + TEXT(" * ExtraColour") : Float3(Lamp.Light);
			Light = Lamp.bSideMarker ? FString::Printf(TEXT("(Sideways > 0.5 ? %s : %s)"), *Float3(AmberLight), *Light) : Light;
			Code += FString::Printf(TEXT("if (Band == %d)\n{\n\tfloat Brightness = ((Bits & %uu) != 0u && %s) ? %s : ((Bits & %uu) != 0u ? %s : 0.0);\n\tGlow = %s * Brightness;\n}\n"),
				Band, Lamp.Full, *BlinkOn, InputOf(Lamp.FullIntensity), Lamp.Faint, Lamp.FaintIntensity ? InputOf(Lamp.FaintIntensity) : TEXT("0.0"), *Light);
		}
		return Code + TEXT("return Glow;\n");
	}

	FString LampLensCode()
	{
		using namespace DreamCityVehicleLookPrivate;
		FString Code = FString(BandCode) + FString::Printf(TEXT("float3 Lens = %s;\n"), *Float3(DarkLens));
		for (int32 Band = 1; Band < 8; ++Band)
		{
			const FLamp& Lamp = Lamps[Band];
			const FString Clear = Lamp.bExtraColoured ? FString(TEXT("LampColour * ExtraColour")) : FString(TEXT("LampColour"));
			FString Lens = Lamp.Lens == ELens::Clear ? Clear : Float3(Lamp.Lens == ELens::Red ? RedLens : Lamp.Lens == ELens::Amber ? AmberLens : DarkLens);
			Lens = Lamp.bSideMarker ? FString::Printf(TEXT("(Sideways > 0.5 ? %s : %s)"), *Float3(AmberLens), *Lens) : Lens;
			Code += FString::Printf(TEXT("if (Band == %d) { Lens = %s; }\n"), Band, *Lens);
		}
		return Code + TEXT("return Lens;\n");
	}

	TArray<TPair<FName, float>> LampIntensityInputs(const FLampIntensities& Of)
	{
		using namespace DreamCityVehicleLookPrivate;
		TArray<TPair<FName, float>> Inputs;
		for (const TPair<const TCHAR*, float FLampIntensities::*>& Each : IntensityInputs)
		{
			Inputs.Emplace(Each.Key, Of.*Each.Value);
		}
		return Inputs;
	}

	TStaticArray<float, VehicleLookFloats> FDreamCityVehicleLook::ToFloats() const
	{
		TStaticArray<float, VehicleLookFloats> Floats;
		Floats[PaintRedFloat] = Paint.R;
		Floats[PaintGreenFloat] = Paint.G;
		Floats[PaintBlueFloat] = Paint.B;
		Floats[MetallicFloat] = Metallic;
		Floats[RoughnessFloat] = Roughness;
		Floats[RandomFloat] = Random;
		Floats[FlagsFloat] = static_cast<float>(Flags);
		return Floats;
	}

	FDreamCityVehicleLook FDreamCityVehicleLook::FromFloats(const TConstArrayView<float> Floats)
	{
		FDreamCityVehicleLook Look;
		if (Floats.Num() < VehicleLookFloats)
		{
			return Look;
		}
		Look.Paint = FLinearColor(Floats[PaintRedFloat], Floats[PaintGreenFloat], Floats[PaintBlueFloat]);
		Look.Metallic = Floats[MetallicFloat];
		Look.Roughness = Floats[RoughnessFloat];
		Look.Random = Floats[RandomFloat];
		Look.Flags = static_cast<uint32>(FMath::Max(0, FMath::RoundToInt(Floats[FlagsFloat])));
		return Look;
	}

	bool FDreamCityVehicleLook::operator==(const FDreamCityVehicleLook& Other) const
	{
		return ToFloats() == Other.ToFloats();
	}

	void ApplyVehicleLook(AActor& Actor, const FDreamCityVehicleLook& Look)
	{
		const TStaticArray<float, VehicleLookFloats> Floats = Look.ToFloats();
		Actor.ForEachComponent<UPrimitiveComponent>(/*bIncludeFromChildActors*/ true, [&Floats](UPrimitiveComponent* Component)
		{
			for (int32 Index = 0; Index < Floats.Num(); ++Index)
			{
				Component->SetCustomPrimitiveDataFloat(Index, Floats[Index]);
			}
		});
	}

	FDreamCityVehicleLook VehicleLookOn(const AActor& Actor)
	{
		FDreamCityVehicleLook Look;
		bool bFound = false;
		Actor.ForEachComponent<UPrimitiveComponent>(/*bIncludeFromChildActors*/ true, [&Look, &bFound](const UPrimitiveComponent* Component)
		{
			const TArray<float>& Data = Component->GetCustomPrimitiveData().Data;
			if (!bFound && Data.Num() >= VehicleLookFloats)
			{
				Look = FDreamCityVehicleLook::FromFloats(Data);
				bFound = true;
			}
		});
		return Look;
	}

	bool ReadsVehicleLook(const UStaticMesh& Mesh)
	{
		const FString Function = FString(VehicleFunctionPath) + TEXT(".") + FPackageName::GetShortName(VehicleFunctionPath);
		for (const FStaticMaterial& Slot : Mesh.GetStaticMaterials())
		{
			const UMaterialInterface* Material = Slot.MaterialInterface;
			if (!Material)
			{
				continue;
			}
			for (const FMaterialFunctionInfo& Info : Material->GetCachedExpressionData().FunctionInfos)
			{
				if (Info.Function && Info.Function->GetPathName() == Function)
				{
					return true;
				}
			}
		}
		return false;
	}

	FDreamCityVehicleLook PaintFor(const uint64 Seed, const TConstArrayView<FDreamCityVehiclePaint> Palette, const bool bLivery)
	{
		FDreamCityRandom Random(Seed);
		FDreamCityVehicleLook Look;
		Look.Random = static_cast<float>(Random.Fraction());
		double Total = 0.0;
		for (const FDreamCityVehiclePaint& Paint : Palette)
		{
			Total += FMath::Max(0.0f, Paint.Weight);
		}
		if (bLivery || Total <= 0.0)
		{
			return Look;
		}
		double Pick = Random.Fraction() * Total;
		const FDreamCityVehiclePaint* Chosen = &Palette.Last();
		for (const FDreamCityVehiclePaint& Paint : Palette)
		{
			Pick -= FMath::Max(0.0f, Paint.Weight);
			if (Pick < 0.0)
			{
				Chosen = &Paint;
				break;
			}
		}
		Look.Paint = Chosen->Colour;
		Look.Metallic = Chosen->Metallic;
		Look.Roughness = Chosen->Roughness;
		Look.Flags = VehicleFlags::Painted;
		return Look;
	}

	TArray<FDreamCityVehiclePaint> DefaultPalette()
	{
		struct FSeed
		{
			FColor Colour;
			float Weight;
			float Metallic;
			float Roughness;
		};
		const FSeed Paints[] = {
			{ FColor(0xE8, 0xE8, 0xE4), 24.0f, 0.2f, 0.3f },
			{ FColor(0x1A, 0x1B, 0x1D), 18.0f, 0.4f, 0.25f },
			{ FColor(0x4A, 0x4D, 0x52), 14.0f, 0.6f, 0.3f },
			{ FColor(0xA9, 0xAD, 0xB1), 12.0f, 0.8f, 0.3f },
			{ FColor(0x3E, 0x4A, 0x5C), 8.0f, 0.6f, 0.3f },
			{ FColor(0x6E, 0x2A, 0x2A), 6.0f, 0.5f, 0.3f },
			{ FColor(0xB9, 0xAE, 0x96), 5.0f, 0.4f, 0.35f },
			{ FColor(0x3D, 0x4A, 0x42), 4.0f, 0.5f, 0.35f },
			{ FColor(0xA8, 0x97, 0x7A), 5.0f, 0.7f, 0.3f },
			{ FColor(0x8C, 0x9A, 0xA8), 4.0f, 0.6f, 0.3f },
		};
		TArray<FDreamCityVehiclePaint> Palette;
		for (const FSeed& Each : Paints)
		{
			FDreamCityVehiclePaint& Paint = Palette.AddDefaulted_GetRef();
			Paint.Colour = FLinearColor::FromSRGBColor(Each.Colour);
			Paint.Weight = Each.Weight;
			Paint.Metallic = Each.Metallic;
			Paint.Roughness = Each.Roughness;
		}
		return Palette;
	}
}
