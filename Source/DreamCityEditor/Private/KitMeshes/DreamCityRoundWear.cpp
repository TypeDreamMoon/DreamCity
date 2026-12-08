// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityRoundWear.h"

#include "DreamCityNight.h"
#include "DreamCityRoundLook.h"
#include "Engine/Texture2D.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionTextureObject.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionVertexNormalWS.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Materials/MaterialParameterCollection.h"
#include "Async/ParallelFor.h"
#include "Misc/PackageName.h"

namespace DreamCityRoundWearPrivate
{
	constexpr int32 Size = 1024;

	uint32 HashOf(const int32 X, const int32 Y, const uint32 Seed)
	{
		uint32 H = static_cast<uint32>(X) * 0x8da6b343u ^ static_cast<uint32>(Y) * 0xd8163841u ^ Seed * 0xcb1ab31fu;
		H ^= H >> 13;
		H *= 0x85ebca6bu;
		H ^= H >> 16;
		return H;
	}

	/** Gradient noise over a lattice Period cells across that wraps, about -0.7 to 0.7. */
	float Gradient(const float X, const float Y, const int32 Period, const uint32 Seed)
	{
		const int32 X0 = FMath::FloorToInt32(X);
		const int32 Y0 = FMath::FloorToInt32(Y);
		const float FX = X - X0;
		const float FY = Y - Y0;
		const auto Corner = [Period, Seed](const int32 CX, const int32 CY, const float DX, const float DY)
		{
			const uint32 H = HashOf(((CX % Period) + Period) % Period, ((CY % Period) + Period) % Period, Seed);
			const float Angle = static_cast<float>(H & 1023u) * (UE_TWO_PI / 1024.0f);
			return FMath::Cos(Angle) * DX + FMath::Sin(Angle) * DY;
		};
		const auto Fade = [](const float T) { return T * T * T * (T * (T * 6.0f - 15.0f) + 10.0f); };
		const float U = Fade(FX);
		const float V = Fade(FY);
		const float A = FMath::Lerp(Corner(X0, Y0, FX, FY), Corner(X0 + 1, Y0, FX - 1.0f, FY), U);
		const float B = FMath::Lerp(Corner(X0, Y0 + 1, FX, FY - 1.0f), Corner(X0 + 1, Y0 + 1, FX - 1.0f, FY - 1.0f), U);
		return FMath::Lerp(A, B, V);
	}

	/** Levels of it over the tile, Cells across the first, each twice as fine and half as strong as the one before. */
	float Fractal(const float U, const float V, int32 Cells, const int32 Levels, const uint32 Seed)
	{
		float Sum = 0.0f;
		float Strength = 1.0f;
		float All = 0.0f;
		for (int32 Level = 0; Level < Levels; ++Level)
		{
			Sum += Strength * Gradient(U * Cells, V * Cells, Cells, Seed + Level * 7919u);
			All += Strength;
			Strength *= 0.5f;
			Cells *= 2;
		}
		return Sum / All;
	}

	/** Values spread to -1 to 1 between their 0.5th and 99.5th hundredths, those beyond held at the ends. */
	void Spread(TArray<float>& Values)
	{
		TArray<float> Sorted = Values;
		Sorted.Sort();
		const float Low = Sorted[Sorted.Num() / 200];
		const float High = Sorted[Sorted.Num() - 1 - Sorted.Num() / 200];
		for (float& Value : Values)
		{
			Value = FMath::Clamp((Value - Low) / FMath::Max(High - Low, UE_SMALL_NUMBER) * 2.0f - 1.0f, -1.0f, 1.0f);
		}
	}

	uint8 Byte(const float Unit)
	{
		return static_cast<uint8>(FMath::Clamp(FMath::RoundToInt32(Unit * 255.0f), 0, 255));
	}

