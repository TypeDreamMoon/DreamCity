// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityFarQuality.h"

#include "DreamCityFarLights.h"
#include "DreamCityGrammarVM.h"
#include "DreamCityNight.h"

namespace DreamCityFarQualityPrivate
{
	/** A 32-bit integer hash (PCG's), as the far facades' and the materials' code have it. */
	uint32 LitePcg(const uint32 Value)
	{
		const uint32 State = Value * 747796405u + 2891336453u;
		const uint32 Word = ((State >> ((State >> 28u) + 4u)) ^ State) * 277803737u;
		return (Word >> 22u) ^ Word;
	}
}

namespace DreamCity::Far
{
	int32 QualityOfViewDistance(const int32 ViewDistance)
	{
		return ViewDistance <= 1 ? Quality::Light : ViewDistance == 2 ? Quality::Full : Quality::Graded;
	}

	int32 QualityOf(const int32 Game, const int32 Project, const int32 ViewDistance, const int32 Most)
	{
		const int32 Chosen = Game > Auto ? Game : Project > Auto ? Project : QualityOfViewDistance(ViewDistance);
		return FMath::Clamp(FMath::Min(Chosen, Most), static_cast<int32>(Quality::Off), static_cast<int32>(Quality::Most));
	}

	uint32 LightKindsAt(const int32 Quality)
	{
		if (Quality <= Quality::Off)
		{
			return 0u;
		}
		if (Quality == Quality::Light)
		{
			return (1u << static_cast<uint32>(EFarLightKind::Lamp)) | (1u << static_cast<uint32>(EFarLightKind::Aviation));
		}
		return (1u << FarLightKinds) - 1u;
	}

	FVector3f LiteWindowLight(const float Use, const float Hours, const float Random, const int32 Face, const int32 Bay, const int32 Row, const float Rise)
	{
		namespace Windows = DreamCity::Windows;
		float Of = Use < 0.5f ? Windows::Home : Use;
		Of = Hours > 0.25f && Rise < Windows::ShopFront ? Windows::Shop : Of;
		const uint32 Building = static_cast<uint32>(Random * 16777216.0f);
		const uint32 Hash = DreamCityFarQualityPrivate::LitePcg(Building ^ (static_cast<uint32>(Face) * 2654435769u) ^ (static_cast<uint32>(Bay) * 2246822519u)
			^ (static_cast<uint32>(Row) * 3266489917u));
		const float Own = Of >= 1.5f && Of < 2.5f && Hours >= 1.0f ? Hours : static_cast<float>(Hash >> 8) / 16777216.0f;
		return FVector3f(Of, Random, Own);
	}

	FString LiteWindowsCode()
	{
		// Its face the side its pixel lies on (none on its top), how far along it from its left corner, cm; each window the middle
		// of its bay and of its storey, where the bands darken its wall.
		FString Code = FString::Printf(TEXT(
			"if (Storey < 1.0 || Night <= 0.0) { return float3(0.0, 0.0, 0.0); }\n"
			"float2 lwSide = abs(Local.xy) / 50.0;\n"
			"if (max(lwSide.x, lwSide.y) < 0.999) { return float3(0.0, 0.0, 0.0); }\n"
			"uint lwFace = 0u;\n"
			"float lwU = 0.0;\n"
			"if (lwSide.x >= lwSide.y) { lwFace = Local.x > 0.0 ? 0u : 1u; lwU = (Local.y / 50.0 + 1.0) * HalfY; }\n"
			"else { lwFace = Local.y > 0.0 ? 2u : 3u; lwU = (Local.x / 50.0 + 1.0) * HalfX; }\n"
			"float lwRise = Local.z * Height / 100.0;\n"
			"float lwRow = floor(lwRise / Storey);\n"
			"float lwV = frac(lwRise / Storey);\n"
			"float lwBay = floor(lwU / %.9g);\n"
			"float lwH = frac(lwU / %.9g);\n"
			"float lwMask = step(0.2, lwH) * step(lwH, 0.8) * step(0.25, lwV) * step(lwV, 0.75);\n"
			"if (lwMask <= 0.0) { return float3(0.0, 0.0, 0.0); }\n"
			"float Rise = lwRise + RiseBase;\n"
			"float lwUse = Use < 0.5 ? %.9g : Use;\n"
			"lwUse = Hours > 0.25 && Rise < %.9g ? %.9g : lwUse;\n"
			// The window's own random, as LiteWindowLight.
			"uint lwV0 = ((uint)(Random * 16777216.0)) ^ (lwFace * 2654435769u) ^ (asuint((int)lwBay) * 2246822519u) ^ ((uint)lwRow * 3266489917u);\n"
			"uint lwS = lwV0 * 747796405u + 2891336453u;\n"
			"uint lwW = ((lwS >> ((lwS >> 28u) + 4u)) ^ lwS) * 277803737u;\n"
			"uint lwHash = (lwW >> 22u) ^ lwW;\n"
			"float lwOwn = lwUse >= 1.5 && lwUse < 2.5 && Hours >= 1.0 ? Hours : (float)(lwHash >> 8u) / 16777216.0;\n"
			"float3 Light = float3(lwUse, Random, lwOwn);\n"),
			LiteBay, LiteBay, DreamCity::Windows::Home, DreamCity::Windows::ShopFront, DreamCity::Windows::Shop);
		Code += DreamCity::Night::WindowLitCode();
		Code += TEXT("float3 NightColour = float3(1.0, 1.0, 1.0);\n");
		Code += DreamCity::Night::WindowColourCode();
		// As DreamCity::Night::GlowOf a window.
		Code += TEXT(
			"float lwGlow = Light.x >= 1.5 && Light.x < 2.5 ? ShopGlow : WindowGlow;\n"
			"return WindowColour * (Night * max(WindowLit, 0.0) * lwGlow * Glow * lwMask);\n");
		return Code;
	}
}
