// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "RHIShaderPlatform.h"

class FRDGBuilder;
class FRDGTexture;
using FRDGTextureRef = FRDGTexture*;

/** A piece of what treads as the compute shader takes it: in cells from the map's window's corner, its path, how far either
 *  side, how heavy and which way (DreamCityTrails.usf's FDreamCityTrailsStamp). */
struct FDreamCityTrailsStampGPU
{
	float FromX = 0.0f;
	float FromY = 0.0f;
	float ToX = 0.0f;
	float ToY = 0.0f;
	float Radius = 1.0f;
	float Weight = 0.0f;
	float DirectionX = 1.0f;
	float DirectionY = 0.0f;
};

/** What a frame of the trodden ground's map is drawn from: the map (RGBA32F, made for unordered access), the frame's pieces and
 *  each tile's of them, where the window is now and was the frame before, its size, the time and the floor, and which of the
 *  sweep's bands of rows is raised to the floor. */
struct FDreamCityTrailsPassInputs
{
	FRDGTextureRef Map = nullptr;
	TConstArrayView<FDreamCityTrailsStampGPU> Stamps;
	/** Of each tile, row by row, its first of TileStamps and how many: X first, Y count. */
	TConstArrayView<FUintVector2> TileRanges;
	TConstArrayView<uint32> TileStamps;
	FIntPoint WindowStart = FIntPoint::ZeroValue;
	FIntPoint PreviousStart = FIntPoint::ZeroValue;
	bool bHasPrevious = false;
	bool bReset = false;
	int32 Size = 512;
	int32 Sweep = 0;
	float Now = 0.0f;
	float Floor = 0.0f;
};

namespace DreamCity::TrailsShaders
{
	/** A tile's cells across, and how many bands of rows the sweep raises to the floor in turn, one a frame. */
	inline constexpr int32 TileCells = 16;
	inline constexpr int32 SweepBands = 8;

	/** The virtual shader directory the plugin's Shaders are found under, the rules' file in it. */
	inline constexpr const TCHAR* VirtualDirectory = TEXT("/Plugin/DreamCity");
	inline constexpr const TCHAR* RulesPath = TEXT("/Plugin/DreamCity/Shared/DreamCityTrailsRules.ush");

	/** Whether Platform can draw the map: compute shaders, and RGBA32F's typed loads in them. */
	DREAMCITYSHADERS_API bool IsSupported(EShaderPlatform Platform);

	/** Adds a frame of the map to Graph: one compute pass, DreamCityTrails, its GPU time a stat of that name. */
	DREAMCITYSHADERS_API void AddPass(FRDGBuilder& Graph, const FDreamCityTrailsPassInputs& Inputs);
}
