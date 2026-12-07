// Copyright DreamMoon. All Rights Reserved.

#include "KitMeshes/DreamCityKitMaterials.h"

#include "DreamCityLife.h"
#include "DreamCityNight.h"
#include "DreamCityRoundLook.h"
#include "DreamCityTrails.h"
#include "DreamCityTrailsShaders.h"
#include "DreamCityWeather.h"
#include "DreamCityVehicleLook.h"
#include "DreamCityBuildings.h"
#include "DreamCityDecals.h"
#include "DreamCityWords.h"
#include "DreamCityFarComponent.h"
#include "DreamCityFarFacades.h"
#include "DreamCityFarLights.h"
#include "DreamCityFarTraffic.h"
#include "DreamCityGrammarVM.h"
#include "MaterialEditingLibrary.h"
#include "Misc/PackageName.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionAdd.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialExpressionCameraPositionWS.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionConstant2Vector.h"
#include "Materials/MaterialExpressionConstant3Vector.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionDesaturation.h"
#include "Materials/MaterialExpressionDistance.h"
#include "Materials/MaterialExpressionDivide.h"
#include "Materials/MaterialExpressionFunctionInput.h"
#include "Materials/MaterialExpressionFunctionOutput.h"
#include "Materials/MaterialExpressionMaterialFunctionCall.h"
#include "Materials/MaterialExpressionIf.h"
#include "Materials/MaterialExpressionLinearInterpolate.h"
#include "Materials/MaterialExpressionLocalPosition.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionNoise.h"
#include "Materials/MaterialExpressionParticleColor.h"
#include "Materials/MaterialExpressionParticleRandom.h"
#include "Materials/MaterialExpressionPerInstanceCustomData.h"
#include "Materials/MaterialExpressionPerInstanceRandom.h"
#include "Materials/MaterialExpressionSaturate.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionStaticBool.h"
#include "Materials/MaterialExpressionStaticBoolParameter.h"
#include "Materials/MaterialExpressionStaticSwitch.h"
#include "Materials/MaterialExpressionStaticSwitchParameter.h"
#include "Materials/MaterialExpressionSubtract.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureObject.h"
#include "Materials/MaterialExpressionTextureObjectParameter.h"
#include "Materials/MaterialExpressionTextureSampleParameter2D.h"
#include "Materials/MaterialExpressionThinTranslucentMaterialOutput.h"
#include "Materials/MaterialExpressionTime.h"
#include "Materials/MaterialExpressionTransform.h"
#include "Materials/MaterialExpressionTransformPosition.h"
#include "Materials/MaterialExpressionTruncateLWC.h"
#include "Materials/MaterialExpressionViewProperty.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionVertexColor.h"
#include "Materials/MaterialExpressionVertexInterpolator.h"
#include "Materials/MaterialExpressionVertexNormalWS.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Materials/MaterialFunction.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Materials/MaterialParameterCollection.h"
#include "DreamCityWalkBake.h"
#include "Engine/Texture2D.h"

namespace DreamCity::KitMeshes
{
	namespace
	{
		FSurfaceLook Look(const FColor& Colour, const float Roughness, const float Metallic = 0.0f, const float InstanceVariation = 0.0f, const float WorldVariation = 0.0f, const float Grain = 0.0f)
		{
			FSurfaceLook Out;
			Out.Colour = Colour;
			Out.Roughness = Roughness;
			Out.Metallic = Metallic;
			Out.InstanceVariation = InstanceVariation;
			Out.WorldVariation = WorldVariation;
			Out.Grain = Grain;
			return Out;
		}

		const FName BaseColorName(TEXT("BaseColor"));
		const FName RoughnessName(TEXT("Roughness"));
		const FName MetallicName(TEXT("Metallic"));
		const FName SpecularName(TEXT("Specular"));
		const FName InstanceVariationName(TEXT("InstanceVariation"));
		const FName WorldVariationName(TEXT("WorldVariation"));
		const FName GrainName(TEXT("Grain"));
		const FName EmissiveName(TEXT("Emissive"));
		const FName NightGlowName(TEXT("NightGlow"));
		const FName NightShareName(TEXT("NightShare"));
		const FName NightColourName(TEXT("NightColour"));
		const FName NightGroupName(TEXT("NightGroup"));
		const FName NightTintName(TEXT("NightTint"));
		const FName InkName(TEXT("Ink"));
		const FName GrimyName(TEXT("Grimy"));
		const FName GrimeHeightName(TEXT("GrimeHeight"));
		const FName LedgeDustName(TEXT("LedgeDust"));
		const FName DirtColourName(TEXT("DirtColour"));
		const FName WeatheredName(TEXT("Weathered"));
		const FName RoundWearName(TEXT("RoundWear"));
		const FName BareColourName(TEXT("BareColour"));

		// How much of a piece's grime shows at a point (FDreamCityInstanceGroup::Grimes): none where it has none; else all of it
		// at its foot, up to a fifth of GrimeHeight over the ground it stands on, then fading smoothly out by GrimeHeight --
		// higher here and lower there over the world -- a little blotted, and dust on what faces up, ledges and sills, in blots over the world. Rel is the point from
		// the instance's origin, Rise how high that stands over its ground.
		const TCHAR* const GrimeMask = TEXT(
			"if (Grime <= 0.0) { return 0.0; }\n"
			"float h = Rel.z + Rise;\n"
			"float reach = max(GrimeHeight * (1.0 + 0.3 * Patch), 1.0);\n"
			"float foot = 1.0 - smoothstep(0.2 * reach, reach, h);\n"
			"float up = saturate(Normal.z);\n"
			"float ledge = up * up * up * LedgeDust;\n"
			"return saturate(Grime * Grimy) * saturate(foot * (0.85 + 0.15 * Blot) + ledge * (0.65 + 0.35 * Blot));\n");

		// How worn a surface is in this round (MPC_DreamCity's RoundPeel, RoundCracks and RoundDamage; DreamCityRoundLook.h), as
		// x its skin peeled off to what lies under it, in patches fixed over the world that spread as Peel grows; y a crack, a
		// thin line where noise over the world crosses zero, more of them as Cracks grows; z the damage over it all. RoundWear,
		// the material's, says how much of it it takes: none for what no round wears, glass and screens.
		const TCHAR* const RoundWearMask = TEXT(
			"float3 Mask = 0.0;\n"
			"float wear = saturate(RoundWear);\n"
			"if (wear > 0.0 && Peel + Cracks + Damage > 0.0)\n"
			"{\n"
			"	float p = (PeelNoise * 0.85 + PeelFine * 0.15) * 0.5 + 0.5;\n"
			"	float edge = 1.0 - saturate(Peel) * 0.75;\n"
			"	Mask.x = smoothstep(edge, edge + 0.03, p);\n"
			"	float crack = 1.0 - smoothstep(0.0, 0.012 + 0.018 * saturate(Cracks), abs(CrackNoise));\n"
			"	Mask.y = crack * step(1.0 - saturate(Cracks), CrackGate * 0.5 + 0.5);\n"
			"	Mask.z = saturate(Damage);\n"
			"	Mask *= wear;\n"
			"}\n");

		// How lit a piece is at night, as Night darkens: lit or not at random by its instance -- a grammar's polygon by the
		// random its corners carry in their colour's alpha, an instanced piece's colour white -- Share of them lit, and where
		// not all are, each a little brighter or dimmer than the next.
		const TCHAR* const NightLit = TEXT(
			"if (WindowLit >= 0.0) { return Night * WindowLit; }\n"
			"float r = frac(Random + Shade);\n"
			"if (r >= Share) { return 0.0; }\n"
			"return Night * (Share < 1.0 ? 0.6 + 0.8 * frac(r * 7.31) : 1.0);\n");

		// How much snow lies on a point that faces Up as the collection's Snow says (DreamCity::Weather): on what faces up, the
		// flatter the sooner -- none steeper than about 52 degrees -- in drifts over the world, sooner by Foot; none at all while
		// Snow is 0. It comes on slowly enough to be seen all the way: flat ground takes its first patches at about 0.06 and is
		// white all over at about 0.65, a roof at 45 degrees mostly covered only at 1. The ground's decals and paint take it from
		// the weather's function as it lies on flat ground, so they are gone just where the snow lies over them.
		const TCHAR* const SnowCover = TEXT(
			"float snowAt = 0.3 + (1.0 - Up) * 2.6 - 0.22 * Drift - Foot;\n"
			"float snow = saturate((saturate(Snow) * 1.3 - max(snowAt, 0.05)) * 3.0);\n");

		// How the weather lies on a point, x wet, y snow, z a film of water: none of it while the collection's weather is 0. Wet
		// as far as it is open to the sky -- all of what faces up, half of a wall, none of what faces down; snow as SnowCover says,
		// sooner by SnowFoot at the foot of a piece that carries how high it stands (Rise, its custom data 4: very low for one
		// that does not); a film of water on what faces up, in sheets over the world. Water stands, wet and as smooth as a film,
		// where what faces up lies as low as PuddleMask says -- 0, as nothing says, never; 1, the first to fill -- once Puddles
		// has risen past 1 - PuddleMask, filling in over a tenth of it. Weathered is how much of it a surface takes: water none.
		const FString WeatherMask = FString(TEXT(
			"float Up = saturate(Normal.z);\n"
			"float wet = saturate(Wetness) * Weathered * saturate(0.5 + 0.5 * Normal.z);\n"
			"float Foot = Rise > -50000.0 ? SnowFoot * saturate(1.0 - (Rel.z + Rise) / 60.0) : 0.0;\n"))
			+ SnowCover + TEXT(
			"float level = smoothstep(0.75, 0.98, Up);\n"
			"float film = wet * level * (0.55 + 0.45 * Sheet);\n"
			"float pool = saturate((saturate(Puddles) - 1.0 + PuddleMask) * 10.0) * Weathered * level;\n"
			"return float3(max(wet, pool), snow * Weathered, max(film, pool));\n");

		// A word of a city's atlas (CreateWordsFunction): none of its own -- the material's default, a few texels -- or no cell,
		// as it is drawn without words; else the distance read in its cell, half a texel of the mip it is read at in from the
		// cell's edges, its glyphs inside its 0.5, their edge a pixel wide -- read at a coarser mip than the atlas's own, the
		// edge moved out by Bolden of a texel of that mip less one of its own, MostBolden of its own at most
		// (DreamCity::Words::Bolden), so a stroke thinner than a texel there is not lost to the mip's mean. The mip by the finer
		// of the pixel's two sides: a face seen edge on is read finely along it, and is not made a smear of light.
		const FString WordsCode = FString::Printf(TEXT(
			"uint w = 0;\n"
			"uint h = 0;\n"
			"Atlas.GetDimensions(w, h);\n"
			"if (w <= 8 || Size.x <= 0.0 || Size.y <= 0.0)\n"
			"{\n"
			"    return Solid;\n"
			"}\n"
			"float2 texels = float2(w, h);\n"
			"float2 uv = Origin + Local * Size;\n"
			"float2 gx = ddx(uv);\n"
			"float2 gy = ddy(uv);\n"
			"float level = max(log2(max(max(length(gx * texels), length(gy * texels)), 1e-6)), 0.0);\n"
			"float2 inset = min(0.5 * exp2(level) / texels, 0.5 * Size);\n"
			"float2 at = clamp(uv, Origin + inset, Origin + Size - inset);\n"
			"float d = Texture2DSampleGrad(Atlas, AtlasSampler, at, gx, gy).r;\n"
			"float edge = max(fwidth(d), 1e-4) * 0.5;\n"
			"float across = max(log2(max(min(length(gx * texels), length(gy * texels)), 1e-6)), 0.0);\n"
			"float cut = 0.5 - min(max(Bolden, 0.0) * (exp2(across) - 1.0), %.1f) / %.1f;\n"
			"float inside = all(Local >= 0.0) && all(Local <= 1.0) ? 1.0 : 0.0;\n"
			"return inside * smoothstep(cut - edge, cut + edge, d);\n"), DreamCity::Words::MostBolden, 2.0f * DreamCity::Words::Spread);

		/** How a city's atlas of words is read (DreamCity::Words::bAtlasBC4): as BC4 is, or as G8 kept linear. */
		EMaterialSamplerType WordsSampler()
		{
			return DreamCity::Words::bAtlasBC4 ? SAMPLERTYPE_Alpha : SAMPLERTYPE_LinearGrayscale;
		}

		/** A call of the weather's function (CreateWeatherFunction) in a material. */
		UMaterialExpressionMaterialFunctionCall* CallWeather(UMaterial* Material, UMaterialFunction* Weather)
		{
			UMaterialExpressionMaterialFunctionCall* Call = CastChecked<UMaterialExpressionMaterialFunctionCall>(
				UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionMaterialFunctionCall::StaticClass()));
			Call->SetMaterialFunction(Weather);
			return Call;
		}

		/** Which of a function call's outputs is the one named Output; it has one. */
		int32 OutputOf(const UMaterialExpressionMaterialFunctionCall* Call, const FName Output)
		{
			const int32 Index = Call->FunctionOutputs.IndexOfByPredicate([Output](const FFunctionExpressionOutput& Each)
			{
				return Each.ExpressionOutput && Each.ExpressionOutput->OutputName == Output;
			});
			check(Index != INDEX_NONE);
			return Index;
		}

		/** Feeds a custom expression's input named Name from a function call's output named Output. */
		void FeedFrom(UMaterialExpressionCustom* To, const FName Name, UMaterialExpressionMaterialFunctionCall* Call, const FName Output)
		{
			FCustomInput& Added = To->Inputs.AddDefaulted_GetRef();
			Added.InputName = Name;
			Added.Input.Connect(OutputOf(Call, Output), Call);
		}

		// A roof's tiles, as FRoofLook says them.
		const FName TileWidthName(TEXT("TileWidth"));
		const FName CourseName(TEXT("Course"));
		const FName WavesName(TEXT("Waves"));
		const FName WaveDepthName(TEXT("WaveDepth"));
		const FName CourseLiftName(TEXT("CourseLift"));
		const FName JointName(TEXT("Joint"));
		const FName StaggerName(TEXT("Stagger"));
		const FName TroughShadeName(TEXT("TroughShade"));
		const FName LapShadeName(TEXT("LapShade"));
		const FName JointShadeName(TEXT("JointShade"));
		const FName TileVariationName(TEXT("TileVariation"));

		// Where on a roof a point lies, from its texture coordinate as a kit piece's top has it -- a metre to a unit, u
		// along the eaves and v down the slope: x along the eaves, shifted half a tile on every other course when
		// staggered, t up its course, 0 at its lower edge. Each pattern fades as it grows finer than a few pixels -- the
		// waves, the courses, the tiles -- so a roof far off is its colour, not moire.
		const TCHAR* const RoofPlace = TEXT(
			"float2 p = UV * float2(100.0, -100.0);\n"
			"float2 w = fwidth(p);\n"
			"float waveFade = Waves > 0.0 ? saturate(1.5 - 4.0 * w.x * Waves / TileWidth) : 0.0;\n"
			"float courseFade = saturate(1.5 - 4.0 * w.y / Course);\n"
			"float tileFade = saturate(1.5 - 4.0 * w.x / TileWidth);\n"
			"float row = floor(p.y / Course);\n"
			"float x = p.x + Stagger * fmod(abs(row), 2.0) * 0.5 * TileWidth;\n"
			"float t = frac(p.y / Course);\n");

		// How bright the tiles leave a point: lighter on a wave's crest and darker in its trough, darker in the lap under
		// the next course and in a joint, each tile a little brighter or darker than the next -- the waves and the laps
		// about their mean, so a roof as it fades keeps its brightness.
		const TCHAR* const RoofShade = TEXT(
			"float shade = 1.0;\n"
			"if (Waves > 0.0) { shade *= 1.0 + waveFade * TroughShade * 0.5 * cos(6.2831853 * Waves * x / TileWidth); }\n"
			"shade *= 1.0 - courseFade * LapShade * (smoothstep(0.7, 1.0, t) - 0.15);\n"
			"if (Joint > 0.0) { float j = abs(frac(x / TileWidth + 0.5) - 0.5) * TileWidth; shade *= 1.0 - tileFade * JointShade * (1.0 - smoothstep(0.0, Joint, j)); }\n"
			"float h = frac(sin(dot(float2(floor(x / TileWidth), row), float2(12.9898, 78.233))) * 43758.5453);\n"
			"return shade * (1.0 + tileFade * TileVariation * (h * 2.0 - 1.0));\n");

		// The normal of the tiles' surface, in tangent space, X along the eaves and Y up the texture -- up the slope:
		// each wave's slope across it, and each course falling from its lower edge to the next, so leaning up the slope.
		const TCHAR* const RoofNormal = TEXT(
			"float dx = 0.0;\n"
			"if (Waves > 0.0) { float k = 6.2831853 * Waves / TileWidth; dx = -waveFade * WaveDepth * k * sin(k * x); }\n"
			"float dy = courseFade * CourseLift / Course;\n"
			"return normalize(float3(-dx, dy, 1.0));\n");

		// The season (CreateSeasonFunction): a static switch for a plant's colour and one for the fallen leaves, and what a plant
		// follows the season by (FSeasonLook), as the masters and their instances name them.
		const FName SeasonalName(TEXT("Seasonal"));
		const FName LitteredName(TEXT("Littered"));
		const FName ShownByShopName(TEXT("ShownByShop"));
		const FName SeasonedName(TEXT("Seasoned"));
		const FName SpringTintName(TEXT("SpringTint"));
		const FName SummerTintName(TEXT("SummerTint"));
		const FName AutumnTintName(TEXT("AutumnTint"));
		const FName WinterTintName(TEXT("WinterTint"));
		const FName SpringLeavesName(TEXT("SpringLeaves"));
		const FName SummerLeavesName(TEXT("SummerLeaves"));
		const FName AutumnLeavesName(TEXT("AutumnLeaves"));
		const FName WinterLeavesName(TEXT("WinterLeaves"));
		const FName SeasonShiftName(TEXT("SeasonShift"));
		const FName SeasonSpreadName(TEXT("SeasonSpread"));
		const FName ClumpSpreadName(TEXT("ClumpSpread"));
		const FName ClumpSizeName(TEXT("ClumpSize"));
		const FName LitterAmountName(TEXT("LitterAmount"));
		const FName LitterFootName(TEXT("LitterFoot"));
		const FName GutterName(TEXT("Gutter"));
		const FName LitterTintName(TEXT("LitterTint"));
		// And the trodden ground's (DreamCity::Trails): the leaves pushed aside, a lawn pressed, and how far, how many and how soon
		// they spring back.
		const FName TroddenName(TEXT("Trodden"));
		const FName TrampledName(TEXT("Trampled"));
		const FName PushDistanceName(TEXT("PushDistance"));
		const FName PileUpName(TEXT("PileUp"));
		const FName LeafRecoverName(TEXT("LeafRecover"));
		const FName TrampleDarkenName(TEXT("TrampleDarken"));
		const FName TrampleRecoverName(TEXT("TrampleRecover"));

		// The season at a point, 0 to 4: the collection's, the kind's Shift, a piece's random times Spread -- an instanced
		// piece's own, one of none counted as the middle -- and a clump's noise, -1 to 1, times half ClumpSpread.
		const TCHAR* const SeasonAt = TEXT(
			"float r = Random > 0.0 ? Random : 0.5;\n"
			"float s = Season + Shift + Spread * (r - 0.5) + ClumpSpread * 0.5 * Clump;\n"
			"return s - 4.0 * floor(s * 0.25);\n");

		// The four seasons' weights at S, 0 to 4: each 1 over the middle half of its season -- within a quarter of a season of
		// its whole number, exactly, every other 0 -- and turning smoothly into the next over the rest, together 1.
		const TCHAR* const SeasonWeights = TEXT(
			"float k = floor(S);\n"
			"float t = smoothstep(0.25, 0.75, S - k);\n"
			"float a = fmod(k, 4.0);\n"
			"float b = fmod(k + 1.0, 4.0);\n"
			"float4 w = float4(a < 0.5 ? 1.0 : 0.0, abs(a - 1.0) < 0.5 ? 1.0 : 0.0, abs(a - 2.0) < 0.5 ? 1.0 : 0.0, a > 2.5 ? 1.0 : 0.0) * (1.0 - t)\n"
			"    + float4(b < 0.5 ? 1.0 : 0.0, abs(b - 1.0) < 0.5 ? 1.0 : 0.0, abs(b - 2.0) < 0.5 ? 1.0 : 0.0, b > 2.5 ? 1.0 : 0.0) * t;\n");

		// A plant at its season S: its tint, the seasons' weighed together, and how many of its leaves it keeps.
		const FString SeasonProfile = FString(SeasonWeights) + TEXT(
			"float3 tint = w.x * SpringTint + w.y * SummerTint + w.z * AutumnTint + w.w * WinterTint;\n"
			"return float4(tint, dot(w, float4(SpringLeaves, SummerLeaves, AutumnLeaves, WinterLeaves)));\n");

		// A leaf kept or fallen: where a clump's noise, -1 to 1, lies under as many of the leaves as Keep says.
		const TCHAR* const LeafFall = TEXT(
			"return saturate(Fall * 0.5 + 0.5) <= Keep ? Mask : 0.0;\n");

		// The fallen leaves themselves, the same code where the ground draws them (LitterCover) and where a stirred leaf's material does
		// (CreateLeafMaster), so a leaf come down from the air lies as the ground's own. LeafBrowns: the browns, and their mean.
		// LeafPatches: round p, a point's world position, cm, the patches a metre or two across -- dens, how thick, and tint,
		// darker and cooler or lighter and warmer. LeafEdge: in a leaf's own frame m -- its length along x, of its half length,
		// the tip at 1, the stalk out to -1.25 -- with len its half length and px a pixel in one unit, and its randoms g, 0 to
		// 1: how much of the pixel the leaf covers, pointed at the tip, fuller toward its stalk. LeafColour: one of the browns,
		// as often as each, a little lighter or darker, its rib darker, times tint.
		const TCHAR* const LeafBrowns = TEXT(
			"float3 rust = float3(0.1595, 0.0887, 0.0513);\n"
			"float3 ochre = float3(0.2542, 0.1779, 0.0802);\n"
			"float3 umber = float3(0.1119, 0.0762, 0.0452);\n"
			"float3 sere = float3(0.2346, 0.1980, 0.1221);\n"
			"float3 ember = float3(0.2540, 0.1170, 0.0510);\n"
			"float3 gold = float3(0.3410, 0.2540, 0.0650);\n"
			"float3 mean = 0.18 * rust + 0.18 * ochre + 0.16 * umber + 0.16 * sere + 0.18 * ember + 0.14 * gold;\n");
		const TCHAR* const LeafPatches = TEXT(
			"float field[3];\n"
			"[unroll] for (int o = 0; o < 3; ++o)\n"
			"{\n"
			"    float2 x = p / (o == 0 ? 170.0 : (o == 1 ? 65.0 : 260.0)) + float2(17.3, 5.9) * o;\n"
			"    float2 i = floor(x);\n"
			"    float2 f = x - i;\n"
			"    f = f * f * (3.0 - 2.0 * f);\n"
			"    float corner[4];\n"
			"    [unroll] for (int c4 = 0; c4 < 4; ++c4)\n"
			"    {\n"
			"        uint3 v = asuint(int3(int2(i + float2(c4 & 1, c4 >> 1)) + 1048576, 31 + o));\n"
			"        v = v * 1664525u + 1013904223u;\n"
			"        v.x += v.y * v.z; v.y += v.z * v.x; v.z += v.x * v.y; v ^= v >> 16u;\n"
			"        v.x += v.y * v.z;\n"
			"        corner[c4] = float(v.x & 0xFFFFFFu) / 16777216.0;\n"
			"    }\n"
			"    field[o] = lerp(lerp(corner[0], corner[1], f.x), lerp(corner[2], corner[3], f.x), f.y);\n"
			"}\n"
			"float dens = lerp(0.4, 1.0, smoothstep(0.25, 0.75, 0.65 * field[0] + 0.35 * field[1]));\n"
			"float3 tint = lerp(float3(0.78, 0.8, 0.86), float3(1.15, 1.05, 0.88), smoothstep(0.2, 0.8, field[2]));\n");
		const TCHAR* const LeafEdge = TEXT(
			"m.y /= 1.0 - 0.22 * clamp(m.x, -1.0, 1.0);\n"
			"float w = 0.38 + 0.12 * g.z;\n"
			"float r = (1.0 + w * w) / (2.0 * w);\n"
			"float blade = max(length(m - float2(0.0, w - r)), length(m - float2(0.0, r - w))) - r;\n"
			"float stalk = max(abs(m.y) - 0.035, max(-1.25 - m.x, m.x + 0.95));\n"
			"float edge = saturate(0.5 - min(blade, stalk) * len / px);\n");
		const TCHAR* const LeafColour = TEXT(
			"float pick = frac(g.y * 13.7 + g.z * 7.3);\n"
			"float3 c = pick < 0.18 ? rust : (pick < 0.36 ? ochre : (pick < 0.52 ? umber : (pick < 0.68 ? sere : (pick < 0.86 ? ember : gold))));\n"
			"float rib = 1.0 - 0.2 * saturate(1.0 - abs(m.y) * len / max(px * 1.5, 0.02)) * step(-1.0, m.x) * step(m.x, 0.85);\n"
			"c *= tint * (0.88 + 0.24 * frac(g.x * 29.1)) * rib;\n");

		// The fallen leaves on a point, as many as the collection's Litter times Amount and Mask, as snow lies (SnowCover): on what
		// faces up, the flatter the sooner, in patches over the world, sooner by Foot at the foot of a piece that carries how high
		// it stands (Rise, Rel); none at all while Litter is 0. On a road -- a Gutter of cm -- only along its kerbs, as its second
		// texture coordinates say how far one is (DreamCity::KerbUV), the nearer the sooner, gone a little beyond the gutter; a
		// third as many anywhere where they say nothing of kerbs. Near, leaves: three grids turned from each other, cells of 16, 12
		// and 9 cm, each cell holding a leaf once its random is under the cover -- pointed at the tip, fuller toward its stalk, a
		// darker rib along it, turned every way, set anywhere in its cell, a little larger where they lie thick -- each of the
		// street kit's browns (Rust, Ochre, Umber, Sere) or a fallen crown's ember or gold, a little lighter or darker; their
		// edges as sharp as a pixel, a cell's neighbours' leaves drawn over it where they reach. Over them, patches a metre or two
		// across, thicker and thinner (a leaf there or not), darker and cooler or lighter and warmer (every leaf there tinted):
		// near and far alike, far off as many as the leaves there cover on the whole, in their mean colour as each is picked,
		// so the leaves and the patches meet with no line between them. Out comes the leaves' colour and how much of the point
		// they cover.
		const FString LitterCover = FString(TEXT(
			"float Up = saturate(Normal.z);\n"
			"float foot = Rise > -50000.0 ? Foot * saturate(1.0 - (Rel.z + Rise) / 60.0) : 0.0;\n"
			"float kerb = 1.0;\n"
			"if (Gutter > 0.0)\n"
			"{\n"
			"    float toKerb = Kerb.x < 0.0 && Kerb.y < 0.0 ? min(-Kerb.x, -Kerb.y) - 1.0 : -1.0;\n"
			"    kerb = toKerb < 0.0 ? 0.35 : 1.0 - smoothstep(Gutter * 0.6, Gutter * 1.2, toKerb);\n"
			"    foot = max(foot, toKerb < 0.0 ? 0.0 : 0.3 * saturate(1.0 - toKerb / Gutter));\n"
			"}\n"
			"float at = 0.25 + (1.0 - Up) * 3.0 - 0.25 * Patch - foot;\n"
			"float cover = saturate((saturate(Litter) * Amount * kerb * Mask * 1.25 - max(at, 0.05)) * 3.0);\n"
			// Trodden on (DreamCity::Trails): pushed off the path, piled up along it, their pattern moved the way it was trodden,
			// as freshly as it was -- nothing changed where it was not.
			"float fresh = DreamCityTrailsFresh(TrailAge, TrailWeight, LeafRecover);\n"
			"cover = DreamCityTrailsTroddenCover(cover, fresh, PileUp);\n"))
			+ LeafBrowns + TEXT(
			"if (cover <= 0.0) { return float4(mean, 0.0); }\n"
			"float2 p = Pos.xy - TrailDirection * (fresh * PushDistance);\n"
			"float fw = max(length(ddx(p)), length(ddy(p)));\n"
			"float fine = saturate(2.0 - fw / 2.5);\n")
			+ LeafPatches + TEXT(
			"float3 colour = mean * tint;\n"
			"float alpha = 0.0;\n"
			"if (fine > 0.0)\n"
			"{\n"
			"    [unroll] for (int layer = 0; layer < 3; ++layer)\n"
			"    {\n"
			"        float size = layer == 0 ? 16.0 : (layer == 1 ? 12.0 : 9.0);\n"
			"        float k = layer == 0 ? 1.0 : (layer == 1 ? 0.85 : 0.7);\n"
			"        float turn = 2.39996 * layer;\n"
			"        float ct = cos(turn), st = sin(turn);\n"
			"        float2 q = float2(ct * p.x - st * p.y, st * p.x + ct * p.y) / size + float2(0.37, 0.61) * layer;\n"
			"        float px = max(fw / size, 1e-4);\n"
			"        float2 base = floor(q - 0.5);\n"
			"        [unroll] for (int n = 0; n < 4; ++n)\n"
			"        {\n"
			"            float2 cell = base + float2(n & 1, n >> 1);\n"
			"            uint3 v = asuint(int3(int2(cell) + 1048576, layer * 2 + 7));\n"
			"            v = v * 1664525u + 1013904223u;\n"
			"            v.x += v.y * v.z; v.y += v.z * v.x; v.z += v.x * v.y; v ^= v >> 16u;\n"
			"            v.x += v.y * v.z; v.y += v.z * v.x; v.z += v.x * v.y;\n"
			"            float3 h = float3(v & 0xFFFFFFu) / 16777216.0;\n"
			"            uint3 u = v * 747796405u + 2891336453u;\n"
			"            u.x += u.y * u.z; u.y += u.z * u.x; u.z += u.x * u.y; u ^= u >> 16u;\n"
			"            float3 g = float3(u & 0xFFFFFFu) / 16777216.0;\n"
			"            if (h.x >= cover * k * dens) { continue; }\n"
			"            float2 d = q - (cell + 0.5 + (h.yz - 0.5) * 0.6);\n"
			"            float a = g.x * 6.28318;\n"
			"            float ca = cos(a), sa = sin(a);\n"
			"            float len = (0.42 + 0.22 * g.y) * lerp(0.85, 1.15, cover);\n"
			"            float2 m = float2(ca * d.x + sa * d.y, ca * d.y - sa * d.x) / len;\n")
			+ LeafEdge + TEXT(
			"            if (edge <= 0.0) { continue; }\n")
			+ LeafColour + TEXT(
			"            colour = lerp(colour, c, edge);\n"
			"            alpha += edge * (1.0 - alpha);\n"
			"        }\n"
			"    }\n"
			"}\n"
			"float area = 0.33 * pow(lerp(0.85, 1.15, cover), 2.0);\n"
			"float thick = cover * dens * area;\n"
			"float distant = 1.0 - (1.0 - saturate(thick)) * (1.0 - saturate(thick * 0.85)) * (1.0 - saturate(thick * 0.7));\n"
			"return float4(lerp(mean * tint, colour, fine), lerp(distant, alpha, fine));\n");

		// The library's kinds of plant, one table with what draws the season at run time (DreamCity::Season::Looks).
		FSeasonLook SeasonLookOf(const TCHAR* Name)
		{
			const FSeasonLook* Look = DreamCity::Season::Find(Name);
			check(Look);
			return *Look;
		}

		FSeasonLook DeciduousSeason()
		{
			return SeasonLookOf(TEXT("Deciduous"));
		}

		FSeasonLook EvergreenSeason()
		{
			return SeasonLookOf(TEXT("Evergreen"));
		}