	/**
	 * The wear, as a float4: the colour worn, and how much rougher it is (to 1). Its noise read where the world's position
	 * falls on the tile, of the axis the surface faces most along -- a wall's across it, the ground's over it -- and only
	 * where the round wears something and the material takes it, so the first round reads none of it. Peeled where R passes
	 * an edge Peel lowers; a crack where G crosses the middle, as wide as Cracks says, where B passes 1 - Cracks; the damage
	 * Damage, by A a little more or less.
	 */
	const TCHAR* const WearCode = TEXT(
		"float3 c = Colour;\n"
		"float a = 0.0;\n"
		"float3 n = abs(Normal);\n"
		"float upright = saturate((0.7 - Normal.z) / 0.4);\n"
		"float wear = saturate(RoundWear) * lerp(saturate(RoundWearUp), 1.0, upright);\n"
		"float2 uv = (n.z >= max(n.x, n.y) ? WorldPos.xy : (n.x >= n.y ? WorldPos.yz : WorldPos.xz)) / Tile;\n"
		"float2 gx = ddx(uv);\n"
		"float2 gy = ddy(uv);\n"
		"[branch] if (wear > 0.0 && Peel + Cracks + Damage > 0.0)\n"
		"{\n"
		"	float4 t = Texture2DSampleGrad(WearNoise, WearNoiseSampler, uv, gx, gy);\n"
		"	float edge = 1.0 - saturate(Peel) * 0.75;\n"
		"	float3 Mask;\n"
		"	Mask.x = smoothstep(edge, edge + 0.03, t.r);\n"
		"	float crack = 1.0 - smoothstep(0.0, 0.012 + 0.018 * saturate(Cracks), abs(t.g * 2.0 - 1.0));\n"
		"	Mask.y = crack * step(1.0 - saturate(Cracks), t.b);\n"
		"	Mask.z = saturate(saturate(Damage) * (0.75 + 0.5 * t.a));\n"
		"	Mask *= wear;\n"
		"	float lum = dot(c, float3(0.3, 0.59, 0.11));\n"
		"	float3 under = lerp(lerp(c, lum.xxx, saturate(BareDesaturate)) * BareDarken, Bare, saturate(BareOverride));\n"
		"	c = lerp(c, under, Mask.x);\n"
		"	c *= 1.0 - 0.7 * Mask.y;\n"
		"	float grey = dot(c, float3(0.3, 0.59, 0.11));\n"
		"	c = lerp(c, grey.xxx, 0.5 * Mask.z) * (1.0 - 0.3 * Mask.z);\n"
		"	a = max(Mask.x * 0.6, Mask.z * 0.3);\n"
		"}\n"
		"return float4(c, a);\n");
}

namespace DreamCity::RoundWear
{
	UTexture2D* CreateNoise(UObject* Outer, const FName Name)
	{
		using namespace DreamCityRoundWearPrivate;
		// Each channel's features as the masters' noise had them before (cm across): the skin's patches 256 and a fleck of 26
		// through them; a crack's line 128; where cracks run 512; the damage's blotches 512.
		TArray<float> Peel;
		TArray<float> Crack;
		TArray<float> Runs;
		TArray<float> Damage;
		for (TArray<float>* Each : { &Peel, &Crack, &Runs, &Damage })
		{
			Each->SetNumUninitialized(Size * Size);
		}
		ParallelFor(Size, [&](const int32 Y)
		{
			for (int32 X = 0; X < Size; ++X)
			{
				const float U = (X + 0.5f) / Size;
				const float V = (Y + 0.5f) / Size;
				const int32 At = Y * Size + X;
				Peel[At] = Fractal(U, V, 8, 3, 11u) * 0.85f + Fractal(U, V, 80, 2, 23u) * 0.15f;
				Crack[At] = Fractal(U, V, 16, 4, 37u);
				Runs[At] = Fractal(U, V, 4, 1, 41u);
				Damage[At] = Fractal(U, V, 4, 2, 53u);
			}
		});
		for (TArray<float>* Each : { &Peel, &Runs, &Damage })
		{
			Spread(*Each);
		}
		// The crack's channel is not spread: its line is where it crosses 0, its scale only how wide the line is.
		float Widest = 0.0f;
		for (const float Value : Crack)
		{
			Widest = FMath::Max(Widest, FMath::Abs(Value));
		}
		TArray<uint8> Pixels;
		Pixels.SetNumUninitialized(Size * Size * 4);
		for (int32 At = 0; At < Size * Size; ++At)
		{
			Pixels[At * 4 + 0] = Byte(Runs[At] * 0.5f + 0.5f);
			Pixels[At * 4 + 1] = Byte(Crack[At] / FMath::Max(Widest, UE_SMALL_NUMBER) * 0.5f + 0.5f);
			Pixels[At * 4 + 2] = Byte(Peel[At] * 0.5f + 0.5f);
			Pixels[At * 4 + 3] = Byte(Damage[At] * 0.5f + 0.5f);
		}
		UTexture2D* Texture = NewObject<UTexture2D>(Outer, Name, RF_Public | RF_Standalone);
		Texture->Source.Init(Size, Size, 1, 1, TSF_BGRA8, Pixels.GetData());
		Texture->SRGB = false;
		Texture->CompressionSettings = TC_BC7;
		Texture->AddressX = TA_Wrap;
		Texture->AddressY = TA_Wrap;
		Texture->PostEditChange();
		return Texture;
	}