		FSeasonLook GrassSeason()
		{
			return SeasonLookOf(TEXT("Grass"));
		}
	}

	TArray<TPair<FName, FSeasonLook>> SeasonLooks()
	{
		const TConstArrayView<TPair<FName, FSeasonLook>> Looks = DreamCity::Season::Looks();
		return TArray<TPair<FName, FSeasonLook>>(Looks.GetData(), Looks.Num());
	}

	FString SurfaceMaterialPath(const ESurface Surface)
	{
		return FString::Printf(TEXT("/DreamCity/Kits/Materials/MI_%s"), SurfaceName(Surface));
	}

	FSurfaceLook LookOf(const ESurface Surface)
	{
		// Muted and a little warm; glass dark and glossy, metal a dark bronze; the medieval kit's sandstone, clay and slate
		// roofs, hedges and grain as worn and dusty as the rest; the street kit's paints satin, its leaves a little fresher
		// than the hedges, its lenses a pale warm white.
		switch (Surface)
		{
		case ESurface::Wall:
			return Look(FColor(176, 168, 154), 0.85f, 0.0f, 0.0f, 0.12f, 0.06f);
		case ESurface::Stone:
			return Look(FColor(122, 118, 110), 0.7f, 0.0f, 0.0f, 0.1f, 0.1f);
		case ESurface::Trim:
			return Look(FColor(198, 192, 180), 0.7f, 0.0f, 0.0f, 0.08f, 0.04f);
		case ESurface::Glass:
		{
			// At night two windows in five lit, a warm lamplight behind them.
			FSurfaceLook Glass = Look(FColor(36, 44, 52), 0.06f, 0.4f, 0.45f, 0.1f);
			Glass.Specular = 0.6f;
			Glass.NightGlow = 2.5f;
			Glass.NightShare = 0.4f;
			Glass.NightColour = FColor(255, 204, 148);
			// Glass takes less grime than the wall round it: it is wiped now and then.
			Glass.Grimy = 0.5f;
			return Glass;
		}
		case ESurface::Metal:
			return Look(FColor(62, 58, 54), 0.45f, 0.9f);
		case ESurface::Roof:
			return Look(FColor(104, 102, 98), 0.9f, 0.0f, 0.06f, 0.15f, 0.12f);
		case ESurface::Wood:
			return Look(FColor(78, 56, 42), 0.75f, 0.0f, 0.15f, 0.08f, 0.08f);
		case ESurface::Plaster:
			return Look(FColor(212, 204, 186), 0.9f, 0.0f, 0.0f, 0.1f, 0.05f);
		case ESurface::Shoji:
		{
			// Half the rooms behind them lit at night, the paper glowing with it.
			FSurfaceLook Shoji = Look(FColor(222, 216, 198), 0.85f);
			Shoji.NightGlow = 1.2f;
			Shoji.NightShare = 0.5f;
			Shoji.NightColour = FColor(255, 200, 140);
			return Shoji;
		}
		case ESurface::Noren:
			return Look(FColor(52, 62, 84), 0.95f, 0.0f, 0.1f);
		case ESurface::RoofTile:
			return Look(FColor(60, 62, 66), 0.62f, 0.1f, 0.0f, 0.12f, 0.05f);
		case ESurface::Shadow:
			return Look(FColor(28, 25, 22), 0.9f);
		case ESurface::Ashlar:
			return Look(FColor(164, 154, 136), 0.85f, 0.0f, 0.04f, 0.12f, 0.15f);
		case ESurface::ClayTile:
			return Look(FColor(128, 88, 70), 0.75f, 0.0f, 0.12f, 0.12f, 0.08f);
		case ESurface::Slate:
			return Look(FColor(72, 76, 82), 0.55f, 0.0f, 0.06f, 0.1f, 0.06f);
		case ESurface::Hedge:
		{
			// A hedge, evergreen through the seasons (EvergreenSeason).
			FSurfaceLook Hedge = Look(FColor(70, 84, 56), 0.95f, 0.0f, 0.1f, 0.15f, 0.2f);
			Hedge.bSeasonal = true;
			Hedge.Season = EvergreenSeason();
			return Hedge;
		}
		case ESurface::Crop:
			return Look(FColor(170, 158, 108), 0.95f, 0.0f, 0.08f, 0.2f, 0.15f);
		case ESurface::Paint:
			return Look(FColor(50, 52, 54), 0.5f, 0.0f, 0.04f, 0.0f, 0.02f);
		case ESurface::PaintGreen:
			return Look(FColor(46, 62, 54), 0.5f, 0.0f, 0.04f, 0.0f, 0.02f);
		case ESurface::Leaves:
		{
			// A street tree's crown, turning through the seasons (DeciduousSeason); LeavesAutumn, a crown dressed for autumn when the
			// city is baked for it, follows none, being autumn already.
			FSurfaceLook Leaves = Look(FColor(78, 96, 60), 0.9f, 0.0f, 0.14f, 0.12f, 0.2f);
			Leaves.bSeasonal = true;
			Leaves.Season = DeciduousSeason();
			return Leaves;
		}
		case ESurface::Lens:
		{
			// Every lamp lit at night.
			FSurfaceLook Lens = Look(FColor(226, 220, 204), 0.3f);
			Lens.NightGlow = 25.0f;
			Lens.NightGroup = DreamCity::Night::LampGroup;
			Lens.NightColour = FColor(255, 226, 184);
			Lens.Grimy = 0.0f;
			return Lens;
		}
		case ESurface::Ceramic:
			// Nearly white, so a kit's colours tint it to any pale shade; a faint drift from panel to panel.
			return Look(FColor(240, 240, 238), 0.5f, 0.0f, 0.03f, 0.04f, 0.02f);
		case ESurface::PaleGlass:
		{
			// Offices: nearly half lit at night, a cooler white.
			FSurfaceLook Glass = Look(FColor(132, 146, 156), 0.08f, 0.2f, 0.04f);
			Glass.Specular = 0.7f;
			Glass.NightGlow = 2.0f;
			Glass.NightShare = 0.45f;
			Glass.NightColour = FColor(236, 238, 244);
			return Glass;
		}
		case ESurface::Aluminium:
			return Look(FColor(186, 190, 194), 0.38f, 0.9f, 0.02f);
		case ESurface::SignalLens:
		{
			FSurfaceLook Lens = Look(FColor(22, 24, 26), 0.12f);
			Lens.Specular = 0.6f;
			Lens.Grimy = 0.0f;
			return Lens;
		}
		case ESurface::SignPlate:
			return Look(FColor(40, 56, 74), 0.4f, 0.0f, 0.0f, 0.0f, 0.02f);
		case ESurface::SignRed:
			// A red that reads as a sign's, a little worn.
			return Look(FColor(162, 40, 36), 0.45f, 0.0f, 0.0f, 0.0f, 0.03f);
		case ESurface::SignWhite:
			return Look(FColor(232, 232, 226), 0.45f);
		case ESurface::GuideBlue:
			// A guide sign's blue, an enamel a little worn.
			return Look(FColor(34, 76, 138), 0.42f, 0.0f, 0.0f, 0.0f, 0.03f);
		case ESurface::LightStrip:
		{
			// A column of light: a milky white by day, every one lit a cool white at night.
			FSurfaceLook Strip = Look(FColor(228, 232, 236), 0.3f);
			Strip.NightGlow = 12.0f;
			Strip.NightGroup = DreamCity::Night::LampGroup;
			Strip.NightColour = FColor(226, 236, 255);
			Strip.Grimy = 0.0f;
			return Strip;
		}
		case ESurface::Timetable:
		{
			// A timetable's panel: a deep navy behind glass, every one softly lit from behind at night.
			FSurfaceLook Panel = Look(FColor(26, 38, 64), 0.12f);
			Panel.Specular = 0.6f;
			Panel.NightGlow = 1.5f;
			Panel.NightGroup = DreamCity::Night::ShopGroup;
			Panel.NightColour = FColor(120, 150, 220);
			return Panel;
		}
		case ESurface::Hazard:
			// Amber that reads from a distance without shouting: a little dulled, a little worn.
			return Look(FColor(156, 122, 62), 0.6f, 0.0f, 0.03f, 0.0f, 0.04f);
		case ESurface::Litter:
			// Card left on the ground: an off-white, quite matte, each piece a little brighter or dimmer than the next, for a
			// kit's colours to make a leaf of it or a carton.
			return Look(FColor(226, 222, 210), 0.92f, 0.0f, 0.1f, 0.0f, 0.08f);
		case ESurface::LeavesAutumn:
			// The crown in autumn: a brownish rust going to ochre, dull -- of a kind with the leaves fallen in the gutter (the
			// street kit's Rust and Ochre) -- each tree brighter or dimmer than the next and drifting over the street, as matte
			// as in leaf.
			return Look(FColor(138, 96, 64), 0.9f, 0.0f, 0.2f, 0.15f, 0.2f);
		case ESurface::Snow:
			// Snow heaped by a kerb: white a little blue, rough, a fine grain in it.
			return Look(FColor(226, 230, 236), 0.75f, 0.0f, 0.03f, 0.04f, 0.1f);
		case ESurface::Pane:
		{
			// The offices' pale glass by day, with no room behind it to light at night: a shelter's sides, an escalator's
			// balustrade.
			const FSurfaceLook None;
			FSurfaceLook Glass = LookOf(ESurface::PaleGlass);
			Glass.NightGlow = None.NightGlow;
			Glass.NightShare = None.NightShare;
			Glass.NightColour = None.NightColour;
			return Glass;
		}
		case ESurface::Showcase:
		{
			// The offices' pale glass by day, and every one lit at night, as a vending machine stands lit all night.
			FSurfaceLook Glass = LookOf(ESurface::PaleGlass);
			Glass.NightShare = 1.0f;
			return Glass;
		}
		case ESurface::Shutter:
		{
			// A roller shutter's slats: pale galvanised steel, each shutter a little brighter or duller than the next, drawn up
			// into its box as its shop opens.
			FSurfaceLook Slats = Look(FColor(150, 152, 150), 0.5f, 0.6f, 0.06f, 0.0f, 0.04f);
			Slats.bShownByShop = true;
			return Slats;
		}
		case ESurface::ShutterDown:
		{
			// The same steel, down whatever its shop's hours say.
			FSurfaceLook Slats = LookOf(ESurface::Shutter);
			Slats.bShownByShop = false;
			return Slats;
		}
		default:
			return FSurfaceLook();
		}
	}

	TArray<TPair<FString, FSurfaceLook>> StreetLooks()
	{
		// One per EDreamCitySurfaceKind but Building and paint (PaintLooks): dark asphalt, warm grey paving, grey-green ground,
		// water a dark blue-grey, smooth and a little more specular, so it reads as water from above, a town wall's
		// weathered sandstone, a plaza's paving, lighter and warmer than the sidewalk's, a park's lawn, a viaduct's concrete, a
		// track's ballast a brown-grey, its rails a dull steel, and a kerb's face a
		// pale concrete grey, lighter than the paving above it.
		FSurfaceLook Water = Look(FColor(46, 56, 64), 0.08f, 0.0f, 0.0f, 0.12f);
		Water.Specular = 0.65f;
		// Neither wetter in the rain nor white under snow.
		Water.Weathered = 0.0f;
		// A tunnel lamp's panel, a warm white giving light of its own: bright against the tunnel's walls, but not so bright that,
		// the eye opened up for the dark, each one blooms over the roof round it.
		FSurfaceLook Lamp = Look(FColor(255, 236, 206), 0.5f);
		Lamp.Emissive = 8.0f;
		// A bridge's glass between buildings: the offices' pale glazing, every one lit inside at night.
		FSurfaceLook Glazing = LookOf(ESurface::PaleGlass);
		Glazing.NightShare = 1.0f;
		// A traffic light's lamps lit, drawn over their dark lenses as the traffic runs (DreamCityTrafficComponent.h): bright
		// enough to read at noon from a block away, the go lamp the blue-green a city's lights have.
		const auto Signal = [](const FColor& Colour)
		{
			FSurfaceLook Lit = Look(Colour, 0.4f);
			Lit.Emissive = 40.0f;
			return Lit;
		};
		// A lawn, turning straw in autumn and winter (GrassSeason) as much as Seasoned says, and fallen leaves gathering on it, as
		// on paving.
		const auto Lawn = [](FSurfaceLook Base, const float Seasoned)
		{
			Base.bSeasonal = true;
			Base.Season = GrassSeason();
			Base.Season.Seasoned = Seasoned;
			Base.Litter = 1.0f;
			Base.bTrampled = true;
			return Base;
		};
		// A road's: the fallen leaves along its kerbs alone, in the gutter its traffic leaves them, as the leaves' particles lie
		// within 60 cm of one; none on a junction's face.
		const auto Kerbed = [](FSurfaceLook Base)
		{
			Base.Litter = 1.0f;
			Base.Gutter = 60.0f;
			return Base;
		};
		return {
			{ TEXT("/DreamCity/Materials/Streets/MI_SignalRed"), Signal(FColor(255, 48, 36)) },
			{ TEXT("/DreamCity/Materials/Streets/MI_SignalYellow"), Signal(FColor(255, 166, 24)) },
			{ TEXT("/DreamCity/Materials/Streets/MI_SignalGreen"), Signal(FColor(40, 214, 150)) },
			{ TEXT("/DreamCity/Materials/Streets/MI_Ground"), Lawn(Look(FColor(98, 104, 88), 0.95f, 0.0f, 0.0f, 0.25f, 0.1f), 0.6f) },
			{ TEXT("/DreamCity/Materials/Streets/MI_Carriageway"), Kerbed(Look(FColor(52, 53, 55), 0.85f, 0.0f, 0.0f, 0.1f, 0.25f)) },
			{ TEXT("/DreamCity/Materials/Streets/MI_Water"), Water },
			{ TEXT("/DreamCity/Materials/Streets/MI_Wall"), Look(FColor(150, 140, 124), 0.9f, 0.0f, 0.0f, 0.15f, 0.12f) },
			{ TEXT("/DreamCity/Materials/Streets/MI_Park"), Lawn(Look(FColor(84, 112, 68), 0.95f, 0.0f, 0.0f, 0.25f, 0.15f), 1.0f) },
			{ TEXT("/DreamCity/Materials/Streets/MI_Viaduct"), Look(FColor(128, 126, 120), 0.9f, 0.0f, 0.0f, 0.12f, 0.15f) },
			{ TEXT("/DreamCity/Materials/Streets/MI_Tunnel"), Look(FColor(158, 156, 150), 0.85f, 0.0f, 0.0f, 0.1f, 0.12f) },
			{ TEXT("/DreamCity/Materials/Streets/MI_Lamp"), Lamp },
			{ TEXT("/DreamCity/Materials/Streets/MI_Cable"), Look(FColor(26, 26, 28), 0.55f) },
			{ TEXT("/DreamCity/Materials/Streets/MI_Kerb"), Look(FColor(150, 148, 142), 0.8f, 0.0f, 0.0f, 0.08f, 0.1f) },
			{ TEXT("/DreamCity/Materials/Streets/MI_Glazing"), Glazing },
			// A lift's glass, round its shaft or its kiosk: the street kit's panes, dark at night.
			{ TEXT("/DreamCity/Materials/Streets/MI_LiftGlass"), LookOf(ESurface::Pane) },
			// A name plate's words, an off-white enamel over its dark plate.
			{ TEXT("/DreamCity/Materials/Streets/MI_Lettering"), Look(FColor(232, 232, 226), 0.45f) },
			{ TEXT("/DreamCity/Materials/Streets/MI_Trackbed"), Look(FColor(96, 88, 80), 0.95f, 0.0f, 0.0f, 0.2f, 0.35f) },
			{ TEXT("/DreamCity/Materials/Streets/MI_Rail"), Look(FColor(110, 106, 100), 0.4f, 0.85f, 0.0f, 0.05f, 0.05f) },
			// A junction paved in colour, a dull oxblood over the asphalt.
			{ TEXT("/DreamCity/Materials/Streets/MI_ColourPaving"), Kerbed(Look(FColor(112, 58, 52), 0.88f, 0.0f, 0.0f, 0.1f, 0.25f)) },
			// Tactile paving, the yellow of its tiles, rough and a little worn.
			{ TEXT("/DreamCity/Materials/Streets/MI_Tactile"), Look(FColor(204, 168, 46), 0.8f, 0.0f, 0.0f, 0.05f, 0.1f) },
			// A hump's dark blocks, black rubber gone grey with tyres; its yellow ones, the yellow paint's amber in rubber.
			{ TEXT("/DreamCity/Materials/Streets/MI_Hump"), Look(FColor(34, 34, 36), 0.92f, 0.0f, 0.0f, 0.1f, 0.2f) },
			{ TEXT("/DreamCity/Materials/Streets/MI_HumpYellow"), Look(FColor(196, 150, 50), 0.85f, 0.0f, 0.0f, 0.05f, 0.1f) },
		};
	}

	TArray<TPair<FString, FPaintLook>> PaintLooks()
	{
		const auto Paint = [](const FColor& Colour, const float Roughness, const float Opacity, const float Wear)
		{
			FPaintLook Out;
			Out.Colour = Colour;
			Out.Roughness = Roughness;
			Out.Opacity = Opacity;
			Out.Wear = Wear;
			return Out;
		};
		// White paint, an off-white a little smoother than the asphalt and a little worn; a crossing's bars more worn, by
		// feet as well as tyres; yellow paint a deep amber; and the coloured lanes and a flush median thinner, laid over
		// the whole lane, the asphalt showing through more -- a dull brick red for buses, a terracotta for bicycles.
		return {
			{ TEXT("/DreamCity/Materials/Streets/MI_Marking"), Paint(FColor(214, 212, 202), 0.55f, 0.95f, 0.3f) },
			{ TEXT("/DreamCity/Materials/Streets/MI_Crossing"), Paint(FColor(210, 208, 198), 0.55f, 0.95f, 0.4f) },
			{ TEXT("/DreamCity/Materials/Streets/MI_MarkingYellow"), Paint(FColor(204, 154, 48), 0.55f, 0.95f, 0.3f) },
			{ TEXT("/DreamCity/Materials/Streets/MI_BusLane"), Paint(FColor(88, 54, 48), 0.7f, 0.9f, 0.3f) },
			{ TEXT("/DreamCity/Materials/Streets/MI_BikeLane"), Paint(FColor(136, 74, 60), 0.7f, 0.9f, 0.3f) },
			{ TEXT("/DreamCity/Materials/Streets/MI_Median"), Paint(FColor(86, 98, 74), 0.75f, 0.9f, 0.25f) },
		};
	}

	TArray<TPair<FString, FDecalLook>> DecalLooks()
	{
		const auto Decal = [](const FColor& Colour, const float Roughness, const float Opacity, const float Square, const float Streak, const float Softness, const float Ragged)
		{
			FDecalLook Out;
			Out.Colour = Colour;
			Out.Roughness = Roughness;
			Out.Opacity = Opacity;
			Out.Square = Square;
			Out.Streak = Streak;
			Out.Softness = Softness;
			Out.Ragged = Ragged;
			return Out;
		};
		// Oil, nearly black and a little glossier than the asphalt; grime, a dull brown-grey as rough as the ground; a patch of
		// fresher asphalt, darker, square and nearly sharp-edged; a puddle, dark and mirror-smooth, its edge soft; and a gutter's
		// grime, brown-grey, solid along the kerb and fading out across from it. The puddle alone spreads as the weather's
		// Puddles says.
		FDecalLook Puddle = Decal(FColor(26, 28, 30), 0.03f, 0.9f, 0.0f, 0.0f, 0.3f, 0.55f);
		Puddle.Pool = 1.0f;
		return {
			{ TEXT("/DreamCity/Kits/Materials/MI_Stain"), Decal(FColor(18, 18, 19), 0.3f, 0.85f, 0.0f, 0.0f, 0.45f, 0.5f) },
			{ TEXT("/DreamCity/Kits/Materials/MI_StainGrime"), Decal(FColor(54, 50, 44), 0.9f, 0.7f, 0.0f, 0.0f, 0.55f, 0.6f) },
			{ TEXT("/DreamCity/Kits/Materials/MI_Patch"), Decal(FColor(34, 34, 36), 0.85f, 0.95f, 1.0f, 0.0f, 0.04f, 0.06f) },
			{ TEXT("/DreamCity/Kits/Materials/MI_Puddle"), Puddle },
			{ TEXT("/DreamCity/Kits/Materials/MI_Gutter"), Decal(FColor(58, 53, 45), 0.9f, 0.75f, 0.0f, 1.0f, 0.7f, 0.4f) },
		};
	}

	TArray<TPair<FString, FSurfaceLook>> SignLooks()
	{
		// A sign's letters, a painted acrylic by day and lit neon by night: red, amber, teal, pink and white, each its own
		// colour lit, a little softer than a sign's full glare.
		const auto Neon = [](const FColor& Colour)
		{
			FSurfaceLook Lit = Look(Colour, 0.35f);
			Lit.Specular = 0.6f;
			Lit.NightGlow = 12.0f;
			Lit.NightColour = Colour;
			Lit.NightGroup = DreamCity::Night::ShopGroup;
			Lit.Grimy = 0.0f;
			return Lit;
		};
		// And a brand's letters: white neon, painted and lit in the colour its corners carry -- a brand's own, muted -- a
		// little brighter, so a muted colour still reads at night (DreamCity::Brands).
		FSurfaceLook Brand = Neon(FColor::White);
		Brand.NightTint = 1.0f;
		Brand.NightGlow = 18.0f;
		// An ad's words (DreamCity::Adverts): printed in the ink their corners carry; and on a lightbox, lit with its picture at
		// night as much as their ink is light -- a light word shines, a dark one stands dark against the light.
		FSurfaceLook Printed = Look(FColor::White, 0.6f);
		Printed.Grimy = 0.0f;
		FSurfaceLook LitWords = Printed;
		LitWords.NightGlow = 4.0f;
		LitWords.NightColour = FColor::White;
		LitWords.NightGroup = DreamCity::Night::ShopGroup;
		LitWords.NightTint = 1.0f;
		// And chalk on a board: printed so, dry and dull and a little mottled, a chalk's off-white whatever ink its corners carry.
		FSurfaceLook Chalk = Look(FColor(236, 233, 224), 0.95f, 0.0f, 0.0f, 0.0f, 0.06f);
		Chalk.Specular = 0.3f;
		Chalk.Grimy = 0.0f;
		Chalk.Ink = 0.0f;
		// And raised letters (City.md, Raised signs): white neon painted and lit in their instance's tint, their sign's colour, as
		// bright as a brand's.
		FSurfaceLook Raised = Neon(FColor::White);
		Raised.NightTint = 1.0f;
		Raised.NightGlow = 18.0f;
		return {
			{ FString(DreamCity::RaisedLettersMaterial), Raised },
			{ TEXT("/DreamCity/Kits/Materials/MI_NeonRed"), Neon(FColor(226, 64, 52)) },
			{ TEXT("/DreamCity/Kits/Materials/MI_NeonAmber"), Neon(FColor(240, 164, 56)) },
			{ TEXT("/DreamCity/Kits/Materials/MI_NeonTeal"), Neon(FColor(58, 198, 186)) },
			{ TEXT("/DreamCity/Kits/Materials/MI_NeonPink"), Neon(FColor(228, 96, 156)) },
			{ TEXT("/DreamCity/Kits/Materials/MI_NeonWhite"), Neon(FColor(240, 236, 226)) },
			{ TEXT("/DreamCity/Kits/Materials/MI_NeonBrand"), Brand },
			{ TEXT("/DreamCity/Kits/Materials/MI_AdWords"), Printed },
			{ TEXT("/DreamCity/Kits/Materials/MI_AdWordsLit"), LitWords },
			// Words printed on a sign or over an ad's picture, read from their city's atlas: the same print, painted in the ink
			// their corners carry, unlit; and on a lightbox lit with it (DreamCity::Words::PrintMaterial).
			{ FString(DreamCity::Words::PrintMaterial), Printed },
			{ FString(DreamCity::Words::PrintLitMaterial), LitWords },
			{ FString(DreamCity::Words::ChalkMaterial), Chalk },
		};
	}

	TArray<TPair<FString, FRoofLook>> StreetPatterns()
	{
		// A retaining wall's coursed stone: blocks 60 cm long in 30 cm courses, broken joint to joint, each block a shade of
		// its own and dark joints between, as a hillside town's walls are built.
		FRoofLook Stone;
		Stone.Surface = Look(FColor(150, 144, 134), 0.9f, 0.0f, 0.0f, 0.12f, 0.15f);
		Stone.TileWidth = 60.0f;
		Stone.Course = 30.0f;
		Stone.CourseLift = 0.0f;
		Stone.Joint = 1.5f;
		Stone.bStaggered = true;
		Stone.LapShade = 0.0f;
		Stone.JointShade = 0.55f;
		Stone.TileVariation = 0.14f;

		// A sidewalk's pavers, its steps' treads and risers too: 40 by 20 cm, laid across the way and broken joint to joint,
		// their joints faint.
		FRoofLook Pavers;
		Pavers.Surface = Look(FColor(150, 146, 138), 0.85f, 0.0f, 0.0f, 0.1f, 0.1f);
		Pavers.TileWidth = 40.0f;
		Pavers.Course = 20.0f;
		Pavers.CourseLift = 0.0f;
		Pavers.Joint = 0.6f;
		Pavers.bStaggered = true;
		Pavers.LapShade = 0.0f;
		Pavers.JointShade = 0.3f;
		Pavers.TileVariation = 0.06f;
		// Fallen leaves gather on it.
		Pavers.Surface.Litter = 1.0f;

		// A plaza's flags, a deck's floor with them: large slabs 80 by 60 cm, lighter and warmer than the sidewalk's.
		FRoofLook Flags;
		Flags.Surface = Look(FColor(176, 168, 152), 0.8f, 0.0f, 0.0f, 0.1f, 0.12f);
		Flags.TileWidth = 80.0f;
		Flags.Course = 60.0f;
		Flags.CourseLift = 0.0f;
		Flags.Joint = 1.0f;
		Flags.bStaggered = true;
		Flags.LapShade = 0.0f;
		Flags.JointShade = 0.4f;
		Flags.TileVariation = 0.1f;
		Flags.Surface.Litter = 1.0f;

		return {
			{ TEXT("/DreamCity/Materials/Streets/MI_Retaining"), Stone },
			{ TEXT("/DreamCity/Materials/Streets/MI_Sidewalk"), Pavers },
			{ TEXT("/DreamCity/Materials/Streets/MI_Plaza"), Flags },
		};
	}

	TArray<TPair<FString, FRoofLook>> RoofLooks()
	{
		// Kyoto's grey kawara, three waves to a 91 cm tile in four courses; the medieval town's clay tiles, 25 cm wedges
		// in 20 cm courses, staggered; its slates, 33.4 cm across in 25 cm courses, staggered -- each the colour of its
		// kit's tile piece.
		FRoofLook Kawara;
		Kawara.Surface = LookOf(ESurface::RoofTile);
		Kawara.TileWidth = 91.0f;
		Kawara.Course = 22.75f;
		Kawara.Waves = 3.0f;
		Kawara.WaveDepth = 1.25f;
		Kawara.CourseLift = 2.25f;
		Kawara.TroughShade = 0.25f;
		Kawara.LapShade = 0.35f;
		Kawara.TileVariation = 0.05f;

		FRoofLook Clay;
		Clay.Surface = LookOf(ESurface::ClayTile);
		Clay.TileWidth = 25.0f;
		Clay.Course = 20.0f;
		Clay.CourseLift = 4.0f;
		Clay.Joint = 1.2f;
		Clay.bStaggered = true;
		Clay.LapShade = 0.4f;
		Clay.JointShade = 0.5f;
		Clay.TileVariation = 0.12f;

		FRoofLook Slate;
		Slate.Surface = LookOf(ESurface::Slate);
		Slate.TileWidth = 33.4f;
		Slate.Course = 25.0f;
		Slate.CourseLift = 2.5f;
		Slate.Joint = 1.0f;
		Slate.bStaggered = true;
		Slate.LapShade = 0.35f;
		Slate.JointShade = 0.45f;
		Slate.TileVariation = 0.1f;

		return {
			{ TEXT("/DreamCity/Kits/Materials/MI_KawaraRoof"), Kawara },
			{ TEXT("/DreamCity/Kits/Materials/MI_ClayRoof"), Clay },
			{ TEXT("/DreamCity/Kits/Materials/MI_SlateRoof"), Slate },
		};
	}

	FFunctionIds IdsOf(const UMaterialFunction& Function)
	{
		FFunctionIds Ids;
		for (const UMaterialExpression* Expression : Function.GetExpressions())
		{
			if (const UMaterialExpressionFunctionInput* Input = Cast<UMaterialExpressionFunctionInput>(Expression))
			{
				Ids.Inputs.Add(Input->InputName, Input->Id);
			}
			else if (const UMaterialExpressionFunctionOutput* Output = Cast<UMaterialExpressionFunctionOutput>(Expression))
			{
				Ids.Outputs.Add(Output->OutputName, Output->Id);
			}
		}
		return Ids;
	}

	void KeepIds(UMaterialFunction& Function, const FFunctionIds& Ids)
	{
		for (UMaterialExpression* Expression : Function.GetExpressions())
		{
			if (UMaterialExpressionFunctionInput* Input = Cast<UMaterialExpressionFunctionInput>(Expression))
			{
				if (const FGuid* Id = Ids.Inputs.Find(Input->InputName))
				{
					Input->Id = *Id;
				}
			}
			else if (UMaterialExpressionFunctionOutput* Output = Cast<UMaterialExpressionFunctionOutput>(Expression))
			{
				if (const FGuid* Id = Ids.Outputs.Find(Output->OutputName))
				{
					Output->Id = *Id;
				}
			}
		}
	}

	UMaterialParameterCollection* CreateParameters(UObject* Outer, const FName Name)
	{
		UMaterialParameterCollection* Parameters = NewObject<UMaterialParameterCollection>(Outer, Name, RF_Public | RF_Standalone);
		FCollectionScalarParameter& Night = Parameters->ScalarParameters.AddDefaulted_GetRef();
		Night.ParameterName = DreamCity::Night::Parameter;
		// The same identity every time it is made: the masters read it by its identity, and a master made again with a
		// collection made again must still find it in the collection it is committed with, made before or after.
		Night.Id = FGuid(0x4E696768, 0x74447265, 0x616D4369, 0x74790001);
		Night.DefaultValue = 0.0f;
		// The weather, dry and clear unless something sets it (DreamCity::Weather), each the same identity every time too.
		for (const FName Parameter : { DreamCity::Weather::Wetness, DreamCity::Weather::Snow, DreamCity::Weather::Puddles })
		{
			FCollectionScalarParameter& Weather = Parameters->ScalarParameters.AddDefaulted_GetRef();
			Weather.ParameterName = Parameter;
			Weather.Id = DreamCity::Weather::ParameterId(Parameter);
			Weather.DefaultValue = 0.0f;
		}
		// The season the plants are drawn in and the fallen leaves on the ground: the middle of summer and none unless something
		// sets them (DreamCity::Weather::Season, Litter), each the same identity every time too.
		for (const TPair<FName, float>& Each : { TPair<FName, float>(DreamCity::Weather::Season, DreamCity::Weather::DefaultSeason), TPair<FName, float>(DreamCity::Weather::Litter, 0.0f) })
		{
			FCollectionScalarParameter& Season = Parameters->ScalarParameters.AddDefaulted_GetRef();
			Season.ParameterName = Each.Key;
			Season.Id = DreamCity::Weather::ParameterId(Each.Key);
			Season.DefaultValue = Each.Value;
		}
		// And the hour, as the night is worked out from (DreamCity::Night::FromHour): noon unless a city says.
		FCollectionScalarParameter& Hour = Parameters->ScalarParameters.AddDefaulted_GetRef();
		Hour.ParameterName = DreamCity::Night::HourParameter;
		Hour.Id = FGuid(0x4E697465, 0x486F7572, 0x44726561, 0x6D436974);
		Hour.DefaultValue = 12.0f;
		// And how brightly the shops, the windows and the street lamps are lit (FDreamCityNightLight): as made, unless a city
		// says.
		const TPair<FName, FGuid> Glows[] = {
			{ DreamCity::Night::ShopGlowParameter, FGuid(0x4E697465, 0x53686F70, 0x476C6F77, 0x44726561) },
			{ DreamCity::Night::WindowGlowParameter, FGuid(0x4E697465, 0x57696E64, 0x476C6F77, 0x44726561) },
			{ DreamCity::Night::LampGlowParameter, FGuid(0x4E697465, 0x4C616D70, 0x476C6F77, 0x44726561) },
		};
		for (const TPair<FName, FGuid>& Each : Glows)
		{
			FCollectionScalarParameter& Glow = Parameters->ScalarParameters.AddDefaulted_GetRef();
			Glow.ParameterName = Each.Key;
			Glow.Id = Each.Value;
			Glow.DefaultValue = 1.0f;
		}
		// And the wind the leaves fall in (DreamCity::Weather::Wind): none unless something sets it, the same identity every time.
		FCollectionVectorParameter& Wind = Parameters->VectorParameters.AddDefaulted_GetRef();
		Wind.ParameterName = DreamCity::Weather::Wind;
		Wind.Id = DreamCity::Weather::ParameterId(DreamCity::Weather::Wind);
		Wind.DefaultValue = FLinearColor(0.0f, 0.0f, 0.0f, 0.0f);
		// And the trodden ground's map (DreamCity::Trails): where it is, how far across and whether on -- off unless a game's
		// world draws it -- and the time its cells' T are of, each the same identity every time too.
		FCollectionVectorParameter& Trails = Parameters->VectorParameters.AddDefaulted_GetRef();
		Trails.ParameterName = DreamCity::Trails::Parameter;
		Trails.Id = DreamCity::Trails::ParameterId(DreamCity::Trails::Parameter);
		Trails.DefaultValue = FLinearColor(0.0f, 0.0f, static_cast<float>(DreamCity::Trails::DefaultExtent), 0.0f);
		FCollectionScalarParameter& TrailsNow = Parameters->ScalarParameters.AddDefaulted_GetRef();
		TrailsNow.ParameterName = DreamCity::Trails::NowParameter;
		TrailsNow.Id = DreamCity::Trails::ParameterId(DreamCity::Trails::NowParameter);
		TrailsNow.DefaultValue = 0.0f;
		// And how the game's round looks (DreamCity::RoundLook): as the first, none of it, unless a round sets it, the same identity
		// every time too.
		for (const FName Parameter : { DreamCity::RoundLook::Peel, DreamCity::RoundLook::Cracks, DreamCity::RoundLook::Glitch, DreamCity::RoundLook::Damage })
		{
			FCollectionScalarParameter& Round = Parameters->ScalarParameters.AddDefaulted_GetRef();
			Round.ParameterName = Parameter;
			Round.Id = DreamCity::RoundLook::ParameterId(Parameter);
			Round.DefaultValue = 0.0f;
		}
		Parameters->PostEditChange();
		return Parameters;
	}

	UMaterialFunction* CreateWindowFunction(UObject* Outer, const FName Name, UMaterialParameterCollection* Parameters)
	{
		UMaterialFunction* Function = NewObject<UMaterialFunction>(Outer, Name, RF_Public | RF_Standalone);
		Function->Description = TEXT("A window as the Dream City masters light it at night: Lit, how bright, and Colour, in what (Kits.md, Lit windows).");
		Function->bExposeToLibrary = true;
		const auto Make = [Function](UClass* Class) { return UMaterialEditingLibrary::CreateMaterialExpressionInFunction(Function, Class); };
		UMaterialExpressionPerInstanceCustomData3Vector* Light = CastChecked<UMaterialExpressionPerInstanceCustomData3Vector>(Make(UMaterialExpressionPerInstanceCustomData3Vector::StaticClass()));
		Light->DataIndex = 5;
		Light->ConstDefaultValue = FLinearColor::Black;
		UMaterialExpressionPerInstanceCustomData* Rise = CastChecked<UMaterialExpressionPerInstanceCustomData>(Make(UMaterialExpressionPerInstanceCustomData::StaticClass()));
		Rise->DataIndex = 4;
		Rise->ConstDefaultValue = 0.0f;
		const auto Collected = [&Make, Parameters](const FName Parameter)
		{
			UMaterialExpressionCollectionParameter* Expression = CastChecked<UMaterialExpressionCollectionParameter>(Make(UMaterialExpressionCollectionParameter::StaticClass()));
			Expression->Collection = Parameters;
			Expression->ParameterName = Parameter;
			Expression->ParameterId = Parameters->GetParameterId(Parameter);
			return Expression;
		};
		const auto Custom = [&Make](const FString& Code, const ECustomMaterialOutputType Output, const TCHAR* Description, const TArray<TPair<FName, UMaterialExpression*>>& Inputs)
		{
			UMaterialExpressionCustom* Expression = CastChecked<UMaterialExpressionCustom>(Make(UMaterialExpressionCustom::StaticClass()));
			Expression->Code = Code;
			Expression->OutputType = Output;
			Expression->Description = Description;
			Expression->Inputs.Reset();
			for (const TPair<FName, UMaterialExpression*>& Input : Inputs)
			{
				FCustomInput& Added = Expression->Inputs.AddDefaulted_GetRef();
				Added.InputName = Input.Key;
				Added.Input.Connect(0, Input.Value);
			}
			return Expression;
		};
		UMaterialExpressionConstant3Vector* White = CastChecked<UMaterialExpressionConstant3Vector>(Make(UMaterialExpressionConstant3Vector::StaticClass()));
		White->Constant = FLinearColor::White;
		UMaterialExpression* Lit = Custom(DreamCity::Night::WindowLitCode() + TEXT("return Night * max(WindowLit, 0.0);\n"), CMOT_Float1, TEXT("Window lit"),
			{ { TEXT("Light"), Light }, { TEXT("Rise"), Rise }, { TEXT("Hour"), Collected(DreamCity::Night::HourParameter) }, { TEXT("Night"), Collected(DreamCity::Night::Parameter) } });
		// As brightly as the city has its windows, or its shops' fronts.
		UMaterialExpressionConstant* Window = CastChecked<UMaterialExpressionConstant>(Make(UMaterialExpressionConstant::StaticClass()));
		Window->R = DreamCity::Night::WindowGroup;
		UMaterialExpression* Glow = Custom(DreamCity::Night::GlowCode(), CMOT_Float1, TEXT("Night glow"),
			{ { TEXT("Group"), Window }, { TEXT("Light"), Light }, { TEXT("ShopGlow"), Collected(DreamCity::Night::ShopGlowParameter) },
				{ TEXT("WindowGlow"), Collected(DreamCity::Night::WindowGlowParameter) }, { TEXT("LampGlow"), Collected(DreamCity::Night::LampGlowParameter) } });
		UMaterialExpressionMultiply* Bright = CastChecked<UMaterialExpressionMultiply>(Make(UMaterialExpressionMultiply::StaticClass()));
		Bright->A.Connect(0, Lit);
		Bright->B.Connect(0, Glow);
		Lit = Bright;
		UMaterialExpression* Colour = Custom(DreamCity::Night::WindowColourCode() + TEXT("return WindowColour;\n"), CMOT_Float3, TEXT("Window colour"),
			{ { TEXT("Light"), Light }, { TEXT("NightColour"), White } });
		int32 Priority = 0;
		for (const TPair<FName, UMaterialExpression*>& Each : { TPair<FName, UMaterialExpression*>(TEXT("Lit"), Lit), TPair<FName, UMaterialExpression*>(TEXT("Colour"), Colour) })
		{
			UMaterialExpressionFunctionOutput* Output = CastChecked<UMaterialExpressionFunctionOutput>(Make(UMaterialExpressionFunctionOutput::StaticClass()));
			Output->OutputName = Each.Key;
			Output->SortPriority = Priority++;
			Output->A.Connect(0, Each.Value);
		}
		UMaterialEditingLibrary::LayoutMaterialFunctionExpressions(Function);
		Function->PreEditChange(nullptr);
		Function->PostEditChange();
		return Function;
	}

	UMaterialFunction* CreateWeatherFunction(UObject* Outer, const FName Name, UMaterialParameterCollection* Parameters)
	{
		UMaterialFunction* Function = NewObject<UMaterialFunction>(Outer, Name, RF_Public | RF_Standalone);
		Function->Description = TEXT("The weather the city is in, from MPC_DreamCity's Wetness, Snow and Puddles, on a surface's colour, roughness and normal "
			"before it is lit (Environment.md, The weather it is drawn in). With all three 0 it gives back what it is given.");
		Function->bExposeToLibrary = true;
		const auto Make = [Function](UClass* Class) { return UMaterialEditingLibrary::CreateMaterialExpressionInFunction(Function, Class); };
		const auto Connect = [](UMaterialExpression* From, UMaterialExpression* To, const TCHAR* Input)
		{
			UMaterialEditingLibrary::ConnectMaterialExpressions(From, FString(), To, Input);
		};
		const auto Product = [&Make, &Connect](UMaterialExpression* A, UMaterialExpression* B)
		{
			UMaterialExpression* Expression = Make(UMaterialExpressionMultiply::StaticClass());
			Connect(A, Expression, TEXT("A"));
			Connect(B, Expression, TEXT("B"));
			return Expression;
		};
		const auto Lerp = [&Make, &Connect](UMaterialExpression* A, UMaterialExpression* B, UMaterialExpression* Alpha)
		{
			UMaterialExpression* Expression = Make(UMaterialExpressionLinearInterpolate::StaticClass());
			Connect(A, Expression, TEXT("A"));
			Connect(B, Expression, TEXT("B"));
			Connect(Alpha, Expression, TEXT("Alpha"));
			return Expression;
		};
		const auto Noise = [&Make](const float Scale, const int32 Levels)
		{
			UMaterialExpressionNoise* Expression = CastChecked<UMaterialExpressionNoise>(Make(UMaterialExpressionNoise::StaticClass()));
			Expression->Scale = Scale;
			Expression->Levels = Levels;
			Expression->NoiseFunction = NOISEFUNCTION_GradientTex;
			Expression->OutputMin = -1.0f;
			Expression->OutputMax = 1.0f;
			return Expression;
		};
		// Every input has what it is when nothing is given: a material gives what it has.
		int32 Priority = 0;
		const auto Input = [&Make, &Priority](const FName InputName, const EFunctionInputType Type, const FVector4f& Default, const TCHAR* Description)
		{
			UMaterialExpressionFunctionInput* Expression = CastChecked<UMaterialExpressionFunctionInput>(Make(UMaterialExpressionFunctionInput::StaticClass()));
			Expression->InputName = InputName;
			Expression->InputType = Type;
			Expression->PreviewValue = Default;
			Expression->bUsePreviewValueAsDefault = true;
			Expression->Description = Description;
			Expression->SortPriority = Priority++;
			return Expression;
		};
		const auto Collected = [&Make, Parameters](const FName Parameter)
		{
			UMaterialExpressionCollectionParameter* Expression = CastChecked<UMaterialExpressionCollectionParameter>(Make(UMaterialExpressionCollectionParameter::StaticClass()));
			Expression->Collection = Parameters;
			Expression->ParameterName = Parameter;
			Expression->ParameterId = Parameters->GetParameterId(Parameter);
			return Expression;
		};

		UMaterialExpressionFunctionInput* BaseColour = Input(TEXT("BaseColor"), FunctionInput_Vector3, FVector4f(0.5f, 0.5f, 0.5f, 0.0f), TEXT("The colour before the weather."));
		UMaterialExpressionFunctionInput* Roughness = Input(TEXT("Roughness"), FunctionInput_Scalar, FVector4f(0.5f, 0.0f, 0.0f, 0.0f), TEXT("The roughness before the weather."));
		UMaterialExpressionFunctionInput* Normal = Input(TEXT("Normal"), FunctionInput_Vector3, FVector4f(0.0f, 0.0f, 1.0f, 0.0f),
			TEXT("The normal in tangent space, a normal map's: flattened under a film of water and under snow."));
		UMaterialExpressionFunctionInput* Facing = Input(TEXT("SurfaceNormal"), FunctionInput_Vector3, FVector4f(0.0f, 0.0f, 1.0f, 0.0f),
			TEXT("Which way the surface faces, in the world: what faces up takes all the weather, a wall half the wet, what faces down none. The vertex normal unless given."));
		Facing->Preview.Connect(0, Make(UMaterialExpressionVertexNormalWS::StaticClass()));
		UMaterialExpressionFunctionInput* Weathered = Input(WeatheredName, FunctionInput_Scalar, FVector4f(1.0f, 0.0f, 0.0f, 0.0f), TEXT("How much of the weather the surface takes, 0 to 1: water none."));
		UMaterialExpressionFunctionInput* PuddleMask = Input(TEXT("PuddleMask"), FunctionInput_Scalar, FVector4f(0.0f, 0.0f, 0.0f, 0.0f),
			TEXT("How low the point lies, 0 to 1, for water to stand in as Puddles rises: 0, never (the puddles are the city's decals); 1, the first to fill."));
		UMaterialExpressionFunctionInput* Rise = Input(TEXT("Rise"), FunctionInput_Scalar, FVector4f(-100000.0f, 0.0f, 0.0f, 0.0f),
			TEXT("How high the piece's origin stands over its ground, cm, for snow to lie sooner at its foot; far below, none."));
		UMaterialExpressionFunctionInput* Rel = Input(TEXT("Rel"), FunctionInput_Vector3, FVector4f(0.0f, 0.0f, 0.0f, 0.0f), TEXT("The point from the piece's origin, cm, with Rise."));
		UMaterialExpressionFunctionInput* WetDarken = Input(TEXT("WetDarken"), FunctionInput_Scalar, FVector4f(0.6f, 0.0f, 0.0f, 0.0f), TEXT("How dark it is wet through, of its colour."));
		UMaterialExpressionFunctionInput* WetRoughness = Input(TEXT("WetRoughness"), FunctionInput_Scalar, FVector4f(0.6f, 0.0f, 0.0f, 0.0f), TEXT("How rough it is wet through, of its roughness."));
		UMaterialExpressionFunctionInput* FilmRoughness = Input(TEXT("FilmRoughness"), FunctionInput_Scalar, FVector4f(0.06f, 0.0f, 0.0f, 0.0f), TEXT("How rough a film of water is."));
		UMaterialExpressionFunctionInput* SnowColour = Input(TEXT("SnowColour"), FunctionInput_Vector3, FVector4f(0.86f, 0.88f, 0.92f, 0.0f), TEXT("The snow's colour."));
		UMaterialExpressionFunctionInput* SnowRoughness = Input(TEXT("SnowRoughness"), FunctionInput_Scalar, FVector4f(0.7f, 0.0f, 0.0f, 0.0f), TEXT("The snow's roughness."));
		UMaterialExpressionFunctionInput* SnowFoot = Input(TEXT("SnowFoot"), FunctionInput_Scalar, FVector4f(0.35f, 0.0f, 0.0f, 0.0f), TEXT("How much sooner snow lies at a piece's foot."));

		// How it lies on the point (WeatherMask): x wet, y snow, z a film of water.
		UMaterialExpressionCustom* Mask = CastChecked<UMaterialExpressionCustom>(Make(UMaterialExpressionCustom::StaticClass()));
		Mask->Code = WeatherMask;
		Mask->OutputType = CMOT_Float3;
		Mask->Description = TEXT("Weather");
		Mask->Inputs.Reset();
		UMaterialExpressionCollectionParameter* Puddles = Collected(DreamCity::Weather::Puddles);
		const TPair<FName, UMaterialExpression*> MaskInputs[] = {
			{ TEXT("Normal"), Facing },
			{ TEXT("Rel"), Rel },
			{ TEXT("Rise"), Rise },
			{ TEXT("Wetness"), Collected(DreamCity::Weather::Wetness) },
			{ TEXT("Snow"), Collected(DreamCity::Weather::Snow) },
			{ TEXT("Puddles"), Puddles },
			{ TEXT("PuddleMask"), PuddleMask },
			{ TEXT("Drift"), Noise(0.003f, 2) },
			{ TEXT("Sheet"), Noise(0.01f, 2) },
			{ WeatheredName, Weathered },
			{ TEXT("SnowFoot"), SnowFoot },
		};
		for (const TPair<FName, UMaterialExpression*>& Each : MaskInputs)
		{
			FCustomInput& Added = Mask->Inputs.AddDefaulted_GetRef();
			Added.InputName = Each.Key;
			Added.Input.Connect(0, Each.Value);
		}
		const auto Channel = [&Make, Mask](const int32 Index)
		{
			UMaterialExpressionComponentMask* Expression = CastChecked<UMaterialExpressionComponentMask>(Make(UMaterialExpressionComponentMask::StaticClass()));
			Expression->Input.Connect(0, Mask);
			Expression->R = Index == 0;
			Expression->G = Index == 1;
			Expression->B = Index == 2;
			Expression->A = false;
			return Expression;
		};
		UMaterialExpression* Wet = Channel(0);
		UMaterialExpression* Snowed = Channel(1);
		UMaterialExpression* Film = Channel(2);

		// Wet, darker by WetDarken and smoother; glossy under a film of water; snow over that. Each a lerp by how much of it
		// there is, so with none of it what is given is given back, to the bit.
		UMaterialExpressionLinearInterpolate* Darker = CastChecked<UMaterialExpressionLinearInterpolate>(Make(UMaterialExpressionLinearInterpolate::StaticClass()));
		Darker->ConstA = 1.0f;
		Connect(WetDarken, Darker, TEXT("B"));
		Connect(Wet, Darker, TEXT("Alpha"));
		UMaterialExpression* ColourOut = Lerp(Product(BaseColour, Darker), SnowColour, Snowed);
		UMaterialExpression* RoughnessOut = Lerp(Roughness, Product(Roughness, WetRoughness), Wet);
		RoughnessOut = Lerp(RoughnessOut, FilmRoughness, Film);
		RoughnessOut = Lerp(RoughnessOut, SnowRoughness, Snowed);
		UMaterialExpressionConstant3Vector* Flat = CastChecked<UMaterialExpressionConstant3Vector>(Make(UMaterialExpressionConstant3Vector::StaticClass()));
		Flat->Constant = FLinearColor(0.0f, 0.0f, 1.0f);
		UMaterialExpressionAdd* Smoothing = CastChecked<UMaterialExpressionAdd>(Make(UMaterialExpressionAdd::StaticClass()));
		Connect(Film, Smoothing, TEXT("A"));
		Connect(Snowed, Smoothing, TEXT("B"));
		UMaterialExpressionSaturate* Smoothed = CastChecked<UMaterialExpressionSaturate>(Make(UMaterialExpressionSaturate::StaticClass()));
		Smoothed->Input.Connect(0, Smoothing);
		UMaterialExpression* NormalOut = Lerp(Normal, Flat, Smoothed);
		UMaterialExpressionSaturate* PuddlesOut = CastChecked<UMaterialExpressionSaturate>(Make(UMaterialExpressionSaturate::StaticClass()));
		PuddlesOut->Input.Connect(0, Puddles);

		struct FOut
		{
			const TCHAR* Name;
			UMaterialExpression* Expression;
			const TCHAR* Description;
		};
		const FOut Outputs[] = {
			{ TEXT("BaseColor"), ColourOut, TEXT("The colour under the weather.") },
			{ TEXT("Roughness"), RoughnessOut, TEXT("The roughness under the weather.") },
			{ TEXT("Normal"), NormalOut, TEXT("The normal in tangent space, flattened under water and snow.") },
			{ TEXT("Wet"), Wet, TEXT("How wet it is, 0 to 1, standing water's 1.") },
			{ TEXT("Snow"), Snowed, TEXT("How much snow lies on it, 0 to 1.") },
			{ TEXT("Film"), Film, TEXT("How much of a film of water, or standing water, lies on it, 0 to 1.") },
			{ TEXT("Puddles"), PuddlesOut, TEXT("How far the city's puddles have spread, 0 to 1, for a puddle decal.") },
		};
		int32 OutputPriority = 0;
		for (const FOut& Each : Outputs)
		{
			UMaterialExpressionFunctionOutput* Output = CastChecked<UMaterialExpressionFunctionOutput>(Make(UMaterialExpressionFunctionOutput::StaticClass()));
			Output->OutputName = Each.Name;
			Output->Description = Each.Description;
			Output->SortPriority = OutputPriority++;
			Output->A.Connect(0, Each.Expression);
		}
		UMaterialEditingLibrary::LayoutMaterialFunctionExpressions(Function);
		Function->PreEditChange(nullptr);
		Function->PostEditChange();
		return Function;
	}

	UMaterialFunction* CreateSeasonFunction(UObject* Outer, const FName Name, UMaterialParameterCollection* Parameters, UMaterialFunction* Trails)
	{
		UMaterialFunction* Function = NewObject<UMaterialFunction>(Outer, Name, RF_Public | RF_Standalone);
		Function->Description = TEXT("The season the city is in, from MPC_DreamCity's Season and Litter: a plant's colour and leaves (Foliage), the fallen leaves on the "
			"ground (Ground), before the weather and before it is lit (Environment.md, The season it is drawn in). In the middle of summer with no litter it gives back "
			"what it is given.");
		Function->bExposeToLibrary = true;
		const auto Make = [Function](UClass* Class) { return UMaterialEditingLibrary::CreateMaterialExpressionInFunction(Function, Class); };
		const auto Connect = [](UMaterialExpression* From, UMaterialExpression* To, const TCHAR* Input)
		{
			UMaterialEditingLibrary::ConnectMaterialExpressions(From, FString(), To, Input);
		};
		const auto Product = [&Make, &Connect](UMaterialExpression* A, UMaterialExpression* B)
		{
			UMaterialExpression* Expression = Make(UMaterialExpressionMultiply::StaticClass());
			Connect(A, Expression, TEXT("A"));
			Connect(B, Expression, TEXT("B"));
			return Expression;
		};
		const auto Lerp = [&Make, &Connect](UMaterialExpression* A, UMaterialExpression* B, UMaterialExpression* Alpha)
		{
			UMaterialExpression* Expression = Make(UMaterialExpressionLinearInterpolate::StaticClass());
			Connect(A, Expression, TEXT("A"));
			Connect(B, Expression, TEXT("B"));
			Connect(Alpha, Expression, TEXT("Alpha"));
			return Expression;
		};
		const auto Constant = [&Make](const float Value)
		{
			UMaterialExpressionConstant* Expression = CastChecked<UMaterialExpressionConstant>(Make(UMaterialExpressionConstant::StaticClass()));
			Expression->R = Value;
			return Expression;
		};
		const auto Channels = [&Make](UMaterialExpression* From, const bool bRGB)
		{
			UMaterialExpressionComponentMask* Expression = CastChecked<UMaterialExpressionComponentMask>(Make(UMaterialExpressionComponentMask::StaticClass()));
			Expression->Input.Connect(0, From);
			Expression->R = bRGB;
			Expression->G = bRGB;
			Expression->B = bRGB;
			Expression->A = !bRGB;
			return Expression;
		};
		const auto Switch = [&Make](UMaterialExpression* Value, UMaterialExpression* IfTrue, UMaterialExpression* IfFalse)
		{
			UMaterialExpressionStaticSwitch* Expression = CastChecked<UMaterialExpressionStaticSwitch>(Make(UMaterialExpressionStaticSwitch::StaticClass()));
			Expression->A.Connect(0, IfTrue);
			Expression->B.Connect(0, IfFalse);
			Expression->Value.Connect(0, Value);
			return Expression;
		};
		const auto Custom = [&Make](const FString& Code, const ECustomMaterialOutputType Output, const TCHAR* Description, const TArray<TPair<FName, UMaterialExpression*>>& Inputs)
		{
			UMaterialExpressionCustom* Expression = CastChecked<UMaterialExpressionCustom>(Make(UMaterialExpressionCustom::StaticClass()));
			Expression->Code = Code;
			Expression->OutputType = Output;
			Expression->Description = Description;
			Expression->Inputs.Reset();
			for (const TPair<FName, UMaterialExpression*>& Input : Inputs)
			{
				FCustomInput& Added = Expression->Inputs.AddDefaulted_GetRef();
				Added.InputName = Input.Key;
				Added.Input.Connect(0, Input.Value);
			}
			return Expression;
		};
		const auto Collected = [&Make, Parameters](const FName Parameter)
		{
			UMaterialExpressionCollectionParameter* Expression = CastChecked<UMaterialExpressionCollectionParameter>(Make(UMaterialExpressionCollectionParameter::StaticClass()));
			Expression->Collection = Parameters;
			Expression->ParameterName = Parameter;
			Expression->ParameterId = Parameters->GetParameterId(Parameter);
			return Expression;
		};
		// Every input has what it is when nothing is given: a material gives what it has.
		int32 Priority = 0;
		const auto Input = [&Make, &Priority](const FName InputName, const EFunctionInputType Type, const FVector4f& Default, const TCHAR* Description)
		{
			UMaterialExpressionFunctionInput* Expression = CastChecked<UMaterialExpressionFunctionInput>(Make(UMaterialExpressionFunctionInput::StaticClass()));
			Expression->InputName = InputName;
			Expression->InputType = Type;
			Expression->PreviewValue = Default;
			Expression->bUsePreviewValueAsDefault = true;
			Expression->Description = Description;
			Expression->SortPriority = Priority++;
			return Expression;
		};
		const auto Flag = [&Input, &Make](const FName InputName, const bool bDefault, const TCHAR* Description)
		{
			UMaterialExpressionFunctionInput* Expression = Input(InputName, FunctionInput_StaticBool, FVector4f(bDefault ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f), Description);
			UMaterialExpressionStaticBool* Preview = CastChecked<UMaterialExpressionStaticBool>(Make(UMaterialExpressionStaticBool::StaticClass()));
			Preview->Value = bDefault;
			Expression->Preview.Connect(0, Preview);
			return Expression;
		};
		const FVector4f White(1.0f, 1.0f, 1.0f, 0.0f);

		UMaterialExpressionFunctionInput* BaseColour = Input(TEXT("BaseColor"), FunctionInput_Vector3, FVector4f(0.5f, 0.5f, 0.5f, 0.0f), TEXT("The colour before the season."));
		UMaterialExpressionFunctionInput* Opacity = Input(TEXT("OpacityMask"), FunctionInput_Scalar, FVector4f(1.0f, 0.0f, 0.0f, 0.0f), TEXT("A masked plant's opacity, its leaves' shapes."));
		UMaterialExpressionFunctionInput* Roughness = Input(TEXT("Roughness"), FunctionInput_Scalar, FVector4f(0.5f, 0.0f, 0.0f, 0.0f), TEXT("The roughness before the season."));
		UMaterialExpressionFunctionInput* Normal = Input(TEXT("Normal"), FunctionInput_Vector3, FVector4f(0.0f, 0.0f, 1.0f, 0.0f),
			TEXT("The normal in tangent space, a normal map's: the fallen leaves' own, flat, where they lie."));
		UMaterialExpressionFunctionInput* Facing = Input(TEXT("SurfaceNormal"), FunctionInput_Vector3, FVector4f(0.0f, 0.0f, 1.0f, 0.0f),
			TEXT("Which way the surface faces, in the world: fallen leaves lie on what faces up. The vertex normal unless given."));
		Facing->Preview.Connect(0, Make(UMaterialExpressionVertexNormalWS::StaticClass()));
		UMaterialExpressionFunctionInput* Rise = Input(TEXT("Rise"), FunctionInput_Scalar, FVector4f(-100000.0f, 0.0f, 0.0f, 0.0f),
			TEXT("How high the piece's origin stands over its ground, cm, for leaves to gather sooner at its foot; far below, none."));
		UMaterialExpressionFunctionInput* Rel = Input(TEXT("Rel"), FunctionInput_Vector3, FVector4f(0.0f, 0.0f, 0.0f, 0.0f), TEXT("The point from the piece's origin, cm, with Rise."));
		UMaterialExpressionFunctionInput* Foliage = Flag(TEXT("Foliage"), true, TEXT("Whether it is a plant, its colour and leaves following the season."));
		UMaterialExpressionFunctionInput* Ground = Flag(TEXT("Ground"), false, TEXT("Whether fallen leaves gather on it."));
		UMaterialExpressionFunctionInput* Seasoned = Input(SeasonedName, FunctionInput_Scalar, FVector4f(1.0f, 0.0f, 0.0f, 0.0f), TEXT("How much of the season the plant takes, 0 to 1."));
		UMaterialExpressionFunctionInput* SpringTint = Input(SpringTintName, FunctionInput_Vector3, White, TEXT("Its colour times this in the middle of spring, linear."));
		UMaterialExpressionFunctionInput* SummerTint = Input(SummerTintName, FunctionInput_Vector3, White, TEXT("Its colour times this in the middle of summer, linear."));
		UMaterialExpressionFunctionInput* AutumnTint = Input(AutumnTintName, FunctionInput_Vector3, White, TEXT("Its colour times this in the middle of autumn, linear."));
		UMaterialExpressionFunctionInput* WinterTint = Input(WinterTintName, FunctionInput_Vector3, White, TEXT("Its colour times this in the middle of winter, linear."));
		UMaterialExpressionFunctionInput* SpringLeaves = Input(SpringLeavesName, FunctionInput_Scalar, FVector4f(1.0f, 0.0f, 0.0f, 0.0f), TEXT("How many of its leaves it keeps in the middle of spring, 0 to 1."));
		UMaterialExpressionFunctionInput* SummerLeaves = Input(SummerLeavesName, FunctionInput_Scalar, FVector4f(1.0f, 0.0f, 0.0f, 0.0f), TEXT("How many in the middle of summer."));
		UMaterialExpressionFunctionInput* AutumnLeaves = Input(AutumnLeavesName, FunctionInput_Scalar, FVector4f(1.0f, 0.0f, 0.0f, 0.0f), TEXT("How many in the middle of autumn."));
		UMaterialExpressionFunctionInput* WinterLeaves = Input(WinterLeavesName, FunctionInput_Scalar, FVector4f(1.0f, 0.0f, 0.0f, 0.0f), TEXT("How many in the middle of winter."));
		UMaterialExpressionFunctionInput* Shift = Input(SeasonShiftName, FunctionInput_Scalar, FVector4f(0.0f, 0.0f, 0.0f, 0.0f), TEXT("How much earlier (below 0) or later the kind turns, in seasons."));
		UMaterialExpressionFunctionInput* Spread = Input(SeasonSpreadName, FunctionInput_Scalar, FVector4f(0.0f, 0.0f, 0.0f, 0.0f),
			TEXT("How far apart its pieces turn, in seasons, each by a random of its own: with ClumpSpread under half a season, the middle of each season is as said."));
		UMaterialExpressionFunctionInput* ClumpSpread = Input(ClumpSpreadName, FunctionInput_Scalar, FVector4f(0.0f, 0.0f, 0.0f, 0.0f), TEXT("How far apart its clumps turn, in seasons."));
		UMaterialExpressionFunctionInput* ClumpSize = Input(ClumpSizeName, FunctionInput_Scalar, FVector4f(40.0f, 0.0f, 0.0f, 0.0f), TEXT("How big a clump is, cm: what turns and falls together."));
		UMaterialExpressionFunctionInput* LitterAmount = Input(LitterAmountName, FunctionInput_Scalar, FVector4f(1.0f, 0.0f, 0.0f, 0.0f),
			TEXT("How many of the fallen leaves gather on it, 0 to 1: a carriageway's traffic sweeps most away."));
		UMaterialExpressionFunctionInput* LitterMask = Input(TEXT("LitterMask"), FunctionInput_Scalar, FVector4f(1.0f, 0.0f, 0.0f, 0.0f), TEXT("Where they gather, 0 to 1: more under trees, none indoors."));
		UMaterialExpressionFunctionInput* LitterFoot = Input(LitterFootName, FunctionInput_Scalar, FVector4f(0.35f, 0.0f, 0.0f, 0.0f), TEXT("How much sooner they gather at a piece's foot."));
		UMaterialExpressionFunctionInput* LitterTint = Input(LitterTintName, FunctionInput_Vector3, White, TEXT("The fallen leaves' colour times this, linear."));
		UMaterialExpressionFunctionInput* LitterRoughness = Input(TEXT("LitterRoughness"), FunctionInput_Scalar, FVector4f(0.85f, 0.0f, 0.0f, 0.0f), TEXT("The fallen leaves' roughness."));
		UMaterialExpressionFunctionInput* Gutter = Input(GutterName, FunctionInput_Scalar, FVector4f(0.0f, 0.0f, 0.0f, 0.0f),
			TEXT("A road's: the fallen leaves only within this many cm of a kerb, where its second texture coordinates say how far one is (DreamCity::KerbUV), a third of LitterAmount where they do not; 0 for anywhere."));
		UMaterialExpressionFunctionInput* Occlusion = Input(TEXT("AmbientOcclusion"), FunctionInput_Scalar, FVector4f(1.0f, 0.0f, 0.0f, 0.0f),
			TEXT("The ambient occlusion before the season, a ground's: none where fallen leaves lie over its seams."));
		// The trodden ground (DreamCity::Trails, MF_DreamCityTrails): the fallen leaves pushed aside where something trod, a
		// lawn pressed darker and flatter, each springing back. Every number an instance's to change, as a look of its own needs.
		UMaterialExpressionFunctionInput* Trodden = Flag(TroddenName, true, TEXT("Whether fallen leaves are pushed aside where something treads (Ground's)."));
		UMaterialExpressionFunctionInput* Trampled = Flag(TrampledName, false, TEXT("Whether the ground is pressed darker and flatter where something treads: a lawn's."));
		UMaterialExpressionFunctionInput* PushDistance = Input(PushDistanceName, FunctionInput_Scalar, FVector4f(40.0f, 0.0f, 0.0f, 0.0f),
			TEXT("How far the fallen leaves' pattern moves the way it was trodden, cm, freshly trodden."));
		UMaterialExpressionFunctionInput* PileUp = Input(PileUpName, FunctionInput_Scalar, FVector4f(0.5f, 0.0f, 0.0f, 0.0f),
			TEXT("How many more of them lie along a path's edge, of those there."));
		UMaterialExpressionFunctionInput* LeafRecover = Input(LeafRecoverName, FunctionInput_Scalar, FVector4f(60.0f, 0.0f, 0.0f, 0.0f),
			TEXT("How long, s, until the fallen leaves lie over a path again."));
		UMaterialExpressionFunctionInput* TrampleDarken = Input(TrampleDarkenName, FunctionInput_Scalar, FVector4f(0.3f, 0.0f, 0.0f, 0.0f),
			TEXT("How much darker a lawn is freshly trodden, of its colour."));
		UMaterialExpressionFunctionInput* TrampleRecover = Input(TrampleRecoverName, FunctionInput_Scalar, FVector4f(20.0f, 0.0f, 0.0f, 0.0f),
			TEXT("How long, s, until a lawn springs back."));
		// What says how far a kerb is: a carriageway's second texture coordinates, as the bake writes them (DreamCity::KerbUV),
		// read only where Gutter is above 0 -- what they mean is each surface's own: an ad's or a sign's face has its atlas
		// cell there, read by its own material.
		UMaterialExpressionTextureCoordinate* KerbCoordinates = CastChecked<UMaterialExpressionTextureCoordinate>(Make(UMaterialExpressionTextureCoordinate::StaticClass()));
		KerbCoordinates->CoordinateIndex = 1;

		// A plant at its own season (SeasonAt, SeasonProfile): the collection's, its Shift, its piece's random and its clump's
		// noise; its tint and the leaves it keeps; its colour times its tint and its leaves falling clump by clump (LeafFall),
		// as much as Seasoned says.
		// Where the point is, as a float -- a few hundredths of a centimetre off at the edge of a city kilometres across, as fine
		// as clumps and leaves need -- as a custom expression reads it.
		UMaterialExpressionTruncateLWC* Here = CastChecked<UMaterialExpressionTruncateLWC>(Make(UMaterialExpressionTruncateLWC::StaticClass()));
		Here->Input.Connect(0, Make(UMaterialExpressionWorldPosition::StaticClass()));
		UMaterialExpressionDivide* InClumps = CastChecked<UMaterialExpressionDivide>(Make(UMaterialExpressionDivide::StaticClass()));
		Connect(Here, InClumps, TEXT("A"));
		Connect(ClumpSize, InClumps, TEXT("B"));
		const auto ClumpNoise = [&Make](UMaterialExpression* Position)
		{
			UMaterialExpressionNoise* Expression = CastChecked<UMaterialExpressionNoise>(Make(UMaterialExpressionNoise::StaticClass()));
			Expression->Position.Connect(0, Position);
			Expression->Scale = 1.0f;
			Expression->Levels = 1;
			Expression->NoiseFunction = NOISEFUNCTION_GradientTex;
			Expression->OutputMin = -1.0f;
			Expression->OutputMax = 1.0f;
			return Expression;
		};
		UMaterialExpressionConstant3Vector* Aside = CastChecked<UMaterialExpressionConstant3Vector>(Make(UMaterialExpressionConstant3Vector::StaticClass()));
		Aside->Constant = FLinearColor(17.3f, 5.1f, 9.7f);
		UMaterialExpressionAdd* Elsewhere = CastChecked<UMaterialExpressionAdd>(Make(UMaterialExpressionAdd::StaticClass()));
		Connect(InClumps, Elsewhere, TEXT("A"));
		Connect(Aside, Elsewhere, TEXT("B"));
		UMaterialExpression* At = Custom(SeasonAt, CMOT_Float1, TEXT("Season at"), {
			{ TEXT("Season"), Collected(DreamCity::Weather::Season) }, { TEXT("Shift"), Shift }, { TEXT("Spread"), Spread }, { TEXT("ClumpSpread"), ClumpSpread },
			{ TEXT("Random"), Make(UMaterialExpressionPerInstanceRandom::StaticClass()) }, { TEXT("Clump"), ClumpNoise(InClumps) } });
		UMaterialExpression* Profile = Custom(SeasonProfile, CMOT_Float4, TEXT("Season profile"), {
			{ TEXT("S"), At }, { TEXT("SpringTint"), SpringTint }, { TEXT("SummerTint"), SummerTint }, { TEXT("AutumnTint"), AutumnTint }, { TEXT("WinterTint"), WinterTint },
			{ TEXT("SpringLeaves"), SpringLeaves }, { TEXT("SummerLeaves"), SummerLeaves }, { TEXT("AutumnLeaves"), AutumnLeaves }, { TEXT("WinterLeaves"), WinterLeaves } });
		UMaterialExpression* Keep = Lerp(Constant(1.0f), Channels(Profile, false), Seasoned);
		UMaterialExpression* PlantColour = Lerp(BaseColour, Product(BaseColour, Channels(Profile, true)), Seasoned);
		UMaterialExpression* PlantMask = Custom(LeafFall, CMOT_Float1, TEXT("Leaf fall"), { { TEXT("Mask"), Opacity }, { TEXT("Keep"), Keep }, { TEXT("Fall"), ClumpNoise(Elsewhere) } });
		UMaterialExpression* ColourOut = Switch(Foliage, PlantColour, BaseColour);
		UMaterialExpression* MaskOut = Switch(Foliage, PlantMask, Opacity);
		UMaterialExpression* LeavesOut = Switch(Foliage, Keep, Constant(1.0f));

		// The fallen leaves (LitterCover) over that: as far as they cover the point, theirs -- their colour, their roughness, their
		// normal, flat, and no ambient occlusion -- so the seams of what they lie on show nowhere through them.
		UMaterialExpressionNoise* Patch = CastChecked<UMaterialExpressionNoise>(Make(UMaterialExpressionNoise::StaticClass()));
		Patch->Scale = 0.008f;
		Patch->Levels = 2;
		Patch->NoiseFunction = NOISEFUNCTION_GradientTex;
		Patch->OutputMin = -1.0f;
		Patch->OutputMax = 1.0f;
		// The trodden ground at the point, read once; where neither the leaves nor the lawn take it, never read, and a trail of
		// nothing given -- so a surface of neither is drawn as it was, to the pixel.
		UMaterialExpressionMaterialFunctionCall* Trail = CastChecked<UMaterialExpressionMaterialFunctionCall>(Make(UMaterialExpressionMaterialFunctionCall::StaticClass()));
		Trail->SetMaterialFunction(Trails);
		const auto TrailOut = [Trail](const TCHAR* Name)
		{
			return Trail->FunctionOutputs.IndexOfByPredicate([Name](const FFunctionExpressionOutput& Each) { return Each.ExpressionOutput && Each.ExpressionOutput->OutputName == Name; });
		};
		const auto FromTrail = [&Make, Trail, &TrailOut](const TCHAR* Name, const bool bTwo)
		{
			// A mask of the call's output, so it can be fed on as any expression is.
			UMaterialExpressionComponentMask* Expression = CastChecked<UMaterialExpressionComponentMask>(Make(UMaterialExpressionComponentMask::StaticClass()));
			Expression->Input.Connect(FMath::Max(0, TrailOut(Name)), Trail);
			Expression->R = true;
			Expression->G = bTwo;
			Expression->B = false;
			Expression->A = false;
			return Expression;
		};
		UMaterialExpression* TrailWeight = Product(FromTrail(TEXT("Weight"), false), FromTrail(TEXT("Inside"), false));
		UMaterialExpression* TrailAge = FromTrail(TEXT("Age"), false);
		UMaterialExpression* TrailDirection = FromTrail(TEXT("Direction"), true);
		UMaterialExpressionConstant2Vector* Nowhere = CastChecked<UMaterialExpressionConstant2Vector>(Make(UMaterialExpressionConstant2Vector::StaticClass()));
		const auto Trodden3 = [&Switch, &Constant, Nowhere](UMaterialExpression* On, UMaterialExpression* Weight, UMaterialExpression* Age, UMaterialExpression* Direction)
		{
			return TArray<UMaterialExpression*>{ Switch(On, Weight, Constant(0.0f)), Switch(On, Age, Constant(1.0e6f)), Switch(On, Direction, Nowhere) };
		};
		const TArray<UMaterialExpression*> Leaves = Trodden3(Trodden, TrailWeight, TrailAge, TrailDirection);
		UMaterialExpression* Fallen = Custom(LitterCover, CMOT_Float4, TEXT("Litter"), {
			{ TEXT("Litter"), Collected(DreamCity::Weather::Litter) }, { TEXT("Amount"), LitterAmount }, { TEXT("Mask"), LitterMask }, { TEXT("Normal"), Facing },
			{ TEXT("Rise"), Rise }, { TEXT("Rel"), Rel }, { TEXT("Foot"), LitterFoot }, { TEXT("Patch"), Patch }, { TEXT("Pos"), Here },
			{ TEXT("Gutter"), Gutter }, { TEXT("Kerb"), KerbCoordinates },
			{ TEXT("TrailWeight"), Leaves[0] }, { TEXT("TrailAge"), Leaves[1] }, { TEXT("TrailDirection"), Leaves[2] },
			{ TEXT("PushDistance"), PushDistance }, { TEXT("PileUp"), PileUp }, { TEXT("LeafRecover"), LeafRecover } });
		// The trodden ground's rules, the one copy the compute shader and the CPU's twin read too.
		CastChecked<UMaterialExpressionCustom>(Fallen)->IncludeFilePaths.Add(DreamCity::TrailsShaders::RulesPath);
		UMaterialExpression* Cover = Channels(Fallen, false);
		UMaterialExpressionConstant3Vector* Flat = CastChecked<UMaterialExpressionConstant3Vector>(Make(UMaterialExpressionConstant3Vector::StaticClass()));
		Flat->Constant = FLinearColor(0.0f, 0.0f, 1.0f);
		// A lawn trodden on: darker and its normal flatter, as freshly as it was trodden on (DreamCity::Trails::Trampled).
		const TArray<UMaterialExpression*> Lawn = Trodden3(Trampled, TrailWeight, TrailAge, TrailDirection);
		UMaterialExpression* Pressed = Custom(TEXT("float fresh = DreamCityTrailsFresh(TrailAge, TrailWeight, Recover);\n")
			TEXT("return float2(DreamCityTrailsTrampled(fresh, Darken), fresh * 0.6);"), CMOT_Float2, TEXT("Trampled"),
			{ { TEXT("TrailWeight"), Lawn[0] }, { TEXT("TrailAge"), Lawn[1] }, { TEXT("Recover"), TrampleRecover }, { TEXT("Darken"), TrampleDarken } });
		CastChecked<UMaterialExpressionCustom>(Pressed)->IncludeFilePaths.Add(DreamCity::TrailsShaders::RulesPath);
		const auto PressedBy = [&Make, Pressed](const bool bFlatten)
		{
			UMaterialExpressionComponentMask* Expression = CastChecked<UMaterialExpressionComponentMask>(Make(UMaterialExpressionComponentMask::StaticClass()));
			Expression->Input.Connect(0, Pressed);
			Expression->R = !bFlatten;
			Expression->G = bFlatten;
			Expression->B = false;
			Expression->A = false;
			return Expression;
		};
		ColourOut = Switch(Trampled, Product(ColourOut, PressedBy(false)), ColourOut);
		UMaterialExpression* PressedNormal = Switch(Trampled, Lerp(Normal, Flat, PressedBy(true)), Normal);
		UMaterialExpression* GroundColour = Lerp(ColourOut, Product(Channels(Fallen, true), LitterTint), Cover);
		UMaterialExpression* GroundRoughness = Lerp(Roughness, LitterRoughness, Cover);
		UMaterialExpression* GroundNormal = Lerp(PressedNormal, Flat, Cover);
		UMaterialExpression* GroundOcclusion = Lerp(Occlusion, Constant(1.0f), Cover);
		ColourOut = Switch(Ground, GroundColour, ColourOut);
		UMaterialExpression* RoughnessOut = Switch(Ground, GroundRoughness, Roughness);
		UMaterialExpression* NormalOut = Switch(Ground, GroundNormal, PressedNormal);
		UMaterialExpression* LitterOut = Switch(Ground, Cover, Constant(0.0f));
		UMaterialExpression* OcclusionOut = Switch(Ground, GroundOcclusion, Occlusion);

		struct FOut
		{
			const TCHAR* Name;
			UMaterialExpression* Expression;
			const TCHAR* Description;
		};
		const FOut Outputs[] = {
			{ TEXT("BaseColor"), ColourOut, TEXT("The colour in the season.") },
			{ TEXT("Roughness"), RoughnessOut, TEXT("The roughness in the season, rougher under fallen leaves.") },
			{ TEXT("Normal"), NormalOut, TEXT("The normal in tangent space, the fallen leaves' own, flat, where they lie.") },
			{ TEXT("OpacityMask"), MaskOut, TEXT("A masked plant's opacity, its fallen leaves gone.") },
			{ TEXT("Leaves"), LeavesOut, TEXT("How many of its leaves a plant keeps at the point, 0 to 1.") },
			{ TEXT("Litter"), LitterOut, TEXT("How much of the point fallen leaves cover, 0 to 1.") },
			{ TEXT("AmbientOcclusion"), OcclusionOut, TEXT("The ambient occlusion, none where fallen leaves lie.") },
		};
		int32 OutputPriority = 0;
		for (const FOut& Each : Outputs)
		{
			UMaterialExpressionFunctionOutput* Output = CastChecked<UMaterialExpressionFunctionOutput>(Make(UMaterialExpressionFunctionOutput::StaticClass()));
			Output->OutputName = Each.Name;
			Output->Description = Each.Description;
			Output->SortPriority = OutputPriority++;
			Output->A.Connect(0, Each.Expression);
		}
		UMaterialEditingLibrary::LayoutMaterialFunctionExpressions(Function);
		Function->PreEditChange(nullptr);
		Function->PostEditChange();
		return Function;
	}

	UMaterialFunction* CreateSeasonWeightsFunction(UObject* Outer, const FName Name, UMaterialParameterCollection* Parameters)
	{
		UMaterialFunction* Function = NewObject<UMaterialFunction>(Outer, Name, RF_Public | RF_Standalone);
		Function->Description = TEXT("The four seasons' weights at MPC_DreamCity's Season plus Shift, together 1, each 1 over the middle half of its season, and the season "
			"made 0 to 4: for a material's own season (Environment.md, The season it is drawn in).");
		Function->bExposeToLibrary = true;
		const auto Make = [Function](UClass* Class) { return UMaterialEditingLibrary::CreateMaterialExpressionInFunction(Function, Class); };
		UMaterialExpressionFunctionInput* Shift = CastChecked<UMaterialExpressionFunctionInput>(Make(UMaterialExpressionFunctionInput::StaticClass()));
		Shift->InputName = SeasonShiftName;
		Shift->InputType = FunctionInput_Scalar;
		Shift->PreviewValue = FVector4f(0.0f, 0.0f, 0.0f, 0.0f);
		Shift->bUsePreviewValueAsDefault = true;
		Shift->Description = TEXT("How much later (above 0) or earlier the material's seasons are, in seasons.");
		UMaterialExpressionCollectionParameter* Season = CastChecked<UMaterialExpressionCollectionParameter>(Make(UMaterialExpressionCollectionParameter::StaticClass()));
		Season->Collection = Parameters;
		Season->ParameterName = DreamCity::Weather::Season;
		Season->ParameterId = Parameters->GetParameterId(DreamCity::Weather::Season);
		UMaterialExpressionCustom* Wrapped = CastChecked<UMaterialExpressionCustom>(Make(UMaterialExpressionCustom::StaticClass()));
		Wrapped->Code = TEXT("float s = Season + Shift;\nreturn s - 4.0 * floor(s * 0.25);\n");
		Wrapped->OutputType = CMOT_Float1;
		Wrapped->Description = TEXT("Season");
		Wrapped->Inputs.Reset();
		for (const TPair<FName, UMaterialExpression*>& Each : { TPair<FName, UMaterialExpression*>(TEXT("Season"), Season), TPair<FName, UMaterialExpression*>(TEXT("Shift"), Shift) })
		{
			FCustomInput& Added = Wrapped->Inputs.AddDefaulted_GetRef();
			Added.InputName = Each.Key;
			Added.Input.Connect(0, Each.Value);
		}
		UMaterialExpressionCustom* Weights = CastChecked<UMaterialExpressionCustom>(Make(UMaterialExpressionCustom::StaticClass()));
		Weights->Code = FString(SeasonWeights) + TEXT("return w;\n");
		Weights->OutputType = CMOT_Float4;
		Weights->Description = TEXT("Season weights");
		Weights->Inputs.Reset();
		FCustomInput& S = Weights->Inputs.AddDefaulted_GetRef();
		S.InputName = TEXT("S");
		S.Input.Connect(0, Wrapped);
		int32 Priority = 0;
		const TCHAR* const Seasons[] = { TEXT("Spring"), TEXT("Summer"), TEXT("Autumn"), TEXT("Winter") };
		for (int32 Index = 0; Index < UE_ARRAY_COUNT(Seasons); ++Index)
		{
			UMaterialExpressionComponentMask* Channel = CastChecked<UMaterialExpressionComponentMask>(Make(UMaterialExpressionComponentMask::StaticClass()));
			Channel->Input.Connect(0, Weights);
			Channel->R = Index == 0;
			Channel->G = Index == 1;
			Channel->B = Index == 2;
			Channel->A = Index == 3;
			UMaterialExpressionFunctionOutput* Output = CastChecked<UMaterialExpressionFunctionOutput>(Make(UMaterialExpressionFunctionOutput::StaticClass()));
			Output->OutputName = Seasons[Index];
			Output->Description = TEXT("How much of the season it is, 0 to 1.");
			Output->SortPriority = Priority++;
			Output->A.Connect(0, Channel);
		}
		UMaterialExpressionFunctionOutput* Output = CastChecked<UMaterialExpressionFunctionOutput>(Make(UMaterialExpressionFunctionOutput::StaticClass()));
		Output->OutputName = TEXT("Season");
		Output->Description = TEXT("The season, 0 to 4: 0 the middle of spring, 1 of summer, 2 of autumn, 3 of winter.");
		Output->SortPriority = Priority++;
		Output->A.Connect(0, Wrapped);
		UMaterialEditingLibrary::LayoutMaterialFunctionExpressions(Function);
		Function->PreEditChange(nullptr);
		Function->PostEditChange();
		return Function;
	}

	UMaterialFunction* CreateNatureFunction(UObject* Outer, const FName Name, UMaterialFunction* Season, UMaterialFunction* Weather)
	{
		UMaterialFunction* Function = NewObject<UMaterialFunction>(Outer, Name, RF_Public | RF_Standalone);
		Function->Description = TEXT("MF_DreamCitySeason and then MF_DreamCityWeather in one node, every input of each once: the season's colour, roughness and normal going on "
			"to the weather (Environment.md, The season it is drawn in).");
		Function->bExposeToLibrary = true;
		const auto Make = [Function](UClass* Class) { return UMaterialEditingLibrary::CreateMaterialExpressionInFunction(Function, Class); };
		const auto Call = [&Make](UMaterialFunction* Of)
		{
			UMaterialExpressionMaterialFunctionCall* Expression = CastChecked<UMaterialExpressionMaterialFunctionCall>(Make(UMaterialExpressionMaterialFunctionCall::StaticClass()));
			Expression->SetMaterialFunction(Of);
			return Expression;
		};
		UMaterialExpressionMaterialFunctionCall* Seasoning = Call(Season);
		UMaterialExpressionMaterialFunctionCall* Weathering = Call(Weather);

		// Every input of each, once, as it is there: the season's, then those of the weather's it has not -- the surface's
		// normal, a piece's rise and the point from its origin taken by both.
		TMap<FName, UMaterialExpressionFunctionInput*> Inputs;
		int32 Priority = 0;
		const auto Mirror = [&Make, &Inputs, &Priority](const UMaterialFunction* From)
		{
			TArray<const UMaterialExpressionFunctionInput*> Theirs;
			for (const UMaterialExpression* Expression : From->GetExpressions())
			{
				if (const UMaterialExpressionFunctionInput* Input = Cast<UMaterialExpressionFunctionInput>(Expression))
				{
					Theirs.Add(Input);
				}
			}
			Theirs.Sort([](const UMaterialExpressionFunctionInput& A, const UMaterialExpressionFunctionInput& B) { return A.SortPriority < B.SortPriority; });
			for (const UMaterialExpressionFunctionInput* Their : Theirs)
			{
				if (Inputs.Contains(Their->InputName))
				{
					continue;
				}
				UMaterialExpressionFunctionInput* Mine = CastChecked<UMaterialExpressionFunctionInput>(Make(UMaterialExpressionFunctionInput::StaticClass()));
				Mine->InputName = Their->InputName;
				Mine->InputType = Their->InputType;
				Mine->PreviewValue = Their->PreviewValue;
				Mine->bUsePreviewValueAsDefault = Their->bUsePreviewValueAsDefault;
				Mine->Description = Their->Description;
				Mine->SortPriority = Priority++;
				if (const UMaterialExpression* Preview = Their->Preview.Expression)
				{
					UMaterialExpression* Copy = Make(Preview->GetClass());
					if (const UMaterialExpressionStaticBool* Bool = Cast<UMaterialExpressionStaticBool>(Preview))
					{
						CastChecked<UMaterialExpressionStaticBool>(Copy)->Value = Bool->Value;
					}
					Mine->Preview.Connect(0, Copy);
				}
				Inputs.Add(Mine->InputName, Mine);
			}
		};
		Mirror(Season);
		Mirror(Weather);
		// The colour, roughness and normal the weather takes are the season's; the rest, the inputs'.
		const auto IsChained = [](const FName InputName)
		{
			return InputName == TEXT("BaseColor") || InputName == TEXT("Roughness") || InputName == TEXT("Normal");
		};
		for (const FFunctionExpressionInput& Each : Seasoning->FunctionInputs)
		{
			const FName InputName = Each.ExpressionInput->InputName;
			if (UMaterialExpressionFunctionInput* Mine = Inputs.FindRef(InputName))
			{
				UMaterialEditingLibrary::ConnectMaterialExpressions(Mine, FString(), Seasoning, InputName.ToString());
			}
		}
		for (const FFunctionExpressionInput& Each : Weathering->FunctionInputs)
		{
			const FName InputName = Each.ExpressionInput->InputName;
			if (IsChained(InputName))
			{
				UMaterialEditingLibrary::ConnectMaterialExpressions(Seasoning, InputName.ToString(), Weathering, InputName.ToString());
			}
			else if (UMaterialExpressionFunctionInput* Mine = Inputs.FindRef(InputName))
			{
				UMaterialEditingLibrary::ConnectMaterialExpressions(Mine, FString(), Weathering, InputName.ToString());
			}
		}

		const TPair<const TCHAR*, UMaterialExpressionMaterialFunctionCall*> Outputs[] = {
			{ TEXT("BaseColor"), Weathering }, { TEXT("Roughness"), Weathering }, { TEXT("Normal"), Weathering }, { TEXT("OpacityMask"), Seasoning },
			{ TEXT("Leaves"), Seasoning }, { TEXT("Litter"), Seasoning }, { TEXT("Wet"), Weathering }, { TEXT("Snow"), Weathering }, { TEXT("Film"), Weathering },
			{ TEXT("Puddles"), Weathering }, { TEXT("AmbientOcclusion"), Seasoning },
		};
		int32 OutputPriority = 0;
		for (const TPair<const TCHAR*, UMaterialExpressionMaterialFunctionCall*>& Each : Outputs)
		{
			const FName OutputName(Each.Key);
			const int32 Index = Each.Value->FunctionOutputs.IndexOfByPredicate([OutputName](const FFunctionExpressionOutput& Theirs)
			{
				return Theirs.ExpressionOutput && Theirs.ExpressionOutput->OutputName == OutputName;
			});
			check(Index != INDEX_NONE);
			UMaterialExpressionFunctionOutput* Output = CastChecked<UMaterialExpressionFunctionOutput>(Make(UMaterialExpressionFunctionOutput::StaticClass()));
			Output->OutputName = OutputName;
			Output->Description = Each.Value->FunctionOutputs[Index].ExpressionOutput->Description;
			Output->SortPriority = OutputPriority++;
			Output->A.Connect(Index, Each.Value);
		}
		UMaterialEditingLibrary::LayoutMaterialFunctionExpressions(Function);
		Function->PreEditChange(nullptr);
		Function->PostEditChange();
		return Function;
	}

	UTexture2D* CreateNoWords(UObject* Outer, const FName Name)
	{
		UTexture2D* Texture = NewObject<UTexture2D>(Outer, Name, RF_Public | RF_Standalone);
		const TArray<uint8> Nothing = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
		Texture->Source.Init(4, 4, 1, 1, TSF_G8, Nothing.GetData());
		Texture->SRGB = false;
		Texture->CompressionSettings = DreamCity::Words::bAtlasBC4 ? TC_Alpha : TC_Grayscale;
		Texture->MipGenSettings = TMGS_NoMipmaps;
		Texture->PostEditChange();
		return Texture;
	}

	UMaterialFunction* CreateWordsFunction(UObject* Outer, const FName Name, UTexture* NoWords)
	{
		UMaterialFunction* Function = NewObject<UMaterialFunction>(Outer, Name, RF_Public | RF_Standalone);
		Function->Description = TEXT("A word of a city's atlas of words (City.md, The atlas of words): how much a point of its quad is inside its glyphs, "
			"read in the cell Origin and Size say at Local; Solid with no atlas of its own or no cell.");
		Function->bExposeToLibrary = true;
		const auto Make = [Function](UClass* Class) { return UMaterialEditingLibrary::CreateMaterialExpressionInFunction(Function, Class); };
		int32 Priority = 0;
		const auto Input = [&Make, &Priority](const FName InputName, const EFunctionInputType Type, const FVector4f& Default, const TCHAR* Description)
		{
			UMaterialExpressionFunctionInput* Expression = CastChecked<UMaterialExpressionFunctionInput>(Make(UMaterialExpressionFunctionInput::StaticClass()));
			Expression->InputName = InputName;
			Expression->InputType = Type;
			Expression->PreviewValue = Default;
			Expression->bUsePreviewValueAsDefault = true;
			Expression->Description = Description;
			Expression->SortPriority = Priority++;
			return Expression;
		};
		UMaterialExpressionFunctionInput* Atlas = Input(TEXT("Atlas"), FunctionInput_Texture2D, FVector4f(0.0f), TEXT("The city's atlas of words; none of its own, Solid."));
		UMaterialExpressionTextureObject* None = CastChecked<UMaterialExpressionTextureObject>(Make(UMaterialExpressionTextureObject::StaticClass()));
		None->Texture = NoWords;
		None->SamplerType = WordsSampler();
		Atlas->Preview.Connect(0, None);
		UMaterialExpressionFunctionInput* Local = Input(TEXT("Local"), FunctionInput_Vector2, FVector4f(0.0f), TEXT("Where the point falls in its word's cell, 0 to 1 across and down it."));
		UMaterialExpressionFunctionInput* Origin = Input(TEXT("Origin"), FunctionInput_Vector2, FVector4f(0.0f), TEXT("The cell's top-left corner, a fraction of the atlas."));
		UMaterialExpressionFunctionInput* Size = Input(TEXT("Size"), FunctionInput_Vector2, FVector4f(0.0f), TEXT("The cell's size, a fraction of the atlas; none, no cell."));
		UMaterialExpressionFunctionInput* Solid = Input(TEXT("Solid"), FunctionInput_Scalar, FVector4f(1.0f, 0.0f, 0.0f, 0.0f),
			TEXT("What it is with no atlas of its own or no cell: 1, a sign's letters drawn whole; 0, no word."));
		UMaterialExpressionFunctionInput* Bolden = Input(TEXT("Bolden"), FunctionInput_Scalar, FVector4f(DreamCity::Words::Bolden, 0.0f, 0.0f, 0.0f),
			TEXT("How much bolder its glyphs are read from far: their edge out by this share of a texel of the mip read, less one of the atlas's own."));
		UMaterialExpressionCustom* Read = CastChecked<UMaterialExpressionCustom>(Make(UMaterialExpressionCustom::StaticClass()));
		Read->Code = WordsCode;
		Read->OutputType = CMOT_Float1;
		Read->Description = TEXT("Word");
		Read->Inputs.Reset();
		for (const TPair<FName, UMaterialExpression*>& Each : { TPair<FName, UMaterialExpression*>(TEXT("Atlas"), Atlas), TPair<FName, UMaterialExpression*>(TEXT("Local"), Local),
			TPair<FName, UMaterialExpression*>(TEXT("Origin"), Origin), TPair<FName, UMaterialExpression*>(TEXT("Size"), Size), TPair<FName, UMaterialExpression*>(TEXT("Solid"), Solid),
			TPair<FName, UMaterialExpression*>(TEXT("Bolden"), Bolden) })
		{
			FCustomInput& Added = Read->Inputs.AddDefaulted_GetRef();
			Added.InputName = Each.Key;
			Added.Input.Connect(0, Each.Value);
		}
		UMaterialExpressionFunctionOutput* Coverage = CastChecked<UMaterialExpressionFunctionOutput>(Make(UMaterialExpressionFunctionOutput::StaticClass()));
		Coverage->OutputName = TEXT("Coverage");
		Coverage->Description = TEXT("How much of the point is inside its word's glyphs, 0 to 1, the edge a pixel wide.");
		Coverage->A.Connect(0, Read);
		UMaterialEditingLibrary::LayoutMaterialFunctionExpressions(Function);
		Function->PreEditChange(nullptr);
		Function->PostEditChange();
		return Function;
	}

	/** A read of Words (CreateWordsFunction) in Material: of its WordsAtlas parameter, NoWords unless an instance gives its
	 *  own, at the texture coordinates Local, Origin and Size; Solid, what it is with no atlas. Its Coverage. */
	UMaterialExpressionMaterialFunctionCall* ReadWords(UMaterial* Material, UMaterialFunction* Words, UTexture* NoWords, const int32 Local, const int32 Origin, const int32 Size,
		const float Solid)
	{
		const auto Make = [Material](UClass* Class) { return UMaterialEditingLibrary::CreateMaterialExpression(Material, Class); };
		UMaterialExpressionTextureObjectParameter* Atlas = CastChecked<UMaterialExpressionTextureObjectParameter>(Make(UMaterialExpressionTextureObjectParameter::StaticClass()));
		Atlas->ParameterName = DreamCity::Words::AtlasParameter;
		Atlas->SamplerType = WordsSampler();
		Atlas->Texture = NoWords;
		UMaterialExpressionMaterialFunctionCall* Read = CastChecked<UMaterialExpressionMaterialFunctionCall>(Make(UMaterialExpressionMaterialFunctionCall::StaticClass()));
		Read->SetMaterialFunction(Words);
		UMaterialEditingLibrary::ConnectMaterialExpressions(Atlas, FString(), Read, TEXT("Atlas"));
		for (const TPair<const TCHAR*, int32>& Each : { TPair<const TCHAR*, int32>(TEXT("Local"), Local), TPair<const TCHAR*, int32>(TEXT("Origin"), Origin),
			TPair<const TCHAR*, int32>(TEXT("Size"), Size) })
		{
			UMaterialExpressionTextureCoordinate* Coordinates = CastChecked<UMaterialExpressionTextureCoordinate>(Make(UMaterialExpressionTextureCoordinate::StaticClass()));
			Coordinates->CoordinateIndex = Each.Value;
			UMaterialEditingLibrary::ConnectMaterialExpressions(Coordinates, FString(), Read, Each.Key);
		}
		UMaterialExpressionConstant* What = CastChecked<UMaterialExpressionConstant>(Make(UMaterialExpressionConstant::StaticClass()));
		What->R = Solid;
		UMaterialEditingLibrary::ConnectMaterialExpressions(What, FString(), Read, TEXT("Solid"));
		UMaterialExpressionScalarParameter* Bolden = CastChecked<UMaterialExpressionScalarParameter>(Make(UMaterialExpressionScalarParameter::StaticClass()));
		Bolden->ParameterName = DreamCity::Words::BoldenParameter;
		Bolden->DefaultValue = DreamCity::Words::Bolden;
		UMaterialEditingLibrary::ConnectMaterialExpressions(Bolden, FString(), Read, TEXT("Bolden"));
		return Read;
	}

	UMaterial* MakeMaster(UObject* Outer, const FName Name, const bool bRoofTiles, UMaterialParameterCollection* Parameters, UMaterialFunction* Weather,
		UMaterialFunction* Words = nullptr, UTexture* NoWords = nullptr, UMaterialFunction* Season = nullptr, const bool bFades = false)
	{
		UMaterial* Material = NewObject<UMaterial>(Outer, Name, RF_Public | RF_Standalone);
		const auto Make = [Material](UClass* Class) { return UMaterialEditingLibrary::CreateMaterialExpression(Material, Class); };
		const auto Scalar = [&Make](const FName Parameter, const float Default)
		{
			UMaterialExpressionScalarParameter* Expression = CastChecked<UMaterialExpressionScalarParameter>(Make(UMaterialExpressionScalarParameter::StaticClass()));
			Expression->ParameterName = Parameter;
			Expression->DefaultValue = Default;
			return Expression;
		};
		const auto Connect = [](UMaterialExpression* From, UMaterialExpression* To, const TCHAR* Input)
		{
			UMaterialEditingLibrary::ConnectMaterialExpressions(From, FString(), To, Input);
		};
		const auto Product = [&Make, &Connect](UMaterialExpression* A, UMaterialExpression* B)
		{
			UMaterialExpression* Expression = Make(UMaterialExpressionMultiply::StaticClass());
			Connect(A, Expression, TEXT("A"));
			Connect(B, Expression, TEXT("B"));
			return Expression;
		};
		const auto Sum = [&Make, &Connect](UMaterialExpression* A, UMaterialExpression* B)
		{
			UMaterialExpression* Expression = Make(UMaterialExpressionAdd::StaticClass());
			Connect(A, Expression, TEXT("A"));
			Connect(B, Expression, TEXT("B"));
			return Expression;
		};
		// Gradient noise over the world, from -1 to 1, with features about 1 / Scale cm across.
		const auto Noise = [&Make](const float Scale, const int32 Levels)
		{
			UMaterialExpressionNoise* Expression = CastChecked<UMaterialExpressionNoise>(Make(UMaterialExpressionNoise::StaticClass()));
			Expression->Scale = Scale;
			Expression->Levels = Levels;
			Expression->NoiseFunction = NOISEFUNCTION_GradientTex;
			Expression->OutputMin = -1.0f;
			Expression->OutputMax = 1.0f;
			return Expression;
		};

		UMaterialExpressionVectorParameter* Colour = CastChecked<UMaterialExpressionVectorParameter>(Make(UMaterialExpressionVectorParameter::StaticClass()));
		Colour->ParameterName = BaseColorName;
		Colour->DefaultValue = FLinearColor(0.5f, 0.5f, 0.5f);

		// Brightness: 1, give or take each variation.
		UMaterialExpressionSubtract* Centred = CastChecked<UMaterialExpressionSubtract>(Make(UMaterialExpressionSubtract::StaticClass()));
		Connect(Make(UMaterialExpressionPerInstanceRandom::StaticClass()), Centred, TEXT("A"));
		Centred->ConstB = 0.5f;
		UMaterialExpressionMultiply* Doubled = CastChecked<UMaterialExpressionMultiply>(Make(UMaterialExpressionMultiply::StaticClass()));
		Connect(Centred, Doubled, TEXT("A"));
		Doubled->ConstB = 2.0f;
		UMaterialExpression* PerInstance = Product(Doubled, Scalar(InstanceVariationName, 0.0f));
		UMaterialExpression* OverWorld = Product(Noise(0.0005f, 2), Scalar(WorldVariationName, 0.0f));
		UMaterialExpression* Mottle = Product(Noise(0.05f, 3), Scalar(GrainName, 0.0f));
		UMaterialExpressionAdd* Brightness = CastChecked<UMaterialExpressionAdd>(Make(UMaterialExpressionAdd::StaticClass()));
		Connect(Sum(Sum(PerInstance, OverWorld), Mottle), Brightness, TEXT("A"));
		Brightness->ConstB = 1.0f;

		// A grammar's Tint, as the instance's custom data 0 to 2; white for a piece without one.
		UMaterialExpressionPerInstanceCustomData3Vector* Tint = CastChecked<UMaterialExpressionPerInstanceCustomData3Vector>(Make(UMaterialExpressionPerInstanceCustomData3Vector::StaticClass()));
		Tint->DataIndex = 0;
		Tint->ConstDefaultValue = FLinearColor::White;

		// And the vertex colour's: white on the kit's own meshes, a tinted piece's tint where the bake made the piece of
		// triangles -- bent, or cut where its tiling ends -- as a surface, which has no custom data. A words master's, a word's
		// ink, as much as Ink says: all of it, or none for chalk, as light whatever its sign inks it.
		UMaterialExpression* Corners = Make(UMaterialExpressionVertexColor::StaticClass());
		if (Words)
		{
			UMaterialExpressionLinearInterpolate* Inked = CastChecked<UMaterialExpressionLinearInterpolate>(Make(UMaterialExpressionLinearInterpolate::StaticClass()));
			Inked->ConstA = 1.0f;
			Connect(Corners, Inked, TEXT("B"));
			Connect(Scalar(InkName, 1.0f), Inked, TEXT("Alpha"));
			Corners = Inked;
		}
		UMaterialExpression* BaseColour = Product(Product(Product(Colour, Brightness), Tint), Corners);

		// A piece's grime, as the instance's custom data 3 says, and how high its origin stands over its ground, 4: none for a
		// piece without, which is drawn as it always was -- its colour times 1, its roughness its own.
		const auto Data = [&Make](const int32 Index, const float Default = 0.0f)
		{
			UMaterialExpressionPerInstanceCustomData* Expression = CastChecked<UMaterialExpressionPerInstanceCustomData>(Make(UMaterialExpressionPerInstanceCustomData::StaticClass()));
			Expression->DataIndex = Index;
			Expression->ConstDefaultValue = Default;
			return Expression;
		};
		UMaterialExpressionTransformPosition* Origin = CastChecked<UMaterialExpressionTransformPosition>(Make(UMaterialExpressionTransformPosition::StaticClass()));
		// The instance's origin: an instanced piece's own, not its mesh component's. Worked out at the vertex, where the
		// instance's own transform is to be had, and carried to the pixel: there instance space is the component's.
		Origin->TransformSourceType = TRANSFORMPOSSOURCE_Instance;
		Origin->TransformType = TRANSFORMPOSSOURCE_TranslatedWorld;
		Origin->Input.Connect(0, Make(UMaterialExpressionConstant3Vector::StaticClass()));
		UMaterialExpressionVertexInterpolator* AtVertex = CastChecked<UMaterialExpressionVertexInterpolator>(Make(UMaterialExpressionVertexInterpolator::StaticClass()));
		AtVertex->Input.Connect(0, Origin);
		UMaterialExpressionWorldPosition* Here = CastChecked<UMaterialExpressionWorldPosition>(Make(UMaterialExpressionWorldPosition::StaticClass()));
		Here->WorldPositionShaderOffset = WPT_CameraRelative;
		UMaterialExpressionSubtract* Rel = CastChecked<UMaterialExpressionSubtract>(Make(UMaterialExpressionSubtract::StaticClass()));
		Connect(Here, Rel, TEXT("A"));
		Connect(AtVertex, Rel, TEXT("B"));
		UMaterialExpressionCustom* Grimed = CastChecked<UMaterialExpressionCustom>(Make(UMaterialExpressionCustom::StaticClass()));
		Grimed->Code = GrimeMask;
		Grimed->OutputType = CMOT_Float1;
		Grimed->Description = TEXT("Grime");
		Grimed->Inputs.Reset();
		{
			const TPair<FName, UMaterialExpression*> Inputs[] = {
				{ TEXT("Grime"), Data(3) },
				{ TEXT("Rise"), Data(4) },
				{ TEXT("Rel"), Rel },
				{ TEXT("Normal"), Make(UMaterialExpressionVertexNormalWS::StaticClass()) },
				{ TEXT("Patch"), Noise(0.006f, 2) },
				{ TEXT("Blot"), Noise(0.03f, 2) },
				{ GrimyName, Scalar(GrimyName, 1.0f) },
				{ GrimeHeightName, Scalar(GrimeHeightName, 170.0f) },
				{ LedgeDustName, Scalar(LedgeDustName, 0.45f) },
			};
			for (const TPair<FName, UMaterialExpression*>& Input : Inputs)
			{
				FCustomInput& Added = Grimed->Inputs.AddDefaulted_GetRef();
				Added.InputName = Input.Key;
				Added.Input.Connect(0, Input.Value);
			}
		}
		// Grime works on the colour before it is lit, so it shows in the sun and in the shade alike: greyed by GrimeWash of it,
		// then darkened towards DirtColour, a dull grey-brown.
		UMaterialExpressionDesaturation* Washed = CastChecked<UMaterialExpressionDesaturation>(Make(UMaterialExpressionDesaturation::StaticClass()));
		Washed->Input.Connect(0, BaseColour);
		Washed->Fraction.Connect(0, Product(Grimed, Scalar(TEXT("GrimeWash"), 0.65f)));
		UMaterialExpressionVectorParameter* Dirt = CastChecked<UMaterialExpressionVectorParameter>(Make(UMaterialExpressionVectorParameter::StaticClass()));
		Dirt->ParameterName = DirtColourName;
		Dirt->DefaultValue = FLinearColor(0.36f, 0.33f, 0.29f);
		UMaterialExpressionLinearInterpolate* Darken = CastChecked<UMaterialExpressionLinearInterpolate>(Make(UMaterialExpressionLinearInterpolate::StaticClass()));
		Darken->ConstA = 1.0f;
		Connect(Dirt, Darken, TEXT("B"));
		Connect(Grimed, Darken, TEXT("Alpha"));
		BaseColour = Product(Washed, Darken);
		UMaterialExpressionLinearInterpolate* Rougher = CastChecked<UMaterialExpressionLinearInterpolate>(Make(UMaterialExpressionLinearInterpolate::StaticClass()));
		Connect(Scalar(RoughnessName, 0.8f), Rougher, TEXT("A"));
		Rougher->ConstB = 1.0f;
		Connect(Product(Grimed, Scalar(TEXT("GrimeRoughness"), 0.6f)), Rougher, TEXT("Alpha"));
		UMaterialExpression* Rough = Rougher;
		// Worn as the round says (RoundWearMask), on the colour before it is lit as grime is: peeled to BareColour, rough, where
		// its skin is gone; dark along a crack; greyed and dimmed by the damage. Nothing in the first round, where all is 0.
		if (Parameters)
		{
			const auto Round = [&Make, Parameters](const FName Parameter)
			{
				UMaterialExpressionCollectionParameter* Expression = CastChecked<UMaterialExpressionCollectionParameter>(Make(UMaterialExpressionCollectionParameter::StaticClass()));
				Expression->Collection = Parameters;
				Expression->ParameterName = Parameter;
				Expression->ParameterId = Parameters->GetParameterId(Parameter);
				return Expression;
			};
			UMaterialExpressionVectorParameter* Bare = CastChecked<UMaterialExpressionVectorParameter>(Make(UMaterialExpressionVectorParameter::StaticClass()));
			Bare->ParameterName = BareColourName;
			Bare->DefaultValue = FLinearColor(0.42f, 0.40f, 0.37f);
			const TArray<TPair<FName, UMaterialExpression*>> WearInputs = {
				{ TEXT("Peel"), Round(DreamCity::RoundLook::Peel) },
				{ TEXT("Cracks"), Round(DreamCity::RoundLook::Cracks) },
				{ TEXT("Damage"), Round(DreamCity::RoundLook::Damage) },
				{ TEXT("PeelNoise"), Noise(0.004f, 3) },
				{ TEXT("PeelFine"), Noise(0.04f, 2) },
				{ TEXT("CrackNoise"), Noise(0.008f, 4) },
				{ TEXT("CrackGate"), Noise(0.002f, 1) },
				{ RoundWearName, Scalar(RoundWearName, 1.0f) },
				{ TEXT("Colour"), BaseColour },
				{ TEXT("Bare"), Bare },
				{ TEXT("Rough"), Rougher },
			};
			const auto Worn = [&Make, &WearInputs](const FString& Code, const ECustomMaterialOutputType Output, const TCHAR* Description)
			{
				UMaterialExpressionCustom* Expression = CastChecked<UMaterialExpressionCustom>(Make(UMaterialExpressionCustom::StaticClass()));
				Expression->Code = Code;
				Expression->OutputType = Output;
				Expression->Description = Description;
				Expression->Inputs.Reset();
				for (const TPair<FName, UMaterialExpression*>& Input : WearInputs)
				{
					FCustomInput& Added = Expression->Inputs.AddDefaulted_GetRef();
					Added.InputName = Input.Key;
					Added.Input.Connect(0, Input.Value);
				}
				return Expression;
			};
			BaseColour = Worn(FString(RoundWearMask) + TEXT(
				"float3 c = lerp(Colour, Bare, Mask.x);\n"
				"c *= 1.0 - 0.7 * Mask.y;\n"
				"float grey = dot(c, float3(0.3, 0.59, 0.11));\n"
				"return lerp(c, grey.xxx, 0.5 * Mask.z) * (1.0 - 0.3 * Mask.z);\n"), CMOT_Float3, TEXT("Round wear"));
			Rough = Worn(FString(RoundWearMask) + TEXT("return lerp(Rough, 1.0, max(Mask.x * 0.6, Mask.z * 0.3));\n"), CMOT_Float1, TEXT("Round wear roughness"));
		}
		UMaterialExpression* TileNormal = nullptr;
		if (bRoofTiles)
		{
			// The tiles, from the texture coordinate: their shade over the colour, their normal.
			UMaterialExpression* UV = Make(UMaterialExpressionTextureCoordinate::StaticClass());
			const TArray<TPair<FName, UMaterialExpression*>> Tiles = {
				{ TEXT("UV"), UV },
				{ TileWidthName, Scalar(TileWidthName, 100.0f) },
				{ CourseName, Scalar(CourseName, 25.0f) },
				{ WavesName, Scalar(WavesName, 0.0f) },
				{ WaveDepthName, Scalar(WaveDepthName, 0.0f) },
				{ CourseLiftName, Scalar(CourseLiftName, 2.0f) },
				{ JointName, Scalar(JointName, 0.0f) },
				{ StaggerName, Scalar(StaggerName, 0.0f) },
				{ TroughShadeName, Scalar(TroughShadeName, 0.0f) },
				{ LapShadeName, Scalar(LapShadeName, 0.3f) },
				{ JointShadeName, Scalar(JointShadeName, 0.0f) },
				{ TileVariationName, Scalar(TileVariationName, 0.0f) },
			};
			const auto Custom = [&Make, &Tiles](const FString& Code, const ECustomMaterialOutputType Output, const TCHAR* Description)
			{
				UMaterialExpressionCustom* Expression = CastChecked<UMaterialExpressionCustom>(Make(UMaterialExpressionCustom::StaticClass()));
				Expression->Code = Code;
				Expression->OutputType = Output;
				Expression->Description = Description;
				Expression->Inputs.Reset();
				for (const TPair<FName, UMaterialExpression*>& Input : Tiles)
				{
					FCustomInput& Added = Expression->Inputs.AddDefaulted_GetRef();
					Added.InputName = Input.Key;
					Added.Input.Connect(0, Input.Value);
				}
				return Expression;
			};
			BaseColour = Product(BaseColour, Custom(FString(RoofPlace) + RoofShade, CMOT_Float1, TEXT("Tile shade")));
			TileNormal = Custom(FString(RoofPlace) + RoofNormal, CMOT_Float3, TEXT("Tile normal"));
		}
		// The weather (CreateWeatherFunction), on the colour before it is lit, a tiled roof's tiles smoothed under water or snow:
		// how wet, how glossy and how snowy as the master's parameters say, how high the piece stands as its custom data 4 says.
		// Nothing while the collection's weather is 0, so a surface under no weather is drawn as it was, to the pixel.
		UMaterialExpression* Roughness = Rough;
		FString ColourPin;
		FString RoughnessPin;
		FString NormalPin;
		// The season (CreateSeasonFunction) first, so the weather lies over it: a plant's colour as its static switch Seasonal and
		// its tints say, the fallen leaves as Littered and its LitterAmount say -- both off unless an instance says, so a surface of
		// neither is drawn as it was, to the pixel.
		if (Season)
		{
			UMaterialExpressionMaterialFunctionCall* Seasoning = CallWeather(Material, Season);
			const auto Flag = [&Make](const FName Parameter, const bool bDefault = false)
			{
				UMaterialExpressionStaticBoolParameter* Expression = CastChecked<UMaterialExpressionStaticBoolParameter>(Make(UMaterialExpressionStaticBoolParameter::StaticClass()));
				Expression->ParameterName = Parameter;
				Expression->DefaultValue = bDefault;
				return Expression;
			};
			const auto Vector = [&Make](const FName Parameter)
			{
				UMaterialExpressionVectorParameter* Expression = CastChecked<UMaterialExpressionVectorParameter>(Make(UMaterialExpressionVectorParameter::StaticClass()));
				Expression->ParameterName = Parameter;
				Expression->DefaultValue = FLinearColor::White;
				return Expression;
			};
			const TPair<FName, UMaterialExpression*> Inputs[] = {
				{ TEXT("BaseColor"), BaseColour },
				{ TEXT("Roughness"), Rough },
				{ TEXT("Normal"), TileNormal },
				{ TEXT("Rel"), Rel },
				{ TEXT("Rise"), Data(4, -100000.0f) },
				{ TEXT("Foliage"), Flag(SeasonalName) },
				{ TEXT("Ground"), Flag(LitteredName) },
				{ SeasonedName, Scalar(SeasonedName, 1.0f) },
				{ SpringTintName, Vector(SpringTintName) },
				{ SummerTintName, Vector(SummerTintName) },
				{ AutumnTintName, Vector(AutumnTintName) },
				{ WinterTintName, Vector(WinterTintName) },
				{ SpringLeavesName, Scalar(SpringLeavesName, 1.0f) },
				{ SummerLeavesName, Scalar(SummerLeavesName, 1.0f) },
				{ AutumnLeavesName, Scalar(AutumnLeavesName, 1.0f) },
				{ WinterLeavesName, Scalar(WinterLeavesName, 1.0f) },
				{ SeasonShiftName, Scalar(SeasonShiftName, 0.0f) },
				{ SeasonSpreadName, Scalar(SeasonSpreadName, 0.0f) },
				{ ClumpSpreadName, Scalar(ClumpSpreadName, 0.0f) },
				{ ClumpSizeName, Scalar(ClumpSizeName, 40.0f) },
				{ LitterAmountName, Scalar(LitterAmountName, 1.0f) },
				{ GutterName, Scalar(GutterName, 0.0f) },
				{ LitterFootName, Scalar(LitterFootName, 0.35f) },
				{ LitterTintName, Vector(LitterTintName) },
				// The trodden ground: fallen leaves pushed aside wherever they lie, a lawn pressed where an instance says.
				{ TroddenName, Flag(TroddenName, true) },
				{ TrampledName, Flag(TrampledName) },
				{ PushDistanceName, Scalar(PushDistanceName, 40.0f) },
				{ PileUpName, Scalar(PileUpName, 0.5f) },
				{ LeafRecoverName, Scalar(LeafRecoverName, 60.0f) },
				{ TrampleDarkenName, Scalar(TrampleDarkenName, 0.3f) },
				{ TrampleRecoverName, Scalar(TrampleRecoverName, 20.0f) },
			};
			for (const TPair<FName, UMaterialExpression*>& Input : Inputs)
			{
				if (Input.Value)
				{
					Connect(Input.Value, Seasoning, *Input.Key.ToString());
				}
			}
			BaseColour = Seasoning;
			ColourPin = TEXT("BaseColor");
			Roughness = Seasoning;
			RoughnessPin = TEXT("Roughness");
			if (TileNormal)
			{
				TileNormal = Seasoning;
				NormalPin = TEXT("Normal");
			}
		}
		if (Weather)
		{
			UMaterialExpressionMaterialFunctionCall* Weathering = CallWeather(Material, Weather);
			UMaterialExpressionVectorParameter* SnowColour = CastChecked<UMaterialExpressionVectorParameter>(Make(UMaterialExpressionVectorParameter::StaticClass()));
			SnowColour->ParameterName = TEXT("SnowColour");
			SnowColour->DefaultValue = FLinearColor(0.86f, 0.88f, 0.92f);
			// What it is under the season, or as it is with none.
			UMaterialEditingLibrary::ConnectMaterialExpressions(BaseColour, ColourPin, Weathering, TEXT("BaseColor"));
			UMaterialEditingLibrary::ConnectMaterialExpressions(Roughness, RoughnessPin, Weathering, TEXT("Roughness"));
			if (TileNormal)
			{
				UMaterialEditingLibrary::ConnectMaterialExpressions(TileNormal, NormalPin, Weathering, TEXT("Normal"));
			}
			const TPair<const TCHAR*, UMaterialExpression*> Inputs[] = {
				{ TEXT("Rel"), Rel },
				{ TEXT("Rise"), Data(4, -100000.0f) },
				{ TEXT("Weathered"), Scalar(WeatheredName, 1.0f) },
				{ TEXT("WetDarken"), Scalar(TEXT("WetDarken"), 0.6f) },
				{ TEXT("WetRoughness"), Scalar(TEXT("WetRoughness"), 0.6f) },
				{ TEXT("FilmRoughness"), Scalar(TEXT("FilmRoughness"), 0.06f) },
				{ TEXT("SnowColour"), SnowColour },
				{ TEXT("SnowRoughness"), Scalar(TEXT("SnowRoughness"), 0.7f) },
				{ TEXT("SnowFoot"), Scalar(TEXT("SnowFoot"), 0.35f) },
			};
			for (const TPair<const TCHAR*, UMaterialExpression*>& Input : Inputs)
			{
				if (Input.Value)
				{
					Connect(Input.Value, Weathering, Input.Key);
				}
			}
			BaseColour = Weathering;
			ColourPin = TEXT("BaseColor");
			Roughness = Weathering;
			RoughnessPin = TEXT("Roughness");
			if (TileNormal)
			{
				TileNormal = Weathering;
				NormalPin = TEXT("Normal");
			}
		}
		if (TileNormal)
		{
			UMaterialEditingLibrary::ConnectMaterialProperty(TileNormal, NormalPin, MP_Normal);
		}
		UMaterialEditingLibrary::ConnectMaterialProperty(BaseColour, ColourPin, MP_BaseColor);
		// Light of its own, a lamp's: its colour times Emissive, none by default; and at night, as the collection's Night
		// says, NightColour times NightGlow where the piece is lit.
		UMaterialExpression* Glow = Product(Colour, Scalar(EmissiveName, 0.0f));
		if (Parameters)
		{
			UMaterialExpressionCollectionParameter* Night = CastChecked<UMaterialExpressionCollectionParameter>(Make(UMaterialExpressionCollectionParameter::StaticClass()));
			Night->Collection = Parameters;
			Night->ParameterName = DreamCity::Night::Parameter;
			Night->ParameterId = Parameters->GetParameterId(DreamCity::Night::Parameter);
			// A window's light, as the instance's custom data 5 to 7, and its rise, 4: none for a piece that is no window, which
			// is lit as before. The hour the window is lit by is the collection's.
			UMaterialExpressionPerInstanceCustomData3Vector* Light = CastChecked<UMaterialExpressionPerInstanceCustomData3Vector>(Make(UMaterialExpressionPerInstanceCustomData3Vector::StaticClass()));
			Light->DataIndex = 5;
			Light->ConstDefaultValue = FLinearColor::Black;
			UMaterialExpressionCollectionParameter* Hour = CastChecked<UMaterialExpressionCollectionParameter>(Make(UMaterialExpressionCollectionParameter::StaticClass()));
			Hour->Collection = Parameters;
			Hour->ParameterName = DreamCity::Night::HourParameter;
			Hour->ParameterId = Parameters->GetParameterId(DreamCity::Night::HourParameter);
			UMaterialExpressionCustom* Lit = CastChecked<UMaterialExpressionCustom>(Make(UMaterialExpressionCustom::StaticClass()));
			Lit->Code = DreamCity::Night::WindowLitCode() + NightLit;
			Lit->OutputType = CMOT_Float1;
			Lit->Description = TEXT("Lit at night");
			Lit->Inputs.Reset();
			const TPair<FName, UMaterialExpression*> Inputs[] = {
				{ TEXT("Random"), Make(UMaterialExpressionPerInstanceRandom::StaticClass()) },
				{ TEXT("Shade"), Make(UMaterialExpressionVertexColor::StaticClass()) },
				{ TEXT("Share"), Scalar(NightShareName, 1.0f) },
				{ TEXT("Night"), Night },
				{ TEXT("Light"), Light },
				{ TEXT("Rise"), Data(4) },
				{ TEXT("Hour"), Hour },
			};
			for (const TPair<FName, UMaterialExpression*>& Input : Inputs)
			{
				FCustomInput& Added = Lit->Inputs.AddDefaulted_GetRef();
				Added.InputName = Input.Key;
				// The vertex colour's alpha is its fifth output.
				Added.Input.Connect(Input.Key == TEXT("Shade") ? 4 : 0, Input.Value);
			}
			UMaterialExpressionVectorParameter* NightColour = CastChecked<UMaterialExpressionVectorParameter>(Make(UMaterialExpressionVectorParameter::StaticClass()));
			NightColour->ParameterName = NightColourName;
			NightColour->DefaultValue = FLinearColor::White;
			// A window's colour as what it is in says; anything else's NightColour.
			UMaterialExpressionCustom* LitColour = CastChecked<UMaterialExpressionCustom>(Make(UMaterialExpressionCustom::StaticClass()));
			LitColour->Code = DreamCity::Night::WindowColourCode() + TEXT("return WindowColour;\n");
			LitColour->OutputType = CMOT_Float3;
			LitColour->Description = TEXT("Night colour");
			LitColour->Inputs.Reset();
			for (const TPair<FName, UMaterialExpression*>& Input : { TPair<FName, UMaterialExpression*>(TEXT("Light"), Light), TPair<FName, UMaterialExpression*>(TEXT("NightColour"), NightColour) })
			{
				FCustomInput& Added = LitColour->Inputs.AddDefaulted_GetRef();
				Added.InputName = Input.Key;
				Added.Input.Connect(0, Input.Value);
			}
			// As brightly as the city has what it is: a window, a shop's front or sign, a street lamp.
			const auto Collected = [&Make, Parameters](const FName Parameter)
			{
				UMaterialExpressionCollectionParameter* Expression = CastChecked<UMaterialExpressionCollectionParameter>(Make(UMaterialExpressionCollectionParameter::StaticClass()));
				Expression->Collection = Parameters;
				Expression->ParameterName = Parameter;
				Expression->ParameterId = Parameters->GetParameterId(Parameter);
				return Expression;
			};
			UMaterialExpressionCustom* Bright = CastChecked<UMaterialExpressionCustom>(Make(UMaterialExpressionCustom::StaticClass()));
			Bright->Code = DreamCity::Night::GlowCode();
			Bright->OutputType = CMOT_Float1;
			Bright->Description = TEXT("Night glow");
			Bright->Inputs.Reset();
			const TPair<FName, UMaterialExpression*> Factors[] = {
				{ TEXT("Group"), Scalar(NightGroupName, DreamCity::Night::WindowGroup) },
				{ TEXT("Light"), Light },
				{ TEXT("ShopGlow"), Collected(DreamCity::Night::ShopGlowParameter) },
				{ TEXT("WindowGlow"), Collected(DreamCity::Night::WindowGlowParameter) },
				{ TEXT("LampGlow"), Collected(DreamCity::Night::LampGlowParameter) },
			};
			for (const TPair<FName, UMaterialExpression*>& Input : Factors)
			{
				FCustomInput& Added = Bright->Inputs.AddDefaulted_GetRef();
				Added.InputName = Input.Key;
				Added.Input.Connect(0, Input.Value);
			}
			// Tinted by its corners' colour, and its instance's tint, as much as NightTint says: a brand's letters lit in its colour,
			// written as triangles or quads, or raised and instanced (City.md, Raised signs). A surface's tint is white.
			UMaterialExpressionLinearInterpolate* Tinted = CastChecked<UMaterialExpressionLinearInterpolate>(Make(UMaterialExpressionLinearInterpolate::StaticClass()));
			Connect(LitColour, Tinted, TEXT("A"));
			Connect(Product(Product(LitColour, Make(UMaterialExpressionVertexColor::StaticClass())), Tint), Tinted, TEXT("B"));
			Connect(Scalar(NightTintName, 0.0f), Tinted, TEXT("Alpha"));
			Glow = Sum(Glow, Product(Product(Product(Tinted, Scalar(NightGlowName, 0.0f)), Lit), Bright));
		}
		// A piece shown by its shop's hours where its instance says so (the static switch ShownByShop, off unless said): what of
		// it hangs below its pivot -- a shutter's slats -- drawn up to it as its shop opens, all of it as it is open, down as it
		// shuts (DreamCity::Life::ShownAt; Life.md, Shutters). Off, no offset at all.
		if (Parameters)
		{
			UMaterialExpressionPerInstanceCustomData3Vector* ShopLight = CastChecked<UMaterialExpressionPerInstanceCustomData3Vector>(Make(UMaterialExpressionPerInstanceCustomData3Vector::StaticClass()));
			ShopLight->DataIndex = 5;
			ShopLight->ConstDefaultValue = FLinearColor::Black;
			UMaterialExpressionCollectionParameter* ShopHour = CastChecked<UMaterialExpressionCollectionParameter>(Make(UMaterialExpressionCollectionParameter::StaticClass()));
			ShopHour->Collection = Parameters;
			ShopHour->ParameterName = DreamCity::Night::HourParameter;
			ShopHour->ParameterId = Parameters->GetParameterId(DreamCity::Night::HourParameter);
			UMaterialExpressionCustom* Shown = CastChecked<UMaterialExpressionCustom>(Make(UMaterialExpressionCustom::StaticClass()));
			Shown->Code = DreamCity::Life::ShownCode();
			Shown->OutputType = CMOT_Float1;
			Shown->Description = TEXT("Shown by its shop");
			Shown->Inputs.Reset();
			for (const TPair<FName, UMaterialExpression*>& Input : { TPair<FName, UMaterialExpression*>(TEXT("Light"), ShopLight), TPair<FName, UMaterialExpression*>(TEXT("Hour"), ShopHour) })
			{
				FCustomInput& Added = Shown->Inputs.AddDefaulted_GetRef();
				Added.InputName = Input.Key;
				Added.Input.Connect(0, Input.Value);
			}
			UMaterialExpressionTransformPosition* Pivot = CastChecked<UMaterialExpressionTransformPosition>(Make(UMaterialExpressionTransformPosition::StaticClass()));
			Pivot->TransformSourceType = TRANSFORMPOSSOURCE_Instance;
			Pivot->TransformType = TRANSFORMPOSSOURCE_TranslatedWorld;
			Pivot->Input.Connect(0, Make(UMaterialExpressionConstant3Vector::StaticClass()));
			UMaterialExpressionWorldPosition* Vertex = CastChecked<UMaterialExpressionWorldPosition>(Make(UMaterialExpressionWorldPosition::StaticClass()));
			Vertex->WorldPositionShaderOffset = WPT_CameraRelativeNoOffsets;
			UMaterialExpressionCustom* Drawn = CastChecked<UMaterialExpressionCustom>(Make(UMaterialExpressionCustom::StaticClass()));
			Drawn->Code = TEXT("return float3(0.0, 0.0, max(Pivot.z - Vertex.z, 0.0) * (1.0 - saturate(Shown)));\n");
			Drawn->OutputType = CMOT_Float3;
			Drawn->Description = TEXT("Drawn up as its shop opens");
			Drawn->Inputs.Reset();
			for (const TPair<FName, UMaterialExpression*>& Input : { TPair<FName, UMaterialExpression*>(TEXT("Pivot"), Pivot), TPair<FName, UMaterialExpression*>(TEXT("Vertex"), Vertex),
					 TPair<FName, UMaterialExpression*>(TEXT("Shown"), Shown) })
			{
				FCustomInput& Added = Drawn->Inputs.AddDefaulted_GetRef();
				Added.InputName = Input.Key;
				Added.Input.Connect(0, Input.Value);
			}
			UMaterialExpressionStaticSwitchParameter* ByShop = CastChecked<UMaterialExpressionStaticSwitchParameter>(Make(UMaterialExpressionStaticSwitchParameter::StaticClass()));
			ByShop->ParameterName = ShownByShopName;
			ByShop->DefaultValue = false;
			ByShop->A.Connect(0, Drawn);
			ByShop->B.Connect(0, Make(UMaterialExpressionConstant3Vector::StaticClass()));
			UMaterialEditingLibrary::ConnectMaterialProperty(ByShop, FString(), MP_WorldPositionOffset);
		}
		UMaterialEditingLibrary::ConnectMaterialProperty(Glow, FString(), MP_EmissiveColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Roughness, RoughnessPin, MP_Roughness);
		UMaterialEditingLibrary::ConnectMaterialProperty(Scalar(MetallicName, 0.0f), FString(), MP_Metallic);
		UMaterialEditingLibrary::ConnectMaterialProperty(Scalar(SpecularName, 0.5f), FString(), MP_Specular);
		// A sign's letters read from its city's atlas of words: its quad's corners where they fall in the word's cell (its first
		// texture coordinates, in metres as a surface's are, a cell 1 across) and the cell (its second and third), masked where
		// the glyphs are not, clipped at their edge; whole with no atlas, as their triangles are.
		// A raised sign's letters near, its quad far, one handing over to the other over WordsNearFade within WordsNear (City.md,
		// Raised signs): how far into the hand-over a pixel is, 0 nearer than it, 1 past it -- the camera's distance from the pixel,
		// each the same at the same pixel. A words' master none says the distance of draws its quads at any distance, as far
		// past it as anything is; the raised letters' master hands over where they are culled, DreamCity::RaisedNear.
		UMaterialExpression* Shown = nullptr;
		if (Words || bFades)
		{
			UMaterialExpressionDistance* Far = CastChecked<UMaterialExpressionDistance>(Make(UMaterialExpressionDistance::StaticClass()));
			Connect(Make(UMaterialExpressionCameraPositionWS::StaticClass()), Far, TEXT("A"));
			Connect(Make(UMaterialExpressionWorldPosition::StaticClass()), Far, TEXT("B"));
			UMaterialExpressionSubtract* Past = CastChecked<UMaterialExpressionSubtract>(Make(UMaterialExpressionSubtract::StaticClass()));
			Connect(Far, Past, TEXT("A"));
			Connect(Scalar(FName(DreamCity::Words::NearParameter), Words ? 0.0f : DreamCity::RaisedNear), Past, TEXT("B"));
			UMaterialExpression* Width = Scalar(FName(DreamCity::Words::NearFadeParameter), DreamCity::RaisedFade);
			UMaterialExpressionDivide* Ramp = CastChecked<UMaterialExpressionDivide>(Make(UMaterialExpressionDivide::StaticClass()));
			Connect(Sum(Past, Width), Ramp, TEXT("A"));
			Connect(Width, Ramp, TEXT("B"));
			UMaterialExpressionSaturate* Saturated = CastChecked<UMaterialExpressionSaturate>(Make(UMaterialExpressionSaturate::StaticClass()));
			Saturated->Input.Connect(0, Ramp);
			Shown = Saturated;
		}
		// That dithered across the screen and from frame to frame, kept past 0.5 -- clipped as a masked material is -- where the
		// noise there is over 1 less it, the quad, or under 1 less it, the letters: each pixel kept by one of them, so the
		// hand-over neither thins nor doubles the sign.
		const auto Dithered = [&Make, Shown](const bool bQuad)
		{
			UMaterialExpressionCustom* Dither = CastChecked<UMaterialExpressionCustom>(Make(UMaterialExpressionCustom::StaticClass()));
			Dither->Code = bQuad ? TEXT("return Value + InterleavedGradientNoise(Parameters.SvPosition.xy, View.StateFrameIndexMod8) - 0.5;\n")
								 : TEXT("return 1.5 - Value - InterleavedGradientNoise(Parameters.SvPosition.xy, View.StateFrameIndexMod8);\n");
			Dither->OutputType = CMOT_Float1;
			Dither->Description = bQuad ? TEXT("Dithered quad") : TEXT("Dithered letters");
			Dither->Inputs.Reset();
			FCustomInput& Input = Dither->Inputs.AddDefaulted_GetRef();
			Input.InputName = TEXT("Value");
			Input.Input.Connect(0, Shown);
			return Dither;
		};
		if (Words)
		{
			// Its branches fed as themselves: the editor names them by what they test ("A > B"), not as they are called.
			UMaterialExpressionIf* Kept = CastChecked<UMaterialExpressionIf>(Make(UMaterialExpressionIf::StaticClass()));
			Kept->A.Connect(0, Dithered(/*bQuad=*/true));
			Kept->ConstB = 0.5f;
			UMaterialExpressionMaterialFunctionCall* Read = ReadWords(Material, Words, NoWords, 0, 1, 2, 1.0f);
			const int32 Coverage = OutputOf(Read, TEXT("Coverage"));
			Kept->AGreaterThanB.Connect(Coverage, Read);
			Kept->AEqualsB.Connect(Coverage, Read);
			UMaterialExpressionConstant* None = CastChecked<UMaterialExpressionConstant>(Make(UMaterialExpressionConstant::StaticClass()));
			None->R = 0.0f;
			Kept->ALessThanB.Connect(0, None);
			UMaterialEditingLibrary::ConnectMaterialProperty(Kept, FString(), MP_OpacityMask);
			Material->BlendMode = BLEND_Masked;
			Material->OpacityMaskClipValue = 0.5f;
		}
		else if (bFades)
		{
			// Raised letters, near alone: gone by where their instances are culled (DreamCity::ApplyCullDistance).
			UMaterialEditingLibrary::ConnectMaterialProperty(Dithered(/*bQuad=*/false), FString(), MP_OpacityMask);
			Material->BlendMode = BLEND_Masked;
			Material->OpacityMaskClipValue = 0.5f;
		}
		UMaterialEditingLibrary::LayoutMaterialExpressions(Material);

		// What draws it: kit pieces are instanced and Nanite. A game cannot add a usage to a material it loads, and
		// draws the default material instead.
		Material->SetUsageByFlag(MATUSAGE_InstancedStaticMeshes, true);
		Material->SetUsageByFlag(MATUSAGE_Nanite, true);
		Material->PreEditChange(nullptr);
		Material->PostEditChange();
		return Material;
	}

	UMaterial* CreateDecalMaster(UObject* Outer, const FName Name, UMaterialFunction* Weather)
	{
		UMaterial* Material = NewObject<UMaterial>(Outer, Name, RF_Public | RF_Standalone);
		Material->MaterialDomain = MD_DeferredDecal;
		Material->BlendMode = BLEND_Translucent;
		const auto Make = [Material](UClass* Class) { return UMaterialEditingLibrary::CreateMaterialExpression(Material, Class); };
		const auto Scalar = [&Make](const FName Parameter, const float Default)
		{
			UMaterialExpressionScalarParameter* Expression = CastChecked<UMaterialExpressionScalarParameter>(Make(UMaterialExpressionScalarParameter::StaticClass()));
			Expression->ParameterName = Parameter;
			Expression->DefaultValue = Default;
			return Expression;
		};
		const auto Constant = [&Make](const float Value)
		{
			UMaterialExpressionConstant* Expression = CastChecked<UMaterialExpressionConstant>(Make(UMaterialExpressionConstant::StaticClass()));
			Expression->R = Value;
			return Expression;
		};
		const auto Connect = [](UMaterialExpression* From, UMaterialExpression* To, const TCHAR* Input)
		{
			UMaterialEditingLibrary::ConnectMaterialExpressions(From, FString(), To, Input);
		};
		const auto Product = [&Make, &Connect](UMaterialExpression* A, UMaterialExpression* B)
		{
			UMaterialExpression* Expression = Make(UMaterialExpressionMultiply::StaticClass());
			Connect(A, Expression, TEXT("A"));
			Connect(B, Expression, TEXT("B"));
			return Expression;
		};
		const auto Sum = [&Make, &Connect](UMaterialExpression* A, UMaterialExpression* B)
		{
			UMaterialExpression* Expression = Make(UMaterialExpressionAdd::StaticClass());
			Connect(A, Expression, TEXT("A"));
			Connect(B, Expression, TEXT("B"));
			return Expression;
		};
		const auto Noise = [&Make](const float Scale, const int32 Levels)
		{
			UMaterialExpressionNoise* Expression = CastChecked<UMaterialExpressionNoise>(Make(UMaterialExpressionNoise::StaticClass()));
			Expression->Scale = Scale;
			Expression->Levels = Levels;
			Expression->NoiseFunction = NOISEFUNCTION_GradientTex;
			Expression->OutputMin = -1.0f;
			Expression->OutputMax = 1.0f;
			return Expression;
		};

		// Its colour, mottled finely over the world; its roughness. No normal is written: what it lies on keeps its bumps.
		UMaterialExpressionVectorParameter* Colour = CastChecked<UMaterialExpressionVectorParameter>(Make(UMaterialExpressionVectorParameter::StaticClass()));
		Colour->ParameterName = BaseColorName;
		Colour->DefaultValue = FLinearColor(0.01f, 0.01f, 0.01f);
		UMaterialEditingLibrary::ConnectMaterialProperty(Product(Colour, Sum(Constant(1.0f), Product(Noise(0.05f, 3), Scalar(GrainName, 0.15f)))), FString(), MP_BaseColor);

		// Under the weather (CreateWeatherFunction), as it lies on the flat ground the decal lies on: wet as the ground round it
		// is, as smooth as its film of water at the most.
		UMaterialExpressionMaterialFunctionCall* Weathering = CallWeather(Material, Weather);
		UMaterialExpressionConstant3Vector* Up = CastChecked<UMaterialExpressionConstant3Vector>(Make(UMaterialExpressionConstant3Vector::StaticClass()));
		Up->Constant = FLinearColor(0.0f, 0.0f, 1.0f);
		Connect(Up, Weathering, TEXT("SurfaceNormal"));
		const auto Custom = [&Make](const TCHAR* Description, const FString& Code, const TConstArrayView<TPair<FName, UMaterialExpression*>> Inputs)
		{
			UMaterialExpressionCustom* Expression = CastChecked<UMaterialExpressionCustom>(Make(UMaterialExpressionCustom::StaticClass()));
			Expression->OutputType = CMOT_Float1;
			Expression->Description = Description;
			Expression->Code = Code;
			Expression->Inputs.Reset();
			for (const TPair<FName, UMaterialExpression*>& Input : Inputs)
			{
				FCustomInput& Each = Expression->Inputs.AddDefaulted_GetRef();
				Each.InputName = Input.Key;
				Each.Input.Connect(0, Input.Value);
			}
			return Expression;
		};
		const TPair<FName, UMaterialExpression*> Smooth[] = { { TEXT("Roughness"), Scalar(RoughnessName, 0.4f) } };
		UMaterialExpressionCustom* Wetted = Custom(TEXT("Wet"), TEXT("return lerp(Roughness, min(Roughness, 0.08), Wet);\n"), Smooth);
		FeedFrom(Wetted, TEXT("Wet"), Weathering, TEXT("Wet"));
		UMaterialEditingLibrary::ConnectMaterialProperty(Wetted, FString(), MP_Roughness);

		// How much of it there is: Opacity inside its shape -- round, square or a strip across X, from the piece's texture,
		// solid to Softness of the way from its edge and gone at it -- the edge ragged by a noise over the world, and flecked
		// finer within, so no two pieces are the same shape. A puddle (Pool) spreads as the collection's Puddles says, from its
		// deepest part, its middle, outwards, each piece as far as a draw of its own -- filling most of the piece but no further
		// than a line round its corners and short of its edge, ragged as its own edge is, so that however far it spreads it never
		// shows the piece's square; what it covered dry it covers still. Where snow lies over the ground none of it shows. None of
		// that while the weather is 0: the shape is as it was, to the pixel.
		const FString Shaped = FString(TEXT(
			"float2 p = float2(UV.x, -UV.y) * 2.0 - 1.0;\n"
			"float r = lerp(length(p), max(abs(p.x), abs(p.y)), Square);\n"
			"r = lerp(r, abs(p.x), Streak);\n"
			"float edge = 1.0 - r + Ragged * Coarse * 0.5;\n"
			"float fleck = 1.0 - 0.25 * Ragged * saturate(Fine);\n"
			"float a = saturate(edge / max(Softness, 0.01)) * fleck;\n"
			"float spread = Pool * saturate(Puddles) * (0.7 + 0.6 * Random);\n"
			"float2 q = p * p;\n"
			"float rounded = sqrt(sqrt(q.x * q.x + q.y * q.y));\n"
			"float reach = 0.9 + 0.06 * Coarse + 0.04 * Fine;\n"
			"a = max(a, saturate((edge + spread) / max(Softness, 0.01)) * fleck * saturate((reach - rounded) / 0.1));\n"
			"return saturate(a * Opacity) * (1.0 - Snowed);\n"));
		const TPair<FName, UMaterialExpression*> Inputs[] = {
			{ TEXT("UV"), Make(UMaterialExpressionTextureCoordinate::StaticClass()) },
			{ TEXT("Coarse"), Noise(0.012f, 2) },
			{ TEXT("Fine"), Noise(0.08f, 2) },
			{ TEXT("Opacity"), Scalar(TEXT("Opacity"), 0.85f) },
			{ TEXT("Square"), Scalar(TEXT("Square"), 0.0f) },
			{ TEXT("Streak"), Scalar(TEXT("Streak"), 0.0f) },
			{ TEXT("Softness"), Scalar(TEXT("Softness"), 0.4f) },
			{ TEXT("Ragged"), Scalar(TEXT("Ragged"), 0.45f) },
			{ TEXT("Pool"), Scalar(TEXT("Pool"), 0.0f) },
			{ TEXT("Random"), Make(UMaterialExpressionPerInstanceRandom::StaticClass()) },
		};
		UMaterialExpressionCustom* Shape = Custom(TEXT("Decal shape"), Shaped, Inputs);
		FeedFrom(Shape, TEXT("Puddles"), Weathering, TEXT("Puddles"));
		FeedFrom(Shape, TEXT("Snowed"), Weathering, TEXT("Snow"));
		UMaterialEditingLibrary::ConnectMaterialProperty(Shape, FString(), MP_Opacity);
		UMaterialEditingLibrary::LayoutMaterialExpressions(Material);

		// Drawn by the kit's instanced pieces as well as by surfaces a bake makes.
		Material->SetUsageByFlag(MATUSAGE_InstancedStaticMeshes, true);
		Material->PreEditChange(nullptr);
		Material->PostEditChange();
		return Material;
	}

	UMaterialInstanceConstant* CreateDecalInstance(UObject* Outer, const FName Name, UMaterialInterface* Master, const FDecalLook& Look)
	{
		UMaterialInstanceConstant* Instance = NewObject<UMaterialInstanceConstant>(Outer, Name, RF_Public | RF_Standalone);
		Instance->SetParentEditorOnly(Master);
		Instance->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(BaseColorName), FLinearColor::FromSRGBColor(Look.Colour));
		Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(RoughnessName), Look.Roughness);
		Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(GrainName), Look.Grain);
		const TPair<const TCHAR*, float> Values[] = {
			{ TEXT("Opacity"), Look.Opacity }, { TEXT("Square"), Look.Square }, { TEXT("Streak"), Look.Streak }, { TEXT("Softness"), Look.Softness }, { TEXT("Ragged"), Look.Ragged },
		};
		for (const TPair<const TCHAR*, float>& Value : Values)
		{
			Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(Value.Key), Value.Value);
		}
		if (Look.Pool != 0.0f)
		{
			Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("Pool")), Look.Pool);
		}
		Instance->PostEditChange();
		return Instance;
	}

	UMaterial* CreatePaintMaster(UObject* Outer, const FName Name, UMaterialFunction* Weather)
	{
		UMaterial* Material = NewObject<UMaterial>(Outer, Name, RF_Public | RF_Standalone);
		Material->MaterialDomain = MD_DeferredDecal;
		Material->BlendMode = BLEND_Translucent;
		const auto Make = [Material](UClass* Class) { return UMaterialEditingLibrary::CreateMaterialExpression(Material, Class); };
		const auto Scalar = [&Make](const FName Parameter, const float Default)
		{
			UMaterialExpressionScalarParameter* Expression = CastChecked<UMaterialExpressionScalarParameter>(Make(UMaterialExpressionScalarParameter::StaticClass()));
			Expression->ParameterName = Parameter;
			Expression->DefaultValue = Default;
			return Expression;
		};
		const auto Constant = [&Make](const float Value)
		{
			UMaterialExpressionConstant* Expression = CastChecked<UMaterialExpressionConstant>(Make(UMaterialExpressionConstant::StaticClass()));
			Expression->R = Value;
			return Expression;
		};
		const auto Connect = [](UMaterialExpression* From, UMaterialExpression* To, const TCHAR* Input)
		{
			UMaterialEditingLibrary::ConnectMaterialExpressions(From, FString(), To, Input);
		};
		const auto Product = [&Make, &Connect](UMaterialExpression* A, UMaterialExpression* B)
		{
			UMaterialExpression* Expression = Make(UMaterialExpressionMultiply::StaticClass());
			Connect(A, Expression, TEXT("A"));
			Connect(B, Expression, TEXT("B"));
			return Expression;
		};
		const auto Sum = [&Make, &Connect](UMaterialExpression* A, UMaterialExpression* B)
		{
			UMaterialExpression* Expression = Make(UMaterialExpressionAdd::StaticClass());
			Connect(A, Expression, TEXT("A"));
			Connect(B, Expression, TEXT("B"));
			return Expression;
		};
		const auto Noise = [&Make](const float Scale, const int32 Levels)
		{
			UMaterialExpressionNoise* Expression = CastChecked<UMaterialExpressionNoise>(Make(UMaterialExpressionNoise::StaticClass()));
			Expression->Scale = Scale;
			Expression->Levels = Levels;
			Expression->NoiseFunction = NOISEFUNCTION_GradientTex;
			Expression->OutputMin = -1.0f;
			Expression->OutputMax = 1.0f;
			return Expression;
		};

		// Its colour, mottled finely over the world; smoother than what it lies on, which keeps its bumps: no normal is written.
		// Under the weather (CreateWeatherFunction), as it lies on the flat carriageway: wet, darker and as smooth as the wet
		// carriageway's film; none of it while the weather is 0.
		UMaterialExpressionVectorParameter* Colour = CastChecked<UMaterialExpressionVectorParameter>(Make(UMaterialExpressionVectorParameter::StaticClass()));
		Colour->ParameterName = BaseColorName;
		Colour->DefaultValue = FLinearColor(0.7f, 0.7f, 0.65f);
		UMaterialExpressionMaterialFunctionCall* Weathering = CallWeather(Material, Weather);
		UMaterialExpressionConstant3Vector* Up = CastChecked<UMaterialExpressionConstant3Vector>(Make(UMaterialExpressionConstant3Vector::StaticClass()));
		Up->Constant = FLinearColor(0.0f, 0.0f, 1.0f);
		Connect(Up, Weathering, TEXT("SurfaceNormal"));
		const auto FromWet = [Weathering](UMaterialExpression* To)
		{
			UMaterialEditingLibrary::ConnectMaterialExpressions(Weathering, TEXT("Wet"), To, TEXT("Alpha"));
		};
		UMaterialExpressionLinearInterpolate* Darker = CastChecked<UMaterialExpressionLinearInterpolate>(Make(UMaterialExpressionLinearInterpolate::StaticClass()));
		Darker->ConstA = 1.0f;
		Darker->ConstB = 0.75f;
		FromWet(Darker);
		UMaterialEditingLibrary::ConnectMaterialProperty(Product(Product(Colour, Sum(Constant(1.0f), Product(Noise(0.05f, 3), Scalar(GrainName, 0.06f)))), Darker), FString(), MP_BaseColor);
		UMaterialExpressionLinearInterpolate* Smoother = CastChecked<UMaterialExpressionLinearInterpolate>(Make(UMaterialExpressionLinearInterpolate::StaticClass()));
		Connect(Scalar(RoughnessName, 0.6f), Smoother, TEXT("A"));
		Smoother->ConstB = 0.12f;
		FromWet(Smoother);
		UMaterialEditingLibrary::ConnectMaterialProperty(Smoother, FString(), MP_Roughness);
		UMaterialEditingLibrary::ConnectMaterialProperty(Scalar(SpecularName, 0.5f), FString(), MP_Specular);

		// How much of it is there: Opacity, less where it is worn -- in patches a few metres across, flecked finer within them --
		// and none where snow lies over the carriageway, none of which there is while the weather is 0.
		UMaterialExpressionCustom* Worn = CastChecked<UMaterialExpressionCustom>(Make(UMaterialExpressionCustom::StaticClass()));
		Worn->OutputType = CMOT_Float1;
		Worn->Description = TEXT("Worn paint");
		Worn->Code = TEXT(
			"float patch = smoothstep(0.1, 0.8, Patches * 0.5 + 0.5);\n"
			"float fleck = Flecks * 0.5 + 0.5;\n"
			"return saturate(Opacity * (1.0 - Wear * patch * (0.4 + 0.6 * fleck))) * (1.0 - Snowed);\n");
		Worn->Inputs.Reset();
		const TPair<FName, UMaterialExpression*> Inputs[] = {
			{ TEXT("Patches"), Noise(0.0035f, 2) },
			{ TEXT("Flecks"), Noise(0.12f, 2) },
			{ TEXT("Opacity"), Scalar(TEXT("Opacity"), 0.95f) },
			{ TEXT("Wear"), Scalar(TEXT("Wear"), 0.3f) },
		};
		for (const TPair<FName, UMaterialExpression*>& Input : Inputs)
		{
			FCustomInput& Each = Worn->Inputs.AddDefaulted_GetRef();
			Each.InputName = Input.Key;
			Each.Input.Connect(0, Input.Value);
		}
		FeedFrom(Worn, TEXT("Snowed"), Weathering, TEXT("Snow"));
		UMaterialEditingLibrary::ConnectMaterialProperty(Worn, FString(), MP_Opacity);
		UMaterialEditingLibrary::LayoutMaterialExpressions(Material);

		Material->PreEditChange(nullptr);
		Material->PostEditChange();
		return Material;
	}

	UMaterialInstanceConstant* CreatePaintInstance(UObject* Outer, const FName Name, UMaterialInterface* Master, const FPaintLook& Look)
	{
		UMaterialInstanceConstant* Instance = NewObject<UMaterialInstanceConstant>(Outer, Name, RF_Public | RF_Standalone);
		Instance->SetParentEditorOnly(Master);
		Instance->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(BaseColorName), FLinearColor::FromSRGBColor(Look.Colour));
		Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(RoughnessName), Look.Roughness);
		Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(GrainName), Look.Grain);
		Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("Opacity")), Look.Opacity);
		Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("Wear")), Look.Wear);
		Instance->PostEditChange();
		return Instance;
	}

	UMaterial* CreateCrowdWalkMaster(UObject* Outer, const FName Name)
	{
		namespace Walk = DreamCity::Crowd::WalkParameters;
		UMaterial* Material = NewObject<UMaterial>(Outer, Name, RF_Public | RF_Standalone);
		const auto Make = [Material](UClass* Class) { return UMaterialEditingLibrary::CreateMaterialExpression(Material, Class); };
		const auto Scalar = [&Make](const FName Parameter, const float Default)
		{
			UMaterialExpressionScalarParameter* Expression = CastChecked<UMaterialExpressionScalarParameter>(Make(UMaterialExpressionScalarParameter::StaticClass()));
			Expression->ParameterName = Parameter;
			Expression->DefaultValue = Default;
			return Expression;
		};
		const auto Data = [&Make](const int32 Index)
		{
			UMaterialExpressionPerInstanceCustomData* Expression = CastChecked<UMaterialExpressionPerInstanceCustomData>(Make(UMaterialExpressionPerInstanceCustomData::StaticClass()));
			Expression->DataIndex = Index;
			return Expression;
		};

		// The walk's texture, read texel by texel.
		UMaterialExpressionTextureObjectParameter* Offsets = CastChecked<UMaterialExpressionTextureObjectParameter>(Make(UMaterialExpressionTextureObjectParameter::StaticClass()));
		Offsets->ParameterName = Walk::Offsets;
		Offsets->SamplerType = SAMPLERTYPE_LinearColor;
		Offsets->Texture = LoadObject<UTexture2D>(nullptr, TEXT("/Engine/EngineResources/Black.Black"));
		// Each vertex's number, in the mesh's second texture coordinates.
		UMaterialExpressionTextureCoordinate* Number = CastChecked<UMaterialExpressionTextureCoordinate>(Make(UMaterialExpressionTextureCoordinate::StaticClass()));
		Number->CoordinateIndex = 1;

		UMaterialExpressionCustom* Offset = CastChecked<UMaterialExpressionCustom>(Make(UMaterialExpressionCustom::StaticClass()));
		Offset->OutputType = CMOT_Float3;
		Offset->Description = TEXT("Walk offset");
		Offset->Code = TEXT(
			"float Id = floor(Number.x + 0.5);\n"
			"float2 Texel = 1.0 / float2(max(Width, 1.0), max(Height, 1.0));\n"
			"float2 Cell = float2(fmod(Id, Width), floor(Id / Width));\n"
			"float Count = max(Frames, 1.0);\n"
			"float Phase = frac(Walked / max(Stride, 1.0)) * Count;\n"
			"float First = floor(Phase);\n"
			"float Next = fmod(First + 1.0, Count);\n"
			"float3 A = Texture2DSampleLevel(Tex, TexSampler, (Cell + float2(0.0, First * Rows) + 0.5) * Texel, 0).xyz;\n"
			"float3 B = Texture2DSampleLevel(Tex, TexSampler, (Cell + float2(0.0, Next * Rows) + 0.5) * Texel, 0).xyz;\n"
			"float3 Standing = Texture2DSampleLevel(Tex, TexSampler, (Cell + float2(0.0, Count * Rows) + 0.5) * Texel, 0).xyz;\n"
			"float Code = floor(Pose + 0.5);\n"
			"float Way = Code - 8.0 * floor(Code / 8.0);\n"
			"if (Way >= 1.0 && Way <= Poses && Way != 4.0)\n"
			"{\n"
			"    return Texture2DSampleLevel(Tex, TexSampler, (Cell + float2(0.0, (Count + Way) * Rows) + 0.5) * Texel, 0).xyz;\n"
			"}\n"
			"if (Way == 4.0 && RunFrames >= 1.0)\n"
			"{\n"
			"    float RunCount = max(RunFrames, 1.0);\n"
			"    float RunPhase = frac(Walked / max(RunStride, 1.0)) * RunCount;\n"
			"    float RunFirst = floor(RunPhase);\n"
			"    float RunNext = fmod(RunFirst + 1.0, RunCount);\n"
			"    float Base = Count + 1.0 + Poses;\n"
			"    float3 RA = Texture2DSampleLevel(Tex, TexSampler, (Cell + float2(0.0, (Base + RunFirst) * Rows) + 0.5) * Texel, 0).xyz;\n"
			"    float3 RB = Texture2DSampleLevel(Tex, TexSampler, (Cell + float2(0.0, (Base + RunNext) * Rows) + 0.5) * Texel, 0).xyz;\n"
			"    return lerp(RA, RB, RunPhase - RunFirst);\n"
			"}\n"
			"return lerp(Standing, lerp(A, B, Phase - First), saturate((Speed - 10.0) / 30.0));\n");
		Offset->Inputs.Reset();
		const TPair<FName, UMaterialExpression*> Inputs[] = {
			{ TEXT("Tex"), Offsets },
			{ TEXT("Number"), Number },
			{ TEXT("Walked"), Data(0) },
			{ TEXT("Speed"), Data(1) },
			{ TEXT("Pose"), Data(2) },
			{ TEXT("Poses"), Scalar(Walk::Poses, 0.0f) },
			{ TEXT("Width"), Scalar(Walk::Width, 1.0f) },
			{ TEXT("Height"), Scalar(Walk::Height, 1.0f) },
			{ TEXT("Rows"), Scalar(Walk::Rows, 1.0f) },
			{ TEXT("Frames"), Scalar(Walk::Frames, 1.0f) },
			{ TEXT("Stride"), Scalar(Walk::Stride, 150.0f) },
			{ TEXT("RunFrames"), Scalar(Walk::RunFrames, 0.0f) },
			{ TEXT("RunStride"), Scalar(Walk::RunStride, 250.0f) },
		};
		for (const TPair<FName, UMaterialExpression*>& Input : Inputs)
		{
			FCustomInput& Each = Offset->Inputs.AddDefaulted_GetRef();
			Each.InputName = Input.Key;
			Each.Input.Connect(0, Input.Value);
		}
		// Baked about the mesh, moved as the instance is turned and scaled.
		UMaterialExpressionTransform* World = CastChecked<UMaterialExpressionTransform>(Make(UMaterialExpressionTransform::StaticClass()));
		World->TransformSourceType = TRANSFORMSOURCE_Local;
		World->TransformType = TRANSFORM_World;
		UMaterialEditingLibrary::ConnectMaterialExpressions(Offset, FString(), World, FString());
		UMaterialEditingLibrary::ConnectMaterialProperty(World, FString(), MP_WorldPositionOffset);

		UMaterialExpressionVectorParameter* Colour = CastChecked<UMaterialExpressionVectorParameter>(Make(UMaterialExpressionVectorParameter::StaticClass()));
		Colour->ParameterName = Walk::Colour;
		Colour->DefaultValue = FLinearColor(0.32f, 0.32f, 0.35f);
		UMaterialEditingLibrary::ConnectMaterialProperty(Colour, FString(), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Scalar(RoughnessName, 0.8f), FString(), MP_Roughness);
		UMaterialEditingLibrary::LayoutMaterialExpressions(Material);

		// Drawn by the crowd's instances, never Nanite: Nanite moves no vertex cheaply.
		Material->SetUsageByFlag(MATUSAGE_InstancedStaticMeshes, true);
		Material->PreEditChange(nullptr);
		Material->PostEditChange();
		return Material;
	}

	UMaterial* CreateFarMaster(UObject* Outer, const FName Name, UMaterialParameterCollection* Parameters)
	{
		namespace Far = DreamCity::Far;
		UMaterial* Material = NewObject<UMaterial>(Outer, Name, RF_Public | RF_Standalone);
		const auto Make = [Material](UClass* Class) { return UMaterialEditingLibrary::CreateMaterialExpression(Material, Class); };
		const auto Scalar = [&Make](const FName Parameter, const float Default)
		{
			UMaterialExpressionScalarParameter* Expression = CastChecked<UMaterialExpressionScalarParameter>(Make(UMaterialExpressionScalarParameter::StaticClass()));
			Expression->ParameterName = Parameter;
			Expression->DefaultValue = Default;
			return Expression;
		};
		const auto Data = [&Make](const int32 Index)
		{
			UMaterialExpressionPerInstanceCustomData* Expression = CastChecked<UMaterialExpressionPerInstanceCustomData>(Make(UMaterialExpressionPerInstanceCustomData::StaticClass()));
			Expression->DataIndex = Index;
			return Expression;
		};
		const auto Custom = [&Make](const TCHAR* Description, const ECustomMaterialOutputType Output, const TCHAR* Code, TConstArrayView<TPair<FName, UMaterialExpression*>> Inputs)
		{
			UMaterialExpressionCustom* Expression = CastChecked<UMaterialExpressionCustom>(Make(UMaterialExpressionCustom::StaticClass()));
			Expression->Description = Description;
			Expression->OutputType = Output;
			Expression->Code = Code;
			Expression->Inputs.Reset();
			for (const TPair<FName, UMaterialExpression*>& Input : Inputs)
			{
				FCustomInput& Each = Expression->Inputs.AddDefaulted_GetRef();
				Each.InputName = Input.Key;
				Each.Input.Connect(0, Input.Value);
			}
			return Expression;
		};
		UMaterialExpressionLocalPosition* Local = CastChecked<UMaterialExpressionLocalPosition>(Make(UMaterialExpressionLocalPosition::StaticClass()));

		// Hidden where every cell it lies in is drawn: folded into its origin, the middle of its bottom.
		UMaterialExpressionTextureObjectParameter* Drawn = CastChecked<UMaterialExpressionTextureObjectParameter>(Make(UMaterialExpressionTextureObjectParameter::StaticClass()));
		Drawn->ParameterName = Far::Parameters::DrawnCells;
		Drawn->SamplerType = SAMPLERTYPE_LinearColor;
		Drawn->Texture = LoadObject<UTexture2D>(nullptr, TEXT("/Engine/EngineResources/Black.Black"));
		const TPair<FName, UMaterialExpression*> HideInputs[] = {
			{ TEXT("Tex"), Drawn },
			{ TEXT("Local"), Local },
			{ TEXT("CellX"), Data(Far::Data::CellX) },
			{ TEXT("CellY"), Data(Far::Data::CellY) },
			{ TEXT("SpanX"), Data(Far::Data::SpanX) },
			{ TEXT("SpanY"), Data(Far::Data::SpanY) },
			{ TEXT("GridWidth"), Scalar(Far::Parameters::GridWidth, 0.0f) },
			{ TEXT("GridHeight"), Scalar(Far::Parameters::GridHeight, 0.0f) },
		};
		UMaterialExpressionCustom* Fold = Custom(TEXT("Far hidden"), CMOT_Float3, TEXT(
			"float Hidden = 0.0;\n"
			"if (GridWidth > 0.5 && GridHeight > 0.5)\n"
			"{\n"
			"    Hidden = 1.0;\n"
			"    float2 Texel = 1.0 / float2(GridWidth, GridHeight);\n"
			"    [unroll] for (int I = 0; I < 4; ++I)\n"
			"    {\n"
			"        [unroll] for (int J = 0; J < 4; ++J)\n"
			"        {\n"
			"            if (I <= SpanX + 0.5 && J <= SpanY + 0.5)\n"
			"            {\n"
			"                Hidden = min(Hidden, Texture2DSampleLevel(Tex, TexSampler, (float2(CellX + I, CellY + J) + 0.5) * Texel, 0).r);\n"
			"            }\n"
			"        }\n"
			"    }\n"
			"}\n"
			"return -Local * step(0.5, Hidden);\n"), HideInputs);
		UMaterialExpressionTransform* Moved = CastChecked<UMaterialExpressionTransform>(Make(UMaterialExpressionTransform::StaticClass()));
		Moved->TransformSourceType = TRANSFORMSOURCE_Local;
		Moved->TransformType = TRANSFORM_World;
		UMaterialEditingLibrary::ConnectMaterialExpressions(Fold, FString(), Moved, FString());
		UMaterialEditingLibrary::ConnectMaterialProperty(Moved, FString(), MP_WorldPositionOffset);

		// Its colour: a muted tint by its building's random, darker in a band at each storey -- how high it is, cm, its local
		// height by its box's (its custom data: a pixel shader's local space is its primitive's, not its instance's).
		const TPair<FName, UMaterialExpression*> ColourInputs[] = {
			{ TEXT("Local"), Local },
			{ TEXT("Height"), Data(Far::Data::Height) },
			{ TEXT("Random"), Data(Far::Data::Random) },
			{ TEXT("Storey"), Data(Far::Data::Storey) },
			{ TEXT("First"), Data(Far::Data::First) },
		};
		UMaterialExpressionCustom* Colour = Custom(TEXT("Far colour"), CMOT_Float3, TEXT(
			"float Rise = Local.z * Height / 100.0;\n"
			"float R = frac(Random * 7.31);\n"
			"if (Storey < 1.0)\n"
			"{\n"
			"    return lerp(float3(0.22, 0.22, 0.24), float3(0.42, 0.24, 0.18), frac(Random * 5.3)) * lerp(0.9, 1.05, frac(Random * 13.1));\n"
			"}\n"
			"float3 Concrete = float3(0.42, 0.40, 0.38);\n"
			"float3 Pale = float3(0.52, 0.52, 0.53);\n"
			"float3 Brick = float3(0.40, 0.31, 0.25);\n"
			"float3 Tint = R < 0.45 ? lerp(Concrete, Pale, frac(Random * 3.7)) : lerp(Concrete, Brick, frac(Random * 5.3));\n"
			"Tint *= lerp(0.9, 1.05, frac(Random * 13.1));\n"
			"if (Rise > Storey * 0.5 && First < -0.5)\n"
			"{\n"
			"    float Band = frac(Rise / Storey);\n"
			"    Tint *= lerp(1.0, 0.72, step(0.25, Band) * step(Band, 0.75));\n"
			"}\n"
			"return Tint;\n"), ColourInputs);
		// Its facade: each cell of its faces its card, glass by day, lit at night as its window there would be near
		// (DreamCity::Far::FacadeCode) -- by the hour, the night and the glows the collection says.
		const auto Collected = [&Make, &Scalar, Parameters](const FName Parameter, const float Otherwise) -> UMaterialExpression*
		{
			if (!Parameters)
			{
				return Scalar(Parameter, Otherwise);
			}
			UMaterialExpressionCollectionParameter* Expression = CastChecked<UMaterialExpressionCollectionParameter>(Make(UMaterialExpressionCollectionParameter::StaticClass()));
			Expression->Collection = Parameters;
			Expression->ParameterName = Parameter;
			Expression->ParameterId = Parameters->GetParameterId(Parameter);
			return Expression;
		};
		UMaterialExpressionTextureObjectParameter* Storeys = CastChecked<UMaterialExpressionTextureObjectParameter>(Make(UMaterialExpressionTextureObjectParameter::StaticClass()));
		Storeys->ParameterName = Far::Parameters::Storeys;
		Storeys->SamplerType = SAMPLERTYPE_LinearColor;
		Storeys->Texture = LoadObject<UTexture2D>(nullptr, TEXT("/Engine/EngineResources/Black.Black"));
		UMaterialExpressionTextureObjectParameter* Cards = CastChecked<UMaterialExpressionTextureObjectParameter>(Make(UMaterialExpressionTextureObjectParameter::StaticClass()));
		Cards->ParameterName = Far::Parameters::Cards;
		Cards->SamplerType = SAMPLERTYPE_LinearColor;
		Cards->Texture = LoadObject<UTexture2D>(nullptr, TEXT("/Engine/EngineResources/Black.Black"));
		UMaterialExpressionVectorParameter* CardsSize = CastChecked<UMaterialExpressionVectorParameter>(Make(UMaterialExpressionVectorParameter::StaticClass()));
		CardsSize->ParameterName = Far::Parameters::CardsSize;
		CardsSize->DefaultValue = FLinearColor(1.0f, 1.0f, 0.0f, 0.0f);
		UMaterialExpressionWorldPosition* Where = CastChecked<UMaterialExpressionWorldPosition>(Make(UMaterialExpressionWorldPosition::StaticClass()));
		Where->WorldPositionShaderOffset = WPT_ExcludeAllShaderOffsets;
		TArray<TPair<FName, UMaterialExpression*>> FacadeInputs = {
			{ TEXT("Tint"), Colour },
			{ TEXT("Local"), Local },
			{ TEXT("HalfX"), Data(Far::Data::HalfX) },
			{ TEXT("HalfY"), Data(Far::Data::HalfY) },
			{ TEXT("Height"), Data(Far::Data::Height) },
			{ TEXT("Yaw"), Data(Far::Data::Yaw) },
			{ TEXT("WorldPos"), Where },
			{ TEXT("Storeys"), Storeys },
			{ TEXT("Cards"), Cards },
			{ TEXT("CardsSize"), CardsSize },
			{ TEXT("Hour"), Collected(DreamCity::Night::HourParameter, 12.0f) },
			{ TEXT("Night"), Collected(DreamCity::Night::Parameter, 0.0f) },
			{ TEXT("ShopGlow"), Collected(DreamCity::Night::ShopGlowParameter, 1.0f) },
			{ TEXT("WindowGlow"), Collected(DreamCity::Night::WindowGlowParameter, 1.0f) },
			{ TEXT("Glow"), Scalar(Far::Parameters::WindowGlow, 2.5f) },
			{ TEXT("Random"), Data(Far::Data::Random) },
		};
		const TPair<const TCHAR*, int32> Facts[] = {
			{ TEXT("First"), Far::Data::First }, { TEXT("Runs"), Far::Data::Runs }, { TEXT("Inset"), Far::Data::Inset }, { TEXT("RiseBase"), Far::Data::RiseBase },
			{ TEXT("Use"), Far::Data::Use }, { TEXT("Hours"), Far::Data::Hours },
		};
		for (const TPair<const TCHAR*, int32>& Fact : Facts)
		{
			FacadeInputs.Add({ FName(Fact.Key), Data(Fact.Value) });
		}
		const FString FacadeCode = Far::FacadeCode();
		UMaterialExpressionCustom* Facade = Custom(TEXT("Far facade"), CMOT_Float3, *FacadeCode, FacadeInputs);
		FCustomOutput& Emissive = Facade->AdditionalOutputs.AddDefaulted_GetRef();
		Emissive.OutputName = TEXT("Emissive");
		Emissive.OutputType = CMOT_Float3;
		Facade->RebuildOutputs();
		// Off, its boxes in bands alone, lit at night by the share of their windows (DreamCity::Far::LiteWindowsCode): a lighter far
		// view.
		const TPair<FName, UMaterialExpression*> LiteInputs[] = {
			{ TEXT("Local"), Local },
			{ TEXT("HalfX"), Data(Far::Data::HalfX) },
			{ TEXT("HalfY"), Data(Far::Data::HalfY) },
			{ TEXT("Height"), Data(Far::Data::Height) },
			{ TEXT("Storey"), Data(Far::Data::Storey) },
			{ TEXT("Random"), Data(Far::Data::Random) },
			{ TEXT("Use"), Data(Far::Data::Use) },
			{ TEXT("Hours"), Data(Far::Data::Hours) },
			{ TEXT("RiseBase"), Data(Far::Data::RiseBase) },
			{ TEXT("Hour"), Collected(DreamCity::Night::HourParameter, 12.0f) },
			{ TEXT("Night"), Collected(DreamCity::Night::Parameter, 0.0f) },
			{ TEXT("ShopGlow"), Collected(DreamCity::Night::ShopGlowParameter, 1.0f) },
			{ TEXT("WindowGlow"), Collected(DreamCity::Night::WindowGlowParameter, 1.0f) },
			{ TEXT("Glow"), Scalar(Far::Parameters::WindowGlow, 2.5f) },
		};
		const FString LiteCode = Far::LiteWindowsCode();
		UMaterialExpressionCustom* LiteWindows = Custom(TEXT("Far light windows"), CMOT_Float3, *LiteCode, LiteInputs);
		UMaterialExpressionStaticSwitchParameter* Shown = CastChecked<UMaterialExpressionStaticSwitchParameter>(Make(UMaterialExpressionStaticSwitchParameter::StaticClass()));
		Shown->ParameterName = Far::Parameters::Facades;
		Shown->DefaultValue = true;
		Shown->A.Connect(0, Facade);
		Shown->B.Connect(0, Colour);
		// On, a box of no facade -- a landmark of meshes, a lot laid by hand -- lit at night as the light view lights it, by the
		// share of its windows: never darker by night than the light view draws it.
		const TPair<FName, UMaterialExpression*> UnfacedInputs[] = {
			{ TEXT("First"), Data(Far::Data::First) },
			{ TEXT("FacadeLit"), Facade },
			{ TEXT("LiteLit"), LiteWindows },
		};
		UMaterialExpressionCustom* Unfaced = Custom(TEXT("Far unfaced at night"), CMOT_Float3, TEXT("return First < -0.5 ? LiteLit : FacadeLit;\n"), UnfacedInputs);
		Unfaced->Inputs[1].Input.Connect(1, Facade);
		UMaterialExpressionStaticSwitchParameter* Lit = CastChecked<UMaterialExpressionStaticSwitchParameter>(Make(UMaterialExpressionStaticSwitchParameter::StaticClass()));
		Lit->ParameterName = Far::Parameters::Facades;
		Lit->DefaultValue = true;
		Lit->A.Connect(0, Unfaced);
		Lit->B.Connect(0, LiteWindows);
		// Worn as the game's round says (MPC_DreamCity's RoundPeel and RoundDamage; DreamCityRoundLook.h), as the near masters wear
		// their pieces, coarser: peeled to BareColour in patches 8 m across fixed over the world, more of them as Peel grows; greyed
		// and dimmed by the damage, its lit windows dimmed too. A crack is too thin to see from far, a glitch too quick. Nothing in
		// the first round, where all is 0.
		UMaterialExpressionVectorParameter* Bare = CastChecked<UMaterialExpressionVectorParameter>(Make(UMaterialExpressionVectorParameter::StaticClass()));
		Bare->ParameterName = BareColourName;
		Bare->DefaultValue = FLinearColor(0.42f, 0.40f, 0.37f);
		UMaterialExpression* const Peel = Collected(DreamCity::RoundLook::Peel, 0.0f);
		UMaterialExpression* const Damage = Collected(DreamCity::RoundLook::Damage, 0.0f);
		const TPair<FName, UMaterialExpression*> WornInputs[] = {
			{ TEXT("Colour"), Shown },
			{ TEXT("Bare"), Bare },
			{ TEXT("WorldPos"), Where },
			{ TEXT("Peel"), Peel },
			{ TEXT("Damage"), Damage },
		};
		UMaterialExpressionCustom* Worn = Custom(TEXT("Far round wear"), CMOT_Float3, TEXT(
			"float3 c = Colour;\n"
			"if (Peel + Damage > 0.0)\n"
			"{\n"
			"    float3 Patch = floor(WorldPos / 800.0);\n"
			"    float h = frac(sin(dot(Patch, float3(12.9898, 78.233, 37.719))) * 43758.5453);\n"
			"    c = lerp(c, Bare, step(1.0 - saturate(Peel) * 0.75, h));\n"
			"    float grey = dot(c, float3(0.3, 0.59, 0.11));\n"
			"    c = lerp(c, grey.xxx, 0.5 * saturate(Damage)) * (1.0 - 0.3 * saturate(Damage));\n"
			"}\n"
			"return c;\n"), WornInputs);
		const TPair<FName, UMaterialExpression*> DimInputs[] = {
			{ TEXT("Lit"), Lit },
			{ TEXT("Damage"), Damage },
		};
		UMaterialExpressionCustom* Dimmed = Custom(TEXT("Far round dim"), CMOT_Float3, TEXT("return Lit * (1.0 - 0.5 * saturate(Damage));\n"), DimInputs);
		UMaterialEditingLibrary::ConnectMaterialProperty(Worn, FString(), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Dimmed, FString(), MP_EmissiveColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Scalar(RoughnessName, 0.85f), FString(), MP_Roughness);
		UMaterialEditingLibrary::LayoutMaterialExpressions(Material);

		// Drawn by the far view's instances, never Nanite: Nanite moves no vertex cheaply. Both faces: the boxes' meshes are made
		// as the game starts, their winding nothing to them.
		Material->TwoSided = true;
		Material->SetUsageByFlag(MATUSAGE_InstancedStaticMeshes, true);
		Material->PreEditChange(nullptr);
		Material->PostEditChange();
		return Material;
	}

	UMaterialInstanceConstant* CreateFarLiteInstance(UObject* Outer, const FName Name, UMaterialInterface* Master)
	{
		UMaterialInstanceConstant* Instance = NewObject<UMaterialInstanceConstant>(Outer, Name, RF_Public | RF_Standalone);
		Instance->SetParentEditorOnly(Master);
		Instance->SetStaticSwitchParameterValueEditorOnly(FMaterialParameterInfo(DreamCity::Far::Parameters::Facades), false);
		Instance->PostEditChange();
		return Instance;
	}

	UMaterial* CreateFarGroundMaster(UObject* Outer, const FName Name)
	{
		namespace Far = DreamCity::Far;
		UMaterial* Material = NewObject<UMaterial>(Outer, Name, RF_Public | RF_Standalone);
		const auto Make = [Material](UClass* Class) { return UMaterialEditingLibrary::CreateMaterialExpression(Material, Class); };
		const auto Scalar = [&Make](const FName Parameter, const float Default)
		{
			UMaterialExpressionScalarParameter* Expression = CastChecked<UMaterialExpressionScalarParameter>(Make(UMaterialExpressionScalarParameter::StaticClass()));
			Expression->ParameterName = Parameter;
			Expression->DefaultValue = Default;
			return Expression;
		};
		const auto Vector = [&Make](const FName Parameter)
		{
			UMaterialExpressionVectorParameter* Expression = CastChecked<UMaterialExpressionVectorParameter>(Make(UMaterialExpressionVectorParameter::StaticClass()));
			Expression->ParameterName = Parameter;
			Expression->DefaultValue = FLinearColor(0.0f, 0.0f, 0.0f, 0.0f);
			return Expression;
		};
		const auto Texture = [&Make](const FName Parameter)
		{
			UMaterialExpressionTextureObjectParameter* Expression = CastChecked<UMaterialExpressionTextureObjectParameter>(Make(UMaterialExpressionTextureObjectParameter::StaticClass()));
			Expression->ParameterName = Parameter;
			Expression->SamplerType = SAMPLERTYPE_LinearColor;
			Expression->Texture = LoadObject<UTexture2D>(nullptr, TEXT("/Engine/EngineResources/Black.Black"));
			return Expression;
		};
		const auto Data = [&Make](const int32 Index)
		{
			UMaterialExpressionPerInstanceCustomData* Expression = CastChecked<UMaterialExpressionPerInstanceCustomData>(Make(UMaterialExpressionPerInstanceCustomData::StaticClass()));
			Expression->DataIndex = Index;
			return Expression;
		};
		const auto Custom = [&Make](const TCHAR* Description, const ECustomMaterialOutputType Output, const TCHAR* Code, TConstArrayView<TPair<FName, UMaterialExpression*>> Inputs)
		{
			UMaterialExpressionCustom* Expression = CastChecked<UMaterialExpressionCustom>(Make(UMaterialExpressionCustom::StaticClass()));
			Expression->Description = Description;
			Expression->OutputType = Output;
			Expression->Code = Code;
			Expression->Inputs.Reset();
			for (const TPair<FName, UMaterialExpression*>& Input : Inputs)
			{
				FCustomInput& Each = Expression->Inputs.AddDefaulted_GetRef();
				Each.InputName = Input.Key;
				Each.Input.Connect(0, Input.Value);
			}
			return Expression;
		};
		UMaterialExpressionVectorParameter* Origin = Vector(Far::Parameters::GroundOrigin);
		UMaterialExpressionScalarParameter* Step = Scalar(Far::Parameters::GroundStep, 800.0f);
		UMaterialExpressionVectorParameter* Squares = Vector(Far::Parameters::GroundSquares);
		// Where each vertex stands, before it is moved: its height there.
		UMaterialExpressionWorldPosition* Before = CastChecked<UMaterialExpressionWorldPosition>(Make(UMaterialExpressionWorldPosition::StaticClass()));
		Before->WorldPositionShaderOffset = WPT_ExcludeAllShaderOffsets;
		const TPair<FName, UMaterialExpression*> LiftInputs[] = {
			{ TEXT("Heights"), Texture(Far::Parameters::GroundHeights) },
			{ TEXT("Pos"), Before },
			{ TEXT("Origin"), Origin },
			{ TEXT("Step"), Step },
			{ TEXT("Squares"), Squares },
		};
		UMaterialExpressionCustom* Lift = Custom(TEXT("Far ground lift"), CMOT_Float3, TEXT(
			"float2 Corner = (Pos.xy - Origin.xy) / max(Step, 1.0);\n"
			"float2 Uv = (Corner + 0.5) / max(Squares.xy + 1.0, 1.0);\n"
			"float Height = Texture2DSampleLevel(Heights, HeightsSampler, Uv, 0).r;\n"
			"return float3(0.0, 0.0, Height - Pos.z);\n"), LiftInputs);
		// Its cell drawn now: folded into its corner.
		const TPair<FName, UMaterialExpression*> HiddenInputs[] = {
			{ TEXT("Drawn"), Texture(Far::Parameters::DrawnCells) },
			{ TEXT("CellX"), Data(Far::Data::CellX) },
			{ TEXT("CellY"), Data(Far::Data::CellY) },
			{ TEXT("GridWidth"), Scalar(Far::Parameters::GridWidth, 0.0f) },
			{ TEXT("GridHeight"), Scalar(Far::Parameters::GridHeight, 0.0f) },
		};
		UMaterialExpressionCustom* Hidden = Custom(TEXT("Far ground hidden"), CMOT_Float1, TEXT(
			"if (GridWidth < 0.5 || GridHeight < 0.5)\n"
			"{\n"
			"    return 0.0;\n"
			"}\n"
			"return step(0.5, Texture2DSampleLevel(Drawn, DrawnSampler, (float2(CellX, CellY) + 0.5) / float2(GridWidth, GridHeight), 0).r);\n"), HiddenInputs);
		UMaterialExpressionLocalPosition* Local = CastChecked<UMaterialExpressionLocalPosition>(Make(UMaterialExpressionLocalPosition::StaticClass()));
		UMaterialExpressionMultiply* Back = CastChecked<UMaterialExpressionMultiply>(Make(UMaterialExpressionMultiply::StaticClass()));
		Back->ConstB = -1.0f;
		Back->A.Connect(0, Local);
		UMaterialExpressionTransform* Folded = CastChecked<UMaterialExpressionTransform>(Make(UMaterialExpressionTransform::StaticClass()));
		Folded->TransformSourceType = TRANSFORMSOURCE_Local;
		Folded->TransformType = TRANSFORM_World;
		Folded->Input.Connect(0, Back);
		UMaterialExpressionLinearInterpolate* Moved = CastChecked<UMaterialExpressionLinearInterpolate>(Make(UMaterialExpressionLinearInterpolate::StaticClass()));
		Moved->A.Connect(0, Lift);
		Moved->B.Connect(0, Folded);
		Moved->Alpha.Connect(0, Hidden);
		UMaterialEditingLibrary::ConnectMaterialProperty(Moved, FString(), MP_WorldPositionOffset);

		// What the ground is where each pixel is.
		const TPair<FName, UMaterialExpression*> ColourInputs[] = {
			{ TEXT("Kinds"), Texture(Far::Parameters::GroundKinds) },
			{ TEXT("Pos"), Make(UMaterialExpressionWorldPosition::StaticClass()) },
			{ TEXT("Origin"), Origin },
			{ TEXT("Step"), Step },
			{ TEXT("Squares"), Squares },
		};
		UMaterialExpressionCustom* Colour = Custom(TEXT("Far ground colour"), CMOT_Float3, TEXT(
			"float2 Uv = (Pos.xy - Origin.xy) / max(Step, 1.0) / max(Squares.xy, 1.0);\n"
			"float Kind = floor(Texture2DSample(Kinds, KindsSampler, Uv).r * 255.0 + 0.5);\n"
			"if (Kind == 1.0) { return float3(0.10, 0.10, 0.11); }\n"
			"if (Kind == 2.0) { return float3(0.36, 0.36, 0.35); }\n"
			"if (Kind == 3.0) { return float3(0.16, 0.25, 0.10); }\n"
			"if (Kind == 4.0) { return float3(0.06, 0.12, 0.18); }\n"
			"if (Kind == 5.0) { return float3(0.22, 0.19, 0.16); }\n"
			"return float3(0.28, 0.24, 0.19);\n"), ColourInputs);
		UMaterialEditingLibrary::ConnectMaterialProperty(Colour, FString(), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Scalar(RoughnessName, 0.9f), FString(), MP_Roughness);
		UMaterialEditingLibrary::LayoutMaterialExpressions(Material);

		// Drawn by the far view's instances, never Nanite; both faces, its patch made as the game starts.
		Material->TwoSided = true;
		Material->SetUsageByFlag(MATUSAGE_InstancedStaticMeshes, true);
		Material->PreEditChange(nullptr);
		Material->PostEditChange();
		return Material;
	}

	UMaterial* CreateFarLightsMaster(UObject* Outer, const FName Name, UMaterialParameterCollection* Parameters)
	{
		namespace Far = DreamCity::Far;
		namespace LightData = DreamCity::Far::LightData;
		UMaterial* Material = NewObject<UMaterial>(Outer, Name, RF_Public | RF_Standalone);
		const auto Make = [Material](UClass* Class) { return UMaterialEditingLibrary::CreateMaterialExpression(Material, Class); };
		const auto Scalar = [&Make](const FName Parameter, const float Default)
		{
			UMaterialExpressionScalarParameter* Expression = CastChecked<UMaterialExpressionScalarParameter>(Make(UMaterialExpressionScalarParameter::StaticClass()));
			Expression->ParameterName = Parameter;
			Expression->DefaultValue = Default;
			return Expression;
		};
		const auto Data = [&Make](const int32 Index)
		{
			UMaterialExpressionPerInstanceCustomData* Expression = CastChecked<UMaterialExpressionPerInstanceCustomData>(Make(UMaterialExpressionPerInstanceCustomData::StaticClass()));
			Expression->DataIndex = Index;
			return Expression;
		};
		const auto Custom = [&Make](const TCHAR* Description, const ECustomMaterialOutputType Output, const FString& Code, TConstArrayView<TPair<FName, UMaterialExpression*>> Inputs)
		{
			UMaterialExpressionCustom* Expression = CastChecked<UMaterialExpressionCustom>(Make(UMaterialExpressionCustom::StaticClass()));
			Expression->Description = Description;
			Expression->OutputType = Output;
			Expression->Code = Code;
			Expression->Inputs.Reset();
			for (const TPair<FName, UMaterialExpression*>& Input : Inputs)
			{
				FCustomInput& Each = Expression->Inputs.AddDefaulted_GetRef();
				Each.InputName = Input.Key;
				Each.Input.Connect(0, Input.Value);
			}
			return Expression;
		};
		const auto Collected = [&Make, &Scalar, Parameters](const FName Parameter, const float Otherwise) -> UMaterialExpression*
		{
			if (!Parameters)
			{
				return Scalar(Parameter, Otherwise);
			}
			UMaterialExpressionCollectionParameter* Expression = CastChecked<UMaterialExpressionCollectionParameter>(Make(UMaterialExpressionCollectionParameter::StaticClass()));
			Expression->Collection = Parameters;
			Expression->ParameterName = Parameter;
			Expression->ParameterId = Parameters->GetParameterId(Parameter);
			return Expression;
		};
		const auto ViewAxis = [&Make](const FLinearColor& Along)
		{
			UMaterialExpressionConstant3Vector* Unit = CastChecked<UMaterialExpressionConstant3Vector>(Make(UMaterialExpressionConstant3Vector::StaticClass()));
			Unit->Constant = Along;
			UMaterialExpressionTransform* World = CastChecked<UMaterialExpressionTransform>(Make(UMaterialExpressionTransform::StaticClass()));
			World->TransformSourceType = TRANSFORMSOURCE_View;
			World->TransformType = TRANSFORM_World;
			UMaterialEditingLibrary::ConnectMaterialExpressions(Unit, FString(), World, FString());
			return World;
		};
		const auto View = [&Make](const EMaterialExposedViewProperty Property)
		{
			UMaterialExpressionViewProperty* Expression = CastChecked<UMaterialExpressionViewProperty>(Make(UMaterialExpressionViewProperty::StaticClass()));
			Expression->Property = Property;
			return Expression;
		};

		// Hidden where its cell is drawn now, as its city's boxes are: a light of no cell never.
		UMaterialExpressionTextureObjectParameter* Drawn = CastChecked<UMaterialExpressionTextureObjectParameter>(Make(UMaterialExpressionTextureObjectParameter::StaticClass()));
		Drawn->ParameterName = Far::Parameters::DrawnCells;
		Drawn->SamplerType = SAMPLERTYPE_LinearColor;
		Drawn->Texture = LoadObject<UTexture2D>(nullptr, TEXT("/Engine/EngineResources/Black.Black"));
		const TPair<FName, UMaterialExpression*> HiddenInputs[] = {
			{ TEXT("Drawn"), Drawn },
			{ TEXT("CellX"), Data(LightData::CellX) },
			{ TEXT("CellY"), Data(LightData::CellY) },
			{ TEXT("GridWidth"), Scalar(Far::Parameters::GridWidth, 0.0f) },
			{ TEXT("GridHeight"), Scalar(Far::Parameters::GridHeight, 0.0f) },
			{ TEXT("Kind"), Data(LightData::Kind) },
			{ TEXT("Kinds"), Scalar(Far::Parameters::LightKinds, static_cast<float>((1u << Far::FarLightKinds) - 1u)) },
		};
		// And wherever its kind is not drawn at the far view's quality (DreamCity::Far::LightKindsAt).
		UMaterialExpressionCustom* Hidden = Custom(TEXT("Far light hidden"), CMOT_Float1, TEXT(
			"if (fmod(floor(Kinds / exp2(floor(Kind + 0.5))), 2.0) < 0.5)\n"
			"{\n"
			"    return 1.0;\n"
			"}\n"
			"if (CellX < -0.5 || GridWidth < 0.5 || GridHeight < 0.5)\n"
			"{\n"
			"    return 0.0;\n"
			"}\n"
			"return step(0.5, Texture2DSampleLevel(Drawn, DrawnSampler, (float2(CellX, CellY) + 0.5) / float2(GridWidth, GridHeight), 0).r);\n"), HiddenInputs);

		// Turned to face the view, as large as it is, a pixel and a half to six on screen; folded into its middle where hidden.
		UMaterialExpressionWorldPosition* Before = CastChecked<UMaterialExpressionWorldPosition>(Make(UMaterialExpressionWorldPosition::StaticClass()));
		Before->WorldPositionShaderOffset = WPT_ExcludeAllShaderOffsets;
		const TPair<FName, UMaterialExpression*> FacingInputs[] = {
			{ TEXT("Local"), Make(UMaterialExpressionLocalPosition::StaticClass()) },
			{ TEXT("Pos"), Before },
			{ TEXT("Right"), ViewAxis(FLinearColor(1.0f, 0.0f, 0.0f)) },
			{ TEXT("Up"), ViewAxis(FLinearColor(0.0f, 1.0f, 0.0f)) },
			{ TEXT("CameraPos"), Make(UMaterialExpressionCameraPositionWS::StaticClass()) },
			{ TEXT("TanHalfFov"), View(MEVP_TanHalfFieldOfView) },
			{ TEXT("ViewSize"), View(MEVP_ViewSize) },
			{ TEXT("Size"), Data(LightData::Size) },
			{ TEXT("Hidden"), Hidden },
		};
		UMaterialExpressionCustom* Facing = Custom(TEXT("Far light facing"), CMOT_Float3, Far::LightsFacingCode(), FacingInputs);
		UMaterialEditingLibrary::ConnectMaterialProperty(Facing, FString(), MP_WorldPositionOffset);

		// Lit: a street light by the night and its lamps' glow; a shop's as its shop is open (DreamCity::Life::ShownCode, as its
		// shutters roll); a sign as a raised sign's letters (DreamCity::Night::WindowLitCode); an aviation light as it blinks.
		UMaterialExpression* Hour = Collected(DreamCity::Night::HourParameter, 12.0f);
		const TPair<FName, UMaterialExpression*> OpenInputs[] = { { TEXT("Hours"), Data(LightData::Hours) }, { TEXT("Hour"), Hour } };
		UMaterialExpressionCustom* Open = Custom(TEXT("Far light open"), CMOT_Float1,
			FString::Printf(TEXT("float3 Light = float3(%.9g, 0.0, Hours);\n"), DreamCity::Windows::WhileOpen) + DreamCity::Life::ShownCode(), OpenInputs);
		const TPair<FName, UMaterialExpression*> ColourInputs[] = { { TEXT("R"), Data(LightData::Red) }, { TEXT("G"), Data(LightData::Green) }, { TEXT("B"), Data(LightData::Blue) } };
		UMaterialExpressionCustom* Colour = Custom(TEXT("Far light colour"), CMOT_Float3, TEXT("return float3(R, G, B);\n"), ColourInputs);
		const TPair<FName, UMaterialExpression*> LitInputs[] = {
			{ TEXT("Kind"), Data(LightData::Kind) },
			{ TEXT("Colour"), Colour },
			{ TEXT("Bright"), Data(LightData::Bright) },
			{ TEXT("Hours"), Data(LightData::Hours) },
			{ TEXT("Random"), Data(LightData::Random) },
			{ TEXT("Hour"), Hour },
			{ TEXT("Seconds"), Make(UMaterialExpressionTime::StaticClass()) },
			{ TEXT("Night"), Collected(DreamCity::Night::Parameter, 0.0f) },
			{ TEXT("LampGlow"), Collected(DreamCity::Night::LampGlowParameter, 1.0f) },
			{ TEXT("ShopGlow"), Collected(DreamCity::Night::ShopGlowParameter, 1.0f) },
			{ TEXT("ShopOpen"), Open },
			{ TEXT("Glow"), Scalar(Far::Parameters::LightGlow, 20.0f) },
			{ TEXT("Uv"), Make(UMaterialExpressionTextureCoordinate::StaticClass()) },
		};
		UMaterialExpressionCustom* Lit = Custom(TEXT("Far light"), CMOT_Float3, Far::LightsCode(), LitInputs);
		UMaterialEditingLibrary::ConnectMaterialProperty(Lit, FString(), MP_EmissiveColor);
		UMaterialEditingLibrary::LayoutMaterialExpressions(Material);

		// Light alone, added over what is behind; drawn by the far view's instances, its quads made as the game starts.
		Material->BlendMode = BLEND_Additive;
		Material->SetShadingModel(MSM_Unlit);
		Material->TwoSided = true;
		Material->SetUsageByFlag(MATUSAGE_InstancedStaticMeshes, true);
		Material->PreEditChange(nullptr);
		Material->PostEditChange();
		return Material;
	}

	UMaterial* CreateFarTrafficMaster(UObject* Outer, const FName Name, UMaterialParameterCollection* Parameters)
	{
		namespace Far = DreamCity::Far;
		namespace BandData = DreamCity::Far::BandData;
		UMaterial* Material = NewObject<UMaterial>(Outer, Name, RF_Public | RF_Standalone);
		const auto Make = [Material](UClass* Class) { return UMaterialEditingLibrary::CreateMaterialExpression(Material, Class); };
		const auto Scalar = [&Make](const FName Parameter, const float Default)
		{
			UMaterialExpressionScalarParameter* Expression = CastChecked<UMaterialExpressionScalarParameter>(Make(UMaterialExpressionScalarParameter::StaticClass()));
			Expression->ParameterName = Parameter;
			Expression->DefaultValue = Default;
			return Expression;
		};
		const auto Data = [&Make](const int32 Index)
		{
			UMaterialExpressionPerInstanceCustomData* Expression = CastChecked<UMaterialExpressionPerInstanceCustomData>(Make(UMaterialExpressionPerInstanceCustomData::StaticClass()));
			Expression->DataIndex = Index;
			return Expression;
		};
		const auto Custom = [&Make](const TCHAR* Description, const ECustomMaterialOutputType Output, const FString& Code, TConstArrayView<TPair<FName, UMaterialExpression*>> Inputs)
		{
			UMaterialExpressionCustom* Expression = CastChecked<UMaterialExpressionCustom>(Make(UMaterialExpressionCustom::StaticClass()));
			Expression->Description = Description;
			Expression->OutputType = Output;
			Expression->Code = Code;
			Expression->Inputs.Reset();
			for (const TPair<FName, UMaterialExpression*>& Input : Inputs)
			{
				FCustomInput& Each = Expression->Inputs.AddDefaulted_GetRef();
				Each.InputName = Input.Key;
				Each.Input.Connect(0, Input.Value);
			}
			return Expression;
		};
		const auto Collected = [&Make, &Scalar, Parameters](const FName Parameter, const float Otherwise) -> UMaterialExpression*
		{
			if (!Parameters)
			{
				return Scalar(Parameter, Otherwise);
			}
			UMaterialExpressionCollectionParameter* Expression = CastChecked<UMaterialExpressionCollectionParameter>(Make(UMaterialExpressionCollectionParameter::StaticClass()));
			Expression->Collection = Parameters;
			Expression->ParameterName = Parameter;
			Expression->ParameterId = Parameters->GetParameterId(Parameter);
			return Expression;
		};
		const auto ToWorld = [&Make](UMaterialExpression* Vector)
		{
			UMaterialExpressionTransform* World = CastChecked<UMaterialExpressionTransform>(Make(UMaterialExpressionTransform::StaticClass()));
			World->TransformSourceType = TRANSFORMSOURCE_Local;
			World->TransformType = TRANSFORM_World;
			UMaterialEditingLibrary::ConnectMaterialExpressions(Vector, FString(), World, FString());
			return World;
		};
		const auto View = [&Make](const EMaterialExposedViewProperty Property)
		{
			UMaterialExpressionViewProperty* Expression = CastChecked<UMaterialExpressionViewProperty>(Make(UMaterialExpressionViewProperty::StaticClass()));
			Expression->Property = Property;
			return Expression;
		};
		UMaterialExpression* Night = Collected(DreamCity::Night::Parameter, 0.0f);
		UMaterialExpression* CameraPos = Make(UMaterialExpressionCameraPositionWS::StaticClass());
		UMaterialExpressionWorldPosition* Before = CastChecked<UMaterialExpressionWorldPosition>(Make(UMaterialExpressionWorldPosition::StaticClass()));
		Before->WorldPositionShaderOffset = WPT_ExcludeAllShaderOffsets;

		// Faded in past the vehicles about the players, from where they stand for it to where they no longer do.
		const TPair<FName, UMaterialExpression*> FadeInputs[] = {
			{ TEXT("Pos"), Before },
			{ TEXT("CameraPos"), CameraPos },
			{ TEXT("NearFrom"), Scalar(Far::Parameters::NearFrom, Far::NearFrom) },
			{ TEXT("NearTo"), Scalar(Far::Parameters::NearTo, Far::NearTo) },
		};
		UMaterialExpressionCustom* Fade = Custom(TEXT("Far traffic fade"), CMOT_Float1, TEXT("return smoothstep(NearFrom, NearTo, length(Pos - CameraPos));\n"), FadeInputs);

		// Turned across to face the view, a metre and a half wide or a pixel and a half; onto its start by day or near.
		UMaterialExpression* Local = Make(UMaterialExpressionLocalPosition::StaticClass());
		UMaterialExpressionConstant3Vector* AlongX = CastChecked<UMaterialExpressionConstant3Vector>(Make(UMaterialExpressionConstant3Vector::StaticClass()));
		AlongX->Constant = FLinearColor(1.0f, 0.0f, 0.0f);
		UMaterialExpression* Way = ToWorld(AlongX);
		const TPair<FName, UMaterialExpression*> FacingInputs[] = {
			{ TEXT("Local"), Local },
			{ TEXT("LocalW"), ToWorld(Local) },
			{ TEXT("Pos"), Before },
			{ TEXT("Along"), Way },
			{ TEXT("CameraPos"), CameraPos },
			{ TEXT("TanHalfFov"), View(MEVP_TanHalfFieldOfView) },
			{ TEXT("ViewSize"), View(MEVP_ViewSize) },
			{ TEXT("Night"), Night },
			{ TEXT("Fade"), Fade },
		};
		UMaterialExpressionCustom* Facing = Custom(TEXT("Far traffic facing"), CMOT_Float3, Far::TrafficFacingCode(), FacingInputs);
		UMaterialEditingLibrary::ConnectMaterialProperty(Facing, FString(), MP_WorldPositionOffset);

		// Whether the view is ahead of its cars, seeing their headlights: worked out where its way is known, at its vertices.
		const TPair<FName, UMaterialExpression*> TowardInputs[] = { { TEXT("Along"), Way }, { TEXT("CameraPos"), CameraPos }, { TEXT("Pos"), Before } };
		UMaterialExpressionCustom* TowardAtVertex = Custom(TEXT("Far traffic toward"), CMOT_Float1, TEXT("return dot(Along, CameraPos - Pos) > 0.0 ? 1.0 : 0.0;\n"), TowardInputs);
		UMaterialExpressionVertexInterpolator* Toward = CastChecked<UMaterialExpressionVertexInterpolator>(Make(UMaterialExpressionVertexInterpolator::StaticClass()));
		Toward->Input.Connect(0, TowardAtVertex);

		// The tide of its day at the collection's hour (DreamCity::Far::TideTableOf).
		UMaterialExpressionTextureObjectParameter* Table = CastChecked<UMaterialExpressionTextureObjectParameter>(Make(UMaterialExpressionTextureObjectParameter::StaticClass()));
		Table->ParameterName = Far::Parameters::TideTable;
		Table->SamplerType = SAMPLERTYPE_LinearColor;
		Table->Texture = LoadObject<UTexture2D>(nullptr, TEXT("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"));
		const TPair<FName, UMaterialExpression*> TideInputs[] = { { TEXT("Table"), Table }, { TEXT("Hour"), Collected(DreamCity::Night::HourParameter, 12.0f) } };
		UMaterialExpressionCustom* Tide = Custom(TEXT("Far traffic tide"), CMOT_Float1, TEXT(
			"float At = fmod(Hour, 24.0);\n"
			"At = At < 0.0 ? At + 24.0 : At;\n"
			"return Texture2DSampleLevel(Table, TableSampler, float2((At * 4.0 + 0.5) / 96.0, 0.5), 0).r;\n"), TideInputs);

		// Its cars' lamps, lit as the vehicles' are (DreamCity::Far::TrafficCode).
		const TPair<FName, UMaterialExpression*> LampsInputs[] = {
			{ TEXT("Uv"), Make(UMaterialExpressionTextureCoordinate::StaticClass()) },
			{ TEXT("Along"), Data(BandData::Along) },
			{ TEXT("Length"), Data(BandData::Length) },
			{ TEXT("Random"), Data(BandData::Random) },
			{ TEXT("ToStop"), Data(BandData::ToStop) },
			{ TEXT("Seconds"), Make(UMaterialExpressionTime::StaticClass()) },
			{ TEXT("Tide"), Tide },
			{ TEXT("Density"), Scalar(Far::Parameters::Density, Far::LaneDensity) },
			{ TEXT("Night"), Night },
			{ TEXT("LampGlow"), Collected(DreamCity::Night::LampGlowParameter, 1.0f) },
			{ TEXT("Glow"), Scalar(Far::Parameters::TrafficGlow, 0.3f) },
			{ TEXT("Toward"), Toward },
			{ TEXT("Fade"), Fade },
		};
		UMaterialExpressionCustom* Lamps = Custom(TEXT("Far traffic"), CMOT_Float3, Far::TrafficCode(), LampsInputs);
		UMaterialEditingLibrary::ConnectMaterialProperty(Lamps, FString(), MP_EmissiveColor);
		UMaterialEditingLibrary::LayoutMaterialExpressions(Material);

		// Light alone, added over what is behind; drawn by the far view's instances, its bands made as the game starts.
		Material->BlendMode = BLEND_Additive;
		Material->SetShadingModel(MSM_Unlit);
		Material->TwoSided = true;
		Material->SetUsageByFlag(MATUSAGE_InstancedStaticMeshes, true);
		Material->PreEditChange(nullptr);
		Material->PostEditChange();
		return Material;
	}

	UMaterial* CreateScreenMaster(UObject* Outer, const FName Name, UMaterialParameterCollection* Parameters)
	{
		UMaterial* Material = NewObject<UMaterial>(Outer, Name, RF_Public | RF_Standalone);
		const auto Make = [Material](UClass* Class) { return UMaterialEditingLibrary::CreateMaterialExpression(Material, Class); };
		const auto Scalar = [&Make](const FName Parameter, const float Default)
		{
			UMaterialExpressionScalarParameter* Expression = CastChecked<UMaterialExpressionScalarParameter>(Make(UMaterialExpressionScalarParameter::StaticClass()));
			Expression->ParameterName = Parameter;
			Expression->DefaultValue = Default;
			return Expression;
		};

		// A dark glass panel, a little glossy, as a screen switched off is.
		UMaterialExpressionVectorParameter* Colour = CastChecked<UMaterialExpressionVectorParameter>(Make(UMaterialExpressionVectorParameter::StaticClass()));
		Colour->ParameterName = BaseColorName;
		Colour->DefaultValue = FLinearColor(0.012f, 0.013f, 0.015f);
		UMaterialEditingLibrary::ConnectMaterialProperty(Colour, FString(), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Scalar(RoughnessName, 0.18f), FString(), MP_Roughness);
		UMaterialEditingLibrary::ConnectMaterialProperty(Scalar(SpecularName, 0.6f), FString(), MP_Specular);

		// What it shows: a picture every eight seconds, each two colours from a muted wheel graded down the screen, a band
		// sweeping across it and a fine grid of its pixels, faded in and out; each screen at a time of its own. Brighter at
		// night, as Parameters' Night says.
		UMaterialExpressionCustom* Picture = CastChecked<UMaterialExpressionCustom>(Make(UMaterialExpressionCustom::StaticClass()));
		Picture->OutputType = CMOT_Float3;
		Picture->Description = TEXT("Screen picture");
		Picture->Code = TEXT(
			"float t = Time / max(Hold, 0.1) + Random * 17.0;\n"
			"float frame = floor(t);\n"
			"float phase = frac(t);\n"
			"float hue = frac(frame * 0.618034 + Random * 3.7);\n"
			"float3 a = 0.5 + 0.5 * cos(6.28318 * (float3(0.0, 0.33, 0.67) + hue));\n"
			"float3 b = 0.5 + 0.5 * cos(6.28318 * (float3(0.0, 0.33, 0.67) + hue + 0.42));\n"
			"float along = (Pos.x + Pos.y) / 100.0;\n"
			"float up = Pos.z / 100.0;\n"
			"float3 c = lerp(a, b, smoothstep(0.0, 1.0, frac(up / 4.0)));\n"
			"c = lerp(dot(c, float3(0.3, 0.59, 0.11)).xxx, c, Saturation);\n"
			"float band = smoothstep(0.35, 0.5, abs(frac(along / 6.0 - phase * 1.5) - 0.5));\n"
			"c *= 0.7 + 0.3 * band;\n"
			"float2 cell = frac(float2(along, up) * 16.0);\n"
			"c *= 0.8 + 0.2 * step(0.18, min(cell.x, cell.y));\n"
			"float fade = smoothstep(0.0, 0.06, phase) * smoothstep(1.0, 0.94, phase);\n"
			"return c * lerp(Day, AtNight * Shops, Night) * (0.35 + 0.65 * fade);\n");
		Picture->Inputs.Reset();
		UMaterialExpression* NightInput = Scalar(TEXT("NightValue"), 0.0f);
		UMaterialExpression* ShopsInput = Scalar(TEXT("ShopsValue"), 1.0f);
		if (Parameters)
		{
			UMaterialExpressionCollectionParameter* Night = CastChecked<UMaterialExpressionCollectionParameter>(Make(UMaterialExpressionCollectionParameter::StaticClass()));
			Night->Collection = Parameters;
			Night->ParameterName = DreamCity::Night::Parameter;
			Night->ParameterId = Parameters->GetParameterId(DreamCity::Night::Parameter);
			NightInput = Night;
			// A screen is a shop's sign, as brightly lit as the city has its shops (FDreamCityNightLight).
			UMaterialExpressionCollectionParameter* Shops = CastChecked<UMaterialExpressionCollectionParameter>(Make(UMaterialExpressionCollectionParameter::StaticClass()));
			Shops->Collection = Parameters;
			Shops->ParameterName = DreamCity::Night::ShopGlowParameter;
			Shops->ParameterId = Parameters->GetParameterId(DreamCity::Night::ShopGlowParameter);
			ShopsInput = Shops;
		}
		const TPair<FName, UMaterialExpression*> Inputs[] = {
			{ TEXT("Pos"), Make(UMaterialExpressionWorldPosition::StaticClass()) },
			{ TEXT("Time"), Make(UMaterialExpressionTime::StaticClass()) },
			{ TEXT("Random"), Make(UMaterialExpressionPerInstanceRandom::StaticClass()) },
			{ TEXT("Night"), NightInput },
			{ TEXT("Shops"), ShopsInput },
			{ TEXT("Hold"), Scalar(TEXT("Hold"), 8.0f) },
			{ TEXT("Saturation"), Scalar(TEXT("Saturation"), 0.7f) },
			{ TEXT("Day"), Scalar(TEXT("Day"), 2.0f) },
			{ TEXT("AtNight"), Scalar(TEXT("AtNight"), 6.0f) },
		};
		for (const TPair<FName, UMaterialExpression*>& Input : Inputs)
		{
			FCustomInput& Each = Picture->Inputs.AddDefaulted_GetRef();
			Each.InputName = Input.Key;
			Each.Input.Connect(0, Input.Value);
		}
		UMaterialEditingLibrary::ConnectMaterialProperty(Picture, FString(), MP_EmissiveColor);
		UMaterialEditingLibrary::LayoutMaterialExpressions(Material);

		Material->SetUsageByFlag(MATUSAGE_InstancedStaticMeshes, true);
		Material->SetUsageByFlag(MATUSAGE_Nanite, true);
		Material->PreEditChange(nullptr);
		Material->PostEditChange();
		return Material;
	}

	UMaterial* CreateHologramMaster(UObject* Outer, const FName Name, UMaterialParameterCollection* Parameters)
	{
		UMaterial* Material = NewObject<UMaterial>(Outer, Name, RF_Public | RF_Standalone);
		const auto Make = [Material](UClass* Class) { return UMaterialEditingLibrary::CreateMaterialExpression(Material, Class); };
		const auto Scalar = [&Make](const FName Parameter, const float Default)
		{
			UMaterialExpressionScalarParameter* Expression = CastChecked<UMaterialExpressionScalarParameter>(Make(UMaterialExpressionScalarParameter::StaticClass()));
			Expression->ParameterName = Parameter;
			Expression->DefaultValue = Default;
			return Expression;
		};
		UMaterialExpressionVectorParameter* Tint = CastChecked<UMaterialExpressionVectorParameter>(Make(UMaterialExpressionVectorParameter::StaticClass()));
		Tint->ParameterName = TEXT("Tint");
		Tint->DefaultValue = FLinearColor(0.22f, 0.72f, 1.0f);
		UMaterialExpression* NightInput = Scalar(TEXT("NightValue"), 0.0f);
		if (Parameters)
		{
			UMaterialExpressionCollectionParameter* Night = CastChecked<UMaterialExpressionCollectionParameter>(Make(UMaterialExpressionCollectionParameter::StaticClass()));
			Night->Collection = Parameters;
			Night->ParameterName = DreamCity::Night::Parameter;
			Night->ParameterId = Parameters->GetParameterId(DreamCity::Night::Parameter);
			NightInput = Night;
		}

		// Its edge seen side on brightest, its middle a quarter of it; fine lines 6 cm apart climbing it, a band sweeping up a
		// 2.4 m length of it in four seconds; one frame in a dozen or so a flicker down to two thirds.
		UMaterialExpressionCustom* Light = CastChecked<UMaterialExpressionCustom>(Make(UMaterialExpressionCustom::StaticClass()));
		Light->OutputType = CMOT_Float3;
		Light->Description = TEXT("Hologram light");
		Light->Code = TEXT(
			"float3 view = normalize(Camera - Pos);\n"
			"float rim = pow(1.0 - saturate(abs(dot(normalize(Normal), view))), 2.0);\n"
			"float lines = 0.55 + 0.45 * smoothstep(0.15, 0.35, abs(frac(Pos.z / 6.0 - Time * 0.6) - 0.5));\n"
			"float band = smoothstep(0.42, 0.5, abs(frac(Pos.z / 240.0 - Time * 0.25 - Random * 3.1) - 0.5));\n"
			"float n = frac(sin(floor(Time * 14.0) * 12.9898 + Random * 78.233) * 43758.5453);\n"
			"float flicker = n < 0.08 ? 0.66 : 1.0;\n"
			"float glow = Glow * ((0.25 + 0.75 * rim) * lines + 0.8 * band);\n"
			"return Tint * glow * flicker * lerp(Day, AtNight, Night);\n");
		Light->Inputs.Reset();
		const TPair<FName, UMaterialExpression*> Inputs[] = {
			{ TEXT("Pos"), Make(UMaterialExpressionWorldPosition::StaticClass()) },
			{ TEXT("Camera"), Make(UMaterialExpressionCameraPositionWS::StaticClass()) },
			{ TEXT("Normal"), Make(UMaterialExpressionVertexNormalWS::StaticClass()) },
			{ TEXT("Time"), Make(UMaterialExpressionTime::StaticClass()) },
			{ TEXT("Random"), Make(UMaterialExpressionPerInstanceRandom::StaticClass()) },
			{ TEXT("Night"), NightInput },
			{ TEXT("Tint"), Tint },
			{ TEXT("Glow"), Scalar(TEXT("Glow"), 1.0f) },
			{ TEXT("Day"), Scalar(TEXT("Day"), 0.8f) },
			{ TEXT("AtNight"), Scalar(TEXT("AtNight"), 3.0f) },
		};
		for (const TPair<FName, UMaterialExpression*>& Input : Inputs)
		{
			FCustomInput& Each = Light->Inputs.AddDefaulted_GetRef();
			Each.InputName = Input.Key;
			Each.Input.Connect(0, Input.Value);
		}
		UMaterialEditingLibrary::ConnectMaterialProperty(Light, FString(), MP_EmissiveColor);
		UMaterialEditingLibrary::LayoutMaterialExpressions(Material);

		// Light alone, added over what is behind, from either side; drawn by a city's instances, never Nanite.
		Material->BlendMode = BLEND_Additive;
		Material->SetShadingModel(MSM_Unlit);
		Material->TwoSided = true;
		Material->SetUsageByFlag(MATUSAGE_InstancedStaticMeshes, true);
		Material->PreEditChange(nullptr);
		Material->PostEditChange();
		return Material;
	}

	UMaterial* CreateAdMaster(UObject* Outer, const FName Name, UMaterialParameterCollection* Parameters, UMaterialFunction* Words, UTexture* NoWords)
	{
		UMaterial* Material = NewObject<UMaterial>(Outer, Name, RF_Public | RF_Standalone);
		const auto Make = [Material](UClass* Class) { return UMaterialEditingLibrary::CreateMaterialExpression(Material, Class); };
		const auto Scalar = [&Make](const FName Parameter, const float Default)
		{
			UMaterialExpressionScalarParameter* Expression = CastChecked<UMaterialExpressionScalarParameter>(Make(UMaterialExpressionScalarParameter::StaticClass()));
			Expression->ParameterName = Parameter;
			Expression->DefaultValue = Default;
			return Expression;
		};
		const auto Coordinates = [&Make](const int32 Channel)
		{
			UMaterialExpressionTextureCoordinate* Expression = CastChecked<UMaterialExpressionTextureCoordinate>(Make(UMaterialExpressionTextureCoordinate::StaticClass()));
			Expression->CoordinateIndex = Channel;
			return Expression;
		};
		const auto Custom = [&Make](const TCHAR* Description, const ECustomMaterialOutputType Type, const FString& Code, const TConstArrayView<TPair<FName, UMaterialExpression*>> Inputs)
		{
			UMaterialExpressionCustom* Expression = CastChecked<UMaterialExpressionCustom>(Make(UMaterialExpressionCustom::StaticClass()));
			Expression->OutputType = Type;
			Expression->Description = Description;
			Expression->Code = Code;
			Expression->Inputs.Reset();
			for (const TPair<FName, UMaterialExpression*>& Input : Inputs)
			{
				FCustomInput& Each = Expression->Inputs.AddDefaulted_GetRef();
				Each.InputName = Input.Key;
				Each.Input.Connect(0, Input.Value);
			}
			return Expression;
		};
		UMaterialExpression* NightInput = Scalar(TEXT("NightValue"), 0.0f);
		UMaterialExpression* ShopsInput = Scalar(TEXT("ShopsValue"), 1.0f);
		UMaterialExpression* HourInput = Scalar(TEXT("HourValue"), 12.0f);
		if (Parameters)
		{
			// A parameter of the collection the night is read from, by its identity.
			const auto Collected = [&Make, Parameters](const FName Parameter)
			{
				UMaterialExpressionCollectionParameter* Expression = CastChecked<UMaterialExpressionCollectionParameter>(Make(UMaterialExpressionCollectionParameter::StaticClass()));
				Expression->Collection = Parameters;
				Expression->ParameterName = Parameter;
				Expression->ParameterId = Parameters->GetParameterId(Parameter);
				return Expression;
			};
			NightInput = Collected(DreamCity::Night::Parameter);
			// An ad is a shop's sign, as brightly lit as the city has its shops (FDreamCityNightLight).
			ShopsInput = Collected(DreamCity::Night::ShopGlowParameter);
			HourInput = Collected(DreamCity::Night::HourParameter);
		}

		// The picture its face shows (DreamCity::Adverts): of the atlas, the cell its corners carry, the face's place on the
		// picture inside the cell's padding; turned every Hold seconds to the cell of the next version, cut, rolled down as a
		// scrolling lightbox's or faded across Turn seconds, each face at a time of its own. Read with the face's own gradients,
		// not the atlas's, which jump where the picture turns, shortened so no lower mip reaches past the padding into a
		// neighbour; drawn towards its own grey by Saturation and tinted.
		UMaterialExpressionTextureObjectParameter* Atlas = CastChecked<UMaterialExpressionTextureObjectParameter>(Make(UMaterialExpressionTextureObjectParameter::StaticClass()));
		Atlas->ParameterName = TEXT("Atlas");
		Atlas->SamplerType = SAMPLERTYPE_Color;
		Atlas->Texture = LoadObject<UTexture2D>(nullptr, TEXT("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"));
		UMaterialExpressionVectorParameter* Tint = CastChecked<UMaterialExpressionVectorParameter>(Make(UMaterialExpressionVectorParameter::StaticClass()));
		Tint->ParameterName = TEXT("Tint");
		Tint->DefaultValue = FLinearColor::White;
		UMaterialExpression* Picture = Custom(TEXT("Ad picture"), CMOT_Float3, TEXT(
			"float cols = max(Columns, 1.0);\n"
			"float rows = max(Rows, 1.0);\n"
			"float span = max(round(Span.x), 1.0);\n"
			"float2 cell = float2(1.0 / cols, 1.0 / rows);\n"
			"float2 pad = Pad / max(Texels, 1.0);\n"
			"float2 inner = max(float2(span * cell.x, cell.y) - 2.0 * pad, 1e-6);\n"
			"float2 uv = saturate(Face);\n"
			"float page = 0.0;\n"
			"float turn = 0.0;\n"
			"if (Hold > 0.0)\n"
			"{\n"
			"    float clock = Time / Hold + Span.y * 7.31;\n"
			"    page = floor(clock);\n"
			"    turn = saturate((frac(clock) * Hold - (Hold - Turn)) / max(Turn, 0.01));\n"
			"}\n"
			"bool even = frac(page * 0.5) < 0.25;\n"
			"float a = round(even ? Cells.x : Cells.y);\n"
			"float b = round(even ? Cells.y : Cells.x);\n"
			"float eased = turn * turn * (3.0 - 2.0 * turn);\n"
			"float2 uvA = uv;\n"
			"float2 uvB = uv;\n"
			"float toB = 0.0;\n"
			"float seam = 1.0;\n"
			"if (Mode > 0.5 && Mode < 1.5)\n"
			"{\n"
			"    toB = uv.y < eased ? 1.0 : 0.0;\n"
			"    uvA.y = uv.y - eased;\n"
			"    uvB.y = uv.y - eased + 1.0;\n"
			"    seam = turn > 0.0 && turn < 1.0 ? lerp(1.0 - Seam, 1.0, smoothstep(0.0, 0.012, abs(uv.y - eased))) : 1.0;\n"
			"}\n"
			"else if (Mode > 1.5)\n"
			"{\n"
			"    toB = eased;\n"
			"}\n"
			"else\n"
			"{\n"
			"    toB = step(0.5, turn);\n"
			"}\n"
			"float2 originA = float2(fmod(a, cols), floor(a / cols)) * cell;\n"
			"float2 originB = float2(fmod(b, cols), floor(b / cols)) * cell;\n"
			"float2 atlasA = originA + pad + saturate(uvA) * inner;\n"
			"float2 atlasB = originB + pad + saturate(uvB) * inner;\n"
			"float2 gx = ddx(uv) * inner;\n"
			"float2 gy = ddy(uv) * inner;\n"
			"float footprint = max(length(gx), length(gy)) * max(Texels, 1.0);\n"
			"float shorten = min(1.0, max(Pad, 1.0) / max(footprint, 1e-6));\n"
			"gx *= shorten;\n"
			"gy *= shorten;\n"
			"float3 c = lerp(Texture2DSampleGrad(Tex, TexSampler, atlasA, gx, gy).rgb, Texture2DSampleGrad(Tex, TexSampler, atlasB, gx, gy).rgb, toB) * seam;\n"
			"float grey = dot(c, float3(0.2126, 0.7152, 0.0722));\n"
			"return lerp(grey.xxx, c, Saturation) * Tint.rgb;\n"),
			{
				{ TEXT("Tex"), Atlas },
				{ TEXT("Face"), Coordinates(0) },
				{ TEXT("Cells"), Coordinates(1) },
				{ TEXT("Span"), Coordinates(2) },
				{ TEXT("Time"), Make(UMaterialExpressionTime::StaticClass()) },
				{ TEXT("Columns"), Scalar(TEXT("Columns"), 1.0f) },
				{ TEXT("Rows"), Scalar(TEXT("Rows"), 1.0f) },
				{ TEXT("Pad"), Scalar(TEXT("Pad"), 0.0f) },
				{ TEXT("Texels"), Scalar(TEXT("Texels"), 2048.0f) },
				{ TEXT("Hold"), Scalar(TEXT("Hold"), 0.0f) },
				{ TEXT("Turn"), Scalar(TEXT("Turn"), 1.2f) },
				{ TEXT("Mode"), Scalar(TEXT("Mode"), 0.0f) },
				{ TEXT("Seam"), Scalar(TEXT("Seam"), 0.6f) },
				{ TEXT("Saturation"), Scalar(TEXT("Saturation"), 0.85f) },
				{ TEXT("Tint"), Tint },
			});
		// Its brand's word over it, in the ink its corners carry, where its city's atlas of words has it (CreateWordsFunction):
		// its corners where they fall in the word's cell, the fourth texture coordinates, and the cell, the fifth and sixth;
		// no word with no atlas, or no cell.
		if (Words)
		{
			UMaterialExpressionComponentMask* Ink = CastChecked<UMaterialExpressionComponentMask>(Make(UMaterialExpressionComponentMask::StaticClass()));
			Ink->Input.Connect(0, Make(UMaterialExpressionVertexColor::StaticClass()));
			Ink->R = true;
			Ink->G = true;
			Ink->B = true;
			Ink->A = false;
			UMaterialExpressionLinearInterpolate* Inked = CastChecked<UMaterialExpressionLinearInterpolate>(Make(UMaterialExpressionLinearInterpolate::StaticClass()));
			Inked->A.Connect(0, Picture);
			Inked->B.Connect(0, Ink);
			Inked->Alpha.Connect(0, ReadWords(Material, Words, NoWords, 3, 4, 5, 0.0f));
			Picture = Inked;
		}

		// How brightly it gives light: Day by day, AtNight times the city's shops' factor at night, as Night goes between;
		// switched off from OffFrom to OffTo, each face within half an hour of the others by its own random, its third
		// coordinates' second (none where the two are one hour).
		UMaterialExpression* Glow = Custom(TEXT("Ad glow"), CMOT_Float1, TEXT(
			"float on = 1.0;\n"
			"float span = fmod(OffTo - OffFrom + 24.0, 24.0);\n"
			"if (span > 0.01)\n"
			"{\n"
			"    float since = fmod(Hour - OffFrom - Random.y * 0.5 + 48.0, 24.0);\n"
			"    on = since < span ? 0.0 : 1.0;\n"
			"}\n"
			"return lerp(Day, AtNight * Shops, Night) * on;\n"),
			{
				{ TEXT("Random"), Coordinates(2) },
				{ TEXT("Night"), NightInput },
				{ TEXT("Shops"), ShopsInput },
				{ TEXT("Hour"), HourInput },
				{ TEXT("Day"), Scalar(TEXT("Day"), 0.0f) },
				{ TEXT("AtNight"), Scalar(TEXT("AtNight"), 0.0f) },
				{ TEXT("OffFrom"), Scalar(TEXT("OffFrom"), 0.0f) },
				{ TEXT("OffTo"), Scalar(TEXT("OffTo"), 0.0f) },
			});
		// A printed face shows its picture as its colour, Paper of it; a screen's glass is dark. Its light is its picture's.
		UMaterialExpressionLinearInterpolate* Printed = CastChecked<UMaterialExpressionLinearInterpolate>(Make(UMaterialExpressionLinearInterpolate::StaticClass()));
		UMaterialExpressionConstant3Vector* Glass = CastChecked<UMaterialExpressionConstant3Vector>(Make(UMaterialExpressionConstant3Vector::StaticClass()));
		Glass->Constant = FLinearColor(0.012f, 0.013f, 0.015f);
		Printed->A.Connect(0, Glass);
		Printed->B.Connect(0, Picture);
		Printed->Alpha.Connect(0, Scalar(TEXT("Paper"), 1.0f));
		UMaterialEditingLibrary::ConnectMaterialProperty(Printed, FString(), MP_BaseColor);
		UMaterialExpressionMultiply* Lit = CastChecked<UMaterialExpressionMultiply>(Make(UMaterialExpressionMultiply::StaticClass()));
		Lit->A.Connect(0, Picture);
		Lit->B.Connect(0, Glow);
		UMaterialEditingLibrary::ConnectMaterialProperty(Lit, FString(), MP_EmissiveColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Scalar(RoughnessName, 0.35f), FString(), MP_Roughness);
		UMaterialEditingLibrary::ConnectMaterialProperty(Scalar(SpecularName, 0.5f), FString(), MP_Specular);
		UMaterialEditingLibrary::LayoutMaterialExpressions(Material);

		Material->SetUsageByFlag(MATUSAGE_InstancedStaticMeshes, true);
		Material->SetUsageByFlag(MATUSAGE_Nanite, true);
		Material->PreEditChange(nullptr);
		Material->PostEditChange();
		return Material;
	}

	UMaterial* CreateLeafMaster(UObject* Outer, const FName Name, UMaterialParameterCollection* Parameters)
	{
		UMaterial* Material = NewObject<UMaterial>(Outer, Name, RF_Public | RF_Standalone);
		const auto Make = [Material](UClass* Class) { return UMaterialEditingLibrary::CreateMaterialExpression(Material, Class); };
		UMaterialExpression* Wetness = nullptr;
		if (Parameters)
		{
			UMaterialExpressionCollectionParameter* Collected = CastChecked<UMaterialExpressionCollectionParameter>(Make(UMaterialExpressionCollectionParameter::StaticClass()));
			Collected->Collection = Parameters;
			Collected->ParameterName = DreamCity::Weather::Wetness;
			Collected->ParameterId = Parameters->GetParameterId(DreamCity::Weather::Wetness);
			Wetness = Collected;
		}
		else
		{
			UMaterialExpressionConstant* Dry = CastChecked<UMaterialExpressionConstant>(Make(UMaterialExpressionConstant::StaticClass()));
			Dry->R = 0.0f;
			Wetness = Dry;
		}
		const auto Custom = [&Make](const TCHAR* Description, const ECustomMaterialOutputType Type, const FString& Code, const TConstArrayView<TPair<FName, UMaterialExpression*>> Inputs)
		{
			UMaterialExpressionCustom* Expression = CastChecked<UMaterialExpressionCustom>(Make(UMaterialExpressionCustom::StaticClass()));
			Expression->OutputType = Type;
			Expression->Description = Description;
			Expression->Code = Code;
			Expression->Inputs.Reset();
			for (const TPair<FName, UMaterialExpression*>& Input : Inputs)
			{
				FCustomInput& Each = Expression->Inputs.AddDefaulted_GetRef();
				Each.InputName = Input.Key;
				Each.Input.Connect(0, Input.Value);
			}
			return Expression;
		};
		const auto Mask = [&Make](UMaterialExpression* Of, const bool bColour)
		{
			UMaterialExpressionComponentMask* Expression = CastChecked<UMaterialExpressionComponentMask>(Make(UMaterialExpressionComponentMask::StaticClass()));
			Expression->Input.Connect(0, Of);
			Expression->R = bColour;
			Expression->G = bColour;
			Expression->B = bColour;
			Expression->A = !bColour;
			return Expression;
		};
		// A leaf on its quad as the ground draws its fallen leaves (LeafEdge, LeafColour, the same code): its frame from the
		// quad's texture coordinates -- the quad square, the leaf across it, its length along the first -- its randoms from the
		// particle's own (Particles.MaterialRandom); the colour what draws it gives it where it says so (alpha 1, a crown's
		// leaf), or else one of the ground's browns as the ground picks them, tinted as the ground's patches are where it is;
		// its rib darker either way; wet, darker, as a wet street's leaves are. Out of the leaf's edge, nothing.
		UMaterialExpressionTruncateLWC* Here = CastChecked<UMaterialExpressionTruncateLWC>(Make(UMaterialExpressionTruncateLWC::StaticClass()));
		Here->Input.Connect(0, Make(UMaterialExpressionWorldPosition::StaticClass()));
		UMaterialExpression* Colour = Make(UMaterialExpressionParticleColor::StaticClass());
		UMaterialExpressionCustom* Leaf = Custom(TEXT("Leaf"), CMOT_Float4, FString(TEXT(
			"float2 m = float2(lerp(-1.3, 1.05, UV.x), lerp(-1.175, 1.175, UV.y));\n"
			"float len = 1.0;\n"
			"float px = max(max(length(ddx(m)), length(ddy(m))), 1e-4);\n"
			"uint3 v = asuint(int3(int(saturate(Random) * 16777215.0), 7, 11));\n"
			"v = v * 1664525u + 1013904223u;\n"
			"v.x += v.y * v.z; v.y += v.z * v.x; v.z += v.x * v.y; v ^= v >> 16u;\n"
			"v.x += v.y * v.z; v.y += v.z * v.x; v.z += v.x * v.y;\n"
			"float3 g = float3(v & 0xFFFFFFu) / 16777216.0;\n"
			"float2 p = Pos.xy;\n"))
			+ LeafBrowns + LeafPatches + LeafEdge + LeafColour + TEXT(
			"float3 own = Colour.a > 0.5 ? Colour.rgb * rib : c;\n"
			"return float4(own * lerp(1.0, 0.55, saturate(Wetness)), edge);\n"),
			{ { TEXT("UV"), Make(UMaterialExpressionTextureCoordinate::StaticClass()) }, { TEXT("Random"), Make(UMaterialExpressionParticleRandom::StaticClass()) },
				{ TEXT("Pos"), Here }, { TEXT("Colour"), Colour }, { TEXT("Wetness"), Wetness } });
		// The particle's colour whole, its alpha too: the expression's first output is its colour alone, its sixth all four.
		for (FCustomInput& Input : Leaf->Inputs)
		{
			if (Input.InputName == TEXT("Colour"))
			{
				Input.Input.Connect(5, Colour);
			}
		}
		// Glossier wet; as rough dry as the ground's fallen leaves (LitterRoughness), as specular as the ground.
		UMaterialExpressionCustom* Rough = Custom(TEXT("Leaf roughness"), CMOT_Float1, TEXT("return lerp(0.85, 0.3, saturate(Wetness));\n"),
			{ { TEXT("Wetness"), Wetness } });
		UMaterialExpressionConstant* Specular = CastChecked<UMaterialExpressionConstant>(Make(UMaterialExpressionConstant::StaticClass()));
		Specular->R = 0.5f;
		UMaterialEditingLibrary::ConnectMaterialProperty(Mask(Leaf, true), FString(), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Mask(Leaf, false), FString(), MP_OpacityMask);
		UMaterialEditingLibrary::ConnectMaterialProperty(Rough, FString(), MP_Roughness);
		UMaterialEditingLibrary::ConnectMaterialProperty(Specular, FString(), MP_Specular);
		UMaterialEditingLibrary::LayoutMaterialExpressions(Material);

		Material->BlendMode = BLEND_Masked;
		Material->OpacityMaskClipValue = 0.5f;
		Material->TwoSided = true;
		Material->SetUsageByFlag(MATUSAGE_NiagaraMeshParticles, true);
		Material->PreEditChange(nullptr);
		Material->PostEditChange();
		return Material;
	}

	UMaterialInstanceConstant* CreateAdInstance(UObject* Outer, const FName Name, UMaterialInterface* Parent, const FAdLook& Look)
	{
		UMaterialInstanceConstant* Instance = NewObject<UMaterialInstanceConstant>(Outer, Name, RF_Public | RF_Standalone);
		Instance->SetParentEditorOnly(Parent);
		const TPair<FName, float> Values[] = {
			{ TEXT("Day"), Look.Day }, { TEXT("AtNight"), Look.AtNight }, { TEXT("OffFrom"), Look.OffFrom }, { TEXT("OffTo"), Look.OffTo },
			{ TEXT("Paper"), Look.Paper }, { TEXT("Saturation"), Look.Saturation }, { TEXT("Hold"), Look.Hold }, { TEXT("Turn"), Look.Turn },
			{ TEXT("Mode"), Look.Mode }, { RoughnessName, Look.Roughness },
		};
		for (const TPair<FName, float>& Value : Values)
		{
			Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(Value.Key), Value.Value);
		}
		Instance->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(TEXT("Tint")), Look.Tint);
		Instance->PostEditChange();
		return Instance;
	}

	TArray<TPair<FString, FAdLook>> AdLooks()
	{
		// A printed poster: its picture, no light of its own -- the street's lights and the sky light it.
		FAdLook Paper;
		Paper.Roughness = 0.75f;
		Paper.Saturation = 0.8f;
		// A lightbox's: lit from behind, a little by day and as a shop's sign at night, out from one to six in the morning.
		FAdLook Back;
		Back.Day = 0.8f;
		Back.AtNight = 4.0f;
		Back.OffFrom = 1.0f;
		Back.OffTo = 6.0f;
		Back.Paper = 0.8f;
		Back.Roughness = 0.3f;
		// A billboard's: printed, its lamps on it at night, out from one to six.
		FAdLook Front;
		Front.AtNight = 1.5f;
		Front.OffFrom = 1.0f;
		Front.OffTo = 6.0f;
		Front.Roughness = 0.6f;
		return {
			{ FString(AdPaperPath), Paper },
			{ FString(AdBackPath), Back },
			{ FString(AdFrontPath), Front },
		};
	}

	FAdLook BlankLightboxLook()
	{
		// A lightbox with no picture: its panel alone, a warm white, lit as a lightbox is but softer.
		FAdLook Blank;
		Blank.Day = 0.6f;
		Blank.AtNight = 2.5f;
		Blank.Paper = 0.8f;
		Blank.Saturation = 1.0f;
		Blank.Roughness = 0.3f;
		Blank.Tint = FLinearColor(0.92f, 0.88f, 0.80f);
		return Blank;
	}

	UMaterial* CreateMaster(UObject* Outer, const FName Name, UMaterialParameterCollection* Parameters, UMaterialFunction* Weather, UMaterialFunction* Season)
	{
		return MakeMaster(Outer, Name, false, Parameters, Weather, nullptr, nullptr, Season);
	}

	UMaterial* CreateFacesMaster(UObject* Outer, const FName Name, const bool bRoofTiles, UMaterialParameterCollection* Parameters, UMaterialFunction* Weather, UMaterialFunction* Season)
	{
		UMaterial* Material = MakeMaster(Outer, Name, bRoofTiles, Parameters, Weather, nullptr, nullptr, Season);
		Material->MaterialDecalResponse = MDR_None;
		Material->PostEditChange();
		return Material;
	}

	bool IsFaceStreet(const FString& Path)
	{
		const FString Name = FPackageName::GetShortName(Path);
		if (!Name.StartsWith(TEXT("MI_")))
		{
			return false;
		}
		const int64 Value = StaticEnum<EDreamCitySurfaceKind>()->GetValueByNameString(Name.RightChop(3));
		return Value != INDEX_NONE && DreamCity::Decals::OfKind(static_cast<EDreamCitySurfaceKind>(Value)) == EDreamCityDecalTaking::Refuses;
	}

	UMaterial* CreateRoofMaster(UObject* Outer, const FName Name, UMaterialParameterCollection* Parameters, UMaterialFunction* Weather, UMaterialFunction* Season)
	{
		return MakeMaster(Outer, Name, true, Parameters, Weather, nullptr, nullptr, Season);
	}

	UMaterial* CreateWordsMaster(UObject* Outer, const FName Name, UMaterialParameterCollection* Parameters, UMaterialFunction* Weather, UMaterialFunction* Words, UTexture* NoWords)
	{
		return MakeMaster(Outer, Name, false, Parameters, Weather, Words, NoWords);
	}

	UMaterial* CreateRaisedMaster(UObject* Outer, const FName Name, UMaterialParameterCollection* Parameters, UMaterialFunction* Weather, UMaterialFunction* Season)
	{
		return MakeMaster(Outer, Name, false, Parameters, Weather, nullptr, nullptr, Season, /*bFades=*/true);
	}

	UMaterialInstanceConstant* CreateRoofInstance(UObject* Outer, const FName Name, UMaterialInterface* Master, const FRoofLook& Look)
	{
		UMaterialInstanceConstant* Instance = CreateInstance(Outer, Name, Master, Look.Surface);
		const TPair<FName, float> Values[] = {
			{ TileWidthName, Look.TileWidth }, { CourseName, Look.Course }, { WavesName, Look.Waves }, { WaveDepthName, Look.WaveDepth },
			{ CourseLiftName, Look.CourseLift }, { JointName, Look.Joint }, { StaggerName, Look.bStaggered ? 1.0f : 0.0f },
			{ TroughShadeName, Look.TroughShade }, { LapShadeName, Look.LapShade }, { JointShadeName, Look.JointShade }, { TileVariationName, Look.TileVariation },
		};
		for (const TPair<FName, float>& Value : Values)
		{
			Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(Value.Key), Value.Value);
		}
		Instance->PostEditChange();
		return Instance;
	}

	UMaterialInstanceConstant* CreateInstance(UObject* Outer, const FName Name, UMaterialInterface* Master, const FSurfaceLook& Look)
	{
		UMaterialInstanceConstant* Instance = NewObject<UMaterialInstanceConstant>(Outer, Name, RF_Public | RF_Standalone);
		Instance->SetParentEditorOnly(Master);
		Instance->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(BaseColorName), FLinearColor::FromSRGBColor(Look.Colour));
		Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(RoughnessName), Look.Roughness);
		Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(MetallicName), Look.Metallic);
		Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(SpecularName), Look.Specular);
		Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(InstanceVariationName), Look.InstanceVariation);
		Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(WorldVariationName), Look.WorldVariation);
		Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(GrainName), Look.Grain);
		if (Look.Grimy != 1.0f)
		{
			Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(GrimyName), Look.Grimy);
		}
		if (Look.Weathered != 1.0f)
		{
			Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(WeatheredName), Look.Weathered);
		}
		if (Look.Ink != 1.0f)
		{
			Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(InkName), Look.Ink);
		}
		if (Look.Emissive > 0.0f)
		{
			Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(EmissiveName), Look.Emissive);
		}
		if (Look.NightGlow > 0.0f)
		{
			Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(NightGlowName), Look.NightGlow);
			Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(NightShareName), Look.NightShare);
			if (Look.NightGroup != DreamCity::Night::WindowGroup)
			{
				Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(NightGroupName), Look.NightGroup);
			}
			if (Look.NightTint > 0.0f)
			{
				Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(NightTintName), Look.NightTint);
			}
			Instance->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(NightColourName), FLinearColor::FromSRGBColor(Look.NightColour));
		}
		// A plant following the season, and a surface fallen leaves gather on: each a static switch of the master, off unless said.
		if (Look.bSeasonal)
		{
			const FSeasonLook& Season = Look.Season;
			Instance->SetStaticSwitchParameterValueEditorOnly(FMaterialParameterInfo(SeasonalName), true);
			const TPair<FName, FLinearColor> Tints[] = {
				{ SpringTintName, Season.SpringTint }, { SummerTintName, Season.SummerTint }, { AutumnTintName, Season.AutumnTint }, { WinterTintName, Season.WinterTint },
			};
			for (const TPair<FName, FLinearColor>& Tint : Tints)
			{
				Instance->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(Tint.Key), Tint.Value);
			}
			const TPair<FName, float> Values[] = {
				{ SpringLeavesName, Season.SpringLeaves }, { SummerLeavesName, Season.SummerLeaves }, { AutumnLeavesName, Season.AutumnLeaves },
				{ WinterLeavesName, Season.WinterLeaves }, { SeasonShiftName, Season.Shift }, { SeasonSpreadName, Season.Spread },
				{ ClumpSpreadName, Season.ClumpSpread }, { ClumpSizeName, Season.ClumpSize }, { SeasonedName, Season.Seasoned },
			};
			for (const TPair<FName, float>& Value : Values)
			{
				Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(Value.Key), Value.Value);
			}
		}
		if (Look.bShownByShop)
		{
			Instance->SetStaticSwitchParameterValueEditorOnly(FMaterialParameterInfo(ShownByShopName), true);
		}
		if (Look.bTrampled)
		{
			Instance->SetStaticSwitchParameterValueEditorOnly(FMaterialParameterInfo(TrampledName), true);
		}
		if (Look.Litter > 0.0f)
		{
			Instance->SetStaticSwitchParameterValueEditorOnly(FMaterialParameterInfo(LitteredName), true);
			Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(LitterAmountName), Look.Litter);
			if (Look.Gutter > 0.0f)
			{
				Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(GutterName), Look.Gutter);
			}
		}
		Instance->PostEditChange();
		return Instance;
	}

	UMaterialFunction* CreateVehicleFunction(UObject* Outer, const FName Name)
	{
		namespace Traffic = DreamCity::Traffic;
		UMaterialFunction* Function = NewObject<UMaterialFunction>(Outer, Name, RF_Public | RF_Standalone);
		Function->Description = TEXT("A vehicle as the city paints it and lights its lamps, from the seven floats each vehicle carries: an instance's custom data 0 "
			"to 6, else its component's custom primitive data 0 to 6 (Traffic.md, Paint and lights).");
		Function->bExposeToLibrary = true;
		const auto Make = [Function](UClass* Class) { return UMaterialEditingLibrary::CreateMaterialExpressionInFunction(Function, Class); };
		int32 Priority = 0;
		const auto Input = [&Make, &Priority](const FName InputName, const EFunctionInputType Type, const FVector4f& Default, const TCHAR* Description)
		{
			UMaterialExpressionFunctionInput* Expression = CastChecked<UMaterialExpressionFunctionInput>(Make(UMaterialExpressionFunctionInput::StaticClass()));
			Expression->InputName = InputName;
			Expression->InputType = Type;
			Expression->PreviewValue = Default;
			Expression->bUsePreviewValueAsDefault = true;
			Expression->Description = Description;
			Expression->SortPriority = Priority++;
			return Expression;
		};
		const auto Custom = [&Make](const FString& Code, const ECustomMaterialOutputType Output, const TCHAR* Description, const TArray<TPair<FName, UMaterialExpression*>>& Inputs)
		{
			UMaterialExpressionCustom* Expression = CastChecked<UMaterialExpressionCustom>(Make(UMaterialExpressionCustom::StaticClass()));
			Expression->Code = Code;
			Expression->OutputType = Output;
			Expression->Description = Description;
			Expression->Inputs.Reset();
			for (const TPair<FName, UMaterialExpression*>& Each : Inputs)
			{
				FCustomInput& Added = Expression->Inputs.AddDefaulted_GetRef();
				Added.InputName = Each.Key;
				Added.Input.Connect(0, Each.Value);
			}
			return Expression;
		};
		// A float of the look: the instance's, of one drawn among others; else its component's own, an actor's.
		const auto Data = [&Make](const int32 Index, const TCHAR* Parameter)
		{
			UMaterialExpressionScalarParameter* Primitive = CastChecked<UMaterialExpressionScalarParameter>(Make(UMaterialExpressionScalarParameter::StaticClass()));
			Primitive->ParameterName = Parameter;
			Primitive->Group = TEXT("Vehicle");
			Primitive->bUseCustomPrimitiveData = true;
			Primitive->PrimitiveDataIndex = static_cast<uint8>(Index);
			Primitive->DefaultValue = 0.0f;
			UMaterialExpressionPerInstanceCustomData* Instance = CastChecked<UMaterialExpressionPerInstanceCustomData>(Make(UMaterialExpressionPerInstanceCustomData::StaticClass()));
			Instance->DataIndex = Index;
			Instance->DefaultValue.Connect(0, Primitive);
			return Instance;
		};

		UMaterialExpressionFunctionInput* BodyColour = Input(TEXT("BodyColour"), FunctionInput_Vector3, FVector4f(0.5f, 0.5f, 0.5f, 0.0f),
			TEXT("The body's own colour, linear: a livery's, kept where the vehicle is not painted from a palette."));
		UMaterialExpressionFunctionInput* BodyMetallic = Input(TEXT("BodyMetallic"), FunctionInput_Scalar, FVector4f(0.0f, 0.0f, 0.0f, 0.0f), TEXT("The livery's metallic."));
		UMaterialExpressionFunctionInput* BodyRoughness = Input(TEXT("BodyRoughness"), FunctionInput_Scalar, FVector4f(0.4f, 0.0f, 0.0f, 0.0f), TEXT("The livery's roughness."));
		const FLinearColor Clear = Traffic::DefaultLampColour;
		UMaterialExpressionFunctionInput* LampColour = Input(TEXT("LampColour"), FunctionInput_Vector3, FVector4f(Clear.R, Clear.G, Clear.B, 0.0f),
			TEXT("A clear lens's colour unlit, linear: a headlight's, a position lamp's, a reversing lamp's; a tail lamp's is red, a turn signal's amber."));
		UMaterialExpressionFunctionInput* ExtraColour = Input(Traffic::ExtraColourName, FunctionInput_Vector3, FVector4f(1.0f, 1.0f, 1.0f, 0.0f),
			TEXT("The colour the vehicle's extra lamps shine, its own, linear -- a beacon's blue: their light and, times LampColour, their lens unlit."));
		TArray<TPair<FName, UMaterialExpression*>> Intensities;
		for (const TPair<FName, float>& Each : Traffic::LampIntensityInputs())
		{
			Intensities.Emplace(Each.Key, Input(Each.Key, FunctionInput_Scalar, FVector4f(Each.Value, 0.0f, 0.0f, 0.0f), TEXT("How brightly this kind of lamp shines while it is on.")));
		}
		UMaterialExpressionFunctionInput* VertexColour = Input(TEXT("VertexColour"), FunctionInput_Vector3, FVector4f(0.0f, 0.0f, 0.0f, 0.0f),
			TEXT("The lamp's vertex colour, its red the band that says which lamp it is: the mesh's unless given."));
		VertexColour->Preview.Connect(0, Make(UMaterialExpressionVertexColor::StaticClass()));

		UMaterialExpression* Flags = Data(Traffic::FlagsFloat, TEXT("VehicleFlags"));
		UMaterialExpression* Painted = Custom(FString::Printf(TEXT("uint Bits = uint(max(Flags, 0.0) + 0.5);\nreturn (Bits & %uu) != 0u ? 1.0 : 0.0;\n"), Traffic::VehicleFlags::Painted),
			CMOT_Float1, TEXT("Painted"), { { TEXT("Flags"), Flags } });
		UMaterialExpression* Paint = Custom(TEXT("return lerp(BodyColour, float3(Red, Green, Blue), Painted);\n"), CMOT_Float3, TEXT("Paint"),
			{ { TEXT("BodyColour"), BodyColour }, { TEXT("Red"), Data(Traffic::PaintRedFloat, TEXT("VehiclePaintRed")) },
				{ TEXT("Green"), Data(Traffic::PaintGreenFloat, TEXT("VehiclePaintGreen")) }, { TEXT("Blue"), Data(Traffic::PaintBlueFloat, TEXT("VehiclePaintBlue")) },
				{ TEXT("Painted"), Painted } });
		const auto Painting = [&Custom, Painted](UMaterialExpression* Body, UMaterialExpression* Given, const TCHAR* Description)
		{
			return Custom(TEXT("return lerp(Body, Paint, Painted);\n"), CMOT_Float1, Description, { { TEXT("Body"), Body }, { TEXT("Paint"), Given }, { TEXT("Painted"), Painted } });
		};
		UMaterialExpression* Metallic = Painting(BodyMetallic, Data(Traffic::MetallicFloat, TEXT("VehicleMetallic")), TEXT("Metallic"));
		UMaterialExpression* Roughness = Painting(BodyRoughness, Data(Traffic::RoughnessFloat, TEXT("VehicleRoughness")), TEXT("Roughness"));
		UMaterialExpression* Random = Data(Traffic::RandomFloat, TEXT("VehicleRandom"));

		// The lamps, told apart by their vertex colour's red: as DreamCity::Traffic::LampGlow and LampLens, from the same table.
		UMaterialExpressionComponentMask* Red = CastChecked<UMaterialExpressionComponentMask>(Make(UMaterialExpressionComponentMask::StaticClass()));
		Red->R = true;
		Red->G = false;
		Red->B = false;
		Red->A = false;
		Red->Input.Connect(0, VertexColour);
		// Seconds and the vehicle's own random: each vehicle's turn signals blink in a phase of their own.
		TArray<TPair<FName, UMaterialExpression*>> GlowInputs = { { TEXT("Red"), Red }, { TEXT("Flags"), Flags }, { TEXT("Seconds"), Make(UMaterialExpressionTime::StaticClass()) },
			{ TEXT("Random"), Random } };
		// Whether the lamp's face turns to the vehicle's side, a side marker's: its normal in the vehicle's own frame -- near by,
		// its component's; far off, each instance's own -- turned at the vertex and carried to the pixel, its Y either way at
		// least SideMarkerFacing.
		UMaterialExpressionTransform* Turned = CastChecked<UMaterialExpressionTransform>(Make(UMaterialExpressionTransform::StaticClass()));
		Turned->TransformSourceType = TRANSFORMSOURCE_World;
		Turned->TransformType = TRANSFORM_Instance;
		Turned->Input.Connect(0, Make(UMaterialExpressionVertexNormalWS::StaticClass()));
		UMaterialExpressionVertexInterpolator* Carried = CastChecked<UMaterialExpressionVertexInterpolator>(Make(UMaterialExpressionVertexInterpolator::StaticClass()));
		Carried->Input.Connect(0, Turned);
		UMaterialExpression* Sideways = Custom(FString::Printf(TEXT("return abs(normalize(Normal).y) >= %.6f ? 1.0 : 0.0;\n"), Traffic::SideMarkerFacing), CMOT_Float1,
			TEXT("Sideways"), { { TEXT("Normal"), Carried } });
		GlowInputs.Append(Intensities);
		GlowInputs.Emplace(Traffic::ExtraColourName, ExtraColour);
		GlowInputs.Emplace(TEXT("Sideways"), Sideways);
		UMaterialExpression* Glow = Custom(Traffic::LampGlowCode(), CMOT_Float3, TEXT("Lamp glow"), GlowInputs);
		UMaterialExpression* Lens = Custom(Traffic::LampLensCode(), CMOT_Float3, TEXT("Lamp lens"),
			{ { TEXT("Red"), Red }, { TEXT("LampColour"), LampColour }, { Traffic::ExtraColourName, ExtraColour }, { TEXT("Sideways"), Sideways } });

		Priority = 0;
		const TPair<FName, UMaterialExpression*> Outputs[] = {
			{ TEXT("Paint"), Paint }, { TEXT("Metallic"), Metallic }, { TEXT("Roughness"), Roughness }, { TEXT("Random"), Random },
			{ TEXT("LampEmissive"), Glow }, { TEXT("LampBaseColor"), Lens },
		};
		for (const TPair<FName, UMaterialExpression*>& Each : Outputs)
		{
			UMaterialExpressionFunctionOutput* Output = CastChecked<UMaterialExpressionFunctionOutput>(Make(UMaterialExpressionFunctionOutput::StaticClass()));
			Output->OutputName = Each.Key;
			Output->SortPriority = Priority++;
			Output->A.Connect(0, Each.Value);
		}
		UMaterialEditingLibrary::LayoutMaterialFunctionExpressions(Function);
		Function->PreEditChange(nullptr);
		Function->PostEditChange();
		return Function;
	}

	namespace
	{
		/** A master calling the vehicle function, drawn by a vehicle's skeletal mesh, by the instances far vehicles are drawn
		 *  with and by Nanite. */
		UMaterial* VehicleMaster(UObject* Outer, const FName Name, UMaterialFunction* Vehicle, UMaterialExpressionMaterialFunctionCall*& Call)
		{
			UMaterial* Material = NewObject<UMaterial>(Outer, Name, RF_Public | RF_Standalone);
			Call = CastChecked<UMaterialExpressionMaterialFunctionCall>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionMaterialFunctionCall::StaticClass()));
			Call->SetMaterialFunction(Vehicle);
			Material->SetUsageByFlag(MATUSAGE_SkeletalMesh, true);
			Material->SetUsageByFlag(MATUSAGE_InstancedStaticMeshes, true);
			Material->SetUsageByFlag(MATUSAGE_Nanite, true);
			return Material;
		}

		void FinishVehicleMaster(UMaterial* Material)
		{
			UMaterialEditingLibrary::LayoutMaterialExpressions(Material);
			Material->PreEditChange(nullptr);
			Material->PostEditChange();
		}

		UMaterialExpressionScalarParameter* VehicleScalar(UMaterial* Material, const FName Parameter, const float Default)
		{
			UMaterialExpressionScalarParameter* Expression = CastChecked<UMaterialExpressionScalarParameter>(
				UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionScalarParameter::StaticClass()));
			Expression->ParameterName = Parameter;
			Expression->DefaultValue = Default;
			return Expression;
		}

		UMaterialExpressionVectorParameter* VehicleVector(UMaterial* Material, const FName Parameter, const FLinearColor& Default)
		{
			UMaterialExpressionVectorParameter* Expression = CastChecked<UMaterialExpressionVectorParameter>(
				UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionVectorParameter::StaticClass()));
			Expression->ParameterName = Parameter;
			Expression->DefaultValue = Default;
			return Expression;
		}
	}

	UMaterial* CreateVehiclePaintMaster(UObject* Outer, const FName Name, UMaterialFunction* Vehicle, UMaterialFunction* Weather)
	{
		UMaterialExpressionMaterialFunctionCall* Call = nullptr;
		UMaterial* Material = VehicleMaster(Outer, Name, Vehicle, Call);
		Material->SetShadingModel(MSM_ClearCoat);
		UMaterialEditingLibrary::ConnectMaterialExpressions(VehicleVector(Material, DreamCity::Traffic::BodyColourName, FLinearColor(0.5f, 0.5f, 0.5f)), FString(), Call, TEXT("BodyColour"));
		UMaterialEditingLibrary::ConnectMaterialExpressions(VehicleScalar(Material, TEXT("BodyMetallic"), 0.0f), FString(), Call, TEXT("BodyMetallic"));
		UMaterialEditingLibrary::ConnectMaterialExpressions(VehicleScalar(Material, TEXT("BodyRoughness"), 0.4f), FString(), Call, TEXT("BodyRoughness"));
		// Its livery's picture over the paint, whichever it is -- its own colour or the palette's -- where an instance switches
		// Livery on: LiveryTexture by its first texture coordinates, as much of it as its alpha says. Off, nothing is read.
		UMaterialExpressionStaticSwitchParameter* Livery = CastChecked<UMaterialExpressionStaticSwitchParameter>(
			UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionStaticSwitchParameter::StaticClass()));
		Livery->ParameterName = DreamCity::Traffic::LiveryName;
		Livery->DefaultValue = false;
		UMaterialExpressionTextureSampleParameter2D* Picture = CastChecked<UMaterialExpressionTextureSampleParameter2D>(
			UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionTextureSampleParameter2D::StaticClass()));
		Picture->ParameterName = DreamCity::Traffic::LiveryTextureName;
		Picture->SamplerType = SAMPLERTYPE_Color;
		Picture->Texture = LoadObject<UTexture2D>(nullptr, TEXT("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"));
		UMaterialExpression* Over = UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionLinearInterpolate::StaticClass());
		UMaterialEditingLibrary::ConnectMaterialExpressions(Call, TEXT("Paint"), Over, TEXT("A"));
		UMaterialEditingLibrary::ConnectMaterialExpressions(Picture, TEXT("RGB"), Over, TEXT("B"));
		UMaterialEditingLibrary::ConnectMaterialExpressions(Picture, TEXT("A"), Over, TEXT("Alpha"));
		UMaterialEditingLibrary::ConnectMaterialExpressions(Over, FString(), Livery, TEXT("True"));
		UMaterialEditingLibrary::ConnectMaterialExpressions(Call, TEXT("Paint"), Livery, TEXT("False"));
		// Under the weather (CreateWeatherFunction): wet, darker and smoother as it faces the sky; snow on its roof and bonnet --
		// the livery with it. The clear coat over it stays as it is.
		UMaterialExpressionMaterialFunctionCall* Weathering = CallWeather(Material, Weather);
		UMaterialEditingLibrary::ConnectMaterialExpressions(Livery, FString(), Weathering, TEXT("BaseColor"));
		UMaterialEditingLibrary::ConnectMaterialExpressions(Call, TEXT("Roughness"), Weathering, TEXT("Roughness"));
		UMaterialEditingLibrary::ConnectMaterialProperty(Weathering, TEXT("BaseColor"), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Call, TEXT("Metallic"), MP_Metallic);
		UMaterialEditingLibrary::ConnectMaterialProperty(Weathering, TEXT("Roughness"), MP_Roughness);
		// A coat of lacquer over the paint, smoother than it: the clear coat's amount and roughness.
		UMaterialEditingLibrary::ConnectMaterialProperty(VehicleScalar(Material, TEXT("ClearCoat"), 1.0f), FString(), MP_CustomData0);
		UMaterialEditingLibrary::ConnectMaterialProperty(VehicleScalar(Material, TEXT("ClearCoatRoughness"), 0.05f), FString(), MP_CustomData1);
		FinishVehicleMaster(Material);
		return Material;
	}

	UMaterial* CreateVehicleLampsMaster(UObject* Outer, const FName Name, UMaterialFunction* Vehicle, UMaterialFunction* Weather)
	{
		UMaterialExpressionMaterialFunctionCall* Call = nullptr;
		UMaterial* Material = VehicleMaster(Outer, Name, Vehicle, Call);
		UMaterialEditingLibrary::ConnectMaterialExpressions(VehicleVector(Material, TEXT("LampColour"), DreamCity::Traffic::DefaultLampColour), FString(), Call, TEXT("LampColour"));
		UMaterialEditingLibrary::ConnectMaterialExpressions(VehicleVector(Material, DreamCity::Traffic::ExtraColourName, FLinearColor::White), FString(), Call,
			DreamCity::Traffic::ExtraColourName);
		for (const TPair<FName, float>& Each : DreamCity::Traffic::LampIntensityInputs())
		{
			UMaterialEditingLibrary::ConnectMaterialExpressions(VehicleScalar(Material, Each.Key, Each.Value), FString(), Call, Each.Key.ToString());
		}
		// The lenses under the weather as the paint is; their light shines through it as it is.
		UMaterialExpressionMaterialFunctionCall* Weathering = CallWeather(Material, Weather);
		UMaterialEditingLibrary::ConnectMaterialExpressions(Call, TEXT("LampBaseColor"), Weathering, TEXT("BaseColor"));
		UMaterialEditingLibrary::ConnectMaterialExpressions(VehicleScalar(Material, RoughnessName, 0.1f), FString(), Weathering, TEXT("Roughness"));
		UMaterialEditingLibrary::ConnectMaterialProperty(Weathering, TEXT("BaseColor"), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Call, TEXT("LampEmissive"), MP_EmissiveColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Weathering, TEXT("Roughness"), MP_Roughness);
		FinishVehicleMaster(Material);
		return Material;
	}

	namespace
	{
		/** The glass's tint: dark, a little grey-green, letting about a quarter of the light through, linear. */
		const FLinearColor GlassTint(0.22f, 0.27f, 0.25f);

		/** How much more or less each vehicle's glass lets through than another's, by its Random: a twentieth either way. */
		constexpr float GlassSpread = 0.1f;

		/** Glass wet: three times as rough, a film of water on it 0.15, letting through 0.85 of what it did dry. */
		constexpr float GlassWetRoughness = 3.0f;
		constexpr float GlassFilmRoughness = 0.15f;
		constexpr float GlassWetThrough = 0.85f;

		/** Far off, the glass's tint darkened to the colour the near pane takes with the car's dark inside behind it. */
		constexpr float GlassFarDarken = 0.35f;

		/** A custom expression in Material returning Code, of Output, its inputs added after. */
		UMaterialExpressionCustom* CustomIn(UMaterial* Material, const FString& Code, const ECustomMaterialOutputType Output, const TCHAR* Description)
		{
			UMaterialExpressionCustom* Expression = CastChecked<UMaterialExpressionCustom>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionCustom::StaticClass()));
			Expression->Code = Code;
			Expression->OutputType = Output;
			Expression->Description = Description;
			Expression->Inputs.Reset();
			return Expression;
		}

		void FeedWith(UMaterialExpressionCustom* To, const FName Name, UMaterialExpression* From)
		{
			FCustomInput& Added = To->Inputs.AddDefaulted_GetRef();
			Added.InputName = Name;
			Added.Input.Connect(0, From);
		}

		/** The glass under the weather: its own roughness, wet rougher and a film of water no smoother than GlassFilmRoughness. */
		UMaterialExpressionMaterialFunctionCall* GlassWeather(UMaterial* Material, UMaterialFunction* Weather, UMaterialExpression* BaseColour, const float Roughness)
		{
			UMaterialExpressionMaterialFunctionCall* Weathering = CallWeather(Material, Weather);
			UMaterialEditingLibrary::ConnectMaterialExpressions(BaseColour, FString(), Weathering, TEXT("BaseColor"));
			UMaterialEditingLibrary::ConnectMaterialExpressions(VehicleScalar(Material, TEXT("GlassRoughness"), Roughness), FString(), Weathering, TEXT("Roughness"));
			const TPair<const TCHAR*, float> Wet[] = { { TEXT("WetRoughness"), GlassWetRoughness }, { TEXT("FilmRoughness"), GlassFilmRoughness }, { TEXT("WetDarken"), GlassWetThrough } };
			for (const TPair<const TCHAR*, float>& Each : Wet)
			{
				UMaterialExpressionConstant* Value = CastChecked<UMaterialExpressionConstant>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionConstant::StaticClass()));
				Value->R = Each.Value;
				UMaterialEditingLibrary::ConnectMaterialExpressions(Value, FString(), Weathering, Each.Key);
			}
			return Weathering;
		}
	}

	UMaterial* CreateVehicleGlassMaster(UObject* Outer, const FName Name, UMaterialFunction* Vehicle, UMaterialFunction* Weather)
	{
		UMaterialExpressionMaterialFunctionCall* Call = nullptr;
		UMaterial* Material = VehicleMaster(Outer, Name, Vehicle, Call);
		// A thin pane, lit forward at its surface: its glass reflecting as glass does, the light through it tinted; over it a
		// coat, as much as its opacity says, of its base colour -- none on clean glass.
		Material->BlendMode = BLEND_Translucent;
		Material->SetShadingModel(MSM_ThinTranslucent);
		Material->TranslucencyLightingMode = TLM_SurfacePerPixelLighting;
		// The coat black, and the snow on what faces up; rougher wet.
		UMaterialExpressionConstant3Vector* Black = CastChecked<UMaterialExpressionConstant3Vector>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionConstant3Vector::StaticClass()));
		Black->Constant = FLinearColor::Black;
		UMaterialExpressionMaterialFunctionCall* Weathering = GlassWeather(Material, Weather, Black, 0.05f);
		UMaterialEditingLibrary::ConnectMaterialProperty(Weathering, TEXT("BaseColor"), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Weathering, TEXT("Roughness"), MP_Roughness);
		// The light through it: its tint, a vehicle's a little more or less than another's, less wet, none through snow.
		UMaterialExpressionCustom* Through = CustomIn(Material, FString::Printf(TEXT("return saturate(Tint * (1.0 + (Random - 0.5) * %.3f) * lerp(1.0, %.3f, Wet) * (1.0 - Snow));\n"),
			GlassSpread, GlassWetThrough), CMOT_Float3, TEXT("Through"));
		FeedWith(Through, TEXT("Tint"), VehicleVector(Material, TEXT("GlassTint"), GlassTint));
		FeedFrom(Through, TEXT("Random"), Call, TEXT("Random"));
		FeedFrom(Through, TEXT("Wet"), Weathering, TEXT("Wet"));
		FeedFrom(Through, TEXT("Snow"), Weathering, TEXT("Snow"));
		// The coat over as much of it as GlassOpacity says, none unless said -- grime, frost -- and all of it under snow.
		UMaterialExpressionCustom* Covered = CustomIn(Material, TEXT("return lerp(saturate(Opacity), 1.0, Snow);\n"), CMOT_Float1, TEXT("Covered"));
		FeedWith(Covered, TEXT("Opacity"), VehicleScalar(Material, TEXT("GlassOpacity"), 0.0f));
		FeedFrom(Covered, TEXT("Snow"), Weathering, TEXT("Snow"));
		UMaterialEditingLibrary::ConnectMaterialProperty(Covered, FString(), MP_Opacity);
		UMaterialExpressionThinTranslucentMaterialOutput* Thin = CastChecked<UMaterialExpressionThinTranslucentMaterialOutput>(
			UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionThinTranslucentMaterialOutput::StaticClass()));
		Thin->TransmittanceColor.Connect(0, Through);
		FinishVehicleMaster(Material);
		return Material;
	}

	UMaterialInstanceConstant* CreateShopGlassInstance(UObject* Outer, const FName Name, UMaterialInterface* Glass)
	{
		UMaterialInstanceConstant* Instance = NewObject<UMaterialInstanceConstant>(Outer, Name, RF_Public | RF_Standalone);
		Instance->SetParentEditorOnly(Glass);
		// Nearly clear and a touch cool, so a room's light comes through and the pane still reads as glass. A building's piece
		// carries no vehicle's Random: what is read in its place lets through a little more, which the pane is saturated past.
		Instance->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(TEXT("GlassTint")), FLinearColor(0.80f, 0.84f, 0.83f));
		Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("GlassOpacity")), 0.0f);
		Instance->PostEditChange();
		return Instance;
	}

	UMaterial* CreateVehicleGlassFarMaster(UObject* Outer, const FName Name, UMaterialFunction* Vehicle, UMaterialFunction* Weather)
	{
		UMaterialExpressionMaterialFunctionCall* Call = nullptr;
		UMaterial* Material = VehicleMaster(Outer, Name, Vehicle, Call);
		// Opaque, its tint darkened, a vehicle's a little lighter or darker than another's as the near pane lets more or less through.
		UMaterialExpressionCustom* Colour = CustomIn(Material, FString::Printf(TEXT("return Tint * %.3f * (1.0 + (Random - 0.5) * %.3f);\n"), GlassFarDarken, GlassSpread),
			CMOT_Float3, TEXT("Far glass"));
		FeedWith(Colour, TEXT("Tint"), VehicleVector(Material, TEXT("GlassTint"), GlassTint));
		FeedFrom(Colour, TEXT("Random"), Call, TEXT("Random"));
		UMaterialExpressionMaterialFunctionCall* Weathering = GlassWeather(Material, Weather, Colour, 0.08f);
		UMaterialEditingLibrary::ConnectMaterialProperty(Weathering, TEXT("BaseColor"), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Weathering, TEXT("Roughness"), MP_Roughness);
		FinishVehicleMaster(Material);
		return Material;
	}
}