	FWorn Add(UMaterial& Material, const FExpressionInput& Colour, const FExpressionInput& Roughness, UMaterialParameterCollection& Parameters, UTexture& Noise)
	{
		const auto Make = [&Material](UClass* Class)
		{
			UMaterialExpression* Made = UMaterialEditingLibrary::CreateMaterialExpression(&Material, Class);
			Made->Desc = Tag;
			return Made;
		};
		const auto Scalar = [&Make](const FName Parameter, const float Default)
		{
			UMaterialExpressionScalarParameter* Expression = CastChecked<UMaterialExpressionScalarParameter>(Make(UMaterialExpressionScalarParameter::StaticClass()));
			Expression->ParameterName = Parameter;
			Expression->DefaultValue = Default;
			Expression->Group = TEXT("Round wear");
			return Expression;
		};
		const auto Round = [&Make, &Parameters](const FName Parameter)
		{
			UMaterialExpressionCollectionParameter* Expression = CastChecked<UMaterialExpressionCollectionParameter>(Make(UMaterialExpressionCollectionParameter::StaticClass()));
			Expression->Collection = &Parameters;
			Expression->ParameterName = Parameter;
			Expression->ParameterId = Parameters.GetParameterId(Parameter);
			return Expression;
		};
		UMaterialExpressionVectorParameter* Bare = CastChecked<UMaterialExpressionVectorParameter>(Make(UMaterialExpressionVectorParameter::StaticClass()));
		Bare->ParameterName = BareColour;
		Bare->DefaultValue = FLinearColor(0.42f, 0.40f, 0.37f);
		Bare->Group = TEXT("Round wear");
		UMaterialExpressionTextureObject* Read = CastChecked<UMaterialExpressionTextureObject>(Make(UMaterialExpressionTextureObject::StaticClass()));
		Read->Texture = &Noise;
		Read->SamplerType = SAMPLERTYPE_LinearColor;
		UMaterialExpressionConstant* TileSize = CastChecked<UMaterialExpressionConstant>(Make(UMaterialExpressionConstant::StaticClass()));
		TileSize->R = static_cast<float>(Tile);

		struct FInput
		{
			const TCHAR* Name;
			UMaterialExpression* Expression = nullptr;
			const FExpressionInput* Given = nullptr;
		};
		const FInput Inputs[] = {
			{ TEXT("Colour"), nullptr, &Colour },
			{ TEXT("Normal"), Make(UMaterialExpressionVertexNormalWS::StaticClass()) },
			{ TEXT("WorldPos"), Make(UMaterialExpressionWorldPosition::StaticClass()) },
			{ TEXT("Tile"), TileSize },
			{ TEXT("WearNoise"), Read },
			{ TEXT("Peel"), Round(DreamCity::RoundLook::Peel) },
			{ TEXT("Cracks"), Round(DreamCity::RoundLook::Cracks) },
			{ TEXT("Damage"), Round(DreamCity::RoundLook::Damage) },
			{ TEXT("RoundWear"), Scalar(Amount, 1.0f) },
			{ TEXT("RoundWearUp"), Scalar(FacingUp, 0.0f) },
			{ TEXT("BareDarken"), Scalar(BareDarken, 0.55f) },
			{ TEXT("BareDesaturate"), Scalar(BareDesaturate, 0.6f) },
			{ TEXT("Bare"), Bare },
			{ TEXT("BareOverride"), Scalar(BareOverride, 0.0f) },
		};
		UMaterialExpressionCustom* Wear = CastChecked<UMaterialExpressionCustom>(Make(UMaterialExpressionCustom::StaticClass()));
		Wear->Code = DreamCityRoundWearPrivate::WearCode;
		Wear->OutputType = CMOT_Float4;
		Wear->Description = TEXT("Round wear");
		Wear->Inputs.Reset();
		for (const FInput& Each : Inputs)
		{
			FCustomInput& Added = Wear->Inputs.AddDefaulted_GetRef();
			Added.InputName = Each.Name;
			if (Each.Given)
			{
				Added.Input = *Each.Given;
			}
			else
			{
				Added.Input.Connect(0, Each.Expression);
			}
		}
		UMaterialExpressionComponentMask* WornColour = CastChecked<UMaterialExpressionComponentMask>(Make(UMaterialExpressionComponentMask::StaticClass()));
		WornColour->R = WornColour->G = WornColour->B = true;
		WornColour->A = false;
		WornColour->Input.Connect(0, Wear);
		UMaterialExpressionCustom* WornRough = CastChecked<UMaterialExpressionCustom>(Make(UMaterialExpressionCustom::StaticClass()));
		WornRough->Code = TEXT("return lerp(Rough, 1.0, Worn.a);\n");
		WornRough->OutputType = CMOT_Float1;
		WornRough->Description = TEXT("Round wear roughness");
		WornRough->Inputs.Reset();
		FCustomInput& Rough = WornRough->Inputs.AddDefaulted_GetRef();
		Rough.InputName = TEXT("Rough");
		Rough.Input = Roughness;
		FCustomInput& Worn = WornRough->Inputs.AddDefaulted_GetRef();
		Worn.InputName = TEXT("Worn");
		Worn.Input.Connect(0, Wear);
		return { WornColour, WornRough };
	}

	bool AddToMaster(UMaterial& Material)
	{
		UMaterialEditorOnlyData* Data = Material.GetEditorOnlyData();
		UMaterialParameterCollection* Parameters = LoadObject<UMaterialParameterCollection>(nullptr, DreamCity::Night::CollectionPath);
		UTexture* Noise = LoadObject<UTexture>(nullptr, *FString::Printf(TEXT("%s.%s"), NoisePath, *FPackageName::GetShortName(NoisePath)));
		if (!Data || !Data->BaseColor.Expression || !Parameters || !Noise)
		{
			return false;
		}
		for (const UMaterialExpression* Each : Material.GetExpressions())
		{
			if (Each && Each->Desc == Tag)
			{
				return false;
			}
		}
		FExpressionInput Roughness;
		if (Data->Roughness.Expression)
		{
			Roughness = Data->Roughness;
		}
		else
		{
			UMaterialExpressionConstant* Constant = CastChecked<UMaterialExpressionConstant>(UMaterialEditingLibrary::CreateMaterialExpression(&Material, UMaterialExpressionConstant::StaticClass()));
			Constant->Desc = Tag;
			Constant->R = Data->Roughness.UseConstant ? Data->Roughness.Constant : 0.5f;
			Roughness.Connect(0, Constant);
		}
		const FWorn Worn = Add(Material, Data->BaseColor, Roughness, *Parameters, *Noise);
		Data->BaseColor.Connect(0, Worn.Colour);
		Data->Roughness.Connect(0, Worn.Roughness);
		return true;
	}
}
